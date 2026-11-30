#!/usr/bin/env python3
# SPDX-FileCopyrightText: Copyright 2026 Fab
# SPDX-License-Identifier: GPL-3.0-or-later
"""Assemble native/modules/mlb_hook.s and write the package's load plan for build 1.0.1.

    gen_load_plan.py [--output packages/MarioAndLuigiBrothership/dualscreen/loadplan/<BUILD>.json] [--check]

The hook takes the place of the drift system's Update where its Tick and its exec thunk call it, UObject::ProcessEvent's
first instruction jumps to mlb_event (which runs it, then the rest of ProcessEvent), and the damage formula's guard rate
comes back through mlb_guard (Hard Mode); the guest code's references to main_<offset> and mailbox become the runtime's main
and mailbox relocations.
"""

import argparse
import json
import os
import struct
import subprocess
import sys
import tempfile
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
LLVM = Path(os.environ.get("NDK", Path.home() / "toolchains/android-ndk-r28c")) / "toolchains/llvm/prebuilt/linux-x86_64/bin"
TITLE_ID = "01006D0017F7A000"
BUILD_ID = "BF0607AC795B593A3F685934C249147C00000000000000000000000000000000"
# main's segments (location, size) and BSS size, from the 1.0.1 NSO header
SEGMENTS = [(0x0, 0x4095D10), (0x4096000, 0x1A6CED0), (0x5B03000, 0x9A6E10)]
BSS_SIZE = 0x11E91F0
MAILBOX_SIZE = 0x2000
# the calls of the drift system's Update (main+0x890284): its Tick's tail call and its exec thunk's bl
CALL_SITES = [(0x890278, "03000014", "00000014"), (0x987744, "d022fc97", "00000094")]
# UObject::ProcessEvent's first instruction (stp x29, x30, [sp, #-0x40]!), a branch to mlb_event
EVENT_SITE = (0xD884E8, "fd7bbca9", "00000014")
# the target's GetEmergencyGuardDamageRate thunk, called only by the damage formula: its load of the rate
# (ldr s0, [x29, #0x18]), a branch to mlb_guard
GUARD_SITE = (0x34FD90C, "a01b40bd", "00000014")
KINDS = {275: "aarch64_adrp", 277: "aarch64_add_lo12", 282: "aarch64_branch26", 283: "aarch64_branch26"}


def guest_code(source: Path) -> tuple[bytes, list[dict], dict]:
    with tempfile.TemporaryDirectory() as tmp:
        obj = Path(tmp) / "hook.o"
        subprocess.run([str(LLVM / "clang"), "--target=aarch64-none-elf", "-c", str(source), "-o", str(obj)], check=True)
        elf = obj.read_bytes()
    shoff, = struct.unpack_from("<Q", elf, 0x28)
    shentsize, shnum, shstrndx = struct.unpack_from("<HHH", elf, 0x3A)
    sections = [struct.unpack_from("<IIQQQQIIQQ", elf, shoff + i * shentsize) for i in range(shnum)]
    names = sections[shstrndx]

    def name(section_name_offset, strtab):
        start = strtab[4] + section_name_offset
        return elf[start:elf.index(b"\0", start)].decode()

    by_name = {name(s[0], names): (i, s) for i, s in enumerate(sections)}
    _, text = by_name[".text"]
    code = elf[text[4]:text[4] + text[5]]
    # the entry points' places in the code
    _, symtab = by_name[".symtab"]
    strtab = sections[symtab[6]]
    entries = {}
    for at in range(symtab[4], symtab[4] + symtab[5], 24):
        sym_name, _, _, _, value, _ = struct.unpack_from("<IBBHQQ", elf, at)
        if sym_name and name(sym_name, strtab) in ("mlb_hook", "mlb_event", "mlb_guard"):
            entries[name(sym_name, strtab)] = value
    relocations = []
    if ".rela.text" in by_name:
        _, rela = by_name[".rela.text"]
        symtab = sections[rela[6]]
        strtab = sections[symtab[6]]
        for at in range(rela[4], rela[4] + rela[5], 24):
            offset, info, addend = struct.unpack_from("<QQq", elf, at)
            sym_name, = struct.unpack_from("<I", elf, symtab[4] + (info >> 32) * 24)
            symbol, kind = name(sym_name, strtab), info & 0xFFFFFFFF
            if kind not in KINDS:
                sys.exit(f"unsupported relocation {kind} for {symbol}")
            if symbol == "mailbox":
                target, base = "mailbox", 0
            elif symbol.startswith("main_"):
                target, base = "main", int(symbol[5:], 16)
            else:
                sys.exit(f"unknown symbol {symbol}")
            relocations.append({"offset": offset, "kind": KINDS[kind], "target": target, "addend": base + addend})
    return code, relocations, entries


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--output", type=Path, default=ROOT / "packages/MarioAndLuigiBrothership/dualscreen/loadplan" / f"{BUILD_ID}.json")
    parser.add_argument("--check", action="store_true", help="compare with the committed load plan (or --output) instead of writing it")
    args = parser.parse_args()
    if args.check and not (LLVM / "clang").is_file():
        print(f"skipped: no NDK clang at {LLVM} (set NDK=<ndk root>)")
        return 77
    code, relocations, entries = guest_code(ROOT / "native/modules/mlb_hook.s")
    if entries.get("mlb_hook") != 0 or "mlb_event" not in entries or "mlb_guard" not in entries:
        sys.exit(f"unexpected entry points {entries}")
    branch = lambda at, expected, replacement, entry: {"offset": at, "expected": expected, "replacement": replacement,
                                                       "relocations": [{"offset": 0, "kind": "aarch64_branch26", "target": "code", "addend": entry}]}
    plan = {
        "format": 2,
        "module": "main",
        "title_id": TITLE_ID,
        "build_id": BUILD_ID,
        "layout": {"segments": [{"location": loc, "size": size} for loc, size in SEGMENTS], "bss_size": BSS_SIZE},
        "mailbox_size": MAILBOX_SIZE,
        "patches": [branch(at, expected, replacement, 0) for at, expected, replacement in CALL_SITES] +
                   [branch(*EVENT_SITE, entries["mlb_event"]), branch(*GUARD_SITE, entries["mlb_guard"])],
        "guest_code": {"bytes": code.hex(), "relocations": relocations},
    }
    text = json.dumps(plan, indent=1) + "\n"
    if args.check:
        if not args.output.is_file() or args.output.read_bytes() != text.encode("utf-8"):
            sys.exit(f"out of date (run tools/mlb/gen_load_plan.py): {args.output}")
        print(f"{args.output.name} is up to date")
        return 0
    args.output.parent.mkdir(parents=True, exist_ok=True)
    args.output.write_text(text, encoding="utf-8")
    print(f"{args.output}: {len(code)} bytes of guest code, {len(relocations)} relocations")
    return 0


if __name__ == "__main__":
    sys.exit(main())
