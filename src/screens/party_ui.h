/* CUSTOM_FORK: Apple tvOS Liquid Glass overlays for Watch Party Invites, Short-Code Join, and Family Recommendations */
#ifndef SB_PARTY_UI_H
#define SB_PARTY_UI_H
#include "core/partyapp.h"
#include "core/stremio.h"

void party_ui_show_invite(const PartyInvite *inv);
void party_ui_show_join_code(void);
void party_ui_show_recommend(const Item *it);
int party_ui_open(void);

#endif
