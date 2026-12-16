#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
"""Assemble Tears of the Kingdom guest helper load plans (1.2.0 and 1.4.3).

Compiles `native/helper/totk/totk-hook.S` (v1.2.0, build 6F32C68DD3BC7D77...)
and `native/helper/totk/totk-hook-143.S` (v1.4.3, build 277178B7DBA1B6D4...)
using an AArch64 assembler (`clang --target=aarch64-none-elf -c`), parses `.text`
and `.rela.text`, and writes `dualscreen/load-plans/<BUILD64>.json`.

Usage:
  python tools/totk-purahpad/gen_load_plans.py [--clang /path/to/clang] [--check]
"""

import argparse
import json
import os
import pathlib
import shutil
import struct
import subprocess
import sys
import tempfile

ROOT = pathlib.Path(__file__).resolve().parent.parent.parent
HELPER_DIR = ROOT / "native" / "helper" / "totk"
PLANS_DIR = ROOT / "packages" / "TearsOfTheKingdomPurahPad" / "dualscreen" / "load-plans"

R_AARCH64_ADR_PREL_PG_HI21 = 275
R_AARCH64_ADD_ABS_LO12_NC = 277

PROFILES = [
    {
        "version": "1.2.0",
        "build_id": "6F32C68DD3BC7D77AA714B80E92A096A737CDA77000000000000000000000000",
        "source": HELPER_DIR / "totk-hook.S",
        "segments": [
            {"location": 0, "size": 45132352},
            {"location": 45133824, "size": 23656420},
            {"location": 68792320, "size": 5006208},
        ],
        "bss_size": 765056,
        "patch_offset": 12781344,  # 0xc30720 (tail ret of main-loop tick)
    },
    {
        "version": "1.4.3",
        "build_id": "277178B7DBA1B6D4949A84778D4ABC58B31B34F5000000000000000000000000",
        "source": HELPER_DIR / "totk-hook-143.S",
        "segments": [
            {"location": 0, "size": 45849600},
            {"location": 45850624, "size": 10150996},
            {"location": 56004608, "size": 4967776},
        ],
        "bss_size": 758432,
        "patch_offset": 5769940,  # 0x580ad4 (tail ret of main-loop tick)
    },
]


def find_clang(explicit: str | None) -> str:
    if explicit:
        return explicit
    for cand in ("clang", "clang.exe"):
        found = shutil.which(cand)
        if found:
            return found
    sdk = os.environ.get("ANDROID_SDK_ROOT") or os.environ.get("ANDROID_HOME")
    if not sdk and os.name == "nt":
        sdk = str(pathlib.Path.home() / "AppData" / "Local" / "Android" / "Sdk")
    if sdk:
        ndk_root = pathlib.Path(sdk) / "ndk"
        if ndk_root.is_dir():
            for ndk in sorted(ndk_root.iterdir(), reverse=True):
                for plat in ("windows-x86_64", "linux-x86_64", "darwin-x86_64"):
                    c = ndk / "toolchains" / "llvm" / "prebuilt" / plat / "bin" / ("clang.exe" if os.name == "nt" else "clang")
                    if c.is_file():
                        return str(c)
    raise SystemExit("No clang binary found; pass --clang /path/to/clang")


def assemble_elf(clang: str, src: pathlib.Path) -> tuple[bytes, list[dict]]:
    with tempfile.NamedTemporaryFile(suffix=".o", delete=False) as tf:
        obj = pathlib.Path(tf.name)
    try:
        subprocess.run([clang, "--target=aarch64-none-elf", "-c", str(src), "-o", str(obj)], check=True)
        raw = obj.read_bytes()
    finally:
        obj.unlink(missing_ok=True)

    shoff, _, ehsz, phentsz, phnum, shentsz, shnum, shstrndx = struct.unpack_from("<QI6H", raw, 0x28)
    secs = [struct.unpack_from("<IIQQQQIIQQ", raw, shoff + i * shentsz) for i in range(shnum)]
    shstr = raw[secs[shstrndx][4] : secs[shstrndx][4] + secs[shstrndx][5]]
    by_name = {shstr[s[0] : shstr.index(0, s[0])].decode(): s for s in secs}

    text = raw[by_name[".text"][4] : by_name[".text"][4] + by_name[".text"][5]]
    symtab_sec = by_name[".symtab"]
    strtab_sec = by_name[".strtab"]
    syms = raw[symtab_sec[4] : symtab_sec[4] + symtab_sec[5]]
    strs = raw[strtab_sec[4] : strtab_sec[4] + strtab_sec[5]]

    relocs = []
    rela_sec = by_name[".rela.text"]
    rela = raw[rela_sec[4] : rela_sec[4] + rela_sec[5]]
    for off in range(0, len(rela), 24):
        r_offset, r_info, r_addend = struct.unpack_from("<QQq", rela, off)
        sym_idx = r_info >> 32
        r_type = r_info & 0xFFFFFFFF
        st_name = struct.unpack_from("<I", syms, sym_idx * 24)[0]
        sym_name = strs[st_name : strs.index(0, st_name)].decode()
        if sym_name == "totk_mailbox":
            target, addend = "mailbox", r_addend
        elif sym_name.startswith("totk_main_0x"):
            target, addend = "main", int(sym_name[12:], 16) + r_addend
        else:
            raise ValueError(f"Unsupported relocation symbol in {src.name}: {sym_name}")
        if r_type == R_AARCH64_ADR_PREL_PG_HI21:
            kind = "aarch64_adrp"
        elif r_type == R_AARCH64_ADD_ABS_LO12_NC:
            kind = "aarch64_add_lo12"
        else:
            raise ValueError(f"Unsupported relocation type {r_type} at offset {r_offset}")
        relocs.append({"offset": r_offset, "target": target, "kind": kind, "addend": addend})

    return text, relocs


def build_plan(clang: str, prof: dict) -> dict:
    text, relocs = assemble_elf(clang, prof["source"])
    return {
        "format": 2,
        "title_id": "0100F2C0115B6000",
        "module": "main",
        "build_id": prof["build_id"],
        "layout": {
            "segments": prof["segments"],
            "bss_size": prof["bss_size"],
        },
        "mailbox_size": 4096,
        "mailbox_epoch_offset": 8,
        "guest_code": {
            "bytes": text.hex(),
            "relocations": relocs,
        },
        "patches": [
            {
                "offset": prof["patch_offset"],
                "expected": "c0035fd6",
                "replacement": "00000014",
                "relocations": [
                    {
                        "offset": 0,
                        "target": "code",
                        "kind": "aarch64_branch26",
                        "addend": 0,
                    }
                ],
            }
        ],
    }


def main() -> int:
    ap = argparse.ArgumentParser(description=__doc__)
    ap.add_argument("--clang", help="Path to clang with AArch64 target support")
    ap.add_argument("--check", action="store_true", help="Verify committed load plans match assembled sources")
    args = ap.parse_args()

    clang = find_clang(args.clang)
    PLANS_DIR.mkdir(parents=True, exist_ok=True)
    for prof in PROFILES:
        plan = build_plan(clang, prof)
        out_path = PLANS_DIR / f"{prof['build_id']}.json"
        rendered = json.dumps(plan, indent=2) + "\n"
        if args.check:
            existing = json.loads(out_path.read_text(encoding="utf-8"))
            if existing != plan:
                sys.stderr.write(f"MISMATCH for v{prof['version']} ({out_path.name})\n")
                return 1
            print(f"OK v{prof['version']}: {out_path.name} ({len(plan['guest_code']['bytes']) // 2} bytes, {len(plan['guest_code']['relocations'])} relocs)")
        else:
            out_path.write_text(rendered, encoding="utf-8")
            print(f"Wrote v{prof['version']}: {out_path.name} ({len(plan['guest_code']['bytes']) // 2} bytes)")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
