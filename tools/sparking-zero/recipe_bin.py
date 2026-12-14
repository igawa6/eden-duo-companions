#!/usr/bin/env python3
"""Pack recipes/recipes.json.gz into the compact binary the module embeds (native/sz/art_recipes.bin).

Layout (little endian):
  'SZRC' u32 version=1
  u32 nstr, then nstr x (u32 len, bytes)          strings (UTF-8): font files, texture names, picture names, text
  u32 nnodes, then per node:
      u8 op, u8 nin, u8 nparam, u32 x nin inputs, nparam x (u8 key, value)
  u32 npics, then npics x (u32 name string, u32 root node)
Values: u8 type then  0 none | 1 f32 | 2 u32 string | 3 u32 n + n x f32 (flattened numbers) |
        4 u32 n + n parts: u8 0 + u32 string (literal) or u8 1 + u32 key string, u32 a, u32 b, u8 upper, u32 hash
Colours are stored as type 3 with 1..4 numbers (named colours resolved here)."""
import gzip
import json
import struct
import sys
from pathlib import Path

from PIL import ImageColor

OPS = ['new', 'tex', 'crop', 'resize', 'transform', 'transpose', 'rotate', 'blur', 'convert', 'quantize', 'band',
       'point', 'acomp', 'acomp2', 'paste', 'putalpha', 'thumbnail', 'merge', 'composite', 'multiply', 'draw']
DRAW = ['rect', 'rrect', 'poly', 'ellipse', 'line', 'arc', 'pt', 'text']
KEYS = ['mode', 'size', 'col', 'name', 'box', 'rs', 'rg', 'm', 'data', 'fc', 'r', 'n', 'b', 'lut', 'd', 's', 'hasim',
        'hasmask', 'v', 'out', 'f', 'xy', 'fill', 'ol', 'w', 'c', 'j', 'a0', 'a1', 'font', 'a', 'sw', 'sf', 'p', 'ex',
        't', 'size2']
COLOUR_KEYS = {'col', 'fill', 'ol', 'sf', 'fc'}
MODES = {'RGBA': 0, 'L': 1, 'RGB': 2, 'P': 3, '1': 4, 'LA': 5}


class Packer:
    def __init__(self):
        self.strings, self.index = [], {}

    def s(self, v):
        if v not in self.index:
            self.index[v] = len(self.strings)
            self.strings.append(v)
        return self.index[v]


def flat(v):
    if isinstance(v, (list, tuple)):
        out = []
        for x in v:
            out.extend(flat(x))
        return out
    return [float(v)]


def colour(v):
    if v is None:
        return None
    if isinstance(v, str):
        v = ImageColor.getrgb(v)
    return flat(v)


def value(pk, key, v):
    if v is None:
        return b'\0'
    if key in COLOUR_KEYS:
        nums = colour(v)
        return b'\3' + struct.pack('<I', len(nums)) + struct.pack(f'<{len(nums)}f', *nums)
    if key == 'p':
        out = b'\4' + struct.pack('<I', len(v))
        for part in v:
            if len(part) == 1:
                out += b'\0' + struct.pack('<I', pk.s(part[0]))
            else:
                k, a, b, up, h = part
                out += b'\1' + struct.pack('<IIIBI', pk.s(k), a, b, up, h)
        return out
    if key == 'mode':
        return b'\1' + struct.pack('<f', MODES[v])
    if key == 'f':
        return b'\1' + struct.pack('<f', DRAW.index(v))
    if key == 'j':
        return b'\1' + struct.pack('<f', 1 if v == 'curve' else 0)
    if isinstance(v, str):
        return b'\2' + struct.pack('<I', pk.s(v))
    if isinstance(v, bool):
        return b'\1' + struct.pack('<f', float(v))
    if isinstance(v, (int, float)):
        return b'\1' + struct.pack('<f', float(v))
    nums = flat(v)
    return b'\3' + struct.pack('<I', len(nums)) + struct.pack(f'<{len(nums)}f', *nums)


def main():
    src = sys.argv[1] if len(sys.argv) > 1 else 'recipes/recipes.json.gz'
    dst = sys.argv[2] if len(sys.argv) > 2 else 'recipes/art_recipes.bin'
    with gzip.open(src, 'rt', encoding='utf-8') as f:
        r = json.load(f)
    pk = Packer()
    # font ids -> file names first, so the module can map 'f0'/'f1'
    fonts = r['fonts']
    body = bytearray()
    for n in r['nodes']:
        op = OPS.index(n['op'])
        params = [(k, v) for k, v in n.items() if k not in ('op', 'i')]
        if n['op'] == 'draw' and n['f'] == 'text':
            params = [(k, (fonts[v] if k == 'font' else v)) for k, v in params]
        body += struct.pack('<BBB', op, len(n['i']), len(params))
        body += struct.pack(f'<{len(n["i"])}I', *n['i'])
        for k, v in params:
            if k == 'a' and n['op'] == 'draw' and v is None:
                v = 'la'
            body += struct.pack('<B', KEYS.index(k)) + value(pk, k, v)
    pics = bytearray()
    for name, root in sorted(r['pics'].items()):
        pics += struct.pack('<II', pk.s(name), root)
    out = bytearray(b'SZRC' + struct.pack('<I', 1))
    out += struct.pack('<I', len(pk.strings))
    for s in pk.strings:
        b = s.encode('utf-8')
        out += struct.pack('<I', len(b)) + b
    out += struct.pack('<I', len(r['nodes'])) + body
    out += struct.pack('<I', len(r['pics'])) + pics
    Path(dst).write_bytes(out)
    Path(str(dst) + '.names').write_text('\n'.join(sorted(r['pics'])) + '\n')
    print(f'{dst}: {len(out):,} bytes, {len(pk.strings)} strings, {len(r["nodes"])} nodes, {len(r["pics"])} pictures')


def header(bin_path, h_path):
    """art_recipes_gen.h: the binary recipes zlib-compressed as a C array (the module inflates them once)."""
    import zlib
    raw = Path(bin_path).read_bytes()
    z = zlib.compress(raw, 9)
    rows = []
    for i in range(0, len(z), 32):
        rows.append(','.join(str(b) for b in z[i:i + 32]))
    Path(h_path).write_text('// Generated by companion/recipe_bin.py: the companion\'s drawing steps (our own work, no game data).\n'
                            '#pragma once\n#include <cstddef>\n'
                            f'static const size_t kArtRecipesRaw = {len(raw)};\n'
                            'static const unsigned char kArtRecipesZ[] = {\n' + ',\n'.join(rows) + '\n};\n')
    print(f'{h_path}: {len(z):,} bytes compressed from {len(raw):,}')


if __name__ == '__main__':
    if len(sys.argv) > 1 and sys.argv[1] == '--header':
        header(sys.argv[2], sys.argv[3])
    else:
        main()

