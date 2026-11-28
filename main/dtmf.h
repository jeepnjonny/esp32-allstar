// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <stdbool.h>

typedef struct {
    char cur;       // candidate digit in the last frame (0 = none)
    int  hits;      // consecutive frames with cur
    int  misses;    // consecutive frames without a tone
    char latched;   // digit currently held (reported once)
} dtmf_det_t;

void dtmf_init(dtmf_det_t *d);
// Feed one 20 ms frame (160 samples, 8 kHz, float -1..1).
// Returns a digit once per key press, else 0. *tone_present is true while
// any DTMF-like energy is in the frame (used to mute repeat audio).
char dtmf_process(dtmf_det_t *d, const float *x, int n, bool *tone_present);
