/* CUSTOM_FORK: Per-profile Trakt tab rows (Continue Watching + Up Next matching Trakt Web, Watchlist, History, Recommendations, Lists) */
#include "core/traktrows.h"
#include "core/history.h"
#include "core/i18n.h"
#include "core/json.h"
#include "core/net.h"
#include "core/store.h"
#include "cJSON.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define TRAKT_API "https://api.trakt.tv"
#define MAX_CUSTOM_LISTS 10
#define MAX_HIDDEN_SHOWS 128
#define MAX_ROW_ITEMS 100

typedef struct {
  char name[72];
  char slug[96];
} TraktUserList;

static TraktUserList userLists[MAX_CUSTOM_LISTS];
static int nUserLists;
static int listsLoaded, listsLoading;
static char hiddenImdb[MAX_HIDDEN_SHOWS][24];
static int nHiddenShows;
static int hiddenLoaded, hiddenLoading;
static unsigned traktGen = 1;
static void (*listsCb)(void);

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

void traktrows_forget(void) {
  traktGen++;
  nUserLists = 0;
  listsLoaded = 0;
  listsLoading = 0;
  nHiddenShows = 0;
  hiddenLoaded = 0;
  hiddenLoading = 0;
  listsCb = NULL;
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
  net_get_hdr(TRAKT_API "/users/hidden/progress_watched?type=show&limit=100", hdr, on_hidden_shows,
              (void *)(uintptr_t)traktGen);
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

int traktrows_defs(CatalogDef *out, int max) {
  if (!traktrows_available())
    return 0;
  int n = 0;
  add_def(out, &n, max, T("Trakt Continue Watching"), "movie", "trakt:playback");
  add_def(out, &n, max, T("Trakt Watch Next (Shows)"), "series", "trakt:upnext");
  add_def(out, &n, max, T("Trakt Watchlist \xe2\x80\x94 Movies"), "movie", "trakt:watchlist/movies");
  add_def(out, &n, max, T("Trakt Watchlist \xe2\x80\x94 Series"), "series", "trakt:watchlist/shows");
  add_def(out, &n, max, T("Trakt History \xe2\x80\x94 Movies"), "movie", "trakt:history/movies");
  add_def(out, &n, max, T("Trakt History \xe2\x80\x94 Series"), "series", "trakt:history/shows");
  add_def(out, &n, max, T("Trakt For You \xe2\x80\x94 Movies"), "movie", "trakt:recommendations/movies");
  add_def(out, &n, max, T("Trakt For You \xe2\x80\x94 Series"), "series", "trakt:recommendations/shows");
  for (int i = 0; i < nUserLists && n < max; i++) {
    char title[96], url[160];
    snprintf(title, sizeof title, "%s", T1("Trakt List: {s}", "s", userLists[i].name));
    snprintf(url, sizeof url, "trakt:list/%s", userLists[i].slug);
    add_def(out, &n, max, title, "movie", url);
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
    if (nUserLists > 0 && listsCb)
      listsCb();
  }
  net_json_free(arr);
}

void traktrows_refresh_lists(void (*on_lists_ready)(void)) {
  char tok[512], cid[128];
  if (!trakt_auth(tok, sizeof tok, cid, sizeof cid))
    return;
  ensure_hidden_fetched(tok, cid);
  if (listsLoaded || listsLoading)
    return;
  listsLoading = 1;
  listsCb = on_lists_ready;
  char hdr[768];
  trakt_hdr(hdr, sizeof hdr, tok, cid);
  net_get_hdr(TRAKT_API "/users/me/lists", hdr, on_user_lists, (void *)(uintptr_t)traktGen);
}

typedef struct {
  Item it;
  char ts[32]; /* ISO-8601 timestamp (paused_at / last_watched_at) for newest-first sorting */
} DatedItem;

static int cmp_dated_desc(const void *a, const void *b) {
  const DatedItem *da = (const DatedItem *)a;
  const DatedItem *db = (const DatedItem *)b;
  return strcmp(db->ts, da->ts);
}

typedef struct {
  char kind[128];
  char tok[512];
  char cid[128];
  unsigned gen;
  void (*cb)(ItemList *list, int cached, void *ud);
  void *ud;
  DatedItem *merged;
  int nMerged;
  int capMerged;
} TraktReq;

static void fill_from_trakt_obj(Item *it, const cJSON *entry, const char *defType) {
  memset(it, 0, sizeof *it);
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

/* Count watched regular episodes (season > 0) and find the highest watched S:E for a /sync/watched/shows entry.
   Returns 1 if the show still has unwatched aired episodes (matching Trakt Web's Continue Watching / Up Next). */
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
      continue; /* ignore Specials (season 0), matching Trakt Web Up Next */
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
  /* Skip shows where every aired episode has already been watched */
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
  r->cb(list && list->n > 0 ? list : NULL, 0, r->ud);
  if (list && list->n <= 0) {
    free(list->items);
    free(list);
  }
  free(r);
}

static void on_watched_shows_resp(int st, const unsigned char *body, size_t len, void *ud) {
  (void)len;
  TraktReq *r = (TraktReq *)ud;
  if (r->gen != traktGen) {
    free(r->merged);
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
        char ts[32];
        if (watched_show_to_item(entry, &it, ts, sizeof ts))
          add_merged(r, &it, ts);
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
  /* Step 2: merge all in-progress watched shows (matching Trakt Web Continue Watching!) */
  char hdr[768];
  trakt_hdr(hdr, sizeof hdr, r->tok, r->cid);
  net_get_hdr(TRAKT_API "/sync/watched/shows?extended=full", hdr, on_watched_shows_resp, r);
}

static void on_trakt_resp(int st, const unsigned char *body, size_t len, void *ud) {
  (void)len;
  TraktReq *r = (TraktReq *)ud;
  if (r->gen != traktGen || st != 200 || !body) {
    r->cb(NULL, 0, r->ud);
    free(r);
    return;
  }
  cJSON *arr = net_json(body);
  ItemList *list = calloc(1, sizeof *list);
  if (!list || !cJSON_IsArray(arr)) {
    free(list);
    net_json_free(arr);
    r->cb(NULL, 0, r->ud);
    free(r);
    return;
  }
  int cap = cJSON_GetArraySize(arr);
  if (cap > MAX_ROW_ITEMS)
    cap = MAX_ROW_ITEMS;
  list->items = calloc((size_t)(cap + 1), sizeof(Item));
  list->total = cap;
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
  r->cb(list, 0, r->ud);
  free(r);
}

void traktrows_fetch(const char *url, void (*cb)(ItemList *list, int cached, void *ud), void *ud) {
  char tok[512], cid[128];
  if (!traktrows_is(url) || !trakt_auth(tok, sizeof tok, cid, sizeof cid)) {
    cb(NULL, 0, ud);
    return;
  }
  ensure_hidden_fetched(tok, cid);
  const char *k = url + 6; /* skip "trakt:" */

  TraktReq *r = calloc(1, sizeof *r);
  if (!r) {
    cb(NULL, 0, ud);
    return;
  }
  snprintf(r->kind, sizeof r->kind, "%s", k);
  snprintf(r->tok, sizeof r->tok, "%s", tok);
  snprintf(r->cid, sizeof r->cid, "%s", cid);
  r->gen = traktGen;
  r->cb = cb;
  r->ud = ud;

  char hdr[768];
  trakt_hdr(hdr, sizeof hdr, tok, cid);

  if (!strcmp(k, "playback")) {
    net_get_hdr(TRAKT_API "/sync/playback?limit=100", hdr, on_playback_step1, r);
    return;
  }
  if (!strcmp(k, "upnext")) {
    net_get_hdr(TRAKT_API "/sync/watched/shows?extended=full", hdr, on_watched_shows_resp, r);
    return;
  }

  char endpoint[256];
  if (!strcmp(k, "watchlist/movies"))
    snprintf(endpoint, sizeof endpoint, TRAKT_API "/sync/watchlist/movies?limit=80");
  else if (!strcmp(k, "watchlist/shows"))
    snprintf(endpoint, sizeof endpoint, TRAKT_API "/sync/watchlist/shows?limit=80");
  else if (!strcmp(k, "history/movies"))
    snprintf(endpoint, sizeof endpoint, TRAKT_API "/sync/history/movies?limit=80");
  else if (!strcmp(k, "history/shows"))
    snprintf(endpoint, sizeof endpoint, TRAKT_API "/sync/history/shows?limit=80");
  else if (!strcmp(k, "recommendations/movies"))
    snprintf(endpoint, sizeof endpoint, TRAKT_API "/recommendations/movies?limit=40");
  else if (!strcmp(k, "recommendations/shows"))
    snprintf(endpoint, sizeof endpoint, TRAKT_API "/recommendations/shows?limit=40");
  else if (!strncmp(k, "list/", 5))
    snprintf(endpoint, sizeof endpoint, TRAKT_API "/users/me/lists/%s/items?limit=80", k + 5);
  else {
    free(r);
    cb(NULL, 0, ud);
    return;
  }

  net_get_hdr(endpoint, hdr, on_trakt_resp, r);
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
  if (rating >= 1 && rating <= 10)
    snprintf(body, sizeof body, "{\"%s\":[{\"rating\":%d,\"ids\":{\"imdb\":\"%s\"}}]}", arrKey, rating, imdb);
  else
    snprintf(body, sizeof body, "{\"%s\":[{\"ids\":{\"imdb\":\"%s\"}}]}", arrKey, imdb);
  trakt_post_action(rating >= 1 && rating <= 10 ? TRAKT_API "/sync/ratings" : TRAKT_API "/sync/ratings/remove", body, cb, ud);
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
