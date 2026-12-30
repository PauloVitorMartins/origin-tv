/* CUSTOM_FORK: CinePaulo Supercharged Discover Hub:
   Combines 3 discovery engines in one fluid TV screen:
     1) Origin's native personalized "For You" (recs.c — up to 36 personalized TMDB rows + unified Mix)
     2) Per-profile Trakt Personalized Discovery (For You, Because you watched <X>, Trending, Popular,
        Most Watched, Favorited, Anticipated, Box Office — with 15 genres & infinite paging!)
     3) All enabled Stremio addon catalogs (Type | Catalog | Genre | infinite skip paging)
   Plus Quick Mood Chips for 1-click switching and a "Surprise Me" button that picks an unwatched gem! */
#include "screens/discover.h"
#include "core/addons.h"
#include "core/app.h"
#include "core/hit.h"
#include "core/i18n.h"
#include "core/json.h"
#include "core/keys.h"
#include "core/recs.h"
#include "core/stremio.h"
#include "core/traktrows.h"
#include "ui/gfx.h"
#include "ui/icon.h" /* CUSTOM_FORK: consistent vector check icon on watched cards */
#include "ui/img.h"
#include "ui/sound.h"
#include "ui/text.h"
#include "ui/widgets.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <time.h>

#define D_COLS 6
#define D_MAX_TYPES 12
#define D_MAX_CATS 128
#define D_MAX_GENRES 96
#define D_MAX_ITEMS 2400 /* CUSTOM_FORK: sustainable deep infinite scroll */
#define D_MAX_CHIPS 8

enum { SRC_ADDON = 0, SRC_TRAKT = 1, SRC_RECS_MIX = 2, SRC_RECS_ROW = 3 };

typedef struct {
  int srcKind;
  int recsPg;
  int recsRow;
  CatalogDef def;
  char name[112];
  char addon[64];
  char traktUrl[128];
  int traktCanGenre;
  int traktCanPage;
  char genres[D_MAX_GENRES][48];
  char genreSlugs[D_MAX_GENRES][48];
  int ngenres;
  int genreReq;
} DiscCat;

typedef struct {
  char label[48];
  int catIdx;
} QuickChip;

static const struct {
  const char *label;
  const char *slug;
} TRAKT_GENRES[] = {
  { "Action", "action" },
  { "Adventure", "adventure" },
  { "Animation", "animation" },
  { "Anime", "anime" },
  { "Comedy", "comedy" },
  { "Crime", "crime" },
  { "Documentary", "documentary" },
  { "Drama", "drama" },
  { "Family", "family" },
  { "Fantasy", "fantasy" },
  { "Horror", "horror" },
  { "Mystery", "mystery" },
  { "Romance", "romance" },
  { "Sci-Fi", "science-fiction" },
  { "Thriller", "thriller" },
};
#define N_TRAKT_GENRES ((int)(sizeof TRAKT_GENRES / sizeof *TRAKT_GENRES))

static struct {
  char types[D_MAX_TYPES][24];
  int ntypes, typeIdx;

  DiscCat cats[D_MAX_CATS];
  int ncats, catIdx;

  QuickChip chips[D_MAX_CHIPS];
  int nchips, visChips, chipIdx;

  int genreIdx; /* 0 = All (unless genreReq, then genres[0]) */

  int focusZone; /* 0 = filter pills, 1 = quick chips, 2 = poster grid */
  int pillIdx;   /* 0 = Type, 1 = Catalog, 2 = Genre, 3 = Surprise Me */
  int pickerOpen;
  int pickerIdx;

  ItemList items;
  int idx, loading, empty, paging, more, skipAt;
  double pageAt;
  Tween gridY;
  unsigned gen, seenRecsVer;
  int built;
} D;

static void add_trakt_genres(DiscCat *dc) {
  dc->genreReq = 0;
  dc->ngenres = 0;
  for (int i = 0; i < N_TRAKT_GENRES && dc->ngenres < D_MAX_GENRES; i++) {
    snprintf(dc->genres[dc->ngenres], sizeof dc->genres[0], "%s", TRAKT_GENRES[i].label);
    snprintf(dc->genreSlugs[dc->ngenres], sizeof dc->genreSlugs[0], "%s", TRAKT_GENRES[i].slug);
    dc->ngenres++;
  }
}

static void add_trakt_cat(const char *name, const char *traktUrl, const char *type, int canGenre, int canPage) {
  if (D.ncats >= D_MAX_CATS)
    return;
  DiscCat *dc = &D.cats[D.ncats++];
  memset(dc, 0, sizeof *dc);
  dc->srcKind = SRC_TRAKT;
  snprintf(dc->name, sizeof dc->name, "%s", name);
  snprintf(dc->addon, sizeof dc->addon, "Trakt");
  snprintf(dc->traktUrl, sizeof dc->traktUrl, "%s", traktUrl);
  snprintf(dc->def.type, sizeof dc->def.type, "%s", type);
  dc->traktCanGenre = canGenre;
  dc->traktCanPage = canPage;
  if (canGenre)
    add_trakt_genres(dc);
}

static void add_chip(const char *label, int catIdx) {
  if (D.nchips >= D_MAX_CHIPS || catIdx < 0 || catIdx >= D.ncats)
    return;
  snprintf(D.chips[D.nchips].label, sizeof D.chips[0].label, "%s", label);
  D.chips[D.nchips].catIdx = catIdx;
  D.nchips++;
}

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
  D.nchips = 0;
  const char *wantType = D.ntypes > 0 ? D.types[D.typeIdx] : "movie";
  int isMovie = !strcasecmp(wantType, "movie");
  int isSeries = !strcasecmp(wantType, "series");

  /* 1) Origin's native personalized "For You" engine (recs.c — TMDB taste math) */
  if ((isMovie || isSeries) && recs_on()) {
    int pg = isSeries ? RECS_PG_SHOWS : RECS_PG_MOVIES;
    int nr = recs_rows_k(pg);
    if (nr > 0) {
      int mixIdx = D.ncats;
      DiscCat *mix = &D.cats[D.ncats++];
      memset(mix, 0, sizeof *mix);
      mix->srcKind = SRC_RECS_MIX;
      mix->recsPg = pg;
      snprintf(mix->name, sizeof mix->name, "%s", T("For You \xe2\x80\x94 Personalized Mix"));
      snprintf(mix->addon, sizeof mix->addon, "%s", T("Personalized"));
      add_chip(T("For You"), mixIdx);

      for (int i = 0; i < nr && D.ncats < D_MAX_CATS && i < 24; i++) {
        char rtitle[128];
        int rk = 0, cnt = 0;
        if (!recs_row_info_k(pg, i, rtitle, sizeof rtitle, &rk, &cnt) || cnt <= 0)
          continue;
        DiscCat *rc = &D.cats[D.ncats++];
        memset(rc, 0, sizeof *rc);
        rc->srcKind = SRC_RECS_ROW;
        rc->recsPg = pg;
        rc->recsRow = i;
        snprintf(rc->name, sizeof rc->name, "%s", rtitle);
        snprintf(rc->addon, sizeof rc->addon, "%s", T("For You"));
      }
    }
  }

  /* 2) Per-profile Trakt Personalized & Trending Discovery (works even without TMDB key!) */
  if ((isMovie || isSeries) && traktrows_available()) {
    traktrows_refresh_lists(NULL);
    const char *tkKind = isSeries ? "shows" : "movies";
    char u[128];

    int fyIdx = D.ncats;
    snprintf(u, sizeof u, "trakt:recommendations/%s", tkKind);
    add_trakt_cat(T("For You (Trakt)"), u, wantType, 0, 0);
    add_chip(D.nchips == 0 ? T("For You") : T("Trakt For You"), fyIdx);

    int trIdx = D.ncats;
    snprintf(u, sizeof u, "trakt:trending/%s", tkKind);
    add_trakt_cat(T("Trending Now"), u, wantType, 1, 1);
    add_chip(T("Trending"), trIdx);

    int popIdx = D.ncats;
    snprintf(u, sizeof u, "trakt:popular/%s", tkKind);
    add_trakt_cat(T("Most Popular"), u, wantType, 1, 1);
    add_chip(T("Popular"), popIdx);

    int wIdx = D.ncats;
    snprintf(u, sizeof u, "trakt:watched/%s", tkKind);
    add_trakt_cat(T("Most Watched This Week"), u, wantType, 1, 1);
    add_chip(T("Weekly Top"), wIdx);

    int favIdx = D.ncats;
    snprintf(u, sizeof u, "trakt:favorited/%s", tkKind);
    add_trakt_cat(T("Most Favorited"), u, wantType, 1, 1);
    add_chip(T("Favorited"), favIdx);

    int antIdx = D.ncats;
    snprintf(u, sizeof u, "trakt:anticipated/%s", tkKind);
    add_trakt_cat(T("Most Anticipated"), u, wantType, 1, 1);
    add_chip(T("Anticipated"), antIdx);

    if (isMovie) {
      int boIdx = D.ncats;
      add_trakt_cat(T("Box Office Hits"), "trakt:boxoffice", wantType, 0, 0);
      add_chip(T("Box Office"), boIdx);
    }
  }

  /* 3) All enabled Stremio addon catalogs (Cinemeta + per-profile custom addons) */
  int firstAddonCat = D.ncats;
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
      dc->srcKind = SRC_ADDON;
      const char *cname = js_str(c, "name", cid);
      snprintf(dc->name, sizeof dc->name, "%s", *cname ? cname : cid);
      snprintf(dc->addon, sizeof dc->addon, "%s", aname);
      snprintf(dc->def.title, sizeof dc->def.title, "%s", dc->name);
      snprintf(dc->def.type, sizeof dc->def.type, "%s", tp);
      addon_url(dc->def.path, sizeof dc->def.path, base, "catalog", tp, cid, NULL);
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
          if (cJSON_IsString(g) && g->valuestring[0]) {
            snprintf(dc->genres[dc->ngenres], sizeof dc->genres[0], "%s", g->valuestring);
            snprintf(dc->genreSlugs[dc->ngenres], sizeof dc->genreSlugs[0], "%s", g->valuestring);
            dc->ngenres++;
          }
        }
      }
      D.ncats++;
    }
  }
  /* Fill remaining quick chips with top addon catalogs */
  for (int i = firstAddonCat; i < D.ncats && D.nchips < D_MAX_CHIPS; i++)
    add_chip(D.cats[i].name, i);

  if (D.catIdx >= D.ncats)
    D.catIdx = 0;
  D.genreIdx = 0;
  D.chipIdx = 0;
  for (int i = 0; i < D.nchips; i++)
    if (D.chips[i].catIdx == D.catIdx) {
      D.chipIdx = i;
      break;
    }
}

static CatalogDef active_addon_def(void) {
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
    /* Preserve default addon extras computed by addon_cat_default_extra() */
    if (!d.extra[0])
      snprintf(d.url, sizeof d.url, "%s.json", d.path);
  }
  return d;
}

static void active_trakt_url(char *out, size_t cap) {
  const DiscCat *dc = &D.cats[D.catIdx];
  if (dc->traktCanGenre && D.genreIdx > 0 && D.genreIdx - 1 < dc->ngenres) {
    snprintf(out, cap, "%s?genre=%s", dc->traktUrl, dc->genreSlugs[D.genreIdx - 1]);
  } else {
    snprintf(out, cap, "%s", dc->traktUrl);
  }
}

static void append_items_dedup(const ItemList *l) {
  if (!l || l->n <= 0)
    return;
  Item *a = realloc(D.items.items, (size_t)(D.items.n + l->n + 1) * sizeof(Item));
  if (!a)
    return;
  D.items.items = a;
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
    if (!dup)
      D.items.items[D.items.n++] = *it;
  }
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
  int before = D.items.n;
  append_items_dedup(l);
  int add = D.items.n - before;
  /* For Trakt paginated rows (page = skip/42 + 1), always advance by 42 so 37..41-item pages don't loop page 1 */
  if (D.catIdx >= 0 && D.catIdx < D.ncats && D.cats[D.catIdx].srcKind == SRC_TRAKT)
    D.skipAt += 42;
  else
    D.skipAt += l->total > 0 ? l->total : l->n;
  if (more == 0 || !l->total || !add || D.items.n >= D_MAX_ITEMS)
    D.more = 0;
  D.loading = 0;
  D.empty = D.items.n == 0;
  itemlist_free(l);
}

static void load_recs_into_grid(const DiscCat *dc) {
  D.loading = 0;
  D.paging = 0;
  D.more = 0;
  if (dc->srcKind == SRC_RECS_MIX) {
    ItemList bill;
    memset(&bill, 0, sizeof bill);
    if (recs_billboard_k(dc->recsPg, &bill) > 0)
      append_items_dedup(&bill);
    itemlist_clear(&bill);
    int nr = recs_rows_k(dc->recsPg);
    for (int i = 0; i < nr && D.items.n < D_MAX_ITEMS; i++) {
      ItemList row;
      memset(&row, 0, sizeof row);
      if (recs_row_items_k(dc->recsPg, i, &row) > 0)
        append_items_dedup(&row);
      itemlist_clear(&row);
    }
  } else {
    ItemList row;
    memset(&row, 0, sizeof row);
    if (recs_row_items_k(dc->recsPg, dc->recsRow, &row) > 0)
      append_items_dedup(&row);
    itemlist_clear(&row);
  }
  D.empty = D.items.n == 0;
}

static void load_grid(void) {
  D.gen++;
  itemlist_clear(&D.items);
  D.idx = 0;
  D.skipAt = 0;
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
  const DiscCat *dc = &D.cats[D.catIdx];
  for (int i = 0; i < D.nchips; i++)
    if (D.chips[i].catIdx == D.catIdx) {
      D.chipIdx = i;
      break;
    }
  if (dc->srcKind == SRC_RECS_MIX || dc->srcKind == SRC_RECS_ROW) {
    load_recs_into_grid(dc);
    return;
  }
  if (dc->srcKind == SRC_TRAKT) {
    D.more = dc->traktCanPage;
    D.loading = 1;
    D.paging = 1;
    char tu[192];
    active_trakt_url(tu, sizeof tu);
    traktrows_fetch_page(tu, 0, on_disc_page, (void *)(uintptr_t)D.gen);
    return;
  }
  D.more = dc->def.skip ? 1 : 0;
  D.loading = 1;
  D.paging = 1;
  CatalogDef def = active_addon_def();
  sb_catalog_page(&def, 0, on_disc_page, (void *)(uintptr_t)D.gen);
}

static void surprise_me(void) {
  if (D.items.n <= 0) {
    toast(T("Loading suggestions\xe2\x80\xa6"), 2000, NULL);
    return;
  }
  static int seeded;
  if (!seeded) {
    srand((unsigned)time(NULL));
    seeded = 1;
  }
  int cand[D_MAX_ITEMS], nc = 0;
  for (int i = 0; i < D.items.n && nc < D_MAX_ITEMS; i++) {
    if (!traktrows_effective_item_watched(&D.items.items[i], lib_is_marked_watched(&D.items.items[i])))
      cand[nc++] = i;
  }
  int pick = nc > 0 ? cand[rand() % nc] : (rand() % D.items.n);
  D.idx = pick;
  const Item *it = &D.items.items[pick];
  sound_play(SND_TOGGLE);
  toast(T1("Pick for you: {s}", "s", it->name), 2800, NULL);
  DetailParams dp;
  memset(&dp, 0, sizeof dp);
  dp.it = *it;
  app_go(SCR_DETAIL, &dp, 0);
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
  if (D.pillIdx == 3) {
    surprise_me();
    return;
  }
  D.pickerOpen = 1;
  D.pickerIdx = D.pillIdx == 0 ? D.typeIdx : D.pillIdx == 1 ? D.catIdx : D.genreIdx;
  int n = picker_count();
  if (D.pickerIdx >= n)
    D.pickerIdx = 0;
}

static void pick_value(int val) {
  D.pickerOpen = 0;
  sound_play(SND_TOGGLE);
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
  unsigned rv = recs_version();
  if (!D.built) {
    D.seenRecsVer = rv;
    build_types();
    build_cats_for_type();
    D.built = 1;
    D.focusZone = 0;
    D.pillIdx = 0;
    load_grid();
  } else if (D.seenRecsVer != rv) {
    /* Only refresh when actively viewing a Recs catalog; never wipe Trakt/Addon scroll & focus on Detail return! */
    D.seenRecsVer = rv;
    if (D.catIdx >= 0 && D.catIdx < D.ncats &&
        (D.cats[D.catIdx].srcKind == SRC_RECS_MIX || D.cats[D.catIdx].srcKind == SRC_RECS_ROW)) {
      build_cats_for_type();
      load_grid();
    }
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
    if (k == K_UP && D.pickerIdx > 0) {
      D.pickerIdx--;
      sound_focus();
    } else if (k == K_DOWN && D.pickerIdx < n - 1) {
      D.pickerIdx++;
      sound_focus();
    } else if (k == K_OK)
      pick_value(D.pickerIdx);
    return 1;
  }

  if (D.focusZone == 0) {
    if (k == K_UP) {
      topnav_focus();
      return 1;
    }
    if (k == K_DOWN) {
      if (D.nchips > 0)
        D.focusZone = 1;
      else if (D.items.n > 0)
        D.focusZone = 2;
      sound_focus();
      return 1;
    }
    if (k == K_LEFT && D.pillIdx > 0) {
      D.pillIdx--;
      sound_focus();
    } else if (k == K_RIGHT && D.pillIdx < 3) {
      D.pillIdx++;
      sound_focus();
    } else if (k == K_OK)
      open_picker();
    else if (k == K_BACK) {
      topnav_focus();
      return 1;
    }
    return 1;
  }

  if (D.focusZone == 1) {
    if (k == K_UP) {
      D.focusZone = 0;
      sound_focus();
      return 1;
    }
    if (k == K_DOWN && D.items.n > 0) {
      D.focusZone = 2;
      sound_focus();
      return 1;
    }
    int maxChips = D.visChips > 0 ? D.visChips : D.nchips;
    if (k == K_LEFT && D.chipIdx > 0) {
      D.chipIdx--;
      sound_focus();
    } else if (k == K_RIGHT && D.chipIdx < maxChips - 1) {
      D.chipIdx++;
      sound_focus();
    } else if (k == K_OK && D.chipIdx < maxChips) {
      int targetCat = D.chips[D.chipIdx].catIdx;
      if (targetCat != D.catIdx) {
        D.catIdx = targetCat;
        D.genreIdx = 0;
        sound_play(SND_TOGGLE);
        load_grid();
      }
    } else if (k == K_BACK) {
      D.focusZone = 0;
    }
    return 1;
  }

  /* Grid navigation (focusZone == 2) */
  int row = D.idx / D_COLS, col = D.idx % D_COLS;
  if (k == K_LEFT && col > 0) {
    D.idx--;
    sound_focus();
  } else if (k == K_RIGHT && col < D_COLS - 1 && D.idx + 1 < D.items.n) {
    D.idx++;
    sound_focus();
  } else if (k == K_UP) {
    if (row == 0)
      D.focusZone = D.nchips > 0 ? 1 : 0;
    else
      D.idx -= D_COLS;
    sound_focus();
  } else if (k == K_DOWN) {
    if (D.idx + D_COLS < D.items.n) {
      D.idx += D_COLS;
      sound_focus();
    } else if ((row + 1) * D_COLS < D.items.n) {
      D.idx = D.items.n - 1;
      sound_focus();
    }
  } else if (k == K_OK) {
    open_focused();
  } else if (k == K_BACK) {
    D.focusZone = D.nchips > 0 ? 1 : 0;
  }
  return 1;
}

static void tick(float dt) {
  (void)dt;
  if (D.more && !D.paging && D.items.n > 0 && app_now() >= D.pageAt && D.ncats > 0) {
    int totalRows = (D.items.n + D_COLS - 1) / D_COLS;
    int curRow = D.idx / D_COLS;
    if (curRow >= totalRows - 3) {
      D.paging = 1;
      const DiscCat *dc = &D.cats[D.catIdx];
      if (dc->srcKind == SRC_TRAKT) {
        char tu[192];
        active_trakt_url(tu, sizeof tu);
        traktrows_fetch_page(tu, D.skipAt, on_disc_page, (void *)(uintptr_t)D.gen);
      } else if (dc->srcKind == SRC_ADDON) {
        CatalogDef def = active_addon_def();
        sb_catalog_page(&def, D.skipAt, on_disc_page, (void *)(uintptr_t)D.gen);
      }
    }
  }
  int row = D.focusZone == 2 ? (D.idx / D_COLS) : 0;
  float targetY = row > 0 ? (float)row * 412.0f - 28.0f : 0.0f;
  if (targetY < 0)
    targetY = 0;
  tween_to(&D.gridY, targetY, 0.22f, EASE_OUT);
  tween_tick(&D.gridY, dt);
}

static void h_pill_foc(int i, int b) {
  (void)b;
  if (!D.pickerOpen) {
    topnav_leave();
    D.focusZone = 0;
    D.pillIdx = i;
  }
}
static void h_pill_act(int i, int b) {
  (void)b;
  if (!D.pickerOpen) {
    topnav_leave();
    D.focusZone = 0;
    D.pillIdx = i;
    open_picker();
  }
}
static void h_chip_foc(int i, int b) {
  (void)b;
  if (!D.pickerOpen) {
    topnav_leave();
    D.focusZone = 1;
    D.chipIdx = i;
  }
}
static void h_chip_act(int i, int b) {
  (void)b;
  if (!D.pickerOpen && i < D.nchips) {
    topnav_leave();
    D.focusZone = 1;
    D.chipIdx = i;
    int targetCat = D.chips[i].catIdx;
    if (targetCat != D.catIdx) {
      D.catIdx = targetCat;
      D.genreIdx = 0;
      sound_play(SND_TOGGLE);
      load_grid();
    }
  }
}
static void h_card_foc(int i, int b) {
  (void)b;
  if (!D.pickerOpen) {
    topnav_leave();
    D.focusZone = 2;
    D.idx = i;
  }
}
static void h_card_act(int i, int b) {
  (void)b;
  if (!D.pickerOpen) {
    topnav_leave();
    D.focusZone = 2;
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
  /* CUSTOM_FORK: Subtle atmospheric backdrop bleed behind focused title for cinema depth */
  if (D.focusZone == 2 && D.idx >= 0 && D.idx < D.items.n && D.items.items[D.idx].background[0]) {
    GLuint btex = img_get_shaped(D.items.items[D.idx].background, 960, 540, 0, 1);
    if (btex) {
      gfx_image(btex, 0, 0, SB_W, SB_H, 0, WHITE_A(30), 0, 0, 1, 1);
      gfx_rrect_v(0, 0, SB_W, SB_H, 0, RGBA(10, 11, 18, 175), RGBA(8, 9, 14, 238));
    }
  }
  /* Row 1: Filter strip (Type | Catalog/Suggestion | Genre | Surprise Me) */
  float sx = 92.0f, sy = 118.0f, ph = 54.0f, gap = 18.0f;
  float pw[4] = { 210.0f, 520.0f, 270.0f, 230.0f };
  char labels[4][140];
  snprintf(labels[0], sizeof labels[0], "%s: %s", T("Type"), D.ntypes > 0 ? type_label(D.types[D.typeIdx]) : "\xe2\x80\x94");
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
  snprintf(labels[3], sizeof labels[3], "\xe2\x9c\xa6  %s", T("Surprise me"));

  float x = sx;
  for (int i = 0; i < 4; i++) {
    int foc = !topNav.active && !D.pickerOpen && D.focusZone == 0 && D.pillIdx == i;
    uint32_t bg = foc ? WHITE_A(245) : (i == 3 ? acc_a(0.32f) : WHITE_A(24));
    gfx_rrect(x, sy, pw[i], ph, 27.0f, bg);
    if (!foc)
      gfx_ring(x, sy, pw[i], ph, 27.0f, 1.5f, i == 3 ? acc_a(0.65f) : WHITE_A(65));
    if (i == 3) {
      text_draw(labels[i], x + pw[i] * 0.5f, sy + ph * 0.5f - text_line_height(22) * 0.5f, 22, 700,
                foc ? RGB(14, 14, 20) : WHITE_A(245), 0, pw[i] - 28.0f, ALIGN_CENTER);
    } else {
      text_draw(labels[i], x + 22.0f, sy + ph * 0.5f - text_line_height(22) * 0.5f, 22, foc ? 700 : 500,
                foc ? RGB(14, 14, 20) : WHITE_A(235), 0, pw[i] - 62.0f, ALIGN_LEFT);
      text_draw("\xe2\x96\xbe", x + pw[i] - 20.0f, sy + ph * 0.5f - text_line_height(20) * 0.5f, 20, 600,
                foc ? RGBA(14, 14, 20, 190) : WHITE_A(155), 0, 0, ALIGN_RIGHT);
    }
    hit_add(x, sy, pw[i], ph, h_pill_foc, h_pill_act, i, 0);
    x += pw[i] + gap;
  }

  /* Focused item title & metadata bar on the right */
  if (D.focusZone == 2 && D.idx >= 0 && D.idx < D.items.n) {
    const Item *it = &D.items.items[D.idx];
    char info[320];
    if (it->metaLine[0])
      snprintf(info, sizeof info, "%s  \xc2\xb7  %s", it->name, it->metaLine);
    else
      snprintf(info, sizeof info, "%s", it->name);
    text_draw(info, SB_W - 92.0f, sy + ph * 0.5f - text_line_height(22) * 0.5f, 22, 600, WHITE_A(225), 0, 440.0f,
              ALIGN_RIGHT);
  } else if (D.items.n > 0) {
    char cnt[64];
    snprintf(cnt, sizeof cnt, "%d%s %s", D.items.n, D.more ? "+" : "", T("titles"));
    text_draw(cnt, SB_W - 92.0f, sy + ph * 0.5f - text_line_height(20) * 0.5f, 20, 500, WHITE_A(145), 0, 220.0f,
              ALIGN_RIGHT);
  }

  /* Row 2: Quick Mood / Suggestion Chips for instant 1-tap switching */
  float gridTop = 200.0f;
  D.visChips = 0;
  if (D.nchips > 0) {
    float cy = 186.0f, ch = 42.0f, cx = sx;
    for (int i = 0; i < D.nchips; i++) {
      int active = D.chips[i].catIdx == D.catIdx;
      int foc = !topNav.active && !D.pickerOpen && D.focusZone == 1 && D.chipIdx == i;
      float tw = text_width(D.chips[i].label, 19, foc || active ? 700 : 500, 0);
      float cw = tw + 38.0f;
      if (cx + cw > SB_W - 92.0f)
        break;
      D.visChips = i + 1;
      uint32_t bg = foc ? WHITE_A(245) : (active ? acc_a(0.42f) : WHITE_A(16));
      gfx_rrect(cx, cy, cw, ch, 21.0f, bg);
      if (!foc)
        gfx_ring(cx, cy, cw, ch, 21.0f, 1.0f, active ? acc_a(0.75f) : WHITE_A(42));
      text_draw(D.chips[i].label, cx + cw * 0.5f, cy + ch * 0.5f - text_line_height(19) * 0.5f, 19,
                foc || active ? 700 : 500, foc ? RGB(14, 14, 20) : WHITE_A(active ? 250 : 205), 0, cw - 16.0f,
                ALIGN_CENTER);
      hit_add(cx, cy, cw, ch, h_chip_foc, h_chip_act, i, 0);
      cx += cw + 12.0f;
    }
    gridTop = 248.0f;
  }

  /* Poster grid (clipped cleanly below chips so scrolling never overlaps controls) */
  float gx0 = 92.0f, gy0 = gridTop + 14.0f;
  float cw = 266.0f, ch = 376.0f, cgap = 28.0f, rgap = 36.0f;
  if (D.loading && D.items.n == 0) {
    text_draw(T("Loading\xe2\x80\xa6"), SB_W * 0.5f, SB_H * 0.55f, 30, 500, WHITE_A(170), 0, 0, ALIGN_CENTER);
  } else if (D.empty) {
    text_draw(T("No titles found for this filter"), SB_W * 0.5f, SB_H * 0.55f, 30, 500, WHITE_A(170), 0, 0, ALIGN_CENTER);
  } else {
    gfx_clip_push(0, gridTop, SB_W, SB_H - gridTop);
    float scroll = D.gridY.v;
    int firstRow = (int)(scroll / (ch + rgap)) - 1;
    if (firstRow < 0)
      firstRow = 0;
    int lastRow = firstRow + 4;
    /* CUSTOM_FORK: 2-pass draw so focused zoomed card & breathable white focus ring render cleanly above neighbors */
    for (int pass = 0; pass < 2; pass++) {
      for (int i = firstRow * D_COLS; i < D.items.n && i < (lastRow + 1) * D_COLS; i++) {
        int foc = !topNav.active && !D.pickerOpen && D.focusZone == 2 && D.idx == i;
        if ((pass == 0 && foc) || (pass == 1 && !foc))
          continue;
        int r = i / D_COLS, c = i % D_COLS;
        float cx = gx0 + c * (cw + cgap);
        float cy = gy0 + r * (ch + rgap) - scroll;
        if (cy + ch < gridTop - 10.0f || cy > SB_H + 40.0f)
          continue;
        const Item *it = &D.items.items[i];
        float sc = foc ? 1.06f : 1.0f;
        gfx_scale_push(sc, sc, cx + cw * 0.5f, cy + ch * 0.5f);
        if (foc)
          gfx_shadow(cx, cy + 12.0f, cw, ch, 16.0f, 34.0f, BLACK_A(165));
        gfx_rrect(cx, cy, cw, ch, 16.0f, RGBA(22, 24, 34, 240));
        char pbuf[512];
        const char *purl = sb_poster_of(it, pbuf, sizeof pbuf);
        GLuint tex = purl && *purl ? img_get_shaped(purl, (int)cw, (int)ch, 16.0f, 1) : 0;
        if (tex)
          gfx_image(tex, cx, cy, cw, ch, 0, WHITE_A(255), 0, 0, 1, 1);
        else
          text_draw_wrapped(it->name, cx + cw * 0.5f, cy + ch * 0.38f, cw - 32.0f, 4, 22, 600, WHITE_A(195), 0,
                            ALIGN_CENTER, 28.0f);
        if (traktrows_effective_item_watched(it, lib_is_marked_watched(it))) {
          gfx_rrect(cx + cw - 42.0f, cy + 10.0f, 32.0f, 32.0f, 16.0f, RGBA(16, 185, 129, 238));
          icon_draw("check", cx + cw - 35.0f, cy + 17.0f, 18.0f, WHITE_A(255));
        }
        if (traktrows_available()) {
          int tkRt = traktrows_effective_rating(it->id, !strcmp(it->type, "series"), NULL);
          if (tkRt > 0)
            card_trakt_star_badge(cx, cy, cw, tkRt, 0);
        }
        if (foc) {
          if (!app_motion_reduced())
            gfx_glare(cx, cy, cw, ch, 16.0f, 0.30f + 0.14f * sinf((float)app_now() * 1.1f), WHITE_A(24));
          gfx_ring(cx - 5.0f, cy - 5.0f, cw + 10.0f, ch + 10.0f, 20.0f, 3.6f, WHITE_A(250));
          float hp = app_hold_progress();
          if (hp > 0.0f)
            hold_trace_draw(cx, cy, cw, ch, 16.0f, ease_apply(EASE_IN_OUT, hp));
        } else {
          gfx_ring(cx, cy, cw, ch, 16.0f, 1.0f, WHITE_A(24));
        }
        gfx_scale_pop();
        hit_add(cx, cy, cw, ch, h_card_foc, h_card_act, i, 0);
      }
    }
    gfx_clip_pop();
  }

  /* Filter dropdown overlay */
  if (D.pickerOpen) {
    hit_shield(0, 0, SB_W, SB_H);
    gfx_rect(0, 0, SB_W, SB_H, RGBA(0, 0, 0, 160));
    int n = picker_count();
    float dw = 720.0f, rowH = 60.0f, maxVis = 10;
    int vis = n < maxVis ? n : (int)maxVis;
    float dh = 96.0f + vis * rowH + 24.0f;
    float dx = SB_W * 0.5f - dw * 0.5f, dy = SB_H * 0.5f - dh * 0.5f;
    gfx_rrect(dx, dy, dw, dh, 24.0f, RGBA(18, 20, 28, 250));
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
      char lb[180];
      picker_label(idx, lb, sizeof lb);
      text_draw(lb, dx + 44.0f, ry + (rowH - 6.0f) * 0.5f - text_line_height(23) * 0.5f, 23, foc ? 700 : 500,
                foc ? RGB(14, 14, 20) : WHITE_A(230), 0, dw - 88.0f, ALIGN_LEFT);
      hit_add(dx + 22.0f, ry, dw - 44.0f, rowH - 6.0f, h_pick_foc, h_pick_act, idx, 0);
    }
  }
}

static const Item *focused(void) {
  if (D.focusZone == 2 && !D.pickerOpen && D.idx >= 0 && D.idx < D.items.n)
    return &D.items.items[D.idx];
  return NULL;
}

Screen discoverScreen = { enter, leave, key, tick, draw, focused, NULL, NULL, NULL, NULL, NULL, NULL };
