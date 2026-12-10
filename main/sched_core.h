// SPDX-License-Identifier: GPL-3.0-or-later
// Scheduler rules: which entries are due at a given minute, and when an
// entry runs next. Times are local wall-clock time in the node's time zone
// (the POSIX TZ string in the "tz" setting), one-minute resolution, like
// app_rpt's [schedule] stanza and the Arcom RC210's setpoints.
//
// Portable C, no ESP-IDF calls: the host tests run it (tests/host). Local
// time comes from localtime_r()/mktime() with TZ set, on the node and on
// the host alike. sched.c runs it on the node.
#pragma once
#include <stdbool.h>
#include <stdint.h>
#include <time.h>

#define SCHED_MAX      20       // entries (the RC210 has 20 setpoints)
#define SCHED_NAME_LEN 16       // name, with its terminator
#define SCHED_ACT_LEN  48       // action text, with its terminator
#define SCHED_MAX_CMDS 3        // commands in one "cmd" action, space-separated

// Rule types
typedef enum {
    SCHED_DAILY = 0,    // hh:mm on the days in "days"
    SCHED_INTERVAL,     // every every_min minutes, aligned to midnight, inside the window, on "days"
    SCHED_STARTUP,      // delay_s after boot (needs no clock; sched.c handles it)
    SCHED_MONTHLY,      // hh:mm on day mday of each month, or (mday 0) the nth wday
    SCHED_ONCE,         // hh:mm on year-month-mday; turns itself off after running
    SCHED_TYPE_COUNT
} sched_type_t;

// Action types
typedef enum {
    SCHED_ACT_CMD = 0,  // up to SCHED_MAX_CMDS DTMF commands or macro codes, space-separated
    SCHED_ACT_SAY,      // a voice phrase (voice_phrase.h tokens)
    SCHED_ACT_CW,       // CW text
    SCHED_ACT_COUNT
} sched_act_t;

#define SCHED_NTH_LAST 5        // nth = 5: the last <wday> of the month
#define SCHED_DAYS_ALL 0x7f     // days: bit 0 = Sunday ... bit 6 = Saturday

typedef struct {
    bool     on;
    bool     reapply;           // re-run the latest past occurrence once the clock is set after boot
    uint8_t  type;              // sched_type_t
    uint8_t  act;               // sched_act_t
    char     name[SCHED_NAME_LEN];
    uint8_t  hh, mm;            // DAILY, MONTHLY, ONCE
    uint8_t  days;              // DAILY, INTERVAL: bit mask, Sunday = bit 0
    uint8_t  mday;              // MONTHLY: 1-31, or 0 to use nth + wday. ONCE: 1-31
    uint8_t  nth;               // MONTHLY with mday 0: 1-4, or SCHED_NTH_LAST
    uint8_t  wday;              // MONTHLY with mday 0: 0 = Sunday ... 6 = Saturday
    uint8_t  month;             // ONCE: 1-12
    uint16_t year;              // ONCE: e.g. 2027
    uint16_t every_min;         // INTERVAL: 5-1440
    uint16_t win_start, win_end;// INTERVAL: minutes after midnight, 0-1439. Equal = all day.
                                // start > end crosses midnight (22:00-06:00). End is exclusive.
    uint16_t delay_s;           // STARTUP: 0-600
    char     action[SCHED_ACT_LEN];
} sched_entry_t;

// Local minute key: days since 1970-01-01 of the local date * 1440 + minute
// of the local day. Strictly increasing with wall-clock time, so it repeats
// in the hour that DST ends and skips in the hour that DST starts.
int32_t sched_key(const struct tm *lt);
// The local broken-down time for a key (tm_isdst -1, normalised by mktime).
void    sched_key_tm(int32_t key, struct tm *out);

// True if e (on or off: the caller checks e->on) is due at local minute lt.
// STARTUP entries are never due here.
bool sched_matches(const sched_entry_t *e, const struct tm *lt);

// Walking the clock. The caller keeps one sched_clock_t and calls
// sched_step() whenever the UTC minute changes (or more often: a call in
// the same minute does nothing). It fills due[] with indexes of entries in
// list order that are due, at most cap, and returns how many.
//   - First call, or the clock moved backward, or forward by more than 90 s
//     past the next minute: nothing is due (no back-fill), the walk restarts.
//   - DST start (local time jumps forward up to 61 minutes while UTC moves
//     one minute): entries due in the skipped local minutes are due now.
//   - DST end (the local hour repeats): an entry never runs twice for the
//     same local key; last_key[i] (one per entry, start at INT32_MIN) records it.
typedef struct {
    bool    started;
    time_t  utc_min;            // last UTC minute seen (seconds / 60)
    int32_t key;                // local key of that minute (the highest seen)
} sched_clock_t;
void sched_clock_reset(sched_clock_t *c);
int  sched_step(sched_clock_t *c, const sched_entry_t *list, int n, int32_t *last_key,
                time_t now_utc, uint8_t *due, int cap);

// The next UTC time (seconds, on a minute) strictly after now_utc at which e
// is due, ignoring e->on. 0 for STARTUP, for a ONCE entry in the past, or
// when nothing matches within 400 days. Fast enough to call for 20 entries
// every few seconds on the ESP32: it steps by day, not by minute, and calls
// localtime_r/mktime at most a few thousand times per entry.
// DST start: a time inside the skipped hour is reported as the first
// minute after it (03:00). DST end: the first of the two passes.
time_t sched_next(const sched_entry_t *e, time_t now_utc);

// The latest UTC time at or before now_utc, within the last 7 days, at which
// e was due (for "re-apply after restart"). 0 if none.
time_t sched_prev(const sched_entry_t *e, time_t now_utc);

// Checks ranges and fields for the entry's type (not whether the commands
// exist: sched.c checks that against the command table). Fills err.
bool sched_entry_valid(const sched_entry_t *e, char *err, int errlen);

// Name strings for the JSON form.
const char *sched_type_name(int type);     // "daily", "interval", "startup", "monthly", "once"
const char *sched_act_name(int act);       // "cmd", "say", "cw"
int sched_type_by_name(const char *s);     // -1 if unknown
int sched_act_by_name(const char *s);      // -1 if unknown

// Split a "cmd" action into commands: copies up to max words of action into
// out (each up to 31 characters plus terminator). Returns the count, or -1 if
// there are more than max words or a word is too long.
int sched_split_cmds(const char *action, char out[][32], int max);

// A "say" action may hold a bare T token: "the time now". Copies phrase to
// out with each bare T replaced by T<hhmm> of lt (the voice_phrase.h time
// token), so the phrase speaks the time it runs at. Returns false if out is
// too small (out then holds the phrase cut short).
bool sched_say_expand(const char *phrase, const struct tm *lt, char *out, int cap);
