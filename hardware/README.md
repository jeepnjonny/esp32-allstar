# ESP32-S3 AllStar node: rev A hardware (draft 3, 2026-12-04)

## What's here
- `allstar_node.pdf`: the schematic, 11 pages. Page 1 is a block diagram, and each box on it is one of the 10 sheets.
- Panel review behind draft 3 (hardware, firmware, cost): https://claude.ai/artifact/1CR3bkfxxA2MfJtzw218QM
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

## Changes in draft 3 (panel review, 2026-12-04)
The panel review linked above explains each change.
- **New optional sheet: SA818 / DRA818 1 W VHF/UHF module.**
  - It has a 7-pole harmonic low-pass filter with 2 m values fitted; the 70 cm values are in the note on the filter box.
  - It has its own supply with a Schottky drop to about 4.5 V and a 220 uF reservoir.
  - It shares the existing radio signals:
    - PTT is diode-ORed from PTT_OUT, so the module keeps the heartbeat and hardware timer.
    - SQ goes to the mini-DIN COS buffer through a jumper.
    - AF goes to mux input X3.
    - TX audio is taken before the pad and divided down.
  - Pins: UART TX on GPIO46 and RX on GPIO41. H/L is set through a 2N7002 on GPIO45.
- **Buttons:**
  - CONFIG moves to GPIO0, so holding it at power-up enters download mode, and the separate BOOT button is gone.
  - RESET is DNP (pads only).
- **Power:**
  - The buck is now the AP63201 (forced PWM, so no light-load bursts in the audio band). It follows the datasheet 5 V design: 10 uH, 150k/27k plus a 100 pF feed-forward capacitor, giving 5.24 V.
  - DC input: SMBJ18A and 24 V PTC fuses.
  - +5VA is an RC filter (4.7 ohm + 220 uF).
  - +3.3VA has its own XC6206 LDO.
  - 220 uF on +3V3 for AMS1117 stability.
- **Audio:**
  - Speaker pad 10k changed to 33k (it was driving the LM386 8.5 dB into clipping).
  - The LM386 is always powered: no supply switch means no pops, and AMP_EN (GPIO16) is freed.
  - RX inputs: 2.2k + 1 nF RF/ESD filters, 1 uF coupling, and the gain leg returns to ground.
  - Mic: 1k + 100 pF at the op-amp input; the high-pass is 1 uF (about 48 Hz, voice high-pass in DSP).
  - 1 nF at both ADC inputs, the TX node, the LM386 input and the speaker output.
  - A DNP option clocks the PCM5102A from MCLK.
- **I/O robustness:**
  - Bidirectional ESD diodes on the K1 jacks, plus a ferrite on the K1 speaker line.
  - 1 nF on every COS/CTCSS transistor base.
  - The PTT clamp is now an SMAJ15A, which clamps below the FET's 30 V.
  - PTT_SENSE read-back resistor 1k changed to 100k, so a misconfigured GPIO8 can't key the transmitter.
  - 10k pull-down on the LED data line.
- **Jonny's decisions (2026-12-04):**
  - Keep the LMV358.
  - The WS2812B is replaced by two plain 0603 LEDs: green status on GPIO40 and red transmit on GPIO16. Put them at the front edge under light pipes.
  - The 74HC4060 hardware time-out timer is removed. The heartbeat monostable still drops PTT within about 470 ms if the CPU hangs, and the time-out timer runs in firmware.
  - **The board is 4-layer:** signal / solid GND / power / signal.
- **Cost:**
  - Extended (loading-fee) parts on the main board: 22 down to 16, with the WS2812B and 74HC4060 gone. Removed: both ferrites, the 2.2 uF, 330 nF and 47 uF parts, and the separate 100 uF electrolytic. Added: one ESD diode type.
  - Out-of-stock parts replaced: the WS2812B (now C114586) and the 220 uF electrolytic (now C3345).

## Changes in draft 2
- **Ethernet add-on.** There is a new socket (two 1x6 female headers) for a WIZ850io or USR-ES1 W5500 module. The USR-ES1 has the same pinout and costs less.
  - Pins: SCLK = GPIO47, MOSI = GPIO48, MISO = GPIO42, CS = GPIO3, INT = GPIO44, RST = GPIO43.
  - CS, INT and RST each have a 10k pull-up. There is a 22 uF bulk capacitor at the socket.
  - The module draws about 130 mA at 3.3 V.
- **UART debug and I2C expansion headers removed.** Their pins now go to Ethernet. The console and flashing use the USB-C port, through the ESP32-S3's built-in USB Serial/JTAG.
- **LCSC numbers** are assigned to every part except the solder jumpers (these are PCB pads) and the 3-pin gain header. Each number was checked on its JLC part page.
- **Footprints changed to match the chosen parts:**
  - Electrolytic caps: 47 uF is now 5x5.4 mm and 220 uF is now 6.3x7.7 mm.
- **Readability:** the schematic now has the block-diagram first page, function boxes and horizontal series parts.

## Layout rules (from the panel review)
1. **Ground:** one solid, unsplit ground plane; don't split AGND. Tie the converter AGND/DGND pins straight to the plane at the chip. Separate by zones instead:
   - buck and power in one corner;
   - the module, its antenna connector and the optional SA818 in another;
   - audio in the middle, away from both.
   The board is 4-layer (decided 2026-12-04). Layer 2 is unbroken ground under everything; route audio on layer 1 over it.
2. **Buck:** keep the input-cap, IC and SW loop tiny. Don't route audio near or under L1.
3. **Return currents:** don't let the AMS1117, ESP32, W5500 or SA818 return currents cross under the op-amps, mux, ADC or mic bias. The LM386 returns to its own local area by its bulk capacitor.
4. **Digital lines:** keep MCLK, BCLK and WS short, with the 33 ohm at the ESP end. Keep them and the SPI lines at least 3 mm from analog traces.
5. **Connectors:** put the 100 pF/1 nF RF caps within 3 mm of the connector pins, each with its own via. Bond the DB9 shell and connector ground to the aluminium box at the rear panel.
6. **ESP32 EPAD:** stitch it to the ground plane with a via array.
7. **Front panel (2 mm plate, PCB front edge 1 mm behind its inside face):**
   - LEDs D4/D5 use `allstar:LED_0603_LightPipe_SLP3.0`: the 0603 LED sits under a 3 mm right-angle light pipe (SLP3.0-L, L = 3.81 mm, two pegs in 1.15 mm NPTH). Place each so the "PCB edge" line on Dwgs.User sits on the board edge (LED centre 3.41 mm in from the edge). The pipe tip then ends flush with the outside of the panel. Panel holes 3.2 mm, 3.9 mm above the PCB top, centres at least 5 mm apart (pipe body is 4.5 mm wide).
   - CONFIG (SW2) is a 6x6 mm right-angle tact switch with a metal bracket, stem height 7 mm (AliExpress; the ALPS SKHHLUA010, LCSC C139764, fits the same holes). Footprint `SW_Tactile_SKHH_Angled`: pins 4.5 mm apart, bracket legs 7.0 mm apart and 2.5 mm behind the pins, the same pattern C&K PTS645V uses. Put the pin row 2.55 mm in from the board edge so the switch body front sits on the edge; a 7 mm stem then stands about 0.5-1 mm proud of the panel. Panel hole 4-4.5 mm, about 3.5 mm above the PCB. Caliper the pins and legs on a sample before ordering boards.
   - Light-pipe dimensions come from the seller's drawing. Check a sample before ordering boards.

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
9. **Optional radio module:**
   - The SA818S-V is out of stock at LCSC; buy an SA818/DRA818 from AliExpress and hand-solder it.
   - Draw its footprint from the EasyEDA model (`allstar:SA818_TBD`).
   - Fit a shield can over the module and filter.
   - Verify the filter on a spectrum analyser before transmitting into an antenna.
   - Route the RF path as a 50 ohm grounded coplanar trace with a via fence.
10. **BOM lines marked "check":** confirm the LCSC number and fit before ordering (PTC fuse, 10 uH inductor, ESD diode, 39 pF, 75 nH, SMA connector).
11. **USB-only power:** the AMS1117 needs about 1.1 V of headroom. Use a short cable and a 5.1 V supply. With USB only, firmware should force the radio module to low power.
12. SMD tact switches (C318884) are 5.1 mm, 4-pad. Confirm they fit the TL3342 footprint, or swap the footprint.
