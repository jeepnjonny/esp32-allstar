# Hardware: rev A, draft 3

Schematic, BOM and simulations for the ESP32-S3 AllStar node. Licence:
CERN-OHL-S-2.0 ([`LICENSE`](LICENSE)).

> **Status:** schematic only. Net-checked, not yet breadboard-verified, no
> PCB layout yet. Work through [Check before layout](#check-before-layout)
> first.

![Block diagram, schematic page 1](../docs/images/schematic-block-diagram.png)

## Files

| Path | What |
|---|---|
| [`allstar_node.pdf`](allstar_node.pdf) | The schematic, 11 A3 pages. Page 1 is the block diagram above |
| `kicad/` | KiCad 10 project. Open `allstar_node.kicad_sch`. **This is the source of truth** |
| `kicad/allstar.kicad_sym`, `kicad/allstar.pretty/` | Project symbols and footprints (light-pipe LED footprint) |
| [`allstar_node_bom.csv`](allstar_node_bom.csv) | BOM with LCSC numbers, JLC Basic/Extended and who fits each part |
| `sim/` | ngspice front-end simulations and `sim_results.png` |
| `net_check.txt` | Netlist compared with the intended nets: 0 errors. The 8 warnings are the stacked GND/VBUS pins on the USB-C connector and the ESP32 module |
| `generator/` | The Python that produced drafts 1 to 3. The KiCad files have since been edited by hand (layout tidy, footprints), so the generator is no longer in step: edit the KiCad project instead |

## Schematic pages

| Page | Sheet | Main parts |
|---|---|---|
| 1 | Block diagram | |
| 2 | Power input and regulators | DC jack, USB-C, AP63201 buck, AMS1117 3.3 V, XC6206 3.3 V analog |
| 3 | ESP32-S3 module | WROOM-1U-N16R8, CONFIG button, status and TX LEDs |
| 4 | Audio converters | PCM1808 ADC, PCM5102A DAC |
| 5 | Radio port | DB9 (RC210), mini-DIN-6, COS/CTCSS buffers, PTT gate and heartbeat |
| 6 | Radio RX audio | 74HC4052 source select, LMV358 buffer, x1/x4/x10 gain jumper |
| 7 | Speaker mic (K1) | K1 jacks, mic bias, PTT sense, 30 dB preamp |
| 8 | Radio TX audio | DAC level, optional 30 dB pad, build-out resistors |
| 9 | Speaker amplifier | LM386 for the mic speaker and the switched panel speaker |
| 10 | Ethernet add-on | WIZ850io / USR-ES1 socket |
| 11 | Optional radio module | SA818 / DRA818, 7-pole low-pass filter, SMA |

**Reading it:** parts connect through net labels; labels with the same name
are the same wire. Arrow-shaped labels continue on the sheets listed next to
them. Each dashed box is one function, with a one-line note.

## Connectors

| Ref | Connector | Panel | Notes |
|---|---|---|---|
| J1 | USB-C | Front | 5 V sink only, no PD. Also the console and flashing port |
| J2 | DC barrel 5.5 x 2.1 mm | Back | 6 to 15 V, centre positive |
| J3 | DB9 female | Back | Arcom RC210 pinout, below |
| J4 | Mini-DIN-6 | Back | Standard radio data port, below |
| J6 | 3.5 mm jack (K1) | Front | Tip +V from radio (unused), ring mic+, sleeve mic return / PTT |
| J7 | 2.5 mm jack (K1) | Front | Tip speaker, ring NC, sleeve ground |
| J8 | JST PH 2-pin | Top | 40 mm 8 ohm panel speaker |
| J9, J10 | 2 x 1x6 sockets | Back | WIZ850io / USR-ES1 Ethernet module |
| J11 | SMA edge mount | Back | SA818 antenna (only with the module) |
| | SMA bulkhead | | WiFi antenna, u.FL pigtail from the module |
| SW2 | Right-angle 6x6 tact | Front | CONFIG / BOOT (GPIO0) |
| D4, D5 | 0603 LED + light pipe | Front | Green status (GPIO40), red TX (GPIO39) |

| DB9 pin | Signal | | Mini-DIN pin | Signal |
|---|---|---|---|---|
| 1 | CTCSS encode (open drain) | | 1 | TX audio |
| 2 | CTCSS detect in | | 2 | Ground |
| 3 | PTT out | | 3 | PTT out |
| 4 | TX audio | | 4 | RX audio, flat (9600) |
| 5 | RX audio | | 5 | RX audio, de-emphasized (1200) |
| 6, 8, 9 | Ground | | 6 | Squelch / COS in |
| 7 | COS in | | | |

COS and CTCSS inputs take 0 to 15 V logic and switch at about 1.1 V. Close
the solder jumper next to each for an open-collector radio output. Verify
the DB9 pinout and gender against a real RC210 cable before ordering.

### Enclosure panels (sketch)

Planned for an extruded box of about 100 x 40 mm outside. Front: K1 jacks,
USB-C, light pipes, CONFIG. Back: DB9, mini-DIN, DC, Ethernet, SMA.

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
| Main board, JLC Basic | 41 | 169 | JLC assembly |
| Main board, JLC Extended | 14 | 20 | JLC assembly (loading fee each) |
| Main board, other / to check | 4 | 9 | JLC assembly, confirm part first |
| Through-hole connectors, switch, module | 11 | 11 | Hand-solder |
| Optional SA818 sheet | 21 | 35 | Fit only with the module |
| DNP | 4 | 6 | Not fitted (RESET, MCLK option, bleed) |

Key ICs: ESP32-S3-WROOM-1U-N16R8, PCM1808, PCM5102A, 74HC4052, LMV358,
LM386, 74LVC1G123, AP63201, AMS1117-3.3, XC6206, USBLC6-2SC6. Lines marked
"check" in the BOM (PTC fuse, 10 uH inductor, ESD diode, 39 pF, 75 nH, SMA,
LEDs) need their LCSC number and fit confirmed before ordering.

## Layout rules

1. **Ground:** 4-layer board, layer 2 one solid unsplit ground plane. Separate by zones, not by splitting AGND: buck and power in one corner; ESP32, its antenna and the SA818 in another; audio in the middle. Tie converter AGND/DGND pins straight to the plane.
2. **Buck:** keep the input-cap, IC and SW loop tiny. No audio near or under L1.
3. **Return currents:** keep AMS1117, ESP32, W5500 and SA818 returns away from the op-amps, mux, ADC and mic bias. The LM386 returns locally at its bulk cap.
4. **Digital lines:** MCLK, BCLK and WS short, 33 ohm at the ESP end. Keep them and SPI at least 3 mm from analog traces.
5. **Connectors:** 100 pF / 1 nF RF caps within 3 mm of the pins, each with its own via. Bond the DB9 shell to the box at the rear panel.
6. **ESP32 EPAD:** via array to the ground plane.
7. **Front panel:** see the table above.
8. **SA818 RF path:** 50 ohm grounded coplanar trace with a via fence, shield can over the module and filter.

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

1. DB9 (CONNFLY DS1037-09FNAKT74, C75749) pinout and gender against a real RC210 cable, and its drawing against the footprint.
2. Mini-DIN-6 (C77848) and 2.5 mm jack (Kinghelm KH-PJ-208B, C5123153) footprints are still `allstar:*_TBD`: measure parts or read the drawings. Confirm the KH-PJ-208B is 3-pole TRS.
3. K1 wiring and the 11 mm jack spacing on 2 or 3 real mics; check K1 plugs still seat with the 3 mm panel recess.
4. DC jack polarity (pin 1 assumed centre positive).
5. 74LVC1G123 R/C for a 470 ms pulse (470k / 1 uF).
6. Box inside and rail dimensions (PCB assumed 71.5 x 94 x 1.6 mm). Ethernet height: low-profile sockets or solder the module; measure J9 to J10 row spacing on a real module.
7. SA818: out of stock at LCSC, buy from AliExpress and hand-solder. Draw `allstar:SA818_TBD` from the EasyEDA model. Check the filter on a spectrum analyser before transmitting into an antenna.
8. USB-only power: the AMS1117 needs about 1.1 V headroom, so use a short cable and a 5.1 V supply. Firmware keeps the SA818 at low power on USB.
9. RESET (SW1, DNP) uses the TL3342 footprint with C318884 (5.1 mm, 4-pad): confirm fit if you fit it.
10. Run a full ERC in KiCad 10 before layout.

## Revision history

| Draft | Date | Main changes |
|---|---|---|
| 3.1 | 2026-12-06 | ESP32 GPIOs moved so the codec pins match the Radio Test Box rev A (same PCM1808 + PCM5102A): BCLK 4, WS 5, DOUT 6, DIN 7, DAC_XSMT 15, MCLK 16. Moved out of the way: VIN_SENSE 8 (ADC1_CH7), PTT_SENSE 14, COS_DB9 17, COS_DIN 18, CTCSS_DET 21, PANEL_SPK_EN 38, red TX LED 39. Labels on the ESP32 sheet only; no part changes. `allstar_node.pdf` not yet re-plotted |
| 3 | 2026-12-04 | Optional SA818/DRA818 sheet. CONFIG on GPIO0 (BOOT button removed, RESET DNP). AP63201 forced-PWM buck, separate 3.3 V analog LDO, RC-filtered +5VA. LM386 always powered (AMP_EN gone). WS2812B replaced by green/red 0603 LEDs; 74HC4060 hardware time-out removed (firmware TOT, heartbeat gate stays). More RF/ESD filtering on every input, SMAJ15A PTT clamp, 100k PTT readback. 4-layer PCB. Extended parts 22 to 16. Then: KiCad 10 layout tidy, light-pipe LEDs and right-angle CONFIG switch. [Panel review](https://claude.ai/artifact/1CR3bkfxxA2MfJtzw218QM) |
| 2 | 2026-11-28 | W5500 Ethernet socket (UART and I2C headers removed, console on USB). LCSC numbers on every part. Block-diagram first page and function boxes |
| 1 | 2026-11-28 | First schematic, generated from `generator/design.py` |
