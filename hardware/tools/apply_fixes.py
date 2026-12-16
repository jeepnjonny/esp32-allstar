#!/usr/bin/env python3
"""Apply the review fixes to the KiCad schematic sheets (draft 4.3).

  power:  VIN_SENSE divider 100k/12k, Q1 gate clamp (D15 10 V zener),
          input spec 8-15 V
  ports:  PTT series resistor 4.7 ohm (R95, R96)
  ESP32:  I2S series resistors 22 ohm on BCLK, WS, DIN, DOUT, I2S1_DIN, I2S1_DOUT
  CAT:    DB9 RTS dropped (pin 7 not connected)

Run:  python hardware/tools/apply_fixes.py
Then check:  python hardware/tools/netlist.py hardware/kicad > nets.txt
"""
import os
import re
import sys
import uuid

HERE = os.path.dirname(os.path.abspath(__file__))
PROJECT = os.path.normpath(os.path.join(HERE, "..", "kicad"))
KICAD_SYMBOLS = r"C:/Program Files/KiCad/10.0/share/kicad/symbols/Device.kicad_sym"


def uid():
    return str(uuid.uuid4())


def fmt(v):
    s = f"{v:.4f}".rstrip("0").rstrip(".")
    return s if s not in ("-0", "") else "0"


def read(name):
    path = os.path.join(PROJECT, name)
    raw = open(path, encoding="utf-8").read()
    return path, raw.replace("\r\n", "\n")


def save(path, text):
    open(path, "w", encoding="utf-8", newline="").write(text.replace("\n", "\r\n"))


def sym_range(text, ref):
    key = f'(property "Reference" "{ref}"'
    i = text.find(key)
    if i < 0:
        raise SystemExit(f"symbol {ref} not found")
    start = text.rfind("\n\t(symbol\n", 0, i)
    if start < 0:
        raise SystemExit(f"symbol {ref}: no header")
    start += 1
    depth = 0
    for j in range(start, len(text)):
        if text[j] == "(":
            depth += 1
        elif text[j] == ")":
            depth -= 1
            if depth == 0:
                return start, j + 1
    raise SystemExit(f"symbol {ref}: unbalanced")


def clone_symbol(text, tmpl_ref, ref, value, footprint, x, y, rot,
                 hide_value=False):
    a, b = sym_range(text, tmpl_ref)
    blk = text[a:b]
    blk = blk.replace(f'(property "Reference" "{tmpl_ref}"',
                      f'(property "Reference" "{ref}"', 1)
    blk = re.sub(r'(\(property "Value" )"[^"]*"', rf'\1"{value}"', blk, count=1)
    blk = re.sub(r'(\(property "Footprint" )"[^"]*"', rf'\1"{footprint}"', blk, count=1)
    blk = re.sub(r'\n\t\t\(at [-\d.]+ [-\d.]+(?: [-\d.]+)?\)\n',
                 f'\n\t\t(at {fmt(x)} {fmt(y)} {fmt(rot)})\n', blk, count=1)
    blk = re.sub(r'\(reference "[^"]*"\)', f'(reference "{ref}")', blk)
    blk = re.sub(r'\(uuid "[^"]*"\)', lambda m: f'(uuid "{uid()}")', blk)
    if hide_value:
        blk = blk.replace('(property "Value"',
                          '(property "Value"', 1)
    return blk


def del_wire(text, a, b):
    pat = re.compile(
        r"\t\(wire\n\t\t\(pts\n\t\t\t\(xy " + re.escape(fmt(a[0])) + " " + re.escape(fmt(a[1])) +
        r"\) \(xy " + re.escape(fmt(b[0])) + " " + re.escape(fmt(b[1])) +
        r"\)\n\t\t\)\n\t\t\(stroke\n\t\t\t\(width 0\)\n\t\t\t\(type default\)\n\t\t\)\n\t\t\(uuid \"[^\"]+\"\)\n\t\)\n")
    n = len(pat.findall(text))
    if n != 1:
        pat = re.compile(
            r"\t\(wire\n\t\t\(pts\n\t\t\t\(xy " + re.escape(fmt(b[0])) + " " + re.escape(fmt(b[1])) +
            r"\) \(xy " + re.escape(fmt(a[0])) + " " + re.escape(fmt(a[1])) +
            r"\)\n\t\t\)\n\t\t\(stroke\n\t\t\t\(width 0\)\n\t\t\t\(type default\)\n\t\t\)\n\t\t\(uuid \"[^\"]+\"\)\n\t\)\n")
        n = len(pat.findall(text))
    if n != 1:
        raise SystemExit(f"wire {a}-{b}: found {n}")
    return pat.sub("", text, count=1)


def wire(a, b):
    return (
        "\t(wire\n\t\t(pts\n\t\t\t"
        f"(xy {fmt(a[0])} {fmt(a[1])}) (xy {fmt(b[0])} {fmt(b[1])})\n"
        "\t\t)\n\t\t(stroke\n\t\t\t(width 0)\n\t\t\t(type default)\n\t\t)\n"
        f"\t\t(uuid \"{uid()}\")\n\t)\n")


def add_blocks(text, blocks):
    end = text.rstrip()
    assert end.endswith(")")
    return end[:-1] + blocks + ")\n"


def move_label(text, name, old, new):
    key = f'\t(label "{name}"' if False else None
    for kind in ("global_label", "label"):
        pat = re.compile(r'(\t\(' + kind + r' "' + re.escape(name) +
                         r'"\n(?:\t\t\([^\n]*\n)*?\t\t\(at )' +
                         re.escape(fmt(old[0])) + " " + re.escape(fmt(old[1])) + r"( [-\d.]+\)\n)")
        m = pat.search(text)
        if m:
            return text[:m.start()] + m.group(1) + f"{fmt(new[0])} {fmt(new[1])}" + m.group(2) + text[m.end():]
    raise SystemExit(f"label {name} at {old} not found")


def del_label(text, name, at):
    for kind in ("global_label", "label"):
        pat = re.compile(r'\t\(' + kind + r' "' + re.escape(name) + r'"\n')
        for m in list(pat.finditer(text)):
            # find block end
            depth = 0
            j = m.start()
            while True:
                if text[j] == "(":
                    depth += 1
                elif text[j] == ")":
                    depth -= 1
                    if depth == 0:
                        break
                j += 1
            blk = text[m.start():j + 1]
            if f"(at {fmt(at[0])} {fmt(at[1])}" in blk:
                return text[:m.start()] + text[j + 1:]
    raise SystemExit(f"label {name} at {at} not found")


def no_connect(x, y):
    return f"\t(no_connect\n\t\t(at {fmt(x)} {fmt(y)})\n\t\t(uuid \"{uid()}\")\n\t)\n"


PWR_N = [0]


def power_symbol(net, x, y):
    PWR_N[0] += 1
    ref = f"#PWR{PWR_N[0]:04d}"
    return (
        "\t(symbol\n"
        f'\t\t(lib_id "power:{net}")\n'
        f"\t\t(at {fmt(x)} {fmt(y)} 0)\n"
        "\t\t(unit 1)\n\t\t(body_style 1)\n\t\t(exclude_from_sim no)\n\t\t(in_bom no)\n"
        "\t\t(on_board yes)\n\t\t(in_pos_files no)\n\t\t(dnp no)\n"
        f'\t\t(uuid "{uid()}")\n'
        f'\t\t(property "Reference" "{ref}"\n'
        f"\t\t\t(at {fmt(x)} {fmt(y + 6.35)} 0)\n\t\t\t(show_name no)\n\t\t\t(do_not_autoplace no)\n\t\t\t(hide yes)\n"
        "\t\t\t(effects\n\t\t\t\t(font\n\t\t\t\t\t(size 1.27 1.27)\n\t\t\t\t)\n\t\t\t)\n\t\t)\n"
        f'\t\t(property "Value" "{net}"\n'
        f"\t\t\t(at {fmt(x)} {fmt(y + 3.81)} 0)\n\t\t\t(show_name no)\n\t\t\t(do_not_autoplace no)\n"
        "\t\t\t(effects\n\t\t\t\t(font\n\t\t\t\t\t(size 1.27 1.27)\n\t\t\t\t)\n\t\t\t)\n\t\t)\n"
        '\t\t(property "Footprint" ""\n'
        f"\t\t\t(at {fmt(x)} {fmt(y)} 0)\n\t\t\t(show_name no)\n\t\t\t(do_not_autoplace no)\n\t\t\t(hide yes)\n"
        "\t\t\t(effects\n\t\t\t\t(font\n\t\t\t\t\t(size 1.27 1.27)\n\t\t\t\t)\n\t\t\t)\n\t\t)\n"
        '\t\t(property "Datasheet" ""\n'
        f"\t\t\t(at {fmt(x)} {fmt(y)} 0)\n\t\t\t(show_name no)\n\t\t\t(do_not_autoplace no)\n\t\t\t(hide yes)\n"
        "\t\t\t(effects\n\t\t\t\t(font\n\t\t\t\t\t(size 1.27 1.27)\n\t\t\t\t)\n\t\t\t)\n\t\t)\n"
        '\t\t(property "Description" ""\n'
        f"\t\t\t(at {fmt(x)} {fmt(y)} 0)\n\t\t\t(show_name no)\n\t\t\t(do_not_autoplace no)\n\t\t\t(hide yes)\n"
        "\t\t\t(effects\n\t\t\t\t(font\n\t\t\t\t\t(size 1.27 1.27)\n\t\t\t\t)\n\t\t\t)\n\t\t)\n"
        f'\t\t(pin "1"\n\t\t\t(uuid "{uid()}")\n\t\t)\n'
        "\t\t(instances\n\t\t\t(project \"allstar_node\"\n"
        f'\t\t\t\t(path "{SHEET_PATH}"\n\t\t\t\t\t(reference "{ref}")\n\t\t\t\t\t(unit 1)\n\t\t\t\t)\n\t\t\t)\n\t\t)\n\t)\n')


def set_path(text):
    global SHEET_PATH
    m = re.search(r'\(path "(/[^"]+)"', text)
    if not m:
        raise SystemExit("no instance path")
    SHEET_PATH = m.group(1)


def lib_symbol_block():
    t = open(KICAD_SYMBOLS, encoding="utf-8").read()
    key = '\t(symbol "D_Zener"'
    i = t.find(key)
    depth = 0
    for j in range(i, len(t)):
        if t[j] == "(":
            depth += 1
        elif t[j] == ")":
            depth -= 1
            if depth == 0:
                blk = t[i:j + 1]
                blk = blk.replace('(symbol "D_Zener"', '(symbol "Device:D_Zener"', 1)
                return "\n".join("\t" + ln if ln else ln for ln in blk.split("\n")) + "\n"
    raise SystemExit("D_Zener not found")


def add_lib_symbol(text):
    if '(symbol "Device:D_Zener"' in text:
        return text
    lib = lib_symbol_block()
    i = text.find("(lib_symbols")
    depth = 0
    for j in range(i, len(text)):
        if text[j] == "(":
            depth += 1
        elif text[j] == ")":
            depth -= 1
            if depth == 0:
                return text[:j] + lib + "\t" + text[j:]
    raise SystemExit("lib_symbols unbalanced")


# ---------------------------------------------------------------- power sheet
path, t = read("power_input_and_regulators.kicad_sch")
set_path(t)
a, b = sym_range(t, "R2")
blk = t[a:b]
assert '(property "Value" "22k"' in blk
blk = blk.replace('(property "Value" "22k"', '(property "Value" "12k"', 1)
t = t[:a] + blk + t[b:]
t = t.replace("as 2.7 V).", "as 1.6 V).", 1)
t = t.replace('(property "Value" "DC 6-15V"', '(property "Value" "DC 8-15V"', 1)
t = t.replace('"DC 6-15 V input"', '"DC 8-15 V input"', 1)
t = t.replace("Buck 6-15 V -> 5.2 V", "Buck 8-15 V -> 5.2 V", 1)
t = add_lib_symbol(t)
blocks = ""
blocks += clone_symbol(t, "D1", "D15", "BZT52C10", "Diode_SMD:D_SOD-123", 142.24, 110.0, 90)
blocks += wire((142.24, 106.19), (142.24, 104.14))
blocks += wire((142.24, 113.81), (142.24, 116.35))
blocks += (
    "\t(label \"USB_PATH_G\"\n\t\t(at 142.24 104.14 0)\n"
    "\t\t(effects\n\t\t\t(font\n\t\t\t\t(size 1.27 1.27)\n\t\t\t)\n\t\t)\n"
    f"\t\t(uuid \"{uid()}\")\n\t)\n")
blocks += power_symbol("GND", 142.24, 116.35)
t = add_blocks(t, blocks)
save(path, t)
print("power sheet done")

# ------------------------------------------------------------ radio port 1/2
for sheet, qref, tref, oldw, rref, cx in (
    ("radio_port_1_mini_din.kicad_sch", "Q2", "R21", ((64.77, 179.07), (81.28, 179.07)), "R95", 72.39),
    ("radio_port_2_mini_din.kicad_sch", "Q4", "R45", ((143.51, 175.26), (160.02, 175.26)), "R96", 151.13),
):
    path, t = read(sheet)
    set_path(t)
    y = oldw[0][1]
    t = del_wire(t, oldw[0], oldw[1])
    blocks = clone_symbol(t, tref, rref, "4.7", "Resistor_SMD:R_0805_2012Metric", cx, y, 90)
    blocks += wire(oldw[0], (cx - 3.81, y))
    blocks += wire((cx + 3.81, y), oldw[1])
    t = add_blocks(t, blocks)
    save(path, t)
    print(sheet, "done")

# ---------------------------------------------------------------- ESP32 sheet
path, t = read("esp32_s3_module.kicad_sch")
set_path(t)
i2s = [
    (74.93, "R97", "I2S_BCLK"),
    (77.47, "R98", "I2S_WS"),
    (80.01, "R99", "I2S_DOUT"),
    (82.55, "R100", "I2S_DIN"),
    (95.25, "R101", "I2S1_DIN"),
    (97.79, "R102", "I2S1_DOUT"),
]
blocks = ""
for y, ref, name in i2s:
    t = move_label(t, name, (44.45, y), (30.48, y))
    t = del_wire(t, (46.99, y), (44.45, y))
    blocks += clone_symbol(t, "R12", ref, "22", "Resistor_SMD:R_0603_1608Metric", 41.91, y, 90)
    blocks += wire((46.99, y), (45.72, y))
    blocks += wire((38.1, y), (30.48, y))
t = add_blocks(t, blocks)
save(path, t)
print("esp32 sheet done")

# ------------------------------------------------------------------ CAT sheet
path, t = read("rs232_cat_port.kicad_sch")
set_path(t)
t = del_wire(t, (179.07, 86.36), (119.38, 86.36))
t = del_wire(t, (119.38, 86.36), (119.38, 85.09))
t = del_wire(t, (119.38, 85.09), (107.95, 85.09))
t = del_label(t, "DB9_RTS", (107.95, 85.09))
t = add_blocks(t, no_connect(107.95, 85.09))
t = t.replace(
    "CAT / TCP pass-through on UART1. Pin 2 RXD in, 3 TXD out, 7 RTS out (always on), 5 GND; 1, 4, 6, 8, 9 not connected.",
    "CAT / TCP pass-through on UART1. Pin 2 RXD in, 3 TXD out, 5 GND; 1, 4, 6, 7, 8, 9 not connected. No CTS/RTS.", 1)
t = t.replace(
    "Holds MAX3232 T2IN low: DB9 RTS always on (TM-D710 uses hardware handshake)",
    "Holds MAX3232 T2IN low. T2OUT (pin 7) is not used: no RTS on the DB9.", 1)
save(path, t)
print("cat sheet done")

# ---------------------------------------------------------------- root sheet
path, t = read("allstar_node.kicad_sch")
t = t.replace("DC 6-15 V or USB-C 5 V", "DC 8-15 V or USB-C 5 V", 1)
save(path, t)
print("root sheet done")
