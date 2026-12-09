// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <stdbool.h>
#include <stdint.h>

void board_init(void);
void board_set_panel_spk(bool on);
void board_set_dac_mute(bool mute);
void board_set_ptt(int port, bool on);    // port 0 or 1: PTT request
void board_toggle_hb(void);               // shared heartbeat for both PTT gates
bool board_ptt_sense(int port);           // true = radio is keyed (after the gate)
bool board_cos(int port);                 // true = the radio's COS line is high (buffer inversion handled)
bool board_button(void);                  // true = pressed
int  board_adc_mv(int pin);               // ADC1 pins only
void board_status_led(bool on);           // green front-panel LED
void board_tx_led(bool on);               // red front-panel LED
