// SPDX-License-Identifier: GPL-3.0-or-later
#include "dash_core.h"
#include <string.h>
#include <stdio.h>

// ---- activity log ------------------------------------------------------------------

void act_init(act_log_t *a)
{
    memset(a, 0, sizeof(*a));
}

// Add a new (open) entry; the oldest one falls off when the list is full.
static void act_push(act_log_t *a, const char *who, uint32_t start_ms)
{
    if (a->n == ACT_N) {
        memmove(&a->e[0], &a->e[1], (ACT_N - 1) * sizeof(a->e[0]));
        a->n--;
    }
    act_entry_t *e = &a->e[a->n++];
    snprintf(e->who, sizeof(e->who), "%s", who);
    e->start_ms = start_ms;
    e->end_ms = 0;
}

// The open entry of a source, or -1 (it can be gone if the list wrapped).
static int act_find_open(const act_log_t *a, const char *who, uint32_t start_ms)
{
    for (int i = a->n - 1; i >= 0; i--)
        if (a->e[i].end_ms == 0 && a->e[i].start_ms == start_ms &&
            strncmp(a->e[i].who, who, sizeof(a->e[i].who) - 1) == 0)
            return i;
    return -1;
}

void act_seen(act_log_t *a, const char *who, uint32_t now_ms)
{
    int free_slot = -1;
    for (int i = 0; i < ACT_SRC; i++) {
        if (!a->src[i].used) {
            if (free_slot < 0)
                free_slot = i;
            continue;
        }
        if (strncmp(a->src[i].who, who, sizeof(a->src[i].who) - 1) == 0) {
            a->src[i].last_ms = now_ms;
            return;
        }
    }
    if (free_slot < 0)
        return;  // more sources than we follow: ignore the extra
    a->src[free_slot].used = true;
    snprintf(a->src[free_slot].who, sizeof(a->src[free_slot].who), "%s", who);
    a->src[free_slot].start_ms = a->src[free_slot].last_ms = now_ms;
    act_push(a, who, now_ms);
    a->seq++;
}

void act_poll_end(act_log_t *a, uint32_t now_ms)
{
    for (int i = 0; i < ACT_SRC; i++) {
        if (!a->src[i].used || now_ms - a->src[i].last_ms < ACT_GAP_MS)
            continue;
        uint32_t start = a->src[i].start_ms, end = a->src[i].last_ms;
        int k = act_find_open(a, a->src[i].who, start);
        if (k >= 0) {
            if (end - start < ACT_MIN_MS) {
                memmove(&a->e[k], &a->e[k + 1], (a->n - k - 1) * sizeof(a->e[0]));
                a->n--;
            } else {
                a->e[k].end_ms = end ? end : 1;  // 0 would read as "still keyed"
            }
            a->seq++;
        }
        a->src[i].used = false;
    }
}

int act_get(const act_log_t *a, act_entry_t *out, int max)
{
    int n = 0;
    for (int i = a->n - 1; i >= 0 && n < max; i--)
        out[n++] = a->e[i];
    return n;
}

// ---- DTMF log -------------------------------------------------------------------------

void dlog_init(dlog_t *d)
{
    memset(d, 0, sizeof(*d));
}

int dlog_add(dlog_t *d, uint32_t ms, int src, const char *digits)
{
    int slot = d->head;
    dlog_entry_t *e = &d->e[slot];
    memset(e, 0, sizeof(*e));
    e->ms = ms;
    e->src = (uint8_t)src;
    snprintf(e->digits, sizeof(e->digits), "%s", digits);
    d->head = (d->head + 1) % DLOG_N;
    if (d->n < DLOG_N)
        d->n++;
    d->seq++;
    return slot;
}

void dlog_result(dlog_t *d, int slot, bool ok, const char *result)
{
    if (slot < 0 || slot >= DLOG_N)
        return;
    d->e[slot].ok = ok;
    snprintf(d->e[slot].result, sizeof(d->e[slot].result), "%s", result);
    d->seq++;
}

void dlog_mask(dlog_t *d, int slot, int keep)
{
    if (slot < 0 || slot >= DLOG_N)
        return;
    char *p = d->e[slot].digits;
    for (int i = keep < 0 ? 0 : keep; p[i]; i++)
        p[i] = 'x';
    d->seq++;
}

int dlog_get(const dlog_t *d, dlog_entry_t *out, int max)
{
    int n = 0;
    for (int i = 0; i < d->n && n < max; i++)
        out[n++] = d->e[(d->head - 1 - i + DLOG_N) % DLOG_N];
    return n;
}

// ---- health history -----------------------------------------------------------------

void hl_init(hl_t *h)
{
    memset(h, 0, sizeof(*h));
}

void hl_add(hl_t *h, uint16_t supply_mv, int rssi, uint32_t heap_kb, uint32_t psram_kb, int cpu)
{
    hl_sample_t *s = &h->s[h->head];
    s->supply_mv = supply_mv;
    s->rssi = (int8_t)(rssi < -128 ? -128 : rssi > 127 ? 127 : rssi);
    s->heap_kb = (uint16_t)(heap_kb > 65535 ? 65535 : heap_kb);
    s->psram_kb = (uint16_t)(psram_kb > 65535 ? 65535 : psram_kb);
    s->cpu = (uint8_t)(cpu < 0 ? 0 : cpu > 100 ? 100 : cpu);
    h->head = (h->head + 1) % HL_N;
    if (h->n < HL_N)
        h->n++;
    h->seq++;
}

int hl_get(const hl_t *h, hl_sample_t *out, int max)
{
    int n = 0;
    for (int i = 0; i < h->n && n < max; i++)
        out[n++] = h->s[(h->head - h->n + i + HL_N) % HL_N];
    return n;
}
