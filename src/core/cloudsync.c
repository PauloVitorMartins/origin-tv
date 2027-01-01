/* CUSTOM_FORK: Private Cloudflare Worker Cloud Sync for Stremio profiles, custom avatars, Trakt keys, and themes */
#include "core/cloudsync.h"
#include "core/app.h"
#include "core/i18n.h"
#include "core/iptv_lists.h" /* CUSTOM_FORK: sync free M3U playlists & XMLTV EPG from Cloud Sync */
#include "core/json.h"
#include "core/net.h"
#include "core/prof.h"
#include "core/recs.h" /* CUSTOM_FORK: trigger personalized recs immediately when TMDB key syncs */
#include "core/stprof.h"
#include "core/stremio.h"
#include "core/store.h"
#include "core/tmdb.h"
#include "core/trakt.h" /* CUSTOM_FORK: sync Trakt Reviews Client ID automatically */
#include "core/traktrows.h"
#include "screens/board.h"
#include "screens/login.h" /* CUSTOM_FORK: finish Cloud-only login as soon as initial state pull completes */
#include "screens/player.h"
#include "screens/streams.h" /* CUSTOM_FORK: invalidate cached streams when Cloud Sync updates addons/prefs */
#include <SDL2/SDL.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#define CS_POLL_MS 300000U   /* pull every 5 minutes */
#define CS_PUSH_DEBOUNCE 45000U /* CUSTOM_FORK: batch rapid playback saves to avoid excessive cloud writes */
#define CS_PREF_DEBOUNCE 2500U  /* CUSTOM_FORK: push user preference edits quickly so they never reset */
#define CS_DEFAULT_URL "https://origin-plus-sync.stardew-modpack-license-worker.workers.dev"

static struct {
  int pulling, repull, pushing, pairing, pulledOnce, prefDirty, justPaired;
  Uint32 lastPull, lastPush, dirtyAt;
  unsigned lastSerial;
  int lastProf;
  unsigned long long lastPushHash[SP_MAX + 2]; /* CUSTOM_FORK: skip identical PUTs to Cloudflare D1 */
  void (*pairCb)(int ok, const char *msg);
  char status[128];
} CS;

static unsigned long long fnv1a_64(const char *s) {
  unsigned long long h = 14695981039346656037ULL;
  if (!s)
    return h;
  for (const unsigned char *p = (const unsigned char *)s; *p; p++) {
    h ^= (unsigned long long)(*p);
    h *= 1099511628211ULL;
  }
  return h ? h : 1ULL;
}

static int grant_is_trakt(const cJSON *wh) {
  if (!cJSON_IsObject(wh))
    return 0;
  return !strcmp(js_str(wh, "service", ""), "trakt") && *js_str(wh, "token", "") != 0;
}

static void trim_url(char *dst, size_t cap, const char *src) {
  snprintf(dst, cap, "%s", src ? src : "");
  size_t n = strlen(dst);
  while (n > 0 && (dst[n - 1] == '/' || dst[n - 1] == ' ' || dst[n - 1] == '\r' || dst[n - 1] == '\n'))
    dst[--n] = 0;
}

int cloudsync_connected(void) {
  return *store_get("cloudSyncUrl", "") != 0 && *store_get("cloudSyncToken", "") != 0;
}

int cloudsync_auth_token(char *out, size_t cap) {
  if (!out || cap < 2)
    return 0;
  out[0] = 0;
  const char *tok = store_get("cloudSyncToken", "");
  if (!tok || !*tok)
    return 0;
  snprintf(out, cap, "%s", tok);
  return 1;
}

void cloudsync_base_url(char *out, size_t cap) {
  if (!out || !cap)
    return;
  const char *saved = store_get("cloudSyncUrl", "");
  trim_url(out, cap, *saved ? saved : CS_DEFAULT_URL);
}

static void on_meta_push_done(int status, const unsigned char *body, size_t len, void *ud) {
  (void)body;
  (void)len;
  (void)ud;
  if (status >= 200 && status < 300)
    snprintf(CS.status, sizeof CS.status, "Synced (%d profiles)", sp_count());
}

void cloudsync_push_profile_meta(int profileId, const char *name, unsigned color, const char *avatar, const char *pinPlain) {
  if (!cloudsync_connected() || acct_is_nuvio() || profileId < 1 || profileId > SP_MAX)
    return;
  cJSON *obj = cJSON_CreateObject();
  if (!obj)
    return;
  if (name && *name)
    cJSON_AddStringToObject(obj, "name", name);
  char colHex[12];
  snprintf(colHex, sizeof colHex, "#%06X", color & 0xFFFFFFu);
  cJSON_AddStringToObject(obj, "color", colHex);
  cJSON_AddStringToObject(obj, "avatar", avatar ? avatar : "");
  if (pinPlain != NULL)
    cJSON_AddStringToObject(obj, "pin", pinPlain);
  char *json = cJSON_PrintUnformatted(obj);
  cJSON_Delete(obj);
  if (!json)
    return;
  char base[320], url[420], hdr[384];
  cloudsync_base_url(base, sizeof base);
  snprintf(url, sizeof url, "%s/api/profile/%d/meta", base, profileId);
  snprintf(hdr, sizeof hdr, "Authorization: Bearer %s\nContent-Type: application/json",
           store_get("cloudSyncToken", ""));
  net_send("PUT", url, hdr, json, strlen(json), 15000, on_meta_push_done, NULL);
  free(json);
}

const char *cloudsync_status_text(void) {
  if (!cloudsync_connected())
    return T("Not connected (pair with your Web Panel)");
  return CS.status[0] ? CS.status : T("Connected");
}

int cloudsync_save_trakt_app(const char *cid, const char *sec) {
  if (!cid || !*cid)
    return 0;
  cJSON *obj = cJSON_CreateObject();
  if (!obj)
    return 0;
  cJSON_AddStringToObject(obj, "trakt_client_id", cid);
  if (sec && *sec)
    cJSON_AddStringToObject(obj, "trakt_client_secret", sec);
  char *out = cJSON_PrintUnformatted(obj);
  cJSON_Delete(obj);
  if (!out)
    return 0;
  char path[1440];
  snprintf(path, sizeof path, "%s/history-apps.json", store_data_dir());
  int ok = store_write_atomic(path, out, strlen(out));
  free(out);
  return ok;
}

/* Write Trakt app credentials delivered privately by the user's Cloudflare Worker:
   1) Always pass client_id to trakt_key_offer() so Trakt Reviews & Ratings work automatically on all TVs.
   2) Always write history-apps.json (PKCE apps need only client_id; secret is optional!). */
static void apply_trakt_credentials(const cJSON *trakt) {
  if (!cJSON_IsObject(trakt))
    return;
  const char *cid = js_str(trakt, "client_id", "");
  const char *sec = js_str(trakt, "client_secret", "");
  if (*cid) {
    trakt_key_offer(cid, 1);
    cloudsync_save_trakt_app(cid, sec);
  }
}

static unsigned parse_hex_color(const char *s, unsigned fallback) {
  if (!s || !*s)
    return fallback;
  if (*s == '#')
    s++;
  char *end = NULL;
  unsigned long v = strtoul(s, &end, 16);
  return end && end != s ? (unsigned)(v & 0xFFFFFF) : fallback;
}

static void apply_remote_profiles(const cJSON *arr) {
  if (!cJSON_IsArray(arr) || cJSON_GetArraySize(arr) == 0)
    return;
  cJSON *out = cJSON_CreateArray();
  if (!out)
    return;
  const cJSON *item;
  int count = 0;
  cJSON_ArrayForEach(item, arr) {
    if (count >= SP_MAX || !cJSON_IsObject(item))
      continue;
    int id = (int)js_num(item, "id", count + 1);
    if (id < 1 || id > SP_MAX)
      continue;
    const char *name = js_str(item, "name", "");
    if (!*name)
      continue;
    cJSON *row = cJSON_CreateObject();
    cJSON_AddNumberToObject(row, "i", id);
    cJSON_AddStringToObject(row, "name", name);
    const char *colStr = js_str(item, "color", "");
    unsigned col = *colStr ? parse_hex_color(colStr, 0x1E88E5) : (unsigned)js_num(item, "color", 0x1E88E5);
    cJSON_AddNumberToObject(row, "color", col & 0xFFFFFF);
    const char *av = js_str(item, "avatar", "");
    if (*av)
      cJSON_AddStringToObject(row, "avatar", av);
    const char *pin = js_str(item, "pin", "");
    if (*pin) {
      /* Hash plaintext 4-digit PIN from web panel with Origin's scoped digest format */
      char scope[160], digest[24];
      sp_scope(id, scope, sizeof scope);
      sp_pin_digest(scope, pin, digest, sizeof digest);
      cJSON_AddStringToObject(row, "pin", digest);
    }
    cJSON_AddNumberToObject(row, "made", js_num(item, "made", (double)time(NULL)));
    cJSON_AddItemToArray(out, row);
    count++;
  }
  if (count > 0) {
    store_set_node("spProfiles", out);
    sp_apply_local_order(); /* CUSTOM_FORK: keep this TV's local profile order intact */
    /* Verify sp_current() still exists in the remote profile list; otherwise switch to first profile */
    int cur = sp_current(), curExists = 0;
    const cJSON *listNode = store_node("spProfiles"), *pItem;
    cJSON_ArrayForEach(pItem, listNode) {
      if ((int)js_num(pItem, "i", 0) == cur && cur > 0) {
        curExists = 1;
        break;
      }
    }
    if (!curExists) {
      char buf[16];
      snprintf(buf, sizeof buf, "%d", (int)js_num(cJSON_GetArrayItem(listNode, 0), "i", 1));
      store_set("spProfile", buf);
    }
  } else {
    cJSON_Delete(out);
  }
}

/* Ensure a synced Trakt grant always carries a valid client_id (falling back to global traktKey if omitted) */
static cJSON *normalize_trakt_grant(const cJSON *wh) {
  if (!cJSON_IsObject(wh))
    return NULL;
  cJSON *dup = cJSON_Duplicate(wh, 1);
  if (!dup)
    return NULL;
  if (!strcmp(js_str(dup, "service", ""), "trakt") && !*js_str(dup, "client", "")) {
    const char *tk = store_get("traktKey", "");
    if (*tk) {
      cJSON_DeleteItemFromObjectCaseSensitive(dup, "client");
      cJSON_AddStringToObject(dup, "client", tk);
    }
  }
  return dup;
}

static void apply_remote_profile_state(int curId, const cJSON *states, int onlyHealTrakt) {
  if (curId < 1 || !cJSON_IsObject(states))
    return;
  char key[16];
  snprintf(key, sizeof key, "%d", curId);
  const cJSON *st = cJSON_GetObjectItemCaseSensitive(states, key);
  if (!cJSON_IsObject(st))
    return;
  double remoteTs = js_num(st, "updatedAt", 0);
  char tsKey[32], editKey[36];
  snprintf(tsKey, sizeof tsKey, "csProfTs_%d", curId);
  snprintf(editKey, sizeof editKey, "csLocalEditTs_%d", curId);
  double localTs = atof(store_get(tsKey, "0"));
  double localEditTs = atof(store_get(editKey, "0"));
  const cJSON *wh = cJSON_GetObjectItemCaseSensitive(st, "watchHistoryGrant");
  const cJSON *curWh = store_node("watchHistoryGrant");
  const cJSON *remAds = cJSON_GetObjectItemCaseSensitive(st, "profileAddons");
  const cJSON *curAds = store_node("profileAddons");
  /* CUSTOM_FORK: Recover missing profileAddons (e.g. Torrentio RD added in Web Panel or on another TV) even if
     local preferences had pending edits or timestamps matched! */
  int remHasAds = cJSON_IsArray(remAds) && cJSON_GetArraySize(remAds) > 0;
  int curHasAds = cJSON_IsArray(curAds) && cJSON_GetArraySize(curAds) > 0;
  double remAdsTs = js_num(st, "addonsUpdatedAt", 0);
  char adsTsKey[36];
  snprintf(adsTsKey, sizeof adsTsKey, "csAdsTs_%d", curId);
  double locAdsTs = atof(store_get(adsTsKey, "0"));
  int forceAddonsHeal = remHasAds && (!curHasAds || (remAdsTs > 0 && remAdsTs > locAdsTs));
  /* CUSTOM_FORK: Recover a missing/incomplete local Trakt token, or adopt a strictly newer remote token (by expires) */
  int curHasValidClient = grant_is_trakt(curWh) && *js_str(curWh, "client", "") != 0;
  int forceTraktHeal =
      grant_is_trakt(wh) &&
      (!curHasValidClient ||
       (strcmp(js_str(wh, "token", ""), js_str(curWh, "token", "")) != 0 &&
        js_num(wh, "expires", 0) > js_num(curWh, "expires", 0)));
  /* CUSTOM_FORK: If this TV has pending local preference edits newer than the cloud snapshot, preserve local prefs
     but ALWAYS heal a missing/newer Trakt OAuth grant or missing/newer profileAddons! */
  if (onlyHealTrakt || (localEditTs > 0.0 && localEditTs >= remoteTs)) {
    int healed = 0;
    if (forceTraktHeal) {
      cJSON *norm = normalize_trakt_grant(wh);
      if (norm)
        store_set_node("watchHistoryGrant", norm);
      traktrows_forget();
      if (traktrows_available())
        traktrows_sync_now();
      healed = 1;
    }
    if (forceAddonsHeal) {
      store_set_node("profileAddons", cJSON_Duplicate(remAds, 1));
      if (remAdsTs > 0) {
        char ab[32];
        snprintf(ab, sizeof ab, "%.0f", remAdsTs);
        store_set(adsTsKey, ab);
      }
      sb_addons_invalidate();
      sb_meta_addons_changed();
      streams_invalidate_cache();
      board_addons_changed();
      healed = 1;
    }
    if (healed) {
      store_flush();
      topnav_relayout();
      board_invalidate_all();
      if ((SCR == SCR_HOME || SCR == SCR_LIB) && !player_open())
        board_rebuild();
    }
    if (localEditTs > 0.0 && localEditTs >= remoteTs) {
      CS.prefDirty = 1;
      CS.dirtyAt = (SDL_GetTicks() - CS_PREF_DEBOUNCE) | 1;
    }
    return;
  }
  if (remoteTs <= localTs && !forceTraktHeal && !forceAddonsHeal)
    return;

  int changed = 0;
  int usesTrakt = wh ? grant_is_trakt(wh) : grant_is_trakt(curWh);
  if (remoteTs <= localTs && (forceTraktHeal || forceAddonsHeal)) {
    if (forceTraktHeal) {
      cJSON *norm = normalize_trakt_grant(wh);
      if (norm)
        store_set_node("watchHistoryGrant", norm);
      traktrows_forget();
      if (traktrows_available())
        traktrows_sync_now();
    }
    if (forceAddonsHeal) {
      store_set_node("profileAddons", cJSON_Duplicate(remAds, 1));
      if (remAdsTs > 0) {
        char ab[32];
        snprintf(ab, sizeof ab, "%.0f", remAdsTs);
        store_set(adsTsKey, ab);
      }
      sb_addons_invalidate();
      sb_meta_addons_changed();
      streams_invalidate_cache();
      board_addons_changed();
    }
    store_flush();
    topnav_relayout();
    board_invalidate_all();
    if ((SCR == SCR_HOME || SCR == SCR_LIB) && !player_open())
      board_rebuild();
    return;
  }
  const char *syncKeys[] = { "lib",           "cwDismissed",        "homeRows",        "catalogueRows",
                             "recsDismissed", "recsDismissedTT",    "trackMem",        "recentSearches",
                             "profileAddons", "savedCollections",   "traktListOrders", "subsShownLanguages", "streamOnlyLangs" };
  for (int i = 0; i < (int)(sizeof syncKeys / sizeof *syncKeys); i++) {
    /* CUSTOM_FORK: When Trakt is connected, Trakt is the Master for history & Continue Watching (skip lib/cwDismissed) */
    if (usesTrakt && (i == 0 || i == 1))
      continue;
    const cJSON *node = cJSON_GetObjectItemCaseSensitive(st, syncKeys[i]);
    if (node && !cJSON_IsNull(node)) {
      store_set_node(syncKeys[i], cJSON_Duplicate(node, 1));
      changed = 1;
    } else if ((node && cJSON_IsNull(node)) || ((i == 0 || i == 8) && !node)) {
      if (store_node(syncKeys[i])) {
        store_remove(syncKeys[i]);
        changed = 1;
      }
    }
  }
  /* Sync per-profile Trakt/Simkl OAuth grant (connect OR disconnect across all TVs!) */
  if (wh) {
    if (cJSON_IsNull(wh)) {
      if (store_node("watchHistoryGrant")) {
        store_remove("watchHistoryGrant");
        changed = 1;
      }
    } else if (cJSON_IsObject(wh)) {
      cJSON *norm = normalize_trakt_grant(wh);
      if (norm) {
        store_set_node("watchHistoryGrant", norm);
        changed = 1;
      }
    }
  }
  const cJSON *prefs = cJSON_GetObjectItemCaseSensitive(st, "prefs");
  if (cJSON_IsObject(prefs)) {
    const cJSON *kv;
    cJSON_ArrayForEach(kv, prefs) {
      if (kv->string && cJSON_IsString(kv)) {
        store_set(kv->string, kv->valuestring);
        changed = 1;
      }
    }
  }
  if (changed) {
    char tsBuf[32];
    snprintf(tsBuf, sizeof tsBuf, "%.0f", remoteTs);
    store_set(tsKey, tsBuf);
    store_remove(editKey);
    store_flush();
    sb_addons_invalidate();
    sb_meta_addons_changed();
    streams_invalidate_cache();
    lib_invalidate();
    traktrows_forget();
    if (traktrows_available())
      traktrows_sync_now();
    board_addons_changed();
    board_hero_changed();
    board_invalidate_all();
    topnav_relayout();
    if ((SCR == SCR_HOME || SCR == SCR_LIB) && !player_open())
      board_rebuild();
  }
}

static void on_pull_done(int status, const unsigned char *body, size_t len, void *ud) {
  (void)len;
  int manual = (int)(intptr_t)ud;
  CS.pulling = 0;
  CS.pulledOnce = 1;
  CS.lastPull = SDL_GetTicks();
  if (status != 200 || !body) {
    snprintf(CS.status, sizeof CS.status, "Sync error (HTTP %d)", status);
    if (manual)
      toast(CS.status, 3000, NULL);
    if (CS.repull) {
      CS.repull = 0;
      cloudsync_pull_now(0);
    }
    return;
  }
  cJSON *root = net_json(body);
  if (!cJSON_IsObject(root)) {
    net_json_free(root);
    return;
  }
  /* CUSTOM_FORK: Snapshot pending local edits BEFORE remote writes mutate store_serial()!
     When a brand-new TV just paired (CS.justPaired), cloud state ALWAYS wins 100%. */
  int hadPendingLocal = (!CS.justPaired) && (CS.dirtyAt != 0 || CS.prefDirty != 0);
  CS.justPaired = 0;

  if (!acct_is_nuvio() && sb_signed_in())
    apply_remote_profiles(cJSON_GetObjectItemCaseSensitive(root, "profiles"));

  const char *theme = js_str(root, "theme", "");
  if (*theme && strcmp(store_get("seasonalTheme", "auto"), theme) != 0)
    store_set("seasonalTheme", theme);

  apply_trakt_credentials(cJSON_GetObjectItemCaseSensitive(root, "trakt"));

  const char *tmdbKey = js_str(root, "tmdbApiKey", "");
  if (*tmdbKey) {
    int hadTmdb = tmdb_has_key();
    tmdb_key_offer(tmdbKey, 1);
    if (!hadTmdb && tmdb_has_key())
      recs_refresh();
  }

  /* CUSTOM_FORK: Sync free public M3U playlists & EPG URLs configured in the Web Panel */
  const cJSON *iptvArr = cJSON_GetObjectItemCaseSensitive(root, "iptvPlaylists");
  if (cJSON_IsArray(iptvArr) && cJSON_GetArraySize(iptvArr) > 0) {
    int anyValid = 0, anyChanged = 0;
    const cJSON *pl;
    cJSON_ArrayForEach(pl, iptvArr) {
      if (!cJSON_IsObject(pl))
        continue;
      const char *pu = js_str(pl, "url", "");
      if (!*pu)
        continue;
      anyValid = 1;
      const char *pn = js_str(pl, "name", "");
      const char *pe = js_str(pl, "epgUrl", "");
      if (iptv_sync_url(pn, pu, pe) == 1)
        anyChanged = 1;
    }
    if (anyValid && !strcmp(store_get("csLiveAuto", ""), "")) {
      store_set("csLiveAuto", "1");
      if (strcmp(store_get("liveTab", "false"), "true") != 0) {
        store_set("liveTab", "true");
        anyChanged = 1;
      }
    }
    if (anyChanged) {
      board_live_changed();
      topnav_relayout();
    }
  }

  /* CUSTOM_FORK: Sync Global Shared Addons (applied to all profiles alongside per-profile addons) */
  const cJSON *globAds = cJSON_GetObjectItemCaseSensitive(root, "globalAddons");
  if (cJSON_IsArray(globAds)) {
    char *nextG = cJSON_PrintUnformatted(globAds);
    const cJSON *curG = store_node("globalAddons");
    char *prevG = cJSON_IsArray(curG) ? cJSON_PrintUnformatted(curG) : NULL;
    if (nextG && (!prevG || strcmp(nextG, prevG) != 0)) {
      store_set_node("globalAddons", cJSON_Duplicate(globAds, 1));
      sb_addons_invalidate();
      sb_meta_addons_changed();
      streams_invalidate_cache();
    }
    free(nextG);
    free(prevG);
  }

  if (!acct_is_nuvio() && sb_signed_in()) {
    apply_remote_profile_state(sp_current(), cJSON_GetObjectItemCaseSensitive(root, "profileStates"), hadPendingLocal);
    /* Only sync Stremio account addons when a Stremio account is actually linked */
    if (sb_auth_key()) {
      const cJSON *rawAds = store_node("addons");
      if (!cJSON_IsArray(rawAds) || cJSON_GetArraySize(rawAds) <= 1)
        sb_sync_addons(NULL, NULL);
    }
  }

  /* Always re-baseline lastSerial after remote writes so our own pull never looks like a pending local edit! */
  CS.lastSerial = store_serial();
  if (!hadPendingLocal) {
    CS.dirtyAt = 0;
    CS.prefDirty = 0;
  } else {
    /* Genuine local preference edits are pending upload: push them promptly */
    CS.dirtyAt = (SDL_GetTicks() - CS_PREF_DEBOUNCE) | 1;
    CS.prefDirty = 1;
  }
  snprintf(CS.status, sizeof CS.status, "Synced (%d profiles)", sp_count());
  if (manual)
    toast("Cloud Sync updated!", 2500, NULL);
  if (SCR == SCR_LOGIN)
    login_cloud_synced();
  net_json_free(root);
  if (CS.repull) {
    CS.repull = 0;
    cloudsync_pull_now(0);
  }
}

void cloudsync_pull_now(int manual) {
  if (!cloudsync_connected())
    return;
  if (CS.pulling) {
    CS.repull = 1;
    return;
  }
  char base[320], url[400], hdr[320];
  trim_url(base, sizeof base, store_get("cloudSyncUrl", ""));
  snprintf(url, sizeof url, "%s/api/state", base);
  snprintf(hdr, sizeof hdr, "Authorization: Bearer %s", store_get("cloudSyncToken", ""));
  CS.pulling = 1;
  if (!net_get_hdr(url, hdr, on_pull_done, (void *)(intptr_t)manual))
    CS.pulling = 0;
}

typedef struct {
  int profileId;
  unsigned long long hash;
  double nowSec;
} PushCtx;

static void on_push_done(int status, const unsigned char *body, size_t len, void *ud) {
  (void)len;
  PushCtx *ctx = (PushCtx *)ud;
  if (CS.pushing > 0)
    CS.pushing--;
  CS.lastPush = SDL_GetTicks();
  if (status >= 200 && status < 300) {
    if (ctx && ctx->profileId >= 1 && ctx->profileId <= SP_MAX && ctx->hash != 0) {
      double syncedTs = ctx->nowSec;
      if (body && len > 0) {
        cJSON *resp = net_json(body);
        double srvTs = js_num(resp, "updatedAt", 0);
        if (srvTs > syncedTs)
          syncedTs = srvTs;
        net_json_free(resp);
      }
      CS.lastPushHash[ctx->profileId] = ctx->hash;
      char tsKey[32], tsBuf[32], editKey[36];
      snprintf(tsKey, sizeof tsKey, "csProfTs_%d", ctx->profileId);
      snprintf(editKey, sizeof editKey, "csLocalEditTs_%d", ctx->profileId);
      snprintf(tsBuf, sizeof tsBuf, "%.0f", syncedTs);
      store_set(tsKey, tsBuf);
      double localEditTs = atof(store_get(editKey, "0"));
      if (localEditTs <= ctx->nowSec)
        store_remove(editKey);
      store_flush();
      CS.lastSerial = store_serial();
    }
    snprintf(CS.status, sizeof CS.status, "Synced (%d profiles)", sp_count());
  }
  free(ctx);
}

static void push_profile(int profileId, int force) {
  if (!cloudsync_connected() || acct_is_nuvio() || !sb_signed_in() || profileId < 1)
    return;
  /* Safety guard: NEVER push the currently loaded store under a different profile's ID! */
  if (profileId != sp_current())
    return;
  if (!force && (CS.pushing > 0 || !CS.pulledOnce))
    return;
  cJSON *payload = cJSON_CreateObject();
  if (!payload)
    return;
  cJSON *wh = store_node("watchHistoryGrant");
  int usesTrakt = grant_is_trakt(wh);
  const char *syncKeys[] = { "lib",           "cwDismissed",        "homeRows",        "catalogueRows",
                             "recsDismissed", "recsDismissedTT",    "trackMem",        "recentSearches",
                             "profileAddons", "savedCollections",   "traktListOrders", "subsShownLanguages", "streamOnlyLangs" };
  for (int i = 0; i < (int)(sizeof syncKeys / sizeof *syncKeys); i++) {
    /* CUSTOM_FORK: Trakt-connected profiles do NOT upload lib/cwDismissed to Cloudflare D1 (Trakt is Master!) */
    if (usesTrakt && (i == 0 || i == 1))
      continue;
    cJSON *node = store_node(syncKeys[i]);
    if (node)
      cJSON_AddItemToObject(payload, syncKeys[i], cJSON_Duplicate(node, 1));
    else if (i == 0)
      cJSON_AddItemToObject(payload, "lib", cJSON_CreateObject());
  }
  /* CUSTOM_FORK: Only push watchHistoryGrant when valid; NEVER send null from TV to avoid wiping server Trakt token! */
  if (grant_is_trakt(wh) || (wh && cJSON_IsObject(wh) && *js_str(wh, "token", "")))
    cJSON_AddItemToObject(payload, "watchHistoryGrant", cJSON_Duplicate(wh, 1));
  const char *prefKeys[] = {
    /* Recommendations & language */
    "recsOn", "recsPaused", "recsHideCinema", "recsNoAnime", "recsRegion", "recsLangs",
    "recsLang1", "recsLang2", "recsLang3", "recsLang4", "recsLang5", "recsLang6", "recsLang7", "recsLang8",
    /* Subtitles (complete set matching settings.c!) */
    "subsLang", "subsLang2", "subsLang3", "subtitleSize", "subsPos", "subsColor", "subsBgStyle", "subsEdge", "subsFont",
    "subsFontName", "subsFontPath", "subsOpacity", "subsOutlineColor", "subsHdrOpacity", "subsAssStyle",
    "subsAutoSync", "subsAutoTranslate", "subsFileFirst", "subsForced", "subsOpenSubtitles", "subsProvider", "subsShown",
    /* Audio */
    "langUnified", "defaultAudioTrack", "audioLang2", "audioLang3", "enableDefaultAudioTrack", "forceOrigAudio", "origLangs", "audioStereo", "audioDelay",
    "dtsMode", "truehdMode", "playerVol",
    /* Player & playback */
    "seekStep", "instantSeek", "seekPreview", "bingeWatch", "enableNextVideo", "autoSkipIntro", "bufferAhead",
    "aspectMode", "matchFrameRate", "dvPrefer", "dv5Convert", "dv7Convert", "holdToBoost", "sleepTimer",
    "externalPlayer", "pictureInPicture", "pipAuto", "autoBest", "autoBestMode", "autoBestNoLang",
    "autoBestOrder", "autoBestRank", "autoBestWait", "autoAddonOrder", "preserveAddonOrder", "prefRes",
    "prefQuality", "prefStreamType", "streamOnly", "ownConnectionFirst", "lanStream",
    "downloadsWifi", "nerdStats", "partyOn", "discordStatus",
    /* Interface, Home & Tabs */
    "uiLang", "tvUiLocale", "uiScale", "uiSound", "uiSoundVol", "screenFit", "accent", "highQualityArt",
    "seasonalTheme", "homeLayout", "homeMyList", "homeCollections", "heroSource", "posterCards", "posterShine",
    "cwCards", "cwUpcoming", "cardDelay", "cardGrow", "bgTrailer", "bgTrailerVol", "bgAudio", "bgPreview",
    "trailerLang", "reduceMotion", "ssDelay", "iconTitle", "titleHide", "watchNextRow", "askProfile", "updAuto",
    "libSort", "eggUnaired", "tmdbNoNuvio",
    "discoverTab", "collectionsTab", "streamingsTab", "novelasTab", "historyTab", "letterboxdTab",
    "netflixTab", "appleTab", "maxTab", "primeTab", "disneyTab", "globoTab", "paramountTab",
    "mcuTab", "showsTab", "moviesTab", "animeTab", "catalogueTab", "liveTab", "videosTab",
    "inheritStremioAddons", "addonMeta", "liveAddon", "liveOpen", "searchFrom", "sugLang",
    "histGroupEps", "histDedup", "letterboxdUser", "letterboxdLists"
  };
  cJSON *prefs = cJSON_CreateObject();
  if (prefs) {
    for (int i = 0; i < (int)(sizeof prefKeys / sizeof *prefKeys); i++) {
      /* CUSTOM_FORK: Include explicitly set empty strings (e.g. Off for 2nd/3rd language) so clearing syncs too! */
      const cJSON *nd = store_node(prefKeys[i]);
      if (nd && cJSON_IsString(nd) && nd->valuestring)
        cJSON_AddStringToObject(prefs, prefKeys[i], nd->valuestring);
    }
    if (!cJSON_GetObjectItemCaseSensitive(prefs, "inheritStremioAddons"))
      cJSON_AddStringToObject(prefs, "inheritStremioAddons", sb_profile_inherit_addons() ? "true" : "false");
    /* Sync per-profile addon enable/disable toggles (adOn_<addonKey>) */
    const cJSON *ads = sb_addons_account(), *ad;
    cJSON_ArrayForEach(ad, ads) {
      char k[300], sk[320];
      sb_addon_key(ad, k, sizeof k);
      if (!*k)
        continue;
      snprintf(sk, sizeof sk, "adOn_%s", k);
      const char *v = store_get(sk, "");
      if (*v)
        cJSON_AddStringToObject(prefs, sk, v);
    }
    cJSON_AddItemToObject(payload, "prefs", prefs);
  }
  /* CUSTOM_FORK: Compute FNV-1a hash of config payload (without updatedAt); skip PUT if nothing actually changed! */
  char *hashJson = cJSON_PrintUnformatted(payload);
  unsigned long long h = hashJson ? fnv1a_64(hashJson) : 0;
  free(hashJson);
  if (!force && profileId >= 1 && profileId <= SP_MAX && h != 0 && CS.lastPushHash[profileId] == h) {
    cJSON_Delete(payload);
    return;
  }

  double nowSec = (double)time(NULL);
  cJSON_AddNumberToObject(payload, "updatedAt", nowSec);
  char *json = cJSON_PrintUnformatted(payload);
  cJSON_Delete(payload);
  if (!json)
    return;

  PushCtx *ctx = malloc(sizeof *ctx);
  if (ctx) {
    ctx->profileId = profileId;
    ctx->hash = h;
    ctx->nowSec = nowSec;
  }

  char base[320], url[420], hdr[384];
  trim_url(base, sizeof base, store_get("cloudSyncUrl", ""));
  snprintf(url, sizeof url, "%s/api/profile/%d/state", base, profileId);
  snprintf(hdr, sizeof hdr, "Authorization: Bearer %s\nContent-Type: application/json",
           store_get("cloudSyncToken", ""));
  CS.pushing++;
  if (!net_send("PUT", url, hdr, json, strlen(json), 15000, on_push_done, ctx)) {
    if (CS.pushing > 0)
      CS.pushing--;
    free(ctx);
  }
  free(json);
}

void cloudsync_push_profile_now(int profileId) {
  push_profile(profileId, 0);
}

void cloudsync_mark_pref_dirty(void) {
  if (!cloudsync_connected() || acct_is_nuvio() || !sb_signed_in())
    return;
  int cur = sp_current();
  if (cur >= 1 && cur <= SP_MAX) {
    char editKey[36], tsBuf[32];
    snprintf(editKey, sizeof editKey, "csLocalEditTs_%d", cur);
    snprintf(tsBuf, sizeof tsBuf, "%.0f", (double)time(NULL));
    store_set(editKey, tsBuf);
    store_flush();
  }
  CS.prefDirty = 1;
  CS.dirtyAt = SDL_GetTicks() | 1;
  CS.lastSerial = store_serial();
}

void cloudsync_flush_profile_now(void) {
  if (!cloudsync_connected() || acct_is_nuvio() || !sb_signed_in())
    return;
  if (!CS.dirtyAt && !CS.prefDirty && store_serial() == CS.lastSerial)
    return;
  CS.dirtyAt = 0;
  CS.prefDirty = 0;
  CS.lastSerial = store_serial();
  int cur = sp_current();
  if (cur > 0)
    push_profile(cur, 1);
}

void cloudsync_before_profile_switch(int oldId) {
  if (!cloudsync_connected() || acct_is_nuvio())
    return;
  CS.dirtyAt = 0;
  if (oldId > 0)
    push_profile(oldId, 1);
}

void cloudsync_after_profile_switch(int newId) {
  if (!cloudsync_connected() || acct_is_nuvio())
    return;
  CS.lastProf = newId;
  CS.lastSerial = store_serial();
  CS.dirtyAt = 0;
  CS.prefDirty = 0;
  cloudsync_pull_now(0);
}

static void on_pair_done(int status, const unsigned char *body, size_t len, void *ud) {
  (void)len;
  char *base = (char *)ud;
  CS.pairing = 0;
  void (*cb)(int, const char *) = CS.pairCb;
  CS.pairCb = NULL;
  if (status != 200 || !body) {
    free(base);
    if (cb)
      cb(0, "Pairing failed: check URL and code");
    return;
  }
  cJSON *j = net_json(body);
  const char *tok = js_str(j, "token", "");
  if (!*tok) {
    net_json_free(j);
    free(base);
    if (cb)
      cb(0, "Invalid pairing response");
    return;
  }
  store_set("cloudSyncUrl", base);
  store_set("cloudSyncToken", tok);
  net_json_free(j);
  free(base);
  CS.justPaired = 1;
  CS.dirtyAt = 0;
  CS.prefDirty = 0;
  CS.lastSerial = store_serial();
  cloudsync_pull_now(1);
  if (cb)
    cb(1, "Cloud Sync paired!");
}

void cloudsync_configure(const char *input, void (*done)(int ok, const char *msg)) {
  if (!input || !*input) {
    if (done)
      done(0, "Enter 6-digit code or URL#CODE");
    return;
  }
  char base[320], code[160];
  /* Accept either plain 6-digit code (uses default Worker URL) OR "https://your-worker.workers.dev#CODE" */
  const char *hash = strchr(input, '#');
  if (hash && hash > input && hash[1]) {
    size_t blen = (size_t)(hash - input);
    if (blen >= sizeof base)
      blen = sizeof base - 1;
    memcpy(base, input, blen);
    base[blen] = 0;
    trim_url(base, sizeof base, base);
    snprintf(code, sizeof code, "%s", hash + 1);
  } else if (strstr(input, "://") == NULL) {
    const char *saved = store_get("cloudSyncUrl", "");
    trim_url(base, sizeof base, *saved ? saved : CS_DEFAULT_URL);
    snprintf(code, sizeof code, "%s", input);
  } else {
    if (done)
      done(0, "Format: 6-digit CODE or URL#CODE");
    return;
  }
  /* Trim whitespace around code */
  size_t clen = strlen(code);
  while (clen > 0 && (code[clen - 1] == ' ' || code[clen - 1] == '\r' || code[clen - 1] == '\n'))
    code[--clen] = 0;
  if (!*code) {
    if (done)
      done(0, "Enter 6-digit code");
    return;
  }

  /* Long bearer token (>= 24 chars): save directly without calling /api/pair */
  if (strlen(code) >= 24) {
    store_set("cloudSyncUrl", base);
    store_set("cloudSyncToken", code);
    CS.justPaired = 1;
    CS.dirtyAt = 0;
    CS.prefDirty = 0;
    CS.lastSerial = store_serial();
    cloudsync_pull_now(1);
    if (done)
      done(1, "Cloud Sync connected!");
    return;
  }

  /* Short pairing code: exchange at POST /api/pair (JSON-escaped via cJSON) */
  char url[400];
  snprintf(url, sizeof url, "%s/api/pair", base);
  cJSON *req = cJSON_CreateObject();
  cJSON_AddStringToObject(req, "code", code);
  char *body = cJSON_PrintUnformatted(req);
  cJSON_Delete(req);
  if (!body) {
    if (done)
      done(0, "Out of memory");
    return;
  }
  char *baseCopy = strdup(base);
  CS.pairing = 1;
  CS.pairCb = done;
  if (!net_post_json(url, body, on_pair_done, baseCopy)) {
    CS.pairing = 0;
    CS.pairCb = NULL;
    free(baseCopy);
    free(body);
    if (done)
      done(0, "Network request failed");
    return;
  }
  free(body);
}

void cloudsync_disconnect(void) {
  store_remove("cloudSyncUrl");
  store_remove("cloudSyncToken");
  CS.status[0] = 0;
  CS.pulledOnce = 0;
  CS.dirtyAt = 0;
  CS.lastPull = 0;
  CS.repull = 0;
  memset(CS.lastPushHash, 0, sizeof CS.lastPushHash);
}

void cloudsync_init(void) {
  memset(&CS, 0, sizeof CS);
  CS.lastSerial = store_serial();
  CS.lastProf = sp_current();
  if (CS.lastProf >= 1 && CS.lastProf <= SP_MAX) {
    char editKey[36];
    snprintf(editKey, sizeof editKey, "csLocalEditTs_%d", CS.lastProf);
    if (atof(store_get(editKey, "0")) > 0.0) {
      CS.prefDirty = 1;
      CS.dirtyAt = SDL_GetTicks() | 1;
    }
  }
  if (cloudsync_connected())
    cloudsync_pull_now(0);
}

void cloudsync_tick(void) {
  if (!cloudsync_connected() || acct_is_nuvio() || !sb_signed_in())
    return;
  Uint32 now = SDL_GetTicks();
  if (!CS.pulling && (CS.lastPull == 0 || now - CS.lastPull >= CS_POLL_MS))
    cloudsync_pull_now(0);

  unsigned ser = store_serial();
  if (ser != CS.lastSerial) {
    CS.lastSerial = ser;
    CS.dirtyAt = now | 1;
  }
  Uint32 waitMs = CS.prefDirty ? CS_PREF_DEBOUNCE : CS_PUSH_DEBOUNCE;
  if (CS.dirtyAt && !CS.pushing && !CS.pulling && now - CS.dirtyAt >= waitMs) {
    CS.dirtyAt = 0;
    CS.prefDirty = 0;
    int cur = sp_current();
    if (cur > 0)
      cloudsync_push_profile_now(cur);
  }
}
