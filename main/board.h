// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <stdbool.h>
#include <stdint.h>

void board_init(void);
void board_set_rx_sel(int sel);           // RX_SEL_*
void board_set_panel_spk(bool on);
void board_set_dac_mute(bool mute);
void board_set_ctcss_enc(bool on);      // true = encoder on (DB9 pin 1 pulled low)
void board_set_ptt(bool on);              // PTT_REQ
void board_toggle_hb(void);
bool board_ptt_sense(void);               // true = radio is keyed (after gate)
bool board_cos_db9(void);                 // true = line high (inverted buffer handled)
bool board_cos_din(void);
bool board_ctcss_det(void);
bool board_button(void);                  // true = pressed
int  board_adc_mv(int pin);               // ADC1 pins only
void board_status_led(bool on);           // green front-panel LED
void board_tx_led(bool on);               // red front-panel LED
