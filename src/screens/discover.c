/* CUSTOM_FORK: Stremio-Origin style Discover screen:
   3-pill filter strip (Type | Catalog | Genre) directly above an infinite-scrolling 6-column crisp RGBA poster grid.
   Pulls types, catalogs, and genre options dynamically from all enabled Stremio addons! */
#include "screens/discover.h"
#include "core/addons.h"
#include "core/app.h"
#include "core/hit.h"
#include "core/i18n.h"
#include "core/json.h"
#include "core/keys.h"
#include "core/stremio.h"
#include "ui/gfx.h"
#include "ui/img.h"
#include "ui/text.h"
#include "ui/widgets.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>

#define D_COLS 6
#define D_MAX_TYPES 12
#define D_MAX_CATS 96
#define D_MAX_GENRES 96
#define D_MAX_ITEMS 600

typedef struct {
  CatalogDef def;
  char name[96];
  char addon[64];
  char genres[D_MAX_GENRES][48];
  int ngenres;
  int genreReq;
} DiscCat;

static struct {
  char types[D_MAX_TYPES][24];
  int ntypes, typeIdx;

  DiscCat cats[D_MAX_CATS];
  int ncats, catIdx;

  int genreIdx; /* 0 = All (unless genreReq, then genres[0]) */

  int focusZone; /* 0 = filter strip, 1 = poster grid */
  int pillIdx;   /* 0 = Type, 1 = Catalog, 2 = Genre */
  int pickerOpen; /* 0 = closed, 1 = dropdown open for pillIdx */
  int pickerIdx;
  float pickerScroll;

  ItemList items;
  int idx, loading, empty, paging, more, skipAt;
  double pageAt;
  Tween gridY;
  unsigned gen;
  int built;
} D;

static void build_types(void) {
  D.ntypes = 0;
  snprintf(D.types[D.ntypes++], sizeof D.types[0], "movie");
  snprintf(D.types[D.ntypes++], sizeof D.types[0], "series");
  const cJSON *ads = sb_addons(), *ad;
  cJSON_ArrayForEach(ad, ads) {
    if (!sb_addon_on(ad))
      continue;
    const cJSON *cats = js_arr(js_obj(ad, "manifest"), "catalogs"), *c;
    cJSON_ArrayForEach(c, cats) {
      const char *tp = js_str(c, "type", "");
      if (!*tp || !strcmp(tp, "tv") || !strcmp(tp, "channel"))
        continue;
      int seen = 0;
      for (int i = 0; i < D.ntypes; i++)
        if (!strcasecmp(D.types[i], tp)) {
          seen = 1;
          break;
        }
      if (!seen && D.ntypes < D_MAX_TYPES)
        snprintf(D.types[D.ntypes++], sizeof D.types[0], "%s", tp);
    }
  }
  if (D.typeIdx >= D.ntypes)
    D.typeIdx = 0;
}

static void build_cats_for_type(void) {
  D.ncats = 0;
  const char *wantType = D.ntypes > 0 ? D.types[D.typeIdx] : "movie";
  const cJSON *ads = sb_addons(), *ad;
  cJSON_ArrayForEach(ad, ads) {
    if (!sb_addon_on(ad))
      continue;
    char base[ADDON_URL_MAX];
    addon_base(ad, base, sizeof base);
    if (!*base)
      continue;
    const char *aname = addon_name(ad);
    const cJSON *cats = js_arr(js_obj(ad, "manifest"), "catalogs"), *c;
    cJSON_ArrayForEach(c, cats) {
      if (D.ncats >= D_MAX_CATS)
        break;
      const char *tp = js_str(c, "type", "");
      const char *cid = js_str(c, "id", "");
      if (!*tp || !*cid || strcasecmp(tp, wantType) != 0)
        continue;
      char defEx[200];
      if (addon_cat_default_extra(c, defEx, sizeof defEx) < 0)
        continue; /* search-only catalog */

      DiscCat *dc = &D.cats[D.ncats];
      memset(dc, 0, sizeof *dc);
      const char *cname = js_str(c, "name", cid);
      snprintf(dc->name, sizeof dc->name, "%s", *cname ? cname : cid);
      snprintf(dc->addon, sizeof dc->addon, "%s", aname);
      snprintf(dc->def.title, sizeof dc->def.title, "%s", dc->name);
      snprintf(dc->def.type, sizeof dc->def.type, "%s", tp);
      addon_url(dc->def.path, sizeof dc->def.path, base, "catalog", tp, cid, NULL);
      /* strip trailing .json from path for sb_catalog_page */
      size_t pl = strlen(dc->def.path);
      if (pl > 5 && !strcmp(dc->def.path + pl - 5, ".json"))
        dc->def.path[pl - 5] = 0;
      snprintf(dc->def.extra, sizeof dc->def.extra, "%s", defEx);
      addon_url(dc->def.url, sizeof dc->def.url, base, "catalog", tp, cid, *defEx ? defEx : NULL);
      dc->def.skip = addon_cat_extra(c, "skip", NULL, NULL, NULL);

      int greq = 0;
      const cJSON *gopts = NULL;
      if (addon_cat_extra(c, "genre", &greq, &gopts, NULL) && cJSON_IsArray(gopts)) {
        dc->genreReq = greq;
        const cJSON *g;
        cJSON_ArrayForEach(g, gopts) {
          if (dc->ngenres >= D_MAX_GENRES)
            break;
          if (cJSON_IsString(g) && g->valuestring[0])
            snprintf(dc->genres[dc->ngenres++], sizeof dc->genres[0], "%s", g->valuestring);
        }
      }
      D.ncats++;
    }
  }
  if (D.catIdx >= D.ncats)
    D.catIdx = 0;
  D.genreIdx = 0;
}

static CatalogDef active_def(void) {
  CatalogDef d;
  memset(&d, 0, sizeof d);
  if (D.ncats <= 0)
    return d;
  const DiscCat *dc = &D.cats[D.catIdx];
  d = dc->def;
  const char *selGenre = NULL;
  if (dc->ngenres > 0) {
    if (dc->genreReq)
      selGenre = dc->genres[D.genreIdx < dc->ngenres ? D.genreIdx : 0];
    else if (D.genreIdx > 0 && D.genreIdx - 1 < dc->ngenres)
      selGenre = dc->genres[D.genreIdx - 1];
  }
  if (selGenre && *selGenre) {
    char ex[200] = "";
    addon_extra_add(ex, sizeof ex, "genre", selGenre);
    snprintf(d.extra, sizeof d.extra, "%s", ex);
    snprintf(d.url, sizeof d.url, "%s/%s.json", d.path, ex);
  } else {
    d.extra[0] = 0;
    snprintf(d.url, sizeof d.url, "%s.json", d.path);
  }
  return d;
}

static void on_disc_page(ItemList *l, int more, void *ud) {
  if ((unsigned)(uintptr_t)ud != D.gen) {
    itemlist_free(l);
    return;
  }
  D.paging = 0;
  if (!l) {
    if (D.items.n == 0) {
      D.loading = 0;
      D.empty = 1;
      D.more = 0;
    } else
      D.pageAt = app_now() + 8;
    return;
  }
  Item *a = realloc(D.items.items, (size_t)(D.items.n + l->n + 1) * sizeof(Item));
  if (!a) {
    itemlist_free(l);
    D.loading = 0;
    D.more = 0;
    return;
  }
  D.items.items = a;
  int add = 0;
  for (int i = 0; i < l->n && D.items.n < D_MAX_ITEMS; i++) {
    const Item *it = &l->items[i];
    if (!it->id[0])
      continue;
    int dup = 0;
    for (int j = 0; j < D.items.n; j++)
      if (!strcmp(D.items.items[j].id, it->id)) {
        dup = 1;
        break;
      }
    if (!dup) {
      D.items.items[D.items.n++] = *it;
      add++;
    }
  }
  D.skipAt += l->total > 0 ? l->total : l->n;
  if (more == 0 || !l->total || !add || D.items.n >= D_MAX_ITEMS)
    D.more = 0;
  D.loading = 0;
  D.empty = D.items.n == 0;
  itemlist_free(l);
}

static void load_grid(void) {
  D.gen++;
  itemlist_clear(&D.items);
  D.idx = 0;
  D.skipAt = 0;
  D.more = (D.ncats > 0 && D.cats[D.catIdx].def.skip) ? 1 : 0;
  D.paging = 0;
  D.pageAt = 0;
  D.empty = 0;
  tween_set(&D.gridY, 0);
  if (D.ncats <= 0) {
    D.loading = 0;
    D.empty = 1;
    D.more = 0;
    return;
  }
  D.loading = 1;
  D.paging = 1;
  CatalogDef def = active_def();
  sb_catalog_page(&def, 0, on_disc_page, (void *)(uintptr_t)D.gen);
}

void discover_invalidate(void) {
  D.built = 0;
}

void discover_from_bar(void) {
  D.pickerOpen = 0;
  D.focusZone = 0;
}

static const char *type_label(const char *tp) {
  if (!strcasecmp(tp, "movie"))
    return T("Movies");
  if (!strcasecmp(tp, "series"))
    return T("Shows");
  return tp;
}

static int picker_count(void) {
  if (D.pillIdx == 0)
    return D.ntypes;
  if (D.pillIdx == 1)
    return D.ncats;
  if (D.ncats <= 0)
    return 1;
  const DiscCat *dc = &D.cats[D.catIdx];
  return dc->genreReq ? (dc->ngenres > 0 ? dc->ngenres : 1) : (dc->ngenres + 1);
}

static void picker_label(int i, char *out, size_t cap) {
  if (D.pillIdx == 0) {
    snprintf(out, cap, "%s", i < D.ntypes ? type_label(D.types[i]) : "");
    return;
  }
  if (D.pillIdx == 1) {
    if (i < D.ncats)
      snprintf(out, cap, "%s  \xc2\xb7  %s", D.cats[i].name, D.cats[i].addon);
    else
      out[0] = 0;
    return;
  }
  if (D.ncats <= 0) {
    snprintf(out, cap, "%s", T("All"));
    return;
  }
  const DiscCat *dc = &D.cats[D.catIdx];
  if (dc->genreReq)
    snprintf(out, cap, "%s", i < dc->ngenres ? T(dc->genres[i]) : T("All"));
  else if (i == 0)
    snprintf(out, cap, "%s", T("All genres"));
  else
    snprintf(out, cap, "%s", (i - 1) < dc->ngenres ? T(dc->genres[i - 1]) : "");
}

static void open_picker(void) {
  D.pickerOpen = 1;
  D.pickerIdx = D.pillIdx == 0 ? D.typeIdx : D.pillIdx == 1 ? D.catIdx : D.genreIdx;
  int n = picker_count();
  if (D.pickerIdx >= n)
    D.pickerIdx = 0;
  D.pickerScroll = 0;
}

static void pick_value(int val) {
  D.pickerOpen = 0;
  if (D.pillIdx == 0) {
    if (val != D.typeIdx && val < D.ntypes) {
      D.typeIdx = val;
      D.catIdx = 0;
      build_cats_for_type();
      load_grid();
    }
  } else if (D.pillIdx == 1) {
    if (val != D.catIdx && val < D.ncats) {
      D.catIdx = val;
      D.genreIdx = 0;
      load_grid();
    }
  } else {
    if (val != D.genreIdx) {
      D.genreIdx = val;
      load_grid();
    }
  }
}

static void enter(const void *p) {
  (void)p;
  D.pickerOpen = 0;
  if (!D.built) {
    build_types();
    build_cats_for_type();
    D.built = 1;
    D.focusZone = 0;
    D.pillIdx = 0;
    load_grid();
  }
}

static void leave(void) {
  D.pickerOpen = 0;
}

static void open_focused(void) {
  if (D.idx < 0 || D.idx >= D.items.n)
    return;
  DetailParams dp;
  memset(&dp, 0, sizeof dp);
  dp.it = D.items.items[D.idx];
  app_go(SCR_DETAIL, &dp, 0);
}

static int key(int k) {
  if (D.pickerOpen) {
    int n = picker_count();
    if (k == K_BACK) {
      D.pickerOpen = 0;
      return 1;
    }
    if (k == K_UP && D.pickerIdx > 0)
      D.pickerIdx--;
    else if (k == K_DOWN && D.pickerIdx < n - 1)
      D.pickerIdx++;
    else if (k == K_OK)
      pick_value(D.pickerIdx);
    return 1;
  }

  if (D.focusZone == 0) {
    if (k == K_UP) {
      topnav_focus();
      return 1;
    }
    if (k == K_DOWN && D.items.n > 0) {
      D.focusZone = 1;
      return 1;
    }
    if (k == K_LEFT && D.pillIdx > 0)
      D.pillIdx--;
    else if (k == K_RIGHT && D.pillIdx < 2)
      D.pillIdx++;
    else if (k == K_OK)
      open_picker();
    else if (k == K_BACK) {
      topnav_focus();
      return 1;
    }
    return 1;
  }

  /* Grid navigation */
  int row = D.idx / D_COLS, col = D.idx % D_COLS;
  if (k == K_LEFT && col > 0)
    D.idx--;
  else if (k == K_RIGHT && col < D_COLS - 1 && D.idx + 1 < D.items.n)
    D.idx++;
  else if (k == K_UP) {
    if (row == 0)
      D.focusZone = 0;
    else
      D.idx -= D_COLS;
  } else if (k == K_DOWN) {
    if (D.idx + D_COLS < D.items.n)
      D.idx += D_COLS;
    else if ((row + 1) * D_COLS < D.items.n)
      D.idx = D.items.n - 1;
  } else if (k == K_OK) {
    open_focused();
  } else if (k == K_BACK) {
    D.focusZone = 0;
  }
  return 1;
}

static void tick(float dt) {
  (void)dt;
  /* Auto-page when nearing bottom of grid */
  if (D.more && !D.paging && D.items.n > 0 && app_now() >= D.pageAt) {
    int totalRows = (D.items.n + D_COLS - 1) / D_COLS;
    int curRow = D.idx / D_COLS;
    if (curRow >= totalRows - 3) {
      D.paging = 1;
      CatalogDef def = active_def();
      sb_catalog_page(&def, D.skipAt, on_disc_page, (void *)(uintptr_t)D.gen);
    }
  }
  int row = D.focusZone == 1 ? (D.idx / D_COLS) : 0;
  float targetY = row > 0 ? (float)row * 412.0f - 40.0f : 0.0f;
  if (targetY < 0)
    targetY = 0;
  tween_to(&D.gridY, targetY, 0.22f, EASE_OUT);
  tween_tick(&D.gridY, dt);
}

static void h_pill_foc(int i, int b) {
  (void)b;
  if (!D.pickerOpen) {
    D.focusZone = 0;
    D.pillIdx = i;
  }
}
static void h_pill_act(int i, int b) {
  (void)b;
  D.focusZone = 0;
  D.pillIdx = i;
  open_picker();
}
static void h_card_foc(int i, int b) {
  (void)b;
  if (!D.pickerOpen) {
    D.focusZone = 1;
    D.idx = i;
  }
}
static void h_card_act(int i, int b) {
  (void)b;
  if (!D.pickerOpen) {
    D.focusZone = 1;
    D.idx = i;
    open_focused();
  }
}
static void h_pick_foc(int i, int b) {
  (void)b;
  D.pickerIdx = i;
}
static void h_pick_act(int i, int b) {
  (void)b;
  pick_value(i);
}

static void draw(void) {
  /* Filter strip directly under top bar */
  float sx = 92.0f, sy = 128.0f, ph = 58.0f, gap = 22.0f;
  float pw[3] = { 240.0f, 520.0f, 320.0f };
  char labels[3][140];
  snprintf(labels[0], sizeof labels[0], "%s: %s", T("Type"), D.ntypes > 0 ? type_label(D.types[D.typeIdx]) : "—");
  if (D.ncats > 0)
    snprintf(labels[1], sizeof labels[1], "%s (%s)", D.cats[D.catIdx].name, D.cats[D.catIdx].addon);
  else
    snprintf(labels[1], sizeof labels[1], "%s", T("No catalogs"));

  char gCur[64];
  snprintf(gCur, sizeof gCur, "%s", T("All genres"));
  if (D.ncats > 0) {
    const DiscCat *dc = &D.cats[D.catIdx];
    if (dc->genreReq && dc->ngenres > 0)
      snprintf(gCur, sizeof gCur, "%s", T(dc->genres[D.genreIdx < dc->ngenres ? D.genreIdx : 0]));
    else if (!dc->genreReq && D.genreIdx > 0 && D.genreIdx - 1 < dc->ngenres)
      snprintf(gCur, sizeof gCur, "%s", T(dc->genres[D.genreIdx - 1]));
  }
  snprintf(labels[2], sizeof labels[2], "%s: %s", T("Genre"), gCur);

  float x = sx;
  for (int i = 0; i < 3; i++) {
    int foc = !topNav.active && !D.pickerOpen && D.focusZone == 0 && D.pillIdx == i;
    gfx_rrect(x, sy, pw[i], ph, 29.0f, foc ? WHITE_A(242) : WHITE_A(24));
    if (!foc)
      gfx_ring(x, sy, pw[i], ph, 29.0f, 1.5f, WHITE_A(65));
    text_draw(labels[i], x + 26.0f, sy + ph * 0.5f - text_line_height(24) * 0.5f, 24, foc ? 700 : 500,
              foc ? RGB(14, 14, 20) : WHITE_A(235), 0, pw[i] - 74.0f, ALIGN_LEFT);
    text_draw("\xe2\x96\xbe", x + pw[i] - 24.0f, sy + ph * 0.5f - text_line_height(22) * 0.5f, 22, 600,
              foc ? RGBA(14, 14, 20, 190) : WHITE_A(155), 0, 0, ALIGN_RIGHT);
    hit_add(x, sy, pw[i], ph, h_pill_foc, h_pill_act, i, 0);
    x += pw[i] + gap;
  }

  /* Focused item title & metadata bar */
  if (D.focusZone == 1 && D.idx >= 0 && D.idx < D.items.n) {
    const Item *it = &D.items.items[D.idx];
    char info[320];
    if (it->metaLine[0])
      snprintf(info, sizeof info, "%s  \xc2\xb7  %s", it->name, it->metaLine);
    else
      snprintf(info, sizeof info, "%s", it->name);
    text_draw(info, SB_W - 92.0f, sy + ph * 0.5f - text_line_height(24) * 0.5f, 24, 600, WHITE_A(215), 0, 610.0f,
              ALIGN_RIGHT);
  } else if (D.items.n > 0) {
    char cnt[64];
    snprintf(cnt, sizeof cnt, "%d%s", D.items.n, D.more ? "+" : "");
    text_draw(cnt, SB_W - 92.0f, sy + ph * 0.5f - text_line_height(22) * 0.5f, 22, 500, WHITE_A(140), 0, 200.0f,
              ALIGN_RIGHT);
  }

  /* Poster grid (clipped cleanly below filter strip so scrolling never overlaps pills) */
  float gx0 = 92.0f, gy0 = 222.0f;
  float cw = 266.0f, ch = 376.0f, cgap = 28.0f, rgap = 36.0f;
  if (D.loading && D.items.n == 0) {
    text_draw(T("Loading\xe2\x80\xa6"), SB_W * 0.5f, SB_H * 0.52f, 30, 500, WHITE_A(170), 0, 0, ALIGN_CENTER);
  } else if (D.empty) {
    text_draw(T("No titles found for this filter"), SB_W * 0.5f, SB_H * 0.52f, 30, 500, WHITE_A(170), 0, 0, ALIGN_CENTER);
  } else {
    gfx_clip_push(0, 200.0f, SB_W, SB_H - 200.0f);
    float scroll = D.gridY.v;
    int firstRow = (int)(scroll / (ch + rgap)) - 1;
    if (firstRow < 0)
      firstRow = 0;
    int lastRow = firstRow + 4;
    for (int i = firstRow * D_COLS; i < D.items.n && i < (lastRow + 1) * D_COLS; i++) {
      int r = i / D_COLS, c = i % D_COLS;
      float cx = gx0 + c * (cw + cgap);
      float cy = gy0 + r * (ch + rgap) - scroll;
      if (cy + ch < 190.0f || cy > SB_H + 40.0f)
        continue;
      int foc = !topNav.active && !D.pickerOpen && D.focusZone == 1 && D.idx == i;
      const Item *it = &D.items.items[i];
      float sc = foc ? 1.06f : 1.0f;
      gfx_scale_push(sc, sc, cx + cw * 0.5f, cy + ch * 0.5f);
      gfx_rrect(cx, cy, cw, ch, 16.0f, RGBA(28, 30, 42, 235));
      char pbuf[512];
      const char *purl = sb_poster_of(it, pbuf, sizeof pbuf);
      GLuint tex = purl && *purl ? img_get_shaped(purl, (int)cw, (int)ch, 16.0f, 1) : 0;
      if (tex)
        gfx_image(tex, cx, cy, cw, ch, 0, WHITE_A(255), 0, 0, 1, 1);
      else
        text_draw(it->name, cx + cw * 0.5f, cy + ch * 0.45f, 22, 600, WHITE_A(185), 0, cw - 28.0f, ALIGN_CENTER);
      if (foc)
        gfx_ring_out(cx, cy, cw, ch, 16.0f, 4.0f, WHITE_A(255));
      gfx_scale_pop();
      hit_add(cx, cy, cw, ch, h_card_foc, h_card_act, i, 0);
    }
    gfx_clip_pop();
  }

  /* Filter dropdown overlay */
  if (D.pickerOpen) {
    gfx_rect(0, 0, SB_W, SB_H, RGBA(0, 0, 0, 160));
    int n = picker_count();
    float dw = 680.0f, rowH = 62.0f, maxVis = 10;
    int vis = n < maxVis ? n : (int)maxVis;
    float dh = 96.0f + vis * rowH + 24.0f;
    float dx = SB_W * 0.5f - dw * 0.5f, dy = SB_H * 0.5f - dh * 0.5f;
    gfx_rrect(dx, dy, dw, dh, 24.0f, RGBA(20, 22, 32, 248));
    gfx_ring(dx, dy, dw, dh, 24.0f, 1.5f, WHITE_A(55));
    const char *hdr = D.pillIdx == 0 ? T("Choose type") : D.pillIdx == 1 ? T("Choose catalog") : T("Choose genre");
    text_draw(hdr, dx + 36.0f, dy + 28.0f, 32, 700, WHITE_A(245), 0, dw - 72.0f, ALIGN_LEFT);

    int start = 0;
    if (D.pickerIdx >= vis)
      start = D.pickerIdx - vis + 1;
    for (int k = 0; k < vis && start + k < n; k++) {
      int idx = start + k;
      float ry = dy + 88.0f + k * rowH;
      int foc = idx == D.pickerIdx;
      gfx_rrect(dx + 22.0f, ry, dw - 44.0f, rowH - 6.0f, 14.0f, foc ? WHITE_A(242) : WHITE_A(14));
      char lb[160];
      picker_label(idx, lb, sizeof lb);
      text_draw(lb, dx + 44.0f, ry + (rowH - 6.0f) * 0.5f - text_line_height(24) * 0.5f, 24, foc ? 700 : 500,
                foc ? RGB(14, 14, 20) : WHITE_A(230), 0, dw - 88.0f, ALIGN_LEFT);
      hit_add(dx + 22.0f, ry, dw - 44.0f, rowH - 6.0f, h_pick_foc, h_pick_act, idx, 0);
    }
  }
}

static const Item *focused(void) {
  if (D.focusZone == 1 && !D.pickerOpen && D.idx >= 0 && D.idx < D.items.n)
    return &D.items.items[D.idx];
  return NULL;
}

Screen discoverScreen = { enter, leave, key, tick, draw, focused, NULL, NULL, NULL, NULL, NULL, NULL };
