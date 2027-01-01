/* CUSTOM_FORK: Family Recommendations Tab ("Recomendados") — Apple tvOS horizontal carousels grouped by sender
   + Watch Party short-code join button + live Trakt watched/rating badges + 1-click remove */
#include "screens/recs_tab.h"
#include "core/app.h"
#include "core/cloudsync.h"
#include "core/hit.h"
#include "core/i18n.h"
#include "core/json.h"
#include "core/keys.h"
#include "core/net.h"
#include "core/partyapp.h"
#include "core/stprof.h"
#include "core/stremio.h"
#include "core/traktrows.h"
#include "screens/detail.h"
#include "screens/party_ui.h"
#include "ui/gfx.h"
#include "ui/glass.h"
#include "ui/icon.h"
#include "ui/img.h"
#include "ui/orbs.h"
#include "ui/sound.h"
#include "ui/text.h"
#include "ui/widgets.h"
#include <SDL2/SDL.h>
#include <ctype.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define RT_MAX_ITEMS 120
#define RT_MAX_ROWS 6

typedef struct {
  char id[64];
  int fromProfileId;
  char fromName[64];
  char fromAvatar[400];
  char imdb[32];
  char type[16];
  char title[160];
  char year[16];
  char poster[360];
  char backdrop[360];
  char tag[48];
  int seen;
} RecCard;

typedef struct {
  int fromProfileId;
  char fromName[64];
  char fromAvatar[400];
  unsigned color;
  int indices[RT_MAX_ITEMS];
  int count;
  int col;
  Tween scrollX;
} RecRow;

static struct {
  RecCard items[RT_MAX_ITEMS];
  int nItems;
  RecRow rows[RT_MAX_ROWS];
  int nRows;
  int rowIdx;
  int zone;   /* 0 = top action pills (Watch Party code / Reorder / Edit), 1 = carousels */
  int actIdx; /* 0 = Join Watch Party code, 1 = Reorder mode toggle, 2 = Edit mode toggle */
  int editMode;
  int reorderMode;
  int grabbed;
  int sheetOpen;
  int sheetIdx; /* 0 = Remove, 1 = Open details, 2 = Cancel */
  int loading;
  int profId;
  unsigned reqGen;
  unsigned activeReq;
  unsigned lastVer;

  Tween scrollY;
  char bgCur[360], bgPrev[360];
  double bgSwitch;
  Orbs orbs;
} R;

static const RecCard *focused_card(void) {
  if (R.nRows <= 0 || R.rowIdx < 0 || R.rowIdx >= R.nRows)
    return NULL;
  RecRow *rw = &R.rows[R.rowIdx];
  if (rw->count <= 0)
    return NULL;
  int ci = rw->col;
  if (ci < 0)
    ci = 0;
  if (ci >= rw->count)
    ci = rw->count - 1;
  int ii = rw->indices[ci];
  return (ii >= 0 && ii < R.nItems) ? &R.items[ii] : NULL;
}

static void rebuild_rows(void) {
  /* Preserve per-sender focused column & horizontal scroll so deleting a card NEVER flickers or jumps focus! */
  int savedPid[RT_MAX_ROWS], savedCol[RT_MAX_ROWS], nSaved = R.nRows;
  float savedScroll[RT_MAX_ROWS];
  for (int r = 0; r < nSaved; r++) {
    savedPid[r] = R.rows[r].fromProfileId;
    savedCol[r] = R.rows[r].col;
    savedScroll[r] = R.rows[r].scrollX.v;
  }
  R.nRows = 0;
  for (int i = 0; i < R.nItems; i++) {
    RecCard *c = &R.items[i];
    int found = -1;
    for (int r = 0; r < R.nRows; r++) {
      if (R.rows[r].fromProfileId == c->fromProfileId) {
        found = r;
        break;
      }
    }
    if (found < 0) {
      if (R.nRows >= RT_MAX_ROWS)
        continue;
      found = R.nRows++;
      memset(&R.rows[found], 0, sizeof R.rows[found]);
      R.rows[found].fromProfileId = c->fromProfileId;
      snprintf(R.rows[found].fromName, sizeof R.rows[found].fromName, "%s", c->fromName[0] ? c->fromName : "CinePaulo");
      snprintf(R.rows[found].fromAvatar, sizeof R.rows[found].fromAvatar, "%s", c->fromAvatar);
      /* Prefer up-to-date local profile avatar/color if available */
      for (int p = 0; p < sp_count(); p++) {
        NvProfile pf;
        if (sp_get(p, &pf) && pf.index == c->fromProfileId) {
          if (pf.name[0])
            snprintf(R.rows[found].fromName, sizeof R.rows[found].fromName, "%s", pf.name);
          if (pf.avatar[0])
            snprintf(R.rows[found].fromAvatar, sizeof R.rows[found].fromAvatar, "%s", pf.avatar);
          R.rows[found].color = pf.color;
          break;
        }
      }
      float sx = 0.0f;
      for (int s = 0; s < nSaved; s++) {
        if (savedPid[s] == c->fromProfileId) {
          R.rows[found].col = savedCol[s];
          sx = savedScroll[s];
          break;
        }
      }
      tween_set(&R.rows[found].scrollX, sx);
    }
    RecRow *rw = &R.rows[found];
    if (rw->count < RT_MAX_ITEMS)
      rw->indices[rw->count++] = i;
  }
  if (R.rowIdx >= R.nRows)
    R.rowIdx = R.nRows > 0 ? R.nRows - 1 : 0;
  for (int r = 0; r < R.nRows; r++) {
    if (R.rows[r].col >= R.rows[r].count)
      R.rows[r].col = R.rows[r].count > 0 ? R.rows[r].count - 1 : 0;
  }
  if (R.nRows == 0) {
    R.zone = 0;
    R.editMode = 0;
    R.reorderMode = 0;
    R.grabbed = 0;
    R.sheetOpen = 0;
  }
}

static void ensure_scroll(int snap) {
  if (R.nRows <= 0)
    return;
  const float rowH = 428.0f;
  float wantY = R.rowIdx > 0 ? R.rowIdx * rowH - 18.0f : 0.0f;
  float maxY = R.nRows * rowH - (SB_H - 410.0f) + 60.0f;
  if (maxY < 0.0f)
    maxY = 0.0f;
  if (wantY < 0.0f)
    wantY = 0.0f;
  if (wantY > maxY)
    wantY = maxY;
  if (snap)
    tween_set(&R.scrollY, wantY);
  else
    tween_to(&R.scrollY, wantY, 0.26f, GLIDE_EASE);

  RecRow *rw = &R.rows[R.rowIdx];
  const float cw = 236.0f, gap = 28.0f;
  float wantX = rw->col > 1 ? (rw->col - 1) * (cw + gap) : 0.0f;
  float maxX = rw->count * (cw + gap) - (SB_W - 192.0f);
  if (maxX < 0.0f)
    maxX = 0.0f;
  if (wantX > maxX)
    wantX = maxX;
  if (snap)
    tween_set(&rw->scrollX, wantX);
  else
    tween_to(&rw->scrollX, wantX, 0.22f, GLIDE_EASE);
}

static void on_recs_loaded(int st, const unsigned char *body, size_t len, void *ud) {
  (void)len;
  unsigned gen = (unsigned)(uintptr_t)ud;
  if (gen != R.reqGen)
    return;
  R.activeReq = 0;
  R.loading = 0;
  if (st != 200 || !body)
    return;
  cJSON *j = net_json(body);
  if (j && js_bool(j, "ok", 0)) {
    R.lastVer = (unsigned)js_num(j, "version", 0);
    partyapp_clear_unseen_recs();
    const cJSON *arr = js_arr(j, "items");
    R.nItems = 0;
    const cJSON *it;
    cJSON_ArrayForEach(it, arr) {
      if (R.nItems >= RT_MAX_ITEMS)
        break;
      RecCard *c = &R.items[R.nItems];
      memset(c, 0, sizeof *c);
      snprintf(c->id, sizeof c->id, "%s", js_str(it, "id", ""));
      c->fromProfileId = (int)js_num(it, "fromProfileId", 1);
      snprintf(c->fromName, sizeof c->fromName, "%s", js_str(it, "fromName", "CinePaulo"));
      snprintf(c->fromAvatar, sizeof c->fromAvatar, "%s", js_str(it, "fromAvatar", ""));
      snprintf(c->imdb, sizeof c->imdb, "%s", js_str(it, "imdb", ""));
      snprintf(c->type, sizeof c->type, "%s", js_str(it, "type", "movie"));
      snprintf(c->title, sizeof c->title, "%s", js_str(it, "title", ""));
      snprintf(c->year, sizeof c->year, "%s", js_str(it, "year", ""));
      /* CUSTOM_FORK: Auto-prune titles already watched by this profile so Recommended stays clean! */
      {
        Item chk;
        memset(&chk, 0, sizeof chk);
        snprintf(chk.id, sizeof chk.id, "%s", c->imdb);
        snprintf(chk.type, sizeof chk.type, "%s", c->type);
        if (c->imdb[0] && traktrows_effective_item_watched(&chk, lib_item_watched(&chk))) {
          partyapp_remove_rec_by_imdb(c->imdb);
          continue;
        }
      }
      R.nItems++;
      const char *po = js_str(it, "poster", "");
      if (*po)
        snprintf(c->poster, sizeof c->poster, "%s", po);
      else if (c->imdb[0])
        snprintf(c->poster, sizeof c->poster, "https://images.metahub.space/poster/large/%s/img", c->imdb);
      const char *bg = js_str(it, "backdrop", "");
      if (*bg)
        snprintf(c->backdrop, sizeof c->backdrop, "%s", bg);
      else if (c->imdb[0])
        snprintf(c->backdrop, sizeof c->backdrop, "https://images.metahub.space/background/medium/%s/img", c->imdb);
      snprintf(c->tag, sizeof c->tag, "%s", js_str(it, "tag", ""));
      c->seen = js_bool(it, "seen", 1);
    }
    rebuild_rows();
    if (R.nRows > 0)
      R.zone = 1;
    ensure_scroll(1);
  }
  net_json_free(j);
}

static void fetch_recs(void) {
  if (!cloudsync_connected()) {
    R.nItems = 0;
    R.nRows = 0;
    R.loading = 0;
    return;
  }
  int pid = sp_current();
  if (pid <= 0)
    pid = 1;
  R.profId = pid;
  char base[320], url[440], tok[256], hdr[384];
  cloudsync_base_url(base, sizeof base);
  if (!cloudsync_auth_token(tok, sizeof tok))
    return;
  snprintf(url, sizeof url, "%s/api/profile/%d/recs?markSeen=1", base, pid);
  snprintf(hdr, sizeof hdr, "Authorization: Bearer %s", tok);
  if (R.activeReq)
    net_cancel_queued(R.activeReq);
  R.reqGen++;
  R.loading = 1;
  R.activeReq = net_get_hdr(url, hdr, on_recs_loaded, (void *)(uintptr_t)R.reqGen);
}

static void delete_focused_rec(void) {
  const RecCard *fc = focused_card();
  if (!fc || !fc->id[0])
    return;
  char delId[64];
  snprintf(delId, sizeof delId, "%s", fc->id);
  /* Sync removal across BOTH Worker D1 and local partyapp Home cache immediately */
  partyapp_remove_rec_by_id(delId);
  partyapp_mark_recs_seen();

  int k = 0;
  for (int i = 0; i < R.nItems; i++)
    if (strcmp(R.items[i].id, delId) != 0)
      R.items[k++] = R.items[i];
  R.nItems = k;
  rebuild_rows();
  if (R.nItems == 0) {
    /* Clear hero backdrop immediately when the last recommendation is removed! */
    R.bgCur[0] = 0;
    R.bgPrev[0] = 0;
    R.actIdx = 0;
    R.zone = 0;
    R.editMode = 0;
  }
  R.sheetOpen = 0;
  ensure_scroll(0);
  sound_play(SND_TOGGLE);
  toast(T("Recommendation removed"), 2200, NULL);
}

void recs_tab_remove_focused(void) {
  delete_focused_rec();
}

static void open_card(const RecCard *c) {
  if (!c || !c->imdb[0])
    return;
  DetailParams dp;
  memset(&dp, 0, sizeof dp);
  snprintf(dp.it.id, sizeof dp.it.id, "%s", c->imdb);
  snprintf(dp.it.type, sizeof dp.it.type, "%s", c->type[0] ? c->type : "movie");
  snprintf(dp.it.name, sizeof dp.it.name, "%s", c->title);
  snprintf(dp.it.metaLine, sizeof dp.it.metaLine, "%s", c->year);
  snprintf(dp.it.poster, sizeof dp.it.poster, "%s", c->poster);
  snprintf(dp.it.background, sizeof dp.it.background, "%s", c->backdrop[0] ? c->backdrop : c->poster);
  snprintf(dp.it.logo, sizeof dp.it.logo, "https://images.metahub.space/logo/medium/%s/img", c->imdb);
  app_go(SCR_DETAIL, &dp, 0);
}

static void enter(const void *p) {
  (void)p;
  if (sp_current() != R.profId || R.nItems == 0 || partyapp_unseen_recs() > 0 ||
      partyapp_recs_version() != R.lastVer) {
    fetch_recs();
  }
  R.zone = R.nRows > 0 ? 1 : 0;
}

static void leave(void) {
  if (R.activeReq) {
    net_cancel_queued(R.activeReq);
    R.activeReq = 0;
  }
}

static void commit_recs_order(void) {
  if (R.nItems <= 1)
    return;
  const char *ids[RT_MAX_ITEMS];
  for (int i = 0; i < R.nItems; i++)
    ids[i] = R.items[i].id;
  partyapp_reorder_recs(ids, R.nItems);
  app_refresh_boards();
}

static void toggle_reorder_mode(void) {
  if (R.nRows <= 0) {
    R.reorderMode = 0;
    R.grabbed = 0;
    return;
  }
  R.reorderMode = !R.reorderMode;
  R.grabbed = 0;
  R.editMode = 0;
  R.sheetOpen = 0;
  sound_play(SND_TOGGLE);
  if (R.reorderMode)
    R.zone = 1;
}

static void toggle_edit_mode(void) {
  if (R.nRows <= 0) {
    R.editMode = 0;
    return;
  }
  R.editMode = !R.editMode;
  R.reorderMode = 0;
  R.grabbed = 0;
  R.sheetOpen = 0;
  sound_play(SND_TOGGLE);
  if (R.editMode)
    R.zone = 1;
}

static void h_sheet_foc(int i, int b) { (void)b; R.sheetIdx = i; }
static void h_sheet_act(int i, int b) {
  (void)b;
  R.sheetIdx = i;
  if (i == 0) {
    delete_focused_rec();
  } else if (i == 1) {
    R.sheetOpen = 0;
    open_card(focused_card());
  } else {
    R.sheetOpen = 0;
    sound_focus();
  }
}

static int key(int k) {
  if (R.sheetOpen) {
    if (k == K_UP && R.sheetIdx > 0) {
      R.sheetIdx--;
      sound_focus();
      return 1;
    }
    if (k == K_DOWN && R.sheetIdx < 2) {
      R.sheetIdx++;
      sound_focus();
      return 1;
    }
    if (k == K_OK) {
      h_sheet_act(R.sheetIdx, 0);
      return 1;
    }
    if (k == K_BACK) {
      R.sheetOpen = 0;
      sound_focus();
      return 1;
    }
    return 1;
  }
  if (R.zone == 0) {
    int nAct = R.nRows > 0 ? 3 : 1;
    if (k == K_LEFT && R.actIdx > 0) {
      R.actIdx--;
      sound_focus();
      return 1;
    }
    if (k == K_RIGHT && R.actIdx + 1 < nAct) {
      R.actIdx++;
      sound_focus();
      return 1;
    }
    if (k == K_UP) {
      topnav_focus();
      return 1;
    }
    if (k == K_DOWN && R.nRows > 0) {
      R.zone = 1;
      sound_focus();
      return 1;
    }
    if (k == K_OK) {
      if (R.actIdx == 0)
        party_ui_show_join_code();
      else if (R.actIdx == 1)
        toggle_reorder_mode();
      else
        toggle_edit_mode();
      return 1;
    }
    if (k == K_BACK && (R.editMode || R.reorderMode)) {
      R.editMode = 0;
      R.reorderMode = 0;
      R.grabbed = 0;
      sound_focus();
      return 1;
    }
    return 0;
  }

  /* Carousels (R.zone == 1) */
  if (R.nRows <= 0) {
    R.zone = 0;
    return 1;
  }
  RecRow *rw = &R.rows[R.rowIdx];
  if (R.reorderMode && R.grabbed) {
    if (k == K_LEFT && rw->col > 0) {
      int a = rw->indices[rw->col];
      int b = rw->indices[rw->col - 1];
      RecCard tmp = R.items[a];
      R.items[a] = R.items[b];
      R.items[b] = tmp;
      rw->col--;
      ensure_scroll(0);
      sound_focus();
      return 1;
    }
    if (k == K_RIGHT && rw->col + 1 < rw->count) {
      int a = rw->indices[rw->col];
      int b = rw->indices[rw->col + 1];
      RecCard tmp = R.items[a];
      R.items[a] = R.items[b];
      R.items[b] = tmp;
      rw->col++;
      ensure_scroll(0);
      sound_focus();
      return 1;
    }
    if (k == K_OK || k == K_BACK) {
      R.grabbed = 0;
      commit_recs_order();
      sound_play(SND_TOGGLE);
      toast(T("Order saved"), 1800, NULL);
      return 1;
    }
    return 1;
  }
  if (k == K_LEFT && rw->col > 0) {
    rw->col--;
    ensure_scroll(0);
    sound_focus();
    return 1;
  }
  if (k == K_RIGHT && rw->col + 1 < rw->count) {
    rw->col++;
    ensure_scroll(0);
    sound_focus();
    return 1;
  }
  if (k == K_UP) {
    if (R.rowIdx > 0) {
      R.rowIdx--;
      ensure_scroll(0);
    } else {
      R.zone = 0;
      R.actIdx = R.reorderMode ? 1 : (R.editMode ? 2 : 0);
    }
    sound_focus();
    return 1;
  }
  if (k == K_DOWN && R.rowIdx + 1 < R.nRows) {
    R.rowIdx++;
    ensure_scroll(0);
    sound_focus();
    return 1;
  }
  if (k == K_OK) {
    if (R.reorderMode && focused_card()) {
      if (rw->count > 1) {
        R.grabbed = 1;
        sound_play(SND_TOGGLE);
      } else {
        toast(T("Only one item in this row"), 2000, NULL);
      }
    } else if (R.editMode && focused_card()) {
      R.sheetOpen = 1;
      R.sheetIdx = 0;
      sound_focus();
    } else {
      open_card(focused_card());
    }
    return 1;
  }
  if (k == K_BACK) {
    if (R.reorderMode) {
      R.reorderMode = 0;
      R.grabbed = 0;
      sound_focus();
    } else if (R.editMode) {
      R.editMode = 0;
      sound_focus();
    } else {
      topnav_focus();
    }
    return 1;
  }
  return 0;
}

static void tick(float dt) {
  if (dt > 0.05f)
    dt = 0.05f;
  tween_tick(&R.scrollY, dt);
  for (int r = 0; r < R.nRows; r++)
    tween_tick(&R.rows[r].scrollX, dt);
  orbs_step(&R.orbs, dt, 0, 1.1f, 2.6f);
}

static void h_act_foc(int i, int b) { (void)b; topnav_leave(); R.zone = 0; R.actIdx = i; }
static void h_act_go(int i, int b) {
  (void)b;
  topnav_leave();
  R.zone = 0;
  R.actIdx = i;
  if (i == 0)
    party_ui_show_join_code();
  else if (i == 1)
    toggle_reorder_mode();
  else
    toggle_edit_mode();
}
static void h_card_foc(int r, int c) {
  if (R.reorderMode && R.grabbed)
    return;
  topnav_leave();
  R.zone = 1;
  R.rowIdx = r;
  R.rows[r].col = c;
  ensure_scroll(0);
}
static void h_card_act(int r, int c) {
  topnav_leave();
  R.zone = 1;
  R.rowIdx = r;
  R.rows[r].col = c;
  if (R.reorderMode && focused_card()) {
    if (R.grabbed) {
      R.grabbed = 0;
      commit_recs_order();
      toast(T("Order saved"), 1800, NULL);
    } else if (R.rows[r].count > 1) {
      R.grabbed = 1;
    }
    sound_play(SND_TOGGLE);
  } else if (R.editMode && focused_card()) {
    R.sheetOpen = 1;
    R.sheetIdx = 0;
    sound_focus();
  } else {
    open_card(focused_card());
  }
}

static void draw(void) {
  gfx_rect(0, 0, SB_W, SB_H, RGB(8, 9, 13));
  const RecCard *fc = focused_card();

  /* 1) Hero backdrop (cleared immediately when no recommendations remain!) */
  if (!fc) {
    R.bgCur[0] = 0;
    R.bgPrev[0] = 0;
  } else if (fc->backdrop[0] && strcmp(fc->backdrop, R.bgCur) != 0) {
    snprintf(R.bgPrev, sizeof R.bgPrev, "%s", R.bgCur);
    snprintf(R.bgCur, sizeof R.bgCur, "%s", fc->backdrop);
    R.bgSwitch = app_now();
  }
  float heroH = 540.0f, boxAsp = SB_W / heroH;
  if (fc) {
    float k = clampf((float)((app_now() - R.bgSwitch) / 0.45), 0.0f, 1.0f);
    float curAsp = 0.0f, prevAsp = 0.0f;
    GLuint curTex = R.bgCur[0] ? img_get(R.bgCur, 1280, 720, &curAsp) : 0;
    if (k < 1.0f && R.bgPrev[0]) {
      GLuint prevTex = img_get(R.bgPrev, 1280, 720, &prevAsp);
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
      gfx_image(curTex, 0, 0, SB_W, heroH, 0, WHITE_A((int)(205.0f * ka)), u0, v0, u1, v1);
    }
  }
  gfx_rrect_h(0, 0, SB_W * 0.65f, heroH, 0, RGBA(8, 9, 13, 240), RGBA(8, 9, 13, 0));
  gfx_rrect_v(0, 0, SB_W, 135.0f, 0, RGBA(8, 9, 13, 185), RGBA(8, 9, 13, 0));
  gfx_rrect_v(0, 220.0f, SB_W, heroH - 220.0f + 4.0f, 0, RGBA(8, 9, 13, 0), RGB(8, 9, 13));
  orbs_draw_col(&R.orbs, 0.22f, RGB(114, 152, 238), RGB(178, 108, 228));

  const float padX = 96.0f;

  /* 2) Hero Typography & Top-Right Action Pills */
  if (fc) {
    char eye[160];
    if (fc->tag[0])
      snprintf(eye, sizeof eye, "%s %s  \xc2\xb7  %s", T("Recommended by"), fc->fromName, T(fc->tag));
    else
      snprintf(eye, sizeof eye, "%s %s", T("Recommended by"), fc->fromName);
    text_draw(eye, padX, 114.0f, 16, 700, RGB(142, 204, 255), 1.4f, 920.0f, ALIGN_LEFT);
    text_draw(fc->title, padX, 148.0f, 46, 700, WHITE_A(252), -1.0f, 1020.0f, ALIGN_LEFT);
    char meta[160];
    snprintf(meta, sizeof meta, "%s   \xc2\xb7   %s", fc->year[0] ? fc->year : "-",
             T(!strcmp(fc->type, "series") ? "Series" : "Movie"));
    text_draw(meta, padX, 212.0f, 20, 500, WHITE_A(190), 0, 800.0f, ALIGN_LEFT);
    const char *hint = R.reorderMode
                           ? (R.grabbed ? T("Moving item: use arrows to reposition, OK to place")
                                        : T("Reorder mode: press OK to grab, arrows to move"))
                           : (R.editMode ? T("Edit mode: select a title and press OK to remove")
                                         : T("OK opens details  \xc2\xb7  Hold OK opens menu"));
    uint32_t hCol = R.reorderMode ? RGB(142, 204, 255) : (R.editMode ? RGB(251, 113, 133) : WHITE_A(120));
    text_draw(hint, padX, 244.0f, 14, 600, hCol, 0.2f, 900.0f, ALIGN_LEFT);
  } else {
    text_draw(T("Recommended for you"), padX, 138.0f, 44, 700, WHITE_A(252), -1.0f, 900.0f, ALIGN_LEFT);
    text_draw(T("Titles recommended by family profiles appear here"), padX, 204.0f, 20, 400, WHITE_A(155), 0, 900.0f,
              ALIGN_LEFT);
  }

  /* Compact Liquid Glass action pills on top-right: Watch Party code + Reorder + Edit mode */
  float ay = 132.0f, ah = 46.0f;
  const char *p0 = T("Watch Party code");
  const char *p1 = R.reorderMode ? T("Done reordering") : T("Reorder");
  const char *p2 = R.editMode ? T("Done editing") : T("Edit recommendations");
  float w0 = text_width(p0, 17, 700, 0) + 40.0f;
  float w1 = R.nRows > 0 ? text_width(p1, 17, 700, 0) + 38.0f : 0.0f;
  float w2 = R.nRows > 0 ? text_width(p2, 17, 700, 0) + 38.0f : 0.0f;
  float x2 = SB_W - padX - w2;
  float x1 = x2 - 12.0f - w1;
  float x0 = R.nRows > 0 ? (x1 - 12.0f - w0) : (SB_W - padX - w0);

  int f0 = !topNav.active && !R.sheetOpen && R.zone == 0 && R.actIdx == 0;
  gfx_rrect(x0, ay, w0, ah, ah * 0.5f, f0 ? WHITE_A(248) : RGBA(20, 22, 32, 195));
  if (!f0)
    gfx_ring(x0, ay, w0, ah, ah * 0.5f, 1.0f, WHITE_A(48));
  text_draw(p0, x0 + w0 * 0.5f, ay + (ah - text_line_height(17)) * 0.5f, 17, 700, f0 ? RGB(10, 11, 16) : WHITE_A(238),
            0, w0 - 14.0f, ALIGN_CENTER);
  hit_add(x0, ay, w0, ah, h_act_foc, h_act_go, 0, 0);

  if (R.nRows > 0) {
    int f1 = !topNav.active && !R.sheetOpen && R.zone == 0 && R.actIdx == 1;
    uint32_t bg1 = f1 ? (R.reorderMode ? acc_a(0.95f) : WHITE_A(248))
                      : R.reorderMode ? acc_a(0.45f) : RGBA(20, 22, 32, 195);
    gfx_rrect(x1, ay, w1, ah, ah * 0.5f, bg1);
    if (!f1)
      gfx_ring(x1, ay, w1, ah, ah * 0.5f, 1.0f, R.reorderMode ? acc_a(0.85f) : WHITE_A(40));
    text_draw(p1, x1 + w1 * 0.5f, ay + (ah - text_line_height(17)) * 0.5f, 17, 700,
              (f1 && !R.reorderMode) ? RGB(10, 11, 16) : WHITE_A(248), 0, w1 - 14.0f, ALIGN_CENTER);
    hit_add(x1, ay, w1, ah, h_act_foc, h_act_go, 1, 0);

    int f2 = !topNav.active && !R.sheetOpen && R.zone == 0 && R.actIdx == 2;
    uint32_t bg2 = f2 ? (R.editMode ? RGB(236, 72, 86) : WHITE_A(248))
                      : R.editMode ? RGBA(224, 62, 74, 190) : RGBA(20, 22, 32, 195);
    gfx_rrect(x2, ay, w2, ah, ah * 0.5f, bg2);
    if (!f2)
      gfx_ring(x2, ay, w2, ah, ah * 0.5f, 1.0f, R.editMode ? RGBA(255, 168, 176, 120) : WHITE_A(40));
    text_draw(p2, x2 + w2 * 0.5f, ay + (ah - text_line_height(17)) * 0.5f, 17, 700,
              (f2 && !R.editMode) ? RGB(10, 11, 16) : WHITE_A(248), 0, w2 - 14.0f, ALIGN_CENTER);
    hit_add(x2, ay, w2, ah, h_act_foc, h_act_go, 2, 0);
  }

  /* 3) Carousels per Sender */
  float shelfTop = 278.0f;
  if (R.nRows == 0) {
    const char *msg = R.loading ? T("Loading recommendations…")
                      : !cloudsync_connected()
                          ? T("Connect Cloud Sync to receive recommendations from family profiles")
                          : T("No recommendations yet — hold OK on any movie or series to recommend it!");
    text_draw(msg, SB_W * 0.5f, SB_H * 0.62f, 23, 500, WHITE_A(155), 0, 1100.0f, ALIGN_CENTER);
    return;
  }

  gfx_clip_push(0, shelfTop, SB_W, SB_H - shelfTop);
  const float rowH = 428.0f, cw = 236.0f, ch = 344.0f, gap = 28.0f;
  for (int r = 0; r < R.nRows; r++) {
    RecRow *rw = &R.rows[r];
    float ry = shelfTop + 16.0f + r * rowH - R.scrollY.v;
    if (ry + rowH < shelfTop - 40.0f || ry > SB_H + 40.0f)
      continue;

    /* Sender header with circular avatar */
    float avD = 36.0f;
    GLuint avTex = rw->fromAvatar[0] ? img_get_shaped(rw->fromAvatar, (int)avD, (int)avD, avD * 0.5f, 0) : 0;
    if (avTex) {
      gfx_image(avTex, padX, ry, avD, avD, 0, WHITE_A(255), 0, 0, 1, 1);
    } else {
      unsigned col = rw->color ? rw->color : 0x3A78E0;
      gfx_rrect(padX, ry, avD, avD, avD * 0.5f, RGB((col >> 16) & 255, (col >> 8) & 255, col & 255));
      char ini[2] = { (char)toupper((unsigned char)rw->fromName[0]), 0 };
      text_draw(ini, padX + avD * 0.5f, ry + (avD - text_line_height(17)) * 0.5f, 17, 700, WHITE_A(250), 0, avD,
                ALIGN_CENTER);
    }
    gfx_ring(padX, ry, avD, avD, avD * 0.5f, 1.0f, WHITE_A(65));
    char hdr[128];
    snprintf(hdr, sizeof hdr, "%s %s  (%d)", T("Recommended by"), rw->fromName, rw->count);
    text_draw(hdr, padX + avD + 14.0f, ry + (avD - text_line_height(24)) * 0.5f, 24, 700, WHITE_A(242), -0.3f, 800.0f,
              ALIGN_LEFT);

    float cy = ry + avD + 16.0f;
    for (int pass = 0; pass < 2; pass++) {
      for (int c = 0; c < rw->count; c++) {
        int foc = !topNav.active && R.zone == 1 && R.rowIdx == r && rw->col == c;
        if ((pass == 0 && foc) || (pass == 1 && !foc))
          continue;
        float x = padX + c * (cw + gap) - rw->scrollX.v;
        if (x + cw < -40.0f || x > SB_W + 40.0f)
          continue;
        const RecCard *it = &R.items[rw->indices[c]];
        int isGrabbed = foc && R.reorderMode && R.grabbed;
        unsigned long long lk = lift_key(rw, c);
        float lifted = lift_begin_z(lk, foc, 0.0f, x, cy, cw, ch, 16.0f, isGrabbed ? 0.11f : 0.065f);
        GLuint tex = it->poster[0] ? img_get_shaped(it->poster, (int)cw, (int)ch, 16.0f, 1) : 0;
        if (tex) {
          gfx_image(tex, x, cy, cw, ch, 0, WHITE_A(255), 0, 0, 1, 1);
        } else {
          ph_surface(x, cy, cw, ch, 16.0f);
          text_draw_wrapped(it->title, x + cw * 0.5f, cy + ch * 0.40f, cw - 28.0f, 4, 18, 600, WHITE_A(195), 0,
                            ALIGN_CENTER, 24.0f);
        }
        /* Trakt watched & effective rating badges */
        if (it->imdb[0]) {
          Item tmp;
          memset(&tmp, 0, sizeof tmp);
          snprintf(tmp.id, sizeof tmp.id, "%s", it->imdb);
          snprintf(tmp.type, sizeof tmp.type, "%s", it->type);
          int isS = !strcmp(it->type, "series");
          int watched = traktrows_effective_item_watched(&tmp, lib_item_watched(&tmp));
          int rated = traktrows_effective_rating(it->imdb, isS, NULL);
          if (watched) {
            gfx_rrect(x + cw - 36.0f, cy + 10.0f, 26.0f, 26.0f, 13.0f, RGBA(10, 12, 18, 200));
            icon_draw("check", x + cw - 31.0f, cy + 15.0f, 16.0f, RGB(88, 232, 152));
          }
          if (rated > 0)
            card_trakt_star_badge(x, cy, cw, rated, 0);
        }
        /* Optional quick tag pill at bottom-left */
        if (it->tag[0]) {
          const char *tl = T(it->tag);
          float tw = text_width(tl, 13, 700, 0) + 20.0f;
          if (tw > cw - 20.0f)
            tw = cw - 20.0f;
          gfx_rrect(x + 10.0f, cy + ch - 34.0f, tw, 24.0f, 12.0f, RGBA(10, 12, 18, 215));
          gfx_ring(x + 10.0f, cy + ch - 34.0f, tw, 24.0f, 12.0f, 1.0f, WHITE_A(40));
          text_draw(tl, x + 10.0f + tw * 0.5f, cy + ch - 34.0f + (24.0f - text_line_height(13)) * 0.5f, 13, 700,
                    WHITE_A(240), 0, tw - 8.0f, ALIGN_CENTER);
        }
        if (R.editMode) {
          gfx_rrect(x + cw - 36.0f, cy + ch - 36.0f, 26.0f, 26.0f, 13.0f,
                    foc ? RGB(236, 72, 86) : RGBA(224, 62, 74, 210));
          icon_draw("minus", x + cw - 31.0f, cy + ch - 31.0f, 16.0f, WHITE_A(255));
        } else if (R.reorderMode) {
          /* Reorder visual affordance: floating directional arrows when grabbed, crisp badge otherwise */
          if (isGrabbed) {
            if (c > 0) {
              gfx_rrect(x + 8.0f, cy + ch * 0.5f - 18.0f, 32.0f, 36.0f, 16.0f, RGBA(10, 12, 18, 225));
              gfx_ring(x + 8.0f, cy + ch * 0.5f - 18.0f, 32.0f, 36.0f, 16.0f, 1.4f, WHITE_A(210));
              text_draw("\xe2\x97\x80", x + 24.0f, cy + ch * 0.5f - text_line_height(16) * 0.5f, 16, 700, WHITE_A(255), 0,
                        30.0f, ALIGN_CENTER);
            }
            if (c + 1 < rw->count) {
              gfx_rrect(x + cw - 40.0f, cy + ch * 0.5f - 18.0f, 32.0f, 36.0f, 16.0f, RGBA(10, 12, 18, 225));
              gfx_ring(x + cw - 40.0f, cy + ch * 0.5f - 18.0f, 32.0f, 36.0f, 16.0f, 1.4f, WHITE_A(210));
              text_draw("\xe2\x96\xb6", x + cw - 24.0f, cy + ch * 0.5f - text_line_height(16) * 0.5f, 16, 700, WHITE_A(255),
                        0, 30.0f, ALIGN_CENTER);
            }
          } else {
            gfx_rrect(x + cw - 40.0f, cy + ch - 36.0f, 30.0f, 26.0f, 13.0f, RGBA(10, 12, 18, 205));
            text_draw("\xe2\x86\x94", x + cw - 25.0f, cy + ch - 36.0f + (26.0f - text_line_height(15)) * 0.5f, 15, 700,
                      foc ? RGB(142, 204, 255) : WHITE_A(200), 0, 26.0f, ALIGN_CENTER);
          }
        }
        if (lifted > 0.04f) {
          lglass_rim(x, cy, cw, ch, 16.0f, 0.06f * lifted, 0.42f * lifted, 1);
          gfx_ring(x, cy, cw, ch, 16.0f, isGrabbed ? 3.2f : 2.2f,
                   isGrabbed ? RGB(142, 204, 255)
                             : (R.editMode ? RGBA(251, 113, 133, (int)(242.0f * lifted))
                                           : (R.reorderMode ? RGBA(142, 204, 255, (int)(232.0f * lifted))
                                                            : WHITE_A((int)(228.0f * lifted)))));
        } else {
          gfx_ring(x, cy, cw, ch, 16.0f, 1.0f,
                   R.editMode ? RGBA(251, 113, 133, 68) : (R.reorderMode ? RGBA(142, 204, 255, 72) : WHITE_A(20)));
        }
        float hp = foc && !R.editMode && !R.reorderMode && !R.sheetOpen ? app_hold_progress() : 0.0f;
        if (hp > 0.0f)
          hold_trace_draw(x, cy, cw, ch, 16.0f, ease_apply(EASE_IN_OUT, hp));
        lift_end(lk, x, cy, cw, ch, 16.0f);
        hit_add(x, cy, cw, ch, h_card_foc, h_card_act, r, c);
      }
    }
  }
  gfx_clip_pop();

  /* Edit-mode confirmation sheet (same clean Apple glass pattern as History!) */
  if (R.sheetOpen && fc) {
    gfx_rect(0, 0, SB_W, SB_H, BLACK_A(176));
    hit_shield(0, 0, SB_W, SB_H);
    const char *opts[3] = {
      T("Remove from Recommended"),
      T("Open title details"),
      T("Cancel")
    };
    float sw = 680.0f, sh = 148.0f + 3 * 70.0f;
    float sx = (SB_W - sw) * 0.5f, sy = (SB_H - sh) * 0.5f;
    lglass_shell(sx, sy, sw, sh, 28.0f, RGBA(15, 16, 24, 246), 1.0f);
    text_draw(fc->title, sx + 36.0f, sy + 32.0f, 28, 700, WHITE_A(252), -0.4f, sw - 72.0f, ALIGN_LEFT);
    char sSub[160];
    snprintf(sSub, sizeof sSub, "%s %s", T("Recommended by"), fc->fromName);
    text_draw(sSub, sx + 36.0f, sy + 72.0f, 17, 500, WHITE_A(158), 0, sw - 72.0f, ALIGN_LEFT);
    float ry = sy + 124.0f;
    for (int i = 0; i < 3; i++) {
      int f = (R.sheetIdx == i);
      int isDanger = (i == 0);
      float rh = 58.0f;
      gfx_rrect(sx + 28.0f, ry, sw - 56.0f, rh, 14.0f,
                f ? (isDanger ? RGB(224, 68, 68) : WHITE_A(248)) : WHITE_A(16));
      uint32_t fg = f ? (isDanger ? WHITE_A(255) : RGB(10, 11, 16)) : WHITE_A(230);
      text_draw(opts[i], sx + 48.0f, ry + (rh - text_line_height(19)) * 0.5f, 19, f ? 600 : 500, fg, 0, sw - 96.0f,
                ALIGN_LEFT);
      hit_add(sx + 28.0f, ry, sw - 56.0f, rh, h_sheet_foc, h_sheet_act, i, 0);
      ry += rh + 12.0f;
    }
  }
}

static const Item *focused(void) {
  static Item it;
  if (topNav.active || R.zone != 1 || R.editMode || R.reorderMode || R.sheetOpen)
    return NULL;
  const RecCard *fc = focused_card();
  if (!fc || !fc->imdb[0])
    return NULL;
  memset(&it, 0, sizeof it);
  snprintf(it.id, sizeof it.id, "%s", fc->imdb);
  snprintf(it.type, sizeof it.type, "%s", fc->type[0] ? fc->type : "movie");
  snprintf(it.name, sizeof it.name, "%s", fc->title);
  snprintf(it.metaLine, sizeof it.metaLine, "%s", fc->year);
  snprintf(it.poster, sizeof it.poster, "%s", fc->poster);
  snprintf(it.background, sizeof it.background, "%s", fc->backdrop[0] ? fc->backdrop : fc->poster);
  snprintf(it.logo, sizeof it.logo, "https://images.metahub.space/logo/medium/%s/img", fc->imdb);
  return &it;
}

void recs_tab_from_bar(void) {
  R.zone = R.nRows > 0 ? 1 : 0;
}

Screen recsTabScreen = { enter, leave, key, tick, draw, focused, NULL, NULL, NULL, NULL, NULL, NULL };
