#!/usr/bin/env python3
"""Add a wide layout to the Breath of the Wild companion."""

import json
from pathlib import Path


MANIFEST = (Path(__file__).resolve().parents[2]
            / "packages/BreathOfTheWild/dualscreen/manifest.json")
EXTRA = 200


def wide_rect(page, widget):
    x, y, width, height = widget["rect"]
    src = widget.get("src", "")
    key = widget.get("id", "")

    if key == "fx_probe":
        return widget["rect"]
    if x == 0 and width == 1240 and widget["type"] != "label":
        return [x, y, width + EXTRA, height]
    if src.endswith("#Gradation128_01^t") and widget.get("rotate") in (90, 270):
        # A rotated gradient's visible width is its unrotated height.
        return [x + EXTRA // 2, y - EXTRA // 2, width, height + EXTRA]
    if page == "tracker_map" and (x, width) in {(18, 1204), (20, 1200)}:
        return [x, y, width + EXTRA, height]
    if page == "map" and widget.get("x_bind") == "botw.map.overlay.quest.x":
        # This position is already projected using the active map rectangle.
        return widget["rect"]
    if page == "loading":
        return [x + (EXTRA if key == "ld_logo" else 0), y, width, height]
    if page == "ready":
        if key == "pg_ready_footer_rule":
            return [x, y, width + EXTRA, height]
        if (widget.get("need_bind") in {"botw.state.unknown", "module_error", "botw.state.menu_open"}
                or key == "ov_menu_caption"):
            return [x + EXTRA // 2, y, width, height]
        # The live radial/map overlays and their native outputs share an absolute
        # centre at (620, 464). Leave the ready page's live controls on that origin.
        return widget["rect"]
    # Move complete panels with their scroll/hit geometry and unchanged repeat
    # parameters. This also keeps the native text measurements and art sizes.
    return [x + EXTRA // 2, y, width, height]


def ready_navigation(widgets):
    # The artwork, label and touch rectangle are consecutive on the ready page.
    for action, left in (("inventory", 306), ("map", 590), ("quest", 873)):
        index = next(i for i, w in enumerate(widgets) if w.get("id") == f"rl_nav_ready_{action}_fill")
        art, label, tap = widgets[index:index + 3]
        if label["type"] != "label" or tap.get("on_tap") != action:
            raise ValueError(f"Unexpected ready-page navigation layers for {action}")
        _, y, _, height = art["rect"]
        art["rect_alt"] = tap["rect_alt"] = [left, y, 261, height]
        _, ly, lw, lh = label["rect"]
        label["rect_alt"] = [left + 130, ly, lw, lh]


def main():
    manifest = json.loads(MANIFEST.read_bytes())
    if (manifest["title_id"], manifest["canvas_w"], manifest["canvas_h"]) != (
        "01007EF00011E000", 1240, 1080
    ):
        raise ValueError("Expected the 1240x1080 Breath of the Wild manifest")
    manifest["canvas_alt"] = {"w": 1440, "h": 1080, "when": "wide"}
    for page in manifest["pages"]:
        name = page["id"]
        for widget in page["widgets"]:
            rect = wide_rect(name, widget)
            if rect != widget["rect"]:
                widget["rect_alt"] = rect
        if name == "ready":
            ready_navigation(page["widgets"])
        else:
            for region in page.get("scrolls", []):
                x, y, width, height = region["rect"]
                region["rect_alt"] = [x + EXTRA // 2, y, width, height]

    MANIFEST.write_bytes(
        (json.dumps(manifest, ensure_ascii=False, separators=(",", ":")) + "\n").encode("utf-8")
    )


if __name__ == "__main__":
    main()
