---
title: Tech specs
---

# Tech specs

High-level description and specifications for the ESP32-S3 AllStar node and
repeater controller (rev A board, firmware 0.4).

> **Draft.** These values come from the design and simulations. The board has
> not yet been checked on real hardware, so some numbers may change.

## Schematic overview

![Schematic block diagram](images/schematic-block-diagram.png)

The node is one board with these blocks:

| Block | Description |
|---|---|
| MCU | ESP32-S3-WROOM-1U-N16R8 module (16 MB flash, 8 MB PSRAM). WiFi antenna on a u.FL connector to an SMA antenna |
| Power | 8 to 15 V DC barrel jack through an AP63200 buck converter, or 5 V USB-C. Separate 3.3 V digital (AMS1117) and analog (XC6206) regulators. USB-C is also the console and flashing port |
| Audio converters | Two PCM1808 ADCs and two PCM5102A DACs on I2S. Pair 1 runs port 1 RX/TX, the speaker mic and the panel speaker. Pair 2 runs port 2 RX/TX |
| Audio conditioning | LMV358 buffers and a 30 dB mic preamp, RX gain jumper (x1 / x4 / x10) per port, optional 30 dB TX pad per port, LM386 speaker amplifier with a panel volume pot |
| Radio ports | Two 6-pin mini-DIN data ports (TX audio, PTT, COS, GND, RX audio on pin 4 or 5 by jumper) |
| PTT safety | One AO3400A open-drain PTT driver per port. Each driver is gated by a 74LVC1G123 monostable clocked by a shared firmware heartbeat |
| CAT port | One 3.5 mm logic-level TRS jack: tip = data to the radio and Icom CI-V bus, ring = data from the radio. RS232 radios need an external level-shifter cable |
| Ethernet | W5500 module (WIZ850io or USR-ES1 style) on an SPI socket, included with the kit |
| Front panel | Kenwood K1 microphone jacks (3.5 mm + 2.5 mm), panel speaker connector, volume pot, green status LED, red TX LED, right-angle CONFIG button |
| Debug | 17 test points for power rails and key signals |

## Electrical specifications

### Power

| Parameter | Value |
|---|---|
| DC input | 8 to 15 V DC, centre-positive 5.5 x 2.1 mm barrel jack |
| USB input | 5 V USB-C (500 mA host limit) |
| Current draw | About 400 mA without the speaker; the second codec pair adds about 25 mA |
| Internal rails | +5 V, +5 V analog, +3.3 V, +3.3 V analog |
| Priority | If DC and USB-C are both connected, the node runs from DC |

### Processing and network

| Parameter | Value |
|---|---|
| Processor | ESP32-S3 dual-core, 240 MHz |
| Memory | 16 MB flash, 8 MB PSRAM |
| WiFi | 2.4 GHz 802.11 b/g/n |
| Ethernet | W5500 module (10/100 Mbit/s), included with the kit |
| mDNS name | `allstar-node.local` |
| Console | USB Serial/JTAG on USB-C |

### Audio

| Parameter | Value |
|---|---|
| Codec format | 8 kHz, µ-law (G.711) |
| ADC / DAC pair 1 | PCM1808 / PCM5102A, I2S master |
| ADC / DAC pair 2 | PCM1808 / PCM5102A, I2S slave on pair 1 clocks |
| RX buffer bandwidth | Flat 30 Hz to 1 kHz (x1, x4 and x10 gain) |
| Mic preamp | 29 dB, 150 Hz to 3.4 kHz |
| TX output level | 0 dB nominal, or -31 dB with the pad switch fitted |

### Radio ports

| Parameter | Value |
|---|---|
| Connector | 2 x 6-pin mini-DIN data jack |
| Mini-DIN pins | 1 TX audio, 2 GND, 3 PTT, 4 RX flat (9600), 5 RX de-emphasized (1200), 6 COS |
| Duplex | Full duplex on both ports at the same time |
| RX pin selection | 3-pin jumper per port (pin 4 or pin 5) |
| COS input | 0 to 15 V logic, switches at about 1.1 V, about 0.34 mA at 12 V |
| PTT output | Open-drain, series resistor to the radio |
| PTT fail-safe | Hardware gate drops PTT in about 470 ms if the CPU stops its heartbeat |

### CAT port

| Parameter | Value |
|---|---|
| Connector | 3.5 mm TRS jack (tip = data to radio / CI-V bus, ring = data from radio) |
| Levels | 3.3 V TTL, 5 V tolerant, survives RS232 levels |
| Supported radios | Icom CI-V; Yaesu FT-991A, FT-817/857/897, FTDX10; Kenwood TS and TM-D710/V71; Xiegu |
| Radio detection | Built-in detect scans wiring, speed and model |

### Linking and software

| Parameter | Value |
|---|---|
| Protocol | IAX2, µ-law, UDP port 4569 |
| Links | 6 simultaneous by default, hard limit 10 |
| Jitter buffer | Adaptive, 60 to 300 ms, with packet loss concealment |
| Registration | AllStarLink HTTP registration about every 180 s |
| Repeater controller | Duplex modes 0 to 4, hang timer, courtesy tones, CW ID, RX timeout, stuck-COS lockout |
| Firmware update | Web upload or GitHub release, with startup check and automatic rollback |

## Mechanical

| Parameter | Value |
|---|---|
| PCB size | 142 x 92 mm, 4 layers, 1.6 mm thick |
| Planned enclosure | 150 x 100 mm extruded box |
| Panel connectors | Front: K1 mic jacks, LEDs, CONFIG, volume knob, USB-C. Back: DC jack, two mini-DIN-6, CAT jack, Ethernet RJ45, antenna |
| Mounting | Board-mounted connectors and status light pipes |

## Firmware and licences

| Item | Value |
|---|---|
| Firmware | ESP-IDF 5.5, C, version 0.4 |
| Firmware and web UI licence | GPLv3 |
| Hardware licence | CERN-OHL-S-2.0 |

Full design files, BOM and layout notes are in the
[hardware folder](https://github.com/jeepnjonny/esp32-allstar/tree/main/hardware).
