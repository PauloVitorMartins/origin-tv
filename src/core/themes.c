/* CUSTOM_FORK: Rich 60fps vector seasonal themes (New Year fireworks/confetti/badge, Christmas lights/snowflakes/ornaments,
   Halloween moon/bats/web/embers) for Origin+ */
#include "core/themes.h"
#include "core/app.h"
#include "core/i18n.h"
#include "core/store.h"
#include "ui/gfx.h"
#include "ui/text.h"
#include <math.h>
#include <stdio.h>
#include <string.h>
#include <time.h>

#define MAX_PARTICLES 54
#define MAX_FW 3
#define FW_SPARKS 18
#define MAX_BATS 5

typedef struct {
  float x, y, vx, vy, r, phase, alpha, rot, vrot;
  int kind;
} Particle;

typedef struct {
  float x, y, age, life;
  int colorIdx;
  float sx[FW_SPARKS], sy[FW_SPARKS];
} Firework;

typedef struct {
  float x, y, vx, phase, scale;
} Bat;

static Particle pts[MAX_PARTICLES];
static Firework fws[MAX_FW];
static Bat bats[MAX_BATS];
static int inited;
static float clockT;

static unsigned rngState = 0x51a7f319u;
static float frand(void) {
  rngState = rngState * 1664525u + 1013904223u;
  return (float)((rngState >> 8) & 0xFFFFFF) / (float)0x1000000;
}

static void reset_particle(Particle *p, int randomY) {
  p->x = frand() * SB_W;
  p->y = randomY ? frand() * SB_H : -24.0f - frand() * 160.0f;
  p->r = 2.6f + frand() * 5.2f;
  p->vy = 26.0f + frand() * 54.0f;
  p->vx = (frand() - 0.5f) * 24.0f;
  p->phase = frand() * 6.28318f;
  p->alpha = 0.28f + frand() * 0.48f;
  p->rot = frand() * 6.28318f;
  p->vrot = (frand() - 0.5f) * 4.2f;
  p->kind = (int)(frand() * 4.0f);
}

static void reset_firework(Firework *f, float delay) {
  /* Keep bursts in upper left/right sky zones so center titles stay crisp */
  int left = frand() < 0.5f;
  f->x = left ? (120.0f + frand() * 460.0f) : (SB_W - 580.0f + frand() * 460.0f);
  f->y = 95.0f + frand() * 210.0f;
  f->age = -delay;
  f->life = 1.65f + frand() * 0.75f;
  f->colorIdx = (int)(frand() * 4.0f);
  for (int i = 0; i < FW_SPARKS; i++) {
    float ang = (float)i * (6.28318f / FW_SPARKS) + (frand() - 0.5f) * 0.22f;
    float spd = 55.0f + frand() * 85.0f;
    f->sx[i] = cosf(ang) * spd;
    f->sy[i] = sinf(ang) * spd;
  }
}

static void reset_bat(Bat *b, int randomX) {
  b->x = randomX ? frand() * SB_W : -80.0f - frand() * 240.0f;
  b->y = 70.0f + frand() * 190.0f;
  b->vx = 52.0f + frand() * 58.0f;
  b->phase = frand() * 6.28318f;
  b->scale = 0.75f + frand() * 0.65f;
}

void themes_init(void) {
  if (inited)
    return;
  for (int i = 0; i < MAX_PARTICLES; i++)
    reset_particle(&pts[i], 1);
  for (int i = 0; i < MAX_FW; i++)
    reset_firework(&fws[i], i * 0.85f);
  for (int i = 0; i < MAX_BATS; i++)
    reset_bat(&bats[i], 1);
  inited = 1;
}

int themes_active(void) {
  const char *m = store_get("seasonalTheme", "auto");
  if (!strcmp(m, "off"))
    return THEME_OFF;
  if (!strcmp(m, "christmas"))
    return THEME_CHRISTMAS;
  if (!strcmp(m, "newyear"))
    return THEME_NEWYEAR;
  if (!strcmp(m, "halloween"))
    return THEME_HALLOWEEN;
  if (!strcmp(m, "valentine"))
    return THEME_VALENTINE;
  time_t now = time(NULL);
  struct tm lt;
  if (!localtime_r(&now, &lt))
    return THEME_OFF;
  int mon = lt.tm_mon + 1;
  int day = lt.tm_mday;
  /* CUSTOM_FORK: Extended pre/post celebration windows for EVERY seasonal theme */
  if (mon == 6 && day >= 4 && day <= 19)
    return THEME_VALENTINE; /* Dia dos Namorados (12/06): 8 days before + 7 days after */
  if ((mon == 10 && day >= 18) || (mon == 11 && day <= 6))
    return THEME_HALLOWEEN; /* Halloween (31/10): 13 days before + 6 days after */
  if ((mon == 11 && day >= 28) || (mon == 12 && day <= 27))
    return THEME_CHRISTMAS; /* Christmas (25/12): starts late Nov + stays through Dec 27 */
  if ((mon == 12 && day >= 28) || (mon == 1 && day <= 12))
    return THEME_NEWYEAR;   /* New Year (01/01): Dec 28 through Jan 12 */
  return THEME_OFF;
}

void themes_tick(float dt) {
  int th = themes_active();
  if (th == THEME_OFF || app_motion_reduced())
    return;
  if (!inited)
    themes_init();
  if (dt > 0.1f)
    dt = 0.1f;
  clockT += dt;

  for (int i = 0; i < MAX_PARTICLES; i++) {
    Particle *p = &pts[i];
    float sway = sinf(clockT * 1.4f + p->phase) * (th == THEME_CHRISTMAS ? 22.0f : 16.0f);
    p->rot += p->vrot * dt;
    if (th == THEME_HALLOWEEN || th == THEME_VALENTINE) {
      p->y -= p->vy * (th == THEME_VALENTINE ? 0.52f : 0.65f) * dt;
      p->x += (p->vx + sway) * dt;
      if (p->y < -36.0f) {
        reset_particle(p, 0);
        p->y = SB_H + 24.0f + frand() * 110.0f;
      }
    } else {
      p->y += p->vy * (th == THEME_NEWYEAR ? 0.92f : 1.0f) * dt;
      p->x += (p->vx + sway) * dt;
      if (p->y > SB_H + 30.0f)
        reset_particle(p, 0);
    }
    if (p->x < -30.0f)
      p->x = SB_W + 25.0f;
    else if (p->x > SB_W + 30.0f)
      p->x = -25.0f;
  }

  if (th == THEME_NEWYEAR) {
    for (int i = 0; i < MAX_FW; i++) {
      fws[i].age += dt;
      if (fws[i].age > fws[i].life)
        reset_firework(&fws[i], 0.35f + frand() * 0.9f);
    }
  } else if (th == THEME_HALLOWEEN) {
    for (int i = 0; i < MAX_BATS; i++) {
      bats[i].x += bats[i].vx * dt;
      bats[i].y += sinf(clockT * 3.5f + bats[i].phase) * 28.0f * dt;
      if (bats[i].x > SB_W + 90.0f)
        reset_bat(&bats[i], 0);
    }
  }
}

static void draw_line_seg(float x0, float y0, float x1, float y1, float thick, uint32_t col) {
  float dx = x1 - x0, dy = y1 - y0;
  float len = sqrtf(dx * dx + dy * dy);
  if (len < 0.5f)
    return;
  float nx = -dy / len * (thick * 0.5f);
  float ny = dx / len * (thick * 0.5f);
  float px[4] = { x0 + nx, x1 + nx, x1 - nx, x0 - nx };
  float py[4] = { y0 + ny, y1 + ny, y1 - ny, y0 - ny };
  uint32_t cols[4] = { col, col, col, col };
  gfx_quad_pts(px, py, cols);
}

static void draw_snowflake(float x, float y, float r, int alpha) {
  uint32_t glow = RGBA(210, 236, 255, alpha / 3);
  uint32_t core = RGBA(255, 255, 255, alpha);
  gfx_circle(x, y, r * 1.45f, glow);
  if (r >= 4.5f) {
    /* 6-point crystal star */
    for (int a = 0; a < 3; a++) {
      float ang = a * 1.047197f + clockT * 0.35f;
      float dx = cosf(ang) * r * 1.55f, dy = sinf(ang) * r * 1.55f;
      draw_line_seg(x - dx, y - dy, x + dx, y + dy, 1.8f, core);
    }
    gfx_circle(x, y, r * 0.45f, core);
  } else {
    gfx_circle(x, y, r * 0.85f, core);
  }
}

static void draw_christmas(int motion) {
  /* Scalloped string of festive Christmas fairy lights along the top edge */
  const int bulbs = 28;
  float step = SB_W / (float)bulbs;
  float prevX = 0, prevY = 6;
  for (int i = 0; i <= bulbs; i++) {
    float bx = i * step + step * 0.5f;
    float sag = sinf(((float)(i % 4) / 4.0f) * 3.14159f) * 18.0f;
    float by = 8.0f + sag;
    if (i > 0 && bx <= SB_W + 20.0f)
      draw_line_seg(prevX, prevY, bx, by, 2.0f, RGBA(30, 58, 42, 165));
    prevX = bx;
    prevY = by;
    if (i == bulbs)
      break;
    float pulse = motion ? (0.62f + 0.38f * sinf(clockT * 3.2f + i * 0.9f)) : 0.85f;
    int a = (int)(pulse * 220.0f);
    uint32_t c = (i % 4 == 0)   ? RGBA(239, 68, 68, a)
                 : (i % 4 == 1) ? RGBA(250, 204, 21, a)
                 : (i % 4 == 2) ? RGBA(34, 197, 94, a)
                                : RGBA(96, 165, 250, a);
    uint32_t h = (i % 4 == 0)   ? RGBA(239, 68, 68, a / 4)
                 : (i % 4 == 1) ? RGBA(250, 204, 21, a / 4)
                 : (i % 4 == 2) ? RGBA(34, 197, 94, a / 4)
                                : RGBA(96, 165, 250, a / 4);
    gfx_circle(bx, by + 5.0f, 13.0f, h);
    gfx_circle(bx, by + 5.0f, 4.8f, c);
    gfx_circle(bx - 1.2f, by + 3.5f, 1.6f, RGBA(255, 255, 255, a));
  }

  /* Hanging corner ornaments (left & right) */
  float ox[2] = { 46.0f, SB_W - 46.0f };
  for (int k = 0; k < 2; k++) {
    float sway = motion ? sinf(clockT * 1.4f + k * 2.0f) * 3.5f : 0.0f;
    float cx = ox[k] + sway, cy = 74.0f;
    draw_line_seg(ox[k], 0, cx, cy - 18.0f, 2.0f, RGBA(245, 200, 76, 180));
    gfx_rrect(cx - 5.0f, cy - 22.0f, 10.0f, 7.0f, 2.0f, RGBA(245, 200, 76, 220));
    gfx_circle(cx, cy, 22.0f, k == 0 ? RGBA(220, 38, 38, 70) : RGBA(245, 190, 40, 70));
    gfx_circle(cx, cy, 17.0f, k == 0 ? RGBA(210, 34, 42, 215) : RGBA(234, 179, 8, 215));
    gfx_circle(cx - 5.0f, cy - 5.0f, 4.5f, RGBA(255, 255, 255, 130));
  }

  if (!motion)
    return;
  for (int i = 0; i < MAX_PARTICLES; i++) {
    const Particle *p = &pts[i];
    int a = (int)(p->alpha * 255.0f);
    if (a >= 10)
      draw_snowflake(p->x, p->y, p->r, a);
  }
}

static void draw_newyear(int motion) {
  /* Champagne gold top celebratory ribbon + fairy lights */
  gfx_rect(0, 0, SB_W, 4, RGBA(245, 200, 76, 165));
  for (int i = 0; i < 24; i++) {
    float bx = (i + 0.5f) * (SB_W / 24.0f);
    float pulse = motion ? (0.55f + 0.45f * sinf(clockT * 4.0f + i * 1.1f)) : 0.85f;
    int a = (int)(pulse * 210.0f);
    uint32_t c = (i % 2 == 0) ? RGBA(255, 218, 105, a) : RGBA(255, 248, 220, a);
    gfx_circle(bx, 11.0f, 10.0f, RGBA(255, 215, 90, a / 4));
    gfx_circle(bx, 11.0f, 3.6f, c);
  }

  /* Sleek New Year year badge in bottom-right safe corner (never clashes with top clock or nav!) */
  time_t now = time(NULL);
  struct tm lt;
  int yr = 2027;
  if (localtime_r(&now, &lt)) {
    int y = lt.tm_year + 1900;
    yr = (lt.tm_mon + 1 == 12) ? (y + 1) : y;
  }
  char badge[32];
  snprintf(badge, sizeof badge, "\xe2\x9c\xa6 %d \xe2\x9c\xa6", yr);
  float bw = 148.0f, bh = 38.0f, bx = SB_W - bw - 34.0f, by = SB_H - bh - 26.0f;
  gfx_rrect(bx, by, bw, bh, 19.0f, RGBA(18, 20, 32, 165));
  gfx_ring(bx, by, bw, bh, 19.0f, 1.8f, RGBA(250, 204, 21, 175));
  text_draw(badge, bx + bw * 0.5f, by + bh * 0.5f - text_line_height(20) * 0.5f, 20, 700, RGBA(255, 225, 130, 235),
            1.2f, 0, ALIGN_CENTER);

  if (!motion)
    return;

  /* Animated radial fireworks in upper left/right sky corners */
  static const uint8_t FW_RGB[4][3] = {
    { 255, 215, 90 },  /* champagne gold */
    { 110, 220, 255 }, /* electric ice cyan */
    { 255, 125, 210 }, /* festive magenta */
    { 255, 245, 215 }  /* bright silver-white */
  };
  for (int i = 0; i < MAX_FW; i++) {
    const Firework *f = &fws[i];
    if (f->age <= 0.0f || f->age >= f->life)
      continue;
    float t = f->age / f->life;
    float fade = (1.0f - t) * (1.0f - t);
    int a = (int)(fade * 235.0f);
    if (a < 8)
      continue;
    uint8_t cr = FW_RGB[f->colorIdx][0], cg = FW_RGB[f->colorIdx][1], cb = FW_RGB[f->colorIdx][2];
    /* Core flash right at burst */
    if (t < 0.25f) {
      int fa = (int)((1.0f - t / 0.25f) * 160.0f);
      gfx_circle(f->x, f->y, 12.0f + t * 140.0f, RGBA(cr, cg, cb, fa / 3));
      gfx_circle(f->x, f->y, 6.0f + t * 40.0f, RGBA(255, 255, 255, fa));
    }
    for (int s = 0; s < FW_SPARKS; s++) {
      float drag = 1.0f - 0.35f * t;
      float px = f->x + f->sx[s] * f->age * drag;
      float py = f->y + f->sy[s] * f->age * drag + 38.0f * f->age * f->age;
      float tx = f->x + f->sx[s] * fmaxf(0.0f, f->age - 0.09f) * drag;
      float ty = f->y + f->sy[s] * fmaxf(0.0f, f->age - 0.09f) * drag + 38.0f * fmaxf(0.0f, f->age - 0.09f) * fmaxf(0.0f, f->age - 0.09f);
      draw_line_seg(tx, ty, px, py, 2.2f, RGBA(cr, cg, cb, a / 2));
      gfx_circle(px, py, 4.8f * (1.0f - 0.4f * t), RGBA(cr, cg, cb, a / 3));
      gfx_circle(px, py, 2.5f * (1.0f - 0.3f * t), RGBA(255, 255, 255, a));
    }
  }

  /* Falling metallic confetti + sparkles */
  for (int i = 0; i < MAX_PARTICLES; i++) {
    const Particle *p = &pts[i];
    float pulse = 0.65f + 0.35f * sinf(clockT * 3.0f + p->phase);
    int a = (int)(p->alpha * pulse * 240.0f);
    if (a < 10)
      continue;
    uint32_t col = p->kind == 0   ? RGBA(255, 215, 92, a)
                   : p->kind == 1 ? RGBA(125, 211, 252, a)
                   : p->kind == 2 ? RGBA(244, 114, 182, a)
                                  : RGBA(255, 248, 220, a);
    if (i % 2 == 0) {
      /* Tumbling confetti rectangle */
      float w = p->r * 1.9f, h = p->r * (0.55f + 0.45f * fabsf(sinf(p->rot)));
      float c = cosf(p->rot), s = sinf(p->rot);
      float hx = w * 0.5f, hy = h * 0.5f;
      float px[4] = { p->x - hx * c + hy * s, p->x + hx * c + hy * s, p->x + hx * c - hy * s, p->x - hx * c - hy * s };
      float py[4] = { p->y - hx * s - hy * c, p->y + hx * s - hy * c, p->y + hx * s + hy * c, p->y - hx * s + hy * c };
      uint32_t cols[4] = { col, col, col, col };
      gfx_quad_pts(px, py, cols);
    } else {
      /* 4-point star sparkle */
      float r = p->r * 1.2f;
      draw_line_seg(p->x - r, p->y, p->x + r, p->y, 1.8f, col);
      draw_line_seg(p->x, p->y - r, p->x, p->y + r, 1.8f, col);
      gfx_circle(p->x, p->y, r * 0.45f, RGBA(255, 255, 255, a));
    }
  }
}

static void draw_halloween(int motion) {
  /* Spooky top border + harvest moon in top-right + subtle corner web in top-left */
  gfx_rect(0, 0, SB_W, 4, RGBA(249, 115, 22, 165));
  gfx_rect(0, 4, SB_W, 3, RGBA(147, 51, 234, 110));

  /* Glowing harvest moon */
  float mx = SB_W - 76.0f, my = 86.0f;
  gfx_circle(mx, my, 52.0f, RGBA(251, 146, 60, 40));
  gfx_circle(mx, my, 34.0f, RGBA(253, 186, 116, 115));
  gfx_circle(mx, my, 25.0f, RGBA(254, 215, 170, 175));

  /* Spiderweb in top-left corner */
  uint32_t web = RGBA(220, 210, 240, 75);
  for (int a = 0; a <= 4; a++) {
    float ang = (float)a * (1.5708f / 4.0f);
    draw_line_seg(0, 0, cosf(ang) * 165.0f, sinf(ang) * 165.0f, 1.4f, web);
  }
  for (int ring = 1; ring <= 3; ring++) {
    float rad = ring * 46.0f;
    for (int a = 0; a < 4; a++) {
      float a0 = (float)a * (1.5708f / 4.0f), a1 = (float)(a + 1) * (1.5708f / 4.0f);
      draw_line_seg(cosf(a0) * rad, sinf(a0) * rad, cosf(a1) * rad, sinf(a1) * rad, 1.2f, web);
    }
  }

  if (!motion)
    return;

  /* Animated bat silhouettes flapping across the top sky */
  for (int i = 0; i < MAX_BATS; i++) {
    const Bat *b = &bats[i];
    float flap = sinf(clockT * 10.5f + b->phase) * 9.0f * b->scale;
    float w = 18.0f * b->scale;
    uint32_t batCol = RGBA(24, 16, 36, 195);
    draw_line_seg(b->x, b->y, b->x - w, b->y - 4.0f + flap, 3.6f * b->scale, batCol);
    draw_line_seg(b->x, b->y, b->x + w, b->y - 4.0f + flap, 3.6f * b->scale, batCol);
    gfx_circle(b->x, b->y, 4.0f * b->scale, batCol);
  }

  /* Rising mystical orange & violet embers */
  for (int i = 0; i < MAX_PARTICLES; i++) {
    const Particle *p = &pts[i];
    int a = (int)(p->alpha * 225.0f);
    if (a < 10)
      continue;
    uint32_t col = p->kind % 2 == 0 ? RGBA(251, 146, 60, a) : RGBA(192, 132, 252, a);
    gfx_circle(p->x, p->y, p->r * 1.6f, RGBA(251, 146, 60, a / 4));
    gfx_circle(p->x, p->y, p->r * 0.85f, col);
  }
}

static void draw_heart_shape(float cx, float cy, float sz, uint32_t col) {
  float r = sz * 0.30f;
  gfx_circle(cx - r * 0.88f, cy - r * 0.32f, r, col);
  gfx_circle(cx + r * 0.88f, cy - r * 0.32f, r, col);
  float px[4] = { cx - r * 1.72f, cx + r * 1.72f, cx, cx };
  float py[4] = { cy - r * 0.02f, cy - r * 0.02f, cy + r * 1.82f, cy + r * 1.82f };
  uint32_t cols[4] = { col, col, col, col };
  gfx_quad_pts(px, py, cols);
}

static void draw_valentine(int motion) {
  /* Soft rose-ruby top ambient ribbon + warm fairy lights */
  gfx_rect(0, 0, SB_W, 4, RGBA(244, 63, 94, 155));
  gfx_rect(0, 4, SB_W, 2, RGBA(251, 113, 133, 95));
  for (int i = 0; i < 22; i++) {
    float bx = (i + 0.5f) * (SB_W / 22.0f);
    float pulse = motion ? (0.55f + 0.45f * sinf(clockT * 2.6f + i * 0.85f)) : 0.80f;
    int a = (int)(pulse * 195.0f);
    uint32_t c = (i % 3 == 0)   ? RGBA(251, 113, 133, a)
                 : (i % 3 == 1) ? RGBA(244, 63, 94, a)
                                : RGBA(255, 228, 236, a);
    gfx_circle(bx, 11.0f, 11.0f, RGBA(244, 63, 94, a / 4));
    gfx_circle(bx, 11.0f, 3.4f, c);
  }

  /* Refined Valentine badge in bottom-right safe corner */
  char badge[64];
  snprintf(badge, sizeof badge, "\xe2\x99\xa5  %s  \xe2\x99\xa5", T("Valentine's Day"));
  float tw = text_width(badge, 18, 700, 0.6f);
  float bw = tw + 38.0f, bh = 38.0f, bx = SB_W - bw - 34.0f, by = SB_H - bh - 26.0f;
  gfx_rrect(bx, by, bw, bh, 19.0f, RGBA(28, 12, 22, 165));
  gfx_ring(bx, by, bw, bh, 19.0f, 1.6f, RGBA(251, 113, 133, 165));
  text_draw(badge, bx + bw * 0.5f, by + (bh - text_line_height(18)) * 0.5f, 18, 700, RGBA(255, 206, 220, 240), 0.6f,
            bw - 12.0f, ALIGN_CENTER);

  if (!motion)
    return;

  /* Gentle rising translucent vector hearts + warm champagne/rose bokeh */
  for (int i = 0; i < MAX_PARTICLES; i++) {
    const Particle *p = &pts[i];
    float pulse = 0.72f + 0.28f * sinf(clockT * 2.1f + p->phase);
    int a = (int)(p->alpha * pulse * 205.0f);
    if (a < 10)
      continue;
    if (i % 3 != 0) {
      /* Translucent rising heart */
      float sz = 11.0f + p->r * 2.1f;
      uint32_t glow = (p->kind % 2 == 0) ? RGBA(244, 63, 94, a / 4) : RGBA(251, 113, 133, a / 4);
      uint32_t col = (p->kind == 0)   ? RGBA(244, 63, 94, a)
                     : (p->kind == 1) ? RGBA(251, 113, 133, a)
                     : (p->kind == 2) ? RGBA(253, 164, 175, a)
                                      : RGBA(255, 228, 236, a);
      gfx_circle(p->x, p->y, sz * 0.85f, glow);
      draw_heart_shape(p->x, p->y, sz, col);
    } else {
      /* Soft rose/gold bokeh orb */
      uint32_t col = (p->kind % 2 == 0) ? RGBA(255, 220, 230, a / 2) : RGBA(251, 146, 176, a / 2);
      gfx_circle(p->x, p->y, p->r * 2.2f, RGBA(244, 63, 94, a / 6));
      gfx_circle(p->x, p->y, p->r * 0.95f, col);
    }
  }
}

void themes_draw(void) {
  if (SCR == SCR_MCU)
    return; /* CUSTOM_FORK: MCU Prime has its own dedicated 60fps Multiverse visual engine */
  int th = themes_active();
  if (th == THEME_OFF)
    return;
  if (!inited)
    themes_init();
  int motion = !app_motion_reduced();
  if (th == THEME_CHRISTMAS)
    draw_christmas(motion);
  else if (th == THEME_NEWYEAR)
    draw_newyear(motion);
  else if (th == THEME_HALLOWEEN)
    draw_halloween(motion);
  else if (th == THEME_VALENTINE)
    draw_valentine(motion);
}
