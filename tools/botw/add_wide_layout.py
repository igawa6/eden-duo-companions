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
    # Move complete panels with their scroll/hit geometry and unchanged repeat
    # parameters. This also keeps the native text measurements and art sizes.
    return [x + EXTRA // 2, y, width, height]


def main():
    manifest = json.loads(MANIFEST.read_bytes())
    if (manifest["title_id"], manifest["canvas_w"], manifest["canvas_h"]) != (
        "01007EF00011E000", 1240, 1080
    ):
        raise ValueError("Expected the 1240x1080 Breath of the Wild manifest")
    if manifest.get("canvas_alt", {}).get("when") == "wide":
        manifest.pop("canvas_alt")
    manifest["canvas_wide"] = {"w": 1440, "h": 1080}
    for page in manifest["pages"]:
        name = page["id"]
        # Keep the entire Ready page on its original geometry for this pass.
        # Radial overlays, hit targets and scroll regions must stay aligned.
        if name == "ready":
            for obj in (*page["widgets"], *page.get("scrolls", [])):
                obj.pop("rect_alt", None)
            continue
        for widget in page["widgets"]:
            rect = wide_rect(name, widget)
            if rect != widget["rect"]:
                widget["rect_alt"] = rect
        for region in page.get("scrolls", []):
            x, y, width, height = region["rect"]
            region["rect_alt"] = [x + EXTRA // 2, y, width, height]

    MANIFEST.write_bytes(
        (json.dumps(manifest, ensure_ascii=False, separators=(",", ":")) + "\n").encode("utf-8")
    )


if __name__ == "__main__":
    main()
