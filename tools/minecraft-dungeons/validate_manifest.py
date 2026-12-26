#!/usr/bin/env python3
"""validate_manifest.py [--parser <mod_manifest.cpp>] [<manifest.json>] [--print-keys]

There is no schema and no shipped manifest validator in eden-duo-companions (PACKAGE_FORMAT.md section 5: "Treat the C++
parser as authoritative"; the validators under tools/ are per package). This script is the stand-in for this package:
it parses the manifest and checks it against the host's parser source (mod_manifest.cpp and neighbours), so a
key the parser would ignore, a widget type that would silently become a label, or an action kind that would be dropped
is an error here. It does NOT run the C++ parser.

Checks:
  1. JSON parses; top-level keys, widget keys and action keys are all read somewhere in the parser (file:line given).
  2. widget types and action kinds are accepted ones (file:line given); button tokens parse (ParseButton).
  3. the keys whose wrong JSON type makes the parser throw (and drop the whole package) have the right type.
  4. every referenced name resolves: a derived value, a key the module publishes today, a key the module must add, a
     host value, or an @flag:. Derived expressions are parsed with the grammar of mod_expr.h; no cycles.
  5. pages, page actions and tap actions exist; every rect has four numbers; rects (and rect_alt) fit their canvas.
  6. static text uses only glyphs of the built-in font (mod_ui_text.cpp Glyph); nothing animates (no anim, pulse, spin,
     shake, rise, repeat); tap targets are at least 64 logical px.
Exit status 0 = no errors.
"""
import json
import os
import re
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)

args = sys.argv[1:]
PARSER = None
if '--parser' in args:
    i = args.index('--parser')
    PARSER = args[i + 1]
    del args[i:i + 2]
PRINT_KEYS = '--print-keys' in args
args = [a for a in args if not a.startswith('--')]
MANIFEST = args[0] if args else os.path.join(os.path.dirname(os.path.dirname(HERE)), 'packages', 'MinecraftDungeons', 'dualscreen', 'manifest.json')
PARSER = PARSER or os.environ.get('PEANUTS_MOD_MANIFEST')

errors, warns, notes = [], [], []


def err(m):
    errors.append(m)


def warn(m):
    warns.append(m)


def note(m):
    notes.append(m)


# ------------------------------------------------------------------------------------------------ parser source
class Src:
    def __init__(self, path):
        with open(path, encoding='utf-8') as f:
            self.lines = f.read().split('\n')
        self.name = os.path.basename(path)

    def find(self, pattern, start=0):
        rx = re.compile(pattern)
        for i in range(start, len(self.lines)):
            if rx.search(self.lines[i]):
                return i + 1
        return None

    def literals(self, a, b):
        """First line each "key" string literal appears on in lines a..b (1-based, inclusive)."""
        out = {}
        for i in range(a - 1, min(b, len(self.lines))):
            for m in re.finditer(r'"([A-Za-z_][A-Za-z0-9_]*)"', self.lines[i]):
                out.setdefault(m.group(1), i + 1)
        return out


# Fallbacks used when the parser source is not given; they are the snapshot of the runtime's mod_manifest.cpp
# (Eden Duo v1.4.0, runtime 25) read on 2026-12-07.
WIDGET_TYPES = {'rect': 184, 'value': 186, 'bar': 188, 'button': 190, 'pips': 192, 'image': 194, 'map': 196,
                'chart': 198, 'label': 0}
ACTION_KINDS = {'write': 2237, 'slot_write': 2244, 'map_select': 2258, 'button': 2265, 'call': 2301, 'module': 2319,
                'sequence': 2328, 'page': 2331, 'flag': 2361, 'set_value': 2361, 'view_reset': 2376,
                'view_zoom_step': 2379}
BUTTONS = {'A', 'B', 'X', 'Y', 'L', 'R', 'ZL', 'ZR', 'Plus', 'Minus', 'DUp', 'DDown', 'DLeft', 'DRight', 'L3', 'R3',
           'StickL', 'StickR'}
WIDGET_KEYS, TOP_KEYS, ACTION_KEYS = {}, {}, {}
if PARSER and os.path.isfile(PARSER):
    src = Src(PARSER)
    a = src.find(r'WidgetType ParseWidgetType')
    WIDGET_TYPES = {}
    for i in range(a, a + 20):
        m = re.search(r'text == "(\w+)"', src.lines[i - 1])
        if m:
            WIDGET_TYPES[m.group(1)] = i
    WIDGET_TYPES['label'] = a + 17          # the fall-through return Label (unknown type -> label)
    k0 = src.find(r'const auto kind = a\.value\("kind"')
    ACTION_KINDS = {}
    for i in range(k0, k0 + 160):
        for m in re.finditer(r'kind == "(\w+)"', src.lines[i - 1]):
            ACTION_KINDS.setdefault(m.group(1), i)
    w0 = src.find(r'widget\.type = ParseWidgetType')
    w1 = src.find(r'if \(json\.contains\("flags"\)\)', w0)
    WIDGET_KEYS = src.literals(w0, w1)
    for sec in (r'ParseImageStyleKeys', r'ParseWidgetAnim'):
        s = src.find(r'^\S.*\b' + sec + r'\(') or src.find(sec)
        if s:
            for k, v in src.literals(s, s + 70).items():
                WIDGET_KEYS.setdefault(k, v)
    t0 = src.find(r'^void ParseManifestJson')
    t1 = src.find(r'^void |^Manifest |^bool |^std::', t0 + 1) or (t0 + 900)
    TOP_KEYS = src.literals(t0, t1)
    ACTION_KEYS = src.literals(k0 - 4, k0 + 175)
    bt = src.find(r'ParseButton\(const std::string')
    note('parser: %s (%d lines)' % (src.name, len(src.lines)))
else:
    note('parser source not given: using the embedded snapshot of the accepted types and kinds; key checks limited')

ACTION_PARSER_KEYS = {'kind', 'enabled_bind', 'haptic', 'button', 'frames', 'repeat', 'counter', 'target', 'modulo',
                      'delta', 'button_neg', 'gap', 'hold_map', 'page', 'transition', 'duration_ms', 'easing', 'shadow',
                      'origin', 'flag', 'value', 'cycle', 'action', 'argument', 'view', 'factor'}

# ------------------------------------------------------------------------------------------------ the manifest
with open(MANIFEST, encoding='utf-8') as f:
    raw = f.read()
try:
    M = json.loads(raw)
except json.JSONDecodeError as e:
    print('FAIL: JSON does not parse:', e)
    sys.exit(1)
note('manifest: %s (%d bytes, %d characters of JSON parsed)' % (os.path.basename(MANIFEST), len(raw.encode()), len(raw)))
if len(raw.encode()) > 4 * 1024 * 1024:
    err('manifest.json over 4 MiB (installer limit)')

import gen_manifest as G  # noqa: E402  (names the module publishes; the same constants the generator uses)

TODAY, MUST_ADD = set(G.MODULE_TODAY), set(G.MODULE_MUST_ADD)
HOST = set(G.HOST_KEYS)

# -- top level
if M.get('format') != 1:
    err('format must be 1')
if not re.fullmatch(r'[0-9A-F]{16}', M.get('title_id', '')):
    err('title_id must be 16 upper-case hex digits')
mod = M.get('module', {})
if mod.get('abi') != 1:
    err('module.abi must be 1')
for b in mod.get('build_ids', []):
    if not re.fullmatch(r'[0-9A-F]{16}|[0-9A-F]{64}', b):
        err('module.build_ids entry %r is not 16 or 64 upper-case hex digits' % b)
if not mod.get('build_ids'):
    err('module.build_ids is empty')
if M.get('requires_module') and 'module' not in M:
    err('requires_module without module')
for k in M:
    if TOP_KEYS and k not in TOP_KEYS and not k.startswith('_') and k not in ('module', 'title_id', 'mcd_discover',
                                                                             'module_outputs', 'requires_module', 'mcd_icon_px',
                                                                             'mcd_hide_stage', 'mcd_hide_bg_class', 'mcd_hide_neutral', 'mcd_sample_hz', 'mcd_map_probe', 'mcd_map', 'mcd_load_screen'):
        warn('top-level key %r is not read by ParseManifestJson (ignored)' % k)
for k in ('canvas_w', 'canvas_h'):
    if not isinstance(M.get(k), int):
        err('%s must be an integer' % k)
ca = M.get('canvas_alt')
if ca is not None and not (isinstance(ca, dict) and ca.get('w') and ca.get('h')):
    err('canvas_alt needs w and h')
# 0.0.5 has no portrait canvas: the portrait checks then run against the landscape one
CANV = {'l': (M['canvas_w'], M['canvas_h']), 'p': (ca['w'], ca['h']) if ca else (M['canvas_w'], M['canvas_h'])}
if M.get('nav') is not False and 'nav' in M and not isinstance(M['nav'], (bool, dict)):
    err('nav must be a bool or an object')
if not isinstance(M.get('persist_flags', []), list):
    err('persist_flags must be an array')
for k, v in M.get('flags', {}).items():
    if not isinstance(v, (bool, int)):
        err('flag %s must be bool or number' % k)

# -- 0.0.6: the dock hider's switch and stage. The module reads the WHOLE manifest as its config_json (mod_module_host.cpp create),
# the persisted flag through get_i64("@flag:...") (mod_module_host.cpp:392), the screen through "__aux_present" (:378) and the page
# through "__page" (:442); with the screen hidden it is ticked only when it asks for it (:582: manifest module_tick_hidden wins).
HIDE_FLAG = 'mcd.hide_dock'
HIDE_ACTION = 'hide.toggle'
HS = M.get('mcd_hide_stage', 0)
if 'mcd_map_probe' in M:  # 0.0.19: the map probe variant reads and logs only; it must not be combined with any write stage
    if M['mcd_map_probe'] != 1 or isinstance(M['mcd_map_probe'], bool):
        err('mcd_map_probe must be the integer 1 (omit the key to switch the probe off)')
    if HS != 0:
        err('the map probe variant must have mcd_hide_stage 0 (it writes nothing at all)')
    if len(re.findall(r'"mcd_map_probe"', raw)) != 1:
        err('"mcd_map_probe" must appear exactly once in the manifest text')
if isinstance(HS, bool) or HS not in (0, 1, 2):
    err('mcd_hide_stage must be the integer 0, 1 or 2 (the module reads one digit and uses 0 for anything else; mcd_hide.cpp ParseConfig)')
if len(re.findall(r'"mcd_hide_stage"', raw)) != 1:
    err('"mcd_hide_stage" must appear exactly once in the manifest text (the module reads the first one)')
if M.get('flags', {}).get(HIDE_FLAG) not in (0, False):
    err('flag %s must start at 0 (the switch is off by default; mod_manifest.cpp:2141 reads the initial value)' % HIDE_FLAG)
# -- 0.0.24: the map's zoom level. One persisted integer flag (0 whole level, 1 far, 2 normal = the default, 3 close); one flag action per level sets it with a "value"
# (mod_manifest.cpp:2365 reads an integer value, mod_actions.cpp:805 sets it); the module reads it through get_i64("@flag:mcd.map_zoom").
ZOOM_FLAG = 'mcd.map_zoom'
if M.get('flags', {}).get(ZOOM_FLAG) != 2 or isinstance(M.get('flags', {}).get(ZOOM_FLAG), bool):
    err('flag %s must start at the integer 2 (the normal zoom)' % ZOOM_FLAG)
if ZOOM_FLAG not in M.get('persist_flags', []):
    err('flag %s must be in persist_flags (the level is kept across launches)' % ZOOM_FLAG)
for n in range(4):
    za = M.get('actions', {}).get('zoom.to.%d' % n)
    if not za or za.get('kind') != 'flag' or za.get('flag') != ZOOM_FLAG or za.get('value') != n or isinstance(za.get('value'), bool):
        err('action zoom.to.%d must be a flag action on %s with the integer value %d' % (n, ZOOM_FLAG, n))
if not any(d.get('name') == 'hud.map.zoom' for d in M.get('derived', [])):
    err('derived value hud.map.zoom (the clamped level the zoom buttons are gated on) is missing')
# 0.0.17: the words of the switch. The status word LOG ONLY belongs to the log-only variant (stage 0) only; the other builds show HIDING, OFF, WAITING, STOPPED or UNAVAILABLE.
if HS == 0 and '"Log only"' not in raw:          # 0.0.34: sentence case (the page face has lower case)
    err('the log-only variant (mcd_hide_stage 0) must carry the status word LOG ONLY')
if HS != 0 and '"Log only"' in raw:
    err('a build with the hider enabled (mcd_hide_stage %s) must not carry the status word LOG ONLY' % HS)
if HS != 0:
    for w in ('"Hiding"', '"Off"', '"Waiting"', '"Stopped"', '"Unavailable"'):
        if w not in raw:
            err('the switch status word %s is missing' % w)
if HIDE_FLAG not in M.get('persist_flags', []):
    err('flag %s must be in persist_flags (mod_manifest.cpp:2148: restored at load, saved on a change)' % HIDE_FLAG)
ha = M.get('actions', {}).get(HIDE_ACTION)
if not ha or ha.get('kind') != 'flag' or ha.get('flag') != HIDE_FLAG:
    err('action %s must be a flag action on %s (mod_manifest.cpp:2361)' % (HIDE_ACTION, HIDE_FLAG))
elif 'value' in ha or 'cycle' in ha:
    err('action %s must have no value and no cycle, so a tap toggles (mod_actions.cpp:796-812)' % HIDE_ACTION)
if M.get('module_tick_hidden') is False:
    err('module_tick_hidden must not be false: the hider restores the game while the second screen is hidden (mod_manifest.cpp:1522, mod_module_host.cpp:582)')
if not any(w.get('on_tap') == HIDE_ACTION for p in M.get('pages', []) if p.get('id') == 'dock' for w in p.get('widgets', [])):
    err('the dock page has no tap target for %s' % HIDE_ACTION)
if any(w.get('on_tap') == HIDE_ACTION for p in M.get('pages', []) if p.get('id') != 'dock' for w in p.get('widgets', [])):
    err('%s is tapped on a page other than the dock page' % HIDE_ACTION)
if not M.get('pages'):
    err('manifest has no pages')

# -- 0.0.21: the map tab. One page "map", an image bound to the text the module publishes, a tab button on every page that reaches it, and the page ids the buttons name.
_pages = {p.get('id'): p for p in M.get('pages', [])}
if 'map' not in _pages:
    err('the map page is missing')
else:
    _imgs = [w for w in _pages['map'].get('widgets', []) if w.get('type') == 'image' and w.get('src_bind') == 'mcd.map.img']
    if len(_imgs) != 1:
        err('the map page needs exactly one image bound to mcd.map.img (has %d)' % len(_imgs))
    elif _imgs[0].get('rect', [0, 0, 0, 0])[2:] != [1144, 764]:
        err('the map image must be 1144 x 764, the size the module draws (mcd_mapview.h kImgW x kImgH); it is %s' % _imgs[0].get('rect'))
    if any('src' in w and not str(w['src']).startswith('module:mcd:') for w in _pages['map'].get('widgets', []) if w.get('type') == 'image'):   # 0.0.29: the frames are module keys (served from the player's files), never a file
        err('the map page names an image file: the package carries no pictures')
    for _pid, _pg in _pages.items():
        _taps = {w.get('on_tap') for w in _pg.get('widgets', []) if w.get('type') == 'button'}
        _need = {'go.dock', 'go.map', 'go.diag'} - {'go.' + _pid}
        if _taps & {'go.dock', 'go.map', 'go.diag'} != _need and _pid in ('dock', 'map', 'diag'):
            err('page %s: its tab buttons must reach the other two pages (has %s)' % (_pid, sorted(_taps)))
    for _a in ('go.dock', 'go.map', 'go.diag'):
        if M.get('actions', {}).get(_a, {}).get('page') != _a[3:]:
            err('action %s must open the page %s' % (_a, _a[3:]))
if 'mcd_load_screen' in M and M['mcd_load_screen'] not in (0, 1):
    err('mcd_load_screen must be 0 or 1 (omit it for the default, 1)')
if 'mcd_map' in M and M['mcd_map'] not in (0, 1):
    err('mcd_map must be 0 or 1 (omit it for the default, 1)')

# -- derived values: names, expression grammar (mod_expr.h)
FUNCS = {'min': (2, 99), 'max': (2, 99), 'abs': (1, 1), 'floor': (1, 1), 'ceil': (1, 1), 'round': (1, 1),
         'clamp': (3, 3)}
TOK = re.compile(r'\s*(?:(\d+\.?\d*(?:[eE][+-]?\d+)?|\.\d+|0[xX][0-9A-Fa-f]+)|(@[A-Za-z0-9_.:]*|[A-Za-z_][A-Za-z0-9_.]*)'
                 r"|'([^']*)'|(\|\||&&|==|!=|<=|>=|[<>+\-*/%!?:(),]))")


class ExprError(Exception):
    pass


def tokenize(s):
    pos, out = 0, []
    while pos < len(s):
        if s[pos:].strip() == '':
            break
        m = TOK.match(s, pos)
        if not m:
            raise ExprError('bad character at %d: %r' % (pos, s[pos:pos + 8]))
        pos = m.end()
        if m.group(1) is not None:
            out.append(('num', m.group(1)))
        elif m.group(2) is not None:
            out.append(('name', m.group(2)))
        elif m.group(3) is not None:
            out.append(('name', m.group(3)))
        else:
            out.append(('op', m.group(4)))
    return out


def parse_expr(s):
    toks = tokenize(s)
    names = []
    i = [0]

    def peek():
        return toks[i[0]] if i[0] < len(toks) else ('end', '')

    def eat(v=None):
        t = peek()
        if v is not None and t[1] != v:
            raise ExprError('expected %r, got %r' % (v, t[1]))
        i[0] += 1
        return t

    def primary():
        t = peek()
        if t[0] == 'num':
            eat()
        elif t[0] == 'name':
            eat()
            if peek()[1] == '(':
                if t[1] not in FUNCS:
                    raise ExprError('unknown function %r' % t[1])
                eat('(')
                n = 1
                expr()
                while peek()[1] == ',':
                    eat(',')
                    expr()
                    n += 1
                eat(')')
                lo, hi = FUNCS[t[1]]
                if not lo <= n <= hi:
                    raise ExprError('%s takes %d..%d arguments, got %d' % (t[1], lo, hi, n))
            else:
                names.append(t[1])
        elif t[1] == '(':
            eat('(')
            expr()
            eat(')')
        else:
            raise ExprError('unexpected %r' % (t[1],))

    def unary():
        if peek()[1] in ('!', '-', '+'):
            eat()
            unary()
        else:
            primary()

    def binary(sub, ops):
        sub()
        while peek()[0] == 'op' and peek()[1] in ops:
            eat()
            sub()

    def mul():
        binary(unary, ('*', '/', '%'))

    def add():
        binary(mul, ('+', '-'))

    def rel():
        binary(add, ('<', '<=', '>', '>='))

    def eq():
        binary(rel, ('==', '!='))

    def and_():
        binary(eq, ('&&',))

    def or_():
        binary(and_, ('||',))

    def expr():
        or_()
        if peek()[1] == '?':
            eat('?')
            expr()
            eat(':')
            expr()

    expr()
    if i[0] != len(toks):
        raise ExprError('trailing %r' % (peek()[1],))
    return names


DERIVED = {}
for d in M.get('derived', []):
    n = d.get('name')
    if not isinstance(n, str) or not n:
        err('derived entry without a name: %r' % d)
        continue
    if n in DERIVED:
        err('derived %s defined twice' % n)
    if 'expr' not in d:
        err('derived %s has no expr' % n)
    DERIVED[n] = d


def classify(name):
    if name.startswith('@flag:'):
        return 'flag' if name[6:] in M.get('flags', {}) else None
    if name in DERIVED:
        return 'derived'
    if name in TODAY:
        return 'today'
    if name in MUST_ADD:
        return 'must-add'
    if name in HOST:
        return 'host'
    return None


USED = {}      # name -> class
deps = {}
for n, d in DERIVED.items():
    try:
        names = parse_expr(d['expr'])
    except ExprError as e:
        err('derived %s: expression error: %s  [%s]' % (n, e, d['expr']))
        continue
    deps[n] = set(names)
    for r in names:
        c = classify(r)
        if c is None:
            err('derived %s reads %r, which nothing defines or publishes' % (n, r))
        else:
            USED[r] = c
# cycles
state = {}


def visit(n, path):
    if state.get(n) == 1:
        err('derived cycle: ' + ' -> '.join(path + [n]))
        return
    if state.get(n) == 2:
        return
    state[n] = 1
    for r in deps.get(n, ()):
        if r in DERIVED:
            visit(r, path + [n])
    state[n] = 2


for n in list(deps):
    visit(n, [])

# -- actions
ACTIONS = M.get('actions', {})
PAGE_IDS = {p.get('id') for p in M.get('pages', [])}
KINDS_USED = {}
for name, a in ACTIONS.items():
    kind = a.get('kind')
    if kind not in ACTION_KINDS:
        err('action %s: kind %r is not accepted (would be dropped silently)' % (name, kind))
        continue
    KINDS_USED.setdefault(kind, []).append(name)
    if kind in ('call', 'sequence'):
        err('action %s: %s does nothing on this host' % (name, kind))
    for k in a:
        if k not in ACTION_PARSER_KEYS:
            warn('action %s: key %r is not an action key' % (name, k))
    if kind == 'button':
        for tok in re.split(r'(?<![A-Z])\+(?=[A-Za-z])', a.get('button', '')):
            if tok not in BUTTONS:
                err('action %s: button token %r not accepted by ParseButton' % (name, tok))
        if not isinstance(a.get('frames', 4), int) or a.get('frames', 4) < 1:
            err('action %s: frames must be a positive integer' % name)
    if kind == 'page' and a.get('page') not in PAGE_IDS:
        err('action %s: page %r does not exist' % (name, a.get('page')))
    if kind == 'flag' and a.get('flag') not in M.get('flags', {}):
        err('action %s: flag %r has no initial value in flags' % (name, a.get('flag')))
    if 'enabled_bind' in a:
        r = a['enabled_bind'].lstrip('!')
        c = classify(r)
        if c is None:
            err('action %s: enabled_bind %r unresolved' % (name, r))
        else:
            USED[r] = c

# -- pages and widgets
GLYPHS = set('ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789:-./%+, ')
BAD_KEYS = {'anim', 'pulse', 'spin', 'shake', 'rise', 'repeat', 'repeat_bind', 'on_hold', 'pan_zoom'}
BIND_KEYS = ('bind', 'max_bind', 'bind_text', 'need_bind', 'hide_bind', 'fill_bind', 'x_bind', 'y_bind', 'text_bind')
TYPES_USED = {}
KEYS_USED = {}
per_page = {}
tap_sizes = []
INT_KEYS = ('text_scale', 'keep_min', 'keep_max', 'frame', 'border', 'gap', 'max_lines', 'wrap_width', 'wrap_width_alt',
            'text_center_h', 'text_min_scale', 'max', 'div', 'hide_eq', 'pad')


def check_rect(where, r, canvas):
    if not (isinstance(r, list) and len(r) == 4 and all(isinstance(v, int) for v in r)):
        err('%s: rect must be 4 integers: %r' % (where, r))
        return
    cw, ch = CANV[canvas]
    x, y, w, h = r
    if w < 0 or h < 0 or x < 0 or y < 0 or x + w > cw or y + h > ch:
        err('%s: rect %r outside the %s canvas %dx%d' % (where, r, 'landscape' if canvas == 'l' else 'portrait', cw, ch))


for page in M.get('pages', []):
    pid = page.get('id')
    ws = page.get('widgets', [])
    per_page[pid] = len(ws)
    for n, w in enumerate(ws):
        where = 'page %s widget %d' % (pid, n)
        t = w.get('type', 'label')
        if t not in WIDGET_TYPES:
            err('%s: type %r is not accepted (would become a label silently)' % (where, t))
        TYPES_USED.setdefault(t, 0)
        TYPES_USED[t] += 1
        for k in w:
            KEYS_USED.setdefault(k, 0)
            KEYS_USED[k] += 1
            if k in BAD_KEYS:
                err('%s: key %r would animate or is not allowed in this package' % (where, k))
            if WIDGET_KEYS and k not in WIDGET_KEYS and k not in ('type',):
                err('%s: key %r is not read by the widget parser (ignored)' % (where, k))
        for k in INT_KEYS:
            if k in w and not isinstance(w[k], int):
                err('%s: %s must be an integer (a wrong type makes the parser throw)' % (where, k))
        if 'hide_eq' in w and not isinstance(w['hide_eq'], int):
            err('%s: hide_eq must be an integer' % where)
        check_rect(where, w.get('rect'), 'l')
        check_rect(where, w.get('rect_alt', w.get('rect')), 'p')
        for k in BIND_KEYS:
            if k in w:
                r = w[k].lstrip('!')
                c = classify(r)
                if c is None:
                    err('%s: %s=%r resolves to nothing' % (where, k, r))
                else:
                    USED[r] = c
        if 'text' in w and t in ('label', 'value', 'button'):
            bad = sorted({ch for ch in w['text'] if ch not in GLYPHS})
            if bad:
                err('%s: text %r has glyphs the built-in font cannot draw: %s' % (where, w['text'], ''.join(bad)))
        if w.get('on_tap'):
            if w['on_tap'] not in ACTIONS:
                err('%s: on_tap %r is not an action' % (where, w['on_tap']))
            else:
                for canvas, r in (('l', w['rect']), ('p', w.get('rect_alt', w['rect']))):
                    tap_sizes.append((min(r[2], r[3]), w['on_tap'], canvas, pid))
        if t == 'pips' and ('max' not in w and 'max_bind' not in w):
            warn('%s: pips without max' % where)

for size, name, canvas, pid in tap_sizes:
    if size < 64:
        err('tap target %s on %s (%s canvas) is only %d px' % (name, pid, canvas, size))
tmin = min((s for s, *_ in tap_sizes), default=0)

# -- assets. The package ships NONE: every picture and the font are "module:mcd:..." keys the module serves from the player's own
# game files at run time (native/modules/mcd_art.h). So: only that prefix, only keys of the module's grammar, nothing else.
#   font        mod_manifest.cpp:1495  (font_metrics_src; read through the module's load_data: module:mcd:font)
#   font_atlas  mod_manifest.cpp:1496  ("{p}" is the page number; served by load_image, mod_assets.cpp:544)
#   font_page_h mod_manifest.cpp:1497
#   src         mod_manifest.cpp:1608  a static key; src_bind 1615: a text point whose value must start with "module:" (mod_ui.cpp:186)
#   image       mod_manifest.cpp:830   the filled part of a bar
#   tint        mod_manifest.cpp:794   fill 806 / slice 810 / fill_dir 823
MCD_TEX = re.compile(r'^module:mcd:tex:[A-Za-z0-9_/.\-]+(:m\d{1,2}|:s\d{1,4}x\d{1,4})?(:g\d{1,3})?$')
MCD_CROP = re.compile(r'^module:mcd:crop:[A-Za-z0-9_/.\-]+(:\d{1,4}){4}(:\d{1,4}:\d{1,4})?(:g\d{1,3})?$')
MCD_PAGE = re.compile(r'^module:mcd:fontpage:(\{p\}|\d)$')
MCD_TITLE = re.compile(r'^module:mcd:title:[0-3]$')           # 0.0.34: the page titles in MinecraftTen (0.0.44: 3 = LOADING)
MCD_LOAD = re.compile(r'^module:mcd:load:scene:(\d{1,2})$')     # 0.0.44: the loading screen's frames, drawn by the module from code (mcd_loading_art.h kFrames = 72)
ART_KEYS = []


def check_key(where, k, rect=None, slice_=False):
    if not isinstance(k, str) or not k.startswith('module:mcd:'):
        err('%s: asset key %r is not a module:mcd: key (the package ships no art)' % (where, k))
        return
    if len(k) > 300:
        err('%s: key longer than the module accepts (300)' % where)
    ART_KEYS.append(k)
    if not (MCD_TEX.match(k) or MCD_CROP.match(k) or MCD_TITLE.match(k)):
        err('%s: key %r is not in the module grammar (mcd_art.h)' % (where, k))
        return
    gm = re.search(r':g(\d+)$', k)
    if gm and not 1 <= int(gm.group(1)) <= 100:
        err('%s: grey percent %s is outside 1..100' % (where, gm.group(1)))
    k0 = re.sub(r':g\d+$', '', k)                      # the grey suffix does not change the size
    m = re.search(r':s(\d+)x(\d+)$', k0)
    m2 = re.search(r':(\d+):(\d+)$', k0) if ':crop:' in k0 and k0.count(':') == 9 else None
    sized = m or m2
    if sized and rect and not slice_:
        # since 0.0.5 the page draws every picture 1:1: a key whose size differs from its rect is an error
        if (int(sized.group(1)), int(sized.group(2))) != (rect['rect'][2], rect['rect'][3]):
            err('%s: key size %sx%s differs from the rect %dx%d (the picture must be drawn 1:1)'
                % (where, sized.group(1), sized.group(2), rect['rect'][2], rect['rect'][3]))
    elif not sized and rect and not slice_ and (':m' in k0.split(':', 3)[-1] or ':crop:' in k0):
        warn('%s: key %r has no output size: the runtime rescales it with nearest' % (where, k))


for pg in M['pages']:
    for n, w in enumerate(pg['widgets']):
        where = 'page %s widget %d' % (pg['id'], n)
        if 'src' in w:
            check_key(where, w['src'], w, w.get('fill') == 'slice')
        if 'image' in w:
            check_key(where, w['image'], w, w.get('fill') == 'slice')
        if 'src_bind' in w:
            nm = w['src_bind']
            if not (re.match(r'^mcd\.(art[123]|potion)\.icon(_g)?$', nm) or nm in ('mcd.map.img', 'mcd.load.frame', 'mcd.arrow.sp_s', 'mcd.arrow.sp_m', 'mcd.arrow.sp_l')):
                err('%s: src_bind %r is not an icon key the module publishes' % (where, nm))
            if w.get('tint') != '#FFFFFFFF':
                warn('%s: an image without tint #FFFFFFFF takes the slow tint path' % where)
        if w.get('type') == 'image' and w.get('tint') != '#FFFFFFFF':
            warn('%s: image tint is not white: the plain fast blit is lost' % where)
if M.get('font') != 'module:mcd:font':
    err('font must be module:mcd:font (the module answers load_data for it)')
if not MCD_PAGE.match(M.get('font_atlas', '')):
    err('font_atlas must be module:mcd:fontpage:{p}')
if M.get('font_page_h') != 512:
    err('font_page_h must be 512 (the module serves 512 x 512 pages)')
for k in ('sprite_map',):
    if k in M or any(k in w for p in M['pages'] for w in p['widgets']):
        err('%r present: not used by this package' % k)
# 0.0.44: "preload" is allowed for exactly the loading screen's pictures: its 72 frames, the title LOADING and the game logo (a crop key: the player's own file, read at run time), nothing else
pre = M.get('preload')
if any('preload' in w for p in M['pages'] for w in p['widgets']):
    err("'preload' is a manifest key, not a widget key")
if pre is not None:
    want = ['module:mcd:load:scene:%d' % k for k in range(72)] + ['module:mcd:title:3', 'module:mcd:crop:UI/Materials/Menu/logo_mainscreen:0:0:961:241:480:120']
    if pre != want:
        err("'preload' must be the 72 loading frames, module:mcd:title:3 and the logo crop (got %d entries)" % len(pre))
    if M.get('mcd_load_screen') != 1:
        err("'preload' without \"mcd_load_screen\": 1")
if re.search(r'"(file|romfs|base|aoc|user|sysfont|composite|map|icon):[A-Za-z0-9_/]', raw):
    err('a non-module asset source prefix appears in the manifest')
if re.search(r'[A-Za-z]:[\/]|/Users/|/home/', raw):
    err('a local path appears in the manifest')
# no embedded data
if re.search(r'data:[a-z]+/[a-z]+;base64|[A-Za-z0-9+/]{200,}={0,2}', raw):
    err('base64 / long encoded run in the manifest')
notes.append('art keys: %d (all module:mcd:, none shipped); distinct %d' % (len(ART_KEYS), len(set(ART_KEYS))))

# -- report
print('validate_manifest.py: %s' % os.path.relpath(MANIFEST))
for n in notes:
    print('  note:', n)
print('  pages: ' + ', '.join('%s=%d widgets' % kv for kv in per_page.items()) + '; derived values: %d; actions: %d' % (len(DERIVED), len(ACTIONS)))
print('  widget types used (parser line of the accepted type):')
for t, c in sorted(TYPES_USED.items()):
    print('    %-7s x%-4d mod_manifest.cpp:%s' % (t, c, WIDGET_TYPES.get(t, '?')))
print('  action kinds used:')
for k, names in sorted(KINDS_USED.items()):
    print('    %-7s x%-2d mod_manifest.cpp:%s  (%s)' % (k, len(names), ACTION_KINDS.get(k, '?'), ', '.join(names)))
if WIDGET_KEYS:
    print('  widget keys used (first parser line that reads each):')
    print('    ' + ', '.join('%s:%d' % (k, WIDGET_KEYS.get(k, 0)) for k in sorted(KEYS_USED) if k != 'type'))
print('  smallest tap target: %d px (logical, both canvases)' % tmin)
print('  dock hider: mcd_hide_stage %s (%s); flag %s default %s, persisted (mod_manifest.cpp:2141, 2148); action %s toggles (2361, mod_actions.cpp:796)'
      % (HS, 'log-only variant, writes nothing' if HS == 0 else ('hide enabled: root visibility fields' + (' and plate byte' if HS == 2 else '')) + ', writes game memory only with the switch on (default OFF)', HIDE_FLAG,
         M.get('flags', {}).get(HIDE_FLAG), HIDE_ACTION))
by = {}
for n, c in USED.items():
    by.setdefault(c, []).append(n)
print('  names read, by source:')
for c in ('today', 'must-add', 'host', 'flag', 'derived'):
    print('    %-8s %d' % (c, len(by.get(c, []))))
if PRINT_KEYS:
    for c in ('today', 'must-add', 'host', 'flag'):
        print('  [%s]' % c)
        for n in sorted(by.get(c, [])):
            print('    ' + n)
for w_ in warns:
    print('  WARN:', w_)
for e in errors:
    print('  ERROR:', e)
print('RESULT: %s (%d errors, %d warnings)' % ('FAIL' if errors else 'OK', len(errors), len(warns)))
sys.exit(1 if errors else 0)
