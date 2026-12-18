#!/usr/bin/env python3
"""Add the 1440x1080 layout to the Animal Crossing manifest."""

import json
from pathlib import Path
import re


MANIFEST = (Path(__file__).resolve().parents[2]
            / "packages/AnimalCrossingNH/dualscreen/manifest.json")
EXTRA = 200
TAB_EDGES = (16, 217, 419, 620, 821, 1023, 1224)
DOCK_PAGES = {"map", "bag", "critters", "diy", "today", "phone"}
BAG_SLOT_ID = re.compile(r"bag_(?:slot|eqo|fvo)_(\d+)$")
BAG_SLOT_BIND = re.compile(r"\bbag\.(\d+)\.(?:icon|num|name|count|fav)\b")


def bag_column(widget):
    """Return the pocket column shared by its drawing, label and touch layers."""
    match = BAG_SLOT_ID.match(widget.get("id", ""))
    if match:
        return int(match[1]) % 10
    if widget.get("hide_bind") == "bag.sel" and 0 <= widget.get("keep_min", -1) < 40:
        return widget["keep_min"] % 10
    for field in ("src_bind", "bind_text", "need_bind", "hide_bind"):
        match = BAG_SLOT_BIND.search(widget.get(field, ""))
        if match and int(match[1]) < 40:
            return int(match[1]) % 10
    src = widget.get("src", "")
    if "/bag/empty?" in src or "/bag/equip?" in src:
        # The empty mark and equipment badge do not carry a slot number.
        center = widget["rect"][0] + (20 if "/bag/empty?" in src else 76)
        return min(9, max(0, round((center - 124) / 110.2)))
    return None


def tab_rect(widget):
    x, y, width, height = widget["rect"]
    center = x + width / 2
    interval = next(((a, b) for a, b in zip(TAB_EDGES, TAB_EDGES[1:]) if a <= center < b), None)
    if interval is None:
        raise ValueError(f"Cannot place Animal Crossing dock widget outside the expected tabs: {widget['rect']}")
    left, right = interval
    left_shift = round((left - TAB_EDGES[0]) * EXTRA / (TAB_EDGES[-1] - TAB_EDGES[0]))
    right_shift = round((right - TAB_EDGES[0]) * EXTRA / (TAB_EDGES[-1] - TAB_EDGES[0]))
    if widget.get("id", "").startswith("tab_") or width == 193:
        return [x + left_shift, y, width + right_shift - left_shift, height]
    return [x + round((left_shift + right_shift) / 2), y, width, height]


def wide_rect(page, widget):
    x, y, width, height = widget["rect"]
    src = widget.get("src", "")
    if (x == 0 and width == 1240
            or src.startswith(("module:acnh/ui/dock?", "module:acnh/ui/bag/blob?"))
            or (width in (1200, 1216)
                and src.startswith(("module:acnh/ui/card?", "module:acnh/ui/panel/")))):
        return [x, y, width + EXTRA, height]
    if y >= 970 and (
        widget.get("id", "").startswith("tab_")
        or widget.get("bind_text", "").startswith("txt.tab.")
        or src.startswith(("module:acnh/ui/tabicon/", "module:acnh/ui/tabsel?",
                           "module:acnh/ui/capsule?w=193&"))
    ):
        return tab_rect(widget)

    shift = 0
    if page in {"waiting", "title", "version", "error"}:
        shift = EXTRA // 2
    elif page == "bag":
        shift = EXTRA // 2
        if y < 100:
            shift = 0 if x < 505 else EXTRA if x >= 1028 else 130
        elif y < 728 and not widget.get("on_tap", "").startswith("bag.star"):
            column = bag_column(widget)
            if column is not None:
                shift = 16 + round(168 * column / 9)
    elif page == "today":
        if y < 275 and x >= 620:
            shift = EXTRA
        elif 275 <= y < 648:
            # Move the whole task strip as a unit: the five cards share repeat_dx.
            shift = EXTRA // 2
        elif y >= 648 and x >= 744:
            shift = EXTRA // 2
    elif page == "phone":
        if widget.get("anim", {}).get("group") == "sheet":
            if y < 125:
                shift = EXTRA if x > 1000 else 0
            else:
                # Keep the selection badge in the same column as its tile.
                column = (widget["keep_min"] % 4 if src.startswith("module:acnh/ui/check?")
                          else min(3, max(0, int((x + width / 2 - 50) // 285))))
                shift = round(column * EXTRA / 3)
        elif x >= 1109 and y < 136:
            shift = EXTRA  # Theme button and its touch region.
        elif src.startswith("module:acnh/ui/block/") or (x == 620 and y in (470, 526)):
            shift = EXTRA // 2
    # Map axes, collection grids and phone apps share fixed animation clips or
    # live bindings with other widgets. Keep those groups in their original coordinates.
    return [x + shift, y, width, height]


def check_widget_blocks(pages):
    by_id = {page["id"]: page["widgets"] for page in pages}
    missing = (DOCK_PAGES | {"waiting", "title", "version", "error"}) - by_id.keys()
    if missing:
        raise ValueError(f"Missing Animal Crossing pages for wide placement: {', '.join(sorted(missing))}")
    for name in sorted(DOCK_PAGES):
        widgets = by_id[name]
        tabs = [w for w in widgets if w.get("id", "").startswith("tab_")]
        docks = [w for w in widgets if w.get("src", "").startswith("module:acnh/ui/dock?")]
        if (len(docks) != 2 or [w["id"] for w in tabs] != [f"tab_{i}" for i in range(6)]
                or [w["rect"][0] for w in tabs] != list(TAB_EDGES[:-1])):
            raise ValueError(f"Expected the six-tab dock widget block on the Animal Crossing {name} page")
    if any(not any(w.get("id") == f"bag_slot_{i}" for w in by_id["bag"]) for i in range(40)):
        raise ValueError("Expected all 40 pocket slots on the Animal Crossing bag page")
    phone = by_id["phone"]
    themes = {w.get("on_tap") for w in phone if w.get("anim", {}).get("group") == "sheet"}
    if not {f"theme.{i}" for i in range(21)} <= themes:
        raise ValueError("Expected the 21 theme buttons in the Animal Crossing phone sheet")


def main():
    manifest = json.loads(MANIFEST.read_bytes())
    if (manifest["title_id"], manifest["canvas_w"], manifest["canvas_h"]) != (
        "01006F8002326000", 1240, 1080
    ):
        raise ValueError("Expected the 1240x1080 Animal Crossing manifest")

    check_widget_blocks(manifest["pages"])
    # Keep the manifest in the same compact format as the release source.
    if manifest.get("canvas_alt", {}).get("when") == "wide":
        manifest.pop("canvas_alt")
    manifest["canvas_wide"] = {"w": 1440, "h": 1080}
    for page in manifest["pages"]:
        for widget in page["widgets"]:
            widget.pop("rect_alt", None)
            if widget["rect"][2:] == [1, 1]:
                continue  # The off-screen preloaders have no layout.
            rect = wide_rect(page["id"], widget)
            if rect != widget["rect"]:
                widget["rect_alt"] = rect
    MANIFEST.write_bytes(
        (json.dumps(manifest, ensure_ascii=False, separators=(",", ":")) + "\n").encode("utf-8")
    )


if __name__ == "__main__":
    main()
