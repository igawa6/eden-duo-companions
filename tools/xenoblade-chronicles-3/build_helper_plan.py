#!/usr/bin/env python3
# SPDX-FileCopyrightText: Copyright 2026 arlomonroe
# SPDX-License-Identifier: GPL-3.0-or-later
"""Build the format-2 load plan for the Xenoblade Chronicles 3 guest helper.

Compiles native/helper/xc3_guest_helper.S (clang, aarch64-none-elf), resolves its external
symbols to mailbox / main / code relocations and writes
packages/XenobladeChronicles3/dualscreen/guest/<BUILD>/load-plan.json.

The game's executable is never part of this repository: pass the player's exefs/main (NSO) and
its decompressed flat image (vaddr == file offset) with --nso / --main-bin or XC3_NSO /
XC3_MAIN_BIN. Every hook byte and the segment layout are checked against them.

Usage:
    python3 tools/xenoblade-chronicles-3/build_helper_plan.py --nso exefs/main --main-bin main.bin
"""
from __future__ import annotations

import argparse
import json
import os
import re
import struct
import subprocess
import sys
import tempfile
from pathlib import Path

REPO_ROOT = Path(__file__).resolve().parents[2]
HELPER_SRC = REPO_ROOT / "native/helper/xc3_guest_helper.S"
PACKAGE_GUEST = REPO_ROOT / "packages/XenobladeChronicles3/dualscreen/guest"

TITLE_ID = 0x010074F013262000
BUILD_ID = "82D187FE9EF9BE921B8E1B1CDDF7BD287CDB22C1000000000000000000000000"

# The per-frame update (MainThread, once per frame): stp x29, x30, [sp, #-0x30]!
HOOK_OFFSET = 0x675A4
HOOK_EXPECTED = bytes.fromhex("fd7bbda9")

MAILBOX_SIZE = 4096
MAILBOX_EPOCH_OFFSET = 4092
MAX_GUEST_CODE_BYTES = 64 * 1024

# External symbol -> (target, addend). "main" addends are offsets from main's load base.
SYMBOLS: dict[str, tuple[str, int]] = {
    "xc3_mailbox_base": ("mailbox", 0),
    "xc3_resume": ("main", HOOK_OFFSET + 4),
    # Autosave manager (xc3_layout.h): its vtable, its event handler and the GOT slots of the
    # autosave request event's lazily numbered type id (guard byte, id).
    "xc3_autosave_vtable": ("main", 0x1B167B0),
    "xc3_autosave_on_event": ("main", 0xD3E3B0),
    "xc3_autosave_event_guard": ("main", 0x1B63CA0),
    "xc3_autosave_event_id": ("main", 0x1B63CA8),
    # The game data root's GOT slot (xc3_layout.h GameRoot) and the quest menu's activate /
    # deactivate routine (entry, on).
    "xc3_game_root": ("main", 0x1B4B820),
    "xc3_quest_set_active": ("main", 0x643C4C),
    # The autosave manager's can-save rule (manager, request), the game data block getter
    # (pointer to the context), the accessory menu's equip routine and the stats routine it
    # runs on closing.
    "xc3_autosave_can_save": ("main", 0xD3E8CC),
    "xc3_game_block": ("main", 0xE895DC),
    # The field clock getter (pointer to the context): +0x1B4 holds the reasons the field is
    # paused (bit 0 the main menu), +0x1B0 its speed.
    "xc3_field_clock": ("main", 0xE898D0),
    # The area map's marker store (menu, float x / z pair, kind).
    "xc3_marker_store": ("main", 0xADBD10),
    # The area map's marker remove (menu).
    "xc3_marker_clear": ("main", 0xADBC30),
    # Skip travel: the map jump request (context, request), the notice the area map sends the
    # field after it (context), and what the map asks first: is the location discovered
    # (context, row id), does its condition hold (context, id*), is the story past the point
    # where map 0x18 gives way to 0x1C (context).
    "xc3_map_jump": ("main", 0xD65F00),
    "xc3_travel_started": ("main", 0x54FCC8),
    "xc3_location_discovered": ("main", 0x3036F4),
    "xc3_condition": ("main", 0x3029C8),
    "xc3_late_story": ("main", 0x59CC04),
    "xc3_equip_accessory": ("main", 0x58689C),
    "xc3_character_refresh": ("main", 0x310ADC),
    # A character's classes (context, character id): the current class and the class records,
    # each with its gem list, whose own methods the gem op calls.
    "xc3_character_classes": ("main", 0x2FA414),
    # Class change, as the class menu's confirm and its caller run it: the kit-changing notice,
    # the class-changed notices (context, flag) and (context), the accessory inventory and its
    # entry for a remembered accessory (inventory, handle), whether a class has had its first
    # kit (context, character, class), the game's Auto-Build (context, character id*), its
    # notice, and the mark that the class has its kit (context, character, class, on).
    "xc3_kit_changing": ("main", 0x54FB6C),
    "xc3_class_changed": ("main", 0x55F47C),
    "xc3_party_changed": ("main", 0x546F50),
    "xc3_accessory_inventory": ("main", 0x2FB78C),
    "xc3_accessory_by_handle": ("main", 0x2EAB64),
    "xc3_class_built": ("main", 0x2DB7B0),
    "xc3_auto_build": ("main", 0x58B6F4),
    "xc3_auto_built": ("main", 0x54A7A0),
    "xc3_class_set_built": ("main", 0x2DB738),
    # The party's field models after a class change: the field's state (pointer to the
    # context; +0xE8 its state word), the party-models manager (pointer to the context; +0x60
    # its step runner), the game's allocator (kind) and allocation (size, allocator, align,
    # name, 0), the empty name the game passes, the "load the party's models again" step's
    # constructor (step), the runner's attach (runner, step) and the list insert (node, list).
    "xc3_field_state": ("main", 0xE89538),
    "xc3_party_models": ("main", 0xE89624),
    "xc3_allocator": ("main", 0x3D1AC),
    "xc3_allocate": ("main", 0x3D250),
    "xc3_empty_name": ("main", 0x14C6AD6),
    "xc3_models_reload_new": ("main", 0xD2B250),
    "xc3_step_attach": ("main", 0xD31EC0),
    "xc3_list_add": ("main", 0xE93638),
    # Arts and skills: the menus' kit object (object, context, character id) and its end, the
    # limit (object, class id*) and count (object) of each limited kind of art, and the kit
    # check the skills menu runs after a change (object, two answer bytes).
    "xc3_kit_object": ("main", 0x63571C),
    "xc3_kit_object_done": ("main", 0x6379E4),
    "xc3_dir_arts_limit": ("main", 0x635F4C),
    "xc3_dir_arts_count": ("main", 0x636254),
    "xc3_set_arts_limit": ("main", 0x6360D0),
    "xc3_set_arts_count": ("main", 0x63656C),
    "xc3_kit_check": ("main", 0x636F7C),
    # Soul Tree: an Ouroboros form's record (context, form), a node's bit (tree, node) and its
    # setter (tree, node, on), the SP change (tree, amount) and the form's rebuild from its
    # tree (context, form).
    "xc3_ouroboros": ("main", 0x2FA44C),
    "xc3_tree_has": ("main", 0x2E4964),
    "xc3_tree_set": ("main", 0x2E492C),
    "xc3_sp_add": ("main", 0x2E490C),
    "xc3_form_rebuild": ("main", 0x3136D8),
}

# Entry bytes of every main function the helper calls, so a different build fails loudly.
CALLEE_ENTRIES = {
    0xD3E3B0: "ffc300d1",  # sub sp, sp, #0x30 (autosave manager event handler)
    0x643C4C: "ff8301d1",  # sub sp, sp, #0x60 (quest activate / deactivate)
    0xD3E8CC: "ffc300d1",  # sub sp, sp, #0x30 (autosave can-save rule)
    0xE895DC: "080040f9",  # ldr x8, [x0] (game data block getter)
    0xE898D0: "080040f9",  # ldr x8, [x0] (field clock getter)
    0xADBD10: "ff0302d1",  # sub sp, sp, #0x80 (area map marker store)
    0xADBC30: "e923bc6d",  # stp d9, d8, [sp, #-0x40]! (area map marker remove)
    0xD65F00: "fd7bbda9",  # stp x29, x30, [sp, #-0x30]! (map jump request)
    0x54FCC8: "ffc300d1",  # sub sp, sp, #0x30 (skip travel notice)
    0x3036F4: "e80300aa",  # mov x8, x0 (location discovered)
    0x3029C8: "48c200f0",  # adrp x8, ... (condition check, a jump through the game's table)
    0x59CC04: "fd7bbfa9",  # stp x29, x30, [sp, #-0x10]! (story point test)
    0x58689C: "ff8302d1",  # sub sp, sp, #0xa0 (equip accessory)
    0x310ADC: "fd7bbda9",  # stp x29, x30, [sp, #-0x30]! (character stats)
    0x2FA414: "fd7bbea9",  # stp x29, x30, [sp, #-0x20]! (a character's classes)
    0x2D5740: "fd7bbda9",  # stp x29, x30, [sp, #-0x30]! (gem list setter, reached by its vtable)
    0x54FB6C: "ff8300d1",  # sub sp, sp, #0x20 (kit-changing notice)
    0x55F47C: "ffc300d1",  # sub sp, sp, #0x30 (class-changed notice)
    0x546F50: "ff8300d1",  # sub sp, sp, #0x20 (party-changed notice)
    0x2FB78C: "ff8300d1",  # sub sp, sp, #0x20 (accessory inventory)
    0x2EAB64: "e80300aa",  # mov x8, x0 (inventory entry by handle)
    0x2DB7B0: "a1020034",  # cbz w1, ... (class has its first kit)
    0x58B6F4: "fd7bbea9",  # stp x29, x30, [sp, #-0x20]! (Auto-Build)
    0x54A7A0: "ff8300d1",  # sub sp, sp, #0x20 (Auto-Build notice)
    0x2DB738: "ffc300d1",  # sub sp, sp, #0x30 (mark a class's first kit)
    0xE89538: "080040f9",  # ldr x8, [x0] (field state getter)
    0xE89624: "080040f9",  # ldr x8, [x0] (party-models manager getter)
    0x3D1AC: "fd7bbea9",  # stp x29, x30, [sp, #-0x20]! (allocator by kind)
    0x3D250: "290040f9",  # ldr x9, [x1] (allocate)
    0xD2B250: "ffc300d1",  # sub sp, sp, #0x30 (models-reload step constructor)
    0xD31EC0: "fd7bbea9",  # stp x29, x30, [sp, #-0x20]! (step runner attach)
    0xE93638: "280440f9",  # ldr x8, [x1, #8] (list insert)
    0x63571C: "fd7bbda9",  # stp x29, x30, [sp, #-0x30]! (kit object)
    0x6379E4: "e8a800d0",  # adrp x8, ... (kit object's end)
    0x635F4C: "fd7bbba9",  # stp x29, x30, [sp, #-0x50]! (limit of the first limited kind)
    0x636254: "ff0302d1",  # sub sp, sp, #0x80 (count of the first limited kind)
    0x6360D0: "fd7bbba9",  # stp x29, x30, [sp, #-0x50]! (limit of the second limited kind)
    0x63656C: "ff0302d1",  # sub sp, sp, #0x80 (count of the second limited kind)
    0x636F7C: "ff0301d1",  # sub sp, sp, #0x40 (kit check)
    0x2FA44C: "fd7bbea9",  # stp x29, x30, [sp, #-0x20]! (Ouroboros form record)
    0x2E4964: "28040051",  # sub w8, w1, #1 (Soul Tree node test)
    0x2E492C: "28040051",  # sub w8, w1, #1 (Soul Tree node set)
    0x2E490C: "080040b9",  # ldr w8, [x0] (SP change)
    0x3136D8: "213c0012",  # and w1, w1, #0xffff (form rebuild)
}

RELOC_KIND_MAP = {
    "R_AARCH64_CALL26": "aarch64_branch26",
    "R_AARCH64_JUMP26": "aarch64_branch26",
    "R_AARCH64_ADR_PREL_PG_HI21": "aarch64_adrp",
    "R_AARCH64_ADD_ABS_LO12_NC": "aarch64_add_lo12",
    "R_AARCH64_LDST64_ABS_LO12_NC": "aarch64_ldr64_lo12",
    "R_AARCH64_LDST32_ABS_LO12_NC": "aarch64_ldr32_lo12",
}


def nso_layout(nso: bytes) -> tuple[dict, int, str]:
    if nso[:4] != b"NSO0":
        raise SystemExit("not an NSO0 image")
    f = struct.unpack_from("<16I", nso, 0x10)
    text_mem, text_size = f[1], f[2]
    ro_mem, ro_size = f[5], f[6]
    data_mem, data_size, bss = f[9], f[10], f[11]
    layout = {
        "segments": [
            {"location": text_mem, "size": text_size},
            {"location": ro_mem, "size": ro_size},
            {"location": data_mem, "size": data_size},
        ],
        "bss_size": bss,
    }
    return layout, data_mem + data_size + bss, nso[0x40:0x60].hex().upper()


def compile_helper(work: Path, clang: str, objcopy: str, readelf: str) -> tuple[bytes, str]:
    obj, binf = work / "helper.o", work / "helper.bin"
    subprocess.run([clang, "--target=aarch64-none-elf", "-c", str(HELPER_SRC), "-o", str(obj)], check=True)
    subprocess.run([objcopy, "-O", "binary", "--only-section=.text", str(obj), str(binf)], check=True)
    relocs = subprocess.run([readelf, "-r", str(obj)], check=True, capture_output=True, text=True).stdout
    return binf.read_bytes(), relocs


def parse_relocations(text: str, code_len: int) -> list[dict]:
    pattern = re.compile(
        r"([0-9a-fA-F]+)\s+[0-9a-fA-F]+\s+(R_AARCH64_\S+)\s+[0-9a-fA-F]+\s+(\S+)\s+([+-])\s+([0-9a-fA-F]+)")
    out = []
    for line in text.splitlines():
        m = pattern.fullmatch(line.strip())
        if not m:
            continue
        offset, kind, symbol, sign, addend = m.groups()
        assert kind in RELOC_KIND_MAP, f"unhandled relocation {kind}"
        assert symbol in SYMBOLS, f"undeclared external symbol {symbol}"
        offset = int(offset, 16)
        assert offset % 4 == 0 and offset + 4 <= code_len
        extra = int(addend, 16) * (1 if sign == "+" else -1)
        assert extra >= 0
        target, base = SYMBOLS[symbol]
        out.append(dict(offset=offset, kind=RELOC_KIND_MAP[kind], target=target, addend=base + extra))
    return out


def main() -> int:
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--nso", type=Path, default=os.environ.get("XC3_NSO"))
    ap.add_argument("--main-bin", type=Path, default=os.environ.get("XC3_MAIN_BIN"))
    ap.add_argument("--clang", default="clang")
    ap.add_argument("--objcopy", default="llvm-objcopy")
    ap.add_argument("--readelf", default="llvm-readelf")
    args = ap.parse_args()
    if not args.nso or not args.main_bin:
        ap.error("pass --nso and --main-bin (or set XC3_NSO / XC3_MAIN_BIN)")

    layout, main_size, build_id = nso_layout(Path(args.nso).read_bytes()[:0x100])
    assert build_id == BUILD_ID, f"NSO build id {build_id} is not Ver. 2.2.0's {BUILD_ID}"
    image = Path(args.main_bin).read_bytes()
    assert len(image) == main_size, f"main image is {len(image)} bytes, the NSO says {main_size}"
    assert image[HOOK_OFFSET:HOOK_OFFSET + 4] == HOOK_EXPECTED, "hook bytes differ; re-check the hook"
    for at, entry in CALLEE_ENTRIES.items():
        assert image[at:at + 4].hex() == entry, f"main+{at:#x} is not the expected function entry"

    with tempfile.TemporaryDirectory() as tmp:
        code, reloc_text = compile_helper(Path(tmp), args.clang, args.objcopy, args.readelf)
    assert code and len(code) % 4 == 0 and len(code) <= MAX_GUEST_CODE_BYTES
    for at in range(0, len(code), 4):
        word = struct.unpack_from("<I", code, at)[0]
        assert (word >> 24) != 0xD4 and ((word >> 24) != 0xD5 or word == 0xD503201F), (
            f"system instruction {word:08x} at +{at:#x}: the runtime refuses SVC/BRK/MSR in guest code")
    relocations = parse_relocations(reloc_text, len(code))
    assert {r["addend"] for r in relocations if r["target"] == "main"} <= {v for t, v in SYMBOLS.values() if t == "main"}

    plan = {
        "title_id": f"{TITLE_ID:016X}",
        "build_id": BUILD_ID,
        "module": "main",
        "format": 2,
        "layout": layout,
        "mailbox_size": MAILBOX_SIZE,
        "mailbox_epoch_offset": MAILBOX_EPOCH_OFFSET,
        "patches": [{
            "offset": HOOK_OFFSET,
            "expected": HOOK_EXPECTED.hex(),
            "replacement": struct.pack("<I", 0x14000000).hex(),
            "relocations": [{"offset": 0, "kind": "aarch64_branch26", "target": "code", "addend": 0}],
        }],
        "guest_code": {"bytes": code.hex(), "relocations": relocations},
    }
    out = PACKAGE_GUEST / BUILD_ID / "load-plan.json"
    out.parent.mkdir(parents=True, exist_ok=True)
    out.write_text(json.dumps(plan, indent=2) + "\n")
    print(f"{out.relative_to(REPO_ROOT)}: {len(code)} bytes of guest code, {len(relocations)} relocations")
    return 0


if __name__ == "__main__":
    sys.exit(main())
