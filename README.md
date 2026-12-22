# esp32-allstar

A self-contained AllStarLink node and repeater controller on one ESP32-S3
board. There is no Raspberry Pi and no Asterisk: IAX2, ASL3 registration,
the repeater controller and the web UI all run on the chip.

![Web UI dashboard](docs/images/web-dashboard.png)

| | |
|---|---|
| **Online docs** | <https://jeepnjonny.github.io/esp32-allstar/>: user guide, how-to guides, radio compatibility and quick start |
| **Quick start** | [Radio-less setup](docs/quick-start-radio-less.md), also as a [printable PDF](docs/quick-start-radio-less.pdf) (one sheet, front and back, with a QR code to the docs site) |
| **Using the node** | [User guide](docs/user-guide.md) |
| **How-to guides** | [One guide per task](docs/how-to/): DTMF logins, scheduler, CAT radio control, port 2 link radio, voice announcements, audio levels |
| **Radios** | [Radios for the mini-DIN ports](docs/radio-compatibility.md) and [home-brew adapter cables](docs/adapter-cables.md) |
| **Hardware** | [`hardware/`](hardware/): rev A schematic (KiCad 10 + PDF), BOM, simulations |
| **Breadboard** | [Everything wired at once](docs/breadboard-full.md), [Wiring the codec modules to a dev board](docs/breadboard-codecs.md), [the W5500 Ethernet module](docs/breadboard-ethernet.md) |
| **Firmware** | ESP-IDF 5.5, C. Version in [`version.txt`](version.txt) |
| **Licences** | Firmware and web UI: GPLv3 ([`LICENSE`](LICENSE)). Hardware: CERN-OHL-S-2.0 ([`hardware/LICENSE`](hardware/LICENSE)). Both are reciprocal: changed versions you share stay open. |

> **Status: not yet run on the finished hardware.** The firmware builds with
> ESP-IDF 5.5 and the host unit tests pass. The rev A schematic (draft 4.5) is
> net-checked but not breadboard-verified, and no PCB exists yet. See
> [Phase 0](#phase-0-bench-checks-still-to-do).

## Features

| Area | What it does |
|---|---|
| Two radio ports | Port 1 for a repeater or hotspot, port 2 for a simplex link radio or a second hotspot, both full duplex at once. Port 2 acts as a second node linked to this one (private node number, \*3 / \*2 / \*1 like app_rpt), with a clear-channel wait for simplex links |
| Repeater controller | Per port: full duplex, local repeat, hang timer, local, link and other-port courtesy tones, CW ID with a polite window (each port IDs its own transmitter), RX timeout, stuck-COS lockout, duplex modes 0 to 4 like app_rpt |
| Carrier detect | COS pin (either polarity), VOX, or firmware CTCSS decode (optionally ANDed with COS), per port. CTCSS encode mixed into TX audio |
| AllStar links | IAX2 µ-law, inbound and outbound, call tokens, key/unkey and `!NEWKEY!`, link lists, adaptive jitter buffer (60 to 300 ms) with loss concealment. 6 links by default (hard cap 10). Inbound callers are checked against their AllStar DNS record or the static peer table |
| Registration | ASL3 HTTP registration every ~180 s and stats posting (internet mode). AREDN mesh mode: static peers only, no registration |
| Phone apps | IAXRpt, Zoiper, DVSwitch Mobile, straight to the node (IAX2 MD5 login) |
| DTMF | From both radios and the speaker mic, muted from repeat and link audio. Editable command table and macros; port 2 can be limited to link and status commands |
| Front panel | Kenwood K1 speaker mic (PTT sense, mic to the chosen ports and links), panel speaker on/off and volume knob, green status and red TX LEDs, CONFIG button |
| Remote CAT | TCP to serial pass-through on the rear CAT port (raw socket, one client, local network only by default) |
| Radio control | Built-in CAT controller on the rear 3.5 mm logic-level jack (Icom CI-V, 3-wire TTL; RS232 radios through an external level-shifter cable), with *Detect radio* to find the radio, jack and speed. Per-model radio profiles set TX bands, maximum power and capabilities for Kenwood TS and TM-D710/V71, Yaesu FT-991A, FT-817 and FTDX10 profiles, Icom CI-V and Xiegu models. Settings > CAT port shows every value of the chosen profile; copy a built-in profile to make an editable custom one (bands, power, controls), without a reboot. Dashboard tile with band hint, FM and power controls that follow the profile (levels, steps or a slider), the power setting read back from CI-V radios, a tuner switch and Tune button for CI-V radios with a built-in tuner, and app_rpt remote base DTMF commands after \*6 (\*61 frequency, \*66 mode, \*65 status) |
| Network | WiFi (power save off), or the W5500 Ethernet add-on, alone or with WiFi as backup. mDNS name `allstar-node.local` |
| Updates | Upload a `.bin` or install the latest GitHub release from the web UI. Image checks, 5-minute startup check with automatic rollback |
| Safety | PTT needs a firmware heartbeat into a hardware gate (drops within ~470 ms if the CPU hangs). Firmware TX time-out, PTT readback, audio and task watchdogs |

## Hardware at a glance

![Schematic block diagram](docs/images/schematic-block-diagram.png)

| Block | Parts |
|---|---|
| MCU | ESP32-S3-WROOM-1U-N16R8 (u.FL to SMA WiFi antenna) |
| Audio | Two PCM1808 ADC + PCM5102A DAC pairs (I2S0 master, I2S1 slave on the same clocks), LMV358 buffers and mic preamp, LM386 speaker amp with a panel volume pot |
| Radio ports | Two mini-DIN-6 data ports (TX audio, RX audio on pin 4 or 5 by jumper, PTT, COS, GND) |
| PTT | AO3400A open-drain output per port, each gated by a 74LVC1G123 heartbeat monostable on one shared heartbeat |
| Power | DC 8 to 15 V (AP63201 buck) or USB-C 5 V. USB-C is also the console and flashing port (USB Serial/JTAG) |
| CAT port | 3.5 mm logic-level jack (tip = data to the radio and the CI-V bus, ring = data from the radio). RS232 radios need an external TTL-to-RS232 cable |
| Options | WIZ850io / USR-ES1 W5500 Ethernet socket |
| PCB | 4-layer (signal / GND / power / signal), JLC assembly for SMD, through-hole hand-soldered |

Details, layout rules and the BOM: [hardware/README.md](hardware/README.md).

### GPIO map

From [`main/board_pins.h`](main/board_pins.h), which matches the rev A draft 4 schematic (two radio ports).

| GPIO | Signal | Notes |
|---|---|---|
| 0 | CFG_BTN | CONFIG button, also BOOT. Active low. Held at power-up = USB download mode |
| 1 | KMIC_MIC_SENSE | ADC1, speaker-mic mic-line DC level |
| 2 | KMIC_PTT_SENSE | ADC1, low = mic PTT |
| 3 | ETH_CS | W5500 chip select |
| 4, 5 | I2S BCLK, WS | Both codec pairs (same pins as the Radio Test Box) |
| 6 | I2S DOUT | To PCM5102A 1 (port 1 TX left, speaker right) |
| 7 | I2S DIN | From PCM1808 1 (port 1 RX left, mic right) |
| 8 | VIN_SENSE | ADC1, supply divider (100k / 22k) |
| 9 | PTT1_REQ | High = request TX on port 1 |
| 10 | PTT_HB | Heartbeat for both PTT gates, toggles every 20 ms while either port is keyed |
| 11 | PTT2_REQ | High = request TX on port 2 |
| 12 | I2S1 DIN | From PCM1808 2 (port 2 RX left) |
| 13 | I2S1 DOUT | To PCM5102A 2 (port 2 TX left) |
| 14 | PTT1_SENSE | Port 1 PTT readback after the gate, via 100k |
| 15 | DAC_XSMT | Both PCM5102A soft mutes, low = mute |
| 16 | I2S MCLK | Both PCM1808s |
| 17 | COS2 | Port 2, NPN-buffered: pin low = input high |
| 18 | COS1 | Port 1, NPN-buffered |
| 21 | PTT2_SENSE | Port 2 PTT readback after the gate, via 100k |
| 38 | PANEL_SPK_EN | MOSFET in the panel speaker return |
| 39 | TX_LED | Red, active high |
| 40 | STATUS_LED | Green, active high |
| 41 | CAT_TIP | 3.5 mm CAT tip read-back through an AO3400A inverter (Q8, UART RX inverted): CI-V data and our own echo |
| 45 | CAT_TXD | CAT TX: gate of the tip's AO3400A open-drain driver (Q9, UART TX inverted). Strapping pin, 10k pull-down |
| 46 | CAT_RXD_N | CAT RX from the 3.5 mm ring through an AO3400A inverter (Q7, 10k pull-up; idles low, UART RX inverted). Strapping pin |
| 42 | ETH_MISO | |
| 43 | ETH_RST | Active low |
| 44 | ETH_INT | Active low |
| 47, 48 | ETH_SCLK, ETH_MOSI | SPI2 |

GPIO19/20 are USB, 26 to 32 the flash and 33 to 37 the octal PSRAM.
UART0's pins (43/44) go to the Ethernet socket, so the console is the USB
Serial/JTAG port. If sharing pair 1's clocks with I2S1 fails on hardware,
menuconfig > *Codec pair 2 on its own clocks* moves pair 2's BCLK/WS to
GPIO43/44 and runs Ethernet polled.

## Building

ESP-IDF 5.5:

```sh
. $IDF_PATH/export.sh
idf.py set-target esp32s3
idf.py build
idf.py -p /dev/ttyACM0 flash monitor
```

Host unit tests (no ESP-IDF needed): `make -C tests/host`

GitHub Actions builds and runs the host tests on every push, and uploads
`esp32-allstar.bin` (for web updates) and `esp32-allstar-full.bin` (merged,
flash at 0x0).

**Bare dev board.** `idf.py menuconfig` > *AllStar node: dev board testing*
can run the Ethernet module polled, without INT and RST, so GPIO43/44 stay
with an ESP32-S3 DevKitC-1's USB-UART chip. Leave it off for the real board.

**Releasing.** Bump `version.txt`, merge, then push a matching tag
(`git tag v0.2.0 && git push origin v0.2.0`). CI publishes a GitHub release
with one asset, `esp32-allstar.bin`; the full image and the word pack stay as
workflow artifacts. Nodes see it under *System > Check for updates*.

## Source layout

| Path | What |
|---|---|
| `main/board_pins.h` | GPIO map |
| `main/audio.c`, `dsp.c` | I2S, 16 to 8 kHz, per-port DSP, mixer |
| `main/repeater.c` | Hang, courtesy tones, ID, timeouts, clear-channel wait (one instance per port) |
| `main/portlink.c` | Port 2 as a linked local node |
| `main/safety.c` | PTT heartbeat, TX time-out, readback, mic PTT, button |
| `main/board.c` | Board init, LEDs |
| `main/iax2.c`, `iax2_proto.c` | IAX2 endpoint and wire format |
| `main/links.c`, `node_lookup.c` | Link table and manager, static peers, DNS node lookup |
| `main/asl_http.c` | ASL3 registration and stats |
| `main/wifi.c`, `eth.c`, `mdns_lite.c` | WiFi and setup portal, W5500 Ethernet, mDNS |
| `main/ota.c` | Firmware upload, GitHub release updates, rollback |
| `main/commands.c`, `cmd_table.c` | DTMF commands |
| `main/config.c` | Settings (JSON in NVS) and secrets |
| `main/web.c`, `web/src/` | Web UI and API (page source: see [web/README.md](web/README.md)) |
| `main/dtmf.c`, `ctcss.c`, `cw.c`, `jitter.c`, `ulaw.c` | Portable DSP, host-tested |
| `tests/host/` | Host unit tests |
| `hardware/` | Schematic, BOM, simulations |

Tasks: `audio_rt` (core 1, prio 22), `safety` (1/21), `iax2_net` (0/17),
`repeater_ctl` (1/12), `link_mgr` (0/8), web (0/5), `reg_stats` (0/3).

## Phase 0: bench checks still to do

These follow the documentation and app_rpt behaviour as best known, but
haven't been checked against real ASL3 traffic or the real board:

| Item | Where | How to check |
|---|---|---|
| Registration JSON and response | `asl_http.c` | Capture what ASL3 sends to `register.allstarlink.org` |
| Stats posting format and URL | `asl_http.c` | Same capture |
| Key/unkey frames, `!NEWKEY!`, `L` link list, outbound `USERNAME` | `iax2.c` | Parrot (55553) and a local ASL3 VM |
| Inbound IP check | `node_lookup.c` | SRV/A record format for `<node>.nodes.allstarlink.org` |
| Audio levels, CTCSS thresholds, mic PTT ADC thresholds | `audio.c`, `safety.c` | Measure with real radios and mics |
| Codec pair 2 as an I2S1 slave on pair 1's BCLK/WS | `audio.c` | Two codec modules on the dev board: tone in on port 2 RX, out on port 2 TX. Fallback: menuconfig *Codec pair 2 on its own clocks* |
| RAM and WiFi under load | | Internal heap with 6 links and TLS registration |

Not in this version: DVSwitch/Web Transceiver through ASL's
`allstar-public` token service (direct MD5 login works instead), voice
announcements, SLIN16 HD audio. EchoLink is not planned.
