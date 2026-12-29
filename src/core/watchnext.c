#include "core/watchnext.h"
#if SB_WATCH_NEXT
#include "core/app.h"
#include "core/eptag.h"
#include "core/json.h"
#include "core/prof.h"
#include "core/store.h"
#include "core/stremio.h"
#include "core/traktrows.h" /* CUSTOM_FORK: feed Android TV Watch Next directly from Trakt Master */
#include "platform/plat.h"
#include "screens/player.h"
#include "screens/profiles.h"
#include <SDL2/SDL.h>
#include <ctype.h>
#include <stdio.h>
#include <string.h>
#include <time.h>

#define ROW_MAX 10
/* CUSTOM_FORK: Show Continue Watching on Android TV home screen (even with multiple profiles; respects PIN lock & Kids) */
static int open_to_all(void) {
  if (!sb_signed_in() || kids_active() || !strcmp(store_get("watchNextRow", "true"), "false"))
    return 0;
  NvProfile p;
  int n = prof_count();
  if (n == 0)
    return !acct_is_nuvio();
  for (int i = 0; i < n; i++)
    if (prof_get(i, &p) && p.index == prof_current())
      return !p.pin;
  return 1;
}
/* one field, then a tab: nothing in it that would end it early */
static void put(char *out, size_t cap, const char *s, char end) {
  size_t n = strlen(out);
  for (; *s && n + 2 < cap; s++)
    out[n++] = (unsigned char)*s < ' ' ? ' ' : *s;
  if (n + 1 < cap)
    out[n++] = end;
  out[n] = 0;
}
static int linkable(const char *s) { /* what app_link takes in an id */
  if (!*s)
    return 0;
  for (; *s; s++)
    if (!isalnum((unsigned char)*s) && !strchr(":._-", *s))
      return 0;
  return 1;
}
/* The launcher is another app, and some picture addresses carry a key of the viewer's own (a service that draws ratings
   on posters): only public picture servers' are given (as to Discord: core/discord_msg.c, a computer's only) */
static int public_picture(const char *url) {
  static const char *const HOST[] = { "images.metahub.space", "live.metahub.space",   "image.tmdb.org",
                                      "m.media-amazon.com",   "artworks.thetvdb.com", "media.kitsu.app",
                                      "media.kitsu.io",       "s4.anilist.co",        "cdn.myanimelist.net" };
  if (!url || strncmp(url, "https://", 8) || strpbrk(url, " \"\\<>?#"))
    return 0;
  size_t n = strcspn(url + 8, "/");
  for (size_t i = 0; i < sizeof HOST / sizeof *HOST; i++)
    if (strlen(HOST[i]) == n && !strncmp(url + 8, HOST[i], n))
      return 1;
  return 0;
}
/* the title's wide picture, its poster, or the public poster of its IMDb id; "" when none may be given. 1: a wide one
 */
static int picture(const Item *it, char *out, size_t cap) {
  char b[700];
  const char *wide = sb_bg_card(it, b, sizeof b);
  if (public_picture(wide)) {
    snprintf(out, cap, "%s", wide);
    return 1;
  }
  out[0] = 0;
  if (public_picture(it->poster))
    snprintf(out, cap, "%s", it->poster);
  else if (sb_is_imdb(it->id))
    snprintf(out, cap, "https://images.metahub.space/poster/medium/%.*s/img", (int)strcspn(it->id, ":"), it->id);
  return 0;
}
/* a title a line (plat_watch_next says the fields) */
static void row_make(char *out, size_t cap) {
  ItemList l = { 0 };
  /* CUSTOM_FORK: Trakt Master first, falling back to local lib_cw_items */
  if (traktrows_available())
    traktrows_cw_items(&l, 0);
  if (l.n == 0)
    lib_cw_items(&l);
  int kept = 0;
  char nowIso[32];
  {
    time_t tn = time(NULL);
    struct tm tmNow;
    gmtime_r(&tn, &tmNow);
    snprintf(nowIso, sizeof nowIso, "%04d-%02d-%02dT%02d:%02d:%02dZ", tmNow.tm_year + 1900, tmNow.tm_mon + 1,
             tmNow.tm_mday, tmNow.tm_hour, tmNow.tm_min, tmNow.tm_sec);
  }
  for (int i = 0; i < l.n && kept < ROW_MAX; i++) {
    const Item *it = &l.items[i];
    const cJSON *s = js_obj(lib_get(it->id), "state");
    if (!linkable(it->type) || !linkable(it->id) || strlen(out) + 1400 > cap)
      continue;
    kept++;
    char b[700];
    int se = 0, ep = 0, film = !strcmp(it->type, "movie");
    if (film || !strcmp(it->videoId, it->id) || !ep_parse(it->videoId, it->up, it->upSe, it->upEp, &se, &ep))
      se = ep = 0;
    if (lib_id_is_anime(it->type, it->id) && !it->up)
      se = 0; /* (numbered without seasons: kitsu:42:17) */
    put(out, cap, it->id, '\t');
    snprintf(b, sizeof b, "origin://detail/%s/%s", it->type, it->id);
    put(out, cap, b, '\t');
    put(out, cap, it->name, '\t');
    int wide = picture(it, b, sizeof b);
    put(out, cap, b, '\t');
    const char *lw = s ? js_str(s, "lastWatched", "") : "";
    put(out, cap, *lw ? lw : nowIso, '\t');
    double at = 0, dur = 0;
    if (!it->up) {
      if (s && js_num(s, "duration", 0) > 0) {
        at = js_num(s, "timeOffset", 0);
        dur = js_num(s, "duration", 0);
      } else if (it->progress > 0.01f && it->progress < 0.99f) {
        dur = film ? 7200000.0 : 2700000.0;
        at = dur * it->progress;
      }
    }
    snprintf(b, sizeof b, "%d\t%d\t%d\t%d\t%d\t%.0f\t%.0f", film, it->up, wide, se, ep, at, dur);
    size_t n = strlen(out);
    snprintf(out + n, cap - n, "%s\n", b); /* (numbers: it fits, 1400 were free) */
  }
  itemlist_clear(&l);
}
/* "watchNextPut": the launcher has titles of ours, from this run or an earlier one. Without it an empty row is not told
   at all: with the setting never on, the system's TV provider is left alone */
static int have_put(void) {
  return !strcmp(store_get("watchNextPut", ""), "1");
}
void watchnext_tick(int away) {
  static Uint32 at;
  static struct {
    unsigned lib, next, trakt;
    int prof, open, set;
  } was;
  static char told[ROW_MAX * 1500], row[sizeof told];
  Uint32 now = SDL_GetTicks();
  /* a film that plays moves its own place all the time: told when it closes, or as the app leaves */
  if (!away && ((at && now - at < 2000) || player_open()))
    return;
  at = now | 1;
  int open = open_to_all();
  if ((!open && !have_put()) || !plat_watch_next_ok())
    return;
  unsigned tv = traktrows_watched_version();
  if (was.set && was.lib == lib_version() && was.next == app_cw_version() && was.trakt == tv &&
      was.prof == prof_current() && was.open == open)
    return;
  int first = !was.set;
  was.lib = lib_version();
  was.next = app_cw_version(); /* (before the list is made: making it can ask for another pass) */
  was.trakt = tv;
  was.prof = prof_current();
  was.open = open;
  was.set = 1;
  row[0] = 0;
  if (open)
    row_make(row, sizeof row);
  if ((!first && !strcmp(row, told)) || (!*row && !have_put()))
    return;
  memcpy(told, row, sizeof told);
  if (*row && !have_put())
    store_set("watchNextPut", "1");
  plat_watch_next(told);
  if (!*row)
    store_remove("watchNextPut");
}
#endif
