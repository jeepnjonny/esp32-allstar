// SPDX-License-Identifier: GPL-3.0-or-later
#include "cat.h"
#include "cat_proto.h"
#include "config.h"
#include "serial_bridge.h"
#include <string.h>
#include <stdio.h>
#include <stdlib.h>
#include "esp_log.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "freertos/semphr.h"

static const char *TAG = "cat";
#define REPLY_MS   400      // a radio answers well inside this, even at 4800 baud
#define FAILS_DOWN 3        // missed polls before the radio counts as not answering

static SemaphoreHandle_t s_lock;     // s_ctx and s_st
static cat_ctx_t s_ctx;
static cat_status_t s_st;
static int s_model = -1, s_civ = -1, s_fails;
static bool s_tx_pl, s_rx_pl;
static volatile bool s_poll_now;

static bool done_cb(const uint8_t *b, int n, void *ctx) { return cat_reply_done((const cat_ctx_t *)ctx, b, n); }

static int civ_setting(void)
{
    const char *s = g_cfg.cat_civ_addr;
    while (*s == ' ') s++;
    if (!*s) return 0;
    char *e;
    long v = strtol(s, &e, 16);
    if (*e == 'h' || *e == 'H') e++;
    return (*e || v <= 0 || v >= 0xE0) ? 0 : (int)v;
}

static void seterr(const char *e)
{
    strncpy(s_st.err, e ? e : "", sizeof(s_st.err) - 1);
    s_st.err[sizeof(s_st.err) - 1] = 0;
}

// lock held
static void config_follow(void)
{
    int m = g_cfg.cat_model, a = civ_setting();
    if (m < 0 || m >= CAT_MODEL_COUNT) m = 0;
    if (m == s_model && a == s_civ) return;
    s_model = m; s_civ = a;
    cat_ctx_init(&s_ctx, m, a);
    memset(&s_st, 0, sizeof(s_st));
    s_st.on = m > 0;
    s_st.model = (uint8_t)m;
    s_st.caps = s_ctx.m->caps;
    s_fails = 0;
    s_tx_pl = s_rx_pl = false;
    if (m) ESP_LOGI(TAG, "radio: %s", s_ctx.m->label);
    if (m && s_ctx.m->proto == CATP_CIV && !s_ctx.civ) seterr("set the radio's CI-V address in Settings");
}

// lock held
static bool poll_once(void)
{
    uint8_t q[16], rx[96];
    cat_reading_t r = { s_st.freq_hz, s_st.mode };
    bool any = false;
    for (int step = 0; ; step++) {
        int n = cat_poll_query(&s_ctx, step, q, sizeof(q));
        if (n <= 0) break;
        int got = serial_port_xfer(q, n, rx, sizeof(rx), REPLY_MS, done_cb, &s_ctx);
        if (got < 0) return false;
        if (got > 0 && cat_parse(&s_ctx, rx, got, &r)) any = true;
    }
    if (any) {
        s_st.freq_hz = r.freq_hz;
        s_st.mode = r.mode;
        if (!s_st.ok) ESP_LOGI(TAG, "radio answers: %lu Hz %s", (unsigned long)r.freq_hz, CAT_MODE_NAMES[r.mode]);
        s_st.ok = true;
        s_fails = 0;
        seterr(NULL);
    } else if (++s_fails >= FAILS_DOWN) {
        if (s_st.ok) ESP_LOGW(TAG, "no reply from the radio");
        s_st.ok = false;
        seterr("no reply from the radio: check the cable, baud rate and the radio's CAT settings");
    }
    return any;
}

static void cat_task(void *arg)
{
    int64_t next = 0;
    for (;;) {
        xSemaphoreTake(s_lock, portMAX_DELAY);
        config_follow();
        bool on = s_st.on && !(s_ctx.m->proto == CATP_CIV && !s_ctx.civ);
        s_st.paused = on && serial_port_busy();
        int64_t now = esp_timer_get_time() / 1000;
        if (on && !s_st.paused && (s_poll_now || now >= next)) {
            s_poll_now = false;
            int every = g_cfg.cat_poll_ms < 250 ? 250 : g_cfg.cat_poll_ms;
            next = now + every;
            poll_once();
        }
        xSemaphoreGive(s_lock);
        vTaskDelay(pdMS_TO_TICKS(on ? 50 : 500));
    }
}

void cat_get(cat_status_t *s)
{
    if (!s_lock) { memset(s, 0, sizeof(*s)); return; }
    xSemaphoreTake(s_lock, portMAX_DELAY);
    *s = s_st;
    xSemaphoreGive(s_lock);
}

// lock held
static const char *run(int op, uint32_t val)
{
    config_follow();
    if (!s_st.on) return "radio control is off";
    if (s_ctx.m->proto == CATP_CIV && !s_ctx.civ) return "set the radio's CI-V address in Settings";
    if (serial_port_busy()) return "a TCP client is using the serial port";
    if (s_ctx.m->proto == CATP_KENWOOD_FM && op != CATOP_POWER && !s_ctx.fo_valid && !poll_once())
        return "no reply from the radio";
    uint8_t out[96], rx[96];
    for (int part = 0; ; part++) {
        int n = cat_encode(&s_ctx, op, val, part, out, sizeof(out));
        if (n < 0) return "not supported by this radio";
        if (n == 0) break;
        if (cat_set_replies(&s_ctx)) {
            int got = serial_port_xfer(out, n, rx, sizeof(rx), REPLY_MS, done_cb, &s_ctx);
            if (got < 0) return "serial port is off";
            if (got == 0 || !cat_reply_done(&s_ctx, rx, got)) return "no reply from the radio";
            if (!cat_set_ok(&s_ctx, rx, got)) return "the radio refused it";
            if (s_ctx.m->proto == CATP_KENWOOD_FM) {
                cat_reading_t r = { s_st.freq_hz, s_st.mode };
                if (cat_parse(&s_ctx, rx, got, &r)) { s_st.freq_hz = r.freq_hz; s_st.mode = r.mode; }
            }
        } else {
            if (serial_port_xfer(out, n, NULL, 0, REPLY_MS, NULL, NULL) < 0) return "serial port is off";
            vTaskDelay(pdMS_TO_TICKS(60));     // the 5-byte Yaesus want a gap between commands
        }
    }
    if (op == CATOP_TONE_HZ) s_st.tone = (uint16_t)val;
    if (op == CATOP_TONE_MODE) s_st.tone_mode = (uint8_t)val;
    if (op == CATOP_FREQ) s_st.freq_hz = val;
    if (op == CATOP_MODE) s_st.mode = (uint8_t)val;
    s_poll_now = true;
    return NULL;
}

const char *cat_set(int op, uint32_t val)
{
    if (!s_lock) return "radio control is off";
    xSemaphoreTake(s_lock, portMAX_DELAY);
    const char *e = run(op, val);
    if (e) ESP_LOGW(TAG, "op %d (%lu): %s", op, (unsigned long)val, e);
    xSemaphoreGive(s_lock);
    return e;
}

const char *cat_set_pl(bool rx, bool on)
{
    if (!s_lock) return "radio control is off";
    xSemaphoreTake(s_lock, portMAX_DELAY);
    bool tx_pl = rx ? s_tx_pl : on, rx_pl = rx ? on : s_rx_pl;
    int mode = rx_pl ? CAT_TONE_TSQL : tx_pl ? CAT_TONE_ENC : CAT_TONE_OFF;
    const char *e = run(CATOP_TONE_MODE, (uint32_t)mode);
    if (!e) { s_tx_pl = tx_pl; s_rx_pl = rx_pl; }
    xSemaphoreGive(s_lock);
    return e;
}

bool cat_status_text(char *cw, int cwcap, char *say, int saycap)
{
    cat_status_t s;
    cat_get(&s);
    if (!s.on || !s.ok || !s.freq_hz) return false;
    // 146.520 (kHz resolution, more only when the radio is off a kHz step)
    unsigned long mhz = s.freq_hz / 1000000, rest = s.freq_hz % 1000000;
    char f[20];
    if (rest % 1000) snprintf(f, sizeof(f), "%lu.%06lu", mhz, rest);
    else snprintf(f, sizeof(f), "%lu.%03lu", mhz, rest / 1000);
    const char *m = CAT_MODE_NAMES[s.mode < CAT_MODE_COUNT ? s.mode : 0];
    snprintf(cw, cwcap, "%s %s", f, m);
    snprintf(say, saycap, "C%s%s%s", f, m[0] ? " C" : "", m);
    return true;
}

void cat_start(void)
{
    s_lock = xSemaphoreCreateMutex();
    xTaskCreate(cat_task, "cat", 4096, NULL, 3, NULL);
}
