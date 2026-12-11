// SPDX-License-Identifier: GPL-3.0-or-later
// Goertzel DTMF decoder with twist, relative-peak and energy checks.
#include "dtmf.h"
#include "dsp.h"
#include <string.h>

static const float rows[4] = { 697, 770, 852, 941 };
static const float cols[4] = { 1209, 1336, 1477, 1633 };
static const char keys[4][4] = {
    { '1', '2', '3', 'A' }, { '4', '5', '6', 'B' }, { '7', '8', '9', 'C' }, { '*', '0', '#', 'D' }
};

void dtmf_init(dtmf_det_t *d)
{
    memset(d, 0, sizeof(*d));
}

static char detect(const float *x, int n)
{
    float r[4], c[4], total = 0;
    for (int i = 0; i < n; i++)
        total += x[i] * x[i];
    if (total < 1e-4f * n)
        return 0;  // below ~-40 dBFS
    int ri = 0, ci = 0;
    for (int i = 0; i < 4; i++) {
        r[i] = goertzel_power(x, n, DSP_FS, rows[i]);
        c[i] = goertzel_power(x, n, DSP_FS, cols[i]);
        if (r[i] > r[ri])
            ri = i;
        if (c[i] > c[ci])
            ci = i;
    }
    // twist: column (high group) may be up to 8 dB above or 4 dB below row
    if (c[ci] > r[ri] * 6.3f || c[ci] < r[ri] * 0.4f)
        return 0;
    // each peak at least 8 dB over the other tones in its group
    for (int i = 0; i < 4; i++) {
        if (i != ri && r[i] * 6.3f > r[ri])
            return 0;
        if (i != ci && c[i] * 6.3f > c[ci])
            return 0;
    }
    // The two tones must hold most of the block energy (rejects voice).
    // Goertzel power of a sine of amplitude A over n samples is (A*n/2)^2,
    // block energy is A^2*n/2, so tone energy = 2*P/n.
    float tone_e = 2.0f * (r[ri] + c[ci]) / n;
    if (tone_e < 0.6f * total)
        return 0;
    return keys[ri][ci];
}

char dtmf_process(dtmf_det_t *d, const float *x, int n, bool *tone_present)
{
    char k = detect(x, n);
    if (tone_present)
        *tone_present = (k != 0) || (d->latched != 0);
    if (k) {
        d->misses = 0;
        if (k == d->cur)
            d->hits++;
        else {
            d->cur = k;
            d->hits = 1;
        }
        if (d->hits >= 2 && d->latched != k) {  // 40 ms on
            d->latched = k;
            return k;
        }
    } else {
        d->cur = 0;
        d->hits = 0;
        if (++d->misses >= 2)
            d->latched = 0;  // 40 ms off
    }
    return 0;
}
