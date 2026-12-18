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
import make_ui_art
from dashboard import (ABOUT_LINES, ATLAS, ATLAS_KEY, ATLAS_SIDE, CANVAS_H, CANVAS_W, COMPACT_TOP, GAME_THEME,
                       GOLD_LABEL, HISTORY_LOG, HISTORY_LOG_LINES, HISTORY_LOG_PITCH, HISTORY_LOG_TOP, HUD_THEME, INK,
                       INV_SLOTS, ITEM_COLUMN_WIDTH, ITEM_COLUMNS, ITEM_PITCH, ITEM_ROWS, ITEM_TOP, ITEMS_TAB, MAGIC,
                       MUTED, PAGES, PANEL, PC_TESTED_LINES, QUICK_CELLS, QUICK_SLOTS, RAISED, SLICES, STATS_PAGE,
                       SWATCH, TARGET, THEMES, TITLE_GOLD, TITLE_SHADOW, compact_pitch, hud_card_layout, live_manifest,
                       party_card_layout)

# Values the runtime provides itself; everything else must come from the module.
HOST_VALUES = {"module_ready", "module_error", "module_error_message", "@flag:details", "@flag:theme"}

REPO = Path(__file__).resolve().parents[2]
ROOT = REPO / "native" / "modules" / "ffpr"
PACKAGES = REPO / "packages"
VERSION = "1.0.0"
GAMES = [
    # number, roman, title id, source, test, package version, party size
    (1, "I", "01000EA014150000", ROOT / "ffi_live.c", ROOT / "test_ffi_live.c", VERSION, 4),
    (2, "II", "01006B7014156000", ROOT / "live.c", ROOT / "test_live.c", VERSION, 4),
    (3, "III", "01002E2014158000", ROOT / "live.c", ROOT / "test_live.c", VERSION, 4),
    (4, "IV", "01004B301415A000", ROOT / "live.c", ROOT / "test_live.c", VERSION, 5),
    (5, "V", "0100AA201415C000", ROOT / "live.c", ROOT / "test_live.c", VERSION, 4),
]
# The games that count spell charges per spell level, the same rule as
# SpellCharges in make_extras (the others use MP).
CHARGE_GAMES = (1, 3)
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
        f"-Wl,--no-undefined,--strip-all,-z,max-page-size=16384,-soname,{title}.so", "-o", module)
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


def test_without_items(number, test):
    """The tests once more with the item list switched off: the module then
    publishes items.on 0, keeps the HUD's magic panel (hud.magic 1 in a fight)
    and no item.* or inv.* value (test_extras.h checks that)."""
    include = f"-I{ROOT / f'ff{number}'}"
    program = BUILD / (f"test_ff{number}_no_items.exe" if os.name == "nt" else f"test_ff{number}_no_items")
    run(host_compiler(), "-O1", "-g", *FLAGS, "-DFFPR_TEST_WITHOUT_ITEMS",
        "-Wno-incompatible-library-redeclaration", include, test, "-o", program)
    lines = run(program).strip().splitlines()
    if sum(line.startswith("Passed") for line in lines) != 3 or \
            sum("item list (switched off)" in line for line in lines) != 2:
        raise SystemExit(f"FF{number}: tests without the item list did not all pass\n" + "\n".join(lines))
    published = {name for line in lines if line.startswith("Keys ") for name in line.split()[1:]}
    assert "items.on" in published and not [name for name in published if re.match(r"(item|inv)\.", name)]


def item_profile(number):
    """Whether this game's build reads the item list (the ITEMS group and the
    message table both found), and where the item's save record and content
    row sit: 0x78 / 0x80 in I-III, 0x80 / 0x88 in IV and V."""
    text = (ROOT / f"ff{number}/extras_profile.h").read_text(encoding="utf8")
    values = dict(re.findall(r"#define (\w+) (0x[0-9a-f]+|\d+)", text))
    on = values.get("FEATURE_ITEMS") == "1" and values.get("FEATURE_ENEMIES") == "1"
    return on, (int(values["ItemSave"], 0), int(values["ItemContent"], 0)) if on else None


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
    "foot.gil": "99,999,999",
    "foot.time": "9999:59:59",
    "foot.exp": "+99999999",
    "chip.opening": "Back attack",
    "party.N.initial": "W",
    "focus.hit": "-999999",
    "battle.clock": "999:59",
}
WORST_NUMBER = {
    "party.N.roll": 9999, "party.N.max_hp": 9999, "party.N.level": 99,
    "party.N.exp": 99999999, "party.N.next": 99999999,
    # an enemy's HP: FF IV and FF V bosses reach five digits
    "enemy.N.roll": 99999, "enemy.N.max_hp": 99999,
    # the HUD: the focus card and the enemy rows, the same enemies; what an enemy
    # carries (FF V's richest boss stays under 100,000); MP; spell charges
    "focus.roll": 99999, "focus.max_hp": 99999, "foe.N.roll": 99999, "foe.N.max_hp": 99999,
    "focus.gil": 99999, "focus.exp": 99999, "party.N.mp_now": 9999, "party.N.mp_most": 9999,
    "party.N.ch.N.n": 99, "battle.left": 9, "battle.total": 9,
    "battle.dealt": 9999999, "battle.taken": 9999999,
    # the item list: the game keeps at most 99 of an item; the page's totals
    "item.N.count": 99, "inv.N.count": 99, "inv.total": 9999, "inv.extra": 9999,
}
# Gates that are never true together within one slot (enemy.3.fine and
# enemy.3.low, say). A down enemy is neither alive kind; alive itself is not
# exclusive with plain_alive or boss_alive, which each imply it.
EXCLUSIVE = [("ok", "low", "ko"), ("fine", "low", "down"), ("hurt", "healed"),
             ("levelup", "next_show"), ("levelup", "buffs_show"),
             ("alive", "down"), ("plain_alive", "boss_alive", "down"), ("target", "down"),
             # the HUD: the focus bar's colour, a spell level with charges left or
             # none, and the one colour of a hint or combat log line
             ("high", "mid", "low"), ("left", "out"), ("info", "warn", "bad", "good", "muted"),
             ("status_ok", "ailing")]
# Whole keys that are never set together: the world-map legend and the
# vehicles' entry are cleared for a fight, and the fight summary and reward
# line exist only in one.
EXCLUSIVE_KEYS = [("landmark.any", "battle.summary_show"), ("vehicle.any", "battle.summary_show"),
                  ("vehicle.any", "battle.reward_show"), ("session.show", "recap.show"),
                  # the focus card says "details off" only where the details are not;
                  # the module reads no map in a fight
                  ("focus.details", "focus.nodetails"), ("focus.nodetails", "focus.weak_none"),
                  ("focus.nodetails", "focus.res_none"), ("minimap.ready", "battle.active")]
# Switches of which the first is never on without the second (the tests check it).
IMPLIES = [("foot.exp_last", "foot.exp_show"),
           # the magic panel's two fight layouts exist only in a fight
           ("hud.magic", "battle.active"), ("hud.quick", "battle.active")]
# Texts the module publishes as "" whenever the paired switch is 0 (the tests
# check it), so a text bound to one never draws together with a widget that
# waits for the switch to be off.
EMPTY_WHEN_OFF = {"foot.gil": "foot.gil_show", "foot.time": "foot.time_show", "foot.exp": "foot.exp_show",
                  "hud.area": "hud.area_show", "chip.opening": "chip.opening_show"}


# The numbers a widget is hidden by (hide_bind with keep_min = keep_max), and
# how many values each can take: a theme, the map's zoom level, whether a fight
# is on (the HUD's two variants), and the HUD's element icons (1..9) and
# resistance kinds (1..3) per slot.
HIDE_RANGES = {"theme": len(THEMES), "map.level": 3, "battle.active": 2, "focus.weak.N": 10, "focus.res.N": 10,
               "party.N.art_show": 2,
               "module_ready": 2, "module_error": 2,
               "focus.res_kind.N": 4, "hud.magic": 3}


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
    # a number shown only at one value is also a switch: on for a value above 0
    # (the HUD's fight variant: battle.active 1), off for 0 (its field variant)
    if keep and keep[0] != "theme" and keep[1] == keep[2]:
        keys.append((keep[0], keep[1] != 0))
    return keys, keep


def exclusive(first, second, published):
    """True when two widgets can never be drawn at the same time. A label bound
    to a text the module publishes draws nothing until the module has
    published it, so that text counts as one more thing it waits for."""
    (a_keys, a_keep), (b_keys, b_keep) = gates(first), gates(second)
    if a_keep and b_keep and a_keep[0] == b_keep[0] and (a_keep[2] < b_keep[1] or b_keep[2] < a_keep[1]):
        return True
    for text, other in ((first, b_keys), (second, a_keys)):
        switch = EMPTY_WHEN_OFF.get(text.get("bind_text", ""))
        if switch and (switch, False) in other:
            return True
    for on, needed in IMPLIES:
        if ((on, True) in a_keys and (needed, False) in b_keys) or ((on, True) in b_keys and (needed, False) in a_keys):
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
            # "Nothing yet" and the list it stands for: log.none and log.3.show, or
            # a line's colour switch (hint.0.warn), which is on only while it shows
            for empty, row in ((a_key, b_key), (b_key, a_key)):
                if empty.endswith(".none") and re.fullmatch(re.escape(empty[:-4]) +
                                                            r"\d+\.(show|info|warn|bad|good|muted)", row):
                    return True
            # a magic row's "no spells" and its charge cells (party.0.nocast, party.0.ch.3.left)
            for no_cast, cell in ((a_key, b_key), (b_key, a_key)):
                member = re.fullmatch(r"party\.(\d+)\.nocast", no_cast)
                if member and re.fullmatch(rf"party\.{member.group(1)}\.ch\.\d\.(left|out)", cell):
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
            if text["color"] == TITLE_SHADOW:   # the title's shadow is decoration, under the title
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


def check_overlap(manifest, published, pages=("hud", "party", "items", "stats", "log", "history", "options", "off"),
                  only=None, allowed=()):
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
                 if w["type"] in TEXT_TYPES and w["color"] != TITLE_SHADOW and (only is None or only(w))]
        for index, (first, first_box) in enumerate(texts):
            for second, second_box in texts[index + 1:]:
                if overlaps(first_box, second_box) and not exclusive(first, second, published):
                    names = [w.get("text") or w.get("bind_text") or w.get("bind") for w in (first, second)]
                    pair = tuple(slot_key(name or "") for name in names)
                    if pair in allowed or pair[::-1] in allowed:
                        continue
                    problems.append(f"{page['id']}: '{names[0]}' {first_box} overlaps '{names[1]}' {second_box}")
    return problems


def check_party_cards(manifest, has_levels, party_size):
    """The Party page's cards between the tabs and the footer: four 176 px apart
    or five 142 px apart. Without levels (FF II) no Lv or EXP line, and the MP
    and ailment lines move up. Every line of a card stays inside its card, and
    the middle column keeps one grid (the last HP change level with Next)."""
    page = next(p for p in manifest["pages"] if p["id"] == "party")
    widgets = page["widgets"]
    card = party_card_layout(party_size, has_levels)
    cards = [w for w in widgets if w["type"] == "rect" and w.get("keep_min") == 0 and
             re.fullmatch(r"party\.\d+\.present", w.get("need_bind", ""))]
    assert len(cards) == party_size and all(c["rect"][0] == 40 and c["rect"][2] == 1160 for c in cards)
    assert card["pitch"] == (176 if party_size <= 4 else 142)
    for slot, box_widget in enumerate(cards):
        y, tall = box_widget["rect"][1], box_widget["rect"][3]
        assert y == 136 + slot * card["pitch"] and tall == card["pitch"] - 8 and y + tall <= 846
        mine = [w for w in widgets if any(key.startswith(f"party.{slot}.") for key in bound_keys(w))]
        bound = {w.get("bind") or w.get("bind_text"): w["rect"][1] - y for w in mine
                 if w.get("bind") or w.get("bind_text")}
        rows = {key[len(f"party.{slot}."):]: offset for key, offset in bound.items()}
        assert ("level" in rows and "exp" in rows) == has_levels, (slot, rows)
        assert (rows["mp"], rows["status"]) == (card["magic"], card["ailments"])
        if not has_levels:                # the MP and ailment lines take the Lv line's place and the next
            assert (rows["mp"], rows["status"]) == ((62, 104) if party_size <= 4 else (38, 64))
        assert rows["roll"] == card["roll"][0] and rows["bar"] == card["bar"][0]
        assert rows["hit"] == card["next"] and rows["buffs"] == card["buffs"]
        assert rows.get("next") == (card["next"] if has_levels else None), (slot, rows)   # no Next in FF II
        assert {w["rect"][0] for w in widgets if w.get("bind_text") == f"party.{slot}.hit"} == {840}
        for w in mine:                    # nothing of a card spills out of it
            top, bottom = (text_box(w)[1], text_box(w)[3]) if w["type"] in TEXT_TYPES else \
                (w["rect"][1], w["rect"][1] + w["rect"][3])
            assert y <= top and bottom <= y + tall, (slot, w.get("bind") or w.get("bind_text"), top, bottom)


def check_palette():
    """The shared colours on every theme's panels: section titles and footer
    labels (gold) on panel and raised colours, the title on the header panel,
    and the lit tab's ink on the target colour, at the small-text rule (4.5:1)."""
    problems = []
    for theme in THEMES:
        for colour, role in ((GOLD_LABEL, PANEL), (GOLD_LABEL, RAISED), (TITLE_GOLD, PANEL), (INK, TARGET),
                             (MUTED, PANEL), (MUTED, RAISED), (INK, RAISED)):
            if contrast(colour, theme[role]) < 4.5:
                problems.append(f"{colour} on {theme[0]} {theme[role]}: {contrast(colour, theme[role]):.2f}:1")
    if problems:
        raise SystemExit("shared colours too faint:\n  " + "\n  ".join(problems))
    assert len(THEMES) == 10 and THEMES[HUD_THEME][0] == "Battle HUD"


def atlas_cells():
    """ui_cells as written in ui_art.h: name -> (x, y, w, h)."""
    text = (ROOT / "ui_art.h").read_text(encoding="ascii")
    return {name: tuple(int(n) for n in numbers) for name, *numbers in
            re.findall(r'\{"(\w+)", (\d+), (\d+), (\d+), (\d+), ui_art_\w+\}', text)}


def check_atlas(manifest):
    """The module's picture atlas and the dashboard agree: ui_art.h is what
    make_ui_art.py writes, ATLAS equals its cell table, and every picture
    widget names a real cell exactly, at a whole-number scale (crisp under
    nearest sampling), with the frames' own 9-slice insets."""
    text, _, _ = make_ui_art.header_text()
    if (ROOT / "ui_art.h").read_bytes() != text.encode("ascii"):
        raise SystemExit("ui_art.h is out of date: run tools/ffpr/make_ui_art.py")
    cells = atlas_cells()
    if cells != ATLAS or len(cells) < 40:
        raise SystemExit("dashboard.py ATLAS does not match ui_cells in ui_art.h "
                         "(tools/ffpr/make_ui_art.py --dict prints the table)")
    by_rect = {tuple(x / ATLAS_SIDE for x in (cx, cy, cx + cw, cy + ch)): name for name, (cx, cy, cw, ch) in cells.items()}
    used = 0
    for page in manifest["pages"]:
        for widget in page["widgets"]:
            if widget["type"] != "image" or "src" not in widget:
                continue                  # the map pictures come by src_bind from the module
            assert widget["src"] == ATLAS_KEY, widget["src"]   # no picture from a package or a game
            used += 1
            name = by_rect.get(tuple(widget["src_rect"]))
            assert name, f"{page['id']}: a picture widget names no atlas cell: {widget['src_rect']}"
            _, _, cw, ch = cells[name]
            if widget["fill"] == "slice":
                assert widget["slice"] == [SLICES[name]] * 4, name
            else:
                assert widget["fill"] == "stretch", name
                w, h = widget["rect"][2:]
                assert w % cw == 0 and h % ch == 0 and w // cw == h // ch >= 1, (name, widget["rect"])
    assert used > 0


def check_chrome(manifest):
    """Every tabbed page carries the same frame: seven tabs with exactly one
    lit, the page's own; the footer's four cells; and a bottom row of seven
    cells of which the first two are chips nobody can tap. Every action only
    switches the companion (a page, a saved switch): none presses a game
    button or writes game memory."""
    assert all(action["kind"] in ("page", "flag") for action in manifest["actions"].values())
    actions = {page_id: action for page_id, _, action, _ in PAGES + (STATS_PAGE,)}
    tabbed = [page for page in manifest["pages"] if page["id"] != "off"]
    assert sorted(page["id"] for page in tabbed) == sorted(actions)
    # the fourth tab is ITEMS or STATS by items.on: two gated copies in one place
    taps = [entry[2] for entry in PAGES]
    taps.insert(ITEMS_TAB + 1, STATS_PAGE[2])
    places = [[12 + i * 174, 76, 166, 44] for i in range(7)]
    places.insert(ITEMS_TAB + 1, places[ITEMS_TAB])
    for page in tabbed:
        widgets = page["widgets"]
        tab_buttons = [w for w in widgets if w["type"] == "button" and w.get("id", "").startswith("tab_")]
        assert len(tab_buttons) == 8 * len(THEMES), page["id"]
        assert [w["rect"] for w in tab_buttons[::len(THEMES)]] == places
        assert [w["on_tap"] for w in tab_buttons[::len(THEMES)]] == taps
        gated = [w.get("need_bind") for w in tab_buttons[::len(THEMES)]]
        assert gated == [None] * ITEMS_TAB + ["items.on", "!items.on"] + [None] * (6 - ITEMS_TAB), gated
        lit = {w["on_tap"] for w in tab_buttons if w["bg"] == THEMES[w["keep_min"]][TARGET]}
        both = {PAGES[ITEMS_TAB][2], STATS_PAGE[2]}
        assert lit == (both if actions[page["id"]] in both else {actions[page["id"]]}), (page["id"], lit)
        cells = [w for w in widgets if w["rect"][1] == 918 and w["rect"][3] == 66 and w.get("keep_min") == 0]
        assert [w["rect"][0] for w in cells] == [12 + i * 174 for i in range(6)] + [12 + 5 * 174, 12 + 6 * 174], \
            page["id"]
        assert [(w.get("on_tap"), w.get("need_bind")) for w in cells[5:7]] == [
            (PAGES[ITEMS_TAB][2], "items.on"), (STATS_PAGE[2], "!items.on")], page["id"]
        assert [w["type"] for w in cells[:2]] == ["rect", "rect"] and "on_tap" not in cells[0] | cells[1]
        assert all(w["type"] == "button" and w["on_tap"] in manifest["actions"] for w in cells[2:])
        footer = [w for w in widgets if w["type"] == "label" and w["rect"][1] == 875]
        assert {w["text"] for w in footer} == {"GIL", "TIME", "BATTLES", "EXP", "LAST EXP"}, page["id"]
        assert sum(w["type"] == "label" and w.get("text", "").startswith("FINAL FANTASY") and
                   w["color"] == TITLE_GOLD for w in widgets) == 1
    # the Battle HUD theme's ornaments exist on every tabbed page, and only there
    for page in tabbed:
        ornaments = [w for w in page["widgets"] if ornament(w)]
        assert ornaments and all(w["keep_min"] == HUD_THEME for w in ornaments), page["id"]


def check_hud(manifest, has_levels, party_size, charges):
    """The HUD page: its panels between the tabs and the footer; a fight variant
    and a field variant that never draw together (each text carries its gate
    on battle.active), PARTY STATUS on both; a card per member that fits (five
    for FF IV); no level, job or experience lines for FF II; spell charge cells
    only where the game counts charges; one element picture per element in each
    icon slot, in the module's element order; the reticle on the focus card; and
    no tap but the chrome's and the map's zoom."""
    page = next(p for p in manifest["pages"] if p["id"] == "hud")
    widgets = page["widgets"]
    chrome_ids = {id(w) for w in live_chrome(page)}
    own = [w for w in widgets if id(w) not in chrome_ids and w["rect"][1] < 1000]
    for w in own:
        box_ = text_box(w) if w["type"] in TEXT_TYPES else \
            [w["rect"][0], w["rect"][1], w["rect"][0] + w["rect"][2], w["rect"][1] + w["rect"][3]]
        if "x_bind" in w:                 # placed on the map by the module: the map itself is checked
            continue
        assert 128 <= box_[1] and box_[3] <= 846 and 12 <= box_[0] and box_[2] <= 1228, (w.get("text") or
                                                                                       w.get("bind_text"), box_)
        if w["type"] in TEXT_TYPES:
            left_column = box_[2] <= 822
            variant = w.get("hide_bind") in ("battle.active", "hud.magic")
            own_gate = w.get("hide_bind") in ("map.level",) or str(w.get("hide_bind", "")).startswith("focus.res_kind.")
            assert variant or own_gate or not left_column, (w.get("text") or w.get("bind_text"), box_)
            assert left_column or (box_[0] >= 832 and not variant), (w.get("text") or w.get("bind_text"), box_)
    # the party cards
    cards = [w for w in widgets if w["type"] == "rect" and w.get("keep_min") == 0 and w["rect"][0] == 840 and
             re.fullmatch(r"party\.\d+\.present", w.get("need_bind", "")) and w["rect"][2] == 380]
    assert len(cards) == party_size, len(cards)
    pitch = 168 if party_size <= 4 else 134
    assert [c["rect"][1] for c in cards] == [164 + i * pitch for i in range(party_size)]
    assert cards[-1]["rect"][1] + cards[-1]["rect"][3] <= 838
    bound = {slot_key(w.get("bind") or w.get("bind_text") or "") for w in widgets}
    assert ("party.N.lvline" in bound) == has_levels and ("party.N.next" in bound) == has_levels
    assert ("party.N.levelup" in {slot_key(w.get("need_bind", "")) for w in widgets}) == has_levels
    # spell charge cells and MP bars: the magic panel's two layouts (full, and
    # under QUICK ITEMS) each carry their own; the party cards add the MP bars
    for layout in (1, 2):
        cells = [w for w in widgets if re.fullmatch(r"party\.\d+\.ch\.\d\.max", w.get("need_bind", "")) and
                 w.get("hide_bind") == "hud.magic" and w["keep_min"] == layout]
        assert len(cells) == (8 * party_size if charges else 0)
        magic_bars = [w for w in widgets if w["type"] == "bar" and re.fullmatch(r"party\.\d+\.mp_now", w["bind"])
                      and w.get("hide_bind") == "hud.magic" and w["keep_min"] == layout]
        assert len(magic_bars) == (0 if charges else party_size)
    mp_bars = [w for w in widgets if w["type"] == "bar" and re.fullmatch(r"party\.\d+\.mp_now", w["bind"])]
    assert len(mp_bars) == (party_size if charges else 3 * party_size)
    assert not [w for w in widgets if re.fullmatch(r"party\.\d+\.ch\.\d\.max", w.get("need_bind", ""))
                and w.get("hide_bind") != "hud.magic"]
    # element pictures: the dashboard's order is the module's element numbering
    text = (ROOT / "extras.h").read_text(encoding="utf8")
    order = re.search(r"elements\[\] = \{([^}]*)\}", text).group(1)
    names = re.findall(r'"(\w+)"', order)
    from dashboard import ELEMENTS
    assert [f"el_{name.lower()}" for name in names] == list(ELEMENTS) and len(names) == 9
    by_rect = {tuple(widget_rect) : name for name, widget_rect in
               ((n, [x / ATLAS_SIDE for x in (c[0], c[1], c[0] + c[2], c[1] + c[3])]) for n, c in ATLAS.items())}
    for kind in ("weak", "res"):
        for slot in range(4):
            slot_icons = [w for w in widgets if w.get("hide_bind") == f"focus.{kind}.{slot}"]
            assert len(slot_icons) == 9 and len({tuple(w["rect"]) for w in slot_icons}) == 1
            for w in slot_icons:
                assert w["keep_min"] == w["keep_max"] and by_rect[tuple(w["src_rect"])] == ELEMENTS[w["keep_min"] - 1]
    reticle = [w for w in widgets if w["type"] == "image" and w.get("src_rect") and
               by_rect.get(tuple(w["src_rect"])) == "reticle"]
    assert len(reticle) == 1 and reticle[0]["need_bind"] == "focus.targeted" and reticle[0]["rect"][2] == 84
    card = next(w for w in widgets if w.get("need_bind") == "focus.present" and w["type"] == "rect")
    assert overlaps(reticle[0]["rect"][:2] + [reticle[0]["rect"][0] + 84, reticle[0]["rect"][1] + 84],
                    card["rect"][:2] + [card["rect"][0] + card["rect"][2], card["rect"][1] + card["rect"][3]])
    # taps: the chrome's, and the field map's zoom over its picture, drawn after it
    taps = [w for w in own if "on_tap" in w]
    assert [w["on_tap"] for w in taps] == ["next_zoom"] and taps[0]["input_block"]
    picture = next(w for w in own if w.get("id") == "hud_map")
    assert taps[0]["rect"] == picture["rect"] and widgets.index(taps[0]) > widgets.index(picture)
    # the crest's letter: dark on the gold (or the grey of a KO) crest, inside it
    for colour in (TITLE_GOLD, MUTED):
        assert contrast(TITLE_SHADOW, colour) >= 4.5, colour
    letters = [w for w in widgets if re.fullmatch(r"party\.\d+\.initial", w.get("bind_text", ""))]
    crests = [w for w in widgets if w["type"] == "image" and w.get("src_rect") and
              by_rect.get(tuple(w["src_rect"])) == "em_crest"]
    assert len(letters) == party_size and len(crests) == 3 * party_size
    for letter in letters:
        lb = text_box(letter)
        assert any(c["rect"][0] <= lb[0] and lb[2] <= c["rect"][0] + c["rect"][2] and c["rect"][1] <= lb[1] and
                   lb[3] <= c["rect"][1] + c["rect"][3] for c in crests), lb
    # a hint line and a combat log line: one widget per colour
    for prefix, lines in (("hint", 4), ("clog", 5)):
        for n in range(lines):
            kinds = {w["need_bind"].rsplit(".", 1)[1] for w in widgets
                     if w.get("bind_text") == f"{prefix}.{n}.text"}
            assert kinds == {"info", "warn", "bad", "good", "muted"}, (prefix, n, kinds)


def own_widgets(page):
    """A tabbed page's own widgets: neither the chrome nor the loader's lines."""
    chrome_ids = {id(w) for w in live_chrome(page)}
    return [w for w in page["widgets"] if id(w) not in chrome_ids and w["rect"][1] < 1000]


def check_history(manifest):
    """The History page: the combat log in full, HISTORY_LOG_LINES lines (no
    more than the module's ring keeps), newest first from the top, one widget
    per colour on each line, every line inside the log's panel; the last
    fights, this session, and the four totals kept over every session; and no
    tap but the chrome's."""
    page = next(p for p in manifest["pages"] if p["id"] == "history")
    own = own_widgets(page)
    ring = int(re.search(r"ClogSlots = (\d+)", (ROOT / "extras.h").read_text(encoding="utf8")).group(1))
    assert 0 < HISTORY_LOG_LINES <= ring
    x, y, width, height = HISTORY_LOG
    lines = []
    for n in range(ring):
        line = [w for w in own if w.get("bind_text") == f"clog.{n}.text"]
        if n >= HISTORY_LOG_LINES:
            assert not line, n
            continue
        assert {w["need_bind"] for w in line} == {f"clog.{n}.{kind}" for kind in
                                                   ("info", "warn", "bad", "good", "muted")}, n
        assert len(line) == 5 and len({tuple(w["rect"]) for w in line}) == 1, n
        box_ = text_box(line[0])
        assert x <= box_[0] and box_[2] <= x + width and y <= box_[1] and box_[3] <= y + height, (n, box_)
        lines.append(line[0]["rect"][1])
    assert lines == [HISTORY_LOG_TOP + n * HISTORY_LOG_PITCH for n in range(HISTORY_LOG_LINES)], lines
    # as many lines as the panel holds: one more would not fit, unless the ring has no more
    assert HISTORY_LOG_LINES == ring or HISTORY_LOG_TOP + HISTORY_LOG_LINES * HISTORY_LOG_PITCH + 15 > y + height
    needs = {w.get("need_bind") for w in own}
    assert "clog.none" in needs and "hist.none" in needs
    bound = {w.get("bind") or w.get("bind_text") for w in own}
    assert {f"hist.{slot}.text" for slot in range(4)} | {"session.text", "recap.text", "life.battles",
                                                          "life.defeated", "life.dealt", "life.time"} <= bound
    assert not [w for w in own if "on_tap" in w or "on_swipe_left" in w]


def check_options(manifest, roman, version):
    """The Options page: THEME steps through the ten themes and names the one in
    use; ten display-only tiles show each theme's panel and frame colours in
    theme order, each named, with one gold bar per theme under its own tile;
    Enemy details, Screen off and the Stats page are one tap away; About says
    what the companion is, that it only reads, and what is PC-tested only."""
    page = next(p for p in manifest["pages"] if p["id"] == "options")
    own = own_widgets(page)
    taps = [w["on_tap"] for w in own if "on_tap" in w]
    assert set(taps) == {"next_theme", "toggle_details", "show_off", "show_stats"}, taps
    theme_button = next(w for w in own if w.get("on_tap") == "next_theme")["rect"]
    names = [w for w in own if w["type"] == "label" and w.get("hide_bind") == "theme"]
    assert [w["text"] for w in names] == [theme[0].upper() for theme in THEMES]
    assert [w["keep_min"] for w in names] == list(range(len(THEMES)))
    for w in names:
        assert overlaps(text_box(w), [theme_button[0], theme_button[1], theme_button[0] + theme_button[2],
                                      theme_button[1] + theme_button[3]])
    tiles = [w for w in own if w["type"] == "rect" and "hide_bind" not in w and "need_bind" not in w and
             w["rect"][1] == SWATCH[1]]
    assert [(w["bg"], w["color"]) for w in tiles] == [(theme[PANEL], theme[6]) for theme in THEMES]
    assert all("on_tap" not in w for w in tiles)
    xs = [w["rect"][0] for w in tiles]
    assert all(b - a >= w["rect"][2] for a, b, w in zip(xs, xs[1:], tiles)), xs
    bars = [w for w in own if w["type"] == "rect" and w.get("hide_bind") == "theme" and w["bg"] == GOLD_LABEL]
    assert [w["keep_min"] for w in bars] == list(range(len(THEMES)))
    for bar, tile, theme in zip(bars, tiles, THEMES):
        assert bar["rect"][0] == tile["rect"][0] and bar["rect"][1] > tile["rect"][1] + tile["rect"][3]
        caption = [w for w in own if w["type"] == "label" and w.get("text") == theme[0].upper() and
                   "hide_bind" not in w]
        assert len(caption) == 1 and tile["rect"][0] <= text_box(caption[0])[0] and \
            text_box(caption[0])[2] <= tile["rect"][0] + tile["rect"][2], theme[0]
    texts = [w.get("text", "") for w in own if w["type"] == "label"]
    assert f"FINAL FANTASY {roman} COMPANION V{version}" in texts
    assert all(line in texts for line in ABOUT_LINES + PC_TESTED_LINES)
    assert any("memory only" in t for t in texts) and any("not yet on a device" in t for t in texts)


def check_hud_games(manifest, roman, has_levels, party_size, charges):
    """What changes between the five games: the title names the game and fits
    between the scrollwork at the size fit_text will pick ("FINAL FANTASY
    III" drops to scale 5); a game without levels (FF II) has no level,
    experience, NEXT or LEVEL UP widget on any page, and its HUD cards move the
    HP lines up into the level line's place; five members (FF IV) get the tight
    card and a five-row magic panel; spell charges only where the game counts
    them."""
    title = f"FINAL FANTASY {roman}"
    for page in manifest["pages"]:
        if page["id"] == "off":
            continue
        widgets = page["widgets"]
        wings = {name: next(w for w in widgets if w["type"] == "image" and
                            tuple(w["src_rect"]) == tuple(x / ATLAS_SIDE for x in (ATLAS[name][0], ATLAS[name][1],
                                                                                    ATLAS[name][0] + ATLAS[name][2],
                                                                                    ATLAS[name][1] + ATLAS[name][3])))
                 for name in ("wing_l", "wing_r")}
        left_edge = wings["wing_l"]["rect"][0] + wings["wing_l"]["rect"][2]
        right_edge = wings["wing_r"]["rect"][0]
        titles = [w for w in widgets if w["type"] == "label" and w.get("text", "").startswith("FINAL FANTASY") and
                  w["rect"][1] < 60]
        assert len(titles) == 2 and all(w["text"] == title for w in titles), page["id"]
        for w in titles:
            scale = w["text_scale"]
            while 4 * scale * len(title) > w["wrap_width"] and scale > w["text_min_scale"]:
                scale -= 1
            drawn = 4 * scale * len(title)
            assert drawn <= w["wrap_width"], (title, scale)
            start = w["rect"][0] - drawn // 2
            assert left_edge <= start and start + drawn <= right_edge, (title, scale, start)
    widgets = [w for page in manifest["pages"] for w in page["widgets"]]
    level_keys = re.compile(r"party\.\d+\.(lvline|level|level_show|exp|exp_show|next|next_show|levelup)")
    with_levels = [w for w in widgets if any(level_keys.fullmatch(k) for k in bound_keys(w))]
    assert bool(with_levels) == has_levels, roman
    hud = next(p for p in manifest["pages"] if p["id"] == "hud")["widgets"]
    card = hud_card_layout(party_size, has_levels)
    assert (party_size == 5) == (card["pitch"] == 134)
    tops = [w["rect"][1] for w in hud if w["type"] == "rect" and w.get("keep_min") == 0 and w["rect"][0] == 840 and
            re.fullmatch(r"party\.\d+\.present", w.get("need_bind", "")) and w["rect"][2] == 380]
    for slot, top in enumerate(tops):
        hp = [w for w in hud if w["type"] == "value" and w.get("bind") == f"party.{slot}.roll"]
        assert hp and {w["rect"][1] - top for w in hp} == {card["lvline"] if not has_levels else card["hp"][0]}
        bars = [w for w in hud if w["type"] == "bar" and w["bind"] == f"party.{slot}.bar"]
        assert {w["rect"][1] - top for w in bars} == {card["bar"][0]}
        if not has_levels:                # the HP line follows the name with no empty row between them
            name = next(w for w in hud if w.get("bind_text") == f"party.{slot}.name" and w["rect"][0] > 832)
            assert text_box(name)[3] <= hp[0]["rect"][1] <= text_box(name)[3] + 12, (slot, text_box(name))
        # every line below the level line moves up by the same amount (none for the games with levels)
        full = hud_card_layout(party_size, True)
        shift = 0 if has_levels else full["hp"][0] - full["lvline"]
        magic = [w for w in hud if w.get("bind_text") == f"party.{slot}.mp" and w["rect"][0] > 832]
        status = [w for w in hud if w.get("text") == "STATUS" and w.get("need_bind") == f"party.{slot}.present"]
        assert magic and {w["rect"][1] - top for w in magic} == {full["magic"] - shift}, slot
        assert status and {w["rect"][1] - top for w in status} == {full["status"] - shift}, slot
        assert {w["rect"][1] - top for w in bars} == {full["bar"][0] - shift}, slot
    # the magic panel's rows: full size alone, or 20 px apart (16 for five
    # members) under QUICK ITEMS, every one inside the panel
    for layout, scale in ((1, 3), (2, 2)):
        names = [w for w in hud if re.fullmatch(r"party\.\d+\.name", w.get("bind_text", "")) and w["rect"][0] < 400
                 and w.get("hide_bind") == "hud.magic" and w["keep_min"] == layout]
        assert len(names) == party_size and {w["text_scale"] for w in names} == {scale}
        rows = sorted({w["rect"][1] for w in names})
        if layout == 1:
            want = 30 if party_size == 5 else 34 if not charges else 36
        else:
            want = compact_pitch(party_size)
            assert want == (16 if party_size == 5 else 20) and rows[0] >= COMPACT_TOP
            assert rows[0] >= QUICK_CELLS[1] + QUICK_CELLS[3]
        assert all(b - a == want for a, b in zip(rows, rows[1:])), (layout, rows)
        assert all(text_box(w)[3] <= MAGIC[1] + MAGIC[3] for w in names), layout
        if layout == 1:
            continue
        # under QUICK ITEMS every piece of a row stays in its own band of the panel
        for w in hud:
            if w.get("hide_bind") != "hud.magic" or w["keep_min"] != 2 or \
                    not re.match(r"party\.\d+\.", w.get("need_bind", "")):
                continue
            top, bottom = (text_box(w)[1], text_box(w)[3]) if w["type"] in TEXT_TYPES else \
                (w["rect"][1], w["rect"][1] + w["rect"][3])
            band = COMPACT_TOP + int(re.match(r"party\.(\d+)\.", w["need_bind"]).group(1)) * want
            assert band <= top and bottom <= min(band + want, MAGIC[1] + MAGIC[3]), \
                (w.get("bind") or w.get("bind_text") or w.get("text"), band, top, bottom)


def check_gate_pairs(manifest, published, items_on):
    """Every 3.0 data panel has its fallback for a build that does not read the
    data, in the same place and gated on the opposite switch, so a feature
    that is off never leaves an empty box. ITEMS: the fourth tab and the bottom
    row's cell are ITEMS (items.on) or STATS (!items.on); the HUD's magic panel
    is the magic rows alone (hud.magic 1) or QUICK ITEMS above smaller rows
    (hud.magic 2), nothing in it waiting for the fight alone; the Items page
    says when the list is not read. The module publishes the switches in every
    build, and item.* or inv.* values only with the list on, so every widget
    bound to one waits for one of them (or for hud.magic 2)."""
    assert {"items.on", "hud.magic", "hud.quick"} <= published
    assert items_on == any(re.match(r"(item|inv)\.", key) for key in published), items_on
    for page in manifest["pages"]:
        if page["id"] == "off":
            continue
        widgets = page["widgets"]
        for prefix in ("tab_", "go_"):
            pair = [[w for w in widgets if w["type"] == "button" and w.get("id", "").startswith(prefix) and
                     w["on_tap"] == action] for action in (PAGES[ITEMS_TAB][2], STATS_PAGE[2])]
            assert len(pair[0]) == len(pair[1]) == len(THEMES), (page["id"], prefix)
            assert {w["need_bind"] for w in pair[0]} == {"items.on"} and {w["need_bind"] for w in pair[1]} == {"!items.on"}
            assert len({tuple(w["rect"]) for w in pair[0] + pair[1]}) == 1, (page["id"], prefix)
            x, y, width, height = pair[0][0]["rect"]
            inside = [w for w in widgets if w["type"] in ("label", "image") and x <= w["rect"][0] < x + width and
                      y <= w["rect"][1] < y + height]
            assert {w.get("need_bind") for w in inside} == {"items.on", "!items.on"}, (page["id"], prefix)
            assert {w["text"] for w in inside if w["type"] == "label"} == {"ITEMS", "STATS"}
        for w in widgets:
            if not any(re.match(r"(item|inv)\.", key) for key in bound_keys(w)):
                continue
            assert re.fullmatch(r"(item|inv)\.(\d+\.show|none|more)", w.get("need_bind", "")) or \
                w.get("need_bind") == "items.on", (page["id"], w.get("bind") or w.get("bind_text"))
            assert page["id"] in ("hud", "items"), page["id"]
            if page["id"] == "hud":
                assert (w.get("hide_bind"), w.get("keep_min")) == ("hud.magic", 2), w.get("bind") or w.get("bind_text")
    hud = next(p for p in manifest["pages"] if p["id"] == "hud")
    x0, y0, width, height = MAGIC
    field = lambda w: w.get("need_bind") == "!battle.active" or (w.get("hide_bind"), w.get("keep_min")) == (
        "battle.active", 0) or "x_bind" in w    # the field variant shares the place
    inside = [w for w in own_widgets(hud) if x0 <= w["rect"][0] < x0 + width and y0 <= w["rect"][1] < y0 + height
              and not field(w)]
    layouts = {(w.get("hide_bind"), w.get("keep_min")) for w in inside}
    # the panel itself (once per theme) and its frame wait for the fight; all on it for one layout
    panel = [w for w in inside if w["rect"] == list(MAGIC)]
    assert panel and all(w.get("need_bind") == "battle.active" for w in panel)
    rest = [w for w in inside if w["rect"] != list(MAGIC)]
    assert all((w.get("hide_bind"), w.get("keep_min")) in (("hud.magic", 1), ("hud.magic", 2)) or
               (w.get("hide_bind") == "theme" and w.get("need_bind") == "hud.quick") for w in rest), layouts
    titles = {w["keep_min"]: w["text"] for w in rest if w["type"] == "label" and w["rect"][:2] == [x0 + 12, y0 + 10]}
    assert titles[1] in ("SPELL CHARGES", "MAGIC") and titles[2] == "QUICK ITEMS", titles
    items = next(p for p in manifest["pages"] if p["id"] == "items")
    lines = [w for w in items["widgets"] if w["type"] == "label" and w.get("need_bind") in ("items.on", "!items.on")
             and w["rect"][1] == 142]
    assert {w["need_bind"] for w in lines} == {"items.on", "!items.on"} and len({tuple(w["rect"]) for w in lines}) == 1


def check_items_page(manifest):
    """The Items page: as many rows as the module publishes (InvSlots in
    extras.h), two columns of ITEM_ROWS numbered down the first column first,
    each a name and an "x" count that stay side by side inside their column
    and the panel; the empty, total and "more" lines; no tap but the chrome's.
    QUICK ITEMS on the HUD: one cell per quick slot the module publishes, each
    with its picture, count and name inside it, all above the smaller magic
    rows, and "NO ITEMS" when there is none. The About panel lists the item
    list as new and PC-tested."""
    text = (ROOT / "extras.h").read_text(encoding="utf8")
    slots = int(re.search(r"InvSlots = (\d+)", text).group(1))
    quick = int(re.search(r"QuickSlots = (\d+)", text).group(1))
    assert slots == INV_SLOTS == len(ITEM_COLUMNS) * ITEM_ROWS and quick == QUICK_SLOTS
    page = next(p for p in manifest["pages"] if p["id"] == "items")
    own = own_widgets(page)
    for slot in range(slots + 1):
        mine = [w for w in own if any(key.startswith(f"inv.{slot}.") for key in bound_keys(w))]
        if slot == slots:
            assert not mine
            continue
        column, row = divmod(slot, ITEM_ROWS)
        x, y = ITEM_COLUMNS[column], ITEM_TOP + row * ITEM_PITCH
        names = [w for w in mine if w.get("bind_text") == f"inv.{slot}.name"]
        counts = [w for w in mine if w.get("bind") == f"inv.{slot}.count"]
        assert len(names) == len(counts) == 1 and counts[0]["text"] == "x" and counts[0]["align"] == "right"
        name_box, count_box = text_box(names[0]), text_box(counts[0])
        assert name_box[1] == count_box[1] == y and name_box[2] < count_box[0], slot
        assert x <= name_box[0] and count_box[2] <= x + ITEM_COLUMN_WIDTH and count_box[3] <= 846, slot
        assert all(w["need_bind"] == f"inv.{slot}.show" for w in mine), slot
    needs = {w.get("need_bind") for w in own}
    assert {"inv.none", "inv.more", "items.on", "!items.on"} <= needs
    assert not [w for w in own if "on_tap" in w]
    hud = next(p for p in manifest["pages"] if p["id"] == "hud")["widgets"]
    x0, y0, width, height, pitch = QUICK_CELLS
    assert y0 + height <= COMPACT_TOP and x0 + (quick - 1) * pitch + width <= MAGIC[0] + MAGIC[2]
    for slot in range(quick + 1):
        mine = [w for w in hud if any(key.startswith(f"item.{slot}.") for key in bound_keys(w))]
        if slot == quick:
            assert not mine
            continue
        x = x0 + slot * pitch
        kinds = sorted(w["type"] for w in mine)
        assert kinds == ["image", "label", "value"], (slot, kinds)
        for w in mine:
            box_ = text_box(w) if w["type"] in TEXT_TYPES else \
                [w["rect"][0], w["rect"][1], w["rect"][0] + w["rect"][2], w["rect"][1] + w["rect"][3]]
            assert x <= box_[0] and box_[2] <= x + width and y0 <= box_[1] and box_[3] <= y0 + height, (slot, box_)
        assert not [w for w in mine if "on_tap" in w]
    cells = [w for w in hud if w.get("need_bind") == "hud.quick" and w["type"] == "rect"]
    assert [w["rect"] for w in cells[::len(THEMES)]] == [[x0 + i * pitch, y0, width, height] for i in range(quick)]
    # "NO ITEMS" where no quick item is shown, in the panel's QUICK ITEMS layout
    empty = [w for w in hud if w.get("need_bind") == "item.none"]
    assert len(empty) == 1 and (empty[0].get("hide_bind"), empty[0].get("keep_min")) == ("hud.magic", 2)
    # the About panel names the item list among what is new and PC-tested, and
    # says it was checked against the code of each game
    options = next(p for p in manifest["pages"] if p["id"] == "options")
    notes = [w.get("text", "") for w in own_widgets(options) if w["type"] == "label"]
    assert any("item list" in t and "new in 3.0" in t for t in notes) and \
        any("item list" in t and "code" in t for t in notes), notes


def live_chrome(page):
    """The widgets every tabbed page shares (the chrome): drawn first, up to the
    last widget of the bottom row's last cell."""
    widgets = page["widgets"]
    last = max(index for index, w in enumerate(widgets) if w["rect"][1] >= 918 and w["rect"][1] < 990)
    return widgets[:last + 1]


def ornament(widget):
    """A Battle HUD theme decoration: a picture, a frame over a transparent box,
    or the title's shadow, gated on one theme."""
    return widget.get("hide_bind") == "theme" and (
        widget["type"] == "image" or widget.get("bg", "#FF")[1:3] == "00" or widget.get("color") == TITLE_SHADOW)


def check_package(path, title, gate, version, binary, published, theme, has_levels, party_size, charges, roman,
                  items_on=True):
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
            # a build without the item list publishes no item.* or inv.* value:
            # those widgets then stay hidden behind their gates (check_gate_pairs)
            if not items_on and re.match(r"(item|inv)\.", name):
                continue
            if name and name not in published and name not in HOST_VALUES:
                raise SystemExit(f"{path.name}: widget waits for '{name}', which the module never publishes")
        if "hide_bind" in widget:
            name = re.sub(r"\.\d+\.", ".N.", widget["hide_bind"])
            assert 0 <= widget["keep_min"] == widget["keep_max"] < HIDE_RANGES.get(
                re.sub(r"\.\d+$", ".N", name), 0), widget["hide_bind"]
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
    field = next(page for page in manifest["pages"] if page["id"] == "field")["widgets"]
    view = [w for w in field if w.get("pan_zoom")]
    cover = [w for w in field if w.get("input_block")]
    assert len(view) == 1 and len(cover) == 1 and view[0]["rect"] == cover[0]["rect"] == [40, 136, 704, 704]
    assert field.index(cover[0]) > field.index(view[0]) and cover[0]["on_tap"] == "next_zoom"
    assert view[0]["need_bind"] == cover[0]["need_bind"] == "minimap.ready" and view[0]["src_hold"] is False
    assert "transition" not in manifest["actions"]["show_field"] and view[0]["max_zoom"] == 64
    assert "transition" not in manifest["actions"]["show_hud"]
    # the helper that loads the next stitched picture: one visible pixel under the map, drawn before it
    ahead = [w for w in field if w.get("src_bind") == "minimap.next"]
    assert len(ahead) == 1 and ahead[0]["rect"] == [392, 488, 1, 1] and field.index(ahead[0]) < field.index(view[0])
    assert ahead[0]["need_bind"] == "minimap.ready" and ahead[0]["src_hold"] is False
    # Pages: every tabbed page carries all seven tabs, the theme switch and the
    # details switch; the screen-off page has one full-screen button back to the map.
    tabs = {entry[2] for entry in PAGES}
    order = ["hud", "party", "field", "items", "stats", "log", "history", "options", "off"]
    assert [page["id"] for page in manifest["pages"]] == order
    for page in manifest["pages"]:
        ids = [w["id"] for w in page["widgets"] if "id" in w]
        assert len(ids) == len(set(ids)), page["id"]
        taps = {w["on_tap"] for w in page["widgets"] if "on_tap" in w}
        if page["id"] == "off":
            assert taps == {"show_hud"} and page["widgets"][0]["rect"] == [0, 0, 1240, 1080]
        else:
            assert tabs | {"next_theme", "toggle_details"} <= taps, page["id"]
            swipes = [w for w in page["widgets"] if "on_swipe_left" in w]
            here = [entry[0] for entry in PAGES].index("items" if page["id"] == "stats" else page["id"])
            left = PAGES[(here + 1) % len(PAGES)][2]
            right = PAGES[(here - 1) % len(PAGES)][2]
            assert all(w["rect"] == [0, 0, 1240, 1080] for w in swipes)
            actual = [(w.get("need_bind"), w["on_swipe_left"], w["on_swipe_right"]) for w in swipes]
            expected = [(None, left, right)]
            if page["id"] == "field":
                expected = [("items.on", "show_items", right), ("!items.on", "show_stats", right)]
            elif page["id"] == "log":
                expected = [("items.on", left, "show_items"), ("!items.on", left, "show_stats")]
            assert actual == expected, (page["id"], actual)
    options = next(page for page in manifest["pages"] if page["id"] == "options")
    assert "show_off" in {w.get("on_tap") for w in options["widgets"]}
    # The same states on every tabbed page: the loader's error, a line while
    # the reader has not started, and the version.
    for page in manifest["pages"][:-1]:
        needs = {w.get("need_bind") for w in page["widgets"]}
        texts = {w.get("text") for w in page["widgets"] if w["type"] == "label"}
        assert {"module_error", "!module_ready"} <= needs and f"V{version}" in texts, page["id"]
    for page_id, _, name, _ in PAGES + (STATS_PAGE,):
        assert manifest["actions"][name]["kind"] == "page" and manifest["actions"][name]["page"] == page_id
    assert manifest["actions"]["show_off"] == {"kind": "page", "page": "off"}
    for page in manifest["pages"][:-1]:     # every theme is complete on every tabbed page
        own = [w for w in page["widgets"] if w.get("hide_bind") == "theme" and not ornament(w)]
        assert own and all(sum(w["keep_min"] == index for w in own) == len(own) // len(THEMES)
                           for index in range(len(THEMES))), page["id"]
    themed = [w for w in widgets if w.get("hide_bind") == "theme" and not ornament(w)]
    assert all(sum(w["keep_min"] == index for w in themed) == len(themed) // len(THEMES)
               for index in range(len(THEMES)))
    check_palette()
    check_atlas(manifest)
    check_chrome(manifest)
    check_party_cards(manifest, has_levels, party_size)
    check_hud(manifest, has_levels, party_size, charges)
    check_history(manifest)
    check_options(manifest, roman, version)
    check_hud_games(manifest, roman, has_levels, party_size, charges)
    check_gate_pairs(manifest, published, items_on)
    check_items_page(manifest)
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
    options.add_argument("--game", type=int, choices=range(1, 6), help="build and test one title")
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
    layouts = {(0x78, 0x80): [], (0x80, 0x88): []}   # the item record layouts the tests ran with
    games = [game for game in GAMES if not chosen.game or game[0] == chosen.game]
    for number, roman, title, source, test, version, party in games:
        gate = build_id(number)
        module, lines = compile_and_test(number, title, source, test)
        if sum(line.startswith("Passed") for line in lines) != 3:
            raise SystemExit(f"FF{roman}: tests did not all pass\n" + "\n".join(lines))
        if source not in switched_off:      # once for each module source
            test_without_vehicles(number, test)
            switched_off.add(source)
            print(f"FF{roman}: tests also pass with the vehicle markers switched off")
        items_on, item_layout = item_profile(number)
        if items_on:
            test_without_items(number, test)
            # I-III keep the item's save record and content row at 0x78 / 0x80, IV-V at 0x80 / 0x88
            assert item_layout == ((0x78, 0x80) if number <= 3 else (0x80, 0x88)), (roman, item_layout)
            layouts[item_layout].append(roman)
            print(f"FF{roman}: tests also pass with the item list switched off")
        assert items_on == any("item list." in line for line in lines), roman
        binary = check_module(module)
        name = f"FF{roman} Pixel Remaster Live Minimap and Party HP" if number == 1 else \
            f"Final Fantasy {roman} Pixel Remaster Live Minimap and Party HP"
        module_path = f"modules/android-arm64-v8a/{title}.so"
        block = {"abi": 1, "build_ids": [gate], "libraries": {"android-arm64-v8a": {
            "path": module_path, "sha256": hashlib.sha256(binary).hexdigest()}}}
        # FF II has no character levels, the same rule as HasLevels in make_extras
        manifest = live_manifest(title, name, f"Final Fantasy {roman}", block, party, version,
                                 GAME_THEME[roman], has_levels=number != 2, charges=number in CHARGE_GAMES)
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
        widgets = check_package(path, title, gate, version, binary, published, GAME_THEME[roman], number != 2,
                                party, number in CHARGE_GAMES, roman, items_on)
        with ZipFile(path) as archive:
            assert archive.read("dualscreen/manifest.json") == committed.read_bytes()
        report.append({"game": f"FF{roman}", "package": path.name, "version": version,
                       "build_id": gate[:32], "module_bytes": len(binary), "widgets": widgets,
                       "sha256": hashlib.sha256(path.read_bytes()).hexdigest(),
                       "tests": lines})
        print(f"FF{roman}: {path.name}  ({len(binary)} byte module, {widgets} widgets, 3 test groups passed)")

    # all five games were built and checked, each with its own party size
    assert [entry["game"] for entry in report] == [f"FF{game[1]}" for game in games]
    assert [entry[6] for entry in GAMES] == [4, 4, 4, 5, 4]
    # the item list's tests ran over both record layouts (I-III and IV-V) where the list is on
    print("Item list: tests ran with the I-III record layout for " + (", ".join(layouts[(0x78, 0x80)]) or "none") +
          " and the IV-V layout for " + (", ".join(layouts[(0x80, 0x88)]) or "none"))
    (BUILD / "build_report.json").write_bytes((json.dumps(report, indent=2) + "\n").encode("utf8"))
    print(f"Packages and build_report.json are in {BUILD}")


if __name__ == "__main__":
    sys.exit(main())
