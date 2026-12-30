/* CUSTOM_FORK: CinePaulo v4.22.0 — Apple-inspired monochrome cinema identity & 60fps 4-Act entrance animation.
   - Crisp 4x-supersampled disjoint alpha textures loaded synchronously once (zero async pop-in, zero overlap seams):
     brand_play.png (Play core), brand_p.png (concentric P seal), brand_c.png (outer concentric C ring), splashicon.png.
   - Act I   (0.00..0.58s): Luminous white Play Prism ignites dead-center inside a delicate optical viewfinder ring,
                            then smoothly inverts into the negative-space heart of the concentric P seal.
   - Act II  (0.22..0.92s): Concentric P (+32 deg -> 0) and outer C ring (-46 deg -> 0) counter-rotate into watchmaker
                            focus lock, releasing twin concentric aperture ripples and an equatorial light needle.
   - Act III (0.96..2.28s): Locked CP seal glides left; feathered architectural divider blooms; "Cine" (300) + "Paulo"
                            (800) reveal cleanly behind a dynamic clip edge with Apple optical tracking convergence;
                            opposed dual specular light pulses sweep along the 2.39:1 anamorphic framing hairlines.
   - Act IV  (Exit 0.68s):  Silky cinema lens push-through dissolve reveals the Profile Picker / Home underneath. */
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
#include "stb_image.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>

static int on, waitHome, gone, frames, calm;
static double t0, cap, signedAt, firstDraw, lastDraw, worstGap, worstAt, animStart;
static Timer1 out;
static float frozen = -1, frozenX = -1;

#define MIN_UP 2.30 /* lets the full 4-Act concentric cinema lens reveal breathe smoothly */
#define BG RGB(0x05, 0x05, 0x07)
#define EXIT 0.68f
#define WORD_PX 132
#define PI_F 3.14159265f

/* Master 512x512 concentric CP seal ink metrics: pure circle R=204 centered at (256, 256) -> diameter=408px (1:1).
   Drawing the 512x512 texture at quad side = visualDiameter * CP_QUAD_SCALE yields exact visual ink diameter. */
#define CP_INK_ASPECT 1.0f
#define CP_QUAD_SCALE (512.0f / 408.0f)

static GLuint texMarkHi, texMarkLo, texC, texP, texPlay;
static int brandTexTried;

static unsigned char *read_asset_alpha(const char *relName, int *outW, int *outH) {
  char path[1100];
  snprintf(path, sizeof path, "%s/%s", plat_asset_dir(), relName);
  FILE *f = fopen(path, "rb");
  if (!f)
    return NULL;
  if (fseek(f, 0, SEEK_END) != 0) {
    fclose(f);
    return NULL;
  }
  long sz = ftell(f);
  if (sz <= 0 || sz > 4 * 1024 * 1024) {
    fclose(f);
    return NULL;
  }
  rewind(f);
  unsigned char *buf = (unsigned char *)malloc((size_t)sz);
  if (!buf) {
    fclose(f);
    return NULL;
  }
  size_t got = fread(buf, 1, (size_t)sz, f);
  fclose(f);
  int w = 0, h = 0, ch = 0;
  unsigned char *rgba = stbi_load_from_memory(buf, (int)got, &w, &h, &ch, 4);
  free(buf);
  if (!rgba || w <= 0 || h <= 0) {
    if (rgba)
      stbi_image_free(rgba);
    return NULL;
  }
  unsigned char *a = (unsigned char *)malloc((size_t)w * (size_t)h);
  if (!a) {
    stbi_image_free(rgba);
    return NULL;
  }
  size_t n = (size_t)w * (size_t)h;
  for (size_t i = 0; i < n; i++)
    a[i] = rgba[i * 4 + 3];
  stbi_image_free(rgba);
  *outW = w;
  *outH = h;
  return a;
}

static GLuint alpha_downsample_box4(const unsigned char *src, int w, int h) {
  if (!src || w < 4 || h < 4)
    return 0;
  int dw = w / 4, dh = h / 4;
  unsigned char *dst = (unsigned char *)malloc((size_t)dw * (size_t)dh);
  if (!dst)
    return 0;
  for (int y = 0; y < dh; y++) {
    for (int x = 0; x < dw; x++) {
      unsigned sum = 0;
      for (int ky = 0; ky < 4; ky++) {
        const unsigned char *row = src + (size_t)(y * 4 + ky) * (size_t)w + (size_t)(x * 4);
        sum += row[0] + row[1] + row[2] + row[3];
      }
      dst[(size_t)y * (size_t)dw + (size_t)x] = (unsigned char)((sum + 8) >> 4);
    }
  }
  GLuint t = gfx_tex_create(dst, dw, dh, 1, 1);
  free(dst);
  return t;
}

static void brand_tex_ensure(void) {
  if (brandTexTried)
    return;
  brandTexTried = 1;
  int w = 0, h = 0;
  unsigned char *a = read_asset_alpha("splashicon.png", &w, &h);
  if (a) {
    texMarkHi = gfx_tex_create(a, w, h, 1, 1);
    texMarkLo = alpha_downsample_box4(a, w, h);
    free(a);
  }
  a = read_asset_alpha("brand_c.png", &w, &h);
  if (a) {
    texC = gfx_tex_create(a, w, h, 1, 1);
    free(a);
  }
  a = read_asset_alpha("brand_p.png", &w, &h);
  if (a) {
    texP = gfx_tex_create(a, w, h, 1, 1);
    free(a);
  }
  a = read_asset_alpha("brand_play.png", &w, &h);
  if (a) {
    texPlay = gfx_tex_create(a, w, h, 1, 1);
    free(a);
  }
}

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
  cap = justSignedIn ? 9.0 : 4.2;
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

/* Smooth quintic Apple-style deceleration (zero overshoot bounce, velvety settle) */
static float ease_quint_out(float u) {
  u = clamp01(u);
  float m = 1.0f - u;
  return 1.0f - m * m * m * m * m;
}

/* Smooth symmetric quintic S-curve for editorial choreography glides */
static float ease_quint_io(float u) {
  u = clamp01(u);
  if (u < 0.5f)
    return 16.0f * u * u * u * u * u;
  float m = -2.0f * u + 2.0f;
  return 1.0f - 0.5f * m * m * m * m * m;
}

/* Soft horizontal feathered hairline (0 -> center alpha -> 0, zero hard ends) */
static void soft_hrule_draw(float cx, float y, float w, float h, uint32_t c, float alpha) {
  if (w <= 2.0f || alpha <= 0.002f)
    return;
  float x0 = cx - w * 0.5f, x1 = cx - w * 0.16f, x2 = cx + w * 0.16f, x3 = cx + w * 0.5f;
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

/* Soft vertical feathered architectural divider (0 -> center alpha -> 0) */
static void soft_vrule_draw(float x, float cy, float w, float h, uint32_t c, float alpha) {
  if (h <= 2.0f || alpha <= 0.002f)
    return;
  float y0 = cy - h * 0.5f, y1 = cy - h * 0.22f, y2 = cy + h * 0.22f, y3 = cy + h * 0.5f;
  uint32_t c0 = col_alpha(c, 0), c1 = col_alpha(c, alpha);
  float px[4] = { x, x + w, x + w, x };
  float py1[4] = { y0, y0, y1, y1 };
  uint32_t q1[4] = { c0, c0, c1, c1 };
  gfx_quad_pts(px, py1, q1);
  float py2[4] = { y1, y1, y2, y2 };
  uint32_t q2[4] = { c1, c1, c1, c1 };
  gfx_quad_pts(px, py2, q2);
  float py3[4] = { y2, y2, y3, y3 };
  uint32_t q3[4] = { c1, c1, c0, c0 };
  gfx_quad_pts(px, py3, q3);
}

/* Soft diagonal studio specular light veil sweeping cleanly across a horizontal band */
static void studio_sheen_draw(float cx, float y0, float y1, float bandW, float slant, uint32_t c, float alpha) {
  if (bandW <= 2.0f || alpha <= 0.002f)
    return;
  float hw = bandW * 0.5f;
  uint32_t c0 = col_alpha(c, 0), c1 = col_alpha(c, alpha);
  float pxL[4] = { cx - hw + slant, cx + slant, cx - slant, cx - hw - slant };
  float py[4] = { y0, y0, y1, y1 };
  uint32_t qL[4] = { c0, c1, c1, c0 };
  gfx_quad_pts(pxL, py, qL);
  float pxR[4] = { cx + slant, cx + hw + slant, cx + hw - slant, cx - slant };
  uint32_t qR[4] = { c1, c0, c0, c1 };
  gfx_quad_pts(pxR, py, qR);
}

/* Crisp bare concentric CP Play-Prism seal from 4x-supersampled alpha texture (zero seams, zero box) */
static void cp_monogram_draw(float cx, float cy, float visualD, uint32_t col) {
  brand_tex_ensure();
  float q = visualD * CP_QUAD_SCALE;
  GLuint t = (visualD <= 72.0f && texMarkLo) ? texMarkLo : texMarkHi;
  if (t) {
    gfx_alpha_tex(t, cx - q * 0.5f, cy - q * 0.5f, q, q, col);
    return;
  }
  gfx_ring(cx - visualD * 0.5f, cy - visualD * 0.5f, visualD, visualD, visualD * 0.5f, fmaxf(2.0f, visualD * 0.14f),
           col);
}

static void lockup_metrics(int px, float *markH, float *markW, float *gap1, float *gap2, float *divW, float *wCine,
                           float *wPaulo, float *totW) {
  float mh = px * 1.06f;
  float mw = mh * CP_INK_ASPECT;
  float g1 = px * 0.27f;
  float dw = fmaxf(1.5f, px * 0.018f);
  float g2 = px * 0.28f;
  float trk = -px * 0.022f;
  float wc = text_width("Cine", px, 300, trk);
  float wp = text_width("Paulo", px, 800, trk);
  if (markH)
    *markH = mh;
  if (markW)
    *markW = mw;
  if (gap1)
    *gap1 = g1;
  if (gap2)
    *gap2 = g2;
  if (divW)
    *divW = dw;
  if (wCine)
    *wCine = wc;
  if (wPaulo)
    *wPaulo = wp;
  if (totW)
    *totW = mw + g1 + dw + g2 + wc + wp;
}

float splash_wordmark_width(int px) {
  float tot = 0;
  lockup_metrics(px, NULL, NULL, NULL, NULL, NULL, NULL, NULL, &tot);
  return tot;
}

/* Pure monochrome horizontal lockup: floating concentric CP | CinePaulo (Profile Picker, TV Login, Phone Login) */
float splash_wordmark_draw(float x, float y, int px, uint32_t c) {
  float mh, mw, g1, g2, dw, wc, wp, tot;
  lockup_metrics(px, &mh, &mw, &g1, &g2, &dw, &wc, &wp, &tot);
  float cy = y + mh * 0.5f;
  cp_monogram_draw(x + mw * 0.5f, cy, mh, c);
  float divX = x + mw + g1;
  soft_vrule_draw(divX, cy, dw, mh * 0.72f, c, 0.34f);
  float tx = divX + dw + g2;
  float lh = text_line_height(px);
  float ty = cy - lh * 0.50f;
  float trk = -px * 0.022f;
  text_draw("Cine", tx, ty, px, 300, col_alpha(c, 0.86f), trk, 0, ALIGN_LEFT);
  text_draw("Paulo", tx + wc, ty, px, 800, c, trk, 0, ALIGN_LEFT);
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
  brand_tex_ensure();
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
  float mh, mw, g1, g2, dw, wc, wp, tot;
  lockup_metrics(px, &mh, &mw, &g1, &g2, &dw, &wc, &wp, &tot);
  float cx = SB_W * 0.5f, cy = SB_H * 0.5f;

  float exitFade = x > 0 ? (1.0f - ease_apply(EASE_CSS_EASE, x)) : 1.0f;
  float exitWordA = x > 0 ? (1.0f - ease_quint_out(clamp01(x / 0.72f))) : 1.0f;
  float exitScale = x > 0 ? (1.0f + 0.080f * ease_quint_io(x)) : 1.0f;

  /* Act I (0.00..0.58s): Play Core ignition + smooth negative-space inversion */
  float playIn = ease_quint_out(clamp01(t / 0.34f));
  float playOut = 1.0f - ease_quint_out(clamp01((t - 0.26f) / 0.36f));
  float playA = playIn * playOut;
  float vfU = clamp01(t / 0.68f);
  float vfA = sinf(vfU * PI_F) * 0.22f;

  /* Act II (0.22..0.92s): Counter-rotating concentric P (+32 deg -> 0) & C (-46 deg -> 0) focus lock */
  float pK = ease_quint_out(clamp01((t - 0.22f) / 0.60f));
  float cK = ease_quint_out(clamp01((t - 0.30f) / 0.62f));

  /* Optical Lock Pulse (0.74..1.38s): twin aperture shockwave rings + equatorial lens-flare needle */
  float rip1U = clamp01((t - 0.74f) / 0.60f);
  float rip2U = clamp01((t - 0.82f) / 0.56f);
  float needleU = clamp01((t - 0.72f) / 0.54f);
  float needleA = (t > 0.72f && t < 1.28f) ? sinf(needleU * PI_F) : 0.0f;
  needleA *= needleA;

  /* Act III (0.94..2.28s): Editorial glide + hairline bloom + optical tracking convergence + dual light sweeps */
  float glideK = ease_quint_io(clamp01((t - 0.94f) / 0.64f));
  float divK = ease_quint_out(clamp01((t - 1.10f) / 0.40f));
  float cineK = ease_quint_out(clamp01((t - 1.16f) / 0.60f));
  float pauloK = ease_quint_out(clamp01((t - 1.26f) / 0.58f));
  float ruleK = ease_quint_out(clamp01((t - 0.70f) / 0.88f));
  float sweepU = clamp01((t - 1.52f) / 0.74f);
  float sweepA = (t > 1.52f && t < 2.28f) ? sinf(sweepU * PI_F) : 0.0f;

  float leftX = cx - tot * 0.5f;
  float markCx = cx + (leftX + mw * 0.5f - cx) * glideK;
  float markScale = 1.22f - 0.22f * glideK;
  float sealD = mh * markScale;

  /* Stage: velvety theater obsidian + overhead zenith light + focal breathing bloom behind emblem */
  if (exitFade > 0.002f) {
    gfx_rect(0, 0, SB_W, SB_H, col_alpha(BG | 0xff000000u, exitFade));
    float spotK = ease_quint_out(clamp01(t / 1.05f)) * exitFade;
    if (spotK > 0.002f) {
      float sw = SB_W * 1.18f, sh = SB_H * 1.28f;
      gfx_alpha_tex(gfx_radial_tex(), cx - sw * 0.5f, cy - sh * 0.74f, sw, sh,
                    col_alpha(RGB(0xd8, 0xdc, 0xee), 0.072f * spotK));
    }
    /* Dynamic studio focal halo breathing behind the concentric CP emblem */
    float haloPeak = 0.055f + 0.085f * sinf(clamp01((t - 0.30f) / 0.90f) * PI_F);
    float haloA = ease_quint_out(clamp01(t / 0.45f)) * haloPeak * exitFade;
    if (haloA > 0.002f) {
      float hd = sealD * 3.4f;
      gfx_alpha_tex(gfx_radial_tex(), markCx - hd * 0.5f, cy - hd * 0.5f, hd, hd,
                    col_alpha(RGB(0xe6, 0xe8, 0xf6), haloA));
    }
  }

  if (exitWordA <= 0.002f)
    return;

  gfx_opacity_push(exitWordA);
  gfx_scale_push(exitScale, exitScale, cx, cy);

  /* Optical viewfinder calibration ring (Act I) */
  if (vfA > 0.003f) {
    float vr = sealD * (1.26f - 0.16f * ease_quint_out(vfU));
    gfx_ring(markCx - vr * 0.5f, cy - vr * 0.5f, vr, vr, vr * 0.5f, 1.5f, col_alpha(WHITE_A(255), vfA));
  }

  /* Twin concentric aperture shockwave ripples at the exact C+P focus lock moment */
  if (rip1U > 0.002f && rip1U < 0.998f) {
    float r1E = ease_quint_out(rip1U);
    float d1 = sealD * (1.02f + 1.48f * r1E);
    float a1 = (1.0f - r1E) * (1.0f - r1E) * 0.32f;
    if (a1 > 0.003f)
      gfx_ring(markCx - d1 * 0.5f, cy - d1 * 0.5f, d1, d1, d1 * 0.5f, 1.6f, col_alpha(WHITE_A(255), a1));
  }
  if (rip2U > 0.002f && rip2U < 0.998f) {
    float r2E = ease_quint_out(rip2U);
    float d2 = sealD * (0.98f + 1.05f * r2E);
    float a2 = (1.0f - r2E) * (1.0f - r2E) * 0.20f;
    if (a2 > 0.003f)
      gfx_ring(markCx - d2 * 0.5f, cy - d2 * 0.5f, d2, d2, d2 * 0.5f, 1.2f, col_alpha(WHITE_A(255), a2));
  }

  /* Equatorial anamorphic lens-flare needle flashing cleanly across the horizontal C mouth */
  if (needleA > 0.003f) {
    float nw = fminf(SB_W * 0.72f, sealD * (2.0f + 4.4f * ease_quint_out(needleU)));
    soft_hrule_draw(markCx, cy - 1.0f, nw, 2.0f, WHITE_A(255), 0.36f * needleA);
  }

  /* Feathered 2.39:1 anamorphic cinema framing hairlines + opposed dual specular light glints */
  float ry = mh * 0.98f;
  if (ruleK > 0.002f) {
    float rw = fminf(SB_W * 0.86f, tot + px * 2.2f) * ruleK;
    soft_hrule_draw(cx, cy - ry, rw, 1.5f, WHITE_A(255), 0.15f * ruleK);
    soft_hrule_draw(cx, cy + ry, rw, 1.5f, WHITE_A(255), 0.15f * ruleK);
    if (sweepA > 0.002f) {
      float sp = ease_quint_io(sweepU);
      /* Bottom light glint glides left -> right; top light glint glides right -> left */
      float gxBot = (cx - rw * 0.44f) + rw * 0.88f * sp;
      float gxTop = (cx + rw * 0.44f) - rw * 0.88f * sp;
      soft_hrule_draw(gxBot, cy + ry - 0.5f, px * 2.0f, 2.5f, WHITE_A(255), sweepA * 0.62f);
      soft_hrule_draw(gxTop, cy - ry - 0.5f, px * 1.7f, 2.2f, WHITE_A(255), sweepA * 0.42f);
    }
  }

  /* Sculpted Concentric CP + Play Emblem (3 disjoint 4x-supersampled layers!) */
  if (texC && texP) {
    float baseQ = sealD * CP_QUAD_SCALE;
    /* Layer 1 (Act I): Luminous white Play core igniting at center before inverting into P's cutout */
    if (texPlay && playA > 0.003f) {
      float plScale = 0.72f + 0.30f * playIn;
      float plQ = baseQ * plScale;
      gfx_alpha_tex(texPlay, markCx - plQ * 0.5f, cy - plQ * 0.5f, plQ, plQ, col_alpha(WHITE_A(255), playA));
    }
    /* Layer 2 (Act II): Inner concentric P Play-seal spiraling smoothly clockwise (+32 deg -> 0) */
    if (pK > 0.002f) {
      float pScale = 0.80f + 0.20f * pK;
      float pDeg = 32.0f * (1.0f - pK);
      float pq = baseQ * pScale;
      gfx_alpha_tex_rot(texP, markCx - pq * 0.5f, cy - pq * 0.5f, pq, pq, pDeg, col_alpha(WHITE_A(255), pK), 0, 0, 1,
                        1);
    }
    /* Layer 3 (Act II): Outer concentric C aperture ring counter-rotating smoothly (-46 deg -> 0) */
    if (cK > 0.002f) {
      float cScale = 1.18f - 0.18f * cK;
      float cDeg = -46.0f * (1.0f - cK);
      float cq = baseQ * cScale;
      float lit = (sweepA > 0.0f && sweepU < 0.40f) ? sinf((sweepU / 0.40f) * PI_F) * 0.10f : 0.0f;
      uint32_t cCol = col_alpha(col_mix(RGB(0xed, 0xed, 0xf5), WHITE_A(255), 0.78f + lit), cK);
      gfx_alpha_tex_rot(texC, markCx - cq * 0.5f, cy - cq * 0.5f, cq, cq, cDeg, cCol, 0, 0, 1, 1);
    }
  } else if (cK > 0.002f || pK > 0.002f) {
    cp_monogram_draw(markCx, cy, sealD, col_alpha(WHITE_A(255), fmaxf(cK, pK)));
  }

  /* Feathered architectural vertical hairline */
  float divX = leftX + mw + g1;
  if (divK > 0.002f) {
    soft_vrule_draw(divX, cy, dw, mh * 0.72f * divK, WHITE_A(255), 0.36f * divK);
  }

  /* Clipped optical-tracking convergence reveal of "Cine" (300) + "Paulo" (800).
     Dynamic clip edge stays strictly right of the gliding CP seal -> ZERO overlap at any frame! */
  float tx = divX + dw + g2;
  float lh = text_line_height(px);
  float ty = cy - lh * 0.50f;
  float finalTrk = -px * 0.022f;
  if (cineK > 0.002f) {
    float clipL = fmaxf(divX + dw, markCx + sealD * 0.54f);
    float clipW = (leftX + tot + px * 1.6f) - clipL;
    if (clipW > 2.0f) {
      gfx_clip_push(clipL, cy - mh * 1.15f, clipW, mh * 2.30f);
      float cTrk = finalTrk + (1.0f - cineK) * (px * 0.070f);
      float cOff = (1.0f - cineK) * (px * 0.24f);
      float cDy = (1.0f - cineK) * 8.0f;
      text_draw("Cine", tx - cOff, ty + cDy, px, 300, col_alpha(RGB(0xdc, 0xdc, 0xe6), cineK), cTrk, 0, ALIGN_LEFT);
      if (pauloK > 0.002f) {
        float pTrk = finalTrk + (1.0f - pauloK) * (px * 0.064f);
        float pOff = (1.0f - pauloK) * (px * 0.28f);
        float pDy = (1.0f - pauloK) * 8.0f;
        float cCurW = text_width("Cine", px, 300, cTrk);
        text_draw("Paulo", tx - cOff + cCurW - pOff * 0.45f, ty + pDy, px, 800, col_alpha(WHITE_A(255), pauloK), pTrk,
                  0, ALIGN_LEFT);
      }
      gfx_clip_pop();
    }
  }

  /* Subtle feathered diagonal studio sheen sweeping ONCE across the finished horizontal lockup */
  if (sweepA > 0.004f) {
    gfx_clip_push(cx - tot * 0.62f, cy - ry + 2.0f, tot * 1.24f, ry * 2.0f - 4.0f);
    float sx = (cx - tot * 0.62f) + tot * 1.24f * ease_quint_io(sweepU);
    studio_sheen_draw(sx, cy - ry, cy + ry, px * 1.55f, mh * 0.48f, WHITE_A(255), sweepA * 0.065f);
    gfx_clip_pop();
  }

  gfx_scale_pop();
  gfx_opacity_pop();
}
