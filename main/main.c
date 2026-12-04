// SPDX-License-Identifier: GPL-3.0-or-later
// ESP32-S3 AllStar node: startup and health checks.
#include "board.h"
#include "config.h"
#include "node_state.h"
#include "links.h"
#include "iax2.h"
#include "audio.h"
#include "repeater.h"
#include "safety.h"
#include "commands.h"
#include "wifi.h"
#include "eth.h"
#include "ota.h"
#include "web.h"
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

uint32_t now_ms(void)   { return (uint32_t)(esp_timer_get_time() / 1000); }
uint32_t uptime_s(void) { return (uint32_t)(esp_timer_get_time() / 1000000); }

static void led_status(void)
{
    if (!g_cfg.status_led)     board_led(0, 0, 0);        // turned off in Settings > System
    else if (g_state.ptt_fault)     board_led(64, 0, 0);       // red: PTT fault
    else if (g_state.ptt_out)  board_led(40, 8, 0);       // orange: transmitting
    else if (g_state.rx_active || g_state.mic_ptt) board_led(30, 30, 0);   // yellow: receiving
    else if (g_state.ap_mode)  board_led(0, 0, 40);       // blue: setup portal
    else if (!g_state.net_up) board_led(20, 0, 20);      // magenta: no network
    else if (links_count_up()) board_led(0, 30, 10);      // green-cyan: linked
    else                       board_led(0, 12, 0);       // dim green: idle
}

static const char *reset_reason_text(esp_reset_reason_t r)
{
    switch (r) {
    case ESP_RST_POWERON:  return "power on";
    case ESP_RST_SW:       return "restart (settings, update or reboot)";
    case ESP_RST_PANIC:    return "crash (panic)";
    case ESP_RST_INT_WDT:
    case ESP_RST_TASK_WDT:
    case ESP_RST_WDT:      return "watchdog";
    case ESP_RST_BROWNOUT: return "brownout (supply dipped)";
    case ESP_RST_DEEPSLEEP:return "deep sleep";
    case ESP_RST_EXT:      return "reset button";
    case ESP_RST_USB:      return "USB";
    default:               return "unknown";
    }
}

// cJSON builds the status pushes, settings and the GitHub release list.
// Put those allocations in PSRAM so they don't eat internal RAM, which
// WiFi, lwIP and TLS need. Falls back to internal RAM if PSRAM is full.
static void *json_malloc(size_t n) { return heap_caps_malloc_prefer(n, 2, MALLOC_CAP_SPIRAM, MALLOC_CAP_DEFAULT); }

void app_main(void)
{
    // PTT off before anything else can run
    board_init();
    logbuf_init();
    const esp_app_desc_t *app = esp_app_get_description();
    ESP_LOGI(TAG, "esp32-allstar %s (GPLv3)", app->version);
    esp_reset_reason_t rr = esp_reset_reason();
    g_state.reset_reason = reset_reason_text(rr);
    if (rr == ESP_RST_BROWNOUT || rr == ESP_RST_PANIC || rr == ESP_RST_TASK_WDT || rr == ESP_RST_INT_WDT || rr == ESP_RST_WDT)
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
    ota_init();
    links_init();
    repeater_init();
    commands_start();

    // the repeater runs without the network: audio and safety come first
    audio_start();
    safety_start();

    wifi_start();
    eth_start();
    iax2_start();
    linkmgr_start();
    asl_http_start();
    web_start();

    for (;;) {
        vTaskDelay(pdMS_TO_TICKS(250));
        led_status();
        ota_health_tick();
        config_tick();
        // events raised in the audio task, logged here so the real-time path never logs
        static uint32_t seen_timeouts;
        if (g_state.timeouts != seen_timeouts) {
            seen_timeouts = g_state.timeouts;
            ESP_LOGW(TAG, "RX timeout after %d s", g_cfg.tot_s);
        }
        // CONFIG button actions, flagged by the safety task
        if (g_state.req_portal) { g_state.req_portal = false; wifi_start_portal(); }
        if (g_state.req_factory_reset) {
            board_set_ptt(false);
            config_factory_reset();
            esp_restart();
        }
    }
}
