/* The title page: cover art, logo, meta, the facts, the synopsis and the faces, the buttons, seasons and episodes.
   Buttons + seasons + episodes are one block that slides up over the synopsis as you go down. */
#ifndef SB_WINDOWED
#define SB_WINDOWED 0 /* target.h: 1 on a desktop window */
#endif
#define HOLD_STREAMS (SB_WINDOWED ? "Right-click for streams" : "Hold for streams")
#include "screens/detail.h"
#include "screens/cwmenu.h"
#include "screens/streams.h"
#include "screens/sheet.h"
#include "screens/faces.h"
#include "screens/player.h"
#include "screens/board.h"
#include "screens/lib.h" /* CUSTOM_FORK: lib_trakt_dirty */
#include "screens/livelist.h"
#include "screens/livepage.h"
#include "core/a11y.h"
#include "core/keys.h"
#include "core/i18n.h"
#include "core/json.h"
#include "core/audiolang.h"
#include "core/best.h"
#include "core/iptv.h"
#include "core/tmdb.h"
#include "core/traktrows.h" /* CUSTOM_FORK: Trakt Watchlist, 5-star ratings & personal lists directly from Details */
#include "core/cloudsync.h"
#include "screens/party_ui.h" /* CUSTOM_FORK: Recommend to family profiles overlay */
#include "core/trailer.h"
#include "platform/plat.h" /* CUSTOM_FORK: KB_NAME / plat_text_input */
#include "ui/osk.h" /* CUSTOM_FORK: New Trakt list keyboard */
#include "ui/shared.h"
#include "ui/gfx.h"
#include "ui/text.h"
#include "ui/img.h"
#include "ui/icon.h"
#include "ui/widgets.h"
#include "ui/sound.h"
#include "core/store.h"
#include "screens/revpanel.h"
#include "screens/confirmcard.h"
#include "core/parental.h"
#include "core/rating.h"
#include <SDL2/SDL.h> /* CUSTOM_FORK: SDL_IsTextInputActive */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <time.h>
#include "core/epid.h"
#include "core/hit.h"
#include "core/reltime.h"

#define EP_W 617.0f /* episode card 589 + gap */
#define MAXBTN 16 /* CUSTOM_FORK: raised from 9 to hold NB_KIND (11) safely including Restart+Shuffle+Sources+Trakt */
#define MAXSEASON 64
#define MAXPPL 9
#define PP_STEP 154.0f /* a face's column 140 + 14 */
#define BD 76.0f /* a round button */
#define BG 16.0f /* between them */
#define DESC_LH 42.0f /* the synopsis: 28px at 1.5, at most 122px */
typedef struct {
  int n;
  const cJSON **eps;
  int neps;
} Season;
typedef struct {
  char name[128], id[16], img[600];
  int settled;
  Tween a, f;
} Person; /* f: how focused (the face grows a little with the ring on it) */
typedef struct {
  int kind;
  QT x;
  Tween la, fb;
  double fAt;
  int f;
} Btn;
static struct {
  DetailParams p;
  cJSON *meta, *pend;
  int zone; /* 0 btns, 1 seasons, 2 eps, 3 the people, Z_LIVE a channel's guide and the others of its category */
  Person ppl[MAXPPL];
  int nppl, pIdx;
  Timer1 pRingPop;
  Tween pRingA, pRingX;
  int pRingOn, pRingEnter; /* enter: the ring's pop as the row takes the focus (it fades up); a move only scales */
  float pplY, btnsY0;
  char facts[2][160];
  int nfacts;
  Btn btn[MAXBTN];
  int btnIdx, nbtn;
  FPill pill;
  Nudge nudge;
  Season seasons[MAXSEASON];
  int nseasons, seasonIdx, epIdx;
  const cJSON **eps;
  int neps;
  int *watched;
  char resVid[80];
  float resPct;
  double sT;
  int sPending;
  QT seasonsX;
  FPill sPill;
  int sPillOn; /* the season highlight glides between the pills, as the sheets' does */
  Tween epsX;
  Timer1 epsIn;
  int epsStale;
  Tween epRingX, epRingA;
  Timer1 epRingPop;
  int epRingOn;
  int col;
  Tween lowerY;
  Tween moreA, moreY, btnsA, btnsY;
  Tween posterA, posterX, posterS;
  char logoUrl[512], bgKeep[512];
  double openAt, bgT;
  int bgPending;
  int playHold, holdSwell;
  double playHoldAt;
  Tween hk, hintA, lblA, pgDim, revHintA;
  int pageZone, wasPage; /* the reviews risen: the zone they were entered from, back to it as they let down */
  double zone0At;
  int zoneWas;
  int epHold, epSwell;
  double epHoldAt;
  float epK;
  int seaHold, seaSwell; /* CUSTOM_FORK: Hold OK on a season pill to rate that season on Trakt */
  double seaHoldAt;
  float seaK;
  char epVid[80]; /* Play held (best stream on): its pill fills and grows into Hold for streams (lblA: the words,
                     quickly); an episode held: its streams; the film page's Reviews hint */
  Item focusedEp;
  unsigned gen;
  unsigned seenTraktVer; /* CUSTOM_FORK: auto-refresh watched/next episode when Trakt progress arrives */
  int traktAutoJumped;
  TmdbWait tw;
  int locDone;
  unsigned tgen;
  int moreWait;
  double moreUntil;
  Timer1 moreIn, pplIn, faceIn;
  int hadPpl, facesShown;
  /* faceIn: the faces come in from the side, one after another */ /* the synopsis and the faces come in together */
  int posterLate, logoLate, posterPh;
  Timer1 posterIn, logoIn;
  int posterSeen, logoSeen;
  const cJSON *src;
  double epRestAt;
  int epRestKey; /* the episode the focus rests on, since when (the "all streams" hint after 3 s) */
  int hide; /* the sections Settings > Appearance > Title page shows leaves out (H_*) */
  unsigned ver; /* bumps whenever what the page shows changes (details, translation, watched marks, the season): DC
                   follows it */
} D;
enum { Z_LIVE = 4 };
enum { H_FACTS = 1, H_SYNOPSIS = 2, H_PEOPLE = 4, H_POSTER = 8 };
static int hide_now(void) {
  const char *l = store_get("titleHide", "");
  return (strstr(l, "facts") ? H_FACTS : 0) | (strstr(l, "synopsis") ? H_SYNOPSIS : 0) |
         (strstr(l, "people") ? H_PEOPLE : 0) | (strstr(l, "poster") ? H_POSTER : 0);
}
static const char *ID(void) {
  return D.p.it.id;
}
const char *detail_id(void) {
  return ID();
}
/* episodic: a series, or a title of another kind whose details list videos of their own (an addon's anime, a channel);
   a title whose details name a default video plays that one, as a film */
static int is_series(void) {
  if (!strcmp(D.p.it.type, "tv"))
    return 0;
  if (!strcmp(D.p.it.type, "series"))
    return 1;
  if (!D.meta || !strcmp(D.p.it.type, "movie") || js_str(js_obj(D.meta, "behaviorHints"), "defaultVideoId", NULL))
    return 0;
  const cJSON *v;
  cJSON_ArrayForEach(v, js_arr(D.meta, "videos")) {
    const char *id = js_str(v, "id", "");
    if (*id && strcmp(id, D.p.it.id))
      return 1;
  }
  return 0;
}
static const char *film_vid(void) {
  if (!strcmp(D.p.it.type, "tv"))
    return D.p.it.id;
  const char *dv = js_str(js_obj(D.meta, "behaviorHints"), "defaultVideoId", NULL);
  return dv && *dv ? dv : D.p.it.id;
}
/* a channel that plays itself (sb_live_play): its sources to choose from, what is on now; a "channel" with videos of
   its own is episodic */
static int is_live(void) {
  return sb_live_play(D.p.it.type, D.p.it.id, film_vid()) && !is_series();
}
/* a channel's page has a layout of its own (screens/livepage.c), once it is known to be one */
static int live_page(void) {
  return is_live() && (D.meta || !strcmp(D.p.it.type, "tv"));
}
int detail_is_channel(void) {
  return live_page();
}
/* what its addon says of it (a playlist's details have the guide there) */
static const char *live_desc(void) {
  return iptv_is_id(ID()) || (D.hide & H_SYNOPSIS) ? "" : js_str(D.meta, "description", D.p.it.description);
}
void detail_below(void) {
  D.zone = Z_LIVE;
}
static const char *mname(void) {
  const char *n = js_str(D.meta, "locName", NULL);
  if (!n || !*n)
    n = js_str(D.meta, "name", NULL);
  return n ? n : D.p.it.name;
}

/* ---- watched ---- */
static const char *imdb_of(char *buf, size_t cap);
static void load_watched(void) {
  D.ver++;
  free(D.watched);
  D.watched = NULL;
  D.resVid[0] = 0;
  D.resPct = 0;
  if (!is_series())
    return;
  cJSON *lib = lib_get(ID());
  const cJSON *st = js_obj(lib, "state");
  const cJSON *videos = js_arr(D.meta, "videos");
  int n = videos ? cJSON_GetArraySize(videos) : 0;
  if (n > 0) {
    D.watched = calloc((size_t)n, sizeof(int));
    if (D.watched) {
      if (lib)
        lib_ep_watched_map(lib, videos, D.watched);
      /* CUSTOM_FORK: Trakt-as-Master episode watched state (when Trakt shows cache is ready, Trakt is authoritative) */
      char im[32];
      if (traktrows_available() && imdb_of(im, sizeof im)[0]) {
        int traktMaster = traktrows_shows_ready();
        int i = 0;
        const cJSON *v;
        cJSON_ArrayForEach(v, videos) {
          int se = (int)js_num(v, "season", 0);
          int ep = (int)js_num(v, "episode", js_num(v, "number", 0));
          if (se <= 0 || ep <= 0) {
            const char *vid = js_str(v, "id", "");
            const char *c1 = strchr(vid, ':');
            if (c1)
              sscanf(c1 + 1, "%d:%d", &se, &ep);
          }
          if (se > 0 && ep > 0) {
            if (traktMaster)
              D.watched[i] = traktrows_ep_watched(im, se, ep) ? 1 : 0;
            else if (traktrows_ep_watched(im, se, ep))
              D.watched[i] = 1;
          }
          i++;
        }
      }
    }
  }
  if (st) {
    const char *v = js_str(st, "video_id", "");
    double d = js_num(st, "duration", 0);
    if (*v && d > 0) {
      snprintf(D.resVid, sizeof D.resVid, "%s", v);
      D.resPct = (float)(js_num(st, "timeOffset", 0) / d);
    }
  }
  /* CUSTOM_FORK: if Trakt has a paused episode for this show, show its resume badge too */
  {
    char im[32], tkVid[64];
    float tkPct = 0;
    if (traktrows_available() && imdb_of(im, sizeof im)[0] &&
        traktrows_show_paused_video(im, tkVid, sizeof tkVid, &tkPct) && tkPct > 0.01f) {
      snprintf(D.resVid, sizeof D.resVid, "%s", tkVid);
      D.resPct = tkPct;
    }
  }
}
static int ep_watched(const cJSON *v) {
  if (!D.watched)
    return 0;
  const cJSON *videos = js_arr(D.meta, "videos");
  int i = 0;
  const cJSON *x;
  cJSON_ArrayForEach(x, videos) {
    if (x == v)
      return D.watched[i];
    i++;
  }
  return 0;
}
static int unreleased(const cJSON *v);
static int watched_now(void) {
  cJSON *it = lib_get(ID());
  char im[32];
  int hasIm = imdb_of(im, sizeof im)[0] != 0;
  if (is_series()) {
    int traktMaster = hasIm && traktrows_shows_ready();
    if (!traktMaster && it && lib_series_watched(it, js_arr(D.meta, "videos")))
      return 1;
    /* CUSTOM_FORK: D.watched is Trakt-authoritative when traktMaster is 1 */
    if (D.watched && D.nseasons > 0) {
      int aired = 0, w = 0;
      for (int s = 0; s < D.nseasons; s++) {
        if (D.seasons[s].n <= 0)
          continue;
        for (int e = 0; e < D.seasons[s].neps; e++) {
          if (unreleased(D.seasons[s].eps[e]))
            continue;
          aired++;
          if (ep_watched(D.seasons[s].eps[e]))
            w++;
        }
      }
      if (aired > 0 && w >= aired)
        return 1;
    }
    return 0;
  }
  if (hasIm && traktrows_movies_ready())
    return traktrows_movie_watched(im);
  if (it && lib_movie_watched(it))
    return 1;
  return traktrows_available() && hasIm && traktrows_movie_watched(im);
}
static const char *first_unwatched(void) {
  for (int s = 0; s < D.nseasons; s++) {
    if (D.seasons[s].n == 0)
      continue;
    for (int e = 0; e < D.seasons[s].neps; e++)
      if (!ep_watched(D.seasons[s].eps[e]))
        return js_str(D.seasons[s].eps[e], "id", NULL);
  }
  return D.nseasons && D.seasons[0].neps ? js_str(D.seasons[0].eps[0], "id", NULL) : NULL;
}

/* ---- seasons / episodes ---- */
static int cmp_ep(const void *a, const void *b) {
  const cJSON *x = *(const cJSON **)a, *y = *(const cJSON **)b;
  double ex = js_num(x, "episode", js_num(x, "number", 0)), ey = js_num(y, "episode", js_num(y, "number", 0));
  return ex < ey ? -1 : ex > ey;
}
static void build_eps(void) {
  D.ver++;
  Season *se = D.seasonIdx < D.nseasons ? &D.seasons[D.seasonIdx] : NULL;
  D.eps = se ? se->eps : NULL;
  D.neps = se ? se->neps : 0;
  D.epIdx = 0;
  timer_start(&D.epsIn, 0.34f);
  D.epsStale = 0;
  tween_set(&D.epsX, 0);
  tween_set(&D.epRingX, 0);
}
static void build_seasons(void) {
  D.ver++;
  for (int i = 0; i < D.nseasons; i++)
    free(D.seasons[i].eps);
  D.nseasons = 0;
  const cJSON *videos = js_arr(D.meta, "videos");
  const cJSON *v;
  cJSON_ArrayForEach(v, videos) {
    int sn = (int)js_num(v, "season", 0);
    int k = -1;
    for (int i = 0; i < D.nseasons; i++)
      if (D.seasons[i].n == sn) {
        k = i;
        break;
      }
    if (k < 0) {
      if (D.nseasons >= MAXSEASON)
        continue;
      k = D.nseasons++;
      D.seasons[k].n = sn;
      D.seasons[k].eps = NULL;
      D.seasons[k].neps = 0;
    }
    Season *s = &D.seasons[k];
    s->eps = realloc(s->eps, (s->neps + 1) * sizeof *s->eps);
    s->eps[s->neps++] = v;
  }
  /* seasons in order, specials (0) last */
  for (int i = 1; i < D.nseasons; i++)
    for (int j = i; j > 0; j--) {
      int a = D.seasons[j - 1].n, b = D.seasons[j].n;
      if ((a == 0 && b != 0) || (a != 0 && b != 0 && a > b)) {
        Season t = D.seasons[j];
        D.seasons[j] = D.seasons[j - 1];
        D.seasons[j - 1] = t;
      } else
        break;
    }
  for (int i = 0; i < D.nseasons; i++)
    qsort(D.seasons[i].eps, D.seasons[i].neps, sizeof *D.seasons[i].eps, cmp_ep);
  D.seasonIdx = 0;
  D.epIdx = 0;
  build_eps();
}
static int select_episode(const char *vid, int focus) {
  for (int s = 0; s < D.nseasons; s++)
    for (int e = 0; e < D.seasons[s].neps; e++)
      if (!strcmp(js_str(D.seasons[s].eps[e], "id", ""), vid)) {
        if (s != D.seasonIdx || D.eps != D.seasons[s].eps) {
          D.seasonIdx = s;
          build_eps();
        }
        D.epIdx = e;
        if (focus)
          D.zone = 2;
        return 1;
      }
  /* CUSTOM_FORK: fallback match by season:episode so Trakt's "tt...:S:E" matches TMDB/Kitsu/other addon episode IDs */
  int wantSe = 0, wantEp = 0;
  const char *c1 = vid ? strchr(vid, ':') : NULL;
  if (c1 && sscanf(c1 + 1, "%d:%d", &wantSe, &wantEp) == 2 && wantSe > 0 && wantEp > 0) {
    for (int s = 0; s < D.nseasons; s++) {
      if (D.seasons[s].n != wantSe)
        continue;
      for (int e = 0; e < D.seasons[s].neps; e++) {
        int en = (int)js_num(D.seasons[s].eps[e], "episode", js_num(D.seasons[s].eps[e], "number", 0));
        if (en == wantEp) {
          if (s != D.seasonIdx || D.eps != D.seasons[s].eps) {
            D.seasonIdx = s;
            build_eps();
          }
          D.epIdx = e;
          if (focus)
            D.zone = 2;
          return 1;
        }
      }
    }
  }
  return 0;
}
static int unreleased(const cJSON *v) {
  return sb_video_unreleased(v);
}
/* CUSTOM_FORK: Detect unreleased movie/series so Details shows a clean "Coming soon" badge */
static int title_is_unreleased(void) {
  if (D.meta && sb_video_unreleased(D.meta))
    return 1;
  if (is_series() && D.nseasons > 0) {
    int tot = 0, aired = 0;
    for (int s = 0; s < D.nseasons; s++) {
      if (D.seasons[s].n <= 0)
        continue;
      for (int e = 0; e < D.seasons[s].neps; e++) {
        tot++;
        if (!unreleased(D.seasons[s].eps[e]))
          aired++;
      }
    }
    if (tot > 0 && aired == 0)
      return 1;
  }
  const char *rel = D.meta ? js_str(D.meta, "releaseInfo", js_str(D.meta, "year", "")) : D.p.it.metaLine;
  if (rel && rel[0] >= '1' && rel[0] <= '2' && rel[1] >= '0' && rel[1] <= '9' && rel[2] >= '0' && rel[2] <= '9' &&
      rel[3] >= '0' && rel[3] <= '9') {
    int yr = atoi(rel);
    time_t now = time(NULL);
    struct tm tmNow;
    gmtime_r(&now, &tmNow);
    if (yr > tmNow.tm_year + 1900)
      return 1;
  }
  return 0;
}
static void rel_date(const cJSON *v, char *out, size_t cap) {
  out[0] = 0;
  const char *r = js_str(v, "released", NULL);
  if (!r)
    r = js_str(v, "firstAired", NULL);
  if (!r || strlen(r) < 10)
    return;
  int y, m, d;
  if (sscanf(r, "%d-%d-%d", &y, &m, &d) != 3 || m < 1 || m > 12)
    return;
  static const char *M[] = { "Jan", "Feb", "Mar", "Apr", "May", "Jun", "Jul", "Aug", "Sep", "Oct", "Nov", "Dec" };
  char ds[8], ys[8];
  snprintf(ds, sizeof ds, "%d", d);
  snprintf(ys, sizeof ys, "%d", y);
  char mon[32];
  snprintf(mon, sizeof mon, "%s", T(M[m - 1]));
  const char *t = T2("{mon} {d}, {y}", "mon", mon, "d", ds);
  char tmp[64];
  snprintf(tmp, sizeof tmp, "%s", t);
  /* T2 fills two: the year by hand */
  char *yp = strstr(tmp, "{y}");
  if (yp) {
    *yp = 0;
    snprintf(out, cap, "%s%s%s", tmp, ys, yp + 3);
  } else
    snprintf(out, cap, "%s", tmp);
}
static void queue_season(void) {
  D.epsStale = 1;
  D.sPending = 1;
  D.sT = app_now() + 0.22;
}
static void flush_season(void) {
  if (D.sPending) {
    D.sPending = 0;
    build_eps();
  }
}

/* ---- trailers: resolved first, then the player in trailer mode ---- */
static struct {
  unsigned tok, gen; /* gen: the trailer asked for last; an older one's metadata, answering late, is dropped */
  char type[16], id[64];
  int busy;
} TR;
static void on_trailer(const Trailer *t, const char *err, void *ud) {
  (void)err;
  (void)ud;
  TR.busy = 0;
  TR.tok = 0;
  if (!player_waiting())
    return; /* Back while it was being found */
  if (!t) {
    player_close();
    toast(T("No trailer available"), 2600, NULL);
    return;
  }
  Stream s;
  memset(&s, 0, sizeof s);
  snprintf(s.url, sizeof s.url, "%s", t->url);
  snprintf(s.name, sizeof s.name, "%s", T(t->name[0] ? t->name : "Trailer"));
  if (t->alt[0])
    player_fallback(t->alt); /* HLS first (IMDb's MP4s mark too few keyframes to seek), the MP4 when it fails */
  player_trailer_subs(t->subs, t->nsubs);
  app_play(&s, "other", TR.id, TR.id, 0);
}
static void trailer_go(const cJSON *m) {
  TR.tok = trailer_find_meta(m, TR.id, 0, on_trailer, NULL);
}
static void on_trailer_meta(cJSON *m, void *ud) {
  if ((unsigned)(uintptr_t)ud != TR.gen || !TR.busy || TR.tok)
    return;
  trailer_go(m);
}
void detail_trailer(const char *type, const char *id, const char *name) {
  (void)name;
  if (TR.busy && TR.tok)
    trailer_cancel(TR.tok);
  snprintf(TR.type, sizeof TR.type, "%s", type);
  snprintf(TR.id, sizeof TR.id, "%s", id);
  TR.busy = 1;
  TR.tok = 0;
  TR.gen++;
  player_prepare("other", id, id, T("Trailer")); /* the title's art at once, the trailer found behind it */
  cJSON *m = sb_meta_cached(type, id);
  if (m)
    trailer_go(m);
  else
    sb_meta(type, id, on_trailer_meta, (void *)(uintptr_t)TR.gen);
}

/* ---- the best stream for this TV (Play, and OK on an episode when the setting is on): chosen behind the player's art
 * ---- */
static void play_best_vid(const char *vid) {
  player_choose_best(D.p.it.type, ID(), vid);
}
/* Play: a film, or the episode in view (else where you left off / the first unwatched); a title being resumed keeps
   the exact stream it was playing */
/* what Play plays: the film, or the episode in view, the one being watched, the first not yet seen; 0 none */
static int play_target(char *vid, size_t cap) {
  snprintf(vid, cap, "%s", film_vid());
  if (!is_series())
    return 1;
  const cJSON *st = js_obj(lib_get(ID()), "state");
  const char *v = D.eps && D.epIdx < D.neps ? js_str(D.eps[D.epIdx], "id", NULL) : NULL;
  if (!v || !*v)
    v = js_str(st, "video_id", NULL);
  if (!v || !*v)
    v = first_unwatched();
  if (!v)
    return 0;
  snprintf(vid, cap, "%s", v);
  return 1;
}
static float hold_w(void) {
  static float w;
  static unsigned lg;
  if (!w || lg != i18n_gen()) {
    lg = i18n_gen();
    w = text_width(T(HOLD_STREAMS), 26, 600, 0);
  }
  return w;
}
static void play_best(void) {
  char vid[80];
  if (is_live()) {
    play_best_vid(film_vid());
    return;
  }
  cJSON *lb = lib_get(ID());
  const cJSON *st = js_obj(lb, "state");
  if (!play_target(vid, sizeof vid))
    return;
  Stream r;
  if (st && js_num(st, "timeOffset", 0) > 60000 && (!is_series() || !strcmp(js_str(st, "video_id", ""), vid)) &&
      sb_resume_stream(ID(), vid, &r)) {
    app_play_auto(&r, D.p.it.type, ID(), vid, 0);
    return;
  }
  play_best_vid(vid);
}

/* ---- buttons: Play (best stream on), Trailer, Similar, Library, Sources, Trakt, Reviews, the watched eye ---- */
enum { B_PLAY, B_TRAILER, B_SIMILAR, B_LIB, B_EYE, B_REVIEWS, B_RESTART, B_SYNOPSIS, B_SHUFFLE, B_SOURCES, B_TRAKT, B_RECOMMEND, NB_KIND };
static const char *desc_text(void);
static int desc_cut(void);
static void btn_label_now(int kind, char *out, size_t cap, const char **icon) {
  switch (kind) {
  case B_PLAY: {
    if (live_page()) {
      *icon = "play";
      snprintf(out, cap, "%s", T("Watch live"));
      break;
    }
    cJSON *lb = lib_get(ID());
    int rs = js_num(js_obj(lb, "state"), "timeOffset", 0) > 60000;
    if (!rs && traktrows_available()) { /* CUSTOM_FORK: show Resume when Trakt has paused playback */
      char im[32], vid[80];
      if (imdb_of(im, sizeof im)[0]) {
        if (is_series()) {
          if (play_target(vid, sizeof vid) && traktrows_playback_progress(im, vid, NULL) > 0.01f)
            rs = 1;
        } else if (traktrows_playback_progress(im, im, NULL) > 0.01f) {
          rs = 1;
        }
      }
    }
    *icon = "play";
    snprintf(out, cap, "%s", T(rs ? "Resume" : "Play"));
    break;
  }
  case B_SOURCES:
    *icon = "p_src";
    snprintf(out, cap, "%s", T("Sources"));
    break;
  case B_TRAKT:
    *icon = "g_star";
    snprintf(out, cap, "%s", T("Trakt"));
    break;
  case B_RECOMMEND:
    *icon = "g_heart";
    snprintf(out, cap, "%s", T("Recommend"));
    break;
  case B_SHUFFLE:
    *icon = "shuffle";
    snprintf(out, cap, "%s", T("Shuffle episodes"));
    break;
  case B_TRAILER:
    *icon = "trailer";
    snprintf(out, cap, "%s", T("Trailer"));
    break;
  case B_SIMILAR:
    *icon = "similar";
    snprintf(out, cap, "%s", T("Similar"));
    break;
  case B_REVIEWS:
    *icon = "reviews";
    snprintf(out, cap, "%s", T("Reviews"));
    break;
  case B_RESTART:
    *icon = "restart";
    snprintf(out, cap, "%s", T("Watch from the beginning"));
    break;
  case B_SYNOPSIS:
    *icon = "info";
    snprintf(out, cap, "%s", T("Synopsis"));
    break;
  case B_LIB: {
    if (live_page()) {
      int fav = live_favourite(ID());
      *icon = fav ? "lt_star" : "g_star";
      snprintf(out, cap, "%s", T(fav ? "In favorites" : "Add to favorites"));
      break;
    }
    char im[32];
    int on = lib_has(ID()) || (traktrows_available() && imdb_of(im, sizeof im)[0] && traktrows_in_any_list(im));
    *icon = on ? "check" : "plus";
    snprintf(out, cap, "%s", T(on ? "In Library" : "Library"));
    break;
  }
  default: {
    int w = watched_now();
    *icon = w ? "eyeOff" : "eye";
    snprintf(out, cap, "%s", is_series() ? T("Watched") : T(w ? "Mark as unwatched" : "Mark as watched"));
  }
  }
}
/* the title's IMDb id (an episode id or another addon's id has none) */
static const char *imdb_of(char *buf, size_t cap) {
  const char *x = js_str(D.meta, "imdb_id", NULL);
  if (!x || !*x)
    x = ID();
  snprintf(buf, cap, "%s", x);
  char *c = strchr(buf, ':');
  if (c)
    *c = 0;
  if (strncmp(buf, "tt", 2) || !buf[2]) {
    buf[0] = 0;
    return buf;
  }
  for (const char *q = buf + 2; *q; q++)
    if (*q < '0' || *q > '9') {
      buf[0] = 0;
      break;
    }
  return buf;
}
/* "Watch from the beginning" (#28): what Play would resume, when there is a place to resume from and the stream it was
   playing is remembered (it plays that one from 0; without it the choice of stream would resume again) */
static int restart_target(char *vid, size_t cap, Stream *st) {
  const cJSON *ls = js_obj(lib_get(ID()), "state");
  if (!ls || js_num(ls, "timeOffset", 0) <= 60000 || !play_target(vid, cap))
    return 0;
  if (is_series() && strcmp(js_str(ls, "video_id", ""), vid))
    return 0;
  return sb_resume_stream(ID(), vid, st);
}
static unsigned rsLib = ~0u;
static int rsEp = -1;
static float rsW;
static unsigned rsGen = ~0u; /* what the buttons were last worked out for: library, episode, width, language */
static void make_btns(void) {
  char im[32], rv[80];
  int kinds[MAXBTN], n = 0;
  Stream rst;
  rsLib = lib_version();
  rsEp = D.epIdx;
  rsW = SB_W;
  rsGen = i18n_gen();
#define ADD_BTN(k) \
  do { \
    if (n < MAXBTN) \
      kinds[n++] = (k); \
  } while (0)
  if (live_page()) { /* a channel: watched, or not; similar titles and reviews are not for it */
    ADD_BTN(B_PLAY);
    ADD_BTN(B_LIB);
    if (!iptv_is_id(ID()))
      ADD_BTN(B_SOURCES); /* (a playlist's channel has the one) */
    if (trailer_available(D.meta, ID()))
      ADD_BTN(B_TRAILER);
    if (livepage_desc_cut(live_desc()) || ((D.hide & H_SYNOPSIS) && !iptv_is_id(ID()) && *desc_text()))
      ADD_BTN(B_SYNOPSIS);
    goto made;
  }
  ADD_BTN(B_PLAY); /* always: the best stream on, it plays it (held: all of them); off, it opens the list */
  if (restart_target(rv, sizeof rv, &rst))
    ADD_BTN(B_RESTART);
  if (is_series() && cJSON_GetArraySize(js_arr(D.meta, "videos")) > 1)
    ADD_BTN(B_SHUFFLE);
  if (trailer_available(D.meta, ID()))
    ADD_BTN(B_TRAILER);
  if (desc_cut())
    ADD_BTN(B_SYNOPSIS); /* the page shows 3 lines of it: this one reads all of it (#31), or a hidden one */
  ADD_BTN(B_SIMILAR);
  ADD_BTN(B_LIB);
  ADD_BTN(B_SOURCES); /* CUSTOM_FORK: always show Sources button beside Library & Similar */
  if (traktrows_available() && imdb_of(im, sizeof im)[0])
    ADD_BTN(B_TRAKT); /* CUSTOM_FORK: direct Trakt 5-Star Rating */
  if (cloudsync_connected() && imdb_of(im, sizeof im)[0])
    ADD_BTN(B_RECOMMEND); /* CUSTOM_FORK: recommend title to family profiles */
  if (imdb_of(im, sizeof im)[0])
    ADD_BTN(B_REVIEWS);
  ADD_BTN(B_EYE);
#undef ADD_BTN
made:;
  int same = n == D.nbtn;
  for (int i = 0; same && i < n; i++)
    same = D.btn[i].kind == kinds[i];
  if (!same) { /* the buttons change (a trailer or the reviews became known): laid out again in place */
    int fk = D.btnIdx < D.nbtn ? D.btn[D.btnIdx].kind : -1, fi = -1;
    for (int i = 0; i < n; i++) {
      Btn *b = &D.btn[i];
      int keep = i < D.nbtn ? 1 : 0;
      float x = keep ? b->x.v : (i ? D.btn[i - 1].x.v + BD + BG : 0);
      memset(b, 0, sizeof *b);
      b->kind = kinds[i];
      qt_set(&b->x, x);
      if (kinds[i] == fk)
        fi = i;
    }
    D.nbtn = n;
    if (fi >= 0)
      D.btnIdx = fi; /* the focus stays on the same button when one comes or goes before it */
  }
  if (D.btnIdx >= D.nbtn)
    D.btnIdx = D.nbtn - 1;
}
static Item meta_item(void) {
  Item it;
  memset(&it, 0, sizeof it);
  if (D.meta)
    sb_fill_item(&it, D.meta, D.p.it.type);
  else
    it = D.p.it;
  snprintf(it.id, sizeof it.id, "%s", ID());
  snprintf(it.type, sizeof it.type, "%s", D.p.it.type);
  if (!it.name[0])
    snprintf(it.name, sizeof it.name, "%s", D.p.it.name);
  return it;
}
static void set_single_ep_watched(const cJSON *v, int on) {
  if (!D.meta || !v)
    return;
  const char *vid = js_str(v, "id", "");
  if (!*vid)
    return;
  int se = (int)js_num(v, "season", 0);
  int ep = (int)js_num(v, "episode", js_num(v, "number", 0));
  if (se <= 0 || ep <= 0) {
    const char *c1 = strchr(vid, ':');
    if (c1)
      sscanf(c1 + 1, "%d:%d", &se, &ep);
  }
  Item it = meta_item();
  cJSON *l = lib_get(ID());
  if (!l)
    l = lib_new_item(&it);
  const char *ids[1] = { vid };
  if (l)
    lib_set_eps_watched(l, js_arr(D.meta, "videos"), ids, 1, on);
  char im[32];
  if (traktrows_available() && imdb_of(im, sizeof im)[0] && se > 0 && ep > 0)
    traktrows_set_ep_watched(im, se, ep, on);
  app_refresh_boards();
  detail_refresh_watched();
}

static void set_season_watched(int sIdx, int on) {
  if (!D.meta || sIdx < 0 || sIdx >= D.nseasons)
    return;
  Season *se = &D.seasons[sIdx];
  if (se->neps <= 0)
    return;
  const char **ids = malloc((size_t)se->neps * sizeof *ids);
  int *epNums = malloc((size_t)se->neps * sizeof *epNums);
  if (!ids || !epNums) {
    free(ids);
    free(epNums);
    return;
  }
  int cnt = 0;
  for (int i = 0; i < se->neps; i++) {
    const cJSON *ev = se->eps[i];
    if (on && unreleased(ev))
      continue;
    const char *vid = js_str(ev, "id", "");
    if (!*vid)
      continue;
    ids[cnt] = vid;
    int en = (int)js_num(ev, "episode", js_num(ev, "number", 0));
    if (en <= 0) {
      int ts = 0;
      const char *c1 = strchr(vid, ':');
      if (c1)
        sscanf(c1 + 1, "%d:%d", &ts, &en);
    }
    epNums[cnt] = en;
    cnt++;
  }
  Item it = meta_item();
  cJSON *l = lib_get(ID());
  if (!l)
    l = lib_new_item(&it);
  if (l && cnt > 0)
    lib_set_eps_watched(l, js_arr(D.meta, "videos"), ids, cnt, on);
  char im[32];
  if (traktrows_available() && imdb_of(im, sizeof im)[0] && se->n > 0)
    traktrows_set_season_watched(im, se->n, epNums, cnt, on);
  free(ids);
  free(epNums);
  app_refresh_boards();
  detail_refresh_watched();
}

static void set_series_watched_all(int on) {
  if (!D.meta)
    return;
  Item it = meta_item();
  cJSON *l = lib_get(ID());
  if (!l)
    l = lib_new_item(&it);
  if (l)
    lib_set_series_aired(l, js_arr(D.meta, "videos"), on);
  char im[32];
  if (traktrows_available() && imdb_of(im, sizeof im)[0]) {
    traktrows_set_watched("series", im, NULL, on);
    for (int s = 0; s < D.nseasons; s++) {
      if (D.seasons[s].n <= 0)
        continue;
      for (int e = 0; e < D.seasons[s].neps; e++) {
        const cJSON *ev = D.seasons[s].eps[e];
        if (on && unreleased(ev))
          continue;
        int en = (int)js_num(ev, "episode", js_num(ev, "number", 0));
        if (en > 0)
          traktrows_mark_ep_watched_local(im, D.seasons[s].n, en, on);
      }
    }
  }
  app_refresh_boards();
  detail_refresh_watched();
}

static void trakt_date_open(int target); /* forward decl for Trakt watched_at Calendar popup */
static void apply_watched_with_date(int target, const char *watchedAt);

static void toggle_watched_all(void) {
  if (!D.meta) {
    toast(T("Could not load title"), 2000, NULL);
    return;
  }
  int on = !watched_now();
  if (is_series()) {
    set_series_watched_all(on);
    return;
  }
  char im[32];
  if (on && traktrows_available() && imdb_of(im, sizeof im)[0]) {
    trakt_date_open(0);
    return;
  }
  Item it = meta_item();
  cJSON *l = lib_get(ID());
  if (!l)
    l = lib_new_item(&it);
  if (l)
    lib_set_movie_watched(l, on);
  if (traktrows_available() && imdb_of(im, sizeof im)[0])
    traktrows_set_watched("movie", im, NULL, on);
  app_refresh_boards();
  detail_refresh_watched();
}
/* reviews: the panel, grown out of the button (for a series, with a switch between the show and the season in view) */
static void show_reviews(void) {
  if (revpanel_page_k() > 0) {
    revpanel_page_close();
    return;
  } /* (in them already: Reviews again scrolls back up) */
  char im[32];
  if (!imdb_of(im, sizeof im)[0]) {
    toast(T("No reviews for this title"), 2600, NULL);
    return;
  }
  Item it = meta_item();
  int sl[40], n = 0;
  for (int i = 0; i < D.nseasons && n < 40; i++)
    if (D.seasons[i].n > 0)
      sl[n++] = D.seasons[i].n;
  revpanel_seasons(sl, n); /* the whole series first, then each season */
  D.pageZone = 0;
  revpanel_show_page(&it);
} /* (it slides the page down into them, as Down does) */
/* in an episode's reviews the Watched button is that episode's: its words, icon and width */
static int eye_ep(const char **lbl, const char **icon, float *w) {
  Item ep;
  if (!revpanel_page_episode(&ep))
    return 0;
  int on = traktrows_effective_ep_watched(&ep, lib_is_marked_watched(&ep));
  *lbl = T(on ? "Mark episode as unwatched" : "Mark episode as watched");
  *icon = on ? "eyeOff" : "eye";
  *w = text_width(*lbl, 26, 600, 0);
  return 1;
}
/* CUSTOM_FORK: Native glass Trakt & Watched modals:
   - Mode 0 (B_TRAKT): Disney-fluid pure-white Half-Star Rating (0.5..5.0 = Trakt 1..10, spring physics + starlight glints)
   - Mode 1 (B_LIB):   Trakt Watchlist & Personal Lists + "+ New Trakt list" (creates & adds immediately)
   - Mode 2 (B_EYE):   Series Watched Manager (Episode / Season / Whole Series + direct bridge to Rate on Trakt) */
enum { TK_MODE_RATE = 0, TK_MODE_LISTS = 1, TK_MODE_WATCHED = 2, TK_MODE_DATE = 3 };
typedef struct {
  float v, vel, to;
} TKSpring;
typedef struct {
  float x, y, vx, vy, life, maxLife, sz;
} TKSpark;
#define TK_MAX_SPARKS 28
static struct {
  int open, mode, idx, rating, busy, listRemove; /* rating: 0..10 (half-star steps: 1=0.5 .. 10=5.0) */
  int rateScope, rateSe, rateEp; /* CUSTOM_FORK: TRAKT_SCOPE_MOVIE..TRAKT_SCOPE_EPISODE */
  int rateZone, rateSeIdx, rateEpIdx, savedRating; /* CUSTOM_FORK: Smart 3-zone rating modal + inline season/ep picker */
  int availSe, availEp; /* current season & episode available to switch between in modal */
  int wSeIdx, wEpIdx; /* selected season/episode indices inside TK_MODE_WATCHED */
  int dTarget, dCalOpen, dCalZone, dYear, dMonth, dDay; /* CUSTOM_FORK: Trakt watched_at Calendar modal */
  char epTitle[96];
  int creating;
  char newName[64];
  Osk osk;
  char imdb[32];
  char type[16];
  TKSpring openSp, ratingSp;
  TKSpring starSc[5], starY[5];
  Tween verdictA;
  TKSpark sparks[TK_MAX_SPARKS];
} TK;

static void apply_watched_with_date(int target, const char *watchedAt) {
  if (!D.meta)
    return;
  char im[32];
  int hasTrakt = traktrows_available() && imdb_of(im, sizeof im)[0];
  if (target == 0) {
    /* Movie */
    Item it = meta_item();
    cJSON *l = lib_get(ID());
    if (!l)
      l = lib_new_item(&it);
    if (l)
      lib_set_movie_watched(l, 1);
    if (hasTrakt)
      traktrows_set_watched_at("movie", im, NULL, watchedAt);
    app_refresh_boards();
    detail_refresh_watched();
    toast(T("Marked as watched"), 2000, NULL);
  } else if (target == 1 && D.nseasons > 0) {
    /* Single episode */
    Season *se = &D.seasons[TK.wSeIdx >= 0 && TK.wSeIdx < D.nseasons ? TK.wSeIdx : 0];
    if (se->neps <= 0)
      return;
    const cJSON *ev = se->eps[TK.wEpIdx >= 0 && TK.wEpIdx < se->neps ? TK.wEpIdx : 0];
    const char *vid = js_str(ev, "id", "");
    int sn = (int)js_num(ev, "season", se->n);
    int en = (int)js_num(ev, "episode", js_num(ev, "number", 0));
    Item it = meta_item();
    cJSON *l = lib_get(ID());
    if (!l)
      l = lib_new_item(&it);
    const char *ids[1] = { vid };
    if (l && *vid)
      lib_set_eps_watched(l, js_arr(D.meta, "videos"), ids, 1, 1);
    if (hasTrakt && sn > 0 && en > 0) {
      char tv[64];
      snprintf(tv, sizeof tv, "%s:%d:%d", im, sn, en);
      traktrows_set_watched_at("series", im, tv, watchedAt);
    }
    app_refresh_boards();
    detail_refresh_watched();
    toast(T("Marked as watched"), 2000, NULL);
  } else if (target == 2 && D.nseasons > 0) {
    /* Season */
    int sIdx = TK.wSeIdx >= 0 && TK.wSeIdx < D.nseasons ? TK.wSeIdx : 0;
    Season *se = &D.seasons[sIdx];
    const char **ids = se->neps > 0 ? malloc((size_t)se->neps * sizeof *ids) : NULL;
    int *epNums = se->neps > 0 ? malloc((size_t)se->neps * sizeof *epNums) : NULL;
    int cnt = 0;
    if (ids && epNums) {
      for (int i = 0; i < se->neps; i++) {
        const cJSON *ev = se->eps[i];
        if (unreleased(ev))
          continue;
        const char *vid = js_str(ev, "id", "");
        if (!*vid)
          continue;
        ids[cnt] = vid;
        epNums[cnt] = (int)js_num(ev, "episode", js_num(ev, "number", 0));
        cnt++;
      }
      Item it = meta_item();
      cJSON *l = lib_get(ID());
      if (!l)
        l = lib_new_item(&it);
      if (l && cnt > 0)
        lib_set_eps_watched(l, js_arr(D.meta, "videos"), ids, cnt, 1);
      if (hasTrakt && se->n > 0)
        traktrows_set_season_watched_at(im, se->n, epNums, cnt, watchedAt);
    }
    free(ids);
    free(epNums);
    app_refresh_boards();
    detail_refresh_watched();
    toast(T("Season marked as watched"), 2000, NULL);
  } else if (target == 3) {
    /* Whole series */
    Item it = meta_item();
    cJSON *l = lib_get(ID());
    if (!l)
      l = lib_new_item(&it);
    if (l)
      lib_set_series_aired(l, js_arr(D.meta, "videos"), 1);
    if (hasTrakt) {
      traktrows_set_watched_at("series", im, NULL, watchedAt);
      for (int s = 0; s < D.nseasons; s++) {
        if (D.seasons[s].n <= 0)
          continue;
        for (int e = 0; e < D.seasons[s].neps; e++) {
          const cJSON *ev = D.seasons[s].eps[e];
          if (unreleased(ev))
            continue;
          int en = (int)js_num(ev, "episode", js_num(ev, "number", 0));
          if (en > 0)
            traktrows_mark_ep_watched_local(im, D.seasons[s].n, en, 1);
        }
      }
    }
    app_refresh_boards();
    detail_refresh_watched();
    toast(T("Series marked as watched"), 2000, NULL);
  }
}

int detail_trakt_modal_open(void) {
  return TK.open;
}

static void tk_spring_set(TKSpring *s, float val) {
  s->v = s->to = val;
  s->vel = 0;
}
static void tk_spring_step(TKSpring *s, float dt, float k, float c) {
  if (dt > 0.033f)
    dt = 0.033f;
  float h = dt * 0.5f;
  for (int sub = 0; sub < 2; sub++) {
    float a = k * (s->to - s->v) - c * s->vel;
    s->vel += a * h;
    s->v += s->vel * h;
  }
}
static void tk_spawn_sparks(int starIdx, int count) {
  if (starIdx < 0 || starIdx >= 5)
    return;
  static unsigned seed = 1337;
  for (int k = 0; k < count; k++) {
    int slot = -1;
    for (int j = 0; j < TK_MAX_SPARKS; j++)
      if (TK.sparks[j].life <= 0) {
        slot = j;
        break;
      }
    if (slot < 0)
      break;
    seed = seed * 1664525u + 1013904223u;
    float ang = ((float)(seed & 0xffff) / 65535.0f) * 6.2831853f;
    seed = seed * 1664525u + 1013904223u;
    float spd = 55.0f + ((float)(seed & 0xffff) / 65535.0f) * 85.0f;
    seed = seed * 1664525u + 1013904223u;
    float sz = 4.0f + ((float)(seed & 0xffff) / 65535.0f) * 5.0f;
    TK.sparks[slot].x = (float)starIdx; /* store star index in x, offset in screen draw */
    TK.sparks[slot].y = 0;
    TK.sparks[slot].vx = cosf(ang) * spd;
    TK.sparks[slot].vy = sinf(ang) * spd - 22.0f;
    TK.sparks[slot].maxLife = 0.42f + (k % 3) * 0.08f;
    TK.sparks[slot].life = TK.sparks[slot].maxLife;
    TK.sparks[slot].sz = sz;
  }
}
static void tk_sync_star_tweens(int snap) {
  TK.ratingSp.to = (float)TK.rating;
  for (int i = 0; i < 5; i++) {
    TK.starSc[i].to = 1.0f;
    TK.starY[i].to = 0.0f;
  }
  if (snap) {
    tk_spring_set(&TK.ratingSp, (float)TK.rating);
    for (int i = 0; i < 5; i++) {
      tk_spring_set(&TK.starSc[i], 1.0f);
      tk_spring_set(&TK.starY[i], 0.0f);
    }
    memset(TK.sparks, 0, sizeof TK.sparks);
    tween_set(&TK.verdictA, 1.0f);
  }
}
static void tk_set_rating(int nextRt) {
  int prevRt = TK.rating;
  if (nextRt == prevRt)
    return;
  TK.rating = nextRt;
  TK.ratingSp.to = (float)nextRt;
  tween_set(&TK.verdictA, 0.25f);
  tween_to(&TK.verdictA, 1.0f, 0.20f, EASE_OUT);
  if (nextRt > prevRt) {
    int idx = (nextRt - 1) / 2;
    if (idx >= 0 && idx < 5) {
      int full = (nextRt % 2) == 0;
      /* Disney squash-and-stretch scale pop + buoyant vertical hop */
      TK.starSc[idx].vel += full ? 4.4f : 3.2f;
      TK.starY[idx].vel -= full ? 165.0f : 115.0f;
      /* Overlapping action: sympathetic micro-ripple on adjacent stars */
      if (idx > 0) {
        TK.starSc[idx - 1].vel += 1.15f;
        TK.starY[idx - 1].vel -= 42.0f;
      }
      if (idx < 4) {
        TK.starSc[idx + 1].vel += 0.95f;
        TK.starY[idx + 1].vel -= 34.0f;
      }
      tk_spawn_sparks(idx, full ? 5 : 3);
    }
    /* Joyous 5-star cascade wave across all 5 stars! */
    if (nextRt == 10) {
      for (int i = 0; i < 5; i++) {
        TK.starSc[i].vel += 1.6f + i * 0.45f;
        TK.starY[i].vel -= 75.0f + i * 22.0f;
        tk_spawn_sparks(i, 2);
      }
    }
  } else if (nextRt > 0) {
    int idx = (prevRt - 1) / 2;
    if (idx >= 0 && idx < 5) {
      TK.starSc[idx].vel -= 1.6f;
      TK.starY[idx].vel += 48.0f;
    }
  } else {
    for (int i = 0; i < 5; i++) {
      TK.starSc[i].vel -= 1.2f;
      TK.starY[i].vel += 36.0f;
    }
  }
}

static void tk_text(const char *utf8) {
  if (!TK.open || !TK.creating || TK.busy || !utf8 || !*utf8)
    return;
  size_t len = strlen(TK.newName);
  if (!strcmp(utf8, "\b")) {
    if (len) {
      do {
        len--;
      } while (len && ((unsigned char)TK.newName[len] & 0xc0) == 0x80);
      TK.newName[len] = 0;
    }
    return;
  }
  size_t add = strlen(utf8);
  if (len + add < sizeof TK.newName - 1) {
    memcpy(TK.newName + len, utf8, add);
    TK.newName[len + add] = 0;
  }
}

static void trakt_create_close(void) {
  if (osk_system())
    nkb_close();
  osk_close(&TK.osk);
  TK.creating = 0;
  detailScreen.text = NULL;
}

static void trakt_menu_close(void) {
  if (TK.creating)
    trakt_create_close();
  TK.open = 0;
  TK.busy = 0;
}

static void on_tk_done(int ok, void *ud) {
  int kind = (int)(intptr_t)ud;
  TK.busy = 0;
  if (!ok) {
    toast(T("Trakt request failed"), 3000, NULL);
    return;
  }
  lib_trakt_dirty();
  board_trakt_stale();
  if (kind == 1)
    toast(T("Saved to Trakt Watchlist!"), 2600, NULL);
  else if (kind == 2)
    toast(T("Removed from Trakt Watchlist"), 2600, NULL);
  else if (kind == 3)
    toast(T("Rated & marked as watched on Trakt!"), 2800, NULL);
  else if (kind == 4)
    toast(T("Trakt rating removed"), 2600, NULL);
  else if (kind == 6)
    toast(T("Removed from Trakt list"), 2600, NULL);
  else if (kind == 7)
    toast(T("Trakt list created & title added!"), 2800, NULL);
  else if (kind == 8)
    toast(T("Trakt rating saved!"), 2600, NULL);
  else
    toast(T("Added to Trakt list!"), 2600, NULL);
}

static void on_tk_list_created(int ok, const char *slug, void *ud) {
  (void)ud;
  trakt_create_close();
  if (!ok || !slug || !*slug) {
    TK.busy = 0;
    toast(T("Could not create Trakt list"), 2800, NULL);
    return;
  }
  TK.open = 0;
  lib_trakt_dirty();
  traktrows_list_add(slug, TK.type, TK.imdb, on_tk_done, (void *)(intptr_t)7);
}

static void trakt_create_open(void) {
  TK.creating = 1;
  TK.busy = 0;
  TK.newName[0] = 0;
  detailScreen.text = tk_text;
  if (osk_system()) {
    osk_system_open(TK.newName, KB_NAME);
  } else {
    osk_open(&TK.osk);
    TK.osk.shift = 1;
  }
}

static void trakt_create_submit(void) {
  size_t n = strlen(TK.newName);
  while (n && TK.newName[n - 1] == ' ')
    TK.newName[--n] = 0;
  const char *p = TK.newName;
  while (*p == ' ')
    p++;
  if (!*p) {
    toast(T("Enter a list name"), 2200, NULL);
    return;
  }
  TK.busy = 1;
  if (osk_system())
    nkb_close();
  traktrows_list_create(p, "private", on_tk_list_created, NULL);
}

static void tk_find_ep_title(int se, int ep, char *out, size_t cap) {
  out[0] = 0;
  if (!D.meta || se <= 0 || ep <= 0)
    return;
  const cJSON *v;
  cJSON_ArrayForEach(v, js_arr(D.meta, "videos")) {
    int vs = (int)js_num(v, "season", 0);
    int ve = (int)js_num(v, "episode", js_num(v, "number", 0));
    if (vs == se && ve == ep) {
      const char *nm = js_str(v, "name", js_str(v, "title", ""));
      if (*nm)
        snprintf(out, cap, "%s", nm);
      return;
    }
  }
}

static void tk_sync_rate_indices(void) {
  if (!is_series() || D.nseasons <= 0) {
    TK.rateSeIdx = TK.rateEpIdx = 0;
    return;
  }
  if (TK.rateSeIdx < 0 || TK.rateSeIdx >= D.nseasons) {
    TK.rateSeIdx = 0;
    for (int i = 0; i < D.nseasons; i++)
      if (D.seasons[i].n > 0) {
        TK.rateSeIdx = i;
        break;
      }
  }
  Season *se = &D.seasons[TK.rateSeIdx];
  if (TK.rateEpIdx < 0 || TK.rateEpIdx >= se->neps)
    TK.rateEpIdx = 0;
  TK.availSe = se->n > 0 ? se->n : 1;
  TK.availEp = (se->neps > 0) ? (int)js_num(se->eps[TK.rateEpIdx], "episode", js_num(se->eps[TK.rateEpIdx], "number", 1)) : 1;
  if (TK.rateScope == TRAKT_SCOPE_SEASON || TK.rateScope == TRAKT_SCOPE_EPISODE)
    TK.rateSe = TK.availSe;
  else
    TK.rateSe = 0;
  if (TK.rateScope == TRAKT_SCOPE_EPISODE) {
    TK.rateEp = TK.availEp;
    tk_find_ep_title(TK.rateSe, TK.rateEp, TK.epTitle, sizeof TK.epTitle);
  } else {
    TK.rateEp = 0;
    TK.epTitle[0] = 0;
  }
}

static void tk_load_scope_rating(int snap) {
  int cur = traktrows_rating_of(TK.imdb, TK.rateScope, TK.rateSe, TK.rateEp);
  TK.savedRating = (cur >= 1 && cur <= 10) ? cur : 0;
  int nextRt = TK.savedRating > 0 ? TK.savedRating : 8; /* prefill existing Trakt rating, else 4.0/5 suggestion */
  if (snap) {
    TK.rating = nextRt;
    tk_sync_star_tweens(1);
  } else {
    TK.rating = nextRt;
    TK.ratingSp.to = (float)nextRt;
    tween_set(&TK.verdictA, 0.25f);
    tween_to(&TK.verdictA, 1.0f, 0.22f, EASE_OUT);
    for (int i = 0; i < 5; i++) {
      TK.starSc[i].vel += 1.25f;
      TK.starY[i].vel -= 42.0f + i * 8.0f;
    }
  }
}

static void tk_select_scope(int newScope, int snap) {
  if (!is_series())
    newScope = TRAKT_SCOPE_MOVIE;
  if (newScope == TRAKT_SCOPE_SEASON && D.nseasons <= 0 && TK.availSe <= 0)
    newScope = TRAKT_SCOPE_SHOW;
  if (newScope == TRAKT_SCOPE_EPISODE && D.nseasons <= 0 && (TK.availSe <= 0 || TK.availEp <= 0))
    newScope = TK.availSe > 0 ? TRAKT_SCOPE_SEASON : TRAKT_SCOPE_SHOW;
  TK.rateScope = newScope;
  if (D.nseasons > 0) {
    tk_sync_rate_indices();
  } else {
    TK.rateSe = (newScope == TRAKT_SCOPE_SEASON || newScope == TRAKT_SCOPE_EPISODE) ? TK.availSe : 0;
    TK.rateEp = (newScope == TRAKT_SCOPE_EPISODE) ? TK.availEp : 0;
    if (TK.rateScope == TRAKT_SCOPE_EPISODE)
      tk_find_ep_title(TK.rateSe, TK.rateEp, TK.epTitle, sizeof TK.epTitle);
    else
      TK.epTitle[0] = 0;
  }
  tk_load_scope_rating(snap);
}

static void trakt_menu_open_mode(int mode) {
  char im[32];
  if (!traktrows_available() || !imdb_of(im, sizeof im)[0])
    return;
  /* CUSTOM_FORK: dismiss revpanel immediately so Reviews overlay can NEVER draw on top of Trakt modals */
  revpanel_dismiss_now();
  if (TK.creating)
    trakt_create_close();
  TK.open = 1;
  TK.mode = mode;
  TK.idx = 0;
  TK.busy = 0;
  TK.listRemove = 0;
  tk_spring_set(&TK.openSp, 0.0f);
  TK.openSp.to = 1.0f;
  snprintf(TK.imdb, sizeof TK.imdb, "%s", im);
  snprintf(TK.type, sizeof TK.type, "%s", is_series() ? "series" : "movie");
  if (mode == TK_MODE_LISTS) {
    tk_sync_star_tweens(1);
    traktrows_refresh_lists(NULL);
    traktrows_warm_list_membership();
  }
}

static int days_in_month(int y, int m) {
  static const int DM[12] = { 31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31 };
  if (m < 1 || m > 12)
    return 30;
  int d = DM[m - 1];
  if (m == 2 && ((y % 4 == 0 && y % 100 != 0) || (y % 400 == 0)))
    d = 29;
  return d;
}

static int weekday_of(int y, int m, int d) {
  /* Sakamoto's algorithm: 0=Sun..6=Sat */
  static const int T[] = { 0, 3, 2, 5, 0, 3, 5, 1, 4, 6, 2, 4 };
  if (m < 3)
    y -= 1;
  return (y + y / 4 - y / 100 + y / 400 + T[m - 1] + d) % 7;
}

static void trakt_date_open(int target) {
  revpanel_dismiss_now();
  if (TK.creating)
    trakt_create_close();
  TK.open = 1;
  TK.mode = TK_MODE_DATE;
  TK.dTarget = target;
  TK.dCalOpen = 0;
  TK.dCalZone = 0; /* 0=Month/Year bar, 1=Day grid */
  TK.idx = 0;
  TK.busy = 0;
  time_t tn = time(NULL);
  struct tm lt;
  localtime_r(&tn, &lt);
  TK.dYear = lt.tm_year + 1900;
  TK.dMonth = lt.tm_mon + 1;
  TK.dDay = lt.tm_mday;
  tk_spring_set(&TK.openSp, 0.0f);
  TK.openSp.to = 1.0f;
}

static void trakt_date_confirm(int choice) {
  char iso[48] = "now";
  if (choice == 1) {
    snprintf(iso, sizeof iso, "released");
  } else if (choice == 2) {
    snprintf(iso, sizeof iso, "%04d-%02d-%02dT20:00:00.000Z", TK.dYear, TK.dMonth, TK.dDay);
  }
  int tgt = TK.dTarget;
  TK.open = 0;
  sound_play(SND_TOGGLE);
  apply_watched_with_date(tgt, iso);
}

void detail_open_rate(int scope, int season, int episode) {
  char im[32];
  if (!traktrows_available() || !imdb_of(im, sizeof im)[0])
    return;
  trakt_menu_open_mode(TK_MODE_RATE);
  if (!TK.open)
    return;
  /* Resolve available season & episode for quick scope switching in the modal */
  int aSe = season > 0 ? season : 0;
  int aEp = episode > 0 ? episode : 0;
  if (is_series()) {
    if (aSe <= 0 && D.nseasons > 0 && D.seasonIdx < D.nseasons && D.seasons[D.seasonIdx].n > 0)
      aSe = D.seasons[D.seasonIdx].n;
    if (aSe <= 0) {
      for (int i = 0; i < D.nseasons; i++)
        if (D.seasons[i].n > 0) {
          aSe = D.seasons[i].n;
          break;
        }
    }
    if (aEp <= 0 && D.neps > 0 && D.epIdx < D.neps && D.eps[D.epIdx]) {
      int es = (int)js_num(D.eps[D.epIdx], "season", 0);
      int en = (int)js_num(D.eps[D.epIdx], "episode", js_num(D.eps[D.epIdx], "number", 0));
      if (es > 0 && en > 0 && (season <= 0 || es == aSe)) {
        aSe = es;
        aEp = en;
      }
    }
    if (aEp <= 0 && aSe > 0) {
      for (int i = 0; i < D.nseasons; i++)
        if (D.seasons[i].n == aSe && D.seasons[i].neps > 0) {
          aEp = (int)js_num(D.seasons[i].eps[0], "episode", js_num(D.seasons[i].eps[0], "number", 1));
          break;
        }
    }
  }
  TK.availSe = aSe;
  TK.availEp = aEp;
  TK.rateSeIdx = 0;
  TK.rateEpIdx = 0;
  if (is_series() && D.nseasons > 0) {
    for (int i = 0; i < D.nseasons; i++) {
      if (D.seasons[i].n == aSe) {
        TK.rateSeIdx = i;
        for (int e = 0; e < D.seasons[i].neps; e++) {
          int en = (int)js_num(D.seasons[i].eps[e], "episode", js_num(D.seasons[i].eps[e], "number", 0));
          if (en == aEp) {
            TK.rateEpIdx = e;
            break;
          }
        }
        break;
      }
    }
  }
  TK.rateZone = 3; /* start focused directly on the Disney fluid Stars stage; Up adjusts Episode/Season/Scope */
  tk_select_scope(scope, 1);
  /* Subtle Disney welcome wave as the stars appear */
  for (int i = 0; i < 5; i++) {
    TK.starY[i].v = 10.0f + i * 3.0f;
    TK.starSc[i].v = 0.88f;
  }
}

static void trakt_watched_open(void) {
  if (!is_series() || D.nseasons <= 0) {
    toggle_watched_all();
    return;
  }
  revpanel_dismiss_now();
  if (TK.creating)
    trakt_create_close();
  TK.open = 1;
  TK.mode = TK_MODE_WATCHED;
  TK.idx = 0;
  TK.busy = 0;
  TK.wSeIdx = (D.seasonIdx >= 0 && D.seasonIdx < D.nseasons) ? D.seasonIdx : 0;
  TK.wEpIdx = (D.epIdx >= 0 && D.epIdx < D.seasons[TK.wSeIdx].neps) ? D.epIdx : 0;
  tk_spring_set(&TK.openSp, 0.0f);
  TK.openSp.to = 1.0f;
  char im[32];
  imdb_of(im, sizeof im);
  snprintf(TK.imdb, sizeof TK.imdb, "%s", im);
  snprintf(TK.type, sizeof TK.type, "series");
}

static int tk_watched_rows(void) {
  char im[32];
  return (traktrows_available() && imdb_of(im, sizeof im)[0]) ? 4 : 3;
}

static void tk_season_counts(int sIdx, int *outW, int *outA) {
  int w = 0, a = 0;
  if (sIdx >= 0 && sIdx < D.nseasons) {
    for (int e = 0; e < D.seasons[sIdx].neps; e++) {
      const cJSON *ev = D.seasons[sIdx].eps[e];
      if (unreleased(ev))
        continue;
      a++;
      if (ep_watched(ev))
        w++;
    }
  }
  if (outW)
    *outW = w;
  if (outA)
    *outA = a;
}

static void tk_series_counts(int *outW, int *outA) {
  int w = 0, a = 0;
  for (int s = 0; s < D.nseasons; s++) {
    if (D.seasons[s].n <= 0)
      continue;
    int sw = 0, sa = 0;
    tk_season_counts(s, &sw, &sa);
    w += sw;
    a += sa;
  }
  if (outW)
    *outW = w;
  if (outA)
    *outA = a;
}

static void trakt_submit_watched_row(int rowIdx) {
  if (D.nseasons <= 0)
    return;
  if (TK.wSeIdx < 0 || TK.wSeIdx >= D.nseasons)
    TK.wSeIdx = 0;
  Season *se = &D.seasons[TK.wSeIdx];
  if (TK.wEpIdx < 0 || TK.wEpIdx >= se->neps)
    TK.wEpIdx = 0;
  if (rowIdx == 0 && se->neps > 0) {
    const cJSON *ev = se->eps[TK.wEpIdx];
    int next = !ep_watched(ev);
    sound_play(SND_TOGGLE);
    char im[32];
    if (next && traktrows_available() && imdb_of(im, sizeof im)[0]) {
      trakt_date_open(1);
      return;
    }
    set_single_ep_watched(ev, next);
    toast(T(next ? "Marked as watched" : "Marked as unwatched"), 1800, NULL);
  } else if (rowIdx == 1) {
    int sw = 0, sa = 0;
    tk_season_counts(TK.wSeIdx, &sw, &sa);
    int next = !(sa > 0 && sw >= sa);
    sound_play(SND_TOGGLE);
    char im[32];
    if (next && traktrows_available() && imdb_of(im, sizeof im)[0]) {
      trakt_date_open(2);
      return;
    }
    set_season_watched(TK.wSeIdx, next);
    toast(T(next ? "Season marked as watched" : "Season marked as unwatched"), 2000, NULL);
  } else if (rowIdx == 2) {
    int tw = 0, ta = 0;
    tk_series_counts(&tw, &ta);
    int next = !(ta > 0 && tw >= ta);
    sound_play(SND_TOGGLE);
    char im[32];
    if (next && traktrows_available() && imdb_of(im, sizeof im)[0]) {
      trakt_date_open(3);
      return;
    }
    set_series_watched_all(next);
    toast(T(next ? "Series marked as watched" : "Series marked as unwatched"), 2000, NULL);
  } else if (rowIdx == 3) {
    /* Seamless bridge to Trakt Star Rating on the exact same Season & Episode! */
    int sn = se->n > 0 ? se->n : 0;
    int en = 0;
    if (se->neps > 0 && TK.wEpIdx < se->neps)
      en = (int)js_num(se->eps[TK.wEpIdx], "episode", js_num(se->eps[TK.wEpIdx], "number", 0));
    sound_play(SND_TOGGLE);
    detail_open_rate(sn > 0 && en > 0 ? TRAKT_SCOPE_EPISODE : (sn > 0 ? TRAKT_SCOPE_SEASON : TRAKT_SCOPE_SHOW), sn, en);
  }
}

static void h_tk_wrow_foc(int r, int b) {
  (void)b;
  if (TK.open && TK.mode == TK_MODE_WATCHED)
    TK.idx = r;
}
static void h_tk_wrow_act(int r, int b) {
  (void)b;
  if (TK.open && TK.mode == TK_MODE_WATCHED) {
    TK.idx = r;
    trakt_submit_watched_row(r);
  }
}

static int trakt_lists_rows(void) {
  return 3 + traktrows_user_list_count(); /* 0=Add Watchlist, 1=Remove Watchlist, 2=+New List, 3..N=User Lists */
}

static void trakt_submit_rate(void) {
  if (TK.busy)
    return;
  TK.busy = 1;
  sound_play(SND_TOGGLE);
  int rt = TK.rating;
  int sc = TK.rateScope, se = TK.rateSe, ep = TK.rateEp;
  TK.open = 0;
  if (rt >= 1 && rt <= 10) {
    if (sc == TRAKT_SCOPE_MOVIE) {
      if (!watched_now()) {
        Item it = meta_item();
        cJSON *l = lib_get(ID());
        if (!l)
          l = lib_new_item(&it);
        if (l) {
          lib_set_movie_watched(l, 1);
          app_refresh_boards();
          detail_refresh_watched();
        }
      }
      traktrows_rate_scoped(TK.imdb, TRAKT_SCOPE_MOVIE, 0, 0, rt, on_tk_done, (void *)(intptr_t)3);
    } else if (sc == TRAKT_SCOPE_EPISODE && se > 0 && ep > 0) {
      /* Auto-mark ONLY this single episode as watched locally too */
      const cJSON *v;
      cJSON_ArrayForEach(v, js_arr(D.meta, "videos")) {
        int vs = (int)js_num(v, "season", 0);
        int ve = (int)js_num(v, "episode", js_num(v, "number", 0));
        if (vs == se && ve == ep) {
          const char *vid = js_str(v, "id", "");
          if (*vid) {
            Item eit = meta_item();
            cJSON *l = lib_get(ID());
            if (!l)
              l = lib_new_item(&eit);
            const char *ids[1] = { vid };
            if (l) {
              lib_set_eps_watched(l, js_arr(D.meta, "videos"), ids, 1, 1);
              app_refresh_boards();
              detail_refresh_watched();
            }
          }
          break;
        }
      }
      traktrows_rate_scoped(TK.imdb, TRAKT_SCOPE_EPISODE, se, ep, rt, on_tk_done, (void *)(intptr_t)3);
    } else {
      /* Whole Series or Season: save rating ONLY — NEVER mark unwatched episodes/seasons as watched! */
      traktrows_rate_scoped(TK.imdb, sc, se, 0, rt, on_tk_done, (void *)(intptr_t)8);
      D.ver++;
    }
  } else {
    traktrows_rate_scoped(TK.imdb, sc, se, ep, 0, on_tk_done, (void *)(intptr_t)4);
    D.ver++;
  }
}

static void trakt_submit_list_row(int rowIdx) {
  if (TK.busy)
    return;
  if (rowIdx == 2) {
    sound_play(SND_TOGGLE);
    trakt_create_open();
    return;
  }
  TK.busy = 1;
  sound_play(SND_TOGGLE);
  if (rowIdx == 0) {
    TK.open = 0;
    traktrows_watchlist_set(TK.type, TK.imdb, 1, on_tk_done, (void *)(intptr_t)1);
  } else if (rowIdx == 1) {
    TK.open = 0;
    traktrows_watchlist_set(TK.type, TK.imdb, 0, on_tk_done, (void *)(intptr_t)2);
  } else {
    char nm[72], slug[96];
    if (traktrows_user_list_get(rowIdx - 3, nm, sizeof nm, slug, sizeof slug)) {
      TK.open = 0;
      if (TK.listRemove)
        traktrows_list_remove(slug, TK.type, TK.imdb, on_tk_done, (void *)(intptr_t)6);
      else
        traktrows_list_add(slug, TK.type, TK.imdb, on_tk_done, (void *)(intptr_t)5);
    } else
      TK.busy = 0;
  }
}

static void h_tk_star_foc(int rt, int b) {
  (void)b;
  if (TK.open && TK.mode == TK_MODE_RATE) {
    TK.rateZone = 3;
    if (TK.rating != rt)
      tk_set_rating(rt);
  }
}
static void h_tk_star_act(int rt, int b) {
  (void)b;
  if (TK.open && TK.mode == TK_MODE_RATE) {
    TK.rateZone = 3;
    tk_set_rating(rt);
    trakt_submit_rate();
  }
}
static void h_tk_scope_act(int sc, int b) {
  (void)b;
  if (TK.open && TK.mode == TK_MODE_RATE && is_series()) {
    TK.rateZone = 0;
    if (TK.rateScope != sc) {
      tk_select_scope(sc, 0);
      sound_focus();
    }
  }
}
static void tk_step_season(int dir) {
  if (!is_series() || D.nseasons <= 1)
    return;
  int next = TK.rateSeIdx;
  for (int tries = 0; tries < D.nseasons; tries++) {
    next = (next + dir + D.nseasons) % D.nseasons;
    if (D.seasons[next].n > 0)
      break;
  }
  if (next != TK.rateSeIdx) {
    TK.rateSeIdx = next;
    TK.rateEpIdx = 0;
    tk_sync_rate_indices();
    tk_load_scope_rating(0);
    sound_focus();
  }
}
static void tk_step_episode(int dir) {
  if (!is_series() || D.nseasons <= 0 || TK.rateSeIdx < 0 || TK.rateSeIdx >= D.nseasons)
    return;
  Season *se = &D.seasons[TK.rateSeIdx];
  if (se->neps <= 1)
    return;
  TK.rateEpIdx = (TK.rateEpIdx + dir + se->neps) % se->neps;
  tk_sync_rate_indices();
  tk_load_scope_rating(0);
  sound_focus();
}
static void h_tk_se_step(int dir, int b) { (void)b; TK.rateZone = 1; tk_step_season(dir); }
static void h_tk_ep_step(int dir, int b) { (void)b; TK.rateZone = 2; tk_step_episode(dir); }
static void h_tk_remove_act(int a, int b) {
  (void)a;
  (void)b;
  if (TK.open && TK.mode == TK_MODE_RATE) {
    TK.rating = 0;
    trakt_submit_rate();
  }
}
static void h_tk_row_foc(int r, int b) {
  (void)b;
  if (TK.open && TK.mode == TK_MODE_LISTS && !TK.creating) {
    if (TK.idx != r)
      TK.listRemove = 0;
    TK.idx = r;
  }
}
static void h_tk_row_act(int r, int b) {
  (void)b;
  if (TK.open && TK.mode == TK_MODE_LISTS && !TK.creating) {
    TK.idx = r;
    trakt_submit_list_row(r);
  }
}
static void h_tk_create_done(int a, int b) {
  (void)a;
  (void)b;
  if (TK.open && TK.creating && !TK.busy)
    trakt_create_submit();
}

static int trakt_menu_key(int k) {
  if (!TK.open)
    return 0;
  if (TK.creating) {
    if (TK.busy)
      return 1;
    if (k == K_BACK && (!TK.newName[0] || osk_system() || !TK.osk.open)) {
      trakt_create_close();
      return 1;
    }
    if (osk_system()) {
      if (k == K_OK && nkb_on() && !SDL_IsTextInputActive() && !TK.newName[0])
        osk_system_open(TK.newName, KB_NAME);
      else if (k == K_OK)
        trakt_create_submit();
      return 1;
    }
    if (k == K_OK && plat_text_input() && !app_ptr_pressing()) {
      trakt_create_submit();
      return 1;
    }
    if (osk_key(&TK.osk, k, TK.newName, sizeof TK.newName) == 2)
      trakt_create_submit();
    return 1;
  }
  if (k == K_BACK) {
    trakt_menu_close();
    return 1;
  }
  if (TK.mode == TK_MODE_RATE) {
    int hasScopes = is_series() && (D.nseasons > 0 || TK.availSe > 0);
    int hasSePick = hasScopes && (TK.rateScope == TRAKT_SCOPE_SEASON || TK.rateScope == TRAKT_SCOPE_EPISODE) && D.nseasons > 0;
    int hasEpPick = hasScopes && TK.rateScope == TRAKT_SCOPE_EPISODE && D.nseasons > 0 &&
                    TK.rateSeIdx >= 0 && TK.rateSeIdx < D.nseasons && D.seasons[TK.rateSeIdx].neps > 0;
    int hasRemove = TK.savedRating > 0;

    /* Build ordered list of visible zones: [0=Scope] [1=Season] [2=Episode] 3=Stars [4=Remove] */
    int zs[5], nz = 0, curZ = 0;
    if (hasScopes)
      zs[nz++] = 0;
    if (hasSePick)
      zs[nz++] = 1;
    if (hasEpPick)
      zs[nz++] = 2;
    zs[nz++] = 3;
    if (hasRemove)
      zs[nz++] = 4;
    for (int i = 0; i < nz; i++)
      if (zs[i] == TK.rateZone)
        curZ = i;
    TK.rateZone = zs[curZ];

    if (k == K_UP && curZ > 0) {
      TK.rateZone = zs[curZ - 1];
      sound_focus();
      return 1;
    }
    if (k == K_DOWN && curZ + 1 < nz) {
      TK.rateZone = zs[curZ + 1];
      sound_focus();
      return 1;
    }
    if (TK.rateZone == 0 && hasScopes) {
      int opts[3], nopt = 0, curI = 0;
      opts[nopt++] = TRAKT_SCOPE_SHOW;
      opts[nopt++] = TRAKT_SCOPE_SEASON;
      opts[nopt++] = TRAKT_SCOPE_EPISODE;
      for (int i = 0; i < nopt; i++)
        if (opts[i] == TK.rateScope)
          curI = i;
      if (k == K_LEFT && curI > 0) {
        tk_select_scope(opts[curI - 1], 0);
        sound_focus();
      } else if (k == K_RIGHT && curI + 1 < nopt) {
        tk_select_scope(opts[curI + 1], 0);
        sound_focus();
      } else if (k == K_OK) {
        TK.rateZone = 3; /* Jump straight to stars on OK */
        sound_focus();
      }
      return 1;
    }
    if (TK.rateZone == 1 && hasSePick) {
      if (k == K_LEFT)
        tk_step_season(-1);
      else if (k == K_RIGHT)
        tk_step_season(1);
      else if (k == K_OK) {
        TK.rateZone = hasEpPick ? 2 : 3;
        sound_focus();
      }
      return 1;
    }
    if (TK.rateZone == 2 && hasEpPick) {
      if (k == K_LEFT)
        tk_step_episode(-1);
      else if (k == K_RIGHT)
        tk_step_episode(1);
      else if (k == K_OK) {
        TK.rateZone = 3;
        sound_focus();
      }
      return 1;
    }
    if (TK.rateZone == 4 && hasRemove) {
      if (k == K_OK) {
        TK.rating = 0;
        trakt_submit_rate();
      }
      return 1;
    }
    /* Zone 3: Fluid Disney Stars */
    if (k == K_LEFT) {
      tk_set_rating(TK.rating > 1 ? TK.rating - 1 : 10);
      sound_focus();
    } else if (k == K_RIGHT) {
      tk_set_rating(TK.rating < 10 ? TK.rating + 1 : 1);
      sound_focus();
    } else if (k == K_OK) {
      trakt_submit_rate();
    }
    return 1;
  }
  if (TK.mode == TK_MODE_DATE) {
    if (!TK.dCalOpen) {
      if (k == K_UP && TK.idx > 0) {
        TK.idx--;
        sound_focus();
      } else if (k == K_DOWN && TK.idx < 2) {
        TK.idx++;
        sound_focus();
      } else if (k == K_OK) {
        if (TK.idx == 2) {
          TK.dCalOpen = 1;
          TK.dCalZone = 1; /* start on Day grid for fast navigation */
          sound_play(SND_TOGGLE);
        } else {
          trakt_date_confirm(TK.idx);
        }
      }
      return 1;
    }
    /* Interactive Calendar mode */
    int dim = days_in_month(TK.dYear, TK.dMonth);
    if (TK.dCalZone == 0) { /* Month / Year stepper */
      if (k == K_LEFT) {
        TK.dMonth--;
        if (TK.dMonth < 1) {
          TK.dMonth = 12;
          if (TK.dYear > 1950)
            TK.dYear--;
        }
        int nd = days_in_month(TK.dYear, TK.dMonth);
        if (TK.dDay > nd)
          TK.dDay = nd;
        sound_focus();
      } else if (k == K_RIGHT) {
        TK.dMonth++;
        if (TK.dMonth > 12) {
          TK.dMonth = 1;
          if (TK.dYear < 2035)
            TK.dYear++;
        }
        int nd = days_in_month(TK.dYear, TK.dMonth);
        if (TK.dDay > nd)
          TK.dDay = nd;
        sound_focus();
      } else if (k == K_UP && TK.dYear < 2035) {
        TK.dYear++;
        sound_focus();
      } else if (k == K_DOWN) {
        TK.dCalZone = 1;
        sound_focus();
      } else if (k == K_OK) {
        TK.dCalZone = 1;
        sound_focus();
      }
      return 1;
    }
    /* Day grid (1..dim) */
    if (k == K_LEFT) {
      if (TK.dDay > 1)
        TK.dDay--;
      else {
        TK.dMonth--;
        if (TK.dMonth < 1) {
          TK.dMonth = 12;
          if (TK.dYear > 1950)
            TK.dYear--;
        }
        TK.dDay = days_in_month(TK.dYear, TK.dMonth);
      }
      sound_focus();
    } else if (k == K_RIGHT) {
      if (TK.dDay < dim)
        TK.dDay++;
      else {
        TK.dMonth++;
        if (TK.dMonth > 12) {
          TK.dMonth = 1;
          if (TK.dYear < 2035)
            TK.dYear++;
        }
        TK.dDay = 1;
      }
      sound_focus();
    } else if (k == K_UP) {
      if (TK.dDay > 7)
        TK.dDay -= 7;
      else
        TK.dCalZone = 0;
      sound_focus();
    } else if (k == K_DOWN) {
      if (TK.dDay + 7 <= dim) {
        TK.dDay += 7;
        sound_focus();
      }
    } else if (k == K_OK) {
      trakt_date_confirm(2);
    }
    return 1;
  }

  if (TK.mode == TK_MODE_WATCHED) {
    int rows = tk_watched_rows();
    if (TK.idx >= rows)
      TK.idx = rows - 1;
    if (k == K_UP && TK.idx > 0) {
      TK.idx--;
      sound_focus();
    } else if (k == K_DOWN && TK.idx < rows - 1) {
      TK.idx++;
      sound_focus();
    } else if (k == K_LEFT || k == K_RIGHT) {
      int d = (k == K_RIGHT) ? 1 : -1;
      if (TK.idx == 0 && TK.wSeIdx >= 0 && TK.wSeIdx < D.nseasons && D.seasons[TK.wSeIdx].neps > 1) {
        int ne = D.seasons[TK.wSeIdx].neps;
        TK.wEpIdx = (TK.wEpIdx + d + ne) % ne;
        sound_focus();
      } else if (TK.idx == 1 && D.nseasons > 1) {
        TK.wSeIdx = (TK.wSeIdx + d + D.nseasons) % D.nseasons;
        TK.wEpIdx = 0;
        sound_focus();
      }
    } else if (k == K_OK) {
      trakt_submit_watched_row(TK.idx);
    }
    return 1;
  }
  /* TK_MODE_LISTS */
  int rows = trakt_lists_rows();
  if (TK.idx >= rows)
    TK.idx = rows - 1;
  if (k == K_UP && TK.idx > 0) {
    TK.idx--;
    TK.listRemove = 0;
    sound_focus();
  } else if (k == K_DOWN && TK.idx < rows - 1) {
    TK.idx++;
    TK.listRemove = 0;
    sound_focus();
  } else if (TK.idx >= 3 && (k == K_LEFT || k == K_RIGHT)) {
    TK.listRemove = !TK.listRemove;
    sound_focus();
  } else if (k == K_OK) {
    trakt_submit_list_row(TK.idx);
  }
  return 1;
}

static const char *star_verdict(int rt) {
  switch (rt) {
  case 1:
    return T("Terrible");
  case 2:
    return T("Awful");
  case 3:
    return T("Very poor");
  case 4:
    return T("Poor");
  case 5:
    return T("Average");
  case 6:
    return T("Good");
  case 7:
    return T("Very good");
  case 8:
    return T("Great");
  case 9:
    return T("Superb");
  case 10:
    return T("Masterpiece");
  default:
    return T("Remove rating");
  }
}

static void trakt_menu_draw(void) {
  if (!TK.open)
    return;
  uint32_t gold = RGB(0xf5, 0xc5, 0x18);

  if (TK.creating) {
    gfx_rect(0, 0, SB_W, SB_H, BLACK_A(195));
    hit_shield(0, 0, SB_W, SB_H);
    float mw = 900.0f;
    float oskH = osk_system() ? 92.0f : osk_height() + 24.0f;
    float mh = 216.0f + oskH;
    float mx = (SB_W - mw) * 0.5f, my = fmaxf(36.0f, (SB_H - mh) * 0.5f);
    gfx_shadow(mx, my + 20, mw, mh, 26, 60, BLACK_A(205));
    gfx_rrect(mx, my, mw, mh, 26, RGBA(14, 15, 22, 250));
    gfx_rrect_v(mx, my, mw, 110, 26, WHITE_A(12), WHITE_A(0));
    gfx_ring(mx, my, mw, mh, 26, 1.5f, WHITE_A(48));
    gfx_rrect(mx + 34, my + 28, 82, 24, 12, RGBA(237, 28, 36, 225));
    text_draw("TRAKT", mx + 75, my + 31, 13, 800, WHITE_A(255), 0.9f, 0, ALIGN_CENTER);
    text_draw(T("New Trakt list"), mx + 130, my + 24, 30, 700, WHITE_A(250), -0.3f, mw - 170, ALIGN_LEFT);
    float fx = mx + 34, fy = my + 82, fw = mw - 68, fh = 64;
    gfx_rrect(fx, fy, fw, fh, 16, WHITE_A(22));
    gfx_ring(fx, fy, fw, fh, 16, 1.5f, WHITE_A(95));
    char tkShow[112];
    if (TK.newName[0])
      snprintf(tkShow, sizeof tkShow, "%s|", TK.newName);
    else
      snprintf(tkShow, sizeof tkShow, "%s", T("Enter a list name"));
    text_draw(tkShow, fx + 22, fy + 16, 26, 600,
              TK.newName[0] ? WHITE_A(250) : WHITE_A(125), 0, fw - 44, ALIGN_LEFT);
    if (TK.busy) {
      text_draw(T("Creating list\xe2\x80\xa6"), mx + mw * 0.5f, fy + fh + 28, 22, 600, WHITE_A(205), 0, fw, ALIGN_CENTER);
    } else if (osk_system()) {
      gfx_rrect(fx, fy + fh + 20, fw, 54, 16, acc_a(0.65f));
      text_draw(T("Create & add title"), fx + fw * 0.5f, fy + fh + 33, 24, 700, WHITE_A(255), 0, fw - 24, ALIGN_CENTER);
      hit_act(fx, fy + fh + 20, fw, 54, h_tk_create_done, 0, 0);
    } else {
      osk_draw(&TK.osk, fx, fy + fh + 22, fw);
    }
    return;
  }

  /* Shared frosted-obsidian glass backdrop + spring entrance */
  float oa = clampf(TK.openSp.v, 0.01f, 1.0f);
  float msc = 0.94f + 0.06f * TK.openSp.v;

  if (TK.mode == TK_MODE_RATE) {
    /* CUSTOM_FORK: Smart Apple tvOS Liquid Glass Rating Modal
       - Instant visibility of what is rated vs. unrated (exact star values in every tab!)
       - Inline Season & Episode steppers so you can rate ANY season or episode without leaving
       - Pure-white Disney-spring half-star stage + explicit "Remove rating" button when rated */
    int hasScopes = is_series() && (D.nseasons > 0 || TK.availSe > 0);
    int hasSePick = hasScopes && (TK.rateScope == TRAKT_SCOPE_SEASON || TK.rateScope == TRAKT_SCOPE_EPISODE) && D.nseasons > 0;
    int hasEpPick = hasScopes && TK.rateScope == TRAKT_SCOPE_EPISODE && D.nseasons > 0 &&
                    TK.rateSeIdx >= 0 && TK.rateSeIdx < D.nseasons && D.seasons[TK.rateSeIdx].neps > 0;
    int hasRemove = TK.savedRating > 0;

    float mw = hasScopes ? 680.0f : 580.0f;
    float mh = 342.0f;
    if (hasScopes)
      mh += 62.0f;
    if (hasSePick)
      mh += 54.0f;
    if (hasEpPick)
      mh += 54.0f;
    if (hasRemove)
      mh += 54.0f;
    float pad = 34.0f;
    float mx = SB_W * 0.5f - mw * 0.5f, my = SB_H * 0.5f - mh * 0.5f;
    gfx_rect(0, 0, SB_W, SB_H, BLACK_A((int)(192 * oa)));
    hit_shield(0, 0, SB_W, SB_H);
    gfx_opacity_push(oa);
    gfx_scale_push(msc, msc, SB_W * 0.5f, SB_H * 0.5f);
    gfx_shadow(mx, my + 24, mw, mh, 28, 74, BLACK_A(228));
    gfx_rrect(mx, my, mw, mh, 28, RGBA(12, 13, 19, 248));
    gfx_rrect_v(mx, my, mw, 110, 28, WHITE_A(12), WHITE_A(0));
    gfx_ring(mx, my, mw, mh, 28, 1.0f, WHITE_A(30));

    float curY = my + 24.0f;
    text_draw("TRAKT", SB_W * 0.5f, curY, 12, 800, WHITE_A(115), 2.0f, 200.0f, ALIGN_CENTER);
    curY += 20.0f;
    text_draw(mname(), SB_W * 0.5f, curY, 26, 700, WHITE_A(250), -0.4f, mw - 68.0f, ALIGN_CENTER);
    curY += 42.0f;

    /* Zone 0: Segmented Scope Capsule showing exact saved Trakt rating on EACH tab! */
    if (hasScopes) {
      int scopes[3] = { TRAKT_SCOPE_SHOW, TRAKT_SCOPE_SEASON, TRAKT_SCOPE_EPISODE };
      const char *baseLbl[3] = { T("Series"), T("Season"), T("Episode") };
      char tabTxt[3][48];
      float pw[3], totW = 10.0f, pgap = 6.0f, ph = 42.0f;
      for (int i = 0; i < 3; i++) {
        int r0 = traktrows_rating_of(TK.imdb, scopes[i], scopes[i] >= TRAKT_SCOPE_SEASON ? TK.availSe : 0,
                                     scopes[i] == TRAKT_SCOPE_EPISODE ? TK.availEp : 0);
        if (r0 > 0)
          snprintf(tabTxt[i], sizeof tabTxt[0], "%s  \xe2\x98\x85 %.1f", baseLbl[i], (float)r0 * 0.5f);
        else
          snprintf(tabTxt[i], sizeof tabTxt[0], "%s  \xe2\x80\x94", baseLbl[i]);
        pw[i] = text_width(tabTxt[i], 16, 700, 0) + 34.0f;
        totW += pw[i] + (i ? pgap : 0);
      }
      float capX = SB_W * 0.5f - totW * 0.5f;
      int z0Foc = (TK.rateZone == 0);
      gfx_rrect(capX, curY, totW, ph + 8.0f, (ph + 8.0f) * 0.5f, WHITE_A(12));
      gfx_ring(capX, curY, totW, ph + 8.0f, (ph + 8.0f) * 0.5f, z0Foc ? 1.5f : 1.0f, z0Foc ? WHITE_A(120) : WHITE_A(26));
      float px = capX + 5.0f;
      for (int i = 0; i < 3; i++) {
        int active = (scopes[i] == TK.rateScope);
        uint32_t bg = active ? (z0Foc ? WHITE_A(250) : WHITE_A(38)) : WHITE_A(0);
        if (active)
          gfx_rrect(px, curY + 4.0f, pw[i], ph, ph * 0.5f, bg);
        uint32_t fg = (active && z0Foc) ? RGB(10, 11, 16) : active ? WHITE_A(250) : WHITE_A(155);
        text_draw(tabTxt[i], px + pw[i] * 0.5f, curY + 4.0f + (ph - text_line_height(16)) * 0.5f, 16,
                  active ? 700 : 500, fg, 0, pw[i] - 10.0f, ALIGN_CENTER);
        hit_add(px, curY + 4.0f, pw[i], ph, NULL, h_tk_scope_act, scopes[i], 0);
        px += pw[i] + pgap;
      }
      curY += ph + 20.0f;
    }

    /* Zone 1: Inline Season Stepper (cycle ALL seasons without leaving!) */
    if (hasSePick) {
      float sw = mw - pad * 2.0f, sh = 44.0f, sx = mx + pad;
      int foc = (TK.rateZone == 1);
      int seRt = traktrows_rating_of(TK.imdb, TRAKT_SCOPE_SEASON, TK.availSe, 0);
      gfx_rrect(sx, curY, sw, sh, 14.0f, foc ? WHITE_A(246) : WHITE_A(14));
      if (!foc)
        gfx_ring(sx, curY, sw, sh, 14.0f, 1.0f, WHITE_A(24));
      uint32_t fg = foc ? RGB(10, 11, 16) : WHITE_A(235);
      char snb[12], slbl[96], rbadge[32];
      snprintf(snb, sizeof snb, "%d", TK.availSe);
      snprintf(slbl, sizeof slbl, "%s", T1("Season {n}", "n", snb));
      if (seRt > 0)
        snprintf(rbadge, sizeof rbadge, "\xe2\x98\x85 %.1f", (float)seRt * 0.5f);
      else
        snprintf(rbadge, sizeof rbadge, "%s", T("Unrated"));
      if (D.nseasons > 1) {
        text_draw("\xe2\x80\xb9", sx + 18.0f, curY + (sh - text_line_height(24)) * 0.5f - 1.0f, 24, 700,
                  foc ? RGB(10, 11, 16) : WHITE_A(165), 0, 28.0f, ALIGN_CENTER);
        text_draw("\xe2\x80\xba", sx + sw - 18.0f, curY + (sh - text_line_height(24)) * 0.5f - 1.0f, 24, 700,
                  foc ? RGB(10, 11, 16) : WHITE_A(165), 0, 28.0f, ALIGN_CENTER);
        hit_act(sx, curY, 48.0f, sh, h_tk_se_step, -1, 0);
        hit_act(sx + sw - 48.0f, curY, 48.0f, sh, h_tk_se_step, 1, 0);
      }
      text_draw(slbl, sx + 44.0f, curY + (sh - text_line_height(18)) * 0.5f, 18, 700, fg, 0, sw - 210.0f, ALIGN_LEFT);
      text_draw(rbadge, sx + sw - 44.0f, curY + (sh - text_line_height(15)) * 0.5f, 15, 700,
                seRt > 0 ? (foc ? RGB(16, 128, 78) : RGB(88, 232, 152)) : (foc ? RGBA(10, 11, 16, 145) : WHITE_A(115)),
                0, 140.0f, ALIGN_RIGHT);
      curY += sh + 10.0f;
    }

    /* Zone 2: Inline Episode Stepper (cycle ALL episodes of selected season!) */
    if (hasEpPick) {
      float sw = mw - pad * 2.0f, sh = 44.0f, sx = mx + pad;
      int foc = (TK.rateZone == 2);
      Season *se = &D.seasons[TK.rateSeIdx];
      const cJSON *ev = se->eps[TK.rateEpIdx];
      int epW = ev ? ep_watched(ev) : 0;
      int epRt = traktrows_rating_of(TK.imdb, TRAKT_SCOPE_EPISODE, TK.availSe, TK.availEp);
      gfx_rrect(sx, curY, sw, sh, 14.0f, foc ? WHITE_A(246) : WHITE_A(14));
      if (!foc)
        gfx_ring(sx, curY, sw, sh, 14.0f, 1.0f, WHITE_A(24));
      uint32_t fg = foc ? RGB(10, 11, 16) : WHITE_A(235);
      char elbl[160], rbadge[48];
      if (TK.epTitle[0])
        snprintf(elbl, sizeof elbl, "E%02d  \xc2\xb7  %s", TK.availEp, TK.epTitle);
      else
        snprintf(elbl, sizeof elbl, "%s %d", T("Episode"), TK.availEp);
      if (epRt > 0)
        snprintf(rbadge, sizeof rbadge, "%s\xe2\x98\x85 %.1f", epW ? "\xe2\x9c\x93  " : "", (float)epRt * 0.5f);
      else
        snprintf(rbadge, sizeof rbadge, "%s%s", epW ? "\xe2\x9c\x93  " : "", T("Unrated"));
      if (se->neps > 1) {
        text_draw("\xe2\x80\xb9", sx + 18.0f, curY + (sh - text_line_height(24)) * 0.5f - 1.0f, 24, 700,
                  foc ? RGB(10, 11, 16) : WHITE_A(165), 0, 28.0f, ALIGN_CENTER);
        text_draw("\xe2\x80\xba", sx + sw - 18.0f, curY + (sh - text_line_height(24)) * 0.5f - 1.0f, 24, 700,
                  foc ? RGB(10, 11, 16) : WHITE_A(165), 0, 28.0f, ALIGN_CENTER);
        hit_act(sx, curY, 48.0f, sh, h_tk_ep_step, -1, 0);
        hit_act(sx + sw - 48.0f, curY, 48.0f, sh, h_tk_ep_step, 1, 0);
      }
      text_draw(elbl, sx + 44.0f, curY + (sh - text_line_height(17)) * 0.5f, 17, 600, fg, 0, sw - 220.0f, ALIGN_LEFT);
      text_draw(rbadge, sx + sw - 44.0f, curY + (sh - text_line_height(15)) * 0.5f, 15, 700,
                epRt > 0 ? (foc ? RGB(16, 128, 78) : RGB(88, 232, 152)) : (foc ? RGBA(10, 11, 16, 145) : WHITE_A(115)),
                0, 160.0f, ALIGN_RIGHT);
      curY += sh + 10.0f;
    }

    /* Clear saved status badge directly above stars */
    {
      char stLbl[96];
      uint32_t stBg, stFg;
      if (TK.savedRating > 0) {
        snprintf(stLbl, sizeof stLbl, "%s: \xe2\x98\x85 %.1f", T("Your saved rating"), (float)TK.savedRating * 0.5f);
        stBg = RGBA(16, 175, 112, 42);
        stFg = RGB(112, 238, 172);
      } else {
        snprintf(stLbl, sizeof stLbl, "%s", T("Not rated yet"));
        stBg = WHITE_A(14);
        stFg = WHITE_A(148);
      }
      float bw = text_width(stLbl, 14, 700, 0.2f) + 28.0f, bh = 28.0f;
      float bx = SB_W * 0.5f - bw * 0.5f;
      gfx_rrect(bx, curY + 4.0f, bw, bh, bh * 0.5f, stBg);
      text_draw(stLbl, SB_W * 0.5f, curY + 4.0f + (bh - text_line_height(14)) * 0.5f, 14, 700, stFg, 0.2f, bw - 8.0f,
                ALIGN_CENTER);
      curY += bh + 18.0f;
    }

    /* Zone 3: Floating pure-white 5-star stage (Disney spring physics + subtle focus container) */
    float sty0 = curY + 6.0f;
    float starSz = 56.0f, starGap = 24.0f;
    float starsW = 5 * starSz + 4 * starGap;
    float stx0 = SB_W * 0.5f - starsW * 0.5f;
    int z3Foc = (TK.rateZone == 3);
    if (z3Foc) {
      gfx_rrect(stx0 - 44.0f, sty0 - 14.0f, starsW + 88.0f, starSz + 28.0f, 22.0f, WHITE_A(12));
      gfx_ring(stx0 - 44.0f, sty0 - 14.0f, starsW + 88.0f, starSz + 28.0f, 22.0f, 1.25f, WHITE_A(90));
      text_draw("\xe2\x80\xb9", stx0 - 24.0f, sty0 + (starSz - text_line_height(28)) * 0.5f, 28, 700, WHITE_A(140), 0,
                28.0f, ALIGN_CENTER);
      text_draw("\xe2\x80\xba", stx0 + starsW + 24.0f, sty0 + (starSz - text_line_height(28)) * 0.5f, 28, 700,
                WHITE_A(140), 0, 28.0f, ALIGN_CENTER);
    }
    float ar = TK.ratingSp.v;

    for (int j = 0; j < TK_MAX_SPARKS; j++) {
      TKSpark *sp = &TK.sparks[j];
      if (sp->life <= 0)
        continue;
      float k = sp->life / sp->maxLife;
      float t = 1.0f - k;
      float ease = 1.0f - (1.0f - t) * (1.0f - t);
      float baseX = stx0 + sp->x * (starSz + starGap) + starSz * 0.5f;
      float baseY = sty0 + starSz * 0.5f;
      float px = baseX + sp->vx * ease * 0.42f;
      float py = baseY + sp->vy * ease * 0.42f;
      float s = sp->sz * (0.4f + 0.6f * k);
      int alpha = (int)(225.0f * k * k);
      if (alpha > 2) {
        uint32_t col = WHITE_A(alpha);
        gfx_rrect(px - s * 0.5f, py - 0.9f, s, 1.8f, 0.9f, col);
        gfx_rrect(px - 0.9f, py - s * 0.5f, 1.8f, s, 0.9f, col);
      }
    }

    for (int i = 0; i < 5; i++) {
      float cx = stx0 + i * (starSz + starGap);
      float cy = sty0 + TK.starY[i].v;
      float sc = clampf(TK.starSc[i].v, 0.72f, 1.45f);
      gfx_scale_push(sc, sc, cx + starSz * 0.5f, cy + starSz * 0.5f);
      icon_draw("g_star", cx, cy, starSz, WHITE_A(z3Foc ? 48 : 30));
      float fill = clampf((ar - (float)i * 2.0f) * 0.5f, 0.0f, 1.0f);
      if (fill >= 0.992f) {
        icon_draw("lt_star", cx, cy, starSz, WHITE_A(z3Foc ? 255 : 195));
      } else if (fill > 0.008f) {
        gfx_clip_push(cx, cy - 8.0f, starSz * fill, starSz + 16.0f);
        icon_draw("lt_star", cx, cy, starSz, WHITE_A(z3Foc ? 255 : 195));
        gfx_clip_pop();
      }
      gfx_scale_pop();
      hit_add(cx - 6.0f, sty0 - 10.0f, starSz * 0.5f + 6.0f, starSz + 20.0f, h_tk_star_foc, h_tk_star_act,
              i * 2 + 1, 0);
      hit_add(cx + starSz * 0.5f, sty0 - 10.0f, starSz * 0.5f + 6.0f, starSz + 20.0f, h_tk_star_foc, h_tk_star_act,
              i * 2 + 2, 0);
    }

    float va = clampf(TK.verdictA.v, 0.0f, 1.0f);
    gfx_opacity_push(va);
    char vline[128];
    snprintf(vline, sizeof vline, "%.1f / 5   \xc2\xb7   %s", (float)TK.rating * 0.5f, star_verdict(TK.rating));
    text_draw(vline, SB_W * 0.5f, sty0 + starSz + 24.0f, 22, 600, WHITE_A(z3Foc ? 248 : 195), 0.1f, mw - pad * 2,
              ALIGN_CENTER);
    gfx_opacity_pop();

    /* Zone 4: Explicit "Remove rating" button when already rated */
    if (hasRemove) {
      float rbw = 250.0f, rbh = 42.0f, rbx = SB_W * 0.5f - rbw * 0.5f, rby = sty0 + starSz + 64.0f;
      int rFoc = (TK.rateZone == 4);
      gfx_rrect(rbx, rby, rbw, rbh, rbh * 0.5f, rFoc ? RGB(224, 62, 74) : WHITE_A(14));
      if (!rFoc)
        gfx_ring(rbx, rby, rbw, rbh, rbh * 0.5f, 1.0f, WHITE_A(28));
      text_draw(T("Remove rating"), SB_W * 0.5f, rby + (rbh - text_line_height(16)) * 0.5f, 16, 700,
                rFoc ? WHITE_A(255) : WHITE_A(180), 0, rbw - 16.0f, ALIGN_CENTER);
      hit_act(rbx, rby, rbw, rbh, h_tk_remove_act, 0, 0);
    }

    const char *hint =
        !hasScopes ? T("Left / Right adjusts half-stars  \xc2\xb7  OK saves & marks watched")
        : (TK.rateScope == TRAKT_SCOPE_EPISODE)
            ? T("Up / Down changes section  \xc2\xb7  OK saves & marks episode watched")
            : T("Up / Down changes section  \xc2\xb7  OK saves rating only");
    text_draw(hint, SB_W * 0.5f, my + mh - 32.0f, 14, 500, WHITE_A(96), 0.1f, mw - 40.0f, ALIGN_CENTER);
    gfx_scale_pop();
    gfx_opacity_pop();
    return;
  }

  if (TK.mode == TK_MODE_DATE) {
    float mw = TK.dCalOpen ? 640.0f : 620.0f;
    float mh = TK.dCalOpen ? 560.0f : 386.0f;
    float mx = (SB_W - mw) * 0.5f, my = (SB_H - mh) * 0.5f;
    gfx_rect(0, 0, SB_W, SB_H, BLACK_A((int)(192 * oa)));
    hit_shield(0, 0, SB_W, SB_H);
    gfx_opacity_push(oa);
    gfx_scale_push(msc, msc, SB_W * 0.5f, SB_H * 0.5f);
    gfx_shadow(mx, my + 24, mw, mh, 28, 72, BLACK_A(225));
    gfx_rrect(mx, my, mw, mh, 28.0f, RGBA(15, 16, 24, 248));
    gfx_ring(mx, my, mw, mh, 28.0f, 1.5f, WHITE_A(34));

    text_draw("TRAKT  \xc2\xb7  " "WATCHED DATE", SB_W * 0.5f, my + 26.0f, 13, 700, WHITE_A(120), 1.6f, mw - 60.0f,
              ALIGN_CENTER);
    text_draw(T("When did you watch this?"), SB_W * 0.5f, my + 48.0f, 26, 700, WHITE_A(250), -0.4f, mw - 64.0f,
              ALIGN_CENTER);

    if (!TK.dCalOpen) {
      const char *lbls[3] = { T("Watched now"), T("At release date"), T("Choose date on calendar\xe2\x80\xa6") };
      const char *subs[3] = { T("Log immediately at current date & time"), T("Log on the official Trakt release date"),
                              T("Pick exact day, month & year for Trakt history") };
      const char *ics[3] = { "check", "clock", "clock" };
      float ry = my + 108.0f, rh = 72.0f;
      for (int i = 0; i < 3; i++) {
        int foc = (TK.idx == i);
        gfx_rrect(mx + 30.0f, ry, mw - 60.0f, rh, 16.0f, foc ? WHITE_A(248) : WHITE_A(16));
        if (!foc)
          gfx_ring(mx + 30.0f, ry, mw - 60.0f, rh, 16.0f, 1.0f, WHITE_A(24));
        uint32_t fg = foc ? RGB(11, 12, 17) : WHITE_A(244);
        uint32_t sfg = foc ? RGBA(11, 12, 17, 165) : WHITE_A(138);
        icon_draw(ics[i], mx + 50.0f, ry + (rh - 22.0f) * 0.5f, 22.0f, fg);
        text_draw(lbls[i], mx + 86.0f, ry + 13.0f, 21, 700, fg, 0, mw - 140.0f, ALIGN_LEFT);
        text_draw(subs[i], mx + 86.0f, ry + 41.0f, 15, 500, sfg, 0, mw - 140.0f, ALIGN_LEFT);
        ry += rh + 12.0f;
      }
    } else {
      static const char *MONTHS[12] = { "Jan", "Fev", "Mar", "Abr", "Mai", "Jun",
                                        "Jul", "Ago", "Set", "Out", "Nov", "Dez" };
      static const char *WDAYS[7] = { "D", "S", "T", "Q", "Q", "S", "S" };
      /* Month/Year header pill */
      float hdrY = my + 100.0f, hdrH = 48.0f;
      int hFoc = (TK.dCalZone == 0);
      gfx_rrect(mx + 44.0f, hdrY, mw - 88.0f, hdrH, 24.0f, hFoc ? WHITE_A(248) : WHITE_A(18));
      char myTxt[64];
      snprintf(myTxt, sizeof myTxt, "\xe2\x97\x82   %s  %04d   \xe2\x96\xb8",
               MONTHS[(TK.dMonth >= 1 && TK.dMonth <= 12) ? TK.dMonth - 1 : 0], TK.dYear);
      text_draw(myTxt, SB_W * 0.5f, hdrY + (hdrH - text_line_height(21)) * 0.5f, 21, 700,
                hFoc ? RGB(11, 12, 17) : WHITE_A(246), 0, mw - 120.0f, ALIGN_CENTER);

      /* Weekday headers */
      float gx = mx + 52.0f, gw = mw - 104.0f, colW = gw / 7.0f;
      float wy = hdrY + hdrH + 16.0f;
      for (int w = 0; w < 7; w++)
        text_draw(WDAYS[w], gx + w * colW + colW * 0.5f, wy, 15, 600, WHITE_A(125), 0, colW, ALIGN_CENTER);

      /* Calendar days 1..dim */
      int firstWd = weekday_of(TK.dYear, TK.dMonth, 1);
      int dim = days_in_month(TK.dYear, TK.dMonth);
      float dy0 = wy + 28.0f, cellH = 48.0f;
      for (int d = 1; d <= dim; d++) {
        int slot = firstWd + (d - 1);
        int row = slot / 7, col = slot % 7;
        float cx = gx + col * colW + (colW - 44.0f) * 0.5f;
        float cy = dy0 + row * cellH;
        int sel = (d == TK.dDay);
        int foc = (TK.dCalZone == 1 && sel);
        if (foc)
          gfx_rrect(cx, cy, 44.0f, 40.0f, 20.0f, WHITE_A(248));
        else if (sel)
          gfx_rrect(cx, cy, 44.0f, 40.0f, 20.0f, WHITE_A(44));
        char db[8];
        snprintf(db, sizeof db, "%d", d);
        text_draw(db, cx + 22.0f, cy + (40.0f - text_line_height(18)) * 0.5f, 18, sel ? 700 : 500,
                  foc ? RGB(11, 12, 17) : WHITE_A(sel ? 255 : 210), 0, 42.0f, ALIGN_CENTER);
      }
      char foot[96];
      snprintf(foot, sizeof foot, "%02d/%02d/%04d  \xc2\xb7  %s", TK.dDay, TK.dMonth, TK.dYear,
               T("OK confirms date  ·  Up changes month/year"));
      text_draw(foot, SB_W * 0.5f, my + mh - 42.0f, 16, 600, WHITE_A(165), 0, mw - 48.0f, ALIGN_CENTER);
    }
    gfx_scale_pop();
    gfx_opacity_pop();
    return;
  }

  if (TK.mode == TK_MODE_WATCHED) {
    /* Ultra-clean monochrome Series Watched Manager — Episode / Season / Whole Series + Rate bridge */
    int rows = tk_watched_rows();
    if (TK.idx >= rows)
      TK.idx = rows - 1;
    if (TK.wSeIdx < 0 || TK.wSeIdx >= D.nseasons)
      TK.wSeIdx = 0;
    Season *se = D.nseasons > 0 ? &D.seasons[TK.wSeIdx] : NULL;
    if (se && (TK.wEpIdx < 0 || TK.wEpIdx >= se->neps))
      TK.wEpIdx = 0;
    const cJSON *ev = (se && se->neps > 0) ? se->eps[TK.wEpIdx] : NULL;
    int epW = ev ? ep_watched(ev) : 0;
    int sw = 0, sa = 0, tw = 0, ta = 0;
    tk_season_counts(TK.wSeIdx, &sw, &sa);
    tk_series_counts(&tw, &ta);
    int seaW = (sa > 0 && sw >= sa);
    int serW = (ta > 0 && tw >= ta);

    float mw = 650.0f, pad = 34.0f, rh = 68.0f, rgap = 10.0f;
    float mh = 114.0f + rows * (rh + rgap) + 52.0f;
    float mx = SB_W * 0.5f - mw * 0.5f, my = SB_H * 0.5f - mh * 0.5f;
    gfx_rect(0, 0, SB_W, SB_H, BLACK_A((int)(190 * oa)));
    hit_shield(0, 0, SB_W, SB_H);
    gfx_opacity_push(oa);
    gfx_scale_push(msc, msc, SB_W * 0.5f, SB_H * 0.5f);
    gfx_shadow(mx, my + 24, mw, mh, 28, 72, BLACK_A(225));
    gfx_rrect(mx, my, mw, mh, 28, RGBA(11, 12, 17, 246));
    gfx_rrect_v(mx, my, mw, 96, 28, WHITE_A(10), WHITE_A(0));
    gfx_ring(mx, my, mw, mh, 28, 1.0f, WHITE_A(26));

    char eye[64];
    snprintf(eye, sizeof eye, "%s  \xc2\xb7  %s", traktrows_available() ? "TRAKT" : T("Watched"), T("Series"));
    text_draw(eye, SB_W * 0.5f, my + 26.0f, 13, 700, WHITE_A(115), 1.6f, mw - 64.0f, ALIGN_CENTER);
    text_draw(mname(), SB_W * 0.5f, my + 48.0f, 26, 700, WHITE_A(248), -0.4f, mw - 68.0f, ALIGN_CENTER);

    float sx = mx + pad, swW = mw - pad * 2.0f, ry = my + 102.0f;
    for (int r = 0; r < rows; r++) {
      int foc = (r == TK.idx);
      int isDone = (r == 0 ? epW : r == 1 ? seaW : r == 2 ? serW : 0);
      gfx_rrect(sx, ry, swW, rh, 16, foc ? WHITE_A(246) : WHITE_A(14));
      if (!foc)
        gfx_ring(sx, ry, swW, rh, 16, 1.0f, WHITE_A(24));
      uint32_t fg = foc ? RGB(11, 12, 17) : WHITE_A(242);
      uint32_t subFg = foc ? RGBA(11, 12, 17, 165) : WHITE_A(138);
      const char *ic = r == 3 ? "lt_star" : (isDone ? "check" : "eye");
      icon_draw(ic, sx + 20.0f, ry + (rh - 24.0f) * 0.5f, 24.0f, fg);

      char mainL[140] = "", subL[140] = "", pillL[48] = "";
      if (r == 0) {
        int sn = se ? se->n : 0;
        int en = ev ? (int)js_num(ev, "episode", js_num(ev, "number", 0)) : 0;
        const char *enm = ev ? js_str(ev, "name", js_str(ev, "title", "")) : "";
        if (se && se->neps > 1)
          snprintf(mainL, sizeof mainL, "\xe2\x97\x82  S%d E%d  \xe2\x96\xb8", sn, en);
        else
          snprintf(mainL, sizeof mainL, "S%d E%d", sn, en);
        snprintf(subL, sizeof subL, "%s", *enm ? enm : T("Episode"));
        snprintf(pillL, sizeof pillL, "%s", T(epW ? "Watched" : "Unwatched"));
      } else if (r == 1) {
        char snb[12];
        if (se && se->n == 0)
          snprintf(mainL, sizeof mainL, D.nseasons > 1 ? "\xe2\x97\x82  %s  \xe2\x96\xb8" : "%s", T("Specials"));
        else {
          snprintf(snb, sizeof snb, "%d", se ? se->n : 1);
          snprintf(mainL, sizeof mainL, D.nseasons > 1 ? "\xe2\x97\x82  %s  \xe2\x96\xb8" : "%s",
                   T1("Season {n}", "n", snb));
        }
        snprintf(subL, sizeof subL, "%d / %d %s", sw, sa, T("watched"));
        snprintf(pillL, sizeof pillL, "%s", T(seaW ? "Watched" : "Mark all"));
      } else if (r == 2) {
        snprintf(mainL, sizeof mainL, "%s", T("Whole series"));
        snprintf(subL, sizeof subL, "%d / %d %s", tw, ta, T("watched"));
        snprintf(pillL, sizeof pillL, "%s", T(serW ? "Completed" : "Mark all"));
      } else {
        snprintf(mainL, sizeof mainL, "%s", T("Rate on Trakt"));
        snprintf(subL, sizeof subL, "%s", T("Rate Series, Season or Episode"));
      }

      if (subL[0]) {
        text_draw(mainL, sx + 58.0f, ry + 12.0f, 21, 700, fg, 0, swW - 210.0f, ALIGN_LEFT);
        text_draw(subL, sx + 58.0f, ry + 39.0f, 15, 500, subFg, 0, swW - 210.0f, ALIGN_LEFT);
      } else {
        text_draw(mainL, sx + 58.0f, ry + (rh - text_line_height(21)) * 0.5f, 21, 700, fg, 0, swW - 100.0f, ALIGN_LEFT);
      }
      if (pillL[0]) {
        float pw = text_width(pillL, 15, 700, 0) + 28.0f;
        float ph = 32.0f;
        float px = sx + swW - 18.0f - pw;
        float py = ry + (rh - ph) * 0.5f;
        uint32_t pbg = isDone ? (foc ? RGBA(16, 155, 102, 235) : RGBA(16, 185, 129, 215))
                              : (foc ? RGBA(11, 12, 17, 28) : WHITE_A(20));
        uint32_t pfg = isDone ? WHITE_A(255) : (foc ? RGB(11, 12, 17) : WHITE_A(190));
        gfx_rrect(px, py, pw, ph, ph * 0.5f, pbg);
        text_draw(pillL, px + pw * 0.5f, py + (ph - text_line_height(15)) * 0.5f, 15, 700, pfg, 0, pw - 10.0f,
                  ALIGN_CENTER);
      }
      hit_add(sx, ry, swW, rh, h_tk_wrow_foc, h_tk_wrow_act, r, 0);
      ry += rh + rgap;
    }

    text_draw(T("Left / Right changes episode or season  \xc2\xb7  OK marks or unmarks"), SB_W * 0.5f, my + mh - 36.0f,
              14, 500, WHITE_A(96), 0.1f, mw - 40.0f, ALIGN_CENTER);
    gfx_scale_pop();
    gfx_opacity_pop();
    return;
  }

  /* TK_MODE_LISTS: Watchlist + Create New Trakt List + Personal Lists */
  float mw = 680.0f, pad = 32.0f, hdrH = 82.0f;
  int rows = trakt_lists_rows();
  int visRows = rows > 7 ? 7 : rows;
  float rh = 60, rgap = 10;
  float mh = pad + hdrH + 26 + visRows * (rh + rgap) + 50;
  if (mh > SB_H - 90)
    mh = SB_H - 90;
  float mx = SB_W / 2 - mw / 2, my = SB_H / 2 - mh / 2;

  gfx_rect(0, 0, SB_W, SB_H, BLACK_A((int)(185 * oa)));
  hit_shield(0, 0, SB_W, SB_H);
  gfx_opacity_push(oa);
  gfx_scale_push(msc, msc, SB_W / 2, SB_H / 2);
  gfx_shadow(mx, my + 18, mw, mh, 28, 64, BLACK_A(215));
  gfx_rrect(mx, my, mw, mh, 28, RGBA(15, 16, 23, 248));
  gfx_rrect_v(mx, my, mw, 118, 28, WHITE_A(12), WHITE_A(0));
  gfx_ring(mx, my, mw, mh, 28, 1.0f, WHITE_A(36));

  float hx = mx + pad, hy = my + pad;
  float pw = 52, ph = 76;
  char pbuf[512];
  const char *purl = sb_poster_of(&D.p.it, pbuf, sizeof pbuf);
  GLuint ptex = purl && *purl ? img_get_shaped(purl, (int)pw, (int)ph, 10, 1) : 0;
  gfx_rrect(hx, hy, pw, ph, 10, WHITE_A(18));
  if (ptex)
    gfx_image(ptex, hx, hy, pw, ph, 0, WHITE_A(255), 0, 0, 1, 1);
  float tx = hx + pw + 18, tw = mw - pad * 2 - pw - 18;
  gfx_rrect(tx, hy + 1, 76, 22, 11, RGBA(237, 28, 36, 220));
  text_draw("TRAKT", tx + 38, hy + 3, 12, 800, WHITE_A(255), 0.9f, 0, ALIGN_CENTER);
  text_draw(mname(), tx, hy + 28, 26, 700, WHITE_A(250), -0.4f, tw, ALIGN_LEFT);
  text_draw(T("Save to your Trakt lists"), tx, hy + 59, 17, 500, WHITE_A(140), 0, tw, ALIGN_LEFT);

  float sx = mx + pad, sw = mw - pad * 2;
  gfx_rect(sx, hy + hdrH + 6, sw, 1, WHITE_A(18));
  float sy = hy + hdrH + 22;

  /* TK_MODE_LISTS: Watchlist + Create New Trakt List + Personal Lists */
  if (TK.idx >= rows)
    TK.idx = rows - 1;
  float ry = sy;
  int startRow = 0;
  if (TK.idx >= visRows)
    startRow = TK.idx - visRows + 1;
  for (int k = 0; k < visRows && startRow + k < rows; k++) {
    int r = startRow + k;
    int foc = r == TK.idx;
    int isCreate = r == 2;
    uint32_t bg = foc ? WHITE_A(245) : (isCreate ? acc_a(0.28f) : WHITE_A(15));
    gfx_rrect(sx, ry, sw, rh, 14, bg);
    if (!foc)
      gfx_ring(sx, ry, sw, rh, 14, 1.0f, isCreate ? acc_a(0.65f) : WHITE_A(24));
    int inWl = (r == 0) && traktrows_in_watchlist(TK.imdb);
    char nm[72] = "", slug[96] = "";
    int inUserList = 0;
    if (r >= 3 && traktrows_user_list_get(r - 3, nm, sizeof nm, slug, sizeof slug))
      inUserList = traktrows_in_list(slug, TK.imdb);
    const char *ic = r == 0 ? (inWl ? "check" : "plus")
                     : r == 1 ? "minus"
                     : r == 2 ? "plus"
                     : (foc && TK.listRemove ? "minus" : inUserList ? "check" : "lt_star");
    uint32_t fg = foc ? RGB(14, 15, 22) : WHITE_A(238);
    uint32_t icCol = foc ? RGB(14, 15, 22) : ((inWl || inUserList) ? RGB(88, 232, 152) : (r >= 3 ? gold : WHITE_A(215)));
    icon_draw(ic, sx + 20, ry + rh / 2 - 12, 24, icCol);
    char lbl[160];
    if (r == 0)
      snprintf(lbl, sizeof lbl, "%s", T("Add to Trakt Watchlist"));
    else if (r == 1)
      snprintf(lbl, sizeof lbl, "%s", T("Remove from Trakt Watchlist"));
    else if (r == 2)
      snprintf(lbl, sizeof lbl, "%s", T("Create new Trakt list\xe2\x80\xa6"));
    else
      snprintf(lbl, sizeof lbl, "%s", nm);
    float maxW = (r >= 3 || inWl) ? sw - 210 : sw - 82;
    text_draw(lbl, sx + 58, ry + rh / 2 - text_line_height(22) * 0.5f, 22, foc || isCreate ? 700 : 500, fg, 0, maxW, ALIGN_LEFT);
    if (inWl) {
      gfx_rrect(sx + sw - 134, ry + 13, 118, 34, 17, RGBA(16, 175, 112, 220));
      text_draw(T("Saved"), sx + sw - 75, ry + 18, 17, 700, WHITE_A(255), 0, 108, ALIGN_CENTER);
    } else if (r >= 3) {
      const char *actLbl = (foc && TK.listRemove) ? T("Remove") : (inUserList && !foc) ? T("Saved") : T("Add");
      uint32_t pillBg = foc ? (TK.listRemove ? RGBA(220, 48, 48, 220) : RGBA(20, 155, 95, 220))
                            : (inUserList ? RGBA(16, 175, 112, 200) : WHITE_A(22));
      gfx_rrect(sx + sw - 134, ry + 13, 118, 34, 17, pillBg);
      text_draw(actLbl, sx + sw - 75, ry + 18, 17, 700, WHITE_A(245), 0, 108, ALIGN_CENTER);
    }
    hit_add(sx, ry, sw, rh, h_tk_row_foc, h_tk_row_act, r, 0);
    ry += rh + rgap;
  }
  text_draw(T("Left / Right on a list to switch Add or Remove"), sx + sw / 2, my + mh - 36, 16, 500, WHITE_A(145), 0, sw,
            ALIGN_CENTER);
  gfx_scale_pop();
  gfx_opacity_pop();
}

static void btn_act(int kind) {
  if (kind == B_PLAY) {
    if (best_on() || is_live())
      play_best();
    else {
      char vid[80];
      if (play_target(vid, sizeof vid))
        detail_open_streams(vid);
    }
  } else if (kind == B_SOURCES) {
    /* CUSTOM_FORK: open Sources list for current/next episode (series) or movie */
    char vid[80];
    if (play_target(vid, sizeof vid))
      detail_open_streams(vid);
    else
      detail_open_streams(film_vid());
  } else if (kind == B_TRAKT) {
    /* CUSTOM_FORK: context-aware scoped rating (Episode if in episode reviews, Season if in season reviews, else Title) */
    Item rep;
    if (revpanel_page_episode(&rep)) {
      long se = 0, ep = 0;
      if (epid_read(rep.videoId, &se, &ep) && se > 0 && ep > 0) {
        detail_open_rate(TRAKT_SCOPE_EPISODE, (int)se, (int)ep);
        return;
      }
    }
    int rse = revpanel_page_season();
    if (is_series() && rse > 0) {
      detail_open_rate(TRAKT_SCOPE_SEASON, rse, 0);
      return;
    }
    detail_open_rate(is_series() ? TRAKT_SCOPE_SHOW : TRAKT_SCOPE_MOVIE, 0, 0);
  } else if (kind == B_RECOMMEND) {
    Item it = meta_item();
    char im[32];
    if (imdb_of(im, sizeof im)[0])
      snprintf(it.id, sizeof it.id, "%s", im);
    party_ui_show_recommend(&it);
  } else if (kind == B_LIB && live_page()) {
    Item it = meta_item();
    sound_play(SND_TOGGLE);
    live_favourite_set(&it, !live_favourite(it.id));
    D.ver++;
    app_refresh_boards();
  } else if (kind == B_SHUFFLE) {
    player_shuffle_episodes(D.p.it.type, ID(), js_arr(D.meta, "videos"));
  } else if (kind == B_RESTART) {
    char vid[80];
    Stream st;
    if (restart_target(vid, sizeof vid, &st))
      app_play_auto(&st, D.p.it.type, ID(), vid, 1); /* the remembered stream, from 0 */
    else
      make_btns(); /* (nothing to restart any more: the button goes) */
  } else if (kind == B_TRAILER)
    detail_trailer(D.p.it.type, ID(), mname());
  else if (kind == B_SIMILAR) {
    DetailParams p;
    memset(&p, 0, sizeof p);
    p.it = meta_item();
    app_go(SCR_SIM, &p, 0);
  } else if (kind == B_LIB) {
    char im[32];
    if (traktrows_available() && imdb_of(im, sizeof im)[0]) {
      /* CUSTOM_FORK: when Trakt is connected, + Library opens the Trakt Watchlist & Personal Lists modal */
      sound_play(SND_TOGGLE);
      trakt_menu_open_mode(TK_MODE_LISTS);
      return;
    }
    Item it = meta_item();
    int was = lib_has(it.id);
    sound_play(SND_TOGGLE);
    cwmenu_fx_lib(!was, &it);
    lib_toggle(&it);
    app_refresh_boards();
  } /* the chip, as from a card's menu */
  else if (kind == B_EYE) {
    Item ep;
    if (revpanel_page_episode(&ep)) {
      sound_play(SND_TOGGLE);
      int was = traktrows_effective_ep_watched(&ep, lib_is_marked_watched(&ep));
      int next = !was;
      const cJSON *v = NULL;
      cJSON_ArrayForEach(v, js_arr(D.meta, "videos")) {
        if (!strcmp(js_str(v, "id", ""), ep.videoId)) {
          set_single_ep_watched(v, next);
          break;
        }
      }
      toast(T(next ? "Marked as watched" : "Marked as unwatched"), 1800, NULL);
    } else if (is_series() && D.nseasons > 0) {
      /* CUSTOM_FORK: Series Watched Manager (Episode / Season / Whole Series + Rate bridge) */
      sound_play(SND_TOGGLE);
      trakt_watched_open();
    } else {
      toggle_watched_all();
    }
  } /* (in an episode's reviews: that episode) */
  else if (kind == B_REVIEWS)
    show_reviews();
  else if (kind == B_SYNOPSIS)
    info_show(mname(), desc_text(), T("Close"));
}
void detail_paint_lib(void) {}
void detail_refresh_watched(void) {
  if (!D.meta)
    return;
  load_watched();
}

/* ---- the people: a strip of faces (directors, writers, then the cast in billing order); the names show at once,
   the faces and IMDb ids arrive one by one ---- */
static void ppl_add(const char *n) {
  char t[128];
  snprintf(t, sizeof t, "%s", n);
  char *a = t;
  while (*a == ' ')
    a++;
  char *e = a + strlen(a);
  while (e > a && e[-1] == ' ')
    *--e = 0;
  if (!*a || D.nppl >= MAXPPL)
    return;
  for (int i = 0; i < D.nppl; i++)
    if (!strcmp(D.ppl[i].name, a))
      return;
  Person *p = &D.ppl[D.nppl++];
  memset(p, 0, sizeof *p);
  snprintf(p->name, sizeof p->name, "%s", a);
}
static void on_face(int i, const char *id, const char *img, void *ud) {
  if ((unsigned)(uintptr_t)ud != D.gen || i >= D.nppl)
    return;
  Person *p = &D.ppl[i];
  snprintf(p->id, sizeof p->id, "%s", id);
  snprintf(p->img, sizeof p->img, "%s", img);
  p->settled = 1;
}
static void ppl_build(void) {
  int keep = D.pIdx;
  char old[MAXPPL][128];
  int nold = D.nppl;
  for (int i = 0; i < nold; i++)
    snprintf(old[i], 128, "%s", D.ppl[i].name);
  Person kept[MAXPPL];
  memcpy(kept, D.ppl, sizeof kept);
  D.nppl = 0;
  if (D.hide & H_PEOPLE)
    return;
  const char *keys[3] = { "director", "writer", "cast" };
  int maxn[3] = { 2, 2, 8 };
  for (int k = 0; k < 3; k++) {
    const cJSON *x = cJSON_GetObjectItem(D.meta, keys[k]), *e;
    int n = 0;
    if (cJSON_IsArray(x))
      cJSON_ArrayForEach(e, x) {
        if (n >= maxn[k])
          break;
        if (cJSON_IsString(e)) {
          ppl_add(e->valuestring);
          n++;
        }
      }
    else if (cJSON_IsString(x)) {
      char buf[512];
      snprintf(buf, sizeof buf, "%s", x->valuestring);
      char *sv;
      for (char *t = strtok_r(buf, ",", &sv); t && n < maxn[k]; t = strtok_r(NULL, ",", &sv)) {
        ppl_add(t);
        n++;
      }
    }
  }
  /* the details' links when the old name lists are missing (the protocol's newer form: {name, category, url}) */
  if (!D.nppl) {
    static const char *cats[3] = { "Directors", "Writers", "Cast" };
    int maxl[3] = { 2, 2, 8 };
    for (int k = 0; k < 3; k++) {
      const cJSON *l;
      int n = 0;
      cJSON_ArrayForEach(l, js_arr(D.meta, "links")) {
        if (n >= maxl[k])
          break;
        const char *c = js_str(l, "category", "");
        if (strcasecmp(c, cats[k]) && !(k < 2 && !strncasecmp(c, cats[k], strlen(cats[k]) - 1)))
          continue;
        const char *nm = js_str(l, "name", "");
        if (*nm) {
          ppl_add(nm);
          n++;
        }
      }
    }
  }
  D.pIdx = keep < D.nppl ? keep : (D.nppl ? D.nppl - 1 : 0);
  int same = nold == D.nppl;
  for (int i = 0; same && i < D.nppl; i++)
    same = !strcmp(old[i], D.ppl[i].name);
  if (same) {
    memcpy(D.ppl, kept, sizeof kept);
    return;
  } /* the same people: their faces stay */
  const char *names[MAXPPL];
  for (int i = 0; i < D.nppl; i++)
    names[i] = D.ppl[i].name;
  if (D.nppl)
    faces_find(names, D.nppl, on_face, (void *)(uintptr_t)D.gen);
  else
    faces_cancel();
}
static void ppl_open(void) {
  if (D.pIdx >= D.nppl)
    return;
  Person *p = &D.ppl[D.pIdx];
  if (!p->id[0]) {
    toast(T("No films found for this person"), 2600, NULL);
    return;
  }
  DetailParams pp;
  memset(&pp, 0, sizeof pp);
  snprintf(pp.it.type, sizeof pp.it.type, "person");
  snprintf(pp.it.id, sizeof pp.it.id, "%s", p->id);
  snprintf(pp.it.name, sizeof pp.it.name, "%s", p->name);
  snprintf(pp.it.poster, sizeof pp.it.poster, "%s", p->img);
  app_go(SCR_SIM, &pp, 0);
}
/* the facts under the meta line: the awards in gold (their first phrase), then where it comes from */
static int num_after(const char *s, const char *pre, const char *post) { /* "won 3 oscars" -> 3 */
  size_t pl = strlen(pre);
  for (const char *q = s; *q; q++) {
    if (strncasecmp(q, pre, pl))
      continue;
    const char *r = q + pl;
    while (*r == ' ')
      r++;
    if (*r < '0' || *r > '9')
      continue;
    int n = atoi(r);
    while (*r >= '0' && *r <= '9')
      r++;
    while (*r == ' ')
      r++;
    if (!strncasecmp(r, post, strlen(post)))
      return n;
  }
  return -1;
}
/* the programme on now and the next one, from a channel's videos (startTime / endTime); 1 when either is known */
static int detail_programmes(const cJSON *videos, char *current, size_t ccap, char *next, size_t ncap) {
  time_t now = time(NULL), nextAt = 0, currentAt = 0;
  const char *cn = "", *nn = "";
  const cJSON *programme;
  cJSON_ArrayForEach(programme, videos) {
    const char *name = js_str(programme, "title", js_str(programme, "name", ""));
    time_t start, end;
    if (!*name || !sb_parse_release(js_str(programme, "startTime", ""), &start) ||
        !sb_parse_release(js_str(programme, "endTime", ""), &end) || end <= start)
      continue;
    if (start <= now && now < end && (!currentAt || start > currentAt)) {
      cn = name;
      currentAt = start;
    } else if (start > now && (!nextAt || start < nextAt)) {
      nn = name;
      nextAt = start;
    }
  }
  snprintf(current, ccap, "%s", cn);
  snprintf(next, ncap, "%s", nn);
  return *cn || *nn;
}
/* "On now: ..." / "Up next: ..." into out[0] / out[1] (empty when unknown); 1 when either is known */
int detail_programme_facts(const cJSON *videos, char out[2][160]) {
  char current[200], next[200];
  out[0][0] = out[1][0] = 0;
  int any = detail_programmes(videos, current, sizeof current, next, sizeof next);
  if (*current)
    snprintf(out[0], 160, "%s", T1("On now: {name}", "name", current));
  if (*next)
    snprintf(out[1], 160, "%s", T1("Up next: {name}", "name", next));
  return any;
}
static void facts_build(void) {
  D.nfacts = 0;
  D.facts[0][0] = D.facts[1][0] = 0;
  if (is_live() || (D.hide & H_FACTS))
    return; /* (a channel: its guide is on the page) */
  const char *as = js_str(D.meta, "awards", "");
  int n;
  char ns[16];
  if ((n = num_after(as, "won", "oscar")) >= 0) {
    snprintf(ns, sizeof ns, "%d", n);
    snprintf(D.facts[0], sizeof D.facts[0], "%s", n == 1 ? T("Won 1 Oscar") : T1("Won {n} Oscars", "n", ns));
  } else if ((n = num_after(as, "nominated for", "oscar")) >= 0) {
    snprintf(ns, sizeof ns, "%d", n);
    snprintf(D.facts[0], sizeof D.facts[0], "%s",
             n == 1 ? T("Nominated for 1 Oscar") : T1("Nominated for {n} Oscars", "n", ns));
  } else {
    for (const char *q = as; *q; q++)
      if (*q >= '0' && *q <= '9' && (q == as || q[-1] < '0' || q[-1] > '9')) {
        int v = atoi(q);
        const char *r = q;
        while (*r >= '0' && *r <= '9')
          r++;
        while (*r == ' ')
          r++;
        if (!strncasecmp(r, "win", 3)) {
          snprintf(ns, sizeof ns, "%d", v);
          snprintf(D.facts[0], sizeof D.facts[0], "%s", T1("{n} awards", "n", ns));
          break;
        }
      }
  }
  const cJSON *cj = cJSON_GetObjectItem(D.meta, "country");
  char co[200] = "";
  if (cJSON_IsString(cj)) {
    char buf[400];
    snprintf(buf, sizeof buf, "%s", cj->valuestring);
    char *sv;
    int k = 0;
    for (char *t = strtok_r(buf, ",", &sv); t && k < 2; t = strtok_r(NULL, ",", &sv)) {
      while (*t == ' ')
        t++;
      char *e = t + strlen(t);
      while (e > t && e[-1] == ' ')
        *--e = 0;
      if (!*t)
        continue;
      size_t l = strlen(co);
      snprintf(co + l, sizeof co - l, "%s%s", k ? ", " : "", t);
      k++;
    }
  } else if (cJSON_IsArray(cj)) {
    const cJSON *e;
    int k = 0;
    cJSON_ArrayForEach(e, cj) {
      if (k >= 2 || !cJSON_IsString(e))
        break;
      size_t l = strlen(co);
      snprintf(co + l, sizeof co - l, "%s%s", k ? ", " : "", e->valuestring);
      k++;
    }
  }
  snprintf(D.facts[1], sizeof D.facts[1], "%s", co);
  D.nfacts = (D.facts[0][0] || D.facts[1][0]) ? 1 : 0;
}
static const char *desc_text(void) {
  return js_str(D.meta, "description", D.p.it.description);
}
/* the synopsis as the page shows it: not there when it is hidden (a channel's: what is on, always) */
static const char *desc_page(void) {
  return (D.hide & H_SYNOPSIS) && !is_live() ? "" : desc_text();
}
/* the synopsis has more lines than the page shows (3), or the page leaves it out */
static int desc_cut(void) {
  const char *d = desc_text();
  if (*d && !*desc_page())
    return 1;
  return *d && text_wrap_count(d, (SB_W - 96) * 0.68f, 4, 28, 400, 0) > 3;
}
static float desc_h_now(void) {
  const char *d = desc_page();
  if (!*d)
    return 0;
  float h = text_wrap_count(d, (SB_W - 96) * 0.68f, 3, 28, 400, 0) * DESC_LH;
  return h > 122 ? 122 : h;
}
static float names_h_now(void) {
  for (int i = 0; i < D.nppl; i++)
    if (text_wrap_count(D.ppl[i].name, 140, 2, 24, 600, 0) > 1)
      return 58;
  return D.nppl ? 29 : 0;
}

/* ---- what the page draws, made once: again when the details, the library, the language or the minute move ---- */
/* one episode card's words and picture address, as draw_ep shows them */
typedef struct {
  int unrel, w, res, epNum;
  float tagW;
  const char *ov;
  char rel[64], src[512], tag[96], title[300], info[160], ovb[300];
} EpRec;
static struct {
  int ok;
  unsigned ver, lv, lg, frame, tkVer; /* CUSTOM_FORK: tkVer tracks Trakt ratings updates */
  long mn, mnNow;
  char btnLbl[NB_KIND][64];
  const char *btnIcon[NB_KIND];
  float btnW[NB_KIND];
  int wNow; /* the buttons by kind */
  char cover[512], fb[512];
  int coverFit; /* card_fit of the title: a channel's logo is contained, not stretched */
  const char *name, *desc;
  int nameN;
  float descH, namesH;
  MetaParts mp[2]; /* the meta line: without / with the translated name */
  char sLbl[MAXSEASON][48];
  float sW[MAXSEASON][2]; /* the seasons, at 600 and 700 */
  int sRt[MAXSEASON]; /* CUSTOM_FORK: Trakt season rating (1..10, 0 if unrated) */
  EpRec *ep;
  unsigned char *epOk;
  int nep;
  const cJSON **eps; /* the season's episodes, made as they show */
} DC;
static void dc_check(void) {
  unsigned f = app_frame();
  if (f != DC.frame || !DC.ok) {
    DC.frame = f;
    DC.mnNow = (long)(time(NULL) / 60);
  }
  unsigned tv = traktrows_watched_version();
  if (DC.ok && DC.ver == D.ver && DC.lv == lib_version() && DC.lg == i18n_gen() && DC.mn == DC.mnNow && DC.tkVer == tv)
    return;
  DC.ok = 1;
  DC.ver = D.ver;
  DC.lv = lib_version();
  DC.lg = i18n_gen();
  DC.mn = DC.mnNow;
  DC.tkVer = tv;
  for (int k = 0; k < NB_KIND; k++) {
    btn_label_now(k, DC.btnLbl[k], sizeof DC.btnLbl[k], &DC.btnIcon[k]);
    DC.btnW[k] = text_width(DC.btnLbl[k], 26, 600, 0);
  }
  DC.wNow = watched_now();
  {
    Item *it = malloc(sizeof *it);
    DC.cover[0] = DC.fb[0] = 0;
    if (it) {
      *it = meta_item();
      char pu[512];
      const char *lp = js_str(D.meta, "locPoster", NULL);
      const char *src = lp && *lp ? lp : sb_poster_of(it, pu, sizeof pu);
      snprintf(DC.cover, sizeof DC.cover, "%s", src ? src : "");
      DC.coverFit = card_fit(it, 0);
      char b[512];
      const char *bu = it->background[0] ? sb_bg_small(it, b, sizeof b) : sb_poster_of(it, b, sizeof b);
      snprintf(DC.fb, sizeof DC.fb, "%s", bu ? bu : "");
      free(it);
    }
  }
  float W = SB_W - 96;
  DC.name = mname();
  DC.nameN = text_wrap_count(DC.name, W * 0.7f, 2, 78, 800, -1.6f);
  {
    char ml[200];
    const char *rel = js_str(D.meta, "releaseInfo", js_str(D.meta, "year", ""));
    const char *rt = js_str(D.meta, "runtime", "");
    const char *ir = js_str(D.meta, "imdbRating", "");
    char irb[16] = "";
    /* the rating as a number too (some addons send 7.5, not "7.5"), else the one the card had (its line from the
     * catalog) */
    {
      const cJSON *n = cJSON_GetObjectItemCaseSensitive(D.meta, "imdbRating");
      if (cJSON_IsNumber(n) && n->valuedouble > 0) {
        snprintf(irb, sizeof irb, "%.1f", n->valuedouble);
        ir = irb;
      }
    }
    if (!*ir) {
      const char *q = strstr(D.p.it.metaLine, "IMDb ");
      if (q) {
        q += 5;
        size_t k = 0;
        while (k + 1 < sizeof irb && ((q[k] >= '0' && q[k] <= '9') || q[k] == '.')) {
          irb[k] = q[k];
          k++;
        }
        irb[k] = 0;
        ir = irb;
      }
    }
    if (D.meta)
      snprintf(ml, sizeof ml, "%s %s %s%s", rel, rt, *ir ? "IMDb " : "", ir);
    else
      snprintf(ml, sizeof ml, "%s", D.p.it.metaLine);
    char gen[200] = "";
    const cJSON *gs = js_arr(D.meta, "genres");
    if (gs) {
      int n = 0;
      const cJSON *g;
      cJSON_ArrayForEach(g, gs) {
        if (n >= 3 || !cJSON_IsString(g))
          break;
        size_t l = strlen(gen);
        snprintf(gen + l, sizeof gen - l, "%s%s", n ? T(", ") : "", T(g->valuestring));
        n++;
      }
    }
    const char *ln = js_str(D.meta, "locName", ""),
               *ll = js_str(D.meta, "locLogo", ""); /* a translated name beside an English logo */
    meta_prep(&DC.mp[0], ml, gen, NULL, 27);
    meta_prep(&DC.mp[1], ml, gen, *ln && !*ll ? ln : NULL, 27);
  }
  char sim[32];
  int hasTkIm = traktrows_available() && imdb_of(sim, sizeof sim)[0];
  for (int i = 0; i < D.nseasons; i++) {
    char *lbl = DC.sLbl[i];
    if (D.seasons[i].n == 0)
      snprintf(lbl, sizeof DC.sLbl[i], "%s", T("Specials"));
    else {
      char n[8];
      snprintf(n, sizeof n, "%d", D.seasons[i].n);
      snprintf(lbl, sizeof DC.sLbl[i], "%s", T1("Season {n}", "n", n));
    }
    DC.sRt[i] =
        (hasTkIm && D.seasons[i].n > 0) ? traktrows_effective_season_rating(sim, D.seasons[i].n, NULL) : 0;
    DC.sW[i][0] = text_width(lbl, 27, 600, 0);
    DC.sW[i][1] = text_width(lbl, 27, 700, 0);
    if (DC.sRt[i] > 0) {
      char rb[12];
      if (DC.sRt[i] % 2 == 0)
        snprintf(rb, sizeof rb, "%d", DC.sRt[i] / 2);
      else
        snprintf(rb, sizeof rb, "%.1f", (float)DC.sRt[i] * 0.5f);
      float rw = 10.0f + 16.0f + 5.0f + text_width(rb, 18, 700, 0);
      DC.sW[i][0] += rw;
      DC.sW[i][1] += rw;
    }
  }
  DC.desc = desc_page();
  DC.descH = desc_h_now();
  DC.namesH = names_h_now();
  if (DC.eps != D.eps || DC.nep != D.neps) {
    free(DC.ep);
    free(DC.epOk);
    DC.ep = NULL;
    DC.epOk = NULL;
    DC.eps = D.eps;
    DC.nep = D.neps;
    if (D.neps > 0) {
      DC.ep = malloc((size_t)D.neps * sizeof *DC.ep);
      DC.epOk = calloc((size_t)D.neps, 1);
      if (!DC.ep || !DC.epOk) {
        free(DC.ep);
        free(DC.epOk);
        DC.ep = NULL;
        DC.epOk = NULL;
        DC.nep = 0;
      }
    }
  } else if (DC.epOk)
    memset(DC.epOk, 0, (size_t)DC.nep);
}
static float desc_h(void) {
  dc_check();
  return DC.descH;
}
static float names_h(void) {
  dc_check();
  return DC.namesH;
}
static void ep_make(EpRec *r, int i) {
  const cJSON *v = D.eps[i];
  r->unrel = unreleased(v);
  r->w = ep_watched(v);
  rel_date(v, r->rel, sizeof r->rel);
  r->epNum = (int)js_num(v, "episode", js_num(v, "number", i + 1));
  int season = (int)js_num(v, "season", -1);
  r->src[0] = 0;
  const char *th = js_str(v, "thumbnail", NULL);
  if (th && *th)
    snprintf(r->src, sizeof r->src, "%s", th);
  else if (sb_is_imdb(ID()) && season >= 0)
    snprintf(r->src, sizeof r->src, "https://episodes.metahub.space/%s/%d/%d/w780.jpg", ID(), season, r->epNum);
  /* stills at the size they are drawn: TMDB serves 400 px (780 where the device takes the big sizes) */
  {
    char *src = r->src, *p = strstr(src, "image.tmdb.org/t/p/");
    if (p) {
      p += 19;
      char *e = strchr(p, '/');
      if (e) {
        char rest[512];
        snprintf(rest, sizeof rest, "%s", e);
        snprintf(p, sizeof r->src - (p - src), "%s%s", sb_img_hiq() ? "w780" : "w400", rest);
      }
    }
  }
  r->tag[0] = 0;
  r->tagW = 0;
  if (r->unrel) {
    if (r->rel[0])
      snprintf(r->tag, sizeof r->tag, "%s", T1("Upcoming · {d}", "d", r->rel));
    else
      snprintf(r->tag, sizeof r->tag, "%s", T("Upcoming"));
    r->tagW = text_width(r->tag, 22, 600, 0.2f) + 50;
  } /* (sentence case, on dark glass: see draw_ep) */
  r->res = !strcmp(js_str(v, "id", ""), D.resVid);
  const char *nm = js_str(v, "name", js_str(v, "title", NULL));
  if (nm && *nm)
    snprintf(r->title, sizeof r->title, "%d. %s", r->epNum, nm);
  else {
    char n[16];
    snprintf(n, sizeof n, "%d", r->epNum);
    snprintf(r->title, sizeof r->title, "%d. %s", r->epNum, T1("Episode {n}", "n", n));
  }
  {
    char rt[32] = "";
    int mn = sb_runtime_min(js_str(v, "runtime", ""));
    if (mn)
      sb_fmt_runtime(mn, rt, sizeof rt);
    else
      snprintf(rt, sizeof rt, "%s", js_str(v, "runtime", ""));
    snprintf(r->info, sizeof r->info, "%s%s%s", r->rel, r->rel[0] && rt[0] ? "  ·  " : "", rt);
  }
  r->ov = js_str(v, "overview", js_str(v, "description", ""));
  if (!*r->ov && r->unrel) {
    if (r->rel[0])
      snprintf(r->ovb, sizeof r->ovb, "%s", T1("Expected air date: {d}", "d", r->rel));
    else
      snprintf(r->ovb, sizeof r->ovb, "%s", T("Air date to be announced."));
    r->ov = r->ovb;
  }
}
static const EpRec *ep_rec(int i) {
  dc_check();
  if (!DC.ep || i < 0 || i >= DC.nep)
    return NULL;
  if (!DC.epOk[i]) {
    ep_make(&DC.ep[i], i);
    DC.epOk[i] = 1;
  }
  return &DC.ep[i];
}
static float ppl_h(void) {
  return 124 + 12 + names_h();
}
static float more_h(void) {
  float dh = desc_h();
  return 20 + (dh ? 22 + dh : 0) + (D.nppl ? 16 + ppl_h() : 0);
} /* dMore: the synopsis, then the faces */
/* the faces' bottom margin (or the empty credits' top one) sits below the block, outside what the lower block slides
 * over */
static float more_after(void) {
  return D.nppl ? 8 : 16;
}

/* ---- the page ---- */
static void collapse(int c, int snap) {
  if (c == D.col)
    return;
  D.col = c;
  float y = 0;
  if (c >= 1)
    y += more_h();
  if (c >= 2)
    y += BD + 30; /* the buttons' height + the seasons' top margin */
  float dur = snap ? 0 : 0.34f;
  tween_to(&D.lowerY, -y, dur, EASE_OUT);
  tween_to(&D.moreA, c >= 1 ? 0 : 1, snap ? 0 : (c >= 1 ? 0.2f : 0.45f), EASE_OUT);
  tween_to(&D.moreY, c >= 1 ? -22 : 0, snap ? 0 : (c >= 1 ? 0.3f : 0.55f), EASE_OUT);
  tween_to(&D.btnsA, c >= 2 ? 0 : 1, snap ? 0 : (c >= 2 ? 0.2f : 0.45f), EASE_OUT);
  tween_to(&D.btnsY, c >= 2 ? -22 : 0, snap ? 0 : (c >= 2 ? 0.3f : 0.55f), EASE_OUT);
  int deps = c >= 1;
  tween_to(&D.posterA, deps ? 0 : 1, snap ? 0 : (deps ? 0.22f : 0.5f), EASE_OUT);
  tween_to(&D.posterX, deps ? 30 : 0, snap ? 0 : (deps ? 0.3f : 0.6f), EASE_OUT);
  tween_to(&D.posterS, deps ? 0.97f : 1, snap ? 0 : (deps ? 0.3f : 0.6f), EASE_OUT);
}
static void bg_follow(void) {
  D.bgPending = 1;
  D.bgT = app_now() + (D.zone == 0 ? 0 : 0.32);
}
static void bg_apply(void) {
  D.bgPending = 0;
  if (live_page()) { /* (a channel's picture is its logo: a backdrop only when it has a wide one of its own) */
    const char *b = js_str(D.meta, "background", D.p.it.background);
    char bu[512];
    Item it = meta_item();
    if (!*b || !strcmp(b, it.logo) || !strcmp(b, it.poster))
      bg_set(NULL, 0, NULL);
    else if (strcmp(sb_bg_mid(&it, bu, sizeof bu), bg_current()))
      bg_set(bu, 0, NULL);
    return;
  }
  char u[512], alt[512];
  const char *src = D.bgKeep[0] ? D.bgKeep : NULL;
  if (!src) {
    Item it = meta_item();
    if (!it.background[0] && !it.poster[0])
      return;
    src = sb_bg_mid(&it, u, sizeof u);
    sb_poster_of(&it, alt, sizeof alt);
  } else
    alt[0] = 0;
  if (!src || !*src || !strcmp(src, bg_current()))
    return;
  bg_set(src, 0, alt);
}
/* the episode ring: appears in place with a pop, then glides between the cards */
static void ep_ring(void) {
  int on = D.zone == 2 && D.epIdx < D.neps;
  float x = D.epIdx * EP_W;
  if (on && !D.epRingOn) {
    tween_set(&D.epRingX, x);
    timer_start(&D.epRingPop, 0.32f);
  } else if (on && D.epRingX.to != x) {
    static double last;
    int pop = focus_pops(&last);
    tween_to(&D.epRingX, x, pop ? GLIDE_DUR : 0.14f, GLIDE_EASE);
    if (pop)
      timer_start(&D.epRingPop, 0.32f);
  } /* held: it glides, lit, with the focus */
  if (on != D.epRingOn) {
    D.epRingOn = on;
    tween_to(&D.epRingA, on ? 1 : 0, 0.2f, EASE_IN_OUT);
    if (on)
      tween_set(&D.epRingA, 1);
  }
}
static void paint(void) {
  if (!app_scroll_hold() ||
      D.col < 0) { /* (a desktop's hover: the page stays as it is; a key, the wheel or a click moves it) */
    collapse(D.zone == 2 ? 2 : D.zone == 1 ? 1 : 0, 0);
    if (D.zone == 2) {
      float x = (D.epIdx > 1 ? D.epIdx - 1 : 0) * EP_W;
      tween_to(&D.epsX, -x, 0.26f, EASE_OUT);
    }
  } /* the focused card sits second, the previous one stays in view */
  ep_ring();
  int pr = D.zone == 3;
  tween_to(&D.pRingA, pr ? 1 : 0, 0.16f, EASE_IN_OUT);
  if (pr && D.pRingA.v < 0.01f)
    tween_set(&D.pRingA, 1);
  bg_follow();
}
static void show_more(void) {
  if (!D.moreWait)
    return;
  D.moreWait = 0;
  timer_start(&D.moreIn, 0.42f);
}
static void logo_pick(void) {
  if (js_bool(D.meta, "locNoLogo", 0)) { /* TMDB has only another script's logo: the name is drawn */
    D.logoUrl[0] = 0;
    return;
  }
  const char *l = js_str(D.meta, "locLogo", NULL);
  if (!l || !*l)
    l = NULL;
  if (l && strcmp(D.logoUrl, l))
    snprintf(D.logoUrl, sizeof D.logoUrl, "%s", l);
  else if (!l && !D.logoUrl[0]) {
    const char *lg = js_str(D.meta, "logo", NULL);
    if (lg) {
      Item li;
      memset(&li, 0, sizeof li);
      snprintf(li.logo, sizeof li.logo, "%s", lg);
      sb_logo_of(&li, D.logoUrl, sizeof D.logoUrl); /* (a TMDB "original" logo: the 500 px one) */
    }
  }
}
static void render(void) {
  D.ver++;
  int hadPpl = D.nppl;
  make_btns();
  load_watched();
  ppl_build();
  facts_build();
  logo_pick();
  if (D.moreWait)
    show_more();
  else if (D.nppl && !hadPpl && !D.hadPpl)
    timer_start(&D.pplIn, 0.42f); /* credits that came late fade up on their own */
  D.hadPpl = D.nppl > 0;
  D.col = -1;
  if (is_series())
    build_seasons();
  int snap = app_now() - D.openAt < 3;
  if (is_series()) {
    const char *av = D.p.it.videoId[0] && strcmp(D.p.it.videoId, ID()) ? D.p.it.videoId : NULL;
    char tkVid[64] = "";
    if (!av && traktrows_available()) { /* CUSTOM_FORK: jump to Trakt's paused episode, or exact next_episode */
      char im[32];
      if (imdb_of(im, sizeof im)[0]) {
        if (traktrows_show_paused_video(im, tkVid, sizeof tkVid, NULL))
          av = tkVid;
        else if (traktrows_show_next_video(im, tkVid, sizeof tkVid))
          av = tkVid;
      }
    }
    if (!av) {
      cJSON *lib = lib_get(ID());
      const cJSON *st = js_obj(lib, "state");
      if (st && js_num(st, "timeOffset", 0) > 60000 && *js_str(st, "video_id", ""))
        av = js_str(st, "video_id", "");
    }
    if (!av)
      av = first_unwatched();
    char avb[80] = "";
    if (av)
      snprintf(avb, sizeof avb, "%s", av);
    av = avb[0] ? avb : NULL; /* av may point into the params cleared next */
    int oe = D.p.openStreams;
    D.p.openStreams = 0;
    D.p.it.videoId[0] = 0;
    /* landing on the episode list as the page opens: laid out that way from the first frame */
    /* the page opens on its words and buttons; the episode row already rests on where you left off (only a play
       request for an episode lands on the episodes, with its streams) */
    if (av) {
      char vid[80];
      snprintf(vid, sizeof vid, "%s", av);
      if (select_episode(vid, oe)) {
        tween_set(&D.epsX, -(D.epIdx > 1 ? D.epIdx - 1 : 0) * EP_W);
        if (oe && snap) {
          D.col = -1;
          collapse(2, 1);
        }
        paint();
        if (oe)
          detail_open_streams(vid);
        else if (D.p.openRate) {
          D.p.openRate = 0;
          detail_open_rate(TRAKT_SCOPE_SHOW, 0, 0);
        }
        return;
      }
    }
    paint();
    if (D.p.openRate) {
      D.p.openRate = 0;
      detail_open_rate(TRAKT_SCOPE_SHOW, 0, 0);
    }
  } else {
    char vid[80];
    snprintf(vid, sizeof vid, "%s", D.p.it.videoId);
    int oe = D.p.openStreams && D.p.reopenStreams;
    if (!vid[0])
      snprintf(vid, sizeof vid, "%s", film_vid());
    D.p.openStreams = 0;
    paint(); /* (Play is the way in, the best stream on or off) */
    if (oe)
      detail_open_streams(vid);
    else if (D.p.openRate) {
      D.p.openRate = 0;
      detail_open_rate(TRAKT_SCOPE_MOVIE, 0, 0);
    }
  }
}
/* the details as they come: held back while their translation is on its way (1.5 s at most) */
static void adopt(void) {
  if (D.meta)
    cJSON_Delete(D.meta);
  D.meta = D.pend;
  D.pend = NULL;
  D.locDone = 0;
  audiolang_prefetch(D.p.it.type, ID()); /* (Force original language: known before the streams are) */
  const TmdbLoc *L = tmdb_loc(D.p.it.type, ID(), 0);
  if (L) {
    tmdb_apply_meta(D.meta, L);
    D.locDone = 1;
  }
  render();
}
static void on_meta(cJSON *m, void *ud) {
  if ((unsigned)(uintptr_t)ud != D.gen || SCR != SCR_DETAIL)
    return;
  if (!m) {
    if (!D.meta && D.p.openStreams && D.p.reopenStreams && !is_series()) { /* a film's streams need no details */
      D.p.openStreams = 0;
      detail_open_streams(film_vid());
    } else if (!D.meta)
      toast(T("Could not load title"), 2000, NULL);
    return;
  }
  if (m == D.src && (D.meta || D.pend))
    return; /* the copy on the page is this one */
  D.src = m;
  if (D.pend)
    cJSON_Delete(D.pend);
  D.pend = cJSON_Duplicate(m, 1);
  if (tmdb_wait(&D.tw, D.p.it.type, ID(), 0, TMDB_WAIT_PAGE))
    adopt();
}
static void rating_ahead(const Rating *r, void *ud) {
  (void)r;
  (void)ud;
} /* (kept by the rating module for when the film starts) */
static void enter(const void *pp) {
  if (pp)
    D.p = *(const DetailParams *)pp;
  if (!strncmp(D.p.it.id, "tt", 2)) {
    parental_get(D.p.it.id, NULL, NULL);
    rating_get(D.p.it.type, D.p.it.id, rating_ahead, NULL);
    if (traktrows_available())
      traktrows_warm_list_membership(); /* CUSTOM_FORK: show checkmark on +Library when already in Trakt Watchlist/lists */
  } /* (the viewer notice's data, ahead of Play) */
  D.gen++;
  D.ver++;
  D.openAt = app_now();
  livepage_open(ID());
  board_live_settled(); /* (a switch in the player before this page is not its own) */
  D.hide = hide_now();
  D.zone = 0;
  D.btnIdx = 0;
  D.nbtn = 0;
  D.nppl = 0;
  D.pIdx = 0;
  D.nfacts = 0;
  D.hadPpl = 0;
  faces_cancel();
  if (D.meta)
    cJSON_Delete(D.meta);
  D.meta = NULL;
  if (D.pend)
    cJSON_Delete(D.pend);
  D.pend = NULL;
  free(D.watched);
  D.watched = NULL;
  memset(&D.tw, 0, sizeof D.tw);
  D.tgen = tmdb_generation();
  D.locDone = 0;
  for (int i = 0; i < D.nseasons; i++)
    free(D.seasons[i].eps);
  D.nseasons = 0;
  D.eps = NULL;
  D.neps = 0;
  D.sPending = 0;
  D.bgKeep[0] = 0;
  if (bg_current()[0]) { /* opened from a board showing this title: keep that exact picture */
    char u[512];
    sb_bg_mid(&D.p.it, u, sizeof u);
    if (!strcmp(u, bg_current()))
      snprintf(D.bgKeep, sizeof D.bgKeep, "%s", u);
  }
  {
    char pu[512], lu[512];
    sb_poster_of(&D.p.it, pu, sizeof pu);
    sb_logo_of(&D.p.it, lu, sizeof lu);
    accent_scope(ID(), pu, lu);
    snprintf(D.logoUrl, sizeof D.logoUrl, "%s", lu);
  }
  D.col = -1;
  tween_set(&D.lowerY, 0);
  tween_set(&D.moreA, 1);
  tween_set(&D.moreY, 0);
  tween_set(&D.btnsA, 1);
  tween_set(&D.btnsY, 0);
  tween_set(&D.posterA, 1);
  tween_set(&D.posterX, 0);
  tween_set(&D.posterS, 1);
  tween_set(&D.epsX, 0);
  qt_set(&D.seasonsX, 0);
  fpill_snap(&D.pill);
  D.epRingOn = 0;
  tween_set(&D.epRingA, 0);
  tween_set(&D.pRingA, 0);
  D.posterSeen = D.logoSeen = 0;
  TK.open = 0; /* CUSTOM_FORK */
  D.seenTraktVer = traktrows_watched_version();
  D.traktAutoJumped = 0;
  traktrows_warm_playback(); /* CUSTOM_FORK: ensure Trakt playback & watched episodes are warm */
  if (traktrows_available() && !strcmp(D.p.it.type, "series")) {
    char im[32];
    if (imdb_of(im, sizeof im)[0])
      traktrows_fetch_show_progress(im); /* CUSTOM_FORK: fetch exact live Trakt watched seasons + next_episode */
  }
  if (D.p.it.progress > 0.01f && D.p.it.progress < 0.96f && traktrows_available()) {
    /* CUSTOM_FORK: carry exact Trakt CW card timestamp straight to Details & Player */
    const char *v = D.p.it.videoId[0] ? D.p.it.videoId : ID();
    traktrows_remember_playback(ID(), D.p.it.type, v, D.p.it.progress * 100.0f, 1);
  }
  D.posterLate = D.logoLate = 0;
  D.posterPh = 0;
  D.moreWait = 0;
  D.moreIn.on = 0;
  D.pplIn.on = 0;
  D.facesShown = 0;
  D.faceIn.on = 0;
  cJSON *mm = sb_meta_cached(D.p.it.type, ID());
  D.src = mm;
  if (mm) {
    D.pend = cJSON_Duplicate(mm, 1);
    adopt();
  } else {
    D.moreWait = !D.p.it.description[0];
    D.moreUntil = app_now() + 0.7; /* the card's words come in with the page (one motion); without them the synopsis
                                      waits for the details (0.7 s at most) */
    make_btns();
    if (!live_page() && !D.bgKeep[0] && (D.p.it.background[0] || D.p.it.poster[0])) {
      char u[512], a[512];
      bg_set(sb_bg_mid(&D.p.it, u, sizeof u), 0, sb_poster_of(&D.p.it, a, sizeof a));
    }
    paint();
  }
  sb_meta(D.p.it.type, ID(), on_meta, (void *)(uintptr_t)D.gen);
}
static void leave(void) {
  trakt_menu_close(); /* CUSTOM_FORK */
  streams_close(1);
  faces_cancel();
}
static void ep_label(const char *vid, char *out, size_t cap) {
  if (!is_series()) {
    char rt[32] = "";
    int mn = sb_runtime_min(js_str(D.meta, "runtime", ""));
    if (mn)
      sb_fmt_runtime(mn, rt, sizeof rt);
    const char *y = js_str(D.meta, "releaseInfo", js_str(D.meta, "year", ""));
    snprintf(out, cap, "%s%s%s", y, *y && *rt ? "  " : "", rt);
    return;
  }
  long se, ep;
  out[0] = 0;
  int kind = epid_read(vid, &se, &ep);
  if (kind == EPID_ANIME)
    snprintf(out, cap, "E%ld", ep); /* (its season 1 is only for the services: the card and the player say "E5") */
  else if (kind)
    snprintf(out, cap, "S%ld · E%ld", se, ep);
  for (int i = 0; i < D.neps; i++)
    if (!strcmp(js_str(D.eps[i], "id", ""), vid)) {
      const char *n = js_str(D.eps[i], "name", js_str(D.eps[i], "title", ""));
      if (*n) {
        size_t l = strlen(out);
        snprintf(out + l, cap - l, "%s%s", l ? "  ·  " : "", n);
      }
      break;
    }
}
void detail_open_streams(const char *vid) {
  if (revpanel_page_k() > 0)
    revpanel_page_close(); /* (the reviews risen: they let down first, the list is the page's) */
  char lbl[400];
  ep_label(vid, lbl, sizeof lbl);
  streams_show(D.p.it.type, ID(), vid, mname(), lbl);
}
static const Item *focused(void) {
  if (D.zone == Z_LIVE)
    return livepage_focused();
  if (D.zone != 2 || D.epIdx >= D.neps)
    return NULL;
  const cJSON *v = D.eps[D.epIdx];
  Item *it = &D.focusedEp;
  *it = meta_item();
  snprintf(it->videoId, sizeof it->videoId, "%s", js_str(v, "id", ""));
  snprintf(it->epName, sizeof it->epName, "%s", js_str(v, "name", js_str(v, "title", "")));
  it->ep = 1;
  it->cw = 0; /* (its kind stays the title's: an anime's episode is asked as one) */
  return it;
}
static void not_aired(const char *vid);
static void open_ep(const Item *it) { /* a short OK on an episode (the app's press path): as the key does */
  if (D.zone == Z_LIVE) { /* (another channel) */
    livelist_open(it);
    return;
  }
  for (int i = 0; i < D.neps; i++)
    if (!strcmp(js_str(D.eps[i], "id", ""), it->videoId) && unreleased(D.eps[i])) {
      not_aired(it->videoId);
      return;
    }
  if (best_on())
    play_best_vid(it->videoId);
  else
    detail_open_streams(it->videoId);
}
static void nudge_btn(int k) {
  nudge_start(&D.nudge, k);
}
/* OK on an episode that has not aired: its streams open as usual, and where they would say none was found, the first
   time ever one light line (how many still come before it, its date, or that nobody knows yet); after that, just its
   date */
static void not_aired(const char *vid) {
  const cJSON *v = D.eps[D.epIdx];
  char d[64];
  rel_date(v, d, sizeof d);
  int ahead = 0;
  for (int i = 0; i < D.epIdx; i++)
    if (unreleased(D.eps[i]))
      ahead++;
  char m[200];
  char n[12];
  snprintf(n, sizeof n, "%d", ahead);
  if (strcmp(store_get("eggUnaired", ""), "1")) {
    store_set("eggUnaired", "1");
    if (ahead >= 2)
      snprintf(m, sizeof m, "%s", T1("Easy there. {n} episodes still have to air before this one.", "n", n));
    else if (d[0])
      snprintf(m, sizeof m, "%s", T1("This one airs on {d}. We checked twice.", "d", d));
    else
      snprintf(m, sizeof m, "%s", T("Not even the writers know when this one airs."));
  } else if (d[0])
    snprintf(m, sizeof m, "%s", T1("Expected air date: {d}", "d", d));
  else
    snprintf(m, sizeof m, "%s", T("Air date to be announced."));
  detail_open_streams(vid);
  streams_empty_note(m); /* the list opens as usual; if nothing is there, these words take its place */
}
static int key_in(int k);
int detail_page_btn_key(int k) {
  if (k != K_LEFT && k != K_RIGHT && k != K_OK)
    return 0;
  D.zone = 0;
  return key_in(k);
}
static int key_in(int k) {
  if (D.zone == Z_LIVE) {
    int r = livepage_key(k);
    if (r < 0) {
      D.zone = 0;
      paint();
    }
    return r != 0;
  }
  if (D.zone == 0 && live_page() && k == K_DOWN) {
    if (livepage_enter()) {
      D.zone = Z_LIVE;
      paint();
    } else
      nudge_btn(k);
    return 1;
  }
  if (live_page() && (k == K_PLAY || k == K_PLAYPAUSE)) {
    play_best();
    return 1;
  }
  if (D.zone == 0) {
    int b0 = D.btnIdx;
    if (k == K_RIGHT)
      D.btnIdx = D.btnIdx + 1 < D.nbtn ? D.btnIdx + 1 : D.btnIdx;
    else if (k == K_LEFT)
      D.btnIdx = D.btnIdx > 0 ? D.btnIdx - 1 : 0;
    else if (k == K_UP) {
      if (D.nppl) {
        D.zone = 3;
        D.pRingEnter = 1;
        timer_start(&D.pRingPop, 0.2f);
        paint();
        return 1;
      }
      topnav_focus();
      return 1;
    } /* Up: the people, then the top tabs */
    else if (k == K_OK) {
      if (D.btnIdx < D.nbtn && D.btn[D.btnIdx].kind == B_PLAY && (best_on() || is_live())) {
        if (!D.playHold) {
          D.playHold = 1;
          D.holdSwell = 0;
          D.playHoldAt = app_now();
        }
      } /* Play: a tap plays, a hold opens all the streams (on release or when full) */
      else {
        fpill_press(&D.pill);
        if (D.btnIdx < D.nbtn)
          btn_act(D.btn[D.btnIdx].kind);
      }
    } else if (k == K_DOWN) {
      if (is_series()) {
        if (D.nseasons)
          D.zone = 1;
        else
          nudge_btn(K_DOWN);
      } else {
        char im[32];
        if (imdb_of(im, sizeof im)[0]) {
          Item it = meta_item();
          sound_focus();
          D.pageZone = 0;
          revpanel_show_page(&it);
        } else
          nudge_btn(K_DOWN);
        return 1;
      }
    } /* (best stream on: Play holds the streams, Down brings the reviews up) */ /* film: Down re-opens the streams
                                                                                    sheet */
    else if (k == K_BACK)
      return 0;
    if ((k == K_LEFT || k == K_RIGHT) && D.btnIdx == b0)
      nudge_btn(k);
    paint();
    return 1;
  }
  if (D.zone == 3) {
    int p0 = D.pIdx;
    if (k == K_RIGHT)
      D.pIdx = D.pIdx + 1 < D.nppl ? D.pIdx + 1 : D.pIdx;
    else if (k == K_LEFT)
      D.pIdx = D.pIdx > 0 ? D.pIdx - 1 : 0;
    else if (k == K_DOWN)
      D.zone = 0;
    else if (k == K_UP) {
      topnav_focus();
      return 1;
    } else if (k == K_OK) {
      ppl_open();
      return 1;
    } else if (k == K_BACK)
      return 0;
    if ((k == K_LEFT || k == K_RIGHT) && D.pIdx == p0)
      nudge_start(&D.nudge, k); /* (a move: the ring travels, swelling a little on the way: drawn from its glide) */
    paint();
    return 1;
  }
  if (D.zone == 1) {
    if (k == K_RIGHT) {
      if (D.seasonIdx < D.nseasons - 1) {
        D.seasonIdx++;
        queue_season();
      } else
        nudge_start(&D.nudge, k);
    } else if (k == K_LEFT) {
      if (D.seasonIdx > 0) {
        D.seasonIdx--;
        queue_season();
      } else
        nudge_start(&D.nudge, k);
    } else if (k == K_UP) {
      flush_season();
      D.zone = 0;
    } else if (k == K_DOWN) {
      flush_season();
      if (D.neps)
        D.zone = 2;
      else
        nudge_start(&D.nudge, K_DOWN);
    } else if (k == K_OK) {
      flush_season();
      char im[32];
      if (traktrows_available() && D.seasonIdx < D.nseasons && D.seasons[D.seasonIdx].n > 0 && imdb_of(im, sizeof im)[0]) {
        /* CUSTOM_FORK: Tap OK jumps to episodes; Hold OK opens Trakt rating for this Season! */
        if (!D.seaHold) {
          D.seaHold = 1;
          D.seaSwell = 0;
          D.seaHoldAt = app_now();
          D.seaK = 0;
        }
      } else if (D.neps)
        D.zone = 2;
    } else if ((k == K_YELLOW || k == K_BLUE) && D.seasonIdx < D.nseasons && D.seasons[D.seasonIdx].n > 0) {
      char im[32];
      if (traktrows_available() && imdb_of(im, sizeof im)[0]) {
        flush_season();
        detail_open_rate(TRAKT_SCOPE_SEASON, D.seasons[D.seasonIdx].n, 0);
        return 1;
      }
    } else if (k == K_BACK)
      return 0;
    paint();
    return 1;
  }
  int e0 = D.epIdx;
  if (k == K_RIGHT)
    D.epIdx = D.epIdx + 1 < D.neps ? D.epIdx + 1 : D.epIdx;
  else if (k == K_LEFT)
    D.epIdx = D.epIdx > 0 ? D.epIdx - 1 : 0;
  else if (k == K_UP)
    D.zone = 1;
  else if (k == K_OK) {
    if (D.epIdx < D.neps) {
      const char *v = js_str(D.eps[D.epIdx], "id", "");
      if (unreleased(D.eps[D.epIdx])) {
        not_aired(v);
        return 1;
      }
      if (best_on()) {
        if (!D.epHold) {
          D.epHold = 1;
          D.epSwell = 0;
          D.epHoldAt = app_now();
          snprintf(D.epVid, sizeof D.epVid, "%s", v);
        }
      } else
        detail_open_streams(v);
      return 1;
    }
  } /* best stream on: a tap plays it, a hold opens its streams */
  else if ((k == K_YELLOW || k == K_BLUE) && D.epIdx < D.neps) {
    const cJSON *ev = D.eps[D.epIdx];
    if (ev) {
      sound_play(SND_TOGGLE);
      int next = !ep_watched(ev);
      set_single_ep_watched(ev, next);
      toast(T(next ? "Marked as watched" : "Marked as unwatched"), 1800, NULL);
    }
    return 1;
  } /* the yellow or blue key: this episode watched, or not */
  else if (k == K_DOWN && D.epIdx < D.neps) {
    char im[32];
    if (imdb_of(im, sizeof im)[0]) {
      const Item *fi = focused();
      if (fi) {
        Item it = *fi;
        sound_focus();
        D.pageZone = 2;
        revpanel_show_page(&it);
        return 1;
      }
    }
  } /* Down: this episode's reviews, risen into the page as a film's */
  else if (k == K_BACK) {
    D.zone = 1;
    paint();
    return 1;
  }
  if (((k == K_LEFT || k == K_RIGHT) && D.epIdx == e0) || k == K_DOWN)
    nudge_start(&D.nudge, k);
  paint();
  return 1;
}
static void tick(float dt) {
  if (TK.open) { /* CUSTOM_FORK: Disney damped spring physics + starlight glints */
    tk_spring_step(&TK.openSp, dt, 260.0f, 24.0f);
    tk_spring_step(&TK.ratingSp, dt, 260.0f, 24.0f);
    for (int i = 0; i < 5; i++) {
      tk_spring_step(&TK.starSc[i], dt, 340.0f, 15.0f);
      tk_spring_step(&TK.starY[i], dt, 300.0f, 16.0f);
    }
    tween_tick(&TK.verdictA, dt);
    for (int j = 0; j < TK_MAX_SPARKS; j++)
      if (TK.sparks[j].life > 0)
        TK.sparks[j].life -= dt;
    if (TK.creating)
      osk_tick(&TK.osk, dt);
  }
  /* CUSTOM_FORK: when live Trakt show progress arrives, immediately refresh watched checkmarks, progress bars & focus exact season/episode! */
  if (D.meta && traktrows_available() && D.seenTraktVer != traktrows_watched_version()) {
    D.seenTraktVer = traktrows_watched_version();
    load_watched();
    make_btns();
    if (is_series() && !D.traktAutoJumped && D.zone == 0) {
      char im[32], tkVid[64] = "";
      const char *av = NULL;
      if (imdb_of(im, sizeof im)[0]) {
        if (traktrows_show_paused_video(im, tkVid, sizeof tkVid, NULL))
          av = tkVid;
        else if (traktrows_show_next_video(im, tkVid, sizeof tkVid))
          av = tkVid;
      }
      if (!av)
        av = first_unwatched();
      if (av && select_episode(av, 0)) {
        D.traktAutoJumped = 1;
        tween_set(&D.epsX, -(D.epIdx > 1 ? D.epIdx - 1 : 0) * EP_W);
        paint();
      }
    }
  }
  if (live_page()) {
    Item it;
    if (!player_open() && board_live_moved(ID(), &it)) { /* back from Channel + / -: the page of the channel left on */
      DetailParams p;
      memset(&p, 0, sizeof p);
      p.it = it;
      enter(&p);
    }
    it = meta_item();
    livepage_tick(&it, D.zone == Z_LIVE, dt);
    if (D.zone == Z_LIVE && !livepage_in())
      D.zone = 0;
  }
  if (D.meta && (rsLib != lib_version() || rsEp != D.epIdx || rsW != SB_W || rsGen != i18n_gen()))
    make_btns(); /* a place to resume from came or went (back from playing, another episode): the restart button */
  nudge_tick(&D.nudge, dt);
  fpill_tick(&D.pill, dt);
  faces_tick();
  tween_tick(&D.lowerY, dt);
  tween_tick(&D.moreA, dt);
  tween_tick(&D.moreY, dt);
  tween_tick(&D.btnsA, dt);
  tween_tick(&D.btnsY, dt);
  timer_tick(&D.pRingPop, dt);
  tween_tick(&D.pRingA, dt);
  tween_tick(&D.pRingX, dt);
  if (D.zone != 3)
    D.pRingOn = 0;
  for (int i = 0; i < D.nppl; i++) {
    Person *p = &D.ppl[i];
    tween_tick(&p->a, dt);
    float f = D.zone == 3 && i == D.pIdx ? 1.f : 0.f;
    if (p->f.to != f)
      tween_to(&p->f, f, GLIDE_DUR, GLIDE_EASE);
    tween_tick(&p->f, dt);
  }
  tween_tick(&D.posterA, dt);
  tween_tick(&D.posterX, dt);
  tween_tick(&D.posterS, dt);
  tween_tick(&D.epsX, dt);
  qt_tick(&D.seasonsX, dt);
  fpill_tick(&D.sPill, dt);
  timer_tick(&D.epsIn, dt);
  tween_tick(&D.epRingX, dt);
  tween_tick(&D.epRingA, dt);
  timer_tick(&D.epRingPop, dt);
  timer_tick(&D.moreIn, dt);
  timer_tick(&D.pplIn, dt);
  timer_tick(&D.faceIn, dt);
  timer_tick(&D.posterIn, dt);
  timer_tick(&D.logoIn, dt);
  if (D.moreWait && app_now() >= D.moreUntil)
    show_more();
  /* the buttons: round, the focused one opens into a pill with its name and the others slide aside */
  {
    int pg = revpanel_page_k() > 0;
    if (D.wasPage && !pg && D.zone != D.pageZone) {
      D.zone = D.pageZone;
      paint();
    }
    D.wasPage = pg;
  } /* (let down: the focus back where Down was pressed) */
  /* CUSTOM_FORK: Season pill held: 0.2s tap jumps to episodes; hold opens Trakt Season Rating */
  if (D.seaHold) {
    float k = (float)((app_now() - D.seaHoldAt - 0.2) / 0.55);
    k = k < 0 ? 0 : k > 1 ? 1 : k;
    D.seaK = k;
    if (k > 0 && !D.seaSwell) {
      D.seaSwell = 1;
      sound_play(SND_HOLD);
    }
    if (D.zone != 1 || D.seasonIdx >= D.nseasons || D.seasons[D.seasonIdx].n <= 0) {
      D.seaHold = 0;
      D.seaK = 0;
    } else if (!app_ok_down()) {
      D.seaHold = 0;
      D.seaK = 0;
      if (k < 0.35f && D.neps) {
        D.zone = 2;
        paint();
      }
    } else if (k >= 1) {
      D.seaHold = 0;
      D.seaK = 0;
      detail_open_rate(TRAKT_SCOPE_SEASON, D.seasons[D.seasonIdx].n, 0);
    }
  }
  /* an episode held: as Play, its line running round it */
  if (D.epHold) {
    float k = (float)((app_now() - D.epHoldAt - 0.2) / 0.6);
    k = k < 0 ? 0 : k > 1 ? 1 : k;
    D.epK = k;
    if (k > 0 && !D.epSwell) {
      D.epSwell = 1;
      sound_play(SND_HOLD);
    }
    if (D.zone != 2 || D.epIdx >= D.neps || strcmp(js_str(D.eps[D.epIdx], "id", ""), D.epVid)) {
      D.epHold = 0;
      D.epK = 0;
    } else if (!app_ok_down()) {
      D.epHold = 0;
      D.epK = 0;
      if (k < 0.35f)
        play_best_vid(D.epVid);
    } else if (k >= 1) {
      D.epHold = 0;
      D.epK = 0;
      detail_open_streams(D.epVid);
    }
  }
  /* Play held: 0.2 s is still a tap, then its pill fills over 0.6 s and grows into "Hold for streams"; full, the list
   * opens */
  if (D.playHold) {
    float k = (float)((app_now() - D.playHoldAt - 0.2) / 0.6);
    k = k < 0 ? 0 : k > 1 ? 1 : k;
    if (k > 0 && !D.holdSwell) {
      D.holdSwell = 1;
      sound_play(SND_HOLD);
    }
    if (D.zone != 0 || D.btnIdx >= D.nbtn || D.btn[D.btnIdx].kind != B_PLAY)
      D.playHold = 0;
    else if (!app_ok_down()) {
      D.playHold = 0;
      if (k < 0.35f) {
        fpill_press(&D.pill);
        play_best();
      }
    } /* let go early: Play; past a third: let go, nothing */
    else if (k >= 1) {
      char vid[80];
      D.playHold = 0;
      fpill_press(&D.pill);
      if (play_target(vid, sizeof vid))
        detail_open_streams(vid);
    }
    tween_set(&D.hk, k);
  } else {
    tween_to(&D.hk, 0, 0.22f, EASE_IN_OUT);
    tween_tick(&D.hk, dt);
  }
  tween_to(&D.lblA, D.playHold && app_now() - D.playHoldAt > 0.2 ? 1 : 0, 0.1f, EASE_IN_OUT);
  tween_tick(&D.lblA, dt); /* the words the moment the hold is one */
  {
    double now = app_now();
    float x = 0, fx = 0, fw = BD;
    int fi = D.zone == 0 || revpanel_page_btns()
                 ? D.btnIdx
                 : -1; /* (the reviews risen: it keeps its place, only dimmed while the reviews hold the focus) */
    dc_check();
    for (int i = 0; i < D.nbtn; i++) {
      Btn *b = &D.btn[i];
      int f = i == fi;
      if (f != b->f) {
        b->f = f;
        b->fAt = now;
      }
      float lw = DC.btnW[b->kind];
      {
        const char *l_, *i_;
        float w_;
        if (b->kind == B_EYE && eye_ep(&l_, &i_, &w_))
          lw = w_;
      }
      if (b->kind == B_PLAY && D.lblA.v > 0)
        lw += (hold_w() - lw) * D.lblA.v;
      float w = f ? BD + lw + 26 : BD;
      qt_to(&b->x, x, 0.3f);
      qt_tick(&b->x, dt);
      if (f) {
        fx = x;
        fw = w;
      }
      x += w + BG;
      if (f && now - b->fAt >= 0.06)
        tween_to(&b->la, 1, 0.18f, EASE_IN_OUT);
      else if (!f)
        tween_to(&b->la, 0, 0.18f, EASE_IN_OUT); /* the name: after a beat, quicker away */
      tween_to(&b->fb, f ? 1 : 0, 0.2f, EASE_IN_OUT);
      tween_tick(&b->la, dt);
      tween_tick(&b->fb, dt);
    }
    if (fi >= 0)
      fpill_to(&D.pill, fx, 0, fw, BD, GLIDE_DUR);
    else
      fpill_hide(&D.pill);
  }
  if (D.pend && tmdb_wait(&D.tw, D.p.it.type, ID(), 0, TMDB_WAIT_PAGE))
    adopt();
  /* a translation that came late: applied in place (the details, the logo, the episodes' names) */
  if (D.meta && !D.locDone) {
    int st = tmdb_state(D.p.it.type, ID(), 0);
    const TmdbLoc *L = st == TMDB_READY ? tmdb_loc(D.p.it.type, ID(), 0) : NULL;
    if (L) {
      tmdb_apply_meta(D.meta, L);
      D.locDone = 1;
      D.ver++;
      logo_pick();
      make_btns();
      D.col = -1;
      paint();
    } else if (st == TMDB_NONE || st == TMDB_OFF)
      D.locDone = 1;
  }
  if (tmdb_generation() != D.tgen) {
    D.tgen = tmdb_generation();
    cJSON *mm = sb_meta_cached(D.p.it.type, ID());
    if (mm && D.meta) {
      D.src = mm;
      if (D.pend)
        cJSON_Delete(D.pend);
      D.pend = cJSON_Duplicate(mm, 1);
      adopt();
    }
  } /* a key added or removed: the details again */
  if (D.sPending && app_now() >= D.sT) {
    D.sPending = 0;
    build_eps();
    paint();
  }
  if (D.bgPending && app_now() >= D.bgT)
    bg_apply();
  {
    int rk = D.zone == 2 ? D.seasonIdx * 10000 + D.epIdx + 1 : 0;
    if (rk != D.epRestKey) {
      D.epRestKey = rk;
      D.epRestAt = app_now();
    }
  }
}
/* ---- drawing ---- */
static void ptr_off(void) {
  topnav_leave();
}
static void ppl_focus(int i, int b) {
  (void)b;
  ptr_off();
  if (D.col >= 1)
    return;
  if (D.zone != 3 || D.pIdx != i) {
    flush_season();
    if (D.zone != 3) {
      D.pRingEnter = 1;
      timer_start(&D.pRingPop, 0.2f);
    }
    D.zone = 3;
    D.pIdx = i;
    paint();
  }
}
static void btn_focus(int i, int b) {
  (void)b;
  ptr_off();
  if (D.col >= 2)
    return;
  if (D.zone != 0 || D.btnIdx != i) {
    flush_season();
    D.btnIdx = i;
    D.zone = 0;
    paint();
  }
}
static void season_focus(int i, int b) {
  (void)b;
  ptr_off();
  if (D.zone != 1 || D.seasonIdx != i) {
    D.zone = 1;
    paint();
  }
  (void)i;
}
static void season_act(int i, int b) {
  (void)b;
  ptr_off();
  D.zone = 1;
  if (i != D.seasonIdx) {
    flush_season();
    D.seasonIdx = i;
    build_eps();
  }
  paint();
}
static void ep_focus(int i, int b) {
  (void)b;
  ptr_off();
  if (D.zone != 2 || D.epIdx != i) {
    D.zone = 2;
    D.epIdx = i;
    paint();
  }
}
static float bx_of(int i, int rtl, float lx) {
  return rtl ? lx - D.btn[i].x.v - BD : lx + D.btn[i].x.v;
}
static void draw_btns(float lx, int rtl) {
  float nx = nudge_x(&D.nudge) * (D.zone == 0), ny = nudge_y(&D.nudge) * (D.zone == 0);
  /* the accent pill under the focused button (mirrored for right-to-left) */
  tween_to(&D.pgDim, revpanel_page_k() > 0 && !revpanel_page_btns() ? 1 : 0, 0.2f, EASE_IN_OUT);
  tween_tick(&D.pgDim, app_dt()); /* down in the reviews: the pill stays, dimmed */
  if (D.pgDim.v > 0.001f)
    gfx_opacity_push(1 - 0.6f * D.pgDim.v);
  if (D.pill.a.v > 0.001f) {
    float px = rtl ? lx - D.pill.x.v - D.pill.w.v : lx + D.pill.x.v;
    gfx_offset_push(px - D.pill.x.v + nx, ny);
    fpill_draw(&D.pill, -1, 0.96f);
    gfx_offset_pop();
    float hk = D.hk.v;
    if (hk > 0.001f && D.zone == 0) {
      float pw = D.pill.w.v, sw = pw * hk;
      gfx_clip_push(rtl ? px + nx + pw - sw : px + nx, ny, sw, BD);
      gfx_rrect(px + nx, ny, pw, BD, BD / 2, WHITE_A(70));
      gfx_clip_pop();
    }
  } /* (the hold filling it from the start: the pill's own shape, uncovered as it goes) */
  if (D.pgDim.v > 0.001f)
    gfx_opacity_pop();
  dc_check();
  for (int i = 0; i < D.nbtn; i++) {
    const Btn *b = &D.btn[i];
    const char *lbl = DC.btnLbl[b->kind], *icon = DC.btnIcon[b->kind];
    float x = bx_of(i, rtl, lx), fo = b->f ? nx : 0, fy = b->f ? ny : 0, lw = DC.btnW[b->kind];
    if (b->kind == B_EYE) {
      float w_;
      if (eye_ep(&lbl, &icon, &w_))
        lw = w_;
    } /* (an episode's reviews: its own Watched) */
    if (D.col < 2) {
      float hw = b->f ? BD + lw + 26 : BD;
      hit_add(rtl ? x + BD - hw : x, 0, hw, BD, btn_focus, NULL, i, 0);
    }
    int eyeOn = DC.wNow;
    {
      Item ep;
      if (b->kind == B_EYE && revpanel_page_episode(&ep))
        eyeOn = traktrows_effective_ep_watched(&ep, lib_is_marked_watched(&ep));
    }
    uint32_t base = b->kind == B_PLAY ? acc_a(0.55f) : (b->kind == B_EYE && eyeOn) ? acc_a(0.4f) : WHITE_A(46);
    if (b->fb.v < 0.999f)
      gfx_circle(x + BD / 2 + fo, BD / 2 + fy, BD / 2,
                 col_alpha(base, 1 - b->fb.v)); /* its own glass; the pill shows through once focused */
    uint32_t fg = b->f ? ACC_FG : WHITE_A(255);
    icon_draw(icon, rtl ? x + BD - 21 - 34 + fo : x + 21 + fo, 21 + fy, 34, fg);
    if (b->la.v > 0.001f) {
      float hk = b->kind == B_PLAY ? D.lblA.v : 0;
      gfx_opacity_push(b->la.v * (1 - hk));
      text_draw(lbl, rtl ? x + BD - 66 + fo : x + 66 + fo, (BD - text_line_height(26)) / 2 + fy, 26, 600, fg, 0, 0,
                rtl ? ALIGN_RIGHT : ALIGN_LEFT);
      gfx_opacity_pop();
      if (hk > 0.001f) {
        gfx_opacity_push(b->la.v * hk);
        text_draw(T(HOLD_STREAMS), rtl ? x + BD - 66 + fo : x + 66 + fo, (BD - text_line_height(26)) / 2 + fy, 26, 600,
                  fg, 0, 0, rtl ? ALIGN_RIGHT : ALIGN_LEFT);
        gfx_opacity_pop();
      }
    }
  }
  if (D.zone == 0 && (revpanel_page_k() <= 0 || revpanel_page_btns()) && D.btnIdx >= 0 && D.btnIdx < D.nbtn)
    a11y_focus(DC.btnLbl[D.btn[D.btnIdx].kind]); /* (the screen reader) */
  /* resting on Play with the best stream on: how to reach every stream, after the row */
  {
    int on = D.zone == 0 && (revpanel_page_k() <= 0 || revpanel_page_btns()) && D.btnIdx < D.nbtn &&
             D.btn[D.btnIdx].kind == B_PLAY && (best_on() || is_live()) && !iptv_is_id(ID()) && !D.playHold &&
             D.hk.v < 0.01f && app_now() - D.btn[D.btnIdx].fAt > 1.2;
    tween_to(&D.hintA, on ? 1 : 0, on ? 0.4f : 0.2f, EASE_IN_OUT);
    tween_tick(&D.hintA, app_dt()); /* in slowly, away quickly, never cut */
    if (D.hintA.v > 0.002f) {
      const Btn *lb = &D.btn[D.nbtn - 1];
      float end = lb->x.v + (lb->f ? BD + DC.btnW[lb->kind] + 26 : BD) + 28;
      gfx_opacity_push(D.hintA.v);
      gfx_offset_push((rtl ? 1 : -1) * 10 * (1 - D.hintA.v), 0);
      key_hint(rtl ? lx - end : lx + end, BD / 2, SB_WINDOWED ? K_NONE : K_OK, T(HOLD_STREAMS), WHITE_A(170), rtl);
      gfx_offset_pop();
      gfx_opacity_pop();
    }
  }
}
/* a film's page: Down for its reviews, at the foot in the middle (where the streams' peek was): a soft shade, the
   word spaced out, a thin chevron breathing downwards under it */
static void film_hint(void) {
  if (D.zone != D.zoneWas) {
    D.zoneWas = D.zone;
    D.zone0At = app_now();
  }
  char im[32];
  int on = !is_series() && D.zone == 0 && revpanel_page_k() <= 0 && !D.playHold && D.hk.v < 0.01f && !streams_open() &&
           app_now() - D.zone0At > 1.0 && imdb_of(im, sizeof im)[0];
  tween_to(&D.revHintA, on ? 1 : 0, on ? 0.5f : 0.2f, EASE_IN_OUT);
  tween_tick(&D.revHintA, app_dt());
  float a = D.revHintA.v;
  if (a <= 0.002f)
    return;
  static char tx[64];
  static unsigned lg;
  if (lg != i18n_gen() || !tx[0]) {
    lg = i18n_gen();
    snprintf(tx, sizeof tx, "%s", T("Reviews"));
    text_upper(tx, sizeof tx);
  }
  float t = (float)app_now(), b = 0.5f - 0.5f * cosf(t * 6.2832f / 1.6f), cx = SB_W / 2, y = SB_H - 112 + 10 * (1 - a);
  gfx_opacity_push(a);
  gfx_rrect_v(0, SB_H - 220, SB_W, 220, 0, BLACK_A(0), BLACK_A(150)); /* the foot darkened a little, for the words */
  text_draw(tx, cx, y, 20, 700, WHITE_A(225), 3.2f, 0, ALIGN_CENTER);
  float cy = y + text_line_height(20) + 12 + 6 * b;
  uint32_t c = WHITE_A((int)(150 + 105 * b)); /* the chevron: two strokes, down a little and brighter on each breath */
  for (int k = 0; k < 2; k++) {
    float s0 = k ? 1 : -1;
    for (int d = 0; d <= 10; d++) {
      float f = d / 10.0f;
      gfx_circle(cx + s0 * 14 * (1 - f), cy + 9 * f, 1.6f, c);
    }
  }
  gfx_opacity_pop();
}
/* CUSTOM_FORK: Subtle frosted-glass white star badge for Trakt-rated covers & episodes */
static void draw_trakt_star_pill(float x, float y, int rt) {
  if (rt < 1 || rt > 10)
    return;
  char sb[12];
  if (rt % 2 == 0)
    snprintf(sb, sizeof sb, "%d", rt / 2);
  else
    snprintf(sb, sizeof sb, "%.1f", (float)rt * 0.5f);
  float tw = text_width(sb, 16, 700, 0);
  float bw = 10.0f + 14.0f + 5.0f + tw + 11.0f, bh = 30.0f;
  gfx_shadow(x, y + 3.0f, bw, bh, bh * 0.5f, 10.0f, BLACK_A(115));
  gfx_rrect(x, y, bw, bh, bh * 0.5f, RGBA(11, 12, 18, 188));
  gfx_ring(x, y, bw, bh, bh * 0.5f, 1.0f, WHITE_A(56));
  icon_draw("lt_star", x + 10.0f, y + (bh - 14.0f) * 0.5f, 14.0f, WHITE_A(255));
  text_draw(sb, x + 10.0f + 14.0f + 5.0f, y + (bh - text_line_height(16)) * 0.5f, 16, 700, WHITE_A(248), 0, 0,
            ALIGN_LEFT);
}

static void draw_ep(int i, float x, float y, int ovMax) {
  const EpRec *r = ep_rec(i);
  if (!r)
    return;
  int unrel = r->unrel, w = r->w;
  const char *src = r->src;
  float TW = 589, TH = 331;
  /* stills cut to the card with their corners once (the plain image program draws them) */
  GLuint t = src[0] ? img_get_shaped(src, (int)TW, (int)TH, 18, 1) : 0;
  int fb = !src[0] || img_shaped_failed(src, (int)TW, (int)TH, 18, 1);
  if (ph_hold() && !fb)
    t = 0;
  float tf = t ? gfx_tex_fade(t) : 0, shade = 1;
  if (fb && !t)
    ph_surface(x, y, TW, TH, 18);
  else {
    ph_picture(t, x, y, TW, TH, 18, WHITE_A(255));
    shade = tf;
  } /* waiting: the app's waiting look; the lower shade waits too */
  if (!t && fb) {
    const char *bu = DC.fb;
    GLuint bt = *bu ? img_get_shaped(bu, (int)TW, (int)TH, 18, 1) : 0;
    if (bt)
      gfx_image(bt, x, y, TW, TH, 0, WHITE_A(107), 0, 0, 1, 1);
  } /* the show's backdrop, dimmed */
  if (shade > 0.001f)
    gfx_rrect_v(x, y + TH * 0.55f, TW, TH * 0.45f, 0, BLACK_A(0), BLACK_A((int)(128 * shade)));
  if (unrel) {
    const char *tag = r->tag;
    /* the same dark glass as the episode hint: a small accent dot, then the words, readable on any still */
    float tw = r->tagW, th = 14 + text_line_height(22), tx = app_rtl() ? x + TW - 14 - tw : x + 14, ty0 = y + 14;
    gfx_shadow(tx, ty0 + 4, tw, th, th / 2, 18, BLACK_A(110));
    gfx_rrect(tx, ty0, tw, th, th / 2, RGBA(14, 12, 20, 178));
    gfx_rrect_v(tx, ty0, tw, th, th / 2, WHITE_A(26), WHITE_A(6));
    gfx_ring(tx, ty0, tw, th, th / 2, 1, WHITE_A(46));
    gfx_circle(tx + 22, ty0 + th / 2, 5, ACC2);
    text_draw(tag, tx + 36, ty0 + 7, 22, 600, WHITE_A(245), 0.2f, 0, ALIGN_LEFT);
  }
  if (w) {
    float bx = app_rtl() ? x + 12 : x + TW - 12 - 42;
    gfx_shadow(bx, y + 14, 42, 42, 21, 10, BLACK_A(140));
    gfx_circle(bx + 21, y + 12 + 21, 21, acc_a(0.96f));
    icon_draw("check", bx + 8, y + 12 + 8, 26, WHITE_A(255));
  } else if (r->res && D.resPct > 0.01f && D.resPct < 0.97f) {
    float bw = TW - 28, pw = bw * D.resPct;
    gfx_rrect(x + 14, y + TH - 13 - 6, bw, 6, 3, WHITE_A(61));
    gfx_rrect(app_rtl() ? x + 14 + bw - pw : x + 14, y + TH - 13 - 6, pw, 6, 3, ACC3);
  } /* inset and rounded */
  /* CUSTOM_FORK: Subtle white Trakt rating badge on rated episodes */
  if (traktrows_available() && i >= 0 && i < D.neps && D.eps[i]) {
    char im[32];
    if (imdb_of(im, sizeof im)[0]) {
      int es = (int)js_num(D.eps[i], "season", 0);
      int en = (int)js_num(D.eps[i], "episode", js_num(D.eps[i], "number", 0));
      int rt = (es > 0 && en > 0) ? traktrows_rating_of(im, TRAKT_SCOPE_EPISODE, es, en) : 0;
      if (rt > 0) {
        float sx = app_rtl() ? x + TW - 14.0f - 66.0f : x + 14.0f;
        float sy = y + (unrel ? 58.0f : 14.0f);
        draw_trakt_star_pill(sx, sy, rt);
      }
    }
  }
  const char *title = r->title;
  float ty = y + TH + 18;
  int al = app_rtl() ? ALIGN_RIGHT : ALIGN_LEFT;
  float tx = app_rtl() ? x + TW : x;
  text_draw(title, tx, ty, 31, 700, w ? ACC2 : WHITE_A(255), 0, TW, al);
  ty += text_line_height(31) + 5;
  const char *info = r->info;
  if (info[0]) {
    text_draw(info, tx, ty, 24, 600, WHITE_A(184), 0, TW, al);
    ty += text_line_height(24);
  }
  const char *ov = r->ov;
  if (*ov)
    text_draw_wrapped(ov, tx, ty + 8 + (34 - text_line_height(25)) / 2, TW, ovMax, 25, 400, WHITE_A(196), 0, al, 34);
}
/* best stream on, the focus resting 3 s on an episode: a small glass chip on its still says Down lists all its streams;
   it fades and rises in softly, then breathes very gently and a faint sheen crosses it now and then, for as long as it
   shows */
static void ep_hint(float x, float y, int rtl) {
  double t = app_now() - D.epRestAt - 1;
  if (t <= 0)
    return; /* (a second on it: Down shows its reviews) */
  float a = (float)(t / 0.5);
  a = a > 1 ? 1 : 1 - (1 - a) * (1 - a) * (1 - a);
  static char tx[2][96];
  static float tw[2];
  static unsigned lg;
  if (lg != i18n_gen() || !tx[0][0]) {
    lg = i18n_gen();
    snprintf(tx[0], sizeof tx[0], "%s", T("Episode reviews"));
    snprintf(tx[1], sizeof tx[1], "%s", T(HOLD_STREAMS));
    for (int i = 0; i < 2; i++)
      tw[i] = text_width(tx[i], 22, 600, 0.2f) + 30;
  } /* (the key is drawn on its own, moving) */
  /* best stream on: the two ways on, in turn every 3.5 s (OK held for its streams first, then Down for its reviews),
   * crossfading */
  float m = 0;
  if (best_on()) {
    float ph = (float)fmod(t, 7.0);
    m = ph < 3.15f ? 0 : ph < 3.5f ? (ph - 3.15f) / 0.35f : ph < 6.65f ? 1 : 1 - (ph - 6.65f) / 0.35f;
    m = m * m * (3 - 2 * m);
    m = 1 - m;
  } /* (Hold for streams first, then Episode reviews) */
  float h = 14 + text_line_height(22), w = tw[0] + (tw[1] - tw[0]) * m + 30, bx = rtl ? x + 16 : x + 589 - 16 - w,
        by = y + 331 - 30 - h + 6 * (1 - a);
  float br = 0.5f - 0.5f * cosf((float)(t * 6.2832 / 3.6)); /* the breath: 3.6 s, slow */
  gfx_opacity_push(a * (0.9f + 0.1f * br));
  gfx_shadow(bx, by + 4, w, h, h / 2, 18, BLACK_A(110));
  gfx_rrect(bx, by, w, h, h / 2, RGBA(14, 12, 20, 178));
  gfx_rrect_v(bx, by, w, h, h / 2, WHITE_A(26), WHITE_A(6));
  gfx_ring(bx, by, w, h, h / 2, 1, WHITE_A(46)); /* dark enough to read on any still */
  {
    float sp = (float)fmod(t, 5.0) / 1.4f;
    if (sp < 1) {
      float sx = bx - 40 + (w + 80) * sp;
      gfx_clip_push(bx, by, w, h);
      gfx_rrect_h(sx - 30, by, 30, h, 0, WHITE_A(0), WHITE_A(22));
      gfx_rrect_h(sx, by, 30, h, 0, WHITE_A(22), WHITE_A(0));
      gfx_clip_pop();
    }
  } /* the sheen: every 5 s */
  gfx_clip_push(bx, by, w, h);
  if (m < 0.999f) {
    gfx_opacity_push(1 - m);
    float bob = 3.5f * sinf((float)(t * 6.2832 / 1.4));
    icon_draw("k_down", bx + 14, by + h / 2 - 11 + bob, 22, WHITE_A(255)); /* the arrow: a soft bob downwards, 1.4 s */
    text_draw(tx[0], bx + 15 + 30, by + 7, 22, 600, WHITE_A(245), 0.2f, 0, ALIGN_LEFT);
    gfx_opacity_pop();
  }
  if (m > 0.001f) {
    gfx_opacity_push(m);
    float pr = 0.92f + 0.08f * (0.5f + 0.5f * cosf((float)(t * 6.2832 / 1.2)));
    gfx_scale_push(pr, pr, bx + 25, by + h / 2);
    icon_draw("k_ok", bx + 14, by + h / 2 - 11, 22, WHITE_A(255));
    gfx_scale_pop(); /* OK: a slow press */
    text_draw(tx[1], bx + 15 + 30, by + 7, 22, 600, WHITE_A(245), 0.2f, 0, ALIGN_LEFT);
    gfx_opacity_pop();
  }
  gfx_clip_pop();
  gfx_opacity_pop();
}
/* a face that is still on its way: the app's waiting look, round */
static void face_wait(float cx, float cy) {
  ph_circle(cx, cy, 62);
}
/* no photo anywhere: a quiet silhouette */
static void face_none(float x, float y) {
  gfx_circle(x + 62, y + 62, 62, RGB(0x24, 0x21, 0x2e));
  gfx_circle(x + 62, y + 48, 21, WHITE_A(41));
  gfx_clip_push(x, y, 124, 112);
  gfx_rrect(x + 22, y + 78, 80, 70, 40, WHITE_A(41));
  gfx_clip_pop();
}
static float OUTK; /* Back: how far the page is through leaving (0 while it is the page) */
static void live_btns(float lx, int rtl) {
  draw_btns(lx, rtl);
}
static void draw(void) {
  if (live_page()) {
    Item it = meta_item();
    dc_check();
    D.btnsY0 = livepage_draw(&it, live_desc(), !(D.hide & H_POSTER), live_btns);
    return;
  }
  int rtl = app_rtl();
  float X0 = 48, X1 = SB_W - 48, W = X1 - X0;
  int al = rtl ? ALIGN_RIGHT : ALIGN_LEFT;
  float lx = rtl ? X1 : X0;
  float y = 100;
  double now = app_now();
  float PK = revpanel_page_k(), pbY = 0;
  if (PK > 0.001f) {
    gfx_opacity_push(1 - PK);
    gfx_offset_push(0, -220 * PK);
  } /* the reviews rising: the page goes up and away, its buttons stay */
  int pageHits = hit_count(); /* (what the page under the reviews registers is dropped once they rise: only the panel
                                 and the buttons at the top are clicked) */
  /* the cover: nothing in its place while it loads, then it fades in (one already in memory is simply there) */
  dc_check();
  if (D.posterA.v > 0.001f && !(D.hide & H_POSTER)) {
    const char *src = DC.cover;
    GLuint t = src && *src ? img_get_shaped(src, 330, 495, 16, DC.coverFit) : 0;
    if (ph_hold())
      t = 0;
    if (t && !D.posterSeen) {
      D.posterSeen = 1;
      D.posterLate = 1;
      timer_start(&D.posterIn, 0.35f);
    } /* the cover always fades in (it is not the card's poster, so it does not move across) */
    float px = rtl ? X0 : X1 - 330, py = 130,
          pin = !t              ? 0
                : OUTK > 0      ? 1 - OUTK
                : D.posterIn.on ? timer_x(&D.posterIn)
                                : 1;
    pin = pin < 0.5f ? 2 * pin * pin : 1 - powf(-2 * pin + 2, 2) / 2;
    /* late (half a second in): it will fade in in place, no slide */
    if (!t && src && *src && now - D.openAt > 0.5 && !img_shaped_failed(src, 330, 495, 16, DC.coverFit))
      D.posterPh = 1;
    int wait = 0; /* (no waiting look: a late cover simply fades in, in its place) */
    if (t || wait) {
      gfx_opacity_push(D.posterA.v);
      gfx_offset_push(D.posterX.v * (rtl ? -1 : 1), 0);
      gfx_scale_push(D.posterS.v, D.posterS.v, px + 165, py + 247);
      float slide = D.posterPh ? 0 : 40; /* late (its placeholder was up): it fades in place over it; on time: it slides
                                            in a little as the page opens */
      if (t) {
        gfx_opacity_push(pin);
        gfx_shadow(px + (rtl ? -1 : 1) * slide * (1 - pin), py + 18, 330, 495, 16, 50, BLACK_A(191));
        gfx_opacity_pop();
      } /* under the placeholder: it never darkens it */
      if (wait) {
        if (t)
          gfx_opacity_push(1 - pin);
        ph_box(px, py, 330, 495, 16);
        if (t)
          gfx_opacity_pop();
      }
      if (t) {
        float cdx = (rtl ? -1 : 1) * slide * (1 - pin);
        gfx_opacity_push(pin);
        gfx_image(t, px + cdx, py, 330, 495, 0, WHITE_A(255), 0, 0, 1, 1);
        /* CUSTOM_FORK: Subtle white Trakt rating star & watched check on Details cover poster */
        if (traktrows_available() && !live_page()) {
          char im[32];
          if (imdb_of(im, sizeof im)[0]) {
            int rt = traktrows_effective_rating(im, is_series(), NULL);
            if (rt > 0)
              draw_trakt_star_pill(rtl ? px + cdx + 330 - 14 - 66 : px + cdx + 14, py + 14, rt);
          }
        }
        if (watched_now() && !live_page()) {
          float cbx = rtl ? px + cdx + 14 : px + cdx + 330 - 14 - 42;
          gfx_shadow(cbx, py + 17, 42, 42, 21, 12, BLACK_A(125));
          gfx_circle(cbx + 21, py + 14 + 21, 21, ACC | 0xff000000u);
          gfx_rrect_v(cbx, py + 14, 42, 42, 21, WHITE_A(70), WHITE_A(0));
          gfx_ring(cbx, py + 14, 42, 42, 21, 1.5f, WHITE_A(70));
          icon_draw("check", cbx + 9, py + 14 + 9, 24, ACC_FG);
        }
        gfx_opacity_pop();
      } /* its own picture: it slides in a little from the edge as it fades in */
      gfx_scale_pop();
      gfx_offset_pop();
      gfx_opacity_pop();
    }
  }
  /* head: the logo or the name (which waits unseen up to 0.9 s for the logo), the meta line */
  int drewLogo = 0;
  float nameH = (DC.nameN ? DC.nameN : 1) * 78 * 1.04f;
  if (D.logoUrl[0]) {
    float asp = 0.0f;
    LogoLook look;
    GLuint t = img_get_logo(D.logoUrl, 520, 175, &asp, &look);
    if (t && asp >= 0.40f && asp <= 9.5f && look.ground != LOGO_LIGHT && look.ground != LOGO_PICTURE) {
      if (!D.logoSeen) {
        D.logoSeen = 1;
        if (now - D.openAt > 0.05)
          timer_start(&D.logoIn, 0.3f);
      } /* a logo that came late fades in */
      float w = 520.0f, h = w / asp;
      if (h > 165.0f) {
        h = 165.0f;
        w = h * asp;
      }
      float la = D.logoIn.on ? 1 - powf(1 - timer_x(&D.logoIn), 3) : 1;
      {
        char ak[80];
        snprintf(ak, sizeof ak, "logo:%s", ID());
        if (sx_arrived(ak))
          la = 1;
      } /* it came over from the last page: no fade of its own */
      {
        char sk[80];
        snprintf(sk, sizeof sk, "logo:%s", ID());
        sx_image(sk, t, rtl ? lx - w : lx, y, w, h, 0, WHITE_A((int)(255 * la)), 0, 0, 1, 1);
      }
      y += h;
      drewLogo = 1;
    } else if (t || img_logo_failed(D.logoUrl, 520, 175))
      D.logoUrl[0] = 0;
    else if (now - D.openAt < 0.9) {
      y += nameH;
      drewLogo = 1;
    }
  } /* waiting for the text art: the name's place is kept, empty (it fades in when it comes) */
  if (!drewLogo) {
    char sk[80];
    snprintf(sk, sizeof sk, "logo:%s", ID());
    int n = sx_text_wrapped(sk, DC.name, lx, y, W * 0.7f, 2, 78, 800, WHITE_A(255), -1.6f, al, 78 * 1.04f);
    y += n * 78 * 1.04f;
  }
  y += 22;
  meta_draw_p(&DC.mp[drewLogo ? 1 : 0], lx, y, WHITE_A(230), al);
  y += text_line_height(27);
  /* CUSTOM_FORK: Clean Liquid Glass "Coming soon" pill for unreleased titles */
  if (title_is_unreleased()) {
    y += 10;
    const char *cs = T("Coming soon");
    float pw = text_width(cs, 17, 700, 0.4f) + 34.0f, ph = 32.0f;
    float px = rtl ? lx - pw : lx;
    gfx_rrect(px, y, pw, ph, ph * 0.5f, RGBA(245, 185, 66, 38));
    gfx_ring(px, y, pw, ph, ph * 0.5f, 1.0f, RGBA(245, 197, 88, 138));
    gfx_rrect(px + 13.0f, y + (ph - 7.0f) * 0.5f, 7.0f, 7.0f, 3.5f, RGB(252, 214, 118));
    text_draw(cs, px + 26.0f, y + (ph - text_line_height(17)) * 0.5f, 17, 700, RGB(252, 214, 118), 0.4f, 0,
              ALIGN_LEFT);
    y += ph + 4.0f;
  }
  /* the facts: the awards in gold, the country */
  if (D.nfacts) {
    y += 12;
    float fx = lx, fy = y, flh = text_line_height(24);
    for (int i = 0; i < 2; i++) {
      if (!D.facts[i][0])
        continue;
      uint32_t c = i == 0 ? RGB(0xf5, 0xc5, 0x18) : WHITE_A(204);
      float iw = 24 + 8;
      icon_draw(i == 0 ? "d_award" : "d_country", rtl ? fx - 24 : fx, fy + flh / 2 - 12, 24, i == 0 ? c : WHITE_A(166));
      float tw = text_draw(D.facts[i], rtl ? fx - iw : fx + iw, fy, 24, i == 0 ? 600 : 500, c, 0, 0, al);
      fx += (rtl ? -1 : 1) * (iw + tw + 30);
    }
    y += flh;
  }
  /* CUSTOM_FORK: Series (total + current season) & Movie watched progress bars */
  if (is_series() && D.nseasons > 0) {
    int totW = 0, totA = 0, seaW = 0, seaA = 0, seaNum = 0;
    for (int s = 0; s < D.nseasons; s++) {
      int curS = s == D.seasonIdx;
      if (curS)
        seaNum = D.seasons[s].n;
      for (int e = 0; e < D.seasons[s].neps; e++) {
        const cJSON *ev = D.seasons[s].eps[e];
        if (unreleased(ev))
          continue;
        int w = ep_watched(ev);
        if (D.seasons[s].n > 0) {
          totA++;
          if (w)
            totW++;
        }
        if (curS) {
          seaA++;
          if (w)
            seaW++;
        }
      }
    }
    if (totA > 0 || seaA > 0) {
      y += 14;
      float bw = 310, bh = 6, gap = 30;
      float bx = lx;
      for (int slot = 0; slot < 2; slot++) {
        int w = slot == 0 ? totW : seaW;
        int a = slot == 0 ? totA : seaA;
        if (a <= 0)
          continue;
        float frac = clampf((float)w / (float)a, 0.0f, 1.0f);
        int pct = (int)(frac * 100.0f + 0.5f);
        char lbl[96], snb[12];
        if (slot == 0) {
          snprintf(lbl, sizeof lbl, "%s  \xc2\xb7  %d/%d (%d%%)", T("Series progress"), w, a, pct);
        } else if (seaNum == 0) {
          snprintf(lbl, sizeof lbl, "%s  \xc2\xb7  %d/%d (%d%%)", T("Specials"), w, a, pct);
        } else {
          snprintf(snb, sizeof snb, "%d", seaNum);
          snprintf(lbl, sizeof lbl, "%s  \xc2\xb7  %d/%d (%d%%)", T1("Season {n} progress", "n", snb), w, a, pct);
        }
        float x0 = rtl ? bx - bw : bx;
        text_draw(lbl, bx, y, 18, 600, WHITE_A(205), 0, bw, al);
        float ty = y + text_line_height(18) + 6;
        gfx_rrect(x0, ty, bw, bh, 3, WHITE_A(36));
        if (frac > 0.005f) {
          float fw = bw * frac;
          if (fw < 6)
            fw = 6;
          uint32_t fillCol = w >= a ? RGB(0x10, 0xb9, 0x81) : ACC;
          gfx_rrect(rtl ? x0 + bw - fw : x0, ty, fw, bh, 3, fillCol);
        }
        bx += (rtl ? -1 : 1) * (bw + gap);
      }
      y += text_line_height(18) + 6 + bh + 2;
    }
  } else if (!is_series() && !live_page()) {
    cJSON *lb = lib_get(ID());
    const cJSON *st = js_obj(lb, "state");
    double off = js_num(st, "timeOffset", 0), dur = js_num(st, "duration", 0);
    int w = watched_now();
    if (w || (off > 10000 && dur > 0)) {
      y += 14;
      float bw = 380, bh = 6;
      float frac = w ? 1.0f : clampf((float)(off / dur), 0.0f, 1.0f);
      int pct = (int)(frac * 100.0f + 0.5f);
      char lbl[96], mb[12];
      if (w)
        snprintf(lbl, sizeof lbl, "%s  \xc2\xb7  100%%", T("Completed"));
      else if (dur > off) {
        int remMin = (int)((dur - off) / 60000.0 + 0.5);
        snprintf(mb, sizeof mb, "%d", remMin > 0 ? remMin : 1);
        snprintf(lbl, sizeof lbl, "%d%% %s  \xc2\xb7  %s", pct, T("watched"), T1("{m} min left", "m", mb));
      } else {
        snprintf(lbl, sizeof lbl, "%d%% %s", pct, T("watched"));
      }
      float x0 = rtl ? lx - bw : lx;
      text_draw(lbl, lx, y, 18, 600, WHITE_A(205), 0, bw + 60, al);
      float ty = y + text_line_height(18) + 6;
      gfx_rrect(x0, ty, bw, bh, 3, WHITE_A(36));
      if (frac > 0.005f) {
        float fw = bw * frac;
        if (fw < 6)
          fw = 6;
        gfx_rrect(rtl ? x0 + bw - fw : x0, ty, fw, bh, 3, w ? RGB(0x10, 0xb9, 0x81) : ACC);
      }
      y += text_line_height(18) + 6 + bh + 2;
    }
  }
  /* more: the synopsis, then the people; they wait for the details and fade up together */
  float moreTop = y;
  if (D.moreA.v > 0.001f && !D.moreWait) {
    float mk = OUTK > 0 ? (1 - OUTK) * (1 - OUTK) : D.moreIn.on ? 1 - powf(1 - timer_x(&D.moreIn), 3) : 1;
    gfx_opacity_push(D.moreA.v * mk);
    gfx_offset_push(0, D.moreY.v + 10 * (1 - mk));
    float yy = y + 20;
    const char *desc = DC.desc;
    float dh = DC.descH;
    if (*desc) {
      text_draw_wrapped(desc, lx, yy + 22 + (DESC_LH - text_line_height(28)) / 2, W * 0.68f, 3, 28, 400, WHITE_A(219),
                        0, al, DESC_LH);
      yy += 22 + dh;
    }
    if (D.nppl) {
      float py = yy + 16;
      D.pplY = py + D.moreY.v;
      float rk = D.pRingPop.on ? ring_pop_k(timer_x(&D.pRingPop)) : 1;
      float pk = 1; /* (the faces come in one by one now, below) */
      if (!D.facesShown) {
        D.facesShown = 1;
        timer_start(&D.faceIn, 0.5f);
      }
      int nv = D.nppl < 10 ? D.nppl : 10; /* leaving: the same sweep backwards, the last face in view first */
      float FK[MAXPPL];
      for (int i = 0; i < D.nppl && i < MAXPPL; i++) {
        float t = OUTK > 0      ? ((1 - OUTK) * (0.24f + 0.035f * (nv - 1)) - (i < nv ? i : nv - 1) * 0.035f) / 0.24f
                  : D.faceIn.on ? (timer_x(&D.faceIn) * 0.5f - i * 0.035f) / 0.24f
                                : 1;
        t = t < 0 ? 0 : t > 1 ? 1 : t;
        FK[i] = 1 - (1 - t) * (1 - t) * (1 - t);
      } /* one quick sweep from the side, 35 ms apart */
      /* in passes (the placeholders, the faces, the names, the ring): each pass is one batch */
      float nx = nudge_x(&D.nudge), ny = nudge_y(&D.nudge);
#define PX(i) ((rtl ? lx - (i) * PP_STEP - 140 : lx + (i) * PP_STEP) + (rtl ? 1 : -1) * 36 * (1 - FK[i]))
#define NX(i) (D.zone == 3 && (i) == D.pIdx ? nx : 0)
#define NY(i) (D.zone == 3 && (i) == D.pIdx ? ny : 0)
      /* each face: its placeholder or photo, grown a little and lit with the focus (one state per face), then its name
       */
      int pf = D.zone == 3 && D.pIdx < D.nppl ? D.pIdx : -1;
      (void)rk;
      for (int pass = 0; pass < 2; pass++)
        for (int i = 0; i < D.nppl; i++) {
          if ((i == pf) != pass)
            continue;
          Person *p = &D.ppl[i];
          float fx = PX(i) + 8 + NX(i), fy = py + NY(i);
          unsigned long long lk = lift_key(D.ppl, i);
          if (FK[i] < 0.999f)
            gfx_opacity_push(FK[i]);
          lift_begin(lk, pass, 0, fx, fy, 124, 124, 62);
          int failed = p->img[0] && img_shaped_failed(p->img, 124, 124, 62, 2);
          GLuint t = p->img[0] && !failed ? img_get_shaped(p->img, 124, 124, 62, 2) : 0;
          if (p->settled && (!p->img[0] || failed))
            face_none(fx, fy);
          else if (p->a.v < 0.999f || !t || ph_hold())
            face_wait(fx + 62, fy + 62);
          if (t && !ph_hold()) {
            if (!p->a.on && p->a.to < 1)
              tween_to(&p->a, 1, 0.3f, EASE_IN_OUT); /* the photo fades in */
            gfx_image(t, fx, fy, 124, 124, 0, WHITE_A((int)(255 * p->a.v)), 0, 0, 1, 1);
          }
          lift_end(lk, fx, fy, 124, 124, 62);
          if (FK[i] < 0.999f)
            gfx_opacity_pop();
          if (D.col < 1)
            hit_add(PX(i), py, 140, 124 + 12 + 58, ppl_focus, NULL, i, 0);
        }
      for (int i = 0; i < D.nppl; i++) {
        float ny_ = 0;
        text_draw_wrapped(D.ppl[i].name, PX(i) + 70 + NX(i), py + 124 + 12 + NY(i) + ny_, 140, 2, 24, 600,
                          i == pf ? WHITE_A((int)(255 * FK[i])) : WHITE_A((int)(219 * FK[i])), 0, ALIGN_CENTER, 29);
      }

#undef PX
#undef NX
#undef NY
      if (pk < 1) {
        gfx_offset_pop();
        gfx_opacity_pop();
      }
    }
    gfx_offset_pop();
    gfx_opacity_pop();
  }
  /* the lower block: buttons, seasons, episodes; it slides up over the synopsis */
  float ly = moreTop + more_h() + more_after() + 34 + D.lowerY.v;
  D.btnsY0 = ly;
  gfx_offset_push(0, ly);
  pbY = ly + D.btnsY.v - 220 * PK;
  if (D.btnsA.v > 0.001f && (PK <= 0.001f || D.pageZone == 2)) {
    gfx_opacity_push(D.btnsA.v);
    gfx_offset_push(0, D.btnsY.v);
    draw_btns(lx, rtl);
    gfx_offset_pop();
    gfx_opacity_pop();
  } /* (risen from an episode: the row also in its place, coming back with the page) */
  if (is_series() && D.nseasons) {
    float h = 13 * 2 + text_line_height(27), sy = BD + 30, sh = fmaxf(60, h), sgap = 60 + 24;
    float cx = 0, xs[MAXSEASON], ws[MAXSEASON], tot = 0;
    for (int i = 0; i < D.nseasons; i++) {
      int f = D.zone == 1 && i == D.seasonIdx;
      ws[i] = DC.sW[i][f] + 60;
      xs[i] = cx;
      cx += ws[i] + 12;
    }
    tot = cx - 12;
    float vw = W < 1060 ? W : 1060, want = 0;
    if (tot > vw) {
      float c = xs[D.seasonIdx] + ws[D.seasonIdx] / 2 - vw / 2;
      want = c < 0 ? 0 : c > tot - vw ? tot - vw : c;
    }
    qt_to(&D.seasonsX, roundf(want), 0.24f);
    gfx_clip_push(rtl ? X1 - vw : X0, sy, vw, sh);
    gfx_offset_push(nudge_x(&D.nudge) * (D.zone == 1), nudge_y(&D.nudge) * (D.zone == 1));
    /* the highlight: it appears in place as the row takes the focus, then glides (and widens) from pill to pill */
    if (D.zone == 1) {
      if (!D.sPillOn) {
        fpill_snap(&D.sPill);
        D.sPillOn = 1;
      }
      fpill_to(&D.sPill, xs[D.seasonIdx], 0, ws[D.seasonIdx], h, GLIDE_DUR);
    } else if (D.sPillOn) {
      D.sPillOn = 0;
      fpill_hide(&D.sPill);
    }
    /* pills running past either end fade out there (soft edges, not a cut), only on a side with more beyond */
    float vx0 = rtl ? X1 - vw : X0, vx1 = vx0 + vw, more0 = D.seasonsX.v > 2, more1 = D.seasonsX.v < tot - vw - 2;
#define EDGE_A(x, w) \
  ((more0 ? clampf(((x) + (w) - vx0) / 110.0f, 0, 1) : 1) * (more1 ? clampf((vx1 - (x)) / 110.0f, 0, 1) : 1))
    for (int i = 0; i < D.nseasons; i++) { /* the plates first */
      int cur = i == D.seasonIdx;
      float x = rtl ? X1 - (xs[i] - D.seasonsX.v) - ws[i] : X0 + xs[i] - D.seasonsX.v, ea = EDGE_A(x, ws[i]);
      if (ea < 0.01f)
        continue;
      hit_add(x, sy, ws[i], h, season_focus, season_act, i, 0);
      if (ea < 1)
        gfx_opacity_push(ea);
      gfx_rrect(x, sy, ws[i], h, 30, cur && D.zone != 1 ? acc_a(0.38f) : WHITE_A(26));
      gfx_ring(x, sy, ws[i], h, 30, 1, WHITE_A(23));
      if (ea < 1)
        gfx_opacity_pop();
    }
    if (D.sPill.a.v > 0.001f) {
      float pw = D.sPill.w.v, px = rtl ? X1 - (D.sPill.x.v - D.seasonsX.v) - pw : X0 + D.sPill.x.v - D.seasonsX.v;
      gfx_opacity_push(D.sPill.a.v);
      gfx_rrect(px, sy, pw, h, 30, ACC);
      gfx_rrect_h(px, sy, pw, h, 30, WHITE_A(0), WHITE_A(56));
      gfx_ring_out(px, sy, pw, h, 30, 4, acc_a(0.34f));
      /* CUSTOM_FORK: smooth hold-fill sweep when holding OK on a Season to rate on Trakt */
      if (D.zone == 1 && D.seaK > 0.001f) {
        float sw = pw * D.seaK;
        gfx_clip_push(rtl ? px + pw - sw : px, sy, sw, h);
        gfx_rrect(px, sy, pw, h, 30, WHITE_A(82));
        gfx_clip_pop();
      }
      gfx_opacity_pop();
    }
    for (int i = 0; i < D.nseasons; i++) {
      const char *lbl = DC.sLbl[i];
      int f = D.zone == 1 && i == D.seasonIdx, cur = i == D.seasonIdx;
      float x = rtl ? X1 - (xs[i] - D.seasonsX.v) - ws[i] : X0 + xs[i] - D.seasonsX.v, ea = EDGE_A(x, ws[i]);
      if (ea < 0.01f)
        continue;
      if (ea < 1)
        gfx_opacity_push(ea);
      uint32_t fg = f ? ACC_FG : cur ? WHITE_A(255) : WHITE_A(209);
      if (DC.sRt[i] > 0) {
        char rb[12];
        if (DC.sRt[i] % 2 == 0)
          snprintf(rb, sizeof rb, "%d", DC.sRt[i] / 2);
        else
          snprintf(rb, sizeof rb, "%.1f", (float)DC.sRt[i] * 0.5f);
        float lw = text_width(lbl, 27, f ? 700 : 600, 0);
        float rw = 10.0f + 16.0f + 5.0f + text_width(rb, 18, 700, 0);
        float sx0 = x + (ws[i] - (lw + rw)) * 0.5f;
        text_draw(lbl, sx0, sy + 13, 27, f ? 700 : 600, fg, 0, 0, ALIGN_LEFT);
        icon_draw("lt_star", sx0 + lw + 10.0f, sy + (h - 16.0f) * 0.5f, 16.0f, f ? ACC_FG : WHITE_A(245));
        text_draw(rb, sx0 + lw + 10.0f + 16.0f + 5.0f, sy + (h - text_line_height(18)) * 0.5f, 18, 700,
                  f ? ACC_FG : WHITE_A(230), 0, 0, ALIGN_LEFT);
      } else {
        text_draw(lbl, x + ws[i] / 2, sy + 13, 27, f ? 700 : 600, fg, 0, 0, ALIGN_CENTER);
      }
      if (ea < 1)
        gfx_opacity_pop();
    }
#undef EDGE_A
    gfx_offset_pop();
    gfx_clip_pop();
    /* CUSTOM_FORK: Subtle hint right beside season pills to discover Hold OK -> Rate Season */
    if (D.zone == 1 && traktrows_available() && D.seasonIdx < D.nseasons && D.seasons[D.seasonIdx].n > 0) {
      char him[32];
      if (imdb_of(him, sizeof him)[0]) {
        float hx = rtl ? X1 - fminf(tot, vw) - 24.0f : X0 + fminf(tot, vw) + 24.0f;
        key_hint(hx, sy + h * 0.5f, K_OK, T("Hold OK to rate season"), WHITE_A(168), rtl);
      }
    }
    /* more seasons that way: arrows at the edges */
    float ml = D.seasonsX.v > 2 ? 1 : 0, mr = D.seasonsX.v < tot - vw - 2 ? 1 : 0;
    if (ml)
      text_draw(rtl ? "\xe2\x80\xba" : "\xe2\x80\xb9", rtl ? X1 - 2 : X0 + 2, sy - 2, 44, 300, WHITE_A(255), 0, 0,
                rtl ? ALIGN_RIGHT : ALIGN_LEFT);
    if (mr)
      text_draw(rtl ? "\xe2\x80\xb9" : "\xe2\x80\xba", rtl ? X1 - vw + 2 : X0 + vw - 2, sy - 2, 44, 300, WHITE_A(255),
                0, 0, rtl ? ALIGN_LEFT : ALIGN_RIGHT);
    /* the episodes */
    float ey = sy + sgap;
    /* the lines of synopsis a focused (grown) episode has room for once the page has slid up to them: the third would
       run off the screen at a large Text size */
    float room = (SB_H - (moreTop + more_after() + 34 + sgap + 12 + 331 / 2.0f)) / 1.1f - 331 / 2.0f -
                 (18 + text_line_height(31) + 5 + text_line_height(24) + 8);
    int ovMax = (int)clampf(room / fmaxf(34, text_line_height(25)), 1, 3);
    gfx_clip_push(X0 - 40, ey - 30, W + 80,
                  604); /* room for the focused still to grow, and for the hold line around it */
    float ia = D.epsIn.on ? 1 - powf(1 - timer_x(&D.epsIn), 3) : 1;
    float ix = 34 * (1 - ia) * (rtl ? -1 : 1);
    gfx_opacity_push(D.epsStale ? 0.25f : ia);
    gfx_offset_push(ix + nudge_x(&D.nudge) * (D.zone == 2), nudge_y(&D.nudge) * (D.zone == 2));
    int i0 = (int)(-D.epsX.v / EP_W) - 1, i1 = i0 + 6;
    if (i0 < 0)
      i0 = 0;
    if (i1 > D.neps - 1)
      i1 = D.neps - 1;
    int fe = D.zone == 2 ? D.epIdx : -1;
    float hp = D.zone == 2 ? (D.epHold ? D.epK : app_hold_progress()) : 0;
    for (int pass = 0; pass < 2; pass++)
      for (int i = i0; i <= i1; i++) {
        if ((i == fe) != pass)
          continue; /* the focused episode last, over its neighbours as it grows */
        float x = X0 + i * EP_W + D.epsX.v;
        if (rtl)
          x = SB_W - x - 589;
        unsigned long long lk = lift_key(D.eps, i);
        lift_begin_z(lk, pass, pass ? hp : 0, x, ey + 12, 589, 331, 18, 0.1f);
        draw_ep(i, x, ey + 12, ovMax); /* episodes sit close together: a clearer zoom */
        if (pass && hp > 0)
          hold_trace_draw(x, ey + 12, 589, 331, 18, ease_apply(EASE_IN_OUT, hp));
        if (pass && hp <= 0)
          ep_hint(x, ey + 12, rtl); /* (Down: its reviews) */
        lift_end(lk, x, ey + 12, 589, 331, 18);
        hit_add(x, ey + 12, 589, 331 + 18 + text_line_height(31), ep_focus, NULL, i, 0);
      }
    gfx_offset_pop();
    gfx_opacity_pop();
    gfx_clip_pop();
  }
  gfx_offset_pop();
  film_hint();
  if (PK > 0.001f) {
    hit_trim(pageHits);
    gfx_offset_pop();
    gfx_opacity_pop(); /* the buttons glide up to the top, over a darker page for the reviews */
    gfx_rect(0, 0, SB_W, SB_H, BLACK_A((int)(150 * PK)));
    if (D.pageZone == 2) {
      gfx_opacity_push(PK);
      gfx_offset_push(0, 56 - 12 * (1 - PK));
      draw_btns(lx, rtl);
      gfx_offset_pop();
      gfx_opacity_pop();
    } /* from an episode: the row at the top fades in and out in place (the page's own one comes back below) */
    else {
      float by = pbY + 220 * PK;
      by += (56 - by) * PK;
      gfx_offset_push(0, by);
      draw_btns(lx, rtl);
      gfx_offset_pop();
    }
  }
  trakt_menu_draw(); /* CUSTOM_FORK */
}
/* where the next screen grows out of: the focused button, or the focused face */
static int origin(float *x, float *y) {
  if (topNav.active)
    return 0;
  if (D.zone == Z_LIVE)
    return livepage_origin(x, y);
  int rtl = app_rtl();
  float lx = rtl ? SB_W - 48 : 48;
  if (D.zone == 3 && D.pIdx < D.nppl) {
    float cx = rtl ? lx - D.pIdx * PP_STEP - 140 : lx + D.pIdx * PP_STEP;
    *x = cx + 70;
    *y = D.pplY + 62;
    return 1;
  }
  if (D.zone == 0 && D.btnIdx < D.nbtn) {
    float cx = D.pill.x.v + D.pill.w.v / 2;
    *x = rtl ? lx - cx : lx + cx;
    *y = D.btnsY0 + BD / 2;
    return 1;
  }
  return 0;
}
/* Back: the page once more over the one it returns to, its entrance backwards: the cover slides and fades out, the
   faces sweep out, the words fade, all of it fading as it came (the logo flies back on its own) */
static void out(float k) {
  OUTK = k > 0.0001f ? k : 0.0001f;
  gfx_opacity_push(ease_apply(EASE_CSS_EASEOUT, 1 - k));
  draw();
  gfx_opacity_pop();
  OUTK = 0;
}
/* every move on the page taps: the buttons, the faces, the seasons, the episodes (the focus point does not always move)
 */
static int key(int k) {
  if (trakt_menu_key(k)) /* CUSTOM_FORK */
    return 1;
  int z = D.zone, b = D.btnIdx, p = D.pIdx, se = D.seasonIdx, e = D.epIdx, r = key_in(k);
  if (z != D.zone || b != D.btnIdx || p != D.pIdx || se != D.seasonIdx || e != D.epIdx)
    sound_focus();
  return r;
}
/* a desktop's right button: on Play (best stream on) or an episode, its list of streams, as holding OK does */
static int menu_streams(void) {
  if (!best_on() && !is_live())
    return 0;
  if (D.zone == 0 && D.btnIdx < D.nbtn && D.btn[D.btnIdx].kind == B_PLAY) {
    char vid[80];
    D.playHold = 0;
    fpill_press(&D.pill);
    if (play_target(vid, sizeof vid))
      detail_open_streams(vid);
    return 1;
  }
  if (D.zone == 2 && D.epIdx < D.neps) {
    const char *v = js_str(D.eps[D.epIdx], "id", "");
    D.epHold = 0;
    if (unreleased(D.eps[D.epIdx]))
      not_aired(v);
    else
      detail_open_streams(v);
    return 1;
  }
  return 0;
}
static const Item *focused_menu(void) {
  return best_on() && D.zone == 2 ? NULL : focused();
} /* best stream on: holding an episode is its streams, not its menu */
Screen detailScreen = { enter, leave, key, tick, draw, focused_menu, open_ep, NULL, origin, out, menu_streams };
