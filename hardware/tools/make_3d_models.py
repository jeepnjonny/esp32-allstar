#!/usr/bin/env python3
"""Build simple STEP models for parts that have no vendor 3D model.

  SLP3.0-150F_LightPipe_RightAngle.step   right-angle 3 mm light pipe, L = 3.81 mm
                                           (vendor drawing: body 4.5 x 5.2, 5.4 tall,
                                           lens centre 3.9 above the board, two 1.0 mm
                                           pegs 2.5 mm apart, 1.6 mm long)
  Kycon_KMDGX-6S_6S-S4N1_approx.step       stacked dual mini-DIN-6, 14 x 20 x 27.5 mm,
                                           decks 6.5 and 21.7 mm above the board
                                           (outline only: check against the Kycon drawing)
  Bourns_PTV09A-2020F_on_RK09K_footprint.step
                                           Bourns PTV09A-2 side-mount pot, 20 mm flatted
                                           shaft, centre 10 mm above the board, placed on
                                           the JLCImport Alps RK09K footprint (same pads)

All models are in KiCad model coordinates (mm, Y up on the board, Z up off the
board) with the origin at the footprint origin, so they need no offset.

Needs build123d:  python -m pip install build123d
Run:              python hardware/tools/make_3d_models.py
"""
import os

from build123d import Box, Cylinder, Location, Rot, Color, export_step

OUT = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "kicad", "allstar.3dshapes")


def light_pipe(L=3.81):
    # footprint (screen) frame: LED centre at origin, light exits toward +Y screen
    # = -Y in model coordinates.  Block spans screen Y -3.6..1.6 -> model Y -1.6..3.6.
    block = Box(4.5, 5.2, 5.4).locate(Location((0, 1.0, 2.7)))
    pipe = Cylinder(1.5, L, rotation=(90, 0, 0)).locate(Location((0, -1.6 - L / 2, 3.9)))
    peg_a = Cylinder(0.5, 1.6).locate(Location((-1.25, 2.5, -0.8)))
    peg_b = Cylinder(0.5, 1.6).locate(Location((1.25, 2.5, -0.8)))
    led_pocket = Box(2.4, 1.6, 1.0).locate(Location((0, 0, 0.5)))
    part = block + pipe + peg_a + peg_b - led_pocket
    part.color = Color(0.95, 0.95, 0.95, 0.6)
    part.label = "SLP3.0-150F"
    return part


def kycon_dual_mini_din():
    # footprint origin = centre of the mating face at the board edge; body toward +Y
    # screen = -Y model.  Height 27.5 mm; deck centres 6.5 and 21.7 mm above the board.
    body = Box(14.0, 20.0, 27.5).locate(Location((0, -10.0, 13.75)))
    for z in (6.5, 21.7):
        body -= Cylinder(4.6, 6.0, rotation=(90, 0, 0)).locate(Location((0, -3.0 + 0.01, z)))
        body += Cylinder(0.6, 5.0, rotation=(90, 0, 0)).locate(Location((0, -3.5, z)))   # key
    body.color = Color(0.15, 0.15, 0.15)
    body.label = "KMDGX-6S/6S-S4N1 (approx)"
    return body


def ptv09a_2(L=20.0):
    # JLCImport:Pot_Alps_RK09K1110A0J frame: pins at screen Y +1.65 (model Y -1.65),
    # lugs at model Y +1.65, x +-5; shaft toward the board edge = -Y model.
    # Bourns drawing: body 10 wide, 15.5 tall, 1.5 behind and 3.5 ahead of the
    # pins; shaft dia 6, centre 10 above the board, L measured from the body back.
    yp = -1.65
    body = Box(10.0, 5.0, 15.0).locate(Location((0, yp - 1.0, 8.0)))
    shaft = Cylinder(3.0, L - 5.0, rotation=(90, 0, 0)).locate(Location((0, yp - 3.5 - (L - 5.0) / 2, 10.0)))
    part = body + (shaft - Box(7.0, 10.0, 2.0).locate(Location((0, yp - 3.5 - (L - 5.0) + 5.0, 13.5))))
    for i in (-1, 0, 1):
        part += Box(0.8, 0.3, 3.5).locate(Location((2.54 * i, yp, -1.25)))
    for x in (-5.0, 5.0):
        part += Box(0.8, 2.0, 4.0).locate(Location((x, -yp, 0.5)))
    part.color = Color(0.2, 0.2, 0.25)
    part.label = "PTV09A-2020F (approx)"
    return part


if __name__ == "__main__":
    os.makedirs(OUT, exist_ok=True)
    export_step(light_pipe(), os.path.join(OUT, "SLP3.0-150F_LightPipe_RightAngle.step"))
    export_step(kycon_dual_mini_din(), os.path.join(OUT, "Kycon_KMDGX-6S_6S-S4N1_approx.step"))
    export_step(ptv09a_2(), os.path.join(OUT, "Bourns_PTV09A-2020F_on_RK09K_footprint.step"))
    print("wrote", OUT)
