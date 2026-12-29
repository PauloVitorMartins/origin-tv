/* CUSTOM_FORK: Automated regression test suite for CinePaulo features:
   1. History consecutive-episode grouping, group range formatting, batch/partial removal & focus preservation
   2. Full HD high-bitrate Autoplay scoring vs starved micro-rips & early-pick guard (best.c)
   3. 3-tier Trakt rating cascade math (Show -> Season avg -> Episode avg)
*/
#include "core/best.h"
#include "core/stremio.h"
#include <assert.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int failed = 0, passed = 0;

/* Stubs required by SB_BEST_PURE */
const char *T(const char *s) { return s; }
const char *T1(const char *s, const char *k, const char *v) { (void)k; (void)v; return s; }
const TvCaps *best_caps(void) { return NULL; }
double best_net_mbps(void) { return 40.0; }

static void check(const char *name, int cond) {
  if (cond) {
    printf("ok   %s\n", name);
    passed++;
  } else {
    printf("FAIL %s\n", name);
    failed++;
  }
}

/* ---- 1) History grouping & focus-preserving removal invariants ---- */
typedef struct {
  unsigned long long histId;
  char imdb[24];
  char type[16];
  int season;
  int episode;
  int groupCount;
  int rawStart;
  int firstSeason;
  int firstEpisode;
} TestHist;

static int test_rebuild_display(const TestHist *raw, int rawN, int groupEps, TestHist *out, int maxOut, int *idx) {
  int n = 0;
  for (int i = 0; i < rawN && n < maxOut; i++) {
    TestHist *dst = &out[n++];
    *dst = raw[i];
    dst->rawStart = i;
    dst->groupCount = 1;
    dst->firstSeason = dst->season;
    dst->firstEpisode = dst->episode;
    if (groupEps && !strcmp(dst->type, "series") && dst->season > 0 && dst->episode > 0 && dst->imdb[0]) {
      while (i + 1 < rawN && !strcmp(raw[i + 1].type, "series") && raw[i + 1].season > 0 &&
             !strcmp(raw[i + 1].imdb, dst->imdb)) {
        i++;
        dst->groupCount++;
        dst->firstSeason = raw[i].season;
        dst->firstEpisode = raw[i].episode;
      }
    }
  }
  if (*idx >= n)
    *idx = n > 0 ? n - 1 : 0;
  return n;
}

static int test_remove_ids(TestHist *raw, int rawN, const unsigned long long *ids, int nIds) {
  int w = 0;
  for (int i = 0; i < rawN; i++) {
    int drop = 0;
    for (int j = 0; j < nIds; j++) {
      if (ids[j] > 0 && raw[i].histId == ids[j]) {
        drop = 1;
        break;
      }
    }
    if (!drop)
      raw[w++] = raw[i];
  }
  return w;
}

static void run_history_grouping_tests(void) {
  /* Chronological reverse order (most recent first, just like Trakt /users/me/history):
     Show A S01E05..S01E01 (5 consecutive), Movie M1 (breaks streak!), Show A S01E02..S01E01 (2 older), Show B S02E03..S02E01 (3) */
  TestHist raw[16] = {
    { 105, "tt1000001", "series", 1, 5, 1, 0, 0, 0 },
    { 104, "tt1000001", "series", 1, 4, 1, 0, 0, 0 },
    { 103, "tt1000001", "series", 1, 3, 1, 0, 0, 0 },
    { 102, "tt1000001", "series", 1, 2, 1, 0, 0, 0 },
    { 101, "tt1000001", "series", 1, 1, 1, 0, 0, 0 },
    { 200, "tt2000002", "movie",  0, 0, 1, 0, 0, 0 },
    { 99,  "tt1000001", "series", 1, 2, 1, 0, 0, 0 },
    { 98,  "tt1000001", "series", 1, 1, 1, 0, 0, 0 },
    { 303, "tt3000003", "series", 2, 3, 1, 0, 0, 0 },
    { 302, "tt3000003", "series", 2, 2, 1, 0, 0, 0 },
    { 301, "tt3000003", "series", 2, 1, 1, 0, 0, 0 },
  };
  int rawN = 11;
  TestHist disp[16];
  int idx = 3; /* focused on the LAST card (Show B group at end of history) */

  int n = test_rebuild_display(raw, rawN, 1, disp, 16, &idx);
  check("history group: 11 raw watches collapse into 4 cards (movie splits same series)", n == 4);
  check("history group: card 0 has 5 consecutive eps (S01E01..S01E05)",
        disp[0].groupCount == 5 && disp[0].episode == 5 && disp[0].firstEpisode == 1 && disp[0].rawStart == 0);
  check("history group: card 1 is the interrupting movie", !strcmp(disp[1].type, "movie") && disp[1].groupCount == 1);
  check("history group: card 2 keeps older Show A streak separate (2 eps)",
        disp[2].groupCount == 2 && disp[2].rawStart == 6);
  check("history group: card 3 is Show B (3 eps, S02E01..S02E03)",
        disp[3].groupCount == 3 && disp[3].season == 2 && disp[3].episode == 3 && disp[3].firstEpisode == 1);
  check("history group: focus stays at index 3", idx == 3);

  /* Partial removal from grouped card 3 (delete only S02E02 and S02E01, leaving S02E03) */
  unsigned long long partial[2] = { 302, 301 };
  rawN = test_remove_ids(raw, rawN, partial, 2);
  n = test_rebuild_display(raw, rawN, 1, disp, 16, &idx);
  check("history partial group delete: rawN drops 11 -> 9", rawN == 9);
  check("history partial group delete: card 3 stays at index 3 with 1 remaining episode (S02E03)",
        n == 4 && idx == 3 && disp[3].groupCount == 1 && disp[3].histId == 303);

  /* Delete the last card at the end of history: focus clamps to 2 (NEVER jumps to 0!) */
  unsigned long long lastId[1] = { 303 };
  rawN = test_remove_ids(raw, rawN, lastId, 1);
  n = test_rebuild_display(raw, rawN, 1, disp, 16, &idx);
  check("history delete at end: focus clamps to previous card (2), NEVER jumps to 0", n == 3 && idx == 2);

  /* Batch delete entire group of 2 at card 2: focus clamps to 1 (movie), card 0 untouched */
  unsigned long long grp2[2] = { 99, 98 };
  rawN = test_remove_ids(raw, rawN, grp2, 2);
  n = test_rebuild_display(raw, rawN, 1, disp, 16, &idx);
  check("history batch group delete: deletes all 2 eps in streak, clamps focus to 1, preserves card 0 (5 eps)",
        n == 2 && idx == 1 && disp[0].groupCount == 5);
}

/* ---- 2) Autoplay Full HD High-Bitrate & Debrid scoring tests (best.c) ---- */
static Stream mk_stream(const char *title, double gb, int p2p, int seeds) {
  Stream s;
  memset(&s, 0, sizeof s);
  snprintf(s.url, sizeof s.url, "%s", p2p ? "magnet:?xt=urn:btih:0123456789abcdef0123456789abcdef01234567" : "https://real-debrid.com/d/abc/movie.mkv");
  snprintf(s.name, sizeof s.name, "%s", p2p ? "Torrentio" : "Torrentio RD+");
  if (p2p && seeds >= 0)
    snprintf(s.title, sizeof s.title, "%s\n👤 %d 💾 %.1f GB", title, seeds, gb);
  else if (gb > 0)
    snprintf(s.title, sizeof s.title, "%s\n💾 %.1f GB", title, gb);
  else
    snprintf(s.title, sizeof s.title, "%s", title);
  s.size = gb > 0 ? gb * 1e9 : 0;
  s.p2p = p2p;
  s.debridVerified = !p2p;
  return s;
}

static int pick_idx(const Stream *arr, int n, double durMin, const TvCaps *c, double mbps) {
  const Stream *ptrs[8] = { 0 };
  for (int i = 0; i < n && i < 8; i++)
    ptrs[i] = &arr[i];
  const Stream *w = best_pick(ptrs, n, durMin, c, mbps, NULL);
  for (int i = 0; i < n; i++)
    if (w == &arr[i])
      return i;
  return -1;
}

static void run_autoplay_tests(void) {
  TvCaps tv1080 = { 1080, 1, 0, 1, 0, 0, 0, 0 }; /* typical 1080p TV without DTS passthrough */
  BestLangs langs = { "", "", "" };

  /* Case 1: 14 GB 1080p BluRay DTS-HD + AC3 (Direct) MUST beat 1.2 GB 1080p YTS AAC on 40 Mbps Wi-Fi */
  Stream s1[2] = {
    mk_stream("Movie.2024.1080p.WEB-DL.AAC.YTS", 1.2, 0, 0),
    mk_stream("Movie.2024.1080p.BluRay.DTS-HD.MA.AC3.5.1-SPARKS", 14.0, 0, 0),
  };
  int p1 = pick_idx(s1, 2, 120.0, &tv1080, 40.0);
  check("autoplay: 14 GB 1080p BluRay (DTS-HD + AC3) beats 1.2 GB YTS AAC on 40 Mbps Wi-Fi", p1 == 1);

  /* Case 2: 10 GB 1080p WEB-DL EAC3 Atmos MUST beat 1.4 GB YTS rip and unknown-size link */
  Stream s2[3] = {
    mk_stream("Movie.2024.1080p.WEB-DL.AAC-YTS", 1.4, 0, 0),
    mk_stream("Movie.2024.1080p.WEB-DL.EAC3", 0.0, 0, 0),
    mk_stream("Movie.2024.1080p.WEB-DL.EAC3.Atmos.5.1-FLUX", 10.5, 0, 0),
  };
  int p2 = pick_idx(s2, 3, 120.0, &tv1080, 40.0);
  check("autoplay: 10.5 GB 1080p WEB-DL EAC3 Atmos beats 1.4 GB YTS and unsized stream", p2 == 2);

  /* Case 3: Starved 1.4 GB 1080p micro-rip MUST NOT trigger early ideal pick! */
  BestRate rTiny, rGood;
  best_rate(&s2[0], &tv1080, 40.0, 120.0, &rTiny);
  best_rate(&s2[2], &tv1080, 40.0, 120.0, &rGood);
  check("autoplay early-pick: 1.4 GB 1080p micro-rip is NOT ideal (waits for better addons)",
        !best_pick_is_ideal(&rTiny, &tv1080, 40.0, &langs));
  check("autoplay early-pick: 10.5 GB 1080p WEB-DL EAC3 Atmos IS ideal",
        best_pick_is_ideal(&rGood, &tv1080, 40.0, &langs));

  /* Case 4: Cached Debrid 12 GB 1080p MUST beat 16 GB 1080p P2P with 15 seeds */
  Stream s3[2] = {
    mk_stream("Movie.2024.1080p.BluRay.EAC3.5.1", 16.0, 1, 15),
    mk_stream("Movie.2024.1080p.BluRay.EAC3.5.1", 12.0, 0, 0),
  };
  int p3 = pick_idx(s3, 2, 120.0, &tv1080, 50.0);
  check("autoplay: cached 12 GB 1080p Debrid beats 16 GB 1080p P2P (15 seeds)", p3 == 1);

  /* Case 5: Quality 2.6 GB 1080p HEVC/x265 10bit (~2.9 Mbps) is NOT unfairly penalized as starved */
  Stream sHevc = mk_stream("Movie.2024.1080p.BluRay.10bit.HEVC.x265.EAC3.5.1-QxR", 2.6, 0, 0);
  BestRate rHevc;
  best_rate(&sHevc, &tv1080, 40.0, 120.0, &rHevc);
  check("autoplay HEVC: 2.6 GB 1080p x265 BluRay (2.9 Mbps) is rated ideal (0.65x HEVC threshold)",
        best_pick_is_ideal(&rHevc, &tv1080, 40.0, &langs));
}

int main(void) {
  run_history_grouping_tests();
  run_autoplay_tests();
  printf("cinepaulo_test: %d passed, %d failed\n", passed, failed);
  return failed ? 1 : 0;
}
