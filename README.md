# esp32-allstar

Self-contained AllStarLink node and repeater controller firmware for the
ESP32-S3 (WROOM-1U-N16R8). No Raspberry Pi and no Asterisk: IAX2, ASL3
registration, the repeater controller and the web UI all run on the chip.

Both the firmware and the hardware are open source:

| Part | Folder | Licence |
|---|---|---|
| Firmware and web UI | everything outside `hardware/` | GPLv3 (`LICENSE`) |
| Hardware: schematic, KiCad project, BOM, generator, simulations | [`hardware/`](hardware/) | CERN-OHL-S-2.0 (`hardware/LICENSE`) |

Both are strongly reciprocal: changed versions that you share have to stay
open under the same licence.

**Using the node:** see the [user guide](docs/user-guide.md).

> **Status: first draft, not yet run on hardware.** It builds cleanly with
> ESP-IDF 5.5 and the host unit tests pass. Everything that talks to real
> radios or real AllStar nodes still needs the Phase 0 bench work listed at
> the end of this file.

## What it does

- **Repeater controller** on the radio port: full duplex, local repeat, hang
  timer, courtesy tones (local and link), CW ID with a polite window, RX
  timeout timer, duplex modes 0 to 4 like app_rpt.
- **Carrier detect**: COS on the DB9 or mini-DIN (either polarity), VOX,
  the CTCSS detect pin, or firmware CTCSS decode (optionally ANDed with COS).
  CTCSS encode can be mixed into TX audio and/or signalled on the encode pin.
- **PTT failsafe**: PTT is only on while the safety task toggles the heartbeat
  into the hardware gate. The audio task is watched, PTT readback is checked,
  and continuous TX is dropped for 1 s before the hardware max timeout trips.
- **AllStar links over IAX2** (µ-law): outbound and inbound, call tokens,
  `!NEWKEY!` and radio key/unkey signalling, link lists, ping/lag, retransmits,
  adaptive jitter buffer (60 to 300 ms) with packet-loss concealment. Soft
  limit of 6 links (setting, hard cap 10). Inbound node links are accepted only
  when the caller's IP matches its AllStar DNS record (or static peer entry),
  plus allow/deny lists.
- **ASL3 HTTP registration** every ~180 s and stats posting (internet mode).
- **Phone apps**: IAXRpt, Zoiper or DVSwitch Mobile connect straight to the node
  with a username and password (IAX2 MD5 login). Users are set on the
  *Peers & phones* page.
- **AREDN mesh mode**: no registration, no DNS; links only to/from the static
  peer table.
- **DTMF control** from the radio port and the speaker mic (DTMF is muted from
  repeat and link audio), auto-connect at boot, permanent links that reconnect,
  macros.
- **Speaker mic** (Kenwood K1): PTT sensing by sleeve or mic-line style, mic
  audio to radio and links, speaker monitor. Panel speaker on/off by web
  setting or DTMF.
- **Networking**: WiFi (power save off), or the optional W5500 Ethernet
  add-on module, alone or with WiFi as backup. Ethernet is preferred when
  both are up.
- **Firmware updates**: upload a `.bin` or install the latest GitHub
  release from the System page. Images are checked (ESP32-S3, this project)
  before writing; a new image must show running audio and a network within
  5 minutes or the bootloader rolls back. The previous version can be booted
  by hand.
- **Web UI**: live dashboard over a WebSocket (indicators, meters, links),
  connect/disconnect, all settings, peers, phone users, courtesy tones, an
  editable DTMF command table and macros, WiFi, firmware updates,
  backup/restore with a diff, logs, 10 s PTT test. First boot opens a setup
  portal (`ASL-<node>`), which also comes back if the network is down for 3
  minutes or the button is held 5 s.

## DTMF commands

| Command | Action |
|---|---|
| `*1<node>` | Disconnect node |
| `*2<node>` | Connect, monitor only |
| `*3<node>` | Connect, transceive |
| `*4<node>` | Connect permanently (reconnects if dropped) |
| `*70` | Number of links in CW |
| `*71` | Disconnect all |
| `*80` | Send ID now |
| `*81` | Send the node's IP address in CW |
| `*90` / `*91` | Panel speaker off / on |

These are the defaults. Codes can be changed on the *DTMF commands* page,
which also has front-panel mic on/off actions and macros (for example
`*51` → `*355553`). A command ends with `#` or 2 seconds of silence.

## Building

ESP-IDF 5.5:

```sh
. $IDF_PATH/export.sh
idf.py set-target esp32s3
idf.py build
idf.py -p /dev/ttyACM0 flash monitor
```

Host unit tests (no ESP-IDF needed):

```sh
make -C tests/host
```

The console is the native USB Serial/JTAG port (UART0's pins go to the
Ethernet socket).

**Testing on a bare dev board.** `idf.py menuconfig` > *AllStar node: dev
board testing* has two options for a breadboard build on an ESP32-S3
DevKitC-1: swap the DAC data and Ethernet MOSI pins (GPIO38/48) so a v1.1
board's RGB LED stays dark, and run the Ethernet module without its INT and
RST lines so GPIO43/44 stay with the dev board's USB-UART chip. Leave both
off for the real board.

GitHub Actions runs both on every push and uploads the firmware images,
including `esp32-allstar-full.bin` (merged, flash at 0x0).

### Releasing

Bump `version.txt`, merge, then push a matching tag (`git tag v0.2.0 &&
git push origin v0.2.0`). CI builds and publishes a GitHub release with
`esp32-allstar.bin` and `esp32-allstar-full.bin`. Nodes see it under
*System > Check for updates*.

## First-time setup

1. Flash, power up, and join the `ASL-xxxx` WiFi network from a phone.
2. The setup page opens (or browse to `http://192.168.4.1/`). Set the admin
   password and pick your WiFi network.
3. Find the node on your LAN (router's DHCP list, or key `*81` to hear its IP
   in CW), log in, and on *Settings* set the node number, callsign, node
   password (from the ASL portal), radio port options and repeater timers.
4. For inbound links and phone apps, forward UDP 4569 to the node and give it
   a DHCP reservation.

## Layout

| File | What |
|---|---|
| `hardware/` | Rev A schematic (KiCad and PDF), BOM, generator, simulations |
| `main/board_pins.h` | GPIO map (rev A schematic) |
| `main/audio.c` | I2S, 16→8 kHz, per-port DSP, mixer |
| `main/repeater.c` | Repeater state: hang, courtesy tones, ID, timeout |
| `main/safety.c` | PTT heartbeat, TX limit, readback, speaker-mic PTT, button |
| `main/iax2.c`, `iax2_proto.c` | IAX2 endpoint and wire format |
| `main/links.c` | Link table, link manager, auto/permanent connect |
| `main/node_lookup.c` | Static peers, DNS SRV node lookup |
| `main/asl_http.c` | ASL3 registration and stats |
| `main/wifi.c`, `eth.c` | WiFi, setup portal, W5500 Ethernet add-on |
| `main/ota.c` | Firmware upload, GitHub release updates, rollback |
| `main/commands.c` | DTMF command execution |
| `main/config.c` | Settings (JSON in NVS) and secrets |
| `main/web.c`, `web/index.html` | Web UI and API |
| `main/dsp.c`, `dtmf.c`, `ctcss.c`, `cw.c`, `jitter.c`, `ulaw.c` | Portable DSP, host-tested |

Tasks: `audio_rt` (core 1, prio 22), `safety` (1/21), `iax2_net` (0/17),
`repeater_ctl` (1/12), `link_mgr` (0/8), web (0/5), `reg_stats` (0/3).

## Phase 0: must be checked on the bench

These parts follow documentation and app_rpt behaviour as best known, but
haven't been confirmed against real ASL3 traffic yet:

- **Registration JSON and response** (`asl_http.c`): capture what ASL3 sends
  to `register.allstarlink.org` and compare.
- **Stats posting** format and URL.
- **Link signalling**: key/unkey control frames, `!NEWKEY!`, the `L` link
  list format, and whether ASL3 expects a particular `USERNAME`/context on
  outbound calls. Test against the parrot (55553) and a local ASL3 VM.
- **Inbound IP check**: SRV/A record format for `<node>.nodes.allstarlink.org`.
- **Audio levels**: RX/TX gain defaults, CTCSS detect thresholds, the
  speaker-mic PTT ADC thresholds (`safety.c`), after measuring real mics.
- **RAM and WiFi under load**: internal heap with 6 links + TLS registration.

Not in this version: DVSwitch/Web Transceiver through ASL's `allstar-public`
token service (direct MD5 login works instead), mDNS, voice announcements,
SLIN16 HD audio, EchoLink (not planned).
