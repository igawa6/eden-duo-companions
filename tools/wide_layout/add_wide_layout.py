#!/usr/bin/env python3
"""Add and verify 4:3 (1440x1080) `canvas_wide` alternate layouts for Eden Duo companions.

Usage:
  python3 tools/wide_layout/add_wide_layout.py --all             # apply to all configured packages
  python3 tools/wide_layout/add_wide_layout.py MetroidDread      # apply to one or more packages
  python3 tools/wide_layout/add_wide_layout.py --check --all     # verify 8:7 parity + layout lint

Design rules (Eden Duo 1.4.2+, runtime 26):
  - Default `canvas_w` (1240), `canvas_h` (1080), `min_runtime`, and every widget's `rect`
    remain untouched so 8:7 devices and older Eden Duo runtimes behave identically to main.
  - Top-level `"canvas_wide": {"w": 1440, "h": 1080}` enables the wide alternate layout.
  - Only widgets/scroll regions whose 4:3 geometry differs from 8:7 receive `rect_alt`.
  - Script is idempotent: re-running on an already-updated manifest strips previous wide fields
    first and regenerates the exact same output.
"""

from __future__ import annotations

import copy
import json
import os
import subprocess
import sys
from pathlib import Path
from typing import Any

W = 1240
H = 1080
W_WIDE = 1440
DX = W_WIDE - W      # 200
HALF_DX = DX // 2    # 100

ROOT = Path(__file__).resolve().parents[2]
PKGS_DIR = ROOT / "packages"


def shift_x(r: list[int], dx: int) -> list[int]:
    return [r[0] + dx, r[1], r[2], r[3]]


def set_alt(obj: dict[str, Any], r_alt: list[int]) -> None:
    if list(r_alt) != list(obj["rect"]):
        obj["rect_alt"] = list(r_alt)
    else:
        obj.pop("rect_alt", None)


def strip_wide(manifest: dict[str, Any]) -> dict[str, Any]:
    """Return a copy of manifest with all canvas_wide / rect_alt / wrap_width_alt and
    @screen.canvas_alt-gated twin widgets removed (for idempotency and 8:7 parity checks)."""
    out = copy.deepcopy(manifest)
    out.pop("canvas_wide", None)
    for page in out.get("pages", []):
        if "widgets" in page:
            page["widgets"] = [
                w for w in page["widgets"]
                if w.get("need_bind") != "@screen.canvas_alt"
                and not str(w.get("need_bind", "")).endswith(".wide")
            ]
            for w in page["widgets"]:
                w.pop("rect_alt", None)
                w.pop("wrap_width_alt", None)
        for s in page.get("scrolls", []):
            s.pop("rect_alt", None)
    if "derived" in out and isinstance(out["derived"], list):
        out["derived"] = [
            d for d in out["derived"]
            if not (isinstance(d, dict) and str(d.get("name", "")).endswith(".wide"))
        ]
    return out


def insert_canvas_wide(manifest: dict[str, Any]) -> dict[str, Any]:
    out: dict[str, Any] = {}
    inserted = False
    for k, v in manifest.items():
        if k == "canvas_wide":
            continue
        out[k] = v
        if k == "canvas_h":
            out["canvas_wide"] = {"w": W_WIDE, "h": H}
            inserted = True
    if not inserted:
        out["canvas_wide"] = {"w": W_WIDE, "h": H}
    return out


def is_full_width_chrome(w: dict[str, Any]) -> bool:
    """True for full-bleed backgrounds, dimmers, and edge-to-edge header/footer/divider bars."""
    r = w.get("rect")
    if not isinstance(r, list) or len(r) != 4:
        return False
    x, _, rw, rh = r
    if w.get("repeat") or w.get("x_bind") or w.get("scroll"):
        return False
    if w.get("type") not in ("rect", "image", "button"):
        return False
    return x <= 4 and rw >= W - 20 and rh > 0


# ---- Generic clean strategy: full-bleed backdrop + wide maps + centered content -----------------
def transform_center_with_full_bg(
    page: dict[str, Any],
    *,
    widen_full_maps: bool = True,
    keep_full_bars: bool = True,
    extra_full_width_pred=None,
) -> None:
    """Expand full-bleed backgrounds/bars (and optionally full-width maps) to 1440px,
    and center all interior widgets + scroll regions cleanly by +100px."""
    for w in page.get("widgets", []):
        r = w.get("rect")
        if not isinstance(r, list) or len(r) != 4:
            continue
        x, y, rw, rh = r

        if extra_full_width_pred and extra_full_width_pred(w):
            set_alt(w, [x, y, rw + DX, rh])
            continue

        if keep_full_bars and is_full_width_chrome(w):
            # Full-bleed bg or edge-to-edge bar: expand right edge to W_WIDE
            if x <= 0:
                set_alt(w, [0, y, max(W_WIDE, rw + DX), rh])
            else:
                set_alt(w, [x, y, rw + DX, rh])
            continue

        if widen_full_maps and w.get("type") == "map" and x <= 60 and (x + rw) >= W - 60:
            set_alt(w, [x, y, rw + DX, rh])
            continue

        # Shift all interior content by +100 (keeps relative alignment, x_bind offsets,
        # repeat grids, square icons, and text wrapping 100% intact).
        set_alt(w, shift_x(r, HALF_DX))

    for s in page.get("scrolls", []):
        sr = s.get("rect")
        if not isinstance(sr, list) or len(sr) != 4:
            continue
        set_alt(s, shift_x(sr, HALF_DX))


# ---- Bespoke flagship map/HUD transforms --------------------------------------------------------
def transform_metroid_dread(manifest: dict[str, Any]) -> None:
    """Metroid Dread: widen the full-width interactive map by +200, dock RESET VIEW right (+200),
    expand full-bleed backdrops to 1440, and center the top HUD & pause/items panels (+100)."""
    for page in manifest["pages"]:
        for w in page["widgets"]:
            r = w["rect"]
            x, y, rw, rh = r
            wid = w.get("id", "")
            if is_full_width_chrome(w):
                set_alt(w, [0 if x <= 0 else x, y, W_WIDE if x <= 0 else rw + DX, rh])
            elif wid == "dread_map":
                set_alt(w, [x, y, rw + DX, rh])
            elif wid == "map_reset_btn":
                set_alt(w, shift_x(r, DX))
            else:
                set_alt(w, shift_x(r, HALF_DX))


def transform_xc3(manifest: dict[str, Any]) -> None:
    """Xenoblade Chronicles 3:
    - main: full-screen 1440x1080 map, left tabs/filters/location stay at +0, top divider &
      gradient bars widen +200, right-side Gold/Save, action buttons, Travel/Floors drawers &
      scrolls dock right (+200).
    - party / quests / items: full-bleed background & gradients expand to 1440, content + scrolls
      center cleanly by +100.
    """
    for page in manifest["pages"]:
        pid = page["id"]
        if pid != "main":
            transform_center_with_full_bg(page, widen_full_maps=False)
            continue

        for idx, w in enumerate(page["widgets"]):
            r = w["rect"]
            x, y, rw, rh = r
            if w["type"] == "map" or is_full_width_chrome(w):
                set_alt(w, [0 if x <= 0 else x, y, W_WIDE if x <= 0 else rw + DX, rh])
            elif idx == 10 and rw >= 1200:  # top horizontal rule [16, 96, 1208, 8]
                set_alt(w, [x, y, rw + DX, rh])
            elif idx in range(11, 20):      # top-right Gold counter & Save button
                set_alt(w, shift_x(r, DX))
            elif idx >= 64:                 # right-side buttons, Travel/Floors drawers & bottom-right status
                set_alt(w, shift_x(r, DX))
            # Left tabs (5..9), filter pills (20..59), bottom-left location (61..63) stay at +0

        for s in page.get("scrolls", []):
            set_alt(s, shift_x(s["rect"], DX))


def transform_belmonts_curse(manifest: dict[str, Any]) -> None:
    """Belmont's Curse: widen full-width map [0,0,1240,930] -> [0,0,1440,930] and full-bleed
    bars, keep equipment picker & bottom controls cleanly centered (+100)."""
    for page in manifest["pages"]:
        transform_center_with_full_bg(page, widen_full_maps=True)


def transform_mlb(manifest: dict[str, Any]) -> None:
    """Mario & Luigi: Brothership: widen full-width field_map [0,140,1240,675] -> [0,140,1440,675]
    and full-bleed backdrops; keep framed ocean_map, overlays, and scroll lists centered (+100)."""
    for page in manifest["pages"]:
        pid = page["id"]
        for w in page["widgets"]:
            r = w["rect"]
            x, y, rw, rh = r
            if is_full_width_chrome(w):
                set_alt(w, [0 if x <= 0 else x, y, W_WIDE if x <= 0 else rw + DX, rh])
            elif w.get("id") == "field_map":
                set_alt(w, [0, y, W_WIDE, rh])
            elif pid == "title" and w.get("x_bind") in ("sea.back.x", "sea.front.x"):
                # Animated scrolling sea waves: widen so they span 1440 cleanly
                set_alt(w, [x, y, rw + DX, rh])
            else:
                set_alt(w, shift_x(r, HALF_DX))
        for s in page.get("scrolls", []):
            set_alt(s, shift_x(s["rect"], HALF_DX))


def transform_links_awakening(manifest: dict[str, Any]) -> None:
    """Link's Awakening: full-bleed backdrop expands to 1440; overworld + fixed-aspect dungeon
    grids + right sidebar shift cleanly by +100 so composite dungeon maps & markers stay aligned."""
    for page in manifest["pages"]:
        transform_center_with_full_bg(page, widen_full_maps=False)


def transform_va11halla(manifest: dict[str, Any]) -> None:
    """VA-11 HALL-A: full-bleed backdrop/bar surfaces expand to 1440; interactive bar counter,
    shaker, bottles, and dialog panel stay centered (+100) without stretching pixel art."""
    for page in manifest["pages"]:
        for w in page["widgets"]:
            r = w["rect"]
            x, y, rw, rh = r
            src = str(w.get("src", ""))
            # Keep pixel-art foreground panels/bar counter unstretched (center +100);
            # expand solid full-width rect veils/backdrops to 1440.
            if w["type"] == "rect" and is_full_width_chrome(w):
                set_alt(w, [0, y, W_WIDE, rh])
            elif src in ("file:bg_bar_window.png",) and x <= 4 and rw >= W - 20:
                set_alt(w, [0, y, W_WIDE, rh])
            else:
                set_alt(w, shift_x(r, HALF_DX))


# Package registry: maps package directory name -> transform function
PACKAGES: dict[str, Any] = {
    "BelmontsCurse": transform_belmonts_curse,
    "BindingOfIsaac": lambda m: [transform_center_with_full_bg(p, widen_full_maps=False) for p in m["pages"]],
    "CultOfTheLamb": lambda m: [transform_center_with_full_bg(p, widen_full_maps=False) for p in m["pages"]],
    "DaveTheDiver": lambda m: [transform_center_with_full_bg(p, widen_full_maps=False) for p in m["pages"]],
    "DragonQuest3HD2D": lambda m: [transform_center_with_full_bg(p, widen_full_maps=False) for p in m["pages"]],
    "EchoesOfWisdom": lambda m: [transform_center_with_full_bg(p, widen_full_maps=False) for p in m["pages"]],
    "ExplorersJournal": lambda m: [transform_center_with_full_bg(p, widen_full_maps=False) for p in m["pages"]],
    "FinalFantasyVI": lambda m: [transform_center_with_full_bg(p, widen_full_maps=False) for p in m["pages"]],
    "FireEmblemEngage": lambda m: [transform_center_with_full_bg(p, widen_full_maps=False) for p in m["pages"]],
    "FireEmblemThreeHouses": lambda m: [transform_center_with_full_bg(p, widen_full_maps=False) for p in m["pages"]],
    "LinksAwakening": transform_links_awakening,
    "MarioAndLuigiBrothership": transform_mlb,
    "MetroidDread": transform_metroid_dread,
    "MetroidPrimeRemastered": lambda m: [transform_center_with_full_bg(p, widen_full_maps=False) for p in m["pages"]],
    "MonsterSanctuary": lambda m: [transform_center_with_full_bg(p, widen_full_maps=False) for p in m["pages"]],
    "Persona3Portable": lambda m: [transform_center_with_full_bg(p, widen_full_maps=False) for p in m["pages"]],
    "Persona5Royal": lambda m: [transform_center_with_full_bg(p, widen_full_maps=True) for p in m["pages"]],
    "ResidentEvil4": lambda m: [transform_center_with_full_bg(p, widen_full_maps=False) for p in m["pages"]],
    "StarOceanTheSecondStoryR": lambda m: [transform_center_with_full_bg(p, widen_full_maps=False) for p in m["pages"]],
    "VA11HallA": transform_va11halla,
    "XenobladeChronicles3": transform_xc3,
}

# Packages whose generators handle canvas_wide natively (also verified by --check)
NATIVE_GEN_PACKAGES = [
    "MarioKart8Deluxe",
    "SkywardSwordHD",
    "SuperMarioOdyssey",
    "SuperMarioWonder",
]


def apply_wide_layout(pkg_name: str, manifest: dict[str, Any]) -> dict[str, Any]:
    """Idempotently apply the 4:3 canvas_wide layout for pkg_name to manifest dict."""
    if pkg_name not in PACKAGES:
        raise KeyError(f"Unknown package for wide_layout: {pkg_name}")
    if manifest.get("canvas_alt"):
        raise ValueError(f"{pkg_name} already defines portrait canvas_alt")
    base = strip_wide(manifest)
    out = insert_canvas_wide(base)
    PACKAGES[pkg_name](out)
    return out


def detect_indent(raw: str) -> int:
    for line in raw.splitlines()[1:15]:
        stripped = line.lstrip(" ")
        if stripped and len(line) > len(stripped):
            return len(line) - len(stripped)
    return 2


def process_package(pkg_name: str, write: bool = True) -> dict[str, Any]:
    mp = PKGS_DIR / pkg_name / "dualscreen" / "manifest.json"
    raw = mp.read_text(encoding="utf-8")
    is_compact = raw.count("\n") <= 2
    indent = detect_indent(raw)
    src = json.loads(raw)
    updated = apply_wide_layout(pkg_name, src)
    if write:
        if is_compact:
            text = json.dumps(updated, separators=(",", ":"), ensure_ascii=False) + "\n"
        else:
            text = json.dumps(updated, indent=indent, ensure_ascii=False) + "\n"
            if len(text.encode("utf-8")) > 3_500_000:
                text = json.dumps(updated, separators=(",", ":"), ensure_ascii=False) + "\n"
        mp.write_text(text, encoding="utf-8")
    return updated


def check_package(pkg_name: str, ref: str = "origin/main") -> list[str]:
    errors: list[str] = []
    rel = f"packages/{pkg_name}/dualscreen/manifest.json"
    cur_path = PKGS_DIR / pkg_name / "dualscreen" / "manifest.json"
    cur = json.loads(cur_path.read_text(encoding="utf-8"))

    if cur.get("canvas_w") != W or cur.get("canvas_h") != H:
        errors.append(f"default canvas changed: {cur.get('canvas_w')}x{cur.get('canvas_h')}")
    if cur.get("canvas_wide") != {"w": W_WIDE, "h": H}:
        errors.append(f"canvas_wide invalid: {cur.get('canvas_wide')}")

    # Check stripped parity against origin/main
    try:
        orig_raw = subprocess.check_output(["git", "-C", str(ROOT), "show", f"{ref}:{rel}"], stderr=subprocess.DEVNULL)
        orig = json.loads(orig_raw)
        if cur.get("min_runtime") != orig.get("min_runtime"):
            errors.append(f"min_runtime changed: {orig.get('min_runtime')} -> {cur.get('min_runtime')}")
        if strip_wide(cur) != orig:
            errors.append("stripped manifest differs from origin/main")
    except subprocess.CalledProcessError:
        pass

    # Check redundant rect_alt and scroll sync
    for p in cur.get("pages", []):
        pid = p.get("id", "?")
        red = sum(1 for w in p.get("widgets", []) if "rect_alt" in w and w["rect_alt"] == w["rect"])
        if red:
            errors.append(f"{pid}: {red} redundant rect_alt == rect")
        for s in p.get("scrolls", []):
            if "rect_alt" in s and s["rect_alt"] == s["rect"]:
                errors.append(f"{pid}: scroll {s.get('id')} redundant rect_alt")
            sid = s.get("id")
            kids_moved = any("rect_alt" in w for w in p.get("widgets", []) if w.get("scroll") == sid)
            if kids_moved and "rect_alt" not in s:
                errors.append(f"{pid}: scroll {sid} missing rect_alt")

    # Idempotency check for registry packages
    if pkg_name in PACKAGES:
        reapplied = apply_wide_layout(pkg_name, cur)
        if reapplied != cur:
            errors.append("not idempotent: re-applying add_wide_layout changes manifest")

    return errors


def main(argv: list[str]) -> int:
    check_mode = "--check" in argv
    all_mode = "--all" in argv
    targets = [a for a in argv if not a.startswith("-")]

    if all_mode:
        targets = sorted(PACKAGES.keys()) + (NATIVE_GEN_PACKAGES if check_mode else [])
    if not targets:
        print("Usage: add_wide_layout.py [--check] [--all | PackageName ...]")
        return 2

    failed = 0
    for pkg in targets:
        if check_mode:
            errs = check_package(pkg)
            status = "OK" if not errs else "FAIL: " + "; ".join(errs)
            print(f"  {pkg:<32} {status}")
            if errs:
                failed += 1
        else:
            out = process_package(pkg, write=True)
            n_alt = sum(1 for p in out["pages"] for w in p["widgets"] if "rect_alt" in w)
            n_sc = sum(1 for p in out["pages"] for s in p.get("scrolls", []) if "rect_alt" in s)
            print(f"  {pkg:<32} {len(out['pages']):>3} pages, {n_alt:>5} rect_alt, {n_sc:>2} scroll rect_alt")
    return 1 if failed else 0


if __name__ == "__main__":
    raise SystemExit(main(sys.argv[1:]))
