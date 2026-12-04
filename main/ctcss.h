// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <stdbool.h>
#include "dsp.h"

// Firmware CTCSS decoder: 260 Hz low-pass, keep every 4th sample (2 kHz:
// CTCSS tones top out at 254 Hz), then Goertzel on the set tone and its
// neighbours over a 200 ms sliding window updated every 20 ms. Working at
// 2 kHz makes the window and the Goertzel loops 4x smaller.
#define CTCSS_WIN_FRAMES 10
#define CTCSS_DECIM      4
#define CTCSS_FS         (DSP_FS / CTCSS_DECIM)
typedef struct {
    float tone;
    biquad_t lp1, lp2;
    float buf[FRAME_N / CTCSS_DECIM * CTCSS_WIN_FRAMES];
    int frames;
    int on_count, off_count;
    bool detected;
} ctcss_det_t;

void ctcss_init(ctcss_det_t *c, float tone_hz);
bool ctcss_process(ctcss_det_t *c, const float *x, int n);
