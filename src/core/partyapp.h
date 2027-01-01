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

/* CUSTOM_FORK: Family Recommendations, Quick Messages & Live Activity Hub structs */
typedef struct {
  char id[64];
  int fromProfileId;
  char fromName[64];
  char fromAvatar[400];
  char imdb[32];
  char type[16];
  char title[160];
  char year[16];
  char poster[360];
  char backdrop[360];
  char tag[48];
  int seen;
} FamilyRec;

typedef struct {
  char id[64];
  int fromProfileId;
  char fromName[64];
  char fromAvatar[400];
  char text[160];
  char effect[24]; /* "love", "movie", "nudge", "greeting" */
  long long createdAt;
  int read;
} FamilyMessage;

typedef struct {
  int profileId;
  char name[64];
  char state[16]; /* "watching", "menu", "offline" */
  char title[128];
  char ep[28];
  int agoSec;
} FamilyActivity;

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

/* CUSTOM_FORK: Family invite, quick messages, activity hub & recommendations helpers */
void partyapp_invite_profile(int targetProfileId);
void partyapp_invite_all(void);
void partyapp_dismiss_invite(const char *code);
int partyapp_unseen_recs(void);
unsigned partyapp_recs_version(void);
void partyapp_clear_unseen_recs(void);
void partyapp_mark_recs_seen(void);
void partyapp_mark_recs_seen_ids(const char *const *ids, int n);
void partyapp_remove_rec_by_id(const char *recId);
void partyapp_remove_rec_by_imdb(const char *imdb);
int partyapp_is_recommended(const char *imdb);
void partyapp_reorder_recs(const char *const *ids, int n);
int partyapp_get_recs(FamilyRec *out, int max);
unsigned partyapp_recs_list_version(void);
void partyapp_send_message(const int *toPids, int nTo, const char *text, const char *effect);
int partyapp_unread_msgs(void);
int partyapp_get_unread_msgs(FamilyMessage *out, int max);
long long partyapp_server_now_sec(void);
void partyapp_mark_msg_read(const char *msgId, int all);
void partyapp_mark_msgs_read_ids(const char *const *ids, int n, const char *newestId);
void partyapp_send_reaction(const char *kind);
int partyapp_get_activities(FamilyActivity *out, int max);
int partyapp_activity_for(int profileId, FamilyActivity *out);
void partyapp_refresh_inbox_now(void);

int partyapp_active(void);
int partyapp_info(PartyInfo *out);
unsigned partyapp_serial(void);

void partyapp_tick(void);
void partyapp_stop(void);
#endif
