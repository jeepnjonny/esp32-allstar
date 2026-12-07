// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <stdbool.h>
#include <stdint.h>
#include "dsp.h"

// CW sender. The text is compiled to a list of keyed/unkeyed runs (in dot
// units) at start, then played out sample by sample with soft keying.
#define CW_MAX_RUNS 700          // fits a 63-character message of digits
typedef struct {
    int8_t runs[CW_MAX_RUNS];   // >0 key down for n dots, <0 key up
    int    nruns, idx;
    int    samples_left;
    int    dot_samples;
    tone_t tone;
    bool   active;
} cw_t;

void cw_start(cw_t *c, const char *text, int wpm, float pitch, float amp);
bool cw_active(const cw_t *c);
void cw_mix(cw_t *c, float *out, int n);   // adds into out
int  cw_duration_ms(const cw_t *c);
