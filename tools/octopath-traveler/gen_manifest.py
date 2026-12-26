#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
"""Generates packages/OctopathTraveler/dualscreen/manifest.json.
The module draws every page (ot1_pages.cpp); the manifest shows that picture. W and H are kW and kH in ot1_pages.h."""
import json
import os

W, H, TAB_Y, TABS = 1240, 1080, 976, 4


def main():
    actions = {}
    widgets = [{"type": "image", "rect": [0, 0, W, H], "src_bind": "ot1.page", "src_hold": True}]

    def hit_area(key, rect, gate):
        widgets.append({"type": "rect", "rect": rect, "color": "#00000000", "need_bind": gate,
                        "on_tap": key, "input_block": True, "haptic": "light"})

    def tap(key, rect, action, arg, gate):
        actions[key] = {"kind": "module", "action": action, "argument": arg}
        hit_area(key, rect, gate)

    for i in range(TABS):
        tap(f"tab{i}", [i * W // TABS, TAB_Y, W // TABS, H - TAB_Y], "tab", i, "ot1.field")
    # Journey: a traveler's card opens the Party page
    for i in range(4):
        tap(f"card{i}", [24 + i % 2 * 604, 172 + i // 2 * 260, 588, 246], "traveler", i, "ot1.journey")
        tap(f"tavern{i}", [24 + i * 301, 746, 289, 118], "traveler", 4 + i, "ot1.journey")
    # Journey's two views, and the list of "This area" (ot1_pages.cpp: AreaPage)
    for i in range(2):
        tap(f"journey{i}", [24 + 228 * i, 108, 220, 62], "journey", i, "ot1.journey_tab")
    for i in range(9):
        tap(f"area_row{i}", [36, 361 + 58 * i, 476, 58], "area_row", i, "ot1.area")
    tap("area_previous", [36, 890, 140, 70], "area_page", -1, "ot1.area_pages")
    tap("area_next", [372, 890, 140, 70], "area_page", 1, "ot1.area_pages")
    # The chests that are not opened, what chests and people hold: hidden until the player asks, then kept between launches
    actions["contents"] = {"kind": "flag", "flag": "ot1.contents"}
    hit_area("contents", [548, 890, 656, 70], "ot1.area")
    # The way to the chests (ot1_pages.h: kBox.., kWay.., kRadar..). The module gives the pictures and says where they go.
    for i in range(14):
        actions[f"find{i}"] = {"kind": "module", "action": "find", "argument": i}
        for gate in ("tall", "low"):
            widgets.append({"type": "image", "rect": [954, 424, 250, 44], "y_bind": f"ot1.way{i}.y", "src_bind": f"ot1.way{i}.src",
                            "src_hold": True, "need_bind": f"ot1.{gate}{i}"})
        if i < 9:
            hit_area(f"find{i}", [548, 424 + 48 * i, 656, 48], f"ot1.tall{i}")
        hit_area(f"find{i}", [548, 424 + 33 * i, 656, 33], f"ot1.low{i}")
    for i in range(14):
        widgets.append({"type": "image", "rect": [724, 644, 64, 64], "x_bind": f"ot1.mark{i}.x", "y_bind": f"ot1.mark{i}.y",
                        "src_bind": f"ot1.mark{i}.src", "need_bind": "ot1.finding"})
    widgets.append({"type": "image", "rect": [980, 480, 226, 236], "src_bind": "ot1.far", "src_hold": True, "need_bind": "ot1.far_key"})
    tap("find_close", [986, 806, 218, 74], "find_close", 0, "ot1.finding")
    # The background: a flag the runtime keeps between launches; the module reads it as @flag:ot1.textured
    for value, x in ((0, 792), (1, 1016)):
        actions[f"background{value}"] = {"kind": "flag", "flag": "ot1.textured", "value": value}
        hit_area(f"background{value}", [x, 886, 208, 68], "ot1.journey")
    # Party (ot1_pages.cpp: RosterCard, GearView, SkillView, ItemView)
    px, pw = 416, 808
    for i in range(8):
        tap(f"traveler{i}", [24, 120 + 106 * i, 376, 106], "traveler", i, "ot1.party")
    for i in range(3):
        tap(f"view{i}", [px + 272 * i, 114, 264, 68], "view", i, "ot1.party")
    for gate, count, step in (("ot1.gear_tall", 7, 78), ("ot1.gear_short", 11, 51)):
        for i in range(count):
            actions[f"gear{i}"] = {"kind": "module", "action": "gear", "argument": i}
            hit_area(f"gear{i}", [px + 12, 238 + step * i, 476, step], gate)
    # What could be worn instead (PiecesView; ot1_pages.h: kGearKeyX.., kWearY, kPieceRows), off until the player switches it on
    actions["gear_touch"] = {"kind": "flag", "flag": "ot1.gear_touch"}
    hit_area("gear_touch", [972, 818, 240, 56], "ot1.gear_key")
    for i in range(9):
        tap(f"piece{i}", [px + 12, 250 + 54 * i, 404, 54], "piece", i, "ot1.pieces")
    tap("piece_back", [px + 296, 192, 128, 56], "piece_back", 0, "ot1.pieces")
    tap("pieces_previous", [px + 8, 740, 138, 60], "piece_page", -1, "ot1.piece_pages")
    tap("pieces_next", [px + 282, 740, 138, 60], "piece_page", 1, "ot1.piece_pages")
    tap("wear", [px + 454, 686, 338, 74], "wear", 0, "ot1.wear")
    for i in range(16):
        tap(f"skill{i}", [px + 409 * (i // 8), 240 + 49 * (i % 8), 399, 49], "skill", i, "ot1.skills")
        tap(f"item{i}", [px + 12 + 394 * (i // 8), 260 + 53 * (i % 8), 390, 53], "item", i, "ot1.items")
    for i in range(4):
        tap(f"support{i}", [px + 12 + 394 * (i % 2), 698 + 48 * (i // 2), 390, 48], "skill", 16 + i, "ot1.skills")
    for i in range(5):
        tap(f"pocket{i}", [px + 163 * i, 186, 156, 60], "pocket", i, "ot1.items")
    tap("items_previous", [px, 694, 220, 64], "items", -1, "ot1.item_pages")
    tap("items_next", [px + pw - 220, 694, 220, 64], "items", 1, "ot1.item_pages")
    # What is done by touch, off until the player switches it on: an item for a traveler (ot1_pages.h: kUseY, kItemTop)
    actions["touch"] = {"kind": "flag", "flag": "ot1.touch"}
    for i, top in enumerate((700, 762)):
        hit_area("touch", [1012, top + 2, 200, 56], f"ot1.use_key{i}")
    for i in range(4):
        tap(f"use{i}", [px + 12 + 196 * i, 874, 196, 88], "use", i, f"ot1.use{i}")
    # Tales (ot1_pages.cpp: TaleView, SidesView)
    for i in range(2):
        tap(f"tales_view{i}", [24 + 228 * i, 108, 220, 62], "tales_view", i, "ot1.tales_tab")
    for i in range(8):
        tap(f"tale{i}", [24, 171 + 99 * i, 376, 99], "tale", i, "ot1.tales")
    for i in range(4):
        tap(f"chapter{i}", [px + 204 * i, 254, 196, 62], "chapter", i, "ot1.tales")
    for i in range(18):
        tap(f"step{i}", [px + 12 + 394 * (i // 9), 326 + 41 * (i % 9), 390, 41], "step", i, "ot1.tales")
    tap("steps_previous", [px, 706, 220, 62], "step_page", -1, "ot1.tale_pages")
    tap("steps_next", [px + pw - 220, 706, 220, 62], "step_page", 1, "ot1.tale_pages")
    for i in range(11):
        tap(f"side{i}", [36, 219 + 60 * i, 536, 60], "side", i, "ot1.sides")
    tap("sides_previous", [36, 890, 150, 70], "side_page", -1, "ot1.side_pages")
    tap("sides_next", [422, 890, 150, 70], "side_page", 1, "ot1.side_pages")
    # The world map (ot1_pages.h: kMapX.., kCard..; ot1_map.h: the land's size). The module gives the land's picture, a picture for
    # every pin and the open card; the runtime pans and zooms.
    land = [2424, 1610]
    actions["place"] = {"kind": "module", "action": "place", "argument": "$payload"}
    actions["place_close"] = {"kind": "module", "action": "place_close", "argument": 0}
    actions["map_here"] = {"kind": "view_reset", "view": "ot1_map"}
    actions["map_whole"] = {"kind": "view_zoom_step", "view": "ot1_map", "factor": 0.01}
    widgets.append({"type": "map", "id": "ot1_map", "rect": [24, 174, 1192, 792], "area": "land", "area_label": False,
                    "bg": "#FF000000", "need_bind": "ot1.map", "pan_zoom": True, "min_zoom": 1, "max_zoom": 3,
                    "on_marker_tap": "place", "marker_tap_groups": ["place"], "marker_hit_px": 48,
                    "on_map_tap": "place_close", "empty_tap_deselects": False,
                    "view_rect_x0_bind": "ot1.near.x0", "view_rect_y0_bind": "ot1.near.y0",
                    "view_rect_x1_bind": "ot1.near.x1", "view_rect_y1_bind": "ot1.near.y1"})
    hit_area("map_here", [24, 108, 220, 62], "ot1.map")
    hit_area("map_whole", [252, 108, 220, 62], "ot1.map")
    for side, x in (("left", 32), ("right", 760)):
        widgets.append({"type": "image", "rect": [x, 182, 448, 776], "src_bind": "ot1.card", "need_bind": f"ot1.card_{side}"})
        for i in range(8):
            widgets.append({"type": "rect", "rect": [x, 182 + 97 * i, 448, 97], "color": "#00000000",
                            "need_bind": f"ot1.card_{side}{i}", "input_block": True})
        hit_area("place_close", [x + 374, 182, 74, 80], f"ot1.card_{side}")
    tap("previous", [358, 0, 156, 64], "enemies", -1, "ot1.paging")
    tap("next", [640, 0, 140, 64], "enemies", 1, "ot1.paging")
    # Where to meet the travelers who have not joined (ot1_pages.h: kMeetX..)
    actions["meet"] = {"kind": "flag", "flag": "ot1.meet"}
    hit_area("meet", [610, 534, 408, 72], "ot1.meet_key")
    # Enemy HP and weaknesses: hidden until the player asks, then kept between launches
    actions["reveal"] = {"kind": "flag", "flag": "ot1.reveal"}
    hit_area("reveal", [896, 0, 328, 64], "ot1.battle_controls")
    # The battle menu (ot1_pages.h: kAct.., kStrip..): its entries, the boost, the weapons, and the pages of a long list
    for i in range(9):
        tap(f"choice{i}", [32 + 396 * (i % 3), 512 + 84 * (i // 3), 384, 76], "choose", i, "ot1.many")
    for i in range(6):
        tap(f"choice{i}", [32 + 396 * (i % 3), 512 + 126 * (i // 3), 384, 118], "choose", i, "ot1.few")
    tap("boost_less", [122, 762, 112, 80], "boost", -1, "ot1.commands")
    tap("boost_more", [384, 762, 112, 80], "boost", 1, "ot1.commands")
    for i in range(6):
        tap(f"weapon{i}", [664 + 92 * i, 762, 84, 80], "weapon", i, "ot1.weapons")
    tap("menu_previous", [752, 762, 168, 80], "menu_page", -1, "ot1.menu_pages")
    tap("menu_next", [1040, 762, 168, 80], "menu_page", 1, "ot1.menu_pages")
    tap("back", [1016, 438, 204, 72], "back", 0, "ot1.back")
    # While an action is aimed the cards themselves are tapped; their width goes by how many there are.
    for n in range(1, 5):
        for i in range(n):
            tap(f"foe{i}", [16 + 1220 // n * i, 66, 1220 // n - 12, 286], "foe", i, f"ot1.foes{n}")
            tap(f"ally{i}", [16 + 1220 // n * i, 858, 1220 // n - 12, 208], "ally", i, f"ot1.allies{n}")
    tap("confirm", [800, 736, 408, 102], "confirm", 0, "ot1.aiming")
    tap("answer_yes", [232, 656, 376, 104], "answer", 0, "ot1.asking")
    tap("answer_no", [632, 656, 376, 104], "answer", 1, "ot1.asking")
    manifest = {
        "format": 1, "title_id": "010057D006492000", "name": "OCTOPATH TRAVELER", "min_runtime": 25, "requires_module": True,
        "canvas_w": W, "canvas_h": H, "background": "#FF000000", "nav": False,
        "flags": {"ot1.textured": 0, "ot1.contents": 0, "ot1.touch": 0, "ot1.gear_touch": 0, "ot1.reveal": 0, "ot1.meet": 0},
        "persist_flags": ["ot1.textured", "ot1.contents", "ot1.touch", "ot1.gear_touch", "ot1.reveal", "ot1.meet"],
        "actions": actions,
        "map": {"style": {"background": "#FF000000"},
                "areas": {"land": {"min": [0, 0], "max": land, "clamp_view": True, "image": "module:ot1:land",
                                   "dynamic_markers": [{"group": "place", "count": 160, "x": "ot1.pin{i}.x", "y": "ot1.pin{i}.y",
                                                        "icon_src_bind": "ot1.pin{i}.src", "size_world": 130, "size_max": 128},
                                                       {"group": "name", "count": 32, "x": "ot1.town{i}.x", "y": "ot1.town{i}.y",
                                                        "icon_src_bind": "ot1.town{i}.src", "size_world": 260, "size_max": 256}]}}},
        "pages": [{"id": "main", "widgets": widgets}],
    }
    here = os.path.dirname(os.path.abspath(__file__))
    out = os.path.join(here, "..", "..", "packages", "OctopathTraveler", "dualscreen", "manifest.json")
    with open(out, "w", encoding="utf-8", newline="\n") as f:
        json.dump(manifest, f, indent=1, ensure_ascii=False)
        f.write("\n")


if __name__ == "__main__":
    main()
