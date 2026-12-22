---
title: Motorola 16-pin adapter cable
---

# Motorola 16-pin adapter cable

This cable connects a Motorola mobile with a 16-pin accessory connector to a
radio port. It fits the GM300, Maxtrac, Radius and SM50. The CDM750 and CDM1250
use a 20-pin accessory connector. Pins 3, 5, 7, 8 and 11 carry the same signals. These radios give
flat TX audio, flat RX audio, PTT and a carrier output, so the node gets a real
COR and does not need VOX.

![Motorola 16-pin adapter cable](../images/motorola-16pin-adapter.png)

Source drawing: [`images/motorola-16pin-adapter.svg`](../images/motorola-16pin-adapter.svg).

## Connections

| Node pin | Goes to | Part in the wire |
|---|---|---|
| 1, TX audio | Pin 5, flat TX audio | 1 µF in series |
| 2, GND | Pin 7 | None |
| 3, PTT | Pin 3, digital input 1 | None |
| 4, RX flat | — | No connection |
| 5, RX audio | Pin 11, RX audio out | 1 µF in series |
| 6, COS | Pin 8, digital output | None |
| — | Pins 1 and 16 | Speaker, floating: do not ground |
| — | Pins 2, 4, 6, 9, 10, 12 to 15 | Not used |

The table is from the Motorola service manual:

| Pin | Signal | Note |
|---|---|---|
| 1 | Speaker minus | Floating. Do not ground |
| 2 | External microphone audio | 80 mV rms, pre-emphasized |
| 3 | Digital input 1 | Program as External PTT |
| 4 | Digital output 2 | Alarm by default |
| 5 | Flat TX audio | 180 mV rms for 60% deviation |
| 6 | Digital input 3 | |
| 7 | Ground | |
| 8 | Digital output / input 4 | Program as CSQ or PL detect |
| 9 | Digital input 5, wakeup | |
| 10 | Digital input 6, ignition | |
| 11 | Flat or filtered RX audio | Set by jumper JU551 |
| 12 | Digital output / input 7 | |
| 13 | Switched B+ | Do not connect |
| 14 | Digital output / input 8 | |
| 15 | RSSI | |
| 16 | Speaker plus | Floating. Do not ground |

## Before you solder

1. Program the radio before you build the cable. Set pin 3 as External PTT and
   pin 8 as CSQ or PL detect. Set the COR active level you want.
2. Set the RX audio type in the code plug. Use flat and unmuted audio for the
   best CTCSS and carrier results. On a GM300, jumper JU551 position A does
   the same in hardware.
3. Check pin 7 to the chassis with a meter. It must read 0 Ω.
4. Do not ground pin 1 or pin 16. They are both sides of the speaker and both
   are live.

## Radio settings

| Setting | Value |
|---|---|
| External PTT | Enabled |
| Pin 3 | External PTT |
| Pin 8 | CSQ or PL detect, active low |
| RX audio | Flat, unmuted, if the code plug allows it |
| Squelch | Set by the code plug or the front panel |

## Node settings

| Setting | Start value |
|---|---|
| Carrier detect | COS pin |
| COS active high | Off, if the radio pulls pin 8 low on a signal |
| RX gain | -6 dB |
| TX gain | -20 dB |
| 30 dB pad | Not fitted |

The flat TX input wants 180 mV rms. The node gives about 2 V rms at full scale,
so the pad stays off and the TX gain goes low. Adjust with the 10 s PTT test.

[Back to the adapter overview](../adapter-cables.md)
