/* CUSTOM_FORK: Per-profile Trakt discovery, recommendations, related seeds, Watchlist, ratings & personal lists */
#ifndef SB_TRAKTROWS_H
#define SB_TRAKTROWS_H
#include "core/net.h"
#include "core/stremio.h"

int traktrows_available(void); /* 1 when current profile has Trakt connected in watchHistoryGrant */
int traktrows_defs(CatalogDef *out, int max); /* builds focused Trakt rows for the dedicated Trakt tab */
int traktrows_home_defs(CatalogDef *out, int max); /* personalized Trakt suggestion rows for Home */
int traktrows_kind_defs(const char *type, CatalogDef *out, int max); /* personalized Trakt rows for Movies / Shows tabs */
int traktrows_is(const char *url); /* 1 when url starts with "trakt:" */
void traktrows_fetch(const char *url, void (*cb)(ItemList *list, int cached, void *ud), void *ud);
void traktrows_fetch_page(const char *url, int skip, void (*cb)(ItemList *list, int more, void *ud), void *ud);
void traktrows_forget(void); /* clear cached lists/data on profile switch or Trakt disconnect */
void traktrows_refresh_lists(void (*on_lists_ready)(void)); /* fetches /users/me/lists, hidden shows & recent seeds */
void traktrows_refresh_lists_force(void); /* forces a fresh /users/me/lists fetch */
unsigned traktrows_lists_version(void); /* increments whenever user lists change */
int traktrows_user_list_count(void);
int traktrows_user_list_get(int idx, char *name, size_t ncap, char *slug, size_t scap);
int traktrows_recent_seed(const char *type, int idx, char *title, size_t tcap, char *imdb, size_t icap);
enum { TRAKT_SCOPE_MOVIE = 0, TRAKT_SCOPE_SHOW = 1, TRAKT_SCOPE_SEASON = 2, TRAKT_SCOPE_EPISODE = 3 };

void traktrows_watchlist_set(const char *type, const char *imdb, int add, void (*cb)(int ok, void *ud), void *ud);
void traktrows_rate(const char *type, const char *imdb, int rating, void (*cb)(int ok, void *ud), void *ud);
void traktrows_rate_scoped(const char *imdb, int scope, int season, int episode, int rating,
                           void (*cb)(int ok, void *ud), void *ud);
int traktrows_rating_of(const char *imdb, int scope, int season, int episode); /* 0 if unrated, 1..10 if rated */
/* CUSTOM_FORK: Global 3-tier effective rating cascade:
   - Series: show rating (isAvg=0) -> avg of rated seasons (isAvg=1) -> avg of rated episodes (isAvg=2)
   - Season: season rating (isAvg=0) -> avg of rated episodes in that season (isAvg=1) */
int traktrows_effective_rating(const char *imdb, int isSeries, int *isAvgOut);
int traktrows_effective_season_rating(const char *imdb, int season, int *isAvgOut);
/* CUSTOM_FORK: Instant TMDB ID -> IMDb lookup from cached Trakt watched & ratings lists (0 extra API calls) */
const char *traktrows_imdb_for_tmdb(int tmdbId, int isSeries);
void traktrows_list_add(const char *slug, const char *type, const char *imdb, void (*cb)(int ok, void *ud), void *ud);
void traktrows_list_remove(const char *slug, const char *type, const char *imdb, void (*cb)(int ok, void *ud), void *ud);
void traktrows_list_create(const char *name, const char *privacy, void (*cb)(int ok, const char *slug, void *ud), void *ud);
/* CUSTOM_FORK: Per-profile custom order for Watchlist & Trakt personal lists (synced via Cloud Sync) */
void traktrows_apply_list_order(const char *listKey, ItemList *list);
void traktrows_save_list_order(const char *listKey, const ItemList *list);

/* 2-way Trakt playback progress, watched-episode sync & real-time last_activities polling */
void traktrows_tick(void);
void traktrows_sync_now(void);
int traktrows_reconcile_local_lib(int notify); /* CUSTOM_FORK: strict Trakt-Master cleanup of local watched ghosts */
void traktrows_sync_and_reconcile_now(void);   /* CUSTOM_FORK: force fresh Trakt pull + strict local reconciliation */
void traktrows_warm_playback(void);
void traktrows_fetch_show_progress(const char *imdb);
unsigned traktrows_watched_version(void);
int traktrows_movies_ready(void);
int traktrows_shows_ready(void);
int traktrows_cw_items(ItemList *out, int kind);
int traktrows_cw_remove(const Item *it);
void traktrows_remember_playback(const char *imdb, const char *type, const char *videoId, float progressPct, int forceFresh);
float traktrows_playback_progress(const char *imdb, const char *videoId, double *pausedAtMs);
int traktrows_show_paused_video(const char *imdb, char *outVid, size_t cap, float *outPct);
int traktrows_show_next_video(const char *imdb, char *outVid, size_t cap);
int traktrows_ep_watched(const char *imdb, int season, int episode);
int traktrows_movie_watched(const char *imdb);
int traktrows_item_watched(const Item *it); /* 1 if movie watched or series 100% watched on Trakt */
int traktrows_item_ep_watched(const Item *it); /* 1 if specific episode (videoId) or movie/full series watched on Trakt */
int traktrows_effective_item_watched(const Item *it, int localWatched); /* Trakt-authoritative when loaded */
int traktrows_effective_ep_watched(const Item *it, int localWatched);   /* Trakt-authoritative when loaded */
int traktrows_effective_ep_num_watched(const char *imdb, int season, int episode, int localWatched);
int traktrows_recently_watched(const char *imdb, int isSeries, int season, int episode); /* 1 if watched < 30 days ago */
void traktrows_record_watched_now(const char *imdb, int isSeries, int season, int episode);
void traktrows_mark_ep_watched_local(const char *imdb, int season, int episode, int watched);
void traktrows_set_watched(const char *type, const char *imdb, const char *videoId, int watched);
void traktrows_set_ep_watched(const char *imdb, int season, int episode, int watched);
void traktrows_set_season_watched(const char *imdb, int season, const int *epNums, int nEps, int watched);
/* CUSTOM_FORK: Mark watched with explicit Trakt watched_at ("now", "released", or ISO-8601 UTC string) */
void traktrows_set_watched_at(const char *type, const char *imdb, const char *videoId, const char *watchedAt);
void traktrows_set_season_watched_at(const char *imdb, int season, const int *epNums, int nEps, const char *watchedAt);

/* CUSTOM_FORK: Watchlist & personal list membership checks for checkmark badges in Detail */
void traktrows_warm_list_membership(void);
int traktrows_in_watchlist(const char *imdb);
int traktrows_in_list(const char *slug, const char *imdb);
int traktrows_in_any_list(const char *imdb);

/* CUSTOM_FORK: Full paginated Trakt History + Edit/Remove/Reset API for dedicated History tab */
typedef struct {
  unsigned long long histId;
  char imdb[24];
  char type[16];
  char title[160];
  char epTitle[160];
  char watchedAt[32];
  int year;
  int season;
  int episode;
} TraktHistItem;

void traktrows_fetch_history(const char *filter, int page, int limit,
                             void (*cb)(TraktHistItem *items, int n, int hasMore, void *ud), void *ud);
void traktrows_remove_history_entry(unsigned long long histId, void (*cb)(int ok, void *ud), void *ud);
void traktrows_remove_history_ids(const unsigned long long *histIds, int nIds,
                                  void (*cb)(int ok, void *ud), void *ud);
void traktrows_reset_title_history(const char *type, const char *imdb, const char *videoId,
                                   void (*cb)(int ok, void *ud), void *ud);

void traktrows_scrobble(const char *action, const char *type, const char *imdb, const char *videoId, float progressPct);
void traktrows_scrobble_pause(const char *type, const char *imdb, const char *videoId, float progressPct);

#endif
