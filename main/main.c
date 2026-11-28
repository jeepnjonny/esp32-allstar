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
#include "web.h"
#include "asl_http.h"
#include "logbuf.h"
#include "nvs_flash.h"
#include "esp_log.h"
#include "esp_timer.h"
#include "esp_ota_ops.h"
#include "esp_app_desc.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

static const char *TAG = "main";
node_state_t g_state;

uint32_t now_ms(void)   { return (uint32_t)(esp_timer_get_time() / 1000); }
uint32_t uptime_s(void) { return (uint32_t)(esp_timer_get_time() / 1000000); }

static void led_status(void)
{
    if (g_state.ptt_fault)     board_led(64, 0, 0);       // red: PTT fault
    else if (g_state.ptt_out)  board_led(40, 8, 0);       // orange: transmitting
    else if (g_state.rx_active || g_state.mic_ptt) board_led(30, 30, 0);   // yellow: receiving
    else if (g_state.ap_mode)  board_led(0, 0, 40);       // blue: setup portal
    else if (!g_state.wifi_up) board_led(20, 0, 20);      // magenta: no network
    else if (links_count_up()) board_led(0, 30, 10);      // green-cyan: linked
    else                       board_led(0, 12, 0);       // dim green: idle
}

void app_main(void)
{
    // PTT off before anything else can run
    board_init();
    logbuf_init();
    const esp_app_desc_t *app = esp_app_get_description();
    ESP_LOGI(TAG, "esp32-allstar %s (GPLv3)", app->version);

    esp_err_t e = nvs_flash_init();
    if (e == ESP_ERR_NVS_NO_FREE_PAGES || e == ESP_ERR_NVS_NEW_VERSION_FOUND) {
        nvs_flash_erase();
        nvs_flash_init();
    }
    config_init();
    links_init();
    repeater_init();
    commands_start();

    // the repeater runs without the network: audio and safety come first
    audio_start();
    safety_start();

    wifi_start();
    iax2_start();
    linkmgr_start();
    asl_http_start();
    web_start();

    // OTA rollback: mark this image good after 60 s of healthy running
    const esp_partition_t *run = esp_ota_get_running_partition();
    esp_ota_img_states_t st;
    bool pending = esp_ota_get_state_partition(run, &st) == ESP_OK && st == ESP_OTA_IMG_PENDING_VERIFY;
    uint32_t start = now_ms();

    for (;;) {
        vTaskDelay(pdMS_TO_TICKS(250));
        led_status();
        if (pending && now_ms() - start > 60000) {
            bool healthy = g_state.audio_frames > 2500 && (g_state.wifi_up || g_state.ap_mode);
            if (healthy) {
                esp_ota_mark_app_valid_cancel_rollback();
                ESP_LOGI(TAG, "new firmware marked valid");
            } else {
                ESP_LOGE(TAG, "new firmware unhealthy, rolling back");
                esp_ota_mark_app_invalid_rollback_and_reboot();
            }
            pending = false;
        }
    }
}
