# Breadboard: PCM1808 + PCM5102A on an ESP32-S3 dev board

This wires the two common purple codec breakout modules to an ESP32-S3
DevKitC-1 (or clone) so the stock firmware runs unchanged. The pins match
`main/board_pins.h` and the schematic sheet
`hardware/kicad/audio_converters_pcm1808_adc_pcm5102a_da.kicad_sch`
(checked against each other: no mismatches).

What the firmware expects on I2S0 (ESP32-S3 is the master):

| Signal | GPIO | Rate |
|---|---|---|
| MCLK | 17 | 4.096 MHz (256 fs), PCM1808 only |
| BCLK | 18 | 1.024 MHz (64 fs) |
| WS / LRCK | 21 | 16 kHz |
| DOUT (to DAC) | 38 (48 with the dev-board swap, see below) | |
| DIN (from ADC) | 39 | |
| DAC_XSMT (soft mute) | 14 | low = muted |

Format is Philips I2S, 32-bit slots, stereo. Channels: ADC L = radio RX,
ADC R = speaker mic; DAC L = radio TX, DAC R = speakers.

## GPIO38 and the dev board's RGB LED

DevKitC-1 **v1.1** boards have their RGB LED on GPIO38, which is our DAC data
line. Either live with a flickering LED, or set `idf.py menuconfig` >
*AllStar node: dev board testing* > *swap I2S DOUT and Ethernet MOSI*. Then
DAC DIN goes to **GPIO48** instead of 38. v1.0 boards (LED on GPIO48) need
no change. Check the silkscreen or which pin lights the LED.

## PCM1808 ADC module

| Module pin (silkscreen) | Connect to | Notes |
|---|---|---|
| 5V | dev board 5V | Analog supply (VCC). Needed: 3.3 V here works badly |
| 3.3 (3V3) | dev board 3V3 | Digital supply (VDD). Either 3.3 pin on the module |
| GND (both) | GND | |
| SCK | GPIO17 | This is MCLK, not the bit clock. 33 ohm in series is optional (the PCB has one) |
| BCK | GPIO18 | |
| LRC / LRCK | GPIO21 | |
| OUT / DOUT | GPIO39 | |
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
| BCK | GPIO18 | |
| LRCK | GPIO21 | |
| DIN | GPIO38 (or GPIO48 with the swap) | |

Side row. Each config pin is the middle pad of one H?L jumper, so set it
**either** with a wire here **or** with the jumper, never both (a bridged
jumper and a GPIO driving the same pin fight each other). Wiring them, with
the jumpers left open, matches the PCB:

| Module pin | Connect to | Jumper instead | Why |
|---|---|---|---|
| FLT | GND | H1L to L | Normal latency filter |
| DEMP | GND | H2L to L | De-emphasis off |
| XSMT | GPIO14, plus 10k to GND | H3L to H (always unmuted, GPIO14 unused) | Soft mute, low = muted. The 10k keeps it muted until the firmware starts, as on the PCB |
| FMT | GND | H4L to L | I2S |
| A3V3 | nothing | | The module's analog 3.3 V output. Don't feed it |
| AGND (both) | GND, or the ground of whatever listens | | |
| LROUT | radio TX audio out (left) | | Same as the jack's tip |
| ROUT | speaker audio out (right) | | Same as the jack's ring |

With the pads open and nothing on the side row, FLT, DEMP, XSMT and FMT
float and the DAC is silent or noisy, so do one or the other for every pin.
The jack and the LROUT/ROUT pins give 2.1 V rms full scale, fine for
headphones at low volume.

## Inputs to tie off for bench testing

With no radio board attached, some firmware inputs float and cause false
COS, mic PTT or PTT faults. Tie these:

| GPIO | Tie | Why |
|---|---|---|
| 5 (COS DB9) | 10k to 3V3 | Idle. A jumper to GND fakes COS (default: COS on DB9, active high, through an inverting buffer) |
| 6 (COS mini-DIN), 7 (CTCSS detect) | 10k to 3V3 | Idle |
| 1, 2 (speaker-mic sense) | 10k to 3V3 | Below 0.6 V reads as mic PTT. Or set Microphone = None |
| 9 to 8 | 1k jumper | PTT readback follows the request, so the PTT test doesn't flag a fault |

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
5. **Through the firmware.** Audio into LIN, then jumper GPIO5 to GND
   (fake COS): the audio plays in the right ear. Remove the jumper: the
   courtesy tone plays.
6. **Loopback.** DAC LROUT (left) through 10k to ADC RIN, with 10k from RIN
   to GND (halves the DAC's bigger swing). Run the PTT test: the mic
   meter shows the 1 kHz tone. This uses the mic input on purpose: DAC L
   into ADC L with COS active would feed back in repeater mode.

Keep the I2S wires short (under about 15 cm) and twist or run GND next to
MCLK if you see dropouts.
