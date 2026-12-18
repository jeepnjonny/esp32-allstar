// SPDX-License-Identifier: GPL-3.0-or-later
// ESP32-S3 AllStar node: startup and health checks.
#include "voice.h"
#include "board.h"
#include "portlink.h"
#include "serial_bridge.h"
#include "cat.h"
#include "radio_profiles.h"
#include "config.h"
#include "node_state.h"
#include "links.h"
#include "iax2.h"
#include "audio.h"
#include "repeater.h"
#include "safety.h"
#include "commands.h"
#include "control.h"
#include "sched.h"
#include "wifi.h"
#include "eth.h"
#include "ota.h"
#include "web.h"
#include "setup_mode.h"
#include "mdns_lite.h"
#include "asl_http.h"
#include "logbuf.h"
#include "nvs_flash.h"
#include "esp_log.h"
#include "esp_timer.h"
#include "esp_app_desc.h"
#include "esp_system.h"
#include "esp_heap_caps.h"
#include "cJSON.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

static const char *TAG = "main";
node_state_t g_state;

uint32_t now_ms(void)
{
    return (uint32_t)(esp_timer_get_time() / 1000);
}
uint32_t uptime_s(void)
{
    return (uint32_t)(esp_timer_get_time() / 1000000);
}

// Green status LED, called every 250 ms. One colour, so states are blink
// patterns. The red TX LED is driven by the safety task, which knows the
// PTT state within 10 ms.
static void led_status(void)
{
    static uint8_t tick;  // 250 ms steps
    tick++;
    bool on;
    if (!g_cfg.status_led)
        on = false;  // turned off in Settings > System
    else if (g_state.ap_mode)
        on = tick & 1;  // fast blink: setup network is on
    else if (!g_state.net_up)
        on = (tick & 7) < 4;  // slow blink: no network
    else if (g_state.port[0].rx_active || g_state.port[1].rx_active || g_state.mic_ptt)
        on = (tick & 3) != 0;  // short off-flicker: receiving
    else
        on = true;  // steady: network up, ready
    board_status_led(on);
}

static const char *reset_reason_text(esp_reset_reason_t r)
{
    switch (r) {
    case ESP_RST_POWERON:
        return "power on";
    case ESP_RST_SW:
        return "restart (settings, update or reboot)";
    case ESP_RST_PANIC:
        return "crash (panic)";
    case ESP_RST_INT_WDT:
    case ESP_RST_TASK_WDT:
    case ESP_RST_WDT:
        return "watchdog";
    case ESP_RST_BROWNOUT:
        return "brownout (supply dipped)";
    case ESP_RST_DEEPSLEEP:
        return "deep sleep";
    case ESP_RST_EXT:
        return "reset button";
    case ESP_RST_USB:
        return "USB";
    default:
        return "unknown";
    }
}

// cJSON builds the status pushes, settings and the GitHub release list.
// Put those allocations in PSRAM so they don't eat internal RAM, which
// WiFi, lwIP and TLS need. Falls back to internal RAM if PSRAM is full.
static void *json_malloc(size_t n)
{
    return heap_caps_malloc_prefer(n, 2, MALLOC_CAP_SPIRAM, MALLOC_CAP_DEFAULT);
}

void app_main(void)
{
    // PTT off before anything else can run
    board_init();
    logbuf_init();
    const esp_app_desc_t *app = esp_app_get_description();
    ESP_LOGI(TAG, "esp32-allstar %s (GPLv3)", app->version);
    esp_reset_reason_t rr = esp_reset_reason();
    g_state.reset_reason = reset_reason_text(rr);
    if (rr == ESP_RST_BROWNOUT || rr == ESP_RST_PANIC || rr == ESP_RST_TASK_WDT || rr == ESP_RST_INT_WDT ||
        rr == ESP_RST_WDT)
        ESP_LOGW(TAG, "last reset: %s", g_state.reset_reason);
    else
        ESP_LOGI(TAG, "last reset: %s", g_state.reset_reason);
    cJSON_Hooks hooks = { .malloc_fn = json_malloc, .free_fn = free };
    cJSON_InitHooks(&hooks);

    esp_err_t e = nvs_flash_init();
    if (e == ESP_ERR_NVS_NO_FREE_PAGES || e == ESP_ERR_NVS_NEW_VERSION_FOUND) {
        nvs_flash_erase();
        nvs_flash_init();
    }
    config_init();
    radio_profiles_init();
    control_init();  // control operator switches start from the settings
    ota_init();
    links_init();
    repeater_init();
    commands_start();
    sched_init();      // entries and the run task; its clock starts "kept" if the time survived a restart
    portlink_start();  // port 2 linked at start-up, if set
    voice_start();     // word pack and recordings, mounted in the background

    // the repeater runs without the network: audio and safety come first
    audio_start();
    safety_start();

    wifi_start();
    eth_start();
    iax2_start();
    linkmgr_start();
    asl_http_start();
    web_start();
    mdns_lite_start();
    serial_bridge_start();  // idle until turned on in Settings
    cat_start();            // radio control, idle until a radio is chosen

    for (;;) {
        vTaskDelay(pdMS_TO_TICKS(250));
        led_status();
        ota_health_tick();
        config_tick();
        repeater_timeout_poll();
        setup_mode_tick();
        // events raised in the audio task, logged here so the real-time path never logs
        static uint32_t seen_timeouts;
        if (g_state.timeouts != seen_timeouts) {
            seen_timeouts = g_state.timeouts;
            ESP_LOGW(TAG, "RX timeout");
        }
        // CONFIG button actions, flagged by the safety task
        if (g_state.req_portal) {
            g_state.req_portal = false;
            wifi_start_portal();
        }
        if (g_state.req_factory_reset) {
            board_set_ptt(0, false);
            board_set_ptt(1, false);
            config_factory_reset();
            esp_restart();
        }
    }
}
