/* CUSTOM_FORK: Prime Collection #1 — Curated & Chronologically Audited Marvel / MCU Multiverse Catalog (2000–2026) */
#ifndef SB_MCU_CATALOG_H
#define SB_MCU_CATALOG_H

#include "core/stremio.h"

enum {
  MCU_FLAG_MAIN = 1 << 0,   /* Sacred Timeline / Earth-616 official MCU */
  MCU_FLAG_MULTI = 1 << 1,  /* Multiverse / alternate Marvel realities */
  MCU_FLAG_BRIDGE = (1 << 0) | (1 << 1) /* Official Multiverse Saga portals linking 616 & alternate Earths */
};

enum {
  MCU_MODE_COMPLETE = 0, /* Linha Multiversal Completa (all titles interleaved chronologically) */
  MCU_MODE_MAIN = 1,     /* Universo Principal (MCU 616 Sacred Timeline) */
  MCU_MODE_MULTI = 2     /* Navegando o Multiverso (alternate realities & portals) */
};

enum {
  MCU_MEDIA_ALL = 0,    /* Filmes e Séries */
  MCU_MEDIA_MOVIES = 1, /* Só Filmes (+ Especiais) */
  MCU_MEDIA_SERIES = 2  /* Só Séries */
};

typedef struct {
  const char *imdb;
  const char *type;         /* "movie" or "series" */
  const char *title;        /* PT-BR / localized display title */
  const char *releaseYear;  /* e.g. "2011" or "2015–2018" */
  const char *timelineYear; /* Chronological story era, e.g. "1943–1945", "1962", "2024", "Fora do Tempo" */
  const char *universe;     /* e.g. "Terra-616", "Terra-10005", "Terra-96283", "TVA" */
  const char *era;          /* e.g. "Saga do Infinito · Fase 1", "Trilogia Sam Raimi" */
  unsigned flags;           /* MCU_FLAG_MAIN | MCU_FLAG_MULTI */
} McuEntry;

int mcu_catalog_total(void);
int mcu_catalog_filter(int mode, int media, const McuEntry **out, int max);
void mcu_entry_to_item(const McuEntry *e, Item *out);
void mcu_catalog_progress(int mode, int media, int *watchedOut, int *totalOut, int *firstUnwatchedIdxOut);

#endif
