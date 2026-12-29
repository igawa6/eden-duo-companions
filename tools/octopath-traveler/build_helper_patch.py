#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
"""Builds the OCTOPATH TRAVELER guest helper (native/helper/ot1_guest_helper.S) as the package's `patches`.

Offline: assembles and links the helper with the NDK's clang and lld for the place it runs at, and writes
packages/OctopathTraveler/dualscreen/<BUILD16>.json.

    ANDROID_NDK=<ndk> python3 tools/octopath-traveler/build_helper_patch.py --nso <exefs/main> --main-bin <flat image of main>

--nso is the game's own exefs `main` (NSO0: build id and segment layout). --main-bin is a flat image of the same main (file
offset == offset from main's base): every word the helper depends on is checked against it, and that the code and the mailbox
stand where nothing of main is used. Neither file is part of this repository; the patches hold the helper's own code only.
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
SRC = REPO / "native/helper/ot1_guest_helper.S"
BUILD_ID = "67DACC049CEEE8585B1583336C565B4300000000000000000000000000000000"
OUT = REPO / f"packages/OctopathTraveler/dualscreen/{BUILD_ID[:16]}.json"

HOOK = 0x16B650C                    # UGameEngine::Tick
UNUSED, UNUSED_END = 0x1437C88, 0x143A230  # a function nothing calls or names; the helper stands over its end
ENTRY = UNUSED_END - 4              # its `ret`, and the way into the helper: a hook without the helper only skips a tick
BOX, BOX_SIZE = 0x48227C0, 0x800    # between the end of main's data and its bss
OBJECTS = 0x49A5880                 # the engine's object array
RET = 0xD65F03C0
# The words main holds: what the hook replaces and the one behind it, the helper's first place, UObject::ProcessEvent
KNOWN = {HOOK: 0xD102C3FF, HOOK + 4: 0xFD0023E8, UNUSED - 4: RET, UNUSED: 0x6DB63BEF, ENTRY: RET, 0x44E280: 0xA9BB67FA}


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


def assemble(work: Path) -> tuple[int, list[int]]:
    """Where the helper starts, so that its last word is at ENTRY, and its words."""
    b, obj, elf, raw = ndk_bin(), work / "helper.o", work / "helper.elf", work / "helper.bin"
    subprocess.run([str(b / "clang"), "--target=aarch64-none-elf", "-c", str(SRC), "-o", str(obj)], check=True)
    subprocess.run([str(b / "llvm-objcopy"), "-O", "binary", "--only-section=.text", str(obj), str(raw)], check=True)
    at = UNUSED_END - raw.stat().st_size
    subprocess.run([str(b / "ld.lld"), "-e", "ot1_guest_helper_entry", f"-Ttext={at:#x}", f"--defsym=ot1_mailbox_base={BOX:#x}",
                    f"--defsym=ot1_objects={OBJECTS:#x}", f"--defsym=ot1_resume={HOOK + 4:#x}", str(obj), "-o", str(elf)], check=True)
    if struct.unpack_from("<Q", elf.read_bytes(), 0x18)[0] != ENTRY:
        sys.exit("the helper's entry is not its last word")
    subprocess.run([str(b / "llvm-objcopy"), "-O", "binary", "--only-section=.text", str(elf), str(raw)], check=True)
    listing = subprocess.run([str(b / "llvm-objdump"), "-d", str(obj)], check=True, capture_output=True, text=True).stdout
    if re.search(r"\b[xw]18\b", listing):
        sys.exit("the helper names x18 (Android's shadow call stack)")
    code = raw.read_bytes()
    return at, list(struct.unpack(f"<{len(code) // 4}I", code))


def named(img: bytes, layout: dict, lo: int, hi: int) -> list[str]:
    """What of main goes to or names [lo, hi) from outside: branches, pc-relative addresses, addresses stored in its data."""
    out, text = [], layout["segments"][0]["size"]
    words = struct.unpack_from(f"<{text // 4}I", img, 0)

    def sx(v: int, bits: int) -> int:
        return v - (1 << bits) if v >> (bits - 1) else v
    for i, w in enumerate(words):
        pc = 4 * i
        if w & 0x7C000000 == 0x14000000: to = pc + 4 * sx(w & 0x3FFFFFF, 26)
        elif w & 0xFF000010 == 0x54000000 or w & 0x7E000000 == 0x34000000: to = pc + 4 * sx(w >> 5 & 0x7FFFF, 19)
        elif w & 0x7E000000 == 0x36000000: to = pc + 4 * sx(w >> 5 & 0x3FFF, 14)
        elif w & 0x9F000000 == 0x10000000: to = pc + sx((w >> 5 & 0x7FFFF) << 2 | w >> 29 & 3, 21)
        elif w & 0x9F000000 == 0x90000000:  # adrp: with what the next instructions add to that register
            page = (pc & ~0xFFF) + sx((w >> 5 & 0x7FFFF) << 2 | w >> 29 & 3, 21) * 4096
            if page + 0xFFF < lo or page >= hi: continue
            to = -1
            for n in words[i + 1:i + 65]:
                if n >> 5 & 31 != w & 31: continue
                if n & 0xFFC00000 == 0x91000000: to = page + (n >> 10 & 0xFFF)
                elif n & 0x3B000000 == 0x39000000: to = page + ((n >> 10 & 0xFFF) << ((n >> 30) + (4 if n >> 26 & 1 and n >> 23 & 1 else 0)))
                else: continue
                if lo <= to < hi: break
        else: continue
        if lo <= to < hi and not lo <= pc < hi: out.append(f"code at main+{pc:#x}")
    start = layout["segments"][1]["location"]
    for i, v in enumerate(struct.unpack_from(f"<{(len(img) - start) // 8}Q", img, start)):
        if lo <= v < hi: out.append(f"data at main+{start + 8 * i:#x}")
    return out


def main() -> int:
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--nso", type=Path, required=True)
    ap.add_argument("--main-bin", type=Path, required=True)
    ap.add_argument("--check", action="store_true", help="only compare with the file in the package")
    a = ap.parse_args()

    with a.nso.open("rb") as f:
        layout, build = nso_layout(f.read(0x100))
    if build != BUILD_ID:
        sys.exit(f"main's build id is {build}, the helper is for {BUILD_ID}")
    img = a.main_bin.read_bytes()
    for addr, expect in KNOWN.items():
        if word(img, addr) != expect:
            sys.exit(f"main+{addr:#x} holds {word(img, addr):08x}, not {expect:08x}")
    data = layout["segments"][2]
    mod = word(img, 4)
    bss = mod + word(img, mod + 8)  # (MOD0: where the bss starts)
    if not data["location"] + data["size"] <= BOX <= BOX + BOX_SIZE <= bss:
        sys.exit("the mailbox is not between main's data and its bss")
    for lo, hi in ((UNUSED, UNUSED_END), (BOX, BOX + BOX_SIZE)):
        if found := named(img, layout, lo, hi):
            sys.exit(f"main+{lo:#x}..{hi:#x} is used: {', '.join(found[:4])}")
    with tempfile.TemporaryDirectory() as work:
        at, code = assemble(Path(work))
    if at < UNUSED or at + 4 * len(code) != UNUSED_END:
        sys.exit("the helper is too long for its place")
    hook = 0x14000000 | (ENTRY - HOOK) // 4 & 0x3FFFFFF

    def patch(at: int, words: list[int], why: str) -> str:
        rows = [", ".join(f'"{w:08X}"' for w in words[i:i + 12]) for i in range(0, len(words), 12)]
        return f'  {{"at": "main+0x{at:X}", "why": "{why}", "write": [\n    ' + ",\n    ".join(rows) + "]}"
    text = ('{\n "_source": "tools/octopath-traveler/build_helper_patch.py from native/helper/ot1_guest_helper.S",\n "patches": [\n'
            + patch(at, code, "the companion's helper, over the end of a function the game does not use") + ",\n"
            + patch(HOOK, [hook], "the engine's tick goes by the helper") + "\n ]\n}\n")
    json.loads(text)
    if a.check:
        same = OUT.exists() and OUT.read_text(encoding="utf-8") == text
        print("the patches are up to date" if same else "the patches are not up to date")
        return 0 if same else 1
    OUT.write_text(text, encoding="utf-8", newline="\n")
    print(f"wrote {OUT.relative_to(REPO).as_posix()}: {len(code)} instructions, hook {hook:08X}")
    return 0


if __name__ == "__main__":
    sys.exit(main())
