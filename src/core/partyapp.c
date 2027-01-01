/* CUSTOM_FORK: CinePaulo Native Watch Party (Cloudflare D1) + Live Family Invites & Unified Inbox Poll */
#include "core/partyapp.h"
#include "core/app.h"
#include "core/cloudsync.h"
#include "core/i18n.h"
#include "core/json.h"
#include "core/kidslock.h"
#include "core/net.h"
#include "core/store.h"
#include "core/stremio.h"
#include "core/stprof.h"
#include "core/traktrows.h"
#include "platform/plat.h"
#include "screens/party_ui.h"
#include "screens/player.h"
#include "screens/profiles.h"
#include "screens/trakt_gate.h"
#include <ctype.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#define WP_POLL_MS 2000.0
#define WP_INBOX_MS 12000.0
#define WP_INBOX_PLAYER_MS 18000.0
#define WP_LOCAL_CHECK_MS 250.0
#define WP_MAX_RECS 64
#define WP_MAX_ACT 8

static struct {
  int active, connected, busy;
  int isHost, hostOnly, behind;
  int paused;
  float rate;
  long long posMs;       /* room position at stateAtMs */
  long long stateAtMs;   /* server ms when posMs was recorded */
  long long serverOffMs; /* serverNowMs - localNowMs */
  int seq, appliedSeq;
  char code[16];
  char mediaKey[PARTY_KEY];
  PartyMedia media;
  char hostDeviceId[PARTY_ID];
  char lastActor[64];
  char lastAction[24];
  int nMembers;
  PartyMemberView members[PARTY_MAX_MEMBERS];
  unsigned serial;

  /* Local playback tracker to detect user pause/resume/seek */
  int localKnown;
  int lastLocalPlaying;
  double lastLocalPosMs;
  double lastLocalCheck;
  double lastPollAt;
  double suppressUntil; /* ignore local echo right after applying remote state */
  int pollInflight;

  /* Unified family inbox (Watch Party invite + recommendations + quick messages + live activity hub) */
  double lastInboxAt;
  int inboxInflight;
  unsigned inboxGen;
  int inboxProfId;
  char dismissedCode[16];
  char toastedCode[16];
  char alertedRecId[64];
  char lastMsgId[64];
  char lastReactionId[64];
  int unseenRecs;
  int unreadMsgs;
  long long serverNowSec;
  FamilyMessage unreadList[16];
  int unreadListN;
  unsigned recsVersion;
  unsigned recsFetchedVer;
  unsigned recsListVer;
  int recsInflight;
  FamilyRec recs[WP_MAX_RECS];
  int nRecs;
  FamilyActivity acts[WP_MAX_ACT];
  int nActs;
  unsigned lastWatchedVer;
  int hasPendingRecAlert;
  FamilyRec pendingRecAlert;
  int pendingRecCount;
  double pendingRecWaitAt;
  int hasPendingMenuMsg;
  FamilyMessage pendingMenuMsgs[16];
  int pendingMenuN;
  int pendingMenuUnread;
  char pendingMenuNewestId[64];

  /* Active create/join callback */
  PartyAppCb pendingCb;
  void *pendingUd;
  unsigned gen;
} W;

static long long now_ms(void) {
  return (long long)(app_now() * 1000.0);
}

static void device_id(char *out, size_t cap) {
  const char *have = store_get("cpPartyDev", "");
  if (strlen(have) >= 12 && strlen(have) < cap) {
    snprintf(out, cap, "%s", have);
    return;
  }
  static const char AL[] = "abcdefghijklmnopqrstuvwxyz0123456789";
  unsigned char r[16];
  if (!plat_random(r, sizeof r))
    for (size_t i = 0; i < sizeof r; i++)
      r[i] = (unsigned char)rand();
  char id[40] = "cp-";
  size_t n = strlen(id);
  for (size_t i = 0; i < sizeof r && n + 1 < sizeof id; i++)
    id[n++] = AL[r[i] % (sizeof AL - 1)];
  id[n] = 0;
  store_set("cpPartyDev", id);
  snprintf(out, cap, "%s", id);
}

static void current_profile_info(int *pidOut, char *nameOut, size_t ncap, char *avOut, size_t acap) {
  int pid = sp_current();
  if (pid <= 0)
    pid = 1;
  if (pidOut)
    *pidOut = pid;
  const char *nm = sp_name();
  if (nameOut && ncap)
    snprintf(nameOut, ncap, "%s", nm && *nm ? nm : "CinePaulo");
  if (avOut && acap) {
    avOut[0] = 0;
    for (int i = 0; i < sp_count(); i++) {
      NvProfile p;
      if (sp_get(i, &p) && p.index == pid) {
        snprintf(avOut, acap, "%s", p.avatar);
        break;
      }
    }
  }
}

static int make_auth_hdr(char *out, size_t cap, int json) {
  char tok[256];
  if (!cloudsync_auth_token(tok, sizeof tok))
    return 0;
  if (json)
    snprintf(out, cap, "Authorization: Bearer %s\nContent-Type: application/json", tok);
  else
    snprintf(out, cap, "Authorization: Bearer %s", tok);
  return 1;
}

static void norm_code(const char *in, char *out, size_t cap) {
  char clean[16];
  size_t k = 0;
  for (const char *p = in ? in : ""; *p && k + 1 < sizeof clean; p++) {
    unsigned char c = (unsigned char)*p;
    if (isalnum(c))
      clean[k++] = (char)toupper(c);
  }
  clean[k] = 0;
  if (!strncmp(clean, "CP", 2) && k >= 6)
    snprintf(out, cap, "CP-%.4s", clean + 2);
  else if (k == 4)
    snprintf(out, cap, "CP-%s", clean);
  else
    snprintf(out, cap, "%s", clean);
}

static long long expected_room_ms(void) {
  if (!W.active)
    return 0;
  if (W.paused)
    return W.posMs;
  long long srvNow = now_ms() + W.serverOffMs;
  long long elapsed = srvNow - W.stateAtMs;
  if (elapsed < 0)
    elapsed = 0;
  float r = W.rate > 0.2f ? W.rate : 1.0f;
  return W.posMs + (long long)((double)elapsed * (double)r);
}

static void say_time(char *out, size_t cap, long long ms) {
  long long s = ms / 1000;
  if (s < 0)
    s = 0;
  if (s >= 3600)
    snprintf(out, cap, "%lld:%02lld:%02lld", s / 3600, (s / 60) % 60, s % 60);
  else
    snprintf(out, cap, "%lld:%02lld", s / 60, s % 60);
}

static void parse_media_json(const cJSON *m, PartyMedia *out) {
  memset(out, 0, sizeof *out);
  out->season = -1;
  out->episode = -1;
  if (!m)
    return;
  snprintf(out->type, sizeof out->type, "%s", js_str(m, "type", "movie"));
  snprintf(out->metaType, sizeof out->metaType, "%s", out->type);
  snprintf(out->metaId, sizeof out->metaId, "%s", js_str(m, "metaId", ""));
  snprintf(out->videoId, sizeof out->videoId, "%s", js_str(m, "videoId", ""));
  snprintf(out->title, sizeof out->title, "%s", js_str(m, "title", ""));
  snprintf(out->episodeTitle, sizeof out->episodeTitle, "%s", js_str(m, "episodeTitle", ""));
  out->season = (int)js_num(m, "season", -1);
  out->episode = (int)js_num(m, "episode", -1);
}

static void apply_room_json(const cJSON *root, int isJoinOrCreate) {
  const cJSON *room = js_obj(root, "room");
  if (!room)
    return;
  double srvNow = js_num(root, "serverNowMs", 0);
  if (srvNow > 1e11)
    W.serverOffMs = (long long)srvNow - now_ms();

  if (js_bool(room, "ended", 0)) {
    W.active = 0;
    W.connected = 0;
    W.serial++;
    player_party_reset_rate();
    toast(T("The party ended"), 3800, NULL);
    return;
  }

  char dev[PARTY_ID];
  device_id(dev, sizeof dev);
  int prevSeq = W.seq;
  int prevMembers = W.nMembers;
  char prevKey[PARTY_KEY];
  snprintf(prevKey, sizeof prevKey, "%s", W.mediaKey);

  snprintf(W.code, sizeof W.code, "%s", js_str(room, "code", W.code));
  snprintf(W.hostDeviceId, sizeof W.hostDeviceId, "%s", js_str(room, "hostDeviceId", ""));
  W.isHost = !strcmp(W.hostDeviceId, dev);
  W.hostOnly = js_bool(room, "hostOnly", 0);
  W.posMs = (long long)js_num(room, "posMs", 0);
  W.stateAtMs = (long long)js_num(room, "stateAtMs", srvNow > 0 ? srvNow : (double)(now_ms() + W.serverOffMs));
  W.paused = js_bool(room, "paused", 0);
  W.rate = (float)js_num(room, "rate", 1.0);
  if (W.rate < 0.25f || W.rate > 4.0f)
    W.rate = 1.0f;
  W.seq = (int)js_num(room, "seq", W.seq);
  snprintf(W.lastActor, sizeof W.lastActor, "%s", js_str(room, "lastActor", ""));
  snprintf(W.lastAction, sizeof W.lastAction, "%s", js_str(room, "lastAction", ""));

  parse_media_json(js_obj(room, "media"), &W.media);
  party_media_key(&W.media, W.mediaKey);

  const cJSON *mems = js_arr(room, "members");
  W.nMembers = 0;
  if (mems) {
    const cJSON *m;
    cJSON_ArrayForEach(m, mems) {
      if (W.nMembers >= PARTY_MAX_MEMBERS)
        break;
      PartyMemberView *mv = &W.members[W.nMembers++];
      memset(mv, 0, sizeof *mv);
      snprintf(mv->name, sizeof mv->name, "%s", js_str(m, "name", "CinePaulo"));
      mv->isHost = js_bool(m, "isHost", 0);
      mv->isSelf = !strcmp(js_str(m, "deviceId", ""), dev);
      mv->here = 1;
      mv->status = PM_READY;
    }
  }
  W.active = 1;
  W.connected = 1;
  W.serial++;

  if (!isJoinOrCreate && W.nMembers > prevMembers && prevMembers > 0) {
    const char *joined = W.members[W.nMembers - 1].name;
    if (!W.members[W.nMembers - 1].isSelf)
      toast(T1("{name} joined the party", "name", joined), 3000, NULL);
  }

  /* Live Watch Party reaction bubble delivered piggyback inside the 2s room poll (zero extra requests!) */
  const cJSON *react = js_obj(room, "reaction");
  if (react) {
    const char *rid = js_str(react, "id", "");
    long long rat = (long long)js_num(react, "atMs", 0);
    long long srv = (long long)srvNow;
    if (*rid && strcmp(rid, W.lastReactionId) != 0) {
      snprintf(W.lastReactionId, sizeof W.lastReactionId, "%s", rid);
      int rpid = (int)js_num(react, "fromProfileId", 0);
      if (!isJoinOrCreate && rpid != sp_current() && (!srv || !rat || llabs(srv - rat) <= 10000)) {
        const char *rname = js_str(react, "fromName", "CinePaulo");
        const char *rkind = js_str(react, "kind", "love");
        party_ui_show_reaction(rname, rkind);
      }
    }
  }

  /* If guest just joined or host switched episode/movie, open the party media in the player! */
  if (isJoinOrCreate && !W.isHost) {
    W.appliedSeq = W.seq;
    W.suppressUntil = app_now() + 3.0;
    if (!player_party_open(&W.media))
      toast(T("Unsupported party video"), 3500, NULL);
    return;
  }
  if (!isJoinOrCreate && prevKey[0] && W.mediaKey[0] && strcmp(prevKey, W.mediaKey) != 0 && !W.isHost) {
    W.appliedSeq = W.seq;
    W.suppressUntil = app_now() + 3.0;
    player_party_open(&W.media);
    return;
  }

  /* Apply remote pause/resume/seek changes */
  if (!isJoinOrCreate && W.seq > prevSeq && W.seq > W.appliedSeq) {
    W.appliedSeq = W.seq;
    PartyLocal loc;
    player_party_local(&loc);
    if (loc.open && !strcmp(loc.key, W.mediaKey)) {
      W.suppressUntil = app_now() + 2.2;
      int wantPlay = !W.paused;
      if (loc.playing != wantPlay) {
        player_cast(W.paused ? 1 : 2, 0);
        W.lastLocalPlaying = wantPlay;
      }
      long long expMs = expected_room_ms();
      if (loc.hasPos && llabs(expMs - (long long)loc.posMs) > 1800) {
        player_party_seek((double)expMs / 1000.0);
        W.lastLocalPosMs = (double)expMs;
      }
      char meName[64];
      current_profile_info(NULL, meName, sizeof meName, NULL, 0);
      if (W.lastActor[0] && strcmp(W.lastActor, meName) != 0) {
        if (!strcmp(W.lastAction, "paused"))
          toast(T1("{name} paused", "name", W.lastActor), 2200, NULL);
        else if (!strcmp(W.lastAction, "resumed"))
          toast(T1("{name} resumed", "name", W.lastActor), 2200, NULL);
        else if (!strcmp(W.lastAction, "seeked")) {
          char tb[24];
          say_time(tb, sizeof tb, expMs);
          toast(T2("{name} jumped to {time}", "name", W.lastActor, "time", tb), 2400, NULL);
        }
      }
    }
  }
}

static void push_state(long long posMs, int paused, const char *action, int includeMedia, int hostOnlyOverride) {
  if (!W.active || !W.code[0])
    return;
  char base[320], url[440], hdr[384], dev[PARTY_ID], meName[64];
  cloudsync_base_url(base, sizeof base);
  if (!make_auth_hdr(hdr, sizeof hdr, 1))
    return;
  device_id(dev, sizeof dev);
  current_profile_info(NULL, meName, sizeof meName, NULL, 0);
  snprintf(url, sizeof url, "%s/api/party/%s/state", base, W.code);

  cJSON *j = cJSON_CreateObject();
  cJSON_AddStringToObject(j, "deviceId", dev);
  cJSON_AddNumberToObject(j, "posMs", (double)(posMs < 0 ? 0 : posMs));
  cJSON_AddBoolToObject(j, "paused", paused != 0);
  cJSON_AddNumberToObject(j, "rate", 1.0);
  cJSON_AddStringToObject(j, "actor", meName);
  if (action && *action)
    cJSON_AddStringToObject(j, "action", action);
  if (hostOnlyOverride >= 0)
    cJSON_AddBoolToObject(j, "hostOnly", hostOnlyOverride != 0);
  if (includeMedia) {
    PartyMedia m;
    if (player_party_describe(&m)) {
      cJSON *mj = cJSON_CreateObject();
      cJSON_AddStringToObject(mj, "type", m.type);
      cJSON_AddStringToObject(mj, "metaId", m.metaId);
      cJSON_AddStringToObject(mj, "videoId", m.videoId);
      cJSON_AddStringToObject(mj, "title", m.title);
      cJSON_AddStringToObject(mj, "episodeTitle", m.episodeTitle);
      cJSON_AddNumberToObject(mj, "season", m.season);
      cJSON_AddNumberToObject(mj, "episode", m.episode);
      cJSON_AddItemToObject(j, "media", mj);
    }
  }
  char *body = cJSON_PrintUnformatted(j);
  cJSON_Delete(j);
  if (!body)
    return;
  W.posMs = posMs < 0 ? 0 : posMs;
  W.stateAtMs = now_ms() + W.serverOffMs;
  W.paused = paused != 0;
  W.seq++;
  W.appliedSeq = W.seq;
  net_post_hdr_t(url, body, NULL, hdr, 8000, NULL, NULL);
  free(body);
}

static void on_create_or_join(int st, const unsigned char *body, size_t len, void *ud) {
  (void)len;
  unsigned gen = (unsigned)(uintptr_t)ud;
  if (gen != W.gen)
    return;
  W.busy = 0;
  PartyAppCb cb = W.pendingCb;
  void *cbud = W.pendingUd;
  W.pendingCb = NULL;
  W.pendingUd = NULL;
  int err = PERR_NETWORK;
  if (st == 200 && body) {
    cJSON *j = net_json(body);
    if (j && js_bool(j, "ok", 0)) {
      apply_room_json(j, 1);
      err = PERR_NONE;
    }
    net_json_free(j);
  } else if (st == 404) {
    err = PERR_NOT_FOUND;
  } else if (st == 410) {
    err = PERR_ENDED;
  }
  if (cb)
    cb(err, cbud);
}

static void on_poll_room(int st, const unsigned char *body, size_t len, void *ud) {
  (void)len;
  unsigned gen = (unsigned)(uintptr_t)ud;
  W.pollInflight = 0;
  if (gen != W.gen || !W.active)
    return;
  if (st == 200 && body) {
    cJSON *j = net_json(body);
    if (j && js_bool(j, "ok", 0))
      apply_room_json(j, 0);
    net_json_free(j);
  } else if (st == 404 || st == 410) {
    W.active = 0;
    W.connected = 0;
    W.serial++;
    player_party_reset_rate();
    toast(T("The party ended"), 3500, NULL);
  }
}

static void url_enc_part(const char *s, char *out, size_t cap) {
  static const char hx[] = "0123456789ABCDEF";
  size_t o = 0;
  for (const unsigned char *p = (const unsigned char *)(s ? s : ""); *p && o + 4 < cap; p++) {
    unsigned char c = *p;
    if ((c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '-' || c == '_' ||
        c == '.' || c == '~') {
      out[o++] = (char)c;
    } else {
      out[o++] = '%';
      out[o++] = hx[c >> 4];
      out[o++] = hx[c & 15];
    }
  }
  out[o] = 0;
}

static void parse_rec_obj(const cJSON *o, FamilyRec *r) {
  memset(r, 0, sizeof *r);
  if (!o)
    return;
  snprintf(r->id, sizeof r->id, "%s", js_str(o, "id", ""));
  r->fromProfileId = (int)js_num(o, "fromProfileId", 0);
  snprintf(r->fromName, sizeof r->fromName, "%s", js_str(o, "fromName", "CinePaulo"));
  snprintf(r->fromAvatar, sizeof r->fromAvatar, "%s", js_str(o, "fromAvatar", ""));
  snprintf(r->imdb, sizeof r->imdb, "%s", js_str(o, "imdb", ""));
  snprintf(r->type, sizeof r->type, "%s", js_str(o, "type", "movie"));
  snprintf(r->title, sizeof r->title, "%s", js_str(o, "title", ""));
  snprintf(r->year, sizeof r->year, "%s", js_str(o, "year", ""));
  snprintf(r->poster, sizeof r->poster, "%s", js_str(o, "poster", ""));
  snprintf(r->backdrop, sizeof r->backdrop, "%s", js_str(o, "backdrop", ""));
  snprintf(r->tag, sizeof r->tag, "%s", js_str(o, "tag", ""));
  r->seen = js_bool(o, "seen", 0);
  /* Prefer up-to-date local profile name/avatar */
  for (int i = 0; i < sp_count(); i++) {
    NvProfile pf;
    if (sp_get(i, &pf) && pf.index == r->fromProfileId) {
      if (pf.name[0])
        snprintf(r->fromName, sizeof r->fromName, "%s", pf.name);
      if (pf.avatar[0])
        snprintf(r->fromAvatar, sizeof r->fromAvatar, "%s", pf.avatar);
      break;
    }
  }
}

static int rec_is_watched(const FamilyRec *r) {
  if (!r || !r->imdb[0])
    return 0;
  Item it;
  memset(&it, 0, sizeof it);
  snprintf(it.id, sizeof it.id, "%s", r->imdb);
  snprintf(it.type, sizeof it.type, "%s", r->type[0] ? r->type : "movie");
  return traktrows_effective_item_watched(&it, lib_item_watched(&it));
}

static void delete_rec_imdb_remote(int pid, const char *imdb) {
  if (pid <= 0 || !imdb || !*imdb || !cloudsync_connected())
    return;
  char base[320], enc[96], url[512], hdr[384];
  cloudsync_base_url(base, sizeof base);
  if (!make_auth_hdr(hdr, sizeof hdr, 0))
    return;
  url_enc_part(imdb, enc, sizeof enc);
  snprintf(url, sizeof url, "%s/api/profile/%d/recs/by-imdb/%s", base, pid, enc);
  net_send("DELETE", url, hdr, NULL, 0, 8000, NULL, NULL);
}

static void prune_watched_recs(void) {
  int pid = sp_current();
  if (pid <= 0 || W.nRecs <= 0)
    return;
  int out = 0, removed = 0;
  for (int i = 0; i < W.nRecs; i++) {
    if (rec_is_watched(&W.recs[i])) {
      delete_rec_imdb_remote(pid, W.recs[i].imdb);
      removed = 1;
      continue;
    }
    if (out != i)
      W.recs[out] = W.recs[i];
    out++;
  }
  if (removed) {
    W.nRecs = out;
    W.recsListVer++;
  }
}

static void on_recs_list_done(int st, const unsigned char *body, size_t len, void *ud) {
  (void)len;
  int pid = (int)(uintptr_t)ud;
  W.recsInflight = 0;
  if (pid != sp_current() || st != 200 || !body)
    return;
  cJSON *j = net_json(body);
  if (!j || !js_bool(j, "ok", 0)) {
    net_json_free(j);
    return;
  }
  W.recsFetchedVer = (unsigned)js_num(j, "version", W.recsVersion);
  W.nRecs = 0;
  const cJSON *arr = js_arr(j, "items"), *el;
  cJSON_ArrayForEach(el, arr) {
    if (W.nRecs >= WP_MAX_RECS)
      break;
    FamilyRec r;
    parse_rec_obj(el, &r);
    if (!r.imdb[0] || !r.title[0])
      continue;
    if (rec_is_watched(&r)) {
      delete_rec_imdb_remote(pid, r.imdb);
      continue;
    }
    W.recs[W.nRecs++] = r;
  }
  W.recsListVer++;
  net_json_free(j);
}

static void fetch_recs_list(int pid) {
  if (W.recsInflight || pid <= 0 || !cloudsync_connected())
    return;
  char base[320], url[440], hdr[384];
  cloudsync_base_url(base, sizeof base);
  if (!make_auth_hdr(hdr, sizeof hdr, 0))
    return;
  snprintf(url, sizeof url, "%s/api/profile/%d/recs", base, pid);
  W.recsInflight = 1;
  net_get_hdr(url, hdr, on_recs_list_done, (void *)(uintptr_t)pid);
}

static void mark_msg_read_remote(int pid, const char *msgId, int all) {
  if (pid <= 0 || !cloudsync_connected())
    return;
  char base[320], url[440], hdr[384], body[180];
  cloudsync_base_url(base, sizeof base);
  if (!make_auth_hdr(hdr, sizeof hdr, 1))
    return;
  snprintf(url, sizeof url, "%s/api/profile/%d/messages/read", base, pid);
  if (all || !msgId || !*msgId)
    snprintf(body, sizeof body, "{\"all\":true}");
  else
    snprintf(body, sizeof body, "{\"id\":\"%s\"}", msgId);
  net_post_hdr_t(url, body, NULL, hdr, 6000, NULL, NULL);
}

static void persist_last_id(const char *prefix, int pid, const char *id) {
  if (!id || !*id || pid <= 0)
    return;
  char k[48];
  snprintf(k, sizeof k, "%s_%d", prefix, pid);
  store_set(k, id);
}

static const char *load_last_id(const char *prefix, int pid) {
  if (pid <= 0)
    return "";
  char k[48];
  snprintf(k, sizeof k, "%s_%d", prefix, pid);
  return store_get(k, "");
}

static void parse_msg_obj(const cJSON *msg, FamilyMessage *fm) {
  memset(fm, 0, sizeof *fm);
  if (!msg)
    return;
  snprintf(fm->id, sizeof fm->id, "%s", js_str(msg, "id", ""));
  fm->fromProfileId = (int)js_num(msg, "fromProfileId", 0);
  snprintf(fm->fromName, sizeof fm->fromName, "%s", js_str(msg, "fromName", "CinePaulo"));
  snprintf(fm->fromAvatar, sizeof fm->fromAvatar, "%s", js_str(msg, "fromAvatar", ""));
  snprintf(fm->text, sizeof fm->text, "%s", js_str(msg, "text", ""));
  snprintf(fm->effect, sizeof fm->effect, "%s", js_str(msg, "effect", "greeting"));
  fm->createdAt = (long long)js_num(msg, "createdAt", 0);
  fm->read = js_bool(msg, "read", 0);
  for (int i = 0; i < sp_count(); i++) {
    NvProfile pf;
    if (sp_get(i, &pf) && pf.index == fm->fromProfileId) {
      if (pf.name[0])
        snprintf(fm->fromName, sizeof fm->fromName, "%s", pf.name);
      if (pf.avatar[0])
        snprintf(fm->fromAvatar, sizeof fm->fromAvatar, "%s", pf.avatar);
      break;
    }
  }
}

static void on_inbox_done(int st, const unsigned char *body, size_t len, void *ud) {
  (void)len;
  unsigned gen = (unsigned)(uintptr_t)ud;
  int pid = W.inboxProfId;
  if (gen != W.inboxGen)
    return; /* stale response from a previous profile — ignore completely */
  W.inboxInflight = 0;
  if (pid <= 0 || pid != sp_current())
    return;
  if (st != 200 || !body) {
    fprintf(stderr, "[partyapp] inbox HTTP %d for profile %d — retrying soon\n", st, pid);
    /* Retry in 4s instead of waiting the full 12s poll interval */
    double now = app_now();
    W.lastInboxAt = now > 8.0 ? now - 8.0 : 0.0;
    return;
  }
  if (profiles_is_open() || trakt_gate_is_open() || SCR == SCR_LOGIN) {
    W.lastInboxAt = 0;
    return; /* NEVER consume/show messages or recommendations on the profile selection screen */
  }
  cJSON *j = net_json(body);
  if (j && js_bool(j, "ok", 0)) {
    double srvNow = js_num(j, "serverNowMs", 0);
    if (srvNow > 1e11) {
      W.serverOffMs = (long long)srvNow - now_ms();
      W.serverNowSec = (long long)(srvNow / 1000.0);
    }
    double srvSec = js_num(j, "serverNowSec", 0);
    if (srvSec > 1e8)
      W.serverNowSec = (long long)srvSec;
    W.unseenRecs = (int)js_num(j, "unseenRecs", 0);
    W.unreadMsgs = (int)js_num(j, "unreadMsgCount", 0);
    unsigned rv = (unsigned)js_num(j, "recsVersion", 0);
    if (rv != W.recsVersion)
      W.recsVersion = rv;
    /* Pre-seed W.recs[] directly from inbox's unseenRecList if empty so PU_REC_ALERT has all items immediately! */
    const cJSON *uRecs = js_arr(j, "unseenRecList");
    if (uRecs && W.nRecs == 0) {
      const cJSON *re;
      cJSON_ArrayForEach(re, uRecs) {
        if (W.nRecs >= WP_MAX_RECS)
          break;
        FamilyRec r;
        parse_rec_obj(re, &r);
        if (r.imdb[0] && r.title[0] && !rec_is_watched(&r))
          W.recs[W.nRecs++] = r;
      }
      if (W.nRecs > 0)
        W.recsListVer++;
    }
    if (W.recsFetchedVer != W.recsVersion || (W.nRecs == 0 && W.recsVersion > 0))
      fetch_recs_list(pid);

    /* 1) Update live Family Activity Hub */
    const cJSON *acts = js_arr(j, "activities"), *ae;
    if (acts) {
      W.nActs = 0;
      cJSON_ArrayForEach(ae, acts) {
        if (W.nActs >= WP_MAX_ACT)
          break;
        FamilyActivity *fa = &W.acts[W.nActs++];
        memset(fa, 0, sizeof *fa);
        fa->profileId = (int)js_num(ae, "profileId", 0);
        snprintf(fa->name, sizeof fa->name, "%s", js_str(ae, "name", ""));
        snprintf(fa->state, sizeof fa->state, "%s", js_str(ae, "state", "offline"));
        snprintf(fa->title, sizeof fa->title, "%s", js_str(ae, "title", ""));
        snprintf(fa->ep, sizeof fa->ep, "%s", js_str(ae, "ep", ""));
        fa->agoSec = (int)js_num(ae, "agoSec", 999);
      }
    }

    /* 2) Unread Quick Family Messages:
          Cache the full unread list (newest first) directly from inbox. Compare newestMsgId against cpLastMsgId_<pid>
          so offline accumulation NEVER floods on subsequent polls, while unviewed messages keep the Unread Badge lit! */
    W.unreadListN = 0;
    const cJSON *uMsgs = js_arr(j, "unreadMessages"), *me;
    cJSON_ArrayForEach(me, uMsgs) {
      if (W.unreadListN >= 16)
        break;
      FamilyMessage fm;
      parse_msg_obj(me, &fm);
      if (fm.id[0] && fm.text[0])
        W.unreadList[W.unreadListN++] = fm;
    }
    const cJSON *msg = js_obj(j, "message");
    if (W.unreadListN == 0 && msg && W.unreadMsgs > 0) {
      FamilyMessage fm;
      parse_msg_obj(msg, &fm);
      if (fm.id[0] && fm.text[0])
        W.unreadList[W.unreadListN++] = fm;
    }
    if (W.unreadListN > 0 && W.unreadMsgs > 0) {
      const char *mid = W.unreadList[0].id;
      const char *newestMid = js_str(j, "newestMsgId", mid);
      if (!*newestMid)
        newestMid = mid;
      const char *savedMid = load_last_id("cpLastMsgId", pid);
      if (*mid && strcmp(newestMid, W.lastMsgId) != 0 && strcmp(newestMid, savedMid) != 0) {
        if (player_open()) {
          /* Ultra-discreet player pill while watching: mark this message read immediately */
          snprintf(W.lastMsgId, sizeof W.lastMsgId, "%s", newestMid);
          persist_last_id("cpLastMsgId", pid, newestMid);
          mark_msg_read_remote(pid, mid, 0);
          if (W.unreadMsgs > 0)
            W.unreadMsgs--;
          party_ui_show_player_msg(&W.unreadList[0]);
        } else {
          /* Queue full unread list cleanly for Apple tvOS menu pop-up (NEVER marked read until user actually views!) */
          W.pendingMenuN = W.unreadListN < 16 ? W.unreadListN : 16;
          memcpy(W.pendingMenuMsgs, W.unreadList, (size_t)W.pendingMenuN * sizeof(FamilyMessage));
          W.pendingMenuUnread = W.unreadMsgs;
          snprintf(W.pendingMenuNewestId, sizeof W.pendingMenuNewestId, "%s", newestMid);
          W.hasPendingMenuMsg = 1;
        }
      }
    }

    /* 3) Live Watch Party Invite */
    const cJSON *inv = js_obj(j, "invite");
    if (inv && !W.active) {
      const char *code = js_str(inv, "code", "");
      if (*code && strcmp(code, W.dismissedCode) != 0 && strcmp(code, W.code) != 0) {
        PartyInvite pi;
        memset(&pi, 0, sizeof pi);
        snprintf(pi.code, sizeof pi.code, "%s", code);
        pi.fromProfileId = (int)js_num(inv, "fromProfileId", 0);
        snprintf(pi.fromName, sizeof pi.fromName, "%s", js_str(inv, "fromName", "CinePaulo"));
        snprintf(pi.fromAvatar, sizeof pi.fromAvatar, "%s", js_str(inv, "fromAvatar", ""));
        parse_media_json(js_obj(inv, "media"), &pi.media);
        pi.posMs = (long long)js_num(inv, "posMs", 0);
        pi.paused = js_bool(inv, "paused", 0);
        pi.memberCount = (int)js_num(inv, "memberCount", 1);
        if (player_open()) {
          if (strcmp(code, W.toastedCode) != 0) {
            snprintf(W.toastedCode, sizeof W.toastedCode, "%s", code);
            char msg2[192];
            snprintf(msg2, sizeof msg2, "%s",
                     T2("{name} invited you to Watch Party ({code})", "name", pi.fromName, "code", pi.code));
            toast(msg2, 6500, NULL);
          }
        } else if (!app_overlay && !profpanel_is_open() && SCR != SCR_LOGIN) {
          party_ui_show_invite(&pi);
        }
      }
    }

    /* 4) Latest Unseen Recommendation Welcome Pop-up (strictly persisted ID -> zero flood!) */
    const cJSON *lrec = js_obj(j, "latestRec");
    if (lrec && W.unseenRecs > 0) {
      FamilyRec fr;
      parse_rec_obj(lrec, &fr);
      const char *savedRid = load_last_id("cpLastRecId", pid);
      if (fr.id[0] && fr.title[0] && strcmp(fr.id, W.alertedRecId) != 0 && strcmp(fr.id, savedRid) != 0 &&
          !rec_is_watched(&fr)) {
        W.pendingRecAlert = fr;
        W.pendingRecCount = W.unseenRecs;
        if (!W.hasPendingRecAlert)
          W.pendingRecWaitAt = app_now();
        W.hasPendingRecAlert = 1;
      }
    }
  }
  net_json_free(j);
}

/* ---- Public API ---- */
int partyapp_enabled(void) {
  return cloudsync_connected() && !device_kids_active();
}

const char *partyapp_unavailable(void) {
  if (!cloudsync_connected())
    return T("Connect Cloud Sync first to use Watch Party");
  return "";
}

double partyapp_start(const char *key) {
  if (!W.active || !key || strcmp(W.mediaKey, key) != 0)
    return 0;
  long long ms = expected_room_ms();
  return ms > 1000 ? (double)ms / 1000.0 : -1;
}

void partyapp_result(int err, void *ud) {
  (void)ud;
  if (err)
    toast(partyapp_error_text(err), 4000, NULL);
  else if (W.active)
    toast(T1("Party code {code}", "code", W.code), 7000, NULL);
}

void partyapp_create(PartyAppCb cb, void *ud) {
  if (!partyapp_enabled()) {
    if (cb)
      cb(PERR_UNAVAILABLE, ud);
    return;
  }
  PartyMedia m;
  if (!player_party_describe(&m)) {
    if (cb)
      cb(PERR_UNAVAILABLE, ud);
    return;
  }
  PartyLocal loc;
  player_party_local(&loc);
  char base[320], url[440], hdr[384], dev[PARTY_ID], meName[64], meAv[400];
  int pid = 1;
  cloudsync_base_url(base, sizeof base);
  if (!make_auth_hdr(hdr, sizeof hdr, 1)) {
    if (cb)
      cb(PERR_UNAVAILABLE, ud);
    return;
  }
  device_id(dev, sizeof dev);
  current_profile_info(&pid, meName, sizeof meName, meAv, sizeof meAv);
  snprintf(url, sizeof url, "%s/api/party/create", base);

  cJSON *j = cJSON_CreateObject();
  cJSON_AddNumberToObject(j, "profileId", pid);
  cJSON_AddStringToObject(j, "deviceId", dev);
  cJSON_AddStringToObject(j, "name", meName);
  cJSON_AddStringToObject(j, "avatar", meAv);
  cJSON_AddNumberToObject(j, "posMs", loc.hasPos ? loc.posMs : 0);
  cJSON_AddBoolToObject(j, "paused", !loc.playing);
  cJSON_AddBoolToObject(j, "hostOnly", 0);
  cJSON *mj = cJSON_CreateObject();
  cJSON_AddStringToObject(mj, "type", m.type);
  cJSON_AddStringToObject(mj, "metaId", m.metaId);
  cJSON_AddStringToObject(mj, "videoId", m.videoId);
  cJSON_AddStringToObject(mj, "title", m.title);
  cJSON_AddStringToObject(mj, "episodeTitle", m.episodeTitle);
  cJSON_AddNumberToObject(mj, "season", m.season);
  cJSON_AddNumberToObject(mj, "episode", m.episode);
  cJSON_AddItemToObject(j, "media", mj);
  char *body = cJSON_PrintUnformatted(j);
  cJSON_Delete(j);
  if (!body)
    return;

  W.gen++;
  W.busy = 1;
  W.pendingCb = cb;
  W.pendingUd = ud;
  W.localKnown = 0;
  net_post_hdr_t(url, body, NULL, hdr, 10000, on_create_or_join, (void *)(uintptr_t)W.gen);
  free(body);
}

void partyapp_join(const char *text, PartyAppCb cb, void *ud) {
  if (!partyapp_enabled() || !text || !*text) {
    if (cb)
      cb(PERR_NOT_FOUND, ud);
    return;
  }
  char code[16];
  norm_code(text, code, sizeof code);
  if (strlen(code) < 4) {
    if (cb)
      cb(PERR_NOT_FOUND, ud);
    return;
  }
  char base[320], url[440], hdr[384], dev[PARTY_ID], meName[64], meAv[400];
  int pid = 1;
  cloudsync_base_url(base, sizeof base);
  if (!make_auth_hdr(hdr, sizeof hdr, 1)) {
    if (cb)
      cb(PERR_UNAVAILABLE, ud);
    return;
  }
  device_id(dev, sizeof dev);
  current_profile_info(&pid, meName, sizeof meName, meAv, sizeof meAv);
  snprintf(url, sizeof url, "%s/api/party/%s/join", base, code);

  cJSON *j = cJSON_CreateObject();
  cJSON_AddNumberToObject(j, "profileId", pid);
  cJSON_AddStringToObject(j, "deviceId", dev);
  cJSON_AddStringToObject(j, "name", meName);
  cJSON_AddStringToObject(j, "avatar", meAv);
  char *body = cJSON_PrintUnformatted(j);
  cJSON_Delete(j);
  if (!body)
    return;

  W.gen++;
  W.busy = 1;
  W.pendingCb = cb;
  W.pendingUd = ud;
  W.localKnown = 0;
  snprintf(W.dismissedCode, sizeof W.dismissedCode, "%s", code);
  net_post_hdr_t(url, body, NULL, hdr, 10000, on_create_or_join, (void *)(uintptr_t)W.gen);
  free(body);
}

static void send_leave_req(int endForAll) {
  if (!W.active || !W.code[0])
    return;
  char base[320], url[440], hdr[384], dev[PARTY_ID];
  cloudsync_base_url(base, sizeof base);
  if (!make_auth_hdr(hdr, sizeof hdr, 1))
    return;
  device_id(dev, sizeof dev);
  snprintf(url, sizeof url, "%s/api/party/%s/leave", base, W.code);
  cJSON *j = cJSON_CreateObject();
  cJSON_AddStringToObject(j, "deviceId", dev);
  if (endForAll)
    cJSON_AddBoolToObject(j, "end", 1);
  char *body = cJSON_PrintUnformatted(j);
  cJSON_Delete(j);
  if (body) {
    net_post_hdr_t(url, body, NULL, hdr, 8000, NULL, NULL);
    free(body);
  }
}

void partyapp_leave(void) {
  send_leave_req(0);
  W.active = W.connected = W.busy = W.behind = 0;
  W.code[0] = 0;
  W.gen++;
  W.serial++;
  player_party_reset_rate();
  toast(T("Left the Watch Party"), 2200, NULL);
}

void partyapp_end(void) {
  send_leave_req(1);
  W.active = W.connected = W.busy = W.behind = 0;
  W.code[0] = 0;
  W.gen++;
  W.serial++;
  player_party_reset_rate();
  toast(T("The party ended"), 2600, NULL);
}

void partyapp_set_host_only(int on) {
  if (!W.active || !W.isHost)
    return;
  W.hostOnly = on != 0;
  W.serial++;
  PartyLocal loc;
  player_party_local(&loc);
  push_state(loc.hasPos ? (long long)loc.posMs : expected_room_ms(), !loc.playing, "", 0, W.hostOnly);
  toast(W.hostOnly ? T("Only the host controls playback") : T("Everyone can control playback"), 2800, NULL);
}

void partyapp_catch_up(void) {
  if (!W.active)
    return;
  long long expMs = expected_room_ms();
  W.behind = 0;
  W.suppressUntil = app_now() + 2.5;
  player_party_seek((double)expMs / 1000.0);
  player_party_set_rate(1.0f);
  toast(T("Back with the party"), 2200, NULL);
}

int partyapp_user_seek(double sec) {
  if (!W.active)
    return 1;
  if (W.hostOnly && !W.isHost) {
    toast(T("Only the host controls playback"), 2800, NULL);
    return 0;
  }
  W.suppressUntil = app_now() + 1.5;
  push_state((long long)(sec * 1000.0), W.paused, "seeked", 0, -1);
  return 1;
}

void partyapp_remove(const char *memberId) {
  (void)memberId;
}

void partyapp_invite_profile(int targetProfileId) {
  if (!W.active || !W.code[0] || targetProfileId < 1 || targetProfileId > SP_MAX)
    return;
  char base[320], url[440], hdr[384], meName[64], meAv[400];
  int pid = 1;
  cloudsync_base_url(base, sizeof base);
  if (!make_auth_hdr(hdr, sizeof hdr, 1))
    return;
  current_profile_info(&pid, meName, sizeof meName, meAv, sizeof meAv);
  snprintf(url, sizeof url, "%s/api/party/%s/invite", base, W.code);
  cJSON *j = cJSON_CreateObject();
  cJSON_AddNumberToObject(j, "profileId", pid);
  cJSON_AddStringToObject(j, "name", meName);
  cJSON_AddStringToObject(j, "avatar", meAv);
  cJSON *arr = cJSON_CreateArray();
  cJSON_AddItemToArray(arr, cJSON_CreateNumber(targetProfileId));
  cJSON_AddItemToObject(j, "inviteProfileIds", arr);
  char *body = cJSON_PrintUnformatted(j);
  cJSON_Delete(j);
  if (body) {
    net_post_hdr_t(url, body, NULL, hdr, 8000, NULL, NULL);
    free(body);
  }
  char tname[64] = "";
  for (int i = 0; i < sp_count(); i++) {
    NvProfile p;
    if (sp_get(i, &p) && p.index == targetProfileId) {
      snprintf(tname, sizeof tname, "%s", p.name);
      break;
    }
  }
  toast(tname[0] ? T1("Watch Party invite sent to {name}!", "name", tname) : T("Watch Party invite sent!"), 2800, NULL);
}

void partyapp_invite_all(void) {
  if (!W.active || !W.code[0])
    return;
  char base[320], url[440], hdr[384], meName[64], meAv[400];
  int pid = 1;
  cloudsync_base_url(base, sizeof base);
  if (!make_auth_hdr(hdr, sizeof hdr, 1))
    return;
  current_profile_info(&pid, meName, sizeof meName, meAv, sizeof meAv);
  snprintf(url, sizeof url, "%s/api/party/%s/invite", base, W.code);
  cJSON *j = cJSON_CreateObject();
  cJSON_AddNumberToObject(j, "profileId", pid);
  cJSON_AddStringToObject(j, "name", meName);
  cJSON_AddStringToObject(j, "avatar", meAv);
  cJSON_AddBoolToObject(j, "all", 1);
  char *body = cJSON_PrintUnformatted(j);
  cJSON_Delete(j);
  if (body) {
    net_post_hdr_t(url, body, NULL, hdr, 8000, NULL, NULL);
    free(body);
  }
  toast(T("Invite sent to all family profiles!"), 2800, NULL);
}

void partyapp_dismiss_invite(const char *code) {
  if (code && *code)
    snprintf(W.dismissedCode, sizeof W.dismissedCode, "%s", code);
  int pid = sp_current();
  if (pid <= 0 || !cloudsync_connected())
    return;
  char base[320], url[440], hdr[384];
  cloudsync_base_url(base, sizeof base);
  if (!make_auth_hdr(hdr, sizeof hdr, 1))
    return;
  snprintf(url, sizeof url, "%s/api/profile/%d/invite/dismiss", base, pid);
  net_post_hdr_t(url, "{}", NULL, hdr, 6000, NULL, NULL);
}

int partyapp_unseen_recs(void) {
  return W.unseenRecs;
}
unsigned partyapp_recs_version(void) {
  return W.recsVersion;
}
void partyapp_clear_unseen_recs(void) {
  W.unseenRecs = 0;
  W.hasPendingRecAlert = 0;
}
void partyapp_mark_recs_seen(void) {
  W.unseenRecs = 0;
  W.hasPendingRecAlert = 0;
  int pid = sp_current();
  if (pid > 0 && W.alertedRecId[0])
    persist_last_id("cpLastRecId", pid, W.alertedRecId);
  if (pid <= 0 || !cloudsync_connected())
    return;
  char base[320], url[440], hdr[384];
  cloudsync_base_url(base, sizeof base);
  if (!make_auth_hdr(hdr, sizeof hdr, 1))
    return;
  snprintf(url, sizeof url, "%s/api/profile/%d/recs/seen", base, pid);
  net_post_hdr_t(url, "{}", NULL, hdr, 6000, NULL, NULL);
}
void partyapp_mark_recs_seen_ids(const char *const *ids, int n) {
  W.hasPendingRecAlert = 0;
  if (!ids || n <= 0) {
    partyapp_mark_recs_seen();
    return;
  }
  if (W.unseenRecs >= n)
    W.unseenRecs -= n;
  else
    W.unseenRecs = 0;
  int pid = sp_current();
  if (pid > 0 && W.alertedRecId[0])
    persist_last_id("cpLastRecId", pid, W.alertedRecId);
  if (pid <= 0 || !cloudsync_connected())
    return;
  cJSON *j = cJSON_CreateObject();
  cJSON *arr = j ? cJSON_CreateArray() : NULL;
  if (!j || !arr) {
    cJSON_Delete(j);
    cJSON_Delete(arr);
    return;
  }
  for (int i = 0; i < n; i++)
    if (ids[i] && ids[i][0])
      cJSON_AddItemToArray(arr, cJSON_CreateString(ids[i]));
  cJSON_AddItemToObject(j, "ids", arr);
  char *body = cJSON_PrintUnformatted(j);
  cJSON_Delete(j);
  if (!body)
    return;
  char base[320], url[440], hdr[384];
  cloudsync_base_url(base, sizeof base);
  if (make_auth_hdr(hdr, sizeof hdr, 1)) {
    snprintf(url, sizeof url, "%s/api/profile/%d/recs/seen", base, pid);
    net_post_hdr_t(url, body, NULL, hdr, 6000, NULL, NULL);
  }
  free(body);
}
void partyapp_remove_rec_by_id(const char *recId) {
  if (!recId || !*recId)
    return;
  int pid = sp_current();
  int out = 0, removed = 0;
  for (int i = 0; i < W.nRecs; i++) {
    if (!strcmp(W.recs[i].id, recId)) {
      removed = 1;
      continue;
    }
    if (out != i)
      W.recs[out] = W.recs[i];
    out++;
  }
  if (removed) {
    W.nRecs = out;
    W.recsListVer++;
  }
  if (W.nRecs == 0) {
    W.unseenRecs = 0;
    W.hasPendingRecAlert = 0;
  }
  if (pid > 0 && cloudsync_connected()) {
    char base[320], enc[128], url[512], hdr[384];
    cloudsync_base_url(base, sizeof base);
    if (make_auth_hdr(hdr, sizeof hdr, 0)) {
      url_enc_part(recId, enc, sizeof enc);
      snprintf(url, sizeof url, "%s/api/profile/%d/recs/%s", base, pid, enc);
      net_send("DELETE", url, hdr, NULL, 0, 8000, NULL, NULL);
    }
  }
}
void partyapp_remove_rec_by_imdb(const char *imdb) {
  if (!imdb || !*imdb)
    return;
  int pid = sp_current();
  int out = 0, removed = 0;
  for (int i = 0; i < W.nRecs; i++) {
    if (!strcmp(W.recs[i].imdb, imdb)) {
      removed = 1;
      continue;
    }
    if (out != i)
      W.recs[out] = W.recs[i];
    out++;
  }
  if (removed) {
    W.nRecs = out;
    W.recsListVer++;
  }
  if (W.nRecs == 0) {
    W.unseenRecs = 0;
    W.hasPendingRecAlert = 0;
  }
  if (pid > 0 && cloudsync_connected())
    delete_rec_imdb_remote(pid, imdb);
}
int partyapp_is_recommended(const char *imdb) {
  if (!imdb || !*imdb)
    return 0;
  for (int i = 0; i < W.nRecs; i++)
    if (!strcmp(W.recs[i].imdb, imdb))
      return 1;
  return 0;
}
void partyapp_reorder_recs(const char *const *ids, int n) {
  if (!ids || n <= 0)
    return;
  int pid = sp_current();
  /* Reorder local W.recs cache immediately so Home's Recommended carousel updates in 0ms */
  if (W.nRecs > 1) {
    FamilyRec tmp[120];
    int used[120];
    memset(used, 0, sizeof used);
    int out = 0;
    for (int i = 0; i < n && out < 120; i++) {
      if (!ids[i] || !*ids[i])
        continue;
      for (int j = 0; j < W.nRecs; j++) {
        if (!used[j] && !strcmp(W.recs[j].id, ids[i])) {
          used[j] = 1;
          tmp[out++] = W.recs[j];
          break;
        }
      }
    }
    for (int j = 0; j < W.nRecs && out < 120; j++)
      if (!used[j])
        tmp[out++] = W.recs[j];
    memcpy(W.recs, tmp, (size_t)out * sizeof tmp[0]);
    W.nRecs = out;
    W.recsListVer++;
  }
  if (pid > 0 && cloudsync_connected()) {
    char base[320], url[440], hdr[384];
    cloudsync_base_url(base, sizeof base);
    if (make_auth_hdr(hdr, sizeof hdr, 1)) {
      cJSON *root = cJSON_CreateObject();
      cJSON *arr = cJSON_CreateArray();
      for (int i = 0; i < n; i++)
        if (ids[i] && *ids[i])
          cJSON_AddItemToArray(arr, cJSON_CreateString(ids[i]));
      cJSON_AddItemToObject(root, "ids", arr);
      char *body = cJSON_PrintUnformatted(root);
      cJSON_Delete(root);
      if (body) {
        snprintf(url, sizeof url, "%s/api/profile/%d/recs/order", base, pid);
        net_send("PUT", url, hdr, body, strlen(body), 8000, NULL, NULL);
        free(body);
      }
    }
  }
}
int partyapp_get_recs(FamilyRec *out, int max) {
  if (!out || max <= 0)
    return W.nRecs;
  int n = W.nRecs < max ? W.nRecs : max;
  if (n > 0)
    memcpy(out, W.recs, (size_t)n * sizeof *out);
  return n;
}
unsigned partyapp_recs_list_version(void) {
  return W.recsListVer;
}
static void on_msg_sent(int st, const unsigned char *body, size_t len, void *ud) {
  (void)body;
  (void)len;
  (void)ud;
  if (st == 200)
    toast(T("Message sent!"), 2400, NULL);
  else
    toast(T("Could not send message"), 2800, NULL);
}
void partyapp_send_message(const int *toPids, int nTo, const char *text, const char *effect) {
  if (!toPids || nTo <= 0 || !text || !*text || !cloudsync_connected())
    return;
  char base[320], url[440], hdr[384], meName[64], meAv[400];
  int pid = 1;
  cloudsync_base_url(base, sizeof base);
  if (!make_auth_hdr(hdr, sizeof hdr, 1))
    return;
  current_profile_info(&pid, meName, sizeof meName, meAv, sizeof meAv);
  snprintf(url, sizeof url, "%s/api/messages/send", base);
  cJSON *j = cJSON_CreateObject();
  cJSON_AddNumberToObject(j, "fromProfileId", pid);
  cJSON_AddStringToObject(j, "fromName", meName);
  cJSON_AddStringToObject(j, "fromAvatar", meAv);
  cJSON_AddStringToObject(j, "text", text);
  cJSON_AddStringToObject(j, "effect", effect && *effect ? effect : "greeting");
  cJSON *arr = cJSON_CreateArray();
  for (int i = 0; i < nTo; i++)
    if (toPids[i] > 0 && toPids[i] != pid)
      cJSON_AddItemToArray(arr, cJSON_CreateNumber(toPids[i]));
  cJSON_AddItemToObject(j, "toProfileIds", arr);
  char *body = cJSON_PrintUnformatted(j);
  cJSON_Delete(j);
  if (!body)
    return;
  net_post_hdr_t(url, body, NULL, hdr, 8000, on_msg_sent, NULL);
  free(body);
}
int partyapp_unread_msgs(void) {
  return W.unreadMsgs;
}
int partyapp_get_unread_msgs(FamilyMessage *out, int max) {
  if (!out || max <= 0)
    return W.unreadListN;
  int n = W.unreadListN < max ? W.unreadListN : max;
  if (n > 0)
    memcpy(out, W.unreadList, (size_t)n * sizeof *out);
  return n;
}
long long partyapp_server_now_sec(void) {
  return W.serverNowSec > 0 ? W.serverNowSec : (long long)time(NULL);
}
void partyapp_mark_msg_read(const char *msgId, int all) {
  int pid = sp_current();
  if (all) {
    W.unreadMsgs = 0;
    W.unreadListN = 0;
  } else if (W.unreadMsgs > 0) {
    W.unreadMsgs--;
    if (msgId && *msgId) {
      int out = 0;
      for (int i = 0; i < W.unreadListN; i++)
        if (strcmp(W.unreadList[i].id, msgId) != 0)
          W.unreadList[out++] = W.unreadList[i];
      W.unreadListN = out;
    }
  }
  if (pid > 0 && msgId && *msgId) {
    snprintf(W.lastMsgId, sizeof W.lastMsgId, "%s", msgId);
    persist_last_id("cpLastMsgId", pid, msgId);
  }
  mark_msg_read_remote(pid, msgId, all);
}
void partyapp_mark_msgs_read_ids(const char *const *ids, int n, const char *newestId) {
  int pid = sp_current();
  if (newestId && *newestId) {
    snprintf(W.lastMsgId, sizeof W.lastMsgId, "%s", newestId);
    if (pid > 0)
      persist_last_id("cpLastMsgId", pid, newestId);
  }
  if (!ids || n <= 0)
    return;
  if (W.unreadMsgs >= n)
    W.unreadMsgs -= n;
  else
    W.unreadMsgs = 0;
  int out = 0;
  for (int i = 0; i < W.unreadListN; i++) {
    int rm = 0;
    for (int k = 0; k < n && !rm; k++)
      if (ids[k] && !strcmp(W.unreadList[i].id, ids[k]))
        rm = 1;
    if (!rm)
      W.unreadList[out++] = W.unreadList[i];
  }
  W.unreadListN = out;
  if (pid <= 0 || !cloudsync_connected())
    return;
  cJSON *j = cJSON_CreateObject();
  cJSON *arr = j ? cJSON_CreateArray() : NULL;
  if (!j || !arr) {
    cJSON_Delete(j);
    cJSON_Delete(arr);
    return;
  }
  for (int i = 0; i < n; i++)
    if (ids[i] && ids[i][0])
      cJSON_AddItemToArray(arr, cJSON_CreateString(ids[i]));
  cJSON_AddItemToObject(j, "ids", arr);
  char *body = cJSON_PrintUnformatted(j);
  cJSON_Delete(j);
  if (!body)
    return;
  char base[320], url[440], hdr[384];
  cloudsync_base_url(base, sizeof base);
  if (make_auth_hdr(hdr, sizeof hdr, 1)) {
    snprintf(url, sizeof url, "%s/api/profile/%d/messages/read", base, pid);
    net_post_hdr_t(url, body, NULL, hdr, 6000, NULL, NULL);
  }
  free(body);
}
void partyapp_send_reaction(const char *kind) {
  if (!W.active || !W.code[0] || !kind || !*kind || !cloudsync_connected())
    return;
  char base[320], url[440], hdr[384], meName[64], meAv[400];
  int pid = 1;
  cloudsync_base_url(base, sizeof base);
  if (!make_auth_hdr(hdr, sizeof hdr, 1))
    return;
  current_profile_info(&pid, meName, sizeof meName, meAv, sizeof meAv);
  snprintf(url, sizeof url, "%s/api/party/%s/react", base, W.code);
  cJSON *j = cJSON_CreateObject();
  cJSON_AddNumberToObject(j, "fromProfileId", pid);
  cJSON_AddStringToObject(j, "fromName", meName);
  cJSON_AddStringToObject(j, "kind", kind);
  char *body = cJSON_PrintUnformatted(j);
  cJSON_Delete(j);
  if (!body)
    return;
  /* Show immediately on sender's screen too for instant tactile delight! */
  party_ui_show_reaction(meName, kind);
  net_post_hdr_t(url, body, NULL, hdr, 6000, NULL, NULL);
  free(body);
}
int partyapp_get_activities(FamilyActivity *out, int max) {
  if (!out || max <= 0)
    return W.nActs;
  int n = W.nActs < max ? W.nActs : max;
  if (n > 0)
    memcpy(out, W.acts, (size_t)n * sizeof *out);
  return n;
}
int partyapp_activity_for(int profileId, FamilyActivity *out) {
  for (int i = 0; i < W.nActs; i++) {
    if (W.acts[i].profileId == profileId) {
      if (out)
        *out = W.acts[i];
      return 1;
    }
  }
  return 0;
}
void partyapp_refresh_inbox_now(void) {
  W.lastInboxAt = 0;
}

const char *partyapp_error_text(int err) {
  switch (err) {
  case PERR_NOT_FOUND:
    return T("That code does not match a party");
  case PERR_FULL:
    return T("That party is full");
  case PERR_ENDED:
    return T("That party has ended");
  case PERR_UNAVAILABLE:
    return T("Start playing a movie or episode first");
  default:
    return T("Could not connect to Watch Party right now");
  }
}

int partyapp_active(void) {
  return W.active;
}

int partyapp_info(PartyInfo *out) {
  memset(out, 0, sizeof *out);
  if (!W.active)
    return 0;
  out->active = 1;
  out->busy = W.busy;
  out->connected = W.connected;
  out->isHost = W.isHost;
  out->canControl = W.isHost || !W.hostOnly;
  out->hostOnly = W.hostOnly;
  out->behind = W.behind;
  snprintf(out->code, sizeof out->code, "%s", W.code);
  snprintf(out->title, sizeof out->title, "%s", W.media.title);
  snprintf(out->episode, sizeof out->episode, "%s", W.media.episodeTitle);
  snprintf(out->mediaKey, sizeof out->mediaKey, "%s", W.mediaKey);
  out->nMembers = W.nMembers;
  out->maxMembers = PARTY_MAX_MEMBERS;
  memcpy(out->members, W.members, sizeof out->members);
  PartyLocal loc;
  player_party_local(&loc);
  out->sameMedia = loc.open && !strcmp(loc.key, W.mediaKey);
  return 1;
}

unsigned partyapp_serial(void) {
  return W.active ? (W.serial | 1u) : 0;
}

void partyapp_stop(void) {
  if (W.active)
    send_leave_req(0);
  W.active = W.connected = W.busy = W.behind = 0;
  W.code[0] = 0;
  W.gen++;
  W.serial++;
  player_party_reset_rate();
}

void partyapp_tick(void) {
  if (!app_splash_done || !partyapp_enabled())
    return;
  double now = app_now();
  int pid = sp_current();
  if (pid != W.inboxProfId) {
    W.inboxProfId = pid;
    W.inboxGen++;
    W.inboxInflight = 0;
    W.recsInflight = 0;
    W.lastInboxAt = 0;
    W.dismissedCode[0] = 0;
    W.toastedCode[0] = 0;
    snprintf(W.alertedRecId, sizeof W.alertedRecId, "%s", load_last_id("cpLastRecId", pid));
    snprintf(W.lastMsgId, sizeof W.lastMsgId, "%s", load_last_id("cpLastMsgId", pid));
    W.unseenRecs = 0;
    W.unreadMsgs = 0;
    W.unreadListN = 0;
    W.recsVersion = 0;
    W.recsFetchedVer = 0;
    W.nRecs = 0;
    W.recsListVer++;
    W.hasPendingRecAlert = 0;
    W.hasPendingMenuMsg = 0;
    W.pendingMenuN = 0;
    W.pendingRecWaitAt = 0;
    party_ui_reset_for_profile();
  }

  /* CUSTOM_FORK: NEVER poll, pop up, or consume messages/recommendations on the Profile Selection screen or Trakt Gate! */
  if (profiles_is_open() || trakt_gate_is_open() || SCR == SCR_LOGIN) {
    W.lastInboxAt = 0; /* trigger immediate fresh inbox fetch the instant the user enters a profile! */
    return;
  }

  /* Auto-prune watched titles from Recommended whenever Trakt watched state updates */
  unsigned wv = traktrows_watched_version();
  if (wv != W.lastWatchedVer) {
    W.lastWatchedVer = wv;
    prune_watched_recs();
  }

  /* Deliver pending family message pop-up first, once the user is cleanly on Home / menu (zero collision!).
     Messages are marked read ONLY as the user actually views/acknowledges them in party_ui! */
  if (W.hasPendingMenuMsg && W.pendingMenuN > 0 && !player_open() && !app_overlay && !profpanel_is_open()) {
    W.hasPendingMenuMsg = 0;
    snprintf(W.lastMsgId, sizeof W.lastMsgId, "%s", W.pendingMenuNewestId);
    int showTotal = W.pendingMenuUnread > W.unreadMsgs ? W.pendingMenuUnread : W.unreadMsgs;
    party_ui_show_menu_msg(W.pendingMenuMsgs, W.pendingMenuN, showTotal, W.pendingMenuNewestId);
  }

  /* Deliver pending recommendation welcome pop-up once message pop-up (if any) is closed & recs list is ready */
  if (W.hasPendingRecAlert && !W.hasPendingMenuMsg && !player_open() && !app_overlay && !profpanel_is_open() &&
      SCR != SCR_RECS && (!W.recsInflight || now - W.pendingRecWaitAt >= 1.2)) {
    W.hasPendingRecAlert = 0;
    snprintf(W.alertedRecId, sizeof W.alertedRecId, "%s", W.pendingRecAlert.id);
    persist_last_id("cpLastRecId", pid, W.alertedRecId);
    party_ui_show_rec_alert(&W.pendingRecAlert, W.pendingRecCount);
  }

  /* 1) Lightweight unified inbox + live presence poll (12s menu / 18s player — <4% Cloudflare Free quota!) */
  double inboxMs = player_open() ? WP_INBOX_PLAYER_MS : WP_INBOX_MS;
  if (!W.inboxInflight && !app_away() && pid > 0 &&
      (W.lastInboxAt == 0 || (now - W.lastInboxAt) * 1000.0 >= inboxMs)) {
    char base[320], url[960], hdr[384], meName[64], meAv[400];
    char encName[192], encTitle[360], encEp[64];
    int dummyPid = 1;
    cloudsync_base_url(base, sizeof base);
    if (make_auth_hdr(hdr, sizeof hdr, 0)) {
      current_profile_info(&dummyPid, meName, sizeof meName, meAv, sizeof meAv);
      url_enc_part(meName, encName, sizeof encName);
      PartyMedia pm;
      if (player_open() && player_party_describe(&pm) && pm.title[0]) {
        url_enc_part(pm.title, encTitle, sizeof encTitle);
        char epStr[24] = "";
        if (pm.season > 0 && pm.episode > 0)
          snprintf(epStr, sizeof epStr, "S%dE%d", pm.season, pm.episode);
        url_enc_part(epStr, encEp, sizeof encEp);
        snprintf(url, sizeof url, "%s/api/profile/%d/inbox?act=watching&name=%s&title=%s&ep=%s", base, pid, encName,
                 encTitle, encEp);
      } else {
        snprintf(url, sizeof url, "%s/api/profile/%d/inbox?act=menu&name=%s", base, pid, encName);
      }
      W.lastInboxAt = now;
      W.inboxInflight = 1;
      net_get_hdr(url, hdr, on_inbox_done, (void *)(uintptr_t)W.inboxGen);
    }
  }

  if (!W.active)
    return;

  /* 2) Active room sync poll every 2s */
  if (!W.pollInflight && (now - W.lastPollAt) * 1000.0 >= WP_POLL_MS) {
    char base[320], url[440], hdr[384], dev[PARTY_ID];
    cloudsync_base_url(base, sizeof base);
    if (make_auth_hdr(hdr, sizeof hdr, 0)) {
      device_id(dev, sizeof dev);
      snprintf(url, sizeof url, "%s/api/party/%s?dev=%s", base, W.code, dev);
      W.lastPollAt = now;
      W.pollInflight = 1;
      net_get_hdr(url, hdr, on_poll_room, (void *)(uintptr_t)W.gen);
    }
  }

  /* 3) Check local player every 250ms: broadcast controller actions & nudge guest drift smoothly */
  if ((now - W.lastLocalCheck) * 1000.0 < WP_LOCAL_CHECK_MS)
    return;
  W.lastLocalCheck = now;

  PartyLocal loc;
  player_party_local(&loc);
  if (!loc.open || !loc.rendered || !loc.hasPos)
    return;

  int canCtrl = W.isHost || !W.hostOnly;
  if (strcmp(loc.key, W.mediaKey) != 0) {
    if (W.isHost && now > W.suppressUntil) {
      PartyMedia m;
      if (player_party_describe(&m)) {
        W.media = m;
        party_media_key(&W.media, W.mediaKey);
        W.suppressUntil = now + 2.0;
        push_state((long long)loc.posMs, !loc.playing, "changed", 1, -1);
      }
    }
    return;
  }

  if (!W.localKnown) {
    W.localKnown = 1;
    W.lastLocalPlaying = loc.playing;
    W.lastLocalPosMs = loc.posMs;
    return;
  }

  if (now > W.suppressUntil && canCtrl) {
    if (loc.playing != W.lastLocalPlaying) {
      W.lastLocalPlaying = loc.playing;
      W.lastLocalPosMs = loc.posMs;
      W.suppressUntil = now + 1.4;
      push_state((long long)loc.posMs, !loc.playing, loc.playing ? "resumed" : "paused", 0, -1);
      return;
    }
    double expectedLocal = W.lastLocalPosMs + (loc.playing ? WP_LOCAL_CHECK_MS * (double)(loc.speed > 0.1f ? loc.speed : 1.0f) : 0.0);
    if (!loc.seeking && fabs(loc.posMs - expectedLocal) > 2600.0) {
      W.lastLocalPosMs = loc.posMs;
      W.suppressUntil = now + 1.6;
      push_state((long long)loc.posMs, !loc.playing, "seeked", 0, -1);
      return;
    }
  }
  W.lastLocalPlaying = loc.playing;
  W.lastLocalPosMs = loc.posMs;

  /* Smooth drift correction when playing together */
  if (now > W.suppressUntil && !W.paused && loc.playing && !loc.seeking && !loc.loading) {
    long long expMs = expected_room_ms();
    long long drift = expMs - (long long)loc.posMs;
    W.behind = llabs(drift) > 3500;
    if (llabs(drift) > 2400) {
      W.suppressUntil = now + 2.4;
      player_party_seek((double)expMs / 1000.0);
      player_party_set_rate(1.0f);
    } else if (drift > 450) {
      player_party_set_rate(1.04f);
    } else if (drift < -450) {
      player_party_set_rate(0.96f);
    } else if (llabs(drift) < 220 && fabsf(loc.speed - 1.0f) > 0.005f) {
      player_party_set_rate(1.0f);
    }
  }
}
