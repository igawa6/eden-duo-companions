#!/usr/bin/env python3
# SPDX-FileCopyrightText: Copyright 2026 Fab
# SPDX-License-Identifier: GPL-3.0-or-later
"""Generate packages/KirbysReturnToDreamLandDeluxe/dualscreen/shader_changes.json. gen_shader_changes.py <romfs>

Peanuts Native translates a game's shaders before it runs, so the package lists what the module writes into them: per
shader the bits it sets, a mask per instruction word, and their value for each colour. Nothing of the game's code goes in.
Run it again when the presets or the patched words change. The romfs is the player's own dump; CXX names the compiler.
"""
import hashlib
import json
import os
import struct
import subprocess
import sys
import tempfile
from pathlib import Path

try:
    from compression import zstd
except ImportError:
    from backports import zstd

ROOT = Path(__file__).resolve().parents[2]
NATIVE = ROOT / "native" / "modules"
OUT = ROOT / "packages" / "KirbysReturnToDreamLandDeluxe" / "dualscreen" / "shader_changes.json"
# the models with KirbyColour::YyEyePrograms
YY = "gfx/Yy/"
YY_MODELS = [YY + p + ".bfres.cmp" for p in ("Common/Chara/Kirby/Base/Model", "SubGame/Setsuna/Chara/Kirby/Model",
                                             "SubGame/Setsuna/Chara/Kirby/ModelLight", "SubGame/Setsuna/Chara/Kirby/ModelLightOutline",
                                             "SubGame/Shuriken/Chara/Kirby/Model")]


def read_cmp(path):
    return zstd.decompress(path.read_bytes()[4:])


def module_writes(model):
    with tempfile.TemporaryDirectory() as work:
        exe, bfres = Path(work, "shader_changes"), Path(work, "model.bfres")
        bfres.write_bytes(model)
        sources = [Path(__file__).with_name("shader_changes.cpp"), NATIVE / "kirby_colour.cpp"]
        subprocess.run([os.environ.get("CXX", "c++"), "-std=c++20", "-O1", f"-I{NATIVE}", *sources, "-o", exe], check=True)
        out = subprocess.run([exe, bfres], capture_output=True, text=True, check=True)
    presets, eyes = [], []
    for f in (line.split() for line in out.stdout.splitlines()):
        if f[0] == "preset":
            presets.append({})
        elif f[0] == "w":
            presets[-1][int(f[1], 16)] = int(f[2], 16)
        elif f[0] == "eyes":
            eyes.append(([int(x, 16) for x in f[1:]], []))
        elif f[0] == "e":
            eyes[-1][1].append(tuple(int(x, 16) for x in f[1:]))
    return presets, eyes


def stages(d):
    """(control section, code area's offset, code area) of each shader stage of a model"""
    bnsh = d.find(b"BNSH\0\0\0\0")
    while bnsh >= 0:
        count, variations = struct.unpack_from("<IQ", d, bnsh + 0x7C)
        for v in range(count):
            program = struct.unpack_from("<Q", d, bnsh + variations + 0x40 * v + 0x10)[0]
            for s in range(6):
                info = struct.unpack_from("<Q", d, bnsh + program + 8 + 8 * s)[0] if program else 0
                if info:
                    control, code, code_size, control_size = struct.unpack_from("<QQII", d, bnsh + info + 8)
                    yield d[bnsh + control:][:control_size], bnsh + code, d[bnsh + code:][:code_size]
        bnsh = d.find(b"BNSH\0\0\0\0", bnsh + 8)


def shader_key(control, code):
    # Peanuts Native's name for a shader (its nvn_program.c keys_hash)
    own = struct.unpack_from("<I", control, 0x20)[0]
    return hashlib.sha256(control[:own if 0x760 <= own < 0x880 else 0x880] + code).hexdigest()[:16]


def entry(file, control, code, looks):
    """looks: per change, {offset in the code: the new word}"""
    word = lambda at: struct.unpack_from("<Q", code, at)[0]
    masks = {}
    for look in looks:
        for at, new in look.items():
            masks[at] = masks.get(at, 0) | new ^ word(at)
    words = sorted((at, m) for at, m in masks.items() if m)
    rows = {tuple(look.get(at, word(at)) & m for at, m in words): None for look in looks}
    rows.pop(tuple(word(at) & m for at, m in words), None)  # the game's own look
    return {"file": file, "shader": shader_key(control, code), "words": [[at, f"{m:x}"] for at, m in words],
            "changes": [[f"{v:x}" for v in row] for row in rows]}


def main():
    romfs = Path(sys.argv[1])
    stage_model = "gfx/Step/Chara/Kirby/Base/Model.bfres.cmp"
    d = read_cmp(romfs / stage_model)
    presets, eyes = module_writes(d)
    shaders = {}
    for control, at, code in stages(d):
        looks = [{a - at: v for a, v in p.items() if at <= a < at + len(code)} for p in presets]
        if any(looks):
            shaders.setdefault(shader_key(control, code), entry(stage_model, control, code, looks))
    found = set()
    for file in YY_MODELS:
        d = read_cmp(romfs / file)
        for n, (starts, words) in enumerate(eyes):
            for start in filter(None, starts):
                if start + words[-1][0] + 8 > len(d) or any(struct.unpack_from("<Q", d, start + a)[0] != game for a, game, _ in words):
                    continue
                control, at, code = next(s for s in stages(d) if s[1] <= start < s[1] + len(s[2]))
                shaders.setdefault(shader_key(control, code), entry(file, control, code, [{start - at + a: ours for a, _, ours in words}]))
                found.add(n)
    if len(found) != len(eyes):
        sys.exit(f"{len(eyes) - len(found)} eye programs are in none of the models")
    lines = []
    for s in shaders.values():
        rows = ",\n".join("    " + json.dumps(r) for r in s["changes"])
        lines.append(f'  {{"file": {json.dumps(s["file"])}, "shader": "{s["shader"]}",\n   "words": {json.dumps(s["words"])},\n   "changes": [\n{rows}]}}')
    OUT.write_text('{\n "format": 1,\n "shaders": [\n' + ",\n".join(lines) + "\n ]\n}\n", encoding="utf-8", newline="\n")
    json.loads(OUT.read_text(encoding="utf-8"))
    print(OUT, len(shaders), "shaders,", sum(len(s["changes"]) for s in shaders.values()), "changes")


if __name__ == "__main__":
    main()
