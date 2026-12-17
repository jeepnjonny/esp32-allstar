#!/usr/bin/env python3
"""Make a render-only copy of the PCB with the JLC STEP models lined up.

The JLC STEP files for J8 (PJ-313D) and RV1 (RK09K) are offset from their
footprints; the .wrl files are right.  kicad-cli's GLB export uses STEP, so
this script writes a copy of the PCB with model offsets that move the STEP
bodies onto the .wrl position.  Use the copy ONLY for renders: in KiCad the
offsets would move the (correct) .wrl models.

Usage: python fix_step_offsets.py in.kicad_pcb out.kicad_pcb
Then:  kicad-cli pcb export glb --subst-models --no-dnp -o board.glb out.kicad_pcb
"""
import re
import sys

OFFSETS = {"J8": "-3.35 0 0"}   # RV1 now uses the project PTV09A-2 model (set_3d_models.py)

s = open(sys.argv[1], encoding="utf-8").read()
for ref, xyz in OFFSETS.items():
    i = s.find('"Reference" "%s"' % ref)
    j = s.rfind("(footprint ", 0, i)
    k = s.find("(model", j)
    m = re.compile(r"\(offset\s*\(xyz [\d.\s-]+\)\s*\)").search(s, k)
    s = s[:m.start()] + "(offset (xyz %s))" % xyz + s[m.end():]
open(sys.argv[2], "w", encoding="utf-8").write(s)
