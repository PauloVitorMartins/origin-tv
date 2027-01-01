/* CUSTOM_FORK: Per-profile Trakt tab rows, Home/Movies/Shows suggestions, Discover pagination + genres, Watchlist, ratings & lists */
#include "core/traktrows.h"
#include "core/app.h"
#include "core/cloudsync.h" /* CUSTOM_FORK: trigger token refresh pull on Trakt 401/expiry */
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
#include <time.h>

#define TRAKT_API "https://api.trakt.tv"
#define TRAKT_AUTH_TOKEN "https://auth.trakt.tv/oauth/token"
#define ACT_POLL_SEC 75.0 /* ~600 B /sync/last_activities every 75s = 4 reqs/5min (limit is 1000/5min) */
#define MAX_CUSTOM_LISTS 24
#define MAX_HIDDEN_SHOWS 128
#define MAX_SEEDS 3
#define MAX_ROW_ITEMS 80
#define MAX_PB_CACHE 160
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

typedef struct {
  long long playbackId; /* Trakt numeric playback session ID (for DELETE /sync/playback/{id}) */
  char imdb[24];
  char type[12];
  char videoId[48]; /* "tt123456:S:E" for episodes, or "tt123456" for movies */
  char title[96];
  int year;
  int season;
  int episode;
  float progressPct; /* 0..100 */
  double pausedAtMs; /* epoch ms (or future sentinel when opened directly from a Trakt CW card) */
} TraktPlayback;

typedef struct {
  unsigned key; /* (season << 16) | ep */
  double atSec; /* epoch seconds from Trakt last_watched_at */
} TraktWatchedEp;

typedef struct {
  char imdb[24];
  int tmdbId;
  TraktWatchedEp *eps;
  int neps;
  int fullyWatched; /* 1 when aired_episodes > 0 && watched >= aired_episodes */
  char nextVid[48]; /* exact "tt...:S:E" from /shows/{imdb}/progress/watched */
} TraktWatchedShow;

typedef struct {
  char imdb[24];
  int tmdbId;
  double atSec;
} TraktWatchedMovie;

typedef struct {
  char imdb[24];
  int tmdbId;
  int scope; /* TRAKT_SCOPE_MOVIE..TRAKT_SCOPE_EPISODE */
  int season;
  int episode;
  int rating; /* 1..10 */
} TraktRatingEntry;

#define MAX_WATCHED_MOVIES 1024
#define MAX_TRAKT_RATINGS 2048
#define RECENT_WATCH_SEC (30.0 * 86400.0) /* 30-day anti-duplicate window */
static TraktUserList userLists[MAX_CUSTOM_LISTS];
static int nUserLists;
static int listsLoaded, listsLoading;
static unsigned listsVersion = 1;
static unsigned watchedVersion = 1;
static char hiddenImdb[MAX_HIDDEN_SHOWS][24];
static int nHiddenShows;
static int hiddenLoaded, hiddenLoading;
static TraktSeed movieSeeds[MAX_SEEDS], showSeeds[MAX_SEEDS];
static int nMovieSeeds, nShowSeeds;
static int seedsLoaded, seedsPending;
static unsigned traktGen = 1;
static void (*listsCb)(void);

/* Shared in-memory caches for /sync/watched/shows?extended=full, /sync/watched/movies, /sync/playback & /sync/ratings */
static DatedItem *watchedCache;
static int nWatchedCache;
static double watchedCacheAt;
static unsigned watchedCacheGen;
static TraktWatchedShow *wsList;
static int nWsList, capWsList;
static int wsLoaded;
static TraktWatchedMovie watchedMovies[MAX_WATCHED_MOVIES];
static int nWatchedMovies;
static int watchedMoviesLoaded;
static int pendingReconcileNotify; /* CUSTOM_FORK: show toast after manual Sync with Trakt history */
static int lastReconcileGen = -1;  /* CUSTOM_FORK: auto-reconcile once per Trakt sync generation */
static void traktrows_maybe_auto_reconcile(void);
static TraktRatingEntry *traktRatings;
static int nTraktRatings, capTraktRatings;
static int ratingsLoaded, ratingsLoading;
static TraktPlayback pbCache[MAX_PB_CACHE];
static int nPbCache;
static int pbLoaded;
static double pbWarmAt;
static int pbWarming;
static char showProgInflight[24];

/* CUSTOM_FORK: /sync/last_activities lightweight real-time sync state + 401/PKCE refresh */
static double actLastAt;
static double actForceAt;
static int actInflight;
static int actInitialized;
static char actMovW[32], actMovP[32], actMovR[32];
static char actEpW[32], actEpP[32], actEpR[32];
static char actSeR[32], actShR[32], actLists[32];
static double authRefreshAt;
static int authRefreshing;

static double iso_to_epoch_ms(const char *s) {
  if (!s || !*s)
    return 0;
  struct tm tm;
  memset(&tm, 0, sizeof tm);
  int ms = 0;
  if (sscanf(s, "%d-%d-%dT%d:%d:%d.%d", &tm.tm_year, &tm.tm_mon, &tm.tm_mday, &tm.tm_hour, &tm.tm_min, &tm.tm_sec,
             &ms) >= 6) {
    tm.tm_year -= 1900;
    tm.tm_mon -= 1;
    return (double)timegm(&tm) * 1000.0 + ms;
  }
  return 0;
}

static void ratings_clear(void) {
  free(traktRatings);
  traktRatings = NULL;
  nTraktRatings = 0;
  capTraktRatings = 0;
  ratingsLoaded = 0;
  ratingsLoading = 0;
}

static void ratings_upsert_tmdb(const char *imdb, int tmdbId, int scope, int season, int episode, int rating) {
  if (!imdb || !*imdb)
    return;
  if (scope == TRAKT_SCOPE_MOVIE || scope == TRAKT_SCOPE_SHOW)
    season = episode = 0;
  else if (scope == TRAKT_SCOPE_SEASON)
    episode = 0;
  for (int i = 0; i < nTraktRatings; i++) {
    if (traktRatings[i].scope == scope && traktRatings[i].season == season && traktRatings[i].episode == episode &&
        !strcmp(traktRatings[i].imdb, imdb)) {
      if (rating >= 1 && rating <= 10) {
        traktRatings[i].rating = rating;
        if (tmdbId > 0)
          traktRatings[i].tmdbId = tmdbId;
      } else {
        traktRatings[i] = traktRatings[nTraktRatings - 1];
        nTraktRatings--;
      }
      watchedVersion++;
      return;
    }
  }
  if (rating < 1 || rating > 10 || nTraktRatings >= MAX_TRAKT_RATINGS)
    return;
  if (nTraktRatings >= capTraktRatings) {
    int nc = capTraktRatings ? capTraktRatings * 2 : 64;
    if (nc > MAX_TRAKT_RATINGS)
      nc = MAX_TRAKT_RATINGS;
    TraktRatingEntry *nr = realloc(traktRatings, (size_t)nc * sizeof *nr);
    if (!nr)
      return;
    traktRatings = nr;
    capTraktRatings = nc;
  }
  TraktRatingEntry *e = &traktRatings[nTraktRatings++];
  snprintf(e->imdb, sizeof e->imdb, "%s", imdb);
  e->tmdbId = tmdbId;
  e->scope = scope;
  e->season = season;
  e->episode = episode;
  e->rating = rating;
  watchedVersion++;
}

static void ratings_upsert(const char *imdb, int scope, int season, int episode, int rating) {
  ratings_upsert_tmdb(imdb, 0, scope, season, episode, rating);
}

const char *traktrows_imdb_for_tmdb(int tmdbId, int isSeries) {
  if (tmdbId <= 0 || !traktrows_available())
    return NULL;
  if (isSeries) {
    for (int i = 0; i < nWsList; i++)
      if (wsList[i].tmdbId == tmdbId && wsList[i].imdb[0])
        return wsList[i].imdb;
    for (int i = 0; i < nTraktRatings; i++)
      if (traktRatings[i].tmdbId == tmdbId && traktRatings[i].scope != TRAKT_SCOPE_MOVIE && traktRatings[i].imdb[0])
        return traktRatings[i].imdb;
  } else {
    for (int i = 0; i < nWatchedMovies; i++)
      if (watchedMovies[i].tmdbId == tmdbId && watchedMovies[i].imdb[0])
        return watchedMovies[i].imdb;
    for (int i = 0; i < nTraktRatings; i++)
      if (traktRatings[i].tmdbId == tmdbId && traktRatings[i].scope == TRAKT_SCOPE_MOVIE && traktRatings[i].imdb[0])
        return traktRatings[i].imdb;
  }
  return NULL;
}

int traktrows_rating_of(const char *imdb, int scope, int season, int episode) {
  if (!traktrows_available() || !imdb || !*imdb)
    return 0;
  if (scope == TRAKT_SCOPE_MOVIE || scope == TRAKT_SCOPE_SHOW)
    season = episode = 0;
  else if (scope == TRAKT_SCOPE_SEASON)
    episode = 0;
  for (int i = 0; i < nTraktRatings; i++) {
    if (traktRatings[i].scope == scope && traktRatings[i].season == season && traktRatings[i].episode == episode &&
        !strcmp(traktRatings[i].imdb, imdb))
      return traktRatings[i].rating;
  }
  return 0;
}

int traktrows_effective_rating(const char *imdb, int isSeries, int *isAvgOut) {
  if (isAvgOut)
    *isAvgOut = 0;
  if (!traktrows_available() || !imdb || !*imdb)
    return 0;
  if (!isSeries)
    return traktrows_rating_of(imdb, TRAKT_SCOPE_MOVIE, 0, 0);
  int showRt = traktrows_rating_of(imdb, TRAKT_SCOPE_SHOW, 0, 0);
  if (showRt > 0)
    return showRt;
  /* Tier 2: average of all rated seasons */
  int sum = 0, cnt = 0;
  for (int i = 0; i < nTraktRatings; i++) {
    if (traktRatings[i].scope == TRAKT_SCOPE_SEASON && !strcmp(traktRatings[i].imdb, imdb) &&
        traktRatings[i].rating >= 1 && traktRatings[i].rating <= 10) {
      sum += traktRatings[i].rating;
      cnt++;
    }
  }
  if (cnt > 0) {
    int avg = (sum * 2 + cnt) / (cnt * 2);
    if (avg < 1)
      avg = 1;
    if (avg > 10)
      avg = 10;
    if (isAvgOut)
      *isAvgOut = 1;
    return avg;
  }
  /* Tier 3: average of all rated episodes of this series */
  sum = 0;
  cnt = 0;
  for (int i = 0; i < nTraktRatings; i++) {
    if (traktRatings[i].scope == TRAKT_SCOPE_EPISODE && !strcmp(traktRatings[i].imdb, imdb) &&
        traktRatings[i].rating >= 1 && traktRatings[i].rating <= 10) {
      sum += traktRatings[i].rating;
      cnt++;
    }
  }
  if (cnt <= 0)
    return 0;
  int avg = (sum * 2 + cnt) / (cnt * 2);
  if (avg < 1)
    avg = 1;
  if (avg > 10)
    avg = 10;
  if (isAvgOut)
    *isAvgOut = 2;
  return avg;
}

int traktrows_effective_season_rating(const char *imdb, int season, int *isAvgOut) {
  if (isAvgOut)
    *isAvgOut = 0;
  if (!traktrows_available() || !imdb || !*imdb || season <= 0)
    return 0;
  int seRt = traktrows_rating_of(imdb, TRAKT_SCOPE_SEASON, season, 0);
  if (seRt > 0)
    return seRt;
  int sum = 0, cnt = 0;
  for (int i = 0; i < nTraktRatings; i++) {
    if (traktRatings[i].scope == TRAKT_SCOPE_EPISODE && traktRatings[i].season == season &&
        !strcmp(traktRatings[i].imdb, imdb) && traktRatings[i].rating >= 1 && traktRatings[i].rating <= 10) {
      sum += traktRatings[i].rating;
      cnt++;
    }
  }
  if (cnt <= 0)
    return 0;
  int avg = (sum * 2 + cnt) / (cnt * 2);
  if (avg < 1)
    avg = 1;
  if (avg > 10)
    avg = 10;
  if (isAvgOut)
    *isAvgOut = 1;
  return avg;
}

static void ws_list_clear(void) {
  for (int i = 0; i < nWsList; i++)
    free(wsList[i].eps);
  free(wsList);
  wsList = NULL;
  nWsList = 0;
  capWsList = 0;
}

static TraktWatchedShow *ws_find_or_add(const char *imdb) {
  if (!imdb || !*imdb)
    return NULL;
  for (int i = 0; i < nWsList; i++)
    if (!strcmp(wsList[i].imdb, imdb))
      return &wsList[i];
  if (nWsList >= capWsList) {
    int nc = capWsList ? capWsList * 2 : 64;
    TraktWatchedShow *nw = realloc(wsList, (size_t)nc * sizeof *nw);
    if (!nw)
      return NULL;
    wsList = nw;
    capWsList = nc;
  }
  TraktWatchedShow *s = &wsList[nWsList++];
  memset(s, 0, sizeof *s);
  snprintf(s->imdb, sizeof s->imdb, "%s", imdb);
  return s;
}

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

unsigned traktrows_watched_version(void) {
  return watchedVersion;
}

static void list_mem_clear(void);
void traktrows_forget(void) {
  traktGen++;
  list_mem_clear();
  nUserLists = 0;
  listsLoaded = 0;
  listsLoading = 0;
  listsVersion++;
  watchedVersion++;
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
  ws_list_clear();
  wsLoaded = 0;
  ratings_clear();
  nWatchedMovies = 0;
  watchedMoviesLoaded = 0;
  nPbCache = 0;
  pbLoaded = 0;
  pbWarmAt = 0;
  pbWarming = 0;
  showProgInflight[0] = 0;
  actLastAt = 0;
  actForceAt = 0;
  actInflight = 0;
  actInitialized = 0;
  actMovW[0] = actMovP[0] = actMovR[0] = 0;
  actEpW[0] = actEpP[0] = actEpR[0] = 0;
  actSeR[0] = actShR[0] = actLists[0] = 0;
  authRefreshAt = 0;
  authRefreshing = 0;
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

/* CUSTOM_FORK: Dedicated Trakt tab is 100% personal — Continue Watching, Watch Next, personalized recs,
   "Because you watched", and History. Public Trending/Popular/Box Office/Anticipated live in Movies, Shows & Discover,
   and Watchlist + personal Trakt lists live exclusively in My List. Zero duplication across tabs! */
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
  /* CUSTOM_FORK: Trakt History moved to the dedicated History tab (no duplicate history rows here) */
  return n;
}

/* CUSTOM_FORK: Home adds personalized Trakt For You + "Because you watched" rows right alongside TMDB For You. */
int traktrows_home_defs(CatalogDef *out, int max) {
  if (!traktrows_available() || max <= 0)
    return 0;
  traktrows_warm_playback();
  int n = 0;
  add_def(out, &n, max, T("Trakt For You \xe2\x80\x94 Movies"), "movie", "trakt:recommendations/movies");
  add_def(out, &n, max, T("Trakt For You \xe2\x80\x94 Series"), "series", "trakt:recommendations/shows");
  if (nMovieSeeds > 0 && n < max) {
    char t[128], u[96];
    snprintf(t, sizeof t, "%s", T1("Because you watched {s}", "s", movieSeeds[0].title));
    snprintf(u, sizeof u, "trakt:related/movies/%s", movieSeeds[0].imdb);
    add_def(out, &n, max, t, "movie", u);
  }
  if (nShowSeeds > 0 && n < max) {
    char t[128], u[96];
    snprintf(t, sizeof t, "%s", T1("Because you watched {s}", "s", showSeeds[0].title));
    snprintf(u, sizeof u, "trakt:related/shows/%s", showSeeds[0].imdb);
    add_def(out, &n, max, t, "series", u);
  }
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
  return wsLoaded && watchedCache && watchedCacheGen == gen && nWatchedCache > 0 &&
         (app_now() - watchedCacheAt) < WATCHED_CACHE_TTL;
}

static void pb_cache_remove_entry(const char *imdb, const char *videoId) {
  if (!imdb || !*imdb)
    return;
  const char *vid = (videoId && *videoId) ? videoId : imdb;
  for (int i = 0; i < nPbCache;) {
    if (!strcmp(pbCache[i].imdb, imdb) && (!videoId || !*videoId || !strcmp(pbCache[i].videoId, vid)))
      pbCache[i] = pbCache[--nPbCache];
    else
      i++;
  }
}

static void pb_cache_upsert_full(long long playbackId, const char *imdb, const char *type, const char *videoId,
                                 const char *title, int year, int se, int ep, float progressPct, double pausedAtMs,
                                 int overwrite) {
  if (!imdb || !*imdb)
    return;
  const char *vid = (videoId && *videoId) ? videoId : imdb;
  for (int i = 0; i < nPbCache; i++) {
    if (!strcmp(pbCache[i].imdb, imdb) && !strcmp(pbCache[i].videoId, vid)) {
      if (playbackId > 0)
        pbCache[i].playbackId = playbackId;
      if (title && *title)
        snprintf(pbCache[i].title, sizeof pbCache[0].title, "%s", title);
      if (year > 1880)
        pbCache[i].year = year;
      if (se > 0)
        pbCache[i].season = se;
      if (ep > 0)
        pbCache[i].episode = ep;
      if (overwrite || pausedAtMs >= pbCache[i].pausedAtMs || pbCache[i].pausedAtMs <= 0) {
        pbCache[i].progressPct = progressPct;
        pbCache[i].pausedAtMs = pausedAtMs;
        if (type && *type)
          snprintf(pbCache[i].type, sizeof pbCache[0].type, "%s", type);
      }
      return;
    }
  }
  int slot = nPbCache < MAX_PB_CACHE ? nPbCache++ : MAX_PB_CACHE - 1;
  memset(&pbCache[slot], 0, sizeof pbCache[slot]);
  pbCache[slot].playbackId = playbackId;
  snprintf(pbCache[slot].imdb, sizeof pbCache[0].imdb, "%s", imdb);
  snprintf(pbCache[slot].type, sizeof pbCache[0].type, "%s", type && *type ? type : "movie");
  snprintf(pbCache[slot].videoId, sizeof pbCache[0].videoId, "%s", vid);
  if (title && *title)
    snprintf(pbCache[slot].title, sizeof pbCache[0].title, "%s", title);
  pbCache[slot].year = year;
  pbCache[slot].season = se;
  pbCache[slot].episode = ep;
  pbCache[slot].progressPct = progressPct;
  pbCache[slot].pausedAtMs = pausedAtMs;
}

static void pb_cache_upsert(const char *imdb, const char *type, const char *videoId, float progressPct, double pausedAtMs,
                            int overwrite) {
  pb_cache_upsert_full(0, imdb, type, videoId, NULL, 0, 0, 0, progressPct, pausedAtMs, overwrite);
}

static void parse_watched_shows_into_cache(const cJSON *arr, unsigned gen, TraktReq *r) {
  DatedItem *fresh = NULL;
  int nFresh = 0, capFresh = 0;
  int totalShows = cJSON_GetArraySize(arr);
  TraktWatchedShow *nws = totalShows > 0 ? calloc((size_t)totalShows, sizeof *nws) : NULL;
  int nW = 0;
  const cJSON *entry;
  cJSON_ArrayForEach(entry, arr) {
    /* Record every watched episode for every show (even finished shows) so detail.c & progress bars match Trakt */
    const cJSON *show = js_obj(entry, "show");
    const char *imdb = show ? js_str(js_obj(show, "ids"), "imdb", "") : "";
    if (nws && *imdb && nW < totalShows) {
      int epCount = 0;
      const cJSON *seasons = js_arr(entry, "seasons"), *s;
      cJSON_ArrayForEach(s, seasons) {
        int sn = (int)js_num(s, "number", 0);
        if (sn <= 0)
          continue;
        epCount += cJSON_GetArraySize(js_arr(s, "episodes"));
      }
      if (epCount > 0) {
        TraktWatchedEp *eps = malloc((size_t)epCount * sizeof *eps);
        if (eps) {
          int ei = 0;
          cJSON_ArrayForEach(s, seasons) {
            int sn = (int)js_num(s, "number", 0);
            if (sn <= 0)
              continue;
            const cJSON *el = js_arr(s, "episodes"), *e;
            cJSON_ArrayForEach(e, el) {
              int en = (int)js_num(e, "number", 0);
              if (en > 0 && ei < epCount) {
                eps[ei].key = ((unsigned)(sn & 0xffff) << 16) | (unsigned)(en & 0xffff);
                eps[ei].atSec = iso_to_epoch_ms(js_str(e, "last_watched_at", "")) / 1000.0;
                ei++;
              }
            }
          }
          snprintf(nws[nW].imdb, sizeof nws[0].imdb, "%s", imdb);
          nws[nW].tmdbId = (int)js_num(js_obj(show, "ids"), "tmdb", 0);
          nws[nW].eps = eps;
          nws[nW].neps = ei;
          int aired = (int)js_num(show, "aired_episodes", 0);
          nws[nW].fullyWatched = (aired > 0 && ei >= aired) ? 1 : 0;
          nW++;
        }
      }
    }
    /* Collect ALL unfinished shows first, THEN sort newest-first so no recent show past index 80 is ever dropped! */
    Item it;
    char ts[32];
    if (watched_show_to_item(entry, &it, ts, sizeof ts)) {
      if (r)
        add_merged(r, &it, ts);
      if (nFresh >= capFresh) {
        int nc = capFresh ? capFresh * 2 : 64;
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
  if (nws) {
    /* Preserve any per-show nextVid fetched via /shows/{imdb}/progress/watched */
    for (int i = 0; i < nW; i++) {
      for (int j = 0; j < nWsList; j++) {
        if (!strcmp(wsList[j].imdb, nws[i].imdb) && wsList[j].nextVid[0]) {
          snprintf(nws[i].nextVid, sizeof nws[0].nextVid, "%s", wsList[j].nextVid);
          break;
        }
      }
    }
    ws_list_clear();
    wsList = nws;
    nWsList = nW;
    capWsList = totalShows;
    wsLoaded = 1;
    watchedVersion++;
  } else {
    ws_list_clear();
    wsLoaded = 1;
    watchedVersion++;
  }
  traktrows_maybe_auto_reconcile();
  if (fresh) {
    if (nFresh > 1)
      qsort(fresh, (size_t)nFresh, sizeof(DatedItem), cmp_dated_desc);
    if (nFresh > MAX_ROW_ITEMS)
      nFresh = MAX_ROW_ITEMS;
    free(watchedCache);
    watchedCache = fresh;
    nWatchedCache = nFresh;
    watchedCacheAt = app_now();
    watchedCacheGen = gen;
  } else {
    free(watchedCache);
    watchedCache = NULL;
    nWatchedCache = 0;
    watchedCacheAt = app_now();
    watchedCacheGen = gen;
  }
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
    if (cJSON_IsArray(arr))
      parse_watched_shows_into_cache(arr, r->gen, r);
    net_json_free(arr);
  }
  finish_merged(r);
}

static void parse_playback_into_cache(const cJSON *arr, TraktReq *r, int replaceAll) {
  if (replaceAll)
    nPbCache = 0;
  const cJSON *entry;
  cJSON_ArrayForEach(entry, arr) {
    Item it;
    fill_from_trakt_obj(&it, entry, "movie");
    if (!it.id[0])
      continue;
    long long pbId = (long long)js_num(entry, "id", 0);
    const char *ts = js_str(entry, "paused_at", "");
    double prog = js_num(entry, "progress", 0);
    const cJSON *media = cJSON_GetObjectItemCaseSensitive(entry, "movie");
    if (!cJSON_IsObject(media))
      media = cJSON_GetObjectItemCaseSensitive(entry, "show");
    int year = media ? (int)js_num(media, "year", 0) : 0;
    const cJSON *epObj = cJSON_GetObjectItemCaseSensitive(entry, "episode");
    int se = epObj ? (int)js_num(epObj, "season", 0) : 0;
    int en = epObj ? (int)js_num(epObj, "number", 0) : 0;
    if (prog > 0.5 && prog < 98.0) {
      pb_cache_upsert_full(pbId, it.id, it.type, it.videoId[0] ? it.videoId : it.id, it.name, year, se, en,
                           (float)prog, iso_to_epoch_ms(ts), 0);
    }
    if (!strcmp(it.type, "series") && is_hidden_show(it.id))
      continue;
    if (r)
      add_merged(r, &it, ts);
  }
  pbLoaded = 1;
  watchedVersion++;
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
    if (cJSON_IsArray(arr))
      parse_playback_into_cache(arr, r, 1);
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
  if (list && list->n > 1 &&
      (!strcmp(r->kind, "watchlist/movies") || !strcmp(r->kind, "watchlist/shows") || !strncmp(r->kind, "list/", 5)))
    traktrows_apply_list_order(r->kind, list);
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
    if (!net_get_hdr(TRAKT_API "/sync/playback?limit=100", hdr, on_playback_step1, r)) {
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

static void list_mem_set(const char *slug, const char *imdb, int present);
void traktrows_watchlist_set(const char *type, const char *imdb, int add, void (*cb)(int ok, void *ud), void *ud) {
  if (!imdb || !*imdb) {
    if (cb)
      cb(0, ud);
    return;
  }
  list_mem_set("__watchlist", imdb, add ? 1 : 0);
  const char *arrKey = type && !strcmp(type, "series") ? "shows" : "movies";
  char body[256];
  snprintf(body, sizeof body, "{\"%s\":[{\"ids\":{\"imdb\":\"%s\"}}]}", arrKey, imdb);
  trakt_post_action(add ? TRAKT_API "/sync/watchlist" : TRAKT_API "/sync/watchlist/remove", body, cb, ud);
}

void traktrows_rate_scoped(const char *imdb, int scope, int season, int episode, int rating,
                           void (*cb)(int ok, void *ud), void *ud) {
  if (!traktrows_available() || !imdb || !*imdb) {
    if (cb)
      cb(0, ud);
    return;
  }
  int valid = (rating >= 1 && rating <= 10);

  char body[384];
  if (scope == TRAKT_SCOPE_EPISODE) {
    if (season <= 0 || episode <= 0) {
      if (cb)
        cb(0, ud);
      return;
    }
    ratings_upsert(imdb, scope, season, episode, valid ? rating : 0);
    if (valid) {
      snprintf(body, sizeof body,
               "{\"shows\":[{\"ids\":{\"imdb\":\"%s\"},\"seasons\":[{\"number\":%d,\"episodes\":[{\"number\":%d,\"rating\":%d}]}]}]}",
               imdb, season, episode, rating);
      trakt_post_action(TRAKT_API "/sync/ratings", body, cb, ud);
      /* Auto-mark ONLY this single episode as watched on Trakt (30-day dedupe guarded!) */
      if (!traktrows_recently_watched(imdb, 1, season, episode)) {
        char hbody[320];
        snprintf(hbody, sizeof hbody,
                 "{\"shows\":[{\"ids\":{\"imdb\":\"%s\"},\"seasons\":[{\"number\":%d,\"episodes\":[{\"number\":%d}]}]}]}",
                 imdb, season, episode);
        trakt_post_action(TRAKT_API "/sync/history", hbody, NULL, NULL);
        traktrows_record_watched_now(imdb, 1, season, episode);
      } else {
        traktrows_mark_ep_watched_local(imdb, season, episode, 1);
      }
    } else {
      snprintf(body, sizeof body,
               "{\"shows\":[{\"ids\":{\"imdb\":\"%s\"},\"seasons\":[{\"number\":%d,\"episodes\":[{\"number\":%d}]}]}]}",
               imdb, season, episode);
      trakt_post_action(TRAKT_API "/sync/ratings/remove", body, cb, ud);
    }
    return;
  }
  if (scope == TRAKT_SCOPE_SEASON) {
    if (season <= 0) {
      if (cb)
        cb(0, ud);
      return;
    }
    ratings_upsert(imdb, scope, season, 0, valid ? rating : 0);
    /* Rating a Season NEVER auto-marks the season or series as watched */
    if (valid) {
      snprintf(body, sizeof body,
               "{\"shows\":[{\"ids\":{\"imdb\":\"%s\"},\"seasons\":[{\"number\":%d,\"rating\":%d}]}]}",
               imdb, season, rating);
      trakt_post_action(TRAKT_API "/sync/ratings", body, cb, ud);
    } else {
      snprintf(body, sizeof body,
               "{\"shows\":[{\"ids\":{\"imdb\":\"%s\"},\"seasons\":[{\"number\":%d}]}]}",
               imdb, season);
      trakt_post_action(TRAKT_API "/sync/ratings/remove", body, cb, ud);
    }
    return;
  }
  if (scope == TRAKT_SCOPE_SHOW) {
    ratings_upsert(imdb, scope, 0, 0, valid ? rating : 0);
    /* Rating a whole Series NEVER auto-marks the series as watched */
    if (valid) {
      snprintf(body, sizeof body, "{\"shows\":[{\"rating\":%d,\"ids\":{\"imdb\":\"%s\"}}]}", rating, imdb);
      trakt_post_action(TRAKT_API "/sync/ratings", body, cb, ud);
    } else {
      snprintf(body, sizeof body, "{\"shows\":[{\"ids\":{\"imdb\":\"%s\"}}]}", imdb);
      trakt_post_action(TRAKT_API "/sync/ratings/remove", body, cb, ud);
    }
    return;
  }
  if (scope != TRAKT_SCOPE_MOVIE) {
    if (cb)
      cb(0, ud);
    return;
  }
  ratings_upsert(imdb, scope, 0, 0, valid ? rating : 0);
  /* TRAKT_SCOPE_MOVIE: auto-marks movie watched (30-day dedupe guarded!) */
  if (valid) {
    snprintf(body, sizeof body, "{\"movies\":[{\"rating\":%d,\"ids\":{\"imdb\":\"%s\"}}]}", rating, imdb);
    trakt_post_action(TRAKT_API "/sync/ratings", body, cb, ud);
    if (!traktrows_recently_watched(imdb, 0, 0, 0)) {
      char hbody[256];
      snprintf(hbody, sizeof hbody, "{\"movies\":[{\"ids\":{\"imdb\":\"%s\"}}]}", imdb);
      trakt_post_action(TRAKT_API "/sync/history", hbody, NULL, NULL);
      traktrows_record_watched_now(imdb, 0, 0, 0);
    }
  } else {
    snprintf(body, sizeof body, "{\"movies\":[{\"ids\":{\"imdb\":\"%s\"}}]}", imdb);
    trakt_post_action(TRAKT_API "/sync/ratings/remove", body, cb, ud);
  }
}

void traktrows_rate(const char *type, const char *imdb, int rating, void (*cb)(int ok, void *ud), void *ud) {
  int scope = (type && !strcmp(type, "series")) ? TRAKT_SCOPE_SHOW : TRAKT_SCOPE_MOVIE;
  traktrows_rate_scoped(imdb, scope, 0, 0, rating, cb, ud);
}

void traktrows_apply_list_order(const char *listKey, ItemList *list) {
  if (!listKey || !*listKey || !list || list->n <= 1)
    return;
  const cJSON *orders = store_node("traktListOrders");
  if (!cJSON_IsObject(orders))
    return;
  const cJSON *arr = cJSON_GetObjectItemCaseSensitive(orders, listKey);
  if (!cJSON_IsArray(arr) || cJSON_GetArraySize(arr) == 0)
    return;
  int n = list->n;
  Item *tmp = calloc((size_t)n, sizeof *tmp);
  unsigned char *used = calloc((size_t)n, 1);
  if (!tmp || !used) {
    free(tmp);
    free(used);
    return;
  }
  int out = 0;
  const cJSON *el;
  cJSON_ArrayForEach(el, arr) {
    if (!cJSON_IsString(el) || !el->valuestring || !*el->valuestring)
      continue;
    for (int i = 0; i < n; i++) {
      if (!used[i] && !strcmp(list->items[i].id, el->valuestring)) {
        used[i] = 1;
        tmp[out++] = list->items[i];
        break;
      }
    }
  }
  for (int i = 0; i < n; i++) {
    if (!used[i])
      tmp[out++] = list->items[i];
  }
  memcpy(list->items, tmp, (size_t)out * sizeof *tmp);
  list->n = out;
  free(tmp);
  free(used);
}

void traktrows_save_list_order(const char *listKey, const ItemList *list) {
  if (!listKey || !*listKey || !list)
    return;
  const cJSON *cur = store_node("traktListOrders");
  cJSON *orders = cJSON_IsObject(cur) ? cJSON_Duplicate(cur, 1) : cJSON_CreateObject();
  if (!orders)
    return;
  cJSON_DeleteItemFromObjectCaseSensitive(orders, listKey);
  cJSON *arr = cJSON_CreateArray();
  for (int i = 0; i < list->n; i++) {
    if (list->items[i].id[0])
      cJSON_AddItemToArray(arr, cJSON_CreateString(list->items[i].id));
  }
  cJSON_AddItemToObject(orders, listKey, arr);
  store_set_node("traktListOrders", orders);
  store_flush();
  cloudsync_mark_pref_dirty();
}

void traktrows_list_add(const char *slug, const char *type, const char *imdb, void (*cb)(int ok, void *ud), void *ud) {
  if (!slug || !*slug || !imdb || !*imdb) {
    if (cb)
      cb(0, ud);
    return;
  }
  list_mem_set(slug, imdb, 1);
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
  list_mem_set(slug, imdb, 0);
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

/* ---- 2-way Trakt playback progress, real-time last_activities sync & PKCE 401 recovery ---- */
static void on_pkce_refresh(int st, const unsigned char *body, size_t len, void *ud) {
  (void)len;
  unsigned gen = (unsigned)(uintptr_t)ud;
  authRefreshing = 0;
  if (gen != traktGen || st != 200 || !body)
    return;
  cJSON *j = net_json(body);
  const char *at = js_str(j, "access_token", "");
  const char *rt = js_str(j, "refresh_token", "");
  double expIn = js_num(j, "expires_in", 0);
  if (*at) {
    const cJSON *cur = store_node("watchHistoryGrant");
    cJSON *next = cur ? cJSON_Duplicate(cur, 1) : cJSON_CreateObject();
    if (next) {
      cJSON_DeleteItemFromObjectCaseSensitive(next, "token");
      cJSON_AddStringToObject(next, "token", at);
      if (*rt) {
        cJSON_DeleteItemFromObjectCaseSensitive(next, "refresh");
        cJSON_AddStringToObject(next, "refresh", rt);
      }
      if (expIn > 0) {
        cJSON_DeleteItemFromObjectCaseSensitive(next, "expires");
        cJSON_AddNumberToObject(next, "expires", (double)time(NULL) + expIn);
      }
      store_set_node("watchHistoryGrant", next);
      actLastAt = 0; /* re-sync immediately with fresh token */
    }
  }
  net_json_free(j);
}

static void trakt_try_refresh(void) {
  double now = app_now();
  if (authRefreshing || (authRefreshAt > 0 && now - authRefreshAt < 60.0))
    return;
  authRefreshAt = now;
  /* When connected to Cloud Sync, the Worker's maybeRefreshTraktState rotates & persists the PKCE token in D1 for all TVs */
  if (cloudsync_connected()) {
    cloudsync_pull_now(0);
    return;
  }
  const cJSON *g = store_node("watchHistoryGrant");
  const char *rt = js_str(g, "refresh", "");
  const char *cid = js_str(g, "client", "");
  if (!*rt || !*cid)
    return;
  const char *sec = js_str(g, "secret", "");
  cJSON *req = cJSON_CreateObject();
  if (!req)
    return;
  cJSON_AddStringToObject(req, "refresh_token", rt);
  cJSON_AddStringToObject(req, "client_id", cid);
  if (*sec)
    cJSON_AddStringToObject(req, "client_secret", sec);
  cJSON_AddStringToObject(req, "redirect_uri", "urn:ietf:wg:oauth:2.0:oob");
  cJSON_AddStringToObject(req, "grant_type", "refresh_token");
  char *payload = cJSON_PrintUnformatted(req);
  cJSON_Delete(req);
  if (!payload)
    return;
  authRefreshing = 1;
  if (!net_post_hdr_t(TRAKT_AUTH_TOKEN, payload, "application/json", "trakt-api-version: 2", 15000, on_pkce_refresh,
                      (void *)(uintptr_t)traktGen))
    authRefreshing = 0;
  free(payload);
}

static void on_warm_pb(int st, const unsigned char *body, size_t len, void *ud) {
  (void)len;
  unsigned gen = (unsigned)(uintptr_t)ud;
  pbWarming = 0;
  if (gen != traktGen)
    return;
  if (st == 401) {
    trakt_try_refresh();
    return;
  }
  if (st != 200 || !body)
    return;
  cJSON *arr = net_json(body);
  if (cJSON_IsArray(arr))
    parse_playback_into_cache(arr, NULL, 1);
  net_json_free(arr);
}

static void on_warm_ws(int st, const unsigned char *body, size_t len, void *ud) {
  (void)len;
  unsigned gen = (unsigned)(uintptr_t)ud;
  if (gen != traktGen)
    return;
  if (st == 401) {
    trakt_try_refresh();
    return;
  }
  if (st != 200 || !body)
    return;
  cJSON *arr = net_json(body);
  if (cJSON_IsArray(arr))
    parse_watched_shows_into_cache(arr, gen, NULL);
  net_json_free(arr);
}

static void on_warm_wm(int st, const unsigned char *body, size_t len, void *ud) {
  (void)len;
  unsigned gen = (unsigned)(uintptr_t)ud;
  if (gen != traktGen)
    return;
  if (st == 401) {
    trakt_try_refresh();
    return;
  }
  if (st != 200 || !body)
    return;
  cJSON *arr = net_json(body);
  if (cJSON_IsArray(arr)) {
    nWatchedMovies = 0;
    const cJSON *entry;
    cJSON_ArrayForEach(entry, arr) {
      if (nWatchedMovies >= MAX_WATCHED_MOVIES)
        break;
      const cJSON *mIds = js_obj(js_obj(entry, "movie"), "ids");
      const char *imdb = js_str(mIds, "imdb", "");
      if (*imdb) {
        snprintf(watchedMovies[nWatchedMovies].imdb, sizeof watchedMovies[0].imdb, "%s", imdb);
        watchedMovies[nWatchedMovies].tmdbId = (int)js_num(mIds, "tmdb", 0);
        watchedMovies[nWatchedMovies].atSec = iso_to_epoch_ms(js_str(entry, "last_watched_at", "")) / 1000.0;
        nWatchedMovies++;
      }
    }
    watchedMoviesLoaded = 1;
    watchedVersion++;
    traktrows_maybe_auto_reconcile();
  }
  net_json_free(arr);
}

static void on_warm_ratings(int st, const unsigned char *body, size_t len, void *ud) {
  (void)len;
  unsigned gen = (unsigned)(uintptr_t)ud;
  ratingsLoading = 0;
  if (gen != traktGen)
    return;
  if (st == 401) {
    trakt_try_refresh();
    return;
  }
  if (st != 200 || !body)
    return;
  cJSON *arr = net_json(body);
  if (cJSON_IsArray(arr)) {
    nTraktRatings = 0;
    const cJSON *entry;
    cJSON_ArrayForEach(entry, arr) {
      int rt = (int)js_num(entry, "rating", 0);
      if (rt < 1 || rt > 10)
        continue;
      const char *t = js_str(entry, "type", "");
      if (!strcmp(t, "movie")) {
        const cJSON *ids = js_obj(js_obj(entry, "movie"), "ids");
        const char *im = js_str(ids, "imdb", "");
        if (*im)
          ratings_upsert_tmdb(im, (int)js_num(ids, "tmdb", 0), TRAKT_SCOPE_MOVIE, 0, 0, rt);
      } else if (!strcmp(t, "show")) {
        const cJSON *ids = js_obj(js_obj(entry, "show"), "ids");
        const char *im = js_str(ids, "imdb", "");
        if (*im)
          ratings_upsert_tmdb(im, (int)js_num(ids, "tmdb", 0), TRAKT_SCOPE_SHOW, 0, 0, rt);
      } else if (!strcmp(t, "season")) {
        const cJSON *ids = js_obj(js_obj(entry, "show"), "ids");
        const char *im = js_str(ids, "imdb", "");
        int se = (int)js_num(js_obj(entry, "season"), "number", 0);
        if (*im && se > 0)
          ratings_upsert_tmdb(im, (int)js_num(ids, "tmdb", 0), TRAKT_SCOPE_SEASON, se, 0, rt);
      } else if (!strcmp(t, "episode")) {
        const cJSON *ids = js_obj(js_obj(entry, "show"), "ids");
        const char *im = js_str(ids, "imdb", "");
        const cJSON *ep = js_obj(entry, "episode");
        int se = (int)js_num(ep, "season", 0);
        int en = (int)js_num(ep, "number", 0);
        if (*im && se > 0 && en > 0)
          ratings_upsert_tmdb(im, (int)js_num(ids, "tmdb", 0), TRAKT_SCOPE_EPISODE, se, en, rt);
      }
    }
    ratingsLoaded = 1;
    watchedVersion++;
  }
  net_json_free(arr);
}

void traktrows_warm_playback(void) {
  char tok[512], cid[128], hdr[768];
  if (!trakt_auth(tok, sizeof tok, cid, sizeof cid))
    return;
  double now = app_now();
  if (pbWarming || (pbWarmAt > 0 && now - pbWarmAt < 30.0))
    return;
  pbWarmAt = now;
  pbWarming = 1;
  trakt_hdr(hdr, sizeof hdr, tok, cid);
  ensure_hidden_fetched(tok, cid);
  if (!net_get_hdr(TRAKT_API "/sync/playback?limit=100", hdr, on_warm_pb, (void *)(uintptr_t)traktGen))
    pbWarming = 0;
  if (!watched_cache_valid(traktGen))
    net_get_hdr(TRAKT_API "/sync/watched/shows?extended=full", hdr, on_warm_ws, (void *)(uintptr_t)traktGen);
  if (!watchedMoviesLoaded)
    net_get_hdr(TRAKT_API "/sync/watched/movies", hdr, on_warm_wm, (void *)(uintptr_t)traktGen);
  if (!ratingsLoaded && !ratingsLoading) {
    ratingsLoading = 1;
    if (!net_get_hdr(TRAKT_API "/sync/ratings", hdr, on_warm_ratings, (void *)(uintptr_t)traktGen))
      ratingsLoading = 0;
  }
}

static int act_changed(char *slot, size_t cap, const char *val) {
  if (!val)
    val = "";
  int diff = strcmp(slot, val) != 0;
  if (diff)
    snprintf(slot, cap, "%s", val);
  return diff;
}

static void on_last_activities(int st, const unsigned char *body, size_t len, void *ud) {
  (void)len;
  unsigned gen = (unsigned)(uintptr_t)ud;
  actInflight = 0;
  if (gen != traktGen)
    return;
  if (st == 401) {
    trakt_try_refresh();
    return;
  }
  if (st != 200 || !body)
    return;
  cJSON *j = net_json(body);
  if (!cJSON_IsObject(j)) {
    net_json_free(j);
    return;
  }
  const cJSON *mov = js_obj(j, "movies");
  const cJSON *ep = js_obj(j, "episodes");
  const cJSON *se = js_obj(j, "seasons");
  const cJSON *sh = js_obj(j, "shows");
  const cJSON *li = js_obj(j, "lists");

  const char *nMovW = js_str(mov, "watched_at", "");
  const char *nMovP = js_str(mov, "paused_at", "");
  const char *nMovR = js_str(mov, "rated_at", "");
  const char *nEpW = js_str(ep, "watched_at", "");
  const char *nEpP = js_str(ep, "paused_at", "");
  const char *nEpR = js_str(ep, "rated_at", "");
  const char *nSeR = js_str(se, "rated_at", "");
  const char *nShR = js_str(sh, "rated_at", "");
  const char *nLists = js_str(li, "updated_at", "");

  if (!actInitialized) {
    snprintf(actMovW, sizeof actMovW, "%s", nMovW);
    snprintf(actMovP, sizeof actMovP, "%s", nMovP);
    snprintf(actMovR, sizeof actMovR, "%s", nMovR);
    snprintf(actEpW, sizeof actEpW, "%s", nEpW);
    snprintf(actEpP, sizeof actEpP, "%s", nEpP);
    snprintf(actEpR, sizeof actEpR, "%s", nEpR);
    snprintf(actSeR, sizeof actSeR, "%s", nSeR);
    snprintf(actShR, sizeof actShR, "%s", nShR);
    snprintf(actLists, sizeof actLists, "%s", nLists);
    actInitialized = 1;
    net_json_free(j);
    if (!pbLoaded || !wsLoaded || !watchedMoviesLoaded || !ratingsLoaded)
      traktrows_warm_playback();
    return;
  }

  int chMovW = act_changed(actMovW, sizeof actMovW, nMovW);
  int chMovP = act_changed(actMovP, sizeof actMovP, nMovP);
  int chMovR = act_changed(actMovR, sizeof actMovR, nMovR);
  int chEpW = act_changed(actEpW, sizeof actEpW, nEpW);
  int chEpP = act_changed(actEpP, sizeof actEpP, nEpP);
  int chEpR = act_changed(actEpR, sizeof actEpR, nEpR);
  int chSeR = act_changed(actSeR, sizeof actSeR, nSeR);
  int chShR = act_changed(actShR, sizeof actShR, nShR);
  int chLists = act_changed(actLists, sizeof actLists, nLists);
  net_json_free(j);

  char tok[512], cid[128], hdr[768];
  if (!trakt_auth(tok, sizeof tok, cid, sizeof cid))
    return;
  trakt_hdr(hdr, sizeof hdr, tok, cid);

  if ((chMovP || chEpP) && !pbWarming) {
    pbWarming = 1;
    if (!net_get_hdr(TRAKT_API "/sync/playback?limit=100", hdr, on_warm_pb, (void *)(uintptr_t)traktGen))
      pbWarming = 0;
  }
  if (chEpW) {
    watchedCacheAt = 0;
    hiddenLoaded = 0;
    ensure_hidden_fetched(tok, cid);
    net_get_hdr(TRAKT_API "/sync/watched/shows?extended=full", hdr, on_warm_ws, (void *)(uintptr_t)traktGen);
    seedsLoaded = 0;
    ensure_seeds_fetched(tok, cid);
  }
  if (chMovW) {
    net_get_hdr(TRAKT_API "/sync/watched/movies", hdr, on_warm_wm, (void *)(uintptr_t)traktGen);
    seedsLoaded = 0;
    ensure_seeds_fetched(tok, cid);
  }
  if ((chMovR || chEpR || chSeR || chShR) && !ratingsLoading) {
    ratingsLoading = 1;
    if (!net_get_hdr(TRAKT_API "/sync/ratings", hdr, on_warm_ratings, (void *)(uintptr_t)traktGen))
      ratingsLoading = 0;
  }
  if (chLists)
    traktrows_refresh_lists_force();
}

void traktrows_sync_now(void) {
  if (!traktrows_available())
    return;
  double now = app_now();
  if (actInflight || (actForceAt > 0 && now - actForceAt < 3.0))
    return;
  actForceAt = now;
  actLastAt = 0; /* fire on this/next tick */
}

void traktrows_tick(void) {
  char tok[512], cid[128], hdr[768];
  if (!trakt_auth(tok, sizeof tok, cid, sizeof cid))
    return;
  /* Proactive PKCE token refresh if expiring within 1 hour */
  const cJSON *g = store_node("watchHistoryGrant");
  double exp = js_num(g, "expires", 0);
  if (exp > 0 && (double)time(NULL) > exp - 3600.0)
    trakt_try_refresh();

  double now = app_now();
  if (actInflight || (actLastAt > 0 && now - actLastAt < ACT_POLL_SEC))
    return;
  actLastAt = now;
  actInflight = 1;
  trakt_hdr(hdr, sizeof hdr, tok, cid);
  if (!net_get_hdr(TRAKT_API "/sync/last_activities", hdr, on_last_activities, (void *)(uintptr_t)traktGen))
    actInflight = 0;
}

typedef struct {
  unsigned gen;
  char imdb[24];
} ShowProgReq;

static void on_show_progress(int st, const unsigned char *body, size_t len, void *ud) {
  (void)len;
  ShowProgReq *req = (ShowProgReq *)ud;
  if (!strcmp(showProgInflight, req->imdb))
    showProgInflight[0] = 0;
  if (req->gen != traktGen || st != 200 || !body) {
    free(req);
    return;
  }
  cJSON *obj = net_json(body);
  if (cJSON_IsObject(obj)) {
    const cJSON *seasons = js_arr(obj, "seasons"), *s;
    int epCount = 0;
    cJSON_ArrayForEach(s, seasons) {
      int sn = (int)js_num(s, "number", 0);
      if (sn <= 0)
        continue;
      const cJSON *el = js_arr(s, "episodes"), *e;
      cJSON_ArrayForEach(e, el) {
        if (js_bool(e, "completed", 0))
          epCount++;
      }
    }
    TraktWatchedShow *ws = ws_find_or_add(req->imdb);
    if (ws) {
      TraktWatchedEp *eps = epCount > 0 ? malloc((size_t)epCount * sizeof *eps) : NULL;
      int ei = 0;
      if (eps) {
        cJSON_ArrayForEach(s, seasons) {
          int sn = (int)js_num(s, "number", 0);
          if (sn <= 0)
            continue;
          const cJSON *el = js_arr(s, "episodes"), *e;
          cJSON_ArrayForEach(e, el) {
            if (js_bool(e, "completed", 0)) {
              int en = (int)js_num(e, "number", 0);
              if (en > 0 && ei < epCount) {
                eps[ei].key = ((unsigned)(sn & 0xffff) << 16) | (unsigned)(en & 0xffff);
                eps[ei].atSec = iso_to_epoch_ms(js_str(e, "last_watched_at", "")) / 1000.0;
                ei++;
              }
            }
          }
        }
        free(ws->eps);
        ws->eps = eps;
        ws->neps = ei;
      } else if (epCount == 0) {
        free(ws->eps);
        ws->eps = NULL;
        ws->neps = 0;
      }
      const cJSON *nx = js_obj(obj, "next_episode");
      if (nx) {
        int nse = (int)js_num(nx, "season", 0);
        int nep = (int)js_num(nx, "number", 0);
        if (nse > 0 && nep > 0)
          snprintf(ws->nextVid, sizeof ws->nextVid, "%s:%d:%d", req->imdb, nse, nep);
      } else {
        ws->nextVid[0] = 0;
      }
      int aired = (int)js_num(obj, "aired", 0);
      int comp = (int)js_num(obj, "completed", 0);
      ws->fullyWatched = (aired > 0 && comp >= aired) ? 1 : 0;
      watchedVersion++;
    }
  }
  net_json_free(obj);
  free(req);
}

/* Fetch exact live watched episodes & next_episode for a single show from Trakt (~2 KB JSON!) */
void traktrows_fetch_show_progress(const char *imdb) {
  char tok[512], cid[128], hdr[768], url[256];
  if (!imdb || strncmp(imdb, "tt", 2) != 0 || !trakt_auth(tok, sizeof tok, cid, sizeof cid))
    return;
  if (!strcmp(showProgInflight, imdb))
    return;
  ShowProgReq *req = calloc(1, sizeof *req);
  if (!req)
    return;
  req->gen = traktGen;
  snprintf(req->imdb, sizeof req->imdb, "%s", imdb);
  snprintf(showProgInflight, sizeof showProgInflight, "%s", imdb);
  trakt_hdr(hdr, sizeof hdr, tok, cid);
  snprintf(url, sizeof url, TRAKT_API "/shows/%s/progress/watched?hidden=false&specials=false&count_specials=false", imdb);
  if (!net_get_hdr(url, hdr, on_show_progress, req)) {
    showProgInflight[0] = 0;
    free(req);
  }
}

int traktrows_show_next_video(const char *imdb, char *outVid, size_t cap) {
  if (!imdb || !*imdb)
    return 0;
  for (int i = 0; i < nWsList; i++) {
    if (!strcmp(wsList[i].imdb, imdb) && wsList[i].nextVid[0]) {
      if (outVid && cap)
        snprintf(outVid, cap, "%s", wsList[i].nextVid);
      return 1;
    }
  }
  return 0;
}

int traktrows_movie_watched(const char *imdb) {
  if (!imdb || !*imdb)
    return 0;
  for (int i = 0; i < nWatchedMovies; i++)
    if (!strcmp(watchedMovies[i].imdb, imdb))
      return 1;
  return 0;
}

int traktrows_item_watched(const Item *it) {
  if (!traktrows_available() || !it || !it->id[0])
    return 0;
  if (!strcmp(it->type, "series")) {
    for (int i = 0; i < nWsList; i++)
      if (!strcmp(wsList[i].imdb, it->id))
        return wsList[i].fullyWatched;
    return 0;
  }
  return traktrows_movie_watched(it->id);
}

int traktrows_item_ep_watched(const Item *it) {
  if (!traktrows_available() || !it || !it->id[0])
    return 0;
  if (!strcmp(it->type, "series") && strchr(it->videoId, ':')) {
    int se = 0, ep = 0;
    const char *c1 = strchr(it->videoId, ':');
    if (c1 && sscanf(c1 + 1, "%d:%d", &se, &ep) == 2 && se > 0 && ep > 0)
      return traktrows_ep_watched(it->id, se, ep);
    return 0;
  }
  return traktrows_item_watched(it);
}

int traktrows_movies_ready(void) {
  return traktrows_available() && watchedMoviesLoaded;
}

int traktrows_shows_ready(void) {
  return traktrows_available() && wsLoaded;
}

/* CUSTOM_FORK: Trakt-as-Master watched evaluation.
   When a Trakt-connected profile has loaded Trakt's watched list, Trakt is authoritative for IMDb titles
   (unmarking on Trakt Web/phone/another TV removes the local check immediately — zero ghosts!). */
int traktrows_effective_item_watched(const Item *it, int localWatched) {
  if (!it || !it->id[0])
    return localWatched;
  if (traktrows_available() && sb_is_imdb(it->id)) {
    if (!strcmp(it->type, "series"))
      return wsLoaded ? traktrows_item_watched(it) : (localWatched || traktrows_item_watched(it));
    return watchedMoviesLoaded ? traktrows_movie_watched(it->id) : (localWatched || traktrows_movie_watched(it->id));
  }
  return localWatched;
}

int traktrows_effective_ep_watched(const Item *it, int localWatched) {
  if (!it || !it->id[0])
    return localWatched;
  if (traktrows_available() && sb_is_imdb(it->id)) {
    if (!strcmp(it->type, "series") && strchr(it->videoId, ':'))
      return wsLoaded ? traktrows_item_ep_watched(it) : (localWatched || traktrows_item_ep_watched(it));
    return traktrows_effective_item_watched(it, localWatched);
  }
  return localWatched;
}

int traktrows_effective_ep_num_watched(const char *imdb, int season, int episode, int localWatched) {
  if (!imdb || !*imdb || season <= 0 || episode <= 0)
    return localWatched;
  if (traktrows_available() && sb_is_imdb(imdb))
    return wsLoaded ? traktrows_ep_watched(imdb, season, episode) : (localWatched || traktrows_ep_watched(imdb, season, episode));
  return localWatched;
}

typedef struct {
  Item it;
  double ms;
} CwTraktEntry;

static int cmp_cw_trakt_desc(const void *a, const void *b) {
  double x = ((const CwTraktEntry *)a)->ms, y = ((const CwTraktEntry *)b)->ms;
  return x < y ? 1 : x > y ? -1 : 0;
}

/* CUSTOM_FORK: Unified Trakt Continue Watching for Home, Shows & Movies tabs.
   Merges live paused playback items + unfinished watched shows (newest first), skipping hidden shows. */
int traktrows_cw_items(ItemList *out, int kind) {
  if (!out)
    return 0;
  memset(out, 0, sizeof *out);
  if (!traktrows_available() || (!pbLoaded && !wsLoaded))
    return 0;

  int mode = kind & 3; /* LIB_CW_ALL (0), LIB_CW_MOVIES (1), LIB_CW_SERIES (2) */
  int cap = nPbCache + nWatchedCache + 8;
  if (cap <= 0)
    return 1;
  CwTraktEntry *arr = calloc((size_t)cap, sizeof *arr);
  if (!arr)
    return 0;
  int n = 0;

  /* 1) Paused playback items from /sync/playback */
  for (int i = 0; i < nPbCache && n < cap; i++) {
    const TraktPlayback *p = &pbCache[i];
    if (!p->imdb[0] || p->progressPct <= 0.5f || p->progressPct >= 98.0f)
      continue;
    int isSeries = !strcmp(p->type, "series");
    if (mode == LIB_CW_MOVIES && isSeries)
      continue;
    if (mode == LIB_CW_SERIES && !isSeries)
      continue;
    if (isSeries && is_hidden_show(p->imdb))
      continue;
    /* Deduplicate by imdb, keeping the most recently paused entry */
    int dup = -1;
    for (int j = 0; j < n; j++) {
      if (!strcmp(arr[j].it.id, p->imdb)) {
        dup = j;
        break;
      }
    }
    if (dup >= 0) {
      if (p->pausedAtMs <= arr[dup].ms)
        continue;
    }
    int slot = dup >= 0 ? dup : n++;
    Item *it = &arr[slot].it;
    memset(it, 0, sizeof *it);
    snprintf(it->id, sizeof it->id, "%s", p->imdb);
    snprintf(it->type, sizeof it->type, "%s", isSeries ? "series" : "movie");
    snprintf(it->name, sizeof it->name, "%s", p->title[0] ? p->title : p->imdb);
    if (isSeries && p->videoId[0] && strchr(p->videoId, ':')) {
      snprintf(it->videoId, sizeof it->videoId, "%s", p->videoId);
      int se = p->season, ep = p->episode;
      if (se <= 0 || ep <= 0) {
        const char *c1 = strchr(p->videoId, ':');
        if (c1)
          sscanf(c1 + 1, "%d:%d", &se, &ep);
      }
      if (se > 0 && ep > 0) {
        snprintf(it->metaLine, sizeof it->metaLine, "S%d E%d", se, ep);
        it->up = 1;
        it->upSe = se;
        it->upEp = ep;
      }
    } else if (p->year > 1880) {
      snprintf(it->metaLine, sizeof it->metaLine, "%d", p->year);
    }
    it->progress = p->progressPct / 100.0f;
    it->cw = 1;
    snprintf(it->poster, sizeof it->poster, "https://images.metahub.space/poster/medium/%s/img", p->imdb);
    snprintf(it->background, sizeof it->background, "https://images.metahub.space/background/medium/%s/img", p->imdb);
    snprintf(it->logo, sizeof it->logo, "https://images.metahub.space/logo/medium/%s/img", p->imdb);
    arr[slot].ms = p->pausedAtMs;
  }

  /* 2) Unfinished shows from /sync/watched/shows?extended=full */
  if (mode != LIB_CW_MOVIES && watchedCache && nWatchedCache > 0) {
    for (int i = 0; i < nWatchedCache && n < cap; i++) {
      const Item *src = &watchedCache[i].it;
      if (!src->id[0] || is_hidden_show(src->id))
        continue;
      int exists = 0;
      for (int j = 0; j < n; j++) {
        if (!strcmp(arr[j].it.id, src->id)) {
          exists = 1;
          break;
        }
      }
      if (exists)
        continue;
      Item *it = &arr[n].it;
      *it = *src;
      it->cw = 1;
      char nextVid[48];
      if (traktrows_show_next_video(it->id, nextVid, sizeof nextVid)) {
        snprintf(it->videoId, sizeof it->videoId, "%s", nextVid);
        int se = 0, ep = 0;
        const char *c1 = strchr(nextVid, ':');
        if (c1 && sscanf(c1 + 1, "%d:%d", &se, &ep) == 2 && se > 0 && ep > 0) {
          snprintf(it->metaLine, sizeof it->metaLine, "S%d E%d", se, ep);
          it->up = 1;
          it->upSe = se;
          it->upEp = ep;
        }
      }
      arr[n].ms = iso_to_epoch_ms(watchedCache[i].ts);
      n++;
    }
  }

  if (n > 1)
    qsort(arr, (size_t)n, sizeof *arr, cmp_cw_trakt_desc);
  if (n > MAX_ROW_ITEMS)
    n = MAX_ROW_ITEMS;
  if (n > 0) {
    out->items = calloc((size_t)(n + 1), sizeof(Item));
    if (out->items) {
      for (int i = 0; i < n; i++)
        out->items[i] = arr[i].it;
      out->n = n;
      out->total = n;
    }
  }
  free(arr);
  return 1;
}

static void on_trakt_delete_done(int st, const unsigned char *body, size_t len, void *ud) {
  (void)st;
  (void)body;
  (void)len;
  (void)ud;
}

/* CUSTOM_FORK: Remove an item from Continue Watching on Trakt too:
   - Paused playback item -> DELETE /sync/playback/{id}
   - Unfinished show -> POST /users/hidden/progress_watched */
int traktrows_cw_remove(const Item *it) {
  char tok[512], cid[128], hdr[768];
  if (!it || !sb_is_imdb(it->id) || !trakt_auth(tok, sizeof tok, cid, sizeof cid))
    return 0;
  trakt_hdr(hdr, sizeof hdr, tok, cid);
  int removed = 0;
  for (int i = 0; i < nPbCache;) {
    if (!strcmp(pbCache[i].imdb, it->id)) {
      if (pbCache[i].playbackId > 0) {
        char url[160];
        snprintf(url, sizeof url, TRAKT_API "/sync/playback/%lld", pbCache[i].playbackId);
        net_send("DELETE", url, hdr, "", 0, 15000, on_trakt_delete_done, NULL);
      }
      pbCache[i] = pbCache[--nPbCache];
      removed = 1;
    } else {
      i++;
    }
  }
  if (!strcmp(it->type, "series")) {
    char body[192];
    snprintf(body, sizeof body, "{\"shows\":[{\"ids\":{\"imdb\":\"%s\"}}]}", it->id);
    trakt_post_action(TRAKT_API "/users/hidden/progress_watched", body, NULL, NULL);
    if (!is_hidden_show(it->id) && nHiddenShows < MAX_HIDDEN_SHOWS)
      snprintf(hiddenImdb[nHiddenShows++], sizeof hiddenImdb[0], "%s", it->id);
    if (watchedCache && nWatchedCache > 0) {
      int w = 0;
      for (int i = 0; i < nWatchedCache; i++) {
        if (strcmp(watchedCache[i].it.id, it->id) != 0)
          watchedCache[w++] = watchedCache[i];
      }
      nWatchedCache = w;
    }
    removed = 1;
  }
  if (removed)
    watchedVersion++;
  return removed;
}

static void recent_watch_key(char *out, size_t cap, const char *imdb, int isSeries, int season, int episode) {
  if (isSeries && season > 0 && episode > 0)
    snprintf(out, cap, "%s:%d:%d", imdb, season, episode);
  else
    snprintf(out, cap, "%s", imdb);
}

int traktrows_recently_watched(const char *imdb, int isSeries, int season, int episode) {
  if (!imdb || !*imdb)
    return 0;
  double nowSec = (double)time(NULL);
  char k[48];
  recent_watch_key(k, sizeof k, imdb, isSeries, season, episode);
  const cJSON *rec = store_node("traktRecentWatch");
  if (cJSON_IsObject(rec)) {
    double ts = js_num(rec, k, 0);
    if (ts > 0 && (nowSec - ts) < RECENT_WATCH_SEC)
      return 1;
  }
  if (isSeries && season > 0 && episode > 0) {
    unsigned key = ((unsigned)(season & 0xffff) << 16) | (unsigned)(episode & 0xffff);
    for (int i = 0; i < nWsList; i++) {
      if (strcmp(wsList[i].imdb, imdb) != 0)
        continue;
      for (int j = 0; j < wsList[i].neps; j++)
        if (wsList[i].eps[j].key == key)
          return wsList[i].eps[j].atSec > 0 && (nowSec - wsList[i].eps[j].atSec) < RECENT_WATCH_SEC;
      return 0;
    }
  } else if (!isSeries) {
    for (int i = 0; i < nWatchedMovies; i++)
      if (!strcmp(watchedMovies[i].imdb, imdb))
        return watchedMovies[i].atSec > 0 && (nowSec - watchedMovies[i].atSec) < RECENT_WATCH_SEC;
  }
  return 0;
}

static void recent_watch_store_set(const char *key, double tsSec) {
  double nowSec = (double)time(NULL);
  const cJSON *cur = store_node("traktRecentWatch");
  cJSON *next = cJSON_CreateObject();
  if (!next)
    return;
  if (cJSON_IsObject(cur)) {
    const cJSON *e;
    cJSON_ArrayForEach(e, cur) {
      if (!e->string || !cJSON_IsNumber(e) || !strcmp(e->string, key))
        continue;
      /* Prune entries older than 35 days so profile store stays tiny */
      if ((nowSec - e->valuedouble) < 35.0 * 86400.0)
        cJSON_AddNumberToObject(next, e->string, e->valuedouble);
    }
  }
  if (tsSec > 0)
    cJSON_AddNumberToObject(next, key, tsSec);
  store_set_node("traktRecentWatch", next);
}

void traktrows_record_watched_now(const char *imdb, int isSeries, int season, int episode) {
  if (!imdb || !*imdb)
    return;
  double nowSec = (double)time(NULL);
  char k[48];
  recent_watch_key(k, sizeof k, imdb, isSeries, season, episode);
  recent_watch_store_set(k, nowSec);
  if (isSeries && season > 0 && episode > 0) {
    char vid[48];
    snprintf(vid, sizeof vid, "%s:%d:%d", imdb, season, episode);
    pb_cache_remove_entry(imdb, vid);
    traktrows_mark_ep_watched_local(imdb, season, episode, 1);
  } else if (!isSeries) {
    pb_cache_remove_entry(imdb, imdb);
    int found = 0;
    for (int i = 0; i < nWatchedMovies; i++) {
      if (!strcmp(watchedMovies[i].imdb, imdb)) {
        watchedMovies[i].atSec = nowSec;
        found = 1;
        break;
      }
    }
    if (!found && nWatchedMovies < MAX_WATCHED_MOVIES) {
      snprintf(watchedMovies[nWatchedMovies].imdb, sizeof watchedMovies[0].imdb, "%s", imdb);
      watchedMovies[nWatchedMovies].atSec = nowSec;
      nWatchedMovies++;
    }
    watchedVersion++;
  }
}

void traktrows_mark_ep_watched_local(const char *imdb, int season, int episode, int watched) {
  if (!imdb || !*imdb || season <= 0 || episode <= 0)
    return;
  unsigned key = ((unsigned)(season & 0xffff) << 16) | (unsigned)(episode & 0xffff);
  TraktWatchedShow *ws = ws_find_or_add(imdb);
  if (!ws)
    return;
  int found = -1;
  for (int i = 0; i < ws->neps; i++)
    if (ws->eps[i].key == key) {
      found = i;
      break;
    }
  if (watched && found < 0) {
    TraktWatchedEp *ne = realloc(ws->eps, (size_t)(ws->neps + 1) * sizeof *ne);
    if (ne) {
      ws->eps = ne;
      ws->eps[ws->neps].key = key;
      ws->eps[ws->neps].atSec = (double)time(NULL);
      ws->neps++;
      watchedVersion++;
    }
  } else if (watched && found >= 0) {
    ws->eps[found].atSec = (double)time(NULL);
  } else if (!watched && found >= 0) {
    ws->eps[found] = ws->eps[ws->neps - 1];
    ws->neps--;
    ws->fullyWatched = 0;
    watchedVersion++;
  }
}

void traktrows_set_ep_watched(const char *imdb, int season, int episode, int watched) {
  if (!traktrows_available() || !imdb || strncmp(imdb, "tt", 2) != 0 || season <= 0 || episode <= 0)
    return;
  char body[320];
  if (watched) {
    if (traktrows_recently_watched(imdb, 1, season, episode)) {
      traktrows_mark_ep_watched_local(imdb, season, episode, 1);
      return; /* already logged within 30 days — do not duplicate! */
    }
    snprintf(body, sizeof body,
             "{\"shows\":[{\"ids\":{\"imdb\":\"%s\"},\"seasons\":[{\"number\":%d,\"episodes\":[{\"number\":%d}]}]}]}",
             imdb, season, episode);
    trakt_post_action(TRAKT_API "/sync/history", body, NULL, NULL);
    traktrows_record_watched_now(imdb, 1, season, episode);
  } else {
    snprintf(body, sizeof body,
             "{\"shows\":[{\"ids\":{\"imdb\":\"%s\"},\"seasons\":[{\"number\":%d,\"episodes\":[{\"number\":%d}]}]}]}",
             imdb, season, episode);
    trakt_post_action(TRAKT_API "/sync/history/remove", body, NULL, NULL);
    char k[48];
    recent_watch_key(k, sizeof k, imdb, 1, season, episode);
    recent_watch_store_set(k, 0);
    traktrows_mark_ep_watched_local(imdb, season, episode, 0);
  }
}

void traktrows_set_season_watched(const char *imdb, int season, const int *epNums, int nEps, int watched) {
  if (!traktrows_available() || !imdb || strncmp(imdb, "tt", 2) != 0 || season <= 0)
    return;
  char body[320];
  snprintf(body, sizeof body, "{\"shows\":[{\"ids\":{\"imdb\":\"%s\"},\"seasons\":[{\"number\":%d}]}]}", imdb, season);
  if (watched) {
    /* Only send if at least one episode in this season wasn't watched in the last 30 days */
    int needSend = (nEps <= 0);
    for (int i = 0; i < nEps; i++) {
      if (epNums[i] > 0 && !traktrows_recently_watched(imdb, 1, season, epNums[i])) {
        needSend = 1;
        break;
      }
    }
    if (needSend)
      trakt_post_action(TRAKT_API "/sync/history", body, NULL, NULL);
    for (int i = 0; i < nEps; i++)
      if (epNums[i] > 0)
        traktrows_record_watched_now(imdb, 1, season, epNums[i]);
    traktrows_fetch_show_progress(imdb);
  } else {
    trakt_post_action(TRAKT_API "/sync/history/remove", body, NULL, NULL);
    for (int i = 0; i < nEps; i++) {
      if (epNums[i] > 0) {
        char k[48];
        recent_watch_key(k, sizeof k, imdb, 1, season, epNums[i]);
        recent_watch_store_set(k, 0);
        traktrows_mark_ep_watched_local(imdb, season, epNums[i], 0);
      }
    }
    /* Also sweep any other cached episodes in wsList for this season */
    TraktWatchedShow *ws = ws_find_or_add(imdb);
    if (ws) {
      int w = 0;
      for (int i = 0; i < ws->neps; i++) {
        int sn = (int)(ws->eps[i].key >> 16);
        if (sn != season)
          ws->eps[w++] = ws->eps[i];
      }
      ws->neps = w;
      ws->fullyWatched = 0;
      watchedVersion++;
    }
  }
}

void traktrows_set_watched(const char *type, const char *imdb, const char *videoId, int watched) {
  if (!traktrows_available() || !imdb || strncmp(imdb, "tt", 2) != 0)
    return;
  int isSeries = type && !strcmp(type, "series");
  int se = 0, ep = 0;
  if (isSeries && videoId && *videoId) {
    const char *c1 = strchr(videoId, ':');
    if (c1)
      sscanf(c1 + 1, "%d:%d", &se, &ep);
  }
  char body[320];
  if (isSeries && se > 0 && ep > 0) {
    traktrows_set_ep_watched(imdb, se, ep, watched);
    return;
  }
  if (isSeries) {
    snprintf(body, sizeof body, "{\"shows\":[{\"ids\":{\"imdb\":\"%s\"}}]}", imdb);
    if (watched) {
      if (!traktrows_recently_watched(imdb, 1, 0, 0)) {
        trakt_post_action(TRAKT_API "/sync/history", body, NULL, NULL);
        traktrows_record_watched_now(imdb, 1, 0, 0);
      }
      TraktWatchedShow *ws = ws_find_or_add(imdb);
      if (ws)
        ws->fullyWatched = 1;
      traktrows_fetch_show_progress(imdb);
    } else {
      trakt_post_action(TRAKT_API "/sync/history/remove", body, NULL, NULL);
      /* Purge both show key and all <imdb>:S:E episode keys from traktRecentWatch */
      recent_watch_store_set(imdb, 0);
      cJSON *rw = store_node("traktRecentWatch");
      if (cJSON_IsObject(rw)) {
        cJSON *next = cJSON_CreateObject();
        size_t ilen = strlen(imdb);
        const cJSON *e;
        cJSON_ArrayForEach(e, rw) {
          if (!e->string || !cJSON_IsNumber(e))
            continue;
          if (!strcmp(e->string, imdb) || (!strncmp(e->string, imdb, ilen) && e->string[ilen] == ':'))
            continue;
          cJSON_AddNumberToObject(next, e->string, e->valuedouble);
        }
        store_set_node("traktRecentWatch", next);
      }
      /* Prune from watchedCache so series disappears from Up Next / CW immediately */
      if (watchedCache && nWatchedCache > 0) {
        int w = 0;
        for (int i = 0; i < nWatchedCache; i++)
          if (strcmp(watchedCache[i].it.id, imdb) != 0)
            watchedCache[w++] = watchedCache[i];
        nWatchedCache = w;
      }
      TraktWatchedShow *ws = ws_find_or_add(imdb);
      if (ws) {
        free(ws->eps);
        ws->eps = NULL;
        ws->neps = 0;
        ws->fullyWatched = 0;
        ws->nextVid[0] = 0;
      }
      watchedVersion++;
    }
    return;
  }
  /* Movie */
  snprintf(body, sizeof body, "{\"movies\":[{\"ids\":{\"imdb\":\"%s\"}}]}", imdb);
  if (watched) {
    /* Only skip as duplicate if STILL watched on Trakt AND logged within 30 days */
    if (traktrows_movie_watched(imdb) && traktrows_recently_watched(imdb, 0, 0, 0))
      return; /* already logged within 30 days — do not duplicate! */
    trakt_post_action(TRAKT_API "/sync/history", body, NULL, NULL);
    traktrows_record_watched_now(imdb, 0, 0, 0);
  } else {
    trakt_post_action(TRAKT_API "/sync/history/remove", body, NULL, NULL);
    recent_watch_store_set(imdb, 0);
    for (int i = 0; i < nWatchedMovies; i++) {
      if (!strcmp(watchedMovies[i].imdb, imdb)) {
        watchedMovies[i] = watchedMovies[nWatchedMovies - 1];
        nWatchedMovies--;
        break;
      }
    }
    watchedVersion++;
  }
}

int traktrows_ep_watched(const char *imdb, int season, int episode) {
  if (!imdb || !*imdb || season <= 0 || episode <= 0)
    return 0;
  unsigned key = ((unsigned)(season & 0xffff) << 16) | (unsigned)(episode & 0xffff);
  for (int i = 0; i < nWsList; i++) {
    if (strcmp(wsList[i].imdb, imdb) != 0)
      continue;
    for (int j = 0; j < wsList[i].neps; j++)
      if (wsList[i].eps[j].key == key)
        return 1;
    return 0;
  }
  return 0;
}

void traktrows_remember_playback(const char *imdb, const char *type, const char *videoId, float progressPct, int forceFresh) {
  if (!imdb || !*imdb || progressPct < 0.5f || progressPct > 98.0f)
    return;
  double ts = (double)time(NULL) * 1000.0;
  pb_cache_upsert(imdb, type, videoId, progressPct, ts, forceFresh);
}

float traktrows_playback_progress(const char *imdb, const char *videoId, double *pausedAtMs) {
  if (pausedAtMs)
    *pausedAtMs = 0;
  if (!imdb || !*imdb)
    return 0;
  const char *vid = (videoId && *videoId) ? videoId : imdb;
  for (int i = 0; i < nPbCache; i++) {
    if (!strcmp(pbCache[i].imdb, imdb) && !strcmp(pbCache[i].videoId, vid)) {
      if (pausedAtMs)
        *pausedAtMs = pbCache[i].pausedAtMs;
      return pbCache[i].progressPct / 100.0f;
    }
  }
  return 0;
}

int traktrows_show_paused_video(const char *imdb, char *outVid, size_t cap, float *outPct) {
  if (!imdb || !*imdb)
    return 0;
  int best = -1;
  for (int i = 0; i < nPbCache; i++) {
    if (strcmp(pbCache[i].imdb, imdb) != 0)
      continue;
    if (!strchr(pbCache[i].videoId, ':'))
      continue;
    if (best < 0 || pbCache[i].pausedAtMs > pbCache[best].pausedAtMs)
      best = i;
  }
  if (best < 0)
    return 0;
  if (outVid && cap)
    snprintf(outVid, cap, "%s", pbCache[best].videoId);
  if (outPct)
    *outPct = pbCache[best].progressPct / 100.0f;
  return 1;
}

void traktrows_scrobble(const char *action, const char *type, const char *imdb, const char *videoId, float progressPct) {
  if (!traktrows_available() || !action || !*action || !imdb || strncmp(imdb, "tt", 2) != 0)
    return;
  if (progressPct < 0.0f)
    progressPct = 0.0f;
  if (progressPct > 99.0f)
    progressPct = 99.0f;
  if (!strcmp(action, "pause") && progressPct >= 1.0f && progressPct <= 94.0f)
    traktrows_remember_playback(imdb, type, videoId, progressPct, 1);
  else if (!strcmp(action, "stop") && progressPct >= 80.0f)
    pb_cache_remove_entry(imdb, videoId);
  int isSeries = type && !strcmp(type, "series");
  char epUrl[128], body[384];
  snprintf(epUrl, sizeof epUrl, TRAKT_API "/scrobble/%s", action);
  if (isSeries && videoId && *videoId) {
    int se = 0, ep = 0;
    const char *c1 = strchr(videoId, ':');
    if (c1 && sscanf(c1 + 1, "%d:%d", &se, &ep) == 2 && se > 0 && ep > 0) {
      snprintf(body, sizeof body,
               "{\"show\":{\"ids\":{\"imdb\":\"%s\"}},\"episode\":{\"season\":%d,\"number\":%d},\"progress\":%.2f}",
               imdb, se, ep, progressPct);
      trakt_post_action(epUrl, body, NULL, NULL);
    }
  } else if (!isSeries) {
    snprintf(body, sizeof body, "{\"movie\":{\"ids\":{\"imdb\":\"%s\"}},\"progress\":%.2f}", imdb, progressPct);
    trakt_post_action(epUrl, body, NULL, NULL);
  }
}

void traktrows_scrobble_pause(const char *type, const char *imdb, const char *videoId, float progressPct) {
  if (progressPct < 1.0f || progressPct > 94.0f)
    return;
  traktrows_scrobble("pause", type, imdb, videoId, progressPct);
}

/* ============================================================================
   CUSTOM_FORK: Watchlist & Personal List Membership Cache (Checkmark badges!)
   ============================================================================ */
#define LM_MAX_BUCKETS (MAX_CUSTOM_LISTS + 1) /* index 0 = "__watchlist", 1.. = user lists */
typedef struct {
  char slug[96];
  char (*imdbs)[24];
  int n;
  int cap;
  int loaded;
  int loading;
} ListMemBucket;

static ListMemBucket lmBuckets[LM_MAX_BUCKETS];
static int lmCount;
static unsigned lmWarmedVer;

static void list_mem_clear(void) {
  for (int i = 0; i < lmCount; i++)
    free(lmBuckets[i].imdbs);
  memset(lmBuckets, 0, sizeof lmBuckets);
  lmCount = 0;
  lmWarmedVer = 0;
}

static ListMemBucket *lm_find_or_add(const char *slug) {
  if (!slug || !*slug)
    return NULL;
  for (int i = 0; i < lmCount; i++)
    if (!strcmp(lmBuckets[i].slug, slug))
      return &lmBuckets[i];
  if (lmCount >= LM_MAX_BUCKETS)
    return NULL;
  ListMemBucket *b = &lmBuckets[lmCount++];
  memset(b, 0, sizeof *b);
  snprintf(b->slug, sizeof b->slug, "%s", slug);
  return b;
}

static void list_mem_set(const char *slug, const char *imdb, int present) {
  if (!slug || !*slug || !imdb || !*imdb)
    return;
  ListMemBucket *b = lm_find_or_add(slug);
  if (!b)
    return;
  int found = -1;
  for (int i = 0; i < b->n; i++) {
    if (!strcmp(b->imdbs[i], imdb)) {
      found = i;
      break;
    }
  }
  if (present && found < 0) {
    if (b->n >= b->cap) {
      int nc = b->cap ? b->cap * 2 : 64;
      char (*p)[24] = realloc(b->imdbs, (size_t)nc * sizeof(*p));
      if (!p)
        return;
      b->imdbs = p;
      b->cap = nc;
    }
    snprintf(b->imdbs[b->n++], 24, "%s", imdb);
    listsVersion++;
  } else if (!present && found >= 0) {
    snprintf(b->imdbs[found], 24, "%s", b->imdbs[b->n - 1]);
    b->n--;
    listsVersion++;
  }
}

typedef struct {
  unsigned gen;
  char slug[96];
} LmReq;

static void on_lm_items(int st, const unsigned char *body, size_t len, void *ud) {
  (void)len;
  LmReq *req = (LmReq *)ud;
  unsigned gen = req->gen;
  char slug[96];
  snprintf(slug, sizeof slug, "%s", req->slug);
  free(req);
  if (gen != traktGen)
    return;
  ListMemBucket *b = lm_find_or_add(slug);
  if (!b)
    return;
  b->loading = 0;
  if (st != 200 || !body)
    return;
  cJSON *arr = net_json(body);
  if (cJSON_IsArray(arr)) {
    b->n = 0;
    const cJSON *e;
    cJSON_ArrayForEach(e, arr) {
      const cJSON *m = cJSON_GetObjectItemCaseSensitive(e, "movie");
      if (!m)
        m = cJSON_GetObjectItemCaseSensitive(e, "show");
      const char *im = js_str(js_obj(m, "ids"), "imdb", "");
      if (!*im)
        continue;
      if (b->n >= b->cap) {
        int nc = b->cap ? b->cap * 2 : 64;
        char (*p)[24] = realloc(b->imdbs, (size_t)nc * sizeof(*p));
        if (!p)
          break;
        b->imdbs = p;
        b->cap = nc;
      }
      snprintf(b->imdbs[b->n++], 24, "%s", im);
    }
    b->loaded = 1;
    listsVersion++;
  }
  net_json_free(arr);
}

static void lm_fetch_bucket(const char *slug, const char *endpoint, const char *hdr) {
  ListMemBucket *b = lm_find_or_add(slug);
  if (!b || b->loaded || b->loading)
    return;
  LmReq *req = calloc(1, sizeof *req);
  if (!req)
    return;
  req->gen = traktGen;
  snprintf(req->slug, sizeof req->slug, "%s", slug);
  b->loading = 1;
  if (!net_get_hdr(endpoint, hdr, on_lm_items, req)) {
    b->loading = 0;
    free(req);
  }
}

void traktrows_warm_list_membership(void) {
  char tok[512], cid[128], hdr[768];
  if (!trakt_auth(tok, sizeof tok, cid, sizeof cid))
    return;
  traktrows_refresh_lists(NULL);
  trakt_hdr(hdr, sizeof hdr, tok, cid);
  lm_fetch_bucket("__watchlist", TRAKT_API "/sync/watchlist?limit=500", hdr);
  for (int i = 0; i < nUserLists; i++) {
    char ep[256];
    snprintf(ep, sizeof ep, TRAKT_API "/users/me/lists/%s/items?limit=500", userLists[i].slug);
    lm_fetch_bucket(userLists[i].slug, ep, hdr);
  }
  lmWarmedVer = listsVersion;
}

int traktrows_in_list(const char *slug, const char *imdb) {
  if (!slug || !*slug || !imdb || !*imdb)
    return 0;
  for (int i = 0; i < lmCount; i++) {
    if (!strcmp(lmBuckets[i].slug, slug)) {
      for (int j = 0; j < lmBuckets[i].n; j++)
        if (!strcmp(lmBuckets[i].imdbs[j], imdb))
          return 1;
      return 0;
    }
  }
  return 0;
}

int traktrows_in_watchlist(const char *imdb) {
  return traktrows_in_list("__watchlist", imdb);
}

int traktrows_in_any_list(const char *imdb) {
  if (!imdb || !*imdb)
    return 0;
  for (int i = 0; i < lmCount; i++) {
    for (int j = 0; j < lmBuckets[i].n; j++)
      if (!strcmp(lmBuckets[i].imdbs[j], imdb))
        return 1;
  }
  return 0;
}

/* ============================================================================
   CUSTOM_FORK: Full Paginated Trakt History, Edit/Reset & Custom watched_at
   ============================================================================ */
typedef struct {
  unsigned gen;
  int limit;
  void (*cb)(TraktHistItem *items, int n, int hasMore, void *ud);
  void *ud;
} HistFetchReq;

static void on_hist_page(int st, const unsigned char *body, size_t len, void *ud) {
  (void)len;
  HistFetchReq *req = (HistFetchReq *)ud;
  if (req->gen != traktGen || st != 200 || !body) {
    if (req->cb)
      req->cb(NULL, 0, 0, req->ud);
    free(req);
    return;
  }
  cJSON *arr = net_json(body);
  if (!cJSON_IsArray(arr)) {
    net_json_free(arr);
    if (req->cb)
      req->cb(NULL, 0, 0, req->ud);
    free(req);
    return;
  }
  int cnt = cJSON_GetArraySize(arr);
  TraktHistItem *out = cnt > 0 ? calloc((size_t)cnt, sizeof *out) : NULL;
  int n = 0;
  const cJSON *e;
  cJSON_ArrayForEach(e, arr) {
    if (!out || n >= cnt)
      break;
    const char *tp = js_str(e, "type", "");
    const char *wa = js_str(e, "watched_at", "");
    const cJSON *idJ = cJSON_GetObjectItemCaseSensitive(e, "id");
    unsigned long long hid = cJSON_IsNumber(idJ) ? (unsigned long long)idJ->valuedouble : 0ULL;
    if (!strcmp(tp, "movie")) {
      const cJSON *m = js_obj(e, "movie");
      const char *im = js_str(js_obj(m, "ids"), "imdb", "");
      if (!*im)
        continue;
      TraktHistItem *it = &out[n++];
      it->histId = hid;
      snprintf(it->imdb, sizeof it->imdb, "%s", im);
      snprintf(it->type, sizeof it->type, "movie");
      snprintf(it->title, sizeof it->title, "%s", js_str(m, "title", im));
      snprintf(it->watchedAt, sizeof it->watchedAt, "%s", wa);
      it->year = (int)js_num(m, "year", 0);
    } else if (!strcmp(tp, "episode")) {
      const cJSON *sh = js_obj(e, "show");
      const cJSON *ep = js_obj(e, "episode");
      const char *im = js_str(js_obj(sh, "ids"), "imdb", "");
      if (!*im)
        continue;
      TraktHistItem *it = &out[n++];
      it->histId = hid;
      snprintf(it->imdb, sizeof it->imdb, "%s", im);
      snprintf(it->type, sizeof it->type, "series");
      snprintf(it->title, sizeof it->title, "%s", js_str(sh, "title", im));
      snprintf(it->epTitle, sizeof it->epTitle, "%s", js_str(ep, "title", ""));
      snprintf(it->watchedAt, sizeof it->watchedAt, "%s", wa);
      it->year = (int)js_num(sh, "year", 0);
      it->season = (int)js_num(ep, "season", 0);
      it->episode = (int)js_num(ep, "number", 0);
    }
  }
  net_json_free(arr);
  int hasMore = (cnt >= req->limit);
  if (req->cb)
    req->cb(out, n, hasMore, req->ud);
  else
    free(out);
  free(req);
}

void traktrows_fetch_history(const char *filter, int page, int limit,
                             void (*cb)(TraktHistItem *items, int n, int hasMore, void *ud), void *ud) {
  char tok[512], cid[128], hdr[768], ep[256];
  if (!trakt_auth(tok, sizeof tok, cid, sizeof cid)) {
    if (cb)
      cb(NULL, 0, 0, ud);
    return;
  }
  if (page < 1)
    page = 1;
  if (limit < 10)
    limit = 40;
  trakt_hdr(hdr, sizeof hdr, tok, cid);
  if (filter && !strcmp(filter, "movies"))
    snprintf(ep, sizeof ep, TRAKT_API "/sync/history/movies?page=%d&limit=%d", page, limit);
  else if (filter && !strcmp(filter, "shows"))
    snprintf(ep, sizeof ep, TRAKT_API "/sync/history/episodes?page=%d&limit=%d", page, limit);
  else
    snprintf(ep, sizeof ep, TRAKT_API "/sync/history?page=%d&limit=%d", page, limit);
  HistFetchReq *req = calloc(1, sizeof *req);
  if (!req) {
    if (cb)
      cb(NULL, 0, 0, ud);
    return;
  }
  req->gen = traktGen;
  req->limit = limit;
  req->cb = cb;
  req->ud = ud;
  if (!net_get_hdr(ep, hdr, on_hist_page, req)) {
    free(req);
    if (cb)
      cb(NULL, 0, 0, ud);
  }
}

void traktrows_remove_history_ids(const unsigned long long *histIds, int nIds,
                                  void (*cb)(int ok, void *ud), void *ud) {
  if (!traktrows_available() || !histIds || nIds <= 0) {
    if (cb)
      cb(0, ud);
    return;
  }
  int cap = nIds > 256 ? 256 : nIds;
  size_t bufCap = (size_t)cap * 24 + 32;
  char *body = malloc(bufCap);
  if (!body) {
    if (cb)
      cb(0, ud);
    return;
  }
  size_t off = (size_t)snprintf(body, bufCap, "{\"ids\":[");
  int added = 0;
  for (int i = 0; i < cap; i++) {
    if (histIds[i] == 0)
      continue;
    off += (size_t)snprintf(body + off, bufCap - off, "%s%llu", added ? "," : "", histIds[i]);
    added++;
  }
  snprintf(body + off, bufCap - off, "]}");
  if (added == 0) {
    free(body);
    if (cb)
      cb(0, ud);
    return;
  }
  trakt_post_action(TRAKT_API "/sync/history/remove", body, cb, ud);
  free(body);
  actLastAt = 0;
  watchedCacheAt = 0;
  watchedVersion++;
}

void traktrows_remove_history_entry(unsigned long long histId, void (*cb)(int ok, void *ud), void *ud) {
  traktrows_remove_history_ids(&histId, 1, cb, ud);
}

static void json_set_num0(cJSON *obj, const char *k) {
  if (!cJSON_IsObject(obj) || !k)
    return;
  cJSON_DeleteItemFromObjectCaseSensitive(obj, k);
  cJSON_AddNumberToObject(obj, k, 0);
}

void traktrows_reset_title_history(const char *type, const char *imdb, const char *videoId,
                                   void (*cb)(int ok, void *ud), void *ud) {
  if (!traktrows_available() || !imdb || strncmp(imdb, "tt", 2) != 0) {
    if (cb)
      cb(0, ud);
    return;
  }
  int isSeries = type && !strcmp(type, "series");
  int singleEp = isSeries && videoId && strchr(videoId, ':') != NULL;
  /* 1) Remove watch history for this title (or specific episode) on Trakt */
  traktrows_set_watched(type, imdb, videoId, 0);
  /* 2) Delete matching paused playback sessions WITHOUT hiding the show on Trakt (/users/hidden/progress_watched),
        so resetting a series to rewatch from S01E01 still appears in Continue Watching / Up Next! */
  char tok[512], cid[128], hdr[768];
  if (trakt_auth(tok, sizeof tok, cid, sizeof cid)) {
    trakt_hdr(hdr, sizeof hdr, tok, cid);
    for (int i = 0; i < nPbCache;) {
      int match = !strcmp(pbCache[i].imdb, imdb) && (!singleEp || !strcmp(pbCache[i].videoId, videoId));
      if (match) {
        if (pbCache[i].playbackId > 0) {
          char url[160];
          snprintf(url, sizeof url, TRAKT_API "/sync/playback/%lld", pbCache[i].playbackId);
          net_send("DELETE", url, hdr, "", 0, 15000, on_trakt_delete_done, NULL);
        }
        pbCache[i] = pbCache[--nPbCache];
      } else {
        i++;
      }
    }
  }
  if (!singleEp) {
    cJSON *lit = lib_get(imdb);
    if (lit) {
      cJSON *st = cJSON_GetObjectItem(lit, "state");
      if (cJSON_IsObject(st)) {
        cJSON_DeleteItemFromObjectCaseSensitive(st, "watched");
        cJSON_DeleteItemFromObjectCaseSensitive(st, "video_id");
        json_set_num0(st, "timeOffset");
        json_set_num0(st, "timesWatched");
        json_set_num0(st, "flaggedWatched");
      }
      lib_save(lit);
    }
    lib_cw_remove(imdb);
  }
  actLastAt = 0;
  watchedCacheAt = 0;
  watchedVersion++;
  app_cw_stale();
  if (cb)
    cb(1, ud);
}

void traktrows_set_watched_at(const char *type, const char *imdb, const char *videoId, const char *watchedAt) {
  if (!watchedAt || !*watchedAt || !strcmp(watchedAt, "now")) {
    traktrows_set_watched(type, imdb, videoId, 1);
    return;
  }
  if (!traktrows_available() || !imdb || strncmp(imdb, "tt", 2) != 0)
    return;
  int isSeries = type && !strcmp(type, "series");
  int se = 0, ep = 0;
  if (isSeries && videoId && *videoId) {
    const char *c1 = strchr(videoId, ':');
    if (c1)
      sscanf(c1 + 1, "%d:%d", &se, &ep);
  }
  char body[420];
  if (isSeries && se > 0 && ep > 0) {
    snprintf(body, sizeof body,
             "{\"shows\":[{\"ids\":{\"imdb\":\"%s\"},\"seasons\":[{\"number\":%d,\"episodes\":[{\"number\":%d,\"watched_at\":\"%s\"}]}]}]}",
             imdb, se, ep, watchedAt);
    trakt_post_action(TRAKT_API "/sync/history", body, NULL, NULL);
    traktrows_mark_ep_watched_local(imdb, se, ep, 1);
  } else if (isSeries) {
    snprintf(body, sizeof body, "{\"shows\":[{\"watched_at\":\"%s\",\"ids\":{\"imdb\":\"%s\"}}]}", watchedAt, imdb);
    trakt_post_action(TRAKT_API "/sync/history", body, NULL, NULL);
    TraktWatchedShow *ws = ws_find_or_add(imdb);
    if (ws)
      ws->fullyWatched = 1;
    traktrows_fetch_show_progress(imdb);
  } else {
    snprintf(body, sizeof body, "{\"movies\":[{\"watched_at\":\"%s\",\"ids\":{\"imdb\":\"%s\"}}]}", watchedAt, imdb);
    trakt_post_action(TRAKT_API "/sync/history", body, NULL, NULL);
    /* Mark locally watched without waiting for next poll */
    int found = 0;
    for (int i = 0; i < nWatchedMovies; i++)
      if (!strcmp(watchedMovies[i].imdb, imdb)) {
        found = 1;
        break;
      }
    if (!found && nWatchedMovies < MAX_WATCHED_MOVIES) {
      snprintf(watchedMovies[nWatchedMovies].imdb, sizeof watchedMovies[0].imdb, "%s", imdb);
      double atMs = iso_to_epoch_ms(watchedAt);
      watchedMovies[nWatchedMovies].atSec = atMs > 0 ? (atMs / 1000.0) : 1.0;
      nWatchedMovies++;
    }
    watchedVersion++;
  }
}

void traktrows_set_season_watched_at(const char *imdb, int season, const int *epNums, int nEps, const char *watchedAt) {
  if (!watchedAt || !*watchedAt || !strcmp(watchedAt, "now")) {
    traktrows_set_season_watched(imdb, season, epNums, nEps, 1);
    return;
  }
  if (!traktrows_available() || !imdb || strncmp(imdb, "tt", 2) != 0 || season <= 0)
    return;
  char body[384];
  snprintf(body, sizeof body,
           "{\"shows\":[{\"ids\":{\"imdb\":\"%s\"},\"seasons\":[{\"number\":%d,\"watched_at\":\"%s\"}]}]}",
           imdb, season, watchedAt);
  trakt_post_action(TRAKT_API "/sync/history", body, NULL, NULL);
  for (int i = 0; i < nEps; i++)
    if (epNums[i] > 0)
      traktrows_mark_ep_watched_local(imdb, season, epNums[i], 1);
  traktrows_fetch_show_progress(imdb);
}

/* CUSTOM_FORK: Strict Trakt-as-Master reconciliation.
   Any movie or series marked watched locally that is NOT watched on this profile's Trakt account
   is automatically cleared from local state + Continue Watching so histories NEVER bleed across profiles. */
static int pb_has_imdb(const char *imdb) {
  if (!imdb || !*imdb)
    return 0;
  for (int i = 0; i < nPbCache; i++)
    if (!strcmp(pbCache[i].imdb, imdb))
      return 1;
  return 0;
}

int traktrows_reconcile_local_lib(int notify) {
  if (!traktrows_available() || !watchedMoviesLoaded || !wsLoaded) {
    if (notify)
      toast(T("Waiting for Trakt watch history\xe2\x80\xa6"), 2400, NULL);
    return 0;
  }
  cJSON *all = lib_all();
  int removed = 0;
  if (cJSON_IsObject(all)) {
    cJSON *lit;
    cJSON_ArrayForEach(lit, all) {
      const char *id = js_str(lit, "_id", lit->string ? lit->string : "");
      const char *type = js_str(lit, "type", "");
      if (!id || strncmp(id, "tt", 2) != 0)
        continue;
      cJSON *st = cJSON_GetObjectItemCaseSensitive(lit, "state");
      if (!cJSON_IsObject(st))
        continue;
      int isSeries = !strcmp(type, "series");
      int locTimes = (int)js_num(st, "timesWatched", 0);
      int locFlag = (int)js_num(st, "flaggedWatched", 0);
      const char *locW = js_str(st, "watched", "");
      double locOff = js_num(st, "timeOffset", 0);
      int locHasWatched = (locTimes > 0 || locFlag > 0 || (locW && *locW));
      if (!locHasWatched && locOff <= 0)
        continue;

      if (!isSeries) {
        if (!traktrows_movie_watched(id)) {
          if (locHasWatched) {
            cJSON_DeleteItemFromObjectCaseSensitive(st, "watched");
            json_set_num0(st, "timesWatched");
            json_set_num0(st, "flaggedWatched");
            removed++;
          }
          if (!pb_has_imdb(id) && locOff > 0) {
            cJSON_DeleteItemFromObjectCaseSensitive(st, "video_id");
            json_set_num0(st, "timeOffset");
            lib_cw_remove(id);
            if (!locHasWatched)
              removed++;
          }
        }
      } else {
        int hasAnyTrakt = 0;
        for (int wi = 0; wi < nWsList; wi++)
          if (!strcmp(wsList[wi].imdb, id) && wsList[wi].neps > 0) {
            hasAnyTrakt = 1;
            break;
          }
        if (!hasAnyTrakt) {
          if (locHasWatched) {
            cJSON_DeleteItemFromObjectCaseSensitive(st, "watched");
            json_set_num0(st, "timesWatched");
            json_set_num0(st, "flaggedWatched");
            removed++;
          }
          if (!pb_has_imdb(id) && locOff > 0) {
            cJSON_DeleteItemFromObjectCaseSensitive(st, "video_id");
            json_set_num0(st, "timeOffset");
            lib_cw_remove(id);
            if (!locHasWatched)
              removed++;
          }
        }
      }
    }
  }
  if (removed > 0) {
    lib_commit();
    watchedVersion++;
    app_cw_stale();
    app_refresh_boards();
  }
  if (notify) {
    if (removed > 0) {
      char msg[128];
      snprintf(msg, sizeof msg, T("Synced with Trakt — %d local items cleared"), removed);
      toast(msg, 3200, NULL);
    } else {
      toast(T("100% synced with Trakt watch history!"), 2600, NULL);
    }
  }
  return removed;
}

static void traktrows_maybe_auto_reconcile(void) {
  if (!traktrows_available() || !watchedMoviesLoaded || !wsLoaded)
    return;
  if (pendingReconcileNotify) {
    pendingReconcileNotify = 0;
    lastReconcileGen = (int)traktGen;
    traktrows_reconcile_local_lib(1);
    return;
  }
  if (lastReconcileGen != (int)traktGen) {
    lastReconcileGen = (int)traktGen;
    traktrows_reconcile_local_lib(0);
  }
}

void traktrows_sync_and_reconcile_now(void) {
  if (!traktrows_available()) {
    toast(T("Connect Trakt to this profile first"), 2600, NULL);
    return;
  }
  pendingReconcileNotify = 1;
  watchedMoviesLoaded = 0;
  wsLoaded = 0;
  pbLoaded = 0;
  pbWarmAt = 0;
  pbWarming = 0;
  watchedCacheAt = 0;
  lastReconcileGen = -1;
  actForceAt = 0;
  actLastAt = 0;
  toast(T("Syncing with Trakt history\xe2\x80\xa6"), 2200, NULL);
  traktrows_warm_playback();
  traktrows_sync_now();
}
