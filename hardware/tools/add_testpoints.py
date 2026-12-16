#!/usr/bin/env python3
"""Add 2 mm test point symbols to the schematic sheets.

Every power rail and signal net that a multimeter can check gets one
Connector:TestPoint symbol (2 mm SMD pad footprint), wired to a label that
names its net. Skipped: nets that are not connected, unnamed nets (Net-(...)),
the USB data pair and the buck switching node.

Run it with KiCad's Python (it uses kicad-cli to export the netlist):

  "C:\\Program Files\\KiCad\\10.0\\bin\\python.exe" hardware/tools/add_testpoints.py

  --dry-run   print the plan and change nothing

The script only adds blocks. It does not remove test points that already
exist: delete the TP symbols in KiCad (or restore the sheets from git) before
a second run.
"""

import re
import subprocess
import sys
import tempfile
import uuid
import xml.etree.ElementTree as ET
from pathlib import Path

PROJECT = Path(__file__).resolve().parent.parent / "kicad"
SCH_FILE = PROJECT / "allstar_node.kicad_sch"
SYMBOLS = Path(sys.executable).parent.parent / "share" / "kicad" / "symbols"

# Power nets: global name -> power symbol that creates the net.
POWER_NETS = ("GND", "+3V3", "+3.3VA", "+5V", "+5VA", "VBUS")
POWER_SHEET = "power_input_and_regulators.kicad_sch"

# The nets that get a test point, by net name (the last part of a sheet net
# name). Keep this list short: the pads take board space.
#   rails:  GND, DC input, buck output, 3.3 V, 3.3 V analog, 5 V, 5 V analog, USB
#   signals: reset, boot, squelch in, PTT out, CAT serial, audio in/out
TP_NETS = (
    "GND", "VIN_DC", "+5V", "+3V3", "+3.3VA", "+5VA", "VBUS",
    "ESP_EN", "BOOT_BTN",
    "COS1", "COS2", "PTT1_REQ", "PTT2_REQ",
    "CAT_TXD", "CAT_RXD_N", "SPK_OUT", "MIC_AMP_OUT",
)

COL_X = 25.4     # gap from the sheet content to the test point column
ROW_PITCH = 11.43


def kicad_cli():
    cli = Path(sys.executable).with_name("kicad-cli.exe")
    return str(cli) if cli.exists() else "kicad-cli"


def export_netlist():
    path = Path(tempfile.gettempdir()) / "allstar_tp.xml"
    proc = subprocess.run(
        [kicad_cli(), "sch", "export", "netlist", "--format", "kicadxml",
         "-o", str(path), str(SCH_FILE)],
        cwd=str(PROJECT), capture_output=True, text=True)
    if proc.returncode != 0:
        raise SystemExit("netlist export failed:\n" + proc.stdout + proc.stderr)
    return path


def read_netlist(path):
    root = ET.parse(path).getroot()
    comps = {}
    for c in root.find("components").findall("comp"):
        props = {p.get("name"): p.get("value") for p in c.findall("property")}
        comps[c.get("ref")] = {
            "value": c.findtext("value") or "",
            "footprint": c.findtext("footprint") or "",
            "sheetfile": props.get("Sheetfile", ""),
            "sheetname": props.get("Sheetname", ""),
        }
    nets = []
    for n in root.find("nets").findall("net"):
        nodes = [(x.get("ref"), x.get("pin")) for x in n.findall("node")]
        nets.append((n.get("name"), nodes))
    return comps, nets


def plan(comps, nets):
    """Pick the nets, their silk label and the sheet that hosts the symbol."""
    by_leaf = {}
    for name, nodes in nets:
        if name.startswith("unconnected-") or name.startswith("Net-("):
            continue
        by_leaf.setdefault(name.rsplit("/", 1)[-1], []).append((name, nodes))

    plan_rows = []
    for wanted in TP_NETS:
        hits = by_leaf.get(wanted, [])
        if len(hits) != 1:
            raise SystemExit(f"net {wanted!r} found {len(hits)} times in the netlist")
        name, nodes = hits[0]
        first = comps[nodes[0][0]]
        if name in POWER_NETS:
            kind, host = "power", POWER_SHEET
        elif name.startswith("/"):
            kind, host = "label", first["sheetfile"]
        else:
            kind, host = "global", first["sheetfile"]
        plan_rows.append({"net": name, "text": wanted, "label": wanted,
                          "kind": kind, "host": host})

    for i, row in enumerate(plan_rows, 1):
        row["ref"] = f"TP{i}"
    return plan_rows


def symbol_block(library, name, new_name):
    text = (SYMBOLS / library).read_text(encoding="utf-8")
    key = f'\t(symbol "{name}"'
    start = text.find(key)
    if start < 0:
        raise SystemExit(f"{name} not found in {library}")
    depth = 0
    for i in range(start, len(text)):
        if text[i] == "(":
            depth += 1
        elif text[i] == ")":
            depth -= 1
            if depth == 0:
                block = text[start:i + 1]
                return block.replace(f'(symbol "{name}"', f'(symbol "{new_name}"', 1)
    raise SystemExit(f"bad symbol {name}")


def fmt(v):
    s = f"{v:.4f}".rstrip("0").rstrip(".")
    return s if s not in ("-0", "") else "0"


def uid():
    return str(uuid.uuid4())


def effects(size=1.27, justify=None, hide=False):
    out = ["\t\t\t(effects", "\t\t\t\t(font", f"\t\t\t\t\t(size {fmt(size)} {fmt(size)})",
           "\t\t\t\t\t(thickness 0.15)", "\t\t\t\t)"]
    if justify:
        out.append(f"\t\t\t\t(justify {justify})")
    out.append("\t\t\t)")
    return "\n".join(out)


def tp_symbol(row, x, y, path):
    ref, text = row["ref"], row["text"]
    return f'''\t(symbol
\t\t(lib_id "Connector:TestPoint")
\t\t(at {fmt(x)} {fmt(y)} 0)
\t\t(unit 1)
\t\t(body_style 1)
\t\t(exclude_from_sim yes)
\t\t(in_bom no)
\t\t(on_board yes)
\t\t(in_pos_files no)
\t\t(dnp no)
\t\t(uuid "{uid()}")
\t\t(property "Reference" "{ref}"
\t\t\t(at {fmt(x + 2.54)} {fmt(y - 1.27)} 0)
\t\t\t(show_name no)
\t\t\t(do_not_autoplace no)
{effects(1.27, "left")}
\t\t)
\t\t(property "Value" "{text}"
\t\t\t(at {fmt(x + 2.54)} {fmt(y + 1.27)} 0)
\t\t\t(show_name no)
\t\t\t(do_not_autoplace no)
{effects(1.27, "left")}
\t\t)
\t\t(property "Footprint" "TestPoint:TestPoint_Pad_D2.0mm"
\t\t\t(at {fmt(x)} {fmt(y)} 0)
\t\t\t(show_name no)
\t\t\t(do_not_autoplace no)
\t\t\t(hide yes)
{effects()}
\t\t)
\t\t(property "Datasheet" ""
\t\t\t(at {fmt(x)} {fmt(y)} 0)
\t\t\t(show_name no)
\t\t\t(do_not_autoplace no)
\t\t\t(hide yes)
{effects()}
\t\t)
\t\t(property "Description" "2 mm test point pad"
\t\t\t(at {fmt(x)} {fmt(y)} 0)
\t\t\t(show_name no)
\t\t\t(do_not_autoplace no)
\t\t\t(hide yes)
{effects()}
\t\t)
\t\t(pin "1"
\t\t\t(uuid "{uid()}")
\t\t)
\t\t(instances
\t\t\t(project "allstar_node"
\t\t\t\t(path "{path}"
\t\t\t\t\t(reference "{ref}")
\t\t\t\t\t(unit 1)
\t\t\t\t)
\t\t\t)
\t\t)
\t)
'''


def wire(x, y1, y2):
    return f'''\t(wire
\t\t(pts
\t\t\t(xy {fmt(x)} {fmt(y1)}) (xy {fmt(x)} {fmt(y2)})
\t\t)
\t\t(stroke
\t\t\t(width 0)
\t\t\t(type default)
\t\t)
\t\t(uuid "{uid()}")
\t)
'''


def label_block(kind, text, x, y):
    if kind == "label":
        return f'''\t(label "{text}"
\t\t(at {fmt(x)} {fmt(y)} 0)
{effects(1.27, "left bottom")}
\t\t(uuid "{uid()}")
\t)
'''
    return f'''\t(global_label "{text}"
\t\t(shape bidirectional)
\t\t(at {fmt(x)} {fmt(y)} 0)
{effects(1.27, "left")}
\t\t(uuid "{uid()}")
\t\t(property "Intersheetrefs" "${{INTERSHEET_REFS}}"
\t\t\t(at {fmt(x)} {fmt(y)} 0)
\t\t\t(hide yes)
\t\t\t(show_name no)
\t\t\t(do_not_autoplace no)
{effects()}
\t\t)
\t)
'''


def power_symbol(net, x, y, path, number):
    ref = f"#PWR{number}"
    return f'''\t(symbol
\t\t(lib_id "power:{net}")
\t\t(at {fmt(x)} {fmt(y)} 0)
\t\t(unit 1)
\t\t(body_style 1)
\t\t(exclude_from_sim no)
\t\t(in_bom no)
\t\t(on_board yes)
\t\t(in_pos_files no)
\t\t(dnp no)
\t\t(uuid "{uid()}")
\t\t(property "Reference" "{ref}"
\t\t\t(at {fmt(x)} {fmt(y + 6.35)} 0)
\t\t\t(show_name no)
\t\t\t(do_not_autoplace no)
\t\t\t(hide yes)
{effects()}
\t\t)
\t\t(property "Value" "{net}"
\t\t\t(at {fmt(x)} {fmt(y + 3.81)} 0)
\t\t\t(show_name no)
\t\t\t(do_not_autoplace no)
{effects()}
\t\t)
\t\t(property "Footprint" ""
\t\t\t(at {fmt(x)} {fmt(y)} 0)
\t\t\t(show_name no)
\t\t\t(do_not_autoplace no)
\t\t\t(hide yes)
{effects()}
\t\t)
\t\t(property "Datasheet" ""
\t\t\t(at {fmt(x)} {fmt(y)} 0)
\t\t\t(show_name no)
\t\t\t(do_not_autoplace no)
\t\t\t(hide yes)
{effects()}
\t\t)
\t\t(property "Description" ""
\t\t\t(at {fmt(x)} {fmt(y)} 0)
\t\t\t(show_name no)
\t\t\t(do_not_autoplace no)
\t\t\t(hide yes)
{effects()}
\t\t)
\t\t(pin "1"
\t\t\t(uuid "{uid()}")
\t\t)
\t\t(instances
\t\t\t(project "allstar_node"
\t\t\t\t(path "{path}"
\t\t\t\t\t(reference "{ref}")
\t\t\t\t\t(unit 1)
\t\t\t\t)
\t\t\t)
\t\t)
\t)
'''


def main():
    dry = "--dry-run" in sys.argv
    comps, nets = read_netlist(export_netlist())
    rows = plan(comps, nets)
    groups = {}
    for row in rows:
        groups.setdefault(row["host"], []).append(row)
    print(f"{len(rows)} test points on {len(groups)} sheets")
    for host in sorted(groups):
        print(f"  {host:46s} {len(groups[host]):3d}  "
              + ", ".join(r["text"] for r in groups[host][:4]) + " ...")
    if dry:
        for row in rows:
            print(f"  {row['ref']:5s} {row['kind']:6s} {row['host'].split('_')[0]:10s} "
                  f"{row['text']:18s} {row['net']}")
        return

    pwr_number = 9001
    for host, items in sorted(groups.items()):
        path_file = PROJECT / host
        raw = path_file.read_text(encoding="utf-8")
        crlf = "\r\n" in raw
        text = raw.replace("\r\n", "\n")
        if '(lib_id "Connector:TestPoint")' in text:
            print(f"  {host}: already has test points, skipped")
            continue
        m = re.search(r'\(path "(/[^"]+)"', text)
        if not m:
            raise SystemExit(f"{host}: no instance path found")
        shempath = m.group(1)
        pts = [(float(a), float(b)) for a, b in re.findall(r"\(at ([0-9.]+) ([0-9.]+)", text)]
        xs = [p[0] for p in pts] + [float(a) for a, _ in re.findall(r"\(xy ([0-9.]+) ([0-9.]+)", text)]
        x0 = (int(max(xs) / 1.27) + 1) * 1.27 + COL_X
        x0 = round(x0 / 1.27) * 1.27
        y = 25.4

        blocks = []
        for row in items:
            blocks.append(tp_symbol(row, x0, y, shempath))
            blocks.append(wire(x0, y, y + 2.54))
            if row["kind"] == "power":
                blocks.append(power_symbol(row["label"], x0, y + 2.54, shempath, pwr_number))
                pwr_number += 1
            else:
                blocks.append(label_block(row["kind"], row["label"], x0, y + 2.54))
            y += ROW_PITCH
        added = "".join(blocks)

        if '(symbol "Connector:TestPoint"' not in text:
            lib = symbol_block("Connector.kicad_sym", "TestPoint", "Connector:TestPoint")
            # Indent the library block one level and insert it before the
            # closing paren of lib_symbols.
            lib = "\n".join("\t" + line if line else line for line in lib.split("\n")) + "\n"
            i = text.find("(lib_symbols")
            depth = 0
            for j in range(i, len(text)):
                if text[j] == "(":
                    depth += 1
                elif text[j] == ")":
                    depth -= 1
                    if depth == 0:
                        break
            # text[:j] ends with the tab that indents the closing paren.
            text = text[:j] + lib + "\t" + text[j:]

        # Top level blocks go just before the final ")" of the file.
        end = text.rstrip()
        assert end.endswith(")")
        text = end[:-1] + added + ")\n"
        if crlf:
            text = text.replace("\n", "\r\n")
        path_file.write_text(text, encoding="utf-8", newline="")
        print(f"  {host}: added {len(items)} test points")


if __name__ == "__main__":
    main()
