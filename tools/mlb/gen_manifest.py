#!/usr/bin/env python3
# SPDX-FileCopyrightText: Copyright 2026 Fab
# SPDX-License-Identifier: GPL-3.0-or-later
"""Generate packages/MarioAndLuigiBrothership/dualscreen/manifest.json. gen_manifest.py [--dev] [--output FILE] [--check]"""
import argparse
import json
import math
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
BUILD_ID = "BF0607AC795B593A3F685934C249147C00000000000000000000000000000000"  # main of 1.0.1, the build that runs

WHITE = "#FFFFFFFF"  # images are multiplied by the widget colour (default #FFE6ECF2)
PAPER = "#FFF9F7F1"  # the game's warm white (Common/Textures/UiTX_Icon_IslandInfoBase_NoTail)
VEIL = "#8C6E6E6E"  # 55% grey over the page while the game plays a scene or shows a dialog
NOTICE_INK, NOTICE_GREY = "#FF3A2D24", "#FF8C8178"

# sizes match the module's pictures (native/mlb_assets.cpp)
LOGO = [289, 0, 663, 321]
# Continue, New Game, and the autosave notice's OK on the first row
BUTTONS = [[248, 348, 745, 120], [248, 551, 745, 120], [248, 348, 745, 120]]
ISLAND = [862, 758, 276, 237]
# the sea strips (1080x160) tile across the page; the module slides the back one left by up to one crest (67.5 px)
# and the front one by up to its ripples' span (270 px)
SEA_BACK = [0, 903, 1320, 160]
SEA_FRONT = [0, 930, 1520, 160]


def image(rect, src="", **extra):
    return {"type": "image", "rect": rect, "src": src, "color": WHITE} | extra


def title_page():
    widgets = [
        {"type": "rect", "rect": [0, 0, 1240, 1080], "bg": PAPER, "color": "#00000000"},
        # loading screens and cutscenes: black over the warm white, fading in and out
        {"type": "rect", "rect": [0, 0, 1240, 1080], "bg": "#FF000000", "color": "#00000000",
         "anim": {"bind": "title.dark", "group": "title.dark", "from": "fade", "ms": 500}},
        image(SEA_BACK, "module:mlb:sea/back", fill="tile", x_bind="sea.back.x", y_bind="sea.back.y"),
        image(ISLAND, "module:mlb:island", y_bind="isl.y", rotate_bind="isl.r"),
        image(SEA_FRONT, "module:mlb:sea/front", fill="tile", x_bind="sea.front.x", y_bind="sea.front.y"),
        image(LOGO, src_bind="title.logo", anim={"bind": "title.logo.on", "group": "title.logo.on", "from": "fade", "ms": 400}),
    ]
    # the title menu's buttons and the notice's OK, fading in and out (the module ignores taps while they are not shown)
    for i, rect in enumerate(BUTTONS):
        gate = f"title.btn.on.{i}"
        widgets.append(image(rect, src_bind=f"title.btn.{i}", scale_bind=f"title.scale.{i}", on_tap=f"title_tap_{i}",
                             anim={"bind": gate, "group": gate, "from": "fade", "ms": 300}) |
                       ({"y_bind": "title.btn.y.1"} if i == 1 else {}))
    return {"id": "title", "widgets": widgets + [boost("title.boost")] + module_notice()}


# A module that does not start (most often on the game's base version, without its 1.0.1 update) leaves the pages
# without their pictures: the runtime's own font says why, over whatever the page still draws. That font is upper
# case only, without "&" or apostrophes; centred text is centred on the rect's x.
def module_notice():
    on = {"need_bind": "module_error"}
    return [
        {"type": "rect", "rect": [0, 0, 1240, 1080], "bg": PAPER, "color": "#00000000"} | on,
        {"type": "label", "rect": [620, 330, 0, 0], "text": "The dual-screen mod could not start", "text_scale": 7,
         "color": NOTICE_INK, "align": "center"} | on,
        {"type": "label", "rect": [620, 460, 0, 0], "text": "It needs version 1.0.1 of the game. Install the 1.0.1 update "
         "in Eden, check that it is enabled in the add-ons of the game, then start the game again.", "wrap_width": 1140,
         "line_gap": 18, "text_scale": 5, "color": NOTICE_INK, "align": "center"} | on,
        {"type": "label", "rect": [620, 720, 0, 0], "bind_text": "module_error_message", "text_scale": 3,
         "color": NOTICE_GREY, "align": "center"} | on,
    ]


# The host republishes a page at 30 Hz unless one of its own animations runs. The module flips `gate` every
# 4.5 s and this invisible 1 px group animates for 5 s per flip, so it never rests and the page is drawn at 60 Hz.
def boost(gate):
    return {"type": "rect", "rect": [0, 0, 1, 1], "bg": "#00000000", "color": "#00000000",
            "anim": {"bind": gate, "group": gate, "from": "fade", "ms": 5000}}


# The field page's Map section (native/mlb_field_page.cpp): the guide map of the area, the brothers and the map's icons
# on it, the header (sea, island, objective), the section tabs, the bar with the hint and the zoom buttons.
MAP_UNITS = 2048  # the map area's picture spans 0..2048 across and -2048..0 up
MAP_RECT = [0, 140, 1240, 675]
ICON_SLOTS, ICON_PX, BRO_PX = 48, 58, 112
TABS = 9
# a tab's pictures (native MlbFieldArt): the idle and the selected body (up to TabMaxW wide, drawn at TabSteps + 1
# widths between TabW and the picked width, both raised as the tab grows), the icon's square, the name laid over the
# whole tab; a tap lands on the narrow or the wide tab, a tab wider than that also on its right end
TAB_MAX_W = 420
TAB_BODY, TAB_DARK, TAB_ICON, TAB_NAME = [0, 829, TAB_MAX_W, 112], [0, 829, TAB_MAX_W, 126], [0, 0, 84, 84], [0, 817, TAB_MAX_W, 100]
TAB_TAP_NARROW, TAB_TAP_WIDE, TAB_TAP_END = [0, 815, 100, 126], [0, 815, 270, 126], [0, 815, 150, 126]
TAB_STEPS = 10
# the widths of a tab TabSelW wide when picked (native MlbFieldArt::TabStepW), preloaded; a wider tab's own widths are
# made ahead through TAB_PREFETCH one-pixel slots (native MlbFieldPage TabPrefetch)
TAB_STEP_WIDTHS = [100 + 170 * s // TAB_STEPS for s in range(TAB_STEPS + 1)]
TAB_PREFETCH = 40
TAB_DARK_MS, TAB_NAME_MS = 200, 100
# a fade redraws only its box, which the runtime takes from the widgets' own rects, not where the module moves them:
# the whole row of tabs (and the gold pipe's ZR above it), where it rests and raised on the taller bar
TAB_ROW = [0, 0, 1240, 945]
# the bar, and the taller ones under the Challenges, Missions and Settings sections: the runtime's "bar" widget lays the
# bar's picture as a 9-slice on its filled part, so it grows and shrinks from the bottom (the module eases its height; the
# tabs ride on its top), up to the page's top under Settings
BAR = [13, 911, 1214, 164]
TALL_BAR, BAR_SLICE = [13, 115, 1214, 960], [30, 30, 30, 30]
BAR_BUTTONS = {"zoom_in": [787, 929, 134, 128], "zoom_out": [931, 929, 134, 128], "pin": [1075, 929, 134, 128]}
# pins (native MlbMapPins): a save's 100 may all be on one map; a planted pin's marker, the picked one half as large
# again, the needle's tip at PIN_TIP of their height (native MlbFieldArt::PinTipY); the dragged pin's picture with the
# finger at its bottom middle and the "+" CROSS_LIFT px above it; the count's digits; the persisted flags, two pins to
# one, for the six save files
PIN_SLOTS, PIN_PX, PIN_TIP = 100, 64, 0.9
DRAGGED_PIN, CROSS_LIFT = [120, 230], 70
DIGITS, DIGIT_RECT = 3, [0, 992, 40, 56]
PIN_SAVES, PIN_WORDS = 6, 50
# the bits handed to the module: a flag's 52 (two 26-bit pins; derived values are doubles), a dropped pin's "+" in 22
# (x * 2048 + y, with bit 22 set so a drop is never 0)
READ_BITS, AT_BITS = 52, 22


def pin_derived():
    """The derived values that hand the module a dropped pin's "+" and the persisted flag it asks for, bit by bit (one
    value per bit enables that bit's action): the drop's place (written into flag mlb.pin.drop when the pin is
    dropped), and a balanced choice over each save's 50 flags (expressions are capped at depth 64 and 4096 characters)
    with the save's pick."""
    def tree(slot, lo, hi):
        if lo == hi:
            return f"@flag:mlb.pin.{slot}.{lo}"
        mid = (lo + hi) // 2
        return f"(pin.k <= {mid} ? {tree(slot, lo, mid)} : {tree(slot, mid + 1, hi)})"
    out = [{"name": "pin.at", "expr": f"{2 ** AT_BITS} + @drag_x * 2048 + max(@drag_y - {CROSS_LIFT}, 0)"}]
    out += [{"name": f"pin.at.b{b}", "expr": f"floor(@flag:mlb.pin.drop / {2 ** b}) % 2"} for b in range(AT_BITS)]
    out += [{"name": f"pin.rd.s{slot}", "expr": tree(slot, 0, PIN_WORDS - 1)} for slot in range(PIN_SAVES)]
    out.append({"name": "pin.rd", "expr": " : ".join(f"pin.s == {slot} ? pin.rd.s{slot}" for slot in range(PIN_SAVES)) + " : -1"})
    out += [{"name": f"pin.rd.b{b}", "expr": f"floor(pin.rd / {2 ** b}) % 2"} for b in range(READ_BITS)]
    return out


def map_area():
    markers = [
        {"group": "icons", "count": ICON_SLOTS, "x": "map.icon.x{i}", "y": "map.icon.y{i}", "kind": "map.icon.k{i}",
         "hide_when_kind": 0, "icon_src_bind": "map.icon.src{i}", "size": ICON_PX},
        {"group": "pins", "count": PIN_SLOTS, "x": "pin.x{i}", "y": "pin.y{i}", "kind": "pin.k{i}", "hide_when_kind": 0,
         "icon_src_bind": "pin.src", "size": PIN_PX, "anchor": [0.5, PIN_TIP]},
        {"group": "picked", "count": 1, "x": "pin.px", "y": "pin.py", "kind": "pin.pk", "hide_when_kind": 0,
         "icon_src_bind": "pin.psrc", "size": PIN_PX * 3 // 2, "anchor": [0.5, PIN_TIP]},
        # Luigi then Mario, each with the arrow of his facing
        {"group": "bros", "count": 2, "x": "map.bro.x{i}", "y": "map.bro.y{i}", "kind": "map.bro.k{i}",
         "hide_when_kind": 0, "icon_src_bind": "map.bro.src{i}", "size": BRO_PX},
        # never drawn (its kind is never published): its value changes with each zoom step, because the runtime redraws
        # a still map only when a value it draws from changes, and the bound view rect is not one of them
        {"group": "view", "count": 1, "x": "map.view.seq", "y": "map.view.seq", "kind": "map.view.k"},
    ]
    # the area's own picture is a clear placeholder (image_bind draws the island's): with one, the runtime knows the
    # map is a still picture and redraws it only when something on it changes
    return {"field": {"min": [0, -MAP_UNITS], "max": [MAP_UNITS, 0], "image": "module:mlb:clear",
                      "dynamic_markers": markers}}


def map_section():
    on = {"need_bind": "map.on"}
    dragging_hides = {"hide_bind": "@drag", "hide_eq": 1}
    # a drag elsewhere (an item in the Items section) is not a pin's
    map_only = {"hide_bind": "field.on", "hide_eq": 0}
    widgets = [
        {"type": "map", "id": "field_map", "rect": MAP_RECT, "area": "field", "image_bind": "map.image", "pan_zoom": True,
         "min_zoom": 1, "max_zoom": 6, "bg": "#00000000", "color": "#00000000",
         "view_rect_x0_bind": "map.vx0", "view_rect_y0_bind": "map.vy0",
         "view_rect_x1_bind": "map.vx1", "view_rect_y1_bind": "map.vy1", "drop_action": "pin_drop",
         "on_map_tap": "pin_tap"} | on,
        image([27, 19, 560, 46], src_bind="hdr.sea") | on,
        image([10, 57, 96, 80], src_bind="hdr.icon") | on,
        image([105, 66, 500, 64], src_bind="hdr.island") | on,
        image([624, 25, 600, 87], src_bind="hdr.goal") | on,
    ]
    # the tabs the story has opened, placed and sized by the module, the open section's one wide; tapping one opens its
    # section (the Map one again brings the map back to the brothers). A picked tab grows from narrow to wide over the
    # module's ticks, its darker body and then its name fading in; the old one shrinks back the same way.
    for k in range(TABS):
        def fade(gate, ms):
            return {"bind": gate, "group": gate, "from": "fade", "ms": ms, "box": TAB_ROW}
        widgets += [
            {"type": "rect", "rect": TAB_TAP_NARROW, "x_bind": f"tab.x.{k}", "y_bind": "tab.raise", "bg": "#00000000",
             "color": "#00000000", "on_tap": f"tab_{k}", "need_bind": f"tab.tn.{k}"},
            {"type": "rect", "rect": TAB_TAP_WIDE, "x_bind": f"tab.x.{k}", "y_bind": "tab.raise", "bg": "#00000000",
             "color": "#00000000", "on_tap": f"tab_{k}", "need_bind": f"tab.tw.{k}"},
            {"type": "rect", "rect": TAB_TAP_END, "x_bind": f"tab.ex.{k}", "y_bind": "tab.raise", "bg": "#00000000",
             "color": "#00000000", "on_tap": f"tab_{k}", "need_bind": f"tab.tw.{k}"},
            image(TAB_BODY, src_bind=f"tab.body.{k}", x_bind=f"tab.x.{k}", y_bind=f"tab.by.{k}", need_bind=f"tab.on.{k}"),
            image(TAB_DARK, src_bind=f"tab.dark.src.{k}", x_bind=f"tab.x.{k}", y_bind=f"tab.by.{k}",
                  anim=fade(f"tab.dark.{k}", TAB_DARK_MS)),
            image(TAB_ICON, f"module:mlb:tab/icon/{k}", x_bind=f"tab.ix.{k}", y_bind=f"tab.iy.{k}", scale_bind=f"tab.is.{k}",
                  pivot=[42, 42], need_bind=f"tab.on.{k}"),
            image(TAB_NAME, src_bind=f"tab.name.src.{k}", x_bind=f"tab.nx.{k}", y_bind="tab.raise",
                  anim=fade(f"tab.name.{k}", TAB_NAME_MS)),
        ]
    # the gold pipe's ZR, on its tab's top right corner
    widgets.append(image([62, 806, 46, 43], "module:mlb:zr", x_bind="tab.x.7", y_bind="tab.raise", need_bind="tab.on.7"))
    widgets += [
        # the bar opens with the pause menu, its picture while it rests at its height; its hint and buttons are the Map
        # section's (field.on)
        image(BAR, "module:mlb:bar", need_bind="bar.rest"),
        {"type": "bar", "rect": TALL_BAR, "bind": "bar.h", "max": TALL_BAR[3], "image": "module:mlb:bar", "fill": "slice",
         "slice": BAR_SLICE, "fill_dir": "up", "bg": "#00000000", "color": "#00000000", "frame": 0, "need_bind": "bar.tall"},
        image([58, 960, 700, 66], src_bind="hint", need_bind="field.on", **dragging_hides),
        # the pin button (lit while a pin is dragged out of it, grey with none left) and its count, digit by digit
        image(BAR_BUTTONS["pin"], src_bind="pin.btn", need_bind="field.on", **dragging_hides),
        image(BAR_BUTTONS["pin"], "module:mlb:btn/pin/base/lit", need_bind="@drag", **map_only),
    ]
    widgets += [image(DIGIT_RECT, src_bind=f"pin.d{d}", x_bind=f"pin.dx{d}", need_bind=f"pin.dn{d}") for d in range(DIGITS)]
    # a pin is dragged out of the button (its own ghost is see-through: the page draws the pin over the "+")
    widgets.append(image(BAR_BUTTONS["pin"], "module:mlb:clear", draggable=True, payload="1", drag_scale=1, need_bind="pin.can"))
    # the zoom buttons press in when touched and grey out at the zoom's ends
    for i, name in ((1, "zoom_in"), (2, "zoom_out")):
        widgets += [image(BAR_BUTTONS[name], f"module:mlb:btn/{name}", on_tap=f"map_{name}", scale_bind=f"field.scale.{i}",
                          need_bind=f"field.on.{name}", **dragging_hides),
                    image(BAR_BUTTONS[name], f"module:mlb:btn/{name}/off", on_tap=f"map_{name}", need_bind=f"field.off.{name}",
                          **dragging_hides)]
    # a pin taken back flying to the button; the dragged pin over its "+", above everything
    widgets.append(image([0, 0, PIN_PX, PIN_PX], "module:mlb:pin/planted", x_bind="pin.fly_x", y_bind="pin.fly_y", need_bind="pin.fly"))
    widgets.append(image([0, 0, *DRAGGED_PIN], "module:mlb:pin/dragged", x_bind="pin.ghost_x", y_bind="pin.ghost_y", need_bind="@drag", **map_only))
    return widgets


# The field page's Ocean Map section (native/mlb_ocean_page.cpp): the game's chart as the save shows it in a green
# frame, the ship as the map's own marker, the reefs, islands and pins as markers, the bar's hint and zoom buttons.
# The map's units are the game's world units: world y across, world x up, over the chart paper's box.
OCEAN_RECT = [46, 46, 1148, 740]
OCEAN_BOX = [[-5555.56, -3912.6], [5555.56, 3930.6]]
FRAME = [34, 34, 1172, 764]
# the marker groups, bottom to top (native MlbOceanPage::GroupNames, GroupSlots, GroupSizes): the world's name (the
# overview only), the reefs, then the islands, the water under the ship, the ship and the pins close up and in the overview
OCEAN_GROUPS = [("world", 1, 3640), ("reef", 24, 340), ("isl", 16, 300), ("islw", 16, 750), ("water", 1, 600), ("waterw", 1, 1500),
                ("ship", 1, 200), ("shipw", 1, 500), ("pin", 8, 200), ("pinw", 8, 500)]
# the ship stands on its waterline (native MlbShipArt::Waterline)
SHIP_WATERLINE = 0.8
OCEAN_BUTTONS = {"warp": [644, 929, 134, 128], "fast": [788, 929, 134, 128], "zoom_in": [932, 929, 134, 128], "zoom_out": [1076, 929, 134, 128]}

# the route's light: tiles over the chart (native MlbOceanPage::GlowCols, GlowRows), row 0 at the chart's foot
GLOW_COLS, GLOW_ROWS = 4, 3
TOAST = [170, 690, 900, 72]


def glow_overlays():
    (x0, y0), (x1, y1) = OCEAN_BOX
    w, h = (x1 - x0) / GLOW_COLS, (y1 - y0) / GLOW_ROWS
    return [{"src_bind": f"chart.glow{t}", "x0": round(x0 + t % GLOW_COLS * w, 2), "y0": round(y0 + t // GLOW_COLS * h, 2),
             "x1": round(x0 + (t % GLOW_COLS + 1) * w, 2), "y1": round(y0 + (t // GLOW_COLS + 1) * h, 2)}
            for t in range(GLOW_COLS * GLOW_ROWS)]


def ocean_area():
    def group(g, n, size):
        return {"group": g, "count": n, "x": f"chart.{g}{{i}}.x", "y": f"chart.{g}{{i}}.y", "kind": f"chart.{g}{{i}}.k",
                "hide_when_kind": 0, "icon_src_bind": f"chart.{g}{{i}}.src", "size_world": size} | \
            ({"anchor": [0.5, SHIP_WATERLINE]} if g in ("ship", "shipw") else {})
    markers = [group(g, n, size) for g, n, size in OCEAN_GROUPS]
    # never drawn: a view change redraws the still map (see map_area)
    markers.append({"group": "view", "count": 1, "x": "chart.view.seq", "y": "chart.view.seq", "kind": "chart.view.k"})
    return {"ocean": {"min": OCEAN_BOX[0], "max": OCEAN_BOX[1], "image": "module:mlb:clear", "dynamic_markers": markers}}


def ocean_section():
    on = {"need_bind": "ocean.on"}
    widgets = [
        # one pixel under the frame's ring (a widget under a map is never drawn): has the runtime fetch the next chart
        # picture and the route's coming light, which the module then swaps in
        image([40, 40, 1, 1], src_bind="chart.next") | on,
        # and one that shows the ship's pictures in turn, a different one each tick: the runtime's image cache drops the
        # pictures used least lately once the charts fill it, so they are kept used and never blink in when needed
        image([41, 40, 1, 1], src_bind="chart.keep") | on,
    ] + [image([40, 40, 1, 1], src_bind=f"chart.glow{t}.next") | on for t in range(GLOW_COLS * GLOW_ROWS)] + [
        {"type": "map", "id": "ocean_map", "rect": OCEAN_RECT, "area": "ocean", "image_bind": "chart.image", "pan_zoom": True,
         "min_zoom": 1, "max_zoom": 3, "bg": "#FF000450", "color": "#00000000", "area_label": False, "on_map_tap": "chart_tap",
         "view_rect_x0_bind": "chart.vx0", "view_rect_y0_bind": "chart.vy0",
         "view_rect_x1_bind": "chart.vx1", "view_rect_y1_bind": "chart.vy1", "overlays": glow_overlays()} | on,
        image(FRAME, "module:mlb:chart/frame") | on,
        image([52, 932, 560, 130], src_bind="chart.hint") | on,
        # the pill over the chart's foot, fading in and out: a picked current's "tap it again", "trip confirmed", the game's
        # own word for a current the ship cannot reach yet, the warp's "select a current first"
        image(TOAST, src_bind="chart.toast", anim={"bind": "chart.toast.on", "group": "chart.toast.on", "from": "fade", "ms": 250}) | on,
    ]
    for i, name in ((0, "zoom_in"), (1, "zoom_out")):
        widgets += [image(OCEAN_BUTTONS[name], f"module:mlb:btn/{name}", on_tap=f"chart_{name}", scale_bind=f"chart.scale.{i}",
                          need_bind=f"chart.on.{name}"),
                    image(OCEAN_BUTTONS[name], f"module:mlb:btn/{name}/off", on_tap=f"chart_{name}", need_bind=f"chart.off.{name}")]
    # the faster sailing (its picture follows the ship's speed) and the warp, once the story gives them
    widgets += [image(OCEAN_BUTTONS["fast"], src_bind="chart.fast.src", on_tap="chart_fast", scale_bind="chart.scale.fast",
                      need_bind="chart.fast.on"),
                image(OCEAN_BUTTONS["warp"], "module:mlb:btn/warp", on_tap="chart_warp", scale_bind="chart.scale.warp",
                      need_bind="chart.warp.on")]
    return widgets


# The field page's Challenges section (native/mlb_challenge_page.cpp): the game's red board with every challenge's cell
# (its medal once cleared, the medal's recess while open, a padlock while locked; pressed in when tapped, which selects
# it), the selected one's focus behind it, and on the taller bar the selected challenge's info as one picture.
BOARD = [24, 22, 1192, 606]
CHAL_SLOTS, CHAL_COLS, CHAL_ROWS = 32, 8, 4
CHAL_PITCH, CELL_PX, FOCUS_PX = (137, 138), 134, 126
CHAL_INFO = [44, 752, 1180, 322]


def centred(cx, cy, w, h):
    return [math.floor(cx - w / 2 + 0.5), math.floor(cy - h / 2 + 0.5), w, h]


def challenge_board():
    on = {"need_bind": "chal.on"}
    # one pixel under the board: has the runtime make the selected challenge's info while the bar grows
    widgets = [image([40, 40, 1, 1], src_bind="chal.info.src") | on, image(BOARD, "module:mlb:chal/board") | on]
    for i in range(CHAL_SLOTS):
        cx = BOARD[0] + BOARD[2] / 2 + (i % CHAL_COLS - (CHAL_COLS - 1) / 2) * CHAL_PITCH[0]
        cy = BOARD[1] + BOARD[3] / 2 + (i // CHAL_COLS - (CHAL_ROWS - 1) / 2) * CHAL_PITCH[1]
        widgets += [image(centred(cx, cy, FOCUS_PX, FOCUS_PX), "module:mlb:chal/focus", need_bind=f"chal.focus.{i}"),
                    image(centred(cx, cy, CELL_PX, CELL_PX), src_bind=f"chal.src.{i}", scale_bind=f"chal.scale.{i}",
                          pivot=[CELL_PX // 2, CELL_PX // 2], on_tap=f"chal_{i}", need_bind=f"chal.cell.{i}")]
    return widgets


def challenge_info():
    return [image(CHAL_INFO, src_bind="chal.info.src", need_bind="chal.info")]


# The field page's Items section (native/mlb_item_page.cpp): Mario's and Luigi's panels with their stats (lit when they
# can take the picked item, shaded when not; a tap on one, or an item dropped on one, uses the picked item on him), the
# game's item box with its category tabs, the owned items as cells in a clip the module scrolls (the region itself never
# scrolls: its content is its own height), a tap picks one, a drag carries its icon under the finger; the slider, a finger
# moving on it scrolls; on the bar the picked item's effect or the guide line.
ITEM_PANELS, ITEM_GLOW = [[14, 18, 244, 766], [982, 18, 244, 766]], 14
ITEM_ROWS_Y, ITEM_ROWS_H = 330, 6 * 71  # the stats over a panel's rows (native MlbItemArt::PanelRowsY, PanelRowH)
ITEM_BOX = [276, 18, 688, 766]
ITEM_TABS = [[294 + 165 * k, 18, 157, 84] for k in range(4)]  # native MlbItemArt::TabX, TabStep, TabW
ITEM_SLOTS, ITEM_COLS, ITEM_PITCH = 80, 5, (120, 136)  # native MlbItemPage::Slots
ITEM_CELL, ITEM_CLIP = [308, 118, 114, 128], [292, 104, 656, 664]
ITEM_TRACK, ITEM_THUMB, ITEM_THUMB_PX, ITEM_PAN = [921, 118, 10, 636], [918, 118, 16, 636], 96, [903, 104, 45, 664]
ITEM_INFO = [40, 924, 1160, 132]
# a dragged item's icon (native MlbItemArt::Ghost), its foot middle just above the finger
ITEM_GHOST, ITEM_GHOST_PX, ITEM_GHOST_LIFT = [0, 0, 92, 94], 84, 12


# a dragged cell's payload is its index + 1 (none: 0); while one is dragged, the brothers who can take its item are lit and
# the others shaded (packed templates: only the dragged cell's element is made)
def dragged(cell_bind):
    return {"repeat": ITEM_SLOTS, "repeat_bind": "item.n", "pack": True, "need_bind": cell_bind, "hide_bind": "@drag_payload",
            "keep_min": "{i}+1", "keep_max": "{i}+1"}


# a box's slider (track, thumb, the strip a finger moves on), listed before its grid: the runtime keeps a finger's pan on
# the widget at the same place in the page's list, and a scrolled grid only lists the rows in view, so a slider after it
# lost the finger as soon as a row came or went
def slider(name, track, thumb, pan):
    clear = {"bg": "#00000000", "color": "#00000000"}
    return [image(track, "module:mlb:item/track/" + str(track[3]), need_bind=f"{name}.slider"),
            {"type": "bar", "rect": thumb, "bind": f"{name}.thumb.h", "max": thumb[3], "image": f"module:mlb:item/thumb/{ITEM_THUMB_PX}",
             "fill": "slice", "slice": [8, 24, 8, 24], "fill_dir": "down", "frame": 0, "y_bind": f"{name}.thumb.y", "need_bind": f"{name}.slider"} | clear,
            {"type": "rect", "rect": pan, "on_pan": f"{name}_pan", "need_bind": f"{name}.slider"} | clear]


# the light a use sets off (native MlbItemArt): glows over a brother's photo (hp pink, bp green, up light blue), round his HP
# and BP gauges and round a stat row's icon, faded in and out by the runtime; sparkle slots driven by the module (native
# MlbItemPage: PhotoSlots of PHOTO_SPARK_PX, then BarSlots per gauge and IconSlots of STAT_SPARK_PX)
FX_KINDS, FX_FADE_MS = ("hp", "bp", "up"), 350
PHOTO, FX_HALO = (13, 74, 218, 246), 46
GAUGE, BAR_HALO = (100, 128, 14), 22
ICON_X, ICON_PX, ICON_HALO = 38, 40, 28
ROW_H = 71
PHOTO_SPARKS, STAT_SPARKS, PHOTO_SPARK_PX, STAT_SPARK_PX = 10, 15, 80, 64


def item_effects():
    def fade(gate):
        return {"bind": gate, "group": gate, "from": "fade", "ms": FX_FADE_MS, "easing": "ease_in_out"}
    widgets = []
    for b, (x, y, w, h) in enumerate(ITEM_PANELS):
        px, py, pw, ph = PHOTO
        widgets += [image([x + px - FX_HALO, y + py - FX_HALO, pw + 2 * FX_HALO, ph + 2 * FX_HALO], f"module:mlb:item/fx/photo/{k}",
                          anim=fade(f"item.fx.p.{b}.{k}")) for k in FX_KINDS]
        for g, k in enumerate(("hp", "bp")):
            gy = y + ITEM_ROWS_Y + int(ROW_H * (g + 0.5)) + 4
            widgets.append(image([x + GAUGE[0] - BAR_HALO, gy - BAR_HALO, GAUGE[1] + 2 * BAR_HALO, GAUGE[2] + 2 * BAR_HALO],
                                 f"module:mlb:item/fx/bar/{k}", anim=fade(f"item.fx.b.{b}.{g}")))
        n = ICON_PX + 2 * ICON_HALO
        widgets += [image([x + ICON_X - n // 2, int(y + ITEM_ROWS_Y + ROW_H * (row + 0.5)) - n // 2, n, n], "module:mlb:item/fx/icon/up",
                          anim=fade(f"item.fx.i.{b}.{row}")) for row in range(6)]
        for slot in range(PHOTO_SPARKS + STAT_SPARKS):
            px = PHOTO_SPARK_PX if slot < PHOTO_SPARKS else STAT_SPARK_PX
            k = f"{b}.{slot}"
            widgets.append(image([0, 0, px, px], src_bind=f"item.sp.src.{k}", x_bind=f"item.sp.x.{k}", y_bind=f"item.sp.y.{k}",
                                 scale_bind=f"item.sp.k.{k}", rotate_bind=f"item.sp.r.{k}", pivot=[px // 2, px // 2], need_bind=f"item.sp.{k}"))
    return widgets


def items_section():
    on = {"need_bind": "item.on"}
    clear = {"bg": "#00000000", "color": "#00000000"}
    not_dragging = {"hide_bind": "@drag", "hide_eq": 1}
    # under everything: a tap on empty space lets the picked item go (no buzz)
    widgets = [{"type": "rect", "rect": [0, 0, 1240, 1080], "on_tap": "item_cancel", "haptic": "off"} | clear | on]
    for b, (x, y, w, h) in enumerate(ITEM_PANELS):
        glow = [x - ITEM_GLOW, y - ITEM_GLOW, w + 2 * ITEM_GLOW, h + 2 * ITEM_GLOW]
        bro = "ml"[b]
        widgets += [image(glow, "module:mlb:item/lit", need_bind=f"item.lit.{b}", **not_dragging),
                    image(glow, "module:mlb:item/lit") | dragged(f"item.c{bro}{{i}}"),
                    image([x, y, w, h], src_bind=f"item.panel.{b}") | on,
                    image([x, y + ITEM_ROWS_Y, w, ITEM_ROWS_H], src_bind=f"item.stats.{b}") | on,
                    image([x, y, w, h], "module:mlb:item/shade", need_bind=f"item.shade.{b}", **not_dragging),
                    image([x, y, w, h], "module:mlb:item/shade") | dragged(f"item.x{bro}{{i}}")]
    # the light of a use, under the box (a photo's glow reaches past its panel)
    widgets += item_effects()
    widgets.append(image(ITEM_BOX, src_bind="item.box") | on)
    widgets += slider("item", ITEM_TRACK, ITEM_THUMB, ITEM_PAN)
    grid = {"repeat": ITEM_SLOTS, "repeat_bind": "item.n", "repeat_cols": ITEM_COLS, "repeat_dx": ITEM_PITCH[0],
            "repeat_row_dy": ITEM_PITCH[1], "scroll": "items", "y_bind": "item.scroll"}
    widgets += [
        image(ITEM_CELL, src_bind="item.cell{i}", scale_bind="item.scale{i}", pivot=[ITEM_CELL[2] // 2, ITEM_CELL[3] // 2]) | grid | on,
        # the touch over each cell: a tap picks it, a drag carries it (its own ghost is see-through: the icon follows the finger)
        image(ITEM_CELL, "module:mlb:clear", draggable=True, payload="{i+1}", drag_scale=1, on_tap="item_cell") | grid | on,
    ]
    widgets += [{"type": "rect", "rect": r, "on_tap": f"item_tab_{k}"} | clear | on for k, r in enumerate(ITEM_TABS)]
    # the brothers take taps and drops over their whole panels
    widgets += [{"type": "rect", "rect": r, "on_tap": f"item_bro_{b}", "drop_action": f"item_drop_{b}"} | clear | on
                for b, r in enumerate(ITEM_PANELS)]
    return widgets


def item_bar():
    return [image(ITEM_INFO, src_bind="item.info", need_bind="item.on"),
            # the dragged item's icon under the finger, over everything
            image(ITEM_GHOST, src_bind="item.ghost{i}", x_bind="item.gx", y_bind="item.gy") | dragged("@drag")]


# The field page's Gear section (native/mlb_gear_page.cpp): the brothers' panels with their slots (each one moved by the
# module when it hops, its pictures cross-faded: a worn slot tapped turns red), lit when they can take the picked gear and
# shaded when not (fading), the picked gear's badges round their heads, a landing's puffs; the game's gear box, the owned
# gear as cells and the slider as the Items'; taps and drops on a brother and on each of his slots; a tap anywhere else
# lets an armed slot be. On the bar the picked gear's effect or the guide line, and a word over the box.
GEAR_SLOTS = 80  # native MlbGearPage::Slots
GEAR_SLOT_X, GEAR_SLOT_W, GEAR_SLOT_H = 18, 208, 66  # native MlbItemArt::GearSlotX, GearSlotW, GearSlotH
GEAR_SLOT_Y = [322, 396, 470, 592, 666]  # native MlbItemArt::GearSlotY
GEAR_BADGES_H = 270  # native MlbAssets BadgesH
GEAR_PUFF_X, GEAR_PUFF_W, GEAR_PUFF_H, GEAR_PUFF_FRAMES = 30, 268, 64, 10  # native MlbItemArt::PuffX, PuffW, PuffH, PuffFrames
GEAR_TOAST = [300, 690, 640, 64]  # native GearToastW x GearToastH, centred at the box's foot
GEAR_FADE_MS, GEAR_SLOT_FADE_MS, GEAR_BADGE_MS, GEAR_TOAST_MS = 350, 250, 200, 300  # native MlbGearPage ToastFadeMs
# slot pictures made ahead of a touch (native MlbGearPage: each slot armed or empty, each slot empty, the picked gear in each
# brother's slot): a still widget's new picture that lands late is not drawn until something else repaints it
GEAR_PREFETCH = 17


def gear_dragged(cell_bind):
    return {"repeat": GEAR_SLOTS, "repeat_bind": "gear.n", "pack": True, "need_bind": cell_bind, "hide_bind": "@drag_payload",
            "keep_min": "{i}+1", "keep_max": "{i}+1"}


def gear_section():
    on = {"need_bind": "gear.on"}
    clear = {"bg": "#00000000", "color": "#00000000"}
    not_dragging = {"hide_bind": "@drag", "hide_eq": 1}

    def fade(gate, ms=GEAR_FADE_MS):
        return {"anim": {"bind": gate, "group": gate, "from": "fade", "ms": ms, "easing": "ease_in_out"}}
    # under everything: the pictures made ahead, one pixel each; a tap on empty space lets the picked gear and an armed slot
    # go (no buzz)
    widgets = [image([0, 0, 1, 1], src_bind=f"gear.pre.{i}") | on for i in range(GEAR_PREFETCH)]
    widgets.append({"type": "rect", "rect": [0, 0, 1240, 1080], "on_tap": "gear_cancel", "haptic": "off"} | clear | on)
    for b, (x, y, w, h) in enumerate(ITEM_PANELS):
        glow = [x - ITEM_GLOW, y - ITEM_GLOW, w + 2 * ITEM_GLOW, h + 2 * ITEM_GLOW]
        widgets += [image(glow, "module:mlb:item/lit", **not_dragging) | fade(f"gear.lit.{b}"),
                    image(glow, "module:mlb:item/lit") | gear_dragged(f"gear.c{'ml'[b]}{{i}}"),
                    image([x, y, w, h], src_bind=f"gear.panel.{b}") | on]
    # both brothers' slots as one list (Mario's five, then Luigi's), each placed and moved by the module; a worn slot armed
    # for removal fades to red under its own still red copy (a picture cross-fade stalls on partial redraws)
    widgets.append(image([0, 0, GEAR_SLOT_W, GEAR_SLOT_H], src_bind="gear.slot{i}", x_bind="gear.sx{i}", y_bind="gear.sy{i}") |
                   {"repeat": 10, "repeat_bind": "gear.slots"} | on)
    for b, (x, y, w, h) in enumerate(ITEM_PANELS):
        widgets += [image([x + GEAR_SLOT_X, y + sy, GEAR_SLOT_W, GEAR_SLOT_H], src_bind=f"gear.arm.src.{b}.{k}") | fade(f"gear.arm.{b}.{k}", GEAR_SLOT_FADE_MS)
                    for k, sy in enumerate(GEAR_SLOT_Y)]
    for b, (x, y, w, h) in enumerate(ITEM_PANELS):
        bro = "ml"[b]
        widgets += [image([x + GEAR_SLOT_X - GEAR_PUFF_X, 0, GEAR_PUFF_W, GEAR_PUFF_H], src_bind=f"gear.puff.src.{b}", y_bind=f"gear.puff.y.{b}",
                          need_bind=f"gear.puff.{b}"),
                    image([x, y, w, h], "module:mlb:item/shade", **not_dragging) | fade(f"gear.shade.{b}"),
                    image([x, y, w, h], "module:mlb:item/shade") | gear_dragged(f"gear.x{bro}{{i}}"),
                    image([x, y, w, GEAR_BADGES_H], src_bind=f"gear.badge.src.{b}", **not_dragging) | fade(f"gear.badge.{b}", GEAR_BADGE_MS),
                    image([x, y, w, GEAR_BADGES_H], src_bind=f"gear.b{bro}{{i}}") | gear_dragged(f"gear.h{bro}{{i}}")]
    widgets.append(image(ITEM_BOX, src_bind="gear.box") | on)
    widgets += slider("gear", ITEM_TRACK, ITEM_THUMB, ITEM_PAN)
    grid = {"repeat": GEAR_SLOTS, "repeat_bind": "gear.n", "repeat_cols": ITEM_COLS, "repeat_dx": ITEM_PITCH[0],
            "repeat_row_dy": ITEM_PITCH[1], "scroll": "gear", "y_bind": "gear.scroll"}
    widgets += [
        image(ITEM_CELL, src_bind="gear.cell{i}", scale_bind="gear.scale{i}", pivot=[ITEM_CELL[2] // 2, ITEM_CELL[3] // 2]) | grid | on,
        image(ITEM_CELL, "module:mlb:clear", draggable=True, payload="{i+1}", drag_scale=1, on_tap="gear_cell") | grid | on,
    ]
    widgets += [{"type": "rect", "rect": r, "on_tap": f"gear_tab_{k}"} | clear | on for k, r in enumerate(ITEM_TABS)]
    # the brothers take taps and drops over their whole panels, each slot over its own place
    for b, (x, y, w, h) in enumerate(ITEM_PANELS):
        widgets.append({"type": "rect", "rect": [x, y, w, h], "on_tap": f"gear_bro_{b}", "drop_action": f"gear_drop_{b}"} | clear | on)
        widgets += [{"type": "rect", "rect": [x + GEAR_SLOT_X, y + sy, GEAR_SLOT_W, GEAR_SLOT_H], "on_tap": f"gear_slot_{b}_{k}",
                     "drop_action": f"gear_drop_{b}_{k}"} | clear | on for k, sy in enumerate(GEAR_SLOT_Y)]
    return widgets


def gear_bar():
    return [image(ITEM_INFO, src_bind="gear.info", need_bind="gear.on"),
            image(GEAR_TOAST, src_bind="gear.toast.src", anim={"bind": "gear.toast", "group": "gear.toast", "from": "fade", "ms": GEAR_TOAST_MS}),
            # the dragged gear's icon under the finger, over everything
            image(ITEM_GHOST, src_bind="gear.ghost{i}", x_bind="item.gx", y_bind="item.gy") | gear_dragged("@drag")]


# The field page's Battle Plugs section (native/mlb_plug_page.cpp): the plug box, the owned plugs as cells (a copy each) and
# the slider as the Items'; beside it the Snoutlet's strip with the outlets the game has opened (a picture per count, centred
# on the box's middle), the plugs in them placed and moved by the module (seen-through steps: PLUG_ALPHAS), an armed one
# fading to its red copy, a plug's prongs while it comes in or goes out, the landing's flash, burst and bolts; each outlet's
# row takes taps and drops (the game's hatched shape while a plug hovers it); a tap anywhere else lets the pick and an armed
# outlet go. On the bar the picked (or armed) plug's name, charges and effect, or the guide line; a word over the box.
PLUG_SLOTS = 80  # native MlbPlugPage::Slots
PLUG_BOX = [18, 18, 936, 766]  # native MlbPlugArt::BoxW, BoxH
PLUG_CELL, PLUG_COLS, PLUG_PITCH = [64, 51, 140, 140], 5, (167, 161)  # native MlbPlugPage
PLUG_CLIP = [38, 38, 896, 726]
PLUG_TRACK, PLUG_THUMB, PLUG_PAN = [911, 51, 10, 699], [908, 51, 16, 699], [893, 38, 45, 726]
PLUG_INFO, PLUG_TOAST = [40, 924, 1160, 132], [166, 686, 640, 64]
PLUG_TOAST_MS, PLUG_ARM_MS = 300, 250
# the strip (native MlbPlugArt: StripW, OutletPitch, PlugSeat, PlugBase, PlugW, PlugH, ProngsW; each block's front face and
# socket middle across the strip sheet) at x STRIP_X, centred on y STRIP_MID; an outlet's row reaches the page's edge
STRIP_X, STRIP_MID, STRIP_W, OUTLET_PITCH, OUTLET_ROW_W = 975, 401, 131, 152, 265
PLUG_SEAT, PLUG_BASE, PLUG_W, PLUG_H, PRONGS_W = 110, 17, 168, 134, 40
BLOCK_FRONT = [(14, 192), (261, 437), (514, 687), (763, 939), (1008, 1186)]
BLOCK_SOCKET = [121.5, 359.5, 600, 839.5, 1077.5]
PLUG_X = STRIP_X + PLUG_SEAT - PLUG_BASE
BURST_PX, BOLT_W, BOLT_H, BOLTS = 140, 25, 42, 4
# a picture's see-through steps for the module's fades (native MlbPlugPage Alphas)
PLUG_ALPHAS = [f"#{round(255 * k / 10):02X}FFFFFF" for k in range(11)]
PRONG_STEPS = range(0, 37, 4)  # native MlbPlugArt::ProngsLen, in the page's steps


def strip_top(n):
    return STRIP_MID - round(n * OUTLET_PITCH / 2)


def outlet_mid(n, k):
    # the blocks' front faces side by side, scaled together to n outlets' pitch (native MlbPlugArt::OutletMid)
    first = (5 - n) // 2
    widths = [BLOCK_FRONT[first + j][1] - BLOCK_FRONT[first + j][0] for j in range(n)]
    b = first + k
    return (sum(widths[:k]) + BLOCK_SOCKET[b] - BLOCK_FRONT[b][0]) * n * OUTLET_PITCH / sum(widths)


def plug_dragged(cell_bind):
    return {"repeat": PLUG_SLOTS, "repeat_bind": "plug.n", "pack": True, "need_bind": cell_bind, "hide_bind": "@drag_payload",
            "keep_min": "{i}+1", "keep_max": "{i}+1"}


def ghost_tops():
    return sorted({round(outlet_mid(n, k)) - k * OUTLET_PITCH - PLUG_H // 2 for n in range(1, 6) for k in range(n)})


def plugs_section():
    on = {"need_bind": "plug.on"}
    clear = {"bg": "#00000000", "color": "#00000000"}
    seen = {"tint_colors": PLUG_ALPHAS}
    widgets = [{"type": "rect", "rect": [0, 0, 1240, 1080], "on_tap": "plug_cancel", "haptic": "off"} | clear | on,
               image(PLUG_BOX, "module:mlb:plug/box") | on]
    widgets += slider("plug", PLUG_TRACK, PLUG_THUMB, PLUG_PAN)
    grid = {"repeat": PLUG_SLOTS, "repeat_bind": "plug.n", "repeat_cols": PLUG_COLS, "repeat_dx": PLUG_PITCH[0],
            "repeat_row_dy": PLUG_PITCH[1], "scroll": "plugs", "y_bind": "plug.scroll"}
    widgets += [
        image(PLUG_CELL, src_bind="plug.cell{i}", scale_bind="plug.scale{i}", pivot=[PLUG_CELL[2] // 2, PLUG_CELL[3] // 2]) | grid | on,
        image(PLUG_CELL, "module:mlb:clear", draggable=True, payload="{i+1}", drag_scale=1, on_tap="plug_cell") | grid | on,
    ]
    # the strip with as many outlets as the game opened, each outlet's row a target for taps and drops
    for n in range(1, 6):
        top = strip_top(n)
        widgets.append(image([STRIP_X, top, STRIP_W, n * OUTLET_PITCH], f"module:mlb:plug/strip/{n}", need_bind=f"plug.strip.{n}"))
    # the plugs: placed (and slid) by the module, see-through steps while they come and go
    for k in range(5):
        widgets += [image([0, 0, PRONGS_W, PLUG_H], src_bind=f"plug.pr.src.{k}", x_bind=f"plug.pr.x.{k}", y_bind=f"plug.pr.y.{k}",
                          tint_bind=f"plug.pr.a.{k}", need_bind=f"plug.pr.{k}") | seen,
                    image([0, 0, PLUG_W, PLUG_H], src_bind=f"plug.p.src.{k}", x_bind=f"plug.p.x.{k}", y_bind=f"plug.p.y.{k}",
                          tint_bind=f"plug.p.a.{k}", need_bind=f"plug.p.{k}") | seen]
    # an armed plug's red copy fading in over it, at its outlet's own place (a fade redraws the widget's rect, not a bound one)
    for n in range(1, 6):
        for k in range(n):
            y = strip_top(n) + round(outlet_mid(n, k)) - PLUG_H // 2
            widgets.append(image([PLUG_X, y, PLUG_W, PLUG_H], src_bind=f"plug.arm.src.{k}",
                                 anim={"bind": f"plug.arm.{n}.{k}", "group": f"plug.arm.{n}.{k}", "from": "fade", "ms": PLUG_ARM_MS, "easing": "ease_in_out"}))
    # a landing: the white flash over the plug, the game's burst growing and fading, its bolts flying off
    widgets += [image([PLUG_X, 0, PLUG_W, PLUG_H], "module:mlb:plug/flash", y_bind="plug.fl.y", tint_bind="plug.fl.a", need_bind="plug.fl") | seen,
                image([PLUG_X + PLUG_W // 2 - BURST_PX // 2, 0, BURST_PX, BURST_PX], "module:mlb:plug/burst", y_bind="plug.bu.y", scale_bind="plug.bu.k",
                      pivot=[BURST_PX // 2, BURST_PX // 2], tint_bind="plug.bu.a", need_bind="plug.bu") | seen]
    widgets += [image([0, 0, BOLT_W, BOLT_H], "module:mlb:plug/bolt", x_bind=f"plug.bo.x.{j}", y_bind=f"plug.bo.y.{j}", rotate_bind=f"plug.bo.r.{j}",
                      pivot=[BOLT_W // 2, BOLT_H // 2], tint_bind=f"plug.bo.a.{j}", need_bind=f"plug.bo.{j}") | seen for j in range(BOLTS)]
    for n in range(1, 6):
        top = strip_top(n)
        for k in range(n):
            dy = round(outlet_mid(n, k)) - k * OUTLET_PITCH - PLUG_H // 2
            widgets.append({"type": "rect", "rect": [STRIP_X, top + k * OUTLET_PITCH, OUTLET_ROW_W, OUTLET_PITCH], "on_tap": f"plug_outlet_{k}",
                            "drop_action": f"plug_drop_{k}", "highlight_src": f"module:mlb:plug/ghost/{dy}", "need_bind": f"plug.strip.{n}"} | clear)
    return widgets


def plug_bar():
    return [image(PLUG_INFO, src_bind="plug.info", need_bind="plug.on"),
            image(PLUG_TOAST, src_bind="plug.toast.src", anim={"bind": "plug.toast", "group": "plug.toast", "from": "fade", "ms": PLUG_TOAST_MS}),
            # the dragged plug's icon under the finger, over everything
            image(ITEM_GHOST, src_bind="plug.drag{i}", x_bind="item.gx", y_bind="item.gy") | plug_dragged("@drag")]


# the Missions section (native MlbMissionPage, MlbMissionArt) over the lower bar: the game's list frame with its three
# tabs (All, Started, Cleared) across its top, two columns of quest rows scrolled by the module (a row's picture has room
# for the "new" mark over its top edge), the slider, the empty list's word; the picked quest's info on the bar
MISSION_SLOTS = 80  # native MlbMissionPage::Slots
MISSION_FRAME = [18, 14, 1204, 682]  # native MlbMissionArt::ListW, ListH
MISSION_TABS = [[18 + round(18 + (1204 - 36 - 24) / 3 * k + 12 * k), 14, 381, 76] for k in range(3)]  # TabLeft, TabWidth, BodyY
MISSION_ROW, MISSION_COLS, MISSION_PITCH = [52, 109, 536, 110], 2, (552, 114)  # native RowW x RowPicH; MlbMissionPage Pitch
MISSION_CLIP = [37, 109, 1166, 568]
MISSION_TRACK, MISSION_THUMB, MISSION_PAN = [1163, 127, 10, 540], [1160, 127, 16, 540], [1146, 109, 45, 568]
MISSION_EMPTY, MISSION_INFO = [70, 353, 1100, 80], [24, 812, 1192, 260]  # native EmptyW x EmptyH, InfoW x InfoH


def missions_section():
    on = {"need_bind": "mission.on"}
    clear = {"bg": "#00000000", "color": "#00000000"}
    widgets = [image(MISSION_FRAME, src_bind="mission.frame") | on]
    for k, rect in enumerate(MISSION_TABS):
        widgets += [image(rect, src_bind=f"mission.tab.src.{k}") | on, {"type": "rect", "rect": rect, "on_tap": f"mission_tab_{k}"} | clear | on]
    widgets += slider("mission", MISSION_TRACK, MISSION_THUMB, MISSION_PAN)
    grid = {"repeat": MISSION_SLOTS, "repeat_bind": "mission.n", "repeat_cols": MISSION_COLS, "repeat_dx": MISSION_PITCH[0],
            "repeat_row_dy": MISSION_PITCH[1], "scroll": "missions", "y_bind": "mission.scroll"}
    widgets += [
        image(MISSION_ROW, src_bind="mission.row{i}", scale_bind="mission.scale{i}", pivot=[MISSION_ROW[2] // 2, MISSION_ROW[3] // 2]) | grid | on,
        image(MISSION_ROW, "module:mlb:clear", payload="{i+1}", on_tap="mission_row") | grid | on,
        # published only while the section is up
        image(MISSION_EMPTY, src_bind="mission.empty.src", need_bind="mission.empty"),
    ]
    return widgets


# the Settings section (native MlbSettingsPage, mlb_assets_settings.cpp) on the bar up to the top: the switches' panels side
# by side (the rumble, Luigi's battle button), each with its OFF / ON
SETTINGS_SWITCHES = ("rumble", "luigi")
SETTINGS_PANELS = [[44, 151, 570, 108], [634, 151, 570, 108]]
SETTINGS_BTNS = [[[x + 260, 170, 136, 70], [x + 410, 170, 136, 70]] for x, *_ in SETTINGS_PANELS]
# their touch areas: the panel's height, meeting halfway between OFF and ON, 10 px wider outside
SETTINGS_TAPS = [[[x + 250, y, 153, h], [x + 403, y, 153, h]] for x, y, _, h in SETTINGS_PANELS]
# Hard Mode's panel under them: three columns (340 wide, 30 apart) of six values (native MlbSettingsPage::HardColumn), each
# value touched over half the gaps around it
SETTINGS_HARD = [44, 279, 1160, 760]
SETTINGS_HARD_BTNS = [[[94 + 370 * c, 475 + 92 * k, 320, 72] for k in range(6)] for c in range(3)]
SETTINGS_HARD_TAPS = [[[x - 25, y - 10, w + 50, h + 20] for x, y, w, h in column] for column in SETTINGS_HARD_BTNS]
HARD_BITS = range(9)  # Hard Mode's three values, 3 bits each (native MlbSettingsPage::HardValue)
# each save's own settings (native MlbSaveSettings): whether it has them, Luigi uses B, Hard Mode's nine bits
CFG_SAVES = 6
CFG_BITS = range(11)


def settings_section():
    clear = {"bg": "#00000000", "color": "#00000000"}
    widgets = []
    for w, name in enumerate(SETTINGS_SWITCHES):
        on = {"need_bind": f"settings.on.{w}"}
        widgets.append(image(SETTINGS_PANELS[w], src_bind=f"settings.panel.{w}") | on)
        widgets += [image(rect, src_bind=f"settings.btn.src.{w}.{k}", scale_bind=f"settings.scale.{w}.{k}", pivot=[rect[2] // 2, rect[3] // 2]) | on
                    for k, rect in enumerate(SETTINGS_BTNS[w])]
        widgets += [{"type": "rect", "rect": rect, "on_tap": f"settings_{name}_{k}"} | clear | on for k, rect in enumerate(SETTINGS_TAPS[w])]
    on = {"need_bind": "settings.hard.on"}
    widgets.append(image(SETTINGS_HARD, src_bind="settings.hard.panel") | on)
    widgets += [image(rect, src_bind=f"settings.hard.src.{c}.{k}", scale_bind=f"settings.hard.scale.{c}.{k}", pivot=[rect[2] // 2, rect[3] // 2]) | on
                for c, column in enumerate(SETTINGS_HARD_BTNS) for k, rect in enumerate(column)]
    widgets += [{"type": "rect", "rect": rect, "on_tap": f"settings_hard_{c}_{k}"} | clear | on
                for c, column in enumerate(SETTINGS_HARD_TAPS) for k, rect in enumerate(column)]
    return widgets


def mission_bar():
    return [image(MISSION_INFO, src_bind="mission.info", need_bind="mission.info.on")]


# the ship afloat by heading and its poses, the water under it (still, and the wake's frames sailing and fast), a warp's
# shadow and splash (native MlbAssets chart/ship, chart/water, chart/shadow, chart/splash)
SHIP_POSES = ("stretch", "rebound", "squash", "launch", "air")
WAKE_FRAMES, SPLASH_FRAMES = 4, 4


def ship_pictures():
    pics = [f"module:mlb:chart/ship/{h}" for h in range(4)] + [f"module:mlb:chart/ship/{h}/{p}" for h in range(4) for p in SHIP_POSES]
    pics += [f"module:mlb:chart/water/{h}/still/0" for h in range(4)]
    pics += [f"module:mlb:chart/water/{h}/{s}/{f}" for h in range(4) for s in ("normal", "fast") for f in range(WAKE_FRAMES)]
    return pics + ["module:mlb:chart/shadow"] + [f"module:mlb:chart/splash/{f}" for f in range(SPLASH_FRAMES)]


# pictures the page swaps while it shows: decoded up front so a swap never leaves a blank frame (runtime 22)
def preload():
    arrows = [f"module:mlb:bro/{b}/{d}" for b in "ml" for d in range(32)]
    pins = [f"module:mlb:pin/{k}" for k in ("planted", "picked", "dragged")] + [f"module:mlb:pin/digit/{d}" for d in range(10)]
    pins += [f"module:mlb:btn/pin/base{s}" for s in ("", "/lit", "/off")]
    tabs = [f"module:mlb:tab/body/{d}/{w}" for d in (0, 1) for w in TAB_STEP_WIDTHS] + [f"module:mlb:tab/icon/{k}" for k in range(TABS)]
    items = [f"module:mlb:item/box/{k}" for k in range(4)] + ["module:mlb:item/lit", "module:mlb:item/shade",
                                                              f"module:mlb:item/track/{ITEM_TRACK[3]}", f"module:mlb:item/thumb/{ITEM_THUMB_PX}"]
    items += [f"module:mlb:item/fx/photo/{k}" for k in FX_KINDS] + [f"module:mlb:item/fx/bar/{k}" for k in ("hp", "bp")] + \
        ["module:mlb:item/fx/icon/up"] + [f"module:mlb:item/spark/{k}/photo" for k in FX_KINDS] + [f"module:mlb:item/spark/{k}/stat" for k in FX_KINDS]
    gear = [f"module:mlb:item/gearbox/{k}" for k in range(4)] + [f"module:mlb:item/puff/{f}" for f in range(GEAR_PUFF_FRAMES)]
    plugs = ["module:mlb:plug/box", "module:mlb:plug/flash", "module:mlb:plug/burst", "module:mlb:plug/bolt", f"module:mlb:item/track/{PLUG_TRACK[3]}"]
    plugs += [f"module:mlb:plug/strip/{n}" for n in range(1, 6)] + [f"module:mlb:plug/prongs/{p}" for p in PRONG_STEPS]
    plugs += [f"module:mlb:plug/ghost/{dy}" for dy in ghost_tops()]
    plugs += [f"module:mlb:mission/frame/{k}" for k in range(3)] + [f"module:mlb:item/track/{MISSION_TRACK[3]}"]
    return arrows + pins + tabs + [f"module:mlb:btn/{n}{s}" for n in ("zoom_in", "zoom_out") for s in ("", "/off")] + \
        ship_pictures() + ["module:mlb:chart/frame"] + \
        [f"module:mlb:btn/{k}" for k in ("fast_on", "fast_off", "warp")] + items + gear + plugs


def game_page():
    scrolls = [{"id": k, "rect": ITEM_CLIP, "content_h": ITEM_CLIP[3], "fling": False} for k in ("items", "gear")]
    scrolls.append({"id": "plugs", "rect": PLUG_CLIP, "content_h": PLUG_CLIP[3], "fling": False})
    scrolls.append({"id": "missions", "rect": MISSION_CLIP, "content_h": MISSION_CLIP[3], "fling": False})
    return {"id": "game", "scrolls": scrolls, "widgets": [
        # the main menu's backdrop behind the field and battle pages (module picture, made from the player's dump)
        image([0, 0, 1240, 1080], "module:mlb:bg/menu"),
        # one pixel each under everything: has the runtime make every open tab's name early, which tells the module how
        # wide the tab is when picked
        *[image([0, 0, 1, 1], src_bind=f"tab.name.src.{k}", need_bind=f"tab.on.{k}") for k in range(TABS)],
        *[image([0, 0, 1, 1], src_bind=f"tab.pre.{i}") for i in range(TAB_PREFETCH)],
        *challenge_board(),
        *items_section(),
        *gear_section(),
        *plugs_section(),
        *missions_section(),
        *map_section(),
        *ocean_section(),
        *challenge_info(),
        *item_bar(),
        *gear_bar(),
        *plug_bar(),
        *mission_bar(),
        *settings_section(),
        # scenes and dialogs: the page is greyed out and takes no touches
        {"type": "rect", "rect": [0, 0, 1240, 1080], "bg": VEIL, "color": "#00000000", "input_block": True,
         "anim": {"bind": "game.veil", "group": "game.veil", "from": "fade", "ms": 300}},
        *module_notice(),
    ]}


# the battle page (native mlb_battle_layout.h): the bar and its two buttons, the logbooks, the Battle Plugs button's picture
# (its face, the lit top edge above it, room for its shadow) and its touch area
BATTLE_BAR = [13, 16, 1214, 112]
BATTLE_BTN = 78
BATTLE_PROMPTS = 3  # native MlbAssets::BarPlaces
BATTLE_CARDS = [[40, 146, 572, 700], [628, 146, 572, 700]]
BATTLE_PLUG = [300, 862, 652, 182]
BATTLE_PLUG_TAP = [300, 862, 640, 168]


def battle_page():
    bx, by, bw, bh = BATTLE_BAR
    btn_y = by + (bh - BATTLE_BTN) // 2 - 3
    clear = {"bg": "#00000000", "color": "#00000000"}
    return {"id": "battle", "widgets": [
        image([0, 0, 1240, 1080], "module:mlb:bg/menu"),
        image(BATTLE_BAR, src_bind="battle.bar"),
        # the game's buttons in the bar, pressing themselves (the module places them after their words)
        *[image([bx, btn_y, BATTLE_BTN, BATTLE_BTN], src_bind=f"battle.btn.src.{k}", need_bind=f"battle.btn.on.{k}",
                x_bind=f"battle.btn.x.{k}", y_bind=f"battle.btn.y.{k}", scale_bind=f"battle.btn.scale.{k}",
                pivot=[BATTLE_BTN // 2, BATTLE_BTN // 2]) for k in range(BATTLE_PROMPTS)],
        # the brothers' logbooks, one alone moved to the middle
        *[image(rect, src_bind=f"battle.card.{b}", need_bind=f"battle.card.on.{b}", x_bind=f"battle.card.dx.{b}") for b, rect in enumerate(BATTLE_CARDS)],
        # the Battle Plugs button, only once the brothers' command rings have the block
        image(BATTLE_PLUG, src_bind="battle.plug", scale_bind="battle.plug.scale", pivot=[BATTLE_PLUG[2] // 2, BATTLE_PLUG[3] // 2],
              need_bind="battle.plug.on"),
        {"type": "rect", "rect": BATTLE_PLUG_TAP, "on_tap": "battle_plug", "need_bind": "battle.plug.on"} | clear,
    ]}


LANG_BITS = range(4)  # the language number (native MlbAssets::LanguageIndex, 1..14) in bit flags

# research actions of the module (dev builds only, run from the console: "action <name>")
# ue_ail_<m|l>_<id>: an ailment attached in battle (E_BATTLE_AILMENT_ID: Tumble, Vertigo, Burn, Freeze, Isolated)
RESEARCH_AILMENTS = (1, 3, 4, 6, 10)
RESEARCH_ACTIONS = ["ue_scan", "ue_query", "ue_fps30", "ue_fps60", "ue_fps60v", "ue_shift_far", "ue_framelock_on", "ue_framelock_off", "ue_warp_unlock", "ue_hurt", "ue_one", "ue_give", "ue_gear"] + [f"ue_shift_{n}" for n in (0, 1, 2, 3, 4, 12)]


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("--dev", action="store_true")
    parser.add_argument("--output", type=Path, default=ROOT / "packages" / "MarioAndLuigiBrothership" / "dualscreen" / "manifest.json")
    parser.add_argument("--check", action="store_true", help="compare with the committed manifest (or --output) instead of writing it")
    args = parser.parse_args()
    actions = {f"title_tap_{i}": {"kind": "module", "action": "title_tap", "argument": i} for i in range(len(BUTTONS))}
    # the module asks for one pad button at a time (mlb.want.<b>) and opens the gate mlb.press for that tick
    # (the gold pipe's ZR is held: the game ignores a short press of it)
    actions |= {f"press_{b}": {"kind": "button", "button": pad, "frames": frames, "enabled_bind": f"mlb.want.{b}"}
                for b, pad, frames in (("up", "DUp", 4), ("down", "DDown", 4), ("a", "A", 4), ("y", "Y", 4), ("minus", "Minus", 4), ("zr", "ZR", 24))}
    # the game's language, kept between sessions so the boot's loading screen has its logo: its number (native
    # MlbAssets::LanguageIndex, 1..14) in four persisted bit flags. Each open tick hands the module "lang" (0) and then
    # one "lang_bit" per set bit (the module takes them until it has them); its saves write the bits.
    actions |= {"lang_none": {"kind": "module", "action": "lang", "argument": 0}}
    # the battle page's Battle Plugs button: the module picks the plug command block when the button is live
    actions |= {"battle_plug": {"kind": "module", "action": "battle_plug"}}
    # the Map section: zoom steps (the module frames the view), and the view brought back to the module's
    actions |= {"map_zoom_in": {"kind": "module", "action": "map_zoom", "argument": 1},
                "map_zoom_out": {"kind": "module", "action": "map_zoom", "argument": -1},
                "map_view_reset": {"kind": "view_reset", "view": "field_map", "enabled_bind": "mlb.want.view_reset"}}
    # the section tabs, and the Ocean Map's zoom steps
    actions |= {f"tab_{k}": {"kind": "module", "action": "tab", "argument": k} for k in range(TABS)}
    actions |= {f"chal_{i}": {"kind": "module", "action": "chal", "argument": i} for i in range(CHAL_SLOTS)}
    # the Items section: a category tab, a cell (its payload), a brother, a cell dropped on a brother, a finger on the slider,
    # a tap on empty space
    actions |= {f"item_tab_{k}": {"kind": "module", "action": "item_tab", "argument": k} for k in range(len(ITEM_TABS))}
    actions |= {f"item_bro_{b}": {"kind": "module", "action": "item_bro", "argument": b} for b in range(2)}
    actions |= {f"item_drop_{b}": {"kind": "module", "action": f"item_drop_{b}", "argument": "$payload"} for b in range(2)}
    actions |= {"item_cell": {"kind": "module", "action": "item_cell", "argument": "$payload"},
                "item_pan": {"kind": "module", "action": "item_pan", "argument": "$payload"},
                "item_cancel": {"kind": "module", "action": "item_cancel"}}
    # the Gear section: a tab, a cell (its payload), a brother, a slot (brother * 5 + slot), a cell dropped on a brother or one
    # of his slots, a finger on the slider, a tap anywhere else
    actions |= {f"gear_tab_{k}": {"kind": "module", "action": "gear_tab", "argument": k} for k in range(len(ITEM_TABS))}
    actions |= {f"gear_bro_{b}": {"kind": "module", "action": "gear_bro", "argument": b} for b in range(2)}
    actions |= {f"gear_slot_{b}_{k}": {"kind": "module", "action": "gear_slot", "argument": b * 5 + k} for b in range(2) for k in range(5)}
    actions |= {f"gear_drop_{b}": {"kind": "module", "action": f"gear_drop_{b}", "argument": "$payload"} for b in range(2)}
    actions |= {f"gear_drop_{b}_{k}": {"kind": "module", "action": f"gear_drop_{b}_{k}", "argument": "$payload"} for b in range(2) for k in range(5)}
    actions |= {"gear_cell": {"kind": "module", "action": "gear_cell", "argument": "$payload"},
                "gear_pan": {"kind": "module", "action": "gear_pan", "argument": "$payload"},
                "gear_cancel": {"kind": "module", "action": "gear_cancel"}}
    # the Battle Plugs section: a cell (its payload), an outlet, a cell dropped on an outlet, a finger on the slider, a tap
    # anywhere else
    actions |= {f"plug_outlet_{k}": {"kind": "module", "action": "plug_outlet", "argument": k} for k in range(5)}
    actions |= {f"plug_drop_{k}": {"kind": "module", "action": f"plug_drop_{k}", "argument": "$payload"} for k in range(5)}
    actions |= {"plug_cell": {"kind": "module", "action": "plug_cell", "argument": "$payload"},
                "plug_pan": {"kind": "module", "action": "plug_pan", "argument": "$payload"},
                "plug_cancel": {"kind": "module", "action": "plug_cancel"}}
    # the Missions section: a tab of its list, a row (its payload), a finger on the slider
    actions |= {f"mission_tab_{k}": {"kind": "module", "action": "mission_tab", "argument": k} for k in range(3)}
    actions |= {f"settings_{name}_{k}": {"kind": "module", "action": f"settings_{name}", "argument": k} for name in SETTINGS_SWITCHES for k in range(2)}
    actions |= {f"settings_hard_{c}_{k}": {"kind": "module", "action": "settings_hard", "argument": c * 6 + k}
                for c in range(len(SETTINGS_HARD_BTNS)) for k in range(6)}
    # the earlier global Hard Mode and Luigi's battle button, now only the settings of a save without its own: still handed
    # over as the language, no longer written
    actions |= {"hard_none": {"kind": "module", "action": "hard", "argument": 0}}
    actions |= {f"hard_bit_{k}": {"kind": "module", "action": "hard_bit", "argument": k} for k in HARD_BITS}
    actions |= {"luigi_load_on": {"kind": "module", "action": "luigi", "argument": 1},
                "luigi_load_off": {"kind": "module", "action": "luigi", "argument": 0}}
    # a save of the language writes its flags from the module's values (mlb.set.*)
    saved_flags = [f"mlb.lang.b{k}" for k in LANG_BITS]
    actions |= {"set_" + f[4:].replace(".", "_"): {"kind": "flag", "flag": f, "value": f"$mlb.set.{f[4:]}"} for f in saved_flags}
    # each save's Luigi uses B and Hard Mode (native MlbSaveSettings), eleven bit flags a save: all handed over on every open
    # tick (cfg 0, cfg_bit save * 16 + bit, cfg 1); a save's written while its switch mlb.cfg.sv<save> is on (a rule's
    # value must be a boolean)
    actions |= {"cfg_begin": {"kind": "module", "action": "cfg", "argument": 0},
                "cfg_end": {"kind": "module", "action": "cfg", "argument": 1}}
    actions |= {f"cfg_sv_{v}": {"kind": "flag", "flag": f"mlb.cfg.sv{v}", "value": f"$mlb.cfg.sv.{v}"} for v in range(CFG_SAVES)}
    actions |= {f"cfg_bit_{v}_{k}": {"kind": "module", "action": "cfg_bit", "argument": v * 16 + k} for v in range(CFG_SAVES) for k in CFG_BITS}
    actions |= {f"cfg_save_{v}_{k}": {"kind": "flag", "flag": f"mlb.cfg.{v}.b{k}", "value": f"$mlb.cfg.set.b{k}"}
                for v in range(CFG_SAVES) for k in CFG_BITS}
    cfg_flags = [f"mlb.cfg.{v}.b{k}" for v in range(CFG_SAVES) for k in CFG_BITS]
    actions |= {"mission_row": {"kind": "module", "action": "mission_row", "argument": "$payload"},
                "mission_pan": {"kind": "module", "action": "mission_pan", "argument": "$payload"}}
    actions |= {"chart_zoom_in": {"kind": "module", "action": "chart_zoom", "argument": 1},
                "chart_zoom_out": {"kind": "module", "action": "chart_zoom", "argument": -1},
                "chart_tap": {"kind": "module", "action": "chart_tap"},
                "chart_fast": {"kind": "module", "action": "chart_fast"},
                "chart_warp": {"kind": "module", "action": "chart_warp"},
                "chart_view_reset": {"kind": "view_reset", "view": "ocean_map", "enabled_bind": "mlb.want.chart_reset"}}
    # pins (native MlbMapPins). The runtime's actions carry only constants and the module reads no flags, so values
    # reach it a bit at a time. A drop writes the pin's place into flag mlb.pin.drop; while it is set, pin_at <bit> hands
    # it over, pin_drop ends it and, once the module has it, the flag is cleared. Each open tick lists the saves' flags
    # that hold pins (pin_nz between pin_dir 0 and 1); pin_rd <bit> hands over the one the module asks for (pin.s, pin.k;
    # pin_rd 64 ends it). A save's 50 flags are written from the module's words while its switch mlb.pin.sv<slot> is on.
    # A tap on the map is pin_tap (the module reads its place).
    actions |= {"pin_drop": {"kind": "flag", "flag": "mlb.pin.drop", "value": "$pin.at"},
                "pin_tap": {"kind": "module", "action": "pin_tap"},
                "pin_dp_end": {"kind": "module", "action": "pin_drop", "argument": 0},
                "pin_dp_clear": {"kind": "flag", "flag": "mlb.pin.drop", "value": 0, "enabled_bind": "mlb.want.drop_clear"},
                "pin_rdm": {"kind": "flag", "flag": "mlb.pin.rdm", "value": "$mlb.want.pin_read"},
                "pin_rd_end": {"kind": "module", "action": "pin_rd", "argument": 64},
                "pin_dir_begin": {"kind": "module", "action": "pin_dir", "argument": 0},
                "pin_dir_end": {"kind": "module", "action": "pin_dir", "argument": 1}}
    actions |= {f"pin_at_{b}": {"kind": "module", "action": "pin_at", "argument": b, "enabled_bind": f"pin.at.b{b}"} for b in range(AT_BITS)}
    actions |= {f"pin_rd_{b}": {"kind": "module", "action": "pin_rd", "argument": b, "enabled_bind": f"pin.rd.b{b}"} for b in range(READ_BITS)}
    for slot in range(PIN_SAVES):
        actions |= {f"pin_sv_{slot}": {"kind": "flag", "flag": f"mlb.pin.sv{slot}", "value": f"$mlb.pin.sv.{slot}"}}
        actions |= {f"pin_save_{slot}_{k}": {"kind": "flag", "flag": f"mlb.pin.{slot}.{k}", "value": f"$mlb.pin.word.{k}"}
                    for k in range(PIN_WORDS)}
        actions |= {f"pin_nz_{slot}_{k}": {"kind": "module", "action": "pin_nz", "argument": slot * PIN_WORDS + k} for k in range(PIN_WORDS)}
    pin_flags = [f"mlb.pin.{slot}.{k}" for slot in range(PIN_SAVES) for k in range(PIN_WORDS)]
    pin_switches = ["mlb.pin.drop", "mlb.pin.rdm"] + [f"mlb.pin.sv{slot}" for slot in range(PIN_SAVES)]
    actions |= {f"lang_bit_{k}": {"kind": "module", "action": "lang_bit", "argument": k} for k in LANG_BITS}
    # Every refused action and every flag action run logs a line, and a rule whose own flag does not match is skipped
    # silently: the groups the module asks for now and then stay behind switch flags (the pad buttons and view resets,
    # the settings' saves, the pins' switches), each set at the start of every open tick from the module's wish.
    # Module actions it takes log nothing: the settings it reads at start come every open tick.
    switches = ("act", "save", "pin")
    actions |= {f"sw_{s}": {"kind": "flag", "flag": f"mlb.sw.{s}", "value": f"$mlb.want.{s}"} for s in switches}
    rule = lambda action, flag=None, value=True: {"action": action, "every_ms": 16} | ({"flag": flag, "value": value} if flag else {})
    if args.dev:
        actions |= {a: {"kind": "module", "action": a} for a in RESEARCH_ACTIONS}
        actions |= {f"ue_ail_{b}_{i}": {"kind": "module", "action": "ue_ail", "argument": k << 8 | i}
                    for k, b in enumerate("ml") for i in RESEARCH_AILMENTS}
    manifest = {
        "format": 1,
        "title_id": "01006D0017F7A000",
        "name": "Mario & Luigi: Brothership dual screen",
        "min_runtime": 22,
        "requires_module": True,
        # the build the module supports (eden-duo-companions' build_release.sh reads it; the packager pins the libraries)
        "module": {"abi": 1, "build_ids": [BUILD_ID]},
        # the drift system's hook (tools/gen_load_plan.py): the game's own route and warp requests
        "load_plan": "loadplan/<build>.json",
        "canvas_w": 1240,
        "canvas_h": 1080,
        "background": PAPER,
        "actions": actions,
        # the periodic rules run only while the module asks for one of them (mlb.press) or a dropped pin waits
        "derived": [{"name": "mlb.gate", "expr": "mlb.press || @flag:mlb.pin.drop"},
                    {"name": "pin.ghost_x", "expr": f"@drag_x - {DRAGGED_PIN[0] // 2}"},
                    {"name": "pin.ghost_y", "expr": f"@drag_y - {DRAGGED_PIN[1]}"},
                    {"name": "item.gx", "expr": f"@drag_x - {ITEM_GHOST_PX // 2}"},
                    {"name": "item.gy", "expr": f"@drag_y - {ITEM_GHOST_PX + ITEM_GHOST_LIFT}"}] + pin_derived(),
        "enforce_gate": {"point": "mlb.gate", "max": 1},
        # the switches first, then what they let through
        "enforce": [rule(f"sw_{s}") for s in switches] +
                   [rule("lang_none")] + [rule(f"lang_bit_{k}", f"mlb.lang.b{k}") for k in LANG_BITS] +
                   [rule("luigi_load_on", "mlb.luigi_b"), rule("luigi_load_off", "mlb.luigi_b", False)] +
                   [rule("hard_none")] + [rule(f"hard_bit_{k}", f"mlb.hard.b{k}") for k in HARD_BITS] +
                   [rule("cfg_begin")] + [rule(f"cfg_bit_{v}_{k}", f"mlb.cfg.{v}.b{k}") for v in range(CFG_SAVES) for k in CFG_BITS] + [rule("cfg_end")] +
                   [rule(a, "mlb.sw.act") for a in ("press_up", "press_down", "press_a", "press_y", "press_minus", "press_zr", "map_view_reset", "chart_view_reset")] +
                   [rule("set_" + f[4:].replace(".", "_"), "mlb.sw.save") for f in saved_flags] +
                   [rule(f"cfg_sv_{v}", "mlb.sw.save") for v in range(CFG_SAVES)] +
                   [rule(f"cfg_save_{v}_{k}", f"mlb.cfg.sv{v}") for v in range(CFG_SAVES) for k in CFG_BITS] +
                   [rule("pin_rdm", "mlb.sw.pin")] + [rule(f"pin_sv_{slot}", "mlb.sw.pin") for slot in range(PIN_SAVES)] +
                   [rule(f"pin_at_{b}", "mlb.pin.drop") for b in range(AT_BITS)] + [rule("pin_dp_end", "mlb.pin.drop"), rule("pin_dp_clear", "mlb.pin.drop")] +
                   [rule(f"pin_rd_{b}", "mlb.pin.rdm") for b in range(READ_BITS)] + [rule("pin_rd_end", "mlb.pin.rdm")] +
                   [rule(f"pin_save_{slot}_{k}", f"mlb.pin.sv{slot}") for slot in range(PIN_SAVES) for k in range(PIN_WORDS)] +
                   # after the saves, so the list shows the flags as they now are
                   [rule("pin_dir_begin")] + [rule(f"pin_nz_{slot}_{k}", f"mlb.pin.{slot}.{k}") for slot in range(PIN_SAVES) for k in range(PIN_WORDS)] +
                   [rule("pin_dir_end")],
        "flags": {f"mlb.lang.b{k}": 0 for k in LANG_BITS} | {f: 0 for f in pin_flags + pin_switches} | {"mlb.luigi_b": 0} |
                 {f"mlb.hard.b{k}": 0 for k in HARD_BITS} | {f"mlb.sw.{s}": 0 for s in switches} | {f: 0 for f in cfg_flags} | {f"mlb.cfg.sv{v}": 0 for v in range(CFG_SAVES)},
        "persist_flags": [f"mlb.lang.b{k}" for k in LANG_BITS] + pin_flags + ["mlb.luigi_b"] + [f"mlb.hard.b{k}" for k in HARD_BITS] + cfg_flags,
        # one point names the page (module: title before battle before game), each value going to its page one way only
        "page_binds": [{"point": "page.show", "equals": v, "when_equal": {"page": page, "transition": "fade", "duration_ms": 250}}
                       for v, page in ((1, "title"), (2, "battle"), (0, "game"))],
        "map": {"areas": map_area() | ocean_area()},
        "preload": preload(),
        "pages": [title_page(), game_page(), battle_page()],
    }
    sys.path.insert(0, str(ROOT / "tools" / "wide_layout"))
    from add_wide_layout import apply_wide_layout
    manifest = apply_wide_layout("MarioAndLuigiBrothership", manifest)
    out = args.output
    text = json.dumps(manifest, indent=1, ensure_ascii=False) + "\n"
    if args.check:
        if not out.is_file() or out.read_bytes() != text.encode("utf-8"):
            sys.exit(f"out of date (run tools/mlb/gen_manifest.py): {out}")
        print(f"{out.name} is up to date")
        return
    out.write_text(text, encoding="utf-8")
    print(out)


if __name__ == "__main__":
    main()
