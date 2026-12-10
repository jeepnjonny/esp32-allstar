// SPDX-License-Identifier: GPL-3.0-or-later
// Control operator state and telemetry, the way app_rpt keeps them:
// switches set by DTMF commands (cop functions) that last until the node
// restarts, the telemetry mode (telemdefault), and the "last" values that
// status commands report. Any task may read these; the command task writes
// most of them.
#pragma once
#include <stdbool.h>
#include <stdint.h>

enum { TELEM_OFF = 0, TELEM_ON = 1, TELEM_TIMED = 2 };

typedef struct {
    volatile bool tx_disabled;    // cop,3: no transmit, no linking, no incoming links
    volatile bool tot_disabled;   // cop,8: RX timeout timer off
    volatile bool link_disabled;  // cop,12: linking commands refused
    volatile bool user_disabled;  // cop,18: ID/time/version commands refused
    volatile bool alt_hang;       // cop,19: alternate hang time
    volatile bool sched_off;      // cop,16: scheduler stopped (cop,15 starts it again)
    volatile bool no_incoming;    // cop,49: refuse incoming links
    volatile bool lat_enabled;    // cop,45/46: link activity timer (starts from the setting)
    volatile int  telem;          // TELEM_*: starts from the setting, cop,33/34/35 change it
} ctl_t;

extern ctl_t g_ctl;

void control_init(void);
// Telemetry: link announcements, status replies and command acknowledgements.
// IDs, courtesy tones and the time-out messages are not telemetry.
bool telem_allowed(void);
void telem_command_ran(void);              // timed mode: telemetry for the next 2 minutes
void telem_send(const char *text);         // in CW, if allowed (long text goes in parts)
void telem_send_always(const char *text);  // the same, whatever the telemetry mode (the scheduler)
// Telemetry with a voice form (voice_phrase.h): spoken when announcements
// are set to voice and the word pack is loaded, else cw_text in CW.
// phrase NULL: the CW text spelled out (app_rpt ARB_ALPHA); "": CW only.
void telem_say(const char *cw_text, const char *phrase);
bool telem_voice_on(void);                 // voice announcements are in use
// app_rpt COMPLETE: CW "R", or in voice mode app_rpt's functcomplete tones
void telem_complete(void);

// Values the status commands report.
void control_set_last_link(const char *node);   // last node a link command named
void control_get_last_link(char *out, int cap);
void control_set_last_keyed(const char *node);  // a linked node started talking (audio task)
void control_get_last_keyed(char *out, int cap);
void control_set_last_user(const char *id);     // DTMF login
void control_get_last_user(char *out, int cap);

// Link activity timer (lnkactenable / lnkacttime / lnkactmacro): after a link
// connects or drops, if no local user keys up for lnkact_s, run the macro.
void control_link_changed(void);           // a link came up or went down
void control_local_keyup(void);            // radio RX started (audio task)
void control_tick(void);                   // every 500 ms or so (link manager task)
// seconds until the timer runs the macro, or -1 when it isn't running
int  control_lat_left_s(void);
