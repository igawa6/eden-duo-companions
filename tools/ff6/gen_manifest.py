#!/usr/bin/env python3
# SPDX-FileCopyrightText: Copyright 2026 blocker-3
# SPDX-License-Identifier: GPL-3.0-or-later
"""gen_manifest.py [<out dir>] - FINAL FANTASY VI (Pixel Remaster) dual-screen companion, 1240 x 1080.

Writes manifest.json into packages/FinalFantasyVI/dualscreen/ (or <out dir>). The top-level keys (actions,
page_binds, load_plan, ...) come from manifest_base.json next to this script; the pages are built here from one
small design system, so every page shares its palette, grid, type scale and components.

Design system
  Themes   The player picks a colour theme on the Settings page (flag ff6.theme: 0 Charcoal, 1 Classic blue,
           2 Parchment). The runtime cannot bind a rectangle's colour to a value, so only two layers differ per
           theme and carry a gate on the flag: the page background and the flat base colour of every window.
           Everything else is theme neutral on purpose: text, the gold accent, HP / MP / ATB colours, and the
           window gradient, ring, button faces, bar tracks and cells, which are translucent black / white
           layers that take the base colour from underneath. One widget set, one tap target per control.
  Grid     8 px unit: outer margin 32, gutter 16, window padding 24, rows 48 / 56 / 64 / 72 / 88.
  Type     text_scale 6 = title (cap 30), 5 = body (cap 25, 1:1 with the atlas), 4 = caption (cap 20).
           A label's rect y is its cap top (baseline = y + 5 * scale), so rows are laid out on baselines.
  Shapes   the runtime draws only rectangles (plus capsules for buttons), so rounded corners are drawn as a few
           stepped rectangles per corner (shape()), and a vertical gradient as bands of rectangles.
  Parts    window (themed base + gradient + ring), cell (translucent white), ring (gold selection), bar (track +
           fill), tab bar (bottom of every non-battle page, active tab gold), game button (key cap + label),
           toggle (label + switch), small button.
"""
import json
import math
import os
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
REPO = os.path.dirname(os.path.dirname(HERE))
OUT = sys.argv[1] if len(sys.argv) > 1 else os.path.join(REPO, 'packages', 'FinalFantasyVI', 'dualscreen')
VERSION = '1.0.1'

W, H = 1240, 1080
M, G, P = 32, 16, 24            # margin, gutter, window padding
CW = W - 2 * M                  # 1176
RIGHT = W - M                   # 1208
INNER_X, INNER_R = M + P, RIGHT - P   # 56 .. 1184 (window content)

# ---------------------------------------------------------------------------------------------- palette
# Themes: (name, note, page background, window base, window preview top, preview bottom)
THEME_BIND = '@flag:ff6.theme'
THEMES = [
    dict(name='Charcoal', note='Default', bg='#FF0F1012', base='#FF2A2A2F'),
    dict(name='Classic blue', note='Original', bg='#FF050A22', base='#FF152A86'),
    dict(name='Parchment', note='Warm dark', bg='#FF130D09', base='#FF44301F'),
]
OV_TOP, OV_BOT = '#1EFFFFFF', '#3A000000'     # window gradient: lightens the top, darkens the bottom
WIN_RING = '#52FFFFFF'
BTN_FILL = '#59000000'
BTN_EDGE = '#2EFFFFFF'
CELL = '#1AFFFFFF'              # translucent white over a window
DIM = '#99000000'               # darkens a disabled row
RULE = '#33FFFFFF'
TRACK = '#99000000'
TRACK_EDGE = '#33FFFFFF'
WHITE = '#FFF6F2E8'
TEXT2 = '#FFB8B2A6'             # muted labels
TEXT3 = '#FFDAD4C8'             # inactive tab / button text
FAINT = '#FF7F7B73'
GOLD = '#FFFFD35A'
GOLD_TOP, GOLD_BOT = '#FFFFE28C', '#FFF2B73A'
ON_GOLD = '#FF1A150A'
HP_COL = ['#FFF6F2E8', '#FFFFE066', '#FFFF9438', '#FFFF5A64']     # hp_state 0..3
HP_BAR = ['#FFEAF0FF', '#FFFFE066', '#FFFF9438', '#FF5A6699']
MP_BAR, MP_TEXT = '#FF5AB0FF', '#FFB4DAFF'
ATB_BAR = '#FFF5C242'
ENEMY_BAR = '#FFE07A5F'
STATUS = '#FFC9B8FF'
KEYCAP_TOP, KEYCAP_BOT = '#FFE8EEFF', '#FFB4C2EE'
SW_OFF, SW_KNOB = '#40FFFFFF', '#FFE6ECFF'
LIT = '#30FFD35A'               # active battle card

TITLE, BODY, CAP = 6, 5, 4


# ---------------------------------------------------------------------------------------------- colour
def _rgba(c):
    c = c.lstrip('#')
    return [int(c[i:i + 2], 16) for i in range(0, 8, 2)]


def _hex(v):
    return '#' + ''.join('%02X' % max(0, min(255, int(round(x)))) for x in v)


def lerp(a, b, t):
    pa, pb = _rgba(a), _rgba(b)
    return _hex([x + (y - x) * t for x, y in zip(pa, pb)])


# ---------------------------------------------------------------------------------------------- shapes
def _insets(r):
    return [int(round(r - math.sqrt(max(r * r - (r - k - 0.5) ** 2, 0)))) for k in range(r)]


def _inset(y, h, r):
    if r <= 0:
        return 0
    ins = _insets(r)
    if y < r:
        return ins[y]
    if y >= h - r:
        return ins[h - 1 - y]
    return 0


def _spans(w, h, r, t):
    r = max(0, min(r, h // 2, w // 2))
    rows = []
    for y in range(h):
        oi = _inset(y, h, r)
        if t == 0 or y < t or y >= h - t:
            rows.append(((oi, w - oi),))
        else:
            h2 = h - 2 * t
            r2 = max(0, min(r - t, h2 // 2))
            ii = t + _inset(y - t, h2, r2)
            rows.append(((oi, ii), (w - ii, w - oi)))
    return rows


def shape(x, y, w, h, r, fill, t=0, extra=None, band=8):
    """A rounded rectangle (t = 0) or ring (t > 0) as stepped rectangles. fill: one colour or (top, bottom)."""
    rows = _spans(w, h, r, t)
    nb = max(1, h // band)

    def col(row):
        if isinstance(fill, str):
            return fill
        b = min(nb - 1, row * nb // h)
        return lerp(fill[0], fill[1], (b + 0.5) / nb)

    out, start = [], 0
    for row in range(1, h + 1):
        if row == h or rows[row] != rows[start] or col(row) != col(start):
            for sx0, sx1 in rows[start]:
                if sx1 > sx0:
                    wd = {"type": "rect", "rect": [x + sx0, y + start, sx1 - sx0, row - start],
                          "bg": col(start), "color": 0}
                    wd.update(extra or {})
                    out.append(wd)
            start = row
    return out


def theme_gate(k):
    return {"hide_bind": THEME_BIND, "keep_min": k, "keep_max": k}


def window(x, y, w, h, extra=None, r=8, t=2, ring_color=WIN_RING, band=20):
    """Themed window: a flat base per theme (gated on the theme flag), then the shared gradient and ring."""
    extra = extra or {}
    assert 'hide_bind' not in extra, 'a themed window leaves hide_bind to the theme gate'
    out = []
    for k, th in enumerate(THEMES):
        out += shape(x, y, w, h, r, th['base'], extra=merge(extra, theme_gate(k)))
    out += shape(x, y, w, h, r, (OV_TOP, OV_BOT), extra=extra, band=band)
    out += shape(x, y, w, h, r, ring_color, t=t, extra=extra)
    return out


def glass(x, y, w, h, extra=None, r=8, edge=BTN_EDGE, fill=BTN_FILL, t=2):
    """A secondary surface: translucent black with a thin light ring; takes the window's colour from below."""
    return shape(x, y, w, h, r, fill, extra=extra) + shape(x, y, w, h, r, edge, t=t, extra=extra)


def ring(x, y, w, h, color, t=3, r=8, extra=None):
    return shape(x, y, w, h, r, color, t=t, extra=extra)


def solid(x, y, w, h, color, extra=None, r=0):
    if r:
        return shape(x, y, w, h, r, color, extra=extra)
    wd = {"type": "rect", "rect": [x, y, w, h], "bg": color, "color": 0}
    wd.update(extra or {})
    return [wd]


# ---------------------------------------------------------------------------------------------- widgets
def gate(need=None, hide=None, lo=None, hi=None):
    d = {}
    if need:
        d["need_bind"] = need
    if hide:
        d["hide_bind"] = hide
        if lo is not None:
            d["keep_min"] = lo
        if hi is not None:
            d["keep_max"] = hi
    return d


def merge(*ds):
    out = {}
    for d in ds:
        if d:
            out.update(d)
    return out


def rep(n, dy=0, cols=0, dx=0, row_dy=0):
    d = {"repeat": n}
    if cols:
        d.update({"repeat_cols": cols, "repeat_dx": dx, "repeat_row_dy": row_dy})
    else:
        d["repeat_dy"] = dy
    return d


def label(x, top, scale, color, text=None, bind=None, align='left', w=0, min_scale=3, extra=None):
    d = {"type": "label", "rect": [x, top, w, 0 if not w else 0], "text_scale": scale, "color": color}
    if text is not None:
        d["text"] = text
    if bind is not None:
        d["bind_text"] = bind
    if align != 'left':
        d["align"] = align
    if w:
        d.update({"wrap_width": w, "fit_text": True, "text_min_scale": min_scale, "max_lines": 1})
    d.update(extra or {})
    return d


def value(x, top, scale, color, bind, max_bind=None, align='right', extra=None, **kw):
    d = {"type": "value", "rect": [x, top, 0, 0], "bind": bind, "align": align, "text_scale": scale, "color": color}
    if max_bind:
        d.update({"max_bind": max_bind, "max_sep": " / "})
    d.update(kw)
    d.update(extra or {})
    return d


def bar(x, y, w, h, bind, max_bind, color, extra=None):
    """Thin bar: a 1 px outlined track and the fill inside it."""
    out = [{"type": "rect", "rect": [x, y, w, h], "bg": TRACK, "frame": 1, "color": TRACK_EDGE}]
    out[0].update(extra or {})
    b = {"type": "bar", "rect": [x + 1, y + 1, w - 2, h - 2], "bind": bind, "max_bind": max_bind,
         "color": color, "bg": 0, "frame": 0}
    b.update(extra or {})
    return out + [b]


def hit(wid, x, y, w, h, action, text="", color=WHITE, scale=BODY, extra=None):
    d = {"type": "button", "id": wid, "rect": [x, y, w, h], "text": text, "align": "center",
         "text_scale": scale, "bg": 0, "border": 0, "color": color, "on_tap": action}
    d.update(extra or {})
    return d


def baseline_top(base, scale):
    return base - 5 * scale


class Page:
    def __init__(self, pid):
        self.id = pid
        self.w = []
        for k, th in enumerate(THEMES):
            self.w += solid(0, 0, W, H, th['bg'], extra=theme_gate(k))
        self.nav = []

    def add(self, *items):
        for it in items:
            if isinstance(it, list):
                self.w.extend(it)
            else:
                self.w.append(it)

    def tap(self, wid):
        self.nav.append(wid)

    def json(self):
        return {"id": self.id, "nav_order": self.nav, "widgets": self.w}


# ---------------------------------------------------------------------------------------------- components
def button_face(x, y, w, h, extra=None, r=8, edge=BTN_EDGE):
    """Secondary button: dark glass with a thin light ring."""
    return glass(x, y, w, h, extra=extra, r=r, edge=edge)


def small_button(pg, wid, x, y, w, h, text, action, extra=None, nav=True, color=TEXT3):
    pg.add(button_face(x, y, w, h, extra))
    pg.add(hit(wid, x, y, w, h, action, text, color=color, extra=extra))
    if nav:
        pg.tap(wid)


def game_button(pg, wid, x, y, w, h, cap, text, action, extra=None):
    """A button that sends a controller button to the game: key cap with the glyph, then the label."""
    pg.add(button_face(x, y, w, h, extra))
    cw, ch = 56, 44
    cx, cy = x + 20, y + (h - ch) // 2
    pg.add(shape(cx, cy, cw, ch, 8, (KEYCAP_TOP, KEYCAP_BOT), extra=extra, band=6))
    pg.add(label(cx + cw // 2, cy + (ch - 20) // 2, CAP, ON_GOLD, text=cap, align='center', extra=extra))
    pg.add(label(cx + cw + 20, y + (h - 25) // 2, BODY, WHITE, text=text, extra=extra))
    pg.add(hit(wid, x, y, w, h, action, extra=extra))
    pg.tap(wid)


def toggle(pg, wid, x, y, w, h, text, state, on, action, extra=None, nav=True):
    """Label on the left, state word and a switch on the right. on = the lit variant (gold ring, gold switch)."""
    pg.add(glass(x, y, w, h, extra=extra, r=8, edge=GOLD if on else BTN_EDGE))
    pg.add(label(x + P, y + (h - 25) // 2, BODY, WHITE, text=text, extra=extra))
    sw, sh = 64, 32
    sx, sy = x + w - P - sw, y + (h - sh) // 2
    pg.add(shape(sx, sy, sw, sh, 16, GOLD if on else SW_OFF, extra=extra, band=4))
    kx = sx + sw - 28 if on else sx + 4
    pg.add(shape(kx, sy + 4, 24, 24, 12, ON_GOLD if on else SW_KNOB, extra=extra, band=4))
    pg.add(label(sx - 16, y + (h - 20) // 2, CAP, GOLD if on else TEXT2, text=state, align='right', extra=extra))
    pg.add(hit(wid, x, y, w, h, action, extra=extra))
    if nav:
        pg.tap(wid)


TABS = [('party', 'Party', 'go.status'), ('map', 'Minimap', 'go.map'), ('lists', 'Lists', 'go.lists'),
        ('records', 'Settings', 'go.records')]
TAB_Y, TAB_H = 968, 80


TAB_PAYLOAD = {'party': 1, 'map': 2, 'lists': 3, 'records': 4}


def tab_bar(pg, active):
    pg.add(glass(M, TAB_Y, CW, TAB_H, r=10, fill='#73000000', edge='#26FFFFFF'))
    tw = (CW - 16 - 3 * 8) // 4     # 284
    for k, (key, text, action) in enumerate(TABS):
        x, y, h = M + 8 + k * (tw + 8), TAB_Y + 8, TAB_H - 16
        if key == active:
            pg.add(shape(x, y, tw, h, 8, (GOLD_TOP, GOLD_BOT), band=6))
            pg.add(label(x + tw // 2, y + (h - 25) // 2, BODY, ON_GOLD, text=text, align='center'))
        else:
            # The tap sets the flag ff6.tab (1 Party, 2 Minimap, 3 Lists, 4 Settings) and a page_bind on that flag
            # opens the page (see main). A flag survives the page change; a tap selection (select_group) does not: the runtime
            # clears selections when the page changes (ResetInteraction), which is what broke the first tab memory build.
            # The page_binds that end a battle read the flag (derived ff6.ret_*) to put the screen back on the tab the player left.
            pg.add(hit('%s_tab_%s' % (pg.id, key), x, y, tw, h, 'tab.%d' % TAB_PAYLOAD[key], text, color=TEXT3))
            pg.tap('%s_tab_%s' % (pg.id, key))


# ---------------------------------------------------------------------------------------------- HP helpers
def hp_numbers(x_right, base, bind, max_bind, extra, scale=BODY):
    top = baseline_top(base, scale)
    out = []
    for st in range(3):
        out.append(value(x_right, top, scale, HP_COL[st], bind, max_bind,
                         extra=merge(extra, gate(hide=bind.replace('.hp', '.hp_state'), lo=st, hi=st))))
    out.append(label(x_right, top, scale, HP_COL[3], text='KO', align='right',
                     extra=merge(extra, gate(hide=bind.replace('.hp', '.hp_state'), lo=3, hi=3))))
    return out


def hp_bars(x, y, w, h, bind, max_bind, extra):
    out = []
    st_bind = bind.replace('.hp', '.hp_state')
    out += bar(x, y, w, h, bind, max_bind, HP_BAR[0], extra=merge(extra, gate(hide=st_bind, lo=0, hi=0)))
    for st in (1, 2, 3):
        out.append({"type": "bar", "rect": [x + 1, y + 1, w - 2, h - 2], "bind": bind, "max_bind": max_bind,
                    "color": HP_BAR[st], "bg": 0, "frame": 0,
                    **merge(extra, gate(hide=st_bind, lo=st, hi=st))})
    return out


# ================================================================================================ pages
def page_waiting():
    pg = Page('waiting')
    # With the module and the game's gallery bundle (ff6.art, 1.0.1): the game's own illustration of Terra on the Magitek
    # armor over Narshe fills the page, read from the player's romfs by the module (module:ff6art), so the package carries
    # no game art. The picture is 1322 x 972; the window keeps its shape and a slim strip below carries the text.
    art = gate(need='ff6.art')
    pad, ax = 8, G
    aw = W - 2 * ax - 2 * pad                            # 1192
    ah = round(aw * 972 / 1322)                          # 876
    pg.add(window(ax, G, aw + 2 * pad, ah + 2 * pad, extra=art))
    pg.add(solid(ax + pad, G + pad, aw, ah, '#FF000000', extra=art))
    pg.add({"type": "image", "id": "art", "rect": [ax + pad, G + pad, aw, ah], "src": "module:ff6art:1",
            "need_bind": "ff6.art"})
    sy = G + ah + 2 * pad + G                            # the strip under the picture
    sh = H - sy - G
    pg.add(window(ax, sy, aw + 2 * pad, sh, extra=art))
    pg.add(label(ax + 40, sy + 30, BODY, WHITE, text='FINAL FANTASY VI', extra=art))
    pg.add(label(ax + 40, sy + 84, CAP, TEXT2, text='Pixel Remaster companion', extra=art))
    pg.add(label(ax + aw + 2 * pad - 40, sy + 58, CAP, TEXT2, text='Waiting for a game to be loaded', align='right',
                 extra=art))
    # Without them (no module on another game version, or no bundle) the card in the middle, as in 1.0.0.
    card = gate(need='!ff6.art')
    cw_, ch_ = 760, 304
    x, y = (W - cw_) // 2, (H - ch_) // 2 - 24
    pg.add(window(x, y, cw_, ch_, r=12, extra=card))
    pg.add(label(W // 2, y + 88, TITLE, WHITE, text='FINAL FANTASY VI', align='center', extra=card))
    pg.add(solid(W // 2 - 48, y + 144, 96, 2, GOLD, extra=card))
    pg.add(label(W // 2, y + 176, BODY, TEXT2, text='Pixel Remaster companion', align='center', extra=card))
    pg.add(label(W // 2, y + 232, CAP, TEXT2, text='Waiting for a game to be loaded', align='center',
                 extra=merge(card, {"hide_bind": "module_error", "hide_eq": 1})))
    # No module instance: on any game version but update v458752 the package's build_ids or the module's
    # supports_build / create refuse the build and the host publishes module_error and module_error_message
    # (a missing or failed library does the same). The page stays here because ff6.ready never turns 1.
    pg.add(label(W // 2, y + 222, BODY, GOLD, text='Needs update v458752', align='center',
                 extra=gate(need='module_error')))
    pg.add(label(W // 2, y + 266, 3, TEXT2, bind='module_error_message', align='center',
                 extra=gate(need='module_error')))
    return pg.json()


def status_cards(pg, key, ch, step, big):
    """Party cards of the status page for one layout: 'l4' = four members (cards 160 high), 'l3' = up to three
    (taller cards that fill the same area). The module publishes party{i}.l4 / .l3 (a shown member, by the size
    of the party) and party{i}.mp_l4 / .mp_l3 (the same, and the member has MP)."""
    base_y = 160
    ex = merge(rep(4, dy=step), gate(need='party{i}.' + key))
    mpx = merge(rep(4, dy=step), gate(need='party{i}.mp_' + key))
    pg.add(window(M, base_y, CW, ch, extra=ex))
    if big:
        name_top, lv_top, sub_top = base_y + 28, base_y + 33, base_y + 40
        pg.add(solid(INNER_X, base_y + 84, INNER_R - INNER_X, 2, RULE, extra=ex))
        base, bar_y, bar_h, num_scale = base_y + 148, base_y + 166, 18, TITLE
    else:
        name_top, lv_top, sub_top = base_y + 26, base_y + 31, base_y + 36
        base, bar_y, bar_h, num_scale = base_y + 110, base_y + 122, 14, BODY
    lab_top = base - 20
    pg.add(label(INNER_X, name_top, TITLE, WHITE, bind='party{i}.name', w=300, min_scale=4, extra=ex))
    pg.add(label(380, sub_top, CAP, STATUS, bind='party{i}.status', w=520, min_scale=3,
                 extra=merge(ex, gate(hide='party{i}.status_n', lo=1))))
    pg.add(value(INNER_R, lv_top, BODY, WHITE, 'party{i}.level', text='Lv ', extra=ex))
    pg.add(value(1070, sub_top, CAP, TEXT2, 'party{i}.row', table='row', extra=ex))
    colw = (INNER_R - INNER_X - 48) // 2                # 540
    xl, xr = INNER_X, INNER_X + colw + 48
    pg.add(label(xl, lab_top, CAP, TEXT2, text='HP', extra=ex))
    pg.add(hp_numbers(xl + colw, base, 'party{i}.hp', 'party{i}.max_hp', ex, scale=num_scale))
    pg.add(hp_bars(xl, bar_y, colw, bar_h, 'party{i}.hp', 'party{i}.max_hp', ex))
    pg.add(label(xr, lab_top, CAP, TEXT2, text='MP', extra=mpx))
    pg.add(value(xr + colw, baseline_top(base, num_scale), num_scale, MP_TEXT, 'party{i}.mp', 'party{i}.max_mp',
                 extra=mpx))
    pg.add(bar(xr, bar_y, colw, bar_h, 'party{i}.mp', 'party{i}.max_mp', MP_BAR, extra=mpx))


def page_status():
    pg = Page('status')
    # header window: location + play time on the left, gil on the right
    hy, hh = M, 112
    pg.add(window(M, hy, CW, hh))
    pg.add(label(INNER_X, hy + 22, TITLE, WHITE, bind='loc.text', w=700, min_scale=3, extra=gate(need='loc.valid')))
    pg.add(label(INNER_X, hy + 68, CAP, TEXT2, text='Time'))
    pg.add(label(INNER_X + 84, hy + 68, CAP, WHITE, bind='play.text'))
    pg.add(value(INNER_R, hy + 22, TITLE, WHITE, 'gil', group=True))
    pg.add(label(INNER_R, hy + 68, CAP, TEXT2, text='Gil', align='right'))

    # party cards: two layouts that fill the area between the header and the game buttons (160 .. 848):
    # four members in 160 px cards, three or fewer in 218 px cards
    for key, ch, step, big in (('l4', 160, 176, False), ('l3', 218, 235, True)):
        status_cards(pg, key, ch, step, big)

    # game controls (hidden in a fight, where Auto takes the row) and the tab bar
    cy, chh = 864, 88
    cwid = (CW - 2 * 24) // 3                            # 376
    out_of_battle = gate(hide='ff6.in_battle', hi=0)
    game_button(pg, 'q_menu', M, cy, cwid, chh, 'X', 'Menu', 'q.menu', out_of_battle)
    game_button(pg, 'q_map', M + cwid + 24, cy, cwid, chh, 'Y', 'Map', 'q.map', out_of_battle)
    game_button(pg, 'q_enc', M + 2 * (cwid + 24), cy, cwid, chh, 'R3', 'Encounters', 'q.enc', out_of_battle)
    toggle(pg, 'q_auto', M, cy, cwid, chh, 'Auto battle', 'Off', False, 'q.auto',
           gate(need='ff6.in_battle', hide='ff6.auto_battle', hi=0))
    toggle(pg, 'q_auto_on', M, cy, cwid, chh, 'Auto battle', 'On', True, 'q.auto',
           gate(need='ff6.in_battle', hide='ff6.auto_battle', lo=1))
    tab_bar(pg, 'party')
    return pg.json()


def page_records():
    pg = Page('records')
    rows = [('Steps', 'steps'), ('Battles', 'battles'), ('Defeated', 'kills'), ('Escapes', 'escapes'),
            ('Chests', 'chests'), ('Saves', 'saves')]
    rh = 96
    ry = M
    pg.add(window(M, ry, CW, 2 * P + len(rows) * rh))
    y0 = ry + P
    for k, (text, bind) in enumerate(rows):
        y = y0 + k * rh
        if k:
            pg.add(solid(INNER_X, y, INNER_R - INNER_X, 2, RULE))
        pg.add(label(INNER_X, y + (rh - 25) // 2 + 1, BODY, TEXT2, text=text))
        pg.add(value(INNER_R, y + (rh - 30) // 2 + 1, TITLE, WHITE, bind, group=True))

    # settings: the colour theme
    sy = ry + 2 * P + len(rows) * rh + G                 # 672
    sh = TAB_Y - G - sy                                  # 280
    pg.add(window(M, sy, CW, sh))
    pg.add(label(INNER_X, sy + 28, BODY, TEXT2, text='Theme'))
    pg.add(label(INNER_R, sy + 32, CAP, FAINT, text='Applies to every page', align='right'))
    cwid = (INNER_R - INNER_X - 2 * 16) // 3
    cy, chh = sy + 76, sh - 76 - 32
    for k, th in enumerate(THEMES):
        x = INNER_X + k * (cwid + 16)
        sel = theme_gate(k)
        pg.add(button_face(x, cy, cwid, chh))
        pg.add(ring(x, cy, cwid, chh, GOLD, t=3, extra=sel))
        # preview of the theme: its page colour with a window on it
        pw, ph = 112, chh - 32
        px, py = x + 20, cy + 16
        pg.add(shape(px, py, pw, ph, 8, th['bg']))
        pg.add(shape(px + 12, py + 12, pw - 24, ph - 24, 6, th['base']))
        pg.add(shape(px + 12, py + 12, pw - 24, ph - 24, 6, (OV_TOP, OV_BOT), band=12))
        pg.add(solid(px + 24, py + ph - 30, pw - 48, 6, GOLD, r=3))
        tx = px + pw + 20
        pg.add(label(tx, cy + chh // 2 - 36, BODY, WHITE, text=th['name']))
        pg.add(label(tx, cy + chh // 2 - 2, CAP, TEXT2, text=th['note']))
        pg.add(label(tx, cy + chh // 2 + 28, CAP, GOLD, text='Selected', extra=sel))
        pg.add(hit('theme_%d' % k, x, cy, cwid, chh, 'theme.%d' % k))
        pg.tap('theme_%d' % k)
    tab_bar(pg, 'records')
    return pg.json()


# ---- the map marker: the game's red minimap arrow as pixel art (11 x 9 cells, up), turned for the other three directions ----
ARROW_CELL = 6
ARROW_COLORS = {'O': '#FF3A0707', 'L': '#FFFF7A7A', 'R': '#FFF51212', 'D': '#FFC80808'}
ARROW_UP = [
    ".....O.....",
    "....OLO....",
    "...OLLLO...",
    "..OLLRRLO..",
    ".ORRRRRRRO.",
    "ORRRDODRRRO",
    "ORRDO.ODRRO",
    "OROO...OORO",
    "OO.......OO",
]


def _arrow_rects():
    rows, cols = len(ARROW_UP), len(ARROW_UP[0])
    out = []
    for d in range(4):
        cells = {}
        for r, line in enumerate(ARROW_UP):
            for c, ch in enumerate(line):
                if ch == '.':
                    continue
                x, y = c - cols // 2, r - rows // 2             # cell offsets from the centre cell, y down
                for _ in range(d):                              # a quarter turn clockwise: (x, y) -> (-y, x)
                    x, y = -y, x
                cells[(x, y)] = ch
        rects = []
        for y in sorted({k[1] for k in cells}):                 # merge runs of one colour along a row
            xs = sorted(k[0] for k in cells if k[1] == y)
            i = 0
            while i < len(xs):
                j = i
                while j + 1 < len(xs) and xs[j + 1] == xs[j] + 1 and cells[(xs[j + 1], y)] == cells[(xs[i], y)]:
                    j += 1
                rects.append((xs[i] * ARROW_CELL - ARROW_CELL // 2, y * ARROW_CELL - ARROW_CELL // 2,
                              (j - i + 1) * ARROW_CELL, ARROW_CELL, ARROW_COLORS[cells[(xs[i], y)]]))
                i = j + 1
        out.append(rects)
    return out


ARROW = _arrow_rects()


def page_map():
    pg = Page('map')
    pad = 8
    s = TAB_Y - G - M - 2 * pad                          # 904: as large as the page allows
    wx, wy = (W - s - 2 * pad) // 2, M
    pg.add(window(wx, wy, s + 2 * pad, s + 2 * pad))
    pg.add(solid(wx + pad, wy + pad, s, s, '#FF000000'))
    # The picture is the game's frame at the last copy (592 texels, a few times a second); the window onto it, 512 texels
    # (a little less than the game's own minimap), is bound each tick to where the game's camera is now: map.vz is the zoom (592 / 512),
    # map.vx / map.vy the window's centre in 0..1 of the picture. The 40 texels on each side are what it slides over. The
    # view glides back to the bound centre one second after a finger moved it.
    pg.add({"type": "image", "id": "minimap", "rect": [wx + pad, wy + pad, s, s], "src_bind": "map.key", "src_hold": True, "need_bind": "map.marker",
            "pan_zoom": True, "min_zoom": 1.15, "max_zoom": 1.16, "view_zoom_bind": "map.vz", "view_cx_bind": "map.vx",
            "view_cy_bind": "map.vy", "view_idle_ms": 1000})
    # The world map (1.0.0): on the world map the game shows a static 800 x 800 picture with the party's dot on it. The module reads the picture once
    # (the host decodes the game's compressed texture) and publishes the dot's offset from the picture's centre in the picture's own 800 units
    # (map.wx / map.wy), so the page places the arrow with a scale of s / 800. Where the host cannot decode it the page says "No map here".
    pg.add({"type": "image", "id": "worldmap", "rect": [wx + pad, wy + pad, s, s], "src_bind": "map.wkey", "src_hold": True, "need_bind": "map.wmarker"})
    pg.add(label(W // 2, wy + pad + s // 2 - 12, BODY, TEXT2, bind='map.label', align='center'))
    # The party's marker: the game's own minimap draws a red chevron pointing the way the party faces and moving off the
    # centre near the map's edge. The runtime cannot rotate a shape, so there is one pixel-art chevron per direction,
    # each shown only while map.dir (0 up, 1 right, 2 down, 3 left) is its own; map.mx / map.my are the marker's offset
    # from the window's centre in texels (the window's 512 texels are s canvas pixels).
    cx, cy = W // 2, wy + pad + s // 2
    for d in range(4):
        for (x, y, w, h, col) in ARROW[d]:
            pg.add({"type": "rect", "rect": [cx + x, cy + y, w, h], "bg": col, "color": 0,
                    "need_bind": "map.marker", "hide_bind": "map.dir", "keep_min": d, "keep_max": d,
                    "x_bind": "map.mx", "y_bind": "map.my", "x_scale": s / 512.0, "y_scale": s / 512.0})
    for d in range(4):
        for (x, y, w, h, col) in ARROW[d]:
            pg.add({"type": "rect", "rect": [cx + x, cy + y, w, h], "bg": col, "color": 0,
                    "need_bind": "map.wmarker", "hide_bind": "map.dir", "keep_min": d, "keep_max": d,
                    "x_bind": "map.wx", "y_bind": "map.wy", "x_scale": s / 800.0, "y_scale": s / 800.0})
    tab_bar(pg, 'map')
    return pg.json()


def page_lists():
    pg = Page('lists')
    # category tabs: text with a gold underline on the active one
    tw = (CW - 3 * 8) // 4
    for k, text in enumerate(['Items', 'Key items', 'Espers', 'Magic']):
        x = M + k * (tw + 8)
        a = gate(need='ref.t%d' % k)
        n = gate(hide='ref.t%d' % k, hi=0)
        pg.add(label(x + tw // 2, M + 12, BODY, TEXT3, text=text, align='center', extra=n))
        pg.add(label(x + tw // 2, M + 12, BODY, GOLD, text=text, align='center', extra=a))
        pg.add(solid(x + 16, M + 52, tw - 32, 4, GOLD, extra=a, r=0))
        pg.add(hit('ls_t%d' % k, x, M, tw, 56, 'ref_tab_%d' % k))
        pg.tap('ls_t%d' % k)
    pg.add(solid(M, M + 58, CW, 2, RULE))

    # count line (items, key items, espers) or party member chips (magic)
    row_y = 104
    pg.add(label(INNER_X, row_y + 12, BODY, TEXT2, bind='ref.title', w=1000, extra=gate(need='ref.not_magic')))
    for k in range(4):
        x = M + k * (tw + 8)
        ex = gate(need='ref.c%d.present' % k)
        pg.add(button_face(x, row_y, tw, 48, ex, r=8))
        pg.add(ring(x, row_y, tw, 48, GOLD, t=3, extra=gate(need='ref.c%d.sel' % k)))
        pg.add(label(x + tw // 2, row_y + 11, BODY, WHITE, bind='ref.c%d.name' % k, align='center', w=tw - 32,
                     extra=ex))
        pg.add(hit('ls_c%d' % k, x, row_y, tw, 48, 'ref_char_%d' % k, extra=ex))
        pg.tap('ls_c%d' % k)

    # list window with two columns of cells
    ly, lh = 168, 624
    pg.add(window(M, ly, CW, lh))
    cwid = (CW - 2 * 16 - 16) // 2          # 564
    cr = rep(20, cols=2, dx=cwid + 16, row_dy=60)
    cx, cy = M + 16, ly + 16
    ex = merge(cr, gate(need='rl{i}.present'))
    pg.add(shape(cx, cy, cwid, 52, 6, CELL, extra=ex))
    pg.add(ring(cx, cy, cwid, 52, GOLD, t=3, r=6, extra=merge(cr, gate(need='rl{i}.sel'))))
    pg.add(label(cx + 20, cy + 13, BODY, WHITE, bind='rl{i}.name', w=380, extra=ex))
    pg.add(label(cx + cwid - 20, cy + 16, CAP, MP_TEXT, bind='rl{i}.tag', align='right', extra=ex))
    pg.add(hit('rl_{i}', cx, cy, cwid, 52, 'ref_sel_{i}', extra=ex))
    pg.add(label(W // 2, ly + lh // 2 - 15, TITLE, TEXT2, text='Nothing here yet', align='center',
                 extra=gate(need='ref.empty')))

    # description (left) and paging (right, only with more than one page)
    dy_ = ly + lh + G                                    # 808
    dh = TAB_Y - G - dy_                                 # 144
    pg.add(window(M, dy_, CW, dh))
    pw = 296
    tx_w = INNER_R - INNER_X - pw - 24                   # text column
    pg.add({"type": "label", "rect": [INNER_X, dy_ + 24, 0, 0], "bind_text": 'ref.desc', "text_scale": BODY,
            "color": WHITE, "wrap_width": tx_w, "max_lines": 3, "line_gap": 10, "need_bind": 'ref.has_desc'})
    pg.add(label(INNER_X, dy_ + (dh - 25) // 2, BODY, TEXT2, text='Tap an entry to see its description',
                 align='left', extra=gate(hide='ref.has_desc', hi=0)))
    px = INNER_R - pw
    multi = gate(hide='ref.pages', lo=2)
    pg.add(label(px + pw // 2, dy_ + 24, BODY, TEXT2, bind='ref.pg', align='center', extra=multi))
    bw, bh_ = (pw - 12) // 2, 56
    by_ = dy_ + dh - 24 - bh_
    small_button(pg, 'ls_prev', px, by_, bw, bh_, '< Prev', 'ref_prev', gate(need='ref.has_prev'))
    small_button(pg, 'ls_next', px + pw - bw, by_, bw, bh_, 'Next >', 'ref_next', gate(need='ref.has_next'))
    tab_bar(pg, 'lists')
    return pg.json()


# ---------------------------------------------------------------------------------------------- battle
def page_battle():
    pg = Page('battle')
    # enemies: one window; the rows are drawn in three layouts that all fill it (enemy.layout 1 / 2 / 3)
    ey, eh = M, 184
    pg.add(window(M, ey, CW, eh))
    ex0, ey0 = M + 14, ey + 14

    def enemy_rows(lay, n, cols, ew, rh, step):
        lg = gate(hide='enemy.layout', lo=lay, hi=lay)
        er = rep(n, cols=cols, dx=ew + 16, row_dy=step) if cols else rep(n, dy=step)
        ex = merge(er, gate(need='enemy{i}.present'), lg)
        sx = merge(er, gate(need='enemy{i}.st'), lg)
        pg.add(shape(ex0, ey0, ew, rh, 6, CELL, extra=ex))
        pg.add(ring(ex0, ey0, ew, rh, GOLD, t=4, r=6, extra=merge(er, gate(need='enemy{i}.cur'), lg)))
        if rh >= 60:
            nw = 360 if ew > 800 else 190
            pg.add(label(ex0 + 20, ey0 + 11, TITLE, WHITE, bind='enemy{i}.name', w=nw, min_scale=4, extra=ex))
            pg.add(label(ex0 + 20 + nw + 24, ey0 + 18, CAP, STATUS, bind='enemy{i}.status', w=ew - nw - 260,
                         min_scale=3, extra=sx))
            pg.add(value(ex0 + ew - 20, ey0 + 15, BODY, WHITE, 'enemy{i}.hp', 'enemy{i}.max_hp', extra=ex))
            pg.add(bar(ex0 + 20, ey0 + rh - 26, ew - 40, 14, 'enemy{i}.hp', 'enemy{i}.max_hp', ENEMY_BAR, extra=ex))
        else:
            pg.add(label(ex0 + 16, ey0 + 11, BODY, WHITE, bind='enemy{i}.name', w=170, extra=ex))
            pg.add(label(ex0 + 196, ey0 + 15, CAP, STATUS, bind='enemy{i}.status', w=84, min_scale=3, extra=sx))
            pg.add(bar(ex0 + 292, ey0 + 17, 110, 14, 'enemy{i}.hp', 'enemy{i}.max_hp', ENEMY_BAR, extra=ex))
            pg.add(value(ex0 + ew - 16, ey0 + 11, BODY, WHITE, 'enemy{i}.hp', 'enemy{i}.max_hp', extra=ex))
        pg.add(hit('bc_en_%d_{i}' % lay, ex0, ey0, ew, rh, 'bc_en_{i}',
                   extra=merge(er, gate(need='enemy{i}.tap'), lg)))

    full, half = CW - 28, (CW - 28 - 16) // 2
    enemy_rows(1, 2, 0, full, 74, 82)
    enemy_rows(2, 4, 2, half, 74, 82)
    enemy_rows(3, 6, 2, half, 48, 54)

    # party cards: four compact rows, always visible
    py0, ph, pstep = ey + eh + 16, 62, 70                 # 232
    pr = rep(4, dy=pstep)
    pe = merge(pr, gate(need='bparty{i}.present'))
    pg.add(window(M, py0, CW, ph, extra=pe, r=8))
    pg.add(shape(M, py0, CW, ph, 8, LIT, extra=merge(pr, gate(need='bparty{i}.active'))))
    pg.add(ring(M, py0, CW, ph, GOLD, t=3, extra=merge(pr, gate(need='bparty{i}.active'))))
    # a quiet outline for an empty slot
    pg.add(ring(M, py0, CW, ph, '#1EFFFFFF', t=2, extra=merge(pr, gate(hide='bparty{i}.present', hi=0))))
    pg.add(label(INNER_X, py0 + 16, TITLE, WHITE, bind='bparty{i}.name', w=190, min_scale=4,
                 extra=merge(pr, gate(need='bparty{i}.present', hide='bparty{i}.active', hi=0))))
    pg.add(label(INNER_X, py0 + 16, TITLE, GOLD, bind='bparty{i}.name', w=190, min_scale=4,
                 extra=merge(pr, gate(need='bparty{i}.active'))))
    hx, hw = 262, 300
    mx, mw = 604, 250
    ax, aw = 896, 164
    nb = py0 + 33                                         # baseline of the numbers and labels
    bar_y = py0 + 42
    pg.add(label(hx, nb - 20, CAP, TEXT2, text='HP', extra=pe))
    pg.add(hp_numbers(hx + hw, nb, 'bparty{i}.hp', 'bparty{i}.max_hp', pe))
    pg.add(hp_bars(hx, bar_y, hw, 12, 'bparty{i}.hp', 'bparty{i}.max_hp', pe))
    mpg = merge(pr, gate(need='bparty{i}.has_mp'))
    pg.add(label(mx, nb - 20, CAP, TEXT2, text='MP', extra=mpg))
    pg.add(value(mx + mw, baseline_top(nb, BODY), BODY, MP_TEXT, 'bparty{i}.mp', 'bparty{i}.max_mp', extra=mpg))
    pg.add(bar(mx, bar_y, mw, 12, 'bparty{i}.mp', 'bparty{i}.max_mp', MP_BAR, extra=mpg))
    atb = merge(pe, gate(hide='battle.mode', lo=1, hi=1))
    pg.add(label(ax, nb - 20, CAP, TEXT2, text='ATB', extra=atb))
    pg.add(bar(ax, bar_y, aw, 12, 'bparty{i}.atb', 'battle.atb_max', ATB_BAR, extra=atb))
    pg.add(label(INNER_R, py0 + 22, CAP, STATUS, bind='bparty{i}.status', w=112, min_scale=3, align='right',
                 extra=merge(pe, gate(hide='bparty{i}.status_n', lo=1))))

    # target selection on the party cards
    pg.add(ring(M, py0, CW, ph, GOLD, t=4, extra=merge(pr, gate(need='bparty{i}.cur'))))
    pg.add(hit('bc_pt_{i}', M, py0, CW, ph, 'bc_pt_{i}', extra=merge(pr, gate(need='bparty{i}.tap'))))

    # input panel
    qy = py0 + 3 * pstep + ph + 16                        # 520
    qh = 960 - qy                                         # 440
    pan = gate(need='bc.panel')
    pg.add(window(M, qy, CW, qh, extra=pan))
    pg.add(label(INNER_X, qy + 14, TITLE, WHITE, bind='bc.title', w=620, extra=pan))
    nx = INNER_R
    small_button(pg, 'bc_tab_right', nx - 128, qy + 8, 128, 44, 'Tab >', 'bc.tab.right', gate(need='bc.tabs'))
    small_button(pg, 'bc_tab_left', nx - 128 - 12 - 128, qy + 8, 128, 44, '< Tab', 'bc.tab.left', gate(need='bc.tabs'))
    small_button(pg, 'bc_next', nx - 128, qy + 8, 128, 44, 'Page >', 'bc_next', gate(need='bc.paged'))
    small_button(pg, 'bc_prev', nx - 128 - 12 - 128, qy + 8, 128, 44, '< Page', 'bc_prev', gate(need='bc.paged'))
    pg.add(solid(INNER_X, qy + 56, INNER_R - INNER_X, 2, RULE, extra=pan))

    # target selection: the panel slot says what to do (the targets are the rows above)
    tgt = gate(need='bc.target')
    pg.add(window(M, qy, CW, qh, extra=tgt))
    pg.add(label(W // 2, qy + qh // 2 - 48, TITLE, WHITE, text='Choose a target', align='center', extra=tgt))
    pg.add(label(W // 2, qy + qh // 2 + 8, BODY, TEXT2, text='Tap an enemy or a party member above', align='center',
                 extra=tgt))

    pg.add(label(W // 2, qy + 70 + 150, TITLE, TEXT2, text='Nothing here yet', align='center',
                 extra=gate(need='bc.empty')))
    content_y = qy + 70
    # commands
    cr_ = rep(6, dy=60)
    ce = merge(cr_, gate(need='cmd{i}.present'))
    pg.add(shape(INNER_X, content_y, INNER_R - INNER_X, 56, 6, CELL, extra=ce))
    pg.add(shape(INNER_X, content_y, INNER_R - INNER_X, 56, 6, DIM, extra=merge(cr_, gate(need='cmd{i}.off'))))
    pg.add(ring(INNER_X, content_y, INNER_R - INNER_X, 56, GOLD, t=3, r=6, extra=merge(cr_, gate(need='cmd{i}.cur'))))
    pg.add(label(INNER_X + 24, content_y + 13, TITLE, WHITE, bind='cmd{i}.name', w=1000, extra=ce))
    pg.add(hit('bc_cmd_{i}', INNER_X, content_y, INNER_R - INNER_X, 56, 'bc_cmd_{i}', extra=ce))
    # magic: 3 columns
    mw_ = (INNER_R - INNER_X - 2 * 24) // 3               # 360
    mr = rep(18, cols=3, dx=mw_ + 24, row_dy=58)
    me = merge(mr, gate(need='ent{i}.present'))
    pg.add(shape(INNER_X, content_y, mw_, 52, 6, CELL, extra=me))
    pg.add(shape(INNER_X, content_y, mw_, 52, 6, DIM, extra=merge(mr, gate(need='ent{i}.off'))))
    pg.add(ring(INNER_X, content_y, mw_, 52, GOLD, t=3, r=6, extra=merge(mr, gate(need='ent{i}.cur'))))
    pg.add(label(INNER_X + 20, content_y + 13, BODY, WHITE, bind='ent{i}.name', w=262, extra=me))
    pg.add(label(INNER_X + mw_ - 20, content_y + 16, CAP, MP_TEXT, bind='ent{i}.tag', align='right', extra=me))
    pg.add(hit('bc_ent_{i}', INNER_X, content_y, mw_, 52, 'bc_ent_{i}', extra=me))
    # items: 2 columns
    iw = (INNER_R - INNER_X - 24) // 2                   # 552
    ir = rep(14, cols=2, dx=iw + 24, row_dy=52)
    ie = merge(ir, gate(need='itm{i}.present'))
    pg.add(shape(INNER_X, content_y, iw, 46, 6, CELL, extra=ie))
    pg.add(shape(INNER_X, content_y, iw, 46, 6, DIM, extra=merge(ir, gate(need='itm{i}.off'))))
    pg.add(ring(INNER_X, content_y, iw, 46, GOLD, t=3, r=6, extra=merge(ir, gate(need='itm{i}.cur'))))
    pg.add(label(INNER_X + 20, content_y + 10, BODY, WHITE, bind='itm{i}.name', w=400, extra=ie))
    pg.add(label(INNER_X + iw - 20, content_y + 13, CAP, MP_TEXT, bind='itm{i}.tag', align='right', extra=ie))
    pg.add(hit('bc_itm_{i}', INNER_X, content_y, iw, 46, 'bc_itm_{i}', extra=ie))

    # bottom bar: Auto, Hide menu, Back / Settings
    by, bh = 976, 72
    aw_, hw_, rw = 404, 480, 260
    toggle(pg, 'b_auto', M, by, aw_, bh, 'Auto battle', 'Off', False, 'q.auto', gate(hide='ff6.auto_battle', hi=0))
    toggle(pg, 'b_auto_on', M, by, aw_, bh, 'Auto battle', 'On', True, 'q.auto', gate(hide='ff6.auto_battle', lo=1))
    hx_ = M + aw_ + G
    toggle(pg, 'b_hide_off', hx_, by, hw_, bh, 'Hide menu', 'Off', False, 'opt_hide',
           gate(hide='ff6.hide_state', lo=1, hi=1))
    toggle(pg, 'b_hide_on', hx_, by, hw_, bh, 'Hide menu', 'On', True, 'opt_hide', gate(hide='ff6.hide_state', lo=2))
    na = gate(hide='ff6.hide_state', hi=0)
    pg.add(glass(hx_, by, hw_, bh, extra=na, r=8, fill='#40000000', edge='#18FFFFFF'))
    pg.add(label(hx_ + P, by + (bh - 25) // 2, BODY, FAINT, text='Hide menu', extra=na))
    pg.add(label(hx_ + hw_ - P, by + (bh - 20) // 2, CAP, FAINT, text='Not available', align='right', extra=na))
    rx = RIGHT - rw
    small_button(pg, 'bc_back', rx, by, rw, bh, 'Back', 'bc_back', gate(need='bc.back'), color=WHITE)
    small_button(pg, 'b_records', rx, by, rw, bh, 'Settings', 'tab.4', gate(need='ff6.can_set'))
    return pg.json()


# ================================================================================================ output
def main():
    with open(os.path.join(HERE, 'manifest_base.json'), encoding='utf-8') as f:
        m = json.load(f)
    m['_about'] = m['_about'].replace('0.8.0', VERSION)
    m['background'] = THEMES[0]['bg']
    for k in range(len(THEMES)):
        m['actions']['theme.%d' % k] = {"kind": "flag", "flag": "ff6.theme", "value": k, "haptic": "light"}
    m['flags']['ff6.theme'] = 0
    m['flags']['ff6.tab'] = 1
    for key, text, action in TABS:
        n = TAB_PAYLOAD[key]
        m['actions']['tab.%d' % n] = {"kind": "flag", "flag": "ff6.tab", "value": n, "haptic": "click"}
        m['page_binds'].append({"point": "@flag:ff6.tab", "equals": n, "ready_bind": "ff6.ready",
                                "when_equal": {"page": {'party': 'status', 'map': 'map', 'lists': 'lists', 'records': 'records'}[key],
                                               "transition": "fade", "duration_ms": 150}})
    m['persist_flags'] = ['ff6.hide_menu', 'ff6.theme']
    m['pages'] = [page_waiting(), page_status(), page_battle(), page_lists(), page_records(), page_map()]
    for p in m['pages']:
        if not p['nav_order']:
            del p['nav_order']
    sys.path.insert(0, os.path.normpath(os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', 'wide_layout')))
    from add_wide_layout import apply_wide_layout
    m = apply_wide_layout('FinalFantasyVI', m)
    os.makedirs(OUT, exist_ok=True)
    path = os.path.join(OUT, 'manifest.json')
    with open(path, 'w', encoding='utf-8') as f:
        json.dump(m, f, indent=1)
        f.write('\n')
    print(path, os.path.getsize(path), 'bytes;', ', '.join('%s %d' % (p['id'], len(p['widgets'])) for p in m['pages']))


if __name__ == '__main__':
    main()
