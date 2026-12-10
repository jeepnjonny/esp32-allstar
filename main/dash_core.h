// SPDX-License-Identifier: GPL-3.0-or-later
// Data behind the optional dashboard tiles: who keyed and when, the DTMF
// command log and a one-hour health history. Portable C (no ESP-IDF), so the
// rules are host-tested. No locking here: dash_stats.c wraps every call.
#pragma once
#include <stdint.h>
#include <stdbool.h>

// ---- activity log: who keyed, when, for how long -------------------------------
#define ACT_N          24      // entries kept
#define ACT_SRC        12      // sources followed at once
#define ACT_GAP_MS     500     // not seen keyed for this long = key-up ended (rides over link voice gaps)
#define ACT_MIN_MS     300     // shorter key-ups are noise (a squelch blip) and are not logged

typedef struct {
    char     who[12];
    uint32_t start_ms;
    uint32_t end_ms;           // 0 = still keyed
} act_entry_t;

typedef struct {
    struct { char who[12]; bool used; uint32_t start_ms, last_ms; } src[ACT_SRC];
    act_entry_t e[ACT_N];      // oldest first
    int      n;
    uint32_t seq;              // changes whenever the visible list changes
} act_log_t;

void act_init(act_log_t *a);
// Every poll: act_seen() for each source keyed right now, then act_poll_end().
void act_seen(act_log_t *a, const char *who, uint32_t now_ms);
void act_poll_end(act_log_t *a, uint32_t now_ms);
int  act_get(const act_log_t *a, act_entry_t *out, int max);   // newest first

// ---- DTMF command log ----------------------------------------------------------
#define DLOG_N 16

typedef struct {
    uint32_t ms;
    uint8_t  src;              // cmd_src_t
    bool     ok;
    char     digits[24];
    char     result[32];
} dlog_entry_t;

typedef struct {
    dlog_entry_t e[DLOG_N];
    int      head;             // next slot to write
    int      n;
    uint32_t seq;
} dlog_t;

void dlog_init(dlog_t *d);
int  dlog_add(dlog_t *d, uint32_t ms, int src, const char *digits);   // returns the slot
void dlog_result(dlog_t *d, int slot, bool ok, const char *result);
// Hide the digits after the first keep ones with 'x' (login codes are secrets).
void dlog_mask(dlog_t *d, int slot, int keep);
int  dlog_get(const dlog_t *d, dlog_entry_t *out, int max);           // newest first

// ---- health history: one sample every 30 s, one hour -----------------------------
#define HL_N 120

typedef struct {
    uint16_t supply_mv;
    int8_t   rssi;             // dBm, -128 = no WiFi
    uint16_t heap_kb;          // internal RAM free
    uint16_t psram_kb;         // PSRAM free
    uint8_t  cpu;              // percent, busiest core
} hl_sample_t;

typedef struct {
    hl_sample_t s[HL_N];
    int      head;
    int      n;
    uint32_t seq;
} hl_t;

void hl_init(hl_t *h);
void hl_add(hl_t *h, uint16_t supply_mv, int rssi, uint32_t heap_kb, uint32_t psram_kb, int cpu);
int  hl_get(const hl_t *h, hl_sample_t *out, int max);               // oldest first
