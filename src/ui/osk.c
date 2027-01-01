#include "ui/osk.h"
#include "core/keys.h"
#include "core/i18n.h"
#include "ui/gfx.h"
#include "ui/text.h"
#include "ui/icon.h"
#include <stdio.h>
#include <string.h>
#include "core/hit.h"
#include "core/form.h"
#include "platform/plat.h"
#include "core/gamepad.h"
#include <SDL2/SDL.h>

static int nkbSeen; /* the keyboard was seen up since it was opened */
int nkb_on(void) {
#if SB_NATIVE_KEYBOARD
  return !form_touch() && SDL_HasScreenKeyboardSupport(); /* (a phone's keyboard is form.h's, Android's builds both) */
#else
  return 0;
#endif
}
int osk_system(void) {
  return form_touch() || nkb_on();
}
void nkb_open(const char *text, int kind) {
  SDL_Rect rect = { 0, 0, 10, 10 }; /* (nothing of the page needs to be lifted above a keyboard: it fills the screen) */
  SDL_SetTextInputRect(&rect);
  nkbSeen = 0;
  plat_keyboard_field(text, kind);
  SDL_StartTextInput();
}
void osk_system_open(const char *text, int kind) {
  if (nkb_on())
    nkb_open(text, kind);
  else {
    text_place_top();
    plat_keyboard_field(text, kind);
    SDL_StartTextInput();
  }
}
/* a phone's page keeps its field clear of the keyboard itself. Android moves the whole page until the field's place is
   in the clear: at the very top it was under the status bar, and the page came down by that bar's height */
void text_place_top(void) {
  float t, b, l, r;
  form_safe(&t, &b, &l, &r);
  nkb_field_rect(l, t, 10, 10);
}
void nkb_field_rect(float x, float y, float w, float h) {
  SDL_Window *win = SDL_GL_GetCurrentWindow();
  int ww = 0, wh = 0, pw = 0, ph = 0, vx, vy, vw, vh;
  if (!win)
    return;
  SDL_GetWindowSize(win, &ww, &wh);
  SDL_GL_GetDrawableSize(win, &pw, &ph);
  gfx_viewport(&vx, &vy, &vw, &vh);
  if (pw <= 0 || ph <= 0 || vw <= 0 || vh <= 0)
    return;
  float kx = (float)ww / pw, ky = (float)wh / ph, sx = vw / SB_W, sy = vh / SB_H; /* (layout, pixels, window) */
  SDL_Rect r = { (int)((vx + x * sx) * kx), (int)((vy + y * sy) * ky), (int)(w * sx * kx + .5f),
                 (int)(h * sy * ky + .5f) };
  SDL_SetTextInputRect(&r);
}
void nkb_close(void) {
  if (SDL_IsTextInputActive())
    SDL_StopTextInput();
}
int nkb_lost(void) {
  if (!SDL_IsTextInputActive())
    return 1;
  int up = plat_keyboard_shown();
  if (up > 0)
    nkbSeen = 1;
  return up == 0 && nkbSeen; /* (never seen up: the platform's answer is not trusted, the arrow key's rule stays) */
}

/* Up to 10 keys a row, one character each (UTF-8), in pages: the letters (QWERTY: digits, the letters, the address
   symbols at the ends), the app language's own letters where it has them, and the symbols. The page key on the last
   row (with Shift, Space, Backspace and Done) steps through them; on the symbols Shift shows a second set of the top
   row */
typedef struct {
  const char *tag; /* the page key's label on the page before it */
  const char *lo[4], *up[4];
} Page;
#define QWE "qwertyuiop", "asdfghjkl@", "zxcvbnm._-"
#define QWE_UP "QWERTYUIOP", "ASDFGHJKL@", "ZXCVBNM:_-"
static const Page LATIN = { "abc", { "1234567890", QWE }, { "1234567890", QWE_UP } };
static const Page SYMBOLS = { "?123",
                              { "1234567890", "!@#$%^&*()", "-_=+[]{};:", "'\",.?/\\|<>" },
                              { "~`€£¥¢§°¡¿", "!@#$%^&*()", "-_=+[]{};:", "'\",.?/\\|<>" } };
/* the app language's letters: the accented ones over QWERTY, or a whole alphabet */
static const struct {
  const char *lang;
  Page p;
} LOCAL[] = {
  { "es", { "ñáé", { "ñáéíóúü¿¡", QWE }, { "ÑÁÉÍÓÚÜ¿¡", QWE_UP } } },
  { "fr", { "éèà", { "éèêëàâçùîô", QWE }, { "ÉÈÊËÀÂÇÙÎÔ", QWE_UP } } },
  { "de", { "äöü", { "äöüß", QWE }, { "ÄÖÜß", QWE_UP } } },
  { "it", { "àèé", { "àèéìòù", QWE }, { "ÀÈÉÌÒÙ", QWE_UP } } },
  { "nl", { "éëï", { "éëïóèü", QWE }, { "ÉËÏÓÈÜ", QWE_UP } } },
  { "pt", { "ãçé", { "ãçéáêíóõúâ", QWE }, { "ÃÇÉÁÊÍÓÕÚÂ", QWE_UP } } },
  { "pl", { "ąćę", { "ąćęłńóśźż", QWE }, { "ĄĆĘŁŃÓŚŹŻ", QWE_UP } } },
  { "tr",
    { "çğş", /* (a Turkish i takes its dot in capitals, and the dotless one none) */
      { "çğıöşü", QWE },
      { "ÇĞIÖŞÜ", "QWERTYUİOP", "ASDFGHJKL@", "ZXCVBNM:_-" } } },
  { "ru",
    { "абв", /* ЙЦУКЕН, row by row */
      { "йцукенгшщз", "хъфывапрол", "джэячсмить", "бюё.,-_@" },
      { "ЙЦУКЕНГШЩЗ", "ХЪФЫВАПРОЛ", "ДЖЭЯЧСМИТЬ", "БЮЁ.,-_@" } } },
  { "ar",
    { "أبت", /* the PC layout's order, from its top row; no capitals */
      { "ضصثقفغعهخح", "جدشسيبلاتن", "مكطئءؤرىةو", "زظذأإآ،؟." },
      { "ضصثقفغعهخح", "جدشسيبلاتن", "مكطئءؤرىةو", "زظذأإآ،؟." } } },
};
static const Page *local_page(void) {
  const char *l = i18n_lang();
  for (size_t i = 0; l && i < sizeof LOCAL / sizeof *LOCAL; i++)
    if (!strncmp(l, LOCAL[i].lang, 2))
      return &LOCAL[i].p;
  return NULL;
}
enum { PG_LATIN, PG_LOCAL, PG_SYMBOLS };
static const Page *page_of(int pg) {
  const Page *l = pg == PG_LOCAL ? local_page() : NULL;
  return pg == PG_SYMBOLS ? &SYMBOLS : l ? l : &LATIN;
}
static int page_next(int pg) {
  return pg == PG_LATIN ? (local_page() ? PG_LOCAL : PG_SYMBOLS) : pg == PG_LOCAL ? PG_SYMBOLS : PG_LATIN;
}
/* key c of row r (r < 4) as a string, in out; its length, 0 past the row's end */
static int key_str(const Osk *k, int r, int c, char *out, size_t cap) {
  const Page *p = page_of(k->page);
  const char *s = k->shift ? p->up[r] : p->lo[r];
  for (int i = 0; *s; i++) {
    int n = 1;
    while ((s[n] & 0xc0) == 0x80)
      n++;
    if (i == c) {
      snprintf(out, cap, "%.*s", n, s);
      return n;
    }
    s += n;
  }
  if (cap)
    out[0] = 0;
  return 0;
}
enum { K4_SHIFT, K4_PAGE, K4_SPACE, K4_BACKSPACE, K4_CLEAR, K4_DONE, K4_N }; /* the last row (exact 10-col = 832px) */
#define KW 76.0f
#define KH 62.0f
#define GAP 8.0f
static float key_w(int r, int c) {
  if (r < 4)
    return KW;
  switch (c) {
  case K4_SHIFT:
    return 1.5f * KW + 0.5f * GAP; /* 118 */
  case K4_PAGE:
    return 1.25f * KW + 0.25f * GAP; /* 97 */
  case K4_SPACE:
    return 2.25f * KW + 1.25f * GAP; /* 181 */
  case K4_BACKSPACE:
    return 1.5f * KW + 0.5f * GAP; /* 118 */
  case K4_CLEAR:
    return 1.5f * KW + 0.5f * GAP; /* 118 */
  default: /* K4_DONE */
    return 2.0f * KW + 1.0f * GAP; /* 160 */
  }
}
static float key_x(int r, int c) {
  if (r < 4)
    return c * (KW + GAP);
  float x = 0;
  for (int i = 0; i < c; i++)
    x += key_w(r, i) + GAP;
  return x;
}
static int ncols_of(const Osk *k, int r) {
  if (r >= 4)
    return K4_N;
  int n = 0;
  for (const char *s = page_of(k->page)->lo[r]; *s; s++)
    n += (*s & 0xc0) != 0x80;
  return n;
}
/* the pointer: a key under it takes the ring, a click types it (OK) */
static Osk *hitK;
static void key_focus(int r, int c) {
  if (hitK && hitK->open) {
    hitK->r = r;
    hitK->c = c;
  }
}
void osk_open(Osk *k) {
#if SB_KEYS_NEED_GAMEPAD
  if (plat_text_input() && !gamepad_connected())
    return; /* a Mac or a PC: its keyboard types the field (drawn keys only with a gamepad, as in Search) */
#endif
  k->open = 1;
  k->r = 0;
  k->c = 0;
  k->page = PG_LATIN;
  k->shift = 0;
  tween_to(&k->a, 1, 0.25f, EASE_OUT);
  k->shown = 0;
}
void osk_open_caps(Osk *k) {
  osk_open(k);
  if (k->open)
    k->shift = 2; /* sticky CAPS LOCK active immediately */
}
void osk_close(Osk *k) {
  k->open = 0;
  tween_to(&k->a, 0, 0.2f, EASE_OUT);
}
float osk_height(void) {
  return 5 * (KH + GAP) - GAP;
}
static int nearest_col(const Osk *k, int r, float fx) {
  int n = ncols_of(k, r), best = 0;
  float bestD = 1e9f;
  for (int i = 0; i < n; i++) {
    float cx = key_x(r, i) + key_w(r, i) * 0.5f;
    float d = cx > fx ? cx - fx : fx - cx;
    if (d < bestD) {
      bestD = d;
      best = i;
    }
  }
  return best;
}
int osk_key(Osk *k, int key, char *buf, size_t cap) {
  if (!k->open)
    return 0;
  int r0 = k->r, c0 = k->c;
  if (key == K_LEFT) {
    int n = ncols_of(k, k->r);
    k->c = (k->c > 0) ? (k->c - 1) : (n - 1); /* 360° horizontal wrap for effortless TV D-pad typing */
  } else if (key == K_RIGHT) {
    int n = ncols_of(k, k->r);
    k->c = (k->c < n - 1) ? (k->c + 1) : 0;
  } else if (key == K_UP) {
    float fx = key_x(k->r, k->c) + key_w(k->r, k->c) * 0.5f;
    k->r = (k->r > 0) ? (k->r - 1) : 4; /* 1 click UP from digits jumps straight to ABC / Backspace / Clear / Done */
    k->c = nearest_col(k, k->r, fx);
  } else if (key == K_DOWN) {
    float fx = key_x(k->r, k->c) + key_w(k->r, k->c) * 0.5f;
    k->r = (k->r < 4) ? (k->r + 1) : 0; /* 1 click DOWN from bottom row jumps straight back to digits */
    k->c = nearest_col(k, k->r, fx);
  } else if (key == K_OK) {
    size_t n = strlen(buf);
    if (k->r < 4) {
      char ch[8];
      int len = key_str(k, k->r, k->c, ch, sizeof ch);
      if (len && n + len < cap)
        memcpy(buf + n, ch, (size_t)len + 1);
      /* Sticky Caps Lock: shift == 2 stays uppercase forever until toggled off;
         only shift == 1 (1st-letter auto-cap on Name fields) drops to lowercase after the first char.
         On PG_SYMBOLS, 2/2 stays active until toggled back. */
      if (k->page != PG_SYMBOLS && k->shift == 1)
        k->shift = 0;
    } else if (k->c == K4_SHIFT) {
      if (k->page == PG_SYMBOLS)
        k->shift = k->shift ? 0 : 2;
      else
        k->shift = (k->shift == 2) ? 0 : 2; /* Manual press ALWAYS toggles sticky CAPS LOCK (abc <-> ABC) */
    } else if (k->c == K4_PAGE) {
      k->page = page_next(k->page);
      if (k->page == PG_SYMBOLS)
        k->shift = 0;
    } else if (k->c == K4_SPACE) {
      if (n + 1 < cap && n && buf[n - 1] != ' ') {
        buf[n] = ' ';
        buf[n + 1] = 0;
      }
    } else if (k->c == K4_BACKSPACE) {
      if (n) {
        n--;
        while (n && (buf[n] & 0xc0) == 0x80)
          n--;
        buf[n] = 0;
      }
    } else if (k->c == K4_CLEAR) {
      buf[0] = 0;
    } else
      return 2;
  } else if (key == K_BACK) {
    return -1; /* Remote Back closes/cancels keyboard cleanly in 1 click without destroying typed text */
  } else
    return 0;
  if (key != K_OK && key != K_BACK && r0 == k->r && c0 == k->c)
    nudge_start(&k->nudge, key);
  return 1;
}
void osk_tick(Osk *k, float dt) {
  tween_tick(&k->a, dt);
  nudge_tick(&k->nudge, dt);
  tween_tick(&k->fx, dt);
  tween_tick(&k->fy, dt);
  tween_tick(&k->fw, dt);
}
void osk_draw(Osk *k, float x, float y, float w) {
  float a = k->a.v;
  if (a <= 0.001f)
    return;
  float totalW = 10.0f * KW + 9.0f * GAP;
  if (w > totalW)
    x += (w - totalW) * 0.5f;
  gfx_opacity_push(a);
  gfx_offset_push(0, 12 * (1 - a));
  float tx = x + key_x(k->r, k->c), ty = y + k->r * (KH + GAP), tw = key_w(k->r, k->c);
  if (!k->shown) {
    tween_set(&k->fx, tx);
    tween_set(&k->fy, ty);
    tween_set(&k->fw, tw);
    k->shown = 1;
  } else {
    tween_to(&k->fx, tx, 0.14f, EASE_OUT);
    tween_to(&k->fy, ty, 0.14f, EASE_OUT);
    tween_to(&k->fw, tw, 0.14f, EASE_OUT);
  }
  gfx_offset_push(nudge_x(&k->nudge), nudge_y(&k->nudge));
  gfx_rrect(k->fx.v, k->fy.v, k->fw.v, KH, 14, ACC);
  gfx_offset_pop();
  hitK = k;
  for (int r = 0; r < 5; r++)
    for (int c = 0; c < ncols_of(k, r); c++) {
      float kx = x + key_x(r, c), ky = y + r * (KH + GAP), kw = key_w(r, c);
      int f = r == k->r && c == k->c;
      float nx = f ? nudge_x(&k->nudge) : 0, ny = f ? nudge_y(&k->nudge) : 0;
      if (k->open && a > 0.99f)
        hit_add(kx, ky, kw, KH, key_focus, NULL, r, c);
      if (!f) {
        if (r == 4 && c == K4_DONE) {
          gfx_rrect(kx, ky, kw, KH, 14, acc_a(0.36f));
          gfx_ring(kx, ky, kw, KH, 14, 1.2f, acc_a(0.72f));
        } else if (r == 4 && c == K4_SHIFT && k->shift == 2) {
          gfx_rrect(kx, ky, kw, KH, 14, WHITE_A(76));
          gfx_ring(kx, ky, kw, KH, 14, 1.4f, WHITE_A(185));
        } else if (r == 4 && c == K4_SHIFT && k->shift == 1) {
          gfx_rrect(kx, ky, kw, KH, 14, WHITE_A(38));
          gfx_ring(kx, ky, kw, KH, 14, 1.0f, WHITE_A(110));
        } else {
          gfx_rrect(kx, ky, kw, KH, 14, WHITE_A(r == 4 ? 24 : 16));
          gfx_ring(kx, ky, kw, KH, 14, 0.9f, WHITE_A(r == 4 ? 30 : 20));
        }
      }
      uint32_t fg = f ? ACC_FG : (r == 4 && c == K4_DONE ? WHITE_A(252) : WHITE_A(228));
      if (r < 4) {
        char s[8];
        key_str(k, r, c, s, sizeof s);
        text_draw(s, kx + kw / 2 + nx, ky + (KH - text_line_height(26)) / 2 + ny, 26, 700, fg, 0, 0, ALIGN_CENTER);
      } else if (c == K4_SHIFT) {
        const char *sl = k->page == PG_SYMBOLS ? (k->shift ? "2/2" : "1/2")
                         : k->shift == 2       ? "ABC"
                         : k->shift == 1       ? "Abc"
                                               : "abc";
        text_draw(sl, kx + kw / 2 + nx, ky + (KH - text_line_height(22)) / 2 + ny - (k->shift == 2 ? 3.0f : 0.0f), 22,
                  700, fg, 0.5f, kw - 12, ALIGN_CENTER);
        if (k->shift == 2 && k->page != PG_SYMBOLS)
          gfx_rrect(kx + kw / 2 - 14 + nx, ky + KH - 11 + ny, 28, 3, 1.5f, f ? ACC_FG : WHITE_A(235));
      } else if (c == K4_PAGE)
        text_draw(page_of(page_next(k->page))->tag, kx + kw / 2 + nx, ky + (KH - text_line_height(21)) / 2 + ny, 21,
                  700, fg, 0.3f, kw - 12, ALIGN_CENTER);
      else if (c == K4_SPACE)
        text_draw(T("Space"), kx + kw / 2 + nx, ky + (KH - text_line_height(21)) / 2 + ny, 21, 700, fg, 0.4f, kw - 12,
                  ALIGN_CENTER);
      else if (c == K4_BACKSPACE)
        icon_draw("backspace", kx + kw / 2 - 14 + nx, ky + KH / 2 - 14 + ny, 28, fg);
      else if (c == K4_CLEAR)
        text_draw(T("Clear"), kx + kw / 2 + nx, ky + (KH - text_line_height(20)) / 2 + ny, 20, 700, fg, 0.3f, kw - 12,
                  ALIGN_CENTER);
      else
        text_draw(T("Done"), kx + kw / 2 + nx, ky + (KH - text_line_height(21)) / 2 + ny, 21, 700, fg, 0.4f, kw - 12,
                  ALIGN_CENTER);
    }
  gfx_offset_pop();
  gfx_opacity_pop();
}
