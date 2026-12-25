#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
"""Writes packages/DragonQuestXIS/dualscreen/manifest.json (--check: only compares)."""
import json
import sys
from pathlib import Path

OUT = Path(__file__).resolve().parents[2] / "packages/DragonQuestXIS/dualscreen/manifest.json"
W, H = 1240, 1080
BLACK = "#FF000000"
WHITE, TAN, DIM = "#FFFFFFFF", "#FFD9B98C", "#FFA08F86"  # the game's menu text, its headings, and what is off
FAINT = "#5AFFFFFF"  # tint of a picture that is off
MAP = [0, 0, W, H]
MAX_PINS = 96  # dq11_pickups.h kMaxPins
CARD_ROWS = 3  # dq11_pickups.h kCardRows
# switch, name, the game's icon
KINDS = [("service", "Shops and services", "weapon"), ("travel", "Camps and travel", "camp"), ("chest", "Chests", "chest"),
         ("sparkle", "Sparkly spots", "sparkle"), ("gather", "Gathering spots", "gather"), ("pot", "Pots and wardrobes", "pot"),
         ("book", "Bookshelves", "book")]


def label(x, y, scale, colour, **kw):
    return {"type": "label", "rect": [x, y, 0, 0], "text_scale": scale, "color": colour, **kw}


def ui(name, rect, **kw):
    """One of the game's own interface pictures, served by the module."""
    return {"type": "image", "rect": rect, "src": f"module:ui/{name}", **kw}


def window(rect, gate):
    """The game's menu window, on a dark backing: it is a little see-through, and the map would show behind the text."""
    x, y, w, h = rect
    return [{"type": "rect", "rect": [x + 7, y + 7, w - 14, h - 14], "bg": "#FF1A0F10", "color": 0, "frame": 0, "need_bind": gate},
            ui("window", rect, fill="slice", slice=[40, 40, 40, 40], need_bind=gate)]


def tap(rect, action, gate=None, **kw):
    return {"type": "rect", "rect": rect, "bg": 0, "color": 0, "frame": 0, **({"need_bind": gate} if gate else {}), "on_tap": action, **kw}


def main():
    actions = {"pin": {"kind": "module", "action": "pin", "argument": "$payload"},
               "close": {"kind": "module", "action": "close", "argument": 0},
               "panel": {"kind": "flag", "flag": "dq.panel"}}
    widgets = [{"type": "map", "id": "dq_map", "rect": MAP, "area": "dq", "area_label": False, "bg": BLACK,
                "pan_zoom": True, "min_zoom": 1, "max_zoom": 6, "image_bind": "map.src",
                "marker_x_bind": "map.me_x", "marker_y_bind": "map.me_y", "marker_src": "module:ui/hero",
                "marker_size": [120, 120], "marker_rotate_bind": "map.me_dir",
                "on_marker_tap": "pin", "marker_tap_groups": ["pin"], "marker_hit_px": 40},
               # the title the game's own map screen gives this map
               label(28, 28, 4, WHITE, bind_text="dq.title", outline=BLACK, outline_px=2, wrap_width=560, max_lines=2,
                     need_bind="!dq.card_top")]
    # The map's own icons are off until asked for: one faint chest at the top right opens a short list with a switch per kind, a
    # red tick (the game's) on those that are on. A tap anywhere else closes the list.
    PW, ROW, HEAD = 520, 72, 74
    PX, PY, PH = W - 20 - PW, 92, HEAD + (len(KINDS) + 1) * ROW + 46
    OPEN = "@flag:dq.panel"
    panel = [tap([0, 0, W, H], "panel", OPEN, input_block=True), *window([PX, PY, PW, PH], OPEN),
             {"type": "rect", "rect": [PX, PY, PW, PH], "bg": 0, "color": 0, "frame": 0, "need_bind": OPEN, "input_block": True},
             label(PX + PW // 2, PY + 28, 4, TAN, text="Show on the Map", align="center", need_bind=OPEN),
             ui("line", [PX + 28, PY + 54, PW - 56, 20], need_bind=OPEN)]
    for i, (key, name, icon) in enumerate(KINDS):
        y, flag = PY + HEAD + i * ROW, f"dq.show_{key}"
        actions[f"show_{key}"] = {"kind": "flag", "flag": flag}
        for on, gate in ((True, f"dq.on_{key}"), (False, f"dq.off_{key}")):  # (the module's: the list open, and the switch)
            colour, faint = (WHITE, {}) if on else (DIM, {"tint": FAINT})
            panel += [ui(icon, [PX + 32, y + 12, 48, 48], need_bind=gate, **faint),
                      label(PX + 98, y + 26, 4, colour, text=name, need_bind=gate),
                      label(PX + PW - 96, y + 26, 4, colour, bind_text=f"dq.n_{key}", align="right", need_bind=gate),
                      ui("check", [PX + PW - 80, y + 12, 48, 48], need_bind=gate, **({} if on else {"tint": "#28FFFFFF"}))]
        panel.append(tap([PX, y, PW, ROW], f"show_{key}", OPEN, haptic="light"))
    # what the hero already has: in grey, or not at all
    y = PY + HEAD + len(KINDS) * ROW + 20
    actions["collected"] = {"kind": "flag", "flag": "dq.hide_collected"}
    panel.append(ui("line", [PX + 28, y - 20, PW - 56, 20], need_bind=OPEN))
    for on, gate in ((True, "dq.on_collected"), (False, "dq.off_collected")):
        colour = WHITE if on else DIM
        panel += [ui("grey-chest", [PX + 32, y + 12, 48, 48], need_bind=gate, **({} if on else {"tint": FAINT})),
                  label(PX + 98, y + 26, 4, colour, text="Collected items", need_bind=gate),
                  label(PX + PW - 96, y + 26, 4, colour, text="grey" if on else "hidden", align="right", need_bind=gate),
                  ui("check", [PX + PW - 80, y + 12, 48, 48], need_bind=gate, **({} if on else {"tint": "#28FFFFFF"}))]
    panel.append(tap([PX, y, PW, ROW], "collected", OPEN, haptic="light"))
    panel += [ui("chest", [W - 76, 16, 60, 60], need_bind="!dq.lit", tint=FAINT), ui("chest", [W - 76, 16, 60, 60], need_bind="dq.lit"),
              tap([W - 100, 0, 100, 92], "panel", haptic="light")]
    # The tapped pickup's card, as tall as what is in it, over the foot of the map (or its top, for a pickup at the foot); a tap on
    # it closes it.
    CW, CROW = 500, 68
    cx = (W - CW) // 2
    for n in range(1, CARD_ROWS + 1):
        ch = 68 + n * CROW + 22
        for gate, cy in ((f"dq.card_foot{n}", H - ch - 16), (f"dq.card_top{n}", 16)):
            widgets += [*window([cx, cy, CW, ch], gate), label(cx + 32, cy + 28, 3, TAN, bind_text="dq.card_title", need_bind=gate),
                        ui("line", [cx + 28, cy + 48, CW - 56, 20], need_bind=gate)]
            for r in range(n):
                y = cy + 68 + r * CROW
                widgets += [{"type": "image", "rect": [cx + 32, y + 4, 60, 60], "src_bind": f"dq.card{r}.src", "need_bind": gate},
                            label(cx + 110, y + 24, 4, WHITE, bind_text=f"dq.card{r}.name", need_bind=gate, wrap_width=CW - 210, max_lines=1),
                            label(cx + CW - 36, y + 24, 4, WHITE, bind_text=f"dq.card{r}.amount", align="right", need_bind=gate)]
            widgets.append(tap([cx, cy, CW, ch], "close", gate, input_block=True, haptic="light"))
    widgets += [
        label(MAP[0] + MAP[2] // 2, H // 2 - 20, 5, DIM, text="No map for this place", align="center", need_bind="dq.nomap"),
        label(MAP[0] + MAP[2] // 2, 900, 3, "#FFFF8080", align="center", wrap_width=1000, max_lines=3, need_bind="module_error",
              bind_text="module_error_message")]
    widgets += panel  # over everything
    markers = [{"group": "pin", "count": MAX_PINS, "x": "dq.pin{i}.x", "y": "dq.pin{i}.y", "icon_src_bind": "dq.pin{i}.src", "size": 44},
               {"group": "sel", "count": 1, "x": "dq.sel{i}.x", "y": "dq.sel{i}.y", "icon_src_bind": "dq.sel{i}.src", "size": 160}]
    flags = [f"dq.show_{k}" for k, _, _ in KINDS] + ["dq.hide_collected"]
    manifest = {
        "format": 1, "title_id": "01006C300E9F0000", "name": "DRAGON QUEST XI S map", "min_runtime": 22,
        "requires_module": True, "module": {"abi": 1, "build_ids": ["1719AABFA5EAE42B"]},
        "_note": "Read-only. The maps, windows, icons, font and item names are read at run time from the player's own game files; none "
                 "are shipped. GPL-3.0-or-later.",
        "canvas_w": W, "canvas_h": H, "background": BLACK, "font": "file:font.txt", "font_atlas": "module:font/{p}",
        "font_page_h": 1024, "nav": False,
        "flags": {"dq.panel": 0, **{f: 0 for f in flags}}, "persist_flags": flags, "actions": actions,
        "map": {"style": {"background": BLACK},
                "areas": {"dq": {"min": [0, 0], "max": [1000, 1000], "image": "file:img/blank.png", "dynamic_markers": markers}}},
        "pages": [{"id": "map", "title": "map", "widgets": widgets}]}
    text = json.dumps(manifest, indent=1, ensure_ascii=False) + "\n"
    if "--check" in sys.argv:
        sys.exit(0 if OUT.read_text(encoding="utf-8") == text else "manifest.json differs from gen_manifest.py")
    OUT.write_text(text, encoding="utf-8", newline="\n")


main()
