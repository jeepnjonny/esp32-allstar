// SPDX-License-Identifier: GPL-3.0-or-later
// Radio setup mode. Entered from the web wizard: the repeater, links,
// DTMF commands and the scheduler stop, while audio metering, the raw COS
// pins and the 10 s PTT test tone keep working. The page sends a keepalive
// every 10 s; if it disappears (closed tab, locked phone, lost network)
// normal operation returns after 3 minutes. Safety stays on: the TX
// time-out, PTT readback and heartbeat gate are untouched.
//
// One wizard owns setup mode: the web session (login cookie) and the page's
// own random id that started it. Other sessions and other tabs cannot take
// it over or end it, and other sessions cannot change anything on the node
// until it ends (web.c checks setup_mode_session_ok()).
#include "setup_mode.h"
#include "node_state.h"
#include "safety.h"
#include "repeater.h"
#include "links.h"
#include "portlink.h"
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include <string.h>

static const char *TAG = "setup";
#define SETUP_TIMEOUT_MS 180000  // a locked phone stops the page's keepalive

static volatile uint32_t s_touch_ms;
// Owner of setup mode. Written and read on the httpd task only (the main
// loop's timeout reads just the flag and the time).
static char s_owner_tok[33], s_owner_id[33];

bool setup_mode_active(void)
{
    return g_state.setup_mode;
}

static bool is_owner(const char *tok, const char *id)
{
    return tok && id && tok[0] && id[0] && strcmp(tok, s_owner_tok) == 0 && strcmp(id, s_owner_id) == 0;
}

bool setup_mode_enter(const char *tok, const char *id)
{
    if (!tok || !id || !tok[0] || !id[0])
        return false;
    if (g_state.setup_mode) {
        if (!is_owner(tok, id))
            return false;  // another window or session runs the wizard
        s_touch_ms = now_ms();
        return true;
    }
    strlcpy(s_owner_tok, tok, sizeof(s_owner_tok));
    strlcpy(s_owner_id, id, sizeof(s_owner_id));
    s_touch_ms = now_ms();
    g_state.setup_mode = true;  // first, so nothing new can start while links drop
    ESP_LOGI(TAG, "radio setup mode on: links dropped, repeating paused");
    for (int p = 0; p < NPORTS; p++)
        safety_ptt_test(p, 0);
    portlink_suspend();
    linkmgr_suspend_all();
    repeater_reset_request();
    return true;
}

bool setup_mode_touch(const char *tok, const char *id)
{
    if (!g_state.setup_mode || !is_owner(tok, id))
        return false;
    s_touch_ms = now_ms();
    return true;
}

bool setup_mode_session_ok(const char *tok)
{
    return !g_state.setup_mode || (tok && tok[0] && strcmp(tok, s_owner_tok) == 0);
}

static void leave(void)
{
    if (!g_state.setup_mode)
        return;
    for (int p = 0; p < NPORTS; p++)
        safety_ptt_test(p, 0);
    repeater_reset_request();
    g_state.setup_mode = false;
    portlink_resume();
    ESP_LOGI(TAG, "radio setup mode off");
}

bool setup_mode_leave(const char *tok, const char *id)
{
    if (!g_state.setup_mode)
        return true;
    if (!is_owner(tok, id))
        return false;
    leave();
    return true;
}

void setup_mode_tick(void)
{
    if (g_state.setup_mode && (uint32_t)(now_ms() - s_touch_ms) > SETUP_TIMEOUT_MS) {
        ESP_LOGW(TAG, "radio setup mode timed out (page closed?)");
        leave();
    }
}
