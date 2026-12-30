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

enum { PU_NONE = 0, PU_INVITE = 1, PU_CODE = 2, PU_RECOMMEND = 3 };

static const char *const REC_TAGS[] = { "", "A sua cara", "Clássico", "Para ver juntos", "Obra-prima" };
#define REC_TAG_N 5

static struct {
  int mode;
  int idx;
  int busy;
  Tween openA;

  /* PU_INVITE */
  PartyInvite inv;

  /* PU_CODE */
  char codeBuf[16];
  Osk osk;

  /* PU_RECOMMEND */
  Item recItem;
  NvProfile profs[SP_MAX];
  int nProfs;
  unsigned char picked[SP_MAX];
  int tagIdx;
  int recZone; /* 0 = profile avatars, 1 = quick tag chips, 2 = Send button */
} U;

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
  return 0;
}

static void ui_tick(float dt) {
  if (U.mode == PU_NONE)
    return;
  tween_tick(&U.openA, dt);
  if (U.mode == PU_CODE && osk_system() && nkb_lost()) {
    if (U.codeBuf[0])
      submit_code();
    else
      close_ui();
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
    gfx_shadow(mx, my + 20.0f, mw, mh, 28.0f, 68.0f, BLACK_A(215));
    lglass_shell(mx, my, mw, mh, 28.0f, RGBA(14, 15, 22, 246), 1.0f);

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
    float mw = 840.0f;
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
    text_draw(U.codeBuf[0] ? U.codeBuf : T("e.g. CP-4821 or 4821"), fx + 22.0f, fy + 16.0f, 26, 700,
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
  }
}

static Screen uiOverlay = { NULL, NULL, ui_key, ui_tick, ui_draw, NULL, NULL, NULL };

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
