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
  - Layout: tools/wide_layout/layout_engine.py (see README.md). Panels, bars, lists and maps
    widen; text, icons and fixed-size art keep their size; relative placement is preserved.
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

sys.path.insert(0, str(Path(__file__).resolve().parent))
import layout_engine  # noqa: E402

ROOT = Path(__file__).resolve().parents[2]
PKGS_DIR = ROOT / "packages"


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
                and not (isinstance(w.get("rect"), list) and w["rect"] and w["rect"][0] <= layout_engine.HIDE_X)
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

# Package registry: every engine package uses the relationship-preserving layout engine.
PACKAGES: dict[str, Any] = {pkg: transform_engine for pkg in ENGINE_PACKAGES}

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
        ascii_only = raw.isascii()
        if is_compact:
            text = json.dumps(updated, separators=(",", ":"), ensure_ascii=ascii_only) + "\n"
        else:
            text = json.dumps(updated, indent=indent, ensure_ascii=ascii_only) + "\n"
            if len(text.encode("utf-8")) > 3_500_000:
                text = json.dumps(updated, separators=(",", ":"), ensure_ascii=ascii_only) + "\n"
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
