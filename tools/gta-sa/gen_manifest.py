#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
"""Writes packages/GTASanAndreas/dualscreen/manifest.json: one page, the radar map under a status strip.

    gen_manifest.py packages/GTASanAndreas/dualscreen/manifest.json
"""
import json, sys

WORLD = 3200  # metres from the centre to an edge


def tiles(side, letter):
    n = 2 * WORLD // side
    return [{"src_bind": f"{letter}{j * n + i}", "x0": i * side - WORLD, "y0": j * side - WORLD,
             "x1": (i + 1) * side - WORLD, "y1": (j + 1) * side - WORLD} for j in range(n) for i in range(n)]


def button(y, picture, action, **conditions):
    return {"type": "image", "rect": [1128, y, 100, 100], "src": f"file:img/{picture}.png", "on_tap": action, **conditions}


FREE = "view_custom:map"  # the player moved the map: the buttons zoom the view instead of the window that follows CJ
page = {"id": "map", "title": "San Andreas", "widgets": [
    {"type": "map", "id": "map", "rect": [0, 120, 1240, 960], "area": "sa", "pan_zoom": True, "min_zoom": 0.075, "max_zoom": 2.5,
     "view_rect_x0_bind": "view.x0", "view_rect_y0_bind": "view.y0", "view_rect_x1_bind": "view.x1", "view_rect_y1_bind": "view.y1",
     "image_bind": "map.base",
     "overlays": tiles(1280, "g") + tiles(256, "p") + [{"src_bind": "view.key", "x0": 9000, "y0": 9000, "x1": 9001, "y1": 9001}],
     "marker_x_bind": "cj.x", "marker_y_bind": "cj.y", "marker_src": "file:img/cj.png", "marker_size": [88, 88],
     "marker_anchor": [0.5, 0.5], "marker_rotate_bind": "cj.heading", "on_hold": "waypoint", "hold_ms": 450},
    {"type": "image", "rect": [0, 0, 1240, 120], "src_bind": "hud.image"},
    {"type": "image", "rect": [16, 1000, 300, 64], "src_bind": "gps.image", "need_bind": "gps.active"},
    button(612, "follow", "follow", need_bind=FREE),
    button(728, "closer", "closer", hide_bind=FREE),
    button(844, "farther", "farther", hide_bind=FREE),
    button(728, "closer", "zoom_in", need_bind=FREE),
    button(844, "farther", "zoom_out", need_bind=FREE),
    button(960, "whole", "whole", hide_bind="view.whole"),
    button(960, "back", "follow", need_bind="view.whole"),
]}


def blips(group, prefix, size):
    return {"group": group, "count": 96, "x": prefix + "{i}.x", "y": prefix + "{i}.y", "icon_src_bind": prefix + "{i}.s",
            "tint_bind": prefix + "{i}.t", "size": size}


manifest = {
    "format": 1, "name": "GTA San Andreas", "title_id": "010065A014024000", "min_runtime": 25,
    "canvas_w": 1240, "canvas_h": 1080, "background": "#FF1F383F", "anim_hz": 30, "module_tick_hidden": False, "requires_module": True,
    "module": {"abi": 1, "build_ids": ["B898981D361D0201A88E084895209FE700000000000000000000000000000000"]},
    "haptics": {"enabled": True, "respect_system": True, "tap": "click", "hold": "heavy", "refused": "off"},
    "preload": [f"file:img/{x}.png" for x in ("sea", "cj", "closer", "farther", "whole", "back", "follow", "level", "above", "below")],
    "map": {"areas": {"sa": {"image": "file:img/sea.png", "min": [-WORLD, -WORLD], "max": [WORLD, WORLD], "clamp_view": True,
                             "dynamic_markers": [blips("blips", "b", 56), blips("small", "q", 36)]}}},
    "actions": {
        "follow": {"kind": "view_reset", "view": "map"},
        "closer": {"kind": "module", "action": "closer"},
        "farther": {"kind": "module", "action": "farther"},
        "zoom_in": {"kind": "view_zoom_step", "view": "map", "factor": 1.6},
        "zoom_out": {"kind": "view_zoom_step", "view": "map", "factor": 0.625},
        "whole": {"kind": "view_zoom_step", "view": "map", "factor": 0.01},
        "waypoint": {"kind": "module", "action": "waypoint"},
    },
    "pages": [page],
}
with open(sys.argv[1], "w", newline="\n") as f:
    json.dump(manifest, f, separators=(",", ":"))
    f.write("\n")
