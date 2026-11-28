// SPDX-License-Identifier: GPL-3.0-or-later
#include "logbuf.h"
#include <stdio.h>
#include <stdarg.h>
#include <string.h>
#include "esp_log.h"
#include "esp_heap_caps.h"
#include "freertos/FreeRTOS.h"

#define LOG_CAP 16384
static char *s_buf;
static size_t s_head;      // total bytes ever written
static portMUX_TYPE s_mux = portMUX_INITIALIZER_UNLOCKED;
static vprintf_like_t s_orig;

static int tee(const char *fmt, va_list ap)
{
    char line[256];
    va_list ap2;
    va_copy(ap2, ap);
    int n = vsnprintf(line, sizeof(line), fmt, ap2);
    va_end(ap2);
    if (n > 0 && s_buf) {
        if (n > (int)sizeof(line) - 1) n = sizeof(line) - 1;
        taskENTER_CRITICAL(&s_mux);
        for (int i = 0; i < n; i++) s_buf[(s_head + i) % LOG_CAP] = line[i];
        s_head += n;
        taskEXIT_CRITICAL(&s_mux);
    }
    return s_orig ? s_orig(fmt, ap) : n;
}

void logbuf_init(void)
{
    s_buf = heap_caps_malloc(LOG_CAP, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    if (!s_buf) return;
    s_orig = esp_log_set_vprintf(tee);
}

size_t logbuf_read(char *out, size_t cap)
{
    if (!s_buf || !cap) return 0;
    taskENTER_CRITICAL(&s_mux);
    size_t avail = s_head < LOG_CAP ? s_head : LOG_CAP;
    if (avail > cap - 1) avail = cap - 1;
    size_t start = s_head - avail;
    for (size_t i = 0; i < avail; i++) out[i] = s_buf[(start + i) % LOG_CAP];
    taskEXIT_CRITICAL(&s_mux);
    out[avail] = 0;
    return avail;
}
