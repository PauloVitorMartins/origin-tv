/* CUSTOM_FORK: Per-profile Trakt tab rows (Watch Next, Watchlist, Watched History, Recommendations, Personal Lists) */
#ifndef SB_TRAKTROWS_H
#define SB_TRAKTROWS_H
#include "core/net.h"
#include "core/stremio.h"

int traktrows_available(void); /* 1 when current profile has Trakt connected in watchHistoryGrant */
int traktrows_defs(CatalogDef *out, int max); /* builds all Trakt rows for the dedicated Trakt tab */
int traktrows_is(const char *url); /* 1 when url starts with "trakt:" */
void traktrows_fetch(const char *url, void (*cb)(ItemList *list, int cached, void *ud), void *ud);
void traktrows_forget(void); /* clear cached lists/data on profile switch or Trakt disconnect */
void traktrows_refresh_lists(void (*on_lists_ready)(void)); /* fetches /users/me/lists for custom Trakt lists */
int traktrows_user_list_count(void);
int traktrows_user_list_get(int idx, char *name, size_t ncap, char *slug, size_t scap);
void traktrows_watchlist_set(const char *type, const char *imdb, int add, void (*cb)(int ok, void *ud), void *ud);
void traktrows_rate(const char *type, const char *imdb, int rating, void (*cb)(int ok, void *ud), void *ud);
void traktrows_list_add(const char *slug, const char *type, const char *imdb, void (*cb)(int ok, void *ud), void *ud);

#endif
