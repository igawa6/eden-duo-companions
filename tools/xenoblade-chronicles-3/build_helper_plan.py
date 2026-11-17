#!/usr/bin/env python3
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
}

# Entry bytes of every main function the helper calls, so a different build fails loudly.
CALLEE_ENTRIES = {
    0xD3E3B0: "ffc300d1",  # sub sp, sp, #0x30 (autosave manager event handler)
    0x643C4C: "ff8301d1",  # sub sp, sp, #0x60 (quest activate / deactivate)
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
    assert build_id == BUILD_ID, f"NSO build id {build_id} is not Ver. 2.2.1's {BUILD_ID}"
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
