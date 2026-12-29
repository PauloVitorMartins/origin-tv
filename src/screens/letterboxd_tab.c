/* CUSTOM_FORK: Dedicated Letterboxd Tab — Per-Profile Watchlist, Diary, Personal Lists & Official Curated Lists
   Apple tvOS Liquid Glass restraint:
   - Full-bleed unstretched Hero Stage (img_cover_uv) with smooth crossfade
   - Floating Liquid Glass segmented bar: [Watchlist] [Diary] [My Lists] [Letterboxd Lists] + [@username] pill
   - Individual per-profile @username stored in `letterboxdUser` (isolated in stprof.c + synced via Cloudflare Cloud Sync)
   - Zero OAuth friction: public RSS + Watchlist + Lists resolved to IMDb IDs & cached permanently in Cloudflare D1
   - Direct click on any movie opens SCR_DETAIL (streams, Real-Debrid, Autoplay, Trakt ratings/watched) */
#include "screens/letterboxd_tab.h"
#include "cJSON.h"
#include "core/app.h"
#include "core/cloudsync.h"
#include "core/hit.h"
#include "core/i18n.h"
#include "core/keys.h"
#include "core/net.h"
#include "core/store.h"
#include "core/stprof.h"
#include "core/stremio.h"
#include "core/traktrows.h"
#include "platform/plat.h"
#include "ui/gfx.h"
#include "ui/glass.h"
#include "ui/icon.h"
#include "ui/img.h"
#include "ui/orbs.h"
#include "ui/osk.h"
#include "ui/sound.h"
#include "ui/text.h"
#include "ui/widgets.h"
#include <ctype.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <SDL2/SDL.h>

#define LB_GRID_COLS 6
#define LB_HUB_COLS 4
#define LB_MAX_ITEMS 360
#define LB_MAX_LISTS 64

enum {
  LB_SEC_WATCHLIST = 0,
  LB_SEC_DIARY = 1,
  LB_SEC_MYLISTS = 2,
  LB_SEC_CURATED = 3
};

typedef struct {
  char title[128];
  char subtitle[160];
  char user[64];
  char slug[96];
  char badge[32];
  int previewCount;
} LbListCard;

typedef struct {
  Item it;
  char year[12];
  char watchedDate[24];
  float memberRating; /* 0 = unrated, 0.5..5.0 */
} LbFilm;

static struct {
  int inited;
  int seenProfId;
  char username[64];
  char displayName[96];

  int sec;      /* LB_SEC_WATCHLIST..LB_SEC_CURATED */
  int viewMode; /* 0 = section main view, 1 = inside an opened list */
  int zone;     /* 0 = floating glass bar, 1 = content grid / connect CTA */
  int barIdx;   /* viewMode 0: 0..3 sections, 4 = @user pill; viewMode 1: 0 = Back, 1 = Refresh */

  /* User OSK modal */
  int userModal;
  char draft[64];
  Osk osk;

  /* Featured curated lists (loaded once from Worker) */
  LbListCard curated[LB_MAX_LISTS];
  int nCurated;
  int curatedLoaded;
  int curatedLoading;
  unsigned curatedReq;

  /* User overview: Diary + Personal Lists */
  LbFilm diary[LB_MAX_ITEMS];
  int nDiary;
  LbListCard myLists[LB_MAX_LISTS];
  int nMyLists;
  int userLoaded;
  int userLoading;
  char userErr[96];
  unsigned userReq;
  unsigned userGen;

  /* User Watchlist (paginated) */
  LbFilm wl[LB_MAX_ITEMS];
  int nWl;
  int wlPage;
  int wlHasMore;
  int wlLoaded;
  int wlLoading;
  char wlErr[96];
  unsigned wlReq;
  unsigned wlGen;

  /* Opened List Detail (paginated) */
  char openTitle[128];
  char openSub[160];
  char openUser[64];
  char openSlug[96];
  LbFilm listItems[LB_MAX_ITEMS];
  int nListItems;
  int listPage;
  int listHasMore;
  int listLoading;
  char listErr[96];
  unsigned listReq;
  unsigned listGen;

  /* Grid selection & scroll */
  int itemIdx;
  int cardIdx;
  Tween scrollY;

  /* Apple Liquid Glass visual state */
  Orbs orbs;
  Pill segPill;
  char bgCur[512];
  char bgPrev[512];
  double bgSwitch;
} L;

static void sanitize_username(const char *in, char *out, size_t cap) {
  size_t w = 0;
  if (in) {
    while (*in == ' ' || *in == '@')
      in++;
    for (; *in && w + 1 < cap; in++) {
      unsigned char c = (unsigned char)*in;
      if ((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '_' || c == '-')
        out[w++] = (char)tolower(c);
    }
  }
  out[w] = 0;
}

static void lb_base_url(char *out, size_t cap) {
  cloudsync_base_url(out, cap);
  size_t n = strlen(out);
  while (n && out[n - 1] == '/')
    out[--n] = 0;
}

static void parse_film_obj(const cJSON *o, LbFilm *dst) {
  memset(dst, 0, sizeof *dst);
  const cJSON *imdb = cJSON_GetObjectItemCaseSensitive(o, "imdb");
  const cJSON *title = cJSON_GetObjectItemCaseSensitive(o, "title");
  const cJSON *year = cJSON_GetObjectItemCaseSensitive(o, "year");
  const cJSON *poster = cJSON_GetObjectItemCaseSensitive(o, "poster");
  const cJSON *bg = cJSON_GetObjectItemCaseSensitive(o, "backdrop");
  const cJSON *rt = cJSON_GetObjectItemCaseSensitive(o, "rating");
  const cJSON *wd = cJSON_GetObjectItemCaseSensitive(o, "watchedDate");

  snprintf(dst->it.id, sizeof dst->it.id, "%s", cJSON_IsString(imdb) ? imdb->valuestring : "");
  snprintf(dst->it.type, sizeof dst->it.type, "movie");
  snprintf(dst->it.name, sizeof dst->it.name, "%s", cJSON_IsString(title) ? title->valuestring : "");
  snprintf(dst->year, sizeof dst->year, "%s", cJSON_IsString(year) ? year->valuestring : "");
  if (dst->year[0])
    snprintf(dst->it.metaLine, sizeof dst->it.metaLine, "%s", dst->year);
  snprintf(dst->it.poster, sizeof dst->it.poster, "%s", cJSON_IsString(poster) ? poster->valuestring : "");
  snprintf(dst->it.background, sizeof dst->it.background, "%s",
           cJSON_IsString(bg) && bg->valuestring[0] ? bg->valuestring : dst->it.poster);
  if (!strncmp(dst->it.id, "tt", 2))
    snprintf(dst->it.logo, sizeof dst->it.logo, "https://images.metahub.space/logo/medium/%s/img", dst->it.id);
  if (cJSON_IsNumber(rt))
    dst->memberRating = (float)rt->valuedouble;
  if (cJSON_IsString(wd))
    snprintf(dst->watchedDate, sizeof dst->watchedDate, "%s", wd->valuestring);
}

static int current_is_film_grid(void) {
  if (L.viewMode == 1)
    return 1;
  return L.sec == LB_SEC_WATCHLIST || L.sec == LB_SEC_DIARY;
}

static LbFilm *active_films(int *outN) {
  if (L.viewMode == 1) {
    *outN = L.nListItems;
    return L.listItems;
  }
  if (L.sec == LB_SEC_WATCHLIST) {
    *outN = L.nWl;
    return L.wl;
  }
  if (L.sec == LB_SEC_DIARY) {
    *outN = L.nDiary;
    return L.diary;
  }
  *outN = 0;
  return NULL;
}

static LbListCard *active_lists(int *outN) {
  if (L.sec == LB_SEC_MYLISTS) {
    *outN = L.nMyLists;
    return L.myLists;
  }
  if (L.sec == LB_SEC_CURATED) {
    *outN = L.nCurated;
    return L.curated;
  }
  *outN = 0;
  return NULL;
}

static void ensure_visible(int snap) {
  if (current_is_film_grid()) {
    int n = 0;
    active_films(&n);
    if (n <= 0) {
      tween_set(&L.scrollY, 0);
      return;
    }
    int row = L.itemIdx / LB_GRID_COLS;
    float rowH = 393.0f + 34.0f;
    float want = row > 0 ? row * rowH - 22.0f : 0.0f;
    int totalRows = (n + LB_GRID_COLS - 1) / LB_GRID_COLS;
    float visH = SB_H - 504.0f;
    float maxY = totalRows * rowH - visH + 44.0f;
    if (maxY < 0.0f)
      maxY = 0.0f;
    if (want < 0.0f)
      want = 0.0f;
    if (want > maxY)
      want = maxY;
    if (snap)
      tween_set(&L.scrollY, want);
    else
      tween_to(&L.scrollY, want, 0.26f, GLIDE_EASE);
  } else {
    int n = 0;
    active_lists(&n);
    if (n <= 0) {
      tween_set(&L.scrollY, 0);
      return;
    }
    int row = L.cardIdx / LB_HUB_COLS;
    float rowH = 212.0f + 26.0f;
    float want = row > 0 ? row * rowH - 18.0f : 0.0f;
    int totalRows = (n + LB_HUB_COLS - 1) / LB_HUB_COLS;
    float visH = SB_H - 504.0f;
    float maxY = totalRows * rowH - visH + 36.0f;
    if (maxY < 0.0f)
      maxY = 0.0f;
    if (want < 0.0f)
      want = 0.0f;
    if (want > maxY)
      want = maxY;
    if (snap)
      tween_set(&L.scrollY, want);
    else
      tween_to(&L.scrollY, want, 0.26f, GLIDE_EASE);
  }
}

/* ---- Network callbacks ---- */
static void on_featured(int status, const unsigned char *body, size_t len, void *ud) {
  (void)len;
  (void)ud;
  L.curatedLoading = 0;
  L.curatedReq = 0;
  if (status < 200 || status >= 300 || !body)
    return;
  cJSON *j = net_json(body);
  if (!j)
    return;
  const cJSON *arr = cJSON_GetObjectItemCaseSensitive(j, "lists");
  if (cJSON_IsArray(arr)) {
    L.nCurated = 0;
    const cJSON *o;
    cJSON_ArrayForEach(o, arr) {
      if (L.nCurated >= LB_MAX_LISTS || !cJSON_IsObject(o))
        break;
      LbListCard *c = &L.curated[L.nCurated++];
      memset(c, 0, sizeof *c);
      const cJSON *t = cJSON_GetObjectItemCaseSensitive(o, "title");
      const cJSON *sub = cJSON_GetObjectItemCaseSensitive(o, "subtitle");
      const cJSON *u = cJSON_GetObjectItemCaseSensitive(o, "user");
      const cJSON *s = cJSON_GetObjectItemCaseSensitive(o, "slug");
      const cJSON *b = cJSON_GetObjectItemCaseSensitive(o, "badge");
      snprintf(c->title, sizeof c->title, "%s", cJSON_IsString(t) ? t->valuestring : "");
      snprintf(c->subtitle, sizeof c->subtitle, "%s", cJSON_IsString(sub) ? sub->valuestring : "");
      snprintf(c->user, sizeof c->user, "%s", cJSON_IsString(u) ? u->valuestring : "");
      snprintf(c->slug, sizeof c->slug, "%s", cJSON_IsString(s) ? s->valuestring : "");
      snprintf(c->badge, sizeof c->badge, "%s", cJSON_IsString(b) ? b->valuestring : "LETTERBOXD");
    }
    L.curatedLoaded = 1;
  }
  net_json_free(j);
}

static void fetch_featured(void) {
  if (L.curatedLoaded || L.curatedLoading)
    return;
  char base[256], url[384];
  lb_base_url(base, sizeof base);
  snprintf(url, sizeof url, "%s/api/letterboxd/featured", base);
  L.curatedLoading = 1;
  L.curatedReq = net_get(url, on_featured, NULL);
  if (!L.curatedReq)
    L.curatedLoading = 0;
}

static void on_user_overview(int status, const unsigned char *body, size_t len, void *ud) {
  (void)len;
  unsigned gen = (unsigned)(uintptr_t)ud;
  if (gen != L.userGen)
    return;
  L.userLoading = 0;
  L.userReq = 0;
  if (status < 200 || status >= 300 || !body) {
    snprintf(L.userErr, sizeof L.userErr, "%s", T("Could not load Letterboxd profile (check @username)"));
    return;
  }
  cJSON *j = net_json(body);
  if (!j) {
    snprintf(L.userErr, sizeof L.userErr, "%s", T("Invalid Letterboxd response"));
    return;
  }
  L.userErr[0] = 0;
  const cJSON *dn = cJSON_GetObjectItemCaseSensitive(j, "displayName");
  if (cJSON_IsString(dn) && dn->valuestring[0])
    snprintf(L.displayName, sizeof L.displayName, "%s", dn->valuestring);

  L.nDiary = 0;
  const cJSON *dArr = cJSON_GetObjectItemCaseSensitive(j, "diary");
  if (cJSON_IsArray(dArr)) {
    const cJSON *o;
    cJSON_ArrayForEach(o, dArr) {
      if (L.nDiary >= LB_MAX_ITEMS || !cJSON_IsObject(o))
        break;
      LbFilm f;
      parse_film_obj(o, &f);
      if (f.it.id[0] && f.it.name[0])
        L.diary[L.nDiary++] = f;
    }
  }

  L.nMyLists = 0;
  const cJSON *lArr = cJSON_GetObjectItemCaseSensitive(j, "lists");
  if (cJSON_IsArray(lArr)) {
    const cJSON *o;
    cJSON_ArrayForEach(o, lArr) {
      if (L.nMyLists >= LB_MAX_LISTS || !cJSON_IsObject(o))
        break;
      LbListCard *c = &L.myLists[L.nMyLists++];
      memset(c, 0, sizeof *c);
      const cJSON *t = cJSON_GetObjectItemCaseSensitive(o, "title");
      const cJSON *u = cJSON_GetObjectItemCaseSensitive(o, "user");
      const cJSON *s = cJSON_GetObjectItemCaseSensitive(o, "slug");
      const cJSON *pc = cJSON_GetObjectItemCaseSensitive(o, "previewCount");
      snprintf(c->title, sizeof c->title, "%s", cJSON_IsString(t) ? t->valuestring : "");
      snprintf(c->user, sizeof c->user, "%s", cJSON_IsString(u) ? u->valuestring : L.username);
      snprintf(c->slug, sizeof c->slug, "%s", cJSON_IsString(s) ? s->valuestring : "");
      c->previewCount = cJSON_IsNumber(pc) ? (int)pc->valuedouble : 0;
      snprintf(c->badge, sizeof c->badge, "@%s", c->user);
      if (c->previewCount > 0)
        snprintf(c->subtitle, sizeof c->subtitle, "%d %s", c->previewCount, T("titles"));
      else
        snprintf(c->subtitle, sizeof c->subtitle, "%s", T("Personal Letterboxd list"));
    }
  }
  L.userLoaded = 1;
  net_json_free(j);
}

static void fetch_user_overview(int force) {
  if (!L.username[0])
    return;
  if (!force && (L.userLoaded || L.userLoading))
    return;
  if (L.userReq) {
    net_cancel_queued(L.userReq);
    L.userReq = 0;
  }
  L.userGen++;
  L.userLoading = 1;
  L.userErr[0] = 0;
  char base[256], url[512];
  lb_base_url(base, sizeof base);
  snprintf(url, sizeof url, "%s/api/letterboxd/user/%s", base, L.username);
  L.userReq = net_get_timeout(url, 25000, on_user_overview, (void *)(uintptr_t)L.userGen);
  if (!L.userReq)
    L.userLoading = 0;
}

static void on_watchlist(int status, const unsigned char *body, size_t len, void *ud) {
  (void)len;
  unsigned gen = (unsigned)(uintptr_t)ud;
  if (gen != L.wlGen)
    return;
  L.wlLoading = 0;
  L.wlReq = 0;
  if (status < 200 || status >= 300 || !body) {
    if (L.nWl == 0)
      snprintf(L.wlErr, sizeof L.wlErr, "%s", T("Watchlist unavailable or private"));
    L.wlHasMore = 0;
    return;
  }
  cJSON *j = net_json(body);
  if (!j)
    return;
  L.wlErr[0] = 0;
  const cJSON *arr = cJSON_GetObjectItemCaseSensitive(j, "items");
  const cJSON *hm = cJSON_GetObjectItemCaseSensitive(j, "hasMore");
  if (cJSON_IsArray(arr)) {
    const cJSON *o;
    cJSON_ArrayForEach(o, arr) {
      if (L.nWl >= LB_MAX_ITEMS || !cJSON_IsObject(o))
        break;
      LbFilm f;
      parse_film_obj(o, &f);
      if (!f.it.id[0] || !f.it.name[0])
        continue;
      int dup = 0;
      for (int i = 0; i < L.nWl; i++) {
        if (!strcmp(L.wl[i].it.id, f.it.id)) {
          dup = 1;
          break;
        }
      }
      if (!dup)
        L.wl[L.nWl++] = f;
    }
  }
  L.wlHasMore = cJSON_IsTrue(hm) && L.nWl < LB_MAX_ITEMS;
  L.wlLoaded = 1;
  net_json_free(j);
}

static void fetch_watchlist_page(int page, int reset) {
  if (!L.username[0])
    return;
  if (L.wlLoading && !reset)
    return;
  if (reset) {
    if (L.wlReq) {
      net_cancel_queued(L.wlReq);
      L.wlReq = 0;
    }
    L.wlGen++;
    L.nWl = 0;
    L.wlPage = 0;
    L.wlHasMore = 1;
    L.wlLoaded = 0;
    L.wlErr[0] = 0;
  }
  L.wlPage = page;
  L.wlLoading = 1;
  char base[256], url[512];
  lb_base_url(base, sizeof base);
  snprintf(url, sizeof url, "%s/api/letterboxd/watchlist/%s?page=%d", base, L.username, page);
  L.wlReq = net_get_timeout(url, 30000, on_watchlist, (void *)(uintptr_t)L.wlGen);
  if (!L.wlReq)
    L.wlLoading = 0;
}

static void on_list_page(int status, const unsigned char *body, size_t len, void *ud) {
  (void)len;
  unsigned gen = (unsigned)(uintptr_t)ud;
  if (gen != L.listGen)
    return;
  L.listLoading = 0;
  L.listReq = 0;
  if (status < 200 || status >= 300 || !body) {
    if (L.nListItems == 0)
      snprintf(L.listErr, sizeof L.listErr, "%s", T("Could not load Letterboxd list"));
    L.listHasMore = 0;
    return;
  }
  cJSON *j = net_json(body);
  if (!j)
    return;
  L.listErr[0] = 0;
  const cJSON *arr = cJSON_GetObjectItemCaseSensitive(j, "items");
  const cJSON *hm = cJSON_GetObjectItemCaseSensitive(j, "hasMore");
  if (cJSON_IsArray(arr)) {
    const cJSON *o;
    cJSON_ArrayForEach(o, arr) {
      if (L.nListItems >= LB_MAX_ITEMS || !cJSON_IsObject(o))
        break;
      LbFilm f;
      parse_film_obj(o, &f);
      if (!f.it.id[0] || !f.it.name[0])
        continue;
      int dup = 0;
      for (int i = 0; i < L.nListItems; i++) {
        if (!strcmp(L.listItems[i].it.id, f.it.id)) {
          dup = 1;
          break;
        }
      }
      if (!dup)
        L.listItems[L.nListItems++] = f;
    }
  }
  L.listHasMore = cJSON_IsTrue(hm) && L.nListItems < LB_MAX_ITEMS;
  net_json_free(j);
}

static void fetch_list_page(int page, int reset) {
  if (!L.openUser[0] || !L.openSlug[0])
    return;
  if (L.listLoading && !reset)
    return;
  if (reset) {
    if (L.listReq) {
      net_cancel_queued(L.listReq);
      L.listReq = 0;
    }
    L.listGen++;
    L.nListItems = 0;
    L.listPage = 0;
    L.listHasMore = 1;
    L.listErr[0] = 0;
  }
  L.listPage = page;
  L.listLoading = 1;
  char base[256], url[512];
  lb_base_url(base, sizeof base);
  snprintf(url, sizeof url, "%s/api/letterboxd/list/%s/%s?page=%d", base, L.openUser, L.openSlug, page);
  L.listReq = net_get_timeout(url, 30000, on_list_page, (void *)(uintptr_t)L.listGen);
  if (!L.listReq)
    L.listLoading = 0;
}

static void maybe_load_more(void) {
  if (L.viewMode == 1) {
    if (L.listHasMore && !L.listLoading && L.nListItems > 0 && L.itemIdx >= L.nListItems - LB_GRID_COLS * 2)
      fetch_list_page(L.listPage + 1, 0);
  } else if (L.sec == LB_SEC_WATCHLIST) {
    if (L.wlHasMore && !L.wlLoading && L.nWl > 0 && L.itemIdx >= L.nWl - LB_GRID_COLS * 2)
      fetch_watchlist_page(L.wlPage + 1, 0);
  }
}

static void reload_for_username(const char *rawUser) {
  char clean[64];
  sanitize_username(rawUser, clean, sizeof clean);
  snprintf(L.username, sizeof L.username, "%s", clean);
  L.displayName[0] = 0;
  if (L.userReq) {
    net_cancel_queued(L.userReq);
    L.userReq = 0;
  }
  if (L.wlReq) {
    net_cancel_queued(L.wlReq);
    L.wlReq = 0;
  }
  L.userGen++;
  L.wlGen++;
  L.nDiary = 0;
  L.nMyLists = 0;
  L.nWl = 0;
  L.userLoaded = 0;
  L.userLoading = 0;
  L.wlLoaded = 0;
  L.wlLoading = 0;
  L.userErr[0] = 0;
  L.wlErr[0] = 0;
  L.viewMode = 0;
  L.itemIdx = 0;
  L.cardIdx = 0;
  tween_set(&L.scrollY, 0);
  if (L.username[0]) {
    fetch_user_overview(1);
    fetch_watchlist_page(1, 1);
  }
}

static void open_list_card(int idx) {
  int n = 0;
  LbListCard *arr = active_lists(&n);
  if (!arr || idx < 0 || idx >= n)
    return;
  const LbListCard *c = &arr[idx];
  L.viewMode = 1;
  L.zone = 1;
  L.barIdx = 0;
  L.itemIdx = 0;
  tween_set(&L.scrollY, 0);
  snprintf(L.openTitle, sizeof L.openTitle, "%s", c->title);
  snprintf(L.openSub, sizeof L.openSub, "%s", c->subtitle);
  snprintf(L.openUser, sizeof L.openUser, "%s", c->user);
  snprintf(L.openSlug, sizeof L.openSlug, "%s", c->slug);
  orbs_push(&L.orbs, ORB_OK, 0.45f);
  sound_play(SND_TOGGLE);
  fetch_list_page(1, 1);
}

static void open_current_film(void) {
  int n = 0;
  LbFilm *arr = active_films(&n);
  if (!arr || L.itemIdx < 0 || L.itemIdx >= n)
    return;
  DetailParams dp;
  memset(&dp, 0, sizeof dp);
  dp.it = arr[L.itemIdx].it;
  app_go(SCR_DETAIL, &dp, 0);
}

static void open_user_modal(void) {
  L.userModal = 1;
  snprintf(L.draft, sizeof L.draft, "%s", L.username);
  if (osk_system()) {
    osk_system_open(L.draft, KB_TEXT);
    return;
  }
  osk_open(&L.osk);
  L.osk.shift = 0;
}

static void commit_user_modal(void) {
  L.userModal = 0;
  osk_close(&L.osk);
  if (osk_system())
    nkb_close();
  char clean[64];
  sanitize_username(L.draft, clean, sizeof clean);
  store_set("letterboxdUser", clean);
  int pid = sp_current();
  if (pid > 0)
    cloudsync_push_profile_now(pid);
  reload_for_username(clean);
  if (clean[0]) {
    L.sec = LB_SEC_WATCHLIST;
    L.barIdx = 0;
    L.zone = 1;
    char msg[128];
    snprintf(msg, sizeof msg, "Letterboxd @%s conectado!", clean);
    toast(msg, 2600, NULL);
  } else {
    L.sec = LB_SEC_CURATED;
    L.barIdx = LB_SEC_CURATED;
    toast(T("Letterboxd username cleared"), 2200, NULL);
  }
  sound_play(SND_TOGGLE);
}

static void switch_section(int sec) {
  if (sec < 0 || sec > 3)
    return;
  L.viewMode = 0;
  L.sec = sec;
  L.barIdx = sec;
  L.itemIdx = 0;
  L.cardIdx = 0;
  tween_set(&L.scrollY, 0);
  if (sec == LB_SEC_WATCHLIST && L.username[0] && !L.wlLoaded && !L.wlLoading)
    fetch_watchlist_page(1, 1);
  if ((sec == LB_SEC_DIARY || sec == LB_SEC_MYLISTS) && L.username[0] && !L.userLoaded && !L.userLoading)
    fetch_user_overview(0);
  if (sec == LB_SEC_CURATED)
    fetch_featured();
  orbs_push(&L.orbs, ORB_OK, 0.30f);
  sound_play(SND_TOGGLE);
}

/* ---- Hit callbacks ---- */
static void h_bar_foc(int i, int b) { (void)b; topnav_leave(); L.zone = 0; L.barIdx = i; }
static void h_bar_act(int i, int b) {
  (void)b;
  topnav_leave();
  L.zone = 0;
  L.barIdx = i;
  if (L.viewMode == 1) {
    if (i == 0) {
      L.viewMode = 0;
      L.zone = 1;
      ensure_visible(1);
      sound_play(SND_TOGGLE);
    } else {
      fetch_list_page(1, 1);
      sound_play(SND_TOGGLE);
    }
    return;
  }
  if (i == 4)
    open_user_modal();
  else
    switch_section(i);
}
static void h_cta_foc(int i, int b) { (void)i; (void)b; topnav_leave(); L.zone = 1; }
static void h_cta_act(int i, int b) { (void)i; (void)b; topnav_leave(); L.zone = 1; open_user_modal(); }
static void h_card_foc(int i, int b) { (void)b; topnav_leave(); L.zone = 1; L.cardIdx = i; ensure_visible(0); }
static void h_card_act(int i, int b) { (void)b; topnav_leave(); L.zone = 1; L.cardIdx = i; open_list_card(i); }
static void h_item_foc(int i, int b) { (void)b; topnav_leave(); L.zone = 1; L.itemIdx = i; ensure_visible(0); maybe_load_more(); }
static void h_item_act(int i, int b) { (void)b; topnav_leave(); L.zone = 1; L.itemIdx = i; open_current_film(); }

/* ---- Full-bleed unstretched Hero Stage ---- */
static void draw_hero_bg(const char *bgUrl) {
  gfx_rect(0, 0, SB_W, SB_H, RGB(8, 9, 13));
  if (bgUrl && *bgUrl && strcmp(bgUrl, L.bgCur) != 0) {
    snprintf(L.bgPrev, sizeof L.bgPrev, "%s", L.bgCur);
    snprintf(L.bgCur, sizeof L.bgCur, "%s", bgUrl);
    L.bgSwitch = app_now();
  }
  float heroH = 620.0f;
  float boxAsp = SB_W / heroH;
  float k = clampf((float)((app_now() - L.bgSwitch) / 0.45), 0.0f, 1.0f);
  float curAsp = 0.0f, prevAsp = 0.0f;
  GLuint curTex = L.bgCur[0] ? img_get(L.bgCur, 1280, 720, &curAsp) : 0;
  if (!curTex)
    k = 0.0f;
  if (k < 1.0f && L.bgPrev[0]) {
    GLuint prevTex = img_get(L.bgPrev, 1280, 720, &prevAsp);
    if (prevTex && prevAsp > 0.1f) {
      float u0, v0, u1, v1;
      img_cover_uv(prevAsp, boxAsp, 1, &u0, &v0, &u1, &v1);
      gfx_image(prevTex, 0, 0, SB_W, heroH, 0, WHITE_A(218), u0, v0, u1, v1);
    }
  }
  if (curTex && curAsp > 0.1f) {
    float u0, v0, u1, v1;
    img_cover_uv(curAsp, boxAsp, 1, &u0, &v0, &u1, &v1);
    float ka = k < 1.0f ? ease_apply(EASE_CSS_EASE, k) : 1.0f;
    gfx_image(curTex, 0, 0, SB_W, heroH, 0, WHITE_A((int)(218.0f * ka)), u0, v0, u1, v1);
  }
  gfx_rrect_h(0, 0, SB_W * 0.64f, heroH, 0, RGBA(8, 9, 13, 240), RGBA(8, 9, 13, 0));
  gfx_rrect_v(0, 0, SB_W, 135.0f, 0, RGBA(8, 9, 13, 180), RGBA(8, 9, 13, 0));
  gfx_rrect_v(0, 260.0f, SB_W, heroH - 260.0f + 4.0f, 0, RGBA(8, 9, 13, 0), RGB(8, 9, 13));

  /* Restrained Letterboxd cinephile studio ambient glow */
  orbs_draw_col(&L.orbs, 0.18f, RGB(88, 198, 140), RGB(76, 152, 220));
}

static void draw_lb_dots(float x, float y) {
  gfx_rrect(x, y, 10.0f, 10.0f, 5.0f, RGB(255, 128, 0));
  gfx_rrect(x + 13.0f, y, 10.0f, 10.0f, 5.0f, RGB(0, 224, 84));
  gfx_rrect(x + 26.0f, y, 10.0f, 10.0f, 5.0f, RGB(64, 188, 244));
}

static void draw_user_modal(void) {
  gfx_rect(0, 0, SB_W, SB_H, RGBA(7, 8, 12, 240));
  float kw = 10 * 76 + 9 * 8;
  float fx = SB_W * 0.5f - kw * 0.5f, fy = 264.0f, fh = 86.0f;
  draw_lb_dots(SB_W * 0.5f - 18.0f, 102.0f);
  text_draw(T("Connect Letterboxd"), SB_W * 0.5f, 130.0f, 48, 600, WHITE_A(250), -1.0f, 0, ALIGN_CENTER);
  text_draw(T("Type your public Letterboxd @username (no password needed, synced per profile)"), SB_W * 0.5f, 196.0f, 21,
            400, WHITE_A(148), 0, 1060.0f, ALIGN_CENTER);
  lglass_shell(fx, fy, kw, fh, 20.0f, RGBA(18, 20, 30, 194), 1.0f);
  char shown[96];
  snprintf(shown, sizeof shown, "@%s|", L.draft);
  text_draw(shown, SB_W * 0.5f, fy + (fh - text_line_height(34)) * 0.5f, 34, 600, WHITE_A(248), 0, kw - 48.0f,
            ALIGN_CENTER);
  osk_draw(&L.osk, fx, fy + fh + 58.0f, kw);
}

static void format_stars(float rating, char *out, size_t cap) {
  if (rating <= 0.01f) {
    out[0] = 0;
    return;
  }
  int half = (int)roundf(rating * 2.0f);
  if (half % 2 == 0)
    snprintf(out, cap, "%d", half / 2);
  else
    snprintf(out, cap, "%d.5", half / 2);
}

static void draw_film_grid(LbFilm *arr, int n, int loading, const char *errMsg) {
  const float padX = 96.0f;
  float gridTop = 486.0f;
  float cw = 262.0f, ch = 393.0f, cgap = 30.0f, rgap = 34.0f;
  float gridW = LB_GRID_COLS * cw + (LB_GRID_COLS - 1) * cgap;
  float gx0 = (SB_W - gridW) * 0.5f, gy0 = gridTop + 24.0f;

  if (n == 0) {
    if (loading) {
      text_draw(T("Loading Letterboxd\xe2\x80\xa6"), SB_W * 0.5f, SB_H * 0.72f, 26, 500, WHITE_A(168), 0, 0,
                ALIGN_CENTER);
    } else {
      text_draw(errMsg && *errMsg ? errMsg : T("No films found here"), SB_W * 0.5f, SB_H * 0.72f, 24, 500, WHITE_A(155),
                0, 960.0f, ALIGN_CENTER);
    }
    return;
  }
  (void)padX;
  gfx_clip_push(0, gridTop, SB_W, SB_H - gridTop);
  float scroll = L.scrollY.v;
  int firstRow = (int)(scroll / (ch + rgap)) - 1;
  if (firstRow < 0)
    firstRow = 0;
  int startI = firstRow * LB_GRID_COLS;
  int endI = (firstRow + 4) * LB_GRID_COLS;
  if (endI > n)
    endI = n;

  for (int pass = 0; pass < 2; pass++) {
    for (int i = startI; i < endI; i++) {
      int foc = !topNav.active && L.zone == 1 && L.itemIdx == i && !L.userModal;
      if ((pass == 0 && foc) || (pass == 1 && !foc))
        continue;
      int r = i / LB_GRID_COLS, c = i % LB_GRID_COLS;
      float cx = gx0 + c * (cw + cgap);
      float cy = gy0 + r * (ch + rgap) - scroll;
      if (cy + ch < gridTop - 30.0f || cy > SB_H + 60.0f)
        continue;
      const LbFilm *f = &arr[i];
      const Item *it = &f->it;
      unsigned long long lk = lift_key(arr, i);
      float lifted = lift_begin_z(lk, foc, 0.0f, cx, cy, cw, ch, 16.0f, 0.065f);
      char pbuf[512];
      const char *purl = sb_poster_of(it, pbuf, sizeof pbuf);
      GLuint tex = purl && *purl ? img_get_shaped(purl, (int)cw, (int)ch, 16.0f, 1) : 0;
      if (tex)
        gfx_image(tex, cx, cy, cw, ch, 0, WHITE_A(255), 0, 0, 1, 1);
      else {
        ph_surface(cx, cy, cw, ch, 16.0f);
        text_draw_wrapped(it->name, cx + cw * 0.5f, cy + ch * 0.40f, cw - 36.0f, 4, 20, 600, WHITE_A(195), 0,
                          ALIGN_CENTER, 26.0f);
      }
      gfx_rrect_v(cx, cy + ch - 62.0f, cw, 62.0f, 16.0f, RGBA(6, 7, 11, 0), RGBA(6, 7, 11, 174));
      char numStr[16];
      snprintf(numStr, sizeof numStr, "%02d", i + 1);
      text_draw(numStr, cx + 14.0f, cy + ch - 32.0f, 16, 600, WHITE_A(foc ? 245 : 175), 0.3f, 44.0f, ALIGN_LEFT);
      if (f->memberRating > 0.01f) {
        char rs[16];
        format_stars(f->memberRating, rs, sizeof rs);
        char badge[24];
        snprintf(badge, sizeof badge, "\xe2\x98\x85 %s", rs);
        text_draw(badge, cx + cw - 14.0f, cy + ch - 32.0f, 16, 700, RGB(0, 224, 84), 0, 80.0f, ALIGN_RIGHT);
      }
      card_poster_badges(it, cx, cy, cw, 0, 1.0f);
      if (lifted > 0.04f) {
        lglass_rim(cx, cy, cw, ch, 16.0f, 0.06f * lifted, 0.42f * lifted, 1);
        gfx_ring(cx, cy, cw, ch, 16.0f, 2.0f, WHITE_A((int)(225.0f * lifted)));
      } else {
        gfx_ring(cx, cy, cw, ch, 16.0f, 1.0f, WHITE_A(20));
      }
      lift_end(lk, cx, cy, cw, ch, 16.0f);
      hit_add(cx, cy, cw, ch, h_item_foc, h_item_act, i, 0);
    }
  }
  gfx_clip_pop();
  if (loading && n > 0) {
    text_draw(T("Loading more\xe2\x80\xa6"), SB_W * 0.5f, SB_H - 36.0f, 16, 500, WHITE_A(160), 0, 0, ALIGN_CENTER);
  }
}

static void draw_list_cards(LbListCard *arr, int n, int loading, const char *errMsg) {
  float gridTop = 486.0f;
  float cw = 412.0f, ch = 212.0f, cgap = 26.0f, rgap = 26.0f;
  float gridW = LB_HUB_COLS * cw + (LB_HUB_COLS - 1) * cgap;
  float gx0 = (SB_W - gridW) * 0.5f, gy0 = gridTop + 22.0f;

  if (n == 0) {
    text_draw(loading ? T("Loading Letterboxd\xe2\x80\xa6")
                      : (errMsg && *errMsg ? errMsg : T("No public lists found for this profile")),
              SB_W * 0.5f, SB_H * 0.72f, 24, 500, WHITE_A(158), 0, 960.0f, ALIGN_CENTER);
    return;
  }

  gfx_clip_push(0, gridTop, SB_W, SB_H - gridTop);
  float scroll = L.scrollY.v;
  int firstRow = (int)(scroll / (ch + rgap)) - 1;
  if (firstRow < 0)
    firstRow = 0;
  int startI = firstRow * LB_HUB_COLS;
  int endI = (firstRow + 5) * LB_HUB_COLS;
  if (endI > n)
    endI = n;

  for (int pass = 0; pass < 2; pass++) {
    for (int i = startI; i < endI; i++) {
      int foc = !topNav.active && L.zone == 1 && L.cardIdx == i && !L.userModal;
      if ((pass == 0 && foc) || (pass == 1 && !foc))
        continue;
      int r = i / LB_HUB_COLS, c = i % LB_HUB_COLS;
      float cx = gx0 + c * (cw + cgap);
      float cy = gy0 + r * (ch + rgap) - scroll;
      if (cy + ch < gridTop - 30.0f || cy > SB_H + 50.0f)
        continue;
      const LbListCard *lc = &arr[i];
      unsigned long long lk = lift_key(arr, i);
      float lifted = lift_begin_z(lk, foc, 0.0f, cx, cy, cw, ch, 18.0f, 0.055f);

      /* Editorial Liquid Glass Card */
      lglass_shell(cx, cy, cw, ch, 18.0f, foc ? RGBA(24, 28, 38, 224) : RGBA(16, 18, 26, 182), foc ? 1.0f : 0.85f);
      /* Subtle cinephile gradient bar along top */
      uint32_t c0 = (i % 3 == 0) ? RGBA(255, 128, 0, 95) : (i % 3 == 1) ? RGBA(0, 224, 84, 90) : RGBA(64, 188, 244, 95);
      uint32_t c1 = (i % 3 == 0) ? RGBA(0, 224, 84, 42) : (i % 3 == 1) ? RGBA(64, 188, 244, 42) : RGBA(255, 128, 0, 42);
      gfx_rrect_h(cx + 1.0f, cy + 1.0f, cw - 2.0f, 4.0f, 2.0f, c0, c1);

      /* Badge pill */
      float bw = text_width(lc->badge, 12, 700, 1.0f) + 22.0f;
      gfx_rrect(cx + 22.0f, cy + 20.0f, bw, 24.0f, 12.0f, WHITE_A(foc ? 36 : 20));
      text_draw(lc->badge, cx + 22.0f + bw * 0.5f, cy + 24.0f, 12, 700, WHITE_A(foc ? 245 : 185), 1.0f, bw - 8.0f,
                ALIGN_CENTER);

      text_draw_wrapped(lc->title, cx + 22.0f, cy + 62.0f, cw - 44.0f, 2, 23, 700, WHITE_A(252), -0.4f, ALIGN_LEFT,
                        28.0f);
      text_draw_wrapped(lc->subtitle, cx + 22.0f, cy + 128.0f, cw - 44.0f, 2, 15, 400, WHITE_A(162), 0, ALIGN_LEFT,
                        21.0f);

      if (lifted > 0.04f) {
        lglass_rim(cx, cy, cw, ch, 18.0f, 0.06f * lifted, 0.42f * lifted, 1);
        gfx_ring(cx, cy, cw, ch, 18.0f, 2.0f, WHITE_A((int)(228.0f * lifted)));
      } else {
        gfx_ring(cx, cy, cw, ch, 18.0f, 1.0f, WHITE_A(24));
      }
      lift_end(lk, cx, cy, cw, ch, 18.0f);
      hit_add(cx, cy, cw, ch, h_card_foc, h_card_act, i, 0);
    }
  }
  gfx_clip_pop();
}

static void draw_connect_empty_state(void) {
  float boxW = 760.0f, boxH = 260.0f;
  float bx = (SB_W - boxW) * 0.5f, by = 540.0f;
  lglass_shell(bx, by, boxW, boxH, 24.0f, RGBA(15, 17, 25, 186), 0.92f);
  draw_lb_dots(SB_W * 0.5f - 18.0f, by + 32.0f);
  text_draw(T("Connect this profile's Letterboxd"), SB_W * 0.5f, by + 62.0f, 28, 700, WHITE_A(248), -0.4f, boxW - 60.0f,
            ALIGN_CENTER);
  text_draw(T("Enter your public @username to sync Watchlist, Diary & Lists (individual per profile)"), SB_W * 0.5f,
            by + 108.0f, 18, 400, WHITE_A(158), 0, boxW - 80.0f, ALIGN_CENTER);

  const char *btnLbl = T("Enter @username");
  float btnW = text_width(btnLbl, 20, 600, 0) + 64.0f, btnH = 54.0f;
  float btnX = SB_W * 0.5f - btnW * 0.5f, btnY = by + 168.0f;
  int foc = !topNav.active && L.zone == 1 && !L.userModal;
  if (foc) {
    gfx_shadow(btnX, btnY + 6.0f, btnW, btnH, btnH * 0.5f, 22.0f, WHITE_A(40));
    gfx_rrect(btnX, btnY, btnW, btnH, btnH * 0.5f, WHITE_A(248));
  } else {
    lglass_shell(btnX, btnY, btnW, btnH, btnH * 0.5f, RGBA(24, 28, 38, 190), 0.90f);
  }
  text_draw(btnLbl, btnX + btnW * 0.5f, btnY + (btnH - text_line_height(20)) * 0.5f, 20, 600,
            foc ? RGB(10, 11, 16) : WHITE_A(235), -0.1f, btnW - 24.0f, ALIGN_CENTER);
  hit_add(btnX, btnY, btnW, btnH, h_cta_foc, h_cta_act, 0, 0);
}

static void draw(void) {
  const float padX = 96.0f;
  int nFilms = 0;
  LbFilm *films = active_films(&nFilms);
  const LbFilm *ff = (current_is_film_grid() && L.itemIdx >= 0 && L.itemIdx < nFilms) ? &films[L.itemIdx] : NULL;
  draw_hero_bg(ff ? ff->it.background : "");

  /* ---- 1) Editorial Eyebrow ---- */
  draw_lb_dots(padX, 114.0f);
  char eye[192];
  if (L.viewMode == 1)
    snprintf(eye, sizeof eye, "LETTERBOXD  \xc2\xb7  %s", L.openTitle);
  else if (L.username[0])
    snprintf(eye, sizeof eye, "LETTERBOXD  \xc2\xb7  @%s%s%s", L.username, L.displayName[0] ? "  \xc2\xb7  " : "",
             L.displayName);
  else
    snprintf(eye, sizeof eye, "LETTERBOXD  \xc2\xb7  %s", T("Curated cinema lists"));
  text_draw(eye, padX + 48.0f, 111.0f, 15, 600, WHITE_A(162), 1.6f, 1140.0f, ALIGN_LEFT);

  /* ---- 2) Hero Stage Title & Facts ---- */
  if (ff) {
    const Item *it = &ff->it;
    float logoBottom = 286.0f;
    float la = 0.0f;
    LogoLook look;
    GLuint ltex = it->logo[0] ? img_get_logo(it->logo, 520, 130, &la, &look) : 0;
    if (ltex && la >= 0.45f && la <= 9.0f && look.ground != LOGO_LIGHT && look.ground != LOGO_PICTURE) {
      float lw = 480.0f, lh = lw / la;
      if (lh > 114.0f) {
        lh = 114.0f;
        lw = lh * la;
      }
      gfx_image(ltex, padX, logoBottom - lh, lw, lh, 0, WHITE_A(255), 0, 0, 1, 1);
    } else {
      text_draw_wrapped(it->name, padX, logoBottom - 76.0f, 940.0f, 2, 48, 700, WHITE_A(255), -1.1f, ALIGN_LEFT, 56.0f);
    }

    char idxS[16];
    snprintf(idxS, sizeof idxS, "%02d", L.itemIdx + 1);
    float iw = text_width(idxS, 21, 700, 0);
    text_draw(idxS, padX, 304.0f, 21, 700, WHITE_A(248), 0, 60.0f, ALIGN_LEFT);

    char facts[256];
    if (ff->watchedDate[0])
      snprintf(facts, sizeof facts, "   \xc2\xb7   %s   \xc2\xb7   %s %s", ff->year[0] ? ff->year : "-", T("Logged"),
               ff->watchedDate);
    else if (L.viewMode == 1)
      snprintf(facts, sizeof facts, "   \xc2\xb7   %s   \xc2\xb7   %s", ff->year[0] ? ff->year : "-", L.openTitle);
    else
      snprintf(facts, sizeof facts, "   \xc2\xb7   %s   \xc2\xb7   %s", ff->year[0] ? ff->year : "-", T("Watchlist"));
    text_draw(facts, padX + iw, 304.0f, 21, 500, WHITE_A(196), -0.1f, SB_W - padX * 2.0f - iw, ALIGN_LEFT);

    float sx = padX, sy = 340.0f;
    if (ff->memberRating > 0.01f) {
      char rs[16], lbr[48];
      format_stars(ff->memberRating, rs, sizeof rs);
      snprintf(lbr, sizeof lbr, "Letterboxd \xe2\x98\x85 %s", rs);
      text_draw(lbr, sx, sy, 17, 700, RGB(0, 224, 84), 0, 220.0f, ALIGN_LEFT);
      sx += text_width(lbr, 17, 700, 0) + 24.0f;
    }
    if (traktrows_effective_item_watched(it, lib_is_marked_watched(it))) {
      icon_draw("check", sx, sy + 2.0f, 16.0f, RGB(154, 238, 190));
      sx += 22.0f;
      const char *wl = T("Watched");
      text_draw(wl, sx, sy, 17, 600, RGB(154, 238, 190), 0, 140.0f, ALIGN_LEFT);
      sx += text_width(wl, 17, 600, 0) + 22.0f;
    }
    if (traktrows_available()) {
      int rt = traktrows_effective_rating(it->id, 0, NULL);
      if (rt > 0) {
        char rtxt[16];
        if (rt % 2 == 0)
          snprintf(rtxt, sizeof rtxt, "%d", rt / 2);
        else
          snprintf(rtxt, sizeof rtxt, "%d.5", rt / 2);
        icon_draw("lt_star", sx, sy + 2.0f, 15.0f, WHITE_A(235));
        sx += 21.0f;
        text_draw(rtxt, sx, sy, 17, 600, WHITE_A(235), 0, 60.0f, ALIGN_LEFT);
      }
    }
  } else if (L.viewMode == 1) {
    text_draw(L.openTitle, padX, 186.0f, 48, 700, WHITE_A(255), -1.1f, 1140.0f, ALIGN_LEFT);
    text_draw(L.openSub, padX, 254.0f, 22, 400, WHITE_A(188), 0, 960.0f, ALIGN_LEFT);
  } else {
    int nL = 0;
    LbListCard *larr = active_lists(&nL);
    const LbListCard *fl = (!current_is_film_grid() && larr && L.cardIdx >= 0 && L.cardIdx < nL) ? &larr[L.cardIdx] : NULL;
    if (fl) {
      text_draw(fl->title, padX, 186.0f, 48, 700, WHITE_A(255), -1.1f, 1140.0f, ALIGN_LEFT);
      text_draw(fl->subtitle, padX, 254.0f, 22, 400, WHITE_A(194), 0, 980.0f, ALIGN_LEFT);
      char meta[128];
      snprintf(meta, sizeof meta, "@%s  \xc2\xb7  %s", fl->user, T("Press OK to explore"));
      text_draw(meta, padX, 304.0f, 18, 500, WHITE_A(142), 0, 720.0f, ALIGN_LEFT);
    } else {
      text_draw("Letterboxd", padX, 186.0f, 50, 700, WHITE_A(255), -1.2f, 900.0f, ALIGN_LEFT);
      text_draw(T("Your Watchlist, Diary, Personal Lists & Official Letterboxd Rankings"), padX, 256.0f, 22, 400,
                WHITE_A(182), 0, 1020.0f, ALIGN_LEFT);
    }
  }

  /* ---- 3) Floating Apple Liquid Glass Action Bar ---- */
  float barY = 394.0f, barH = 52.0f;
  int barFoc = !topNav.active && L.zone == 0 && !L.userModal;

  if (L.viewMode == 1) {
    char backLbl[64];
    snprintf(backLbl, sizeof backLbl, "\xe2\x86\x90  %s", T("Back"));
    float bw0 = text_width(backLbl, 19, 600, 0) + 48.0f;
    int f0 = barFoc && L.barIdx == 0;
    if (f0) {
      gfx_shadow(padX, barY + 6.0f, bw0, barH, barH * 0.5f, 20.0f, WHITE_A(36));
      gfx_rrect(padX, barY, bw0, barH, barH * 0.5f, WHITE_A(248));
    } else {
      lglass_shell(padX, barY, bw0, barH, barH * 0.5f, RGBA(14, 15, 22, 165), 0.90f);
    }
    text_draw(backLbl, padX + bw0 * 0.5f, barY + (barH - text_line_height(19)) * 0.5f, 19, 600,
              f0 ? RGB(10, 11, 16) : WHITE_A(232), -0.1f, bw0 - 20.0f, ALIGN_CENTER);
    hit_add(padX, barY, bw0, barH, h_bar_foc, h_bar_act, 0, 0);

    const char *refLbl = T("Refresh");
    float bw1 = text_width(refLbl, 19, 600, 0) + 48.0f;
    float bx1 = padX + bw0 + 14.0f;
    int f1 = barFoc && L.barIdx == 1;
    if (f1) {
      gfx_shadow(bx1, barY + 6.0f, bw1, barH, barH * 0.5f, 20.0f, WHITE_A(36));
      gfx_rrect(bx1, barY, bw1, barH, barH * 0.5f, WHITE_A(248));
    } else {
      lglass_shell(bx1, barY, bw1, barH, barH * 0.5f, RGBA(14, 15, 22, 165), 0.90f);
    }
    text_draw(refLbl, bx1 + bw1 * 0.5f, barY + (barH - text_line_height(19)) * 0.5f, 19, f1 ? 600 : 500,
              f1 ? RGB(10, 11, 16) : WHITE_A(228), -0.1f, bw1 - 20.0f, ALIGN_CENTER);
    hit_add(bx1, barY, bw1, barH, h_bar_foc, h_bar_act, 1, 0);
  } else {
    const char *secLbl[4] = {
      T("My Watchlist"),
      T("My Diary"),
      T("My Lists"),
      T("Letterboxd Lists")
    };
    float segW[4], segX[4], segPad = 5.0f, segGap = 4.0f, capW = segPad * 2.0f;
    for (int i = 0; i < 4; i++) {
      segW[i] = text_width(secLbl[i], 19, 600, 0) + 38.0f;
      capW += segW[i] + (i < 3 ? segGap : 0.0f);
    }
    float sx = padX + segPad;
    for (int i = 0; i < 4; i++) {
      segX[i] = sx;
      sx += segW[i] + segGap;
    }
    int pillT = (barFoc && L.barIdx < 4) ? L.barIdx : L.sec;
    pill_to(&L.segPill, segX[pillT], barY + 5.0f, segW[pillT], barH - 10.0f);

    lglass_light(0.16f + 0.22f * pillT);
    lglass_shell(padX, barY, capW, barH, barH * 0.5f, RGBA(14, 15, 22, 165), 0.92f);
    if (L.segPill.a.v > 0.01f) {
      int lit = barFoc && L.barIdx < 4;
      float px0 = L.segPill.x.v, py0 = L.segPill.y.v, pw0 = L.segPill.w.v, ph0 = L.segPill.h.v, pa = L.segPill.a.v;
      if (lit) {
        gfx_shadow(px0, py0 + 4.0f, pw0, ph0, ph0 * 0.5f, 16.0f, WHITE_A((int)(32 * pa)));
        gfx_rrect(px0, py0, pw0, ph0, ph0 * 0.5f, WHITE_A((int)(246 * pa)));
      } else {
        gfx_rrect(px0, py0, pw0, ph0, ph0 * 0.5f, WHITE_A((int)(36 * pa)));
        gfx_ring(px0, py0, pw0, ph0, ph0 * 0.5f, 1.0f, WHITE_A((int)(62 * pa)));
      }
    }
    for (int i = 0; i < 4; i++) {
      int f = barFoc && L.barIdx == i;
      int act = L.sec == i;
      text_draw(secLbl[i], segX[i] + segW[i] * 0.5f, barY + (barH - text_line_height(19)) * 0.5f, 19,
                f || act ? 600 : 500, f ? RGB(10, 11, 16) : act ? WHITE_A(250) : WHITE_A(178), -0.1f, segW[i] - 16.0f,
                ALIGN_CENTER);
      hit_add(segX[i], barY, segW[i], barH, h_bar_foc, h_bar_act, i, 0);
    }

    /* Right: Per-profile @username Liquid Glass Pill */
    char uLbl[80];
    if (L.username[0])
      snprintf(uLbl, sizeof uLbl, "@%s", L.username);
    else
      snprintf(uLbl, sizeof uLbl, "%s", T("Connect @Letterboxd"));
    float uW = fminf(340.0f, fmaxf(200.0f, text_width(uLbl, 19, 600, 0) + 56.0f));
    float uX = SB_W - padX - uW;
    int uf = barFoc && L.barIdx == 4;
    if (uf) {
      gfx_shadow(uX, barY + 6.0f, uW, barH, barH * 0.5f, 20.0f, WHITE_A(36));
      gfx_rrect(uX, barY, uW, barH, barH * 0.5f, WHITE_A(248));
    } else {
      lglass_shell(uX, barY, uW, barH, barH * 0.5f, RGBA(14, 15, 22, 165), 0.92f);
    }
    text_draw(uLbl, uX + uW * 0.5f, barY + (barH - text_line_height(19)) * 0.5f, 19, 600,
              uf ? RGB(10, 11, 16) : (L.username[0] ? RGB(0, 224, 84) : WHITE_A(232)), -0.1f, uW - 24.0f, ALIGN_CENTER);
    hit_add(uX, barY, uW, barH, h_bar_foc, h_bar_act, 4, 0);
  }

  /* Clean hairline divider */
  gfx_rrect_h(padX, 470.0f, (SB_W - padX * 2.0f) * 0.5f, 1.0f, 0, WHITE_A(0), WHITE_A(38));
  gfx_rrect_h(SB_W * 0.5f, 470.0f, (SB_W - padX * 2.0f) * 0.5f, 1.0f, 0, WHITE_A(38), WHITE_A(0));

  /* ---- 4) Main Content Area ---- */
  if (L.viewMode == 1) {
    draw_film_grid(L.listItems, L.nListItems, L.listLoading, L.listErr);
  } else if (L.sec != LB_SEC_CURATED && !L.username[0]) {
    draw_connect_empty_state();
  } else if (L.sec == LB_SEC_WATCHLIST) {
    draw_film_grid(L.wl, L.nWl, L.wlLoading, L.wlErr);
  } else if (L.sec == LB_SEC_DIARY) {
    draw_film_grid(L.diary, L.nDiary, L.userLoading, L.userErr);
  } else if (L.sec == LB_SEC_MYLISTS) {
    draw_list_cards(L.myLists, L.nMyLists, L.userLoading, L.userErr);
  } else {
    draw_list_cards(L.curated, L.nCurated, L.curatedLoading, NULL);
  }

  if (L.userModal)
    draw_user_modal();
}

/* ---- Screen Lifecycle ---- */
static void enter(const void *params) {
  (void)params;
  L.userModal = 0;
  fetch_featured();

  int pid = sp_current();
  char stored[64];
  sanitize_username(store_get("letterboxdUser", ""), stored, sizeof stored);
  if (!L.inited || pid != L.seenProfId || strcmp(stored, L.username) != 0) {
    L.inited = 1;
    L.seenProfId = pid;
    reload_for_username(stored);
    L.sec = L.username[0] ? LB_SEC_WATCHLIST : LB_SEC_CURATED;
    L.barIdx = L.sec;
    L.zone = 1;
  }
}

static void leave(void) {
  if (L.userModal) {
    L.userModal = 0;
    osk_close(&L.osk);
    if (osk_system())
      nkb_close();
  }
}

static void text_in(const char *u) {
  if (!L.userModal || !u)
    return;
  if (!strcmp(u, "\b")) {
    size_t n = strlen(L.draft);
    if (n) {
      n--;
      while (n && (L.draft[n] & 0xc0) == 0x80)
        n--;
      L.draft[n] = 0;
    }
    return;
  }
  if ((unsigned char)u[0] < ' ')
    return;
  size_t n = strlen(L.draft), m = strlen(u);
  if (n + m + 1 < sizeof L.draft) {
    memcpy(L.draft + n, u, m + 1);
    L.osk.shift = 0;
  }
}

static int key(int k) {
  if (L.userModal) {
    if (k == K_BACK && (!L.draft[0] || osk_system() || !L.osk.open)) {
      L.userModal = 0;
      osk_close(&L.osk);
      if (osk_system())
        nkb_close();
      return 1;
    }
    if (osk_system()) {
      if (k == K_OK) {
        if (nkb_on() && !SDL_IsTextInputActive() && !L.draft[0])
          osk_system_open(L.draft, KB_TEXT);
        else
          commit_user_modal();
      }
      return 1;
    }
#if SB_WINDOWED
    if (k == K_OK && plat_text_input() && !app_ptr_pressing()) {
      commit_user_modal();
      return 1;
    }
#endif
    if (osk_key(&L.osk, k, L.draft, sizeof L.draft - 1) == 2)
      commit_user_modal();
    return 1;
  }

  /* ---- Zone 0: Floating Glass Bar ---- */
  if (L.zone == 0) {
    if (k == K_UP) {
      topNav.idx = NAV_LETTERBOXD;
      topnav_focus();
      sound_focus();
      return 1;
    }
    if (k == K_DOWN) {
      L.zone = 1;
      sound_focus();
      return 1;
    }
    int maxBar = L.viewMode == 1 ? 1 : 4;
    if (k == K_LEFT && L.barIdx > 0) {
      L.barIdx--;
      sound_focus();
      return 1;
    }
    if (k == K_RIGHT && L.barIdx < maxBar) {
      L.barIdx++;
      sound_focus();
      return 1;
    }
    if (k == K_OK) {
      h_bar_act(L.barIdx, 0);
      return 1;
    }
    if (k == K_BACK && L.viewMode == 1) {
      L.viewMode = 0;
      L.zone = 1;
      ensure_visible(1);
      sound_play(SND_TOGGLE);
      return 1;
    }
    return 0;
  }

  /* ---- Zone 1: Empty Connect CTA ---- */
  if (L.viewMode == 0 && L.sec != LB_SEC_CURATED && !L.username[0]) {
    if (k == K_UP) {
      L.zone = 0;
      L.barIdx = L.sec;
      sound_focus();
      return 1;
    }
    if (k == K_OK) {
      open_user_modal();
      return 1;
    }
    return 0;
  }

  /* ---- Zone 1: Film Poster Grid (Watchlist / Diary / Inside List) ---- */
  if (current_is_film_grid()) {
    int n = 0;
    active_films(&n);
    if (k == K_BACK && L.viewMode == 1) {
      L.viewMode = 0;
      L.zone = 1;
      ensure_visible(1);
      sound_play(SND_TOGGLE);
      return 1;
    }
    if (n <= 0) {
      if (k == K_UP) {
        L.zone = 0;
        L.barIdx = L.viewMode == 1 ? 0 : L.sec;
        sound_focus();
        return 1;
      }
      return 0;
    }
    int r = L.itemIdx / LB_GRID_COLS;
    int c = L.itemIdx % LB_GRID_COLS;
    if (k == K_UP) {
      if (r == 0) {
        L.zone = 0;
        L.barIdx = L.viewMode == 1 ? 0 : L.sec;
      } else {
        L.itemIdx -= LB_GRID_COLS;
        ensure_visible(0);
      }
      sound_focus();
      return 1;
    }
    if (k == K_DOWN) {
      int next = L.itemIdx + LB_GRID_COLS;
      if (next >= n && (n - 1) / LB_GRID_COLS > r)
        next = n - 1;
      if (next < n) {
        L.itemIdx = next;
        ensure_visible(0);
        maybe_load_more();
        sound_focus();
      }
      return 1;
    }
    if (k == K_LEFT) {
      if (c > 0) {
        L.itemIdx--;
        sound_focus();
      }
      return 1;
    }
    if (k == K_RIGHT) {
      if (c < LB_GRID_COLS - 1 && L.itemIdx + 1 < n) {
        L.itemIdx++;
        maybe_load_more();
        sound_focus();
      }
      return 1;
    }
    if (k == K_OK) {
      open_current_film();
      return 1;
    }
    return 0;
  }

  /* ---- Zone 1: List Cards Hub (My Lists / Curated Letterboxd Lists) ---- */
  {
    int n = 0;
    active_lists(&n);
    if (n <= 0) {
      if (k == K_UP) {
        L.zone = 0;
        L.barIdx = L.sec;
        sound_focus();
        return 1;
      }
      return 0;
    }
    int r = L.cardIdx / LB_HUB_COLS;
    int c = L.cardIdx % LB_HUB_COLS;
    if (k == K_UP) {
      if (r == 0) {
        L.zone = 0;
        L.barIdx = L.sec;
      } else {
        L.cardIdx -= LB_HUB_COLS;
        ensure_visible(0);
      }
      sound_focus();
      return 1;
    }
    if (k == K_DOWN) {
      int next = L.cardIdx + LB_HUB_COLS;
      if (next >= n && (n - 1) / LB_HUB_COLS > r)
        next = n - 1;
      if (next < n) {
        L.cardIdx = next;
        ensure_visible(0);
        sound_focus();
      }
      return 1;
    }
    if (k == K_LEFT) {
      if (c > 0) {
        L.cardIdx--;
        sound_focus();
      }
      return 1;
    }
    if (k == K_RIGHT) {
      if (c < LB_HUB_COLS - 1 && L.cardIdx + 1 < n) {
        L.cardIdx++;
        sound_focus();
      }
      return 1;
    }
    if (k == K_OK) {
      open_list_card(L.cardIdx);
      return 1;
    }
  }
  return 0;
}

static void tick(float dt) {
  if (dt > 0.05f)
    dt = 0.05f;
  osk_tick(&L.osk, dt);
  orbs_step(&L.orbs, dt, 0, 1.15f, 2.8f);
  pill_tick(&L.segPill, dt);
  tween_tick(&L.scrollY, dt);
}

static const Item *focused(void) {
  if (L.userModal || topNav.active || L.zone != 1 || !current_is_film_grid())
    return NULL;
  int n = 0;
  LbFilm *arr = active_films(&n);
  if (arr && L.itemIdx >= 0 && L.itemIdx < n)
    return &arr[L.itemIdx].it;
  return NULL;
}

void letterboxd_tab_from_bar(void) {
  L.zone = 0;
  L.barIdx = L.viewMode == 1 ? 0 : L.sec;
}

Screen letterboxdTabScreen = { enter, leave, key, tick, draw, focused, NULL, text_in, NULL, NULL, NULL, NULL };
