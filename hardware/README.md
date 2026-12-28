# Hardware: rev A, release candidate 1 (RC1)

Schematic, BOM and simulations for the ESP32-S3 AllStar node. Licence:
CERN-OHL-S-2.0 ([`LICENSE`](LICENSE)).

> **Status:** first release candidate: schematic and PCB. Net-checked and ERC clean (0 errors),
> not yet breadboard-verified.
> The PCB is 142 x 92 mm, 4 layers: L2 (In1.Cu) is the solid GND plane and
> L3 (In2.Cu) is one +3V3 pour (+5V, +5VA and +3.3VA are tracks). Net classes are
> set and the board has an autorouted pass (Freerouting 2.6) with a routing
> review (see [Routing](#routing)); it still needs a check by eye in KiCad.
> Work through
> [Check before layout](#check-before-layout) first. Drafts 4 to 4.3 (two radio ports, CAT port, review fixes) were edited outside KiCad: open it in
> KiCad 10 and tidy the new sheets. `allstar_node.pdf` is re-plotted at RC1;
> the block-diagram image still shows draft 3.

![Block diagram, schematic page 1](../docs/images/schematic-block-diagram.png)

## Files

| Path | What |
|---|---|
| [`allstar_node.pdf`](allstar_node.pdf) | The schematic plot, RC1 (15 pages) |
| `kicad/` | KiCad 10 project. Open `allstar_node.kicad_sch`. **This is the source of truth** |
| [`kicad/allstar_node.kicad_pcb`](kicad/allstar_node.kicad_pcb) | First PCB: 142 x 92 mm outline for a 150 x 100 mm box, 4 layers, front and back panel parts, the ESP32 module, WIZ850io sockets, the antenna keep-out and test points placed. L2 (In1.Cu) solid GND plane and L3 (In2.Cu) +3V3 pour; +5V, +5VA, +3.3VA and signals on F.Cu and B.Cu only, with stitched GND fill around them. Autorouted pass (Freerouting 2.6) on this stack-up, reviewed; open items in [Routing](#routing). `tools/make_pcb.py` built the outline and parts; later edits are in the KiCad project |
| `kicad/allstar.kicad_sym`, `kicad/allstar.pretty/` | Project symbols and footprints (light-pipe LED, plus placeholder mini-DIN-6 and 2.5 mm jack footprints) |
| [`allstar_node_bom.csv`](allstar_node_bom.csv) | BOM with LCSC numbers, JLC Basic/Extended and who fits each part. Built from the schematic by `tools/make_bom.py` |
| [`fcc_label_ESP32-ALLSTAR.svg`](fcc_label_ESP32-ALLSTAR.svg) | FCC compliance label for the enclosure, 70 x 30 mm (see [FCC label](#fcc-label)) |
| `kicad/jlcpcb/production_files/` | Gerbers, BOM and placement file for JLCPCB, in the format of the KiCad JLCPCB Tools plugin, from the committed board (RC1, Gerbers made with `kicad-cli`) |
| `kicad/jlcpcb_corrections.csv` | Rotation and offset rules the KiCad JLCPCB Tools plugin needs for this board. The plugin keeps its rules on the PC, not in the project, so import this file (Corrections Manager > Import) on a new PC or if a plugin update loses them. The `^1_25-2P$` rule moves J11 by 0.375 mm: the plugin exports the middle of all pads, JLCPCB places from the footprint origin |
| `sim/` | ngspice front-end simulations and `sim_results.png` |
| [`solder_fixture/`](solder_fixture/README.md) | 3D-printed cradle that holds the board upside down for the hand-soldered through-hole parts |
| `net_check.txt` | Draft 4 net check: every draft 3 connection that should survive is unchanged, plus the intended new nets |
| `tools/` | `netlist.py`: net check without KiCad. `add_testpoints.py`: adds the test point symbols to the schematic. `make_pcb.py`: builds the PCB outline, panel connectors and test points from the schematic (run it with KiCad's Python). `make_bom.py`: rebuilds the BOM from the schematic. `apply_fixes.py`: the review fixes of draft 4.3 |
| `generator/` | The Python that produced drafts 1 to 3. The KiCad files have since been edited by hand (layout tidy, footprints), so the generator is no longer in step: edit the KiCad project instead |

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
(`docs/quick-start-radio-less.html`) and the FCC section of the `.md`. Ship it
with every unit. It is set to a pre-production, not-for-sale notice for now.
After the tests pass, change `fcc-pretest` to `fcc-released` on the `<body>`
tag, remake the PDF, and uncomment the held text in the `.md`. That shows the
two-condition statement, the SDoC responsible party and the Part 15.105(b)
Class B statement. Canada (ISED) lines are left out
because the node is sold in the US only. If US-only sales change, add
`Contains IC: 21098-ESPS3WROOM1` to the label and the two-language ISED
statement to the guide.

## Test points

17 test points (TP1 to TP14, TP16 to TP18; TP1 and TP14 are GND), 2 mm round pads
(`TestPoint:TestPoint_Pad_D2.0mm`), net name on the front silkscreen:

| Rails | Signals |
|---|---|
| GND, VIN_DC (DC input), +5V, +3V3, +3.3VA, +5VA, VBUS | ESP_EN, BOOT_BTN, COS1, COS2, PTT1_REQ, PTT2_REQ, SPK_OUT, PANEL_SPK_EN, MIC_AMP_OUT |

The I2S test points (TP10 to TP13) were removed. The list is `TP_NETS` in
`tools/add_testpoints.py`. Add or remove a net name there, run the script,
then run `tools/make_pcb.py`. The symbols sit in a column at the right of each
sheet, wired to a label with the net name (power symbols for the rails).

On the board they form a 7 x 3 block in the middle (x 40 to 96, y 40 to 49),
cells 9.4 x 4.5 mm, text 0.8 mm high. Move each one next to the part it belongs
to when you route.

### Enclosure panels (sketch)

Planned for an extruded box 150 x 100 mm outside (confirm by measuring the box
when it arrives). Front: USB-C, K1 jacks, light pipes, volume knob. Back:
DC barrel jack, two mini-DIN-6, CONFIG, 3.5 mm CAT jack, and the
WIZ850io RJ45 at the right end. The panel speaker JST (J11) sits behind the pot.
There is no SMA: the WiFi antenna is internal, so a copper keep-out zone (7.5 x
48 mm, all layers) sits at the left edge. The board size and the panel rows are
set in `tools/make_pcb.py`.
The sketch below still shows draft 3 (DB9 and one mini-DIN).

![Front and back panel sketch](../docs/images/enclosure-panels.png)

Front-panel geometry (2 mm plate, PCB front edge 1 mm behind its inside face):

| Part | Footprint | Placement | Panel hole |
|---|---|---|---|
| LEDs D5/D6, 0805 top view (JLC Basic) under SLP3.0-150F light pipes | `allstar:LED_0805_LightPipe_SLP3.0_RightAngle` | +Y toward the front edge; pipe face 5.41 mm in front of the LED centre (L = 3.81) | Pick the pipe length L so the 3 mm lens reaches through the panel; pipe dimensions are from the vendor drawing, check a sample |
| CONFIG, 6x6 right-angle with bracket, 7 mm stem (alt. ALPS SKHHLUA010, C139764) | `SW_Tactile_SKHH_Angled` | Pin row 2.55 mm in from the edge | 4 to 4.5 mm, about 3.5 mm above PCB |

LED and switch dimensions come from seller drawings: caliper a
sample before ordering boards. The WIZ850io on 8.5 mm sockets sets the box
height (RJ45 top about 26 mm above the PCB).

## BOM summary

From [`allstar_node_bom.csv`](allstar_node_bom.csv) (line items / parts):

| Group | Lines | Parts | Who fits them |
|---|---|---|---|
| Main board, JLC Basic | 48 | 258 | JLC assembly |
| Main board, JLC Extended (Preferred) | 4 | 9 | JLC assembly (no loading fee on Economic assembly, check the quote) |
| Main board, JLC Extended | 12 | 18 | JLC assembly (loading fee each) |
| Solder jumpers JP1 to JP3 | 1 | 3 | No part |
| Through-hole connectors, pot, headers, ESP32 module | 14 | 16 | Hand-solder |
| Test points | 1 | 17 | PCB pad only, no part |
| DNP | 4 | 8 | Not fitted (MCLK option, divider bottoms, buck snubber) |

Key ICs: ESP32-S3-WROOM-1-N16R8, 2 x PCM1808, 2 x PCM5100A, 2 x LMV358,
LM386, 2 x 74LVC1G123, AP63200, AMS1117-3.3, XC6206, USBLC6-2SC6. The
ESP32 module and all through-hole parts are hand-soldered. Lines
marked "check" in the BOM (PTC fuse, 10 uH inductor, ESD diode, LEDs,
volume pot, 10 V zener, 12k resistor) need their LCSC
number and fit confirmed before ordering. The
second codec pair adds about 25 mA on +3V3 and +5VA.

## Layout rules

1. **Stack-up:** 4-layer board, 1.6 mm. Layer 2 (In1.Cu) is one solid unsplit GND plane. Layer 3 (In2.Cu) is one unsplit +3V3 pour since 4.16, so B.Cu tracks no longer cross seams between pours; +5V, +5VA and +3.3VA run as tracks on F.Cu and B.Cu. Both inner layers are set as power layers, so signals route on F.Cu and B.Cu only and the planes stay whole. Separate by zones, not by splitting AGND: buck and power in one corner; ESP32 and its antenna in another; audio in the middle, port 1 and port 2 analog paths kept apart. Tie converter AGND/DGND pins straight to the plane.
2. **Buck:** keep the input-cap, IC and SW loop tiny. No audio near or under L1.
3. **Return currents:** keep AMS1117, ESP32 and W5500 returns away from the op-amps, ADCs and mic bias. The LM386 returns locally at its bulk cap.
4. **Digital lines:** 22 ohm in series at the ESP end on BCLK, WS, DIN, DOUT and the I2S1 pair (R10 to R15); MCLK has its own 33 ohm per pair (R20, R51) and Ethernet SPI SCLK, MOSI and CS have 33 ohm each (R110 to R112), all at the ESP32 pins, so the long track is on the far side of the resistor. MISO is driven by the module, so its 33 ohm (R113) sits at J13 pin 6. The firmware also lowers the ESP32 pin drive on these lines (menuconfig *AllStar node: radio emissions*). BCLK and WS drive four converters: route them as a short daisy chain (ESP, pair 1, pair 2) and check edges on a scope. Keep them and SPI at least 3 mm from analog traces.
5. **Connectors:** 100 pF / 1 nF RF caps close to the pins, each with its own via. Each radio port line goes J3 pin, ferrite bead (FB2 to FB11, 600 ohm at 100 MHz), 100 pF cap, then the board: do not run a track from the board side to the J3 side of the bead. FB12 does the same for the DC input, after F2 and D2 and before D3, with C124 (100 nF) on its jack side. The CAT jack goes J8 pin, ESD diode, bead (FB13 tip, FB14 ring), 100 pF cap, then the board. The speaker-mic jack does the same on its mic (FB15) and sleeve (FB16) lines, with C101 and C100.
6. **ESP32 EPAD:** via array to the ground plane.
7. **Front panel:** see the table above. Board rules are set for the JLCPCB 4-layer process: minimum track 0.2 mm, minimum clearance 0.127 mm, minimum via 0.45 mm with 0.1 mm annular ring, minimum drill 0.2 mm, 0.3 mm copper to edge.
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

The routing uses Freerouting 2.6.0 through Specctra DSN/SES files:

1. Export: KiCad PCB Editor > File > Export > Specctra DSN (or `pcbnew.ExportSpecctraDSN`). In1.Cu and In2.Cu are power layers in the DSN and are not routable, so only F.Cu (horizontal) and B.Cu (vertical) carry tracks. The zone outlines are exported as planes: GND on In1.Cu, and +5V, +5VA, +3V3 and +3.3VA on In2.Cu. Keep zones of different nets apart or Freerouting rejects the plane set. Load the board with its project file (`allstar.kicad_pro`) in a fresh process and check the DSN lists all six net classes (kicad_default, POWER, POWER_LT, ANALOG, USB, SPEAKER) and both via padstacks; without them every track routes at the Default width.
2. Route: `freerouting -de allstar.dsn -do allstar.ses --router.autorouter.max_passes=30 --router.max_threads=8 --router.autorouter.priority_net_classes=POWER,POWER_LT,ANALOG,SPEAKER,USB --router.automatic_neckdown=false --router.scoring.via_costs=80 --router.scoring.plane_via_costs=5`
3. Import: KiCad PCB Editor > File > Import > Specctra Session (or `pcbnew.ImportSpecctraSES`), then refill the zones and run DRC.

The fanout pass puts a via beside each SMD pad that needs one; the router keeps vias off pads. POWER, POWER_LT, ANALOG, SPEAKER and USB are priority classes and are routed first. Automatic neckdown is off, so tracks stay at the class width.

Result after the inner-layer swap (4.9): 0 unrouted connections, 1511 routed track segments on F.Cu and B.Cu (plus the 35 hand tracks near J3), 250 vias (203 x 0.6 / 0.3 mm and 47 x 0.8 / 0.4 mm, none touching a pad), no DRC errors from the routing. The L2 GND plane and the four L3 power pours are refilled and connected. Two via pairs the router set 0.46 mm apart (hole to hole) were fixed by moving three vias 0.08 to 0.23 mm (with their track ends), and 7 POWER_LT vias that came in as 0.6 / 0.4 mm were set to the routed 0.6 / 0.3 mm.

### Draft 4.14 changes (emissions)

Only the nets that changed, and the tracks in their way, were rerouted
(Freerouting 2.6.0, the rest locked). Nothing has been measured; this lowers
known risks before the emissions test.

- MCLK: 4.3 mm from U5 to R20 and R51 (was 61.7 mm undamped). After the resistors: 45 mm to pair 1 and 54 mm to pair 2, 2 vias each.
- Ethernet SPI: R110 (SCLK), R111 (MOSI) and R112 (CS), 2.4 mm from U5 for SCLK and MOSI.
- The ten port beads sit in a row beside J3, with the 100 pF caps next to them.
- GND fill: 90 cm2 on F.Cu and 108 cm2 on B.Cu, 169 added GND vias. Each clock via has a GND via within 2 mm.
- 452 vias in total: none has its hole or ring on a part pad. Three are 0.5 / 0.3 mm because there is no room for 0.6 mm.
- The references of FB2 to FB11 and of the port caps are on F.Fab, not on the silkscreen: there is no room.
- DRC: 0 errors, 0 unconnected, 0 parity issues. ERC: same 40 existing messages as 4.13.

### Draft 4.15 changes (emissions, second pass)

Made on top of Jonny's track tidying of 2026-12-28. The new tracks were drawn
by script, only around the new parts. Nothing has been measured.

- R113, 33 ohm, on ETH_MISO at J13 pin 6: the module drives this line.
- CAT jack: FB13 with C127 on the tip, FB14 with C128 on the ring (600 ohm beads, 100 pF). D11 and D12 swapped jobs so that each sits by its contact: D12 is now the tip, D11 the ring. Same part, and R106 moved 0.1 mm.
- USB: C123 (100 nF) and C126 (1 uF) on VBUS near J1.
- DC input: C124 (100 nF) on the jack side of FB12.
- Buck: R115 (0 ohm) in series with the bootstrap cap C15. If SW rings on the bench, a few ohms here slow its rising edge. R114 and C125 are snubber pads from SW to GND, **not fitted**: start with 10 ohm and 470 pF.
- R114 and R115 have their references on F.Fab, not on the silkscreen: there is no room. FB12, C13 and C14 labels moved clear of the new parts.
- Jonny then moved C18, C125, a GND via and three labels by hand.
- Firmware: weaker pin drive on the codec clocks and data (setting 0 of 0 to 3) and on Ethernet SCLK, MOSI and CS (setting 1). The chip's reset value is 2.
- DRC: 0 errors, 0 unconnected, 0 parity issues. ERC: same 40 existing messages as 4.14.

### Draft 4.16 changes (emissions, third pass)

Nothing has been measured. Jonny's edits in KiCad:

- L3 (In2.Cu) is one +3V3 pour. +5V, +5VA and +3.3VA are tracks. The clock tracks cross no pour seam now (12 before).
- P2_RX1200 rerouted: 25 mm, 5.0 mm from the nearest unfiltered J3 pin. FB8, C69 and R72 moved.
- +3.3VA moved from 0.28 mm to 5.1 mm away from the unfiltered J3 pins. RC1 moves it again, see [RC1 changes](#rc1-changes).

Added on top, by script:

- FB15 (600 ohm) in the speaker-mic mic line and FB16 in the sleeve (PTT) line, between J10 with its ESD diode and the 100 pF caps C101 and C100. New nets KMIC_MIC_J and KMIC_SLEEVE_J (class ANALOG). D15 moved 3.8 mm so that it stays on the jack side. FB1 already covers the speaker line.
- C129 (100 nF, +3V3 to GND) beside R110 and R111, C130 beside R20 and R51. The Ethernet SPI clock and MCLK change from the GND plane to the +3V3 plane there, and the caps give their return current a short path.
- A 0.01 mm leftover +3.3VA track removed; labels of C100, C101, R87, R88, R89, R111 and D15 moved clear.
- DRC: 0 errors, 0 unconnected, 0 parity issues. ERC: same 40 existing messages as 4.15.

### RC1 changes

- +3.3VA rerouted on B.Cu (y 98.6 mm). It is 3.1 mm from the nearest unfiltered J3 pins (5 and 6), compared with 5.1 mm in 4.16, and passes under the middle of the radio port beads. L2 and L3 lie between the track and the beads. Not measured.
- Silkscreen: board name, revision and company text, a JLCJLCJLCJLC text for the JLC order number, and the labels of C129, C130, FB1, FB16 and R87 moved.
- Every schematic sheet is marked A-rc1, and the old draft 4 and MAX3232 text on page 1 is corrected. No part, net or pin change from 4.16.
- DRC: 0 errors, 0 unconnected, 0 parity issues. ERC: same 40 existing messages as 4.16.

The review below was written for the 4.9 route. Its length and gap numbers,
and all it says about pours on L3, are out of date where this section or the revision history says otherwise.

### Routing review (second pass, L2 GND / L3 power)

Good:
- F.Cu is referenced to the solid L2 GND plane: 95.7% of F.Cu track length (2898 of 3029 mm) is over GND copper; the other 4.3% is clearance around non-GND vias and pads and the board edge. No F.Cu net changes from one plane to another. The F.Cu split found in the first review is gone.
- No via hole sits in a part pad; only the test pads TP5 and TP9 have one. 45 via rings that touched a pad edge were moved 0.1 to 0.36 mm to clear it; 3 stay (at R32, C64 and R17) because there is no room. The ESP32 exposed pad is grounded by its via array (pin 41, 8 holes of 0.2 mm drill), a 1.0 mm plated hole in the middle for soldering from the bottom, and a via at pins 1 and 40.
- I2S data lines are 23 to 41 mm and BCLK and WS are 92 and 79 mm. The 22 ohm series resistors R10 to R15 sit at the ESP32 end, and so do the 33 ohm MCLK resistors R20 and R51 since 4.14.
- B.Cu sits over the L3 power pours: 86.6% of B.Cu track length (1598 of 1846 mm) is over a pour (+3V3 covers most of the board, with the +5V, +5VA and +3.3VA pours set in). 13.4% is over gaps: the 0.5 mm zone clearance rings around vias and pads, and the seams between pours. 32 of 264 B.Cu tracks change from one pour to another at a seam (33 changes; most: I2S_BCLK and +3.3VA 3 each, +5V, CAT_TXD, CAT_RXD_N, KMIC_MIC_SENSE, ADC_INR and P1_RX1200 2 each). This is the weaker side of the stack-up now: the B.Cu return path is a mosaic, not one plane.

Open items (need a pour, placement or routing change, or a hand fix):
1. Decoupling and RF cap return vias. The 42 vias added by hand in the first review are not in this route, because a reroute replaces all routed tracks and vias. Cap pads are again 2 to 5.6 mm (pad centre to via edge) from a same-net via through 0.3 mm tracks: +5VA C4 7.3, C65 5.6, C3 5.3, C62 3.7 mm; +3V3 C20 5.5, C21 3.6, C33 3.2, C119 3.0 mm; +3.3VA C11 2.8, C61 2.2 mm; GND worst C13 5.5, C68 5.0, C65 4.6, C10 4.3, C36 4.3 mm; +5V C8 35, C2 33, C19 31 mm (the +5V pour is only near the LM386). The RF caps at the radio port and mic connectors (C36 to C40, C68, C70 to C72) reach GND through tracks 1.4 to 5.0 mm to a via; rule 5 asks each for its own via. Add a via and short stub at each pad as in the first pass.
2. Mic sense lines beside digital lines (rule 4 asks 3 mm): KMIC_PTT_SENSE runs 58 mm parallel to USB_DN at 0.42 mm gap and 23 mm beside I2S_BCLK at 0.38 mm gap on F.Cu. KMIC_MIC_SENSE runs 11 mm beside CAT_TIP at 0.38 mm gap on F.Cu, and is no longer near the USB pair. All three are filtered DC sense lines, so they should still work; reroute them away from USB, clocks and the CAT line.
3. USB pair: not a tight diff pair, but fine for USB 2.0 full speed (12 Mbps). J1 to U1: 7.1 and 9.9 mm, 2.3 mm coupled, 2.8 mm skew. U1 to U5: USB_DP 114.1 mm (2 vias, 14.1 mm on B.Cu), USB_DN 117.7 mm (no via), 65.7 mm coupled at 0.20 mm gap, 3.6 mm skew. It is over L2 GND, so the reference is clean.
4. Clocks and I2S: the undamped 61.7 mm MCLK track is fixed in 4.14. I2S_WS runs 8.5 mm beside I2S_DOUT at 0.15 mm gap on F.Cu (same bus). DAC_OUTL runs 5.5 mm beside I2S_DIN at 0.42 mm gap, and P2_PTT runs beside P2_RX1200 (7.7 mm, 0.57 mm gap) and P2_TX (4.0 mm, 0.40 mm gap on B.Cu); P2_PTT is a slow control line. Acceptable at 3 to 24 MHz; give MCLK and the mic sense lines more room.
5. +3V3 at the converters: the +3V3 pads of C29, C32, C33 and pins U6.20 / U7.4 have no +3V3 pour under them (the +5VA and +3.3VA pours lie between). They are fed by 0.3 mm F.Cu tracks to vias 2.4 to 4.9 mm away (U6.20 is 4.9 mm). A local +3V3 via cannot help there.
6. Power rails are track-fed, not plane-fed: +5V runs on 0.6 mm tracks (212 mm F.Cu + B.Cu, 5 vias) because its pour is only near the LM386; +5VA is 98 mm of 0.3 mm track with 9 vias; +3.3VA from U3 is 185 mm of 0.3 mm track (138 mm on B.Cu) with 12 vias. DC drop is small, and the local pours and caps carry the audio band, but a pour under the LDOs or wider feeds would be better.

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

1. Board space for two mini-DIN-6 (about 14 mm each) and the 3.5 mm CAT jack (about 12 mm) on the back panel, plus DC and Ethernet; volume pot on the front.
2. Mini-DIN-6 (C77848) and 2.5 mm jack (Kinghelm KH-PJ-208B, C5123153) footprints are still `allstar:*_TBD`: measure parts or read the drawings. Confirm the KH-PJ-208B is 3-pole TRS.
3. K1 wiring and the 11.5 mm jack spacing (was 11.0 until 2026-12-16) on 2 or 3 real mics; check K1 plugs still seat with the 3 mm panel recess.
4. DC jack polarity (pin 1 assumed centre positive).
5. 74LVC1G123 R/C for a 470 ms pulse (470k / 1 uF).
6. Box inside and rail dimensions (PCB now 142 x 92 x 1.6 mm: 150 x 100 mm box, 2.5 mm wall, 1.5 mm clearance). Ethernet height: low-profile sockets or solder the module. J12/J13 are 20.32 mm apart with pin 1 (GND) toward the back edge, so the RJ45 faces the back panel (WIZnet drawing: pin 1 is 9.1 mm behind the jack face). Measure a real module before ordering.
7. I2S1 as a slave sharing I2S0's BCLK/WS (firmware Phase 0 item). If it fails on the dev board, the fallback moves I2S1 BCLK/WS to GPIO43/44 (Ethernet INT/RST then unused, Ethernet polled): a label change on pages 3 and 14.
8. USB-only power is a valid source: at 4.75 V USB the AMS1117 still has about 1.3 V of headroom against its 0.9 V dropout at 500 mA, and the node draws about 400 mA without the speaker, inside the 500 mA USB default. Limit the speaker volume on USB. Confirm on the first board that the inrush of C19 (220 uF) does not trip the host port.
9. RESET (SW1) is fitted by JLC: C318884 on the TL3342 footprint. Pad positions and wiring match the XKB datasheet.
10. Run a full ERC in KiCad 10 before layout.
11. CAT port: check that the CUI SJ1-3523N jack (J8, same part as the K1 3.5 mm mic jack) suits the back panel. Check the CI-V tip with a real Icom (bus idles between 3.3 and 5 V; ours never drives it high).
12. WiFi antenna: U5 is the ESP32-S3-WROOM-1 (PCB antenna), placed at the left edge with the antenna over the 7.5 x 48 mm copper keep-out. Keep 15 mm clear inside the box too, and test throughput in the real box.

## Revision history

| Draft | Date | Main changes |
|---|---|---|
| RC1 | 2026-12-28 | First release candidate. +3.3VA rerouted on B.Cu near J3, silkscreen texts added and labels moved (Jonny). Sheets marked A-rc1. No part, net or GPIO change from 4.16. PDF and Gerbers rebuilt; the BOM and the JLC BOM and placement files came out unchanged. See [RC1 changes](#rc1-changes). Not measured |
| 4.16 | 2026-12-28 | Third emissions pass, schematic and PCB. Jonny: L3 is one +3V3 pour, P2_RX1200 rerouted, +3.3VA moved away from the J3 pins, FB8, C69 and R72 moved. Added: beads FB15 and FB16 on the speaker-mic mic and sleeve lines (D15 moved), 100 nF C129 and C130 from +3V3 to GND beside the SPI and MCLK resistors. BOM, PDF and JLC production files rebuilt; no new part number on the JLC order. No GPIO change. See [Draft 4.16 changes](#draft-416-changes-emissions-third-pass). Not measured |
| 4.15 | 2026-12-28 | Second emissions pass, schematic and PCB. R113 on ETH_MISO at J13. Beads and 100 pF on the CAT jack (FB13, FB14, C127, C128); D11 and D12 swapped. VBUS caps C123, C126 at J1. C124 on DC_F. Buck: R115 (0 ohm) in series with C15, and unfitted snubber pads R114, C125. Jonny's track tidying, R9 and C16 moved. BOM, PDF and JLC production files rebuilt; no new part number on the JLC order. No GPIO change. See [Draft 4.15 changes](#draft-415-changes-emissions-second-pass). Not yet checked by eye in KiCad or measured |
| 4.14 | 2026-12-28 | Emissions changes, schematic and PCB, before the first board order. 33 ohm series resistors on Ethernet SCLK, MOSI and CS (R110 to R112). MCLK resistors R20 and R51 moved from the converters to the ESP32 pin. A 600 ohm ferrite bead (C1002, Basic) on each radio port line, FB2 to FB11; the 100 pF caps moved to make room. FB12, 600 ohm 3 A (C357023, Extended), in the DC input; D3 moved and turned. GND fill on F.Cu and B.Cu with stitching vias. R23 moved. BOM, PDF and JLC production files rebuilt. No GPIO change. See [Draft 4.14 changes](#draft-414-changes-emissions). Not yet checked by eye in KiCad or measured |
| 4.13 | 2026-12-23 | U4 changed from AP63201WU to AP63200WU (C2071868), because the AP63201WU is out of stock. Same pins, package and external parts. It skips pulses at light load, calculated below about 0.15 A; the node draws about 400 mA without the speaker. JLC placement file rotations corrected for SOT-23, SOT-23-6, VSSOP-8 and CP_Elec_6.3x5.4 parts and the USB-C jack: the JLCPCB Tools correction rules must be `^SOT-23` 180, `^SOT-23-6` 270, `^USB_C_Receptacle_HRO_TYPE-C-31-M-12*` 0, `^VSSOP-8_2.3x2mm` 270 and `^CP_Elec_6.3x5.4` 180, or regenerating brings the fault back. Test point labels on the silkscreen show the net name instead of the TP number. U6 and U10 changed from the PCM5102APWR to the PCM5100APWR (C131154), the PCM5102A was short at JLC: same pinout, 100 dB dynamic range instead of 112 dB. SW2 (CONFIG) moved to the back edge between J3 and J8; SW1 (RESET) now fitted by JLC. The case still has the CONFIG hole at the front. |
| 4.12 | 2026-12-23 | DAC filters placed and routed; ground test point TP14 added near the audio section (Jonny). JLC part numbers filled in on the schematic and board. Fewer extended parts: R5, R27, R55 to a Basic 4.7 ohm (C23164); D7, D9, D2, D1 to Preferred numbers of the same types; D11 to D15 from PESD5V0S1BA to H5VLD3B (C20615805). Hand-soldered parts are excluded from the JLC BOM. First JLCPCB production files committed. J3 changed to the Kycon KMDGX-6SG/P-S4N (green over purple, same hole pattern; buy from Mouser). |
| 4.11 | 2026-12-23 | RC filter on each used DAC output, schematic only: 470 ohm (R107 to R109) and 2.2 nF (C120 to C122), corner 154 kHz; not placed on the PCB yet. U5 footprint is now `allstar:ESP32-S3-WROOM-1_GndHole`, with a 1.0 mm plated hole in the ground pad. C101, D13 and nearby mic parts moved and rerouted by Jonny. 45 vias moved off pad edges. |
| 4.10 | 2026-12-23 | Review fixes, schematic and PCB. D1, D2, D7, D8, D9, D10 and C117 turned round: their cathode or + side was on the wrong net (for D8, D10 and C117 the 4.4 change had come out reversed). D1, D2, D7, D9 use the zener symbol, which has a polarity. J1 shell pads now on GND. J8 tip and ring pads swapped in the footprint (CUI terminal 2 = tip). J10 updated to the library footprint and rerouted. J12/J13 turned so the RJ45 faces the back panel, rows 20.32 mm apart; R102 to R104, C118 and C119 moved with them. C13 and C14 moved from D3 to 2 to 4 mm from U4 VIN. +3V3 copper area with 14 vias at the U2 tab. Own GND via for each RF cap at J3 (C35 to C38, C40, C68 to C72), three at D2, two more +3V3 vias at U5 pin 2. Silk: Codex to Codec, stray PTT label removed. J8 moved 0.3 mm inward so its peg holes keep 0.4 mm to the board edge. K1 speaker parts C97, C99, D14 and FB1 moved closer to J10, and wider +5VA and +3.3VA tracks (Jonny). Zones refilled. BOM rebuilt (part numbers for D1, R2, C106, D11 to D15). DRC: 0 errors, 0 unconnected, 0 parity issues. Not yet checked by eye |
| 4.9 | 2026-12-22 | Inner layers swapped: L2 (In1.Cu) is now the solid GND plane and L3 (In2.Cu) holds the power pours (+5V, +5VA, +3V3, +3.3VA). Net classes unchanged. Fresh Specctra export with all net classes and both via padstacks in the DSN, Freerouting 2.6.0 with the same settings: 0 unrouted, 1511 routed segments plus the 35 hand tracks, 250 vias off pads (203 x 0.6/0.3 mm, 47 x 0.8/0.4 mm), zones refilled. Two via pairs 0.46 mm apart (hole to hole) fixed by moving three router vias 0.08 to 0.23 mm; 7 POWER_LT vias set from 0.6/0.4 to 0.6/0.3 mm as routed. DRC: 138 violations, the same 2 existing errors (J2/D2 courtyard, J10 pad 6 at board edge) and existing warnings, 0 unconnected. The 42 review vias of pass 1 are not in this route; review updated in Routing. Not yet checked by eye |
| 4.8 | 2026-12-21 | Net classes set in the project: Default 0.2/0.15, POWER 0.6/0.2, POWER_LT 0.3/0.15, SPEAKER 0.4/0.2, ANALOG 0.25/0.2, USB 0.25/0.2 (diff pair). In1.Cu and In2.Cu set as power layers (L2 power pours +5V, +5VA, +3V3, +3.3VA; L3 solid GND); +5VA zone outline trimmed to clear the +5V zone with a 0.5 mm gap. First routing pass with Freerouting 2.6.0: signals on F.Cu and B.Cu only, priority classes first, no neckdown; 0 unrouted, 251 vias off pads, DRC clean apart from the 2 existing errors (J2/D2 courtyard, J10 pad 6 at board edge); zones refilled. Routing review: 42 vias with stubs added at decoupling and RF cap pads (293 vias, 1582 tracks); open items in Routing. Not yet checked by eye |
| 4.7 | 2026-12-21 | J8 CAT jack changed from the PJ-313D (C18167) to the CUI SJ1-3523N (C20182914, DigiKey CP1-3523N-ND), the same part as the K1 3.5 mm mic jack. New single-jack footprint `allstar:Jack_3.5mm_CUI_SJ1-3523N_Horizontal`; back plate cutout is now a 6.3 mm hole with a pocket for the body step. Run Update PCB from Schematic |
| 4.6 | 2026-12-16 | JLC Basic parts and single-sided assembly. CAT gates U15-U17 (74LVC1G00/07/17) and their caps C94-C96 replaced by AO3400A inverters Q7-Q9 with pull-ups R105/R106; R84 removed. Firmware inverts UART TX and RX (serial_bridge.c). LEDs D5/D6 now 0805 top-view Basic parts (red C84256, green C2297). C6, C19, C114 now 22u 1206 ceramics (C12891); C9 (AMS1117 output, needs ESR) and C117 (LM386 output coupling) stay 220u electrolytic C3345, as JLC has no Basic electrolytic. J2 DC-005 (C16214), J8 PJ-313D (C18167, no board-edge notch) and RV1 RK09K1110A0J (C209767) with footprints from the LCSC/EasyEDA data. All SMD parts on the top side: order JLC Economic PCBA, one side. LEDs sit under SLP3.0-150F right-angle light pipes (footprint `allstar:LED_0805_LightPipe_SLP3.0_RightAngle`). C106 330n: mic gain-leg high-pass 48 to ~150 Hz. Run Update PCB from Schematic |
| 4.5 | 2026-12-16 | RS232 removed: J9 DB9, U14 MAX3232, C89 to C93 and R79 deleted. U15 NAND input B tied to +3V3, so it inverts the 3.5 mm ring alone (firmware unchanged). RS232 radios use an external TTL-to-RS232 adapter on the 3.5 mm jack. Board rules set for JLCPCB 4-layer: netclass clearance 0.15 mm (the 0.5 mm pitch VSSOP-8 pads of U8/U12 are 0.15 mm apart), minimum clearance 0.127 mm, via 0.45 mm / annulus 0.1 mm, silk text 1.0 mm / 0.15 mm. Run Update PCB from Schematic |
| 4.4 | 2026-12-16 | Panel review fixes on top of 4.3. C117 (LM386 output, 220u) turned round: + now on AMP_OUT. COS clamps D8/D10 (1N4148W) turned round: cathode on COS_DIN_B, anode to GND (they sat across the transistor B-E and clamped the wrong way). U3 XC6206 now fed from +5V instead of +5VA (keeps its load off R5, so +5VA stays above the PCM1808 4.5 V minimum); C8 moves with it. One ESD part: D11 to D15 are PESD5V0S1BA (C19224, SOD-323); PESD5V0S1BL is SOD-882 and ESD9B5.0 is SOD-923. RV1 mirrored so turning clockwise raises the volume (pin 3 = VOL_TOP). BOM rebuilt. Run Update PCB from Schematic: nets of C117, D8, D10, U3, C8, RV1 and the D11-D15 footprints change |
| 4.3 | 2026-12-15 | Review fixes. BOM rebuilt from the schematic (new references). VIN_SENSE divider 100k/12k: 3.1 V at the SMBJ18A clamp, 1.6 V at 15 V. Q1 gate clamp D1 (10 V zener to GND) for the AO3401A Vgs limit of 12 V. PTT series resistors R27/R55 (4.7 ohm, as RTB-1). I2S series resistors R10 to R15 (22 ohm at the ESP end, as RTB-1). DC input spec now 8 to 15 V. DB9 RTS dropped (TX, RX, GND only). ESP32 module hand-soldered. 17 test points (I2S ones removed). Panel speaker enable restored: Q6 (AO3400A), R100 (1k gate series), R101 (100k gate pull-down), PANEL_SPK_EN on GPIO38; the panel speaker return is switched to GND. ERC 0 errors |
| 4.2 | 2026-12-12 | Panel speaker switch removed (Q7 AO3400A, R70, R71, PANEL_SPK_EN on GPIO38, now free): the panel speaker plays whenever the K1 speaker does. J8 is now a SHOU HAN 1.25-2P (C393945, JLCImport library) from SPK_OUT to GND. Port 1 TX pad: solder jumpers JP5/JP6 replaced by a 2x2 header J3 (1-3 = old JP5, 2-4 = old JP6). C122 (MAX3232 C2) flipped end for end. Net-checked against draft 4.1; ERC and re-plot still to do |
| 4.1 | 2026-12-10 | CAT port (page 15): 3.5 mm logic-level jack J17 added next to the DB9 for Icom CI-V and 3-wire TTL (FT-817 class, Xiegu). GPIO roles changed: 45 = CAT_TXD (MAX3232 T1IN + U18 74LVC1G07 tip driver), 46 = CAT_RXD_N (U17 74LVC1G00 NAND of ring and MAX3232 R1OUT, idles low), 41 = CAT_TIP (U19 74LVC1G17 tip read-back). Q10 RTS inverter removed; DB9 RTS held on via R104 to GND. New: U17-U19, R106-R110, C126-C128, D15/D16 PESD5V0S1BL, J17. Edited by script, net-checked; ERC and re-plot still to do |
| 4 | 2026-12-09 | Dual-port repeater controller. DB9, CTCSS detect/encode, 74HC4052 RX mux and the SA818 sheet removed. Port 1 and port 2 are both mini-DIN-6 (TX, RX, PTT, COS, GND) with a 3-pin RX pin jumper each. Second PCM1808 + PCM5102A on I2S1 for port 2 (pages 11 to 14). Each port has its own 74LVC1G123 PTT gate; PTT_HB is shared. ESP32 labels: COS1 18, COS2 17, PTT1_REQ 9, PTT1_SENSE 14, PTT2_REQ 11, PTT2_SENSE 21, I2S1 DIN 12 / DOUT 13; 41/45/46 free. Front-panel volume pot (RV1) before the LM386. RS232 CAT port (page 15): MAX3232 + DB9 male on GPIO41/46/45. Edited by script outside KiCad, net-checked; ERC and re-plot still to do |
| 3.1 | 2026-12-06 | ESP32 GPIOs moved so the codec pins match the Radio Test Box rev A (same PCM1808 + PCM5102A): BCLK 4, WS 5, DOUT 6, DIN 7, DAC_XSMT 15, MCLK 16. Moved out of the way: VIN_SENSE 8 (ADC1_CH7), PTT_SENSE 14, COS_DB9 17, COS_DIN 18, CTCSS_DET 21, PANEL_SPK_EN 38, red TX LED 39. Labels on the ESP32 sheet only; no part changes. `allstar_node.pdf` not yet re-plotted |
| 3 | 2026-12-04 | Optional SA818/DRA818 sheet. CONFIG on GPIO0 (BOOT button removed, RESET DNP). AP63201 forced-PWM buck, separate 3.3 V analog LDO, RC-filtered +5VA. LM386 always powered (AMP_EN gone). WS2812B replaced by green/red 0603 LEDs; 74HC4060 hardware time-out removed (firmware TOT, heartbeat gate stays). More RF/ESD filtering on every input, SMAJ15A PTT clamp, 100k PTT readback. 4-layer PCB. Extended parts 22 to 16. Then: KiCad 10 layout tidy, light-pipe LEDs and right-angle CONFIG switch. [Panel review](https://claude.ai/artifact/1CR3bkfxxA2MfJtzw218QM) |
| 2 | 2026-11-28 | W5500 Ethernet socket (UART and I2C headers removed, console on USB). LCSC numbers on every part. Block-diagram first page and function boxes |
| 1 | 2026-11-28 | First schematic, generated from `generator/design.py` |
