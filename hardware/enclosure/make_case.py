#!/usr/bin/env python3
"""ESP32 AllStar node case: 3D-printable parts generator.

Parts (all in mm, STL files lie flat on Z = 0 in print orientation):
  tray.stl          floor + side walls + corner bosses + PCB corner cradles
  lid.stl           top cover with 4 screws and vent slots
  panel_front.stl   front plate (USB-C, K1 jacks, volume pot, LEDs)
  panel_back.stl    back plate  (DC jack, dual mini-DIN, CAT, CONFIG, RJ45)
  rack_ear.stl      1U 19-inch rack ear (print 2x; same part for left and right)

Case coordinates (right-handed, mm):
  X 0..160  left -> right (case X = 151 - PCB x, see note below)
  Y 0..100  front -> back  (case Y = 4 + PCB y; board front edge at Y = 4)
  Z 0..42   bottom -> top  (board bottom at Z = 5.5, board top at Z = 7.1)

Note: KiCad uses X right / Y down on screen, which is a left-handed 2D frame.
Using case X = 151 - PCB x and case Y = 4 + PCB y gives a true (not mirrored)
right-handed 3D copy of the board.  All positions below are in case X/Y/Z.

Assembly: the bosses sit fully beside the board (gap between boss faces is
144 mm for the 142 mm board), so the PCB drops straight down onto the four
corner cradles.  The plates then slide on over the connectors.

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
D = 100.0          # case depth  (Y)
H = 42.0           # case height (Z), fits 1U (44.45 mm) with room above RJ45

WALL = 2.5         # side wall thickness
FLOOR = 2.5        # floor thickness
PLATE_T = 3.0      # front/back plate thickness
LID_T = 2.5        # lid thickness
PLATE_H = H - LID_T              # 39.5: walls, bosses and plates stop under the lid

PCB_X0 = 9.0       # PCB left edge (X); PCB is 142 x 92, spans X 9..151
PCB_Y0 = 4.0       # PCB front edge (Y); 1 mm behind plate inner face
PCB_W = 142.0
PCB_D = 92.0
PCB_Z = 5.5        # PCB bottom (top of corner cradles)
PCB_T = 1.6        # PCB thickness
PCB_TOP = PCB_Z + PCB_T          # 7.1

# Corner bosses (hold plate screws and lid screws)
BOSS_Z0 = 10.5     # bottom of bosses (3.4 mm above PCB top)
BOSS_XL0, BOSS_XL1 = 0.0, 8.0      # left bosses: fully outside the board (X <= 8)
BOSS_XR0, BOSS_XR1 = 152.0, 160.0  # right bosses: fully outside the board (X >= 152)
BOSS_YF0, BOSS_YF1 = 3.0, 14.0     # front bosses
BOSS_YB0, BOSS_YB1 = 86.0, 97.0    # back bosses

# Screws (all M3 self-tapping into 2.5 mm pilot holes)
SCREW_X = [4.5, 155.5]             # left, right
PLATE_SCREW_Z = [13.5, 34.5]       # front/back plate screws (2 per side)
LID_SCREW_Y = [12.5, 87.5]         # lid screws (2 per side)
PILOT_R = 1.25                     # 2.5 mm pilot for M3 self-tapping screw
PILOT_DEPTH = 7.5                  # boss pilot depth
PLATE_HOLE_R = 1.7                 # 3.4 mm clearance hole
CB_R = 3.0                         # 6.0 mm counterbore for M3 pan head
PLATE_CB_DEPTH = 1.8               # counterbore depth in 3 mm plate
LID_CB_DEPTH = 1.6                 # counterbore depth in 2.5 mm lid

# PCB corner cradles (ledge under the board corners)
CRADLE_Z0, CRADLE_Z1 = 2.0, PCB_Z
CRADLE_L_IN = 11.0                 # left cradle inner edge (2.0 mm under board)
CRADLE_R_IN = 149.0                # right cradle inner edge (2.0 mm under board)
CRADLE_YF = (3.0, 14.0)            # front cradles
CRADLE_YB = (86.0, 97.0)           # back cradles

# Clamp pads on the plate inner faces (hold board edges down, 0.2 mm above PCB)
PAD_Z0, PAD_Z1 = 7.3, 8.5
PAD_DEPTH = 2.4                    # how far the pad reaches over the board
FRONT_PADS_X = [(37.0, 43.0), (84.0, 90.0)]
BACK_PADS_X = [(47.8, 50.2), (85.0, 91.0)]

# Lid vent slots (rounded slots, all the way through)  (center X, center Y, width, length)
VENTS = (
    [(125.0, 53.0, 3.0, 34.0), (130.0, 53.0, 3.0, 34.0),
     (135.0, 53.0, 3.0, 34.0), (140.0, 53.0, 3.0, 34.0)] +         # power area
    [(49.3, 21.0, 2.8, 18.0), (52.3, 21.0, 2.8, 18.0),
     (55.3, 21.0, 2.8, 18.0)]                                      # LM386 amp
)

# Front panel cutouts.  X = case X, z = height above PCB top (converted to case Z).
# Shapes: ("circle", x, z, d) or ("rrect", x, z, w, h, r)
# PROVISIONAL values are marked; check them with real parts before final print.
FRONT_CUTS = [
    ("rrect", 136.59, 1.60, 13.0, 7.0, 2.0),  # USB-C (body 8.94 x 3.16, room for plug)
    ("circle", 116.84, 2.50, 7.0),            # K1 3.5 mm jack (CUI model: nose 6.0, centre 2.5)
    ("circle", 105.34, 2.50, 7.0),            # K1 2.5 mm jack (SameSky model: front 4.5, centre 2.5)
    ("rrect", 53.34, 6.50, 8.2, 10.6, 1.0),   # volume pot: shaft 6.0 + front bracket 7.4 x 9.8
                                              # (bracket reaches 0.3 mm into the plate, so slot it)
    ("circle", 28.09, 3.85, 3.3),             # green LED (light pipe)
    ("circle", 23.09, 3.85, 3.3),             # red LED (light pipe)
]

# Back panel cutouts (same format)
BACK_CUTS = [
    ("circle", 139.80, 5.50, 7.5),            # DC jack (height PROVISIONAL)
    ("rrect", 112.36, 14.20, 14.6, 28.0, 2.0),# dual mini-DIN stacked window (PROVISIONAL)
    ("circle", 55.84, 2.50, 6.5),             # CAT / 3.5 mm jack (PROVISIONAL)
    ("circle", 39.59, 3.50, 4.6),             # CONFIG button (PROVISIONAL)
    ("rrect", 23.60, 16.94, 16.2, 14.0, 1.2), # RJ45 on WIZ850io (PROVISIONAL)
]

# 1U 19-inch rack ear (printed flat, print 2x, same part left and right)
RACK_EAR_L = 169.8       # ear length along X
RACK_EAR_H = 43.66       # 1U faceplate height
RACK_EAR_T = 4.0         # ear thickness (in front of front plate)
RACK_HOLE_D = 7.4        # rack cage nut / screw hole
RACK_HOLE_U = 8.75       # rack holes, distance from outer end
RACK_HOLE_V = [5.95, 21.83, 37.70]   # rack holes, height from ear bottom
EAR_SCREW_U = 165.8      # case screw holes, distance from outer end
EAR_SCREW_V = [14.33, 35.33]         # case screws: Z 13.5 and 34.5 in case

STL_DIR = os.path.join(os.path.dirname(os.path.abspath(__file__)), "stl")


# ----------------------------------------------------------------------------
# Helpers
# ----------------------------------------------------------------------------
def box(x0, y0, z0, x1, y1, z1):
    """Axis-aligned box."""
    return M.cube([x1 - x0, y1 - y0, z1 - z0]).translate([x0, y0, z0])


def cyl_y(cx, cz, r, y0, y1, quality=64):
    """Cylinder with axis along Y, centered at (cx, *, cz), from y0 to y1."""
    return (M.cylinder(height=(y1 - y0), radius_low=r, quality=quality)
            .translate([cx, 0.0, cz])
            .rotate([90.0, 0.0, 0.0])
            .translate([0.0, y1, 0.0]))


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


# ----------------------------------------------------------------------------
# Parts
# ----------------------------------------------------------------------------
def build_tray():
    floor = box(0.0, 3.0, 0.0, W, 97.0, FLOOR)
    walls = (box(0.0, 3.0, 0.0, WALL, 97.0, PLATE_H) +
             box(W - WALL, 3.0, 0.0, W, 97.0, PLATE_H))
    bosses = (box(BOSS_XL0, BOSS_YF0, BOSS_Z0, BOSS_XL1, BOSS_YF1, PLATE_H) +
              box(BOSS_XL0, BOSS_YB0, BOSS_Z0, BOSS_XL1, BOSS_YB1, PLATE_H) +
              box(BOSS_XR0, BOSS_YF0, BOSS_Z0, BOSS_XR1, BOSS_YF1, PLATE_H) +
              box(BOSS_XR0, BOSS_YB0, BOSS_Z0, BOSS_XR1, BOSS_YB1, PLATE_H))
    # cradles overlap wall (X) and floor (Z) so the union is solid
    cradles = (box(1.5, CRADLE_YF[0], CRADLE_Z0, CRADLE_L_IN, CRADLE_YF[1], CRADLE_Z1) +
               box(1.5, CRADLE_YB[0], CRADLE_Z0, CRADLE_L_IN, CRADLE_YB[1], CRADLE_Z1) +
               box(CRADLE_R_IN, CRADLE_YF[0], CRADLE_Z0, W - 1.5, CRADLE_YF[1], CRADLE_Z1) +
               box(CRADLE_R_IN, CRADLE_YB[0], CRADLE_Z0, W - 1.5, CRADLE_YB[1], CRADLE_Z1))
    tray = floor + walls + bosses + cradles

    # remove: 8 plate-screw pilots (along Y) and 4 lid-screw pilots (along Z)
    cuts = []
    for x in SCREW_X:
        for z in PLATE_SCREW_Z:
            cuts.append(cyl_y(x, z, PILOT_R, 3.0, 3.0 + PILOT_DEPTH))            # front
            cuts.append(cyl_y(x, z, PILOT_R, 97.0 - PILOT_DEPTH, 97.0))          # back
        for y in LID_SCREW_Y:
            cuts.append(M.cylinder(height=PILOT_DEPTH + 1.0, radius_low=PILOT_R, quality=48)
                        .translate([x, y, PLATE_H - PILOT_DEPTH]))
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


def build_panel(front=True):
    cs = CS.square([W, PLATE_H])
    for cut in (FRONT_CUTS if front else BACK_CUTS):
        cs = cs - cut_to_cs(cut)
    if front:
        # profile is in (X, Z); extrude to Y 0..PLATE_T
        panel = M.extrude(cs, PLATE_T).rotate([90.0, 0.0, 0.0]).translate([0.0, PLATE_T, 0.0])
        # clamp pads on inner face, overlap the plate by 0.5 mm
        for (x0, x1) in FRONT_PADS_X:
            panel = panel + box(x0, 2.5, PAD_Z0, x1, PLATE_T + PAD_DEPTH, PAD_Z1)
        cuts = []
        for x in SCREW_X:
            for z in PLATE_SCREW_Z:
                cuts.append(cyl_y(x, z, PLATE_HOLE_R, -1.0, PLATE_T + 1.0))          # through
                cuts.append(cyl_y(x, z, CB_R, -1.0, PLATE_CB_DEPTH))                 # front counterbore
    else:
        # extrude to Y 97..100
        panel = M.extrude(cs, PLATE_T).rotate([90.0, 0.0, 0.0]).translate([0.0, D, 0.0])
        for (x0, x1) in BACK_PADS_X:
            panel = panel + box(x0, D - PLATE_T - PAD_DEPTH, PAD_Z0, x1, D - 2.5, PAD_Z1)
        cuts = []
        for x in SCREW_X:
            for z in PLATE_SCREW_Z:
                cuts.append(cyl_y(x, z, PLATE_HOLE_R, D - PLATE_T - 1.0, D + 1.0))   # through
                cuts.append(cyl_y(x, z, CB_R, D - PLATE_CB_DEPTH, D + 1.0))          # back counterbore
    for c in cuts:
        panel = panel - c
    return panel


def build_ear():
    cs = CS.square([RACK_EAR_L, RACK_EAR_H])
    for v in RACK_HOLE_V:
        cs = cs - circle_cs(RACK_HOLE_U, v, RACK_HOLE_D / 2.0)
    for v in EAR_SCREW_V:
        cs = cs - circle_cs(EAR_SCREW_U, v, PLATE_HOLE_R)
    return M.extrude(cs, RACK_EAR_T)          # print flat, Z 0..4


def ear_installed_left(ear):
    """Ear in its place on the left front corner: Y -4..0, case X, case Z."""
    # print (u, v, w) -> (u - 161.3, -w, v - 0.83); outer end at X = -161.3
    return (ear.rotate([90.0, 0.0, 0.0])
            .translate([-161.3, 0.0, -0.83]))


def print_ready(parts):
    """Turn the assembled parts flat on Z = 0 for printing (proper rotations only)."""
    return {
        "tray": parts["tray"],
        # lid: inner face on the bed, outer face and counterbores up
        "lid": parts["lid"].translate([0.0, 0.0, -(H - LID_T)]),
        # front plate: outer face on the bed, clamp pads up
        "panel_front": (parts["panel_front"].rotate([90.0, 0.0, 0.0])
                        .translate([0.0, PLATE_H, 0.0])),
        # back plate: outer face on the bed, clamp pads up
        "panel_back": (parts["panel_back"].rotate([-90.0, 0.0, 0.0])
                       .translate([0.0, 0.0, D])),
        "rack_ear": parts["rack_ear"],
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


def run_checks(parts):
    tray, lid, front, back, ear = (parts[k] for k in
                                   ("tray", "lid", "panel_front", "panel_back", "rack_ear"))
    ok = []
    tol = 1e-3

    def same_bbox(m, exp):
        bb = m.bounding_box()
        return all(abs(a - b) < tol for a, b in zip(bb, exp))

    specs = {
        "tray": (tray, (0.0, 3.0, 0.0, 160.0, 97.0, 39.5)),
        "lid": (lid, (0.0, 0.0, 39.5, 160.0, 100.0, 42.0)),
        "panel_front": (front, (0.0, 0.0, 0.0, 160.0, 5.4, 39.5)),
        "panel_back": (back, (0.0, 94.6, 0.0, 160.0, 100.0, 39.5)),
        "rack_ear": (ear, (0.0, 0.0, 0.0, 169.8, 43.66, 4.0)),
    }
    for name, (m, exp) in specs.items():
        check(m.status() == mf.Error.NoError, name + " manifold status OK", ok)
        check(m.volume() > 1000.0, name + " volume > 1000 mm3 (%.1f)" % m.volume(), ok)
        check(len(m.decompose()) == 1, name + " is one solid", ok)
        check(same_bbox(m, exp), name + " bbox matches spec (%s)" % (m.bounding_box(),), ok)

    # assembled interference checks
    pairs = [("tray", tray, "front", front), ("tray", tray, "back", back),
             ("tray", tray, "lid", lid), ("front", front, "back", back),
             ("front", front, "lid", lid), ("back", back, "lid", lid),
             ("front", front, "ear", ear_installed_left(ear)),
             ("tray", tray, "ear", ear_installed_left(ear)),
             ("lid", lid, "ear", ear_installed_left(ear))]
    for n1, a, n2, b in pairs:
        v = (a ^ b).volume()
        check(v < 1e-3, "%s and %s do not collide (%.4f mm3)" % (n1, n2, v), ok)

    # PCB and keep-out checks (board is a box; components are not modelled)
    board = box(PCB_X0, PCB_Y0, PCB_Z, PCB_X0 + PCB_W, PCB_Y0 + PCB_D, PCB_TOP)
    for name, m in (("tray", tray), ("lid", lid), ("panel_front", front), ("panel_back", back)):
        v = (m ^ board).volume()
        check(v < 1e-3, name + " does not hit PCB envelope (%.4f mm3)" % v, ok)

    # assembly: the board drops straight down between the bosses onto the cradles
    check(BOSS_XR0 - BOSS_XL1 - PCB_W >= 2.0,
          "boss gap %.1f mm leaves >= 1 mm each side of the %.0f mm board" %
          (BOSS_XR0 - BOSS_XL1, PCB_W), ok)
    drop_path = box(PCB_X0, PCB_Y0, BOSS_Z0 + 0.1, PCB_X0 + PCB_W, PCB_Y0 + PCB_D, H)
    v = (tray ^ drop_path).volume()
    check(v < 1e-3, "vertical board drop-in path between bosses is clear (%.4f mm3)" % v, ok)

    # every cutout is open through its panel
    for label, m, cuts, y0, y1 in (("front", front, FRONT_CUTS, -1.0, 6.0),
                                   ("back", back, BACK_CUTS, 93.0, 101.0)):
        for cut in cuts:
            x = cut[1]
            z = PCB_TOP + cut[2]
            if cut[0] == "circle":
                r = cut[3] / 2.0 - 0.6
            else:
                r = min(cut[3], cut[4]) / 2.0 - 0.6
            probe = cyl_y(x, z, r, y0, y1)
            v = (m ^ probe).volume()
            check(v < 1e-3, "%s cutout %s at (%.2f, %.2f) is open" % (label, cut[0], x, z), ok)
            # margin to plate edge
            if cut[0] == "circle":
                hw, hh = cut[3] / 2.0, cut[3] / 2.0
            else:
                hw, hh = cut[3] / 2.0, cut[4] / 2.0
            margin = min(x - hw, W - (x + hw), z - hh, PLATE_H - (z + hh))
            check(margin >= 2.0, "%s cutout at x=%.2f keeps >= 2 mm to plate edge (%.2f)" %
                  (label, x, margin), ok)

    # screw holes are open in every part, and pilot holes line up
    for x in SCREW_X:
        for z in PLATE_SCREW_Z:
            check((front ^ cyl_y(x, z, PLATE_HOLE_R - 0.2, 0.01, PLATE_T - 0.01)).volume() < 1e-3,
                  "front plate screw hole at (%.1f, %.1f) open" % (x, z), ok)
            check((back ^ cyl_y(x, z, PLATE_HOLE_R - 0.2, D - PLATE_T, D)).volume() < 1e-3,
                  "back plate screw hole at (%.1f, %.1f) open" % (x, z), ok)
            check((tray ^ cyl_y(x, z, PILOT_R - 0.25, 3.01, 3.0 + PILOT_DEPTH - 0.01)).volume() < 1e-3,
                  "front boss pilot at (%.1f, %.1f) open" % (x, z), ok)
            check((tray ^ cyl_y(x, z, PILOT_R - 0.25, 97.0 - PILOT_DEPTH + 0.01, 96.99)).volume() < 1e-3,
                  "back boss pilot at (%.1f, %.1f) open" % (x, z), ok)
        for y in LID_SCREW_Y:
            check((lid ^ M.cylinder(height=LID_T, radius_low=PLATE_HOLE_R - 0.2, quality=48)
                   .translate([x, y, H - LID_T + 0.01])).volume() < 1e-3,
                  "lid screw hole at (%.1f, %.1f) open" % (x, y), ok)
            check((tray ^ M.cylinder(height=PILOT_DEPTH - 0.5, radius_low=PILOT_R - 0.25, quality=48)
                   .translate([x, y, PLATE_H - PILOT_DEPTH + 0.01])).volume() < 1e-3,
                  "lid boss pilot at (%.1f, %.1f) open" % (x, y), ok)

    # rack ear holes and alignment with the front plate screws
    for v in RACK_HOLE_V:
        check((ear ^ M.cylinder(height=RACK_EAR_T + 1.0, radius_low=RACK_HOLE_D / 2.0 - 0.3, quality=48)
               .translate([RACK_HOLE_U, v, -0.5])).volume() < 1e-3,
              "rack ear rack hole at v=%.2f open" % v, ok)
    for v in EAR_SCREW_V:
        check((ear ^ M.cylinder(height=RACK_EAR_T + 1.0, radius_low=PLATE_HOLE_R - 0.2, quality=48)
               .translate([EAR_SCREW_U, v, -0.5])).volume() < 1e-3,
              "rack ear case-screw hole at v=%.2f open" % v, ok)
    ear_left = ear_installed_left(ear)
    for x in SCREW_X[:1]:
        for z in PLATE_SCREW_Z:
            # hole in ear at (x, z) should be open
            probe = cyl_y(x, z, PLATE_HOLE_R - 0.2, -4.01, -0.01)
            check((ear_left ^ probe).volume() < 1e-3,
                  "installed ear hole lines up with front plate screw at (%.1f, %.1f)" % (x, z), ok)

    # antenna keep-out: antenna is on the case left edge (case X ~9) at board
    # y 17.4..65.5 -> case Y 21.4..69.5.  It must stay plastic only (no metal).
    check(BOSS_YF1 <= PCB_Y0 + 17.4 and BOSS_YB0 >= PCB_Y0 + 65.5,
          "front and back bosses stay out of antenna zone (case Y 21.4..69.5)", ok)
    check(all(not (PCB_Y0 + 17.4 <= y <= PCB_Y0 + 65.5) for y in LID_SCREW_Y),
          "lid screws stay out of antenna zone", ok)

    # vent slots open
    for (cx, cy, w, l) in VENTS:
        probe = M.extrude(rrect_cs(cx, cy, w - 0.8, l - 0.8, (w - 0.8) / 2.0), LID_T + 2.0) \
                 .translate([0, 0, H - LID_T - 1.0])
        check((lid ^ probe).volume() < 1e-3, "vent slot at (%.1f, %.1f) open" % (cx, cy), ok)

    return ok


# ----------------------------------------------------------------------------
# Main
# ----------------------------------------------------------------------------
def main():
    os.makedirs(STL_DIR, exist_ok=True)
    parts = {
        "tray": build_tray(),
        "lid": build_lid(),
        "panel_front": build_panel(front=True),
        "panel_back": build_panel(front=False),
        "rack_ear": build_ear(),
    }
    ok = run_checks(parts)

    # all STL files are exported flat on Z = 0 in print orientation
    printable = print_ready(parts)
    exp_print = {
        "tray": (0.0, 3.0, 0.0, 160.0, 97.0, 39.5),
        "lid": (0.0, 0.0, 0.0, 160.0, 100.0, 2.5),
        "panel_front": (0.0, 0.0, 0.0, 160.0, 39.5, 5.4),
        "panel_back": (0.0, 0.0, 0.0, 160.0, 39.5, 5.4),
        "rack_ear": (0.0, 0.0, 0.0, 169.8, 43.66, 4.0),
    }
    for name, m in printable.items():
        path = os.path.join(STL_DIR, name + ".stl")
        stl_write(path, m)
        bb = tuple(round(v, 2) for v in m.bounding_box())
        print("wrote %-12s tris=%5d volume=%8.1f mm3 print bbox=%s" %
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
