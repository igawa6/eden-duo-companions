# SPDX-FileCopyrightText: Copyright 2026 montotech
# SPDX-License-Identifier: GPL-3.0-or-later
"""Draws the companion's own artwork (no game data): white masks the pages tint, plus the two
full-canvas backgrounds. Every picture is SVG rasterised by headless Chrome, so the shapes stay
crisp at the size each widget draws them.

    python3 assets.py <out dir>
"""
import base64, html, json, math, os, re, subprocess, sys, tempfile

CHROME = os.environ.get('CHROME', '/Applications/Google Chrome.app/Contents/MacOS/Google Chrome')   # any Chrome or Chromium
W = 'fill="#fff"'
S = 'fill="none" stroke="#fff"'


def svg(w, h, body):
    return f'<svg xmlns="http://www.w3.org/2000/svg" width="{w}" height="{h}" viewBox="0 0 {w} {h}">{body}</svg>'


def clipped(w, h, c, inset=0):
    i = inset
    return f'{c+i},{i} {w-i},{i} {w-i},{h-c-i} {w-c-i},{h-i} {i},{h-i} {i},{c+i}'


def hexagon(cx, cy, r):
    return ' '.join(f'{cx + r * math.cos(math.radians(60 * k + 30)):.2f},{cy + r * math.sin(math.radians(60 * k + 30)):.2f}' for k in range(6))


A = {}
# Panels: a 9-slice fill and outline with the clipped top-left / bottom-right corners of the game's
# panels (slice insets 20 px in the manifest).
A['panel_fill'] = svg(64, 64, f'<polygon points="{clipped(64, 64, 16)}" {W}/>')
A['panel_line'] = svg(64, 64, f'<polygon points="{clipped(64, 64, 16, 1)}" {S} stroke-width="2"/>')
A['panel_line_bold'] = svg(64, 64, f'<polygon points="{clipped(64, 64, 16, 1.5)}" {S} stroke-width="3"/>')
# Selection brackets (9-slice, insets 24).
A['brackets'] = svg(64, 64, ''.join(
    f'<polyline points="{a}" {S} stroke-width="4" stroke-linecap="square"/>' for a in
    ('2,22 2,2 22,2', '42,2 62,2 62,22', '2,42 2,62 22,62', '42,62 62,62 62,42')))
# Small parts.
A['pip_hp'] = svg(28, 14, f'<polygon points="5,0 28,0 23,14 0,14" {W}/>')
# a shield point: an upright hexagon, pointed top and bottom with its corners rounded, the shape of the game's shield pips
# beside an enemy's health (montotech, 1.0.7: not an egg, not an oval; drawn here to that shape)
A['pip_sh'] = svg(20, 30, '<polygon points="10,3 17,10 17,20 10,27 3,20 3,10" fill="#FFFFFF" stroke="#FFFFFF" stroke-width="4" '
                          'stroke-linejoin="round"/>')
# the slash over a shredded armor hexagon (on pip_sh's frame, inside the hexagon), as the game marks the armor a shot shreds (1.1.2; level, 1.1.3: montotech)
A['pip_sh_slash'] = svg(20, 30, '<line x1="5" y1="15" x2="15" y2="15" stroke="#FFFFFF" stroke-width="2.5" stroke-linecap="round"/>')
A['pip_ammo'] = svg(14, 12, f'<polygon points="4,0 14,0 10,12 0,12" {W}/>')
# the shot panel's clip (0.4.12): flat rectangles in one strip, as the game's ammo bar under the gun; a thin edge drawn over them
A['pip_clip'] = svg(34, 14, f'<rect x="0" y="0" width="34" height="14" {W}/>')
A['pip_clip_line'] = svg(34, 14, f'<rect x="0.75" y="0.75" width="32.5" height="12.5" {S} stroke-width="1.5"/>')
A['pip_ap'] = svg(22, 22, f'<polygon points="11,1 21,11 11,21 1,11" {W}/>')
A['pip_ap_line'] = svg(22, 22, f'<polygon points="11,2 20,11 11,20 2,11" {S} stroke-width="2.5"/>')
A['hex_fill'] = svg(96, 96, f'<polygon points="{hexagon(48, 48, 46)}" {W}/>')
A['hex_line'] = svg(96, 96, f'<polygon points="{hexagon(48, 48, 44.5)}" {S} stroke-width="3"/>')
A['tri'] = svg(32, 32, f'<polygon points="16,2 30,28 2,28" {W}/>')
A['tri_dn'] = svg(32, 32, f'<polygon points="2,4 30,4 16,30" {W}/>')   # pointing down: the armory's sort order (montotech, 1.0.5)
A['tri_line'] = svg(32, 32, f'<polygon points="16,4 28.5,27 3.5,27" {S} stroke-width="3"/>')
A['dia'] = svg(28, 28, f'<polygon points="14,1 27,14 14,27 1,14" {W}/>')
A['ring'] = svg(64, 64, f'<circle cx="32" cy="32" r="29" {S} stroke-width="2.5" stroke-dasharray="6 5"/>')
A['bar_accent'] = svg(8, 40, f'<rect width="6" height="40" {W}/>')
# a list's "more below" fade (0.4.11): clear at the top to solid at the bottom; and a line that glows in the middle
A['grad_v'] = svg(8, 256, '<defs><linearGradient id="g" x2="0" y2="1"><stop offset="0" stop-color="#fff" stop-opacity="0"/><stop offset="1" stop-color="#fff"/></linearGradient></defs><rect width="8" height="256" fill="url(#g)"/>')
A['grad_h_mid'] = svg(256, 8, '<defs><linearGradient id="g"><stop offset="0" stop-color="#fff" stop-opacity="0"/><stop offset=".5" stop-color="#fff"/><stop offset="1" stop-color="#fff" stop-opacity="0"/></linearGradient></defs><rect width="256" height="8" fill="url(#g)"/>')
A['grad_h'] = svg(256, 8, '<defs><linearGradient id="g"><stop offset="0" stop-color="#fff"/><stop offset="1" stop-color="#fff" stop-opacity="0"/></linearGradient></defs><rect width="256" height="8" fill="url(#g)"/>')
A['eye'] = svg(48, 32, f'<path d="M3 16 Q24 -4 45 16 Q24 36 3 16Z" {S} stroke-width="3.5"/><circle cx="24" cy="16" r="6" {W}/>')
A['end_turn'] = svg(160, 120, f'<polygon points="{clipped(160, 120, 18)}" {W}/>')


# Rank insignia, 0 (rookie) .. 7 (colonel): chevrons, then bars and stars, all one colour.
def chev(y): return f'<polyline points="6,{y+12} 24,{y} 42,{y+12}" {S} stroke-width="5" stroke-linejoin="miter"/>'
def star(cx, cy, r):
    pts = []
    for k in range(10):
        rr = r if k % 2 == 0 else r * 0.45
        a = math.radians(-90 + 36 * k)
        pts.append(f'{cx + rr * math.cos(a):.1f},{cy + rr * math.sin(a):.1f}')
    return f'<polygon points="{" ".join(pts)}" {W}/>'
RANKS = [
    '<rect x="16" y="22" width="16" height="5" fill="#fff"/>',
    chev(18),
    chev(10) + chev(24),
    chev(4) + chev(16) + chev(28),
    '<rect x="8" y="16" width="32" height="7" fill="#fff"/>',
    '<rect x="8" y="10" width="32" height="7" fill="#fff"/><rect x="8" y="24" width="32" height="7" fill="#fff"/>',
    star(24, 24, 15),
    star(13, 24, 11) + star(35, 24, 11),
]
for k, body in enumerate(RANKS): A[f'rank_{k}'] = svg(48, 48, body)

# Ability glyphs, 64x64 white: drawn for the abilities a squad uses most; the rest get the
# generic burst. The module names the glyph for each ability (AbilityIcon in xcom_module.cpp).
G = {
    'shot': f'<circle cx="32" cy="32" r="20" {S} stroke-width="4"/><circle cx="32" cy="32" r="5" {W}/>'
            + ''.join(f'<line x1="{32+dx*10}" y1="{32+dy*10}" x2="{32+dx*28}" y2="{32+dy*28}" stroke="#fff" stroke-width="4"/>' for dx, dy in ((1, 0), (-1, 0), (0, 1), (0, -1))),
    'overwatch': f'<path d="M6 32 Q32 6 58 32 Q32 58 6 32Z" {S} stroke-width="4.5"/><circle cx="32" cy="32" r="9" {W}/>',
    'reload': f'<path d="M48 22 A20 20 0 1 0 52 36" {S} stroke-width="5"/><polygon points="40,12 56,20 42,30" {W}/>',
    'hunker': f'<path d="M32 6 L54 14 L54 32 Q54 50 32 58 Q10 50 10 32 L10 14Z" {S} stroke-width="4.5"/><path d="M32 18 V46 M20 32 H44" stroke="#fff" stroke-width="5"/>',
    'grenade': f'<circle cx="30" cy="38" r="16" {S} stroke-width="4.5"/><rect x="24" y="14" width="14" height="9" {W}/><path d="M38 16 Q50 8 54 18" {S} stroke-width="3.5"/>',
    'evac': f'<path d="M32 54 V16 M18 30 L32 14 L46 30" {S} stroke-width="5"/><path d="M12 56 H52" stroke="#fff" stroke-width="4"/>',
    'hack': f'<rect x="12" y="14" width="40" height="28" {S} stroke-width="4"/><path d="M24 50 H40 M32 42 V50" stroke="#fff" stroke-width="4"/><path d="M22 24 L28 28 L22 32 M32 33 H42" {S} stroke-width="3.5"/>',
    'interact': f'<path d="M24 34 V14 Q24 10 28 10 Q32 10 32 14 V30 M32 28 Q32 24 36 24 Q40 24 40 28 V32 M40 30 Q40 27 44 27 Q48 27 48 31 V44 Q48 56 36 56 H32 Q24 56 18 46 L14 38 Q12 34 16 33 Q20 32 24 38" {S} stroke-width="3.5" stroke-linejoin="round"/>',
    'loot': f'<rect x="10" y="24" width="44" height="28" {S} stroke-width="4"/><path d="M10 34 H54 M26 24 V16 H38 V24" {S} stroke-width="4"/>',
    'medikit': f'<rect x="10" y="10" width="44" height="44" rx="6" {S} stroke-width="4"/><path d="M32 20 V44 M20 32 H44" stroke="#fff" stroke-width="7"/>',
    'slash': f'<path d="M14 50 L46 14 L52 12 L50 18 L18 54Z" {W}/><path d="M12 42 L22 52 M8 56 L14 50" stroke="#fff" stroke-width="5"/>',
    'pistol': f'<path d="M8 22 H54 V32 H30 L26 52 H14 L18 32 H8Z" {W}/>',
    'skyranger': f'<path d="M32 10 L40 30 L58 36 L40 40 L32 56 L24 40 L6 36 L24 30Z" {S} stroke-width="3.5" stroke-linejoin="round"/>',
    'carry': f'<circle cx="32" cy="14" r="7" {W}/><path d="M18 30 H46 M32 22 V40 L22 56 M32 40 L42 56" {S} stroke-width="5"/>',
    'subdue': f'<circle cx="32" cy="32" r="22" {S} stroke-width="4"/><path d="M18 46 L46 18" stroke="#fff" stroke-width="5"/>',
    'revive': f'<path d="M32 54 L10 32 Q2 20 14 12 Q24 8 32 20 Q40 8 50 12 Q62 20 54 32Z" {S} stroke-width="4"/><path d="M32 24 V42 M23 33 H41" stroke="#fff" stroke-width="5"/>',
    'conceal': f'<path d="M6 32 Q32 8 58 32 Q32 56 6 32Z" {S} stroke-width="4"/><path d="M12 52 L52 12" stroke="#fff" stroke-width="5"/>',
    'psi': f'<circle cx="32" cy="32" r="8" {W}/>' + ''.join(f'<path d="M{32+r} 32 A{r} {r} 0 0 0 {32-r} 32" {S} stroke-width="3.5"/>' for r in (16, 24)),
    'generic': ''.join(f'<line x1="32" y1="32" x2="{32+26*math.cos(math.radians(a)):.1f}" y2="{32+26*math.sin(math.radians(a)):.1f}" stroke="#fff" stroke-width="5"/>' for a in range(0, 360, 45)) + f'<circle cx="32" cy="32" r="10" {W}/>',
}
for k, body in G.items(): A[f'ab_{k}'] = svg(64, 64, body)

# A soft disc behind the class emblem.
A['soldier_glow'] = svg(120, 120, '<defs><radialGradient id="r"><stop offset="0" stop-color="#fff" stop-opacity=".9"/>'
                         '<stop offset="1" stop-color="#fff" stop-opacity="0"/></radialGradient></defs><circle cx="60" cy="56" r="58" fill="url(#r)"/>')
# Cover: a shield outline, its full fill, and its left half (half cover).
SHIELD = 'M20 2 L37 8 L37 22 C37 34 29 41 20 46 C11 41 3 34 3 22 L3 8 Z'
A['shield_fill'] = svg(40, 48, f'<path d="{SHIELD}" {W}/>')
A['shield_line'] = svg(40, 48, f'<path d="{SHIELD}" {S} stroke-width="3" stroke-linejoin="round"/>')
A['shield_half'] = svg(40, 48, f'<defs><clipPath id="c"><rect width="20" height="48"/></clipPath></defs><path d="{SHIELD}" {W} clip-path="url(#c)"/>')
# An enemy's head (target icon): a domed head with two eye slits cut out.
A['alien_head'] = svg(32, 32, '<path fill-rule="evenodd" fill="#fff" d="M16 2 C7 2 3 9 3 15 C3 22 9 29 16 30 C23 29 29 22 29 15 C29 9 25 2 16 2 Z '
                              'M7 14 L14 17 L13 20 L7 18 Z M25 14 L18 17 L19 20 L25 18 Z"/>')
# Banner chevrons (the shot panel's name plate), pointing right; the left ones are drawn mirrored.
A['chev_r'] = svg(48, 24, ''.join(f'<polyline points="{x},3 {x+9},12 {x},21" {S} stroke-width="4"/>' for x in (4, 18, 32)))
A['chev_l'] = svg(48, 24, ''.join(f'<polyline points="{x+9},3 {x},12 {x+9},21" {S} stroke-width="4"/>' for x in (6, 20, 34)))
# one chevron, for the ability row's left edge: the gap between the panel's border and the first tile is about 17 px (montotech, 1.0.0)
A['chev_l1'] = svg(16, 24, f'<polyline points="12,3 3,12 12,21" {S} stroke-width="4"/>')
A['chev_r1'] = svg(16, 24, f'<polyline points="4,3 13,12 4,21" {S} stroke-width="4"/>')   # its mirror, the right edge (montotech, 1.0.0)
# Button prompt badge (a controller button's letter sits on it).
A['btn'] = svg(40, 40, f'<circle cx="20" cy="20" r="18" {W}/>')
# the Avenger's departments (own drawings): research a conical flask, engineering a wrench, the Geoscape a globe, the armory a rifle
# sight, command a star; plus a clock
A['dep_research'] = svg(48, 48, f'<path d="M18 4 H30 M20 4 V18 L8 40 Q7 44 11 44 H37 Q41 44 40 40 L28 18 V4" {S} stroke-width="3.5" stroke-linejoin="round"/>'
                                f'<path d="M14 31 H34 L39 40 Q40 42 37 42 H11 Q8 42 9 40 Z" {W}/>')
A['dep_engineering'] = svg(48, 48, f'<path d="M30 6 A11 11 0 0 0 20 20 L6 34 A5 5 0 0 0 14 42 L28 28 A11 11 0 0 0 42 18 L35 22 L28 20 L26 13 Z" {W}/>')
A['dep_geoscape'] = svg(48, 48, f'<circle cx="24" cy="24" r="19" {S} stroke-width="3.5"/><ellipse cx="24" cy="24" rx="8" ry="19" {S} stroke-width="3"/>'
                                f'<path d="M6 18 H42 M6 30 H42" {S} stroke-width="3"/>')
A['dep_armory'] = svg(48, 48, f'<circle cx="24" cy="24" r="14" {S} stroke-width="3.5"/><path d="M24 3 V15 M24 33 V45 M3 24 H15 M33 24 H45" {S} stroke-width="3.5"/>'
                              f'<circle cx="24" cy="24" r="3.5" {W}/>')
A['dep_command'] = svg(48, 48, f'<polygon points="24,3 29.5,17.5 45,18 33,28 37,43 24,34.5 11,43 15,28 3,18 18.5,17.5" {W}/>')
A['clock'] = svg(48, 48, f'<circle cx="24" cy="24" r="19" {S} stroke-width="3.5"/><path d="M24 12 V24 L32 29" {S} stroke-width="3.5" stroke-linecap="round"/>')

A['btn_line'] = svg(40, 40, f'<circle cx="20" cy="20" r="17" {S} stroke-width="3"/>')

# Class emblems (the squad cards' and the stats page's portrait spot): one glyph per soldier class, drawn for the companion,
# 96x96 white. The module names the emblem from the class template (ClassEmblem in xcom_module.cpp).
def sw(w): return f'fill="none" stroke="#fff" stroke-width="{w}" stroke-linecap="round" stroke-linejoin="round"'
E = {
    'rookie': f'<polyline points="22,58 48,34 74,58" {sw(9)}/><polyline points="22,76 48,52 74,76" {sw(9)} opacity=".45"/>',
    'ranger': f'<path d="M48 8 L56 20 L56 62 L40 62 L40 20 Z" {W}/><rect x="28" y="64" width="40" height="7" rx="2" {W}/>'
              f'<rect x="44" y="71" width="8" height="15" {W}/><circle cx="48" cy="89" r="5" {W}/>',
    'specialist': f'<circle cx="48" cy="50" r="13" {W}/>' + ''.join(
        f'<line x1="48" y1="50" x2="{48 + 26 * math.cos(math.radians(a)):.1f}" y2="{50 + 26 * math.sin(math.radians(a)):.1f}" {sw(5)}/>'
        f'<ellipse cx="{48 + 30 * math.cos(math.radians(a)):.1f}" cy="{50 + 30 * math.sin(math.radians(a)):.1f}" rx="13" ry="4" {W}/>'
        for a in (45, 135, 225, 315)),
    'sharpshooter': f'<circle cx="48" cy="48" r="30" {sw(5)}/><circle cx="48" cy="48" r="16" {sw(4)}/><circle cx="48" cy="48" r="4" {W}/>'
                    + ''.join(f'<line x1="{48 + dx * 20}" y1="{48 + dy * 20}" x2="{48 + dx * 42}" y2="{48 + dy * 42}" {sw(5)}/>'
                              for dx, dy in ((1, 0), (-1, 0), (0, 1), (0, -1))),
    'psi': f'<path d="M10 48 Q48 10 86 48 Q48 86 10 48 Z" {sw(6)}/>'
           '<path fill-rule="evenodd" fill="#fff" d="M36 48 A12 12 0 1 0 60 48 A12 12 0 1 0 36 48 Z M43 48 A5 5 0 1 1 53 48 A5 5 0 1 1 43 48 Z"/>'
           f'<path d="M48 4 L48 18 M48 78 L48 92" {sw(5)}/>',
    'skirmisher': f'<path d="M48 88 L48 30" {sw(7)}/><path d="M28 40 L48 12 L68 40" {sw(7)}/><path d="M34 58 L48 46 L62 58" {sw(6)}/>',
    'templar': f'<path d="M48 6 L64 40 L48 90 L32 40 Z" {W}/><path d="M18 50 L32 40 M78 50 L64 40" {sw(6)}/>',
    'spark': '<path fill-rule="evenodd" fill="#fff" d="M30 24 H66 Q76 24 76 34 V58 Q76 68 66 68 H30 Q20 68 20 58 V34 Q20 24 30 24 Z M33 38 H63 V48 H33 Z"/>'
             f'<rect x="34" y="72" width="28" height="14" rx="3" {W}/>',
    'other': star(48, 48, 36),
}
for k, body in E.items():
    A[f'cls_{k}'] = svg(96, 96, body)

# Map board background: a fine grid with a soft edge (tinted at draw time).
A['grid'] = svg(52, 52, '<path d="M52 0H0V52" fill="none" stroke="#fff" stroke-width="1.5"/>')
A['scan'] = svg(4, 4, '<rect width="4" height="1.3" fill="#fff"/>')


# ---- 0.4.0 ------------------------------------------------------------------------------------------------------------------
# Square tiles (the ability bar and the gear rows): fill and a 2 px outline, 9-slice insets 6.
def plate(w, h, c, i=0):   # clipped top-right / bottom-left corners (the ability tiles)
    return f'{i},{i} {w-c-i},{i} {w-i},{c+i} {w-i},{h-i} {c+i},{h-i} {i},{h-c-i}'
A['plate_fill'] = svg(48, 48, f'<polygon points="{plate(48, 48, 12)}" {W}/>')
A['plate_line'] = svg(48, 48, f'<polygon points="{plate(48, 48, 12, 1.5)}" {S} stroke-width="3" stroke-linejoin="miter"/>')
A['sq_fill'] = svg(24, 24, f'<rect width="24" height="24" {W}/>')
A['sq_line'] = svg(24, 24, f'<rect x="1" y="1" width="22" height="22" {S} stroke-width="2"/>')
# The objective marker: a diamond with a centre and four ticks (map and banner).
A['objective'] = svg(64, 64, f'<polygon points="32,8 56,32 32,56 8,32" {S} stroke-width="5"/><polygon points="32,22 42,32 32,42 22,32" {W}/>'
                     + ''.join(f'<line x1="{a}" y1="{b}" x2="{c}" y2="{d}" stroke="#fff" stroke-width="5"/>'
                               for a, b, c, d in ((32, 0, 32, 6), (32, 58, 32, 64), (0, 32, 6, 32), (58, 32, 64, 32))))

# Ability glyphs, redrawn solid (white shapes with cut-outs, as the game's own icon set is drawn), 64x64.
def cut(d): return f'<path fill-rule="evenodd" fill="#fff" d="{d}"/>'
def ring(cx, cy, r1, r2):
    return (f'M{cx - r1} {cy} A{r1} {r1} 0 1 0 {cx + r1} {cy} A{r1} {r1} 0 1 0 {cx - r1} {cy} Z '
            f'M{cx - r2} {cy} A{r2} {r2} 0 1 1 {cx + r2} {cy} A{r2} {r2} 0 1 1 {cx - r2} {cy} Z')
G2 = {
    'shot': cut(ring(32, 32, 22, 15)) + f'<rect x="29" y="2" width="6" height="18" {W}/><rect x="29" y="44" width="6" height="18" {W}/>'
            f'<rect x="2" y="29" width="18" height="6" {W}/><rect x="44" y="29" width="18" height="6" {W}/>',
    # overwatch: a thin-lidded almond eye with a large iris ring nearly meeting the lids, an open centre
    'overwatch': cut('M2 32 Q32 -2 62 32 Q32 66 2 32 Z M8.5 32 Q32 4.5 55.5 32 Q32 59.5 8.5 32 Z') + cut(ring(32, 32, 13.5, 8)),
    'reload': cut('M32 8 A24 24 0 0 1 55 26 L62 26 L50 40 L38 26 L45 26 A14 14 0 0 0 32 18 Z')
              + cut('M32 56 A24 24 0 0 1 9 38 L2 38 L14 24 L26 38 L19 38 A14 14 0 0 0 32 46 Z'),
    # hunker: a solid shield inside a thin outline of the same shape, a gap between them
    'hunker': cut('M32 2 L58 10 L58 30 Q58 51 32 62 Q6 51 6 30 L6 10 Z M32 6.5 L54 13.2 L54 30 Q54 48 32 57.6 Q10 48 10 30 L10 13.2 Z')
              + cut('M32 11 L50 16.5 L50 30 Q50 45 32 53 Q14 45 14 30 L14 16.5 Z'),
    # grenade: a slim egg-shaped body tilted back, the fuse cap on top, the spoon lever running down its left side and the pull ring off the cap
    'grenade': '<g transform="rotate(-28 32 36)">'
               + f'<rect x="20" y="22" width="24" height="40" rx="12" {W}/><rect x="25" y="15" width="14" height="6" rx="1" {W}/>'
               + cut('M25 15 L19 17 C13 20 12 30 13 46 L17 46 C17 32 17 24 22 21 L26 20 Z')
               + '<circle cx="46.2" cy="15" r="6" fill="none" stroke="#fff" stroke-width="3.5"/></g>',
    'medikit': cut('M8 8 H56 V56 H8 Z M27 16 V27 H16 V37 H27 V48 H37 V37 H48 V27 H37 V16 Z'),
    'hack': cut('M6 10 H58 V44 H6 Z M12 16 V38 H52 V16 Z') + cut('M18 22 L28 27 L18 32 Z') + f'<rect x="31" y="30" width="14" height="4" {W}/>'
            f'<rect x="22" y="48" width="20" height="6" {W}/>',
    # sword: a straight double-edged blade with a point and a fuller, crossguard, wrapped grip and round pommel, drawn upright then turned 45 degrees
    'slash': '<g transform="rotate(45 32 32)">'
             + cut('M32 -4 L37 4 L37 40 L27 40 L27 4 Z M31 6 L33 6 L33 37 L31 37 Z')
             + f'<rect x="19" y="40" width="26" height="5" rx="1.5" {W}/><rect x="29" y="45" width="6" height="13" {W}/>'
             + ''.join(f'<rect x="28" y="{y}" width="8" height="2" {W}/>' for y in (47, 51, 55))
             + f'<circle cx="32" cy="62" r="4" {W}/></g>',
    # carry (the game's idea: a figure with a lift arrow, drawn fresh): a full front-on soldier bust, the up arrow in front of its right side
    # with a thin even gap cut around it (mask: the arrow's outline stroked wide)
    'carry': '<mask id="cm"><rect width="64" height="64" fill="#fff"/><path d="M47 22 L63 40 L54 40 L54 62 L40 62 L40 40 L31 40 Z" fill="#000" stroke="#000" stroke-width="6" stroke-linejoin="miter"/></mask>'
             + '<g mask="url(#cm)">' + f'<circle cx="23" cy="15" r="10" {W}/>' + cut('M3 62 L3 44 C3 33 11 28 23 28 C35 28 43 33 43 44 L43 62 Z') + '</g>'
             + cut('M47 22 L63 40 L54 40 L54 62 L40 62 L40 40 L31 40 Z'),
    # loot: a grabbing hand drawn from montotech's own hand (photo reference), turned to reach down from the top-left as the game's does: the back of the hand rising to the
    # knuckles, fingers running out to the right and dipping at the tips, the thumb hanging from the base of the palm, a wide arch between them; the stacked fingertips give the tip three small steps (no finger lines)
    'loot': '<g transform="translate(4 4) rotate(32 32 32)"><g>' + cut('M-34.0 17.9 C-26.4 14.6 1.6 13.9 11.5 12.4 C21.5 10.8 21.7 9.2 25.6 8.5 C29.5 7.9 32.4 8.1 35.2 8.5 C38.0 9.0 40.2 10.0 42.2 11.1 C44.3 12.2 45.7 13.8 47.4 15.4 C49.1 16.9 51.0 18.9 52.5 20.5 C54.0 22.0 55.4 23.3 56.3 24.7 C57.2 26.2 57.6 28.0 57.9 29.0 C58.2 30.0 58.5 30.0 58.2 30.5 C58.0 31.1 57.1 31.9 56.4 32.1 C55.8 32.2 54.7 31.2 54.5 31.4 C54.4 31.6 55.6 32.9 55.4 33.5 C55.3 34.0 54.3 34.5 53.6 34.5 C53.0 34.4 51.9 33.2 51.6 33.1 C51.3 33.0 52.1 33.7 51.8 34.0 C51.6 34.2 50.8 34.6 50.3 34.5 C49.8 34.4 49.2 33.6 48.8 33.3 C48.3 32.9 48.4 33.1 47.7 32.4 C46.9 31.7 45.5 30.3 44.2 29.0 C42.8 27.7 41.3 25.8 39.7 24.7 C38.1 23.7 36.2 22.9 34.6 22.6 C33.0 22.3 31.4 22.4 30.1 23.0 C28.8 23.7 27.7 25.0 26.9 26.5 C26.0 27.9 25.3 29.9 25.0 31.6 C24.6 33.3 24.6 35.1 25.0 36.7 C25.3 38.3 25.7 39.6 26.9 41.0 C28.1 42.3 30.5 43.5 32.0 44.8 C33.5 46.1 35.2 47.4 36.2 48.6 C37.1 49.9 37.7 51.3 37.8 52.5 C37.8 53.7 37.2 55.3 36.5 55.9 C35.7 56.5 34.8 56.8 33.3 56.3 C31.8 55.8 29.5 54.3 27.5 52.9 C25.5 51.6 23.4 50.1 21.1 48.2 C18.9 46.3 16.5 43.6 14.1 41.4 C11.6 39.2 14.4 36.6 6.4 35.0 C-1.6 33.4 -27.3 34.8 -34.0 32.0 Z') + '</g></g>',
    # evac: three chevrons rising out of a marked landing zone
    'evac': cut('M8 52 A24 8 0 1 0 56 52 A24 8 0 1 0 8 52 Z M15 52 A17 4.5 0 1 1 49 52 A17 4.5 0 1 1 15 52 Z')
            + ''.join(f'<polygon points="16,{y + 10} 32,{y} 48,{y + 10} 48,{y + 17} 32,{y + 7} 16,{y + 17}" {W}/>' for y in (0, 13, 26)),   # clear of the ring (gap ~3 px at the chevrons' outer corners)
    # pistol: side view facing right: a long slide with rear grip serrations and a front sight, the frame and trigger guard below, an angled grip
    'pistol': cut('M3 13 H57 V11 H60 V13 H61 V25 H3 Z M7 16 V22 H9 V16 Z M11 16 V22 H13 V16 Z M15 16 V22 H17 V16 Z')
              + cut('M5 27 H50 V31.5 H41 C41 39.5 38.5 42.5 33 42.5 H29 L25.5 57.5 C25 59.8 23.6 61 21.3 61 H11 C8.4 61 7.2 59.3 7.8 56.8 L11.4 41 C8.5 38 5 33.5 5 27 Z '
                    'M30 31.5 C30 37 31.8 39 35.5 39 C38 39 38.2 36.5 38.2 31.5 Z')
              + cut('M31.5 31.5 H34 C34 34 34 36 35.6 38 H33.2 C31.8 36.4 31.5 34 31.5 31.5 Z'),
    'generic': ''.join(f'<polygon points="32,32 {32 + 30 * math.cos(math.radians(a - 9)):.1f},{32 + 30 * math.sin(math.radians(a - 9)):.1f} '
                       f'{32 + 30 * math.cos(math.radians(a + 9)):.1f},{32 + 30 * math.sin(math.radians(a + 9)):.1f}" {W}/>'
                       for a in range(0, 360, 45)) + f'<circle cx="32" cy="32" r="10" {W}/>',
}
for k, body in G2.items(): A[f'ab_{k}'] = svg(64, 64, body)

# the button prompt's X (on the round key on the Overwatch tile): two square-ended strokes, wider than the font's condensed X
# the button prompt's X, as a font draws it: two strokes 3.2 px thick with flat (horizontal) ends, 16 x 18, about the share of
# the circle the game's own prompt letters take (montotech, 0.4.11: 14 px read narrow)
A['key_x'] = svg(16, 18, f'<polygon points="0,0 3.86,0 16,18 12.14,18" {W}/><polygon points="12.14,0 16,0 3.86,18 0,18" {W}/>')
# the Reload tile's Y, in the X's own strokes: 3.2 px thick, the same slant and flat ends, the arms meeting over a straight stem
A['key_y'] = svg(16, 18, f'<polygon points="0,0 3.86,0 8,6.14 12.14,0 16,0 9.6,9.5 9.6,18 6.4,18 6.4,9.5" {W}/>')
# 0.4.2 redraws: subdue, psionic ability, Grenadier and Reaper emblems (original drawings; the game's ideas only)
G2['subdue'] = (  # a clenched fist from the palm side (drawn from montotech's own fist): four curled fingers stacked on the right, tips tucked
    # against the palm, the thumb wrapped diagonally over the top two, the forearm running straight out in line with the fist; turned to punch upward from the bottom edge; impact lines around it
    '<mask id="sbm"><rect width="64" height="64" fill="#fff"/>'
    '<line x1="15" y1="17.5" x2="38" y2="31" stroke="#000" stroke-width="13.8" stroke-linecap="round"/>'
    '<line x1="15" y1="17.5" x2="38" y2="31" stroke="#fff" stroke-width="9" stroke-linecap="round"/>'
    '<rect width="23" height="64" fill="#fff"/>'
    '<path d="M36.5 37 Q31.5 40.75 36.5 44.5 M37.5 48 Q33 51.25 37.5 54.5" fill="none" stroke="#000" stroke-width="2"/></mask>'
    + '<g transform="translate(32 64) scale(.86) translate(-32 -64) translate(-3 1) rotate(-90 32 32)"><g mask="url(#sbm)">'
    + '<path fill="#fff" d="M0 25 C4 19 8 13.34 15 13.34 H35 V23.5 L33 30 V55 C29 56.5 25 56 21 55.5 L0 49 Z '
      'M34.08 13.34 H44.92 A5.08 5.08 0 0 1 44.92 23.5 H34.08 A5.08 5.08 0 0 1 34.08 13.34 Z"/>'
    + ''.join(f'<rect x="{x}" y="{y}" width="{w}" height="{h}" rx="{h / 2}" {W}/>'
              for x, y, w, h in ((29, 25, 24, 9.5), (29, 36, 25, 9.5), (30.5, 47, 21, 8.5)))
    + '</g>'
    + '<line x1="15" y1="17.5" x2="38" y2="31" stroke="#fff" stroke-width="9" stroke-linecap="round"/></g>'
    + ''.join(f'<line x1="{a}" y1="{b}" x2="{c}" y2="{d}" stroke="#fff" stroke-width="4" stroke-linecap="round"/>'
              for a, b, c, d in ((32, 5, 32, 11), (15, 8, 18.5, 12), (49, 8, 45.5, 12), (3, 23.5, 8, 25.5), (61, 23.5, 56, 25.5))))
G2['psi'] = (  # a head in profile, facing right, a spiral turning in the mind
    '<mask id="psm"><rect width="64" height="64" fill="#fff"/>'
    f'<polyline points="32.0,23.8 32.3,23.7 32.6,23.6 32.9,23.7 33.2,23.8 33.6,24.0 33.9,24.3 34.1,24.6 34.3,25.1 34.3,25.5 34.3,26.1 34.2,26.6 33.9,27.1 33.5,27.5 33.0,27.9 32.5,28.2 31.8,28.3 31.1,28.4 30.4,28.2 29.7,28.0 29.1,27.5 28.5,27.0 28.1,26.3 27.8,25.5 27.6,24.6 27.6,23.7 27.9,22.8 28.3,21.9 28.9,21.2 29.6,20.5 30.5,20.0 31.6,19.7 32.6,19.6 33.7,19.7 34.8,20.0 35.9,20.6 36.8,21.3 37.5,22.3 38.1,23.4 38.4,24.7 38.5,26.0 38.3,27.3 37.8,28.5 37.1,29.7 36.1,30.7 35.0,31.6 33.6,32.2 32.2,32.5 30.7,32.5 29.2,32.2 27.7,31.6 26.4,30.7 25.3,29.6 24.4,28.2 23.7,26.6 23.4,25.0 23.5,23.2 23.9,21.5 24.6,19.9 25.7,18.5 27.1,17.2 28.6,16.3 30.4,15.6 32.3,15.4 34.3,15.5 36.2,16.0 37.9,16.9 39.5,18.2 40.8,19.7 41.8,21.6 42.5,23.6 42.7,25.7 42.5,27.8" fill="none" stroke="#000" stroke-width="3" stroke-linecap="round" stroke-linejoin="round"/></mask>'
    + '<g mask="url(#psm)">' + cut('M30 7 C42 7 51 15 52 27 L56.5 35.5 L52.5 37 C52.5 41 52.5 43 50.5 45 C49 48.5 46 49.5 42 48.5 L41 58 H21 L21.5 47 C15 42 11.5 35 11.5 27 C11.5 15 19 7 30 7 Z') + '</g>')
# conceal: a broad round hood seen front-on, its brow low over the face; the face inside drawn dimmer than the hood (partial opacity, so it stays
# dimmer after tinting): a lighter upper face with two slanted almond eye holes, the lower face behind a darker mask whose top edge rises to a slight point over the nose (no gap between them) (the game's idea, drawn fresh)
G2['conceal'] = (cut('M32 7 C18.5 7 10.5 16 10.5 29 C10.5 37 11.2 44 13 49.5 C14.2 53.5 10.5 57.5 5.5 61 H58.5 C53.5 57.5 49.8 53.5 51 49.5 C52.8 44 53.5 37 53.5 29 C53.5 16 45.5 7 32 7 Z '
                     'M32 26.5 C21.5 26.5 15 31 15 38.5 C15 47 19 54 23.8 61 H40.2 C45 54 49 47 49 38.5 C49 31 42.5 26.5 32 26.5 Z')
                 + '<clipPath id="ccf"><path d="M32 29 C23.3 29 17.5 33 17.5 38.5 C17.5 46.5 21.5 53 25.6 61 H38.4 C42.5 53 46.5 46.5 46.5 38.5 C46.5 33 40.7 29 32 29 Z"/></clipPath><g clip-path="url(#ccf)">'
                 + '<mask id="cce"><rect width="64" height="64" fill="#fff"/><path d="M20 38 Q25 33.8 30 38 Q25 42.2 20 38 Z" transform="rotate(14 25 38)" fill="#000"/><path d="M34 38 Q39 33.8 44 38 Q39 42.2 34 38 Z" transform="rotate(-14 39 38)" fill="#000"/></mask>'
                 + '<path fill="#fff" fill-opacity=".6" mask="url(#cce)" d="M0 0 H64 V45 L32 41.5 L0 45 Z"/>'
                 + '<path fill="#fff" fill-opacity=".3" d="M0 45 L32 41.5 L64 45 V64 H0 Z"/></g>')
for k in ('subdue', 'psi', 'conceal'): A[f'ab_{k}'] = svg(64, 64, G2[k])
# claymore (montotech, 0.4.14): a directional mine seen from the front: a tall slab bowed toward the viewer, two fuze wells on top, the
# lettering on its face as two cut lines, standing on two pairs of crossed scissor legs (the game's idea, drawn fresh)
G2['claymore'] = (cut('M5 17 Q32 6 59 17 L59 45 Q32 34 5 45 Z '
                      'M14 22.5 Q32 16 50 22.5 L50 25.5 Q32 19 14 25.5 Z M19 30 Q32 25.5 45 30 L45 33 Q32 28.5 19 33 Z')
                  + f'<rect x="15" y="5" width="8" height="8" rx="1.5" {W}/><rect x="41" y="5" width="8" height="8" rx="1.5" {W}/>'
                  + ''.join(f'<line x1="{a}" y1="{b}" x2="{c}" y2="{d}" stroke="#fff" stroke-width="3.6" stroke-linecap="round"/>'
                            for a, b, c, d in ((8, 42, 19, 61), (19, 41, 8, 61), (45, 41, 56, 61), (56, 42, 45, 61))))
A['ab_claymore'] = svg(64, 64, G2['claymore'])

# ---- 0.4.14: the rest of the soldiers' active abilities (montotech: "design icons for the other abilities we're missing"). Original
# drawings in the same solid white style; the module maps each ability template to one (xcom_module.cpp AbilityIcon)
def _ln(x1, y1, x2, y2, w=4, cap='round'):
    return f'<line x1="{x1}" y1="{y1}" x2="{x2}" y2="{y2}" stroke="#fff" stroke-width="{w}" stroke-linecap="{cap}"/>'
def _o(cx, cy, r, w=4): return f'<circle cx="{cx}" cy="{cy}" r="{r}" {S} stroke-width="{w}"/>'
def _c(cx, cy, r): return f'<circle cx="{cx}" cy="{cy}" r="{r}" {W}/>'
def _p(pts): return f'<polygon points="{pts}" {W}/>'
def _g(t, body): return f'<g transform="{t}">{body}</g>'
def _sp(d, w=4): return f'<path d="{d}" {S} stroke-width="{w}" stroke-linecap="round" stroke-linejoin="round"/>'
BOLT = 'M37 2 L13 36 H29 L24 62 L51 24 H35 Z'
def _bolt(t='', d=BOLT): return _g(t, cut(d)) if t else cut(d)
def _reticle(cx, cy, r, w=4, tick=6):
    return _o(cx, cy, r, w) + ''.join(_ln(*xy, w=w, cap='butt') for xy in
        ((cx, cy - r - tick, cx, cy - r + tick), (cx, cy + r - tick, cx, cy + r + tick), (cx - r - tick, cy, cx - r + tick, cy), (cx + r - tick, cy, cx + r + tick, cy)))
def _bullet(x, y, L, t):   # pointing right, its base at x
    return cut(f'M{x} {y - t / 2} H{x + L - t} Q{x + L + t * 0.2} {y} {x + L - t} {y + t / 2} H{x} Z')
def _gear(cx, cy, r, teeth=8, depth=6, hole=8):
    pts = []
    for k in range(teeth * 2):
        a0 = math.pi * 2 * k / (teeth * 2)
        rr = r if k % 2 == 0 else r - depth
        for da in (-0.17, 0.17):
            pts.append(f'{cx + rr * math.cos(a0 + da):.1f} {cy + rr * math.sin(a0 + da):.1f}')
    d = 'M' + ' L'.join(pts) + ' Z'
    return d + f' M{cx - hole} {cy} A{hole} {hole} 0 1 0 {cx + hole} {cy} A{hole} {hole} 0 1 0 {cx - hole} {cy} Z'
def _star(cx, cy, r1, r2, n=5, rot=-90):
    return ' '.join(f'{cx + (r1 if k % 2 == 0 else r2) * math.cos(math.radians(rot + 180 * k / n)):.1f},'
                    f'{cy + (r1 if k % 2 == 0 else r2) * math.sin(math.radians(rot + 180 * k / n)):.1f}' for k in range(2 * n))
SHIELD = 'M32 4 L56 11 L56 30 Q56 50 32 60 Q8 50 8 30 L8 11 Z'
SKULL = ('M32 6 C18 6 10 15 10 27 C10 35 14 40 19 42 V50 H45 V42 C50 40 54 35 54 27 C54 15 46 6 32 6 Z '
         'M15.5 28 A6.5 6.5 0 1 0 28.5 28 A6.5 6.5 0 1 0 15.5 28 Z M35.5 28 A6.5 6.5 0 1 0 48.5 28 A6.5 6.5 0 1 0 35.5 28 Z '
         'M32 34 L28.5 40.5 H35.5 Z M25.5 44 H28 V50 H25.5 Z M30.8 44 H33.2 V50 H30.8 Z M36 44 H38.5 V50 H36 Z')
FIGURE = 'M32 5 A9 9 0 1 0 32.01 5 Z'
def _figure(cx=32, top=6, s=1.0):   # a head and shoulders
    return _g(f'translate({cx} {top}) scale({s})', _c(0, 9, 9) + cut('M-20 50 V38 C-20 27 -12 22 0 22 C12 22 20 27 20 38 V50 Z'))
def _swap(t=''):
    body = cut('M6 15 H40 V6 L58 20 L40 34 V25 H6 Z') + cut('M58 49 H24 V58 L6 44 L24 30 V39 H58 Z')
    return _g(t, body) if t else body
G3 = {
    # Grenadier
    'suppression': _bullet(18, 16, 40, 9) + _bullet(10, 32, 40, 9) + _bullet(18, 48, 40, 9)
                   + _ln(4, 16, 12, 16, 3) + _ln(2, 48, 10, 48, 3),
    'hailofbullets': _g('rotate(40 32 32)', ''.join(_bullet(x, y, 26, 8) for x, y in ((4, 18), (4, 46), (24, 32), (34, 14), (34, 50)))),
    'rupture': _bullet(4, 32, 44, 16) + ''.join(_ln(50 + 9 * math.cos(math.radians(a)), 32 + 9 * math.sin(math.radians(a)),
                                                    50 + 14 * math.cos(math.radians(a)), 32 + 14 * math.sin(math.radians(a)), 3) for a in (-60, -25, 25, 60))
               + cut('M22 24 L27 31 L23 33 L29 40 L25 40 L19 33 L23 31 Z'),
    'demolition': cut('M4 60 V44 H20 V60 Z M23 60 V44 H41 V60 Z M44 60 V44 H60 V60 Z M4 41 V27 H12 V41 Z M15 41 V27 H33 V41 Z M36 41 V30 L46 27 V41 Z')
                  + _p('50,20 58,16 60,24 52,26') + _p('42,8 48,4 50,12') + _p('56,6 62,4 61,10'),
    # Sharpshooter
    'deadeye': cut(ring(32, 32, 28, 21)) + cut(ring(32, 32, 15, 9)) + _c(32, 32, 4.5),
    'faceoff': _reticle(32, 17, 9, 3.5, 5) + _reticle(16, 45, 9, 3.5, 5) + _reticle(48, 45, 9, 3.5, 5),
    'serial': _reticle(32, 32, 11, 4, 5) + _sp('M54 22 A24 24 0 1 0 56 36', 5) + _p('47,24 60,16 60,30'),
    'killzone': cut('M32 60 L4 12 Q32 -2 60 12 Z M32 50 L12 15 Q32 6 52 15 Z') + _c(32, 24, 5),
    'longwatch': cut('M6 32 Q32 8 58 32 Q32 56 6 32 Z M13 32 Q32 15 51 32 Q32 49 13 32 Z') + _c(32, 32, 7.5)
                 + _ln(32, 2, 32, 12, 4, 'butt') + _ln(32, 52, 32, 62, 4, 'butt'),
    # Ranger
    'runandgun': _p('6,10 24,10 46,32 24,54 6,54 28,32') + _p('30,10 44,10 62,32 44,54 30,54 48,32'),
    # Specialist (the gremlin's protocols)
    'aidprotocol': cut(SHIELD + ' M32 9.5 L51 15 L51 30 Q51 46.5 32 55 Q13 46.5 13 30 L13 15 Z')
                   + cut('M28 18 H36 V28 H46 V36 H36 V46 H28 V36 H18 V28 H28 Z'),
    'combatprotocol': cut('M32 4 A28 28 0 1 0 32.01 4 Z ' + 'M36 11 L19 36 H30 L26 54 L45 28 H34 Z'),
    'capacitor': _bolt('translate(16 16) scale(.5)') + ''.join(_ln(32 + 20 * math.cos(math.radians(a)), 32 + 20 * math.sin(math.radians(a)),
                                                                  32 + 30 * math.cos(math.radians(a)), 32 + 30 * math.sin(math.radians(a)), 4) for a in range(0, 360, 45)),
    'haywire': cut(_gear(32, 32, 29, 8, 7, 15)) + _bolt('translate(20.5 20.5) scale(.36)'),
    'revival': cut('M32 58 L9 34 C1 25 5 9 18 8 C25 8 30 13 32 17 C34 13 39 8 46 8 C59 9 63 25 55 34 Z '
                   'M10 30 H22 L26 22 L32 40 L36 30 H54 V34 H39 L35 46 L29 30 L25 34 H10 Z'),
    'scanning': _c(32, 54, 5) + ''.join(_sp(f'M{32 - r} {54 - r * 0.25} A{r} {r} 0 0 1 {32 + r} {54 - r * 0.25}', 4.5) for r in (14, 25, 36)),
    'restoration': cut('M27 4 H37 V16 H49 V26 H37 V38 H27 V26 H15 V16 H27 Z')
                   + ''.join(cut(f'M{x} {y} C{x + 4} {y + 6} {x + 6} {y + 9} {x + 6} {y + 12} A6 6 0 0 1 {x - 6} {y + 12} C{x - 6} {y + 9} {x - 4} {y + 6} {x} {y} Z')
                             for x, y in ((12, 38), (32, 44), (52, 38))),
    'battlescanner': cut(ring(32, 32, 28, 23)) + _ln(32, 9, 32, 55, 2.5, 'butt') + _ln(9, 32, 55, 32, 2.5, 'butt')
                     + cut('M32 32 L32 9 A23 23 0 0 1 52 20.5 Z') + _c(43, 42, 3.5),
    'remotestart': cut('M18 24 H46 V60 H18 Z M23 30 V40 H41 V30 Z') + _c(32, 50, 4) + _ln(40, 24, 40, 12, 3)
                   + _sp('M47 8 A9 9 0 0 1 47 20', 3) + _sp('M52 3 A16 16 0 0 1 52 25', 3),
    # Psi operative
    'amplify': cut('M32 2 L62 32 L32 62 L2 32 Z M32 10 L54 32 L32 54 L10 32 Z') + _p('32,15 46,31 37,31 37,47 27,47 27,31 18,31'),
    'inspire': _figure(32, 22, 0.8) + _ln(32, 3, 32, 12, 4) + _ln(14, 10, 19, 17, 4) + _ln(50, 10, 45, 17, 4),
    'fuse': _c(28, 40, 20) + _sp('M40 24 Q44 14 52 14', 4) + _p(_star(54, 12, 9, 4, 6, 0)),
    'voidrift': ''.join(f'<ellipse cx="32" cy="34" rx="{rx}" ry="{rx * 0.42:.1f}" {S} stroke-width="4" transform="rotate(-18 32 34)"/>'
                        for rx in (28, 18)) + _c(32, 34, 5) + _p('28,4 32,14 36,4'),
    'nulllance': _p('2,29 46,29 46,22 62,32 46,42 46,35 2,35') + _ln(6, 18, 30, 18, 3) + _ln(6, 46, 30, 46, 3),
    'stasis': cut('M32 2 L56 32 L32 62 L8 32 Z M32 11 L49 32 L32 53 L15 32 Z') + cut('M32 20 L42 32 L32 44 L22 32 Z'),
    # Reaper
    'reaper': _ln(14, 60, 40, 10, 5) + cut('M40 10 C50 2 62 8 62 22 C56 14 48 12 38 16 Z'),
    'banish': _reticle(32, 26, 15, 4, 6) + _c(20, 55, 4) + _c(32, 55, 4) + _c(44, 55, 4),
    'tranq': _g('rotate(-45 32 32)', cut('M24 28 H50 V36 H24 Z') + _p('50,30 62,32 50,34') + _p('8,22 24,28 24,36 8,42 14,32')),
    # Skirmisher
    'grapple': cut('M30 12 H34 V42 H30 Z') + _o(32, 8, 5, 3.5) + _sp('M12 30 Q14 50 32 50 Q50 50 52 30', 5)
               + _p('6,32 12,22 18,32') + _p('46,32 52,22 58,32'),
    'justice': _figure(44, 8, 0.62) + _sp('M44 46 V56 H12', 4.5) + _p('4,56 14,49 14,63') + _sp('M22 30 Q14 26 14 18', 4),
    'wrath': ''.join(_g(f'translate({dx} {dy})', _p('8,58 12,62 58,10 52,6')) for dx, dy in ((-8, 0), (2, 6), (12, 12))) ,
    'whiplash': _sp('M6 58 C22 58 12 30 30 30 C48 30 38 6 54 6', 4.5) + _bolt('translate(40 22) scale(.34)'),
    'battlelord': cut('M12 4 H52 V10 H12 Z M12 54 H52 V60 H12 Z') + _sp('M17 10 C17 24 30 27 30 32 C30 37 17 40 17 54 M47 10 C47 24 34 27 34 32 C34 37 47 40 47 54', 3.5)
                  + _p('24,20 40,20 32,29') + _p('32,36 42,52 22,52'),
    # Templar
    'rend': cut('M10 54 C10 26 28 6 58 4 C38 14 26 30 22 56 Z'),
    'partingsilk': _p('6,10 10,6 58,54 54,58') + _p('52,4 58,6 12,58 6,56'),
    'volt': _bolt(),
    'ionicstorm': _bolt('translate(2 4) scale(.5)') + _bolt('translate(30 0) scale(.5)') + _bolt('translate(16 30) scale(.5)'),
    'pillar': cut('M10 6 H54 V14 H10 Z M16 14 H48 V18 H16 Z M18 18 H46 V50 H18 Z M23 22 V46 H27 V22 Z M30 22 V46 H34 V22 Z M37 22 V46 H41 V22 Z M14 50 H50 V54 H14 Z M8 54 H56 V62 H8 Z'),
    'exchange': _swap(),
    'invert': _swap('rotate(90 32 32)'),
    'voidconduit': '<polyline points="' + ' '.join(f'{32 + (2 + 1.9 * t) * math.cos(t):.1f},{32 + (2 + 1.9 * t) * math.sin(t):.1f}' for t in [i * 0.25 for i in range(57)])
                   + f'" {S} stroke-width="4.5" stroke-linecap="round"/>',
    'refraction': cut('M32 4 L56 18 V46 L32 60 L8 46 V18 Z M32 10 L51 21 V43 L32 54 L13 43 V21 Z') + cut('M32 22 L41 27 V37 L32 42 L23 37 V27 Z'),
    # SPARK
    'bombard': cut(ring(32, 46, 16, 10)) + _c(32, 46, 4) + cut('M28 2 H36 V20 H44 L32 32 L20 20 H28 Z'),
    'nova': _c(32, 32, 11) + ''.join(_p(f'{32 + 15 * math.cos(math.radians(a - 8)):.1f},{32 + 15 * math.sin(math.radians(a - 8)):.1f} '
                                        f'{32 + 30 * math.cos(math.radians(a)):.1f},{32 + 30 * math.sin(math.radians(a)):.1f} '
                                        f'{32 + 15 * math.cos(math.radians(a + 8)):.1f},{32 + 15 * math.sin(math.radians(a + 8)):.1f}') for a in range(0, 360, 30)),
    'repair': _g('rotate(45 32 32)', cut('M28 24 H36 V58 Q36 62 32 62 Q28 62 28 58 Z') + cut('M19 4 C14 9 14 20 22 25 H42 C50 20 50 9 45 4 L41 4 V13 H23 V4 Z')),
    'overdrive': cut('M4 50 A28 28 0 0 1 60 50 H52 A20 20 0 0 0 12 50 Z') + _p('30,52 34,52 50,20 46,18') + _c(32, 52, 6)
                 + _ln(10, 38, 15, 40, 3) + _ln(32, 22, 32, 28, 3) + _ln(54, 38, 49, 40, 3),
    'sacrifice': cut(SHIELD + ' ' + ring(32, 30, 12, 7)[0:0] + 'M32 17 A13 13 0 1 0 32.01 17 Z M32 22 A8 8 0 1 1 31.99 22 Z') + _c(32, 30, 3),
    'shieldwall': ''.join(_g(f'translate({dx} 8) scale(.42 .8)', cut(SHIELD)) for dx in (0, 21, 42)),
    # heavy weapons
    'flamethrower': cut('M32 2 C36 14 50 20 50 38 C50 52 42 62 32 62 C22 62 14 52 14 40 C14 30 20 24 22 16 C26 24 26 28 30 30 C30 20 30 10 32 2 Z '
                        'M32 58 C26 58 22 53 22 47 C22 41 28 38 30 32 C34 38 42 42 42 48 C42 54 38 58 32 58 Z'),
    'shredder': cut('M2 24 H22 V40 H2 Z M22 20 H30 V44 H22 Z') + _p('34,30 50,22 46,30') + _p('34,34 46,34 50,42') + _p('36,26 58,10 50,24')
                + _p('36,38 50,40 58,54') + _p('36,32 62,30 62,34'),
    'plasma': _c(12, 32, 10) + _p('20,26 62,29 62,35 20,38') + _ln(24, 18, 50, 20, 3) + _ln(24, 46, 50, 44, 3),
    # items
    'skulljack': _g('translate(0 -2) scale(.82)', cut(SKULL)) + _sp('M30 44 Q30 56 44 56', 4) + cut('M44 50 H54 V62 H44 Z') + _ln(54, 53, 61, 53, 2.5) + _ln(54, 59, 61, 59, 2.5),
    'skullmine': _g('translate(10 9) scale(.68)', cut(SKULL)) + ''.join(_ln(32 + 25 * math.cos(math.radians(a)), 30 + 25 * math.sin(math.radians(a)),
                                                                          32 + 31 * math.cos(math.radians(a)), 30 + 31 * math.sin(math.radians(a)), 3.5) for a in range(0, 360, 45)),
    'mimic': '<mask id="mbm"><rect width="64" height="64" fill="#fff"/>' + ''.join(f'<rect x="0" y="{y}" width="64" height="2.2" fill="#000"/>' for y in range(12, 62, 7)) + '</mask>'
             + f'<g mask="url(#mbm)">{_figure(32, 4, 1.15)}</g>',
    'stims': _g('rotate(45 32 32)', cut('M26 14 H38 V46 H26 Z M29 18 V42 H35 V18 Z') + cut('M24 10 H40 V14 H24 Z M30 4 H34 V10 H30 Z M26 2 H38 V5 H26 Z')
                + cut('M30 46 H34 V52 H30 Z') + _ln(32, 52, 32, 62, 1.8)),
    'detonate': cut('M12 32 H52 V60 H12 Z M17 40 V44 H47 V40 Z') + cut('M30 14 H34 V32 H30 Z M18 8 H46 V15 H18 Z') + _sp('M52 50 Q62 50 60 40', 3),
    'axe': _ln(18, 60, 44, 8, 5) + cut('M38 6 C44 2 56 4 62 14 C60 22 54 28 46 28 L40 18 Z'),
    'wraith': cut('M30 2 H34 V62 H30 Z') + '<clipPath id="wrl"><rect width="30" height="64"/></clipPath><g clip-path="url(#wrl)">' + _figure(32, 8, 1.0) + '</g>'
              + '<clipPath id="wrr"><rect x="34" width="30" height="64"/></clipPath><g clip-path="url(#wrr)" opacity=".4">' + _figure(32, 8, 1.0) + '</g>',
}
# second pass on six of them (looked at on the sheet)
G3['wrath'] = ''.join(cut(f'M{54 + dx} {4 + dy} C{46 + dx} {24 + dy} {32 + dx} {38 + dy} {6 + dx} {50 + dy} C{30 + dx} {46 + dy} {46 + dx} {34 + dy} {54 + dx} {4 + dy} Z')
                      for dx, dy in ((-4, 0), (2, 8), (8, 16)))   # three claw rakes, wide in the middle, tapering at both ends
G3['reaper'] = _ln(48, 60, 34, 10, 5) + cut('M36 7 C24 2 8 8 2 24 C12 16 24 14 36 15 Z')   # a scythe: the long snath, the blade sweeping left
G3['tranq'] = _g('rotate(-45 32 32)', cut('M18 26 H48 V38 H18 Z M22 30 V34 H44 V30 Z') + _p('48,29 63,32 48,35') + _p('2,18 18,26 18,38 2,46 9,32'))
G3['axe'] = _ln(14, 60, 42, 10, 5.5) + cut('M36 4 L58 6 C63 14 62 26 56 34 L44 22 Z')
G3['rupture'] = cut('M4 24 H40 Q54 32 40 40 H4 Z M20 24 L25 31 L21 33 L27 40 H23 L17 33 L21 31 L16 24 Z') + ''.join(
    _ln(48 + 9 * math.cos(math.radians(a)), 32 + 9 * math.sin(math.radians(a)), 48 + 15 * math.cos(math.radians(a)), 32 + 15 * math.sin(math.radians(a)), 3.5) for a in (-60, -25, 25, 60))
G3['mimic'] = ('<mask id="mbm"><rect width="64" height="64" fill="#fff"/>' + ''.join(f'<rect x="0" y="{y}" width="64" height="1.4" fill="#000"/>' for y in range(10, 62, 5))
               + '</mask>' + f'<g mask="url(#mbm)">{_figure(32, 4, 1.15)}</g>')
# third pass (montotech: revival, justice, parting silk, grapple, rend and overdrive looked janky): redrawn around one clear idea each
G3['revival'] = (cut('M18 13 C18 8 25 6 32 6 C39 6 46 8 46 13 C46 18 39 20 32 20 C25 20 18 18 18 13 Z M28.5 13 A3.5 3.5 0 1 0 35.5 13 A3.5 3.5 0 1 0 28.5 13 Z')
                 + f'<rect x="14" y="2" width="36" height="2.6" rx="1.3" {W}/>' + _ln(32, 4.6, 32, 6, 2.5)
                 + '<path d="M24 21 L18 30 M40 21 L46 30" stroke="#fff" stroke-width="2.5" stroke-linecap="round" opacity=".55"/>'
                 + cut('M26 28 H38 V38 H48 V50 H38 V60 H26 V50 H16 V38 H26 Z'))   # the drone above, its beam, the cross it brings back
G3['justice'] = (_p('27,2 37,2 37,28 32,42 27,28') + f'<rect x="19" y="20" width="26" height="5" rx="1.5" {W}/>'
                 + ''.join(_ln(32 + 9 * math.cos(math.radians(a)), 46 + 9 * math.sin(math.radians(a)), 32 + 20 * math.cos(math.radians(a)), 46 + 20 * math.sin(math.radians(a)), 4)
                           for a in (15, 50, 90, 130, 165)))   # the spike driven down, the strike spreading under its point
G3['partingsilk'] = (_p('15,45 51,7 59,5 57,13 19,49') + _ln(9, 40, 24, 55, 4.5) + _ln(13, 51, 5, 59, 4.5)
                     + '<g opacity=".55">' + _ln(30, 52, 56, 26, 3) + _ln(38, 57, 59, 36, 3) + '</g>')   # one slender blade cutting up and across, its streaks behind
G3['grapple'] = _g('translate(32 32) scale(1.37) translate(-25 -39)',   # centred and full size like its neighbours (montotech, 0.4.31: drawn small, low left)
                    # the prongs straight out of the shaft's end (no crossbar): a short first part out to each
                  # side, angled a little forward, then a longer part hooking back along the shaft, flared slightly, ending in a slim point like the shaft's (the prongs no
                  # longer than before); the shaft over their roots, a short slim point on its end. Each point is one shape that starts inside its line at the line's
                  # own width and tapers from where the line ends: the edges run straight on, no seam, no shoulder (montotech, 0.4.14)
                  f'<polyline points="34,30 29.23,20.09 20.42,24.83" {S} stroke-width="4.6" stroke-linejoin="miter" stroke-linecap="butt"/>' + _p('21.53,21.62 19.33,22.80 14.26,28.15 21.51,26.86 23.71,25.67')
                  + f'<polyline points="34,30 43.91,34.77 39.17,43.58" {S} stroke-width="4.6" stroke-linejoin="miter" stroke-linecap="butt"/>' + _p('38.33,40.29 37.14,42.49 35.85,49.74 41.20,44.67 42.38,42.47')
                  + _ln(6, 58, 36.12, 27.88, 4.6, 'butt') + _p('35.98,31.27 37.75,29.51 41.78,22.22 34.49,26.25 32.73,28.02'))
G3['rend'] = ('<mask id="rdm"><rect width="64" height="64" fill="#fff"/><path d="M4 6 C28 8 44 28 40 60 C36 36 24 20 4 6 Z" fill="#000" stroke="#000" stroke-width="6" stroke-linejoin="round"/></mask>'
              + f'<g mask="url(#rdm)"><polygon points="{_star(40, 32, 27, 11, 8, -90)}" {W} opacity=".8"/></g>'
              + cut('M4 6 C28 8 44 28 40 60 C36 36 24 20 4 6 Z'))   # a crescent slash across the burst of its impact
G3['overdrive'] = ('<mask id="odm"><rect width="64" height="64" fill="#fff"/>'
                   + ''.join(_ln(32 + 15 * math.cos(math.radians(a)), 40 + 15 * math.sin(math.radians(a)), 32 + 27 * math.cos(math.radians(a)), 40 + 27 * math.sin(math.radians(a)), 3).replace('#fff', '#000')
                             for a in range(0, 360, 45)) + '</mask>'
                   + f'<g mask="url(#odm)">{cut(ring(32, 40, 22, 16))}</g>' + _c(32, 40, 10)
                   + _p('27,15 32,2 37,15') + _p('15,21 16,8 24,17') + _p('49,21 48,8 40,17'))   # the power core, its ring in segments, firing upward
for k, body in G3.items(): A[f'ab_{k}'] = svg(64, 64, body)

# Abilities that had the generic burst or shared the plain crosshair (montotech, 1.3.10: Combat Presence was a bare star). Our own drawings
def _dia(cx, cy, r): return _p(f'{cx},{cy - r} {cx + r},{cy} {cx},{cy + r} {cx - r},{cy}')
def _arm(cx, cy, r, a, w=4.5):   # one arm of a snowflake
    return _g(f'rotate({a} {cx} {cy})', _ln(cx, cy, cx, cy - r, w) + _sp(f'M{cx - 7} {cy - r + 3} L{cx} {cy - r + 10} L{cx + 7} {cy - r + 3}', w - 0.7))
MISSILE = 'M32 -7 C37 -2 39 4 39 11 H25 C25 4 27 -2 32 -7 Z M25 14.5 H39 V44 H25 Z M27 47.5 H37 L35 54 H29 Z M22 32 V46 L13 56 V43 Z M42 32 V46 L51 56 V43 Z M29 57 H35 L32 70 Z'   # nose, body, nozzle, fins, flame
G4 = {
    # bondmates
    'dualstrike': _reticle(19, 19, 12, 4, 5) + _reticle(45, 45, 12, 4, 5) + _ln(40, 13, 53, 26, 5) + _ln(11, 38, 24, 51, 5),
    'ghost': cut('M32 3 C17 3 9 14 9 29 V61 L17 54 L24.5 61 L32 54 L39.5 61 L47 54 L55 61 V29 C55 14 47 3 32 3 Z M17 25 L28 30 C27 36 18 36 17 25 Z M47 25 L36 30 C37 36 46 36 47 25 Z'),
    # Skirmisher
    'interrupt': cut('M3 32 Q32 5 61 32 Q32 59 3 32 Z M11 32 Q32 51 53 32 Q32 13 11 32 Z') + f'<rect x="23" y="22" width="6.5" height="20" rx="1.2" {W}/><rect x="34.5" y="22" width="6.5" height="20" rx="1.2" {W}/>',
    # armors
    'icarus': cut('M29 30 C22 14 12 8 2 8 C3 16 6 21 11 24 C8 24 7 24 5.5 23.5 C8 31 13 35 19 36 C17 37 15.5 37 14 36.5 C18 43 23 45 29 45 Z')
              + _g('translate(64 0) scale(-1 1)', cut('M29 30 C22 14 12 8 2 8 C3 16 6 21 11 24 C8 24 7 24 5.5 23.5 C8 31 13 35 19 36 C17 37 15.5 37 14 36.5 C18 43 23 45 29 45 Z')) + _p('24,60 32,50 40,60'),
    'frost': ''.join(_arm(32, 32, 28, a) for a in range(0, 360, 60)),
    # weapons' own shots
    'chainshot': _reticle(20, 22, 12, 4, 5) + _reticle(46, 44, 12, 4, 5) + _sp('M36 14 Q48 14 48 24', 3.5) + _p('42.5,22 53.5,22 48,29'),
    'rapidfire': _reticle(32, 21, 13, 4, 6) + _bullet(4, 50, 26, 9) + _bullet(35, 50, 26, 9),
    'fanfire': ''.join(_g(f'rotate({a} 4 32)', _bullet(24, 32, 34, 9)) for a in (-32, 0, 32)) + _c(7, 32, 5),
    'saturation': ''.join(_g(f'rotate({a} 32 66)', _g('rotate(-90 32 40)', _bullet(L, 40, 24, 7.5))) for a, L in ((-50, 27), (-25, 32), (0, 36), (25, 32), (50, 27))),
    'rocket': _g('translate(-1 1) rotate(45 32 32)', cut(MISSILE)),
    'blasterbomb': cut(ring(43, 32, 18, 9)) + _p('24,17 4,17 21,25') + _p('20,28.5 1,32 20,35.5') + _p('24,47 4,47 21,39'),   # a plasma ball in flight
    # psionics
    'soulfire': cut('M32 2 C36 14 52 22 52 40 C52 53 43 62 32 62 C21 62 12 53 12 41 C12 31 18 25 20 16 C25 21 26 26 29 29 C30 20 31 10 32 2 Z M32 32 L42 44 L32 56 L22 44 Z') + _dia(32, 44, 5),
    'bind': _figure(32, 4, 1.0) .replace('<g ', '<g opacity=".55" ', 1) + ''.join(f'<path d="M8 {y} Q32 {y + 12} 56 {y - 4}" {S} stroke-width="5.5" stroke-linecap="round"/>' for y in (28, 40, 52)),
    'poison': cut('M29 6 C39 20 46 28 46 41 A17 17 0 0 1 12 41 C12 28 19 20 29 6 Z M17 42 A5.5 5.5 0 1 0 28 42 A5.5 5.5 0 1 0 17 42 Z M30 33 A4 4 0 1 0 38 33 A4 4 0 1 0 30 33 Z') + _c(52, 20, 6) + _c(45, 7, 3.5),
    'mark': _p('18,2 46,2 32,18') + _reticle(32, 41, 14, 4, 6),
    'stunlance': _ln(8, 58, 38, 24, 5.5) + _g('translate(26 -2) scale(.6)', cut(BOLT)),
}
for k, body in G4.items(): A[f'ab_{k}'] = svg(64, 64, body)

# 1.3.15: redrawn as our own designs (montotech): hexagons for a squad's links, crossed swords, a crowned eye, a countdown in a burst
def _hexf(cx, cy, r): return f'<polygon points="{_hexp(cx, cy, r)}" {W} stroke="#fff" stroke-width="2" stroke-linejoin="round"/>'
def _hexp(cx, cy, r): return ' '.join(f'{cx + r * math.cos(math.radians(60 * k + 30)):.2f},{cy + r * math.sin(math.radians(60 * k + 30)):.2f}' for k in range(6))
def _hexl(cx, cy, r, w, col='#fff'): return f'<polygon points="{_hexp(cx, cy, r)}" fill="none" stroke="{col}" stroke-width="{w}" stroke-linejoin="round"/>'
def _less(k, black, body):   # body with the black shapes cut out of it
    return (f'<mask id="{k}" maskUnits="userSpaceOnUse" x="-20" y="-20" width="104" height="104"><rect x="-20" y="-20" width="104" height="104" fill="#fff"/>{black}</mask>'
            f'<g mask="url(#{k})">{body}</g>')
def _linked():   # two hexagons linked as a chain: each passes over the other at one crossing
    a, b = (22.5, 24, 16), (41.5, 24, 16)
    return ('<clipPath id="lkt"><rect width="64" height="24.6"/></clipPath><clipPath id="lku"><rect y="24" width="64" height="40"/></clipPath>'
            f'<g clip-path="url(#lkt)">{_less("lkm", _hexl(*b, 10, "#000"), _hexl(*a, 5.2))}{_hexl(*b, 5.2)}</g>'
            f'<g clip-path="url(#lku)">{_less("lkn", _hexl(*a, 10, "#000"), _hexl(*b, 5.2))}{_hexl(*a, 5.2)}</g>')
def _up(y): return f'<polyline points="21,{y + 5} 32,{y - 3} 43,{y + 5}" {S} stroke-width="4.6"/>'
_SWORD = cut('M29 -1 L32 -7 L35 -1 V41 H29 Z M24 42.5 H40 V46.5 H24 Z M29.8 48 H34.2 V58 H29.8 Z')
def _burst(k, r): return _less(k, f'<circle cx="32" cy="32" r="{r}" fill="#000"/>', f'<polygon points="{_star(32, 32, 31.5, 22, 12)}" {W}/>')
G5 = {
    # an extra action handed to a squadmate
    'combatpresence': _less('cpm', '<path d="M39 13.5 h6 v7.5 h7.5 v6 h-7.5 v7.5 h-6 v-7.5 h-7.5 v-6 h7.5 Z" fill="#000"/>', _hexf(42, 24, 20) + _hexf(12.5, 50, 9.5)) + _ln(12.5, 50, 28, 37, 4.5),
    'teamwork': _g('translate(0 3)', _linked() + _up(51)),
    'teamwork2': _g('translate(0 -2)', _linked() + _up(50) + _up(59)),
    'parry': _g('translate(0 7)', _less('pym', '<rect x="26.2" y="-14" width="11.6" height="56" fill="#000" transform="rotate(40 32 23)"/>', _g('rotate(-40 32 23)', _SWORD)) + _g('rotate(40 32 23)', _SWORD)),
    'mindcontrol': cut('M12 25 L8 5 L20.5 14 L32 2 L43.5 14 L56 5 L52 25 Z') + cut('M3 45 Q32 17 61 45 Q32 73 3 45 Z M12 45 Q32 63 52 45 Q32 27 12 45 Z') + _c(32, 45, 8.4),
    'selfdestruct': _burst('sdb', 15.5) + _ln(32, 33, 32, 21.5) + _ln(32, 33, 39, 37.5),
    'psidestruct': _burst('pdb', 16.5) + '<polyline points="' + ' '.join(f'{32 + .9 * t * math.cos(t):.1f},{32 + .9 * t * math.sin(t):.1f}' for t in [i * .25 for i in range(4, 53)]) + f'" {S} stroke-width="3.8" stroke-linecap="round"/>',
}
for k, body in G5.items(): A[f'ab_{k}'] = svg(64, 64, body)

# Grenades by kind (montotech, 0.4.41): our grenade with a small mark for what it holds, in the lower right behind a thin cut gap, and
# Launch Grenade drawn as its own picture: a round (nose, band, tail cap) flying up and to the right with speed lines behind it (the game
# shows a launched round with a trail; ours is the same idea, drawn fresh). Every kind comes thrown (ab_gr_<kind>) and launched
# (ab_gl_<kind>); frag is the plain grenade (ab_grenade / ab_gl_frag)
GREN = G2['grenade']
def _gmark(k):   # the marks, drawn in a 64 box around (50, 50), about 24 across
    if k == 'flash':   # a solid starburst: eight spikes, long and short in turn, round a small core (montotech, 1.0.0: the eight thin rays round a
        # dot read as the frost snowflake at tile size; a twelve-spike burst with a big core then read as a round blob)
        import math
        pts = []
        k = 1.1   # 10 % larger than first drawn (montotech, 1.0.0); grown up and left, its right and bottom tips kept inside the 64 box
        c = 63.5 - 14 * k
        for i in range(16):
            ang = -math.pi / 2 + i * math.pi / 8
            rr = k * ((14 if i % 4 == 0 else 10.5) if i % 2 == 0 else 4.4)
            pts.append(f'{c + rr * math.cos(ang):.2f},{c + rr * math.sin(ang):.2f}')
        return f'<polygon points="{" ".join(pts)}" {W} stroke-linejoin="round"/>'   # round joins: the cut round it follows the spikes
    if k == 'frost':   # a snowflake: three bars, a fork at each end
        import math
        out = ''
        for i in range(3):
            a = math.pi / 6 + i * math.pi / 3
            dx, dy = math.cos(a), math.sin(a)
            out += _ln(50 - 12 * dx, 50 - 12 * dy, 50 + 12 * dx, 50 + 12 * dy, 3.2)
            for sgn in (1, -1):
                bx, by = 50 + sgn * 7.5 * dx, 50 + sgn * 7.5 * dy
                for t in (1, -1):
                    b = a + t * math.pi / 3.2
                    out += _ln(bx, by, bx + sgn * 4.5 * math.cos(b), by + sgn * 4.5 * math.sin(b), 2.6)
        return out
    if k == 'smoke':   # a cloud: three puffs on a flat base
        return _c(43, 53, 7) + _c(51, 46, 8.5) + _c(58, 53, 6.5) + f'<rect x="40" y="53" width="20" height="7" rx="3" {W}/>'
    if k == 'fire':   # a flame with a cut-out inner flame
        return cut('M50 36 C53 42 61 46 61 54 C61 60 56 64 50 64 C44 64 39 60 39 54 C39 48 44 46 45 40 C47 44 47 47 49 49 C51 45 51 40 50 36 Z '
                   'M50 50 C51 53 55 55 55 58 C55 61 53 62 50 62 C47 62 45 61 45 58 C45 55 48 54 50 50 Z')
    if k == 'acid':   # a drop and a smaller one
        return cut('M47 36 C50 42 56 47 56 53 A9 9 0 0 1 38 53 C38 47 44 42 47 36 Z') + cut('M58 48 C59.5 51 62 53 62 56 A4 4 0 0 1 54 56 C54 53 56.5 51 58 48 Z')
    if k == 'gas':   # fumes: three wavy lines rising
        return ''.join(_sp(f'M{x} 62 C{x - 5} 56 {x + 5} 50 {x} 44 C{x - 4} 40 {x + 2} 37 {x} 35', 3.4) for x in (41, 50, 59))
    if k == 'emp':   # a lightning bolt
        return cut('M53 35 L41 52 L49 52 L45 64 L59 45 L51 45 L56 35 Z')
    if k == 'plasma':   # an energy core: a dot inside an orbit ring, tilted
        return _c(50, 50, 4.5) + _g('rotate(-30 50 50)', f'<ellipse cx="50" cy="50" rx="13" ry="6" {S} stroke-width="3.2"/>')
    if k == 'mine':   # proximity: a dot sending out two arcs
        return _c(44, 56, 4) + _sp('M44 46 A10 10 0 0 1 54 56', 3.4) + _sp('M44 38 A18 18 0 0 1 62 56', 3.4)
    return ''
GKINDS = ('frag', 'plasma', 'flash', 'frost', 'smoke', 'fire', 'acid', 'gas', 'emp', 'mine')
def _gcut(body, mark, gap=7):   # the picture with a gap cut round the mark (the mark's shapes stroked wide in black), then the mark
    m = mark.replace('fill="#fff"', 'fill="#000" stroke="#000" stroke-width="%d"' % gap).replace('stroke="#fff"', 'stroke="#000"')
    m = re.sub(r'stroke-width="([\d.]+)"', lambda g: 'stroke-width="%g"' % (float(g.group(1)) + gap), m)
    uid = 'g%d' % (abs(hash(mark)) % 100000)
    return (f'<mask id="{uid}"><rect width="64" height="64" fill="#fff"/>{m}</mask><g mask="url(#{uid})">{body}</g>' + mark)
# launched: the grenade smaller, tipped forward, high on the right; a dotted arc and two speed lines below it to the left
GL_BODY = (_g('translate(-2 -2) rotate(45 42 22)', f'<rect x="33" y="2" width="18" height="24" rx="9" {W}/><rect x="34" y="28.5" width="16" height="7" rx="2" {W}/>')
           + _ln(5, 47, 19, 33, 3.6) + _ln(10, 58, 27, 41, 3.6) + _ln(22, 60, 31, 51, 3.6))
for k in GKINDS:
    mk = _gmark(k)
    tb = _g('translate(1 4) scale(0.82)', GREN)   # thrown: the grenade a little smaller, up and left, room for the mark
    gap = 4.5 if k == 'flash' else 7   # the burst's spikes leave its cut showing between them: a narrower cut (montotech, 1.0.0)
    A[f'ab_gr_{k}'] = svg(64, 64, _gcut(tb, mk, gap) if mk else GREN)
    A[f'ab_gl_{k}'] = svg(64, 64, _gcut(GL_BODY, mk, gap) if mk else GL_BODY)
# Grenadier: the frag grenade on its own, scaled up (0.4.7: diamond removed)
# 0.4.7: the grenade drawn as an outline (body stroked to match the hexagon line, fuse cap solid, lever and ring as on the ability icon)
GREN_LINE = ('<g transform="rotate(-28 32 36)">'
             + f'<rect x="22.25" y="24.25" width="19.5" height="35.5" rx="9.75" {S} stroke-width="4.5"/>'
             + f'<rect x="25" y="15" width="14" height="6" rx="1" {W}/>'
             + cut('M25 15 L19 17 C13 20 12 30 13 46 L17 46 C17 32 17 24 22 21 L26 20 Z')
             + '<circle cx="46.2" cy="15" r="6" fill="none" stroke="#fff" stroke-width="4"/></g>')
A['cls_grenadier'] = svg(96, 96, '<g transform="translate(6 4) scale(1.375)">' + GREN_LINE + '</g>')
# Reaper: a hooded skull
# Reaper (0.4.11, montotech: closer to the game's idea): an egg-shaped hood ring round a hooded skull, the cowl's point coming down
# over the forehead in an angry V above slanted eyes, a nose and a row of teeth (an original drawing)
# Reaper: a hooded skull, drawn for the companion (not the game's icon): the hood at half strength with a pointed brow,
# a wide face out to the hood's edges, angled eyes, no nose, the upper jaw as one block (montotech picked it, 2026-12-16)
A['cls_reaper'] = svg(96, 96, '<path fill-rule="evenodd" fill="#fff" fill-opacity=".45" d="M48 3 C29 5 19.5 24 18.5 47 C18 62 14 78 7 93 H89 C82 78 78 62 77.5 47 C76.5 24 67 5 48 3 Z M23.5 33.5 C31 29 41 29.5 48 38.5 C55 29.5 65 29 72.5 33.5 C73.5 60 69 76 64.5 90 H31.5 C27 76 22.5 60 23.5 33.5 Z"/>'
                      '<mask id="rpr"><rect width="96" height="96" fill="white"/><path d="M30.5 45.5 C36 45 42 47.5 46 51.5 L45 55.5 C40 57 34 55 31 50.5 Z M65.5 45.5 C60 45 54 47.5 50 51.5 L51 55.5 C56 57 62 55 65 50.5 Z" fill="#000"/></mask>'
                      '<g transform="translate(48 60) scale(1.1) translate(-48 -60)"><path mask="url(#rpr)" fill="#fff" d="M27.5 39 C34 36.5 42.5 37 48 43.5 C53.5 37 62 36.5 68.5 39 C69.5 46 70 52 69.5 56 C69 59.5 65 61.5 61 63 C59.5 64 59 66 59 68 V77 C59 78.5 58 79.5 56.5 79.5 H39.5 C38 79.5 37 78.5 37 77 V68 C37 66 36.5 64 35 63 C31 61.5 27 59.5 26.5 56 C26 52 26.5 45 27.5 39 Z"/></g>')

# Enemy kinds (the enemy list and the map), drawn for the companion: one icon per kind, as the game's target row groups them
# (ADVENT, alien, Chosen, Lost, turret, civilian, VIP; generic for anything else). 64x64 white masks shown on a red square.
# Original drawings: the game's own icons are not copied (the package is public). The module names the kind (EnemyHead in xcom_module.cpp).
H = {
    # advent: a smooth, faceless helmet with one visor in a shallow V (montotech, 1.3.16: our own shape)
    'advent': cut('M32 3 C44.5 3 51 12 51 24 V41 L43 57 L37 61 H27 L21 57 L13 41 V24 C13 12 19.5 3 32 3 Z M17.5 25.5 L32 31.5 L46.5 25.5 V35 L32 42 L17.5 35 Z'),
    # alien: the familiar grey-alien head, wide cranium narrowing to a small chin, large slanted eyes, set low (montotech, 1.3.12)
    'alien': cut('M32 4 C17 4 9 15 9 27 C9 39 18 49 26 57 C29 60 35 60 38 57 C46 49 55 39 55 27 C55 15 47 4 32 4 Z '
                 'M15 36 C17 32 24 33 28 40 C26 44 18 43 15 36 Z M49 36 C47 32 40 33 36 40 C38 44 46 43 49 36 Z'),
    # Chosen: a hooded head with a single upright blade behind it
    # Lost: a gaunt, hollow-eyed face with a slack open mouth and a crack across the brow
    'lost': cut('M32 4 C18 4 11 14 11 27 C11 37 15 43 19 47 L21 58 L43 58 L45 47 C49 43 53 37 53 27 C53 14 46 4 32 4 Z '
                'M17 26 C17 21 27 21 28 28 C27 34 18 33 17 26 Z M47 26 C47 21 37 21 36 28 C37 34 46 33 47 26 Z '
                'M27 43 C27 39 37 39 37 43 L35 52 L29 52 Z M24 9 L30 15 L27 18 Z'),
    # Chosen: a sword pointing down over a hollow triangle with a diamond-ended crossguard (the idea of the Chosen emblem, drawn fresh)
    'chosen': '<mask id="cj"><rect width="64" height="64" fill="#fff"/><path d="M29 0 H35 V8 H43 L47 12 L43 16 H36 V50 L32 62 L28 50 V16 H21 L17 12 L21 8 H29 Z" fill="#000" stroke="#000" stroke-width="5"/></mask>'
                + '<g mask="url(#cj)">' + cut('M0 12 H64 L32 64 Z M12 19 L32 54 L52 19 Z') + '</g>'
                + cut('M29 0 H35 V8 H43 L47 12 L43 16 H36 V50 L32 62 L28 50 V16 H21 L17 12 L21 8 H29 Z'),
    # turret: a domed gun mount on a squat base, barrel to the right
    'turret': cut('M14 38 C14 26 22 18 32 18 C42 18 50 26 50 38 Z M24 28 L34 28 L34 33 L24 33 Z')
              + f'<rect x="44" y="24" width="18" height="6" {W}/><rect x="8" y="40" width="48" height="6" {W}/>'
              f'<polygon points="14,48 50,48 56,60 8,60" {W}/>',
    # civilian: a plain head-and-shoulders pictogram
    'civilian': f'<circle cx="32" cy="20" r="13" {W}/>' + cut('M8 60 C8 44 19 37 32 37 C45 37 56 44 56 60 Z'),
    # VIP: the same figure with a star badge
    'vip': f'<circle cx="28" cy="20" r="12" {W}/>' + cut('M6 60 C6 45 16 38 28 38 C34 38 39 40 43 43 L40 60 Z')
           + f'<polygon points="50,36 53,44 61,44 55,49 57,57 50,52 43,57 45,49 39,44 47,44" {W}/>',
    # hack target (a terminal, a door panel, anything the GREMLIN or a skulljack can hack): a monitor with two lines of code on its
    # screen, on a short stand (montotech, 0.4.20: the hack target showed the generic alien)
    'hack': cut('M6 8 H58 V44 H6 Z M12 14 V38 H52 V14 Z') + f'<rect x="17" y="19" width="18" height="5" {W}/>'
            f'<rect x="17" y="28" width="26" height="5" {W}/><rect x="38" y="19" width="9" height="5" {W}/>'
            f'<rect x="28" y="44" width="8" height="8" {W}/><rect x="16" y="52" width="32" height="6" {W}/>',
    # what blows up when shot (a barrel, a car, a tank): a drum between two wide rims, a gap for the band around its middle
    # (twice as tall as at first: montotech, 1.3.7)
    'barrel': f'<rect x="8" y="2" width="48" height="8" rx="3" {W}/><rect x="8" y="54" width="48" height="8" rx="3" {W}/>'
              f'<rect x="11" y="12" width="42" height="12" {W}/><rect x="11" y="40" width="42" height="12" {W}/>',
    # object (a destructible objective, a crate, a relay): a cube with its three faces apart
    'object': f'<polygon points="32,6 53,17 32,28 11,17" {W}/><polygon points="9,21 30,32 30,58 9,46" {W}/>'
              f'<polygon points="55,21 34,32 34,58 55,46" {W}/>',
    # ally (a squadmate an ability targets: Aid Protocol, a medikit...): a pointed badge with a rank chevron (montotech, 1.3.16: our own mark)
    'ally': cut('M16 4 H48 L52.5 11 V39.5 L32 60 L11.5 39.5 V11 Z M16.5 12.5 V37.43 L32 52.93 L47.5 37.43 V12.5 Z')
            + _p('32,20.4 41.8,29.4 41.8,36.6 32,27.6 22.2,36.6 22.2,29.4'),
    # generic: an outlined alien head
    'generic': cut('M32 4 C17 4 9 15 9 27 C9 39 18 49 26 57 C29 60 35 60 38 57 C46 49 55 39 55 27 C55 15 47 4 32 4 Z '
                   'M32 10 C21 10 15 18 15 27 C15 37 22 45 29 52 C31 54 33 54 35 52 C42 45 49 37 49 27 C49 18 43 10 32 10 Z')
               + cut('M19 29 C21 26 26 27 28 32 C26 35 21 34 19 29 Z M45 29 C43 26 38 27 36 32 C38 35 43 34 45 29 Z'),
}
# targets that are not units (montotech, 1.3.15); the supplies are the cube ('object')
H.update({
    'door': cut('M17 2 H47 Q51 2 51 6 V58 Q51 62 47 62 H17 Q13 62 13 58 V6 Q13 2 17 2 Z M41 24.5 Q41 23 42.5 23 H45.5 Q47 23 47 24.5 V39.5 Q47 41 45.5 41 H42.5 Q41 41 41 39.5 Z'),
    'mission': cut('M' + ' L'.join(hexagon(32, 32, 31).split()).replace(',', ' ') + ' Z M' + ' L'.join(hexagon(32, 32, 25.5).split()).replace(',', ' ') + ' Z') + _p(_star(32, 31, 18.5, 7.6)),
    'acv': cut('M20 12 H40 L46 25 H14 Z') + _ln(40, 16.5, 59, 11.5, 4.5) + cut('M6 28 H56 L62 40 H2 Z')
           + cut('M10 43 H54 A8.5 8.5 0 0 1 54 60 H10 A8.5 8.5 0 0 1 10 43 Z M13 47.8 A3.7 3.7 0 1 0 13.01 47.8 Z M25.7 47.8 A3.7 3.7 0 1 0 25.71 47.8 Z M38.3 47.8 A3.7 3.7 0 1 0 38.31 47.8 Z M51 47.8 A3.7 3.7 0 1 0 51.01 47.8 Z'),
    'artillery': _g('rotate(-24 24 32)', cut('M4 21 H31 V42 H4 Z M33.5 25 H66 V37.5 H33.5 Z')) + cut('M12 34 H36.5 L46 61 H5 Z'),
})
H.update({
    'claymore': G2['claymore'],   # the mine of the Claymore ability
    # a coffin turned a little, its lid slid aside
    'sarcophagus': _g('rotate(14 32 32)', '<mask id="scm"><rect x="-10" y="-10" width="90" height="90" fill="#fff"/><path d="M34 5 H48 L56 20 L48 61 H36 L28 20 Z" fill="#000" stroke="#000" stroke-width="5" stroke-linejoin="round" transform="rotate(9 42 60)"/></mask>'
                      + '<g mask="url(#scm)">' + cut('M17 3 H35 L44 19 L35 61 H17 L8 19 Z M20 9 L14.5 20 L22 55 H30 L37.5 20 L32 9 Z') + '</g>'
                      + _g('rotate(9 42 60)', cut('M34 5 H48 L56 20 L48 61 H36 L28 20 Z M42 13.5 L48 22 L42 30.5 L36 22 Z M40.2 35 H43.8 V52 H40.2 Z'))),
    # an archway on a step, light standing in it
    'ascension': cut('M8 54 V28 A24 24 0 0 1 56 28 V54 H46.5 V28 A14.5 14.5 0 0 0 17.5 28 V54 Z') + f'<rect x="3" y="56.5" width="58" height="5.5" rx="1" {W}/>'
                 + cut('M32 17.5 C33 28 35 31.5 42 34.5 C35 37.5 33 41 32 53 C31 41 29 37.5 22 34.5 C29 31.5 31 28 32 17.5 Z'),
    # a glowing core held between two prongs
    'device': _c(32, 24, 8.5) + ''.join(_ln(32 + 13 * math.cos(math.radians(a)), 24 + 13 * math.sin(math.radians(a)), 32 + 18.5 * math.cos(math.radians(a)), 24 + 18.5 * math.sin(math.radians(a)), 3.6) for a in (-126, -90, -54))
              + cut('M12 14 L18.5 18 C15.5 28 17.5 36 25 41.5 H39 C46.5 36 48.5 28 45.5 18 L52 14 C59 27 55.5 41 45 48 H19 C8.5 41 5 27 12 14 Z') + _p('20,51 44,51 50,61.5 14,61.5'),
})
for k, body in H.items(): A[f'head_{k}'] = svg(64, 64, f'<g transform="translate(2 2) scale(.9375)">{body}</g>')

# Gear slots (the stats page's gear rows), 64x64 white.
GEAR = {
    # armor: a front-on chest plate with a V collar and two plate seams, separate angled shoulder plates
    'armor': cut('M21 12 H27 L32 19 L37 12 H43 L48 20 L46 59 H18 L16 20 Z M18 36 H46 V39 H18 Z M18 47 H46 V50 H18 Z')
             + cut('M1 21 L12 11 L16 12.5 L12.5 29 L3 32 Z') + cut('M63 21 L52 11 L48 12.5 L51.5 29 L61 32 Z'),
    # primary: an assault rifle facing right: stock, receiver with a top sight, shroud and barrel, angled magazine and grip
    'primary': cut('M2 23 L15 21 V33 L8 40 H2 Z M15 20 H44 V32 H15 Z M44 22 H55 V29 H44 Z M55 24 H63 V27 H55 Z M22 14 H36 V18.5 H22 Z '
                   'M32 32 H40 L43 47 H35.5 Z M18 32 H25.5 L22.5 45 H15 Z'),
    # secondary: the pistol from the ability bar
    'secondary': G2['pistol'],
    # sword: a Ranger's secondary (montotech, 1.1.9), the sword from the ability bar
    'sword': G2['slash'],
    # the other secondaries (montotech, 1.1.9), each the companion's own drawing from the ability bar or the class emblems
    # grenade launcher: a stubby launcher facing right: stock, a revolving drum with its chambers' seams, a wide barrel, two grips
    'launcher': cut('M2 22 H15 V33 L9 41 H2 Z') + cut('M17 15 H37 V41 H17 Z M17 22 H37 V24.5 H17 Z M17 31.5 H37 V34 H17 Z')
                + cut('M39 19 H57 V35 H39 Z') + cut('M59 16 H63 V38 H59 Z') + cut('M20 43 H30 L27 57 H17 Z') + cut('M43 37 H51 V49 H43 Z'),
    'gremlin': f'<g transform="translate(-4.6 -6) scale(.765)">{E["specialist"]}</g>',
    'psiamp': G2['psi'],
    'claymore': G2['claymore'],
    'axe': G3['axe'],
    # ripjack: a forearm cuff with two long blades, turned 45 degrees like the sword
    'ripjack': '<g transform="rotate(45 32 32)">' + cut('M20 36 L20 10 L28 -4 L28 36 Z M44 36 L44 10 L36 -4 L36 36 Z')
               + cut('M17 39 H47 V62 H17 Z M22 46 H42 V50 H22 Z') + '</g>',
    # heavy: a shoulder-fired launcher: a long tube with a wider muzzle and rear cap, a sight on top, the grip below
    'heavy': cut('M6 22 H50 V36 H6 Z M50 18 H62 V40 H50 Z M1 20 H6 V38 H1 Z M27 13 H38 V20 H27 Z M20 36 H28 L25.5 49 H17.5 Z'),
    # utility: a belt pouch with a loop on top, a curved flap seam and a buckle slot
    'utility': cut('M10 18 H54 V55 C54 57.5 52 60 49.5 60 H14.5 C12 60 10 57.5 10 55 Z M10 30 Q32 42 54 30 V33.5 Q32 45.5 10 33.5 Z M28 42 H36 V48 H28 Z')
               + cut('M20 10 H44 V18 H40 V14 H24 V18 H20 Z'),
    # grenade: the frag grenade from the ability bar
    'grenade': G2['grenade'],
    # pcs: a hexagonal implant chip with an inner ring and a core
    'pcs': cut('M32 4 L56 18 V46 L32 60 L8 46 V18 Z M32 12 L49 22 V42 L32 52 L15 42 V22 Z') + cut('M32 20 L42 26 V38 L32 44 L22 38 V26 Z M32 27 L36 29.5 V34.5 L32 37 L28 34.5 V29.5 Z'),
    # ammo: three rounds standing side by side, each a pointed bullet over its casing and rim
    'ammo': ''.join(cut(f'M{x} 28 C{x} 17 {x + 3} 10 {x + 6} 6 C{x + 9} 10 {x + 12} 17 {x + 12} 28 Z') + f'<rect x="{x}" y="30" width="12" height="24" {W}/><rect x="{x - 1}" y="55" width="14" height="4" {W}/>'
                    for x in (9, 26, 43)),
    # mission: a sealed case with a carry handle, a band and a latch
    'mission': cut('M22 18 V10 C22 8 24 6 26 6 H38 C40 6 42 8 42 10 V18 H37 V11 H27 V18 Z')
               + cut('M6 22 C6 20 8 18 10 18 H54 C56 18 58 20 58 22 V54 C58 56 56 58 54 58 H10 C8 58 6 56 6 54 Z M6 33 H58 V36 H6 Z M27 30 H37 V40 H27 Z')
               + f'<rect x="29.5" y="32.5" width="5" height="5" {W}/>',
}
for k, body in GEAR.items(): A[f'gear_{k}'] = svg(64, 64, body)


# The objective checkbox, as on the game's objective list: a small box with the panels' clipped top-left and bottom-right corners;
# a check (done) or a cross (failed) over it. 32x32.
A['chk_fill'] = svg(32, 32, f'<polygon points="{clipped(32, 32, 7)}" {W}/>')
A['chk_line'] = svg(32, 32, f'<polygon points="{clipped(32, 32, 7, 1.25)}" {S} stroke-width="2.5"/>')
A['chk_mark'] = svg(32, 32, '<polyline points="7,16 13,23 26,8" fill="none" stroke="#fff" stroke-width="4.5" stroke-linecap="square"/>')
A['chk_x'] = svg(32, 32, '<path d="M9 9 L23 23 M23 9 L9 23" stroke="#fff" stroke-width="4.5" stroke-linecap="square"/>')

def background(w, h):
    return svg(w, h, f'''<defs><radialGradient id="v" cx=".5" cy=".42" r=".8">
<stop offset="0" stop-color="#0E2A33"/><stop offset=".55" stop-color="#091A20"/><stop offset="1" stop-color="#040C10"/></radialGradient>
<pattern id="s" width="4" height="4" patternUnits="userSpaceOnUse"><rect width="4" height="1" fill="#5ED3E6" opacity=".035"/></pattern>
<pattern id="d" width="24" height="24" patternUnits="userSpaceOnUse" patternTransform="rotate(45)"><rect width="1" height="24" fill="#5ED3E6" opacity=".025"/></pattern></defs>
<rect width="{w}" height="{h}" fill="url(#v)"/><rect width="{w}" height="{h}" fill="url(#d)"/><rect width="{w}" height="{h}" fill="url(#s)"/>''')


# Mission kinds on the Geoscape page (0.4.11): 64x64 white masks, drawn for the companion (not the game's mission icons)
def _ms(body): return svg(64, 64, body)
A['ms_guerrilla'] = _ms(cut(ring(32, 32, 29, 24)) + cut('M36 9 L18 35 H30 L26 55 L46 27 H34 Z'))   # a strike: a bolt in a ring
A['ms_retaliation'] = _ms(cut('M32 6 L60 30 H53 V58 H11 V30 H4 Z M29 22 H35 L34 42 H30 Z M29.5 46 H34.5 V51 H29.5 Z'))   # a house, "!" in it
A['ms_supply'] = _ms(cut('M8 14 H56 V54 H8 Z M13 19 V49 H51 V19 Z') + '<path d="M14 20 L50 48 M50 20 L14 48 M8 34 H56" fill="none" stroke="#fff" stroke-width="5"/>')   # a crate
A['ms_council'] = _ms(cut(ring(32, 32, 29, 24)) + star(32, 34, 18))   # the Council: a star in a ring
A['ms_ufo'] = _ms(cut('M22 26 C22 16 42 16 42 26 Z M4 36 C8 28 56 28 60 36 C56 44 8 44 4 36 Z')
                  + '<path d="M16 46 L11 57 M32 46 V59 M48 46 L53 57" fill="none" stroke="#fff" stroke-width="3.5" stroke-linecap="round"/>')   # a saucer
A['ms_facility'] = _ms(cut('M32 4 L60 56 H4 Z M32 20 L48 50 H16 Z') + cut('M32 30 C37 30 40 35 40 38 C40 41 37 45 32 45 C27 45 24 41 24 38 C24 35 27 30 32 30 Z M32 34 A4 4 0 1 0 32.01 34 Z'))   # an alien site
A['ms_resistance'] = _ms(cut('M8 10 V58 H14 V36 C24 30 34 42 56 34 V10 C34 18 24 6 14 12 V10 Z'))   # a banner on a pole
A['ms_generic'] = _ms(cut('M32 4 C20 4 12 13 12 24 C12 38 32 60 32 60 C32 60 52 38 52 24 C52 13 44 4 32 4 Z M32 16 A8 8 0 1 0 32.01 16 Z'))   # a map pin


A['bg_1280x960'] = background(1280, 960)
A['bg_1240x1080'] = background(1240, 1080)


def render(assets, out_dir):
    """Rasterise every SVG through one headless Chrome page (canvas -> PNG data URLs)."""
    page = '<!DOCTYPE html><html><body><pre id=out></pre><script>(async()=>{const A=' + json.dumps(assets) + ''';
const out={};for(const [k,s] of Object.entries(A)){const w=+s.match(/width="(\\d+)"/)[1],h=+s.match(/height="(\\d+)"/)[1];
const img=new Image();img.src='data:image/svg+xml;base64,'+btoa(s);await img.decode();
const c=document.createElement('canvas');c.width=w;c.height=h;c.getContext('2d').drawImage(img,0,0);out[k]=c.toDataURL('image/png');}
document.getElementById('out').textContent=JSON.stringify(out);})();</script></body></html>'''
    with tempfile.TemporaryDirectory() as t:
        p = os.path.join(t, 'a.html')
        open(p, 'w').write(page)
        dom = subprocess.run([CHROME, '--headless=new', '--disable-gpu', '--virtual-time-budget=10000', '--dump-dom', 'file://' + p],
                             capture_output=True, text=True).stdout
    data = json.loads(html.unescape(re.search(r'<pre id="out">(.*?)</pre>', dom, re.S).group(1)))
    os.makedirs(out_dir, exist_ok=True)
    for k, url in data.items():
        open(os.path.join(out_dir, k + '.png'), 'wb').write(base64.b64decode(url.split(',', 1)[1]))
    return sorted(data)


if __name__ == '__main__':
    names = render(A, sys.argv[1])
    print(len(names), 'pictures:', ' '.join(names))
