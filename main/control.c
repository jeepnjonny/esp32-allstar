// SPDX-License-Identifier: GPL-3.0-or-later
#include "control.h"
#include "config.h"
#include "node_state.h"
#include "repeater.h"
#include "commands.h"
#include "voice.h"
#include "setup_mode.h"
#include <string.h>
#include "esp_log.h"
#include "freertos/FreeRTOS.h"

static const char *TAG = "control";
#define TELEM_HANG_MS 120000  // app_rpt TELEM_HANG_TIME
#define LAT_WARN_S    30

ctl_t g_ctl;

static portMUX_TYPE s_mux = portMUX_INITIALIZER_UNLOCKED;
static char s_last_link[12], s_last_keyed[12], s_last_user[8];
static volatile uint32_t s_telem_until;
static volatile uint32_t s_lat_start;  // when the timer last (re)started
static volatile bool s_lat_flag;       // a link changed since the timer last ran
static volatile uint32_t s_keyup_ms;
static bool s_lat_warned;

void control_init(void)
{
    memset(&g_ctl, 0, sizeof(g_ctl));
    g_ctl.telem = g_cfg.telem_mode;
    g_ctl.lat_enabled = g_cfg.lnkact_enable;
}

bool telem_allowed(void)
{
    switch (g_ctl.telem) {
    case TELEM_ON:
        return true;
    case TELEM_TIMED:
        return (int32_t)(s_telem_until - now_ms()) > 0;
    default:
        return false;
    }
}

void telem_command_ran(void)
{
    s_telem_until = now_ms() + TELEM_HANG_MS;
}

void telem_send(const char *text)
{
    if (!telem_allowed()) {
        ESP_LOGI(TAG, "telemetry off: %s", text);
        return;
    }
    telem_send_always(text);
}

void telem_send_always(const char *text)
{
    // the CW queue holds short messages: split at spaces
    char part[REPEATER_CW_MAX];
    const char *p = text;
    while (*p) {
        while (*p == ' ')
            p++;
        size_t n = strlen(p);
        if (!n)
            break;
        if (n >= sizeof(part)) {
            n = sizeof(part) - 1;
            while (n > 0 && p[n] != ' ')
                n--;
            if (!n)
                n = sizeof(part) - 1;
        }
        memcpy(part, p, n);
        part[n] = 0;
        repeater_send_telem(part);
        p += n;
    }
}

bool telem_voice_on(void)
{
    return g_cfg.telem_voice && voice_ready();
}

void telem_say(const char *cw_text, const char *phrase)
{
    if (!telem_allowed()) {
        ESP_LOGI(TAG, "telemetry off: %s", cw_text);
        return;
    }
    if (telem_voice_on() && !(phrase && !phrase[0])) {
        char spelled[2 * REPEATER_CW_MAX];
        if (!phrase) {  // each word of the CW text, letter by letter
            int n = 0;
            for (const char *p = cw_text; *p && n < (int)sizeof(spelled) - 3; p++) {
                if (*p == ' ') {
                    if (n && spelled[n - 1] != ' ')
                        spelled[n++] = ' ';
                    continue;
                }
                if (!n || spelled[n - 1] == ' ')
                    spelled[n++] = 'C';
                spelled[n++] = *p;
            }
            spelled[n] = 0;
            phrase = spelled;
        }
        if (voice_say(phrase, true))
            return;
    }
    telem_send(cw_text);
}

void telem_complete(void)
{
    telem_say("R", "~1000,100 ~0,100 ~1000,100");
}

static void set_str(char *dst, int cap, const char *src)
{
    taskENTER_CRITICAL(&s_mux);
    strlcpy(dst, src, cap);
    taskEXIT_CRITICAL(&s_mux);
}

static void get_str(const char *src, char *out, int cap)
{
    taskENTER_CRITICAL(&s_mux);
    strlcpy(out, src, cap);
    taskEXIT_CRITICAL(&s_mux);
}

void control_set_last_link(const char *n)
{
    set_str(s_last_link, sizeof(s_last_link), n);
}
void control_get_last_link(char *o, int c)
{
    get_str(s_last_link, o, c);
}
void control_set_last_keyed(const char *n)
{
    set_str(s_last_keyed, sizeof(s_last_keyed), n);
}
void control_get_last_keyed(char *o, int c)
{
    get_str(s_last_keyed, o, c);
}
void control_set_last_user(const char *n)
{
    set_str(s_last_user, sizeof(s_last_user), n);
}
void control_get_last_user(char *o, int c)
{
    get_str(s_last_user, o, c);
}

// ---- link activity timer ---------------------------------------------------
// app_rpt counts while linkactivityflag is set (a link connected or was
// dropped by command), restarts on every local keyup, warns 30 s before the
// end, then runs lnkactmacro once and clears the flag.

void control_link_changed(void)
{
    if (!s_lat_flag) {
        s_lat_start = now_ms();
        s_lat_warned = false;
    }
    s_lat_flag = true;
}

void control_local_keyup(void)
{
    s_keyup_ms = now_ms();
}

static bool lat_running(void)
{
    return g_ctl.lat_enabled && s_lat_flag && g_cfg.lnkact_s > 0 && g_cfg.lnkact_macro[0];
}

int control_lat_left_s(void)
{
    if (!lat_running())
        return -1;
    uint32_t t = now_ms(), from = s_lat_start;
    if ((int32_t)(s_keyup_ms - from) > 0)
        from = s_keyup_ms;
    int left = g_cfg.lnkact_s - (int)((t - from) / 1000);
    return left < 0 ? 0 : left;
}

void control_tick(void)
{
    // Radio setup pauses the link activity timer. Shift the stored stamps on
    // resume so the paused time does not count as inactivity.
    static uint32_t pause_start;
    uint32_t now = now_ms();
    if (setup_mode_active()) {
        if (!pause_start)
            pause_start = now ? now : 1;
        return;
    }
    if (pause_start) {
        uint32_t dt = now - pause_start;
        if (s_lat_flag && (int32_t)(s_lat_start - pause_start) < 0)
            s_lat_start += dt;
        if (s_keyup_ms && (int32_t)(s_keyup_ms - pause_start) < 0)
            s_keyup_ms += dt;
        pause_start = 0;
    }
    static uint32_t last_keyup;
    if (s_keyup_ms != last_keyup) {
        last_keyup = s_keyup_ms;
        s_lat_warned = false;
    }
    int left = control_lat_left_s();
    if (left < 0)
        return;
    if (left <= LAT_WARN_S && !s_lat_warned && g_cfg.lnkact_s > LAT_WARN_S) {
        s_lat_warned = true;
        // app_rpt plays lnkacttimerwarn with LOCALPLAY, outside the telemetry mode
        repeater_send_telem("LAT 30");
    }
    if (left == 0) {
        ESP_LOGI(TAG, "link activity timer: running %s", g_cfg.lnkact_macro);
        s_lat_flag = false;
        commands_submit(g_cfg.lnkact_macro, CMD_SRC_INTERNAL);
    }
}
