#!/usr/bin/env python3
"""Compare test_art output (.rgba) with the PC build's pictures; report the worst and write side-by-side sheets.
python3 art_compare.py <test_art out dir> <pkg/dualscreen/art> [sheet.png] [prefix]"""
import struct
import sys
from pathlib import Path

import numpy as np
from PIL import Image

out_dir, art_dir = Path(sys.argv[1]), Path(sys.argv[2])
sheet = sys.argv[3] if len(sys.argv) > 3 else ''
prefix = sys.argv[4] if len(sys.argv) > 4 else ''
rows = []
for p in sorted(out_dir.rglob('*.rgba')):
    name = p.relative_to(out_dir).as_posix()[:-5]
    if not name.startswith(prefix):
        continue
    b = p.read_bytes()
    w, h = struct.unpack_from('<II', b)
    a = np.frombuffer(b, np.uint8, offset=8).reshape(h, w, 4).astype(np.int16)
    ref = Image.open(art_dir / name).convert('RGBA')
    if ref.size != (w, h):
        rows.append((999, 1.0, name, 'size')); continue
    r = np.asarray(ref).astype(np.int16)
    # compare premultiplied colour so invisible pixels don't count
    pa = a[..., :3] * a[..., 3:] // 255
    pr = r[..., :3] * r[..., 3:] // 255
    d = np.maximum(np.abs(pa - pr).max(axis=2), np.abs(a[..., 3] - r[..., 3]))
    rows.append((float(d.mean()), float((d > 48).mean()), name, ''))
rows.sort(reverse=True)
print(f'{len(rows)} pictures; mean diff median {np.median([r[0] for r in rows]):.2f}; '
      f'>1.5 mean: {sum(r[0] > 1.5 for r in rows)}; >3: {sum(r[0] > 3 for r in rows)}')
for r in rows[:25]:
    print(f'  {r[0]:7.2f} {r[1]*100:5.1f}%  {r[2]} {r[3]}')
if sheet:
    tiles = []
    for _, _, name, _ in rows[:8]:
        b = (out_dir / (name + '.rgba')).read_bytes()
        w, h = struct.unpack_from('<II', b)
        a = Image.frombytes('RGBA', (w, h), b[8:])
        ref = Image.open(art_dir / name).convert('RGBA')
        pair = Image.new('RGBA', (w * 2 + 10, h), (40, 40, 40, 255))
        bg = Image.new('RGBA', (w, h), (20, 30, 60, 255))
        pair.alpha_composite(Image.alpha_composite(bg, ref), (0, 0))
        pair.alpha_composite(Image.alpha_composite(bg, a), (w + 10, 0))
        pair.thumbnail((900, 400))
        tiles.append(pair)
    H = sum(t.height + 6 for t in tiles)
    S = Image.new('RGBA', (900, max(H, 1)), (255, 255, 255, 255))
    y = 0
    for t in tiles:
        S.alpha_composite(t, (0, y)); y += t.height + 6
    S.save(sheet)
