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
    if (c->tone <= 0)
        return false;
    const int W = FRAME_N / CTCSS_DECIM * CTCSS_WIN_FRAMES, nd = n / CTCSS_DECIM;
    memmove(c->buf, c->buf + nd, (W - nd) * sizeof(float));
    float *dst = c->buf + W - nd;
    // The low-pass runs on every sample (it is also the anti-alias filter:
    // voice at 1.9 kHz, which would fold onto 100 Hz, is ~70 dB down).
    for (int i = 0; i < n; i++) {
        float v = biquad_run(&c->lp2, biquad_run(&c->lp1, x[i]));
        if (i % CTCSS_DECIM == CTCSS_DECIM - 1)
            dst[i / CTCSS_DECIM] = v;
    }
    if (c->frames < CTCSS_WIN_FRAMES) {
        c->frames++;
        return false;
    }

    float p = goertzel_power(c->buf, W, CTCSS_FS, c->tone);
    // neighbours ~6% away: adjacent EIA tones are 3-7% apart
    float pl = goertzel_power(c->buf, W, CTCSS_FS, c->tone * 0.94f);
    float ph = goertzel_power(c->buf, W, CTCSS_FS, c->tone * 1.06f);
    float total = 0;
    for (int i = 0; i < W; i++)
        total += c->buf[i] * c->buf[i];
    float tone_e = 2.0f * p / W;
    // tone above ~-45 dBFS, dominant in the sub-audible band, beats neighbours by 10 dB
    bool hit = tone_e > 3e-5f && tone_e > 0.5f * total && p > 10 * pl && p > 10 * ph;
    if (hit) {
        c->off_count = 0;
        if (++c->on_count >= 2)
            c->detected = true;
    } else {
        c->on_count = 0;
        if (++c->off_count >= 5)
            c->detected = false;
    }  // 100 ms drop
    return c->detected;
}
