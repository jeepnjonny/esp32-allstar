// SPDX-License-Identifier: GPL-3.0-or-later
#include "dsp.h"
#include <math.h>
#include <string.h>

#ifndef M_PI
#define M_PI 3.14159265358979323846
#endif

static void rbj(biquad_t *f, float b0, float b1, float b2, float a0, float a1, float a2)
{
    f->b0 = b0 / a0;
    f->b1 = b1 / a0;
    f->b2 = b2 / a0;
    f->a1 = a1 / a0;
    f->a2 = a2 / a0;
    f->z1 = f->z2 = 0;
}

void biquad_lowpass(biquad_t *f, float fs, float fc, float q)
{
    float w = 2.0f * (float)M_PI * fc / fs, c = cosf(w), a = sinf(w) / (2.0f * q);
    rbj(f, (1 - c) / 2, 1 - c, (1 - c) / 2, 1 + a, -2 * c, 1 - a);
}

void biquad_highpass(biquad_t *f, float fs, float fc, float q)
{
    float w = 2.0f * (float)M_PI * fc / fs, c = cosf(w), a = sinf(w) / (2.0f * q);
    rbj(f, (1 + c) / 2, -(1 + c), (1 + c) / 2, 1 + a, -2 * c, 1 - a);
}

void biquad_bandpass(biquad_t *f, float fs, float fc, float q)
{
    float w = 2.0f * (float)M_PI * fc / fs, c = cosf(w), a = sinf(w) / (2.0f * q);
    rbj(f, a, 0, -a, 1 + a, -2 * c, 1 - a);
}

void hpf6_init(hpf6_t *h, float fs, float fc)
{
    static const float q[3] = { 0.51763809f, 0.70710678f, 1.93185165f };
    for (int i = 0; i < 3; i++)
        biquad_highpass(&h->s[i], fs, fc, q[i]);
}

void hpf6_run(hpf6_t *h, float *x, int n)
{
    for (int i = 0; i < n; i++) {
        float v = x[i];
        v = biquad_run(&h->s[0], v);
        v = biquad_run(&h->s[1], v);
        x[i] = biquad_run(&h->s[2], v);
    }
}

// One pole at 300 Hz (750 us time constant is close to 212 Hz; ham FM
// radios use 300 Hz-3 kHz shaping, so 300 Hz is the practical corner).
void deemph_init(emph_t *e, float fs)
{
    e->a = expf(-2.0f * (float)M_PI * 300.0f / fs);
    // gain so that |H(1 kHz)| = 1
    float w = 2.0f * (float)M_PI * 1000.0f / fs;
    float re = 1 - e->a * cosf(w), im = e->a * sinf(w);
    e->g = sqrtf(re * re + im * im);
    e->z = 0;
}

void preemph_init(emph_t *e, float fs)
{
    deemph_init(e, fs);
}

void deemph_run(emph_t *e, float *x, int n)
{
    for (int i = 0; i < n; i++) {
        e->z = x[i] * e->g + e->a * e->z;
        x[i] = e->z;
    }
}

void preemph_run(emph_t *e, float *x, int n)
{
    // exact inverse of deemph: y = (x - a*x[-1]) / g
    for (int i = 0; i < n; i++) {
        float v = x[i];
        x[i] = (v - e->a * e->z) / e->g;
        e->z = v;
    }
}

static float rs_h[RS_TAPS];
// Interpolator phases: even and odd taps of rs_h (see interp2_run).
#define RS_PH ((RS_TAPS + 1) / 2)
static float rs_he[RS_PH], rs_ho[RS_PH];

void resamp_init_tables(void)
{
    const int M = RS_TAPS - 1;
    const float fc = 3400.0f / 16000.0f;  // normalized to 16 kHz
    float sum = 0;
    for (int i = 0; i < RS_TAPS; i++) {
        float k = i - M / 2.0f;
        float s = (k == 0) ? 2 * fc : sinf(2 * (float)M_PI * fc * k) / ((float)M_PI * k);
        float w = 0.42f - 0.5f * cosf(2 * (float)M_PI * i / M) + 0.08f * cosf(4 * (float)M_PI * i / M);
        rs_h[i] = s * w;
        sum += rs_h[i];
    }
    for (int i = 0; i < RS_TAPS; i++)
        rs_h[i] /= sum;
    for (int i = 0; i < RS_PH; i++) {
        rs_he[i] = 2.0f * rs_h[2 * i];  // x2: zero-stuffing halves the gain
        rs_ho[i] = 2 * i + 1 < RS_TAPS ? 2.0f * rs_h[2 * i + 1] : 0;
    }
}

static inline float rs_push(resamp_t *r, float v)
{
    // double-length history avoids modulo in the dot product
    r->hist[r->pos] = r->hist[r->pos + RS_TAPS] = v;
    if (++r->pos >= RS_TAPS)
        r->pos = 0;
    const float *h = &r->hist[r->pos];
    float acc = 0;
    for (int i = 0; i < RS_TAPS; i++)
        acc += rs_h[i] * h[i];
    return acc;
}

// add a sample to the history without computing an output
static inline void rs_store(resamp_t *r, float v)
{
    r->hist[r->pos] = r->hist[r->pos + RS_TAPS] = v;
    if (++r->pos >= RS_TAPS)
        r->pos = 0;
}

void decim2_run(resamp_t *r, const float *in, float *out, int n_out)
{
    // 2:1 decimation keeps every second filter output, so the other half
    // is never computed: the first sample of each pair is only stored.
    for (int i = 0; i < n_out; i++) {
        rs_store(r, in[2 * i]);
        out[i] = rs_push(r, in[2 * i + 1]);
    }
}

// 1:2 interpolation, polyphase form. Upsampling by zero-stuffing and
// filtering wastes half the work multiplying zeros: an even output only
// meets the even taps, an odd output only the odd taps, so each output is
// a 24-tap dot product over the 8 kHz input history instead of 47 taps.
void interp2_run(resamp_t *r, const float *in, float *out, int n_in)
{
    for (int i = 0; i < n_in; i++) {
        r->hist[r->pos] = r->hist[r->pos + RS_PH] = in[i];
        if (++r->pos >= RS_PH)
            r->pos = 0;
        const float *h = &r->hist[r->pos];  // oldest .. newest
        float e = 0, o = 0;
        for (int k = 0; k < RS_PH; k++) {
            float x = h[RS_PH - 1 - k];  // newest first
            e += rs_he[k] * x;
            o += rs_ho[k] * x;
        }
        out[2 * i] = e;
        out[2 * i + 1] = o;
    }
}

float goertzel_power(const float *x, int n, float fs, float freq)
{
    float coeff = 2.0f * cosf(2.0f * (float)M_PI * freq / fs);
    float s1 = 0, s2 = 0;
    for (int i = 0; i < n; i++) {
        float s = x[i] + coeff * s1 - s2;
        s2 = s1;
        s1 = s;
    }
    return s1 * s1 + s2 * s2 - coeff * s1 * s2;
}

void tone_set(tone_t *t, float fs, float f1, float f2, float amp)
{
    t->inc = 2.0f * (float)M_PI * f1 / fs;
    t->inc2 = 2.0f * (float)M_PI * f2 / fs;
    t->amp = amp;
    t->env_step = 1.0f / (0.005f * fs);  // 5 ms ramps
}

void tone_key(tone_t *t, bool on)
{
    t->on = on;
}

void tone_mix(tone_t *t, float *out, int n)
{
    for (int i = 0; i < n; i++) {
        if (t->on) {
            if (t->env < 1)
                t->env += t->env_step;
        } else if (t->env > 0)
            t->env -= t->env_step;
        if (t->env <= 0) {
            t->env = 0;
            continue;
        }
        float e = t->env > 1 ? 1 : t->env;
        float v = sinf(t->phase);
        if (t->inc2 > 0)
            v = 0.5f * (v + sinf(t->phase2));
        out[i] += t->amp * e * v;
        t->phase += t->inc;
        if (t->phase > 2 * (float)M_PI)
            t->phase -= 2 * (float)M_PI;
        t->phase2 += t->inc2;
        if (t->phase2 > 2 * (float)M_PI)
            t->phase2 -= 2 * (float)M_PI;
    }
}

void vox_init(vox_t *v, float thresh_dbfs, int hang_ms)
{
    memset(v, 0, sizeof(*v));
    v->thresh = powf(10.0f, thresh_dbfs / 20.0f);
    v->attack = 0.05f;
    v->release = 0.002f;
    v->hang_ms = hang_ms;
}

bool vox_run(vox_t *v, const float *x, int n)
{
    for (int i = 0; i < n; i++) {
        float a = fabsf(x[i]);
        v->env += (a > v->env ? v->attack : v->release) * (a - v->env);
    }
    if (v->env > v->thresh)
        v->hang_left = v->hang_ms;
    else if (v->hang_left > 0)
        v->hang_left -= n * 1000 / DSP_FS;
    return v->hang_left > 0;
}

float block_dbfs(const float *x, int n)
{
    float acc = 0;
    for (int i = 0; i < n; i++)
        acc += x[i] * x[i];
    acc /= n;
    return acc > 1e-10f ? 10.0f * log10f(acc) : -100.0f;
}

void soft_limit(float *x, int n)
{
    for (int i = 0; i < n; i++) {
        float v = x[i];
        if (v > 0.7f)
            v = 0.7f + 0.3f * tanhf((v - 0.7f) / 0.3f);
        else if (v < -0.7f)
            v = -0.7f + 0.3f * tanhf((v + 0.7f) / 0.3f);
        x[i] = v;
    }
}
