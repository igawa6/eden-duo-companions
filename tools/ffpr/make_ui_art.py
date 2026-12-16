# SPDX-FileCopyrightText: Copyright 2026 SeverusQT
# SPDX-License-Identifier: GPL-3.0-or-later
"""Generate native/modules/ffpr/ui_art.h: the companion's own picture atlas.

    python tools/ffpr/make_ui_art.py [--check] [--png <file>]

Every picture here is drawn for this project, pixel by pixel, as rows of
palette letters (a few shapes, such as the reticle's ring, are drawn by the
small functions below). Nothing is traced or taken from a game: no sprite, no
logo, no font. The pictures are packed into one 256 x 256 RGBA atlas that the
module builds in memory (ui_art_build) and hands to the dashboard under the
image key module:ffpr:ui:atlas. dashboard.py keeps the matching ATLAS table,
and build_all.py checks that both agree and that ui_art.h is up to date.

  --check  exit with an error when ui_art.h differs from what this would write
  --png    also write a preview of the atlas (3x, on the Battle HUD navy)
  --dict   print the ATLAS table for dashboard.py instead of writing anything
"""

import argparse
import struct
import sys
import zlib
from pathlib import Path

OUT = Path(__file__).resolve().parents[2] / "native" / "modules" / "ffpr" / "ui_art.h"
SIDE, GUTTER = 256, 2

# One letter per colour; '.' is transparent. Alpha is 0 or 255 only, so the
# pictures stay crisp under the runtime's nearest sampling.
PALETTE = {
    "k": "101418", "w": "FFFFFF", "g": "C9A253", "G": "F0D58A", "d": "8A6420",
    "D": "5A4012", "r": "DC5D4A", "o": "F29A3A", "y": "FFD26E", "b": "3E7FC4",
    "B": "23508A", "c": "8FD3FF", "p": "8FD14F", "P": "5A8F2E", "e": "B07A3C",
    "m": "6E4520", "s": "9AA7BD", "S": "5E6A80", "v": "AB6EC4", "R": "DD7771",
}

# ---- hand-drawn pictures, 10 x 10 unless noted --------------------------------

ELEMENTS = {
    "el_fire": [
        "....r.....",
        "...rr..r..",
        "...ror.rr.",
        "..roorrror",
        "..royoooor",
        ".royyyooor",
        ".royywyyor",
        ".royyyyyor",
        "..royyyor.",
        "...rrrrr..",
    ],
    "el_ice": [
        "....c.....",
        ".c..c..c..",
        "..c.w.c...",
        "...cwc....",
        "cccwwwccc.",
        "...cwc....",
        "..c.w.c...",
        ".c..c..c..",
        "....c.....",
        "..........",
    ],
    "el_lightning": [
        "....kkkk..",
        "...kyyyk..",
        "...kyyk...",
        "..kyyk....",
        "..kyyykkk.",
        ".kyyyyyyk.",
        ".kkkkyyk..",
        "....kyk...",
        "...kyk....",
        "...kk.....",
    ],
    "el_earth": [
        "..........",
        "...kkkkk..",
        "..keGeeek.",
        ".keGeeeeek",
        ".keeeemeek",
        ".keeemeeek",
        ".keemeeemk",
        ".kmeeeemmk",
        "..kmmmmmk.",
        "...kkkkk..",
    ],
    "el_poison": [
        "....kk....",
        "...kvvk...",
        "...kvvk...",
        "..kvvvvk..",
        ".kvwvvvvk.",
        ".kvwvvvvk.",
        ".kvvvvvvk.",
        ".kvvvvvvk.",
        "..kvvvvk..",
        "...kkkk...",
    ],
    "el_holy": [
        "....y.....",
        "....w.....",
        "...ywy....",
        "..ywwwy...",
        "ywwwwwwwy.",
        "..ywwwy...",
        "...ywy....",
        "....w.....",
        "....y.....",
        "..........",
    ],
    "el_water": [
        "..........",
        "..........",
        ".cc...cc..",
        "cbbc.cbbc.",
        "bbbbcbbbbc",
        "bbbbbbbbbb",
        ".cc...cc..",
        "cbbc.cbbc.",
        "bbbbcbbbbc",
        "bbbbbbbbbb",
    ],
    "el_wind": [
        "..........",
        "......pp..",
        ".......p..",
        "ppppppp...",
        "..........",
        ".pppppppp.",
        ".........p",
        "........p.",
        "..........",
        "..........",
    ],
    "el_dark": [
        "...kkkk...",
        "..kvvvvk..",
        ".kvkkkkvk.",
        "kvkkkkkkvk",
        "kvkkkkkkvk",
        "kvkkkkkkvk",
        "kvkkkkkkvk",
        ".kvkkkkvk.",
        "..kvvvvk..",
        "...kkkk...",
    ],
}

STATUS = {
    "st_ok": [
        "..........",
        "........pp",
        ".......ppp",
        "......ppp.",
        "pp...ppp..",
        "ppp.ppp...",
        ".ppppp....",
        "..ppp.....",
        "...p......",
        "..........",
    ],
    "st_sleep": [
        "cccccc....",
        "....c.....",
        "...c......",
        "..c.......",
        ".c........",
        "cccccc....",
        "......ccc.",
        ".......c..",
        "......c...",
        "......ccc.",
    ],
    "st_poison": [
        "....kk....",
        "...kppk...",
        "...kppk...",
        "..kppppk..",
        ".kpwppppk.",
        ".kpwppppk.",
        ".kppppppk.",
        ".kPppppPk.",
        "..kPPPPk..",
        "...kkkk...",
    ],
    "st_ko": [
        "kk......kk",
        "krk....krk",
        ".krk..krk.",
        "..krkkrk..",
        "...krrk...",
        "...krrk...",
        "..krkkrk..",
        ".krk..krk.",
        "krk....krk",
        "kk......kk",
    ],
    "st_haste": [
        ".....k....",
        ".....kk...",
        "kkkkkkyk..",
        "kyyyyyyyk.",
        "kyyyyyyyyk",
        "kyyyyyyyk.",
        "kkkkkkyk..",
        ".....kk...",
        ".....k....",
        "..........",
    ],
    "st_protect": [
        ".kkkkkkkk.",
        "kccccbbbbk",
        "kcwccbbbbk",
        "kccccbbbbk",
        "kccccbbbbk",
        ".kcccbbbk.",
        ".kcccbbbk.",
        "..kccbbk..",
        "...kcbk...",
        "....kk....",
    ],
    "st_ailment": [
        "....kk....",
        "...kyyk...",
        "...kyyk...",
        "..kykkyk..",
        "..kykkyk..",
        ".kyykkyyk.",
        ".kyyyyyyk.",
        "kyyykkyyyk",
        "kyyyyyyyyk",
        "kkkkkkkkkk",
    ],
}

FOOTER = {
    "coin": [
        "..kkkkkk..",
        ".kGGyyyyk.",
        "kGyyyyyydk",
        "kGyydddydk",
        "kyyydyyydk",
        "kyyydyyydk",
        "kyyydddydk",
        "kyyyyyyddk",
        ".kddddddk.",
        "..kkkkkk..",
    ],
    "clock": [
        "..kkkkkk..",
        ".kwwwwwwk.",
        "kwwwkwwwwk",
        "kwwwkwwwwk",
        "kwwwkwwwwk",
        "kwwwkkkwwk",
        "kwwwwwwwwk",
        "kwwwwwwwwk",
        ".kwwwwwwk.",
        "..kkkkkk..",
    ],
    "swords": [
        "w........w",
        "sw......ws",
        ".sw....ws.",
        "..sw..ws..",
        "...swws...",
        "...gwwg...",
        "..g.gg.g..",
        ".e......e.",
        "ee......ee",
        "..........",
    ],
    "star": [
        "....kk....",
        "...kyyk...",
        "kkkkyykkkk",
        "kyyyyyyyyk",
        ".kyyyyyyk.",
        "..kyyyyk..",
        "..kyyyyk..",
        ".kyykkyyk.",
        ".kyk..kyk.",
        ".kk....kk.",
    ],
}

TABS = {
    "sword": [
        ".......kkk",
        "......kwsk",
        ".....kwsk.",
        "..k.kwsk..",
        "..kgkwk...",
        "...kgk....",
        "..kekgk...",
        ".kek.kk...",
        "kek.......",
        "kk........",
    ],
    "figure": [
        "...kkkk...",
        "..kwwwwk..",
        "..kwwwwk..",
        "...kwwk...",
        ".kkwwwwkk.",
        "kwwwwwwwwk",
        "kwkwwwwkwk",
        "kwkwwwwkwk",
        "..kwkkwk..",
        "..kk..kk..",
    ],
    "map": [
        "kkkkkkkkkk",
        "kGGGGGrGrk",
        "kGGGGGGrGk",
        "kGdGGGrGrk",
        "kGGdGGGGGk",
        "kGGGdGGGGk",
        "kGGGGdGdGk",
        "kGdGGGdGGk",
        "kGGdGGGGGk",
        "kkkkkkkkkk",
    ],
    "pouch": [
        "..k.kk.k..",
        "...kggk...",
        "...kmmk...",
        "..keeeek..",
        ".keGeeeek.",
        "keGeeeeeek",
        "keeeeeeeek",
        "keeeeeeemk",
        ".kmmmmmmk.",
        "..kkkkkk..",
    ],
    "bars": [
        ".......kkk",
        ".......kck",
        "....kkkkck",
        "....kckkck",
        ".kkkkckkck",
        ".kckkckkck",
        ".kckkckkck",
        ".kckkckkck",
        ".kkkkkkkkk",
        "..........",
    ],
    "horned": [
        "k........k",
        "kk......kk",
        ".kkkkkkkk.",
        ".krrrrrrk.",
        "krwkrrkwrk",
        "krkkrrkkrk",
        "krrrrrrrrk",
        ".krwrrwrk.",
        ".krrrrrrk.",
        "..kkkkkk..",
    ],
    "scroll": [
        ".kkkkkkkk.",
        "kGGGGGGGGk",
        ".kGkkkkGk.",
        ".kGGGGGGk.",
        ".kGkkkGGk.",
        ".kGGGGGGk.",
        ".kGkkkkGk.",
        ".kGGGGGGk.",
        "kGGGGGGGGk",
        ".kkkkkkkk.",
    ],
    "gear": [
        "....ss....",
        ".ss.ss.ss.",
        ".ssssssss.",
        "..sskkss..",
        "ssskkkksss",
        "ssskkkksss",
        "..sskkss..",
        ".ssssssss.",
        ".ss.ss.ss.",
        "....ss....",
    ],
}

BUTTONS = {
    "sparkle": [
        "....y.....",
        "....y.....",
        "...yyy....",
        "yyyywyyyy.",
        "...yyy....",
        "....y.....",
        "....y...y.",
        ".......yyy",
        "........y.",
        "..........",
    ],
    "noescape": [
        "rr........",
        "rrr...k...",
        ".rrr..kk..",
        "kkrrrkkwk.",
        "kwwrrrwwwk",
        "kwwwrrrwk.",
        "kkkkkrrrk.",
        "......rrr.",
        ".......rrr",
        "........rr",
    ],
    "eye": [
        "..........",
        "...kkkk...",
        ".kkwwwwkk.",
        "kwwwbbwwwk",
        "kwwbkkbwwk",
        "kwwbkkbwwk",
        "kwwwbbwwwk",
        ".kkwwwwkk.",
        "...kkkk...",
        "..........",
    ],
    "palette": [
        "..kkkkkk..",
        ".kGGGGGGk.",
        "kGrGGyGGGk",
        "kGGGGGGbGk",
        "kGpGGkkGGk",
        "kGGGGkkGGk",
        "kGGGGGGGk.",
        ".kGGGGGk..",
        "..kkkkk...",
        "..........",
    ],
}

ITEMS = {
    "bottle": [
        "...kkkk...",
        "...keek...",
        "....kk....",
        "...kbbk...",
        "..kbbbbk..",
        ".kbcbbbbk.",
        ".kbcbbbbk.",
        ".kbbbbbbk.",
        ".kBBBBBBk.",
        "..kkkkkk..",
    ],
    "phial": [
        "...kkkk...",
        "...keek...",
        "....kk....",
        "...kppk...",
        "...kppk...",
        "..kppppk..",
        "..kpwppk..",
        "..kppppk..",
        "..kPPPPk..",
        "...kkkk...",
    ],
    "feather": [
        "........kk",
        ".......kwk",
        "......kwwk",
        ".....kwwk.",
        "....kwwrk.",
        "...kwwrk..",
        "..kwwrk...",
        "..kwrk....",
        ".krk......",
        "kk........",
    ],
    "school_white": [
        "....c.....",
        "....w.....",
        ".c..w..c..",
        "..cwwwc...",
        "ccwwwwwcc.",
        "..cwwwc...",
        ".c..w..c..",
        "....w.....",
        "....c.....",
        "..........",
    ],
    "school_black": [
        "...kkkk...",
        "..krrrrk..",
        ".krooyork.",
        "kroyyyyork",
        "kroywwyork",
        "kroyyyyork",
        ".krooyork.",
        "..krrrrk..",
        "...kkkk...",
        "..........",
    ],
}

PIN = [
    ".kkkkk.",
    "krrrrrk",
    "krwwrrk",
    "krwwrrk",
    "krrrrrk",
    ".krrrk.",
    ".krrrk.",
    "..krk..",
    "..krk..",
    "...k...",
]

# The 10 x 10 crest for the 30 px magic-panel rows (white: the widget tints it).
CREST_SMALL = [
    "wwwwwwwwww",
    "wssssssssw",
    "wswwwwwwsw",
    "wswwwwwwsw",
    "wswwwwwwsw",
    "wswwwwwwsw",
    ".wswwwwsw.",
    ".wswwwwsw.",
    "..wswwsw..",
    "...wwww...",
]

# ---- 20 x 20 emblems: white silhouettes, tinted by the widget -----------------
# Generic shapes designed here; none shows a character, a hat, a robe or a face.

EMBLEMS = {
    "em_crest": [
        "....................",
        ".wwwwwwwwwwwwwwwwww.",
        ".wssssssssssssssssw.",
        ".wswwwwwwwwwwwwwwsw.",
        ".wswwwwwwwwwwwwwwsw.",
        ".wswwwwwwwwwwwwwwsw.",
        ".wswwwwwwwwwwwwwwsw.",
        ".wswwwwwwwwwwwwwwsw.",
        ".wswwwwwwwwwwwwwwsw.",
        ".wswwwwwwwwwwwwwwsw.",
        ".wswwwwwwwwwwwwwwsw.",
        "..wswwwwwwwwwwwwsw..",
        "..wswwwwwwwwwwwwsw..",
        "...wswwwwwwwwwwsw...",
        "...wswwwwwwwwwwsw...",
        "....wswwwwwwwwsw....",
        ".....wswwwwwwsw.....",
        "......wswwwwsw......",
        ".......wswwsw.......",
        "........wwww........",
    ],
    "em_warrior": [
        "...............ww...",
        "..............wsw...",
        ".............wsw....",
        "............wsw.....",
        "...........wsw......",
        "..wwwwww..wsw.......",
        ".wssssssw.sw........",
        ".wswwwwswsw.........",
        ".wswwwwsswww........",
        ".wswwwwswsww........",
        ".wswwwwsw.ww........",
        ".wswwwwsw..ww.......",
        ".wswwwwsw...........",
        "..wswwsw............",
        "..wswwsw............",
        "...wsssw............",
        "....www.............",
        "....................",
        "....................",
        "....................",
    ],
    "em_thief": [
        "....................",
        "..........w.........",
        ".........wsw........",
        ".........wsw........",
        ".........wsw........",
        ".........wsw........",
        ".........wsw........",
        ".........wsw........",
        ".......wwwwwww......",
        "........wsssw.......",
        ".........wsw........",
        ".........www........",
        "....................",
        "..wwww.........wwww.",
        ".wssssw.......wsssw.",
        "wsswwssw.....wsswwsw",
        "wswwwwsw.....wswwwsw",
        "wsswwssw.....wsswwsw",
        ".wssssw.......wsssw.",
        "..wwww.........wwww.",
    ],
    "em_monk": [
        "....................",
        "....................",
        "....ww.ww.ww........",
        "...wsswsswssw.......",
        "...wsswsswsswww.....",
        "...wsswsswsswssw....",
        "...wsswsswsswssw....",
        "...wwwwwwwwwwssw....",
        "..wsssssssssssw.....",
        "..wswwwwwwwwwsw.....",
        "..wswwwwwwwwwsw.....",
        "..wswwwwwwwwwsw.....",
        "...wswwwwwwwsw......",
        "...wswwwwwwwsw......",
        "....wsssssssw.......",
        "....wwwwwwwww.......",
        "....................",
        "....................",
        "....................",
        "....................",
    ],
    "em_redmage": [
        ".........ww.........",
        ".........ww.........",
        "........wssw........",
        "........wssw........",
        "wwwwwwwwwsswwwwwwwww",
        ".wsssssssssssssssw..",
        "...wsssssssssssw....",
        ".....wsssssssw......",
        "......wsssssw.......",
        ".....wssswsssw......",
        ".....wssw.wssw......",
        "....wssw...wssw.....",
        "....www.....www.....",
        ".........ww.........",
        ".........sw.........",
        ".........sw.........",
        ".........sw.........",
        "........wwww........",
        ".........ww.........",
        "....................",
    ],
    "em_whitemage": [
        "........wwww........",
        "........wssw........",
        ".....wwwwsswwww.....",
        ".....wssssssssw.....",
        ".....wwwwsswwww.....",
        "........wssw........",
        "........wssw........",
        ".........ww.........",
        ".........sw.........",
        ".........sw.........",
        ".........sw.........",
        ".........sw.........",
        ".........sw.........",
        ".........sw.........",
        ".........sw.........",
        ".........sw.........",
        ".........sw.........",
        "........wsww........",
        "........wwww........",
        "....................",
    ],
    "em_blackmage": [
        ".........ww.........",
        "........wssw........",
        "......wwwsswww......",
        ".......wssssw.......",
        "........wssw........",
        ".......ww..ww.......",
        "....................",
        ".......wwwwww.......",
        ".....wwssssssww.....",
        "....wssswwwwsssw....",
        "....wsswwwwwwssw....",
        "...wsswwwwwwwwssw...",
        "...wsswwwwwwwwssw...",
        "...wsswwwwwwwwssw...",
        "....wsswwwwwwssw....",
        "....wssswwwwsssw....",
        ".....wwssssssww.....",
        ".......wwwwww.......",
        "....................",
        "....................",
    ],
}


def grid(width, height):
    return [["."] * width for _ in range(height)]


def rows_of(cells):
    return ["".join(row) for row in cells]


def mirror(rows):
    return [row[::-1] for row in rows]


def flip(rows):
    return list(reversed(rows))


def upscale(rows, factor):
    return ["".join(ch * factor for ch in row) for row in rows for _ in range(factor)]


def rim():
    """A gold ring along the emblem tile's edge, laid over a promoted class's emblem."""
    cells = grid(20, 20)
    for i in range(20):
        for j in (0, 19):
            cells[i][j] = cells[j][i] = "g"
        for j in (1, 18):
            if 0 < i < 19:
                cells[i][j] = cells[j][i] = "G"
    for x, y in ((0, 0), (19, 0), (0, 19), (19, 19)):
        cells[y][x] = "."
    return rows_of(cells)


def reticle():
    """Ring, four arms and a centre dot, 21 x 21, white: the widget tints it."""
    cells = grid(21, 21)
    for y in range(21):
        for x in range(21):
            dx, dy = x - 10, y - 10
            d2 = dx * dx + dy * dy
            if 36 <= d2 <= 64:
                cells[y][x] = "w"
            if (dx == 0 or dy == 0) and (3 <= abs(dx) + abs(dy) <= 4 or abs(dx) + abs(dy) >= 9):
                cells[y][x] = "w"
            if abs(dx) <= 1 and abs(dy) <= 1 and d2 <= 1:
                cells[y][x] = "w"
    return rows_of(cells)


def frame(corner, edge):
    """A square 9-slice frame from one top-left corner and one top-edge strip of the
    same size n: three by three blocks of n, the middle block left empty."""
    n = len(corner)
    left = ["".join(edge[col][row] for col in range(n)) for row in range(n)]
    blank = ["." * n] * n
    top = [corner[r] + edge[r] + mirror(corner)[r] for r in range(n)]
    middle = [left[r] + blank[r] + mirror(left)[r] for r in range(n)]
    return top + middle + flip(top)


ORNATE_CORNER = [
    "..gggggg",
    ".gGGGGGG",
    "gGGddddd",
    "gGd.....",
    "gGd.gggg",
    "gGd.g...",
    "gGd.g.yy",
    "gGd.g.yG",
]
ORNATE_EDGE = ["gggggggg", "GGGGGGGG", "dddddddd", "........", "gggggggg", "........",
               "........", "........"]
PLAIN_CORNER = [".ggg", "gGGG", "gGdd", "gGd."]
PLAIN_EDGE = ["gggg", "GGGG", "dddd", "...."]


def wing():
    """Left-hand scroll flourish, 42 x 18: a long stroke that ends in a curl, with a
    leaf stroke above and below. Plain gold scrollwork, drawn here."""
    cells = grid(42, 18)

    def put(x, y, c):
        if 0 <= x < 42 and 0 <= y < 18:
            cells[y][x] = c

    # the main stroke, thick at the title end, thinning towards the curl
    for x in range(10, 42):
        thick = 1 if x < 18 else 2 if x < 32 else 3
        y0 = 9 - (1 if x > 30 else 0)
        for t in range(thick):
            put(x, y0 + t, "g")
        put(x, y0 - 1, "G")
        put(x, y0 + thick, "d")
    # the curl at the outer end
    curl = [(10, 8), (9, 7), (8, 6), (7, 6), (6, 6), (5, 7), (4, 8), (4, 9), (4, 10), (5, 11),
            (6, 12), (7, 12), (8, 12), (9, 11), (9, 10), (8, 9), (7, 9)]
    for x, y in curl:
        put(x, y, "g")
    for x, y in ((6, 5), (7, 5), (8, 5), (3, 8), (3, 9)):
        put(x, y, "G")
    for x, y in ((3, 10), (4, 11), (5, 12), (6, 13), (7, 13), (8, 13)):
        put(x, y, "d")
    put(7, 10, "y")
    # leaf strokes: arcs from the stroke out towards the curl
    for i in range(14):
        x = 33 - i
        up = 7 - (i * i) // 28
        down = 11 + (i * i) // 28
        put(x, up, "g")
        put(x, down, "g")
        if i % 2 == 0:
            put(x, up - 1, "G")
            put(x, down + 1, "d")
    for x, y in ((19, 1), (18, 1), (17, 2), (19, 16), (18, 16), (17, 15)):
        put(x, y, "g")
    # a small diamond knob where the stroke meets the title side
    for x, y in ((40, 7), (39, 8), (41, 8), (40, 11), (39, 10), (41, 10)):
        put(x, y, "G")
    return rows_of(cells)


def divider():
    """32 x 6: two thin lines with a small diamond in the middle."""
    cells = grid(32, 6)
    for x in range(32):
        if abs(x - 15.5) > 4:
            cells[2][x] = "g"
            cells[3][x] = "d"
    for dy, half in ((0, 1), (1, 2), (2, 3), (3, 3), (4, 2), (5, 1)):
        for x in range(16 - half, 16 + half):
            cells[dy][x] = "G" if dy < 3 else "g"
    cells[2][15] = cells[2][16] = "y"
    return rows_of(cells)


def pictures():
    """Every picture in a fixed order: (name, rows). A name is the dashboard's handle."""
    items = []
    for table in (ELEMENTS, STATUS, FOOTER, TABS, BUTTONS, ITEMS):
        items += list(table.items())
    items += [("pin", PIN), ("crest_small", CREST_SMALL), ("reticle", reticle()),
              # 9-slice frames are stored at twice their design size: a slice's corners are
              # drawn one to one, so this gives them the 2 px look of the 2x icons
              ("frame_plain", upscale(frame(PLAIN_CORNER, PLAIN_EDGE), 2)),
              ("frame_ornate", upscale(frame(ORNATE_CORNER, ORNATE_EDGE), 2)),
              ("wing_l", wing()), ("wing_r", mirror(wing())), ("divider", divider())]
    items += list(EMBLEMS.items())
    items.append(("em_rim", rim()))
    return items


# The 9-slice insets the dashboard uses for the frames (in atlas pixels).
SLICES = {"frame_plain": 8, "frame_ornate": 16}


def check(items):
    names = set()
    for name, rows in items:
        assert name not in names, name
        names.add(name)
        assert rows and all(len(row) == len(rows[0]) for row in rows), name
        assert all(ch == "." or ch in PALETTE for row in rows for ch in row), name
        assert all(ch.isalnum() or ch == "_" for ch in name), name


def pack(items):
    """Shelf packing, tallest first (then widest, then by name), 2 px apart."""
    order = sorted(items, key=lambda item: (-len(item[1]), -len(item[1][0]), item[0]))
    x = y = GUTTER
    shelf = 0
    cells = {}
    for name, rows in order:
        w, h = len(rows[0]), len(rows)
        if x + w + GUTTER > SIDE:
            x, y = GUTTER, y + shelf + GUTTER
            shelf = 0
        assert y + h + GUTTER <= SIDE, "the atlas is full"
        cells[name] = (x, y, w, h)
        x += w + GUTTER
        shelf = max(shelf, h)
    return cells


def render(items, cells):
    pixels = bytearray(SIDE * SIDE * 4)
    for name, rows in items:
        x0, y0, _, _ = cells[name]
        for dy, row in enumerate(rows):
            for dx, ch in enumerate(row):
                if ch == ".":
                    continue
                at = ((y0 + dy) * SIDE + x0 + dx) * 4
                pixels[at:at + 4] = bytes.fromhex(PALETTE[ch]) + b"\xff"
    return bytes(pixels)


def fnv1a(data):
    h = 0x811C9DC5
    for byte in data:
        h = ((h ^ byte) * 0x01000193) & 0xFFFFFFFF
    return h


def header_text():
    items = pictures()
    check(items)
    cells = pack(items)
    digest = fnv1a(render(items, cells))
    out = [
        "/* SPDX-FileCopyrightText: Copyright 2026 SeverusQT */",
        "/* SPDX-License-Identifier: GPL-3.0-or-later */",
        "/* The companion's own pictures, drawn for this project as rows of palette",
        " * letters: element and status icons, tab and button icons, frames, the target",
        " * reticle, the map pin, scroll flourishes and emblem silhouettes. Nothing is",
        " * taken from a game. Generated by tools/ffpr/make_ui_art.py; edit that file.",
        " *",
        " * ui_art_build() paints every picture into one 256 x 256 RGBA atlas (tightly",
        " * packed bytes, alpha 0 or 255), which load_image hands over under the key",
        " * module:ffpr:ui:atlas. ui_cells[] says where each picture sits. */",
        "",
        f"enum {{ UiAtlasSide = {SIDE}, UiCellCount = {len(items)} }};",
        f"#define UI_ATLAS_KEY \"module:ffpr:ui:atlas\"",
        f"/* FNV-1a of the whole atlas as built, checked by the tests */",
        f"#define UI_ATLAS_FNV1A UINT32_C(0x{digest:08X})",
        "",
        "typedef struct UiCell { const char *name; int x, y, w, h; const char *const *rows; } UiCell;",
        "",
        "/* RGBA of each palette letter; every other byte stays transparent. */",
        "static const uint8_t ui_palette[128][4] = {",
    ]
    for ch in sorted(PALETTE):
        value = PALETTE[ch]
        r, g, b = (int(value[i:i + 2], 16) for i in (0, 2, 4))
        out.append(f"    ['{ch}'] = {{0x{r:02X}, 0x{g:02X}, 0x{b:02X}, 0xFF}},")
    out.append("};")
    out.append("")
    for name, rows in items:
        out.append(f"static const char *const ui_art_{name}[] = {{")
        out += [f"    \"{row}\"," for row in rows]
        out.append("};")
    out.append("")
    out.append("static const UiCell ui_cells[UiCellCount] = {")
    for name, _ in items:
        x, y, w, h = cells[name]
        out.append(f"    {{\"{name}\", {x}, {y}, {w}, {h}, ui_art_{name}}},")
    out.append("};")
    out += [
        "",
        "/* Paints the atlas into rgba (UiAtlasSide * UiAtlasSide * 4 bytes). */",
        "static void ui_art_build(uint8_t *rgba) {",
        "    for (size_t i = 0; i < (size_t)UiAtlasSide * UiAtlasSide * 4; ++i) rgba[i] = 0;",
        "    for (int c = 0; c < UiCellCount; ++c) {",
        "        const UiCell *cell = &ui_cells[c];",
        "        for (int y = 0; y < cell->h; ++y) {",
        "            const char *row = cell->rows[y];",
        "            for (int x = 0; x < cell->w; ++x) {",
        "                const uint8_t *colour = ui_palette[(unsigned char)row[x] & 127];",
        "                uint8_t *out = rgba + ((size_t)(cell->y + y) * UiAtlasSide + (size_t)(cell->x + x)) * 4;",
        "                out[0] = colour[0];",
        "                out[1] = colour[1];",
        "                out[2] = colour[2];",
        "                out[3] = colour[3];",
        "            }",
        "        }",
        "    }",
        "}",
        "",
    ]
    return "\n".join(out), items, cells


def write_png(path, pixels, scale=3):
    """The atlas at scale x on the Battle HUD canvas colour, for looking at the art."""
    side = SIDE * scale
    back = bytes.fromhex("0B1428")
    raw = bytearray()
    for y in range(side):
        raw.append(0)
        for x in range(side):
            at = ((y // scale) * SIDE + x // scale) * 4
            raw += pixels[at:at + 3] if pixels[at + 3] else back
    def chunk(kind, data):
        return struct.pack(">I", len(data)) + kind + data + struct.pack(">I", zlib.crc32(kind + data))
    png = b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", struct.pack(">IIBBBBB", side, side, 8, 2, 0, 0, 0))
    png += chunk(b"IDAT", zlib.compress(bytes(raw), 9)) + chunk(b"IEND", b"")
    Path(path).write_bytes(png)


def main():
    options = argparse.ArgumentParser(description=__doc__.split("\n\n")[0])
    options.add_argument("--check", action="store_true", help="fail when ui_art.h is out of date")
    options.add_argument("--png", help="also write a 3x preview of the atlas")
    options.add_argument("--dict", action="store_true", help="print dashboard.py's ATLAS table")
    chosen = options.parse_args()
    text, items, cells = header_text()
    if chosen.dict:
        print("ATLAS = {")
        line = "   "
        for name, _ in items:
            entry = f' "{name}": {cells[name]},'
            if len(line) + len(entry) > 100:
                print(line)
                line = "   "
            line += entry
        print(line)
        print("}")
        return 0
    if chosen.png:
        write_png(chosen.png, render(items, cells))
    if chosen.check:
        if not OUT.is_file() or OUT.read_bytes() != text.encode("ascii"):
            raise SystemExit("ui_art.h is out of date: run tools/ffpr/make_ui_art.py")
        return 0
    OUT.write_bytes(text.encode("ascii"))
    print(f"{OUT.name}: {len(items)} pictures")
    return 0


if __name__ == "__main__":
    sys.exit(main())
