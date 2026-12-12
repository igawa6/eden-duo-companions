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
  - Menus, cards, tab strips, bars, scroll lists, maps, and sidebars expand edge-to-edge to
    use the full 1440px width while keeping square icons, portraits, and text unstretched.
"""

from __future__ import annotations

import copy
import json
import subprocess
import sys
from pathlib import Path
from typing import Any

W = 1240
H = 1080
W_WIDE = 1440
DX = W_WIDE - W      # 200
HALF_DX = DX // 2    # 100

sys.path.insert(0, str(Path(__file__).resolve().parent))
import layout_engine  # noqa: E402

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
                if isinstance(w.get("scroll"), dict):
                    w["scroll"].pop("rect_alt", None)
        for s in page.get("scrolls", []):
            s.pop("rect_alt", None)
    if "derived" in out and isinstance(out["derived"], list):
        out["derived"] = [
            d for d in out["derived"]
            if not (isinstance(d, dict) and str(d.get("name", "")).endswith(".wide"))
        ]
        if not out["derived"] and not manifest.get("derived"):
            del out["derived"]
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


# ---- Container-Aware Responsive Edge-to-Edge 4:3 Engine -----------------------------------------
def edge_map(x: float, margin: int = 16) -> int:
    """Map an x-coordinate from 0..1240 to 0..1440 preserving outer margins cleanly."""
    if x <= margin:
        return int(round(x))
    if x >= W - margin:
        return int(round(x + DX))
    t = (x - margin) / (W - 2 * margin)
    return int(round(margin + t * (W_WIDE - 2 * margin)))


def is_fixed_aspect_widget(w: dict[str, Any]) -> bool:
    """True for icons, portraits, badges, discs, toggles, or small sprites that must NOT stretch."""
    t = w.get("type")
    r = w.get("rect", [0, 0, 0, 0])
    _, _, rw, rh = r
    if t in ("label", "value", "pips"):
        return True
    if rw <= 0 or rh <= 0:
        return True
    # Square / near-square icons, portraits, circular buttons, toggle switches
    if w.get("pill") and abs(rw - rh) <= 12:
        return True
    if t == "bar":
        # Square / circular gauges (e.g. Dave the Diver O2 tank 228x228) must NOT stretch horizontally
        ratio = rw / rh
        if 0.72 <= ratio <= 1.38 and max(rw, rh) <= 320:
            return True
    if t == "image":
        ratio = rw / rh
        if 0.65 <= ratio <= 1.55 and max(rw, rh) <= 320:
            return True
        # Small non-square sprites/badges/icons (e.g. arrows, keys, small chips)
        if rw <= 110 and rh <= 110:
            return True
    if t in ("rect", "button"):
        if rw <= 76 and rh <= 76:
            return True
        # Small toggle switch pills (e.g. 56x28)
        if w.get("pill") and rw <= 90 and rh <= 50:
            return True
    return False


def is_expandable_container(w: dict[str, Any]) -> bool:
    """True for cards, panels, tabs, bars, buttons, maps, dividers that should widen edge-to-edge."""
    r = w.get("rect", [0, 0, 0, 0])
    x, _, rw, rh = r
    if rw < 110 or rh <= 0:
        return False
    if w.get("x_bind"):
        return False
    if w.get("repeat_cols", 0) > 1 or w.get("repeat_dx", 0) != 0:
        return False
    if is_fixed_aspect_widget(w):
        return False
    t = w.get("type")
    if t in ("rect", "button", "bar", "map"):
        return True
    if t == "image":
        # Allow backgrounds, 9-slice frames, dividers, and wide panels/cards/tabs (aspect >= 1.55 or w >= 320)
        if w.get("fill") in ("slice", "tile"):
            return True
        if rw >= 320 or (rw / rh >= 1.55 and rw >= 140):
            return True
    return False


def transform_edge_fill(
    page: dict[str, Any],
    *,
    margin: int = 16,
    widen_maps: bool = True,
    keep_images_fixed: bool = False,
) -> None:
    """Responsive container-aware 1240 -> 1440 expansion:
    1. Scroll regions and expandable containers (cards, tabs, bars, panels, dividers, maps)
       expand cleanly across 1440 using `edge_map`.
    2. Fixed-aspect widgets (icons, portraits, labels, values, small buttons) keep their exact
       size and anchor to their tightest enclosing widened container's new left/right/center edge
       (or screen edges if top-level), preventing stretching, clipping, or edge gaps.
    """
    ws = page.get("widgets", [])
    scrolls = page.get("scrolls", [])

    # Step 1: Map scroll regions first (they act as enclosing containers for scrolled widgets)
    scroll_boxes: dict[str, tuple[list[int], list[int]]] = {}
    for s in scrolls:
        sr = s.get("rect")
        if not isinstance(sr, list) or len(sr) != 4:
            continue
        sx, sy, sw, sh = sr
        nx0 = edge_map(sx, margin)
        nx1 = edge_map(sx + sw, margin)
        n_sr = [nx0, sy, max(sw, nx1 - nx0), sh]
        set_alt(s, n_sr)
        scroll_boxes[s["id"]] = (sr, n_sr)

    # Step 2: Map expandable containers (and record them as parent boxes for child pinning)
    # Each entry: (orig_rect, new_rect, area)
    parent_boxes: list[tuple[list[int], list[int], int]] = []
    mapped: dict[int, list[int]] = {}

    for idx, w in enumerate(ws):
        r = w.get("rect")
        if not isinstance(r, list) or len(r) != 4:
            continue
        x, y, rw, rh = r

        if is_full_width_chrome(w):
            if keep_images_fixed and w.get("type") == "image":
                continue
            nr = [0 if x <= 0 else x, y, max(W_WIDE, rw + DX) if x <= 0 else rw + DX, rh]
            mapped[idx] = nr
            if rh < H - 40:  # full-width header/footer bar, not full-screen bg
                parent_boxes.append((r, nr, rw * rh))
            continue

        if w.get("type") == "map":
            if widen_maps:
                nx0 = edge_map(x, margin)
                nx1 = edge_map(x + rw, margin)
                nr = [nx0, y, max(rw, nx1 - nx0), rh]
                mapped[idx] = nr
                parent_boxes.append((r, nr, rw * rh))
            continue

        if keep_images_fixed and w.get("type") == "image":
            continue

        # Scrolled row container (vertical list item bar/card inside a scroll region)
        sid = w.get("scroll")
        if sid and sid in scroll_boxes:
            osr, nsr = scroll_boxes[sid]
            if is_expandable_container(w) and rw >= osr[2] * 0.45:
                # Expand proportionally inside the scroll region
                rel0 = (x - osr[0]) / max(1, osr[2])
                rel1 = (x + rw - osr[0]) / max(1, osr[2])
                nx0 = int(round(nsr[0] + rel0 * nsr[2]))
                nx1 = int(round(nsr[0] + rel1 * nsr[2]))
                nr = [nx0, y, max(rw, nx1 - nx0), rh]
                mapped[idx] = nr
                parent_boxes.append((r, nr, rw * rh))
            continue

        if is_expandable_container(w):
            # Ignore huge off-canvas / overhanging background layers (x < -40 or x+w > W+40)
            if x < -40 or (x + rw) > W + 40:
                if rw >= W:
                    mapped[idx] = [x, y, rw + DX, rh]
                else:
                    mapped[idx] = shift_x(r, HALF_DX)
                continue
            nx0 = edge_map(x, margin)
            nx1 = edge_map(x + rw, margin)
            nr = [nx0, y, max(rw, nx1 - nx0), rh]
            mapped[idx] = nr
            parent_boxes.append((r, nr, rw * rh))

    # Sort parent boxes smallest-area first so children match their tightest enclosing card/tab
    parent_boxes.sort(key=lambda b: b[2])

    def find_parent(w: dict[str, Any], r: list[int]) -> tuple[list[int], list[int]] | None:
        sid = w.get("scroll")
        x, y, rw, rh = r
        t = w.get("type")
        align = w.get("align", "left")
        # In Eden Duo, label/value with align center/right anchor directly at rect[0] (x),
        # NOT at x + rw/2 or x + rw!
        if t in ("label", "value") and align in ("center", "right"):
            cx = float(x)
            eff_w = 0
        else:
            cx = x + rw / 2.0
            eff_w = rw
        cy = y + rh / 2.0
        for pr, pnr, _ in parent_boxes:
            px0, py0, pw, ph = pr
            px1, py1 = px0 + pw, py0 + ph
            if (px0 - 10) <= cx <= (px1 + 10) and (py0 - 14) <= cy <= (py1 + 14):
                # Ensure widget isn't much wider than the candidate parent
                if eff_w <= pw + 24:
                    return pr, pnr
        if sid and sid in scroll_boxes:
            return scroll_boxes[sid]
        return None

    # Step 3: Place all remaining fixed-aspect / label / value / x_bind / repeat widgets
    for idx, w in enumerate(ws):
        r = w.get("rect")
        if not isinstance(r, list) or len(r) != 4:
            continue
        if idx in mapped:
            nr = mapped[idx]
            set_alt(w, nr)
            if "wrap_width" in w and nr[2] > r[2]:
                w["wrap_width_alt"] = int(w["wrap_width"] + (nr[2] - r[2]))
            continue

        x, y, rw, rh = r
        t = w.get("type")
        align = w.get("align", "left")
        is_text_anchor = t in ("label", "value")

        # Horizontal repeat grids (repeat_cols > 1 or repeat_dx != 0): shift by parent delta
        if w.get("repeat_cols", 0) > 1 or w.get("repeat_dx", 0) != 0:
            par = find_parent(w, r)
            if par:
                pr, pnr = par
                dw_p = pnr[2] - pr[2]
                dx_p = pnr[0] - pr[0]
                set_alt(w, [x + dx_p + dw_p // 2, y, rw, rh])
            else:
                set_alt(w, shift_x(r, HALF_DX))
            continue

        # x_bind widgets: shift cleanly with their parent container's left edge
        if w.get("x_bind"):
            par = find_parent(w, r)
            if par:
                pr, pnr = par
                dx_p = pnr[0] - pr[0]
                set_alt(w, [x + dx_p, y, rw, rh])
            else:
                set_alt(w, shift_x(r, HALF_DX))
            continue

        par = find_parent(w, r)
        if par:
            pr, pnr = par
            px0, _, pw, _ = pr
            npx0, _, npw, _ = pnr
            px1, npx1 = px0 + pw, npx0 + npw
            dw_p = npw - pw

            # Widening left-aligned bounding-box labels that span most of their parent
            if is_text_anchor and align == "left" and rw >= pw * 0.55 and rw >= 160:
                nx = npx0 + (x - px0)
                nw = rw + dw_p
                set_alt(w, [nx, y, nw, rh])
                if "wrap_width" in w:
                    w["wrap_width_alt"] = int(w["wrap_width"] + dw_p)
                continue

            parent_cx = px0 + pw / 2.0
            new_parent_cx = npx0 + npw / 2.0

            if is_text_anchor and align == "center":
                # Anchor point is x directly: map proportionally inside parent so multi-column
                # centered labels (e.g. Dawn/Morning/Afternoon/Dusk/Night) AND single centered
                # button labels (e.g. Settings/Wonder Mail) both land dead-center!
                frac = (x - px0) / max(1.0, pw)
                nx = int(round(npx0 + frac * npw))
            elif is_text_anchor and align == "right":
                # Anchor point is x directly: only pin to parent's right edge if ACTUALLY near
                # parent's right edge; otherwise map proportionally (fixes FF6 KO/MP, FE Engage Lvl/Mov,
                # FE3H 42 ->, Dave the Diver O2)!
                dist_r_pt = px1 - x
                dist_l_pt = x - px0
                if dist_r_pt <= 90 and dist_r_pt < dist_l_pt:
                    nx = int(round(npx1 - dist_r_pt))
                elif dist_l_pt <= 90 and dist_l_pt < dist_r_pt:
                    nx = int(round(npx0 + dist_l_pt))
                else:
                    frac = (x - px0) / max(1.0, pw)
                    nx = int(round(npx0 + frac * npw))
            else:
                dist_l = x - px0
                dist_r = px1 - (x + rw)
                w_cx = x + rw / 2.0
                if abs(dist_l - dist_r) <= 12 and rw > 0:
                    # Horizontally centered inside parent (e.g. Dave the Diver circular O2 gauge)
                    nx = int(round(new_parent_cx - rw / 2.0))
                elif align == "center" and rw > 0 and abs(w_cx - parent_cx) <= max(40, pw * 0.14):
                    nx = int(round(new_parent_cx - rw / 2.0))
                elif rw > 0 and dist_r <= 90 and dist_r < dist_l:
                    nx = int(round(npx1 - (px1 - x)))
                elif dist_l <= 95 and dist_l <= dist_r:
                    nx = int(round(npx0 + dist_l))
                else:
                    frac = (w_cx - px0) / max(1.0, pw)
                    nx = int(round(npx0 + frac * npw - rw / 2.0))
            set_alt(w, [nx, y, rw, rh])
            if "wrap_width" in w and dw_p > 0 and (x - px0) <= 130 and w["wrap_width"] >= pw * 0.5:
                w["wrap_width_alt"] = int(w["wrap_width"] + dw_p)
        else:
            # Top-level unparented widget: anchor to left edge, right edge, or edge_map center
            if is_text_anchor and align in ("center", "right"):
                if align == "right" and (W - x) <= 180:
                    nx = x + DX
                elif x <= 140 and align != "center":
                    nx = x
                else:
                    nx = edge_map(x, margin)
            elif x >= W - 180 and rw <= 180:
                nx = x + DX
            elif x <= 140 and align != "center":
                nx = x
            else:
                cx_new = edge_map(x + rw / 2.0, margin)
                nx = int(round(cx_new - rw / 2.0))
            set_alt(w, [nx, y, rw, rh])


# ---- Bespoke Flagship Package Transforms --------------------------------------------------------
def transform_metroid_dread(manifest: dict[str, Any]) -> None:
    """Metroid Dread: widen full-width map +200, dock RESET VIEW right (+200), expand backdrops
    to 1440, center top HUD & pause/items 2-column screen edge-to-edge."""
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
            elif y >= 190 and x >= 640:
                # Right column of pause/items overlay shifts +150; left column stays at +40
                set_alt(w, shift_x(r, 150))
            elif y >= 190 and x <= 60:
                set_alt(w, [x + 40, y, rw + 100 if rw >= 500 else rw, rh])
            else:
                set_alt(w, shift_x(r, HALF_DX))


def transform_metroid_prime(manifest: dict[str, Any]) -> None:
    """Metroid Prime Remastered:
    - main_menu: full-bleed 1440 background, centered logo/buttons.
    - status: left visor rail (x < 225) flush left (+0), right arm-cannon rail (x >= 1015) flush
      right (+200), center housing/viewport/scrolls/bottom 3 tabs expand +200 to fill 1440px!
    """
    for page in manifest["pages"]:
        if page["id"] == "main_menu":
            transform_edge_fill(page, margin=24, widen_maps=False)
            continue

        # status page: left rail [0..220], center [220..1020] -> [220..1220], right rail [1020..1240] -> [1220..1440]
        for s in page.get("scrolls", []):
            sr = s["rect"]
            sx, sy, sw, sh = sr
            if sx <= 260:
                # Left list (250..508) -> widen +60
                set_alt(s, [sx, sy, sw + 60, sh])
            else:
                # Right article (530..990) -> shift +60, widen +140 (590..1190)
                set_alt(s, [sx + 60, sy, sw + 140, sh])

        for w in page["widgets"]:
            r = w["rect"]
            x, y, rw, rh = r
            src = str(w.get("src", ""))
            # Full center housing image [84, 0, 1071, 1080] -> [84, 0, 1271, 1080]
            if "housing-center" in src:
                set_alt(w, [x, y, rw + DX, rh])
                continue
            # Left rail (visor paddles, side housing cut, visor seam)
            if x + rw <= 228 or (x <= 10 and rw <= 240):
                continue  # stays at +0!
            # Right rail (arm cannon paddles, settings cap, right side housing cut)
            if x >= 1008:
                set_alt(w, shift_x(r, DX))
                continue
            # Bottom 3 navigation tabs (y >= 950): INVENTORY [230..480], MAP [490..750], LOG BOOK [760..1010]
            if y >= 950:
                cx = x + rw / 2.0
                if rw >= 200:
                    # Map 230..1010 (780px) -> 230..1210 (980px)
                    t0 = (x - 230) / 780.0
                    t1 = (x + rw - 230) / 780.0
                    nx0 = int(round(230 + t0 * 980))
                    nx1 = int(round(230 + t1 * 980))
                    set_alt(w, [nx0, y, nx1 - nx0, rh])
                else:
                    tc = (cx - 230) / 780.0
                    set_alt(w, [int(round(230 + tc * 980 - rw / 2.0)), y, rw, rh])
                continue
            # Center viewport / map / overlays / popups (x in 220..1020)
            sid = w.get("scroll")
            if sid:
                if x <= 510:
                    set_alt(w, [x, y, rw + 60 if rw >= 160 else rw, rh])
                else:
                    set_alt(w, [x + 60, y, rw + 140 if rw >= 200 else rw, rh])
                    if "wrap_width" in w and w["wrap_width"] >= 200:
                        w["wrap_width_alt"] = int(w["wrap_width"] + 140)
            elif rw >= 600:
                set_alt(w, [x, y, rw + DX, rh])
            elif x >= 510 and rw >= 350:
                # Right logbook / map-info detail card [514, 438, 490, 508] and its divider/bars
                set_alt(w, [x + 60, y, rw + 140, rh])
            elif 510 <= x <= 560 and y >= 440 and y <= 540 and rw == 0:
                # Header label inside right detail card ([530, 457, 0, 0])
                set_alt(w, [x + 60, y, rw, rh])
            elif 280 <= y <= 390 and 600 <= x <= 990 and rw <= 100:
                # Settings modal horizontal button row (5 / 10 / 15 / 20): shift together +100
                set_alt(w, shift_x(r, HALF_DX))
            elif x >= 760:
                set_alt(w, shift_x(r, DX))
            elif x <= 320:
                pass  # stays near left edge of center viewport
            else:
                set_alt(w, shift_x(r, HALF_DX))


def transform_belmonts_curse(manifest: dict[str, Any]) -> None:
    """Belmont's Curse: full-bleed 1440x930 map, left corner Equipment & top-left 3-piece HUD panel
    flush left (+0), right corner Pin & controls flush right (+200), center toggle/modals centered
    (+100), equipment picker widened."""
    for page in manifest["pages"]:
        for s in page.get("scrolls", []):
            sr = s["rect"]
            set_alt(s, [sr[0], sr[1], sr[2] + DX, sr[3]])
        for w in page["widgets"]:
            r = w["rect"]
            x, y, rw, rh = r
            if w.get("type") == "map" or is_full_width_chrome(w):
                set_alt(w, [0 if x <= 0 else x, y, W_WIDE if x <= 0 else rw + DX, rh])
            elif y == 0 and rw == 620 and x == 0:
                set_alt(w, [0, 0, 720, rh])
            elif y == 0 and rw == 620 and x == 620:
                set_alt(w, [720, 0, 720, rh])
            elif w.get("scroll"):
                set_alt(w, [x, y, rw + DX if rw >= 800 else rw, rh])
            elif y == 26 and rh == 385 and x <= 600:
                # 3-piece top-left HUD bar ([14, 288], [302, 242], [544, 370]) stays joined flush left
                pass
            elif x == 389 and y in (60, 112):
                # Title/sub-area labels inside the top-left HUD bar stay joined flush left
                pass
            elif x >= 820:
                set_alt(w, shift_x(r, DX))
            elif x + rw <= 420 and y >= 740:
                pass  # bottom-left Equipment button stays flush left (+0)
            elif x <= 380 and y < 220 and rw < 420:
                pass  # top-left chrome stays flush left (+0)
            elif rw >= 820:
                set_alt(w, [x, y, rw + DX, rh])
            else:
                set_alt(w, shift_x(r, HALF_DX))


def transform_xc3(manifest: dict[str, Any]) -> None:
    """Xenoblade Chronicles 3:
    - main: full-screen 1440x1080 map, left tabs/filters/location stay at +0, top divider &
      gradient bars widen +200, right-side Gold/Save, buttons, Travel/Floors drawers dock right (+200).
    - party / quests / items: top nav bar edge-to-edge, two-column panels & scrolls expand across 1440!
    """
    for page in manifest["pages"]:
        pid = page["id"]
        if pid != "main":
            transform_edge_fill(page, margin=16, widen_maps=False)
            continue

        for idx, w in enumerate(page["widgets"]):
            r = w["rect"]
            x, y, rw, rh = r
            if w["type"] == "map" or is_full_width_chrome(w):
                set_alt(w, [0 if x <= 0 else x, y, W_WIDE if x <= 0 else rw + DX, rh])
            elif idx == 10 and rw >= 1200:
                set_alt(w, [x, y, rw + DX, rh])
            elif idx in range(11, 20) or idx >= 64:
                set_alt(w, shift_x(r, DX))
        for s in page.get("scrolls", []):
            set_alt(s, shift_x(s["rect"], DX))


def transform_p3p(manifest: dict[str, Any]) -> None:
    """Persona 3 Portable: full-bleed 1440 backgrounds, left yellow bar & menu left-anchored (+0),
    right dark diagonal pane/clock/status docked right (+200), full-span bars/scrolls widened +200."""
    for page in manifest["pages"]:
        pid = page["id"]
        if pid == "start":
            transform_edge_fill(page, margin=24, widen_maps=False)
            continue
        for s in page.get("scrolls", []):
            sr = s["rect"]
            set_alt(s, [sr[0], sr[1], sr[2] + DX, sr[3]])
        for w in page["widgets"]:
            r = w["rect"]
            x, y, rw, rh = r
            src = str(w.get("src", ""))
            if is_full_width_chrome(w):
                set_alt(w, [0 if x <= 0 else x, y, W_WIDE if x <= 0 else rw + DX, rh])
            elif "bg_" in src and rw >= 1100:
                set_alt(w, [0, y, W_WIDE, rh])
            elif x >= 420 and x + rw >= 1150 and rw >= 500:
                # Right-side diagonal panel (e.g. [400..1240] on home): extend right edge to 1440
                set_alt(w, [x + 100, y, rw + 100, rh])
            elif w.get("scroll"):
                if rw >= 800:
                    set_alt(w, [x, y, rw + DX, rh])
                elif x >= 820:
                    set_alt(w, shift_x(r, DX))
            elif rw >= 900:
                set_alt(w, [x, y, rw + DX, rh])
            elif x >= 880 or w.get("align") == "right":
                set_alt(w, shift_x(r, DX))
            elif x <= 460:
                pass  # left yellow stripe, MAIN title, left menu list stay flush left (+0)
            else:
                set_alt(w, shift_x(r, HALF_DX))


def transform_isaac(manifest: dict[str, Any]) -> None:
    """Binding of Isaac: Wii U wood backdrop 1440, left scrap/HUD stays flush left (+0),
    parchment sheet & map/items/room frame widen +200 to fill 1440, right tabs shift +200."""
    for page in manifest["pages"]:
        if page["id"] == "standby":
            for w in page["widgets"]:
                r = w["rect"]
                if is_full_width_chrome(w):
                    set_alt(w, [0, r[1], W_WIDE, r[3]])
                else:
                    set_alt(w, shift_x(r, HALF_DX))
            continue
        for w in page["widgets"]:
            r = w["rect"]
            x, y, rw, rh = r
            if isinstance(w.get("scroll"), dict) and "rect" in w["scroll"]:
                sr = w["scroll"]["rect"]
                set_alt(w["scroll"], shift_x(sr, HALF_DX))
            if is_full_width_chrome(w):
                set_alt(w, [0, y, W_WIDE, rh])
            elif (x < 249 and x + rw <= 265) or (258 <= x <= 265 and rw <= 20 and rh <= 20):
                pass  # left scrap, HUD panel (+3px outline copies), and left-pane pager dots stay flush left (+0)
            elif x >= 249 and rw >= 900:
                # Main parchment sheet / sheetframe [250..1240+] expands +200w
                set_alt(w, [x, y, rw + DX, rh])
            elif y < 150 and x >= 620:
                # Top-right page tabs (MAP / ITEMS / ROOM) & active/pickup HUD shift +200
                set_alt(w, shift_x(r, DX))
            elif x >= 980 and y < 260:
                set_alt(w, shift_x(r, DX))
            else:
                # Interior map rooms / item icons / stats center inside the widened sheet (+100)
                set_alt(w, shift_x(r, HALF_DX))


def transform_links_awakening(manifest: dict[str, Any]) -> None:
    """Link's Awakening:
    - map: full-bleed bg 1440; left map/dungeon paper stays anchored (+60 centered feel) while
      right sidebar [1016..1226] docks right (+200 -> 1216..1426) and overworld map widens +200!
    - gear/items: full-bleed bg 1440, evenly expanded edge-to-edge panels.
    """
    for page in manifest["pages"]:
        pid = page["id"]
        if pid == "standby":
            for w in page["widgets"]:
                r = w["rect"]
                set_alt(w, [0, r[1], W_WIDE, r[3]] if is_full_width_chrome(w) else shift_x(r, HALF_DX))
        elif pid == "map":
            for w in page["widgets"]:
                r = w["rect"]
                x, y, rw, rh = r
                if is_full_width_chrome(w):
                    set_alt(w, [0, y, W_WIDE, rh])
                elif x >= 1005:
                    # Right sidebar (hearts, rupees, buttons, compass) docks flush right (+200)
                    set_alt(w, shift_x(r, DX))
                elif w.get("id") == "map_overworld" or (x <= 26 and rw >= 970 and rh >= 830 and "Dgn" not in str(w.get("src", "")) and "dgn" not in str(w.get("id", ""))):
                    # Paper backdrop & interactive overworld map expand +200 to fill up to right sidebar!
                    set_alt(w, [x, y, rw + DX, rh])
                else:
                    # Fixed-aspect dungeon grids + markers center cleanly (+100) inside widened paper
                    set_alt(w, shift_x(r, HALF_DX))
        else:
            transform_edge_fill(page, margin=24, widen_maps=False)


def transform_mlb(manifest: dict[str, Any]) -> None:
    """Mario & Luigi: Brothership: widen full-width field_map & full-bleed panels edge-to-edge,
    dock left/right corner chrome, expand mission/plugs scroll frames across 1440."""
    for page in manifest["pages"]:
        pid = page["id"]
        if pid == "title":
            for w in page["widgets"]:
                r = w["rect"]
                if is_full_width_chrome(w):
                    set_alt(w, [0, r[1], W_WIDE, r[3]])
                elif w.get("x_bind") in ("sea.back.x", "sea.front.x"):
                    set_alt(w, [r[0], r[1], r[2] + DX, r[3]])
                else:
                    set_alt(w, shift_x(r, HALF_DX))
        elif pid == "battle":
            transform_edge_fill(page, margin=16, widen_maps=False)
        else:
            transform_edge_fill(page, margin=16, widen_maps=True)


def transform_re4(manifest: dict[str, Any]) -> None:
    """Resident Evil 4:
    - field: dock the 253px right weapon rail (x >= 985, y < 955) cleanly flush right (+200)
      so its 3-piece weapon frames stay pixel-tight; expand the main map/top-bar/bottom-bar +200.
    - all other pages (case, key_items, mercenaries, etc.): container-aware edge-to-edge expansion.
    """
    for page in manifest["pages"]:
        if page["id"] != "field":
            transform_edge_fill(page, margin=16, widen_maps=True)
            continue

        # Split field page cleanly: right weapon rail (x >= 985, y < 955) shifts +200 intact;
        # bottom bar (y >= 955) expands edge-to-edge; left map/header (x < 985, y < 955) widens +200.
        bottom_widgets = []
        for idx, w in enumerate(page["widgets"]):
            r = w["rect"]
            x, y, rw, rh = r
            if y >= 955:
                bottom_widgets.append(w)
                continue
            if is_full_width_chrome(w):
                set_alt(w, [0 if x <= 0 else x, y, W_WIDE if x <= 0 else rw + DX, rh])
            elif x >= 985:
                set_alt(w, shift_x(r, DX))
            elif w.get("type") == "map" or (x <= 120 and rw >= 700):
                set_alt(w, [x, y, rw + DX, rh])
            elif x >= 820:
                set_alt(w, shift_x(r, DX))
            elif x <= 200:
                pass  # left corner health/HUD stays flush left (+0)
            else:
                set_alt(w, shift_x(r, HALF_DX))

        # Run edge-fill on bottom bar widgets as a mini virtual page
        if bottom_widgets:
            transform_edge_fill({"widgets": bottom_widgets, "scrolls": []}, margin=16, widen_maps=False)


def transform_va11halla(manifest: dict[str, Any]) -> None:
    """VA-11 HALL-A: expand full-bleed backdrops/bar window/counter to 1440; keep pixel-art
    drink-mixer panel unstretched and centered (+100) so bottled ingredients stay crisp."""
    for page in manifest["pages"]:
        for w in page["widgets"]:
            r = w["rect"]
            x, y, rw, rh = r
            src = str(w.get("src", ""))
            if w["type"] == "rect" and is_full_width_chrome(w):
                set_alt(w, [0, y, W_WIDE, rh])
            elif any(k in src for k in ("bg_bar_window", "bg_neon_", "bar_counter", "bar_top_dim", "bar_shadow", "dither_16")) and rw >= W - 20:
                set_alt(w, [0, y, W_WIDE, rh])
            else:
                set_alt(w, shift_x(r, HALF_DX))


def transform_engine(manifest: dict[str, Any], hints: Any = None) -> None:
    """Relationship-preserving widening of every page (layout_engine.widen_page)."""
    needed: list[dict[str, Any]] = []
    for page in manifest["pages"]:
        if "widgets" in page:
            for d in layout_engine.widen_page(page, hints=hints):
                if d not in needed:
                    needed.append(d)
    if needed:
        derived = manifest.setdefault("derived", [])
        for d in needed:
            if d not in derived:
                derived.append(d)


ENGINE_PACKAGES = sorted([
    "BelmontsCurse", "BindingOfIsaac", "CultOfTheLamb", "DaveTheDiver", "DragonQuest3HD2D",
    "EchoesOfWisdom", "ExplorersJournal", "FinalFantasyVI", "FireEmblemEngage",
    "FireEmblemThreeHouses", "LinksAwakening", "MarioAndLuigiBrothership", "MetroidDread",
    "MetroidPrimeRemastered", "MonsterSanctuary", "Persona3Portable", "Persona5Royal",
    "ResidentEvil4", "StarOceanTheSecondStoryR", "VA11HallA", "XenobladeChronicles3",
])

# Package registry: maps package directory name -> transform function
PACKAGES: dict[str, Any] = {
    "BelmontsCurse": transform_belmonts_curse,
    "BindingOfIsaac": transform_isaac,
    "CultOfTheLamb": lambda m: [transform_edge_fill(p, margin=16) for p in m["pages"]],
    "DaveTheDiver": lambda m: [transform_edge_fill(p, margin=16) for p in m["pages"]],
    "DragonQuest3HD2D": lambda m: [transform_edge_fill(p, margin=16) for p in m["pages"]],
    "EchoesOfWisdom": lambda m: [transform_edge_fill(p, margin=16) for p in m["pages"]],
    "ExplorersJournal": lambda m: [transform_edge_fill(p, margin=24) for p in m["pages"]],
    "FinalFantasyVI": lambda m: [transform_edge_fill(p, margin=32) for p in m["pages"]],
    "FireEmblemEngage": lambda m: [transform_edge_fill(p, margin=16) for p in m["pages"]],
    "FireEmblemThreeHouses": lambda m: [transform_edge_fill(p, margin=16) for p in m["pages"]],
    "LinksAwakening": transform_links_awakening,
    "MarioAndLuigiBrothership": transform_mlb,
    "MetroidDread": transform_metroid_dread,
    "MetroidPrimeRemastered": transform_metroid_prime,
    "MonsterSanctuary": lambda m: [transform_edge_fill(p, margin=16) for p in m["pages"]],
    "Persona3Portable": transform_p3p,
    "Persona5Royal": lambda m: [transform_edge_fill(p, margin=24, widen_maps=True) for p in m["pages"]],
    "ResidentEvil4": transform_re4,
    "StarOceanTheSecondStoryR": lambda m: [transform_edge_fill(p, margin=16) for p in m["pages"]],
    "VA11HallA": transform_va11halla,
    "XenobladeChronicles3": transform_xc3,
}

for _pkg in ENGINE_PACKAGES:
    PACKAGES[_pkg] = transform_engine

NATIVE_GEN_PACKAGES = [
    "MarioKart8Deluxe",
    "SkywardSwordHD",
    "SuperMarioOdyssey",
    "SuperMarioWonder",
]


def apply_wide_layout(pkg_name: str, manifest: dict[str, Any]) -> dict[str, Any]:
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
    if write and updated != json.loads(raw):   # unchanged content: keep the file's own format
        if is_compact:
            text = json.dumps(updated, separators=(",", ":"), ensure_ascii=False) + "\n"
        else:
            text = json.dumps(updated, indent=indent, ensure_ascii=False) + "\n"
            if len(text.encode("utf-8")) > 3_500_000:
                text = json.dumps(updated, separators=(",", ":"), ensure_ascii=False) + "\n"
        if not raw.endswith("\n"):
            text = text.rstrip("\n")
        mp.write_text(text, encoding="utf-8")
        gen = NATIVE_FORMAT_GENERATORS.get(pkg_name)
        if gen:   # the generator writes its own line layout (and calls apply_wide_layout itself)
            subprocess.run([sys.executable, str(ROOT / gen)], check=True, capture_output=True)
    return updated


# Packages whose generator writes a custom JSON line layout that json.dumps cannot reproduce.
NATIVE_FORMAT_GENERATORS = {
    "XenobladeChronicles3": "tools/xenoblade-chronicles-3/gen_manifest.py",
}


def check_package(pkg_name: str, ref: str = "origin/main") -> list[str]:
    errors: list[str] = []
    rel = f"packages/{pkg_name}/dualscreen/manifest.json"
    cur_path = PKGS_DIR / pkg_name / "dualscreen" / "manifest.json"
    cur = json.loads(cur_path.read_text(encoding="utf-8"))

    if cur.get("canvas_w") != W or cur.get("canvas_h") != H:
        errors.append(f"default canvas changed: {cur.get('canvas_w')}x{cur.get('canvas_h')}")
    if cur.get("canvas_wide") != {"w": W_WIDE, "h": H}:
        errors.append(f"canvas_wide invalid: {cur.get('canvas_wide')}")

    try:
        orig_raw = subprocess.check_output(["git", "-C", str(ROOT), "show", f"{ref}:{rel}"], stderr=subprocess.DEVNULL)
        orig = json.loads(orig_raw)
        if cur.get("min_runtime") != orig.get("min_runtime"):
            errors.append(f"min_runtime changed: {orig.get('min_runtime')} -> {cur.get('min_runtime')}")
        if strip_wide(cur) != orig:
            errors.append("stripped manifest differs from origin/main")
    except subprocess.CalledProcessError:
        pass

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
