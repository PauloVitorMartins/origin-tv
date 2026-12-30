/* CUSTOM_FORK: Dedicated Letterboxd Tab — Apple tvOS Horizontal Carousel Shelves & 4-Poster Strip Cards
   - Dynamic full-bleed Hero Stage (unstretched 16:9 backdrop + official movie logo + Letterboxd & Trakt badges)
   - Compact Liquid Glass Hero Actions: [@username] & [+ Add List] (synced per profile in Cloudflare D1)
   - 5 Smooth Horizontal Carousels:
       1. My Watchlist (2:3 posters + View All -> infinite grid)
       2. My Diary & Ratings (2:3 posters with Letterboxd green star ratings)
       3. My Lists & Saved Lists (4-poster strip cards: user's lists + ANY third-party list pasted in Web Panel or TV + Add card)
       4. Official Letterboxd Rankings (4-poster strip cards)
       5. Studios & Genres (4-poster strip cards)
   - Clicking any list opens a clean 6-column infinite poster shelf; clicking any film opens SCR_DETAIL directly! */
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
#define LB_MAX_ITEMS 360
#define LB_MAX_LISTS 48
#define LB_MAX_ROWS 5

enum {
  LB_ROW_WATCHLIST = 0,
  LB_ROW_DIARY = 1,
  LB_ROW_MYLISTS = 2,
  LB_ROW_RANKINGS = 3,
  LB_ROW_CURATED = 4
};

enum {
  LB_MODAL_NONE = 0,
  LB_MODAL_USER = 1,
  LB_MODAL_ADDLIST = 2
};

typedef struct {
  char title[128];
  char subtitle[160];
  char user[64];
  char slug[96];
  char badge[32];
  char posters[4][256];
  char backdrop[384];
  int previewCount;
  int isSaved;  /* 1 = user-saved third-party list (can be removed) */
  int isAddBtn; /* 1 = "+ Add List" action card at end of carousel */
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
  char seenSavedJson[4096];

  int viewMode;   /* 0 = Carousel Shelves Hub, 1 = Inside an Opened List / Full Watchlist */
  int openIsWl;   /* 1 when viewMode==1 is showing full Watchlist */
  int openIsSaved;/* 1 when viewMode==1 is a removable third-party saved list */
  int zone;       /* viewMode 0: 0 = hero action pills (@user, +Add), 1 = carousels; viewMode 1: 0 = bar, 1 = grid */
  int barIdx;     /* viewMode 0: 0=@user, 1=+Add; viewMode 1: 0=Back, 1=Refresh, 2=Remove */

  /* OSK modal (User or Add List) */
  int modal;
  char draft[128];
  Osk osk;
  unsigned addReq;

  /* Featured lists split into 2 carousels */
  LbListCard rankings[LB_MAX_LISTS];
  int nRankings;
  LbListCard curated[LB_MAX_LISTS];
  int nCurated;
  int curatedLoaded;
  int curatedLoading;
  unsigned curatedReq;

  /* User's saved third-party lists + user's own RSS lists combined for Row 3 */
  LbListCard savedLists[LB_MAX_LISTS];
  int nSavedLists;
  LbListCard rssLists[LB_MAX_LISTS];
  int nRssLists;
  LbListCard myCombined[LB_MAX_LISTS];
  int nMyCombined;

  /* User Diary (Row 2) */
  LbFilm diary[LB_MAX_ITEMS];
  int nDiary;
  int userLoaded;
  int userLoading;
  char userErr[96];
  unsigned userReq;
  unsigned userGen;

  /* User Watchlist (Row 1 + Full Grid) */
  LbFilm wl[LB_MAX_ITEMS];
  int nWl;
  int wlPage;
  int wlHasMore;
  int wlLoaded;
  int wlLoading;
  char wlErr[96];
  unsigned wlReq;
  unsigned wlGen;

  /* Opened List Detail (Mode 1) */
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

  /* Dynamic Carousel Rows state */
  int rowKinds[LB_MAX_ROWS];
  int nRows;
  int curRow;
  int rowIdx[LB_MAX_ROWS];
  Tween rowX[LB_MAX_ROWS];
  Tween shelfY;

  /* Detail Grid state (Mode 1) */
  int itemIdx;
  Tween detY;

  /* Apple Liquid Glass visual state */
  Orbs orbs;
  char bgCur[512];
  char bgPrev[512];
  double bgSwitch;
} L;

static void sanitize_token(const char *in, char *out, size_t cap) {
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

static int parse_list_input(const char *raw, char *outUser, size_t ucap, char *outSlug, size_t scap) {
  if (!raw || !*raw)
    return 0;
  const char *p = strstr(raw, "letterboxd.com/");
  if (p)
    p += 15;
  else
    p = raw;
  while (*p == '/' || *p == ' ' || *p == '@')
    p++;
  const char *slash1 = strchr(p, '/');
  if (!slash1)
    return 0;
  char uRaw[80];
  size_t ulen = (size_t)(slash1 - p);
  if (ulen >= sizeof uRaw)
    ulen = sizeof uRaw - 1;
  memcpy(uRaw, p, ulen);
  uRaw[ulen] = 0;
  const char *q = slash1 + 1;
  if (!strncasecmp(q, "list/", 5))
    q += 5;
  const char *end = q;
  while (*end && *end != '/' && *end != '?' && *end != '#' && *end != ' ')
    end++;
  char sRaw[112];
  size_t slen = (size_t)(end - q);
  if (slen >= sizeof sRaw)
    slen = sizeof sRaw - 1;
  memcpy(sRaw, q, slen);
  sRaw[slen] = 0;
  sanitize_token(uRaw, outUser, ucap);
  sanitize_token(sRaw, outSlug, scap);
  return outUser[0] && outSlug[0];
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

static void parse_posters_arr(const cJSON *arr, char out[4][256]) {
  for (int i = 0; i < 4; i++)
    out[i][0] = 0;
  if (!cJSON_IsArray(arr))
    return;
  int idx = 0;
  const cJSON *it;
  cJSON_ArrayForEach(it, arr) {
    if (idx >= 4)
      break;
    if (cJSON_IsString(it) && it->valuestring[0])
      snprintf(out[idx++], 256, "%s", it->valuestring);
  }
}

/* ---- Saved Third-Party Lists Persistence (per profile in store + Cloudflare D1) ---- */
static void load_saved_lists_from_store(void) {
  const char *raw = store_get("letterboxdLists", "");
  snprintf(L.seenSavedJson, sizeof L.seenSavedJson, "%s", raw ? raw : "");
  L.nSavedLists = 0;
  if (!raw || !*raw)
    return;
  cJSON *arr = cJSON_Parse(raw);
  if (!cJSON_IsArray(arr)) {
    cJSON_Delete(arr);
    return;
  }
  const cJSON *o;
  cJSON_ArrayForEach(o, arr) {
    if (L.nSavedLists >= LB_MAX_LISTS - 2 || !cJSON_IsObject(o))
      break;
    const cJSON *u = cJSON_GetObjectItemCaseSensitive(o, "u");
    const cJSON *s = cJSON_GetObjectItemCaseSensitive(o, "s");
    const cJSON *t = cJSON_GetObjectItemCaseSensitive(o, "t");
    const cJSON *p = cJSON_GetObjectItemCaseSensitive(o, "p");
    const cJSON *bg = cJSON_GetObjectItemCaseSensitive(o, "bg");
    if (!cJSON_IsString(u) || !cJSON_IsString(s) || !u->valuestring[0] || !s->valuestring[0])
      continue;
    LbListCard *c = &L.savedLists[L.nSavedLists++];
    memset(c, 0, sizeof *c);
    snprintf(c->user, sizeof c->user, "%s", u->valuestring);
    snprintf(c->slug, sizeof c->slug, "%s", s->valuestring);
    snprintf(c->title, sizeof c->title, "%s", cJSON_IsString(t) && t->valuestring[0] ? t->valuestring : c->slug);
    snprintf(c->badge, sizeof c->badge, "@%s", c->user);
    snprintf(c->subtitle, sizeof c->subtitle, "%s", T("Saved Letterboxd list"));
    parse_posters_arr(p, c->posters);
    if (cJSON_IsString(bg) && bg->valuestring[0])
      snprintf(c->backdrop, sizeof c->backdrop, "%s", bg->valuestring);
    c->isSaved = 1;
  }
  cJSON_Delete(arr);
}

static void save_saved_lists_to_store(void) {
  cJSON *arr = cJSON_CreateArray();
  if (!arr)
    return;
  for (int i = 0; i < L.nSavedLists && i < 24; i++) {
    const LbListCard *c = &L.savedLists[i];
    cJSON *o = cJSON_CreateObject();
    cJSON_AddStringToObject(o, "u", c->user);
    cJSON_AddStringToObject(o, "s", c->slug);
    cJSON_AddStringToObject(o, "t", c->title);
    cJSON *pa = cJSON_CreateArray();
    for (int k = 0; k < 4; k++)
      if (c->posters[k][0])
        cJSON_AddItemToArray(pa, cJSON_CreateString(c->posters[k]));
    cJSON_AddItemToObject(o, "p", pa);
    cJSON_AddStringToObject(o, "bg", c->backdrop);
    cJSON_AddItemToArray(arr, o);
  }
  char *str = cJSON_PrintUnformatted(arr);
  cJSON_Delete(arr);
  if (str) {
    store_set("letterboxdLists", str);
    snprintf(L.seenSavedJson, sizeof L.seenSavedJson, "%s", str);
    free(str);
    int pid = sp_current();
    if (pid > 0)
      cloudsync_push_profile_now(pid);
  }
}

static void rebuild_my_combined(void) {
  L.nMyCombined = 0;
  for (int i = 0; i < L.nSavedLists && L.nMyCombined < LB_MAX_LISTS - 1; i++)
    L.myCombined[L.nMyCombined++] = L.savedLists[i];
  for (int i = 0; i < L.nRssLists && L.nMyCombined < LB_MAX_LISTS - 1; i++) {
    int dup = 0;
    for (int k = 0; k < L.nMyCombined; k++) {
      if (!strcmp(L.myCombined[k].user, L.rssLists[i].user) && !strcmp(L.myCombined[k].slug, L.rssLists[i].slug)) {
        dup = 1;
        break;
      }
    }
    if (!dup)
      L.myCombined[L.nMyCombined++] = L.rssLists[i];
  }
  /* Final card in My Lists carousel: "+ Add List" action card */
  LbListCard *add = &L.myCombined[L.nMyCombined++];
  memset(add, 0, sizeof *add);
  add->isAddBtn = 1;
  snprintf(add->title, sizeof add->title, "%s", T("Add Letterboxd list"));
  snprintf(add->subtitle, sizeof add->subtitle, "%s", T("Add any public list by user/slug or via Web Panel"));
  snprintf(add->badge, sizeof add->badge, "+");
}

/* ---- Dynamic Carousel Row Layout ---- */
static float row_height(int kind) {
  return (kind == LB_ROW_WATCHLIST || kind == LB_ROW_DIARY) ? 402.0f : 326.0f;
}

static int row_count(int kind) {
  if (kind == LB_ROW_WATCHLIST)
    return L.nWl > 0 ? (L.nWl + (L.wlHasMore || L.nWl > 12 ? 1 : 0)) : 0;
  if (kind == LB_ROW_DIARY)
    return L.nDiary;
  if (kind == LB_ROW_MYLISTS)
    return L.nMyCombined;
  if (kind == LB_ROW_RANKINGS)
    return L.nRankings;
  if (kind == LB_ROW_CURATED)
    return L.nCurated;
  return 0;
}

static void rebuild_rows(int preserveKind) {
  int prevKind = (preserveKind && L.curRow >= 0 && L.curRow < L.nRows) ? L.rowKinds[L.curRow] : -1;
  rebuild_my_combined();
  L.nRows = 0;
  if (L.username[0] && L.nWl > 0)
    L.rowKinds[L.nRows++] = LB_ROW_WATCHLIST;
  if (L.username[0] && L.nDiary > 0)
    L.rowKinds[L.nRows++] = LB_ROW_DIARY;
  int hasPersonalLists = (L.nMyCombined > 1);
  if (hasPersonalLists)
    L.rowKinds[L.nRows++] = LB_ROW_MYLISTS;
  if (L.nRankings > 0)
    L.rowKinds[L.nRows++] = LB_ROW_RANKINGS;
  if (L.nCurated > 0)
    L.rowKinds[L.nRows++] = LB_ROW_CURATED;
  if (!hasPersonalLists)
    L.rowKinds[L.nRows++] = LB_ROW_MYLISTS;

  if (prevKind >= 0 && !(prevKind == LB_ROW_MYLISTS && !hasPersonalLists && L.nRankings > 0)) {
    int found = 0;
    for (int i = 0; i < L.nRows; i++) {
      if (L.rowKinds[i] == prevKind) {
        L.curRow = i;
        found = 1;
        break;
      }
    }
    if (!found && L.curRow >= L.nRows)
      L.curRow = L.nRows > 0 ? L.nRows - 1 : 0;
  } else if (L.curRow >= L.nRows) {
    L.curRow = 0;
  }
  for (int i = 0; i < L.nRows; i++) {
    int cnt = row_count(L.rowKinds[i]);
    if (L.rowIdx[i] >= cnt)
      L.rowIdx[i] = cnt > 0 ? cnt - 1 : 0;
  }
}

static void ensure_shelf_visible(int snap) {
  if (L.nRows <= 0) {
    tween_set(&L.shelfY, 0);
    return;
  }
  float y = 0.0f;
  for (int i = 0; i < L.curRow; i++)
    y += row_height(L.rowKinds[i]);
  float totalH = 0.0f;
  for (int i = 0; i < L.nRows; i++)
    totalH += row_height(L.rowKinds[i]);
  float visH = SB_H - 462.0f;
  float maxY = totalH - visH + 34.0f;
  if (maxY < 0.0f)
    maxY = 0.0f;
  float want = y;
  if (want < 0.0f)
    want = 0.0f;
  if (want > maxY)
    want = maxY;
  if (snap)
    tween_set(&L.shelfY, want);
  else
    tween_to(&L.shelfY, want, 0.28f, GLIDE_EASE);
}

static void ensure_row_x(int r, int snap) {
  if (r < 0 || r >= L.nRows)
    return;
  int kind = L.rowKinds[r];
  int cnt = row_count(kind);
  int idx = L.rowIdx[r];
  int isFilm = (kind == LB_ROW_WATCHLIST || kind == LB_ROW_DIARY);
  float cw = isFilm ? 216.0f : 432.0f;
  float gap = isFilm ? 26.0f : 28.0f;
  float step = cw + gap;
  float viewW = SB_W - 192.0f;
  float totalW = cnt * cw + (cnt > 0 ? (cnt - 1) * gap : 0.0f);
  float maxX = totalW - viewW + 40.0f;
  if (maxX < 0.0f)
    maxX = 0.0f;
  float want = idx * step - 140.0f;
  if (want < 0.0f)
    want = 0.0f;
  if (want > maxX)
    want = maxX;
  if (snap)
    tween_set(&L.rowX[r], want);
  else
    tween_to(&L.rowX[r], want, 0.26f, GLIDE_EASE);
}

static void ensure_det_visible(int snap) {
  int n = L.openIsWl ? L.nWl : L.nListItems;
  if (n <= 0) {
    tween_set(&L.detY, 0);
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
    tween_set(&L.detY, want);
  else
    tween_to(&L.detY, want, 0.26f, GLIDE_EASE);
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
    L.nRankings = 0;
    L.nCurated = 0;
    const cJSON *o;
    cJSON_ArrayForEach(o, arr) {
      if (!cJSON_IsObject(o))
        break;
      const cJSON *row = cJSON_GetObjectItemCaseSensitive(o, "row");
      int isRank = cJSON_IsString(row) && !strcmp(row->valuestring, "rankings");
      LbListCard *dstArr = isRank ? L.rankings : L.curated;
      int *dstN = isRank ? &L.nRankings : &L.nCurated;
      if (*dstN >= LB_MAX_LISTS)
        continue;
      LbListCard *c = &dstArr[(*dstN)++];
      memset(c, 0, sizeof *c);
      const cJSON *t = cJSON_GetObjectItemCaseSensitive(o, "title");
      const cJSON *sub = cJSON_GetObjectItemCaseSensitive(o, "subtitle");
      const cJSON *u = cJSON_GetObjectItemCaseSensitive(o, "user");
      const cJSON *s = cJSON_GetObjectItemCaseSensitive(o, "slug");
      const cJSON *b = cJSON_GetObjectItemCaseSensitive(o, "badge");
      const cJSON *ps = cJSON_GetObjectItemCaseSensitive(o, "posters");
      const cJSON *bg = cJSON_GetObjectItemCaseSensitive(o, "backdrop");
      snprintf(c->title, sizeof c->title, "%s", cJSON_IsString(t) ? t->valuestring : "");
      snprintf(c->subtitle, sizeof c->subtitle, "%s", cJSON_IsString(sub) ? sub->valuestring : "");
      snprintf(c->user, sizeof c->user, "%s", cJSON_IsString(u) ? u->valuestring : "");
      snprintf(c->slug, sizeof c->slug, "%s", cJSON_IsString(s) ? s->valuestring : "");
      snprintf(c->badge, sizeof c->badge, "%s", cJSON_IsString(b) ? b->valuestring : "LETTERBOXD");
      parse_posters_arr(ps, c->posters);
      if (cJSON_IsString(bg) && bg->valuestring[0])
        snprintf(c->backdrop, sizeof c->backdrop, "%s", bg->valuestring);
    }
    L.curatedLoaded = 1;
    rebuild_rows(1);
    ensure_shelf_visible(1);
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

  L.nRssLists = 0;
  const cJSON *lArr = cJSON_GetObjectItemCaseSensitive(j, "lists");
  if (cJSON_IsArray(lArr)) {
    const cJSON *o;
    cJSON_ArrayForEach(o, lArr) {
      if (L.nRssLists >= LB_MAX_LISTS - 2 || !cJSON_IsObject(o))
        break;
      LbListCard *c = &L.rssLists[L.nRssLists++];
      memset(c, 0, sizeof *c);
      const cJSON *t = cJSON_GetObjectItemCaseSensitive(o, "title");
      const cJSON *u = cJSON_GetObjectItemCaseSensitive(o, "user");
      const cJSON *s = cJSON_GetObjectItemCaseSensitive(o, "slug");
      const cJSON *pc = cJSON_GetObjectItemCaseSensitive(o, "previewCount");
      const cJSON *ps = cJSON_GetObjectItemCaseSensitive(o, "posters");
      const cJSON *bg = cJSON_GetObjectItemCaseSensitive(o, "backdrop");
      snprintf(c->title, sizeof c->title, "%s", cJSON_IsString(t) ? t->valuestring : "");
      snprintf(c->user, sizeof c->user, "%s", cJSON_IsString(u) ? u->valuestring : L.username);
      snprintf(c->slug, sizeof c->slug, "%s", cJSON_IsString(s) ? s->valuestring : "");
      c->previewCount = cJSON_IsNumber(pc) ? (int)pc->valuedouble : 0;
      snprintf(c->badge, sizeof c->badge, "@%s", c->user);
      if (c->previewCount > 0)
        snprintf(c->subtitle, sizeof c->subtitle, "%d %s", c->previewCount, T("titles"));
      else
        snprintf(c->subtitle, sizeof c->subtitle, "%s", T("Personal Letterboxd list"));
      parse_posters_arr(ps, c->posters);
      if (cJSON_IsString(bg) && bg->valuestring[0])
        snprintf(c->backdrop, sizeof c->backdrop, "%s", bg->valuestring);
    }
  }
  L.userLoaded = 1;
  rebuild_rows(1);
  ensure_shelf_visible(1);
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
  int had = L.nWl;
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
  if (had == 0 && L.nWl > 0) {
    rebuild_rows(0);
    ensure_shelf_visible(1);
  }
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

static void on_add_list_info(int status, const unsigned char *body, size_t len, void *ud) {
  (void)len;
  (void)ud;
  L.addReq = 0;
  if (status < 200 || status >= 300 || !body) {
    toast(T("List not found or private"), 2800, NULL);
    return;
  }
  cJSON *j = net_json(body);
  if (!j)
    return;
  const cJSON *t = cJSON_GetObjectItemCaseSensitive(j, "title");
  const cJSON *u = cJSON_GetObjectItemCaseSensitive(j, "user");
  const cJSON *s = cJSON_GetObjectItemCaseSensitive(j, "slug");
  const cJSON *ps = cJSON_GetObjectItemCaseSensitive(j, "posters");
  const cJSON *bg = cJSON_GetObjectItemCaseSensitive(j, "backdrop");
  if (cJSON_IsString(u) && cJSON_IsString(s) && u->valuestring[0] && s->valuestring[0]) {
    /* Deduplicate then prepend */
    int w = 0;
    for (int i = 0; i < L.nSavedLists; i++) {
      if (!strcmp(L.savedLists[i].user, u->valuestring) && !strcmp(L.savedLists[i].slug, s->valuestring))
        continue;
      if (w != i)
        L.savedLists[w] = L.savedLists[i];
      w++;
    }
    if (w >= LB_MAX_LISTS - 2)
      w = LB_MAX_LISTS - 3;
    memmove(&L.savedLists[1], &L.savedLists[0], (size_t)w * sizeof L.savedLists[0]);
    LbListCard *c = &L.savedLists[0];
    memset(c, 0, sizeof *c);
    snprintf(c->user, sizeof c->user, "%s", u->valuestring);
    snprintf(c->slug, sizeof c->slug, "%s", s->valuestring);
    snprintf(c->title, sizeof c->title, "%s", cJSON_IsString(t) && t->valuestring[0] ? t->valuestring : c->slug);
    snprintf(c->badge, sizeof c->badge, "@%s", c->user);
    snprintf(c->subtitle, sizeof c->subtitle, "%s", T("Saved Letterboxd list"));
    parse_posters_arr(ps, c->posters);
    if (cJSON_IsString(bg) && bg->valuestring[0])
      snprintf(c->backdrop, sizeof c->backdrop, "%s", bg->valuestring);
    c->isSaved = 1;
    L.nSavedLists = w + 1;
    save_saved_lists_to_store();
    rebuild_rows(1);
    for (int r = 0; r < L.nRows; r++) {
      if (L.rowKinds[r] == LB_ROW_MYLISTS) {
        L.curRow = r;
        L.rowIdx[r] = 0;
        L.zone = 1;
        ensure_row_x(r, 1);
        ensure_shelf_visible(0);
        break;
      }
    }
    char msg[160];
    snprintf(msg, sizeof msg, "%s: %s", T("List added"), c->title);
    toast(msg, 2800, NULL);
    sound_play(SND_TOGGLE);
  }
  net_json_free(j);
}

static void maybe_load_more(void) {
  if (L.viewMode != 1)
    return;
  if (L.openIsWl) {
    if (L.wlHasMore && !L.wlLoading && L.nWl > 0 && L.itemIdx >= L.nWl - LB_GRID_COLS * 2)
      fetch_watchlist_page(L.wlPage + 1, 0);
  } else {
    if (L.listHasMore && !L.listLoading && L.nListItems > 0 && L.itemIdx >= L.nListItems - LB_GRID_COLS * 2)
      fetch_list_page(L.listPage + 1, 0);
  }
}

static void reload_for_username(const char *rawUser) {
  char clean[64];
  sanitize_token(rawUser, clean, sizeof clean);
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
  L.nRssLists = 0;
  L.nWl = 0;
  L.userLoaded = 0;
  L.userLoading = 0;
  L.wlLoaded = 0;
  L.wlLoading = 0;
  L.userErr[0] = 0;
  L.wlErr[0] = 0;
  L.viewMode = 0;
  L.curRow = 0;
  memset(L.rowIdx, 0, sizeof L.rowIdx);
  for (int i = 0; i < LB_MAX_ROWS; i++)
    tween_set(&L.rowX[i], 0);
  tween_set(&L.shelfY, 0);
  rebuild_rows(0);
  if (L.username[0]) {
    fetch_user_overview(1);
    fetch_watchlist_page(1, 1);
  }
}

static void open_modal(int kind) {
  L.modal = kind;
  if (kind == LB_MODAL_USER)
    snprintf(L.draft, sizeof L.draft, "%s", L.username);
  else
    L.draft[0] = 0;
  if (osk_system()) {
    osk_system_open(L.draft, KB_TEXT);
    return;
  }
  osk_open(&L.osk);
  L.osk.shift = 0;
}

static void commit_modal(void) {
  int kind = L.modal;
  L.modal = LB_MODAL_NONE;
  osk_close(&L.osk);
  if (osk_system())
    nkb_close();
  if (kind == LB_MODAL_USER) {
    char clean[64];
    sanitize_token(L.draft, clean, sizeof clean);
    store_set("letterboxdUser", clean);
    int pid = sp_current();
    if (pid > 0)
      cloudsync_push_profile_now(pid);
    reload_for_username(clean);
    if (clean[0]) {
      char msg[128];
      snprintf(msg, sizeof msg, "Letterboxd @%s!", clean);
      toast(msg, 2400, NULL);
    } else {
      toast(T("Letterboxd username cleared"), 2200, NULL);
    }
    sound_play(SND_TOGGLE);
  } else if (kind == LB_MODAL_ADDLIST) {
    char u[64], s[96];
    if (!parse_list_input(L.draft, u, sizeof u, s, sizeof s)) {
      toast(T("Use format: user/list-slug (or full Letterboxd URL)"), 3000, NULL);
      return;
    }
    if (L.addReq) {
      net_cancel_queued(L.addReq);
      L.addReq = 0;
    }
    char base[256], url[512];
    lb_base_url(base, sizeof base);
    snprintf(url, sizeof url, "%s/api/letterboxd/list-info/%s/%s", base, u, s);
    toast(T("Loading Letterboxd…"), 2200, NULL);
    L.addReq = net_get_timeout(url, 20000, on_add_list_info, NULL);
  }
}

static void open_list_card(const LbListCard *c) {
  if (!c)
    return;
  if (c->isAddBtn) {
    open_modal(LB_MODAL_ADDLIST);
    return;
  }
  L.viewMode = 1;
  L.openIsWl = 0;
  L.openIsSaved = c->isSaved;
  L.zone = 1;
  L.barIdx = 0;
  L.itemIdx = 0;
  tween_set(&L.detY, 0);
  snprintf(L.openTitle, sizeof L.openTitle, "%s", c->title);
  snprintf(L.openSub, sizeof L.openSub, "@%s  \xc2\xb7  %s", c->user, c->subtitle);
  snprintf(L.openUser, sizeof L.openUser, "%s", c->user);
  snprintf(L.openSlug, sizeof L.openSlug, "%s", c->slug);
  orbs_push(&L.orbs, ORB_OK, 0.45f);
  sound_play(SND_TOGGLE);
  fetch_list_page(1, 1);
}

static void open_full_watchlist(void) {
  L.viewMode = 1;
  L.openIsWl = 1;
  L.openIsSaved = 0;
  L.zone = 1;
  L.barIdx = 0;
  L.itemIdx = 0;
  tween_set(&L.detY, 0);
  snprintf(L.openTitle, sizeof L.openTitle, "%s", T("My Watchlist"));
  snprintf(L.openSub, sizeof L.openSub, "@%s", L.username);
  orbs_push(&L.orbs, ORB_OK, 0.45f);
  sound_play(SND_TOGGLE);
  if (!L.wlLoaded && !L.wlLoading)
    fetch_watchlist_page(1, 1);
}

static void remove_opened_saved_list(void) {
  if (!L.openIsSaved)
    return;
  int w = 0;
  for (int i = 0; i < L.nSavedLists; i++) {
    if (!strcmp(L.savedLists[i].user, L.openUser) && !strcmp(L.savedLists[i].slug, L.openSlug))
      continue;
    if (w != i)
      L.savedLists[w] = L.savedLists[i];
    w++;
  }
  L.nSavedLists = w;
  save_saved_lists_to_store();
  L.viewMode = 0;
  L.zone = 1;
  rebuild_rows(1);
  ensure_shelf_visible(1);
  toast(T("Saved list removed"), 2200, NULL);
  sound_play(SND_TOGGLE);
}

static void open_film(const LbFilm *f) {
  if (!f || !f->it.id[0])
    return;
  DetailParams dp;
  memset(&dp, 0, sizeof dp);
  dp.it = f->it;
  app_go(SCR_DETAIL, &dp, 0);
}

static const LbListCard *list_at(int kind, int idx) {
  if (kind == LB_ROW_MYLISTS && idx >= 0 && idx < L.nMyCombined)
    return &L.myCombined[idx];
  if (kind == LB_ROW_RANKINGS && idx >= 0 && idx < L.nRankings)
    return &L.rankings[idx];
  if (kind == LB_ROW_CURATED && idx >= 0 && idx < L.nCurated)
    return &L.curated[idx];
  return NULL;
}

static const LbFilm *film_at(int kind, int idx) {
  if (kind == LB_ROW_WATCHLIST && idx >= 0 && idx < L.nWl)
    return &L.wl[idx];
  if (kind == LB_ROW_DIARY && idx >= 0 && idx < L.nDiary)
    return &L.diary[idx];
  return NULL;
}

static void activate_carousel_item(int r, int idx) {
  if (r < 0 || r >= L.nRows)
    return;
  int kind = L.rowKinds[r];
  if (kind == LB_ROW_WATCHLIST) {
    if (idx >= L.nWl)
      open_full_watchlist();
    else
      open_film(&L.wl[idx]);
  } else if (kind == LB_ROW_DIARY) {
    if (idx >= 0 && idx < L.nDiary)
      open_film(&L.diary[idx]);
  } else {
    open_list_card(list_at(kind, idx));
  }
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
      sound_play(SND_TOGGLE);
    } else if (i == 1) {
      if (L.openIsWl)
        fetch_watchlist_page(1, 1);
      else
        fetch_list_page(1, 1);
      sound_play(SND_TOGGLE);
    } else if (i == 2 && L.openIsSaved) {
      remove_opened_saved_list();
    }
    return;
  }
  if (i == 0)
    open_modal(LB_MODAL_USER);
  else
    open_modal(LB_MODAL_ADDLIST);
}
static void h_shelf_foc(int r, int idx) {
  topnav_leave();
  L.zone = 1;
  L.curRow = r;
  L.rowIdx[r] = idx;
  ensure_shelf_visible(0);
  ensure_row_x(r, 0);
}
static void h_shelf_act(int r, int idx) {
  topnav_leave();
  L.zone = 1;
  L.curRow = r;
  L.rowIdx[r] = idx;
  activate_carousel_item(r, idx);
}
static void h_det_foc(int i, int b) {
  (void)b;
  topnav_leave();
  L.zone = 1;
  L.itemIdx = i;
  ensure_det_visible(0);
  maybe_load_more();
}
static void h_det_act(int i, int b) {
  (void)b;
  topnav_leave();
  L.zone = 1;
  L.itemIdx = i;
  LbFilm *arr = L.openIsWl ? L.wl : L.listItems;
  int n = L.openIsWl ? L.nWl : L.nListItems;
  if (i >= 0 && i < n)
    open_film(&arr[i]);
}

/* ---- Rendering helpers ---- */
static void draw_lb_dots(float x, float y) {
  gfx_rrect(x, y, 10.0f, 10.0f, 5.0f, RGB(255, 128, 0));
  gfx_rrect(x + 13.0f, y, 10.0f, 10.0f, 5.0f, RGB(0, 224, 84));
  gfx_rrect(x + 26.0f, y, 10.0f, 10.0f, 5.0f, RGB(64, 188, 244));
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

static void draw_hero_bg(const char *bgUrl) {
  gfx_rect(0, 0, SB_W, SB_H, RGB(8, 9, 13));
  if (bgUrl && *bgUrl && strcmp(bgUrl, L.bgCur) != 0) {
    snprintf(L.bgPrev, sizeof L.bgPrev, "%s", L.bgCur);
    snprintf(L.bgCur, sizeof L.bgCur, "%s", bgUrl);
    L.bgSwitch = app_now();
  }
  float heroH = 600.0f;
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
      gfx_image(prevTex, 0, 0, SB_W, heroH, 0, WHITE_A(222), u0, v0, u1, v1);
    }
  }
  if (curTex && curAsp > 0.1f) {
    float u0, v0, u1, v1;
    img_cover_uv(curAsp, boxAsp, 1, &u0, &v0, &u1, &v1);
    float ka = k < 1.0f ? ease_apply(EASE_CSS_EASE, k) : 1.0f;
    gfx_image(curTex, 0, 0, SB_W, heroH, 0, WHITE_A((int)(222.0f * ka)), u0, v0, u1, v1);
  }
  gfx_rrect_h(0, 0, SB_W * 0.64f, heroH, 0, RGBA(8, 9, 13, 240), RGBA(8, 9, 13, 0));
  gfx_rrect_v(0, 0, SB_W, 132.0f, 0, RGBA(8, 9, 13, 182), RGBA(8, 9, 13, 0));
  gfx_rrect_v(0, 240.0f, SB_W, heroH - 240.0f + 4.0f, 0, RGBA(8, 9, 13, 0), RGB(8, 9, 13));
  orbs_draw_col(&L.orbs, 0.16f, RGB(84, 196, 136), RGB(74, 148, 218));
}

static void draw_modal(void) {
  gfx_rect(0, 0, SB_W, SB_H, RGBA(7, 8, 12, 242));
  float kw = 10 * 76 + 9 * 8;
  float fx = SB_W * 0.5f - kw * 0.5f, fy = 264.0f, fh = 86.0f;
  draw_lb_dots(SB_W * 0.5f - 18.0f, 102.0f);
  if (L.modal == LB_MODAL_USER) {
    text_draw(T("Connect Letterboxd"), SB_W * 0.5f, 130.0f, 48, 600, WHITE_A(250), -1.0f, 0, ALIGN_CENTER);
    text_draw(T("Type your public Letterboxd @username (no password needed, synced per profile)"), SB_W * 0.5f, 196.0f,
              21, 400, WHITE_A(148), 0, 1060.0f, ALIGN_CENTER);
  } else {
    text_draw(T("Add Letterboxd list"), SB_W * 0.5f, 130.0f, 48, 600, WHITE_A(250), -1.0f, 0, ALIGN_CENTER);
    text_draw(T("Type user/list-slug (e.g. a24/every-a24-movie-ever) or paste full URL in Web Panel"), SB_W * 0.5f,
              196.0f, 21, 400, WHITE_A(148), 0, 1140.0f, ALIGN_CENTER);
  }
  lglass_shell(fx, fy, kw, fh, 20.0f, RGBA(18, 20, 30, 194), 1.0f);
  char shown[160];
  if (L.modal == LB_MODAL_USER)
    snprintf(shown, sizeof shown, "@%s|", L.draft);
  else
    snprintf(shown, sizeof shown, "%s|", L.draft);
  text_draw(shown, SB_W * 0.5f, fy + (fh - text_line_height(32)) * 0.5f, 32, 600, WHITE_A(248), 0, kw - 48.0f,
            ALIGN_CENTER);
  osk_draw(&L.osk, fx, fy + fh + 58.0f, kw);
}

/* Iconic Letterboxd 4-Poster Strip Card (432 x 248) */
static void draw_poster_strip_card(const LbListCard *lc, float cx, float cy, float cw, float ch, int foc, int r,
                                   int idx) {
  unsigned long long lk = lift_key(lc, r * 128 + idx);
  float lifted = lift_begin_z(lk, foc, 0.0f, cx, cy, cw, ch, 18.0f, 0.055f);

  if (lc->isAddBtn) {
    lglass_shell(cx, cy, cw, ch, 18.0f, foc ? RGBA(26, 32, 44, 232) : RGBA(16, 18, 26, 182), foc ? 1.0f : 0.85f);
    gfx_rrect(cx + cw * 0.5f - 28.0f, cy + 54.0f, 56.0f, 56.0f, 28.0f,
              foc ? WHITE_A(245) : RGBA(0, 224, 84, 38));
    text_draw("+", cx + cw * 0.5f, cy + 58.0f, 38, 600, foc ? RGB(10, 12, 16) : RGB(0, 224, 84), 0, 56.0f,
              ALIGN_CENTER);
    text_draw(lc->title, cx + cw * 0.5f, cy + 132.0f, 22, 700, WHITE_A(250), -0.3f, cw - 36.0f, ALIGN_CENTER);
    text_draw_wrapped(lc->subtitle, cx + cw * 0.5f, cy + 166.0f, cw - 48.0f, 2, 15, 400, WHITE_A(162), 0, ALIGN_CENTER,
                      21.0f);
  } else {
    /* Card dark surface */
    gfx_rrect(cx, cy, cw, ch, 18.0f, RGBA(15, 17, 24, 235));
    /* Top 168px: 4 side-by-side movie posters (authentic Letterboxd list strip!) */
    float stripH = 166.0f;
    float gap = 3.0f;
    float pw = (cw - 12.0f - gap * 3.0f) * 0.25f;
    float ph = stripH - 12.0f;
    for (int k = 0; k < 4; k++) {
      float px = cx + 6.0f + k * (pw + gap);
      float py = cy + 6.0f;
      GLuint tex = lc->posters[k][0] ? img_get_shaped(lc->posters[k], (int)pw, (int)ph, 8.0f, 1) : 0;
      if (tex)
        gfx_image(tex, px, py, pw, ph, 0, WHITE_A(255), 0, 0, 1, 1);
      else
        ph_surface(px, py, pw, ph, 8.0f);
    }
    /* Subtle frosted bottom caption area */
    gfx_rrect_v(cx, cy + stripH - 22.0f, cw, ch - stripH + 22.0f, 18.0f, RGBA(14, 16, 23, 0), RGBA(12, 14, 20, 244));
    text_draw(lc->title, cx + 16.0f, cy + stripH + 10.0f, 21, 700, WHITE_A(252), -0.3f, cw - 32.0f, ALIGN_LEFT);
    char meta[96];
    snprintf(meta, sizeof meta, "@%s  \xc2\xb7  %s", lc->user, lc->badge[0] ? lc->badge : "Letterboxd");
    text_draw(meta, cx + 16.0f, cy + stripH + 40.0f, 15, 500, lc->isSaved ? RGB(0, 224, 84) : WHITE_A(162), 0,
              cw - 32.0f, ALIGN_LEFT);
  }

  if (lifted > 0.04f) {
    lglass_rim(cx, cy, cw, ch, 18.0f, 0.06f * lifted, 0.42f * lifted, 1);
    gfx_ring(cx, cy, cw, ch, 18.0f, 2.2f, WHITE_A((int)(235.0f * lifted)));
  } else {
    gfx_ring(cx, cy, cw, ch, 18.0f, 1.0f, WHITE_A(24));
  }
  lift_end(lk, cx, cy, cw, ch, 18.0f);
  hit_add(cx, cy, cw, ch, h_shelf_foc, h_shelf_act, r, idx);
}

static void draw_hero_film_info(const LbFilm *ff, const char *ctxLabel, int rankNum) {
  const float padX = 96.0f;
  const Item *it = &ff->it;
  float logoBottom = 286.0f;
  float la = 0.0f;
  LogoLook look;
  GLuint ltex = it->logo[0] ? img_get_logo(it->logo, 520, 126, &la, &look) : 0;
  if (ltex && la >= 0.45f && la <= 9.0f && look.ground != LOGO_LIGHT && look.ground != LOGO_PICTURE) {
    float lw = 480.0f, lh = lw / la;
    if (lh > 112.0f) {
      lh = 112.0f;
      lw = lh * la;
    }
    gfx_image(ltex, padX, logoBottom - lh, lw, lh, 0, WHITE_A(255), 0, 0, 1, 1);
  } else {
    text_draw_wrapped(it->name, padX, logoBottom - 76.0f, 920.0f, 2, 48, 700, WHITE_A(255), -1.1f, ALIGN_LEFT, 56.0f);
  }

  float fx = padX;
  if (rankNum > 0) {
    char idxS[16];
    snprintf(idxS, sizeof idxS, "%02d", rankNum);
    text_draw(idxS, fx, 304.0f, 21, 700, WHITE_A(248), 0, 60.0f, ALIGN_LEFT);
    fx += text_width(idxS, 21, 700, 0);
  }
  char facts[256];
  if (ff->watchedDate[0])
    snprintf(facts, sizeof facts, "%s%s   \xc2\xb7   %s %s", rankNum > 0 ? "   \xc2\xb7   " : "",
             ff->year[0] ? ff->year : "-", T("Logged"), ff->watchedDate);
  else
    snprintf(facts, sizeof facts, "%s%s   \xc2\xb7   %s", rankNum > 0 ? "   \xc2\xb7   " : "",
             ff->year[0] ? ff->year : "-", ctxLabel ? ctxLabel : "Letterboxd");
  text_draw(facts, fx, 304.0f, 21, 500, WHITE_A(196), -0.1f, 960.0f, ALIGN_LEFT);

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
}

/* ---- Mode 1: Inside a List / Full Watchlist (6-Column Infinite Poster Shelf) ---- */
static void draw_detail_view(void) {
  const float padX = 96.0f;
  LbFilm *arr = L.openIsWl ? L.wl : L.listItems;
  int n = L.openIsWl ? L.nWl : L.nListItems;
  int loading = L.openIsWl ? L.wlLoading : L.listLoading;
  const char *err = L.openIsWl ? L.wlErr : L.listErr;
  const LbFilm *ff = (L.itemIdx >= 0 && L.itemIdx < n) ? &arr[L.itemIdx] : NULL;
  draw_hero_bg(ff ? ff->it.background : "");

  draw_lb_dots(padX, 114.0f);
  char eye[192];
  snprintf(eye, sizeof eye, "LETTERBOXD  \xc2\xb7  %s", L.openTitle);
  text_draw(eye, padX + 48.0f, 111.0f, 15, 600, WHITE_A(162), 1.6f, 1140.0f, ALIGN_LEFT);

  if (ff) {
    draw_hero_film_info(ff, L.openTitle, L.itemIdx + 1);
  } else {
    text_draw(L.openTitle, padX, 186.0f, 48, 700, WHITE_A(255), -1.1f, 1140.0f, ALIGN_LEFT);
    text_draw(L.openSub, padX, 254.0f, 22, 400, WHITE_A(188), 0, 960.0f, ALIGN_LEFT);
  }

  /* Liquid Glass Action Bar */
  float barY = 394.0f, barH = 50.0f;
  int barFoc = !topNav.active && L.zone == 0 && !L.modal;
  char backLbl[64];
  snprintf(backLbl, sizeof backLbl, "\xe2\x86\x90  %s", T("Back"));
  float bw0 = text_width(backLbl, 19, 600, 0) + 46.0f;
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
  float bw1 = text_width(refLbl, 19, 600, 0) + 46.0f;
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

  if (L.openIsSaved) {
    const char *rmLbl = T("Remove saved list");
    float bw2 = text_width(rmLbl, 18, 600, 0) + 44.0f;
    float bx2 = bx1 + bw1 + 14.0f;
    int f2 = barFoc && L.barIdx == 2;
    if (f2) {
      gfx_rrect(bx2, barY, bw2, barH, barH * 0.5f, RGB(220, 56, 56));
    } else {
      lglass_shell(bx2, barY, bw2, barH, barH * 0.5f, RGBA(42, 14, 18, 175), 0.90f);
    }
    text_draw(rmLbl, bx2 + bw2 * 0.5f, barY + (barH - text_line_height(18)) * 0.5f, 18, 600,
              f2 ? WHITE_A(255) : RGB(248, 162, 162), 0, bw2 - 18.0f, ALIGN_CENTER);
    hit_add(bx2, barY, bw2, barH, h_bar_foc, h_bar_act, 2, 0);
  }

  gfx_rrect_h(padX, 468.0f, (SB_W - padX * 2.0f) * 0.5f, 1.0f, 0, WHITE_A(0), WHITE_A(38));
  gfx_rrect_h(SB_W * 0.5f, 468.0f, (SB_W - padX * 2.0f) * 0.5f, 1.0f, 0, WHITE_A(38), WHITE_A(0));

  float gridTop = 484.0f;
  float cw = 262.0f, ch = 393.0f, cgap = 30.0f, rgap = 34.0f;
  float gridW = LB_GRID_COLS * cw + (LB_GRID_COLS - 1) * cgap;
  float gx0 = (SB_W - gridW) * 0.5f, gy0 = gridTop + 24.0f;

  if (n == 0) {
    text_draw(loading ? T("Loading Letterboxd\xe2\x80\xa6") : (err && *err ? err : T("No films found here")),
              SB_W * 0.5f, SB_H * 0.72f, 24, 500, WHITE_A(162), 0, 960.0f, ALIGN_CENTER);
    return;
  }

  gfx_clip_push(0, gridTop, SB_W, SB_H - gridTop);
  float scroll = L.detY.v;
  int firstRow = (int)(scroll / (ch + rgap)) - 1;
  if (firstRow < 0)
    firstRow = 0;
  int startI = firstRow * LB_GRID_COLS;
  int endI = (firstRow + 4) * LB_GRID_COLS;
  if (endI > n)
    endI = n;

  for (int pass = 0; pass < 2; pass++) {
    for (int i = startI; i < endI; i++) {
      int foc = !topNav.active && L.zone == 1 && L.itemIdx == i && !L.modal;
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
      gfx_rrect_v(cx, cy + ch - 60.0f, cw, 60.0f, 16.0f, RGBA(6, 7, 11, 0), RGBA(6, 7, 11, 174));
      char numStr[16];
      snprintf(numStr, sizeof numStr, "%02d", i + 1);
      text_draw(numStr, cx + 14.0f, cy + ch - 32.0f, 16, 600, WHITE_A(foc ? 245 : 175), 0.3f, 44.0f, ALIGN_LEFT);
      card_poster_badges(it, cx, cy, cw, 0, 1.0f);
      if (lifted > 0.04f) {
        lglass_rim(cx, cy, cw, ch, 16.0f, 0.06f * lifted, 0.42f * lifted, 1);
        gfx_ring(cx, cy, cw, ch, 16.0f, 2.0f, WHITE_A((int)(225.0f * lifted)));
      } else {
        gfx_ring(cx, cy, cw, ch, 16.0f, 1.0f, WHITE_A(20));
      }
      float hp = foc ? app_hold_progress() : 0.0f;
      if (hp > 0.0f)
        hold_trace_draw(cx, cy, cw, ch, 16.0f, ease_apply(EASE_IN_OUT, hp));
      lift_end(lk, cx, cy, cw, ch, 16.0f);
      hit_add(cx, cy, cw, ch, h_det_foc, h_det_act, i, 0);
    }
  }
  gfx_clip_pop();
  if (loading && n > 0)
    text_draw(T("Loading more\xe2\x80\xa6"), SB_W * 0.5f, SB_H - 36.0f, 16, 500, WHITE_A(160), 0, 0, ALIGN_CENTER);
}

/* ---- Mode 0: Apple tvOS Horizontal Carousel Shelves ---- */
static void draw(void) {
  if (L.viewMode == 1) {
    draw_detail_view();
    if (L.modal)
      draw_modal();
    return;
  }

  const float padX = 96.0f;
  const LbFilm *heroFilm = NULL;
  const LbListCard *heroList = NULL;
  const char *heroBg = "";
  const char *filmCtx = "Letterboxd";

  if (L.curRow >= 0 && L.curRow < L.nRows) {
    int kind = L.rowKinds[L.curRow];
    int idx = L.rowIdx[L.curRow];
    if (kind == LB_ROW_WATCHLIST) {
      heroFilm = film_at(kind, idx);
      filmCtx = T("My Watchlist");
    } else if (kind == LB_ROW_DIARY) {
      heroFilm = film_at(kind, idx);
      filmCtx = T("My Diary");
    } else {
      heroList = list_at(kind, idx);
    }
  }
  if (heroFilm)
    heroBg = heroFilm->it.background;
  else if (heroList && heroList->backdrop[0])
    heroBg = heroList->backdrop;
  else if (L.nRankings > 0 && L.rankings[0].backdrop[0])
    heroBg = L.rankings[0].backdrop;

  draw_hero_bg(heroBg);

  /* ---- 1) Editorial Eyebrow & Top-Right Compact Action Pills ---- */
  draw_lb_dots(padX, 114.0f);
  char eye[192];
  if (L.username[0])
    snprintf(eye, sizeof eye, "LETTERBOXD  \xc2\xb7  @%s%s%s", L.username, L.displayName[0] ? "  \xc2\xb7  " : "",
             L.displayName);
  else
    snprintf(eye, sizeof eye, "LETTERBOXD  \xc2\xb7  %s", T("Curated cinema lists"));
  text_draw(eye, padX + 48.0f, 111.0f, 15, 600, WHITE_A(165), 1.6f, 880.0f, ALIGN_LEFT);

  /* Top-Right Hero Action Pills: [@user] and [+ Add List] */
  int pillFoc = !topNav.active && L.zone == 0 && !L.modal;
  float pillY = 104.0f, pillH = 44.0f;
  const char *addLbl = T("+ Add list");
  float addW = text_width(addLbl, 17, 600, 0) + 40.0f;
  float addX = SB_W - padX - addW;
  int fAdd = pillFoc && L.barIdx == 1;
  if (fAdd) {
    gfx_shadow(addX, pillY + 5.0f, addW, pillH, pillH * 0.5f, 18.0f, WHITE_A(38));
    gfx_rrect(addX, pillY, addW, pillH, pillH * 0.5f, WHITE_A(248));
  } else {
    lglass_shell(addX, pillY, addW, pillH, pillH * 0.5f, RGBA(14, 15, 22, 168), 0.92f);
  }
  text_draw(addLbl, addX + addW * 0.5f, pillY + (pillH - text_line_height(17)) * 0.5f, 17, 600,
            fAdd ? RGB(10, 11, 16) : WHITE_A(232), 0, addW - 18.0f, ALIGN_CENTER);
  hit_add(addX, pillY, addW, pillH, h_bar_foc, h_bar_act, 1, 0);

  char uLbl[80];
  if (L.username[0])
    snprintf(uLbl, sizeof uLbl, "@%s", L.username);
  else
    snprintf(uLbl, sizeof uLbl, "%s", T("Connect @Letterboxd"));
  float uW = fminf(300.0f, fmaxf(170.0f, text_width(uLbl, 17, 600, 0) + 44.0f));
  float uX = addX - 12.0f - uW;
  int fUsr = pillFoc && L.barIdx == 0;
  if (fUsr) {
    gfx_shadow(uX, pillY + 5.0f, uW, pillH, pillH * 0.5f, 18.0f, WHITE_A(38));
    gfx_rrect(uX, pillY, uW, pillH, pillH * 0.5f, WHITE_A(248));
  } else {
    lglass_shell(uX, pillY, uW, pillH, pillH * 0.5f, RGBA(14, 15, 22, 168), 0.92f);
  }
  text_draw(uLbl, uX + uW * 0.5f, pillY + (pillH - text_line_height(17)) * 0.5f, 17, 600,
            fUsr ? RGB(10, 11, 16) : (L.username[0] ? RGB(0, 224, 84) : WHITE_A(232)), 0, uW - 20.0f, ALIGN_CENTER);
  hit_add(uX, pillY, uW, pillH, h_bar_foc, h_bar_act, 0, 0);

  /* ---- 2) Dynamic Hero Headline & Metadata ---- */
  if (heroFilm) {
    draw_hero_film_info(heroFilm, filmCtx, 0);
  } else if (heroList) {
    text_draw(heroList->title, padX, 184.0f, 48, 700, WHITE_A(255), -1.1f, 1180.0f, ALIGN_LEFT);
    text_draw(heroList->subtitle, padX, 254.0f, 22, 400, WHITE_A(196), 0, 1020.0f, ALIGN_LEFT);
    char meta[140];
    if (heroList->isAddBtn)
      snprintf(meta, sizeof meta, "%s", T("Press OK to add a public list from any Letterboxd user"));
    else
      snprintf(meta, sizeof meta, "@%s  \xc2\xb7  %s", heroList->user, T("Press OK to explore"));
    text_draw(meta, padX, 304.0f, 18, 500, WHITE_A(148), 0, 900.0f, ALIGN_LEFT);
  } else {
    text_draw("Letterboxd", padX, 184.0f, 50, 700, WHITE_A(255), -1.2f, 900.0f, ALIGN_LEFT);
    text_draw(T("Your Watchlist, Diary, Personal Lists & Official Letterboxd Rankings"), padX, 256.0f, 22, 400,
              WHITE_A(182), 0, 1020.0f, ALIGN_LEFT);
  }

  /* Subtle hairline separator */
  gfx_rrect_h(padX, 412.0f, (SB_W - padX * 2.0f) * 0.5f, 1.0f, 0, WHITE_A(0), WHITE_A(34));
  gfx_rrect_h(SB_W * 0.5f, 412.0f, (SB_W - padX * 2.0f) * 0.5f, 1.0f, 0, WHITE_A(34), WHITE_A(0));

  /* ---- 3) Vertical Stack of Horizontal Apple tvOS Carousels ---- */
  float shelfTop = 424.0f;
  gfx_clip_push(0, shelfTop, SB_W, SB_H - shelfTop);
  float curY = shelfTop + 18.0f - L.shelfY.v;

  for (int r = 0; r < L.nRows; r++) {
    int kind = L.rowKinds[r];
    float rh = row_height(kind);
    if (curY + rh < shelfTop - 40.0f || curY > SB_H + 60.0f) {
      curY += rh;
      continue;
    }
    const char *rowTitle = kind == LB_ROW_WATCHLIST ? T("My Watchlist")
                         : kind == LB_ROW_DIARY     ? T("My Diary & Ratings")
                         : kind == LB_ROW_MYLISTS   ? T("My Lists & Saved Lists")
                         : kind == LB_ROW_RANKINGS  ? T("Official Letterboxd Rankings")
                                                    : T("Studios & Genres");
    int rowActive = !topNav.active && L.zone == 1 && L.curRow == r && !L.modal;
    text_draw(rowTitle, padX, curY, 24, 700, WHITE_A(rowActive ? 250 : 185), -0.4f, 900.0f, ALIGN_LEFT);

    int cnt = row_count(kind);
    int isFilm = (kind == LB_ROW_WATCHLIST || kind == LB_ROW_DIARY);
    float cw = isFilm ? 216.0f : 432.0f;
    float ch = isFilm ? 324.0f : 248.0f;
    float gap = isFilm ? 26.0f : 28.0f;
    float cardY = curY + 42.0f;
    float scrollX = L.rowX[r].v;

    for (int pass = 0; pass < 2; pass++) {
      for (int i = 0; i < cnt; i++) {
        int foc = rowActive && L.rowIdx[r] == i;
        if ((pass == 0 && foc) || (pass == 1 && !foc))
          continue;
        float cx = padX + i * (cw + gap) - scrollX;
        if (cx + cw < -40.0f || cx > SB_W + 60.0f)
          continue;

        if (isFilm) {
          if (kind == LB_ROW_WATCHLIST && i == L.nWl) {
            /* Final "View All ->" card */
            unsigned long long lk = lift_key(L.wl, 999);
            float lifted = lift_begin_z(lk, foc, 0.0f, cx, cardY, cw, ch, 16.0f, 0.06f);
            lglass_shell(cx, cardY, cw, ch, 16.0f, foc ? RGBA(28, 32, 46, 232) : RGBA(16, 18, 26, 182),
                         foc ? 1.0f : 0.85f);
            text_draw("\xe2\x86\x92", cx + cw * 0.5f, cardY + ch * 0.36f, 40, 600,
                      foc ? WHITE_A(255) : RGB(0, 224, 84), 0, cw - 20.0f, ALIGN_CENTER);
            text_draw(T("View all"), cx + cw * 0.5f, cardY + ch * 0.56f, 20, 700, WHITE_A(245), -0.2f, cw - 24.0f,
                      ALIGN_CENTER);
            if (lifted > 0.04f)
              gfx_ring(cx, cardY, cw, ch, 16.0f, 2.0f, WHITE_A((int)(230.0f * lifted)));
            else
              gfx_ring(cx, cardY, cw, ch, 16.0f, 1.0f, WHITE_A(24));
            float hp = foc ? app_hold_progress() : 0.0f;
            if (hp > 0.0f)
              hold_trace_draw(cx, cardY, cw, ch, 16.0f, ease_apply(EASE_IN_OUT, hp));
            lift_end(lk, cx, cardY, cw, ch, 16.0f);
            hit_add(cx, cardY, cw, ch, h_shelf_foc, h_shelf_act, r, i);
          } else {
            const LbFilm *f = film_at(kind, i);
            if (!f)
              continue;
            const Item *it = &f->it;
            unsigned long long lk = lift_key(f, r * 512 + i);
            float lifted = lift_begin_z(lk, foc, 0.0f, cx, cardY, cw, ch, 16.0f, 0.065f);
            char pbuf[512];
            const char *purl = sb_poster_of(it, pbuf, sizeof pbuf);
            GLuint tex = purl && *purl ? img_get_shaped(purl, (int)cw, (int)ch, 16.0f, 1) : 0;
            if (tex)
              gfx_image(tex, cx, cardY, cw, ch, 0, WHITE_A(255), 0, 0, 1, 1);
            else {
              ph_surface(cx, cardY, cw, ch, 16.0f);
              text_draw_wrapped(it->name, cx + cw * 0.5f, cardY + ch * 0.38f, cw - 30.0f, 4, 18, 600, WHITE_A(195), 0,
                                ALIGN_CENTER, 24.0f);
            }
            if (f->memberRating > 0.01f) {
              gfx_rrect_v(cx, cardY + ch - 52.0f, cw, 52.0f, 16.0f, RGBA(6, 7, 11, 0), RGBA(6, 7, 11, 190));
              char rs[16], badge[24];
              format_stars(f->memberRating, rs, sizeof rs);
              snprintf(badge, sizeof badge, "\xe2\x98\x85 %s", rs);
              text_draw(badge, cx + cw - 12.0f, cardY + ch - 28.0f, 16, 700, RGB(0, 224, 84), 0, 80.0f, ALIGN_RIGHT);
            }
            card_poster_badges(it, cx, cardY, cw, 0, 1.0f);
            if (lifted > 0.04f) {
              lglass_rim(cx, cardY, cw, ch, 16.0f, 0.06f * lifted, 0.42f * lifted, 1);
              gfx_ring(cx, cardY, cw, ch, 16.0f, 2.2f, WHITE_A((int)(230.0f * lifted)));
            } else {
              gfx_ring(cx, cardY, cw, ch, 16.0f, 1.0f, WHITE_A(20));
            }
            float hp = foc ? app_hold_progress() : 0.0f;
            if (hp > 0.0f)
              hold_trace_draw(cx, cardY, cw, ch, 16.0f, ease_apply(EASE_IN_OUT, hp));
            lift_end(lk, cx, cardY, cw, ch, 16.0f);
            hit_add(cx, cardY, cw, ch, h_shelf_foc, h_shelf_act, r, i);
          }
        } else {
          const LbListCard *lc = list_at(kind, i);
          if (lc)
            draw_poster_strip_card(lc, cx, cardY, cw, ch, foc, r, i);
        }
      }
    }
    curY += rh;
  }
  gfx_clip_pop();

  if (L.modal)
    draw_modal();
}

/* ---- Screen Lifecycle ---- */
static void enter(const void *params) {
  (void)params;
  L.modal = LB_MODAL_NONE;
  fetch_featured();

  int pid = sp_current();
  char stored[64];
  sanitize_token(store_get("letterboxdUser", ""), stored, sizeof stored);
  const char *savedRaw = store_get("letterboxdLists", "");
  int savedChanged = strcmp(savedRaw ? savedRaw : "", L.seenSavedJson) != 0;

  if (!L.inited || pid != L.seenProfId || strcmp(stored, L.username) != 0) {
    L.inited = 1;
    L.seenProfId = pid;
    load_saved_lists_from_store();
    reload_for_username(stored);
    L.zone = 1;
  } else if (savedChanged) {
    load_saved_lists_from_store();
    rebuild_rows(1);
  }
  ensure_shelf_visible(1);
}

static void leave(void) {
  if (L.modal) {
    L.modal = LB_MODAL_NONE;
    osk_close(&L.osk);
    if (osk_system())
      nkb_close();
  }
}

static void text_in(const char *u) {
  if (!L.modal || !u)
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
  if (L.modal) {
    if (k == K_BACK && (!L.draft[0] || osk_system() || !L.osk.open)) {
      L.modal = LB_MODAL_NONE;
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
          commit_modal();
      }
      return 1;
    }
#if SB_WINDOWED
    if (k == K_OK && plat_text_input() && !app_ptr_pressing()) {
      commit_modal();
      return 1;
    }
#endif
    if (osk_key(&L.osk, k, L.draft, sizeof L.draft - 1) == 2)
      commit_modal();
    return 1;
  }

  /* ---- Mode 1: Inside Opened List / Full Watchlist ---- */
  if (L.viewMode == 1) {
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
      int maxBar = L.openIsSaved ? 2 : 1;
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
      if (k == K_BACK) {
        L.viewMode = 0;
        L.zone = 1;
        sound_play(SND_TOGGLE);
        return 1;
      }
      return 0;
    }
    int n = L.openIsWl ? L.nWl : L.nListItems;
    if (k == K_BACK) {
      L.viewMode = 0;
      L.zone = 1;
      sound_play(SND_TOGGLE);
      return 1;
    }
    if (n <= 0) {
      if (k == K_UP) {
        L.zone = 0;
        L.barIdx = 0;
        sound_focus();
        return 1;
      }
      return 0;
    }
    int r = L.itemIdx / LB_GRID_COLS, c = L.itemIdx % LB_GRID_COLS;
    if (k == K_UP) {
      if (r == 0) {
        L.zone = 0;
        L.barIdx = 0;
      } else {
        L.itemIdx -= LB_GRID_COLS;
        ensure_det_visible(0);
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
        ensure_det_visible(0);
        maybe_load_more();
        sound_focus();
      }
      return 1;
    }
    if (k == K_LEFT && c > 0) {
      L.itemIdx--;
      sound_focus();
      return 1;
    }
    if (k == K_RIGHT && c < LB_GRID_COLS - 1 && L.itemIdx + 1 < n) {
      L.itemIdx++;
      maybe_load_more();
      sound_focus();
      return 1;
    }
    if (k == K_OK) {
      LbFilm *arr = L.openIsWl ? L.wl : L.listItems;
      open_film(&arr[L.itemIdx]);
      return 1;
    }
    return 0;
  }

  /* ---- Mode 0: Top-Right Action Pills (Zone 0) ---- */
  if (L.zone == 0) {
    if (k == K_UP) {
      topNav.idx = NAV_LETTERBOXD;
      topnav_focus();
      sound_focus();
      return 1;
    }
    if (k == K_DOWN && L.nRows > 0) {
      L.zone = 1;
      sound_focus();
      return 1;
    }
    if (k == K_LEFT && L.barIdx > 0) {
      L.barIdx--;
      sound_focus();
      return 1;
    }
    if (k == K_RIGHT && L.barIdx < 1) {
      L.barIdx++;
      sound_focus();
      return 1;
    }
    if (k == K_OK) {
      h_bar_act(L.barIdx, 0);
      return 1;
    }
    return 0;
  }

  /* ---- Mode 0: Horizontal Carousel Shelves (Zone 1) ---- */
  if (L.nRows <= 0) {
    if (k == K_UP) {
      L.zone = 0;
      L.barIdx = 0;
      sound_focus();
      return 1;
    }
    return 0;
  }
  int cnt = row_count(L.rowKinds[L.curRow]);
  if (k == K_UP) {
    if (L.curRow == 0) {
      L.zone = 0;
      L.barIdx = 0;
    } else {
      L.curRow--;
      ensure_shelf_visible(0);
      ensure_row_x(L.curRow, 0);
    }
    sound_focus();
    return 1;
  }
  if (k == K_DOWN) {
    if (L.curRow + 1 < L.nRows) {
      L.curRow++;
      ensure_shelf_visible(0);
      ensure_row_x(L.curRow, 0);
      sound_focus();
    }
    return 1;
  }
  if (k == K_LEFT) {
    if (L.rowIdx[L.curRow] > 0) {
      L.rowIdx[L.curRow]--;
      ensure_row_x(L.curRow, 0);
      sound_focus();
    }
    return 1;
  }
  if (k == K_RIGHT) {
    if (L.rowIdx[L.curRow] + 1 < cnt) {
      L.rowIdx[L.curRow]++;
      ensure_row_x(L.curRow, 0);
      sound_focus();
    }
    return 1;
  }
  if (k == K_OK) {
    activate_carousel_item(L.curRow, L.rowIdx[L.curRow]);
    return 1;
  }
  return 0;
}

static void tick(float dt) {
  if (dt > 0.05f)
    dt = 0.05f;
  osk_tick(&L.osk, dt);
  orbs_step(&L.orbs, dt, 0, 1.15f, 2.8f);
  tween_tick(&L.shelfY, dt);
  tween_tick(&L.detY, dt);
  for (int i = 0; i < LB_MAX_ROWS; i++)
    tween_tick(&L.rowX[i], dt);
}

static const Item *focused(void) {
  if (L.modal || topNav.active || L.zone != 1)
    return NULL;
  if (L.viewMode == 1) {
    LbFilm *arr = L.openIsWl ? L.wl : L.listItems;
    int n = L.openIsWl ? L.nWl : L.nListItems;
    if (L.itemIdx >= 0 && L.itemIdx < n)
      return &arr[L.itemIdx].it;
    return NULL;
  }
  if (L.curRow >= 0 && L.curRow < L.nRows) {
    const LbFilm *f = film_at(L.rowKinds[L.curRow], L.rowIdx[L.curRow]);
    if (f)
      return &f->it;
  }
  return NULL;
}

void letterboxd_tab_from_bar(void) {
  if (L.viewMode == 1) {
    L.zone = 0;
    L.barIdx = 0;
  } else {
    L.zone = L.nRows > 0 ? 1 : 0;
    L.barIdx = 0;
  }
}

Screen letterboxdTabScreen = { enter, leave, key, tick, draw, focused, NULL, text_in, NULL, NULL, NULL, NULL };
