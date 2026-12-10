// SPDX-License-Identifier: GPL-3.0-or-later
// GPIO map for the rev A board (schematic draft 4: two radio ports). Must match the KiCad
// schematic in hardware/kicad/. In firmware, change pins here only.
#pragma once
#include "sdkconfig.h"     // dev-board options (menuconfig > AllStar node: dev board testing)

// Speaker mic (Kenwood K1) sense, ADC1
#define PIN_KMIC_MIC_SENSE   1   // ADC1_CH0, mic line DC level
#define PIN_KMIC_PTT_SENSE   2   // ADC1_CH1, low = PTT (10k pull-up)
#define PIN_VIN_SENSE        8   // ADC1_CH7, supply divider

// I2S0: codec pair 1 (PCM1808 + PCM5102A), S3 is master.
// Same GPIOs as the Radio Test Box rev A (same codec pair), so one
// breadboard codec setup serves both projects.
//   ADC1 left = port 1 RX, right = speaker mic
//   DAC1 left = port 1 TX, right = speaker (LM386, through the panel volume pot)
#define PIN_I2S_BCLK         4
#define PIN_I2S_WS           5
#define PIN_I2S_DOUT         6   // to PCM5102A #1
#define PIN_I2S_DIN          7   // from PCM1808 #1
#define PIN_DAC_XSMT        15   // both PCM5102A soft mutes, low = mute (10k pull-down)
#define PIN_I2S_MCLK        16   // 256 fs to both PCM1808 SCKI (through 33 ohm each)

// I2S1: codec pair 2, a slave on pair 1's BCLK/WS (same nets, both
// codecs clocked together), so only its two data lines need pins.
//   ADC2 left = port 2 RX, right = spare
//   DAC2 left = port 2 TX, right = spare
#define PIN_I2S1_DIN        12   // from PCM1808 #2
#define PIN_I2S1_DOUT       13   // to PCM5102A #2
#if CONFIG_ALLSTAR_I2S1_OWN_CLOCKS
// Fallback if sharing pair 1's clocks fails on hardware: I2S1 is a master
// on its own BCLK/WS (GPIO43/44), and Ethernet runs polled without INT/RST.
#define PIN_I2S1_BCLK       43
#define PIN_I2S1_WS         44
#endif

// Radio ports: two mini-DIN-6 data ports (1 TX audio, 2 GND, 3 PTT,
// 4 RX flat, 5 RX de-emphasized, 6 COS). A 3-pin jumper on each port picks
// pin 4 or pin 5 for RX audio. COS inputs go through NPN buffers: pin LOW =
// the radio's COS line HIGH.
#define PIN_COS1            18
#define PIN_COS2            17

// PTT chain, one hardware gate per port. Both gates take the same
// heartbeat, so a stalled audio task unkeys both radios.
#define PIN_PTT1_REQ         9   // high = request TX on port 1, external pull-down
#define PIN_PTT1_SENSE      14   // port 1 readback after the gate, via 100k; input only
#define PIN_PTT2_REQ        11   // high = request TX on port 2, external pull-down
#define PIN_PTT2_SENSE      21   // port 2 readback after the gate, via 100k; input only
#define PIN_PTT_HB          10   // toggle <= 100 ms while either PTT request is high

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

// CAT port (UART1): rear DB9 (MAX3232, RS232) and a 3.5 mm logic-level jack
// (tip = data to the radio and the Icom CI-V bus, ring = data from the
// radio). One radio at a time. 45 and 46 are strapping pins with 10k
// pull-downs: 45 only drives logic inputs (MAX3232 T1IN and the tip's
// open-drain buffer), 46 is fed by a NAND of the ring and the DB9 receiver
// that idles low, so UART RX on 46 is inverted in firmware. Firmware moves
// UART RX between 46 (DB9 / ring) and 41 (tip, for CI-V) through the GPIO
// matrix. DB9 RTS is held on in hardware.
#define PIN_CAT_TX          45
#define PIN_CAT_RXD_N       46   // DB9 RXD or 3.5 mm ring, inverted (idles low)
#define PIN_CAT_TIP         41   // 3.5 mm tip read-back: CI-V data and our own echo

// Ethernet add-on socket (W5500, WIZ850io-style), SPI2. No presence pin:
// the driver probes the W5500 version register. These pins replace the
// old expansion I2C (47/48) and UART0 (43/44) headers, so the console is
// the native USB Serial/JTAG port.
#define PIN_ETH_SCLK        47
#define PIN_ETH_MOSI        48
#define PIN_ETH_MISO        42
#define PIN_ETH_CS           3   // 10k pull-up
#if CONFIG_ALLSTAR_ETH_POLL || CONFIG_ALLSTAR_I2S1_OWN_CLOCKS
#define PIN_ETH_INT         -1   // dev board: polled, GPIO44 left to the USB-UART chip
#define PIN_ETH_RST         -1
#else
#define PIN_ETH_INT         44   // active low, 10k pull-up
#define PIN_ETH_RST         43   // active low, 10k pull-up
#endif
