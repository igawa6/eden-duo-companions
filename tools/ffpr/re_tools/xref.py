# SPDX-FileCopyrightText: Copyright 2026 SeverusQT
# SPDX-License-Identifier: GPL-3.0-or-later
"""List the functions that call a given function: python xref.py GAME HEXRVA [HEXRVA...]

FFPR_DUMPS as for disasm.py.
"""
import bisect, json, struct, sys
sys.dont_write_bytecode = True  # keep re_tools free of __pycache__
from disasm import WORK, text
game = int(sys.argv[1]); targets = {int(a, 16) for a in sys.argv[2:]}
code, base = text(game)
data = json.loads((WORK / f"ff{game}-update/il2cpp/script.json").read_bytes())
methods = sorted((m["Address"], m["Name"]) for m in data["ScriptMethod"])
starts = [a for a, _ in methods]
for off in range(0, len(code) - 3, 4):
    word, = struct.unpack_from("<I", code, off)
    if word >> 26 in (0x25, 0x05):          # bl / b
        delta = word & 0x3FFFFFF
        if delta & 0x2000000: delta -= 0x4000000
        at = base + off
        if at + delta * 4 in targets:
            i = bisect.bisect_right(starts, at) - 1
            print(hex(at), "->", hex(at + delta * 4), methods[i][1])
