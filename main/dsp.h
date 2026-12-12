// SPDX-License-Identifier: GPL-3.0-or-later
// Small, allocation-free DSP blocks. Portable C (host-testable).
#pragma once
#include <stdint.h>
#include <stdbool.h>
#include <math.h>

#define DSP_FS       8000   // processing rate
#define DSP_FS_CODEC 16000  // I2S rate
#define FRAME_N      160    // 20 ms at 8 kHz

typedef struct {
    float b0, b1, b2, a1, a2, z1, z2;
} biquad_t;

void biquad_lowpass(biquad_t *f, float fs, float fc, float q);
void biquad_highpass(biquad_t *f, float fs, float fc, float q);
void biquad_bandpass(biquad_t *f, float fs, float fc, float q);
static inline float biquad_run(biquad_t *f, float x)
{
    float y = f->b0 * x + f->z1;
    f->z1 = f->b1 * x - f->a1 * y + f->z2;
    f->z2 = f->b2 * x - f->a2 * y;
    return y;
}

// 6th-order Butterworth high-pass (3 biquads): strips CTCSS.
typedef struct {
    biquad_t s[3];
} hpf6_t;
void hpf6_init(hpf6_t *h, float fs, float fc);
void hpf6_run(hpf6_t *h, float *x, int n);

// First-order emphasis (6 dB/oct). De-emphasis is a one-pole low-pass,
// pre-emphasis its inverse, both normalized to unity at 1 kHz.
typedef struct {
    float a, g, z;
} emph_t;
void deemph_init(emph_t *e, float fs);
void preemph_init(emph_t *e, float fs);
void deemph_run(emph_t *e, float *x, int n);
void preemph_run(emph_t *e, float *x, int n);

// 2:1 decimator / 1:2 interpolator (windowed-sinc FIR, 3.4 kHz cutoff).
#define RS_TAPS 47
typedef struct {
    float hist[RS_TAPS * 2];
    int pos;
} resamp_t;
void resamp_init_tables(void);
void decim2_run(resamp_t *r, const float *in16k, float *out8k, int n_out);
void interp2_run(resamp_t *r, const float *in8k, float *out16k, int n_in);

// Goertzel power of one frequency over a block.
float goertzel_power(const float *x, int n, float fs, float freq);

// Phase-accumulator sine with soft attack/release (no key clicks).
typedef struct {
    float phase, inc, phase2, inc2, amp, env, env_step;
    bool on;
} tone_t;
void tone_set(tone_t *t, float fs, float f1, float f2, float amp);
void tone_key(tone_t *t, bool on);
void tone_mix(tone_t *t, float *out, int n);  // adds into out

// VOX: envelope follower with hang time.
typedef struct {
    float env, attack, release;
    float thresh;
    int hang_ms, hang_left;
} vox_t;
void vox_init(vox_t *v, float thresh_dbfs, int hang_ms);
bool vox_run(vox_t *v, const float *x, int n);

// RMS level of a block in dBFS (for meters).
float block_dbfs(const float *x, int n);

// Soft limiter (tanh-like) applied in place.
void soft_limit(float *x, int n);

static inline float db_to_lin(float db)
{
    return powf(10.0f, db / 20.0f);
}
