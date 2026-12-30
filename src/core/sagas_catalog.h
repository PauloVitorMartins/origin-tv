/* CUSTOM_FORK: Curated Iconic Film & Series Sagas Catalog (30 Sagas, 189 Cinemeta-Verified Titles, Excl. MCU) */
#ifndef SB_SAGAS_CATALOG_H
#define SB_SAGAS_CATALOG_H

#include "core/stremio.h"

enum {
  SAGA_CAT_ALL = 0,
  SAGA_CAT_FANTASY = 1,   /* Fantasia & Aventura */
  SAGA_CAT_ACTION = 2,    /* Ação & Sci-Fi */
  SAGA_CAT_ANIMATION = 3, /* Animação & Família */
  SAGA_CAT_CLASSICS = 4,  /* Séries, Drama & Clássicos */
  SAGA_CAT_HORROR = 5     /* Terror & Suspense */
};

typedef struct {
  const char *imdb;
  const char *type; /* "movie" or "series" */
  const char *title;
  const char *year;
  const char *note; /* Chronological order / era note */
} SagaTitle;

typedef struct {
  const char *id;
  const char *name;
  const char *subtitle;
  const char *heroImdb; /* Backdrop showcase IMDb ID */
  int category;
  int count;
  const SagaTitle *titles;
} SagaDef;

int sagas_count(void);
const SagaDef *sagas_get(int idx);
void saga_title_to_item(const SagaTitle *t, Item *out);
void saga_progress(const SagaDef *s, int *watchedOut, int *totalOut, int *firstUnwatchedOut);
/* CUSTOM_FORK: OTA Remote Catalog loader (GitHub CDN raw.githubusercontent.com + local cache + compiled fallback) */
void sagas_ota_init(void);
unsigned sagas_ota_version(void);

#endif
