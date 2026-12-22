---
title: Alinco DB9 adapter cable
---

# Alinco DB9 adapter cable

This cable connects an Alinco DR-135, DR-235 or DR-435 to a radio port. These
radios have a DB9 packet port on the rear, so the cable needs no microphone
jack. The port gives TX audio, RX audio, PTT and a squelch output, so the node
gets a real COR and does not need VOX.

![Alinco DB9 adapter cable](../images/alinco-db9-adapter.png)

Source drawing: [`images/alinco-db9-adapter.svg`](../images/alinco-db9-adapter.svg).

## Connections

| Node pin | Goes to | Part in the wire |
|---|---|---|
| 1, TX audio | DB9 pin 9, TX data 1200 | None |
| 2, GND | DB9 pin 5 | None |
| 3, PTT | DB9 pin 7 | None |
| 4, RX flat | — | No connection |
| 5, RX audio | DB9 pin 4, RX data 1200 | None |
| 6, COS | DB9 pin 1, SQC | None |
| — | DB9 pins 2, 3, 6, 8 | See the two speed options below |

The pin table is from the Alinco instruction manual, looking at the rear of the
radio:

| Pin | Signal | Level |
|---|---|---|
| 1 | SQC squelch output | Open collector |
| 2 | RX data 9600 | 500 mV rms into 10 kΩ |
| 3 | TX data 9600 | 300 mV into 600 Ω, 600 mV maximum |
| 4 | RX data 1200 | 100 mV into 600 Ω |
| 5 | Ground | — |
| 6 | No connection | — |
| 7 | PTT input | Low = TX, open = RX |
| 8 | +5 V output | 50 mA maximum |
| 9 | TX data 1200 | 100 mV into 600 Ω |

### 1200 bps cable

Use pins 4, 5, 7 and 9, plus pin 1 for the squelch output. This is the drawing.

### 9600 bps cable

Use pins 3, 5, 7 and 2, plus pin 1 for the squelch output. Move the TX wire from
pin 9 to pin 3, and the RX wire from pin 4 to pin 2. The 9600 input is pin 3,
not pin 9.

## Before you solder

1. Put the radio in packet mode: press FUNC, then SQL, while the F icon is on.
   The display shows the packet marker.
2. Check that DB9 pin 5 reads 0 Ω to the chassis.
3. Check that DB9 pin 1 is open when the squelch is closed and pulls low when a
   signal opens it. Set the COS polarity to match.
4. Do not connect pin 8. It is +5 V out.

## Radio settings

| Setting | Value |
|---|---|
| Packet mode | On. FUNC, then SQL |
| Squelch | Just above the noise |
| Power | Any. The node does not control it |

## Node settings

| Setting | Start value |
|---|---|
| Carrier detect | COS pin |
| COS active high | Off if pin 1 pulls low on a signal, then check the RX light |
| RX gain | 0 dB, then raise it until speech reaches about -12 dBFS |
| TX gain | 0 dB with the 30 dB pad, then adjust |
| 30 dB pad | Fitted |

The manual levels are low: 100 mV for 1200 bps in both directions. The node
gives about 67 mV at full scale with the pad fitted, so TX gain near 0 dB is a
good start. Raise the RX gain if the meter reads low.

[Back to the adapter overview](../adapter-cables.md)
