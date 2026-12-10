#!/usr/bin/env python3
"""gen_manifest.py [<out dir>] - FANTASY LIFE i dual-screen companion 0.2.0, canvas 1240 x 1080.

Writes manifest.json into packages/FantasyLifeI/dualscreen/ (or <out dir>). Python 3 standard library only.

The look follows the approved mockup (build/fantasy-life-i/design/mockup/mockup-B.png): a dark blue-grey backdrop
with dark brown game panels, the game's own name plates, gauges, Life icons, portraits and map markers (all served
by the native module at runtime as module:fli:art:*; nothing of the game is shipped) and the game's own UI font
(module:fli:font/{p}).

Runtime facts this relies on (peanuts-native dm/peanuts/rt/mods, mod_manifest.cpp / mod_ui.cpp):
  * a label / value rect is [x, y, 0, 0]; y is the cap top, a glyph run is 5 * text_scale px tall (1:1 at 4),
    align is about x, text_center_h centres one line inside that height, outline + outline_px draw the ring;
  * image: fill "slice" + slice [l, t, r, b] (9-slice, corners 1:1 in source px, nearest sampling), tint multiplies;
  * bar: "image" (+ src_rect, fill, slice, tint) is the filled part, unloadable = flat `color`;
  * a button with pill: true and w == h is a disc, bg 0 + border t is a ring (Canvas::Pill) - the round map frame;
  * the map widget clips to its rect only (no circular clip), so the corners are painted over with stepped rects.
"""
import json
import math
import os
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
REPO = os.path.dirname(os.path.dirname(HERE))
OUT = sys.argv[1] if len(sys.argv) > 1 else os.path.join(REPO, 'packages', 'FantasyLifeI', 'dualscreen')
VERSION = '1.0.0'

W, H = 1240, 1080

# ---------------------------------------------------------------------------------------------- palette
CREAM, WHITE, CYAN, GREEN, RED, YELLOW, GREY = ('#FFFFF8E4', '#FFFFFFFF', '#FF5AE6FF', '#FF8CFF4B', '#FFFF878C',
                                                '#FFFFFF7D', '#FFA4A197')
BROWN = '#FF4A2F1A'          # text on cream plates
LV_BROWN = '#FF8A4B1F'
OUTLINE = '#FF2B1B10'        # dark outline on text that sits on the backdrop / gauges
PANEL_FLAT = '#FF574A44'     # the mockup's panel colour (also the corner fill round the map)
PANEL_TINT = '#FF574D4D'     # cream window art x this = PANEL_FLAT
TRACK_TINT = '#FF29211F'
TRACK_FLAT = '#FF2B2420'
BG_TOP, BG_BOT = (0x2C, 0x4A, 0x5C), (0x14, 0x22, 0x2C)
RING_OUT, RING_MID, RING_IN = '#FF5B3D26', '#FFFFF1D0', '#FF8A6A52'
FRAME_LINE, FRAME_LIGHT, FRAME_FILL, FRAME_CREAM = '#FF4A2F1A', '#FFFFF1D0', '#FF8A6A52', '#FFE9D9B8'

ART = 'module:fli:art:'
P_PANEL, P_TRACK, P_NAME = ART + 'panel', ART + 'gauge_track', ART + 'nameplate'
P_HP, P_SP, P_EXP = ART + 'gauge_hp', ART + 'gauge_sp', ART + 'gauge_exp'
P_PLAYER = ART + 'marker:player'

ART_OFF = {'hide_bind': 'fli.art_ok', 'keep_min': 0, 'keep_max': 0}   # flat fallbacks, shown only without art


# ---------------------------------------------------------------------------------------------- widget helpers
def party(dx=0, dy=0):
    """Fields that repeat a widget for party{i} (i = 0, 1) and gate it on the companion being present."""
    d = {'repeat': 3, 'need_bind': 'party{i}.present'}
    if dx:
        d['repeat_dx'] = dx
    if dy:
        d['repeat_dy'] = dy
    return d


def put(out, w, rep=None):
    if rep:
        w.update(rep)
    out.append(w)


def rect(x, y, w, h, bg, **kw):
    d = {'type': 'rect', 'rect': [int(x), int(y), int(w), int(h)], 'bg': bg, 'color': 0}
    d.update(kw)
    return d


def label(x, y, scale, color, align='left', text=None, bind_text=None, h=0, wrap=0, minscale=0, outline=0, **kw):
    d = {'type': 'label', 'rect': [int(x), int(y), 0, 0], 'text_scale': scale, 'color': color, 'align': align}
    if text is not None:
        d['text'] = text
    if bind_text:
        d['bind_text'] = bind_text
    if h:
        d['text_center_h'] = h
    if wrap:
        d.update(wrap_width=wrap, fit_text=True, text_min_scale=minscale or max(1, scale // 2), max_lines=1)
    if outline:
        d.update(outline=OUTLINE, outline_px=outline)
    d.update(kw)
    return d


def value(x, y, bind, scale, color, align='left', max_bind=None, prefix=None, h=0, outline=0, **kw):
    d = {'type': 'value', 'rect': [int(x), int(y), 0, 0], 'bind': bind, 'text_scale': scale, 'color': color,
         'align': align}
    if prefix:
        d['text'] = prefix
    if max_bind:
        d.update(max_bind=max_bind, max_sep=' / ')
    if h:
        d['text_center_h'] = h
    if outline:
        d.update(outline=OUTLINE, outline_px=outline)
    d.update(kw)
    return d


def image(x, y, w, h, src=None, src_bind=None, **kw):
    d = {'type': 'image', 'rect': [int(x), int(y), int(w), int(h)]}
    if src:
        d['src'] = src
    if src_bind:
        d['src_bind'] = src_bind
    d.update(kw)
    return d


def stepped(x, y, w, h, r, color):
    """A rounded rectangle from stepped rects (the runtime draws rectangles only)."""
    out = []
    rows = []
    for k in range(r):                      # inset of row k from the top (and bottom)
        dy = r - k - 0.5
        rows.append(int(round(r - math.sqrt(max(0.0, r * r - dy * dy)))))
    k = 0
    while k < r:
        j = k
        while j + 1 < r and rows[j + 1] == rows[k]:
            j += 1
        n = j - k + 1
        ins = rows[k]
        for top in (y + k, y + h - k - n):
            out.append(rect(x + ins, top, w - 2 * ins, n, color))
        k = j + 1
    out.append(rect(x, y + r, w, h - 2 * r, color))
    return out


# ---------------------------------------------------------------------------------------------- components
def backdrop(out):
    n = 18
    band = H // n
    for i in range(n):
        t = i / (n - 1)
        c = [round(BG_TOP[k] + (BG_BOT[k] - BG_TOP[k]) * t) for k in range(3)]
        out.append(rect(0, i * band, W, band if i < n - 1 else H - i * band, '#FF%02X%02X%02X' % tuple(c)))


def panel(out, x, y, w, h, rep=None):
    put(out, rect(x, y, w, h, PANEL_FLAT, **ART_OFF), rep)
    put(out, image(x, y, w, h, P_PANEL, fill='slice', slice=[44, 44, 44, 44], tint=PANEL_TINT), rep)


def plate(out, x, y, w, h, rep=None, flat=True):
    """Name plate: the art is 504 x 192 with a 9 px / 13 px transparent margin; the visible plate lands on x,y,w,h."""
    hh = round(h * 192 / 172)
    if flat:    # not with a gating rep: its hide_bind would replace the art-off gate and show square corners
        put(out, rect(x, y, w, h, '#FFFFF8E4', **ART_OFF), rep)
    put(out, image(x - 9, y - round(13 * hh / 192), w + 18, hh, P_NAME, fill='slice', slice=[34, 0, 34, 0]), rep)


def portrait_frame(out, x, y, s, rep=None):
    for ins, r, col in ((0, 16, FRAME_LINE), (1, 15, FRAME_LIGHT), (4, 12, FRAME_FILL), (5, 11, FRAME_CREAM)):
        for w in stepped(x + ins, y + ins, s - 2 * ins, s - 2 * ins, r, col):
            put(out, w, rep)


def gauge(out, x, y, w, h, tag, tag_color, kind, prefix, label_w=72, rep=None):
    """Label (HP / SP / EXP), game-art track, 3-sliced game-art fill, 'cur / max' on top; x,y,w,h is the visible row."""
    put(out, label(x, y, 4, tag_color, text=tag, h=h, outline=3), rep)
    bx, bw = x + label_w, w - label_w
    put(out, rect(bx, y, bw, h, TRACK_FLAT, **ART_OFF), rep)
    # the 48 x 20 gauge art shows 12 rows: stretch it so those rows cover h
    put(out, image(bx, y - round(h * 4 / 12), bw, round(h * 20 / 12), P_TRACK, fill='slice', slice=[10, 0, 10, 0],
                   tint=TRACK_TINT), rep)

    def bar(src, flat, bind, max_, tint=None, **gate):
        b = {'type': 'bar', 'rect': [bx + 4, y + 4, bw - 8, h - 8], 'bind': bind, 'color': flat, 'bg': 0, 'frame': 0,
             'image': src, 'src_rect': [0, 0.2, 1, 0.8], 'fill': 'slice', 'slice': [10, 0, 10, 0]}
        b['max_bind' if isinstance(max_, str) else 'max'] = max_
        if tint:
            b['tint'] = tint
        b.update(gate)
        return b

    def num(bind, max_bind, color, **gate):
        return value(bx + bw // 2, y, bind, 6, color, 'center', max_bind, h=h, outline=4, **gate)

    if kind == 'hp':    # green art; the orange art at half or less, tinted red at a quarter or less
        hp, mx, st = prefix + '.hp', prefix + '.hp_max', prefix + '.hp_state'
        for s, src, flat, tint, col in ((0, P_HP, GREEN, None, WHITE), (1, P_EXP, YELLOW, None, YELLOW),
                                        (2, P_EXP, RED, '#FFFF5C5C', RED)):
            gate = {'hide_bind': st, 'keep_min': s, 'keep_max': s}
            put(out, bar(src, flat, hp, mx, tint, **gate), rep)
            put(out, num(hp, mx, col, **gate), rep)
    elif kind == 'sp':
        put(out, bar(P_SP, CYAN, prefix + '.sp', prefix + '.sp_max'), rep)
        put(out, num(prefix + '.sp', prefix + '.sp_max', WHITE), rep)
    else:               # the bar is progress (exp_pct / 1000), the number is exp / exp_next
        put(out, bar(P_EXP, YELLOW, prefix + '.exp_pct', 1000), rep)
        put(out, num(prefix + '.exp', prefix + '.exp_next', WHITE), rep)


def card_gauges(out, x, y, w, gh, gap, label_w, prefix, rep=None):
    for k, (tag, col, kind) in enumerate((('HP', GREEN, 'hp'), ('SP', CYAN, 'sp'), ('EXP', YELLOW, 'exp'))):
        gauge(out, x, y + k * (gh + gap), w, gh, tag, col, kind, prefix, label_w, rep)


def identity(out, ix, iw, py, ph, icon_box, name_scale, life_art_bind, prefix, rep=None):
    """Name plate (name + Lv) and, when life_art_bind is set, the Life row (icon + name) below it."""
    plate(out, ix, py, iw, ph, rep)
    put(out, label(ix + 24, py, name_scale, BROWN, bind_text=prefix + '.name', h=ph, wrap=iw - 48 - 100, minscale=4), rep)
    put(out, value(ix + iw - 24, py, prefix + '.level', 4, LV_BROWN, 'right', prefix='Lv ', h=ph), rep)
    if not life_art_bind:      # companions have no Life in the game's data (NpcCharaStatusP has no life field)
        return
    ly = py + ph + 12
    isz = round(96 * icon_box / 70)       # the 96 px icon art shows ~70 px
    put(out, image(ix + icon_box // 2 - isz // 2 + 2, ly + icon_box // 2 - isz // 2, isz, isz, src_bind=life_art_bind), rep)
    put(out, label(ix + icon_box + 12, ly, 4, CREAM, bind_text=prefix + '.life', h=icon_box,
                   wrap=iw - icon_box - 12, minscale=2, outline=3), rep)


# ---------------------------------------------------------------------------------------------- waiting page
def waiting_page():
    w = []
    backdrop(w)
    panel(w, 80, 100, 1080, 880)
    # the logo's artwork fills about the middle 77 % of its square texture: an 860 px square puts it ~630 px wide with ~40 px to the panel top
    w.append(image(190, 40, 860, 860, ART + 'logo'))
    w.append(label(620, 250, 8, CREAM, 'center', text='FANTASY LIFE i', outline=4, **ART_OFF))
    w.append(label(620, 350, 4, CYAN, 'center', text='The Girl Who Steals Time', outline=3, **ART_OFF))
    w.append(rect(220, 810, 800, 3, RING_MID))
    for text, col, lo in (('Waiting for the game...', YELLOW, 0), ("Scanning the game's memory...", CYAN, 1),
                          ('Game data found. Load a save to begin.', GREEN, 2),
                          ("Could not find the game's data on this build.", RED, 3)):
        w.append(label(620, 850, 4, col, 'center', text=text, outline=3, hide_bind='fli.scan', keep_min=lo, keep_max=lo,
                       need_bind='!module_error'))
    w.append(label(620, 910, 4, RED, 'center', text='Companion module is not running.', outline=3,
                   hide_bind='module_ready', keep_min=0, keep_max=0, need_bind='!module_error'))
    # another game build: supports_build / create refuse it and the host publishes module_error and module_error_message
    w.append(label(620, 850, 4, YELLOW, 'center', text='Needs game 2.2.0', outline=3, need_bind='module_error'))
    w.append(label(620, 910, 3, CREAM, 'center', bind_text='module_error_message', wrap=960, minscale=2, outline=3,
                   need_bind='module_error'))
    # the error text, only when the scan failed
    w.append(label(120, 945, 2, GREY, bind_text='fli.err', wrap=960, minscale=1,
                   hide_bind='fli.scan', keep_min=3, keep_max=3))
    return w


# ---------------------------------------------------------------------------------------------- main page
CX, CY, CD = 324, 640, 528          # round minimap: centre and the side of the map widget's square
RING_R = 272                         # outer radius of the frame


def map_corners(out):
    """Paint the square map's corners (outside the circle) in the panel colour with stepped rects.
    A band may intrude into the ring (r 257..272), which is drawn on top, so bands can be coarse."""
    half = CD // 2
    limit = RING_R * RING_R - 257 * 257 - 400
    a = 0
    while a < half:
        b = a + 1
        while b + 1 <= half and (b + 1) ** 2 - a ** 2 <= limit:
            b += 1
        thr = min(half, int(math.floor(math.sqrt(RING_R ** 2 - b ** 2))))
        if thr < half:
            n = b - a
            for ytop in (CY + a, CY - b):
                out.append(rect(CX + thr, ytop, half - thr, n, PANEL_FLAT))
                out.append(rect(CX - half, ytop, half - thr, n, PANEL_FLAT))
        a = b


def ring(out, r_out, width, color):
    d = 2 * r_out
    out.append({'type': 'button', 'rect': [CX - r_out, CY - r_out, d, d], 'text': '', 'pill': True, 'bg': 0,
                'color': color, 'border': width})


def radar(out):
    """Fallback while the area has no map picture (interiors): a quiet backdrop with the game's own player arrow
    (turned to the heading) and party markers, in the round frame. The module's radar is player-centred, 10 world
    units per px, so the party markers sit where the companions stand."""
    show = {'hide_bind': 'fli.map.ok', 'keep_min': 0, 'keep_max': 0}
    guide, guide2 = '#1FFFF8E4', '#14FFF8E4'
    ox, oy = CX - 260, CY - 260        # radar (0,0) in widget space; the radar centre is (260, 260)
    out.append(rect(CX - CD // 2, CY - CD // 2, CD, CD, '#FF12262B', **show))
    for r, col in ((60, guide), (130, guide2), (200, guide2)):
        out.append({'type': 'button', 'rect': [CX - r, CY - r, 2 * r, 2 * r], 'text': '', 'pill': True, 'bg': 0,
                    'color': col, 'border': 2, **show})
    out.append(rect(CX - 1, CY - 255, 2, 510, guide2, **show))
    out.append(rect(CX - 255, CY - 1, 510, 2, guide2, **show))
    for i, mk in enumerate(('010200', '010000', '010400')):
        out.append(image(ox - 22, oy - 22, 44, 44, ART + 'marker:' + mk, x_bind='radar%d.x' % i,
                         y_bind='radar%d.y' % i, need_bind='radar%d.on' % i, **show))
    out.append(image(CX - 36, CY - 36, 72, 72, P_PLAYER, rotate_bind='map.yaw_deg', **show))
    out.append(label(CX, CY - 232, 4, YELLOW, 'center', text='N', outline=3, **show))


RIM_R = 264                          # the ring layer's radius: the middle of the frame ring


def rim_layer(out):
    """Quest and north marks pinned to the frame ring, drawn over it (the HUD minimap puts them on its rim). The module
    publishes fli.rim.<group><i>.x/y as offsets from the layer's top-left (the centre is RIM_R, RIM_R), already turned with
    the view; the sizes match the map's own icon classes."""
    for g, n, sz in (('ics', 4, 59), ('icn', 5, 74), ('icl', 2, 110), ('icx', 2, 150)):
        for i in range(n):
            p = 'fli.rim.%s%d.' % (g, i)
            out.append(image(CX - RIM_R - sz // 2, CY - RIM_R - sz // 2, sz, sz, src_bind=p + 'src', x_bind=p + 'x',
                             y_bind=p + 'y', need_bind=p + 'on', hide_bind='fli.map.want', keep_min=1, keep_max=1))


TAB_NAMES = ['Status', 'Map', 'Quests', 'Lives']
TAB_PAGES = ['main', 'map', 'quests', 'lives']
CARD_BG = '#FF3A2E29'                # rows sitting on a panel


def tab_bar(out):
    """Tab bar shared by every non-waiting page (panel strip y 984..1056); the active tab sits on a cream name plate.
    The tap sets the flag fli.tab (1..4); page_binds on that flag open the page (same scheme as the FFVI companion)."""
    panel(out, 24, 984, 1192, 72)
    for k, name in enumerate(TAB_NAMES):
        x = 40 + k * 296
        on = {'hide_bind': 'fli.tab_is%d' % (k + 1), 'keep_min': 1, 'keep_max': 1}
        off = {'hide_bind': 'fli.tab_is%d' % (k + 1), 'keep_min': 0, 'keep_max': 0}
        plate(out, x, 996, 272, 48, on, flat=False)
        out.append(label(x + 136, 996, 5, BROWN, 'center', text=name, h=48, **on))
        out.append(label(x + 136, 996, 5, CREAM, 'center', text=name, h=48, outline=3, **off))
        out.append({'type': 'button', 'id': 'tab_%d' % (k + 1), 'rect': [x, 996, 272, 48], 'text': '', 'bg': 0,
                    'border': 0, 'color': 0, 'on_tap': 'tab.%d' % (k + 1)})


def toggle(out, wid, x, y, w, h, text, live, action):
    """Dark row with a label and an On / Off switch; tapping toggles the flag behind `live` (a derived point)."""
    out.extend(stepped(x, y, w, h, 8, PANEL_FLAT))
    out.append(label(x + 16, y, 4, CREAM, text=text, h=h, outline=3))
    sw, sh = 64, 24
    sx, sy = x + w - 16 - sw, y + (h - sh) // 2
    off = {'hide_bind': live, 'keep_min': 0, 'keep_max': 0}
    on = {'hide_bind': live, 'keep_min': 1, 'keep_max': 1}
    for g, track, knob, kx, word, col in ((off, TRACK_FLAT, GREY, sx + 3, 'Off', GREY),
                                         (on, GREEN, CREAM, sx + sw - sh + 3, 'On', GREEN)):
        for r in stepped(sx, sy, sw, sh, 12, track):
            r.update(g)
            out.append(r)
        for r in stepped(kx, sy + 3, sh - 6, sh - 6, 9, knob):
            r.update(g)
            out.append(r)
        out.append(label(sx - 14, y, 4, col, 'right', text=word, h=h, outline=3, **g))
    out.append({'type': 'button', 'id': wid, 'rect': [x, y, w, h], 'text': '', 'bg': 0, 'border': 0, 'color': 0,
                'on_tap': action})


LY = 918                             # legend row


def main_page():
    w = []
    backdrop(w)

    # ---- player card (panel 24,24,1192x224; portrait 184; plate 360x72; gauges 48 high)
    panel(w, 24, 24, 1192, 224)
    portrait_frame(w, 48, 44, 184)
    w.append(image(53, 49, 174, 174, src_bind='player.life_art'))     # no portrait art for the player: big Life icon
    identity(w, 252, 360, 62, 72, 64, 6, 'player.life_art', 'player')
    card_gauges(w, 678, 52, 514, 48, 10, 72, 'player')

    # ---- map panel: area plate, round map, legend
    panel(w, 24, 272, 600, 696)
    plate(w, 154, 292, 340, 60)
    w.append(label(324, 292, 6, BROWN, 'center', bind_text='map.title', h=60, wrap=300, minscale=4))
    w.append(rect(CX - CD // 2, CY - CD // 2, CD, CD, '#FF0A1C1F'))
    w.append({
        'type': 'map', 'id': 'fli_map', 'rect': [CX - CD // 2, CY - CD // 2, CD, CD], 'area': 'fli_map',
        'area_label': False, 'pan_zoom': True, 'min_zoom': 0.5, 'max_zoom': 6, 'view_idle_ms': 4000,
        'need_bind': 'fli.map.want', 'bg': '#FF0A1C1F',
        'marker_x_bind': 'fli.map.px', 'marker_y_bind': 'fli.map.py', 'marker_rotate_bind': 'fli.map.yaw',
        'marker_src': P_PLAYER, 'marker_size': [64, 64],
        'view_rect_x0_bind': 'fli.map.vx0', 'view_rect_y0_bind': 'fli.map.vy0',
        'view_rect_x1_bind': 'fli.map.vx1', 'view_rect_y1_bind': 'fli.map.vy1', 'view_rect_pad': 0,
        'image_bind': 'fli.map.base', 'view_rotate_bind': 'fli.map.rot',
    })
    radar(w)
    map_corners(w)
    ring(w, RING_R, 15, RING_OUT)
    ring(w, 269, 9, RING_MID)
    ring(w, 266, 3, RING_IN)
    rim_layer(w)
    # legend: You + one entry per companion (the map marker picture the module publishes, and the name)
    w.append(image(48 + 5 + 22 - 27, LY + 24 - 27, 54, 54, P_PLAYER))
    w.append(label(104, LY, 4, CREAM, text='You', h=48, outline=3))
    rep = party(dx=140)
    put(w, image(176, LY + 6, 36, 36, src_bind='fli.legend.party{i}.src', src_rect=[0.3, 0.3, 0.7, 0.7]), rep)
    put(w, label(220, LY, 4, CREAM, bind_text='party{i}.name', h=48, wrap=98, minscale=2, outline=3), rep)

    # ---- compact party cards (568x196 at x 648, y 272 / 478 / 684; portrait 88; plate 424x46; HP + SP gauges 32 high)
    rep = party(dy=206)
    panel(w, 648, 272, 568, 196, rep)
    portrait_frame(w, 668, 286, 88, rep)
    put(w, image(673, 291, 78, 78, src_bind='party{i}.chr'), rep)
    identity(w, 772, 424, 286, 46, 40, 6, 'party{i}.life_art', 'party{i}', rep)
    gauge(w, 668, 392, 528, 32, 'HP', GREEN, 'hp', 'party{i}', 72, rep)
    gauge(w, 668, 428, 528, 32, 'SP', CYAN, 'sp', 'party{i}', 72, rep)
    w.append(label(932, 560, 4, CREAM, 'center', text='No companions with you right now.', outline=3,
                   hide_bind='party.count', keep_min=0, keep_max=0))

    # ---- what the top screen shows
    toggle(w, 'opt_hide_pc', 648, 888, 568, 36, 'Hide my card up top', 'fli.hide_pc_live', 'opt_hide_pc')
    toggle(w, 'opt_hide_party', 648, 932, 568, 36, 'Hide party up top', 'fli.hide_party_live', 'opt_hide_party')
    tab_bar(w)
    return w


def map_page():
    w = []
    backdrop(w)
    panel(w, 24, 24, 1192, 944)
    plate(w, 400, 40, 440, 56)
    w.append(label(620, 40, 6, BROWN, 'center', bind_text='map.title', h=56, wrap=400, minscale=4))
    mx, my, ms = 200, 112, 840
    w.append(rect(mx - 4, my - 4, ms + 8, ms + 8, FRAME_LINE))
    w.append(rect(mx, my, ms, ms, '#FF0A1C1F'))
    w.append(label(mx + ms // 2, my + ms // 2 - 10, 4, GREY, 'center', text='Map not available here', outline=3,
                   hide_bind='fli.wmap.ok', keep_min=0, keep_max=0))
    w.append({
        'type': 'map', 'id': 'fli_wmap', 'rect': [mx, my, ms, ms], 'area': 'fli_wmap',
        'area_label': False, 'pan_zoom': True, 'min_zoom': 0.5, 'max_zoom': 6, 'view_idle_ms': 4000,
        'need_bind': 'fli.wmap.want', 'bg': '#FF0A1C1F',
        'marker_x_bind': 'fli.wmap.px', 'marker_y_bind': 'fli.wmap.py', 'marker_rotate_bind': 'fli.wmap.yaw',
        'marker_src': P_PLAYER, 'marker_size': [52, 52],
        'view_rect_x0_bind': 'fli.wmap.vx0', 'view_rect_y0_bind': 'fli.wmap.vy0',
        'view_rect_x1_bind': 'fli.wmap.vx1', 'view_rect_y1_bind': 'fli.wmap.vy1', 'view_rect_pad': 0,
        'image_bind': 'fli.wmap.base',
    })
    tab_bar(w)
    return w


def quests_page():
    w = []
    backdrop(w)
    panel(w, 24, 24, 1192, 944)
    w.append(label(56, 48, 4, YELLOW, text='MAIN QUEST', outline=3))
    w.append(value(1184, 48, 'fli.quest.chapter', 4, CREAM, 'right', prefix='Chapter ', outline=3,
                   need_bind='fli.quest.chapter'))
    q = {'need_bind': 'fli.quest.present'}
    plate(w, 56, 84, 1128, 64, q)
    w.append(label(84, 84, 6, BROWN, bind_text='fli.quest.title', h=64, wrap=1072, minscale=4, **q))
    w.append(label(620, 102, 4, GREY, 'center', text='No main quest right now.', outline=3,
                   hide_bind='fli.quest.present', keep_min=0, keep_max=0))
    w.append(label(60, 168, 4, CREAM, bind_text='fli.quest.objective', outline=3, wrap_width=1100, max_lines=3, **q))
    w.append(rect(56, 276, 1128, 3, RING_IN))
    w.append(label(56, 296, 4, YELLOW, text='ACCEPTED REQUESTS', outline=3))
    w.append(value(1184, 296, 'fli.req.count', 4, YELLOW, 'right', outline=3))
    w.append(label(620, 520, 4, GREY, 'center', text='No requests accepted.', outline=3,
                   hide_bind='fli.req.count', keep_min=0, keep_max=0))
    rep = {'repeat': 8, 'repeat_dy': 76, 'need_bind': 'fli.req{i}.present'}
    for r in stepped(56, 336, 1128, 68, 8, CARD_BG):
        put(w, r, rep)
    put(w, label(76, 342, 5, CREAM, bind_text='fli.req{i}.name', h=30, wrap=700, minscale=3, outline=3), rep)
    put(w, label(76, 376, 4, GREY, bind_text='fli.req{i}.client', h=22, wrap=700, minscale=3), rep)
    put(w, label(1164, 336, 5, YELLOW, 'right', bind_text='fli.req{i}.progress', h=68, wrap=360, minscale=3,
                 outline=3), rep)
    tab_bar(w)
    return w


def lives_page():
    w = []
    backdrop(w)
    panel(w, 24, 24, 1192, 944)
    w.append(label(56, 44, 4, YELLOW, text='LIVES', outline=3))
    rep = {'repeat': 15, 'repeat_cols': 2, 'repeat_dx': 584, 'repeat_row_dy': 107, 'need_bind': 'fli.life{i}.present'}
    cur = {'hide_bind': 'fli.life{i}.current', 'keep_min': 1, 'keep_max': 1}
    rw, rh, x0, y0 = 572, 99, 48, 80
    for r in stepped(x0, y0, rw, rh, 10, CARD_BG):
        put(w, r, rep)
    for r in stepped(x0 - 3, y0 - 3, rw + 6, rh + 6, 12, CREAM):          # highlight ring on the current Life
        put(w, r, {**rep, **cur})
    for r in stepped(x0, y0, rw, rh, 10, '#FF6A5646'):
        put(w, r, {**rep, **cur})
    put(w, image(x0 + 8, y0 + 8, 84, 84, src_bind='fli.life{i}.icon'), rep)
    put(w, label(x0 + 104, y0 + 6, 5, CREAM, bind_text='fli.life{i}.name', h=32, wrap=340, minscale=3, outline=3), rep)
    put(w, value(x0 + rw - 16, y0 + 6, 'fli.life{i}.lv', 4, YELLOW, 'right', prefix='Lv ', h=32, outline=3), rep)
    put(w, label(x0 + 104, y0 + 40, 4, CYAN, bind_text='fli.life{i}.rank', h=22, wrap=440, minscale=3, outline=3), rep)
    bx, by, bw, bh = x0 + 104, y0 + 68, 440, 20
    put(w, rect(bx, by, bw, bh, TRACK_FLAT, **ART_OFF), rep)
    put(w, image(bx, by - round(bh * 4 / 12), bw, round(bh * 20 / 12), P_TRACK, fill='slice', slice=[10, 0, 10, 0],
                 tint=TRACK_TINT), rep)
    put(w, {'type': 'bar', 'rect': [bx + 3, by + 3, bw - 6, bh - 6], 'bind': 'fli.life{i}.prog',
            'max_bind': 'fli.life{i}.prog_max', 'color': YELLOW, 'bg': 0, 'frame': 0, 'image': P_EXP,
            'src_rect': [0, 0.2, 1, 0.8], 'fill': 'slice', 'slice': [10, 0, 10, 0]}, rep)
    put(w, value(bx + bw // 2, by, 'fli.life{i}.prog', 3, WHITE, 'center', 'fli.life{i}.prog_max', h=bh, outline=2), rep)
    tab_bar(w)
    return w


def tab_expr(n):
    # tab 1 also catches a stale persisted fli.tab outside 1..4 (the removed Party tab was 5)
    if n == 1:
        return '(@flag:fli.tab < 2 || @flag:fli.tab > 4)'
    return '@flag:fli.tab == %d' % n


def hp_state(n):
    return {'name': n + '.hp_state',
            'expr': ('(%s.hp_max > 0 && %s.hp * 4 <= %s.hp_max) ? 2 : '
                     '((%s.hp_max > 0 && %s.hp * 2 <= %s.hp_max) ? 1 : 0)') % ((n,) * 6)}


def build():
    return {
        'format': 1, 'title_id': '0100755017EE0000', 'name': 'FANTASY LIFE i dual screen', 'min_runtime': 25,
        'requires_module': True, 'module': {'abi': 1, 'build_ids': ['6E4502B822CB1204'], 'texture_readback': True},
        '_about': ('FANTASY LIFE i: The Girl Who Steals Time dual-screen companion %s: player card with '
                   'HP, SP and EXP, party cards with hide toggles, quest and life progress tabs, and a round minimap of the current area with you and your party '
                   '(a radar where the map is not known yet). Values, the UI font and the game art come from the native '
                   'module, read at runtime from your own game; its only writes are the two hide options. No game art, fonts or text are shipped.'
                   % VERSION),
        'font': 'file:font/fli_font.txt', 'font_atlas': 'module:fli:font/{p}', 'font_page_h': 1024,
        'canvas_w': W, 'canvas_h': H, 'background': '#FF14222C',
        'haptics': {'enabled': True, 'respect_system': True},
        'derived': [hp_state(n) for n in ('player', 'party0', 'party1', 'party2')] + [

            {'name': 'fli.heading', 'expr': 'floor((((map.yaw_deg % 360) + 360) % 360 + 22.5) / 45) % 8'},
            {'name': 'fli.rheading', 'expr': 'fli.map.ok > 0 ? -1 : fli.heading'},
            {'name': 'fli.hide_pc_live', 'expr': '@flag:fli.hide_pc != 0'},
            {'name': 'fli.hide_party_live', 'expr': '@flag:fli.hide_party != 0'},
        ] + [{'name': 'fli.tab_is%d' % n, 'expr': tab_expr(n)} for n in range(1, 5)] + [
            {'name': 'fli.ret_tab%d' % n, 'expr': 'fli.ready && ' + tab_expr(n)} for n in range(1, 5)],
        'flags': {'fli.tab': 1, 'fli.hide_pc': 0, 'fli.hide_party': 0},
        'persist_flags': ['fli.tab', 'fli.hide_pc', 'fli.hide_party'],
        'actions': dict([('tab.%d' % n, {'kind': 'flag', 'flag': 'fli.tab', 'value': n, 'haptic': 'click'})
                         for n in range(1, 5)] +
                        [('opt_hide_pc', {'kind': 'flag', 'flag': 'fli.hide_pc', 'haptic': 'light'}),
                         ('opt_hide_party', {'kind': 'flag', 'flag': 'fli.hide_party', 'haptic': 'light'})]),
        'pages': [
            {'id': 'waiting', 'title': 'Waiting', 'widgets': waiting_page()},
            {'id': 'main', 'title': 'Fantasy Life i', 'widgets': main_page()},
            {'id': 'map', 'title': 'Map', 'widgets': map_page()},
            {'id': 'quests', 'title': 'Quests', 'widgets': quests_page()},
            {'id': 'lives', 'title': 'Lives', 'widgets': lives_page()},
        ],
        # not ready -> waiting; ready -> the page of the remembered tab (fli.ret_tabN); a tap sets fli.tab, which
        # opens that page (ready_bind keeps the tab binds quiet on the waiting page)
        'page_binds': [{
            'point': 'fli.ready', 'equals': 1,
            'when_not_equal': {'page': 'waiting', 'transition': 'fade', 'duration_ms': 200},
        }] + [{'point': 'fli.ret_tab%d' % n, 'equals': 1,
               'when_equal': {'page': TAB_PAGES[n - 1], 'transition': 'fade', 'duration_ms': 200}}
              for n in range(1, 5)] + [{
            'point': '@flag:fli.tab', 'equals': n, 'ready_bind': 'fli.ready',
            'when_equal': {'page': TAB_PAGES[n - 1], 'transition': 'fade', 'duration_ms': 150}}
              for n in range(1, 5)],
        'map': {
            'style': {'background': '#FF0A1C1F'},
            'areas': {a: {
                'min': [0, 0], 'max': [1024, 1024], 'image': 'module:fli:ui:blank',
                # the HUD minimap's own icons by size class (the HUD draws 32 px x m_iconScale at a 114 px radius; the round map is 264 px)
                'dynamic_markers': [{'group': gp + g, 'count': n, 'x': '%s.%s{i}.x' % (pre, g), 'y': '%s.%s{i}.y' % (pre, g),
                                     'icon_src_bind': '%s.%s{i}.src' % (pre, g), 'size': int(round(sz))}
                                    for g, n, sz in (('ics', 24, 59 * k), ('icn', 24, 74 * k), ('icl', 8, 110 * k),
                                                     ('icx', 6, 150 * k))] + [
                                    {'group': gp + 'party', 'count': 3, 'x': pre + '.party{i}.x',
                                     'y': pre + '.party{i}.y', 'icon_src_bind': pre + '.party{i}.src', 'size': psz}],
            } for a, pre, k, psz, gp in (('fli_map', 'fli.map', 1, 52, ''), ('fli_wmap', 'fli.wmap', 0.8, 44, 'w'))},  # distinct group names per map
        },
    }


def main():
    os.makedirs(OUT, exist_ok=True)
    path = os.path.join(OUT, 'manifest.json')
    with open(path, 'w', encoding='utf-8', newline='\n') as f:
        json.dump(build(), f, indent=1)
        f.write('\n')
    print(path)


if __name__ == '__main__':
    main()
