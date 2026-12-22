#!/usr/bin/env python3
"""Make a render-only copy of the PCB with the JLC STEP models lined up.

The JLC STEP file for J2 is offset from its footprint; the .wrl file is right.
kicad-cli's GLB export uses STEP, so this script writes a copy of the PCB with
a model offset that moves the STEP body onto the .wrl position.  Use the copy
ONLY for renders: in KiCad the offset would move the (correct) .wrl model.
J8 now uses the project CUI SJ1-3523N model (in the footprint), so it needs
no offset.

Usage: python fix_step_offsets.py in.kicad_pcb out.kicad_pcb
Then:  kicad-cli pcb export glb --subst-models --no-dnp -o board.glb out.kicad_pcb
"""
import re
import sys

OFFSETS = {}   # J8 uses the project CUI_SJ1-3523N model; RV1 uses the project PTV09A-2 model

s = open(sys.argv[1], encoding="utf-8").read()
for ref, xyz in OFFSETS.items():
    i = s.find('"Reference" "%s"' % ref)
    j = s.rfind("(footprint ", 0, i)
    k = s.find("(model", j)
    m = re.compile(r"\(offset\s*\(xyz [\d.\s-]+\)\s*\)").search(s, k)
    s = s[:m.start()] + "(offset (xyz %s))" % xyz + s[m.end():]
open(sys.argv[2], "w", encoding="utf-8").write(s)
