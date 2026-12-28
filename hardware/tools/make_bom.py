#!/usr/bin/env python3
"""Build allstar_node_bom.csv from the KiCad schematic.

Reference, value and footprint come from the schematic. Part data (LCSC number,
JLC type, who fits it, note) comes from the old BOM, matched by value and
footprint, with EXTRA for the new parts and for parts whose name changed.

Usage:  python hardware/tools/make_bom.py [--dry]
"""
import csv
import glob
import os
import re
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
PROJECT = os.path.normpath(os.path.join(HERE, ".."))
KICAD = os.path.join(PROJECT, "kicad")
BOM = os.path.join(PROJECT, "allstar_node_bom.csv")

sys.path.insert(0, HERE)
from netlist import parse, find, first, q, prop  # noqa


def dnp(sym):
    d = first(sym, "dnp")
    return q(d[1]) if d is not None and len(d) > 1 else ""


# (value, footprint) -> (comment, LCSC, JLC_type, Assembly, Note)
EXTRA = {
    ("33", "Resistor_SMD:R_0603_1608Metric"): (
        "33", "C23140", "Basic", "JLC assembly",
        "Clock series resistors at the ESP32 pins: MCLK per codec pair (R20, R51), Ethernet SPI SCLK, MOSI, CS (R110 to R112). R113: Ethernet MISO, at the module (J13 pin 6)"),
    ("600R", "Inductor_SMD:L_0603_1608Metric"): (
        "600R", "C1002", "Basic", "JLC assembly",
        "Ferrite bead on each radio port line (RX 9600, RX 1200, SQL, TX, PTT), between the J3 pin and its 100 pF cap. FB13, FB14: CAT jack tip and ring. FB15, FB16: speaker-mic jack mic and sleeve lines"),
    ("600R 3A", "Inductor_SMD:L_1206_3216Metric"): (
        "600R 3A", "C357023", "Extended", "JLC assembly",
        "Ferrite bead in the DC input, between F2/D2 and D3"),
    ("470", "Resistor_SMD:R_0603_1608Metric"): (
        "470", "C23179", "Basic", "JLC assembly",
        "DAC output filter with 2.2 nF"),
    ("2.2n", "Capacitor_SMD:C_0603_1608Metric"): (
        "2.2n", "C1604", "Basic", "JLC assembly",
        "DAC output filter with 470 ohm, 50 V X7R"),
    ("ESP32-S3-WROOM-1-N16R8", "allstar:ESP32-S3-WROOM-1_GndHole"): (
        "ESP32-S3-WROOM-1-N16R8", "C2913202", "Extended", "Hand-solder",
        "PCB antenna: keep the copper keep-out clear. IO35-37 used by octal PSRAM: leave NC. Ground pad soldered from the bottom through the 1.0 mm hole"),
    ("BZT52C10", "Diode_SMD:D_SOD-123"): (
        "BZT52C10", "C19077408", "Extended (Preferred)", "JLC assembly",
        "10 V zener from Q1 gate to GND: clamps Q1 Vgs (max 12 V) to 10 V before the buck starts"),
    ("12k", "Resistor_SMD:R_0603_1608Metric"): (
        "12k", "C22790", "Basic", "JLC assembly",
        "VIN_SENSE divider bottom: 100k/12k, 3.1 V at the SMBJ18A clamp (29.2 V), 1.6 V at 15 V. GPIO scale 112/12"),
    ("22", "Resistor_SMD:R_0603_1608Metric"): (
        "22", "C23345", "Basic", "JLC assembly",
        "I2S series termination at the ESP32 end (BCLK, WS, DIN, DOUT, I2S1 DIN/DOUT). Same as RTB-1"),
    ("220n", "Capacitor_SMD:C_0603_1608Metric"): (
        "220n", "C21120", "Basic", "JLC assembly", "25 V X7R"),
    ("H5VLD3B", "Diode_SMD:D_SOD-323"): (
        "H5VLD3B", "C20615805", "Extended (Preferred)", "JLC assembly",
        "5 V bidirectional ESD on the K1 and CAT jacks (one part for all)"),
    ("TX LEVEL", "Connector_PinHeader_2.54mm:PinHeader_1x03_P2.54mm_Vertical"): (
        "TX LEVEL", "", "", "Hand-solder (through-hole)",
        "1x3 header and jumper cap, port 1 TX level: -30 dB or full"),
    ("TX Level", "Connector_PinHeader_2.54mm:PinHeader_1x03_P2.54mm_Vertical"): (
        "TX Level", "", "", "Hand-solder (through-hole)",
        "1x3 header and jumper cap, port 2 TX level: -30 dB or full"),
    ("4.7", "Resistor_SMD:R_0603_1608Metric"): (
        "4.7", "C23164", "Basic", "JLC assembly",
        "Analog 5 V RC filter (R5) | PTT series resistor (R27, R55): limits surge into the FET, 0.47 V at 100 mA"),
    ("DC 8-15V", "Connector_BarrelJack:BarrelJack_Horizontal"): (
        "DC 8-15V", "C16214", "Extended", "Hand-solder (through-hole)",
        "5.5x2.1 mm, centre positive. Rear panel. Hand-solder."),
    ("1.25-2P", "JLCImport:1_25-2P"): (
        "Speaker 8R (Molex PicoBlade 53398-0271 1.25 mm 2-pin, hand-solder)", "", "not stocked / hand-solder",
        "Hand-solder (through-hole)",
        "25 mm round 8 ohm 1 W speaker on the front panel. Same 1.25 mm PicoBlade header as RTB-1."),
    ("A10k (log)", "JLCImport:Pot_Alps_RK09K1110A0J"): (
        "Bourns PTV09A-2020F-A103 A10k (log)", "", "buy (DigiKey PTV09A-2020F-A103-ND)", "Hand-solder (through-hole)",
        "Front-panel speaker volume, before the LM386; pin 3 (CW) = signal. 9 mm side mount, 6 mm flatted 20 mm shaft, "
        "centre 10 mm above PCB. Same pads as the Alps RK09K footprint (RK09K is out of stock; LCSC has only the linear C209767)"),
    ("SW_Slide_DPDT", "allstar:Switch_Slide_DPDT_MST22D18G2_125"): (
        "MST22D18G2 125", "C2906280", "Extended", "JLC assembly",
        "One per TX port. Slide toward pins 1/4 = full level; toward pins 3/6 = 30 dB pad."),
    ("Open", "Jumper:SolderJumper-2_P1.3mm_Open_RoundedPad1.0x1.5mm"): (
        "Open", "", "", "JLC assembly",
        "Solder jumper: JP1, JP2 close for an open-collector COS output; JP5 closes mic +V"),
    ("0", "Resistor_SMD:R_0603_1608Metric"): (
        "0", "C21189", "Basic", "JLC assembly",
        "DAC SCK low = internal PLL from BCK, the default (R22, R50). R115: buck bootstrap, in series with C15; a few ohms here slows the SW edge"),
    ("RESET", "Button_Switch_SMD:SW_SPST_TL3342"): (
        "RESET", "C318884", "Basic", "JLC assembly", "Restarts the node. Inside the case"),
    ("CONFIG", "Button_Switch_THT:SW_Tactile_SKHH_Angled"): (
        "CONFIG", "AliExpress 6x6x7 mm right-angle with bracket (alt: ALPS SKHHLUA010 C139764)", "Extended",
        "Hand-solder (through-hole)",
        "Back panel. On GPIO0: hold at power-up = download mode; while running 5 s = setup hotspot, 15 s = factory reset. Order 7 mm stem"),
    ("KMDGX-6SG/P-S4N", "allstar:Kycon_KMDGX-6S_6S-S4N1"): (
        "KMDGX-6SG/P-S4N dual mini-DIN-6", "", "Buy (Mouser 806-KMDGX-6SGP-S4N)", "Hand-solder (through-hole)",
        "One stacked connector gives both radio ports: top (green) = port 1, bottom (purple) = port 2. Same holes as the KMDGX-6S/6S-S4N1. Rear panel, hand-solder."),
    ("K1 JACK PAIR", "allstar:Kenwood_K1_Jack_3.5mm_2.5mm_Horizontal"): (
        "K1 JACK PAIR (SJ1-3523N + SJ1-2503A)", "C20182914", "3.5 mm Extended; 2.5 mm buy (no LCSC)",
        "Hand-solder (through-hole)",
        "One each: 3.5 mm CUI SJ1-3523N (LCSC C20182914) + 2.5 mm CUI SJ1-2503A (DigiKey CP1-2503A-ND). One combined footprint, 11 mm centre spacing. Pads 1/2/3 = mic tip/ring/sleeve, 4/5/6 = speaker tip/ring/sleeve."),
    ("CAT 3.5 mm (SJ1-3523N)", "allstar:Jack_3.5mm_CUI_SJ1-3523N_Horizontal"): (
        "CAT 3.5 mm (SJ1-3523N)", "C20182914", "Extended; buy (DigiKey CP1-3523N-ND, no LCSC stock)",
        "Hand-solder (through-hole)",
        "Same part as the K1 3.5 mm mic jack: CUI SJ1-3523N (LCSC C20182914, DigiKey CP1-3523N-ND). Rear panel, hand-solder. "
        "Footprint allstar:Jack_3.5mm_CUI_SJ1-3523N_Horizontal, pads T/R/S = tip/ring/sleeve"),
    ("AP63200WU", "Package_TO_SOT_SMD:TSOT-23-6"): (
        "AP63200WU", "C2071868", "Extended", "JLC assembly",
        "Buck 8-15 V -> 5.2 V, 2 A, 500 kHz; skips pulses below about 0.15 A (calculated)"),
    ("4.7k", "Resistor_SMD:R_0603_1608Metric"): (
        "4.7k", "C23162", "Basic", "JLC assembly",
        "CAT tip pull-up (R69), ring series resistor (R72)"),
    ("10k", "Resistor_SMD:R_0603_1608Metric"): (
        "10k", "C25804", "Basic", "JLC assembly",
        "pull-downs and pull-ups; R6/R7 set the Q1 gate divider (DC present -> USB FET off)"),
    ("USB-C 5V", "Connector_USB:USB_C_Receptacle_HRO_TYPE-C-31-M-12"): (
        "USB-C 5V", "C165948", "Extended", "JLC assembly",
        "5 V sink (5.1k on CC), a valid power source: no DC needed, 500 mA host limit. Front panel. Also the console and flashing port"),
    ("SERIAL DB9 (male)", "Connector_Dsub:DSUB-9_Pins_Horizontal_P2.77x2.84mm_EdgePinOffset7.70mm_Housed_MountingHolesOffset9.12mm"): (
        "SERIAL DB9 (male)", "", "check (male version of C75749)", "Hand-solder (through-hole)",
        "RS232 CAT port, PC-style DTE pinout: 2 RXD in, 3 TXD out, 5 GND. Pins 1, 4, 6, 7, 8, 9 not connected (no CTS/RTS). Rear panel, hand-solder."),
}

DNP_NOTE = {
    "R114": "DNP: buck SW snubber with C125, choose on the bench (start 10 ohm, 470 pF)",
    "C125": "DNP: buck SW snubber with R114, choose on the bench (start 10 ohm, 470 pF)",
    "R15": "DNP option: clock the DAC from MCLK (256 fs) instead of its PLL",
    "R42": "DNP option: clock the DAC from MCLK (256 fs) instead of its PLL",
    "R35": "DNP: divider bottom",
    "R38": "DNP: divider bottom",
    "R62": "DNP: divider bottom",
    "R65": "DNP: divider bottom",
}
DNP_COMMENT = {"R15": "0", "R42": "0", "R35": "10k", "R38": "10k", "R62": "10k",
               "R65": "10k"}
DNP_DATA = {
    "0": ("C21189", "Basic"),
    "10k": ("C25804", "Basic"),
    "10": ("C22859", "Basic"),
    "470p": ("C1620", "Basic"),
}

TP_COMMENT = ("Test point 2 mm pad", "", "", "PCB pad only",
              "2 mm round pad, net name on the silk. No part to fit")

HAND = {"U5": "Hand-solder"}

CAT = [(r"^(C)", 2), (r"^(D|FB|L)", 3), (r"^(Q)", 4), (r"^(R)", 5),
       (r"^(U)", 6), (r"^(SW)", 7), (r"^(J|JP)", 1), (r"^(TP)", 8), (r"^(RV)", 1)]


def read_parts():
    parts = {}
    for path in sorted(glob.glob(os.path.join(KICAD, "*.kicad_sch"))):
        sch = parse(open(path, encoding="utf-8").read())
        for s in find(sch, "symbol"):
            if first(s, "lib_id") is None:
                continue
            ref = prop(s, "Reference") or ""
            if not ref or ref.startswith("#"):
                continue
            parts[ref] = (prop(s, "Value") or "", prop(s, "Footprint") or "", dnp(s))
    return parts


def fp_local(fp):
    return fp.split(":")[-1]


def read_old_bom():
    table = {}
    refs = {}
    if not os.path.exists(BOM):
        return table, refs
    for row in csv.DictReader(open(BOM, encoding="utf-8")):
        data = (row["Comment"], row["LCSC"], row["JLC_type"], row["Assembly"], row["Note"])
        if row["Assembly"] != "DNP":
            table.setdefault((row["Comment"], fp_local(row["Footprint"])), data)
        for r in re.split(r"[,\s]+", row["Designator"]):
            if r:
                refs[r] = data
    return table, refs


def cat(ref):
    for pat, n in CAT:
        if re.match(pat, ref):
            return n
    return 9


def vkey(v):
    m = re.match(r"^([\d.]+)", v)
    try:
        return float(m.group(1))
    except Exception:
        return 0.0


def main():
    parts = read_parts()
    old, old_refs = read_old_bom()
    rows = {}

    for ref, (val, fp, is_dnp) in parts.items():
        if fp_local(fp) == "TestPoint_Pad_D2.0mm":
            data = TP_COMMENT
            group = ("TP", fp)
        elif is_dnp == "yes":
            comment = DNP_COMMENT.get(ref, val)
            lcsc, jlc = DNP_DATA.get(comment, (None, None))
            if lcsc is None:
                base = old.get((val, fp_local(fp)))
                if base:
                    lcsc, jlc = base[1], base[2]
                else:
                    lcsc, jlc = "check", "check"
            data = (comment, lcsc, jlc, "DNP", DNP_NOTE.get(ref, "DNP"))
            group = ("DNP", comment, fp)
        else:
            data = EXTRA.get((val, fp)) or old.get((val, fp_local(fp)))
            if data is None:
                print("NO DATA:", val, fp, ref, file=sys.stderr)
                data = (val, "check", "check", "JLC assembly", "")
            group = (data[0], data[1], data[2], data[3], data[4], fp)

        if ref in HAND:
            comment, lcsc, jlc, _asm, note = data
            data = (comment, lcsc, jlc, HAND[ref], note)
            group = (data[0], data[1], data[2], data[3], data[4], fp)

        if group not in rows:
            rows[group] = {"data": data, "fp": fp, "refs": []}
        rows[group]["refs"].append(ref)

    out = []
    for g, row in rows.items():
        comment, lcsc, jlc, assembly, note = row["data"]
        refs = sorted(row["refs"], key=lambda r: (
            re.sub(r"\d+", "", r), int(re.search(r"\d+", r).group()) if re.search(r"\d+", r) else 0))
        out.append([comment, ",".join(refs), len(refs), row["fp"], lcsc, jlc, assembly, note])

    out.sort(key=lambda r: (
        0 if r[6] == "DNP" else (1 if r[6].startswith("Hand") else 2),
        cat(r[1].split(",")[0]), r[3], vkey(r[0]), r[0]))

    if "--dry" in sys.argv:
        for r in out:
            print(" | ".join(str(x) for x in r[:7]))
        return
    with open(BOM, "w", encoding="utf-8", newline="") as f:
        w = csv.writer(f)
        w.writerow(["Comment", "Designator", "Qty", "Footprint", "LCSC",
                    "JLC_type", "Assembly", "Note"])
        w.writerows(out)
    print(f"{len(out)} BOM lines, {sum(int(r[2]) for r in out)} parts")


if __name__ == "__main__":
    main()
