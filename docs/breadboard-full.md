---
title: Breadboard: everything wired at once
---

# Breadboard: everything wired at once

One ESP32-S3 DevKitC-1 (or clone) with both codec modules, the LM386
speaker amplifier, the W5500 Ethernet module and the two front-panel LEDs,
so the stock firmware runs with every bench part in place. Pins are from
`main/board_pins.h` (schematic draft 4). The single-part guides have more
detail on each module: [codecs](breadboard-codecs.md),
[Ethernet](breadboard-ethernet.md).

![Breadboard wiring: codecs, LM386, W5500 and LEDs on a DevKitC-1](images/breadboard-full.png)

## Build setting

Turn on `CONFIG_ALLSTAR_ETH_POLL` (*menuconfig > AllStar node: dev board
testing > Ethernet without INT and RST lines*). On the PCB the W5500 INT
and RST use GPIO44 and GPIO43, which on a DevKitC are the USB-UART lines.
Turn it off again for the PCB. Then set Settings > Network > Connection
to *Ethernet, with WiFi as backup*.

## Pin table

| GPIO | Board side | Signal | Goes to |
|---|---|---|---|
| 3V3 | J1 | 3.3 V | 3V3 rails (link the left and right rails) |
| 5V | J1 | 5 V (USB) | 5V rail |
| G | J1 and J3 | GND | GND rails |
| 4 | J1 | I2S BCLK | PCM1808 BCK, PCM5102A BCK |
| 5 | J1 | I2S WS | PCM1808 LRC, PCM5102A LRCK |
| 6 | J1 | I2S DOUT | PCM5102A DIN |
| 7 | J1 | I2S DIN | PCM1808 OUT |
| 15 | J1 | DAC_XSMT (low = mute) | PCM5102A XSMT, plus 10k to GND |
| 16 | J1 | MCLK 4.096 MHz | PCM1808 SCK |
| 3 | J1 | Ethernet CS | W5500 CS, plus 10k to 3V3 |
| 47 | J3 | Ethernet SCLK | W5500 SCLK |
| 48 | J3 | Ethernet MOSI | W5500 MOSI (data into the W5500) |
| 42 | J3 | Ethernet MISO | W5500 MISO (data out of the W5500) |
| 40 | J3 | Green status LED | 1k, LED anode; cathode to GND |
| 39 | J3 | Red TX LED | 1k, LED anode; cathode to GND |
| 18 | J1 | COS port 1 (low = carrier) | 10k to 3V3. Jumper to GND fakes COS |
| 17 | J1 | COS port 2 | 10k to 3V3 |
| 9 and 14 | J1 | PTT1 request and readback | 1k between them |
| 11 and 21 | J1 / J3 | PTT2 request and readback | 1k between them |
| 12 | J1 | I2S1 DIN (codec pair 2) | 10k to GND (no second pair fitted) |
| 1, 2 | J3 | Speaker-mic sense (ADC) | 10k to 3V3 each (below 0.6 V reads as mic PTT) |
| 8 | J1 | Supply sense (ADC) | 100k from 5V, 22k to GND (same divider as the PCB) |
| 43, 44 | J3 | USB-UART TX/RX | Leave free |
| 38 | J3 | Panel speaker switch | Not used: the breadboard speaker is always on |
| 0 | J3 | BOOT = CONFIG button | The board's own BOOT button |
| 45 | J3 | CAT TX to the radio | 10k to GND, then 1k to the G90 CAT tip (see below) |
| 46 | J1 | CAT RX from the radio | 4.7k to 3V3, then 1k to the G90 CAT ring (see below) |

Not used on the breadboard: 10 (PTT heartbeat, feeds the PCB's PTT gates),
13 (I2S1 DOUT, second codec pair), 41 (CAT tip read-back, only used with
the one-wire CI-V setting on the PCB), and 35, 36, 37
(octal PSRAM on N8R8 / N16R8 modules: never use these).

## Module straps

| Module | Pin | Connect to |
|---|---|---|
| PCM1808 | 3.3V / 5V / GND | 3V3 / 5V / GND rails |
| PCM1808 | FMT, MD0, MD1 | GND (I2S, slave mode) |
| PCM1808 | LIN / RIN | Radio RX audio / speaker mic, line level |
| PCM5102A | VIN / GND | 5V / GND |
| PCM5102A | SCK, FLT, DEMP, FMT | GND (H1L-H4L jumpers left open) |
| PCM5102A | A3V3 | Open |
| PCM5102A | LROUT / ROUT | Radio TX audio / LM386 input |
| W5500 | 3V3 / GND | 3V3 / GND rails (about 130 mA) |
| W5500 | RST | 10k to 3V3 |
| W5500 | INT, 5V | Open |

## G90 CAT bench wiring

To test the CAT features with a Xiegu G90, use its front-left User jack (a
3.5 mm stereo jack at 3.3 V TTL: tip = data into the radio, ring = data
from the radio, sleeve = ground). This is 3 wires; the DB9, MAX3232 and
buffers are not needed.

The PCB drives and reads this jack through MOSFET inverters, and the
firmware inverts the UART to match. The breadboard wires the pins straight
to the jack, so it needs the setting that turns the inversion off (*3.5 mm
(TX and RX), inverted*), which reads the radio on GPIO46. The other two
connection settings send inverted bytes and the G90 never answers.

| Wire | From | To |
|---|---|---|
| Ground | GND rail | G90 sleeve |
| TX | GPIO45 | 10k to GND, then 1k in series to G90 tip |
| RX | GPIO46 (J1, between GPIO3 and GPIO9) | 4.7k to 3V3, then 1k in series to G90 ring |

The 10k on GPIO45 is the strap pull-down the board wants at boot. It is
the same value as the PCB. GPIO45 and GPIO46 are strapping pins: plug the
CAT cord in after the node has booted. With the right setting GPIO45 idles
high (about 3.3 V) once the node is running.

Settings after the flash:

1. Turn the radio on before you plug in the CAT cord. The G90 manual warns
   that data at power-up can start its firmware-update mode.
2. Open **Settings > CAT port**. Set *Radio to control* to *Xiegu G90*,
   *Baud rate* to 19200 (the G90 default; match the radio's CAT menu),
   *Radio connection* to *3.5 mm (TX and RX), inverted*, and *CI-V address*
   blank (the G90 default is 0x88).
3. Set the profile by hand. *Detect radio* expects the PCB's inverters and
   fails on this wiring ("the tip is held low"); a G90 also answers like
   the Icom it imitates, so Detect can name it IC-7100. Choose *Xiegu G90*
   under *Radio to control* instead.
4. On the Radio control tile, set 14.074 USB. The radio follows. If nothing
   answers, check the connection setting above, then swap the tip and ring wires.

## LM386 speaker amplifier (same values as the PCB)

| Part | PCB ref | Value | Between |
|---|---|---|---|
| Input divider top | R67 | 33k | PCM5102A ROUT to node A |
| Input divider bottom | R68 | 1k | Node A to GND |
| Input coupling | C79 | 10 µF (polarity either way, both sides sit at 0 V) | Node A to the pot's top |
| Volume pot | RV1 | 10k log | Top from C79, bottom to GND, wiper to LM386 pin 3 |
| RF filter | C80 | 1 nF | Pin 3 to GND |
| Supply decoupling | C82, C83 | 10 µF and 220 µF | Pin 6 (5V) to GND, + to pin 6 |
| Bypass | C81 | 10 µF | Pin 7 to GND, + to pin 7 |
| Zobel | R69, C84 | 10 Ω in series with 47 nF | Pin 5 to GND |
| Output coupling | C85 | 220 µF | + to pin 5, − to speaker + |
| Speaker | | 8 Ω | Speaker − to GND |

Pins 2 and 4 go to GND, pins 1 and 8 stay open (gain 20). With no pot,
wire C79 straight to pin 3: full scale is then about 1.2 V rms into the
speaker (about 0.2 W), loud but clean. The divider drops the DAC's 2.1 V
rms full scale to about 60 mV so the LM386 doesn't clip.

## LEDs

1k matches the PCB and gives about 1.3 mA through a red LED, plenty for
a light pipe but dim on an open breadboard. For brighter, use 330 Ω on red
(about 4 mA). A modern pure-green LED (about 3 V forward drop) gets very
little current from 3.3 V through 1k: use 100 to 220 Ω for that one.

## Pin conflicts to know about

- **GPIO43/44 (Ethernet INT/RST on the PCB) are the DevKitC's USB-UART
  lines.** Build with `CONFIG_ALLSTAR_ETH_POLL`; it is off by default.
- **The DevKitC's RGB LED** sits on GPIO48 (v1.0 boards, Ethernet MOSI) or
  GPIO38 (v1.1 boards, panel speaker switch). The firmware turns it off at
  boot; on a v1.0 board it may flicker with Ethernet traffic. Cosmetic only.
- **GPIO3 is a strapping pin** (JTAG source). The 10k pull-up on CS is
  what it wants anyway. GPIO0, 45 and 46 are the other straps: GPIO46
  carries the G90 CAT receive line (plug the cord in after boot), and
  GPIO45 gets the 10k pull-down shown in the G90 CAT section.
- **The red TX LED is on GPIO39**, not GPIO16 as in draft 3: GPIO16 is MCLK
  since the codec pins moved to the Radio Test Box layout.
- **GPIO21 is now the port 2 PTT readback** (it was CTCSS detect). An old
  10k pull-up to 3V3 there would read as a stuck port 2 PTT; use the 1k to
  GPIO11 instead.

## Quick test

1. Flash and open the serial monitor: `board init done`, `W5500 found`,
   `link up`, no I2S errors. The green LED shows the network state.
2. Tones page > *Test on speaker*: the tone plays on the LM386 speaker.
   Turn the pot to set the level.
3. System page > Radio test > *10 s PTT test*: the red LED lights and 1 kHz
   comes out of LROUT.
4. Audio into LIN, then jumper GPIO18 to GND (fake COS on port 1): the
   audio plays on the speaker. Remove the jumper: the courtesy tone plays.
