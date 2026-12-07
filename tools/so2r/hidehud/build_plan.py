#!/usr/bin/env python3
# SPDX-FileCopyrightText: Copyright 2026 jadesigns.
# SPDX-License-Identifier: GPL-3.0-or-later
"""Build the HideHUD load plan (Eden's per-build code patch, format 2) for SO2R.

    python3 tools/so2r/hidehud/build_plan.py [out.json] [--region us|hk]

Needs clang + ld.lld + llvm-objcopy + llvm-nm. The hook's "expected" bytes are the game's own first instruction of
CriMonoBehaviourManager.Update: Eden refuses the patch unless they match. The helper (stub.S) is placed by Eden
after main ("guest_code"); its calls and its way back are branch26 relocations against main.
"""
import argparse
import json
import os
import subprocess
import sys
import tempfile

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.normpath(os.path.join(HERE, "..", "..", ".."))

REGIONS = {
    "us": {
        "title": "010065301A2E0000",
        "build": "D214BA64D902AEDA4197B57DEBABD01B" + "0" * 32,
        "package": "StarOceanTheSecondStoryR",
        "layout": {"segments": [{"location": 0x0, "size": 0x2C2B458},
                                {"location": 0x2C2C000, "size": 0x13CD03C},
                                {"location": 0x3FFA000, "size": 0x99AE38}],
                   "bss_size": 0x13151C8},
        "hook": (0x1A843E0, "ff4301d1"),
        "transform": 0x24FCC50,
        "get_scale": 0x2508C70,
        "set_scale": 0x2508D40,
    },
    "hk": {
        "title": "0100C5601A2E2000",
        "build": "E133BB0DDC051598EC5DC7D0B36755A7" + "0" * 32,
        "package": "StarOceanTheSecondStoryRHK",
        "layout": {"segments": [{"location": 0x0, "size": 0x2C2B3A8},
                                {"location": 0x2C2C000, "size": 0x13CD07C},
                                {"location": 0x3FFA000, "size": 0x99AE38}],
                   "bss_size": 0x13151C8},
        "hook": (0x28740A0, "ff4301d1"),
        "transform": 0x209D600,
        "get_scale": 0x20A9620,
        "set_scale": 0x20A96F0,
    },
}

MAILBOX = 0x1000


def assemble():
    with tempfile.TemporaryDirectory() as d:
        o, elf, b = (os.path.join(d, n) for n in ("s.o", "s.elf", "s.bin"))
        subprocess.check_call(["clang", "--target=aarch64-none-elf", "-c", os.path.join(HERE, "stub.S"), "-o", o])
        subprocess.check_call(["ld.lld", "-Ttext=0", "--image-base=0", "-e", "_start", o, "-o", elf])
        subprocess.check_call(["llvm-objcopy", "-O", "binary", "--only-section=.text", elf, b])
        syms = subprocess.check_output(["llvm-nm", elf], text=True)
        at = {l.split()[2]: int(l.split()[0], 16) for l in syms.splitlines() if len(l.split()) == 3}
        return open(b, "rb").read(), at


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("out", nargs="?")
    ap.add_argument("--region", choices=sorted(REGIONS), default="us")
    a = ap.parse_args()
    reg = REGIONS[a.region]
    hook, hook_bytes = reg["hook"]

    code, at = assemble()
    assert len(code) % 4 == 0 and len(code) < 4096
    for k in ("call_transform", "call_getscale", "call_setscale", "back"):
        w = int.from_bytes(code[at[k]:at[k] + 4], "little")
        assert w & 0x7C000000 == 0x14000000, k
    rel = [{"offset": at["mb_adrp"], "kind": "aarch64_adrp", "target": "mailbox", "addend": 0},
           {"offset": at["mb_add"], "kind": "aarch64_add_lo12", "target": "mailbox", "addend": 0},
           {"offset": at["call_transform"], "kind": "aarch64_branch26", "target": "main", "addend": reg["transform"]},
           {"offset": at["call_getscale"], "kind": "aarch64_branch26", "target": "main", "addend": reg["get_scale"]},
           {"offset": at["call_setscale"], "kind": "aarch64_branch26", "target": "main", "addend": reg["set_scale"]},
           {"offset": at["back"], "kind": "aarch64_branch26", "target": "main", "addend": hook + 4}]
    plan = {
        "format": 2, "module": "main", "title_id": reg["title"], "build_id": reg["build"],
        "layout": reg["layout"], "mailbox_size": MAILBOX,
        "patches": [{"offset": hook, "expected": hook_bytes, "replacement": "00000014",
                     "relocations": [{"offset": 0, "kind": "aarch64_branch26", "target": "code", "addend": 0}]}],
        "payloads": [],
        "guest_code": {"bytes": code.hex(), "relocations": rel},
    }
    out = a.out or os.path.join(ROOT, "packages", reg["package"], "dualscreen", "plans", reg["build"] + ".json")
    os.makedirs(os.path.dirname(out), exist_ok=True)
    with open(out, "w") as f:
        json.dump(plan, f, indent=1)
    print(f"helper {len(code)} bytes, hook main+{hook:X} -> {out}")


if __name__ == "__main__":
    main()
