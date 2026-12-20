# SPDX-License-Identifier: GPL-3.0-or-later
"""Draws packages/TheWitcher3/dualscreen/img/pill.png: the dark, gold-edged pill behind the hub
name and the two buttons (a 9-slice, 36 px corners). Needs Pillow.

  python3 tools/the-witcher-3/gen_art.py
"""
import pathlib
from PIL import Image, ImageDraw

ROOT = pathlib.Path(__file__).resolve().parents[2]
OUT = ROOT / "packages/TheWitcher3/dualscreen/img/pill.png"
S = 4  # drawn at 4x, then shrunk for smooth edges
W, H, R = 80, 76, 34
img = Image.new("RGBA", (W * S, H * S), (0, 0, 0, 0))
d = ImageDraw.Draw(img)
d.rounded_rectangle([0, 0, W * S - 1, H * S - 1], radius=R * S, fill=(201, 162, 90, 255))  # gold edge
d.rounded_rectangle([3 * S, 3 * S, (W - 3) * S - 1, (H - 3) * S - 1], radius=(R - 3) * S, fill=(26, 23, 18, 236))
img.resize((W, H), Image.LANCZOS).save(OUT, optimize=True)
print(OUT.relative_to(ROOT))
