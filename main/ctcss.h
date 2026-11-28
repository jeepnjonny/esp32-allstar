// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <stdbool.h>
#include "dsp.h"

// Firmware CTCSS decoder: 250 Hz low-pass, then Goertzel on the set tone
// and its neighbours over a 200 ms sliding window updated every 20 ms.
#define CTCSS_WIN_FRAMES 10
typedef struct {
    float tone;
    biquad_t lp1, lp2;
    float buf[FRAME_N * CTCSS_WIN_FRAMES];
    int frames;
    int on_count, off_count;
    bool detected;
} ctcss_det_t;

void ctcss_init(ctcss_det_t *c, float tone_hz);
bool ctcss_process(ctcss_det_t *c, const float *x, int n);
