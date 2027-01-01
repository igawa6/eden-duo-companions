#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
# Draws every picture of the package (own work, no game art), with Pillow:  gen_art.py [OUT_DIR]
import math, os, sys
from PIL import Image, ImageDraw
OUT = (sys.argv[1:] or [os.path.join(os.path.dirname(os.path.abspath(__file__)), '../../packages/DragonQuestMonstersTheWitheredWorld/dualscreen/img')])[0]; Z = 4
INK, PALE, GROUND = (9, 26, 20, 255), (246, 250, 236, 255), (16, 41, 31)
def canvas(n=96): im = Image.new('RGBA', (n * Z, n * Z)); return im, ImageDraw.Draw(im)
def save(im, name): im.resize((im.width // Z, im.height // Z), Image.LANCZOS).save(f'{OUT}/{name}.png', optimize=True)
S = lambda *v: [x * Z for x in v]
def P(d, pts, fill): d.polygon([(x * Z, y * Z) for x, y in pts], fill=fill)
def L(d, pts, w, fill=PALE): d.line([(x * Z, y * Z) for x, y in pts], fill=fill, width=int(w * Z), joint='curve'); [d.ellipse(S(x - w / 2, y - w / 2, x + w / 2, y + w / 2), fill=fill) for x, y in pts]
im, d = canvas(); d.ellipse(S(4, 4, 92, 92), fill=INK); d.ellipse(S(9, 9, 87, 87), fill=PALE); d.ellipse(S(14, 14, 82, 82), fill=(38, 132, 120, 255))   # a doorway and the way through it
d.rounded_rectangle(S(28, 24, 54, 72), 3 * Z, fill=PALE); d.ellipse(S(45, 45, 51, 51), fill=(38, 132, 120, 255)); L(d, [(58, 48), (74, 48)], 5); P(d, [(68, 38), (80, 48), (68, 58)], PALE); save(im, 'exit')
im, d = canvas(); P(d, [(48, 2), (86, 90), (48, 71), (10, 90)], INK); P(d, [(48, 14), (77, 80), (48, 65), (19, 80)], PALE); P(d, [(48, 22), (71, 73), (48, 60)], (240, 138, 28, 255)); P(d, [(48, 22), (48, 60), (25, 73)], (255, 184, 64, 255)); save(im, 'arrow')
def leaf(name, colour, vein, turn):   # a green leaf, a turning one, a withered one
    im, d = canvas(120); side = [(60 + s * 33 * math.sin(math.pi * t) ** .8 * (1 - .25 * t), 104 - 92 * t) for s, ts in ((1, range(0, 41)), (-1, range(40, -1, -1))) for t in [x / 40 for x in ts]]
    P(d, side, colour); L(d, [(60, 116), (60, 26)], 4, vein)
    for y in (88, 70, 52): [L(d, [(60, y), (60 + s * 19 * y / 88, y - 15)], 3, vein) for s in (1, -1)]
    save(im.rotate(turn, Image.BICUBIC), name)
leaf('leaf0', (112, 186, 92, 255), (54, 118, 62, 255), 24); leaf('leaf1', (238, 184, 74, 255), (176, 116, 34, 255), 0); leaf('leaf2', (178, 108, 62, 255), (112, 62, 38, 255), -24)
def frame(name, fill, w=96, r=18):   # a soft panel with one fine line, stretched by its middle
    im, d = canvas(w); d.rounded_rectangle(S(1, 1, w - 1, w - 1), r * Z, fill=(126, 164, 120, 255)); d.rounded_rectangle(S(4, 4, w - 4, w - 4), (r - 3) * Z, fill=fill); save(im, name)
frame('card', (22, 54, 42, 255)); frame('window', GROUND + (255,))
im, d = canvas(); d.rounded_rectangle(S(4, 4, 92, 92), 18 * Z, fill=(9, 26, 20, 200)); corner = ((20, 20), (42, 20), (42, 28), (28, 28), (28, 42), (20, 42))
for sx, sy in ((0, 0), (1, 0), (0, 1), (1, 1)): P(d, [(96 - x if sx else x, 96 - y if sy else y) for x, y in corner], PALE)
save(im, 'whole')
Image.new('RGBA', (4, 4)).save(f'{OUT}/none.png'); Image.new('RGB', (4, 4), GROUND).save(f'{OUT}/blank.png')   # nothing, and the ground of the map window
