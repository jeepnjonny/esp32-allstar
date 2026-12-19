// SPDX-License-Identifier: GPL-3.0-or-later
// CAT radio control through the rear CAT port (3.5 mm jack): reads the radio's
// frequency and mode about once a second and sends frequency, mode, shift,
// tone, power and memory changes from the web page and DTMF commands
// (app_rpt remote base style). Shares the port with the TCP pass-through and
// pauses while a TCP client is connected. Protocols are in cat_proto.c.
#pragma once
#include <stdbool.h>
#include <stdint.h>
#include "radio_profiles.h"

typedef struct {
    bool on;       // a radio profile is chosen
    bool ok;       // the radio answers
    bool paused;   // a TCP client has the serial port
    uint8_t mode;  // cat_mode_t
    uint8_t caps;  // CATCAP_* of the profile
    char label[RP_LABEL_MAX + 1];  // profile name shown in the dashboard
    uint32_t freq_hz;   // 0 = not read yet
    uint8_t tone_mode;  // cat_tone_t, as last set from here (radios aren't asked)
    uint16_t tone;      // tenths of a hertz, as last set from here (0 = not set)
    uint16_t power_w;   // output power setting read from the radio, watts (0 = not read)
    uint8_t tuner;      // antenna tuner read from the radio: 0 not read, 1 off, 2 on, 3 tuning
    char err[48];       // why the last poll or command failed
} cat_status_t;

void cat_start(void);
void cat_get(cat_status_t *s);
// Run one operation (cat_op_t, value as in cat_encode). Returns NULL when
// done, or a short reason it was not.
const char *cat_set(int op, uint32_t val);
// app_rpt's separate TX PL / RX PL switches, mapped onto the radio's tone
// mode: RX PL on = tone squelch, else TX PL on = tone, else off.
const char *cat_set_pl(bool rx, bool on);
// What the radio is on, for a status reply: CW text and voice phrase.
bool cat_status_text(char *cw, int cwcap, char *say, int saycap);

// Settings > Detect radio: probes both jacks at the usual speeds for a few
// seconds and saves the radio, speed and connection it finds. Polls and
// commands wait meanwhile. Returns NULL once started, or why it did not.
typedef struct {
    bool running;
    bool found;
    char msg[160];  // progress while running, then the result
} cat_detect_status_t;
const char *cat_detect_start(void);
void cat_detect_get(cat_detect_status_t *d);
