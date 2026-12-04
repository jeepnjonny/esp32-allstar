// SPDX-License-Identifier: GPL-3.0-or-later
// PTT safety task (10 ms tick). It decides PTT_REQ: the repeater's request,
// gated by a running audio task, the continuous-TX limit and an OTA lockout.
// The board has no hardware time-out timer, so the tx_max_s limit here is
// the only TX time-out and always runs (the setting can't go below 30 s or
// be turned off). The audio task stops the heartbeat if this task stops
// ticking, so a hung safety task also unkeys the radio. The heartbeat that keeps the
// hardware gate open is toggled by the audio task on every frame (audio.c),
// so if audio stops for any reason the gate unkeys the radio by itself.
// This task also checks the PTT readback, samples the speaker-mic PTT and
// the supply, and watches the CONFIG button (actions run in the main loop,
// because they block).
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

static void safety_task(void *arg)
{
    esp_task_wdt_add(NULL);
    uint32_t tx_start = 0, drop_until = 0, mismatch_ms = 0, fault_until = 0;
    int ptt_db = 0, btn_ms = 0;
    bool prev_out = false;
    int adc_ms = 0;
    for (;;) {
        vTaskDelay(pdMS_TO_TICKS(TICK_MS));
        esp_task_wdt_reset();
        uint32_t t = now_ms();
        g_state.safety_last_ms = t;           // the audio task checks this before each heartbeat edge

        // audio watchdog: no frame for 200 ms means the audio task is stuck
        bool audio_ok = g_state.audio_frames > 0 && (int32_t)(t - g_state.audio_last_ms) < 200;   // signed: the stamp may be newer than t

        bool want = g_state.ptt_want && audio_ok;
        if (g_state.ptt_test_ms > 0) { g_state.ptt_test_ms -= TICK_MS; want = audio_ok; }
        if (g_state.ota_busy) want = false;     // flash writes stall audio: never TX during an update

        // continuous TX limit (the only TX time-out): force a 1 s drop
        if (want && prev_out && tx_start && t - tx_start > (uint32_t)g_cfg.tx_max_s * 1000) {
            ESP_LOGW(TAG, "continuous TX limit %d s reached, dropping PTT for 1 s", g_cfg.tx_max_s);
            drop_until = t + 1000;
            g_state.ptt_forced_drop = true;
        }
        if ((int32_t)(drop_until - t) > 0) want = false;
        else g_state.ptt_forced_drop = false;

        if (want && !prev_out) tx_start = t;
        board_set_ptt(want);
        g_state.ptt_out = want;               // the audio task toggles the heartbeat while this is set
        prev_out = want;

        // Readback: the gate output should follow the request within 60 ms
        // (the first heartbeat edge comes with the next 20 ms audio frame).
        bool sense = board_ptt_sense();
        g_state.ptt_sense = sense;
        if (sense != want) mismatch_ms += TICK_MS; else mismatch_ms = 0;
        if (mismatch_ms > 60) {
            if (!g_state.ptt_fault) {
                g_state.ptt_faults++;
                ESP_LOGE(TAG, "PTT readback mismatch: request %d, sense %d", want, sense);
            }
            g_state.ptt_fault = true;
            fault_until = t + 5000;           // keep the fault visible for 5 s
            // Requested but not keyed: the heartbeat gate (74LVC1G123) timed
            // out, e.g. after an audio stall, and stays latched while PTT_REQ
            // is high. Drop the request for 150 ms to reset it, then resume.
            if (want && !sense) {
                drop_until = t + 150;
                mismatch_ms = 0;
            }
        } else if (g_state.ptt_fault && mismatch_ms == 0 && (int32_t)(t - fault_until) >= 0) {
            g_state.ptt_fault = false;
        }

        // red TX LED: on while keyed, fast blink (4 Hz) on a PTT fault
        bool red = g_state.ptt_fault ? ((t / 125) & 1) : sense;
        board_tx_led(g_cfg.status_led && red);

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

        // CONFIG button (GPIO0), held while running: 5 s = setup portal,
        // 15 s = factory reset. Both block (WiFi mode change, NVS erase), so
        // the main loop runs them; this task must keep its 10 ms tick.
        if (board_button()) {
            btn_ms += TICK_MS;
            if (btn_ms == 5000) { ESP_LOGW(TAG, "button: starting setup portal"); g_state.req_portal = true; }
            if (btn_ms == 15000) { ESP_LOGW(TAG, "button: factory reset"); g_state.req_factory_reset = true; }
        } else btn_ms = 0;
    }
}

void safety_start(void)
{
    xTaskCreatePinnedToCore(safety_task, "safety", 4096, NULL, 21, NULL, 1);
}
