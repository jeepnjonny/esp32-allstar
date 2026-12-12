// SPDX-License-Identifier: GPL-3.0-or-later
#include "sched_core.h"
#include <string.h>
#include <stdio.h>

// ---- calendar arithmetic ----
// timegm() is missing on newlib, and mktime() depends on the TZ, so the
// day count is computed from the civil date (Howard Hinnant's algorithm).

static int32_t days_from_civil(int y, int m, int d)
{
    y -= m <= 2;
    int32_t era = (y >= 0 ? y : y - 399) / 400;
    int yoe = y - era * 400;
    int doy = (153 * (m + (m > 2 ? -3 : 9)) + 2) / 5 + d - 1;
    int doe = yoe * 365 + yoe / 4 - yoe / 100 + doy;
    return era * 146097 + doe - 719468;
}

static void civil_from_days(int32_t z, int *y, int *m, int *d)
{
    z += 719468;
    int32_t era = (z >= 0 ? z : z - 146096) / 146097;
    int doe = (int)(z - era * 146097);
    int yoe = (doe - doe / 1460 + doe / 36524 - doe / 146096) / 365;
    int doy = doe - (365 * yoe + yoe / 4 - yoe / 100);
    int mp = (5 * doy + 2) / 153;
    *d = doy - (153 * mp + 2) / 5 + 1;
    *m = mp + (mp < 10 ? 3 : -9);
    *y = (int)(yoe + era * 400) + (*m <= 2);
}

static bool leap(int y)
{
    return (y % 4 == 0 && y % 100 != 0) || y % 400 == 0;
}

static int month_days(int y, int m)
{
    static const uint8_t n[12] = { 31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31 };
    return (m == 2 && leap(y)) ? 29 : n[m - 1];
}

static int weekday(int32_t day)
{
    return (int)(((day + 4) % 7 + 7) % 7);
}  // 1970-01-01 was a Thursday

int32_t sched_key(const struct tm *lt)
{
    return days_from_civil(lt->tm_year + 1900, lt->tm_mon + 1, lt->tm_mday) * 1440 + lt->tm_hour * 60 + lt->tm_min;
}

void sched_key_tm(int32_t key, struct tm *out)
{
    // Pure arithmetic, no mktime(): a key inside a DST gap must stay at its own
    // wall-clock time (02:30), not be pushed to 03:30, or sched_step could not
    // match entries due in the skipped hour.
    int32_t day = key / 1440, min = key % 1440;
    if (min < 0) {
        min += 1440;
        day--;
    }
    int y, m, d;
    civil_from_days(day, &y, &m, &d);
    memset(out, 0, sizeof *out);
    out->tm_year = y - 1900;
    out->tm_mon = m - 1;
    out->tm_mday = d;
    out->tm_hour = min / 60;
    out->tm_min = min % 60;
    out->tm_wday = weekday(day);
    out->tm_yday = (int)(day - days_from_civil(y, 1, 1));
    out->tm_isdst = -1;
}

// ---- the rules ----

// Does the entry's date part match? wd: 0 = Sunday.
static bool date_ok(const sched_entry_t *e, int y, int m, int d, int wd)
{
    switch (e->type) {
    case SCHED_DAILY:
    case SCHED_INTERVAL:
        return (e->days >> wd) & 1;
    case SCHED_MONTHLY:
        if (e->mday)
            return d == e->mday;  // day 31 in a 30-day month simply never matches
        if (wd != e->wday)
            return false;
        if (e->nth == SCHED_NTH_LAST)
            return d + 7 > month_days(y, m);
        return (d - 1) / 7 + 1 == e->nth;
    case SCHED_ONCE:
        return y == e->year && m == e->month && d == e->mday;
    default:
        return false;
    }
}

static bool in_window(const sched_entry_t *e, int minute)
{
    if (e->win_start == e->win_end)
        return true;
    if (e->win_start < e->win_end)
        return minute >= e->win_start && minute < e->win_end;
    return minute >= e->win_start || minute < e->win_end;  // crosses midnight
}

static bool min_ok(const sched_entry_t *e, int minute)
{
    if (e->type == SCHED_INTERVAL)
        return e->every_min && minute % e->every_min == 0 && in_window(e, minute);
    if (e->type == SCHED_STARTUP)
        return false;
    return minute == e->hh * 60 + e->mm;
}

bool sched_matches(const sched_entry_t *e, const struct tm *lt)
{
    return date_ok(e, lt->tm_year + 1900, lt->tm_mon + 1, lt->tm_mday, lt->tm_wday) &&
           min_ok(e, lt->tm_hour * 60 + lt->tm_min);
}

// ---- walking the clock ----

void sched_clock_reset(sched_clock_t *c)
{
    memset(c, 0, sizeof *c);
}

static int32_t key_of(time_t utc)
{
    struct tm lt;
    localtime_r(&utc, &lt);
    return sched_key(&lt);
}

int sched_step(
    sched_clock_t *c, const sched_entry_t *list, int n, int32_t *last_key, time_t now_utc, uint8_t *due, int cap)
{
    time_t m = now_utc / 60;
    if (!c->started || m < c->utc_min || now_utc > (c->utc_min + 1) * 60 + 90) {
        // First call, clock set backward, or a jump: start over, run nothing.
        c->started = true;
        c->utc_min = m;
        c->key = key_of(m * 60);
        return 0;
    }
    if (m == c->utc_min)
        return 0;

    int32_t kn = key_of(m * 60);
    int32_t from = c->key;
    int32_t room = 61 + (int32_t)(m - c->utc_min);  // a DST start plus the UTC minutes passed
    c->utc_min = m;
    if (kn <= from)
        return 0;  // the repeated hour at DST end: already ran these keys
    c->key = kn;
    if (kn - from > room)
        return 0;  // zone setting changed under us: no back-fill

    int cnt = 0;
    for (int32_t k = from + 1; k <= kn; k++) {  // more than one key only after a DST start
        struct tm lt;
        sched_key_tm(k, &lt);
        for (int i = 0; i < n; i++) {
            if (!list[i].on || last_key[i] == k || !sched_matches(&list[i], &lt))
                continue;
            last_key[i] = k;
            bool seen = false;
            for (int j = 0; j < cnt; j++)
                if (due[j] == i)
                    seen = true;
            if (!seen && cnt < cap)
                due[cnt++] = (uint8_t)i;
        }
    }
    return cnt;
}

// ---- local time to UTC ----

static bool fields_are(const struct tm *t, int y, int m, int d, int minute)
{
    return t->tm_year + 1900 == y && t->tm_mon + 1 == m && t->tm_mday == d && t->tm_hour * 60 + t->tm_min == minute;
}

// UTC time of local y-m-d at minute-of-day. A time that does not exist (DST
// start) gives the first minute after the gap; one that exists twice (DST end)
// gives the earlier. False if the system cannot convert it.
static bool local_to_utc(int y, int m, int d, int minute, time_t *out)
{
    struct tm tm = { 0 };
    tm.tm_year = y - 1900;
    tm.tm_mon = m - 1;
    tm.tm_mday = d;
    tm.tm_hour = minute / 60;
    tm.tm_min = minute % 60;
    tm.tm_isdst = -1;
    time_t t = mktime(&tm);
    if (t == (time_t)-1)
        return false;

    struct tm chk;
    time_t early = t - 3600;
    localtime_r(&early, &chk);
    if (fields_are(&chk, y, m, d, minute)) {
        *out = early;
        return true;
    }
    localtime_r(&t, &chk);
    if (fields_are(&chk, y, m, d, minute)) {
        *out = t;
        return true;
    }

    // In a gap: scan for the first minute whose local key reaches the target.
    int32_t want = days_from_civil(y, m, d) * 1440 + minute;
    time_t s = t - 7200;
    s -= s % 60;
    for (int i = 0; i < 300; i++) {
        if (key_of(s + 60 * i) >= want) {
            *out = s + 60 * i;
            return true;
        }
    }
    return false;
}

// First local minute of the day >= from at which e is due, or -1.
static int first_min(const sched_entry_t *e, int from)
{
    if (e->type == SCHED_INTERVAL) {
        for (int mn = (from + e->every_min - 1) / e->every_min * e->every_min; mn < 1440; mn += e->every_min)
            if (in_window(e, mn))
                return mn;
        return -1;
    }
    int t = e->hh * 60 + e->mm;
    return t >= from ? t : -1;
}

// Last local minute of the day <= to at which e is due, or -1.
static int last_min(const sched_entry_t *e, int to)
{
    if (e->type == SCHED_INTERVAL) {
        for (int mn = to / e->every_min * e->every_min; mn >= 0; mn -= e->every_min)
            if (in_window(e, mn))
                return mn;
        return -1;
    }
    int t = e->hh * 60 + e->mm;
    return t <= to ? t : -1;
}

time_t sched_next(const sched_entry_t *e, time_t now_utc)
{
    if (e->type == SCHED_STARTUP || e->type >= SCHED_TYPE_COUNT)
        return 0;
    if (e->type == SCHED_INTERVAL && e->every_min == 0)
        return 0;

    if (e->type == SCHED_ONCE) {  // exact date, however far ahead
        time_t t;
        if (!local_to_utc(e->year, e->month, e->mday, e->hh * 60 + e->mm, &t))
            return 0;
        return t > now_utc ? t : 0;
    }

    struct tm lt;
    localtime_r(&now_utc, &lt);
    int32_t day0 = days_from_civil(lt.tm_year + 1900, lt.tm_mon + 1, lt.tm_mday);
    for (int off = 0; off <= 400; off++) {
        int y, m, d;
        civil_from_days(day0 + off, &y, &m, &d);
        if (!date_ok(e, y, m, d, weekday(day0 + off)))
            continue;
        int from = off ? 0 : lt.tm_hour * 60 + lt.tm_min;
        for (int mn = first_min(e, from); mn >= 0; mn = first_min(e, mn + 1)) {
            time_t t;
            if (local_to_utc(y, m, d, mn, &t) && t > now_utc)
                return t;
        }
    }
    return 0;
}

time_t sched_prev(const sched_entry_t *e, time_t now_utc)
{
    if (e->type == SCHED_STARTUP || e->type >= SCHED_TYPE_COUNT)
        return 0;
    if (e->type == SCHED_INTERVAL && e->every_min == 0)
        return 0;

    struct tm lt;
    localtime_r(&now_utc, &lt);
    int32_t day0 = days_from_civil(lt.tm_year + 1900, lt.tm_mon + 1, lt.tm_mday);
    for (int off = 0; off <= 7; off++) {
        int y, m, d;
        civil_from_days(day0 - off, &y, &m, &d);
        if (!date_ok(e, y, m, d, weekday(day0 - off)))
            continue;
        int to = off ? 1439 : lt.tm_hour * 60 + lt.tm_min;
        for (int mn = last_min(e, to); mn >= 0; mn = mn ? last_min(e, mn - 1) : -1) {
            time_t t;
            if (!local_to_utc(y, m, d, mn, &t) || t > now_utc)
                continue;  // a gap time can land after now
            return t >= now_utc - 7 * 86400 ? t : 0;
        }
    }
    return 0;
}

// ---- validation and names ----

static bool bad(char *err, int errlen, const char *msg)
{
    if (err && errlen > 0)
        snprintf(err, errlen, "%s", msg);
    return false;
}

static bool word_ok(const char *w)
{
    if (w[0] == '*')
        return true;
    for (const char *p = w; *p; p++)
        if (!((*p >= '0' && *p <= '9') || (*p >= 'A' && *p <= 'D')))
            return false;
    return true;
}

bool sched_entry_valid(const sched_entry_t *e, char *err, int errlen)
{
    if (!memchr(e->name, 0, sizeof e->name))
        return bad(err, errlen, "name too long");
    if (!memchr(e->action, 0, sizeof e->action))
        return bad(err, errlen, "action too long");
    if (e->type >= SCHED_TYPE_COUNT)
        return bad(err, errlen, "unknown type");
    if (e->act >= SCHED_ACT_COUNT)
        return bad(err, errlen, "unknown action type");
    if (!e->action[0])
        return bad(err, errlen, "action is empty");

    switch (e->type) {
    case SCHED_DAILY:
        if (e->hh >= 24 || e->mm >= 60)
            return bad(err, errlen, "time out of range");
        if (!e->days || (e->days & ~SCHED_DAYS_ALL))
            return bad(err, errlen, "choose at least one day");
        break;
    case SCHED_INTERVAL:
        if (!e->days || (e->days & ~SCHED_DAYS_ALL))
            return bad(err, errlen, "choose at least one day");
        if (e->every_min < 5 || e->every_min > 1440)
            return bad(err, errlen, "interval must be 5-1440 minutes");
        if (e->win_start >= 1440 || e->win_end >= 1440)
            return bad(err, errlen, "window out of range");
        break;
    case SCHED_STARTUP:
        if (e->delay_s > 600)
            return bad(err, errlen, "delay must be 0-600 seconds");
        break;
    case SCHED_MONTHLY:
        if (e->hh >= 24 || e->mm >= 60)
            return bad(err, errlen, "time out of range");
        if (e->mday > 31)
            return bad(err, errlen, "day of month must be 1-31");
        if (e->mday == 0 && (e->nth < 1 || e->nth > SCHED_NTH_LAST || e->wday > 6))
            return bad(err, errlen, "weekday rule out of range");
        break;
    case SCHED_ONCE:
        if (e->hh >= 24 || e->mm >= 60)
            return bad(err, errlen, "time out of range");
        if (e->year < 2000 || e->year > 2099 || e->month < 1 || e->month > 12 || e->mday < 1 ||
            e->mday > month_days(e->year, e->month))
            return bad(err, errlen, "not a valid date");
        break;
    }

    if (e->act == SCHED_ACT_CMD) {
        char w[SCHED_MAX_CMDS][32];
        int n = sched_split_cmds(e->action, w, SCHED_MAX_CMDS);
        if (n < 0)
            return bad(err, errlen, "too many commands or a command is too long");
        if (n == 0)
            return bad(err, errlen, "action is empty");
        for (int i = 0; i < n; i++)
            if (!word_ok(w[i]))
                return bad(err, errlen, "commands start with * or are DTMF digits");
    }
    return true;
}

static const char *const TYPE_NAMES[SCHED_TYPE_COUNT] = { "daily", "interval", "startup", "monthly", "once" };
static const char *const ACT_NAMES[SCHED_ACT_COUNT] = { "cmd", "say", "cw" };

const char *sched_type_name(int type)
{
    return (type >= 0 && type < SCHED_TYPE_COUNT) ? TYPE_NAMES[type] : "";
}

const char *sched_act_name(int act)
{
    return (act >= 0 && act < SCHED_ACT_COUNT) ? ACT_NAMES[act] : "";
}

int sched_type_by_name(const char *s)
{
    for (int i = 0; s && i < SCHED_TYPE_COUNT; i++)
        if (!strcmp(s, TYPE_NAMES[i]))
            return i;
    return -1;
}

int sched_act_by_name(const char *s)
{
    for (int i = 0; s && i < SCHED_ACT_COUNT; i++)
        if (!strcmp(s, ACT_NAMES[i]))
            return i;
    return -1;
}

int sched_split_cmds(const char *action, char out[][32], int max)
{
    int n = 0;
    const char *p = action;
    while (*p) {
        while (*p == ' ' || *p == '\t')
            p++;
        if (!*p)
            break;
        const char *s = p;
        while (*p && *p != ' ' && *p != '\t')
            p++;
        size_t len = (size_t)(p - s);
        if (n >= max || len > 31)
            return -1;
        memcpy(out[n], s, len);
        out[n][len] = 0;
        n++;
    }
    return n;
}

bool sched_say_expand(const char *phrase, const struct tm *lt, char *out, int cap)
{
    int n = 0;
    bool ok = true;
    const char *p = phrase;
    if (cap <= 0)
        return false;
    while (*p) {
        // one token: up to the next space
        const char *end = strchr(p, ' ');
        int len = end ? (int)(end - p) : (int)strlen(p);
        char tok[8];
        const char *src = p;
        if (len == 1 && p[0] == 'T') {
            snprintf(tok, sizeof(tok), "T%02d%02d", lt->tm_hour, lt->tm_min);
            src = tok;
            len = 5;
        }
        if (n + len + (end ? 1 : 0) >= cap) {
            ok = false;
            break;
        }
        memcpy(out + n, src, len);
        n += len;
        if (end)
            out[n++] = ' ';
        p = end ? end + 1 : p + strlen(p);
    }
    out[n] = 0;
    return ok;
}
