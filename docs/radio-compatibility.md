---
title: Radios for the mini-DIN-6 ports
---

# Radios for the mini-DIN-6 ports

Which VHF/UHF radios plug into the two radio ports, and which ones need an
adapter or a different interface. The list comes from the radios' manuals and
from the interface makers' lists. **None of it is bench-tested on this node
yet.** Check the radio's own manual before you buy a cable.

## What the port needs

The node uses five signals on each port. Its pinout is the standard "packet"
or "data" pinout of the Japanese makers:

| Mini-DIN pin | Signal | Direction on the node | Level |
|---|---|---|---|
| 1 | TX audio | Out | About 2 V rms full scale, then a 30 dB pad option and build-out |
| 2 | Ground | n/a | n/a |
| 3 | PTT | Out, open drain to ground | 30 V, 500 mA MOSFET |
| 4 | RX audio, flat (9600) | In | 100 to 500 mV p-p typical |
| 5 | RX audio, de-emphasized (1200) | In | 100 to 300 mV p-p typical |
| 6 | Squelch / COR | In | 0 to 15 V logic, switches at 1.1 V |

The RX jumper inside the node picks pin 4 or pin 5 for each port. The COS
polarity is a setting. A solder jumper next to each COS input adds a pull-up
for a true open-collector squelch output.

There is no CTCSS line. The node decodes and encodes CTCSS in firmware.

## How to judge a radio

A radio is directly compatible when all of these are true:

1. It has a 6-pin mini-DIN data or packet jack.
2. Pin 3 keys the transmitter when you pull it to ground.
3. Pin 6 goes to a logic level when the squelch opens.
4. At least one RX audio pin is live in FM, at a fixed level.
5. Pin 1 takes microphone-level audio and the radio has a data or packet
   mode that uses that pin.

A radio is a poor node radio when its data jack is fixed to one band, when it
has no squelch output, or when its TX audio input needs more level than the
node can give.

## Directly compatible radios

These radios use the standard pinout on all six pins. A straight 6-pin
mini-DIN cable works. Set the radio to packet or data mode, and set the node's
RX jumper to pin 4 (flat) or pin 5 (de-emphasized).

| Radio | Bands | COR | Notes |
|---|---|---|---|
| Kenwood TM-V71A/E | 2 m / 70 cm | High | Both bands on the data jack, cross-band full duplex. A common AllStar radio |
| Kenwood TM-D710A/E/G | 2 m / 70 cm | High | Both bands on the data jack. CAT also works on the node's 3.5 mm CAT jack, through a TTL-to-RS232 adapter (hold RTS on) |
| Kenwood TM-D700A | 2 m / 70 cm | High | Older APRS radio |
| Kenwood TM-V7A, TM-V708A | 2 m / 70 cm | High | |
| Kenwood TM-G707A, TM-733A | 2 m / 70 cm | High | |
| Kenwood TM-251/255, TM-451/455 | 2 m or 70 cm, single band | High | |
| Kenwood TS-480HX/SAT | HF/6 m/2 m/70 cm | High | Base radio. 6-pin DATA jack |
| Yaesu FT-8800R | 2 m / 70 cm | High | Packet receive band is selectable; packet transmit stays on the main band. Squelch: 5 V open, 0 V closed |
| Yaesu FT-8900R | 10 m/6 m/2 m/70 cm | High | Same data jack as the FT-8800R, with the same band rule |
| Yaesu FT-7900R, FT-7800R | 2 m / 70 cm | High | 6-pin mini-DIN data jack for 1200 or 9600 bps |
| Yaesu FT-7100M, FT-8000M, FT-8100M, FT-8500M | 2 m / 70 cm | High | Older mobiles |
| Yaesu FT-1500M | 2 m | High | Single band |
| Yaesu FT-817/817ND, FT-818 | HF/6 m/2 m/70 cm | High | Portable. Packet is FM only; the same jack also takes SSB AFSK |
| Yaesu FT-857/857D, FT-897/897D | HF/6 m/2 m/70 cm | High | Pins 4 and 5 are the two audio outputs, as on the FT-817 |
| Yaesu FT-450/450D | HF/6 m | High | Packet can use LSB or USB (menu D TYPE), not only FM |
| Icom IC-208H, IC-207H | 2 m / 70 cm | High | Both manuals: +5 V when the squelch opens |
| Icom IC-2720H, IC-2800H, IC-2820H | 2 m / 70 cm | High | Data jack follows the selected band |
| Icom IC-7000 | HF/6 m/2 m/70 cm | Low | Pin 4 is 9600 out only, pin 5 is 1200 out only. Menu 3-4 sets 9600 mode |
| Icom IC-910H | 2 m / 70 cm | Low | Two 6-pin mini-DIN data sockets: DATA (MAIN) and DATA (SUB). Use one |
| Icom IC-9100 | HF/6 m/2 m/70 cm | Low | |
| Alinco DR-735T/E | 2 m / 70 cm | Low | See the notes below |

The node's open-drain PTT suits all of these. The MOSFET sinks more current
than a USB interface's GPIO pin, so radios that need a real sink to key (Icom
and Alinco) work without the special adapter those interfaces need.

## Direct, with one setting or jumper changed

These radios use the same 6-pin connector, but one pin or one menu item is
different.

| Radio | Difference | What to do |
|---|---|---|
| Yaesu FT-991A | Pin 4 is SHIFT (an RTTY input), not an audio output. Pin 5 is the only RX audio out | Set the RX jumper to pin 5. Set menu 070 DATA IN SELECT = REAR and 071 DATA PTT SELECT = DAKY |
| Yaesu FT-891 | The rear labels show SQL, SHIFT, PTT, DATA OUT, GND and DATA IN, as on the FT-991A: one audio output only | Find DATA OUT with a continuity check or the manual, then set that RX jumper. Set menu 08-09 DATA IN SELECT = REAR and 08-10 PTT SELECT = DAKY |
| Yaesu FTDX10, FTDX1200, FTDX3000 | 6-pin DATA jack; read the pin table in the manual before you wire it | Set the RX jumper to the pin that carries DATA OUT |
| Icom IC-706MKIIG | Squelch is active low. Menu 29 sets the data speed | Set *COS active high* to off. Pin 4 is 9600 out, pin 5 is 1200 out. The PTT needs a real sink; the node has one |
| Alinco DR-735T/E | Squelch is inverted: open is 0 V, closed is 5 V. The data jack is the right band only. Maximum TX data speed is 4800 bps | Set *COS active high* to off. Put the node's frequency on the right band |
| Kenwood TM-D710 with the RC-D710 panel | The panel's DATA terminal has a different table from the radio's own jack | Use the radio's rear data jack, not the panel's |

## Needs an adapter cable

The connector is not a 6-pin mini-DIN, or the wiring is proprietary. These are
not directly compatible.

| Radio | Connector | Adapter |
|---|---|---|
| Yaesu FTM-100D, FTM-200, FTM-300, FTM-400, FTM-500, FTM-150R, FTM-310, FTM-6000 | 10-pin mini-DIN | Yaesu CT-164 (10-pin to 6-pin) |
| Yaesu FTM-350 | 8-pin mini-DIN | Yaesu CT-141 (8-pin to 6-pin) |
| BTECH UV-50X3 | 8-pin mini-DIN | 8-pin to 6-pin cable. BTECH lists no adapter |
| Yaesu FT-2600M | DSUB 9-pin data connector | Build a DSUB-9 to 6-pin cable. PTT is pin 7, ground to transmit |
| TYT TH-9000 | 3.5 mm data terminal (cloning only) | No TNC port. Use the microphone jack and VOX |
| Bridgecom BCM-220 | 15-pin D-SUB accessory | Masters Communications BCM-6 adapter |
| Motorola GM300 | 16-pin accessory | Argent Data GM300 adapter |
| Motorola CDM750 | 20-pin accessory | Build a 20-pin cable. The GM300 adapter is for the 16-pin plug |
| Kenwood TM-271A (US model) | No data jack. E models have a 6-pin mini-DIN | Modification of the radio |
| Icom IC-2730A/E, IC-2300H | No data jack | TX audio and PTT on the 8-pin modular mic jack, RX audio from the external speaker jack. No COR pin |

The FTM radios also need the right menu settings. The FTM-100 needs the APRS
modem off before the data jack gives receive audio. The FTM-200 and FTM-300
need the data band fixed and the data speed on 9600.

## No wired data interface

Most handhelds have no data jack. They have the two-pin Kenwood-compatible jacks (2.5
mm speaker, 3.5 mm mic and PTT), a 4-conductor 3.5 mm jack, or USB and
Bluetooth only. None of these give the node a squelch output or a PTT input.

| Family | Audio connector | Why it is not direct |
|---|---|---|
| Baofeng, Wouxun, TYT, Anytone HTs | Kenwood-compatible 2-pin: 2.5 mm + 3.5 mm | PTT is a resistor on the mic line. No COR |
| Kenwood TH-K, TH-D72, TH-D74, TH-D75 | 2.5 mm + 3.5 mm, plus USB or Bluetooth | PTT is on the mic line. No COR |
| Yaesu FT-60, FT-65, VX series | 4-conductor 3.5 mm, or 7-pin (VX-8R) | PTT is on the mic line. No COR |
| Icom IC-91, IC-92, ID-51 | Mic and speaker jack | PTT is on the mic line. No COR |
| Chinese mobiles: TYT TH-9800, Wouxun KG-UV980, Anytone AT-578 | 8-pin modular mic jack, no data jack | TX audio and PTT only. RX audio from the speaker jack |
| Vero VR-N76, BTECH UV-PRO, Radioddity GA-5WB | Kenwood-compatible 2-pin, plus Bluetooth KISS TNC | No wired PTT or COR |
| Icom IC-705 | USB and Bluetooth | No analog data jack |

An HT can still be used on the *front panel* K1 jack, with the radio in VOX
mode. That is a half-duplex link only, and the node cannot key the HT or read
its squelch. Do not use it for port 1 of a repeater.

With a home-brew adapter cable these radios can still work on a radio port,
with VOX or CTCSS decode instead of a COR pin. The radio list, the PTT types
and the cable rules are in [Home-brew adapter cables](adapter-cables.md).

## CAT control profiles

The node's CAT control on the 3.5 mm jack has its own built-in profile for
each exact model. The profile sets the TX band limits, maximum power and
capability flags; it is separate from the 6-pin data port above. The built-in
profiles cover:

| Profile family | Radios |
|---|---|
| Kenwood TS | TS-480, TS-590S/SG, TS-890S, TS-2000 |
| Kenwood TM-D710 / TM-V71 | TM-D710, TM-V71 (band A, VFO mode) |
| Yaesu FT-991A family | FT-991A, FT-891, FT-710, FTDX10 |
| Yaesu FT-817 family | FT-817, FT-818, FT-857, FT-897 |
| Icom CI-V | IC-7300, IC-705, IC-7100, IC-9700, IC-706MKIIG, and `ic_other` for other CI-V radios |
| Xiegu | G90, X6100, X108G |

Built-ins use region 2 (USA) bands. An override file on the node can change
bands or add a model without a firmware release. USB-only radios in the list
(FT-891, FT-710 and IC-705) still have no serial CAT jack on the node. The
full profile table with bands and controls, the implemented and missing
control fields, and the override file format are in
[Control a radio on the CAT port](how-to/radio-control-cat.md).

## Connector families

| Connector | Typical use | Direct to the node? |
|---|---|---|
| 6-pin mini-DIN, standard data pinout | Kenwood, Yaesu FM mobiles, Icom mobiles, Alinco | Yes |
| 6-pin mini-DIN, Yaesu HF layout | FT-891, FT-991A: pin 4 = SHIFT | Yes, with the RX jumper on pin 5 |
| 8-pin mini-DIN | Yaesu FT-817 ACC, FT-857/897 CAT/LINEAR jack, FTM-350 data | No. CAT works on the node's 3.5 mm jack with a mini-DIN-8 to TRS cable |
| 10-pin mini-DIN | Yaesu FTM-100/200/300/400/500/6000/150R/310 | No. Use CT-164 |
| 13-pin DIN ACC | Kenwood TS-2000/TS-590, Icom IC-7300 | No. CAT only, and only some models |
| 8-pin DIN ACC | Icom IC-9700 | No. CAT only |
| 8-pin modular mic jack | Icom mobiles, Chinese mobiles | No. TX audio and PTT only |
| Kenwood-compatible 2-pin: 2.5 mm + 3.5 mm | Most HTs, Chinese mobiles, Kenwood speaker mics | No. The node's front K1 jack is an input |
| 4-conductor 3.5 mm, 7-pin | Yaesu HTs | No |
| USB, Bluetooth | IC-705, TH-D75, VR-N76 | No analog audio or PTT |

## Things to check before you buy

1. **Band routing.** For a full-duplex node, the data jack must carry TX on one
   band and RX on the other. The FT-8800R and FT-8900R let you pick the packet
   receive band, but packet transmit stays on the main band. The Alinco DR-735
   uses the right band only. Check the manual for each radio.
2. **Squelch polarity.** Most radios are high when open. Icom and Alinco are
   often low when open. This is a setting, so either works.
3. **Squelch current.** Some Icom squelch outputs source only about 100 uA.
   The node's COS input is high impedance, so this is fine. Do not close the
   pull-up solder jumper for these radios.
4. **TX audio level.** Data inputs differ a lot: 40 mV p-p on a Yaesu at 1200,
   100 to 300 mV rms on an Icom, 350 to 600 mV p-p on a Kenwood at 9600.
   Set the port's TX gain, and fit the 30 dB pad only if the radio needs it.
5. **Menu mode.** Most radios need packet or data mode on, and the data input
   set to the rear jack. Some mute the front microphone while PTT is grounded,
   which is what you want.
6. **No power on the jack.** No 6-pin data port supplies 5 V.
7. **CTCSS.** Turn the radio's own tone encode off if the node encodes CTCSS,
   or you get two tones.

## Sources

- [WA8LMF, 6-pin mini-DIN data/packet connector](http://wa8lmf.net/6-Pin-MiniDin-Data-Connector/index.htm):
  pin functions, levels, and the differences between makers.
- [Masters Communications, radios with a mini-DIN-6 data port](https://masterscommunications.com/products/radio-adapter/faq/radios-with-mini-din6.html):
  the model list and the adapter notes.
- [Kits 4 Hams, radios with the 6-pin mini-DIN interface](https://kits4hams.com/wp-content/uploads/2024/04/Some-Radios-with-the-6-Pin-miniDIN-interface-v3.pdf):
  a shorter list, with tested models marked.
- [AllScan, mobile radio node](http://allscan.info/docs/mobile-radio-node.php):
  which radios support cross-band full duplex on the data jack.
- Yaesu FT-8800R, FT-857, FT-897, FT-817, FT-891 and FT-991A manuals: pin
  tables and levels.
- Icom IC-7100 basic manual: DATA2 socket table and squelch levels.
- Alinco DR-735 manual: mini-DIN table and the inverted squelch.
- Kenwood TM-V71 data port wiring (hamvoip.org) and the TM-D710 manual.
