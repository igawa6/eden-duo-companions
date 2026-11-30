#!/usr/bin/env python3
# SPDX-FileCopyrightText: Copyright 2026 Eden DSMod fork
# SPDX-License-Identifier: GPL-3.0-or-later
"""Build the format-2 load plan for the FINAL FANTASY VI (Pixel Remaster) guest helper.

Compiles native/helper/ff6_guest_helper.S (clang, aarch64-none-elf), takes its .text bytes and
relocations, resolves every external symbol to (target, addend) and writes
packages/FinalFantasyVI/dualscreen/guest/<build id>/load-plan.json (format 2, the schema
mod_load_plan.cpp parses; same technique as tools/monster-sanctuary/build_helper_plan.py).

The player's own executable is read, never shipped: pass the merged exefs `main` NSO of update
v458752 with --nso or FF6_NSO. Its header gives the layout; its LZ4 text segment is decompressed
here to check the hook's expected bytes and every called function's RVA against the expected
first instruction words below. Needs the `lz4` Python package.

    FF6_NSO=/path/to/exefs/main python3 tools/ff6/build_helper_plan.py

Tools: clang, llvm-objcopy, llvm-readelf, llvm-nm from PATH, or from the directory in LLVM_BIN
(the Android NDK's toolchains/llvm/prebuilt/<host>/bin has all of them).
"""
from __future__ import annotations

import argparse
import json
import os
import re
import shutil
import struct
import subprocess
import sys
import tempfile
from pathlib import Path

import lz4.block

ROOT = Path(__file__).resolve().parents[2]
SRC = ROOT / 'native/helper/ff6_guest_helper.S'
TITLE_ID = '0100AA001415E000'
BUILD_ID = 'E77331AA7883B5886F853491D38D61EF' + '0' * 32
OUT = ROOT / 'packages/FinalFantasyVI/dualscreen/guest' / BUILD_ID / 'load-plan.json'

HOOK = 0x1B14E90                         # MainGame.LateUpdate
HOOK_BYTES = bytes.fromhex('fd7bbca9')   # stp x29, x30, [sp, #-0x40]!
MAILBOX_SIZE = 4096
EPOCH_OFFSET = 4092

# symbol -> (target, addend). "main" addends are RVAs (main-relative).
SYMBOLS = {
    'ff6_mailbox_base': ('mailbox', 0),
    'ff6_resume': ('main', HOOK + 4),
    # TypeInfo slot of BattleUIManager (SingletonMonoBehaviour<BattleUIManager>; script.json)
    'ff6_slot_battle_ui': ('main', 0x44DEE38),
    'ff6_component_get_transform': ('main', 0x276D810),      # UnityEngine.Component.get_transform
    'ff6_transform_get_local_scale': ('main', 0x26D61B0),    # UnityEngine.Transform.get_localScale
    'ff6_transform_set_local_scale': ('main', 0x26D6260),    # UnityEngine.Transform.set_localScale
}
# Called functions must still begin with a frame-opening instruction (stp/str/sub sp): a cheap
# check that the RVA still lands on a function entry of this build.
PROLOGUE_MASKS = [(0xFFC003E0, 0xA98003E0), (0xFFC003E0, 0x298003E0), (0xFFE003E0, 0xF81E03E0),
                  (0xFF0003FF, 0xD10003FF), (0xFFE00FE0, 0xFC000FE0),
                  (0xFFC003FF, 0xF9400000)]

RELOC_KINDS = {
    'R_AARCH64_CALL26': 'aarch64_branch26',
    'R_AARCH64_JUMP26': 'aarch64_branch26',
    'R_AARCH64_ADR_PREL_PG_HI21': 'aarch64_adrp',
    'R_AARCH64_ADD_ABS_LO12_NC': 'aarch64_add_lo12',
    'R_AARCH64_LDST64_ABS_LO12_NC': 'aarch64_ldr64_lo12',
    'R_AARCH64_LDST32_ABS_LO12_NC': 'aarch64_ldr32_lo12',
}


def nso_text(nso: bytes):
    if nso[:4] != b'NSO0':
        sys.exit('not an NSO0 file')
    flags = struct.unpack_from('<I', nso, 0xC)[0]
    seg = [struct.unpack_from('<4I', nso, 0x10 + i * 0x10) for i in range(3)]
    bss = seg[2][3]
    csize = struct.unpack_from('<3I', nso, 0x60)
    build_id = nso[0x40:0x60].hex().upper()
    off, mem, size, _ = seg[0]
    raw = nso[off:off + csize[0]]
    text = lz4.block.decompress(raw, uncompressed_size=size) if flags & 1 else raw
    layout = {'segments': [{'location': s[1], 'size': s[2]} for s in seg], 'bss_size': bss}
    return text, layout, build_id


def tool(name: str) -> str:
    base = os.environ.get('LLVM_BIN')
    if base:
        for cand in (Path(base) / name, Path(base) / (name + '.exe')):
            if cand.exists():
                return str(cand)
    found = shutil.which(name)
    if not found:
        sys.exit(f'{name} not found (put it on PATH or set LLVM_BIN)')
    return found


def main() -> int:
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument('--nso', default=os.environ.get('FF6_NSO'))
    ap.add_argument('--out', type=Path, default=OUT)
    a = ap.parse_args()
    if not a.nso:
        ap.error('pass --nso or set FF6_NSO')
    text, layout, build_id = nso_text(Path(a.nso).read_bytes())
    if build_id != BUILD_ID:
        sys.exit(f'NSO build id {build_id} is not {BUILD_ID}')
    if text[HOOK:HOOK + 4] != HOOK_BYTES:
        sys.exit(f'hook bytes @ {HOOK:#x} {text[HOOK:HOOK+4].hex()} != {HOOK_BYTES.hex()}')
    for name, (target, addend) in SYMBOLS.items():
        if target != 'main' or name.startswith('ff6_slot') or name == 'ff6_resume':
            continue
        word = struct.unpack_from('<I', text, addend)[0]
        if not any(word & m == v & m for m, v in PROLOGUE_MASKS):
            sys.exit(f'{name} @ {addend:#x}: {word:08x} is not a function prologue')
    with tempfile.TemporaryDirectory() as td:
        obj, binf = Path(td) / 'h.o', Path(td) / 'h.bin'
        subprocess.run([tool('clang'), '--target=aarch64-none-elf', '-c', str(SRC), '-o', str(obj)], check=True)
        subprocess.run([tool('llvm-objcopy'), '-O', 'binary', '--only-section=.text', str(obj), str(binf)], check=True)
        code = binf.read_bytes()
        rel = subprocess.run([tool('llvm-readelf'), '-r', str(obj)], check=True, capture_output=True, text=True).stdout
        nm = subprocess.run([tool('llvm-nm'), str(obj)], check=True, capture_output=True, text=True).stdout
    entries = {m.group(2): int(m.group(1), 16)
               for m in re.finditer(r'^([0-9a-f]+) T (ff6_guest_helper_\w+)$', nm, re.M)}
    if entries.get('ff6_guest_helper_entry') != 0:
        sys.exit(f'entry symbols: {entries}')
    pat = re.compile(r'([0-9a-f]+)\s+[0-9a-f]+\s+(R_AARCH64_\S+)\s+[0-9a-f]+\s+(\S+)\s+([+-])\s+([0-9a-f]+)')
    relocs = []
    for line in rel.splitlines():
        m = pat.fullmatch(line.strip())
        if not m:
            if re.match(r'\s*[0-9a-f]{8,}\s', line):
                sys.exit(f'unparsed relocation: {line}')
            continue
        off, kind, sym, sign, add = m.groups()
        if kind not in RELOC_KINDS:
            sys.exit(f'unhandled relocation {kind}')
        if sym not in SYMBOLS:
            sys.exit(f'undeclared symbol {sym}')
        extra = int(add, 16) * (1 if sign == '+' else -1)
        target, base = SYMBOLS[sym]
        relocs.append(dict(offset=int(off, 16), kind=RELOC_KINDS[kind], target=target, addend=base + extra))
    used = {r['addend'] for r in relocs}
    missing = [s for s, (t, ad) in SYMBOLS.items() if t == 'main' and ad not in used]
    if missing:
        sys.exit(f'declared but unused: {missing}')
    plan = {
        'title_id': TITLE_ID,
        'build_id': BUILD_ID,
        'module': 'main',
        'format': 2,
        'layout': layout,
        'mailbox_size': MAILBOX_SIZE,
        'mailbox_epoch_offset': EPOCH_OFFSET,
        'patches': [{
            'offset': HOOK,
            'expected': HOOK_BYTES.hex(),
            'replacement': struct.pack('<I', 0x14000000).hex(),
            'relocations': [{'offset': 0, 'kind': 'aarch64_branch26', 'target': 'code',
                             'addend': entries['ff6_guest_helper_entry']}],
        }],
        'guest_code': {'bytes': code.hex(), 'relocations': relocs},
    }
    a.out.parent.mkdir(parents=True, exist_ok=True)
    a.out.write_text(json.dumps(plan, indent=1) + '\n')
    print(json.dumps({'plan': str(a.out.relative_to(ROOT)), 'code_bytes': len(code), 'relocations': len(relocs)}))
    return 0


if __name__ == '__main__':
    sys.exit(main())
