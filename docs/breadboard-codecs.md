---
title: Breadboard: PCM1808 + PCM5102A on an ESP32-S3 dev board
---

# Breadboard: PCM1808 + PCM5102A on an ESP32-S3 dev board

This wires the two common purple codec breakout modules to an ESP32-S3
DevKitC-1 (or clone) so the stock firmware runs unchanged. The pins match
`main/board_pins.h` and the schematic sheet
`hardware/kicad/audio_converters_pcm1808_adc_pcm5102a_da.kicad_sch`
(checked against each other: no mismatches). They are the same GPIOs as
the Radio Test Box rev A, which uses the same codec pair, so one codec
breadboard serves both projects. For the codecs, LM386, Ethernet and LEDs
all wired together, see [breadboard-full.md](breadboard-full.md).

![Breadboard wiring: PCM1808 and PCM5102A to a DevKitC-1](images/breadboard-codecs.png)

What the firmware expects on I2S0 (ESP32-S3 is the master):

| Signal | GPIO | Rate |
|---|---|---|
| MCLK | 16 | 4.096 MHz (256 fs), PCM1808 only |
| BCLK | 4 | 1.024 MHz (64 fs) |
| WS / LRCK | 5 | 16 kHz |
| DOUT (to DAC) | 6 | |
| DIN (from ADC) | 7 | |
| DAC_XSMT (soft mute) | 15 | low = muted |

Format is Philips I2S, 32-bit slots, stereo. Channels: ADC L = radio RX,
ADC R = speaker mic; DAC L = radio TX, DAC R = speakers.

The audio rate is a firmware setting: this node runs 16 kHz, the Radio
Test Box 48 kHz. The wiring is the same.

## The dev board's RGB LED

DevKitC-1 **v1.1** boards have their RGB LED on GPIO38 (the panel speaker
enable here), v1.0 boards on GPIO48 (Ethernet MOSI). Neither is an audio
line any more, so the LED stays dark apart from a possible blink when the
panel speaker switches or Ethernet traffic runs.

## PCM1808 ADC module

| Module pin (silkscreen) | Connect to | Notes |
|---|---|---|
| 5V | dev board 5V | Analog supply (VCC). Needed: 3.3 V here works badly |
| 3.3 (3V3) | dev board 3V3 | Digital supply (VDD). Either 3.3 pin on the module |
| GND (both) | GND | |
| SCK | GPIO16 | This is MCLK, not the bit clock. 33 ohm in series is optional (the PCB has one) |
| BCK | GPIO4 | |
| LRC / LRCK | GPIO5 | |
| OUT / DOUT | GPIO7 | |
| FMT (may read "FMY") | GND | Low = I2S. High = left-justified, which the firmware does not use |
| MD0 | GND | MD1 = MD0 = low: slave mode, MCLK auto-detected |
| MD1 | GND | |
| LIN / L | audio in (radio RX) | Line level, max about 3 V p-p (1 V rms) |
| RIN / R | audio in (speaker mic) | |

FMT, MD0 and MD1 have internal 50k pull-downs, so open also works, but tie
them to GND on a breadboard. Some guides (WLED) say to pull FMT high: don't,
that changes the format.

## PCM5102A DAC module (purple board with a 3.5 mm jack)

This is the board with a 6-pin row (SCK, BCK, DIN, LRCK, GND, VIN), a
9-pin side row (FLT, DEMP, XSMT, FMT, A3V3, AGND, ROUT, AGND, LROUT) and
solder jumpers H1L to H4L on the back.

Main row:

| Module pin | Connect to | Notes |
|---|---|---|
| VIN | dev board 5V (3.3 V also works) | Feeds the module's own 3.3 V regulator |
| GND | GND | |
| SCK | GND | System clock unused: the DAC runs its PLL from BCK, as on the PCB. Don't leave it floating |
| BCK | GPIO4 | |
| LRCK | GPIO5 | |
| DIN | GPIO6 | |

Side row. Each config pin is the middle pad of one H?L jumper, so set it
**either** with a wire here **or** with the jumper, never both (a bridged
jumper and a GPIO driving the same pin fight each other). Wiring them, with
the jumpers left open, matches the PCB:

| Module pin | Connect to | Jumper instead | Why |
|---|---|---|---|
| FLT | GND | H1L to L | Normal latency filter |
| DEMP | GND | H2L to L | De-emphasis off |
| XSMT | GPIO15, plus 10k to GND | H3L to H (always unmuted, GPIO15 unused) | Soft mute, low = muted. The 10k keeps it muted until the firmware starts, as on the PCB |
| FMT | GND | H4L to L | I2S |
| A3V3 | nothing | | The module's analog 3.3 V output. Don't feed it |
| AGND (both) | GND, or the ground of whatever listens | | |
| LROUT | radio TX audio out (left) | | Same as the jack's tip |
| ROUT | speaker audio out (right) | | Same as the jack's ring |

With the pads open and nothing on the side row, FLT, DEMP, XSMT and FMT
float and the DAC is silent or noisy, so do one or the other for every pin.
The jack and the LROUT/ROUT pins give 2.1 V rms full scale, fine for
headphones at low volume.

## Optional: second codec pair (radio port 2)

Port 2 uses a second PCM1808 + PCM5102A pair on I2S1, running as a slave
on the first pair's clocks. Wire a second pair of modules exactly like the
first, except:

| Signal | Connect to |
|---|---|
| PCM1808 #2 SCK (MCLK), BCK, LRC | GPIO16, 4 and 5, shared with pair 1 |
| PCM1808 #2 OUT | GPIO12 |
| PCM5102A #2 BCK, LRCK | GPIO4 and 5, shared |
| PCM5102A #2 DIN | GPIO13 |
| PCM5102A #2 XSMT | GPIO15, shared (one 10k to GND is enough) |
| LIN / LROUT | port 2 radio RX / TX audio. The right channels are unused |

Keep the shared clock wires short; four inputs on BCLK and WS is the
reason the firmware has a fallback (`CONFIG_ALLSTAR_I2S1_OWN_CLOCKS`:
pair 2 gets its own BCLK on GPIO43 and WS on GPIO44, Ethernet INT/RST
unused). Without the second pair fitted the firmware still runs; port 2 is
Off by default, so leave it off. Tie
GPIO12 to GND with 10k so the empty input reads silence.

## Optional: W5500 Ethernet module

A W5500 module (WIZ850io, or the small "W5500 Lite" boards) on SPI2. The
firmware has no presence pin: it reads the W5500 version register at boot.

| Module pin | Connect to | Notes |
|---|---|---|
| 3V3 | dev board 3V3 | The module draws about 130 mA: use a short, solid wire |
| GND | GND | |
| SCLK | GPIO47 | |
| MOSI (data into the W5500) | GPIO48 | |
| MISO (data out of the W5500) | GPIO42 | |
| CS / SCS | GPIO3 | 10k pull-up to 3V3 |
| RST | not to the dev board | 10k pull-up to 3V3 |
| INT | open | |
| 5V | open | |

**Check MISO and MOSI.** Some modules label these from the other side
(or as MI/MO without saying whose output). If the boot log says
`W5500 version mismatched, expected 0x04, got 0x00`, swap the wires on
GPIO42 and GPIO48. A steady `0x00` also shows up when the module has no
power, so check its 3V3 first.

**Build with polled Ethernet.** On rev A, INT and RST go to GPIO44/43,
but on a DevKitC those are the UART lines to the USB-serial chip, which
fights the W5500. Enable *menuconfig > AllStar node: dev board testing >
Ethernet without INT and RST lines (frees GPIO43/44)* (`CONFIG_ALLSTAR_ETH_POLL=y`): the
driver polls every 10 ms and resets the W5500 in software. Never use it
for a rev A board.

**Turn it on.** Settings > Network > Connection: *Ethernet, with WiFi as
backup* (keeps the node reachable over WiFi if the module isn't found),
then reboot. A working module logs `W5500 found`, `link up` and
`Ethernet up, IP ...`, and the dashboard shows the connection as Ethernet.
In the WiFi-only setting the firmware never probes the module.

## Inputs to tie off for bench testing

With no radio board attached, some firmware inputs float and cause false
COS, mic PTT or PTT faults. Tie these:

| GPIO | Tie | Why |
|---|---|---|
| 18 (COS1), 17 (COS2) | 10k to 3V3 | Idle. A jumper to GND fakes COS on that port (the PCB's buffer inverts, so low = carrier) |
| 1, 2 (speaker-mic sense) | 10k to 3V3 | Below 0.6 V reads as mic PTT. Or set Microphone = None |
| 9 to 14 (port 1), 11 to 21 (port 2) | 1k jumper | PTT readback follows the request, so the PTT test doesn't flag a fault |

## Test procedure

1. **Power-up.** Flash, open the serial monitor (USB Serial/JTAG). Expect
   `board init done`, no I2S errors, and the audio overruns count on the
   System page stays at 0.
2. **DAC, speaker channel.** Tones page > *Test on speaker*.
   Hear it in the right ear (ring).
3. **DAC, TX channel.** System page > Radio test > *10 s PTT test*: 1 kHz in the left ear
   (tip) for 10 s. The TX meter shows it.
4. **ADC.** Play phone audio into LIN: the RX meter moves. Into RIN: the
   mic meter moves. Silent input should read near the meter floor, not
   -20 dB of hum (if it does, check the 5V and GND wires).
5. **Through the firmware.** Audio into LIN, then jumper GPIO18 to GND
   (fake COS): the audio plays in the right ear. Remove the jumper: the
   courtesy tone plays.
6. **Loopback.** DAC LROUT (left) through 10k to ADC RIN, with 10k from RIN
   to GND (halves the DAC's bigger swing). Run the PTT test: the mic
   meter shows the 1 kHz tone. This uses the mic input on purpose: DAC L
   into ADC L with COS active would feed back in repeater mode.

Keep the I2S wires short (under about 15 cm) and twist or run GND next to
MCLK if you see dropouts.
