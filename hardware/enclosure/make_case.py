#!/usr/bin/env python3
"""ESP32 AllStar node case: 3D-printable parts generator.

Parts (all in mm, STL files lie flat on Z = 0 in print orientation):
  tray.stl                 floor + side walls + corner bosses + PCB side rails
                           (holds the current PCB, no mounting holes needed)
  tray_mounting_holes.stl  same tray with 4 screw standoffs instead of rails
                           (only for a PCB with the 4 M3 holes listed below)
  lid.stl                  top cover with 4 screws and vent slots
  panel_front.stl          front plate (USB-C, K1 jacks, volume pot, LEDs)
  panel_back.stl           back plate  (DC jack, dual mini-DIN, CAT, RJ45)
  rack_ear.stl             1U 19-inch rack ear (print 2x; same part left and right)

Case coordinates (right-handed, mm):
  X 0..160  left -> right (case X = 151 - PCB x, see note below)
  Y 0..97.6 front -> back  (case Y = 2.8 + PCB y; board front edge at Y = 2.8)
  Z 0..43.66 bottom -> top  (board bottom at Z = 5.5, board top at Z = 7.1)

Note: KiCad uses X right / Y down on screen, which is a left-handed 2D frame.
Using case X = 151 - PCB x and case Y = 2.8 + PCB y gives a true (not mirrored)
right-handed 3D copy of the board.  All positions below are in case X/Y/Z.

How the board is held (tray.stl): a rail runs along the inside of each side
wall.  Each rail has a slot at board height: a ledge under the board edge and
a lip over it.  The board slides in from the back (back plate off) until it
touches the front plate.  The back plate closes the other end (0.3 mm play
each way).  The board is held in X, Y and Z with no
screws and no PCB changes.

Needs manifold3d:  python -m pip install manifold3d
Run from any folder:  python make_case.py
"""

import math
import os
import struct
import sys

try:
    import manifold3d as mf
except ImportError:
    sys.exit("manifold3d is not installed.  Run: python -m pip install manifold3d")

M = mf.Manifold
CS = mf.CrossSection

# ----------------------------------------------------------------------------
# Parameters
# ----------------------------------------------------------------------------
W = 160.0          # case width  (X): 142 board + 2 x 1.0 gap + 2 x 8.0 bosses
H = 43.66          # case height (Z) = 1U panel height (44.45 - 0.79), same as the rack ears

WALL = 2.5         # side wall thickness
FLOOR = 2.5        # floor thickness
PLATE_T = 2.5      # front/back plate thickness
LID_T = 2.5        # lid thickness
PLATE_H = H - LID_T              # 39.5: walls, bosses and plates stop under the lid

PCB_X0 = 9.0       # PCB left edge (X); PCB is 142 x 92, spans X 9..151
PLATE_GAP = 0.3    # play between the board front/back edge and the plate inner face;
                   # the plates themselves stop the board in Y
PCB_Y0 = PLATE_T + PLATE_GAP     # 2.8: PCB front edge (Y)
PCB_W = 142.0
PCB_D = 92.0
D = PCB_D + 2 * PCB_Y0           # 97.6: case depth (Y)
TRAY_Y0, TRAY_Y1 = PLATE_T, D - PLATE_T   # tray spans Y 2.5..95.1 between the plates
PCB_Z = 5.5        # PCB bottom
PCB_T = 1.6        # PCB thickness
PCB_TOP = PCB_Z + PCB_T          # 7.1

# Corner bosses (hold plate screws, lid screws and rack-ear screws).
# They stand on the floor (no overhang to print) and sit fully beside the board.
BOSS_Z0 = 0.0
BOSS_XL0, BOSS_XL1 = 0.0, 8.0      # left bosses: fully outside the board (X <= 8)
BOSS_XR0, BOSS_XR1 = 152.0, 160.0  # right bosses: fully outside the board (X >= 152)
BOSS_YF0, BOSS_YF1 = TRAY_Y0, 20.0     # front bosses (deep enough for the ear screws)
BOSS_YB0, BOSS_YB1 = TRAY_Y1 - 11.0, TRAY_Y1    # back bosses

# Screws (all M3 self-tapping into 2.5 mm pilot holes)
SCREW_X = [4.5, 155.5]             # left, right
PLATE_SCREW_Z = [13.5, 34.5]       # front/back plate screws (2 per side)
LID_SCREW_Y = [TRAY_Y0 + 9.5, TRAY_Y1 - 9.5]         # lid screws (2 per side)
PILOT_R = 1.25                     # 2.5 mm pilot for M3 self-tapping screw
PILOT_DEPTH = 7.5                  # boss pilot depth
PLATE_HOLE_R = 1.7                 # 3.4 mm clearance hole
CB_R = 3.0                         # 6.0 mm counterbore for M3 pan head
PLATE_CB_DEPTH = 1.8               # counterbore depth in 3 mm plate
LID_CB_DEPTH = 1.6                 # counterbore depth in 2.5 mm lid

# PCB side rails (tray.stl).  Cross-section of the left rail, looking from the front:
#
#        wall | body |  lip  (over board top, Z 7.4..9.4)
#             |      |=======
#             |      |   <- slot: board edge goes here (Z 5.5..7.4, X 8.3..)
#             |      |=======  ledge (under board, top at Z 5.5)
#        floor ---------------
RAIL_X_IN = 1.5                    # rails overlap the wall so the union is solid
RAIL_BODY_X = 8.3                  # slot bottom: 0.7 mm beside the board edge (X 9)
RAIL_LEDGE_X = 11.0                # ledge reaches 2.0 mm under the board
RAIL_LIP_X = 10.2                  # lip reaches 1.2 mm over the board top
RAIL_SLOT_Z1 = 7.4                 # slot top: 0.3 mm above the board top
RAIL_TOP_Z = 9.4                   # top of rail and lip (lip 2 mm thick)
# Lip gap over the ESP32-S3 module: the module reaches the left board edge
# at case Y 36.4..54.4 and stands 3.1 mm tall.  No lip there (the ledge stays).
RAIL_LIP_GAP_LEFT_Y = (32.0, 59.0)

# Optional mounting-hole tray (tray_mounting_holes.stl): 4 x M3 holes in the PCB.
# PCB coordinates (mm from the board's top-left corner in KiCad, board origin
# 51.39, 27.7 on the sheet).  All four spots have no footprint courtyard and no
# track within 3.5 mm on the current layout.
PCB_HOLES = [(4.0, 4.0), (138.0, 4.0), (17.0, 88.0), (138.0, 88.0)]
STANDOFF_R = 3.5                   # 7 mm standoff under the board
STANDOFF_PILOT_DEPTH = 4.5         # M3 x 6 self-tapping screw: 4.4 mm in plastic



# Lid vent slots (rounded slots, all the way through)  (center X, center Y, width, length)
VENTS = (
    [(125.0, 51.8, 3.0, 34.0), (130.0, 51.8, 3.0, 34.0),
     (135.0, 51.8, 3.0, 34.0), (140.0, 51.8, 3.0, 34.0)] +         # power area
    [(49.3, 19.8, 2.8, 18.0), (52.3, 19.8, 2.8, 18.0),
     (55.3, 19.8, 2.8, 18.0)]                                      # LM386 amp
)

# Front panel cutouts.  X = case X, z = height above PCB top (converted to case Z).
# Shapes: ("circle", x, z, d) or ("rrect", x, z, w, h, r)
# PROVISIONAL values are marked; check them with real parts before final print.
FRONT_CUTS = [
    ("rrect", 136.59, 1.65, 9.6, 3.9, 1.0),   # USB-C: close fit round the 8.94 x 3.2 shell (face 2.27 behind the outer face)
    ("circle", 103.90, 2.55, 6.3),            # K1 3.5 mm jack: round nose 6.0 (CUI model)
    ("circle", 92.40,  2.50, 4.3),            # K1 2.5 mm jack: round nose 4.0 (SameSky model)
    ("circle", 53.34, 10.00, 7.0),           # volume pot: Bourns PTV09A-2020F-A103, 6.0 shaft, centre 10.0 above PCB
    ("circle", 30.64, 3.85, 3.3),             # green LED (light pipe)
    ("circle", 25.64, 3.85, 3.3),             # red LED (light pipe)
    ("circle", 16.64, 4.00, 4.6),             # CONFIG button: SKHH actuator 3.3 sq, 2.25 mm from the footprint origin (LCSC C139764 model)
]

# Back panel cutouts (same format)
BACK_CUTS = [
    ("circle", 139.80, 5.50, 7.5),            # DC jack (height PROVISIONAL)
    ("rrect", 112.36, 14.00, 14.6, 28.4, 0.5),# dual mini-DIN stacked window (approx. model: 14 x 27.5 from the PCB up)
    ("circle", 55.89, 2.55, 6.3),             # CAT 3.5 mm jack: CUI SJ1-3523N, same as the K1 mic jack (round nose 6.0)
    ("rrect", 23.73, 16.94, 16.6, 14.0, 1.2), # RJ45 on WIZ850io (PROVISIONAL)
]

# Pockets in the plate INNER face (print face up, so no supports): room for a
# part body that reaches past the board edge into the plate.
# ("pocket", x, z above PCB top, w, h, depth from the inner face)
FRONT_POCKETS = [
    ("pocket", 103.90, 2.50, 9.6, 5.6, 1.0),   # K1 3.5 mm jack: 9.0 x 5.0 body step reaches 0.7 into the plate (CUI model)
    ("pocket", 92.40,  2.25, 4.4, 4.9, 1.7),   # K1 2.5 mm jack: 4.0 x 4.5 nose base from the PCB up, 1.0 behind the outer face
]
BACK_POCKETS = [
    ("pocket", 55.89, 2.50, 9.6, 5.6, 1.0),   # CAT 3.5 mm jack: 9.0 x 5.0 body step reaches 0.7 into the plate (CUI model)
]

# Recesses in the plate OUTER face (print face down: the step over the recess
# is a short bridge).  ("recess", x, z above PCB top, w, h, r, depth from the outer face)
FRONT_RECESSES = [
    ("recess", 136.59, 1.65, 12.8, 6.8, 2.0, 1.9),  # USB-C: plug overmould reaches in; 0.6 mm lip frames the port
]

# Front speaker (Jonny 2026-12-17): same part as the RTB-1, a 25 mm round
# speaker (8 ohm, 1 W, 4.4 mm thick, 80 mm leads to a 1.25 mm 2-pin plug, ring
# of double-sided tape on its front rim).  It is taped to the back of the front
# plate behind a honeycomb grille, about centred, and located by three ribs.
SPK_D, SPK_T = 25.0, 4.4
SPK_X = 76.0                       # case X of the centre: 4 mm off the plate centre, clear of the K1 2.5 mm jack
SPK_Z = 23.0                       # case Z of the centre: bottom 3.4 mm above the board top
SPK_FIT = 0.2                      # radial gap to the ribs
SPK_RIB_L, SPK_RIB_W, SPK_RIB_H = 7.0, 1.2, 3.0   # rib length along the rim, thickness, height off the plate
SPK_RIB_ANG = (90.0, 210.0, 330.0) # where each rib touches the rim (degrees, 0 = right, 90 = up)
GRILLE_D = 18.0                    # honeycomb holes inside this circle
GRILLE_HEX = 2.2                   # hexagon across flats
GRILLE_WALL = 0.7                  # wall between hexagons

# 1U 19-inch rack ear: a stiff channel (front face + top and bottom flanges +
# two webs) that bolts to the SIDE of the case, not to the front plate.
# Print face-down: the flanges and webs stand straight up, so no supports.
# One part fits both sides (it is symmetric top to bottom; turn it over).
RACK_W = 482.6                     # 19 inch
RACK_OPENING = 450.0               # clear width between the rack rails
EAR_SPAN = (RACK_W - W) / 2.0      # 161.3: case side to outer end of the ear
EAR_H = 43.66                      # 1U panel height (44.45 - 0.79)
EAR_Z0 = (H - EAR_H) / 2.0         # -0.83: centred on the case height
EAR_FACE_T = 4.0                   # front face, flush with the front plate face (Y 0..4)
EAR_DEPTH = 26.0                   # channel depth at the case (side flange reaches back to Y 26)
EAR_TIP_DEPTH = 8.0                # channel depth at the rack end (tapered to save filament)
EAR_FLANGE_T = 3.0                 # top/bottom flange, webs and side flange thickness
EAR_RAIL_X = -(RACK_OPENING - W) / 2.0 + 2.0   # -143: flanges stop 2 mm short of the rack rail
EAR_MID_WEB_X = -72.0              # middle stiffening web (left ear coordinates)
EAR_SCREW_Y = 17.0                 # case screws through the side flange into the front boss
EAR_SCREW_Z = [H / 2.0 - 10.5, H / 2.0 + 10.5]   # 10.5 and 31.5: symmetric, so one part fits both sides
RACK_HOLE_U = 8.75                 # rack hole centre from the outer end (465.1 mm centres)
RACK_HOLE_Z = [EAR_Z0 + 5.95, EAR_Z0 + 37.71]   # EIA 1U holes (6.35 and 38.1 above the U)
RACK_SLOT_W, RACK_SLOT_H = 10.0, 7.0            # horizontal slot, fits M5/M6/10-32 rack screws

STL_DIR = os.path.join(os.path.dirname(os.path.abspath(__file__)), "stl")

# ----------------------------------------------------------------------------

# ----------------------------------------------------------------------------
# Helpers
# ----------------------------------------------------------------------------
def box(x0, y0, z0, x1, y1, z1):
    """Axis-aligned box."""
    return M.cube([x1 - x0, y1 - y0, z1 - z0]).translate([x0, y0, z0])


def cyl_y(cx, cz, r, y0, y1, quality=64):
    """Cylinder with axis along Y, centered at (cx, *, cz), from y0 to y1."""
    # rotate -90 about X turns the +Z axis into +Y: (x, y, z) -> (x, z, -y)
    return (M.cylinder(height=(y1 - y0), radius_low=r, quality=quality)
            .rotate([-90.0, 0.0, 0.0])
            .translate([cx, y0, cz]))


def circle_cs(cx, cy, r, quality=64):
    return CS.circle(r, quality).translate([cx, cy])


def rrect_cs(cx, cy, w, h, r):
    """Rounded rectangle cross-section, centered at (cx, cy)."""
    if r <= 0:
        return CS.square([w, h], center=True).translate([cx, cy])
    parts = []
    if w - 2 * r > 1e-9:
        parts.append(CS.square([w - 2 * r, h], center=True))
    if h - 2 * r > 1e-9:
        parts.append(CS.square([w, h - 2 * r], center=True))
    dx, dy = w / 2 - r, h / 2 - r
    for sx in (-1, 1):
        for sy in (-1, 1):
            c = CS.circle(r, 48)
            if dx:
                c = c.translate([sx * dx, 0.0])
            if dy:
                c = c.translate([0.0, sy * dy])
            parts.append(c)
    out = parts[0]
    for p in parts[1:]:
        out = out + p
    return out.translate([cx, cy])


def cut_to_cs(cut):
    """Convert a cutout tuple (case X, z above PCB) to a CS shape in (X, Z)."""
    kind = cut[0]
    if kind == "circle":
        _, x, zab, d = cut
        return circle_cs(x, PCB_TOP + zab, d / 2.0)
    if kind == "rrect":
        _, x, zab, w, h, r = cut
        return rrect_cs(x, PCB_TOP + zab, w, h, r)
    raise ValueError(cut)


def stl_write(path, man):
    """Write a binary STL from a Manifold."""
    mesh = man.to_mesh()
    verts = mesh.vert_properties[:, :3]
    tris = mesh.tri_verts
    with open(path, "wb") as f:
        header = b"ESP32 AllStar case - generated by make_case.py"
        f.write(header.ljust(80, b" "))
        f.write(struct.pack("<I", len(tris)))
        for tri in tris:
            a, b, c = verts[tri[0]], verts[tri[1]], verts[tri[2]]
            nx = (b[1] - a[1]) * (c[2] - a[2]) - (b[2] - a[2]) * (c[1] - a[1])
            ny = (b[2] - a[2]) * (c[0] - a[0]) - (b[0] - a[0]) * (c[2] - a[2])
            nz = (b[0] - a[0]) * (c[1] - a[1]) - (b[1] - a[1]) * (c[0] - a[0])
            ln = math.sqrt(nx * nx + ny * ny + nz * nz)
            if ln > 0:
                nx, ny, nz = nx / ln, ny / ln, nz / ln
            f.write(struct.pack("<12fH", nx, ny, nz,
                                float(a[0]), float(a[1]), float(a[2]),
                                float(b[0]), float(b[1]), float(b[2]),
                                float(c[0]), float(c[1]), float(c[2]), 0))



def cyl_x(cy, cz, r, x0, x1, quality=48):
    """Cylinder with axis along X, centered at (*, cy, cz), from x0 to x1."""
    return (M.cylinder(height=(x1 - x0), radius_low=r, quality=quality)
            .rotate([0.0, 90.0, 0.0])
            .translate([x0, cy, cz]))


def mirror_x(m):
    """Mirror a part about the case centre plane X = W / 2."""
    return m.mirror([1.0, 0.0, 0.0]).translate([W, 0.0, 0.0])


def pcb_to_case(px, py):
    return (PCB_X0 + PCB_W - px, PCB_Y0 + py)


# ----------------------------------------------------------------------------
# Parts
# ----------------------------------------------------------------------------
def build_tray_shell():
    """Floor, side walls, corner bosses and all screw pilots (shared by both trays)."""
    floor = box(0.0, TRAY_Y0, 0.0, W, TRAY_Y1, FLOOR)
    walls = (box(0.0, TRAY_Y0, 0.0, WALL, TRAY_Y1, PLATE_H) +
             box(W - WALL, TRAY_Y0, 0.0, W, TRAY_Y1, PLATE_H))
    bosses = (box(BOSS_XL0, BOSS_YF0, BOSS_Z0, BOSS_XL1, BOSS_YF1, PLATE_H) +
              box(BOSS_XL0, BOSS_YB0, BOSS_Z0, BOSS_XL1, BOSS_YB1, PLATE_H) +
              box(BOSS_XR0, BOSS_YF0, BOSS_Z0, BOSS_XR1, BOSS_YF1, PLATE_H) +
              box(BOSS_XR0, BOSS_YB0, BOSS_Z0, BOSS_XR1, BOSS_YB1, PLATE_H))
    return floor + walls + bosses


def tray_pilots():
    """8 plate-screw pilots (along Y), 4 lid-screw pilots (along Z), 4 ear pilots (along X)."""
    cuts = []
    for x in SCREW_X:
        for z in PLATE_SCREW_Z:
            cuts.append(cyl_y(x, z, PILOT_R, TRAY_Y0, TRAY_Y0 + PILOT_DEPTH))            # front
            cuts.append(cyl_y(x, z, PILOT_R, TRAY_Y1 - PILOT_DEPTH, TRAY_Y1))          # back
        for y in LID_SCREW_Y:
            cuts.append(M.cylinder(height=PILOT_DEPTH + 1.0, radius_low=PILOT_R, quality=48)
                        .translate([x, y, PLATE_H - PILOT_DEPTH]))
    for z in EAR_SCREW_Z:
        cuts.append(cyl_x(EAR_SCREW_Y, z, PILOT_R, -1.0, PILOT_DEPTH))            # left side
        cuts.append(cyl_x(EAR_SCREW_Y, z, PILOT_R, W - PILOT_DEPTH, W + 1.0))     # right side
    return cuts


def build_rail_left():
    """Left PCB rail with its slot; the right rail is its mirror image."""
    body = box(RAIL_X_IN, TRAY_Y0, FLOOR - 0.5, RAIL_BODY_X, TRAY_Y1, RAIL_TOP_Z)
    ledge = box(RAIL_X_IN, TRAY_Y0, FLOOR - 0.5, RAIL_LEDGE_X, TRAY_Y1, PCB_Z)
    lip = box(RAIL_X_IN, TRAY_Y0, RAIL_SLOT_Z1, RAIL_LIP_X, TRAY_Y1, RAIL_TOP_Z)
    return body + ledge + lip


def build_tray():
    """Tray with PCB side rails: holds the current PCB, no mounting holes needed."""
    left = build_rail_left()
    gap = box(RAIL_BODY_X + 0.01, RAIL_LIP_GAP_LEFT_Y[0], RAIL_SLOT_Z1 - 0.01,
              RAIL_LIP_X + 1.0, RAIL_LIP_GAP_LEFT_Y[1], RAIL_TOP_Z + 1.0)
    left = left - gap                      # no lip over the ESP32 module (left side only)
    tray = build_tray_shell() + left + mirror_x(build_rail_left())
    for c in tray_pilots():
        tray = tray - c
    return tray


def build_tray_holes():
    """Tray with 4 screw standoffs: needs the 4 M3 holes (PCB_HOLES) in the PCB."""
    tray = build_tray_shell()
    for (px, py) in PCB_HOLES:
        x, y = pcb_to_case(px, py)
        tray = tray + (M.cylinder(height=PCB_Z - 0.5, radius_low=STANDOFF_R, quality=48)
                       .translate([x, y, 0.5]))
    cuts = tray_pilots()
    for (px, py) in PCB_HOLES:
        x, y = pcb_to_case(px, py)
        cuts.append(M.cylinder(height=STANDOFF_PILOT_DEPTH + 1.0, radius_low=PILOT_R, quality=48)
                    .translate([x, y, PCB_Z - STANDOFF_PILOT_DEPTH]))
    for c in cuts:
        tray = tray - c
    return tray


def build_lid():
    lid = box(0.0, 0.0, H - LID_T, W, D, H)
    cuts = []
    for x in SCREW_X:
        for y in LID_SCREW_Y:
            cuts.append(M.cylinder(height=LID_T + 2.0, radius_low=PLATE_HOLE_R, quality=48)
                        .translate([x, y, H - LID_T - 1.0]))
            cuts.append(M.cylinder(height=LID_CB_DEPTH + 1.0, radius_low=CB_R, quality=48)
                        .translate([x, y, H - LID_CB_DEPTH]))
    for (cx, cy, w, l) in VENTS:
        slot = rrect_cs(cx, cy, w, l, w / 2.0)
        cuts.append(M.extrude(slot, LID_T + 2.0).translate([0.0, 0.0, H - LID_T - 1.0]))
    for c in cuts:
        lid = lid - c
    return lid


def grille_cs():
    """Honeycomb holes (whole hexagons inside GRILLE_D) in the plate's (X, Z) frame."""
    pitch = GRILLE_HEX + GRILLE_WALL
    r_hex = GRILLE_HEX / math.sqrt(3.0)          # circumradius of a hexagon with flats GRILLE_HEX
    hexes = []
    n = int(GRILLE_D / pitch) + 2
    for j in range(-n, n + 1):
        zc = SPK_Z + j * pitch * math.sqrt(3.0) / 2.0
        for i in range(-n, n + 1):
            xc = SPK_X + (i + 0.5 * (j % 2)) * pitch
            if math.hypot(xc - SPK_X, zc - SPK_Z) + r_hex > GRILLE_D / 2.0:
                continue
            pts = [(xc + r_hex * math.cos(math.radians(30 + 60 * k)),
                    zc + r_hex * math.sin(math.radians(30 + 60 * k))) for k in range(6)]
            hexes.append(CS([pts]))
    out = hexes[0]
    for h in hexes[1:]:
        out = out + h
    return out, len(hexes)


def speaker_ribs():
    """The three locating ribs as boxes on the back of the front plate."""
    ribs = []
    R = SPK_D / 2.0 + SPK_FIT
    for a in SPK_RIB_ANG:
        u = (math.cos(math.radians(a)), math.sin(math.radians(a)))
        t = (-u[1], u[0])
        c = (SPK_X + u[0] * R, SPK_Z + u[1] * R)
        pts = [(c[0] - t[0] * SPK_RIB_L / 2, c[1] - t[1] * SPK_RIB_L / 2),
               (c[0] + t[0] * SPK_RIB_L / 2, c[1] + t[1] * SPK_RIB_L / 2),
               (c[0] + t[0] * SPK_RIB_L / 2 + u[0] * SPK_RIB_W, c[1] + t[1] * SPK_RIB_L / 2 + u[1] * SPK_RIB_W),
               (c[0] - t[0] * SPK_RIB_L / 2 + u[0] * SPK_RIB_W, c[1] - t[1] * SPK_RIB_L / 2 + u[1] * SPK_RIB_W)]
        area = sum(pts[i][0] * pts[(i + 1) % 4][1] - pts[(i + 1) % 4][0] * pts[i][1] for i in range(4))
        if area < 0:
            pts = pts[::-1]                                  # counter-clockwise for CrossSection
        rib = M.extrude(CS([pts]), SPK_RIB_H + 0.01).rotate([90.0, 0.0, 0.0])   # Y -(H)..0
        ribs.append(rib.translate([0.0, PLATE_T + SPK_RIB_H, 0.0]))
    return ribs


def speaker_envelope():
    """The speaker itself, taped to the back of the front plate (for checks and renders)."""
    return cyl_y(SPK_X, SPK_Z, SPK_D / 2.0, PLATE_T, PLATE_T + SPK_T)


def build_panel(front=True):
    cs = CS.square([W, PLATE_H])
    for cut in (FRONT_CUTS if front else BACK_CUTS):
        cs = cs - cut_to_cs(cut)
    if front:
        cs = cs - grille_cs()[0]
    # profile is in (X, Z); front plate Y 0..PLATE_T, back plate Y D-PLATE_T..D
    y0 = 0.0 if front else D - PLATE_T
    panel = M.extrude(cs, PLATE_T).rotate([90.0, 0.0, 0.0]).translate([0.0, y0 + PLATE_T, 0.0])
    inner = PLATE_T if front else D - PLATE_T          # Y of the inner face
    if front:
        for rib in speaker_ribs():
            panel = panel + rib
    cuts = []
    for (_, x, zab, w, h, depth) in (FRONT_POCKETS if front else BACK_POCKETS):
        prof = rrect_cs(x, PCB_TOP + zab, w, h, 0.5)
        pk = M.extrude(prof, depth + 1.0).rotate([90.0, 0.0, 0.0])   # Y -(depth+1)..0
        cuts.append(pk.translate([0.0, inner + 1.0, 0.0]) if front
                    else pk.translate([0.0, inner + depth, 0.0]))
    if front:
        for (_, x, zab, w, h, r, depth) in FRONT_RECESSES:
            pk = M.extrude(rrect_cs(x, PCB_TOP + zab, w, h, r), depth + 1.0).rotate([90.0, 0.0, 0.0])
            cuts.append(pk.translate([0.0, depth, 0.0]))                          # Y -1..depth
    for x in SCREW_X:
        for z in PLATE_SCREW_Z:
            cuts.append(cyl_y(x, z, PLATE_HOLE_R, y0 - 1.0, y0 + PLATE_T + 1.0))     # through
            if front:
                cuts.append(cyl_y(x, z, CB_R, -1.0, PLATE_CB_DEPTH))                 # outer counterbore
            else:
                cuts.append(cyl_y(x, z, CB_R, D - PLATE_CB_DEPTH, D + 1.0))
    for c in cuts:
        panel = panel - c
    return panel


def build_ear():
    """Left rack ear, in its installed place (case coordinates, X -161.3..0).

    Front face (Y 0..4) spans the full 1U height and carries the two rack
    slots.  Top and bottom flanges plus two webs form a stiff channel behind
    it; the channel tapers from 26 mm deep at the case to 8 mm at the rack end.  The side flange (X -3..0) sits against the case side wall and takes
    two M3 screws into the front boss.  Nothing is behind the rack rail zone
    (X < -143) except the face itself.
    """
    z0, z1 = EAR_Z0, EAR_Z0 + EAR_H
    t = EAR_FLANGE_T

    def depth_at(x):
        """Channel depth tapers from EAR_DEPTH at the case to EAR_TIP_DEPTH at the rack end."""
        f = (x - EAR_RAIL_X) / (0.0 - EAR_RAIL_X)
        return EAR_TIP_DEPTH + f * (EAR_DEPTH - EAR_TIP_DEPTH)

    face = box(-EAR_SPAN, 0.0, z0, 0.0, EAR_FACE_T, z1)
    plan = CS([[(EAR_RAIL_X, 0.0), (0.0, 0.0), (0.0, EAR_DEPTH), (EAR_RAIL_X, EAR_TIP_DEPTH)]])
    flange = M.extrude(plan, t)                              # trapezoid in X-Y, Z 0..t
    flanges = flange.translate([0.0, 0.0, z0]) + flange.translate([0.0, 0.0, z1 - t])
    webs = (box(EAR_RAIL_X, 0.0, z0, EAR_RAIL_X + t, depth_at(EAR_RAIL_X + t), z1) +
            box(EAR_MID_WEB_X, 0.0, z0, EAR_MID_WEB_X + t, depth_at(EAR_MID_WEB_X + t), z1) +
            box(-t, 0.0, z0, 0.0, EAR_DEPTH, z1))            # side flange against the case
    ear = face + flanges + webs
    cuts = []
    for z in EAR_SCREW_Z:
        cuts.append(cyl_x(EAR_SCREW_Y, z, PLATE_HOLE_R, -t - 1.0, 1.0))
    for z in RACK_HOLE_Z:
        slot = rrect_cs(-EAR_SPAN + RACK_HOLE_U, z, RACK_SLOT_W, RACK_SLOT_H, RACK_SLOT_H / 2.0)
        cuts.append(M.extrude(slot, EAR_FACE_T + 2.0).rotate([90.0, 0.0, 0.0])
                    .translate([0.0, EAR_FACE_T + 1.0, 0.0]))
    for c in cuts:
        ear = ear - c
    return ear


def ear_right(ear_left):
    """The same part turned over (180 degrees about Y) fits the right side."""
    return ear_left.rotate([0.0, 180.0, 0.0]).translate([W, 0.0, H])


def print_ready(parts):
    """Turn the assembled parts flat on Z = 0 for printing (proper rotations only)."""
    return {
        "tray": parts["tray"],
        "tray_mounting_holes": parts["tray_mounting_holes"],
        # lid: inner face on the bed, outer face and counterbores up
        "lid": parts["lid"].translate([0.0, 0.0, -(H - LID_T)]),
        # front plate: outer face on the bed
        "panel_front": (parts["panel_front"].rotate([90.0, 0.0, 0.0])
                        .translate([0.0, PLATE_H, 0.0])),
        # back plate: outer face on the bed
        "panel_back": (parts["panel_back"].rotate([-90.0, 0.0, 0.0])
                       .translate([0.0, 0.0, D])),
        # rack ear: front face on the bed, flanges and webs standing up
        "rack_ear": (parts["rack_ear"].rotate([90.0, 0.0, 0.0])
                     .translate([EAR_SPAN, EAR_Z0 + EAR_H, 0.0])),
    }


# ----------------------------------------------------------------------------
# Checks
# ----------------------------------------------------------------------------
def check(cond, msg, ok_list):
    if cond:
        ok_list.append(msg)
    else:
        print("FAIL: " + msg)
        raise SystemExit(1)


def hits(a, b):
    return (a ^ b).volume() > 1e-3


def run_checks(parts):
    # helper sanity: a Y cylinder must land where it is asked to
    bb = cyl_y(10.0, 20.0, 1.0, 3.0, 7.0).bounding_box()
    check(all(abs(a - b) < 1e-6 for a, b in zip(bb, (9.0, 3.0, 19.0, 11.0, 7.0, 21.0))),
          "cyl_y helper places its cylinder correctly", [])
    tray, tray_h, lid, front, back, ear = (parts[k] for k in
                                           ("tray", "tray_mounting_holes", "lid",
                                            "panel_front", "panel_back", "rack_ear"))
    ear_r = ear_right(ear)
    ok = []
    tol = 1e-3

    def same_bbox(m, exp):
        bb = m.bounding_box()
        return all(abs(a - b) < tol for a, b in zip(bb, exp))

    specs = {
        "tray": (tray, (0.0, TRAY_Y0, 0.0, W, TRAY_Y1, PLATE_H)),
        "tray_mounting_holes": (tray_h, (0.0, TRAY_Y0, 0.0, W, TRAY_Y1, PLATE_H)),
        "lid": (lid, (0.0, 0.0, PLATE_H, W, D, H)),
        "panel_front": (front, (0.0, 0.0, 0.0, W, PLATE_T + SPK_RIB_H, PLATE_H)),
        "panel_back": (back, (0.0, D - PLATE_T, 0.0, W, D, PLATE_H)),
        "rack_ear": (ear, (-EAR_SPAN, 0.0, EAR_Z0, 0.0, EAR_DEPTH, EAR_Z0 + EAR_H)),
    }
    for name, (m, exp) in specs.items():
        check(m.status() == mf.Error.NoError, name + " manifold status OK", ok)
        check(m.volume() > 1000.0, name + " volume > 1000 mm3 (%.1f)" % m.volume(), ok)
        check(len(m.decompose()) == 1, name + " is one solid", ok)
        check(same_bbox(m, exp), name + " bbox matches spec (%s)" % (m.bounding_box(),), ok)

    # assembled interference checks (both trays, both ears)
    for tname, t in (("tray", tray), ("tray_mounting_holes", tray_h)):
        for n2, b in (("front", front), ("back", back), ("lid", lid),
                      ("left ear", ear), ("right ear", ear_r)):
            check(not hits(t, b), "%s and %s do not collide" % (tname, n2), ok)
    for n1, a, n2, b in (("front", front, "back", back), ("front", front, "lid", lid),
                         ("back", back, "lid", lid), ("front", front, "left ear", ear),
                         ("front", front, "right ear", ear_r), ("lid", lid, "left ear", ear),
                         ("lid", lid, "right ear", ear_r), ("back", back, "left ear", ear)):
        check(not hits(a, b), "%s and %s do not collide" % (n1, n2), ok)

    # PCB envelope (board is a box; components are not modelled)
    board = box(PCB_X0, PCB_Y0, PCB_Z, PCB_X0 + PCB_W, PCB_Y0 + PCB_D, PCB_TOP)
    for name, m in (("tray", tray), ("tray_mounting_holes", tray_h), ("lid", lid),
                    ("panel_front", front), ("panel_back", back)):
        check(not hits(m, board), name + " does not hit PCB envelope", ok)

    # rails: the board is captured in X, Y and Z, and slides in from the back
    def moved(dx, dy, dz):
        return board.translate([dx, dy, dz])
    check(hits(tray, moved(0, 0, 0.5)), "rail lips stop the board lifting 0.5 mm", ok)
    check(hits(tray, moved(0, 0, -0.1)), "rail ledges carry the board", ok)
    check(hits(tray, moved(1.0, 0, 0)) and hits(tray, moved(-1.0, 0, 0)),
          "rails stop the board moving 1 mm sideways", ok)
    check(hits(front, moved(0, -PLATE_GAP - 0.1, 0)) and hits(back, moved(0, PLATE_GAP + 0.1, 0)),
          "front and back plates stop the board in Y (%.1f mm play each way)" % PLATE_GAP, ok)
    slide = box(PCB_X0, PCB_Y0, PCB_Z, PCB_X0 + PCB_W, 200.0, PCB_TOP)
    check(not hits(tray, slide), "board slides in from the back along the slots", ok)
    above = box(PCB_X0 + 2.0, PCB_Y0, PCB_TOP, PCB_X0 + PCB_W - 2.0, PCB_Y0 + PCB_D, H)
    check(not hits(tray, above), "nothing in the tray over the board (2 mm in from its sides)", ok)
    check(RAIL_TOP_Z - RAIL_SLOT_Z1 >= 2.0 and RAIL_LIP_X - RAIL_BODY_X <= 2.0,
          "rail lip is >= 2 mm thick and overhangs <= 2 mm (prints without supports)", ok)
    gap_probe = box(PCB_X0, RAIL_LIP_GAP_LEFT_Y[0] + 0.5, PCB_TOP + 0.01,
                    PCB_X0 + 1.5, RAIL_LIP_GAP_LEFT_Y[1] - 0.5, RAIL_TOP_Z + 1.0)
    check(not hits(tray, gap_probe), "no rail lip over the ESP32 module edge", ok)

    # mounting-hole tray: board drops in from the top onto the 4 standoffs
    drop_path = box(PCB_X0, PCB_Y0, PCB_Z + 0.01, PCB_X0 + PCB_W, PCB_Y0 + PCB_D, H)
    check(not hits(tray_h, drop_path), "mounting-hole tray: board drops straight in", ok)
    for (px, py) in PCB_HOLES:
        x, y = pcb_to_case(px, py)
        check(hits(tray_h, moved(0, 0, -0.1)), "standoffs carry the board", ok)
        probe = M.cylinder(height=STANDOFF_PILOT_DEPTH - 0.1, radius_low=PILOT_R - 0.25,
                           quality=32).translate([x, y, PCB_Z - STANDOFF_PILOT_DEPTH + 0.05])
        check(not hits(tray_h, probe), "standoff pilot at PCB (%.0f, %.0f) open" % (px, py), ok)
        check(PCB_X0 + 3.0 <= x <= PCB_X0 + PCB_W - 3.0 and PCB_Y0 + 3.0 <= y <= PCB_Y0 + PCB_D - 3.0,
              "PCB hole (%.0f, %.0f) is >= 3 mm from the board edge" % (px, py), ok)

    # every cutout is open through its panel
    for label, m, cuts, y0, y1 in (("front", front, FRONT_CUTS, -1.0, 6.0),
                                   ("back", back, BACK_CUTS, D - 7.0, D + 1.0)):
        for cut in cuts:
            x = cut[1]
            z = PCB_TOP + cut[2]
            if cut[0] == "circle":
                r = cut[3] / 2.0 - 0.6
            else:
                r = min(cut[3], cut[4]) / 2.0 - 0.6
            probe = cyl_y(x, z, r, y0, y1)
            check(not hits(m, probe), "%s cutout %s at (%.2f, %.2f) is open" % (label, cut[0], x, z), ok)
            if cut[0] == "circle":
                hw, hh = cut[3] / 2.0, cut[3] / 2.0
            else:
                hw, hh = cut[3] / 2.0, cut[4] / 2.0
            margin = min(x - hw, W - (x + hw), z - hh, PLATE_H - (z + hh))
            check(margin >= 2.0, "%s cutout at x=%.2f keeps >= 2 mm to plate edge (%.2f)" %
                  (label, x, margin), ok)

    # front speaker: grille open, ribs hold it, clear of the board, the tray and the cutouts
    spk = speaker_envelope()
    check(not hits(front, spk), "speaker fits between its ribs, against the front plate", ok)
    for name, m in (("tray", tray), ("tray_mounting_holes", tray_h), ("lid", lid)):
        check(not hits(m, spk), "speaker clears the %s" % name, ok)
    check(not hits(spk, board) and SPK_Z - SPK_D / 2.0 - PCB_TOP >= 3.0,
          "speaker sits %.1f mm above the board top" % (SPK_Z - SPK_D / 2.0 - PCB_TOP), ok)
    for r in (SPK_D / 2.0 + SPK_FIT + 0.4,):
        for k in range(12):
            a = math.radians(30 * k)
            probe = cyl_y(SPK_X + r * math.cos(a), SPK_Z + r * math.sin(a), 0.1, PLATE_T + 0.1, PLATE_T + SPK_T)
            if hits(front, probe):
                break
        else:
            raise SystemExit("FAIL: no rib around the speaker")
    ok.append("ribs touch the speaker rim")
    g, n_hex = grille_cs()
    check(n_hex >= 20, "speaker grille has %d holes" % n_hex, ok)
    for cut in FRONT_CUTS + FRONT_POCKETS:
        x, zab = cut[1], cut[2]
        half = cut[3] / 2.0
        check(abs(x - SPK_X) - half >= SPK_D / 2.0 + 1.0,
              "speaker keeps >= 1 mm from the cutout at x=%.2f" % x, ok)
    check(abs(SPK_X - W / 2.0) <= 5.0, "speaker is about centred on the front plate", ok)

    # plate pockets: open on the inner face, outer skin kept
    for label, m, pockets, inner, sgn in (("front", front, FRONT_POCKETS, PLATE_T, -1.0),
                                          ("back", back, BACK_POCKETS, D - PLATE_T, 1.0)):
        for (_, x, zab, w, h, depth) in pockets:
            z = PCB_TOP + zab
            y_open = inner + sgn * (depth - 0.05)
            probe = box(x - w / 2 + 1.2, min(inner, y_open), z - h / 2 + 1.2,
                        x + w / 2 - 1.2, max(inner, y_open), z + h / 2 - 1.2)
            check(not hits(m, probe), "%s pocket at x=%.2f is open %.1f mm deep" % (label, x, depth), ok)
            check(PLATE_T - depth >= 0.8, "%s pocket at x=%.2f keeps >= 0.8 mm skin" % (label, x), ok)
    for (_, x, zab, w, h, r, depth) in FRONT_RECESSES:
        z = PCB_TOP + zab
        probe = box(x - w / 2 + 1.0, 0.0, z - h / 2 + 1.0, x + w / 2 - 1.0, depth - 0.05, z + h / 2 - 1.0)
        check(not hits(front, probe), "front recess at x=%.2f is open %.1f mm deep" % (x, depth), ok)
        check(PLATE_T - depth >= 0.5, "front recess at x=%.2f keeps a >= 0.5 mm lip" % x, ok)

    # screw holes are open in every part, and pilot holes line up
    for t_name, t in (("tray", tray), ("tray_mounting_holes", tray_h)):
        for x in SCREW_X:
            for z in PLATE_SCREW_Z:
                check(not hits(t, cyl_y(x, z, PILOT_R - 0.25, TRAY_Y0 + 0.01, TRAY_Y0 + PILOT_DEPTH - 0.01)),
                      "%s front boss pilot at (%.1f, %.1f) open" % (t_name, x, z), ok)
                check(not hits(t, cyl_y(x, z, PILOT_R - 0.25, TRAY_Y1 - PILOT_DEPTH + 0.01, TRAY_Y1 - 0.01)),
                      "%s back boss pilot at (%.1f, %.1f) open" % (t_name, x, z), ok)
            for y in LID_SCREW_Y:
                check(not hits(t, M.cylinder(height=PILOT_DEPTH - 0.5, radius_low=PILOT_R - 0.25,
                                             quality=48).translate([x, y, PLATE_H - PILOT_DEPTH + 0.01])),
                      "%s lid boss pilot at (%.1f, %.1f) open" % (t_name, x, y), ok)
        for z in EAR_SCREW_Z:
            check(not hits(t, cyl_x(EAR_SCREW_Y, z, PILOT_R - 0.25, 0.01, PILOT_DEPTH - 0.01)),
                  "%s left ear pilot at Z %.1f open" % (t_name, z), ok)
            check(not hits(t, cyl_x(EAR_SCREW_Y, z, PILOT_R - 0.25, W - PILOT_DEPTH + 0.01, W - 0.01)),
                  "%s right ear pilot at Z %.1f open" % (t_name, z), ok)
    for x in SCREW_X:
        for z in PLATE_SCREW_Z:
            check(not hits(front, cyl_y(x, z, PLATE_HOLE_R - 0.2, 0.01, PLATE_T - 0.01)),
                  "front plate screw hole at (%.1f, %.1f) open" % (x, z), ok)
            check(not hits(back, cyl_y(x, z, PLATE_HOLE_R - 0.2, D - PLATE_T, D)),
                  "back plate screw hole at (%.1f, %.1f) open" % (x, z), ok)
        for y in LID_SCREW_Y:
            check(not hits(lid, M.cylinder(height=LID_T, radius_low=PLATE_HOLE_R - 0.2, quality=48)
                           .translate([x, y, H - LID_T + 0.01])),
                  "lid screw hole at (%.1f, %.1f) open" % (x, y), ok)

    # rack ears: 19 inch overall, rack holes on 465.1 mm centres, clear of the rails
    bb_l, bb_r = ear.bounding_box(), ear_r.bounding_box()
    check(abs((bb_r[3] - bb_l[0]) - RACK_W) < tol, "case + ears = %.1f mm (19 inch)" % (bb_r[3] - bb_l[0]), ok)
    check(abs(bb_l[5] - bb_l[2] - EAR_H) < tol, "ear height is 1U panel (%.2f mm)" % EAR_H, ok)
    hole_x_l = -EAR_SPAN + RACK_HOLE_U
    check(abs((W / 2.0 - hole_x_l) * 2.0 - 465.1) < 0.1,
          "rack hole centres 465.1 mm apart", ok)
    check(abs((RACK_HOLE_Z[1] - RACK_HOLE_Z[0]) - 31.75) < 0.05, "rack holes 31.75 mm apart (EIA 1U)", ok)
    for z in RACK_HOLE_Z:
        for e, xs in ((ear, hole_x_l), (ear_r, W - hole_x_l)):
            probe = cyl_y(xs, z, RACK_SLOT_H / 2.0 - 0.3, -1.0, EAR_FACE_T + 1.0)
            check(not hits(e, probe), "rack slot at X %.2f, Z %.2f open" % (xs, z), ok)
    rail_zone_l = box(-EAR_SPAN - 1.0, EAR_FACE_T + 0.01, -10.0, -(RACK_OPENING - W) / 2.0, 60.0, 60.0)
    check(not hits(ear, rail_zone_l), "nothing behind the ear face where the rack rail sits", ok)
    for z in EAR_SCREW_Z:
        check(not hits(ear, cyl_x(EAR_SCREW_Y, z, PLATE_HOLE_R - 0.2, -EAR_FLANGE_T - 0.5, 0.5)),
              "ear side-flange hole at Z %.1f open" % z, ok)
        check(not hits(ear_r, cyl_x(EAR_SCREW_Y, z, PLATE_HOLE_R - 0.2, W - 0.5, W + EAR_FLANGE_T + 0.5)),
              "turned-over ear hole lines up with right pilot at Z %.1f" % z, ok)
    check(abs(sum(EAR_SCREW_Z) / 2.0 - H / 2.0) < tol and abs(sum(RACK_HOLE_Z) / 2.0 - H / 2.0) < tol,
          "ear holes symmetric top to bottom: one part fits both sides", ok)

    # antenna keep-out: antenna is on the case left edge (case X ~9) at board
    # y 17.4..65.5 -> case Y 21.4..69.5.  It must stay plastic only (no metal).
    check(BOSS_YF1 <= PCB_Y0 + 17.4 and BOSS_YB0 >= PCB_Y0 + 65.5,
          "front and back bosses (and their screws) stay out of antenna zone", ok)
    check(all(not (PCB_Y0 + 17.4 <= y <= PCB_Y0 + 65.5) for y in LID_SCREW_Y),
          "lid screws stay out of antenna zone", ok)
    for (px, py) in PCB_HOLES:
        x, y = pcb_to_case(px, py)
        check(not (x < 40 and PCB_Y0 + 17.4 - 5 <= y <= PCB_Y0 + 65.5 + 5),
              "PCB hole (%.0f, %.0f) is away from the antenna" % (px, py), ok)

    # vent slots open
    for (cx, cy, w, l) in VENTS:
        probe = M.extrude(rrect_cs(cx, cy, w - 0.8, l - 0.8, (w - 0.8) / 2.0), LID_T + 2.0) \
                 .translate([0, 0, H - LID_T - 1.0])
        check(not hits(lid, probe), "vent slot at (%.1f, %.1f) open" % (cx, cy), ok)

    return ok


# ----------------------------------------------------------------------------
# Main
# ----------------------------------------------------------------------------
def build_all():
    return {
        "tray": build_tray(),
        "tray_mounting_holes": build_tray_holes(),
        "lid": build_lid(),
        "panel_front": build_panel(front=True),
        "panel_back": build_panel(front=False),
        "rack_ear": build_ear(),
    }


def main():
    os.makedirs(STL_DIR, exist_ok=True)
    parts = build_all()
    ok = run_checks(parts)

    # all STL files are exported flat on Z = 0 in print orientation
    printable = print_ready(parts)
    exp_print = {
        "tray": (0.0, TRAY_Y0, 0.0, W, TRAY_Y1, PLATE_H),
        "tray_mounting_holes": (0.0, TRAY_Y0, 0.0, W, TRAY_Y1, PLATE_H),
        "lid": (0.0, 0.0, 0.0, W, D, LID_T),
        "panel_front": (0.0, 0.0, 0.0, W, PLATE_H, PLATE_T + SPK_RIB_H),
        "panel_back": (0.0, 0.0, 0.0, W, PLATE_H, PLATE_T),
        "rack_ear": (0.0, 0.0, 0.0, EAR_SPAN, EAR_H, EAR_DEPTH),
    }
    for name, m in printable.items():
        path = os.path.join(STL_DIR, name + ".stl")
        stl_write(path, m)
        bb = tuple(round(v, 2) for v in m.bounding_box())
        print("wrote %-24s tris=%5d volume=%8.1f mm3 print bbox=%s" %
              (name + ".stl", m.num_tri(), m.volume(), bb))
        check(abs(m.bounding_box()[2]) < 1e-3 and
              all(abs(a - b) < 1e-3 for a, b in zip(m.bounding_box(), exp_print[name])),
              name + " STL is flat on Z = 0 with expected print bbox", ok)
        check(abs(m.volume() - parts[name].volume()) < 1e-3,
              name + " print orientation keeps the exact volume", ok)
        check(len(m.decompose()) == 1 and m.status() == mf.Error.NoError,
              name + " STL is one manifold solid", ok)
    print("checks passed: %d" % len(ok))


if __name__ == "__main__":
    main()
