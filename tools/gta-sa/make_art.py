#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
"""Draws the companion's own pictures: the buttons, CJ's arrow and the level marks. None comes from the game.

    make_art.py packages/GTASanAndreas/dualscreen/img      (needs Pillow)
"""
import os, sys
from PIL import Image, ImageDraw

OUT = sys.argv[1]
os.makedirs(OUT, exist_ok=True)
INK = (238, 236, 240, 255)


def save(name, image, side):
    image.resize((side, side), Image.LANCZOS).save(os.path.join(OUT, name), optimize=True)


def button(name, draw):
    c, s = 100, 4
    a = Image.new("RGBA", (c * s, c * s))
    d = ImageDraw.Draw(a)
    box = (2 * s, 2 * s, (c - 2) * s, (c - 2) * s)
    d.ellipse(box, fill=(8, 10, 9, 214))
    d.ellipse(box, outline=(235, 232, 238, 190), width=3 * s)
    draw(d, s)
    save(name, a, c)


def bar(d, s, *p):
    d.rounded_rectangle([v * s for v in p], 3 * s, fill=INK)


def frame(d, s, inward):
    for x, y, u, w in ((26, 26, 1, 1), (74, 26, -1, 1), (26, 74, 1, -1), (74, 74, -1, -1)):
        k = -1 if inward else 1
        cx, cy = (x + 17 * u, y + 17 * w) if inward else (x, y)
        h, g = sorted((cx, cx + 17 * u * k)), sorted((cy, cy + 17 * w * k))
        bar(d, s, h[0], cy - 3.5, h[1], cy + 3.5)
        bar(d, s, cx - 3.5, g[0], cx + 3.5, g[1])


def target(d, s):
    d.ellipse([v * s for v in (30, 30, 70, 70)], outline=INK, width=6 * s)
    d.ellipse([v * s for v in (43, 43, 57, 57)], fill=INK)
    for p in ((46.5, 18, 53.5, 32), (46.5, 68, 53.5, 82), (18, 46.5, 32, 53.5), (68, 46.5, 82, 53.5)):
        bar(d, s, *p)


button("closer.png", lambda d, s: (bar(d, s, 28, 45, 72, 55), bar(d, s, 45, 28, 55, 72)))
button("farther.png", lambda d, s: bar(d, s, 28, 45, 72, 55))
button("follow.png", target)
button("whole.png", lambda d, s: frame(d, s, False))
button("back.png", lambda d, s: frame(d, s, True))


def mark(name, outer, inner):  # blips without a picture: white, tinted by the module
    s = 56 * 8
    a = Image.new("RGBA", (s, s))
    d = ImageDraw.Draw(a)
    d.polygon([(x * s, y * s) for x, y in outer], fill=(0, 0, 0, 255))
    d.polygon([(x * s, y * s) for x, y in inner], fill=(255, 255, 255, 255))
    save(name, a, 56)


mark("level.png", [(.15, .15), (.85, .15), (.85, .85), (.15, .85)], [(.23, .23), (.77, .23), (.77, .77), (.23, .77)])
mark("above.png", [(.5, .03), (.99, .88), (.01, .88)], [(.5, .19), (.85, .80), (.15, .80)])
mark("below.png", [(.5, .97), (.99, .12), (.01, .12)], [(.5, .81), (.85, .20), (.15, .20)])

s, c, blue = 8, 88, (24, 104, 255)  # CJ: an arrow with a white edge, in a halo
a = Image.new("RGBA", (c * s, c * s))
d = ImageDraw.Draw(a)
m = c * s / 2
arrow = [(m, m - 31 * s), (m + 23 * s, m + 24 * s), (m, m + 12 * s), (m - 23 * s, m + 24 * s)]
d.ellipse((m - 42 * s, m - 42 * s, m + 42 * s, m + 42 * s), fill=blue + (78,), outline=blue + (235,), width=int(2.6 * s))
for edge, colour in ((6.2, (0, 0, 0, 255)), (4.0, (255, 255, 255, 255)), (0, blue + (255,))):
    d.polygon(arrow, fill=colour)
    if edge:
        d.line(arrow + arrow[:2], fill=colour, width=int(2 * edge * s), joint="curve")
        for x, y in arrow:
            d.ellipse((x - edge * s, y - edge * s, x + edge * s, y + edge * s), fill=colour)
save("cj.png", a, c)
Image.new("RGB", (16, 16), (31, 56, 63)).save(os.path.join(OUT, "sea.png"))
