#!/usr/bin/env python3
# SPDX-FileCopyrightText: Copyright 2026 SeverusQT
# SPDX-License-Identifier: GPL-3.0-or-later
"""Build, test and package the FINAL FANTASY I-V (Pixel Remaster) companions.

    python tools/ffpr/build_all.py --sdk <host source>/src [--out <folder>]

For each of the five games: compiles the Android arm64 module from
native/modules/ffpr, compiles and runs the simulated-memory tests on the build
machine, writes packages/FinalFantasy<N>/dualscreen/manifest.json, writes one
<title id>-FF<N>_Live_Map_and_HP-<version>.dsmod.zip into the build folder and
opens every package again to check it. No game file is read and nothing from a
game goes into a package.

  --sdk    the folder that holds core/mods/dsmod_module_abi.h and
           dsmod_module_extensions.h, that is <Eden Duo checkout>/src (see
           native/README.md). Default: FFPR_SDK_INCLUDE, else
           EDEN_SOURCE_ROOT/src.
  --out    where the modules, the test programs, the packages and
           build_report.json go. Default: build/ffpr at the repository root
           (build/ is git-ignored).

Environment:
  FFPR_LLVM_BIN        the 'bin' folder of an LLVM toolchain with clang, lld and
                       llvm-readelf (the packages were built with llvm-mingw
                       20261202). Unset: the tools are taken from PATH.
  FFPR_HOST_CC         the compiler for the tests. Unset:
                       x86_64-w64-mingw32-clang if the toolchain has it, else
                       clang.
  FFPR_RUNTIME_PARSER  optional: the runtime's mod_manifest.cpp. When set, every
                       manifest key must be one that parser reads. Unset: that
                       one check is skipped and the build says so.
"""

import argparse
import hashlib
import json
import os
import re
import shutil
import subprocess
import sys
from pathlib import Path
from zipfile import ZIP_DEFLATED, ZipFile, ZipInfo

sys.dont_write_bytecode = True  # keep tools/ffpr free of __pycache__
from dashboard import GAME_THEME, THEMES, live_manifest

# Values the runtime provides itself; everything else must come from the module.
HOST_VALUES = {"module_ready", "module_error", "module_error_message", "@flag:details", "@flag:theme"}

REPO = Path(__file__).resolve().parents[2]
ROOT = REPO / "native" / "modules" / "ffpr"
PACKAGES = REPO / "packages"
GAMES = [
    # number, roman, title id, source, test, package version, party size
    (1, "I", "01000EA014150000", ROOT / "ffi_live.c", ROOT / "test_ffi_live.c", "2.2.0", 4),
    (2, "II", "01006B7014156000", ROOT / "live.c", ROOT / "test_live.c", "2.2.0", 4),
    (3, "III", "01002E2014158000", ROOT / "live.c", ROOT / "test_live.c", "2.2.0", 4),
    (4, "IV", "01004B301415A000", ROOT / "live.c", ROOT / "test_live.c", "2.2.0", 5),
    (5, "V", "0100AA201415C000", ROOT / "live.c", ROOT / "test_live.c", "2.2.0", 4),
]
# Set by main() from the command line and the environment.
BUILD = REPO / "build" / "ffpr"
FLAGS = []
PARSER = None


def tool(name):
    """One toolchain program: from FFPR_LLVM_BIN when that is set, else from PATH."""
    folder = os.environ.get("FFPR_LLVM_BIN")
    found = shutil.which(name, path=folder) if folder else shutil.which(name)
    if not found:
        where = f"FFPR_LLVM_BIN ({folder})" if folder else "PATH"
        raise SystemExit(f"{name} was not found in {where}")
    return found


def host_compiler():
    """The compiler for the tests, which run on the build machine."""
    named = os.environ.get("FFPR_HOST_CC")
    if named:
        return tool(named) if not Path(named).is_file() else named
    folder = os.environ.get("FFPR_LLVM_BIN")
    cross = "x86_64-w64-mingw32-clang"
    if os.name == "nt" and (shutil.which(cross, path=folder) if folder else shutil.which(cross)):
        return tool(cross)
    return tool("clang")


def run(*command):
    result = subprocess.run([str(part) for part in command], capture_output=True, text=True)
    if result.returncode:
        raise SystemExit(f"FAILED: {' '.join(map(str, command[:3]))}...\n{result.stdout}{result.stderr}")
    return result.stdout


def add(archive, path, data):
    entry = ZipInfo(path)
    entry.compress_type = ZIP_DEFLATED
    archive.writestr(entry, data)


def build_id(number):
    """The build gate compiled into the module, and the extras profile's."""
    if number == 1:
        text = (ROOT / "ffi_live.c").read_text(encoding="utf8")
        gate = re.search(r'build_hex\[\] =\s*"([0-9A-F]{64})"', text).group(1)
    else:
        gate = json.loads((ROOT / f"ff{number}/info.json").read_bytes())["build_id"]
    extras = (ROOT / f"ff{number}/extras_profile.h").read_text(encoding="utf8")
    if f'#define EXTRAS_BUILD "{gate}"' not in extras:
        raise SystemExit(f"FF{number}: extras profile was generated for another build")
    return gate


def compile_and_test(number, title, source, test):
    include = f"-I{ROOT / f'ff{number}'}"
    module = BUILD / f"{title}.so"
    run(tool("clang"), "--target=aarch64-linux-android24", "-O2", *FLAGS, "-Werror", include,
        "-ffreestanding", "-fno-builtin", "-fPIC", "-fvisibility=hidden", "-mno-outline-atomics",
        "-nostdlib", "-fuse-ld=lld", "-shared", source,
        f"-Wl,--no-undefined,-z,max-page-size=16384,-soname,{title}.so", "-o", module)
    program = BUILD / (f"test_ff{number}.exe" if os.name == "nt" else f"test_ff{number}")
    run(host_compiler(), "-O1", "-g", *FLAGS,
        "-Wno-incompatible-library-redeclaration", include, test, "-o", program)
    return module, run(program).strip().splitlines()


def test_without_vehicles(number, test):
    """The tests once more with the vehicle markers switched off: the module
    must then publish none of their values (test_extras.h checks that)."""
    include = f"-I{ROOT / f'ff{number}'}"
    program = BUILD / (f"test_ff{number}_no_vehicles.exe" if os.name == "nt" else f"test_ff{number}_no_vehicles")
    run(host_compiler(), "-O1", "-g", *FLAGS, "-DFFPR_TEST_WITHOUT_VEHICLES",
        "-Wno-incompatible-library-redeclaration", include, test, "-o", program)
    lines = run(program).strip().splitlines()
    if sum(line.startswith("Passed") for line in lines) != 3:
        raise SystemExit(f"FF{number}: tests without vehicle markers did not all pass\n" + "\n".join(lines))


def check_module(path):
    data = path.read_bytes()
    if data[:6] != b"\x7fELF\x02\x01" or data[16:20] != b"\x03\x00\xb7\x00":
        raise SystemExit(f"{path.name}: not an ELF64 AArch64 shared object")
    symbols = run(tool("llvm-readelf"), "--dyn-syms", "-d", path)
    exported = set(re.findall(r"GLOBAL +DEFAULT +\d+ (\w+)", symbols))
    wanted = {"eden_dsmod_get_module", "eden_dsmod_get_extensions", "eden_dsmod_get_texture_extensions"}
    if exported != wanted or "NEEDED" in symbols or re.search(r"UND \w", symbols):
        raise SystemExit(f"{path.name}: unexpected exports or imports")
    return data


# Layout checks. The runtime's built-in font is 5 pixels tall and 4 pixels
# wide per character, both times the text scale; a line is drawn from the top
# of its rect, or centred in text_center_h.
TEXT_TYPES = ("label", "value")
# The widest text a bound value can show, by kind of value. A label bound to
# anything else is as wide as its wrap width (fit_text shrinks it to that).
WORST_TEXT = {
    "party.N.hit": "-99999",
    "party.N.mp": "Spells 99-99-99-99-99-99-99-99-99",
    "party.N.buffs_short": "Invisible +7",
    "party.status": "Waiting for party formation",
    "enemy.N.hit": "-999999",
    "battle.opening": "Enemies strike first   Boss   No escape",
    "minimap.status": "Texture readback unavailable",
    "landmark.progress": "Visited 999 of 999",
    "landmark.chests": "Chests 999 / 999",
    "recap.text": "Last fight 999:59   +9999999 gil",
    "session.text": "Battles 9999   Defeated 99999",
    "stats.session_time": "9999:59:59",
    "stats.battle_time": "9999:59",
}
WORST_NUMBER = {
    "party.N.roll": 9999, "party.N.max_hp": 9999, "party.N.level": 99,
    "party.N.exp": 99999999, "party.N.next": 99999999,
    # an enemy's HP: FF IV and FF V bosses reach five digits
    "enemy.N.roll": 99999, "enemy.N.max_hp": 99999,
}
# Gates that are never true together within one slot (enemy.3.fine and
# enemy.3.low, say). A down enemy is neither alive kind; alive itself is not
# exclusive with plain_alive or boss_alive, which each imply it.
EXCLUSIVE = [("ok", "low", "ko"), ("fine", "low", "down"), ("hurt", "healed"),
             ("levelup", "next_show"), ("levelup", "buffs_show"),
             ("alive", "down"), ("plain_alive", "boss_alive", "down"), ("target", "down")]
# Whole keys that are never set together: the world-map legend and the
# vehicles' entry are cleared for a fight, and the fight summary and reward
# line exist only in one.
EXCLUSIVE_KEYS = [("landmark.any", "battle.summary_show"), ("vehicle.any", "battle.summary_show"),
                  ("vehicle.any", "battle.reward_show")]


def slot_key(name):
    return re.sub(r"\.\d+\.", ".N.", name)


def text_box(widget):
    """The box a label or value draws in at most: [x0, y0, x1, y1]."""
    x, y, width, _ = widget["rect"]
    scale = widget["text_scale"]
    wrap = widget.get("wrap_width", 0)
    lines = max(1, widget.get("max_lines", 1)) if wrap else 1
    if widget["type"] == "value":
        def number(key):
            worst = WORST_NUMBER.get(slot_key(key), 9999999)
            return f"{worst:,}".replace(",", widget.get("group_sep", ",")) if widget.get("group") else str(worst)
        text = widget.get("text", "") + number(widget["bind"])
        if widget.get("max_sep") and widget.get("max_bind"):
            text += widget["max_sep"] + number(widget["max_bind"])
        drawn = 4 * scale * len(text)
    elif "bind_text" in widget:
        key = slot_key(widget["bind_text"])
        if key in WORST_TEXT:
            drawn = 4 * scale * len(WORST_TEXT[key])
            drawn = min(drawn, wrap) if wrap and widget.get("fit_text") else drawn
        else:
            drawn = wrap or width
            if not drawn:
                raise SystemExit(f"no widest text is known for '{key}': add it to WORST_TEXT")
    else:
        drawn = 4 * scale * len(widget.get("text", ""))
        drawn = min(drawn, wrap) if wrap and widget.get("fit_text") else drawn
    if lines > 1:
        drawn = max(drawn, wrap)
    align = widget.get("align", "left")
    left = x - drawn if align == "right" else x - drawn // 2 if align == "center" else x
    top = y + (widget["text_center_h"] - 5 * scale) // 2 if widget.get("text_center_h") and lines == 1 else y
    return [left, top, left + drawn, top + 5 * scale * lines + 3 * scale * (lines - 1)]


def gates(widget):
    """What a widget waits for: (key, wanted) pairs and the theme it belongs to."""
    need = widget.get("need_bind")
    keys = [(need.lstrip("!"), not need.startswith("!"))] if need else []
    keep = (widget["hide_bind"], widget["keep_min"], widget["keep_max"]) if "hide_bind" in widget else None
    return keys, keep


def exclusive(first, second, published):
    """True when two widgets can never be drawn at the same time. A label bound
    to a text the module publishes draws nothing until the module has
    published it, so that text counts as one more thing it waits for."""
    (a_keys, a_keep), (b_keys, b_keep) = gates(first), gates(second)
    if a_keep and b_keep and a_keep[0] == b_keep[0] and (a_keep[2] < b_keep[1] or b_keep[2] < a_keep[1]):
        return True
    a_keys += [(first["bind_text"], True)] if slot_key(first.get("bind_text", "")) in published else []
    b_keys += [(second["bind_text"], True)] if slot_key(second.get("bind_text", "")) in published else []
    for a_key, a_on in a_keys:
        for b_key, b_on in b_keys:
            if a_key == b_key and a_on != b_on:
                return True
            if a_on != b_on:
                # before the module runs it has published nothing, and without a
                # party no slot is present
                off, on = (a_key, b_key) if not a_on else (b_key, a_key)
                if ((off == "module_ready" and slot_key(on) in published) or
                        (off == "party.ready" and re.match(r"party\.\d+\.", on))):
                    return True
            if not (a_on and b_on):
                continue
            # the runtime clears every value of a module that failed or stopped
            if (a_key == "module_error" and slot_key(b_key) in published or
                    b_key == "module_error" and slot_key(a_key) in published):
                return True
            if (a_key, b_key) in EXCLUSIVE_KEYS or (b_key, a_key) in EXCLUSIVE_KEYS:
                return True
            # "Nothing yet" and the list it stands for: log.none and log.3.show
            for empty, row in ((a_key, b_key), (b_key, a_key)):
                if empty.endswith(".none") and re.fullmatch(re.escape(empty[:-4]) + r"\d+\.show", row):
                    return True
            a_slot, a_name = a_key.rsplit(".", 1) if "." in a_key else ("", a_key)
            b_slot, b_name = b_key.rsplit(".", 1) if "." in b_key else ("", b_key)
            if a_slot == b_slot and a_name != b_name and any(a_name in group and b_name in group
                                                             for group in EXCLUSIVE):
                return True
    return False


def overlaps(a, b):
    return a[0] < b[2] and b[0] < a[2] and a[1] < b[3] and b[1] < a[3]


def luminance(colour):
    def channel(value):
        value /= 255
        return value / 12.92 if value <= 0.03928 else ((value + 0.055) / 1.055) ** 2.4
    red, green, blue = (int(colour[i:i + 2], 16) for i in (3, 5, 7))
    return 0.2126 * channel(red) + 0.7152 * channel(green) + 0.0722 * channel(blue)


def contrast(first, second):
    light, dark = sorted((luminance(first), luminance(second)), reverse=True)
    return (light + 0.05) / (dark + 0.05)


def backgrounds(widget):
    """The opaque areas a widget paints, with their colours: the frame along
    its inside edges first, then the fill."""
    if widget["type"] not in ("rect", "button", "bar", "chart") or "x_bind" in widget:
        return []
    x, y, width, height = widget["rect"]
    areas = []
    colour, fill = widget.get("color"), widget.get("bg")
    if widget["type"] == "rect" and colour and colour[1:3] == "FF" and colour != fill:
        frame = max(1, widget.get("frame", 0))
        areas += [([x, y, x + width, y + frame], colour), ([x, y + height - frame, x + width, y + height], colour),
                  ([x, y, x + frame, y + height], colour), ([x + width - frame, y, x + width, y + height], colour)]
    if fill and fill[1:3] == "FF":
        areas.append(([x, y, x + width, y + height], fill))
    return areas


def check_contrast(manifest, published):
    """Every text against every background that can be under it, theme by
    theme: 3:1 for large text (scale 4 or more), 4.5:1 for small; a text that
    fit_text may shrink counts at its smallest scale. Going down through the
    widgets under a text, a background whose gate can be off together with
    the text's leaves the next one showing, so the walk stops only at one
    that is always there with the text (no gate, the text's own gate, or its
    slot's present flag). Only the screen-off page's dim "Tap to wake" is
    exempt."""
    problems = []
    for page in manifest["pages"]:
        widgets = page["widgets"]
        for index, text in enumerate(widgets):
            if text["type"] not in TEXT_TYPES or (page["id"] == "off" and text.get("text") == "Tap to wake"):
                continue
            box = text_box(text)
            if box[2] <= box[0]:
                continue
            scale = text["text_scale"]
            if text.get("fit_text") and text.get("wrap_width"):
                scale = max(1, min(scale, text.get("text_min_scale", 1)))
            needed = 3.0 if scale >= 4 else 4.5
            text_keys = gates(text)[0]
            themes = [text["keep_min"]] if text.get("hide_bind") == "theme" else range(len(THEMES))
            for theme in themes:
                for below in reversed(widgets[:index]):
                    if below.get("hide_bind") == "theme" and below["keep_min"] != theme:
                        continue
                    areas = [(area, colour) for area, colour in backgrounds(below) if overlaps(area, box)]
                    if not areas or exclusive(text, below, published):
                        continue
                    for area, colour in areas:
                        ratio = contrast(text["color"], colour)
                        if ratio < needed:
                            name = text.get("text") or text.get("bind_text") or text.get("bind")
                            problems.append(f"{page['id']}: '{name}' in {THEMES[theme][0]} is {ratio:.2f}:1 "
                                            f"on {colour} (needs {needed}:1)")
                    below_keys = gates(below)[0]
                    always = not below_keys or below_keys == text_keys or any(
                        on and key.endswith(".present") and text_keys and
                        text_keys[0][0].startswith(key[:-len("present")]) for key, on in below_keys)
                    x0, y0, x1, y1 = below["rect"][0], below["rect"][1], \
                        below["rect"][0] + below["rect"][2], below["rect"][1] + below["rect"][3]
                    if always and x0 <= box[0] and y0 <= box[1] and x1 >= box[2] and y1 >= box[3]:
                        break
    return problems


def bound_keys(widget):
    return [widget.get(key, "").lstrip("!") for key in ("bind", "bind_text", "need_bind") if widget.get(key)]


def check_overlap(manifest, published, pages=("party", "stats", "log", "off"), only=None, allowed=()):
    """No two texts on a page may overlap unless they are never drawn
    together. Each text is measured at its widest (WORST_TEXT, WORST_NUMBER,
    else its wrap width). The Map page as a whole is left out (its map and
    battle states share one panel); its enemy rows are checked on their own
    with only, a test a text must pass to be looked at. allowed lists pairs
    of texts (by bound key, slot numbers as N) that may overlap."""
    problems = []
    for page in manifest["pages"]:
        if page["id"] not in pages:
            continue
        texts = [(w, text_box(w)) for w in page["widgets"]
                 if w["type"] in TEXT_TYPES and (only is None or only(w))]
        for index, (first, first_box) in enumerate(texts):
            for second, second_box in texts[index + 1:]:
                if overlaps(first_box, second_box) and not exclusive(first, second, published):
                    names = [w.get("text") or w.get("bind_text") or w.get("bind") for w in (first, second)]
                    pair = tuple(slot_key(name or "") for name in names)
                    if pair in allowed or pair[::-1] in allowed:
                        continue
                    problems.append(f"{page['id']}: '{names[0]}' {first_box} overlaps '{names[1]}' {second_box}")
    return problems


def check_party_cards(manifest, has_levels):
    """The Party page's cards: without levels (FF II) no Lv or EXP line, and
    the MP and ailment lines move up to y+62 and y+104; with levels they stay
    at y+104 and y+140 (y+126 on the shorter five-member cards). The middle
    column keeps one grid at both card heights."""
    widgets = manifest["pages"][1]["widgets"]
    cards = [w for w in widgets if w["type"] == "rect" and w.get("keep_min") == 0 and
             re.fullmatch(r"party\.\d+\.present", w.get("need_bind", ""))]
    assert cards and all(card["rect"][0] == 40 and card["rect"][2] == 1160 for card in cards)
    for slot, card in enumerate(cards):
        y, tall = card["rect"][1], card["rect"][3]
        bound = {w.get("bind") or w.get("bind_text"): w["rect"][1] - y for w in widgets
                 if (w.get("bind") or w.get("bind_text") or "").startswith(f"party.{slot}.")}
        rows = {key[len(f"party.{slot}."):]: offset for key, offset in bound.items()}
        assert ("level" in rows and "exp" in rows) == has_levels, (slot, rows)
        assert (rows["mp"], rows["status"]) == ((104, 140 if tall == 192 else 126) if has_levels else (62, 104))
        assert rows["roll"] == 10 and rows["bar"] == 62 and rows["next"] == rows["hit"] == 86 and rows["buffs"] == 114
        assert {w["rect"][0] for w in widgets if w.get("bind_text") == f"party.{slot}.hit"} == {840}


def check_package(path, title, gate, version, binary, published, theme, has_levels):
    parser = PARSER.read_text(encoding="utf8", errors="replace") if PARSER else None
    with ZipFile(path) as archive:
        names = archive.namelist()
        module_path = f"dualscreen/modules/android-arm64-v8a/{title}.so"
        if sorted(names) != sorted(["package.json", "dualscreen/manifest.json", module_path]):
            raise SystemExit(f"{path.name}: unexpected files {names}")
        package = json.loads(archive.read("package.json"))
        manifest = json.loads(archive.read("dualscreen/manifest.json"))
        packed = archive.read(module_path)
    digest = hashlib.sha256(packed).hexdigest()
    for block in (package, manifest):
        library = block["module"]["libraries"]["android-arm64-v8a"]
        assert block["format"] == 1 and block["title_id"] == title and block["min_runtime"] == 25
        assert block["module"]["build_ids"] == [gate] and block["module"]["abi"] == 1
        assert library["sha256"] == digest and library["path"] == module_path[len("dualscreen/"):]
    assert packed == binary and package["version"] == version and package["type"] == "dual-screen-mod"
    assert manifest["module"]["texture_readback"] is True
    widgets = [w for page in manifest["pages"] for w in page["widgets"]]
    keys = {key for widget in widgets for key in widget} | set(manifest) | {
        key for action in manifest["actions"].values() for key in action}
    # requires_module is read by the package loader, not the widget parser;
    # the FFI 0.2.2 manifest carries it too.
    unknown = sorted(key for key in keys - {"requires_module"}
                     if parser is not None and f'"{key}"' not in parser)
    if unknown:
        raise SystemExit(f"{path.name}: keys the runtime parser does not read: {unknown}")
    types = {widget["type"] for widget in widgets}
    assert types <= {"label", "rect", "image", "value", "bar", "button", "chart"}, types
    for widget in widgets:
        assert len(widget["rect"]) == 4 and all(isinstance(n, int) for n in widget["rect"])
        assert 0 <= widget["rect"][0] <= 1240 and 0 <= widget["rect"][1] <= 1080
        for key in ("bg", "color"):
            assert key not in widget or re.fullmatch(r"#[0-9A-F]{8}", widget[key])
        if "on_tap" in widget:
            assert widget["on_tap"] in manifest["actions"]
        assert widget["rect"][0] + widget["rect"][2] <= 1240 and widget["rect"][1] + widget["rect"][3] <= 1080
        # Every value a widget waits for must be one the module really publishes
        # (or one the runtime itself provides), or the widget would never show.
        for key in ("bind", "max_bind", "bind_text", "need_bind", "hide_bind", "src_bind", "x_bind", "y_bind",
                    "view_zoom_bind", "view_cx_bind", "view_cy_bind"):
            name = widget.get(key, "").lstrip("!")
            # Slot values exist only while the slot is in use, so compare by
            # kind of value ("enemy.N.name"), not by slot number.
            name = re.sub(r"\.\d+\.", ".N.", name)
            if name and name not in published and name not in HOST_VALUES:
                raise SystemExit(f"{path.name}: widget waits for '{name}', which the module never publishes")
        if "hide_bind" in widget:
            assert 0 <= widget["keep_min"] == widget["keep_max"] < (
                len(THEMES) if widget["hide_bind"] == "theme" else 3)
        for key in ("on_swipe_left", "on_swipe_right"):
            assert key not in widget or widget[key] in manifest["actions"]
    # Saved switches: details off, the game's own theme, whole-map zoom, and the
    # four totals kept between sessions.
    life = ["life_battles", "life_defeated", "life_dealt", "life_minutes"]
    assert manifest["flags"] == {"details": 0, "theme": theme, "zoom": 0, **{name: 0 for name in life}}
    assert manifest["persist_flags"] == ["details", "theme", "zoom", *life] and 0 <= theme < len(THEMES)
    assert manifest["actions"]["next_theme"] == {"kind": "flag", "flag": "theme", "cycle": len(THEMES)}
    assert manifest["actions"]["next_zoom"] == {"kind": "flag", "flag": "zoom", "cycle": 3}
    # each total is stored from a number the module publishes, by a rule that runs now and then
    for name in life:
        action = manifest["actions"][f"keep_{name}"]
        assert action["kind"] == "flag" and action["flag"] == name and action["value"][0] == "$"
        assert action["value"][1:] in published
        assert {"action": f"keep_{name}", "every_ms": 20000} in manifest["enforce"]
    assert len(manifest["enforce"]) == len(life)
    # The map picture is a bound view with a tap layer over it that takes every touch.
    field = manifest["pages"][0]["widgets"]
    view = [w for w in field if w.get("pan_zoom")]
    cover = [w for w in field if w.get("input_block")]
    assert len(view) == 1 and len(cover) == 1 and view[0]["rect"] == cover[0]["rect"] == [40, 136, 704, 704]
    assert field.index(cover[0]) > field.index(view[0]) and cover[0]["on_tap"] == "next_zoom"
    assert view[0]["need_bind"] == cover[0]["need_bind"] == "minimap.ready" and view[0]["src_hold"] is False
    assert "transition" not in manifest["actions"]["show_field"] and view[0]["max_zoom"] == 64
    # the helper that loads the next stitched picture: one visible pixel under the map, drawn before it
    ahead = [w for w in field if w.get("src_bind") == "minimap.next"]
    assert len(ahead) == 1 and ahead[0]["rect"] == [392, 488, 1, 1] and field.index(ahead[0]) < field.index(view[0])
    assert ahead[0]["need_bind"] == "minimap.ready" and ahead[0]["src_hold"] is False
    # Pages: the four tabbed pages each carry all four tabs and the theme
    # switch; the screen-off page has one full-screen button back to the map.
    tabs = {"show_field", "show_party", "show_stats", "show_log"}
    assert [page["id"] for page in manifest["pages"]] == ["field", "party", "stats", "log", "off"]
    for page in manifest["pages"]:
        ids = [w["id"] for w in page["widgets"] if "id" in w]
        assert len(ids) == len(set(ids)), page["id"]
        taps = {w["on_tap"] for w in page["widgets"] if "on_tap" in w}
        if page["id"] == "off":
            assert taps == {"show_field"} and page["widgets"][0]["rect"] == [0, 0, 1240, 1080]
        else:
            assert tabs | {"next_theme"} <= taps, page["id"]
            swipes = [w for w in page["widgets"] if "on_swipe_left" in w]
            assert len(swipes) == 1 and swipes[0]["on_swipe_left"] != swipes[0]["on_swipe_right"]
    assert "show_off" in {w.get("on_tap") for w in manifest["pages"][2]["widgets"]}
    # The same states on every tabbed page: the loader's error, a line while
    # the reader has not started, and the version.
    for page in manifest["pages"][:4]:
        needs = {w.get("need_bind") for w in page["widgets"]}
        texts = {w.get("text") for w in page["widgets"] if w["type"] == "label"}
        assert {"module_error", "!module_ready"} <= needs and f"v{version}" in texts, page["id"]
    for name, target in (("show_field", "field"), ("show_party", "party"), ("show_stats", "stats"),
                         ("show_log", "log"), ("show_off", "off")):
        assert manifest["actions"][name]["kind"] == "page" and manifest["actions"][name]["page"] == target
    for page in manifest["pages"][:4]:      # every theme is complete on every tabbed page
        own = [w for w in page["widgets"] if w.get("hide_bind") == "theme"]
        assert own and all(sum(w["keep_min"] == index for w in own) == len(own) // len(THEMES)
                           for index in range(len(THEMES))), page["id"]
    themed = [w for w in widgets if w.get("hide_bind") == "theme"]
    assert all(sum(w["keep_min"] == index for w in themed) == len(themed) // len(THEMES)
               for index in range(len(THEMES)))
    check_party_cards(manifest, has_levels)
    # every text is readable on what is under it, in every theme
    problems = check_contrast(manifest, published)
    if problems:
        raise SystemExit(f"{path.name}: text too faint on its background:\n  " + "\n  ".join(problems))
    # no two texts are drawn over each other at their widest
    problems = check_overlap(manifest, published)
    # the enemy rows on the Map page: a boss's five-digit HP, the last hit and
    # the name all fit side by side; no pair needs to be allowed
    problems += check_overlap(manifest, published, pages=("field",),
                              only=lambda w: any(key.startswith("enemy.") for key in bound_keys(w)))
    if problems:
        raise SystemExit(f"{path.name}: texts overlap:\n  " + "\n  ".join(problems))
    # Parked vehicles are drawn under the world-map landmarks, so a town's
    # square stays readable, and the legend names them while any is shown.
    vehicles = [index for index, w in enumerate(field) if re.fullmatch(r"veh\.\d+\.show", w.get("need_bind", ""))]
    places = [index for index, w in enumerate(field) if re.fullmatch(r"lm\.\d+\.\w+", w.get("need_bind", ""))]
    if "vehicle.any" in published:
        assert vehicles and places and max(vehicles) < min(places)
        legend = [w for w in field if w.get("need_bind") == "vehicle.any"]
        assert {w["type"] for w in legend} == {"rect", "label"} and any(w.get("text") == "Vehicle" for w in legend)
    else:
        assert not vehicles
    return len(widgets)


def main():
    global BUILD, FLAGS, PARSER
    options = argparse.ArgumentParser(description=__doc__.split("\n\n")[0])
    options.add_argument("--sdk", help="folder that holds core/mods/dsmod_module_abi.h "
                         "(default: FFPR_SDK_INCLUDE, else EDEN_SOURCE_ROOT/src)")
    options.add_argument("--out", help="build folder (default: build/ffpr at the repository root)")
    chosen = options.parse_args()
    sdk = chosen.sdk or os.environ.get("FFPR_SDK_INCLUDE")
    if not sdk and os.environ.get("EDEN_SOURCE_ROOT"):
        sdk = str(Path(os.environ["EDEN_SOURCE_ROOT"]) / "src")
    if not sdk:
        raise SystemExit("The module SDK headers are needed: pass --sdk <Eden Duo checkout>/src "
                         "or set FFPR_SDK_INCLUDE (see native/README.md)")
    sdk = Path(sdk).resolve()
    for name in ("dsmod_module_abi.h", "dsmod_module_extensions.h"):
        if not (sdk / "core" / "mods" / name).is_file():
            raise SystemExit(f"core/mods/{name} was not found under the SDK folder that was given")
    FLAGS = ["-Wall", "-Wextra", f"-I{sdk}", f"-I{ROOT}"]
    if chosen.out:
        BUILD = Path(chosen.out).resolve()
    BUILD.mkdir(parents=True, exist_ok=True)
    if os.environ.get("FFPR_RUNTIME_PARSER"):
        PARSER = Path(os.environ["FFPR_RUNTIME_PARSER"])
        if not PARSER.is_file():
            raise SystemExit("FFPR_RUNTIME_PARSER does not name a file")
        print("Manifest keys are checked against the runtime parser source.")
    else:
        print("FFPR_RUNTIME_PARSER is not set: the check of manifest keys against the runtime "
              "parser source is skipped.")
    report = []
    switched_off = set()
    for number, roman, title, source, test, version, party in GAMES:
        gate = build_id(number)
        module, lines = compile_and_test(number, title, source, test)
        if sum(line.startswith("Passed") for line in lines) != 3:
            raise SystemExit(f"FF{roman}: tests did not all pass\n" + "\n".join(lines))
        if source not in switched_off:      # once for each module source
            test_without_vehicles(number, test)
            switched_off.add(source)
            print(f"FF{roman}: tests also pass with the vehicle markers switched off")
        binary = check_module(module)
        name = f"FF{roman} Pixel Remaster Live Minimap and Party HP" if number == 1 else \
            f"Final Fantasy {roman} Pixel Remaster Live Minimap and Party HP"
        module_path = f"modules/android-arm64-v8a/{title}.so"
        block = {"abi": 1, "build_ids": [gate], "libraries": {"android-arm64-v8a": {
            "path": module_path, "sha256": hashlib.sha256(binary).hexdigest()}}}
        # FF II has no character levels, the same rule as HasLevels in make_extras
        manifest = live_manifest(title, name, f"Final Fantasy {roman}", block, party, version,
                                 GAME_THEME[roman], has_levels=number != 2)
        package = {"format": 1, "type": "dual-screen-mod", "title_id": title, "name": name,
                   "version": version, "min_runtime": manifest["min_runtime"],
                   "requires_module": True, "module": manifest["module"]}
        manifest_text = (json.dumps(manifest, indent=2) + "\n").encode("utf8")
        committed = PACKAGES / f"FinalFantasy{roman}" / "dualscreen" / "manifest.json"
        committed.parent.mkdir(parents=True, exist_ok=True)
        committed.write_bytes(manifest_text)
        path = BUILD / f"{title}-FF{roman}_Live_Map_and_HP-{version}.dsmod.zip"
        with ZipFile(path, "w") as archive:
            add(archive, "package.json", json.dumps(package, indent=2) + "\n")
            add(archive, "dualscreen/manifest.json", manifest_text)
            add(archive, f"dualscreen/{module_path}", binary)
        published = {re.sub(r"\.\d+\.", ".N.", name) for line in lines if line.startswith("Keys ")
                     for name in line.split()[1:]}
        assert len(published) > 40
        widgets = check_package(path, title, gate, version, binary, published, GAME_THEME[roman], number != 2)
        with ZipFile(path) as archive:
            assert archive.read("dualscreen/manifest.json") == committed.read_bytes()
        report.append({"game": f"FF{roman}", "package": path.name, "version": version,
                       "build_id": gate[:32], "module_bytes": len(binary), "widgets": widgets,
                       "sha256": hashlib.sha256(path.read_bytes()).hexdigest(),
                       "tests": lines})
        print(f"FF{roman}: {path.name}  ({len(binary)} byte module, {widgets} widgets, 3 test groups passed)")

    (BUILD / "build_report.json").write_bytes((json.dumps(report, indent=2) + "\n").encode("utf8"))
    print(f"Packages and build_report.json are in {BUILD}")


if __name__ == "__main__":
    sys.exit(main())
