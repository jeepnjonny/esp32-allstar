// SPDX-License-Identifier: GPL-3.0-or-later
#include "dtmf_auth.h"
#include "totp.h"
#include "config.h"
#include "control.h"
#include "node_state.h"
#include <string.h>
#include <stdio.h>
#include <time.h>
#include <stdlib.h>
#include "esp_log.h"
#include "freertos/FreeRTOS.h"

static const char *TAG = "dtmf_auth";

// app_rpt rpt_auth defaults
#define AUTH_TIMEOUT_S 300
#define LOCKOUT_FAILS  5
#define LOCKOUT_S      60
#define OTP_STEP_S     30
#define OTP_WINDOW     1

static struct {
    char id[5];
    uint64_t last_counter;
    int fails;
    time_t lock_until;
} s_u[CFG_MAX_DTMF_USERS];
static char s_session[5];
static volatile uint32_t s_expires_ms;
static portMUX_TYPE s_mux = portMUX_INITIALIZER_UNLOCKED;

bool dtmf_auth_enabled(void)
{
    for (int i = 0; i < CFG_MAX_DTMF_USERS; i++)
        if (g_cfg.dtmf_users[i].id[0])
            return true;
    return false;
}

bool dtmf_auth_active(void)
{
    bool on;
    taskENTER_CRITICAL(&s_mux);
    if (s_session[0] && (int32_t)(s_expires_ms - now_ms()) <= 0)
        s_session[0] = 0;
    on = s_session[0] != 0;
    taskEXIT_CRITICAL(&s_mux);
    return on;
}

void dtmf_auth_touch(void)
{
    if (dtmf_auth_active())
        s_expires_ms = now_ms() + AUTH_TIMEOUT_S * 1000;
}

int dtmf_auth_left_s(void)
{
    if (!dtmf_auth_active())
        return 0;
    return (int)((s_expires_ms - now_ms()) / 1000);
}

bool dtmf_auth_user(char *id, int cap)
{
    taskENTER_CRITICAL(&s_mux);
    strlcpy(id, s_session, cap);
    taskEXIT_CRITICAL(&s_mux);
    return id[0] && dtmf_auth_active();
}

void dtmf_auth_logout(void)
{
    taskENTER_CRITICAL(&s_mux);
    s_session[0] = 0;
    taskEXIT_CRITICAL(&s_mux);
}

// lockout and replay state follows the user's ID, not its slot in the list
static int user_state(const char *id)
{
    int free_i = -1;
    for (int i = 0; i < CFG_MAX_DTMF_USERS; i++) {
        if (strcmp(s_u[i].id, id) == 0)
            return i;
        if (free_i < 0 && !s_u[i].id[0])
            free_i = i;
    }
    if (free_i < 0)
        free_i = 0;  // users were replaced: reuse a slot
    memset(&s_u[free_i], 0, sizeof(s_u[free_i]));
    strcpy(s_u[free_i].id, id);
    return free_i;
}

int dtmf_auth_login(const char *d)
{
    if (!dtmf_auth_enabled())
        return AUTH_DISABLED;
    if (strlen(d) != 10 || strspn(d, "0123456789") != 10)
        return AUTH_BAD;
    char id[5], code[7];
    memcpy(id, d, 4);
    id[4] = 0;
    memcpy(code, d + 4, 6);
    code[6] = 0;
    bool known = false;
    for (int i = 0; i < CFG_MAX_DTMF_USERS; i++)
        known |= strcmp(g_cfg.dtmf_users[i].id, id) == 0;
    if (!known) {
        ESP_LOGW(TAG, "login: unknown ID %s", id);
        return AUTH_BAD;
    }
    time_t now = time(NULL);
    struct tm tm;
    if (!gmtime_r(&now, &tm) || tm.tm_year < 120) {
        ESP_LOGW(TAG, "login: the clock is not set yet (no NTP)");
        return AUTH_NO_CLOCK;
    }
    int u = user_state(id);
    if (s_u[u].lock_until > now) {
        ESP_LOGW(TAG, "login: %s is locked out", id);
        return AUTH_LOCKED;
    }

    char key[16], b32[80];
    uint8_t secret[64];
    snprintf(key, sizeof(key), "otp_%s", id);
    int klen = secret_get(key, b32, sizeof(b32)) ? totp_base32_decode(b32, secret, sizeof(secret)) : -1;
    if (klen <= 0) {
        ESP_LOGW(TAG, "login: no key set for %s", id);
        return AUTH_BAD;
    }
    uint32_t want = (uint32_t)atoi(code);
    uint64_t now_c = (uint64_t)now / OTP_STEP_S;
    bool ok = false;
    uint64_t hit = 0;
    for (int k = -OTP_WINDOW; k <= OTP_WINDOW && !ok; k++) {
        uint64_t c = now_c + k;
        if (c <= s_u[u].last_counter)
            continue;  // a code works once
        if (totp_code(secret, klen, c) == want) {
            ok = true;
            hit = c;
        }
    }
    memset(secret, 0, sizeof(secret));
    memset(b32, 0, sizeof(b32));
    if (!ok) {
        if (++s_u[u].fails >= LOCKOUT_FAILS) {
            s_u[u].lock_until = now + LOCKOUT_S;
            s_u[u].fails = 0;
            ESP_LOGW(TAG, "login: %s locked out for %d s after %d bad codes", id, LOCKOUT_S, LOCKOUT_FAILS);
        } else
            ESP_LOGW(TAG, "login: bad code for %s", id);
        return AUTH_BAD;
    }
    s_u[u].last_counter = hit;
    s_u[u].fails = 0;
    taskENTER_CRITICAL(&s_mux);
    strcpy(s_session, id);
    s_expires_ms = now_ms() + AUTH_TIMEOUT_S * 1000;
    taskEXIT_CRITICAL(&s_mux);
    control_set_last_user(id);
    ESP_LOGI(TAG, "%s logged in", id);
    return AUTH_OK;
}
