---
title: Home-brew adapter cables
---

# Home-brew adapter cables

Any radio with a microphone input, a PTT, a speaker output and a ground can
work on a port, even with no data jack. The node gets carrier from VOX, or from
its CTCSS decoder. This page lists the common radios that need such a cable,
and gives the rules for the cable. Each cable plugs into the node's 6-pin
mini-DIN socket and ends in the radio's own connector.

None of these cables has been built or tested yet. Check each radio with a
meter before you connect it to the node.

## What you give up

| With a COR pin | With VOX or CTCSS only |
|---|---|
| The node knows when the radio hears a signal | The node hears the audio, and decides |
| Works with the radio's squelch closed | The radio's squelch must be set correctly |
| No false keys from noise | Noise can key the node |
| No audio delay | About 40 ms of detection delay, plus hang (800 ms default) |
| Can require CTCSS with the COR pin | "Also require CTCSS" works only with the COS pin |

The node cannot hear the radio while it keys it. Use such a radio on port 2 as
a link or hotspot. Do not use it for the receive side of a full-duplex
repeater port.

If the repeater sends a CTCSS tone, choose *CTCSS (firmware decode)* instead of
VOX. That rejects noise. The tone is weaker after the radio's de-emphasis, so
test it on the real radio before you trust it.

## Node side of the cable

| Mini-DIN pin | Node signal | Connect it to |
|---|---|---|
| 1 | TX audio | Radio microphone input, through the 30 dB pad |
| 2 | Ground | Radio ground |
| 3 | PTT, open drain | Radio PTT, directly or through a resistor |
| 4 | RX audio, flat | Not used, unless the radio has a flat or data output |
| 5 | RX audio, de-emphasized | Radio speaker output, or line output |
| 6 | COS | Not used (VOX or CTCSS instead) |

Set the port's RX jumper to pin 5 for a speaker or line output. Set it to pin 4
only if the radio has a flat output.

## The three PTT types

**1. Separate PTT contact.** Ground it to transmit. Most mobiles and the
Kenwood HTs work this way. The node's MOSFET does it directly. No resistor.

**2. PTT through a resistor on the mic line.** Common on Icom HTs, Yaesu
4-conductor HTs and many Chinese HTs. The radio senses the DC current change on
the mic line. Put 2.2 kΩ from the mic line to the node's PTT output, and 1 µF in
series with the mic audio:

```
node pin 1 --[ 1 uF ]--+---- radio mic
                       |
node pin 3 --[ 2.2k ]--+
```

**3. PTT by joining two contacts.** Baofeng, Quansheng and most two-pin clones. The
3.5 mm sleeve is the PTT and the 2.5 mm sleeve is ground. Connect the node's
PTT output to the 3.5 mm sleeve, and the node's ground to the 2.5 mm sleeve.
Some models need 1 to 2 kΩ in that path instead of a direct link.

To find out which type a radio uses, open its speaker mic and look at the PTT
switch, or measure the mic contact's DC voltage. A biased mic line (2 to 8 V)
means an electret mic and usually type 2.

## Level rules

- **TX:** the node gives about 2.1 V rms at full scale. A mic input wants 5 to
  30 mV. Fit the 30 dB pad, then set TX gain to -6 to -20 dB. Without the pad,
  set TX gain to -30 to -40 dB.
- **DC block:** the node's TX output is already AC-coupled (10 µF). A radio's
  mic bias cannot reach it.
- **RX:** a speaker output gives 0.5 to 5 V p-p. The converter's full scale is
  about 3 V p-p. Set RX gain to -6 to -20 dB and set the radio's volume to
  about half. A line or data output is better: its level does not follow the
  volume knob.
- **Bridged speakers:** some radios drive both speaker wires. Measure from the
  speaker minus contact to the radio's ground. If it is not 0 Ω, use both wires
  through a 1:1 600 Ω audio transformer. Do not ground one side.
- **Never use a +V contact.** Examples: Icom 8-pin modular mic pin 1 is +8 V,
  and the 3.5 mm tip of a two-pin HT jack carries 3 to 5 V.

## Radios to build cables for

### Mobiles

| Radio | Radio connector | PTT | RX audio | Notes |
|---|---|---|---|---|
| Kenwood TM-281A, TM-481A | 8-pin modular mic | To ground | External speaker jack | No data jack. Service manual, socket view: pin 3 GND, 4 PTT, 5 MIC GND, 6 MIC, 2 +8 V. Pin 1 is key detect, 7 hook, 8 data detect. The instruction manual numbers the same contacts the other way round: check with a meter |
| Icom IC-2730A/E | 8-pin modular mic | Pin 4 to ground | SP1 or SP2 jack | MIC pin 6, MIC E pin 5, GND pin 7. Pin 1 is +8 V, leave it open |
| TYT TH-9800 | 8-pin modular mic | No pin table in the manual | External speaker jack | The manual shows an 8-pin modular mic jack but gives no pin numbers. Measure the jack, or use the maker's adapter. Cross-band repeat is not full duplex |
| Alinco DR-135, DR-235, DR-435 | DSUB-9 packet port (DB9) | On the DSUB-9 | On the DSUB-9 | A data port, so the cable is simpler than a mic cable. The manual gives the 9-pin table |
| Motorola GM300, Maxtrac, Radius | 16-pin accessory | Pin 3 to ground | Pin 11 | MIC pin 2, flat TX pin 5, GND pin 7. Pin 8 is a programmable digital I/O: set it to CSQ or PL detect. Fit JU551 in position A for flat, unmuted RX. Pins 1 and 16 are a floating speaker: do not ground them |
| Motorola CDM750, CDM1250 | 20-pin accessory | Pin 3 to ground | Pin 11 | The manual calls it a 20-pin accessory connector. Pins 3, 5, 7, 8 and 11 carry the same signals as the GM300. Set the RX audio type in the code plug |
| Vertex VX-2200, VX-2100 | DSUB 15-pin accessory | Pin 6 to ground | Pin 2 | AF in pin 1, AF out pin 2, AF GND pin 3, GND pin 15. Pins 9 to 12 are programmable outputs. The manual names no squelch pin: use VOX or CTCSS |
| Vertex VX-3200 | D-Sub 9-pin accessory | Pin 7 to ground, in data mode | Pin 2, discriminator | Squelch out pin 1, TX data pin 3, GND pin 5. Pin 4 (DTR) selects data mode. Pin 8 is a supply: do not connect |

The Motorola radios and the VX-3200 have a COR output, so they do not need VOX.
Use the *COS pin* carrier detect setting and wire their COR to the node's pin 6.
The VX-2200 has no fixed squelch pin.

### Handhelds

The makers call these jacks "Kenwood compatible two-pin" or "MIC/SP". Builders
often call the two-pin one K1. Most manuals give no contact table, so measure
the contacts before you solder.

| Radio | Radio connector | Notes |
|---|---|---|
| Baofeng UV-5R, UV-82, BF-F8HP | Kenwood-compatible 2-pin (2.5 mm + 3.5 mm) | No contact table in the manual. Measure the four contacts, or copy a stock speaker mic. The [UV-5R cable](cables/uv-5r.md) shows one working set |
| Quansheng UV-K5 | Microphone, earphone and programming jacks. The manual gives no sizes | No contact table. Measure the contacts |
| Wouxun KG-UV9D; TYT TH-UV88 | 2.5 mm + 3.5 mm jacks | No contact table. The TYT manual only says to plug the mic and speaker in |
| Wouxun KG-Q10H | Earphone jack. The manual gives no sizes | No contact table. Measure the contacts |
| Kenwood TH-K20A, TH-K40A, TH-F6A, TH-F7E | 2.5 mm + 3.5 mm jacks (SP/MIC jack) | No contact table. The TH-F6A/F7E manual names the TNC contacts (SP, MIC, PTT, REM/SQ, GND, 3.5 V) but not their order |
| Icom IC-V80 | 3-conductor 2.5 mm mic jack | No contact table. The data sheet gives the mic connector type only |
| Icom IC-T70A | 3-conductor 3.5 mm SP jack and 3-conductor 2.5 mm MIC jack ([SP/MIC] jacks) | No contact table. The remote-control diagram for the 3.5 mm plug labels GND, SP and REMOTE |
| Icom IC-91A | 3-conductor 3.5 mm SP jack and 3-conductor 2.5 mm MIC jack ([MIC/SP] jacks), plus a 2.5 mm DATA jack | No numbered contact table. The [MIC/SP] diagram labels SP, SP GND, MIC, MIC GND and PTT, and says the MIC center contact gives 3.3 V through 330 Ω |
| Icom ID-51 | 3-conductor 3.5 mm SP jack and 3-conductor 2.5 mm MIC jack ([MIC/SP] jack) | No contact table. The user manual names the [MIC/SP] jack only. The service manual lists the connector types |
| Yaesu FT-60R, FT-70DR, FT-3DR | 4-conductor 3.5 mm | No contact table. The manual says the jack carries mic, earphone, PTT and ground. Measure the order |
| Yaesu VX-6R, VX-7R, VX-170 | 4-conductor 3.5 mm | No contact table. Same wording as the FT-60R. The VX-7R packet diagram shows 3.5 mm and 2.5 mm plugs |
| Yaesu FT-4XR, FT-65R, FT-25R | Two 3-conductor jacks: SP and MIC | No contact table. The PTT needs a real current sink. Test it before you trust it |
| Alinco DJ-V series | 3.5 mm SP and 2.5 mm MIC jacks (DJ-V57) | No contact table. Measure the contacts |
| Alinco DJ-G5 | 3.5 mm SP and 2.5 mm MIC jacks | No contact table. The packet diagram labels GND, MIC and 3.5 V, and gives 3.5 V through 100 Ω |
| Alinco DJ-G7, DJ-G29T | One waterproof earphone/microphone terminal. Use the EDS-14 conversion cable for a 3.5 mm SP plug and a 2.5 mm MIC plug | No contact table. The packet diagram labels SP, GND, MIC, PTT (Low) and 3.3 V OUT, through 100 Ω. The manual does not give the contact order clearly: measure it |
| Alinco DJ-G46 | Accessory and programming port (MIC/SP). The manual gives no plug size | No contact table. Measure the contacts |

## Adapter pages

One page per cable. Each page has the drawing, the pin table, the radio
settings and the node settings.

| Radio | Radio connector | Page |
|---|---|---|
| Baofeng UV-5R, UV-82, BF-F8HP | Kenwood-compatible 2-pin: 2.5 mm + 3.5 mm | [UV-5R cable](cables/uv-5r.md) |
| Kenwood TM-281A, TM-481A | 8-pin modular mic and speaker jack | [TM-281A cable](cables/tm-281a.md) |
| Icom IC-2730A/E, IC-2300H | 8-pin modular mic and speaker jack | [Icom 8-pin modular cable](cables/icom-rj45.md) |
| Alinco DR-135, DR-235, DR-435 | DB9 packet port | [Alinco DB9 cable](cables/alinco-db9.md) |
| Motorola GM300, Maxtrac, Radius, CDM750/1250 | 16-pin accessory (20-pin on the CDM750/1250) | [Motorola 16-pin cable](cables/motorola-16pin.md) |

## Radios with no published pin table

These radios can work, but the maker does not print the microphone jack pin
table in the manual. Measure the contacts with a meter first, or use the maker's
adapter cable as a reference.

- Yaesu HTs: FT-60R, FT-70DR, FT-3DR, VX-6R, VX-7R (CT-44 adapter).
- Yaesu FT-4XR, FT-65R, FT-25R (two plugs, close spacing).
- Icom HTs: IC-V80, IC-T70, IC-91A, ID-51 (two jacks).
- TYT TH-9800, Wouxun KG-UV980P, Anytone AT-5888UV. The manual gives the
  microphone keys, not the jack pins.
- Yaesu FTM-100/200/300/400/500. They use a 10-pin mini-DIN and need the
  CT-164 adapter.

Each drawing is the same five steps: node pin 2 to the radio ground, node pin 1
through 1 µF and a fixed pad to the mic input, node pin 3 to the PTT contact,
node pin 5 to the speaker output, and node pin 4 unused.

## Setup on the node

1. **Settings > Port 1 or Port 2 > Carrier detect:** *VOX*, or *CTCSS (firmware
   decode)* if the repeater has a tone.
2. **RX gain:** start at -12 dB. Key the far end and watch the RX meter in the
   dashboard. Speech should reach about -12 dBFS.
3. **VOX threshold:** start at -35 dBFS. Raise it until noise does not key the
   port, then talk and check that it does.
4. **TX gain:** start at -6 dB with the 30 dB pad fitted. Use the 10 s PTT test
   on the System page and listen on another radio. Adjust until the audio is
   clear at normal deviation.
5. **Squelch:** set the radio's squelch just above the noise. VOX cannot do
   this for you.
6. **Stuck COS lockout:** keep it on. A radio with its squelch open will hold
   the port without it.

## Sources

- [WA8LMF, 6-pin mini-DIN connector](http://wa8lmf.net/6-Pin-MiniDin-Data-Connector/index.htm)
- [Tigertronics, HT wiring and the combination mic/PTT line](https://tigertronics.com/sl_wireht.htm)
- [Argent Data, handheld and packet connector pinouts](https://argentdata.com/support/radio_wiring/)
- [Kenwood 2-pin wiring data](https://www.wildtalk.com/knowledge-base/kenwood-2-pin-wiring-data)
- [Motorola CDM accessory connector](https://www.repeater-builder.com/motorola/cdm/cdm-acc-conn.html)
  and [GM300 16-pin table](https://wiki.oarc.uk/radios:gm300)
- [Motorola GM300 service manual](https://www.qrzcq.com/pub/RADIO_MANUALS/MOTOROLA/MOTOROLA--GM-300-Service-Manual.pdf)
- Icom IC-2730A/IC-2730E instruction manual (8-pin modular mic table)
- Yaesu FT-3DE mic connector wiring (Avalon ARC)
