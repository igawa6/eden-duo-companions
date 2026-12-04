#!/usr/bin/env python3
# SPDX-FileCopyrightText: Copyright 2026 Daniel Vergara
# SPDX-License-Identifier: GPL-3.0-or-later
"""Generates packages/FinalFantasyResonance/dualscreen/manifest.json.
The module draws every page (ffr_pages.cpp); the manifest shows that picture and places invisible tap areas
whose rectangles follow the layout constants in ffr_pages.h."""
import json
import os

W, H, TAB_Y, HEADER_H = 1240, 1080, 968, 112
CARD_Y, CARD_H, CARD_GAP = 132, 192, 14
ROW_Y, ROW_H, ROWS = 222, 84, 7
MAP = [30, HEADER_H + 16, W - 60, TAB_Y - (HEADER_H + 16) - 16]  # kMapX, kMapY, kMapW, kMapH
TOWN_N, WORLD_N, MAX_ICONS, MAX_GOALS = 4096, 4096, 64, 16
# The town picture reaches TOWN_PAD past the capture's square on the left and right (the menu background), so a view as wide as
# the widget (1180 x 824) never runs off it: keep in step with kTownPad in the module.
TOWN_PAD = 904
ISLAND_SIZES, ISLANDS_PER_CLASS = [1024, 724, 512, 362, 256, 181], 12  # kIslandSizes in the module
AREA_SIZES, AREAS_PER_CLASS = [1024, 512, 256], 6  # kAreaSizes, kAreasPerClass in the module
BUTTONS = {"a": "A", "b": "B", "up": "DUp", "down": "DDown", "left": "DLeft", "right": "DRight",
           "minus": "Minus", "zl": "ZL", "r": "R", "rs": "StickR"}  # (Minus, ZL, R: a fast travel through the game's world map; StickR:
# the game's minimap switch in the field)
MAX_MARKS = 64  # the world map's places (kMaxMarks)
MAX_DWELLINGS = 24  # the world map's spots: dwellings, marked points, doors, the airship (kMaxDwellings)


def tap(rect, action, need=None, **extra):
    w = {"type": "rect", "rect": rect, "color": "#00000000", "on_tap": action}
    if need:
        w["need_bind"] = need
    w.update(extra)
    return w


def main():
    resets = []  # the map views' home resets, run by the module (enforce)
    actions, widgets = {}, [{"type": "image", "rect": [0, 0, W, H], "src_bind": "ffr.page", "src_hold": True}]
    TABS = 6  # kTabCount
    for i in range(TABS):
        actions[f"tab{i}"] = {"kind": "module", "action": "tab", "argument": i}
        # Map, Party, Items, Quests, Bestiary; none in a battle (it takes the whole screen). Map: only with a map picture
        widgets.append(tap([i * W // TABS, TAB_Y, (i + 1) * W // TABS - i * W // TABS, H - TAB_Y], f"tab{i}", "ffr.map_tab" if i == 0 else "ffr.tabs"))
    for i in range(4):
        actions[f"member{i}"] = {"kind": "module", "action": "member", "argument": i}
        widgets.append(tap([30, CARD_Y + i * (CARD_H + CARD_GAP), W - 60, CARD_H], f"member{i}", "ffr.party_list"))
    actions["back"] = {"kind": "module", "action": "back", "argument": 0}
    widgets.append(tap([0, 112, W, TAB_Y - 112], "back", "ffr.party_detail"))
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
        if area == "ffr_world":  # a place tapped: its card (the module), from the places' markers only
            w.update({"on_marker_tap": "mark", "marker_tap_groups": ["lm"], "marker_hit_px": 44})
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
        # The buttons. While the map follows the player (the view at home: ffr.map.<kind>_follow), + and - set the module's own
        # zoom, and the map keeps following at it. Once the player drags or pinches to look around (ffr.map.<kind>_look), they
        # zoom that view, as a pinch would. Home takes the zoom on screen (pinch included) as the module's, then the module has
        # the host send its view home (an enforce rule on ffr.map.<kind>_reset): the map follows the player again at that zoom.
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
    # The scope switch in a town or dungeon: World > the place (a breadcrumb; the shown one in gold), Back while the world shows,
    # and the card of a place tapped on the world map: Fast Travel, Cancel while it runs; elsewhere on the card closes it
    actions["mark"] = {"kind": "module", "action": "mark", "argument": "$payload"}
    actions["mark_close"] = {"kind": "module", "action": "mark", "argument": -1}
    actions["scope_world"] = {"kind": "module", "action": "scope", "argument": 1}
    actions["scope_here"] = {"kind": "module", "action": "scope", "argument": 0}
    actions["travel"] = {"kind": "module", "action": "travel", "argument": 0}
    actions["travel_cancel"] = {"kind": "module", "action": "travel_cancel", "argument": 0}
    sx, sy = MAP[0] + 16, MAP[1] + 16
    widgets.append({"type": "image", "rect": [sx, sy, 560, 72], "src_bind": "ffr.map.scope_src", "need_bind": "ffr.map.scope"})
    widgets.append(tap([sx - 6, sy - 6, 196 + 16, 84], "scope_world", "ffr.map.scope", haptic="light"))
    widgets.append(tap([sx + 210, sy - 6, 560 - 204, 84], "scope_here", "ffr.map.scope", haptic="light"))
    by = MAP[1] + MAP[3] - 16 - 76
    widgets.append({"type": "image", "rect": [sx, by, 420, 76], "src_bind": "ffr.map.back_src", "need_bind": "ffr.map.back"})
    widgets.append(tap([sx - 6, by - 6, 432, 88], "scope_here", "ffr.map.back", haptic="light"))
    cw, ch = 620, 124
    cx, cy = MAP[0] + 440, MAP[1] + MAP[3] - 16 - ch  # between Back (left) and Home (right)
    widgets.append({"type": "image", "rect": [cx, cy, cw, ch], "src_bind": "ffr.map.card_src", "need_bind": "ffr.map.card"})
    widgets.append(tap([cx, cy, cw - 224, ch], "mark_close", "ffr.map.card"))
    widgets.append(tap([cx + cw - 224, cy, 224, ch], "travel", "ffr.map.card_go", haptic="light"))
    widgets.append(tap([cx + cw - 224, cy, 224, ch], "travel_cancel", "ffr.map.card_cancel", haptic="light"))
    # The battle page (the whole screen below the header): the module hit-tests the tap point against the layout it drew
    actions["btap"] = {"kind": "module", "action": "btap", "argument": "$payload"}
    widgets.append(tap([0, HEADER_H, W, H - HEADER_H], "btap", "ffr.battle_menu", payload="$tap"))
    # The battle header's switch: the commands or the turn order (ffr_pages.h kViewSwitch*)
    VSX, VSY, VSW, VSH = 640, 20, 286, 72
    # The choice is a persisted flag (ffr.turn_view): the next battle, and the next session, open in the view last chosen
    for i in range(2):
        actions[f"bview{i}"] = {"kind": "flag", "flag": "ffr.turn_view", "value": i}
        widgets.append(tap([VSX + i * (VSW + 8), VSY - 8, VSW, VSH + 16], f"bview{i}", "ffr.in_battle", haptic="light"))
    # The conversation log: a swipe goes back through it (down: earlier lines), Latest jumps to the newest (kDialog*)
    actions["dscroll_back"] = {"kind": "module", "action": "dscroll", "argument": 1}
    actions["dscroll_fwd"] = {"kind": "module", "action": "dscroll", "argument": -1}
    actions["dlatest"] = {"kind": "module", "action": "dlatest", "argument": 0}
    # (one area for the whole log: a tap there is Latest, which the module refuses while the log already shows the newest line)
    widgets.append(tap([0, HEADER_H, W, TAB_Y - HEADER_H], "dlatest", "ffr.dialog",
                       on_swipe_down="dscroll_back", on_swipe_up="dscroll_fwd"))
    tw = (W - 60) // 4
    for i in range(4):
        actions[f"cat{i}"] = {"kind": "module", "action": "cat", "argument": i}
        widgets.append(tap([30 + i * tw, 128, tw, 76], f"cat{i}", "ffr.items"))
    actions["scroll_down"] = {"kind": "module", "action": "scroll", "argument": 1}
    actions["scroll_up"] = {"kind": "module", "action": "scroll", "argument": -1}
    # Below the categories, the module hit-tests the tap (its layout changes with the category: the item list and the party,
    # the equipment's members, slots and choices); a swipe scrolls the list
    actions["itap"] = {"kind": "module", "action": "itap", "argument": "$payload"}
    widgets.append(tap([0, ROW_Y, W, TAB_Y - ROW_Y], "itap", "ffr.items", payload="$tap",
                       on_swipe_up="scroll_down", on_swipe_down="scroll_up"))
    # The bestiary: the enemy list on the left (ffr_pages.h kDexX, kDexY, kDexW), hit-tested by the module; a swipe on it scrolls
    DEX_Y = 132
    actions["dtap"] = {"kind": "module", "action": "dtap", "argument": "$payload"}
    widgets.append(tap([0, DEX_Y, 30 + 500 + 10, TAB_Y - DEX_Y], "dtap", "ffr.bestiary", payload="$tap",
                       on_swipe_up="scroll_down", on_swipe_down="scroll_up"))
    # The quests: the journal's tabs, its list and the chosen quest's Track, hit-tested by the module
    actions["qtap"] = {"kind": "module", "action": "qtap", "argument": "$payload"}
    # (the list on the left scrolls with a swipe on it, the chosen quest's detail scrolls in the host's own region)
    QX = 30 + 540 + 20
    actions["qtapd"] = {"kind": "module", "action": "qtapd", "argument": "$payload"}
    widgets.append(tap([0, 128, QX, TAB_Y - 128], "qtap", "ffr.quests", payload="$tap",
                       on_swipe_up="scroll_down", on_swipe_down="scroll_up"))
    # the right part of the journal's tabs (Side, from x 590): its own area, as the detail region below takes the rest of that side
    actions["qtapc"] = {"kind": "module", "action": "qtapc", "argument": "$payload"}
    widgets.append(tap([QX, 128, W - QX, 76], "qtapc", "ffr.quests", payload="$tap"))
    # Track, under the quest's detail (ffr_pages.h kQuestTrackY, kQuestTrackH)
    widgets.append(tap([QX, 866, W - QX, 76], "qtapd", "ffr.quests", payload="$tap"))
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
    islands = [{"group": f"isl{c}", "count": ISLANDS_PER_CLASS, "x": f"ffr.map.isl{c}_{{i}}.x", "y": f"ffr.map.isl{c}_{{i}}.y",
                "icon_src_bind": f"ffr.map.isl{c}_{{i}}.src", "size_world": size} for c, size in enumerate(ISLAND_SIZES)]
    # the objectives (the game's marked quest target in gold, the side quests in progress in blue), over the other icons, in
    # both maps; and for each one out of view, an arrow at the edge of the map in its colour, pointing the way (kMaxGoals)
    goal = {"group": "goal", "count": MAX_GOALS, "x": "ffr.map.goal{i}.x", "y": "ffr.map.goal{i}.y",
            "icon_src_bind": "ffr.map.goal{i}.src", "size": 72}
    marks = {"group": "lm", "count": MAX_MARKS, "x": "ffr.map.lm{i}.x", "y": "ffr.map.lm{i}.y",
             "icon_src_bind": "ffr.map.lm{i}.src", "size": 60}
    # each place's name, in a tag under its pin (a square picture centred on the pin; drawn before the pins, never tapped)
    names = {"group": "lmn", "count": MAX_MARKS, "x": "ffr.map.lmn{i}.x", "y": "ffr.map.lmn{i}.y",
             "icon_src_bind": "ffr.map.lmn{i}.src", "size": 320}
    # the world map's own spots (the espers' dwellings, the story's marked points and doors, the airship), each in the game's own
    # icon, under the places' pins
    dwellings = {"group": "esp", "count": MAX_DWELLINGS, "x": "ffr.map.esp{i}.x", "y": "ffr.map.esp{i}.y",
                 "icon_src_bind": "ffr.map.esp{i}.src", "size": 60}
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
                     "dynamic_markers": pulses + [icons, goal, arrow]},
        "ffr_world": {"min": [0, 0], "max": [WORLD_N, WORLD_N], "image": "module:ffr:blank",
                      "dynamic_markers": islands + areas + pulses + [dwellings, names, marks, goal, arrow]},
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
        "enforce": enforce,
        "flags": {"ffr.turn_view": 0},
        "persist_flags": ["ffr.turn_view"],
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
