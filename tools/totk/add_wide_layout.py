#!/usr/bin/env python3
"""Add wide geometry to the read-only Tears of the Kingdom companion."""

import json
from pathlib import Path


MANIFEST = (Path(__file__).resolve().parents[2]
            / "packages/TearsOfTheKingdom/dualscreen/manifest.json")
WIDE = 1440
EXTRA = WIDE - 1240


def spread_controls(widgets, first, count, pitch, margin, wide_pitch, wide_width):
    """Move each control and its label/icon layers together."""
    for widget in widgets:
        x, y, width, height = widget["rect"]
        slot = min(count - 1, (x - first) // pitch)
        left = round(margin + slot * wide_pitch)
        if widget["type"] in {"button", "rect"}:
            widget["rect_alt"] = [left, y, round(margin + slot * wide_pitch + wide_width) - left, height]
        else:
            widget["rect_alt"] = [round(margin + slot * wide_pitch + (wide_width - width) / 2),
                                  y, width, height]


def wide_page(page):
    name = page["id"]
    widgets = page["widgets"]
    for widget in widgets:
        widget.pop("rect_alt", None)
        x, y, width, height = widget["rect"]
        shift = growth = 0
        if x == 0 and width == 1240:
            growth = EXTRA
        elif widget.get("need_bind") == "!module_ready" and x == 620:
            shift = EXTRA // 2
        elif name == "map" and x == 620:
            shift = EXTRA // 2  # Position-unavailable message over the map.
        elif name == "status" and y < 450:
            if x >= 800:
                shift = EXTRA
            elif (x, width) in {(30, 1180), (40, 620), (40, 900)}:
                growth = EXTRA
        elif name == "status" and 450 <= y < 990:
            if x == 30 and width == 590:
                growth = EXTRA // 2
            elif x == 650 and width == 560:
                shift = growth = EXTRA // 2
            elif 846 <= y < 990 and 52 <= x <= 554:
                shift = round((x - 52) // 114 * EXTRA / 8)
            elif x >= 650:
                shift = EXTRA // 2
                if 812 <= y < 920:
                    shift += round(min(3, (x - 670) // 110) * EXTRA / 6)
                elif x == 1200:
                    shift = EXTRA
        elif name == "inv" and 125 <= y < 990:
            # Move the grid and page button as a unit. The selected item panel
            # moves by the same amount, so the original 22px gap stays intact.
            shift = EXTRA // 2
            if x >= 780:
                if x == 780 and width == 430:
                    growth = EXTRA // 2
                else:
                    shift += EXTRA // 4
        elif name == "info" and y < 994:
            if width in {1120, 1140}:
                growth = EXTRA
            elif x >= 660:
                shift = EXTRA
        if shift or growth:
            widget["rect_alt"] = [x + shift, y, width + growth, height]

    navigation = [w for w in widgets if 1000 <= w["rect"][1] < 1060 and w["rect"][0] >= 30]
    spread_controls(navigation, 30, 4, 300, 29, 349, 335)
    if name == "map":
        modes = [w for w in widgets if 944 <= w["rect"][1] < 990]
        spread_controls(modes, 20, 5, 238, 29, 279, 266)
    if name == "inv":
        categories = [w for w in widgets if 20 <= w["rect"][1] < 125 and w["rect"][0] >= 30]
        spread_controls(categories, 30, 8, 148, 29, 174.5, 160.5)


def main():
    manifest = json.loads(MANIFEST.read_bytes())
    if (manifest["title_id"], manifest["canvas_w"], manifest["canvas_h"]) != (
        "0100F2C0115B6000", 1240, 1080
    ):
        raise ValueError("Expected the 1240x1080 Tears of the Kingdom manifest")
    if manifest.get("canvas_alt", {}).get("when") == "wide":
        manifest.pop("canvas_alt")
    manifest["canvas_wide"] = {"w": WIDE, "h": 1080}
    for page in manifest["pages"]:
        wide_page(page)
    MANIFEST.write_bytes((json.dumps(manifest, indent=1, ensure_ascii=False) + "\n").encode("utf-8"))


if __name__ == "__main__":
    main()
