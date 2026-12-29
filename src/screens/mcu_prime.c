/* CUSTOM_FORK: Prime Collection #1 — Dedicated Marvel / MCU Multiverse Screen
   Features:
   - 60fps Native OpenGL/SDL2 Multiverse Visual Engine (Sacred Timeline + animated Yggdrasil/Nexus branches + quantum motes)
   - Suppresses seasonal themes (New Year / Christmas / Halloween) while active
   - Dual Filters: Reality (Linha Multiversal Completa | Universo Principal 616 | Navegando o Multiverso)
                   x Media (Filmes e Séries | Só Filmes | Só Séries)
   - Live Trakt-Master Marathon Progress bar + 1-click "Próximo da Maratona" jump
   - 6-column chronological poster grid with rank badges (#01..#96), Trakt checks, Trakt star ratings & full Hold-OK menu */
#include "screens/mcu_prime.h"
#include "core/app.h"
#include "core/hit.h"
#include "core/i18n.h"
#include "core/keys.h"
#include "core/mcu_catalog.h"
#include "core/stremio.h"
#include "core/traktrows.h"
#include "ui/gfx.h"
#include "ui/icon.h"
#include "ui/img.h"
#include "ui/sound.h"
#include "ui/text.h"
#include "ui/widgets.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define MCU_COLS 6
#define MCU_MAX_VIEW 128
#define MCU_MOTES 44
#define MCU_BRANCH_SEGS 28

typedef struct {
  float x, y, vx, vy, r, phase;
  int kind; /* 0=gold, 1=violet, 2=cyan */
} McuMote;

static struct {
  int mode;   /* MCU_MODE_COMPLETE (0), MCU_MODE_MAIN (1), MCU_MODE_MULTI (2) */
  int media;  /* MCU_MEDIA_ALL (0), MCU_MEDIA_MOVIES (1), MCU_MEDIA_SERIES (2) */
  int zone;   /* 0 = filter bar, 1 = poster grid */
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
  float clockT;
  float multiBlend; /* 0.0 = pure Sacred Timeline Gold (616), 0.55 = Complete Yggdrasil, 1.0 = Full Quantum Multiverse */
  float targetBlend;
  float progAnim;
  int motesInit;
  McuMote motes[MCU_MOTES];
  int activeBgIdx;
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
    unsigned s = (unsigned)(i * 97 + 13);
    M.motes[i].x = hash_f(s) * SB_W;
    M.motes[i].y = 80.0f + hash_f(s + 1) * (SB_H - 120.0f);
    M.motes[i].vx = (hash_f(s + 2) - 0.5f) * 18.0f;
    M.motes[i].vy = -6.0f - hash_f(s + 3) * 16.0f;
    M.motes[i].r = 1.6f + hash_f(s + 4) * 3.0f;
    M.motes[i].phase = hash_f(s + 5) * 6.28318f;
    M.motes[i].kind = i % 3;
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
  float rowH = 376.0f + 36.0f;
  float want = row > 0 ? (row - 0.35f) * rowH : 0.0f;
  int totalRows = (M.n + MCU_COLS - 1) / MCU_COLS;
  float maxY = totalRows * rowH - (SB_H - 336.0f) + 60.0f;
  if (maxY < 0.0f)
    maxY = 0.0f;
  if (want < 0.0f)
    want = 0.0f;
  if (want > maxY)
    want = maxY;
  if (snap)
    tween_set(&M.gridY, want);
  else
    tween_to(&M.gridY, want, 0.24f, EASE_STD);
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
  M.targetBlend = M.mode == MCU_MODE_MAIN ? 0.0f : M.mode == MCU_MODE_MULTI ? 1.0f : 0.58f;
  M.activeBgIdx = -1;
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
  sound_play(SND_TOGGLE);
  char msg[160];
  snprintf(msg, sizeof msg, "#%02d · %s", M.idx + 1, M.view[M.idx]->title);
  toast(msg, 2400, NULL);
}

static void activate_bar(int b) {
  M.barIdx = b;
  if (b == 0 || b == 1 || b == 2) {
    if (M.mode != b) {
      M.mode = b;
      sound_play(SND_TOGGLE);
      rebuild_view(1);
    } else {
      M.zone = 1;
      sound_focus();
    }
  } else if (b == 3) {
    M.media = (M.media + 1) % 3;
    sound_play(SND_TOGGLE);
    rebuild_view(1);
  } else if (b == 4) {
    jump_next_unwatched();
  }
}

/* ---- 60 fps Native Multiverse Visual Engine (Sacred Timeline + Yggdrasil/Nexus Branches) ---- */
static void draw_ribbon_branch(float x0, float y0, float x1, float y1, float bendY, float freq, float phase,
                               float width, uint32_t colCore, uint32_t colGlow, float alpha) {
  if (alpha <= 0.01f)
    return;
  float px[4], py[4];
  uint32_t cg[4], cc[4];
  float prevX = x0, prevY = y0;
  for (int i = 1; i <= MCU_BRANCH_SEGS; i++) {
    float t = (float)i / (float)MCU_BRANCH_SEGS;
    float x = x0 + (x1 - x0) * t;
    float curve = sinf(t * 3.1415926f) * bendY + sinf(t * freq + phase) * (8.0f + 10.0f * t);
    float y = y0 + (y1 - y0) * t + curve;
    float dx = x - prevX, dy = y - prevY;
    float len = sqrtf(dx * dx + dy * dy);
    if (len < 0.001f)
      len = 1.0f;
    float nx = -dy / len, ny = dx / len;
    float env = sinf(t * 3.1415926f);
    float aSeg = alpha * (0.28f + 0.72f * env);
    float wG = width * 4.2f * (0.55f + 0.45f * env);
    float wC = width * (0.45f + 0.55f * env);

    /* Outer luminous halo strip */
    px[0] = prevX + nx * wG; py[0] = prevY + ny * wG;
    px[1] = prevX - nx * wG; py[1] = prevY - ny * wG;
    px[2] = x - nx * wG;     py[2] = y - ny * wG;
    px[3] = x + nx * wG;     py[3] = y + ny * wG;
    uint32_t gFade = col_alpha(colGlow, aSeg * 0.28f);
    cg[0] = gFade; cg[1] = gFade; cg[2] = gFade; cg[3] = gFade;
    gfx_quad_pts(px, py, cg);

    /* Bright plasma core strip */
    px[0] = prevX + nx * wC; py[0] = prevY + ny * wC;
    px[1] = prevX - nx * wC; py[1] = prevY - ny * wC;
    px[2] = x - nx * wC;     py[2] = y - ny * wC;
    px[3] = x + nx * wC;     py[3] = y + ny * wC;
    uint32_t cFade = col_alpha(colCore, aSeg * 0.85f);
    cc[0] = cFade; cc[1] = cFade; cc[2] = cFade; cc[3] = cFade;
    gfx_quad_pts(px, py, cc);

    prevX = x;
    prevY = y;
  }
}

static void draw_multiverse_backdrop(void) {
  float t = app_motion_reduced() ? 0.0f : M.clockT;
  float mb = M.multiBlend; /* 0 = Gold 616, 0.58 = Complete Yggdrasil, 1.0 = Quantum Multiverse */

  /* 1) Deep cosmic obsidian sky gradient */
  uint32_t topBg = col_mix(RGB(11, 10, 14), RGB(13, 9, 24), mb);
  uint32_t botBg = col_mix(RGB(6, 6, 9), RGB(7, 8, 16), mb);
  gfx_rrect_v(0, 0, SB_W, SB_H, 0, topBg, botBg);

  /* 2) Subtle focused-title backdrop bleed (kept very soft so Multiverse visual stays hero) */
  if (M.idx >= 0 && M.idx < M.n) {
    GLuint btex = img_get_shaped(M.items[M.idx].background, 960, 540, 0, 1);
    if (btex) {
      gfx_image(btex, 0, 0, SB_W, SB_H, 0, WHITE_A(34), 0, 0, 1, 1);
      gfx_rrect_v(0, 0, SB_W, SB_H, 0, RGBA(8, 7, 15, 165), RGBA(6, 6, 10, 232));
    }
  }

  /* 3) Velvety Gaussian-blurred cosmic nebula glows (mode-reactive, ZERO hard-edged circle artifacts!) */
  float pulse = 0.88f + 0.12f * sinf(t * 0.9f);
  uint32_t goldHalo = RGBA(245, 198, 92, (int)(54 * (1.0f - mb * 0.60f) * pulse));
  uint32_t violetHalo = RGBA(154, 78, 255, (int)(68 * mb * pulse));
  uint32_t cyanHalo = RGBA(34, 211, 238, (int)(52 * mb * pulse));
  float gx = SB_W * 0.24f + sinf(t * 0.25f) * 40.0f;
  gfx_shadow(gx - 220.0f, 30.0f, 440.0f, 280.0f, 140.0f, 260.0f, goldHalo);
  if (mb > 0.05f) {
    float vx = SB_W * 0.76f + cosf(t * 0.31f) * 50.0f;
    float cx = SB_W * 0.52f + sinf(t * 0.21f) * 60.0f;
    gfx_shadow(vx - 260.0f, 20.0f, 520.0f, 320.0f, 160.0f, 280.0f, violetHalo);
    gfx_shadow(cx - 200.0f, -20.0f, 400.0f, 240.0f, 120.0f, 240.0f, cyanHalo);
  }

  /* 4) Subtle dimensional portal rings in Multiverse / Complete mode */
  if (mb > 0.12f) {
    float rx = SB_W * 0.82f, ry = 215.0f;
    for (int k = 0; k < 3; k++) {
      float pr = 120.0f + k * 68.0f + sinf(t * 0.8f + k * 1.4f) * 10.0f;
      uint32_t rc = (k % 2 == 0) ? RGBA(168, 85, 247, (int)((26 - k * 6) * mb))
                                 : RGBA(56, 189, 248, (int)((24 - k * 5) * mb));
      gfx_ring(rx - pr, ry - pr, pr * 2.0f, pr * 2.0f, pr, 1.8f, rc);
    }
  }

  /* 5) Sacred Timeline (central luminous beam) + Nexus Multiverse Branches */
  float beamY = 216.0f;
  float sacredAlpha = 0.78f - mb * 0.22f;
  draw_ribbon_branch(-60.0f, beamY, SB_W + 60.0f, beamY - 12.0f, -14.0f, 4.2f, -t * 1.25f, 2.2f,
                     RGB(255, 244, 214), RGB(245, 188, 66), sacredAlpha);

  if (mb > 0.04f) {
    /* Upper violet Nexus branch */
    draw_ribbon_branch(SB_W * 0.18f, beamY - 4.0f, SB_W + 60.0f, 78.0f, -48.0f, 6.5f, -t * 1.7f + 1.1f, 1.9f,
                       RGB(233, 213, 255), RGB(168, 85, 247), 0.72f * mb);
    /* Lower cyan Nexus branch */
    draw_ribbon_branch(SB_W * 0.30f, beamY + 2.0f, SB_W + 60.0f, 345.0f, 52.0f, 5.4f, -t * 1.45f + 2.4f, 1.8f,
                       RGB(207, 250, 254), RGB(34, 211, 238), 0.68f * mb);
    /* Left-side magenta incursion branch */
    draw_ribbon_branch(-40.0f, 128.0f, SB_W * 0.68f, beamY - 6.0f, -28.0f, 5.8f, t * 1.3f + 0.6f, 1.5f,
                       RGB(251, 207, 232), RGB(236, 72, 153), 0.50f * mb);
    /* Loki S2 Yggdrasil emerald filament in Complete / Multiverse */
    draw_ribbon_branch(SB_W * 0.44f, beamY, SB_W + 60.0f, 162.0f, -22.0f, 7.2f, -t * 1.9f + 3.8f, 1.4f,
                       RGB(209, 250, 229), RGB(16, 185, 129), 0.52f * mb);
  }

  /* 6) Floating Quantum / Temporal Motes */
  if (!M.motesInit)
    motes_init();
  for (int i = 0; i < MCU_MOTES; i++) {
    const McuMote *p = &M.motes[i];
    float tw = 0.45f + 0.55f * sinf(t * 2.1f + p->phase);
    int a = (int)(tw * (p->kind == 0 ? 155.0f : (130.0f * mb + 24.0f)));
    if (a < 10)
      continue;
    uint32_t col = p->kind == 0 ? RGBA(255, 226, 148, a)
                   : p->kind == 1 ? RGBA(196, 138, 255, a)
                                  : RGBA(103, 232, 249, a);
    gfx_circle(p->x, p->y, p->r * 2.2f, col_alpha(col, 0.22f));
    gfx_circle(p->x, p->y, p->r, col);
  }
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
    M.multiBlend = 0.58f;
    rebuild_view(0);
  } else {
    refresh_progress();
    ensure_visible(1);
  }
}

static void leave(void) {}

static int key(int k) {
  if (M.zone == 0) { /* Filter bar */
    if (k == K_UP) {
      topNav.active = 1;
      topNav.idx = NAV_MCU;
      sound_focus();
      return 1;
    }
    if (k == K_DOWN) {
      if (M.n > 0) {
        M.zone = 1;
        sound_focus();
      }
      return 1;
    }
    if (k == K_LEFT) {
      if (M.barIdx > 0) {
        M.barIdx--;
        sound_focus();
      }
      return 1;
    }
    if (k == K_RIGHT) {
      if (M.barIdx < 4) {
        M.barIdx++;
        sound_focus();
      }
      return 1;
    }
    if (k == K_OK) {
      activate_bar(M.barIdx);
      return 1;
    }
    if (k == K_BACK) {
      topNav.active = 1;
      topNav.idx = NAV_MCU;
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
      sound_focus();
    }
    return 1;
  }
  if (k == K_RIGHT) {
    if (col + 1 < MCU_COLS && M.idx + 1 < M.n) {
      M.idx++;
      sound_focus();
    }
    return 1;
  }
  if (k == K_UP) {
    if (row == 0) {
      M.zone = 0;
      sound_focus();
    } else {
      M.idx -= MCU_COLS;
      ensure_visible(0);
      sound_focus();
    }
    return 1;
  }
  if (k == K_DOWN) {
    if (M.idx + MCU_COLS < M.n) {
      M.idx += MCU_COLS;
      ensure_visible(0);
      sound_focus();
    } else if (M.idx < M.n - 1) {
      M.idx = M.n - 1;
      ensure_visible(0);
      sound_focus();
    }
    return 1;
  }
  if (k == K_OK) {
    open_current_item();
    return 1;
  }
  if (k == K_BACK) {
    M.zone = 0;
    sound_focus();
    return 1;
  }
  return 0;
}

static void tick(float dt) {
  if (dt > 0.05f)
    dt = 0.05f;
  tween_tick(&M.gridY, dt);
  if (M.seenLibVer != lib_version() || M.seenTraktVer != traktrows_watched_version())
    refresh_progress();

  M.multiBlend += (M.targetBlend - M.multiBlend) * fminf(1.0f, dt * 4.5f);
  float wantProg = M.n > 0 ? (float)M.watchedCount / (float)M.n : 0.0f;
  M.progAnim += (wantProg - M.progAnim) * fminf(1.0f, dt * 6.0f);

  if (!app_motion_reduced()) {
    M.clockT += dt;
    if (!M.motesInit)
      motes_init();
    for (int i = 0; i < MCU_MOTES; i++) {
      McuMote *p = &M.motes[i];
      p->x += (p->vx + sinf(M.clockT * 0.7f + p->phase) * 8.0f) * dt;
      p->y += p->vy * dt;
      if (p->y < 40.0f) {
        p->y = SB_H + 12.0f;
        p->x = hash_f((unsigned)(i * 31 + (int)(M.clockT * 17))) * SB_W;
      }
      if (p->x < -20.0f)
        p->x = SB_W + 20.0f;
      if (p->x > SB_W + 20.0f)
        p->x = -20.0f;
    }
  }
}

static void h_bar_foc(int i, int b) { (void)b; topNav.active = 0; M.zone = 0; M.barIdx = i; }
static void h_bar_act(int i, int b) { (void)b; topNav.active = 0; M.zone = 0; activate_bar(i); }
static void h_card_foc(int i, int b) { (void)b; topNav.active = 0; M.zone = 1; M.idx = i; ensure_visible(0); }
static void h_card_act(int i, int b) { (void)b; topNav.active = 0; M.zone = 1; M.idx = i; open_current_item(); }

static uint32_t entry_accent(const McuEntry *e) {
  if (!e)
    return RGB(245, 198, 92);
  if (e->flags == MCU_FLAG_BRIDGE)
    return RGB(56, 189, 248); /* Portal Cyan */
  if (e->flags == MCU_FLAG_MULTI)
    return RGB(192, 132, 252); /* Quantum Violet */
  return RGB(245, 198, 92); /* Sacred Timeline Gold */
}

static void draw(void) {
  draw_multiverse_backdrop();

  const float padX = 88.0f;
  const float hdrY = 104.0f;

  /* ---- Header: MARVEL · COLEÇÃO PRIME + Live Marathon Progress ---- */
  gfx_rrect(padX, hdrY + 2.0f, 126.0f, 40.0f, 8.0f, RGB(220, 38, 38));
  text_draw("MARVEL", padX + 63.0f, hdrY + 22.0f - text_line_height(24) * 0.5f, 24, 900, WHITE_A(255), 1.4f, 120.0f,
            ALIGN_CENTER);
  text_draw(T("PRIME COLLECTION"), padX + 144.0f, hdrY + 2.0f, 22, 700, WHITE_A(240), 1.6f, 420.0f, ALIGN_LEFT);
  const char *modeSub = M.mode == MCU_MODE_MAIN   ? T("Sacred Timeline · Earth-616 Official Chronology")
                        : M.mode == MCU_MODE_MULTI ? T("Alternate Realities · X-Men, Spider-Man & Multiverse")
                                                   : T("Complete Multiversal Timeline · All Realities Chronological");
  text_draw(modeSub, padX + 144.0f, hdrY + 29.0f, 17, 400, WHITE_A(165), 0.2f, 760.0f, ALIGN_LEFT);

  /* Right: Marathon Progress glass card */
  float pw = 420.0f, ph = 52.0f, px = SB_W - padX - pw, py = hdrY - 2.0f;
  gfx_rrect(px, py, pw, ph, 14.0f, RGBA(12, 12, 20, 195));
  gfx_ring(px, py, pw, ph, 14.0f, 1.0f, WHITE_A(36));
  int pct = M.n > 0 ? (int)((M.watchedCount * 100 + M.n / 2) / M.n) : 0;
  char progTxt[96];
  snprintf(progTxt, sizeof progTxt, "%s  ·  %d / %d (%d%%)", T("Marathon"), M.watchedCount, M.n, pct);
  text_draw(progTxt, px + 18.0f, py + 8.0f, 17, 600, WHITE_A(235), 0, pw - 36.0f, ALIGN_LEFT);
  float bx = px + 18.0f, by = py + 35.0f, bw = pw - 36.0f, bh = 7.0f;
  gfx_rrect(bx, by, bw, bh, 3.5f, WHITE_A(28));
  if (M.progAnim > 0.005f) {
    uint32_t barL = M.mode == MCU_MODE_MULTI ? RGB(168, 85, 247) : RGB(245, 198, 92);
    uint32_t barR = M.mode == MCU_MODE_MAIN ? RGB(255, 242, 190) : RGB(34, 211, 238);
    gfx_rrect_h(bx, by, fmaxf(bh, bw * M.progAnim), bh, 3.5f, barL, barR);
  }

  /* ---- Dual Filter Bar (Zone 0): 3 Dimension Modes | Media Toggle | Jump Next ---- */
  float barY = 172.0f, pillH = 48.0f, x = padX;
  const char *mediaLbl = M.media == MCU_MEDIA_MOVIES ? T("Movies only")
                         : M.media == MCU_MEDIA_SERIES ? T("Series only")
                                                       : T("Movies & Series");
  const char *labels[5] = {
    T("Complete Multiverse"),
    T("Main Universe (616)"),
    T("Navigating Multiverse"),
    mediaLbl,
    T("Next unwatched")
  };
  for (int i = 0; i < 5; i++) {
    if (i == 3) {
      gfx_rect(x + 4.0f, barY + 10.0f, 1.5f, pillH - 20.0f, WHITE_A(48));
      x += 22.0f;
    }
    char txt[96];
    if (i == 3)
      snprintf(txt, sizeof txt, "%s  \xe2\x96\xb8", labels[i]);
    else if (i == 4)
      snprintf(txt, sizeof txt, "\xe2\x96\xb6  %s", labels[i]);
    else
      snprintf(txt, sizeof txt, "%s", labels[i]);
    float tw = text_width(txt, 20, 600, 0);
    float w = tw + 40.0f;
    int foc = !topNav.active && M.zone == 0 && M.barIdx == i;
    int active = (i < 3 && M.mode == i) || (i == 3 && M.media != MCU_MEDIA_ALL);

    uint32_t acc = i == 1 ? RGB(245, 198, 92) : i == 2 ? RGB(168, 85, 247) : i == 0 ? RGB(56, 189, 248) : WHITE_A(255);
    uint32_t bg = foc ? WHITE_A(248) : active ? col_alpha(acc, 0.24f) : RGBA(16, 16, 26, 185);
    uint32_t fg = foc ? RGB(10, 10, 16) : WHITE_A(active ? 255 : 205);
    gfx_rrect(x, barY, w, pillH, pillH * 0.5f, bg);
    if (!foc)
      gfx_ring(x, barY, w, pillH, pillH * 0.5f, active ? 1.8f : 1.1f, active ? col_alpha(acc, 0.85f) : WHITE_A(44));
    text_draw(txt, x + w * 0.5f, barY + (pillH - text_line_height(20)) * 0.5f, 20, foc || active ? 700 : 500, fg, 0,
              w - 16.0f, ALIGN_CENTER);
    hit_add(x, barY, w, pillH, h_bar_foc, h_bar_act, i, 0);
    x += w + 14.0f;
  }

  /* ---- Focused Chronological Context Strip (y = 234..306) ---- */
  float ctxY = 234.0f, ctxH = 72.0f, ctxW = SB_W - padX * 2.0f;
  if (M.idx >= 0 && M.idx < M.n) {
    const McuEntry *e = M.view[M.idx];
    const Item *it = &M.items[M.idx];
    uint32_t ac = entry_accent(e);
    gfx_rrect(padX, ctxY, ctxW, ctxH, 16.0f, RGBA(12, 13, 22, 205));
    gfx_ring(padX, ctxY, ctxW, ctxH, 16.0f, 1.0f, col_alpha(ac, 0.45f));
    gfx_rrect(padX + 12.0f, ctxY + 14.0f, 5.0f, ctxH - 28.0f, 2.5f, ac);

    char num[16];
    snprintf(num, sizeof num, "#%02d", M.idx + 1);
    gfx_rrect(padX + 28.0f, ctxY + 16.0f, 64.0f, 40.0f, 10.0f, col_alpha(ac, 0.22f));
    gfx_ring(padX + 28.0f, ctxY + 16.0f, 64.0f, 40.0f, 10.0f, 1.2f, col_alpha(ac, 0.72f));
    text_draw(num, padX + 60.0f, ctxY + 36.0f - text_line_height(22) * 0.5f, 22, 800, WHITE_A(255), 0, 60.0f,
              ALIGN_CENTER);

    float tx = padX + 108.0f;
    text_draw(e->title, tx, ctxY + 11.0f, 26, 700, WHITE_A(255), -0.3f, ctxW - 460.0f, ALIGN_LEFT);
    char meta[192];
    snprintf(meta, sizeof meta, "%s: %s   \xc2\xb7   %s   \xc2\xb7   %s", T("Timeline"), e->timelineYear, e->universe,
             e->era);
    text_draw(meta, tx, ctxY + 42.0f, 17, 500, col_alpha(ac, 0.95f), 0, ctxW - 460.0f, ALIGN_LEFT);

    /* Right badges: Type + Release Year + Watched + Trakt Rating */
    float rx = padX + ctxW - 18.0f;
    int isSer = !strcmp(e->type, "series");
    char typeTag[48];
    snprintf(typeTag, sizeof typeTag, "%s · %s", T(isSer ? "Series" : "Movie"), e->releaseYear);
    float tw1 = text_width(typeTag, 17, 600, 0) + 28.0f;
    rx -= tw1;
    gfx_rrect(rx, ctxY + 19.0f, tw1, 34.0f, 17.0f, WHITE_A(22));
    text_draw(typeTag, rx + tw1 * 0.5f, ctxY + 36.0f - text_line_height(17) * 0.5f, 17, 600, WHITE_A(230), 0,
              tw1 - 12.0f, ALIGN_CENTER);

    int watched = traktrows_effective_item_watched(it, lib_is_marked_watched(it));
    if (watched) {
      const char *wlb = T("Watched");
      float ww = text_width(wlb, 17, 700, 0) + 42.0f;
      rx -= ww + 10.0f;
      gfx_rrect(rx, ctxY + 19.0f, ww, 34.0f, 17.0f, RGBA(16, 185, 129, 215));
      icon_draw("check", rx + 12.0f, ctxY + 27.0f, 18.0f, WHITE_A(255));
      text_draw(wlb, rx + 34.0f, ctxY + 36.0f - text_line_height(17) * 0.5f, 17, 700, WHITE_A(255), 0, ww - 38.0f,
                ALIGN_LEFT);
    }
    if (traktrows_available()) {
      int rt = traktrows_rating_of(it->id, isSer ? TRAKT_SCOPE_SHOW : TRAKT_SCOPE_MOVIE, 0, 0);
      if (rt > 0) {
        char rtxt[16];
        if (rt % 2 == 0)
          snprintf(rtxt, sizeof rtxt, "%d", rt / 2);
        else
          snprintf(rtxt, sizeof rtxt, "%d.5", rt / 2);
        float rw = text_width(rtxt, 17, 700, 0) + 40.0f;
        rx -= rw + 10.0f;
        gfx_rrect(rx, ctxY + 19.0f, rw, 34.0f, 17.0f, RGBA(255, 255, 255, 28));
        gfx_ring(rx, ctxY + 19.0f, rw, 34.0f, 17.0f, 1.0f, WHITE_A(75));
        icon_draw("lt_star", rx + 12.0f, ctxY + 28.0f, 16.0f, WHITE_A(255));
        text_draw(rtxt, rx + 32.0f, ctxY + 36.0f - text_line_height(17) * 0.5f, 17, 700, WHITE_A(255), 0, rw - 34.0f,
                  ALIGN_LEFT);
      }
    }
  }

  /* ---- 6-Column Chronological Poster Grid ---- */
  float gridTop = 320.0f;
  float gx0 = 92.0f, gy0 = gridTop + 18.0f;
  float cw = 266.0f, ch = 376.0f, cgap = 28.0f, rgap = 36.0f;

  if (M.n == 0) {
    text_draw(T("No titles found for this filter"), SB_W * 0.5f, SB_H * 0.62f, 28, 500, WHITE_A(170), 0, 0,
              ALIGN_CENTER);
    return;
  }

  gfx_clip_push(0, gridTop, SB_W, SB_H - gridTop);
  float scroll = M.gridY.v;
  int firstRow = (int)(scroll / (ch + rgap)) - 1;
  if (firstRow < 0)
    firstRow = 0;
  int lastRow = firstRow + 4;
  int startI = firstRow * MCU_COLS;
  int endI = (lastRow + 1) * MCU_COLS;
  if (endI > M.n)
    endI = M.n;

  /* 2-pass draw so focused zoomed card renders cleanly above its neighbors */
  for (int pass = 0; pass < 2; pass++) {
    for (int i = startI; i < endI; i++) {
      int foc = !topNav.active && M.zone == 1 && M.idx == i;
      if ((pass == 0 && foc) || (pass == 1 && !foc))
        continue;
      int r = i / MCU_COLS, c = i % MCU_COLS;
      float cx = gx0 + c * (cw + cgap);
      float cy = gy0 + r * (ch + rgap) - scroll;
      if (cy + ch < gridTop - 20.0f || cy > SB_H + 50.0f)
        continue;

      const McuEntry *e = M.view[i];
      const Item *it = &M.items[i];
      uint32_t ac = entry_accent(e);
      float sc = foc ? 1.06f : 1.0f;

      gfx_scale_push(sc, sc, cx + cw * 0.5f, cy + ch * 0.5f);
      if (foc)
        gfx_shadow(cx, cy + 12.0f, cw, ch, 16.0f, 34.0f, col_alpha(ac, 0.45f));
      gfx_rrect(cx, cy, cw, ch, 16.0f, RGBA(20, 20, 32, 240));

      char pbuf[512];
      const char *purl = sb_poster_of(it, pbuf, sizeof pbuf);
      GLuint tex = purl && *purl ? img_get_shaped(purl, (int)cw, (int)ch, 16.0f, 1) : 0;
      if (tex)
        gfx_image(tex, cx, cy, cw, ch, 0, WHITE_A(255), 0, 0, 1, 1);
      else
        text_draw_wrapped(e->title, cx + 18.0f, cy + ch * 0.36f, cw - 36.0f, 4, 22, 600, WHITE_A(215), 0, ALIGN_CENTER,
                          28.0f);

      /* Top-left chronological order pill (#01..#96) */
      char rankStr[12];
      snprintf(rankStr, sizeof rankStr, "#%02d", i + 1);
      gfx_rrect(cx + 10.0f, cy + 10.0f, 52.0f, 28.0f, 14.0f, RGBA(10, 10, 18, 212));
      gfx_ring(cx + 10.0f, cy + 10.0f, 52.0f, 28.0f, 14.0f, 1.2f, col_alpha(ac, 0.85f));
      text_draw(rankStr, cx + 36.0f, cy + 24.0f - text_line_height(15) * 0.5f, 15, 800, WHITE_A(250), 0, 48.0f,
                ALIGN_CENTER);

      /* Top-right Trakt Master watched check */
      if (traktrows_effective_item_watched(it, lib_is_marked_watched(it))) {
        gfx_rrect(cx + cw - 42.0f, cy + 10.0f, 32.0f, 32.0f, 16.0f, RGBA(16, 185, 129, 238));
        icon_draw("check", cx + cw - 35.0f, cy + 17.0f, 18.0f, WHITE_A(255));
      }
      /* Trakt star rating pill (shifted below #rank badge) */
      if (traktrows_available()) {
        int tkRt =
            traktrows_rating_of(it->id, !strcmp(it->type, "series") ? TRAKT_SCOPE_SHOW : TRAKT_SCOPE_MOVIE, 0, 0);
        if (tkRt > 0)
          card_trakt_star_badge(cx, cy, cw, tkRt, 1);
      }

      /* Bottom timeline era micro-pill (subtle obsidian gradient) */
      gfx_rrect_v(cx, cy + ch - 58.0f, cw, 58.0f, 16.0f, RGBA(8, 8, 14, 0), RGBA(8, 8, 14, 235));
      char foot[64];
      snprintf(foot, sizeof foot, "%s · %s", e->timelineYear, e->universe);
      text_draw(foot, cx + 14.0f, cy + ch - 29.0f, 14, 600, col_alpha(ac, 0.96f), 0, cw - 28.0f, ALIGN_LEFT);

      if (foc) {
        if (!app_motion_reduced())
          gfx_glare(cx, cy, cw, ch, 16.0f, 0.28f + 0.14f * sinf(M.clockT * 1.2f), WHITE_A(26));
        gfx_ring(cx - 5.0f, cy - 5.0f, cw + 10.0f, ch + 10.0f, 20.0f, 3.6f, col_mix(WHITE_A(255), ac, 0.30f));
      } else {
        gfx_ring(cx, cy, cw, ch, 16.0f, 1.0f, WHITE_A(24));
      }
      gfx_scale_pop();
      hit_add(cx, cy, cw, ch, h_card_foc, h_card_act, i, 0);
    }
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
}

Screen mcuPrimeScreen = { enter, leave, key, tick, draw, focused, NULL, NULL, NULL, NULL, NULL, NULL };
