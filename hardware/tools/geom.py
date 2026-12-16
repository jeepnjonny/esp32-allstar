#!/usr/bin/env python3
# Print wires, junctions, labels and symbols (ref/value/at) for one sheet.
# Usage: python3 hardware/tools/geom.py hardware/kicad/<sheet>.kicad_sch [xmin ymin xmax ymax]
import sys, os
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from netlist import parse, find, first, q, prop

path = sys.argv[1]
box = [float(v) for v in sys.argv[2:6]] if len(sys.argv) >= 6 else None
sch = parse(open(path).read())

def inside(x, y):
    if not box:
        return True
    return box[0] <= x <= box[2] and box[1] <= y <= box[3]

print("== wires ==")
for w in find(sch, 'wire'):
    xy = [(float(c[1]), float(c[2])) for c in first(w, 'pts') if isinstance(c, list) and c[0] == 'xy']
    if all(inside(*p) for p in xy):
        print("  " + " -> ".join(f"({x:g},{y:g})" for x, y in xy))

print("== labels ==")
for kind in ('label', 'global_label', 'hierarchical_label'):
    for l in find(sch, kind):
        at = first(l, 'at')
        x, y = float(at[1]), float(at[2])
        if inside(x, y):
            print(f"  {kind:16s} {q(l[1]):24s} ({x:g},{y:g}) rot={at[3] if len(at) > 3 else 0}")

print("== symbols ==")
for s in find(sch, 'symbol'):
    lid = first(s, 'lib_id')
    if lid is None:
        continue
    at = first(s, 'at')
    x, y = float(at[1]), float(at[2])
    if inside(x, y):
        print(f"  {prop(s,'Reference'):6s} {prop(s,'Value'):22s} ({x:g},{y:g}) rot={at[3] if len(at) > 3 else 0} {q(lid[1])}")
