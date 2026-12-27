# esp32-allstar

**A complete AllStarLink node and repeater controller on one small board.**

No Raspberry Pi. No Asterisk. No SD card to wear out. Just power, a network
connection and your radio. The ESP32-S3 does it all: IAX2 linking, AllStarLink
registration, the repeater controller and the web interface.

![Web UI dashboard](docs/images/web-dashboard.png)

**Full documentation, setup guides and help:**
<https://jeepnjonny.github.io/esp32-allstar/>

## What it does

- **Two radio ports, full duplex.** Connect a repeater or hotspot to port 1
  and a simplex link radio or second hotspot to port 2. Both run at the same
  time.
- **Repeater controller built in.** Hang timer, courtesy tones, CW ID, RX
  timeout and duplex modes 0 to 4, like app_rpt. Use the controller for each
  port, or turn it off if your repeater already has one.
- **Carrier detect your way.** COS pin, VOX, or firmware CTCSS decode, on each
  port. CTCSS encode is mixed into the TX audio.
- **AllStar and IAX2 linking.** Connect out, accept inbound links, and talk to
  phone apps such as IAXRpt, Zoiper and DVSwitch Mobile. Six links at once by
  default.
- **Works over WiFi or Ethernet.** Built-in WiFi and a wired Ethernet port,
  with the W5500 Ethernet module included. AREDN mesh mode is supported too.
- **Front panel for desk use.** Speaker mic jack (Kenwood K1), panel speaker
  with volume knob, and status and TX lights. The CONFIG button is on the back.
- **Radio control built in.** The rear CAT jack controls Icom CI-V, Yaesu,
  Kenwood and Xiegu radios from the dashboard. Frequencies, modes and power
  with a click.
- **DTMF commands and macros.** Editable command table, scheduler for timed
  commands and voice announcements.
- **Easy updates.** Upload firmware from the web page or install the latest
  release with one click. Bad updates roll back by themselves.
- **Safe transmitter keying.** PTT needs a heartbeat from the CPU. If the
  firmware hangs, the radios unkey in under half a second.

## What's in the kit

- The node.
- The W5500 Ethernet module, fitted on the board.
- A speaker mic (Kenwood K1 plug).
- Radio cable: mini-DIN-6 male to male, or mini-DIN-6 to K1 for Kenwood
  and Chinese radios (add $10).

## What you need

- A power supply: 12 V DC (8 to 15 V works) or 5 V USB-C.
- An AllStarLink node number and password from
  [allstarlink.org](https://www.allstarlink.org/).
- One or two radios. A radio with a 6-pin mini-DIN data jack connects with the
  included cable. A radio without a data jack needs an adapter cable.
- A network cable if you use Ethernet.
- A phone or computer with a web browser.

## Quick start

New to AllStar? Start with the
[radio-less quick start](https://jeepnjonny.github.io/esp32-allstar/quick-start-radio-less.html).
It needs only the node, power and a phone or computer. No radio needed.

Then connect your radio and follow the
[user guide](https://jeepnjonny.github.io/esp32-allstar/user-guide.html).

## Documentation

Everything lives on the documentation site:
**<https://jeepnjonny.github.io/esp32-allstar/>**

| Page | What it covers |
|---|---|
| [User guide](https://jeepnjonny.github.io/esp32-allstar/user-guide.html) | Setup, ports, repeater controller, linking, DTMF, phone apps, networking, troubleshooting |
| [Radio-less quick start](https://jeepnjonny.github.io/esp32-allstar/quick-start-radio-less.html) | Get on the air with no radio, one printable sheet plus an FCC page |
| [How-to guides](https://jeepnjonny.github.io/esp32-allstar/how-to/) | One guide per task: DTMF logins, scheduler, CAT radio control, port 2 link radio, voice announcements, audio levels |
| [Radio compatibility](https://jeepnjonny.github.io/esp32-allstar/radio-compatibility.html) | Which radios plug straight in |
| [Adapter cables](https://jeepnjonny.github.io/esp32-allstar/adapter-cables.html) | Wiring for radios without a data jack |
| [Tech specs](https://jeepnjonny.github.io/esp32-allstar/tech-specs.html) | Schematic overview, electrical and mechanical specs |
| [Hardware design](https://github.com/jeepnjonny/esp32-allstar/tree/main/hardware) | Schematic, PCB and BOM (for builders) |
| [Releases](https://github.com/jeepnjonny/esp32-allstar/releases) | Firmware downloads |

## Hardware at a glance

![Schematic block diagram](docs/images/schematic-block-diagram.png)

One ESP32-S3 board with two audio codec pairs, two mini-DIN radio ports, a
front-panel microphone/speaker interface, a CAT control jack and the included
Ethernet module. It runs from 8 to 15 V DC or 5 V USB-C. Full details are in
the [tech specs](docs/tech-specs.md) and the
[hardware README](hardware/README.md).

> **Status:** this is a work in progress. The firmware builds and passes its
> host tests. The first board design is complete and waiting for hardware
> checks. Features and specs can change.

## Licences

- Firmware and web interface: GPLv3 ([`LICENSE`](LICENSE)).
- Hardware design: CERN-OHL-S-2.0 ([`hardware/LICENSE`](hardware/LICENSE)).

Both licences are reciprocal: if you share a changed version, share it open.
