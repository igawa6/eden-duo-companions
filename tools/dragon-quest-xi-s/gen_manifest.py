#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
"""Writes packages/DragonQuestXIS/dualscreen/manifest.json and native/modules/dq11_sizes.inc (--check: only compares)."""
import json
import re
import sys
from pathlib import Path

OUT = Path(__file__).resolve().parents[2] / "packages/DragonQuestXIS/dualscreen/manifest.json"
SIZES = Path(__file__).resolve().parents[2] / "native/modules/dq11_sizes.inc"
W, H = 1240, 1080
BLACK = "#FF000000"
NAVY = "#FF0B0C28"  # behind the game's parchment, as in 1.0.0 (the module's LoadImage has it too)
ON_BLACK = "@flag:dq.black"  # the player's choice; off at first
WHITE, TAN, DIM = "#FFFFFFFF", "#FFD9B98C", "#FFA08F86"  # the game's menu text, its headings, and what is off
RED = "#FFE07A6A"  # too few, or less than usual
GREEN = "#FF9BD67A"  # more than usual
FAINT = "#5AFFFFFF"  # tint of a picture that is off
FOOT = 992  # the tabs are under this
MAP = [0, 0, W, FOOT]
PAGES = [("map", "Map"), ("party", "Party"), ("items", "Items"), ("recipes", "Recipes"), ("quests", "Quests"), ("bestiary", "Bestiary")]
FIGHT = ("battle", "Battle")  # its page opens by itself, and has a tab only while there is a fight (dq.fight)
FOES, FRIENDS = 8, 4  # dq11_battle.h kMaxFoes, kMaxFriends
MAX_PINS = 96  # dq11_pickups.h kMaxPins
CARD_ROWS = 3  # dq11_pickups.h kCardRows
ITEM_KINDS = [("Items", 65), ("Equipment", 132), ("Materials", 113), ("Key Items", 120), ("Recipe Books", 165)]  # dq11_items.h ItemKind; the words' widths
MAX_ITEMS = 400  # the module's kItemLines
RECIPE_KINDS = [("Weapons", 108), ("Armour", 96), ("Accessories", 144), ("Mini Medals", 150)]  # the module's CraftKind; the words' widths
MAX_RECIPES = 260  # the module's kRecipeLines
QUEST_KINDS = [("Under way", 131), ("Available", 111), ("Finished", 103)]  # dq11_quests.h QuestList; the words' widths
MAX_QUESTS = 61  # dq11_pickups.inc kQuests and the story
BOOK_ORDERS = [("In order", 101), ("Family", 82), ("A to Z", 79), ("Most beaten", 150)]  # dq11_bestiary.h BookOrder; the words' widths
MAX_MONSTERS = 740  # at least dq11_bestiary.inc kMonsters
MEMBERS = 8  # dq11_party.h kMembers
STATS = [[("Attack", 9), ("Defence", 10), ("Strength", 0), ("Resilience", 1), ("Agility", 2)],  # dq11_party.h Value
         [("Deftness", 3), ("Charm", 4), ("Magical Might", 5), ("Magical Mending", 6), ("Skill Points", None)]]
SLOTS = ["Right hand", "Left hand", "Head", "Body", "Accessory", "Accessory"]
MAX_GEAR = 200  # the module's kGearLines
MAX_AREAS = 128  # at least the areas and headings of dq11_browse.inc
# The frames for the story's hint, by the room for its words and their lines; the last ones stand beside an open list. At most 133
# characters, two lines of the widest.
GOAL_BOXES = [*[(room, 1, False) for room in (280, 440, 600, 780, 1040)], (780, 2, False), (1040, 2, False), *[(430, lines, True) for lines in range(1, 6)]]
# switch, name, the game's icon
KINDS = [("goal", "Story goal", "goal"), ("quest", "Quests", "quest"), ("service", "Shops and services", "weapon"), ("travel", "Camps and travel", "camp"), ("chest", "Chests", "chest"),
         ("sparkle", "Sparkly spots", "sparkle"), ("gather", "Gathering spots", "gather"), ("pot", "Pots and wardrobes", "pot"),
         ("book", "Bookshelves", "book")]


def label(x, y, scale, colour, **kw):
    return {"type": "label", "rect": [x, y, 0, 0], "text_scale": scale, "color": colour, **kw}


def sized(text, scale):
    """dq11_font.cpp Sized(): `text` in the letters that the module draws for `scale`."""
    block = 0x180 + 200 * [3, 5, 6, 7, 8, 9].index(scale)
    marks = "\u2013\u2014\u2018\u2019\u201C\u201D\u2026"
    out = ""
    for ch in text:
        c = ord(ch)
        if ch == " " and scale > 4:
            out += chr(block + 95) + " "
        elif 0x20 <= c <= 0x7E:
            out += chr(block + c - 0x20)
        elif 0xA0 <= c <= 0xFF:
            out += chr(block + c - 0xA0 + 96)
        else:
            out += chr(block + 192 + marks.index(ch)) if ch in marks else ch
    return out


def sharpen(widgets, names):
    """The runtime enlarges letters by repeating their pixels, so every text is shown at scale 4, where they are smooth: one of another
    size gets the letters drawn for that size (its words stay readable in _text), at the place and with the lines it would have had.
    `names` collects the module's texts, and the sizes each is shown at."""
    for w in widgets:
        scale = w.get("text_scale", 4)
        if w["type"] != "label" or scale == 4:
            continue
        w["rect"] = [w["rect"][0], w["rect"][1] + 5 * (scale - 4), *w["rect"][2:]]
        w["text_scale"], w["line_gap"] = 4, 8 * scale - 20
        if "text" in w:
            w["_text"], w["text"] = w["text"], sized(w["text"], scale)
        else:
            key = re.sub(r"\{i\}|\d+", "#", w["bind_text"])
            names[key] = names.get(key, 0) | 1 << scale
            w["bind_text"] += f"_t{scale}"


def ui(name, rect, **kw):
    """One of the game's own interface pictures, served by the module."""
    return {"type": "image", "rect": rect, "src": f"module:ui/{name}", **kw}


def window(rect, gate=None):
    """The game's menu window, on a dark backing: it is a little see-through, and the map would show behind the text."""
    x, y, w, h = rect
    gate = {"need_bind": gate} if gate else {}
    return [{"type": "rect", "rect": [x + 7, y + 7, w - 14, h - 14], "bg": "#FF1A0F10", "color": 0, "frame": 0, **gate},
            ui("window", rect, fill="slice", slice=[40, 40, 40, 40], **gate)]


def tap(rect, action, gate=None, **kw):
    return {"type": "rect", "rect": rect, "bg": 0, "color": 0, "frame": 0, **({"need_bind": gate} if gate else {}), "on_tap": action, **kw}


def swipe(view, gate):
    """Lets a drag reach the list at `view` over a window's input_block, which would keep it: the runtime asks the topmost of the two.
    It has nothing to carry (no payload), so nothing is dragged, and a tap goes past it. Gated: only while the list has more than fits."""
    return {"type": "rect", "rect": view, "bg": 0, "color": 0, "frame": 0, "need_bind": gate, "draggable": True}


def check_scrolls(page):
    """What the runtime leaves out without a word: a widget only moves with its list as a repeated one, and a drag only gets to a list
    if no input_block lies over it."""
    for i, w in enumerate(page["widgets"]):
        assert "scroll" not in w or "repeat" in w, w
    for region in page.get("scrolls", []):
        x, y, w, h = region["rect"]
        over = [i for i, b in enumerate(page["widgets"]) if b.get("input_block") and b.get("need_bind") == region.get("show_bind")
                and b["rect"][0] < x + w and x < b["rect"][0] + b["rect"][2] and b["rect"][1] < y + h and y < b["rect"][1] + b["rect"][3]]
        assert not over or any(b.get("draggable") and b["rect"] == region["rect"] for b in page["widgets"][max(over) + 1:]), region


def button(rect, name, icon, action, lit, opened):
    """One of the map page's own buttons: an icon, bright while `lit`, and a word, white while its list is open."""
    x, y, w, h = rect
    return [ui("frame", rect, fill="slice", slice=[28, 28, 28, 28]),
            ui(icon, [x + 14, y + 11, h - 22, h - 22], need_bind=lit), ui(icon, [x + 14, y + 11, h - 22, h - 22], need_bind="!" + lit, tint="#90FFFFFF"),
            label(x + h + 2, y + h // 2 - 10, 4, WHITE, text=name, need_bind=opened), label(x + h + 2, y + h // 2 - 10, 4, TAN, text=name, need_bind="!" + opened),
            tap([x - 6, 0, w + 12, y + h + 8], action, haptic="light")]


def tabs(page):
    """The pages' names in one long window at the foot; the game's pointer stands before the open one, as in its menus."""
    out = [{"type": "rect", "rect": [0, FOOT, W, H - FOOT], "bg": 0, "color": 0, "frame": 0, "input_block": True},
           ui("frame", [20, FOOT + 6, W - 40, H - FOOT - 14], fill="slice", slice=[28, 28, 28, 28])]
    for gate, pages in (("!dq.fight", PAGES), ("dq.fight", [*PAGES, FIGHT])):
        if page == FIGHT[0]:
            if gate[0] == "!":
                continue
            gate = None  # (it is only open during one)
        need = {"need_bind": gate} if gate else {}
        step = (W - 40) // max(len(pages), 5)
        left = W // 2 - step * len(pages) // 2
        scale, hand, at = (5, 52, 14) if len(pages) < 6 else (5, 40, 10) if len(pages) == 6 else (4, 44, 2)  # (seven words only fit smaller)
        for i, (key, name) in enumerate(pages):
            x, y, on = left + i * step, FOOT + 6 + (H - FOOT - 14) // 2, key == page
            if on:
                out.append(ui("cursor", [x + at, y - hand // 2, hand, hand], src_rect=[0, 0, 0.25, 0.25], **need))
            out.append(label(x + step // 2 + 12, y - 12 + (5 - scale) * 2, scale, WHITE if on else TAN, text=name, align="center", **need))
            if not on:
                out.append(tap([x, FOOT, step, H - FOOT], f"page_{key}", gate, haptic="light"))
    return out


def bar(rect, name, value, **kw):
    return {"type": "bar", "rect": rect, "bind": value, "max_bind": value + "_max", "image": f"module:ui/{name}", "color": {"hp": "#FF58B848", "mp": "#FF4888E0", "pep": "#FFF0DC70"}[name],
            "bg": "#90000000", "frame": 0, **kw}


def named(x, y, large, small, colour, bind, width, **more):
    """A fighter's name, never cut: the module fills one of ".name", ".long" (smaller letters), ".small" (the smallest) or, in two lines of those, ".top" and ".foot", by what fits (LayOutBattle has the same numbers)."""
    return [label(x, y, large, colour, bind_text=bind + ".name", wrap_width=width, max_lines=1, **more),
            label(x, y + (large - small) * 7 // 2, small, colour, bind_text=bind + ".long", wrap_width=width + 8, max_lines=1, **more),
            *[label(x, y + large * 4 + up, 3, colour, bind_text=bind + key, wrap_width=width + 8, max_lines=1, **more) for key, up in ((".small", -12), (".top", -25), (".foot", 1))]]


def elements(at, x, y, w, scale, first, step, gate):
    """What each of the seven elements does to a monster, in two columns: more than usual in green, less in red, as usual faint."""
    out = [label(x, y, 4, TAN, text="Damage it takes", need_bind=gate), label(x + w - 104, y, 4, GREEN, text="Weak", align="right", need_bind=gate), label(x + w, y, 4, RED, text="Resists", align="right", need_bind=gate)]
    left = w * 27 // 50  # (it has the longest word)
    cells = [(x, y + first + e * step, left) if e < 4 else (x + left + 30, y + first + (e - 4) * step, w - left - 30) for e in range(7)]
    for e, (name, (cx, cy, cw)) in enumerate(zip(("Fire", "Ice", "Wind", "Lightning", "Earth", "Dark", "Light"), cells)):
        for state, word, value in (("up", WHITE, GREEN), ("less", WHITE, RED), ("same", DIM, DIM)):
            on = {"need_bind": f"{at}{e}.{state}"}
            out += [label(cx, cy, scale, word, text=name, **on), label(cx + cw, cy, scale, value, bind_text=f"{at}{e}.value", align="right", **on)]
    return out


def fight():
    """The fight's page: whose turn it is, the monsters (one at length if asked for), the party; and then what the fight brought."""
    ON, OVER, OPTIONS = "dq.b.fighting", "dq.b.over", "dq.b.options"
    LIT = {"bg": "#38D9B98C", "color": 0, "frame": 0}
    TOP = 100  # the monsters
    # the party: one or two in a low box, more in two rows; the windows above it reach down to it
    ROOMS = (("dq.b.low", 720), ("dq.b.full", 600))
    # whose turn it is
    BW = 180
    out = [*window([20, 12, W - 40 - BW - 8, 84], ON), label(52, 44, 4, TAN, bind_text="dq.b.round", need_bind=ON),
           ui("cursor", [172, 30, 48, 48], src_rect=[0, 0, 0.25, 0.25], need_bind="dq.b.acting"), *named(228, 42, 5, 4, WHITE, "dq.b.now", 280, need_bind="dq.b.acting"),
           label(520, 44, 4, TAN, text="Next", need_bind="dq.b.more"), *[part for i in range(6) for part in (
               {"type": "image", "rect": [598 + i * 68, 24, 60, 60], "src_bind": f"dq.t{i}.src", "need_bind": "dq.b.more"},
               label(598 + i * 68 + 30, 42, 5, WHITE, bind_text=f"dq.t{i}.word", align="center", need_bind="dq.b.more"),
               label(598 + i * 68 + 60, 62, 4, WHITE, bind_text=f"dq.t{i}.letter", align="right", outline=BLACK, outline_px=2, need_bind="dq.b.more"))],
           ui("frame", [W - 20 - BW, 12, BW, 84], fill="slice", slice=[28, 28, 28, 28], need_bind=ON), label(W - 20 - BW // 2, 42, 5, TAN, text="Options", align="center", need_bind=ON),
           tap([W - 20 - BW, 0, BW + 20, 98], "options", ON, haptic="light")]
    # the monsters, in lines as tall and as wide as there is room for
    for room, mid in ROOMS:
        out += [*window([20, TOP, W - 40, mid - TOP - 4], room + "_fight"),
                {"type": "rect", "rect": [628, TOP + 24, 2, mid - TOP - 52], "bg": "#60D9B98C", "color": 0, "frame": 0, "need_bind": room + "_open"}]
    #          the line: w, h; name: y, scale, width, scale of a long one; "Lv.": x, y, scale; statuses: x, y, side; HP: number's y and scale, bar's rect
    for key, w, h, name, state, signs, points, line in (
            ("wide_few", 1168, 116, (20, 7, 420, 5), (102, 76, 5), (540, 26, 52), (16, 7), [768, 70, 380, 26]),
            ("wide_many", 1168, 58, (16, 6, 366, 5), (430, 18, 5), (540, 6, 46), (16, 6), [748, 18, 220, 24]),
            ("half_few", 580, 116, (18, 6, 280, 4), (102, 70, 5), (186, 64, 40), (20, 5), [380, 72, 184, 22]),
            ("half_many", 580, 58, (16, 5, 244, 4), None, (306, 10, 38), (8, 4), [440, 36, 124, 14])):
        x, y = 36, TOP + 16
        side = 88 if h == 116 else 50  # its picture, before the name
        each = {"repeat": FOES if key.endswith("many") else 4, "repeat_bind": f"dq.f_{key}", "repeat_dy": h}
        out += [{"type": "rect", "rect": [x, y + 2, w, h - 4], **LIT, **each, "need_bind": "dq.f{i}.on"},
                *[part for colour, gate in ((WHITE, "up"), (DIM, "down")) for part in named(x + side + 34 if h == 116 else x + side + 14, y + name[0], name[1], name[3], colour, "dq.f{i}", name[2], **each, need_bind="dq.f{i}." + gate)],
                {"type": "image", "rect": [x + (14 if h == 116 else 6), y + (h - side) // 2, side, side], "src_bind": "dq.f{i}.src", **each, "need_bind": "dq.f{i}.up"},
                {"type": "image", "rect": [x + (14 if h == 116 else 6), y + (h - side) // 2, side, side], "src_bind": "dq.f{i}.src", **each, "need_bind": "dq.f{i}.down", "tint": "#50FFFFFF"},
                *([label(x + 20 + state[0], y + state[1], state[2], TAN, bind_text="dq.f{i}.state", **each)] if state else []),
                *[{"type": "image", "rect": [x + 20 + signs[0] + n * (signs[2] + 4), y + signs[1], signs[2], signs[2]], "src_bind": f"dq.f{{i}}.s{n}", **each} for n in range(3 if key == "half_many" else 4)],
                label(x + w - 16, y + points[0], points[1], WHITE, bind_text="dq.f{i}.hp_text", align="right", **each, need_bind="dq.f{i}.bar"),
                bar([x + line[0], y + line[1], *line[2:]], "hp", "dq.f{i}.hp", **each, need_bind="dq.f{i}.bar"),
                tap([x, y, w, h], "foe", None, payload="{i}", haptic="light", **each)]
    # the one at length
    OPEN, known = "dq.b.open", "dq.f.known"
    x, w, y = 654, 536, TOP + 20
    drops = {"repeat": 2, "repeat_bind": "dq.d_count", "repeat_dy": 46, "need_bind": known}
    out += [{"type": "image", "rect": [x, y - 8, 88, 88], "src_bind": "dq.f.src", "need_bind": OPEN}, *named(x + 100, y + 6, 6, 4, WHITE, "dq.f", w - 100, need_bind=OPEN),
            label(x + 100, y + 50, 4, TAN, bind_text="dq.f.level", need_bind=OPEN), label(x + w, y + 50, 4, TAN, bind_text="dq.f.beaten", align="right", need_bind=OPEN),
            ui("line", [x, y + 78, w, 20], need_bind=OPEN),
            label(x + w // 2, y + 190, 5, DIM, text="Beat one to see its weak points and what it drops", align="center", wrap_width=w - 60, max_lines=3, need_bind="dq.f.hidden"),
            *elements("dq.f.e", x, y + 98, w, 5, 34, 38, known),
            label(x, y + 292, 4, TAN, text="May drop", need_bind=known), label(x, y + 326, 5, DIM, text="Nothing", need_bind="dq.d_none"),
            {"type": "image", "rect": [x, y + 316, 44, 44], "src_bind": "dq.d{i}.src", **drops},
            *named(x + 58, y + 326, 5, 4, WHITE, "dq.d{i}", 410, **drops), label(x + w, y + 328, 4, TAN, bind_text="dq.d{i}.how", align="right", **drops),
            label(x, y + 424, 4, TAN, text="Experience", need_bind=known), label(x + 152, y + 420, 5, WHITE, bind_text="dq.f.exp", need_bind=known),
            label(x + 330, y + 424, 4, TAN, text="Gold", need_bind=known), label(x + w - 48, y + 420, 5, WHITE, bind_text="dq.f.gold", align="right", need_bind=known),
            ui("gold", [x + w - 40, y + 412, 38, 38], need_bind=known)]
    # what it brought
    won = "dq.b.won"
    x, w = W // 2 - 340, 680
    for room, mid in ROOMS:
        out += window([20, 12, W - 40, mid - 16], room + "_over")
    out += [label(W // 2, 48, 9, WHITE, bind_text="dq.b.end", align="center", need_bind=OVER), ui("line", [x, 116, w, 24], need_bind=OVER),
            label(x, 160, 7, TAN, text="Experience", need_bind=won), label(x + w, 160, 7, WHITE, bind_text="dq.b.exp", align="right", need_bind=won),
            label(x, 222, 7, TAN, text="Gold", need_bind=won), label(x + w - 68, 222, 7, WHITE, bind_text="dq.b.gold", align="right", need_bind=won),
            ui("gold", [x + w - 58, 214, 58, 58], need_bind=won)]
    line = {"repeat": 4, "repeat_bind": "dq.w_count", "repeat_dy": 74}
    out += [{"type": "image", "rect": [x, 292, 64, 64], "src_bind": "dq.w{i}.src", **line}, label(x + 84, 308, 6, WHITE, bind_text="dq.w{i}.name", wrap_width=w - 84, max_lines=1, **line)]
    for i in range(8):
        x, y, two = 52 + i // 4 * 580, 292 + i % 4 * 74, {"need_bind": f"dq.w{i}.two"}
        out += [{"type": "image", "rect": [x, y, 60, 60], "src_bind": f"dq.w{i}.src", **two}, label(x + 76, y + 16, 5, WHITE, bind_text=f"dq.w{i}.name", wrap_width=480, max_lines=1, **two)]
    # the party: alone, two side by side, or more in two rows
    for room, mid in ROOMS:
        out += window([20, mid, W - 40, FOOT - mid - 4], room)
    #  the cell: w, h; face; name: x, y, scale, width, scale of a long one; statuses: y, side; lines: x, y, step, words' scale; bar: x, w, h; numbers' scale
    for size, most, w, h, face, name, signs, rows, line, points in (
            ("one", 1, 1168, 232, 184, (220, 16, 7, 420, 5), (14, 48), (220, 78, 50, 5), (90, 560, 26), 6),
            ("two", 2, 580, 232, 112, (132, 12, 6, 340, 5), (52, 36), (132, 100, 44, 4), (56, 180, 22), 6),
            ("many", 4, 580, 174, 112, (124, 8, 5, 190, 4), (4, 36), (124, 50, 40, 4), (56, 190, 22), 5)):
        for i in range(most):
            x, y, a = 36 + i % 2 * 588, ROOMS[size == "many"][1] + 18 + i // 2 * 176, f"dq.a{i}"
            at = f"{a}.{size}"
            here = {"need_bind": at}
            sx = x + (name[0] if size == "two" else w - (150 if size == "one" else 100) - 4 * (signs[1] + 4))
            out += [{"type": "rect", "rect": [x, y, w, h], **LIT, "need_bind": at + "_on"}, {"type": "image", "rect": [x + 8, y + 8, face, face], "src_bind": a + ".face", **here},
                    *named(x + name[0], y + name[1], name[2], name[4], WHITE, a, name[3], **here),
                    label(x + w - 14, y + name[1] + 2, name[2] - (0 if size == "many" else 1), TAN, bind_text=a + ".level", align="right", **here),
                    *[{"type": "image", "rect": [sx + n * (signs[1] + 4), y + signs[0], signs[1], signs[1]], "src_bind": f"{a}.s{n}", **here} for n in range(4)]]
            for n, (key, word) in enumerate((("hp", "HP"), ("mp", "MP"), ("pep", "Pep"))):
                ly = y + rows[1] + n * rows[2]
                gate = at if key != "pep" else at + "_pep"
                number = gate if key != "pep" else at + "_points"
                mid = ly + points * 7 // 2  # (the middle of the numbers)
                out += [label(x + rows[0], mid - rows[3] * 7 // 2, rows[3], TAN, text=word, need_bind=gate), bar([x + rows[0] + line[0], mid - line[2] // 2, line[1], line[2]], key, f"{a}.{key}", need_bind=gate),
                        label(x + w - 14, ly, points, WHITE, bind_text=f"{a}.{key}_text", align="right", need_bind=number)]
                if key == "pep":  # the game's sign of it: bright once it may happen at any turn
                    tell = 5 if size == "one" else 4
                    side, px = line[2] + 22, x + rows[0] + line[0] + line[1] + 6
                    out += [ui("pepped", [px, mid - side // 2, side, side], need_bind=at + "_soon"), ui("pepped", [px, mid - side // 2, side, side], need_bind=at + "_later", tint="#30FFFFFF"),
                            label(x + w - 14, ly + (points - tell) * 3, tell, WHITE, text="Pepped up!", align="right", need_bind=at + "_pepped")]
    # the options, over it all: a red tick on those that are on, and a tap anywhere else closes them
    PW, ROW, HEAD = 660, 96, 74
    PX, PY = W - 20 - PW, 100
    PH = HEAD + 4 * ROW + 26
    out += [tap([0, 0, W, FOOT], "options", OPTIONS, input_block=True), *window([PX, PY, PW, PH], OPTIONS),
            {"type": "rect", "rect": [PX, PY, PW, PH], "bg": 0, "color": 0, "frame": 0, "need_bind": OPTIONS, "input_block": True},
            label(PX + PW // 2, PY + 26, 5, TAN, text="Options", align="center", need_bind=OPTIONS), ui("line", [PX + 28, PY + 58, PW - 56, 20], need_bind=OPTIONS)]
    for i, (key, word, about) in enumerate((("enemy_hp", "Monsters' HP", "A bar with what each one has left"),
                                            ("details", "Monster details", "Weak points, drops, experience and gold"),
                                            ("unbeaten", "Details of new monsters", "Also for kinds you have not beaten yet"),
                                            ("pep", "Pep gauge", "How close each one is to pepping up"))):
        y = PY + HEAD + i * ROW
        for on, gate in ((True, f"dq.on_{key}"), (False, f"dq.off_{key}")):
            out += [label(PX + 36, y + 18, 5, WHITE if on else DIM, text=word, need_bind=gate), label(PX + 36, y + 58, 4, TAN if on else DIM, text=about, need_bind=gate),
                    ui("check", [PX + PW - 90, y + 20, 56, 56], need_bind=gate, **({} if on else {"tint": "#28FFFFFF"}))]
        out.append(tap([PX, y, PW, ROW], key, OPTIONS, haptic="light"))
    return out + tabs(FIGHT[0])


def main():
    actions = {"pin": {"kind": "module", "action": "pin", "argument": "$payload"},
               "close": {"kind": "module", "action": "close", "argument": 0},
               **{f"page_{key}": {"kind": "page", "page": key, "transition": "fade", "duration_ms": 120} for key, _ in [*PAGES, FIGHT]},
               "filter": {"kind": "module", "action": "filter", "argument": 0},
               "maps": {"kind": "module", "action": "maps", "argument": 0},
               "area": {"kind": "module", "action": "area", "argument": "$payload"},
               "next": {"kind": "module", "action": "step", "argument": 1},
               "last": {"kind": "module", "action": "step", "argument": -1},
               "member": {"kind": "module", "action": "member", "argument": "$payload"},
               "item": {"kind": "module", "action": "item", "argument": "$payload"},
               **{f"kind{k}": {"kind": "module", "action": "kind", "argument": k} for k in range(len(ITEM_KINDS))},
               "use": {"kind": "module", "action": "use", "argument": "$payload"}, "touch_items": {"kind": "flag", "flag": "dq.touch_items"},
               "touch_party": {"kind": "flag", "flag": "dq.touch_party"}, "skills": {"kind": "module", "action": "skills"},
               "gear_slot": {"kind": "module", "action": "gear_slot", "argument": "$payload"}, "gear": {"kind": "module", "action": "gear", "argument": "$payload"},
               "gear_back": {"kind": "module", "action": "gear_back"}, "gear_do": {"kind": "module", "action": "gear_do"},
               "craft": {"kind": "module", "action": "craft", "argument": "$payload"},
               **{f"craft_kind{k}": {"kind": "module", "action": "craft_kind", "argument": k} for k in range(len(RECIPE_KINDS))},
               "quest": {"kind": "module", "action": "quest", "argument": "$payload"},
               **{f"quest_kind{k}": {"kind": "module", "action": "quest_kind", "argument": k} for k in range(len(QUEST_KINDS))},
               "monster": {"kind": "module", "action": "monster", "argument": "$payload"},
               **{f"book_order{k}": {"kind": "module", "action": "book_order", "argument": k} for k in range(len(BOOK_ORDERS))},
               "foe": {"kind": "module", "action": "foe", "argument": "$payload"},
               "enemy_hp": {"kind": "flag", "flag": "dq.show_enemy_hp"}, "unbeaten": {"kind": "flag", "flag": "dq.show_unbeaten"},
               "details": {"kind": "flag", "flag": "dq.show_details"}, "pep": {"kind": "flag", "flag": "dq.show_pep"}, "options": {"kind": "module", "action": "options", "argument": 0},
               "giver": {"kind": "module", "action": "giver", "argument": 0},  # (then the module's dq.to_map opens the map's page)
               "back": {"kind": "module", "action": "back", "argument": 0},
               "unvisited": {"kind": "flag", "flag": "dq.show_unvisited"},
               "icons_default": {"kind": "flag", "flag": "dq.icons", "value": -1}, "icons_all": {"kind": "flag", "flag": "dq.icons", "value": "$dq.icons_all"}}
    # (a map's own background is fixed, so there is one map for each of the two; only the chosen one is there)
    widgets = [{"type": "map", "id": name, "rect": MAP, "area": "dq", "area_label": False, "bg": colour, "need_bind": gate,
                "pan_zoom": True, "min_zoom": 1, "max_zoom": 6, "image_bind": "map.src",
                "marker_x_bind": "map.me_x", "marker_y_bind": "map.me_y", "marker_src": "module:ui/hero",
                "marker_size": [120, 120], "marker_rotate_bind": "map.me_dir",
                "on_marker_tap": "pin", "marker_tap_groups": ["pin"], "marker_hit_px": 40}
               for name, colour, gate in (("dq_map", NAVY, "!" + ON_BLACK), ("dq_map_black", BLACK, ON_BLACK))]
    widgets += [
               # the title the game's own map screen gives this map
               label(28, 28, 4, WHITE, bind_text="dq.title", outline=BLACK, outline_px=2, wrap_width=560, max_lines=2,
                     need_bind="!dq.card_top")]
    # The story's hint, in the game's words, at the foot of the map beside its sign: in a frame of its own, as the map is as light as
    # the letters. The module shows the smallest frame that the words fit in (dq.goal_b#), the one at the top (dq.goal_t#) where it
    # would lie over the sign on the map, and none while a card is open.
    for gate, top, room, lines in [(f"dq.goal_{at}{i}", at == "t", room, lines) for i, (room, lines, beside) in enumerate(GOAL_BOXES) for at in ("b" if beside else "bt")]:
        h = 36 + 32 * lines
        x, y, w = 20, 88 if top else FOOT - 4 - h, 80 + room + 26
        widgets += [{"type": "rect", "rect": [x + 5, y + 5, w - 10, h - 10], "bg": "#FF1A0F10", "color": 0, "frame": 0, "need_bind": gate},
                    ui("frame", [x, y, w, h], fill="slice", slice=[28, 28, 28, 28], need_bind=gate),
                    ui("goal", [x + 16, y + h // 2 - 25, 50, 50], need_bind=gate),
                    label(x + 80, y + h // 2 - 10 - 16 * (lines - 1), 4, WHITE, bind_text="dq.goal", wrap_width=room + 4, max_lines=lines, need_bind=gate)]
    # "Filter" opens a list with a switch per kind of icon, a red tick (the game's) on those that are on. "Default" and "All" set every
    # icon at once; the ticked one is what is on now, neither while the choice is the player's own. A tap anywhere else closes the list.
    PW, ROW, HEAD = 520, 72, 74
    PX, PY, PH = W - 20 - PW, 88, FOOT - 88 - 12
    OPEN = "dq.filter_open"
    panel = [tap(MAP, "filter", OPEN, input_block=True), *window([PX, PY, PW, PH], OPEN),
             {"type": "rect", "rect": [PX, PY, PW, PH], "bg": 0, "color": 0, "frame": 0, "need_bind": OPEN, "input_block": True},
             label(PX + PW // 2, PY + 28, 4, TAN, text="Filter", align="center", need_bind=OPEN),
             ui("line", [PX + 28, PY + 54, PW - 56, 20], need_bind=OPEN)]
    BW, BH = (PW - 56 - 16) // 2, 64
    for i, (key, name) in enumerate((("default", "Default"), ("all", "All"))):
        x, y = PX + 28 + i * (BW + 16), PY + HEAD + 6
        panel += [ui("frame", [x, y, BW, BH], fill="slice", slice=[28, 28, 28, 28], need_bind=OPEN),
                  label(x + BW // 2 - 20, y + 22, 4, WHITE, text=name, align="center", need_bind=f"dq.on_{key}"),
                  ui("check", [x + BW - 60, y + 10, 44, 44], need_bind=f"dq.on_{key}"),
                  label(x + BW // 2, y + 22, 4, TAN, text=name, align="center", need_bind=f"dq.off_{key}"),
                  tap([x, y, BW, BH], f"icons_{key}", OPEN, haptic="light")]
    top = PY + HEAD + BH + 22
    view = [PX + 16, top, PW - 32, PY + PH - 26 - top]
    # one line each: the icon, the switch, the word at its end (or the module's count), and what a tap does
    lines = [(icon, name, key, (None, None), {"kind": "flag", "flag": "dq.icons", "value": f"$dq.icons_{key}"}) for key, name, icon in KINDS]
    lines += [None, ("grey-chest", "Collected items", "collected", ("grey", "hidden"), {"kind": "flag", "flag": "dq.hide_collected"}),
              None, (None, "Black background", "black", ("on", "off"), {"kind": "flag", "flag": "dq.black"})]
    panel.append(swipe(view, OPEN))
    y, row = top, {"scroll": "dq.filter", "repeat": 1}
    for line in lines:
        if line is None:
            panel.append(ui("line", [PX + 28, y, PW - 56, 20], need_bind=OPEN, **row))
            y += 20
            continue
        icon, name, key, ends, action = line
        actions[f"switch_{key}"] = action
        for on, gate in ((True, f"dq.on_{key}"), (False, f"dq.off_{key}")):  # (the module's: the list open, and the switch)
            colour, more = WHITE if on else DIM, {"need_bind": gate, **row}
            panel += [ui(icon, [PX + 32, y + 12, 48, 48], **more, **({} if on else {"tint": FAINT})) if icon else  # (the background: a black square)
                      {"type": "rect", "rect": [PX + 38, y + 18, 36, 36], "bg": BLACK, "color": TAN if on else DIM, "frame": 2, **more},
                      label(PX + 98, y + 26, 4, colour, text=name, **more),
                      *([] if key == "goal" else [label(PX + PW - 96, y + 26, 4, colour, align="right", **({"text": ends[not on]} if ends[0] else {"bind_text": f"dq.n_{key}"}), **more)]),
                      ui("check", [PX + PW - 84, y + 12, 48, 48], **more, **({} if on else {"tint": "#28FFFFFF"}))]
        panel.append(tap([PX + 16, y, PW - 44, ROW], f"switch_{key}", OPEN, haptic="light", **row))
        y += ROW
    filter_scroll = {"id": "dq.filter", "rect": view, "content_h": y - top, "show_bind": OPEN, "bar": "#FFD9B98C", "bar_track": "#30FFFFFF", "bar_w": 6}
    # Any area's map: "Places" opens the list of the places he has been to, in the game's order of kinds. While another
    # map is shown, its title has the way back (the hero's arrow) and the area's other floors under it.
    MW, MH, MR = 640, FOOT - 88 - 12, 60
    MX, MY, SHOW = W - 20 - MW, 88, "dq.maps_open"
    view = [MX + 28, MY + 78, MW - 56, MH - 78 - 118]
    scrolls = [filter_scroll, {"id": "dq.maps", "rect": view, "count_bind": "dq.m_count", "row_h": MR, "show_bind": SHOW, "bar": "#FFD9B98C",
                "bar_track": "#30FFFFFF", "bar_w": 6}]
    assert view[3] // MR == 11  # the module's dq.maps_long
    each = {"repeat": MAX_AREAS, "repeat_bind": "dq.m_count", "repeat_dy": MR, "scroll": "dq.maps", "need_bind": SHOW}
    x, y = view[0], view[1]
    panel += [tap(MAP, "maps", SHOW, input_block=True), *window([MX, MY, MW, MH], SHOW),
              {"type": "rect", "rect": [MX, MY, MW, MH], "bg": 0, "color": 0, "frame": 0, "need_bind": SHOW, "input_block": True},
              label(MX + MW // 2, MY + 28, 4, TAN, text="Places", align="center", need_bind=SHOW),
              ui("line", [MX + 28, MY + 54, MW - 56, 20], need_bind=SHOW), swipe(view, "dq.maps_long"),
              {"type": "image", "rect": [x + 8, y + 6, 48, 48], "src_bind": "dq.m{i}.src", **each},
              label(x + 8, y + 22, 3, TAN, bind_text="dq.m{i}.head", **each),
              label(x + 74, y + 18, 4, WHITE, bind_text="dq.m{i}.name", wrap_width=view[2] - 74 - 114, max_lines=1, **each),
              {"type": "image", "rect": [x + view[2] - 110, y + 8, 44, 44], "src_bind": "dq.m{i}.quest", **each},
              {"type": "image", "rect": [x + view[2] - 62, y + 8, 44, 44], "src_bind": "dq.m{i}.me", **each},
              tap([x, y, view[2] - 12, MR], "area", None, payload="{i}", haptic="light", **each)]
    y = MY + MH - 100
    panel.append(ui("line", [MX + 28, y - 20, MW - 56, 20], need_bind=SHOW))
    for on, gate in ((True, "dq.on_unvisited"), (False, "dq.off_unvisited")):
        colour = WHITE if on else DIM
        panel += [label(MX + 36, y + 26, 4, colour, text="Places not visited yet", need_bind=gate),
                  label(MX + MW - 96, y + 26, 4, colour, text="shown" if on else "hidden", align="right", need_bind=gate),
                  ui("check", [MX + MW - 80, y + 12, 48, 48], need_bind=gate, **({} if on else {"tint": "#28FFFFFF"}))]
    panel.append(tap([MX, y, MW, 72], "unvisited", SHOW, haptic="light"))
    widgets += [ui("hero", [20, 104, 72, 72], need_bind="dq.browse"), tap([0, 92, 104, 100], "back", "dq.browse", haptic="light"),
                ui("arrow", [122, 120, 40, 40], need_bind="dq.browse_more", flip_x=True), tap([104, 92, 74, 100], "last", "dq.browse_more", haptic="light"),
                label(226, 132, 4, WHITE, bind_text="dq.browse_page", align="center", outline=BLACK, outline_px=2, need_bind="dq.browse_more"),
                ui("arrow", [290, 120, 40, 40], need_bind="dq.browse_more"), tap([274, 92, 80, 100], "next", "dq.browse_more", haptic="light")]
    # The tapped pickup's card, as tall as what is in it, over the foot of the map (or its top, for a pickup at the foot); a tap on
    # it closes it.
    CW, CROW = 560, 68
    cx = (W - CW) // 2
    for n in range(1, CARD_ROWS + 1):
        ch = 68 + n * CROW + (36 if n == 1 else 22)  # (one row may be a long quest name, on two lines)
        for gate, cy in ((f"dq.card_foot{n}", FOOT - ch - 12), (f"dq.card_top{n}", 16)):
            widgets += [*window([cx, cy, CW, ch], gate), label(cx + 32, cy + 28, 3, TAN, bind_text="dq.card_title", need_bind=gate),
                        ui("line", [cx + 28, cy + 48, CW - 56, 20], need_bind=gate)]
            for r in range(n):
                y = cy + 68 + r * CROW
                widgets += [{"type": "image", "rect": [cx + 32, y + 4, 60, 60], "src_bind": f"dq.card{r}.src", "need_bind": gate},
                            label(cx + 110, y + 24, 4, WHITE, bind_text=f"dq.card{r}.name", need_bind=gate, wrap_width=CW - 150 if n == 1 else CW - 210, max_lines=2 if n == 1 else 1),
                            label(cx + CW - 36, y + 24, 4, WHITE, bind_text=f"dq.card{r}.amount", align="right", need_bind=gate)]
            widgets.append(tap([cx, cy, CW, ch], "close", gate, input_block=True, haptic="light"))
    widgets += [
        label(MAP[0] + MAP[2] // 2, FOOT // 2 - 12, 5, DIM, text="No map for this place", align="center", need_bind="dq.nomap"),
        label(MAP[0] + MAP[2] // 2, FOOT - 150, 4, WHITE, text="No fast travel points unlocked yet", align="center", outline=BLACK, outline_px=2, need_bind="dq.no_zooms"),
        label(W // 2, FOOT // 2 - 12, 4, DIM, text="Load a save to see the map", align="center", need_bind="dq.wait"),
        label(MAP[0] + MAP[2] // 2, 900, 4, "#FFFF8080", align="center", wrap_width=1000, max_lines=3, need_bind="module_error",
              bind_text="module_error_message")]
    widgets += [*button([W - 20 - 158 - 10 - 172, 16, 172, 60], "Places", "village", "maps", "dq.maps_lit", SHOW),
                *button([W - 20 - 158, 16, 158, 60], "Filter", "chest", "filter", "dq.lit", OPEN)]
    widgets += panel + tabs("map")  # over everything
    # The party's page: its members at the left with their gold under them, the chosen one at length at the right.
    P1 = "dq.party_shown"
    PX, PY, PW, PH = 20, 12, W - 40, FOOT - 12 - 4
    LX, LY, LW, LH = PX + 24, PY + 26, 440, 106
    line = {"repeat": MEMBERS, "repeat_bind": "dq.p_count", "repeat_dy": LH, "need_bind": P1}

    party = [*window([PX, PY, PW, PH], None),
             label(W // 2, FOOT // 2, 4, DIM, text="Load a save to see the party", align="center", need_bind="!" + P1),
             ui("line", [LX, PY + PH - 86, LW, 20], need_bind=P1),
             label(LX + 14, PY + PH - 50, 4, TAN, text="Gold", need_bind=P1),
             label(LX + LW - 58, PY + PH - 50, 4, WHITE, bind_text="dq.gold", align="right", need_bind=P1),
             ui("gold", [LX + LW - 50, PY + PH - 60, 40, 40], need_bind=P1),
              {"type": "rect", "rect": [LX, LY + 2, LW, LH - 4], "bg": "#38D9B98C", "color": 0, "frame": 0, **line, "need_bind": "dq.p{i}.on"},
              {"type": "image", "rect": [LX + 8, LY + 8, 90, 90], "src_bind": "dq.p{i}.face", **line},
              label(LX + 114, LY + 16, 4, WHITE, bind_text="dq.p{i}.name", wrap_width=210, max_lines=1, **line),
              label(LX + LW - 14, LY + 18, 3, TAN, bind_text="dq.p{i}.level", align="right", **line)]
    for name, y in (("hp", 49), ("mp", 77)):
        party += [label(LX + 114, LY + y, 3, TAN, text=name.upper(), **line), bar([LX + 152, LY + y + 1, 148, 14], name, "dq.p{i}." + name, **line),
                  label(LX + LW - 14, LY + y, 3, WHITE, bind_text="dq.p{i}." + name + "_text", align="right", **line)]
    party.append(tap([LX, LY, LW, LH], "member", None, payload="{i}", haptic="light", **line))
    # the chosen one
    x, w = LX + LW + 34, PX + PW - 32 - (LX + LW + 34)
    P1 = "dq.c_shown"  # (not while a place's pieces are listed)
    party += [{"type": "image", "rect": [x, LY, 232, 232], "src_bind": "dq.c.bust", "need_bind": P1},
              label(x + 256, LY + 12, 5, WHITE, bind_text="dq.c.name", wrap_width=w - 256 - 110, max_lines=1, need_bind=P1),
              label(x + w, LY + 16, 4, TAN, bind_text="dq.c.level", align="right", need_bind=P1)]
    for name, y in (("hp", 66), ("mp", 104)):
        party += [label(x + 256, LY + y, 4, TAN, text=name.upper(), need_bind=P1), bar([x + 308, LY + y + 1, w - 308 - 140, 18], name, "dq.c." + name, need_bind=P1),
                  label(x + w, LY + y, 4, WHITE, bind_text=f"dq.c.{name}_text", align="right", need_bind=P1)]
    for name, key, y in (("Experience", "exp", 150), ("To the next level", "next", 188)):
        party += [label(x + 256, LY + y, 4, TAN, text=name, need_bind=P1), label(x + w, LY + y, 4, WHITE, bind_text=f"dq.c.{key}", align="right", need_bind=P1)]
    y = LY + 236
    party.append(ui("line", [x, y, w, 20], need_bind=P1))
    half = (w - 48) // 2
    for col, stats in enumerate(STATS):
        for r, (name, value) in enumerate(stats):
            cx, ry = x + col * (half + 48), y + 34 + r * 40
            party += [label(cx, ry, 4, TAN, text=name, need_bind=P1),
                      label(cx + half, ry, 4, WHITE, bind_text="dq.c.points" if value is None else f"dq.c.v{value}", align="right", need_bind=P1)]
    y += 34 + 5 * 40
    party.append(ui("line", [x, y, w, 20], need_bind=P1))
    ON, OFF = "dq.t_on", "dq.t_off"
    for s, name in enumerate(SLOTS):
        ry = y + 26 + s * 60
        party += [ui("frame", [x - 10, ry - 3, w + 20, 58], fill="slice", slice=[28, 28, 28, 28], need_bind=ON), tap([x - 10, ry - 4, w + 20, 60], "gear_slot", ON, payload=str(s + 1), haptic="light"),
                  {"type": "image", "rect": [x, ry, 52, 52], "src_bind": f"dq.c.g{s}.src", "need_bind": P1},
                  label(x + 68, ry + 18, 4, WHITE, bind_text=f"dq.c.g{s}.name", wrap_width=w - 68 - 130, max_lines=1, need_bind=P1),
                  label(x + 68, ry + 18, 4, DIM, bind_text=f"dq.c.g{s}.none", need_bind=P1),
                  label(x + w - 6, ry + 20, 3, DIM, text=name, align="right", need_bind=P1)]
    # Under it the switch for doing things by touch and, with that on, the button for the game's own skill screen.
    by = y + 26 + 6 * 60 + 6
    party += [label(x + 6, by + 24, 4, DIM, text="Change gear and use skill points by touch", need_bind=OFF), ui("check", [x + w - 52, by + 8, 48, 48], need_bind=OFF, tint="#28FFFFFF"),
              tap([x - 10, by, w + 20, 64], "touch_party", OFF, haptic="light"),
              label(x + 6, by + 24, 4, WHITE, text="By touch", need_bind=ON), label(x + 176, by + 24, 4, WHITE, text="on", align="right", need_bind=ON), ui("check", [x + 186, by + 8, 48, 48], need_bind=ON),
              tap([x - 10, by, 260, 64], "touch_party", ON, haptic="light")]
    bx, bw = x + 262, w - 262 + 10
    for gate, ink, look in (("dq.k_yes", WHITE, {}), ("dq.k_no", DIM, {"tint": "#70FFFFFF"})):
        party += [ui("frame", [bx, by + 2, bw, 60], fill="slice", slice=[28, 28, 28, 28], need_bind=gate, **look), label(bx + bw // 2, by + 24, 4, ink, bind_text="dq.k_say", align="center", need_bind=gate),
                  tap([bx, by, bw, 64], "skills", gate, **({"haptic": "medium"} if ink == WHITE else {}))]

    # A place on the body, tapped: what can be worn there, what the chosen piece would change, and the button that has it done.
    E1, IR, ROWS = "dq.e_shown", 62, 7  # (the module has the number of rows too, for dq.e_long)
    view = [x - 10, LY + 92, w + 20, IR * ROWS]
    each = {"repeat": MAX_GEAR, "repeat_bind": "dq.e_count", "repeat_dy": IR, "scroll": "dq.gear", "need_bind": E1}
    lx, lw, ly = view[0], view[2] - 14, view[1]
    party += [{"type": "image", "rect": [x, LY - 4, 72, 72], "src_bind": "dq.e.face", "need_bind": E1},
              label(x + 88, LY + 2, 5, WHITE, bind_text="dq.e.name", wrap_width=w - 88 - 160, max_lines=1, need_bind=E1), label(x + 88, LY + 42, 4, TAN, bind_text="dq.e.place", need_bind=E1),
              ui("frame", [x + w - 140, LY + 2, 150, 60], fill="slice", slice=[28, 28, 28, 28], need_bind=E1), label(x + w - 65, LY + 24, 4, WHITE, text="Back", align="center", need_bind=E1),
              tap([x + w - 160, LY - 20, 180, 92], "gear_back", E1, haptic="light"),
              ui("line", [x, LY + 70, w, 20], need_bind=E1), label(x + w // 2, ly + 190, 4, DIM, text="Nothing to wear here", align="center", need_bind="dq.e_empty"),
              {"type": "rect", "rect": [lx, ly + 2, lw, IR - 4], "bg": "#38D9B98C", "color": 0, "frame": 0, **each, "need_bind": "dq.e{i}.on"},
              {"type": "image", "rect": [lx + 10, ly + 6, 50, 50], "src_bind": "dq.e{i}.src", **each},
              label(lx + 74, ly + 21, 4, WHITE, bind_text="dq.e{i}.name", wrap_width=lw - 74 - 204, max_lines=1, **each),
              {"type": "image", "rect": [lx + lw - 202, ly + 8, 46, 46], "src_bind": "dq.e{i}.face", **each},
              label(lx + lw - 14, ly + 21, 4, TAN, bind_text="dq.e{i}.value", align="right", **each),
              tap([lx, ly, lw, IR], "gear", None, payload="{i}", haptic="light", **each)]
    y = ly + IR * ROWS + 4
    party += [ui("line", [x, y, w, 20], need_bind=E1), label(x + w // 2, y + 118, 4, DIM, text="The attributes stay the same", align="center", need_bind="dq.e_same")]
    for i in range(11):  # (every value, should all of them change)
        cx, ry, at = x + i % 2 * (half + 48), y + 34 + i // 2 * 36, f"dq.e.v{i}"
        party += [label(cx, ry, 4, TAN, bind_text=at + ".name", need_bind=E1), label(cx + half - 52, ry, 4, WHITE, bind_text=at + ".was", align="right", need_bind=E1),
                  label(cx + half, ry, 4, GREEN, bind_text=at + ".up", align="right", need_bind=E1), label(cx + half, ry, 4, RED, bind_text=at + ".down", align="right", need_bind=E1)]
    party += [label(x + w // 2, y + 262, 4, colour, bind_text="dq.e_say", align="center", wrap_width=w, max_lines=2, need_bind=gate) for gate, colour in (("dq.e_good", GREEN), ("dq.e_calm", TAN))]
    bx, by, bw = x + (w - 360) // 2, y + 318, 360
    for gate, ink, look in (("dq.e_yes", WHITE, {}), ("dq.e_no", DIM, {"tint": "#70FFFFFF"})):
        party += [ui("frame", [bx, by, bw, 68], fill="slice", slice=[28, 28, 28, 28], need_bind=gate, **look), label(bx + bw // 2, by + 27, 4, ink, bind_text="dq.e_do", align="center", need_bind=gate),
                  tap([bx, by, bw, 68], "gear_do", gate, **({"haptic": "medium"} if ink == WHITE else {}))]
    party_scrolls = [{"id": "dq.gear", "rect": view, "count_bind": "dq.e_count", "row_h": IR, "show_bind": E1, "reset_bind": "dq.e_key", "bar": "#FFD9B98C", "bar_track": "#30FFFFFF", "bar_w": 6}]
    party += tabs("party")

    # The items' page: the kinds along the top, the chosen kind's list at the left, the chosen item at length at the right.
    def things(page, key, wait, kinds, most, tapped, empty, end, detail, sign=False):
        """A page of things: headings, a list, and the chosen one: `end` is what closes a line of the list, `detail` what stands under its name;
        `sign`: its picture is only a small sign, or None: `detail` draws its head too, and the list is narrower."""
        shown, any_ = f"dq.{page}_shown", f"dq.{key}_any"
        out = [*window([PX, PY, PW, PH]), label(W // 2, FOOT // 2, 4, DIM, text=wait, align="center", need_bind="!" + shown)]
        gap = (PW - 48 - sum(w + 44 for _, w in kinds)) // len(kinds)
        x = PX + 24
        for k, (name, w) in enumerate(kinds):  # (the pointer's place, then the word)
            left = x + gap // 2
            out += [ui("cursor", [left, PY + 22, 36, 36], src_rect=[0, 0, 0.25, 0.25], need_bind=f"dq.{key}_on{k}"),
                    label(left + 44, PY + 30, 4, WHITE, text=name, need_bind=f"dq.{key}_on{k}"),
                    label(left + 44, PY + 30, 4, TAN, text=name, need_bind=f"dq.{key}_off{k}"),
                    tap([x, PY, w + 44 + gap, 74], f"{tapped[0]}{k}", shown, haptic="light")]
            x += w + 44 + gap
        IR, IW = 66, 600 if sign is None else 640
        view = [PX + 24, PY + 90, IW, PH - 90 - 24]
        x, y = view[0], view[1]
        each = {"repeat": most, "repeat_bind": f"dq.{key}_count", "repeat_dy": IR, "scroll": f"dq.{page}", "need_bind": shown}
        out += [ui("line", [PX + 28, PY + 66, PW - 56, 20]), *empty,
                {"type": "rect", "rect": [x, y + 2, IW - 14, IR - 4], "bg": "#38D9B98C", "color": 0, "frame": 0, **each, "need_bind": f"dq.{key}{{i}}.on"},
                {"type": "image", "rect": [x + 10, y + 7, 52, 52] if sign is not None else [x + 10, y + 5, 56, 56], "src_bind": f"dq.{key}{{i}}.src", **each},
                label(x + 78, y + 23, 4, WHITE, bind_text=f"dq.{key}{{i}}.name", wrap_width=IW - 78 - 14 - (10 if sign else 130 if sign is not None else 72), max_lines=1, **each),
                *end(x, y, IW, each),
                tap([x, y, IW - 14, IR], tapped[1], None, payload="{i}", haptic="light", **each)]
        x, w = PX + 24 + IW + 32, PW - 24 - IW - 32 - 32
        size, up = (72, 100) if sign else (160, 0)
        out += [] if sign is None else [
                {"type": "image", "rect": [x + (w - size) // 2, y + 6, size, size], "src_bind": f"dq.{key}.src", "need_bind": any_},
                label(x + w // 2, y + 192 - up, 5, WHITE, bind_text=f"dq.{key}.name", align="center", wrap_width=w, max_lines=2, need_bind=any_),
                                label(x + w // 2, y + 268 - up, 4, TAN, bind_text=f"dq.{key}.where", align="center", wrap_width=w, max_lines=1, need_bind=any_),
                ui("line", [x, y + 298 - up, w, 20], need_bind=any_)]
        out += [*detail(x, y, w, any_), *tabs(page)]
        return out, [{"id": f"dq.{page}", "rect": view, "count_bind": f"dq.{key}_count", "row_h": IR, "show_bind": shown, "reset_bind": f"dq.{key}_kind",
                      "bar": "#FFD9B98C", "bar_track": "#30FFFFFF", "bar_w": 6}]

    def values(key, x, y, w, gate):
        """What a piece of gear adds."""
        value = {"repeat": 8, "repeat_bind": f"dq.{key}.values", "repeat_dy": 36, "need_bind": gate}
        return [label(x, y, 4, TAN, bind_text=f"dq.{key}.v{{i}}.name", **value), label(x + w, y, 4, WHITE, bind_text=f"dq.{key}.v{{i}}.value", align="right", **value)]

    def needs(x, y, w, gate):
        """What the chosen recipe takes: how many there are against how many it needs, red where there are too few."""
        each = {"repeat": 5, "repeat_bind": "dq.r.needs", "repeat_dy": 50}
        out = [{"type": "image", "rect": [x, y + 330, 44, 44], "src_bind": "dq.r.n{i}.src", **each, "need_bind": gate}]
        for state, name, count in (("ok", WHITE, WHITE), ("short", DIM, RED)):
            out += [label(x + 58, y + 342, 4, name, bind_text="dq.r.n{i}.name", wrap_width=w - 58 - 110, max_lines=1, **each, need_bind="dq.r.n{i}." + state),
                    label(x + w, y + 342, 4, count, bind_text="dq.r.n{i}.have", align="right", **each, need_bind="dq.r.n{i}." + state)]
        return out + values("r", x, y + 612, w, gate)

    def by_touch(x, y, w):
        """Under a usable item's description (never over four lines): the switch for using items by touch and, with it on, a line for
        what the game says and a button for each companion: large ones for up to four, two to a row for more."""
        out = []
        for on in (True, False):
            gate, colour = "dq.u_on" if on else "dq.u_off", WHITE if on else DIM
            out += [ui("line", [x, y + 442, w, 20], need_bind=gate),
                    label(x + 6, y + 482, 4, colour, text="Use items by touch", need_bind=gate), label(x + w - 66, y + 482, 4, colour, text="on" if on else "off", align="right", need_bind=gate),
                    ui("check", [x + w - 52, y + 468, 48, 48], need_bind=gate, **({} if on else {"tint": "#28FFFFFF"})),
                    tap([x, y + 458, w, 70], "touch_items", gate, haptic="light")]
        out += [label(x + w // 2, y + 538, 4, GREEN, bind_text="dq.u_say", align="center", need_bind="dq.u_good"),
                label(x + w // 2, y + 538, 4, TAN, bind_text="dq.u_say", align="center", need_bind="dq.u_calm")]
        for i in range(MEMBERS):
            at = f"dq.u{i}"
            for may, look in ((True, {}), (False, {"tint": "#70FFFFFF"})):
                ink = WHITE if may else DIM
                if i < 4:
                    r, gate = [x, y + 572 + i * 72, w, 68], at + (".w_yes" if may else ".w_no")
                    out += [ui("frame", r, fill="slice", slice=[28, 28, 28, 28], need_bind=gate, **look),
                            {"type": "image", "rect": [r[0] + 12, r[1] + 9, 50, 50], "src_bind": at + ".face", "need_bind": gate, **look},
                            label(r[0] + 74, r[1] + 24, 4, ink, bind_text=at + ".name", wrap_width=w - 238 - 74 - 8, max_lines=1, need_bind=gate)]
                    for name, up in (("hp", 14), ("mp", 38)):
                        out += [label(r[0] + w - 238, r[1] + up, 3, TAN if may else DIM, text=name.upper(), need_bind=gate), bar([r[0] + w - 202, r[1] + up + 1, 84, 13], name, f"{at}.{name}", need_bind=gate),
                                label(r[0] + w - 16, r[1] + up, 3, ink, bind_text=f"{at}.{name}_text", align="right", need_bind=gate)]
                    out.append(tap(r, "use", gate, payload=str(i), **({"haptic": "medium"} if may else {})))
                half = (w - 8) // 2
                r, gate = [x + i % 2 * (half + 8), y + 572 + i // 2 * 72, half, 68], at + (".p_yes" if may else ".p_no")
                out += [ui("frame", r, fill="slice", slice=[28, 28, 28, 28], need_bind=gate, **look),
                        {"type": "image", "rect": [r[0] + 10, r[1] + 11, 46, 46], "src_bind": at + ".face", "need_bind": gate, **look},
                        label(r[0] + 66, r[1] + 12, 4, ink, bind_text=at + ".name", wrap_width=half - 76, max_lines=1, need_bind=gate),
                        bar([r[0] + 66, r[1] + 43, half - 66 - 106, 13], "hp", at + ".hp", need_bind=gate),
                        label(r[0] + half - 12, r[1] + 42, 3, ink, bind_text=at + ".hp_text", align="right", need_bind=gate),
                        tap(r, "use", gate, payload=str(i), **({"haptic": "medium"} if may else {}))]
        return out

    items, item_scrolls = things(
        "items", "i", "Load a save to see the items", ITEM_KINDS, MAX_ITEMS, ("kind", "item"),
        [label(W // 2, FOOT // 2, 4, DIM, text="Nothing here yet", align="center", need_bind="dq.i_empty")],
        lambda x, y, w, each: [{"type": "image", "rect": [x + w - 14 - 120, y + 10, 46, 46], "src_bind": "dq.i{i}.face", **each},
                               label(x + w - 28, y + 23, 4, WHITE, bind_text="dq.i{i}.count", align="right", **each)],
        lambda x, y, w, gate: [label(x, y + 336, 4, WHITE, bind_text="dq.i.about", wrap_width=w, max_lines=7, need_bind=gate), *values("i", x, y + 564, w, gate), *by_touch(x, y, w)])
    recipes, recipe_scrolls = things(
        "recipes", "r", "Load a save to see the recipes", RECIPE_KINDS, MAX_RECIPES, ("craft_kind", "craft"),
        [label(W // 2, FOOT // 2 - 24, 4, TAN, bind_text="dq.r_nothing", align="center", need_bind="dq.r_empty"),
         label(W // 2, FOOT // 2 + 16, 4, DIM, bind_text="dq.r_how", align="center", need_bind="dq.r_empty")],
        lambda x, y, w, each: [{"type": "image", "rect": [x + w - 14 - 58, y + 10, 46, 46], "src_bind": "dq.r{i}.tick", **each}], needs)

    def quest(x, y, w, gate):
        """The game's words for how far it is, what it pays (as in the game's journal, once it is accepted), and who gave it."""
        its, pays = "dq.q.quest", {"repeat": 2, "repeat_bind": "dq.q.pays", "repeat_dy": 54, "need_bind": gate}
        bx, by, bw = x + (w - 296) // 2, y + 794, 296
        return [label(x, y + 232, 4, WHITE, bind_text="dq.q.about", wrap_width=w, max_lines=10, need_bind=gate),
                ui("line", [x, y + 562, w, 20], need_bind=its), label(x, y + 594, 4, TAN, text="Reward", need_bind=its),
                {"type": "image", "rect": [x, y + 624, 48, 48], "src_bind": "dq.q.n{i}.src", **pays},
                label(x + 62, y + 638, 4, WHITE, bind_text="dq.q.n{i}.name", wrap_width=w - 62 - 70, max_lines=1, **pays),
                label(x + w, y + 638, 4, WHITE, bind_text="dq.q.n{i}.count", align="right", **pays),
                label(x, y + 632, 4, WHITE, bind_text="dq.q.words", wrap_width=w, max_lines=2, need_bind=its),
                label(x, y + 632, 4, DIM, text="Shown once you accept it", need_bind="dq.q.unpaid"),
                label(x, y + 750, 4, TAN, text="Given in", need_bind=its),
                label(x + w, y + 750, 4, WHITE, bind_text="dq.q.area", align="right", wrap_width=w - 120, max_lines=1, need_bind=its),
                ui("frame", [bx, by, bw, 60], fill="slice", slice=[28, 28, 28, 28], need_bind="dq.q.map"),
                ui("village", [bx + 14, by + 11, 38, 38], need_bind="dq.q.map"), label(bx + 64, by + 20, 4, WHITE, text="Show on the map", need_bind="dq.q.map"),
                tap([bx - 20, by - 10, bw + 40, 80], "giver", "dq.q.map", haptic="light")]

    quests, quest_scrolls = things(
        "quests", "q", "Load a save to see the quests", QUEST_KINDS, MAX_QUESTS, ("quest_kind", "quest"),
        [label(W // 2, FOOT // 2 - 24, 4, TAN, bind_text="dq.q_nothing", align="center", need_bind="dq.q_empty"),
         label(W // 2, FOOT // 2 + 16, 4, DIM, bind_text="dq.q_how", align="center", need_bind="dq.q_empty")],
        lambda x, y, w, each: [], quest, sign=True)

    def monster(x, y, w, gate):
        """Its picture and name, its values, what each element does to it, what it leaves, where it lives, and the game's words about it."""
        side, third, has = 116, (w - 56) // 3, "dq.b.stats"
        out = [{"type": "image", "rect": [x, y + 2, 144, 144], "src_bind": "dq.b.src", "need_bind": gate}, label(x + 160, y + 12, 4, TAN, bind_text="dq.b.family", need_bind=gate),
               label(x + 160, y + 56, 5, WHITE, bind_text="dq.b.name", wrap_width=w - 160, max_lines=1, need_bind=gate),
               label(x + 160, y + 40, 5, WHITE, bind_text="dq.b.long", wrap_width=w - 160, max_lines=2, need_bind=gate), label(x + 160, y + 120, 4, TAN, bind_text="dq.b.times", need_bind=gate)]
        for i in range(8):
            left, row = x + i // 3 * (third + 28), y + 182 + i % 3 * 32
            out += [label(left, row, 4, TAN, bind_text=f"dq.b.v{i}.name", need_bind=has), label(left + third, row, 4, WHITE, bind_text=f"dq.b.v{i}.value", align="right", need_bind=has)]
        out += elements("dq.b.e", x, y + 298, w, 4, 34, 30, has)
        drop = {"repeat": 2, "repeat_bind": "dq.b.drops", "repeat_dy": 44, "need_bind": gate}
        return out + [ui("line", [x, y + at, w, 20], need_bind=gate) for at in (152, 274, 450, 556)] + [
            {"type": "image", "rect": [x, y + 470, 42, 42], "src_bind": "dq.b.n{i}.src", **drop},
            label(x + 58, y + 480, 4, WHITE, bind_text="dq.b.n{i}.name", wrap_width=w - 58 - 96, max_lines=1, **drop),
            label(x + w, y + 480, 4, TAN, bind_text="dq.b.n{i}.odds", align="right", **drop),
            label(x, y + 480, 4, DIM, text="Drops nothing", need_bind="dq.b.none"),
            label(x, y + 580, 4, TAN, text="Lives in", need_bind=gate), label(x + side, y + 580, 4, WHITE, bind_text="dq.b.lives", wrap_width=w - side, max_lines=3, need_bind=gate),
            label(x, y + 684, 4, WHITE, bind_text="dq.b.about", wrap_width=w, max_lines=6, need_bind=gate)]

    bestiary, bestiary_scrolls = things(
        "bestiary", "b", "Load a save to see the monsters", BOOK_ORDERS, MAX_MONSTERS, ("book_order", "monster"),
        [label(W // 2, FOOT // 2 - 24, 4, TAN, text="No monsters beaten yet", align="center", need_bind="dq.b_empty"),
         label(W // 2, FOOT // 2 + 16, 4, DIM, text="Each kind is listed once you have beaten one", align="center", need_bind="dq.b_empty")],
        lambda x, y, w, each: [label(x + w - 28, y + 23, 4, TAN, bind_text="dq.b{i}.count", align="right", **each)], monster, sign=None)
    battle = fight()
    markers = [{"group": "pin", "count": MAX_PINS, "x": "dq.pin{i}.x", "y": "dq.pin{i}.y", "icon_src_bind": "dq.pin{i}.src", "size": 44},
               {"group": "goal", "count": 1, "x": "dq.goal{i}.x", "y": "dq.goal{i}.y", "icon_src_bind": "dq.goal{i}.src", "size": 64},
               {"group": "sel", "count": 1, "x": "dq.sel{i}.x", "y": "dq.sel{i}.y", "icon_src_bind": "dq.sel{i}.src", "size": 160}]
    # (dq.icons: the module's Icons(); below zero, the default)
    flags = ["dq.icons", "dq.hide_collected", "dq.show_unvisited", "dq.show_enemy_hp", "dq.show_details", "dq.show_unbeaten", "dq.show_pep",
             "dq.black", "dq.touch_items", "dq.touch_party"]
    manifest = {
        "format": 1, "title_id": "01006C300E9F0000", "name": "DRAGON QUEST XI S map",  # (the runtime keeps the switches under this name)
        "min_runtime": 22,
        "requires_module": True, "module": {"abi": 1, "build_ids": ["1719AABFA5EAE42B"]},
        "load_plan": "guest/<build>/load-plan.json",
        "_note": "Reads the game; only what is done by touch (items, gear, the skill screen), all off until switched on, acts in it. The maps, windows, icons, font and item names are read at run time from the player's own game files; none "
                 "are shipped. GPL-3.0-or-later.",
        "canvas_w": W, "canvas_h": H, "background": NAVY, "font": "file:font.txt", "font_atlas": "module:font/{p}",
        "font_page_h": 1024, "nav": False,
        "flags": {f: -1 if f == "dq.icons" else 0 for f in flags}, "persist_flags": flags, "actions": actions,
        "map": {"style": {"background": NAVY},
                "areas": {"dq": {"min": [0, 0], "max": [1000, 1000], "image": "file:img/blank.png", "dynamic_markers": markers}}},
        "pages": [{"id": "map", "title": "map", "scrolls": scrolls, "widgets": widgets},
                  {"id": "party", "title": "party", "scrolls": party_scrolls, "widgets": party},
                  {"id": "items", "title": "items", "scrolls": item_scrolls, "widgets": items},
                  {"id": "recipes", "title": "recipes", "scrolls": recipe_scrolls, "widgets": recipes},
                  {"id": "quests", "title": "quests", "scrolls": quest_scrolls, "widgets": quests},
                  {"id": "bestiary", "title": "bestiary", "scrolls": bestiary_scrolls, "widgets": bestiary},
                  {"id": "battle", "title": "battle", "widgets": battle}],
        "page_binds": [{"point": f"dq.to_{key}", "equals": 1, "when_equal": {"page": key, "transition": "fade", "duration_ms": 120}}
                       for key, _ in [*PAGES, FIGHT]]}
    names = {}
    for page in manifest["pages"]:
        page["widgets"].insert(0, {"type": "rect", "rect": [0, 0, W, H], "bg": BLACK, "color": 0, "frame": 0, "need_bind": ON_BLACK})
        check_scrolls(page)
        sharpen(page["widgets"], names)
    files = {OUT: json.dumps(manifest, indent=1, ensure_ascii=False) + "\n",
             SIZES: "// Generated by tools/dragon-quest-xi-s/gen_manifest.py. The module's texts that a page shows at another size than 4 (numbers\n"
                    "// as '#'), and those sizes as bits.\n#pragma once\n#include <string_view>\nnamespace dq11 {\n"
                    "struct SizedName {\n    std::string_view name;\n    unsigned sizes;\n};\ninline constexpr SizedName kSizedNames[] = {\n"
                    + "".join(f'    {{"{name}", 0x{mask:X}}},\n' for name, mask in sorted(names.items())) + "};\n"
                    "/// The frames for the story's hint: the room for its words (it is 106 wider), their lines, whether it stands beside an open list.\n"
                    "struct GoalBox {\n    int room, lines;\n    bool beside;\n};\ninline constexpr GoalBox kGoalBoxes[] = {\n"
                    + "".join(f"    {{{room}, {lines}, {'true' if beside else 'false'}}},\n" for room, lines, beside in GOAL_BOXES) + "};\n} // namespace dq11\n"}
    if "--check" in sys.argv:
        sys.exit(", ".join(path.name for path, text in files.items() if not path.exists() or path.read_text(encoding="utf-8") != text) or 0)
    for path, text in files.items():
        path.write_text(text, encoding="utf-8", newline="\n")


main()
