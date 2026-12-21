# SPDX-License-Identifier: GPL-3.0-or-later
"""Draws the pictures the companion ships: the player's marker, the pill behind names and buttons, the
ring that pulses round the villager the tracked quest sends you to, and the quest card's tick boxes.
Nothing comes from the game: the valley map is read from the player's own game files by the module,
and villagers' name pins are drawn by the module (native/modules/ddv_pin.cpp).
The font (font.png, font.mfnt) is the Exo 2 atlas tools/dragon-quest-builders-2/gen_art.py draws.
Needs Pillow.

  python3 tools/disney-dreamlight-valley/gen_art.py
"""
import pathlib
from PIL import Image, ImageDraw
IMG = pathlib.Path(__file__).resolve().parents[2] / "packages/DisneyDreamlightValley/dualscreen/img"
IMG.mkdir(parents=True, exist_ok=True)

# The marker: pink dot, white ring, and a tip showing the way the player is going (drawn 4x, then reduced).
n = 384; c = n / 2
m = Image.new("RGBA", (n, n), (0, 0, 0, 0)); d = ImageDraw.Draw(m)
d.polygon([(c, 6), (c - 70, 120), (c + 70, 120)], fill=(255, 255, 255, 255))
d.ellipse((c - 118, c - 118 + 24, c + 118, c + 118 + 24), fill=(255, 255, 255, 255))
d.polygon([(c, 34), (c - 46, 112), (c + 46, 112)], fill=(240, 96, 140, 255))
d.ellipse((c - 92, c - 92 + 24, c + 92, c + 92 + 24), fill=(240, 96, 140, 255))
m.resize((96, 96), Image.LANCZOS).save(IMG / "me.png")

# The pill behind the area name and the Whole map button (nine-slice, corners 36).
p = Image.new("RGBA", (320, 304), (0, 0, 0, 0)); d = ImageDraw.Draw(p)
d.rounded_rectangle((4, 4, 315, 299), 140, fill=(196, 160, 72, 255))
d.rounded_rectangle((20, 20, 299, 283), 124, fill=(245, 236, 210, 255))
p.resize((80, 76), Image.LANCZOS).save(IMG / "pill.png")

# The ring round the villager the tracked quest sends you to (the map pulses it; drawn 4x, then reduced).
GOLD, PALE, INK = (200, 168, 96, 255), (255, 232, 160, 255), (40, 52, 96, 255)
n = 1024; c = n // 2
r = Image.new("RGBA", (n, n), (0, 0, 0, 0)); d = ImageDraw.Draw(r)
d.ellipse((c - 400, c - 400, c + 400, c + 400), outline=GOLD, width=72)
d.ellipse((c - 400, c - 400, c + 400, c + 400), outline=PALE, width=28)
r.resize((256, 256), Image.LANCZOS).save(IMG / "ring.png")

# The quest card's boxes: open, and done (ticked).
n = 256
for name, done in (("box", False), ("tick", True)):
    b = Image.new("RGBA", (n, n), (0, 0, 0, 0)); d = ImageDraw.Draw(b)
    if done:
        d.rounded_rectangle((24, 24, n - 24, n - 24), 48, fill=GOLD)
        d.line([(72, 132), (112, 176), (188, 84)], fill=(255, 255, 255, 255), width=32, joint="curve")
    else:
        d.rounded_rectangle((24, 24, n - 24, n - 24), 48, outline=INK, width=20)
    b.resize((64, 64), Image.LANCZOS).save(IMG / f"{name}.png")
