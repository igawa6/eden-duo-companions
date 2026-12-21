#!/usr/bin/env python3
"""Generate or verify packages/DonkeyKongCountryTropicalFreeze/dualscreen/manifest.json.

Usage:
    python3 tools/donkey-kong-country-tropical-freeze/gen_manifest.py
    python3 tools/donkey-kong-country-tropical-freeze/gen_manifest.py --check
"""

from __future__ import annotations

import argparse
import json
import sys
from pathlib import Path
from typing import Any

REPO_ROOT = Path(__file__).resolve().parent.parent.parent
MANIFEST_PATH = (
    REPO_ROOT
    / "packages"
    / "DonkeyKongCountryTropicalFreeze"
    / "dualscreen"
    / "manifest.json"
)

TITLE_ID = "0100C1F0051B6000"
PKG_NAME = "TropicalFreeze"
MIN_RUNTIME = 18
BUILD_ID_UPDATE_64 = "F48BD40D89B529C114F17C7909FE6AA400000000000000000000000000000000"
BUILD_ID_BASE_64 = "0E7A480A50A0D3DDD935510E153D4D0C00000000000000000000000000000000"


def build_manifest() -> dict[str, Any]:
    actions: dict[str, dict[str, Any]] = {
        "noop": {"kind": "module", "action": "noop", "argument": 0},
        "tab_stage": {"kind": "module", "action": "tab_stage", "argument": 0},
        "tab_world_map": {"kind": "module", "action": "tab_world_map", "argument": 0},
        "open_modal": {"kind": "module", "action": "open_modal", "argument": 0},
        "close_modal": {"kind": "module", "action": "close_modal", "argument": 0},
        "open_live_tracker": {"kind": "module", "action": "open_live_tracker", "argument": 0},
        "close_live_tracker": {"kind": "module", "action": "close_live_tracker", "argument": 0},
        "tracker_mode_fit": {"kind": "module", "action": "tracker_mode_fit", "argument": 0},
        "tracker_mode_follow": {"kind": "module", "action": "tracker_mode_follow", "argument": 0},
        "world_map_scroll_up": {"kind": "module", "action": "world_map_scroll_up", "argument": 0},
        "world_map_scroll_down": {"kind": "module", "action": "world_map_scroll_down", "argument": 0},
        "modal_tab_settings": {"kind": "module", "action": "modal_tab_settings", "argument": 0},
        "modal_tab_cheats": {"kind": "module", "action": "modal_tab_cheats", "argument": 0},
        "modal_row_0": {"kind": "module", "action": "modal_row_0", "argument": 0},
        "modal_row_1": {"kind": "module", "action": "modal_row_1", "argument": 0},
        "modal_row_2": {"kind": "module", "action": "modal_row_2", "argument": 0},
        "modal_row_3": {"kind": "module", "action": "modal_row_3", "argument": 0},
        "modal_row_4": {"kind": "module", "action": "modal_row_4", "argument": 0},
        "modal_row_5": {"kind": "module", "action": "modal_row_5", "argument": 0},
        "toggle_ta_targets": {"kind": "module", "action": "toggle_ta_targets", "argument": 0},
        "toggle_tracker_percentages": {"kind": "module", "action": "toggle_tracker_percentages", "argument": 0},
        "toggle_show_all_levels": {"kind": "module", "action": "toggle_show_all_levels", "argument": 0},
        "cheat_inf_hearts": {"kind": "module", "action": "cheat_inf_hearts", "argument": 0},
        "cheat_inf_balloons": {"kind": "module", "action": "cheat_inf_balloons", "argument": 0},
        "cheat_inf_coins": {"kind": "module", "action": "cheat_inf_coins", "argument": 0},
        "cheat_inf_juice": {"kind": "module", "action": "cheat_inf_juice", "argument": 0},
        "cheat_inf_air": {"kind": "module", "action": "cheat_inf_air", "argument": 0},
        "cheat_inf_shield": {"kind": "module", "action": "cheat_inf_shield", "argument": 0},
    }
    for w in range(1, 8):
        actions[f"select_world_{w}"] = {"kind": "module", "action": "select_world", "argument": w}

    return {
        "format": 1,
        "title_id": TITLE_ID,
        "name": PKG_NAME,
        "min_runtime": MIN_RUNTIME,
        "canvas_w": 1240,
        "canvas_h": 1080,
        "background": "#FF12171A",
        "anim_hz": 60,
        "requires_module": True,
        "actions": actions,
        "pages": [
            {
                "id": "main",
                "widgets": [
                    {
                        "type": "image",
                        "id": "canvas",
                        "rect": [0, 0, 1240, 1080],
                        "src": "module:dktf:ui/canvas",
                        "src_bind": "mod.canvas_src",
                        "src_hold": True,
                    },
                    {"type": "button", "id": "btn_open_modal", "rect": [1108, 1002, 104, 64], "on_tap": "open_modal", "hide_bind": "mod.modal_open", "hide_eq": 1, "text": "", "frame": 0, "bg": "#00000000", "color": "#00000000"},
                    {"type": "button", "id": "btn_open_live_tracker", "rect": [28, 874, 1184, 102], "on_tap": "open_live_tracker", "hide_bind": "mod.active_tab", "hide_eq": 1, "text": "", "frame": 0, "bg": "#00000000", "color": "#00000000"},
                    {"type": "button", "id": "btn_close_live_tracker_x", "rect": [1138, 98, 62, 62], "on_tap": "close_live_tracker", "hide_bind": "mod.show_live_tracker", "hide_eq": 0, "text": "", "frame": 0, "bg": "#00000000", "color": "#00000000"},
                    {"type": "button", "id": "btn_tracker_mode_fit", "rect": [824, 98, 140, 62], "on_tap": "tracker_mode_fit", "hide_bind": "mod.show_live_tracker", "hide_eq": 0, "text": "", "frame": 0, "bg": "#00000000", "color": "#00000000"},
                    {"type": "button", "id": "btn_tracker_mode_follow", "rect": [964, 98, 140, 62], "on_tap": "tracker_mode_follow", "hide_bind": "mod.show_live_tracker", "hide_eq": 0, "text": "", "frame": 0, "bg": "#00000000", "color": "#00000000"},
                    {"type": "button", "id": "btn_world_stage_swipe", "rect": [332, 306, 796, 654], "on_tap": "noop", "on_swipe_up": "world_map_scroll_down", "on_swipe_down": "world_map_scroll_up", "swipe_px": 36, "hide_bind": "mod.active_tab", "hide_eq": 0, "text": "", "frame": 0, "bg": "#00000000", "color": "#00000000"},
                    {"type": "button", "id": "btn_select_world_1", "rect": [28, 212, 276, 102], "on_tap": "select_world_1", "hide_bind": "mod.active_tab", "hide_eq": 0, "text": "", "frame": 0, "bg": "#00000000", "color": "#00000000"},
                    {"type": "button", "id": "btn_select_world_2", "rect": [28, 322, 276, 102], "on_tap": "select_world_2", "hide_bind": "mod.active_tab", "hide_eq": 0, "text": "", "frame": 0, "bg": "#00000000", "color": "#00000000"},
                    {"type": "button", "id": "btn_select_world_3", "rect": [28, 432, 276, 102], "on_tap": "select_world_3", "hide_bind": "mod.active_tab", "hide_eq": 0, "text": "", "frame": 0, "bg": "#00000000", "color": "#00000000"},
                    {"type": "button", "id": "btn_select_world_4", "rect": [28, 542, 276, 102], "on_tap": "select_world_4", "hide_bind": "mod.active_tab", "hide_eq": 0, "text": "", "frame": 0, "bg": "#00000000", "color": "#00000000"},
                    {"type": "button", "id": "btn_select_world_5", "rect": [28, 652, 276, 102], "on_tap": "select_world_5", "hide_bind": "mod.active_tab", "hide_eq": 0, "text": "", "frame": 0, "bg": "#00000000", "color": "#00000000"},
                    {"type": "button", "id": "btn_select_world_6", "rect": [28, 762, 276, 102], "on_tap": "select_world_6", "hide_bind": "mod.active_tab", "hide_eq": 0, "text": "", "frame": 0, "bg": "#00000000", "color": "#00000000"},
                    {"type": "button", "id": "btn_select_world_7", "rect": [28, 872, 276, 102], "on_tap": "select_world_7", "hide_bind": "mod.active_tab", "hide_eq": 0, "text": "", "frame": 0, "bg": "#00000000", "color": "#00000000"},
                    {"type": "button", "id": "btn_world_map_scroll_up", "rect": [1136, 308, 68, 136], "on_tap": "world_map_scroll_up", "hide_bind": "mod.active_tab", "hide_eq": 0, "text": "", "frame": 0, "bg": "#00000000", "color": "#00000000"},
                    {"type": "button", "id": "btn_world_map_scroll_down", "rect": [1136, 822, 68, 136], "on_tap": "world_map_scroll_down", "hide_bind": "mod.active_tab", "hide_eq": 0, "text": "", "frame": 0, "bg": "#00000000", "color": "#00000000"},
                    {"type": "button", "id": "btn_tab_stage", "rect": [28, 1002, 524, 64], "on_tap": "tab_stage", "hide_bind": "mod.modal_open", "hide_eq": 1, "text": "", "frame": 0, "bg": "#00000000", "color": "#00000000"},
                    {"type": "button", "id": "btn_tab_world_map", "rect": [568, 1002, 524, 64], "on_tap": "tab_world_map", "hide_bind": "mod.modal_open", "hide_eq": 1, "text": "", "frame": 0, "bg": "#00000000", "color": "#00000000"},
                    {"type": "button", "id": "btn_modal_tab_settings", "rect": [48, 40, 320, 72], "on_tap": "modal_tab_settings", "hide_bind": "mod.modal_open", "hide_eq": 0, "text": "", "frame": 0, "bg": "#00000000", "color": "#00000000"},
                    {"type": "button", "id": "btn_modal_tab_cheats", "rect": [388, 40, 320, 72], "on_tap": "modal_tab_cheats", "hide_bind": "mod.modal_open", "hide_eq": 0, "text": "", "frame": 0, "bg": "#00000000", "color": "#00000000"},
                    {"type": "button", "id": "btn_close_modal", "rect": [1120, 40, 72, 72], "on_tap": "close_modal", "hide_bind": "mod.modal_open", "hide_eq": 0, "text": "", "frame": 0, "bg": "#00000000", "color": "#00000000"},
                    {"type": "button", "id": "btn_modal_row_0", "rect": [48, 148, 1144, 132], "on_tap": "modal_row_0", "hide_bind": "mod.modal_open", "hide_eq": 0, "text": "", "frame": 0, "bg": "#00000000", "color": "#00000000"},
                    {"type": "button", "id": "btn_modal_row_1", "rect": [48, 296, 1144, 132], "on_tap": "modal_row_1", "hide_bind": "mod.modal_open", "hide_eq": 0, "text": "", "frame": 0, "bg": "#00000000", "color": "#00000000"},
                    {"type": "button", "id": "btn_modal_row_2", "rect": [48, 444, 1144, 132], "on_tap": "modal_row_2", "hide_bind": "mod.modal_open", "hide_eq": 0, "text": "", "frame": 0, "bg": "#00000000", "color": "#00000000"},
                    {"type": "button", "id": "btn_modal_row_3", "rect": [48, 592, 1144, 132], "on_tap": "modal_row_3", "hide_bind": "mod.modal_open", "hide_eq": 0, "text": "", "frame": 0, "bg": "#00000000", "color": "#00000000"},
                    {"type": "button", "id": "btn_modal_row_4", "rect": [48, 740, 1144, 132], "on_tap": "modal_row_4", "hide_bind": "mod.modal_open", "hide_eq": 0, "text": "", "frame": 0, "bg": "#00000000", "color": "#00000000"},
                    {"type": "button", "id": "btn_modal_row_5", "rect": [48, 888, 1144, 132], "on_tap": "modal_row_5", "hide_bind": "mod.modal_open", "hide_eq": 0, "text": "", "frame": 0, "bg": "#00000000", "color": "#00000000"},
                ],
            }
        ],
        "module": {
            "abi": 1,
            "build_ids": [BUILD_ID_UPDATE_64, BUILD_ID_BASE_64],
        },
    }


def validate_manifest_widgets(manifest: dict[str, Any]) -> None:
    pages = manifest.get("pages") or []
    assert pages, "manifest.pages must not be empty"
    widgets = pages[0].get("widgets") or []
    canvas_widgets = [w for w in widgets if w.get("src") == "module:dktf:ui/canvas"]
    assert len(canvas_widgets) == 1, "Expected exactly one module:dktf:ui/canvas widget"
    assert canvas_widgets[0].get("rect") == [0, 0, 1240, 1080], "Canvas widget must specify rect=[0,0,1240,1080]"
    assert canvas_widgets[0].get("src_bind") == "mod.canvas_src", "Canvas widget must bind src_bind='mod.canvas_src'"
    for w in widgets:
        assert w.get("type") != "hotspot", "Forbidden legacy type='hotspot'; use type='button' with rect"
        assert "rect" in w and isinstance(w["rect"], list) and len(w["rect"]) == 4, f"Widget missing rect: {w}"
        if w.get("type") == "button":
            assert w.get("bg") == "#00000000" and w.get("color") == "#00000000", (
                f"Invisible button {w.get('id')} must use #00000000 bg/color"
            )
            assert "on_tap" in w, f"Button {w.get('id')} missing on_tap"


def main(argv: list[str] | None = None) -> int:
    parser = argparse.ArgumentParser(description="Generate or check Donkey Kong Country: Tropical Freeze manifest.json")
    parser.add_argument("--check", action="store_true", help="Verify committed manifest.json matches generator output")
    args = parser.parse_args(argv)

    manifest = build_manifest()
    validate_manifest_widgets(manifest)
    expected = json.dumps(manifest, indent=2) + "\n"

    if args.check:
        if not MANIFEST_PATH.is_file():
            print(f"MISSING: {MANIFEST_PATH}", file=sys.stderr)
            return 1
        actual = MANIFEST_PATH.read_text(encoding="utf-8")
        if actual != expected:
            print(f"MISMATCH: {MANIFEST_PATH} differs from gen_manifest.py output", file=sys.stderr)
            return 1
        print(f"OK: {MANIFEST_PATH} matches gen_manifest.py output")
        return 0

    MANIFEST_PATH.parent.mkdir(parents=True, exist_ok=True)
    MANIFEST_PATH.write_text(expected, encoding="utf-8", newline="\n")
    print(f"Wrote {MANIFEST_PATH}")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
