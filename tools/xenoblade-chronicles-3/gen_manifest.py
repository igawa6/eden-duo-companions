#!/usr/bin/env python3
# SPDX-FileCopyrightText: Copyright 2026 arlomonroe
# SPDX-License-Identifier: GPL-3.0-or-later
"""Generate the Xenoblade Chronicles 3 companion (Ver. 2.2.0): map, party, quests, items and the
Collectopaedia.

DEV=1 adds a controller page (probe builds): taps press the emulated pad.
"""
import json
import os
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
OUT = ROOT / "packages/XenobladeChronicles3/dualscreen/manifest.json"
DEV = os.environ.get("DEV") == "1"

# Xenoblade 3's menu look, drawn with the game's own menu pictures: cream type on violet, orange
# headings, brown-red rows, a teal cursor, dark windows in a thin peach frame.
TEXT = "#FFFEFAE8"
SUB = "#FFE4D9F2"
DIM = "#FF9A8FBE"
ORANGE = "#FFFF5D32"
PEACH = "#FFFFCCC5"
GOLD = TEXT
RULE = "#66FFCCC5"
SHADOW = "#C01A0A30"
CLEAR = "#00000000"
HP = "#FF5CE0C8"
HP_BG = "#C0150A3A"
# The quest menu's teal: quest names, ticks.
TEAL = "#FF8EFAEA"
# An icon's tint: the menu draws its white sheets in peach on a row, lighter under the cursor.
ICON = "#FFFFDCCB"
ICON_OFF = "#8CFFDCCB"
SCROLL_BAR = "#D0FF8A5C"
SCROLL_TRACK = "#30FFFFFF"

# Item categories in the module's order (xc3_progress.h ItemCategory).
ITEM_TABS = ["Collectibles", "Accessories", "Key Items", "Cylinders", "Gems"]
# Quest tabs in the module's order (010074F013262000.cpp QuestTab).
QUEST_TABS = ["All", "Story", "Hero", "Side", "Completed", "Cards"]
# The module's row limits (MaxQuestRows, MaxItemRows, MaxCardRows, MaxConditions); quest rewards
# have up to four items, cards up to ten collectibles.
MAX_QUESTS = 300
MAX_ITEMS = 400
MAX_CARDS = 40
MAX_CONDITIONS = 4
MAX_REWARDS = 4
MAX_CARD_ITEMS = 10

# The region map floors as the module lays them out (xc3-map-tool <romfs>): name, the area's min x / y
# and max x / y (y = -z), the tile level of its picture, and the base level's tile columns / rows.
FLOORS = [
    ("ma01a_01", -1785, -2742, 519, 1610, 1, 18, 33),
    ("ma01a_02", -1596, -202, 68, 1590, 0, 13, 14),
    ("ma01a_03", -1645, -1389, -877, -1005, 0, 6, 3),
    ("ma04a_01", -1350, -2696, 1466, 1400, 1, 21, 32),
    ("ma04a_02", -1211, 373, -699, 885, 0, 4, 4),
    ("ma04a_03", 160, -488.022, 672, 23.977997, 0, 4, 4),
    ("ma07a_01", -1512.5, -725.61865, 2327.5, 1322.3813, 1, 29, 15),
    ("ma07a_02", 71, 18.22467, 327, 274.22467, 0, 2, 2),
    ("ma07a_03", 796, -51.940247, 1948, 972.05975, 0, 9, 8),
    ("ma09a_01", -1550.5, -2577.713, 1521.5, 1006.2871, 1, 24, 28),
    ("ma09a_02", -270, -1135.1643, 370, -367.1643, 0, 5, 6),
    ("ma09a_03", -270, -1202.4043, 370, -306.40424, 0, 5, 7),
    ("ma09a_04", -586, -1202.4043, 694, -306.40424, 0, 10, 7),
    ("ma09a_05", -586, -1202.4043, 694, -306.40424, 0, 10, 7),
    ("ma09a_06", -158, -1089.456, 226, -705.4561, 0, 3, 3),
    ("ma09a_07", 92.5, -745.2659, 604.5, -361.26593, 0, 4, 3),
    ("ma11a_01", -2962, 317.45557, 110, 5437.4556, 2, 54, 91),
    ("ma11a_02", -1501, 4901.4233, -1245, 5157.4233, 0, 2, 2),
    ("ma14a_01", -96, -201, 288, 55, 0, 3, 2),
    ("ma15a_01", -262.5, -260, 633.5, 380, 0, 7, 5),
    ("ma17a_01", -840, -1116, 824, 420, 0, 13, 12),
    ("ma21a_01", -262.5, -260, 633.5, 380, 0, 7, 5),
    ("ma22a_01", -565.5, -343.95483, 586.5, 424.04517, 0, 9, 6),
]
BASE_TILE_UNITS = 128
# On-screen size (px) of a detail chunk above which its full-resolution picture replaces the floor
# picture's, per tile level: the floor picture shows a level-1 chunk at about 170 px, level 2 at 115.
DETAIL_THRESHOLD = {1: 220, 2: 160}


def w(**kv):
    return kv


def text(kind, rect, scale, color=TEXT, shadow=True, **kv):
    out = w(type=kind, rect=rect, text_scale=scale, color=color, **kv)
    if shadow:
        # One pixel: a 3 px rim on a 15-20 px cap turns the game font into a soft blob.
        out.update(outline=SHADOW, outline_px=1)
    return out


def only_when(bind, value):
    """Visibility keys: shown only while `bind` equals `value`."""
    return dict(hide_bind=bind, keep_min=value, keep_max=value)


def ui(name):
    """One of the game's menu pictures (/menu/image/<name>.wilay), its pieces put together."""
    return "module:xc3:ui/" + name


def cell(sheet, cw, ch, n):
    """The n-th cell of one of the game's icon sheets."""
    return "module:xc3:cell/%s/%dx%d/%d" % (sheet, cw, ch, n)


def grad(top, bottom, across=False):
    return "module:xc3:grad/%s/%s%s" % (top, bottom, "/h" if across else "")


def img(rect, src, **kv):
    return w(type="image", rect=rect, src=src, **kv)


def sliced(rect, name, cut, **kv):
    """A game frame stretched to `rect`: its corners keep their size, `cut` = left, top, right,
    bottom in the picture's pixels."""
    return w(type="image", rect=rect, src=ui(name), fill="slice", slice=cut, **kv)


def grow(rect, by):
    return [rect[0] - by, rect[1] - by, rect[2] + 2 * by, rect[3] + 2 * by]


def body_at(size, lo, hi, x, y, side):
    """The rect that puts a `size` px square picture's drawn part (lo..hi) on a `side` px square at
    x, y: the game's boxes carry a glow around what they frame."""
    k = side / (hi - lo)
    return [round(x - lo * k), round(y - lo * k), round(size * k), round(size * k)]


def row_box(rect, **kv):
    """A list row: the menu's brown-red box."""
    return sliced(rect, "common_menu_under_close", [8, 8, 8, 8], **kv)


def cursor(rect, **kv):
    """The menu's teal cursor over a row or a button; its glow reaches 8 px past the rect."""
    cut = min(38, (rect[3] + 16) // 2 - 1)
    return sliced(grow(rect, 8), "common_square_on_64", [40, cut, 40, cut], **kv)


def window(rect, **kv):
    """A detail window: the menu's dark fill in its thin frame, the frame line on the rect's edge."""
    return [w(type="rect", rect=rect, bg="#E6100840", color=CLEAR, frame=0, **kv),
            sliced(grow(rect, 27), "common_window_p", [88, 88, 88, 88], **kv),
            sliced(grow(rect, 22), "common_window_p2", [88, 88, 88, 88], **kv)]


def list_panel(rect, **kv):
    """The dark panel a list sits on."""
    return w(type="rect", rect=rect, bg="#A6070324", color=CLEAR, frame=0, **kv)


def rule(x, y, width, **kv):
    """The menu's hairline with a dot on each end."""
    return sliced([x, y, width, 8], "common_line", [16, 0, 16, 0], **kv)


def heading(x, y, width, label, **kv):
    """A section's name over its hairline, like the Characters screen's."""
    return [text("label", [x, y, 0, 0], 4, PEACH, text=label, **kv), rule(x - 8, y + 38, width + 8, **kv)]


def pill(rect, label, action, scale=4, color=TEXT, **kv):
    """A button: the menu's glowing orange pill, its body on `rect` (45 px or taller)."""
    x, y, ww, h = rect
    return [sliced([x - 12, y - 15, ww + 24, h + 31], "common_frame_q", [48, 38, 48, 38], **kv),
            text("button", rect, scale, color, text=label, align="center", bg=CLEAR, border=0,
                 on_tap=action, **kv)]


def toggle(rect, label, action, flag, on_label=None, need=None, scale=4):
    """A pill that is under the teal cursor while `flag` is 1."""
    gate = dict(need_bind=need) if need else {}
    return (pill(rect, label, action, scale, **gate, **only_when(flag, 0)) +
            [cursor(rect, **only_when(flag, 1)),
             text("button", rect, scale, TEXT, text=on_label or label, align="center", bg=CLEAR,
                  border=0, on_tap=action, **only_when(flag, 1))])


def backdrop():
    """The menu's violet backdrop with its network of lines in two corners."""
    return [
        img([0, 0, 1240, 1080], ui("mnu102_bg_img03s"), src_rect=[0.355, 0.0, 1.0, 1.0]),
        img([0, 0, 1240, 1080], grad("80050228", "00050228")),
        img([700, 96, 540, 405], ui("mnu102_fractal"), tint="#B0FFFFFF"),
        img([-60, 700, 540, 405], ui("mnu102_fractal"), tint="#90FFFFFF", flip_x=True, flip_y=True),
    ]


def item_icon(x, y, side, icon, glow, selected=None, **kv):
    """An item's icon in the menu's little box, a rare or legendary item's glow along its foot.
    `icon` and `glow` are point names; `selected` = (bind, value) turns the box teal there."""
    box = [x, y, side, side]
    pad = side // 8
    out = [img(box, ui("common_item_under_r"), **kv)]
    if selected:
        out.append(img(box, ui("common_item_under_g"), **kv, **only_when(*selected)))
    out += [
        w(type="image", rect=[x + 2, y + side // 2, side - 4, side // 2 - 2], src_bind=glow, src_hold=False, **kv),
        w(type="image", rect=[x + pad, y + pad, side - 2 * pad, side - 2 * pad], src_bind=icon,
          src_hold=False, tint=ICON, **kv),
    ]
    return out


TABS = (("main", 20, 100, "Map"), ("party", 122, 126, "Party"), ("quests", 250, 150, "Quests"),
        ("items", 402, 124, "Items"))
SAVE_RECT = [1104, 28, 112, 50]


def top_bar(active, over_map=False):
    """The page names along the top, the open one on the menu's title strip; gold and Save."""
    out = [img([0, 0, 1240, 190], grad("F8050228", "00050228"))] if over_map else []
    for tab, x, width, label in TABS:
        on = tab == active
        if on:
            out.append(img([x - 14, 24, width + 70, 60], ui("mnu101_under")))
        out.append(text("button", [x, 18, width, 76], 5, TEXT if on else SUB, text=label, align="center",
                        bg=CLEAR, border=0, on_tap="go_" + tab))
    out += [
        rule(16, 96, 1208),
        img([862, 36, 40, 40], cell("icon_money", 40, 40, 0), need_bind="xc3.ctx"),
        text("value", [1046, 32, 0, 0], 5, bind="xc3.gold", group=True, align="right", need_bind="xc3.ctx"),
        text("label", [1052, 46, 0, 0], 3, TEXT, text="G", need_bind="xc3.ctx"),
        rule(856, 78, 224, need_bind="xc3.ctx"),
        text("label", [1210, 44, 0, 0], 3, SUB, text="No save yet", align="right",
             hide_bind="xc3.ctx", keep_max=0),
        # The game's autosave (slot 0); dimmed while the game would refuse it or one is under way.
        *pill(SAVE_RECT, "Save", "quick_save", need_bind="xc3.save.can"),
        sliced([SAVE_RECT[0] - 12, SAVE_RECT[1] - 15, SAVE_RECT[2] + 24, SAVE_RECT[3] + 31], "common_frame_q",
               [48, 38, 48, 38], tint="#60FFFFFF", need_bind="xc3.ctx", hide_bind="xc3.save.can", keep_max=0),
        text("label", [SAVE_RECT[0] + SAVE_RECT[2] // 2, SAVE_RECT[1] + 12, 0, 0], 4, DIM, shadow=False, text="Save",
             align="center", need_bind="xc3.ctx", hide_bind="xc3.save.can", keep_max=0),
    ]
    return out


def status_bar():
    return [
        text("label", [1212, 1048, 0, 0], 3, DIM, text="Module OK", align="right", need_bind="module_ready"),
        text("label", [1040, 1048, 0, 0], 3, DIM, text="Game link", align="right", need_bind="xc3.helper.ready"),
        text("label", [900, 1048, 0, 0], 3, PEACH, bind_text="xc3.notice", align="right",
             need_bind="xc3.notice.on"),
        text("label", [1212, 1048, 0, 0], 3, "#FFFF8A80", bind_text="module_error_message", align="right",
             hide_bind="module_ready", hide_eq=1),
    ]


def dev_corner():
    if not DEV:
        return []
    return [w(type="button", rect=[1180, 0, 60, 20], text="", bg="#30FFFFFF", border=0, on_tap="go_pad")]


PAD = [("ZL", 40, 130), ("L", 240, 130), ("Minus", 440, 130), ("Plus", 640, 130), ("R", 840, 130),
       ("ZR", 1040, 130), ("DUp", 240, 330), ("DLeft", 40, 480), ("DRight", 440, 480), ("DDown", 240, 630),
       ("X", 840, 330), ("Y", 640, 480), ("A", 1040, 480), ("B", 840, 630),
       ("LY-", 40, 830), ("LY+", 240, 830), ("LX-", 440, 830), ("LX+", 640, 830), ("RX-", 840, 830),
       ("RX+", 1040, 830), ("L3", 40, 960), ("R3", 240, 960), ("RY+", 640, 960), ("RY-", 840, 960)]

def pad_page():
    out = [text("label", [40, 40, 0, 0], 5, TEXT, text="Controller (dev)"),
           text("button", [1000, 20, 200, 80], 4, TEXT, shadow=False, text="Back", align="center", bg="#FF2A1466",
                border=2, on_tap="go_main"),
           text("button", [440, 20, 180, 80], 4, TEXT, shadow=False, text="Ping", align="center", bg="#FF2A1466",
                border=2, on_tap="helper_ping"),
           text("label", [640, 30, 0, 0], 3, SUB, bind_text="xc3.helper.last"),
           text("value", [640, 64, 0, 0], 3, SUB, bind="xc3.helper.oks"),
           text("value", [760, 64, 0, 0], 3, DIM, bind="xc3.helper.beat")]
    for b, x, y in PAD:
        out.append(text("button", [x, y, 180, 110], 5, TEXT, shadow=False, text=b, align="center", bg="#FF2A1466",
                        border=2, on_tap="pad_" + b))
    return {"id": "pad", "widgets": out}


def map_overlays():
    """Per floor, gated on xc3.fl.<floor>: the fogged floor picture (every floor has fog, so its
    area picture is blank), then its full-resolution detail chunks, each one floor-picture tile."""
    out = []
    for name, x0, y0, x1, y1, level, cols, rows in FLOORS:
        gate = "xc3.fl." + name
        out.append(dict(src_bind="xc3.base", x0=x0, y0=y0, x1=x1, y1=y1, show_bind=gate))
        if not level:
            continue
        n = 1 << level
        side = n * BASE_TILE_UNITS
        top = y1  # the tile grid starts at the world minimum z, the area's maximum y
        for cz in range((rows + n - 1) // n):
            for cx in range((cols + n - 1) // n):
                left = x0 + cx * side
                out.append(dict(src="module:xc3:blank", src_detail_bind="xc3.hd.%s.%d_%d" % (name, cx, cz),
                                detail_threshold=DETAIL_THRESHOLD[level], x0=left, x1=left + side,
                                y0=top - (cz + 1) * side, y1=top - cz * side, show_bind=gate))
    return out


# Map chips in MapFilter order: the point suffix, the label, the chip width. They sit behind a
# Filters button (flag xc3.filters, 0 until tapped) so the map starts clear. The chips from
# FILTER_WRAP on take a second row, clear of the buttons down the right.
MAP_FILTERS = [("secret", "Secrets", 132), ("landmark", "Landmarks", 164),
               ("colony", "Colonies", 148), ("location", "Locations", 156), ("quest", "Quests", 124),
               ("container", "Containers", 176), ("ether", "Ether Channels", 224),
               ("traversal", "Traversal", 156), ("other", "Other", 112)]
FILTER_WRAP = 6
FILTER_FLAG = "@flag:xc3.filters"


def map_filters():
    """A Filters button, and the chips while it is open. An on chip is under the teal cursor, an
    off chip is a plain pill."""
    out = toggle([28, 120, 148, 50], "Filters", "map_filters", FILTER_FLAG)
    x = 196
    for arg, (point, label, width) in enumerate(MAP_FILTERS):
        if arg == FILTER_WRAP:
            x = 196
        rect = [x, 120 if arg < FILTER_WRAP else 184, width, 50]
        action = "map_filter_%d" % arg
        out += pill(rect, label, action, color=SUB, **only_when("xc3.chip." + point + ".off", 1))
        out += [cursor(rect, **only_when("xc3.chip." + point + ".on", 1)),
                text("button", rect, 4, TEXT, text=label, align="center", bg=CLEAR, border=0,
                     on_tap=action, **only_when("xc3.chip." + point + ".on", 1))]
        x += width + 14
    return out


def filter_derived():
    """Each chip is shown only while Filters is open, in its on or off colour."""
    out = []
    for point, _, _ in MAP_FILTERS:
        bit = "xc3.filt." + point
        out.append({"name": "xc3.chip." + point + ".on",
                    "expr": FILTER_FLAG + " && " + bit})
        out.append({"name": "xc3.chip." + point + ".off",
                    "expr": FILTER_FLAG + " && !" + bit})
    return out


MARK_RECT = [1030, 190, 182, 54]
TRAVEL_RECT = [1030, 262, 182, 54]
WORLD_RECT = [1030, 334, 182, 54]
FLOORS_RECT = [1030, 406, 182, 54]
CENTER_RECT = [1030, 962, 182, 54]
# The skip travel list: the module's row limit (MaxTravelRows) and the panel's place, over the
# buttons.
MAX_TRAVEL = 80
TV_X, TV_W, TV_TOP, TV_ROW, TV_BOTTOM = 756, 448, 262, 60, 862
TV_PANEL = [744, 180, 472, 780]  # over the buttons column: ten rows, like the game's own list
# Rows on screen at once. The module publishes xc3.tv.fit / xc3.fv.fit from this same count
# (PanelRows in 010074F013262000.cpp).
TV_VISIBLE = (TV_BOTTOM - TV_TOP) // TV_ROW
assert TV_VISIBLE == 10
TV_HEAD = TV_PANEL[1] + 12
MAX_FLOORS = 40
WORLD_W, WORLD_H = 1200, 720  # the game's world picture; the "world" area is its pixels, y up


def side_panel(on, title, close):
    """A list window over the map. The frame around the rows takes the touch, so the map under
    the title and the button neither pans nor zooms. The rows themselves are not blocked: a
    block there swallows the drag, and the list cannot scroll."""
    head_h = TV_TOP - TV_PANEL[1]
    foot_h = (TV_PANEL[1] + TV_PANEL[3]) - TV_BOTTOM
    frame = dict(bg=CLEAR, color=CLEAR, frame=0, input_block=True, need_bind=on)
    return [
        w(type="rect", rect=[TV_PANEL[0], TV_PANEL[1], TV_PANEL[2], head_h], **frame),
        w(type="rect", rect=[TV_PANEL[0], TV_BOTTOM, TV_PANEL[2], foot_h], **frame),
        *window(TV_PANEL, need_bind=on),
        text("label", [TV_X + 8, TV_HEAD + 10, 0, 0], 4, PEACH, text=title, need_bind=on),
        *pill([TV_X + TV_W - 128, TV_HEAD + 2, 120, 46], "Close", close, need_bind=on),
        rule(TV_X - 4, TV_HEAD + 58, TV_W + 8, need_bind=on),
    ]


def list_fit_block(point):
    """Covers the rows only while they all fit. A longer list drops it, so a drag scrolls."""
    return w(type="rect", rect=[TV_PANEL[0], TV_TOP, TV_PANEL[2], TV_BOTTOM - TV_TOP], bg=CLEAR,
             color=CLEAR, frame=0, input_block=True, need_bind=point + ".fit")


def travel_panel():
    """The region's discovered travel points, like the area map's own list. A tap picks one;
    Travel here then asks the game to skip travel there."""
    on = "xc3.tv.on"
    rep = dict(repeat=MAX_TRAVEL, repeat_bind="xc3.tv.count", repeat_dy=TV_ROW, scroll="tv_list")
    row = [TV_X, TV_TOP, TV_W, TV_ROW - 8]
    go = [TV_X + 60, TV_BOTTOM + 20, TV_W - 120, 50]
    return side_panel(on, "Skip Travel", "travel_open") + [
        list_fit_block("xc3.tv"),
        row_box(row, **rep),
        cursor(row, **rep, **only_when("xc3.tv.sel", "{i}")),
        text("label", [TV_X + 16, TV_TOP + 12, 0, 0], 4, bind_text="xc3.tv.{i}.name", wrap_width=290,
             max_lines=1, fit_text=True, text_min_scale=3, **rep),
        text("label", [TV_X + TV_W - 14, TV_TOP + 16, 0, 0], 3, PEACH, bind_text="xc3.tv.{i}.kind",
             align="right", **rep),
        w(type="button", rect=row, text="", bg=CLEAR, border=0, on_tap="travel_pick", payload="{i}", **rep),
        *pill(go, "Travel here", "travel_go", need_bind="xc3.tv.go"),
        text("label", [TV_X + TV_W // 2, go[1] + 12, 0, 0], 4, DIM, text="Can't travel right now",
             align="center", need_bind="xc3.tv.wait"),
        text("label", [TV_X + TV_W // 2, go[1] + 12, 0, 0], 4, DIM, text="Pick a place", align="center",
             need_bind=on, **only_when("xc3.tv.sel", -1)),
    ]


def floors_panel():
    """Maps: the discovered floors of the region shown, like the list beside the game's world
    map. A tap shows that floor's map; the player's own floor says so."""
    on = "xc3.fv.on"
    rep = dict(repeat=MAX_FLOORS, repeat_bind="xc3.fv.count", repeat_dy=TV_ROW, scroll="fv_list")
    row = [TV_X, TV_TOP, TV_W, TV_ROW - 8]
    return side_panel(on, "Maps", "floors_open") + [
        list_fit_block("xc3.fv"),
        row_box(row, **rep),
        cursor(row, **rep, **only_when("xc3.fv.sel", "{i}")),
        text("label", [TV_X + 16, TV_TOP + 12, 0, 0], 4, bind_text="xc3.fv.{i}.name", wrap_width=270,
             max_lines=1, fit_text=True, text_min_scale=3, **rep),
        text("label", [TV_X + TV_W - 14, TV_TOP + 16, 0, 0], 3, TEAL, text="You are here",
             align="right", need_bind="xc3.fv.{i}.here", **rep),
        w(type="button", rect=row, text="", bg=CLEAR, border=0, on_tap="floor_pick", payload="{i}", **rep),
    ]


def panel_scroll(name, point):
    # Wider than the rows by the cursor's glow.
    return {"id": name, "rect": [TV_X - 10, TV_TOP, TV_W + 20, TV_BOTTOM - TV_TOP],
            "count_bind": point + ".count", "row_h": TV_ROW, "bar": SCROLL_BAR,
            "bar_track": SCROLL_TRACK, "bar_w": 6, "show_bind": point + ".on",
            "reset_bind": point + ".on"}


MAP_SCROLLS = [panel_scroll("tv_list", "xc3.tv"), panel_scroll("fv_list", "xc3.fv")]


def map_page():
    groups = {point: {"show_bind": "xc3.filt." + point} for point, _, _ in MAP_FILTERS}
    groups["goal"] = groups["tracked"] = {"show_bind": "xc3.filt.quest"}
    # Taps reach the module only while Marker is armed; the map stays view-only otherwise.
    # Then a tap on the marker itself removes it.
    shared = dict(rect=[0, 0, 1240, 1080], area="ma01a_01", area_bind="xc3.area", area_label=False,
                  pan_zoom=True, bg=CLEAR, color=TEXT, groups=groups, overlays=map_overlays(),
                  on_map_tap="mark_tap", tap_enabled_bind="xc3.mark.armed",
                  on_marker_tap="mark_remove", marker_tap_groups=["user"], marker_hit_px=56)
    body = [
        img([0, 0, 1240, 1080], "module:xc3:mapbg"),
        # The player's floor: follows the player.
        w(type="map", id="xc3_map", min_zoom=0.25, max_zoom=8.0, view_idle_ms=4000,
          marker_x_bind="xc3.px", marker_y_bind="xc3.py", follow_window=600.0,
          marker_src="module:xc3:arrow", marker_size=[128, 128], marker_anchor=[0.5, 0.5],
          marker_rotate_bind="xc3.heading", need_bind="xc3.fv.home", **shared),
        # Another floor: the whole floor, no player.
        w(type="map", id="xc3_view", min_zoom=1.0, max_zoom=16.0, need_bind="xc3.fv.away", **shared),
        # The world map: the game's world picture; a tap on a discovered region opens its map.
        w(type="map", id="xc3_world", rect=[0, 0, 1240, 1080], area="world", area_label=False,
          pan_zoom=True, min_zoom=1.0, max_zoom=4.0, bg=CLEAR, color=TEXT,
          overlays=[dict(src_bind="xc3.wm.base", x0=0, y0=-WORLD_H, x1=WORLD_W, y1=0)],
          on_map_tap="world_tap", need_bind="xc3.wm.on"),
    ]
    center = lambda action, need, view: pill(CENTER_RECT, "Center", action, need_bind=need,
                                             hide_bind="view_custom:" + view, hide_eq=0)
    tail = [
        # The area's name on the menu's title strip.
        img([0, 980, 1240, 100], grad("00050228", "E6050228")),
        img([0, 1000, 700, 60], ui("mnu101_under")),
        text("label", [40, 1010, 0, 0], 5, TEXT, bind_text="xc3.area_title", need_bind="xc3.map_on"),
        text("label", [40, 1014, 0, 0], 4, SUB, text="Locating player...", hide_bind="xc3.map_on", keep_max=0),
        # Marker: armed by a tap, then the next tap on the map moves this floor's marker there
        # (the game keeps one per floor), or removes it when the tap is on the marker.
        *pill(MARK_RECT, "Marker", "mark_arm", need_bind="xc3.mark.can", **only_when("xc3.mark.armed", 0)),
        cursor(MARK_RECT, **only_when("xc3.mark.armed", 1)),
        text("button", MARK_RECT, 4, TEXT, text="Tap the map", align="center", bg=CLEAR, border=0,
             on_tap="mark_arm", **only_when("xc3.mark.armed", 1)),
        # Travel: opens the skip travel list for the region shown.
        *toggle(TRAVEL_RECT, "Travel", "travel_open", "xc3.tv.on", need="xc3.tv.can"),
        # World: the world map, to pick another region.
        *toggle(WORLD_RECT, "World", "world_open", "xc3.wm.on", need="xc3.wm.can"),
        text("label", [620, 196, 0, 0], 4, SUB, text="Tap a region to open its map", align="center",
             need_bind="xc3.wm.on"),
        # Maps: the region's other floors.
        *toggle(FLOORS_RECT, "Maps", "floors_open", "xc3.fv.on", need="xc3.fv.can"),
        cursor([28, 914, 232, 54], need_bind="xc3.fv.back"),
        text("button", [28, 914, 232, 54], 4, TEXT, text="My location", align="center", bg=CLEAR, border=0,
             on_tap="view_here", need_bind="xc3.fv.back"),
        *center("map_center", "xc3.fv.home", "xc3_map"),
        *center("view_center", "xc3.fv.away", "xc3_view"),
        *center("world_center", "xc3.wm.on", "xc3_world"),
    ]
    return {"id": "main", "widgets": body + top_bar("main", over_map=True) + map_filters() + tail +
            travel_panel() + floors_panel() + status_bar() + dev_corner(), "scrolls": MAP_SCROLLS}


PARTY_TOP, PARTY_ROW = 118, 134


def party_rows():
    """The six members, like the main menu's line-up: face, name, level, class mark and rank, HP.
    Hidden while one member's page is open. A tap opens it."""
    rows = []
    closed = dict(hide_bind="xc3.kit.on", keep_max=0)
    high = PARTY_ROW - 12
    for i in range(6):
        y = PARTY_TOP + i * PARTY_ROW
        on = "xc3.p%d.on" % i
        k = lambda f, i=i: "xc3.p%d.%s" % (i, f)
        g = dict(need_bind=on, **closed)
        klass = dict(need_bind=k("class.on"), **closed)
        rows += [
            row_box([24, y, 1192, high], **g),
            w(type="image", rect=[38, y + 8, 106, 106], src_bind=k("face"), src_hold=False, **g),
            w(type="rect", rect=[38, y + 8, 106, 106], bg=CLEAR, color="#A0FFCCC5", frame=2, **g),
            text("label", [170, y + 10, 0, 0], 7, bind_text=k("name"), **g),
            w(type="image", rect=[166, y + 66, 48, 48], src_bind=k("role_icon"), **g),
            text("label", [220, y + 78, 0, 0], 4, SUB, bind_text=k("class"), wrap_width=264, max_lines=1,
                 fit_text=True, text_min_scale=3, **klass),
            w(type="image", rect=[496, y + 21, 80, 80], src_bind=k("class.icon"), src_hold=False,
              tint="#FFFF9C78", **klass),
            text("label", [588, y + 20, 0, 0], 3, ORANGE, text="Rank", **klass),
            text("value", [590, y + 50, 0, 0], 6, bind=k("rank"), **klass),
            text("label", [700, y + 20, 0, 0], 3, ORANGE, text="Lv", **g),
            text("value", [702, y + 50, 0, 0], 6, bind=k("lv"), **g),
            text("label", [820, y + 20, 0, 0], 3, ORANGE, text="HP", **g),
            text("value", [1070, y + 12, 0, 0], 6, bind=k("hp"), align="right", **g),
            text("label", [1084, y + 22, 0, 0], 4, DIM, text="/", **g),
            text("value", [1196, y + 22, 0, 0], 4, SUB, bind=k("hp_max"), align="right", **g),
            w(type="bar", rect=[820, y + 84, 376, 12], bind=k("hp"), max_bind=k("hp_max"), color=HP, bg=HP_BG,
              frame=0, **g),
            w(type="button", rect=[24, y, 1192, high], text="", bg=CLEAR, border=0, on_tap="party_pick",
              payload=i, **g),
        ]
    return rows


def party_status():
    """Under the line-up, what the main menu's top line tells: the meal in effect and its time
    left, the Nopon coins and the ether cylinders."""
    y = PARTY_TOP + 6 * PARTY_ROW + 4
    on = dict(need_bind="xc3.status.on", hide_bind="xc3.kit.on", keep_max=0)
    meal = dict(need_bind="xc3.meal.on", hide_bind="xc3.kit.on", keep_max=0)
    return [
        list_panel([24, y, 1192, 96], **on),
        text("label", [44, y + 8, 0, 0], 3, ORANGE, text="Meal Effect", **on),
        text("label", [44, y + 34, 0, 0], 4, bind_text="xc3.meal.name", wrap_width=470, max_lines=1,
             fit_text=True, text_min_scale=3, **meal),
        text("label", [44, y + 66, 0, 0], 3, SUB, bind_text="xc3.meal.fx", wrap_width=470, max_lines=1,
             fit_text=True, text_min_scale=2, **meal),
        text("label", [44, y + 38, 0, 0], 4, DIM, text="None", need_bind="xc3.status.on",
             **only_when("xc3.meal.on", 0)),
        text("label", [540, y + 8, 0, 0], 3, ORANGE, text="Time Left", **meal),
        text("label", [540, y + 30, 0, 0], 5, bind_text="xc3.meal.time", **meal),
        w(type="bar", rect=[540, y + 72, 190, 8], bind="xc3.meal.left", max_bind="xc3.meal.lasts", color=TEAL,
          bg=HP_BG, frame=0, **meal),
        text("label", [800, y + 8, 0, 0], 3, ORANGE, text="Nopon Coins", **on),
        img([800, y + 38, 44, 44], cell("icon_money", 40, 40, 2), **on),
        text("value", [850, y + 38, 0, 0], 5, bind="xc3.coin.gold", **on),
        img([912, y + 38, 44, 44], cell("icon_money", 40, 40, 3), **on),
        text("value", [962, y + 38, 0, 0], 5, bind="xc3.coin.silver", **on),
        text("label", [1040, y + 8, 0, 0], 3, ORANGE, text="Ether Cylinders", **on),
        text("value", [1040, y + 38, 0, 0], 5, bind="xc3.cyl", **on),
        text("label", [1100, y + 46, 0, 0], 3, DIM, text="/ 99", **on),
    ]


# The member page's two columns, like the game's Characters screen: class, skills, gems and
# accessories on the left; arts and stats on the right, or what a tap puts in their place.
KIT_L, KIT_R, KIT_W = 48, 648, 544
SKILL_TOP, SKILL_STEP = 470, 74
GEM_TOP, GEM_ROW = 600, 60
SLOT_TOP, SLOT_ROW = 850, 60
SLOT_H = 52
ART_TOP, ART_ROW, ART_GROUP = 344, 66, 40
STAT_TOP, STAT_ROW = 892, 27
# The pickers and panels over the arts column; MAX_ACCESSORIES is the module's row limit
# (MaxAccessoryRows), MAX_CLASSES its MaxClassRows, MAX_FORM_SKILLS its MaxFormSkills, MAX_PICKS
# its MaxPickRows, MAX_TREE its MaxTreeRows.
MAX_ACCESSORIES = 300
MAX_CLASSES = 27
MAX_FORM_SKILLS = 16
MAX_PICKS = 40
MAX_TREE = 64
ACC_X, ACC_W, ACC_TOP, ACC_ROW = KIT_R, KIT_W, 286, 68
ACC_BOTTOM = 1014
SIDE = "xc3.side"
LOCK = ui("mnu142_lock")


def side(value, need="xc3.k.ready"):
    """Visibility of a piece of the right column: 0 the arts and stats, 1 the accessory picker,
    2 the gem picker, 3 a skill's or an art's words and what its slot can take, 4 the classes,
    5 the Ouroboros form, 6 its Soul Tree."""
    return dict(need_bind=need, **only_when(SIDE, value))


def kit_class():
    """Name, level and experience; the class mark in its box with the role, class name, rank
    and CP; the buttons for the class list and the Ouroboros form."""
    on, ready = "xc3.kit.on", "xc3.k.ready"
    box = [KIT_L + 4, 262, 132, 132]
    exp = "xc3.k.exp.on"
    return [
        *pill([44, 128, 124, 48], "Back", "kit_back", need_bind=on),
        text("label", [196, 122, 0, 0], 7, bind_text="xc3.k.name", need_bind=on),
        text("label", [444, 144, 0, 0], 4, ORANGE, text="Level", need_bind=on),
        text("value", [532, 126, 0, 0], 7, bind="xc3.k.lv", need_bind=on),
        text("label", [KIT_R, 126, 0, 0], 3, ORANGE, text="EXP to next level", need_bind=exp),
        text("value", [KIT_R + 82, 146, 0, 0], 4, bind="xc3.k.exp", align="right", need_bind=exp),
        text("label", [KIT_R + 92, 150, 0, 0], 3, DIM, text="/", need_bind=exp),
        text("value", [KIT_R + 110, 146, 0, 0], 4, SUB, bind="xc3.k.exp.need", need_bind=exp),
        w(type="bar", rect=[KIT_R, 178, 220, 6], bind="xc3.k.exp", max_bind="xc3.k.exp.need", color=TEAL,
          bg=HP_BG, frame=0, need_bind=exp),
        *toggle([904, 128, 140, 48], "Interlink", "interlink_open", "xc3.ou.on", need=ready),
        *toggle([1064, 128, 128, 48], "Classes", "classes_open", "xc3.cl.on", need=ready),
        *heading(KIT_L, 204, KIT_W, "Class", need_bind=ready),
        row_box(box, need_bind=ready),
        img(grow(box, 6), ui("mnu104_01_u_under~a"), tint="#C0FFFFFF", need_bind=ready),
        w(type="image", rect=grow(box, -10), src_bind="xc3.k.class.icon", src_hold=False, tint="#FFFFA07A",
          need_bind=ready),
        w(type="image", rect=[208, 262, 44, 44], src_bind="xc3.k.role.icon", src_hold=False, need_bind=ready),
        text("label", [258, 270, 0, 0], 4, SUB, bind_text="xc3.k.role", need_bind=ready),
        text("label", [208, 312, 0, 0], 6, bind_text="xc3.k.class", wrap_width=380, max_lines=1,
             fit_text=True, text_min_scale=4, need_bind=ready),
        text("label", [208, 368, 0, 0], 4, ORANGE, text="Rank", need_bind=ready),
        text("value", [288, 362, 0, 0], 5, bind="xc3.k.rank", need_bind=ready),
        text("label", [380, 368, 0, 0], 4, ORANGE, text="CP", need_bind=ready),
        text("value", [430, 362, 0, 0], 5, bind="xc3.k.cp", group=True, need_bind=ready),
        text("label", [208, 300, 0, 0], 4, SUB, text="Class isn't in memory yet",
             need_bind=on, hide_bind=ready, keep_max=0),
    ]


def kit_skills():
    """The class's four skills and the three master skills in the menu's skill boxes, a locked
    slot with its padlock and level. A tap shows what a skill does and, for a master skill slot,
    the skills it can take."""
    ready = "xc3.k.ready"
    out = heading(KIT_L, 418, KIT_W, "Skills", need_bind=ready)
    y = SKILL_TOP
    for i in range(7):
        x = KIT_L + i * SKILL_STEP + (20 if i >= 4 else 0)
        k = "xc3.k.s.%d" % i
        out += [
            img(body_at(88, 18, 70, x, y, 54), ui("mnu104skill_under"), need_bind=ready),
            cursor([x, y, 54, 54], need_bind=ready, **only_when("xc3.info.skill", i)),
            w(type="image", rect=[x + 3, y + 3, 48, 48], src_bind=k + ".icon", src_hold=False,
              need_bind=k + ".on"),
            img([x + 15, y + 4, 24, 24], LOCK, need_bind=k + ".lock"),
            text("label", [x + 27, y + 30, 0, 0], 2, PEACH, bind_text=k + ".lv", align="center",
                 need_bind=k + ".lock"),
            w(type="button", rect=[x - 6, y - 6, 66, 66], text="", bg=CLEAR, border=0, on_tap="skill_info",
              payload=i, need_bind=k + ".tap"),
        ]
    return out


def kit_arts():
    """The talent art in its big circle, then the arts in the menu's buttons: a diamond for an
    Agnian art, a circle for a Kevesi one; a locked slot with its padlock and level. A tap shows
    an art's line and the arts its slot can take. Shown while nothing else has the column."""
    shown = side(0)
    x, y = KIT_R + 8, ART_TOP
    out = []
    # The class arts, then the master arts; a slot without an art is a faded button.
    for row in range(6):
        ay = y + 36 + row * ART_ROW + (row // 3) * ART_GROUP
        k = "xc3.k.a.%d" % row
        out += [
            w(type="image", rect=[x - 14, ay - 14, 96, 96], src_bind=k + ".frame", src_hold=False, **shown),
            w(type="image", rect=[x + 4, ay + 4, 60, 60], src_bind=k + ".open", src_hold=False, **shown),
            w(type="image", rect=[x + 14, ay + 14, 40, 40], src_bind=k + ".icon", src_hold=False, **shown),
            text("label", [x + 96, ay + 18, 0, 0], 4, bind_text=k, wrap_width=KIT_W - 110, max_lines=1,
                 fit_text=True, text_min_scale=3, **side(0, k + ".on")),
            img([x + 20, ay + 20, 28, 28], LOCK, **side(0, k + ".lock")),
            text("label", [x + 96, ay + 20, 0, 0], 3, DIM, bind_text=k, **side(0, k + ".lock")),
            w(type="button", rect=[x - 6, ay - 4, KIT_W - 10, ART_ROW], text="", bg=CLEAR, border=0,
              on_tap="art_info", payload=row + 1, **side(0, k + ".tap")),
        ]
    talent = side(0, "xc3.k.talent.on")
    return heading(KIT_R, 204, KIT_W, "Arts", **shown) + out + [
        text("label", [x, y, 0, 0], 3, ORANGE, text="Class Arts", **shown),
        text("label", [x, y + 3 * ART_ROW + ART_GROUP, 0, 0], 3, ORANGE, text="Master Arts", **shown),
        img(body_at(112, 25, 88, x - 4, 254, 76), ui("mnu104_button_talent"), **talent),
        w(type="image", rect=[x + 8, 266, 52, 52], src_bind="xc3.k.talent.icon", src_hold=False, **talent),
        text("label", [x + 96, 256, 0, 0], 3, ORANGE, text="Talent Art", **talent),
        text("label", [x + 96, 284, 0, 0], 5, bind_text="xc3.k.talent", wrap_width=KIT_W - 110, max_lines=1,
             fit_text=True, text_min_scale=3, **talent),
        w(type="button", rect=[x - 6, 250, KIT_W - 10, 84], text="", bg=CLEAR, border=0, on_tap="art_info",
          payload=0, **talent),
    ]


STATS = ["HP", "Attack", "Healing Power", "Dexterity", "Agility", "Critical Rate", "Block Rate",
         "Physical Def.", "Ether Def."]


def kit_stats():
    """The Characters screen's stats list, in two columns under the arts."""
    shown = side(0)
    out = heading(KIT_R, STAT_TOP - 50, KIT_W, "Stats", **shown)
    for i, label in enumerate(STATS):
        x = KIT_R + (i // 5) * 282
        y = STAT_TOP + (i % 5) * STAT_ROW
        out += [
            img([x, y, 24, 24], cell("icon_status", 80, 80, i), **shown),
            text("label", [x + 32, y + 2, 0, 0], 3, SUB, text=label, **shown),
            text("label", [x + 254, y, 0, 0], 4, bind_text="xc3.k.st.%d" % i, align="right", **shown),
        ]
    return out


def slot_row(rect, on, selected):
    """A gem or accessory slot: the menu's accessory box, under the cursor while its picker is
    open."""
    # The picture's box is 43 px in from its sides and 31 from its top and bottom.
    return [sliced([rect[0] - 43, rect[1] - 31, rect[2] + 86, rect[3] + 62], "mnu104_window_r",
                   [70, 45, 70, 45], need_bind=on),
            cursor(rect, need_bind=on, **only_when(*selected))]


def kit_gems():
    """The three gem slots: the gem in its colour with its level, an empty socket, or a padlock
    and the level that opens the slot. A tap on an open slot brings up the gem picker."""
    on = "xc3.k.ready"
    out = heading(KIT_L, 548, KIT_W, "Gems", need_bind=on)
    for i in range(3):
        rect = [KIT_L, GEM_TOP + i * GEM_ROW, KIT_W, SLOT_H]
        k = "xc3.k.g.%d" % i
        state = k + ".state"
        hexa = [rect[0] + 6, rect[1] - 4, 60, 60]
        out += slot_row(rect, on, ("xc3.gem.slot", i)) + [
            img(hexa, ui("mnu104_release_gem"), need_bind=on, **only_when(state, 0)),
            img([hexa[0] + 18, hexa[1] + 17, 24, 24], LOCK, need_bind=on, **only_when(state, 0)),
            img(hexa, ui("mnu104_gem"), need_bind=on, **only_when(state, 1)),
            w(type="image", rect=hexa, src_bind=k + ".img", src_hold=False, need_bind=on,
              **only_when(state, 2)),
            w(type="image", rect=[hexa[0] + 14, hexa[1] + 14, 32, 32], src_bind=k + ".lv", src_hold=False,
              need_bind=on, **only_when(state, 2)),
            text("label", [rect[0] + 78, rect[1] + 12, 0, 0], 4, bind_text=k, wrap_width=KIT_W - 98,
                 max_lines=1, fit_text=True, text_min_scale=3, need_bind=on, **only_when(state, 2)),
            text("label", [rect[0] + 78, rect[1] + 12, 0, 0], 4, DIM, text="Empty", need_bind=on,
                 **only_when(state, 1)),
            text("label", [rect[0] + 78, rect[1] + 14, 0, 0], 3, DIM, bind_text=k, need_bind=on,
                 **only_when(state, 0)),
            w(type="button", rect=rect, text="", bg=CLEAR, border=0, on_tap="gem_slot", payload=i,
              need_bind=on, hide_bind=state, keep_min=1),
        ]
    return out


def accessory_slots():
    """The three accessory slots in the menu's accessory boxes: a tap opens the picker for one."""
    on = "xc3.k.ready"
    out = heading(KIT_L, 796, KIT_W, "Accessories", need_bind=on)
    for i in range(3):
        rect = [KIT_L, SLOT_TOP + i * SLOT_ROW, KIT_W, SLOT_H]
        name = "xc3.k.c.%d" % i
        worn = dict(need_bind=name + ".set")
        locked = dict(need_bind=name + ".lock")
        out += slot_row(rect, on, ("xc3.acc.slot", i)) + [
            *item_icon(rect[0] + 8, rect[1] + 4, 44, name + ".icon", name + ".glow", **worn),
            text("label", [rect[0] + 70, rect[1] + 12, 0, 0], 4, bind_text=name, wrap_width=KIT_W - 90,
                 max_lines=1, fit_text=True, text_min_scale=3, **worn),
            img([rect[0] + 16, rect[1] + 12, 28, 28], LOCK, **locked),
            text("label", [rect[0] + 70, rect[1] + 14, 0, 0], 3, DIM, bind_text=name, **locked),
            # "Empty" on a slot that is neither worn nor locked: both of its flags are 0.
            text("label", [rect[0] + 70, rect[1] + 12, 0, 0], 4, DIM, text="Empty",
                 need_bind="xc3.k.c.%d.open" % i),
            w(type="button", rect=rect, text="", bg=CLEAR, border=0, on_tap="acc_slot_%d" % i,
              need_bind=on, hide_bind=name + ".lock", keep_max=0),
        ]
    return out


def side_head(title, need, close="side_close", **title_kv):
    """A panel's title over the hairline and its Close button."""
    return [
        text("label", [ACC_X, 204, 0, 0], 4, PEACH, need_bind=need, **title, **title_kv),
        *pill([ACC_X + ACC_W - 124, 194, 124, 46], "Close", close, need_bind=need),
        rule(ACC_X - 8, 242, ACC_W + 8, need_bind=need),
    ]


def accessory_picker():
    """What is held, newest first, for the tapped slot: a tap equips it through the game's own
    routine. Shown in place of the arts column."""
    on = "xc3.acc.on"
    rep = dict(repeat=MAX_ACCESSORIES, repeat_bind="xc3.acc.count", repeat_dy=ACC_ROW, scroll="acc_list")
    y = ACC_TOP
    k = lambda f: "xc3.acc.{i}." + f
    row = [ACC_X, y, ACC_W, ACC_ROW - 8]
    return side_head(dict(bind_text="xc3.acc.title"), on, "acc_close") + [
        *pill([ACC_X + ACC_W - 296, 194, 148, 46], "Remove", "acc_remove", need_bind="xc3.acc.worn",
              **only_when(on, 1)),
        text("label", [ACC_X + 66, 256, 0, 0], 3, ORANGE, text="Item Name", need_bind=on),
        text("label", [ACC_X + ACC_W - 12, 256, 0, 0], 3, ORANGE, text="Owned", align="right", need_bind=on),
        row_box(row, **rep),
        cursor(row, **rep, **only_when("xc3.acc.sel", "{i}")),
        *item_icon(ACC_X + 6, y + 6, 48, k("icon"), k("glow"), selected=("xc3.acc.sel", "{i}"), **rep),
        text("label", [ACC_X + 66, y + 6, 0, 0], 4, bind_text=k("name"), wrap_width=300, max_lines=1,
             fit_text=True, text_min_scale=3, **rep),
        text("label", [ACC_X + 66, y + 37, 0, 0], 2, SUB, bind_text=k("text"), wrap_width=330, max_lines=1,
             fit_text=True, text_min_scale=2, **rep),
        w(type="image", rect=[ACC_X + 400, y + 6, 72, 32], src_bind=k("pips"), src_hold=False, **rep),
        text("value", [ACC_X + ACC_W - 20, y + 8, 0, 0], 4, bind=k("n"), align="right", **rep),
        text("label", [ACC_X + ACC_W - 20, y + 38, 0, 0], 2, TEAL, bind_text=k("who"), align="right", **rep),
        w(type="button", rect=row, text="", bg=CLEAR, border=0, on_tap="acc_pick", payload="{i}", **rep),
    ]


GEM_GRID_TOP, GEM_DX, GEM_DY = 470, ACC_W // 4, 108


def gem_picker():
    """The gem menu's grid for the tapped slot: a column a colour, lit with its level once
    crafted. The first tap on a gem shows what it does, the second sets it through the game's
    own routine."""
    on = "xc3.gem.on"
    shown = "xc3.gem.shown"
    rep = dict(repeat=20, repeat_cols=4, repeat_dx=GEM_DX, repeat_row_dy=GEM_DY, need_bind=on)
    x = ACC_X + (GEM_DX - 88) // 2
    y = GEM_GRID_TOP
    k = lambda f: "xc3.gem.{i}." + f
    heads = [img([ACC_X + c * GEM_DX + GEM_DX // 2 - 18, 420, 36, 36],
                 "module:xc3:role/%d" % (c + 1) if c < 3 else cell("icon_gem_small", 40, 40, 3), need_bind=on)
             for c in range(4)]
    return side_head(dict(bind_text="xc3.gem.title"), on) + [
        *pill([ACC_X + ACC_W - 296, 194, 148, 46], "Remove", "gem_remove", need_bind="xc3.gem.worn",
              **only_when(on, 1)),
        text("label", [ACC_X, 258, 0, 0], 5, bind_text="xc3.gem.name", wrap_width=ACC_W, max_lines=1,
             fit_text=True, text_min_scale=3, need_bind=shown, **only_when(on, 1)),
        text("label", [ACC_X, 300, 0, 0], 3, SUB, bind_text="xc3.gem.text", wrap_width=ACC_W, max_lines=3,
             line_gap=6, need_bind=shown, **only_when(on, 1)),
        text("label", [ACC_X, 382, 0, 0], 3, TEAL, bind_text="xc3.gem.hint", need_bind=shown,
             **only_when(on, 1)),
        text("label", [ACC_X, 280, 0, 0], 4, SUB, text="Tap a gem to see what it does", need_bind=on,
             **only_when(shown, 0)),
        rule(ACC_X - 8, 408, ACC_W + 8, need_bind=on),
        *heads,
        w(type="image", rect=[x, y, 88, 88], src_bind=k("img"), src_hold=False, **rep),
        w(type="image", rect=[x + 22, y + 22, 44, 44], src_bind=k("lv"), src_hold=False, **rep),
        img([x - 8, y - 8, 104, 104], ui("mnu137_gemcursor"), **rep, **only_when("xc3.gem.sel", "{i}")),
        text("label", [x + 44, y + 86, 0, 0], 2, TEAL, text="Set", align="center", repeat=20, repeat_cols=4,
             repeat_dx=GEM_DX, repeat_row_dy=GEM_DY, need_bind=k("worn"), **only_when(on, 1)),
        w(type="button", rect=[x - 12, y - 6, 112, 100], text="", bg=CLEAR, border=0, on_tap="gem_pick",
          payload="{i}", **rep),
    ]


PICK_TOP, PICK_ROW = 560, 64


def info_panel():
    """What a tapped skill or art does, in the game's words. Under it, for a slot that can be
    changed, what the slot can take: the first tap on one shows what it does, the second sets it
    through the helper."""
    on = "xc3.info.on"
    pick = "xc3.pick.on"
    rep = dict(repeat=MAX_PICKS, repeat_bind="xc3.pick.count", repeat_dy=PICK_ROW, scroll="pick_list")
    k = lambda f: "xc3.pick.{i}." + f
    y = PICK_TOP
    row = [ACC_X, y, ACC_W, PICK_ROW - 8]
    words = dict(bind_text="xc3.info.text", wrap_width=ACC_W, need_bind=on)
    return side_head(dict(bind_text="xc3.info.kind"), on) + [
        img(body_at(88, 18, 70, ACC_X + 4, 268, 64), ui("mnu104skill_under"), need_bind=on),
        w(type="image", rect=[ACC_X + 8, 272, 56, 56], src_bind="xc3.info.icon", src_hold=False, need_bind=on),
        text("label", [ACC_X + 88, 280, 0, 0], 5, bind_text="xc3.info.name", wrap_width=ACC_W - 92, max_lines=1,
             fit_text=True, text_min_scale=3, need_bind=on, **only_when("xc3.pick.remove", 0)),
        text("label", [ACC_X + 88, 280, 0, 0], 5, bind_text="xc3.info.name", wrap_width=ACC_W - 260, max_lines=1,
             fit_text=True, text_min_scale=3, need_bind=on, **only_when("xc3.pick.remove", 1)),
        *pill([ACC_X + ACC_W - 148, 277, 148, 46], "Remove", "pick_remove", need_bind="xc3.pick.remove",
              **only_when(on, 1)),
        text("label", [ACC_X, 356, 0, 0], 4, SUB, max_lines=8, line_gap=8, **words, **only_when(pick, 0)),
        text("label", [ACC_X, 350, 0, 0], 3, SUB, max_lines=4, line_gap=6, **words, **only_when(pick, 1)),
        text("label", [ACC_X + ACC_W, 516, 0, 0], 3, TEAL, bind_text="xc3.pick.hint", align="right",
             need_bind=pick),
        text("label", [ACC_X, 516, 0, 0], 3, ORANGE, bind_text="xc3.pick.head", need_bind=pick),
        rule(ACC_X - 8, 544, ACC_W + 8, need_bind=pick),
        text("label", [ACC_X, PICK_TOP + 12, 0, 0], 4, SUB, text="Nothing to choose from yet",
             need_bind="xc3.pick.none", **only_when(on, 1)),
        row_box(row, **rep),
        cursor(row, **rep, **only_when("xc3.pick.sel", "{i}")),
        w(type="image", rect=[ACC_X + 10, y + 4, 48, 48], src_bind=k("icon"), src_hold=False, **rep),
        text("label", [ACC_X + 72, y + 4, 0, 0], 4, bind_text=k("name"), wrap_width=330, max_lines=1,
             fit_text=True, text_min_scale=3, **rep),
        text("label", [ACC_X + 72, y + 35, 0, 0], 2, SUB, bind_text=k("from"), **rep),
        text("label", [ACC_X + ACC_W - 20, y + 6, 0, 0], 3, bind_text=k("lv"), align="right", **rep),
        text("label", [ACC_X + ACC_W - 20, y + 35, 0, 0], 2, TEAL, bind_text=k("note"), align="right", **rep),
        w(type="button", rect=row, text="", bg=CLEAR, border=0, on_tap="pick", payload="{i}", **rep),
    ]


CLASS_ROW = 72


def class_panel():
    """The member's classes: the unlocked ones with their rank and CP, the ones on the way
    with the points still to go, the current one under the cursor. The first tap on an unlocked
    class moves the cursor to it, the second changes to it through the helper."""
    on = "xc3.cl.on"
    rep = dict(repeat=MAX_CLASSES, repeat_bind="xc3.cl.count", repeat_dy=CLASS_ROW, scroll="cl_list")
    y = ACC_TOP - 28
    k = lambda f: "xc3.cl.{i}." + f
    row = [ACC_X, y, ACC_W, CLASS_ROW - 8]
    return side_head(dict(text="Classes"), on) + [
        row_box(row, **rep),
        cursor(row, **rep, **only_when(k("cur"), 1)),
        w(type="image", rect=[ACC_X + 8, y + 4, 56, 56], src_bind=k("icon"), src_hold=False, tint="#FFFFA07A",
          **rep),
        text("label", [ACC_X + 78, y + 6, 0, 0], 4, bind_text=k("name"), wrap_width=300, max_lines=1,
             fit_text=True, text_min_scale=3, **rep),
        text("label", [ACC_X + 78, y + 38, 0, 0], 2, SUB, bind_text=k("note"), **rep),
        text("label", [ACC_X + ACC_W - 76, y + 22, 0, 0], 3, ORANGE, text="Rank", align="right",
             repeat=MAX_CLASSES, repeat_dy=CLASS_ROW, scroll="cl_list", need_bind=k("on"), **only_when(on, 1)),
        text("value", [ACC_X + ACC_W - 20, y + 14, 0, 0], 5, bind=k("rank"), align="right",
             repeat=MAX_CLASSES, repeat_dy=CLASS_ROW, scroll="cl_list", need_bind=k("on"), **only_when(on, 1)),
        img([ACC_X + ACC_W - 52, y + 16, 32, 32], LOCK, **rep, **only_when(k("on"), 0)),
        w(type="button", rect=row, text="", bg=CLEAR, border=0, on_tap="class_pick", payload="{i}", **rep),
    ]


def interlink_panel():
    """The member's Ouroboros form: SP and how much of the Soul Tree is done, its talent arts
    and arts, and the skills the tree has given. Soul Tree opens the tree's list."""
    on = "xc3.ou.on"
    ready = "xc3.ou.ready"
    g = dict(need_bind=ready, **only_when(on, 1))
    out = side_head(dict(text="Interlink"), on) + [
        *pill([ACC_X + ACC_W - 312, 194, 164, 46], "Soul Tree", "tree_open", need_bind="xc3.ou.tree.can",
              **only_when(on, 1)),
        text("label", [ACC_X, 300, 0, 0], 4, SUB, text="No Ouroboros form", need_bind=on,
             **only_when(ready, 0)),
        text("label", [ACC_X, 262, 0, 0], 4, ORANGE, text="SP", **g),
        text("value", [ACC_X + 44, 258, 0, 0], 5, bind="xc3.ou.sp", **g),
        text("label", [ACC_X + 200, 262, 0, 0], 4, ORANGE, text="Soul Tree", need_bind="xc3.ou.tree.on",
             **only_when(on, 1)),
        text("value", [ACC_X + 392, 258, 0, 0], 5, bind="xc3.ou.tree", align="right",
             need_bind="xc3.ou.tree.on", **only_when(on, 1)),
        text("label", [ACC_X + 398, 264, 0, 0], 4, text="%", need_bind="xc3.ou.tree.on", **only_when(on, 1)),
        text("label", [ACC_X, 312, 0, 0], 3, ORANGE, text="Arts", **g),
    ]
    x = ACC_X + 8
    for n, (point, label) in enumerate([("t.0", "Talent Art"), ("t.1", "Talent Art"), ("a.0", ""),
                                        ("a.1", ""), ("a.2", "")]):
        y = 342 + n * 58
        k = "xc3.ou." + point
        art = dict(need_bind=k + ".on", **only_when(on, 1))
        out += [
            img([x - 12, y - 12, 80, 80], ui("mnu104_button_talent" if label else "mnu104_button_c2"), **art),
            w(type="image", rect=[x + 10, y + 10, 36, 36], src_bind=k + ".icon", src_hold=False, **art),
            text("label", [x + 76, y + 4, 0, 0], 4, bind_text=k, wrap_width=250, max_lines=1, fit_text=True,
                 text_min_scale=3, **art),
            text("label", [x + 76, y + 34, 0, 0], 2, SUB, bind_text=k + ".text", wrap_width=ACC_W - 90,
                 max_lines=1, **art),
        ]
    sy = 342 + 5 * 58 + 44
    rep = dict(repeat=MAX_FORM_SKILLS, repeat_bind="xc3.ou.sc", repeat_cols=2, repeat_dx=ACC_W // 2,
               repeat_row_dy=44, need_bind=ready)
    out += [
        text("label", [ACC_X, sy - 32, 0, 0], 3, ORANGE, text="Skills", **g),
        w(type="image", rect=[ACC_X + 2, sy, 36, 36], src_bind="xc3.ou.s.{i}.icon", src_hold=False, **rep),
        text("label", [ACC_X + 46, sy + 6, 0, 0], 3, bind_text="xc3.ou.s.{i}", wrap_width=ACC_W // 2 - 54,
             max_lines=1, fit_text=True, text_min_scale=2, **rep),
    ]
    return out


TREE_TOP, TREE_ROW = 430, 64


def tree_panel():
    """The form's Soul Tree as a list: the nodes that can be acquired first, then the closed
    ones, then the acquired. The first tap on a node shows what it gives, the second acquires
    an open one through the helper. Close goes back to the form."""
    on = "xc3.tr.on"
    shown = "xc3.tr.shown"
    rep = dict(repeat=MAX_TREE, repeat_bind="xc3.tr.count", repeat_dy=TREE_ROW, scroll="tree_list")
    k = lambda f: "xc3.tr.{i}." + f
    y = TREE_TOP
    row = [ACC_X, y, ACC_W, TREE_ROW - 8]
    name = dict(bind_text=k("name"), wrap_width=300, max_lines=1, fit_text=True, text_min_scale=3)
    right = ACC_X + ACC_W - 20
    return side_head(dict(text="Soul Tree"), on, "tree_open") + [
        text("label", [ACC_X + 190, 206, 0, 0], 4, ORANGE, text="SP", need_bind=on),
        text("value", [ACC_X + 234, 200, 0, 0], 5, bind="xc3.tr.sp", need_bind=on),
        text("label", [ACC_X, 258, 0, 0], 5, bind_text="xc3.tr.name", wrap_width=ACC_W, max_lines=1,
             fit_text=True, text_min_scale=3, need_bind=shown, **only_when(on, 1)),
        text("label", [ACC_X, 300, 0, 0], 3, SUB, bind_text="xc3.tr.text", wrap_width=ACC_W, max_lines=3,
             line_gap=6, need_bind=shown, **only_when(on, 1)),
        text("label", [ACC_X, 386, 0, 0], 3, TEAL, bind_text="xc3.tr.hint", need_bind=shown,
             **only_when(on, 1)),
        text("label", [ACC_X, 280, 0, 0], 4, SUB, text="Tap a node to see what it gives", need_bind=on,
             **only_when(shown, 0)),
        rule(ACC_X - 8, 414, ACC_W + 8, need_bind=on),
        row_box(row, **rep),
        cursor(row, **rep, **only_when("xc3.tr.sel", "{i}")),
        w(type="image", rect=[ACC_X + 10, y + 4, 48, 48], src_bind=k("icon"), src_hold=False, **rep),
        text("label", [ACC_X + 72, y + 4, 0, 0], 4, DIM, **name, **rep, **only_when(k("state"), 0)),
        text("label", [ACC_X + 72, y + 4, 0, 0], 4, **name, **rep, **only_when(k("state"), 1)),
        text("label", [ACC_X + 72, y + 4, 0, 0], 4, SUB, **name, **rep, **only_when(k("state"), 2)),
        text("label", [ACC_X + 72, y + 35, 0, 0], 2, SUB, bind_text=k("kind"), **rep),
        # The cost of a node not acquired yet, dim while the form is short of it or it is closed.
        text("value", [right - 34, y + 12, 0, 0], 4, bind=k("cost"), align="right", **rep,
             **only_when(k("state"), 1)),
        text("label", [right, y + 16, 0, 0], 3, ORANGE, text="SP", align="right", **rep,
             **only_when(k("state"), 1)),
        text("value", [right - 34, y + 12, 0, 0], 4, DIM, bind=k("cost"), align="right", **rep,
             **only_when(k("state"), 0)),
        text("label", [right, y + 16, 0, 0], 3, DIM, text="SP", align="right", **rep,
             **only_when(k("state"), 0)),
        text("label", [right, y + 16, 0, 0], 3, TEAL, text="Acquired", align="right", **rep,
             **only_when(k("state"), 2)),
        w(type="button", rect=row, text="", bg=CLEAR, border=0, on_tap="tree_pick", payload="{i}", **rep),
    ]


def kit_page():
    """The tapped member, like the game's Characters screen. Gems, accessories, the class, the
    arts, the master skills and the Soul Tree change through the helper."""
    return (kit_class() + kit_skills() + kit_gems() + accessory_slots() + kit_arts() + kit_stats() +
            accessory_picker() + gem_picker() + info_panel() + class_panel() + interlink_panel() +
            tree_panel())


def side_scroll(name, count, on, row, top=ACC_TOP, reset=None):
    out = {"id": name, "rect": [ACC_X - 10, top, ACC_W + 20, ACC_BOTTOM - top], "count_bind": count,
           "row_h": row, "bar": SCROLL_BAR, "bar_track": SCROLL_TRACK, "bar_w": 6, "show_bind": on}
    if reset:
        out["reset_bind"] = reset
    return out


KIT_SCROLLS = [side_scroll("acc_list", "xc3.acc.count", "xc3.acc.on", ACC_ROW, reset="xc3.acc.slot"),
               side_scroll("cl_list", "xc3.cl.count", "xc3.cl.on", CLASS_ROW, top=ACC_TOP - 28),
               side_scroll("pick_list", "xc3.pick.count", "xc3.pick.on", PICK_ROW, top=PICK_TOP,
                           reset="xc3.pick.slot"),
               side_scroll("tree_list", "xc3.tr.count", "xc3.tr.on", TREE_ROW, top=TREE_TOP)]


def party_page():
    waiting = [text("label", [620, 540, 0, 0], 5, SUB, text="Waiting for the party...", align="center",
                    hide_bind="xc3.party_on", keep_max=0)]
    return {"id": "party",
            "widgets": backdrop() + top_bar("party") + party_rows() + party_status() + kit_page() + waiting +
            status_bar() +
            dev_corner(),
            "scrolls": KIT_SCROLLS}


# Two-pane pages like the game's quest and item menus: an icon tab strip and a list on the left,
# the selection's window on the right.
LIST_X, LIST_W = 24, 596
ROW_X, ROW_W = 36, 572
DETAIL = [652, 132, 552, 886]  # the window's frame line
TEXT_X, TEXT_W = DETAIL[0] + 22, DETAIL[2] - 44
STRIP_Y, STRIP_H = 116, 68
LIST_TOP, LIST_ROW = 292, 70
ROW_H = LIST_ROW - 10
PANE_BOTTOM = 1030
QUEST_TRACK_RECT = [TEXT_X + TEXT_W - 196, 250, 196, 48]


def tab_strip(tabs, sel_bind, on, side=56):
    """The menu's icon tabs. `tabs` = (action, lit icon, plain icon) left to right: the open one
    is lit over the menu's teal glow, the others are dimmed."""
    out = [w(type="rect", rect=[LIST_X, STRIP_Y, LIST_W, STRIP_H], bg="#80070324", color=CLEAR, frame=0)]
    step = LIST_W // (len(tabs) + 1)
    for n, (value, action, lit, plain) in enumerate(tabs):
        cx = LIST_X + step * (n + 1)
        y = STRIP_Y + (STRIP_H - side) // 2
        out += [
            img([cx - side // 2, y, side, side], plain, tint=ICON_OFF, need_bind=on),
            img([cx - 96, STRIP_Y + STRIP_H - 40, 192, 40], ui("mnu003_hi~a"), need_bind=on,
                **only_when(sel_bind, value)),
            img([cx - side // 2, y, side, side], lit, need_bind=on, **only_when(sel_bind, value)),
            w(type="button", rect=[cx - step // 2, STRIP_Y, step, STRIP_H], text="", bg=CLEAR, border=0,
              on_tap=action),
        ]
    return out


def list_head(names, sel_bind, on):
    """The open tab's name over the menu's orange hairline, and the list's dark panel."""
    out = [text("label", [LIST_X + 4, 196, 0, 0], 5, text=label, need_bind=on, **only_when(sel_bind, value))
           for value, label in names]
    return out + [
        w(type="rect", rect=[LIST_X, 238, LIST_W, 2], bg="#D0FF5D32", color=CLEAR, frame=0),
        list_panel([LIST_X, 240, LIST_W, PANE_BOTTOM - 240]),
    ]


def list_rows(rep, sel_bind, action, x=ROW_X, width=ROW_W, y=LIST_TOP):
    """A list row's box, the cursor on the selected one, and its tap target."""
    rect = [x, y, width, ROW_H]
    return ([row_box(rect, **rep), cursor(rect, **rep, **only_when(sel_bind, "{i}"))],
            [w(type="button", rect=[LIST_X, y, LIST_W, ROW_H], text="", bg=CLEAR, border=0, on_tap=action,
               payload="{i}", **rep)])


def list_scroll(name, count, on, reset, top=LIST_TOP):
    return {"id": name, "rect": [LIST_X, top - 8, LIST_W, PANE_BOTTOM - top],
            "count_bind": count, "row_h": LIST_ROW, "bar": SCROLL_BAR, "bar_track": SCROLL_TRACK,
            "bar_w": 6, "show_bind": on, "reset_bind": reset}


def section(y, label, need):
    """A window heading: orange on a dark band, like the quest window's Rewards."""
    return [w(type="rect", rect=[DETAIL[0] + 8, y - 6, DETAIL[2] - 16, 40], bg="#70070324", color=CLEAR,
              frame=0, need_bind=need),
            text("label", [TEXT_X, y, 0, 0], 4, ORANGE, text=label, need_bind=need)]


def window_title(label, need):
    """A window's centred title over a short hairline."""
    mid = DETAIL[0] + DETAIL[2] // 2
    return [text("label", [mid, DETAIL[1] + 14, 0, 0], 4, text=label, align="center", need_bind=need),
            rule(mid - 150, DETAIL[1] + 52, 300, need_bind=need)]


SIGN = lambda n: cell("icon_quest_sign", 192, 192, n)
# value of xc3.q.tab, action, the lit sign, the plain sign, left to right: the game's five (all,
# story, hero, standard, Collectopaedia cards), then the completed quests.
QUEST_SIGNS = [(0, "quest_tab_0", SIGN(6), SIGN(10)), (1, "quest_tab_1", SIGN(0), SIGN(0)),
               (2, "quest_tab_2", SIGN(3), SIGN(3)), (3, "quest_tab_3", SIGN(4), SIGN(4)),
               (5, "quest_tab_5", SIGN(5), SIGN(11)), (4, "quest_tab_4", SIGN(9), SIGN(9))]
QUEST_NAMES = ["All", "Story Quests", "Hero Quests", "Standard Quests", "Completed", "Collectopaedia Cards"]
# The cards tab: the colony's row under the heading, the cards below it.
COLONY_Y = 250
CARD_TOP = LIST_TOP + 32


def quest_list():
    """The quest tabs' rows (each quest under its sign) and the selected quest's window. `xc3.q.list`
    is 1 on those tabs."""
    head = [
        text("label", [ROW_X + 76, 254, 0, 0], 3, ORANGE, text="Quest", need_bind="xc3.q.list"),
        text("label", [ROW_X + ROW_W - 10, 254, 0, 0], 3, ORANGE, text="Rec. Level", align="right",
             need_bind="xc3.q.list"),
    ]
    rep = dict(repeat=MAX_QUESTS, repeat_bind="xc3.q.count", repeat_dy=LIST_ROW, scroll="q_list")
    y = LIST_TOP
    k = lambda f: "xc3.q.{i}." + f
    # The sign stands outside the row's box, as in the game.
    box_x = ROW_X + 62
    backing, tap = list_rows(rep, "xc3.q.sel", "quest_select", x=box_x, width=ROW_W - 62)
    rows = backing + [
        w(type="image", rect=[ROW_X - 6, y - 2, 64, 64], src_bind=k("icon"), src_hold=False, **rep),
        text("label", [box_x + 16, y + 16, 0, 0], 4, bind_text=k("name"), wrap_width=372, max_lines=1,
             fit_text=True, text_min_scale=3, **rep),
        text("label", [ROW_X + ROW_W - 84, y + 22, 0, 0], 2, text="Lv", **rep),
        text("value", [ROW_X + ROW_W - 58, y + 14, 0, 0], 4, bind=k("lv"), **rep),
    ] + tap

    on = "xc3.qd.on"
    c = lambda f: "xc3.qd.c.{i}." + f
    r = lambda f: "xc3.qd.r.{i}." + f
    cond_rep = dict(repeat=MAX_CONDITIONS, repeat_bind="xc3.qd.cc", repeat_dy=76)
    reward_rep = dict(repeat=MAX_REWARDS, repeat_bind="xc3.qd.rc", repeat_cols=2, repeat_dx=TEXT_W // 2,
                      repeat_row_dy=38)
    mid = DETAIL[0] + DETAIL[2] // 2
    cy, ry = 526, 960
    detail = [
        *window_title("Quest Details", on),
        text("label", [mid, 198, 0, 0], 5, TEAL, bind_text="xc3.qd.name", align="center", wrap_width=TEXT_W,
             max_lines=1, fit_text=True, text_min_scale=3, outline="#C00E6F68", outline_px=1, shadow=False,
             need_bind=on),
        w(type="image", rect=[TEXT_X, 248, 52, 52], src_bind="xc3.qd.icon", need_bind=on),
        text("label", [TEXT_X + 62, 262, 0, 0], 3, ORANGE, text="Rec. Level", need_bind=on),
        text("value", [TEXT_X + 196, 256, 0, 0], 4, bind="xc3.qd.lv", need_bind=on),
        text("label", [TEXT_X + TEXT_W, 262, 0, 0], 3, TEAL, text="Completed", align="right", need_bind="xc3.qd.done"),
        # The quest menu's Y, for side and hero quests in progress.
        *[x for label, bind in (("Activate", "xc3.qd.activate"), ("Deactivate", "xc3.qd.deactivate"))
          for x in pill(QUEST_TRACK_RECT, label, "quest_track", need_bind=bind)],
        text("label", [QUEST_TRACK_RECT[0] + QUEST_TRACK_RECT[2] // 2, 262, 0, 0], 4, DIM, shadow=False,
             text="...", align="center", need_bind="xc3.qd.busy"),
        text("label", [TEXT_X, 322, 0, 0], 3, bind_text="xc3.qd.summary", wrap_width=TEXT_W, max_lines=4,
             line_gap=8, need_bind=on),
        *section(474, "Conditions", on),
        img([TEXT_X, cy, 32, 32], "module:xc3:check", need_bind=c("done"), **cond_rep),
        w(type="rect", rect=[TEXT_X + 10, cy + 10, 12, 12], bg=PEACH, color=CLEAR, frame=0, hide_bind=c("done"),
          keep_max=0, **cond_rep),
        text("label", [TEXT_X + 44, cy + 4, 0, 0], 3, bind_text=c("text"), wrap_width=TEXT_W - 44, max_lines=2,
             line_gap=6, **cond_rep),
        *section(846, "Rewards", on),
        text("label", [TEXT_X, 906, 0, 0], 3, ORANGE, text="EXP", need_bind=on),
        text("value", [TEXT_X + 160, 900, 0, 0], 4, bind="xc3.qd.exp", align="right", group=True, need_bind=on),
        text("label", [TEXT_X + 190, 906, 0, 0], 3, ORANGE, text="Gold", need_bind=on),
        text("value", [TEXT_X + 366, 900, 0, 0], 4, bind="xc3.qd.gold", align="right", group=True,
             need_bind=on),
        text("label", [TEXT_X + 396, 906, 0, 0], 3, ORANGE, text="SP", need_bind=on),
        text("value", [TEXT_X + TEXT_W, 900, 0, 0], 4, bind="xc3.qd.sp", align="right", need_bind=on),
        rule(TEXT_X - 8, 940, TEXT_W + 16, need_bind=on),
        text("label", [mid, ry, 0, 0], 3, SUB, text="None", align="center", need_bind="xc3.qd.none"),
        text("label", [TEXT_X, ry, 0, 0], 3, bind_text=r("name"), wrap_width=TEXT_W // 2 - 70, max_lines=1,
             **reward_rep),
        text("label", [TEXT_X + TEXT_W // 2 - 20, ry, 0, 0], 3, PEACH, text="x", align="right", **reward_rep),
        text("value", [TEXT_X + TEXT_W // 2 - 20, ry - 2, 0, 0], 3, bind=r("n"), **reward_rep),
    ]
    empty = [text("label", [LIST_X + LIST_W // 2, 520, 0, 0], 4, SUB, text="No quests", align="center",
                  need_bind="xc3.q.list", **only_when("xc3.q.count", 0))]
    return head + rows + detail + empty


def card_list():
    """The Collectopaedia Cards tab: a colony's cards (collectibles held of those needed), the colony
    picked on the row under the heading; the selected card's request, reward and items in the window.
    Held counts come from the inventory, so a card already turned in shows what is held now.
    `xc3.cd.on` is 1 on this tab."""
    on = "xc3.cd.on"
    mid = LIST_X + LIST_W // 2
    head = [
        text("value", [LIST_X + LIST_W - 50, 204, 0, 0], 3, SUB, bind="xc3.cd.ci", align="right", need_bind=on),
        text("label", [LIST_X + LIST_W - 42, 206, 0, 0], 3, SUB, text="/", need_bind=on),
        text("value", [LIST_X + LIST_W - 6, 204, 0, 0], 3, SUB, bind="xc3.cd.cn", align="right", need_bind=on),
        *pill([ROW_X, COLONY_Y, 64, 46], "<", "cpd_prev", scale=5, need_bind=on),
        *pill([ROW_X + ROW_W - 64, COLONY_Y, 64, 46], ">", "cpd_next", scale=5, need_bind=on),
        text("label", [mid, COLONY_Y + 6, 0, 0], 5, TEAL, bind_text="xc3.cd.colony", align="center",
             wrap_width=400, max_lines=1, fit_text=True, text_min_scale=3, outline="#C00E6F68", outline_px=1,
             shadow=False, need_bind=on),
    ]
    rep = dict(repeat=MAX_CARDS, repeat_bind="xc3.cd.count", repeat_dy=LIST_ROW, scroll="cd_list")
    y = CARD_TOP
    k = lambda f: "xc3.cd.{i}." + f
    backing, tap = list_rows(rep, "xc3.cd.sel", "cpd_pick", y=y)
    rows = backing + [
        text("label", [ROW_X + 16, y + 5, 0, 0], 3, bind_text=k("req"), wrap_width=400, max_lines=2,
             line_gap=6, **rep),
        img([ROW_X + 424, y + 15, 30, 30], "module:xc3:check", need_bind=k("full"), **rep),
        text("value", [ROW_X + 506, y + 14, 0, 0], 4, bind=k("have"), align="right", **rep),
        text("label", [ROW_X + 512, y + 18, 0, 0], 3, SUB, text="/", **rep),
        text("value", [ROW_X + ROW_W - 14, y + 14, 0, 0], 4, bind=k("need"), align="right", **rep),
    ] + tap

    sel = "xc3.cdd.on"
    i = lambda f: "xc3.cdd.i.{i}." + f
    item_rep = dict(repeat=MAX_CARD_ITEMS, repeat_bind="xc3.cdd.ic", repeat_dy=46)
    iy = 560
    detail = [
        *window_title("Collectopaedia Card", sel),
        text("label", [TEXT_X, 204, 0, 0], 3, bind_text="xc3.cdd.req", wrap_width=TEXT_W, max_lines=5,
             line_gap=8, need_bind=sel),
        *section(394, "Reward", sel),
        text("label", [TEXT_X, 446, 0, 0], 4, bind_text="xc3.cdd.reward", wrap_width=TEXT_W, max_lines=1,
             fit_text=True, text_min_scale=3, need_bind=sel),
        *section(500, "Required Items", sel),
        img([TEXT_X, iy, 32, 32], "module:xc3:check", need_bind=i("ok"), **item_rep),
        text("label", [TEXT_X + 44, iy + 4, 0, 0], 3, bind_text=i("name"), wrap_width=240, max_lines=1, **item_rep),
        text("label", [TEXT_X + 292, iy + 4, 0, 0], 3, PEACH, bind_text=i("where"), wrap_width=140,
             max_lines=1, fit_text=True, text_min_scale=2, **item_rep),
        text("value", [TEXT_X + TEXT_W - 58, iy, 0, 0], 4, bind=i("have"), align="right", **item_rep),
        text("label", [TEXT_X + TEXT_W - 52, iy + 4, 0, 0], 3, SUB, text="/", **item_rep),
        text("value", [TEXT_X + TEXT_W, iy, 0, 0], 4, bind=i("need"), align="right", **item_rep),
    ]
    return head + rows + detail


def quests_page():
    """The quest menu: sign tabs over a list on the left, the selection's window on the right. As in
    the game the Collectopaedia cards are one of its tabs. It selects the tracked quest when that
    changes."""
    frame = tab_strip(QUEST_SIGNS, "xc3.q.tab", "xc3.q.on", side=64) + \
        list_head(list(enumerate(QUEST_NAMES)), "xc3.q.tab", "xc3.q.on") + window(DETAIL)
    waiting = [text("label", [620, 540, 0, 0], 5, SUB, text="Waiting for a save...", align="center",
                    hide_bind="xc3.q.on", keep_max=0)]
    return {"id": "quests",
            "widgets": backdrop() + top_bar("quests") + frame + quest_list() + card_list() + waiting +
            status_bar() + dev_corner(),
            "scrolls": [list_scroll("q_list", "xc3.q.count", "xc3.q.list", "xc3.q.tab"),
                        list_scroll("cd_list", "xc3.cd.count", "xc3.cd.on", "xc3.cd.ci", top=CARD_TOP)]}


# The items page's sort orders, in xc3::ItemSort order; the game's own name for the first.
ITEM_SORTS = ["Chronological", "A - Z", "Default"]
KIND = lambda n: cell("icon_category02", 56, 56, n)
# The item tabs left to right as the game orders them: value of xc3.it.tab (the module's
# ItemCategory), action, the menu's teal icon, its peach one.
ITEM_ICONS = [(2, "items_tab_2", KIND(12), KIND(13)), (0, "items_tab_0", KIND(0), KIND(1)),
              (1, "items_tab_1", KIND(2), KIND(3)), (4, "items_tab_4", KIND(4), KIND(5)),
              (3, "items_tab_3", KIND(6), KIND(7))]
SORT_RECT = [LIST_X + LIST_W - 252, 198, 248, 32]


def items_page():
    """The item menu: icon tabs, the sort button, one item a row with its icon, rarity, worth
    and number held, and the selected item's window."""
    on = "xc3.it.on"
    valued = "xc3.it.valued"
    head = tab_strip(ITEM_ICONS, "xc3.it.tab", on) + list_head(list(enumerate(ITEM_TABS)), "xc3.it.tab", on) + [
        # The sort button: a tap moves to the next order.
        sliced(SORT_RECT, "common_sort_btn", [72, 0, 72, 0], need_bind=on),
        *[text("label", [SORT_RECT[0] + 70, SORT_RECT[1] + 5, 0, 0], 3, text=label, need_bind=on,
               **only_when("xc3.it.sort", s)) for s, label in enumerate(ITEM_SORTS)],
        w(type="button", rect=grow(SORT_RECT, 8), text="", bg=CLEAR, border=0, on_tap="items_sort_next",
          need_bind=on),
        text("label", [ROW_X + 66, 254, 0, 0], 3, ORANGE, text="Item Name", need_bind=on),
        text("label", [ROW_X + 334, 254, 0, 0], 3, ORANGE, text="Rarity", need_bind=on),
        text("label", [ROW_X + 478, 254, 0, 0], 3, ORANGE, text="Value", align="right", need_bind=valued),
        text("label", [ROW_X + ROW_W - 8, 254, 0, 0], 3, ORANGE, text="Owned", align="right", need_bind=on),
    ]
    rep = dict(repeat=MAX_ITEMS, repeat_bind="xc3.it.count", repeat_dy=LIST_ROW, scroll="it_list")
    y = LIST_TOP
    k = lambda f: "xc3.it.{i}." + f
    backing, tap = list_rows(rep, "xc3.it.sel", "items_select")
    worth = dict(need_bind=valued, **rep)
    rows = backing + item_icon(ROW_X + 6, y + 6, 48, k("icon"), k("glow"), selected=("xc3.it.sel", "{i}"),
                               **rep) + [
        text("label", [ROW_X + 66, y + 16, 0, 0], 4, bind_text=k("name"), wrap_width=264, max_lines=1,
             fit_text=True, text_min_scale=3, **rep),
        w(type="image", rect=[ROW_X + 326, y + 14, 72, 32], src_bind=k("pips"), src_hold=False, **rep),
        text("value", [ROW_X + 462, y + 14, 0, 0], 4, bind=k("value"), align="right", **worth),
        text("label", [ROW_X + 466, y + 22, 0, 0], 2, text="G", **worth),
        text("value", [ROW_X + ROW_W - 18, y + 14, 0, 0], 4, bind=k("n"), align="right", **rep),
    ] + tap

    sel = "xc3.itd.on"
    box = [DETAIL[0], DETAIL[1], DETAIL[2], 500]
    right = TEXT_X + TEXT_W
    # What an accessory or a gem does: under an accessory's rows, in the place of a gem's Value.
    effect = lambda yy, tab: text("label", [TEXT_X, yy, 0, 0], 4, SUB, bind_text="xc3.itd.text",
                                  wrap_width=TEXT_W, max_lines=4, line_gap=8, need_bind="xc3.itd.text.on",
                                  **only_when("xc3.it.tab", tab))
    line = lambda yy, need=sel: w(type="rect", rect=[TEXT_X, yy, TEXT_W, 1], bg=RULE, color=CLEAR, frame=0,
                                  need_bind=need)
    detail = [
        *window(box, need_bind=sel),
        w(type="rect", rect=[box[0] + 8, box[1] + 8, box[2] - 16, 44], bg="#70070324", color=CLEAR, frame=0,
          need_bind=sel),
        text("label", [TEXT_X, box[1] + 16, 0, 0], 3, bind_text="xc3.itd.kind", need_bind=sel),
        *item_icon(TEXT_X, 198, 64, "xc3.itd.icon", "xc3.itd.glow", need_bind=sel),
        text("label", [TEXT_X + 80, 212, 0, 0], 5, bind_text="xc3.itd.name", wrap_width=TEXT_W - 84,
             max_lines=1, fit_text=True, text_min_scale=3, need_bind=sel),
        text("label", [TEXT_X, 292, 0, 0], 4, ORANGE, text="Rarity", need_bind=sel),
        w(type="image", rect=[TEXT_X + 150, 290, 72, 32], src_bind="xc3.itd.pips", src_hold=False,
          need_bind=sel),
        text("label", [right, 292, 0, 0], 4, bind_text="xc3.itd.rarity", align="right", need_bind=sel),
        line(334),
        text("label", [TEXT_X, 350, 0, 0], 4, ORANGE, text="Owned", need_bind=sel),
        text("value", [right, 346, 0, 0], 4, bind="xc3.itd.n", align="right", need_bind=sel),
        line(392),
        text("label", [TEXT_X, 408, 0, 0], 4, ORANGE, text="Value", need_bind="xc3.itd.valued"),
        text("value", [right - 26, 404, 0, 0], 4, bind="xc3.itd.value", align="right", group=True,
             need_bind="xc3.itd.valued"),
        text("label", [right, 412, 0, 0], 2, text="G", align="right", need_bind="xc3.itd.valued"),
        line(450, "xc3.itd.valued"),
        text("label", [TEXT_X, 466, 0, 0], 4, ORANGE, text="Found in", need_bind="xc3.itd.where.on"),
        text("label", [right, 466, 0, 0], 4, bind_text="xc3.itd.where", align="right", wrap_width=TEXT_W - 150,
             max_lines=1, fit_text=True, text_min_scale=3, need_bind="xc3.itd.where.on"),
        text("label", [TEXT_X, 466, 0, 0], 4, ORANGE, text="Equipped", need_bind="xc3.itd.who.on"),
        text("label", [right, 466, 0, 0], 4, bind_text="xc3.itd.who", align="right", wrap_width=TEXT_W - 150,
             max_lines=1, fit_text=True, text_min_scale=3, need_bind="xc3.itd.who.on"),
        effect(524, 1),
        effect(412, 4),
    ]
    empty = [
        text("label", [620, 560, 0, 0], 5, SUB, text="Waiting for a save...", align="center",
             hide_bind=on, keep_max=0),
        text("label", [LIST_X + LIST_W // 2, 560, 0, 0], 4, SUB, text="No items", align="center",
             need_bind=on, **only_when("xc3.it.count", 0)),
    ]
    return {"id": "items",
            "widgets": backdrop() + top_bar("items") + head + rows + detail + empty + status_bar() + dev_corner(),
            "scrolls": [list_scroll("it_list", "xc3.it.count", on, "xc3.it.tab")]}


manifest = {
    "format": 1,
    "title_id": "010074F013262000",
    "name": "Xenoblade Chronicles 3 dual screen",
    "min_runtime": 25,
    "requires_module": True,
    "module": {
        "abi": 1,
        "build_ids": ["82D187FE9EF9BE921B8E1B1CDDF7BD287CDB22C1000000000000000000000000"],
    },
    "canvas_w": 1240,
    "canvas_h": 1080,
    "background": "#FF07032A",
    "font": "module:xc3:font",
    "font_atlas": "module:xc3:font_atlas",
    "map": {"areas_src": "module:xc3:areas", "areas": {}},
    "load_plan": "guest/<build>/load-plan.json",
    "flags": {"xc3.filters": 0},
    "derived": filter_derived(),
    "actions": {
        "map_center": {"kind": "view_reset", "view": "xc3_map", "haptic": "light"},
        "view_center": {"kind": "view_reset", "view": "xc3_view", "haptic": "light"},
        "world_center": {"kind": "view_reset", "view": "xc3_world", "haptic": "light"},
        "world_open": {"kind": "module", "action": "world_open", "argument": 0, "haptic": "light"},
        "world_tap": {"kind": "module", "action": "world_tap", "argument": 0, "haptic": "click"},
        "floors_open": {"kind": "module", "action": "floors_open", "argument": 0, "haptic": "light"},
        "floor_pick": {"kind": "module", "action": "floor_pick", "argument": "$payload", "haptic": "light"},
        "view_here": {"kind": "module", "action": "view_here", "argument": 0, "haptic": "light"},
        **{"go_" + tab: {"kind": "page", "page": tab, "transition": "fade", "duration_ms": 150}
           for tab, _, _, _ in TABS},
        **{"items_tab_%d" % c: {"kind": "module", "action": "items_tab", "argument": c, "haptic": "light"}
           for c in range(len(ITEM_TABS))},
        "items_sort_next": {"kind": "module", "action": "items_sort_next", "argument": 0, "haptic": "light"},
        "items_select": {"kind": "module", "action": "items_select", "argument": "$payload", "haptic": "light"},
        **{"quest_tab_%d" % t: {"kind": "module", "action": "quest_tab", "argument": t, "haptic": "light"}
           for t in range(len(QUEST_TABS))},
        "quest_select": {"kind": "module", "action": "quest_select", "argument": "$payload", "haptic": "light"},
        "cpd_prev": {"kind": "module", "action": "cpd_prev", "argument": 0, "haptic": "light"},
        "cpd_next": {"kind": "module", "action": "cpd_next", "argument": 0, "haptic": "light"},
        "cpd_pick": {"kind": "module", "action": "cpd_pick", "argument": "$payload", "haptic": "light"},
        "helper_ping": {"kind": "module", "action": "helper_ping", "argument": 0, "haptic": "light"},
        "quick_save": {"kind": "module", "action": "quick_save", "argument": 0, "haptic": "click"},
        "quest_track": {"kind": "module", "action": "quest_track", "argument": 0, "haptic": "click"},
        **{"map_filter_%d" % i: {"kind": "module", "action": "map_filter", "argument": i,
                                 "haptic": "light"}
           for i in range(len(MAP_FILTERS))},
        "map_filters": {"kind": "flag", "flag": "xc3.filters", "haptic": "light"},
        "mark_arm": {"kind": "module", "action": "mark_arm", "argument": 0, "haptic": "light"},
        "mark_tap": {"kind": "module", "action": "mark_tap", "argument": 0, "haptic": "click"},
        "mark_remove": {"kind": "module", "action": "mark_remove", "argument": 0, "haptic": "click"},
        "travel_open": {"kind": "module", "action": "travel_open", "argument": 0, "haptic": "light"},
        "travel_pick": {"kind": "module", "action": "travel_pick", "argument": "$payload", "haptic": "light"},
        "travel_go": {"kind": "module", "action": "travel_go", "argument": 0, "haptic": "click"},
        "party_pick": {"kind": "module", "action": "party_pick", "argument": "$payload", "haptic": "light"},
        "kit_back": {"kind": "module", "action": "kit_back", "argument": 0, "haptic": "light"},
        **{"acc_slot_%d" % i: {"kind": "module", "action": "acc_slot", "argument": i, "haptic": "light"}
           for i in range(3)},
        "acc_pick": {"kind": "module", "action": "acc_pick", "argument": "$payload", "haptic": "click"},
        "acc_remove": {"kind": "module", "action": "acc_remove", "argument": 0, "haptic": "click"},
        "acc_close": {"kind": "module", "action": "acc_close", "argument": 0, "haptic": "light"},
        "side_close": {"kind": "module", "action": "side_close", "argument": 0, "haptic": "light"},
        "gem_slot": {"kind": "module", "action": "gem_slot", "argument": "$payload", "haptic": "light"},
        "gem_pick": {"kind": "module", "action": "gem_pick", "argument": "$payload", "haptic": "click"},
        "gem_remove": {"kind": "module", "action": "gem_remove", "argument": 0, "haptic": "click"},
        "skill_info": {"kind": "module", "action": "skill_info", "argument": "$payload", "haptic": "light"},
        "art_info": {"kind": "module", "action": "art_info", "argument": "$payload", "haptic": "light"},
        "classes_open": {"kind": "module", "action": "classes_open", "argument": 0, "haptic": "light"},
        "interlink_open": {"kind": "module", "action": "interlink_open", "argument": 0, "haptic": "light"},
        "pick": {"kind": "module", "action": "pick", "argument": "$payload", "haptic": "click"},
        "pick_remove": {"kind": "module", "action": "pick_remove", "argument": 0, "haptic": "click"},
        "class_pick": {"kind": "module", "action": "class_pick", "argument": "$payload", "haptic": "click"},
        "tree_open": {"kind": "module", "action": "tree_open", "argument": 0, "haptic": "light"},
        "tree_pick": {"kind": "module", "action": "tree_pick", "argument": "$payload", "haptic": "click"},
    },
    "pages": [map_page(), party_page(), quests_page(), items_page()],
}
if DEV:
    manifest["pages"].append(pad_page())
    manifest["actions"]["go_pad"] = {"kind": "page", "page": "pad"}
    for b, _, _ in PAD:
        manifest["actions"]["pad_" + b] = {"kind": "button", "button": b,
                                           "frames": 30 if b[1:2] in "XY" else 6}


def dump(m):
    # One widget per line, like the hand-written manifests.
    lines = ["{"]
    for k in (k for k in m if k != "pages"):
        if k == "actions":
            lines.append(' "actions": {')
            items = list(m[k].items())
            for j, (name, a) in enumerate(items):
                lines.append('  %s: %s%s' % (json.dumps(name), json.dumps(a), "," if j < len(items) - 1 else ""))
            lines.append(" },")
        else:
            lines.append(" %s: %s," % (json.dumps(k), json.dumps(m[k])))
    lines.append(' "pages": [')
    for pi, page in enumerate(m["pages"]):
        lines.append("  {")
        lines.append('   "id": %s,' % json.dumps(page["id"]))
        if "scrolls" in page:
            lines.append('   "scrolls": %s,' % json.dumps(page["scrolls"]))
        lines.append('   "widgets": [')
        ws = page["widgets"]
        for j, wd in enumerate(ws):
            lines.append("    %s%s" % (json.dumps(wd), "," if j < len(ws) - 1 else ""))
        lines.append("   ]")
        lines.append("  }%s" % ("," if pi < len(m["pages"]) - 1 else ""))
    lines.append(" ]")
    lines.append("}")
    return "\n".join(lines) + "\n"


import sys as _sys
_sys.path.insert(0, str(ROOT / "tools" / "wide_layout"))
from add_wide_layout import apply_wide_layout
manifest = apply_wide_layout("XenobladeChronicles3", manifest)
OUT.write_text(dump(manifest))
json.loads(OUT.read_text())
print("ok")
