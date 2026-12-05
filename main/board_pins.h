// SPDX-License-Identifier: GPL-3.0-or-later
// GPIO map for the rev A board (schematic draft 3). Must match the KiCad
// schematic in hardware/kicad/. In firmware, change pins here only.
#pragma once
#include "sdkconfig.h"     // dev-board options (menuconfig > AllStar node: dev board testing)

// Speaker mic (Kenwood K1) sense, ADC1
#define PIN_KMIC_MIC_SENSE   1   // ADC1_CH0, mic line DC level
#define PIN_KMIC_PTT_SENSE   2   // ADC1_CH1, low = PTT (10k pull-up)
#define PIN_VIN_SENSE        4   // ADC1_CH3, supply divider

// Radio port inputs, all through NPN buffers: pin LOW = input HIGH
#define PIN_COS_DB9          5
#define PIN_COS_DIN          6
#define PIN_CTCSS_DET        7

// PTT chain
#define PIN_PTT_SENSE        8   // readback after the hardware gate, via 100k; input only
#define PIN_PTT_REQ          9   // high = request TX, external pull-down
#define PIN_PTT_HB          10   // toggle <= 100 ms while PTT_REQ high
#define PIN_CTCSS_ENC       11   // high = encoder on: a 2N7002 pulls DB9 pin 1 low

// RX audio mux (74HC4052): B A
#define PIN_RX_SEL_A        12
#define PIN_RX_SEL_B        13

#define PIN_DAC_XSMT        14   // PCM5102A soft mute, low = mute
#define PIN_PANEL_SPK_EN    15   // MOSFET in panel speaker return
// GPIO16 is unused: the LM386 is always powered (no switch, no pops).
// Speakers are muted with DAC_XSMT or digitally.

// I2S0, shared by PCM1808 (ADC) and PCM5102A (DAC), S3 is master
#define PIN_I2S_MCLK        17
#define PIN_I2S_BCLK        18
#define PIN_I2S_WS          21
#if CONFIG_ALLSTAR_DEVKIT_V11_SWAP
#define PIN_I2S_DOUT        48   // dev board only: keeps the v1.1 RGB LED (GPIO38) dark
#else
#define PIN_I2S_DOUT        38   // to PCM5102A
#endif
#define PIN_I2S_DIN         39   // from PCM1808

// Front-panel LEDs, plain GPIO, active high (each through 1k)
#define PIN_STATUS_LED      40   // green: network / setup state
#define PIN_TX_LED          16   // red: transmitting (blinks on a PTT fault)

// ESP32-S3 dev boards (DevKitC-1 and clones) carry their own WS2812 RGB LED:
// on GPIO48 on v1.0 boards, GPIO38 on v1.1. Our board has no LED on either
// pin, but on a dev board it would light up from a floating pin or from the
// Ethernet/I2S signals that share those pins, so board_init() turns it off.
#define PIN_DEVKIT_LED_V10  48   // shared with PIN_ETH_MOSI
#define PIN_DEVKIT_LED_V11  38   // shared with PIN_I2S_DOUT
// CONFIG button, shared with BOOT on GPIO0 (10k pull-up, active low).
// Held at power-up it enters USB download mode, so every button action
// (setup hotspot, factory reset) is "hold while running", never at boot.
#define PIN_CFG_BTN          0

// Optional SA818 / DRA818 radio module (draft 3). UART1 at 9600 8N1.
// GPIO45 and GPIO46 are strapping pins: both have pull-downs on the board
// and must stay low at reset, so they are only driven after boot.
#define PIN_SA818_TX        46   // to the module's RXD (via 1k)
#define PIN_SA818_RX        41   // from the module's TXD
#define PIN_SA818_HL        45   // high = 2N7002 on = low power (0.5 W); low = 1 W

// Ethernet add-on socket (W5500, WIZ850io-style), SPI2. No presence pin:
// the driver probes the W5500 version register. These pins replace the
// old expansion I2C (47/48) and UART0 (43/44) headers, so the console is
// the native USB Serial/JTAG port.
#define PIN_ETH_SCLK        47
#if CONFIG_ALLSTAR_DEVKIT_V11_SWAP
#define PIN_ETH_MOSI        38   // dev board only (see PIN_I2S_DOUT)
#else
#define PIN_ETH_MOSI        48
#endif
#define PIN_ETH_MISO        42
#define PIN_ETH_CS           3   // 10k pull-up
#if CONFIG_ALLSTAR_ETH_POLL
#define PIN_ETH_INT         -1   // dev board: polled, GPIO44 left to the USB-UART chip
#define PIN_ETH_RST         -1
#else
#define PIN_ETH_INT         44   // active low, 10k pull-up
#define PIN_ETH_RST         43   // active low, 10k pull-up
#endif

// Mux codes (B<<1 | A)
#define RX_SEL_DB9           0
#define RX_SEL_DIN_FLAT      1   // mini-DIN pin 4
#define RX_SEL_DIN_DEEMPH    2   // mini-DIN pin 5
#define RX_SEL_MODULE        3   // SA818/DRA818 audio (mute it digitally when not fitted)
