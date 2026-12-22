---
title: Icom RJ-45 adapter cable
---

# Icom RJ-45 adapter cable

This cable connects an Icom mobile with an 8-pin modular microphone jack to a
radio port. It fits the IC-2730A/E and the IC-2300H. Both radios use the same
eight pins for the microphone, PTT and ground. Neither radio has a data jack,
so the cable uses the microphone jack for TX audio and PTT, and a speaker jack
for RX audio. Carrier detect comes from VOX.

![Icom RJ-45 adapter cable](../images/icom-rj45-adapter.png)

Source drawing: [`images/icom-rj45-adapter.svg`](../images/icom-rj45-adapter.svg).

## Connections

| Node pin | Goes to | Part in the wire |
|---|---|---|
| 1, TX audio | Microphone jack pin 6 (MIC) | 1 µF in series |
| 2, GND | Microphone jack pins 5 (MIC E) and 7 (GND), and the speaker jack sleeve | None |
| 3, PTT | Microphone jack pin 4 (PTT) | None |
| 4, RX flat | — | No connection |
| 5, RX audio | SP1 or SP2 tip | 1 µF in series |
| 6, COS | — | No connection |
| — | Microphone jack pins 1, 2, 3, 8 | Do not connect |

The microphone jack table is from the Icom instruction manuals, front panel
view:

| Pin | IC-2730A/E | IC-2300H |
|---|---|---|
| 1 | +8 V out, 10 mA | +8 V out, 35 mA |
| 2 | MIC U/D | Channel up/down |
| 3 | 8 V switch, HM-207 detect | 8 V control in |
| 4 | PTT, ground to transmit | PTT, ground to transmit |
| 5 | MIC E, microphone ground | GND, microphone ground |
| 6 | MIC | MIC |
| 7 | GND, PTT ground | GND |
| 8 | DATA IN, HM-207 data | Data IN |

Pin 1 is a supply for the stock microphone. Pin 3 grounds when an HM-207 is
fitted on the IC-2730. Do not connect either one.

## Before you solder

1. Check that the speaker jack sleeve reads 0 Ω to the radio's chassis. If it
   does not, the speaker amplifier is bridged. Use a 1:1 600 Ω transformer
   between the jack and node pin 5.
2. Check that microphone jack pins 5 and 7 both read 0 Ω to the chassis. If
   only pin 7 does, connect node pin 2 to pin 7 and take the MIC return from
   pin 5 through the cable shield.
3. With the radio off, check for 0 Ω between the plug shell and pin 7.

## Radio settings

| Setting | Value |
|---|---|
| Squelch | Just above the noise, so VOX does not key on noise |
| Volume | About half |
| External speaker | SP1 or SP2, as the menu sets it |
| Microphone | Leave the stock microphone unplugged |

The IC-2730 is a dual-band radio. The IC-2300H is 2 m only. On the IC-2730, the
speaker jacks follow the band setting in the menu: check which jack carries the
band you use.

## Node settings

| Setting | Start value |
|---|---|
| Carrier detect | VOX |
| VOX threshold | -35 dBFS, then raise it until noise does not key |
| VOX hang | 800 ms |
| RX gain | -12 dB |
| TX gain | -10 dB |
| 30 dB pad | Fitted |

[Back to the adapter overview](../adapter-cables.md)
