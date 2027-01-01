/* "Who's watching?" (see profiles.h). At launch it sits over a Home already built for the last profile, so choosing
   that one again costs one press and nothing else; another profile comes back from this device's kept copy. */
#include "core/kids.h"
#include "core/cloudsync.h" /* CUSTOM_FORK */
#include "core/kidslock.h"
#include "core/net.h" /* CUSTOM_FORK: Avatar Hub API client */
#include "core/stprof.h"
#include "core/recs.h"
#include "core/json.h"
#include "screens/player.h"
#include "screens/btrailer.h"
#include "screens/phone.h"
#include <stdlib.h>

#include "core/tmdb.h"
#include "core/form.h"
#include "core/touch.h"
#include <SDL2/SDL.h>
#include "screens/profiles.h"
#include "screens/trakt_gate.h" /* CUSTOM_FORK: mandatory Trakt onboarding gate per profile */
#include "core/traktrows.h" /* CUSTOM_FORK: check Trakt status on Back so Profiles exits cleanly when unlinked */
#include "screens/splash.h" /* CUSTOM_FORK: CinePaulo top wordmark on profile picker */
#include "screens/login.h"
#include "screens/board.h"
#include "core/app.h"
#include "core/keys.h"
#include "core/hit.h"
#include "core/i18n.h"
#include "core/nuvio.h"
#include "core/prof.h"
#include "core/sync.h"
#include "core/stremio.h"
#include "core/store.h"
#include "ui/gfx.h"
#include "ui/glass.h" /* CUSTOM_FORK: Origin native Liquid Glass shell & specular rim */
#include "ui/icon.h" /* CUSTOM_FORK: crisp monochrome icons in profile editor & avatar gallery */
#include "ui/img.h"
#include "ui/orbs.h" /* CUSTOM_FORK: Origin native reactive ambient light orbs */
#include "ui/text.h"
#include "ui/widgets.h"
#include "ui/sound.h" /* CUSTOM_FORK: tactile audio feedback for profile reorder */
#include "ui/osk.h"
#include <strings.h>
#include <math.h>
#include <stdio.h>
#include <string.h>
#include "platform/plat.h"

#define MAXP 8
#define AV_MAX_CATS 16
#define AV_MAX_ITEMS 480
#define AV_COLS 6

typedef struct {
  char id[32];
  char label[48];
  int isMine;
  int count;
} AvCat;

typedef struct {
  char name[64];
  char url[512];
} AvItem;

static const unsigned EDIT_COLORS[6] = { 0x1E88E5, 0xE53935, 0x43A047, 0x8E24AA, 0xFB8C00, 0x00ACC1 };

static struct {
  int open, was, mode, idx, pinMode, addMode, pad, busy;
  int direct, setPin, rename, syncMode, syncBtn; /* CUSTOM_FORK: syncBtn: 0=tiles, 1=Cloud Sync, 2=Edit, 3=Reorder */
  int editPickMode, reorderMode, holdOk;
  double holdAt;
  char addName[256];
  Osk osk;
  double at, outAt;
  char pin[12], pinFirst[12], err[96]; /* pinFirst: the PIN being chosen, typed once and waiting to be typed again */
  void (*onPin)(int); /* the pad only proves the PIN (to remove a profile, say): this runs with the profile's index */
  /* what the pad does with a complete PIN, when it is not the profile's own to prove: done(ok, why) says how it went (a
     failure keeps the pad open for another try). NULL: the profile's PIN is checked (prof_verify_pin) */
  void (*submit)(int index, const char *pin, NvDoneCb done, void *ud);
  int kids; /* the pad is the Kids mode's parent PIN (it is also drawn and driven while the Kids browser is up) */
  NvProfile pinFor;
  float foc[MAXP];
  Orbs orbs; /* CUSTOM_FORK: living reactive ambient atmosphere */
  Pill dockPill; /* CUSTOM_FORK: gliding Liquid Glass focus pill for unified action dock */
  float dockA;
  void (*back)(void); /* opened by the profile panel: Back out of the pad or the form returns there */
  double shakeAt; /* a wrong PIN: the message shakes */
} P;

/* CUSTOM_FORK: Visual Profile Editor + Netflix/Xbox-Style 6-column Avatar Gallery state */
static struct {
  int mode;           /* 0=off, 1=editor modal, 2=avatar gallery, 3=name OSK, 4=manual URL OSK */
  int returnToPicker; /* 1=return to "Who's watching?", 0=close overlay back to Settings */
  int directAvatar;   /* 1=opened directly to gallery from Settings */
  int profId;
  int row;            /* 0=Avatar, 1=Name, 2=Color, 3=PIN, 4=Save */
  int colorIdx;       /* 0..5 */
  int hasPin;
  int pinDirty;       /* 0=unchanged, 1=new PIN, 2=removed */
  char newPin[12];
  char name[64];
  char avatar[512];
  char draft[512];
  char err[96];

  /* Avatar Gallery */
  int gZone;          /* 0=category chips, 1=6-col grid */
  int catIdx;
  int nCats;
  AvCat cats[AV_MAX_CATS];
  int catsLoaded, catsLoading;
  int gIdx;
  int nItems;
  int totalItems;
  int page;
  int hasMore;
  int loading;
  unsigned reqGen;
  float scrollY, targetScrollY;
  float chipScrollX, targetChipScrollX;
  float gFoc;
  AvItem *items;
} PE;
static Screen overlay;
static void kids_applied(int id);
static void kids_submit(int index, const char *pin, NvDoneCb done, void *ud);
static void avatar_release_tab_textures(void);

int profiles_is_open(void) {
  return P.open;
}
static void close_now(void) {
  if (!P.open)
    return;
  P.open = 0;
  P.editPickMode = 0;
  P.reorderMode = 0;
  P.holdOk = 0;
  PE.mode = 0;
  PE.reqGen++;
  PE.catsLoading = 0;
  PE.loading = 0;
  avatar_release_tab_textures();
  free(PE.items);
  PE.items = NULL;
  PE.nItems = 0;
  P.outAt = app_now();
  if (app_overlay == &overlay)
    app_overlay = NULL;
}

/* CUSTOM_FORK: Bidirectional TV -> Cloud Sync helper for any profile metadata update */
static void push_profile_meta_by_id(int profileId, const char *pinPlain) {
  if (!cloudsync_connected() || !prof_local() || profileId < 1 || profileId > SP_MAX)
    return;
  NvProfile p;
  for (int i = 0; i < prof_count(); i++) {
    if (prof_get(i, &p) && p.index == profileId) {
      cloudsync_push_profile_meta(profileId, p.name, p.color, p.avatar, pinPlain);
      return;
    }
  }
}

/* ---- CUSTOM_FORK: Visual Profile Editor + Netflix/Xbox-Style 6-column Avatar Gallery ---- */
static void url_enc_param(char *dst, size_t cap, const char *src) {
  size_t w = 0;
  for (const unsigned char *p = (const unsigned char *)src; p && *p && w + 4 < cap; p++) {
    unsigned char c = *p;
    if ((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '-' || c == '_' || c == '.') {
      dst[w++] = (char)c;
    } else {
      static const char hex[] = "0123456789ABCDEF";
      dst[w++] = '%';
      dst[w++] = hex[(c >> 4) & 15];
      dst[w++] = hex[c & 15];
    }
  }
  dst[w] = 0;
}

static void avatar_load_cat(int catIdx, int page);

static void on_avatar_cats(int st, const unsigned char *body, size_t len, void *ud) {
  (void)len;
  unsigned gen = (unsigned)(uintptr_t)ud;
  PE.catsLoading = 0;
  if (gen != PE.reqGen || !P.open)
    return;
  PE.nCats = 0;
  if (st == 200 && body) {
    cJSON *j = net_json(body);
    const cJSON *arr = js_arr(j, "categories"), *c;
    cJSON_ArrayForEach(c, arr) {
      if (PE.nCats >= AV_MAX_CATS - 1)
        break;
      const char *id = js_str(c, "id", "");
      const char *lbl = js_str(c, "label", id);
      int cnt = (int)js_num(c, "count", 0);
      if (!*id)
        continue;
      AvCat *dst = &PE.cats[PE.nCats++];
      memset(dst, 0, sizeof *dst);
      snprintf(dst->id, sizeof dst->id, "%s", id);
      snprintf(dst->label, sizeof dst->label, "%s", lbl);
      dst->isMine = !strcmp(js_str(c, "group", ""), "mine") || !strcmp(id, "mine");
      dst->count = cnt;
    }
    net_json_free(j);
  }
  /* Always append Manual URL chip at the end */
  if (PE.nCats < AV_MAX_CATS) {
    AvCat *u = &PE.cats[PE.nCats++];
    memset(u, 0, sizeof *u);
    snprintf(u->id, sizeof u->id, "__url");
    snprintf(u->label, sizeof u->label, "%s", T("Manual URL"));
  }
  PE.catsLoaded = 1;
  /* Start on "★ Meus Avatares" if non-empty, otherwise jump straight to first non-empty community pack */
  int pick = 0;
  if (PE.nCats > 1 && PE.cats[0].isMine && PE.cats[0].count == 0)
    pick = 1;
  PE.catIdx = pick;
  if (PE.nCats > 0 && strcmp(PE.cats[pick].id, "__url") != 0)
    avatar_load_cat(pick, 0);
}

static void on_avatar_items(int st, const unsigned char *body, size_t len, void *ud) {
  (void)len;
  unsigned gen = (unsigned)(uintptr_t)ud;
  if (gen != PE.reqGen || !P.open)
    return;
  PE.loading = 0;
  if (st != 200 || !body)
    return;
  cJSON *j = net_json(body);
  if (cJSON_IsObject(j)) {
    PE.totalItems = (int)js_num(j, "total", 0);
    PE.hasMore = js_bool(j, "hasMore", 0);
    const cJSON *arr = js_arr(j, "items"), *it;
    if (!PE.items)
      PE.items = calloc(AV_MAX_ITEMS, sizeof(AvItem));
    if (PE.items) {
      cJSON_ArrayForEach(it, arr) {
        if (PE.nItems >= AV_MAX_ITEMS)
          break;
        const char *u = js_str(it, "url", "");
        const char *nm = js_str(it, "name", "");
        if (!*u)
          continue;
        snprintf(PE.items[PE.nItems].url, sizeof PE.items[0].url, "%s", u);
        snprintf(PE.items[PE.nItems].name, sizeof PE.items[0].name, "%s", nm);
        PE.nItems++;
      }
    }
    if (PE.nItems >= AV_MAX_ITEMS)
      PE.hasMore = 0;
  }
  net_json_free(j);
}

/* CUSTOM_FORK: Free loaded avatar textures from previous category/tab to prevent RAM spikes on TVs */
static void avatar_release_tab_textures(void) {
  if (!PE.items || PE.nItems <= 0)
    return;
  int ph = form_touch();
  int cols = ph ? 3 : AV_COLS;
  float padX = ph ? 18.0f : 90.0f;
  float gap = ph ? 14.0f : 34.0f;
  float cell = ph ? (SB_W - padX * 2.0f - gap * (cols - 1)) / cols : 206.0f;
  float rad = cell * 0.21f;
  int reqD = (int)(cell + 0.5f);
  for (int i = 0; i < PE.nItems; i++) {
    if (PE.items[i].url[0])
      img_drop_shaped(PE.items[i].url, reqD, reqD, rad, 1);
  }
  img_release_unused(img_budget_mb() / 2);
}

static void avatar_load_cat(int catIdx, int page) {
  if (catIdx < 0 || catIdx >= PE.nCats || !strcmp(PE.cats[catIdx].id, "__url"))
    return;
  PE.catIdx = catIdx;
  if (page == 0) {
    avatar_release_tab_textures();
    PE.reqGen++;
    PE.nItems = 0;
    PE.totalItems = PE.cats[catIdx].count;
    PE.gIdx = 0;
    PE.page = 0;
    PE.hasMore = 0;
    PE.scrollY = PE.targetScrollY = 0;
  } else {
    PE.page = page;
  }
  PE.loading = 1;
  char base[320], enc[96], url[512];
  cloudsync_base_url(base, sizeof base);
  url_enc_param(enc, sizeof enc, PE.cats[catIdx].id);
  snprintf(url, sizeof url, "%s/api/avatars?cat=%s&page=%d&limit=60", base, enc, page);
  if (!net_get(url, on_avatar_items, (void *)(uintptr_t)PE.reqGen))
    PE.loading = 0;
}

static void avatar_gallery_open(void) {
  PE.mode = 2;
  PE.gZone = 1;
  PE.err[0] = 0;
  PE.gFoc = 0;
  if (!PE.items)
    PE.items = calloc(AV_MAX_ITEMS, sizeof(AvItem));
  if (!PE.catsLoaded && !PE.catsLoading) {
    PE.reqGen++;
    PE.catsLoading = 1;
    char base[320], url[420];
    cloudsync_base_url(base, sizeof base);
    snprintf(url, sizeof url, "%s/api/avatars?cat=list", base);
    if (!net_get(url, on_avatar_cats, (void *)(uintptr_t)PE.reqGen))
      PE.catsLoading = 0;
  } else if (PE.catsLoaded && PE.nItems == 0 && PE.nCats > 0) {
    int pick = (PE.nCats > 1 && PE.cats[0].isMine && PE.cats[0].count == 0) ? 1 : 0;
    avatar_load_cat(pick, 0);
  }
}

static void edit_open_for(int profileId, int returnToPicker, int directAvatar) {
  NvProfile p;
  int found = 0;
  for (int i = 0; i < prof_count(); i++) {
    if (prof_get(i, &p) && p.index == profileId) {
      found = 1;
      break;
    }
  }
  if (!found)
    return;
  PE.profId = profileId;
  PE.returnToPicker = returnToPicker;
  PE.directAvatar = directAvatar;
  PE.row = 0;
  PE.pinDirty = 0;
  PE.newPin[0] = 0;
  PE.hasPin = p.pin;
  PE.err[0] = 0;
  snprintf(PE.name, sizeof PE.name, "%s", p.name);
  snprintf(PE.avatar, sizeof PE.avatar, "%s", p.avatar);
  PE.colorIdx = 0;
  for (int i = 0; i < 6; i++)
    if ((p.color & 0xFFFFFFu) == EDIT_COLORS[i])
      PE.colorIdx = i;
  if (directAvatar)
    avatar_gallery_open();
  else
    PE.mode = 1;
}

static void edit_pin_submit(int index, const char *pin, NvDoneCb done, void *ud) {
  (void)index;
  snprintf(PE.newPin, sizeof PE.newPin, "%s", pin ? pin : "");
  PE.hasPin = PE.newPin[0] != 0;
  PE.pinDirty = PE.hasPin ? 1 : 2;
  P.pinMode = 0;
  P.setPin = 0;
  P.submit = NULL;
  P.onPin = NULL;
  if (done)
    done(1, NULL, ud);
  toast(T("PIN ready — press Save changes"), 2200, NULL);
}

static void edit_save(void) {
  char nm[64];
  snprintf(nm, sizeof nm, "%s", PE.name);
  size_t len = strlen(nm);
  while (len && nm[len - 1] == ' ')
    nm[--len] = 0;
  if (!len) {
    snprintf(PE.err, sizeof PE.err, "%s", T("Enter a name"));
    return;
  }
  NvProfile orig;
  int hadOrig = 0;
  for (int i = 0; i < prof_count(); i++)
    if (prof_get(i, &orig) && orig.index == PE.profId) {
      hadOrig = 1;
      break;
    }
  if (!hadOrig || strcmp(orig.name, nm) != 0) {
    if (!prof_rename(PE.profId, nm)) {
      snprintf(PE.err, sizeof PE.err, "%s", T("Another profile has that name"));
      return;
    }
  }
  unsigned col = EDIT_COLORS[PE.colorIdx];
  prof_color_set(PE.profId, col);
  prof_avatar_set(PE.profId, PE.avatar);
  const char *pinPush = NULL;
  if (PE.pinDirty == 1) {
    prof_pin_set(PE.profId, PE.newPin);
    pinPush = PE.newPin;
  } else if (PE.pinDirty == 2) {
    prof_pin_set(PE.profId, "");
    pinPush = "";
  }
  cloudsync_push_profile_meta(PE.profId, nm, col, PE.avatar, pinPush);
  sound_play(SND_TOGGLE);
  toast(T(cloudsync_connected() ? "Profile saved & synced!" : "Profile saved!"), 2400, NULL);
  PE.mode = 0;
  P.editPickMode = 0;
  if (!PE.returnToPicker)
    close_now();
}

static void pe_open_text(int textMode, const char *initial) {
  PE.mode = textMode;
  PE.err[0] = 0;
  snprintf(PE.draft, sizeof PE.draft, "%s", initial ? initial : "");
  if (osk_system()) {
    osk_system_open(PE.draft, textMode == 3 ? KB_NAME : KB_TEXT);
    return;
  }
  osk_open(&P.osk);
  P.osk.shift = textMode == 3 && !PE.draft[0];
}

static void pe_text_submit(void) {
  size_t n = strlen(PE.draft);
  while (n && PE.draft[n - 1] == ' ')
    PE.draft[--n] = 0;
  if (PE.mode == 3) {
    if (!n) {
      snprintf(PE.err, sizeof PE.err, "%s", T("Enter a name"));
      return;
    }
    snprintf(PE.name, sizeof PE.name, "%s", PE.draft);
    osk_close(&P.osk);
    if (osk_system())
      nkb_close();
    PE.mode = 1;
    sound_play(SND_TOGGLE);
    return;
  }
  if (PE.mode == 4) {
    snprintf(PE.avatar, sizeof PE.avatar, "%s", PE.draft);
    osk_close(&P.osk);
    if (osk_system())
      nkb_close();
    if (PE.directAvatar) {
      prof_avatar_set(PE.profId, PE.avatar);
      push_profile_meta_by_id(PE.profId, NULL);
      toast(T(PE.avatar[0] ? "Profile avatar updated" : "Profile avatar cleared"), 2200, NULL);
      close_now();
    } else {
      PE.mode = 1;
    }
    sound_play(SND_TOGGLE);
  }
}

static void pe_pick_avatar(int idx) {
  if (!PE.items || idx < 0 || idx >= PE.nItems)
    return;
  snprintf(PE.avatar, sizeof PE.avatar, "%s", PE.items[idx].url);
  sound_play(SND_TOGGLE);
  if (PE.directAvatar) {
    prof_avatar_set(PE.profId, PE.avatar);
    push_profile_meta_by_id(PE.profId, NULL);
    toast(T(cloudsync_connected() ? "Avatar updated & synced!" : "Profile avatar updated"), 2400, NULL);
    close_now();
  } else {
    PE.mode = 1;
    toast(T("Avatar selected!"), 1600, NULL);
  }
}

static void pe_act_row(int row) {
  PE.row = row;
  PE.err[0] = 0;
  if (row == 0) {
    sound_play(SND_TOGGLE);
    avatar_gallery_open();
  } else if (row == 1) {
    pe_open_text(3, PE.name);
  } else if (row == 2) {
    PE.colorIdx = (PE.colorIdx + 1) % 6;
    sound_focus();
  } else if (row == 3) {
    NvProfile p;
    memset(&p, 0, sizeof p);
    p.index = PE.profId;
    snprintf(p.name, sizeof p.name, "%s", PE.name);
    P.pinFor = p;
    P.setPin = 1;
    P.pinMode = 1;
    P.pad = 0;
    P.pin[0] = P.pinFirst[0] = 0;
    P.err[0] = 0;
    P.submit = edit_pin_submit;
    P.onPin = NULL;
  } else if (row == 4) {
    edit_save();
  }
}

static int pe_key(int k) {
  if (PE.mode == 3 || PE.mode == 4) {
    if (k == K_BACK && (!PE.draft[0] || osk_system() || !P.osk.open)) {
      osk_close(&P.osk);
      if (osk_system())
        nkb_close();
      PE.err[0] = 0;
      PE.mode = (PE.mode == 4) ? 2 : 1;
      return 1;
    }
    if (osk_system()) {
      if (k == K_OK && nkb_on() && !SDL_IsTextInputActive() && (!PE.draft[0] || PE.err[0]))
        osk_system_open(PE.draft, PE.mode == 3 ? KB_NAME : KB_TEXT);
      else if (k == K_OK) {
        if (nkb_on())
          nkb_close();
        PE.err[0] = 0;
        pe_text_submit();
      }
      return 1;
    }
#if SB_WINDOWED
    if (k == K_OK && plat_text_input() && !app_ptr_pressing()) {
      PE.err[0] = 0;
      pe_text_submit();
      return 1;
    }
#endif
    PE.err[0] = 0;
    if (osk_key(&P.osk, k, PE.draft, PE.mode == 3 ? 21 : sizeof PE.draft - 1) == 2)
      pe_text_submit();
    return 1;
  }

  if (PE.mode == 1) { /* Visual Profile Editor modal */
    if (k == K_BACK) {
      PE.mode = 0;
      if (!PE.returnToPicker)
        close_now();
      return 1;
    }
    if (k == K_UP && PE.row > 0) {
      PE.row--;
      sound_focus();
    } else if (k == K_DOWN && PE.row < 4) {
      PE.row++;
      sound_focus();
    } else if (k == K_LEFT) {
      if (PE.row == 2) {
        PE.colorIdx = (PE.colorIdx + 5) % 6;
        sound_focus();
      } else if (PE.row == 3 && PE.hasPin) {
        PE.hasPin = 0;
        PE.pinDirty = 2;
        sound_play(SND_TOGGLE);
        toast(T("PIN will be removed when saved"), 2000, NULL);
      }
    } else if (k == K_RIGHT) {
      if (PE.row == 2) {
        PE.colorIdx = (PE.colorIdx + 1) % 6;
        sound_focus();
      } else if (PE.row == 3 && PE.hasPin) {
        PE.hasPin = 0;
        PE.pinDirty = 2;
        sound_play(SND_TOGGLE);
        toast(T("PIN will be removed when saved"), 2000, NULL);
      }
    } else if (k == K_OK) {
      pe_act_row(PE.row);
    }
    return 1;
  }

  if (PE.mode == 2) { /* 6-column Netflix/Xbox Avatar Gallery */
    if (k == K_BACK) {
      if (PE.directAvatar)
        close_now();
      else
        PE.mode = 1;
      return 1;
    }
    if (PE.gZone == 0) { /* Category chips bar */
      if (k == K_LEFT && PE.catIdx > 0) {
        PE.catIdx--;
        sound_focus();
        if (strcmp(PE.cats[PE.catIdx].id, "__url") != 0)
          avatar_load_cat(PE.catIdx, 0);
        else {
          avatar_release_tab_textures();
          free(PE.items);
          PE.items = NULL;
          PE.nItems = 0;
          PE.hasMore = 0;
        }
      } else if (k == K_RIGHT && PE.catIdx + 1 < PE.nCats) {
        PE.catIdx++;
        sound_focus();
        if (strcmp(PE.cats[PE.catIdx].id, "__url") != 0)
          avatar_load_cat(PE.catIdx, 0);
        else {
          avatar_release_tab_textures();
          free(PE.items);
          PE.items = NULL;
          PE.nItems = 0;
          PE.hasMore = 0;
        }
      } else if (k == K_DOWN) {
        if (PE.nItems > 0 && strcmp(PE.cats[PE.catIdx].id, "__url") != 0) {
          PE.gZone = 1;
          sound_focus();
        }
      } else if (k == K_OK) {
        if (PE.catIdx >= 0 && PE.catIdx < PE.nCats && !strcmp(PE.cats[PE.catIdx].id, "__url")) {
          pe_open_text(4, PE.avatar);
        } else if (PE.nItems > 0) {
          PE.gZone = 1;
          sound_focus();
        }
      }
      return 1;
    }
    /* Grid navigation */
    int cols = form_touch() ? 3 : AV_COLS;
    if (PE.nItems == 0) {
      if (k == K_UP || k == K_LEFT || k == K_RIGHT)
        PE.gZone = 0;
      return 1;
    }
    if (PE.gIdx >= PE.nItems)
      PE.gIdx = PE.nItems - 1;
    int r = PE.gIdx / cols, c = PE.gIdx % cols;
    if (k == K_LEFT && c > 0) {
      PE.gIdx--;
      sound_focus();
    } else if (k == K_RIGHT && c + 1 < cols && PE.gIdx + 1 < PE.nItems) {
      PE.gIdx++;
      sound_focus();
    } else if (k == K_UP) {
      if (r == 0) {
        PE.gZone = 0;
        sound_focus();
      } else {
        PE.gIdx -= cols;
        sound_focus();
      }
    } else if (k == K_DOWN) {
      if (PE.gIdx + cols < PE.nItems) {
        PE.gIdx += cols;
        sound_focus();
      } else if ((r + 1) * cols < PE.nItems) {
        PE.gIdx = PE.nItems - 1;
        sound_focus();
      }
      int totalRows = (PE.nItems + cols - 1) / cols;
      int curRow = PE.gIdx / cols;
      if (PE.hasMore && !PE.loading && curRow >= totalRows - 2)
        avatar_load_cat(PE.catIdx, PE.page + 1);
    } else if (k == K_OK) {
      pe_pick_avatar(PE.gIdx);
    }
    return 1;
  }
  return 0;
}

static void h_pe_row_foc(int r, int b) { (void)b; PE.row = r; }
static void h_pe_row_act(int r, int b) { (void)b; pe_act_row(r); }
static void h_pe_col_act(int c, int b) { (void)b; PE.row = 2; PE.colorIdx = c; sound_focus(); }
static void h_pe_cat_foc(int i, int b) { (void)b; PE.gZone = 0; PE.catIdx = i; }
static void h_pe_cat_act(int i, int b) {
  (void)b;
  PE.catIdx = i;
  if (i >= 0 && i < PE.nCats && !strcmp(PE.cats[i].id, "__url"))
    pe_open_text(4, PE.avatar);
  else {
    PE.gZone = 0;
    avatar_load_cat(i, 0);
  }
}
static void h_pe_av_foc(int i, int b) { (void)b; PE.gZone = 1; PE.gIdx = i; }
static void h_pe_av_act(int i, int b) { (void)b; pe_pick_avatar(i); }
static void h_pe_text_field(int a, int b) {
  (void)a;
  (void)b;
  if (P.open && (PE.mode == 3 || PE.mode == 4))
    osk_system_open(PE.draft, PE.mode == 3 ? KB_NAME : KB_TEXT);
}
static void h_pe_text_save(int a, int b) {
  (void)a;
  (void)b;
  if (P.open && (PE.mode == 3 || PE.mode == 4)) {
    nkb_close();
    pe_text_submit();
  }
}

static void pe_draw(void) {
  int ph = form_touch();
  if (PE.mode == 3 || PE.mode == 4) { /* Name or Manual Avatar URL input */
    float bar = phone_top_inset() + PH_TOPBAR / 2;
    float kw = ph ? fminf(SB_W - 32, 440) : 10 * 76 + 9 * 8;
    float fx = SB_W / 2 - kw / 2, fy = ph ? bar + PH_TOPBAR / 2 + 12 : 270, fh = ph ? 52 : 92;
    char shown[528];
    snprintf(shown, sizeof shown, "%s|", PE.draft);
    text_draw(PE.mode == 3 ? T("Profile name") : T("Profile avatar URL"), SB_W / 2,
              ph ? bar - text_line_height(22) / 2.0f : 130, ph ? 22 : 56, 700, WHITE_A(255), -0.5f, ph ? SB_W - 128 : 0,
              ALIGN_CENTER);
    if (PE.mode == 4)
      text_draw(T("Direct PNG/JPG URL (leave empty to use initial)"), SB_W / 2, ph ? fy - 24 : fy - 42, ph ? 13 : 22,
                500, WHITE_A(165), 0, SB_W - 64, ALIGN_CENTER);
    gfx_rrect(fx, fy, kw, fh, ph ? 12 : 20, WHITE_A(26));
    text_draw(shown, SB_W / 2, fy + fh / 2 - text_line_height(ph ? 18 : 34) / 2, ph ? 18 : 34, 600, WHITE_A(245), 0,
              kw - 40, ALIGN_CENTER);
    if (PE.err[0])
      text_draw(PE.err, SB_W / 2, fy + fh + 14, ph ? 14 : 24, 500, RGB(0xff, 0x9a, 0x9a), 0, SB_W - 32, ALIGN_CENTER);
    if (!ph)
      osk_draw(&P.osk, fx, fy + fh + 66, kw);
    else if (P.open) {
      hit_act(fx, fy, kw, fh, h_pe_text_field, 0, 0);
      phone_button(T("Save"), NULL, fx, fy + fh + 44, kw, 48, 1, h_pe_text_save, 0, 0);
    }
    return;
  }

  if (PE.mode == 1) { /* Apple TV / Origin Liquid Glass Visual Profile Editor */
    float cw = ph ? fminf(SB_W - 28, 440) : 1120;
    float ch = ph ? fminf(SB_H - 96, 620) : 672;
    float cx = SB_W / 2 - cw / 2, cy = SB_H / 2 - ch / 2;
    lglass_shell(cx, cy, cw, ch, 30, RGBA(14, 15, 22, 232), 1.0f);

    unsigned col = EDIT_COLORS[PE.colorIdx];
    float lx = cx + (ph ? cw / 2 : 190);
    float avD = ph ? 96 : 220;
    float avX = ph ? lx - avD / 2 : cx + 76;
    float avY = ph ? cy + 28 : cy + 146;

    /* Header */
    if (!ph)
      text_draw(T("Edit profile"), cx + 76, cy + 46, 38, 600, WHITE_A(250), -0.8f, 500, ALIGN_LEFT);

    /* Avatar preview (crisp squircle over neutral obsidian backing, ZERO color bleed) */
    float avR = avD * 0.21f;
    gfx_shadow(avX, avY + 16, avD, avD, avR, 38, BLACK_A(160));
    int reqD = (int)(avD + 0.5f);
    GLuint prevTex = PE.avatar[0] && reqD > 0 ? img_get_shaped(PE.avatar, reqD, reqD, avR, 1) : 0;
    if (prevTex) {
      gfx_rrect(avX, avY, avD, avD, avR, RGB(15, 16, 22));
      gfx_image(prevTex, avX, avY, avD, avD, 0, WHITE_A(255), 0, 0, 1, 1);
    } else {
      gfx_rrect(avX, avY, avD, avD, avR, RGB((col >> 16) & 255, (col >> 8) & 255, col & 255));
      gfx_rrect_v(avX, avY, avD, avD, avR, WHITE_A(36), BLACK_A(48));
      char ini[8] = { 0 };
      const unsigned char *u = (const unsigned char *)PE.name;
      int len = !*u ? 0 : (*u & 0x80) ? ((*u & 0xe0) == 0xc0 ? 2 : (*u & 0xf0) == 0xe0 ? 3 : 4) : 1;
      memcpy(ini, PE.name, (size_t)len);
      if (ini[0] >= 'a' && ini[0] <= 'z')
        ini[0] -= 32;
      float px = avD * 0.44f;
      text_draw(ini, avX + avD / 2, avY + avD / 2 - text_line_height(px) / 2, px, 700, WHITE_A(255), 0, 0,
                ALIGN_CENTER);
    }
    gfx_ring(avX, avY, avD, avD, avR, 1.4f, WHITE_A(48));
    lglass_rim(avX, avY, avD, avD, avR, 0.08f, 0.35f, 1);
    if (!ph) {
      text_draw(PE.name, avX + avD / 2, avY + avD + 26, 28, 600, WHITE_A(245), -0.3f, 280, ALIGN_CENTER);
      text_draw(cloudsync_connected() ? T("Synced with Cloud Sync") : T("Local profile on this TV"), avX + avD / 2,
                avY + avD + 66, 17, 400, WHITE_A(125), 0, 280, ALIGN_CENTER);
    }

    /* Right column rows (or stacked on phone) */
    float rx = ph ? cx + 20 : cx + 380;
    float rw = ph ? cw - 40 : cw - 440;
    float ry = ph ? avY + avD + 24 : cy + 122;
    float rh = ph ? 66 : 84;
    float rgap = ph ? 10 : 14;

    const char *titles[5] = { T("Choose avatar"), T("Profile name"), T("Profile colour"), T("Profile PIN"),
                              T("Save changes") };
    char subs[5][128];
    snprintf(subs[0], sizeof subs[0], "%s", T("My Avatars  \xc2\xb7  Netflix  \xc2\xb7  Disney+  \xc2\xb7  Series  \xc2\xb7  Xbox"));
    snprintf(subs[1], sizeof subs[1], "%s", PE.name[0] ? PE.name : T("Enter a name"));
    subs[2][0] = 0;
    snprintf(subs[3], sizeof subs[3], "%s",
             PE.hasPin ? T("PIN active (Left/Right removes \xc2\xb7 OK changes)") : T("No PIN (OK to set)"));
    subs[4][0] = 0;

    for (int i = 0; i < 5; i++) {
      float y = ry + i * (rh + rgap);
      int f = (!ph && PE.row == i);
      int isSave = (i == 4);
      if (isSave) {
        y += ph ? 6 : 12;
        float sh = ph ? 52 : 68;
        gfx_rrect(rx, y, rw, sh, sh / 2, f ? WHITE_A(255) : WHITE_A(34));
        if (!f)
          gfx_ring(rx, y, rw, sh, sh / 2, 1.5f, WHITE_A(90));
        text_draw(titles[i], rx + rw / 2, y + sh / 2 - text_line_height(ph ? 18 : 26) / 2, ph ? 18 : 26, 700,
                  f ? RGB(10, 10, 14) : WHITE_A(245), 0, rw - 32, ALIGN_CENTER);
        if (P.open)
          hit_add(rx, y, rw, sh, h_pe_row_foc, h_pe_row_act, i, 0);
        continue;
      }
      gfx_rrect(rx, y, rw, rh, 16, f ? WHITE_A(242) : WHITE_A(16));
      if (!f)
        gfx_ring(rx, y, rw, rh, 16, 1.2f, WHITE_A(28));
      uint32_t fg = f ? RGB(12, 12, 18) : WHITE_A(245);
      uint32_t subFg = f ? RGBA(20, 20, 28, 175) : WHITE_A(145);
      if (i == 2) {
        /* Inline 6-color swatch picker */
        text_draw(titles[i], rx + 24, y + rh / 2 - text_line_height(ph ? 16 : 24) / 2, ph ? 16 : 24, 600, fg, 0,
                  rw * 0.42f, ALIGN_LEFT);
        float sd = ph ? 26 : 36, sg = ph ? 10 : 16;
        float sx0 = rx + rw - 24 - (6 * sd + 5 * sg);
        for (int c = 0; c < 6; c++) {
          float sx = sx0 + c * (sd + sg), sy = y + rh / 2 - sd / 2;
          unsigned cc = EDIT_COLORS[c];
          gfx_circle(sx + sd / 2, sy + sd / 2, sd / 2, RGB((cc >> 16) & 255, (cc >> 8) & 255, cc & 255));
          if (c == PE.colorIdx)
            gfx_ring(sx - 4, sy - 4, sd + 8, sd + 8, (sd + 8) / 2, 3, f ? RGB(12, 12, 18) : WHITE_A(255));
          if (P.open)
            hit_act(sx - 4, sy - 4, sd + 8, sd + 8, h_pe_col_act, c, 0);
        }
      } else {
        text_draw(titles[i], rx + 24, y + (ph ? 11 : 15), ph ? 16 : 24, 700, fg, 0, rw - 64, ALIGN_LEFT);
        text_draw(subs[i], rx + 24, y + (ph ? 36 : 47), ph ? 12 : 18, 400, subFg, 0, rw - 64, ALIGN_LEFT);
        text_draw("\xe2\x80\xba", rx + rw - 28, y + rh / 2 - text_line_height(ph ? 20 : 30) / 2, ph ? 20 : 30, 600,
                  subFg, 0, 0, ALIGN_CENTER);
      }
      if (P.open)
        hit_add(rx, y, rw, rh, h_pe_row_foc, h_pe_row_act, i, 0);
    }
    if (PE.err[0])
      text_draw(PE.err, rx + rw / 2, cy + ch - 34, ph ? 13 : 20, 600, RGB(0xff, 0x9a, 0x9a), 0, rw, ALIGN_CENTER);
    return;
  }

  if (PE.mode == 2) { /* Full-screen Netflix / Xbox 6-column Avatar Gallery */
    float padX = ph ? 20 : 120;
    float topY = ph ? phone_top_inset() + 18 : 48;
    char hdr[128];
    snprintf(hdr, sizeof hdr, "%s  \xc2\xb7  %s", T("Choose avatar"), PE.name);
    text_draw(hdr, ph ? padX + 44 : padX, topY, ph ? 22 : 42, 700, WHITE_A(255), -0.4f, SB_W - padX * 2 - 220,
              ALIGN_LEFT);
    if (!ph) {
      char cnt[64] = "";
      if (PE.nItems > 0)
        snprintf(cnt, sizeof cnt, "%d / %d", PE.gIdx + 1, PE.totalItems > PE.nItems ? PE.totalItems : PE.nItems);
      text_draw(cnt, SB_W - padX, topY + 12, 22, 600, WHITE_A(165), 0, 200, ALIGN_RIGHT);
    }

    /* Horizontal category chips bar (★ Meus Avatares separated first!) */
    float chipY = ph ? topY + 48 : 118;
    float chipH = ph ? 38 : 50;
    float chipX = padX - PE.chipScrollX;
    float focusChipL = 0, focusChipR = 0;
    gfx_clip_push(padX - 6, chipY - 6, SB_W - padX * 2 + 12, chipH + 12);
    for (int i = 0; i < PE.nCats; i++) {
      const AvCat *c = &PE.cats[i];
      char lb[64];
      if (c->count > 0)
        snprintf(lb, sizeof lb, "%s (%d)", c->label, c->count);
      else
        snprintf(lb, sizeof lb, "%s", c->label);
      int fpx = ph ? 13 : 20;
      float tw = text_width(lb, fpx, 600, 0);
      float cw = tw + (ph ? 26 : 42);
      int active = (i == PE.catIdx);
      int foc = (PE.gZone == 0 && active);
      uint32_t bg = foc ? WHITE_A(255) : active ? WHITE_A(56) : WHITE_A(18);
      uint32_t fg = foc ? RGB(10, 10, 14) : WHITE_A(active ? 255 : 195);
      gfx_rrect(chipX, chipY, cw, chipH, chipH / 2, bg);
      if (c->isMine && !foc)
        gfx_ring(chipX, chipY, cw, chipH, chipH / 2, 1.5f, WHITE_A(120));
      else if (active && !foc)
        gfx_ring(chipX, chipY, cw, chipH, chipH / 2, 1.5f, WHITE_A(90));
      text_draw(lb, chipX + cw / 2, chipY + chipH / 2 - text_line_height(fpx) / 2, fpx, 600, fg, 0, cw - 12,
                ALIGN_CENTER);
      if (P.open)
        hit_add(chipX, chipY, cw, chipH, h_pe_cat_foc, h_pe_cat_act, i, 0);
      if (active) {
        focusChipL = chipX + PE.chipScrollX - padX;
        focusChipR = focusChipL + cw;
      }
      chipX += cw + (ph ? 8 : 14);
      if (c->isMine && i + 1 < PE.nCats) {
        /* Subtle vertical separator between "★ Meus Avatares" and Community packs */
        gfx_rect(chipX, chipY + 10, 1.5f, chipH - 20, WHITE_A(48));
        chipX += ph ? 10 : 16;
      }
    }
    gfx_clip_pop();
    float barW = SB_W - padX * 2;
    if (focusChipR - PE.targetChipScrollX > barW - 40)
      PE.targetChipScrollX = focusChipR - barW + 40;
    else if (focusChipL - PE.targetChipScrollX < 0)
      PE.targetChipScrollX = focusChipL;
    if (PE.targetChipScrollX < 0)
      PE.targetChipScrollX = 0;

    /* 6-Column Lazy-Loading Avatar Grid */
    float gridTop = chipY + chipH + (ph ? 18 : 28);
    float gridH = SB_H - gridTop - (ph ? 20 : 62);
    int cols = ph ? 3 : AV_COLS;
    float gap = ph ? 14 : 34;
    float cell = ph ? (SB_W - padX * 2 - gap * (cols - 1)) / cols : 206;
    float gridW = cols * cell + (cols - 1) * gap;
    float gx0 = SB_W / 2 - gridW / 2;
    float rowH = cell + gap;

    if (PE.catsLoading || (PE.loading && PE.nItems == 0)) {
      text_draw(T("Loading avatars\xe2\x80\xa6"), SB_W / 2, gridTop + gridH * 0.42f, ph ? 16 : 28, 600, WHITE_A(170), 0,
                600, ALIGN_CENTER);
    } else if (PE.nItems == 0) {
      text_draw(T("No avatars in this category"), SB_W / 2, gridTop + gridH * 0.42f, ph ? 16 : 28, 600, WHITE_A(155), 0,
                600, ALIGN_CENTER);
    } else {
      int focRow = PE.gIdx / cols;
      float desiredY = focRow * rowH - rowH * 0.55f;
      int totalRows = (PE.nItems + cols - 1) / cols;
      float maxScroll = totalRows * rowH - gridH + 24;
      if (maxScroll < 0)
        maxScroll = 0;
      if (desiredY < 0)
        desiredY = 0;
      if (desiredY > maxScroll)
        desiredY = maxScroll;
      PE.targetScrollY = desiredY;

      gfx_clip_push(0, gridTop - 16, SB_W, gridH + 24);
      int firstRow = (int)(PE.scrollY / rowH) - 1;
      if (firstRow < 0)
        firstRow = 0;
      int lastRow = (int)((PE.scrollY + gridH) / rowH) + 1;
      int startI = firstRow * cols;
      int endI = (lastRow + 1) * cols;
      if (endI > PE.nItems)
        endI = PE.nItems;

      for (int pass = 0; pass < 2; pass++) {
        for (int i = startI; i < endI; i++) {
          int foc = (PE.gZone == 1 && i == PE.gIdx);
          if ((pass == 0 && foc) || (pass == 1 && !foc))
            continue;
          int r = i / cols, c = i % cols;
          float x = gx0 + c * (cell + gap);
          float y = gridTop + r * rowH - PE.scrollY;
          if (y + cell < gridTop - 40 || y > gridTop + gridH + 40)
            continue;
          float sc = foc ? 1.0f + 0.085f * PE.gFoc : 1.0f;
          float liftY = foc ? -8.0f * PE.gFoc : 0.0f;
          float rad = cell * 0.21f;
          gfx_scale_push(sc, sc, x + cell / 2, y + liftY + cell / 2);
          if (foc)
            gfx_shadow(x, y + liftY + 16, cell, cell, rad, 34, BLACK_A(180));
          gfx_rrect(x, y + liftY, cell, cell, rad, RGB(16, 17, 23));
          profile_avatar_draw_r(PE.items[i].url, x, y + liftY, cell, rad);
          int isCurrent = PE.avatar[0] && !strcmp(PE.avatar, PE.items[i].url);
          if (isCurrent) {
            gfx_shadow(x + cell - 38, y + liftY + 8, 30, 30, 15, 10, BLACK_A(120));
            gfx_circle(x + cell - 23, y + liftY + 23, 15, WHITE_A(248));
            icon_draw("check", x + cell - 31, y + liftY + 15, 16, RGB(10, 10, 14));
          }
          if (foc) {
            lglass_rim(x, y + liftY, cell, cell, rad, 0.08f, 0.42f * PE.gFoc, 1);
            gfx_ring(x, y + liftY, cell, cell, rad, 2.0f, WHITE_A((int)(235 * PE.gFoc)));
          } else {
            gfx_ring(x, y + liftY, cell, cell, rad, 1.0f, WHITE_A(22));
          }
          gfx_scale_pop();
          if (P.open)
            hit_add(x, y, cell, cell, h_pe_av_foc, h_pe_av_act, i, 0);
        }
      }
      gfx_clip_pop();

      /* Focused avatar caption & subtle help bar at bottom */
      if (!ph) {
        const char *cap = (PE.gZone == 1 && PE.gIdx >= 0 && PE.gIdx < PE.nItems) ? PE.items[PE.gIdx].name : "";
        if (*cap)
          text_draw(cap, padX, SB_H - 46, 20, 600, WHITE_A(215), 0, SB_W * 0.48f, ALIGN_LEFT);
        text_draw(T("\xe2\x96\xb2 Categories  \xc2\xb7  OK select  \xc2\xb7  Back"), SB_W - padX, SB_H - 46, 19, 500,
                  WHITE_A(135), 0, 560, ALIGN_RIGHT);
      }
    }
  }
}
static void leave_for(int index) {
  int mode = P.mode;
  close_now();
  if (mode == PF_SIGNIN) {
    login_profile_go(index);
    return;
  }
  if (index == prof_current()) {
    cloudsync_pull_now(0); /* CUSTOM_FORK: pull latest cloud Continue Watching / Trakt for this profile */
    trakt_gate_reset_for_profile();
    return; /* the one already behind */
  }
  if (!prof_kept(index)) {
    static char arg[32];
    snprintf(arg, sizeof arg, "load:%d", index);
    board_invalidate_all();
    app_go(SCR_LOGIN, arg, 1);
    return;
  } /* first time on this device: the loading screen while it comes down */
  prof_select(index);
  i18n_init(plat_asset_dir(), store_get("uiLang", "auto")); /* CUSTOM_FORK: apply new profile's language & appearance */
  accent_apply();
  topnav_relayout();
  trakt_gate_reset_for_profile();
  board_invalidate_all();
  topnav_leave();
  topNav.idx = NAV_HOME;
  int home = SCR == SCR_HOME;
  app_go_tab(SCR_HOME); /* (Back does not go to the pages the last profile had open) */
  if (home)
    board_rebuild();
  sync_after_switch();
}
static void on_pin(int ok, const char *err, void *ud) {
  (void)ud;
  P.busy = 0;
  if (!P.open || !P.pinMode)
    return;
  if (ok) {
    void (*f)(int) = P.onPin;
    int idx = P.pinFor.index;
    if (f) {
      close_now();
      f(idx);
      return;
    }
    if (P.editPickMode) {
      P.pinMode = 0;
      P.pin[0] = 0;
      P.err[0] = 0;
      sound_play(SND_TOGGLE);
      edit_open_for(idx, 1, 0);
      return;
    }
    leave_for(idx);
    return;
  }
  P.pin[0] = P.pinFirst[0] = 0;
  snprintf(P.err, sizeof P.err, "%s", T(err ? err : "Wrong PIN"));
  P.shakeAt = app_now();
}
static int can_add(void) {
  return prof_can_add();
}
static void back_out(void) {
  void (*b)(void) = P.back;
  P.back = NULL;
  close_now();
  if (b)
    b();
} /* Back out of the pad or the form opened by the panel: the panel again */
static int tile_count(void) {
  int n = prof_count();
  if (n > MAXP)
    n = MAXP;
  return n + can_add();
}
static void on_added(int ok, const char *err, void *ud) {
  (void)ud;
  P.busy = 0;
  if (!P.open || !P.addMode)
    return;
  if (!ok) {
    snprintf(P.err, sizeof P.err, "%s", T(err ? err : "Couldn\xe2\x80\x99t add the profile"));
    return;
  }
  P.addMode = 0;
  P.err[0] = 0;
  osk_close(&P.osk);
  NvProfile p;
  for (int i = 0; i < prof_count() && i < MAXP; i++)
    if (prof_get(i, &p) && !strcasecmp(p.name, P.addName)) {
      P.idx = i;
      /* CUSTOM_FORK: immediately sync newly created TV profile to Cloud Sync so next pull never deletes it */
      push_profile_meta_by_id(p.index, NULL);
      break;
    }
}
static void on_sync_paired(int ok, const char *msg) { /* CUSTOM_FORK */
  P.busy = 0;
  if (!P.open || !P.syncMode)
    return;
  if (!ok) {
    snprintf(P.err, sizeof P.err, "%s", msg ? msg : "Cloud Sync failed");
    return;
  }
  P.syncMode = 0;
  P.addMode = 0;
  P.syncBtn = 0;
  P.idx = 0;
  P.err[0] = 0;
  osk_close(&P.osk);
  if (osk_system())
    nkb_close();
  toast(msg ? msg : "Cloud Sync connected!", 3000, NULL);
}
static void sync_open(void) { /* CUSTOM_FORK */
  if (cloudsync_connected()) {
    cloudsync_pull_now(1);
    return;
  }
  P.syncMode = 1;
  P.addMode = 1;
  P.addName[0] = 0;
  P.err[0] = 0;
  if (osk_system()) {
    osk_system_open(P.addName, KB_TEXT);
    return;
  }
  osk_open(&P.osk);
  P.osk.shift = 1;
}
static void add_open(void) {
  P.syncMode = 0;
  P.addMode = 1;
  P.addName[0] = 0;
  P.err[0] = 0;
  if (osk_system()) {
    osk_system_open(P.addName, KB_NAME);
    return;
  }
  osk_open(&P.osk);
  P.osk.shift = 1;
}
static void add_submit(void) {
  size_t n = strlen(P.addName);
  while (n && P.addName[n - 1] == ' ')
    P.addName[--n] = 0;
  if (P.syncMode) { /* CUSTOM_FORK: pair Cloud Sync with 6-digit code or URL#CODE */
    if (!n) {
      snprintf(P.err, sizeof P.err, "%s", "Enter 6-digit code");
      return;
    }
    P.busy = 1;
    cloudsync_configure(P.addName, on_sync_paired);
    return;
  }
  if (!n) {
    snprintf(P.err, sizeof P.err, "%s", T("Enter a name"));
    return;
  }
  if (P.rename) { /* the profile in use gets this name */
    if (!prof_rename(prof_current(), P.addName)) {
      snprintf(P.err, sizeof P.err, "%s", T("Another profile has that name"));
      return;
    }
    push_profile_meta_by_id(prof_current(), NULL); /* CUSTOM_FORK: sync rename to Cloudflare D1 */
    close_now();
    return;
  }
  P.busy = 1;
  prof_add(P.addName, on_added, NULL);
}
static void choose(int i) {
  if (i >= prof_count()) {
    if (!P.editPickMode)
      add_open();
    return;
  }
  NvProfile p;
  if (!prof_get(i, &p))
    return;
  if (P.editPickMode) { /* CUSTOM_FORK: verify PIN before editing a PIN-protected profile! */
    if (!p.pin) {
      sound_play(SND_TOGGLE);
      edit_open_for(p.index, 1, 0);
      return;
    }
    P.pinFor = p;
    P.pinMode = 1;
    P.pad = 0;
    P.pin[0] = 0;
    P.err[0] = 0;
    return;
  }
  if (!p.pin) {
    leave_for(p.index);
    return;
  }
  P.pinFor = p;
  P.pinMode = 1;
  P.pad = 0;
  P.pin[0] = 0;
  P.err[0] = 0;
}
static void pad_press(int k) {
  if (P.busy)
    return;
  size_t n = strlen(P.pin);
  P.err[0] = 0;
  if (k == 9) {
    if (n)
      P.pin[n - 1] = 0;
    return;
  }
  if (k == 11) {
    if (P.setPin) { /* choosing the PIN of the profile in use: this device keeps it */
      if (n < 4) {
        snprintf(P.err, sizeof P.err, "%s", T("Use 4 to 8 digits"));
        P.shakeAt = app_now();
        return;
      }
      if (!P.pinFirst[0]) { /* the first time: the same PIN once more before it is kept (a wrong digit would lock it) */
        snprintf(P.pinFirst, sizeof P.pinFirst, "%s", P.pin);
        P.pin[0] = 0;
        return;
      }
      if (strcmp(P.pin, P.pinFirst)) {
        P.pin[0] = P.pinFirst[0] = 0;
        snprintf(P.err, sizeof P.err, "%s", T("The PINs don\xe2\x80\x99t match"));
        P.shakeAt = app_now();
        return;
      }
      if (P.submit) {
        P.busy = 1;
        P.submit(P.pinFor.index, P.pin, on_pin, NULL);
        return;
      }
      prof_pin_set(P.pinFor.index, P.pin);
      push_profile_meta_by_id(P.pinFor.index, P.pin); /* CUSTOM_FORK: sync PIN to Cloudflare D1 */
      close_now();
      return;
    }
    if (n) {
      P.busy = 1;
      if (P.submit)
        P.submit(P.pinFor.index, P.pin, on_pin, NULL);
      else
        prof_verify_pin(P.pinFor.index, P.pin, on_pin, NULL);
    }
    return;
  }
  if (n < 8) {
    P.pin[n] = k == 10 ? '0' : (char)('1' + k);
    P.pin[n + 1] = 0;
  }
}
static int current_locked(void) {
  NvProfile p;
  for (int i = 0; i < prof_count(); i++)
    if (prof_get(i, &p) && p.index == prof_current())
      return p.pin;
  return 0;
}
int profiles_back_leaves(void) {
  return P.open && app_splash_done && !P.addMode && !P.pinMode && !PE.mode && !P.editPickMode && !P.reorderMode &&
         !P.syncBtn && P.mode == PF_START && current_locked();
}
static int key(int k) {
  if (!P.open || (P.mode == PF_START && !app_splash_done))
    return 1;
  if (P.addMode) {
    if (P.busy)
      return 1;
    if (k == K_BACK && (!P.addName[0] || osk_system() || !P.osk.open)) { /* (no keys drawn: Escape cancels) */
      P.addMode = 0;
      P.syncMode = 0;
      P.err[0] = 0;
      osk_close(&P.osk);
      if (osk_system())
        nkb_close();
      if (P.direct)
        close_now();
      return 1;
    }
    if (osk_system()) {
      if (k == K_OK && nkb_on() && !SDL_IsTextInputActive() && (!P.addName[0] || P.err[0]))
        osk_system_open(P.addName, P.syncMode ? KB_TEXT : KB_NAME); /* OK reopens the field after a validation or server error. */
      else if (k == K_OK) {
        if (nkb_on())
          nkb_close();
        P.err[0] = 0;
        add_submit();
      }
      return 1;
    } /* a phone's or a TV's system keyboard: Enter (Done) adds it */
#if SB_WINDOWED
    if (k == K_OK && plat_text_input() && !app_ptr_pressing()) {
      P.err[0] = 0;
      add_submit();
      return 1;
    } /* a keyboard's Enter: done (a click types the key under it) */
#endif
    P.err[0] = 0;
    if (osk_key(&P.osk, k, P.addName, P.syncMode ? sizeof P.addName - 1 : 21) == 2)
      add_submit();
    return 1;
  }
  if (P.pinMode) {
    if (k == K_BACK) {
      P.pinMode = 0;
      P.err[0] = 0;
      if (PE.mode) {
        P.setPin = 0;
        P.submit = NULL;
        return 1;
      }
      if (P.back)
        back_out();
      else if (P.setPin || P.onPin)
        close_now();
      return 1;
    }
    int c = P.pad % 3, r = P.pad / 3;
    if (k == K_LEFT && c > 0)
      P.pad--;
    else if (k == K_RIGHT && c < 2)
      P.pad++;
    else if (k == K_UP && r > 0)
      P.pad -= 3;
    else if (k == K_DOWN && r < 3)
      P.pad += 3;
    else if (k == K_OK)
      pad_press(P.pad);
    return 1;
  }
  if (PE.mode) /* CUSTOM_FORK: Visual Profile Editor & Avatar Gallery */
    return pe_key(k);
  int n = P.editPickMode ? prof_count() : tile_count();
  if (P.idx >= n && n > 0)
    P.idx = n - 1;
  if (P.reorderMode) { /* CUSTOM_FORK: local TV profile reordering */
    int pc = prof_count();
    if (P.idx >= pc)
      P.idx = pc > 0 ? pc - 1 : 0;
    if (k == K_LEFT && P.idx > 0) {
      if (sp_move_slot(P.idx, P.idx - 1)) {
        P.idx--;
        sound_focus();
      }
    } else if (k == K_RIGHT && P.idx < pc - 1) {
      if (sp_move_slot(P.idx, P.idx + 1)) {
        P.idx++;
        sound_focus();
      }
    } else if (k == K_OK || k == K_BACK) {
      P.reorderMode = 0;
      sound_play(SND_TOGGLE);
      toast(T("Profile order saved on this TV"), 2200, NULL);
    }
    return 1;
  }
  if (P.syncBtn) { /* CUSTOM_FORK: Unified Apple Liquid Glass dock below profiles */
    int canEdit = prof_local() && prof_count() > 0;
    int canReorder = prof_local() && prof_count() > 1;
    int maxBtn = canReorder ? 3 : canEdit ? 2 : 1;
    if (k == K_UP) {
      P.syncBtn = 0;
      orbs_push(&P.orbs, ORB_UP, 0.35f);
      sound_focus();
    } else if (k == K_LEFT && P.syncBtn > 1) {
      P.syncBtn--;
      orbs_push(&P.orbs, ORB_LEFT, 0.3f);
      sound_focus();
    } else if (k == K_RIGHT && P.syncBtn < maxBtn) {
      P.syncBtn++;
      orbs_push(&P.orbs, ORB_RIGHT, 0.3f);
      sound_focus();
    } else if (k == K_OK) {
      orbs_push(&P.orbs, ORB_OK, 0.45f);
      if (P.syncBtn == 1)
        sync_open();
      else if (P.syncBtn == 2 && canEdit) {
        P.syncBtn = 0;
        if (P.idx >= prof_count())
          P.idx = 0;
        P.editPickMode = 1;
        sound_play(SND_TOGGLE);
      } else if (P.syncBtn == 3 && canReorder) {
        P.syncBtn = 0;
        if (P.idx >= prof_count())
          P.idx = 0;
        P.reorderMode = 1;
        sound_play(SND_TOGGLE);
      }
    } else if (k == K_BACK) {
      P.syncBtn = 0;
      orbs_push(&P.orbs, ORB_BACK, 0.3f);
    }
    return 1;
  }
  if (k == K_DOWN && prof_local() && !P.editPickMode) {
    P.holdOk = 0;
    P.syncBtn = 1;
    orbs_push(&P.orbs, ORB_DOWN, 0.35f);
    sound_focus();
  } else if (k == K_LEFT && P.idx > 0) {
    P.holdOk = 0;
    P.idx--;
    orbs_push(&P.orbs, ORB_LEFT, 0.42f);
    sound_focus();
  } else if (k == K_RIGHT && P.idx < n - 1) {
    P.holdOk = 0;
    P.idx++;
    orbs_push(&P.orbs, ORB_RIGHT, 0.42f);
    sound_focus();
  } else if (k == K_OK) {
    orbs_push(&P.orbs, ORB_OK, 0.45f);
    if (!P.editPickMode && prof_local() && prof_count() > 1 && P.idx < prof_count() && !app_ptr_pressing()) {
      if (!P.holdOk) {
        P.holdOk = 1;
        P.holdAt = app_now();
      }
    } else
      choose(P.idx);
  } else if (k == K_BACK) {
    if (app_now() - P.at < 0.28)
      return 1; /* guard against double-fired Android Back events when transitioning from Trakt Gate */
    if (P.editPickMode) {
      P.editPickMode = 0;
      return 1;
    }
    if (P.mode == PF_SIGNIN) {
      close_now();
      login_back_to_form();
    } else if (P.mode == PF_EXIT || (P.mode == PF_START && current_locked()) || !traktrows_available()) {
#if !SB_MAC_UI && !SB_WINDOWED && !SB_NO_SELF_QUIT
      app_quit(); /* CUSTOM_FORK: after double-back -> Profiles (or when no Trakt is linked), Back exits cleanly */
#else
      close_now();
#endif
    } else
      close_now();
  }
  return 1;
}
static void tick(float dt) {
  osk_tick(&P.osk, dt);
  orbs_step(&P.orbs, dt, 0, 1.15f, 3.0f);
  pill_tick(&P.dockPill, dt);
  P.dockA += ((P.syncBtn ? 1.0f : 0.0f) - P.dockA) * (dt * 11 > 1 ? 1 : dt * 11);
  if (PE.mode == 2) {
    float s = dt * 14 > 1 ? 1 : dt * 14;
    PE.scrollY += (PE.targetScrollY - PE.scrollY) * s;
    PE.chipScrollX += (PE.targetChipScrollX - PE.chipScrollX) * s;
    PE.gFoc += ((PE.gZone == 1 ? 1.0f : 0.0f) - PE.gFoc) * s;
  }
  if (P.holdOk && P.open && !P.pinMode && !P.addMode && !P.reorderMode && !P.editPickMode && !PE.mode) {
    if (!app_ok_down()) {
      P.holdOk = 0;
      choose(P.idx);
    } else if (app_now() - P.holdAt >= 0.52) {
      P.holdOk = 0;
      P.reorderMode = 1;
      sound_play(SND_TOGGLE);
    }
  }
  float a = dt * 12 > 1 ? 1 : dt * 12;
  for (int i = 0; i < MAXP; i++)
    P.foc[i] += ((i == P.idx && !P.pinMode && !P.syncBtn ? 1.0f : 0.0f) - P.foc[i]) * a;
}
static void h_sync_foc(int a, int b) { /* CUSTOM_FORK */
  (void)b;
  if (!P.pinMode && !P.addMode && !P.reorderMode && !P.editPickMode && !PE.mode)
    P.syncBtn = a ? a : 1;
}
static void h_sync_act(int a, int b) { /* CUSTOM_FORK */
  (void)b;
  if (P.open && !P.pinMode && !P.addMode && !P.reorderMode && !P.editPickMode && !PE.mode) {
    if (a == 2 && prof_local() && prof_count() > 0) {
      P.syncBtn = 0;
      if (P.idx >= prof_count())
        P.idx = 0;
      P.editPickMode = 1;
      sound_play(SND_TOGGLE);
      return;
    }
    if (a == 3 && prof_local() && prof_count() > 1) {
      P.syncBtn = 0;
      if (P.idx >= prof_count())
        P.idx = 0;
      P.reorderMode = 1;
      sound_play(SND_TOGGLE);
      return;
    }
    P.syncBtn = 1;
    sync_open();
  }
}
static void h_foc(int i, int b) {
  (void)b;
  if (!P.pinMode) {
    P.syncBtn = 0;
    P.idx = i;
  } else
    P.pad = i;
}
static void h_back(int a, int b) {
  (void)a;
  (void)b;
  if (P.open)
    key(K_BACK);
}
static void h_field(int a, int b) { /* the keyboard back, when the system put it away */
  (void)a;
  (void)b;
  if (P.open && !P.busy)
    osk_system_open(P.addName, P.syncMode ? KB_TEXT : KB_NAME);
}
static void h_save(int a, int b) {
  (void)a;
  (void)b;
  if (P.open && !P.busy) {
    P.err[0] = 0;
    nkb_close(); /* (the form may be gone after this; a tap on the field brings the keyboard back) */
    add_submit();
  }
}
static void h_act(int i, int b) {
  (void)b;
  if (!P.open)
    return;
  if (P.pinMode)
    pad_press(i);
  else {
    P.idx = i;
    choose(i);
  }
}
/* the profile's picture in its circle (as Nuvio: the whole picture, cropped round); 0 while it loads or when there is
 * none */
int profile_avatar_draw(const char *av, float x, float y, float D) {
  return profile_avatar_draw_r(av, x, y, D, D / 2);
}
int profile_avatar_draw_r(const char *av, float x, float y, float D, float r) {
  /* CUSTOM_FORK: pass exact logical size D so img.c's 1.25x*drawScale matches the 1.12x focus zoom ~1:1 with zero
     GL_LINEAR minification aliasing, combined with img.c's exact fractional area-weighted resampling & lossless PNG cache */
  int reqD = (int)(D + 0.5f);
  GLuint t = av && *av && reqD > 0 ? img_get_shaped(av, reqD, reqD, r, 1) : 0;
  if (t)
    gfx_image(t, x, y, D, D, 0, WHITE_A(255), 0, 0, 1, 1);
  return t != 0;
} /* (rounded square: the bar and the profile panel, as Netflix's) */
static void disc(float x, float y, float D, unsigned color, const char *name, const char *av, float foc, int lock) {
  /* CUSTOM_FORK: Apple tvOS / Origin Focus Engine profile tile:
     - Physical spring elevation (lifts upward -14px + smooth scale + deepening floor shadow)
     - Neutral obsidian backing behind photos (ZERO color bleed) + soft cinematic recession when idle
     - Specular Liquid Glass top catchlight (lglass_rim) + razor-delicate luminous edge (NO clunky 4px outline!) */
  int ph = form_touch();
  float liftY = ph ? 0.0f : -14.0f * foc;
  int isCirc = (av && *av && img_is_circular(av));
  float s = 1.0f + 0.095f * foc, cx = x + D / 2, cy = y + liftY + D / 2;
  float r = isCirc ? (D * 0.5f) : (D * 0.21f);
  gfx_scale_push(s, s, cx, cy);
  /* CUSTOM_FORK: Pure circular radial shadow for circular avatars (zero square blur corners!) */
  if (isCirc) {
    float shR = D * (0.58f + 0.12f * foc);
    float shY = cy + 14.0f + 16.0f * foc;
    gfx_alpha_tex(gfx_radial_tex(), cx - shR, shY - shR, shR * 2.0f, shR * 2.0f, BLACK_A((int)(128 + 92 * foc)));
    if (foc > 0.04f) {
      float glR = D * 0.66f;
      gfx_alpha_tex(gfx_radial_tex(), cx - glR, cy - glR, glR * 2.0f, glR * 2.0f, WHITE_A((int)(32.0f * foc * foc)));
    }
  } else {
    /* Soft grounded elevation shadow shifting down as the card floats toward the viewer */
    gfx_shadow(x, y + liftY + 16.0f + 18.0f * foc, D, D, r, 22.0f + 34.0f * foc, BLACK_A((int)(105 + 100 * foc)));
    if (foc > 0.04f)
      gfx_shadow(x, y + liftY, D, D, r, 26.0f, WHITE_A((int)(28.0f * foc * foc)));
  }

  int reqD = (int)(D + 0.5f);
  GLuint tex = av && *av && reqD > 0 ? img_get_shaped(av, reqD, reqD, r, 1) : 0;
  if (tex) {
    /* CUSTOM_FORK: Zero backing plate behind circular transparent PNG avatars — 100% seamless circular fit! */
    if (!isCirc)
      gfx_rrect(x, y + liftY, D, D, r, RGB(15, 16, 22));
    gfx_image(tex, x, y + liftY, D, D, 0, WHITE_A(255), 0, 0, 1, 1);
  } else {
    gfx_rrect(x, y + liftY, D, D, r, RGB((color >> 16) & 255, (color >> 8) & 255, color & 255));
    gfx_rrect_v(x, y + liftY, D, D, r, WHITE_A(36), BLACK_A(48));
    char ini[8] = { 0 };
    {
      const unsigned char *u = (const unsigned char *)name;
      int len = !*u ? 0 : (*u & 0x80) ? ((*u & 0xe0) == 0xc0 ? 2 : (*u & 0xf0) == 0xe0 ? 3 : 4) : 1;
      memcpy(ini, name, (size_t)len);
    }
    if (ini[0] >= 'a' && ini[0] <= 'z')
      ini[0] -= 32;
    float px = D * 0.44f;
    text_draw(ini, cx, cy - text_line_height(px) / 2, px, 600, WHITE_A(255), 0, 0, ALIGN_CENTER);
  }
  /* Gentle neutral recession on unfocused tiles (preserves natural artwork & skin tones) */
  if (foc < 0.99f) {
    if (isCirc)
      gfx_circle(cx, cy, r, BLACK_A((int)(78.0f * (1.0f - foc))));
    else
      gfx_rrect(x, y + liftY, D, D, r, BLACK_A((int)(78.0f * (1.0f - foc))));
  }
  /* Subtle Liquid Glass top-edge specular light (squircle cards only — keeps circular avatars 100% round) */
  if (foc > 0.04f && !isCirc) {
    lglass_light(0.24f + 0.10f * sinf((float)app_now() * 0.9f));
    lglass_rim(x, y + liftY, D, D, r, 0.06f * foc, 0.45f * foc, 1);
    gfx_rrect_v(x, y + liftY, D, D * 0.42f, r, WHITE_A((int)(20.0f * foc)), WHITE_A(0));
  }
  gfx_ring(x, y + liftY, D, D, r, foc > 0.25f ? 1.8f : 1.1f, WHITE_A((int)(26.0f + 188.0f * foc * foc)));
  if (foc > 0.08f) {
    float gap = ph ? 4.0f : 6.0f;
    float fa = foc * foc;
    gfx_ring(x - gap, y + liftY - gap, D + gap * 2.0f, D + gap * 2.0f, r + gap, ph ? 1.8f : 2.2f,
             WHITE_A((int)(215.0f * fa)));
  }
  gfx_scale_pop();

  float ny = y + D + (ph ? 14.0f : 34.0f) + (ph ? 0.0f : 6.0f * foc);
  int npx = ph ? 15 : 28;
  text_draw(name, cx, ny, npx, foc > 0.5f ? 600 : 500, WHITE_A((int)(138 + 117 * foc)), -0.3f, D + 44, ALIGN_CENTER);
  if (lock) {
    float isz = ph ? 13.0f : 17.0f;
    float ly = ny + text_line_height(npx) + (ph ? 4.0f : 8.0f);
    icon_draw("p_lock", cx - isz * 0.5f, ly, isz, WHITE_A((int)(110 + 110 * foc)));
  }
}
static void add_tile(float x, float y, float D, float foc) {
  int ph = form_touch();
  float liftY = ph ? 0.0f : -14.0f * foc;
  float s = 1.0f + 0.095f * foc, cx = x + D / 2, cy = y + liftY + D / 2, r = D * 0.21f;
  gfx_scale_push(s, s, cx, cy);
  if (foc > 0.04f)
    gfx_shadow(x, y + liftY + 14.0f + 16.0f * foc, D, D, r, 24.0f + 26.0f * foc, BLACK_A((int)(120 * foc)));
  lglass_shell(x, y + liftY, D, D, r, RGBA(22, 24, 34, (int)(92 + 56 * foc)), 0.55f + 0.45f * foc);
  if (foc > 0.08f) {
    float gap = ph ? 4.0f : 6.0f;
    gfx_ring(x - gap, y + liftY - gap, D + gap * 2.0f, D + gap * 2.0f, r + gap, ph ? 1.8f : 2.2f,
             WHITE_A((int)(210.0f * foc * foc)));
  }
  float isz = D * 0.28f;
  icon_draw("plus", cx - isz * 0.5f, cy - isz * 0.5f, isz, WHITE_A((int)(135 + 115 * foc)));
  gfx_scale_pop();
  text_draw(T("Add profile"), cx, y + D + (ph ? 14.0f : 34.0f) + (ph ? 0.0f : 6.0f * foc), ph ? 15 : 28,
            foc > 0.5f ? 600 : 500, WHITE_A((int)(125 + 125 * foc)), -0.3f, D + 44, ALIGN_CENTER);
}
static void draw(void) {
  if (!P.was)
    return;
  double t = app_now();
  float op;
  if (P.open) {
    op = (float)(t - P.at) / 0.2f;
    if (op > 1)
      op = 1;
  } else {
    op = 1 - (float)(t - P.outAt) / 0.18f;
    if (op <= 0)
      return;
  }
  gfx_opacity_push(op);
  if (P.mode == PF_SIGNIN)
    login_backdrop_draw();
  else {
    /* CUSTOM_FORK: Serene Apple TV / Origin solid cinema obsidian with reactive native Orbs ambient light */
    gfx_rrect_v(0, 0, SB_W, SB_H, 0, RGB(10, 11, 16), RGB(5, 6, 9));
    NvProfile fp;
    uint32_t focusTint = RGB(140, 158, 206);
    if (!P.syncBtn && prof_get(P.idx, &fp)) {
      uint32_t raw = RGB((fp.color >> 16) & 255, (fp.color >> 8) & 255, fp.color & 255);
      focusTint = col_mix(raw, RGB(152, 168, 212), 0.76f); /* ultra-refined desaturated studio mood */
    }
    orbs_draw_col(&P.orbs, 0.28f, focusTint, RGB(68, 82, 122));
  }
  if (P.open)
    hit_shield(0, 0, SB_W, SB_H);
  if (P.open && form_touch() && (P.pinMode || P.addMode || PE.mode || P.editPickMode || P.mode != PF_START))
    phone_back_arrow(h_back); /* (at the start a profile is chosen: the last one is as near as Back) */
  if (PE.mode && !P.pinMode) {
    pe_draw();
  } else if (P.addMode) {
    int ph = form_touch();
    float bar = phone_top_inset() + PH_TOPBAR / 2; /* (a phone: the title in the bar beside the way back) */
    float kw = ph ? fminf(SB_W - 32, 440) : 10 * 76 + 9 * 8, fx = SB_W / 2 - kw / 2,
          fy = ph ? bar + PH_TOPBAR / 2 + 12 : 270, fh = ph ? 52 : 92;
    char shown[272];
    snprintf(shown, sizeof shown, "%s|", P.addName);
    text_draw(P.syncMode ? T("Connect Cloud Sync") : (P.rename ? T("Rename profile") : T("Add profile")), SB_W / 2,
              ph ? bar - text_line_height(22) / 2.0f : 130, ph ? 22 : 60, 700, WHITE_A(255), -0.5f, ph ? SB_W - 128 : 0,
              ALIGN_CENTER);
    if (P.syncMode)
      text_draw(T("Enter 6-digit code from your Web Panel (or URL#CODE)"), SB_W / 2,
                ph ? fy - 24 : fy - 42, ph ? 13 : 24, 500, WHITE_A(170), 0, SB_W - 64, ALIGN_CENTER);
    gfx_rrect(fx, fy, kw, fh, ph ? 12 : 20, WHITE_A(26));
    text_draw(shown, SB_W / 2, fy + fh / 2 - text_line_height(ph ? 18 : 38) / 2, ph ? 18 : 38, 600, WHITE_A(240), 0,
              kw - 40, ALIGN_CENTER);
    if (P.busy || P.err[0])
      text_draw(P.busy ? (P.syncMode ? T("Connecting\xe2\x80\xa6") : T("Adding\xe2\x80\xa6")) : P.err, SB_W / 2,
                fy + fh + 14, ph ? 14 : 26, 500, P.busy ? WHITE_A(190) : RGB(0xff, 0x9a, 0x9a), 0, SB_W - 32,
                ALIGN_CENTER);
    if (!ph)
      osk_draw(&P.osk, fx, fy + fh + 66, kw);
    else if (P.open) {
      hit_act(fx, fy, kw, fh, h_field, 0, 0);
      phone_button(T(P.rename ? "Save" : "Add"), NULL, fx, fy + fh + 44, kw, 48, 1, h_save, 0, 0);
    }
  } else if (!P.pinMode && form_touch()) { /* a phone: three a row */
    int n = tile_count(), cols = n < 3 ? n : 3, rows = (n + 2) / 3;
    float D = 92, G = 28, RH = D + 54, W = cols * D + (cols - 1) * G, y0 = SB_H / 2 - rows * RH / 2;
    text_draw(T("Who\xe2\x80\x99s watching?"), SB_W / 2, y0 - 64, 26, 800, WHITE_A(255), -0.4f, SB_W - 32,
              ALIGN_CENTER);
    for (int i = 0; i < n; i++) {
      NvProfile p;
      int real = prof_get(i, &p);
      int r = i / 3, c = i % 3, inRow = r == rows - 1 ? n - r * 3 : cols;
      float rw = inRow * D + (inRow - 1) * G;
      float px = SB_W / 2 - rw / 2 + c * (D + G), py = y0 + r * RH;
      (void)W;
      if (real)
        disc(px, py, D, p.color, p.name, p.avatar, 0, p.pin);
      else
        add_tile(px, py, D, 0);
      if (P.open)
        hit_act(px, py, D, D + 30, h_act, i, 0);
    }
    /* CUSTOM_FORK: CinePaulo dedication at bottom of phone profile picker */
    text_draw("feito com amor para Bruna e fam\xc3\xadlia", SB_W / 2, SB_H - 46, 15, 500, WHITE_A(155), 0.3f, SB_W - 48,
              ALIGN_CENTER);
  } else if (!P.pinMode) {
    int n = (P.editPickMode || P.reorderMode) ? prof_count() : tile_count();
    float D = n <= 5 ? 218 : 158, G = n <= 5 ? 58 : 42, W = n * D + (n - 1) * G, x = SB_W / 2 - W / 2,
          y = SB_H / 2 - D / 2 - 22;
    /* CUSTOM_FORK: Crisp supersampled monochrome CinePaulo wordmark at top center */
    {
      float ww = splash_wordmark_width(32);
      splash_wordmark_draw(SB_W / 2 - ww / 2, 58, 32, WHITE_A(222));
    }
    text_draw(P.reorderMode    ? T("Reorder profiles (this TV only)")
              : P.editPickMode ? T("Select a profile to edit")
                               : T("Who\xe2\x80\x99s watching?"),
              SB_W / 2, y - 126, (P.reorderMode || P.editPickMode) ? 44 : 54, 600, WHITE_A(248), -1.1f, 0,
              ALIGN_CENTER);
    for (int i = 0; i < n; i++) {
      NvProfile p;
      int real = prof_get(i, &p);
      float px = app_rtl() ? x + W - D - i * (D + G) : x + i * (D + G);
      if (real) {
        disc(px, y, D, p.color, p.name, p.avatar, P.foc[i], p.pin);
        if (P.editPickMode) {
          float liftY = -14.0f * P.foc[i];
          float s = 1.0f + 0.095f * P.foc[i], cx = px + D / 2, cy = y + liftY + D / 2, r = D * 0.21f;
          gfx_scale_push(s, s, cx, cy);
          gfx_rrect(px, y + liftY, D, D, r, RGBA(9, 10, 16, i == P.idx ? 54 : 112));
          float bw = 96, bh = 36;
          gfx_rrect(cx - bw / 2, y + liftY + D - bh - 14, bw, bh, bh / 2,
                    i == P.idx ? WHITE_A(248) : RGBA(16, 17, 24, 224));
          if (i != P.idx)
            gfx_ring(cx - bw / 2, y + liftY + D - bh - 14, bw, bh, bh / 2, 1.2f, WHITE_A(95));
          text_draw(T("Edit"), cx, y + liftY + D - bh - 14 + (bh - text_line_height(18)) / 2, 18, 600,
                    i == P.idx ? RGB(10, 10, 14) : WHITE_A(240), 0, bw - 12, ALIGN_CENTER);
          gfx_scale_pop();
        } else if (P.reorderMode && i == P.idx) {
          float cy = y - 14.0f * P.foc[i] + D / 2;
          if (i > 0)
            text_draw("\xe2\x97\x80", px - 38, cy - 18, 28, 600, WHITE_A(235), 0, 0, ALIGN_CENTER);
          if (i < prof_count() - 1)
            text_draw("\xe2\x96\xb6", px + D + 38, cy - 18, 28, 600, WHITE_A(235), 0, 0, ALIGN_CENTER);
        }
      } else if (!P.reorderMode && !P.editPickMode)
        add_tile(px, y, D, P.foc[i]);
      if (P.open && !P.reorderMode)
        hit_add(px, y, D, D, h_foc, h_act, i, 0);
    }
    /* CUSTOM_FORK: Unified Apple tvOS Liquid Glass Action Dock (lglass_shell + gliding Pill) */
    if (prof_local()) {
      float bh = 56, by = y + D + 144;
      if (P.reorderMode) {
        text_draw(T("Left / Right to move  \xc2\xb7  OK to save"), SB_W / 2, by + 14, 21, 500, WHITE_A(210), 0, 960,
                  ALIGN_CENTER);
      } else if (P.editPickMode) {
        text_draw(T("Choose a profile to edit name, avatar, colour & PIN  \xc2\xb7  Back to cancel"), SB_W / 2, by + 14, 20,
                  400, WHITE_A(180), 0, 1100, ALIGN_CENTER);
      } else {
        int canEdit = prof_count() > 0;
        int canReorder = prof_count() > 1;
        int conn = cloudsync_connected();
        const char *lbl[3] = {
          conn ? T("Sync Cloud Profiles") : T("Connect Cloud Sync"),
          T("Edit profiles"),
          T("Reorder profiles")
        };
        int segCount = 1 + (canEdit ? 1 : 0) + (canReorder ? 1 : 0);
        int segId[3] = { 1, 2, 3 };
        float segW[3], segX[3];
        float innerPad = 6.0f, segGap = 4.0f, dockW = innerPad * 2.0f;
        for (int s = 0; s < segCount; s++) {
          segW[s] = fmaxf(s == 0 ? 226.0f : 186.0f, text_width(lbl[s], 19, 600, 0) + 46.0f);
          dockW += segW[s] + (s + 1 < segCount ? segGap : 0.0f);
        }
        float dockX = SB_W / 2 - dockW / 2;
        float cx = dockX + innerPad;
        int focSeg = -1;
        for (int s = 0; s < segCount; s++) {
          segX[s] = cx;
          if (P.syncBtn == segId[s])
            focSeg = s;
          cx += segW[s] + segGap;
        }
        if (focSeg >= 0)
          pill_to(&P.dockPill, segX[focSeg], by + 5.0f, segW[focSeg], bh - 10.0f);
        else
          pill_hide(&P.dockPill);

        /* Single floating Apple Liquid Glass capsule container */
        float dockVis = 0.68f + 0.32f * P.dockA;
        gfx_opacity_push(dockVis);
        lglass_light(0.22f + (focSeg >= 0 ? 0.25f * focSeg : 0.0f));
        lglass_shell(dockX, by, dockW, bh, bh * 0.5f, RGBA(14, 15, 22, 168), 0.92f);
        /* Gliding luminous inner focus capsule */
        if (P.dockPill.a.v > 0.01f) {
          float px0 = P.dockPill.x.v, py0 = P.dockPill.y.v, pw0 = P.dockPill.w.v, ph0 = P.dockPill.h.v;
          float pa = P.dockPill.a.v;
          gfx_shadow(px0, py0 + 4.0f, pw0, ph0, ph0 * 0.5f, 16.0f, WHITE_A((int)(34 * pa)));
          gfx_rrect(px0, py0, pw0, ph0, ph0 * 0.5f, WHITE_A((int)(246 * pa)));
          gfx_rrect_v(px0, py0, pw0, ph0 * 0.5f, ph0 * 0.5f, WHITE_A((int)(30 * pa)), WHITE_A(0));
        }
        for (int s = 0; s < segCount; s++) {
          int foc = (focSeg == s);
          text_draw(lbl[s], segX[s] + segW[s] * 0.5f, by + (bh - text_line_height(19)) * 0.5f, 19, foc ? 600 : 500,
                    foc ? RGB(10, 11, 16) : WHITE_A(212), -0.1f, segW[s] - 20.0f, ALIGN_CENTER);
          if (P.open)
            hit_add(segX[s], by, segW[s], bh, h_sync_foc, h_sync_act, segId[s], 0);
        }
        gfx_opacity_pop();
        if (!conn)
          text_draw(T("Optional: pair with your 6-digit code to load cloud profiles & avatars"), SB_W / 2,
                    by + bh + 18, 17, 400, WHITE_A(108), 0, 960, ALIGN_CENTER);
      }
    }
    /* CUSTOM_FORK: Quiet editorial CinePaulo dedication at the foot */
    text_draw("feito com amor para Bruna e fam\xc3\xadlia", SB_W / 2, SB_H - 58, 18, 400, WHITE_A(118), 0.4f, 960,
              ALIGN_CENTER);
  } else {
    static const char *const L[12] = { "1", "2", "3", "4", "5", "6", "7", "8", "9", "<", "0", "OK" };
    int ph = form_touch();
    float K = ph ? 0.6f : 1; /* a phone: the same pad, smaller, and no highlight (a finger presses the key itself) */
    float KW = 130 * K, KH = 92 * K, G = 14 * K, pw = 3 * KW + 2 * G, x0 = SB_W / 2 - pw / 2, y0 = SB_H / 2 - 110 * K;
    text_draw(P.setPin ? T(P.pinFirst[0] ? "Enter it again" : "Choose a PIN") : T("Enter PIN"), SB_W / 2, y0 - 240 * K, (int)(52 * K), 700, WHITE_A(255),
              -0.5f, 0, ALIGN_CENTER);
    text_draw(P.pinFor.name, SB_W / 2, y0 - 240 * K + text_line_height((int)(52 * K)) + 4, (int)(30 * K), 500,
              WHITE_A(190), 0, 800, ALIGN_CENTER);
    size_t n = strlen(P.pin);
    float DS = 26 * K, DG = 22 * K, dw = n ? n * DS + (n - 1) * DG : 0;
    for (size_t i = 0; i < n; i++)
      gfx_rrect(SB_W / 2 - dw / 2 + i * (DS + DG), y0 - 66 * K, DS, DS, DS / 2, WHITE_A(P.busy ? 110 : 240));
    if (P.err[0] || (P.busy && n)) {
      float st = (float)(app_now() - P.shakeAt), sx = st < 0.3f ? 14 * sinf(st * 63) * (1 - st / 0.3f) : 0;
      text_draw(P.err[0] ? P.err : T("Checking…"), SB_W / 2 + sx, y0 - (30 + 36) * K + (P.err[0] ? 0 : 44 * K),
                (int)(26 * K), 500, P.err[0] ? RGB(0xff, 0x9a, 0x9a) : WHITE_A(170), 0, SB_W - 32, ALIGN_CENTER);
    } /* a wrong PIN shakes once (3 swings, 0.3 s); while it is checked, the dots dim and say so */
    for (int i = 0; i < 12; i++) {
      float x = x0 + (i % 3) * (KW + G), y = y0 + (i / 3) * (KH + G);
      int foc = ph ? touch_pressed(h_foc, h_act, i, 0) : i == P.pad;
      gfx_rrect(x, y, KW, KH, 20 * K, foc ? WHITE_A(240) : WHITE_A(26));
      text_draw(L[i], x + KW / 2, y + KH / 2 - text_line_height((int)(36 * K)) / 2, (int)(36 * K), 700,
                foc ? RGB(10, 10, 16) : WHITE_A(235), 0, 0, ALIGN_CENTER);
      if (P.open)
        hit_add(x, y, KW, KH, h_foc, h_act, i, 0);
    }
  }
  gfx_opacity_pop();
}
/* a keyboard types the new profile's name (Backspace comes as "\b") */
static void text_in(const char *u) {
  if (!P.open || !u)
    return;
  if (PE.mode == 3 || PE.mode == 4) {
    if (!strcmp(u, "\b")) {
      if (!PE.draft[0] && !form_touch()) {
        key(K_BACK);
        return;
      }
      size_t n = strlen(PE.draft);
      if (n) {
        n--;
        while (n && (PE.draft[n] & 0xc0) == 0x80)
          n--;
        PE.draft[n] = 0;
      }
      PE.err[0] = 0;
      return;
    }
    if ((unsigned char)u[0] < ' ')
      return;
    size_t n = strlen(PE.draft), m = strlen(u);
    size_t cap = PE.mode == 3 ? 21 : sizeof PE.draft - 2;
    if (n + m >= cap)
      return;
    memcpy(PE.draft + n, u, m + 1);
    P.osk.shift = 0;
    PE.err[0] = 0;
    return;
  }
  if (!strcmp(u, "\b") && (!P.addMode || (!P.addName[0] && !form_touch()))) {
    key(K_BACK);
    return;
  } /* Backspace with nothing to delete: Back */
  if (!P.addMode || P.busy)
    return;
  size_t n = strlen(P.addName);
  if (!strcmp(u, "\b")) {
    if (n) {
      n--;
      while (n && (P.addName[n] & 0xc0) == 0x80)
        n--;
      P.addName[n] = 0;
    }
    P.err[0] = 0;
    return;
  }
  if ((unsigned char)u[0] < ' ')
    return;
  size_t m = strlen(u);
  size_t cap = P.syncMode ? sizeof P.addName - 2 : 21;
  if (n + m >= cap)
    return;
  memcpy(P.addName + n, u, m + 1);
  P.osk.shift = 0;
  P.err[0] = 0;
}
static Screen overlay = { NULL, NULL, key, tick, draw, NULL, NULL, text_in };
void profiles_at_start(void) {
  if (kids_active())
    return;
  if (!sb_signed_in())
    return;
  /* CUSTOM_FORK: Always ensure at least profile #1 exists and open Netflix-style "Who's watching?" on startup */
  if (prof_local() && prof_count() == 0) {
    char mainName[64];
    const char *e = sb_user_email(), *at = strchr(e, '@');
    size_t len = at ? (size_t)(at - e) : strlen(e);
    snprintf(mainName, sizeof mainName, "%.*s", (int)(len < 20 ? len : 20), e);
    sp_ensure_main(mainName);
  }
  if ((prof_count() >= 1 && strcmp(store_get("askProfile", "true"), "false")) || current_locked())
    profiles_open(PF_START);
}
void profiles_open(int mode) {
  fprintf(stderr, "[profiles] open, mode %d\n", mode);
  P.open = 1;
  P.was = 1;
  P.back = NULL;
  P.direct = P.setPin = P.rename = P.syncMode = P.syncBtn = P.editPickMode = P.reorderMode = P.holdOk = 0;
  PE.mode = 0;
  P.onPin = NULL;
  P.submit = NULL;
  P.kids = 0;
  P.pinFirst[0] = 0;
  P.mode = mode;
  P.pinMode = 0;
  P.addMode = 0;
  P.osk.open = 0;
  P.osk.a.v = 0;
  P.busy = 0;
  P.err[0] = 0;
  P.idx = 0;
  P.at = app_now();
  NvProfile p;
  for (int i = 0; i < prof_count() && i < MAXP; i++)
    if (prof_get(i, &p) && p.index == prof_current())
      P.idx = i;
  app_overlay = &overlay;
}
/* ---- the profile panel's way in (screens/profpanel.c) ---- */
void profiles_switch(int i) {
  NvProfile p;
  if (prof_get(i, &p))
    leave_for(p.index);
}
void profiles_open_pin(int i, void (*back)(void)) {
  NvProfile p;
  if (!prof_get(i, &p))
    return;
  profiles_open(PF_SWITCH);
  P.back = back;
  P.idx = i;
  P.pinFor = p;
  P.pinMode = 1;
  P.pad = 0;
  P.pin[0] = 0;
  P.err[0] = 0;
}
/* Settings, for a Stremio account: the add form straight away, or the pad that chooses the PIN of the profile in use */
void profiles_open_add(void) {
  profiles_open(PF_SWITCH);
  P.direct = 1;
  add_open();
}
void profiles_open_set_pin(void) {
  NvProfile p;
  for (int i = 0; i < prof_count(); i++)
    if (prof_get(i, &p) && p.index == prof_current()) {
      profiles_open(PF_SWITCH);
      P.setPin = 1;
      P.pinFor = p;
      P.pinMode = 1;
      P.pad = 0;
      P.pin[0] = P.pinFirst[0] = 0;
      return;
    }
}
/* the pad for the profile at list position i, to prove its PIN only: done(index) runs when it is right, Back leaves */
void profiles_ask_pin(int i, void (*done)(int index)) {
  NvProfile p;
  if (!prof_get(i, &p))
    return;
  profiles_open_pin(i, NULL);
  P.onPin = done;
}
void profiles_open_rename(void) {
  profiles_open(PF_SWITCH);
  P.direct = P.rename = 1;
  add_open();
  snprintf(P.addName, sizeof P.addName, "%s", prof_name());
  P.osk.shift = 0;
}
void profiles_open_edit(int profileId) {
  if (!prof_local() || profileId < 1)
    return;
  profiles_open(PF_SWITCH);
  P.direct = 1;
  edit_open_for(profileId, 0, 0);
}
void profiles_open_avatars(int profileId) {
  if (!prof_local() || profileId < 1)
    return;
  profiles_open(PF_SWITCH);
  P.direct = 1;
  edit_open_for(profileId, 0, 1);
}

/* Kids uses a separate, opaque browser. No underlying regular-profile card,
   artwork, preview or search suggestion is drawn while the lock is set. */
enum { KH_HOME, KH_CATALOG, KH_RECS, KH_LIST, KH_CW, KH_SEARCH, KH_LIVE };
static const char *const kidTabs[] = {"Home", "Catalogue", "For You", "My List", "Continue Watching", "Search", "Live TV"};
#define KIDS_MAX 80
#define KIDS_PARALLEL 4 /* titles whose certificate is being asked for at once */
typedef struct {
  char id[64], type[16], name[256], vid[80];
  Rating certificate;
  unsigned ratingToken; /* the certificate is being asked for (0: not asked, or answered) */
  double ratingDeadline;
} KidTitle;
static struct {
  KidTitle rows[KIDS_MAX], playing;
  int tab, count, checked, nextToRate, inFlight, shown, index, ready, editing, letter;
  int visible[KIDS_MAX];
  char query[32];
  unsigned generation, request, sourceVersion;
} K = { .index = -1 };
static const char letters[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789 <-";
int kids_active(void) {
  return device_kids_active();
}
static int kids_pad(void) { /* the parent PIN pad is up over the browser */
  return P.open && P.kids;
}
static void kids_reset(void) {
  K.generation++;
  K.request++;
  K.ready = K.count = K.checked = K.nextToRate = K.inFlight = K.shown = 0;
  K.index = -1;
  memset(&K.playing, 0, sizeof K.playing);
}
/* the lock is already saved (kids_submit): the screen follows it */
static void kids_applied(int id) {
  (void)id;
  btr_release();
  K.tab = K.editing = K.letter = 0;
  K.query[0] = 0;
  kids_reset();
  store_set("kidsLiveSetup", "false");
  memset(P.pinFirst, 0, sizeof P.pinFirst);
  memset(P.pin, 0, sizeof P.pin);
  if (!kids_active())
    app_go(SCR_HOME, NULL, 1);
}
/* the Kids pad's submit: the lock changes (and is written to disk) here, and only a saved change reaches the screen.
   A wrong PIN or a failed write leaves the mode as it was, with the pad open to try again */
static void kids_submit(int index, const char *pin, NvDoneCb done, void *ud) {
  int result;
  if (kids_active())
    result = device_kids_exit(pin);
  else {
    int limit = atoi(store_get("kidsAgeSetup", "7")), live = !strcmp(store_get("kidsLiveSetup", "false"), "true");
    result = limit >= 0 && limit <= 17 ? device_kids_start(index, limit, live, pin) : 0;
  }
  if (result == -2 || (result == 0 && device_kids_exit_wait() > 0)) {
    char m[96];
    int s = device_kids_exit_wait(), min = (s + 59) / 60;
    if (s < 60)
      snprintf(m, sizeof m, "Too many wrong PINs. Try again in %d s", s < 1 ? 1 : s);
    else
      snprintf(m, sizeof m, "Too many wrong PINs. Try again in %d min", min);
    done(0, m, ud);
    return;
  }
  done(result == 1, result == -1 ? "Could not save Kids mode. Try again" : NULL, ud);
}
void kids_request(void) {
  int index = prof_current(), leaving = kids_active();
  if (!index || (!leaving && prof_local() && !current_locked()))
    return; /* (a Stremio profile's own PIN is the parent's, so it needs one) */
  profiles_open(PF_SWITCH);
  P.pinFor = (NvProfile){ .index = index };
  snprintf(P.pinFor.name, sizeof P.pinFor.name, "%s", T("Parent PIN for this TV"));
  P.kids = 1;
  P.submit = kids_submit;
  P.onPin = kids_applied;
  P.setPin = !leaving && !prof_local(); /* a Nuvio profile: the parent chooses a PIN for this TV */
  P.pinMode = 1;
  P.pad = 0;
  P.pin[0] = P.pinFirst[0] = 0;
}
static int kids_live(const KidTitle *t) {
  return device_kids_live() && !strcmp(t->type, "tv");
}
int kids_playable(const char *type, const char *id, const char *vid) {
  if (!kids_active())
    return 1;
  KidTitle *t = &K.playing;
  return kids_video_allowed(t->type, t->id, &t->certificate, device_kids_limit(), device_kids_live(), type, id, vid);
}
static void kids_add(const char *type, const char *id, const char *name, const char *vid) {
  if (!*id || !*name || K.count >= KIDS_MAX || strlen(id) >= sizeof K.rows[0].id || strlen(vid) >= sizeof K.rows[0].vid)
    return;
  if (K.tab == KH_LIVE) {
    if (!device_kids_live() || strcmp(type, "tv"))
      return;
  } else if ((strcmp(type, "movie") && strcmp(type, "series")) || !sb_is_imdb(id))
    return;
  for (int i = 0; i < K.count; ++i)
    if (!strcmp(id, K.rows[i].id))
      return;
  KidTitle *t = &K.rows[K.count++];
  memset(t, 0, sizeof *t);
  snprintf(t->id, sizeof t->id, "%s", id);
  snprintf(t->type, sizeof t->type, "%s", type);
  snprintf(t->name, sizeof t->name, "%s", name);
  if (!strcmp(type, "series") && !*vid)
    snprintf(t->vid, sizeof t->vid, "%s:1:1", id);
  else
    snprintf(t->vid, sizeof t->vid, "%s", *vid ? vid : id);
}
static void kids_items(ItemList *l) {
  for (int i = 0; l && i < l->n; ++i) {
    Item *it = &l->items[i];
    kids_add(it->type, it->id, it->name, it->videoId);
  }
}
static void kids_result(ItemList *l, int cached, void *ud) {
  (void)cached;
  if ((unsigned)(uintptr_t)ud == K.generation && kids_active())
    kids_items(l);
  if (l)
    itemlist_free(l);
}
/* the tabs that come from this device (not from an addon's catalogue) follow their source: a "For You" asked for before
   its page was ready, or a list that changed since, is built again */
static int kids_local_tab(void) {
  return K.tab == KH_RECS || K.tab == KH_LIST || K.tab == KH_CW;
}
static unsigned kids_source_version(void) {
  return K.tab == KH_RECS ? recs_version() : lib_version();
}
static void kids_load(void) {
  K.ready = 1;
  K.sourceVersion = kids_local_tab() ? kids_source_version() : 0;
  ItemList l = {0};
  if (K.tab == KH_CW) {
    lib_cw_items(&l);
    kids_items(&l);
    itemlist_clear(&l);
  } else if (K.tab == KH_LIST) {
    const cJSON *x;
    cJSON_ArrayForEach(x, lib_all())
      if (!js_bool(x, "removed", 0))
        kids_add(js_str(x, "type", ""), js_str(x, "_id", ""), js_str(x, "name", ""), "");
  } else if (K.tab == KH_RECS) {
    for (int i = 0; i < recs_rows_k(0) && K.count < KIDS_MAX; i++) {
      recs_row_items_k(0, i, &l);
      kids_items(&l);
      itemlist_clear(&l);
    }
  } else {
    CatalogDef *defs = calloc(8, sizeof *defs);
    if (!defs)
      return;
    int n = 0;
    if (K.tab == KH_SEARCH && *K.query)
      n = sb_search_defs_type(K.query, defs, 8, 0);
    else if (K.tab == KH_LIVE)
      n = sb_live_defs(defs, 8);
    else if (K.tab == KH_CATALOG)
      n = sb_all_defs(defs, 8);
    else if (K.tab == KH_HOME)
      n = sb_home_defs(defs, 8);
    for (int i = 0; i < n; ++i) {
      void *token = (void *)(uintptr_t)K.generation;
      if (K.tab == KH_SEARCH)
        sb_search_catalog(defs[i].url, defs[i].type, 20, 0, kids_result, token);
      else
        sb_catalog(&defs[i], kids_result, token);
    }
    free(defs);
  }
}
/* one title's certificate answered (or given up on): it is listed only when it passes, under the name the service that
   rated it gives (an addon's own name and pictures for it are never shown) */
static void finish_rating(int i, const Rating *rating) {
  KidTitle *t = &K.rows[i];
  if (!t->ratingToken)
    return;
  t->ratingToken = 0;
  K.inFlight--;
  K.checked++;
  if (kids_live(t)) {
    K.visible[K.shown++] = i;
    return;
  }
  if (!kids_allowed(rating, device_kids_limit()) || !*rating->title)
    return;
  t->certificate = *rating;
  snprintf(t->name, sizeof t->name, "%s", rating->title);
  K.visible[K.shown++] = i;
}
static void kids_rated(const Rating *rating, void *ud) {
  unsigned token = (unsigned)(uintptr_t)ud;
  if (!token || !kids_active())
    return;
  for (int i = 0; i < K.nextToRate; ++i)
    if (K.rows[i].ratingToken == token) {
      finish_rating(i, rating);
      return;
    }
}
void kids_tick(float dt) {
  if (kids_pad()) {
    tick(dt);
    return;
  }
  K.playing.id[0] = 0; /* back in the browser: revoke the playback grant */
  if (K.tab != KH_LIVE && !tmdb_has_key())
    return;
  if (K.ready && kids_local_tab() && K.sourceVersion != kids_source_version())
    kids_reset();
  if (!K.ready)
    kids_load();
  for (int i = 0; i < K.nextToRate; ++i)
    if (K.rows[i].ratingToken && app_now() > K.rows[i].ratingDeadline)
      finish_rating(i, NULL); /* (a slow answer does not hold the others back) */
  while (K.inFlight < KIDS_PARALLEL && K.nextToRate < K.count) {
    int i = K.nextToRate++;
    KidTitle *t = &K.rows[i];
    t->ratingToken = ++K.request;
    t->ratingDeadline = app_now() + 12;
    K.inFlight++;
    if (kids_live(t))
      finish_rating(i, NULL);
    else
      rating_get_local(t->type, t->id, kids_rated, (void *)(uintptr_t)t->ratingToken);
  }
}
void kids_key(int k) {
  if (kids_pad()) {
    key(k);
    return;
  }
  int step = k == K_RIGHT ? 1 : k == K_LEFT ? -1 : 0;
  if (K.editing) {
    int n = (int)strlen(letters);
    K.letter = (K.letter + n + step) % n;
    if (k == K_BACK || k == K_DOWN) {
      K.editing = 0;
      kids_reset();
    } else if (k == K_OK) {
      size_t len = strlen(K.query);
      char c = letters[K.letter];
      if (c == '<') {
        if (len)
          K.query[len - 1] = 0;
      } else if (len + 1 < sizeof K.query) {
        K.query[len] = c;
        K.query[len + 1] = 0;
      }
    }
  } else if (step) {
    int n = device_kids_live() ? 7 : 6;
    K.tab = (K.tab + n + step) % n;
    kids_reset();
  } else if (k == K_BACK)
    kids_request();
  else if (k == K_UP && K.index >= 0)
    K.index--;
  else if (k == K_DOWN && K.index + 1 < K.shown)
    K.index++;
  else if (k == K_OK && K.index < 0 && K.tab == KH_SEARCH)
    K.editing = 1;
  else if (k == K_OK && K.index >= 0 && K.index < K.shown && (K.tab == KH_LIVE || tmdb_has_key())) {
    K.playing = K.rows[K.visible[K.index]];
    if (!kids_playable(K.playing.type, K.playing.id, K.playing.vid)) {
      K.playing.id[0] = 0;
      return;
    }
    player_choose_restricted(K.playing.type, K.playing.id, K.playing.vid, K.playing.name);
  }
}
void kids_draw(void) {
  gfx_rect(0, 0, SB_W, SB_H, RGB(12, 18, 30));
  if (kids_pad()) {
    draw();
    return;
  }
  char line[256];
  snprintf(line, sizeof line, "Kids    ·    %s    ·    %d+     /     %s", prof_name(), device_kids_limit(), T("Back: parent PIN"));
  text_draw(line, 80, 48, 30, 500, WHITE_A(190), 0, SB_W - 160, ALIGN_LEFT);
  snprintf(line, sizeof line, "‹   %s   ›    %s", T(kidTabs[K.tab]), K.tab == KH_SEARCH ? K.query : "");
  text_draw(line, 80, 110, 48, 700, WHITE_A(255), 0, SB_W - 160, ALIGN_LEFT);
  if (K.editing) {
    snprintf(line, sizeof line, "‹   %c   ›     %s", letters[K.letter], T("OK to type, Down to search"));
    text_draw(line, 80, 210, 36, 600, WHITE_A(255), 0, SB_W - 160, ALIGN_LEFT);
    return;
  }
  if (!tmdb_has_key() && K.tab != KH_LIVE) {
    text_draw(T("A parent needs to set a TMDB key to check ratings."), 80, 210, 32, 500, WHITE_A(190), 0,
              SB_W - 160, ALIGN_LEFT);
    return;
  }
  if (!K.shown)
    text_draw(T(K.tab == KH_SEARCH && !*K.query ? "Press OK to search" :
                K.checked < K.count ? "Checking ratings…" : "No eligible titles yet"),
              80, 210, 32, 500, WHITE_A(190), 0, SB_W - 160, ALIGN_LEFT);
  int first = K.index > 6 ? K.index - 6 : 0;
  for (int i = first; i < K.shown && i < first + 7; ++i) {
    KidTitle *t = &K.rows[K.visible[i]];
    float y = 210 + (i - first) * 104;
    if (K.index == i)
      gfx_rrect(64, y - 16, SB_W - 128, 84, 16, RGB(32, 83, 132));
    text_draw(t->name, 88, y, 34, 600, WHITE_A(255), 0, SB_W - 400, ALIGN_LEFT);
    text_draw(t->certificate.rating, SB_W - 256, y, 30, 500, WHITE_A(210), 0, 160, ALIGN_LEFT);
  }
}
