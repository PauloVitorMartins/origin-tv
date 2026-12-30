/* CUSTOM_FORK: CinePaulo Native Watch Party (Cloudflare D1, zero Nuvio keys) + Live Family Invites & Inbox */
#ifndef SB_PARTYAPP_H
#define SB_PARTYAPP_H
#include "core/party.h"

typedef struct {
  char code[16];
  int fromProfileId;
  char fromName[64];
  char fromAvatar[400];
  PartyMedia media;
  long long posMs;
  int paused;
  int memberCount;
} PartyInvite;

int partyapp_enabled(void);
const char *partyapp_unavailable(void);

enum { PARTYAPP_NO_KEYS = 100 };
typedef void (*PartyAppCb)(int err, void *ud);
double partyapp_start(const char *key);
void partyapp_result(int err, void *ud);
void partyapp_join(const char *text, PartyAppCb cb, void *ud);
void partyapp_create(PartyAppCb cb, void *ud);
void partyapp_leave(void);
void partyapp_end(void);
void partyapp_set_host_only(int on);
void partyapp_catch_up(void);
int partyapp_user_seek(double sec);
void partyapp_remove(const char *memberId);
const char *partyapp_error_text(int err);

/* CUSTOM_FORK: Family invite & unified inbox helpers */
void partyapp_invite_profile(int targetProfileId);
void partyapp_invite_all(void);
void partyapp_dismiss_invite(const char *code);
int partyapp_unseen_recs(void);
unsigned partyapp_recs_version(void);
void partyapp_clear_unseen_recs(void);

int partyapp_active(void);
int partyapp_info(PartyInfo *out);
unsigned partyapp_serial(void);

void partyapp_tick(void);
void partyapp_stop(void);
#endif
