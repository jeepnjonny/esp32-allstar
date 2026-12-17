// SPDX-License-Identifier: GPL-3.0-or-later
// PTT safety task (10 ms tick). It decides PTT_REQ: the repeater's request,
// gated by a running audio task, the continuous-TX limit and an OTA lockout.
// The board has no hardware time-out timer, so the tx_max_s limit here is
// the only TX time-out and always runs (the setting can't go below 30 s or
// be turned off). Once tripped, TX stays off until the input goes quiet. The audio task stops the heartbeat if this task stops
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
#include "repeater.h"
#include "esp_log.h"
#include "esp_timer.h"
#include "esp_task_wdt.h"
#include "esp_system.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

static const char *TAG = "safety";
#define TICK_MS 10

void safety_ptt_test(int port, int seconds)
{
    if (port < 0 || port >= NPORTS)
        return;
    if (seconds > 10)
        seconds = 10;
    __atomic_store_n(&g_state.port[port].ptt_test_ms, seconds * 1000, __ATOMIC_RELAXED);
    audio_test_tone(port, seconds);
}

// One port's PTT: request, TX time-out, readback.
typedef struct {
    uint32_t tx_start, drop_until, mismatch_ms, fault_until;
    bool tot;      // TX time-out tripped: held off until the input goes quiet
    int quiet_ms;  // how long nothing has asked for TX while timed out
    bool prev_out;
} ptt_ctl_t;

static ptt_ctl_t s_ptt[NPORTS];

int safety_tx_left_s(int port)
{
    if (port < 0 || port >= NPORTS || !g_state.port[port].ptt_out)
        return -1;
    const ptt_ctl_t *c = &s_ptt[port];
    int max_s = port ? g_cfg.p2_tx_max_s : g_cfg.tx_max_s;
    int32_t left = (int32_t)((uint32_t)max_s * 1000 - (now_ms() - c->tx_start));
    return left > 0 ? (left + 999) / 1000 : 0;
}

static void ptt_tick(int p, ptt_ctl_t *c, uint32_t t, bool audio_ok)
{
    port_state_t *ps = &g_state.port[p];
    int tx_max_s = p ? g_cfg.p2_tx_max_s : g_cfg.tx_max_s;
    bool on = p ? g_cfg.p2_role != P2_OFF : g_cfg.p1_role != 0;
    bool want = ps->ptt_want && audio_ok && on;
    if (__atomic_load_n(&ps->ptt_test_ms, __ATOMIC_RELAXED) > 0) {
        // Atomic subtract: a concurrent stop (store 0) is never overwritten
        // by a late decrement from this task.
        int left = __atomic_sub_fetch(&ps->ptt_test_ms, TICK_MS, __ATOMIC_RELAXED);
        if (left >= 0)
            want = audio_ok && on;  // never key a port that is off
    }
    if (g_state.ota_busy)
        want = false;  // flash writes stall audio: never TX during an update

    // TX time-out (the only one: the board has no hardware timer). After
    // tx_max_s of continuous TX the transmitter stays off until whatever
    // keeps asking for TX (a stuck COS, a link that never stops, a mic
    // held down) has been quiet for 1 s, like a classic repeater
    // time-out. Then it re-arms and sends "TOT" in CW so users know why.
    if (want && c->prev_out && c->tx_start && t - c->tx_start > (uint32_t)tx_max_s * 1000) {
        ESP_LOGW(TAG, "port %d TX time-out after %d s: off until the input goes quiet", p + 1, tx_max_s);
        c->tot = true;
        c->quiet_ms = 0;
    }
    if (c->tot) {
        c->quiet_ms = ps->ptt_want ? 0 : c->quiet_ms + TICK_MS;
        if (c->quiet_ms >= 1000) {
            c->tot = false;
            repeater_port_cw(p, "TOT");
            ESP_LOGI(TAG, "port %d TX time-out reset", p + 1);
        } else {
            want = false;
        }
    }
    ps->ptt_forced_drop = c->tot;  // shown as "TX TIME-OUT" on the dashboard
    if ((int32_t)(c->drop_until - t) > 0)
        want = false;  // short drop to reset the heartbeat gate

    if (want && !c->prev_out)
        c->tx_start = t;
    board_set_ptt(p, want);
    ps->ptt_out = want;  // the audio task toggles the heartbeat while this is set
    c->prev_out = want;

    // Readback: the gate output should follow the request within 60 ms
    // (the first heartbeat edge comes with the next 20 ms audio frame).
    bool sense = board_ptt_sense(p);
    ps->ptt_sense = sense;
    if (sense != want)
        c->mismatch_ms += TICK_MS;
    else
        c->mismatch_ms = 0;
    if (c->mismatch_ms > 60) {
        if (!ps->ptt_fault) {
            ps->ptt_faults++;
            ESP_LOGE(TAG, "port %d PTT readback mismatch: request %d, sense %d", p + 1, want, sense);
        }
        ps->ptt_fault = true;
        c->fault_until = t + 5000;  // keep the fault visible for 5 s
        // Requested but not keyed: the heartbeat gate (74LVC1G123) timed
        // out, e.g. after an audio stall, and stays latched while the
        // request is high. Drop the request for 150 ms to reset it, then resume.
        if (want && !sense) {
            c->drop_until = t + 150;
            c->mismatch_ms = 0;
        }
    } else if (ps->ptt_fault && c->mismatch_ms == 0 && (int32_t)(t - c->fault_until) >= 0) {
        ps->ptt_fault = false;
    }
}

static void safety_task(void *arg)
{
    esp_task_wdt_add(NULL);
    int ptt_db = 0, btn_ms = 0;
    int adc_ms = 0;
    for (;;) {
        vTaskDelay(pdMS_TO_TICKS(TICK_MS));
        esp_task_wdt_reset();
        uint32_t t = now_ms();
        g_state.safety_last_ms = t;  // the audio task checks this before each heartbeat edge

        // audio watchdog: no frame for 200 ms means the audio task is stuck
        bool audio_ok = g_state.audio_frames > 0 &&
                        (int32_t)(t - g_state.audio_last_ms) < 200;  // signed: the stamp may be newer than t

        for (int p = 0; p < NPORTS; p++)
            ptt_tick(p, &s_ptt[p], t, audio_ok);
        g_state.ptt_out = g_state.port[0].ptt_out || g_state.port[1].ptt_out;

        // red TX LED: on while either port is keyed, fast blink (4 Hz) on a PTT fault
        bool fault = g_state.port[0].ptt_fault || g_state.port[1].ptt_fault;
        bool red = fault ? ((t / 125) & 1) : (g_state.port[0].ptt_sense || g_state.port[1].ptt_sense);
        board_tx_led(g_cfg.status_led && red);

        // speaker mic and supply, 50 Hz
        adc_ms += TICK_MS;
        if (adc_ms >= 20) {
            adc_ms = 0;
            // two readings per pin, averaged: halves the ADC noise for free
            int ptt_mv = (board_adc_mv(PIN_KMIC_PTT_SENSE) + board_adc_mv(PIN_KMIC_PTT_SENSE)) / 2;
            int mic_mv = (board_adc_mv(PIN_KMIC_MIC_SENSE) + board_adc_mv(PIN_KMIC_MIC_SENSE)) / 2;
            g_state.ptt_sense_mv = ptt_mv;
            g_state.mic_sense_mv = mic_mv;
            // Supply: a slow running average (about 0.3 s) so TX current
            // steps and ADC noise don't make the reading jump around.
            static int vin_avg = -1;
            int vin = board_adc_mv(PIN_VIN_SENSE);
            if (vin >= 0)
                vin_avg = vin_avg < 0 ? vin * 16 : vin_avg + vin - vin_avg / 16;
            g_state.vin_mv = vin_avg < 0 ? -1 : vin_avg / 16;
            int supply_mv = g_state.vin_mv < 0 ? -1 : g_state.vin_mv * 112 / 12;  // 100k / 12k divider
            // DC input present but below the 8 V spec minimum
            g_state.supply_low = supply_mv >= 5500 && supply_mv < 8000;
            // Thresholds are first guesses; tune once real mics are measured.
            bool sleeve = ptt_mv >= 0 && ptt_mv < 600;
            bool micline = mic_mv >= 0 && mic_mv < 250;
            bool p = g_cfg.kmic_ptt_style == KMIC_SLEEVE    ? sleeve
                     : g_cfg.kmic_ptt_style == KMIC_MICLINE ? micline
                                                            : (sleeve || micline);
            if (p) {
                if (ptt_db < 3)
                    ptt_db++;
            } else if (ptt_db > 0)
                ptt_db--;
            if (ptt_db >= 2)
                g_state.mic_ptt = true;
            if (ptt_db == 0)
                g_state.mic_ptt = false;
        }

        // CONFIG button (GPIO0), held while running: 5 s = setup portal,
        // 15 s = factory reset. Both block (WiFi mode change, NVS erase), so
        // the main loop runs them; this task must keep its 10 ms tick.
        if (board_button()) {
            btn_ms += TICK_MS;
            if (btn_ms == 5000) {
                ESP_LOGW(TAG, "button: starting setup portal");
                g_state.req_portal = true;
            }
            if (btn_ms == 15000) {
                ESP_LOGW(TAG, "button: factory reset");
                g_state.req_factory_reset = true;
            }
        } else
            btn_ms = 0;
    }
}

void safety_start(void)
{
    xTaskCreatePinnedToCore(safety_task, "safety", 4096, NULL, 21, NULL, 1);
}
