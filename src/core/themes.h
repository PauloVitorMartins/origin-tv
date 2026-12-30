/* CUSTOM_FORK: Lightweight 60fps seasonal themes (Christmas, New Year, Halloween) for Origin+ */
#ifndef SB_THEMES_H
#define SB_THEMES_H

enum {
  THEME_OFF = 0,
  THEME_CHRISTMAS = 1,
  THEME_NEWYEAR = 2,
  THEME_HALLOWEEN = 3,
  THEME_VALENTINE = 4
};

void themes_init(void);
void themes_tick(float dt);
void themes_draw(void);
int themes_active(void); /* resolves "auto" using local calendar date */

#endif
