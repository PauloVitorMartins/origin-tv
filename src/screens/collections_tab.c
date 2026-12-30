/* CUSTOM_FORK: Dedicated Collections Tab — 30 Curated Iconic Sagas (Excl. MCU) + Live TMDB Collection Search
   Designed with Apple tvOS / Origin Liquid Glass restraint:
   - Full-bleed unstretched Hero Showcase (img_cover_uv) with smooth crossfade
   - Unified floating Liquid Glass category filter bar + live OSK search (curated sagas + TMDB /search/collection)
   - 4-column 16:9 showcase cards in Hub view; 6-column 2:3 chronological poster shelf inside any saga */
#include "screens/collections_tab.h"
#include "core/app.h"
#include "core/hit.h"
#include "core/i18n.h"
#include "core/keys.h"
#include "core/net.h"
#include "core/sagas_catalog.h"
#include "core/stremio.h"
#include "core/tmdb.h"
#include "core/tmcol.h"
#include "core/traktrows.h"
#include "platform/plat.h"
#include "ui/gfx.h"
#include "ui/glass.h"
#include "ui/icon.h"
#include "ui/img.h"
#include "ui/orbs.h"
#include "ui/osk.h"
#include "ui/sound.h"
#include "ui/text.h"
#include "ui/widgets.h"
#include <ctype.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <SDL2/SDL.h>

#define COL_HUB_COLS 4
#define COL_DET_COLS 6
#define COL_MAX_CARDS 128
#define COL_MAX_ITEMS 256

typedef struct {
  int isTmdb;
  char sagaId[48];
  int tmdbId;
  char name[128];
  char subtitle[160];
  char backdrop[512];
  char poster[512];
  int count;
  int watched;
} ColCard;

static struct {
  int viewMode; /* 0 = Collections Hub, 1 = Inside a Collection */
  int searchOpen;
  int cat;      /* SAGA_CAT_ALL..SAGA_CAT_HORROR */
  int zone;     /* 0 = floating glass bar, 1 = grid */
  int barIdx;   /* Hub: 0..5 categories, 6=search, 7=clear; Detail: 0=back, 1=next */

  /* Hub state */
  ColCard cards[COL_MAX_CARDS];
  int nCards;
  int cardIdx;
  Tween hubY;
  char query[64];
  char draft[64];
  Osk osk;
  unsigned tmdbReq;
  unsigned searchGen;
  unsigned detGen;
  ItemList tmdbHits;
  int tmdbLoading;

  /* Detail (inside a saga) state */
  char openName[128];
  char openSub[160];
  Item items[COL_MAX_ITEMS];
  char notes[COL_MAX_ITEMS][96];
  char years[COL_MAX_ITEMS][24];
  int nItems;
  int itemIdx;
  int watchedCount;
  int firstUnwatched;
  int detLoading;
  Tween detY;

  /* Shared Apple Liquid Glass visual state */
  Orbs orbs;
  Pill catPill;
  float progAnim;
  unsigned seenLibVer;
  unsigned seenTraktVer;
  unsigned seenOtaVer;
  char bgCur[512];
  char bgPrev[512];
  double bgSwitch;
} C;

static int ci_contains(const char *hay, const char *needle) {
  if (!needle || !*needle)
    return 1;
  if (!hay || !*hay)
    return 0;
  size_t nl = strlen(needle);
  for (const char *p = hay; *p; p++) {
    size_t i = 0;
    while (i < nl && p[i] && tolower((unsigned char)p[i]) == tolower((unsigned char)needle[i]))
      i++;
    if (i == nl)
      return 1;
  }
  return 0;
}

static int saga_matches_query(const SagaDef *s, const char *q) {
  if (!q || !*q)
    return 1;
  if (ci_contains(s->name, q) || ci_contains(s->subtitle, q))
    return 1;
  for (int i = 0; i < s->count; i++) {
    if (ci_contains(s->titles[i].title, q))
      return 1;
  }
  return 0;
}

static void hub_ensure_visible(int snap) {
  if (C.nCards <= 0) {
    tween_set(&C.hubY, 0);
    return;
  }
  int row = C.cardIdx / COL_HUB_COLS;
  float rowH = 232.0f + 30.0f;
  float want = row > 0 ? row * rowH - 22.0f : 0.0f;
  int totalRows = (C.nCards + COL_HUB_COLS - 1) / COL_HUB_COLS;
  float visH = SB_H - 504.0f;
  float maxY = totalRows * rowH - visH + 36.0f;
  if (maxY < 0.0f)
    maxY = 0.0f;
  if (want < 0.0f)
    want = 0.0f;
  if (want > maxY)
    want = maxY;
  if (snap)
    tween_set(&C.hubY, want);
  else
    tween_to(&C.hubY, want, 0.26f, GLIDE_EASE);
}

static void det_ensure_visible(int snap) {
  if (C.nItems <= 0) {
    tween_set(&C.detY, 0);
    return;
  }
  int row = C.itemIdx / COL_DET_COLS;
  float rowH = 393.0f + 34.0f;
  float want = row > 0 ? row * rowH - 22.0f : 0.0f;
  int totalRows = (C.nItems + COL_DET_COLS - 1) / COL_DET_COLS;
  float visH = SB_H - 504.0f;
  float maxY = totalRows * rowH - visH + 44.0f;
  if (maxY < 0.0f)
    maxY = 0.0f;
  if (want < 0.0f)
    want = 0.0f;
  if (want > maxY)
    want = maxY;
  if (snap)
    tween_set(&C.detY, want);
  else
    tween_to(&C.detY, want, 0.26f, GLIDE_EASE);
}

static void rebuild_hub(int resetIdx) {
  C.nCards = 0;
  int n = sagas_count();
  for (int i = 0; i < n && C.nCards < COL_MAX_CARDS; i++) {
    const SagaDef *s = sagas_get(i);
    if (!s)
      continue;
    if (!C.query[0] && C.cat != SAGA_CAT_ALL && s->category != C.cat)
      continue;
    if (C.query[0] && !saga_matches_query(s, C.query))
      continue;
    ColCard *dst = &C.cards[C.nCards++];
    memset(dst, 0, sizeof *dst);
    dst->isTmdb = 0;
    snprintf(dst->sagaId, sizeof dst->sagaId, "%s", s->id ? s->id : "");
    snprintf(dst->name, sizeof dst->name, "%s", s->name);
    snprintf(dst->subtitle, sizeof dst->subtitle, "%s", s->subtitle);
    snprintf(dst->backdrop, sizeof dst->backdrop, "https://images.metahub.space/background/medium/%s/img", s->heroImdb);
    snprintf(dst->poster, sizeof dst->poster, "https://images.metahub.space/poster/large/%s/img", s->heroImdb);
    saga_progress(s, &dst->watched, &dst->count, NULL);
  }
  /* Append live TMDB search collections when searching */
  if (C.query[0] && C.tmdbHits.n > 0) {
    for (int i = 0; i < C.tmdbHits.n && C.nCards < COL_MAX_CARDS; i++) {
      const Item *it = &C.tmdbHits.items[i];
      if (!tmcol_is(it))
        continue;
      ColCard *dst = &C.cards[C.nCards++];
      memset(dst, 0, sizeof *dst);
      dst->isTmdb = 1;
      dst->tmdbId = tmcol_tmdb_id(it);
      snprintf(dst->name, sizeof dst->name, "%s", it->name);
      snprintf(dst->subtitle, sizeof dst->subtitle, "%s", T("TMDB Collection"));
      snprintf(dst->backdrop, sizeof dst->backdrop, "%s", it->background[0] ? it->background : it->poster);
      snprintf(dst->poster, sizeof dst->poster, "%s", it->poster);
      dst->count = 0;
    }
  }
  if (resetIdx || C.cardIdx >= C.nCards)
    C.cardIdx = 0;
  C.seenLibVer = lib_version();
  C.seenTraktVer = traktrows_watched_version();
  C.seenOtaVer = sagas_ota_version();
  hub_ensure_visible(1);
}

static void refresh_det_progress(void) {
  int w = 0, first = -1;
  for (int i = 0; i < C.nItems; i++) {
    if (traktrows_effective_item_watched(&C.items[i], lib_is_marked_watched(&C.items[i])))
      w++;
    else if (first < 0)
      first = i;
  }
  C.watchedCount = w;
  C.firstUnwatched = first;
  C.seenLibVer = lib_version();
  C.seenTraktVer = traktrows_watched_version();
}

static void on_tmdb_search(ItemList *list, void *ud) {
  unsigned gen = (unsigned)(uintptr_t)ud;
  if (gen != C.searchGen) {
    itemlist_free(list);
    return;
  }
  C.tmdbLoading = 0;
  C.tmdbReq = 0;
  itemlist_clear(&C.tmdbHits);
  if (list) {
    C.tmdbHits = *list;
    free(list);
  }
  if (SCR == SCR_COLLECTIONS && C.viewMode == 0)
    rebuild_hub(0);
}

static void on_tmdb_open(ItemList *list, void *ud) {
  unsigned gen = (unsigned)(uintptr_t)ud;
  if (gen != C.detGen || C.viewMode != 1) {
    itemlist_free(list);
    return;
  }
  C.detLoading = 0;
  C.nItems = 0;
  if (list) {
    for (int i = 0; i < list->n && C.nItems < COL_MAX_ITEMS; i++) {
      C.items[C.nItems] = list->items[i];
      snprintf(C.years[C.nItems], sizeof C.years[0], "%s", list->items[i].metaLine);
      snprintf(C.notes[C.nItems], sizeof C.notes[0], "%s", T("TMDB Collection"));
      C.nItems++;
    }
    itemlist_free(list);
  }
  C.itemIdx = 0;
  refresh_det_progress();
  det_ensure_visible(1);
}

static void open_card(int idx) {
  if (idx < 0 || idx >= C.nCards)
    return;
  const ColCard *cc = &C.cards[idx];
  C.viewMode = 1;
  C.zone = 1;
  C.barIdx = 0;
  C.itemIdx = 0;
  C.nItems = 0;
  C.detLoading = 0;
  C.detGen++;
  snprintf(C.openName, sizeof C.openName, "%s", cc->name);
  snprintf(C.openSub, sizeof C.openSub, "%s", cc->subtitle);
  orbs_push(&C.orbs, ORB_OK, 0.45f);
  sound_play(SND_TOGGLE);

  if (!cc->isTmdb && cc->sagaId[0]) {
    const SagaDef *s = NULL;
    int sn = sagas_count();
    for (int i = 0; i < sn; i++) {
      const SagaDef *cand = sagas_get(i);
      if (cand && cand->id && !strcmp(cand->id, cc->sagaId)) {
        s = cand;
        break;
      }
    }
    if (s) {
      for (int i = 0; i < s->count && C.nItems < COL_MAX_ITEMS; i++) {
        saga_title_to_item(&s->titles[i], &C.items[C.nItems]);
        snprintf(C.years[C.nItems], sizeof C.years[0], "%s", s->titles[i].year);
        snprintf(C.notes[C.nItems], sizeof C.notes[0], "%s", s->titles[i].note);
        C.nItems++;
      }
    }
    refresh_det_progress();
    det_ensure_visible(1);
  } else if (cc->isTmdb && cc->tmdbId > 0) {
    C.detLoading = 1;
    tmcol_open(cc->tmdbId, i18n_lang(), on_tmdb_open, (void *)(uintptr_t)C.detGen);
  }
}

static void open_current_item(void) {
  if (C.itemIdx < 0 || C.itemIdx >= C.nItems)
    return;
  DetailParams dp;
  memset(&dp, 0, sizeof dp);
  dp.it = C.items[C.itemIdx];
  app_go(SCR_DETAIL, &dp, 0);
}

static void jump_next_unwatched(void) {
  refresh_det_progress();
  if (C.nItems <= 0)
    return;
  if (C.firstUnwatched < 0) {
    sound_play(SND_TOGGLE);
    toast(T("Marathon 100% completed!"), 2400, NULL);
    C.zone = 1;
    C.itemIdx = C.nItems - 1;
    det_ensure_visible(0);
    return;
  }
  C.itemIdx = C.firstUnwatched;
  C.zone = 1;
  det_ensure_visible(0);
  sound_play(SND_TOGGLE);
  char msg[160];
  snprintf(msg, sizeof msg, "#%02d · %s", C.itemIdx + 1, C.items[C.itemIdx].name);
  toast(msg, 2200, NULL);
}

static void apply_search_query(const char *q) {
  if (C.tmdbReq) {
    net_cancel_queued(C.tmdbReq);
    C.tmdbReq = 0;
  }
  C.searchGen++;
  itemlist_clear(&C.tmdbHits);
  C.tmdbLoading = 0;
  snprintf(C.query, sizeof C.query, "%s", q ? q : "");
  size_t len = strlen(C.query);
  while (len && C.query[len - 1] == ' ')
    C.query[--len] = 0;
  if (!C.query[0] && C.barIdx > 6)
    C.barIdx = 6;
  if (C.query[0] && tmdb_has_key()) {
    C.tmdbLoading = 1;
    C.tmdbReq = tmcol_search(C.query, i18n_lang(), on_tmdb_search, (void *)(uintptr_t)C.searchGen);
    if (!C.tmdbReq)
      C.tmdbLoading = 0;
  }
  rebuild_hub(1);
}

static void search_open(void) {
  C.searchOpen = 1;
  snprintf(C.draft, sizeof C.draft, "%s", C.query);
  if (osk_system()) {
    osk_system_open(C.draft, KB_TEXT);
    return;
  }
  osk_open(&C.osk);
  C.osk.shift = !C.draft[0];
}

static void search_commit(void) {
  C.searchOpen = 0;
  osk_close(&C.osk);
  if (osk_system())
    nkb_close();
  apply_search_query(C.draft);
  C.zone = C.nCards > 0 ? 1 : 0;
  sound_play(SND_TOGGLE);
}

static void activate_hub_bar(int b) {
  C.barIdx = b;
  if (b >= 0 && b <= 5) {
    if (C.cat != b || C.query[0]) {
      C.cat = b;
      if (C.query[0])
        apply_search_query("");
      else
        rebuild_hub(1);
      orbs_push(&C.orbs, ORB_OK, 0.3f);
      sound_play(SND_TOGGLE);
    } else if (C.nCards > 0) {
      C.zone = 1;
      sound_focus();
    }
  } else if (b == 6) {
    search_open();
  } else if (b == 7 && C.query[0]) {
    apply_search_query("");
    C.barIdx = 6;
    sound_play(SND_TOGGLE);
  }
}

/* ---- Full-bleed unstretched Hero Stage (exact 1:1 natural aspect ratio via img_cover_uv) ---- */
static void draw_hero_bg(const char *bgUrl) {
  gfx_rect(0, 0, SB_W, SB_H, RGB(8, 9, 13));
  if (bgUrl && *bgUrl && strcmp(bgUrl, C.bgCur) != 0) {
    snprintf(C.bgPrev, sizeof C.bgPrev, "%s", C.bgCur);
    snprintf(C.bgCur, sizeof C.bgCur, "%s", bgUrl);
    C.bgSwitch = app_now();
  }
  float heroH = 620.0f;
  float boxAsp = SB_W / heroH;
  float k = clampf((float)((app_now() - C.bgSwitch) / 0.45), 0.0f, 1.0f);
  float curAsp = 0.0f, prevAsp = 0.0f;
  GLuint curTex = C.bgCur[0] ? img_get(C.bgCur, 1280, 720, &curAsp) : 0;
  if (!curTex)
    k = 0.0f;
  if (k < 1.0f && C.bgPrev[0]) {
    GLuint prevTex = img_get(C.bgPrev, 1280, 720, &prevAsp);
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
  gfx_rrect_h(0, 0, SB_W * 0.62f, heroH, 0, RGBA(8, 9, 13, 238), RGBA(8, 9, 13, 0));
  gfx_rrect_v(0, 0, SB_W, 135.0f, 0, RGBA(8, 9, 13, 178), RGBA(8, 9, 13, 0));
  gfx_rrect_v(0, 260.0f, SB_W, heroH - 260.0f + 4.0f, 0, RGBA(8, 9, 13, 0), RGB(8, 9, 13));

  /* Serene Apple TV studio ambient orbs */
  orbs_draw_col(&C.orbs, 0.20f, RGB(178, 192, 224), RGB(116, 134, 178));
}

/* ---- Screen Lifecycle ---- */
static void enter(const void *params) {
  (void)params;
  C.searchOpen = 0;
  if (C.nCards == 0 && !C.query[0]) {
    C.cat = SAGA_CAT_ALL;
    C.viewMode = 0;
    C.zone = 1;
    rebuild_hub(1);
  } else if (C.viewMode == 0) {
    rebuild_hub(0);
  } else {
    refresh_det_progress();
    det_ensure_visible(1);
  }
}

static void leave(void) {
  if (C.searchOpen) {
    C.searchOpen = 0;
    osk_close(&C.osk);
    if (osk_system())
      nkb_close();
  }
}

static void text_in(const char *u) {
  if (!C.searchOpen || !u)
    return;
  if (!strcmp(u, "\b")) {
    size_t n = strlen(C.draft);
    if (n) {
      n--;
      while (n && (C.draft[n] & 0xc0) == 0x80)
        n--;
      C.draft[n] = 0;
    }
    return;
  }
  if ((unsigned char)u[0] < ' ')
    return;
  size_t n = strlen(C.draft), m = strlen(u);
  if (n + m + 1 < sizeof C.draft) {
    memcpy(C.draft + n, u, m + 1);
    C.osk.shift = 0;
  }
}

static int key(int k) {
  if (C.searchOpen) {
    if (k == K_BACK && (!C.draft[0] || osk_system() || !C.osk.open)) {
      C.searchOpen = 0;
      osk_close(&C.osk);
      if (osk_system())
        nkb_close();
      return 1;
    }
    if (osk_system()) {
      if (k == K_OK) {
        if (nkb_on() && !SDL_IsTextInputActive() && !C.draft[0])
          osk_system_open(C.draft, KB_TEXT);
        else
          search_commit();
      }
      return 1;
    }
#if SB_WINDOWED
    if (k == K_OK && plat_text_input() && !app_ptr_pressing()) {
      search_commit();
      return 1;
    }
#endif
    if (osk_key(&C.osk, k, C.draft, sizeof C.draft - 1) == 2)
      search_commit();
    return 1;
  }

  /* ---- Mode 1: Inside a Collection ---- */
  if (C.viewMode == 1) {
    if (C.zone == 0) {
      if (k == K_UP) {
        topNav.idx = NAV_COLLECTIONS;
        topnav_focus();
        sound_focus();
        return 1;
      }
      if (k == K_DOWN && C.nItems > 0) {
        C.zone = 1;
        sound_focus();
        return 1;
      }
      if (k == K_LEFT && C.barIdx > 0) {
        C.barIdx--;
        sound_focus();
        return 1;
      }
      if (k == K_RIGHT && C.barIdx < 1) {
        C.barIdx++;
        sound_focus();
        return 1;
      }
      if (k == K_OK) {
        if (C.barIdx == 0) {
          C.viewMode = 0;
          C.zone = 1;
          sound_play(SND_TOGGLE);
        } else {
          jump_next_unwatched();
        }
        return 1;
      }
      if (k == K_BACK) {
        C.viewMode = 0;
        C.zone = 1;
        sound_focus();
        return 1;
      }
      return 0;
    }
    if (k == K_BACK) {
      C.viewMode = 0;
      C.zone = 1;
      sound_focus();
      return 1;
    }
    if (C.nItems <= 0) {
      C.zone = 0;
      return 1;
    }
    int r = C.itemIdx / COL_DET_COLS, c = C.itemIdx % COL_DET_COLS;
    if (k == K_LEFT && c > 0) {
      C.itemIdx--;
      orbs_push(&C.orbs, ORB_LEFT, 0.25f);
      sound_focus();
      return 1;
    }
    if (k == K_RIGHT && c + 1 < COL_DET_COLS && C.itemIdx + 1 < C.nItems) {
      C.itemIdx++;
      orbs_push(&C.orbs, ORB_RIGHT, 0.25f);
      sound_focus();
      return 1;
    }
    if (k == K_UP) {
      if (r == 0) {
        C.zone = 0;
        C.barIdx = 0;
      } else {
        C.itemIdx -= COL_DET_COLS;
        det_ensure_visible(0);
      }
      sound_focus();
      return 1;
    }
    if (k == K_DOWN) {
      if (C.itemIdx + COL_DET_COLS < C.nItems) {
        C.itemIdx += COL_DET_COLS;
        det_ensure_visible(0);
        sound_focus();
      } else if ((r + 1) * COL_DET_COLS < C.nItems) {
        C.itemIdx = C.nItems - 1;
        det_ensure_visible(0);
        sound_focus();
      }
      return 1;
    }
    if (k == K_OK) {
      open_current_item();
      return 1;
    }
    return 0;
  }

  /* ---- Mode 0: Collections Hub ---- */
  if (C.zone == 0) {
    int maxBar = C.query[0] ? 7 : 6;
    if (k == K_UP) {
      topNav.idx = NAV_COLLECTIONS;
      topnav_focus();
      sound_focus();
      return 1;
    }
    if (k == K_DOWN && C.nCards > 0) {
      C.zone = 1;
      sound_focus();
      return 1;
    }
    if (k == K_LEFT && C.barIdx > 0) {
      C.barIdx--;
      sound_focus();
      return 1;
    }
    if (k == K_RIGHT && C.barIdx < maxBar) {
      C.barIdx++;
      sound_focus();
      return 1;
    }
    if (k == K_OK) {
      activate_hub_bar(C.barIdx);
      return 1;
    }
    if (k == K_BACK) {
      if (C.query[0]) {
        apply_search_query("");
        return 1;
      }
      topNav.idx = NAV_COLLECTIONS;
      topnav_focus();
      return 1;
    }
    return 0;
  }

  if (C.nCards <= 0) {
    C.zone = 0;
    return 1;
  }
  int r = C.cardIdx / COL_HUB_COLS, c = C.cardIdx % COL_HUB_COLS;
  if (k == K_LEFT && c > 0) {
    C.cardIdx--;
    orbs_push(&C.orbs, ORB_LEFT, 0.25f);
    sound_focus();
    return 1;
  }
  if (k == K_RIGHT && c + 1 < COL_HUB_COLS && C.cardIdx + 1 < C.nCards) {
    C.cardIdx++;
    orbs_push(&C.orbs, ORB_RIGHT, 0.25f);
    sound_focus();
    return 1;
  }
  if (k == K_UP) {
    if (r == 0) {
      C.zone = 0;
      C.barIdx = C.cat;
    } else {
      C.cardIdx -= COL_HUB_COLS;
      hub_ensure_visible(0);
    }
    sound_focus();
    return 1;
  }
  if (k == K_DOWN) {
    if (C.cardIdx + COL_HUB_COLS < C.nCards) {
      C.cardIdx += COL_HUB_COLS;
      hub_ensure_visible(0);
      sound_focus();
    } else if ((r + 1) * COL_HUB_COLS < C.nCards) {
      C.cardIdx = C.nCards - 1;
      hub_ensure_visible(0);
      sound_focus();
    }
    return 1;
  }
  if (k == K_OK) {
    open_card(C.cardIdx);
    return 1;
  }
  if (k == K_BACK) {
    if (C.query[0]) {
      apply_search_query("");
      return 1;
    }
    C.zone = 0;
    C.barIdx = C.cat;
    sound_focus();
    return 1;
  }
  return 0;
}

static void tick(float dt) {
  if (dt > 0.05f)
    dt = 0.05f;
  osk_tick(&C.osk, dt);
  tween_tick(&C.hubY, dt);
  tween_tick(&C.detY, dt);
  pill_tick(&C.catPill, dt);
  orbs_step(&C.orbs, dt, 0, 1.15f, 2.8f);
  if (C.seenLibVer != lib_version() || C.seenTraktVer != traktrows_watched_version() ||
      C.seenOtaVer != sagas_ota_version()) {
    if (C.viewMode == 0)
      rebuild_hub(0);
    else {
      C.seenOtaVer = sagas_ota_version();
      refresh_det_progress();
    }
  }
  float wantP = 0.0f;
  if (C.viewMode == 1 && C.nItems > 0)
    wantP = (float)C.watchedCount / (float)C.nItems;
  else if (C.viewMode == 0 && C.cardIdx >= 0 && C.cardIdx < C.nCards && C.cards[C.cardIdx].count > 0)
    wantP = (float)C.cards[C.cardIdx].watched / (float)C.cards[C.cardIdx].count;
  C.progAnim += (wantP - C.progAnim) * fminf(1.0f, dt * 6.0f);
}

static void h_hbar_foc(int i, int b) { (void)b; topnav_leave(); C.zone = 0; C.barIdx = i; }
static void h_hbar_act(int i, int b) { (void)b; topnav_leave(); C.zone = 0; activate_hub_bar(i); }
static void h_card_foc(int i, int b) { (void)b; topnav_leave(); C.zone = 1; C.cardIdx = i; hub_ensure_visible(0); }
static void h_card_act(int i, int b) { (void)b; topnav_leave(); C.zone = 1; C.cardIdx = i; open_card(i); }
static void h_dbar_foc(int i, int b) { (void)b; topnav_leave(); C.zone = 0; C.barIdx = i; }
static void h_dbar_act(int i, int b) {
  (void)b;
  topnav_leave();
  C.zone = 0;
  C.barIdx = i;
  if (i == 0) {
    C.viewMode = 0;
    C.zone = 1;
  } else
    jump_next_unwatched();
}
static void h_item_foc(int i, int b) { (void)b; topnav_leave(); C.zone = 1; C.itemIdx = i; det_ensure_visible(0); }
static void h_item_act(int i, int b) { (void)b; topnav_leave(); C.zone = 1; C.itemIdx = i; open_current_item(); }

static void draw_search_overlay(void) {
  gfx_rect(0, 0, SB_W, SB_H, RGBA(7, 8, 12, 238));
  float kw = 10 * 76 + 9 * 8;
  float fx = SB_W * 0.5f - kw * 0.5f, fy = 260.0f, fh = 86.0f;
  text_draw(T("Search collections"), SB_W * 0.5f, 130.0f, 50, 600, WHITE_A(250), -1.0f, 0, ALIGN_CENTER);
  text_draw(T("Filter curated sagas or search any TMDB movie collection"), SB_W * 0.5f, 196.0f, 21, 400, WHITE_A(145), 0,
            960.0f, ALIGN_CENTER);
  lglass_shell(fx, fy, kw, fh, 20.0f, RGBA(18, 20, 30, 190), 1.0f);
  char shown[80];
  snprintf(shown, sizeof shown, "%s|", C.draft);
  text_draw(shown, SB_W * 0.5f, fy + (fh - text_line_height(34)) * 0.5f, 34, 600, WHITE_A(248), 0, kw - 48.0f,
            ALIGN_CENTER);
  osk_draw(&C.osk, fx, fy + fh + 58.0f, kw);
}

static void draw_detail_view(void) {
  const float padX = 96.0f;
  const char *bg = (C.itemIdx >= 0 && C.itemIdx < C.nItems) ? C.items[C.itemIdx].background : "";
  draw_hero_bg(bg);

  /* Editorial Eyebrow + Saga Progress */
  char eye[160];
  snprintf(eye, sizeof eye, "%s  \xc2\xb7  %s", T("COLLECTIONS"), C.openName);
  text_draw(eye, padX, 112.0f, 15, 600, WHITE_A(155), 1.8f, 1100.0f, ALIGN_LEFT);

  if (C.nItems > 0) {
    int pct = (C.watchedCount * 100 + C.nItems / 2) / C.nItems;
    char prog[64];
    snprintf(prog, sizeof prog, "%d / %d  \xc2\xb7  %d%%", C.watchedCount, C.nItems, pct);
    text_draw(prog, SB_W - padX, 109.0f, 16, 500, WHITE_A(185), 0.2f, 280.0f, ALIGN_RIGHT);
    float pbW = 180.0f, pbX = SB_W - padX - pbW, pbY = 136.0f;
    gfx_rrect(pbX, pbY, pbW, 3.0f, 1.5f, WHITE_A(34));
    if (C.progAnim > 0.004f)
      gfx_rrect(pbX, pbY, fmaxf(3.0f, pbW * C.progAnim), 3.0f, 1.5f, WHITE_A(228));
  }

  /* Hero Title Official Logo + Editorial Facts */
  if (C.itemIdx >= 0 && C.itemIdx < C.nItems) {
    const Item *it = &C.items[C.itemIdx];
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
      text_draw_wrapped(it->name, padX, logoBottom - 76.0f, 920.0f, 2, 48, 700, WHITE_A(255), -1.1f, ALIGN_LEFT, 56.0f);
    }

    int isSer = !strcmp(it->type, "series");
    char idxS[16];
    snprintf(idxS, sizeof idxS, "%02d", C.itemIdx + 1);
    float iw = text_width(idxS, 21, 700, 0);
    text_draw(idxS, padX, 304.0f, 21, 700, WHITE_A(248), 0, 60.0f, ALIGN_LEFT);

    char facts[256];
    snprintf(facts, sizeof facts, "   \xc2\xb7   %s   \xc2\xb7   %s   \xc2\xb7   %s",
             C.years[C.itemIdx][0] ? C.years[C.itemIdx] : "-",
             C.notes[C.itemIdx][0] ? C.notes[C.itemIdx] : C.openName, T(isSer ? "Series" : "Movie"));
    text_draw(facts, padX + iw, 304.0f, 21, 500, WHITE_A(196), -0.1f, SB_W - padX * 2.0f - iw, ALIGN_LEFT);

    float sx = padX, sy = 340.0f;
    text_draw(C.openSub, sx, sy, 17, 400, WHITE_A(132), 0, 760.0f, ALIGN_LEFT);
    float sw = text_width(C.openSub, 17, 400, 0);
    sx += sw > 760.0f ? 760.0f : sw;
    if (traktrows_effective_item_watched(it, lib_is_marked_watched(it))) {
      sx += 22.0f;
      icon_draw("check", sx, sy + 2.0f, 16.0f, RGB(154, 238, 190));
      sx += 22.0f;
      const char *wl = T("Watched");
      text_draw(wl, sx, sy, 17, 600, RGB(154, 238, 190), 0, 140.0f, ALIGN_LEFT);
      sx += text_width(wl, 17, 600, 0);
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

  /* Floating Liquid Glass Action Bar */
  float barY = 394.0f, barH = 52.0f;
  int barFoc = !topNav.active && C.zone == 0;
  char backLbl[64];
  snprintf(backLbl, sizeof backLbl, "\xe2\x86\x90  %s", T("Collections"));
  float bw0 = text_width(backLbl, 19, 600, 0) + 48.0f;
  int f0 = barFoc && C.barIdx == 0;
  if (f0) {
    gfx_shadow(padX, barY + 6.0f, bw0, barH, barH * 0.5f, 20.0f, WHITE_A(36));
    gfx_rrect(padX, barY, bw0, barH, barH * 0.5f, WHITE_A(248));
  } else {
    lglass_shell(padX, barY, bw0, barH, barH * 0.5f, RGBA(14, 15, 22, 165), 0.90f);
  }
  text_draw(backLbl, padX + bw0 * 0.5f, barY + (barH - text_line_height(19)) * 0.5f, 19, 600,
            f0 ? RGB(10, 11, 16) : WHITE_A(232), -0.1f, bw0 - 20.0f, ALIGN_CENTER);
  hit_add(padX, barY, bw0, barH, h_dbar_foc, h_dbar_act, 0, 0);

  const char *nxLbl = T("Next unwatched");
  float bw1 = text_width(nxLbl, 19, 600, 0) + 64.0f;
  float bx1 = padX + bw0 + 14.0f;
  int f1 = barFoc && C.barIdx == 1;
  if (f1) {
    gfx_shadow(bx1, barY + 6.0f, bw1, barH, barH * 0.5f, 20.0f, WHITE_A(36));
    gfx_rrect(bx1, barY, bw1, barH, barH * 0.5f, WHITE_A(248));
  } else {
    lglass_shell(bx1, barY, bw1, barH, barH * 0.5f, RGBA(14, 15, 22, 165), 0.90f);
  }
  icon_draw("play", bx1 + 22.0f, barY + (barH - 14.0f) * 0.5f, 14.0f, f1 ? RGB(10, 11, 16) : WHITE_A(225));
  text_draw(nxLbl, bx1 + 44.0f, barY + (barH - text_line_height(19)) * 0.5f, 19, f1 ? 600 : 500,
            f1 ? RGB(10, 11, 16) : WHITE_A(228), -0.1f, bw1 - 56.0f, ALIGN_LEFT);
  hit_add(bx1, barY, bw1, barH, h_dbar_foc, h_dbar_act, 1, 0);

  /* Clean hairline divider */
  gfx_rrect_h(padX, 470.0f, (SB_W - padX * 2.0f) * 0.5f, 1.0f, 0, WHITE_A(0), WHITE_A(38));
  gfx_rrect_h(SB_W * 0.5f, 470.0f, (SB_W - padX * 2.0f) * 0.5f, 1.0f, 0, WHITE_A(38), WHITE_A(0));

  /* 6-Column Chronological Poster Shelf */
  float gridTop = 486.0f;
  float cw = 262.0f, ch = 393.0f, cgap = 30.0f, rgap = 34.0f;
  float gridW = COL_DET_COLS * cw + (COL_DET_COLS - 1) * cgap;
  float gx0 = (SB_W - gridW) * 0.5f, gy0 = gridTop + 26.0f;

  if (C.detLoading) {
    text_draw(T("Loading collection\xe2\x80\xa6"), SB_W * 0.5f, SB_H * 0.72f, 26, 500, WHITE_A(165), 0, 0, ALIGN_CENTER);
    return;
  }
  if (C.nItems == 0) {
    text_draw(T("No titles found in this collection"), SB_W * 0.5f, SB_H * 0.72f, 26, 500, WHITE_A(155), 0, 0,
              ALIGN_CENTER);
    return;
  }

  gfx_clip_push(0, gridTop, SB_W, SB_H - gridTop);
  float scroll = C.detY.v;
  int firstRow = (int)(scroll / (ch + rgap)) - 1;
  if (firstRow < 0)
    firstRow = 0;
  int startI = firstRow * COL_DET_COLS;
  int endI = (firstRow + 4) * COL_DET_COLS;
  if (endI > C.nItems)
    endI = C.nItems;

  for (int pass = 0; pass < 2; pass++) {
    for (int i = startI; i < endI; i++) {
      int foc = !topNav.active && C.zone == 1 && C.itemIdx == i;
      if ((pass == 0 && foc) || (pass == 1 && !foc))
        continue;
      int r = i / COL_DET_COLS, c = i % COL_DET_COLS;
      float cx = gx0 + c * (cw + cgap);
      float cy = gy0 + r * (ch + rgap) - scroll;
      if (cy + ch < gridTop - 30.0f || cy > SB_H + 60.0f)
        continue;
      const Item *it = &C.items[i];
      unsigned long long lk = lift_key(&C.items[0], i);
      float lifted = lift_begin_z(lk, foc, 0.0f, cx, cy, cw, ch, 16.0f, 0.065f);
      char pbuf[512];
      const char *purl = sb_poster_of(it, pbuf, sizeof pbuf);
      GLuint tex = purl && *purl ? img_get_shaped(purl, (int)cw, (int)ch, 16.0f, 1) : 0;
      if (tex)
        gfx_image(tex, cx, cy, cw, ch, 0, WHITE_A(255), 0, 0, 1, 1);
      else {
        ph_surface(cx, cy, cw, ch, 16.0f);
        text_draw_wrapped(it->name, cx + cw * 0.5f, cy + ch * 0.40f, cw - 36.0f, 4, 20, 600, WHITE_A(195), 0, ALIGN_CENTER,
                          26.0f);
      }
      gfx_rrect_v(cx, cy + ch - 62.0f, cw, 62.0f, 16.0f, RGBA(6, 7, 11, 0), RGBA(6, 7, 11, 168));
      char numStr[12];
      snprintf(numStr, sizeof numStr, "%02d", i + 1);
      text_draw(numStr, cx + 14.0f, cy + ch - 32.0f, 16, 600, WHITE_A(foc ? 245 : 175), 0.3f, 44.0f, ALIGN_LEFT);
      card_poster_badges(it, cx, cy, cw, 0, 1.0f);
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
      hit_add(cx, cy, cw, ch, h_item_foc, h_item_act, i, 0);
    }
  }
  gfx_clip_pop();
}

static void draw(void) {
  if (C.viewMode == 1) {
    draw_detail_view();
    return;
  }

  const float padX = 96.0f;
  const ColCard *fc = (C.cardIdx >= 0 && C.cardIdx < C.nCards) ? &C.cards[C.cardIdx] : NULL;
  draw_hero_bg(fc ? fc->backdrop : "");

  /* ---- 1) Hero Stage: Curated Collections Editorial Header ---- */
  char eye[96];
  snprintf(eye, sizeof eye, "%s  \xc2\xb7  %d %s", T("COLLECTIONS"), C.nCards,
           C.query[0] ? T("results") : T("curated sagas"));
  text_draw(eye, padX, 112.0f, 15, 600, WHITE_A(152), 2.0f, 640.0f, ALIGN_LEFT);

  if (fc && fc->count > 0) {
    int pct = (fc->watched * 100 + fc->count / 2) / fc->count;
    char prog[64];
    snprintf(prog, sizeof prog, "%d / %d  \xc2\xb7  %d%%", fc->watched, fc->count, pct);
    text_draw(prog, SB_W - padX, 109.0f, 16, 500, WHITE_A(185), 0.2f, 280.0f, ALIGN_RIGHT);
    float pbW = 180.0f, pbX = SB_W - padX - pbW, pbY = 136.0f;
    gfx_rrect(pbX, pbY, pbW, 3.0f, 1.5f, WHITE_A(34));
    if (C.progAnim > 0.004f)
      gfx_rrect(pbX, pbY, fmaxf(3.0f, pbW * C.progAnim), 3.0f, 1.5f, WHITE_A(228));
  }

  if (fc) {
    text_draw(fc->name, padX, 186.0f, 50, 700, WHITE_A(255), -1.2f, 1140.0f, ALIGN_LEFT);
    text_draw(fc->subtitle, padX, 256.0f, 22, 400, WHITE_A(198), -0.1f, 960.0f, ALIGN_LEFT);
    char meta[96];
    if (fc->isTmdb)
      snprintf(meta, sizeof meta, "%s  \xc2\xb7  %s", T("TMDB Collection"), T("Press OK to explore"));
    else
      snprintf(meta, sizeof meta, "%d %s  \xc2\xb7  %s", fc->count, T("titles in order"), T("Press OK to explore"));
    text_draw(meta, padX, 304.0f, 18, 500, WHITE_A(138), 0, 720.0f, ALIGN_LEFT);
  } else {
    text_draw(T("Collections"), padX, 190.0f, 50, 700, WHITE_A(255), -1.2f, 900.0f, ALIGN_LEFT);
    text_draw(C.tmdbLoading ? T("Searching TMDB collections\xe2\x80\xa6") : T("No collections matched your search"),
              padX, 260.0f, 22, 400, WHITE_A(170), 0, 900.0f, ALIGN_LEFT);
  }

  /* ---- 2) Unified Floating Apple Liquid Glass Bar (Categories + Search) ---- */
  float barY = 394.0f, barH = 52.0f;
  int barFoc = !topNav.active && C.zone == 0 && !C.searchOpen;
  const char *catLbl[6] = {
    T("All"),
    T("Fantasy"),
    T("Action & Sci-Fi"),
    T("Animation"),
    T("Classics"),
    T("Horror")
  };
  float segW[6], segX[6], segPad = 5.0f, segGap = 4.0f, capW = segPad * 2.0f;
  for (int i = 0; i < 6; i++) {
    segW[i] = text_width(catLbl[i], 19, 600, 0) + 34.0f;
    capW += segW[i] + (i < 5 ? segGap : 0.0f);
  }
  float sx = padX + segPad;
  for (int i = 0; i < 6; i++) {
    segX[i] = sx;
    sx += segW[i] + segGap;
  }
  int pillT = (barFoc && C.barIdx < 6) ? C.barIdx : C.cat;
  pill_to(&C.catPill, segX[pillT], barY + 5.0f, segW[pillT], barH - 10.0f);

  lglass_light(0.14f + 0.15f * pillT);
  lglass_shell(padX, barY, capW, barH, barH * 0.5f, RGBA(14, 15, 22, 165), 0.92f);
  if (C.catPill.a.v > 0.01f && ((barFoc && C.barIdx < 6) || !C.query[0])) {
    int lit = barFoc && C.barIdx < 6;
    float px0 = C.catPill.x.v, py0 = C.catPill.y.v, pw0 = C.catPill.w.v, ph0 = C.catPill.h.v, pa = C.catPill.a.v;
    if (lit) {
      gfx_shadow(px0, py0 + 4.0f, pw0, ph0, ph0 * 0.5f, 16.0f, WHITE_A((int)(32 * pa)));
      gfx_rrect(px0, py0, pw0, ph0, ph0 * 0.5f, WHITE_A((int)(246 * pa)));
    } else {
      gfx_rrect(px0, py0, pw0, ph0, ph0 * 0.5f, WHITE_A((int)(36 * pa)));
      gfx_ring(px0, py0, pw0, ph0, ph0 * 0.5f, 1.0f, WHITE_A((int)(62 * pa)));
    }
  }
  for (int i = 0; i < 6; i++) {
    int f = barFoc && C.barIdx == i;
    int act = !C.query[0] && C.cat == i;
    text_draw(catLbl[i], segX[i] + segW[i] * 0.5f, barY + (barH - text_line_height(19)) * 0.5f, 19,
              f || act ? 600 : 500, f ? RGB(10, 11, 16) : act ? WHITE_A(250) : WHITE_A(178), -0.1f, segW[i] - 16.0f,
              ALIGN_CENTER);
    hit_add(segX[i], barY, segW[i], barH, h_hbar_foc, h_hbar_act, i, 0);
  }

  /* Right: Search Collection Liquid Glass Pill (+ optional Clear pill when filtering) */
  float rightEdge = SB_W - padX;
  if (C.query[0]) {
    const char *clrLbl = T("Clear");
    float clrW = text_width(clrLbl, 18, 600, 0) + 40.0f;
    float clrX = rightEdge - clrW;
    int cf = barFoc && C.barIdx == 7;
    if (cf)
      gfx_rrect(clrX, barY, clrW, barH, barH * 0.5f, WHITE_A(248));
    else
      lglass_shell(clrX, barY, clrW, barH, barH * 0.5f, RGBA(14, 15, 22, 165), 0.90f);
    text_draw(clrLbl, clrX + clrW * 0.5f, barY + (barH - text_line_height(18)) * 0.5f, 18, 600,
              cf ? RGB(10, 11, 16) : WHITE_A(222), 0, clrW - 16.0f, ALIGN_CENTER);
    hit_add(clrX, barY, clrW, barH, h_hbar_foc, h_hbar_act, 7, 0);
    rightEdge = clrX - 12.0f;
  }

  char srchLbl[96];
  if (C.query[0])
    snprintf(srchLbl, sizeof srchLbl, "%s", C.query);
  else
    snprintf(srchLbl, sizeof srchLbl, "%s", T("Search collection"));
  float srchW = fminf(340.0f, fmaxf(220.0f, text_width(srchLbl, 19, 600, 0) + 70.0f));
  float srchX = rightEdge - srchW;
  int sf = barFoc && C.barIdx == 6;
  if (sf) {
    gfx_shadow(srchX, barY + 6.0f, srchW, barH, barH * 0.5f, 20.0f, WHITE_A(36));
    gfx_rrect(srchX, barY, srchW, barH, barH * 0.5f, WHITE_A(248));
  } else {
    lglass_shell(srchX, barY, srchW, barH, barH * 0.5f, RGBA(14, 15, 22, 165), 0.92f);
  }
  icon_draw("nav_search", srchX + 20.0f, barY + (barH - 20.0f) * 0.5f, 20.0f, sf ? RGB(10, 11, 16) : WHITE_A(220));
  text_draw(srchLbl, srchX + 50.0f, barY + (barH - text_line_height(19)) * 0.5f, 19, sf || C.query[0] ? 600 : 500,
            sf ? RGB(10, 11, 16) : WHITE_A(232), -0.1f, srchW - 64.0f, ALIGN_LEFT);
  hit_add(srchX, barY, srchW, barH, h_hbar_foc, h_hbar_act, 6, 0);

  /* Clean hairline divider */
  gfx_rrect_h(padX, 470.0f, (SB_W - padX * 2.0f) * 0.5f, 1.0f, 0, WHITE_A(0), WHITE_A(38));
  gfx_rrect_h(SB_W * 0.5f, 470.0f, (SB_W - padX * 2.0f) * 0.5f, 1.0f, 0, WHITE_A(38), WHITE_A(0));

  /* ---- 3) 4-Column 16:9 Showcase Collection Cards ---- */
  float gridTop = 486.0f;
  float cw = 412.0f, ch = 232.0f, cgap = 26.0f, rgap = 30.0f;
  float gridW = COL_HUB_COLS * cw + (COL_HUB_COLS - 1) * cgap;
  float gx0 = (SB_W - gridW) * 0.5f, gy0 = gridTop + 22.0f;

  if (C.nCards > 0) {
    gfx_clip_push(0, gridTop, SB_W, SB_H - gridTop);
    float scroll = C.hubY.v;
    int firstRow = (int)(scroll / (ch + rgap)) - 1;
    if (firstRow < 0)
      firstRow = 0;
    int startI = firstRow * COL_HUB_COLS;
    int endI = (firstRow + 4) * COL_HUB_COLS;
    if (endI > C.nCards)
      endI = C.nCards;

    for (int pass = 0; pass < 2; pass++) {
      for (int i = startI; i < endI; i++) {
        int foc = !topNav.active && C.zone == 1 && C.cardIdx == i && !C.searchOpen;
        if ((pass == 0 && foc) || (pass == 1 && !foc))
          continue;
        int r = i / COL_HUB_COLS, c = i % COL_HUB_COLS;
        float cx = gx0 + c * (cw + cgap);
        float cy = gy0 + r * (ch + rgap) - scroll;
        if (cy + ch < gridTop - 30.0f || cy > SB_H + 50.0f)
          continue;

        const ColCard *cc = &C.cards[i];
        unsigned long long lk = lift_key(&C.cards[0], i);
        float lifted = lift_begin_z(lk, foc, 0.0f, cx, cy, cw, ch, 18.0f, 0.055f);

        /* Crisp 16:9 widescreen artwork (fit 2 = upper cover crop, zero stretching!) */
        GLuint tex = cc->backdrop[0] ? img_get_shaped(cc->backdrop, (int)cw, (int)ch, 18.0f, 2) : 0;
        if (tex)
          gfx_image(tex, cx, cy, cw, ch, 0, WHITE_A(255), 0, 0, 1, 1);
        else
          ph_surface(cx, cy, cw, ch, 18.0f);

        /* Editorial bottom scrim for clean Apple typography */
        gfx_rrect_v(cx, cy + ch * 0.34f, cw, ch * 0.66f, 18.0f, RGBA(6, 7, 11, 0), RGBA(6, 7, 11, 224));

        text_draw(cc->name, cx + 18.0f, cy + ch - 56.0f, 21, 700, WHITE_A(252), -0.3f, cw - 36.0f, ALIGN_LEFT);
        char sub[64];
        if (cc->isTmdb)
          snprintf(sub, sizeof sub, "TMDB");
        else if (cc->watched > 0)
          snprintf(sub, sizeof sub, "%d / %d %s", cc->watched, cc->count, T("watched"));
        else
          snprintf(sub, sizeof sub, "%d %s", cc->count, T("titles"));
        text_draw(sub, cx + 18.0f, cy + ch - 28.0f, 15, 500, WHITE_A(168), 0, cw - 36.0f, ALIGN_LEFT);

        /* Delicate progress hairline along card bottom when started */
        if (cc->count > 0 && cc->watched > 0) {
          float frac = (float)cc->watched / (float)cc->count;
          gfx_rrect(cx + 18.0f, cy + ch - 8.0f, cw - 36.0f, 2.5f, 1.25f, WHITE_A(36));
          gfx_rrect(cx + 18.0f, cy + ch - 8.0f, fmaxf(4.0f, (cw - 36.0f) * frac), 2.5f, 1.25f, WHITE_A(228));
        }

        if (lifted > 0.04f) {
          lglass_rim(cx, cy, cw, ch, 18.0f, 0.06f * lifted, 0.42f * lifted, 1);
          gfx_ring(cx, cy, cw, ch, 18.0f, 2.0f, WHITE_A((int)(228.0f * lifted)));
        } else {
          gfx_ring(cx, cy, cw, ch, 18.0f, 1.0f, WHITE_A(24));
        }

        lift_end(lk, cx, cy, cw, ch, 18.0f);
        hit_add(cx, cy, cw, ch, h_card_foc, h_card_act, i, 0);
      }
    }
    gfx_clip_pop();
  }

  if (C.searchOpen)
    draw_search_overlay();
}

static const Item *focused(void) {
  if (C.viewMode == 1 && !topNav.active && C.zone == 1 && C.itemIdx >= 0 && C.itemIdx < C.nItems)
    return &C.items[C.itemIdx];
  return NULL;
}

void collections_tab_from_bar(void) {
  C.zone = 0;
  C.barIdx = C.viewMode == 0 ? C.cat : 0;
}

Screen collectionsTabScreen = { enter, leave, key, tick, draw, focused, NULL, text_in, NULL, NULL, NULL, NULL };
