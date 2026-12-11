#!/usr/bin/env python3
"""gen_manifest.py [<out dir>] [--package-json] [--hide-stage 0|1|2] [--log-only] [--hide-neutral Class,Class] - Minecraft Dungeons dual-screen companion, DRAFT 0.0.6.

Writes packages/MinecraftDungeons/dualscreen/manifest.json (or <out dir>/manifest.json; with --package-json also package.json) . Python 3 standard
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

Runtime facts this relies on (peanuts-native dm/peanuts/rt/mods; the line numbers are in ui/DESIGN.md):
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
HIDE_NEUTRAL = []                      # widget classes the root's soundness rule ignores (a Blueprint helper seen in the stage 0 log)
if '--hide-neutral' in sys.argv:
    HIDE_NEUTRAL = [c for c in sys.argv[sys.argv.index('--hide-neutral') + 1].split(',') if c]
    if not all(c.replace('_', 'a').isalnum() for c in HIDE_NEUTRAL):
        raise SystemExit('--hide-neutral takes class names (letters, digits, underscore)')
    del sys.argv[sys.argv.index('--hide-neutral'):sys.argv.index('--hide-neutral') + 2]

VERSION = '0.0.24'
TITLE_ID = '01006C100EC08000'
BUILD16 = '13F573E3017996E4'          # first 8 bytes of build ID 13F573E3017996E41E3018A128EA6944 (the host knows 8)
MIN_RUNTIME = 25                       # kept at the 0.0.4 value (the dock needs runtime 16 images / bars, y_bind; see DESIGN.md)

W, H = 1240, 1080                      # landscape canvas
PW, PH = 1080, 1620                    # canvas_alt (portrait)

# =====================================================================================================================
# TAP -> PAD BUTTON TABLE. The only place that says which pad button a tap presses (status CONFIRMED on the first device
# run: the game's own HUD labels Y, X, B for the artifacts and L for the potion; a tap on slot 2 pressed X).
# =====================================================================================================================
PAD_TABLE = [
    # id        tap target            pad button  status        evidence
    ('art1',   'Artifact slot 1',    'Y',        'CONFIRMED', 'the game HUD shows Y for artifact 1 (device run s6/u1/u2/y2 main screenshots)'),
    ('art2',   'Artifact slot 2',    'X',        'CONFIRMED', 'the game HUD shows X for artifact 2; the tap on slot 2 pressed X in the game (device run)'),
    ('art3',   'Artifact slot 3',    'B',        'CONFIRMED', 'the game HUD shows B for artifact 3 (device run s6/u1/u2/y2 main screenshots)'),
    ('potion', 'Healing potion',     'L',        'CONFIRMED', 'the game HUD shows L for the healing potion (device run s6/u1/u2/y2 main screenshots)'),
    ('roll',   'Roll (R badge)',     'R',        'CONFIRMED', 'the game HUD shows R on the roll slot (y1/y2 screenshots); the tap itself is not yet tried on a device'),
    ('inventory', 'Chest slot (up-arrow badge)', 'DUp', 'CONFIRMED', 'the game HUD labels the chest slot with the D-pad up glyph (y1/y2 screenshots); the tap is not yet tried on a device (UNTRIED)'),
    ('map',    'Map slot (down-arrow badge)', 'DDown', 'CONFIRMED', 'the game HUD labels the map slot with the D-pad down glyph (y1/y2 screenshots); the tap is not yet tried on a device (UNTRIED)'),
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
for _n in ('art1', 'art2', 'art3', 'potion'):          # 0.0.4: the item icon (key text, counter, "has an icon", diagnostic)
    MODULE_TODAY['mcd.%s.icon' % _n] = 't'
    MODULE_TODAY['mcd.%s.icon_g' % _n] = 't'          # 0.0.5: the same icon, greyed (key + ":g55")
    MODULE_TODAY['mcd.%s.icon_gen' % _n] = 'i'
    MODULE_TODAY['mcd.%s.icon_ok' % _n] = 'i'
    MODULE_TODAY['mcd.%s.icon.diag' % _n] = 't'
MODULE_TODAY.update({'mcd.potion.cd': 'i', 'mcd.potion.name': 't', 'mcd.xp_pm': 'i', 'mcd.hud.ok': 'i',
                     'mcd.check.diag': 't', 'mcd.state.diag': 't', 'mcd.chain.offsets.diag': 't', 'mcd.disc.props.diag': 't',
                     'mcd.art.index': 't', 'mcd.art.font': 't', 'mcd.art.ready': 'i', 'mcd.art.hud': 'i',
                     'mcd.art.served': 'i', 'mcd.art.failed': 'i'})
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
MODULE_TODAY.update({'mcd.map.img': 't', 'mcd.map.status': 't', 'mcd.map.counts': 't', 'mcd.map.world': 't', 'mcd.map.info': 't', 'mcd.map.shown': 'i'})   # 0.0.21: the map tab
MODULE_MUST_ADD = {}   # nothing waits on the module: every key the pages read is published by 0.0.4
HOST_KEYS = ['module_ready', 'module_error', 'module_error_message', 'build_match']

HUD_OK_EXPR = 'mcd.chain.ok != 0 ? 1 : 0'
DISCOVER = ['PlayerCharacter', 'HealthAttributeSet', 'ItemAttributeSet', 'PlayerExperienceComponent', 'WalletComponent',
            'EquipmentComponent', 'ItemStashComponent', 'ItemSlot', 'DungeonsHotbarSlotItemSlotLite']

# ---------------------------------------------------------------------------------------------------- palette (own)
BG = '#FF0D0E11'
PLATE = '#FF15161A'
PANEL = '#FF1B1D23'
SLOT = '#FF121317'
EDGE = '#FF55585F'
EDGE_DK = '#FF2A2C32'
TEXT = '#FFF4F1EA'
DIM = '#FFA3A6AE'
SHADOW = '#D0000000'
GOLD = '#FFF7C531'
GREEN = '#FF62E07A'
AMBER = '#FFF2A93B'
RED = '#FFD9332E'
RED_LOW = '#FFFF6A5C'
TRACK = '#FF0A0A0C'
XP_C = '#FF8E5BD9'
XP_TRACK = '#FF241B33'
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


def sliced(out, r, src, edge, g=None):
    image(out, r, src=src, g=g, fill='slice', slice=[edge, edge, edge, edge])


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


def label(out, r, scale, color, text=None, bind_text=None, align='left', pad=0, wrap=False, lines=1, shadow=False, g=None):
    """A text label. r is a box: the text starts at its top (cap top), left / centre / right of it by `align`. wrap: wraps
    inside the box width. shadow: a dark copy two pixels down and right first (a drop shadow, cheaper than an outline)."""
    if shadow:
        label(out, _shift(r, 2 if scale >= 4 else 1, 2 if scale >= 4 else 1), scale, SHADOW, text, bind_text, align, pad, wrap, lines, False, g)
    d = {'type': 'label', 'text_scale': scale, 'color': color, 'align': align}
    if text is not None:
        d['text'] = text
        if not wrap:      # built-in font: 4 * scale px per glyph; the text must fit its box on both canvases
            for box in (r.l, r.p):
                if len(text) * 4 * scale > box[2] and align == 'left' and box[2] > 0:
                    raise ValueError('text %r (%d px) does not fit its %d px box' % (text, len(text) * 4 * scale, box[2]))
    if bind_text:
        d['bind_text'] = bind_text
    if wrap:
        d['wrap_width'] = r.l[2] - 2 * pad
        if r.p[2] != r.l[2]:
            d['wrap_width_alt'] = r.p[2] - 2 * pad
        d['max_lines'] = lines
    _emit(out, d, _tpos(r, align, pad) if not wrap else r, g)


def value(out, r, scale, color, bind, align='left', pad=0, prefix=None, suffix=None, max_bind=None, group=False, shadow=False, g=None):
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
        d.append({'name': 'hud.%s.empty' % n, 'expr': '(hud.ok != 0 && mcd.%s.present == 0) ? 1 : 0' % n})
        # the item's name is drawn as text only when there is no icon (no art, or this item has none)
        d.append({'name': 'hud.%s.nameshow' % n,
                  'expr': '(hud.ok != 0 && mcd.%s.present > 0) ? (mcd.art.ready != 1 ? 1 : (mcd.%s.icon_ok == 0 ? 1 : 0)) : 0' % (n, n)})
    d.append({'name': 'hud.dg.sample_us', 'expr': 'round(mcd.sample_us / 50) * 50'})
    for k in CANDIDATES:
        d.append({'name': 'hud.dg.' + k, 'expr': 'round(mcd.%s)' % k})
        d.append({'name': 'hud.dg.%s.pr' % k, 'expr': 'mcd.%s > -1000000000 ? 1 : 0' % k})
    d.append({'name': 'hud.touch', 'expr': '@flag:mcd.touch != 0 ? 1 : 0'})
    # the hide switch: on = the user's persisted flag; look = what the switch shows (1 off, 2 active, 3 unavailable, 4 killed,
    # 5 waiting: on, but a condition is not met, the reason says which, 6 log only: stage 0, the switch is on, the module logs what it
    # WOULD hide and writes nothing). mcd.hide.state: 0 off, 1 active, 2 unavailable, 3 killed, 4 log only (0.0.7).
    # Not published at all (a module without the hider) = no look, which the page draws as unavailable.
    d.append({'name': 'hud.hide.on', 'expr': '@flag:mcd.hide_dock != 0 ? 1 : 0'})
    # 0.0.24: the map's zoom level, the persisted flag mcd.map_zoom (0 whole level, 1 far, 2 normal, 3 close), clamped: the buttons and the label are gated on it
    d.append({'name': 'hud.map.zoom', 'expr': '@flag:mcd.map_zoom < 0 ? 0 : (@flag:mcd.map_zoom > 3 ? 3 : @flag:mcd.map_zoom)'})
    d.append({'name': 'hud.hide.look',
              'expr': 'mcd.hide.state == 2 ? 3 : (mcd.hide.state == 3 ? 4 : (hud.hide.on == 0 ? 1 : (mcd.hide.state == 4 ? 6 : (mcd.hide.state == 1 ? 2 : 5))))'})
    return d


# =====================================================================================================================
# the dock: the game's bottom HUD (UMG_Hotbar), element for element, at ONE scale.
#
# Coordinates below are "strip px": game pixels of the 1920 x 1080 HUD, origin (260, 860) of the screen (the HUD's own
# bounding box is strip x 4..1456, y 18..220). One game px = S page px, S = 11 / 13 (0.846): the 1452 px wide HUD becomes
# 1229 px on the 1240 px canvas. The game authors its HUD at 2x and shows it at 1.3x, so a texture pixel is T = 0.65 game px
# (the base bar and the heart sit in a scale box: 0.632). Both edges of every box are rounded separately so neighbours stay
# seamless, and every picture is asked from the module at exactly its page size (a box filter in premultiplied alpha), so the
# page draws it 1:1. Source of every number: the game's UMG blueprints (sizes, anchors) and the measured screenshots.
# =====================================================================================================================
S = 11.0 / 13.0
T = 0.65
TB = 0.632
SX0, SY0 = 4, 18            # strip px that land on canvas (6, 4)
CX0, CY0 = 6, 4
VEIL = '#40FFFFFF'                # the cooldown veil: white at 25 percent over the dark slot
HEART_TINT = '#FFC7FFFF'        # the game draws the heart's red with a material: a flatter, darker red than the texture
GREY_PERCENT = 55            # the game greys a cooling / unusable item to this brightness
COOL_STEPS = 20             # the cooldown in 20 steps (5 percent each: a slot's inner height is 88 px on the page)


def pxe(sx, sy):
    return int(round(CX0 + (sx - SX0) * S)), int(round(CY0 + (sy - SY0) * S))


def box(sx, sy, sw, sh):
    """A strip px box -> a page rect (both edges rounded)."""
    x0, y0 = pxe(sx, sy)
    x1, y1 = pxe(sx + sw, sy + sh)
    return R((x0, y0, max(1, x1 - x0), max(1, y1 - y0)))


def sprite(out, path, sx, sy, sw, sh, cr=None, g=None, grey=False):
    """A game picture at its strip box: the module serves it resampled to the page size (cr: crop x, y, w, h of the texture)."""
    r = box(sx, sy, sw, sh)
    w, h = r.l[2], r.l[3]
    src = crop(path, cr[0], cr[1], cr[2], cr[3], w, h) if cr else tex(path, w, h)
    if grey:
        src += ':g%d' % GREY_PERCENT          # the module greys it (native/modules/mcd_art.h)
    image(out, r, src=src, g=g)
    return r


def glyph(out, name, sx, sy, hh=36.0, g=None):
    """A pad button badge (the glyph sheet's cell), hh strip px tall; sx, sy its top left."""
    gx, gy, gw, gh = GLYPH[name]
    sw = hh * gw / gh
    return sprite(out, SHEET, sx, sy, sw, hh, cr=(gx, gy, gw, gh), g=g)


def lerp_rect(r, dx, dy, w, h):
    return R((r.l[0] + dx, r.l[1] + dy, w, h))


def ghint(ok_gate=None):
    return ok_gate


def slot_frame(out, key, sx, sy, size, nofallback=False):
    """The artifact / potion slot: shadow, dark body, the game's frame, then icon / cooldown / divider / badge."""
    r = box(sx, sy, size, size)
    rect(out, R((r.l[0], r.l[1] + 8, r.l[2], r.l[3] - 6)), '#66000000', g=ART)
    rect(out, r, '#FF151517', g=ART)
    rect(out, r, SLOT, EDGE, 2, NOART)
    sprite(out, HB2 + 'SlotBig/bigslotframe', sx, sy, size, size, g=ART)
    return r


def cooling(out, key, sx, sy, size):
    """The game's cooldown (device screenshots x3, y1, y3, z1): a light veil over the REMAINING part, from the divider line down
    to the slot's bottom; the line starts at the top when the item is used and drops one step at a time (20 steps) until the
    veil is gone."""
    inner = box(sx + 8, sy + 8, size - 16, size - 16)
    st = 'hud.%s.st' % key
    el = 'hud.%s.el20' % key
    bar(out, inner, 'hud.%s.rem20' % key, VEIL, 0, max_const=COOL_STEPS, fill_dir='up', g=gate(OK, keep(st, 2)))
    stepp = inner.l[3] / float(COOL_STEPS)
    div = R((inner.l[0], inner.l[1] - 1, inner.l[2], 3))
    image(out, div, src=tex(HB2 + 'SlotBig/cooldown_divider', div.l[2], div.l[3]),
          g=gate(ART, OK, keep(st, 2), {'y_bind': el, 'y_scale': stepp}))
    rect(out, div, TEXT, g=gate(NOART, OK, keep(st, 2), {'y_bind': el, 'y_scale': stepp}))
    return inner


def artifact(out, key, sx, sy):
    size = 120
    r = slot_frame(out, key, sx, sy, size)
    st = 'hud.%s.st' % key
    ic = box(sx + 16, sy + 16, 88, 88)
    has = {'need_bind': 'hud.%s.has' % key}
    image(out, ic, src_bind='mcd.%s.icon' % key, g=gate(has, OK, keep(st, 0, 1)))
    image(out, ic, src_bind='mcd.%s.icon_g' % key, g=gate(has, OK, keep(st, 2, 3)))
    label(out, box(sx + 10, sy + 40, size - 20, 40), 2, TEXT, bind_text='mcd.%s.name' % key, wrap=True, lines=3,
          g={'need_bind': 'hud.%s.nameshow' % key})
    rect(out, box(sx + 46, sy + 56, 28, 4), EDGE_DK, g={'need_bind': 'hud.%s.empty' % key})
    rect(out, box(sx + 58, sy + 44, 4, 28), EDGE_DK, g={'need_bind': 'hud.%s.empty' % key})
    cooling(out, key, sx, sy, size)
    btn = PAD[key][2]
    glyph(out, btn, sx + 85, sy + 95, g=ARTOK)
    rect(out, box(sx + 86, sy + 97, 34, 34), TRACK, EDGE, 2, NOARTOK)
    label(out, box(sx + 86, sy + 108, 34, 10), 2, TEXT, text=btn, align='center', g=NOARTOK)
    tap(out, r, 'press.' + key, OK)


def potion(out, sx, sy):
    size = 122
    key = 'potion'
    r = slot_frame(out, key, sx, sy, size)
    st = 'hud.potion.st'
    # the potion: the game's own bottle (the module does not know the kind or the count); greyed while it recharges
    pot = HB + 'potion_empty'
    sprite(out, pot, sx + 27, sy + 27, 68, 68, g=gate(ARTOK, keep(st, 0, 1)))
    sprite(out, pot, sx + 27, sy + 27, 68, 68, g=gate(ARTOK, keep(st, 2, 3)), grey=True)
    rect(out, box(sx + 46, sy + 40, 30, 42), EDGE_DK, EDGE, 2, NOARTOK)
    cooling(out, key, sx, sy, size)
    glyph(out, 'L', sx + 72, sy + 95, g=ARTOK)
    rect(out, box(sx + 76, sy + 97, 48, 34), TRACK, EDGE, 2, NOARTOK)
    label(out, box(sx + 76, sy + 108, 48, 10), 2, TEXT, text='L', align='center', g=NOARTOK)
    tap(out, r, 'press.potion', OK)


def small_slot(out, sx, sy, icon_path, icon_box, icon_crop, badge, badge_x, badge_y, action=None):
    """The chest (inventory) and the map slot: smallslot frame, picture, badge."""
    r = box(sx, sy, 101, 100)
    rect(out, r, '#FF151517', g=ART)
    rect(out, r, SLOT, EDGE, 2, NOART)
    sprite(out, HB2 + 'SlotSmall/smallslot', sx - 0, sy - 0, 101, 100, cr=(0, 0, 156, 154), g=ART)
    sprite(out, icon_path, sx + icon_box[0], sy + icon_box[1], icon_box[2], icon_box[3], cr=icon_crop, g=ART)
    glyph(out, badge, badge_x, badge_y, g=ARTOK)
    if action:
        tap(out, r, action, OK)
    return r


def base_bar(out):
    """The base bar: left end, tiled middle, right end (the game's 3-slice), the roll recess, the emerald block."""
    by, bh = 112, 94
    sprite(out, HB2 + 'HotBarBackgroundMiddle', 70, by, 1194, bh, cr=(10, 0, 8, 148), g=ART)
    sprite(out, HB2 + 'HotBarBackgroundLeft', 5, by, 103 * TB, bh, g=ART)
    sprite(out, HB2 + 'HotBarBackgroundRight', 1264, by, 107 * TB, bh, g=ART)
    sprite(out, HB2 + 'SlotIndent/hotbar_indentslot_left', 1043, by, 22 * TB, 93 * TB, g=ART)
    sprite(out, HB2 + 'SlotIndent/hotbar_indentslot_center', 1043 + 22 * TB, by, 97 - 22 * TB - 21 * TB, 93 * TB, g=ART)
    sprite(out, HB2 + 'SlotIndent/hotbar_indentslot_right', 1043 + 97 - 21 * TB, by, 21 * TB, 93 * TB, g=ART)
    sprite(out, HB2 + 'HotBarBackgroundMiddle', 1334, by, 62, 62, cr=(10, 0, 8, 80), g=ART)
    # no art: a plain dark bar of the same outline
    rect(out, box(5, by, 1325, bh), PANEL, EDGE, 2, NOART)
    rect(out, box(1334, by, 62, 62), PANEL, EDGE, 2, NOART)


def heart(out):
    hx, hy = 598, 18
    sprite(out, HB2 + 'Heart/heart_shadow', hx, hy + 32, 310 * T, 221 * T, cr=(0, 0, 310, 221), g=ART)
    sprite(out, HB2 + 'Heart/heart_main', hx, hy, 310 * T, 270 * T, cr=(0, 0, 310, 270), g=ART)
    blk = box(hx + 40, hy + 36, 120, 100)
    rect(out, blk, TRACK, EDGE, 3, NOART)
    fr = box(hx + 18, hy + 28, 257 * T, 202 * T)
    bar(out, R((blk.l[0] + 3, blk.l[1] + 3, blk.l[2] - 6, blk.l[3] - 6)), 'hud.hp20', RED, 0, max_const=20, fill_dir='up', g=NOARTOK)
    bar(out, fr, 'hud.hp20', RED, 0, max_const=20, fill_dir='up',
        img=tex(HB2 + 'Heart/filled_heart', fr.l[2], fr.l[3]), g=ARTOK, tint=HEART_TINT)


def level_xp(out):
    label(out, box(732, 183, 20, 10), 2, DIM, text='LV', g={'need_bind': 'hud.level.pr'})
    value(out, box(753, 174, 40, 22), 4, TEXT, 'hud.level', shadow=True, g={'need_bind': 'hud.level.pr'})
    label(out, box(732, 174, 80, 22), 4, DIM, text='LV -', g=gate({'need_bind': '!hud.level.pr'}, keep('hud.ok', 1)))
    tr = box(796, 187, 339, 11)
    sprite(out, HB2 + 'SoulBarMeterBG', 796, 187, 339, 11, g=ART)
    rect(out, tr, XP_TRACK, EDGE_DK, 2, NOART)
    fl = box(796, 189, 339, 7)
    bar(out, fl, 'hud.xp50', XP_C, 0, max_const=50, img=tex(HB2 + 'ExperienceMeter', fl.l[2], fl.l[3]),
        g=gate(ART, {'need_bind': 'hud.xp_pm.pr'}))
    bar(out, fl, 'hud.xp50', XP_C, 0, max_const=50, g=gate(NOART, {'need_bind': 'hud.xp_pm.pr'}))


def souls(out):
    sprite(out, HB2 + 'icon_souls', 238, 183, 20 * T, 27 * T, g=ARTOK)
    rect(out, box(238, 184, 12, 14), SOUL_C, g=NOARTOK)
    tr = box(265, 186, 340, 12)
    sprite(out, HB2 + 'SoulBarMeterBG', 265, 186, 340, 12, g=ART)
    rect(out, tr, SOUL_TRACK, EDGE_DK, 2, NOART)
    fl = box(266, 188, 338, 8)
    bar(out, fl, 'hud.souls', SOUL_C, 0, max_bind='hud.max_souls', img=tex(HB + 'asset_bar_fill', fl.l[2], fl.l[3]),
        g=gate(ART, {'need_bind': 'hud.souls.full'}))
    bar(out, fl, 'hud.souls', SOUL_C, 0, max_bind='hud.max_souls', g=gate(NOART, {'need_bind': 'hud.souls.full'}))


def right_group(out):
    # roll: the chevrons and the R badge
    sprite(out, HB2 + 'SlotIndent/rolling_icon', 1064, 112, 85 * T, 55 * T, g=ARTOK)
    rect(out, box(1068, 124, 44, 24), EDGE_DK, EDGE, 2, NOARTOK)
    glyph(out, 'R', 1090, 146, g=ARTOK)
    rect(out, box(1096, 150, 40, 30), TRACK, EDGE, 2, NOARTOK)
    label(out, box(1096, 160, 40, 10), 2, TEXT, text='R', align='center', g=NOARTOK)
    tap(out, box(1043, 112, 97, 78), 'press.roll', OK)
    # arrows: the hexagon, five arrows, the count at its top right, the ZR badge
    sprite(out, HB2 + 'SlotArrow/arrow_slot', 1182.5, 68.5, 164 * T, 188 * T, g=ARTOK)
    # five arrows (the game's arrow sprite, 80 x 194: aspect kept), the tall one in the middle, bottoms on a common line
    for cx, h, bottom in ((1201, 36, 155), (1218, 57, 170.5), (1234, 80, 173), (1254.5, 57, 170.5), (1270, 36, 155)):
        w = h * 80 / 194.0
        sprite(out, HB + 'arrow', cx - w / 2, bottom - h, w, h * 165 / 194.0, cr=(0, 0, 80, 165), g=ARTOK)   # no fletching: the game clips it
    rect(out, box(1200, 90, 82, 82), SLOT, EDGE, 2, NOARTOK)
    value(out, box(1236, 67, 54, 28), 4, TEXT, 'hud.arrows', 'right', pad=0, shadow=True, g={'need_bind': 'hud.arrows.pr'})
    label(out, box(1236, 67, 54, 28), 4, DIM, text='-', align='right', shadow=True, g=gate({'need_bind': '!hud.arrows.pr'}, keep('hud.ok', 1)))
    glyph(out, 'ZR', 1240, 150, g=ARTOK)
    rect(out, box(1240, 152, 46, 30), TRACK, EDGE, 2, NOARTOK)
    label(out, box(1240, 162, 46, 10), 2, TEXT, text='ZR', align='center', g=NOARTOK)
    # emeralds
    sprite(out, HB2 + 'Emeralds/icon_emerald', 1352, 125, 46 * T, 62 * T, g=ARTOK)
    rect(out, box(1354, 130, 26, 32), GREEN, EDGE_DK, 2, NOARTOK)
    value(out, box(1400, 132, 56, 22), 4, TEXT, 'hud.emeralds', 'left', group=True, shadow=True, g={'need_bind': 'hud.emeralds.pr'})
    label(out, box(1400, 132, 56, 22), 4, DIM, text='-', shadow=True, g=gate({'need_bind': '!hud.emeralds.pr'}, keep('hud.ok', 1)))


DOCK_H = 176


def dock(out):
    rect(out, both((0, 0, W, DOCK_H), (0, 0, W, DOCK_H)), '#FF000000')
    base_bar(out)
    souls(out)
    small_slot(out, 97, 67, HB2 + 'Icons/v2_icon_inventory', (29, 31, 42, 42), (5, 5, 32, 62), 'UP', 164, 142, 'press.inventory')
    for i, k in enumerate(('art1', 'art2', 'art3')):
        artifact(out, k, 233 + 128 * i, 48)
    heart(out)
    potion(out, 797, 48)
    small_slot(out, 928, 69, HB2 + 'Icons/v2_icon_map', (25, 24, 51, 51), (1, 1, 78, 78), 'DOWN', 994, 143, 'press.map')
    level_xp(out)
    right_group(out)
    rect(out, both((0, DOCK_H - 3, W, 3), (0, DOCK_H - 3, W, 3)), EDGE_DK)
    nohero = {'need_bind': '!hud.ok'}
    label(out, both((0, 120, W, 10), (0, 120, W, 10)), 4, DIM, text='NO HERO IN THE WORLD YET', align='center', shadow=True, g=nohero)
    label(out, both((0, 150, W, 10), (0, 150, W, 10)), 2, DIM, bind_text='mcd.state', align='center', g=nohero)

# ---------------------------------------------------------------------------------------------------- hero panel
def card(out, r, title, key, kind):
    """A hero stat card. kind: 'num' | 'group' | 'pair' (value / max) | 'xp'."""
    rect(out, r, PANEL, EDGE, 2, NOART)
    sliced(out, r, tex(HB + 'square_frame'), 24, g=ART)
    label(out, sub(r, 22, 20, 200, 10), 2, DIM, text=title)
    label(out, sub(r, 0, 20, None, 10, right=22), 2, AMBER, text='UNVERIFIED', align='right', g={'need_bind': 'mcd.%s.unconfirmed' % key})
    vbox = sub(r, 22, 62, None, 40, right=22)
    pr_ = 'hud.%s.pr' % key
    if kind == 'pair':
        mx = {'health': 'max_health', 'souls': 'max_souls'}[key]
        full = 'hud.hp.full' if key == 'health' else 'hud.souls.full'
        value(out, vbox, 4, TEXT, 'hud.' + key, max_bind='hud.' + mx, shadow=True, g={'need_bind': full})
        value(out, vbox, 4, TEXT, 'hud.' + key, shadow=True, g=gate({'need_bind': pr_}, keep(full, 0)))
    else:
        value(out, vbox, 6, TEXT, 'hud.' + key, group=(kind == 'group'), shadow=True, g={'need_bind': pr_})
    label(out, vbox, 6, DIM, text='-', shadow=True, g={'need_bind': '!' + pr_})
    if kind == 'xp':
        value(out, sub(r, 0, 128, None, 10, right=22), 2, DIM, 'hud.xp_pct', 'right', suffix='%', g={'need_bind': 'hud.xp_pm.pr'})
        track = sub(r, 22, 156, None, 24, right=22)
        rect(out, track, XP_TRACK, EDGE_DK, 2)
        bar(out, sub(track, 2, 2, None, 20, right=2), 'hud.xp50', XP_C, 0, max_const=50, g={'need_bind': 'hud.xp_pm.pr'})


HIDE_LOOKS = {   # look: (status word, status colour, track colour, knob colour, knob on the right)
    1: ('OFF', DIM, '#FF2A2C32', '#FFA3A6AE', False),
    2: ('HIDING', GREEN, '#FF1F6B33', TEXT, True),
    3: ('UNAVAILABLE', DIM, '#FF16171B', EDGE_DK, False),
    4: ('STOPPED', RED_LOW, '#FF5A1E1B', '#FFA3A6AE', False),
    5: ('WAITING', AMBER, '#FF6B4A12', TEXT, True),
    6: ('LOG ONLY', AMBER, '#FF3A3F4A', '#FFA3A6AE', True),   # 0.0.7: stage 0 with the switch on: it logs what it would hide, nothing is written
}


def hide_switch(out):
    """'Hide in-game dock' in the hero header (the row y 180..244 above the cards): the label, the reason (the module's words), the
    status word and a small switch, in six looks of hud.hide.look. The whole row is one tap target (64 px tall)."""
    lk = 'hud.hide.look'
    x0 = 640
    label(out, same(x0, 188, 300, 10), 2, TEXT, text='HIDE IN-GAME DOCK')
    label(out, same(x0, 206, 470, 12), 2, DIM, bind_text='mcd.hide.reason', wrap=True, lines=1)
    track = R((1140, 188, 56, 28))
    for look, (word, wcol, tcol, kcol, right) in HIDE_LOOKS.items():
        if look == 6 and HIDE_STAGE != 0:
            continue   # 0.0.17: LOG ONLY exists only in the log-only variant
        gates = [keep(lk, look)] + ([{'need_bind': '!' + lk}] if look == 3 else [])   # no look at all = no hider in the module
        for g in gates:
            label(out, R((x0, 188, 480, 10)), 2, wcol, text=word, align='right', g=g)
            rect(out, track, tcol, EDGE, 2, g)
            kx = track.l[0] + (track.l[2] - 4 - 20 if right else 4)
            rect(out, R((kx, track.l[1] + 4, 20, 20)), kcol, g=g)
    tap(out, R((x0 - 20, 180, 596, 64)), 'hide.toggle')


def hero_panel(out):
    label(out, both((24, 198, 400, 20), (24, 198, 400, 20)), 4, DIM, text='HERO', shadow=True)
    hide_switch(out)
    rect(out, both((24, 230, W - 48, 3), (24, 230, PW - 48, 3)), EDGE_DK)
    specs = [('LEVEL', 'level', 'num'), ('EMERALDS', 'emeralds', 'group'), ('HEALTH', 'health', 'pair'),
             ('XP', 'xp', 'xp'), ('ARROWS', 'arrows', 'num'), ('SOULS', 'souls', 'pair')]
    for i, (title, key, kind) in enumerate(specs):
        lx, ly = 24 + 408 * (i % 3), 248 + 212 * (i // 3)
        card(out, both((lx, ly, 376, 196)), title, key, kind)
    strip = both((24, 684, W - 48, 100))
    rect(out, strip, PANEL, EDGE, 2, NOART)
    sliced(out, strip, tex(HB + 'square_frame'), 24, g=ART)
    label(out, sub(strip, 22, 20, 200, 10), 2, DIM, text='MODULE')
    label(out, sub(strip, 22, 48, None, 30, right=22), 2, TEXT, bind_text='mcd.state', wrap=True, lines=2)


TAB_L_Y, TAB_P_Y = 992, 1532
MAP_Y, MAP_W, MAP_H = 72, 1240, 900     # the map picture: native/modules/mcd_mapview.h kImgW x kImgH, drawn 1:1


def tab_bar(out, active):
    names = [('dock', 'HUD', 'go.dock'), ('map', 'MAP', 'go.map'), ('diag', 'DIAGNOSTICS', 'go.diag')]
    for i, (pid, name, act) in enumerate(names):
        r = both((24 + 400 * i, TAB_L_Y, 384, 64), (24 + 400 * i, TAB_P_Y, 384, 64))
        on = pid == active
        d = {'type': 'button', 'text': name, 'text_scale': 4, 'align': 'center', 'border': 3,
             'bg': TAB_ON if on else TAB_OFF, 'color': GOLD if on else DIM, 'text_center_h': 64}
        if not on:
            d['on_tap'] = act
        _emit(out, d, r)


ZOOM_NAMES = ('WHOLE', 'FAR', 'NORMAL', 'CLOSE')
ZOOM_SCALES = ('1 PX 2 M', '1 PX 1 M', '1 PX 50 CM', '1 PX 25 CM')


def zoom_controls(out):
    """0.0.24: "-" and "+" (64 x 64 px, the whole strip height, the validator's smallest tap target) with the level's name and scale between them, at the right of the title strip. The level is the persisted flag mcd.map_zoom
    (a flag holds any integer: mod_manifest.cpp:2142); "+" is closer (the level + 1). A tap sets the flag to the neighbouring level through one action per target (zoom.to.N:
    a flag action with a "value"), and each button exists once per level it can be tapped at, gated on hud.map.zoom. At the end of the range the button is drawn dim and has no tap."""
    lk = 'hud.map.zoom'
    xm, xl, xp = 1000, 1068, 1152
    for lvl in range(4):
        g = keep(lk, lvl)
        label(out, same(xl, 14, 84, 10), 2, GOLD, text=ZOOM_NAMES[lvl], align='center', g=g)
        label(out, same(xl, 36, 84, 10), 1, DIM, text=ZOOM_SCALES[lvl], align='center', g=g)
        for x, text, to in ((xm, '-', lvl - 1), (xp, '+', lvl + 1)):
            ok = 0 <= to < 4
            d = {'type': 'button', 'text': text, 'text_scale': 4, 'align': 'center', 'border': 3, 'bg': TAB_ON if ok else TAB_OFF,
                 'color': GOLD if ok else EDGE_DK, 'text_center_h': 64}
            if ok:
                d['on_tap'] = 'zoom.to.%d' % to
            _emit(out, d, same(x, 0, 64, 64), g)


def page_map():
    """0.0.21: the map tab. One picture the module draws (native/modules/mcd_mapview.cpp) and serves under a key named by revision ("module:mcd:map:<n>"): the page keeps the
    last picture while a new one is decoded (src_hold). Text above it: the status, the chest and secret counters, the world. Nothing of the game is in the package."""
    w = []
    rect(w, both((0, 0, W, H), (0, 0, PW, PH)), BG)
    rect(w, both((0, 0, W, 64), (0, 0, PW, 64)), PLATE)
    rect(w, both((0, 60, W, 4), (0, 60, PW, 4)), EDGE_DK)
    label(w, same(24, 22, 200, 20), 4, GOLD, text='MAP', shadow=True)
    label(w, same(150, 26, 330, 14), 2, TEXT, bind_text='mcd.map.counts')
    label(w, same(490, 26, 480, 14), 2, DIM, bind_text='mcd.map.status', align='right')
    zoom_controls(w)
    image(w, same(0, MAP_Y, MAP_W, MAP_H), src_bind='mcd.map.img')
    label(w, same(24, MAP_Y + MAP_H + 6, 1192, 10), 2, DIM, bind_text='mcd.map.world')
    tab_bar(w, 'map')
    return w


def page_dock():
    w = []
    rect(w, both((0, 0, W, H), (0, 0, PW, PH)), BG)
    dock(w)
    hero_panel(w)
    tab_bar(w, 'dock')
    return w


# ---- diagnostics: a single column, full width. Rows are at the same y on both canvases; only widths differ.
def full(y, h, dx=0, w=None):
    return both((24 + dx, y, (W - 48 - dx) if w is None else w, h), (24 + dx, y, (PW - 48 - dx) if w is None else w, h))


def page_diag():
    w = []
    rect(w, both((0, 0, W, H), (0, 0, PW, PH)), BG)
    rect(w, both((0, 0, W, 64), (0, 0, PW, 64)), PLATE)
    rect(w, both((0, 60, W, 4), (0, 60, PW, 4)), EDGE_DK)
    label(w, same(24, 22, 400, 20), 4, GOLD, text='DIAGNOSTICS', shadow=True)
    label(w, both((520, 28, 696, 10), (520, 28, 536, 10)), 2, DIM, text='READ THIS PAGE ON THE FIRST DEVICE RUN', align='right')
    cap_x = 170

    def cap(y, text):
        label(w, same(24, y, 140, 10), 2, DIM, text=text)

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
        label(w, same(cap_x, 498 + 16 * i, 160, 10), 2, DIM, text=n.upper())
        label(w, full(498 + 16 * i, 14, cap_x + 100 - 24), 2, TEXT, bind_text='mcd.%s.icon.diag' % n, wrap=True, lines=1)

    rect(w, both((24, 566, W - 48, 2), (24, 566, PW - 48, 2)), EDGE_DK)
    label(w, same(24, 570, 200, 10), 2, DIM, text='VALUE')
    label(w, same(280, 570, 300, 10), 2, DIM, text='READ FROM CLASS.PROPERTY')
    for i, k in enumerate(CANDIDATES):
        y = 590 + 30 * i
        label(w, same(24, y, 200, 14), 2, TEXT, text=k.upper().replace('_', ' '))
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
        d = {'type': 'button', 'text': text, 'text_scale': 2, 'align': 'center', 'border': 3, 'bg': PANEL, 'color': col,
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
        'mcd_icon_px': box(0, 0, 88, 88).l[2],      # icons are served at the page size of the 88 px icon box: drawn 1:1
        'mcd_hide_stage': HIDE_STAGE,               # the dock hider's stage (mcd_hide.h): 2 shipped (root visibility and plate), 1 root visibility only, 0 log only
        **({'mcd_hide_neutral': HIDE_NEUTRAL} if HIDE_NEUTRAL else {}),
        **({'mcd_map_probe': 1} if MAP_PROBE else {}),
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
