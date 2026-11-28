// SPDX-License-Identifier: GPL-3.0-or-later
#include "ctcss.h"
#include <string.h>

void ctcss_init(ctcss_det_t *c, float tone_hz)
{
    memset(c, 0, sizeof(*c));
    c->tone = tone_hz;
    biquad_lowpass(&c->lp1, DSP_FS, 260.0f, 0.54f);
    biquad_lowpass(&c->lp2, DSP_FS, 260.0f, 1.31f);
}

bool ctcss_process(ctcss_det_t *c, const float *x, int n)
{
    if (c->tone <= 0) return false;
    const int W = FRAME_N * CTCSS_WIN_FRAMES;
    memmove(c->buf, c->buf + n, (W - n) * sizeof(float));
    float *dst = c->buf + W - n;
    for (int i = 0; i < n; i++) dst[i] = biquad_run(&c->lp2, biquad_run(&c->lp1, x[i]));
    if (c->frames < CTCSS_WIN_FRAMES) { c->frames++; return false; }

    float p  = goertzel_power(c->buf, W, DSP_FS, c->tone);
    // neighbours ~6% away: adjacent EIA tones are 3-7% apart
    float pl = goertzel_power(c->buf, W, DSP_FS, c->tone * 0.94f);
    float ph = goertzel_power(c->buf, W, DSP_FS, c->tone * 1.06f);
    float total = 0;
    for (int i = 0; i < W; i++) total += c->buf[i] * c->buf[i];
    float tone_e = 2.0f * p / W;
    // tone above ~-45 dBFS, dominant in the sub-audible band, beats neighbours by 10 dB
    bool hit = tone_e > 3e-5f && tone_e > 0.5f * total && p > 10 * pl && p > 10 * ph;
    if (hit) { c->off_count = 0; if (++c->on_count >= 2) c->detected = true; }
    else     { c->on_count = 0;  if (++c->off_count >= 5) c->detected = false; }   // 100 ms drop
    return c->detected;
}
