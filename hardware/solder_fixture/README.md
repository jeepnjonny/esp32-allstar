# Solder fixture for the hand-soldered parts

A 3D-printed cradle that holds the node board upside down and keeps the loose
through-hole parts against it while you solder them. One piece, printed flat
with no supports.

![Fixture](preview/fixture.png)

## What it holds

| Parts | How they stay in |
|---|---|
| J4, J5, J6, J7, J9, J14 (1x3 headers) | Post under the plastic, slot for the pins |
| J12, J13 (Ethernet sockets) | 3 mm deep cup that keeps them upright |
| J2 (DC jack), J8 (CAT jack), J10 (K1 jacks) | Flat pad. The pegs on J8 and J10 are 0.9 mm in 1.2 mm holes, so they locate the jack but do not grip |
| J3 (mini-DIN), RV1 (pot), SW2 (CONFIG) | Hold themselves with board locks or snap-in legs. The fixture only leaves room for them |
| U5 (ESP32 module), J11 (speaker connector) | Surface mount, fitted by JLCPCB. The fixture clears them |

Three posts under bare board stop it bending under the iron.

## Printing

- `stl/solder_fixture.stl`, 154 x 98.6 x 34.7 mm, about 75 cm3 of model volume.
- PETG or ASA; PLA can soften next to the iron. 0.2 mm layers, 3 walls, 15 to
  20 % infill, no supports, base on the bed.

## Use

1. If JLCPCB did not fit U5 and J11, solder them first, from the top.
2. With the board component side up, press in J3, RV1 and SW2, then put the
   loose parts in their holes.
3. Lower the fixture upside down over the board. The dual mini-DIN goes in the
   notch that is open at the edge. If it does not seat, do not force it: turned
   the other way round, its posts hit the small parts.
4. Press the four side clips over the board edges, hold both together and turn
   them over.
5. Check that every pin shows and every part is flat. Solder one pin of each
   part, check again, then solder the rest.
6. Pull the clip tabs outward and lift the board out.

![Board above the fixture](preview/board_lowered.png)

![Board in the fixture, solder side up](preview/in_use.png)

![Section through the J6 and J14 pin slots](preview/section.png)

## If a part does not sit right

Supports stop 0.2 mm short of each part (`PART_GAP` in `make_fixture.py`), so
that no part lifts the board off its ledges. If a part hangs low, put a strip of
card on its support. If a part lifts the board, sand its support or raise
`PART_GAP`.

## Limits

- Not printed or tried yet. It was checked against the KiCad 3D models: 0.2 mm
  under each supported part and at least 1.4 mm to every other part.
- The heights come from those models, so measure your own DC jack (11.0 mm) and
  sockets (8.5 mm) first. Change the numbers at the top of `make_fixture.py` if
  they differ. The J3 model is approximate, so the base is open under it: it can
  be up to 30.5 mm tall.
- It fits the board layout of 2026-12-23. The script stops if one of these parts
  has moved in `allstar_node.kicad_pcb`.

## Rebuild

```
python -m pip install manifold3d
python hardware/solder_fixture/make_fixture.py
```
