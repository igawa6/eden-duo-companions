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
RED = "#FFE07A6A"  # too few
FAINT = "#5AFFFFFF"  # tint of a picture that is off
FOOT = 992  # the tabs are under this
MAP = [0, 0, W, FOOT]
PAGES = [("map", "Map"), ("party", "Party"), ("items", "Items"), ("recipes", "Recipes"), ("quests", "Quests")]
MAX_PINS = 96  # dq11_pickups.h kMaxPins
CARD_ROWS = 3  # dq11_pickups.h kCardRows
ITEM_KINDS = [("Items", 65), ("Equipment", 132), ("Materials", 113), ("Key Items", 120), ("Recipe Books", 165)]  # dq11_items.h ItemKind; the words' widths
MAX_ITEMS = 400  # the module's kItemLines
RECIPE_KINDS = [("Weapons", 108), ("Armour", 96), ("Accessories", 144), ("Mini Medals", 150)]  # the module's CraftKind; the words' widths
MAX_RECIPES = 260  # the module's kRecipeLines
QUEST_KINDS = [("Under way", 131), ("Available", 111), ("Finished", 103)]  # dq11_quests.h QuestList; the words' widths
MAX_QUESTS = 61  # dq11_pickups.inc kQuests and the story
MEMBERS = 8  # dq11_party.h kMembers
STATS = [[("Attack", 9), ("Defence", 10), ("Strength", 0), ("Resilience", 1), ("Agility", 2)],  # dq11_party.h Value
         [("Deftness", 3), ("Charm", 4), ("Magical Might", 5), ("Magical Mending", 6), ("Skill Points", None)]]
SLOTS = ["Right hand", "Left hand", "Head", "Body", "Accessory", "Accessory"]
MAX_AREAS = 128  # at least the areas and headings of dq11_browse.inc
# switch, name, the game's icon
KINDS = [("goal", "Story goal", "goal"), ("quest", "Quests", "quest"), ("service", "Shops and services", "weapon"), ("travel", "Camps and travel", "camp"), ("chest", "Chests", "chest"),
         ("sparkle", "Sparkly spots", "sparkle"), ("gather", "Gathering spots", "gather"), ("pot", "Pots and wardrobes", "pot"),
         ("book", "Bookshelves", "book")]


def label(x, y, scale, colour, **kw):
    return {"type": "label", "rect": [x, y, 0, 0], "text_scale": scale, "color": colour, **kw}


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


def button(rect, name, icon, action, lit, opened):
    """One of the map page's own buttons: an icon, bright while `lit`, and a word, white while its list is open."""
    x, y, w, h = rect
    return [ui("frame", rect, fill="slice", slice=[28, 28, 28, 28]),
            ui(icon, [x + 14, y + 11, h - 22, h - 22], need_bind=lit), ui(icon, [x + 14, y + 11, h - 22, h - 22], need_bind="!" + lit, tint="#90FFFFFF"),
            label(x + h + 2, y + h // 2 - 10, 4, WHITE, text=name, need_bind=opened), label(x + h + 2, y + h // 2 - 10, 4, TAN, text=name, need_bind="!" + opened),
            tap([x - 6, 0, w + 12, y + h + 8], action, haptic="light")]


def tabs(page):
    """The pages' names in one long window at the foot; the game's pointer stands before the open one, as in its menus."""
    out = [{"type": "rect", "rect": [0, FOOT, W, H - FOOT], "bg": BLACK, "color": 0, "frame": 0, "input_block": True},
           ui("frame", [20, FOOT + 6, W - 40, H - FOOT - 14], fill="slice", slice=[28, 28, 28, 28])]
    step = (W - 40) // max(len(PAGES), 5)
    left = W // 2 - step * len(PAGES) // 2
    for i, (key, name) in enumerate(PAGES):
        x, y, on = left + i * step, FOOT + 6 + (H - FOOT - 14) // 2, key == page
        if on:
            out.append(ui("cursor", [x + 14, y - 26, 52, 52], src_rect=[0, 0, 0.25, 0.25]))
        out.append(label(x + step // 2 + 12, y - 12, 5, WHITE if on else TAN, text=name, align="center"))
        if not on:
            out.append(tap([x, FOOT, step, H - FOOT], f"page_{key}", haptic="light"))
    return out


def main():
    actions = {"pin": {"kind": "module", "action": "pin", "argument": "$payload"},
               "close": {"kind": "module", "action": "close", "argument": 0},
               **{f"page_{key}": {"kind": "page", "page": key, "transition": "fade", "duration_ms": 120} for key, _ in PAGES},
               "filter": {"kind": "module", "action": "filter", "argument": 0},
               "maps": {"kind": "module", "action": "maps", "argument": 0},
               "area": {"kind": "module", "action": "area", "argument": "$payload"},
               "next": {"kind": "module", "action": "step", "argument": 1},
               "last": {"kind": "module", "action": "step", "argument": -1},
               "member": {"kind": "module", "action": "member", "argument": "$payload"},
               "item": {"kind": "module", "action": "item", "argument": "$payload"},
               **{f"kind{k}": {"kind": "module", "action": "kind", "argument": k} for k in range(len(ITEM_KINDS))},
               "craft": {"kind": "module", "action": "craft", "argument": "$payload"},
               **{f"craft_kind{k}": {"kind": "module", "action": "craft_kind", "argument": k} for k in range(len(RECIPE_KINDS))},
               "quest": {"kind": "module", "action": "quest", "argument": "$payload"},
               **{f"quest_kind{k}": {"kind": "module", "action": "quest_kind", "argument": k} for k in range(len(QUEST_KINDS))},
               "giver": {"kind": "module", "action": "giver", "argument": 0},  # (then the module's dq.to_map opens the map's page)
               "back": {"kind": "module", "action": "back", "argument": 0},
               "unvisited": {"kind": "flag", "flag": "dq.show_unvisited"}}
    widgets = [{"type": "map", "id": "dq_map", "rect": MAP, "area": "dq", "area_label": False, "bg": BLACK,
                "pan_zoom": True, "min_zoom": 1, "max_zoom": 6, "image_bind": "map.src",
                "marker_x_bind": "map.me_x", "marker_y_bind": "map.me_y", "marker_src": "module:ui/hero",
                "marker_size": [120, 120], "marker_rotate_bind": "map.me_dir",
                "on_marker_tap": "pin", "marker_tap_groups": ["pin"], "marker_hit_px": 40},
               # the title the game's own map screen gives this map
               label(28, 28, 4, WHITE, bind_text="dq.title", outline=BLACK, outline_px=2, wrap_width=560, max_lines=2,
                     need_bind="!dq.card_top"),
               # the story's hint, in the game's words, at the foot of the map (dq.goal_on: switched on, and no card open)
               label(28, FOOT - 72, 4, TAN, bind_text="dq.goal", outline=BLACK, outline_px=2, wrap_width=900, max_lines=2,
                     need_bind="dq.goal_on")]
    # The map's own icons are off until asked for: "Filter" opens a short list with a switch per kind, a red tick (the game's) on
    # those that are on. A tap anywhere else closes the list.
    PW, ROW, HEAD = 520, 72, 74
    PX, PY, PH = W - 20 - PW, 88, HEAD + (len(KINDS) + 1) * ROW + 46
    OPEN = "dq.filter_open"
    panel = [tap(MAP, "filter", OPEN, input_block=True), *window([PX, PY, PW, PH], OPEN),
             {"type": "rect", "rect": [PX, PY, PW, PH], "bg": 0, "color": 0, "frame": 0, "need_bind": OPEN, "input_block": True},
             label(PX + PW // 2, PY + 28, 4, TAN, text="Filter", align="center", need_bind=OPEN),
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
    # Any area's map: "Places" opens the list of the places he has been to, in the game's order of kinds. While another
    # map is shown, its title has the way back (the hero's arrow) and the area's other floors under it.
    MW, MH, MR = 640, FOOT - 88 - 12, 60
    MX, MY, SHOW = W - 20 - MW, 88, "dq.maps_open"
    view = [MX + 28, MY + 78, MW - 56, MH - 78 - 118]
    scrolls = [{"id": "dq.maps", "rect": view, "count_bind": "dq.m_count", "row_h": MR, "show_bind": SHOW, "bar": "#FFD9B98C",
                "bar_track": "#30FFFFFF", "bar_w": 6}]
    each = {"repeat": MAX_AREAS, "repeat_bind": "dq.m_count", "repeat_dy": MR, "scroll": "dq.maps", "need_bind": SHOW}
    x, y = view[0], view[1]
    panel += [tap(MAP, "maps", SHOW, input_block=True), *window([MX, MY, MW, MH], SHOW),
              {"type": "rect", "rect": [MX, MY, MW, MH], "bg": 0, "color": 0, "frame": 0, "need_bind": SHOW, "input_block": True},
              label(MX + MW // 2, MY + 28, 4, TAN, text="Places", align="center", need_bind=SHOW),
              ui("line", [MX + 28, MY + 54, MW - 56, 20], need_bind=SHOW),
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
        label(W // 2, FOOT // 2 - 12, 4, DIM, text="Load a save to see the map", align="center", need_bind="dq.wait"),
        label(MAP[0] + MAP[2] // 2, 900, 3, "#FFFF8080", align="center", wrap_width=1000, max_lines=3, need_bind="module_error",
              bind_text="module_error_message")]
    widgets += [*button([W - 20 - 158 - 10 - 172, 16, 172, 60], "Places", "village", "maps", "dq.maps_lit", SHOW),
                *button([W - 20 - 158, 16, 158, 60], "Filter", "chest", "filter", "dq.lit", OPEN)]
    widgets += panel + tabs("map")  # over everything
    # The party's page: its members at the left with their gold under them, the chosen one at length at the right.
    P1 = "dq.party_shown"
    PX, PY, PW, PH = 20, 12, W - 40, FOOT - 12 - 4
    LX, LY, LW, LH = PX + 24, PY + 26, 440, 106
    line = {"repeat": MEMBERS, "repeat_bind": "dq.p_count", "repeat_dy": LH, "need_bind": P1}

    def bar(rect, name, value, **kw):
        return {"type": "bar", "rect": rect, "bind": value, "max_bind": value + "_max", "image": f"module:ui/{name}", "color": "#FF58B848" if name == "hp" else "#FF4888E0",
                "bg": "#90000000", "frame": 0, **kw}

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
    for s, name in enumerate(SLOTS):
        ry = y + 26 + s * 60
        party += [{"type": "image", "rect": [x, ry, 52, 52], "src_bind": f"dq.c.g{s}.src", "need_bind": P1},
                  label(x + 68, ry + 18, 4, WHITE, bind_text=f"dq.c.g{s}.name", wrap_width=w - 68 - 130, max_lines=1, need_bind=P1),
                  label(x + 68, ry + 18, 4, DIM, bind_text=f"dq.c.g{s}.none", need_bind=P1),
                  label(x + w, ry + 20, 3, DIM, text=name, align="right", need_bind=P1)]
    party += tabs("party")

    # The items' page: the kinds along the top, the chosen kind's list at the left, the chosen item at length at the right.
    def things(page, key, wait, kinds, most, tapped, empty, end, detail, sign=False):
        """A page of things: headings, a list, and the chosen one: `end` is what closes a line of the list, `detail` what stands under its name;
        `sign`: its picture is only a small sign."""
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
        IR, IW = 66, 640
        view = [PX + 24, PY + 90, IW, PH - 90 - 24]
        x, y = view[0], view[1]
        each = {"repeat": most, "repeat_bind": f"dq.{key}_count", "repeat_dy": IR, "scroll": f"dq.{page}", "need_bind": shown}
        out += [ui("line", [PX + 28, PY + 66, PW - 56, 20]), *empty,
                {"type": "rect", "rect": [x, y + 2, IW - 14, IR - 4], "bg": "#38D9B98C", "color": 0, "frame": 0, **each, "need_bind": f"dq.{key}{{i}}.on"},
                {"type": "image", "rect": [x + 10, y + 7, 52, 52], "src_bind": f"dq.{key}{{i}}.src", **each},
                label(x + 78, y + 23, 4, WHITE, bind_text=f"dq.{key}{{i}}.name", wrap_width=IW - 78 - 14 - (10 if sign else 130), max_lines=1, **each),
                *end(x, y, IW, each),
                tap([x, y, IW - 14, IR], tapped[1], None, payload="{i}", haptic="light", **each)]
        x, w = PX + 24 + IW + 32, PW - 24 - IW - 32 - 32
        size, up = (72, 100) if sign else (160, 0)
        out += [{"type": "image", "rect": [x + (w - size) // 2, y + 6, size, size], "src_bind": f"dq.{key}.src", "need_bind": any_},
                label(x + w // 2, y + 192 - up, 5, WHITE, bind_text=f"dq.{key}.name", align="center", wrap_width=w, max_lines=2, need_bind=any_),
                label(x + w // 2, y + 268 - up, 4, TAN, bind_text=f"dq.{key}.where", align="center", wrap_width=w, max_lines=1, need_bind=any_),
                ui("line", [x, y + 298 - up, w, 20], need_bind=any_), *detail(x, y, w, any_), *tabs(page)]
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

    items, item_scrolls = things(
        "items", "i", "Load a save to see the items", ITEM_KINDS, MAX_ITEMS, ("kind", "item"),
        [label(W // 2, FOOT // 2, 4, DIM, text="Nothing here yet", align="center", need_bind="dq.i_empty")],
        lambda x, y, w, each: [{"type": "image", "rect": [x + w - 14 - 120, y + 10, 46, 46], "src_bind": "dq.i{i}.face", **each},
                               label(x + w - 28, y + 23, 4, WHITE, bind_text="dq.i{i}.count", align="right", **each)],
        lambda x, y, w, gate: [label(x, y + 336, 4, WHITE, bind_text="dq.i.about", wrap_width=w, max_lines=7, need_bind=gate), *values("i", x, y + 564, w, gate)])
    recipes, recipe_scrolls = things(
        "recipes", "r", "Load a save to see the recipes", RECIPE_KINDS, MAX_RECIPES, ("craft_kind", "craft"),
        [label(W // 2, FOOT // 2 - 24, 4, TAN, bind_text="dq.r_nothing", align="center", need_bind="dq.r_empty"),
         label(W // 2, FOOT // 2 + 16, 4, DIM, bind_text="dq.r_how", align="center", need_bind="dq.r_empty")],
        lambda x, y, w, each: [{"type": "image", "rect": [x + w - 14 - 58, y + 10, 46, 46], "src_bind": "dq.r{i}.tick", **each}], needs)

    def quest(x, y, w, gate):
        """The game's words for how far it is, what it pays, and who gave it."""
        its, pays = "dq.q.quest", {"repeat": 2, "repeat_bind": "dq.q.pays", "repeat_dy": 54, "need_bind": gate}
        bx, by, bw = x + (w - 296) // 2, y + 794, 296
        return [label(x, y + 232, 4, WHITE, bind_text="dq.q.about", wrap_width=w, max_lines=10, need_bind=gate),
                ui("line", [x, y + 562, w, 20], need_bind=its), label(x, y + 594, 4, TAN, text="Reward", need_bind=its),
                {"type": "image", "rect": [x, y + 624, 48, 48], "src_bind": "dq.q.n{i}.src", **pays},
                label(x + 62, y + 638, 4, WHITE, bind_text="dq.q.n{i}.name", wrap_width=w - 62 - 70, max_lines=1, **pays),
                label(x + w, y + 638, 4, WHITE, bind_text="dq.q.n{i}.count", align="right", **pays),
                label(x, y + 632, 4, WHITE, bind_text="dq.q.words", wrap_width=w, max_lines=2, need_bind=its),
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
    markers = [{"group": "pin", "count": MAX_PINS, "x": "dq.pin{i}.x", "y": "dq.pin{i}.y", "icon_src_bind": "dq.pin{i}.src", "size": 44},
               {"group": "goal", "count": 1, "x": "dq.goal{i}.x", "y": "dq.goal{i}.y", "icon_src_bind": "dq.goal{i}.src", "size": 64},
               {"group": "sel", "count": 1, "x": "dq.sel{i}.x", "y": "dq.sel{i}.y", "icon_src_bind": "dq.sel{i}.src", "size": 160}]
    flags = [f"dq.show_{k}" for k, _, _ in KINDS] + ["dq.hide_collected", "dq.show_unvisited"]
    manifest = {
        "format": 1, "title_id": "01006C300E9F0000", "name": "DRAGON QUEST XI S map",  # (the runtime keeps the switches under this name)
        "min_runtime": 22,
        "requires_module": True, "module": {"abi": 1, "build_ids": ["1719AABFA5EAE42B"]},
        "_note": "Read-only. The maps, windows, icons, font and item names are read at run time from the player's own game files; none "
                 "are shipped. GPL-3.0-or-later.",
        "canvas_w": W, "canvas_h": H, "background": BLACK, "font": "file:font.txt", "font_atlas": "module:font/{p}",
        "font_page_h": 1024, "nav": False,
        "flags": {f: 0 for f in flags}, "persist_flags": flags, "actions": actions,
        "map": {"style": {"background": BLACK},
                "areas": {"dq": {"min": [0, 0], "max": [1000, 1000], "image": "file:img/blank.png", "dynamic_markers": markers}}},
        "pages": [{"id": "map", "title": "map", "scrolls": scrolls, "widgets": widgets},
                  {"id": "party", "title": "party", "widgets": party},
                  {"id": "items", "title": "items", "scrolls": item_scrolls, "widgets": items},
                  {"id": "recipes", "title": "recipes", "scrolls": recipe_scrolls, "widgets": recipes},
                  {"id": "quests", "title": "quests", "scrolls": quest_scrolls, "widgets": quests}],
        "page_binds": [{"point": "dq.to_map", "equals": 1, "when_equal": {"page": "map", "transition": "fade", "duration_ms": 120}}]}
    text = json.dumps(manifest, indent=1, ensure_ascii=False) + "\n"
    if "--check" in sys.argv:
        sys.exit(0 if OUT.read_text(encoding="utf-8") == text else "manifest.json differs from gen_manifest.py")
    OUT.write_text(text, encoding="utf-8", newline="\n")


main()
