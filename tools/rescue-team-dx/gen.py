# SPDX-FileCopyrightText: Copyright 2026 Eden DSMod fork
# SPDX-License-Identifier: GPL-3.0-or-later
import os as _os
_R = _os.environ.get('RTDX_ROOT', '.')
_HERE = _os.path.dirname(_os.path.abspath(__file__))
"""Shared definitions for gen3.py (palette, widget helpers). Not run on its own."""
import json, sys, math


# ---------------------------------------------------------------- palette
NAVY_T = "#FFFBF7EC"   # text on navy
SUB_T = "#FFCFE0EE"
INK = "#FF24324A"
MUTED = "#FF4A5468"
GOLD = "#FFF3B562"
BROWN = "#FF7A4A12"
GREEN = "#FF3F6B32"
GRAYT = "#FF6B6658"
TYPE_COL = {
    "Normal": "#FFC9C2A8", "Grass": "#FF9CCB7E", "Fire": "#FFF0A070", "Water": "#FF8DB7EA",
    "Electric": "#FFF2D46A", "Ice": "#FFA9DCE6", "Fighting": "#FFD98A7A", "Poison": "#FFC497CF",
    "Ground": "#FFDCC08A", "Flying": "#FFB7C3F0", "Psychic": "#FFF29BB8", "Bug": "#FFC4D46E",
    "Rock": "#FFC9B880", "Ghost": "#FFA89BCB", "Dragon": "#FFA08EEB", "Dark": "#FFA6968A",
    "Steel": "#FFC0C6D6", "Fairy": "#FFF2B8D8",
}

widgets_chars = []  # every string we draw, for the font builder


def T(s):
    widgets_chars.append(s)
    return s


def img(rect, src, **kw):
    w = {"type": "image", "rect": rect, "src": "file:ui/" + src}
    w.update(kw)
    return w


# Corner radius of each 9-slice art, and how to draw a variant. A slice must equal the art's corner
# radius or the corners squash into points, so any other slice gets its own art (written by gen3).
ARTSPEC = {
    "card.png": (22, (255, 252, 243, 235), (217, 204, 174, 255), 3), "card_sel.png": (22, (252, 231, 200, 245), (229, 138, 58, 255), 5),
    "head.png": (26, (36, 56, 90, 240), (245, 239, 223, 255), 4), "btn.png": (30, (255, 252, 243, 240), (185, 168, 127, 255), 3),
    "btn_navy.png": (30, (36, 50, 74, 255), (36, 50, 74, 255), 3), "dialog.png": (28, (255, 252, 243, 248), (36, 56, 90, 255), 5),
    "shadow.png": (30, (60, 50, 30, 40), None, 0), "pill_green.png": (34, (214, 232, 196, 255), None, 0),
    "pill_orange.png": (34, (252, 231, 200, 255), None, 0), "pill_gold.png": (34, (243, 181, 98, 255), None, 0),
    "pill_gray.png": (34, (230, 220, 196, 255), None, 0), "cell.png": (18, (251, 247, 236, 240), (224, 211, 181, 255), 2),
    "cell_on.png": (18, (228, 241, 216, 245), (150, 188, 128, 255), 2),
    "ring.png": (28, (0, 0, 0, 0), (36, 50, 74, 255), 5),
}
EXTRA_ART = set()


def sliced(src, sl):
    """File name of src's art with corner radius sl (the original when it already matches)."""
    if src in ARTSPEC and ARTSPEC[src][0] != sl:
        EXTRA_ART.add((src, sl))
        return f"{src[:-4]}_{sl}.png"
    return src


def panel(rect, src, sl, **kw):
    return img(rect, sliced(src, sl), fill="slice", slice=[sl, sl, sl, sl], **kw)


def label(rect, text, scale, color=INK, **kw):
    w = {"type": "label", "rect": rect, "text": T(text), "text_scale": scale, "color": color}
    w.update(kw)
    return w


def value(rect, bind, scale, color=INK, **kw):
    w = {"type": "value", "rect": rect, "bind": bind, "text_scale": scale, "color": color}
    for k in ("suffix", "max_sep"):
        if k in kw:
            T(kw[k])
    w.update(kw)
    return w


actions = {}


def go(page):
    name = "go:" + page
    actions[name] = {"kind": "page", "page": page, "transition": "fade", "duration_ms": 120}
    return name


def toggle(flag):
    name = "t:" + flag
    actions[name] = {"kind": "flag", "flag": flag}
    return name


def floors_text(fl):
    fl = sorted(set(fl))
    out, s = [], None
    for i, f in enumerate(fl):
        if s is None:
            s = p = f
        elif f == p + 1:
            p = f
        else:
            out.append((s, p)); s = p = f
        if i == len(fl) - 1:
            out.append((s, p))
    parts = [f"{a}F" if a == b else f"{a}–{b}F" for a, b in out]
    if len(parts) > 3:
        parts = parts[:3] + ["…"]
    return ", ".join(parts)


def theme_for(name):
    n = name.lower()
    for keys, th in (
        (("sea", "beach", "river", "pond", "lake", "current", "swamp", "trench", "strait", "island"), "water"),
        (("frigid", "ice", "freeze", "frosty", "snow", "northwind"), "ice"),
        (("volcan", "crater", "scorched", "magma", "blaze", "fiery", "fire", "solar"), "fire"),
        (("cave", "chamber", "relic", "cavern", "lab", "quarry", "chasm", "darkness", "murky", "ridge", "maze"), "cave"),
        (("forest", "woods", "jungle", "safari"), "forest"),
        (("mt.", "mount", "peak", "canyon", "path", "hill", "valley", "range", "desert", "crag", "dojo"), "mount"),
        (("sky", "stratos", "tower", "rainbow", "wish", "meteor", "joyous", "lookout", "lightning"), "sky"),
    ):
        if any(k in n for k in keys):
            return th
    return "plains"


def bg(theme):
    return img([0, 0, 1240, 1080], f"bg_{theme}.png")


def header(title, back_page, sub=None, right=None):
    w = [panel([24, 22, 1192, 150], "head.png", 26)]
    w.append(dict(panel([46, 44, 106, 106], "btn_navy.png", 30), on_tap=go(back_page)))
    w.append(img([71, 69, 56, 56], "chev_l.png", on_tap=go(back_page)))
    w.append(label([176, 46 if sub else 66, 760, 60], title, 11, NAVY_T, wrap_width=760, fit_text=True, text_min_scale=7))
    if sub:
        w.append(label([178, 118, 760, 36], sub, 6, SUB_T, wrap_width=760, fit_text=True, text_min_scale=4))
    if right:
        w.extend(right)
    return w


def here_badge(did):
    return [dict(panel([680, 184, 536, 70], "pill_gold.png", 35), need_bind=f"in{did}"),
            dict(label([704, 200, 300, 40], "You're here · Floor", 6, BROWN), need_bind=f"in{did}"),
            dict(value([1010, 196, 180, 46], "dng.floor", 8, INK, align="right"), need_bind=f"in{did}")]


def footer(prev_page, next_page, idx, total):
    w = []
    if prev_page:
        w.append(dict(panel([24, 996, 300, 72], "btn.png", 30), on_tap=go(prev_page)))
        w.append(img([46, 1012, 40, 40], "chev_l.png", tint="#FF24324A"))
        w.append(label([96, 1014, 200, 40], "Prev", 7, INK))
    if next_page:
        w.append(dict(panel([916, 996, 300, 72], "btn.png", 30), on_tap=go(next_page)))
        w.append(label([946, 1014, 200, 40], "Next", 7, INK))
        w.append(img([1154, 1012, 40, 40], "chev_r.png", tint="#FF24324A"))
    if total > 1:
        w.append(label([420, 1016, 400, 40], f"Page {idx} of {total}", 7, MUTED, align="center"))
    return w
