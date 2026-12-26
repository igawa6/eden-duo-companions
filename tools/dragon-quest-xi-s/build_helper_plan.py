#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
"""Builds the DRAGON QUEST XI S guest helper's format-2 load plan (native/helper/dq11_guest_helper.S).

Offline: assembles the helper with the NDK's clang, links nothing, and writes
packages/DragonQuestXIS/dualscreen/guest/<build>/load-plan.json.

    ANDROID_NDK=<ndk> python3 tools/dragon-quest-xi-s/build_helper_plan.py --nso <exefs/main> --main-bin <flat image of main>

--nso is the game's own exefs `main` (NSO0: build id and segment layout). --main-bin is a flat image of the same main (file
offset == offset from main's base): every word the plan depends on is checked against it (the hooked instruction and the first
instruction of each game function the helper calls), so a plan is never built for another build of the game. Neither file is
part of this repository; the plan holds the helper's own code, addresses and the one instruction word the hook replaces.
"""
from __future__ import annotations

import argparse
import glob
import json
import os
import re
import struct
import subprocess
import sys
import tempfile
from pathlib import Path

REPO = Path(__file__).resolve().parents[2]
SRC = REPO / "native/helper/dq11_guest_helper.S"
OUT = REPO / "packages/DragonQuestXIS/dualscreen/guest"
TITLE_ID = "01006C300E9F0000"
BUILD_ID = "1719AABFA5EAE42B132B65770B87128800000000000000000000000000000000"

HOOK = 0x7D0F40           # AJackFieldPlayerController::Tick
HOOK_WORD = 0xFC170FEC    # str d12, [sp, #-0x90]!
MAILBOX_SIZE, EPOCH_OFFSET = 8192, 4092

# symbol -> (target, addend, the first instruction word main holds there; None: not code)
SYMBOLS = {
    "dq_mailbox_base": ("mailbox", 0, None),
    "dq_game_instance": ("main", 0x7817C30, None),            # the pointer to the game instance
    "dq_battle_tick": ("main", 0x7C61E0, 0xD10203FF),         # AJackBattlePlayerController::Tick (compared, not called)
    "dq_hud": ("main", 0xADC430, 0xF81D0FF5),                 # the local player's AJackHUD, or null
    "dq_can_open_menu": ("main", 0x7CE6D0, 0xA9BE4FF4),       # may the main menu be opened now (controller)
    "dq_zoom_learned": ("main", 0xE27500, 0xF81E0FF3),        # IsAcquiredRura
    "dq_table": ("main", 0xAC6700, 0xD100C3FF),               # a data table by its number
    "dq_table_want": ("main", 0x2CA2820, 0xA9BC5FF8),         # reads one row in (table, &name)
    "dq_travel": ("main", 0xB770E0, 0xF81C0FF7),              # DoRuraAction
    "dq_item_info": ("main", 0xDE55E0, 0xD10703FF),           # what the item menu knows of an item (its accessor, &name)
    "dq_item_fits": ("main", 0xDE9DB0, 0xD10143FF),           # IsExecutableAction (accessor, that, companion, 0)
    "dq_item_use": ("main", 0xA3A9F0, 0xFC180FEA),            # UseItem (item manager, bag, place, companion)
    "dq_gear_dual": ("main", 0x982680, 0xD101C3FF),           # what lets a companion hold two weapons (&array, companion, worn, 0x1f)
    "dq_gear_worn": ("main", 0xA38F60, 0xF81B0FF9),           # what a companion wears (&array, item manager, companion)
    "dq_gear_may": ("main", 0xA3BAA0, 0xF81D0FF5),            # may a companion wear it (item manager, companion, &name)
    "dq_gear_class": ("main", 0xA2CF80, 0xF81D0FF5),          # the item's class (item manager, &name)
    "dq_gear_fits": ("main", 0xA3BBB0, 0xD10203FF),           # may it go there, and what comes off for it
    "dq_gear_values": ("main", 0x981750, 0xD105C3FF),         # a companion's values with a list of gear
    "dq_gear_on": ("main", 0xA3C180, 0xD10183FF),             # (item manager, companion, place, index in the companion's own bag)
    "dq_gear_off": ("main", 0xA38DA0, 0xD10183FF),            # (item manager, companion, place)
    "dq_gear_show": ("main", 0xDE1EB0, 0xA9BE4FF4),           # dresses the companion's figure (the menus' accessor, companion)
    "dq_bag_room": ("main", 0xA39930, 0xD101C3FF),            # how many more of an item a bag takes
    "dq_bag_move": ("main", 0xA39830, 0xA9BB67FA),            # (item manager, to, from, index, how many)
    "dq_allocator": ("main", 0x78C0CC0, None),                # the pointer to GMalloc
    "dq_menu_may": ("main", 0xDAE4E0, 0xA9BD57F6),            # may a menu open (HUD)
    "dq_menu_buttons": ("main", 0xDAE7A0, 0xD10483FF),        # the buttons are the menus' from now on (HUD, controller, 0)
    "dq_menu_open": ("main", 0xE87860, 0xD10743FF),           # OpenMenu (menus, id, name, value, instead of the one open)
    "dq_menu_opened": ("main", 0x7CEAA0, 0xAA1303E0),         # inside main+0x7ce9c0: the menu button, once its menu is open
    "dq_name": ("main", 0x177DFC0, 0xF81A0FFC),               # an FName from a text (&name, text, 0, 1, 1, -1)
    "dq_hide_status": ("main", 0x154A230, 0xD100C3FF),        # CloseHudStatus, as a script calls it (menus, frame, result)
    "dq_resume": ("main", HOOK + 4, 0x6D012BEB),
}
RELOC_KINDS = {
    "R_AARCH64_CALL26": "aarch64_branch26",
    "R_AARCH64_JUMP26": "aarch64_branch26",
    "R_AARCH64_ADR_PREL_PG_HI21": "aarch64_adrp",
    "R_AARCH64_ADD_ABS_LO12_NC": "aarch64_add_lo12",
}
EXPECTED_RELOCATIONS = 37  # adrp + add of the mailbox, the game instance, the battle tick and the allocator, 27 bl, 2 b


def ndk_bin() -> Path:
    ndk = os.environ.get("ANDROID_NDK")
    if not ndk:
        sys.exit("ANDROID_NDK is not set")
    return Path(glob.glob(f"{ndk}/toolchains/llvm/prebuilt/*/bin")[0])


def nso_layout(nso: bytes) -> tuple[dict, str]:
    if nso[:4] != b"NSO0":
        sys.exit("--nso is not an NSO0 file")
    f = struct.unpack_from("<12I", nso, 0x10)
    layout = {"segments": [{"location": f[i], "size": f[i + 1]} for i in (1, 5, 9)], "bss_size": f[11]}
    return layout, nso[0x40:0x60].hex().upper()


def word(img: bytes, off: int) -> int:
    return struct.unpack_from("<I", img, off)[0]


def assemble(work: Path) -> tuple[bytes, list[dict]]:
    b, obj, raw = ndk_bin(), work / "helper.o", work / "helper.bin"
    subprocess.run([str(b / "clang"), "--target=aarch64-none-elf", "-c", str(SRC), "-o", str(obj)], check=True)
    subprocess.run([str(b / "llvm-objcopy"), "-O", "binary", "--only-section=.text", str(obj), str(raw)], check=True)
    listed = subprocess.run([str(b / "llvm-readelf"), "-r", str(obj)], check=True, capture_output=True, text=True).stdout
    relocs = []
    pat = re.compile(r"([0-9a-fA-F]+)\s+[0-9a-fA-F]+\s+(R_AARCH64_\S+)\s+[0-9a-fA-F]+\s+(\S+)\s+([+-])\s+([0-9a-fA-F]+)")
    for line in listed.splitlines():
        m = pat.fullmatch(line.strip())
        if not m:
            continue
        off, kind, sym, sign, extra = m.groups()
        if kind not in RELOC_KINDS or sym not in SYMBOLS:
            sys.exit(f"unexpected relocation {kind} {sym}")
        target, addend, _ = SYMBOLS[sym]
        relocs.append({"offset": int(off, 16), "kind": RELOC_KINDS[kind], "target": target,
                       "addend": addend + int(extra, 16) * (1 if sign == "+" else -1)})
    if len(relocs) != EXPECTED_RELOCATIONS:
        sys.exit(f"{len(relocs)} relocations, expected {EXPECTED_RELOCATIONS}")
    listing = subprocess.run([str(b / "llvm-objdump"), "-d", str(obj)], check=True, capture_output=True, text=True).stdout
    if re.search(r"\b[xw]18\b", listing):
        sys.exit("the helper names x18 (Android's shadow call stack): the host would refuse it")
    return raw.read_bytes(), relocs


def main() -> int:
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--nso", type=Path, required=True)
    ap.add_argument("--main-bin", type=Path, required=True)
    ap.add_argument("--check", action="store_true", help="only compare with the plan in the package")
    a = ap.parse_args()

    with a.nso.open("rb") as f:
        layout, build = nso_layout(f.read(0x100))
    if build != BUILD_ID:
        sys.exit(f"main's build id is {build}, the helper is for {BUILD_ID}")
    img = a.main_bin.read_bytes()
    if word(img, HOOK) != HOOK_WORD:
        sys.exit(f"main+{HOOK:#x} holds {word(img, HOOK):08x}, not {HOOK_WORD:08x}")
    for name, (target, addend, expect) in SYMBOLS.items():
        if target == "main" and expect is not None and word(img, addend) != expect:
            sys.exit(f"{name}: main+{addend:#x} holds {word(img, addend):08x}, not {expect:08x}")
    with tempfile.TemporaryDirectory() as work:
        code, relocs = assemble(Path(work))

    plan = {
        "title_id": TITLE_ID,
        "build_id": BUILD_ID,
        "module": "main",
        "format": 2,
        "layout": layout,
        "mailbox_size": MAILBOX_SIZE,
        "mailbox_epoch_offset": EPOCH_OFFSET,
        "patches": [{
            "offset": HOOK,
            "expected": struct.pack("<I", HOOK_WORD).hex(),
            "replacement": struct.pack("<I", 0x14000000).hex(),  # b <code+0>
            "relocations": [{"offset": 0, "kind": "aarch64_branch26", "target": "code", "addend": 0}],
        }],
        "guest_code": {"bytes": code.hex(), "relocations": relocs},
    }
    text, out = json.dumps(plan, indent=1) + "\n", OUT / BUILD_ID / "load-plan.json"
    if a.check:
        same = out.exists() and out.read_text(encoding="utf-8") == text
        print("the plan is up to date" if same else "the plan is not up to date")
        return 0 if same else 1
    out.parent.mkdir(parents=True, exist_ok=True)
    out.write_text(text, encoding="utf-8", newline="\n")
    print(f"wrote {out.relative_to(REPO).as_posix()}: {len(code)} bytes of code, {len(relocs)} relocations")
    return 0


if __name__ == "__main__":
    sys.exit(main())
