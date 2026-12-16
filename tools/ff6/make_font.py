#!/usr/bin/env python3
# SPDX-FileCopyrightText: Copyright 2026 blocker-3
# SPDX-License-Identifier: GPL-3.0-or-later
"""Builds the companion's font atlas (ff6_font.png) and glyph metrics (ff6_font.mfnt) from Fira Sans.

The shipped files in packages/FinalFantasyVI/dualscreen/ were made from Fira Sans Regular 4.203
(FiraSans-Regular.ttf, name "Version 4.203", vendor CTDB, SHA-256
3dabf3d48bf4599f95cffd92f99ea426a014d5311f52a5eb5ec3af265e97cd97) with the defaults below. Fira Sans is
under the SIL Open Font License 1.1: https://github.com/google/fonts/tree/main/ofl/firasans (4.203) and
https://github.com/mozilla/Fira (the project). The TTF is not in this repository.

No Pillow: outlines come from fontTools (the only dependency); the rasteriser (exact horizontal
coverage, 8 sub-rows per pixel, non-zero winding) and the PNG writer are here.

Runtime facts this relies on:
  * the manifest "font" is MFNT, which the runtime decodes without a module (docs/PACKAGE_FORMAT.md,
    "Fonts"): a 0x60-byte header (magic "MFNT", line height u32 at 0x1C, glyph count u32 at 0x20,
    first record offset u32 at 0x28), then 14-byte records (u16 x, y, w, h; s16 bearing_x,
    bearing_y; u16 advance). Record 0 is .notdef, record i is U+0020 + i - 1.
  * text is drawn at ratio = text_scale * 5 / line_height, nearest sampling, baseline at
    y + text_scale * 5, glyph top = baseline - bearing_y * ratio. So line_height is the CAP
    HEIGHT of the atlas (the built-in font is 5 px tall per scale step), and at text_scale s the
    capitals are 5 * s px tall.
  * missing glyphs (U+2026, curly quotes, dashes) fall back to '.', "'", '"' and '-' in the runtime.

Usage: python3 tools/ff6/make_font.py --ttf FiraSans-Regular.ttf [--cap 25] [--out DIR] [--name ff6_font]
"""
import argparse
import math
import os
import struct
import zlib

from fontTools.pens.recordingPen import DecomposingRecordingPen
from fontTools.ttLib import TTFont

SUB = 8          # sub-rows per pixel row
FIRST, LAST = 0x20, 0xFF
COLS = 16
PAD = 3          # transparent margin around every glyph in its cell


def flatten(rec, scale, ox, oy):
    """Recorded pen -> list of closed polylines [(x, y)], y down, in pixels."""
    contours, cur, pos = [], [], None

    def pt(p):
        return (ox + p[0] * scale, oy - p[1] * scale)

    for op, args in rec:
        if op == "moveTo":
            if cur:
                contours.append(cur)
            pos = pt(args[0])
            cur = [pos]
        elif op == "lineTo":
            pos = pt(args[0])
            cur.append(pos)
        elif op == "qCurveTo":
            pts = [pt(a) for a in args if a is not None]
            # TrueType: implied on-curve points between consecutive off-curve points
            offs, end = pts[:-1], pts[-1]
            p0 = pos
            for i, c in enumerate(offs):
                if i < len(offs) - 1:
                    nxt = ((c[0] + offs[i + 1][0]) / 2, (c[1] + offs[i + 1][1]) / 2)
                else:
                    nxt = end
                n = 8
                for k in range(1, n + 1):
                    t = k / n
                    x = (1 - t) ** 2 * p0[0] + 2 * (1 - t) * t * c[0] + t * t * nxt[0]
                    y = (1 - t) ** 2 * p0[1] + 2 * (1 - t) * t * c[1] + t * t * nxt[1]
                    cur.append((x, y))
                p0 = nxt
            pos = end
        elif op == "curveTo":
            c1, c2, e = pt(args[0]), pt(args[1]), pt(args[2])
            p0 = pos
            for k in range(1, 13):
                t = k / 12
                a, b, c, d = (1 - t) ** 3, 3 * (1 - t) ** 2 * t, 3 * (1 - t) * t * t, t ** 3
                cur.append((a * p0[0] + b * c1[0] + c * c2[0] + d * e[0],
                            a * p0[1] + b * c1[1] + c * c2[1] + d * e[1]))
            pos = e
        elif op in ("closePath", "endPath"):
            if cur:
                contours.append(cur)
            cur = []
    if cur:
        contours.append(cur)
    return contours


def rasterise(contours, w, h):
    """Coverage 0..255 rows for a w x h pixel box (non-zero winding)."""
    edges = []
    for c in contours:
        for i in range(len(c)):
            (x0, y0), (x1, y1) = c[i], c[(i + 1) % len(c)]
            if y0 != y1:
                edges.append((x0, y0, x1, y1))
    acc = [[0.0] * w for _ in range(h)]
    for sy in range(h * SUB):
        y = (sy + 0.5) / SUB
        xs = []
        for x0, y0, x1, y1 in edges:
            if (y0 <= y < y1) or (y1 <= y < y0):
                t = (y - y0) / (y1 - y0)
                xs.append((x0 + t * (x1 - x0), 1 if y1 > y0 else -1))
        if not xs:
            continue
        xs.sort()
        wind, row = 0, acc[sy // SUB]
        for i in range(len(xs) - 1):
            wind += xs[i][1]
            if wind == 0:
                continue
            a, b = max(xs[i][0], 0.0), min(xs[i + 1][0], float(w))
            if b <= a:
                continue
            ia, ib = int(a), int(b)
            if ia == ib:
                row[ia] += (b - a) / SUB
            else:
                row[ia] += (ia + 1 - a) / SUB
                for x in range(ia + 1, ib):
                    row[x] += 1.0 / SUB
                if ib < w:
                    row[ib] += (b - ib) / SUB
    return [[min(255, int(v * 255 + 0.5)) for v in r] for r in acc]


def write_png(path, w, h, rows):
    """8-bit RGBA, white with alpha = coverage. rows: h lists of w alpha values."""
    raw = bytearray()
    white = b"\xff\xff\xff"
    for r in rows:
        raw.append(0)
        for a in r:
            raw += white + bytes((a,))
    def chunk(t, d):
        c = struct.pack(">I", len(d)) + t + d
        return c + struct.pack(">I", zlib.crc32(t + d) & 0xFFFFFFFF)
    png = b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", struct.pack(">IIBBBBB", w, h, 8, 6, 0, 0, 0))
    png += chunk(b"IDAT", zlib.compress(bytes(raw), 9)) + chunk(b"IEND", b"")
    with open(path, "wb") as f:
        f.write(png)


def build(ttf, cap_px, out_dir, name):
    font = TTFont(ttf)
    upem = font["head"].unitsPerEm
    cap = font["OS/2"].sCapHeight
    scale = cap_px / cap                       # px per font unit: capitals are exactly cap_px tall
    em = upem * scale
    asc = math.ceil(font["hhea"].ascent * scale) + 1
    desc = math.ceil(-font["hhea"].descent * scale) + 1
    cmap, gs, hmtx = font.getBestCmap(), font.getGlyphSet(), font["hmtx"]

    cell_h = asc + desc + 2 * PAD
    max_adv = max(hmtx[cmap[c]][0] for c in range(FIRST, LAST + 1) if c in cmap)
    cell_w = math.ceil(max_adv * scale) + 2 * PAD + 6
    rows_n = math.ceil((LAST - FIRST + 1) / COLS)
    W, H = COLS * cell_w, rows_n * cell_h + 2   # last 2 rows: a transparent spot for empty glyphs
    alpha = [[0] * W for _ in range(H)]

    records = [(0, 0, 1, 1, 0, 0, round(cap_px * 0.6))]   # .notdef
    for i, cp in enumerate(range(FIRST, LAST + 1)):
        gx, gy = (i % COLS) * cell_w, (i // COLS) * cell_h
        g = cmap.get(cp)
        adv = round(hmtx[g][0] * scale) if g else round(cap_px * 0.6)
        if g is None:
            records.append((0, H - 1, 1, 1, 0, 0, adv))
            continue
        pen = DecomposingRecordingPen(gs)
        gs[g].draw(pen)
        ox, oy = PAD + 2, PAD + asc                   # pen origin and baseline inside the cell
        cont = flatten(pen.value, scale, ox, oy)
        if not cont:
            records.append((0, H - 1, 1, 1, 0, 0, adv))
            continue
        bw, bh = cell_w - 0, cell_h
        cov = rasterise(cont, bw, bh)
        xs = [x for r in cov for x, v in enumerate(r) if v]
        ys = [y for y, r in enumerate(cov) if any(r)]
        if not xs:
            records.append((0, H - 1, 1, 1, 0, 0, adv))
            continue
        x0, x1, y0, y1 = min(xs), max(xs), min(ys), max(ys)
        for y in range(y0, y1 + 1):
            alpha[gy + y][gx + x0:gx + x1 + 1] = cov[y][x0:x1 + 1]
        records.append((gx + x0, gy + y0, x1 - x0 + 1, y1 - y0 + 1, x0 - ox, oy - y0, adv))

    os.makedirs(out_dir, exist_ok=True)
    png = os.path.join(out_dir, name + ".png")
    write_png(png, W, H, alpha)

    hdr = bytearray(0x60)
    hdr[0:4] = b"MFNT"
    struct.pack_into("<III", hdr, 0x1C, cap_px, 0, 0)   # line height; count and offset below
    struct.pack_into("<I", hdr, 0x20, len(records))
    struct.pack_into("<I", hdr, 0x28, 0x60)
    body = b"".join(struct.pack("<HHHHhhH", *r) for r in records)
    mfnt = os.path.join(out_dir, name + ".mfnt")
    with open(mfnt, "wb") as f:
        f.write(bytes(hdr) + body)
    print(f"{ttf}: em {em:.2f}px cap {cap_px}px, atlas {W}x{H}, {len(records)} records, "
          f"line_height {cap_px}")
    return W, H


if __name__ == "__main__":
    repo = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
    ap = argparse.ArgumentParser(description="Build ff6_font.png and ff6_font.mfnt from a TrueType font.")
    ap.add_argument("--ttf", required=True, help="FiraSans-Regular.ttf, version 4.203")
    ap.add_argument("--cap", type=int, default=25, help="cap height in pixels (default 25)")
    ap.add_argument("--out", default=os.path.join(repo, "packages", "FinalFantasyVI", "dualscreen"),
                    help="output directory (default: the package's dualscreen/)")
    ap.add_argument("--name", default="ff6_font", help="output file name without extension")
    a = ap.parse_args()
    build(a.ttf, a.cap, a.out, a.name)
