// SPDX-License-Identifier: GPL-3.0-or-later
#include "logbuf.h"
#include <stdio.h>
#include <stdarg.h>
#include <string.h>
#include <time.h>
#include <sys/time.h>
#include "esp_log.h"
#include "esp_heap_caps.h"
#include "freertos/FreeRTOS.h"

#define LOG_CAP 16384
static char *s_buf;
static size_t s_head;  // total bytes ever written
static portMUX_TYPE s_mux = portMUX_INITIALIZER_UNLOCKED;
static vprintf_like_t s_orig;
static bool s_bol = true;  // the next byte starts a line
// The RTC keeps (drifting) time across a reset, so lines are only date-stamped
// after SNTP has set the clock in this boot.
static volatile bool s_clock_ok;
void logbuf_clock_ok(void)
{
    s_clock_ok = true;
}

static void put(const char *p, int n)
{
    for (int i = 0; i < n; i++)
        s_buf[(s_head + i) % LOG_CAP] = p[i];
    s_head += n;
}

static int tee(const char *fmt, va_list ap)
{
    char line[256];
    va_list ap2;
    va_copy(ap2, ap);
    int n = vsnprintf(line, sizeof(line), fmt, ap2);
    va_end(ap2);
    if (n > 0 && s_buf) {
        if (n > (int)sizeof(line) - 1)
            n = sizeof(line) - 1;
        // Lines get the local date and time once SNTP has set the clock (the
        // serial console keeps the time since boot in the line itself).
        char ts[24] = "";
        struct timeval tv;
        gettimeofday(&tv, NULL);
        struct tm tm;
        if (s_clock_ok && localtime_r(&tv.tv_sec, &tm))
            strftime(ts, sizeof(ts), "%Y-%m-%d %H:%M:%S ", &tm);
        taskENTER_CRITICAL(&s_mux);
        int start = 0;
        for (int i = 0; i < n; i++) {
            if (s_bol && ts[0] && line[i] != '\n') {
                put(line + start, i - start);
                put(ts, strlen(ts));
                start = i;
            }
            s_bol = line[i] == '\n';
        }
        put(line + start, n - start);
        taskEXIT_CRITICAL(&s_mux);
    }
    return s_orig ? s_orig(fmt, ap) : n;
}

void logbuf_init(void)
{
    s_buf = heap_caps_malloc(LOG_CAP, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    if (!s_buf)
        return;
    s_orig = esp_log_set_vprintf(tee);
}

size_t logbuf_read(char *out, size_t cap)
{
    if (!s_buf || !cap)
        return 0;
    taskENTER_CRITICAL(&s_mux);
    size_t avail = s_head < LOG_CAP ? s_head : LOG_CAP;
    if (avail > cap - 1)
        avail = cap - 1;
    // the ring holds the newest LOG_CAP bytes: copy in at most two pieces
    size_t start = (s_head - avail) % LOG_CAP;
    size_t first = LOG_CAP - start < avail ? LOG_CAP - start : avail;
    memcpy(out, s_buf + start, first);
    memcpy(out + first, s_buf, avail - first);
    taskEXIT_CRITICAL(&s_mux);
    out[avail] = 0;
    return avail;
}
