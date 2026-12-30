/* CUSTOM_FORK: Automated regression test suite for CinePaulo features:
   1. History consecutive-episode grouping, group range formatting, batch/partial removal & focus preservation
   2. Full HD high-bitrate Autoplay scoring vs starved micro-rips & early-pick guard (best.c)
   3. 3-tier Trakt rating cascade math (Show -> Season avg -> Episode avg)
*/
#include "core/best.h"
#include "core/recs_core.h"
#include "core/stremio.h"
#include "core/subsync.h"
#include "core/subtrans.h"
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

static int test_rebuild_display(const TestHist *raw, int rawN, int groupEps, int dedup, TestHist *out, int maxOut, int *idx) {
  int n = 0;
  if (dedup) {
    for (int i = 0; i < rawN && n < maxOut; i++) {
      int ex = -1;
      for (int k = 0; k < n; k++) {
        if (!strcmp(out[k].imdb, raw[i].imdb) && !strcmp(out[k].type, raw[i].type)) {
          ex = k;
          break;
        }
      }
      if (ex >= 0) {
        out[ex].groupCount++;
        if (raw[i].season > 0 && raw[i].episode > 0) {
          out[ex].firstSeason = raw[i].season;
          out[ex].firstEpisode = raw[i].episode;
        }
        continue;
      }
      TestHist *dst = &out[n++];
      *dst = raw[i];
      dst->rawStart = i;
      dst->groupCount = 1;
      dst->firstSeason = dst->season;
      dst->firstEpisode = dst->episode;
    }
  } else {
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

  int n = test_rebuild_display(raw, rawN, 1, 0, disp, 16, &idx);
  check("history group: 11 raw watches collapse into 4 cards (movie splits same series)", n == 4);
  check("history group: card 0 has 5 consecutive eps (S01E01..S01E05)",
        disp[0].groupCount == 5 && disp[0].episode == 5 && disp[0].firstEpisode == 1 && disp[0].rawStart == 0);
  check("history group: card 1 is the interrupting movie", !strcmp(disp[1].type, "movie") && disp[1].groupCount == 1);
  check("history group: card 2 keeps older Show A streak separate (2 eps)",
        disp[2].groupCount == 2 && disp[2].rawStart == 6);
  check("history group: card 3 is Show B (3 eps, S02E01..S02E03)",
        disp[3].groupCount == 3 && disp[3].season == 2 && disp[3].episode == 3 && disp[3].firstEpisode == 1);
  check("history group: focus stays at index 3", idx == 3);

  /* Dedup mode ("Remove duplicates", mutually exclusive with Group episodes):
     Collapses ALL watches of Show A (even across interrupting movie!) into 1 latest card AND deduplicates repeated movies! */
  TestHist rawDup[16];
  memcpy(rawDup, raw, (size_t)rawN * sizeof *raw);
  rawDup[rawN] = (TestHist){ 190, "tt2000002", "movie", 0, 0, 1, 0, 0, 0 }; /* older rewatch of Movie M1 */
  int ddIdx = 0;
  int nDd = test_rebuild_display(rawDup, rawN + 1, 0, 1, disp, 16, &ddIdx);
  check("history dedup: 12 watches (Show A split + Movie M1 twice + Show B) collapse into 3 unique latest cards",
        nDd == 3);
  check("history dedup: Show A merges all 7 non-consecutive episodes at latest watch (S01E05, histId 105)",
        disp[0].histId == 105 && disp[0].episode == 5 && disp[0].groupCount == 7);
  check("history dedup: Movie M1 keeps only latest watch (histId 200, groupCount 2)",
        disp[1].histId == 200 && disp[1].groupCount == 2);
  check("history dedup: Show B keeps latest watch (S02E03, groupCount 3)",
        disp[2].histId == 303 && disp[2].episode == 3 && disp[2].groupCount == 3);

  /* Partial removal from grouped card 3 (delete only S02E02 and S02E01, leaving S02E03) */
  unsigned long long partial[2] = { 302, 301 };
  rawN = test_remove_ids(raw, rawN, partial, 2);
  n = test_rebuild_display(raw, rawN, 1, 0, disp, 16, &idx);
  check("history partial group delete: rawN drops 11 -> 9", rawN == 9);
  check("history partial group delete: card 3 stays at index 3 with 1 remaining episode (S02E03)",
        n == 4 && idx == 3 && disp[3].groupCount == 1 && disp[3].histId == 303);

  /* Delete the last card at the end of history: focus clamps to 2 (NEVER jumps to 0!) */
  unsigned long long lastId[1] = { 303 };
  rawN = test_remove_ids(raw, rawN, lastId, 1);
  n = test_rebuild_display(raw, rawN, 1, 0, disp, 16, &idx);
  check("history delete at end: focus clamps to previous card (2), NEVER jumps to 0", n == 3 && idx == 2);

  /* Batch delete entire group of 2 at card 2: focus clamps to 1 (movie), card 0 untouched */
  unsigned long long grp2[2] = { 99, 98 };
  rawN = test_remove_ids(raw, rawN, grp2, 2);
  n = test_rebuild_display(raw, rawN, 1, 0, disp, 16, &idx);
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

/* ---- 3) Native FFmpeg Audio-VAD Cross-Correlation tests (subsync_correlate_vad) ---- */
static unsigned vad_rng(unsigned *st) {
  *st = *st * 1664525u + 1013904223u;
  return *st;
}

static void run_audio_vad_tests(void) {
  const double winStarts[3] = { 120.0, 480.0, 960.0 };
  const double winLenS = 40.0;
  const int binsPerWin = 800; /* 50ms bins */
  const double binS = winLenS / (double)binsPerWin;
  unsigned seed = 0xC1AE504Du;

  /* Build a realistic 1200s movie dialogue timeline (~220 cues with irregular speech/pause rhythm) */
  double trueXs[600];
  int nx = 0;
  double t = 20.0;
  while (t < 1160.0 && nx < 300) {
    double dur = 1.1 + (vad_rng(&seed) % 28) * 0.1;  /* 1.1s .. 3.8s line */
    double gap = 0.6 + (vad_rng(&seed) % 65) * 0.1;  /* 0.6s .. 7.0s pause */
    if ((vad_rng(&seed) % 7) == 0)
      gap += 5.5; /* occasional dramatic silence */
    trueXs[2 * nx] = t;
    trueXs[2 * nx + 1] = t + dur;
    nx++;
    t += dur + gap;
  }

  /* Synthesize noisy 50ms VAD speech activity masks across the 3 windows (with 12% dropout + background music noise) */
  unsigned char bins[3 * 800];
  for (int w = 0; w < 3; w++) {
    double ws = winStarts[w];
    for (int b = 0; b < binsPerWin; b++) {
      double bt = ws + (b + 0.5) * binS;
      int speech = 0;
      for (int i = 0; i < nx; i++) {
        if (bt >= trueXs[2 * i] && bt <= trueXs[2 * i + 1]) {
          speech = 1;
          break;
        }
      }
      unsigned r = vad_rng(&seed) % 100;
      int val;
      if (speech) {
        val = (r < 12) ? (35 + (int)(vad_rng(&seed) % 50)) : (175 + (int)(vad_rng(&seed) % 80));
      } else {
        /* non-speech: mostly quiet + occasional music/SFX spike */
        val = (r < 8) ? (120 + (int)(vad_rng(&seed) % 70)) : (int)(vad_rng(&seed) % 42);
      }
      bins[w * binsPerWin + b] = (unsigned char)val;
    }
  }

  /* Case 1: Subtitle shifted by +7.40 s (video = sub * 1.0 + 7.40 => sub = video - 7.40) */
  double subXs[600];
  for (int i = 0; i < nx; i++) {
    subXs[2 * i] = trueXs[2 * i] - 7.40;
    subXs[2 * i + 1] = trueXs[2 * i + 1] - 7.40;
  }
  double outD = 0, outF = 1, outZ = 0;
  float outSc = 0;
  volatile int cancel = 0;
  int ok1 = subsync_correlate_vad(subXs, nx, winStarts, 3, winLenS, bins, binsPerWin, 120.0, &cancel, &outD, &outF,
                                  &outSc, &outZ);
  check("audio-vad +7.40s shift: recovers exact offset within +-0.08s and f=1.0",
        ok1 && fabs(outD - 7.40) <= 0.08 && fabs(outF - 1.0) < 1e-4);

  /* Case 2: Subtitle shifted by -23.25 s (video = sub * 1.0 - 23.25 => sub = video + 23.25) */
  for (int i = 0; i < nx; i++) {
    subXs[2 * i] = trueXs[2 * i] + 23.25;
    subXs[2 * i + 1] = trueXs[2 * i + 1] + 23.25;
  }
  outD = 0; outF = 1; outSc = 0; outZ = 0;
  int ok2 = subsync_correlate_vad(subXs, nx, winStarts, 3, winLenS, bins, binsPerWin, 120.0, &cancel, &outD, &outF,
                                  &outSc, &outZ);
  check("audio-vad -23.25s shift: recovers exact offset within +-0.08s and f=1.0",
        ok2 && fabs(outD - (-23.25)) <= 0.08 && fabs(outF - 1.0) < 1e-4);

  /* Case 3: 25 fps subtitle on 23.976 fps video + +4.50s offset (video = sub * (25/23.976) + 4.50) */
  double trueF = 25.0 / 23.976;
  for (int i = 0; i < nx; i++) {
    subXs[2 * i] = (trueXs[2 * i] - 4.50) / trueF;
    subXs[2 * i + 1] = (trueXs[2 * i + 1] - 4.50) / trueF;
  }
  outD = 0; outF = 1; outSc = 0; outZ = 0;
  int ok3 = subsync_correlate_vad(subXs, nx, winStarts, 3, winLenS, bins, binsPerWin, 120.0, &cancel, &outD, &outF,
                                  &outSc, &outZ);
  check("audio-vad 25->23.976 fps + +4.50s drift: recovers both FPS ratio and offset",
        ok3 && fabs(outF - trueF) < 1e-4 && fabs(outD - 4.50) <= 0.15);

  /* Case 4: Pure random noise (uncorrelated movie/audio) MUST return 0 (no false shift!) */
  unsigned char noiseBins[3 * 800];
  for (int i = 0; i < 3 * binsPerWin; i++)
    noiseBins[i] = (unsigned char)(vad_rng(&seed) % 256);
  outD = 0; outF = 1; outSc = 0; outZ = 0;
  int ok4 = subsync_correlate_vad(subXs, nx, winStarts, 3, winLenS, noiseBins, binsPerWin, 120.0, &cancel, &outD, &outF,
                                  &outSc, &outZ);
  check("audio-vad pure random noise: rejects false match cleanly (returns 0)", ok4 == 0);

  /* Case 5: Already-synced subtitle (d=0.0, f=1.0) MUST stay at 0.00s and NEVER be desynced! */
  outD = 99; outF = 2; outSc = 0; outZ = 0;
  int ok5 = subsync_correlate_vad(trueXs, nx, winStarts, 3, winLenS, bins, binsPerWin, 120.0, &cancel, &outD, &outF,
                                  &outSc, &outZ);
  check("audio-vad already-synced 0.00s subtitle: keeps d=0.0, f=1.0 (never desyncs)",
        ok5 && fabs(outD) < 0.01 && fabs(outF - 1.0) < 1e-4);

  /* Case 6: Single-window mismatch (window 0 matches +12s, windows 1&2 are pure noise) MUST NOT shift! */
  unsigned char oneWinBins[3 * 800];
  memcpy(oneWinBins, noiseBins, sizeof oneWinBins);
  memcpy(oneWinBins, bins, (size_t)binsPerWin);
  for (int i = 0; i < nx; i++) {
    subXs[2 * i] = trueXs[2 * i] - 12.0;
    subXs[2 * i + 1] = trueXs[2 * i + 1] - 12.0;
  }
  outD = 0; outF = 1; outSc = 0; outZ = 0;
  int ok6 = subsync_correlate_vad(subXs, nx, winStarts, 3, winLenS, oneWinBins, binsPerWin, 120.0, &cancel, &outD, &outF,
                                  &outSc, &outZ);
  check("audio-vad single-window false peak: rejected by multi-window consensus", ok6 == 0);
}

/* ---- 4) Native Subtitle Translator unit tests (subtrans) ---- */
static void run_subtrans_tests(void) {
  char tl[16];
  check("subtrans target: pob -> pt-BR", subtrans_target_code("pob", tl, sizeof tl) && !strcmp(tl, "pt-BR"));
  check("subtrans target: por -> pt", subtrans_target_code("por", tl, sizeof tl) && !strcmp(tl, "pt"));
  check("subtrans target: eng -> en", subtrans_target_code("eng", tl, sizeof tl) && !strcmp(tl, "en"));
  check("subtrans target: spl -> es", subtrans_target_code("spl", tl, sizeof tl) && !strcmp(tl, "es"));
  check("subtrans target: empty rejected", !subtrans_target_code("", tl, sizeof tl));

  Cue cues[3] = {
    { 1.0, 3.0, "Kids Next Door,\nbattle stations!" },
    { 4.0, 6.0, "Numbuh One!" },
    { 7.0, 9.5, "Line one\nLine two" },
  };
  int idxs[3] = { 0, 1, 2 };
  char *batch = subtrans_build_batch(cues, idxs, 3);
  check("subtrans batch builder: preserves markers and multiline token",
        batch && strstr(batch, "[#0] Kids Next Door, \xE2\x8F\x8E battle stations!") &&
            strstr(batch, "\n[#1] Numbuh One!") && strstr(batch, "\n[#2] Line one \xE2\x8F\x8E Line two"));
  free(batch);

  const char *mockJson =
      "[[[\"[#0] Turma do Bairro, \xE2\x8F\x8E postos de batalha!\\n\",\"orig\",null,null],"
      "[\"[ # 1 ] Número Um!\\n\",\"orig\",null,null],"
      "[\"[#2] Linha um \xE2\x8F\x8E Linha dois\",\"orig\",null,null]],null,\"en\"]";
  char *outs[3] = { 0 };
  int parsed = subtrans_parse_response(mockJson, 3, outs);
  check("subtrans parser: parses all 3 cues including spaced marker [ # 1 ]", parsed == 3);
  check("subtrans parser: restores newline cleanly in cue 0",
        outs[0] && !strcmp(outs[0], "Turma do Bairro,\npostos de batalha!"));
  check("subtrans parser: cue 1 text exact", outs[1] && !strcmp(outs[1], "Número Um!"));
  check("subtrans parser: cue 2 multiline exact", outs[2] && !strcmp(outs[2], "Linha um\nLinha dois"));
  for (int i = 0; i < 3; i++)
    free(outs[i]);

  const char *workerJson =
      "{\"ok\":true,\"source\":\"en\",\"target\":\"pt\",\"translations\":[\"Olá, tudo bem?\",\"Precisamos ir agora.\"]}";
  char *wOuts[2] = { 0 };
  int wParsed = subtrans_parse_response(workerJson, 2, wOuts);
  check("subtrans parser: parses Cloudflare Workers AI JSON response",
        wParsed == 2 && wOuts[0] && !strcmp(wOuts[0], "Olá, tudo bem?") && wOuts[1] &&
            !strcmp(wOuts[1], "Precisamos ir agora."));
  free(wOuts[0]);
  free(wOuts[1]);

  char *badOuts[2] = { 0 };
  check("subtrans parser: malformed JSON returns 0 safely", subtrans_parse_response("{bad", 2, badOuts) == 0);
}

/* ---- 5) Highlight Approval Priority & Scale Normalizer tests (IMDb -> RT -> TMDB -> Trakt, >= 73%) ---- */
static void run_approval_tests(void) {
  const char *src = NULL;
  /* Priority 1: IMDb overrides RT/TMDB/Trakt */
  RecApproval a1 = { .imdb = 7.4f, .rt = 45.0f, .tmdb = 6.0f, .trakt = 5.5f };
  check("approval: IMDb 7.4 wins priority over RT/TMDB/Trakt -> 74% (>=73% PASS)",
        fabsf(recs_approval_pct(&a1, &src) - 74.0f) < 0.05f && !strcmp(src, "IMDb") && recs_approval_ok(&a1));

  RecApproval a1b = { .imdb = 7.2f, .rt = 92.0f, .tmdb = 8.5f, .trakt = 8.8f };
  check("approval: IMDb 7.2 wins priority and rejects (<73% FAIL) even if RT=92%",
        fabsf(recs_approval_pct(&a1b, &src) - 72.0f) < 0.05f && !strcmp(src, "IMDb") && !recs_approval_ok(&a1b));

  /* Priority 2: Rotten Tomatoes used when IMDb missing */
  RecApproval a2 = { .imdb = 0.0f, .rt = 84.0f, .tmdb = 6.5f, .trakt = 6.0f };
  check("approval: RT 84% fallback when IMDb missing -> 84% (PASS)",
        fabsf(recs_approval_pct(&a2, &src) - 84.0f) < 0.05f && !strcmp(src, "RT") && recs_approval_ok(&a2));

  /* Priority 3: TMDB used when IMDb & RT missing */
  RecApproval a3 = { .imdb = 0.0f, .rt = 0.0f, .tmdb = 7.3f, .trakt = 5.0f };
  check("approval: TMDB 7.3 exact threshold -> 73.0% (PASS)",
        fabsf(recs_approval_pct(&a3, &src) - 73.0f) < 0.05f && !strcmp(src, "TMDB") && recs_approval_ok(&a3));

  /* Priority 4: Trakt used when IMDb, RT & TMDB all missing */
  RecApproval a4 = { .imdb = 0.0f, .rt = 0.0f, .tmdb = 0.0f, .trakt = 7.8f };
  check("approval: Trakt 7.8 final fallback -> 78% (PASS)",
        fabsf(recs_approval_pct(&a4, &src) - 78.0f) < 0.05f && !strcmp(src, "Trakt") && recs_approval_ok(&a4));

  /* All missing -> 0% FAIL */
  RecApproval a0 = { 0 };
  check("approval: no scores -> 0% (FAIL)", recs_approval_pct(&a0, &src) == 0.0f && !recs_approval_ok(&a0));

  /* Multi-scale string parser (1..5 stars, 0..10, 0..100%) */
  check("approval parse: 'IMDb 7.8' -> 78%", fabsf(recs_parse_rating_pct("IMDb 7.8") - 78.0f) < 0.05f);
  check("approval parse: '85%' -> 85%", fabsf(recs_parse_rating_pct("85%") - 85.0f) < 0.05f);
  check("approval parse: '3.7/5' -> 74%", fabsf(recs_parse_rating_pct("3.7/5") - 74.0f) < 0.05f);
  check("approval parse: '72/100' -> 72% (<73%)", fabsf(recs_parse_rating_pct("72/100") - 72.0f) < 0.05f);
  check("approval scale: 4.0 of 5 stars -> 80%", fabsf(recs_score_to_pct(4.0f, 5.0f) - 80.0f) < 0.05f);
}

int main(void) {
  run_history_grouping_tests();
  run_autoplay_tests();
  run_audio_vad_tests();
  run_subtrans_tests();
  run_approval_tests();
  printf("cinepaulo_test: %d passed, %d failed\n", passed, failed);
  return failed ? 1 : 0;
}
