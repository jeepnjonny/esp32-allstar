#!/usr/bin/env python3
# Dump every symbol in the schematic: ref, value, footprint, DNP, sheet.
# Usage: python3 hardware/tools/dump_parts.py hardware/kicad
import sys, os, glob
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from netlist import parse, find, first, q, prop

def dnp(sym):
    for p in find(sym, 'property'):
        if q(p[1]) == 'dnp':
            return q(p[2])
    d = first(sym, 'dnp')
    if d is not None and len(d) > 1:
        return q(d[1])
    return ''

rows = []
for path in sorted(glob.glob(os.path.join(sys.argv[1], '*.kicad_sch'))):
    sch = parse(open(path).read())
    sheet = os.path.basename(path)
    for s in find(sch, 'symbol'):
        lid = first(s, 'lib_id')
        if lid is None:
            continue
        ref = prop(s, 'Reference') or ''
        if ref.startswith('#') or ref.startswith('#'):
            continue
        val = prop(s, 'Value') or ''
        fp = prop(s, 'Footprint') or ''
        rows.append((ref, val, fp, dnp(s), sheet))

def k(r):
    import re
    m = re.match(r'([A-Za-z_]+)(\d+)', r[0])
    return (m.group(1), int(m.group(2))) if m else (r[0], 0)

seen = set()
for r in sorted(rows, key=k):
    if r[0] in seen:
        continue
    seen.add(r[0])
    print('\t'.join(r))
