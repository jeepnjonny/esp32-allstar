#!/usr/bin/env python3
"""Point footprints in a .kicad_pcb at the project's 3D models.

KiCad's standard library has no 3D model for the HRO TYPE-C-31-M-12 USB-C,
the SKHH right-angle switch or the 1812 fuse, and the light pipes, the
Kycon dual mini-DIN and the Bourns PTV09A-2 pot (on the Alps RK09K
footprint) had none at all.  This script replaces the (model ...)
entries of those footprints with models in hardware/kicad/allstar.3dshapes.
Close the board in KiCad first, then reopen it.

Usage: python hardware/tools/set_3d_models.py hardware/kicad/allstar_node.kicad_pcb

Offsets and rotations were found by lining up each model's pins with the
footprint pads (see the PR that added this script).
"""
import re
import sys

P = "${KIPRJMOD}/allstar.3dshapes/"
LED0805 = "${KICAD10_3DMODEL_DIR}/LED_SMD.3dshapes/LED_0805_2012Metric.step"

# footprint name -> list of (path, offset xyz, rotate xyz)
MODELS = {
    "Connector_USB:USB_C_Receptacle_HRO_TYPE-C-31-M-12":
        [(P + "HRO_TYPE-C-31-M-12.step", (0, -0.97, 0), (0, 0, 180))],      # LCSC C165948 model
    "Button_Switch_THT:SW_Tactile_SKHH_Angled":
        [(P + "ALPS_SKHHLWA010_RightAngle.step", (2.25, 0.12, 0), (0, 0, 180))],  # LCSC C139764 model
    "Fuse:Fuse_1812_4532Metric":
        [(P + "Fuse_1812_4532.step", (0, 0, 0), (0, 0, 0))],                # LCSC C32404 model
    "allstar:Kycon_KMDGX-6S_6S-S4N1":
        [(P + "Kycon_KMDGX-6S_6S-S4N1_approx.step", (0, 0, 0), (0, 0, 0))],
    "JLCImport:Pot_Alps_RK09K1110A0J":
        [(P + "Bourns_PTV09A-2020F_on_RK09K_footprint.step", (0, 0, 0), (0, 0, 0))],  # RV1 is now a PTV09A-2020F-A103
    "allstar:LED_0805_LightPipe_SLP3.0_RightAngle":
        [(LED0805, (0, 0, 0), (0, 0, 0)),
         (P + "SLP3.0-150F_LightPipe_RightAngle.step", (0, 0, 0), (0, 0, 0))],
}


def model_block(path, off, rot, indent="\t\t"):
    f = lambda v: " ".join("%g" % x for x in v)
    return ('%s(model "%s"\n%s\t(offset (xyz %s))\n%s\t(scale (xyz 1 1 1))\n%s\t(rotate (xyz %s))\n%s)\n'
            % (indent, path, indent, f(off), indent, indent, f(rot), indent))


def blocks(s, key, start=0, end=None):
    """(start, end) spans of each '(key ' s-expression in s[start:end]."""
    end = len(s) if end is None else end
    out, i = [], start
    while True:
        j = s.find("(" + key + " ", i, end)
        if j < 0:
            return out
        d, k = 0, j
        while True:
            c = s[k]
            if c == '"':
                k = s.index('"', k + 1)
            elif c == "(":
                d += 1
            elif c == ")":
                d -= 1
                if d == 0:
                    break
            k += 1
        out.append((j, k + 1))
        i = k + 1


def main(path):
    s = open(path, encoding="utf-8").read()
    changed = []
    for (a, b) in reversed(blocks(s, "footprint")):
        fp = s[a:b]
        name = re.match(r'\(footprint "([^"]+)"', fp).group(1)
        if name not in MODELS:
            continue
        ref = re.search(r'\(property "Reference" "([^"]+)"', fp)
        for (ma, mb) in reversed(blocks(fp, "model")):
            # drop the model and the whitespace before it
            ws = len(fp[:ma]) - len(fp[:ma].rstrip())
            fp = fp[:ma - ws] + fp[mb:]
        new = "".join(model_block(*m) for m in MODELS[name])
        close = fp.rstrip().rfind(")")
        fp = fp[:close].rstrip() + "\n" + new + "\t" + fp[close:]
        s = s[:a] + fp + s[b:]
        changed.append(ref.group(1) if ref else name)
    open(path, "w", encoding="utf-8").write(s)
    print("3D models set on:", ", ".join(sorted(changed)) or "nothing")


if __name__ == "__main__":
    main(sys.argv[1])
