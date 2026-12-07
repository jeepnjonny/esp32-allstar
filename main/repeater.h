// SPDX-License-Identifier: GPL-3.0-or-later
// Repeater controller logic, run once per 20 ms frame from the audio task:
// local repeat, hang timer, courtesy tones, CW ID, RX timeout.
#pragma once
#include <stdbool.h>
#include <stdint.h>
#include "config.h"          // cfg_ct_seg_t

typedef struct {
    bool rx_active;    // local carrier (COS/VOX/CTCSS as configured)
    bool mic_ptt;      // speaker mic keyed
    bool net_rx;       // audio from any link this frame
} rpt_in_t;

typedef struct {
    bool ptt;          // key the radio
    bool repeat_rx;    // route radio RX to radio TX
    bool rx_valid;     // radio RX is valid (not timed out) for links/speaker
    bool timed_out;
    bool ctcss_mute;   // an ID set to go without CTCSS is the only thing on the air
} rpt_out_t;

void repeater_init(void);
void repeater_reload(void);                         // after config change
void repeater_frame(const rpt_in_t *in, rpt_out_t *out, float *tx_tones);  // tones added into tx_tones
#define REPEATER_CW_MAX 64                          // longest CW message, with its NUL
void repeater_send_cw(const char *text);            // queue a CW message (thread-safe)
// Queue telemetry: like repeater_send_cw, but held while someone talks when
// holdofftelem is on, and sent quieter (telem_duck_db) when it does go over
// a talker. Use telem_send(), which checks the telemetry mode first.
void repeater_send_telem(const char *text);
// Queue a voice message (8 kHz mu-law, heap_caps_malloc'd): the repeater
// frees it when played. telem: held and ducked like telemetry.
void repeater_send_voice(uint8_t *ulaw, int len, bool telem);
void repeater_force_id(void);
// courtesy tone test: plays segs (CFG_CT_SEGS) on the front-panel speaker only
void repeater_preview_ct(const cfg_ct_seg_t *segs);   // any task
void repeater_preview_mix(float *spk);                // audio task, adds into spk
void repeater_preview_voice(uint8_t *ulaw, int len);  // front-panel speaker only; takes ownership
