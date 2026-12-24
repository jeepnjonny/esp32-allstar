#!/usr/bin/env python3
"""ESP32 AllStar node: 3D-printable soldering fixture.

Holds the board upside down (solder side up) and supports the loose
through-hole parts so that they sit against the board while you solder them.
J3, RV1 and SW2 have board locks or snap-in legs, so they only get clearance.

All positions below are board coordinates in mm, as in KiCad with the origin at
the board's top-left corner (front edge y = 0, back edge y = 92).  Heights are
measured down from the board's component side.  The model itself uses
X = 142 - x, Y = 92 - y, Z up, which is the board seen from the solder side.

Needs manifold3d:  python -m pip install manifold3d
Run from any folder:  python make_fixture.py
"""

import os
import re
import struct
import sys

try:
    import manifold3d as mf
except ImportError:
    sys.exit("manifold3d is not installed.  Run: python -m pip install manifold3d")

HERE = os.path.dirname(os.path.abspath(__file__))
PCB_FILE = os.path.join(HERE, "..", "kicad", "allstar_node.kicad_pcb")

# ---------------------------------------------------------------- parameters
PCB_W, PCB_D, PCB_T = 142.0, 92.0, 1.6
PCB_ORIGIN = (51.39, 27.70)     # board corner on the KiCad sheet

PART_GAP = 0.2      # play between a part and its support.  Smaller = parts sit
                    # tighter; below 0 they would lift the board off the ledges
SEAT = 30.5         # height of the board's component side above the table
                    # (J3, the tallest part, is about 28 tall)
BASE = 2.8          # base plate

EDGE_GAP = 0.3      # play round the board edge
LEDGE = 2.0         # the ledges reach this far under the board (part-free strip)
WALL = 3.0          # rail thickness outside the board edge
LIP = 1.2           # lip above the ledge; below the solder side (1.6)

CLIP_W = 12.0
CLIP_T = 2.2
CLIP_Y = (18.0, 62.0)           # clip centres, both sides.  The gap in the ledge at
                                # the second one also clears R5 and C4
CLIP_HOOK = 0.8                 # hook reach over the board
CLIP_SLOT = 0.8                 # gap beside each clip arm
U5_GAP = (29.0, 56.0)           # no right-hand ledge: the ESP32 module is there

# Flat supports: ref -> (x0, y0, x1, y1, part height)
PADS = {
    "J2": (7.0, 77.0, 15.2, 88.5, 11.0),        # DC jack
    "J8": (90.0, 82.0, 100.2, 91.0, 5.0),       # CAT jack
    "J10": (41.9, 0.8, 60.4, 10.0, 5.0),        # K1 jack pair
}
# 1x3 pin headers lying along x: ref -> centre
HEADERS = {
    "J4": (77.61, 30.3), "J6": (77.11, 52.3),
    "J5": (65.11, 68.8), "J7": (65.11, 81.3),
    "J9": (61.07, 30.3), "J14": (61.07, 52.3),
}
HEADER_BODY = 2.54              # plastic height
HEADER_PIN = 6.0                # pin length past the plastic
HEADER_SLOT = 1.4               # slot for the 0.64 mm pins; the play has to cover
                                # EDGE_GAP, or the pins would jam before the board seats
# 1x6 sockets lying along y: ref -> centre
SOCKETS = {"J12": (137.43, 80.25), "J13": (117.11, 80.25)}
SOCKET_H = 8.5
SOCKET_SIZE = (2.54, 15.24)
SOCKET_FIT = 0.35               # play round the socket body in its cup
CUP = 3.0                       # cup depth

# Posts under bare board, so that it does not bend under the iron
POSTS = [(30.0, 18.0), (69.0, 45.0), (114.0, 63.0)]
POST_R, POST_GAP = 2.5, 0.1

# Openings in the base (less plastic, and you can reach the parts)
WINDOWS = [(8, 10, 26, 70), (34, 16, 52, 62), (87, 16, 109, 76), (120, 16, 133, 68),
           (30, 71, 47.2, 100)]     # J3, open at the back


# ------------------------------------------------------------------- helpers
def bx(x0, y0, x1, y1, z0, z1):
    """Box from board x/y and model z."""
    return mf.Manifold.cube([x1 - x0, y1 - y0, z1 - z0]).translate(
        [PCB_W - x1, PCB_D - y1, z0])


def cone(x, y, r0, r1, z0, z1):
    return mf.Manifold.cylinder(z1 - z0, r0, r1, 64).translate(
        [PCB_W - x, PCB_D - y, z0])


def lead_in(x0, y0, x1, y1, z, c):
    """Chamfer cutter: the rectangle at z - c, c wider all round at z."""
    lo = bx(x0, y0, x1, y1, z - c - 0.01, z - c)
    hi = bx(x0 - c, y0 - c, x1 + c, y1 + c, z, z + 0.01)
    return mf.Manifold.batch_hull([lo, hi])


def prism_xz(points, y0, y1):
    """Extrude a board-x / model-z outline from board y0 to y1."""
    slabs = [bx(x, y0, x + 0.001, y1, z, z + 0.001) for x, z in points]
    return mf.Manifold.batch_hull(slabs)


def flip_x(m):
    """Mirror left and right about the middle of the board."""
    return m.mirror([1, 0, 0]).translate([PCB_W, 0, 0])


def total(parts):
    return mf.Manifold.batch_boolean(parts, mf.OpType.Add)


# --------------------------------------------------------------------- build
def rail():
    """Left rail (board x = 0): ledge, lip and corner stops."""
    out = -EDGE_GAP - WALL
    y0, y1 = out, PCB_D - out
    top = SEAT + LIP
    return total([
        bx(out, y0, LEDGE, y1, 0, SEAT),
        bx(out, y0, -EDGE_GAP, y1, 0, top),
        bx(out, y0, 4.0, -EDGE_GAP, 0, top),
        bx(out, PCB_D + EDGE_GAP, 4.0, y1, 0, top),
    ])


def clip_window(y):
    h = CLIP_W / 2 + CLIP_SLOT
    return bx(-20, y - h, LEDGE + 1, y + h, BASE, SEAT + 20)


def clip(y):
    """Spring clip for the left rail."""
    y0, y1 = y - CLIP_W / 2, y + CLIP_W / 2
    inn = -EDGE_GAP - 0.1
    out = inn - CLIP_T
    hook = SEAT + PCB_T + 0.2
    return total([
        bx(out, y0, inn, y1, 0, hook + 2.4),
        # hook, with a slope on top so that the board pushes the clip open
        prism_xz([(inn - 0.5, hook), (CLIP_HOOK, hook), (CLIP_HOOK, hook + 0.6),
                  (inn, hook + 2.4), (inn - 0.5, hook + 2.4)], y0, y1),
        # thumb tab; its 45 degree underside prints without support
        prism_xz([(out + 0.5, hook - 3.0), (out, hook - 3.0), (out - 3.4, hook + 0.4),
                  (out - 3.4, hook + 2.4), (out + 0.5, hook + 2.4)], y0, y1),
    ])


def build():
    add, cut = [], []
    out = -EDGE_GAP - WALL
    add.append(bx(out, out, PCB_W - out, PCB_D - out, 0, BASE))
    for x0, y0, x1, y1 in WINDOWS:
        cut.append(bx(x0, y0, x1, y1, -1, BASE + 1))

    left = rail()
    for y in CLIP_Y:
        left -= clip_window(y)
    right = flip_x(left) - bx(PCB_W - LEDGE - 1, U5_GAP[0], PCB_W + 20, U5_GAP[1],
                              BASE, SEAT + 20)
    clips = total([clip(y) for y in CLIP_Y])

    for x0, y0, x1, y1, h in PADS.values():
        z = SEAT - h - PART_GAP
        add.append(bx(x0, y0, x1, y1, 0, z))

    for x, y in HEADERS.values():
        z = SEAT - HEADER_BODY - PART_GAP
        add.append(bx(x - 5.0, y - 3.0, x + 5.0, y + 3.0, 0, z))
        s = (x - 3.3, y - HEADER_SLOT / 2, x + 3.3, y + HEADER_SLOT / 2)
        cut.append(bx(*s, z - HEADER_PIN - 0.8, z + 1))
        cut.append(lead_in(*s, z, 0.5))

    for x, y in SOCKETS.values():
        floor = SEAT - SOCKET_H - PART_GAP
        hx, hy = SOCKET_SIZE[0] / 2 + SOCKET_FIT, SOCKET_SIZE[1] / 2 + SOCKET_FIT
        add.append(bx(x - hx - 1.8, y - hy - 1.8, x + hx + 1.8, y + hy + 1.8,
                      0, floor + CUP))
        s = (x - hx, y - hy, x + hx, y + hy)
        cut.append(bx(*s, floor, floor + CUP + 1))
        cut.append(lead_in(*s, floor + CUP, 0.8))

    for x, y in POSTS:
        add.append(cone(x, y, POST_R + 1.5, POST_R, 0, SEAT - POST_GAP))

    body = total(add) - total(cut)
    return total([body, left, right, clips, flip_x(clips)])


# -------------------------------------------------------------------- checks
def footprint_positions():
    text = open(PCB_FILE, encoding="utf-8").read()
    pos = {}
    for block in re.split(r"\n\t\(footprint ", text)[1:]:
        at = re.search(r"\n\t\t\(at ([\d.-]+) ([\d.-]+)", block)
        ref = re.search(r'"Reference" "([^"]+)"', block)
        pos[ref[1]] = (float(at[1]) - PCB_ORIGIN[0], float(at[2]) - PCB_ORIGIN[1])
    return pos


def check(m):
    """Stop if the board layout or the fixture is not as designed."""
    # footprint origins this design was made for (board rev of 2026-12-23)
    expect = {"J2": (11.15, 82.8), "J3": (38.59, 93.25), "J8": (95.11, 92.0),
              "J10": (52.60, 0.0), "RV1": (97.61, 4.3), "SW2": (85.11, 89.2),
              "U5": (129.27, 41.4),
              "J4": (80.15, 30.3), "J6": (79.65, 52.3), "J5": (62.57, 68.8),
              "J7": (62.57, 81.3), "J9": (58.53, 30.3), "J14": (58.53, 52.3),
              "J12": (137.43, 86.6), "J13": (117.11, 86.6)}
    pos = footprint_positions()
    for ref, (x, y) in expect.items():
        px, py = pos[ref]
        assert abs(px - x) < 0.02 and abs(py - y) < 0.02, (
            "%s moved to %.2f, %.2f: update the fixture" % (ref, px, py))
    assert m.status() == mf.Error.NoError and m.volume() > 0
    assert len(m.decompose()) == 1, "loose pieces"
    assert abs(m.bounding_box()[2]) < 1e-6, "not flat on the bed"
    board = bx(0, 0, PCB_W, PCB_D, SEAT + 0.01, SEAT + PCB_T)
    assert (m ^ board).volume() < 1e-6, "fixture runs into the board"


def write_stl(m, path):
    mesh = m.to_mesh()
    v, t = mesh.vert_properties[:, :3], mesh.tri_verts
    with open(path, "wb") as f:
        f.write(b"ESP32 AllStar node solder fixture".ljust(80))
        f.write(struct.pack("<I", len(t)))
        for tri in t:
            f.write(struct.pack("<12fH", 0, 0, 0, *(float(c) for i in tri for c in v[i]), 0))


if __name__ == "__main__":
    fixture = build()
    check(fixture)
    os.makedirs(os.path.join(HERE, "stl"), exist_ok=True)
    write_stl(fixture, os.path.join(HERE, "stl", "solder_fixture.stl"))
    b = fixture.bounding_box()
    print("solder_fixture.stl  %.1f x %.1f x %.1f mm, %.0f cm3; checks passed" % (
        b[3] - b[0], b[4] - b[1], b[5] - b[2], fixture.volume() / 1000))
