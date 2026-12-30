/* CUSTOM_FORK: Dedicated History & Continue Watching Control Center (Apple tvOS Liquid Glass)
   - Horizontal Trakt Continue Watching Carousel (movies & series) directly ABOVE the full History grid:
     * Click/Hold/Edit any CW item -> Reset to 00:00 (remove from Continue Watching on Trakt), Reset as Never Watched, or Open Details
   - Full paginated Trakt watch history (movies & episodes with exact watched date/time & SxxExx badges)
   - Edit History mode (or Hold OK / Action Sheet):
     * Remove single watch entry from Trakt history (POST /sync/history/remove by history_id)
     * Reset title as Never Watched (removes ALL Trakt watches + Trakt playback + Continue Watching + local lib)
   - Strict "Sync with Trakt history" button that clears any local watched ghost not on Trakt */
#include "screens/history_tab.h"
#include "core/app.h"
#include "core/cloudsync.h" /* CUSTOM_FORK: sync histGroupEps/histDedup edits */
#include "core/hit.h"
#include "core/i18n.h"
#include "core/json.h"
#include "core/keys.h"
#include "core/stremio.h"
#include "core/store.h"
#include "core/traktrows.h"
#include "ui/gfx.h"
#include "ui/glass.h"
#include "ui/icon.h"
#include "ui/img.h"
#include "ui/orbs.h"
#include "ui/sound.h"
#include "ui/text.h"
#include "ui/widgets.h"
#include <SDL2/SDL.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define HIST_COLS 6
#define HIST_MAX_ITEMS 2400
#define HIST_PAGE_SIZE 40
#define HIST_COOLDOWN_MS 350U
#define HIST_PICK_MAX 128
#define HIST_PICK_VIS 6
#define CW_CARD_W 320.0f
#define CW_CARD_H 180.0f
#define CW_CARD_GAP 24.0f
#define CW_SECTION_H 248.0f

enum {
  HF_ALL = 0,
  HF_MOVIES = 1,
  HF_SHOWS = 2
};

typedef struct {
  unsigned long long histId;
  char imdb[24];
  char type[16];
  char title[160];
  char epTitle[160];
  char watchedAt[32];
  char dateNice[40];
  char poster[256];
  char backdrop[256];
  char logo[256];
  int year;
  int season;
  int episode;
  int groupCount; /* 1 = single watch; >1 = consecutive streak OR deduplicated title occurrences */
  int isDedup;    /* 1 = card built under Remove duplicates mode (non-contiguous raw entries sharing imdb+type) */
  int rawStart;   /* index into H.raw[] where this card (or grouped streak) begins */
  int firstSeason;  /* oldest/earliest episode in grouped streak (for range display S01E01 – S01E05) */
  int firstEpisode;
} HistCard;

static struct {
  int filter;    /* 0=All, 1=Movies, 2=Shows */
  int editMode;  /* 1 = Edit History active */
  int groupEps;  /* 1 = collapse strictly consecutive same-series episodes into 1 card (mutually exclusive w/ dedup) */
  int dedup;     /* 1 = remove duplicates: keep only the latest watch per series/movie (mutually exclusive w/ groupEps) */
  int zone;      /* 0 = control bar, 1 = Continue Watching carousel, 2 = full History grid */
  int barIdx;    /* 0=All, 1=Movies, 2=Shows, 3=Group episodes, 4=Remove duplicates, 5=Sync Trakt, 6=Edit, 7=Refresh */

  /* Continue Watching carousel (Trakt Master / local fallback) */
  ItemList cw;
  int cwIdx;
  Tween cwX;

  /* Raw fetched Trakt history + displayed (optionally grouped) grid */
  HistCard *raw;
  int rawN;
  int rawCap;
  HistCard *items;
  int n;
  int cap;
  int idx;
  int page;
  int hasMore;
  int loading;
  int usingTrakt;
  Uint32 lastPageMs;
  unsigned reqGen;
  unsigned seenTraktVer;

  /* Action sheet (works for CW, single History card, AND grouped episode streaks!) */
  int sheetOpen;
  int sheetFromCw; /* 1 = editing a Continue Watching card, 0 = editing a History card */
  int sheetView;   /* 0 = action sheet, 1 = multi-select grouped episodes picker */
  int sheetIdx;    /* 0..N-1 in sheetView 0 */
  int sheetItem;
  int sheetGrouped; /* 1 when editing a grouped card (groupCount > 1) */

  /* Multi-select grouped episodes picker state (sheetView == 1) */
  HistCard pickItems[HIST_PICK_MAX];
  unsigned char pickSel[HIST_PICK_MAX];
  int pickN;
  int pickZone;   /* 0 = episode rows, 1 = footer buttons [0=SelectAll, 1=RemoveSelected, 2=Back] */
  int pickRow;
  int pickScroll;
  int pickBtn;

  Tween gridY;
  Orbs orbs;
  Pill filtPill;
  char bgCur[256];
  char bgPrev[256];
  double bgSwitch;
} H = { .sheetItem = -1 };

static void fmt_date_nice(const char *iso, char *out, size_t cap) {
  out[0] = 0;
  if (!iso || strlen(iso) < 10)
    return;
  int y = 0, m = 0, d = 0, hh = 0, mm = 0;
  if (sscanf(iso, "%d-%d-%dT%d:%d", &y, &m, &d, &hh, &mm) >= 3)
    snprintf(out, cap, "%02d/%02d/%04d  %02d:%02d", d, m, y, hh, mm);
  else if (sscanf(iso, "%d-%d-%d", &y, &m, &d) == 3)
    snprintf(out, cap, "%02d/%02d/%04d", d, m, y);
}

static void reload_cw(void) {
  int kind = H.filter == HF_MOVIES ? LIB_CW_MOVIES : H.filter == HF_SHOWS ? LIB_CW_SERIES : LIB_CW_ALL;
  free(H.cw.items);
  memset(&H.cw, 0, sizeof H.cw);
  if (traktrows_available()) {
    if (!traktrows_cw_items(&H.cw, kind))
      lib_cw_items_k(&H.cw, kind);
  } else {
    lib_cw_items_k(&H.cw, kind);
  }
  if (H.cwIdx >= H.cw.n)
    H.cwIdx = H.cw.n > 0 ? H.cw.n - 1 : 0;
}

static void ensure_cw_visible(int snap) {
  if (H.cw.n <= 0) {
    tween_set(&H.cwX, 0);
    return;
  }
  float step = CW_CARD_W + CW_CARD_GAP;
  float padX = 96.0f;
  float viewW = SB_W - padX * 2.0f;
  float totalW = H.cw.n * CW_CARD_W + (H.cw.n - 1) * CW_CARD_GAP;
  float maxX = totalW > viewW ? totalW - viewW : 0.0f;
  float cx = H.cwIdx * step + CW_CARD_W * 0.5f;
  float want = cx - viewW * 0.5f;
  if (want < 0.0f)
    want = 0.0f;
  if (want > maxX)
    want = maxX;
  if (snap)
    tween_set(&H.cwX, want);
  else
    tween_to(&H.cwX, want, 0.28f, GLIDE_EASE);
}

static HistCard *push_raw_card(void) {
  if (H.rawN >= HIST_MAX_ITEMS)
    return NULL;
  if (H.rawN >= H.rawCap) {
    int nc = H.rawCap ? H.rawCap * 2 : 64;
    if (nc > HIST_MAX_ITEMS)
      nc = HIST_MAX_ITEMS;
    HistCard *p = realloc(H.raw, (size_t)nc * sizeof(HistCard));
    if (!p)
      return NULL;
    H.raw = p;
    H.rawCap = nc;
  }
  HistCard *c = &H.raw[H.rawN++];
  memset(c, 0, sizeof *c);
  c->groupCount = 1;
  return c;
}

static HistCard *push_display_card(void) {
  if (H.n >= HIST_MAX_ITEMS)
    return NULL;
  if (H.n >= H.cap) {
    int nc = H.cap ? H.cap * 2 : 64;
    if (nc > HIST_MAX_ITEMS)
      nc = HIST_MAX_ITEMS;
    HistCard *p = realloc(H.items, (size_t)nc * sizeof(HistCard));
    if (!p)
      return NULL;
    H.items = p;
    H.cap = nc;
  }
  HistCard *c = &H.items[H.n++];
  memset(c, 0, sizeof *c);
  return c;
}

/* Rebuild H.items from H.raw:
   - Raw mode (both OFF): 1:1 raw list (each episode / movie watch individually)
   - H.groupEps == 1: collapses strictly consecutive entries of the SAME series into 1 card (latest episode)
   - H.dedup == 1: keeps ONLY the latest/most recent exhibition of every series (all episodes collapsed) AND every movie! */
static void rebuild_display_list(void) {
  H.n = 0;
  if (H.dedup) {
    for (int i = 0; i < H.rawN; i++) {
      const HistCard *src = &H.raw[i];
      int existing = -1;
      if (src->imdb[0]) {
        for (int k = 0; k < H.n; k++) {
          if (!strcmp(H.items[k].imdb, src->imdb) && !strcmp(H.items[k].type, src->type)) {
            existing = k;
            break;
          }
        }
      }
      if (existing >= 0) {
        H.items[existing].groupCount++;
        if (src->season > 0 && src->episode > 0) {
          H.items[existing].firstSeason = src->season;
          H.items[existing].firstEpisode = src->episode;
        }
        continue;
      }
      HistCard *dst = push_display_card();
      if (!dst)
        break;
      *dst = *src;
      dst->rawStart = i;
      dst->groupCount = 1;
      dst->isDedup = 1;
      dst->firstSeason = dst->season;
      dst->firstEpisode = dst->episode;
    }
  } else {
    for (int i = 0; i < H.rawN; i++) {
      HistCard *dst = push_display_card();
      if (!dst)
        break;
      *dst = H.raw[i];
      dst->rawStart = i;
      dst->groupCount = 1;
      dst->isDedup = 0;
      dst->firstSeason = dst->season;
      dst->firstEpisode = dst->episode;
      if (H.groupEps && !strcmp(dst->type, "series") && dst->season > 0 && dst->episode > 0 && dst->imdb[0]) {
        while (i + 1 < H.rawN && !strcmp(H.raw[i + 1].type, "series") && H.raw[i + 1].season > 0 &&
               !strcmp(H.raw[i + 1].imdb, dst->imdb)) {
          i++;
          dst->groupCount++;
          dst->firstSeason = H.raw[i].season;
          dst->firstEpisode = H.raw[i].episode;
        }
      }
    }
  }
  if (H.idx >= H.n)
    H.idx = H.n > 0 ? H.n - 1 : 0;
  if (H.zone == 2 && H.n == 0)
    H.zone = H.cw.n > 0 ? 1 : 0;
}

static void fmt_group_range(const HistCard *c, char *out, size_t cap) {
  if (!c || c->season <= 0 || c->episode <= 0) {
    out[0] = 0;
    return;
  }
  if (c->groupCount > 1 && c->firstSeason > 0 && c->firstEpisode > 0 &&
      (c->firstSeason != c->season || c->firstEpisode != c->episode)) {
    snprintf(out, cap, "S%02dE%02d \xe2\x80\x93 S%02dE%02d", c->firstSeason, c->firstEpisode, c->season, c->episode);
  } else {
    snprintf(out, cap, "S%02dE%02d", c->season, c->episode);
  }
}

static void ensure_visible(int snap) {
  float cwOff = H.cw.n > 0 ? CW_SECTION_H : 0.0f;
  float want = 0.0f;
  if (H.zone == 2 && H.n > 0) {
    int row = H.idx / HIST_COLS;
    float rowH = 382.0f + 32.0f;
    want = cwOff + (row > 0 ? row * rowH - 12.0f : 0.0f);
    int totalRows = (H.n + HIST_COLS - 1) / HIST_COLS;
    float visH = SB_H - 460.0f;
    float maxY = cwOff + totalRows * rowH - visH + 56.0f;
    if (maxY < 0.0f)
      maxY = 0.0f;
    if (want > maxY)
      want = maxY;
  }
  if (want < 0.0f)
    want = 0.0f;
  if (snap)
    tween_set(&H.gridY, want);
  else
    tween_to(&H.gridY, want, 0.30f, GLIDE_EASE);
}

static void load_local_fallback(void) {
  H.rawN = 0;
  H.n = 0;
  H.hasMore = 0;
  H.loading = 0;
  H.usingTrakt = 0;
  cJSON *all = lib_all();
  if (!cJSON_IsObject(all))
    return;

  typedef struct {
    const cJSON *node;
    double ts;
  } LocRow;
  int nLoc = 0, capLoc = 64;
  LocRow *rows = malloc((size_t)capLoc * sizeof *rows);
  if (!rows)
    return;

  const cJSON *it;
  cJSON_ArrayForEach(it, all) {
    const char *id = js_str(it, "_id", it->string ? it->string : "");
    const char *type = js_str(it, "type", "");
    if (!id || !*id || !strcmp(type, "tv") || !strcmp(type, "channel"))
      continue;
    if (H.filter == HF_MOVIES && strcmp(type, "movie") != 0)
      continue;
    if (H.filter == HF_SHOWS && strcmp(type, "series") != 0)
      continue;
    const cJSON *st = js_obj(it, "state");
    if (!st)
      continue;
    int tw = (int)js_num(st, "timesWatched", 0);
    int fw = (int)js_num(st, "flaggedWatched", 0);
    const char *w = js_str(st, "watched", "");
    double off = js_num(st, "timeOffset", 0);
    if (tw <= 0 && fw <= 0 && !*w && off <= 0)
      continue;
    if (nLoc >= capLoc) {
      capLoc *= 2;
      LocRow *nr = realloc(rows, (size_t)capLoc * sizeof *nr);
      if (!nr)
        break;
      rows = nr;
    }
    const char *mt = js_str(st, "lastWatched", js_str(it, "_mtime", ""));
    double ts = 0;
    int y = 0, mo = 0, d = 0, hh = 0, mm = 0;
    if (sscanf(mt, "%d-%d-%dT%d:%d", &y, &mo, &d, &hh, &mm) >= 3)
      ts = (double)y * 1e8 + (double)mo * 1e6 + (double)d * 1e4 + (double)hh * 100.0 + mm;
    rows[nLoc++] = (LocRow){ it, ts };
  }
  for (int i = 0; i < nLoc; i++) {
    for (int j = i + 1; j < nLoc; j++) {
      if (rows[j].ts > rows[i].ts) {
        LocRow tmp = rows[i];
        rows[i] = rows[j];
        rows[j] = tmp;
      }
    }
  }
  for (int i = 0; i < nLoc && H.rawN < HIST_MAX_ITEMS; i++) {
    const cJSON *lit = rows[i].node;
    const char *id = js_str(lit, "_id", lit->string ? lit->string : "");
    const char *type = js_str(lit, "type", "movie");
    const cJSON *st = js_obj(lit, "state");
    HistCard *c = push_raw_card();
    if (!c)
      break;
    snprintf(c->imdb, sizeof c->imdb, "%s", id);
    snprintf(c->type, sizeof c->type, "%s", type);
    snprintf(c->title, sizeof c->title, "%s", js_str(lit, "name", id));
    const char *mt = st ? js_str(st, "lastWatched", js_str(lit, "_mtime", "")) : js_str(lit, "_mtime", "");
    snprintf(c->watchedAt, sizeof c->watchedAt, "%s", mt);
    fmt_date_nice(mt, c->dateNice, sizeof c->dateNice);
    const char *p = js_str(lit, "poster", "");
    if (*p)
      snprintf(c->poster, sizeof c->poster, "%s", p);
    else if (!strncmp(id, "tt", 2))
      snprintf(c->poster, sizeof c->poster, "https://images.metahub.space/poster/large/%s/img", id);
    if (!strncmp(id, "tt", 2)) {
      snprintf(c->backdrop, sizeof c->backdrop, "https://images.metahub.space/background/medium/%s/img", id);
      snprintf(c->logo, sizeof c->logo, "https://images.metahub.space/logo/medium/%s/img", id);
    }
  }
  free(rows);
  rebuild_display_list();
}

static void on_trakt_page(TraktHistItem *items, int n, int hasMore, void *ud) {
  unsigned gen = (unsigned)(uintptr_t)ud;
  H.loading = 0;
  if (gen != H.reqGen) {
    free(items);
    return;
  }
  if (!items && H.page == 1 && !traktrows_available()) {
    load_local_fallback();
    return;
  }
  H.usingTrakt = 1;
  H.hasMore = hasMore && (H.rawN + n < HIST_MAX_ITEMS);
  for (int i = 0; i < n; i++) {
    const TraktHistItem *src = &items[i];
    HistCard *c = push_raw_card();
    if (!c)
      break;
    c->histId = src->histId;
    snprintf(c->imdb, sizeof c->imdb, "%s", src->imdb);
    snprintf(c->type, sizeof c->type, "%s", src->type);
    snprintf(c->title, sizeof c->title, "%s", src->title);
    snprintf(c->epTitle, sizeof c->epTitle, "%s", src->epTitle);
    snprintf(c->watchedAt, sizeof c->watchedAt, "%s", src->watchedAt);
    fmt_date_nice(src->watchedAt, c->dateNice, sizeof c->dateNice);
    c->year = src->year;
    c->season = src->season;
    c->episode = src->episode;
    snprintf(c->poster, sizeof c->poster, "https://images.metahub.space/poster/large/%s/img", src->imdb);
    snprintf(c->backdrop, sizeof c->backdrop, "https://images.metahub.space/background/medium/%s/img", src->imdb);
    snprintf(c->logo, sizeof c->logo, "https://images.metahub.space/logo/medium/%s/img", src->imdb);
  }
  free(items);
  rebuild_display_list();
  ensure_visible(0);
}

static void load_page(int page) {
  if (page <= 1) {
    reload_cw();
    ensure_cw_visible(1);
    H.reqGen++;
    H.rawN = 0;
    H.n = 0;
    H.idx = 0;
    H.page = 1;
    H.hasMore = 0;
    tween_set(&H.gridY, 0);
  } else {
    H.page = page;
  }
  H.lastPageMs = SDL_GetTicks();
  if (!traktrows_available()) {
    load_local_fallback();
    return;
  }
  H.loading = 1;
  H.usingTrakt = 1;
  const char *f = H.filter == HF_MOVIES ? "movies" : H.filter == HF_SHOWS ? "shows" : "all";
  traktrows_fetch_history(f, H.page, HIST_PAGE_SIZE, on_trakt_page, (void *)(uintptr_t)H.reqGen);
}

/* CUSTOM_FORK: Zero-flicker, focus-preserving optimistic removal helpers.
   Never clears H.rawN or resets H.idx / H.gridY when deleting items from anywhere in history! */
static void remove_raw_ids_local(const unsigned long long *ids, int nIds) {
  if (!ids || nIds <= 0 || H.rawN <= 0)
    return;
  int w = 0;
  for (int i = 0; i < H.rawN; i++) {
    int drop = 0;
    for (int j = 0; j < nIds; j++) {
      if (ids[j] > 0 && H.raw[i].histId == ids[j]) {
        drop = 1;
        break;
      }
    }
    if (!drop) {
      if (w != i)
        H.raw[w] = H.raw[i];
      w++;
    }
  }
  H.rawN = w;
  rebuild_display_list();
  ensure_visible(0);
}

static void remove_raw_imdb_local(const char *imdb) {
  if (!imdb || !*imdb)
    return;
  int w = 0;
  for (int i = 0; i < H.rawN; i++) {
    if (strcmp(H.raw[i].imdb, imdb) != 0) {
      if (w != i)
        H.raw[w] = H.raw[i];
      w++;
    }
  }
  H.rawN = w;
  if (H.cw.n > 0) {
    int cwW = 0;
    for (int i = 0; i < H.cw.n; i++) {
      if (strcmp(H.cw.items[i].id, imdb) != 0) {
        if (cwW != i)
          H.cw.items[cwW] = H.cw.items[i];
        cwW++;
      }
    }
    H.cw.n = cwW;
    if (H.cwIdx >= H.cw.n)
      H.cwIdx = H.cw.n > 0 ? H.cw.n - 1 : 0;
    if (H.zone == 1 && H.cw.n == 0)
      H.zone = H.n > 0 ? 2 : 0;
    ensure_cw_visible(0);
  }
  rebuild_display_list();
  ensure_visible(0);
}

static void remove_cw_idx_local(int cwIdx) {
  if (cwIdx < 0 || cwIdx >= H.cw.n)
    return;
  if (cwIdx + 1 < H.cw.n)
    memmove(&H.cw.items[cwIdx], &H.cw.items[cwIdx + 1], (size_t)(H.cw.n - cwIdx - 1) * sizeof(Item));
  H.cw.n--;
  if (H.cwIdx >= H.cw.n)
    H.cwIdx = H.cw.n > 0 ? H.cw.n - 1 : 0;
  if (H.zone == 1 && H.cw.n == 0)
    H.zone = H.n > 0 ? 2 : 0;
  ensure_cw_visible(0);
  ensure_visible(0);
}

/* ud encodes: 1 = single watch, 2 = full title reset, 3 = CW reset, >= 100 = batch (ud - 100) episodes removed */
static void on_edit_done(int ok, void *ud) {
  int kind = (int)(intptr_t)ud;
  if (ok) {
    if (kind >= 100) {
      char cnt[16];
      snprintf(cnt, sizeof cnt, "%d", kind - 100);
      toast(T1("Removed {n} episodes from watch history!", "n", cnt), 2600, NULL);
    } else {
      toast(kind == 1 ? T("Removed from watch history!")
                      : kind == 3 ? T("Reset progress & removed from Continue Watching!")
                                  : T("Title reset as unwatched!"),
            2600, NULL);
    }
    traktrows_sync_now();
    app_cw_stale();
    app_refresh_boards();
    H.seenTraktVer = traktrows_watched_version();
    /* Keep current H.raw / H.items / H.idx / H.gridY intact — NO load_page(1) flicker or scroll jump! */
  } else {
    toast(T("Could not update Trakt history"), 2600, NULL);
    /* Restore authoritative state on server failure */
    load_page(1);
  }
}

static void open_detail_for_item(const Item *src) {
  if (!src || !src->id[0])
    return;
  DetailParams dp;
  memset(&dp, 0, sizeof dp);
  dp.it = *src;
  if (!dp.it.poster[0] && !strncmp(dp.it.id, "tt", 2))
    snprintf(dp.it.poster, sizeof dp.it.poster, "https://images.metahub.space/poster/large/%s/img", dp.it.id);
  if (!dp.it.background[0] && !strncmp(dp.it.id, "tt", 2))
    snprintf(dp.it.background, sizeof dp.it.background, "https://images.metahub.space/background/medium/%s/img", dp.it.id);
  if (!dp.it.logo[0] && !strncmp(dp.it.id, "tt", 2))
    snprintf(dp.it.logo, sizeof dp.it.logo, "https://images.metahub.space/logo/medium/%s/img", dp.it.id);
  app_go(SCR_DETAIL, &dp, 1);
}

static void open_detail_for_hist(int idx) {
  if (idx < 0 || idx >= H.n)
    return;
  const HistCard *c = &H.items[idx];
  Item it;
  memset(&it, 0, sizeof it);
  snprintf(it.id, sizeof it.id, "%s", c->imdb);
  snprintf(it.type, sizeof it.type, "%s", c->type);
  snprintf(it.name, sizeof it.name, "%s", c->title);
  snprintf(it.poster, sizeof it.poster, "%s", c->poster);
  snprintf(it.background, sizeof it.background, "%s", c->backdrop);
  snprintf(it.logo, sizeof it.logo, "%s", c->logo);
  open_detail_for_item(&it);
}

static void hist_json_zero(cJSON *st, const char *k) {
  cJSON_DeleteItemFromObjectCaseSensitive(st, k);
  cJSON_AddNumberToObject(st, k, 0);
}

static void clear_local_progress_only(const char *id) {
  cJSON *lit = lib_get(id);
  if (lit) {
    cJSON *st = cJSON_GetObjectItem(lit, "state");
    if (cJSON_IsObject(st)) {
      hist_json_zero(st, "timeOffset");
      cJSON_DeleteItemFromObjectCaseSensitive(st, "video_id");
    }
    lib_save(lit);
  }
  lib_cw_remove(id);
}

static void clear_local_watched_full(const char *id) {
  cJSON *lit = lib_get(id);
  if (lit) {
    lib_set_movie_watched(lit, 0);
    cJSON *st = cJSON_GetObjectItem(lit, "state");
    if (cJSON_IsObject(st)) {
      cJSON_DeleteItemFromObjectCaseSensitive(st, "watched");
      cJSON_DeleteItemFromObjectCaseSensitive(st, "video_id");
      hist_json_zero(st, "timeOffset");
      hist_json_zero(st, "timesWatched");
      hist_json_zero(st, "flaggedWatched");
    }
    lib_save(lit);
  }
  lib_cw_remove(id);
}

static int sheet_opt_count(void) {
  return (!H.sheetFromCw && H.sheetGrouped) ? 5 : 4;
}

static int picker_selected_count(void) {
  int cnt = 0;
  for (int i = 0; i < H.pickN; i++)
    if (H.pickSel[i])
      cnt++;
  return cnt;
}

static void picker_ensure_visible(void) {
  if (H.pickRow < H.pickScroll)
    H.pickScroll = H.pickRow;
  else if (H.pickRow >= H.pickScroll + HIST_PICK_VIS)
    H.pickScroll = H.pickRow - HIST_PICK_VIS + 1;
  int maxScr = H.pickN > HIST_PICK_VIS ? H.pickN - HIST_PICK_VIS : 0;
  if (H.pickScroll < 0)
    H.pickScroll = 0;
  if (H.pickScroll > maxScr)
    H.pickScroll = maxScr;
}

static void execute_picker_remove(void) {
  unsigned long long ids[HIST_PICK_MAX];
  int nIds = 0;
  for (int i = 0; i < H.pickN; i++) {
    if (H.pickSel[i] && H.pickItems[i].histId > 0)
      ids[nIds++] = H.pickItems[i].histId;
  }
  if (nIds <= 0) {
    toast(T("Select at least one episode"), 2000, NULL);
    sound_focus();
    return;
  }
  H.sheetOpen = 0;
  H.sheetView = 0;
  sound_play(SND_TOGGLE);
  if (H.usingTrakt) {
    int code = nIds == 1 ? 1 : (100 + nIds);
    traktrows_remove_history_ids(ids, nIds, on_edit_done, (void *)(intptr_t)code);
    remove_raw_ids_local(ids, nIds);
  }
}

static void execute_sheet_action(void) {
  int i = H.sheetItem;
  int fromCw = H.sheetFromCw;

  if (fromCw) {
    H.sheetOpen = 0;
    if (i < 0 || i >= H.cw.n)
      return;
    Item it = H.cw.items[i];
    if (H.sheetIdx == 0) {
      /* Remove from Continue Watching / Reset current episode or movie progress to 00:00 */
      if (traktrows_available())
        traktrows_cw_remove(&it);
      clear_local_progress_only(it.id);
      remove_cw_idx_local(i);
      sound_play(SND_TOGGLE);
      on_edit_done(1, (void *)(intptr_t)3);
    } else if (H.sheetIdx == 1) {
      /* Full reset: Never watched (clears ALL Trakt history + playback + local state) */
      sound_play(SND_TOGGLE);
      if (traktrows_available() && !strncmp(it.id, "tt", 2)) {
        remove_raw_imdb_local(it.id);
        traktrows_reset_title_history(it.type, it.id, NULL, on_edit_done, (void *)(intptr_t)2);
      } else {
        clear_local_watched_full(it.id);
        remove_raw_imdb_local(it.id);
        on_edit_done(1, (void *)(intptr_t)2);
      }
    } else if (H.sheetIdx == 2) {
      open_detail_for_item(&it);
    }
    return;
  }

  if (i < 0 || i >= H.n) {
    H.sheetOpen = 0;
    return;
  }
  HistCard c = H.items[i];

  /* Grouped card (5 options): 0=Remove all in group, 1=Choose episodes..., 2=Never watched, 3=Details, 4=Cancel */
  if (H.sheetGrouped) {
    if (H.sheetIdx == 0) {
      H.sheetOpen = 0;
      sound_play(SND_TOGGLE);
      unsigned long long ids[HIST_PICK_MAX];
      int nIds = 0;
      for (int p = 0; p < H.pickN; p++)
        if (H.pickItems[p].histId > 0)
          ids[nIds++] = H.pickItems[p].histId;
      if (H.usingTrakt && nIds > 0) {
        traktrows_remove_history_ids(ids, nIds, on_edit_done, (void *)(intptr_t)(100 + nIds));
        remove_raw_ids_local(ids, nIds);
      } else {
        clear_local_watched_full(c.imdb);
        remove_raw_imdb_local(c.imdb);
        toast(T("Removed from watch history!"), 2400, NULL);
      }
      return;
    }
    if (H.sheetIdx == 1) {
      /* Transition smoothly into multi-select grouped episode picker */
      H.sheetView = 1;
      H.pickZone = 0;
      H.pickRow = 0;
      H.pickScroll = 0;
      H.pickBtn = 1;
      memset(H.pickSel, 0, sizeof H.pickSel);
      sound_play(SND_TOGGLE);
      return;
    }
    H.sheetOpen = 0;
    if (H.sheetIdx == 2) {
      sound_play(SND_TOGGLE);
      if (H.usingTrakt) {
        remove_raw_imdb_local(c.imdb);
        traktrows_reset_title_history(c.type, c.imdb, NULL, on_edit_done, (void *)(intptr_t)2);
      } else {
        clear_local_watched_full(c.imdb);
        app_cw_stale();
        remove_raw_imdb_local(c.imdb);
        toast(T("Title reset as unwatched!"), 2400, NULL);
      }
    } else if (H.sheetIdx == 3) {
      open_detail_for_hist(i);
    }
    return;
  }

  /* Single History card (4 options): 0=Remove this watch, 1=Never watched, 2=Details, 3=Cancel */
  H.sheetOpen = 0;
  if (H.sheetIdx == 0) {
    /* Remove this specific watch play from Trakt history — zero flicker, keeps focus & scroll! */
    if (H.usingTrakt && c.histId > 0) {
      unsigned long long hid = c.histId;
      traktrows_remove_history_entry(hid, on_edit_done, (void *)(intptr_t)1);
      remove_raw_ids_local(&hid, 1);
    } else {
      clear_local_watched_full(c.imdb);
      remove_raw_imdb_local(c.imdb);
      toast(T("Removed from watch history!"), 2400, NULL);
    }
    sound_play(SND_TOGGLE);
  } else if (H.sheetIdx == 1) {
    /* Full reset: Never Watched + clear playback & Continue Watching */
    if (H.usingTrakt) {
      remove_raw_imdb_local(c.imdb);
      traktrows_reset_title_history(c.type, c.imdb, NULL, on_edit_done, (void *)(intptr_t)2);
    } else {
      clear_local_watched_full(c.imdb);
      app_cw_stale();
      remove_raw_imdb_local(c.imdb);
      toast(T("Title reset as unwatched!"), 2400, NULL);
    }
    sound_play(SND_TOGGLE);
  } else if (H.sheetIdx == 2) {
    open_detail_for_hist(i);
  }
}

static void open_edit_sheet(int fromCw, int idx) {
  if (fromCw && (idx < 0 || idx >= H.cw.n))
    return;
  if (!fromCw && (idx < 0 || idx >= H.n))
    return;
  H.sheetOpen = 1;
  H.sheetFromCw = fromCw;
  H.sheetView = 0;
  H.sheetIdx = 0;
  H.sheetItem = idx;
  H.sheetGrouped = 0;
  H.pickN = 0;
  memset(H.pickSel, 0, sizeof H.pickSel);
  if (!fromCw && H.items[idx].groupCount > 1) {
    const HistCard *c = &H.items[idx];
    if (c->isDedup && c->imdb[0]) {
      /* Deduplicated card: collect ALL occurrences of this title across H.raw[] */
      for (int p = 0; p < H.rawN && H.pickN < HIST_PICK_MAX; p++) {
        if (!strcmp(H.raw[p].imdb, c->imdb) && !strcmp(H.raw[p].type, c->type))
          H.pickItems[H.pickN++] = H.raw[p];
      }
    } else {
      int start = c->rawStart;
      int end = start + c->groupCount;
      if (start >= 0 && start < H.rawN) {
        if (end > H.rawN)
          end = H.rawN;
        for (int p = start; p < end && H.pickN < HIST_PICK_MAX; p++)
          H.pickItems[H.pickN++] = H.raw[p];
      }
    }
    if (H.pickN > 1)
      H.sheetGrouped = 1;
  }
  sound_play(SND_HOLD);
}

static void enter(const void *params) {
  (void)params;
  H.sheetOpen = 0;
  H.sheetView = 0;
  H.dedup = !strcmp(store_get("histDedup", "false"), "true");
  H.groupEps = H.dedup ? 0 : !strcmp(store_get("histGroupEps", "false"), "true");
  unsigned tv = traktrows_watched_version();
  if (H.rawN == 0 || H.seenTraktVer != tv || H.usingTrakt != traktrows_available()) {
    H.editMode = 0;
    H.zone = 0;
    H.barIdx = H.filter;
    H.seenTraktVer = tv;
    load_page(1);
  } else {
    /* Returning from a title detail page: preserve exact zone, card focus, and scroll! */
    reload_cw();
    rebuild_display_list();
    ensure_cw_visible(1);
    ensure_visible(1);
  }
}

static void leave(void) {
  H.sheetOpen = 0;
  H.sheetView = 0;
}

static int key(int k) {
  if (H.sheetOpen) {
    if (H.sheetView == 1) {
      /* Multi-select grouped episodes picker */
      if (k == K_BACK) {
        H.sheetView = 0;
        sound_focus();
        return 1;
      }
      if (H.pickZone == 0) {
        if (k == K_UP && H.pickRow > 0) {
          H.pickRow--;
          picker_ensure_visible();
          sound_focus();
          return 1;
        }
        if (k == K_DOWN) {
          if (H.pickRow + 1 < H.pickN) {
            H.pickRow++;
            picker_ensure_visible();
            sound_focus();
          } else {
            H.pickZone = 1;
            H.pickBtn = picker_selected_count() > 0 ? 1 : 0;
            sound_focus();
          }
          return 1;
        }
        if (k == K_RIGHT) {
          H.pickZone = 1;
          H.pickBtn = picker_selected_count() > 0 ? 1 : 0;
          sound_focus();
          return 1;
        }
        if (k == K_OK && H.pickRow >= 0 && H.pickRow < H.pickN) {
          H.pickSel[H.pickRow] = !H.pickSel[H.pickRow];
          sound_play(SND_TOGGLE);
          return 1;
        }
        return 1;
      }
      /* Footer buttons: 0 = Select/Clear all, 1 = Remove selected (K), 2 = Back */
      if (k == K_UP && H.pickN > 0) {
        H.pickZone = 0;
        H.pickRow = H.pickN - 1;
        picker_ensure_visible();
        sound_focus();
        return 1;
      }
      if (k == K_LEFT && H.pickBtn > 0) {
        H.pickBtn--;
        sound_focus();
        return 1;
      }
      if (k == K_RIGHT && H.pickBtn < 2) {
        H.pickBtn++;
        sound_focus();
        return 1;
      }
      if (k == K_OK) {
        if (H.pickBtn == 0) {
          int allSel = (picker_selected_count() == H.pickN);
          for (int i = 0; i < H.pickN; i++)
            H.pickSel[i] = allSel ? 0 : 1;
          sound_play(SND_TOGGLE);
        } else if (H.pickBtn == 1) {
          execute_picker_remove();
        } else {
          H.sheetView = 0;
          sound_focus();
        }
        return 1;
      }
      return 1;
    }

    /* Action sheet (sheetView == 0) */
    int maxIdx = sheet_opt_count() - 1;
    if (k == K_BACK) {
      H.sheetOpen = 0;
      sound_focus();
      return 1;
    }
    if (k == K_UP && H.sheetIdx > 0) {
      H.sheetIdx--;
      sound_focus();
      return 1;
    }
    if (k == K_DOWN && H.sheetIdx < maxIdx) {
      H.sheetIdx++;
      sound_focus();
      return 1;
    }
    if (k == K_OK) {
      execute_sheet_action();
      return 1;
    }
    return 1;
  }

  /* Zone 0: Control bar [All | Movies | Shows] [Group episodes] [Sync Trakt] [Edit history] [Refresh] */
  if (H.zone == 0) {
    if (k == K_UP) {
      topnav_focus();
      sound_focus();
      return 1;
    }
    if (k == K_DOWN) {
      if (H.cw.n > 0) {
        H.zone = 1;
        ensure_cw_visible(0);
        ensure_visible(0);
        sound_focus();
        return 1;
      }
      if (H.n > 0) {
        H.zone = 2;
        ensure_visible(0);
        sound_focus();
        return 1;
      }
      return 1;
    }
    if (k == K_LEFT && H.barIdx > 0) {
      H.barIdx--;
      sound_focus();
      return 1;
    }
    if (k == K_RIGHT && H.barIdx < 7) {
      H.barIdx++;
      sound_focus();
      return 1;
    }
    if (k == K_OK) {
      if (H.barIdx < 3) {
        if (H.filter != H.barIdx) {
          H.filter = H.barIdx;
          load_page(1);
        } else if (H.cw.n > 0) {
          H.zone = 1;
        } else if (H.n > 0) {
          H.zone = 2;
        }
        sound_play(SND_TOGGLE);
      } else if (H.barIdx == 3) {
        H.groupEps = !H.groupEps;
        if (H.groupEps && H.dedup) {
          H.dedup = 0;
          store_set("histDedup", "false");
        }
        store_set("histGroupEps", H.groupEps ? "true" : "false");
        store_flush();
        cloudsync_mark_pref_dirty();
        rebuild_display_list();
        ensure_visible(0);
        sound_play(SND_TOGGLE);
        toast(H.groupEps ? T("Grouping consecutive episodes") : T("Showing every episode individually"), 2400, NULL);
      } else if (H.barIdx == 4) {
        H.dedup = !H.dedup;
        if (H.dedup && H.groupEps) {
          H.groupEps = 0;
          store_set("histGroupEps", "false");
        }
        store_set("histDedup", H.dedup ? "true" : "false");
        store_flush();
        cloudsync_mark_pref_dirty();
        rebuild_display_list();
        ensure_visible(0);
        sound_play(SND_TOGGLE);
        toast(H.dedup ? T("Showing only the latest watch per title") : T("Showing full watch history"), 2400, NULL);
      } else if (H.barIdx == 5) {
        sound_play(SND_TOGGLE);
        traktrows_sync_and_reconcile_now();
        load_page(1);
      } else if (H.barIdx == 6) {
        H.editMode = !H.editMode;
        sound_play(SND_TOGGLE);
        toast(H.editMode ? T("Edit mode on — press OK on any title to remove or reset")
                         : T("Edit mode off"),
              2600, NULL);
        if (H.editMode) {
          if (H.cw.n > 0)
            H.zone = 1;
          else if (H.n > 0)
            H.zone = 2;
        }
      } else if (H.barIdx == 7) {
        sound_play(SND_TOGGLE);
        load_page(1);
      }
      return 1;
    }
    return 0;
  }

  /* Zone 1: Continue Watching horizontal carousel (Trakt movies & series) */
  if (H.zone == 1) {
    if (H.cw.n <= 0) {
      H.zone = H.n > 0 ? 2 : 0;
      return 1;
    }
    if (k == K_LEFT && H.cwIdx > 0) {
      H.cwIdx--;
      ensure_cw_visible(0);
      sound_focus();
      return 1;
    }
    if (k == K_RIGHT && H.cwIdx + 1 < H.cw.n) {
      H.cwIdx++;
      ensure_cw_visible(0);
      sound_focus();
      return 1;
    }
    if (k == K_UP) {
      H.zone = 0;
      H.barIdx = H.filter;
      sound_focus();
      return 1;
    }
    if (k == K_DOWN && H.n > 0) {
      H.zone = 2;
      ensure_visible(0);
      sound_focus();
      return 1;
    }
    if (k == K_OK) {
      if (H.editMode)
        open_edit_sheet(1, H.cwIdx);
      else
        open_detail_for_item(&H.cw.items[H.cwIdx]);
      return 1;
    }
    if (k == K_BACK) {
      if (H.editMode) {
        H.editMode = 0;
        toast(T("Edit mode off"), 1800, NULL);
        return 1;
      }
      H.zone = 0;
      H.barIdx = H.filter;
      sound_focus();
      return 1;
    }
    return 0;
  }

  /* Zone 2: Full History 6-column poster grid */
  if (H.n <= 0) {
    H.zone = 0;
    return 1;
  }
  int col = H.idx % HIST_COLS;
  int row = H.idx / HIST_COLS;
  if (k == K_LEFT && col > 0) {
    H.idx--;
    sound_focus();
    return 1;
  }
  if (k == K_RIGHT && col + 1 < HIST_COLS && H.idx + 1 < H.n) {
    H.idx++;
    sound_focus();
    return 1;
  }
  if (k == K_UP) {
    if (row > 0) {
      H.idx -= HIST_COLS;
      ensure_visible(0);
    } else if (H.cw.n > 0) {
      H.zone = 1;
      ensure_visible(0);
    } else {
      H.zone = 0;
      H.barIdx = H.filter;
    }
    sound_focus();
    return 1;
  }
  if (k == K_DOWN) {
    if (H.idx + HIST_COLS < H.n) {
      H.idx += HIST_COLS;
      ensure_visible(0);
      sound_focus();
    } else if ((row + 1) * HIST_COLS < H.n) {
      H.idx = H.n - 1;
      ensure_visible(0);
      sound_focus();
    }
    return 1;
  }
  if (k == K_OK) {
    if (H.editMode)
      open_edit_sheet(0, H.idx);
    else
      open_detail_for_hist(H.idx);
    return 1;
  }
  if (k == K_BACK) {
    if (H.editMode) {
      H.editMode = 0;
      toast(T("Edit mode off"), 1800, NULL);
      return 1;
    }
    if (H.cw.n > 0) {
      H.zone = 1;
      ensure_visible(0);
    } else {
      H.zone = 0;
      H.barIdx = H.filter;
    }
    sound_focus();
    return 1;
  }
  return 0;
}

void history_tab_remove_focused(void) {
  if (H.sheetOpen)
    return;
  if (H.zone == 1 && H.cwIdx >= 0 && H.cwIdx < H.cw.n)
    open_edit_sheet(1, H.cwIdx);
  else if (H.zone == 2 && H.idx >= 0 && H.idx < H.n)
    open_edit_sheet(0, H.idx);
}

static const Item *focused(void) {
  static Item it;
  if (topNav.active || H.editMode || H.sheetOpen)
    return NULL;
  if (H.zone == 1 && H.cwIdx >= 0 && H.cwIdx < H.cw.n) {
    it = H.cw.items[H.cwIdx];
    it.cw = 1;
    return &it;
  }
  if (H.zone == 2 && H.idx >= 0 && H.idx < H.n) {
    const HistCard *c = &H.items[H.idx];
    if (!c->imdb[0])
      return NULL;
    memset(&it, 0, sizeof it);
    snprintf(it.id, sizeof it.id, "%s", c->imdb);
    snprintf(it.type, sizeof it.type, "%s", c->type[0] ? c->type : "movie");
    snprintf(it.name, sizeof it.name, "%s", c->title);
    if (c->year > 0)
      snprintf(it.metaLine, sizeof it.metaLine, "%d", c->year);
    snprintf(it.poster, sizeof it.poster, "%s", c->poster);
    snprintf(it.background, sizeof it.background, "%s", c->backdrop[0] ? c->backdrop : c->poster);
    snprintf(it.logo, sizeof it.logo, "%s", c->logo);
    if (!strcmp(it.type, "series") && c->season > 0 && c->episode > 0)
      snprintf(it.videoId, sizeof it.videoId, "%s:%d:%d", c->imdb, c->season, c->episode);
    return &it;
  }
  return NULL;
}

static void open_focused(const Item *it) {
  (void)it;
  if (H.zone == 1 && H.cwIdx >= 0 && H.cwIdx < H.cw.n)
    open_detail_for_item(&H.cw.items[H.cwIdx]);
  else if (H.zone == 2 && H.idx >= 0 && H.idx < H.n)
    open_detail_for_hist(H.idx);
}

static void tick(float dt) {
  if (dt > 0.05f)
    dt = 0.05f;
  tween_tick(&H.gridY, dt);
  tween_tick(&H.cwX, dt);
  pill_tick(&H.filtPill, dt);
  orbs_step(&H.orbs, dt, 0, 1.15f, 2.8f);
  if (H.usingTrakt && H.hasMore && !H.loading && H.rawN > 0 && H.rawN < HIST_MAX_ITEMS) {
    int totalRows = (H.n + HIST_COLS - 1) / HIST_COLS;
    int nearEnd = (H.zone == 2 && (H.idx / HIST_COLS) >= totalRows - 2);
    int underfilled = ((H.groupEps || H.dedup) && H.n < HIST_COLS * 2);
    if ((nearEnd || underfilled) && SDL_GetTicks() - H.lastPageMs >= HIST_COOLDOWN_MS)
      load_page(H.page + 1);
  }
}

static void h_bar_foc(int i, int b) { (void)b; topnav_leave(); H.zone = 0; H.barIdx = i; }
static void h_bar_act(int i, int b) { (void)b; topnav_leave(); H.zone = 0; H.barIdx = i; key(K_OK); }
static void h_cw_foc(int i, int b) { (void)b; topnav_leave(); H.zone = 1; H.cwIdx = i; ensure_cw_visible(0); ensure_visible(0); }
static void h_cw_act(int i, int b) { (void)b; topnav_leave(); H.zone = 1; H.cwIdx = i; key(K_OK); }
static void h_card_foc(int i, int b) { (void)b; topnav_leave(); H.zone = 2; H.idx = i; ensure_visible(0); }
static void h_card_act(int i, int b) { (void)b; topnav_leave(); H.zone = 2; H.idx = i; key(K_OK); }
static void h_sheet_foc(int i, int b) { (void)b; H.sheetIdx = i; }
static void h_sheet_act(int i, int b) { (void)b; H.sheetIdx = i; execute_sheet_action(); }
static void h_pick_row_foc(int i, int b) { (void)b; H.pickZone = 0; H.pickRow = i; picker_ensure_visible(); }
static void h_pick_row_act(int i, int b) {
  (void)b;
  H.pickZone = 0;
  H.pickRow = i;
  if (i >= 0 && i < H.pickN) {
    H.pickSel[i] = !H.pickSel[i];
    sound_play(SND_TOGGLE);
  }
}
static void h_pick_btn_foc(int i, int b) { (void)b; H.pickZone = 1; H.pickBtn = i; }
static void h_pick_btn_act(int i, int b) {
  (void)b;
  H.pickZone = 1;
  H.pickBtn = i;
  key(K_OK);
}

static void fmt_star_val(int rt, char *out, size_t cap) {
  if (rt % 2 == 0)
    snprintf(out, cap, "%d", rt / 2);
  else
    snprintf(out, cap, "%.1f", (float)rt * 0.5f);
}

/* Minimalist slashed star (star + crisp diagonal slash) indicating unrated item on Trakt */
static void draw_slashed_star(float sx, float sy, float sz, uint32_t starCol, uint32_t slashCol) {
  icon_draw("lt_star", sx, sy, sz, starCol);
  float x0 = sx - 1.5f, y0 = sy + sz + 0.8f;
  float x1 = sx + sz + 1.5f, y1 = sy - 0.8f;
  float dx = x1 - x0, dy = y1 - y0;
  float len = sqrtf(dx * dx + dy * dy);
  if (len < 1.0f)
    return;
  float nx = -dy / len, ny = dx / len;
  /* Subtle dark backing stroke for crisp legibility over the star */
  float w0 = 1.65f;
  float px0[4] = { x0 + nx * w0, x1 + nx * w0, x1 - nx * w0, x0 - nx * w0 };
  float py0[4] = { y0 + ny * w0, y1 + ny * w0, y1 - ny * w0, y0 - ny * w0 };
  uint32_t bc[4] = { RGBA(8, 9, 14, 215), RGBA(8, 9, 14, 215), RGBA(8, 9, 14, 215), RGBA(8, 9, 14, 215) };
  gfx_quad_pts(px0, py0, bc);
  /* Crisp white diagonal slash */
  float w1 = 0.90f;
  float px1[4] = { x0 + nx * w1, x1 + nx * w1, x1 - nx * w1, x0 - nx * w1 };
  float py1[4] = { y0 + ny * w1, y1 + ny * w1, y1 - ny * w1, y0 - ny * w1 };
  uint32_t fc[4] = { slashCol, slashCol, slashCol, slashCol };
  gfx_quad_pts(px1, py1, fc);
}

/* Right-aligned minimalist frosted-glass rating pill:
   - rt > 0: [prefix] ★ 4.5
   - rt == 0 && showUnrated: [prefix] (slashed star) */
static void draw_hist_rating_pill(float rightX, float y, int rt, const char *prefix, int showUnrated) {
  if (rt <= 0 && !showUnrated)
    return;
  const float bh = 24.0f, iconSz = 12.0f;
  float prefW = (prefix && *prefix) ? (text_width(prefix, 12, 600, 0) + 4.0f) : 0.0f;
  if (rt > 0) {
    char val[12];
    fmt_star_val(rt, val, sizeof val);
    float valW = text_width(val, 14, 700, 0);
    float bw = 8.0f + prefW + iconSz + 4.0f + valW + 9.0f;
    float bx = rightX - bw;
    gfx_rrect(bx, y, bw, bh, bh * 0.5f, RGBA(10, 12, 18, 212));
    gfx_ring(bx, y, bw, bh, bh * 0.5f, 1.0f, WHITE_A(62));
    float cx = bx + 8.0f;
    if (prefix && *prefix) {
      text_draw(prefix, cx, y + (bh - text_line_height(12)) * 0.5f, 12, 600, WHITE_A(170), 0, 0, ALIGN_LEFT);
      cx += prefW;
    }
    icon_draw("lt_star", cx, y + (bh - iconSz) * 0.5f, iconSz, WHITE_A(255));
    text_draw(val, cx + iconSz + 4.0f, y + (bh - text_line_height(14)) * 0.5f, 14, 700, WHITE_A(250), 0, 0,
              ALIGN_LEFT);
  } else {
    float bw = 9.0f + prefW + iconSz + 9.0f;
    float bx = rightX - bw;
    gfx_rrect(bx, y, bw, bh, bh * 0.5f, RGBA(10, 12, 18, 190));
    gfx_ring(bx, y, bw, bh, bh * 0.5f, 1.0f, WHITE_A(36));
    float cx = bx + 9.0f;
    if (prefix && *prefix) {
      text_draw(prefix, cx, y + (bh - text_line_height(12)) * 0.5f, 12, 600, WHITE_A(148), 0, 0, ALIGN_LEFT);
      cx += prefW;
    }
    draw_slashed_star(cx, y + (bh - iconSz) * 0.5f, iconSz, WHITE_A(118), WHITE_A(222));
  }
}

static void draw(void) {
  gfx_rect(0, 0, SB_W, SB_H, RGB(8, 9, 13));

  /* 1) Hero backdrop of focused item (Continue Watching card OR History card) */
  const Item *cwFc = (H.zone == 1 && H.cwIdx >= 0 && H.cwIdx < H.cw.n) ? &H.cw.items[H.cwIdx] : NULL;
  const HistCard *fc = (!cwFc && H.idx >= 0 && H.idx < H.n) ? &H.items[H.idx] : NULL;
  char wantBg[256] = "";
  if (cwFc) {
    if (cwFc->background[0])
      snprintf(wantBg, sizeof wantBg, "%s", cwFc->background);
    else if (!strncmp(cwFc->id, "tt", 2))
      snprintf(wantBg, sizeof wantBg, "https://images.metahub.space/background/medium/%s/img", cwFc->id);
  } else if (fc && fc->backdrop[0]) {
    snprintf(wantBg, sizeof wantBg, "%s", fc->backdrop);
  }
  if (wantBg[0] && strcmp(wantBg, H.bgCur) != 0) {
    snprintf(H.bgPrev, sizeof H.bgPrev, "%s", H.bgCur);
    snprintf(H.bgCur, sizeof H.bgCur, "%s", wantBg);
    H.bgSwitch = app_now();
  }
  float heroH = 520.0f, boxAsp = SB_W / heroH;
  float k = clampf((float)((app_now() - H.bgSwitch) / 0.45), 0.0f, 1.0f);
  float curAsp = 0.0f, prevAsp = 0.0f;
  GLuint curTex = H.bgCur[0] ? img_get(H.bgCur, 1280, 720, &curAsp) : 0;
  if (!curTex) {
    if (H.bgCur[0])
      img_urgent(H.bgCur, 1280, 720);
    k = 0.0f;
  }
  if (k < 1.0f && H.bgPrev[0]) {
    GLuint prevTex = img_get(H.bgPrev, 1280, 720, &prevAsp);
    if (prevTex && prevAsp > 0.1f) {
      float u0, v0, u1, v1;
      img_cover_uv(prevAsp, boxAsp, 1, &u0, &v0, &u1, &v1);
      gfx_image(prevTex, 0, 0, SB_W, heroH, 0, WHITE_A(200), u0, v0, u1, v1);
    }
  }
  if (curTex && curAsp > 0.1f) {
    float u0, v0, u1, v1;
    img_cover_uv(curAsp, boxAsp, 1, &u0, &v0, &u1, &v1);
    float ka = k < 1.0f ? ease_apply(EASE_CSS_EASE, k) : 1.0f;
    gfx_image(curTex, 0, 0, SB_W, heroH, 0, WHITE_A((int)(200.0f * ka)), u0, v0, u1, v1);
  }
  gfx_rrect_h(0, 0, SB_W * 0.68f, heroH, 0, RGBA(8, 9, 13, 242), RGBA(8, 9, 13, 0));
  gfx_rrect_v(0, 0, SB_W, 135.0f, 0, RGBA(8, 9, 13, 185), RGBA(8, 9, 13, 0));
  gfx_rrect_v(0, 220.0f, SB_W, heroH - 220.0f + 4.0f, 0, RGBA(8, 9, 13, 0), RGB(8, 9, 13));

  orbs_draw_col(&H.orbs, 0.22f, H.editMode ? RGB(220, 82, 82) : RGB(110, 146, 232),
                H.editMode ? RGB(130, 42, 52) : RGB(70, 92, 168));

  const float padX = 96.0f;
  char eye[160];
  snprintf(eye, sizeof eye, "%s  \xc2\xb7  %s", cwFc ? T("Continue Watching") : T("Watch History"),
           H.usingTrakt ? T("Synced with Trakt") : T("Local history"));
  text_draw(eye, padX, 108.0f, 15, 600, WHITE_A(160), 2.0f, 640.0f, ALIGN_LEFT);

  if (cwFc) {
    text_draw(cwFc->name, padX, 142.0f, 44, 700, WHITE_A(255), -1.0f, 1120.0f, ALIGN_LEFT);
    float pct = traktrows_playback_progress(cwFc->id, cwFc->videoId[0] ? cwFc->videoId : cwFc->id, NULL);
    int se = 0, ep = 0;
    const char *c1 = strchr(cwFc->videoId, ':');
    if (c1)
      sscanf(c1 + 1, "%d:%d", &se, &ep);
    char meta[220];
    if (se > 0 && ep > 0 && pct > 0.5f)
      snprintf(meta, sizeof meta, "S%02dE%02d   \xc2\xb7   %.0f%%   \xc2\xb7   %s", se, ep, pct, T("Continue Watching"));
    else if (se > 0 && ep > 0)
      snprintf(meta, sizeof meta, "S%02dE%02d   \xc2\xb7   %s", se, ep, T("Up next on Trakt"));
    else if (pct > 0.5f)
      snprintf(meta, sizeof meta, "%s   \xc2\xb7   %.0f%%   \xc2\xb7   %s", T("Movie"), pct, T("Continue Watching"));
    else
      snprintf(meta, sizeof meta, "%s   \xc2\xb7   %s", T(!strcmp(cwFc->type, "series") ? "Series" : "Movie"),
               T("Continue Watching"));
    text_draw(meta, padX, 202.0f, 20, 500, WHITE_A(205), -0.1f, 940.0f, ALIGN_LEFT);
    if (traktrows_available()) {
      int isSer = !strcmp(cwFc->type, "series");
      int isAvg = 0;
      int rt = traktrows_effective_rating(cwFc->id, isSer, &isAvg);
      float mw = text_width(meta, 20, 500, -0.1f);
      if (mw > 940.0f)
        mw = 940.0f;
      float rx = padX + mw + 22.0f;
      if (rt > 0) {
        char rv[12], rb[64];
        fmt_star_val(rt, rv, sizeof rv);
        if (isAvg)
          snprintf(rb, sizeof rb, "%s (%s)", rv, isAvg == 1 ? T("Season avg") : T("Ep avg"));
        else
          snprintf(rb, sizeof rb, "%s", rv);
        icon_draw("lt_star", rx, 205.0f, 16.0f, WHITE_A(245));
        text_draw(rb, rx + 22.0f, 202.0f, 20, 600, WHITE_A(235), 0, 260.0f, ALIGN_LEFT);
      } else {
        draw_slashed_star(rx, 205.0f, 16.0f, WHITE_A(125), WHITE_A(220));
        text_draw(T("Unrated"), rx + 22.0f, 202.0f, 19, 500, WHITE_A(145), 0, 180.0f, ALIGN_LEFT);
      }
    }
    const char *hint = H.editMode
                           ? T("Edit mode active — press OK to reset to 00:00, remove from Continue Watching or reset as unwatched")
                           : T("Press OK for details  ·  Hold OK or toggle Edit History to reset progress on Trakt");
    text_draw(hint, padX, 240.0f, 18, 400, H.editMode ? RGB(255, 168, 168) : WHITE_A(148), 0, 1160.0f, ALIGN_LEFT);
  } else if (fc) {
    text_draw(fc->title, padX, 142.0f, 44, 700, WHITE_A(255), -1.0f, 1120.0f, ALIGN_LEFT);
    char meta[260];
    if (fc->season > 0 && fc->episode > 0 && fc->groupCount > 1) {
      char rng[40];
      fmt_group_range(fc, rng, sizeof rng);
      snprintf(meta, sizeof meta, "%s   \xc2\xb7   %d %s   \xc2\xb7   %s %s", rng, fc->groupCount,
               fc->isDedup ? T("episodes watched") : T("consecutive episodes"), T("Watched on"),
               fc->dateNice[0] ? fc->dateNice : "-");
    } else if (fc->season > 0 && fc->episode > 0)
      snprintf(meta, sizeof meta, "S%02dE%02d%s%s   \xc2\xb7   %s %s", fc->season, fc->episode,
               fc->epTitle[0] ? " · " : "", fc->epTitle, T("Watched on"), fc->dateNice[0] ? fc->dateNice : "-");
    else if (fc->groupCount > 1 && fc->isDedup)
      snprintf(meta, sizeof meta, "%d %s   \xc2\xb7   %s %s", fc->groupCount, T("watches"), T("Watched on"),
               fc->dateNice[0] ? fc->dateNice : "-");
    else if (fc->year > 0)
      snprintf(meta, sizeof meta, "%d   \xc2\xb7   %s   \xc2\xb7   %s %s", fc->year,
               T(!strcmp(fc->type, "series") ? "Series" : "Movie"), T("Watched on"),
               fc->dateNice[0] ? fc->dateNice : "-");
    else
      snprintf(meta, sizeof meta, "%s   \xc2\xb7   %s %s",
               T(!strcmp(fc->type, "series") ? "Series" : "Movie"), T("Watched on"),
               fc->dateNice[0] ? fc->dateNice : "-");
    text_draw(meta, padX, 202.0f, 20, 500, WHITE_A(205), -0.1f, 860.0f, ALIGN_LEFT);
    if (traktrows_available()) {
      int isSer = !strcmp(fc->type, "series");
      int isAvg = 0;
      int showRt = traktrows_effective_rating(fc->imdb, isSer, &isAvg);
      float mw = text_width(meta, 20, 500, -0.1f);
      if (mw > 860.0f)
        mw = 860.0f;
      float rx = padX + mw + 22.0f;
      if (showRt > 0) {
        char rv[12], rb[64];
        fmt_star_val(showRt, rv, sizeof rv);
        if (isAvg)
          snprintf(rb, sizeof rb, "%s (%s)", rv, isAvg == 1 ? T("Season avg") : T("Ep avg"));
        else
          snprintf(rb, sizeof rb, "%s", rv);
        icon_draw("lt_star", rx, 205.0f, 16.0f, WHITE_A(245));
        text_draw(rb, rx + 22.0f, 202.0f, 20, 600, WHITE_A(238), 0, 220.0f, ALIGN_LEFT);
        rx += 22.0f + fminf(220.0f, text_width(rb, 20, 600, 0)) + 20.0f;
      } else {
        draw_slashed_star(rx, 205.0f, 16.0f, WHITE_A(125), WHITE_A(220));
        const char *ul = T("Unrated");
        text_draw(ul, rx + 22.0f, 202.0f, 19, 500, WHITE_A(145), 0, 160.0f, ALIGN_LEFT);
        rx += 22.0f + fminf(160.0f, text_width(ul, 19, 500, 0)) + 20.0f;
      }
      if (isSer && fc->season > 0 && fc->episode > 0 && fc->groupCount <= 1) {
        int epRt = traktrows_rating_of(fc->imdb, TRAKT_SCOPE_EPISODE, fc->season, fc->episode);
        text_draw("Ep", rx, 203.0f, 17, 600, WHITE_A(155), 0, 40.0f, ALIGN_LEFT);
        rx += text_width("Ep", 17, 600, 0) + 7.0f;
        if (epRt > 0) {
          char erv[12];
          fmt_star_val(epRt, erv, sizeof erv);
          icon_draw("lt_star", rx, 205.0f, 15.0f, WHITE_A(245));
          text_draw(erv, rx + 20.0f, 202.0f, 19, 600, WHITE_A(238), 0, 60.0f, ALIGN_LEFT);
        } else {
          draw_slashed_star(rx, 205.0f, 15.0f, WHITE_A(125), WHITE_A(220));
        }
      }
    }
    const char *hint = H.editMode ? T("Edit mode active — press OK on any title to remove or reset as unwatched")
                                  : T("Press OK for details  ·  Hold OK or toggle Edit History to remove from Trakt");
    text_draw(hint, padX, 240.0f, 18, 400, H.editMode ? RGB(255, 168, 168) : WHITE_A(148), 0, 1080.0f, ALIGN_LEFT);
  } else {
    text_draw(T("Watch History"), padX, 144.0f, 46, 700, WHITE_A(255), -1.0f, 800.0f, ALIGN_LEFT);
    text_draw(H.loading ? T("Loading history\xe2\x80\xa6") : T("No watched titles in history yet"), padX, 208.0f, 21, 400,
              WHITE_A(155), 0, 760.0f, ALIGN_LEFT);
  }

  /* 2) Control bar: [All | Movies | Shows] + [Sync with Trakt history] + [Edit history] + [Refresh] */
  float barY = 312.0f, barH = 48.0f, pad = 5.0f, gap = 4.0f;
  int bFoc = !topNav.active && H.zone == 0 && !H.sheetOpen;
  const char *fLbl[3] = { T("All"), T("Movies"), T("Shows") };
  float fw[3], fx[3], totW = pad * 2.0f;
  for (int i = 0; i < 3; i++) {
    fw[i] = text_width(fLbl[i], 18, 600, 0) + 38.0f;
    totW += fw[i] + (i < 2 ? gap : 0.0f);
  }
  float cx = padX + pad;
  for (int i = 0; i < 3; i++) {
    fx[i] = cx;
    cx += fw[i] + gap;
  }
  int pT = (bFoc && H.barIdx < 3) ? H.barIdx : H.filter;
  pill_to(&H.filtPill, fx[pT], barY + 4.0f, fw[pT], barH - 8.0f);
  lglass_shell(padX, barY, totW, barH, barH * 0.5f, RGBA(14, 15, 22, 165), 0.92f);
  if (H.filtPill.a.v > 0.01f) {
    float x0 = H.filtPill.x.v, y0 = H.filtPill.y.v, w0 = H.filtPill.w.v, h0 = H.filtPill.h.v, a0 = H.filtPill.a.v;
    if (bFoc && H.barIdx < 3) {
      gfx_shadow(x0, y0 + 3.0f, w0, h0, h0 * 0.5f, 14.0f, WHITE_A((int)(30 * a0)));
      gfx_rrect(x0, y0, w0, h0, h0 * 0.5f, WHITE_A((int)(246 * a0)));
    } else {
      gfx_rrect(x0, y0, w0, h0, h0 * 0.5f, WHITE_A((int)(34 * a0)));
      gfx_ring(x0, y0, w0, h0, h0 * 0.5f, 1.0f, WHITE_A((int)(62 * a0)));
    }
  }
  for (int i = 0; i < 3; i++) {
    int f = bFoc && H.barIdx == i;
    int act = (H.filter == i);
    text_draw(fLbl[i], fx[i] + fw[i] * 0.5f, barY + (barH - text_line_height(18)) * 0.5f, 18,
              f || act ? 600 : 500, f ? RGB(10, 11, 16) : act ? WHITE_A(250) : WHITE_A(176), 0, fw[i] - 12.0f,
              ALIGN_CENTER);
    hit_add(fx[i], barY, fw[i], barH, h_bar_foc, h_bar_act, i, 0);
  }

  const char *refLbl = T("Refresh");
  float refW = text_width(refLbl, 16, 600, 0) + 30.0f;
  float refX = SB_W - padX - refW;
  int refF = bFoc && H.barIdx == 7;
  if (refF)
    gfx_rrect(refX, barY, refW, barH, barH * 0.5f, WHITE_A(248));
  else
    lglass_shell(refX, barY, refW, barH, barH * 0.5f, RGBA(14, 15, 22, 165), 0.90f);
  text_draw(refLbl, refX + refW * 0.5f, barY + (barH - text_line_height(16)) * 0.5f, 16, 600,
            refF ? RGB(10, 11, 16) : WHITE_A(225), 0, refW - 12.0f, ALIGN_CENTER);
  hit_add(refX, barY, refW, barH, h_bar_foc, h_bar_act, 7, 0);

  const char *edLbl = H.editMode ? T("Done editing") : T("Edit history");
  float edW = text_width(edLbl, 16, 600, 0) + 30.0f;
  float edX = refX - 8.0f - edW;
  int edF = bFoc && H.barIdx == 6;
  if (edF)
    gfx_rrect(edX, barY, edW, barH, barH * 0.5f, WHITE_A(248));
  else if (H.editMode)
    gfx_rrect(edX, barY, edW, barH, barH * 0.5f, RGBA(210, 58, 58, 220));
  else
    lglass_shell(edX, barY, edW, barH, barH * 0.5f, RGBA(14, 15, 22, 165), 0.90f);
  text_draw(edLbl, edX + edW * 0.5f, barY + (barH - text_line_height(16)) * 0.5f, 16, 600,
            edF ? RGB(10, 11, 16) : WHITE_A(242), 0, edW - 12.0f, ALIGN_CENTER);
  hit_add(edX, barY, edW, barH, h_bar_foc, h_bar_act, 6, 0);

  const char *syLbl = T("Sync Trakt");
  float syW = text_width(syLbl, 16, 600, 0) + 30.0f;
  float syX = edX - 8.0f - syW;
  int syF = bFoc && H.barIdx == 5;
  if (syF)
    gfx_rrect(syX, barY, syW, barH, barH * 0.5f, WHITE_A(248));
  else
    lglass_shell(syX, barY, syW, barH, barH * 0.5f, RGBA(22, 42, 74, 175), 0.92f);
  text_draw(syLbl, syX + syW * 0.5f, barY + (barH - text_line_height(16)) * 0.5f, 16, 600,
            syF ? RGB(10, 11, 16) : RGB(192, 222, 255), 0, syW - 12.0f, ALIGN_CENTER);
  hit_add(syX, barY, syW, barH, h_bar_foc, h_bar_act, 5, 0);

  char ddLbl[64];
  snprintf(ddLbl, sizeof ddLbl, "%s%s", H.dedup ? "\xe2\x9c\x93  " : "", T("Remove duplicates"));
  float ddW = text_width(ddLbl, 16, 600, 0) + 32.0f;
  float ddX = syX - 8.0f - ddW;
  int ddF = bFoc && H.barIdx == 4;
  if (ddF)
    gfx_rrect(ddX, barY, ddW, barH, barH * 0.5f, WHITE_A(248));
  else if (H.dedup)
    lglass_shell(ddX, barY, ddW, barH, barH * 0.5f, RGBA(38, 92, 68, 200), 0.95f);
  else
    lglass_shell(ddX, barY, ddW, barH, barH * 0.5f, RGBA(14, 15, 22, 165), 0.90f);
  if (!ddF && H.dedup)
    gfx_ring(ddX, barY, ddW, barH, barH * 0.5f, 1.2f, RGBA(120, 235, 176, 150));
  text_draw(ddLbl, ddX + ddW * 0.5f, barY + (barH - text_line_height(16)) * 0.5f, 16, 600,
            ddF ? RGB(10, 11, 16) : H.dedup ? RGB(186, 250, 214) : WHITE_A(228), 0, ddW - 12.0f, ALIGN_CENTER);
  hit_add(ddX, barY, ddW, barH, h_bar_foc, h_bar_act, 4, 0);

  char gpLbl[64];
  snprintf(gpLbl, sizeof gpLbl, "%s%s", H.groupEps ? "\xe2\x9c\x93  " : "", T("Group episodes"));
  float gpW = text_width(gpLbl, 16, 600, 0) + 32.0f;
  float gpX = ddX - 8.0f - gpW;
  int gpF = bFoc && H.barIdx == 3;
  if (gpF)
    gfx_rrect(gpX, barY, gpW, barH, barH * 0.5f, WHITE_A(248));
  else if (H.groupEps)
    lglass_shell(gpX, barY, gpW, barH, barH * 0.5f, RGBA(38, 92, 68, 200), 0.95f);
  else
    lglass_shell(gpX, barY, gpW, barH, barH * 0.5f, RGBA(14, 15, 22, 165), 0.90f);
  if (!gpF && H.groupEps)
    gfx_ring(gpX, barY, gpW, barH, barH * 0.5f, 1.2f, RGBA(120, 235, 176, 150));
  text_draw(gpLbl, gpX + gpW * 0.5f, barY + (barH - text_line_height(16)) * 0.5f, 16, 600,
            gpF ? RGB(10, 11, 16) : H.groupEps ? RGB(186, 250, 214) : WHITE_A(228), 0, gpW - 12.0f, ALIGN_CENTER);
  hit_add(gpX, barY, gpW, barH, h_bar_foc, h_bar_act, 3, 0);

  /* Hairline divider */
  float divY = 378.0f;
  gfx_rrect_h(padX, divY, (SB_W - padX * 2.0f) * 0.5f, 1.0f, 0, WHITE_A(0), WHITE_A(36));
  gfx_rrect_h(SB_W * 0.5f, divY, (SB_W - padX * 2.0f) * 0.5f, 1.0f, 0, WHITE_A(36), WHITE_A(0));

  /* 3) Scrollable Content Viewport: Continue Watching Carousel + Full 6-Col History Grid */
  float contentTop = 390.0f;
  float scroll = H.gridY.v;
  gfx_clip_push(0, contentTop, SB_W, SB_H - contentTop);

  float curY = contentTop + 14.0f - scroll;

  /* 3a) Continue Watching Carousel (Trakt Movies & Series) */
  if (H.cw.n > 0) {
    char cwHdr[128];
    snprintf(cwHdr, sizeof cwHdr, "%s  \xc2\xb7  %d", T("Continue Watching"), H.cw.n);
    text_draw(cwHdr, padX, curY, 20, 700, WHITE_A(225), -0.2f, 600.0f, ALIGN_LEFT);
    float rowY = curY + 34.0f;
    float step = CW_CARD_W + CW_CARD_GAP;
    if (rowY + CW_CARD_H >= contentTop - 40.0f && rowY <= SB_H + 40.0f) {
      for (int pass = 0; pass < 2; pass++) {
        for (int i = 0; i < H.cw.n; i++) {
          int foc = !topNav.active && H.zone == 1 && H.cwIdx == i && !H.sheetOpen;
          if ((pass == 0 && foc) || (pass == 1 && !foc))
            continue;
          float x = padX + i * step - H.cwX.v;
          if (x + CW_CARD_W < -40.0f || x > SB_W + 40.0f)
            continue;
          const Item *it = &H.cw.items[i];
          unsigned long long lk = lift_key(&H.cw, i);
          float lifted = lift_begin_z(lk, foc, 0.0f, x, rowY, CW_CARD_W, CW_CARD_H, 16.0f, 0.06f);
          char bg[256];
          if (it->background[0])
            snprintf(bg, sizeof bg, "%s", it->background);
          else if (!strncmp(it->id, "tt", 2))
            snprintf(bg, sizeof bg, "https://images.metahub.space/background/medium/%s/img", it->id);
          else
            snprintf(bg, sizeof bg, "%s", it->poster);
          GLuint tex = bg[0] ? img_get_shaped(bg, (int)CW_CARD_W, (int)CW_CARD_H, 16.0f, 1) : 0;
          if (!tex && bg[0])
            img_urgent_shaped(bg, (int)CW_CARD_W, (int)CW_CARD_H, 16.0f, 1);
          if (tex)
            gfx_image(tex, x, rowY, CW_CARD_W, CW_CARD_H, 0, WHITE_A(255), 0, 0, 1, 1);
          else
            ph_surface(x, rowY, CW_CARD_W, CW_CARD_H, 16.0f);

          /* Scrim + Title + SxxExx badge + Trakt progress bar */
          gfx_rrect_v(x, rowY + CW_CARD_H - 86.0f, CW_CARD_W, 86.0f, 16.0f, RGBA(6, 7, 11, 0), RGBA(6, 7, 11, 224));
          int se = 0, ep = 0;
          const char *c1 = strchr(it->videoId, ':');
          if (c1)
            sscanf(c1 + 1, "%d:%d", &se, &ep);
          if (se > 0 && ep > 0) {
            char eb[24];
            snprintf(eb, sizeof eb, "S%02dE%02d", se, ep);
            gfx_rrect(x + 12.0f, rowY + 12.0f, 82.0f, 26.0f, 13.0f, RGBA(12, 14, 22, 215));
            text_draw(eb, x + 53.0f, rowY + 12.0f + (26.0f - text_line_height(14)) * 0.5f, 14, 700, WHITE_A(245), 0,
                      74.0f, ALIGN_CENTER);
          }
          if (H.editMode) {
            gfx_rrect(x + CW_CARD_W - 38.0f, rowY + 10.0f, 28.0f, 28.0f, 14.0f, RGBA(210, 52, 52, 230));
            text_draw("\xc3\x97", x + CW_CARD_W - 24.0f, rowY + 10.0f + (28.0f - text_line_height(18)) * 0.5f, 18,
                      700, WHITE_A(255), 0, 24.0f, ALIGN_CENTER);
          }
          if (traktrows_available()) {
            int cwSer = !strcmp(it->type, "series");
            int cwRt = traktrows_effective_rating(it->id, cwSer, NULL);
            float rRight = H.editMode ? (x + CW_CARD_W - 44.0f) : (x + CW_CARD_W - 12.0f);
            draw_hist_rating_pill(rRight, rowY + 12.0f, cwRt, NULL, 1);
          }
          text_draw(it->name, x + 14.0f, rowY + CW_CARD_H - 46.0f, 18, 700, WHITE_A(248), -0.2f, CW_CARD_W - 28.0f,
                    ALIGN_LEFT);

          float pct = traktrows_playback_progress(it->id, it->videoId[0] ? it->videoId : it->id, NULL);
          if (pct > 0.5f) {
            float bw = CW_CARD_W - 28.0f;
            gfx_rrect(x + 14.0f, rowY + CW_CARD_H - 16.0f, bw, 4.0f, 2.0f, WHITE_A(56));
            gfx_rrect(x + 14.0f, rowY + CW_CARD_H - 16.0f, fmaxf(6.0f, bw * clampf(pct / 100.0f, 0.0f, 1.0f)), 4.0f,
                      2.0f, WHITE_A(245));
          }

          if (lifted > 0.04f) {
            lglass_rim(x, rowY, CW_CARD_W, CW_CARD_H, 16.0f, 0.06f * lifted, 0.42f * lifted, 1);
            gfx_ring(x, rowY, CW_CARD_W, CW_CARD_H, 16.0f, 2.0f,
                     H.editMode ? RGBA(255, 110, 110, (int)(235 * lifted)) : WHITE_A((int)(232 * lifted)));
          } else {
            gfx_ring(x, rowY, CW_CARD_W, CW_CARD_H, 16.0f, 1.0f, H.editMode ? RGBA(230, 80, 80, 75) : WHITE_A(22));
          }
          float hp = foc && !H.editMode && !H.sheetOpen ? app_hold_progress() : 0.0f;
          if (hp > 0.0f)
            hold_trace_draw(x, rowY, CW_CARD_W, CW_CARD_H, 16.0f, ease_apply(EASE_IN_OUT, hp));
          lift_end(lk, x, rowY, CW_CARD_W, CW_CARD_H, 16.0f);
          if (!H.sheetOpen)
            hit_add(x, rowY, CW_CARD_W, CW_CARD_H, h_cw_foc, h_cw_act, i, 0);
        }
      }
    }
    curY += CW_SECTION_H;
  }

  /* 3b) Full 6-Column History Poster Shelf */
  if (H.cw.n > 0) {
    char hHdr[128];
    snprintf(hHdr, sizeof hHdr, "%s  \xc2\xb7  %d%s", T("Watch History"), H.n, H.hasMore ? "+" : "");
    text_draw(hHdr, padX, curY, 20, 700, WHITE_A(225), -0.2f, 600.0f, ALIGN_LEFT);
    curY += 36.0f;
  }

  float cw = 262.0f, ch = 382.0f, cgap = 30.0f, rgap = 32.0f;
  float gridW = HIST_COLS * cw + (HIST_COLS - 1) * cgap;
  float gx0 = (SB_W - gridW) * 0.5f, gy0 = curY + 8.0f;

  if (H.n == 0) {
    text_draw(H.loading ? T("Loading history\xe2\x80\xa6") : T("No watched titles in history yet"), SB_W * 0.5f,
              gy0 + 120.0f, 25, 500, WHITE_A(155), 0, 0, ALIGN_CENTER);
  } else {
    float gridRelScroll = contentTop - gy0;
    int firstRow = gridRelScroll > 0 ? (int)(gridRelScroll / (ch + rgap)) : 0;
    int visFirst = firstRow > 0 ? firstRow - 1 : 0;
    int lastRow = firstRow + 3;
    int startI = visFirst * HIST_COLS;
    int endI = (lastRow + 1) * HIST_COLS;
    if (endI > H.n)
      endI = H.n;

    for (int pass = 0; pass < 2; pass++) {
      for (int i = startI; i < endI; i++) {
        int foc = !topNav.active && H.zone == 2 && H.idx == i && !H.sheetOpen;
        if ((pass == 0 && foc) || (pass == 1 && !foc))
          continue;
        int r = i / HIST_COLS, c = i % HIST_COLS;
        float x = gx0 + c * (cw + cgap);
        float y = gy0 + r * (ch + rgap);
        if (y + ch < contentTop - 30.0f || y > SB_H + 60.0f)
          continue;
        const HistCard *it = &H.items[i];
        unsigned long long lk = lift_key(&H.filter, i);
        float lifted = lift_begin_z(lk, foc, 0.0f, x, y, cw, ch, 16.0f, 0.065f);
        GLuint tex = it->poster[0] ? img_get_shaped(it->poster, (int)cw, (int)ch, 16.0f, 1) : 0;
        if (!tex && it->poster[0] && r <= firstRow + 1)
          img_urgent_shaped(it->poster, (int)cw, (int)ch, 16.0f, 1);
        if (tex)
          gfx_image(tex, x, y, cw, ch, 0, WHITE_A(255), 0, 0, 1, 1);
        else {
          ph_surface(x, y, cw, ch, 16.0f);
          text_draw_wrapped(it->title, x + cw * 0.5f, y + ch * 0.38f, cw - 32.0f, 4, 19, 600, WHITE_A(195), 0,
                            ALIGN_CENTER, 25.0f);
        }
        gfx_rrect_v(x, y + ch - 78.0f, cw, 78.0f, 16.0f, RGBA(6, 7, 11, 0), RGBA(6, 7, 11, 210));
        if (it->season > 0 && it->episode > 0) {
          char epB[24];
          snprintf(epB, sizeof epB, "S%02dE%02d", it->season, it->episode);
          gfx_rrect(x + 12.0f, y + 12.0f, 84.0f, 28.0f, 14.0f, RGBA(12, 14, 22, 210));
          text_draw(epB, x + 54.0f, y + 12.0f + (28.0f - text_line_height(14)) * 0.5f, 14, 700, WHITE_A(245), 0, 76.0f,
                    ALIGN_CENTER);
        }
        if (H.editMode) {
          gfx_rrect(x + cw - 38.0f, y + 10.0f, 28.0f, 28.0f, 14.0f, RGBA(210, 52, 52, 230));
          text_draw("\xc3\x97", x + cw - 24.0f, y + 10.0f + (28.0f - text_line_height(18)) * 0.5f, 18, 700,
                    WHITE_A(255), 0, 24.0f, ALIGN_CENTER);
        }
        if (traktrows_available()) {
          int isSer = !strcmp(it->type, "series");
          int showRt = traktrows_effective_rating(it->imdb, isSer, NULL);
          float rRight = x + cw - 12.0f;
          float rTop = H.editMode ? (y + 44.0f) : (y + 12.0f);
          /* Series/Season-Avg (or Movie) rating pill — slashed star when unrated */
          draw_hist_rating_pill(rRight, rTop, showRt, NULL, 1);
          /* For individual ungrouped episodes, also show Episode rating pill below (slashed star when unrated) */
          if (isSer && it->season > 0 && it->episode > 0 && it->groupCount <= 1) {
            int epRt = traktrows_rating_of(it->imdb, TRAKT_SCOPE_EPISODE, it->season, it->episode);
            draw_hist_rating_pill(rRight, rTop + 28.0f, epRt, "Ep", 1);
          }
        }
        if (it->dateNice[0]) {
          char shortDate[16];
          snprintf(shortDate, sizeof shortDate, "%.10s", it->dateNice);
          text_draw(shortDate, x + 14.0f, y + ch - 30.0f, 15, 600, WHITE_A(218), 0, cw - 28.0f, ALIGN_LEFT);
        }
        if (lifted > 0.04f) {
          lglass_rim(x, y, cw, ch, 16.0f, 0.06f * lifted, 0.42f * lifted, 1);
          gfx_ring(x, y, cw, ch, 16.0f, 2.0f,
                   H.editMode ? RGBA(255, 110, 110, (int)(235 * lifted)) : WHITE_A((int)(228 * lifted)));
        } else {
          gfx_ring(x, y, cw, ch, 16.0f, 1.0f, H.editMode ? RGBA(230, 80, 80, 75) : WHITE_A(20));
        }
        float hp = foc && !H.editMode && !H.sheetOpen ? app_hold_progress() : 0.0f;
        if (hp > 0.0f)
          hold_trace_draw(x, y, cw, ch, 16.0f, ease_apply(EASE_IN_OUT, hp));
        lift_end(lk, x, y, cw, ch, 16.0f);
        if (!H.sheetOpen)
          hit_add(x, y, cw, ch, h_card_foc, h_card_act, i, 0);
      }
    }
  }
  gfx_clip_pop();

  /* 4) Edit Action Sheet & Grouped Episode Picker (Apple tvOS Liquid Glass modal) */
  if (H.sheetOpen) {
    gfx_rect(0, 0, SB_W, SB_H, BLACK_A(175));

    /* 4a) Multi-select Grouped Episodes Picker (sheetView == 1) */
    if (H.sheetView == 1 && H.pickN > 0) {
      int selCnt = picker_selected_count();
      int visN = H.pickN < HIST_PICK_VIS ? H.pickN : HIST_PICK_VIS;
      float rowH = 62.0f, rowGap = 10.0f;
      float sw = 860.0f, sh = 124.0f + visN * (rowH + rowGap) + 108.0f;
      float sx = (SB_W - sw) * 0.5f, sy = (SB_H - sh) * 0.5f;
      lglass_shell(sx, sy, sw, sh, 28.0f, RGBA(14, 15, 23, 244), 1.0f);
      text_draw(H.pickItems[0].title, sx + 38.0f, sy + 30.0f, 28, 700, WHITE_A(252), -0.4f, sw - 220.0f, ALIGN_LEFT);

      char sub[160];
      snprintf(sub, sizeof sub, "%s  \xc2\xb7  %d / %d %s", T("Select episodes to remove"), selCnt, H.pickN,
               T("selected"));
      text_draw(sub, sx + 38.0f, sy + 70.0f, 17, 500, WHITE_A(162), 0, sw - 76.0f, ALIGN_LEFT);

      if (H.pickN > HIST_PICK_VIS) {
        int endVis = H.pickScroll + HIST_PICK_VIS;
        if (endVis > H.pickN)
          endVis = H.pickN;
        char scrLbl[32];
        snprintf(scrLbl, sizeof scrLbl, "%d\xe2\x80\x93%d / %d", H.pickScroll + 1, endVis, H.pickN);
        text_draw(scrLbl, sx + sw - 38.0f, sy + 36.0f, 16, 600, WHITE_A(148), 0, 140.0f, ALIGN_RIGHT);
      }

      /* Hairline divider */
      gfx_rrect(sx + 36.0f, sy + 108.0f, sw - 72.0f, 1.0f, 0, WHITE_A(26));

      /* Visible episode rows */
      float rowY = sy + 124.0f;
      for (int vi = 0; vi < visN; vi++) {
        int idx = H.pickScroll + vi;
        if (idx >= H.pickN)
          break;
        const HistCard *ep = &H.pickItems[idx];
        int foc = (H.pickZone == 0 && H.pickRow == idx);
        int sel = H.pickSel[idx] != 0;
        float rx = sx + 30.0f, rw = sw - 60.0f;

        if (foc)
          gfx_rrect(rx, rowY, rw, rowH, 14.0f, WHITE_A(248));
        else if (sel)
          gfx_rrect(rx, rowY, rw, rowH, 14.0f, RGBA(214, 62, 62, 54));
        else
          gfx_rrect(rx, rowY, rw, rowH, 14.0f, WHITE_A(14));
        if (!foc && sel)
          gfx_ring(rx, rowY, rw, rowH, 14.0f, 1.2f, RGBA(238, 92, 92, 130));

        /* Circular Apple-style checkbox */
        float cbx = rx + 18.0f, cby = rowY + (rowH - 26.0f) * 0.5f;
        if (sel) {
          gfx_rrect(cbx, cby, 26.0f, 26.0f, 13.0f, foc ? RGB(214, 54, 54) : RGB(228, 72, 72));
          text_draw("\xe2\x9c\x93", cbx + 13.0f, cby + (26.0f - text_line_height(15)) * 0.5f, 15, 700, WHITE_A(255), 0,
                    24.0f, ALIGN_CENTER);
        } else {
          gfx_ring(cbx, cby, 26.0f, 26.0f, 13.0f, 1.6f, foc ? RGBA(16, 18, 26, 155) : WHITE_A(115));
        }

        /* SxxExx badge (or watch play #N for deduplicated movies) */
        char epCode[20];
        if (ep->season > 0 && ep->episode > 0)
          snprintf(epCode, sizeof epCode, "S%02dE%02d", ep->season, ep->episode);
        else
          snprintf(epCode, sizeof epCode, "#%d", idx + 1);
        float bx = cbx + 40.0f;
        gfx_rrect(bx, rowY + (rowH - 30.0f) * 0.5f, 88.0f, 30.0f, 10.0f,
                  foc ? RGBA(14, 16, 24, 24) : WHITE_A(22));
        text_draw(epCode, bx + 44.0f, rowY + (rowH - text_line_height(15)) * 0.5f, 15, 700,
                  foc ? RGB(10, 11, 16) : WHITE_A(242), 0, 80.0f, ALIGN_CENTER);

        /* Episode title + watched date */
        const char *ename = ep->epTitle[0] ? ep->epTitle : ep->title;
        text_draw(ename, bx + 104.0f, rowY + (rowH - text_line_height(19)) * 0.5f, 19, foc ? 600 : 500,
                  foc ? RGB(10, 11, 16) : WHITE_A(234), -0.1f, rw - 380.0f, ALIGN_LEFT);
        if (ep->dateNice[0]) {
          text_draw(ep->dateNice, rx + rw - 18.0f, rowY + (rowH - text_line_height(15)) * 0.5f, 15, 500,
                    foc ? RGBA(16, 18, 26, 175) : WHITE_A(145), 0, 170.0f, ALIGN_RIGHT);
        }

        hit_add(rx, rowY, rw, rowH, h_pick_row_foc, h_pick_row_act, idx, 0);
        rowY += rowH + rowGap;
      }

      /* Footer bar: [Select all / Clear]  [Remove selected (K)]  [Back] */
      float footY = sy + sh - 86.0f, footH = 54.0f;
      gfx_rrect(sx + 36.0f, footY - 16.0f, sw - 72.0f, 1.0f, 0, WHITE_A(26));

      char remLbl[80], cntStr[16];
      snprintf(cntStr, sizeof cntStr, "%d", selCnt);
      snprintf(remLbl, sizeof remLbl, "%s", T1("Remove selected ({n})", "n", cntStr));
      const char *btnLbl[3] = {
        (selCnt == H.pickN) ? T("Clear selection") : T("Select all"),
        remLbl,
        T("Back")
      };
      float btnW[3] = { 230.0f, 330.0f, 180.0f };
      float gapB = 18.0f;
      float totalBW = btnW[0] + btnW[1] + btnW[2] + gapB * 2.0f;
      float bx0 = sx + (sw - totalBW) * 0.5f;
      for (int bi = 0; bi < 3; bi++) {
        int bf = (H.pickZone == 1 && H.pickBtn == bi);
        uint32_t bg, fg;
        if (bi == 1) {
          if (bf) {
            bg = selCnt > 0 ? RGB(232, 62, 62) : WHITE_A(220);
            fg = selCnt > 0 ? WHITE_A(255) : RGB(10, 11, 16);
          } else {
            bg = selCnt > 0 ? RGBA(205, 52, 52, 200) : WHITE_A(14);
            fg = selCnt > 0 ? WHITE_A(250) : WHITE_A(112);
          }
        } else {
          bg = bf ? WHITE_A(248) : WHITE_A(18);
          fg = bf ? RGB(10, 11, 16) : WHITE_A(232);
        }
        gfx_rrect(bx0, footY, btnW[bi], footH, 14.0f, bg);
        text_draw(btnLbl[bi], bx0 + btnW[bi] * 0.5f, footY + (footH - text_line_height(18)) * 0.5f, 18,
                  bf || (bi == 1 && selCnt > 0) ? 700 : 600, fg, 0, btnW[bi] - 20.0f, ALIGN_CENTER);
        hit_add(bx0, footY, btnW[bi], footH, h_pick_btn_foc, h_pick_btn_act, bi, 0);
        bx0 += btnW[bi] + gapB;
      }
      return;
    }

    /* 4b) Primary Action Sheet (sheetView == 0) */
    char sTitle[160] = "", sSub[192] = "", opt0Buf[128] = "";
    const char *opts[5];
    int nOpts = 4, dangerIdx = 1;
    if (H.sheetFromCw && H.sheetItem >= 0 && H.sheetItem < H.cw.n) {
      const Item *ci = &H.cw.items[H.sheetItem];
      snprintf(sTitle, sizeof sTitle, "%s", ci->name);
      float pct = traktrows_playback_progress(ci->id, ci->videoId[0] ? ci->videoId : ci->id, NULL);
      if (pct > 0.5f)
        snprintf(sSub, sizeof sSub, "%s  \xc2\xb7  %.0f%%", T("Continue Watching"), pct);
      else
        snprintf(sSub, sizeof sSub, "%s", T("Continue Watching"));
      opts[0] = T("Reset to 00:00 & remove from Continue Watching");
      opts[1] = T("Mark as never watched (clear ALL Trakt history)");
      opts[2] = T("Open title details");
      opts[3] = T("Cancel");
      nOpts = 4;
      dangerIdx = 1;
    } else if (!H.sheetFromCw && H.sheetItem >= 0 && H.sheetItem < H.n) {
      const HistCard *sc = &H.items[H.sheetItem];
      snprintf(sTitle, sizeof sTitle, "%s", sc->title);
      if (H.sheetGrouped && H.pickN > 1) {
        char rng[40], nStr[16];
        fmt_group_range(sc, rng, sizeof rng);
        snprintf(nStr, sizeof nStr, "%d", H.pickN);
        if (sc->isDedup && !(sc->season > 0 && sc->episode > 0)) {
          snprintf(sSub, sizeof sSub, "%d %s", H.pickN, T("watches"));
          snprintf(opt0Buf, sizeof opt0Buf, "%s", T1("Remove all {n} watches from history", "n", nStr));
          opts[1] = T("Choose watches to remove\xe2\x80\xa6");
        } else {
          snprintf(sSub, sizeof sSub, "%s  \xc2\xb7  %d %s", rng, H.pickN,
                   sc->isDedup ? T("episodes watched") : T("consecutive episodes"));
          snprintf(opt0Buf, sizeof opt0Buf, "%s", T1("Remove all {n} episodes in this group", "n", nStr));
          opts[1] = T("Choose episodes from group\xe2\x80\xa6");
        }
        opts[0] = opt0Buf;
        opts[2] = T("Mark as never watched (clear progress & Continue Watching)");
        opts[3] = T("Open title details");
        opts[4] = T("Cancel");
        nOpts = 5;
        dangerIdx = 2;
      } else {
        if (sc->season > 0 && sc->episode > 0)
          snprintf(sSub, sizeof sSub, "S%02dE%02d  \xc2\xb7  %s", sc->season, sc->episode, sc->dateNice);
        else
          snprintf(sSub, sizeof sSub, "%s", sc->dateNice[0] ? sc->dateNice : T("Watched"));
        opts[0] = T("Remove this watch from history");
        opts[1] = T("Mark as never watched (clear progress & Continue Watching)");
        opts[2] = T("Open title details");
        opts[3] = T("Cancel");
        nOpts = 4;
        dangerIdx = 1;
      }
    } else {
      H.sheetOpen = 0;
      return;
    }
    float sw = 740.0f, sh = 148.0f + nOpts * 70.0f, sx = (SB_W - sw) * 0.5f, sy = (SB_H - sh) * 0.5f;
    lglass_shell(sx, sy, sw, sh, 28.0f, RGBA(15, 16, 24, 242), 1.0f);
    text_draw(sTitle, sx + 36.0f, sy + 32.0f, 28, 700, WHITE_A(252), -0.4f, sw - 72.0f, ALIGN_LEFT);
    text_draw(sSub, sx + 36.0f, sy + 72.0f, 17, 500, WHITE_A(158), 0, sw - 72.0f, ALIGN_LEFT);

    float ry = sy + 124.0f;
    for (int i = 0; i < nOpts; i++) {
      int f = (H.sheetIdx == i);
      int isDanger = (i == dangerIdx);
      float rh = 58.0f;
      if (f)
        gfx_rrect(sx + 28.0f, ry, sw - 56.0f, rh, 14.0f, isDanger ? RGB(224, 68, 68) : WHITE_A(248));
      else
        gfx_rrect(sx + 28.0f, ry, sw - 56.0f, rh, 14.0f, WHITE_A(16));
      uint32_t fg = f ? (isDanger ? WHITE_A(255) : RGB(10, 11, 16)) : WHITE_A(230);
      text_draw(opts[i], sx + 48.0f, ry + (rh - text_line_height(19)) * 0.5f, 19, f ? 600 : 500, fg, 0, sw - 96.0f,
                ALIGN_LEFT);
      hit_add(sx + 28.0f, ry, sw - 56.0f, rh, h_sheet_foc, h_sheet_act, i, 0);
      ry += rh + 12.0f;
    }
  }
}

void history_tab_from_bar(void) {
  H.zone = 0;
  H.barIdx = H.filter;
}

Screen historyTabScreen = {
  .enter = enter,
  .leave = leave,
  .key = key,
  .tick = tick,
  .draw = draw,
  .focused = focused,
  .open = open_focused,
};
