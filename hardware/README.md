# Hardware: rev A, release candidate 1 (RC1)

Schematic, BOM and simulations for the ESP32-S3 AllStar node. Licence:
CERN-OHL-S-2.0 ([`LICENSE`](LICENSE)).

> **Status:** first release candidate: schematic and PCB. Net-checked, ERC and
> DRC 0 errors. No PCB has been built or measured yet (the codecs
> and Ethernet run on a [breadboard](../docs/breadboard.md)). Work through
> [Check before you build](#check-before-you-build) first.

![Block diagram, schematic page 1](../docs/images/schematic-block-diagram.png)

## Files

| Path | What |
|---|---|
| [`allstar_node.pdf`](allstar_node.pdf) | The schematic plot, RC1 (15 pages) |
| `kicad/` | KiCad 10 project. Open `allstar_node.kicad_sch`. **This is the source of truth** |
| [`kicad/allstar_node.kicad_pcb`](kicad/allstar_node.kicad_pcb) | The PCB: 142 x 92 mm, 4 layers. See [Layout](#layout) |
| `kicad/allstar.kicad_sym`, `kicad/allstar.pretty/` | Project symbols and footprints for parts that KiCad's libraries don't have |
| [`allstar_node_bom.csv`](allstar_node_bom.csv) | BOM with LCSC numbers, JLC Basic/Extended and who fits each part. Built from the schematic by `tools/make_bom.py` |
| [`fcc_label_ESP32-ALLSTAR.svg`](fcc_label_ESP32-ALLSTAR.svg) | FCC compliance label for the enclosure, 70 x 30 mm (see [FCC label](#fcc-label)) |
| `kicad/jlcpcb/production_files/` | Gerbers, BOM and placement file for JLCPCB, in the format of the KiCad JLCPCB Tools plugin, from the committed board (RC1, Gerbers made with `kicad-cli`) |
| `kicad/jlcpcb_corrections.csv` | Rotation and offset rules the KiCad JLCPCB Tools plugin needs for this board. The plugin keeps its rules on the PC, not in the project, so import this file (Corrections Manager > Import) on a new PC or if a plugin update loses them. The `^1_25-2P$` rule moves J11 by 0.375 mm: the plugin exports the middle of all pads, JLCPCB places from the footprint origin |
| `sim/` | ngspice front-end simulations and `sim_results.png` |
| [`solder_fixture/`](solder_fixture/README.md) | 3D-printed cradle that holds the board upside down for the hand-soldered through-hole parts |
| [`enclosure/`](enclosure/README.md) | 3D-printed case and rack ears |
| `tools/` | `make_bom.py`: rebuilds the BOM from the schematic. `netlist.py`: prints the nets without KiCad, to compare two versions. `dump_parts.py`, `geom.py`: list the parts, or the wires and labels, of a sheet. `make_3d_models.py`, `set_3d_models.py`: 3D models for the case renders |

## Schematic pages

| Page | Sheet | Main parts |
|---|---|---|
| 1 | Block diagram | |
| 2 | Power input and regulators | DC jack (8 to 15 V) with ferrite bead FB12, USB-C, AP63200 buck with snubber pads, AMS1117 3.3 V, XC6206 3.3 V analog, Q1 gate clamp |
| 3 | ESP32-S3 module | WROOM-1-N16R8 (PCB antenna), CONFIG button, status and TX LEDs, 22 ohm I2S and 33 ohm Ethernet SPI series resistors |
| 4 | Audio converters 1 | PCM1808 ADC, PCM5100A DAC: port 1 and speaker-mic, I2S0 master |
| 5 | Radio port 1 | Mini-DIN-6 with a ferrite bead and 100 pF on each line, COS buffer, PTT gate, heartbeat and PTT series resistor |
| 6 | Port 1 RX audio | 3-pin RX pin jumper (mini-DIN pin 4 or 5), LMV358 buffer, x1/x4/x10 gain jumper |
| 7 | Speaker mic (K1) | K1 jacks, mic bias, PTT sense, 30 dB preamp |
| 8 | Port 1 TX audio | DAC level, optional 30 dB pad, build-out resistors |
| 9 | Speaker amplifier | Volume pot, LM386 for the mic speaker and the panel speaker; Q6, R100 and R101 switch the panel speaker return from PANEL_SPK_EN (GPIO38) |
| 10 | Ethernet add-on | WIZ850io / USR-ES1 socket, 33 ohm in series on MISO |
| 11 | Radio port 2 | Same circuit as page 5 (PTT_HB shared) |
| 12 | Port 2 RX audio | Same circuit as page 6; spare op-amp tied off |
| 13 | Port 2 TX audio | Same circuit as page 8 |
| 14 | Audio converters 2 | Second PCM1808 + PCM5100A on I2S1 (slave, shares MCLK/BCLK/WS/XSMT); right channels unused |
| 15 | CAT port | 3.5 mm logic-level jack (CI-V and 3-wire TTL) with a ferrite bead and 100 pF on tip and ring, strap pull-downs. RS232 radios use an external adapter cable |

**Reading it:** parts connect through net labels; labels with the same name
are the same wire. Arrow-shaped labels continue on the sheets listed next to
them. Each dashed box is one function, with a one-line note.

## Connectors

| Ref | Connector | Panel | Notes |
|---|---|---|---|
| J1 | USB-C | Front | 5 V sink (5.1k on CC), no PD. A valid power source: no DC needed, 500 mA host limit. Also the console and flashing port |
| J2 | DC barrel 5.5 x 2.1 mm | Back | 8 to 15 V, centre positive |
| J3 | Dual stacked mini-DIN-6 (Kycon KMDGX-6SG/P-S4N) | Back | Port 1 (repeater or hotspot radio, top green socket) and port 2 (link or hotspot radio, bottom purple socket), same pinout below |
| J4, J6 | 1x3 header + shunt | Inside | RX gain per port (x1 / x4 / x10): J4 = port 1, J6 = port 2 |
| J5, J7 | 1x3 header + shunt | Inside | RX pin per port: J5 = port 1, J7 = port 2. 1-2 = mini-DIN pin 4 (9600), 2-3 = pin 5 (1200) |
| RV1 | 9 mm pot, horizontal | Front | Speaker volume (both speakers) |
| J8 | 3.5 mm TRS jack (CUI SJ1-3523N, same part as the K1 mic jack) | Back | Logic-level CAT: tip = data to radio and Icom CI-V bus, ring = data from radio, sleeve = ground (Digirig / Xiegu G90 pinout). Mono cord to an Icom REMOTE jack; stereo cord to a G90; mini-DIN-8 to TRS cable for FT-817/857/897 |
| J10 | K1 jack pair: 3.5 mm + 2.5 mm, combined footprint | Front | Unit 1 (3.5 mm): tip +V from radio (unused), ring mic+, sleeve mic return / PTT. Unit 2 (2.5 mm): tip speaker, ring NC, sleeve ground |
| J11 | 1.25 mm PicoBlade-style 2-pin, vertical SMD (SHOU HAN 1.25-2P, LCSC C393945) | Top | 8 ohm panel speaker. Q6 switches the return from PANEL_SPK_EN (GPIO38). Mates with a 1.25 mm 2-pin plug, as on the Radio Test Box |
| J12, J13 | 2 x 1x6 sockets | Back | WIZ850io / USR-ES1 Ethernet module |
| SW2 | Right-angle 6x6 tact | Back | CONFIG / BOOT (GPIO0) |
| SW3, SW4 | DPDT slide switch (MST22D18G2 125) | Inside | One per TX port: full level or 30 dB pad |
| D5, D6 | 0805 red (C84256) and green (C2297) top-view LEDs, JLC Basic | Front | TX (D5, red, GPIO39) and status (D6, green, GPIO40). Footprint `allstar:LED_0805_LightPipe_SLP3.0_RightAngle` carries the press-fit holes for an SLP3.0-150F right-angle 3 mm light pipe (hand-fitted); light exits toward the footprint's +Y. |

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

The CAT port (page 15) is one 3.5 mm logic-level jack on three GPIOs, with
three AO3400A MOSFETs (JLC Basic) in place of the earlier 74LVC1G gates.
GPIO45 (CAT_TXD) drives the gate of Q9, an open-drain driver on the tip
(4.7k pull-up to 3.3 V, 100 ohm series), so the tip works as an Icom CI-V
bus member and as a 3.3 V TTL output. GPIO41 (CAT_TIP) reads the tip back
through Q8 (1k gate resistor, 10k drain pull-up): CI-V data and our own
echo. GPIO46 (CAT_RXD_N) is the drain of Q7 (10k pull-up), whose gate takes
the ring through 4.7k with a 100k pull-up. All three invert, so firmware
inverts UART TX and RX. The gates take 5 V logic and survive RS232 levels
(AO3400A Vgs max 12 V). Strapping: GPIO45 has a 10k pull-down, so Q9 is off
and the tip released at reset; GPIO46 is held low by Q7 while the ring
idles high (nothing plugged in, or a radio at idle). RS232 radios use an
external 3.3 V TTL-to-RS232 adapter cable (the DB9 and MAX3232 were removed
in draft 4.5). Each contact goes to its ESD diode (tip D12, ring D11), then
through a ferrite bead with 100 pF to GND on the board side (tip FB13 and
C127, ring FB14 and C128). Settings > Serial > Detect radio finds the wiring, speed and
model.

## FCC label

`fcc_label_ESP32-ALLSTAR.svg` is the permanent label for the outside of the
case, sold in the US only. Print it 70 x 30 mm on a durable label. The text
is black on white and the smallest line is 1.7 mm high (about 4.8 pt), above
the 4 pt minimum. The U5 module has single modular approval, FCC ID
2AC7Z-ESPS3WROOM1, so the label says "Contains Transmitter Module FCC ID:
2AC7Z-ESPS3WROOM1" and the outside label is needed because the module is
inside the case. The rest of the label is the Part 15.19 two-condition
statement.

Place it on the flat area of the lid, clear of the vent slots and the lid
screws: case X 52 to 122 mm, Y 66 to 96 mm (case X = 151 - PCB x). The lid
vent slots are at X 123.5 to 141.5, Y 34.8 to 68.8 and X 47.9 to 56.7,
Y 10.8 to 28.8; the lid screws sit at the corners. Do not cover the vent
slots or the antenna area at the left edge (case X about 9, Y 21 to 70).

**Do not put the label on units for sale until the finished unit passes its
Class B emissions tests.** The label states that the device complies. The
module's approval covers only the WiFi radio; the rest of the unit needs a
Supplier's Declaration of Conformity (SDoC) backed by test records.

The matching manual text is the FCC page (page 3) of the printable quick start
(`docs/quick-start-radio-less.html`). Ship it with every unit. It is set to a
pre-production, not-for-sale notice for now. After the tests pass, change
`fcc-pretest` to `fcc-released` on the `<body>` tag and remake the PDF. That
shows the two-condition statement, the SDoC responsible party and the Part
15.105(b) Class B statement. Canada (ISED) lines are left out
because the node is sold in the US only. If US-only sales change, add
`Contains IC: 21098-ESPS3WROOM1` to the label and the two-language ISED
statement to the guide.

## Test points

17 test points (TP1 to TP14, TP16 to TP18; TP1 and TP14 are GND), 2 mm round pads
(`TestPoint:TestPoint_Pad_D2.0mm`), net name on the front silkscreen:

| Rails | Signals |
|---|---|
| GND, VIN_DC (DC input), +5V, +3V3, +3.3VA, +5VA, VBUS | ESP_EN, BOOT_BTN, COS1, COS2, PTT1_REQ, PTT2_REQ, SPK_OUT, PANEL_SPK_EN, MIC_AMP_OUT |

They form a block in the middle of the board, in cells 9.4 x 4.5 mm.

## Panels

The case, its cutouts and the connector depths are in
[`enclosure/README.md`](enclosure/README.md). There is no antenna connector:
the WiFi antenna is on the ESP32 module, at the left edge of the board. The
panel speaker header (J11) sits behind the volume pot.

## BOM summary

From [`allstar_node_bom.csv`](allstar_node_bom.csv) (line items / parts):

| Group | Lines | Parts | Who fits them |
|---|---|---|---|
| JLC Basic | 48 | 258 | JLC assembly |
| JLC Extended (Preferred) | 4 | 9 | JLC assembly (no loading fee on Economic assembly, check the quote) |
| JLC Extended | 14 | 20 | JLC assembly (loading fee each). Includes U5 and J11 |
| Solder jumpers JP1 to JP3 | 1 | 3 | No part |
| Through-hole connectors, pot, headers, CONFIG switch | 12 | 14 | Hand-solder |
| Test points | 1 | 17 | PCB pad only, no part |
| DNP | 4 | 8 | Not fitted (MCLK option, divider bottoms, buck snubber) |

Key ICs: ESP32-S3-WROOM-1-N16R8, 2 x PCM1808, 2 x PCM5100A, 2 x LMV358,
LM386, 2 x 74LVC1G123, AP63200, AMS1117-3.3, XC6206, USBLC6-2SC6. All
surface-mount parts are on the top side. JLCPCB fits them, the ESP32 module
(U5) and the speaker header (J11) included. The through-hole parts are
hand-soldered; the [solder fixture](solder_fixture/README.md) holds them.

## Layout

1. **Stack-up:** 4-layer board, 1.6 mm. Layer 2 (In1.Cu) is one solid unsplit GND plane. Layer 3 (In2.Cu) is one unsplit +3V3 pour, so B.Cu tracks no longer cross seams between pours; +5V, +5VA and +3.3VA run as tracks on F.Cu and B.Cu. Both inner layers are set as power layers, so signals route on F.Cu and B.Cu only and the planes stay whole. Separate by zones, not by splitting AGND: buck and power in one corner; ESP32 and its antenna in another; audio in the middle, port 1 and port 2 analog paths kept apart. Tie converter AGND/DGND pins straight to the plane.
2. **Buck:** keep the input-cap, IC and SW loop tiny. No audio near or under L1.
3. **Return currents:** keep AMS1117, ESP32 and W5500 returns away from the op-amps, ADCs and mic bias. The LM386 returns locally at its bulk cap.
4. **Digital lines:** 22 ohm in series at the ESP end on BCLK, WS, DIN, DOUT and the I2S1 pair (R10 to R15); MCLK has its own 33 ohm per pair (R20, R51) and Ethernet SPI SCLK, MOSI and CS have 33 ohm each (R110 to R112), all at the ESP32 pins, so the long track is on the far side of the resistor. MISO is driven by the module, so its 33 ohm (R113) sits at J13 pin 6. The firmware also lowers the ESP32 pin drive on these lines (menuconfig *AllStar node: radio emissions*). BCLK and WS drive four converters: route them as a short daisy chain (ESP, pair 1, pair 2) and check edges on a scope. Keep them and SPI at least 3 mm from analog traces.
5. **Connectors:** 100 pF / 1 nF RF caps close to the pins, each with its own via. Each radio port line goes J3 pin, ferrite bead (FB2 to FB11, 600 ohm at 100 MHz), 100 pF cap, then the board: do not run a track from the board side to the J3 side of the bead. FB12 does the same for the DC input, after F2 and D2 and before D3, with C124 (100 nF) on its jack side. The CAT jack goes J8 pin, ESD diode, bead (FB13 tip, FB14 ring), 100 pF cap, then the board. The speaker-mic jack does the same on its mic (FB15) and sleeve (FB16) lines, with C101 and C100.
6. **ESP32 EPAD:** via array to the ground plane.
7. **Board rules:** set for the JLCPCB 4-layer process: minimum track 0.2 mm, minimum clearance 0.127 mm, minimum via 0.45 mm with 0.1 mm annular ring, minimum drill 0.2 mm, 0.3 mm copper to edge.
8. **Ground fill:** GND zones on F.Cu and B.Cu over the whole board except the antenna area, stitched to L2 about every 6.5 mm and along the edges. After any reroute, refill the zones and put back GND vias beside clock vias and cap pads. Keep vias off part pads.
9. **Antenna:** keep the 7.5 x 48 mm rule area at the left edge free of copper, tracks and vias on all four layers. U5 sits over it; its pads start outside it.

### Net classes

Set in `kicad/allstar_node.kicad_pro` (Board Setup > Net Classes). Track widths and clearances stay above the board's JLC 4-layer minimums.

| Class | Track | Clearance | Via | Nets |
|---|---|---|---|---|
| Default | 0.2 mm | 0.15 mm | 0.6 / 0.3 mm | digital, clocks, control, GND (88 nets) |
| POWER | 0.6 mm | 0.2 mm | 0.8 / 0.4 mm | VIN_DC, DC_RAW, DC_F, DC_FB, BUCK_OUT, BUCK_SW, +5V |
| POWER_LT | 0.3 mm | 0.15 mm | 0.8 / 0.4 mm | VBUS, VBUS_F, +3V3, +5VA, +3.3VA |
| SPEAKER | 0.4 mm | 0.2 mm | 0.6 / 0.3 mm | SPK_OUT, AMP_OUT, SPK_RET, K1_SPK |
| ANALOG | 0.25 mm | 0.2 mm | 0.6 / 0.3 mm | 74 audio nets: ADC and DAC signals and references, mic preamp, RX and TX audio, volume pot, TX_B, PCM1808/PCM5100A cap and LDO nets |
| USB | 0.25 mm | 0.2 mm | 0.6 / 0.3 mm | USB_DP, USB_DN, USB_DP_C, USB_DN_C (diff pair 0.25 mm wide, 0.2 mm gap) |

POWER_LT is 0.3 mm wide with 0.15 mm clearance: the +3V3 pads of the 0.5 mm pitch VSSOP-8 parts U8 and U12 are 0.35 mm wide and 0.15 mm apart, next to pin 7. ANALOG keeps 0.2 mm clearance: the existing hand tracks near J3 are at 0.2 mm.

### Routing

Freerouting 2.6 made the first pass; later changes were drawn by hand or by
script. DRC: 0 errors, 0 unconnected, 0 parity issues. To reroute:

1. Export a Specctra DSN from the KiCad PCB Editor with the project open.
   Check that it lists all six net classes and both via padstacks. Without
   them every track routes at the Default width.
2. `freerouting -de allstar.dsn -do allstar.ses --router.autorouter.max_passes=30 --router.max_threads=8 --router.autorouter.priority_net_classes=POWER,POWER_LT,ANALOG,SPEAKER,USB --router.automatic_neckdown=false --router.scoring.via_costs=80 --router.scoring.plane_via_costs=5`
3. Import the session, refill the zones and run DRC. Then check for vias in
   part pads, which DRC does not flag, and put back the GND vias of rule 8. A
   full reroute removes them.

### Emissions

Drafts 4.14 to RC1 lower known risks before the emissions test. Nothing has
been measured.

- MCLK runs 4.3 mm from U5 to R20 and R51, then 45 and 54 mm to the converter
  pairs. The Ethernet SPI resistors R110 and R111 are 2.4 mm from U5.
- Every radio port, CAT and speaker-mic line has a ferrite bead and 100 pF at
  its jack. The DC input has a bead (FB12) with C124 on its jack side. VBUS has
  C123 and C126 at J1.
- No clock track crosses a seam between pours. C129 and C130 (100 nF, +3V3 to
  GND) carry the return current where the SPI clock and MCLK change planes.
- Buck: R115 (0 ohm) is in series with the bootstrap cap C15. If SW rings on
  the bench, a few ohms there slow its rising edge. R114 and C125 are unfitted
  snubber pads: start with 10 ohm and 470 pF.
- +3.3VA passes 3.1 mm from unfiltered J3 pins 5 and 6, on B.Cu under the port
  beads, with L2 and L3 between.

### Known weak spots

From the review of the 4.9 route. The distances may have changed since; the
points still apply unless a later draft fixed them.

- **Mic sense lines beside digital lines:** KMIC_PTT_SENSE beside USB_DN and
  I2S_BCLK, KMIC_MIC_SENSE beside CAT_TIP, about 0.4 mm apart. They are filtered
  DC lines, so they should still work.
- **USB pair:** about 115 mm, only partly coupled. Fine for full speed
  (12 Mbps).
- **Decoupling:** some cap pads reach their plane through 2 to 5 mm of track.
- **+5V, +5VA and +3.3VA** are fed by tracks, not planes. The DC drop is small.

## Simulations (`sim/`)

| Circuit | File | Result |
|---|---|---|
| COS input | `cos_input.cir` | Threshold about 1.1 V, 0.34 mA at 12 V |
| RX buffer | `rx_buffer.cir` | Flat 30 Hz to 10 kHz within 0.4 dB at x1, x4 and x10 (CTCSS and 9600 baud data pass) |
| Mic preamp | `mic_preamp.cir` | 29 dB, 150 Hz to 3.4 kHz |
| TX out | `tx_out.cir` | -0.9 dB, or -31 dB with the pad |

To run them again, in `hardware/sim`: `ngspice -b <file>` for each file, then
`python plot_results.py`. The raw `.txt` output is not kept in the repo.

Not simulated: the PTT heartbeat (74LVC1G123), the LM386 and the power
path. Check them on the first board.

## Check before you build

1. K1 plugs: try 2 or 3 real mics. Check the wiring, the 11.5 mm jack spacing, and that the plugs seat with the 3 mm panel recess.
2. DC jack polarity: pin 1 is assumed centre positive.
3. PTT gate: 74LVC1G123 R/C for a 470 ms pulse (470k / 1 uF).
4. Ethernet: measure a real module. J12 and J13 are 20.32 mm apart with pin 1 (GND) toward the back edge, so the RJ45 faces the back panel (WIZnet drawing: pin 1 is 9.1 mm behind the jack face).
5. I2S1 as a slave sharing I2S0's BCLK/WS. If it fails, the fallback moves I2S1 BCLK/WS to GPIO43/44 (Ethernet INT/RST then unused, Ethernet polled): a label change on pages 3 and 14.
6. USB-only power: the node draws about 400 mA without the speaker, inside the 500 mA USB default, and the AMS1117 has about 1.3 V of headroom at 4.75 V. Limit the speaker volume on USB. Confirm that the inrush does not trip the host port.
7. CAT port: check the CI-V tip with a real Icom (the bus idles between 3.3 and 5 V; ours never drives it high).
8. WiFi: keep 15 mm clear around the antenna inside the box, and test throughput in the real box.
9. Light pipes, CONFIG switch and speaker plug: their dimensions come from seller drawings, so check a sample.

## Revision history

| Draft | Date | Main changes |
|---|---|---|
| RC1 | 2026-12-28 | First release candidate. +3.3VA rerouted near J3, silkscreen texts. After RC1, order files only: U5 and J11 added to the JLC BOM and placement file. 2026-12-29: C46 and C79 (RX gain feedback) from 1 nF to 100 pF, so 9600 baud data stays flat at x4 and x10; the Gerbers did not change |
| 4.16 | 2026-12-28 | Third emissions pass. L3 is one +3V3 pour. Beads FB15 and FB16 on the speaker-mic lines, C129 and C130 beside the clock resistors |
| 4.15 | 2026-12-28 | Second emissions pass. R113 on ETH_MISO, beads and 100 pF on the CAT jack, VBUS and DC input caps, buck bootstrap resistor and unfitted snubber |
| 4.14 | 2026-12-28 | First emissions pass. Series resistors R110 to R112 on Ethernet SPI, MCLK resistors moved to the ESP32, beads on the radio ports and DC input, GND fill on the outer layers |
| 4.13 | 2026-12-23 | Parts out of stock at JLC replaced: AP63201WU by AP63200WU, PCM5102A by PCM5100A (100 dB instead of 112 dB). Placement rotations corrected. SW2 (CONFIG) moved to the back edge |
| 4.12 | 2026-12-23 | DAC filters routed, TP14 added, fewer extended parts, first JLCPCB files. J3 is the Kycon KMDGX-6SG/P-S4N |
| 4.11 | 2026-12-23 | RC filter on each used DAC output (470 ohm, 2.2 nF, 154 kHz). 1.0 mm plated hole in the U5 ground pad |
| 4.10 | 2026-12-23 | Reversed diodes and C117 turned round, J8 tip and ring pads corrected, J12/J13 turned so the RJ45 faces the back, own GND via for each RF cap at J3 |
| 4.9 | 2026-12-22 | L2 is the solid GND plane, L3 holds power. Rerouted |
| 4.8 | 2026-12-21 | Net classes set. First routing pass |
| 4.7 | 2026-12-21 | CAT jack changed to the CUI SJ1-3523N, same as the K1 mic jack |
| 4.6 | 2026-12-16 | JLC Basic parts, all SMD on the top side. CAT gates replaced by AO3400A inverters (firmware inverts the UART). 0805 LEDs under SLP3.0 light pipes |
| 4.5 | 2026-12-16 | DB9 and MAX3232 removed: RS232 radios use an external adapter. Board rules set for JLCPCB 4-layer |
| 4.4 | 2026-12-16 | Review fixes: U3 fed from +5V, one ESD part, volume pot direction |
| 4.3 | 2026-12-15 | VIN_SENSE divider 100k/12k, Q1 gate clamp, PTT and I2S series resistors, DC input 8 to 15 V. Panel speaker switch back on GPIO38 (Q6) |
| 4.2 | 2026-12-12 | Panel speaker switch removed (back in 4.3). Speaker header is the SHOU HAN 1.25-2P |
| 4.1 | 2026-12-10 | 3.5 mm logic-level CAT jack added |
| 4 | 2026-12-09 | Dual-port repeater controller: two mini-DIN-6 ports, second codec pair on I2S1, a PTT gate per port, volume pot, CAT port |
| 3.1 | 2026-12-06 | ESP32 GPIOs moved so the codec pins match the Radio Test Box rev A |
| 3 | 2026-12-04 | CONFIG on GPIO0, separate analog 3.3 V, plain LEDs, hardware time-out removed, 4-layer PCB. [Panel review](https://claude.ai/artifact/1CR3bkfxxA2MfJtzw218QM) |
| 2 | 2026-11-28 | W5500 Ethernet socket, block-diagram page, LCSC part numbers |
| 1 | 2026-11-28 | First schematic |

Older drafts, their net checks and the scripts that made them are in the git
history, up to commit `02af2b4`.
