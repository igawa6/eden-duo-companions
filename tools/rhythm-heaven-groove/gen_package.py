"""Write packages/RhythmHeavenGroove/. Usage: python gen_package.py <NotoSansKR-VF.ttf> (needs Pillow; the font is SIL OFL 1.1)."""
import json
import math
import pathlib
import shutil
import struct
import sys

from PIL import Image, ImageDraw, ImageFont

TITLE, BUILD = "0100D9F01D474000", "03FF4A3BEC96BDE3"
NAME, VERSION = "RhythmHeavenTiming", "1.0.0"
OUT = pathlib.Path(__file__).resolve().parents[2] / "packages" / "RhythmHeavenGroove"
LICENSES = pathlib.Path(__file__).resolve().parent / "licenses"
FONT = sys.argv[1]
IMG = OUT / "dualscreen" / "img"

PATCH_AT, COUNT_AT = 0x8A40, 0x10AB140   # the game's own (switched off) timing statistics and an unread part of its table
MANAGER = 0x10B5A30                      # -> +0x58 the beat clock, +0x30 ticks a frame (8.8 fixed point, 60 frames a second)
RECORD, KINDS = 0x150, 50                # manager + RECORD: per input kind [success, barely, miss, grade] from +8, score +0x328, full +0x32c
SLOTS = 9                                # newest first
PERFECT, GOOD, LIMIT, PX = 16, 56, 90, 6   # ticks, ticks, ticks, pixels per tick
NEAR = 40                                  # ticks; further off, the burst loses its ring and more pieces
W, H, MID = 1240, 1080, 620
STAR_Y, DOT_Y = 470, 860
POP, END, PIECES = 8, 44, 12               # ticks (1/60 s): the star bursts, the pieces are gone
RING, GONE = 20, 14                        # ticks: the ring and the star are gone; the page is drawn every 2 ticks
FX = 4                                     # effects that play at once, one for each of the newest inputs
TURN, SPIN = 45, 4                         # degrees the star turns as it comes, degrees a tick a piece spins
RAINBOW = ["#FF5D73", "#FF9F45", "#FFE14A", "#6EE36E", "#4FD8FF", "#6F8CFF", "#C77DFF", "#FF7AD9"]
COLORS = {"e": "#4FB6FF", "p": "#FFD94A", "l": "#FF6B6B"}
# screen parts the settings page can hide
PARTS = ["ms", "history", "guide", "note", "score", "record", "target"]
ON_BY_DEFAULT = PARTS[:3]


def adrp(rd, at, target):
    d = ((target >> 12) - (at >> 12)) & 0x1FFFFF
    return 0x90000000 | (d & 3) << 29 | (d >> 2) << 5 | rd


# void judged(int button, int offset): shift the last offsets down, put this one first, count it
PATCH = [
    adrp(8, PATCH_AT, COUNT_AT + 4),
    0x91000108 | ((COUNT_AT + 4) & 0xFFF) << 10,   # add  x8, x8, #lo12
    0x3CC00100,   # ldur q0, [x8]
    0x3CC10101,   # ldur q1, [x8, #16]
    0x3C804100,   # stur q0, [x8, #4]
    0x3C814101,   # stur q1, [x8, #20]
    0xB9000101,   # str  w1, [x8]
    0xB85FC109,   # ldur w9, [x8, #-4]
    0x11000529,   # add  w9, w9, #1
    0xB81FC109,   # stur w9, [x8, #-4]
    0xD65F03C0,   # ret
]


# A stage keeps the score ratio (of 1024) that counts as full score; the menu keeps one record ratio per game.
THR_AT, MENU_AT = 0x10AB180, 0x10AB184      # unread slots of the same table
SPELL_AT = 0x10AB188                        # 1 while Beatspell is up
# three-word alignment gaps between functions, the only free room inside the code
GAPS = [0x1363C4, 0x136584, 0x136674, 0x1366D4, 0x136894, 0x1371B4, 0x137364, 0x1373B4, 0x137584, 0x137A74, 0x137F04, 0x1380B4, 0x1380D4]
SAVE_PTR = 0xD96058
# the full-score ratio each game's stage sets (save slot order), read out of the game's code
GOAL_OF = {"a": 1023, "b": 1021, "c": 1019, "d": 1010}
GOALS = [GOAL_OF[c] for c in ("ccddaaaaccaaaaaaabaaaaaaacaaaaaabbacbbbb"
                             "aaccccabaabbbbddacddaacbcacbacaccddabbcd")]


def b(at, target):
    return 0x14000000 | ((target - at) >> 2) & 0x3FFFFFF


def hooks():
    gaps, caves, jumps = iter(GAPS), [], []

    def hook(at, why, *code):
        """Replace the instruction at `at` with a jump through gaps running `code` (words, or words made for an address)."""
        where = next(gaps)
        jumps.append((at, [b(at, where)], why))
        for i in range(0, len(code), 2):
            part = [w(where + 4 * k) if callable(w) else w for k, w in enumerate(code[i:i + 2])]
            after = next(gaps) if i + 2 < len(code) else at + 4
            caves.append((where, part + [b(where + 4 * len(part), after)], why))
            where = after

    def page(rd, target):
        return lambda at: adrp(rd, at, target)

    def low(op, scale, target):
        return op | (target & 0xFFF) // scale << 10

    # the stage hands its ratio to a new score manager: take it there and mark that the menu is gone
    hook(0x137310, "record the stage's full-score ratio",
         0xB96A2A63, page(8, THR_AT), low(0xB9000103, 4, THR_AT),                    # ldr w3,[x19,#0x2a28]; str w3
         low(0xB900011F, 4, MENU_AT))                                                # str wzr
    # the menu's info panel: x0 -> {kind, game}; kind 1 = rhythm games, slot 0 is empty
    hook(0x1D0160, "record the highlighted game's score",
         0xAA0003F5,                                                                 # mov  x21, x0 (replaced)
         0x29404410,                                                                 # ldp  w16, w17, [x0]
         0x7100061F,                                                                 # cmp  w16, #1
         0x1A9117F1,                                                                 # csinc w17, wzr, w17, ne (slot + 1, or 0)
         page(16, SAVE_PTR), low(0xF9400210, 8, SAVE_PTR),                           # ldr  x16, [x16, #lo12]
         0x8B31D210,                                                                 # add  x16, x16, w17, sxtw #4
         0xB9459E10,                                                                 # ldr  w16, [x16, #0x59c] (slot + 1)
         0x11000610,                                                                 # add  w16, w16, #1 (0: in a stage)
         0x33101E30,                                                                 # bfi  w16, w17, #16, #8
         page(17, MENU_AT), low(0xB9000230, 4, MENU_AT),                             # str  w16, [x17, #lo12]
         low(0xB900023F, 4, COUNT_AT))                                               # str  wzr: clear the input history
    # the screen factory: every new screen starts with an empty input history; 0x17 is Beatspell
    hook(0x488940, "clear the input history on a new screen, mark Beatspell",
         0xA9BB7BFD,                                                                 # stp  x29, x30 (replaced)
         page(16, COUNT_AT), low(0xB900021F, 4, COUNT_AT),                           # str  wzr, count
         0x71005C1F,                                                                 # cmp  w0, #0x17
         0x1A9F17F1,                                                                 # cset w17, eq
         low(0xB9000211, 4, SPELL_AT))                                               # str  w17
    # the game resets its (unused) statistics when a stage starts, after the ratio above is stored in one of them
    jumps.append((0x8664, [0xD503201F], "keep the stored ratio through the statistics reset"))      # nop
    return caves + jumps          # the room is filled before anything jumps into it


def font(size):
    face = ImageFont.truetype(FONT, size)
    face.set_variation_by_name("Bold")
    return face


def save(im, name):
    im.resize((im.width // 2, im.height // 2), Image.LANCZOS).save(IMG / name)


DIGIT_H = 120    # px of a digit in the atlas; the runtime draws it text_scale * 5 px tall


def number_font():
    """The runtime reads fonts only in game formats; this writes the simplest one (Story of Seasons:
    a codepoint -> glyph table, then 12-byte records) with just the characters the numbers use."""
    face = font(round(DIGIT_H * 1000 / -font(1000).getbbox("0", anchor="ls")[1]))
    top = face.getbbox("0", anchor="ls")[1]
    cmap, records, glyphs, x = bytearray(b"\xff" * 0x20000), bytearray(), [], 0
    for i, ch in enumerate(" -/0123456789"):
        left, upper, right, lower = face.getbbox(ch, anchor="ls")
        upper = max(upper, top)          # nothing may stick out above the digits
        w, h = max(right - left, 0), max(lower - upper, 0)
        glyphs.append((ch, x, -left, -upper, w, h))
        struct.pack_into("<H", cmap, ord(ch) * 2, i)
        records += struct.pack("<HHHBBbBH", ord(ch), x, 0, w, h, left, upper - top if h else 0,
                               round(face.getlength(ch) * 16))
        x += w + 4
    atlas = Image.new("L", (x, max(g[5] for g in glyphs)))
    for ch, gx, dx, dy, w, h in glyphs:
        if w and h:
            cell = Image.new("L", (w, h))
            ImageDraw.Draw(cell).text((dx, dy), ch, font=face, fill=255, anchor="ls")
            atlas.paste(cell, (gx, 0))
    white = Image.new("L", atlas.size, 255)
    Image.merge("RGBA", (white, white, white, atlas)).save(IMG / "font.png")
    (IMG / "font.bin").write_bytes(bytes(cmap + records))
    # the slash of a full score stays white beside yellow digits: a picture of it at the record's size
    ascent = max(upper for ch, _, _, upper, _, _ in glyphs if ch.isdigit())
    k = 12 * 5 / ascent          # the record's text_scale
    mark = Image.new("RGBA", (round(face.getlength("/")) + 40, ascent + 20))
    ImageDraw.Draw(mark).text((20, ascent), "/", font=face, fill="#FFFFFF", anchor="ls")
    mark.paste((0, 0, 0, 0), (0, 0, mark.width, ascent + top))
    mark.resize((round(mark.width * k), round(mark.height * k)), Image.LANCZOS).save(IMG / "slash.png")
    width = int(face.getlength("/") * 16) // 16 * k
    return round(width), [round(20 * k), round(mark.width * k), round(mark.height * k)]


def star(d, cx, cy, outer, inner, points, colors):
    def at(i):
        r, a = outer if i % 2 == 0 else inner, math.pi * i / points
        return cx + r * math.sin(a), cy - r * math.cos(a)

    for k in range(points):
        d.polygon([(cx, cy), at(2 * k - 1), at(2 * k), at(2 * k + 1)], fill=colors[k % len(colors)])


def canvas(size):
    im = Image.new("RGBA", (size * 2, size * 2))
    return im, ImageDraw.Draw(im)


def art():
    IMG.mkdir(parents=True, exist_ok=True)
    for old in IMG.iterdir():
        old.unlink()
    guide = Image.new("RGBA", (W * 2, H * 2))
    d = ImageDraw.Draw(guide)
    for half, color in ((LIMIT * PX, "#201D42"), (GOOD * PX, "#2C2858"), (PERFECT * PX, "#4A4270")):
        d.rounded_rectangle([(MID - half) * 2, (STAR_Y - 190) * 2, (MID + half) * 2, (STAR_Y + 190) * 2], 80, fill=color)
    d.line([MID * 2, (STAR_Y - 220) * 2, MID * 2, (STAR_Y + 220) * 2], fill="#FFF3B0", width=8)
    save(guide, "guide.png")
    axis = Image.new("RGBA", (W * 2, H * 2))
    d = ImageDraw.Draw(axis)
    d.line([(MID - LIMIT * PX) * 2, DOT_Y * 2, (MID + LIMIT * PX) * 2, DOT_Y * 2], fill="#2C2858", width=12)
    d.line([MID * 2, (DOT_Y - 60) * 2, MID * 2, (DOT_Y + 60) * 2], fill="#4A4270", width=8)
    save(axis, "axis.png")
    for z, color in COLORS.items():
        colors = RAINBOW if z == "p" else [color]
        im, d = canvas(320)
        star(d, 320, 320, 310, 130, 8, colors)
        star(d, 320, 320, 150, 70, 8, ["#FFFFFF"])
        save(im, f"star_{z}.png")
        im, d = canvas(320)
        for k in range(16):
            d.arc([10, 10, 630, 630], k * 22.5, (k + 1) * 22.5 - (0 if z == "p" else 6),
                  fill=colors[k % len(colors)], width=26)
        save(im, f"ring_{z}.png")
        for k, c in enumerate(colors):
            im, d = canvas(96)
            star(d, 96, 96, 94, 40, 5, [c])
            save(im, f"spark_{z}{k}.png")
        for i in range(SLOTS):               # the older the input, the fainter its bar
            dot, d = canvas(64)
            d.rounded_rectangle([56, 0, 72, 127], 8, fill=f"{color}{255 - i * 25:02X}")
            save(dot, f"dot_{z}{i}.png")
        unit = Image.new("RGBA", (260, 180))
        ImageDraw.Draw(unit).text((0, 140), "ms", font=font(128), fill=color, anchor="ls")
        save(unit, f"ms_{z}.png")
    for state, color in (("on", "#FFD94A"), ("risk", "#7D7048"), ("off", "#4A4766")):
        note = Image.new("RGBA", (240, 300))
        d = ImageDraw.Draw(note)
        d.ellipse([20, 200, 140, 284], fill=color)
        d.rectangle([116, 24, 140, 244], fill=color)
        d.polygon([(140, 24), (214, 90), (222, 168), (192, 122), (140, 96)], fill=color)
        if state == "off":
            d.line([24, 40, 216, 280], fill="#FF6B6B", width=26)
        save(note, f"note_{state}.png")
    gear, d = canvas(96)
    for k in range(8):
        a = math.pi * k / 4
        d.line([96, 96, 96 + 84 * math.cos(a), 96 + 84 * math.sin(a)], fill="#8A889C", width=34)
    d.ellipse([34, 34, 158, 158], fill="#8A889C")
    d.ellipse([70, 70, 122, 122], fill="#14122B")
    save(gear, "gear.png")
    for name, text, width, color in (("target", "TARGET =", 640, "#9A96C0"), ("times", "x", 100, "#FF9F45")):
        label = Image.new("RGBA", (width, 140))
        ImageDraw.Draw(label).text((width - 8, 70), text, font=font(108), fill=color, anchor="rm")
        save(label, f"{name}.png")
    menu_pages()
    global SLASH_W, SLASH_BOX
    SLASH_W, SLASH_BOX = number_font()


RECORD_LINE = (("922", "#FFFFFF"), (" / ", "#FFFFFF"), ("1023", "#9A96C0"))
TARGET_LINE = (("TARGET = ", "#9A96C0"), ("1023", "#FFD94A"), ("  x4", "#FF9F45"))
HELP = {"note": [("note_on.png", "MUSIC NOTE PERFECT"),
                 "A stricter Perfect: no Barely, no Miss,",
                 "and a score at or above this game's goal.",
                 "",
                 ("note_on.png", "gold: you are on track"),
                 ("note_risk.png", "dim: below the goal, you can still recover"),
                 ("note_off.png", "crossed: Barely or Miss, not this play"),
                 "",
                 "The game shows its own note marks only after",
                 "every game has been cleared with a Perfect."],
        "target": [(None, "TARGET"),
                   "The game sets a different Music Note Perfect",
                   "goal for each stage, out of 1024.",
                   "",
                   "@example",
                   [*RECORD_LINE, (" : your saved score / the goal", "#E6ECF2")],
                   [*TARGET_LINE, (" : you need 1023 or more", "#E6ECF2")],
                   "4 times in a row, with no Barely or Miss."],
        "score": [(None, "HOW THE SCORE WORKS"),
                  "In a stage: your score now / the goal.",
                  "",
                  "Each input: 100 within about 45 ms, down to 70",
                  "further off. Barely 50, Miss 10.",
                  "",
                  "Score = your points / max points x 1024",
                  "At the goal with no Barely or Miss: 1024.",
                  "",
                  "Replay saved as: new x 75% + old x 25%"]}

# settings page: one row per part; a part with an explanation also has a "?" on its row
BACK, HELP_BACK = [40, 40, 190, 100], [1010, 40, 190, 100]
ROW_Y, ROW_PITCH, ROW_H = 190, 108, 96


def row(i):
    return ROW_Y + i * ROW_PITCH


def example(d, y):
    """A small copy of what the menu shows."""
    d.rounded_rectangle([420, y - 50, 2060, y + 200], 40, fill="#201D42")
    for dy, parts in ((20, RECORD_LINE), (130, TARGET_LINE)):
        x = W - sum(d.textlength(t, font=font(88)) for t, _ in parts) / 2
        for text, color in parts:
            d.text((x, y + dy), text, font=font(88), fill=color, anchor="lm")
            x += d.textlength(text, font=font(88))


def menu_pages():
    """Draw the settings page, its ON / OFF marks and the explanations."""
    im = Image.new("RGBA", (W * 2, H * 2), "#14122B")
    d = ImageDraw.Draw(im)
    d.text((W, 180), "SETTINGS", font=font(108), fill="#E6ECF2", anchor="mm")
    for i, part in enumerate(PARTS):
        y = row(i)
        d.rounded_rectangle([120, y * 2, 2360, (y + ROW_H) * 2], 36, fill="#201D42")
        d.text((184, y * 2 + ROW_H), part.upper(), font=font(80), fill="#E6ECF2", anchor="lm")
        if part in HELP:
            d.ellipse([736, y * 2 + 24, 880, y * 2 + 168], outline="#8A889C", width=12)
            d.text((808, y * 2 + ROW_H), "?", font=font(96), fill="#8A889C", anchor="mm")
    save(im, "settings.png")
    for name, color in (("ON", "#FFD94A"), ("OFF", "#6A668C")):
        mark = Image.new("RGBA", (300, 140))
        ImageDraw.Draw(mark).text((296, 70), name, font=font(84), fill=color, anchor="rm")
        save(mark, f"{name.lower()}.png")
    for part, lines in HELP.items():
        im = Image.new("RGBA", (W * 2, H * 2), "#14122B")
        d = ImageDraw.Draw(im)
        y = 420
        for line in lines:
            if isinstance(line, list):
                x = 120
                for text, color in line:
                    d.text((x, y), text, font=font(80), fill=color, anchor="lm")
                    x += d.textlength(text, font=font(80))
                y += 128
                continue
            if line == "@example":
                example(d, y)
                y += 300
                continue
            if isinstance(line, str):
                d.text((120, y), line, font=font(80), fill="#E6ECF2", anchor="lm")
                y += 128
                continue
            icon, text = line
            head = text.isupper()
            y += 50 if head and y > 420 else 0
            if icon:
                sign = Image.open(IMG / icon).resize((80, 100), Image.LANCZOS)
                im.alpha_composite(sign, (120, y - 50))
            d.text((240 if icon else 120, y), text, font=font(92 if head else 80),
                   fill="#FFD94A" if head else "#E6ECF2", anchor="lm")
            y += 140 if head else 112
        assert y <= H * 2 + 64, y
        save(im, f"help_{part}.png")
    back = Image.new("RGBA", (380, 200))
    d = ImageDraw.Draw(back)
    d.rounded_rectangle([4, 4, 375, 195], 96, fill="#1C2230", outline="#8A889C", width=8)
    d.text((190, 100), "BACK", font=font(84), fill="#E6ECF2", anchor="mm")
    save(back, "back.png")


def tap(rect, action):
    return {"type": "button", "rect": rect, "bg": "#00000000", "color": "#00000000", "on_tap": action}


def image(src, rect, **extra):
    return {"type": "image", "src": f"file:img/{src}", "rect": rect, **extra}


def centred(src, size, y, **extra):
    return image(src, [MID - size // 2, y - size // 2, size, size], **extra)


def manifest():
    derived = []
    for i in range(FX):              # a new input moves every effect's age one slot up
        t, newer = f"@flag:t{i}", f"@flag:t{i - 1}" if i else "-1"
        shrink, age = f"shrink{i}", f"t{i}_next"     # the flags are written after the page values: draw with the age they are about to get
        derived += [
            {"name": f"t{i}_next", "expr": f"min((n != @flag:seen ? {newer} : {t}) + 1, {END})"},
            {"name": shrink, "round": True, "expr": f"clamp(1000 - (abs(v{i}) - {PERFECT}) * 8, 450, 1000)"},
            {"name": f"star_scale{i}", "round": True,
             "expr": f"({age} < {POP} ? 500 + 560 * (1 - (1 - {age} / {POP}) * (1 - {age} / {POP})) : 1060 - ({age} - {POP}) * 130) * {shrink} / 1000"},
            {"name": f"ring_scale{i}", "round": True, "expr": f"(300 + 1040 * (1 - (1 - {age} / {RING}) * (1 - {age} / {RING}))) * {shrink} / 1000"},
            {"name": f"turn{i}", "round": True, "expr": f"0 - {TURN} * max(0, 1 - {age} / {GONE}) * max(0, 1 - {age} / {GONE})"},
            {"name": f"spin{i}_0", "round": True, "expr": f"{age} * {SPIN}"},
            {"name": f"spin{i}_1", "round": True, "expr": f"0 - {age} * {SPIN}"},
            {"name": f"piece_scale{i}", "round": True, "expr": f"min(1000, ({END} - {age}) * 45) * {shrink} / 1000"},
        ]
    widgets = [image("guide.png", [0, 0, W, H], part="guide"), image("axis.png", [0, 0, W, H], part="history")]
    for i in range(SLOTS - 1, -1, -1):
        derived.append({"name": f"x{i}d", "expr": f"clamp(v{i}, -{LIMIT}, {LIMIT}) * {PX}"})
        for z, cond in (("e", f"v{i} < -{PERFECT}"), ("p", f"abs(v{i}) <= {PERFECT}"), ("l", f"v{i} > {PERFECT}")):
            derived.append({"name": f"s{i}{z}", "expr": f"n > {i} && {cond}"})
            widgets.append(centred(f"dot_{z}{i}.png", 110, DOT_Y, x_bind=f"x{i}d", x_scale=1, need_bind=f"s{i}{z}", part="history"))
    older_first = range(FX - 1, -1, -1)
    for i in older_first:
        t = f"t{i}_next"
        for z in COLORS:
            for name, when in (("ring", f"{t} < {RING}"), ("star", f"{t} < {GONE}"), ("piece", f"{t} >= {POP} && {t} < {END}")):
                derived.append({"name": f"{name}_{z}{i}", "expr": f"s{i}{z} && {when}"})
            if z != "p":
                derived += [{"name": f"ring_{z}{i}_near", "expr": f"ring_{z}{i} && abs(v{i}) <= {NEAR}"},
                            {"name": f"piece_{z}{i}_near", "expr": f"piece_{z}{i} && abs(v{i}) <= {NEAR}"},
                            {"name": f"piece_{z}{i}_far", "expr": f"piece_{z}{i} && abs(v{i}) > {NEAR}"}]
    for i in older_first:
        for z in COLORS:
            widgets.append(centred(f"ring_{z}.png", 320, STAR_Y, x_bind=f"x{i}d", x_scale=1, scale_bind=f"ring_scale{i}",
                                   need_bind=f"ring_{z}{i}" if z == "p" else f"ring_{z}{i}_near", part="guide"))
        u = f"(t{i}_next - {POP})"
        for k in range(PIECES):
            a, reach = 2 * math.pi * (k + 0.25) / PIECES, 1.0 if k % 2 == 0 else 0.65
            out = f"(70 + 330 * (1 - (1 - {u} / {END - POP}) * (1 - {u} / {END - POP}))) * {reach}"
            derived.append({"name": f"piece_x{i}_{k}", "round": True, "expr": f"x{i}d + {out} * {math.cos(a):.4f} * shrink{i} / 1000"})
            derived.append({"name": f"piece_y{i}_{k}", "round": True, "expr": f"({out} * {math.sin(a):.4f} + {u} * {u} * 0.12) * shrink{i} / 1000"})
            for z in COLORS:
                need = f"piece_{z}{i}"
                if z != "p":             # off the beat: 6 pieces up to NEAR, 4 further off
                    near, far = k % 2 == 0, k % 3 == 0
                    if not (near or far):
                        continue
                    need += "" if near and far else "_near" if near else "_far"
                widgets.append(centred(f"spark_{z}{k % len(RAINBOW) if z == 'p' else 0}.png", 96 if k % 2 == 0 else 72, STAR_Y,
                                       x_bind=f"piece_x{i}_{k}", x_scale=1, y_bind=f"piece_y{i}_{k}", y_scale=1,
                                       scale_bind=f"piece_scale{i}", rotate_bind=f"spin{i}_{k // 2 % 2}", need_bind=need, part="guide"))
    for i in older_first:
        for z in COLORS:
            widgets.append(centred(f"star_{z}.png", 320, STAR_Y, x_bind=f"x{i}d", x_scale=1,
                                   scale_bind=f"star_scale{i}", rotate_bind=f"turn{i}", need_bind=f"star_{z}{i}", part="guide"))
    # the clock stops (step 0) when a game ends: keep the last step of 1000..10000 (29..293 BPM)
    derived.append({"name": "step_ok", "expr": "step >= 1000 && step <= 10000"})
    derived.append({"name": "tempo", "hold_last_nonzero": "step", "hold_gate": "step_ok"})
    derived.append({"name": "ms", "round": True, "expr": "v0 * 12800 / (3 * max(tempo, 1000))"})
    for z, color in COLORS.items():
        derived.append({"name": f"ms_{z}", "expr": f"s0{z} && tempo >= 1000 && menu == 0"})
        widgets.append({"type": "value", "rect": [MID + 50, STAR_Y - 310, 0, 0], "bind": "ms", "align": "right",
                        "text_scale": 9, "color": "#FF" + color[1:], "need_bind": f"ms_{z}", "part": "ms"})
        widgets.append(image(f"ms_{z}.png", [MID + 68, STAR_Y - 335, 130, 90], need_bind=f"ms_{z}", part="ms"))
    # the music-note clear needs no barely, no miss and (nearly) every point; "lost" is what this game has dropped so far
    derived += [{"name": "barely_none", "any_eq": {"array": "barely", "count": KINDS, "value": 0}},
                {"name": "miss_none", "any_eq": {"array": "miss", "count": KINDS, "value": 0}},
                {"name": "broken", "expr": f"barely_none < {KINDS} || miss_none < {KINDS}"},
                {"name": "in_stage", "expr": "menu == 0 && mgr != 0"},
                {"name": "thr", "expr": "thr_raw ? thr_raw : 1024"},
                {"name": "ratio", "expr": "1024 - floor((full - score) * 1024 / max(full, 1))"},
                {"name": "playing", "expr": "in_stage && full > 0"},
                {"name": "note_on", "expr": "playing && !broken && ratio >= thr"},
                {"name": "note_risk", "expr": "playing && !broken && ratio < thr"},
                {"name": "note_off", "expr": "playing && broken"},
                ]
    for state in ("on", "risk", "off"):
        widgets.append(image(f"note_{state}.png", [1090, 30, 120, 150], need_bind=f"note_{state}", part="note"))

    def number(part, bind, x, y, scale, color, need, align="right", suffix=""):
        widgets.append({"type": "value", "rect": [x, y, 0, 0], "bind": bind, "align": align, "suffix": suffix,
                        "text_scale": scale, "color": color, "need_bind": need, "part": part})

    # in a stage: this play's score / the score the stage asks for, both of 1024
    for state, color in (("on", "#FFFFD94A"), ("risk", "#FFFF9F45"), ("off", "#FF6A668C")):
        number("score", "ratio", 1100, 200, 7, color, f"note_{state}", suffix="/")
    number("score", "thr", 1106, 200, 7, "#FF9A96C0", "playing", "left")

    # in the menu: record / goal, then what the next plays need for the music note
    by_goal = {g: [i + 1 for i, v in enumerate(GOALS) if v == g] for g in sorted(set(GOALS)) if g != 1023}
    goal = "1023"
    for g, slots in by_goal.items():
        goal = f"({' || '.join(f'game == {n}' for n in slots)}) ? {g} : ({goal})"
    # a replay stores new - (new - old) / 4, so a full score (1024) reaches the record only after "times" plays in a row
    def plays(record):
        n = 0
        while record < 1024:
            record, n = 1024 - (1024 - record) // 4, n + 1
        return n
    steps = [max(r for r in range(1, 1024) if plays(r) >= k) for k in range(2, plays(1) + 1)]
    derived += [{"name": "game", "expr": "floor(menu / 65536) % 256"},
                {"name": "record", "expr": "menu % 65536 - 1"},
                {"name": "goal", "expr": goal},
                {"name": "times", "expr": "record == 0 ? 1 : 1 + " + " + ".join(f"(record <= {r})" for r in steps)},
                {"name": "listed", "expr": "game > 0"},
                {"name": "open", "expr": "listed && record < 1024"},
                {"name": "repeat", "expr": "open && times > 1"},
                {"name": "full_done", "expr": "listed && record >= 1024"}]
    number("record", "record", MID - 6, 30, 12, "#FFFFFFFF", "open", suffix="/")
    number("record", "record", MID - 6 - SLASH_W, 30, 12, "#FFFFD94A", "full_done")
    pad, width, height = SLASH_BOX
    widgets.append(image("slash.png", [MID - 6 - SLASH_W - pad, 30, width, height], need_bind="full_done", part="record"))
    number("record", "goal", MID + 6, 30, 12, "#FF9A96C0", "listed", "left")
    widgets.append(image("target.png", [MID - 280, 112, 320, 70], need_bind="open", part="target"))
    number("target", "goal", MID + 50, 122, 9, "#FFFFD94A", "open", "left")
    widgets.append(image("times.png", [MID + 240, 112, 50, 70], need_bind="repeat", part="target"))
    number("target", "times", MID + 292, 122, 9, "#FFFF9F45", "repeat", "left")
    widgets.append(image("note_on.png", [1090, 30, 120, 150], need_bind="full_done", part="note"))
    gated = {}
    for w in widgets:
        part, need = w.pop("part"), w.get("need_bind")
        name = f"{need or 'on'}_{part}"
        # Beatspell judges its spells itself; what reaches the history there is not the player's timing on them
        quiet = " && spell == 0" if need and part in ("guide", "history", "ms") else ""
        gated[name] = f"{need} && @flag:{part}{quiet}" if need else f"@flag:{part}"
        w["need_bind"] = name
    derived += [{"name": n, "expr": e} for n, e in gated.items()]
    widgets.append(tap([20, 20, 120, 120], "settings"))
    widgets.append(image("gear.png", [32, 32, 96, 96]))
    menu = [image("settings.png", [0, 0, W, H]), tap(BACK, "main"), image("back.png", BACK)]
    pages = [{"id": "timing", "widgets": widgets}, {"id": "settings", "widgets": menu}]
    actions = {**{f"tick{i}": {"kind": "flag", "flag": f"t{i}", "value": f"$t{i}_next"} for i in range(FX)},
               "seen": {"kind": "flag", "flag": "seen", "value": "$n"},
               "settings": {"kind": "page", "page": "settings"},
               "main": {"kind": "page", "page": "timing"}}
    for i, part in enumerate(PARTS):
        y = row(i)
        derived += [{"name": f"{part}_is_on", "expr": f"@flag:{part}"},
                    {"name": f"{part}_is_off", "expr": f"!@flag:{part}"}]
        menu += [image(f"{v}.png", [1000, y + 13, 150, 70], need_bind=f"{part}_is_{v}") for v in ("on", "off")]
        menu.append(tap([480, y, 700, ROW_H], f"toggle_{part}"))
        actions[f"toggle_{part}"] = {"kind": "flag", "flag": part, "cycle": 2}
        if part in HELP:
            menu.append(tap([360, y, 100, ROW_H], f"help_{part}"))
            actions[f"help_{part}"] = {"kind": "page", "page": f"help_{part}"}
            pages.append({"id": f"help_{part}",
                          "widgets": [image(f"help_{part}.png", [0, 0, W, H]), tap(HELP_BACK, "settings"),
                                      image("back.png", HELP_BACK)]})
    return {"format": 1, "name": "Rhythm Heaven timing", "title_id": TITLE, "min_runtime": 17,
            "font": "file:img/font.bin", "font_atlas": "file:img/font.png",
            "canvas_w": W, "canvas_h": H, "background": "#FF14122B", "nav": False,
            "flags": {**{f"t{i}": END for i in range(FX)}, "seen": 0, **{p: int(p in ON_BY_DEFAULT) for p in PARTS}}, "persist_flags": PARTS,
            "actions": actions,
            "enforce": [{"action": a, "every_ms": 1} for a in [*(f"tick{i}" for i in range(FX)), "seen"]],
            "derived": derived, "pages": pages}


def data():
    return {"points": {"n": {"type": "u32", "addr": f"main+0x{COUNT_AT:X}"},
                       "v": {"type": "s32", "addr": f"main+0x{COUNT_AT + 4:X}", "count": SLOTS, "stride": 4},
                       "thr_raw": {"type": "u32", "addr": f"main+0x{THR_AT:X}"},
                       "menu": {"type": "u32", "addr": f"main+0x{MENU_AT:X}"},
                       "spell": {"type": "u32", "addr": f"main+0x{SPELL_AT:X}"},
                       "mgr": {"type": "u32", "addr": f"main+0x{MANAGER:X}"},
                       "step": {"type": "u32", "ptr": [f"main+0x{MANAGER:X}", "0x58", "0x30"]},
                       "score": {"type": "s32", "ptr": [f"main+0x{MANAGER:X}", f"0x{RECORD + 0x328:X}"]},
                       "full": {"type": "s32", "ptr": [f"main+0x{MANAGER:X}", f"0x{RECORD + 0x32C:X}"]},
                       "barely": {"type": "s32", "ptr": [f"main+0x{MANAGER:X}", f"0x{RECORD + 12:X}"], "count": KINDS, "stride": 16},
                       "miss": {"type": "s32", "ptr": [f"main+0x{MANAGER:X}", f"0x{RECORD + 16:X}"], "count": KINDS, "stride": 16}},
            "patches": [{"at": f"main+0x{PATCH_AT:X}", "write": [f"{w:08X}" for w in PATCH],
                         "why": "record each judged input's timing offset"}]
            + [{"at": f"main+0x{at:X}", "write": [f"{w:08X}" for w in words], "why": why} for at, words, why in hooks()]}


def write_json(path, value):
    path.write_text(json.dumps(value, ensure_ascii=False, indent=1) + "\n", encoding="utf-8")


art()
shutil.copytree(LICENSES, OUT / "dualscreen" / "licenses", dirs_exist_ok=True)
write_json(OUT / "package.json", {"format": 1, "type": "dual-screen-mod", "title_id": TITLE,
                                  "name": "Rhythm Heaven timing", "version": VERSION, "min_runtime": 17})
write_json(OUT / "dualscreen" / "manifest.json", manifest())
write_json(OUT / "dualscreen" / f"{BUILD}.json", data())
print(OUT)
