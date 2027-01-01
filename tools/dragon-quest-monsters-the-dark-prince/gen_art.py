#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
# Draws every picture of the package (own work, no game art), with Pillow:  gen_art.py [OUT_DIR]
import math, os, sys
from PIL import Image, ImageDraw, ImageFilter
OUT = (sys.argv[1:] or [os.path.join(os.path.dirname(os.path.abspath(__file__)), '../../packages/DragonQuestMonstersTheDarkPrince/dualscreen/img')])[0]; Z = 4
INK, PALE = (13, 24, 44, 255), (255, 248, 230, 255)
def canvas(n=96): im = Image.new('RGBA', (n * Z, n * Z)); return im, ImageDraw.Draw(im)
def save(im, name, n=None):
    im = im.resize((im.width // Z, im.height // Z), Image.LANCZOS); im.save(f'{OUT}/{name}.png', optimize=True)
S = lambda *v: [x * Z for x in v]
def P(d, pts, fill): d.polygon([(x * Z, y * Z) for x, y in pts], fill=fill)
def badge(d, colour): d.ellipse(S(4, 4, 92, 92), fill=INK); d.ellipse(S(9, 9, 87, 87), fill=PALE); d.ellipse(S(14, 14, 82, 82), fill=colour)
def L(d, pts, w, fill=PALE): d.line([(x * Z, y * Z) for x, y in pts], fill=fill, width=w * Z, joint='curve'); [d.ellipse(S(x - w / 2, y - w / 2, x + w / 2, y + w / 2), fill=fill) for x, y in pts]
im, d = canvas(); badge(d, (58, 112, 190, 255)); L(d, [(27, 34), (27, 64)], 6); L(d, [(27, 56), (69, 56), (69, 64)], 6); d.rounded_rectangle(S(43, 43, 71, 54), 5 * Z, fill=PALE); d.ellipse(S(31, 42, 42, 53), fill=PALE); save(im, 'inn')
im, d = canvas(); badge(d, (186, 132, 32, 255)); d.ellipse(S(26, 26, 70, 70), fill=PALE); d.ellipse(S(32, 32, 64, 64), fill=(186, 132, 32, 255)); L(d, [(48, 38), (48, 58)], 6); save(im, 'bank')
im, d = canvas(); badge(d, (46, 140, 96, 255)); P(d, [(30, 42), (66, 42), (70, 70), (26, 70)], PALE); d.arc(S(37, 25, 59, 55), 180, 360, fill=PALE, width=5 * Z); save(im, 'shop')
im, d = canvas(); badge(d, (128, 82, 190, 255))
for r, a in ((24, 0), (15, 150)): d.arc(S(48 - r, 48 - r, 48 + r, 48 + r), a, a + 250, fill=PALE, width=6 * Z)
d.ellipse(S(43, 43, 53, 53), fill=PALE); save(im, 'travel')
im, d = canvas(); badge(d, (96, 108, 132, 255)); L(d, [(38, 26), (38, 70)], 5); L(d, [(58, 26), (58, 70)], 5); [L(d, [(38, y), (58, y)], 5) for y in (35, 48, 61)]; save(im, 'ladder')
im, d = canvas(); badge(d, (34, 128, 146, 255)); d.rounded_rectangle(S(28, 24, 54, 72), 3 * Z, fill=PALE); d.ellipse(S(45, 45, 51, 51), fill=(34, 128, 146, 255)); L(d, [(58, 48), (74, 48)], 5); P(d, [(68, 38), (80, 48), (68, 58)], PALE); save(im, 'exit')
im, d = canvas(192)
for g, c in ((0, INK), (5, PALE), (10, (214, 46, 58, 255))): d.ellipse(S(36 + 2 * g, 8 + 2 * g, 156 - 2 * g, 128 - 2 * g), fill=c); P(d, [(46 + g * 2.1, 96 - g * .4), (146 - g * 2.1, 96 - g * .4), (96, 190 - g * 3.8)], c)
d.ellipse(S(76, 48, 116, 88), fill=PALE); half = im.resize((im.width // 2, im.height // 2), Image.LANCZOS); im = Image.new('RGBA', im.size); im.paste(half, (im.width // 4, 0)); save(im, 'pin')   # its tip is the middle of the picture
im, d = canvas(); P(d, [(48, 2), (86, 90), (48, 71), (10, 90)], INK); P(d, [(48, 14), (77, 80), (48, 65), (19, 80)], PALE); P(d, [(48, 22), (71, 73), (48, 60)], (244, 176, 24, 255)); P(d, [(48, 22), (48, 60), (25, 73)], (255, 212, 72, 255)); save(im, 'arrow')
SEASON = {'spring': (245, 146, 190), 'summer': (255, 190, 52), 'autumn': (232, 112, 44), 'winter': (120, 196, 250)}
def glyph(d, s, c):
    if s == 'spring':
        for i in range(5):
            a = -math.pi / 2 + i * 2 * math.pi / 5; x, y = 48 + 14 * math.cos(a), 48 + 14 * math.sin(a); d.ellipse(S(x - 11, y - 11, x + 11, y + 11), fill=c)
        d.ellipse(S(42, 42, 54, 54), fill=(255, 226, 120, 255) if c == PALE else INK)
    elif s == 'summer':
        d.ellipse(S(35, 35, 61, 61), fill=c); [L(d, [(48 + 19 * math.cos(a), 48 + 19 * math.sin(a)), (48 + 27 * math.cos(a), 48 + 27 * math.sin(a))], 5, c) for a in [i * math.pi / 4 for i in range(8)]]
    elif s == 'autumn':
        P(d, [(48, 20), (56, 33), (70, 30), (67, 45), (77, 54), (62, 60), (52, 63), (48, 64), (44, 63), (34, 60), (19, 54), (29, 45), (26, 30), (40, 33)], c); L(d, [(48, 58), (48, 77)], 5, c)
    else:
        for a in (0, math.pi / 3, 2 * math.pi / 3):
            L(d, [(48 - 27 * math.cos(a), 48 - 27 * math.sin(a)), (48 + 27 * math.cos(a), 48 + 27 * math.sin(a))], 5, c)
            for e in (0, math.pi):
                x, y = 48 + 16 * math.cos(a + e), 48 + 16 * math.sin(a + e); [L(d, [(x, y), (x + 9 * math.cos(a + e + t), y + 9 * math.sin(a + e + t))], 4, c) for t in (.8, -.8)]
for s, c in SEASON.items():
    im, d = canvas(); d.ellipse(S(2, 2, 94, 94), fill=PALE); d.ellipse(S(7, 7, 89, 89), fill=c + (255,)); glyph(d, s, PALE); save(im, s)
    im, d = canvas(); d.ellipse(S(12, 12, 84, 84), fill=(30, 50, 80, 255)); glyph(d, s, tuple(int(x * .45 + y * .55) for x, y in zip(c, (30, 50, 80))) + (255,)); save(im.resize(im.size), s + '_off')
def frame(name, fill, w=96, h=96, cut=16):   # a panel with cut corners and a double line, stretched by its middle
    im, d = canvas(w); box = lambda g: [(g + cut, g), (w - g - cut, g), (w - g, g + cut), (w - g, h - g - cut), (w - g - cut, h - g), (g + cut, h - g), (g, h - g - cut), (g, g + cut)]
    P(d, box(1), (232, 214, 160, 255)); P(d, box(4), fill); save(im, name)
frame('card', (19, 35, 62, 255)); frame('window', (13, 31, 47, 255))
im, d = canvas(); P(d, [(x, y) for x, y in ((14, 14), (40, 14), (40, 22), (22, 22), (22, 40), (14, 40))], PALE)
for sx, sy in ((1, 0), (0, 1), (1, 1)): P(d, [(96 - x if sx else x, 96 - y if sy else y) for x, y in ((14, 14), (40, 14), (40, 22), (22, 22), (22, 40), (14, 40))], PALE)
save(im, 'whole')
Image.new('RGB', (4, 4), (13, 31, 47)).save(f'{OUT}/blank.png')   # the ground colour of the map window
