/* CUSTOM_FORK: Native on-the-fly subtitle translator (direct Google Translate gtx, batched & progressive) */
#include "core/subtrans.h"
#include "core/json.h"
#ifndef SB_SUBTRANS_PURE
#include "core/net.h"
#include <pthread.h>
#include <unistd.h>
#endif
#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define ST_BATCH_MAX_CUES 36
#define ST_BATCH_MAX_CHARS 2200

int subtrans_target_code(const char *lang, char *out, size_t cap) {
  if (!out || cap < 4)
    return 0;
  out[0] = 0;
  if (!lang || !*lang)
    return 0;
  char lo[24];
  size_t k = 0;
  for (; lang[k] && k + 1 < sizeof lo; k++)
    lo[k] = (char)tolower((unsigned char)lang[k]);
  lo[k] = 0;
  if (!strcmp(lo, "pob") || !strcmp(lo, "pb") || !strcmp(lo, "pt-br") || !strcmp(lo, "pt_br")) {
    snprintf(out, cap, "pt-BR");
    return 1;
  }
  if (!strcmp(lo, "por") || !strcmp(lo, "pt") || !strcmp(lo, "pt-pt")) {
    snprintf(out, cap, "pt");
    return 1;
  }
  if (!strcmp(lo, "zht") || !strcmp(lo, "zh-tw") || !strcmp(lo, "zh-hant")) {
    snprintf(out, cap, "zh-TW");
    return 1;
  }
  if (!strcmp(lo, "zho") || !strcmp(lo, "chi") || !strcmp(lo, "zhs") || !strcmp(lo, "zh") || !strcmp(lo, "zh-cn")) {
    snprintf(out, cap, "zh-CN");
    return 1;
  }
  if (!strcmp(lo, "spl") || !strcmp(lo, "spa") || !strcmp(lo, "es") || !strncmp(lo, "es-", 3)) {
    snprintf(out, cap, "es");
    return 1;
  }
  if (!strcmp(lo, "eng") || !strcmp(lo, "en") || !strncmp(lo, "en-", 3)) {
    snprintf(out, cap, "en");
    return 1;
  }
  if (!strcmp(lo, "fre") || !strcmp(lo, "fra") || !strcmp(lo, "fr")) {
    snprintf(out, cap, "fr");
    return 1;
  }
  if (!strcmp(lo, "ger") || !strcmp(lo, "deu") || !strcmp(lo, "de")) {
    snprintf(out, cap, "de");
    return 1;
  }
  if (!strcmp(lo, "ita") || !strcmp(lo, "it")) {
    snprintf(out, cap, "it");
    return 1;
  }
  if (!strcmp(lo, "jpn") || !strcmp(lo, "ja")) {
    snprintf(out, cap, "ja");
    return 1;
  }
  if (!strcmp(lo, "kor") || !strcmp(lo, "ko")) {
    snprintf(out, cap, "ko");
    return 1;
  }
  if (!strcmp(lo, "rus") || !strcmp(lo, "ru")) {
    snprintf(out, cap, "ru");
    return 1;
  }
  if (!strcmp(lo, "dut") || !strcmp(lo, "nld") || !strcmp(lo, "nl")) {
    snprintf(out, cap, "nl");
    return 1;
  }
  if (!strcmp(lo, "pol") || !strcmp(lo, "pl")) {
    snprintf(out, cap, "pl");
    return 1;
  }
  if (!strcmp(lo, "tur") || !strcmp(lo, "tr")) {
    snprintf(out, cap, "tr");
    return 1;
  }
  if (!strcmp(lo, "ara") || !strcmp(lo, "ar")) {
    snprintf(out, cap, "ar");
    return 1;
  }
  if (!strcmp(lo, "hin") || !strcmp(lo, "hi")) {
    snprintf(out, cap, "hi");
    return 1;
  }
  if (!strcmp(lo, "ukr") || !strcmp(lo, "uk")) {
    snprintf(out, cap, "uk");
    return 1;
  }
#ifndef SB_SUBTRANS_PURE
  const char *iso2 = subs_lang_iso2(lo);
  if (iso2 && *iso2) {
    snprintf(out, cap, "%s", iso2);
    return 1;
  }
#endif
  if (strlen(lo) == 2 && isalpha((unsigned char)lo[0]) && isalpha((unsigned char)lo[1])) {
    snprintf(out, cap, "%s", lo);
    return 1;
  }
  return 0;
}

static void sb_append(char **buf, size_t *len, size_t *cap, const char *s, size_t n) {
  if (*len + n + 1 > *cap) {
    size_t nc = *cap ? *cap * 2 : 1024;
    while (nc < *len + n + 1)
      nc *= 2;
    char *nb = realloc(*buf, nc);
    if (!nb)
      return;
    *buf = nb;
    *cap = nc;
  }
  memcpy(*buf + *len, s, n);
  *len += n;
  (*buf)[*len] = 0;
}

char *subtrans_build_batch(const Cue *cues, const int *indices, int count) {
  if (!cues || !indices || count <= 0)
    return NULL;
  char *buf = NULL;
  size_t len = 0, cap = 0;
  for (int k = 0; k < count; k++) {
    const char *t = cues[indices[k]].t;
    if (!t)
      t = "";
    char hdr[24];
    int hn = snprintf(hdr, sizeof hdr, "%s[#%d] ", k ? "\n" : "", k);
    sb_append(&buf, &len, &cap, hdr, (size_t)hn);
    for (const char *p = t; *p; p++) {
      if (*p == '\r')
        continue;
      if (*p == '\n') {
        sb_append(&buf, &len, &cap, " \xE2\x8F\x8E ", 5); /* " ⏎ " */
      } else {
        sb_append(&buf, &len, &cap, p, 1);
      }
    }
  }
  return buf;
}

/* Restore "⏎" markers back to '\n' and trim leading/trailing whitespace. */
static char *clean_cue_text(const char *s, size_t n) {
  while (n > 0 && (*s == ' ' || *s == '\t' || *s == '\r' || *s == '\n')) {
    s++;
    n--;
  }
  while (n > 0 && (s[n - 1] == ' ' || s[n - 1] == '\t' || s[n - 1] == '\r' || s[n - 1] == '\n'))
    n--;
  char *out = malloc(n + 1);
  if (!out)
    return NULL;
  size_t o = 0;
  for (size_t i = 0; i < n; ) {
    /* UTF-8 for U+23CE (⏎) is E2 8F 8E */
    if (i + 2 < n && (unsigned char)s[i] == 0xE2 && (unsigned char)s[i + 1] == 0x8F && (unsigned char)s[i + 2] == 0x8E) {
      while (o > 0 && out[o - 1] == ' ')
        o--;
      out[o++] = '\n';
      i += 3;
      while (i < n && s[i] == ' ')
        i++;
    } else if (s[i] == '\r') {
      i++;
    } else {
      out[o++] = s[i++];
    }
  }
  while (o > 0 && (out[o - 1] == ' ' || out[o - 1] == '\n'))
    o--;
  out[o] = 0;
  return out;
}

/* Match `[#123]` (tolerant of optional spaces like `[ # 123 ]`). Returns bytes consumed, or 0 if no match. */
static size_t match_marker(const char *p, int *idxOut) {
  const char *q = p;
  if (*q != '[')
    return 0;
  q++;
  while (*q == ' ')
    q++;
  if (*q != '#')
    return 0;
  q++;
  while (*q == ' ')
    q++;
  if (!isdigit((unsigned char)*q))
    return 0;
  int v = 0;
  while (isdigit((unsigned char)*q)) {
    v = v * 10 + (*q - '0');
    if (v > 100000)
      return 0;
    q++;
  }
  while (*q == ' ')
    q++;
  if (*q != ']')
    return 0;
  q++;
  *idxOut = v;
  return (size_t)(q - p);
}

int subtrans_parse_response(const char *json, int expectedCount, char **outTexts) {
  if (!json || expectedCount <= 0 || !outTexts)
    return 0;
  for (int i = 0; i < expectedCount; i++)
    outTexts[i] = NULL;
  cJSON *root = cJSON_Parse(json);
  if (!root || !cJSON_IsArray(root)) {
    cJSON_Delete(root);
    return 0;
  }
  cJSON *segs = cJSON_GetArrayItem(root, 0);
  if (!cJSON_IsArray(segs)) {
    cJSON_Delete(root);
    return 0;
  }
  char *joined = NULL;
  size_t jlen = 0, jcap = 0;
  const cJSON *seg;
  cJSON_ArrayForEach(seg, segs) {
    const cJSON *tr = cJSON_IsArray(seg) ? cJSON_GetArrayItem(seg, 0) : NULL;
    if (cJSON_IsString(tr) && tr->valuestring)
      sb_append(&joined, &jlen, &jcap, tr->valuestring, strlen(tr->valuestring));
  }
  cJSON_Delete(root);
  if (!joined || !jlen) {
    free(joined);
    return 0;
  }

  /* Scan all [#k] markers and slice text between consecutive markers */
  int found = 0;
  int curIdx = -1;
  const char *segStart = NULL;
  for (const char *p = joined; *p; ) {
    int idx = -1;
    size_t ml = match_marker(p, &idx);
    if (ml > 0 && idx >= 0 && idx < expectedCount) {
      if (curIdx >= 0 && curIdx < expectedCount && segStart && !outTexts[curIdx]) {
        outTexts[curIdx] = clean_cue_text(segStart, (size_t)(p - segStart));
        if (outTexts[curIdx] && outTexts[curIdx][0])
          found++;
      }
      curIdx = idx;
      p += ml;
      segStart = p;
    } else {
      p++;
    }
  }
  if (curIdx >= 0 && curIdx < expectedCount && segStart && !outTexts[curIdx]) {
    outTexts[curIdx] = clean_cue_text(segStart, strlen(segStart));
    if (outTexts[curIdx] && outTexts[curIdx][0])
      found++;
  }
  free(joined);
  return found;
}

#ifndef SB_SUBTRANS_PURE

static char *url_encode_q(const char *s) {
  size_t n = strlen(s);
  char *out = malloc(n * 3 + 4);
  if (!out)
    return NULL;
  static const char hex[] = "0123456789ABCDEF";
  size_t o = 0;
  out[o++] = 'q';
  out[o++] = '=';
  for (size_t i = 0; i < n; i++) {
    unsigned char c = (unsigned char)s[i];
    if ((c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '-' || c == '_' ||
        c == '.' || c == '~') {
      out[o++] = (char)c;
    } else if (c == ' ') {
      out[o++] = '+';
    } else {
      out[o++] = '%';
      out[o++] = hex[c >> 4];
      out[o++] = hex[c & 15];
    }
  }
  out[o] = 0;
  return out;
}

struct SubTrans {
  pthread_mutex_t mu;
  int refs;
  volatile int cancel;
  int done;
  int okBatches;
  int total;
  int doneCount;
  char target[16];
  double startTime;
  Cue *src;          /* private copy of cues */
  char **translated; /* translated[i] != NULL when cue i is ready */
  unsigned char *applied;
};

static void st_unref(SubTrans *st) {
  pthread_mutex_lock(&st->mu);
  int r = --st->refs;
  pthread_mutex_unlock(&st->mu);
  if (r > 0)
    return;
  pthread_mutex_destroy(&st->mu);
  subs_free(st->src, st->total);
  if (st->translated) {
    for (int i = 0; i < st->total; i++)
      free(st->translated[i]);
    free(st->translated);
  }
  free(st->applied);
  free(st);
}

static void *st_worker(void *arg) {
  SubTrans *st = (SubTrans *)arg;
  int n = st->total;
  /* Build priority order: start near current playback position, then finish earlier cues */
  int pivot = 0;
  if (st->startTime > 1.0) {
    for (int i = 0; i < n; i++) {
      if (st->src[i].e >= st->startTime - 5.0) {
        pivot = i;
        break;
      }
    }
  }
  int *order = malloc((size_t)n * sizeof *order);
  if (!order) {
    pthread_mutex_lock(&st->mu);
    st->done = 1;
    pthread_mutex_unlock(&st->mu);
    st_unref(st);
    return NULL;
  }
  int oi = 0;
  for (int i = pivot; i < n; i++)
    order[oi++] = i;
  for (int i = 0; i < pivot; i++)
    order[oi++] = i;

  char url[256];
  snprintf(url, sizeof url, "https://translate.googleapis.com/translate_a/single?client=gtx&sl=auto&tl=%s&dt=t",
           st->target);
  const char *hdr = "Content-Type: application/x-www-form-urlencoded; charset=UTF-8\n"
                    "User-Agent: Mozilla/5.0 (Linux; Android 12; TV) AppleWebKit/537.36 Chrome/120.0.0.0 Safari/537.36";

  void *dnsCache = net_post_cache_new();
  int pos = 0;
  int consecFail = 0;
  while (pos < n && !st->cancel) {
    int bIdx[ST_BATCH_MAX_CUES];
    int bc = 0;
    size_t chars = 0;
    while (pos < n && bc < ST_BATCH_MAX_CUES) {
      int ci = order[pos];
      size_t tl = st->src[ci].t ? strlen(st->src[ci].t) : 0;
      if (bc > 0 && chars + tl + 12 > ST_BATCH_MAX_CHARS)
        break;
      bIdx[bc++] = ci;
      chars += tl + 12;
      pos++;
    }
    char *raw = subtrans_build_batch(st->src, bIdx, bc);
    if (!raw)
      continue;
    char *form = url_encode_q(raw);
    free(raw);
    if (!form)
      continue;

    int status = 0, unsent = 0, dnsGen = 0;
    size_t rlen = 0;
    NetPost np = { .cache = dnsCache };
    unsigned char *resp = net_post_sync(url, hdr, form, strlen(form), &rlen, &status, 12000, &unsent, &dnsGen, &np);
    free(form);
    if (st->cancel) {
      free(resp);
      break;
    }
    int parsed = 0;
    if (resp && status == 200 && rlen > 2) {
      char **outs = calloc((size_t)bc, sizeof *outs);
      if (outs) {
        parsed = subtrans_parse_response((const char *)resp, bc, outs);
        pthread_mutex_lock(&st->mu);
        for (int k = 0; k < bc; k++) {
          if (outs[k] && outs[k][0]) {
            free(st->translated[bIdx[k]]);
            st->translated[bIdx[k]] = outs[k];
            outs[k] = NULL;
          } else {
            free(outs[k]);
          }
        }
        st->doneCount += bc;
        if (parsed > 0)
          st->okBatches++;
        pthread_mutex_unlock(&st->mu);
        free(outs);
      }
      consecFail = 0;
    } else {
      consecFail++;
      pthread_mutex_lock(&st->mu);
      st->doneCount += bc;
      pthread_mutex_unlock(&st->mu);
    }
    free(resp);
    if (consecFail >= 3)
      break;
    /* Gentle 80ms pacing between batches to avoid rate-limiting on long movies */
    if (pos < n && !st->cancel)
      usleep(80000);
  }
  if (dnsCache)
    net_post_cache_free(dnsCache);
  free(order);

  pthread_mutex_lock(&st->mu);
  st->done = 1;
  pthread_mutex_unlock(&st->mu);
  st_unref(st);
  return NULL;
}

SubTrans *subtrans_start(const Cue *cues, int n, const char *targetLang, double startTime) {
  if (!cues || n <= 0)
    return NULL;
  char tl[16];
  if (!subtrans_target_code(targetLang, tl, sizeof tl))
    return NULL;
  SubTrans *st = calloc(1, sizeof *st);
  if (!st)
    return NULL;
  st->src = calloc((size_t)n, sizeof *st->src);
  st->translated = calloc((size_t)n, sizeof *st->translated);
  st->applied = calloc((size_t)n, 1);
  if (!st->src || !st->translated || !st->applied) {
    free(st->src);
    free(st->translated);
    free(st->applied);
    free(st);
    return NULL;
  }
  for (int i = 0; i < n; i++) {
    st->src[i].s = cues[i].s;
    st->src[i].e = cues[i].e;
    st->src[i].t = strdup(cues[i].t ? cues[i].t : "");
  }
  st->total = n;
  st->startTime = startTime;
  snprintf(st->target, sizeof st->target, "%s", tl);
  pthread_mutex_init(&st->mu, NULL);
  st->refs = 2; /* caller + worker */
  pthread_t th;
  if (pthread_create(&th, NULL, st_worker, st) != 0) {
    st->refs = 1;
    st_unref(st);
    return NULL;
  }
  pthread_detach(th);
  return st;
}

int subtrans_poll(SubTrans *st, Cue *dst, int dstN, int *doneOut, int *totalOut, int *patchedOut) {
  if (!st)
    return -1;
  int patched = 0;
  pthread_mutex_lock(&st->mu);
  int lim = dst && dstN < st->total ? dstN : st->total;
  if (dst && lim > 0) {
    for (int i = 0; i < lim; i++) {
      if (!st->applied[i] && st->translated[i]) {
        char *dup = strdup(st->translated[i]);
        if (dup) {
          free(dst[i].t);
          dst[i].t = dup;
          st->applied[i] = 1;
          patched++;
        }
      }
    }
  }
  int done = st->done;
  int okB = st->okBatches;
  if (doneOut)
    *doneOut = st->doneCount;
  if (totalOut)
    *totalOut = st->total;
  pthread_mutex_unlock(&st->mu);
  if (patchedOut)
    *patchedOut = patched;
  if (!done)
    return 0;
  return okB > 0 ? 1 : -1;
}

void subtrans_drop(SubTrans *st) {
  if (!st)
    return;
  st->cancel = 1;
  st_unref(st);
}

#endif
