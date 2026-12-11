// SPDX-License-Identifier: GPL-3.0-or-later
#include "cw.h"
#include <string.h>
#include <ctype.h>

static const char *morse(char ch)
{
    static const char *az[26] = { ".-",   "-...", "-.-.", "-..",  ".",   "..-.", "--.",  "....", "..",
                                  ".---", "-.-",  ".-..", "--",   "-.",  "---",  ".--.", "--.-", ".-.",
                                  "...",  "-",    "..-",  "...-", ".--", "-..-", "-.--", "--.." };
    static const char *d09[10] = { "-----", ".----", "..---", "...--", "....-",
                                   ".....", "-....", "--...", "---..", "----." };
    ch = toupper((unsigned char)ch);
    if (ch >= 'A' && ch <= 'Z')
        return az[ch - 'A'];
    if (ch >= '0' && ch <= '9')
        return d09[ch - '0'];
    switch (ch) {
    case '/':
        return "-..-.";
    case '.':
        return ".-.-.-";
    case '?':
        return "..--..";
    case '-':
        return "-....-";
    case '=':
        return "-...-";
    default:
        return NULL;
    }
}

static void add(cw_t *c, int v)
{
    if (c->nruns > 0 && ((c->runs[c->nruns - 1] < 0) == (v < 0)) && v < 0) {
        c->runs[c->nruns - 1] += v;  // merge gaps
        return;
    }
    if (c->nruns < CW_MAX_RUNS)
        c->runs[c->nruns++] = (int8_t)v;
}

void cw_start(cw_t *c, const char *text, int wpm, float pitch, float amp)
{
    memset(c, 0, sizeof(*c));
    if (wpm < 5)
        wpm = 5;
    if (wpm > 40)
        wpm = 40;
    c->dot_samples = DSP_FS * 6 / (5 * wpm);  // PARIS: dot = 1.2 s / wpm
    tone_set(&c->tone, DSP_FS, pitch, 0, amp);
    for (const char *p = text; *p; p++) {
        if (*p == ' ') {
            add(c, -4);
            continue;
        }  // 3 already after char + 4 = 7
        const char *m = morse(*p);
        if (!m)
            continue;
        for (const char *e = m; *e; e++) {
            add(c, *e == '-' ? 3 : 1);
            add(c, -1);
        }
        add(c, -2);  // char gap = 3
    }
    c->active = c->nruns > 0;
    c->idx = -1;
}

bool cw_active(const cw_t *c)
{
    return c->active || c->tone.env > 0;
}

int cw_duration_ms(const cw_t *c)
{
    int dots = 0;
    for (int i = 0; i < c->nruns; i++)
        dots += c->runs[i] < 0 ? -c->runs[i] : c->runs[i];
    return dots * c->dot_samples * 1000 / DSP_FS;
}

void cw_mix(cw_t *c, float *out, int n)
{
    int i = 0;
    while (i < n) {
        if (c->active && c->samples_left <= 0) {
            if (++c->idx >= c->nruns) {
                c->active = false;
            } else {
                int r = c->runs[c->idx];
                c->samples_left = (r < 0 ? -r : r) * c->dot_samples;
                tone_key(&c->tone, r > 0);
            }
        }
        if (!c->active)
            tone_key(&c->tone, false);
        int chunk = n - i;
        if (c->active && c->samples_left < chunk)
            chunk = c->samples_left;
        tone_mix(&c->tone, out + i, chunk);
        c->samples_left -= chunk;
        i += chunk;
    }
}
