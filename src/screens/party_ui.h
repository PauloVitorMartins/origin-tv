/* CUSTOM_FORK: Apple tvOS Liquid Glass overlays for Watch Party, Recommendations, Quick Messages & Player HUD */
#ifndef SB_PARTY_UI_H
#define SB_PARTY_UI_H
#include "core/partyapp.h"
#include "core/stremio.h"

void party_ui_show_invite(const PartyInvite *inv);
void party_ui_show_join_code(void);
void party_ui_show_recommend(const Item *it);
void party_ui_show_rec_alert(const FamilyRec *latest, int unseenCount);
void party_ui_show_menu_msg(const FamilyMessage *msgs, int nMsgs, int unreadTotal, const char *newestId);
void party_ui_show_player_msg(const FamilyMessage *msg);
void party_ui_show_msg_hub(void);
void party_ui_show_send_msg(int preselectProfileId);
void party_ui_show_reaction(const char *fromName, const char *kind);
void party_ui_reset_for_profile(void);
void party_ui_tick_hud(float dt);
void party_ui_draw_hud(void);
int party_ui_open(void);

#endif
