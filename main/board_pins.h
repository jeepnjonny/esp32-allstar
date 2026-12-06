// SPDX-License-Identifier: GPL-3.0-or-later
// GPIO map for the rev A board (schematic draft 3). Must match the KiCad
// schematic in hardware/kicad/. In firmware, change pins here only.
#pragma once
#include "sdkconfig.h"     // dev-board options (menuconfig > AllStar node: dev board testing)

// Speaker mic (Kenwood K1) sense, ADC1
#define PIN_KMIC_MIC_SENSE   1   // ADC1_CH0, mic line DC level
#define PIN_KMIC_PTT_SENSE   2   // ADC1_CH1, low = PTT (10k pull-up)
#define PIN_VIN_SENSE        8   // ADC1_CH7, supply divider

// I2S0, shared by PCM1808 (ADC) and PCM5102A (DAC), S3 is master.
// Same GPIOs as the Radio Test Box rev A (same codec pair), so one
// breadboard codec setup serves both projects.
#define PIN_I2S_BCLK         4
#define PIN_I2S_WS           5
#define PIN_I2S_DOUT         6   // to PCM5102A
#define PIN_I2S_DIN          7   // from PCM1808
#define PIN_DAC_XSMT        15   // PCM5102A soft mute, low = mute (10k pull-down)
#define PIN_I2S_MCLK        16   // 256 fs to PCM1808 SCKI (through 33 ohm)

// Radio port inputs, all through NPN buffers: pin LOW = input HIGH
#define PIN_COS_DB9         17
#define PIN_COS_DIN         18
#define PIN_CTCSS_DET       21

// PTT chain
#define PIN_PTT_SENSE       14   // readback after the hardware gate, via 100k; input only
#define PIN_PTT_REQ          9   // high = request TX, external pull-down
#define PIN_PTT_HB          10   // toggle <= 100 ms while PTT_REQ high
#define PIN_CTCSS_ENC       11   // high = encoder on: a 2N7002 pulls DB9 pin 1 low

// RX audio mux (74HC4052): B A
#define PIN_RX_SEL_A        12
#define PIN_RX_SEL_B        13

// Panel speaker MOSFET. On a bare DevKitC-1 v1.1 this pin also feeds the
// onboard RGB LED; switching the panel speaker may glitch it (cosmetic).
#define PIN_PANEL_SPK_EN    38
// The LM386 is always powered (no switch, no pops).
// Speakers are muted with DAC_XSMT or digitally.

// Front-panel LEDs, plain GPIO, active high (each through 1k)
#define PIN_STATUS_LED      40   // green: network / setup state
#define PIN_TX_LED          39   // red: transmitting (blinks on a PTT fault)

// ESP32-S3 dev boards (DevKitC-1 and clones) carry their own WS2812 RGB LED:
// on GPIO48 on v1.0 boards, GPIO38 on v1.1. Our board has no LED on either
// pin, but on a dev board it would light up from a floating pin or from the
// Ethernet signals on GPIO48, so board_init() turns it off.
#define PIN_DEVKIT_LED_V10  48   // shared with PIN_ETH_MOSI
#define PIN_DEVKIT_LED_V11  38   // shared with PIN_PANEL_SPK_EN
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
#define PIN_ETH_MOSI        48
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
