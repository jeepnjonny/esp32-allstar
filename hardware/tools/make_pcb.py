#!/usr/bin/env python3
"""Start the PCB for the ESP32-S3 AllStar node.

Builds hardware/kicad/allstar_node.kicad_pcb from the schematic netlist:
a 4-layer board sized for the enclosure, with the front and back panel
connectors placed on the board edges and their pads on the right nets.
Nothing is routed and no copper is poured yet.

Run it with KiCad's own Python, which includes pcbnew:

  "C:\\Program Files\\KiCad\\10.0\\bin\\python.exe" hardware/tools/make_pcb.py

  --probe   print each footprint's local courtyard and pads, then exit

The script rewrites the whole board file, so keep hand edits elsewhere.
Change the enclosure numbers below after measuring the real box.
"""

import math
import re
import subprocess
import sys
import tempfile
import xml.etree.ElementTree as ET
from pathlib import Path

import pcbnew

PROJECT = Path(__file__).resolve().parent.parent / "kicad"
PCB_FILE = PROJECT / "allstar_node.kicad_pcb"
SCH_FILE = PROJECT / "allstar_node.kicad_sch"

# --- Enclosure (exterior) and board size ------------------------------------
# Assumed 2.5 mm wall and 1.5 mm clearance to the wall on every side.
# The board sits flat in the box: 150 mm edge = left to right, 100 mm = front
# to back. Measure the real box and change these two numbers, then re-run.
ENCLOSURE_W = 150.0
ENCLOSURE_H = 100.0
WALL = 2.5
CLEARANCE = 1.5
BOARD_W = ENCLOSURE_W - 2 * (WALL + CLEARANCE)  # 142
BOARD_H = ENCLOSURE_H - 2 * (WALL + CLEARANCE)  # 92

FRONT_Y = 0.0
BACK_Y = BOARD_H
PANEL_SETBACK = 1.0   # board edge sits 1 mm behind the panel's inside face
NOSE = PANEL_SETBACK + 0.5  # connector nose passes 1.5 mm beyond the board edge

# Side-view LEDs (same as RTB-1): the lens is at the board edge. The footprint
# faces +Y, so the front-row placement is rotated 180 degrees and the origin
# sits 0.5 mm behind the edge. CONFIG sits with its pin row 2.55 mm in from
# the edge, as its BOM note says.
LED_Y = 0.5
LED_GAP = 5.5
# J14 is one combined K1 footprint. Its origin is the midpoint of the 11.5 mm
# jack spacing at the front pegs, so place the origin directly and keep the
# front pegs (local y = 0) on the old 1.45 mm hole line inside the board.
X_PLACEMENT = {"J14": 37.5}
Y_PLACEMENT = {"D4": LED_Y, "D5": LED_Y, "SW2": 2.55, "J14": 1.45}

# Front edge: (reference, rotation, centre x)
FRONT_ROW = [
    ("D4", 180, 12.0),
    ("D5", 180, 12.0 + LED_GAP),
    # Combined K1 pair: 3.5 mm mic + 2.5 mm speaker, 11.5 mm centre spacing.
    ("J14", 0, 37.5),
    ("SW2", 0, 60.0),     # CONFIG, right-angle 6x6 with cap
    ("RV1", 270, 118.0),  # shaft along -X, rotated to point at the front panel
]

# Back edge, left to right: (reference, rotation). Rotations turn each part's
# mating face toward +Y (the back panel). Rot 0 is used where the footprint
# itself faces +Y (the D-sub).
BACK_ROW = [
    ("J1", 180),   # USB-C
    ("J2", 90),    # DC barrel jack, axis along X in its own footprint
    ("J3", 180),   # radio ports 1 and 2: stacked dual mini-DIN-6 (Kycon)
    ("J12", 180),  # 3.5 mm logic-level CAT
    ("J13", 0),    # DB9 RS232: the D-sub footprint faces +Y already
]
# The back panel also carries the WIZ850io RJ45 at the right end, so the
# connectors sit closer together (2.6 mm courtyard gaps; the panel holes need
# less than that).
BACK_X0 = 4.0
BACK_GAP = 2.6

# Parts inside the board, not on a panel edge: (ref, x, y, rotation).
# J9/J10 are the WIZ850io sockets: rows 20.32 mm apart, 23 x 25 mm module
# envelope with the RJ45 at the back edge. Measure a real module: the pin
# offset along the module (2.54 mm assumed) is not from a drawing.
INTERNAL = [
    ("J16", 100.0, 10.0, 0),     # 1.25 mm JST for the panel speaker
    ("J17", 117.34, 69.54, 0),   # WIZ850io J1
    ("J18", 137.66, 69.54, 0),   # WIZ850io J2
    ("U5", 13.25, 46.0, 90),     # ESP32-S3-WROOM-1, antenna end at the left edge
]
ETH_ENVELOPE = (116.0, 67.0, 139.0, 92.0)  # WIZ850io 23 x 25 mm module

# Test points: 2 mm pads from the schematic (refs TP1..TPn, footprint
# TestPoint:TestPoint_Pad_D2.0mm) go in a grid in the open middle of the board,
# each with its net name on the front silkscreen. TPs are read from the netlist,
# so tools/add_testpoints.py decides which nets get one.
TESTPOINT_FP = "TestPoint:TestPoint_Pad_D2.0mm"
TP_GRID = (40.0, 40.0, 100.0, 60.0)   # x0, y0, x1, y1 of the grid centres
TP_PITCH_X = 9.4
TP_PITCH_Y = 4.5
TP_TEXT = 0.8

# Copper keep-out under the WROOM-1 PCB antenna: the 7.5 mm antenna area, plus
# 15 mm each side of the 18 mm module (Espressif). U5 sits over it, so the zone
# stops tracks, vias and copper pour but allows the module and its pads.
ANTENNA_KEEPOUT = (0.0, 22.0, 7.5, 70.0)

# How far each part's nose passes beyond the board edge, in mm. The USB-C
# contact pads sit only 1.2 mm behind its face, so it gets no overhang (the
# plug crosses the 1.5 mm gap to the panel).
OVERHANG = {"J1": 0.0}

# Parts whose footprint states where the board edge is (local y of the edge).
# The D-sub name says "pin-PCB-offset 7.7 mm": the board edge is 7.7 mm from
# the pin row, and the 9.2 mm shell overhangs it and passes through the panel.
EDGE_LOCAL = {"J13": 7.70}

# Schematic pad names that the library footprint spells differently.
PAD_ALIASES = {"J1": {"S1": "SH"}, "J13": {"0": "SH"}}

TOKEN = re.compile(r'\(|\)|"[^"]*"|[^\s()]+')


def parse_sexp(text):
    stack = [[]]
    for m in TOKEN.finditer(text):
        t = m.group(0)
        if t == "(":
            stack.append([])
        elif t == ")":
            node = stack.pop()
            stack[-1].append(node)
        else:
            stack[-1].append(t.strip('"'))
    return stack[0][0]


def find_all(node, key):
    return [c for c in node if isinstance(c, list) and c and c[0] == key]


def extents(fp_file, layer="F.CrtYd"):
    """Bounding box of the courtyard graphics in a footprint file (mm, local)."""
    root = parse_sexp(fp_file.read_text(encoding="utf-8"))
    points = []
    for kind in ("fp_line", "fp_rect", "fp_arc", "fp_poly"):
        for g in find_all(root, kind):
            lay = find_all(g, "layer")
            if not lay or lay[0][1] != layer:
                continue
            for key in ("start", "end", "mid", "center"):
                for e in find_all(g, key):
                    points.append((float(e[1]), float(e[2])))
            for pts in find_all(g, "pts"):
                for xy in find_all(pts, "xy"):
                    points.append((float(xy[1]), float(xy[2])))
    if not points:
        # Some project footprints have no courtyard or fab drawing: use the pads.
        for p in find_all(root, "pad"):
            at = find_all(p, "at")
            size = find_all(p, "size")
            if not at or not size:
                continue
            cx, cy = float(at[0][1]), float(at[0][2])
            w, h = float(size[0][1]), float(size[0][2])
            points += [(cx - w / 2, cy - h / 2), (cx + w / 2, cy + h / 2)]
    if not points and layer != "F.Fab":
        return extents(fp_file, "F.Fab")
    xs = [p[0] for p in points]
    ys = [p[1] for p in points]
    return min(xs), max(xs), min(ys), max(ys)


def supporting_pads(fp_file):
    root = parse_sexp(fp_file.read_text(encoding="utf-8"))
    return [(p[1], p[2]) for p in find_all(root, "pad")]


def rotate(x, y, deg):
    # KiCad's footprint orientation turns clockwise on screen (y points down).
    r = math.radians(deg)
    c, s = math.cos(r), math.sin(r)
    return x * c + y * s, -x * s + y * c


def kicad_cli():
    cli = Path(sys.executable).with_name("kicad-cli.exe")
    return str(cli) if cli.exists() else "kicad-cli"


def export_netlist(path):
    proc = subprocess.run(
        [kicad_cli(), "sch", "export", "netlist", "--format", "kicadxml",
         "-o", str(path), str(SCH_FILE)],
        cwd=str(PROJECT), capture_output=True, text=True)
    if proc.returncode != 0:
        raise SystemExit("netlist export failed:\n" + proc.stdout + proc.stderr)
    if proc.stderr.strip():
        print(proc.stderr.strip())
    return path


def read_netlist(path):
    root = ET.parse(path).getroot()
    comps = {}
    for c in root.find("components").findall("comp"):
        fp = c.find("footprint")
        val = c.find("value")
        comps[c.get("ref")] = (val.text if val is not None else "",
                               fp.text if fp is not None else "")
    nets = {}
    for n in root.find("nets").findall("net"):
        nodes = [(x.get("ref"), x.get("pin")) for x in n.findall("node")]
        nets[n.get("name")] = nodes
    return comps, nets


def resolve(field):
    if ":" not in field:
        raise SystemExit(f"no footprint in the schematic for {field!r}")
    lib, name = field.split(":", 1)
    project_lib = PROJECT / (lib + ".pretty")
    if project_lib.is_dir():
        return project_lib, name
    system_lib = Path(sys.executable).parent.parent / "share" / "kicad" / "footprints" / (lib + ".pretty")
    if system_lib.is_dir():
        return system_lib, name
    raise SystemExit(f"footprint library {lib!r} not found")


def load(libdir, name):
    fp = None
    try:
        fp = pcbnew.FootprintLoad(str(libdir), name, False)
    except TypeError:
        fp = pcbnew.FootprintLoad(str(libdir), name)
    if fp is None:
        raise SystemExit(f"cannot load footprint {name}")
    return fp


def probe():
    comps, _ = read_netlist(export_netlist(Path(tempfile.gettempdir()) / "allstar_probe.xml"))
    for ref in [r for r, _, _ in FRONT_ROW] + [r for r, _ in BACK_ROW] + [r for r, _, _, _ in INTERNAL]:
        libdir, name = resolve(comps[ref][1])
        fp_file = libdir / (name + ".kicad_mod")
        xmin, xmax, ymin, ymax = extents(fp_file)
        print(f"{ref:4s} {name}")
        print(f"     courtyard x {xmin:7.2f}..{xmax:7.2f}  y {ymin:7.2f}..{ymax:7.2f}"
              f"  size {xmax - xmin:5.2f} x {ymax - ymin:5.2f}")
        for num, typ in supporting_pads(fp_file):
            print(f"     pad {num!r:5s} {typ}")


def build():
    net_file = Path(tempfile.gettempdir()) / "allstar_netlist.xml"
    export_netlist(net_file)
    comps, nets = read_netlist(net_file)

    parts = ([r for r, _, _ in FRONT_ROW] + [r for r, _ in BACK_ROW]
             + [r for r, _, _, _ in INTERNAL])
    for ref in parts:
        if ref not in comps:
            raise SystemExit(f"{ref} is not in the schematic netlist")
        if not comps[ref][1]:
            raise SystemExit(f"{ref} has no footprint in the schematic")

    # Work out positions from the courtyard of each footprint. The part's nose
    # (the edge that passes through the panel) is the courtyard's outer y after
    # rotation: min y at the front, max y at the back.
    positions = {}
    boxes = {}
    cursor = BACK_X0
    for ref, rot, cx in FRONT_ROW:
        libdir, name = resolve(comps[ref][1])
        xmin, xmax, ymin, ymax = extents(libdir / (name + ".kicad_mod"))
        corners = [rotate(x, y, rot) for x in (xmin, xmax) for y in (ymin, ymax)]
        ys = [p[1] for p in corners]
        xs = [p[0] for p in corners]
        if ref in X_PLACEMENT:
            ox = X_PLACEMENT[ref]
        else:
            ox = cx - (min(xs) + max(xs)) / 2
        if ref in Y_PLACEMENT:
            oy = Y_PLACEMENT[ref]
        else:
            oy = FRONT_Y - OVERHANG.get(ref, NOSE) - min(ys)
        positions[ref] = (ox, oy, rot)
        boxes[ref] = (ox + min(xs), ox + max(xs), oy + min(ys), oy + max(ys))

    for ref, rot in BACK_ROW:
        libdir, name = resolve(comps[ref][1])
        xmin, xmax, ymin, ymax = extents(libdir / (name + ".kicad_mod"))
        corners = [rotate(x, y, rot) for x in (xmin, xmax) for y in (ymin, ymax)]
        xs = [p[0] for p in corners]
        ys = [p[1] for p in corners]
        width = max(xs) - min(xs)
        ox = (cursor + width / 2) - (min(xs) + max(xs)) / 2
        if ref in EDGE_LOCAL:
            oy = BACK_Y - EDGE_LOCAL[ref]
        else:
            oy = BACK_Y + OVERHANG.get(ref, NOSE) - max(ys)
        positions[ref] = (ox, oy, rot)
        boxes[ref] = (ox + min(xs), ox + max(xs), oy + min(ys), oy + max(ys))
        cursor += width + BACK_GAP

    for ref, x, y, rot in INTERNAL:
        libdir, name = resolve(comps[ref][1])
        xmin, xmax, ymin, ymax = extents(libdir / (name + ".kicad_mod"))
        corners = [rotate(px, py, rot) for px in (xmin, xmax) for py in (ymin, ymax)]
        xs = [p[0] for p in corners]
        ys = [p[1] for p in corners]
        positions[ref] = (x, y, rot)
        boxes[ref] = (x + min(xs), x + max(xs), y + min(ys), y + max(ys))

    # Test points from the schematic: a grid in the free middle of the board.
    # Each cell holds the 3 x 3 mm pad/courtyard and the net name below it.
    tp_refs = sorted((r for r in comps if r.startswith("TP") and comps[r][1] == TESTPOINT_FP),
                     key=lambda r: int(r[2:]))
    tp_net = {}
    for name, nodes in nets.items():
        for ref, pin in nodes:
            if ref in tp_refs:
                tp_net[ref] = name
    # Blocked areas as (x1, x2, y1, y2), the same order as the footprint boxes.
    blocked = list(boxes.values()) + [
        (ETH_ENVELOPE[0], ETH_ENVELOPE[2], ETH_ENVELOPE[1], ETH_ENVELOPE[3]),
        (75.0 - 8.0, 75.0 + 8.0, 14.3 - 1.2, 14.3 + 1.2),   # FRONT PANEL text
        (104.0 - 8.0, 104.0 + 8.0, 79.5 - 1.2, 79.5 + 1.2),  # BACK PANEL text
    ]

    def free(x1, y1, x2, y2):
        if x1 < 1.5 or y1 < 1.5 or x2 > BOARD_W - 1.5 or y2 > BOARD_H - 1.5:
            return False
        return not any(min(x2, bx2) > max(x1, bx1) and min(y2, by2) > max(y1, by1)
                       for bx1, bx2, by1, by2 in blocked)

    cells = []
    y = TP_GRID[1]
    while y <= TP_GRID[3] + 1e-6:
        x = TP_GRID[0]
        while x <= TP_GRID[2] + 1e-6:
            cells.append((x, y))
            x += TP_PITCH_X
        y += TP_PITCH_Y
    cell_w = max(len(comps[r][0]) for r in tp_refs) * TP_TEXT * 0.85 / 2 if tp_refs else 4.0
    placed = []
    for cx, cy in cells:
        half = max(1.5, cell_w)
        if free(cx - half, cy - 1.5, cx + half, cy + 2.6):
            placed.append((cx, cy))
    if len(placed) < len(tp_refs):
        raise SystemExit(f"only {len(placed)} free test point cells for {len(tp_refs)} test points")
    tp_pos = {}
    for ref, (cx, cy) in zip(tp_refs, placed):
        positions[ref] = (cx, cy, 0)
        tp_pos[ref] = (cx, cy)
        boxes[ref] = (cx - 1.5, cx + 1.5, cy - 1.5, cy + 2.6)
    parts = parts + tp_refs
    board = pcbnew.NewBoard(str(PCB_FILE))
    board.SetCopperLayerCount(4)
    board.GetDesignSettings().SetBoardThickness(pcbnew.FromMM(1.6))

    # Board outline.
    corners = [(0, 0), (BOARD_W, 0), (BOARD_W, BOARD_H), (0, BOARD_H)]
    for start, end in zip(corners, corners[1:] + corners[:1]):
        seg = pcbnew.PCB_SHAPE(board)
        seg.SetShape(pcbnew.SHAPE_T_SEGMENT)
        seg.SetLayer(pcbnew.Edge_Cuts)
        seg.SetStart(pcbnew.VECTOR2I(pcbnew.FromMM(start[0]), pcbnew.FromMM(start[1])))
        seg.SetEnd(pcbnew.VECTOR2I(pcbnew.FromMM(end[0]), pcbnew.FromMM(end[1])))
        seg.SetWidth(pcbnew.FromMM(0.1))
        board.Add(seg)

    def line(start, end, layer, width=0.1):
        shape = pcbnew.PCB_SHAPE(board)
        shape.SetShape(pcbnew.SHAPE_T_SEGMENT)
        shape.SetLayer(layer)
        shape.SetStart(pcbnew.VECTOR2I(pcbnew.FromMM(start[0]), pcbnew.FromMM(start[1])))
        shape.SetEnd(pcbnew.VECTOR2I(pcbnew.FromMM(end[0]), pcbnew.FromMM(end[1])))
        shape.SetWidth(pcbnew.FromMM(width))
        board.Add(shape)

    def text(content, x, y, size=1.5):
        label = pcbnew.PCB_TEXT(board)
        label.SetText(content)
        label.SetLayer(pcbnew.F_SilkS)
        label.SetPosition(pcbnew.VECTOR2I(pcbnew.FromMM(x), pcbnew.FromMM(y)))
        label.SetTextSize(pcbnew.VECTOR2I(pcbnew.FromMM(size), pcbnew.FromMM(size)))
        label.SetTextThickness(pcbnew.FromMM(size * 0.16))
        board.Add(label)

    # Panel labels on the silkscreen, clear of the test point field.
    text("FRONT PANEL", 75.0, 14.3)
    text("BACK PANEL", 104.0, 79.5)

    # WIZ850io module envelope, so the space it takes is visible.
    ex1, ey1, ex2, ey2 = ETH_ENVELOPE
    for start, end in (((ex1, ey1), (ex2, ey1)), ((ex2, ey1), (ex2, ey2)),
                       ((ex2, ey2), (ex1, ey2)), ((ex1, ey2), (ex1, ey1))):
        line(start, end, pcbnew.F_SilkS, 0.12)
    text("WIZ850io", (ex1 + ex2) / 2, ey1 + 2.0, 1.0)

    # Copper keep-out for the module's PCB antenna, all copper layers.
    kx1, ky1, kx2, ky2 = ANTENNA_KEEPOUT
    lset = pcbnew.LSET()
    for layer in (pcbnew.F_Cu, pcbnew.In1_Cu, pcbnew.In2_Cu, pcbnew.B_Cu):
        lset.AddLayer(layer)
    keepout = pcbnew.ZONE(board)
    keepout.SetLayerSet(lset)
    keepout.SetIsRuleArea(True)
    keepout.SetDoNotAllowZoneFills(True)
    keepout.SetDoNotAllowTracks(True)
    keepout.SetDoNotAllowVias(True)
    keepout.SetZoneName("WiFi antenna keep-out")
    outline = keepout.Outline()
    outline.NewOutline()
    for x, y in ((kx1, ky1), (kx2, ky1), (kx2, ky2), (kx1, ky2)):
        outline.Append(pcbnew.FromMM(x), pcbnew.FromMM(y))
    board.Add(keepout)
    text("WiFi antenna keep-out", 14.0, 24.0, 1.0)

    # JLC 4-layer limits (their minimums are 0.09 mm trace/space and
    # 0.15 mm drill; these project values are stricter and easy to make).
    settings = board.GetDesignSettings()
    settings.m_MinClearance = pcbnew.FromMM(0.15)
    settings.m_TrackMinWidth = pcbnew.FromMM(0.2)
    settings.m_ViasMinSize = pcbnew.FromMM(0.5)
    settings.m_MinThroughDrill = pcbnew.FromMM(0.2)  # module thermal vias are 0.2
    settings.m_ViasMinAnnularWidth = pcbnew.FromMM(0.15)
    settings.m_CopperEdgeClearance = pcbnew.FromMM(0.3)
    settings.m_HoleToHoleMin = pcbnew.FromMM(0.5)

    # Nets that reach a placed part.
    net_items = {}
    used = set()
    for name, nodes in nets.items():
        if name.startswith("unconnected-"):
            continue
        if any(ref in positions for ref, _ in nodes):
            used.add(name)
    for name in sorted(used):
        item = pcbnew.NETINFO_ITEM(board, name)
        board.Add(item)
        net_items[name] = item

    # Footprints.
    footprints = {}
    for ref in parts:
        value, field = comps[ref]
        libdir, name = resolve(field)
        fp = load(libdir, name)
        fp.SetReference(ref)
        fp.SetValue(value)
        # Some panel jacks carry their own Edge.Cuts cutout outline. The board
        # already has its edge and a 1 mm setback, so drop them.
        for item in list(fp.GraphicalItems()):
            if item.GetLayer() == pcbnew.Edge_Cuts:
                fp.Remove(item)
        x, y, rot = positions[ref]
        fp.SetPosition(pcbnew.VECTOR2I(pcbnew.FromMM(x), pcbnew.FromMM(y)))
        fp.SetOrientationDegrees(rot)
        if ref in tp_pos:
            # The net name is the front silkscreen text of the test point.
            cx, cy = tp_pos[ref]
            val = fp.Value()
            val.SetLayer(pcbnew.F_SilkS)
            val.SetPosition(pcbnew.VECTOR2I(pcbnew.FromMM(cx), pcbnew.FromMM(cy + 2.15)))
            val.SetTextSize(pcbnew.VECTOR2I(pcbnew.FromMM(TP_TEXT), pcbnew.FromMM(TP_TEXT)))
            val.SetTextThickness(pcbnew.FromMM(0.15))
            fp.Reference().SetVisible(False)
        board.Add(fp)
        footprints[ref] = fp

    missing = []
    for name, nodes in nets.items():
        if name not in net_items:
            continue
        for ref, pin in nodes:
            if ref not in footprints:
                continue
            pad_name = PAD_ALIASES.get(ref, {}).get(pin, pin)
            pads = [p for p in footprints[ref].Pads() if p.GetNumber() == pad_name]
            if not pads:
                missing.append(f"{ref}.{pin} ({name})")
                continue
            for pad in pads:
                pad.SetNet(net_items[name])

    pcbnew.SaveBoard(str(PCB_FILE), board)

    print(f"wrote {PCB_FILE.name}: {BOARD_W:.1f} x {BOARD_H:.1f} mm, 4 layers, "
          f"{len(footprints)} footprints, {len(net_items)} nets")
    for ref in parts:
        x, y, rot = positions[ref]
        print(f"  {ref:4s} {comps[ref][1].split(':', 1)[-1][:52]:52s} "
              f"x {x:6.2f} y {y:6.2f} rot {rot:3.0f}")
    print(f"  keep-out: x {ANTENNA_KEEPOUT[0]}..{ANTENNA_KEEPOUT[2]} "
          f"y {ANTENNA_KEEPOUT[1]}..{ANTENNA_KEEPOUT[3]} on all 4 copper layers")
    print(f"  test points: {len(tp_refs)} in the grid x {TP_GRID[0]}..{TP_GRID[2]} "
          f"y {TP_GRID[1]}..{TP_GRID[3]}, net name on F.SilkS")
    if missing:
        print("pads missing from a footprint (no net assigned): " + ", ".join(missing))

    verify(boxes)


def verify(boxes):
    board = pcbnew.LoadBoard(str(PCB_FILE))
    print(f"reloaded: {board.GetCopperLayerCount()} copper layers, "
          f"{len(board.GetFootprints())} footprints, {len(board.GetNetsByName()) - 1} nets")
    for fp in board.GetFootprints():
        outside = [p.GetNumber() or "peg" for p in fp.Pads()
                   if not (0 <= pcbnew.ToMM(p.GetPosition().x) <= BOARD_W
                           and 0 <= pcbnew.ToMM(p.GetPosition().y) <= BOARD_H)]
        if outside:
            print(f"  WARNING {fp.GetReference()}: pads outside the board: {outside}")

    refs = sorted(boxes)
    for i, a in enumerate(refs):
        for b in refs[i + 1:]:
            ax1, ax2, ay1, ay2 = boxes[a]
            bx1, bx2, by1, by2 = boxes[b]
            ox = min(ax2, bx2) - max(ax1, bx1)
            oy = min(ay2, by2) - max(ay1, by1)
            if ox > 0 and oy > 0:
                print(f"  WARNING {a} and {b} courtyards overlap by {ox:.2f} x {oy:.2f} mm")
    print("  courtyard boxes (mm):")
    for ref in refs:
        x1, x2, y1, y2 = boxes[ref]
        print(f"    {ref:4s} x {x1:6.2f}..{x2:6.2f}  y {y1:6.2f}..{y2:6.2f}")


if __name__ == "__main__":
    probe() if "--probe" in sys.argv else build()
