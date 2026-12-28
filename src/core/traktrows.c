/* CUSTOM_FORK: Per-profile Trakt tab rows (Watch Next, Watchlist, Watched History, Recommendations, Personal Lists) */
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

typedef struct {
  char name[72];
  char slug[96];
} TraktUserList;

static TraktUserList userLists[MAX_CUSTOM_LISTS];
static int nUserLists;
static int listsLoaded, listsLoading;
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
  listsCb = NULL;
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
  if (listsLoaded || listsLoading)
    return;
  char tok[512], cid[128];
  if (!trakt_auth(tok, sizeof tok, cid, sizeof cid))
    return;
  listsLoading = 1;
  listsCb = on_lists_ready;
  char hdr[768];
  snprintf(hdr, sizeof hdr,
           "Authorization: Bearer %s\ntrakt-api-version: 2\ntrakt-api-key: %s\nContent-Type: application/json",
           tok, cid);
  net_get_hdr(TRAKT_API "/users/me/lists", hdr, on_user_lists, (void *)(uintptr_t)traktGen);
}

typedef struct {
  char kind[128];
  unsigned gen;
  void (*cb)(ItemList *list, int cached, void *ud);
  void *ud;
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
  if (cap > 40)
    cap = 40;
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
  const char *k = url + 6; /* skip "trakt:" */
  char endpoint[256];
  if (!strcmp(k, "playback"))
    snprintf(endpoint, sizeof endpoint, TRAKT_API "/sync/playback?limit=24");
  else if (!strcmp(k, "upnext"))
    snprintf(endpoint, sizeof endpoint, TRAKT_API "/sync/watched/shows?limit=24");
  else if (!strcmp(k, "watchlist/movies"))
    snprintf(endpoint, sizeof endpoint, TRAKT_API "/sync/watchlist/movies?limit=30");
  else if (!strcmp(k, "watchlist/shows"))
    snprintf(endpoint, sizeof endpoint, TRAKT_API "/sync/watchlist/shows?limit=30");
  else if (!strcmp(k, "history/movies"))
    snprintf(endpoint, sizeof endpoint, TRAKT_API "/sync/history/movies?limit=30");
  else if (!strcmp(k, "history/shows"))
    snprintf(endpoint, sizeof endpoint, TRAKT_API "/sync/history/shows?limit=30");
  else if (!strcmp(k, "recommendations/movies"))
    snprintf(endpoint, sizeof endpoint, TRAKT_API "/recommendations/movies?limit=24");
  else if (!strcmp(k, "recommendations/shows"))
    snprintf(endpoint, sizeof endpoint, TRAKT_API "/recommendations/shows?limit=24");
  else if (!strncmp(k, "list/", 5))
    snprintf(endpoint, sizeof endpoint, TRAKT_API "/users/me/lists/%s/items?limit=30", k + 5);
  else {
    cb(NULL, 0, ud);
    return;
  }

  TraktReq *r = calloc(1, sizeof *r);
  if (!r) {
    cb(NULL, 0, ud);
    return;
  }
  snprintf(r->kind, sizeof r->kind, "%s", k);
  r->gen = traktGen;
  r->cb = cb;
  r->ud = ud;

  char hdr[768];
  snprintf(hdr, sizeof hdr,
           "Authorization: Bearer %s\ntrakt-api-version: 2\ntrakt-api-key: %s\nContent-Type: application/json",
           tok, cid);
  net_get_hdr(endpoint, hdr, on_trakt_resp, r);
}
