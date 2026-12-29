# SPDX-FileCopyrightText: Copyright 2026 montotech
# SPDX-License-Identifier: GPL-3.0-or-later
"""Writes packages/XCOM2Tactical and packages/WaroftheChosenTactical (package.json, dualscreen/manifest.json, dualscreen/img,
dualscreen/font) for the XCOM 2 and War of the Chosen companions. The native module is native/modules/xcom2.cpp (dsmod-xcom2,
dsmod-xcom2-wotc); tools/build_release.sh adds it to the archive.

    python3 tools/xcom2/make_package.py [--art DIR]

The pictures are the companion's own artwork (design/assets.py draws them; nothing comes from the game) and the font is Barlow
Condensed (SIL Open Font License, design/font/OFL.txt, shipped with it). Without --art the pictures already in the packages are
kept; with --art DIR (the output of design/assets.py) they are replaced, the two backgrounds converted to JPEG.

Two layouts, chosen by the runtime from the pane's shape (canvas_alt "narrow", runtime 25):
    default  1280 x 960   4:3, Retroid Pocket Duo
    alt      1240 x 1080  AYN Thor (any pane narrower than 4:3)
Every widget is written from one function of the layout, giving `rect` (4:3) and `rect_alt` (Thor).
The runtime repeats with one stride, so a repeated widget whose stride differs between the layouts is written twice, one
copy per layout; the other layout gets the copy far off the canvas (never an empty rect: {0,0,0,0} means "whole canvas").
Pictures a module names (src_bind) go through sprite_map, which lists every picture under its own "file:" name.

Text sizes: the second screens are ~4" at ~400 ppi, so nothing is drawn under text_scale 3 (15 px) and reading text is 4+.
"""
import argparse
import json
import os
import shutil
import subprocess
import tempfile

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(os.path.dirname(HERE))
VERSION = '1.3.16'   # the release's version (the local test builds were 0.4.x)
TITLES = {
    '0100D0B00FB74001': ('XCOM 2 Tactical', 'D76A84B068F61C70', 'XCOM 2'),
    '0100D0B00FB74002': ('War of the Chosen Tactical', '2AA620F5ACDA9754', 'War of the Chosen'),
}

# XCOM's own scheme: cyan for the squad, red for the enemy, gold for warnings and actions
BG = '#FF061116'
PANEL, PANEL_HI = '#E00B1F26', '#F0102A33'
LINE, LINE_DIM = '#FF5ED3E6', '#FF2C4A52'
CYAN, PALE, TEXT, DIM, FAINT = '#FF5ED3E6', '#FF9ACBCB', '#FFE8F6F8', '#FF7A9CA3', '#FF3A5A62'
GOLD, RED, HP, DARK, EMPTY = '#FFF3C24F', '#FFE0393F', '#FF5CD16C', '#FF061116', '#FF1C3138'   # HP: the game's own green (CASH_HTML_COLOR, read live)
CLEAR = '#00000000'
ORANGE = '#FFF08A3C'
# the timer's colour as the game draws it (the module's timer_tone from XComGameState_UITimer.UiState, montotech 1.0.0): 0 gold
# (turns, and the game's warning yellow), 1 green (good: security level 1), 2 red (bad), 3 orange (the game's second warning)
TIMER_TONES = (GOLD, HP, RED, ORANGE)
SLICE = dict(fill='slice', slice=[18, 18, 18, 18])
BR = dict(fill='slice', slice=[24, 24, 24, 24])   # corner brackets
AWAY = -8000   # where a widget of the other layout is parked


class Lay:
    def __init__(self, **k): self.__dict__.update(k)


# 4:3, 1280x960 (Retroid Pocket Duo)
D = Lay(name='4:3', W=1280, H=960, hy=10, hh=76, top=96, th=36,
        cx=16, cw=580, rx=612, rw=652,
        cy=140, cs=102, ch=96,
        dy=140, dh=196, ey=346, eh=410, ay=768, ah=184,
        name_y=10, cls_y=46, hp_y=72, badge=64,
        cap_y=12, val_y=30, rule_y=84, wcap_y=94, wpn_y=112, hint_y=164,
        erow0=14, erow=44, esh=6, ahex=72, atile=104,
        pre_y=98, pre_h=96, hlist_y=206, row_y=250)
# AYN Thor, 1240x1080
T = Lay(name='thor', W=1240, H=1080, hy=12, hh=84, top=108, th=40,
        cx=16, cw=560, rx=592, rw=632,
        cy=156, cs=117, ch=110,
        dy=156, dh=232, ey=400, eh=460, ay=872, ah=196,
        name_y=12, cls_y=52, hp_y=82, badge=76,
        cap_y=16, val_y=36, rule_y=98, wcap_y=110, wpn_y=132, hint_y=196,
        erow0=20, erow=52, esh=7, ahex=80, atile=106,
        pre_y=112, pre_h=110, hlist_y=236, row_y=286)


# The squad's cards (4:3, Thor): six fit. War of the Chosen's have the Will bar under the health (montotech, 1.1.6): the gap between the
# cards and the space over the name give it its room. squad_h: six cards and the region's pad, or six showed the more-below fade
SQUAD_PLAIN = (dict(cs=102, ch=96, name_y=10, cls_y=46, hp_y=72, squad_h=618), dict(cs=117, ch=110, name_y=12, cls_y=52, hp_y=82, squad_h=708))
SQUAD_WILL = (dict(cs=102, ch=98, name_y=8, cls_y=42, hp_y=67, will_y=87, will_h=4, squad_h=618),
              dict(cs=117, ch=113, name_y=10, cls_y=48, hp_y=77, will_y=98, will_h=5, squad_h=708))


def pick(d, t):
    return lambda L: d if L is D else t


def W(kind, fn, **k):
    return dict({'type': kind, 'rect': list(fn(D)), 'rect_alt': list(fn(T))}, **k)


def img(src, fn, tint=None, **k):
    w = W('image', fn, src='file:img/' + src + ('' if '.' in src else '.png'), **k)
    if tint: w['tint'] = tint
    return w


def label(fn, text=None, bind=None, scale=4, color=TEXT, align='left', **k):
    w = W('label', fn, text_scale=scale, color=color, align=align, **k)
    if 'max_lines' in k and 'wrap_width' not in k: w['wrap_width'] = min(w['rect'][2], w['rect_alt'][2])   # cut with an ellipsis
    if text is not None: w['text'] = text
    if bind: w['bind_text'] = bind
    return w


def tap(fn, action, **k):
    return W('button', fn, text='', color=CLEAR, bg=CLEAR, on_tap=action, **k)


def gate(w, bind, lo=None, hi=None):
    w = dict(w, hide_bind=bind)
    if lo is not None: w['keep_min'] = lo
    if hi is not None: w['keep_max'] = hi
    return w


def gates(ws, bind, lo=None, hi=None):
    return [w if 'hide_bind' in w else gate(w, bind, lo, hi) for w in ws]


def away(r):
    return [AWAY, AWAY, max(r[2], 1), max(r[3], 1)]


def rep(ws, n, dy=(0, 0), dx=(0, 0), cols=0, show=None):
    """Repeat templates n times with a stride per layout (dy / dx = (4:3, Thor)); cols > 0 makes a grid (dy is the row step)"""
    out = []
    for w in ws:
        w = dict(w, repeat=n)
        # a widget with its own gate is left to it: the pages put their need_bind (in_mission, avenger) on those, one per widget
        # (0.4.12 put the row's show there and the squad's names and health drew over AWAITING DEPLOYMENT while a mission loaded)
        if show and 'hide_bind' not in w: w.update(hide_bind=show, keep_min=1)
        copies = [w] if dy[0] == dy[1] and dx[0] == dx[1] else [dict(w, rect_alt=away(w['rect_alt'])), dict(w, rect=away(w['rect']))]
        for k, c in enumerate(copies):
            sy, sx = (dy[1], dx[1]) if k == 1 else (dy[0], dx[0])
            if cols:
                c['repeat_cols'] = cols
                c['repeat_row_dy'] = sy
            elif sy:
                c['repeat_dy'] = sy
            if sx: c['repeat_dx'] = sx
            out.append(c)
    return out


def panel(fn, fill=PANEL, line=LINE_DIM, bold=False):
    return [img('panel_fill', fn, fill, **SLICE), img('panel_line_bold' if bold else 'panel_line', fn, line, **SLICE)]


def square_panel(fn, fill, line, t=2):
    """A panel with square corners: a filled rectangle and four edges t px wide"""
    edge = lambda e: lambda L: (lambda r: (r[0], r[1], r[2], t) if e == 0 else (r[0], r[1] + r[3] - t, r[2], t) if e == 1
                                else (r[0], r[1], t, r[3]) if e == 2 else (r[0] + r[2] - t, r[1], t, r[3]))(fn(L))
    return [W('rect', fn, color=CLEAR, bg=fill)] + [W('rect', edge(e), color=CLEAR, bg=line) for e in range(4)]


def heading(fn, text=None, bind=None, right=None, right_bind=None, color=CYAN):
    """A section heading: a tinted band fading out, an accent bar, caps; an optional note on the right"""
    ws = [img('grad_h', fn, color.replace('#FF', '#40')),
          img('bar_accent', lambda L: (fn(L)[0], fn(L)[1], 6, fn(L)[3]), color),
          label(lambda L: (fn(L)[0] + 18, fn(L)[1] + (fn(L)[3] - 25) // 2, 500, 25), text, bind, 5, color)]
    if right or right_bind:
        ws.append(label(lambda L: (fn(L)[0] + fn(L)[2] - 12, fn(L)[1] + (fn(L)[3] - 20) // 2, 320, 20), right, right_bind, 4, PALE,
                        'right'))
    return ws


def backgrounds():
    return [dict(img('bg_1280x960.jpg', lambda L: (0, 0, L.W, L.H)), rect_alt=away([0, 0, T.W, T.H])),
            dict(img('bg_1240x1080.jpg', lambda L: (0, 0, L.W, L.H)), rect=away([0, 0, D.W, D.H]))]


def title_bar(emblem, title=None, title_bind=None, sub=None, sub_bind=None):
    """The banner along the top: a cyan block with an emblem, a title and a line under it"""
    ws = panel(lambda L: (16, L.hy, L.W - 32, L.hh), '#F00A1C22', LINE)
    ws.append(img('end_turn', lambda L: (16, L.hy, 104, L.hh), CYAN))
    ws += emblem
    if sub is None and sub_bind is None:   # a title alone sits in the middle (the Geoscape's: montotech, 0.4.12 took its clock line away)
        ws.append(label(lambda L: (138, L.hy + (L.hh - 30) // 2, 640, 30), title, title_bind, 6, TEXT))
        return ws
    ws.append(label(lambda L: (138, L.hy + pick(10, 12)(L), 640, 30), title, title_bind, 6, TEXT))
    ws.append(label(lambda L: (138, L.hy + L.hh - pick(28, 32)(L), 700, 20), sub, sub_bind, 4, PALE))
    return ws


BACK_W = 180


def back_button():
    """BACK at the banner's right end: a filled cyan plate (the handheld's B stays the game's)"""
    bx = lambda L: L.W - 16 - BACK_W
    r = lambda L: (bx(L), L.hy + 6, BACK_W, L.hh - 12)
    mid = lambda L: L.hy + L.hh // 2
    return (panel(r, CYAN, CYAN, bold=True) +
            [img('chev_l', lambda L: (bx(L) + 18, mid(L) - 12, 48, 24), DARK),
             label(lambda L: (bx(L) + 76, mid(L) - 15, 120, 30), 'BACK', None, 6, DARK),
             tap(lambda L: (bx(L), L.hy, BACK_W, L.hh), 'go_tactical')])


def box(x, w, caption, bind, color, caption_bind=None):
    """A boxed counter in the banner (turn, timer)"""
    ws = panel(lambda L: (x(L), L.hy + 8, w, L.hh - 16), '#F014262B', color)
    ws.append(label(lambda L: (x(L) + w // 2, L.hy + 14, w, 15), caption, caption_bind, 3, color, 'center'))
    ws.append(label(lambda L: (x(L) + w // 2, L.hy + L.hh - pick(44, 48)(L), w, 30), None, bind, 6, TEXT if color == PALE else color, 'center'))
    return ws


# ---- the tactical page --------------------------------------------------------------------------------------------------

HUD_W, ET_W, TURN_W, TIMER_W, GAP = 130, 140, 110, 150, 12
SLOTS = (132, 128)   # one ability on the bar (4:3, Thor): 8 fit between the left edge and END TURN; a name wraps at the slot's width
SLOT = SLOTS[0]
SQ = dict(fill='slice', slice=[6, 6, 6, 6])   # the square tiles' 9-slice
PL = dict(fill='slice', slice=[14, 14, 14, 14])   # the ability plates' 9-slice (clipped top-right / bottom-left, as the game's ability icons)
NEG = RED   # a penalty in the shot breakdown
AMMO = '#FFA8EEF2'   # the game's ammo bar: a pale aqua
MaxTargets, TargetSlots = 30, 8   # the target heads under the shot panel, and how many show at once (the module's)


def header():
    emblem = [img('rank_3', lambda L: (48, L.hy + (L.hh - 44) // 2, 44, 44), DARK)]
    ws = title_bar(emblem, title_bind='op_name', sub_bind='o0_line')
    hud_x = lambda L: L.W - 16 - HUD_W
    turn_x = lambda L: hud_x(L) - GAP - TURN_W
    timer_x = lambda L: turn_x(L) - GAP - TIMER_W
    for k, tone in enumerate(TIMER_TONES):
        ws += gates(box(timer_x, TIMER_W, None, 'timer_text', tone, 'timer_cap'), 'timer_tone', k, k)
    ws += box(turn_x, TURN_W, 'TURN', 'turn_text', PALE)
    # the mission name and its emblem open the objective page
    ws.append(tap(lambda L: (16, L.hy, timer_x(L) - GAP - 16, L.hh), 'go_objective'))
    ws = gates(ws, 'in_mission', 1)
    # HUD settings: in a mission; says how much of the game's HUD is hidden
    first = len(ws)
    ws += hud_button('hud', 'go_hud')
    # the HUD button belongs to a mission: on the standby page it goes (need_bind, as its labels already have a gate)
    return ws[:first] + [dict(w, need_bind='in_mission') for w in ws[first:]]


def hud_button(pre, action):
    """HUD at the banner's right end: opens the HUD page; says how much of the game's HUD is hidden (<pre>_hidden, <pre>_short)"""
    hud_x = lambda L: L.W - 16 - HUD_W
    hb = lambda L: (hud_x(L), L.hy + 8, HUD_W, L.hh - 16)
    ws = panel(hb, PANEL_HI, CYAN)
    ws.append(gate(label(lambda L: (hud_x(L) + HUD_W // 2, L.hy + (L.hh - 25) // 2, HUD_W, 25), 'HUD', None, 5, CYAN, 'center'),
                   pre + '_hidden', None, 0))
    ws.append(gate(label(lambda L: (hud_x(L) + HUD_W // 2, L.hy + 16, HUD_W, 20), 'HUD', None, 4, CYAN, 'center'), pre + '_hidden', 1))
    ws.append(gate(label(lambda L: (hud_x(L) + HUD_W // 2, L.hy + L.hh - 36, HUD_W, 15), None, pre + '_short', 3, GOLD, 'center'),
                   pre + '_hidden', 1))
    ws.append(tap(lambda L: (hud_x(L), L.hy, HUD_W, L.hh), action))
    return ws


MaxSquad = 12      # the module's MaxSquad
MaxEnemies = 24    # the module's MaxEnemies: the enemies list scrolls (montotech, 1.0.5)
ENEMY_SCROLLS = []   # enemies() fills it
CONTACT_SCROLLS = []   # objective_page() fills it
SQUAD_SCROLLS = []   # squad() fills it: the tactical page's squad list region
ABIL_SCROLLS = []    # abilities() fills it: the ability row's sideways drag (one region per layout)
MaxAbilities = 16    # xcom_module.cpp


def squad():
    ws = gates(heading(lambda L: (L.cx, L.top, L.cw, L.th), 'SQUAD', right_bind='squad_title_count'), 'in_mission', 1)
    ws += gates([img('eye', lambda L: (L.cx + 120, L.top + (L.th - 18) // 2, 27, 18), CYAN),
                 label(lambda L: (L.cx + 156, L.top + (L.th - 20) // 2, 200, 20), 'CONCEALED', None, 4, CYAN)], 'squad_concealed', 1)

    def at(dx, dy, w, h):   # dx, dy, w, h may be functions of the layout
        f = lambda v, L: v(L) if callable(v) else v
        return lambda L: (L.cx + f(dx, L), L.cy + f(dy, L), f(w, L), f(h, L))

    full = lambda L: (L.cx, L.cy, L.cw, L.ch)
    bs = lambda L: L.badge
    tx = lambda L: L.badge + 30   # the text column
    c = panel(full)
    c += gates([img('panel_fill', full, PANEL_HI, **SLICE), img('panel_line_bold', full, LINE, **SLICE),
                img('bar_accent', lambda L: (L.cx, L.cy + 18, 6, L.ch - 36), CYAN)], 's{i}_sel', 1)
    # the class emblem (the companion's own) with the rank on its corner
    by = lambda L: (L.ch - L.badge) // 2
    pf = at(14, by, bs, bs)
    em = at(lambda L: 14 + L.badge // 6, lambda L: by(L) + L.badge // 6, lambda L: L.badge * 2 // 3, lambda L: L.badge * 2 // 3)
    c += [img('panel_fill', pf, '#FF08161B', **SLICE), img('soldier_glow', pf, '#305ED3E6'),
          W('image', em, src_bind='s{i}_emblem', tint=PALE)]
    c.append(gate(W('image', em, src_bind='s{i}_emblem', tint=CYAN), 's{i}_sel', 1))
    c.append(img('panel_line', pf, LINE_DIM, **SLICE))
    c.append(img('hex_fill', at(lambda L: 14 + L.badge - 22, lambda L: by(L) + L.badge - 26, 32, 32), DARK))
    c.append(W('image', at(lambda L: 14 + L.badge - 20, lambda L: by(L) + L.badge - 24, 28, 28), src_bind='s{i}_rank_img', tint=GOLD))
    # cover: full shield (full cover), half shield (half cover), a gold outline on a dim fill (no cover)
    sh = at(lambda L: L.cw - 16 - 3 * 22 - 2 * 6 - 40, lambda L: L.name_y + 1, 24, 29)
    c += gates([img('shield_fill', sh, CYAN)], 's{i}_cover', 2, 2)
    c += gates([img('shield_line', sh, CYAN), img('shield_half', sh, CYAN)], 's{i}_cover', 1, 1)
    c += gates([img('shield_fill', sh, '#50F3C24F'), img('shield_line', sh, GOLD)], 's{i}_cover', 0, 0)
    # name and actions; class (or a status in its place) and the utility item; health
    # a long name is cut with an ellipsis short of the cover shield (montotech, 0.4.11: it ran over the shield and the action pips)
    c.append(label(at(tx, lambda L: L.name_y, lambda L: L.cw - 16 - 3 * 22 - 2 * 6 - 40 - 10 - tx(L), 30), None, 's{i}_name', 6, TEXT,
                   max_lines=1))
    c.append(W('pips', at(lambda L: L.cw - 16 - 3 * 22 - 2 * 6, lambda L: L.name_y + 4, 22, 22), src='file:img/pip_ap.png',
               bind='s{i}_ap', max_bind='s{i}_ap_max', gap=6, tint=CYAN, bg=EMPTY))
    c.append(gate(label(at(tx, lambda L: L.cls_y, 250, 20), None, 's{i}_cls', 4, PALE), 's{i}_tag_show', None, 0))
    for k, color in ((0, CYAN), (1, GOLD), (2, RED)):
        c.append(gate(label(at(tx, lambda L: L.cls_y, 250, 20), None, 's{i}_tag', 4, color), 's{i}_tag_color', k, k))
    c.append(label(at(lambda L: L.cw - 16, lambda L: L.cls_y, 200, 20), None, 's{i}_item', 4, DIM, 'right'))
    for state, color in ((0, HP), (1, GOLD)):
        c.append(gate(W('pips', at(tx, lambda L: L.hp_y, 22, 16), src='file:img/pip_hp.png', bind='s{i}_hp', max_bind='s{i}_hp_max',
                        gap=4, tint=color, bg=EMPTY), 's{i}_hp_state', state, state))
    c.append(label(at(lambda L: L.cw - 16, lambda L: L.hp_y - 2, 100, 20), None, 's{i}_hp_text', 4, TEXT, 'right'))
    if WOTC:   # Will under the health, as the game's own thin bar (montotech, 1.1.6): green ready, gold tired, red shaken (s{i}_will_state)
        # (frame 0: the runtime's default 2 px outline in the fill's colour made a 5 px bar look full: montotech, 1.1.7)
        for state, color in ((0, HP), (1, GOLD), (2, RED)):
            c.append(gate(W('bar', at(tx, lambda L: L.will_y, 256, lambda L: L.will_h), bind='s{i}_will', max_bind='s{i}_will_max',
                            color=color, bg=EMPTY, frame=0), 's{i}_will_state', state, state))
    # a fallen soldier greys out; tapping a card selects that soldier in the game
    c.append(gate(img('panel_fill', full, '#B0060A0C', **SLICE), 's{i}_dead', 1))
    c.append(gate(img('panel_fill', full, '#90060A0C', **SLICE), 's{i}_done', 1))   # no actions left this turn
    # out of action points but a free action left (Evac in the zone; the game's own cache, see FreeActions): a lighter dim, and over
    # the empty action pips a hollow cyan one for each (montotech, 0.4.34)
    c.append(gate(img('panel_fill', full, '#48060A0C', **SLICE), 's{i}_free', 1, 2))
    c.append(gate(W('pips', at(lambda L: L.cw - 16 - 3 * 22 - 2 * 6, lambda L: L.name_y + 4, 22, 22), src='file:img/pip_ap_line.png',
                    bind='s{i}_free', max_bind='s{i}_free', gap=6, tint=CYAN, bg='#00000000'), 's{i}_free', 1, 2))
    c.append(tap(full, 'soldier', payload='{i}'))
    # the cards scroll by drag once there are more than six (a VIP, a mind-controlled enemy: montotech, 0.4.18); the module's MaxSquad
    area = lambda L: (L.cx, L.cy, L.cw, L.squad_h)
    SQUAD_SCROLLS[:] = scroll_regions('squad', area, (D.cs, T.cs), 'squad_count', cols=1, show='in_mission')
    return ws + scrolled(rep(c, MaxSquad, dy=(D.cs, T.cs), show='s{i}_show'), 'squad') + more_fade('squad', area)


def detail():
    """The soldier the game has selected (or the one tapped): stats, weapon, state"""
    py = lambda L: L.dy
    ws = heading(lambda L: (L.rx, L.top, L.rw, L.th), bind='d_name', right_bind='d_cls')
    ws += panel(lambda L: (L.rx, py(L), L.rw, L.dh), PANEL, LINE)
    for k, (name, bind) in enumerate((('AIM', 'd_aim'), ('MOBILITY', 'd_mob'), ('WILL', 'd_will'), ('DEFENSE', 'd_def'))):
        cx = lambda L, k=k: L.rx + 22 + k * (L.rw - 44) // 4
        ws.append(label(lambda L, cx=cx: (cx(L), py(L) + L.cap_y, 140, 15), name, None, 3, DIM))
        ws.append(label(lambda L, cx=cx: (cx(L), py(L) + L.val_y, 140, 40), None, bind, 8, TEXT))
    ws.append(W('rect', lambda L: (L.rx + 22, py(L) + L.rule_y, L.rw - 44, 2), color=CLEAR, bg='#405ED3E6'))
    ws.append(label(lambda L: (L.rx + 22, py(L) + L.wcap_y, 240, 15), 'PRIMARY WEAPON', None, 3, DIM))
    ws.append(label(lambda L: (L.rx + L.rw - 22, py(L) + L.wcap_y - 2, 300, 20), None, 'd_state', 4, CYAN, 'right'))
    ws.append(label(lambda L: (L.rx + 22, py(L) + L.wpn_y, 360, 25), None, 'd_weapon', 5, TEXT))
    ws.append(W('pips', lambda L: (L.rx + L.rw - 22 - 6 * 22, py(L) + L.wpn_y + 4, 18, 16), src='file:img/pip_ammo.png',
                bind='d_ammo', max_bind='d_clip', gap=4, tint=PALE, bg=EMPTY))
    # a long line (COULD NOT SWITCH TO ..., a long name) goes to the smaller size, clear of STATS & GEAR (xcom_module.cpp)
    hw = lambda L: L.rw - 22 - 212 - 12
    ws.append(dict(label(lambda L: (L.rx + 22, py(L) + L.hint_y, hw(L), 20), None, 'd_hint', 4, GOLD), need_bind='!d_hint_small'))
    ws.append(dict(label(lambda L: (L.rx + 22, py(L) + L.hint_y + 3, hw(L), 15), None, 'd_hint', 3, GOLD), need_bind='d_hint_small'))
    chip = lambda L: (L.rx + L.rw - 16 - 196, py(L) + L.hint_y - 9, 196, 38)
    ws += panel(chip, PANEL_HI, CYAN)
    ws.append(label(lambda L: (chip(L)[0] + 98, py(L) + L.hint_y, 196, 20), 'STATS & GEAR', None, 4, CYAN, 'center'))
    ws.append(tap(lambda L: (L.rx, L.top, L.rw, L.dy + L.dh - L.top), 'go_soldier'))
    return gates(ws, 'right_view', 1, 1)


def enemies():
    py = lambda L: L.ey + L.th + 8
    ph = lambda L: L.eh - L.th - 8
    ws = heading(lambda L: (L.rx, L.ey, L.rw, L.th), 'ENEMIES', right_bind='enemy_title_count', color=RED)
    ws += panel(lambda L: (L.rx, py(L), L.rw, ph(L)), PANEL, '#C0E0393F')
    ws.append(label(lambda L: (L.rx + L.rw // 2, py(L) + ph(L) - 26, L.rw, 15), None, 'enemy_summary', 3, DIM, 'center'))
    ws = gates(ws, 'right_view', 1, 1)
    hb = lambda L: (L.rx + 14, py(L) + L.erow0 - 7, 34, 34)
    # an enemy the selected soldier cannot target (e{i}_out: no ability of theirs lists it): its head on grey, as the game greys
    # the heads it cannot take (montotech, 1.0.0: a dimmed row read as hurt, not as out of reach)
    row = [dict(img('sq_fill', hb, RED, **SQ), need_bind='!e{i}_out'), dict(img('sq_fill', hb, OUT_GREY, **SQ), need_bind='e{i}_out'),
           dict(gate(img('sq_fill', hb, LOST, **SQ), 'e{i}_lostsq', 1, 1), need_bind='!e{i}_out'),   # the Lost: green, as the game shows them
           W('image', lambda L: (L.rx + 16, py(L) + L.erow0 - 5, 30, 30), src_bind='e{i}_head', tint=TEXT),
           dict(label(lambda L: (L.rx + 60, py(L) + L.erow0, L.rw - 18 - 10 * 20 - 60 - 60, 20), None, 'e{i}_name', 4, TEXT, max_lines=1),
                need_bind='!e{i}_tag'),
           # with NO TARGET beside it the name stops short of the word (a Chosen's sits further left, before the arrows)
           dict(gate(label(lambda L: (L.rx + 60, py(L) + L.erow0, L.rw - 18 - 10 * 20 - 14 - 104 - 60, 20), None, 'e{i}_name', 4, TEXT,
                           max_lines=1), 'e{i}_tag', 1, 1), need_bind='e{i}_show'),
           dict(gate(label(lambda L: (L.rx + 60, py(L) + L.erow0, L.rw - 18 - 10 * 20 - 60 - 104 - 60, 20), None, 'e{i}_name', 4, TEXT,
                           max_lines=1), 'e{i}_tag', 2, 2), need_bind='e{i}_show'),
           ]   # the name stops short of the pips (and a Chosen's PROFILE arrows)
    # health as pips in a 200 px slot ending 18 px short of the panel's edge (montotech, 0.4.45: a Chosen's 20+ pips ran off the
    # Thor's screen): up to 10 one row as before; more in two half-height rows, 10 a row up to 20 health, 15 a row up to 30. The
    # module caps the count at 30, says which (e{i}_hp_size) and splits the pips between the rows (e{i}_hp_a / _b)
    x0 = lambda L: L.rx + L.rw - 18 - 10 * 20
    row.append(gate(W('pips', lambda L: (x0(L), py(L) + L.erow0 + 3, 16, 14), src='file:img/pip_hp.png', bind='e{i}_hp',
                      max_bind='e{i}_hp_max', gap=4, tint=RED, bg=EMPTY), 'e{i}_hp_size', 0, 0))
    # its armor after the health in gold hexagons, as the game's own bar (montotech, 1.0.7; armor, not shield, 1.0.8), packed together
    # right after the health (one row) or its first row (two rows) (x_bind: the health slots before them) (montotech, 1.0.8: the
    # per-slot ones in two rows were small and spread out). Its shield: an orange bar over the health (the game's own; esh px tall: rows a little taller for it, montotech 1.0.8)
    row.append(gate(W('pips', lambda L: (x0(L), py(L) + L.erow0 + 2, 11, 16), src='file:img/pip_sh.png', bind='e{i}_ar',
                      max_bind='e{i}_ar', gap=2, tint=GOLD, bg=EMPTY, x_bind='e{i}_ar_x', x_scale=20), 'e{i}_hp_size', 0, 0))
    row.append(gate(W('pips', lambda L: (x0(L), py(L) + L.erow0 - 1 - L.esh, 16, L.esh), src='file:img/pip_hp.png', bind='e{i}_sh',
                      max_bind='e{i}_sh', gap=4, tint=ORANGE, bg=EMPTY), 'e{i}_hp_size', 0, 1))
    for size, (pw, gap) in ((1, (16, 4)), (2, (10, 3))):
        for part, dy in (('a', 2), ('b', 11)):
            row.append(gate(W('pips', lambda L, pw=pw, dy=dy: (x0(L), py(L) + L.erow0 + dy, pw, 7), src='file:img/pip_hp.png',
                              bind=f'e{{i}}_hp_{part}', max_bind=f'e{{i}}_hp_{part}_max', gap=gap, tint=RED, bg=EMPTY),
                            'e{i}_hp_size', size, size))
        row.append(gate(W('pips', lambda L, pw=pw, gap=gap: (x0(L) + gap, py(L) + L.erow0 + 2, 11, 16), src='file:img/pip_sh.png',
                          bind='e{i}_ar', max_bind='e{i}_ar', gap=2, tint=GOLD, bg=EMPTY, x_bind='e{i}_ar_x', x_scale=pw + gap),
                        'e{i}_hp_size', size, size))
    row.append(gate(W('pips', lambda L: (x0(L), py(L) + L.erow0 - 1 - L.esh, 10, L.esh), src='file:img/pip_hp.png', bind='e{i}_sh',
                      max_bind='e{i}_sh', gap=3, tint=ORANGE, bg=EMPTY), 'e{i}_hp_size', 2, 2))
    if WOTC:   # a Chosen's row opens its profile (montotech, 1.0.0): its weaknesses, strengths and health on a page of its own
        hit = lambda L: (L.rx + 6, py(L) + L.erow0 - 10, L.rw - 12, L.erow - 6)
        row[2:2] = [gate(r, 'e{i}_chosen', 1, 1) for r in square_panel(hit, '#30E0393F', '#90E0393F')]   # under the head and name
        row += [gate(img('chev_r', lambda L: (x0(L) - 50, py(L) + L.erow0 + 1, 36, 18), CYAN), 'e{i}_chosen', 1, 1),
                # the whole row and half of each row beside it (montotech, 1.0.0: one row, 44 px on the Thor, was hard to hit; the
                # other rows take no taps)
                gate(tap(lambda L: (L.rx, py(L) + L.erow0 - 10 - L.erow // 2, L.rw, L.erow - 2 + L.erow), 'go_chosen'), 'e{i}_chosen', 1, 1)]
    # and a word for it, before the health (montotech, 1.0.0: grey and NO TARGET, picked over grey alone)
    tx = lambda L: x0(L) - 14
    # e{i}_tag: 1 here, 2 short of a Chosen's PROFILE arrows, 0 none (also while the shot panel covers the list)
    row.append(gate(label(lambda L: (tx(L), py(L) + L.erow0 + 3, 200, 15), 'NO TARGET', None, 3, OUT_TEXT, 'right'), 'e{i}_tag', 1, 1))
    if WOTC:
        row.append(gate(label(lambda L: (x0(L) - 60, py(L) + L.erow0 + 3, 200, 15), 'NO TARGET', None, 3, OUT_TEXT, 'right'),
                        'e{i}_tag', 2, 2))
    # every enemy in sight, in a list that scrolls by drag past the eight rows that show (montotech, 1.0.5); the summary line stays below
    area = lambda L: (L.rx, py(L), L.rw, ph(L) - 34)
    ENEMY_SCROLLS[:] = scroll_regions('enemies', area, (D.erow, T.erow), 'enemy_count', cols=1, show='enemy_list')
    return ws + scrolled(rep(row, MaxEnemies, dy=(D.erow, T.erow), show='e{i}_show'), 'enemies') + \
        [dict(w, need_bind='enemy_list') for w in more_fade('enemies', area)]


LOST = '#FF7F9A57'   # the Lost: the green the game draws their heads in (its target row, sampled from the Thor's screen, montotech 1.0.1)
SHRED_GREY = '#FF7C8488'
SHRED_LINE = '#C0283236'   # its slash (montotech, 1.1.2: a subtle line through it, as the game's)   # armor the aimed shot would shred (the game greys those hexagons; montotech, 1.1.0: grey, not red)
OUT_GREY = '#FF5C686D'   # an enemy the selected soldier cannot target: its head's square (enemies(), the objective page's contacts)
OUT_TEXT = '#FF9AA7AC'


# the game's ability icon colours (UIUtilities_Colors, as its bar uses them: xcom_module.cpp Tint): normal, perk, objective /
# commander, psionic, debuff (montotech, 0.4.41: the bottom screen's icons in the top screen's colours)
ABIL_TINTS = [PALE, '#FFFEF4CB', '#FF53B45E', '#FFB6B3E3', '#FFBF1E2E']


def abilities():
    """The game's ability bar along the bottom, centred as in the game: square tiles (corner brackets on the one the game has
    picked), the game's button prompt under one that has a shortcut, END TURN at the right end (CANCEL in its place while an
    ability is picked or aimed). A tap selects the ability in the game and aims it; a tap on the one being aimed uses it.
    END TURN takes two taps: the first arms it (CONFIRM for 3 s), the second presses the game's own button."""
    ws = gates(panel(lambda L: (16, L.ay, L.W - 32, L.ah), '#E8081A20', LINE), 'in_mission', 1)
    et_x = lambda L: L.W - 24 - ET_W
    slot = pick(*SLOTS)
    sx = lambda L: 24   # slot x 8 from here; the module's abil_pad (8 - count) shifts the row half a slot each
    ts = lambda L: L.atile
    tx = lambda L: sx(L) + (slot(L) - ts(L)) // 2
    ty = lambda L: L.ay + 12
    ic = lambda L: 64
    tile = lambda L: (tx(L), ty(L), ts(L), ts(L))
    one = [img('plate_fill', tile, '#FF0B1F26', **PL), img('plate_line', tile, LINE_DIM, **PL)]
    br = lambda L: (tx(L) - 7, ty(L) - 7, ts(L) + 14, ts(L) + 14)
    one += gates([img('plate_fill', tile, '#505ED3E6', **PL), img('plate_line', tile, CYAN, **PL), img('brackets', br, TEXT, **BR)], 'a{i}_sel', 1)
    # not usable now: the whole tile filled a light grey (0.4.11; was the word UNAVAILABLE)
    # ready 0 only: an unused slot publishes -1 (0.4.12: <= 0 drew a grey square on every empty slot)
    one.append(gate(img('plate_fill', tile, '#4A9AA5A8', **PL), 'a{i}_ready', 0, 0))
    # icons and names in the soft blue of the banner's subtitle, not white (montotech, 0.4.11)
    one.append(W('image', lambda L: (tx(L) + (ts(L) - ic(L)) // 2, ty(L) + (ts(L) - ic(L)) // 2 - 2, ic(L), ic(L)), src_bind='a{i}_icon',
                 tint_bind='a{i}_tint', tint_colors=[FAINT] + ABIL_TINTS))
    one.append(label(lambda L: (tx(L) + 7, ty(L) + 6, 90, 20), None, 'a{i}_note', 4, GOLD))   # charges, x1 (between 0.4.10's 3 and 0.4.11's 5)
    # the game's button prompt (X on Overwatch), on the tile's lower edge
    # the badge's centre on the tile's bottom outline (montotech, 0.4.11; measured: 0.5 px above its middle row); 32 px, 10% under
    # 0.4.11's 36 (montotech, 0.4.12), about the same centre
    kb = lambda L: (tx(L) + ts(L) // 2 - 16, ty(L) + ts(L) - 18, 32, 32)
    # the only prompt the bar shows is X (xcom_module.cpp: Overwatch), drawn as an image: wider than the condensed font's X
    # the X centred on the circle exactly: the circle's centre is kb + 18 both ways (0.4.10 had the X's box 1 px right of it)
    # Reload's Y in the same box as the X (montotech, 1.0.0): a{i}_key_show 1 is X, 2 is Y
    one.append(gate(img('btn', kb, PALE), 'a{i}_key_show', 1))
    one.append(gate(img('key_x', lambda L: (kb(L)[0] + 9, kb(L)[1] + 8, 14, 16), DARK), 'a{i}_key_show', 1, 1))
    one.append(gate(img('key_y', lambda L: (kb(L)[0] + 9, kb(L)[1] + 9, 14, 16), DARK), 'a{i}_key_show', 2, 2))   # 1 px under the X's box (montotech, 1.0.0)
    ny = lambda L: ty(L) + ts(L) + 18
    for small, sc in ((0, 4), (1, 3)):
        for ready, color in ((0, DIM), (1, PALE)):
            w = label(lambda L: (sx(L) + slot(L) // 2, ny(L), slot(L), sc * 5), None, 'a{i}_name', sc, color, 'center',
                      wrap_width=min(SLOTS) - 2, max_lines=2, line_gap=4 if sc == 4 else 5)
            one.append(dict(gate(w, 'a{i}_ready', ready, ready), need_bind='a{i}_small' if small else 'a{i}_big'))   # a{i}_big, not !a{i}_small: before the
            # module's first values every bind is 0, and eight names flashed as dashes when a game started (montotech, 1.3.2)
    # the badge is centred on (+ts-7, +7); the number 1 px right of that, where its ink looks centred (montotech chose it, 2026-12-16)
    one += gates([img('hex_fill', lambda L: (tx(L) + ts(L) - 26, ty(L) - 12, 38, 38), GOLD),
                  label(lambda L: (tx(L) + ts(L) - 6, ty(L) - 4, 34, 20), None, 'a{i}_cd_text', 4, DARK, 'center')], 'a{i}_cd_show', 1)
    one.append(tap(lambda L: (sx(L), L.ay, slot(L), L.ah), 'ability', payload='{i}'))
    # up to 16 abilities, 8 in view (montotech, 0.4.28): a swipe on the row pages it four tiles, and the module glides it to keep the
    # game's picked ability in view (0.4.29). The module publishes the row's x per layout (abil_x_d / abil_x_t: centring when it
    # fits, minus the scroll); a scroll region that never scrolls clips the row to its eight slots. Fades with a chevron mark the
    # side with more (abil_lmore / abil_rmore).
    out = []
    for w in rep(one, MaxAbilities, dx=SLOTS, show='a{i}_show'):
        thor = w['rect'][0] == AWAY
        out.append(dict(w, x_bind='abil_x_t' if thor else 'abil_x_d', x_scale=1))
    swipe = [dict(W('rect', lambda L: (24, L.ay, 8 * slot(L), L.ah), color=CLEAR, bg=CLEAR), on_swipe_left='abil_next',
                  on_swipe_right='abil_prev', swipe_px=40, need_bind='in_mission')]
    ws += swipe + scrolled(out, 'abil')
    ABIL_SCROLLS[:] = []
    for lay, sid in ((D, 'abil_d'), (T, 'abil_t')):
        r = [24, lay.ay - 14, 8 * SLOTS[0 if lay is D else 1], lay.ah + 14]
        ABIL_SCROLLS.append({'id': sid, 'rect': r if lay is D else away(r), 'rect_alt': away(r) if lay is D else r,
                             'show_bind': 'in_mission', 'content_h': 1})   # never scrolls: it only clips the row
        x, y, w, h = r
        # the left fade starts inside the panel's border (the panel is at x 16, its line 2 px: 1.0.0's fade from x - 8 covered it, montotech)
        # and below its cut top-left corner (about 16 px; a fade from the row's top covered the corner's diagonal, montotech); the left
        # chevron is a single one inside the border, clear of the first tile (the three at x - 14 sat across the line, montotech)
        for side, rect, flip, chev, cr in (('abil_lmore', [x - 5, y + 32, 69, h - 40], False, 'chev_l1', [x - 4, y + h // 2 - 16, 12, 18]),
                                           ('abil_rmore', [x + w - 64, y + 18, 72, h - 26], True, 'chev_r1', [x + w - 10, y + h // 2 - 16, 12, 18])):
            for rr, src, tint, extra in ((rect, 'grad_h', '#F0081A20', {'flip_x': flip}), (cr, chev, CYAN, {})):
                ws.append(dict({'type': 'image', 'rect': rr if lay is D else away(rr), 'rect_alt': away(rr) if lay is D else rr,
                                'src': 'file:img/' + src + '.png', 'tint': tint, 'hide_bind': side, 'keep_min': 1,
                                'need_bind': 'in_mission'}, **extra))
    ws.append(gate(W('rect', lambda L: (et_x(L) - 14, L.ay + 18, 2, L.ah - 36), color=CLEAR, bg='#605ED3E6'), 'in_mission', 1))
    # END TURN: the game's own button (Minus), kept apart from the HUD button; two taps
    et = lambda L: (et_x(L), L.ay + 14, ET_W, L.ah - 28)
    mid = lambda L: L.ay + L.ah // 2
    # two gates: gates() leaves a widget that already has one alone, so et_show goes on as need_bind (shown while it is non-zero)
    need = lambda ws, b: [dict(w, need_bind=b) for w in ws]
    ws += need(gates([img('end_turn', et, GOLD),
                       label(lambda L: (et_x(L) + ET_W // 2, mid(L) - 34, ET_W, 30), 'END', None, 6, DARK, 'center'),
                       label(lambda L: (et_x(L) + ET_W // 2, mid(L) + 6, ET_W, 30), 'TURN', None, 6, DARK, 'center'),
                       tap(et, 'end_turn')], 'et_armed', None, 0), 'et_show')
    cb = lambda L: (et_x(L) + 14, mid(L) - 24, ET_W - 28, 48)
    ws += need(gates(panel(et, '#F0102A33', GOLD, bold=True) +
                     [img('panel_fill', cb, GOLD, **SLICE),
                      label(lambda L: (et_x(L) + ET_W // 2, mid(L) - 10, ET_W, 20), 'CONFIRM', None, 4, DARK, 'center'),
                      tap(et, 'end_turn')], 'et_armed', 1), 'et_show')
    # CANCEL: back out of the ability menu or aiming (B)
    ws += gates(panel(et, '#F0102A33', CYAN, bold=True) +
                [img('btn_line', lambda L: (et_x(L) + ET_W // 2 - 20, mid(L) - 48, 40, 40), CYAN),
                 label(lambda L: (et_x(L) + ET_W // 2, mid(L) - 38, 40, 20), 'B', None, 4, CYAN, 'center'),
                 label(lambda L: (et_x(L) + ET_W // 2, mid(L) + 6, ET_W, 30), 'CANCEL', None, 6, CYAN, 'center'),
                 tap(et, 'cancel')], 'cancel_show', 1)
    return ws


def shot_panel():
    """While an ability is picked or aimed, the right column shows what the game's shot HUD says, laid out like it: the name
    on a plate between chevrons, the help text, then HIT with its breakdown on the left and DAMAGE / CRIT on the right"""
    x = lambda L: L.rx
    w = lambda L: L.rw
    y0 = lambda L: L.top
    h = lambda L: L.ey + L.eh - L.top
    cx = lambda L: x(L) + w(L) // 2
    # opaque: it slides in over the soldier's panel (0.4.21), whose widgets fade out meanwhile (UNDER_ANIM: through the cut top-left
    # corner they showed until hidden, then popped: montotech, 0.4.23)
    ws = panel(lambda L: (x(L), y0(L), w(L), h(L)), '#FF050C10', LINE)
    # name plate
    pw = lambda L: w(L) - 120
    plate = lambda L: (cx(L) - pw(L) // 2, y0(L) + 20, pw(L), 60)
    ws += panel(plate, '#FF0B1F26', CYAN)
    ws += [img('chev_r', lambda L: (plate(L)[0] + 14, y0(L) + 38, 48, 24), CYAN),
           img('chev_l', lambda L: (plate(L)[0] + pw(L) - 62, y0(L) + 38, 48, 24), CYAN),
           # a long name steps down a size so it clears the chevrons (montotech, 0.4.27: THROW FLASHBANG GRENADE ran under them);
           # the module picks the size by the font's widths over the narrower layout's room (ShotNameWidth)
           gate(label(lambda L: (cx(L), y0(L) + 35, pw(L) - 140, 30), None, 'shot_name', 6, TEXT, 'center'), 'shot_name_small', 0, 0),
           gate(label(lambda L: (cx(L), y0(L) + 38, pw(L) - 140, 26), None, 'shot_name', 5, TEXT, 'center'), 'shot_name_small', 1, 1),
           gate(label(lambda L: (cx(L), y0(L) + 41, pw(L) - 140, 22), None, 'shot_name', 4, TEXT, 'center'), 'shot_name_small', 2, 2),
           dict(label(lambda L: (cx(L), y0(L) + 98, w(L) - 60, 20), None, 'shot_help', 4, PALE, 'center', wrap_width=min(D.rw, T.rw) - 70,
                      max_lines=3, line_gap=6), need_bind='!tgt_show'),   # the aimed enemy takes its place (below)
           W('rect', lambda L: (x(L) + 24, y0(L) + 182, w(L) - 48, 2), color=CLEAR, bg='#605ED3E6')]
    ws = gates(ws, 'shot_open', 1)
    # the enemy aimed at, in the help text's place (montotech, 0.4.19): its name, shield, armor and health, and its health as pips with what the
    # shot's damage would take marked, in the top screen's colours (montotech, 1.1.5): grey the least damage, gold the most; red what is left
    ws += gates([label(lambda L: (x(L) + 30, y0(L) + 96, w(L) - 300, 30), None, 'tgt_name', 5, TEXT, max_lines=1),
                 label(lambda L: (x(L) + w(L) - 30, y0(L) + 100, 260, 20), None, 'tgt_hp_text', 4, PALE, 'right')], 'tgt_show', 1)
    ws.append(gate(label(lambda L: (x(L) + w(L) - 30, y0(L) + 140, 200, 20), None, 'tgt_note', 4, GOLD, 'right'), 'tgt_note_lethal', 0, 0))
    ws.append(gate(label(lambda L: (x(L) + w(L) - 30, y0(L) + 140, 200, 20), None, 'tgt_note', 4, RED, 'right'), 'tgt_note_lethal', 1, 1))
    for big, (pw, ph, gap) in ((0, (22, 16, 4)), (1, (14, 14, 3))):
        r = lambda L, pw=pw, ph=ph: (x(L) + 30, y0(L) + 140, pw, ph)
        hp = lambda bind, tint, bg: gate(dict(W('pips', r, src='file:img/pip_hp.png', bind=bind, max_bind='tgt_hp_max', gap=gap, tint=tint,
                                                bg=bg), need_bind='tgt_show'), 'tgt_big', big, big)
        ws += [dict(p, need_bind='tgt_foe') for p in (hp('tgt_hp', SHRED_GREY, EMPTY), hp('tgt_hp_lo', GOLD, CLEAR), hp('tgt_hp_hi', RED, CLEAR))]
        # a squadmate (montotech, 1.3.0): green as in the squad list, what a heal gives back in cyan after it
        ws += [dict(p, need_bind='tgt_ally') for p in (hp('tgt_hp_heal', CYAN, EMPTY), hp('tgt_hp', HP, CLEAR))]
        # its shield (an orange bar over the health) and armor (gold hexagons after it), as its ENEMIES row; the armor the shot
        # would shred in grey at the armor's end, as the game greys it (tgt_ar grey under tgt_ar_left gold) (montotech, 1.1.0)
        # (the shield marked as the health is (montotech, 1.1.4): grey all of it, gold what the least damage leaves, orange the most)
        for bind, tint in (('tgt_sh', SHRED_GREY), ('tgt_sh_lo', GOLD), ('tgt_sh_hi', ORANGE)):
            ws.append(gate(dict(W('pips', lambda L, pw=pw: (x(L) + 30, y0(L) + 140 - 9, pw, 6), src='file:img/pip_hp.png', bind=bind,
                                  max_bind=bind, gap=gap, tint=tint, bg=CLEAR), need_bind='tgt_show'), 'tgt_big', big, big))
        aw, ah = (19, 27) if big == 0 else (16, 23)   # the hexagon fills about 70% of its image
        # (a subtle slash over the grey ones, as the game's: drawn on every hexagon, the gold covering it on the armor that stays)
        for bind, tint, src in (('tgt_ar', SHRED_GREY, 'pip_sh'), ('tgt_ar', SHRED_LINE, 'pip_sh_slash'), ('tgt_ar_left', GOLD, 'pip_sh'),
                                ('tgt_ar_pierced', DARK, 'pip_sh_slash')):   # gold with a line: armor it ignores (1.3.0)
            ws.append(gate(dict(W('pips', lambda L, pw=pw, gap=gap, ph=ph, aw=aw, ah=ah: (x(L) + 30, y0(L) + 140 + (ph - ah) // 2, aw, ah),
                                  src=f'file:img/{src}.png', bind=bind, max_bind=bind, gap=-2, tint=tint, bg=CLEAR,
                                  x_bind='tgt_hp_max', x_scale=pw + gap), need_bind='tgt_show'), 'tgt_big', big, big))
    # a target with no hit chance (Combat Protocol, a heal: montotech, 1.3.0): the wings' room holds the amount (below), the help text the
    # target took the place of, and three facts about it (the module picks them)
    ws.append(gate(label(lambda L: (x(L) + w(L) - 30, y0(L) + 140, 200, 20), None, 'tgt_gain', 4, CYAN, 'right'), 'tgt_ally', 1, 1))
    ws.append(gate(label(lambda L: (cx(L), y0(L) + 270, w(L) - 60, 20), None, 'shot_help', 4, PALE, 'center', wrap_width=min(D.rw, T.rw) - 70,
                         max_lines=3, line_gap=6), 'tgt_plain', 1, 1))
    fw = lambda L: (w(L) - 48) // 3
    for k, cap in enumerate((None, 'COVER', 'DEFENSE')):
        fx = lambda L, k=k: x(L) + 24 + k * fw(L) + fw(L) // 2
        ws += gates([label(lambda L, fx=fx: (fx(L), y0(L) + 372, fw(L) - 10, 15), cap, None if cap else 'tgt_f0_cap', 3, DIM, 'center'),
                     label(lambda L, fx=fx: (fx(L), y0(L) + 394, fw(L) - 10, 25), None, f'tgt_f{k}', 5, TEXT, 'center', max_lines=1)], 'tgt_plain', 1, 1)
    # what the ability does, under the target it is aimed at (montotech, 1.3.3: an attack goes straight to its target, whose name and health
    # take the help text's place above, so Justice, Wrath and Whiplash never showed theirs)
    for small, (scale, lines, gap) in enumerate(((4, 2, 6), (3, 3, 3))):
        ws.append(gate(dict(label(lambda L: (cx(L), y0(L) + 194, w(L) - 60, 20), None, 'shot_help', scale, PALE, 'center',
                                  wrap_width=min(D.rw, T.rw) - 70, max_lines=lines, line_gap=gap), need_bind='tgt_wings'),
                       'shot_help_small', small, small))
    # the two wings, while aiming at a target
    col = lambda L: (w(L) - 72) // 2
    lx = lambda L: x(L) + 24
    rx = lambda L: x(L) + 48 + col(L)
    wy = pick(260, 264)   # their top
    ly = lambda L: wy(L) + 54   # the line under HIT and DAMAGE
    row = pick(28, 36)
    wing = [W('rect', lambda L: (x(L) + 24, y0(L) + wy(L) - 8, w(L) - 48, 2), color=CLEAR, bg='#405ED3E6'),
            W('rect', lambda L: (cx(L) - 1, y0(L) + wy(L), 2, pick(202, 266)(L)), color=CLEAR, bg='#405ED3E6'),   # ends above the heads
            label(lambda L: (lx(L), y0(L) + wy(L), 200, 20), 'HIT', None, 4, DIM),
            label(lambda L: (lx(L) + col(L), y0(L) + wy(L), 260, 50), None, 'shot_hit', 10, TEXT, 'right'),
            W('rect', lambda L: (lx(L), y0(L) + ly(L), col(L), 2), color=CLEAR, bg='#405ED3E6'),
            label(lambda L: (rx(L), y0(L) + wy(L), 200, 20), 'DAMAGE', None, 4, DIM),
            label(lambda L: (rx(L) + col(L), y0(L) + wy(L), 260, 50), None, 'shot_damage', 10, HP, 'right')]   # the game's green (montotech, 0.4.12)
    ws += gates(wing, 'shot_layout', 2, 2)
    ws += gates([W('rect', lambda L: (rx(L), y0(L) + ly(L), col(L), 2), color=CLEAR, bg='#405ED3E6'),
                 label(lambda L: (rx(L), y0(L) + ly(L) + 12, 200, 20), 'CRIT', None, 4, DIM),
                 label(lambda L: (rx(L) + col(L), y0(L) + ly(L) + 8, 200, 30), None, 'shot_crit', 6, TEXT, 'right')], 'shot_crit_show', 1)
    for k in range(6):
        ry = lambda L, k=k: y0(L) + ly(L) + 12 + row(L) * k
        for tone, lc, vc in ((0, PALE, TEXT), (1, NEG, NEG)):
            ws.append(gate(label(lambda L, ry=ry: (lx(L), ry(L), col(L) - 90, 20), None, f'h{k}_label', 4, lc), f'h{k}_tone', tone, tone))
            ws.append(gate(label(lambda L, ry=ry: (lx(L) + col(L), ry(L), 100, 20), None, f'h{k}_value', 4, vc, 'right'), f'h{k}_tone', tone,
                           tone))
    for k in range(3):
        ry = lambda L, k=k: y0(L) + ly(L) + pick(43, 52)(L) + row(L) * k
        for tone, lc, vc in ((0, PALE, TEXT), (1, NEG, NEG)):
            ws.append(gate(label(lambda L, ry=ry: (rx(L), ry(L), col(L) - 90, 20), None, f'c{k}_label', 4, lc), f'c{k}_tone', tone, tone))
            ws.append(gate(label(lambda L, ry=ry: (rx(L) + col(L), ry(L), 100, 20), None, f'c{k}_value', 4, vc, 'right'), f'c{k}_tone', tone,
                           tone))
    # the rounds the shot takes, as the game's ammo bar while aiming (montotech, 0.4.12), at the foot of the right wing: the clip's pips,
    # what is left after the shot in cyan, what it takes in gold (two layers: all the rounds in gold, the ones left over them)
    ay = lambda L: y0(L) + pick(442, 508)(L)
    # flat rectangles in one strip like the game's ammo bar under the gun (montotech, 0.4.12), pale aqua as its are, a thin dark edge on each
    clip = lambda bind, tint, bg, src='pip_clip': W('pips', lambda L: (rx(L) + 76, ay(L) + 3, 34, 14), src=f'file:img/{src}.png', bind=bind,
                                                     max_bind='shot_clip', gap=2, tint=tint, bg=bg)
    ws += gates([label(lambda L: (rx(L), ay(L), 200, 20), 'AMMO', None, 4, DIM),
                 clip('shot_ammo', GOLD, EMPTY), clip('shot_ammo_after', AMMO, CLEAR),
                 clip('shot_clip', '#C0061116', CLEAR, 'pip_clip_line')], 'shot_ammo_show', 1)
    # the targets, as the game's row of heads under its shot HUD: red, gold once the game said that one is flanked, the aimed one in
    # red corner brackets (montotech, 0.4.6). Up to 8, centred: tg_dx moves the row half a slot right per missing head. With more, a swipe slides
    # the row and it follows the aim, as the ability row does (montotech, 1.3.13); a chevron on a side that has more, a rail under it
    slot = 72
    hy = lambda L: y0(L) + h(L) - 194
    sx = lambda L: cx(L) - TargetSlots * slot // 2
    head = lambda L: (sx(L) + (slot - 48) // 2, hy(L) + 8, 48, 48)
    one = [gate(W('image', head, src_bind='t{i}_head', tint=RED), 't{i}_flank', 0, 0),
           gate(W('image', head, src_bind='t{i}_head', tint=GOLD), 't{i}_flank', 1, 1),
           gate(W('image', head, src_bind='t{i}_head', tint='#FF4E5C63'), 't{i}_flank', 2, 2),   # greyed: not one this ability takes
           gate(W('image', head, src_bind='t{i}_head', tint=CYAN), 't{i}_flank', 3, 3),   # a squadmate (Aid Protocol...): the shield with an X
           gate(W('image', head, src_bind='t{i}_head', tint=LOST), 't{i}_flank', 4, 4),   # the Lost: green, as the game's row draws them
           gate(img('brackets', lambda L: (sx(L) + (slot - 64) // 2, hy(L), 64, 64), RED, **BR), 't{i}_sel', 1, 1),
           gate(img('brackets', lambda L: (sx(L) + (slot - 64) // 2, hy(L), 64, 64), TEXT, **BR), 't{i}_sel', 2, 2),   # a squadmate: white (montotech, 0.4.25)
           # a tap on a head aims at it: the module steps the game's targets there with L / R (montotech, 0.4.12)
           tap(lambda L: (sx(L), hy(L) - 6, slot, 84), 'target', payload='{i}')]   # taller: taps landed up to 20 px under the heads
    ws.append(gate(dict(W('rect', lambda L: (sx(L) - 20, hy(L) - 10, TargetSlots * slot + 40, 88), color=CLEAR, bg=CLEAR), on_swipe_left='tg_next',
                        on_swipe_right='tg_prev', swipe_px=40), 'tg_count', TargetSlots + 1))
    ws += rep([dict(w, x_bind='tg_dx', x_scale=1, need_bind='t{i}_show') for w in one], MaxTargets, dx=(slot, slot))
    ws += [gate(img('chev_l1', lambda L: (sx(L) - 18, hy(L) + 23, 12, 18), CYAN), 'tg_lmore', 1),
           gate(img('chev_r1', lambda L: (sx(L) + TargetSlots * slot + 6, hy(L) + 23, 12, 18), CYAN), 'tg_rmore', 1)]
    rail, thumb = 200, 60
    ws += [gate(W('rect', lambda L: (cx(L) - rail // 2, hy(L) + 72, rail, 3), color=CLEAR, bg='#FF1C3138'), 'tg_count', TargetSlots + 1),
           gate(dict(W('rect', lambda L: (cx(L) - rail // 2, hy(L) + 72, thumb, 3), color=CLEAR, bg=CYAN), x_bind='tg_rail',
                     x_scale=(rail - thumb) / 1000), 'tg_count', TargetSlots + 1)]
    # no target to hit (grenades, the menu): the damage in the middle, as the game prints it
    ws += gates([label(lambda L: (cx(L) - 10, y0(L) + 214, 200, 25), 'DAMAGE:', None, 5, PALE, 'right'),
                 label(lambda L: (cx(L) + 10, y0(L) + 206, 200, 40), None, 'shot_damage', 8, HP)], 'shot_center_dmg', 1)
    ws += gates([label(lambda L: (cx(L) - 10, y0(L) + 214, 200, 25), 'HEALS:', None, 5, PALE, 'right'),
                 label(lambda L: (cx(L) + 10, y0(L) + 206, 200, 40), None, 'shot_heal', 8, CYAN)], 'shot_heal_show', 1)
    ws += gates([label(lambda L: (cx(L), y0(L) + h(L) - 106, w(L) - 40, 25), None, 'shot_warn', 5, GOLD, 'center'),
                 label(lambda L: (cx(L), y0(L) + h(L) - 60, w(L) - 40, 20), None, 'shot_hint', 4, DIM, 'center')], 'shot_open', 1)
    # the whole panel slides in from the right as one when aiming starts, frame and all (montotech, 0.4.15: the instant appear was
    # jarring), and out again on a cancel over the soldier's panel (0.4.16): its gates are on shot_open, the group's own bind, which
    # the runtime holds while it slides out, and the module keeps the last shot's values for that time
    return [dict(w, anim={'bind': 'shot_open', 'group': 'shot', 'from': 'right', 'ms': 240, 'easing': 'ease_out'}) for w in ws]


def standby():
    """Outside a mission: the emblem and AWAITING DEPLOYMENT on a plate (no line of explanation under it: montotech, 2026-12-16),
    the gap above the hexagon the same as the one between it and the words (0.4.9), 34 px each in 0.4.11 (montotech; 40 before).
    After a mission, through the load and the After Action Report, MISSION COMPLETE or MISSION FAILED in its place, the same
    plate with a check or a cross in the hexagon and the operation's name under the words (montotech, 0.4.33). The module's
    "standby" picks the card: 0 awaiting, 1 complete, 2 failed, -1 none (in a mission, or the Avenger page)"""
    cx = lambda L: L.W // 2
    cy = lambda L: L.H // 2
    plate = lambda L: (cx(L) - 420, cy(L) - 140, 840, 280)
    hexr = lambda L: (cx(L) - 48, cy(L) - 106, 96, 96)
    # 35 px above and below the hexagon (montotech, 1.0.0: 1 px more each): the plate 1 px taller at the top and the bottom, the words
    # 1 px lower, so the space under the words stays as it was
    plate_a = lambda L: (cx(L) - 420, cy(L) - 141, 840, 282)
    words = lambda L: (cx(L), cy(L) + 21, 800, 40)
    ws = gates(panel(plate_a, '#E00B1F26', LINE) +
               [img('hex_line', hexr, CYAN),
                img('rank_3', lambda L: (cx(L) - 22, cy(L) - 80, 44, 44), CYAN),
                label(words, 'AWAITING DEPLOYMENT', None, 8, TEXT, 'center')], 'standby', 0, 0)
    # the result cards: the words a little higher, the operation's name under them
    words2 = lambda L: (cx(L), cy(L) + 6, 800, 40)
    op = lambda L: (cx(L), cy(L) + 66, 780, 25)
    # the hexagon and its mark 2 px lower (montotech, 1.0.0)
    mark = lambda L: (cx(L) - 24, cy(L) - 94, 48, 48)   # centred on hexr2 (cy - 70): it sat 14 px low (montotech, 0.4.35)
    hexr2 = lambda L: (cx(L) - 48, cy(L) - 118, 96, 96)
    ws += gates(panel(plate, '#E00B1F26', LINE) +
                [img('hex_line', hexr2, CYAN), img('chk_mark', mark, CYAN),
                 label(words2, 'MISSION COMPLETE', None, 8, TEXT, 'center'),
                 label(op, None, 'result_op', 5, PALE, 'center', max_lines=1)], 'standby', 1, 1)
    ws += gates(panel(plate, '#E01A0B10', RED) +
                [img('hex_line', hexr2, RED), img('chk_x', mark, RED),
                 label(words2, 'MISSION FAILED', None, 8, RED, 'center'),
                 label(op, None, 'result_op', 5, PALE, 'center', max_lines=1)], 'standby', 2, 2)
    ws.append(gate(label(lambda L: (cx(L), L.H - 44, L.W - 40, 20), None, 'module_error_message', 4, RED, 'center'), 'module_error', 1))
    return ws


# ---- the Avenger (between missions): the tactical page shows it while the module reads the HQ ("avenger" = 1), and five
# department pages (research, engineering, the Geoscape, the armory, command) open from the tabs along its bottom -----------

RES_SLOT = 134   # one counter of the resource strip with its gap (the module's ResSlotHalf is half of it)
# the tabs along the bottom (COMMAND left them in 0.4.11: the Avenger banner opens it; montotech swapped ARMORY and GEOSCAPE)
DEPTS = [('research', 'RESEARCH'), ('engineering', 'ENGINEERING'), ('armory', 'ARMORY'), ('geoscape', 'GEOSCAPE')]


TAB_H = (66, 76)   # the department tabs' height (4:3, Thor); 62 / 70 in 0.4.9, 56 / 64 before
MaxRoster = 48     # the module's MaxRoster: the roster lists scroll (montotech, 0.4.9)
ROSTER_SORTS = ('DEFAULT', 'RANK', 'CLASS', 'STATUS')   # the armory's sort chips: @flag:roster_sort = 2 x chip + 1 when reversed
MaxProjects, MaxDark = 16, 12   # the module's: the Avenger's EVENTS and DARK EVENTS scroll like the roster (montotech, 1.0.1)


def tab_y(L):
    return L.H - 10 - pick(*TAB_H)(L)


def nav_strip(active=None):
    """The department tabs along the bottom, as the game's: on a department's page its own tab is lit, and a tap on it goes back"""
    tab_h = pick(*TAB_H)
    n = len(DEPTS)
    tw = lambda L: (L.W - 32 - (n - 1) * 10) // n
    ws = []
    for k, (pid, name) in enumerate(DEPTS):
        r = lambda L, k=k: (16 + k * (tw(L) + 10), tab_y(L), tw(L), tab_h(L))
        on = pid == active
        ws += panel(r, CYAN if on else '#F0102A33', CYAN, bold=on)
        ws.append(img('dep_' + pid, lambda L, r=r: (r(L)[0] + 20, r(L)[1] + (tab_h(L) - 40) // 2, 40, 40), DARK if on else CYAN))
        ws.append(label(lambda L, r=r: (r(L)[0] + 72, r(L)[1] + (tab_h(L) - 25) // 2, tw(L) - 80, 25), name, None, 5, DARK if on else TEXT))
        ws.append(tap(r, 'go_tactical' if on else 'go_' + pid))
    return ws


def scrolled(ws, rid):
    """Put repeated templates in a drag-to-scroll region: a layout's own copy (the other parked AWAY) in that layout's region"""
    out = []
    for w in ws:
        assert w['rect_alt'][0] == AWAY or w['rect'][0] == AWAY, 'a scrolled template must be one layout\'s copy (rep with dx/dy per layout)'
        out.append(dict(w, scroll=rid + '_d' if w['rect_alt'][0] == AWAY else rid + '_t'))
    return out


SCROLL_DERIVED = []   # scroll_regions() adds each region's "<id>_more": 1 while the list has more than 8 px below what shows


def more_fade(rid, fn):
    """A dark fade over the list's last rows, with a thin cyan glow on its edge, while more of the list is below (<id>_more)"""
    ws = []
    for lay, sid in ((D, rid + '_d'), (T, rid + '_t')):
        x, y, w, h = fn(lay)
        fade = [x, y + h - 64, w - 12, 64]
        glow = [x, y + h - 3, w - 12, 3]
        for r, src, tint in ((fade, 'grad_v', '#F0061116'), (glow, 'grad_h_mid', '#905ED3E6')):
            wd = {'type': 'image', 'rect': r if lay is D else away(r), 'rect_alt': away(r) if lay is D else r,
                  'src': 'file:img/' + src + '.png', 'tint': tint, 'hide_bind': sid + '_more', 'keep_min': 1}   # the page sets need_bind
            ws.append(wd)
    return ws


def scroll_regions(rid, fn, pitch, count_bind, cols=2, show='avenger'):
    """The regions for scrolled(): one per layout (the row pitch differs), and one for a template both layouts share"""
    d, t = list(fn(D)), list(fn(T))
    common = dict(cols=cols, count_bind=count_bind, show_bind=show, bar=CYAN.replace('#FF', '#A0'), bar_track='#30102A33', bar_w=4,
                  pad=6)
    for sid in (rid + '_d', rid + '_t'):   # the runtime publishes @scroll:<id> (the offset) and @scroll_max:<id>
        SCROLL_DERIVED.append({'name': sid + '_left', 'terms': [['@scroll_max:' + sid, 1], ['@scroll:' + sid, -1]]})
        SCROLL_DERIVED.append({'name': sid + '_more', 'cmp': 'gt', 'a': sid + '_left', 'b': 8})
    return [dict(common, id=rid + '_d', rect=d, rect_alt=away(t), row_h=pitch[0]),
            dict(common, id=rid + '_t', rect=away(d), rect_alt=t, row_h=pitch[1])]


def list_rows(prefix, n, x, y, w, pitch, fill=PANEL, accent=None, time_color=CYAN, kind=True, region=False, time_w=130):
    """Rows of <prefix>{i}_kind / _name / _time (and _region), shown by <prefix>{i}_show; pitch = (4:3, Thor); time_w: the room
    kept at the right for the time (16 for a list that has none)"""
    rh = lambda L: pick(*pitch)(L) - 6
    one = [img('panel_fill', lambda L: (x(L), y(L), w(L), rh(L)), fill, **SLICE)]
    if accent: one.append(img('bar_accent', lambda L: (x(L), y(L), 4, rh(L)), accent))
    nx = lambda L: x(L) + (160 if kind else 18)
    if kind: one.append(label(lambda L: (x(L) + 14, y(L) + (rh(L) - 15) // 2, 140, 15), None, prefix + '{i}_kind', 3, PALE, max_lines=1))
    if region:
        one.append(label(lambda L: (nx(L), y(L) + 5, w(L) - (nx(L) - x(L)) - 130, 20), None, prefix + '{i}_name', 4, TEXT, max_lines=1))
        one.append(label(lambda L: (nx(L), y(L) + rh(L) - 20, w(L) - (nx(L) - x(L)) - 130, 15), None, prefix + '{i}_region', 3, DIM,
                         max_lines=1))
    else:
        one.append(label(lambda L: (nx(L), y(L) + (rh(L) - 20) // 2, w(L) - (nx(L) - x(L)) - time_w, 20), None, prefix + '{i}_name', 4,
                         TEXT, max_lines=1))
    one.append(label(lambda L: (x(L) + w(L) - 14, y(L) + (rh(L) - 20) // 2, 120, 20), None, prefix + '{i}_time', 4, time_color, 'right'))
    return rep(one, n, dy=pitch, show=prefix + '{i}_show')


def mission_rows(x, y, w, n=6, pitch=(92, 96)):
    """The Geoscape's missions as cards (montotech, 0.4.11: more prominent, with icons): the kind's icon in a gold hexagon, the kind
    over the operation's name, the region under it, the time left on the right (ms{i}_icon / _kind / _name / _region / _time)"""
    rh = lambda L: pick(*pitch)(L) - 8
    hs = lambda L: rh(L) - 14
    # the icon 3/5 of the hexagon, sized so the margins are equal: hs // 5 put it 1 px left of centre (montotech, 0.4.11)
    isz = lambda L: hs(L) * 3 // 5 + (hs(L) - hs(L) * 3 // 5) % 2
    io = lambda L: (hs(L) - isz(L)) // 2
    tx = lambda L: x(L) + 18 + hs(L) + 14
    tw = lambda L: w(L) - (tx(L) - x(L)) - 150
    one = [img('panel_fill', lambda L: (x(L), y(L), w(L), rh(L)), PANEL_HI, **SLICE),
           img('panel_line', lambda L: (x(L), y(L), w(L), rh(L)), LINE_DIM, **SLICE),
           img('bar_accent', lambda L: (x(L), y(L), 4, rh(L)), GOLD),
           img('hex_fill', lambda L: (x(L) + 18, y(L) + 7, hs(L), hs(L)), '#FF0B1F26'),
           img('hex_line', lambda L: (x(L) + 18, y(L) + 7, hs(L), hs(L)), GOLD),
           W('image', lambda L: (x(L) + 18 + io(L), y(L) + 7 + io(L), isz(L), isz(L)), src_bind='ms{i}_icon', tint=GOLD),
           label(lambda L: (tx(L), y(L) + pick(8, 11)(L), tw(L), 15), None, 'ms{i}_kind', 3, GOLD, max_lines=1),
           label(lambda L: (tx(L), y(L) + (rh(L) - 25) // 2, tw(L), 25), None, 'ms{i}_name', 5, TEXT, max_lines=1),
           label(lambda L: (tx(L), y(L) + rh(L) - pick(23, 26)(L), tw(L), 15), None, 'ms{i}_region', 3, PALE, max_lines=1),
           label(lambda L: (x(L) + w(L) - 18, y(L) + (rh(L) - 25) // 2, 140, 25), None, 'ms{i}_time', 5, GOLD, 'right')]
    return rep(one, n, dy=pitch, show='ms{i}_show')


def none_note(text, bind, x, y, w):
    """A line in place of an empty list (bind = the list's count)"""
    return [gate(label(lambda L: (x(L) + 18, y(L) + 10, w(L) - 36, 20), text, None, 4, DIM), bind, None, 0)]


def roster_cards(x, y, w, n, pitch, detailed=False):
    cw = lambda L: (w(L) - 8) // 2
    ch = lambda L: pick(*pitch)(L) - 4
    one = [img('panel_fill', lambda L: (x(L), y(L), cw(L), ch(L)), PANEL, **SLICE),
           W('image', lambda L: (x(L) + 6, y(L) + (ch(L) - 26) // 2, 26, 26), src_bind='r{i}_rank', tint=GOLD),
           W('image', lambda L: (x(L) + 36, y(L) + (ch(L) - 24) // 2, 24, 24), src_bind='r{i}_emblem', tint=PALE),
           label(lambda L: (x(L) + 66, y(L) + 6, cw(L) - 74, 20), None, 'r{i}_name', 4, TEXT, max_lines=1),
           # class in grey, then the status in its colour (ready, busy, hurt, away): one line, cut with an ellipsis if it must be
           label(lambda L: (x(L) + 66, y(L) + ch(L) - 21, cw(L) - 74, 15), None, 'r{i}_line', 3, DIM, max_lines=1, color_markup=True)]
    if detailed:
        one.insert(4, label(lambda L: (x(L) + 66, y(L) + (ch(L) - 15) // 2 + 2, cw(L) - 74, 15), None, 'r{i}_rankname', 3, GOLD))
        one[3]['rect'][1] -= 0
    return rep(one, n, dy=pitch, dx=((w(D) - 8) // 2 + 8, (w(T) - 8) // 2 + 8), cols=2, show='r{i}_show')


def font_adv(text, scale):
    """The runtime's width for `text` at `scale` (Canvas::MeasureText: advance * scale*5 / line height)"""
    import struct
    d = open(os.path.join(HERE, 'design', 'font', 'xcom_font.bin'), 'rb').read()
    lh, first, count = struct.unpack('<III', d[4:16])
    return sum(struct.unpack('<HHHHhhH', d[16 + 14 * (ord(c) - first):30 + 14 * (ord(c) - first)])[6] for c in text) * scale * 5 / lh


def clock(right, y):
    """The game's clock, local to the Avenger: time big, date under it, right-aligned at `right`.
    The time stands still as it runs (montotech, 0.4.12): each digit sits centred in a slot as wide as the widest digit, the colon and
    AM/PM at fixed places, the whole laid out for the widest reading (12:44 PM) to end at `right`; the module publishes the
    characters apart (hq_t_h1 is empty before 10 o'clock)"""
    sc = 8
    slot = round(max(font_adv(c, sc) for c in '0123456789'))
    colon, space = round(font_adv(':', sc)), round(font_adv(' ', sc))
    ampm = round(max(font_adv('AM', sc), font_adv('PM', sc)))
    x0 = -(4 * slot + colon + space + ampm)   # from `right`
    xs = [x0 + slot // 2, x0 + slot + slot // 2, x0 + 2 * slot + colon + slot // 2, x0 + 3 * slot + colon + slot // 2]
    ws = [label(lambda L, cx=cx: (right(L) + cx, y(L), slot, 40), None, b, sc, TEXT, 'center')
          for cx, b in zip(xs, ('hq_t_h1', 'hq_t_h2', 'hq_t_m1', 'hq_t_m2'))]
    ws.append(label(lambda L: (right(L) + x0 + 2 * slot + colon // 2, y(L), colon, 40), ':', None, sc, TEXT, 'center'))
    ws = [gate(w, 'hq_t_on', 1) for w in ws]
    ws.append(label(lambda L: (right(L) + x0 + 4 * slot + colon + space, y(L), ampm, 40), None, 'hq_t_ap', sc, TEXT))
    ws.append(label(lambda L: (right(L), y(L) + 50, 240, 20), None, 'hq_date', 4, PALE, 'right'))
    return ws


HQ_OB_ROWS, HQ_OB_PITCH = 3, 30   # the module's MaxHqObjectives; one pitch on both layouts (the rows' y_scale is one number)


def objective_block(x, y, w):
    """The Avenger's objectives, as the list on the top screen (montotech, 0.4.12): OBJECTIVES, then a panel with a heading line in
    white and the steps under it with a checkbox (ticked once done). The rows sit in the middle of the panel: hq_ob_pad (rows
    missing) moves them down half a pitch each. Returns the widgets and the y under the block"""
    ws = heading(lambda L: (x(L), y(L), w(L), L.th), 'OBJECTIVES')
    py = lambda L: y(L) + L.th + 6
    ph = 12 + HQ_OB_ROWS * HQ_OB_PITCH
    ws += panel(lambda L: (x(L), py(L), w(L), ph), PANEL, LINE_DIM)
    ws.append(gate(label(lambda L: (x(L) + 18, py(L) + (ph - 20) // 2, w(L) - 36, 20), 'NONE SHOWN', None, 4, DIM), 'hq_ob_count', None, 0))
    for k in range(HQ_OB_ROWS):
        ry = lambda L, k=k: py(L) + 6 + k * HQ_OB_PITCH
        cb = lambda L, ry=ry: (x(L) + 18, ry(L) + (HQ_OB_PITCH - 22) // 2, 22, 22)
        row = [gate(label(lambda L, ry=ry: (x(L) + 18, ry(L) + 5, w(L) - 36, 20), None, f'hq_ob{k}_text', 4, TEXT, max_lines=1),
                    f'hq_ob{k}_kind', 0, 0)]
        step = [img('chk_fill', cb, '#C00B1F26'), img('chk_line', cb, PALE)]
        row += gates(step, f'hq_ob{k}_kind', 1, 1)
        # hq_ob<k>_step: a step's state, -1 on a heading (the pages put their own need_bind on every widget: one gate each)
        row.append(gate(img('chk_mark', cb, HP), f'hq_ob{k}_step', 1, 1))
        row.append(gate(img('chk_x', cb, RED), f'hq_ob{k}_step', 2, 2))
        for st, color in ((0, PALE), (1, DIM), (2, RED)):
            row.append(gate(label(lambda L, ry=ry: (x(L) + 52, ry(L) + 5, w(L) - 70, 20), None, f'hq_ob{k}_text', 4, color, max_lines=1),
                            f'hq_ob{k}_step', st, st))
        ws += [dict(w_, y_bind='hq_ob_pad', y_scale=HQ_OB_PITCH // 2) for w_ in row]
    return ws, lambda L: py(L) + ph + 12


def avenger_emblem():
    return [img('hex_line', lambda L: (40, L.hy + (L.hh - 60) // 2, 60, 60), DARK),
            img('rank_3', lambda L: (54, L.hy + (L.hh - 32) // 2, 32, 32), DARK)]


ROSTER_PITCH = (56, 60)
AVENGER_SCROLLS = []   # avenger() fills it: the tactical page's scroll regions


# above the tabs: the factions met and the Chosen on the left, the game's clock on the right (the Avenger page; the Geoscape's too,
# montotech 0.4.11: the clock stays in view while time runs)
CLOCK_BAR = lambda L: (16, tab_y(L) - 10 - pick(96, 110)(L), L.W - 32, pick(96, 110)(L))


WOTC = False   # manifest_for sets it: War of the Chosen's package (factions and the Chosen exist only there)


CLOCK_SCROLLS = []   # clock_bar() fills it: its lines' sideways scroll regions (War of the Chosen)


def clock_bar(page='avenger'):
    CLOCK_SCROLLS[:] = []
    bp = CLOCK_BAR
    ws = panel(bp, PANEL, LINE_DIM)
    half = lambda L: (bp(L)[3] - 8) // 2
    bx = 26   # the accent bars inside the box's edge, under its cut corner (they sat on the edge and poked past it: montotech, 1.0.0)
    # the factions met and the Chosen: War of the Chosen only (XCOM 2 showed "THE CHOSEN: NONE ENCOUNTERED YET": montotech, 0.4.46)
    # XCOM 2 fills the strip's left side instead: on the Avenger, the Avatar Project (not on that page) and the resistance;
    # on the Geoscape (whose body shows both), the Avenger's power and the roster (montotech asked for the empty space used, 1.0.0)
    if WOTC:
        rows = (('RESISTANCE', 'hq_factions', CYAN), ('THE CHOSEN', 'hq_chosen', RED))
    elif page == 'geoscape':
        rows = (('AVENGER', 'hq_power', CYAN), ('ROSTER', 'hq_roster_count', HP))
    else:
        rows = (('AVATAR PROJECT', 'hq_doom_text', RED), ('RESISTANCE', 'hq_contacts', CYAN))
    col = 170 if WOTC else 200   # the values' column: "AVATAR PROJECT" ran into its count at 170
    if not WOTC and page != 'geoscape':   # the Avatar Project's pips after its count, as the Geoscape's panel draws them
        pip, gap = 22, 6
        ws.append(W('pips', lambda L: (col + 96, bp(L)[1] + 4 + (half(L) - pip) // 2, pip, pip), src='file:img/hex_fill.png',
                    bind='hq_doom', max_bind='hq_doom_max', gap=gap, tint=RED, bg=EMPTY))
    for k, (cap, bind, color) in enumerate(rows):
        yy = lambda L, k=k: bp(L)[1] + 4 + k * half(L) + (half(L) - 20) // 2
        ws.append(img('bar_accent', lambda L, k=k: (bx, bp(L)[1] + 4 + k * half(L) + 6, 6, half(L) - 12), color))
        ws.append(label(lambda L, yy=yy: (bx + 18, yy(L) + 2, 200, 15), cap, None, 3, color))
        if not WOTC:
            ws.append(label(lambda L, yy=yy: (col, yy(L), L.W - 32 - col - 300, 20), None, bind, 4, TEXT, max_lines=1))
            continue
        # the whole line, dragged sideways in its own strip, which ends before the clock (montotech, 1.3.8: it was cut with "..."); the module
        # publishes its width. A thin bar shows where it stands, a fade each side that has more
        sid = f'clk{k}'
        reg = lambda L, k=k: (col, bp(L)[1] + 4 + k * half(L), L.W - 40 - 224 - col, half(L))   # 224: the widest date (209), and a gap
        line = label(lambda L, yy=yy: (col, yy(L), 4000, 20), None, bind, 4, TEXT, max_lines=1)
        ws.append(dict(line, repeat=1, scroll=sid))   # only a repeated widget scrolls
        CLOCK_SCROLLS.append({'id': sid, 'rect': list(reg(D)), 'rect_alt': list(reg(T)), 'axes': 'x', 'content_w_bind': bind + '_w',
                              'content_h': 1, 'show_bind': 'avenger', 'bar': color.replace('#FF', '#A0'), 'bar_track': '#30102A33', 'bar_w': 3})
        for side, x, flip in (('_lmore', lambda L, r=reg: r(L)[0], False), ('_rmore', lambda L, r=reg: r(L)[0] + r(L)[2] - 48, True)):
            ws.append(gate(dict(img('grad_h', lambda L, x=x, r=reg: (x(L), r(L)[1], 48, half(L) - 4), '#F0081A20'), flip_x=flip), sid + side, 1))
        SCROLL_DERIVED.extend(d for d in (
            {'name': sid + '_lmore', 'cmp': 'gt', 'a': '@scroll_x:' + sid, 'b': 4},
            {'name': sid + '_left', 'terms': [['@scroll_max_x:' + sid, 1], ['@scroll_x:' + sid, -1]]},
            {'name': sid + '_rmore', 'cmp': 'gt', 'a': sid + '_left', 'b': 4}) if d not in SCROLL_DERIVED)
    ws += clock(lambda L: L.W - 40, lambda L: bp(L)[1] + (bp(L)[3] - 66) // 2)
    return ws


def avenger():
    ws = title_bar(avenger_emblem(), 'THE AVENGER')   # titles alone on the Avenger's pages (montotech, 0.4.13)
    ws.append(tap(lambda L: (16, L.hy, L.W - 32 - HUD_W - 24, L.hh), 'go_command'))   # the emblem and title open COMMAND (montotech, 0.4.11)
    ws += hud_button('hqhud', 'go_hqhud')   # the Avenger's own HUD settings (montotech, 0.4.9)
    # the resource bar, as the game's (its order, its colours): 8 counters, or 9 with CORES, across the full width (montotech, 0.4.11:
    # a 9-slot strip centred left gaps at both ends with 8); one strip per count, the module lights the one that fits (rs<n>_<k>_tone)
    ry, rh = pick(96, 108), pick(74, 84)   # a little bigger in 0.4.9 (64 / 72, captions 3, values 5)
    for n in (8, 9):
        slot = ((D.W - 32 + 10) // n, (T.W - 32 + 10) // n)
        sl = pick(*slot)
        bw = lambda L: sl(L) - 10
        tb = f'rs{n}_{{i}}_tone'
        cell = [img('panel_fill', lambda L: (16, ry(L), bw(L), rh(L)), '#F014262B', **SLICE),
                img('panel_line', lambda L: (16, ry(L), bw(L), rh(L)), LINE_DIM, **SLICE),
                label(lambda L: (16 + bw(L) // 2, ry(L) + 8, bw(L), 20), None, 'res{i}_cap', 4, PALE, 'center')]
        cell = [gate(w, tb, 0) for w in cell]
        for tone, color in ((0, TEXT), (1, HP), (2, RED)):
            cell.append(gate(label(lambda L: (16 + bw(L) // 2, ry(L) + rh(L) - pick(40, 44)(L), bw(L), 30), None, 'res{i}_val', 6, color,
                                   'center'), tb, tone, tone))
        ws += rep(cell, n, dx=slot)

    hy = lambda L: ry(L) + rh(L) + 12   # the first row of headings
    th = lambda L: L.th
    # left: research (taps open the research page), projects, dark events
    ws += heading(lambda L: (L.cx, hy(L), L.cw, th(L)), 'RESEARCH')
    rp = lambda L: (L.cx, hy(L) + th(L) + 6, L.cw, pick(76, 84)(L))
    ws += panel(rp, PANEL_HI, LINE)
    ws.append(img('dep_research', lambda L: (rp(L)[0] + 14, rp(L)[1] + (rp(L)[3] - 44) // 2, 44, 44), CYAN))
    ws.append(label(lambda L: (rp(L)[0] + 72, rp(L)[1] + 12, L.cw - 90, 25), None, 'hq_res_line', 5, TEXT, max_lines=1))
    ws.append(gate(label(lambda L: (rp(L)[0] + 72, rp(L)[1] + rp(L)[3] - 32, L.cw - 90, 20), None, 'hq_res_time', 4, CYAN), 'hq_res_show', 1))
    ws.append(gate(label(lambda L: (rp(L)[0] + 72, rp(L)[1] + rp(L)[3] - 32, L.cw - 90, 20), None, 'hq_res_paused', 4, GOLD), 'hq_res_show', 1))
    ws.append(gate(label(lambda L: (rp(L)[0] + 72, rp(L)[1] + rp(L)[3] - 32, L.cw - 90, 20), 'SET A PROJECT IN THE LABS', None, 4, GOLD),
                   'hq_res_show', None, 0))
    ws.append(tap(rp, 'go_research'))

    py = lambda L: rp(L)[1] + rp(L)[3] + 12
    ws += heading(lambda L: (L.cx, py(L), L.cw, th(L)), 'EVENTS', right_bind='hq_proj_more')   # projects and the supply drop, as the game's event queue (0.4.11)
    pr = (44, 48)
    row0 = lambda L: py(L) + th(L) + 6
    ws += none_note('NOTHING UNDER WAY', 'hq_proj_count', lambda L: L.cx, row0, lambda L: L.cw)
    # 4 rows in view, the rest by dragging a finger, as the roster (montotech, 1.0.1)
    ws += scrolled(list_rows('hp', MaxProjects, lambda L: L.cx, row0, lambda L: L.cw, pr), 'events')
    ev_reg = lambda L: (L.cx, row0(L), L.cw + 12, 4 * pick(*pr)(L))

    dy_ = lambda L: row0(L) + 4 * pick(*pr)(L) + 6
    ws += heading(lambda L: (L.cx, dy_(L), L.cw, th(L)), 'DARK EVENTS', color=RED)
    drow = lambda L: dy_(L) + th(L) + 6
    ws += none_note('NONE ACTIVE', 'hq_dark_count', lambda L: L.cx, drow, lambda L: L.cw)
    ws += scrolled(list_rows('hd', MaxDark, lambda L: L.cx, drow, lambda L: L.cw, pr, '#E0260B10', RED, RED, kind=False), 'dark')   # 3 in view
    dk_reg = lambda L: (L.cx, drow(L), L.cw + 12, 3 * pick(*pr)(L))
    if WOTC:   # the Avatar Project under them, once the game has shown its meter (XCOM 2 has it in the strip; montotech, 1.0.0)
        ap = lambda L: (L.cx, drow(L) + 3 * pick(*pr)(L) + 8, L.cw, pick(*pr)(L) - 4)
        pip, gap = 20, 4
        av = [img('panel_fill', ap, '#E0260B10', **SLICE), img('panel_line', ap, RED, **SLICE),
              label(lambda L: (ap(L)[0] + 18, ap(L)[1] + (ap(L)[3] - 20) // 2 + 2, 200, 15), 'AVATAR PROJECT', None, 3, RED),
              W('pips', lambda L: (ap(L)[0] + 170, ap(L)[1] + (ap(L)[3] - pip) // 2, pip, pip), src='file:img/hex_fill.png',
                bind='hq_doom', max_bind='hq_doom_max', gap=gap, tint=RED, bg=EMPTY),
              label(lambda L: (ap(L)[0] + ap(L)[2] - 16, ap(L)[1] + (ap(L)[3] - 20) // 2, 90, 20), None, 'hq_doom_text', 4, TEXT, 'right')]
        ws += [gate(w, 'hq_doom_seen', 1) for w in av]

    # the department tabs along the bottom, as the game's (research, engineering, the Geoscape, the armory, command)
    ws += nav_strip()

    bp = CLOCK_BAR

    # right: the roster, scrolled with a finger when it runs past the panel below (montotech, 0.4.9)
    ob, rhy = objective_block(lambda L: L.rx, hy, lambda L: L.rw)   # the objectives above it (montotech, 0.4.12)
    ws += ob
    ws += heading(lambda L: (L.rx, rhy(L), L.rw, th(L)), 'ROSTER', right_bind='hq_roster_count')
    r0 = lambda L: rhy(L) + th(L) + 6
    ws += scrolled(roster_cards(lambda L: L.rx, r0, lambda L: L.rw, MaxRoster, ROSTER_PITCH), 'roster')
    rr = lambda L: (L.rx, r0(L), L.rw + 12, bp(L)[1] - 8 - r0(L))
    AVENGER_SCROLLS[:] = (scroll_regions('roster', rr, ROSTER_PITCH, 'r_count') + scroll_regions('events', ev_reg, pr, 'hq_proj_count', cols=1)
                          + scroll_regions('dark', dk_reg, pr, 'hq_dark_count', cols=1))
    ws += clock_bar()
    AVENGER_SCROLLS.extend(CLOCK_SCROLLS)
    # a widget with its own gate (a count, a row's show) still needs the page's: an unpublished value reads 0, and the labels shown
    # at 0 ("NOTHING UNDER WAY") stood over the standby plate and the squad (montotech, 0.4.6)
    return [dict(w, need_bind='avenger') if 'hide_bind' in w else gate(w, 'avenger', 1) for w in ws]


def dept_page(pid, title, sub=None, sub_bind=None, body=(), scrolls=(), emblem=None, banner_tap=None):
    """A department page: the banner with BACK, its body and the department tabs (its own lit: a tap on it goes back; montotech, 0.4.9)
    while the Avenger is read, a note otherwise (a mission began)"""
    emblem = emblem or [img('dep_' + pid, lambda L: (44, L.hy + (L.hh - 48) // 2, 48, 48), DARK)]
    ws = backgrounds() + title_bar(emblem, title, sub=sub, sub_bind=sub_bind) + back_button()
    if banner_tap: ws.append(tap(lambda L: (16, L.hy, L.W - 32 - BACK_W - 24, L.hh), banner_tap))
    ws += [dict(w, need_bind='avenger') for w in list(body) + nav_strip(pid)]
    ws.append(dict(label(lambda L: (L.W // 2, L.H // 2 - 20, L.W - 80, 40), 'BACK ON THE AVENGER AFTER THE MISSION', None, 8, DIM, 'center'),
                   need_bind='!avenger'))
    page = {'id': pid, 'title': title.title(), 'widgets': ws}
    if scrolls: page['scrolls'] = list(scrolls)
    return page


def research_page():
    full = lambda L: L.W - 32
    top = lambda L: L.top
    ws = heading(lambda L: (16, top(L), full(L), L.th), 'CURRENT RESEARCH', right_bind='hq_sci_line')   # the scientists here, not under the title (0.4.13)
    cp = lambda L: (16, top(L) + L.th + 6, full(L), pick(88, 96)(L))
    ws += panel(cp, PANEL_HI, LINE)
    ws.append(img('dep_research', lambda L: (40, cp(L)[1] + (cp(L)[3] - 56) // 2, 56, 56), CYAN))
    ws.append(label(lambda L: (120, cp(L)[1] + 14, full(L) - 140, 30), None, 'hq_res_line', 6, TEXT, max_lines=1))
    ws.append(gate(label(lambda L: (120, cp(L)[1] + cp(L)[3] - 34, 400, 20), None, 'hq_res_time', 4, CYAN), 'hq_res_show', 1))
    ws.append(gate(label(lambda L: (120, cp(L)[1] + cp(L)[3] - 34, 400, 20), None, 'hq_res_paused', 4, GOLD), 'hq_res_show', 1))
    ws.append(gate(label(lambda L: (120, cp(L)[1] + cp(L)[3] - 34, 600, 20), 'SET A PROJECT IN THE LABS', None, 4, GOLD), 'hq_res_show', None, 0))
    ly = lambda L: cp(L)[1] + cp(L)[3] + 14
    ws += heading(lambda L: (16, ly(L), full(L), L.th), 'PROVING GROUND AND SHADOW CHAMBER')
    l0 = lambda L: ly(L) + L.th + 6
    ws += none_note('NOTHING UNDER WAY', 'rl_count', lambda L: 16, l0, full)
    ws += list_rows('rl', 4, lambda L: 16, l0, full, (48, 52))
    dy_ = lambda L: l0(L) + 4 * pick(48, 52)(L) + 8
    ws += heading(lambda L: (16, dy_(L), full(L), L.th), 'RESEARCH COMPLETED', right_bind='rd_count')
    d0 = lambda L: dy_(L) + L.th + 6
    ws += none_note('NOTHING YET', 'rd_any', lambda L: 16, d0, full)
    cw = lambda L: (full(L) - 10) // 2
    one = [img('panel_fill', lambda L: (16, d0(L), cw(L), pick(42, 46)(L)), PANEL, **SLICE),
           img('chk_mark', lambda L: (30, d0(L) + (pick(42, 46)(L) - 22) // 2, 22, 22), HP),
           label(lambda L: (66, d0(L) + (pick(42, 46)(L) - 20) // 2, cw(L) - 80, 20), None, 'rd{i}_name', 4, TEXT, max_lines=1)]
    ws += rep(one, 8, dy=(48, 52), dx=((D.W - 32 - 10) // 2 + 10, (T.W - 32 - 10) // 2 + 10), cols=2, show='rd{i}_show')
    return dept_page('research', 'RESEARCH', body=ws)


def engineering_page():
    full = lambda L: L.W - 32
    top = lambda L: L.top
    ws = heading(lambda L: (16, top(L), full(L), L.th), 'CONSTRUCTION', right_bind='hq_eng_line')   # the engineers here, not under the title (0.4.13)
    c0 = lambda L: top(L) + L.th + 6
    ws += none_note('NOTHING BEING BUILT', 'eb_count', lambda L: 16, c0, full)
    ws += list_rows('eb', 4, lambda L: 16, c0, full, (48, 52))
    fy = lambda L: c0(L) + 4 * pick(48, 52)(L) + 8
    ws += heading(lambda L: (16, fy(L), full(L), L.th), 'FACILITIES', right_bind='hq_power')
    f0 = lambda L: fy(L) + L.th + 6
    cw = lambda L: (full(L) - 10) // 2
    fh = pick(52, 60)
    one = [img('panel_fill', lambda L: (16, f0(L), cw(L), fh(L) - 6), PANEL, **SLICE),
           label(lambda L: (34, f0(L) + (fh(L) - 6 - 20) // 2, cw(L) - 250, 20), None, 'fa{i}_name', 4, TEXT, max_lines=1),
           label(lambda L: (16 + cw(L) - 130, f0(L) + (fh(L) - 6 - 15) // 2, 120, 15), None, 'fa{i}_staff', 3, PALE, 'right'),
           gate(label(lambda L: (16 + cw(L) - 14, f0(L) + (fh(L) - 6 - 15) // 2, 110, 15), None, 'fa{i}_power', 3, HP, 'right'), 'fa{i}_makes', 1),
           gate(label(lambda L: (16 + cw(L) - 14, f0(L) + (fh(L) - 6 - 15) // 2, 110, 15), None, 'fa{i}_power', 3, DIM, 'right'), 'fa{i}_makes',
                None, 0)]
    one = [dict(w, need_bind='fa{i}_show') if 'hide_bind' in w else w for w in one]
    ws += rep(one, 12, dy=(52, 60), dx=((D.W - 32 - 10) // 2 + 10, (T.W - 32 - 10) // 2 + 10), cols=2, show='fa{i}_show')
    return dept_page('engineering', 'ENGINEERING', body=ws)


def geoscape_page():
    top = lambda L: L.top
    ws = heading(lambda L: (L.cx, top(L), L.cw, L.th), 'AVATAR PROJECT', right_bind='hq_doom_text', color=RED)
    ap = lambda L: (L.cx, top(L) + L.th + 6, L.cw, pick(76, 84)(L))
    ws += panel(ap, '#E0260B10', RED)
    pip, gap = pick(34, 34), 8
    ws.append(W('pips', lambda L: (ap(L)[0] + (L.cw - 12 * pip(L) - 11 * gap) // 2, ap(L)[1] + (ap(L)[3] - pip(L)) // 2, pip(L), pip(L)),
                src='file:img/hex_fill.png', bind='hq_doom', max_bind='hq_doom_max', gap=gap, tint=RED, bg=EMPTY))
    dy_ = lambda L: ap(L)[1] + ap(L)[3] + 14
    ws += heading(lambda L: (L.cx, dy_(L), L.cw, L.th), 'DARK EVENTS', color=RED)
    d0 = lambda L: dy_(L) + L.th + 6
    ws += none_note('NONE ACTIVE', 'hq_dark_count', lambda L: L.cx, d0, lambda L: L.cw)
    ws += list_rows('hd', 4, lambda L: L.cx, d0, lambda L: L.cw, (48, 52), '#E0260B10', RED, RED, kind=False)
    ry_ = lambda L: d0(L) + 4 * pick(48, 52)(L) + 8
    ws += heading(lambda L: (L.cx, ry_(L), L.cw, L.th), 'RESISTANCE')
    r0 = lambda L: ry_(L) + L.th + 6
    ws += panel(lambda L: (L.cx, r0(L), L.cw, pick(84, 92)(L)), PANEL, LINE_DIM)
    ws.append(label(lambda L: (L.cx + 18, r0(L) + 14, L.cw - 36, 20), None, 'hq_contacts', 4, TEXT))
    ws.append(label(lambda L: (L.cx + 18, r0(L) + pick(84, 92)(L) - 34, L.cw - 36, 20), None, 'hq_income', 4, HP))
    # right: the missions on offer
    ob, mhy = objective_block(lambda L: L.rx, top, lambda L: L.rw)   # the objectives above them (montotech, 0.4.12)
    ws += ob
    ws += heading(lambda L: (L.rx, mhy(L), L.rw, L.th), 'MISSIONS')
    m0 = lambda L: mhy(L) + L.th + 6
    ws += none_note('NONE ON THE MAP', 'ms_count', lambda L: L.rx, m0, lambda L: L.rw)
    fits = min((CLOCK_BAR(L)[1] - 4 - m0(L)) // p for L, p in ((D, 92), (T, 96)))
    ws += mission_rows(lambda L: L.rx, m0, lambda L: L.rw, n=min(6, fits))
    ws += clock_bar('geoscape')
    return dept_page('geoscape', 'GEOSCAPE', body=ws, scrolls=list(CLOCK_SCROLLS))   # no clock line under the title: the clock bar shows it (montotech, 0.4.12)


def armory_page():
    """The roster, one big card per soldier: the class first (its emblem in a hexagon, its name in cyan under the soldier's), the
    rank and the status on the right (montotech, 0.4.7: the class read as an afterthought next to the rank)"""
    full = lambda L: L.W - 32
    ws = heading(lambda L: (16, L.top, full(L), L.th), 'SOLDIERS', right_bind='hq_roster_count')
    # the order (montotech, 1.0.5): default (the game's), rank, class, status; a second tap on the lit chip reverses it. The module sorts
    # by @flag:roster_sort (2 x chip, + 1 turned) and publishes r_sort_<k> (0 off, 1 lit, 2 lit and turned) and r_sort_arrow_<k>
    # (2 down, where every chip starts; 1 up), the triangle at the chip's right
    for k, name in enumerate(ROSTER_SORTS):
        r = lambda L, k=k: (16 + 190 + k * 144, L.top + 3, 136, L.th - 6)
        mid = lambda L, r=r: (r(L)[0] + (r(L)[2] - 18) // 2, r(L)[1] + (r(L)[3] - 15) // 2, r(L)[2] - 30, 15)
        tri = lambda L, r=r: (r(L)[0] + r(L)[2] - 24, r(L)[1] + (r(L)[3] - 12) // 2, 12, 12)
        on, arrow = 'r_sort_' + str(k), 'r_sort_arrow_' + str(k)
        ws += [img('panel_fill', r, EMPTY, **SLICE), img('panel_line', r, LINE_DIM, **SLICE),
               gate(img('panel_fill', r, CYAN, **SLICE), on, 1), gate(label(mid, name, None, 3, DARK, 'center'), on, 1),
               gate(label(mid, name, None, 3, DIM, 'center'), on, None, 0),
               gate(img('tri', tri, DARK), arrow, 1, 1), gate(img('tri_dn', tri, DARK), arrow, 2, 2),
               gate(tap(r, 'rsort_' + str(2 * k)), on, None, 0),       # off: this order
               gate(tap(r, 'rsort_' + str(2 * k + 1)), on, 1, 1),      # lit: reversed
               gate(tap(r, 'rsort_' + str(2 * k)), on, 2, 2)]          # lit and reversed: back
    y = lambda L: L.top + L.th + 6
    pitch = (101, 114)
    cw = lambda L: (full(L) - 10) // 2
    ch = lambda L: pick(*pitch)(L) - 6
    hexs = lambda L: ch(L) - 16
    one = [img('panel_fill', lambda L: (16, y(L), cw(L), ch(L)), PANEL, **SLICE),
           img('panel_line', lambda L: (16, y(L), cw(L), ch(L)), LINE_DIM, **SLICE),
           img('hex_fill', lambda L: (29, y(L) + 8, hexs(L), hexs(L)), '#FF0B1F26'),
           img('hex_line', lambda L: (29, y(L) + 8, hexs(L), hexs(L)), CYAN),
           W('image', lambda L: (29 + hexs(L) // 4, y(L) + 8 + hexs(L) // 4, hexs(L) // 2, hexs(L) // 2), src_bind='r{i}_emblem', tint=CYAN),
           label(lambda L: (29 + hexs(L) + 10, y(L) + pick(20, 24)(L), cw(L) - hexs(L) - 205, 25), None, 'r{i}_name', 5, TEXT, max_lines=1),
           label(lambda L: (29 + hexs(L) + 10, y(L) + ch(L) - pick(40, 44)(L), cw(L) - hexs(L) - 205, 20), None, 'r{i}_cls', 4, CYAN, max_lines=1),
           W('image', lambda L: (16 + cw(L) - 46, y(L) + pick(14, 18)(L), 32, 32), src_bind='r{i}_rank', tint=GOLD),
           label(lambda L: (16 + cw(L) - 54, y(L) + pick(20, 24)(L), 150, 20), None, 'r{i}_rankname', 4, GOLD, 'right')]
    for tone, color in ((0, HP), (1, GOLD), (2, RED), (3, DIM)):
        one.append(dict(gate(label(lambda L: (16 + cw(L) - 16, y(L) + ch(L) - pick(38, 42)(L), 190, 20), None, 'r{i}_status', 4, color,
                                   'right'), 'r{i}_tone', tone, tone), need_bind='r{i}_show'))
    ws += scrolled(rep(one, MaxRoster, dy=pitch, dx=((D.W - 32 - 10) // 2 + 10, (T.W - 32 - 10) // 2 + 10), cols=2, show='r{i}_show'),
                   'armory')
    ar = lambda L: (16, y(L), full(L) + 12, tab_y(L) - 10 - y(L))
    regions = scroll_regions('armory', ar, pitch, 'r_count')
    ws += more_fade('armory', ar)
    return dept_page('armory', 'ARMORY', body=ws, scrolls=regions)


def command_page():
    """The Resistance and its enemies (montotech, 0.4.13): each faction with its resistance orders; each Chosen with its strengths,
    weaknesses, the regions it holds and the hunt for its stronghold; the covert action under way in full (soldiers, reward,
    risks), the ones on offer under it"""
    top = lambda L: L.top
    ws = heading(lambda L: (L.cx, top(L), L.cw, L.th), 'RESISTANCE FACTIONS')
    f0 = lambda L: top(L) + L.th + 6
    fh = pick(84, 92)
    ws += none_note('NO FACTIONS MET YET', 'cf_count', lambda L: L.cx, f0, lambda L: L.cw)
    one = [img('panel_fill', lambda L: (L.cx, f0(L), L.cw, fh(L)), PANEL, **SLICE),
           label(lambda L: (L.cx + 18, f0(L) + 10, 300, 25), None, 'cf{i}_name', 5, TEXT),
           label(lambda L: (L.cx + L.cw - 16, f0(L) + 13, 200, 20), None, 'cf{i}_infl', 4, CYAN, 'right'),
           label(lambda L: (L.cx + 18, f0(L) + 46, 100, 15), 'ORDERS', None, 3, DIM),
           label(lambda L: (L.cx + 96, f0(L) + 46, L.cw - 112, 15), None, 'cf{i}_orders', 3, PALE, wrap_width=min(D.cw, T.cw) - 112,
                 max_lines=2, line_gap=6)]
    ws += rep(one, 3, dy=(90, 98), show='cf{i}_show')
    cy_ = lambda L: f0(L) + 3 * pick(90, 98)(L) + 8
    ws += heading(lambda L: (L.cx, cy_(L), L.cw, L.th), 'THE CHOSEN', color=RED)
    c0 = lambda L: cy_(L) + L.th + 6
    ch = pick(122, 128)
    ws += none_note('NONE ENCOUNTERED YET', 'ch_count', lambda L: L.cx, c0, lambda L: L.cw)
    one = [img('panel_fill', lambda L: (L.cx, c0(L), L.cw, ch(L)), '#E0260B10', **SLICE),
           img('bar_accent', lambda L: (L.cx, c0(L), 4, ch(L)), RED),
           label(lambda L: (L.cx + 18, c0(L) + 10, 300, 25), None, 'ch{i}_name', 5, TEXT),
           label(lambda L: (L.cx + L.cw - 16, c0(L) + 13, 200, 20), None, 'ch{i}_know', 4, RED, 'right'),
           label(lambda L: (L.cx + 18, c0(L) + pick(45, 47)(L), 100, 15), 'STRONG', None, 3, DIM),
           label(lambda L: (L.cx + 96, c0(L) + pick(43, 45)(L), L.cw - 112, 20), None, 'ch{i}_strong', 4, TEXT, max_lines=1),
           label(lambda L: (L.cx + 18, c0(L) + pick(71, 74)(L), 100, 15), 'WEAK', None, 3, DIM),
           label(lambda L: (L.cx + 96, c0(L) + pick(69, 72)(L), L.cw - 112, 20), None, 'ch{i}_weak', 4, HP, max_lines=1),
           label(lambda L: (L.cx + 18, c0(L) + ch(L) - 25, L.cw - 36, 15), None, 'ch{i}_info', 3, PALE, max_lines=1)]
    ws += rep(one, 3, dy=(128, 134), show='ch{i}_show')
    # right: the covert action under way, then what the Ring offers (moved down by the card while there is one: cv_show)
    ws += heading(lambda L: (L.rx, top(L), L.rw, L.th), 'COVERT ACTIONS')
    o0 = lambda L: top(L) + L.th + 6
    ws += none_note('NONE YET', 'co_any', lambda L: L.rx, o0, lambda L: L.rw)
    CV_H = 200
    cv = lambda L: (L.rx, o0(L), L.rw, CV_H)
    card = panel(cv, PANEL_HI, LINE)
    card += [img('bar_accent', lambda L: (L.rx, o0(L), 4, CV_H), GOLD),
             label(lambda L: (L.rx + 18, o0(L) + 12, 200, 15), 'UNDER WAY', None, 3, GOLD),
             label(lambda L: (L.rx + 18, o0(L) + 32, L.rw - 160, 25), None, 'cv_name', 5, TEXT, max_lines=1),
             label(lambda L: (L.rx + L.rw - 16, o0(L) + 32, 200, 25), None, 'cv_time', 5, CYAN, 'right')]
    for k, (cap, bind, color) in enumerate((('SOLDIERS', 'cv_staff', TEXT), ('REWARD', 'cv_reward', HP), ('RISKS', 'cv_risks', GOLD))):
        yy = lambda L, k=k: o0(L) + 76 + 42 * k
        card += [label(lambda L, yy=yy: (L.rx + 18, yy(L) + 2, 120, 15), cap, None, 3, DIM),
                 label(lambda L, yy=yy: (L.rx + 120, yy(L), L.rw - 136, 20), None, bind, 4, color,
                       wrap_width=min(D.rw, T.rw) - 136, max_lines=2, line_gap=4)]
    ws += gates(card, 'cv_show', 1)
    ws += [dict(w, y_bind='cv_show', y_scale=CV_H + 8) for w in list_rows('co', 6, lambda L: L.rx, o0, lambda L: L.rw, (52, 56), time_w=16)]
    # opened from the Avenger banner, not a tab: the same emblem in the same place, and a tap on it goes back (montotech, 0.4.11)
    return dept_page('command', 'COMMAND', body=ws, emblem=avenger_emblem(), banner_tap='go_tactical')


def xcom2_command_page():
    """XCOM 2's COMMAND (montotech, 2026-12-16): what its command room shows on the top screen, the Objectives (each main objective
    under way with its text, and its sub objectives under way) and the Avenger Report (a row per facility: staff, power, when it
    was built, its status; sorted by name, as the report opens)"""
    top = lambda L: L.top
    ws = heading(lambda L: (L.cx, top(L), L.cw, L.th), 'OBJECTIVES')
    g0 = lambda L: top(L) + L.th + 6
    ws += none_note('NONE UNDER WAY', 'cg_count', lambda L: L.cx, g0, lambda L: L.cw)
    gh = lambda L: (tab_y(L) - 10 - g0(L) - 8) // 2   # two main objectives fit; a third waits for one of them to finish
    for k in range(2):
        y = lambda L, k=k: g0(L) + k * (gh(L) + 8)
        card = panel(lambda L, y=y: (L.cx, y(L), L.cw, gh(L)), PANEL_HI, LINE)
        card += [img('bar_accent', lambda L, y=y: (L.cx, y(L), 4, gh(L)), GOLD),
                 label(lambda L, y=y: (L.cx + 18, y(L) + 12, 300, 15), 'MAIN OBJECTIVE', None, 3, GOLD),
                 label(lambda L, y=y: (L.cx + 18, y(L) + 32, L.cw - 36, 54), None, f'cg{k}_title', 5, TEXT,
                       wrap_width=min(D.cw, T.cw) - 36, max_lines=2, line_gap=4),
                 label(lambda L, y=y: (L.cx + 18, y(L) + 98, L.cw - 36, 84), None, f'cg{k}_desc', 3, PALE,
                       wrap_width=min(D.cw, T.cw) - 36, max_lines=4, line_gap=6)]
        ws += gates(card, f'cg{k}_show', 1)
        ws.append(gate(label(lambda L, y=y: (L.cx + 18, y(L) + 186, 300, 15), 'SUB OBJECTIVES', None, 3, DIM), f'cg{k}_s0_show', 1))
        for j in range(2):
            sy = lambda L, y=y, j=j: y(L) + 208 + j * 70
            sub = [label(lambda L, sy=sy: (L.cx + 18, sy(L), L.cw - 36, 20), None, f'cg{k}_s{j}_title', 4, CYAN, max_lines=1),
                   label(lambda L, sy=sy: (L.cx + 18, sy(L) + 24, L.cw - 36, 36), None, f'cg{k}_s{j}_desc', 3, DIM,
                         wrap_width=min(D.cw, T.cw) - 36, max_lines=2, line_gap=6)]
            ws += gates(sub, f'cg{k}_s{j}_show', 1)
    # right: the Avenger Report, a row per facility in a list that scrolls
    ws += heading(lambda L: (L.rx, top(L), L.rw, L.th), 'AVENGER REPORT', right_bind='hq_power')
    r0 = lambda L: top(L) + L.th + 6
    pitch = (62, 66)
    rh = lambda L: pick(*pitch)(L) - 6
    rw = lambda L: L.rw - 12   # room for the scroll bar
    # a row: the facility and its power; under them its staff and status (one line, coloured by the module) and when it was built
    one = [img('panel_fill', lambda L: (L.rx, r0(L), rw(L), rh(L)), PANEL, **SLICE),
           label(lambda L: (L.rx + 16, r0(L) + 7, rw(L) - 150, 20), None, 'rp{i}_name', 4, TEXT, max_lines=1),
           label(lambda L: (L.rx + rw(L) - 14, r0(L) + 7, 120, 20), None, 'rp{i}_pow_make', 4, HP, 'right'),
           label(lambda L: (L.rx + rw(L) - 14, r0(L) + 7, 120, 20), None, 'rp{i}_pow_use', 4, DIM, 'right'),
           label(lambda L: (L.rx + 16, r0(L) + rh(L) - 22, rw(L) - 210, 15), None, 'rp{i}_detail', 3, PALE, max_lines=1, color_markup=True),
           label(lambda L: (L.rx + rw(L) - 14, r0(L) + rh(L) - 22, 180, 15), None, 'rp{i}_built', 3, DIM, 'right')]
    ws += scrolled(rep(one, 20, dy=pitch, show='rp{i}_show'), 'report')
    ar = lambda L: (L.rx, r0(L), L.rw, tab_y(L) - 10 - r0(L))
    regions = scroll_regions('report', ar, pitch, 'rp_count', cols=1)
    ws += more_fade('report', ar)
    return dept_page('command', 'COMMAND', body=ws, emblem=avenger_emblem(), banner_tap='go_tactical', scrolls=regions)


# The soldier's and the enemies' panels fade out while the shot panel slides in over them, and back while it slides out. The box is
# the right column of both layouts at once (a group has one box; 4:3 612..1264 x 96..756, Thor 592..1224 x 108..860)
UNDER_ANIM = {'bind': '!shot_open', 'group': 'under', 'from': 'fade', 'ms': 240, 'easing': 'ease_out', 'box': [592, 96, 672, 764]}


def tactical_page():
    under = [dict(w, anim=UNDER_ANIM) for w in detail() + enemies()]
    mission = [w if 'need_bind' in w or w.get('hide_bind') in (None, 'in_mission') else dict(w, need_bind='in_mission')
               for w in header() + squad() + under + shot_panel() + abilities()]   # the same rule as the Avenger's
    widgets = backgrounds() + mission + standby() + avenger()
    return {'id': 'tactical', 'title': 'Tactical', 'widgets': widgets, 'scrolls': list(AVENGER_SCROLLS) + list(SQUAD_SCROLLS) + list(ABIL_SCROLLS) + list(ENEMY_SCROLLS)}


# ---- the soldier page: everything about the soldier the game has selected -------------------------------------------------

STATS = [('HEALTH', 'd_hp'), ('AIM', 'd_aim'), ('MOBILITY', 'd_mob'), ('WILL', 'd_will_full'), ('HACK', 'd_hack'),
         ('DEFENSE', 'd_def'), ('DODGE', 'd_dodge'), ('ARMOR', 'd_armor'), ('CRIT', 'd_crit'), ('PSI', 'd_psi')]


def soldier_page():
    emblem = [W('image', lambda L: (40, L.hy + (L.hh - 52) // 2, 52, 52), src_bind='d_rank_img', tint=DARK)]
    ws = backgrounds() + title_bar(emblem, title_bind='d_name', sub_bind='d_cls')
    ws += back_button()
    top = lambda L: L.top
    # left: the class emblem, rank, status and cover
    lw = 472
    pr = lambda L: (16, top(L), lw, L.H - 12 - top(L))
    body = panel(pr, PANEL, LINE)
    ps = lambda L: min(lw - 80, pr(L)[3] - 330)
    port = lambda L: (16 + (lw - ps(L)) // 2, top(L) + 24, ps(L), ps(L))
    body += [img('soldier_glow', port, '#505ED3E6'),
             W('image', lambda L: (port(L)[0] + ps(L) // 5, port(L)[1] + ps(L) // 5, ps(L) * 3 // 5, ps(L) * 3 // 5), src_bind='d_emblem',
               tint=CYAN),
             W('rect', lambda L: (40, port(L)[1] + ps(L) + 12, lw - 48, 2), color=CLEAR, bg='#605ED3E6')]
    iy = lambda L: port(L)[1] + ps(L) + 32
    body += [W('image', lambda L: (40, iy(L), 56, 56), src_bind='d_rank_img', tint=GOLD),
             label(lambda L: (112, iy(L) + 2, 340, 25), None, 'd_rank', 5, GOLD),
             label(lambda L: (112, iy(L) + 34, 340, 20), None, 'd_class', 4, PALE)]
    sy = lambda L: iy(L) + 84
    body.append(label(lambda L: (40, sy(L), 200, 15), 'STATUS', None, 3, DIM))
    for k, color in ((0, CYAN), (1, GOLD), (2, RED)):
        body.append(gate(label(lambda L: (40, sy(L) + 20, 400, 25), None, 'd_status', 5, color), 'd_status_color', k, k))
    cy = lambda L: sy(L) + 64
    body.append(label(lambda L: (40, cy(L), 200, 15), 'COVER', None, 3, DIM))
    sh = lambda L: (40, cy(L) + 20, 26, 31)
    body += gates([img('shield_fill', sh, CYAN)], 'd_cover', 2, 2)
    body += gates([img('shield_line', sh, CYAN), img('shield_half', sh, CYAN)], 'd_cover', 1, 1)
    body += gates([img('shield_fill', sh, '#50F3C24F'), img('shield_line', sh, GOLD)], 'd_cover', 0, 0)
    body.append(label(lambda L: (80, cy(L) + 24, 340, 25), None, 'd_cover_text', 5, TEXT))
    # what keeps the soldier up, in one place (montotech, 1.1.8): health, armor and shield as numbers, then drawn as the ENEMIES rows
    # draw them (the shield over the health, the armor after it); in War of the Chosen the Will and its bar under them
    vy = lambda L: cy(L) + 84
    body.append(W('rect', lambda L: (40, cy(L) + 66, lw - 48, 2), color=CLEAR, bg='#605ED3E6'))
    for k, (cap, bind) in enumerate((('HEALTH', 'd_hp'), ('ARMOR', 'd_armor'), ('SHIELD', 'd_shield'))):
        body.append(label(lambda L, k=k: (40 + k * 150, vy(L), 140, 15), cap, None, 3, DIM))
        body.append(label(lambda L, k=k: (40 + k * 150, vy(L) + 20, 140, 25), None, bind, 5, TEXT))
    for big, (pw, ph, gap, aw, ah) in ((0, (22, 16, 4, 19, 27)), (1, (14, 14, 3, 16, 23))):
        at = lambda L, pw=pw, ph=ph: (40, vy(L) + 66, pw, ph)
        for state, color in ((0, HP), (1, GOLD)):
            body.append(gate(dict(W('pips', at, src='file:img/pip_hp.png', bind='d_hp_n', max_bind='d_hp_cap', gap=gap, tint=color,
                                    bg=EMPTY), need_bind='d_big' if big else '!d_big'), 'd_hp_state', state, state))
        body.append(gate(W('pips', lambda L, pw=pw: (40, vy(L) + 57, pw, 6), src='file:img/pip_hp.png', bind='d_sh_n', max_bind='d_sh_n',
                           gap=gap, tint=ORANGE, bg=CLEAR), 'd_big', big, big))
        body.append(gate(W('pips', lambda L, ph=ph, aw=aw, ah=ah: (40, vy(L) + 66 + (ph - ah) // 2, aw, ah), src='file:img/pip_sh.png',
                           bind='d_ar_n', max_bind='d_ar_n', gap=-2, tint=GOLD, bg=CLEAR, x_bind='d_hp_cap', x_scale=pw + gap),
                         'd_big', big, big))
    if WOTC:
        body.append(label(lambda L: (40, vy(L) + 100, 140, 15), 'WILL', None, 3, DIM))
        body.append(label(lambda L: (40, vy(L) + 120, 200, 25), None, 'd_will_full', 5, TEXT))
        for state, color in ((0, HP), (1, GOLD), (2, RED)):
            body.append(gate(W('bar', lambda L: (190, vy(L) + 128, 256, 8), bind='d_will_n', max_bind='d_will_max', color=color, bg=EMPTY,
                               frame=0), 'd_will_state', state, state))
    # right: stats, then gear
    rx = lambda L: 16 + lw + 16
    rw = lambda L: L.W - 16 - rx(L)
    body += heading(lambda L: (rx(L), top(L), rw(L), L.th), 'STATS')
    gy = lambda L: top(L) + L.th + 8
    gh = pick(96, 104)
    body += panel(lambda L: (rx(L), gy(L), rw(L), 2 * gh(L) + 16), PANEL, LINE)
    shown = [s for s in STATS if s[0] not in ('HEALTH', 'ARMOR') and not (WOTC and s[0] == 'WILL')]   # the left panel has those
    for k, (cap, bind) in enumerate(shown):
        r, c = k // 4, k % 4
        cxl = lambda L, c=c: rx(L) + 22 + c * (rw(L) - 44) // 4
        ryl = lambda L, r=r: gy(L) + 12 + r * gh(L)
        body.append(label(lambda L, cxl=cxl, ryl=ryl: (cxl(L), ryl(L), 140, 15), cap, None, 3, DIM))
        body.append(label(lambda L, cxl=cxl, ryl=ryl: (cxl(L), ryl(L) + 24, 140, 35), None, bind, 7, TEXT))
    ey = lambda L: gy(L) + 2 * gh(L) + 28
    body += heading(lambda L: (rx(L), ey(L), rw(L), L.th), 'GEAR', right_bind='d_weapon_dmg')
    py = lambda L: ey(L) + L.th + 8
    ph = lambda L: L.H - 12 - py(L)
    body += panel(lambda L: (rx(L), py(L), rw(L), ph(L)), PANEL, LINE)
    gi = lambda L: (rx(L) + 16, py(L) + 10, 50, 50)
    row = [img('sq_fill', gi, '#FF0B1F26', **SQ), img('sq_line', gi, LINE_DIM, **SQ),
           W('image', lambda L: (rx(L) + 21, py(L) + 15, 40, 40), src_bind='g{i}_icon', tint=CYAN),
           label(lambda L: (rx(L) + 80, py(L) + 12, 200, 15), None, 'g{i}_slot', 3, DIM),
           label(lambda L: (rx(L) + 80, py(L) + 30, 400, 25), None, 'g{i}_name', 5, TEXT),
           label(lambda L: (rx(L) + rw(L) - 22, py(L) + 32, 260, 20), None, 'g{i}_note', 4, GOLD, 'right')]
    body += rep(row, 8, dy=(68, 72), show='g{i}_show')
    ws += gates(body, 'd_show', 1)
    ws.append(gate(label(lambda L: (L.W // 2, L.H // 2, 800, 25), 'NO SOLDIER SELECTED', None, 5, DIM, 'center'), 'd_show', None, 0))
    return {'id': 'soldier', 'title': 'Soldier', 'widgets': ws}


# ---- the objective page: the mission's objectives and a map turned the way the game's camera looks ---------------------------

MAP_S = 672          # the map board, the same size in both layouts
MAP_SPAN = 1000      # xcom_module.cpp MapSpan: positions are published on 0..1000


CHOSEN_SCROLLS = []   # chosen_page() fills it
CP_ROW = (92, 92)   # one trait: its name, then the game's description under it (up to two lines); one pitch for both layouts, as
# the strengths' y_scale is one number


def chosen_page():
    """A Chosen's profile, opened from its row in ENEMIES (montotech, 1.0.0): its health right now on the left, then what
    hurts it (WEAKNESSES first, as that is what a player looks for) and what it brings (STRENGTHS) as the game reveals them,
    each with the game's own description; one not revealed yet stays unknown, as the game shows it"""
    emblem = [W('image', lambda L: (40, L.hy + (L.hh - 52) // 2, 52, 52), src='file:img/head_chosen.png', tint=DARK)]
    ws = backgrounds() + title_bar(emblem, title_bind='cp_name', sub_bind='cp_sub')
    ws += back_button()
    top = lambda L: L.top
    lw = 400
    pr = lambda L: (16, top(L), lw, L.H - 12 - top(L))
    body = panel(pr, '#E0260B10', '#C0E0393F')
    body.append(img('bar_accent', lambda L: (16, top(L), 4, pr(L)[3]), RED))
    ps = 168
    port = lambda L: (16 + (lw - ps) // 2, top(L) + 24, ps, ps)
    body += [img('soldier_glow', port, '#50E0393F'),
             img('head_chosen.png', lambda L: (port(L)[0] + 34, port(L)[1] + 34, 100, 100), RED),
             W('rect', lambda L: (40, top(L) + 212, lw - 48, 2), color=CLEAR, bg='#60E0393F')]
    hy = lambda L: top(L) + 232
    body += [label(lambda L: (40, hy(L), 200, 15), 'HEALTH', None, 3, DIM),
             label(lambda L: (40, hy(L) + 22, 340, 35), None, 'cp_hp_text', 7, TEXT)]
    # up to 15 pips a row, two rows (the module splits them: cp_hp_a / _b)
    for part, dy in (('a', 74), ('b', 96)):
        body.append(W('pips', lambda L, dy=dy: (40, hy(L) + dy, 20, 14), src='file:img/pip_hp.png', bind=f'cp_hp_{part}',
                      max_bind=f'cp_hp_{part}_max', gap=4, tint=RED, bg=EMPTY))
    sy = lambda L: hy(L) + 136
    for k, (cap, bind) in enumerate((('ARMOR', 'cp_armor'), ('SHIELD', 'cp_shield'))):
        xx = 40 + k * 170
        body += [label(lambda L, xx=xx: (xx, sy(L), 160, 15), cap, None, 3, DIM),
                 label(lambda L, xx=xx: (xx, sy(L) + 22, 160, 30), None, bind, 6, TEXT)]
    ky = lambda L: sy(L) + 80
    body += [W('rect', lambda L: (40, ky(L) - 12, lw - 48, 2), color=CLEAR, bg='#60E0393F'),
             label(lambda L: (40, ky(L) + 4, 300, 15), 'KNOWLEDGE OF XCOM', None, 3, DIM),
             label(lambda L: (40, ky(L) + 26, 340, 25), None, 'cp_know', 5, RED, max_lines=1),
             label(lambda L: (40, ky(L) + 66, 300, 15), 'STATUS', None, 3, DIM),
             label(lambda L: (40, ky(L) + 88, 340, 25), None, 'cp_status', 5, GOLD, max_lines=1),
             label(lambda L: (40, ky(L) + 124, lw - 48, 15), None, 'cp_note', 3, PALE, wrap_width=lw - 48, max_lines=3, line_gap=6)]
    # right: weaknesses, then strengths (moved down by however many weaknesses there are: cp_wk_count), in a region that scrolls by
    # drag if a Chosen ever has more than fits (montotech, 1.0.0); the module counts its rows (cp_rows: traits + 1 for the second heading)
    rx = lambda L: 16 + lw + 16
    rw = lambda L: L.W - 16 - rx(L) - 12   # room for the scroll bar
    dw = min(D.W, T.W) - 16 - (16 + lw + 16) - 12 - 44
    lst = heading(lambda L: (rx(L), top(L), rw(L), L.th), 'WEAKNESSES', right_bind='cp_wk_title', color=HP)
    w0 = lambda L: top(L) + L.th + 6
    one = [img('panel_fill', lambda L: (rx(L), w0(L), rw(L), pick(*CP_ROW)(L) - 6), PANEL, **SLICE),
           label(lambda L: (rx(L) + 18, w0(L) + 10, rw(L) - 36, 25), None, 'cw{i}_name', 5, HP, max_lines=1),
           label(lambda L: (rx(L) + 18, w0(L) + 40, rw(L) - 36, 20), None, 'cw{i}_text', 4, PALE, wrap_width=dw, max_lines=2,
                 line_gap=6)]
    lst += rep(one, 4, dy=CP_ROW, show='cw{i}_show')
    s_ = lambda L: w0(L) + 10
    lst += [dict(w, y_bind='cp_wk_count', y_scale=CP_ROW[0]) for w in
            heading(lambda L: (rx(L), s_(L), rw(L), L.th), 'STRENGTHS', right_bind='cp_st_title', color=RED)]
    s0 = lambda L: s_(L) + L.th + 6
    one = [img('panel_fill', lambda L: (rx(L), s0(L), rw(L), pick(*CP_ROW)(L) - 6), PANEL, **SLICE),
           label(lambda L: (rx(L) + 18, s0(L) + 10, rw(L) - 36, 25), None, 'cs{i}_name', 5, TEXT, max_lines=1),
           label(lambda L: (rx(L) + 18, s0(L) + 40, rw(L) - 36, 20), None, 'cs{i}_text', 4, PALE, wrap_width=dw, max_lines=2,
                 line_gap=6)]
    lst += [dict(w, y_bind='cp_wk_count', y_scale=CP_ROW[0]) for w in rep(one, 6, dy=CP_ROW, show='cs{i}_show')]
    # scrolled() takes one layout's copy at a time: split the ones both layouts share
    split = []
    for w in lst:
        if w['rect'][0] == AWAY or w['rect_alt'][0] == AWAY: split.append(w)
        else: split += [dict(w, rect_alt=away(w['rect_alt'])), dict(w, rect=away(w['rect']))]
    area = lambda L: (rx(L), top(L), rw(L) + 12, L.H - 12 - top(L))
    body += scrolled(split, 'cplist') + more_fade('cplist', area)
    CHOSEN_SCROLLS[:] = scroll_regions('cplist', area, CP_ROW, 'cp_rows', cols=1, show='cp_show')
    ws += gates(body, 'cp_show', 1)
    ws.append(gate(label(lambda L: (L.W // 2, L.H // 2, 800, 25), 'NO CHOSEN ON THIS MISSION', None, 5, DIM, 'center'), 'cp_show', None, 0))
    return {'id': 'chosen', 'title': 'Chosen', 'widgets': ws, 'scrolls': list(CHOSEN_SCROLLS)}


def objective_page():
    emblem = [img('objective', lambda L: (42, L.hy + (L.hh - 52) // 2, 52, 52), DARK)]
    ws = backgrounds() + title_bar(emblem, title_bind='op_name', sub='MISSION OBJECTIVES') + back_button()
    # the banner closes the page again: the same place that opened it (montotech, 0.4.13), up to BACK
    ws.append(tap(lambda L: (16, L.hy, L.W - 32 - BACK_W - 24, L.hh), 'go_tactical'))
    top = lambda L: L.top
    mx = lambda L: L.W - 16 - MAP_S
    lw = lambda L: mx(L) - 16 - 16
    wrap = min(D.W, T.W) - 48 - MAP_S - 86
    # left: the objectives
    body = heading(lambda L: (16, top(L), lw(L), L.th), 'OBJECTIVES', right_bind='turn_line')
    oy = lambda L: top(L) + L.th + 8
    rh = pick(44, 48)   # the same pitch as the contact rows below (montotech, 2026-12-16)
    # room for one wrapped line: an objective that wraps moves the rows under it down a line (o<k>_dy from the module, which
    # measures the text as the runtime wraps it); were the box to overflow, every objective keeps to one line (o<k>_wrap 0)
    LINE_PITCH = 4 * 5 + 8
    oh = lambda L: 3 * rh(L) + 20 + LINE_PITCH
    body += panel(lambda L: (16, oy(L), lw(L), oh(L)), PANEL, LINE)
    for k in range(3):
        ry = lambda L, k=k: oy(L) + 16 + k * rh(L)
        cbx = lambda L, ry=ry: (32, ry(L) - 2, 30, 30)
        row = gates([img('chk_fill', cbx, '#C00B1F26'), img('chk_line', cbx, PALE)], f'o{k}_state', 0, 2)
        row += gates([img('chk_mark', cbx, HP)], f'o{k}_state', 1, 1)
        row += gates([img('chk_x', cbx, RED)], f'o{k}_state', 2, 2)
        for st, color in ((0, TEXT), (1, DIM), (2, RED)):
            for two in (1, 0):
                row.append(dict(gate(label(lambda L, ry=ry: (78, ry(L) + 3, lw(L) - 86, 20), None, f'o{k}_text', 4, color, wrap_width=wrap,
                                           max_lines=2 if two else 1, line_gap=8), f'o{k}_state', st, st),
                                need_bind=f'o{k}_wrap' if two else f'!o{k}_wrap'))
        # a counter row (o<k>_state 3), the game's top-left counters: a rescue's civilians rescued of the minimum, still waiting,
        # killed (montotech, 1.0.0: they showed as COUNTERLABEL); civilian heads on a civilian count, the objective mark otherwise
        sw = lambda L: (lw(L) - 32) // 3
        for j, (tint, num, cap) in enumerate(((HP, 'c1', 'c1cap'), (PALE, 'c2', 'c2cap'), (RED, 'c3', 'c3cap'))):
            sx = lambda L, j=j: 32 + j * sw(L)
            ib = lambda L, ry=ry, sx=sx: (sx(L), ry(L) - 1, 32, 32)
            cw = [dict(gate(img('head_civilian', ib, tint), f'o{k}_state', 3, 3), need_bind=f'o{k}_civ'),
                  dict(gate(img('objective', ib, tint), f'o{k}_state', 3, 3), need_bind=f'!o{k}_civ'),
                  gate(label(lambda L, ry=ry, sx=sx: (sx(L) + 40, ry(L) - 6, 140, 20), None, f'o{k}_{num}', 4, tint), f'o{k}_state', 3, 3),
                  gate(label(lambda L, ry=ry, sx=sx: (sx(L) + 40, ry(L) + 18, 140, 15), None, f'o{k}_{cap}', 3, DIM), f'o{k}_state', 3, 3)]
            row += cw
        body += [dict(w, y_bind=f'o{k}_dy', y_scale=LINE_PITCH) for w in row]
    body.append(gate(label(lambda L: (16 + lw(L) // 2, oy(L) + oh(L) // 2 - 10, lw(L), 20), 'NO OBJECTIVES SHOWN', None, 4, DIM,
                           'center'), 'obj_count', None, 0))
    # left, below: contact (the timer, the sighted enemies)
    cy = lambda L: oy(L) + oh(L) + 16
    body += heading(lambda L: (16, cy(L), lw(L), L.th), 'CONTACT', right_bind='enemy_title_count', color=RED)
    py = lambda L: cy(L) + L.th + 8
    ph = lambda L: L.H - 12 - py(L)
    body += panel(lambda L: (16, py(L), lw(L), ph(L)), PANEL, '#C0E0393F')
    for k, tone in enumerate(TIMER_TONES):
        body += gates([label(lambda L: (16 + lw(L) - 20, py(L) + 14, 300, 15), None, 'timer_cap', 3, tone, 'right'),
                       label(lambda L: (16 + lw(L) - 20, py(L) + 34, 200, 40), None, 'timer_text', 8, tone, 'right')], 'timer_tone', k, k)
    er = pick(44, 48)
    hb = lambda L: (32, py(L) + 14, 34, 34)
    # not targetable by the selected soldier: the head on grey, as on the tactical page
    row = [dict(img('sq_fill', hb, RED, **SQ), need_bind='!e{i}_out'), dict(img('sq_fill', hb, OUT_GREY, **SQ), need_bind='e{i}_out'),
           dict(gate(img('sq_fill', hb, LOST, **SQ), 'e{i}_lost', 1, 1), need_bind='!e{i}_out'),   # the Lost: green
           W('image', lambda L: (34, py(L) + 16, 30, 30), src_bind='e{i}_head', tint=TEXT),
           label(lambda L: (80, py(L) + 21, 300, 20), None, 'e{i}_name', 4, TEXT)]
    # every enemy in sight, scrolling (montotech, 1.3.2: only the first five showed, so the Lost, who come last, never did)
    area = lambda L: (16, py(L) + 8, lw(L), ph(L) - 8 - 44)
    CONTACT_SCROLLS[:] = scroll_regions('contacts', area, (44, 48), 'enemy_count', cols=1, show='in_mission')
    body += scrolled(rep(row, MaxEnemies, dy=(44, 48), show='e{i}_seen'), 'contacts')   # not e{i}_show: off while aiming (montotech, 0.4.6)
    body += [dict(w, need_bind='in_mission') for w in more_fade('contacts', area)]
    body.append(label(lambda L: (32, py(L) + ph(L) - 34, lw(L) - 40, 20), None, 'enemy_summary', 4, PALE))
    # right: the map board
    bd = lambda L: (mx(L), top(L), MAP_S, MAP_S)
    body += panel(bd, '#E0071419', LINE)
    body.append(img('grid', lambda L: (mx(L) + 8, top(L) + 8, MAP_S - 16, MAP_S - 16), '#185ED3E6', fill='tile'))
    sc = MAP_S / MAP_SPAN

    def dot(size, src, tint, bind, show, n=1, **k):
        w = img(src, lambda L: (mx(L) - size // 2, top(L) - size // 2, size, size), tint, x_bind=bind + 'x', y_bind=bind + 'y',
                x_scale=sc, y_scale=sc, **k)
        return dict(gate(w, show, 1), repeat=n)
    body.append(dot(64, 'ring', CYAN, 'm_s{i}_', 'm_s{i}_sel', n=MaxSquad))
    body.append(dot(30, 'tri', CYAN, 'm_s{i}_', 'm_s{i}_show', n=MaxSquad))
    body.append(dot(36, 'sq_fill', RED, 'm_e{i}_', 'm_e{i}_show', n=MaxEnemies, **SQ))
    body.append(dot(36, 'sq_fill', LOST, 'm_e{i}_', 'm_e{i}_lost', n=MaxEnemies, **SQ))   # the Lost: green over the red
    w = W('image', lambda L: (mx(L) - 16, top(L) - 16, 32, 32), src_bind='m_e{i}_head', tint=TEXT, x_bind='m_e{i}_x', y_bind='m_e{i}_y',
          x_scale=sc, y_scale=sc)
    body.append(dict(gate(w, 'm_e{i}_show', 1), repeat=MaxEnemies))
    body.append(dot(60, 'objective', GOLD, 'm_o{i}_', 'm_o{i}_show', n=3))
    # under the board: which way is up, the legend, the scale
    ty = lambda L: top(L) + MAP_S + 16
    th = lambda L: 70
    body += panel(lambda L: (mx(L), ty(L), MAP_S, th(L)), PANEL, LINE_DIM)
    lg = lambda L: ty(L) + 24
    body += [img('tri', lambda L: (mx(L) + 20, lg(L), 22, 22), CYAN), label(lambda L: (mx(L) + 50, lg(L) + 2, 140, 20), 'SQUAD', None, 4, PALE),
             img('sq_fill', lambda L: (mx(L) + 160, lg(L) - 1, 24, 24), RED, **SQ),
             label(lambda L: (mx(L) + 192, lg(L) + 2, 200, 20), 'ENEMY IN SIGHT', None, 4, PALE),
             img('objective', lambda L: (mx(L) + 370, lg(L) - 3, 28, 28), GOLD),
             label(lambda L: (mx(L) + 406, lg(L) + 2, 160, 20), 'OBJECTIVE', None, 4, PALE)]
    body.append(gate(label(lambda L: (mx(L) + 20, ty(L) + th(L) + 16, 400, 15), 'NO OBJECTIVE MARKER ON THE MAP', None, 3, GOLD), 'map_marks', None,
                     0))
    ws += gates(body, 'in_mission', 1)
    ws.append(gate(label(lambda L: (L.W // 2, L.H // 2, 800, 25), 'NOT IN A MISSION', None, 5, DIM, 'center'), 'in_mission', None, 0))
    return {'id': 'objective', 'title': 'Objective', 'widgets': ws, 'scrolls': list(CONTACT_SCROLLS)}


# ---- the HUD page: show or hide each part of the game's HUD -------------------------------------------------------------

GROUPS = [   # key (module Groups[].flag), title, where it is
    ('abilities', 'ABILITY BAR', 'ICONS ALONG THE BOTTOM'),
    ('soldier', 'SOLDIER INFO', 'NAME, CLASS AND PERKS'),
    ('weapon', 'WEAPON AND AMMO', 'GUN AND CLIP, BOTTOM RIGHT'),
    ('objectives', 'OBJECTIVES', 'MISSION LIST, TOP LEFT'),
    ('timer', 'TURN TIMER', 'COUNTER ON TIMED MISSIONS'),
    ('concealment', 'CONCEALMENT', 'CONCEALED / REVEALED'),
    ('buttons', 'BUTTON HINTS', 'END TURN, CHARACTER DETAILS'),
    ('flags', 'HEALTH BARS', 'BARS OVER EVERY UNIT'),
    ('enemies', 'ENEMY HEADS', 'TARGET ICONS, RIGHT SIDE'),
    ('shot', 'SHOT DETAILS', 'HIT CHANCE WHILE AIMING'),
    ('comms', 'TALKING HEAD', 'WHO IS SPEAKING, RIGHT SIDE'),   # UINarrativeCommLink; shown in Minimal (montotech, 1.0.2)
]
SITREP = ('sitrep', 'SITREP', 'MISSION CONDITIONS, LEFT SIDE')   # War of the Chosen only, after comms (montotech, 1.0.3)


def tac_groups(wotc):
    return GROUPS + [SITREP] if wotc else GROUPS


AV_GROUPS = [   # key (module Groups[].flag, the Avenger's set), title, where it is
    ('av_resources', 'RESOURCE BAR', 'POWER, SUPPLIES AND THE REST'),
    ('av_clock', 'CLOCK', 'DATE AND TIME, BOTTOM RIGHT'),   # UIEventQueue's clock (split from its events: montotech, 1.0.0)
    ('av_events', 'EVENTS', 'WHAT IS COMING, RIGHT SIDE'),   # UIEventQueue's list and EXPAND
    ('av_objectives', 'OBJECTIVES', 'THE CAMPAIGN LIST, TOP LEFT'),
    ('av_todo', 'WARNINGS', 'THINGS NEEDING ATTENTION'),
    ('av_tabs', 'DEPARTMENT TABS', 'RESEARCH TO COMMAND, BOTTOM'),
    ('av_buttons', 'BUTTON HINTS', 'CONTROLS, BOTTOM LEFT'),
    ('av_avatar', 'AVATAR PROJECT', 'METER AND DARK EVENTS, TOP'),   # hidden in Minimal and Immersive (montotech, 1.0.0)
    ('av_comms', 'TALKING HEAD', 'WHO IS SPEAKING, RIGHT SIDE'),   # the module's last group; shown in Minimal (montotech, 1.0.2)
]


def segmented(fn, bind):
    """HIDE | SHOW, the active half filled (bind: 1 = hidden)"""
    left = lambda L: (fn(L)[0], fn(L)[1], fn(L)[2] // 2, fn(L)[3])
    right = lambda L: (fn(L)[0] + fn(L)[2] // 2, fn(L)[1], fn(L)[2] - fn(L)[2] // 2, fn(L)[3])
    mid = lambda r: lambda L: (r(L)[0] + r(L)[2] // 2, r(L)[1] + (r(L)[3] - 20) // 2, r(L)[2], 20)
    ws = [img('panel_fill', fn, EMPTY, **SLICE)]
    ws += gates([img('panel_fill', left, GOLD, **SLICE), label(mid(left), 'HIDE', None, 4, DARK, 'center'),
                 label(mid(right), 'SHOW', None, 4, DIM, 'center')], bind, 1)
    ws += gates([img('panel_fill', right, CYAN, **SLICE), label(mid(left), 'HIDE', None, 4, DIM, 'center'),
                 label(mid(right), 'SHOW', None, 4, DARK, 'center')], bind, None, 0)
    return ws


def hud_page(pid='hud', groups=GROUPS, pre='hud', act='hud', sub='CHOOSE WHAT THE TOP SCREEN SHOWS IN A MISSION'):
    """A HUD page: three presets, then a HIDE | SHOW switch per group (the mission's, or the Avenger's: pid hqhud)"""
    emblem = [img('eye', lambda L: (44, L.hy + (L.hh - 32) // 2, 48, 32), DARK)]
    ws = backgrounds() + title_bar(emblem, 'HEADS-UP DISPLAY', sub=sub)
    ws += back_button()
    # the presets
    pw = lambda L: (L.W - 32 - 16) // 2
    bw = lambda L: (L.W - 32 - 32) // 3
    for k, (name, action, color, fill, now) in enumerate((('IMMERSIVE', act + '_immersive', GOLD, '#40F3C24F', 1),
                                                          ('MINIMAL', act + '_recommended', CYAN, '#405ED3E6', 2),
                                                          ('VANILLA', act + '_vanilla', PALE, '#409ACBCB', 3))):
        r = lambda L, k=k: (16 + k * (bw(L) + 16), L.pre_y, bw(L), L.pre_h)
        ws += panel(r, PANEL, color, bold=True)
        ws.append(gate(img('panel_fill', r, fill, **SLICE), pre + '_preset_now', now, now))
        ws.append(label(lambda L, r=r: (r(L)[0] + bw(L) // 2, L.pre_y + (L.pre_h - 35) // 2, bw(L), 35), name, None, 7, color, 'center'))
        ws.append(tap(r, action))
    # each element
    ws += heading(lambda L: (16, L.hlist_y, L.W - 32, L.th), 'TOP-SCREEN HUD', right_bind=pre + '_hidden_text')
    rows = (len(groups) + 1) // 2
    # the mission page's rows fill it (6 since the talking head, 1.0.2); a page with fewer keeps the height of 5
    fill = max(rows, 5)
    rh = lambda L: (L.H - 12 - L.row_y - (fill - 1) * 10) // fill
    for k, (key, title, where) in enumerate(groups):
        col, row = k // rows, k % rows
        r = lambda L, col=col, row=row: (16 + col * (pw(L) + 16), L.row_y + row * (rh(L) + 10), pw(L), rh(L))
        ws += panel(r)
        ws.append(label(lambda L, r=r: (r(L)[0] + 24, r(L)[1] + r(L)[3] // 2 - 29, 360, 25), title, None, 5, TEXT))
        ws.append(label(lambda L, r=r: (r(L)[0] + 24, r(L)[1] + r(L)[3] // 2 + 7, 360, 20), where, None, 4, DIM))
        ws += segmented(lambda L, r=r: (r(L)[0] + r(L)[2] - 20 - 184, r(L)[1] + (r(L)[3] - 54) // 2, 184, 54), 'hide_' + key)
        ws.append(tap(r, 'sw_' + key))
    return {'id': pid, 'title': 'HUD', 'widgets': ws}


STEER_BUTTONS = ('R', 'L', 'ZR', 'DRight', 'DLeft', 'A', 'B', 'Minus', 'R3')   # R3: Call Skyranger (0.4.27)   # xcom_module.cpp, Steering


def manifest_for(title, build, art):
    actions = {
        'go_hud': {'kind': 'page', 'page': 'hud'},
        'go_tactical': {'kind': 'page', 'page': 'tactical'},
        'go_soldier': {'kind': 'page', 'page': 'soldier'},
        'go_chosen': {'kind': 'page', 'page': 'chosen'},
        'go_objective': {'kind': 'page', 'page': 'objective'},
        **{'go_' + pid: {'kind': 'page', 'page': pid} for pid, _ in DEPTS},
        'go_command': {'kind': 'page', 'page': 'command'},
        'cancel': {'kind': 'module', 'action': 'cancel', 'argument': 0},
        # a tap selects that soldier / ability in the game; the module then asks for one button press at a time (want_<button>)
        'soldier': {'kind': 'module', 'action': 'soldier', 'argument': '$payload'},
        'ability': {'kind': 'module', 'action': 'ability', 'argument': '$payload'},
        'target': {'kind': 'module', 'action': 'target', 'argument': '$payload'},   # a head in the target row (0.4.13: 0.4.12 forgot it)
        # a swipe on the ability row pages it (the module's OnAction; 1.0.0 named these on the row and not here: the runtime dropped every swipe)
        'abil_next': {'kind': 'module', 'action': 'abil_next', 'argument': 0},
        'abil_prev': {'kind': 'module', 'action': 'abil_prev', 'argument': 0},
        'tg_next': {'kind': 'module', 'action': 'tg_next', 'argument': 0},   # and on the target row
        'tg_prev': {'kind': 'module', 'action': 'tg_prev', 'argument': 0},
        # END TURN: the module arms it on the first tap and presses Minus (press_Minus) on the second
        'end_turn': {'kind': 'module', 'action': 'end_turn', 'argument': 0},
        # the module publishes what the presets store (xcom_module.cpp, Settings): the switches as they are, plus the preset's mask
        'hud_immersive': {'kind': 'set_value', 'flag': 'hud_preset', 'value': '$preset_immersive'},
        'hud_recommended': {'kind': 'set_value', 'flag': 'hud_preset', 'value': '$preset_recommended'},
        'hud_vanilla': {'kind': 'set_value', 'flag': 'hud_preset', 'value': '$preset_vanilla'},
        # the Avenger's HUD: its own presets and switches (module SetFlag[1] / SetPresetPub[1])
        'go_hqhud': {'kind': 'page', 'page': 'hqhud'},
        'hqhud_immersive': {'kind': 'set_value', 'flag': 'hqhud_preset', 'value': '$hqpreset_immersive'},
        'hqhud_recommended': {'kind': 'set_value', 'flag': 'hqhud_preset', 'value': '$hqpreset_recommended'},
        'hqhud_vanilla': {'kind': 'set_value', 'flag': 'hqhud_preset', 'value': '$hqpreset_vanilla'},
    }
    flags = {'hud_preset': 0, 'hqhud_preset': 0, 'roster_sort': 0}
    for v in range(2 * len(ROSTER_SORTS)):
        actions['rsort_' + str(v)] = {'kind': 'set_value', 'flag': 'roster_sort', 'value': v}
    for key, _, _ in tac_groups(title == '0100D0B00FB74002') + AV_GROUPS:
        actions['sw_' + key] = {'kind': 'flag', 'flag': 'sw_' + key}
        flags['sw_' + key] = 0
    for b in STEER_BUTTONS:
        actions['press_' + b] = {'kind': 'button', 'button': b, 'enabled_bind': 'want_' + b}
    pictures = {'file:' + p: 'file:' + p for p in art if p.startswith('img/')}
    # the pages first: building them fills SCROLL_DERIVED, which 'derived' below takes (before, the dict took it first, so XCOM 2's
    # package had none and War of the Chosen's had XCOM 2's)
    SCROLL_DERIVED.clear()
    global WOTC
    WOTC = title == '0100D0B00FB74002'
    for L, sizes in zip((D, T), SQUAD_WILL if WOTC else SQUAD_PLAIN): L.__dict__.update(sizes)
    pages = [tactical_page(), hud_page(groups=tac_groups(WOTC)), hud_page('hqhud', AV_GROUPS, 'hqhud', 'hqhud', 'CHOOSE WHAT THE TOP SCREEN SHOWS ON THE AVENGER'),
             soldier_page(), objective_page(), research_page(), engineering_page(), geoscape_page(),
             armory_page(), command_page() if title == '0100D0B00FB74002' else xcom2_command_page()]
    if WOTC: pages.append(chosen_page())
    return {   # title_id first: the app looks for it in the first 4 KiB
        'title_id': title, 'name': TITLES[title][0], 'format': 1, 'min_runtime': 25,
        'canvas_w': D.W, 'canvas_h': D.H, 'canvas_alt': {'w': T.W, 'h': T.H, 'when': 'narrow'},
        'background': BG,
        'font': 'file:font/xcom_font.bin', 'font_atlas': 'file:font/xcom_font_atlas.png',
        'module': {'abi': 1, 'build_ids': [build]},   # tools/build_dualscreen_package.py adds the libraries
        'requires_module': True,
        'flags': flags, 'persist_flags': sorted(flags),
        'sprite_map': pictures,
        'actions': actions,
        # the press rules run only while the module is steering (steer_active), one press per rule period (100 ms) at most
        'derived': list(SCROLL_DERIVED),
        'enforce_gate': {'point': 'steer_active', 'max': 1},
        'enforce': [{'action': 'press_' + b, 'every_ms': 100} for b in STEER_BUTTONS],
        'pages': pages,
    }


PACKAGES = {'0100D0B00FB74001': 'XCOM2Tactical', '0100D0B00FB74002': 'WaroftheChosenTactical'}


def to_jpeg(png, jpg):
    """the two full-canvas backgrounds ship as JPEG (quality 85): Pillow if it is there, else macOS sips"""
    try:
        from PIL import Image
        Image.open(png).convert('RGB').save(jpg, quality=85)
    except ImportError:
        subprocess.run(['sips', '-s', 'format', 'jpeg', '-s', 'formatOptions', '85', png, '--out', jpg], check=True, capture_output=True)


def artwork(art_dir):
    """img/* from art_dir (design/assets.py's output), or else from the XCOM 2 package as it is; font/* from design/font"""
    files = {}
    if art_dir:
        with tempfile.TemporaryDirectory() as tmp:
            for f in sorted(os.listdir(art_dir)):
                if not f.endswith('.png'): continue
                if f.startswith('bg_'):
                    jpg = os.path.join(tmp, f[:-4] + '.jpg')
                    to_jpeg(os.path.join(art_dir, f), jpg)
                    files['img/' + f[:-4] + '.jpg'] = open(jpg, 'rb').read()
                else:
                    files['img/' + f] = open(os.path.join(art_dir, f), 'rb').read()
    else:
        d = os.path.join(ROOT, 'packages', PACKAGES['0100D0B00FB74001'], 'dualscreen', 'img')
        for f in sorted(os.listdir(d)):
            files['img/' + f] = open(os.path.join(d, f), 'rb').read()
    fd = os.path.join(HERE, 'design', 'font')
    for f in ('xcom_font.bin', 'xcom_font_atlas.png', 'OFL.txt'):
        files['font/' + f] = open(os.path.join(fd, f), 'rb').read()
    return files


def check(manifest, art):
    """Every picture resolves; no rect is empty; nothing small; what is on a canvas stays on it; every tap and swipe has its action"""
    for w in manifest['pages'][0]['widgets']:   # the first page before the module's first values (all 0): a bound label would draw a dash
        need = w.get('need_bind', '!')
        if 'bind_text' in w and need[0] == '!' and ('hide_bind' not in w or w.get('keep_min', -1) <= 0 <= w.get('keep_max', 0)):
            raise SystemExit(f"{w['bind_text']} would show before the module's first values")
    for page in manifest['pages']:
        for w in page['widgets']:   # 0.4.12's head taps named an action the manifest lacked: the runtime dropped every one
            for k, v in w.items():   # every gesture, not taps only (1.0.0's ability row swipes named actions the manifest lacked)
                if k.startswith('on_') and isinstance(v, str):
                    assert v in manifest['actions'], f"{page['id']}: {k} names no action '{v}'"
    for page in manifest['pages']:
        for w in page['widgets']:
            if 'src' in w and w['src'][5:] not in art: raise SystemExit(f'{page["id"]}: {w["src"]} missing')
            if w['type'] == 'label' and w['text_scale'] < 3: raise SystemExit(f'{page["id"]}: text under scale 3: {w}')
            for key, L in (('rect', D), ('rect_alt', T)):
                x, y, ww, hh = w[key]
                if ww <= 0 or hh <= 0: raise SystemExit(f'{page["id"]} {L.name}: empty rect {w}')
                if x == AWAY: continue
                if x < 0 or y < 0 or y + hh > L.H or (w['type'] != 'label' and x + ww > L.W):
                    print(f'  note {page["id"]} {L.name}: {w["type"]} {w.get("bind_text") or w.get("text") or w.get("src")} at {w[key]}')


def main():
    ap = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    ap.add_argument('--art', help="design/assets.py's output directory (default: keep the packages' pictures)")
    args = ap.parse_args()
    art = artwork(args.art)
    for title, (name, build, game) in TITLES.items():
        manifest = manifest_for(title, build, art)
        check(manifest, art)
        package = {'format': 1, 'type': 'dual-screen-mod', 'title_id': title, 'name': name, 'version': VERSION,
                   'requires_module': True, 'module': {'abi': 1, 'build_ids': [build]}, 'min_runtime': 25}
        out = os.path.join(ROOT, 'packages', PACKAGES[title])
        ds = os.path.join(out, 'dualscreen')
        for sub in ('img', 'font'):
            shutil.rmtree(os.path.join(ds, sub), ignore_errors=True)
        os.makedirs(ds, exist_ok=True)
        with open(os.path.join(out, 'package.json'), 'w') as f:
            f.write(json.dumps(package, indent=2) + '\n')
        with open(os.path.join(ds, 'manifest.json'), 'w') as f:
            f.write(json.dumps(manifest, indent=1) + '\n')
        for path, data in art.items():
            p = os.path.join(ds, path)
            os.makedirs(os.path.dirname(p), exist_ok=True)
            with open(p, 'wb') as f:
                f.write(data)
        print(out, sum(len(p['widgets']) for p in manifest['pages']), 'widgets')


if __name__ == '__main__':
    main()
