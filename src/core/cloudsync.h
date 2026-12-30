/* CUSTOM_FORK: Private Cloudflare Worker Cloud Sync for Stremio profiles, custom avatars, Trakt keys, and themes */
#ifndef SB_CLOUDSYNC_H
#define SB_CLOUDSYNC_H
#include <stddef.h>

void cloudsync_init(void);
void cloudsync_tick(void);
void cloudsync_pull_now(int manual);
void cloudsync_push_profile_now(int profileId);
void cloudsync_mark_pref_dirty(void);
void cloudsync_flush_profile_now(void);
void cloudsync_before_profile_switch(int oldId);
void cloudsync_after_profile_switch(int newId);

/* Pair or configure with "https://your-worker.workers.dev#CODE_OR_TOKEN" or plain URL + code */
void cloudsync_configure(const char *input, void (*done)(int ok, const char *msg));
void cloudsync_disconnect(void);
int cloudsync_connected(void);
const char *cloudsync_status_text(void);
void cloudsync_base_url(char *out, size_t cap); /* configured Worker URL or default CinePaulo Worker */
int cloudsync_auth_token(char *out, size_t cap); /* returns 1 + copies device Bearer token when connected */
/* Bidirectional TV -> Cloud Sync profile metadata update (pinPlain == NULL leaves existing PIN untouched) */
void cloudsync_push_profile_meta(int profileId, const char *name, unsigned color, const char *avatar, const char *pinPlain);
int cloudsync_save_trakt_app(const char *client_id, const char *client_secret);

#endif
