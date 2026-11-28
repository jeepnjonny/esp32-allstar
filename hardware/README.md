# ESP32-S3 AllStar node: rev A hardware (draft 2, 2026-11-28)

Licensed under the **CERN Open Hardware Licence Version 2 - Strongly
Reciprocal** (CERN-OHL-S-2.0), see [`LICENSE`](LICENSE). You may use,
study, modify, make and sell this design. If you share or sell a modified
version, or products made from one, you must publish your modified design
files under the same licence.

## What's here
- `allstar_node.pdf`: the schematic, 10 pages. Page 1 is a block diagram, and each box on it is one of the 9 sheets.
- `kicad/`: the KiCad project. It was made with KiCad 7 and opens in 8 and 9. Open `allstar_node.kicad_sch`.
- `allstar_node_bom.csv`: the BOM. Each line has an LCSC number, JLC Basic or Extended, and whether JLC assembles it or you hand-solder it.
- `sim/`: ngspice front-end simulations and `sim_results.png`.
- `generator/`: the Python that produces the schematic.
  - `design.py` is the circuit, written as a list of parts and nets, grouped by function.
  - Edit it, then rerun `gen.py` (from a folder that has `allstar.kicad_sym`) and `check.py`.
- `net_check.txt`: the KiCad netlist compared with the intended nets. It shows 0 errors. The 8 warnings are expected: they are the stacked hidden GND/VBUS pins on the USB-C connector and the ESP32 module.

## How to read the schematic
- Parts connect through net labels instead of drawn wires. Labels with the same name are the same wire.
- Arrow-shaped labels continue on another sheet, and the page list next to each one says which.
- Each dashed box is one function. Its title and a one-line note say what it does.
- Series parts are drawn horizontally (signal in on the left, out on the right). Parts that go to a rail or to ground are drawn vertically.

## Changes since draft 1
- **Ethernet add-on.** There is a new socket (two 1x6 female headers) for a WIZ850io or USR-ES1 W5500 module. The USR-ES1 has the same pinout and costs less.
  - Pins: SCLK = GPIO47, MOSI = GPIO48, MISO = GPIO42, CS = GPIO3, INT = GPIO44, RST = GPIO43.
  - CS, INT and RST each have a 10k pull-up. There is a 22 uF bulk capacitor at the socket.
  - The module draws about 130 mA at 3.3 V.
- **UART debug and I2C expansion headers removed.** Their pins now go to Ethernet. The console and flashing use the USB-C port, through the ESP32-S3's built-in USB Serial/JTAG.
- **LCSC numbers** are assigned to every part except the solder jumpers (these are PCB pads) and the 3-pin gain header. Each number was checked on its JLC part page.
- **Footprints changed to match the chosen parts:**
  - Electrolytic caps: 47 uF is now 5x5.4 mm and 220 uF is now 6.3x7.7 mm.
- **Readability:** the schematic now has the block-diagram first page, function boxes and horizontal series parts.

## Status and checks
- KiCad 7's command line has no ERC, so `check.py` stands in for it. It does the following:
  - checks every pin against its intended net;
  - finds split nets, merged nets and nets with only one pin;
  - flags inputs that have no driver.
- Run a full ERC in the KiCad 8 or 9 GUI before layout.
- **Simulated results:**
  - COS input: threshold about 1.1 V, 0.34 mA at 12 V.
  - RX buffer: flat from 30 Hz to 1 kHz at x1, x4 and x10, so CTCSS tones pass.
  - Mic preamp: 29 dB, 150 Hz to 3.4 kHz.
  - TX out: -0.9 dB, or -31 dB with the pad.
- **Not yet simulated:** the PTT heartbeat (74LVC1G123), the maximum-TOT timer (74HC4060), the LM386 and the power path. Verify these on the breadboard.

## Check before layout
1. RC210 DB9 pinout and gender against a real cable. Also check the drawing of the DB9 part (CONNFLY DS1037-09FNAKT74, C75749) against the KiCad footprint.
2. Mini-DIN-6 (CONNFLY DS1093-01-PN60, C77848) and 2.5 mm jack (Kinghelm KH-PJ-208B, C5123153) footprints.
   - Both are still `allstar:*_TBD`.
   - Their datasheet drawings could not be read from here. The PDFs are behind LCSC's viewer, and the text in them has no geometry.
   - Measure the parts, or open the drawings in a browser, when you lay out the board.
3. Check that the KH-PJ-208B is a 3-pole TRS jack.
4. K1 speaker-mic wiring and the 11 mm jack spacing, on 2 or 3 real mics.
5. DC jack polarity. Pin 1 is assumed to be centre positive.
6. 74LVC1G123 R/C range for a 470 ms pulse (470k / 1 uF).
7. Box inside and rail dimensions. The board is assumed to be 71.5 x 94 x 1.6 mm.
8. **Ethernet height.**
   - The WIZ850io stands about 17 mm above its own pins, plus the socket height. Inside the 30 mm box there is about 26 mm.
   - Use low-profile sockets, or solder the module directly.
   - Measure the row spacing between J1 and J2 on a real module. It isn't published in text.
9. SMD tact switches (C318884) are 5.1 mm, 4-pad. Confirm they fit the TL3342 footprint, or swap the footprint.
