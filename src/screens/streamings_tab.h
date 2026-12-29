/* CUSTOM_FORK: Streaming Hubs, Dedicated Platform Tabs & Brazilian Novelas Screen */
#ifndef SB_STREAMINGS_TAB_H
#define SB_STREAMINGS_TAB_H
#include "core/app.h"

enum {
  ST_MODE_HUB = -1,       /* Unified 7-platform Streamings hub */
  ST_MODE_NETFLIX = 0,
  ST_MODE_APPLE = 1,
  ST_MODE_MAX = 2,
  ST_MODE_PRIME = 3,
  ST_MODE_DISNEY = 4,
  ST_MODE_GLOBOPLAY = 5,
  ST_MODE_PARAMOUNT = 6,
  ST_MODE_NOVELAS = 7     /* Dedicated Brazilian Novelas tab (Classic + Modern + TMDB Infinite) */
};

extern Screen streamingsTabScreen;
void streamings_tab_set_mode(int mode);
int streamings_tab_mode(void);
void streamings_tab_from_bar(void);

#endif
