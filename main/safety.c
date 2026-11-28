// SPDX-License-Identifier: GPL-3.0-or-later
// PTT safety task (10 ms tick). The radio keys only while this task keeps
// toggling the heartbeat into the hardware gate, so a crash, hang or reboot
// unkeys within the monostable period. It also enforces the continuous-TX
// limit (shorter than the hardware maximum timeout), checks the readback,
// and samples the speaker-mic PTT and config button.
#include "safety.h"
#include "board.h"
#include "board_pins.h"
#include "config.h"
#include "node_state.h"
#include "audio.h"
#include "esp_log.h"
#include "esp_timer.h"
#include "esp_task_wdt.h"
#include "esp_system.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

static const char *TAG = "safety";
#define TICK_MS 10

void safety_ptt_test(int seconds)
{
    if (seconds > 10) seconds = 10;
    g_state.ptt_test_ms = seconds * 1000;
    audio_test_tone(seconds);
}

void wifi_start_portal(void);

static void safety_task(void *arg)
{
    esp_task_wdt_add(NULL);
    uint32_t tx_start = 0, drop_until = 0, mismatch_ms = 0;
    int ptt_db = 0, btn_ms = 0;
    bool prev_out = false;
    int hb_ms = 0, adc_ms = 0;
    for (;;) {
        vTaskDelay(pdMS_TO_TICKS(TICK_MS));
        esp_task_wdt_reset();
        uint32_t t = now_ms();

        // audio watchdog: no frame for 200 ms means the audio task is stuck
        int64_t age_us = esp_timer_get_time() - g_state.audio_last_us;
        bool audio_ok = g_state.audio_frames > 0 && age_us < 200000;

        bool want = g_state.ptt_want && audio_ok;
        if (g_state.ptt_test_ms > 0) { g_state.ptt_test_ms -= TICK_MS; want = audio_ok; }

        // continuous TX limit: force a 1 s drop so the hardware TOT never trips
        if (want && prev_out && tx_start && t - tx_start > (uint32_t)g_cfg.tx_max_s * 1000) {
            ESP_LOGW(TAG, "continuous TX limit %d s reached, dropping PTT for 1 s", g_cfg.tx_max_s);
            drop_until = t + 1000;
            g_state.ptt_forced_drop = true;
        }
        if ((int32_t)(drop_until - t) > 0) want = false;
        else g_state.ptt_forced_drop = false;

        if (want && !prev_out) tx_start = t;
        board_set_ptt(want);
        if (want) {
            hb_ms += TICK_MS;
            if (hb_ms >= 20) { hb_ms = 0; board_toggle_hb(); }
        }
        g_state.ptt_out = want;
        prev_out = want;

        // readback: the gate output should follow the request within 50 ms
        bool sense = board_ptt_sense();
        g_state.ptt_sense = sense;
        if (sense != want) mismatch_ms += TICK_MS; else mismatch_ms = 0;
        if (mismatch_ms > 50 && !g_state.ptt_fault) {
            g_state.ptt_fault = true;
            ESP_LOGE(TAG, "PTT readback mismatch: request %d, sense %d", want, sense);
        } else if (mismatch_ms == 0) g_state.ptt_fault = false;

        // speaker mic and supply, 50 Hz
        adc_ms += TICK_MS;
        if (adc_ms >= 20) {
            adc_ms = 0;
            int ptt_mv = board_adc_mv(PIN_KMIC_PTT_SENSE);
            int mic_mv = board_adc_mv(PIN_KMIC_MIC_SENSE);
            g_state.ptt_sense_mv = ptt_mv;
            g_state.mic_sense_mv = mic_mv;
            g_state.vin_mv = board_adc_mv(PIN_VIN_SENSE);
            // Thresholds are first guesses; tune once real mics are measured.
            bool sleeve = ptt_mv >= 0 && ptt_mv < 600;
            bool micline = mic_mv >= 0 && mic_mv < 250;
            bool p = g_cfg.kmic_ptt_style == KMIC_SLEEVE ? sleeve :
                     g_cfg.kmic_ptt_style == KMIC_MICLINE ? micline : (sleeve || micline);
            if (p) { if (ptt_db < 3) ptt_db++; } else if (ptt_db > 0) ptt_db--;
            if (ptt_db >= 2) g_state.mic_ptt = true;
            if (ptt_db == 0) g_state.mic_ptt = false;
        }

        // config button: hold 5 s = setup portal, 15 s = factory reset
        if (board_button()) {
            btn_ms += TICK_MS;
            if (btn_ms == 5000) { ESP_LOGW(TAG, "button: starting setup portal"); wifi_start_portal(); }
            if (btn_ms == 15000) {
                ESP_LOGW(TAG, "button: factory reset");
                board_set_ptt(false);
                config_factory_reset();
                esp_restart();
            }
        } else btn_ms = 0;
    }
}

void safety_start(void)
{
    xTaskCreatePinnedToCore(safety_task, "safety", 4096, NULL, 21, NULL, 1);
}
