/* CUSTOM_FORK: CinePaulo fluid monochrome cinema intro animation (60 fps native OpenGL vector geometry).
   Pure velvety obsidian black (#09090B) with zero hard-edged halo artifacts:
   1. The geometric CP monogram draws stroke-by-stroke cleanly at center (C arc -> P stem -> P bowl).
   2. The CP badge glides left, the architectural hairline divider opens, and "Cine" (300) + "Paulo" (800) reveal.
   3. A silky soft-gradient horizontal light line glides along the bottom cinema frame rule while Home loads.
   4. Smooth cinema lens push-through dissolve reveals Home / the profile picker underneath. */
#include "screens/splash.h"
#include "screens/board.h"
#include "core/app.h"
#include "core/form.h"
#include "ui/gfx.h"
#include "ui/text.h"
#include "platform/plat.h"
#include "screens/login.h"
#include "screens/welcome.h"
#include "screens/phone.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>

static int on, waitHome, gone, frames, calm;
static double t0, cap, signedAt, firstDraw, lastDraw, worstGap, worstAt, animStart;
static Timer1 out;
static float frozen = -1, frozenX = -1;

#define MIN_UP 1.60 /* lets the full fluid CinePaulo entrance breathe before revealing Home */
#define BG RGB(0x09, 0x09, 0x0b)
#define EXIT 0.60f
#define WORD_PX 136
#define PI_F 3.14159265f

void splash_start(int waitForHome, double signedInAt) {
  int justSignedIn = signedInAt > 0;
  signedAt = signedInAt;
  on = 1;
  gone = 0;
  calm = 0;
  frames = 0;
  animStart = 0;
  firstDraw = lastDraw = worstGap = worstAt = 0;
  waitHome = waitForHome;
  t0 = justSignedIn ? app_now() - 2 : app_now();
  cap = justSignedIn ? 9.0 : 3.2;
  {
    const char *f = getenv("SB_SPLASH_T");
    frozen = f ? (float)atof(f) : -1;
    f = getenv("SB_SPLASH_X");
    frozenX = f ? (float)atof(f) : -1;
  }
}

static void splash_end(void) {
  if (gone)
    return;
  gone = 1;
  timer_start(&out, signedAt > 0 ? 0.36f : EXIT);
  app_splash_done = 1;
  fprintf(
      stderr,
      "[start] CinePaulo ready in %.0f ms, first frame at %.0f ms, %d frames, worst gap %.0f ms at %.0f ms\n",
      (app_now() - t0) * 1000, (animStart - t0) * 1000, frames, worstGap * 1000, worstAt * 1000);
  if (waitHome)
    app_reveal_start();
  if (signedAt > 0)
    welcome_open_now();
}

int splash_up(void) {
  return on;
}
int splash_covers(void) {
  return on && !gone && frozenX < 0 && form_touch();
}
int splash_signed_in(void) {
  return on && signedAt > 0;
}

static int home_in(void) {
  return form_touch() ? calm >= 4 : board_home_ready();
}

void splash_tick(float dt) {
  if (!on || frozen >= 0)
    return;
  if (gone) {
    if (timer_tick(&out, dt) >= 1 && !out.on)
      on = 0;
    return;
  }
  double el = app_now() - t0;
  if (form_touch())
    calm = SCR == SCR_HOME && phone_pictures_in() ? calm + 1 : 0;
  if (signedAt <= 0 && el < cap && (!animStart || app_now() - animStart < MIN_UP))
    return;
  if (el < MIN_UP || (waitHome && el < cap && (!home_in() || (signedAt > 0 && !welcome_ready()))))
    return;
  splash_end();
}

static float clamp01(float v) {
  return v < 0 ? 0 : v > 1 ? 1 : v;
}

/* Soft horizontal feathered hairline (0 -> center alpha -> 0, zero hard edges) */
static void soft_rule_draw(float cx, float y, float w, float h, uint32_t c, float alpha) {
  if (w <= 2.0f || alpha <= 0.002f)
    return;
  float x0 = cx - w * 0.5f, x1 = cx - w * 0.18f, x2 = cx + w * 0.18f, x3 = cx + w * 0.5f;
  uint32_t c0 = col_alpha(c, 0), c1 = col_alpha(c, alpha);
  float px1[4] = { x0, x1, x1, x0 }, py[4] = { y, y, y + h, y + h };
  uint32_t q1[4] = { c0, c1, c1, c0 };
  gfx_quad_pts(px1, py, q1);
  float px2[4] = { x1, x2, x2, x1 };
  uint32_t q2[4] = { c1, c1, c1, c1 };
  gfx_quad_pts(px2, py, q2);
  float px3[4] = { x2, x3, x3, x2 };
  uint32_t q3[4] = { c1, c0, c0, c1 };
  gfx_quad_pts(px3, py, q3);
}

/* Smooth anti-aliased annular arc from a0 to a1 (radians, 0 = right, clockwise on screen) */
static void arc_draw(float cx, float cy, float r0, float r1, float a0, float a1, uint32_t c) {
  if (a1 <= a0 || r1 <= r0)
    return;
  float f = 1.2f / gfx_scale(), span = a1 - a0;
  int full = 96;
  int n = (int)(span / (2 * PI_F) * full) + 2;
  float rr[4] = { r0 - f > 0 ? r0 - f : 0, r0, r1, r1 + f };
  uint32_t cc[4] = { col_alpha(c, 0), c, c, col_alpha(c, 0) };
  float pc = cosf(a0), ps = sinf(a0);
  for (int i = 1; i <= n; i++) {
    float a = a0 + span * i / n, nc = cosf(a), ns = sinf(a);
    for (int j = 0; j < 3; j++) {
      if (rr[j + 1] <= rr[j])
        continue;
      float px[4] = { cx + rr[j] * pc, cx + rr[j] * nc, cx + rr[j + 1] * nc, cx + rr[j + 1] * pc },
            py[4] = { cy + rr[j] * ps, cy + rr[j] * ns, cy + rr[j + 1] * ns, cy + rr[j + 1] * ps };
      uint32_t q[4] = { cc[j], cc[j], cc[j + 1], cc[j + 1] };
      gfx_quad_pts(px, py, q);
    }
    pc = nc;
    ps = ns;
  }
}

/* Draw the exact architectural CP monogram inside square box centered at (cx, cy) of side `box`.
   Continuous stroke choreography: C sweeps cleanly, P stem rises bottom->top, then P bowl sweeps
   from the top of the stem around and back into the stem (zero floating fragments). */
static void cp_mark_draw(float cx, float cy, float box, float cProg, float pStem, float pBowl, float frameA,
                         uint32_t col) {
  if (frameA > 0.002f) {
    float x = cx - box * 0.5f, y = cy - box * 0.5f, rad = box * 0.23f;
    gfx_rrect(x, y, box, box, rad, col_alpha(RGB(0x14, 0x14, 0x19), frameA * 0.94f));
    gfx_ring(x, y, box, box, rad, fmaxf(1.5f, box * 0.014f), col_alpha(col, frameA * 0.26f));
  }
  float s = (box * 0.74f) / 384.0f;
  float ox = cx - 254.0f * s;
  float oy = cy - 256.0f * s;

  /* 1. Geometric 'C' arc: center (182, 256), r_out=118, r_in=80, angles 48° -> 312° */
  if (cProg > 0.002f) {
    float a0 = 48.0f * PI_F / 180.0f;
    float a1 = a0 + (264.0f * PI_F / 180.0f) * clamp01(cProg);
    arc_draw(ox + 182.0f * s, oy + 256.0f * s, 80.0f * s, 118.0f * s, a0, a1, col);
  }

  /* 2. Geometric 'P' vertical stem: x=284..322, y=138..374 (rises cleanly bottom -> top) */
  if (pStem > 0.002f) {
    float st = clamp01(pStem);
    float fullH = 236.0f * s;
    float curH = fullH * st;
    gfx_rect(ox + 284.0f * s, oy + 374.0f * s - curH, 38.0f * s, curH, col);
  }

  /* 3. Geometric 'P' bowl: continuous extension from top of stem -> right arc -> return bar */
  if (pBowl > 0.002f) {
    float bp = clamp01(pBowl);
    float barP = clamp01(bp / 0.24f);
    float arcP = clamp01((bp - 0.22f) / 0.56f);
    float botP = clamp01((bp - 0.76f) / 0.24f);
    gfx_rect(ox + 322.0f * s, oy + 138.0f * s, 51.0f * s * barP, 38.0f * s, col);
    if (arcP > 0.002f) {
      float b0 = -0.5f * PI_F;
      float b1 = b0 + PI_F * arcP;
      arc_draw(ox + 373.0f * s, oy + 209.0f * s, 33.0f * s, 71.0f * s, b0, b1, col);
    }
    if (botP > 0.002f) {
      float bw = 51.0f * s * botP;
      gfx_rect(ox + 373.0f * s - bw, oy + 242.0f * s, bw, 38.0f * s, col);
    }
  }
}

static void lockup_metrics(int px, float *badgeS, float *gap1, float *gap2, float *wCine, float *wPaulo, float *totW) {
  float bs = px * 1.12f;
  float g1 = px * 0.28f;
  float g2 = px * 0.28f;
  float wc = text_width("Cine", px, 300, -px * 0.02f);
  float wp = text_width("Paulo", px, 800, -px * 0.02f);
  if (badgeS)
    *badgeS = bs;
  if (gap1)
    *gap1 = g1;
  if (gap2)
    *gap2 = g2;
  if (wCine)
    *wCine = wc;
  if (wPaulo)
    *wPaulo = wp;
  if (totW)
    *totW = bs + g1 + 2.0f + g2 + wc + wp;
}

float splash_wordmark_width(int px) {
  float tot = 0;
  lockup_metrics(px, NULL, NULL, NULL, NULL, NULL, &tot);
  return tot;
}

float splash_wordmark_draw(float x, float y, int px, uint32_t c) {
  float bs, g1, g2, wc, wp, tot;
  lockup_metrics(px, &bs, &g1, &g2, &wc, &wp, &tot);
  float cy = y + bs * 0.5f;
  cp_mark_draw(x + bs * 0.5f, cy, bs, 1.0f, 1.0f, 1.0f, 1.0f, c);
  float divX = x + bs + g1;
  float divW = fmaxf(1.5f, px * 0.022f);
  gfx_rect(divX, cy - bs * 0.34f, divW, bs * 0.68f, col_alpha(c, 0.24f));
  float tx = divX + divW + g2;
  float lh = text_line_height(px);
  float ty = cy - lh * 0.51f;
  text_draw("Cine", tx, ty, px, 300, col_alpha(c, 0.86f), -px * 0.02f, 0, ALIGN_LEFT);
  text_draw("Paulo", tx + wc, ty, px, 800, c, -px * 0.02f, 0, ALIGN_LEFT);
  return tot;
}

static int word_px(void) {
  if (!form_touch())
    return WORD_PX;
  static float forW = -1;
  static int px;
  if (forW == SB_W)
    return px;
  forW = SB_W;
  float room = SB_W * 0.78f;
  px = WORD_PX;
  while (px > 26 && splash_wordmark_width(px) > room)
    px -= px > 54 ? 4 : 1;
  return px;
}

void splash_draw(void) {
  if (!on)
    return;
  {
    double n = app_now();
    if (!gone)
      frames++;
    if (!firstDraw)
      firstDraw = n;
    if (!animStart && frames >= 2 && (n - lastDraw < 0.04 || n - firstDraw > 0.45)) {
      animStart = n;
    }
    if (lastDraw > 0 && !gone && animStart && animStart != n && n - lastDraw > worstGap) {
      worstGap = n - lastDraw;
      worstAt = lastDraw - animStart;
    }
    lastDraw = n;
  }

  float x = frozenX >= 0 ? frozenX : gone ? timer_x(&out) : 0;
  if (signedAt > 0) {
    gfx_opacity_push(1 - ease_apply(EASE_CSS_EASE, x));
    gfx_rect(0, 0, SB_W, SB_H, BG);
    login_backdrop_draw();
    login_loading_draw(signedAt, 1);
    gfx_opacity_pop();
    return;
  }

  float t = frozen >= 0 ? frozen : animStart > 0 ? (float)(app_now() - animStart) : 0;
  int px = word_px();
  float bs, g1, g2, wc, wp, tot;
  lockup_metrics(px, &bs, &g1, &g2, &wc, &wp, &tot);
  float cx = SB_W * 0.5f, cy = SB_H * 0.5f;

  float exitFade = x > 0 ? (1.0f - ease_apply(EASE_CSS_EASE, x)) : 1.0f;
  float exitWordA = x > 0 ? (1.0f - ease_apply(EASE_OUT, clamp01(x / 0.70f))) : 1.0f;
  float exitScale = x > 0 ? (1.0f + 0.13f * ease_apply(EASE_IN_OUT, x)) : 1.0f;

  /* Pure seamless obsidian cinema canvas (zero banding or flat disc rings) */
  if (exitFade > 0.002f)
    gfx_rect(0, 0, SB_W, SB_H, col_alpha(BG | 0xff000000u, exitFade));

  if (exitWordA <= 0.002f)
    return;

  /* Phase 1 (0.00..0.54s): Continuous stroke-by-stroke CP monogram draw at center */
  float cProg = ease_apply(EASE_OUT, clamp01(t / 0.36f));
  float pStem = ease_apply(EASE_OUT, clamp01((t - 0.14f) / 0.18f));
  float pBowl = ease_apply(EASE_OUT, clamp01((t - 0.30f) / 0.24f));

  /* Phase 2 (0.48..1.16s): Smooth glide left + hairline divider + Cine & Paulo reveal */
  float slideK = ease_apply(EASE_SNAP, clamp01((t - 0.48f) / 0.56f));
  float frameA = ease_apply(EASE_OUT, clamp01((t - 0.44f) / 0.38f));
  float divK = ease_apply(EASE_OUT, clamp01((t - 0.54f) / 0.34f));
  float cineK = ease_apply(EASE_OUT, clamp01((t - 0.58f) / 0.46f));
  float pauloK = ease_apply(EASE_OUT, clamp01((t - 0.68f) / 0.48f));
  float ruleK = ease_apply(EASE_OUT, clamp01((t - 0.32f) / 0.74f));

  float leftX = cx - tot * 0.5f;
  float markCx = cx + (leftX + bs * 0.5f - cx) * slideK;
  float markScale = 1.15f - 0.15f * slideK;

  gfx_opacity_push(exitWordA);
  gfx_scale_push(exitScale, exitScale, cx, cy);

  /* Soft feathered anamorphic cinema frame hairlines (scaled proportionally for both TV and phones) */
  if (ruleK > 0.002f) {
    float rw = fminf(SB_W * 0.88f, tot + px * 1.8f) * ruleK;
    soft_rule_draw(cx, cy - bs * 0.86f, rw, 1.5f, WHITE_A(255), 0.16f * ruleK);
    soft_rule_draw(cx, cy + bs * 0.86f, rw, 1.5f, WHITE_A(255), 0.16f * ruleK);
    /* Phase 3 (1.10..1.78s): Silky feathered light pulse gliding along the lower cinema hairline */
    if (t > 1.10f && t < 1.85f) {
      float sp = clamp01((t - 1.10f) / 0.68f);
      float gx = (cx - tot * 0.48f) + tot * 0.96f * ease_apply(EASE_IN_OUT, sp);
      soft_rule_draw(gx, cy + bs * 0.855f, px * 1.6f, 2.5f, WHITE_A(255), sinf(sp * PI_F) * 0.55f);
    }
  }

  /* Architectural CP Monogram */
  cp_mark_draw(markCx, cy, bs * markScale, cProg, pStem, pBowl, frameA, WHITE_A(255));

  /* Vertical hairline divider */
  float divX = leftX + bs + g1;
  float divW = fmaxf(2.0f, px * 0.020f);
  if (divK > 0.002f) {
    float dh = bs * 0.70f * divK;
    gfx_rect(divX, cy - dh * 0.5f, divW, dh, col_alpha(WHITE_A(255), 0.24f * divK));
  }

  /* Clipped smooth reveal of "Cine" (300) + "Paulo" (800) sliding out from behind the divider */
  float tx = divX + divW + g2;
  float lh = text_line_height(px);
  float ty = cy - lh * 0.51f;
  if (cineK > 0.002f) {
    gfx_clip_push(divX + divW, cy - bs, wc + wp + px, bs * 2.0f);
    float cOff = (1.0f - cineK) * (px * 0.34f);
    text_draw("Cine", tx - cOff, ty, px, 300, col_alpha(RGB(0xdc, 0xdc, 0xe2), cineK), -px * 0.02f, 0, ALIGN_LEFT);
    if (pauloK > 0.002f) {
      float pOff = (1.0f - pauloK) * (px * 0.42f);
      text_draw("Paulo", tx + wc - pOff, ty, px, 800, col_alpha(WHITE_A(255), pauloK), -px * 0.02f, 0, ALIGN_LEFT);
    }
    gfx_clip_pop();
  }

  gfx_scale_pop();
  gfx_opacity_pop();
}
