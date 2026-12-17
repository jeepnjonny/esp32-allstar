// SPDX-License-Identifier: GPL-3.0-or-later
// Radio setup mode. Entered from the web wizard: the repeater, links,
// DTMF commands and the scheduler stop, while audio metering, the raw COS
// pins and the 10 s PTT test tone keep working. The page sends a keepalive
// every 10 s; if it disappears (closed tab, lost network) normal operation
// returns after 30 s. Safety stays on: the TX time-out, PTT readback and
// heartbeat gate are untouched.
#include "setup_mode.h"
#include "node_state.h"
#include "safety.h"
#include "repeater.h"
#include "links.h"
#include "portlink.h"
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

static const char *TAG = "setup";
#define SETUP_TIMEOUT_MS 30000

static volatile uint32_t s_touch_ms;

bool setup_mode_active(void)
{
    return g_state.setup_mode;
}

void setup_mode_enter(void)
{
    if (!g_state.setup_mode) {
        g_state.setup_mode = true;  // first, so nothing new can start while links drop
        ESP_LOGI(TAG, "radio setup mode on: links dropped, repeating paused");
        for (int p = 0; p < NPORTS; p++)
            safety_ptt_test(p, 0);
        portlink_suspend();
        linkmgr_suspend_all();
        repeater_reset_request();
    }
    s_touch_ms = now_ms();
}

void setup_mode_touch(void)
{
    if (g_state.setup_mode)
        s_touch_ms = now_ms();
}

void setup_mode_leave(void)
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

void setup_mode_tick(void)
{
    if (g_state.setup_mode && (uint32_t)(now_ms() - s_touch_ms) > SETUP_TIMEOUT_MS) {
        ESP_LOGW(TAG, "radio setup mode timed out (page closed?)");
        setup_mode_leave();
    }
}
