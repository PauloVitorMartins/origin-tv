/* CUSTOM_FORK: Mandatory Per-Profile Trakt Onboarding Overlay (Apple tvOS Liquid Glass + QR Codes) */
#ifndef SB_TRAKT_GATE_H
#define SB_TRAKT_GATE_H

void trakt_gate_open(void);
void trakt_gate_close(void);
int trakt_gate_is_open(void);
void trakt_gate_reset_for_profile(void);
void trakt_gate_maybe_open(void);

#endif
