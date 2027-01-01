/* CUSTOM_FORK: Mandatory Per-Profile Trakt Onboarding Overlay (Apple tvOS Liquid Glass + 1-Click QR & PKCE Device Flow) */
#include "screens/trakt_gate.h"
#include "core/app.h"
#include "core/cloudsync.h"
#include "core/history.h"
#include "core/hit.h"
#include "core/i18n.h"
#include "core/json.h"
#include "core/keys.h"
#include "core/kidslock.h"
#include "core/net.h"
#include "core/prof.h"
#include "core/store.h"
#include "core/stremio.h"
#include "core/traktrows.h"
#include "screens/board.h"
#include "screens/profiles.h"
#include "ui/gfx.h"
#include "ui/glass.h"
#include "ui/icon.h"
#include "ui/orbs.h"
#include "ui/qr.h"
#include "ui/qrcard.h"
#include "ui/sound.h"
#include "ui/text.h"
#include "ui/widgets.h"
#include <math.h>
#include <stdio.h>
#include <string.h>
#include <SDL2/SDL.h>

#define TG_OPTS 5

static struct {
  int open;
  int idx;
  int inSettingsOrQr; /* ONLY allows staying closed while actively inside SCR_SET or qrcard overlay — ZERO bypass! */
  double qrWaitUntil; /* Grace deadline while /oauth/device/code is in flight before qrcard opens */
  int checkedProf;
  double openAt;
  double lastAutoPull;
  char quickUrl[320];
  int quickProf;
  int quickBusy;
  unsigned quickGen;
  Orbs orbs;
} TG;

static Screen overlay;

int trakt_gate_is_open(void) {
  return TG.open;
}

void trakt_gate_close(void) {
  TG.open = 0;
  if (app_overlay == &overlay)
    app_overlay = NULL;
}

void trakt_gate_reset_for_profile(void) {
  TG.inSettingsOrQr = 0;
  TG.qrWaitUntil = 0;
  TG.checkedProf = -1;
  TG.quickUrl[0] = 0;
  TG.quickProf = 0;
  TG.quickGen++;
}

static void on_quick_link(int st, const unsigned char *body, size_t len, void *ud) {
  (void)len;
  unsigned gen = (unsigned)(uintptr_t)ud;
  TG.quickBusy = 0;
  if (gen != TG.quickGen || st != 200 || !body)
    return;
  cJSON *j = net_json(body);
  const char *u = js_str(j, "url", "");
  if (u && *u)
    snprintf(TG.quickUrl, sizeof TG.quickUrl, "%s", u);
  net_json_free(j);
}

static void request_quick_link(void) {
  if (!cloudsync_connected())
    return;
  int cur = prof_current();
  if (cur < 1 || cur > 6)
    cur = 1;
  if (TG.quickBusy && TG.quickProf == cur)
    return;
  TG.quickBusy = 1;
  TG.quickProf = cur;
  TG.quickUrl[0] = 0;
  TG.quickGen++;
  char base[320], url[420], hdr[384];
  cloudsync_base_url(base, sizeof base);
  snprintf(url, sizeof url, "%s/api/profile/%d/trakt/quick-link", base, cur);
  snprintf(hdr, sizeof hdr, "Authorization: Bearer %s\nContent-Type: application/json",
           store_get("cloudSyncToken", ""));
  if (!net_send("POST", url, hdr, "{}", 2, 12000, on_quick_link, (void *)(uintptr_t)TG.quickGen))
    TG.quickBusy = 0;
}

static void on_trakt_connected_cb(void) {
  TG.qrWaitUntil = 0;
  if (traktrows_available()) {
    TG.inSettingsOrQr = 0;
    trakt_gate_close();
    if (cloudsync_connected() && prof_current() > 0)
      cloudsync_push_profile_now(prof_current());
    traktrows_sync_and_reconcile_now();
    app_refresh_boards();
    topnav_relayout();
    toast(T("Trakt connected! Syncing profile history\xe2\x80\xa6"), 3000, NULL);
  }
}

void trakt_gate_open(void) {
  if (TG.open || traktrows_available() || device_kids_active() || !sb_signed_in())
    return;
  TG.open = 1;
  TG.idx = cloudsync_connected() ? 0 : (history_registered(HISTORY_TRAKT) ? 1 : 0);
  TG.openAt = app_now();
  TG.lastAutoPull = app_now();
  TG.inSettingsOrQr = 0;
  TG.qrWaitUntil = 0;
  memset(&TG.orbs, 0, sizeof TG.orbs);
  app_overlay = &overlay;
  topnav_leave();
  if (cloudsync_connected() && (!TG.quickUrl[0] || TG.quickProf != prof_current()))
    request_quick_link();
}

void trakt_gate_maybe_open(void) {
  /* Defensive guard: never allow a closed gate to linger as app_overlay and swallow input! */
  if (!TG.open && app_overlay == &overlay)
    app_overlay = NULL;
  if (TG.open)
    return;
  if (!sb_signed_in() || device_kids_active() || traktrows_available()) {
    TG.inSettingsOrQr = 0;
    TG.qrWaitUntil = 0;
    return;
  }
  /* Allow staying inside Settings or an active overlay (like Trakt 8-digit QR Card or Profile Picker),
     and allow brief grace while /oauth/device/code is in flight before qrcard opens;
     the INSTANT the user exits Settings/overlay without connecting Trakt, re-lock immediately! */
  if (SCR == SCR_LOGIN || SCR == SCR_SET)
    return;
  if (app_overlay || profiles_is_open()) {
    TG.qrWaitUntil = 0; /* qrcard (or another overlay) is now open; re-lock immediately once it closes */
    return;
  }
  if (TG.qrWaitUntil > 0 && app_now() < TG.qrWaitUntil)
    return;
  TG.qrWaitUntil = 0;
  TG.inSettingsOrQr = 0;

  int cur = prof_current();
  if (cur <= 0 && prof_count() > 0)
    return;
  if (TG.checkedProf != cur) {
    TG.checkedProf = cur;
    if (cloudsync_connected())
      cloudsync_pull_now(0);
  }
  trakt_gate_open();
}

static void activate_opt(int i) {
  sound_play(SND_TOGGLE);
  if (i == 0) {
    /* 1-Click Mobile QR (refreshes quick-link + checks Cloud Sync) */
    if (cloudsync_connected()) {
      request_quick_link();
      cloudsync_pull_now(1);
      toast(T("Scan the QR code on the left to authorize Trakt in 1 tap!"), 3200, NULL);
    } else {
      TG.inSettingsOrQr = 1;
      trakt_gate_close();
      app_go(SCR_SET, NULL, 1);
      toast(T("Open Trakt & Cloud Sync to pair your 6-digit code"), 3400, NULL);
    }
  } else if (i == 1) {
    /* Direct TV PKCE Device Flow (trakt.tv/activate + live 8-digit code + QR!) */
    if (history_registered(HISTORY_TRAKT)) {
      TG.inSettingsOrQr = 1;
      TG.qrWaitUntil = app_now() + 15.0; /* prevent re-opening gate before async /oauth/device/code opens qrcard */
      trakt_gate_close();
      history_connect(HISTORY_TRAKT, on_trakt_connected_cb);
    } else {
      toast(T("Configure Trakt Client ID in Web Panel or Settings first"), 3400, NULL);
    }
  } else if (i == 2) {
    /* Sync now & check */
    if (traktrows_available()) {
      on_trakt_connected_cb();
    } else if (cloudsync_connected()) {
      cloudsync_pull_now(1);
      toast(T("Checking Cloud Sync for Trakt\xe2\x80\xa6"), 2600, NULL);
    } else {
      toast(T("Still waiting for Trakt — connect on your phone and press Check again"), 3000, NULL);
    }
  } else if (i == 3) {
    /* Open Settings to configure Cloud Sync / Trakt API keys (returns to Gate if still unconnected!) */
    TG.inSettingsOrQr = 1;
    trakt_gate_close();
    app_go(SCR_SET, NULL, 1);
  } else if (i == 4) {
    /* Switch profile (PF_EXIT so Back from Profile Picker cleanly exits when no profile has Trakt) */
    trakt_gate_close();
    profiles_open(PF_EXIT);
  }
}

static int key(int k) {
  if (!TG.open) {
    if (app_overlay == &overlay)
      app_overlay = NULL;
    return 0;
  }
  if (k == K_UP && TG.idx > 0) {
    TG.idx--;
    sound_focus();
    return 1;
  }
  if (k == K_DOWN && TG.idx + 1 < TG_OPTS) {
    TG.idx++;
    sound_focus();
    return 1;
  }
  if (k == K_OK) {
    activate_opt(TG.idx);
    return 1;
  }
  if (k == K_BACK) {
    /* Mandatory Trakt per profile: 1st Back goes to Profile Picker (PF_EXIT), 2nd Back exits app cleanly */
    sound_play(SND_TAB);
    trakt_gate_close();
    profiles_open(PF_EXIT);
    return 1;
  }
  return 1;
}

static void tick(float dt) {
  if (!TG.open)
    return;
  if (dt > 0.05f)
    dt = 0.05f;
  orbs_step(&TG.orbs, dt, 0, 1.1f, 2.6f);
  if (traktrows_available()) {
    on_trakt_connected_cb();
    return;
  }
  /* Auto-check Cloud Sync every 5 seconds so authorizing on phone unlocks the TV almost instantly! */
  double now = app_now();
  if (cloudsync_connected() && now - TG.lastAutoPull >= 5.0) {
    TG.lastAutoPull = now;
    cloudsync_pull_now(0);
  }
}

static void tg_foc(int i, int b) { (void)b; TG.idx = i; }
static void tg_act(int i, int b) { (void)b; TG.idx = i; activate_opt(i); }

static void draw(void) {
  if (!TG.open)
    return;
  float k = clampf((float)((app_now() - TG.openAt) / 0.28), 0.0f, 1.0f);
  float a = ease_apply(EASE_CSS_EASE, k);

  gfx_rect(0, 0, SB_W, SB_H, RGBA(7, 8, 12, (int)(246 * a)));
  hit_shield(0, 0, SB_W, SB_H);
  orbs_draw_col(&TG.orbs, 0.30f * a, RGB(94, 134, 240), RGB(128, 86, 212));

  float mw = 1440.0f, mh = 800.0f;
  float mx = (SB_W - mw) * 0.5f, my = (SB_H - mh) * 0.5f;
  gfx_opacity_push(a);
  gfx_shadow(mx, my + 24.0f, mw, mh, 32.0f, 74.0f, BLACK_A(215));
  lglass_shell(mx, my, mw, mh, 32.0f, RGBA(14, 15, 22, 232), 1.0f);

  const char *pnm = prof_name();
  char title[128];
  if (pnm && *pnm)
    snprintf(title, sizeof title, "%s — %s", T("Connect Trakt to continue"), pnm);
  else
    snprintf(title, sizeof title, "%s", T("Connect Trakt to continue"));

  text_draw("CINEPAULO  \xc2\xb7  TRAKT SYNC", mx + 64.0f, my + 48.0f, 14, 700, RGB(150, 186, 255), 2.2f, 600.0f,
            ALIGN_LEFT);
  text_draw(title, mx + 64.0f, my + 74.0f, 38, 700, WHITE_A(252), -0.8f, mw - 128.0f, ALIGN_LEFT);
  text_draw(T("Trakt keeps each profile's watch history, Continue Watching, ratings and lists 100% separate and synced across all TVs."),
            mx + 64.0f, my + 128.0f, 19, 400, WHITE_A(168), 0, mw - 128.0f, ALIGN_LEFT);

  gfx_rrect(mx + 64.0f, my + 174.0f, mw - 128.0f, 1.0f, 0, WHITE_A(26));

  /* Left column: Dynamic 1-Click QR Code Card */
  float qrColX = mx + 64.0f, qrColY = my + 206.0f, qrColW = 470.0f, qrColH = 532.0f;
  lglass_shell(qrColX, qrColY, qrColW, qrColH, 24.0f, RGBA(19, 21, 32, 210), 0.95f);

  char panelUrl[320];
  cloudsync_base_url(panelUrl, sizeof panelUrl);
  const char *qrUrl = (TG.idx == 1) ? "https://auth.trakt.tv/activate"
                                    : (TG.quickUrl[0] ? TG.quickUrl : panelUrl);
  const char *qrTitle = (TG.idx == 1) ? T("Activate on trakt.tv/activate")
                        : TG.quickUrl[0] ? T("1-Tap Direct Trakt QR")
                                         : T("Connect via CinePaulo Web Panel");
  const char *qrDesc = (TG.idx == 1)
                           ? T("Press OK on Option 2 to generate your live 8-digit activation code on screen.")
                           : TG.quickUrl[0]
                                 ? T("Point your phone camera here and tap Authorize on Trakt — no password or admin token needed!")
                                 : T("Scan with your phone, open your profile card and tap 'Connect Trakt' (1 click via PKCE).");

  float qrSz = 264.0f;
  float qrX = qrColX + (qrColW - qrSz) * 0.5f;
  float qrY = qrColY + 38.0f;
  qr_draw(qrUrl, qrX, qrY, qrSz, 20.0f, 16.0f);

  text_draw(qrTitle, qrColX + qrColW * 0.5f, qrY + qrSz + 26.0f, 20, 700, WHITE_A(246), -0.2f, qrColW - 44.0f,
            ALIGN_CENTER);
  text_draw_wrapped(qrDesc, qrColX + qrColW * 0.5f, qrY + qrSz + 60.0f, qrColW - 56.0f, 4, 16, 400, WHITE_A(162), 0,
                    ALIGN_CENTER, 24.0f);

  const char *autoHint = cloudsync_connected() ? T("Auto-checking Trakt every 5s\xe2\x80\xa6")
                                               : T("Tip: Pair Cloud Sync so all TVs receive Trakt automatically");
  text_draw(autoHint, qrColX + qrColW * 0.5f, qrColY + qrColH - 42.0f, 14, 600, RGB(144, 214, 178), 0, qrColW - 40.0f,
            ALIGN_CENTER);

  /* Right column: 5 Intuitive Action Cards */
  float rx = qrColX + qrColW + 42.0f;
  float rw = mx + mw - 64.0f - rx;
  float ry = qrColY;
  float rh = 92.0f, rg = 16.0f;

  int reg = history_registered(HISTORY_TRAKT);
  int cs = cloudsync_connected();

  const char *lbls[TG_OPTS] = {
    cs ? T("1. Scan 1-Tap QR Code on Phone (Recommended)") : T("1. Pair Cloud Sync Web Panel (Recommended)"),
    T("2. Connect directly on TV (QR + 8-digit code)"),
    T("3. I already connected — Sync & enter now"),
    T("4. Open Settings (Cloud Sync / Trakt API keys)"),
    T("5. Switch to another profile")
  };
  const char *subs[TG_OPTS] = {
    cs ? T("Opens Trakt authorization directly for this profile — no admin token needed, syncs to all TVs")
       : T("Enter your 6-digit Web Panel code so profiles, avatars & Trakt sync automatically"),
    reg ? T("Generates a live trakt.tv/activate code and QR directly on your TV screen")
        : T("Requires Trakt Client ID configured in Web Panel or Settings first"),
    T("Checks Cloud Sync immediately and loads this profile's Trakt history"),
    T("Configure Cloud Sync pairing or enter your Trakt Client ID (returns here until Trakt is connected)"),
    T("Return to 'Who's watching?' to choose a profile that already has Trakt")
  };
  const char *ics[TG_OPTS] = { "lt_star", "play", "refresh", "nav_set", "ph_back" };

  for (int i = 0; i < TG_OPTS; i++) {
    int foc = (TG.idx == i);
    if (foc) {
      gfx_shadow(rx, ry + 6.0f, rw, rh, 18.0f, 22.0f, WHITE_A(36));
      gfx_rrect(rx, ry, rw, rh, 18.0f, WHITE_A(248));
    } else {
      lglass_shell(rx, ry, rw, rh, 18.0f, RGBA(20, 22, 32, 185), 0.90f);
    }
    uint32_t fg = foc ? RGB(10, 11, 16) : WHITE_A(244);
    uint32_t sfg = foc ? RGBA(10, 11, 16, 175) : WHITE_A(148);
    icon_draw(ics[i], rx + 26.0f, ry + (rh - 26.0f) * 0.5f, 26.0f, fg);
    text_draw(lbls[i], rx + 68.0f, ry + 18.0f, 22, 700, fg, -0.2f, rw - 92.0f, ALIGN_LEFT);
    text_draw(subs[i], rx + 68.0f, ry + 51.0f, 16, 400, sfg, 0, rw - 92.0f, ALIGN_LEFT);
    hit_add(rx, ry, rw, rh, tg_foc, tg_act, i, 0);
    ry += rh + rg;
  }

  gfx_opacity_pop();
}

static Screen overlay = { .key = key, .tick = tick, .draw = draw };
