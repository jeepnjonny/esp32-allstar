# ESP32 AllStar node case

3D-printable case for the 142 x 92 mm ESP32 AllStar PCB, with optional
screw-on 1U 19-inch rack ears.

The case uses the current PCB as-is: no mounting holes and no PCB changes.
The board is held by four corner cradles under it and small clamp pads on
the two end plates.

![Assembled case](preview/assembly.png)

## Files

| File | What it is |
|---|---|
| `make_case.py` | Generator script (Python + `manifold3d`). All dimensions are at the top of this file |
| `stl/tray.stl` | Floor, two side walls, four corner bosses, four PCB corner cradles |
| `stl/lid.stl` | Top cover: 4 screws, vent slots |
| `stl/panel_front.stl` | Front plate: USB-C, K1 3.5 mm and 2.5 mm jacks, volume pot, two LEDs |
| `stl/panel_back.stl` | Back plate: DC jack, dual mini-DIN-6, CAT jack, CONFIG button, RJ45 |
| `stl/rack_ear.stl` | 1U rack ear. Print 2 (same part left and right) |
| `preview/` | Rendered preview images (not needed for printing) |

All STL files are in mm and lie flat on Z = 0 in print orientation.

## Design

Assembled case: **160 x 100 x 42 mm** (W x D x H). Height 42 mm fits a 1U
rack (44.45 mm) and leaves about 6 mm above the RJ45.

| Part | Size (mm) | Notes |
|---|---|---|
| Tray | 160 x 94 x 39.5 | Floor 2.5, walls 2.5, bosses start at Z = 10.5, cradle top at Z = 5.5 |
| Lid | 160 x 100 x 2.5 | Rests on walls, plates and bosses; top face at Z = 42 |
| Front and back plates | 160 x 39.5 x 3.0 each | Separate flat plates, slide on from outside over the connectors |
| Rack ears (optional) | 169.8 x 43.66 x 4.0 each | Bolt in front of the front plate, share its screws |

Case coordinates: X runs left to right when you look at the front panel,
Y runs front to back, Z is up.

- **Board position:** 142 x 92 x 1.6 mm, spans X 9..151 and Y 4..96.
  Board bottom at Z = 5.5, board top at Z = 7.1.
  Board edges sit 1 mm behind the plate inner faces.
- **Corner bosses:** X 0..8 and 152..160, Y 3..14 and 86..97. The gap
  between the bosses is 144 mm, so the board (142 mm) drops straight down
  between them with 1 mm clearance each side.
- **Corner cradles:** supports under the four corners of the board (top at
  Z = 5.5, 2 mm under the board edge, 10 mm long).
- **Clamp pads:** two small pads on the inner face of each plate lie over
  the front/back board edge (Z 7.3..8.5, 0.2 mm above the board top,
  1.4 mm over the board). They hold the board down when the plates are on.
- **Assembly order:** plates slide on after the board is in the tray.
  Connectors pass through the plate cutouts; clamp pads pass over the
  board top. Nothing needs to bend.
- **Antenna:** the ESP32 antenna is at the left edge of the case when you
  look at the front panel (case X ~ 9, Y 21..70). There are no bosses,
  screws or vents in this zone. Keep metal parts out of it.

### Assembly sequence

1. Print the front and back plates first. Check them against the PCB and
   the real connectors (see "Open items" below). Fix the cutouts in
   `make_case.py` before you print the rest.
2. Print the tray, the lid and (if needed) two rack ears.
3. Lower the PCB straight down into the tray between the four corner
   bosses. It rests on the four corner cradles.
4. Fit the front plate over the front connectors. Press it on until it
   touches the tray and bosses. Fit 2 x M3 x 10 screws.
5. Fit the back plate the same way. Fit 2 x M3 x 10 screws.
6. Fit the lid. Fit 4 x M3 x 10 screws.
7. To remove the board: remove lid and both plates, then lift the board
   straight up.

![Open case](preview/assembly_open.png)

## Printing

- Material: PETG. 0.2 mm layers, 0.4 mm nozzle, 3 walls, 4 top/bottom
  layers, 20 to 25 % infill.
- Rack ears: 5 walls and 50 % or more infill. They carry the whole unit.
- All STLs are already flat on the bed:
  - tray: floor down, open side up
  - lid: inner face down, vents and counterbores up
  - plates: outer face down, clamp pads up
  - rack ears: flat, 4 mm high
- No supports needed. The 8 horizontal pilot holes (2.5 mm) in the tray
  bosses may need a quick clean-up with a 2.5 mm drill bit.
- Print the plates first: they take little filament and show if the
  cutouts fit.

## Screws

| Screw | Qty | Use |
|---|---|---|
| M3 x 10 pan head, self-tapping (for plastic) | 8 | 4 per end plate (2 left, 2 right) |
| M3 x 10 pan head, self-tapping (for plastic) | 4 | Lid, 4 corners |
| M3 x 14 pan head, self-tapping (for plastic) | 4 | Only with rack ears: through ear + front plate, replaces the 4 front-plate M3 x 10 screws |

- Boss pilot holes: 2.5 mm diameter, 7.5 mm deep, in PETG. Tighten by
  hand; do not over-torque.
- Plate and lid holes: 3.4 mm clearance, 6.0 mm counterbore (1.8 mm deep
  in plates, 1.6 mm deep in lid).
- Ear holes: 3.4 mm clearance, no counterbore (the screw head sits on
  the front face of the ear, in the open space between the rack rails).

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
| J1 | USB-C | 14.41 | 136.59 | 1.60 * | Rounded slot 13.0 x 7.0, r 2.0 | No 3D model file in the KiCad library. Body 8.94 x 3.16 (HRO drawing); centre height assumed. Check the plug overmould |
| J10 | K1 3.5 mm mic jack | 34.16 | 116.84 | 2.50 | Hole 7.0 | CUI SJ1-3523N 3D model: nose 6.0, centre 2.5 above PCB |
| J10 | K1 2.5 mm speaker jack | 45.66 | 105.34 | 2.50 | Hole 7.0 | SameSky SJ1-2503A 3D model: front 4.0 to 4.5, centre 2.5 above PCB |
| RV1 | Volume pot | 97.66 | 53.34 | 6.50 | Rounded slot 8.2 x 10.6, r 1.0 | Alps RK09K 3D model: shaft 6.0, centre 6.5 above PCB. The front bracket (7.4 x 9.8) reaches 2 mm past the board edge, so it comes 1 mm into the plate |
| D6 | Green LED (light pipe) | 122.91 | 28.09 | 3.85 * | Hole 3.3 | No 3D model. Lens 3 mm, centre 3.85 above PCB (SLP3.0 footprint description). Check the pipe length |
| D5 | Red LED (light pipe) | 127.91 | 23.09 | 3.85 * | Hole 3.3 | Same as D6 |

![Front panel](preview/front_panel.png)

Green line: PCB edge (Z 5.5..7.1) as seen through the real front panel.

### Back plate

| Ref | Part | PCB x | Case X | Height above PCB | Cutout | Basis |
|---|---|---|---|---|---|---|
| J2 | DC jack 5.5 x 2.1 mm | 11.20 | 139.80 | 5.50 | Hole 7.5 | DC-5520 3D model: centre 5.5 above PCB. Note: the model jack face is at case Y 91.8, 5.2 mm behind the plate inner face (Y 97) |
| J3 | Dual mini-DIN-6 (Kycon KMDGX) | 38.64 | 112.36 | 14.20 * | Rounded slot 14.6 x 28.0, r 2.0 (spans 0.2..28.2 above PCB) | No 3D model. Body 14 mm wide (Kycon drawing); height assumed |
| J8 | CAT 3.5 mm jack (PJ-313D) | 95.16 | 55.84 | 2.50 | Hole 6.5 | PJ-313D 3D model: nose 5.0, centre 2.55 above PCB (model face at Y 98.5, 1.5 mm into the plate) |
| SW2 | CONFIG button | 111.41 | 39.59 | 3.50 * | Hole 4.6 | No 3D model. README: button 4 to 4.5 mm, about 3.5 above PCB |
| J12/J13 | RJ45 on WIZ850io | ~127.4 | 23.60 | 16.94 * | Rounded slot 16.2 x 14.0, r 1.2 | Plug-in module (not on the PCB). WIZnet drawing: opening 14 high, centre 16.9 above PCB; module centre X assumed halfway between the socket rows |

![Back panel](preview/back_panel.png)

### Open items

1. **No physical print or test fit has been done.** The script checks the
   model only (see below).
2. The K1, volume pot and CAT cutouts were changed to match the 3D models
   in the project. The earlier trial values (K1 centre 4.5 mm, pot hole
   Ø6.8) did not fit those models.
3. Check these cutouts with real samples: USB-C centre height and plug
   overmould (J1); mini-DIN window height (J3); CONFIG button height
   (SW2); LED light pipe length (D5, D6); RJ45 window position on the
   real WIZ850io module.
4. DC jack J2: the project 3D model sits 5.2 mm behind the back plate
   inner face (jack face at case Y 91.8). The footprint and the 3D model
   do not agree. Check the real jack position on the board, and check
   that the plug barrel reaches through the Ø7.5 hole.
5. The PCB was read from `hardware/kicad/allstar_node.kicad_pcb` with the
   PCB kept as-is. If the PCB layout moves, update the X/Y values in
   `make_case.py` (case X = 151 - PCB x, case Y = 4 + PCB y).

## Optional 1U rack ears

![Rack ears fitted](preview/assembly_ears.png)

- Print `stl/rack_ear.stl` twice. The same part fits left and right; flip
  it over for the other side.
- Ear size: 169.8 x 43.66 x 4.0 mm. Installed, the case plus both ears is
  482.6 mm wide (19 inch) and 43.66 mm high (1U); it extends 0.83 mm above
  and below the 42 mm case.
- Rack holes: 3 per ear, 7.4 mm diameter, 8.75 mm from the outer end, at
  5.95, 21.83 and 37.70 mm from the ear bottom. Hole centres are
  465.1 mm apart (standard 19 inch rack, 1U).
- Fit: remove the 2 front-plate screws on one side. Put the ear in front
  of the front plate (its inner end covers the outer 8.5 mm of the
  plate). Fit 2 x M3 x 14 screws through the ear and plate into the
  bosses. Repeat on the other side.
- The ears are plastic. Keep heavy cable bundles supported separately so
  the ears do not carry cable loads.

![19 inch front](preview/rack_front.png)

## More previews

| | |
|---|---|
| ![Tray](preview/tray.png) | ![Lid](preview/lid.png) |
| ![Exploded view](preview/exploded.png) | ![Rack ear](preview/rack_ear.png) |
| ![Rear view](preview/assembly_back.png) | ![Closed case, front](preview/assembly.png) |

## PCA inside the case (renders)

These renders show the populated PCB in the tray. The lid is off so you
can see the board. The first image in each row has both plates fitted,
the second has the plates removed.

| Front view, plates on | Front view, plates off |
|---|---|
| ![PCA, front, plates on](preview/pcb_front_panels.png) | ![PCA, front, plates off](preview/pcb_front_open.png) |
| **Back view, plates on** | **Back view, plates off** |
| ![PCA, back, plates on](preview/pcb_back_panels.png) | ![PCA, back, plates off](preview/pcb_back_open.png) |

![PCA in tray, top view](preview/pcb_top_open.png)

How these renders were made:

- The board and parts come from `kicad-cli pcb export glb` of
  `hardware/kicad/allstar_node.kicad_pcb` (DNP parts left out), placed in
  the same case coordinates as the plates.
- Parts without a 3D model in the project or the KiCad library are simple
  box or cylinder placeholders in the renders: USB-C (J1), dual mini-DIN
  (J3), CONFIG button (SW2), fuses F1/F2, slide switches SW3/SW4, the two
  LED light pipes, and the plug-in WIZ850io module with its RJ45 (the PCB
  has only the two sockets).
- The renders show the geometry only. They are not a fit test.

## Rebuild the STL files

```
python -m pip install manifold3d
python hardware/enclosure/make_case.py
```

The script writes the 5 STL files to `hardware/enclosure/stl/` and runs
model checks. Expected output ends with `checks passed: 112`.

Checks in the script:

- Each part is one manifold solid with the expected bounding box.
- Assembled parts do not collide (tray, lid, plates, ears).
- The PCB envelope is clear; the board drops straight down between the
  bosses onto the cradles (144 mm gap for the 142 mm board).
- Every cutout, screw hole and vent slot is open; cutouts keep at least
  2 mm to the plate edge.
- Tray pilots, plate holes, lid holes and ear holes line up.
- No bosses or lid screws in the antenna zone.
- Each STL is flat on Z = 0 and keeps its volume.

## Preview images

The images in `preview/` are simple software renders of the STL files.
They show the geometry only, not print quality.
