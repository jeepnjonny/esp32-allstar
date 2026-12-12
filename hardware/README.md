# Hardware: rev A, draft 4

Schematic, BOM and simulations for the ESP32-S3 AllStar node. Licence:
CERN-OHL-S-2.0 ([`LICENSE`](LICENSE)).

> **Status:** schematic only. Net-checked, not yet breadboard-verified, no
> PCB layout yet. Work through [Check before layout](#check-before-layout)
> first. Drafts 4 and 4.1 (two radio ports, CAT port) were edited outside KiCad: open it in
> KiCad 10, tidy the new sheets, run ERC and re-plot `allstar_node.pdf` and
> the block-diagram image (both still show draft 3).

![Block diagram, schematic page 1](../docs/images/schematic-block-diagram.png)

## Files

| Path | What |
|---|---|
| [`allstar_node.pdf`](allstar_node.pdf) | The schematic plot. Still draft 3 (11 pages): re-plot from KiCad for draft 4 (15 pages) |
| `kicad/` | KiCad 10 project. Open `allstar_node.kicad_sch`. **This is the source of truth** |
| `kicad/allstar.kicad_sym`, `kicad/allstar.pretty/` | Project symbols and footprints (light-pipe LED footprint) |
| [`allstar_node_bom.csv`](allstar_node_bom.csv) | BOM with LCSC numbers, JLC Basic/Extended and who fits each part |
| `sim/` | ngspice front-end simulations and `sim_results.png` |
| `net_check.txt` | Draft 4 net check: every draft 3 connection that should survive is unchanged, plus the intended new nets |
| `generator/` | The Python that produced drafts 1 to 3. The KiCad files have since been edited by hand (layout tidy, footprints), so the generator is no longer in step: edit the KiCad project instead |

## Schematic pages

| Page | Sheet | Main parts |
|---|---|---|
| 1 | Block diagram | |
| 2 | Power input and regulators | DC jack, USB-C, AP63201 buck, AMS1117 3.3 V, XC6206 3.3 V analog |
| 3 | ESP32-S3 module | WROOM-1U-N16R8, CONFIG button, status and TX LEDs |
| 4 | Audio converters 1 | PCM1808 ADC, PCM5102A DAC: port 1 and speaker-mic, I2S0 master |
| 5 | Radio port 1 | Mini-DIN-6, COS buffer, PTT gate and heartbeat |
| 6 | Port 1 RX audio | 3-pin RX pin jumper (mini-DIN pin 4 or 5), LMV358 buffer, x1/x4/x10 gain jumper |
| 7 | Speaker mic (K1) | K1 jacks, mic bias, PTT sense, 30 dB preamp |
| 8 | Port 1 TX audio | DAC level, optional 30 dB pad, build-out resistors |
| 9 | Speaker amplifier | Volume pot, LM386 for the mic speaker and the panel speaker (both always on) |
| 10 | Ethernet add-on | WIZ850io / USR-ES1 socket |
| 11 | Radio port 2 | Same circuit as page 5 (PTT_HB shared) |
| 12 | Port 2 RX audio | Same circuit as page 6; spare op-amp tied off |
| 13 | Port 2 TX audio | Same circuit as page 8 |
| 14 | Audio converters 2 | Second PCM1808 + PCM5102A on I2S1 (slave, shares MCLK/BCLK/WS/XSMT); right channels unused |
| 15 | CAT port | RS232 DB9 male (MAX3232, RTS held on) and a 3.5 mm logic-level jack (CI-V and 3-wire TTL), strap pull-downs |

**Reading it:** parts connect through net labels; labels with the same name
are the same wire. Arrow-shaped labels continue on the sheets listed next to
them. Each dashed box is one function, with a one-line note.

## Connectors

| Ref | Connector | Panel | Notes |
|---|---|---|---|
| J1 | USB-C | Front | 5 V sink only, no PD. Also the console and flashing port |
| J2 | DC barrel 5.5 x 2.1 mm | Back | 6 to 15 V, centre positive |
| J4 | Mini-DIN-6 | Back | Port 1 (repeater or hotspot radio), pinout below |
| J13 | Mini-DIN-6 | Back | Port 2 (link or hotspot radio), same pinout |
| J12, J15 | 1x3 header + shunt | Inside | RX pin per port: 1-2 = mini-DIN pin 4 (9600), 2-3 = pin 5 (1200) |
| J5, J14 | 1x3 header + shunt | Inside | RX gain per port (x1 / x4 / x10) |
| RV1 | 9 mm pot, horizontal | Front | Speaker volume (both speakers) |
| J16 | DB9 male | Back | RS232 CAT port, PC-style DTE: 2 RXD in, 3 TXD out, 7 RTS out (always on), 5 GND. A straight cable goes to a radio's DB9 female CAT port (Kenwood, FT-991A, FTDX10; TM-V71/D710 with a PG-5G) |
| J17 | 3.5 mm TRS jack | Back | Logic-level CAT: tip = data to radio and Icom CI-V bus, ring = data from radio, sleeve = ground (Digirig / Xiegu G90 pinout). Mono cord to an Icom REMOTE jack; stereo cord to a G90; mini-DIN-8 to TRS cable for FT-817/857/897 |
| J6 | 3.5 mm jack (K1) | Front | Tip +V from radio (unused), ring mic+, sleeve mic return / PTT |
| J7 | 2.5 mm jack (K1) | Front | Tip speaker, ring NC, sleeve ground |
| J8 | 1.25 mm PicoBlade-style 2-pin, vertical SMD (SHOU HAN 1.25-2P, LCSC C393945) | Top | 8 ohm panel speaker. Mates with a 1.25 mm 2-pin plug, as on the Radio Test Box |
| J9, J10 | 2 x 1x6 sockets | Back | WIZ850io / USR-ES1 Ethernet module |
| | SMA bulkhead | | WiFi antenna, u.FL pigtail from the module |
| SW2 | Right-angle 6x6 tact | Front | CONFIG / BOOT (GPIO0) |
| D4, D5 | 0603 LED + light pipe | Front | Green status (GPIO40), red TX (GPIO39) |

| Mini-DIN pin | Signal (both ports) |
|---|---|
| 1 | TX audio |
| 2 | Ground |
| 3 | PTT out |
| 4 | RX audio, flat (9600): RX pin jumper 1-2 |
| 5 | RX audio, de-emphasized (1200): RX pin jumper 2-3 |
| 6 | Squelch / COS in |

Only TX, RX, PTT, COS and ground are used; there is no CTCSS line. The COS
inputs take 0 to 15 V logic and switch at about 1.1 V. Close the solder
jumper next to each for an open-collector radio output.

ESP32 pins for the second port: COS2 GPIO17, PTT2_REQ GPIO11, PTT2_SENSE
GPIO21, I2S1 DIN GPIO12 and DOUT GPIO13.

The CAT port (page 15) uses three GPIOs for both jacks. GPIO45 (CAT_TXD)
drives the MAX3232 (DB9 pin 3) and a 74LVC1G07 open-drain buffer on the
3.5 mm tip (4.7k pull-up to 3.3 V), so the tip works as an Icom CI-V bus
member and as a 3.3 V TTL output. GPIO41 (CAT_TIP) reads the tip back
through a 74LVC1G17 (CI-V data and our own echo). GPIO46 (CAT_RXD_N) is a
74LVC1G00 NAND of the 3.5 mm ring and the MAX3232 receiver: the unused one
idles high, so the output idles low and firmware inverts UART RX. 45 and 46
are strapping pins: both have 10k pull-downs, 45 only drives logic inputs
and 46 only sees a signal that idles low. DB9 RTS is held on (MAX3232 T2IN
pulled low), as the TM-D710 uses hardware handshake. Only one radio at a
time: Settings > Serial > Detect radio finds which jack, speed and model.
The DB9 symbol on page 15 is the generic D-sub symbol with a male footprint.

### Enclosure panels (sketch)

Planned for an extruded box of about 100 x 40 mm outside. Front: K1 jacks,
USB-C, light pipes, CONFIG, volume knob. Back: two mini-DIN-6, DB9 male (RS232), 3.5 mm CAT jack, DC, Ethernet, WiFi SMA.
The sketch below still shows draft 3 (DB9 and one mini-DIN).

![Front and back panel sketch](../docs/images/enclosure-panels.png)

Front-panel geometry (2 mm plate, PCB front edge 1 mm behind its inside face):

| Part | Footprint | Placement | Panel hole |
|---|---|---|---|
| LEDs D4/D5 + SLP3.0-L light pipe (L = 3.81 mm) | `allstar:LED_0603_LightPipe_SLP3.0` | "PCB edge" line on Dwgs.User on the board edge (LED centre 3.41 mm in) | 3.2 mm, 3.9 mm above PCB top, centres at least 5 mm apart |
| CONFIG, 6x6 right-angle with bracket, 7 mm stem (alt. ALPS SKHHLUA010, C139764) | `SW_Tactile_SKHH_Angled` | Pin row 2.55 mm in from the edge | 4 to 4.5 mm, about 3.5 mm above PCB |

Light-pipe and switch dimensions come from seller drawings: caliper a
sample before ordering boards. The WIZ850io on 8.5 mm sockets sets the box
height (RJ45 top about 26 mm above the PCB).

## BOM summary

From [`allstar_node_bom.csv`](allstar_node_bom.csv) (line items / parts):

| Group | Lines | Parts | Who fits them |
|---|---|---|---|
| Main board, JLC Basic | 39 | 210 | JLC assembly |
| Main board, JLC Extended | 12 | 21 | JLC assembly (loading fee each) |
| Main board, other / to check | 8 | 16 | JLC assembly, confirm part first |
| Through-hole connectors, pot, headers | 13 | 15 | Hand-solder |
| DNP | 3 | 7 | Not fitted (RESET, MCLK option, divider bottoms) |

Key ICs: ESP32-S3-WROOM-1U-N16R8, 2 x PCM1808, 2 x PCM5102A, 2 x LMV358,
LM386, 2 x 74LVC1G123, MAX3232, AP63201, AMS1117-3.3, XC6206, USBLC6-2SC6. Lines
marked "check" in the BOM (PTC fuse, 10 uH inductor, ESD diode, LEDs,
volume pot, MAX3232, male DB9) need their LCSC number and fit confirmed before ordering. The
second codec pair adds about 25 mA on +3V3 and +5VA.

## Layout rules

1. **Ground:** 4-layer board, layer 2 one solid unsplit ground plane. Separate by zones, not by splitting AGND: buck and power in one corner; ESP32 and its antenna in another; audio in the middle, port 1 and port 2 analog paths kept apart. Tie converter AGND/DGND pins straight to the plane.
2. **Buck:** keep the input-cap, IC and SW loop tiny. No audio near or under L1.
3. **Return currents:** keep AMS1117, ESP32 and W5500 returns away from the op-amps, ADCs and mic bias. The LM386 returns locally at its bulk cap.
4. **Digital lines:** MCLK, BCLK and WS short, 33 ohm at the ESP end. BCLK and WS now drive four converters: route them as a short daisy chain (ESP, pair 1, pair 2) and check edges on a scope; MCLK has its own 33 ohm per pair. Keep them and SPI at least 3 mm from analog traces.
5. **Connectors:** 100 pF / 1 nF RF caps within 3 mm of the pins, each with its own via.
6. **ESP32 EPAD:** via array to the ground plane.
7. **Front panel:** see the table above.

## Simulations (`sim/`)

| Circuit | Result |
|---|---|
| COS input | Threshold about 1.1 V, 0.34 mA at 12 V |
| RX buffer | Flat 30 Hz to 1 kHz at x1, x4 and x10 (CTCSS passes) |
| Mic preamp | 29 dB, 150 Hz to 3.4 kHz |
| TX out | -0.9 dB, or -31 dB with the pad |

Not simulated: the PTT heartbeat (74LVC1G123), the LM386 and the power
path. Check them on the breadboard.

## Check before layout

1. Board space for two mini-DIN-6 (about 14 mm each), the DB9 (about 31 mm) and the 3.5 mm CAT jack (about 12 mm) on the back panel, plus DC and Ethernet; volume pot on the front. Check the male DB9 LCSC part and its drawing against the footprint.
2. Mini-DIN-6 (C77848) and 2.5 mm jack (Kinghelm KH-PJ-208B, C5123153) footprints are still `allstar:*_TBD`: measure parts or read the drawings. Confirm the KH-PJ-208B is 3-pole TRS.
3. K1 wiring and the 11 mm jack spacing on 2 or 3 real mics; check K1 plugs still seat with the 3 mm panel recess.
4. DC jack polarity (pin 1 assumed centre positive).
5. 74LVC1G123 R/C for a 470 ms pulse (470k / 1 uF).
6. Box inside and rail dimensions (PCB assumed 71.5 x 94 x 1.6 mm). Ethernet height: low-profile sockets or solder the module; measure J9 to J10 row spacing on a real module.
7. I2S1 as a slave sharing I2S0's BCLK/WS (firmware Phase 0 item). If it fails on the dev board, the fallback moves I2S1 BCLK/WS to GPIO43/44 (Ethernet INT/RST then unused, Ethernet polled): a label change on pages 3 and 14.
8. USB-only power: the AMS1117 needs about 1.1 V headroom, so use a short cable and a 5.1 V supply.
9. RESET (SW1, DNP) uses the TL3342 footprint with C318884 (5.1 mm, 4-pad): confirm fit if you fit it.
10. Run a full ERC in KiCad 10 before layout.
11. CAT port parts: confirm LCSC numbers for the 74LVC1G00/07/17 (SOT-23-5) and PESD5V0S1BL, and that the SJ1-3523N jack (same as J6) suits the back panel. Check the CI-V tip with a real Icom (bus idles between 3.3 and 5 V; ours never drives it high).

## Revision history

| Draft | Date | Main changes |
|---|---|---|
| 4.2 | 2026-12-12 | Panel speaker switch removed (Q7 AO3400A, R70, R71, PANEL_SPK_EN on GPIO38, now free): the panel speaker plays whenever the K1 speaker does. J8 is now a SHOU HAN 1.25-2P (C393945, JLCImport library) from SPK_OUT to GND. Port 1 TX pad: solder jumpers JP5/JP6 replaced by a 2x2 header J3 (1-3 = old JP5, 2-4 = old JP6). C122 (MAX3232 C2) flipped end for end. Net-checked against draft 4.1; ERC and re-plot still to do |
| 4.1 | 2026-12-10 | CAT port (page 15): 3.5 mm logic-level jack J17 added next to the DB9 for Icom CI-V and 3-wire TTL (FT-817 class, Xiegu). GPIO roles changed: 45 = CAT_TXD (MAX3232 T1IN + U18 74LVC1G07 tip driver), 46 = CAT_RXD_N (U17 74LVC1G00 NAND of ring and MAX3232 R1OUT, idles low), 41 = CAT_TIP (U19 74LVC1G17 tip read-back). Q10 RTS inverter removed; DB9 RTS held on via R104 to GND. New: U17-U19, R106-R110, C126-C128, D15/D16 PESD5V0S1BL, J17. Edited by script, net-checked; ERC and re-plot still to do |
| 4 | 2026-12-09 | Dual-port repeater controller. DB9, CTCSS detect/encode, 74HC4052 RX mux and the SA818 sheet removed. Port 1 and port 2 are both mini-DIN-6 (TX, RX, PTT, COS, GND) with a 3-pin RX pin jumper each. Second PCM1808 + PCM5102A on I2S1 for port 2 (pages 11 to 14). Each port has its own 74LVC1G123 PTT gate; PTT_HB is shared. ESP32 labels: COS1 18, COS2 17, PTT1_REQ 9, PTT1_SENSE 14, PTT2_REQ 11, PTT2_SENSE 21, I2S1 DIN 12 / DOUT 13; 41/45/46 free. Front-panel volume pot (RV1) before the LM386. RS232 CAT port (page 15): MAX3232 + DB9 male on GPIO41/46/45. Edited by script outside KiCad, net-checked; ERC and re-plot still to do |
| 3.1 | 2026-12-06 | ESP32 GPIOs moved so the codec pins match the Radio Test Box rev A (same PCM1808 + PCM5102A): BCLK 4, WS 5, DOUT 6, DIN 7, DAC_XSMT 15, MCLK 16. Moved out of the way: VIN_SENSE 8 (ADC1_CH7), PTT_SENSE 14, COS_DB9 17, COS_DIN 18, CTCSS_DET 21, PANEL_SPK_EN 38, red TX LED 39. Labels on the ESP32 sheet only; no part changes. `allstar_node.pdf` not yet re-plotted |
| 3 | 2026-12-04 | Optional SA818/DRA818 sheet. CONFIG on GPIO0 (BOOT button removed, RESET DNP). AP63201 forced-PWM buck, separate 3.3 V analog LDO, RC-filtered +5VA. LM386 always powered (AMP_EN gone). WS2812B replaced by green/red 0603 LEDs; 74HC4060 hardware time-out removed (firmware TOT, heartbeat gate stays). More RF/ESD filtering on every input, SMAJ15A PTT clamp, 100k PTT readback. 4-layer PCB. Extended parts 22 to 16. Then: KiCad 10 layout tidy, light-pipe LEDs and right-angle CONFIG switch. [Panel review](https://claude.ai/artifact/1CR3bkfxxA2MfJtzw218QM) |
| 2 | 2026-11-28 | W5500 Ethernet socket (UART and I2C headers removed, console on USB). LCSC numbers on every part. Block-diagram first page and function boxes |
| 1 | 2026-11-28 | First schematic, generated from `generator/design.py` |
