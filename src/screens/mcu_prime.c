/* CUSTOM_FORK: Prime Collection #1 — Marvel / MCU Multiverse Screen
   Redesigned with Apple tvOS / Origin Liquid Glass aesthetics:
   - Full-bleed cinematic Hero Billboard with smooth backdrop crossfade & official transparent Marvel logos
   - Subtle, optical Multiverse effects (Origin reactive Orbs + anamorphic prismatic horizon filament + soft bokeh)
   - Suppresses seasonal themes (New Year / Christmas / Halloween) while active
   - Unified floating Apple Liquid Glass segmented bar (Linha Completa | Universo 616 | Multiverso) + Media & Next
   - Pure 6-column chronological poster shelf using Origin's native lift_begin / lift_end focus physics */
#include "screens/mcu_prime.h"
#include "core/app.h"
#include "core/hit.h"
#include "core/i18n.h"
#include "core/keys.h"
#include "core/mcu_catalog.h"
#include "core/stremio.h"
#include "core/traktrows.h"
#include "ui/gfx.h"
#include "ui/glass.h"
#include "ui/icon.h"
#include "ui/img.h"
#include "ui/orbs.h"
#include "ui/sound.h"
#include "ui/text.h"
#include "ui/widgets.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define MCU_COLS 6
#define MCU_MAX_VIEW 128
#define MCU_MOTES 16

typedef struct {
  float x, y, vx, vy, size, phase;
  int warm;
} McuMote;

static struct {
  int mode;   /* MCU_MODE_COMPLETE (0), MCU_MODE_MAIN (1), MCU_MODE_MULTI (2) */
  int media;  /* MCU_MEDIA_ALL (0), MCU_MEDIA_MOVIES (1), MCU_MEDIA_SERIES (2) */
  int zone;   /* 0 = floating glass control bar, 1 = poster grid */
  int barIdx; /* 0=Complete, 1=Main 616, 2=Multiverse, 3=Media toggle, 4=Next unwatched */
  int idx;    /* focused card index in view[] */

  const McuEntry *view[MCU_MAX_VIEW];
  Item items[MCU_MAX_VIEW];
  int n;
  int watchedCount;
  int firstUnwatched;
  unsigned seenLibVer;
  unsigned seenTraktVer;

  Tween gridY;
  Orbs orbs;
  Pill modePill;
  float clockT;
  float multiBlend; /* 0.0 = Warm Champagne 616, 0.5 = Complete Pearlescent, 1.0 = Astral Multiverse */
  float targetBlend;
  float progAnim;
  int motesInit;
  McuMote motes[MCU_MOTES];

  /* Hero backdrop crossfade (matching Origin's billboard transition) */
  char bgCur[512];
  char bgPrev[512];
  double bgSwitch;
} M;

static float hash_f(unsigned n) {
  n = (n ^ 61u) ^ (n >> 16);
  n = n + (n << 3);
  n = n ^ (n >> 4);
  n = n * 0x27d4eb2du;
  n = n ^ (n >> 15);
  return (float)(n & 0xffffu) / 65535.0f;
}

static void motes_init(void) {
  for (int i = 0; i < MCU_MOTES; i++) {
    unsigned s = (unsigned)(i * 131 + 17);
    M.motes[i].x = 80.0f + hash_f(s) * (SB_W - 160.0f);
    M.motes[i].y = 90.0f + hash_f(s + 1) * 410.0f;
    M.motes[i].vx = (hash_f(s + 2) - 0.5f) * 10.0f;
    M.motes[i].vy = -3.0f - hash_f(s + 3) * 7.0f;
    M.motes[i].size = 10.0f + hash_f(s + 4) * 18.0f;
    M.motes[i].phase = hash_f(s + 5) * 6.28318f;
    M.motes[i].warm = (i % 2 == 0);
  }
  M.motesInit = 1;
}

static void refresh_progress(void) {
  int w = 0, first = -1;
  for (int i = 0; i < M.n; i++) {
    if (traktrows_effective_item_watched(&M.items[i], lib_is_marked_watched(&M.items[i]))) {
      w++;
    } else if (first < 0) {
      first = i;
    }
  }
  M.watchedCount = w;
  M.firstUnwatched = first;
  M.seenLibVer = lib_version();
  M.seenTraktVer = traktrows_watched_version();
}

static void ensure_visible(int snap) {
  if (M.n <= 0) {
    tween_set(&M.gridY, 0);
    return;
  }
  int row = M.idx / MCU_COLS;
  float rowH = 393.0f + 34.0f;
  float want = row > 0 ? row * rowH - 22.0f : 0.0f;
  int totalRows = (M.n + MCU_COLS - 1) / MCU_COLS;
  float visH = SB_H - 510.0f;
  float maxY = totalRows * rowH - visH + 44.0f;
  if (maxY < 0.0f)
    maxY = 0.0f;
  if (want < 0.0f)
    want = 0.0f;
  if (want > maxY)
    want = maxY;
  if (snap)
    tween_set(&M.gridY, want);
  else
    tween_to(&M.gridY, want, 0.28f, GLIDE_EASE);
}

static void rebuild_view(int preserveImdb) {
  char keepId[32] = "";
  if (preserveImdb && M.idx >= 0 && M.idx < M.n && M.view[M.idx])
    snprintf(keepId, sizeof keepId, "%s", M.view[M.idx]->imdb);

  M.n = mcu_catalog_filter(M.mode, M.media, M.view, MCU_MAX_VIEW);
  for (int i = 0; i < M.n; i++)
    mcu_entry_to_item(M.view[i], &M.items[i]);

  M.idx = 0;
  if (keepId[0]) {
    for (int i = 0; i < M.n; i++) {
      if (!strcmp(M.view[i]->imdb, keepId)) {
        M.idx = i;
        break;
      }
    }
  }
  M.targetBlend = M.mode == MCU_MODE_MAIN ? 0.0f : M.mode == MCU_MODE_MULTI ? 1.0f : 0.48f;
  refresh_progress();
  ensure_visible(1);
}

static void open_current_item(void) {
  if (M.idx < 0 || M.idx >= M.n)
    return;
  DetailParams dp;
  memset(&dp, 0, sizeof dp);
  dp.it = M.items[M.idx];
  app_go(SCR_DETAIL, &dp, 0);
}

static void jump_next_unwatched(void) {
  refresh_progress();
  if (M.n <= 0)
    return;
  if (M.firstUnwatched < 0) {
    sound_play(SND_TOGGLE);
    toast(T("Marathon 100% completed!"), 2400, NULL);
    M.zone = 1;
    M.idx = M.n - 1;
    ensure_visible(0);
    return;
  }
  M.idx = M.firstUnwatched;
  M.zone = 1;
  ensure_visible(0);
  orbs_push(&M.orbs, ORB_OK, 0.45f);
  sound_play(SND_TOGGLE);
  char msg[160];
  snprintf(msg, sizeof msg, "#%02d · %s", M.idx + 1, M.view[M.idx]->title);
  toast(msg, 2400, NULL);
}

static void activate_bar(int b) {
  M.barIdx = b;
  if (b == 0 || b == 1 || b == 2) {
    if (M.mode != b) {
      int dir = b > M.mode ? ORB_TAB_R : ORB_TAB_L;
      M.mode = b;
      orbs_push(&M.orbs, dir, 0.35f);
      sound_play(SND_TOGGLE);
      rebuild_view(1);
    } else {
      M.zone = 1;
      sound_focus();
    }
  } else if (b == 3) {
    M.media = (M.media + 1) % 3;
    orbs_push(&M.orbs, ORB_OK, 0.3f);
    sound_play(SND_TOGGLE);
    rebuild_view(1);
  } else if (b == 4) {
    jump_next_unwatched();
  }
}

/* ---- Apple-grade Cinematic Hero Stage + Subtle Optical Multiverse Atmosphere ---- */
static void draw_hero_atmosphere(void) {
  float t = app_motion_reduced() ? 0.0f : M.clockT;
  float mb = M.multiBlend;

  /* 1) Pure deep studio cinema canvas */
  gfx_rect(0, 0, SB_W, SB_H, RGB(8, 9, 13));

  /* 2) Full-bleed crossfading Hero Backdrop with EXACT 1:1 natural aspect ratio (img_cover_uv, ZERO stretching!) */
  if (M.idx >= 0 && M.idx < M.n) {
    const char *wantBg = M.items[M.idx].background;
    if (wantBg && *wantBg && strcmp(wantBg, M.bgCur) != 0) {
      snprintf(M.bgPrev, sizeof M.bgPrev, "%s", M.bgCur);
      snprintf(M.bgCur, sizeof M.bgCur, "%s", wantBg);
      M.bgSwitch = app_now();
    }
  }
  float heroH = 620.0f;
  float boxAsp = SB_W / heroH;
  float k = clampf((float)((app_now() - M.bgSwitch) / 0.48), 0.0f, 1.0f);
  float curAsp = 0.0f, prevAsp = 0.0f;
  GLuint curTex = M.bgCur[0] ? img_get(M.bgCur, 1280, 720, &curAsp) : 0;
  if (!curTex) {
    if (M.bgCur[0])
      img_urgent(M.bgCur, 1280, 720);
    k = 0.0f;
  }
  if (k < 1.0f && M.bgPrev[0]) {
    GLuint prevTex = img_get(M.bgPrev, 1280, 720, &prevAsp);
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
  /* Preload next title backdrop softly so browsing feels instantaneous */
  if (curTex && k >= 1.0f && M.idx + 1 < M.n && M.items[M.idx + 1].background[0])
    img_prefetch(M.items[M.idx + 1].background, 1280, 720);

  /* 3) Apple TV+ / Origin editorial scrim: clear photography on right, effortless legibility on left & bottom */
  gfx_rrect_h(0, 0, SB_W * 0.62f, heroH, 0, RGBA(8, 9, 13, 238), RGBA(8, 9, 13, 0));
  gfx_rrect_v(0, 0, SB_W, 135.0f, 0, RGBA(8, 9, 13, 178), RGBA(8, 9, 13, 0));
  gfx_rrect_v(0, 260.0f, SB_W, heroH - 260.0f + 4.0f, 0, RGBA(8, 9, 13, 0), RGB(8, 9, 13));

  /* 4) Reactive Origin Orbs ambient light shifting gracefully by reality mode (warm 616 <-> astral Multiverse) */
  uint32_t c0 = col_mix(RGB(218, 188, 134), RGB(134, 156, 242), mb);
  uint32_t c1 = col_mix(RGB(148, 124, 92), RGB(96, 178, 224), mb);
  orbs_draw_col(&M.orbs, 0.26f, c0, c1);

  /* 4b) Modern Apple-style anamorphic optical multiverse light veil (ultra-soft prism refraction, zero harsh lines) */
  if (mb > 0.04f) {
    float drift = sinf(t * 0.26f) * 70.0f;
    float bx0 = SB_W * 0.60f + drift, bx1 = SB_W * 0.88f + drift * 0.6f;
    float qx[4] = { bx0, bx0 + 280.0f, bx1 + 220.0f, bx1 - 120.0f };
    float qy[4] = { 0.0f, 0.0f, 472.0f, 472.0f };
    uint32_t qc[4] = { col_alpha(RGB(162, 188, 255), 0.075f * mb), col_alpha(RGB(220, 198, 255), 0.04f * mb),
                       RGBA(162, 188, 255, 0), RGBA(162, 188, 255, 0) };
    gfx_quad_pts(qx, qy, qc);
  }

  /* 5) Whisper-soft cinematic bokeh dust motes (true Gaussian radial texture, never hard circles) */
  if (!M.motesInit)
    motes_init();
  GLuint rtex = gfx_radial_tex();
  for (int i = 0; i < MCU_MOTES; i++) {
    const McuMote *p = &M.motes[i];
    float tw = 0.45f + 0.55f * sinf(t * 1.15f + p->phase);
    float al = tw * (p->warm ? 0.13f * (1.0f - mb * 0.35f) : (0.06f + 0.12f * mb));
    if (al < 0.01f)
      continue;
    uint32_t col = p->warm ? RGB(248, 232, 202) : RGB(194, 216, 255);
    gfx_alpha_tex(rtex, p->x - p->size * 0.5f, p->y - p->size * 0.5f, p->size, p->size, col_alpha(col, al));
  }
}

/* ---- Subtle Anamorphic Prismatic Optical Horizon Filament (visualizes Multiverse divergence cleanly) ---- */
static void draw_optical_horizon(float y, float padX) {
  float t = app_motion_reduced() ? 0.0f : M.clockT;
  float mb = M.multiBlend;
  float w = SB_W - padX * 2.0f;
  float glintX = padX + w * (0.28f + 0.22f * sinf(t * 0.32f));
  float leftW = glintX - padX;
  float rightW = (padX + w) - glintX;

  /* Delicate prismatic divergence lines (converged at mb=0 for Sacred 616, gently separated at mb=1 for Multiverse) */
  float sep = 1.0f + 3.4f * mb;
  if (mb > 0.05f) {
    uint32_t warmDisp = col_alpha(RGB(246, 214, 156), 0.28f * mb);
    uint32_t coolDisp = col_alpha(RGB(146, 192, 255), 0.34f * mb);
    gfx_rrect_h(padX, y - sep, leftW, 1.1f, 0, RGBA(246, 214, 156, 0), warmDisp);
    gfx_rrect_h(glintX, y - sep, rightW, 1.1f, 0, warmDisp, RGBA(246, 214, 156, 0));
    gfx_rrect_h(padX, y + sep, leftW, 1.1f, 0, RGBA(146, 192, 255, 0), coolDisp);
    gfx_rrect_h(glintX, y + sep, rightW, 1.1f, 0, coolDisp, RGBA(146, 192, 255, 0));
  }

  /* Primary razor-clean optical filament */
  uint32_t core = col_mix(RGB(248, 232, 198), RGB(220, 235, 255), mb);
  gfx_rrect_h(padX, y, leftW, 1.3f, 0, col_alpha(core, 0.0f), col_alpha(core, 0.44f));
  gfx_rrect_h(glintX, y, rightW, 1.3f, 0, col_alpha(core, 0.44f), col_alpha(core, 0.0f));

  /* Soft anamorphic lens bloom centered at the moving focal glint */
  gfx_alpha_tex(gfx_radial_tex(), glintX - 280.0f, y - 20.0f, 560.0f, 40.0f, col_alpha(core, 0.28f));
}

/* ---- Screen Lifecycle & Input ---- */
static void enter(const void *params) {
  (void)params;
  if (!M.motesInit)
    motes_init();
  M.zone = 1;
  if (M.n == 0) {
    M.mode = MCU_MODE_COMPLETE;
    M.media = MCU_MEDIA_ALL;
    M.multiBlend = 0.48f;
    rebuild_view(0);
  } else {
    refresh_progress();
    ensure_visible(1);
  }
}

static void leave(void) {}

static int key(int k) {
  if (M.zone == 0) { /* Floating Liquid Glass control bar */
    if (k == K_UP) {
      topNav.idx = NAV_MCU;
      topnav_focus();
      orbs_push(&M.orbs, ORB_UP, 0.3f);
      sound_focus();
      return 1;
    }
    if (k == K_DOWN) {
      if (M.n > 0) {
        M.zone = 1;
        orbs_push(&M.orbs, ORB_DOWN, 0.3f);
        sound_focus();
      }
      return 1;
    }
    if (k == K_LEFT) {
      if (M.barIdx > 0) {
        M.barIdx--;
        orbs_push(&M.orbs, ORB_LEFT, 0.25f);
        sound_focus();
      }
      return 1;
    }
    if (k == K_RIGHT) {
      if (M.barIdx < 4) {
        M.barIdx++;
        orbs_push(&M.orbs, ORB_RIGHT, 0.25f);
        sound_focus();
      }
      return 1;
    }
    if (k == K_OK) {
      activate_bar(M.barIdx);
      return 1;
    }
    if (k == K_BACK) {
      topNav.idx = NAV_MCU;
      topnav_focus();
      return 1;
    }
    return 0;
  }

  /* Poster Grid (M.zone == 1) */
  if (M.n <= 0) {
    M.zone = 0;
    return 1;
  }
  int row = M.idx / MCU_COLS;
  int col = M.idx % MCU_COLS;
  if (k == K_LEFT) {
    if (col > 0) {
      M.idx--;
      orbs_push(&M.orbs, ORB_LEFT, 0.28f);
      sound_focus();
    }
    return 1;
  }
  if (k == K_RIGHT) {
    if (col + 1 < MCU_COLS && M.idx + 1 < M.n) {
      M.idx++;
      orbs_push(&M.orbs, ORB_RIGHT, 0.28f);
      sound_focus();
    }
    return 1;
  }
  if (k == K_UP) {
    if (row == 0) {
      M.zone = 0;
      M.barIdx = M.mode;
      orbs_push(&M.orbs, ORB_UP, 0.28f);
      sound_focus();
    } else {
      M.idx -= MCU_COLS;
      ensure_visible(0);
      orbs_push(&M.orbs, ORB_UP, 0.25f);
      sound_focus();
    }
    return 1;
  }
  if (k == K_DOWN) {
    int row = M.idx / MCU_COLS;
    if (M.idx + MCU_COLS < M.n) {
      M.idx += MCU_COLS;
      ensure_visible(0);
      orbs_push(&M.orbs, ORB_DOWN, 0.25f);
      sound_focus();
    } else if ((row + 1) * MCU_COLS < M.n) {
      M.idx = M.n - 1;
      ensure_visible(0);
      orbs_push(&M.orbs, ORB_DOWN, 0.25f);
      sound_focus();
    }
    return 1;
  }
  if (k == K_OK) {
    orbs_push(&M.orbs, ORB_OK, 0.4f);
    open_current_item();
    return 1;
  }
  if (k == K_BACK) {
    M.zone = 0;
    M.barIdx = M.mode;
    orbs_push(&M.orbs, ORB_BACK, 0.28f);
    sound_focus();
    return 1;
  }
  return 0;
}

static void tick(float dt) {
  if (dt > 0.05f)
    dt = 0.05f;
  tween_tick(&M.gridY, dt);
  pill_tick(&M.modePill, dt);
  orbs_step(&M.orbs, dt, 1, 1.18f, 2.8f);
  if (M.seenLibVer != lib_version() || M.seenTraktVer != traktrows_watched_version())
    refresh_progress();

  M.multiBlend += (M.targetBlend - M.multiBlend) * fminf(1.0f, dt * 3.8f);
  float wantProg = M.n > 0 ? (float)M.watchedCount / (float)M.n : 0.0f;
  M.progAnim += (wantProg - M.progAnim) * fminf(1.0f, dt * 6.0f);

  if (!app_motion_reduced()) {
    M.clockT += dt;
    if (!M.motesInit)
      motes_init();
    for (int i = 0; i < MCU_MOTES; i++) {
      McuMote *p = &M.motes[i];
      p->x += (p->vx + sinf(M.clockT * 0.45f + p->phase) * 4.0f) * dt;
      p->y += p->vy * dt;
      if (p->y < 60.0f) {
        p->y = 510.0f;
        p->x = 80.0f + hash_f((unsigned)(i * 43 + (int)(M.clockT * 13))) * (SB_W - 160.0f);
      }
      if (p->x < 40.0f)
        p->x = SB_W - 40.0f;
      if (p->x > SB_W - 40.0f)
        p->x = 40.0f;
    }
  }
}

static void h_bar_foc(int i, int b) { (void)b; topnav_leave(); M.zone = 0; M.barIdx = i; }
static void h_bar_act(int i, int b) { (void)b; topnav_leave(); M.zone = 0; activate_bar(i); }
static void h_card_foc(int i, int b) { (void)b; topnav_leave(); M.zone = 1; M.idx = i; ensure_visible(0); }
static void h_card_act(int i, int b) { (void)b; topnav_leave(); M.zone = 1; M.idx = i; open_current_item(); }

static void draw(void) {
  draw_hero_atmosphere();

  const float padX = 96.0f;

  /* ---- 1) Editorial Eyebrow + Quiet Marathon Progress (ZERO boxes, ZERO neon) ---- */
  char eyebrow[96];
  snprintf(eyebrow, sizeof eyebrow, "MARVEL  \xc2\xb7  %s", T("PRIME COLLECTION"));
  text_draw(eyebrow, padX, 112.0f, 15, 600, WHITE_A(148), 2.2f, 520.0f, ALIGN_LEFT);

  int pct = M.n > 0 ? (int)((M.watchedCount * 100 + M.n / 2) / M.n) : 0;
  char progTxt[96];
  snprintf(progTxt, sizeof progTxt, "%d / %d  \xc2\xb7  %d%%", M.watchedCount, M.n, pct);
  text_draw(progTxt, SB_W - padX, 109.0f, 16, 500, WHITE_A(182), 0.2f, 280.0f, ALIGN_RIGHT);
  float pbW = 180.0f, pbH = 3.0f, pbX = SB_W - padX - pbW, pbY = 136.0f;
  gfx_rrect(pbX, pbY, pbW, pbH, 1.5f, WHITE_A(34));
  if (M.progAnim > 0.004f)
    gfx_rrect(pbX, pbY, fmaxf(pbH, pbW * M.progAnim), pbH, 1.5f, WHITE_A(228));

  /* ---- 2) Hero Title Stage: Official Transparent Logo + Clean Editorial Metadata ---- */
  if (M.idx >= 0 && M.idx < M.n) {
    const McuEntry *e = M.view[M.idx];
    const Item *it = &M.items[M.idx];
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
      text_draw_wrapped(e->title, padX, logoBottom - 76.0f, 920.0f, 2, 50, 700, WHITE_A(255), -1.1f, ALIGN_LEFT, 58.0f);
    }

    /* Single calm editorial metadata line (index · timeline · universe · era · type · release year) */
    float my = 304.0f;
    int isSer = !strcmp(e->type, "series");
    char idxStr[16];
    snprintf(idxStr, sizeof idxStr, "%02d", M.idx + 1);
    float iw = text_width(idxStr, 21, 700, 0);
    text_draw(idxStr, padX, my, 21, 700, WHITE_A(248), 0, 60.0f, ALIGN_LEFT);

    char facts[256];
    snprintf(facts, sizeof facts, "   \xc2\xb7   %s   \xc2\xb7   %s   \xc2\xb7   %s   \xc2\xb7   %s \xc2\xb7 %s", e->timelineYear,
             e->universe, e->era, T(isSer ? "Series" : "Movie"), e->releaseYear);
    text_draw(facts, padX + iw, my, 21, 500, WHITE_A(196), -0.1f, SB_W - padX * 2.0f - iw, ALIGN_LEFT);

    /* Quiet secondary status line: active mode descriptor + Watched + Trakt rating (no noisy boxes!) */
    float sy = 340.0f;
    const char *modeSub = M.mode == MCU_MODE_MAIN   ? T("Sacred Timeline · Earth-616 Official Chronology")
                          : M.mode == MCU_MODE_MULTI ? T("Alternate Realities · X-Men, Spider-Man & Multiverse")
                                                     : T("Complete Multiversal Timeline · All Realities Chronological");
    float sx = padX;
    float sw = text_width(modeSub, 17, 400, 0);
    if (sw > 760.0f)
      sw = 760.0f;
    text_draw(modeSub, sx, sy, 17, 400, WHITE_A(128), 0, 760.0f, ALIGN_LEFT);
    sx += sw;

    int watched = traktrows_effective_item_watched(it, lib_is_marked_watched(it));
    if (watched) {
      sx += 22.0f;
      icon_draw("check", sx, sy + 2.0f, 16.0f, RGB(154, 238, 190));
      sx += 22.0f;
      const char *wlb = T("Watched");
      text_draw(wlb, sx, sy, 17, 600, RGB(154, 238, 190), 0, 140.0f, ALIGN_LEFT);
      sx += text_width(wlb, 17, 600, 0);
    }
    if (traktrows_available()) {
      int rt = traktrows_effective_rating(it->id, isSer, NULL);
      if (rt > 0) {
        char rtxt[16];
        if (rt % 2 == 0)
          snprintf(rtxt, sizeof rtxt, "%d", rt / 2);
        else
          snprintf(rtxt, sizeof rtxt, "%d.5", rt / 2);
        sx += 22.0f;
        icon_draw("lt_star", sx, sy + 2.0f, 15.0f, WHITE_A(235));
        sx += 21.0f;
        text_draw(rtxt, sx, sy, 17, 600, WHITE_A(235), 0, 60.0f, ALIGN_LEFT);
      }
    }
  }

  /* ---- 3) Floating Apple Liquid Glass Control Bar (y = 394, h = 52) ---- */
  float barY = 394.0f, barH = 52.0f;
  int barFocused = !topNav.active && M.zone == 0;
  const char *modeLbl[3] = {
    T("Complete Multiverse"),
    T("Main Universe (616)"),
    T("Navigating Multiverse")
  };
  float segW[3], segX[3];
  float segPad = 5.0f, segGap = 4.0f;
  float capW = segPad * 2.0f;
  for (int i = 0; i < 3; i++) {
    segW[i] = text_width(modeLbl[i], 19, 600, 0) + 42.0f;
    capW += segW[i] + (i < 2 ? segGap : 0.0f);
  }
  float sx = padX + segPad;
  for (int i = 0; i < 3; i++) {
    segX[i] = sx;
    sx += segW[i] + segGap;
  }

  /* Left: unified Liquid Glass segmented capsule for the 3 timeline realities */
  int pillTarget = (barFocused && M.barIdx < 3) ? M.barIdx : M.mode;
  pill_to(&M.modePill, segX[pillTarget], barY + 5.0f, segW[pillTarget], barH - 10.0f);

  lglass_light(0.18f + 0.25f * pillTarget);
  lglass_shell(padX, barY, capW, barH, barH * 0.5f, RGBA(14, 15, 22, 165), 0.92f);
  if (M.modePill.a.v > 0.01f) {
    int pillLit = barFocused && M.barIdx < 3;
    float px0 = M.modePill.x.v, py0 = M.modePill.y.v, pw0 = M.modePill.w.v, ph0 = M.modePill.h.v;
    float pa = M.modePill.a.v;
    if (pillLit) {
      gfx_shadow(px0, py0 + 4.0f, pw0, ph0, ph0 * 0.5f, 16.0f, WHITE_A((int)(32 * pa)));
      gfx_rrect(px0, py0, pw0, ph0, ph0 * 0.5f, WHITE_A((int)(246 * pa)));
    } else {
      gfx_rrect(px0, py0, pw0, ph0, ph0 * 0.5f, WHITE_A((int)(36 * pa)));
      gfx_ring(px0, py0, pw0, ph0, ph0 * 0.5f, 1.0f, WHITE_A((int)(62 * pa)));
    }
  }
  for (int i = 0; i < 3; i++) {
    int foc = barFocused && M.barIdx == i;
    int active = (M.mode == i);
    uint32_t fg = foc ? RGB(10, 11, 16) : active ? WHITE_A(250) : WHITE_A(178);
    text_draw(modeLbl[i], segX[i] + segW[i] * 0.5f, barY + (barH - text_line_height(19)) * 0.5f, 19,
              foc || active ? 600 : 500, fg, -0.1f, segW[i] - 16.0f, ALIGN_CENTER);
    hit_add(segX[i], barY, segW[i], barH, h_bar_foc, h_bar_act, i, 0);
  }

  /* Right: sleek matching Liquid Glass capsules for Media Filter & Jump to Next Unwatched */
  const char *nextLbl = T("Next unwatched");
  float nextW = text_width(nextLbl, 19, 600, 0) + 64.0f;
  float nextX = SB_W - padX - nextW;
  int nextFoc = barFocused && M.barIdx == 4;
  if (nextFoc) {
    gfx_shadow(nextX, barY + 6.0f, nextW, barH, barH * 0.5f, 20.0f, WHITE_A(36));
    gfx_rrect(nextX, barY, nextW, barH, barH * 0.5f, WHITE_A(248));
  } else {
    lglass_shell(nextX, barY, nextW, barH, barH * 0.5f, RGBA(14, 15, 22, 165), 0.90f);
  }
  icon_draw("play", nextX + 22.0f, barY + (barH - 14.0f) * 0.5f, 14.0f, nextFoc ? RGB(10, 11, 16) : WHITE_A(225));
  text_draw(nextLbl, nextX + 44.0f, barY + (barH - text_line_height(19)) * 0.5f, 19, nextFoc ? 600 : 500,
            nextFoc ? RGB(10, 11, 16) : WHITE_A(228), -0.1f, nextW - 56.0f, ALIGN_LEFT);
  hit_add(nextX, barY, nextW, barH, h_bar_foc, h_bar_act, 4, 0);

  const char *mediaLbl = M.media == MCU_MEDIA_MOVIES ? T("Movies only")
                         : M.media == MCU_MEDIA_SERIES ? T("Series only")
                                                       : T("Movies & Series");
  float medW = text_width(mediaLbl, 19, 600, 0) + 52.0f;
  float medX = nextX - 14.0f - medW;
  int medFoc = barFocused && M.barIdx == 3;
  if (medFoc) {
    gfx_shadow(medX, barY + 6.0f, medW, barH, barH * 0.5f, 20.0f, WHITE_A(36));
    gfx_rrect(medX, barY, medW, barH, barH * 0.5f, WHITE_A(248));
  } else {
    lglass_shell(medX, barY, medW, barH, barH * 0.5f, RGBA(14, 15, 22, 165), 0.90f);
    if (M.media != MCU_MEDIA_ALL)
      gfx_rrect(medX + 3.0f, barY + 3.0f, medW - 6.0f, barH - 6.0f, (barH - 6.0f) * 0.5f, WHITE_A(24));
  }
  text_draw(mediaLbl, medX + medW * 0.5f, barY + (barH - text_line_height(19)) * 0.5f, 19,
            medFoc || M.media != MCU_MEDIA_ALL ? 600 : 500, medFoc ? RGB(10, 11, 16) : WHITE_A(228), -0.1f,
            medW - 24.0f, ALIGN_CENTER);
  hit_add(medX, barY, medW, barH, h_bar_foc, h_bar_act, 3, 0);

  /* ---- 4) Subtle Anamorphic Prismatic Optical Horizon Seam ---- */
  draw_optical_horizon(472.0f, padX);

  /* ---- 5) Pure, Uncluttered 6-Column Chronological Poster Grid (Origin Native Lift Physics) ---- */
  float gridTop = 486.0f;
  float cw = 262.0f, ch = 393.0f, cgap = 30.0f, rgap = 34.0f;
  float gridW = MCU_COLS * cw + (MCU_COLS - 1) * cgap;
  float gx0 = (SB_W - gridW) * 0.5f;
  float gy0 = gridTop + 26.0f;

  if (M.n == 0) {
    text_draw(T("No titles found for this filter"), SB_W * 0.5f, SB_H * 0.72f, 26, 500, WHITE_A(155), 0, 0,
              ALIGN_CENTER);
    return;
  }

  gfx_clip_push(0, gridTop, SB_W, SB_H - gridTop);
  float scroll = M.gridY.v;
  int firstRow = (int)(scroll / (ch + rgap));
  if (firstRow < 0)
    firstRow = 0;
  int visFirst = firstRow > 0 ? firstRow - 1 : 0;
  int lastRow = firstRow + 2;
  int startI = visFirst * MCU_COLS;
  int endI = (lastRow + 1) * MCU_COLS;
  if (endI > M.n)
    endI = M.n;

  for (int pass = 0; pass < 2; pass++) {
    for (int i = startI; i < endI; i++) {
      int foc = !topNav.active && M.zone == 1 && M.idx == i;
      if ((pass == 0 && foc) || (pass == 1 && !foc))
        continue;
      int r = i / MCU_COLS, c = i % MCU_COLS;
      float cx = gx0 + c * (cw + cgap);
      float cy = gy0 + r * (ch + rgap) - scroll;
      if (cy + ch < gridTop - 30.0f || cy > SB_H + 60.0f)
        continue;

      const McuEntry *e = M.view[i];
      const Item *it = &M.items[i];
      unsigned long long lk = lift_key(&M, i);

      /* Origin native physical focus lift + shadow + diagonal glass sheen */
      float lifted = lift_begin_z(lk, foc, 0.0f, cx, cy, cw, ch, 16.0f, 0.065f);

      char pbuf[512];
      const char *purl = sb_poster_of(it, pbuf, sizeof pbuf);
      GLuint tex = purl && *purl ? img_get_shaped(purl, (int)cw, (int)ch, 16.0f, 1) : 0;
      if (!tex && purl && *purl && r <= firstRow + 1)
        img_urgent_shaped(purl, (int)cw, (int)ch, 16.0f, 1);
      if (tex) {
        gfx_image(tex, cx, cy, cw, ch, 0, WHITE_A(255), 0, 0, 1, 1);
      } else {
        ph_surface(cx, cy, cw, ch, 16.0f);
        text_draw_wrapped(e->title, cx + cw * 0.5f, cy + ch * 0.40f, cw - 36.0f, 4, 20, 600, WHITE_A(195), 0, ALIGN_CENTER,
                          26.0f);
      }

      /* Feather-soft bottom vignette + understated monochrome chronological index (01..96) */
      gfx_rrect_v(cx, cy + ch - 62.0f, cw, 62.0f, 16.0f, RGBA(6, 7, 11, 0), RGBA(6, 7, 11, 168));
      char numStr[12];
      snprintf(numStr, sizeof numStr, "%02d", i + 1);
      text_draw(numStr, cx + 14.0f, cy + ch - 32.0f, 16, 600, WHITE_A(foc ? 245 : 175), 0.3f, 44.0f, ALIGN_LEFT);

      /* Origin native watched check & Trakt star badges (zero custom loud pills) */
      card_poster_badges(it, cx, cy, cw, 0, 1.0f);

      /* Delicate luminous Apple rim on focus; whisper hairline at rest */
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
      hit_add(cx, cy, cw, ch, h_card_foc, h_card_act, i, 0);
    }
  }
  /* Preload just one row ahead in low-priority background queue for instant scrolling */
  int aheadStart = (lastRow + 1) * MCU_COLS;
  int aheadEnd = aheadStart + MCU_COLS;
  if (aheadEnd > M.n)
    aheadEnd = M.n;
  for (int i = aheadStart; i < aheadEnd; i++) {
    char pbuf[512];
    const char *purl = sb_poster_of(&M.items[i], pbuf, sizeof pbuf);
    if (purl && *purl)
      img_ahead_shaped(purl, (int)cw, (int)ch, 16.0f, 1);
  }
  gfx_clip_pop();
}

static const Item *focused(void) {
  if (!topNav.active && M.zone == 1 && M.idx >= 0 && M.idx < M.n)
    return &M.items[M.idx];
  return NULL;
}

void mcu_prime_from_bar(void) {
  M.zone = 0;
  M.barIdx = M.mode;
}

Screen mcuPrimeScreen = { enter, leave, key, tick, draw, focused, NULL, NULL, NULL, NULL, NULL, NULL };
