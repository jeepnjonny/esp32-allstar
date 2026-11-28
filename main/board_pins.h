// SPDX-License-Identifier: GPL-3.0-or-later
// GPIO map for the rev A board. Source of truth: the schematic's
// "Pin map, rev A draft". Change pins here only.
#pragma once

// Speaker mic (Kenwood K1) sense, ADC1
#define PIN_KMIC_MIC_SENSE   1   // ADC1_CH0, mic line DC level
#define PIN_KMIC_PTT_SENSE   2   // ADC1_CH1, low = PTT (10k pull-up)
#define PIN_VIN_SENSE        4   // ADC1_CH3, supply divider

// Radio port inputs, all through NPN buffers: pin LOW = input HIGH
#define PIN_COS_DB9          5
#define PIN_COS_DIN          6
#define PIN_CTCSS_DET        7

// PTT chain
#define PIN_PTT_SENSE        8   // readback after the hardware safety gate
#define PIN_PTT_REQ          9   // high = request TX, external pull-down
#define PIN_PTT_HB          10   // toggle <= 100 ms while PTT_REQ high
#define PIN_CTCSS_ENC       11   // open drain, active low

// RX audio mux (74HC4052): B A
#define PIN_RX_SEL_A        12
#define PIN_RX_SEL_B        13

#define PIN_DAC_XSMT        14   // PCM5102A soft mute, low = mute
#define PIN_PANEL_SPK_EN    15   // MOSFET in panel speaker return
#define PIN_AMP_EN          16   // LM386 supply enable

// I2S0, shared by PCM1808 (ADC) and PCM5102A (DAC), S3 is master
#define PIN_I2S_MCLK        17
#define PIN_I2S_BCLK        18
#define PIN_I2S_WS          21
#define PIN_I2S_DOUT        38   // to PCM5102A
#define PIN_I2S_DIN         39   // from PCM1808

#define PIN_STATUS_LED      40   // WS2812B
#define PIN_CFG_BTN         41   // pull-up, active low
#define PIN_SPARE           42
#define PIN_EXP_SDA         47
#define PIN_EXP_SCL         48

// Mux codes (B<<1 | A)
#define RX_SEL_DB9           0
#define RX_SEL_DIN_FLAT      1   // mini-DIN pin 4
#define RX_SEL_DIN_DEEMPH    2   // mini-DIN pin 5
#define RX_SEL_MUTE          3
