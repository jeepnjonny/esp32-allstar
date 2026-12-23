# ESP32 AllStar node case

3D-printable case for the 142 x 92 mm ESP32 AllStar PCB, with optional
1U 19-inch rack ears. Every part prints flat with no supports.

The board is held by two side rails in the tray. It slides in from the
back until it touches the front plate, and the back plate locks it in
place (0.3 mm play front and back). This works with the current PCB: no mounting holes and no PCB
changes. A second tray (`tray_mounting_holes.stl`) uses 4 screws instead;
it needs 4 M3 holes added to the PCB (see "Mounting-hole option").

**Default: the side-rail tray (`tray.stl`).** The PCB has no mounting
holes. The mounting-hole tray is kept only as a spare in case that changes.

![Assembled case with rack ears](preview/assembly_ears.png)

## Files

| File | What it is |
|---|---|
| `make_case.py` | Generator script (Python + `manifold3d`). All dimensions are at the top of this file |
| `stl/tray.stl` | Floor, two side walls, four corner bosses, two PCB side rails. Use this one with the current PCB |
| `stl/tray_mounting_holes.stl` | Same tray with 4 screw standoffs instead of rails. Only for a PCB with the 4 holes |
| `stl/lid.stl` | Top cover: 4 screws, vent slots |
| `stl/panel_front.stl` | Front plate: USB-C, K1 3.5 mm and 2.5 mm jacks, volume pot, two LEDs |
| `stl/panel_back.stl` | Back plate: DC jack, dual mini-DIN-6, CAT jack, RJ45 |
| `stl/rack_ear.stl` | 1U rack ear. Print 2 (same part left and right) |
| `preview/` | Rendered preview images (not needed for printing) |
| `render/` | Scripts that make the preview images (three.js in headless Chromium) |

All STL files are in mm and lie flat on Z = 0 in print orientation.

## Design

Assembled case: **160 x 97.6 x 43.66 mm** (W x D x H). The height is the
1U panel height (44.45 - 0.79 mm), the same as the rack ears, and leaves
about 7.5 mm above the RJ45.

| Part | Size (mm) | Notes |
|---|---|---|
| Tray | 160 x 92.6 x 41.16 | Floor 2.5, walls 2.5, bosses from the floor up, side rails along both walls |
| Lid | 160 x 97.6 x 2.5 | Rests on walls, plates and bosses; top face at Z = 43.66 |
| Front and back plates | 160 x 41.16 x 2.5 each | Flat plates, fit on from outside over the connectors. The front plate has a 1.6 mm pocket on its inner face for the pot frame |
| Rack ears (optional) | 161.3 x 43.66 x 26 each (tapers to 8 deep) | Bolt to the side of the case, 2 screws each |

Case coordinates: X runs left to right when you look at the front panel,
Y runs front to back, Z is up.

- **Board position:** 142 x 92 x 1.6 mm, spans X 9..151 and Y 2.8..94.8.
  Board bottom at Z = 5.5, board top at Z = 7.1.
  Board edges sit 0.3 mm behind the plate inner faces. With the 2.5 mm
  plates this puts the connector faces at or near the panel face (see
  "Connector depth" below).
- **Side rails (how the board is held):** a rail runs the full depth of
  each side wall. Each rail has a slot at board height:
  - ledge under the board: 2.0 mm wide, top at Z = 5.5
  - lip over the board: 1.2 mm wide, 2 mm thick, 0.3 mm above the board top
  - slot bottom 0.7 mm beside the board edge (0.7 mm play each side)
  - the plates close both ends of the slots and stop the board in Y
  - the left lip is left out at Y 32..59, where the ESP32-S3 module
    reaches the board edge (the ledge stays)

  ![Rail cross-section](preview/rail_section.png)

  The board edges have no parts within 2 mm and no through-hole pins
  within 4 mm (checked against the current `allstar_node.kicad_pcb`),
  so nothing on the board touches the rails.
- **Corner bosses:** X 0..8 and 152..160, Y 2.5..20 (front) and 84.1..95.1
  (back). They stand on the floor. The front bosses are deep enough for
  the rack-ear screws.
- **Antenna:** the ESP32 antenna is at the left edge of the case when you
  look at the front panel (case X ~ 9, Y 21..70). There are no bosses,
  screws or vents in this zone, and no rail lip over the module. Keep
  metal parts out of it.

### Assembly sequence

1. Print the front and back plates first. Check them against the PCB and
   the real connectors (see "Open items" below). Fix the cutouts in
   `make_case.py` before you print the rest.
2. Print the tray, the lid and (if needed) two rack ears.
3. Fit the front plate to the tray: 4 x M3 x 10 screws.
4. Put the PCB in the rail slots at the open back end and slide it
   forward. The front connectors, the pot shaft and the light pipes go
   into the front plate holes as the board reaches the front plate.
5. Fit the back plate over the back connectors. Fit 4 x M3 x 10 screws.
6. Fit the lid. Fit 4 x M3 x 10 screws.
7. To remove the board: remove the back plate and slide the board out.
   The lid can stay on.

![Board sliding into the rails](preview/slide_in.png)

![Board in the case, lid off](preview/pcb_in_rails.png)

## Printing

- Material: PETG. 0.2 mm layers, 0.4 mm nozzle, 3 walls, 4 top/bottom
  layers, 20 to 25 % infill.
- Rack ears: 4 walls and 30 % or more infill.
- All STLs are already flat on the bed, and none needs supports:
  - tray: floor down, open side up. The rail lips are the only overhang:
    1.9 mm wide, which prints clean without supports
  - lid: inner face down, vents and counterbores up
  - plates: outer face down (the pot pocket on the front plate faces up)
  - rack ears: front face down, flanges and webs standing up 8 to 26 mm
- The 8 horizontal pilot holes (2.5 mm) in the tray bosses and the 4
  ear-screw pilots may need a quick clean-up with a 2.5 mm drill bit.
- Check the rail slots with a scrap of 1.6 mm PCB before you print the
  rest. If the board is tight, raise `RAIL_SLOT_Z1` by 0.1 to 0.2 mm; if
  it rattles, lower it.
- Elephant's foot on the first layer does not matter: the rails sit on
  the floor, not on the bed.

## Screws

| Screw | Qty | Use |
|---|---|---|
| M3 x 10 pan head, self-tapping (for plastic) | 8 | 4 per end plate (2 left, 2 right) |
| M3 x 10 pan head, self-tapping (for plastic) | 4 | Lid, 4 corners |
| M3 x 10 socket head, self-tapping or with heat-set inserts | 4 | Only with rack ears: 2 per ear, through the side flange into the front boss |
| M3 x 6 pan head, self-tapping | 4 | Only with `tray_mounting_holes.stl`: PCB to standoffs |

- Boss pilot holes: 2.5 mm diameter, 7.5 mm deep, in PETG. Tighten by
  hand; do not over-torque.
- Plate and lid holes: 3.4 mm clearance, 6.0 mm counterbore (1.8 mm deep
  in plates, 1.6 mm deep in lid).
- Ear screws: turn them with the short arm of a 2.5 mm hex key from the
  open back of the ear. Fit the ears before the unit goes in the rack.
  For a unit that comes in and out of the rack often, use M3 heat-set
  inserts (4.0 mm hole) in place of the self-tapping pilots.

## Panel cutouts

All dimensions in mm. Cutout height is measured above the PCB top
(board top = Z 7.1). "Case X" is the coordinate in `make_case.py` and
the STL (case X = 151 - PCB x, because KiCad uses Y down).

Entries marked * are provisional. They come from assumed or incomplete
dimensions and must be checked with the real part before the final print.
Other entries match the 3D models in `hardware/kicad/` (see the notes).

### Front plate

| Ref | Part | PCB x | Case X | Height above PCB | Cutout | Basis |
|---|---|---|---|---|---|---|
| J1 | USB-C | 14.41 | 136.59 | 1.65 | Opening 9.6 x 3.9, r 1.0, close round the shell, inside a recess 12.8 x 6.8, r 2.0, 1.9 deep in the outer face (0.6 mm lip) | HRO TYPE-C-31-M-12 model (LCSC C165948) and footprint Fab outline: shell 8.94 x 3.2, front 1.35 mm past the board edge, face 1.5 mm behind the outer face. The recess lets the plug overmould (up to about 12.5 x 6.5) reach in |
| J10 | K1 3.5 mm mic jack | 47.10 | 103.90 | 2.55 | Hole 6.3, plus pocket 9.6 x 5.6 x 1.0 deep on the inner face | CUI SJ1-3523N 3D model: round nose 6.0. The 9.0 x 5.0 body step reaches 0.7 mm into the plate; the pocket takes it |
| J10 | K1 2.5 mm speaker jack | 58.60 | 92.40 | 2.50 | Hole 4.3, plus pocket 4.4 x 4.9 x 1.7 deep on the inner face | SameSky SJ1-2503A 3D model: round nose 4.0; its 4.0 x 4.5 base (PCB to 4.5) starts 1.0 mm behind the outer face |
| RV1 | Volume pot | 97.66 | 53.34 | 10.00 | Hole 7.0 | Bourns PTV09A-2020F-A103 (drawing): 6.0 shaft, centre 10.0 above PCB, body 10 wide and 15.5 tall, 3.5 ahead of the pins. Moved 1.65 mm back on the board, so the body front is 0.8 mm behind the board edge and needs no pocket |
| D6 | Green LED (light pipe) | 120.36 | 30.64 | 3.85 | Hole 3.3 | SLP3.0-150F model built from the drawing (`hardware/tools/make_3d_models.py`): lens Ø3, centre 3.9 above PCB, lens end 0.2 mm behind the outer face |
| D5 | Red LED (light pipe) | 125.36 | 25.64 | 3.85 * | Hole 3.3 | Same as D6 |
| SW2 | CONFIG button | 134.36 | 16.64 | 4.00 | Hole 4.6 | ALPS SKHH right-angle model (LCSC C139764): actuator 3.3 square, centre 2.25 mm from the footprint origin (the old hole at the origin missed it), face 1.76 mm behind the outer face, so a fingertip or pen reaches it |

![Front panel](preview/front_panel.png)

![Front plate from inside](preview/front_closeup.png)

### Front speaker

The speaker is the RTB-1 one: 25 mm round, 8 ohm 1 W, 4.4 mm thick,
80 mm leads to a 1.25 mm 2-pin plug. It sits on the back of the front plate,
centred at case X 76 (4 mm off the plate centre, to clear the K1 2.5 mm jack) and Z 23 (bottom edge 3.4 mm above the
board top), behind a Ø18 honeycomb grille (31 hex holes, 2.2 mm across
flats, 0.7 mm walls). Three ribs (3 mm tall) locate its rim; fix it with the
ring of double-sided tape on its front. The grille prints fine face-down:
the holes go straight through. The lead runs about 48 mm to the speaker
header J11 (case X ~35-38, Y ~14-20), well within the 80 mm leads. The BOM
still says "40 mm on top panel"; that note is out of date.


### Back plate

| Ref | Part | PCB x | Case X | Height above PCB | Cutout | Basis |
|---|---|---|---|---|---|---|
| J2 | DC jack 5.5 x 2.1 mm | 11.20 | 139.80 | 5.50 | Hole 7.5 | DC-5520 3D model: centre 5.5 above PCB. Note: the model jack face is at case Y 91.8, 5.2 mm behind the plate inner face (Y 97) |
| J3 | Dual mini-DIN-6 (Kycon KMDGX) | 38.64 | 112.36 | 14.00 * | Rounded slot 14.6 x 28.4, r 0.5 (spans -0.2..28.2 above PCB) | Approximate model built from the Kycon drawing (14 x 27.5, face 1.55 mm behind the outer face). Check the height on a real part |
| J8 | CAT 3.5 mm jack (CUI SJ1-3523N) | 95.11 | 55.89 | 2.55 | Hole 6.3, plus pocket 9.6 x 5.6 x 1.0 deep on the inner face | CUI SJ1-3523N 3D model, same jack as the K1 mic jack: round nose 6.0. The 9.0 x 5.0 body step reaches 0.7 mm into the plate; the pocket takes it |
| J12/J13 | RJ45 on WIZ850io | 127.27 | 23.73 | 16.94 * | Rounded slot 16.6 x 14.0, r 1.2 | Plug-in module (not on the PCB). WIZnet drawing: opening 14 high, centre 16.9 above PCB; module centre X is halfway between the socket rows (20.32 mm apart). Jack 16.1 wide; its face sits 3.7 mm past the board edge |

![Back plate from inside](preview/back_closeup.png)

### Connector depth

How far each connector face sits behind the outer face of its plate
(2.5 mm plate, board edge 0.3 mm behind the plate). Negative = sticks out.

| Ref | Part | Face behind panel face | Source |
|---|---|---|---|
| J10 | K1 3.5 mm jack | -0.5 (nose proud) | CUI SJ1-3523N STEP model |
| J10 | K1 2.5 mm jack | -0.2 (nose proud) | SameSky SJ1-2503A STEP model |
| RV1 | Volume pot | shaft 11.4 proud | Bourns drawing (L = 20 from the body back) and the project model `Bourns_PTV09A-2020F_on_RK09K_footprint.step`; suits a 12 mm tall set-screw knob |
| J8 | CAT 3.5 mm jack | -0.5 (nose proud) | CUI SJ1-3523N STEP model |
| J2 | DC jack | 1.4 to 5.0 * | .wrl model, STEP model and courtyard disagree |
| J1 | USB-C | 1.5 (recess floor at 1.9) | LCSC C165948 STEP model and footprint Fab outline |
| D5/D6 | Light pipes | 0.19 | SLP3.0-150F model (L 3.81) |
| J3 | Dual mini-DIN | 1.55 * | approximate Kycon model |
| SW2 | CONFIG button | 1.76 | LCSC C139764 STEP model |

No board vertex lies inside either plate with these models (checked on the
GLB export).


**3D model warning:** the JLC STEP file for J2 does not line up with its
footprint, but the .wrl file does. KiCad's 3D viewer uses the .wrl, so it
looks right there. A STEP or GLB export uses the STEP, which puts J2 at the
wrong depth; the previews still show J2 from its STEP file. J8 now uses the
project CUI SJ1-3523N model (in the footprint). RV1 (a Bourns PTV09A-2 on the
Alps footprint) uses the project model set by `hardware/tools/set_3d_models.py`.

### Open items

**SW2 (CONFIG) moved to the back edge of the board on 2026-12-23, but the case
still has its hole in the front plate.** The new button centre is 82.86 mm from
the board's left edge, between J3 and J8. Close the front hole and add one to
the back plate once the boards arrive.

The pictures on this page and `stl/enclosure.3mf` are older than the 2026-12-23
cutout changes (K1 jacks, LEDs, CONFIG now on the front, speaker, RJ45). Use the
STL files, not the 3MF.

1. **No physical print or test fit has been done.** The script checks the
   model only (see below).
2. The K1, volume pot and CAT cutouts were changed to match the 3D models
   in the project. The earlier trial values (K1 centre 4.5 mm, pot hole
   Ø6.8) did not fit those models.
3. Check these cutouts with real samples: the USB-C plug overmould (J1);
   the mini-DIN window height (J3, approximate model); the RJ45 window
   position on the real WIZ850io module.
4. DC jack J2: the project 3D model sits 5.2 mm behind the back plate
   inner face (jack face at case Y 91.8). The footprint and the 3D model
   do not agree. Check the real jack position on the board, and check
   that the plug barrel reaches through the Ø7.5 hole.
5. The PCB was read from `hardware/kicad/allstar_node.kicad_pcb` with the
   PCB kept as-is. If the PCB layout moves, update the X/Y values in
   `make_case.py` (case X = 151 - PCB x, case Y = 2.8 + PCB y), and
   keep the 2 mm strip along both side edges free of parts (the rails sit
   there).
6. Check the DC jack J2 face position on a real board (see "Connector
   depth"). If its body reaches into the back plate, add a pocket for it
   in `BACK_POCKETS`.
7. Rail slot fit (0.3 mm over a 1.6 mm board) depends on the printer.
   Print a short test piece of the rail first if you want to be sure.


## Optional 1U rack ears

The ears bolt to the **sides** of the case. Each ear is a stiff box
channel: a 4 mm front face plus 3 mm top and bottom flanges, a middle web
and an end web. The channel is 26 mm deep at the case and tapers to 8 mm
at the rack end, which saves about 20 % filament and print time. The side flange sits flat against the
case side wall and takes 2 M3 screws into the front boss.

![Rack ear, back view](preview/rack_ear.png)

![Ear fitted to the case](preview/ear_on_case.png)

- Print `stl/rack_ear.stl` twice. The same part fits left and right: turn
  it over for the other side (all holes are symmetric top to bottom).
- Installed: case + both ears = 482.6 mm (19 inch), ear height 43.66 mm
  (1U panel), the same height as the case. The ear faces are flush with the
  front plate.
- Rack slots: 2 per ear, 10 x 7 mm, horizontal, centres 8.75 mm from the
  outer end (465.1 mm apart) and 31.75 mm apart (EIA 1U hole spacing).
  They fit M5, M6 and 10-32 rack screws.
- Nothing but the 4 mm face is behind the ear where the rack rail sits
  (the flanges stop 2 mm short of the 450 mm rack opening).
- Case screws: X-direction pilots in the front bosses at Y 17,
  Z 10.5 and 31.5. They stay out of the antenna zone.
- The ears are plastic. Keep heavy cable bundles supported separately so
  the ears do not carry cable loads. For a long-term rack install, a rack
  shelf under the unit takes the weight off the ears.

![19 inch front](preview/rack_front.png)

Why the first ears were replaced: they were flat 4 mm strips, 170 mm long,
hung off the front plate by 2 screws. The whole unit hung on the front
plate screws, and a flat strip that long bends and twists easily.

## Mounting-hole option

Spare only: the default is the side-rail tray and the PCB has no holes.
`tray_mounting_holes.stl` holds the board with 4 M3 screws into printed
standoffs. The board drops straight in from the top, as in the first
draft. Use it only if you add these holes to the PCB:

| Hole | PCB x, y (mm from the board's top-left corner) | KiCad sheet x, y | Case X, Y |
|---|---|---|---|
| H1 | 4.0, 4.0 | 55.39, 31.70 | 147, 6.8 |
| H2 | 138.0, 4.0 | 189.39, 31.70 | 13, 6.8 |
| H3 | 17.0, 88.0 | 68.39, 115.70 | 134, 90.8 |
| H4 | 138.0, 88.0 | 189.39, 115.70 | 13, 90.8 |

- Footprint: `MountingHole:MountingHole_3.2mm_M3` (NPTH, no copper).
  Keep a 7 mm diameter area clear of copper on all layers for the screw
  head.
- On the current layout all four spots have no part courtyard and no
  track or via within 3.5 mm. The back-left corner (PCB 4, 88) is taken
  by the DC jack J2, so H3 sits between J2 and the mini-DIN J3.
- Standoffs: 7 mm diameter, top at Z = 5.5, 2.5 mm pilot 4.5 mm deep.

![Mounting-hole tray](preview/tray_mounting_holes.png)

![Board over the standoffs](preview/pcb_on_standoffs.png)

Which to use: the rails need no PCB change and let you slide the board out
with only the back plate off. Screws are more forgiving of printer
accuracy (no slot to tune) and hold the board harder against plug forces
on the mini-DIN and RJ45. Either tray takes the same lid, plates and ears.

## More previews

| | |
|---|---|
| ![Tray with rails](preview/tray.png) | ![Board on standoffs](preview/pcb_on_standoffs.png) |

## Rebuild the STL files

```
python -m pip install manifold3d
python hardware/enclosure/make_case.py
```

The script writes the 6 STL files to `hardware/enclosure/stl/` and runs
model checks. Expected output ends with `checks passed: 204`.

Checks in the script:

- Each part is one manifold solid with the expected bounding box.
- Assembled parts do not collide (both trays, lid, plates, both ears).
- The PCB envelope is clear of every part.
- Rails and plates: the board cannot lift, drop, move sideways or move
  more than 0.3 mm forward or back; it slides in from the back; nothing in the tray is over the board
  more than 2 mm in from its sides; no lip over the ESP32 module; the lip
  overhang is 2 mm or less.
- Mounting-hole tray: the board drops straight in; standoff pilots are
  open; holes are 3 mm or more from the board edge and away from the
  antenna.
- Every cutout, screw hole, pilot and vent slot is open; cutouts keep at
  least 2 mm to the plate edge.
- Rack ears: 482.6 mm overall, rack holes 465.1 mm and 31.75 mm apart,
  nothing behind the face in the rack rail zone, the turned-over ear lines
  up with the right-side pilots.
- No bosses or screws in the antenna zone.
- Speaker: the ribs touch its rim, it clears every cutout and pocket, and it
  is centred; the grille has 20 or more holes.
- Plate pockets are open and keep at least 0.8 mm of plate in front.
- Each STL is flat on Z = 0 and keeps its volume.

Before this version the `cyl_y` helper put every Y-axis cylinder at Z 0,
so the plate screw holes and the tray's plate pilot holes were missing from
the STLs, and the checks for them passed without testing anything. The
helper is fixed and checked first.

## Preview images

The 3D previews come from `render/`: `export_asm.py` writes the parts in
their assembled places, `fix_step_offsets.py` + `kicad-cli pcb export glb` give the board, and
`shoot.js` renders `shots.json` with three.js in headless Chromium.
The board render uses the project models in `hardware/kicad/allstar.3dshapes`
(set with `hardware/tools/set_3d_models.py`); the plug-in WIZ850io
module is not shown. The renders show geometry only; they are not a fit
test.
