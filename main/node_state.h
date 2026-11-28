// SPDX-License-Identifier: GPL-3.0-or-later
// Live runtime state shared between tasks (written by one owner each,
// read by the web UI). Plain volatile fields: single-word reads are atomic.
#pragma once
#include <stdint.h>
#include <stdbool.h>

typedef struct {
    // radio port (owner: audio task)
    volatile bool  rx_cos, rx_ctcss, rx_vox, rx_active, rx_timed_out;
    volatile float rx_dbfs, tx_dbfs, mic_dbfs, spk_dbfs;
    volatile bool  tx_audio;            // something is being sent to TX
    // speaker mic (owner: safety task)
    volatile bool  mic_ptt;
    volatile int   mic_sense_mv, ptt_sense_mv, vin_mv;
    // PTT (owner: safety task)
    volatile bool  ptt_want;            // repeater wants TX (owner: audio)
    volatile bool  ptt_out, ptt_sense, ptt_fault, ptt_forced_drop;
    volatile int   ptt_test_ms;         // >0: web PTT test running
    // health
    volatile uint32_t audio_frames;
    volatile int64_t  audio_last_us;
    volatile int      audio_overruns;
    // network (owner: wifi module)
    volatile bool  net_up, ap_mode;     // net_up: WiFi or Ethernet has an address
    volatile bool  eth_present, eth_link, eth_up, sta_up;
    volatile int   rssi;
    char           ip[16];
    // registration (owner: asl_http)
    volatile bool  reg_ok;
    char           reg_msg[96];
    volatile uint32_t reg_last_s;
    // counters
    volatile uint32_t keyups, tx_ms_total, timeouts, cmds;
    volatile uint32_t boot_s;
} node_state_t;

extern node_state_t g_state;

uint32_t now_ms(void);
uint32_t uptime_s(void);
