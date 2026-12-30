/* CUSTOM_FORK: Native on-the-fly subtitle translator (free direct TV -> Google Translate gtx, 0% Cloudflare load) */
#ifndef SB_SUBTRANS_H
#define SB_SUBTRANS_H

#include <stddef.h>
#include "core/subs.h"

typedef struct SubTrans SubTrans;

/* Map CinePaulo / ISO-639-2/BCP-47 language code (e.g. "pob", "por", "eng", "spa", "pt-BR")
   into a Google Translate `tl` target code (e.g. "pt-BR", "pt", "en", "es"). Returns 1 on success. */
int subtrans_target_code(const char *lang, char *out, size_t cap);

/* Pure testable batch builder & JSON response parser (used internally and by unit tests). */
char *subtrans_build_batch(const Cue *cues, const int *indices, int count);
int subtrans_parse_response(const char *json, int expectedCount, char **outTexts);

/* Start async translation of `cues[0..n-1]` into `targetLang` (e.g. "pob"), prioritizing cues
   around `startTime` seconds so lines currently on screen appear translated in < 0.5 s. */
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
