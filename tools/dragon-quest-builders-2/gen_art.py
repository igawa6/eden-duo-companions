# SPDX-License-Identifier: GPL-3.0-or-later
"""Draws every picture the companion ships: font atlas, page backgrounds, small icons.
All drawn here; nothing comes from the game. Text is Exo 2 (SIL OFL 1.1), the variable font from
https://github.com/google/fonts/tree/main/ofl/exo2 -- pass its .ttf. Needs Pillow.

  python3 tools/dragon-quest-builders-2/gen_art.py "Exo2[wght].ttf"
"""
import math, pathlib, random, struct, sys
from PIL import Image, ImageChops, ImageDraw, ImageFilter, ImageFont
OUT = pathlib.Path(__file__).resolve().parents[2] / "packages/DragonQuestBuilders2/dualscreen"; IMG = OUT / "img"; IMG.mkdir(parents=True, exist_ok=True)
FONT = sys.argv[1]
W, H, SS = 1240, 1080, 2

def exo(size, weight):
    f = ImageFont.truetype(FONT, size); f.set_variation_by_axes([weight]); return f

def font_atlas(cap=60):
    """MFNT metrics + PNG. The app samples nearest, so glyphs are drawn at 60 px capitals, which
    text_scale 12, 6, 4 and 3 reduce by whole numbers, and are softened a touch for those."""
    size = 10
    while exo(size, 600).getbbox("H", anchor="ls")[1] > -cap: size += 1
    f = exo(size, 600); cols, cw, ch = 16, 110, 110; first, last = 0x20, 0xFF
    rows = math.ceil((last - first + 1) / cols); atlas = Image.new("L", (cols * cw, rows * ch + 2), 0)
    recs = [(0, rows * ch + 1, 1, 1, 0, 0, 30)]
    for i, cp in enumerate(range(first, last + 1)):
        c = chr(cp); adv = round(f.getlength(c)); gx, gy = i % cols * cw, i // cols * ch
        if c.isspace() or 0x7F <= cp < 0xA1 or cp == 0xAD:
            recs.append((0, rows * ch + 1, 1, 1, 0, 0, adv or 30)); continue
        cell = Image.new("L", (cw, ch), 0); ImageDraw.Draw(cell).text((10, 82), c, 255, f, anchor="ls")
        cell = cell.filter(ImageFilter.GaussianBlur(0.75)).point(lambda v: 0 if v < 10 else v)
        x0, y0, x1, y1 = cell.getbbox(); atlas.paste(cell, (gx, gy))
        recs.append((gx + x0, gy + y0, x1 - x0, y1 - y0, x0 - 10, 82 - y0, adv))
    rgba = Image.new("RGBA", atlas.size, (255, 255, 255, 0)); rgba.putalpha(atlas); rgba.save(OUT / "font.png", optimize=True)
    head = bytearray(0x60); head[:4] = b"MFNT"; struct.pack_into("<II", head, 0x1C, cap, len(recs)); struct.pack_into("<I", head, 0x28, 0x60)
    (OUT / "font.mfnt").write_bytes(bytes(head) + b"".join(struct.pack("<HHHHhhH", *r) for r in recs))

def sky():
    """Deep space: indigo to violet, two soft nebulae, stars."""
    small = Image.new("RGB", (62, 54))
    for y in range(54):
        for x in range(62):
            t = y / 53; a = math.exp(-(((x - 50) / 22) ** 2 + ((y - 8) / 16) ** 2)); b = math.exp(-(((x - 6) / 20) ** 2 + ((y - 46) / 15) ** 2))
            small.putpixel((x, y), (int(9 + 12 * t + 52 * a + 10 * b), int(11 + 4 * t + 16 * a + 46 * b), int(38 + 20 * t + 62 * a + 60 * b)))
    im = small.resize((W, H), Image.BICUBIC); d = ImageDraw.Draw(im, "RGBA"); r = random.Random(5)
    for _ in range(330):
        x, y, v = r.randrange(W), r.randrange(H), r.random(); s = 1 if v < .85 else 2
        c = r.choice([(255, 255, 255), (190, 215, 255), (255, 225, 190)]); d.ellipse((x, y, x + s, y + s), fill=c + (int(70 + 150 * v),))
    return im

def panel(im, box, glow=(126, 108, 255)):
    """A Dragon Quest window: dark glass, a light rounded rule set in from the edge, neon bloom."""
    x0, y0, x1, y1 = box
    lay = Image.new("RGBA", (W, H), glow + (0,)); ImageDraw.Draw(lay).rounded_rectangle(box, 30, outline=glow + (150,), width=8)
    im.paste(Image.alpha_composite(im.convert("RGBA"), lay.filter(ImageFilter.GaussianBlur(12))).convert("RGB"))
    big = Image.new("RGBA", ((x1 - x0) * SS, (y1 - y0) * SS), (0, 0, 0, 0)); d = ImageDraw.Draw(big); w, h = big.size
    d.rounded_rectangle((0, 0, w - 1, h - 1), 28 * SS, fill=(10, 10, 34, 222))
    d.rounded_rectangle((7 * SS, 7 * SS, w - 1 - 7 * SS, h - 1 - 7 * SS), 22 * SS, outline=(222, 224, 255, 235), width=3 * SS)
    big = big.resize((x1 - x0, y1 - y0), Image.LANCZOS); im.paste(big, (x0, y0), big)

def caption(im, xy, text, size=34, color=(168, 176, 232), anchor="ls", weight=600):
    ImageDraw.Draw(im).text(xy, text, color, exo(size, weight), anchor=anchor)

# Icons are drawn on a 100-unit square.
def heart(d, s, c):
    d.ellipse((s*8, s*14, s*54, s*58), fill=c); d.ellipse((s*46, s*14, s*92, s*58), fill=c); d.polygon([(s*12, s*46), (s*88, s*46), (s*50, s*90)], fill=c)
def meat(d, s, c):
    d.line((s*52, s*52, s*82, s*82), fill=(245, 238, 222), width=int(s*11)); d.ellipse((s*72, s*80, s*88, s*96), fill=(245, 238, 222)); d.ellipse((s*80, s*72, s*96, s*88), fill=(245, 238, 222))
    d.ellipse((s*8, s*8, s*66, s*66), fill=c); d.arc((s*17, s*17, s*56, s*56), 170, 260, fill=(255, 232, 200), width=int(s*6))
def sword(d, s, c):
    d.polygon([(s*90, s*6), (s*94, s*10), (s*88, s*30), (s*42, s*70), (s*30, s*58), (s*70, s*12)], fill=c); d.line((s*22, s*50, s*50, s*78), fill=(255, 208, 92), width=int(s*9)); d.line((s*34, s*66, s*10, s*90), fill=(196, 140, 88), width=int(s*11))
def shield(d, s, c):
    d.polygon([(s*12, s*14), (s*50, s*6), (s*88, s*14), (s*84, s*58), (s*50, s*94), (s*16, s*58)], fill=c); d.polygon([(s*50, s*20), (s*74, s*25), (s*71, s*53), (s*50, s*76)], fill=(255, 255, 255, 90))
def hammer(d, s, c):
    d.line((s*56, s*44, s*14, s*90), fill=(196, 140, 88), width=int(s*12)); d.polygon([(s*34, s*26), (s*60, s*4), (s*94, s*42), (s*68, s*64)], fill=c)
def armour(d, s, c):
    d.polygon([(s*30, s*10), (s*42, s*20), (s*58, s*20), (s*70, s*10), (s*94, s*26), (s*84, s*46), (s*74, s*42), (s*74, s*92), (s*26, s*92), (s*26, s*42), (s*16, s*46), (s*6, s*26)], fill=c)
def sun(d, s, c):
    for k in range(8):
        a = k * math.pi / 4; d.line((s*(50 + 30*math.cos(a)), s*(50 + 30*math.sin(a)), s*(50 + 45*math.cos(a)), s*(50 + 45*math.sin(a))), fill=c, width=int(s*8))
    d.ellipse((s*27, s*27, s*73, s*73), fill=c)
def search(d, s, c):
    d.ellipse((s*12, s*12, s*66, s*66), outline=c, width=int(s*10)); d.line((s*60, s*60, s*88, s*88), fill=c, width=int(s*13))
def bag(d, s, c):
    d.arc((s*32, s*6, s*68, s*46), 180, 360, fill=c, width=int(s*8)); d.rounded_rectangle((s*14, s*28, s*86, s*92), int(s*16), fill=c); d.rounded_rectangle((s*32, s*52, s*68, s*76), int(s*7), fill=(10, 10, 34))
def person(d, s, c):
    d.ellipse((s*30, s*8, s*70, s*48), fill=c); d.pieslice((s*12, s*54, s*88, s*130), 180, 360, fill=c)
def island(d, s, c):
    d.pieslice((s*8, s*56, s*92, s*116), 180, 360, fill=c); d.line((s*52, s*62, s*58, s*28), fill=c, width=int(s*8))
    for a, b in ((20, 24), (88, 20), (30, 8), (80, 44)): d.line((s*58, s*28, s*a, s*b), fill=c, width=int(s*9))
def chart(d, s, c):
    for k, (x, top) in enumerate(((8, 24), (36, 12), (64, 24))):
        o = 12 if k % 2 == 0 else -12; a = (s*x, s*top); b = (s*(x + 26), s*(top - o)); d.polygon([a, b, (b[0], b[1] + s*64), (a[0], a[1] + s*64)], fill=c)
    d.line((s*20, s*66, s*34, s*50), fill=(10, 10, 34), width=int(s*6)); d.line((s*44, s*52, s*56, s*58), fill=(10, 10, 34), width=int(s*6)); d.ellipse((s*68, s*34, s*82, s*48), fill=(10, 10, 34))
def aim(d, s, c):
    d.ellipse((s*20, s*20, s*80, s*80), outline=c, width=int(s*9)); d.ellipse((s*40, s*40, s*60, s*60), fill=c)
    for a in ((50, 4, 50, 24), (50, 76, 50, 96), (4, 50, 24, 50), (76, 50, 96, 50)): d.line([s*v for v in a], fill=c, width=int(s*9))
def pin(d, s, c):
    d.ellipse((s*10, s*10, s*90, s*90), fill=(255, 255, 255)); d.ellipse((s*18, s*18, s*82, s*82), fill=(26, 20, 70)); d.ellipse((s*28, s*28, s*72, s*72), fill=c); d.ellipse((s*36, s*34, s*52, s*48), fill=(255, 255, 255))
def icon(fn, c, n):
    im = Image.new("RGBA", (n * 4, n * 4), (0, 0, 0, 0)); fn(ImageDraw.Draw(im), n * 4 / 100, c); return im.resize((n, n), Image.LANCZOS)
def stamp(im, fn, c, xy, n):
    i = icon(fn, c, n); g = Image.new("RGBA", (n + 40, n + 40), c[:3] + (0,)); g.paste(i, (20, 20), i)
    a = g.getchannel("A").filter(ImageFilter.GaussianBlur(9)).point(lambda v: int(v * .55)); flat = Image.new("RGB", g.size, c[:3])
    im.paste(flat, (xy[0] - 20, xy[1] - 20), a); im.paste(i, xy, i)

PINK, GOLD, ORANGE, ICE, SKY, MINT = (255, 104, 148), (255, 208, 92), (255, 164, 84), (190, 222, 255), (112, 178, 255), (112, 232, 196)

def save(im, name): im.convert("RGB").save(IMG / name, optimize=True)

font_atlas()
base = sky()
you = base.copy()
panel(you, (24, 22, 1216, 176))
caption(you, (1010, 118), "LEVEL", 34, anchor="rs")
panel(you, (24, 196, 1216, 470)); stamp(you, heart, PINK, (66, 226), 82); stamp(you, meat, ORANGE, (66, 354), 82)
caption(you, (176, 280), "HP", 38); caption(you, (176, 408), "Hunger", 38)
panel(you, (24, 490, 610, 634)); stamp(you, sword, ICE, (62, 518), 84); caption(you, (172, 576), "Attack", 38)
panel(you, (630, 490, 1216, 634)); stamp(you, shield, SKY, (668, 518), 84); caption(you, (778, 576), "Defence", 38)
panel(you, (24, 654, 1216, 944))
for k, (fn, c, t) in enumerate([(sword, ICE, "Weapon"), (hammer, GOLD, "Hammer"), (armour, MINT, "Armour"), (shield, SKY, "Shield")]):
    x, y = 62 + k % 2 * 586, 692 + k // 2 * 112
    stamp(you, fn, c, (x, y), 62); caption(you, (x + 84, y + 18), t, 28)
save(you, "you.png")

bagp = base.copy(); panel(bagp, (24, 206, 1216, 944)); save(bagp, "bag.png")
keys = base.copy(); panel(keys, (24, 22, 1216, 150)); stamp(keys, search, ICE, (62, 56), 58); panel(keys, (24, 168, 1216, 500)); save(keys, "search.png")
types = base.copy(); caption(types, (620, 86), "Show one type", 50, (255, 255, 255), "ms"); save(types, "types.png")

isle = base.copy()
panel(isle, (24, 22, 1216, 330), (255, 104, 148)); stamp(isle, heart, PINK, (84, 92), 168)
caption(isle, (310, 110), "Gratitude points", 40)
panel(isle, (24, 350, 1216, 600)); stamp(isle, sun, GOLD, (62, 382), 64); caption(isle, (150, 428), "Day and night", 40)
panel(isle, (24, 620, 610, 944)); stamp(isle, bag, MINT, (62, 652), 60); caption(isle, (146, 696), "Your bag", 40)
panel(isle, (630, 620, 1216, 944)); stamp(isle, island, SKY, (668, 650), 64); caption(isle, (756, 696), "Where you are", 40)
for k, t in enumerate(("X", "Y", "Z")): caption(isle, (690, 770 + k * 66), t, 40)
save(isle, "isle.png")

mapp = base.copy(); panel(mapp, (24, 22, 1216, 944)); save(mapp, "map.png")

wait = base.copy(); panel(wait, (120, 300, 1120, 760)); stamp(wait, island, MINT, (560, 344), 120); save(wait, "wait.png")

# The day bar: one tone, the marker on it is the value.
bar = Image.new("RGB", (1096, 36), (74, 70, 150)); m = Image.new("L", (1096 * 4, 144), 0); ImageDraw.Draw(m).rounded_rectangle((0, 0, 4383, 143), 72, fill=255)
bar = bar.convert("RGBA"); bar.putalpha(m.resize((1096, 36), Image.LANCZOS)); bar.save(IMG / "daybar.png")
icon(sun, GOLD + (255,), 72).save(IMG / "marker.png")
for n, fn in (("tab_you", person), ("tab_bag", bag), ("tab_isle", island), ("tab_map", chart), ("aim", aim), ("find", search)):
    icon(fn, (255, 255, 255, 255), 54).save(IMG / f"{n}.png")

icon(pin, GOLD + (255,), 64).save(IMG / "me.png")
Image.new("RGB", (8, 8), (21, 20, 58)).save(IMG / "sea.png")

def slab(name, fill, rule, w=96, h=96, r=24):
    big = Image.new("RGBA", (w * 4, h * 4), (0, 0, 0, 0)); d = ImageDraw.Draw(big)
    d.rounded_rectangle((2, 2, w * 4 - 3, h * 4 - 3), r * 4, fill=fill, outline=rule, width=10); big.resize((w, h), Image.LANCZOS).save(IMG / name)
slab("key.png", (34, 32, 84, 255), (126, 120, 220, 255)); slab("chip.png", (20, 19, 56, 240), (120, 116, 210, 255)); slab("chip_on.png", (106, 78, 240, 255), (222, 224, 255, 255))
slab("row.png", (30, 28, 76, 215), (58, 54, 128, 255), r=16)

def fill(name, a, b, w, h=44):
    g = Image.new("RGB", (w, 1)); [g.putpixel((x, 0), tuple(int(p + (q - p) * x / (w - 1)) for p, q in zip(a, b))) for x in range(w)]
    g = g.resize((w, h)); d = ImageDraw.Draw(g, "RGBA"); d.rectangle((0, 4, w, 12), fill=(255, 255, 255, 60)); g.save(IMG / name)
fill("hp.png", (214, 52, 108), (255, 134, 160), 1000); fill("food.png", (214, 112, 40), (255, 200, 110), 1000)
fill("bagfill.png", (48, 170, 140), (140, 244, 214), 506, 34)
print(sum(p.stat().st_size for p in OUT.rglob("*") if p.is_file()) // 1024, "KB")
