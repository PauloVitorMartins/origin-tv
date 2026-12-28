/* CUSTOM_FORK: Lightweight 60fps seasonal themes (Christmas, New Year, Halloween) for Origin+ */
#include "core/themes.h"
#include "core/app.h"
#include "core/store.h"
#include "ui/gfx.h"
#include <math.h>
#include <string.h>
#include <time.h>

#define MAX_PARTICLES 42

typedef struct {
  float x, y, vx, vy, r, phase, alpha;
  int kind;
} Particle;

static Particle pts[MAX_PARTICLES];
static int inited;
static float clockT;

static unsigned rngState = 0x51a7f319u;
static float frand(void) {
  rngState = rngState * 1664525u + 1013904223u;
  return (float)((rngState >> 8) & 0xFFFFFF) / (float)0x1000000;
}

static void reset_particle(Particle *p, int randomY) {
  p->x = frand() * SB_W;
  p->y = randomY ? frand() * SB_H : -20.0f - frand() * 140.0f;
  p->r = 2.5f + frand() * 4.5f;
  p->vy = 26.0f + frand() * 48.0f;
  p->vx = (frand() - 0.5f) * 22.0f;
  p->phase = frand() * 6.28318f;
  p->alpha = 0.22f + frand() * 0.42f;
  p->kind = (int)(frand() * 3.0f);
}

void themes_init(void) {
  if (inited)
    return;
  for (int i = 0; i < MAX_PARTICLES; i++)
    reset_particle(&pts[i], 1);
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
  /* "auto": check local calendar date */
  time_t now = time(NULL);
  struct tm lt;
  if (!localtime_r(&now, &lt))
    return THEME_OFF;
  int mon = lt.tm_mon + 1;
  int day = lt.tm_mday;
  if (mon == 12 && day >= 1 && day <= 26)
    return THEME_CHRISTMAS;
  if ((mon == 12 && day >= 27) || (mon == 1 && day <= 7))
    return THEME_NEWYEAR;
  if ((mon == 10 && day >= 20) || (mon == 11 && day <= 1))
    return THEME_HALLOWEEN;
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
    float sway = sinf(clockT * 1.3f + p->phase) * (th == THEME_CHRISTMAS ? 18.0f : 12.0f);
    if (th == THEME_HALLOWEEN) {
      /* embers float gently upward */
      p->y -= p->vy * 0.65f * dt;
      p->x += (p->vx + sway) * dt;
      if (p->y < -30.0f) {
        reset_particle(p, 0);
        p->y = SB_H + 20.0f + frand() * 80.0f;
      }
    } else {
      p->y += p->vy * (th == THEME_NEWYEAR ? 0.85f : 1.0f) * dt;
      p->x += (p->vx + sway) * dt;
      if (p->y > SB_H + 30.0f)
        reset_particle(p, 0);
    }
    if (p->x < -30.0f)
      p->x = SB_W + 25.0f;
    else if (p->x > SB_W + 30.0f)
      p->x = -25.0f;
  }
}

void themes_draw(void) {
  int th = themes_active();
  if (th == THEME_OFF)
    return;
  if (!inited)
    themes_init();

  /* Subtle top atmospheric glow bar */
  if (th == THEME_CHRISTMAS) {
    gfx_rect(0, 0, SB_W, 4, RGBA(214, 48, 49, 130));
    gfx_rect(0, 4, SB_W, 3, RGBA(24, 148, 86, 85));
  } else if (th == THEME_NEWYEAR) {
    gfx_rect(0, 0, SB_W, 4, RGBA(245, 200, 76, 140));
    gfx_rect(0, 4, SB_W, 3, RGBA(96, 165, 250, 75));
  } else if (th == THEME_HALLOWEEN) {
    gfx_rect(0, 0, SB_W, 4, RGBA(249, 115, 22, 135));
    gfx_rect(0, 4, SB_W, 3, RGBA(147, 51, 234, 85));
  }

  if (app_motion_reduced())
    return;

  for (int i = 0; i < MAX_PARTICLES; i++) {
    const Particle *p = &pts[i];
    float pulse = 0.72f + 0.28f * sinf(clockT * 2.4f + p->phase);
    int a = (int)(p->alpha * pulse * 255.0f);
    if (a < 8)
      continue;
    if (th == THEME_CHRISTMAS) {
      /* Soft glowing snowflakes */
      gfx_circle(p->x, p->y, p->r * 1.55f, RGBA(220, 238, 255, a / 3));
      gfx_circle(p->x, p->y, p->r, RGBA(255, 255, 255, a));
    } else if (th == THEME_NEWYEAR) {
      /* Champagne gold & ice-blue celebration sparkles */
      uint32_t col = p->kind == 0 ? RGBA(255, 215, 102, a)
                     : p->kind == 1 ? RGBA(255, 245, 205, a)
                                    : RGBA(147, 197, 253, a);
      gfx_circle(p->x, p->y, p->r * 1.4f, RGBA(255, 215, 102, a / 4));
      gfx_circle(p->x, p->y, p->r * 0.85f, col);
    } else if (th == THEME_HALLOWEEN) {
      /* Warm pumpkin amber & violet floating embers */
      uint32_t col = p->kind == 0 ? RGBA(251, 146, 60, a) : RGBA(192, 132, 252, a);
      gfx_circle(p->x, p->y, p->r * 1.5f, RGBA(251, 146, 60, a / 4));
      gfx_circle(p->x, p->y, p->r * 0.9f, col);
    }
  }
}
