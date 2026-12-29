#!/usr/bin/env python3
# SPDX-FileCopyrightText: Copyright 2026 Daniel Vergara
# SPDX-License-Identifier: GPL-3.0-or-later
"""Generates packages/FinalFantasyResonance/dualscreen/manifest.json.
The module draws every page (ffr_pages.cpp); the manifest shows that picture and places invisible tap areas
whose rectangles follow the layout constants in ffr_pages.h."""
import json
import os

W, H, TAB_Y, HEADER_H = 1240, 1080, 968, 112
CARD_Y, CARD_H, CARD_GAP = 120, 188, 6
ROW_Y, ROW_H, ROWS = 222, 84, 7
MAP = [30, HEADER_H + 16, W - 60, TAB_Y - (HEADER_H + 16) - 16]  # kMapX, kMapY, kMapW, kMapH
TOWN_N, WORLD_N, MAX_ICONS, MAX_GOALS = 4096, 4096, 64, 16
# The town picture reaches TOWN_PAD past the capture's square on the left and right (the menu background), so a view as wide as
# the widget (1180 x 824) never runs off it: keep in step with kTownPad in the module.
TOWN_PAD = 904
TILE_LEVELS, TILES_PER_LEVEL = range(0, 9), 20  # the world map's land (kTileLv0, kTileLevels, kTilesPerLv)
AREA_SIZES, AREAS_PER_CLASS = [1024, 512, 256], 6  # kAreaSizes, kAreasPerClass in the module
BUTTONS = {"a": "A", "b": "B", "up": "DUp", "down": "DDown", "left": "DLeft", "right": "DRight",
           "minus": "Minus", "zl": "ZL", "r": "R", "rs": "StickR"}  # (Minus, ZL, R: a fast travel through the game's world map; StickR:
# the game's minimap switch in the field)
MAX_MARKS = 128  # the world map's places (kMaxMarks): the game's own, then the catalog's when Places spoilers are on
# The map's spoilers (ffr_pages.h kSpoilerRows, in order): a persisted flag each, off unless the player turns it on
SPOILERS = ["ffr.reveal_places", "ffr.reveal_treasure", "ffr.reveal_shards", "ffr.reveal_crystals", "ffr.reveal_collected"]
# The pickups' pins (kMaxLoot), in each map's "lm" group after the places' slots (a tap's slot tells the module which was tapped)
MAX_LOOT = 128
MAX_DOTS = 256  # a town's people to talk to (kMaxDots; the host draws up to 4096 slots of a group)
CURSOR = 120  # the world map's cursor picture (cur:0 / cur:1 in the module)
MAX_DWELLINGS = 24  # the world map's spots: dwellings, marked points, doors, the airship (kMaxDwellings)


TAP_PAD = 12  # kTapPad: the finger's room above and below a button


def finger(widgets, actions, derived):
    """Makes the tap areas forgive a finger that rolls. The host makes no tap of one that moved more than 12 px (under a millimetre):
    a plain button gets a drop place of its own size and an unseen handle to drag, so a press that lifts anywhere on the button it
    landed on still counts; an area whose tap point the module reads ("$tap") gets an unseen pan_zoom rect, whose live finger
    (@view_touch_*) the module follows (StepTouch). Neither draws anything, and the tap areas themselves stay as they were, on top."""

    out, pads, blank = [], {}, "#00000000"
    for w in widgets:
        name, roll = w.get("on_tap"), w.pop("roll", True)
        if name and roll and w["type"] == "rect":
            gate = {"need_bind": w["need_bind"]} if "need_bind" in w else {}
            if w.get("payload") == "$tap":
                pads[name] = n = pads.get(name, 0) + 1
                many = sum(v.get("on_tap") == name for v in widgets) > 1
                out.append({"type": "rect", "id": f"ffr_touch_{name}{n if many else ''}", "rect": w["rect"], "color": blank, "pan_zoom": True, **gate})
            elif "payload" not in w and "on_swipe_up" not in w:
                n = sum("draggable" in v for v in out) + 1
                drop = f"{name}_lift{n}"
                derived.append({"name": f"ffr.lift.{n}", "cmp": "eq", "a": "@drag_payload", "b": n})
                actions[drop] = {**actions[name], "enabled_bind": f"ffr.lift.{n}"}
                haptic = {"haptic": w["haptic"]} if "haptic" in w else {}
                out.append({"type": "rect", "rect": w["rect"], "color": blank, "drop_action": drop, **gate, **haptic})
                out.append({"type": "rect", "rect": w["rect"], "color": blank, "draggable": True, "drag_scale": 1.0, "payload": str(n), **gate, "haptic": "off"})
        out.append(w)
    return out


def tap(rect, action, need=None, **extra):
    w = {"type": "rect", "rect": rect, "color": "#00000000", "on_tap": action}
    if need:
        w["need_bind"] = need
    w.update(extra)
    return w


def main():
    derived = []  # the host's computed values (the Logs' Latest)
    resets = []  # the map views' home resets and the saved minimap choice, run by the module (enforce)
    actions, widgets = {}, [{"type": "image", "rect": [0, 0, W, H], "src_bind": "ffr.page", "src_hold": True}]
    TABS = 6  # kTabCount
    for i in range(TABS):
        actions[f"tab{i}"] = {"kind": "module", "action": "tab", "argument": i}
        # Map, Party, Items, Quests, Bestiary; none in a battle (it takes the whole screen). Map: only with a map picture
        widgets.append(tap([i * W // TABS, TAB_Y, (i + 1) * W // TABS - i * W // TABS, H - TAB_Y], f"tab{i}", "ffr.map_tab" if i == 0 else "ffr.tabs"))
    party_cards = 4
    actions["party_next"] = {"kind": "module", "action": "party_page", "argument": 1}
    actions["party_previous"] = {"kind": "module", "action": "party_page", "argument": -1}
    for i in range(party_cards):
        actions[f"member{i}"] = {"kind": "module", "action": "member", "argument": i}
        widgets.append(tap([30, CARD_Y + i * (CARD_H + CARD_GAP), W - 60, CARD_H], f"member{i}", "ffr.party_list",
                           on_swipe_up="party_next", on_swipe_down="party_previous"))
    footer = CARD_Y + (party_cards - 1) * (CARD_H + CARD_GAP) + CARD_H
    widgets.append(tap([30, footer, 300, TAB_Y - footer], "party_previous", "ffr.party_list"))
    widgets.append(tap([W - 330, footer, 300, TAB_Y - footer], "party_next", "ffr.party_list"))
    actions["back"] = {"kind": "module", "action": "back", "argument": 0}
    widgets.append(tap([0, 112, W, TAB_Y - 112], "back", "ffr.party_detail", roll=False))
    # The live map: one widget for a town or dungeon capture, one for the world map's islands. The module publishes the
    # player every tick (ffr.map.px / py / yaw), the view around them (ffr.map.vx0 ..) and the pictures as module keys; drag and
    # pinch look around.
    for name, area, gate in (("ffr_town_map", "ffr_town", "ffr.map.town"), ("ffr_world_map", "ffr_world", "ffr.map.world")):
        w = {"type": "map", "id": name, "rect": MAP, "area": area, "area_label": False, "pan_zoom": True,
             "min_zoom": 0.6, "max_zoom": 10, "need_bind": gate, "bg": "#FF0A131B",
             "marker_x_bind": "ffr.map.px", "marker_y_bind": "ffr.map.py", "marker_rotate_bind": "ffr.map.yaw",
             "marker_src": "module:ffr:ui:Icon/MAP/ICON_MAP_Player", "marker_size": [64, 64],
             "view_rect_x0_bind": "ffr.map.vx0", "view_rect_y0_bind": "ffr.map.vy0",
             "view_rect_x1_bind": "ffr.map.vx1", "view_rect_y1_bind": "ffr.map.vy1", "view_rect_pad": 0}
        # a place or a pickup tapped: its card (the module), from the "lm" group only
        w.update({"on_marker_tap": "mark", "marker_tap_groups": ["lm"], "marker_hit_px": 60})
        if area == "ffr_town":
            w["image_bind"] = "ffr.map.base"
            # The game's menu art fixed behind the map (the capture picture is transparent around the area): only the map moves
            # when it follows the player, and the art always fills the widget. A see-through bg keeps the host drawing it.
            w["bg"] = "#00000000"
        else:
            # The world's ocean fixed behind the map the same way: only the islands and markers move and zoom, and the ocean
            # stays sharp at any zoom
            w["bg"] = "#00000000"
            widgets.append({"type": "image", "rect": MAP, "src": f"module:ffr:sea:{MAP[2]}x{MAP[3]}", "need_bind": gate})
        widgets.append(w)
        if area == "ffr_world":
            # The cursor in the middle of the world map while the player looks around (the module: ffr.map.cur_free). Once it is
            # close to a place it snaps onto it instead (the module's "cur" marker) and opens that place's card.
            widgets.append({"type": "image", "rect": [MAP[0] + MAP[2] // 2 - CURSOR // 2, MAP[1] + MAP[3] // 2 - CURSOR // 2, CURSOR, CURSOR],
                            "src": "module:ffr:cur:0", "need_bind": "ffr.map.cur_free"})
        # The buttons. While the map follows the player (the view at home: ffr.map.<kind>_follow), + and - set the module's own
        # zoom, and the map keeps following at it. Once the player drags or pinches to look around (ffr.map.<kind>_look), they
        # zoom that view, as a pinch would. Home has the host send its view home (an enforce rule on ffr.map.<kind>_reset): the
        # map follows the player again at the module's zoom (a pinch is let go, so the map eases home in one move).
        bx = MAP[0] + MAP[2] - 16 - 88
        kind = "world" if area == "ffr_world" else "town"
        for key, factor, y in (("in", 1.25, MAP[1] + 16), ("out", 0.8, MAP[1] + 120), ("home", 0, MAP[1] + MAP[3] - 104)):
            act = f"{name}_{key}"
            if key == "home":  # lit while the map follows the player, dim once they look around (a tap brings it back)
                widgets.append({"type": "image", "rect": [bx, y, 88, 88], "src": "module:ffr:btn:home_on", "need_bind": f"ffr.map.{kind}_follow"})
                widgets.append({"type": "image", "rect": [bx, y, 88, 88], "src": "module:ffr:btn:home", "need_bind": f"ffr.map.{kind}_look"})
            else:
                widgets.append({"type": "image", "rect": [bx, y, 88, 88], "src": f"module:ffr:btn:{key}", "need_bind": gate})
            if key == "home":
                actions[act] = {"kind": "module", "action": "home", "argument": 0}
                actions[act + "_reset"] = {"kind": "view_reset", "view": name, "enabled_bind": f"ffr.map.{kind}_reset"}
                resets.append({"action": act + "_reset", "every_ms": 1})
                widgets.append(tap([bx - 6, y - 6, 100, 100], act, gate, haptic="light"))
                continue
            actions[act] = {"kind": "module", "action": "zoom", "argument": 1 if factor > 1 else -1}
            actions[act + "_look"] = {"kind": "view_zoom_step", "view": name, "factor": factor}
            widgets.append(tap([bx - 6, y - 6, 100, 100], act, f"ffr.map.{kind}_follow", haptic="light"))
            widgets.append(tap([bx - 6, y - 6, 100, 100], act + "_look", f"ffr.map.{kind}_look", haptic="light"))
    # The game's minimap on the top screen: its own switch (RS, the right stick's click, in the field), as it stands; a tap has the module press RS for the
    # player once the field is free, so the two never disagree. Under the zoom buttons.
    hx, hy = MAP[0] + MAP[2] - 16 - 88, MAP[1] + 240
    widgets.append({"type": "image", "rect": [hx, hy, 88, 88], "src_bind": "ffr.map.hud_src", "need_bind": "ffr.map.hud"})
    actions["hud"] = {"kind": "module", "action": "hud", "argument": 0}
    widgets.append(tap([hx - 6, hy - 6, 100, 100], "hud", "ffr.map.hud_tap", haptic="light"))
    # The choice (hidden or shown) is a persisted flag the module sets, by RS too (enforce rules, gated like its presses)
    for i, key in enumerate(("shown", "hidden")):
        actions[f"hud_keep_{key}"] = {"kind": "flag", "flag": "ffr.hide_minimap", "value": i, "enabled_bind": f"ffr.map.hud_keep_{key}"}
        resets.append({"action": f"hud_keep_{key}", "every_ms": 1})
    # The scope switch in a town or dungeon: World > the place (a breadcrumb; the shown one in gold), Back while the world shows,
    # and the card of a place tapped on the world map: Fast Travel, Cancel while it runs; elsewhere on the card closes it
    actions["mark"] = {"kind": "module", "action": "mark", "argument": "$payload"}
    actions["mark_close"] = {"kind": "module", "action": "mark", "argument": -1}
    actions["scope_world"] = {"kind": "module", "action": "scope", "argument": 1}
    actions["scope_here"] = {"kind": "module", "action": "scope", "argument": 0}
    actions["travel"] = {"kind": "module", "action": "travel", "argument": 0}
    actions["travel_cancel"] = {"kind": "module", "action": "travel_cancel", "argument": 0}
    sx, sy = MAP[0] + 16, MAP[1] + 16
    widgets.append({"type": "image", "rect": [sx, sy, 560, 84], "src_bind": "ffr.map.scope_src", "need_bind": "ffr.map.scope"})
    widgets.append(tap([sx - 6, sy - 8, 196 + 16, 100], "scope_world", "ffr.map.scope", haptic="light"))
    widgets.append(tap([sx + 210, sy - 8, 560 - 204, 100], "scope_here", "ffr.map.scope", haptic="light"))
    by = MAP[1] + MAP[3] - 16 - 88
    widgets.append({"type": "image", "rect": [sx, by, 420, 88], "src_bind": "ffr.map.back_src", "need_bind": "ffr.map.back"})
    widgets.append(tap([sx - 6, by - 8, 432, 104], "scope_here", "ffr.map.back", haptic="light"))
    cw, ch = 620, 124
    cx, cy = MAP[0] + 440, MAP[1] + MAP[3] - 16 - ch  # between Back (left) and Home (right)
    widgets.append({"type": "image", "rect": [cx, cy, cw, ch], "src_bind": "ffr.map.card_src", "need_bind": "ffr.map.card"})
    # what the place holds that the map shows (its spoilers on, or collected): a row over its card, a button all of it (kInsideBarH)
    BAR = 84
    widgets.append({"type": "image", "rect": [cx, cy - BAR, cw, BAR], "src_bind": "ffr.map.inside_src", "need_bind": "ffr.map.card_inside"})
    actions["inside"] = {"kind": "module", "action": "inside", "argument": 0}
    widgets.append(tap([cx, cy - BAR, cw, BAR], "inside", "ffr.map.card_inside", haptic="light"))
    # Its list above (the module's kInside*): the place's contents, a row each (and each section's heading) in the host's own scroll
    # region under the panel's header; the map's drags held as the drawers' are
    IX, IY, IW = cx, MAP[1] + 114, cw
    IH, IHEAD, IROW, IMAX = cy - BAR - 8 - IY, 76, 80, 48
    widgets.append({"type": "image", "rect": [IX, IY, IW, IH], "src_bind": "ffr.map.in_src", "need_bind": "ffr.map.in_open"})
    # a list that fits: the panel as tall as its rows, at the foot of the square (the module draws them in it); its drags held there.
    # A row tapped (the module finds it from the point): its floor's preview
    actions["intap"] = {"kind": "module", "action": "intap", "argument": "$payload"}
    actions["inrow"] = {"kind": "module", "action": "inrow", "argument": "$payload"}
    actions["inview"] = {"kind": "module", "action": "inview", "argument": "$payload"}
    for r in range(1, (IH - IHEAD - 2) // IROW + 1):
        ph = min(IH, IHEAD + r * IROW + 8)
        widgets.append({"type": "rect", "rect": [IX, IY + IH - ph, IW, ph], "color": "#00000000", "need_bind": f"ffr.map.in_fit{r}", "input_block": True})
        widgets.append(tap([IX, IY + IH - ph + IHEAD, IW, r * IROW], "intap", f"ffr.map.in_fit{r}", payload="$tap", haptic="light"))
    # a floor's preview in the list's place (the module's inv: picture, kPreview*): Back, the previous and next pickup
    widgets.append({"type": "rect", "rect": [IX, IY, IW, IH], "color": "#00000000", "need_bind": "ffr.map.in_view", "input_block": True})
    widgets.append(tap([IX, IY, IW, IH], "inview", "ffr.map.in_view", payload="$tap", haptic="light"))
    widgets.append({"type": "rect", "rect": [IX, IY, IW, IHEAD], "color": "#00000000", "need_bind": "ffr.map.in_more", "input_block": True})
    widgets.append({"type": "image", "rect": [IX + 2, IY + IHEAD, IW - 4, IROW], "src_bind": "ffr.map.in.row{i}", "src_hold": False,
                    "need_bind": "ffr.map.in_open", "repeat": IMAX, "repeat_bind": "ffr.map.in.n", "repeat_dy": IROW, "id": "ffr_in_{i}",
                    "scroll": {"id": "ffr.map.in", "rect": [IX + 2, IY + IHEAD, IW - 4, IH - IHEAD - 2], "row_h": IROW,
                               "count_bind": "ffr.map.in.n", "reset_bind": "ffr.map.in_reset", "show_bind": "ffr.map.in_open", "fling": True,
                               "bar": "#FFE0B860", "bar_track": "#40FFFFFF", "bar_w": 6}, "on_tap": "inrow", "payload": "{i}"})
    widgets.append(tap([cx, cy, cw - 224, ch], "mark_close", "ffr.map.card"))
    widgets.append(tap([cx + cw - 224, cy, 224, ch], "travel", "ffr.map.card_go", haptic="light"))
    widgets.append(tap([cx + cw - 224, cy, 224, ch], "travel_cancel", "ffr.map.card_cancel", haptic="light"))
    # The drawers over the live map (ffr_pages.h kHandle*, kDrawer*): a handle at the middle of each edge, only with something in it,
    # opens or closes its panel; the monsters seen on the map shown (left: a row tapped opens its Bestiary card), their loot (right).
    # Each panel's rows, a module picture each, lie in the host's own scroll region under its header (kDrawerListY, kDrawerRowW,
    # kDrawerListH), every one in reach; another map or a drawer opened back to the top (ffr.map.drawer_reset). The map's drags
    # under a panel: held by the whole panel while its list fits (a region that fits takes no drag), by its header alone while the
    # list scrolls (an input_block over the region would take its drags too)
    HW, HH, HY = 72, 128, MAP[1] + MAP[3] // 2 - 64
    DW, DY, DH, DHEAD, DROW_H, DMAX_ROWS = 440, MAP[1] + 108, 564, 56, 92, 64
    DLX, DRX = MAP[0] + HW + 6, MAP[0] + MAP[2] - 118 - DW
    actions["mrow"] = {"kind": "module", "action": "mrow", "argument": "$payload"}
    for i, (key, hx, dx) in enumerate((("dm", MAP[0], DLX), ("dl", MAP[0] + MAP[2] - HW, DRX))):
        actions[f"drawer{i}"] = {"kind": "module", "action": "drawer", "argument": i}
        gate = f"ffr.map.{key}_open"
        widgets.append({"type": "image", "rect": [dx, DY, DW, DH], "src_bind": f"ffr.map.{key}_src", "need_bind": gate})
        widgets.append({"type": "rect", "rect": [dx, DY, DW, DH], "color": "#00000000", "need_bind": f"ffr.map.{key}_fit", "input_block": True})
        widgets.append({"type": "rect", "rect": [dx, DY, DW, DHEAD], "color": "#00000000", "need_bind": f"ffr.map.{key}_more", "input_block": True})
        rows = {"type": "image", "rect": [dx + 2, DY + DHEAD, DW - 4, DROW_H], "src_bind": f"ffr.map.{key}.row{{i}}", "src_hold": False,
                "need_bind": gate, "repeat": DMAX_ROWS, "repeat_bind": f"ffr.map.{key}.n", "repeat_dy": DROW_H, "id": f"ffr_{key}_{{i}}",
                "scroll": {"id": f"ffr.map.{key}", "rect": [dx + 2, DY + DHEAD, DW - 4, DH - DHEAD - 2], "row_h": DROW_H,
                           "count_bind": f"ffr.map.{key}.n", "reset_bind": "ffr.map.drawer_reset", "show_bind": gate, "fling": True,
                           "bar": "#FFE0B860", "bar_track": "#40FFFFFF", "bar_w": 6}}
        if key == "dm":
            rows.update(on_tap="mrow", payload="{i}")
        widgets.append(rows)
        widgets.append({"type": "image", "rect": [hx, HY, HW, HH], "src_bind": f"ffr.map.{key}h_src", "need_bind": f"ffr.map.{key}"})
        widgets.append(tap([hx - 6 if i else hx, HY - 24, HW + 6, HH + 48], f"drawer{i}", f"ffr.map.{key}", haptic="light"))
    # The map's two switches above Home (ffr_pages.h kToggle*), each a persisted flag (on: its markers hidden, the module publishes
    # none of them): Quests (the objectives, the quest givers, the edge arrows), under it Interactive (the minimap's icons, the people,
    # the world's pins, spots and circles). Both on: the player and the land alone.
    MS = 88
    MX, MY = MAP[0] + MAP[2] - 16 - MS, MAP[1] + MAP[3] - 104 - 98
    for name, y in (("hide_quests", MY - 98), ("hide_interactive", MY)):
        actions[name] = {"kind": "flag", "flag": f"ffr.{name}"}
        widgets.append({"type": "image", "rect": [MX, y, MS, MS], "src_bind": f"ffr.map.{name}_src", "need_bind": "ffr.map.toggles"})
        widgets.append(tap([MX - 6, y - 6, MS + 12, MS + 4], name, "ffr.map.toggles", haptic="light"))
    # The Spoilers switch left of zoom-in (ffr_pages.h kSpoilBtn*), and its panel under it (kSpoil*): a row per spoiler, its tap
    # toggling that persisted flag (the module reads the flags every sample). The panel holds the map's drags while it is open.
    SPB_X, SPB_Y = MX - 98, MAP[1] + 16
    SP_W, SP_HEAD, SP_ROW = 500, 88, 96
    SP_X, SP_Y, SP_H = MX - 10 - SP_W, SPB_Y + MS + 10, SP_HEAD + len(SPOILERS) * SP_ROW + 12
    actions["spoil"] = {"kind": "module", "action": "spoil", "argument": 0}
    widgets.append({"type": "image", "rect": [SPB_X, SPB_Y, MS, MS], "src_bind": "ffr.map.spoil_src", "need_bind": "ffr.map.spoil"})
    widgets.append(tap([SPB_X - 6, SPB_Y - 6, MS + 10, MS + 12], "spoil", "ffr.map.spoil", haptic="light"))
    widgets.append({"type": "image", "rect": [SP_X, SP_Y, SP_W, SP_H], "src_bind": "ffr.map.spoil_panel_src", "need_bind": "ffr.map.spoil_open"})
    widgets.append({"type": "rect", "rect": [SP_X, SP_Y, SP_W, SP_H], "color": "#00000000", "need_bind": "ffr.map.spoil_open", "input_block": True})
    for i, flag in enumerate(SPOILERS):
        name = "reveal_" + flag.split("reveal_")[1]
        actions[name] = {"kind": "flag", "flag": flag}
        widgets.append(tap([SP_X, SP_Y + SP_HEAD + i * SP_ROW, SP_W, SP_ROW], name, "ffr.map.spoil_open", haptic="light"))
    # The Search button left of Spoilers, and its panel over the map's left while open (ffr_map_search.h kSearch*): one picture
    # with its own keyboard, the module hit-testing the tap point (the host has no text input). It holds the map's drags.
    SB_X = SPB_X - 98
    SR_X, SR_Y, SR_W, SR_H = MAP[0] + 16, MAP[1] + 8, 944, 808
    actions["search"] = {"kind": "module", "action": "search", "argument": 0}
    actions["stap"] = {"kind": "module", "action": "stap", "argument": "$payload"}
    widgets.append({"type": "image", "rect": [SB_X, SPB_Y, MS, MS], "src_bind": "ffr.map.search_btn_src", "need_bind": "ffr.map.search"})
    widgets.append(tap([SB_X - 6, SPB_Y - 6, MS + 10, MS + 12], "search", "ffr.map.search", haptic="light"))
    widgets.append({"type": "image", "rect": [SR_X, SR_Y, SR_W, SR_H], "src_bind": "ffr.map.search_src", "need_bind": "ffr.map.search_open"})
    widgets.append({"type": "rect", "rect": [SR_X, SR_Y, SR_W, SR_H], "color": "#00000000", "need_bind": "ffr.map.search_open", "input_block": True})
    widgets.append(tap([SR_X, SR_Y, SR_W, SR_H], "stap", "ffr.map.search_open", payload="$tap", haptic="light"))
    # the key under the finger, large, over it (SearchKeyPop: kSearchPopW, kSearchPopH, its place relative to the panel)
    widgets.append({"type": "image", "rect": [SR_X, SR_Y, 140, 156], "src_bind": "ffr.map.skey_src", "src_hold": False, "need_bind": "ffr.map.skey",
                    "x_bind": "ffr.map.skey_x", "y_bind": "ffr.map.skey_y"})
    # The battle page (the whole screen below the header): the module hit-tests the tap point against the layout it drew
    actions["btap"] = {"kind": "module", "action": "btap", "argument": "$payload"}
    widgets.append(tap([0, HEADER_H, W, H - HEADER_H], "btap", "ffr.battle_menu", payload="$tap"))
    # The battle header's switch: the commands, the turn order or the enemies (ffr_pages.h kViewSwitch*)
    VSX, VSY, VSW, VSH = 420, 20, 280, 72
    VSX3, VSW3 = 316, 221  # the battle's three-way switch (kViewSwitch3*)
    # The choice is a persisted flag (ffr.turn_view): the next battle, and the next session, open in the view last chosen
    for i in range(3):
        actions[f"bview{i}"] = {"kind": "flag", "flag": "ffr.turn_view", "value": i}
        widgets.append(tap([VSX3 + i * (VSW3 + 8), VSY - 8, VSW3, VSH + 16], f"bview{i}", "ffr.in_battle", haptic="light"))
    # The victory's own switch in the same place: its Rewards or its Report (each victory opens on the Rewards)
    for i in range(2):
        actions[f"vview{i}"] = {"kind": "module", "action": "vview", "argument": i}
        widgets.append(tap([VSX + i * (VSW + 8), VSY - 8, VSW, VSH + 16], f"vview{i}", "ffr.victory", haptic="light"))
    # The conversation log (ffr_pages.h kDialog*): its window as one module picture in 128 px strips that the host scrolls itself, rows
    # of 1 px (ffr.dlog.h: its height) so that the module's follow (ffr.dlog.follow, its last pixel while the window follows the log)
    # keeps the newest line in view, and Latest or the opening of the tab (ffr.dlog.reset) starts it again there; fling and a bar.
    # The first strip's tap is Earlier (the module refuses the others). Latest floats over the region's foot while scrolled up.
    DLOG_Y, DLOG_STRIP, DLOG_MAX, LATEST_Y, LATEST_H = HEADER_H + 6, 128, 512, TAB_Y - 106, 100
    actions["dearlier"] = {"kind": "module", "action": "dearlier", "argument": "$payload"}
    actions["dlatest"] = {"kind": "module", "action": "dlatest", "argument": 0}
    widgets.append({"type": "image", "rect": [0, DLOG_Y, W, DLOG_STRIP], "src_bind": "ffr.dlog.{i}", "need_bind": "ffr.dialog",
                    "repeat": DLOG_MAX, "repeat_bind": "ffr.dlog.n", "repeat_dy": DLOG_STRIP, "on_tap": "dearlier", "payload": "{i}",
                    "id": "ffr_dlog_{i}",
                    "scroll": {"id": "ffr.dlog", "rect": [0, DLOG_Y, W, TAB_Y - 6 - DLOG_Y], "row_h": 1, "count_bind": "ffr.dlog.h",
                               "follow_bind": "ffr.dlog.follow", "reset_bind": "ffr.dlog.reset", "show_bind": "ffr.dialog",
                               "fling": True, "bar": "#FFE0B860", "bar_track": "#40FFFFFF", "bar_w": 6}})
    # Latest only while the log is scrolled up (the host's own offset, more than a few pixels above its foot): its picture, then its tap
    derived += [{"name": "ffr.dlog.left", "terms": [["@scroll_max:ffr.dlog", 1], ["@scroll:ffr.dlog", -1]]},
                {"name": "ffr.dlog.up", "cmp": "gt", "a": "ffr.dlog.left", "b": 24},
                {"name": "ffr.dlog.latest", "all_nonzero": ["ffr.dialog", "ffr.dlog.up"]}]
    LATEST_W = 360  # (ffr_pages.h kDialogLatestW)
    widgets.append({"type": "image", "rect": [(W - LATEST_W) // 2, LATEST_Y, LATEST_W, LATEST_H - 12], "src_bind": "ffr.dlog.latest_src",
                    "need_bind": "ffr.dlog.latest"})
    # Over the log's foot, which runs down to the tabs: the topmost widget takes the tap, so only the button's own rect. Beneath it
    # an input_block on the button's place while the log shows, so that a touch there is not the list's: the host keeps a list it
    # holds from following for 500 ms, which would swallow Latest's jump. (The block cannot share Latest's gate: the host judges a
    # touch before it computes the values that read the scroll offset this tick, so to it the button would still be hidden.)
    LATEST_TAP = [(W - LATEST_W) // 2, LATEST_Y - 4, LATEST_W, LATEST_H - 4]
    widgets.append({"type": "rect", "rect": LATEST_TAP, "color": "#00000000", "need_bind": "ffr.dialog", "input_block": True})
    widgets.append(tap(LATEST_TAP, "dlatest", "ffr.dlog.latest", haptic="light", roll=False))
    CATS = [0, 1, 4, 2, 3]  # kItemTabs: Items, Equipment, Visions, Key Items, Artifacts
    tw = (W - 60) // len(CATS)
    for i, cat in enumerate(CATS):
        actions[f"cat{i}"] = {"kind": "module", "action": "cat", "argument": cat}
        widgets.append(tap([30 + i * tw, 128 - TAP_PAD, tw, 76 + 2 * TAP_PAD], f"cat{i}", "ffr.items"))
    # Below the categories, the module hit-tests the tap (its layout changes with the category: the party's cards, the equipment's
    # members and slots)
    actions["itap"] = {"kind": "module", "action": "itap", "argument": "$payload"}
    widgets.append(tap([0, ROW_Y, W, TAB_Y - ROW_Y], "itap", "ffr.items", payload="$tap"))
    # Over it, the open list in the host's own scroll region (ffr_pages.h ItemRowKeys, kItemMaxRows, kItemListW, kEqRowW), one per
    # layout: Items (5 rows), the equipment's choices (5, kEqList*), Key Items and Artifacts (7), the visions (7, kVisRow*), All Visions (8). One module picture per row, its tap
    # naming its row (the topmost widget takes the tap: itap keeps the rest); a new category, member or slot back to the top
    # (ffr.items.reset); fling and a bar
    VIS_Y = 322  # kVisY
    ITEM_MAX_ROWS, EQ_X, EQ_Y, EQ_ROW_H = 1024, 548 + 10, 388, 112
    actions["irow"] = {"kind": "module", "action": "irow", "argument": "$payload"}
    for gate, (x, y, w, h, rows) in (("ffr.items.use", (30, ROW_Y, W - 60, ROW_H, 5)), ("ffr.items.eq", (EQ_X, EQ_Y, W - 30 - 548 - 20, EQ_ROW_H, 5)),
                                     ("ffr.items.list", (30, ROW_Y, W - 60, ROW_H, ROWS)),
                                     ("ffr.items.vis", (30, VIS_Y, 470, 90, 7)), ("ffr.items.visall", (30, VIS_Y, W - 60, 78, 8))):
        widgets.append({"type": "image", "rect": [x, y, w, h], "src_bind": "ffr.items.row{i}", "src_hold": False, "need_bind": gate,
                        "repeat": ITEM_MAX_ROWS, "repeat_bind": "ffr.items.n", "repeat_dy": h, "on_tap": "irow", "payload": "{i}",
                        "id": "ffr_" + gate.split(".")[-1] + "_{i}",
                        "scroll": {"id": gate, "rect": [x, y, w, h * rows], "row_h": h, "count_bind": "ffr.items.n",
                                   "reset_bind": "ffr.items.reset", "show_bind": gate, "fling": True,
                                   "bar": "#FFE0B860", "bar_track": "#40FFFFFF", "bar_w": 6}})
    # The chosen vision's abilities: one picture in strips, as the quest's detail below (ffr_pages.h kVisDoc*)
    VDOC = [516, 642, 690, 308]
    widgets.append({"type": "image", "rect": [VDOC[0], VDOC[1], VDOC[2], 128], "src_bind": "ffr.vtext.{i}", "need_bind": "ffr.items.vis",
                    "repeat": 64, "repeat_bind": "ffr.vtext_n", "repeat_dy": 128, "id": "ffr_vtext_{i}",
                    "scroll": {"id": "vtext", "rect": VDOC, "content_h_bind": "ffr.vtext_h", "show_bind": "ffr.items.vis",
                               "reset_bind": "ffr.vtext_id", "fling": True,
                               "bar": "#FFE0B860", "bar_track": "#40FFFFFF", "bar_w": 6}})
    # The bestiary: the enemy list on the left, in the host's own scroll region (ffr_pages.h kDexX, kDexListY, kDexW, kDexListH):
    # one module picture per row (kDexRowH), its tap naming its row; the region's rows are 1 px (ffr.dex.h: its height), so that a
    # jump (a reset of the region, then the follow target, the module's DexJumpTarget) sets its exact offset; fling and a bar.
    # Above it, a tab per sort (kDexTabY, kDexTabW, kDexTabH), then the filters and the count (kDexInfoY, kDexInfoH)
    DEX_X, DEX_W, DEX_TAB_Y, DEX_TAB_W, DEX_TAB_H, DEX_INFO_H = 30, 500, 132, 125, 76, 76
    DEX_LIST_Y = DEX_TAB_Y + DEX_TAB_H + 8 + DEX_INFO_H + 8
    DEX_LIST_H, DEX_ROW_H, DEX_MAX_ROWS = TAB_Y - 16 - DEX_LIST_Y, 84, 640
    actions["drow"] = {"kind": "module", "action": "drow", "argument": "$payload"}
    # Its rail on the left (kDexRailW, kDexRailH): a cell per group shown, in its own scroll region (the groups may outgrow it); a tap
    # jumps the list to the group's header (the module's follow, as above), then the finger has the list again
    RAIL_W, RAIL_H = 88, 80
    actions["drail"] = {"kind": "module", "action": "drail", "argument": "$payload"}
    widgets.append({"type": "image", "rect": [DEX_X, DEX_LIST_Y, RAIL_W, RAIL_H], "src_bind": "ffr.dex.rail{i}", "src_hold": False,
                    "need_bind": "ffr.dex.races", "repeat": 32, "repeat_bind": "ffr.dex.rails", "repeat_dy": RAIL_H,
                    "on_tap": "drail", "payload": "{i}", "id": "ffr_rail_{i}",
                    "scroll": {"id": "ffr.rail", "rect": [DEX_X, DEX_LIST_Y, RAIL_W, DEX_LIST_H], "row_h": RAIL_H,
                               "count_bind": "ffr.dex.rails", "show_bind": "ffr.dex.races", "fling": True}})
    # The list in one of two regions, as Races asks (ffr.dex.races: right of the rail; ffr.dex.flat: one list, over the rail's place
    # too), the same rows, jump and reset in each
    DEX_LIST_X, DEX_LIST_W = DEX_X + RAIL_W + 8, DEX_W - RAIL_W - 8
    for gate, region, x, w, ids in (("ffr.dex.races", "ffr.dex", DEX_LIST_X, DEX_LIST_W, "ffr_dex_{i}"),
                                    ("ffr.dex.flat", "ffr.dex.flat", DEX_X, DEX_W, "ffr_dexf_{i}")):
        widgets.append({"type": "image", "rect": [x, DEX_LIST_Y, w, DEX_ROW_H], "src_bind": "ffr.dex.row{i}", "src_hold": False,
                        "need_bind": gate, "repeat": DEX_MAX_ROWS, "repeat_bind": "ffr.dex.n", "repeat_dy": DEX_ROW_H,
                        "on_tap": "drow", "payload": "{i}", "id": ids,
                        "scroll": {"id": region, "rect": [x, DEX_LIST_Y, w, DEX_LIST_H], "row_h": 1, "count_bind": "ffr.dex.h",
                                   "follow_bind": "ffr.dex.follow", "reset_bind": "ffr.dex.reset", "show_bind": gate,
                                   "fling": True, "bar": "#FFE0B860", "bar_track": "#40FFFFFF", "bar_w": 6}})
    # after "Toggles :", Races then the filters Boss and Here (kDexToggleX, kDexToggleW)
    TOGGLE_Y, TOGGLE_W = DEX_TAB_Y + DEX_TAB_H + 8, 120
    actions["draces"] = {"kind": "module", "action": "draces", "argument": 0}
    widgets.append(tap([DEX_X + 112, TOGGLE_Y, TOGGLE_W, DEX_INFO_H], "draces", "ffr.bestiary", haptic="light"))
    for i in range(2):
        actions[f"dfilter{i}"] = {"kind": "module", "action": "dfilter", "argument": i}
        widgets.append(tap([DEX_X + 236 + i * 124, TOGGLE_Y, TOGGLE_W, DEX_INFO_H], f"dfilter{i}", "ffr.bestiary", haptic="light"))
    for i in range(4):  # (kDexSortCount)
        actions[f"dsort{i}"] = {"kind": "module", "action": "dsort", "argument": i}
        widgets.append(tap([DEX_X + i * DEX_TAB_W, DEX_TAB_Y, DEX_TAB_W, DEX_TAB_H], f"dsort{i}", "ffr.bestiary", haptic="light"))
    # The quests: the journal's tabs, its list and the chosen quest's Track, hit-tested by the module
    actions["qtap"] = {"kind": "module", "action": "qtap", "argument": "$payload"}
    # (the list on the left scrolls with a swipe on it, which the module makes out: StepTouch; the chosen quest's detail scrolls in the host's own region)
    QX = 30 + 540 + 20
    actions["qtapd"] = {"kind": "module", "action": "qtapd", "argument": "$payload"}
    widgets.append(tap([0, 128 - TAP_PAD, QX, TAB_Y - 128 + TAP_PAD], "qtap", "ffr.quests", payload="$tap"))
    # the right part of the journal's tabs (Side, from x 590): its own area, as the detail region below takes the rest of that side
    actions["qtapc"] = {"kind": "module", "action": "qtapc", "argument": "$payload"}
    widgets.append(tap([QX, 128 - TAP_PAD, W - QX, 76 + 2 * TAP_PAD], "qtapc", "ffr.quests", payload="$tap"))
    # Track, under the quest's detail (ffr_pages.h kQuestTrackY, kQuestTrackH)
    widgets.append(tap([QX, 866 - TAP_PAD, W - QX, 76 + 2 * TAP_PAD], "qtapd", "ffr.quests", payload="$tap"))
    # The quest's detail (its name, place and story): one picture in 128 px strips that the host scrolls itself, under the finger,
    # with its own fling and bar (ffr_pages.h kQuestDoc*: x 590, y 230, w 620, h 596). A new quest starts at the top (ffr.qtext_id).
    widgets.append({"type": "image", "rect": [590, 230, 620, 128], "src_bind": "ffr.qtext.{i}", "need_bind": "ffr.quests",
                    "repeat": 64, "repeat_bind": "ffr.qtext_n", "repeat_dy": 128, "id": "ffr_qtext_{i}",
                    "scroll": {"id": "qtext", "rect": [590, 230, 620, 596], "content_h_bind": "ffr.qtext_h",
                               "show_bind": "ffr.quests", "reset_bind": "ffr.qtext_id", "fling": True,
                               "bar": "#FFE0B860", "bar_track": "#40FFFFFF", "bar_w": 6}})
    # The presses a battle tap becomes: the module raises one ffr.drv.<button> gate per sample (Drive in the module)
    enforce = []
    for key, button in BUTTONS.items():
        actions[f"ffr.press.{key}"] = {"kind": "button", "button": button, "frames": 4, "enabled_bind": f"ffr.drv.{key}"}
        enforce.append({"action": f"ffr.press.{key}", "every_ms": 1})
    enforce += resets
    icons = {"group": "icon", "count": MAX_ICONS, "x": "ffr.map.icon{i}.x", "y": "ffr.map.icon{i}.y",
             "icon_src_bind": "ffr.map.icon{i}.src", "size": 52}
    dots = {"group": "dot", "count": MAX_DOTS, "x": "ffr.map.dot{i}.x", "y": "ffr.map.dot{i}.y",
            "icon_src_bind": "ffr.map.dot{i}.src", "size": 52}  # (first: under the icons)
    # the world map's land, in tiles the module draws from the islands' captures, smoothed for the zoom: one group per level, each
    # tile a square of WORLD_N / 2^level
    tiles = [{"group": f"wt{lv}_", "count": TILES_PER_LEVEL, "x": f"ffr.map.wt{lv}_{{i}}.x", "y": f"ffr.map.wt{lv}_{{i}}.y",
              "icon_src_bind": f"ffr.map.wt{lv}_{{i}}.src", "size_world": WORLD_N / 2 ** lv} for lv in TILE_LEVELS]
    # the objectives (the game's marked quest target in gold, the side quests in progress in blue), over the other icons, in
    # both maps; and for each one out of view, an arrow at the edge of the map in its colour, pointing the way (kMaxGoals)
    goal = {"group": "goal", "count": MAX_GOALS, "x": "ffr.map.goal{i}.x", "y": "ffr.map.goal{i}.y",
            "icon_src_bind": "ffr.map.goal{i}.src", "size": 54}
    marks = {"group": "lm", "count": MAX_MARKS + MAX_LOOT, "x": "ffr.map.lm{i}.x", "y": "ffr.map.lm{i}.y",
             "icon_src_bind": "ffr.map.lm{i}.src", "size": 60}
    # each place's name, in a tag under its pin (a square picture centred on the pin; drawn before the pins, never tapped)
    names = {"group": "lmn", "count": MAX_MARKS, "x": "ffr.map.lmn{i}.x", "y": "ffr.map.lmn{i}.y",
             "icon_src_bind": "ffr.map.lmn{i}.src", "size": 320}
    short_names = {"group": "tag", "count": MAX_MARKS, "x": "ffr.map.tag{i}.x", "y": "ffr.map.tag{i}.y",
                   "icon_src_bind": "ffr.map.tag{i}.src", "size": 224}  # (kTagSmall: most names, in a smaller picture)
    # the world map's own spots (the espers' dwellings, the story's marked points and doors, the airship), each in the game's own
    # icon, under the places' pins
    dwellings = {"group": "esp", "count": MAX_DWELLINGS, "x": "ffr.map.esp{i}.x", "y": "ffr.map.esp{i}.y",
                 "icon_src_bind": "ffr.map.esp{i}.src", "size": 60}
    cursor = {"group": "cur", "count": 1, "x": "ffr.map.cur{i}.x", "y": "ffr.map.cur{i}.y", "icon_src_bind": "ffr.map.cur{i}.src",
              "size": CURSOR}
    arrow = {"group": "arrow", "count": MAX_GOALS, "x": "ffr.map.arrow{i}.x", "y": "ffr.map.arrow{i}.y",
             "icon_src_bind": "ffr.map.arrow{i}.src", "size": 76}
    # the circles the world map draws around some spots (where an esper's dwelling may be, a story search spot): yellow, under
    # every pin, in a few world sizes like the islands
    areas = [{"group": f"area{c}_", "count": AREAS_PER_CLASS, "x": f"ffr.map.area{c}_{{i}}.x", "y": f"ffr.map.area{c}_{{i}}.y",
              "icon_src_bind": f"ffr.map.area{c}_{{i}}.src", "size_world": size} for c, size in enumerate(AREA_SIZES)]
    # the minimap's encounter sensor: a ring around the player, under everything else, that the host grows and fades on its own
    # clock (smooth, from one still picture); one group per level, with the game's blink speed and size (DA_EncountSensor:
    # BlinkSpeed 0.5 / 1 / 2 cycles a second, BlinkSize 0.3 / 0.4 / 0.5), each open only while the module shows that level
    pulses = [{"group": f"pulse_{c}", "count": 1, "x": f"ffr.map.pulse_{c}{{i}}.x", "y": f"ffr.map.pulse_{c}{{i}}.y",
               "icon_src_bind": f"ffr.map.pulse_{c}{{i}}.src", "size": size, "show_bind": f"ffr.map.pulse_{c}",
               "pulse": {"period_ms": period, "mode": "grow", "alpha": [alpha, alpha], "scale": [lo, 1.0]}}
              for c, period, size, alpha, lo in (("g", 2000, 190, 0.75, 0.28), ("y", 1000, 224, 0.85, 0.24), ("r", 500, 256, 1.0, 0.21))]
    map_cfg = {"style": {"background": "#FF0A131B"}, "areas": {
        "ffr_town": {"min": [-TOWN_PAD, 0], "max": [TOWN_N + TOWN_PAD, TOWN_N], "image": "module:ffr:blank",
                     "dynamic_markers": pulses + [dots, icons, marks, goal, arrow]},
        "ffr_world": {"min": [0, 0], "max": [WORLD_N, WORLD_N], "image": "module:ffr:blank",
                      "dynamic_markers": tiles + areas + pulses + [dwellings, names, short_names, marks, cursor, goal, arrow]},
    }}
    # No module instance (another game build, a missing or failed library): a notice over the whole page, since the host
    # publishes module_ready / module_error and the module's own picture never arrives
    widgets.append({"type": "rect", "rect": [0, 0, W, H], "color": "#FF0A131B", "need_bind": "!module_ready", "input_block": True})
    widgets.append({"type": "label", "rect": [W // 2, 340, 0, 0], "text": "UNSUPPORTED VERSION", "align": "center",
                    "text_scale": 6, "color": "#FFFFAD1B", "need_bind": "!module_ready"})
    widgets.append({"type": "label", "rect": [W // 2, 470, 0, 0], "text": "This companion needs FINAL FANTASY RESONANCE 1.0.1.",
                    "align": "center", "text_scale": 3, "color": "#FFFFF8E3", "need_bind": "!module_ready"})
    widgets.append({"type": "label", "rect": [W // 2, 540, 0, 0], "text": "The game still runs; the companion stays off.",
                    "align": "center", "text_scale": 3, "color": "#FFC4B795", "need_bind": "!module_ready"})
    widgets.append({"type": "label", "rect": [120, 640, 1000, 120], "bind_text": "module_error_message", "text_scale": 3,
                    "color": "#FFC4B795", "wrap_width": 1000, "max_lines": 3, "need_bind": "module_error"})
    # every place the Quests tab hit-tests (ffr_pages.cpp QuestsHit) has a tap area: both journal tabs, the list, Track
    quest_areas = [w["rect"] for w in widgets if w.get("on_tap", "").startswith("qtap")]
    for px, py in [(325, 166), (915, 166), (100, 300), (W - 100, 900)]:
        assert any(x <= px < x + w and y <= py < y + h for x, y, w, h in quest_areas), f"no Quests tap area at {px},{py}"
    widgets = finger(widgets, actions, derived)
    manifest = {
        "format": 1,
        "title_id": "0100606026F12000",
        "name": "FINAL FANTASY RESONANCE dual screen",
        "min_runtime": 25,
        "requires_module": True,
        # The guest helper (native/helper/ffr_guest_helper.S, tools/ffr/build_helper_plan.py): fast travel through the game's own code
        "load_plan": "guest/<build>/load-plan.json",
        "canvas_w": W,
        "canvas_h": H,
        "background": "#FF0A131B",
        "nav": False,
        "_note": "Generated by tools/ffr/gen_manifest.py. Every picture is composed by the module from the player's own game files.",
        "actions": actions,
        "derived": derived,
        "enforce": enforce,
        "flags": {"ffr.turn_view": 0, "ffr.hide_quests": 0, "ffr.hide_interactive": 0, "ffr.hide_minimap": 0, **{f: 0 for f in SPOILERS}},
        "persist_flags": ["ffr.turn_view", "ffr.hide_quests", "ffr.hide_interactive", "ffr.hide_minimap", *SPOILERS],
        "enforce_gate": {"point": "ffr.drv.pending", "max": 1},
        "map": map_cfg,
        "pages": [{"id": "main", "widgets": widgets}],
    }
    out = os.path.join(os.path.dirname(__file__), "..", "..", "packages", "FinalFantasyResonance", "dualscreen", "manifest.json")
    with open(out, "w") as f:
        json.dump(manifest, f, indent=1)
        f.write("\n")
    print("wrote", os.path.normpath(out), len(widgets), "widgets")


if __name__ == "__main__":
    main()
