/* CUSTOM_FORK: Per-profile Trakt tab rows, Home/Movies/Shows suggestions, Discover pagination + genres, Watchlist, ratings & lists */
#include "core/traktrows.h"
#include "core/app.h"
#include "core/history.h"
#include "core/i18n.h"
#include "core/json.h"
#include "core/net.h"
#include "core/store.h"
#include "cJSON.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>

#define TRAKT_API "https://api.trakt.tv"
#define MAX_CUSTOM_LISTS 24
#define MAX_HIDDEN_SHOWS 128
#define MAX_SEEDS 3
#define MAX_ROW_ITEMS 80
#define WATCHED_CACHE_TTL 90.0

typedef struct {
  char name[72];
  char slug[96];
} TraktUserList;

typedef struct {
  char title[80];
  char imdb[24];
} TraktSeed;

typedef struct {
  Item it;
  char ts[32]; /* ISO-8601 timestamp (paused_at / last_watched_at) for newest-first sorting */
} DatedItem;

static TraktUserList userLists[MAX_CUSTOM_LISTS];
static int nUserLists;
static int listsLoaded, listsLoading;
static unsigned listsVersion = 1;
static char hiddenImdb[MAX_HIDDEN_SHOWS][24];
static int nHiddenShows;
static int hiddenLoaded, hiddenLoading;
static TraktSeed movieSeeds[MAX_SEEDS], showSeeds[MAX_SEEDS];
static int nMovieSeeds, nShowSeeds;
static int seedsLoaded, seedsPending;
static unsigned traktGen = 1;
static void (*listsCb)(void);

/* Shared in-memory cache for /sync/watched/shows?extended=full so playback + upnext
   never parse two multi-megabyte JSON responses at the same time on low-RAM Android TVs. */
static DatedItem *watchedCache;
static int nWatchedCache;
static double watchedCacheAt;
static unsigned watchedCacheGen;

static int trakt_auth(char *token, size_t tcap, char *client, size_t ccap) {
  if (history_service() != HISTORY_TRAKT)
    return 0;
  const cJSON *g = store_node("watchHistoryGrant");
  const char *tok = js_str(g, "token", "");
  const char *cid = js_str(g, "client", "");
  if (!*tok || !*cid)
    return 0;
  snprintf(token, tcap, "%s", tok);
  snprintf(client, ccap, "%s", cid);
  return 1;
}

static void trakt_hdr(char *hdr, size_t cap, const char *tok, const char *cid) {
  snprintf(hdr, cap,
           "Authorization: Bearer %s\ntrakt-api-version: 2\ntrakt-api-key: %s\nContent-Type: application/json",
           tok, cid);
}

int traktrows_available(void) {
  char tok[512], cid[128];
  return trakt_auth(tok, sizeof tok, cid, sizeof cid);
}

int traktrows_is(const char *url) {
  return url && !strncmp(url, "trakt:", 6);
}

unsigned traktrows_lists_version(void) {
  return listsVersion;
}

void traktrows_forget(void) {
  traktGen++;
  nUserLists = 0;
  listsLoaded = 0;
  listsLoading = 0;
  listsVersion++;
  nHiddenShows = 0;
  hiddenLoaded = 0;
  hiddenLoading = 0;
  nMovieSeeds = 0;
  nShowSeeds = 0;
  seedsLoaded = 0;
  seedsPending = 0;
  listsCb = NULL;
  free(watchedCache);
  watchedCache = NULL;
  nWatchedCache = 0;
  watchedCacheAt = 0;
  watchedCacheGen = 0;
}

static int is_hidden_show(const char *imdb) {
  if (!imdb || !*imdb)
    return 0;
  for (int i = 0; i < nHiddenShows; i++)
    if (!strcmp(hiddenImdb[i], imdb))
      return 1;
  return 0;
}

static void on_hidden_shows(int st, const unsigned char *body, size_t len, void *ud) {
  (void)len;
  unsigned gen = (unsigned)(uintptr_t)ud;
  hiddenLoading = 0;
  if (gen != traktGen)
    return;
  hiddenLoaded = 1;
  if (st != 200 || !body)
    return;
  cJSON *arr = net_json(body);
  if (cJSON_IsArray(arr)) {
    nHiddenShows = 0;
    const cJSON *it;
    cJSON_ArrayForEach(it, arr) {
      if (nHiddenShows >= MAX_HIDDEN_SHOWS)
        break;
      const char *imdb = js_str(js_obj(js_obj(it, "show"), "ids"), "imdb", "");
      if (*imdb)
        snprintf(hiddenImdb[nHiddenShows++], sizeof hiddenImdb[0], "%s", imdb);
    }
  }
  net_json_free(arr);
}

static void ensure_hidden_fetched(const char *tok, const char *cid) {
  if (hiddenLoaded || hiddenLoading)
    return;
  hiddenLoading = 1;
  char hdr[768];
  trakt_hdr(hdr, sizeof hdr, tok, cid);
  if (!net_get_hdr(TRAKT_API "/users/hidden/progress_watched?type=show&limit=100", hdr, on_hidden_shows,
                   (void *)(uintptr_t)traktGen))
    hiddenLoading = 0;
}

static void parse_seeds(const unsigned char *body, const char *mediaKey, TraktSeed *dst, int *dstN) {
  cJSON *arr = net_json(body);
  if (!cJSON_IsArray(arr)) {
    net_json_free(arr);
    return;
  }
  *dstN = 0;
  const cJSON *it;
  cJSON_ArrayForEach(it, arr) {
    if (*dstN >= MAX_SEEDS)
      break;
    const cJSON *m = js_obj(it, mediaKey);
    const char *imdb = js_str(js_obj(m, "ids"), "imdb", "");
    const char *title = js_str(m, "title", "");
    if (!*imdb || !*title)
      continue;
    int dup = 0;
    for (int j = 0; j < *dstN; j++)
      if (!strcmp(dst[j].imdb, imdb))
        dup = 1;
    if (!dup) {
      snprintf(dst[*dstN].title, sizeof dst[0].title, "%s", title);
      snprintf(dst[*dstN].imdb, sizeof dst[0].imdb, "%s", imdb);
      (*dstN)++;
    }
  }
  net_json_free(arr);
}

static void seeds_step_done(unsigned gen) {
  if (seedsPending > 0)
    seedsPending--;
  if (gen != traktGen || seedsPending > 0)
    return;
  seedsLoaded = 1;
  if ((nMovieSeeds > 0 || nShowSeeds > 0) && listsCb) {
    void (*cb)(void) = listsCb;
    listsCb = NULL; /* fire once after both seed queries complete to avoid rebuild storms */
    cb();
  }
}

static void on_movie_seeds(int st, const unsigned char *body, size_t len, void *ud) {
  (void)len;
  unsigned gen = (unsigned)(uintptr_t)ud;
  if (gen == traktGen && st == 200 && body)
    parse_seeds(body, "movie", movieSeeds, &nMovieSeeds);
  seeds_step_done(gen);
}

static void on_show_seeds(int st, const unsigned char *body, size_t len, void *ud) {
  (void)len;
  unsigned gen = (unsigned)(uintptr_t)ud;
  if (gen == traktGen && st == 200 && body)
    parse_seeds(body, "show", showSeeds, &nShowSeeds);
  seeds_step_done(gen);
}

static void ensure_seeds_fetched(const char *tok, const char *cid) {
  if (seedsLoaded || seedsPending > 0)
    return;
  char hdr[768];
  trakt_hdr(hdr, sizeof hdr, tok, cid);
  seedsPending = 0;
  if (net_get_hdr(TRAKT_API "/sync/history/movies?limit=8", hdr, on_movie_seeds, (void *)(uintptr_t)traktGen))
    seedsPending++;
  if (net_get_hdr(TRAKT_API "/sync/history/shows?limit=12", hdr, on_show_seeds, (void *)(uintptr_t)traktGen))
    seedsPending++;
}

static void add_def(CatalogDef *out, int *n, int max, const char *title, const char *type, const char *url) {
  if (*n >= max)
    return;
  CatalogDef *d = &out[(*n)++];
  memset(d, 0, sizeof *d);
  snprintf(d->title, sizeof d->title, "%s", title);
  snprintf(d->type, sizeof d->type, "%s", type);
  snprintf(d->url, sizeof d->url, "%s", url);
  snprintf(d->path, sizeof d->path, "%s", url);
  snprintf(d->key, sizeof d->key, "tk%d", *n);
}

/* Dedicated Trakt tab: focused on Continue Watching, Watch Next, personalized recs, "Because you watched",
   community discovery, and history. Watchlist & personal Trakt lists now live exclusively in My List. */
int traktrows_defs(CatalogDef *out, int max) {
  if (!traktrows_available() || max <= 0)
    return 0;
  int n = 0;
  add_def(out, &n, max, T("Trakt Continue Watching"), "movie", "trakt:playback");
  add_def(out, &n, max, T("Trakt Watch Next (Shows)"), "series", "trakt:upnext");
  add_def(out, &n, max, T("Trakt For You \xe2\x80\x94 Movies"), "movie", "trakt:recommendations/movies");
  add_def(out, &n, max, T("Trakt For You \xe2\x80\x94 Series"), "series", "trakt:recommendations/shows");
  for (int i = 0; i < nMovieSeeds && i < 2 && n < max; i++) {
    char t[128], u[96];
    snprintf(t, sizeof t, "%s", T1("Because you watched {s}", "s", movieSeeds[i].title));
    snprintf(u, sizeof u, "trakt:related/movies/%s", movieSeeds[i].imdb);
    add_def(out, &n, max, t, "movie", u);
  }
  for (int i = 0; i < nShowSeeds && i < 2 && n < max; i++) {
    char t[128], u[96];
    snprintf(t, sizeof t, "%s", T1("Because you watched {s}", "s", showSeeds[i].title));
    snprintf(u, sizeof u, "trakt:related/shows/%s", showSeeds[i].imdb);
    add_def(out, &n, max, t, "series", u);
  }
  add_def(out, &n, max, T("Trakt Trending \xe2\x80\x94 Movies"), "movie", "trakt:trending/movies");
  add_def(out, &n, max, T("Trakt Trending \xe2\x80\x94 Series"), "series", "trakt:trending/shows");
  add_def(out, &n, max, T("Trakt Most Watched \xe2\x80\x94 Movies"), "movie", "trakt:watched/movies");
  add_def(out, &n, max, T("Trakt Most Watched \xe2\x80\x94 Series"), "series", "trakt:watched/shows");
  add_def(out, &n, max, T("Trakt Box Office"), "movie", "trakt:boxoffice");
  add_def(out, &n, max, T("Trakt Top Favorited \xe2\x80\x94 Movies"), "movie", "trakt:favorited/movies");
  add_def(out, &n, max, T("Trakt Top Favorited \xe2\x80\x94 Series"), "series", "trakt:favorited/shows");
  add_def(out, &n, max, T("Trakt Anticipated \xe2\x80\x94 Movies"), "movie", "trakt:anticipated/movies");
  add_def(out, &n, max, T("Trakt Anticipated \xe2\x80\x94 Series"), "series", "trakt:anticipated/shows");
  add_def(out, &n, max, T("Trakt History \xe2\x80\x94 Movies"), "movie", "trakt:history/movies");
  add_def(out, &n, max, T("Trakt History \xe2\x80\x94 Series"), "series", "trakt:history/shows");
  return n;
}

int traktrows_home_defs(CatalogDef *out, int max) {
  if (!traktrows_available() || max <= 0)
    return 0;
  int n = 0;
  add_def(out, &n, max, T("Trakt For You \xe2\x80\x94 Movies"), "movie", "trakt:recommendations/movies");
  add_def(out, &n, max, T("Trakt For You \xe2\x80\x94 Series"), "series", "trakt:recommendations/shows");
  add_def(out, &n, max, T("Trakt Trending \xe2\x80\x94 Movies"), "movie", "trakt:trending/movies");
  add_def(out, &n, max, T("Trakt Trending \xe2\x80\x94 Series"), "series", "trakt:trending/shows");
  return n;
}

int traktrows_kind_defs(const char *type, CatalogDef *out, int max) {
  if (!traktrows_available() || !type || max <= 0)
    return 0;
  int isShow = !strcmp(type, "series");
  int n = 0;
  if (isShow) {
    add_def(out, &n, max, T("Trakt For You \xe2\x80\x94 Series"), "series", "trakt:recommendations/shows");
    add_def(out, &n, max, T("Trakt Trending \xe2\x80\x94 Series"), "series", "trakt:trending/shows");
    add_def(out, &n, max, T("Trakt Most Watched \xe2\x80\x94 Series"), "series", "trakt:watched/shows");
    add_def(out, &n, max, T("Trakt Top Favorited \xe2\x80\x94 Series"), "series", "trakt:favorited/shows");
    add_def(out, &n, max, T("Trakt Anticipated \xe2\x80\x94 Series"), "series", "trakt:anticipated/shows");
  } else {
    add_def(out, &n, max, T("Trakt For You \xe2\x80\x94 Movies"), "movie", "trakt:recommendations/movies");
    add_def(out, &n, max, T("Trakt Trending \xe2\x80\x94 Movies"), "movie", "trakt:trending/movies");
    add_def(out, &n, max, T("Trakt Box Office"), "movie", "trakt:boxoffice");
    add_def(out, &n, max, T("Trakt Most Watched \xe2\x80\x94 Movies"), "movie", "trakt:watched/movies");
    add_def(out, &n, max, T("Trakt Top Favorited \xe2\x80\x94 Movies"), "movie", "trakt:favorited/movies");
  }
  return n;
}

static void on_user_lists(int st, const unsigned char *body, size_t len, void *ud) {
  (void)len;
  unsigned gen = (unsigned)(uintptr_t)ud;
  listsLoading = 0;
  if (gen != traktGen)
    return;
  listsLoaded = 1;
  if (st != 200 || !body)
    return;
  cJSON *arr = net_json(body);
  if (cJSON_IsArray(arr)) {
    nUserLists = 0;
    const cJSON *it;
    cJSON_ArrayForEach(it, arr) {
      if (nUserLists >= MAX_CUSTOM_LISTS)
        break;
      const char *name = js_str(it, "name", "");
      const char *slug = js_str(js_obj(it, "ids"), "slug", "");
      if (!*name || !*slug)
        continue;
      snprintf(userLists[nUserLists].name, sizeof userLists[0].name, "%s", name);
      snprintf(userLists[nUserLists].slug, sizeof userLists[0].slug, "%s", slug);
      nUserLists++;
    }
    listsVersion++;
  }
  net_json_free(arr);
}

void traktrows_refresh_lists(void (*on_lists_ready)(void)) {
  char tok[512], cid[128];
  if (!trakt_auth(tok, sizeof tok, cid, sizeof cid))
    return;
  if (on_lists_ready && !seedsLoaded)
    listsCb = on_lists_ready;
  ensure_hidden_fetched(tok, cid);
  ensure_seeds_fetched(tok, cid);
  if (listsLoaded || listsLoading)
    return;
  listsLoading = 1;
  char hdr[768];
  trakt_hdr(hdr, sizeof hdr, tok, cid);
  if (!net_get_hdr(TRAKT_API "/users/me/lists", hdr, on_user_lists, (void *)(uintptr_t)traktGen))
    listsLoading = 0;
}

void traktrows_refresh_lists_force(void) {
  char tok[512], cid[128];
  if (!trakt_auth(tok, sizeof tok, cid, sizeof cid))
    return;
  if (listsLoading)
    return;
  listsLoaded = 0;
  listsLoading = 1;
  char hdr[768];
  trakt_hdr(hdr, sizeof hdr, tok, cid);
  if (!net_get_hdr(TRAKT_API "/users/me/lists", hdr, on_user_lists, (void *)(uintptr_t)traktGen))
    listsLoading = 0;
}

int traktrows_recent_seed(const char *type, int idx, char *title, size_t tcap, char *imdb, size_t icap) {
  int isShow = type && !strcmp(type, "series");
  int n = isShow ? nShowSeeds : nMovieSeeds;
  const TraktSeed *arr = isShow ? showSeeds : movieSeeds;
  if (idx < 0 || idx >= n)
    return 0;
  if (title && tcap)
    snprintf(title, tcap, "%s", arr[idx].title);
  if (imdb && icap)
    snprintf(imdb, icap, "%s", arr[idx].imdb);
  return 1;
}

static int cmp_dated_desc(const void *a, const void *b) {
  const DatedItem *da = (const DatedItem *)a;
  const DatedItem *db = (const DatedItem *)b;
  return strcmp(db->ts, da->ts);
}

typedef struct {
  char kind[160];
  char tok[512];
  char cid[128];
  unsigned gen;
  int pagedMode; /* 1 when called from traktrows_fetch_page (cb expects more flag) */
  int pageSize;
  void (*cb)(ItemList *list, int flag, void *ud);
  void *ud;
  DatedItem *merged;
  int nMerged;
  int capMerged;
} TraktReq;

static void fill_from_trakt_obj(Item *it, const cJSON *entry, const char *defType) {
  memset(it, 0, sizeof *it);
  if (!cJSON_IsObject(entry))
    return;
  const cJSON *media = cJSON_GetObjectItemCaseSensitive(entry, "movie");
  const char *type = "movie";
  if (!cJSON_IsObject(media)) {
    media = cJSON_GetObjectItemCaseSensitive(entry, "show");
    if (cJSON_IsObject(media))
      type = "series";
    else {
      media = entry;
      type = defType && *defType ? defType : "movie";
    }
  }
  const cJSON *ids = js_obj(media, "ids");
  const char *imdb = js_str(ids, "imdb", "");
  if (!*imdb)
    return;
  snprintf(it->id, sizeof it->id, "%s", imdb);
  snprintf(it->type, sizeof it->type, "%s", type);
  snprintf(it->name, sizeof it->name, "%s", js_str(media, "title", imdb));
  int year = (int)js_num(media, "year", 0);
  const cJSON *ep = cJSON_GetObjectItemCaseSensitive(entry, "episode");
  if (cJSON_IsObject(ep)) {
    int se = (int)js_num(ep, "season", 0);
    int num = (int)js_num(ep, "number", 0);
    if (se > 0 && num > 0) {
      snprintf(it->videoId, sizeof it->videoId, "%s:%d:%d", imdb, se, num);
      snprintf(it->metaLine, sizeof it->metaLine, "S%d E%d", se, num);
      it->up = 1;
      it->upSe = se;
      it->upEp = num;
    }
  } else if (year > 1880) {
    snprintf(it->metaLine, sizeof it->metaLine, "%d", year);
  }
  double prog = js_num(entry, "progress", 0);
  if (prog > 0 && prog < 99) {
    it->progress = (float)(prog / 100.0);
    it->cw = 1;
  }
  snprintf(it->poster, sizeof it->poster, "https://images.metahub.space/poster/medium/%s/img", imdb);
  snprintf(it->background, sizeof it->background, "https://images.metahub.space/background/medium/%s/img", imdb);
  snprintf(it->logo, sizeof it->logo, "https://images.metahub.space/logo/medium/%s/img", imdb);
}

static int watched_show_to_item(const cJSON *entry, Item *it, char *tsOut, size_t tsCap) {
  const cJSON *show = js_obj(entry, "show");
  if (!show)
    return 0;
  const char *imdb = js_str(js_obj(show, "ids"), "imdb", "");
  if (!*imdb || is_hidden_show(imdb))
    return 0;

  int aired = (int)js_num(show, "aired_episodes", 0);
  int watched = 0;
  int lastSe = 0, lastEp = 0;
  const char *bestTs = js_str(entry, "last_watched_at", "");
  const cJSON *seasons = js_arr(entry, "seasons"), *s;
  cJSON_ArrayForEach(s, seasons) {
    int sn = (int)js_num(s, "number", 0);
    if (sn <= 0)
      continue;
    const cJSON *eps = js_arr(s, "episodes"), *e;
    cJSON_ArrayForEach(e, eps) {
      watched++;
      int en = (int)js_num(e, "number", 0);
      if (sn > lastSe || (sn == lastSe && en > lastEp)) {
        lastSe = sn;
        lastEp = en;
      }
      const char *ets = js_str(e, "last_watched_at", "");
      if (*ets && strcmp(ets, bestTs) > 0)
        bestTs = ets;
    }
  }
  if (aired > 0 && watched >= aired)
    return 0;

  fill_from_trakt_obj(it, entry, "series");
  if (!it->id[0])
    return 0;
  if (lastSe > 0 && lastEp > 0)
    snprintf(it->metaLine, sizeof it->metaLine, "S%d E%d", lastSe, lastEp);
  snprintf(tsOut, tsCap, "%s", bestTs);
  return 1;
}

static void add_merged(TraktReq *r, const Item *it, const char *ts) {
  if (!it->id[0])
    return;
  for (int i = 0; i < r->nMerged; i++)
    if (!strcmp(r->merged[i].it.id, it->id))
      return;
  if (r->nMerged >= r->capMerged) {
    int nc = r->capMerged ? r->capMerged * 2 : 64;
    DatedItem *nm = realloc(r->merged, (size_t)nc * sizeof *nm);
    if (!nm)
      return;
    r->merged = nm;
    r->capMerged = nc;
  }
  r->merged[r->nMerged].it = *it;
  snprintf(r->merged[r->nMerged].ts, sizeof r->merged[0].ts, "%s", ts ? ts : "");
  r->nMerged++;
}

static void finish_merged(TraktReq *r) {
  if (r->nMerged > 1)
    qsort(r->merged, (size_t)r->nMerged, sizeof(DatedItem), cmp_dated_desc);
  int count = r->nMerged > MAX_ROW_ITEMS ? MAX_ROW_ITEMS : r->nMerged;
  ItemList *list = calloc(1, sizeof *list);
  if (list && count > 0) {
    list->items = calloc((size_t)(count + 1), sizeof(Item));
    if (list->items) {
      list->total = count;
      list->n = count;
      for (int i = 0; i < count; i++)
        list->items[i] = r->merged[i].it;
    }
  }
  free(r->merged);
  if (r->cb)
    r->cb(list && list->n > 0 ? list : NULL, 0, r->ud);
  if (list && list->n <= 0) {
    free(list->items);
    free(list);
  }
  free(r);
}

static int watched_cache_valid(unsigned gen) {
  return watchedCache && watchedCacheGen == gen && nWatchedCache > 0 && (app_now() - watchedCacheAt) < WATCHED_CACHE_TTL;
}

static void on_watched_shows_resp(int st, const unsigned char *body, size_t len, void *ud) {
  (void)len;
  TraktReq *r = (TraktReq *)ud;
  if (r->gen != traktGen) {
    free(r->merged);
    if (r->cb)
      r->cb(NULL, 0, r->ud);
    free(r);
    return;
  }
  if (st == 200 && body) {
    cJSON *arr = net_json(body);
    if (cJSON_IsArray(arr)) {
      DatedItem *fresh = NULL;
      int nFresh = 0, capFresh = 0;
      const cJSON *entry;
      cJSON_ArrayForEach(entry, arr) {
        Item it;
        char ts[32];
        if (watched_show_to_item(entry, &it, ts, sizeof ts)) {
          add_merged(r, &it, ts);
          if (nFresh < MAX_ROW_ITEMS) {
            if (nFresh >= capFresh) {
              int nc = capFresh ? capFresh * 2 : 32;
              DatedItem *nm = realloc(fresh, (size_t)nc * sizeof *nm);
              if (nm) {
                fresh = nm;
                capFresh = nc;
              }
            }
            if (fresh && nFresh < capFresh) {
              fresh[nFresh].it = it;
              snprintf(fresh[nFresh].ts, sizeof fresh[0].ts, "%s", ts);
              nFresh++;
            }
          }
        }
      }
      if (fresh) {
        free(watchedCache);
        watchedCache = fresh;
        nWatchedCache = nFresh;
        watchedCacheAt = app_now();
        watchedCacheGen = r->gen;
      }
    }
    net_json_free(arr);
  }
  finish_merged(r);
}

static void on_playback_step1(int st, const unsigned char *body, size_t len, void *ud) {
  (void)len;
  TraktReq *r = (TraktReq *)ud;
  if (r->gen != traktGen) {
    free(r->merged);
    if (r->cb)
      r->cb(NULL, 0, r->ud);
    free(r);
    return;
  }
  if (st == 200 && body) {
    cJSON *arr = net_json(body);
    if (cJSON_IsArray(arr)) {
      const cJSON *entry;
      cJSON_ArrayForEach(entry, arr) {
        Item it;
        fill_from_trakt_obj(&it, entry, "movie");
        if (!it.id[0])
          continue;
        if (!strcmp(it.type, "series") && is_hidden_show(it.id))
          continue;
        add_merged(r, &it, js_str(entry, "paused_at", ""));
      }
    }
    net_json_free(arr);
  }
  if (watched_cache_valid(r->gen)) {
    for (int i = 0; i < nWatchedCache; i++)
      if (!is_hidden_show(watchedCache[i].it.id))
        add_merged(r, &watchedCache[i].it, watchedCache[i].ts);
    finish_merged(r);
    return;
  }
  char hdr[768];
  trakt_hdr(hdr, sizeof hdr, r->tok, r->cid);
  if (!net_get_hdr(TRAKT_API "/sync/watched/shows?extended=full", hdr, on_watched_shows_resp, r))
    finish_merged(r);
}

static void on_trakt_resp(int st, const unsigned char *body, size_t len, void *ud) {
  (void)len;
  TraktReq *r = (TraktReq *)ud;
  if (r->gen != traktGen || st != 200 || !body) {
    if (r->cb)
      r->cb(NULL, 0, r->ud);
    free(r);
    return;
  }
  cJSON *arr = net_json(body);
  ItemList *list = calloc(1, sizeof *list);
  if (!list || !cJSON_IsArray(arr)) {
    free(list);
    net_json_free(arr);
    if (r->cb)
      r->cb(NULL, 0, r->ud);
    free(r);
    return;
  }
  int rawN = cJSON_GetArraySize(arr);
  int cap = rawN > MAX_ROW_ITEMS ? MAX_ROW_ITEMS : rawN;
  if (cap < 0)
    cap = 0;
  list->items = calloc((size_t)(cap + 1), sizeof(Item));
  list->total = rawN;
  const char *defType = strstr(r->kind, "shows") || strstr(r->kind, "upnext") ? "series" : "movie";
  if (list->items) {
    const cJSON *entry;
    cJSON_ArrayForEach(entry, arr) {
      if (list->n >= cap)
        break;
      Item it;
      fill_from_trakt_obj(&it, entry, defType);
      if (!it.id[0])
        continue;
      int dup = 0;
      for (int j = 0; j < list->n; j++)
        if (!strcmp(list->items[j].id, it.id)) {
          dup = 1;
          break;
        }
      if (!dup)
        list->items[list->n++] = it;
    }
  }
  net_json_free(arr);
  int flag = r->pagedMode ? (r->pageSize > 0 && rawN >= r->pageSize - 5 ? 1 : 0) : 0;
  if (r->cb)
    r->cb(list, flag, r->ud);
  else
    itemlist_free(list);
  free(r);
}

static int build_trakt_endpoint(const char *k, int page, int limit, char *endpoint, size_t cap, int *canPage) {
  *canPage = 0;
  char base[160], genre[64] = "";
  const char *q = strchr(k, '?');
  if (q) {
    size_t bl = (size_t)(q - k);
    if (bl >= sizeof base)
      bl = sizeof base - 1;
    memcpy(base, k, bl);
    base[bl] = 0;
    const char *gp = strstr(q + 1, "genre=");
    if (gp) {
      gp += 6;
      size_t gi = 0;
      while (gp[gi] && gp[gi] != '&' && gi + 1 < sizeof genre) {
        genre[gi] = gp[gi];
        gi++;
      }
      genre[gi] = 0;
    }
  } else {
    snprintf(base, sizeof base, "%s", k);
  }
  char gq[80] = "";
  if (genre[0])
    snprintf(gq, sizeof gq, "&genres=%s", genre);

  if (!strcmp(base, "recommendations/movies")) {
    snprintf(endpoint, cap, TRAKT_API "/recommendations/movies?limit=%d&ignore_collected=false&ignore_watchlisted=false",
             limit > 0 ? limit : 50);
    return 1;
  }
  if (!strcmp(base, "recommendations/shows")) {
    snprintf(endpoint, cap, TRAKT_API "/recommendations/shows?limit=%d&ignore_collected=false&ignore_watchlisted=false",
             limit > 0 ? limit : 50);
    return 1;
  }
  if (!strncmp(base, "related/movies/", 15)) {
    snprintf(endpoint, cap, TRAKT_API "/movies/%s/related?limit=32", base + 15);
    return 1;
  }
  if (!strncmp(base, "related/shows/", 14)) {
    snprintf(endpoint, cap, TRAKT_API "/shows/%s/related?limit=32", base + 14);
    return 1;
  }
  if (!strcmp(base, "trending/movies")) {
    *canPage = 1;
    snprintf(endpoint, cap, TRAKT_API "/movies/trending?page=%d&limit=%d%s", page, limit, gq);
    return 1;
  }
  if (!strcmp(base, "trending/shows")) {
    *canPage = 1;
    snprintf(endpoint, cap, TRAKT_API "/shows/trending?page=%d&limit=%d%s", page, limit, gq);
    return 1;
  }
  if (!strcmp(base, "popular/movies")) {
    *canPage = 1;
    snprintf(endpoint, cap, TRAKT_API "/movies/popular?page=%d&limit=%d%s", page, limit, gq);
    return 1;
  }
  if (!strcmp(base, "popular/shows")) {
    *canPage = 1;
    snprintf(endpoint, cap, TRAKT_API "/shows/popular?page=%d&limit=%d%s", page, limit, gq);
    return 1;
  }
  if (!strcmp(base, "watched/movies")) {
    *canPage = 1;
    snprintf(endpoint, cap, TRAKT_API "/movies/watched/weekly?page=%d&limit=%d%s", page, limit, gq);
    return 1;
  }
  if (!strcmp(base, "watched/shows")) {
    *canPage = 1;
    snprintf(endpoint, cap, TRAKT_API "/shows/watched/weekly?page=%d&limit=%d%s", page, limit, gq);
    return 1;
  }
  if (!strcmp(base, "favorited/movies")) {
    *canPage = 1;
    snprintf(endpoint, cap, TRAKT_API "/movies/favorited/monthly?page=%d&limit=%d%s", page, limit, gq);
    return 1;
  }
  if (!strcmp(base, "favorited/shows")) {
    *canPage = 1;
    snprintf(endpoint, cap, TRAKT_API "/shows/favorited/monthly?page=%d&limit=%d%s", page, limit, gq);
    return 1;
  }
  if (!strcmp(base, "anticipated/movies")) {
    *canPage = 1;
    snprintf(endpoint, cap, TRAKT_API "/movies/anticipated?page=%d&limit=%d%s", page, limit, gq);
    return 1;
  }
  if (!strcmp(base, "anticipated/shows")) {
    *canPage = 1;
    snprintf(endpoint, cap, TRAKT_API "/shows/anticipated?page=%d&limit=%d%s", page, limit, gq);
    return 1;
  }
  if (!strcmp(base, "boxoffice")) {
    snprintf(endpoint, cap, TRAKT_API "/movies/boxoffice");
    return 1;
  }
  if (!strcmp(base, "watchlist/movies")) {
    snprintf(endpoint, cap, TRAKT_API "/sync/watchlist/movies?limit=80");
    return 1;
  }
  if (!strcmp(base, "watchlist/shows")) {
    snprintf(endpoint, cap, TRAKT_API "/sync/watchlist/shows?limit=80");
    return 1;
  }
  if (!strcmp(base, "history/movies")) {
    snprintf(endpoint, cap, TRAKT_API "/sync/history/movies?limit=60");
    return 1;
  }
  if (!strcmp(base, "history/shows")) {
    snprintf(endpoint, cap, TRAKT_API "/sync/history/shows?limit=60");
    return 1;
  }
  if (!strncmp(base, "list/", 5)) {
    snprintf(endpoint, cap, TRAKT_API "/users/me/lists/%s/items?limit=80", base + 5);
    return 1;
  }
  return 0;
}

static void fetch_internal(const char *url, int skip, int pagedMode, void (*cb)(ItemList *list, int flag, void *ud),
                           void *ud) {
  char tok[512], cid[128];
  if (!traktrows_is(url) || !trakt_auth(tok, sizeof tok, cid, sizeof cid)) {
    if (cb)
      cb(NULL, 0, ud);
    return;
  }
  ensure_hidden_fetched(tok, cid);
  const char *k = url + 6; /* skip "trakt:" */

  TraktReq *r = calloc(1, sizeof *r);
  if (!r) {
    if (cb)
      cb(NULL, 0, ud);
    return;
  }
  snprintf(r->kind, sizeof r->kind, "%s", k);
  snprintf(r->tok, sizeof r->tok, "%s", tok);
  snprintf(r->cid, sizeof r->cid, "%s", cid);
  r->gen = traktGen;
  r->pagedMode = pagedMode;
  r->cb = cb;
  r->ud = ud;

  char hdr[768];
  trakt_hdr(hdr, sizeof hdr, tok, cid);

  if (!strcmp(k, "playback")) {
    if (!net_get_hdr(TRAKT_API "/sync/playback?limit=80", hdr, on_playback_step1, r)) {
      free(r);
      if (cb)
        cb(NULL, 0, ud);
    }
    return;
  }
  if (!strcmp(k, "upnext")) {
    if (watched_cache_valid(r->gen)) {
      for (int i = 0; i < nWatchedCache; i++)
        if (!is_hidden_show(watchedCache[i].it.id))
          add_merged(r, &watchedCache[i].it, watchedCache[i].ts);
      finish_merged(r);
      return;
    }
    if (!net_get_hdr(TRAKT_API "/sync/watched/shows?extended=full", hdr, on_watched_shows_resp, r)) {
      free(r);
      if (cb)
        cb(NULL, 0, ud);
    }
    return;
  }

  int pageSize = pagedMode ? 42 : 40;
  int page = (skip / pageSize) + 1;
  int canPage = 0;
  char endpoint[320];
  if (!build_trakt_endpoint(k, page, pageSize, endpoint, sizeof endpoint, &canPage)) {
    free(r);
    if (cb)
      cb(NULL, 0, ud);
    return;
  }
  r->pageSize = canPage ? pageSize : 0;
  if (!net_get_hdr(endpoint, hdr, on_trakt_resp, r)) {
    free(r);
    if (cb)
      cb(NULL, 0, ud);
  }
}

void traktrows_fetch(const char *url, void (*cb)(ItemList *list, int cached, void *ud), void *ud) {
  fetch_internal(url, 0, 0, cb, ud);
}

void traktrows_fetch_page(const char *url, int skip, void (*cb)(ItemList *list, int more, void *ud), void *ud) {
  fetch_internal(url, skip, 1, cb, ud);
}

int traktrows_user_list_count(void) {
  return nUserLists;
}

int traktrows_user_list_get(int idx, char *name, size_t ncap, char *slug, size_t scap) {
  if (idx < 0 || idx >= nUserLists)
    return 0;
  if (name && ncap)
    snprintf(name, ncap, "%s", userLists[idx].name);
  if (slug && scap)
    snprintf(slug, scap, "%s", userLists[idx].slug);
  return 1;
}

typedef struct {
  void (*cb)(int ok, void *ud);
  void *ud;
} TraktActionReq;

static void on_trakt_action(int st, const unsigned char *body, size_t len, void *ud) {
  (void)body;
  (void)len;
  TraktActionReq *r = (TraktActionReq *)ud;
  int ok = st >= 200 && st < 300;
  if (r->cb)
    r->cb(ok, r->ud);
  free(r);
}

static void trakt_post_action(const char *endpoint, const char *payload, void (*cb)(int ok, void *ud), void *ud) {
  char tok[512], cid[128], hdr[768];
  if (!trakt_auth(tok, sizeof tok, cid, sizeof cid)) {
    if (cb)
      cb(0, ud);
    return;
  }
  TraktActionReq *r = calloc(1, sizeof *r);
  if (!r) {
    if (cb)
      cb(0, ud);
    return;
  }
  r->cb = cb;
  r->ud = ud;
  snprintf(hdr, sizeof hdr, "Authorization: Bearer %s\ntrakt-api-version: 2\ntrakt-api-key: %s", tok, cid);
  if (!net_post_hdr_t(endpoint, payload, "application/json", hdr, 15000, on_trakt_action, r)) {
    free(r);
    if (cb)
      cb(0, ud);
  }
}

void traktrows_watchlist_set(const char *type, const char *imdb, int add, void (*cb)(int ok, void *ud), void *ud) {
  if (!imdb || !*imdb) {
    if (cb)
      cb(0, ud);
    return;
  }
  const char *arrKey = type && !strcmp(type, "series") ? "shows" : "movies";
  char body[256];
  snprintf(body, sizeof body, "{\"%s\":[{\"ids\":{\"imdb\":\"%s\"}}]}", arrKey, imdb);
  trakt_post_action(add ? TRAKT_API "/sync/watchlist" : TRAKT_API "/sync/watchlist/remove", body, cb, ud);
}

void traktrows_rate(const char *type, const char *imdb, int rating, void (*cb)(int ok, void *ud), void *ud) {
  if (!imdb || !*imdb) {
    if (cb)
      cb(0, ud);
    return;
  }
  const char *arrKey = type && !strcmp(type, "series") ? "shows" : "movies";
  char body[256];
  if (rating >= 1 && rating <= 10) {
    snprintf(body, sizeof body, "{\"%s\":[{\"rating\":%d,\"ids\":{\"imdb\":\"%s\"}}]}", arrKey, rating, imdb);
    trakt_post_action(TRAKT_API "/sync/ratings", body, cb, ud);
    /* CUSTOM_FORK: rating a title in CinePaulo also automatically marks it as watched on Trakt */
    char hbody[256];
    snprintf(hbody, sizeof hbody, "{\"%s\":[{\"ids\":{\"imdb\":\"%s\"}}]}", arrKey, imdb);
    trakt_post_action(TRAKT_API "/sync/history", hbody, NULL, NULL);
  } else {
    snprintf(body, sizeof body, "{\"%s\":[{\"ids\":{\"imdb\":\"%s\"}}]}", arrKey, imdb);
    trakt_post_action(TRAKT_API "/sync/ratings/remove", body, cb, ud);
  }
}

void traktrows_list_add(const char *slug, const char *type, const char *imdb, void (*cb)(int ok, void *ud), void *ud) {
  if (!slug || !*slug || !imdb || !*imdb) {
    if (cb)
      cb(0, ud);
    return;
  }
  const char *arrKey = type && !strcmp(type, "series") ? "shows" : "movies";
  char ep[256], body[256];
  snprintf(ep, sizeof ep, TRAKT_API "/users/me/lists/%s/items", slug);
  snprintf(body, sizeof body, "{\"%s\":[{\"ids\":{\"imdb\":\"%s\"}}]}", arrKey, imdb);
  trakt_post_action(ep, body, cb, ud);
}

void traktrows_list_remove(const char *slug, const char *type, const char *imdb, void (*cb)(int ok, void *ud), void *ud) {
  if (!slug || !*slug || !imdb || !*imdb) {
    if (cb)
      cb(0, ud);
    return;
  }
  const char *arrKey = type && !strcmp(type, "series") ? "shows" : "movies";
  char ep[256], body[256];
  snprintf(ep, sizeof ep, TRAKT_API "/users/me/lists/%s/items/remove", slug);
  snprintf(body, sizeof body, "{\"%s\":[{\"ids\":{\"imdb\":\"%s\"}}]}", arrKey, imdb);
  trakt_post_action(ep, body, cb, ud);
}

typedef struct {
  unsigned gen;
  void (*cb)(int ok, const char *slug, void *ud);
  void *ud;
} TraktCreateReq;

static void on_list_created(int st, const unsigned char *body, size_t len, void *ud) {
  (void)len;
  TraktCreateReq *r = (TraktCreateReq *)ud;
  int ok = st >= 200 && st < 300;
  char slug[96] = "";
  if (ok && body && r->gen == traktGen) {
    cJSON *obj = net_json(body);
    if (cJSON_IsObject(obj)) {
      const char *nm = js_str(obj, "name", "");
      const char *sl = js_str(js_obj(obj, "ids"), "slug", "");
      if (*sl)
        snprintf(slug, sizeof slug, "%s", sl);
      if (*nm && *sl && nUserLists < MAX_CUSTOM_LISTS) {
        int exists = 0;
        for (int i = 0; i < nUserLists; i++)
          if (!strcmp(userLists[i].slug, sl))
            exists = 1;
        if (!exists) {
          snprintf(userLists[nUserLists].name, sizeof userLists[0].name, "%s", nm);
          snprintf(userLists[nUserLists].slug, sizeof userLists[0].slug, "%s", sl);
          nUserLists++;
        }
        listsLoaded = 1;
        listsVersion++;
      }
    }
    net_json_free(obj);
  }
  if (r->cb)
    r->cb(ok && slug[0] != 0, slug, r->ud);
  free(r);
}

void traktrows_list_create(const char *name, const char *privacy, void (*cb)(int ok, const char *slug, void *ud), void *ud) {
  char tok[512], cid[128], hdr[768];
  if (!name || !*name || !trakt_auth(tok, sizeof tok, cid, sizeof cid)) {
    if (cb)
      cb(0, "", ud);
    return;
  }
  cJSON *obj = cJSON_CreateObject();
  if (!obj) {
    if (cb)
      cb(0, "", ud);
    return;
  }
  cJSON_AddStringToObject(obj, "name", name);
  cJSON_AddStringToObject(obj, "privacy", (privacy && *privacy) ? privacy : "private");
  cJSON_AddBoolToObject(obj, "display_numbers", 0);
  cJSON_AddBoolToObject(obj, "allow_comments", 1);
  char *payload = cJSON_PrintUnformatted(obj);
  cJSON_Delete(obj);
  if (!payload) {
    if (cb)
      cb(0, "", ud);
    return;
  }
  TraktCreateReq *r = calloc(1, sizeof *r);
  if (!r) {
    free(payload);
    if (cb)
      cb(0, "", ud);
    return;
  }
  r->gen = traktGen;
  r->cb = cb;
  r->ud = ud;
  snprintf(hdr, sizeof hdr, "Authorization: Bearer %s\ntrakt-api-version: 2\ntrakt-api-key: %s", tok, cid);
  if (!net_post_hdr_t(TRAKT_API "/users/me/lists", payload, "application/json", hdr, 15000, on_list_created, r)) {
    free(r);
    if (cb)
      cb(0, "", ud);
  }
  free(payload);
}
