/* CUSTOM_FORK: Native on-the-fly subtitle translator powered by Cloudflare Workers AI (m2m100-1.2b) */
#ifndef SB_SUBTRANS_H
#define SB_SUBTRANS_H

#include <stddef.h>
#include "core/subs.h"

typedef struct SubTrans SubTrans;

/* Map CinePaulo / ISO-639-2/BCP-47 language code (e.g. "pob", "por", "eng", "spa", "pt-BR")
   into a canonical target code (e.g. "pt-BR", "pt", "en", "es"). Returns 1 on success. */
int subtrans_target_code(const char *lang, char *out, size_t cap);

/* Pure testable batch builder & JSON response parser (used internally and by unit tests). */
char *subtrans_build_batch(const Cue *cues, const int *indices, int count);
int subtrans_parse_response(const char *json, int expectedCount, char **outTexts);

/* Start async translation of `cues[0..n-1]` from optional `sourceLang` (NULL/"auto" -> "en") into `targetLang`
   (e.g. "pob"), prioritizing cues around `startTime` seconds so lines on screen translate immediately. */
SubTrans *subtrans_start_from(const Cue *cues, int n, const char *sourceLang, const char *targetLang, double startTime);
SubTrans *subtrans_start(const Cue *cues, int n, const char *targetLang, double startTime);

/* Poll progress & apply any newly translated cues in-place into `dst[0..dstN-1]` (must match original count).
   Returns:
     0 = still running (check *doneOut / *totalOut; newly translated cues are already patched into dst!)
     1 = completed successfully (all batches finished; *okOut = count translated)
    -1 = failed (no batches succeeded) */
int subtrans_poll(SubTrans *st, Cue *dst, int dstN, int *doneOut, int *totalOut, int *patchedOut);

/* Cancel and release handle (worker thread detaches and frees itself cleanly). */
void subtrans_drop(SubTrans *st);

#endif
