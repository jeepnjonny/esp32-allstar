// SPDX-License-Identifier: GPL-3.0-or-later
#include "cat.h"
#include "cat_proto.h"
#include "radio_profiles.h"
#include "config.h"
#include "serial_bridge.h"
#include "cJSON.h"
#include <string.h>
#include <stdio.h>
#include <stdlib.h>
#include "esp_log.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "freertos/semphr.h"

static const char *TAG = "cat";
#define REPLY_MS   400  // a radio answers well inside this, even at 4800 baud
#define FAILS_DOWN 3    // missed polls before the radio counts as not answering

static SemaphoreHandle_t s_lock;  // s_ctx and s_st
static cat_ctx_t s_ctx;
static cat_status_t s_st;
// A copy of s_st for cat_get(). The poll holds s_lock for the whole radio exchange (up to a second
// when the radio doesn't answer), and cat_get() runs on the web server task: waiting for s_lock there
// stalled every request and the dashboard pushes.
static cat_status_t s_pub;
static portMUX_TYPE s_pub_mux = portMUX_INITIALIZER_UNLOCKED;
static void publish(void)
{
    portENTER_CRITICAL(&s_pub_mux);
    s_pub = s_st;
    portEXIT_CRITICAL(&s_pub_mux);
}
static bool s_resolved;
static char s_id[CFG_CAT_PROFILE_MAX + 1];
static rp_profile_copy_t s_profile;  // owned copy: valid until next resolve
static unsigned s_gen;
static int s_civ = -1, s_fails;
static bool s_tx_pl, s_rx_pl;
static volatile bool s_poll_now;
static volatile bool s_detecting;  // detection has the port: no polls, no commands
static cat_detect_status_t s_det;  // under s_lock

static bool done_cb(const uint8_t *b, int n, void *ctx)
{
    return cat_reply_done((const cat_ctx_t *)ctx, b, n);
}

static int civ_setting(void)
{
    const char *s = g_cfg.cat_civ_addr;
    while (*s == ' ')
        s++;
    if (!*s)
        return 0;
    char *e;
    long v = strtol(s, &e, 16);
    if (*e == 'h' || *e == 'H')
        e++;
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
    int a = civ_setting();
    const char *id = g_cfg.cat_profile;
    unsigned gen = 0;
    bool found = id[0] && radio_profiles_copy_id_gen(id, &s_profile, &gen);
    if (!id[0])
        gen = radio_profiles_generation();
    if (s_resolved && strcmp(id, s_id) == 0 && a == s_civ && gen == s_gen)
        return;
    s_resolved = true;
    strlcpy(s_id, id, sizeof(s_id));
    s_civ = a;
    s_gen = gen;
    cat_ctx_init(&s_ctx, found ? &s_profile.p : NULL, a);
    memset(&s_st, 0, sizeof(s_st));
    s_fails = 0;
    s_tx_pl = s_rx_pl = false;
    if (found) {
        const radio_profile_t *p = &s_profile.p;
        s_st.on = true;
        strlcpy(s_st.label, p->label, sizeof(s_st.label));
        s_st.caps = radio_profile_caps(p);
        ESP_LOGI(TAG, "radio: %s", p->label);
        if (p->proto == CATP_CIV && !s_ctx.civ)
            seterr("set the radio's CI-V address in Settings");
    } else if (id[0]) {
        strlcpy(s_st.label, id, sizeof(s_st.label));
        seterr("saved radio profile is missing");
        ESP_LOGW(TAG, "radio profile \"%s\" is missing", id);
    }
}

// lock held
static bool poll_once(void)
{
    uint8_t q[16], rx[96];
    cat_reading_t r = { s_st.freq_hz, s_st.mode, s_st.power_w, s_st.tuner };
    bool any = false;
    for (int step = 0;; step++) {
        int n = cat_poll_query(&s_ctx, step, q, sizeof(q));
        if (n <= 0)
            break;
        int got = serial_port_xfer(q, n, rx, sizeof(rx), REPLY_MS, done_cb, &s_ctx);
        if (got < 0)
            return false;
        if (got > 0 && cat_parse(&s_ctx, rx, got, &r))
            any = true;
    }
    if (any) {
        s_st.freq_hz = r.freq_hz;
        s_st.mode = r.mode;
        s_st.power_w = r.power_w;
        s_st.tuner = r.tuner;
        if (!s_st.ok)
            ESP_LOGI(TAG, "radio answers: %lu Hz %s", (unsigned long)r.freq_hz, CAT_MODE_NAMES[r.mode]);
        s_st.ok = true;
        s_fails = 0;
        seterr(NULL);
    } else if (++s_fails >= FAILS_DOWN) {
        if (s_st.ok)
            ESP_LOGW(TAG, "no reply from the radio");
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
        bool on = s_st.on && !s_detecting && !(s_ctx.p->proto == CATP_CIV && !s_ctx.civ);
        s_st.paused = on && serial_port_busy();
        int64_t now = esp_timer_get_time() / 1000;
        if (on && !s_st.paused && (s_poll_now || now >= next)) {
            s_poll_now = false;
            int every = g_cfg.cat_poll_ms < 250 ? 250 : g_cfg.cat_poll_ms;
            next = now + every;
            poll_once();
        }
        publish();
        xSemaphoreGive(s_lock);
        vTaskDelay(pdMS_TO_TICKS(on ? 50 : 500));
    }
}

void cat_get(cat_status_t *s)
{
    if (!s_lock) {
        memset(s, 0, sizeof(*s));
        return;
    }
    portENTER_CRITICAL(&s_pub_mux);
    *s = s_pub;
    portEXIT_CRITICAL(&s_pub_mux);
}

// lock held
static const char *run(int op, uint32_t val)
{
    config_follow();
    if (!s_st.on)
        return s_st.err[0] ? s_st.err : "radio control is off";
    if (s_ctx.p->proto == CATP_CIV && !s_ctx.civ)
        return "set the radio's CI-V address in Settings";
    if (op == CATOP_FREQ && (val < 100000 || val > 2000000000u))
        return "frequency out of range";
    if (op == CATOP_FREQ && !radio_profile_freq_ok(s_ctx.p, val))
        return "frequency is outside this radio's bands";
    if (op == CATOP_MODE && !radio_profile_mode_ok(s_ctx.p, (int)val))
        return "not supported by this radio";
    if (op == CATOP_POWER && s_ctx.p->power_kind == RP_PWR_STEPS) {
        // a radio with fixed power steps: low, medium and high pick one of them
        uint16_t w = radio_profile_step_for_level(s_ctx.p, (int)val);
        if (!w)
            return "not supported by this radio";
        op = CATOP_POWER_W;
        val = w;
    }
    if (op == CATOP_POWER_W && (radio_profile_caps(s_ctx.p) & CATCAP_POWER) &&
        !radio_profile_power_w_ok(s_ctx.p, val))
        return "power is outside this radio's range";
    if (serial_port_busy())
        return "a TCP client is using the serial port";
    if (s_ctx.p->proto == CATP_KENWOOD_FM && op != CATOP_POWER && !s_ctx.fo_valid && !poll_once())
        return "no reply from the radio";
    if (op == CATOP_TUNER) {
        // The G90 flips the tuner on any 1C 01 command and ignores the on/off byte, so ask first
        // and send only when the radio is not already as wanted.
        s_st.tuner = 0;
        if (!poll_once() || !s_st.tuner)
            return "no reply from the radio";
        if (s_st.tuner == (val ? 2 : 1))
            return NULL;
    }
    uint8_t out[96], rx[96];
    for (int part = 0;; part++) {
        int n = cat_encode(&s_ctx, op, val, part, out, sizeof(out));
        if (n < 0)
            return "not supported by this radio";
        if (n == 0)
            break;
        if (cat_set_replies(&s_ctx)) {
            int got = serial_port_xfer(out, n, rx, sizeof(rx), REPLY_MS, done_cb, &s_ctx);
            if (got < 0)
                return "serial port is off";
            if (got == 0 || !cat_reply_done(&s_ctx, rx, got))
                return "no reply from the radio";
            if (!cat_set_ok(&s_ctx, rx, got))
                return "the radio refused it";
            if (s_ctx.p->proto == CATP_KENWOOD_FM) {
                cat_reading_t r = { s_st.freq_hz, s_st.mode, s_st.power_w, s_st.tuner };
                if (cat_parse(&s_ctx, rx, got, &r)) {
                    s_st.freq_hz = r.freq_hz;
                    s_st.mode = r.mode;
                }
            }
        } else {
            if (serial_port_xfer(out, n, NULL, 0, REPLY_MS, NULL, NULL) < 0)
                return "serial port is off";
            vTaskDelay(pdMS_TO_TICKS(60));  // the 5-byte Yaesus want a gap between commands
        }
    }
    if (op == CATOP_TONE_HZ)
        s_st.tone = (uint16_t)val;
    if (op == CATOP_TONE_MODE)
        s_st.tone_mode = (uint8_t)val;
    if (op == CATOP_FREQ)
        s_st.freq_hz = val;
    if (op == CATOP_MODE)
        s_st.mode = (uint8_t)val;
    // show what was just set at once; the next poll confirms it from the radio
    if (op == CATOP_POWER_W)
        s_st.power_w = (uint16_t)val;
    if (op == CATOP_TUNER)
        s_st.tuner = val ? 2 : 1;
    if (op == CATOP_TUNE)
        s_st.tuner = 3;
    s_poll_now = true;
    return NULL;
}

const char *cat_set(int op, uint32_t val)
{
    if (!s_lock)
        return "radio control is off";
    if (s_detecting)
        return "detecting the radio, try again in a few seconds";
    xSemaphoreTake(s_lock, portMAX_DELAY);
    const char *e = run(op, val);
    if (e)
        ESP_LOGW(TAG, "op %d (%lu): %s", op, (unsigned long)val, e);
    publish();
    xSemaphoreGive(s_lock);
    return e;
}

const char *cat_set_pl(bool rx, bool on)
{
    if (!s_lock)
        return "radio control is off";
    if (s_detecting)
        return "detecting the radio, try again in a few seconds";
    xSemaphoreTake(s_lock, portMAX_DELAY);
    bool tx_pl = rx ? s_tx_pl : on, rx_pl = rx ? on : s_rx_pl;
    int mode = rx_pl ? CAT_TONE_TSQL : tx_pl ? CAT_TONE_ENC : CAT_TONE_OFF;
    const char *e = run(CATOP_TONE_MODE, (uint32_t)mode);
    if (!e) {
        s_tx_pl = tx_pl;
        s_rx_pl = rx_pl;
    }
    publish();
    xSemaphoreGive(s_lock);
    return e;
}

bool cat_status_text(char *cw, int cwcap, char *say, int saycap)
{
    cat_status_t s;
    cat_get(&s);
    if (!s.on || !s.ok || !s.freq_hz)
        return false;
    // 146.520 (kHz resolution, more only when the radio is off a kHz step)
    unsigned long mhz = s.freq_hz / 1000000, rest = s.freq_hz % 1000000;
    char f[20];
    if (rest % 1000)
        snprintf(f, sizeof(f), "%lu.%06lu", mhz, rest);
    else
        snprintf(f, sizeof(f), "%lu.%03lu", mhz, rest / 1000);
    const char *m = CAT_MODE_NAMES[s.mode < CAT_MODE_COUNT ? s.mode : 0];
    snprintf(cw, cwcap, "%s %s", f, m);
    snprintf(say, saycap, "C%s%s%s", f, m[0] ? " C" : "", m);
    return true;
}

/* ---------- Detect radio ---------- */

static const int DET_BPS[] = { 1200, 2400, 4800, 9600, 19200, 38400, 57600, 115200 };  // = ser_baud options
static const uint8_t DET_CIV_TIP[] = { 0x94, 0x88, 0xA2, 0x58, 0xA4, 0x70 };
static const uint8_t DET_CIV_RING[] = { 0x88, 0x70, 0xA4, 0x94, 0xA2, 0x58 };
#define DET_REPLY_MS 120

static bool det_done(const uint8_t *b, int n, void *ctx)
{
    return cat_probe_match(*(const int *)ctx, b, n, NULL, NULL, 0) != CATP_NONE;
}

static void det_msg(const char *fmt, const char *a)
{
    xSemaphoreTake(s_lock, portMAX_DELAY);
    snprintf(s_det.msg, sizeof(s_det.msg), fmt, a ? a : "");
    xSemaphoreGive(s_lock);
}

typedef struct {
    int bps, line;
    uint8_t civ, proto;
    char profile[RP_ID_MAX + 1];
} det_found_t;

// One probe: returns the protocol it found (CATP_NONE if none)
static int det_probe(int probe, uint8_t civ_ask, int line, det_found_t *f)
{
    uint8_t q[16], rx[96];
    int n = cat_probe_frame(probe, civ_ask, q, sizeof(q));
    int got = serial_detect_xfer(q, n, rx, sizeof(rx), DET_REPLY_MS, det_done, &probe);
    uint8_t civ = 0;
    char pid[RP_ID_MAX + 1] = "";
    int proto = got > 0 ? cat_probe_match(probe, rx, got, &civ, pid, sizeof(pid)) : CATP_NONE;
    if (proto != CATP_NONE) {
        f->proto = (uint8_t)proto;
        f->line = line;
        f->civ = civ;
        f->profile[0] = 0;
        if (pid[0])
            strlcpy(f->profile, pid, sizeof(f->profile));
    }
    vTaskDelay(pdMS_TO_TICKS(20));  // a gap between frames, for the 5-byte Yaesus
    return proto;
}

static bool det_sweep_civ(int line, const int *bps, int nb, const uint8_t *addrs, int na, det_found_t *f)
{
    int user = civ_setting();
    for (int b = 0; b < nb; b++) {
        serial_detect_line(line, bps[b]);
        f->bps = bps[b];
        if (user && det_probe(CATPR_CIV, (uint8_t)user, line, f))
            return true;
        for (int a = 0; a < na; a++)
            if (det_probe(CATPR_CIV, addrs[a], line, f))
                return true;
    }
    return false;
}

static void detect_task(void *arg)
{
    det_found_t f = { 0 };
    char msg[160] = "";
    const char *busy = serial_detect_begin();
    if (busy) {
        xSemaphoreTake(s_lock, portMAX_DELAY);
        strlcpy(s_det.msg, busy, sizeof(s_det.msg));
        s_det.running = false;
        xSemaphoreGive(s_lock);
        s_detecting = false;
        vTaskDelete(NULL);
        return;
    }
    // Idle levels: the ring input at space all the time means a mono plug
    // grounds the ring (an Icom REMOTE cord), or a 3-wire radio that is off.
    int tip_high, rxn_high;
    serial_detect_line(SER_LINE_RING, 9600);
    serial_detect_levels(&tip_high, &rxn_high);
    bool ring_low = rxn_high > 95, tip_low = tip_high < 5;
    ESP_LOGI(TAG, "detect: tip high %d%%, ring at space %d%%", tip_high, rxn_high);

    bool ok = false;
    // 1. Icom CI-V on the tip
    if (!tip_low) {
        det_msg("Looking for an Icom on the 3.5 mm jack (CI-V)%s", NULL);
        static const int bps[] = { 19200, 9600, 4800, 1200 };
        ok = det_sweep_civ(SER_LINE_TIP, bps, 4, DET_CIV_TIP, sizeof(DET_CIV_TIP), &f);
    }
    // 2. Separate TX and RX: the 3.5 mm ring
    if (!ok && !ring_low) {
        det_msg("Looking for a Yaesu FT-817 / 857 / 897%s", NULL);
        static const int y5[] = { 4800, 9600, 38400 };
        for (int b = 0; !ok && b < 3; b++) {
            serial_detect_line(SER_LINE_RING, y5[b]);
            f.bps = y5[b];
            ok = det_probe(CATPR_Y5, 0, SER_LINE_RING, &f) > 0;
        }
        static const int ids[] = { 9600, 4800, 19200, 38400, 57600, 115200 };
        for (int inv = 0; !ok && inv < 2; inv++) {
            int line = inv ? SER_LINE_RING_INV : SER_LINE_RING;
            det_msg(inv ? "Trying inverted polarity on the 3.5 mm jack%s" : "Looking for a Kenwood or Yaesu%s", NULL);
            for (int b = 0; !ok && b < (inv ? 4 : 6); b++) {
                serial_detect_line(line, ids[b]);
                f.bps = ids[b];
                ok = det_probe(CATPR_ID, 0, line, &f) || det_probe(CATPR_ID_CR, 0, line, &f);
            }
        }
        if (!ok) {
            det_msg("Looking for CI-V on the 3.5 mm ring (Xiegu, or an Icom behind a CT-17)%s", NULL);
            static const int bps[] = { 19200, 9600, 4800 };
            ok = det_sweep_civ(SER_LINE_RING, bps, 3, DET_CIV_RING, sizeof(DET_CIV_RING), &f);
        }
    }
    // 3. Belt and braces: a 5-byte Yaesu that read part of a probe at the wrong
    // speed as a command gets "PTT off" at each of its speeds
    static const int y5off[] = { 4800, 9600, 38400 };
    uint8_t q[8];
    int qn = cat_probe_frame(CATPR_Y5_PTT_OFF, 0, q, sizeof(q));
    for (int b = 0; b < 3; b++) {
        serial_detect_line(SER_LINE_RING, y5off[b]);
        serial_detect_xfer(q, qn, NULL, 0, 100, NULL, NULL);
        vTaskDelay(pdMS_TO_TICKS(30));
    }
    serial_detect_end();

    if (ok) {
        int bi = 3;
        for (int i = 0; i < (int)(sizeof(DET_BPS) / sizeof(DET_BPS[0])); i++)
            if (DET_BPS[i] == f.bps)
                bi = i;
        rp_profile_copy_t snap;
        bool found = f.profile[0] && radio_profiles_copy_id(f.profile, &snap);
        const char *label = found ? snap.p.label : (f.profile[0] ? f.profile : "radio");
        cJSON *j = cJSON_CreateObject();
        cJSON_AddStringToObject(j, "cat_profile", f.profile);
        cJSON_AddNumberToObject(j, "ser_baud", bi);
        cJSON_AddNumberToObject(j, "ser_line", f.line);
        char a[4] = "";
        if (f.proto == CATP_CIV && (!found || f.civ != snap.p.civ))
            snprintf(a, sizeof(a), "%02X", f.civ);
        cJSON_AddStringToObject(j, "cat_civ_addr", a);
        if (f.proto == CATP_CIV)
            cJSON_AddNumberToObject(j, "ser_format", 0);
        char err[96];
        bool saved = config_apply_json(j, err, sizeof(err));
        cJSON_Delete(j);
        if (saved)
            config_save();
        const char *where = f.line == SER_LINE_TIP        ? "the 3.5 mm jack (CI-V)"
                            : f.line == SER_LINE_RING_INV ? "the 3.5 mm jack (inverted)"
                                                          : "the 3.5 mm jack";
        if (f.proto == CATP_CIV)
            snprintf(msg,
                     sizeof(msg),
                     "Found %s (CI-V %02X) at %d baud on %s.%s",
                     label,
                     f.civ,
                     f.bps,
                     where,
                     saved ? " Saved." : " Not saved: ");
        else
            snprintf(msg,
                     sizeof(msg),
                     "Found %s at %d baud on %s.%s",
                     label,
                     f.bps,
                     where,
                     saved ? " Saved." : " Not saved: ");
        if (!saved)
            strlcat(msg, err, sizeof(msg));
        ESP_LOGI(TAG, "detect: %s", msg);
    } else {
        snprintf(msg,
                 sizeof(msg),
                 "No radio answered. Check the cable, that the radio is on, and its CAT or CI-V settings.%s",
                 tip_low    ? " The 3.5 mm tip is held low."
                 : ring_low ? " A mono plug is in the 3.5 mm jack, but no Icom answered on CI-V."
                            : "");
        ESP_LOGW(TAG, "detect: nothing found");
    }
    xSemaphoreTake(s_lock, portMAX_DELAY);
    strlcpy(s_det.msg, msg, sizeof(s_det.msg));
    s_det.found = ok;
    s_det.running = false;
    s_resolved = false;  // config_follow starts afresh
    xSemaphoreGive(s_lock);
    s_detecting = false;
    s_poll_now = true;
    vTaskDelete(NULL);
}

const char *cat_detect_start(void)
{
    if (!s_lock)
        return "radio control is not running";
    xSemaphoreTake(s_lock, portMAX_DELAY);  // waits out a poll in progress
    if (s_detecting) {
        xSemaphoreGive(s_lock);
        return "already detecting";
    }
    if (serial_port_busy()) {
        xSemaphoreGive(s_lock);
        return "a TCP client is using the serial port";
    }
    s_detecting = true;
    memset(&s_det, 0, sizeof(s_det));
    s_det.running = true;
    strcpy(s_det.msg, "Starting");
    xSemaphoreGive(s_lock);
    if (xTaskCreate(detect_task, "cat_detect", 4096, NULL, 3, NULL) != pdPASS) {
        s_detecting = false;
        s_det.running = false;
        return "out of memory";
    }
    return NULL;
}

void cat_detect_get(cat_detect_status_t *d)
{
    if (!s_lock) {
        memset(d, 0, sizeof(*d));
        return;
    }
    xSemaphoreTake(s_lock, portMAX_DELAY);
    *d = s_det;
    xSemaphoreGive(s_lock);
}

void cat_start(void)
{
    s_lock = xSemaphoreCreateMutex();
    xTaskCreate(cat_task, "cat", 4096, NULL, 3, NULL);
}
