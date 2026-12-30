/* CUSTOM_FORK: CinePaulo Apple-inspired monochrome studio identity & 60fps cinema entrance animation.
   - Crisp 4x-supersampled alpha textures (brand_c.png, brand_p.png, splashicon.png) loaded synchronously once:
     ZERO async pop-in, ZERO alpha-overlap seams at any size (30px Profile Picker .. 4K TV Splash).
   - Act I  (0.00..0.64s): Sculpted 'C' cinema aperture rotates gently into optical alignment (-22 deg -> 0 deg)
                           while nested 'P' play-prism glides silently onto C's exact vertical equator.
   - Act II (0.60..1.38s): Unified CP monogram glides left, feathered architectural hairline blooms vertically,
                           and "Cine" (300) + "Paulo" (800) reveal with optical letter-spacing convergence.
   - Act III(1.22..1.90s): Single restrained studio light pulse sweeps across the anamorphic framing rule,
                           followed by a smooth cinema lens push-through dissolve into Profile Picker / Home. */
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

#define MIN_UP 1.85 /* lets the full studio cinema entrance breathe cleanly before reveal */
#define BG RGB(0x05, 0x05, 0x07)
#define EXIT 0.62f
#define WORD_PX 132
#define PI_F 3.14159265f

/* Master 512x512 monogram ink metrics: x=80..432 (w=352), y=94..418 (h=324), centered at (256, 256).
   Drawing the 512x512 texture at quad side = visualHeight * CP_QUAD_SCALE yields exact visual ink height. */
#define CP_INK_ASPECT (352.0f / 324.0f)
#define CP_QUAD_SCALE (512.0f / 324.0f)

static GLuint texMarkHi, texMarkLo, texC, texP;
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
  cap = justSignedIn ? 9.0 : 3.5;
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

/* Smooth quintic Apple-style deceleration (zero bounce, silky velocity settle) */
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

/* Crisp bare CP monogram drawn from 4x-supersampled alpha texture (zero seams, zero box) */
static void cp_monogram_draw(float cx, float cy, float visualH, uint32_t col) {
  brand_tex_ensure();
  float q = visualH * CP_QUAD_SCALE;
  GLuint t = (visualH <= 72.0f && texMarkLo) ? texMarkLo : texMarkHi;
  if (t) {
    gfx_alpha_tex(t, cx - q * 0.5f, cy - q * 0.5f, q, q, col);
    return;
  }
  /* Safe minimal fallback if assets are unavailable (e.g. headless test runner) */
  gfx_ring(cx - visualH * 0.5f, cy - visualH * 0.5f, visualH, visualH, visualH * 0.5f, fmaxf(2.0f, visualH * 0.14f),
           col);
}

static void lockup_metrics(int px, float *markH, float *markW, float *gap1, float *gap2, float *divW, float *wCine,
                           float *wPaulo, float *totW) {
  float mh = px * 1.04f;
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

/* Pure monochrome horizontal lockup: floating sculpted CP | CinePaulo (Profile Picker, TV Login, Phone Login) */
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
  float exitScale = x > 0 ? (1.0f + 0.075f * ease_quint_io(x)) : 1.0f;

  /* Velvety theater obsidian stage + whisper-soft overhead studio spotlight bloom */
  if (exitFade > 0.002f) {
    gfx_rect(0, 0, SB_W, SB_H, col_alpha(BG | 0xff000000u, exitFade));
    float spotK = ease_quint_out(clamp01(t / 0.95f)) * exitFade;
    if (spotK > 0.002f) {
      float sw = SB_W * 1.15f, sh = SB_H * 1.25f;
      gfx_alpha_tex(gfx_radial_tex(), cx - sw * 0.5f, cy - sh * 0.72f, sw, sh,
                    col_alpha(RGB(0xd8, 0xdc, 0xec), 0.068f * spotK));
    }
  }

  if (exitWordA <= 0.002f)
    return;

  /* Act I (0.00..0.64s): Sculpted C aperture rotates gently into focus + P play-prism locks onto equator */
  float cK = ease_quint_out(clamp01(t / 0.54f));
  float pK = ease_quint_out(clamp01((t - 0.14f) / 0.50f));
  float breathU = clamp01((t - 0.06f) / 0.56f);
  float breathA = sinf(breathU * PI_F);
  breathA *= breathA;

  /* Act II (0.58..1.38s): Editorial lockup glide + hairline bloom + optical tracking convergence */
  float glideK = ease_quint_io(clamp01((t - 0.58f) / 0.62f));
  float divK = ease_quint_out(clamp01((t - 0.68f) / 0.38f));
  float cineK = ease_quint_out(clamp01((t - 0.74f) / 0.56f));
  float pauloK = ease_quint_out(clamp01((t - 0.84f) / 0.54f));
  float ruleK = ease_quint_out(clamp01((t - 0.42f) / 0.80f));

  /* Act III (1.22..1.86s): Single restrained studio light pulse across lower framing rule & mark */
  float sweepU = clamp01((t - 1.22f) / 0.64f);
  float sweepA = (t > 1.22f && t < 1.88f) ? sinf(sweepU * PI_F) : 0.0f;

  float leftX = cx - tot * 0.5f;
  float markCx = cx + (leftX + mw * 0.5f - cx) * glideK;
  float markScale = 1.18f - 0.18f * glideK;

  gfx_opacity_push(exitWordA);
  gfx_scale_push(exitScale, exitScale, cx, cy);

  /* Equatorial projector light breath behind assembling monogram (fades out cleanly once locked) */
  if (breathA > 0.004f) {
    float bw = mh * (1.8f + 1.4f * breathU);
    soft_hrule_draw(cx, cy - 1.0f, bw, 2.0f, WHITE_A(255), 0.16f * breathA);
  }

  /* Feathered 2.39:1 anamorphic cinema framing hairlines */
  if (ruleK > 0.002f) {
    float rw = fminf(SB_W * 0.86f, tot + px * 2.1f) * ruleK;
    float ry = mh * 0.96f;
    soft_hrule_draw(cx, cy - ry, rw, 1.5f, WHITE_A(255), 0.14f * ruleK);
    soft_hrule_draw(cx, cy + ry, rw, 1.5f, WHITE_A(255), 0.14f * ruleK);
    if (sweepA > 0.002f) {
      float gx = (cx - rw * 0.44f) + rw * 0.88f * ease_quint_io(sweepU);
      soft_hrule_draw(gx, cy + ry - 0.5f, px * 1.9f, 2.5f, WHITE_A(255), sweepA * 0.58f);
    }
  }

  /* Sculpted CP Monogram: independent C cinema aperture + P play-prism layers during Act I */
  if (texC && texP) {
    float baseQ = mh * markScale * CP_QUAD_SCALE;
    if (cK > 0.002f) {
      float cScale = 0.84f + 0.16f * cK;
      float cDeg = -22.0f * (1.0f - cK);
      float cq = baseQ * cScale;
      /* Subtle specular lift on C as the studio light passes left-to-right */
      float lit = (sweepA > 0.0f && sweepU < 0.45f) ? sinf((sweepU / 0.45f) * PI_F) * 0.08f : 0.0f;
      uint32_t cCol = col_alpha(col_mix(RGB(0xed, 0xed, 0xf4), WHITE_A(255), 0.72f + lit), cK);
      gfx_alpha_tex_rot(texC, markCx - cq * 0.5f, cy - cq * 0.5f, cq, cq, cDeg, cCol, 0, 0, 1, 1);
    }
    if (pK > 0.002f) {
      float pScale = 0.90f + 0.10f * pK;
      float pDy = (1.0f - pK) * (mh * 0.20f);
      float pq = baseQ * pScale;
      uint32_t pCol = col_alpha(WHITE_A(255), pK);
      gfx_alpha_tex(texP, markCx - pq * 0.5f, cy + pDy - pq * 0.5f, pq, pq, pCol);
    }
  } else if (cK > 0.002f) {
    cp_monogram_draw(markCx, cy, mh * markScale, col_alpha(WHITE_A(255), cK));
  }

  /* Feathered architectural vertical hairline */
  float divX = leftX + mw + g1;
  if (divK > 0.002f) {
    soft_vrule_draw(divX, cy, dw, mh * 0.72f * divK, WHITE_A(255), 0.34f * divK);
  }

  /* Clipped optical-tracking convergence reveal of "Cine" (300) + "Paulo" (800) */
  float tx = divX + dw + g2;
  float lh = text_line_height(px);
  float ty = cy - lh * 0.50f;
  float finalTrk = -px * 0.022f;
  if (cineK > 0.002f) {
    gfx_clip_push(divX + dw, cy - mh * 1.15f, wc + wp + px * 1.6f, mh * 2.30f);
    float cTrk = finalTrk + (1.0f - cineK) * (px * 0.068f);
    float cOff = (1.0f - cineK) * (px * 0.22f);
    text_draw("Cine", tx - cOff, ty, px, 300, col_alpha(RGB(0xdc, 0xdc, 0xe6), cineK), cTrk, 0, ALIGN_LEFT);
    if (pauloK > 0.002f) {
      float pTrk = finalTrk + (1.0f - pauloK) * (px * 0.062f);
      float pOff = (1.0f - pauloK) * (px * 0.26f);
      float cCurW = text_width("Cine", px, 300, cTrk);
      text_draw("Paulo", tx - cOff + cCurW - pOff * 0.45f, ty, px, 800, col_alpha(WHITE_A(255), pauloK), pTrk, 0,
                ALIGN_LEFT);
    }
    gfx_clip_pop();
  }

  gfx_scale_pop();
  gfx_opacity_pop();
}
