#!/usr/bin/env python3
"""gen_manifest.py [<out dir>] [--package-json] [--hide-stage 0|1|2] [--log-only] [--hide-neutral Class,Class] - Minecraft Dungeons dual-screen companion.

Writes manifest.json (and, with --package-json, package.json) for packages/MinecraftDungeons/. Python 3 standard
library only.

What it draws: the game's own bottom HUD ("south dock") mirrored along the TOP of the second screen, element for element,
in the game's order, proportions, overlaps and z-order, at one uniform scale (11/13 page px per HUD pixel, so the 1452 px
wide HUD spans the 1240 px canvas): the base bar with its roll recess, the chest and map slots (D-pad badges), three
artifact slots (Y, X, B) with 20-step cooldowns and the greyed look of an unusable item, the heart (filled bottom-up in 20
steps), the soul bar, level and XP bar, the healing potion (L), roll (R), the arrow hexagon (ZR, count) and the emeralds.
Below it, subordinate: a hero panel in the game's frame art, then the Diagnostics page.

0.0.6: an OPTIONAL "Hide in-game dock" switch in the hero header (a persisted page flag, default off) for the module's dock hider
(native/modules/mcd_hide.h: the module's only writes to game memory, staged by `mcd_hide_stage`; since 0.0.17 the default is 2 = the working hide, and the switch
still starts OFF; --log-only builds the log-only variant (stage 0), --hide-stage 1 the root fields only). A Diagnostics block shows the hider's numbers. The ZR badge stays
unbound by decision (hold-to-aim: a tap fires a stray shot).

Art. NOTHING of the game is in this package. Every picture ("module:mcd:..." keys) and the UI font are read by the module
from the player's own game files at run time and served to the page already resized to the exact size the page draws it at
(native/modules/mcd_art.h lists the keys). Every element has a package-drawn fallback made of this file's own simple
rectangles in the same layout, shown while the game art is absent (hud.art is 0, or not known yet).

Runtime facts this relies on (the companion runtime's manifest reader):
  * a label / value rect is [x, y, 0, 0]; y is the cap top; a glyph run is 5 * text_scale px tall for the built-in font
    and for the module font (line_height = cap height), so both fonts take the same boxes;
  * image: src or src_bind (a text point whose value starts with "module:"), tint (white = the plain fast blit);
  * bar: fill_dir up / down, "image" (the filled part reveals it), tint also tints that picture;
  * y_bind moves a widget by value * y_scale (the cooldown divider); need_bind / hide_bind gate on integers.

Canvas: 1240 x 1080 only (the portrait canvas_alt of 0.0.4 is gone: the dock needs the width).
"""
import json
import os
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
OUT = sys.argv[1] if len(sys.argv) > 1 and not sys.argv[1].startswith('--') else os.path.join(os.path.dirname(os.path.dirname(HERE)), 'packages', 'MinecraftDungeons', 'dualscreen')
WITH_PACKAGE_JSON = '--package-json' in sys.argv
HIDE_STAGE = 2                         # the module's dock hider. 0.0.17: 2 (the root widget's two visibility fields and the plate byte) is the shipped default; the switch on the page decides and starts OFF.
                                       # 1: the two visibility fields only; 0 (--log-only): the log-only variant, writes nothing (for debugging)
if '--log-only' in sys.argv:
    HIDE_STAGE = 0
    del sys.argv[sys.argv.index('--log-only')]
MAP_PROBE = '--map-probe' in sys.argv  # 0.0.19: the map probe variant: reads and logs map data (native/modules/mcd_map.h), implies the log-only stage 0
if MAP_PROBE:
    HIDE_STAGE = 0
    del sys.argv[sys.argv.index('--map-probe')]
if '--hide-stage' in sys.argv:
    HIDE_STAGE = int(sys.argv[sys.argv.index('--hide-stage') + 1])
    if HIDE_STAGE not in (0, 1, 2):
        raise SystemExit('--hide-stage must be 0, 1 or 2')
    del sys.argv[sys.argv.index('--hide-stage'):sys.argv.index('--hide-stage') + 2]
LOADING_SCREEN = True                  # 0.0.44: the loading screen (an overlay on the HUD and MAP pages, native/modules/mcd_loadwatch.h). --no-loading-screen leaves the widgets out and writes "mcd_load_screen": 0
if '--no-loading-screen' in sys.argv:
    LOADING_SCREEN = False
    del sys.argv[sys.argv.index('--no-loading-screen')]
HIDE_NEUTRAL = []                      # widget classes the root's soundness rule ignores (a Blueprint helper seen in the stage 0 log)
if '--hide-neutral' in sys.argv:
    HIDE_NEUTRAL = [c for c in sys.argv[sys.argv.index('--hide-neutral') + 1].split(',') if c]
    if not all(c.replace('_', 'a').isalnum() for c in HIDE_NEUTRAL):
        raise SystemExit('--hide-neutral takes class names (letters, digits, underscore)')
    del sys.argv[sys.argv.index('--hide-neutral'):sys.argv.index('--hide-neutral') + 2]

VERSION = '0.0.55'
TITLE_ID = '01006C100EC08000'
BUILD16 = '13F573E3017996E4'          # first 8 bytes of build ID 13F573E3017996E41E3018A128EA6944 (the host knows 8)
MIN_RUNTIME = 25                       # kept at the 0.0.4 value (the dock needs runtime 16 images / bars, y_bind)

W, H = 1240, 1080                      # landscape canvas
PW, PH = 1080, 1620                    # canvas_alt (portrait)

# =====================================================================================================================
# TAP -> PAD BUTTON TABLE. The only place that says which pad button a tap presses (status CONFIRMED on the first device
# run: the game's own HUD labels Y, X, B for the artifacts and L for the potion; a tap on slot 2 pressed X).
# =====================================================================================================================
PAD_TABLE = [
    # id        tap target            pad button  status        evidence
    ('art1',   'Artifact slot 1',    'Y',        'CONFIRMED', 'the game HUD shows Y for artifact 1 (main-screen screenshots)'),
    ('art2',   'Artifact slot 2',    'X',        'CONFIRMED', 'the game HUD shows X for artifact 2; the tap on slot 2 pressed X in the game (device run)'),
    ('art3',   'Artifact slot 3',    'B',        'CONFIRMED', 'the game HUD shows B for artifact 3 (main-screen screenshots)'),
    ('potion', 'Healing potion',     'L',        'CONFIRMED', 'the game HUD shows L for the healing potion (main-screen screenshots)'),
    ('roll',   'Roll (R badge)',     'R',        'CONFIRMED', 'the game HUD shows R on the roll slot (screenshots); the tap itself is not yet tried on a device'),
    ('inventory', 'Chest slot (up-arrow badge)', 'DUp', 'CONFIRMED', 'the game HUD labels the chest slot with the D-pad up glyph (screenshots); the tap is not yet tried on a device (UNTRIED)'),
    ('map',    'Map slot (down-arrow badge)', 'DDown', 'CONFIRMED', 'the game HUD labels the map slot with the D-pad down glyph (screenshots); the tap is not yet tried on a device (UNTRIED)'),
]
NOT_BOUND = [('zr', 'Arrow hexagon (ZR)', 'ZR', 'UNBOUND BY DECISION',
              'ZR is hold-to-aim: a tap would only fire a stray shot, so the badge is drawn but is no tap target (a decision, not a gap)')]
PAD = {row[0]: row for row in PAD_TABLE}
PRESS_FRAMES = 6                       # ticks the virtual button is held (60 Hz ticks, about 100 ms)

# =====================================================================================================================
# Keys the module publishes (native/modules/01006C100EC08000.cpp, Publish()). type: t text, i i64, f f64, a address.
# =====================================================================================================================
MODULE_TODAY = {
    'mcd.state': 't', 'mcd.build_ok': 'i', 'mcd.sample_us': 'f', 'mcd.reads_ok': 'i', 'mcd.reads_bad': 'i',
    'mcd.torn': 'i', 'mcd.name_index_mismatch': 'i', 'mcd.cycles': 'i', 'mcd.index': 't', 'mcd.check': 't',
    'mcd.chain.ok': 'i', 'mcd.chain.failed_at': 't', 'mcd.chain.offsets': 't', 'mcd.pawn': 'a',
    'mcd.pawn.class': 't', 'mcd.disc.class': 't', 'mcd.disc.props': 't', 'mcd.disc.progress': 't',
    'mcd.load.show': 'i', 'mcd.load.dots': 'i', 'mcd.load.frame': 't', 'mcd.load.logo_on': 'i', 'mcd.load.logo_fb': 'i', 'mcd.load.logo_a': 'i',   # 0.0.44: the loading screen
}
CANDIDATES = ['health', 'max_health', 'level', 'xp', 'emeralds', 'arrows', 'souls', 'max_souls']
for _k in CANDIDATES:
    MODULE_TODAY['mcd.' + _k] = 'f|i'
    MODULE_TODAY['mcd.' + _k + '.src'] = 't'
    MODULE_TODAY['mcd.' + _k + '.unconfirmed'] = 'i'
for _n in ('art1', 'art2', 'art3'):
    MODULE_TODAY['mcd.%s.present' % _n] = 'i'
    MODULE_TODAY['mcd.%s.name' % _n] = 't'
    MODULE_TODAY['mcd.%s.cd' % _n] = 'i'
    MODULE_TODAY['mcd.%s.usable' % _n] = 'i'
    MODULE_TODAY['mcd.%s.active' % _n] = 'i'          # 0.0.32: the game's busy (active) frame
for _n in ('art1', 'art2', 'art3', 'potion'):          # 0.0.4: the item icon (key text, counter, "has an icon", diagnostic)
    MODULE_TODAY['mcd.%s.icon' % _n] = 't'
    MODULE_TODAY['mcd.%s.icon_g' % _n] = 't'          # 0.0.5: the same icon, greyed (key + ":g55")
    MODULE_TODAY['mcd.%s.icon_gen' % _n] = 'i'
    MODULE_TODAY['mcd.%s.icon_ok' % _n] = 'i'
    MODULE_TODAY['mcd.%s.icon.diag' % _n] = 't'
MODULE_TODAY.update({'mcd.arrows_n': 'i', 'mcd.arrow.sp': 'i', 'mcd.arrow.kind': 'i', 'mcd.arrow.icon': 'i',     # 0.0.50: a quiver's special arrows
                     'mcd.arrow.sp_s': 't', 'mcd.arrow.sp_m': 't', 'mcd.arrow.sp_l': 't'})
MODULE_TODAY.update({'mcd.potion.cd': 'i', 'mcd.potion.name': 't', 'mcd.xp_pm': 'i', 'mcd.hud.ok': 'i',
                     'mcd.check.diag': 't', 'mcd.state.diag': 't', 'mcd.chain.offsets.diag': 't', 'mcd.disc.props.diag': 't',
                     'mcd.art.index': 't', 'mcd.art.font': 't', 'mcd.art.ready': 'i', 'mcd.art.hud': 'i',
                     'mcd.art.served': 'i', 'mcd.art.failed': 'i', 'mcd.art.title': 'i', 'mcd.map.art_chest': 'i', 'mcd.map.art_door': 'i',
                     'mcd.map.art_objective': 'i', 'mcd.map.art_secrets': 'i'})
# 0.0.7: the art numbers and their ".diag" twins (the host logs only ".diag" texts, and only on a change), the sample timing, the hider's counts
MODULE_TODAY.update({'mcd.art.index.diag': 't', 'mcd.art.font.diag': 't', 'mcd.art.hud.diag': 't', 'mcd.art.served.diag': 't',
                     'mcd.art.index_ms': 'i', 'mcd.art.font_ms': 'i', 'mcd.art.paks_ok': 'i', 'mcd.art.paks_failed': 'i',
                     'mcd.art.entries': 'i', 'mcd.art.icons': 'i', 'mcd.sample.max_us': 'i', 'mcd.sample.max.diag': 't',
                     'mcd.hide.would': 'i', 'mcd.hide.live': 'i', 'mcd.hide.groups': 'i'})
# 0.0.8: the read timing (the host's share of a slow sample), the per-section budgets (max in the last 30 s window, own-time overruns, stalls), the heavy slot
# (sections due and not given it), the seeded hider (state text, steps, steps that ended on the budget, the background census)
MODULE_TODAY.update({'mcd.read.slow': 'i', 'mcd.read.slow_ms': 'i', 'mcd.read.max_us': 'i', 'mcd.heavy.deferred.core': 'i', 'mcd.heavy.deferred.hud': 'i',
                     'mcd.heavy.deferred.hide': 'i', 'mcd.sec.text': 't', 'mcd.hide.scan': 't', 'mcd.index.behind': 'i', 'mcd.index.done': 'i', 'mcd.hide.seed.steps': 'i', 'mcd.hide.seed.over': 'i',
                     'mcd.hide.census.live': 'i', 'mcd.hide.census.strays': 'i'})
# 0.0.9: the hider's waits, the HUD pass's visits / kept widget instances / late matches, the classes learned from live widgets
MODULE_TODAY.update({'mcd.hide.props_waits': 'i', 'mcd.hud.cands': 'i', 'mcd.hud.rematched': 'i', 'mcd.hud.visits': 'i', 'mcd.classes.learned': 'i'})
for _sec in ('index', 'chain', 'hud', 'slots', 'check', 'hscan', 'diag', 'disc', 'pub', 'htick'):
    for _f in ('max_us', 'over', 'stall'):
        MODULE_TODAY['mcd.sec.%s.%s' % (_sec, _f)] = 'i'
for _k, _t in (('state', 'i'), ('stage', 'i'), ('reason', 't'), ('diag', 't'), ('targets', 'i'), ('writes', 'i'), ('restores', 'i'),
               ('reasserts', 'i'), ('validation_failures', 'i'), ('root', 't')):
    MODULE_TODAY['mcd.hide.' + _k] = _t               # 0.0.6: the dock hider (mcd_hide.h; published by PutHide)
MODULE_TODAY.update({'mcd.map.img': 't', 'mcd.map.status': 't', 'mcd.map.counts': 't', 'mcd.map.world': 't', 'mcd.map.whole_fit': 't', 'mcd.map.info': 't', 'mcd.map.shown': 'i',
                     'mcd.map.chests': 't', 'mcd.map.secrets': 't', 'mcd.map.objective': 't', 'mcd.map.objective_m': 'i'})   # 0.0.29: the legend card and the objective   # 0.0.21: the map tab
MODULE_MUST_ADD = {}   # nothing waits on the module: every key the pages read is published by 0.0.4
HOST_KEYS = ['module_ready', 'module_error', 'module_error_message', 'build_match']

HUD_OK_EXPR = 'mcd.chain.ok != 0 ? 1 : 0'
DISCOVER = ['PlayerCharacter', 'HealthAttributeSet', 'ItemAttributeSet', 'PlayerExperienceComponent', 'WalletComponent',
            'EquipmentComponent', 'ItemStashComponent', 'ItemSlot', 'DungeonsHotbarSlotItemSlotLite']

# ---------------------------------------------------------------------------------------------------- palette (own)
BG = '#FF0B0C10'
PLATE = '#FF15161A'
PANEL = '#FF1B1D23'
SLOT = '#FF121317'
EDGE = '#FF55585F'
EDGE_DK = '#FF2A2C32'
TEXT = '#FFF4F1EA'
DIM = '#FFA3A6AE'
LABEL = '#FFD0D2D7'     # 0.0.32: small captions on the stone panels (DIM was too dark for 15 px text on a small screen)
SUB = '#FFE4E2DC'       # the subtitle lines, one step under TEXT
SHADOW = '#D0000000'
GOLD = '#FFF7C531'
GREEN = '#FF62E07A'
AMBER = '#FFF2A93B'
RED = '#FFD9332E'
RED_LOW = '#FFFF6A5C'
TRACK = '#FF0A0A0C'
XP_C = '#FF8E5BD9'
XP_TRACK = '#FF241B33'
XP_LIT = '#FFB78AF2'
SOUL_C = '#FF3FD0D6'
SOUL_TRACK = '#FF0F2528'
DIM_OVER = '#88000000'        # cooldown: the dimmed part of a slot
GREY_OVER = '#A00C0D10'       # the game greys the slot
TAB_ON = '#FF2B2D35'
TAB_OFF = '#FF16171B'
NONE = 0
WHITE = '#FFFFFFFF'

# ---------------------------------------------------------------------------------------------------- game art (module keys)
A = 'module:mcd:'
HB, HB2 = 'UI/Materials/HotBar/', 'UI/Materials/HotBar2/'
SHEET = 'UI/Materials/GamePad/_switch/SWITCH-256xGridCoreUIPw2'


def tex(path, w=None, h=None, mip=None):
    """A texture at its own size, at mip k, or box-resampled to w x h (native/modules/mcd_art.h)."""
    if w:
        return '%stex:%s:s%dx%d' % (A, path, w, h)
    return '%stex:%s%s' % (A, path, '' if mip is None else ':m%d' % mip)


def crop(path, x, y, w, h, ow=None, oh=None):
    k = '%scrop:%s:%d:%d:%d:%d' % (A, path, x, y, w, h)
    return k + (':%d:%d' % (ow, oh) if ow else '')


# Pad glyph cells of the Switch glyph sheet (1024 x 1024 DXT5, 1 mip): x, y, w, h of the artwork found by scanning alpha.
GLYPH = {'UP': (690, 17, 154, 154), 'DOWN': (16, 206, 152, 152), 'X': (16, 21, 154, 154), 'A': (185, 17, 154, 154), 'B': (353, 17, 154, 154), 'Y': (522, 17, 154, 154),
         'L': (16, 630, 210, 152), 'ZL': (236, 630, 209, 152), 'R': (457, 631, 210, 152), 'ZR': (677, 632, 209, 152)}


# =====================================================================================================================
# geometry: every widget has a landscape and a portrait rectangle
# =====================================================================================================================
class R:
    """A rectangle on both canvases: .l on 1240 x 1080, .p on the 1080 x 1620 canvas_alt."""

    def __init__(self, l, p=None):
        self.l = tuple(int(v) for v in l)
        self.p = self.l            # one landscape canvas only since 0.0.5


def both(l, p=None):
    return R(l)


def same(x, y, w, h):
    return R((x, y, w, h))


# the dock's origin (artifact slot 1's top left) on each canvas; the dock is 1020 px wide
OXL, OXP, OY = 110, 30, 56


def at(dx, dy, w, h):
    return R((OXL + dx, OY + dy, w, h), (OXP + dx, OY + dy, w, h))


def sub(parent, dx, dy, w=None, h=None, right=0):
    def f(box):
        x, y, pw, ph = box
        return (x + dx, y + dy, (pw - dx - right) if w is None else w, (ph - dy) if h is None else h)
    return R(f(parent.l), f(parent.p))


def gate(*pairs, **kw):
    d = {}
    for p in pairs:
        d.update(p)
    d.update(kw)
    return d


OK = {'need_bind': 'hud.ok'}
ART = {'need_bind': 'hud.art'}          # game art present
NOART = {'need_bind': 'hud.noart'}      # the package-drawn fallback
ARTOK = {'need_bind': 'hud.a'}          # game art present and a hero in the world
NOARTOK = {'need_bind': 'hud.n'}        # fallback and a hero in the world


def keep(bind, lo, hi=None):
    return {'hide_bind': bind, 'keep_min': lo, 'keep_max': lo if hi is None else hi}


def _emit(out, d, r, g=None):
    d = dict(d)
    d['rect'] = list(r.l)
    if r.p != r.l:
        d['rect_alt'] = list(r.p)
    if g:
        d.update(g)
    out.append(d)


def rect(out, r, bg, frame=NONE, px=2, g=None):
    d = {'type': 'rect', 'bg': bg, 'color': frame}
    if frame:
        d['frame'] = px
    _emit(out, d, r, g)


def image(out, r, src=None, src_bind=None, g=None, **kw):
    d = {'type': 'image', 'tint': WHITE}
    if src:
        d['src'] = src
    if src_bind:
        d['src_bind'] = src_bind
    d.update(kw)
    _emit(out, d, r, g)


def sliced(out, r, src, edge, g=None, **kw):
    image(out, r, src=src, g=g, fill='slice', slice=[edge, edge, edge, edge], **kw)


# 0.0.34: the page face is NotoSans-Bold (mixed case); every literal label that was written in capitals is set in sentence case here. These tokens are names of buttons or abbreviations.
KEEP_CAPS = {'US', 'HUD', 'MAP', 'XP', 'ZR', 'ZL', 'L', 'R', 'A', 'B', 'X', 'Y', 'S', 'OK', 'ID', 'UI', 'PC', 'NSO'}


def sc(text, first=True):
    """Sentence case for a literal written in capitals (text that already has lower case is left as it is). first=False: no capital at the start (a suffix)."""
    if not text or any(c.islower() for c in text):
        return text
    out, started = [], not first
    for tok in text.split(' '):
        core = tok.strip('.,:!?%/()')
        if core in KEEP_CAPS or not any(c.isalpha() for c in tok):
            out.append(tok)
            started = started or any(c.isalpha() for c in tok)
        else:
            t = tok.lower()
            if not started:
                t = t[:1].upper() + t[1:]
                started = True
            out.append(t)
    return ' '.join(out)


# 0.0.34 widths: the advances of NotoSans-Bold at its 40 px atlas (the module's own atlas listing, a text file with one row per glyph; set MCD_FONT_TXT to it); the runtime draws a
# glyph at 5 * text_scale / 40 of that, so a text of scale s is (sum of advances) * s / 8 px wide. Without the file only the cruder MinecraftTen check runs.
_FONT_TXT = os.environ.get('MCD_FONT_TXT', '')
_ADV = None
if _FONT_TXT and os.path.exists(_FONT_TXT):
    _rows = open(_FONT_TXT).read().splitlines()
    _ADV = [int(r.split()[6]) for r in _rows[1:]]


def text_w(text, scale):
    if _ADV is None:
        return 0
    return sum(_ADV[ord(c) - 32] if 32 <= ord(c) - 0 and ord(c) - 32 < len(_ADV) else 20 for c in text) * scale / 8.0


def _tpos(r, align, pad):
    def f(box):
        x, y, w, h = box
        if align == 'center':
            return (x + w // 2, y, 0, 0)
        if align == 'right':
            return (x + w - pad, y, 0, 0)
        return (x + pad, y, 0, 0)
    return R(f(r.l), f(r.p))


def _shift(r, dx, dy):
    return R((r.l[0] + dx, r.l[1] + dy, r.l[2], r.l[3]), (r.p[0] + dx, r.p[1] + dy, r.p[2], r.p[3]))


def label(out, r, scale, color, text=None, bind_text=None, align='left', pad=0, wrap=False, lines=1, shadow=False, g=None, gap=None):
    """A text label. r is a box: the text starts at its top (cap top), left / centre / right of it by `align`. wrap: wraps
    inside the box width. shadow: a dark copy two pixels down and right first (a drop shadow, cheaper than an outline)."""
    text = sc(text) if text is not None else None
    if shadow:
        label(out, _shift(r, 2 if scale >= 4 else 1, 2 if scale >= 4 else 1), scale, SHADOW, text, bind_text, align, pad, wrap, lines, False, g, gap)
    d = {'type': 'label', 'text_scale': scale, 'color': color, 'align': align}
    if text is not None:
        d['text'] = text
        if not wrap:      # the page face (NotoSans-Bold) and, when it is missing, MinecraftTen (4 * scale px per glyph): the text must fit its box on both canvases
            for box in (r.l, r.p):
                for wdt in (len(text) * 4 * scale, text_w(text, scale)):
                    if wdt > box[2] and align == 'left' and box[2] > 0:
                        if os.environ.get('GEN_WARN'):
                            print('FIT', repr(text), int(wdt), box[2])
                        else:
                            raise ValueError('text %r (%d px) does not fit its %d px box' % (text, wdt, box[2]))
    if bind_text:
        d['bind_text'] = bind_text
    if wrap:
        d['wrap_width'] = r.l[2] - 2 * pad
        if r.p[2] != r.l[2]:
            d['wrap_width_alt'] = r.p[2] - 2 * pad
        d['max_lines'] = lines
        if gap is not None:
            d['line_gap'] = gap      # px between two lines of a wrapped text (default 3 * scale)
    # runtime rule (mod_ui.cpp DrawLabel -> mod_ui_text.cpp Canvas::DrawTextBlock -> DrawTextAligned): the rect's x is the ANCHOR of every line, never the left edge of a
    # box: align center draws each line centred ON x, align right ends it AT x. A wrapped label therefore needs the anchor moved to the box's centre / right edge (0.0.29 left it at the
    # left edge: the names ran 100 px to the left of their slots on the device); wrap_width alone is the width lines break at.
    if wrap:
        def anchor(box):
            x, y, w, h = box
            return (x, y, w, h) if align == 'left' else (x + (w // 2 if align == 'center' else w - pad), y, 0, 0)
        _emit(out, d, R(anchor(r.l)), g)
    else:
        _emit(out, d, _tpos(r, align, pad), g)


def value(out, r, scale, color, bind, align='left', pad=0, prefix=None, suffix=None, max_bind=None, group=False, shadow=False, g=None):
    prefix, suffix = (sc(prefix) if prefix else prefix), (sc(suffix, first=False) if suffix else suffix)
    if shadow:
        value(out, _shift(r, 2 if scale >= 4 else 1, 2 if scale >= 4 else 1), scale, SHADOW, bind, align, pad, prefix, suffix, max_bind, group, False, g)
    d = {'type': 'value', 'bind': bind, 'text_scale': scale, 'color': color, 'align': align}
    if prefix:
        d['text'] = prefix
    if suffix:
        d['suffix'] = suffix
    if max_bind:
        d['max_bind'] = max_bind
        d['max_sep'] = '/'
    if group:
        d['group'] = True
    _emit(out, d, _tpos(r, align, pad), g)


def bar(out, r, bind, color, bg, max_bind=None, max_const=None, fill_dir=None, img=None, g=None, tint=None):
    d = {'type': 'bar', 'bind': bind, 'color': color, 'bg': bg, 'frame': 0}
    if max_bind:
        d['max_bind'] = max_bind
    else:
        d['max'] = max_const
    if fill_dir:
        d['fill_dir'] = fill_dir
    if img:
        d['image'] = img
    if tint:
        d['tint'] = tint
    _emit(out, d, r, g)


def tap(out, r, action, g=None):
    d = {'type': 'button', 'text': '', 'bg': 0, 'color': 0, 'border': 0, 'on_tap': action}
    _emit(out, d, r, g)


# ---------------------------------------------------------------------------------------------------- derived values
def derived():
    """Every value the pages read is a derived `hud.*` value (value / bar / hide_bind read integers only; a module may
    publish floats). A derived value whose input is not published is not published either, so a gate on it hides the
    widget and the `!name` dash shows: nothing stale. hud.ok hides everything when the pawn is lost."""
    d = [{'name': 'hud.ok', 'expr': HUD_OK_EXPR},
         # the game's art is in this install: published by the module once its index is built (0 or 1); until then, or with no
         # readable paks at all, it is not published and the package-drawn fallbacks show
         # (mcd.art.ready is published from the first sample; mcd.art.hud only once the index is built)
         {'name': 'hud.art', 'expr': 'mcd.art.ready == 1 ? (mcd.art.hud != 0 ? 1 : 0) : 0'},
         {'name': 'hud.noart', 'expr': 'mcd.art.ready == 1 ? (mcd.art.hud == 0 ? 1 : 0) : 1'},
         {'name': 'hud.a', 'expr': 'hud.ok != 0 ? (mcd.art.ready == 1 ? (mcd.art.hud != 0 ? 1 : 0) : 0) : 0'},
         {'name': 'hud.n', 'expr': 'hud.ok != 0 ? (mcd.art.ready == 1 ? (mcd.art.hud == 0 ? 1 : 0) : 1) : 0'}]

    def pr(name, src):
        d.append({'name': name, 'expr': '(hud.ok != 0 && %s > -1000000000) ? 1 : 0' % src})

    for k in CANDIDATES:
        d.append({'name': 'hud.' + k, 'expr': 'round(mcd.%s)' % k})
        pr('hud.%s.pr' % k, 'mcd.' + k)
    # 0.0.50: the arrow hexagon. sp = the game's counter is a quiver's special arrows (its number is hud.arrows); spi = and their picture is published;
    # nrm = the normal arrow pictures show (game art, hero, no special picture); n = the normal count, shown small while special arrows are the counter
    d.append({'name': 'hud.arrows.sp', 'expr': '(hud.ok != 0 && mcd.arrow.sp > 0) ? 1 : 0'})
    d.append({'name': 'hud.arrows.spi', 'expr': '(hud.a != 0 && mcd.arrow.sp > 0 && mcd.arrow.icon > 0) ? 1 : 0'})
    d.append({'name': 'hud.arrows.nrm', 'expr': '(hud.a != 0 && !(mcd.arrow.sp > 0 && mcd.arrow.icon > 0)) ? 1 : 0'})
    d.append({'name': 'hud.arrows.n', 'expr': 'round(mcd.arrows_n)'})
    d.append({'name': 'hud.arrows.n.pr', 'expr': '(hud.ok != 0 && mcd.arrow.sp > 0 && mcd.arrows_n > -1000000000) ? 1 : 0'})
    d.append({'name': 'hud.hp.full', 'expr': '(hud.ok != 0 && mcd.health > -1000000000 && mcd.max_health > 0) ? 1 : 0'})
    d.append({'name': 'hud.souls.full', 'expr': '(hud.ok != 0 && mcd.souls > -1000000000 && mcd.max_souls > 0) ? 1 : 0'})
    d.append({'name': 'hud.hp_state', 'expr': '(mcd.max_health > 0 && mcd.health * 3 <= mcd.max_health) ? 1 : 0'})
    # the heart's fill in 20 steps (5 percent each): a state step, not a sweep
    d.append({'name': 'hud.hp20', 'expr': 'mcd.max_health > 0 ? clamp(ceil(mcd.health * 20 / mcd.max_health), 0, 20) : 0'})
    d.append({'name': 'hud.xp50', 'expr': 'clamp(floor(mcd.xp_pm / 20), 0, 50)'})
    d.append({'name': 'hud.xp_pct', 'expr': 'clamp(floor(mcd.xp_pm / 20), 0, 50) * 2'})
    pr('hud.xp_pm.pr', 'mcd.xp_pm')
    # cooldowns: remaining permille -> 10 steps (ceil: 10 until it is 10 percent gone, 0 only when ready)
    # st: 0 unknown, 1 ready, 2 cooling, 3 greyed by the game (artifacts only)
    for n in ('art1', 'art2', 'art3', 'potion'):
        # elapsed part of the cooldown in 20 steps (5 percent each): remaining permille -> ceil(remaining / 50) steps left
        d.append({'name': 'hud.%s.el20' % n, 'expr': 'clamp(20 - ceil(mcd.%s.cd / 50), 0, 20)' % n})
        d.append({'name': 'hud.%s.rem20' % n, 'expr': 'clamp(ceil(mcd.%s.cd / 50), 0, 20)' % n})
        if n == 'potion':
            ex = 'hud.ok != 0 ? (mcd.potion.cd > -1000000000 ? (mcd.potion.cd > 0 ? 2 : 1) : 0) : 0'
        else:
            ex = ('hud.ok != 0 ? (mcd.%s.cd > -1000000000 ? (mcd.%s.cd > 0 ? 2 : (mcd.%s.usable == 0 ? 3 : 1)) : 0) : 0'
                  % (n, n, n))
        d.append({'name': 'hud.%s.st' % n, 'expr': ex})
    for n in ('art1', 'art2', 'art3'):
        d.append({'name': 'hud.%s.has' % n, 'expr': '(hud.ok != 0 && mcd.%s.present > 0) ? 1 : 0' % n})
        # 0.0.32: 1 while the game shows the busy (active) frame on the slot's widget (mcd.<n>.active, the widget's busy byte)
        d.append({'name': 'hud.%s.on' % n, 'expr': '(hud.ok != 0 && mcd.%s.active > 0) ? 1 : 0' % n})
        d.append({'name': 'hud.%s.empty' % n, 'expr': '(hud.ok != 0 && mcd.%s.present == 0) ? 1 : 0' % n})
        # the item's name is drawn as text only when there is no icon (no art, or this item has none)
        d.append({'name': 'hud.%s.nameshow' % n,
                  'expr': '(hud.ok != 0 && mcd.%s.present > 0) ? (mcd.art.ready != 1 ? 1 : (mcd.%s.icon_ok == 0 ? 1 : 0)) : 0' % (n, n)})
    d.append({'name': 'hud.dg.sample_us', 'expr': 'round(mcd.sample_us / 50) * 50'})
    for k in CANDIDATES:
        d.append({'name': 'hud.dg.' + k, 'expr': 'round(mcd.%s)' % k})
        d.append({'name': 'hud.dg.%s.pr' % k, 'expr': 'mcd.%s > -1000000000 ? 1 : 0' % k})
    d.append({'name': 'hud.touch', 'expr': '@flag:mcd.touch != 0 ? 1 : 0'})
    d.append({'name': 'hud.tap', 'expr': '(hud.ok != 0 && @flag:mcd.touch != 0) ? 1 : 0'})   # 0.0.45: TAP A SLOT needs a hero too (gate(OK, hud.touch) kept only the second need_bind: it drew over the state text with no hero)
    # the hide switch: on = the user's persisted flag; look = what the switch shows (1 off, 2 active, 3 unavailable, 4 killed,
    # 5 waiting: on, but a condition is not met, the reason says which, 6 log only: stage 0, the switch is on, the module logs what it
    # WOULD hide and writes nothing). mcd.hide.state: 0 off, 1 active, 2 unavailable, 3 killed, 4 log only (0.0.7).
    # Not published at all (a module without the hider) = no look, which the page draws as unavailable.
    d.append({'name': 'hud.hide.on', 'expr': '@flag:mcd.hide_dock != 0 ? 1 : 0'})
    # 0.0.24: the map's zoom level, the persisted flag mcd.map_zoom (0 whole level, 1 far, 2 normal, 3 close), clamped: the buttons and the label are gated on it
    d.append({'name': 'hud.map.zoom', 'expr': '@flag:mcd.map_zoom < 0 ? 0 : (@flag:mcd.map_zoom > 3 ? 3 : @flag:mcd.map_zoom)'})
    # 0.0.29: the pips of the zoom control (level + 1 lit of 4) and "the map has an objective" (the module publishes its distance in metres, -1 or nothing without one)
    d.append({'name': 'hud.map.pips', 'expr': 'hud.map.zoom + 1'})
    d.append({'name': 'hud.map.obj', 'expr': 'mcd.map.objective_m > -1 ? 1 : 0'})
    # 0.0.34: the page titles are module images in MinecraftTen; without the face in the player's files the plain labels show instead
    d.append({'name': 'hud.title', 'expr': 'mcd.art.title == 1 ? 1 : 0'})
    # 0.0.35: the legend's chest and door icons, only when the module found the game's picture (else the drawn shape: an earlier build showed no door at all)
    d.append({'name': 'hud.pin.chest', 'expr': 'mcd.map.art_chest == 1 ? 1 : 0'})
    d.append({'name': 'hud.pin.door', 'expr': 'mcd.map.art_door == 1 ? 1 : 0'})
    d.append({'name': 'hud.pin.obj', 'expr': 'mcd.map.art_objective == 1 ? 1 : 0'})        # 0.0.38
    d.append({'name': 'hud.pin.secrets', 'expr': 'mcd.map.art_secrets == 1 ? 1 : 0'})
    d.append({'name': 'hud.hide.look',
              'expr': 'mcd.hide.state == 2 ? 3 : (mcd.hide.state == 3 ? 4 : (hud.hide.on == 0 ? 1 : (mcd.hide.state == 4 ? 6 : (mcd.hide.state == 1 ? 2 : 5))))'})
    return d


# =====================================================================================================================
# 0.0.29: the restyle. Style A "dungeon stone" with the health card of style C. Every position below is a page pixel
# of the 1240 x 1080 canvas (the mockup's numbers). Nothing of the game is in the package: the frames (square_frame,
# bigslotframe), the heart, the glyph badges, the emerald, the item icons and the font are served by the module from the player's files
# (native/modules/mcd_art.h); each has a plain package-drawn fallback made of rectangles (hud.art / hud.noart).
# =====================================================================================================================
VEIL = '#40FFFFFF'                  # the cooldown veil: white at 25 percent over the dark slot
HEART_TINT = '#FFC7FFFF'            # the game draws the heart's red with a material: a flatter, darker red than the texture
GREY_PERCENT = 55                   # the game greys a cooling / unusable item to this brightness
COOL_STEPS = 20                     # the cooldown in 20 steps (5 percent each)
ICON_PX = 150                       # the item icon, served at exactly the size it is drawn (mcd_icon_px)
SLOT_PX = 216
CAP_DY = 250                        # the slot captions' top below the slot's top
NAME_C = '#FFEDEAE2'
ACTIVE_C = '#FFFFE84B'              # the game's busy-frame yellow (linear 1.0, 0.796, 0.071)
STONE = '#FF4A4D55'                 # the outer frame's line
GOLD_TINT = '#FFFFC24A'             # multiplies the game's grey frame: a gold frame (the active tab, the zoom buttons)
DIM_TINT = '#FF8A8D96'
HEART_RED = '#FFEF4444'             # the health card's lit segments (style C)
HEART_OFF = '#FF2A1B20'
FB = 984                    # 0.0.32: the outer frame's bottom line (was 960: the bigger text needs the height)
TAB_Y, TAB_H = 1004, 64
TAB_XS = (56, 432, 808)
TAB_W = 360
MAP_FX, MAP_FY, MAP_FW, MAP_FH = 24, 104, 1192, 812      # the map's frame (square_frame, 24 px edges) around the picture
MAP_X, MAP_Y, MAP_W, MAP_H = 48, 128, 1144, 764          # the picture: native/modules/mcd_mapview.h kImgW x kImgH, drawn 1:1


def panel(out, x, y, w, h, edge=24, tint=None, g=None):
    """The game's thin grey frame (square_frame, a 9-slice with its own dark gradient centre), or a plain panel without the art."""
    r = same(x, y, w, h)
    rect(out, r, PANEL, EDGE, 2, gate(NOART, g or {}))
    sliced(out, r, tex(HB + 'square_frame'), edge, g=gate(ART, g or {}), **({'tint': tint} if tint else {}))
    return r


def outer_frame(out):
    """The page's outer frame: 3 px lines with notched corners and a small square at each (A_hud.html), 18 plain rects."""
    c = STONE
    for x, y, w, h in ((60, 26, 1120, 3), (60, FB, 1120, 3), (24, 62, 3, FB - 100), (1213, 62, 3, FB - 100)):
        rect(out, same(x, y, w, h), c)
    for cx, top, sx, sy in ((24, 26, 36, 38), (1180, 26, 1186, 38), (24, FB - 33, 36, FB - 27), (1180, FB - 33, 1186, FB - 27)):
        rect(out, same(cx, top, 36, 3), c)
        rect(out, same(cx if cx == 24 else cx + 33, top, 3, 36), c)
        rect(out, same(sx, sy, 18, 18), 0, c, 3)


# 0.0.35: a round expand button that is NOT the page's (not in the runtime source) covered the top left corner of the second screen, 0..128 px each way, on every tab (seen on the device). A later run did not show it:
# the second-screen windows then belonged to com.odin.dualscreen.assistant and no Command Panel was running, so the button comes from an overlay that is there in some runs only (0.0.36: the earlier guess,
# the Command Panel, is not shown by that run). The titles keep the indent in every run: with the button absent the corner is empty and the title sits 80 px right of the content column at x 64, with it present
# nothing is covered. Nothing there is tappable.
TITLE_X = 144
TITLE_IDS = {'MINECRAFT DUNGEONS': (0, 600, 48), 'MAP': (1, 140, 48), 'DIAGNOSTICS': (2, 280, 38), 'LOADING': (3, 320, 72)}     # module:mcd:title:<id> and its canvas (native/modules/mcd_art.cpp kTitleSpecs)


def title_image(out, text, x, y, color, fallback_scale):
    """0.0.34: a title in MinecraftTen as a module image (white, coverage in alpha), tinted gold with a shadow; its capitals start 4 px below the image's top, so y is the cap top.
    Without MinecraftTen in the player's files (hud.title is 0) a plain label of the page face takes its place."""
    tid, w, h = TITLE_IDS[text]
    key = 'module:mcd:title:%d' % tid
    ok, no = {'need_bind': 'hud.title'}, {'need_bind': '!hud.title'}
    image(out, same(x + 2, y - 4 + 2, w, h), src=key, tint=SHADOW, g=ok)
    image(out, same(x, y - 4, w, h), src=key, tint=color, g=ok)
    label(out, same(x, y, 840, 40), fallback_scale, color, text=text, shadow=True, g=no)


def title(out, text=None, bind=None, color=None):
    title_image(out, text, TITLE_X, 40, color or GOLD, 8)


def glyph_px(out, name, x, y, hh, g=None, fallback_w=None):
    """A pad button badge (the glyph sheet's cell) hh px tall, top left (x, y); the plain badge (a dark box and the letter) without the art."""
    gx, gy, gw, gh = GLYPH[name]
    w = int(round(hh * gw / float(gh)))
    ga, gn = (ARTOK, NOARTOK) if g is ARTOK else (ART, NOART)       # a gate is one need_bind: with a hero in the world it is hud.a / hud.n
    image(out, same(x, y, w, hh), src=crop(SHEET, gx, gy, gw, gh, w, hh), g=ga)
    rect(out, same(x, y, w, hh), TRACK, EDGE, 2, gn)
    label(out, same(x, y + (hh - 20) // 2, w, 20), 4, TEXT, text=name, align='center', g=gn)
    return w


def pic(out, path, x, y, w, h, cr=None, grey=False, g=None):
    src = crop(path, cr[0], cr[1], cr[2], cr[3], w, h) if cr else tex(path, w, h)
    if grey:
        src += ':g%d' % GREY_PERCENT
    image(out, same(x, y, w, h), src=src, g=g)


def cooling_px(out, key, x, y, size):
    """The cooldown as a fraction only (no seconds): the game's light veil over the REMAINING part of the slot, from a divider line that
    starts at the top and drops one step of 20 at a time. The icon is greyed while it cools (the caller)."""
    ix, iy, iw = x + 16, y + 16, size - 32
    st, el = 'hud.%s.st' % key, 'hud.%s.el20' % key
    bar(out, same(ix, iy, iw, iw), 'hud.%s.rem20' % key, VEIL, 0, max_const=COOL_STEPS, fill_dir='up', g=gate(OK, keep(st, 2)))
    step = iw / float(COOL_STEPS)
    dv = same(ix, iy - 1, iw, 5)
    image(out, dv, src=tex(HB2 + 'SlotBig/cooldown_divider', dv.l[2], dv.l[3]), g=gate(ARTOK, keep(st, 2), {'y_bind': el, 'y_scale': step}))
    rect(out, dv, TEXT, g=gate(NOARTOK, keep(st, 2), {'y_bind': el, 'y_scale': step}))


def slot_body(out, key, x, y, name_text=None, name_bind=None, name_gate=None):
    r = same(x, y, SLOT_PX, SLOT_PX)
    rect(out, same(x, y + 8, SLOT_PX, SLOT_PX), '#66000000', g=ART)       # the mockup's soft shadow, as a hard one
    rect(out, r, '#FF151517', g=ART)
    rect(out, r, SLOT, EDGE, 2, NOART)
    sliced(out, r, tex(HB2 + 'SlotBig/bigslotframe'), 16, g=ART)
    # 0.0.32: the caption is scale 5 (was 3), centred on the slot (x + 108: it now starts below the pad badge, which ends at y + 244), two lines of up to 232 px (a slot is 216, the
    # gap to the next 24), line gap 6 px; the runtime anchors every line at the rect's x (mod_ui.cpp DrawLabel)
    label(out, same(x + SLOT_PX // 2 - 116, y + CAP_DY, 232, 20), 4, NAME_C, text=name_text, bind_text=name_bind, align='center', wrap=name_bind is not None,
          lines=2, shadow=True, g=name_gate, gap=10)
    return r


def artifact_slot(out, key, x, y):
    r = slot_body(out, key, x, y, name_bind='mcd.%s.name' % key, name_gate={'need_bind': 'hud.%s.has' % key})
    label(out, same(x + SLOT_PX // 2 - 116, y + CAP_DY, 232, 20), 4, DIM, text='EMPTY', align='center', shadow=True, g={'need_bind': 'hud.%s.empty' % key})
    st = 'hud.%s.st' % key
    has = {'need_bind': 'hud.%s.has' % key}
    ic = same(x + (SLOT_PX - ICON_PX) // 2, y + (SLOT_PX - ICON_PX) // 2, ICON_PX, ICON_PX)
    image(out, ic, src_bind='mcd.%s.icon' % key, g=gate(has, OK, keep(st, 0, 1)))
    image(out, ic, src_bind='mcd.%s.icon_g' % key, g=gate(has, OK, keep(st, 2, 3)))
    rect(out, same(x + 90, y + 104, 36, 6), EDGE_DK, g={'need_bind': 'hud.%s.empty' % key})
    rect(out, same(x + 105, y + 89, 6, 36), EDGE_DK, g={'need_bind': 'hud.%s.empty' % key})
    cooling_px(out, key, x, y, SLOT_PX)
    # 0.0.32: the game's yellow border while the item is active: the widget's BusyFrameLite is a DungeonsImage with the 4 x 4 texture border_square_hollow (a flat hollow
    # square, margins of 0.3 texel) tinted (1.0, 0.796, 0.071) in linear light = #FFE84B; there is no artwork to read from the player's files, so the page draws the same flat
    # frame itself (4 px, on the slot's edge, above the cooldown veil, below the pad badge)
    rect(out, r, 0, ACTIVE_C, 4, {'need_bind': 'hud.%s.on' % key})
    glyph_px(out, PAD[key][2], x + 156, y + 186 - 0, 56, g=ARTOK)
    tap(out, r, 'press.' + key, OK)


def potion_slot(out, x, y):
    r = slot_body(out, 'potion', x, y, name_text='POTION')
    st = 'hud.potion.st'
    pot = HB + 'potion_empty'
    o = (SLOT_PX - 133) // 2
    pic(out, pot, x + o, y + o, 133, 133, g=gate(ARTOK, keep(st, 0, 1)))
    pic(out, pot, x + o, y + o, 133, 133, grey=True, g=gate(ARTOK, keep(st, 2, 3)))
    rect(out, same(x + 84, y + 70, 48, 76), EDGE_DK, EDGE, 2, NOARTOK)
    cooling_px(out, 'potion', x, y, SLOT_PX)
    glyph_px(out, 'L', x + 156, y + 186, 56, g=ARTOK)
    tap(out, r, 'press.potion', OK)


def arrows_hex(out):
    """The arrow hexagon (ZR): the game's hexagon, five arrows, the count at its top right and the ZR badge. Not a tap target (hold to aim)."""
    pic(out, HB2 + 'SlotArrow/arrow_slot', 1016, 134, 164, 188, g=ARTOK)
    rect(out, same(1030, 150, 138, 150), SLOT, EDGE, 2, NOARTOK)
    for ax, ay, aw, ah in ((1034, 231, 14, 30), (1048, 231, 23, 48), (1061, 215, 32, 68), (1088, 231, 23, 48), (1110, 231, 14, 30)):
        pic(out, HB + 'arrow', ax, ay, aw, ah, cr=(0, 0, 80, 165), g={'need_bind': 'hud.arrows.nrm'})
    # 0.0.50: while a quiver's special arrows are loaded the five arrows are theirs (pictures from the player's own files, published by the module; a kind with no readable picture keeps the normal arrows)
    for (ax, ay, aw, ah), sk in zip(((1034, 231, 14, 30), (1048, 231, 23, 48), (1061, 215, 32, 68), (1088, 231, 23, 48), (1110, 231, 14, 30)), ('s', 'm', 'l', 'm', 's')):
        image(out, same(ax, ay, aw, ah), src_bind='mcd.arrow.sp_' + sk, g={'need_bind': 'hud.arrows.spi'})
    value(out, same(1036, 290, 72, 16), 3, DIM, 'hud.arrows.n', 'left', shadow=True, g={'need_bind': 'hud.arrows.n.pr'})
    value(out, same(1030, 142, 142, 20), 4, TEXT, 'hud.arrows', 'right', shadow=True, g={'need_bind': 'hud.arrows.pr'})
    label(out, same(1030, 142, 142, 20), 4, DIM, text='-', align='right', shadow=True, g=gate({'need_bind': '!hud.arrows.pr'}, keep('hud.ok', 1)))
    glyph_px(out, 'ZR', 1124, 292, 34, g=ARTOK)
    label(out, same(998, 148 + CAP_DY, 200, 20), 4, NAME_C, text='ARROWS', align='center', shadow=True)


def emerald_block(out):
    panel(out, 936, 40, 240, 84, edge=22)
    pic(out, HB2 + 'Emeralds/icon_emerald', 956, 52, 40, 54, g=ARTOK)
    rect(out, same(960, 58, 30, 42), GREEN, EDGE_DK, 2, NOARTOK)
    value(out, same(1010, 72, 152, 20), 4, TEXT, 'hud.emeralds', 'right', group=True, shadow=True, g={'need_bind': 'hud.emeralds.pr'})
    label(out, same(1010, 72, 152, 20), 4, DIM, text='-', align='right', shadow=True, g=gate({'need_bind': '!hud.emeralds.pr'}, keep('hud.ok', 1)))


HC_Y, HC_H = 470, 186          # the health card


def health_card(out):
    """Style C's health card in style A's frame: the heart, HEALTH, the current value (the largest text on the page), the maximum at the right,
    and 20 segments (one per 5 percent). The heart fills from the bottom in the same 20 steps."""
    panel(out, 64, HC_Y, 1112, HC_H)
    k = 0.42                                    # the heart texture (310 x 270) at 0.42
    hx, hy = 88, HC_Y + 24
    pic(out, HB2 + 'Heart/heart_shadow', hx, hy + 13, 130, 93, cr=(0, 0, 310, 221), g=ARTOK)
    pic(out, HB2 + 'Heart/heart_main', hx, hy, 130, 113, cr=(0, 0, 310, 270), g=ARTOK)
    fr = same(hx + 12, hy + 18, 108, 85)
    bar(out, fr, 'hud.hp20', RED, 0, max_const=20, fill_dir='up', img=tex(HB2 + 'Heart/filled_heart', fr.l[2], fr.l[3]), g=ARTOK, tint=HEART_TINT)
    rect(out, same(hx + 10, hy + 6, 110, 96), TRACK, EDGE, 3, NOARTOK)
    bar(out, same(hx + 14, hy + 10, 102, 88), 'hud.hp20', RED, 0, max_const=20, fill_dir='up', g=NOARTOK)
    label(out, same(250, HC_Y + 18, 240, 20), 4, LABEL, text='HEALTH', shadow=True)
    pr = {'need_bind': 'hud.health.pr'}
    value(out, same(250, HC_Y + 52, 640, 40), 8, TEXT, 'hud.health', shadow=True, g=pr)
    label(out, same(250, HC_Y + 52, 160, 40), 8, DIM, text='-', shadow=True, g=gate({'need_bind': '!hud.health.pr'}, keep('hud.ok', 1)))
    value(out, same(700, HC_Y + 72, 428, 20), 4, LABEL, 'hud.max_health', 'right', pad=0, prefix='/ ', g={'need_bind': 'hud.hp.full'})
    sx0, sw, gap = 88, 1064, 6
    seg = (sw - 19 * gap) / 20.0
    for i in range(20):
        x0 = int(round(sx0 + i * (seg + gap)))
        x1 = int(round(sx0 + i * (seg + gap) + seg))
        rect(out, same(x0, HC_Y + 134, x1 - x0, 32), HEART_OFF)
        rect(out, same(x0, HC_Y + 134, x1 - x0, 32), HEART_RED, g=gate(OK, keep('hud.hp20', i + 1, 20)))


def stat_panels(out):
    y, h = 668, 146
    # level and XP
    panel(out, 64, y, 560, h)
    pr = {'need_bind': 'hud.level.pr'}
    label(out, same(96, y + 16, 200, 20), 4, LABEL, text='LEVEL', shadow=True)
    value(out, same(96, y + 46, 200, 40), 8, TEXT, 'hud.level', shadow=True, g=pr)
    label(out, same(96, y + 46, 200, 40), 8, DIM, text='-', shadow=True, g=gate({'need_bind': '!hud.level.pr'}, keep('hud.ok', 1)))
    value(out, same(300, y + 16, 292, 20), 4, LABEL, 'hud.xp', 'right', suffix=' XP', group=True, shadow=True, g={'need_bind': 'hud.xp.pr'})
    value(out, same(300, y + 66, 292, 20), 4, XP_LIT, 'hud.xp_pct', 'right', suffix='% TO NEXT LEVEL', shadow=True, g={'need_bind': 'hud.xp_pm.pr'})
    tr = same(96, y + 100, 496, 24)
    rect(out, tr, XP_TRACK, '#FF3A2D52', 2)
    bar(out, same(98, y + 102, 492, 20), 'hud.xp50', XP_C, 0, max_const=50, g={'need_bind': 'hud.xp_pm.pr'})
    # souls
    panel(out, 648, y, 528, h)
    pic(out, HB2 + 'icon_souls', 680, y + 16, 19, 26, g=ARTOK)
    rect(out, same(682, y + 18, 12, 22), SOUL_C, g=NOARTOK)
    label(out, same(710, y + 16, 200, 20), 4, LABEL, text='SOULS', shadow=True)
    full = {'need_bind': 'hud.souls.full'}
    value(out, same(680, y + 46, 464, 40), 8, TEXT, 'hud.souls', max_bind='hud.max_souls', shadow=True, g=full)
    value(out, same(680, y + 46, 464, 40), 8, TEXT, 'hud.souls', shadow=True, g=gate({'need_bind': 'hud.souls.pr'}, keep('hud.souls.full', 0)))
    label(out, same(680, y + 46, 100, 40), 8, DIM, text='-', shadow=True, g=gate({'need_bind': '!hud.souls.pr'}, keep('hud.ok', 1)))
    rect(out, same(680, y + 100, 464, 24), SOUL_TRACK, '#FF27474B', 2)
    bar(out, same(682, y + 102, 460, 20), 'hud.souls', SOUL_C, 0, max_bind='hud.max_souls', g=full)


LINK_Y, HIDE_Y, HIDE_H = 826, 858, 96

HIDE_LOOKS = {   # look: (status word, status colour, track colour, knob colour, knob on the right)
    1: ('OFF', DIM, '#FF2A2C32', '#FFA3A6AE', False),
    2: ('HIDING', GREEN, '#FF1F6B33', TEXT, True),
    3: ('UNAVAILABLE', DIM, '#FF16171B', EDGE_DK, False),
    4: ('STOPPED', RED_LOW, '#FF5A1E1B', '#FFA3A6AE', False),
    5: ('WAITING', AMBER, '#FF6B4A12', TEXT, True),
    6: ('LOG ONLY', AMBER, '#FF3A3F4A', '#FFA3A6AE', True),   # 0.0.7: stage 0 with the switch on: it logs what it would hide, nothing is written
}


def hide_switch(out):
    """'Hide in-game dock' in a stone panel at the foot of the HUD: the label, the module's reason, the status word and a switch, in the six looks of
    hud.hide.look. The whole panel is one tap target. 0.0.32: the label is scale 5 and the subtitle scale 4 in a light colour with a shadow (0.0.31: 3 and DIM), the switch
    72 x 36, the panel 96 high."""
    lk = 'hud.hide.look'
    py = HIDE_Y
    panel(out, 64, py, 1112, HIDE_H)
    label(out, same(96, py + 19, 620, 20), 4, TEXT, text='HIDE IN-GAME DOCK', shadow=True)
    sub = same(96, py + 57, 740, 20)
    # the module's reason is shown for every look but OFF (where it only repeated the word "off"); OFF says what the switch does instead
    label(out, sub, 4, SUB, bind_text='mcd.hide.reason', wrap=True, lines=1, shadow=True, g=keep(lk, 2, 3))
    label(out, sub, 4, RED_LOW, text='STOPPED AFTER ERRORS: RESTART THE GAME', shadow=True, g=keep(lk, 4))   # the latch says so plainly (the reason is on Diagnostics)
    label(out, sub, 4, SUB, bind_text='mcd.hide.reason', wrap=True, lines=1, shadow=True, g=keep(lk, 5, 6))
    label(out, sub, 4, SUB, text="HIDES THE IN-GAME DOCK ON THE MAIN SCREEN", shadow=True, g=keep(lk, 1))
    label(out, sub, 4, SUB, bind_text='mcd.hide.reason', wrap=True, lines=1, shadow=True, g={'need_bind': '!' + lk})
    track = same(1084, py + (HIDE_H - 36) // 2, 72, 36)
    for look, (word, wcol, tcol, kcol, right) in HIDE_LOOKS.items():
        if look == 6 and HIDE_STAGE != 0:
            continue   # 0.0.17: LOG ONLY exists only in the log-only variant
        gates = [keep(lk, look)] + ([{'need_bind': '!' + lk}] if look == 3 else [])   # no look at all = no hider in the module
        for g in gates:
            label(out, same(850, py + (HIDE_H - 20) // 2, 216, 20), 4, wcol, text=word, align='right', shadow=True, g=g)
            rect(out, track, tcol, EDGE, 2, g)
            kx = track.l[0] + (track.l[2] - 4 - 28 if right else 4)
            rect(out, same(kx, track.l[1] + 4, 28, 28), kcol, g=g)
    tap(out, same(64, py, 1112, HIDE_H), 'hide.toggle')


def link_line(out):
    y = LINK_Y
    label(out, same(64, y, 180, 20), 4, LABEL, text='COMPANION', shadow=True)
    label(out, same(250, y, 420, 20), 4, GREEN, text='LINKED TO THE GAME', shadow=True, g=OK)
    nohero = {'need_bind': '!hud.ok'}
    label(out, same(250, y, 420, 20), 4, AMBER, text='NO HERO IN THE WORLD YET', shadow=True, g=nohero)
    label(out, same(650, y, 520, 20), 4, LABEL, bind_text='mcd.state', align='right', wrap=True, lines=1, shadow=True, g=nohero)
    label(out, same(776, y, 400, 20), 4, LABEL, text='TAP A SLOT TO USE IT', align='right', shadow=True, g={'need_bind': 'hud.tap'})


def tab_bar(out, active):
    names = [('dock', 'HUD', 'go.dock'), ('map', 'MAP', 'go.map'), ('diag', 'DIAGNOSTICS', 'go.diag')]
    for x, (pid, name, act) in zip(TAB_XS, names):
        on = pid == active
        r = same(x, TAB_Y, TAB_W, TAB_H)
        rect(out, r, TAB_ON if on else TAB_OFF, EDGE, 2, NOART)
        sliced(out, r, tex(HB + 'square_frame'), 22, g=ART, **({'tint': GOLD_TINT} if on else {}))
        label(out, same(x, TAB_Y + (TAB_H - 20) // 2, TAB_W, 20), 4, GOLD if on else LABEL, text=name, align='center', shadow=True)
        if on:
            rect(out, same(x + 22, TAB_Y + 22, TAB_W - 44, TAB_H - 44), '#50F7C531')
            rect(out, same(x + 28, TAB_Y + TAB_H - 13, TAB_W - 56, 4), GOLD)
        else:
            tap(out, r, act)


ZOOM_NAMES = ('WHOLE', 'FAR', 'NORMAL', 'CLOSE')


def zoom_controls(out):
    """The zoom control (0.0.24 behaviour, 0.0.29 look): gold framed "-" and "+" (72 x 68, a tap target) at the foot of the map with the level's name and
    four pips between them. The level is the persisted flag mcd.map_zoom; "+" is closer. One button per level it can be tapped at (gated on hud.map.zoom),
    a dim, tapless one at the end of the range. The pips are lit up to the level (hud.map.pips = level + 1)."""
    lk = 'hud.map.zoom'
    y = 812
    xm, xp = 870, 1100
    for lvl in range(4):
        g = keep(lk, lvl)
        label(out, same(1021, y, 0, 20), 4, GOLD, text=ZOOM_NAMES[lvl], align='center', shadow=True, g=g)
        if lvl == 0:   # 0.0.31: WHOLE early in a level equals NORMAL: say which scale it fitted ("AS NORMAL", empty when it shows the whole level)
            label(out, same(1021, y + 26, 0, 20), 4, LABEL, bind_text='mcd.map.whole_fit', align='center', shadow=True, g=g)
        for x, text, to in ((xm, '-', lvl - 1), (xp, '+', lvl + 1)):
            ok = 0 <= to < 4
            r = same(x, y, 72, 68)
            rect(out, r, TAB_OFF, EDGE, 2, gate(NOART, g))
            sliced(out, r, tex(HB + 'square_frame'), 22, g=gate(ART, g), tint=GOLD_TINT if ok else DIM_TINT)
            if ok:
                rect(out, same(x + 22, y + 22, 28, 24), '#50F7C531', g=g)
            label(out, same(x, y + 14, 72, 40), 8, GOLD if ok else EDGE_DK, text=text, align='center', shadow=True, g=g)
            if ok:
                tap(out, r, 'zoom.to.%d' % to, g)
    d = {'type': 'pips', 'bind': 'hud.map.pips', 'max': 4, 'color': GOLD, 'bg': '#FF2A2C32', 'gap': 8, 'tint': GOLD}
    _emit(out, d, same(977, y + 52, 16, 16))


def _diamond(out, cx, cy, half, col, g=None):
    """A pixel diamond of rows 2 px high (the map's loot shape, drawn with rects)."""
    for k in range(-(half // 2), half // 2 + 1):
        w = 2 * (half - 2 * abs(k)) + 2
        rect(out, same(cx - w // 2, cy + 2 * k - 1, w, 2), col, g=g)


def legend(out):
    """0.0.38: ONE card (0.0.32 to 0.0.37 had two, and their chests were different pictures). Each thing the map shows is listed once, with the picture the map itself draws:
    Chests and Secrets with their counts (the game's mapicon_chest and mini-icon_secrets_found), Objective (the HUD's gold hexagon), Door and Loot. A picture the module could
    not find in the player's files is replaced by a drawn shape (the flags hud.pin.*). The card is 450 x 116 at the bottom left of the map, clear of the zoom control."""
    x, y = 72, 764
    rect(out, same(x, y, 450, 116), '#D00B0C10', EDGE_DK, 2)

    def row(cx, i, word, count=None):
        ry = y + 12 + i * 33
        label(out, same(cx + 62, ry + 4, 118 if count else 176, 20), 4, TEXT, text=word, shadow=True)
        if count:
            label(out, same(cx + 160, ry + 4, 102, 20), 4, LABEL, bind_text=count, align='right', shadow=True)
        return ry + 14
    c1, c2 = x + 8, x + 290
    # chests: the game's chest icon (the tier 1 chest, what the map draws for a plain chest)
    my = row(c1, 0, 'Chests', 'mcd.map.chests')
    image(out, same(c1 + 28 - 15, my - 14, 30, 28), src=tex('UI/Materials/Map/Pins/mapicon_chest', 30, 28), g={'need_bind': 'hud.pin.chest'})
    rect(out, same(c1 + 28 - 8, my - 8, 16, 16), '#FFC98A3A', EDGE_DK, 2, {'need_bind': '!hud.pin.chest'})
    # secrets: the game's secrets icon, else the gold square with an S
    my = row(c1, 1, 'Secrets', 'mcd.map.secrets')
    image(out, same(c1 + 28 - 14, my - 13, 28, 26), src=tex('UI/Materials/Map/mini-icon_secrets_found', 28, 26), g={'need_bind': 'hud.pin.secrets'})
    rect(out, same(c1 + 28 - 12, my - 12, 24, 24), GOLD, g={'need_bind': '!hud.pin.secrets'})
    label(out, same(c1 + 28 - 12, my - 12 + 3, 24, 20), 4, '#FF2B1C10', text='S', align='center', g={'need_bind': '!hud.pin.secrets'})
    # objective: the HUD's gold hexagon, else a gold square
    my = row(c1, 2, 'Objective')
    image(out, same(c1 + 28 - 12, my - 14, 24, 28), src=crop('UI/Materials/Hints/objective_marker', 0, 0, 100, 116, 24, 28), g={'need_bind': 'hud.pin.obj'})  # 100 x 116 of the 128 x 128 texture: the rest is padding
    rect(out, same(c1 + 28 - 9, my - 9, 18, 18), GOLD, EDGE_DK, 2, {'need_bind': '!hud.pin.obj'})
    # door and loot (the second column)
    my = row(c2, 0, 'Door')
    image(out, same(c2 + 28 - 13, my - 16, 26, 32), src=tex('UI/Materials/Map/Pins/dungeon_door', 26, 32), g={'need_bind': 'hud.pin.door'})
    rect(out, same(c2 + 28 - 8, my - 10, 16, 20), '#FFE08A4A', EDGE_DK, 2, {'need_bind': '!hud.pin.door'})
    my = row(c2, 1, 'Loot')
    _diamond(out, c2 + 28, my, 7, '#FFFFFFFF')   # 16 x 14 px with a white edge, close to the map's 15 px loot diamond and well inside the 33 px row
    _diamond(out, c2 + 28, my, 6, '#FFF2E05A')


# ---------------------------------------------------------------------------------------------------------------------------------
# 0.0.44: the loading screen. A plate over the content area of the HUD and MAP pages (not Diagnostics), shown while the module publishes mcd.load.show = 1 (native/modules/mcd_loadwatch.h
# decides when: boot, and a level load that lasts longer than half a second). A torch-lit corridor with a small chest on two feet (the module's own drawing, module:mcd:load:scene:<k>,
# 72 frames at 12 a second) under the game's logo (muted, read from the player's files at run time), and the gold title LOADING with up to three dots. No bar, no percentage, no tag lines.
# The overlay appears and goes away at once (no group fade): a fade over 90 percent of the canvas is a full-page draw on every step of it, on the CPU the game is loading on, and a
# manifest "anim_hz" lower than 60 would change the page-switch fades of the pages as well. The tab bar (y 1004 and below) stays visible and tappable; the plates block taps, so nothing
# under them (the slots press pad buttons, the hide switch) can be hit while it is up.
LOAD_SHOW = 'mcd.load.show'
LOAD_FRAMES = 72                       # mcd_loading_art.h kFrames
LOAD_PLATES = [(30, 62, 1180, 886), (62, 30, 1116, 32), (62, 948, 1116, 36)]   # the content area; the frame's four corner squares stay
LOGO_W, LOGO_H, LOGO_Y = 480, 120, 96  # the game logo, centred at the top (mcd_loading_art.h kLogoW / kLogoH)
LOAD_SCENE = (44, 242, 1152, 552)      # 192 x 92 art pixels at scale 6, under the logo
LOAD_TITLE_CAP_Y = 826                 # "LOADING" and its dots under the scene
LOGO_KEY = 'module:mcd:crop:UI/Materials/Menu/logo_mainscreen:0:0:961:241:%d:%d' % (LOGO_W, LOGO_H)   # the game's own picture, read by the module at run time (nothing of it in the package)
LOGO_OPACITY = int(os.environ.get('MCD_LOGO_OPACITY', '55'))                     # percent: muted, so it sits behind the chest in attention
LOGO_STEPS = 8                         # mcd_loading_art.h kLogoSteps: the fade-in is 8 opacity steps (mcd.load.logo_a 0..7)
PRELOAD_KEYS = ['module:mcd:load:scene:%d' % k for k in range(LOAD_FRAMES)] + ['module:mcd:title:3', LOGO_KEY]


def loading_overlay(out):
    shown = keep(LOAD_SHOW, 1, 1)

    def gated(extra=None):
        d = dict(shown)
        if extra:
            d.update(extra)
        return d

    for r in LOAD_PLATES:
        rect(out, same(*r), BG, g=gated({'tap_block': True}))
    # the logo: the game's picture (a module image, read from the player's files; not drawn until it is read), muted by the palette's alpha and faded in step by step; or, when the
    # player's files have no such picture (mcd.load.logo_fb), the page's own title lettering MINECRAFT DUNGEONS muted the same way
    lx = (W - LOGO_W) // 2
    fade = {'tint_bind': 'mcd.load.logo_a'}
    alphas = [round(255 * LOGO_OPACITY / 100 * i / (LOGO_STEPS - 1)) for i in range(LOGO_STEPS)]
    image(out, same(lx, LOGO_Y, LOGO_W, LOGO_H), src=LOGO_KEY, g={**keep('mcd.load.logo_on', 1, 1), **fade, 'tint_colors': ['#%02XFFFFFF' % a for a in alphas]})
    tid, tw, th = TITLE_IDS['MINECRAFT DUNGEONS']
    fx = (W - 556) // 2 - 2            # title 0's ink runs from x 2 to 557 of its 600 px canvas (the art test measures it): centre the ink, not the canvas
    fy = LOGO_Y + (LOGO_H - th) // 2
    image(out, same(fx, fy, tw, th), src='module:mcd:title:%d' % tid, g={**keep('mcd.load.logo_fb', 1, 1), 'need_bind': 'hud.title', **fade, 'tint_colors': ['#%02XF7C531' % a for a in alphas]})
    label(out, same(fx, fy + 4, tw, 40), 8, '#8CF7C531', text='MINECRAFT DUNGEONS', align='center', shadow=False, g={**keep('mcd.load.logo_fb', 1, 1), 'need_bind': '!hud.title'})
    image(out, same(*LOAD_SCENE), src_bind='mcd.load.frame', g=gated())
    tid, tw, th = TITLE_IDS['LOADING']
    key = 'module:mcd:title:%d' % tid
    # 0.0.45: LOADING at atlas 6 measures 60 px capitals and ink from x 4 to x 309 of its canvas (the art test measures it against the font file); the dots follow the G on the baseline
    ink0, ink1, gap = 4, 310, 16
    adv = ink1 + gap                   # where the first dot starts, from the canvas left
    x = (W - ((ink1 - ink0) + gap + 3 * 12 + 2 * 18)) // 2 - ink0
    have, none = gated({'need_bind': 'hud.title'}), gated({'need_bind': '!hud.title'})
    image(out, same(x + 3, LOAD_TITLE_CAP_Y - 4 + 3, tw, th), src=key, tint=SHADOW, g=have)
    image(out, same(x, LOAD_TITLE_CAP_Y - 4, tw, th), src=key, tint=GOLD, g=have)
    label(out, same(x, LOAD_TITLE_CAP_Y, 400, 40), 6, GOLD, text='Loading', shadow=True, g=none)
    for i in range(3):                 # mcd.load.dots 0..3: no dots, one, two, three
        dx = x + adv + i * 30
        rect(out, same(dx + 3, LOAD_TITLE_CAP_Y + 48 + 3, 12, 12), SHADOW, g=keep('mcd.load.dots', i + 1, 3))
        rect(out, same(dx, LOAD_TITLE_CAP_Y + 48, 12, 12), GOLD, g=keep('mcd.load.dots', i + 1, 3))


def page_map():
    """The map tab: the game's frame around the module-drawn picture, the gold title, the objective's distance, the legend card and the zoom control.
    The picture is the module's (native/modules/mcd_mapview.cpp), served under a key named by revision ("module:mcd:map:<n>"); the module reads nothing for it
    unless this page is shown. A frame is a 9-slice whose centre is opaque, so it is listed BEFORE the picture."""
    w = []
    rect(w, same(0, 0, W, H), BG)
    outer_frame(w)
    title(w, text='MAP')
    label(w, same(700, 48, 476, 20), 4, TEXT, bind_text='mcd.map.objective', align='right', shadow=True, g={'need_bind': 'hud.map.obj'})
    label(w, same(700, 78, 476, 20), 4, LABEL, text='TO MARKER', align='right', shadow=True, g={'need_bind': 'hud.map.obj'})
    panel(w, MAP_FX, MAP_FY, MAP_FW, MAP_FH, edge=24)
    rect(w, same(MAP_X, MAP_Y, MAP_W, MAP_H), '#FF0D0E11')
    image(w, same(MAP_X, MAP_Y, MAP_W, MAP_H), src_bind='mcd.map.img')
    label(w, same(MAP_X, MAP_Y + 300, MAP_W, 20), 4, NAME_C, bind_text='mcd.map.status', align='center', shadow=True)
    legend(w)
    zoom_controls(w)
    tab_bar(w, 'map')
    if LOADING_SCREEN:
        loading_overlay(w)
    return w


def page_dock():
    """The HUD tab: the title and the emeralds, four big slots (three artifacts and the potion) with their pad badges and the arrow hexagon, the
    health card, level / XP and souls, the link line, the hide switch and the tab bar."""
    w = []
    rect(w, same(0, 0, W, H), BG)
    outer_frame(w)
    title(w, text='MINECRAFT DUNGEONS')
    emerald_block(w)
    for i, k in enumerate(('art1', 'art2', 'art3')):
        artifact_slot(w, k, 64 + 240 * i, 148)
    potion_slot(w, 784, 148)
    arrows_hex(w)
    health_card(w)
    stat_panels(w)
    link_line(w)
    hide_switch(w)
    tab_bar(w, 'dock')
    if LOADING_SCREEN:
        loading_overlay(w)
    return w


# ---- diagnostics: a single column, full width. Rows are at the same y on both canvases; only widths differ.
def full(y, h, dx=0, w=None):
    return both((24 + dx, y, (W - 48 - dx) if w is None else w, h), (24 + dx, y, (PW - 48 - dx) if w is None else w, h))


def page_diag():
    w = []
    rect(w, both((0, 0, W, H), (0, 0, PW, PH)), BG)
    # 0.0.29: the stone look's header in the 64 px strip the content leaves: the plate, the frame line with its two corner squares, the gold title (scale 6). The rows below are
    # unchanged (scale 2: a dense developer page, the one place the page keeps text under scale 3).
    rect(w, both((0, 0, W, 64), (0, 0, PW, 64)), PLATE)
    rect(w, same(0, 60, W, 3), STONE)
    rect(w, same(12, 14, 18, 18), 0, STONE, 3)
    rect(w, same(W - 30, 14, 18, 18), 0, STONE, 3)
    title_image(w, 'DIAGNOSTICS', TITLE_X, 18, GOLD, 4)
    label(w, same(560, 26, 600, 10), 2, DIM, text='READ THIS PAGE ON THE FIRST DEVICE RUN', align='right')
    cap_x = 170

    def cap(y, text):
        label(w, same(132 if y < 128 else 24, y, 140 if y >= 128 else 42, 10), 2, DIM, text=text)   # 0.0.35: the first two rows start right of the host's corner button

    cap(80, 'STATE')
    label(w, full(80, 14, cap_x - 24), 2, TEXT, bind_text='mcd.state', wrap=True, lines=1)
    cap(112, 'HOST')
    value(w, same(cap_x, 112, 200, 10), 2, TEXT, 'module_ready', prefix='MODULE READY ')
    value(w, same(cap_x + 250, 112, 200, 10), 2, TEXT, 'module_error', prefix='ERROR ')
    label(w, full(112, 14, cap_x + 400 - 24), 2, RED_LOW, bind_text='module_error_message', wrap=True, lines=1, g={'need_bind': 'module_error'})
    cap(144, 'CHAIN')
    value(w, same(cap_x, 144, 200, 10), 2, TEXT, 'mcd.build_ok', prefix='BUILD OK ')
    value(w, same(cap_x + 250, 144, 200, 10), 2, TEXT, 'mcd.chain.ok', prefix='CHAIN OK ')
    label(w, full(144, 14, cap_x + 500 - 24), 2, AMBER, bind_text='mcd.chain.failed_at', wrap=True, lines=1)
    cap(176, 'CHECK')
    label(w, full(176, 100, cap_x - 24), 2, TEXT, bind_text='mcd.check', wrap=True, lines=6)
    cap(286, 'INDEX')
    label(w, full(286, 40, cap_x - 24), 2, TEXT, bind_text='mcd.index', wrap=True, lines=3)
    cap(336, 'OFFSETS')
    label(w, full(336, 40, cap_x - 24), 2, TEXT, bind_text='mcd.chain.offsets', wrap=True, lines=3)
    cap(386, 'PAWN CLASS')
    label(w, full(386, 14, cap_x - 24), 2, TEXT, bind_text='mcd.pawn.class', wrap=True, lines=1)
    cap(402, 'SLOWEST')    # 0.0.7: the slowest sample of the last 30 s and the section that took the time (mcd.sample.max.diag)
    label(w, full(402, 14, cap_x - 24), 2, TEXT, bind_text='mcd.sample.max.diag', wrap=True, lines=1)
    cap(418, 'READS')
    for i, (name, bind) in enumerate((('OK ', 'mcd.reads_ok'), ('BAD ', 'mcd.reads_bad'), ('TORN ', 'mcd.torn'),
                                      ('NAME ', 'mcd.name_index_mismatch'), ('CYCLES ', 'mcd.cycles'), ('US ', 'hud.dg.sample_us'))):
        value(w, same(cap_x + 150 * i if i < 5 else cap_x + 750, 418, 150 if i < 5 else 130, 10), 2, TEXT, bind, prefix=name)
    value(w, same(cap_x + 890, 418, 140, 10), 2, TEXT, 'mcd.sample.max_us', prefix='MAX ')
    cap(434, 'SECTIONS')   # 0.0.8: the three largest sections (longest in 30 s / budget, own-time overruns, stalls); all ten are published as mcd.sec.<name>.*
    label(w, full(434, 14, cap_x - 24), 2, TEXT, bind_text='mcd.sec.text', wrap=True, lines=1)
    # the asset layer (0.0.4): what the run time art needs to show
    cap(450, 'ART')
    # 0.0.7: the index text (paks, entries, icons, build time, time to ready) is two lines; the font row moves down with the rows below it
    label(w, full(450, 28, cap_x - 24), 2, TEXT, bind_text='mcd.art.index', wrap=True, lines=2)
    label(w, same(cap_x, 482, 60, 10), 2, DIM, text='FONT')
    label(w, same(cap_x + 60, 482, 230, 10), 2, TEXT, bind_text='mcd.art.font')
    value(w, same(cap_x + 300, 482, 150, 10), 2, TEXT, 'mcd.art.served', prefix='SERVED ')
    value(w, same(cap_x + 450, 482, 150, 10), 2, TEXT, 'mcd.art.failed', prefix='FAILED ')
    value(w, same(cap_x + 600, 482, 150, 10), 2, TEXT, 'mcd.art.hud', prefix='HUD ART ')
    for i, n in enumerate(('art1', 'art2', 'art3', 'potion')):
        label(w, same(cap_x, 498 + 16 * i, 160, 10), 2, DIM, text=n.upper().capitalize() if False else n.capitalize())
        label(w, full(498 + 16 * i, 14, cap_x + 100 - 24), 2, TEXT, bind_text='mcd.%s.icon.diag' % n, wrap=True, lines=1)

    rect(w, both((24, 566, W - 48, 2), (24, 566, PW - 48, 2)), EDGE_DK)
    label(w, same(24, 570, 200, 10), 2, DIM, text='VALUE')
    label(w, same(280, 570, 300, 10), 2, DIM, text='READ FROM CLASS.PROPERTY')
    for i, k in enumerate(CANDIDATES):
        y = 590 + 30 * i
        label(w, same(24, y, 200, 14), 2, TEXT, text=sc(k.upper().replace('_', ' ')))
        value(w, same(24, y, 230, 14), 2, TEXT, 'hud.dg.' + k, 'right', g={'need_bind': 'hud.dg.%s.pr' % k})
        label(w, same(24, y, 230, 14), 2, DIM, text='-', align='right', g={'need_bind': '!hud.dg.%s.pr' % k})
        label(w, same(280, y, 300, 14), 2, TEXT, bind_text='mcd.%s.src' % k, wrap=True, lines=1)
        label(w, same(112, y, 84, 14), 2, AMBER, text='UNVERIFIED', g={'need_bind': 'mcd.%s.unconfirmed' % k})
    # the dock hider (0.0.6): its state and counters, right of the value list (x 600 and up, y 570..814)
    hx = 600
    label(w, same(hx, 570, 300, 10), 2, DIM, text='DOCK HIDER')
    for i, (name, bind) in enumerate((('STATE ', 'mcd.hide.state'), ('STAGE ', 'mcd.hide.stage'), ('TARGETS ', 'mcd.hide.targets'))):
        value(w, same(hx + 160 * i, 590, 150, 10), 2, TEXT, bind, prefix=name)
    for i, (name, bind) in enumerate((('WRITES ', 'mcd.hide.writes'), ('RESTORES ', 'mcd.hide.restores'), ('REASSERTS ', 'mcd.hide.reasserts'))):
        value(w, same(hx + 160 * i, 610, 150, 10), 2, TEXT, bind, prefix=name)
    value(w, same(hx, 630, 230, 10), 2, TEXT, 'mcd.hide.validation_failures', prefix='VALIDATION FAILURES ')
    value(w, same(hx + 240, 630, 130, 10), 2, TEXT, 'mcd.hide.live', prefix='LIVE ')          # 0.0.7: live dock widgets of the player
    value(w, same(hx + 370, 630, 150, 10), 2, TEXT, 'mcd.hide.groups', prefix='GROUPS ')       # distinct top-level groups holding them
    value(w, same(hx + 520, 630, 96, 10), 2, TEXT, 'mcd.hide.would', prefix='WOULD ')          # stage 0: would the hider hide now
    label(w, same(hx, 650, 60, 10), 2, DIM, text='REASON')
    label(w, same(hx + 70, 650, 546, 28), 2, TEXT, bind_text='mcd.hide.reason', wrap=True, lines=2)
    label(w, same(hx, 690, 60, 10), 2, DIM, text='ROOT')
    label(w, same(hx + 70, 690, 546, 14), 2, TEXT, bind_text='mcd.hide.root', wrap=True, lines=1)
    label(w, same(hx, 710, 616, 104), 2, TEXT, bind_text='mcd.hide.diag', wrap=True, lines=7)
    cap(846, 'DISCOVERY')
    label(w, full(846, 14, cap_x - 24), 2, TEXT, bind_text='mcd.disc.class', wrap=True, lines=1)
    label(w, full(868, 28, 0), 2, TEXT, bind_text='mcd.disc.props', wrap=True, lines=2)   # 0.0.7: two lines; five ran under the touch button (y 906)
    label(w, both((900, 846, 316, 14), (740, 846, 316, 14)), 2, DIM, bind_text='mcd.disc.progress', align='right')
    for on, text, col in ((1, 'TOUCH PRESSES THE PAD: ON.  TAP TO TURN OFF', GREEN),
                          (0, 'TOUCH PRESSES THE PAD: OFF.  TAP TO TURN ON', RED_LOW)):
        d = {'type': 'button', 'text': sc(text), 'text_scale': 2, 'align': 'center', 'border': 3, 'bg': PANEL, 'color': col,
             'on_tap': 'touch.toggle', 'hide_bind': 'hud.touch', 'keep_min': on, 'keep_max': on, 'text_center_h': 64}
        _emit(w, d, both((24, 906, W - 48, 64), (24, 906, PW - 48, 64)))
    tab_bar(w, 'diag')
    return w


# =====================================================================================================================
def actions():
    a = {}
    for key, _name, btn, _st, _ev in PAD_TABLE:
        a['press.' + key] = {'kind': 'button', 'button': btn, 'frames': PRESS_FRAMES, 'enabled_bind': '@flag:mcd.touch', 'haptic': 'click'}
    a['touch.toggle'] = {'kind': 'flag', 'flag': 'mcd.touch', 'haptic': 'light'}
    a['hide.toggle'] = {'kind': 'flag', 'flag': 'mcd.hide_dock', 'haptic': 'light'}    # no "value": the parser toggles (mod_manifest.cpp:2361)
    for n in range(4):
        a['zoom.to.%d' % n] = {'kind': 'flag', 'flag': 'mcd.map_zoom', 'value': n, 'haptic': 'light'}
    a['go.dock'] = {'kind': 'page', 'page': 'dock', 'transition': 'fade', 'duration_ms': 150}
    a['go.map'] = {'kind': 'page', 'page': 'map', 'transition': 'fade', 'duration_ms': 150}
    a['go.diag'] = {'kind': 'page', 'page': 'diag', 'transition': 'fade', 'duration_ms': 150}
    return a


def build():
    module = {'abi': 1, 'build_ids': [BUILD16]}
    outputs = sorted(MODULE_TODAY)
    return {
        'format': 1, 'title_id': TITLE_ID, 'name': 'Minecraft Dungeons dual screen', 'min_runtime': MIN_RUNTIME,
        'requires_module': True, 'module': module,
        '_about': ('Minecraft Dungeons dual-screen companion %s (DRAFT): the game\'s bottom HUD redrawn as a dock along the top of '
                   'the second screen (souls, three artifact slots with cooldowns, health, level and XP, healing potion, roll, '
                   'arrows, emeralds) with the hero\'s stats below it, and a Diagnostics page. Tapping a slot or the potion '
                   'presses the pad button that uses it. Values come from the native module, read at run time from the running '
                   'game (read only, except the Hide in-game dock switch, which starts OFF and puts everything back when turned off%s). The pictures and the font are read by the module from the player\'s own game files at '
                   'run time; this package contains no game art, font or text.' % (VERSION, '; this log-only build never writes' if HIDE_STAGE == 0 else '')),
        '_note': ('Generated by tools/gen_manifest.py; edit that, not this file. Pad buttons: PAD_TABLE there. '
                  'module_outputs documents the names the page reads; the runtime ignores it.'),
        'canvas_w': W, 'canvas_h': H,
        'background': BG,
        'font': 'module:mcd:font',
        'font_atlas': 'module:mcd:fontpage:{p}',
        'font_page_h': 512,
        'nav': False,
        'haptics': {'enabled': True, 'respect_system': True},
        'mcd_discover': DISCOVER,
        'mcd_icon_px': ICON_PX,                     # icons are served at the page size of the 150 px icon box in a 216 px slot: drawn 1:1
        'mcd_hide_stage': HIDE_STAGE,               # the dock hider's stage (mcd_hide.h): 2 shipped (root visibility and plate), 1 root visibility only, 0 log only
        **({'mcd_hide_neutral': HIDE_NEUTRAL} if HIDE_NEUTRAL else {}),
        **({'mcd_map_probe': 1} if MAP_PROBE else {}),
        'mcd_load_screen': 1 if LOADING_SCREEN else 0,   # 0.0.44: the module's loading screen (default on)
        **({'preload': PRELOAD_KEYS} if LOADING_SCREEN else {}),   # the 72 frames and the title are decoded once, at the package's second tick: no picture lands (a full redraw each) during play
        'module_outputs': outputs,
        'flags': {'mcd.touch': 1, 'mcd.hide_dock': 0, 'mcd.map_zoom': 2},
        'persist_flags': ['mcd.touch', 'mcd.hide_dock', 'mcd.map_zoom'],
        'derived': derived(),
        'actions': actions(),
        'pages': [
            {'id': 'dock', 'title': 'HUD', 'widgets': page_dock()},
            {'id': 'map', 'title': 'Map', 'widgets': page_map()},
            {'id': 'diag', 'title': 'Diagnostics', 'widgets': page_diag()},
        ],
    }


def package_json():
    return {'format': 1, 'type': 'dual-screen-mod', 'title_id': TITLE_ID, 'name': 'Minecraft Dungeons companion',
            'version': VERSION, 'requires_module': True, 'min_runtime': MIN_RUNTIME,
            'module': {'abi': 1, 'build_ids': [BUILD16]}}


def main():
    os.makedirs(OUT, exist_ok=True)
    path = os.path.join(OUT, 'manifest.json')
    with open(path, 'w', encoding='utf-8', newline='\n') as f:
        json.dump(build(), f, indent=1)
        f.write('\n')
    print(path)
    if WITH_PACKAGE_JSON:
        pj = os.path.join(os.path.dirname(OUT), 'package.json')
        with open(pj, 'w', encoding='utf-8', newline='\n') as f:
            json.dump(package_json(), f, indent=1)
            f.write('\n')
        print(pj)


if __name__ == '__main__':
    main()
