/* CUSTOM_FORK: Sleek Apple tvOS Liquid Glass overlays for:
   1) Live Watch Party Invite Banner ("Paulo convidou você para assistir X · 12:34 · [Entrar] [Recusar]")
   2) Join Watch Party by Short Code ("CP-4821") with OSK
   3) Recommend Title to Family Profiles (circular profile avatars + optional quick tag) */
#include "screens/party_ui.h"
#include "core/app.h"
#include "core/cloudsync.h"
#include "core/hit.h"
#include "core/i18n.h"
#include "core/json.h"
#include "core/keys.h"
#include "core/net.h"
#include "core/stprof.h"
#include "screens/detail.h"
#include "screens/profiles.h"
#include "screens/trakt_gate.h"
#include "platform/plat.h"
#include "ui/gfx.h"
#include "ui/glass.h"
#include "ui/icon.h"
#include "ui/img.h"
#include "ui/osk.h"
#include "ui/sound.h"
#include "ui/text.h"
#include "ui/widgets.h"
#include <SDL2/SDL.h>
#include <ctype.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

enum {
  PU_NONE = 0,
  PU_INVITE = 1,
  PU_CODE = 2,
  PU_RECOMMEND = 3,
  PU_REC_ALERT = 4,
  PU_MSG_POPUP = 5,
  PU_SEND_MSG = 6,
  PU_MSG_HUB = 7,
  PU_REC_LIST = 8
};

static const char *const REC_TAGS[] = { "", "A sua cara", "Clássico", "Para ver juntos", "Obra-prima" };
#define REC_TAG_N 5

typedef struct {
  const char *text;
  const char *effect;
} QuickMsgPreset;

static const QuickMsgPreset MSG_PRESETS[] = {
  { "Te amo \xe2\x9d\xa4\xef\xb8\x8f", "love" },
  { "E a\xc3\xad, bora ver algo?", "movie" },
  { "Pede pra Bruna me responder \xf0\x9f\x98\x85", "nudge" },
  { "Opa, b\xc3\xa3o?", "greeting" },
  { "Vem ver isso comigo!", "movie" },
  { "T\xc3\xb4 indo pra sala!", "greeting" }
};
#define MSG_PRESET_N ((int)(sizeof MSG_PRESETS / sizeof *MSG_PRESETS))

static struct {
  int mode;
  int idx;
  int busy;
  float fxClock;
  Tween openA;

  /* PU_INVITE */
  PartyInvite inv;

  /* PU_CODE */
  char codeBuf[16];
  Osk osk;

  /* PU_RECOMMEND & PU_SEND_MSG */
  Item recItem;
  NvProfile profs[SP_MAX];
  int nProfs;
  unsigned char picked[SP_MAX];
  int tagIdx;
  int recZone; /* 0 = profile avatars, 1 = quick tag chips / message presets, 2 = Send button */
  int msgIdx;

  /* PU_REC_ALERT & PU_REC_LIST */
  FamilyRec recAlerts[24];
  unsigned char recViewed[24];
  int recAlertN;
  int recAlertIdx;
  int recUnseenCount;
  int recListZone; /* 0 = top action pill ("Open Recommended tab"), 1 = list rows */
  int recListIdx;
  int recListScroll;

  /* PU_MSG_POPUP (Apple tvOS multi-message cycling: OK / Next / View all / Reply) */
  FamilyMessage msgAlerts[16];
  unsigned char msgViewed[16];
  int msgAlertN;
  int msgAlertIdx;
  int msgUnreadTotal;
  char msgNewestId[64];

  /* PU_MSG_HUB (Unread received messages inbox — auto-clears messages as you view/pass over them!) */
  FamilyMessage hubMsgs[24];
  unsigned char hubViewed[24];
  int hubN;
  int hubLoading;
  int hubZone; /* 0 = top action pills (New message / Clear), 1 = message rows */
  int hubAct;  /* 0 = New message, 1 = Clear */
  int hubIdx;
  int hubScroll;
  long long hubNowSec;
  unsigned hubGen;
} U;

/* Compact non-blocking HUD notification for Player & overlay-active messages */
static struct {
  int active;
  FamilyMessage msg;
  float age, life;
  float fxClock;
} HUD;

/* Live Watch Party floating reaction bubble */
static struct {
  int active;
  char fromName[64];
  char kind[16];
  float age, life;
} RX;

static Screen uiOverlay;

static void close_ui(void) {
  if (U.mode == PU_CODE) {
    if (osk_system())
      nkb_close();
    osk_close(&U.osk);
    uiOverlay.text = NULL;
  }
  U.mode = PU_NONE;
  U.busy = 0;
  if (app_overlay == &uiOverlay)
    app_overlay = NULL;
}

static void on_join_done(int err, void *ud) {
  (void)ud;
  U.busy = 0;
  if (err) {
    toast(partyapp_error_text(err), 3800, NULL);
    return;
  }
  close_ui();
  toast(T("Joining Watch Party…"), 2600, NULL);
}

static void code_text(const char *utf8) {
  if (U.mode != PU_CODE || U.busy || !utf8 || !*utf8)
    return;
  size_t len = strlen(U.codeBuf);
  if (!strcmp(utf8, "\b")) {
    if (len)
      U.codeBuf[len - 1] = 0;
    return;
  }
  for (const char *p = utf8; *p && len + 1 < sizeof U.codeBuf - 1; p++) {
    unsigned char c = (unsigned char)*p;
    if (isalnum(c) || c == '-')
      U.codeBuf[len++] = (char)toupper(c);
  }
  U.codeBuf[len] = 0;
}

static void submit_code(void) {
  if (!U.codeBuf[0] || U.busy)
    return;
  U.busy = 1;
  if (osk_system())
    nkb_close();
  sound_play(SND_TOGGLE);
  partyapp_join(U.codeBuf, on_join_done, NULL);
}

static void on_rec_sent(int st, const unsigned char *body, size_t len, void *ud) {
  (void)body;
  (void)len;
  (void)ud;
  U.busy = 0;
  close_ui();
  if (st == 200)
    toast(T("Recommendation sent!"), 2600, NULL);
  else
    toast(T("Could not send recommendation"), 3000, NULL);
}

static void submit_recommend(void) {
  if (U.busy)
    return;
  int count = 0;
  for (int i = 0; i < U.nProfs; i++)
    if (U.picked[i])
      count++;
  if (count == 0) {
    toast(T("Select at least one profile"), 2200, NULL);
    return;
  }
  char base[320], url[440], tok[256], hdr[384];
  cloudsync_base_url(base, sizeof base);
  if (!cloudsync_auth_token(tok, sizeof tok)) {
    toast(T("Connect Cloud Sync first"), 2800, NULL);
    return;
  }
  snprintf(url, sizeof url, "%s/api/recs/send", base);
  snprintf(hdr, sizeof hdr, "Authorization: Bearer %s\nContent-Type: application/json", tok);

  int fromPid = sp_current();
  if (fromPid <= 0)
    fromPid = 1;
  const char *fromName = sp_name();
  char fromAv[400] = "";
  for (int i = 0; i < sp_count(); i++) {
    NvProfile p;
    if (sp_get(i, &p) && p.index == fromPid) {
      snprintf(fromAv, sizeof fromAv, "%s", p.avatar);
      break;
    }
  }
  char poster[512];
  sb_poster_of(&U.recItem, poster, sizeof poster);

  cJSON *j = cJSON_CreateObject();
  cJSON_AddNumberToObject(j, "fromProfileId", fromPid);
  cJSON_AddStringToObject(j, "fromName", fromName && *fromName ? fromName : "CinePaulo");
  cJSON_AddStringToObject(j, "fromAvatar", fromAv);
  cJSON_AddStringToObject(j, "imdb", U.recItem.id);
  cJSON_AddStringToObject(j, "type", U.recItem.type[0] ? U.recItem.type : "movie");
  cJSON_AddStringToObject(j, "title", U.recItem.name);
  cJSON_AddStringToObject(j, "year", U.recItem.metaLine);
  cJSON_AddStringToObject(j, "poster", poster);
  cJSON_AddStringToObject(j, "backdrop", U.recItem.background);
  cJSON_AddStringToObject(j, "tag", REC_TAGS[U.tagIdx]);
  cJSON *arr = cJSON_CreateArray();
  for (int i = 0; i < U.nProfs; i++)
    if (U.picked[i])
      cJSON_AddItemToArray(arr, cJSON_CreateNumber(U.profs[i].index));
  cJSON_AddItemToObject(j, "toProfileIds", arr);
  char *body = cJSON_PrintUnformatted(j);
  cJSON_Delete(j);
  if (!body)
    return;
  U.busy = 1;
  sound_play(SND_TOGGLE);
  net_post_hdr_t(url, body, NULL, hdr, 10000, on_rec_sent, NULL);
  free(body);
}

static void h_inv_foc(int i, int b) { (void)b; U.idx = i; }
static void h_inv_act(int i, int b) {
  (void)b;
  U.idx = i;
  if (i == 0) {
    U.busy = 1;
    sound_play(SND_TOGGLE);
    partyapp_join(U.inv.code, on_join_done, NULL);
  } else {
    partyapp_dismiss_invite(U.inv.code);
    close_ui();
  }
}

static void h_code_go(int a, int b) { (void)a; (void)b; submit_code(); }

static void h_rec_prof_foc(int i, int b) { (void)b; U.recZone = 0; U.idx = i; }
static void h_rec_prof_act(int i, int b) {
  (void)b;
  U.recZone = 0;
  U.idx = i;
  if (i >= 0 && i < U.nProfs) {
    U.picked[i] = !U.picked[i];
    sound_play(SND_TOGGLE);
  }
}
static void h_rec_tag_foc(int i, int b) { (void)b; U.recZone = 1; U.tagIdx = i; }
static void h_rec_tag_act(int i, int b) { (void)b; U.recZone = 1; U.tagIdx = i; sound_focus(); }
static void h_rec_send(int a, int b) { (void)a; (void)b; U.recZone = 2; submit_recommend(); }

static void open_rec_detail(const FamilyRec *r) {
  if (!r || !r->imdb[0])
    return;
  DetailParams dp;
  memset(&dp, 0, sizeof dp);
  snprintf(dp.it.id, sizeof dp.it.id, "%s", r->imdb);
  snprintf(dp.it.type, sizeof dp.it.type, "%s", r->type[0] ? r->type : "movie");
  snprintf(dp.it.name, sizeof dp.it.name, "%s", r->title);
  snprintf(dp.it.metaLine, sizeof dp.it.metaLine, "%s", r->year);
  snprintf(dp.it.poster, sizeof dp.it.poster, "%s", r->poster);
  snprintf(dp.it.background, sizeof dp.it.background, "%s", r->backdrop[0] ? r->backdrop : r->poster);
  snprintf(dp.it.logo, sizeof dp.it.logo, "https://images.metahub.space/logo/medium/%s/img", r->imdb);
  close_ui();
  app_go(SCR_DETAIL, &dp, 0);
}

static void h_recalert_foc(int i, int b) { (void)b; U.idx = i; }
static void h_recalert_act(int i, int b) {
  (void)b;
  U.idx = i;
  int hasNext = U.recAlertN > 1;
  if (i == 0) {
    /* Mark ONLY the recommendations actually viewed so skipped unseen recs stay tracked cleanly */
    const char *vids[24];
    int nv = 0, allViewed = 1;
    for (int k = 0; k < U.recAlertN; k++) {
      if (U.recViewed[k] && U.recAlerts[k].id[0])
        vids[nv++] = U.recAlerts[k].id;
      else if (!U.recAlerts[k].seen)
        allViewed = 0;
    }
    if (allViewed || nv == 0)
      partyapp_mark_recs_seen();
    else
      partyapp_mark_recs_seen_ids(vids, nv);
    close_ui();
    sound_play(SND_TOGGLE);
    return;
  }
  if (hasNext && i == 1) {
    U.recAlertIdx = (U.recAlertIdx + 1) % U.recAlertN;
    if (U.recAlertIdx >= 0 && U.recAlertIdx < 24)
      U.recViewed[U.recAlertIdx] = 1;
    U.fxClock = 0.0f;
    sound_focus();
    return;
  }
  /* "View all" -> opens clean scrollable list of all received recommendations */
  partyapp_mark_recs_seen();
  U.mode = PU_REC_LIST;
  U.recListZone = U.recAlertN > 0 ? 1 : 0;
  U.recListIdx = U.recAlertIdx < U.recAlertN ? U.recAlertIdx : 0;
  U.recListScroll = U.recListIdx > 3 ? U.recListIdx - 3 : 0;
  sound_play(SND_TOGGLE);
}

static void h_reclist_tab(int a, int b) {
  (void)a;
  (void)b;
  close_ui();
  sound_play(SND_TOGGLE);
  topnav_leave();
  topNav.idx = NAV_RECS;
  app_go(SCR_RECS, NULL, 1);
}
static void h_reclist_foc(int i, int b) { (void)b; U.recListZone = 1; U.recListIdx = i; }
static void h_reclist_act(int i, int b) {
  (void)b;
  if (i >= 0 && i < U.recAlertN) {
    sound_play(SND_TOGGLE);
    open_rec_detail(&U.recAlerts[i]);
  }
}

static void msgpop_commit_viewed(void) {
  const char *vids[16];
  int nv = 0;
  for (int k = 0; k < U.msgAlertN && k < 16; k++)
    if (U.msgViewed[k] && U.msgAlerts[k].id[0])
      vids[nv++] = U.msgAlerts[k].id;
  partyapp_mark_msgs_read_ids(vids, nv, U.msgNewestId);
}

static int msgpop_btn_count(void) {
  int hasNext = U.msgAlertN > 1;
  int hasAll = U.msgUnreadTotal > 1;
  return 2 + (hasNext ? 1 : 0) + (hasAll ? 1 : 0); /* OK, [Next], [View all], Reply */
}

static void h_msgpop_foc(int i, int b) { (void)b; U.idx = i; }
static void h_msgpop_act(int i, int b) {
  (void)b;
  int hasNext = U.msgAlertN > 1;
  int hasAll = U.msgUnreadTotal > 1;
  int idxNext = hasNext ? 1 : -1;
  int idxAll = hasAll ? (hasNext ? 2 : 1) : -1;
  int idxReply = msgpop_btn_count() - 1;
  int curIdx = U.msgAlertIdx < U.msgAlertN ? U.msgAlertIdx : 0;
  int replyPid = U.msgAlertN > 0 ? U.msgAlerts[curIdx].fromProfileId : 0;

  if (i == idxNext) {
    U.msgAlertIdx = (U.msgAlertIdx + 1) % U.msgAlertN;
    if (U.msgAlertIdx >= 0 && U.msgAlertIdx < 16)
      U.msgViewed[U.msgAlertIdx] = 1;
    U.fxClock = 0.0f;
    sound_focus();
    return;
  }
  msgpop_commit_viewed();
  close_ui();
  sound_play(SND_TOGGLE);
  if (i == idxAll) {
    party_ui_show_msg_hub();
  } else if (i == idxReply && replyPid > 0) {
    party_ui_show_send_msg(replyPid);
  }
}

static void hub_mark_viewed(int idx) {
  if (idx < 0 || idx >= U.hubN)
    return;
  if (!U.hubViewed[idx]) {
    U.hubViewed[idx] = 1;
    U.hubMsgs[idx].read = 1;
    partyapp_mark_msg_read(U.hubMsgs[idx].id, 0);
  }
}

/* Remove messages already viewed as the user moves past them (keeping the newly focused row readable) */
static int hub_prune_viewed_except(int keepIdx) {
  int out = 0, newKeep = -1;
  for (int i = 0; i < U.hubN; i++) {
    if (i != keepIdx && U.hubViewed[i])
      continue;
    if (i == keepIdx)
      newKeep = out;
    if (out != i) {
      U.hubMsgs[out] = U.hubMsgs[i];
      U.hubViewed[out] = U.hubViewed[i];
    }
    out++;
  }
  U.hubN = out;
  if (U.hubN == 0) {
    U.hubIdx = 0;
    U.hubScroll = 0;
    U.hubZone = 0;
    U.hubAct = 0;
    return -1;
  }
  if (newKeep >= 0) {
    U.hubIdx = newKeep;
  } else if (U.hubIdx >= U.hubN) {
    U.hubIdx = U.hubN - 1;
  }
  if (U.hubIdx < U.hubScroll)
    U.hubScroll = U.hubIdx;
  if (U.hubIdx >= U.hubScroll + 4)
    U.hubScroll = U.hubIdx - 3;
  int maxScr = U.hubN > 4 ? U.hubN - 4 : 0;
  if (U.hubScroll > maxScr)
    U.hubScroll = maxScr;
  if (U.hubScroll < 0)
    U.hubScroll = 0;
  return newKeep;
}

static void on_hub_loaded(int st, const unsigned char *body, size_t len, void *ud) {
  (void)len;
  unsigned gen = (unsigned)(uintptr_t)ud;
  if (gen != U.hubGen || U.mode != PU_MSG_HUB)
    return;
  U.hubLoading = 0;
  if (st != 200 || !body)
    return;
  cJSON *j = net_json(body);
  if (!j || !js_bool(j, "ok", 0)) {
    net_json_free(j);
    return;
  }
  U.hubNowSec = (long long)js_num(j, "serverNowSec", 0);
  U.hubN = 0;
  memset(U.hubViewed, 0, sizeof U.hubViewed);
  const cJSON *arr = js_arr(j, "items"), *el;
  cJSON_ArrayForEach(el, arr) {
    if (U.hubN >= 24)
      break;
    /* Show ONLY unread (pending) messages so viewed/cleared messages stay cleanly out of the inbox! */
    if (js_bool(el, "read", 0))
      continue;
    FamilyMessage *m = &U.hubMsgs[U.hubN++];
    memset(m, 0, sizeof *m);
    snprintf(m->id, sizeof m->id, "%s", js_str(el, "id", ""));
    m->fromProfileId = (int)js_num(el, "fromProfileId", 0);
    snprintf(m->fromName, sizeof m->fromName, "%s", js_str(el, "fromName", "CinePaulo"));
    snprintf(m->fromAvatar, sizeof m->fromAvatar, "%s", js_str(el, "fromAvatar", ""));
    snprintf(m->text, sizeof m->text, "%s", js_str(el, "text", ""));
    snprintf(m->effect, sizeof m->effect, "%s", js_str(el, "effect", "greeting"));
    m->createdAt = (long long)js_num(el, "createdAt", 0);
    m->read = 0;
    for (int i = 0; i < sp_count(); i++) {
      NvProfile pf;
      if (sp_get(i, &pf) && pf.index == m->fromProfileId) {
        if (pf.name[0])
          snprintf(m->fromName, sizeof m->fromName, "%s", pf.name);
        if (pf.avatar[0])
          snprintf(m->fromAvatar, sizeof m->fromAvatar, "%s", pf.avatar);
        break;
      }
    }
  }
  if (U.hubN > 0) {
    /* Focus straight on the first unread message and mark it viewed while you read it */
    U.hubZone = 1;
    U.hubIdx = 0;
    U.hubScroll = 0;
    hub_mark_viewed(0);
  } else {
    U.hubZone = 0;
    U.hubAct = 0;
    partyapp_mark_msg_read(NULL, 1);
  }
  net_json_free(j);
}

static void hub_clear_all(void) {
  int pid = sp_current();
  if (pid <= 0 || !cloudsync_connected())
    return;
  char base[320], url[440], tok[256], hdr[384];
  cloudsync_base_url(base, sizeof base);
  if (!cloudsync_auth_token(tok, sizeof tok))
    return;
  snprintf(url, sizeof url, "%s/api/profile/%d/messages", base, pid);
  snprintf(hdr, sizeof hdr, "Authorization: Bearer %s", tok);
  net_send("DELETE", url, hdr, NULL, 0, 8000, NULL, NULL);
  U.hubN = 0;
  U.hubIdx = 0;
  U.hubScroll = 0;
  U.hubZone = 0;
  U.hubAct = 0;
  partyapp_mark_msg_read(NULL, 1);
  sound_play(SND_TOGGLE);
  toast(T("Messages cleared"), 2200, NULL);
}

static void h_hub_act_foc(int i, int b) { (void)b; U.hubZone = 0; U.hubAct = i; }
static void h_hub_act_go(int i, int b) {
  (void)b;
  U.hubZone = 0;
  U.hubAct = i;
  if (i == 0) {
    close_ui();
    party_ui_show_send_msg(-1);
  } else {
    hub_clear_all();
  }
}
static void h_hub_row_foc(int i, int b) {
  (void)b;
  if (U.hubZone != 1 || U.hubIdx != i) {
    int kept = hub_prune_viewed_except(i);
    if (kept >= 0) {
      U.hubZone = 1;
      U.hubIdx = kept;
      hub_mark_viewed(kept);
    }
  }
}
static void h_hub_row_act(int i, int b) {
  (void)b;
  if (i >= 0 && i < U.hubN) {
    hub_mark_viewed(i);
    int rpid = U.hubMsgs[i].fromProfileId;
    close_ui();
    party_ui_show_send_msg(rpid > 0 ? rpid : -1);
  }
}

static void submit_quick_msg(int presetIdx) {
  if (presetIdx < 0 || presetIdx >= MSG_PRESET_N)
    return;
  int pids[SP_MAX], n = 0;
  for (int i = 0; i < U.nProfs; i++)
    if (U.picked[i])
      pids[n++] = U.profs[i].index;
  if (n == 0) {
    toast(T("Select at least one profile"), 2200, NULL);
    return;
  }
  sound_play(SND_TOGGLE);
  partyapp_send_message(pids, n, MSG_PRESETS[presetIdx].text, MSG_PRESETS[presetIdx].effect);
  close_ui();
}
static void h_smsg_prof_foc(int i, int b) { (void)b; U.recZone = 0; U.idx = i; }
static void h_smsg_prof_act(int i, int b) {
  (void)b;
  U.recZone = 0;
  U.idx = i;
  if (i >= 0 && i < U.nProfs) {
    U.picked[i] = !U.picked[i];
    sound_play(SND_TOGGLE);
  }
}
static void h_smsg_pre_foc(int i, int b) { (void)b; U.recZone = 1; U.msgIdx = i; }
static void h_smsg_pre_act(int i, int b) { (void)b; U.recZone = 1; U.msgIdx = i; submit_quick_msg(i); }

static int ui_key(int k) {
  if (U.mode == PU_NONE)
    return 0;
  if (U.busy)
    return 1;
  if (U.mode == PU_INVITE) {
    if (k == K_LEFT || k == K_RIGHT) {
      U.idx = 1 - U.idx;
      sound_focus();
      return 1;
    }
    if (k == K_OK) {
      h_inv_act(U.idx, 0);
      return 1;
    }
    if (k == K_BACK) {
      partyapp_dismiss_invite(U.inv.code);
      close_ui();
      return 1;
    }
    return 1;
  }
  if (U.mode == PU_CODE) {
    if (k == K_BACK && (!U.codeBuf[0] || osk_system() || !U.osk.open)) {
      close_ui();
      return 1;
    }
    if (osk_system()) {
      if (k == K_OK) {
        if (U.codeBuf[0])
          submit_code();
        else
          osk_system_open(U.codeBuf, KB_NAME);
      }
      return 1;
    }
    int r = osk_key(&U.osk, k, U.codeBuf, sizeof U.codeBuf);
    if (r == 2)
      submit_code();
    else if (r < 0)
      close_ui();
    return 1;
  }
  if (U.mode == PU_RECOMMEND) {
    if (k == K_BACK) {
      close_ui();
      return 1;
    }
    if (k == K_UP) {
      if (U.recZone > 0) {
        U.recZone--;
        sound_focus();
      }
      return 1;
    }
    if (k == K_DOWN) {
      if (U.recZone < 2) {
        U.recZone++;
        sound_focus();
      }
      return 1;
    }
    if (U.recZone == 0) {
      if (k == K_LEFT && U.idx > 0) {
        U.idx--;
        sound_focus();
      } else if (k == K_RIGHT && U.idx + 1 < U.nProfs) {
        U.idx++;
        sound_focus();
      } else if (k == K_OK && U.idx >= 0 && U.idx < U.nProfs) {
        U.picked[U.idx] = !U.picked[U.idx];
        sound_play(SND_TOGGLE);
      }
      return 1;
    }
    if (U.recZone == 1) {
      if (k == K_LEFT && U.tagIdx > 0) {
        U.tagIdx--;
        sound_focus();
      } else if (k == K_RIGHT && U.tagIdx + 1 < REC_TAG_N) {
        U.tagIdx++;
        sound_focus();
      }
      return 1;
    }
    if (U.recZone == 2 && k == K_OK) {
      submit_recommend();
      return 1;
    }
    return 1;
  }
  if (U.mode == PU_REC_ALERT) {
    int nBtn = U.recAlertN > 1 ? 3 : 2;
    if (k == K_LEFT && U.idx > 0) {
      U.idx--;
      sound_focus();
      return 1;
    }
    if (k == K_RIGHT && U.idx + 1 < nBtn) {
      U.idx++;
      sound_focus();
      return 1;
    }
    if (k == K_OK) {
      h_recalert_act(U.idx, 0);
      return 1;
    }
    if (k == K_BACK) {
      h_recalert_act(0, 0);
      return 1;
    }
    return 1;
  }
  if (U.mode == PU_REC_LIST) {
    if (k == K_BACK) {
      close_ui();
      return 1;
    }
    if (U.recListZone == 0) {
      if (k == K_DOWN && U.recAlertN > 0) {
        U.recListZone = 1;
        sound_focus();
      } else if (k == K_OK) {
        h_reclist_tab(0, 0);
      }
      return 1;
    }
    if (k == K_UP) {
      if (U.recListIdx > 0) {
        U.recListIdx--;
        if (U.recListIdx < U.recListScroll)
          U.recListScroll = U.recListIdx;
        sound_focus();
      } else {
        U.recListZone = 0;
        sound_focus();
      }
      return 1;
    }
    if (k == K_DOWN && U.recListIdx + 1 < U.recAlertN) {
      U.recListIdx++;
      if (U.recListIdx >= U.recListScroll + 5)
        U.recListScroll = U.recListIdx - 4;
      sound_focus();
      return 1;
    }
    if (k == K_OK && U.recListIdx >= 0 && U.recListIdx < U.recAlertN) {
      h_reclist_act(U.recListIdx, 0);
      return 1;
    }
    return 1;
  }
  if (U.mode == PU_MSG_POPUP) {
    int nBtn = msgpop_btn_count();
    if (k == K_LEFT && U.idx > 0) {
      U.idx--;
      sound_focus();
      return 1;
    }
    if (k == K_RIGHT && U.idx + 1 < nBtn) {
      U.idx++;
      sound_focus();
      return 1;
    }
    if (k == K_OK) {
      h_msgpop_act(U.idx, 0);
      return 1;
    }
    if (k == K_BACK) {
      h_msgpop_act(0, 0);
      return 1;
    }
    return 1;
  }
  if (U.mode == PU_MSG_HUB) {
    if (k == K_BACK) {
      close_ui();
      return 1;
    }
    if (U.hubZone == 0) {
      int nAct = U.hubN > 0 ? 2 : 1;
      if (k == K_LEFT && U.hubAct > 0) {
        U.hubAct--;
        sound_focus();
      } else if (k == K_RIGHT && U.hubAct + 1 < nAct) {
        U.hubAct++;
        sound_focus();
      } else if (k == K_DOWN && U.hubN > 0) {
        U.hubZone = 1;
        if (U.hubIdx >= U.hubN)
          U.hubIdx = 0;
        hub_mark_viewed(U.hubIdx);
        sound_focus();
      } else if (k == K_OK) {
        h_hub_act_go(U.hubAct, 0);
      }
      return 1;
    }
    if (k == K_UP) {
      if (U.hubIdx > 0) {
        int kept = hub_prune_viewed_except(U.hubIdx - 1);
        if (kept >= 0) {
          U.hubIdx = kept;
          hub_mark_viewed(kept);
        }
        sound_focus();
      } else {
        hub_prune_viewed_except(-1);
        U.hubZone = 0;
        U.hubAct = 0;
        sound_focus();
      }
      return 1;
    }
    if (k == K_DOWN && U.hubIdx + 1 < U.hubN) {
      int kept = hub_prune_viewed_except(U.hubIdx + 1);
      if (kept >= 0) {
        U.hubIdx = kept;
        hub_mark_viewed(kept);
      }
      sound_focus();
      return 1;
    }
    if (k == K_OK && U.hubIdx >= 0 && U.hubIdx < U.hubN) {
      h_hub_row_act(U.hubIdx, 0);
      return 1;
    }
    return 1;
  }
  if (U.mode == PU_SEND_MSG) {
    if (k == K_BACK) {
      close_ui();
      return 1;
    }
    if (k == K_UP) {
      if (U.recZone == 1 && U.msgIdx >= 2) {
        U.msgIdx -= 2;
        sound_focus();
      } else if (U.recZone > 0) {
        U.recZone = 0;
        sound_focus();
      }
      return 1;
    }
    if (k == K_DOWN) {
      if (U.recZone == 0) {
        U.recZone = 1;
        sound_focus();
      } else if (U.recZone == 1 && U.msgIdx + 2 < MSG_PRESET_N) {
        U.msgIdx += 2;
        sound_focus();
      }
      return 1;
    }
    if (U.recZone == 0) {
      if (k == K_LEFT && U.idx > 0) {
        U.idx--;
        sound_focus();
      } else if (k == K_RIGHT && U.idx + 1 < U.nProfs) {
        U.idx++;
        sound_focus();
      } else if (k == K_OK && U.idx >= 0 && U.idx < U.nProfs) {
        U.picked[U.idx] = !U.picked[U.idx];
        sound_play(SND_TOGGLE);
      }
      return 1;
    }
    if (U.recZone == 1) {
      if (k == K_LEFT && (U.msgIdx % 2) == 1) {
        U.msgIdx--;
        sound_focus();
      } else if (k == K_RIGHT && (U.msgIdx % 2) == 0 && U.msgIdx + 1 < MSG_PRESET_N) {
        U.msgIdx++;
        sound_focus();
      } else if (k == K_OK) {
        submit_quick_msg(U.msgIdx);
      }
      return 1;
    }
    return 1;
  }
  return 0;
}

static void ui_tick(float dt) {
  if (U.mode == PU_NONE)
    return;
  if (dt > 0.1f)
    dt = 0.1f;
  U.fxClock += dt;
  tween_tick(&U.openA, dt);
  osk_tick(&U.osk, dt);
  if (U.mode == PU_CODE && osk_system() && nkb_lost()) {
    if (U.codeBuf[0])
      submit_code();
    else
      close_ui();
  }
}

static void fmt_ago_str(long long nowSec, long long createdSec, char *out, size_t cap) {
  out[0] = 0;
  if (nowSec <= 0 || createdSec <= 0)
    return;
  long long d = nowSec - createdSec;
  if (d < 0)
    d = 0;
  if (d < 60)
    snprintf(out, cap, "%s", T("just now"));
  else if (d < 3600) {
    char nb[12];
    snprintf(nb, sizeof nb, "%lld", d / 60);
    snprintf(out, cap, "%s", T1("{n}m ago", "n", nb));
  } else if (d < 86400) {
    char nb[12];
    snprintf(nb, sizeof nb, "%lld", d / 3600);
    snprintf(out, cap, "%s", T1("{n}h ago", "n", nb));
  } else {
    char nb[12];
    snprintf(nb, sizeof nb, "%lld", d / 86400);
    snprintf(out, cap, "%s", T1("{n}d ago", "n", nb));
  }
}

static void fmt_mmss(char *out, size_t cap, long long ms) {
  long long s = ms / 1000;
  if (s < 0)
    s = 0;
  if (s >= 3600)
    snprintf(out, cap, "%lld:%02lld:%02lld", s / 3600, (s / 60) % 60, s % 60);
  else
    snprintf(out, cap, "%lld:%02lld", s / 60, s % 60);
}

static void draw_heart_vec(float cx, float cy, float sz, uint32_t col) {
  float r = sz * 0.30f;
  gfx_circle(cx - r * 0.88f, cy - r * 0.32f, r, col);
  gfx_circle(cx + r * 0.88f, cy - r * 0.32f, r, col);
  float px[4] = { cx - r * 1.72f, cx + r * 1.72f, cx, cx };
  float py[4] = { cy - r * 0.02f, cy - r * 0.02f, cy + r * 1.82f, cy + r * 1.82f };
  uint32_t cols[4] = { col, col, col, col };
  gfx_quad_pts(px, py, cols);
}

static void draw_fx_particles(const char *fx, float bx, float by, float bw, float bh, float t, float alpha, int compact) {
  if (!fx || !*fx || alpha <= 0.02f)
    return;
  int n = compact ? 10 : 24;
  float pad = compact ? 24.0f : 110.0f;
  if (!strcmp(fx, "love")) {
    /* Soft ruby glow + rising translucent hearts */
    gfx_circle(bx + bw * 0.5f, by + bh * 0.5f, fmaxf(bw, bh) * 0.62f, RGBA(244, 63, 94, (int)(36.0f * alpha)));
    for (int i = 0; i < n; i++) {
      float seed = (float)(i * 73 % 97) / 97.0f;
      float spd = 0.22f + (float)(i % 5) * 0.055f;
      float prog = fmodf(t * spd + seed, 1.0f);
      float px = bx - pad * 0.6f + (bw + pad * 1.2f) * ((float)((i * 41 + 13) % 89) / 89.0f) +
                 sinf(t * 2.2f + i * 1.7f) * (compact ? 10.0f : 22.0f);
      float py = by + bh + pad * 0.4f - prog * (bh + pad * 1.4f);
      float env = sinf(prog * 3.14159f);
      int a = (int)(env * (compact ? 185.0f : 210.0f) * alpha);
      if (a < 8)
        continue;
      float sz = (compact ? 10.0f : 16.0f) + (float)(i % 4) * (compact ? 2.5f : 5.0f);
      uint32_t c = (i % 3 == 0)   ? RGBA(244, 63, 94, a)
                   : (i % 3 == 1) ? RGBA(251, 113, 133, a)
                                  : RGBA(255, 198, 214, a);
      gfx_circle(px, py, sz * 0.8f, RGBA(244, 63, 94, a / 4));
      draw_heart_vec(px, py, sz, c);
    }
  } else if (!strcmp(fx, "movie")) {
    /* Golden cinema sparkles & twinkling 4-point stars */
    gfx_circle(bx + bw * 0.5f, by + bh * 0.5f, fmaxf(bw, bh) * 0.58f, RGBA(250, 204, 21, (int)(26.0f * alpha)));
    for (int i = 0; i < n; i++) {
      float seed = (float)(i * 59 % 83) / 83.0f;
      float prog = fmodf(t * (0.28f + (i % 4) * 0.06f) + seed, 1.0f);
      float px = bx - pad * 0.5f + (bw + pad) * ((float)((i * 37 + 7) % 79) / 79.0f);
      float py = by + bh + pad * 0.3f - prog * (bh + pad * 1.1f);
      float tw = 0.45f + 0.55f * sinf(t * 5.2f + i * 2.1f);
      int a = (int)(sinf(prog * 3.14159f) * tw * 225.0f * alpha);
      if (a < 8)
        continue;
      float r = (compact ? 4.5f : 7.5f) + (float)(i % 3) * 2.5f;
      uint32_t c = (i % 2 == 0) ? RGBA(255, 224, 120, a) : RGBA(255, 250, 232, a);
      gfx_circle(px, py, r * 1.4f, RGBA(250, 204, 21, a / 4));
      gfx_rect(px - r, py - 1.1f, r * 2.0f, 2.2f, c);
      gfx_rect(px - 1.1f, py - r, 2.2f, r * 2.0f, c);
    }
  } else if (!strcmp(fx, "nudge")) {
    /* Pulsing electric-blue notification rings */
    for (int k = 0; k < 3; k++) {
      float prog = fmodf(t * 0.72f + k * 0.333f, 1.0f);
      float exp = prog * (compact ? 44.0f : 96.0f);
      int a = (int)((1.0f - prog) * (1.0f - prog) * 165.0f * alpha);
      if (a > 6)
        gfx_ring(bx - exp, by - exp * 0.65f, bw + exp * 2.0f, bh + exp * 1.3f,
                 (compact ? 22.0f : 28.0f) + exp * 0.4f, 2.2f, RGBA(96, 185, 255, a));
    }
  } else {
    /* Warm coral/champagne celebratory floating bokeh */
    gfx_circle(bx + bw * 0.5f, by + bh * 0.5f, fmaxf(bw, bh) * 0.56f, RGBA(251, 146, 60, (int)(24.0f * alpha)));
    for (int i = 0; i < n; i++) {
      float seed = (float)(i * 67 % 89) / 89.0f;
      float prog = fmodf(t * (0.24f + (i % 4) * 0.05f) + seed, 1.0f);
      float px = bx - pad * 0.5f + (bw + pad) * ((float)((i * 29 + 11) % 73) / 73.0f) +
                 sinf(t * 1.8f + i) * 14.0f;
      float py = by + bh + pad * 0.3f - prog * (bh + pad * 1.1f);
      int a = (int)(sinf(prog * 3.14159f) * 185.0f * alpha);
      if (a < 8)
        continue;
      float r = (compact ? 4.0f : 6.5f) + (float)(i % 4) * 2.2f;
      uint32_t c = (i % 2 == 0) ? RGBA(253, 186, 116, a) : RGBA(255, 237, 213, a);
      gfx_circle(px, py, r * 1.8f, RGBA(251, 146, 60, a / 4));
      gfx_circle(px, py, r, c);
    }
  }
}

static void draw_circle_avatar(const char *url, const char *name, unsigned rgb, float x, float y, float d) {
  GLuint tex = url && *url ? img_get_shaped(url, (int)d, (int)d, d * 0.5f, 0) : 0;
  if (tex) {
    gfx_image(tex, x, y, d, d, 0, WHITE_A(255), 0, 0, 1, 1);
  } else {
    uint32_t col = rgb ? RGB((rgb >> 16) & 255, (rgb >> 8) & 255, rgb & 255) : RGB(52, 92, 168);
    gfx_rrect(x, y, d, d, d * 0.5f, col);
    char ini[2] = { (char)toupper((unsigned char)(name && *name ? name[0] : 'C')), 0 };
    text_draw(ini, x + d * 0.5f, y + (d - text_line_height((int)(d * 0.44f))) * 0.5f, (int)(d * 0.44f), 700,
              WHITE_A(250), 0, d, ALIGN_CENTER);
  }
}

static void ui_draw(void) {
  if (U.mode == PU_NONE)
    return;
  float a = clampf(U.openA.v, 0.01f, 1.0f);
  float sc = 0.94f + 0.06f * a;

  if (U.mode == PU_INVITE) {
    /* Apple tvOS Liquid Glass floating Watch Party invite card */
    float mw = 680.0f, mh = 296.0f;
    float mx = (SB_W - mw) * 0.5f, my = (SB_H - mh) * 0.5f;
    gfx_rect(0, 0, SB_W, SB_H, BLACK_A((int)(168.0f * a)));
    hit_shield(0, 0, SB_W, SB_H);
    gfx_opacity_push(a);
    gfx_scale_push(sc, sc, SB_W * 0.5f, SB_H * 0.5f);
    gfx_shadow(mx, my + 24.0f, mw, mh, 30.0f, 74.0f, BLACK_A(225));
    lglass_shell(mx, my, mw, mh, 30.0f, RGBA(14, 15, 22, 246), 1.0f);
    lglass_light(0.24f + 0.08f * sinf(U.fxClock * 0.9f));
    lglass_rim(mx, my, mw, mh, 30.0f, 0.06f, 0.48f, 1);

    float avD = 72.0f;
    draw_circle_avatar(U.inv.fromAvatar, U.inv.fromName, 0x3A78E0, mx + 34.0f, my + 34.0f, avD);
    gfx_ring(mx + 34.0f, my + 34.0f, avD, avD, avD * 0.5f, 1.5f, WHITE_A(75));

    float tx = mx + 34.0f + avD + 22.0f, tw = mw - (tx - mx) - 34.0f;
    char eye[64];
    snprintf(eye, sizeof eye, "WATCH PARTY  \xc2\xb7  %s", U.inv.code);
    text_draw(eye, tx, my + 32.0f, 14, 700, RGB(126, 198, 255), 1.4f, tw, ALIGN_LEFT);
    text_draw(T1("{name} invited you to watch", "name", U.inv.fromName), tx, my + 56.0f, 24, 700, WHITE_A(250), -0.3f, tw,
              ALIGN_LEFT);

    char sub[220], tm[24];
    fmt_mmss(tm, sizeof tm, U.inv.posMs);
    if (U.inv.media.season > 0 && U.inv.media.episode > 0)
      snprintf(sub, sizeof sub, "%s  \xc2\xb7  S%dE%d  \xc2\xb7  %s", U.inv.media.title, U.inv.media.season,
               U.inv.media.episode, tm);
    else
      snprintf(sub, sizeof sub, "%s  \xc2\xb7  %s", U.inv.media.title, tm);
    text_draw(sub, mx + 34.0f, my + 132.0f, 22, 600, WHITE_A(225), -0.2f, mw - 68.0f, ALIGN_LEFT);

    float bw = (mw - 68.0f - 18.0f) * 0.5f, bh = 56.0f, by = my + mh - 34.0f - bh;
    for (int i = 0; i < 2; i++) {
      float bx = mx + 34.0f + i * (bw + 18.0f);
      int f = (U.idx == i);
      gfx_rrect(bx, by, bw, bh, 16.0f, f ? WHITE_A(248) : WHITE_A(18));
      if (!f)
        gfx_ring(bx, by, bw, bh, 16.0f, 1.0f, WHITE_A(32));
      const char *lb = i == 0 ? (U.busy ? T("Joining…") : T("Join Watch Party")) : T("Not now");
      text_draw(lb, bx + bw * 0.5f, by + (bh - text_line_height(21)) * 0.5f, 21, 700,
                f ? RGB(10, 11, 16) : WHITE_A(225), 0, bw - 20.0f, ALIGN_CENTER);
      hit_add(bx, by, bw, bh, h_inv_foc, h_inv_act, i, 0);
    }
    gfx_scale_pop();
    gfx_opacity_pop();
    return;
  }

  if (U.mode == PU_CODE) {
    gfx_rect(0, 0, SB_W, SB_H, BLACK_A((int)(192.0f * a)));
    hit_shield(0, 0, SB_W, SB_H);
    float mw = 900.0f;
    float oskH = osk_system() ? 92.0f : osk_height() + 24.0f;
    float mh = 224.0f + oskH;
    float mx = (SB_W - mw) * 0.5f, my = osk_system() ? 110.0f : fmaxf(36.0f, (SB_H - mh) * 0.5f);
    gfx_opacity_push(a);
    gfx_shadow(mx, my + 20.0f, mw, mh, 26.0f, 64.0f, BLACK_A(215));
    lglass_shell(mx, my, mw, mh, 26.0f, RGBA(14, 15, 22, 250), 1.0f);
    text_draw("WATCH PARTY", mx + 34.0f, my + 26.0f, 14, 700, RGB(126, 198, 255), 1.6f, 300.0f, ALIGN_LEFT);
    text_draw(T("Join with party code"), mx + 34.0f, my + 48.0f, 28, 700, WHITE_A(250), -0.4f, mw - 68.0f, ALIGN_LEFT);

    float fx = mx + 34.0f, fy = my + 98.0f, fw = mw - 68.0f, fh = 64.0f;
    gfx_rrect(fx, fy, fw, fh, 16.0f, WHITE_A(20));
    gfx_ring(fx, fy, fw, fh, 16.0f, 1.5f, WHITE_A(95));
    char codeShow[40];
    if (U.codeBuf[0])
      snprintf(codeShow, sizeof codeShow, "%s|", U.codeBuf);
    else
      snprintf(codeShow, sizeof codeShow, "%s", T("e.g. CP-4821 or 4821"));
    text_draw(codeShow, fx + 22.0f, fy + 16.0f, 26, 700,
              U.codeBuf[0] ? WHITE_A(252) : WHITE_A(115), 1.2f, fw - 44.0f, ALIGN_LEFT);
    if (U.busy) {
      text_draw(T("Joining Watch Party…"), SB_W * 0.5f, fy + fh + 28.0f, 22, 600, WHITE_A(210), 0, fw, ALIGN_CENTER);
    } else if (osk_system()) {
      gfx_rrect(fx, fy + fh + 20.0f, fw, 54.0f, 16.0f, WHITE_A(242));
      text_draw(T("Join Watch Party"), fx + fw * 0.5f, fy + fh + 33.0f, 22, 700, RGB(10, 11, 16), 0, fw - 24.0f,
                ALIGN_CENTER);
      hit_act(fx, fy + fh + 20.0f, fw, 54.0f, h_code_go, 0, 0);
    } else {
      osk_draw(&U.osk, fx, fy + fh + 22.0f, fw);
    }
    gfx_opacity_pop();
    return;
  }

  if (U.mode == PU_RECOMMEND) {
    float mw = 760.0f, mh = 468.0f;
    float mx = (SB_W - mw) * 0.5f, my = (SB_H - mh) * 0.5f;
    gfx_rect(0, 0, SB_W, SB_H, BLACK_A((int)(185.0f * a)));
    hit_shield(0, 0, SB_W, SB_H);
    gfx_opacity_push(a);
    gfx_scale_push(sc, sc, SB_W * 0.5f, SB_H * 0.5f);
    gfx_shadow(mx, my + 22.0f, mw, mh, 28.0f, 70.0f, BLACK_A(220));
    lglass_shell(mx, my, mw, mh, 28.0f, RGBA(14, 15, 22, 248), 1.0f);

    text_draw(T("RECOMMEND TO PROFILE"), SB_W * 0.5f, my + 28.0f, 13, 700, WHITE_A(125), 1.8f, mw - 64.0f, ALIGN_CENTER);
    text_draw(U.recItem.name, SB_W * 0.5f, my + 50.0f, 26, 700, WHITE_A(250), -0.4f, mw - 68.0f, ALIGN_CENTER);

    /* Zone 0: Family Profile Avatars */
    float avD = 98.0f, avGap = 28.0f;
    float totW = U.nProfs * avD + (U.nProfs > 1 ? (U.nProfs - 1) * avGap : 0);
    float px0 = SB_W * 0.5f - totW * 0.5f, py = my + 108.0f;
    if (U.nProfs == 0) {
      text_draw(T("No other family profiles found"), SB_W * 0.5f, py + 42.0f, 20, 500, WHITE_A(145), 0, mw - 64.0f,
                ALIGN_CENTER);
    }
    for (int i = 0; i < U.nProfs; i++) {
      float px = px0 + i * (avD + avGap);
      int foc = (U.recZone == 0 && U.idx == i);
      int sel = U.picked[i];
      if (foc)
        gfx_shadow(px, py + 4.0f, avD, avD, avD * 0.5f, 22.0f, WHITE_A(56));
      draw_circle_avatar(U.profs[i].avatar, U.profs[i].name, U.profs[i].color, px, py, avD);
      if (sel) {
        gfx_ring(px - 3.0f, py - 3.0f, avD + 6.0f, avD + 6.0f, (avD + 6.0f) * 0.5f, 3.0f, RGB(88, 232, 152));
        gfx_rrect(px + avD - 28.0f, py + avD - 28.0f, 28.0f, 28.0f, 14.0f, RGB(16, 175, 112));
        icon_draw("check", px + avD - 22.0f, py + avD - 22.0f, 16.0f, WHITE_A(255));
      } else if (foc) {
        gfx_ring(px - 3.0f, py - 3.0f, avD + 6.0f, avD + 6.0f, (avD + 6.0f) * 0.5f, 2.5f, WHITE_A(245));
      } else {
        gfx_ring(px, py, avD, avD, avD * 0.5f, 1.0f, WHITE_A(35));
      }
      text_draw(U.profs[i].name, px + avD * 0.5f, py + avD + 12.0f, 18, foc || sel ? 700 : 500,
                foc || sel ? WHITE_A(250) : WHITE_A(165), 0, avD + 22.0f, ALIGN_CENTER);
      hit_add(px - 8.0f, py - 8.0f, avD + 16.0f, avD + 44.0f, h_rec_prof_foc, h_rec_prof_act, i, 0);
    }

    /* Zone 1: Optional Quick Tag Chips */
    float ty = my + 268.0f, th = 38.0f, tgap = 10.0f;
    float tws[REC_TAG_N], tTot = 0;
    for (int i = 0; i < REC_TAG_N; i++) {
      const char *tl = i == 0 ? T("No tag") : T(REC_TAGS[i]);
      tws[i] = text_width(tl, 16, 600, 0) + 30.0f;
      tTot += tws[i] + (i ? tgap : 0);
    }
    float tx = SB_W * 0.5f - tTot * 0.5f;
    for (int i = 0; i < REC_TAG_N; i++) {
      const char *tl = i == 0 ? T("No tag") : T(REC_TAGS[i]);
      int act = (U.tagIdx == i);
      int foc = (U.recZone == 1 && act);
      gfx_rrect(tx, ty, tws[i], th, th * 0.5f, foc ? WHITE_A(246) : act ? WHITE_A(38) : WHITE_A(14));
      if (!foc)
        gfx_ring(tx, ty, tws[i], th, th * 0.5f, 1.0f, act ? WHITE_A(80) : WHITE_A(24));
      text_draw(tl, tx + tws[i] * 0.5f, ty + (th - text_line_height(16)) * 0.5f, 16, act ? 700 : 500,
                foc ? RGB(10, 11, 16) : act ? WHITE_A(248) : WHITE_A(168), 0, tws[i] - 10.0f, ALIGN_CENTER);
      hit_add(tx, ty, tws[i], th, h_rec_tag_foc, h_rec_tag_act, i, 0);
      tx += tws[i] + tgap;
    }

    /* Zone 2: Send CTA */
    float bw = 340.0f, bh = 54.0f, bx = SB_W * 0.5f - bw * 0.5f, by = my + 344.0f;
    int sfoc = (U.recZone == 2);
    gfx_rrect(bx, by, bw, bh, 27.0f, sfoc ? WHITE_A(248) : WHITE_A(26));
    if (!sfoc)
      gfx_ring(bx, by, bw, bh, 27.0f, 1.0f, WHITE_A(56));
    text_draw(U.busy ? T("Sending…") : T("Send recommendation"), bx + bw * 0.5f, by + (bh - text_line_height(20)) * 0.5f,
              20, 700, sfoc ? RGB(10, 11, 16) : WHITE_A(245), 0, bw - 24.0f, ALIGN_CENTER);
    hit_add(bx, by, bw, bh, NULL, h_rec_send, 0, 0);

    text_draw(T("OK selects profiles  \xc2\xb7  Down chooses tag & Send"), SB_W * 0.5f, my + mh - 36.0f, 14, 500,
              WHITE_A(96), 0.1f, mw - 40.0f, ALIGN_CENTER);
    gfx_scale_pop();
    gfx_opacity_pop();
    return;
  }

  if (U.mode == PU_REC_ALERT) {
    /* Apple tvOS Liquid Glass Recommendation Welcome Card with Next cycling + View All list;
       silky floating rose hearts ONLY for "Para ver juntos" */
    const FamilyRec *cur = &U.recAlerts[U.recAlertIdx < U.recAlertN ? U.recAlertIdx : 0];
    int isTogether = !strcasecmp(cur->tag, "Para ver juntos") || !strcasecmp(cur->tag, "Watch together");
    int isSeries = !strcmp(cur->type, "series");
    float mw = 880.0f, mh = 392.0f;
    float mx = (SB_W - mw) * 0.5f, my = (SB_H - mh) * 0.5f;
    gfx_rect(0, 0, SB_W, SB_H, BLACK_A((int)(188.0f * a)));
    hit_shield(0, 0, SB_W, SB_H);
    gfx_opacity_push(a);
    /* Soft cinematic ambient bloom behind the glass card */
    float auraR = mw * 0.62f;
    gfx_alpha_tex(gfx_radial_tex(), SB_W * 0.5f - auraR, SB_H * 0.5f - auraR * 0.72f, auraR * 2.0f, auraR * 1.44f,
                  isTogether ? RGBA(244, 63, 94, (int)(56.0f * a)) : RGBA(96, 165, 250, (int)(40.0f * a)));
    if (isTogether && !app_motion_reduced())
      draw_fx_particles("love", mx, my, mw, mh, U.fxClock, a, 0);
    gfx_scale_push(sc, sc, SB_W * 0.5f, SB_H * 0.5f);
    gfx_shadow(mx, my + 26.0f, mw, mh, 32.0f, 82.0f, isTogether ? RGBA(84, 10, 32, 215) : BLACK_A(225));
    lglass_shell(mx, my, mw, mh, 32.0f, isTogether ? RGBA(22, 12, 19, 248) : RGBA(13, 15, 22, 248), 1.0f);
    lglass_light(0.24f + 0.09f * sinf(U.fxClock * 0.85f));
    lglass_rim(mx, my, mw, mh, 32.0f, 0.07f, 0.52f, 1);
    gfx_ring(mx, my, mw, mh, 32.0f, 1.5f, isTogether ? RGBA(251, 113, 133, 135) : WHITE_A(56));

    /* Floating poster on left with crisp specular edge */
    float pw = 186.0f, ph = 278.0f, px = mx + 38.0f, py = my + (mh - ph) * 0.5f;
    gfx_shadow(px, py + 14.0f, pw, ph, 18.0f, 40.0f, BLACK_A(195));
    GLuint ptex = cur->poster[0] ? img_get_shaped(cur->poster, (int)pw, (int)ph, 18.0f, 0) : 0;
    if (ptex) {
      gfx_image(ptex, px, py, pw, ph, 0, WHITE_A(255), 0, 0, 1, 1);
    } else {
      gfx_rrect(px, py, pw, ph, 18.0f, RGB(24, 26, 36));
      text_draw(cur->title, px + pw * 0.5f, py + ph * 0.44f, 18, 700, WHITE_A(210), 0, pw - 20.0f, ALIGN_CENTER);
    }
    gfx_ring(px, py, pw, ph, 18.0f, 1.2f, WHITE_A(48));

    /* Content on right */
    float tx = px + pw + 34.0f, tw = mw - (tx - mx) - 38.0f;
    draw_circle_avatar(cur->fromAvatar, cur->fromName, 0xE11D48, tx, my + 36.0f, 46.0f);
    gfx_ring(tx, my + 36.0f, 46.0f, 46.0f, 23.0f, 1.5f, isTogether ? RGBA(251, 113, 133, 175) : WHITE_A(78));
    char cntTxt[80];
    if (U.recAlertN > 1) {
      char nb[12];
      snprintf(nb, sizeof nb, "%d", U.recUnseenCount > U.recAlertN ? U.recUnseenCount : U.recAlertN);
      snprintf(cntTxt, sizeof cntTxt, "%d / %d  \xc2\xb7  %s", U.recAlertIdx + 1, U.recAlertN,
               T1("{n} new recommendations", "n", nb));
    } else {
      snprintf(cntTxt, sizeof cntTxt, "%s", T("New recommendation"));
    }
    float bdgW = text_width(cntTxt, 14, 700, 0.4f) + 28.0f;
    if (bdgW > tw - 60.0f)
      bdgW = tw - 60.0f;
    gfx_rrect(tx + 58.0f, my + 43.0f, bdgW, 32.0f, 16.0f,
              isTogether ? RGBA(244, 63, 94, 52) : RGBA(255, 255, 255, 18));
    gfx_ring(tx + 58.0f, my + 43.0f, bdgW, 32.0f, 16.0f, 1.0f,
             isTogether ? RGBA(251, 113, 133, 130) : WHITE_A(44));
    text_draw(cntTxt, tx + 58.0f + bdgW * 0.5f, my + 43.0f + (32.0f - text_line_height(14)) * 0.5f, 14, 700,
              isTogether ? RGB(255, 206, 220) : WHITE_A(232), 0.4f, bdgW - 12.0f, ALIGN_CENTER);

    /* Personalized headline */
    char headline[220];
    if (isTogether) {
      snprintf(headline, sizeof headline, "%s",
               T1(isSeries ? "{name} wants to watch a new series together with you"
                           : "{name} wants to watch a new movie together with you",
                  "name", cur->fromName));
    } else {
      snprintf(headline, sizeof headline, "%s",
               T1(isSeries ? "{name} recommended a series for you" : "{name} recommended a movie for you", "name",
                  cur->fromName));
    }
    text_draw_wrapped(headline, tx, my + 98.0f, tw, 2, 24, 700, WHITE_A(252), -0.2f, ALIGN_LEFT, 32.0f);

    /* Title + tag pill */
    text_draw(cur->title, tx, my + 178.0f, 23, 700, isTogether ? RGB(255, 212, 224) : RGB(164, 212, 255), -0.2f, tw,
              ALIGN_LEFT);
    if (cur->tag[0]) {
      char tg[64];
      snprintf(tg, sizeof tg, "%s%s", isTogether ? "\xe2\x99\xa5  " : "", T(cur->tag));
      float tgw = text_width(tg, 15, 700, 0) + 26.0f;
      gfx_rrect(tx, my + 218.0f, tgw, 30.0f, 15.0f, isTogether ? RGBA(244, 63, 94, 72) : WHITE_A(20));
      gfx_ring(tx, my + 218.0f, tgw, 30.0f, 15.0f, 1.0f, isTogether ? RGBA(251, 113, 133, 120) : WHITE_A(36));
      text_draw(tg, tx + tgw * 0.5f, my + 218.0f + (30.0f - text_line_height(15)) * 0.5f, 15, 700,
                isTogether ? RGB(255, 224, 234) : WHITE_A(225), 0, tgw - 10.0f, ALIGN_CENTER);
    }

    /* Action Buttons: OK, Next (when >1), View all — Apple elevated focus pills */
    int nBtn = U.recAlertN > 1 ? 3 : 2;
    float gap = 14.0f;
    float bw = (tw - gap * (nBtn - 1)) / (float)nBtn, bh = 54.0f, by = my + mh - 36.0f - bh;
    for (int i = 0; i < nBtn; i++) {
      float bx = tx + i * (bw + gap);
      int f = (U.idx == i);
      if (f)
        gfx_shadow(bx, by + 6.0f, bw, bh, 18.0f, 22.0f, WHITE_A(46));
      gfx_rrect(bx, by, bw, bh, 18.0f, f ? WHITE_A(250) : WHITE_A(16));
      if (!f)
        gfx_ring(bx, by, bw, bh, 18.0f, 1.0f, isTogether ? RGBA(251, 113, 133, 64) : WHITE_A(34));
      const char *lb = i == 0 ? T("OK") : (nBtn == 3 && i == 1) ? T("Next rec") : T("View all");
      text_draw(lb, bx + bw * 0.5f, by + (bh - text_line_height(18)) * 0.5f, 18, 700,
                f ? RGB(10, 11, 16) : WHITE_A(235), 0, bw - 14.0f, ALIGN_CENTER);
      hit_add(bx, by, bw, bh, h_recalert_foc, h_recalert_act, i, 0);
    }
    gfx_scale_pop();
    gfx_opacity_pop();
    return;
  }

  if (U.mode == PU_REC_LIST) {
    /* Apple-clean scrollable list of all received family recommendations */
    float mw = 860.0f, mh = 610.0f;
    float mx = (SB_W - mw) * 0.5f, my = (SB_H - mh) * 0.5f;
    gfx_rect(0, 0, SB_W, SB_H, BLACK_A((int)(188.0f * a)));
    hit_shield(0, 0, SB_W, SB_H);
    gfx_opacity_push(a);
    gfx_scale_push(sc, sc, SB_W * 0.5f, SB_H * 0.5f);
    gfx_shadow(mx, my + 24.0f, mw, mh, 28.0f, 76.0f, BLACK_A(225));
    lglass_shell(mx, my, mw, mh, 28.0f, RGBA(14, 15, 22, 250), 1.0f);

    text_draw(T("RECOMMENDATIONS"), mx + 36.0f, my + 28.0f, 13, 700, RGB(142, 204, 255), 1.8f, 360.0f, ALIGN_LEFT);
    text_draw(T("Recommended for you"), mx + 36.0f, my + 48.0f, 28, 700, WHITE_A(250), -0.4f, 460.0f, ALIGN_LEFT);

    /* Top-right pill: Open Recommended tab */
    const char *pTab = T("Open Recommended tab");
    float pw0 = text_width(pTab, 15, 700, 0) + 32.0f, ph0 = 40.0f;
    float px0 = mx + mw - 36.0f - pw0, py0 = my + 38.0f;
    int pf0 = (U.recListZone == 0);
    gfx_rrect(px0, py0, pw0, ph0, 20.0f, pf0 ? WHITE_A(248) : WHITE_A(20));
    if (!pf0)
      gfx_ring(px0, py0, pw0, ph0, 20.0f, 1.0f, WHITE_A(44));
    text_draw(pTab, px0 + pw0 * 0.5f, py0 + (ph0 - text_line_height(15)) * 0.5f, 15, 700,
              pf0 ? RGB(10, 11, 16) : WHITE_A(235), 0, pw0 - 12.0f, ALIGN_CENTER);
    hit_add(px0, py0, pw0, ph0, NULL, h_reclist_tab, 0, 0);

    float ly = my + 106.0f;
    float rowH = 84.0f, rowGap = 10.0f;
    int vis = 5;
    for (int v = 0; v < vis && U.recListScroll + v < U.recAlertN; v++) {
      int idx = U.recListScroll + v;
      const FamilyRec *r = &U.recAlerts[idx];
      int isTog = !strcasecmp(r->tag, "Para ver juntos") || !strcasecmp(r->tag, "Watch together");
      int foc = (U.recListZone == 1 && U.recListIdx == idx);
      float ry = ly + v * (rowH + rowGap);
      float rx = mx + 32.0f, rw = mw - 64.0f;
      gfx_rrect(rx, ry, rw, rowH, 18.0f, foc ? WHITE_A(248) : isTog ? RGBA(244, 63, 94, 24) : WHITE_A(14));
      if (!foc)
        gfx_ring(rx, ry, rw, rowH, 18.0f, 1.0f, isTog ? RGBA(251, 113, 133, 62) : WHITE_A(22));

      /* Mini poster */
      float mpw = 44.0f, mph = 64.0f, mpx = rx + 14.0f, mpy = ry + (rowH - mph) * 0.5f;
      GLuint pt = r->poster[0] ? img_get_shaped(r->poster, (int)mpw, (int)mph, 8.0f, 0) : 0;
      if (pt)
        gfx_image(pt, mpx, mpy, mpw, mph, 0, WHITE_A(255), 0, 0, 1, 1);
      else
        gfx_rrect(mpx, mpy, mpw, mph, 8.0f, RGB(28, 30, 42));

      float cX = mpx + mpw + 18.0f, cW = rw - (cX - rx) - 180.0f;
      text_draw(r->title, cX, ry + 14.0f, 21, 700, foc ? RGB(10, 11, 16) : WHITE_A(250), -0.2f, cW, ALIGN_LEFT);
      char sub[180];
      snprintf(sub, sizeof sub, "%s %s%s%s", T("Recommended by"), r->fromName, r->year[0] ? "  \xc2\xb7  " : "", r->year);
      text_draw(sub, cX, ry + 48.0f, 15, 500, foc ? RGBA(10, 11, 16, 175) : WHITE_A(162), 0, cW, ALIGN_LEFT);

      if (r->tag[0]) {
        char tg[64];
        snprintf(tg, sizeof tg, "%s%s", isTog ? "\xe2\x99\xa5 " : "", T(r->tag));
        float tgw = text_width(tg, 13, 700, 0) + 22.0f;
        float tgx = rx + rw - 16.0f - tgw, tgy = ry + (rowH - 26.0f) * 0.5f;
        gfx_rrect(tgx, tgy, tgw, 26.0f, 13.0f,
                  foc ? RGBA(10, 11, 16, 26) : isTog ? RGBA(244, 63, 94, 72) : WHITE_A(22));
        text_draw(tg, tgx + tgw * 0.5f, tgy + (26.0f - text_line_height(13)) * 0.5f, 13, 700,
                  foc ? RGB(10, 11, 16) : isTog ? RGB(255, 220, 230) : WHITE_A(220), 0, tgw - 8.0f, ALIGN_CENTER);
      }
      hit_add(rx, ry, rw, rowH, h_reclist_foc, h_reclist_act, idx, 0);
    }

    text_draw(T("OK opens details  \xc2\xb7  Back closes"), SB_W * 0.5f, my + mh - 32.0f, 14, 500, WHITE_A(110), 0.1f,
              mw - 60.0f, ALIGN_CENTER);
    gfx_scale_pop();
    gfx_opacity_pop();
    return;
  }

  if (U.mode == PU_MSG_POPUP) {
    /* Apple tvOS Liquid Glass Quick Family Message Card with multi-message Next cycling + subtle mood atmosphere */
    const FamilyMessage *cm = &U.msgAlerts[U.msgAlertIdx < U.msgAlertN ? U.msgAlertIdx : 0];
    int isLove = !strcmp(cm->effect, "love");
    int isMovie = !strcmp(cm->effect, "movie");
    int isNudge = !strcmp(cm->effect, "nudge");
    float mw = 768.0f, mh = 352.0f;
    float mx = (SB_W - mw) * 0.5f, my = (SB_H - mh) * 0.5f;
    gfx_rect(0, 0, SB_W, SB_H, BLACK_A((int)(180.0f * a)));
    hit_shield(0, 0, SB_W, SB_H);
    gfx_opacity_push(a);

    uint32_t bg = isLove    ? RGBA(24, 12, 20, 248)
                  : isMovie ? RGBA(22, 18, 12, 248)
                  : isNudge ? RGBA(12, 19, 29, 248)
                            : RGBA(15, 16, 24, 248);
    uint32_t accent = isLove    ? RGBA(251, 113, 133, 180)
                      : isMovie ? RGBA(250, 204, 21, 170)
                      : isNudge ? RGBA(96, 185, 255, 180)
                                : RGBA(253, 186, 116, 165);
    uint32_t auraCol = isLove    ? RGBA(244, 63, 94, (int)(56.0f * a))
                       : isMovie ? RGBA(250, 204, 21, (int)(44.0f * a))
                       : isNudge ? RGBA(56, 189, 248, (int)(46.0f * a))
                                 : RGBA(251, 146, 60, (int)(40.0f * a));
    float auraR = mw * 0.64f;
    gfx_alpha_tex(gfx_radial_tex(), SB_W * 0.5f - auraR, SB_H * 0.5f - auraR * 0.72f, auraR * 2.0f, auraR * 1.44f,
                  auraCol);
    if (!app_motion_reduced())
      draw_fx_particles(cm->effect, mx, my, mw, mh, U.fxClock, a, 0);

    gfx_scale_push(sc, sc, SB_W * 0.5f, SB_H * 0.5f);
    gfx_shadow(mx, my + 26.0f, mw, mh, 32.0f, 82.0f, BLACK_A(225));
    lglass_shell(mx, my, mw, mh, 32.0f, bg, 1.0f);
    lglass_light(0.24f + 0.09f * sinf(U.fxClock * 0.9f));
    lglass_rim(mx, my, mw, mh, 32.0f, 0.07f, 0.54f, 1);
    gfx_ring(mx, my, mw, mh, 32.0f, 1.5f, accent);

    /* Header: circular avatar + mood eyebrow pill + sender name + relative timestamp */
    float avD = 72.0f, avX = mx + 38.0f, avY = my + 34.0f;
    gfx_shadow(avX, avY + 6.0f, avD, avD, avD * 0.5f, 22.0f, BLACK_A(160));
    draw_circle_avatar(cm->fromAvatar, cm->fromName, 0x3A78E0, avX, avY, avD);
    gfx_ring(avX, avY, avD, avD, avD * 0.5f, 1.8f, accent);

    float tx = avX + avD + 22.0f, tw = mw - (tx - mx) - 38.0f;
    char eyeTxt[80];
    if (U.msgAlertN > 1) {
      snprintf(eyeTxt, sizeof eyeTxt, "%s  \xc2\xb7  %d / %d", T("FAMILY MESSAGE"), U.msgAlertIdx + 1, U.msgAlertN);
    } else {
      snprintf(eyeTxt, sizeof eyeTxt, "%s", T("FAMILY MESSAGE"));
    }
    float ew = text_width(eyeTxt, 12, 700, 1.0f) + 22.0f;
    gfx_rrect(tx, avY + 2.0f, ew, 26.0f, 13.0f, (accent & 0x00FFFFFFu) | (38u << 24));
    gfx_ring(tx, avY + 2.0f, ew, 26.0f, 13.0f, 1.0f, (accent & 0x00FFFFFFu) | (115u << 24));
    text_draw(eyeTxt, tx + ew * 0.5f, avY + 2.0f + (26.0f - text_line_height(12)) * 0.5f, 12, 700,
              (accent & 0x00FFFFFFu) | (245u << 24), 1.0f, ew - 8.0f, ALIGN_CENTER);

    char ago[32];
    fmt_ago_str(partyapp_server_now_sec(), cm->createdAt, ago, sizeof ago);
    if (ago[0])
      text_draw(ago, mx + mw - 38.0f, avY + 6.0f, 15, 500, WHITE_A(138), 0, 160.0f, ALIGN_RIGHT);

    text_draw(cm->fromName, tx, avY + 36.0f, 26, 700, WHITE_A(252), -0.3f, tw, ALIGN_LEFT);

    /* Crisp Apple hairline divider */
    gfx_rect(mx + 38.0f, avY + avD + 20.0f, mw - 76.0f, 1.0f, WHITE_A(22));

    /* Airy message quote body */
    text_draw_wrapped(cm->text, mx + 38.0f, avY + avD + 40.0f, mw - 76.0f, 2, 29, 700, WHITE_A(255), -0.3f,
                      ALIGN_LEFT, 38.0f);

    /* Action Bar: OK, [Next], [View all], Reply */
    int hasNext = U.msgAlertN > 1;
    int hasAll = U.msgUnreadTotal > 1;
    int nBtn = msgpop_btn_count();
    float gap = 12.0f;
    float bw = (mw - 76.0f - gap * (nBtn - 1)) / (float)nBtn, bh = 54.0f, by = my + mh - 36.0f - bh;
    for (int i = 0; i < nBtn; i++) {
      float bx = mx + 38.0f + i * (bw + gap);
      int f = (U.idx == i);
      if (f)
        gfx_shadow(bx, by + 6.0f, bw, bh, 18.0f, 22.0f, WHITE_A(46));
      gfx_rrect(bx, by, bw, bh, 18.0f, f ? WHITE_A(250) : WHITE_A(16));
      if (!f)
        gfx_ring(bx, by, bw, bh, 18.0f, 1.0f, WHITE_A(36));
      const char *lb = T("Reply");
      if (i == 0)
        lb = T("OK");
      else if (hasNext && i == 1)
        lb = T("Next rec");
      else if (hasAll && i == (hasNext ? 2 : 1))
        lb = T("View all");
      text_draw(lb, bx + bw * 0.5f, by + (bh - text_line_height(18)) * 0.5f, 18, 700,
                f ? RGB(10, 11, 16) : WHITE_A(238), 0, bw - 14.0f, ALIGN_CENTER);
      hit_add(bx, by, bw, bh, h_msgpop_foc, h_msgpop_act, i, 0);
    }
    gfx_scale_pop();
    gfx_opacity_pop();
    return;
  }

  if (U.mode == PU_MSG_HUB) {
    /* Received Family Messages Inbox + Quick Compose button */
    float mw = 840.0f, mh = 564.0f;
    float mx = (SB_W - mw) * 0.5f, my = (SB_H - mh) * 0.5f;
    gfx_rect(0, 0, SB_W, SB_H, BLACK_A((int)(186.0f * a)));
    hit_shield(0, 0, SB_W, SB_H);
    gfx_opacity_push(a);
    gfx_scale_push(sc, sc, SB_W * 0.5f, SB_H * 0.5f);
    gfx_shadow(mx, my + 26.0f, mw, mh, 30.0f, 76.0f, BLACK_A(225));
    lglass_shell(mx, my, mw, mh, 30.0f, RGBA(13, 15, 22, 250), 1.0f);
    lglass_light(0.24f + 0.08f * sinf(U.fxClock * 0.85f));
    lglass_rim(mx, my, mw, mh, 30.0f, 0.06f, 0.48f, 1);

    text_draw(T("FAMILY MESSAGE"), mx + 36.0f, my + 28.0f, 13, 700, RGB(251, 113, 133), 1.8f, 340.0f, ALIGN_LEFT);
    text_draw(T("Unread messages"), mx + 36.0f, my + 50.0f, 28, 700, WHITE_A(250), -0.4f, 420.0f, ALIGN_LEFT);
    gfx_rect(mx + 36.0f, my + 96.0f, mw - 72.0f, 1.0f, WHITE_A(18));

    /* Top-right action pills: New message + Clear */
    const char *p0 = T("New message"), *p1 = T("Clear");
    float w0 = text_width(p0, 17, 700, 0) + 36.0f;
    float w1 = U.hubN > 0 ? text_width(p1, 17, 700, 0) + 34.0f : 0.0f;
    float x1 = mx + mw - 36.0f - w1;
    float x0 = U.hubN > 0 ? (x1 - 12.0f - w0) : (mx + mw - 36.0f - w0);
    float py = my + 38.0f, ph = 44.0f;
    int f0 = (U.hubZone == 0 && U.hubAct == 0);
    gfx_rrect(x0, py, w0, ph, ph * 0.5f, f0 ? WHITE_A(248) : RGBA(244, 63, 94, 48));
    if (!f0)
      gfx_ring(x0, py, w0, ph, ph * 0.5f, 1.0f, RGBA(251, 113, 133, 120));
    text_draw(p0, x0 + w0 * 0.5f, py + (ph - text_line_height(17)) * 0.5f, 17, 700, f0 ? RGB(10, 11, 16) : WHITE_A(245),
              0, w0 - 12.0f, ALIGN_CENTER);
    hit_add(x0, py, w0, ph, h_hub_act_foc, h_hub_act_go, 0, 0);

    if (U.hubN > 0) {
      int f1 = (U.hubZone == 0 && U.hubAct == 1);
      gfx_rrect(x1, py, w1, ph, ph * 0.5f, f1 ? RGB(224, 62, 74) : WHITE_A(16));
      if (!f1)
        gfx_ring(x1, py, w1, ph, ph * 0.5f, 1.0f, WHITE_A(34));
      text_draw(p1, x1 + w1 * 0.5f, py + (ph - text_line_height(17)) * 0.5f, 17, 700, WHITE_A(245), 0, w1 - 12.0f,
                ALIGN_CENTER);
      hit_add(x1, py, w1, ph, h_hub_act_foc, h_hub_act_go, 1, 0);
    }

    /* Message rows (up to 4 visible at once) */
    float ly = my + 110.0f;
    if (U.hubLoading) {
      text_draw(T("Loading messages…"), SB_W * 0.5f, my + mh * 0.52f, 20, 500, WHITE_A(145), 0, mw - 72.0f, ALIGN_CENTER);
    } else if (U.hubN == 0) {
      text_draw(T("All caught up — no unread messages!"), SB_W * 0.5f, my + mh * 0.52f, 20,
                500, WHITE_A(155), 0, mw - 96.0f, ALIGN_CENTER);
    } else {
      float rw = mw - 72.0f, rh = 92.0f, rgap = 12.0f;
      int vis = U.hubN - U.hubScroll;
      if (vis > 4)
        vis = 4;
      for (int vi = 0; vi < vis; vi++) {
        int i = U.hubScroll + vi;
        const FamilyMessage *m = &U.hubMsgs[i];
        float ry = ly + vi * (rh + rgap);
        int foc = (U.hubZone == 1 && U.hubIdx == i);
        int isLove = !strcmp(m->effect, "love"), isMovie = !strcmp(m->effect, "movie"),
            isNudge = !strcmp(m->effect, "nudge");
        uint32_t dot = isLove ? RGB(244, 63, 94) : isMovie ? RGB(250, 204, 21) : isNudge ? RGB(96, 185, 255) : RGB(253, 186, 116);
        gfx_rrect(mx + 36.0f, ry, rw, rh, 18.0f, foc ? WHITE_A(246) : WHITE_A(14));
        if (!foc)
          gfx_ring(mx + 36.0f, ry, rw, rh, 18.0f, 1.0f, WHITE_A(26));
        draw_circle_avatar(m->fromAvatar, m->fromName, 0x3A78E0, mx + 52.0f, ry + (rh - 54.0f) * 0.5f, 54.0f);
        gfx_ring(mx + 52.0f, ry + (rh - 54.0f) * 0.5f, 54.0f, 54.0f, 27.0f, 1.4f, dot);
        float tx = mx + 122.0f, tw = rw - 110.0f;
        /* Relative timestamp */
        char ago[32] = "";
        if (U.hubNowSec > 0 && m->createdAt > 0) {
          long long d = U.hubNowSec - m->createdAt;
          if (d < 60)
            snprintf(ago, sizeof ago, "%s", T("just now"));
          else if (d < 3600) {
            char nb[12];
            snprintf(nb, sizeof nb, "%lld", d / 60);
            snprintf(ago, sizeof ago, "%s", T1("{n}m ago", "n", nb));
          } else if (d < 86400) {
            char nb[12];
            snprintf(nb, sizeof nb, "%lld", d / 3600);
            snprintf(ago, sizeof ago, "%s", T1("{n}h ago", "n", nb));
          } else {
            char nb[12];
            snprintf(nb, sizeof nb, "%lld", d / 86400);
            snprintf(ago, sizeof ago, "%s", T1("{n}d ago", "n", nb));
          }
        }
        text_draw(m->fromName, tx, ry + 16.0f, 19, 700, foc ? RGB(10, 11, 16) : WHITE_A(245), 0, tw - 170.0f, ALIGN_LEFT);
        const char *stTag = U.hubViewed[i] ? T("Read msg") : T("New msg");
        float stW = text_width(stTag, 12, 700, 0.3f) + 18.0f;
        float stX = mx + 36.0f + rw - 18.0f - stW;
        gfx_rrect(stX, ry + 16.0f, stW, 22.0f, 11.0f,
                  U.hubViewed[i] ? (foc ? RGBA(16, 155, 96, 42) : RGBA(34, 197, 94, 48))
                                 : RGBA(244, 63, 94, 215));
        text_draw(stTag, stX + stW * 0.5f, ry + 16.0f + (22.0f - text_line_height(12)) * 0.5f, 12, 700,
                  U.hubViewed[i] ? (foc ? RGB(12, 120, 74) : RGB(134, 239, 172)) : WHITE_A(255), 0.3f, stW - 6.0f,
                  ALIGN_CENTER);
        if (ago[0])
          text_draw(ago, stX - 10.0f, ry + 18.0f, 14, 500, foc ? RGBA(10, 11, 16, 155) : WHITE_A(130), 0,
                    110.0f, ALIGN_RIGHT);
        text_draw(m->text, tx, ry + 48.0f, 20, 600, foc ? RGB(20, 22, 32) : WHITE_A(225), -0.1f, tw - 24.0f, ALIGN_LEFT);
        hit_add(mx + 36.0f, ry, rw, rh, h_hub_row_foc, h_hub_row_act, i, 0);
      }
    }
    text_draw(T("Browsing marks messages as read & clears them  \xc2\xb7  OK replies"), SB_W * 0.5f, my + mh - 32.0f, 14, 500,
              WHITE_A(108), 0.1f, mw - 48.0f, ALIGN_CENTER);
    gfx_scale_pop();
    gfx_opacity_pop();
    return;
  }

  if (U.mode == PU_SEND_MSG) {
    /* Quick Family Message Composer: circular avatars with live status dot + 2x3 preset grid */
    float mw = 820.0f, mh = 516.0f;
    float mx = (SB_W - mw) * 0.5f, my = (SB_H - mh) * 0.5f;
    gfx_rect(0, 0, SB_W, SB_H, BLACK_A((int)(185.0f * a)));
    hit_shield(0, 0, SB_W, SB_H);
    gfx_opacity_push(a);
    gfx_scale_push(sc, sc, SB_W * 0.5f, SB_H * 0.5f);
    gfx_shadow(mx, my + 24.0f, mw, mh, 28.0f, 70.0f, BLACK_A(220));
    lglass_shell(mx, my, mw, mh, 28.0f, RGBA(14, 15, 22, 250), 1.0f);

    text_draw(T("FAMILY MESSAGE"), SB_W * 0.5f, my + 26.0f, 13, 700, RGB(251, 113, 133), 1.8f, mw - 64.0f, ALIGN_CENTER);
    text_draw(T("Send a quick message"), SB_W * 0.5f, my + 48.0f, 26, 700, WHITE_A(250), -0.4f, mw - 68.0f, ALIGN_CENTER);

    /* Zone 0: Recipients with live Activity Hub status dots */
    float avD = 88.0f, avGap = 28.0f;
    float totW = U.nProfs * avD + (U.nProfs > 1 ? (U.nProfs - 1) * avGap : 0);
    float px0 = SB_W * 0.5f - totW * 0.5f, py = my + 102.0f;
    if (U.nProfs == 0) {
      text_draw(T("No other family profiles found"), SB_W * 0.5f, py + 38.0f, 20, 500, WHITE_A(145), 0, mw - 64.0f,
                ALIGN_CENTER);
    }
    for (int i = 0; i < U.nProfs; i++) {
      float px = px0 + i * (avD + avGap);
      int foc = (U.recZone == 0 && U.idx == i);
      int sel = U.picked[i];
      if (foc)
        gfx_shadow(px, py + 4.0f, avD, avD, avD * 0.5f, 20.0f, WHITE_A(54));
      draw_circle_avatar(U.profs[i].avatar, U.profs[i].name, U.profs[i].color, px, py, avD);
      if (sel) {
        gfx_ring(px - 3.0f, py - 3.0f, avD + 6.0f, avD + 6.0f, (avD + 6.0f) * 0.5f, 3.0f, RGB(88, 232, 152));
        gfx_rrect(px + avD - 26.0f, py + avD - 26.0f, 26.0f, 26.0f, 13.0f, RGB(16, 175, 112));
        icon_draw("check", px + avD - 20.0f, py + avD - 20.0f, 14.0f, WHITE_A(255));
      } else if (foc) {
        gfx_ring(px - 3.0f, py - 3.0f, avD + 6.0f, avD + 6.0f, (avD + 6.0f) * 0.5f, 2.5f, WHITE_A(245));
      } else {
        gfx_ring(px, py, avD, avD, avD * 0.5f, 1.0f, WHITE_A(35));
      }
      /* Live activity dot (top-left of avatar) */
      FamilyActivity fa;
      int online = partyapp_activity_for(U.profs[i].index, &fa) && strcmp(fa.state, "offline") != 0;
      int watching = online && !strcmp(fa.state, "watching");
      uint32_t dotCol = watching ? RGB(52, 211, 153) : online ? RGB(96, 165, 250) : RGB(115, 118, 130);
      gfx_circle(px + 12.0f, py + 12.0f, 8.5f, RGB(14, 15, 22));
      gfx_circle(px + 12.0f, py + 12.0f, 5.5f, dotCol);
      text_draw(U.profs[i].name, px + avD * 0.5f, py + avD + 10.0f, 17, foc || sel ? 700 : 500,
                foc || sel ? WHITE_A(250) : WHITE_A(170), 0, avD + 24.0f, ALIGN_CENTER);
      hit_add(px - 8.0f, py - 8.0f, avD + 16.0f, avD + 40.0f, h_smsg_prof_foc, h_smsg_prof_act, i, 0);
    }

    /* Zone 1: 2x3 Grid of Predefined Quick Messages with Effect Badges */
    float gx0 = mx + 36.0f, gy0 = my + 244.0f;
    float gw = (mw - 72.0f - 16.0f) * 0.5f, gh = 62.0f;
    for (int i = 0; i < MSG_PRESET_N; i++) {
      int col = i % 2, row = i / 2;
      float bx = gx0 + col * (gw + 16.0f);
      float by = gy0 + row * (gh + 14.0f);
      int foc = (U.recZone == 1 && U.msgIdx == i);
      int isLove = !strcmp(MSG_PRESETS[i].effect, "love");
      int isMovie = !strcmp(MSG_PRESETS[i].effect, "movie");
      int isNudge = !strcmp(MSG_PRESETS[i].effect, "nudge");
      uint32_t dot = isLove ? RGB(244, 63, 94) : isMovie ? RGB(250, 204, 21) : isNudge ? RGB(96, 185, 255) : RGB(253, 186, 116);
      gfx_rrect(bx, by, gw, gh, 16.0f, foc ? WHITE_A(248) : WHITE_A(16));
      if (!foc)
        gfx_ring(bx, by, gw, gh, 16.0f, 1.0f, WHITE_A(30));
      gfx_circle(bx + 22.0f, by + gh * 0.5f, 5.5f, dot);
      text_draw(MSG_PRESETS[i].text, bx + 38.0f, by + (gh - text_line_height(19)) * 0.5f, 19, 700,
                foc ? RGB(10, 11, 16) : WHITE_A(238), -0.1f, gw - 52.0f, ALIGN_LEFT);
      hit_add(bx, by, gw, gh, h_smsg_pre_foc, h_smsg_pre_act, i, 0);
    }

    text_draw(T("Down chooses a message  \xc2\xb7  OK sends instantly"), SB_W * 0.5f, my + mh - 32.0f, 14, 500,
              WHITE_A(102), 0.1f, mw - 48.0f, ALIGN_CENTER);
    gfx_scale_pop();
    gfx_opacity_pop();
  }
}

static Screen uiOverlay = { NULL, NULL, ui_key, ui_tick, ui_draw, NULL, NULL, NULL };

void party_ui_tick_hud(float dt) {
  if (dt > 0.1f)
    dt = 0.1f;
  if (HUD.active) {
    HUD.age += dt;
    HUD.fxClock += dt;
    if (HUD.age >= HUD.life)
      HUD.active = 0;
  }
  if (RX.active) {
    RX.age += dt;
    if (RX.age >= RX.life)
      RX.active = 0;
  }
}

static const char *reaction_label(const char *kind) {
  if (!strcmp(kind, "love"))
    return "\xe2\x9d\xa4\xef\xb8\x8f  Amei";
  if (!strcmp(kind, "laugh"))
    return "\xf0\x9f\x98\x82  Ri demais";
  if (!strcmp(kind, "wow"))
    return "\xf0\x9f\xa4\xaf  Chocado";
  if (!strcmp(kind, "cry"))
    return "\xf0\x9f\x98\xad  Emocionante";
  if (!strcmp(kind, "fire"))
    return "\xf0\x9f\x94\xa5  Foda demais";
  return "\xf0\x9f\x91\x8f  Aplausos";
}

void party_ui_draw_hud(void) {
  if (profiles_is_open() || trakt_gate_is_open())
    return;
  /* 1) Ultra-discreet Player message pill (compact top-right, never blocks the movie!) */
  if (HUD.active) {
    float inA = clampf(HUD.age / 0.24f, 0.0f, 1.0f);
    float outA = clampf((HUD.life - HUD.age) / 0.35f, 0.0f, 1.0f);
    float a = fminf(inA, outA);
    if (a > 0.01f) {
      float slide = (1.0f - ease_apply(EASE_OUT, inA)) * 28.0f;
      float bw = 368.0f, bh = 74.0f;
      float bx = SB_W - bw - 30.0f + slide, by = 26.0f;
      int isLove = !strcmp(HUD.msg.effect, "love");
      int isMovie = !strcmp(HUD.msg.effect, "movie");
      int isNudge = !strcmp(HUD.msg.effect, "nudge");
      uint32_t bg = isLove    ? RGBA(24, 12, 20, 212)
                    : isMovie ? RGBA(22, 18, 12, 212)
                    : isNudge ? RGBA(12, 20, 30, 212)
                              : RGBA(14, 16, 24, 212);
      uint32_t accent = isLove    ? RGBA(251, 113, 133, 165)
                        : isMovie ? RGBA(250, 204, 21, 155)
                        : isNudge ? RGBA(96, 185, 255, 165)
                                  : RGBA(253, 186, 116, 150);
      gfx_opacity_push(a);
      gfx_shadow(bx, by + 10.0f, bw, bh, 20.0f, 32.0f, BLACK_A(170));
      lglass_shell(bx, by, bw, bh, 20.0f, bg, 0.92f);
      lglass_light(0.26f);
      lglass_rim(bx, by, bw, bh, 20.0f, 0.06f, 0.42f, 1);
      gfx_ring(bx, by, bw, bh, 20.0f, 1.3f, accent);
      draw_circle_avatar(HUD.msg.fromAvatar, HUD.msg.fromName, 0x3A78E0, bx + 14.0f, by + (bh - 44.0f) * 0.5f, 44.0f);
      gfx_ring(bx + 14.0f, by + (bh - 44.0f) * 0.5f, 44.0f, 44.0f, 22.0f, 1.2f, accent);
      float tx = bx + 70.0f, tw = bw - 84.0f;
      text_draw(HUD.msg.fromName, tx, by + 13.0f, 14, 700, accent, 0.2f, tw, ALIGN_LEFT);
      text_draw(HUD.msg.text, tx, by + 35.0f, 17, 600, WHITE_A(246), -0.1f, tw, ALIGN_LEFT);
      /* Subtle corner micro-accent (confined to top-right pill corner, zero movie clutter) */
      if (!app_motion_reduced() && isLove) {
        float prog = fmodf(HUD.fxClock * 0.55f, 1.0f);
        draw_heart_vec(bx + bw - 18.0f, by + 20.0f - prog * 14.0f, 10.0f,
                       RGBA(251, 113, 133, (int)((1.0f - prog) * 190.0f * a)));
      }
      gfx_opacity_pop();
    }
  }

  /* 2) Live Watch Party Floating Reaction Bubble (bottom-right above OSD, never covers subtitles!) */
  if (RX.active) {
    float inA = clampf(RX.age / 0.22f, 0.0f, 1.0f);
    float outA = clampf((RX.life - RX.age) / 0.45f, 0.0f, 1.0f);
    float a = fminf(inA, outA);
    if (a > 0.01f) {
      float rise = ease_apply(EASE_OUT, clampf(RX.age / RX.life, 0.0f, 1.0f)) * 42.0f;
      char txt[128];
      snprintf(txt, sizeof txt, "%s  \xc2\xb7  %s", RX.fromName, reaction_label(RX.kind));
      float bw = text_width(txt, 17, 700, 0) + 38.0f, bh = 44.0f;
      if (bw < 170.0f)
        bw = 170.0f;
      float bx = SB_W - bw - 36.0f, by = SB_H - 172.0f - rise;
      int isLove = !strcmp(RX.kind, "love"), isFire = !strcmp(RX.kind, "fire"),
          isWow = !strcmp(RX.kind, "wow") || !strcmp(RX.kind, "cry");
      uint32_t acc = isLove ? RGBA(251, 113, 133, 195)
                   : isFire ? RGBA(251, 146, 60, 195)
                   : isWow  ? RGBA(96, 185, 255, 195)
                            : RGBA(250, 204, 21, 195);
      gfx_opacity_push(a);
      if (!app_motion_reduced()) {
        for (int i = 0; i < 6; i++) {
          float p = fmodf(RX.age * (0.55f + (i % 3) * 0.14f) + i * 0.17f, 1.0f);
          float px = bx + 20.0f + (bw - 40.0f) * ((float)i / 5.0f) + sinf(RX.age * 4.0f + i) * 7.0f;
          float py = by - p * 46.0f;
          int pa = (int)(sinf(p * 3.14159f) * 205.0f * a);
          if (pa > 8) {
            if (isLove)
              draw_heart_vec(px, py, 10.0f + (i % 2) * 3.0f, RGBA(251, 113, 133, pa));
            else
              gfx_circle(px, py, 3.8f + (i % 2) * 1.4f, (acc & 0x00FFFFFFu) | ((uint32_t)pa << 24));
          }
        }
      }
      gfx_shadow(bx, by + 6.0f, bw, bh, 22.0f, 24.0f, BLACK_A(165));
      lglass_shell(bx, by, bw, bh, 22.0f, RGBA(14, 15, 22, 222), 0.9f);
      gfx_ring(bx, by, bw, bh, 22.0f, 1.5f, acc);
      text_draw(txt, bx + bw * 0.5f, by + (bh - text_line_height(17)) * 0.5f, 17, 700, WHITE_A(250), 0, bw - 18.0f,
                ALIGN_CENTER);
      gfx_opacity_pop();
    }
  }
}

void party_ui_show_reaction(const char *fromName, const char *kind) {
  if (!kind || !*kind)
    return;
  memset(&RX, 0, sizeof RX);
  RX.active = 1;
  snprintf(RX.fromName, sizeof RX.fromName, "%s", fromName && *fromName ? fromName : "CinePaulo");
  snprintf(RX.kind, sizeof RX.kind, "%s", kind);
  RX.life = 3.6f;
  sound_focus();
}

void party_ui_show_rec_alert(const FamilyRec *latest, int unseenCount) {
  if (!latest || !latest->title[0])
    return;
  memset(&U, 0, sizeof U);
  U.mode = PU_REC_ALERT;
  U.recAlerts[0] = *latest;
  U.recAlertN = 1;
  /* Also collect all other recommendations cached in partyapp so "Next" and "View all" work seamlessly! */
  FamilyRec all[24];
  int na = partyapp_get_recs(all, 24);
  for (int i = 0; i < na && U.recAlertN < 24; i++) {
    if (!all[i].title[0])
      continue;
    if (latest->id[0] && !strcmp(all[i].id, latest->id))
      continue;
    if (!latest->id[0] && !strcmp(all[i].imdb, latest->imdb))
      continue;
    U.recAlerts[U.recAlertN++] = all[i];
  }
  U.recAlertIdx = 0;
  U.recViewed[0] = 1;
  U.recUnseenCount = unseenCount > 0 ? unseenCount : 1;
  U.idx = U.recAlertN > 1 ? 1 : 0; /* default focus on "Next" when multiple recs exist */
  tween_set(&U.openA, 0.0f);
  tween_to(&U.openA, 1.0f, 0.26f, EASE_OUT);
  app_overlay = &uiOverlay;
  sound_play(SND_TOGGLE);
}

void party_ui_show_menu_msg(const FamilyMessage *msgs, int nMsgs, int unreadTotal, const char *newestId) {
  if (!msgs || nMsgs <= 0 || !msgs[0].text[0])
    return;
  memset(&U, 0, sizeof U);
  U.mode = PU_MSG_POPUP;
  U.msgAlertN = nMsgs < 16 ? nMsgs : 16;
  memcpy(U.msgAlerts, msgs, (size_t)U.msgAlertN * sizeof(FamilyMessage));
  U.msgAlertIdx = 0;
  U.msgViewed[0] = 1;
  U.msgUnreadTotal = unreadTotal > U.msgAlertN ? unreadTotal : U.msgAlertN;
  snprintf(U.msgNewestId, sizeof U.msgNewestId, "%s", newestId && *newestId ? newestId : msgs[0].id);
  U.idx = U.msgAlertN > 1 ? 1 : 0; /* default focus on "Next" when multiple unread messages exist */
  tween_set(&U.openA, 0.0f);
  tween_to(&U.openA, 1.0f, 0.26f, EASE_OUT);
  app_overlay = &uiOverlay;
  sound_play(SND_TOGGLE);
}

void party_ui_reset_for_profile(void) {
  close_ui();
  memset(&HUD, 0, sizeof HUD);
  memset(&RX, 0, sizeof RX);
}

void party_ui_show_player_msg(const FamilyMessage *msg) {
  if (!msg || !msg->text[0])
    return;
  memset(&HUD, 0, sizeof HUD);
  HUD.active = 1;
  HUD.msg = *msg;
  HUD.life = 5.5f;
  sound_focus();
}

void party_ui_show_msg_hub(void) {
  if (!cloudsync_connected()) {
    toast(T("Connect Cloud Sync first to send messages"), 3000, NULL);
    return;
  }
  memset(&U, 0, sizeof U);
  U.mode = PU_MSG_HUB;
  U.hubZone = 0;
  U.hubAct = 0;
  U.hubLoading = 1;
  U.hubGen++;
  tween_set(&U.openA, 0.0f);
  tween_to(&U.openA, 1.0f, 0.22f, EASE_OUT);
  app_overlay = &uiOverlay;

  int pid = sp_current();
  if (pid <= 0)
    pid = 1;
  char base[320], url[440], tok[256], hdr[384];
  cloudsync_base_url(base, sizeof base);
  if (cloudsync_auth_token(tok, sizeof tok)) {
    /* Fetch unread list WITHOUT auto-marking everything read so each message clears cleanly as you browse! */
    snprintf(url, sizeof url, "%s/api/profile/%d/messages", base, pid);
    snprintf(hdr, sizeof hdr, "Authorization: Bearer %s", tok);
    net_get_hdr(url, hdr, on_hub_loaded, (void *)(uintptr_t)U.hubGen);
  } else {
    U.hubLoading = 0;
  }
}

void party_ui_show_send_msg(int preselectProfileId) {
  if (!cloudsync_connected()) {
    toast(T("Connect Cloud Sync first to send messages"), 3000, NULL);
    return;
  }
  partyapp_refresh_inbox_now();
  memset(&U, 0, sizeof U);
  U.mode = PU_SEND_MSG;
  int me = sp_current();
  for (int i = 0; i < sp_count() && U.nProfs < SP_MAX; i++) {
    NvProfile p;
    if (sp_get(i, &p) && p.index != me) {
      int k = U.nProfs++;
      U.profs[k] = p;
      if (preselectProfileId > 0 && p.index == preselectProfileId) {
        U.picked[k] = 1;
        U.recZone = 1; /* jump straight to message picker when replying! */
      }
    }
  }
  if (preselectProfileId <= 0 && U.nProfs == 1) {
    U.picked[0] = 1;
    U.recZone = 1;
  }
  tween_set(&U.openA, 0.0f);
  tween_to(&U.openA, 1.0f, 0.22f, EASE_OUT);
  app_overlay = &uiOverlay;
}

void party_ui_show_invite(const PartyInvite *inv) {
  if (!inv || !inv->code[0])
    return;
  memset(&U, 0, sizeof U);
  U.mode = PU_INVITE;
  U.inv = *inv;
  U.idx = 0;
  tween_set(&U.openA, 0.0f);
  tween_to(&U.openA, 1.0f, 0.24f, EASE_OUT);
  app_overlay = &uiOverlay;
  sound_play(SND_TOGGLE);
}

void party_ui_show_join_code(void) {
  memset(&U, 0, sizeof U);
  U.mode = PU_CODE;
  tween_set(&U.openA, 0.0f);
  tween_to(&U.openA, 1.0f, 0.22f, EASE_OUT);
  uiOverlay.text = code_text;
  app_overlay = &uiOverlay;
  if (osk_system()) {
    osk_system_open(U.codeBuf, KB_NAME);
  } else {
    osk_open(&U.osk);
    U.osk.shift = 1;
  }
}

void party_ui_show_recommend(const Item *it) {
  if (!it || !it->id[0])
    return;
  if (!cloudsync_connected()) {
    toast(T("Connect Cloud Sync first to recommend titles"), 3000, NULL);
    return;
  }
  memset(&U, 0, sizeof U);
  U.mode = PU_RECOMMEND;
  U.recItem = *it;
  int me = sp_current();
  for (int i = 0; i < sp_count() && U.nProfs < SP_MAX; i++) {
    NvProfile p;
    if (sp_get(i, &p) && p.index != me)
      U.profs[U.nProfs++] = p;
  }
  if (U.nProfs == 1)
    U.picked[0] = 1;
  tween_set(&U.openA, 0.0f);
  tween_to(&U.openA, 1.0f, 0.22f, EASE_OUT);
  app_overlay = &uiOverlay;
}

int party_ui_open(void) {
  return U.mode != PU_NONE && app_overlay == &uiOverlay;
}
