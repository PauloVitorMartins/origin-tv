/* CUSTOM_FORK: Private Cloudflare Worker Cloud Sync for Stremio profiles, custom avatars, Trakt keys, and themes */
#ifndef SB_CLOUDSYNC_H
#define SB_CLOUDSYNC_H

void cloudsync_init(void);
void cloudsync_tick(void);
void cloudsync_pull_now(int manual);
void cloudsync_push_profile_now(int profileId);
void cloudsync_before_profile_switch(int oldId);
void cloudsync_after_profile_switch(int newId);

/* Pair or configure with "https://your-worker.workers.dev#CODE_OR_TOKEN" or plain URL + code */
void cloudsync_configure(const char *input, void (*done)(int ok, const char *msg));
void cloudsync_disconnect(void);
int cloudsync_connected(void);
const char *cloudsync_status_text(void);
int cloudsync_save_trakt_app(const char *client_id, const char *client_secret);

#endif
