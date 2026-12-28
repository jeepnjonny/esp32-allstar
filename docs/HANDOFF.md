# ESP32 AllStar node: hardware ↔ firmware handoff

This file keeps the **firmware** sessions (VS Code, this repo) and the
**hardware** sessions (KiCad schematic) in step. It holds the board-to-code
contract and what each side still owes the other. It doesn't repeat the
[README](../README.md), the [hardware README](../hardware/README.md) or the
[user guide](user-guide.md).

- **Location:** `C:\Users\jongl\Documents\GitHub\esp32-allstar\docs\HANDOFF.md`.
  A session in another folder can import it from its `CLAUDE.md` with
  `@C:/Users/jongl/Documents/GitHub/esp32-allstar/docs/HANDOFF.md`.

## Rules

1. **Read this file first**, then the open items.
2. **Sources of truth:** the KiCad schematic in `hardware/kicad/` on `main`
   for the board, and `main/board_pins.h` for pins in firmware. Firmware
   changes pins only in `board_pins.h`.
3. **Changing the contract:** update the table, add a dated log line
   (newest first, tagged `[HW]` or `[FW]`), and open an item for the other
   side if it has work to do. Never move a pin silently.
4. **Close items by deleting them** and leaving a one-line log entry. Git
   history keeps the detail, so this file stays short.
5. Status is **fixed** (on `main`, both sides build on it) or **pending**
   (agreed, not yet on `main`).

## GPIO contract (ESP32-S3-WROOM-1U-N16R8)

Not usable: 19/20 (USB, also the console), 26–32 (flash), 33–37 (octal PSRAM).

| GPIO | Name | What it is | Status |
|---|---|---|---|
| 0 | CFG_BTN | CONFIG / BOOT button, 10k pull-up, active low. Held at power-up = download mode, so every button action is "hold while running" | fixed |
| 1 | KMIC_MIC_SENSE | ADC1_CH0, K1 mic line DC level | fixed |
| 2 | KMIC_PTT_SENSE | ADC1_CH1, low = mic PTT (10k pull-up) | fixed |
| 3 | ETH_CS | W5500 chip select, 10k pull-up | fixed |
| 4 | I2S_BCLK | I2S0 bit clock, ESP32 master (shared with codec pair 2) | fixed |
| 5 | I2S_WS | I2S0 word select (shared with codec pair 2) | fixed |
| 6 | I2S_DOUT | To PCM5102A 1: left = port 1 TX, right = speakers (LM386) | fixed |
| 7 | I2S_DIN | From PCM1808 1: left = port 1 RX, right = speaker mic | fixed |
| 8 | VIN_SENSE | ADC1_CH7, supply divider 100k / 22k | fixed |
| 9 | PTT1_REQ | High = request TX on port 1, external pull-down | fixed |
| 10 | PTT_HB | Heartbeat into both PTT gates: toggle ≤ 100 ms while either port is keyed | fixed |
| 11 | PTT2_REQ | High = request TX on port 2, external pull-down | fixed |
| 12 | I2S1_DIN | From PCM1808 2: left = port 2 RX | fixed |
| 13 | I2S1_DOUT | To PCM5102A 2: left = port 2 TX | fixed |
| 14 | PTT1_SENSE | Port 1 PTT readback after the gate, via 100k | fixed |
| 15 | DAC_XSMT | Both PCM5102A soft mutes, low = mute, 10k pull-down | fixed |
| 16 | I2S_MCLK | 256 fs to both PCM1808s (required, no PLL) | fixed |
| 17 | COS2 | Port 2 COS, NPN-buffered: pin low = radio COS high | fixed |
| 18 | COS1 | Port 1 COS, NPN-buffered | fixed |
| 21 | PTT2_SENSE | Port 2 PTT readback after the gate, via 100k | fixed |
| 38 | — | **Free.** Was PANEL_SPK_EN until 2026-12-11 (FW-1). On a DevKitC-1 v1.1 it still drives the onboard RGB LED | fixed |
| 39 | TX_LED | Red LED, active high (1k) | fixed |
| 40 | STATUS_LED | Green LED, active high (1k) | fixed |
| 41 | CAT_TIP | 3.5 mm CAT tip read-back through inverter Q8 (CI-V data and our own echo). UART RX moves here for CI-V, inverted | fixed |
| 42 | ETH_MISO | SPI2 | fixed |
| 43 | ETH_RST | Active low, 10k pull-up. Becomes I2S1 BCLK in the own-clocks fallback | fixed |
| 44 | ETH_INT | Active low, 10k pull-up. Becomes I2S1 WS in the own-clocks fallback | fixed |
| 45 | CAT_TXD | CAT TX: gate of the tip's open-drain MOSFET Q9, so UART TX is inverted. Strapping pin, 10k pull-down | fixed |
| 46 | CAT_RXD_N | CAT RX from the ring through MOSFET inverter Q7 (10k pull-up), idles low, so UART RX is inverted. Strapping pin | fixed |
| 47 | ETH_SCLK | SPI2 | fixed |
| 48 | ETH_MOSI | SPI2. Onboard RGB LED on a DevKitC-1 v1.0 | fixed |

Codec pair 2 (I2S1) is a slave on pair 1's BCLK/WS. If that fails on the dev
board, menuconfig *Codec pair 2 on its own clocks* moves its BCLK/WS to 43/44
and Ethernet runs polled (a label change on schematic pages 3 and 14).

## Audio paths that cross the boundary

- One LM386 (always powered, no supply switch) drives the K1 speaker-mic
  speaker and the panel speaker together, after the front-panel volume pot
  (RV1). **Firmware can't switch either speaker on its own.** It can only
  mute both, digitally or with DAC_XSMT (which also mutes both radio ports'
  TX).
- RX audio pin (mini-DIN 4 or 5), RX gain (x1 / x4 / x10) and the TX pad are
  jumpers. Firmware can't read them.

## Firmware safety guarantees (hardware relies on these)

- PTT1_REQ, PTT2_REQ low and DAC_XSMT low from reset until audio runs.
- PTT_HB toggles only from the audio task, so a stalled task unkeys both
  radios within ~470 ms through the hardware gates.
- Firmware TX time-out (`tx_max_s`) is the only TOT. The board has none.
- PTTx_SENSE is checked against PTTx_REQ. A mismatch drops TX and blinks the
  red LED.

## Open items

| # | Item | Owner | Opened |
|---|---|---|---|
| FW-1 | **Panel speaker switch removed from the hardware** (see log 2026-12-11). Remove the firmware side: **pins** `PIN_PANEL_SPK_EN` from `board_pins.h` (keep `PIN_DEVKIT_LED_V11` 38, so `board_init()` still turns a v1.1 dev board's LED off, and fix its comment); `board_set_panel_spk()` from `board.c`/`board.h`, plus the `out_pin(PIN_PANEL_SPK_EN, 0)` call and the GPIO38 comment in `board.c`. **Config** `panel_spk` from `config.h`. Its calls in `audio.c`, `web.c` (status JSON `sys.panel_spk` and the call after a settings save) and `commands.c`. A stored config that still has `panel_spk` must load cleanly. **DTMF** actions `ACT_PANEL_OFF` / `ACT_PANEL_ON` (`panel_off` / `panel_on`) in `cmd_table.h`/`.c` and `commands.c`, the default codes \*01 / \*02 and \*90 / \*91, and `tests/host/test_main.c`. A saved command table that names them must still load (skip unknown actions). **Web UI** `schema.js` (panel_spk help text; `kmic_enable` text says "The panel speaker still plays", which stays true), the dashboard indicator in `dashboard/live.js`, and the speaker-off toast in `settings/sections/tones.js`; rebuild `web/dist`. **Docs** README (features row "panel speaker on/off", GPIO 38 row), `docs/user-guide.md` (Panel speaker setting, \*01/\*02 rows, lines ~305–315 and 582), and the DevKit v1.1 GPIO38 note in `docs/breadboard-codecs.md`. Previews (tone, voice) still play on the speakers; only the on/off goes away | FW | 2026-12-11 |
| HW-2 | Tidy pages 11–15 in KiCad, run ERC, re-plot `allstar_node.pdf` and re-export the BOM (drafts 4.1 and 4.2 aren't plotted yet) | HW | 2026-12-09 |
| FW-2 | Phase 0 bench checks in the [README](../README.md#phase-0-bench-checks-still-to-do), especially codec pair 2 as an I2S1 slave and the mic PTT ADC thresholds | FW | 2026-12-04 |
| FW-3 | Settings are an NVS blob (`json2`) since PR 44, so the 4000-byte string limit no longer applies. Check on the dev board that a change survives a reboot | FW | 2026-12-10 |

## Log

Newest first. One or two lines each.

- 2026-12-28 [HW] Rev A release candidate 1: +3.3VA rerouted near J3, silkscreen
  texts. No part, net, pin or firmware change from draft 4.16.
- 2026-12-28 [HW] Draft 4.16, emissions: L3 is one +3V3 pour, beads on the
  speaker-mic mic and sleeve lines (FB15, FB16), 100 nF beside the SPI and MCLK
  resistors (C129, C130). No pin or firmware change.
- 2026-12-28 [FW] Weaker pin drive for less radio noise: MCLK, BCLK, WS and
  both DOUT pins at setting 0, Ethernet SCLK, MOSI and CS at 1 (reset value 2).
  Menuconfig *AllStar node: radio emissions*. Not tried on hardware yet: check
  audio and Ethernet, and raise a setting if one misbehaves.
- 2026-12-28 [HW] Draft 4.15, emissions: 33 ohm on ETH_MISO at the module,
  beads and 100 pF on the CAT jack, caps on VBUS and the DC input, buck
  snubber pads (not fitted) and a 0 ohm bootstrap resistor. No pin change.
- 2026-12-28 [HW] Draft 4.14, emissions: 33 ohm in series on ETH_SCLK,
  ETH_MOSI and ETH_CS, MCLK resistors moved to the ESP32 pin, ferrite beads on
  the radio port lines and the DC input, GND fill on both outer layers. No pin
  or firmware change.
- 2026-12-16 [HW] Draft 4.5: DB9 and MAX3232 removed; the CAT port is the
  3.5 mm jack only (RS232 radios via an external adapter). GPIO 41/45/46 roles
  unchanged; ser_line 0 is now "3.5 mm (TX and RX)". The 74LVC1G00/07/17
  became AO3400A inverters Q7-Q9: UART TX and RX are now inverted on every
  line except ser_line 2 (serial_bridge.c set_line).
- 2026-12-12 [FW] Restore accepts the `commands_default` / `secrets_set`
  keys that backups from *Download backup* carry (they were refused as
  unknown settings). Preset configs in `configs/presets`, checked by
  `tests/host` (needs libcjson-dev).
- 2026-12-12 [HW] Draft 4.2 on `main`: panel speaker switch removal pushed, J8
  back as a SHOU HAN 1.25-2P (C393945) from SPK_OUT to GND, port 1 TX pad
  jumpers now a 2x2 header J3. No pin changes beyond GPIO38 (FW-1).
- 2026-12-11 [HW] Panel speaker switch removed: Q7 (AO3400A), R70, R71 and
  the PANEL_SPK_EN label are gone, so GPIO38 is free. The panel speaker now plays whenever the speaker-mic speaker
  does. FW: FW-1.
- 2026-12-11 Created this file from the current `main` (draft 4.1 schematic,
  `board_pins.h`).
