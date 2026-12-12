// SPDX-License-Identifier: GPL-3.0-or-later
#include "authlimit.h"
#include "node_state.h"
#include "freertos/FreeRTOS.h"

#define SLOTS     8
#define MAX_FAILS 5
#define LOCK_MS   (5 * 60 * 1000)

// A small table of recent offenders. When it is full, the entry seen
// longest ago is reused.
static struct {
    uint32_t ip, seen_ms, lock_until;
    uint8_t fails;
} s_t[SLOTS];
static portMUX_TYPE s_mux = portMUX_INITIALIZER_UNLOCKED;

static int find(uint32_t ip, bool make)
{
    int old = 0;
    for (int i = 0; i < SLOTS; i++) {
        if (s_t[i].ip == ip && s_t[i].seen_ms)
            return i;
        if (s_t[i].seen_ms < s_t[old].seen_ms)
            old = i;
    }
    if (!make)
        return -1;
    s_t[old].ip = ip;
    s_t[old].fails = 0;
    s_t[old].lock_until = 0;
    return old;
}

bool authlimit_blocked(uint32_t ip)
{
    portENTER_CRITICAL(&s_mux);
    int i = find(ip, false);
    bool b = i >= 0 && s_t[i].lock_until && (int32_t)(s_t[i].lock_until - now_ms()) > 0;
    portEXIT_CRITICAL(&s_mux);
    return b;
}

void authlimit_fail(uint32_t ip)
{
    portENTER_CRITICAL(&s_mux);
    int i = find(ip, true);
    uint32_t t = now_ms();
    s_t[i].seen_ms = t ? t : 1;
    if (++s_t[i].fails >= MAX_FAILS) {
        s_t[i].fails = 0;
        s_t[i].lock_until = t + LOCK_MS;
    }
    portEXIT_CRITICAL(&s_mux);
}

void authlimit_ok(uint32_t ip)
{
    portENTER_CRITICAL(&s_mux);
    int i = find(ip, false);
    if (i >= 0)
        s_t[i].fails = 0;
    portEXIT_CRITICAL(&s_mux);
}
