# SPDX-FileCopyrightText: Copyright 2026 SeverusQT
# SPDX-License-Identifier: GPL-3.0-or-later
"""Disassemble one function of a locally dumped Pixel Remaster main NSO.

Usage: python disasm.py <game 1-5> <hex rva> [max instructions]
Reads <FFPR_DUMPS>/ff<N>-update/main.nso or exefs/main, your own dump (the
text segment is decompressed with lz4 when the NSO stores it compressed).
Prints AArch64 instructions and labels calls with names from the
il2cpp/script.json beside it. Local reverse-engineering aid only: its output
is the game's code and must stay on your own machine.

FFPR_DUMPS is the folder that holds ff1-update ... ff5-update, the same one
tools/ffpr/make_extras.py takes. Needs capstone (pip install capstone), and
lz4 for a compressed NSO.
"""

import json
import os
import struct
import sys
from pathlib import Path

import capstone

if not os.environ.get("FFPR_DUMPS"):
    sys.exit("Set FFPR_DUMPS to the folder that holds your ff<N>-update dumps")
# WORK: the player's own dumps. PROFILES: the generated headers in this repository.
WORK = Path(os.environ["FFPR_DUMPS"])
PROFILES = Path(__file__).resolve().parents[3] / "native" / "modules" / "ffpr"

_names = {}


_text = {}


def text(game):
    if game not in _text:
        _text[game] = load_text(game)
    return _text[game]


def load_text(game):
    root = WORK / f"ff{game}-update"
    path = root / "main.nso"
    if not path.is_file():
        path = root / "exefs" / "main"
    raw = path.read_bytes()
    if raw[:4] != b"NSO0":
        raise ValueError("not an NSO")
    flags, = struct.unpack_from("<I", raw, 12)
    file_off, mem_off, size = struct.unpack_from("<III", raw, 0x10)
    if flags & 1:
        from lz4.block import decompress
        packed, = struct.unpack_from("<I", raw, 0x60)
        return decompress(raw[file_off:file_off + packed], uncompressed_size=size), mem_off
    return raw[file_off:file_off + size], mem_off


def names(game):
    if game not in _names:
        data = json.loads((WORK / f"ff{game}-update/il2cpp/script.json").read_bytes())
        table = {m["Address"]: m["Name"] for m in data["ScriptMethod"]}
        for key in ("ScriptMetadata", "ScriptMetadataMethod", "ScriptString"):
            for m in data.get(key, []):
                table.setdefault(m["Address"], m.get("Name") or m.get("Value", ""))
        _names[game] = table
    return _names[game]


def disasm(game, rva, limit=400):
    code, base = text(game)
    table = names(game)
    md = capstone.Cs(capstone.CS_ARCH_ARM64, capstone.CS_MODE_ARM)
    out = []
    pages = {}
    for count, ins in enumerate(md.disasm(code[rva - base:rva - base + limit * 4], rva)):
        note = ""
        ops = ins.op_str
        if ins.mnemonic in ("bl", "b") and ops.startswith("#"):
            note = table.get(int(ops[1:], 16), "")
        if ins.mnemonic == "adrp":
            reg, value = ops.split(", #")
            pages[reg] = int(value, 16)
        elif ins.mnemonic in ("ldr", "add") and "#" in ops:
            parts = ops.replace("[", "").replace("]", "").replace("!", "").split(", ")
            if len(parts) == 3 and parts[1] in pages and parts[2].startswith("#"):
                target = pages[parts[1]] + int(parts[2][1:], 16)
                note = table.get(target, f"@0x{target:x}")
        out.append(f"{ins.address:8x}  {ins.mnemonic:7s} {ops}" + (f"    ; {note}" if note else ""))
        if count and ins.mnemonic == "ret" and limit < 100000:
            pass
    return out


if __name__ == "__main__":
    game = int(sys.argv[1])
    rva = int(sys.argv[2], 16)
    limit = int(sys.argv[3]) if len(sys.argv) > 3 else 200
    print("\n".join(disasm(game, rva, limit)))
