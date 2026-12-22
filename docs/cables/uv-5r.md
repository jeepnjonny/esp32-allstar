---
title: Baofeng UV-5R adapter cable
---

# Baofeng UV-5R adapter cable

This cable connects a Baofeng UV-5R to a radio port. It also fits the UV-82,
the BF-F8HP and other radios with the Kenwood K1 two-pin jacks. The radio has
no data jack, so the cable uses the K1 jacks for TX audio, PTT and RX audio.
Carrier detect comes from VOX, or from the node's CTCSS decoder.

![UV-5R adapter cable](../images/uv-5r-adapter.png)

Source drawing: [`images/uv-5r-adapter.svg`](../images/uv-5r-adapter.svg).

## Connections

| Node pin | Goes to | Part in the wire |
|---|---|---|
| 1, TX audio | 3.5 mm ring (MIC) | 1 µF in series |
| 2, GND | 2.5 mm sleeve | None |
| 3, PTT | 3.5 mm sleeve | 2.2 kΩ only if the radio will not key |
| 4, RX flat | — | No connection |
| 5, RX audio | 2.5 mm tip (speaker) | 1 µF in series |
| 6, COS | — | No connection |
| — | 3.5 mm tip, 2.5 mm ring | Do not connect: +V and data |

The PTT sleeve and the ground sleeve are separate contacts on this radio. The
node links them only while it transmits. Do not join them inside the cable, or
the radio stays in transmit.

The 3.5 mm tip carries 3 to 5 V. The 2.5 mm ring is the programming data line.
Leave both open.

## Before you solder

1. Set the meter to ohms. Check that the 2.5 mm sleeve reads 0 Ω to the radio's
   battery negative contact.
2. Press PTT on a stock speaker mic and check which contact closes to the
   ground sleeve. Most K1 clones use the 3.5 mm sleeve, but some swap the mic
   and PTT contacts.
3. If a direct ground does not key the radio, add the 2.2 kΩ resistor in the
   PTT wire.

## Radio settings

| Setting | Value |
|---|---|
| Squelch | Just above the noise, so VOX does not key on noise |
| VOX | Off. The node does the VOX |
| Power | Low for the test, then any |

## Node settings

| Setting | Start value |
|---|---|
| Carrier detect | VOX, or CTCSS (firmware decode) if the repeater sends a tone |
| VOX threshold | -35 dBFS, then raise it until noise does not key |
| VOX hang | 800 ms |
| RX gain | -12 dB |
| TX gain | -20 dB |
| 30 dB pad | Fitted |

The 1 µF on the RX line blocks the DC that a bridged speaker amplifier puts on
its output. The 1 µF on the TX line blocks the radio's mic bias from the node.

[Back to the adapter overview](../adapter-cables.md)
