/* CUSTOM_FORK: Dedicated History Screen (Apple tvOS Liquid Glass)
   - Full paginated Trakt watch history (movies & episodes with exact watched date/time & SxxExx badges)
   - Local fallback when profile has no Trakt connected
   - Edit History mode (or Hold OK / Action Sheet):
     * Remove single watch entry from Trakt history (POST /sync/history/remove by history_id)
     * Reset title as Never Watched (removes ALL Trakt watches + Trakt playback + Continue Watching + local lib)
   - Sustainable infinite scroll (40 items per page, 350 ms cooldown, viewport-first /poster/large/ loading) */
#include "screens/history_tab.h"
#include "core/app.h"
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
} HistCard;

static struct {
  int filter;    /* 0=All, 1=Movies, 2=Shows */
  int editMode;  /* 1 = Edit History active (clicking a card opens remove/reset sheet) */
  int zone;      /* 0 = control bar, 1 = history grid */
  int barIdx;    /* 0=All, 1=Movies, 2=Shows, 3=Edit toggle, 4=Refresh */
  int idx;

  HistCard *items;
  int n;
  int cap;
  int page;
  int hasMore;
  int loading;
  int usingTrakt;
  Uint32 lastPageMs;
  unsigned reqGen;
  unsigned seenTraktVer;

  /* Action sheet when editing/removing an entry */
  int sheetOpen;
  int sheetIdx;  /* 0=Remove this entry, 1=Reset as Never Watched, 2=Open Details, 3=Cancel */
  int sheetItem;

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

static HistCard *push_card(void) {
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

static void ensure_visible(int snap) {
  if (H.n <= 0) {
    tween_set(&H.gridY, 0);
    return;
  }
  int row = H.idx / HIST_COLS;
  float rowH = 382.0f + 32.0f;
  float want = row > 0 ? row * rowH - 18.0f : 0.0f;
  int totalRows = (H.n + HIST_COLS - 1) / HIST_COLS;
  float visH = SB_H - 468.0f;
  float maxY = totalRows * rowH - visH + 44.0f;
  if (maxY < 0.0f)
    maxY = 0.0f;
  if (want < 0.0f)
    want = 0.0f;
  if (want > maxY)
    want = maxY;
  if (snap)
    tween_set(&H.gridY, want);
  else
    tween_to(&H.gridY, want, 0.26f, GLIDE_EASE);
}

static void load_local_history(void) {
  H.n = 0;
  H.idx = 0;
  H.page = 1;
  H.hasMore = 0;
  H.loading = 0;
  H.usingTrakt = 0;
  tween_set(&H.gridY, 0);

  const cJSON *lib = store_node("lib"), *entry;
  if (!cJSON_IsObject(lib))
    return;
  cJSON_ArrayForEach(entry, lib) {
    if (!cJSON_IsObject(entry))
      continue;
    const cJSON *st = js_obj(entry, "state");
    const char *lw = js_str(st, "lastWatched", "");
    int tw = (int)js_num(st, "timesWatched", 0);
    double to = js_num(st, "timeOffset", 0);
    if (!*lw && tw <= 0 && to <= 0)
      continue;
    const char *tp = js_str(entry, "type", "movie");
    int isSer = !strcmp(tp, "series");
    if (H.filter == HF_MOVIES && isSer)
      continue;
    if (H.filter == HF_SHOWS && !isSer)
      continue;
    const char *id = js_str(entry, "_id", entry->string ? entry->string : "");
    if (!*id)
      continue;
    HistCard *c = push_card();
    if (!c)
      break;
    snprintf(c->imdb, sizeof c->imdb, "%s", id);
    snprintf(c->type, sizeof c->type, "%s", isSer ? "series" : "movie");
    snprintf(c->title, sizeof c->title, "%s", js_str(entry, "name", id));
    snprintf(c->watchedAt, sizeof c->watchedAt, "%s", lw);
    fmt_date_nice(lw, c->dateNice, sizeof c->dateNice);
    const char *po = js_str(entry, "poster", "");
    if (*po)
      snprintf(c->poster, sizeof c->poster, "%s", po);
    else if (!strncmp(id, "tt", 2))
      snprintf(c->poster, sizeof c->poster, "https://images.metahub.space/poster/large/%s/img", id);
    if (!strncmp(id, "tt", 2)) {
      snprintf(c->backdrop, sizeof c->backdrop, "https://images.metahub.space/background/medium/%s/img", id);
      snprintf(c->logo, sizeof c->logo, "https://images.metahub.space/logo/medium/%s/img", id);
    }
  }
}

static void load_page(int page);

static void on_trakt_hist(TraktHistItem *items, int n, int hasMore, void *ud) {
  unsigned gen = (unsigned)(uintptr_t)ud;
  if (gen != H.reqGen) {
    free(items);
    return;
  }
  H.loading = 0;
  H.hasMore = hasMore;
  for (int i = 0; i < n; i++) {
    const TraktHistItem *src = &items[i];
    if (!src->imdb[0])
      continue;
    HistCard *c = push_card();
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
}

static void load_page(int page) {
  if (!traktrows_available()) {
    load_local_history();
    return;
  }
  Uint32 now = SDL_GetTicks();
  if (page > 1 && H.lastPageMs && now - H.lastPageMs < HIST_COOLDOWN_MS)
    return;
  H.lastPageMs = now | 1;
  H.usingTrakt = 1;
  if (page <= 1) {
    H.reqGen++;
    H.n = 0;
    H.idx = 0;
    H.page = 1;
    H.hasMore = 1;
    tween_set(&H.gridY, 0);
  } else {
    H.page = page;
  }
  H.loading = 1;
  H.seenTraktVer = traktrows_watched_version();
  const char *flt = H.filter == HF_MOVIES ? "movies" : H.filter == HF_SHOWS ? "shows" : "";
  traktrows_fetch_history(flt, H.page, HIST_PAGE_SIZE, on_trakt_hist, (void *)(uintptr_t)H.reqGen);
}

static void open_detail_for(int idx) {
  if (idx < 0 || idx >= H.n)
    return;
  const HistCard *c = &H.items[idx];
  DetailParams dp;
  memset(&dp, 0, sizeof dp);
  snprintf(dp.it.id, sizeof dp.it.id, "%s", c->imdb);
  snprintf(dp.it.type, sizeof dp.it.type, "%s", c->type);
  snprintf(dp.it.name, sizeof dp.it.name, "%s", c->title);
  if (c->year > 0)
    snprintf(dp.it.metaLine, sizeof dp.it.metaLine, "%d", c->year);
  snprintf(dp.it.poster, sizeof dp.it.poster, "%s", c->poster);
  snprintf(dp.it.background, sizeof dp.it.background, "%s", c->backdrop[0] ? c->backdrop : c->poster);
  snprintf(dp.it.logo, sizeof dp.it.logo, "%s", c->logo);
  if (!strcmp(c->type, "series") && c->season > 0 && c->episode > 0)
    snprintf(dp.it.videoId, sizeof dp.it.videoId, "%s:%d:%d", c->imdb, c->season, c->episode);
  app_go(SCR_DETAIL, &dp, 0);
}

static void on_edit_done(int ok, void *ud) {
  int kind = (int)(intptr_t)ud;
  if (ok) {
    toast(kind == 1 ? T("Removed from watch history!") : T("Title reset as unwatched!"), 2400, NULL);
    app_cw_stale();
    load_page(1);
  } else {
    toast(T("Trakt request failed"), 2600, NULL);
  }
}

static void execute_sheet_action(void) {
  int i = H.sheetItem;
  H.sheetOpen = 0;
  if (i < 0 || i >= H.n)
    return;
  const HistCard *c = &H.items[i];
  if (H.sheetIdx == 0) {
    /* Remove this specific watch play from history */
    if (H.usingTrakt && c->histId > 0) {
      traktrows_remove_history_entry(c->histId, on_edit_done, (void *)(intptr_t)1);
      /* Optimistic immediate removal from list */
      if (i + 1 < H.n)
        memmove(&H.items[i], &H.items[i + 1], (size_t)(H.n - i - 1) * sizeof(HistCard));
      H.n--;
      if (H.idx >= H.n && H.n > 0)
        H.idx = H.n - 1;
    } else {
      cJSON *lit = lib_get(c->imdb);
      if (lit) {
        lib_set_movie_watched(lit, 0);
        cJSON *st = cJSON_GetObjectItem(lit, "state");
        if (st) {
          cJSON_DeleteItemFromObject(st, "watched");
          cJSON_DeleteItemFromObject(st, "video_id");
          cJSON_ReplaceItemInObject(st, "timeOffset", cJSON_CreateNumber(0));
          cJSON_ReplaceItemInObject(st, "timesWatched", cJSON_CreateNumber(0));
          cJSON_ReplaceItemInObject(st, "flaggedWatched", cJSON_CreateNumber(0));
        }
        lib_save(lit);
      }
      load_page(1);
      toast(T("Removed from watch history!"), 2400, NULL);
    }
    sound_play(SND_TOGGLE);
  } else if (H.sheetIdx == 1) {
    /* Full reset: Never Watched + clear playback & Continue Watching */
    char vid[48] = "";
    if (!strcmp(c->type, "series") && c->season > 0 && c->episode > 0)
      snprintf(vid, sizeof vid, "%s:%d:%d", c->imdb, c->season, c->episode);
    if (H.usingTrakt) {
      traktrows_reset_title_history(c->type, c->imdb, NULL, on_edit_done, (void *)(intptr_t)2);
    } else {
      cJSON *lit = lib_get(c->imdb);
      if (lit) {
        lib_set_movie_watched(lit, 0);
        cJSON *st = cJSON_GetObjectItem(lit, "state");
        if (st) {
          cJSON_DeleteItemFromObject(st, "watched");
          cJSON_DeleteItemFromObject(st, "video_id");
          cJSON_ReplaceItemInObject(st, "timeOffset", cJSON_CreateNumber(0));
          cJSON_ReplaceItemInObject(st, "timesWatched", cJSON_CreateNumber(0));
          cJSON_ReplaceItemInObject(st, "flaggedWatched", cJSON_CreateNumber(0));
        }
        lib_save(lit);
      }
      lib_cw_remove(c->imdb);
      app_cw_stale();
      load_page(1);
      toast(T("Title reset as unwatched!"), 2400, NULL);
    }
    sound_play(SND_TOGGLE);
  } else if (H.sheetIdx == 2) {
    open_detail_for(i);
  }
}

static void open_edit_sheet(int idx) {
  if (idx < 0 || idx >= H.n)
    return;
  H.sheetOpen = 1;
  H.sheetIdx = 0;
  H.sheetItem = idx;
  sound_play(SND_TOGGLE);
}

static void enter(const void *params) {
  (void)params;
  H.sheetOpen = 0;
  int hasT = traktrows_available();
  if (H.n == 0 || hasT != H.usingTrakt || H.seenTraktVer != traktrows_watched_version())
    load_page(1);
}

static void leave(void) {
  H.sheetOpen = 0;
}

static int key(int k) {
  if (H.sheetOpen) {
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
    if (k == K_DOWN && H.sheetIdx < 3) {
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

  if (H.zone == 0) { /* Control bar: All | Movies | Shows | Edit History | Refresh */
    if (k == K_UP || k == K_BACK) {
      topNav.idx = NAV_HISTORY;
      topnav_focus();
      sound_focus();
      return 1;
    }
    if (k == K_DOWN && H.n > 0) {
      H.zone = 1;
      sound_focus();
      return 1;
    }
    if (k == K_LEFT && H.barIdx > 0) {
      H.barIdx--;
      if (H.barIdx < 3 && H.filter != H.barIdx) {
        H.filter = H.barIdx;
        load_page(1);
      }
      sound_focus();
      return 1;
    }
    if (k == K_RIGHT && H.barIdx < 5) {
      H.barIdx++;
      if (H.barIdx < 3 && H.filter != H.barIdx) {
        H.filter = H.barIdx;
        load_page(1);
      }
      sound_focus();
      return 1;
    }
    if (k == K_OK) {
      if (H.barIdx < 3) {
        if (H.filter != H.barIdx) {
          H.filter = H.barIdx;
          load_page(1);
        } else if (H.n > 0) {
          H.zone = 1;
        }
        sound_play(SND_TOGGLE);
      } else if (H.barIdx == 3) {
        sound_play(SND_TOGGLE);
        traktrows_sync_and_reconcile_now();
        load_page(1);
      } else if (H.barIdx == 4) {
        H.editMode = !H.editMode;
        sound_play(SND_TOGGLE);
        toast(H.editMode ? T("Edit mode on — press OK on any title to remove or reset")
                         : T("Edit mode off"),
              2600, NULL);
        if (H.editMode && H.n > 0)
          H.zone = 1;
      } else if (H.barIdx == 5) {
        sound_play(SND_TOGGLE);
        load_page(1);
      }
      return 1;
    }
    return 0;
  }

  /* Grid zone (H.zone == 1) */
  if (H.n <= 0) {
    H.zone = 0;
    return 1;
  }
  int r = H.idx / HIST_COLS, c = H.idx % HIST_COLS;
  if (k == K_LEFT && c > 0) {
    H.idx--;
    orbs_push(&H.orbs, ORB_LEFT, 0.24f);
    sound_focus();
    return 1;
  }
  if (k == K_RIGHT && c + 1 < HIST_COLS && H.idx + 1 < H.n) {
    H.idx++;
    orbs_push(&H.orbs, ORB_RIGHT, 0.24f);
    sound_focus();
    return 1;
  }
  if (k == K_UP) {
    if (r == 0) {
      H.zone = 0;
      H.barIdx = H.filter;
    } else {
      H.idx -= HIST_COLS;
      ensure_visible(0);
    }
    sound_focus();
    return 1;
  }
  if (k == K_DOWN) {
    if (H.idx + HIST_COLS < H.n) {
      H.idx += HIST_COLS;
      ensure_visible(0);
      sound_focus();
    } else if (H.idx < H.n - 1) {
      H.idx = H.n - 1;
      ensure_visible(0);
      sound_focus();
    }
    int totalRows = (H.n + HIST_COLS - 1) / HIST_COLS;
    if (H.usingTrakt && H.hasMore && !H.loading && H.n < HIST_MAX_ITEMS && (H.idx / HIST_COLS) >= totalRows - 2)
      load_page(H.page + 1);
    return 1;
  }
  if (k == K_OK) {
    if (H.editMode)
      open_edit_sheet(H.idx);
    else
      open_detail_for(H.idx);
    return 1;
  }
  if (k == K_BACK) {
    if (H.editMode) {
      H.editMode = 0;
      sound_play(SND_TOGGLE);
      return 1;
    }
    H.zone = 0;
    H.barIdx = H.filter;
    sound_focus();
    return 1;
  }
  return 0;
}

static int menu(void) {
  if (H.zone == 1 && H.idx >= 0 && H.idx < H.n && !H.sheetOpen) {
    open_edit_sheet(H.idx);
    return 1;
  }
  return 0;
}

static void tick(float dt) {
  if (dt > 0.05f)
    dt = 0.05f;
  tween_tick(&H.gridY, dt);
  pill_tick(&H.filtPill, dt);
  orbs_step(&H.orbs, dt, 0, 1.15f, 2.8f);
  if (H.usingTrakt && H.hasMore && !H.loading && H.n > 0 && H.n < HIST_MAX_ITEMS) {
    int totalRows = (H.n + HIST_COLS - 1) / HIST_COLS;
    if ((H.idx / HIST_COLS) >= totalRows - 2 && SDL_GetTicks() - H.lastPageMs >= HIST_COOLDOWN_MS)
      load_page(H.page + 1);
  }
}

static void h_bar_foc(int i, int b) { (void)b; topnav_leave(); H.zone = 0; H.barIdx = i; }
static void h_bar_act(int i, int b) { (void)b; topnav_leave(); H.zone = 0; H.barIdx = i; key(K_OK); }
static void h_card_foc(int i, int b) { (void)b; topnav_leave(); H.zone = 1; H.idx = i; ensure_visible(0); }
static void h_card_act(int i, int b) { (void)b; topnav_leave(); H.zone = 1; H.idx = i; key(K_OK); }
static void h_sheet_foc(int i, int b) { (void)b; H.sheetIdx = i; }
static void h_sheet_act(int i, int b) { (void)b; H.sheetIdx = i; execute_sheet_action(); }

static void draw(void) {
  gfx_rect(0, 0, SB_W, SB_H, RGB(8, 9, 13));

  /* 1) Hero backdrop of focused history entry */
  const HistCard *fc = (H.idx >= 0 && H.idx < H.n) ? &H.items[H.idx] : NULL;
  if (fc && fc->backdrop[0] && strcmp(fc->backdrop, H.bgCur) != 0) {
    snprintf(H.bgPrev, sizeof H.bgPrev, "%s", H.bgCur);
    snprintf(H.bgCur, sizeof H.bgCur, "%s", fc->backdrop);
    H.bgSwitch = app_now();
  }
  float heroH = 560.0f, boxAsp = SB_W / heroH;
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
  gfx_rrect_v(0, 240.0f, SB_W, heroH - 240.0f + 4.0f, 0, RGBA(8, 9, 13, 0), RGB(8, 9, 13));

  orbs_draw_col(&H.orbs, 0.22f, H.editMode ? RGB(220, 82, 82) : RGB(110, 146, 232),
                H.editMode ? RGB(130, 42, 52) : RGB(70, 92, 168));

  const float padX = 96.0f;
  char eye[160];
  snprintf(eye, sizeof eye, "%s  \xc2\xb7  %s", T("Watch History"),
           H.usingTrakt ? T("Synced with Trakt") : T("Local history"));
  text_draw(eye, padX, 110.0f, 15, 600, WHITE_A(160), 2.0f, 640.0f, ALIGN_LEFT);

  if (fc) {
    text_draw(fc->title, padX, 146.0f, 44, 700, WHITE_A(255), -1.0f, 1120.0f, ALIGN_LEFT);
    char meta[240];
    if (fc->season > 0 && fc->episode > 0)
      snprintf(meta, sizeof meta, "S%02dE%02d%s%s   \xc2\xb7   %s %s", fc->season, fc->episode,
               fc->epTitle[0] ? " · " : "", fc->epTitle, T("Watched on"), fc->dateNice[0] ? fc->dateNice : "-");
    else if (fc->year > 0)
      snprintf(meta, sizeof meta, "%d   \xc2\xb7   %s   \xc2\xb7   %s %s", fc->year,
               T(!strcmp(fc->type, "series") ? "Series" : "Movie"), T("Watched on"),
               fc->dateNice[0] ? fc->dateNice : "-");
    else
      snprintf(meta, sizeof meta, "%s   \xc2\xb7   %s %s",
               T(!strcmp(fc->type, "series") ? "Series" : "Movie"), T("Watched on"),
               fc->dateNice[0] ? fc->dateNice : "-");
    text_draw(meta, padX, 206.0f, 20, 500, WHITE_A(205), -0.1f, 1120.0f, ALIGN_LEFT);
    const char *hint = H.editMode ? T("Edit mode active — press OK on any title to remove or reset as unwatched")
                                  : T("Press OK for details  ·  Hold OK or toggle Edit History to remove from Trakt");
    text_draw(hint, padX, 244.0f, 18, 400, H.editMode ? RGB(255, 168, 168) : WHITE_A(148), 0, 1080.0f, ALIGN_LEFT);
  } else {
    text_draw(T("Watch History"), padX, 148.0f, 46, 700, WHITE_A(255), -1.0f, 800.0f, ALIGN_LEFT);
    text_draw(H.loading ? T("Loading history\xe2\x80\xa6") : T("No watched titles in history yet"), padX, 212.0f, 21, 400,
              WHITE_A(155), 0, 760.0f, ALIGN_LEFT);
  }

  /* 2) Control bar: [All | Movies | Shows] + [Edit history] + [Refresh] */
  float barY = 344.0f, barH = 48.0f, pad = 5.0f, gap = 4.0f;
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

  /* Right buttons: Sync with Trakt + Edit history + Refresh */
  const char *refLbl = T("Refresh");
  float refW = text_width(refLbl, 18, 600, 0) + 40.0f;
  float refX = SB_W - padX - refW;
  int refF = bFoc && H.barIdx == 5;
  if (refF)
    gfx_rrect(refX, barY, refW, barH, barH * 0.5f, WHITE_A(248));
  else
    lglass_shell(refX, barY, refW, barH, barH * 0.5f, RGBA(14, 15, 22, 165), 0.90f);
  text_draw(refLbl, refX + refW * 0.5f, barY + (barH - text_line_height(18)) * 0.5f, 18, 600,
            refF ? RGB(10, 11, 16) : WHITE_A(225), 0, refW - 14.0f, ALIGN_CENTER);
  hit_add(refX, barY, refW, barH, h_bar_foc, h_bar_act, 5, 0);

  const char *edLbl = H.editMode ? T("Done editing") : T("Edit history");
  float edW = text_width(edLbl, 18, 600, 0) + 44.0f;
  float edX = refX - 12.0f - edW;
  int edF = bFoc && H.barIdx == 4;
  if (edF)
    gfx_rrect(edX, barY, edW, barH, barH * 0.5f, WHITE_A(248));
  else if (H.editMode)
    gfx_rrect(edX, barY, edW, barH, barH * 0.5f, RGBA(210, 58, 58, 220));
  else
    lglass_shell(edX, barY, edW, barH, barH * 0.5f, RGBA(14, 15, 22, 165), 0.90f);
  text_draw(edLbl, edX + edW * 0.5f, barY + (barH - text_line_height(18)) * 0.5f, 18, 600,
            edF ? RGB(10, 11, 16) : WHITE_A(242), 0, edW - 14.0f, ALIGN_CENTER);
  hit_add(edX, barY, edW, barH, h_bar_foc, h_bar_act, 4, 0);

  const char *syLbl = T("Sync with Trakt history");
  float syW = text_width(syLbl, 18, 600, 0) + 44.0f;
  float syX = edX - 12.0f - syW;
  int syF = bFoc && H.barIdx == 3;
  if (syF)
    gfx_rrect(syX, barY, syW, barH, barH * 0.5f, WHITE_A(248));
  else
    lglass_shell(syX, barY, syW, barH, barH * 0.5f, RGBA(22, 42, 74, 175), 0.92f);
  text_draw(syLbl, syX + syW * 0.5f, barY + (barH - text_line_height(18)) * 0.5f, 18, 600,
            syF ? RGB(10, 11, 16) : RGB(192, 222, 255), 0, syW - 14.0f, ALIGN_CENTER);
  hit_add(syX, barY, syW, barH, h_bar_foc, h_bar_act, 3, 0);

  /* Hairline divider */
  float divY = 414.0f;
  gfx_rrect_h(padX, divY, (SB_W - padX * 2.0f) * 0.5f, 1.0f, 0, WHITE_A(0), WHITE_A(36));
  gfx_rrect_h(SB_W * 0.5f, divY, (SB_W - padX * 2.0f) * 0.5f, 1.0f, 0, WHITE_A(36), WHITE_A(0));

  /* 3) 6-Column History Poster Shelf */
  float gridTop = 430.0f;
  float cw = 262.0f, ch = 382.0f, cgap = 30.0f, rgap = 32.0f;
  float gridW = HIST_COLS * cw + (HIST_COLS - 1) * cgap;
  float gx0 = (SB_W - gridW) * 0.5f, gy0 = gridTop + 22.0f;

  if (H.n == 0) {
    text_draw(H.loading ? T("Loading history\xe2\x80\xa6") : T("No watched titles in history yet"), SB_W * 0.5f,
              SB_H * 0.70f, 25, 500, WHITE_A(155), 0, 0, ALIGN_CENTER);
    return;
  }

  gfx_clip_push(0, gridTop, SB_W, SB_H - gridTop);
  float scroll = H.gridY.v;
  int firstRow = (int)(scroll / (ch + rgap));
  if (firstRow < 0)
    firstRow = 0;
  int visFirst = firstRow > 0 ? firstRow - 1 : 0;
  int lastRow = firstRow + 2;
  int startI = visFirst * HIST_COLS;
  int endI = (lastRow + 1) * HIST_COLS;
  if (endI > H.n)
    endI = H.n;

  for (int pass = 0; pass < 2; pass++) {
    for (int i = startI; i < endI; i++) {
      int foc = !topNav.active && H.zone == 1 && H.idx == i && !H.sheetOpen;
      if ((pass == 0 && foc) || (pass == 1 && !foc))
        continue;
      int r = i / HIST_COLS, c = i % HIST_COLS;
      float x = gx0 + c * (cw + cgap);
      float y = gy0 + r * (ch + rgap) - scroll;
      if (y + ch < gridTop - 30.0f || y > SB_H + 60.0f)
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
        text_draw_wrapped(it->title, x + 16.0f, y + ch * 0.38f, cw - 32.0f, 4, 19, 600, WHITE_A(195), 0, ALIGN_CENTER,
                          25.0f);
      }
      /* Bottom scrim with Episode badge + watched date */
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
        text_draw("\xc3\x97", x + cw - 24.0f, y + 10.0f + (28.0f - text_line_height(18)) * 0.5f, 18, 700, WHITE_A(255),
                  0, 24.0f, ALIGN_CENTER);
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
      lift_end(lk, x, y, cw, ch, 16.0f);
      if (!H.sheetOpen)
        hit_add(x, y, cw, ch, h_card_foc, h_card_act, i, 0);
    }
  }
  gfx_clip_pop();

  /* 4) Edit Action Sheet (Liquid Glass modal) */
  if (H.sheetOpen && H.sheetItem >= 0 && H.sheetItem < H.n) {
    const HistCard *sc = &H.items[H.sheetItem];
    gfx_rect(0, 0, SB_W, SB_H, BLACK_A(170));
    float sw = 680.0f, sh = 420.0f, sx = (SB_W - sw) * 0.5f, sy = (SB_H - sh) * 0.5f;
    lglass_shell(sx, sy, sw, sh, 28.0f, RGBA(15, 16, 24, 240), 1.0f);
    text_draw(sc->title, sx + 36.0f, sy + 32.0f, 28, 700, WHITE_A(252), -0.4f, sw - 72.0f, ALIGN_LEFT);
    char sub[128];
    if (sc->season > 0 && sc->episode > 0)
      snprintf(sub, sizeof sub, "S%02dE%02d  \xc2\xb7  %s", sc->season, sc->episode, sc->dateNice);
    else
      snprintf(sub, sizeof sub, "%s", sc->dateNice[0] ? sc->dateNice : T("Watched"));
    text_draw(sub, sx + 36.0f, sy + 72.0f, 17, 500, WHITE_A(155), 0, sw - 72.0f, ALIGN_LEFT);

    const char *opts[4] = {
      T("Remove this watch from history"),
      T("Mark as never watched (clear progress & Continue Watching)"),
      T("Open title details"),
      T("Cancel")
    };
    float ry = sy + 126.0f;
    for (int i = 0; i < 4; i++) {
      int f = (H.sheetIdx == i);
      float rh = 58.0f;
      if (f)
        gfx_rrect(sx + 28.0f, ry, sw - 56.0f, rh, 14.0f, i == 1 ? RGB(224, 68, 68) : WHITE_A(248));
      else
        gfx_rrect(sx + 28.0f, ry, sw - 56.0f, rh, 14.0f, WHITE_A(16));
      uint32_t fg = f ? (i == 1 ? WHITE_A(255) : RGB(10, 11, 16)) : WHITE_A(230);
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

Screen historyTabScreen = { enter, leave, key, tick, draw, NULL, NULL, NULL, NULL, NULL, menu, NULL };
