#!/usr/bin/env python3
"""Generates the Persona 4 Golden companion's pages (dualscreen/manifest.json, package.json) and the
plain shapes they use (dualscreen/img). Needs Pillow. No game file is read or shipped: portraits,
icons and the font come from the player's own romfs through the module at run time.

usage: gen_manifest.py [--check]
--check writes nothing: it exits 1 unless the committed JSON files and image names match (77 without Pillow)."""
import json, math, sys, tempfile
from pathlib import Path
try:
    from PIL import Image, ImageDraw, ImageFilter
except ImportError:
    print('Pillow is needed'); sys.exit(77)

ROOT = Path(__file__).resolve().parents[2]
PACKAGE = ROOT / 'packages/Persona4Golden'
CHECK = '--check' in sys.argv[1:]
SCRATCH = tempfile.TemporaryDirectory() if CHECK else None
OUT = Path(SCRATCH.name) if CHECK else PACKAGE
IMG = OUT / 'dualscreen/img'
TITLE = '010062B01525C000'
BUILD = '66B2B6D53549A6364A43F69E282E3882F4D7028E' + '0' * 24
VERSION = '1.0.1'
NAME = 'Persona 4 Golden live companion'
# Every page is laid out twice: 4:3 (Retroid Pocket Duo's lower screen) and 31:27 (AYN Thor's). The
# runtime picks by the pane's own shape: the 4:3 canvas is the default one, and `canvas_alt` with
# "narrow" takes over on a narrower pane. This way round needs runtime 25; `canvas_wide` needs 26.
WIDE, NARROW, H = 1440, 1240, 1080
W, E = WIDE, WIDE - NARROW # the canvas being laid out, and how much wider than 1240 it is

INK, WHITE, YELLOW, ORANGE, DARK = '#FF2B1B06', '#FFFFFFFF', '#FFFFD91A', '#FFF28C00', '#FF2B1B06'
CREAM, SOFT, GREY, RED = '#FFFFF6D0', '#FFE9D9A8', '#FFB8A67A', '#FFE2432A'
HP, SP, TRACK = '#FF45C8F0', '#FFF26AB0', '#FF54452A'
AFF = ['#00000000', '#FFFF6A4D', '#FF7FC4FF', '#FFE8E8E8', '#FFFFD91A', '#FF7BE07B', '#FF8E7E58']

# ---- shapes -------------------------------------------------------------------------------------
made = set()
def rgba(c):
    c = c.lstrip('#'); return tuple(int(c[i:i + 2], 16) for i in (2, 4, 6, 0))
def save(img, name):
    IMG.mkdir(parents=True, exist_ok=True); img.save(IMG / name, optimize=True); made.add(name); return 'file:img/' + name
def shape(w, h, r, color):
    name = f'r{w}x{h}_{r}_{color.lstrip("#").lower()}.png'
    if name in made or W != WIDE: return 'file:img/' + name
    m = Image.new('L', (w * 4, h * 4)); ImageDraw.Draw(m).rounded_rectangle((0, 0, w * 4 - 1, h * 4 - 1), r * 4, fill=255)
    m = m.resize((w, h), Image.LANCZOS); red, g, b, a = rgba(color)
    img = Image.new('RGBA', (w, h), (red, g, b, 0)); img.putalpha(m.point(lambda v: v * a // 255))
    return save(img, name)
def backdrop():
    k = 2; img = Image.new('RGB', (W * k, H * k), (255, 214, 10)); d = ImageDraw.Draw(img)
    # broad slanted bands and a five-colour ribbon; the sun-like ring is a picture of its own, so it stays round on both canvases
    for i, c in enumerate(((255, 224, 60), (255, 206, 0), (255, 232, 96))):
        x = 210 + i * 450; d.polygon([(x * k, 0), ((x + 195) * k, 0), ((x - 385) * k, H * k), ((x - 580) * k, H * k)], fill=c)
    for i, c in enumerate(((226, 67, 42), (242, 140, 0), (255, 246, 208), (69, 200, 170), (69, 150, 240))):
        y = 84 + i * 3; d.rectangle((0, y * k, W * k, (y + 3) * k - 1), fill=c)
    save(img.resize((W, H), Image.LANCZOS), 'bg.png')
    ring = Image.new('RGBA', (540 * k, 580 * k), (255, 214, 10, 0)); d = ImageDraw.Draw(ring)
    for q, c in ((430, (255, 196, 0, 255)), (392, (255, 222, 40, 255)), (300, (255, 200, 0, 255)), (268, (255, 226, 60, 255))):
        d.ellipse(((430 - q) * k, (150 - q) * k, (430 + q) * k, (150 + q) * k), fill=c)
    d.rectangle((0, 84 * k, 540 * k, 99 * k - 1), fill=(255, 214, 10, 0))
    save(ring.resize((540, 580), Image.LANCZOS), 'ring.png')
def back(): return [img(0, 0, W, H, 'file:img/bg.png'), img(W - 540, 0, 540, 580, 'file:img/ring.png')]
def markers():
    k = 8
    def draw(size, fn, name):
        i = Image.new('RGBA', (size * k, size * k)); fn(ImageDraw.Draw(i), size * k); save(i.resize((size, size), Image.LANCZOS), name)
    def arrow(d, s):
        p = [(s * .5, s * .04), (s * .9, s * .94), (s * .5, s * .74), (s * .1, s * .94)]; d.polygon(p, fill=(255, 255, 255, 255))
        q = [(s * .5, s * .17), (s * .8, s * .83), (s * .5, s * .67), (s * .2, s * .83)]; d.polygon(q, fill=(226, 67, 42, 255))
    def chest(d, s):
        d.rounded_rectangle((s * .06, s * .16, s * .94, s * .88), s * .12, fill=(43, 27, 6, 255)); d.rounded_rectangle((s * .13, s * .23, s * .87, s * .81), s * .08, fill=(242, 140, 0, 255))
        d.rectangle((s * .13, s * .45, s * .87, s * .53), fill=(43, 27, 6, 255)); d.rectangle((s * .42, s * .40, s * .58, s * .62), fill=(255, 246, 208, 255))
    def shadow(d, s):
        d.ellipse((s * .08, s * .08, s * .92, s * .92), fill=(255, 255, 255, 255)); d.ellipse((s * .15, s * .15, s * .85, s * .85), fill=(60, 16, 80, 255))
        d.ellipse((s * .28, s * .38, s * .45, s * .56), fill=(255, 70, 50, 255)); d.ellipse((s * .55, s * .38, s * .72, s * .56), fill=(255, 70, 50, 255))
    draw(56, arrow, 'arrow.png'); draw(44, chest, 'chest.png'); draw(44, shadow, 'shadow.png')
    def tri(flip):
        def f(d, s): d.polygon([(s * .7, s * .12), (s * .7, s * .88), (s * .22, s * .5)] if not flip else [(s * .3, s * .12), (s * .3, s * .88), (s * .78, s * .5)], fill=(255, 255, 255, 255))
        return f
    draw(56, tri(False), 'prev.png'); draw(56, tri(True), 'next.png')

# ---- widgets ------------------------------------------------------------------------------------
def rep(n, dx=0, dy=0, cols=0, row_dy=0, scroll=None):
    r = {'repeat': n}
    if dx: r['repeat_dx'] = dx
    if dy: r['repeat_dy'] = dy
    if cols: r['repeat_cols'] = cols; r['repeat_row_dy'] = row_dy
    if scroll: r['scroll'] = scroll
    return r
def show(eq): # visible only while a flag has this value
    bind, value = eq; return {'hide_bind': bind, 'keep_min': value, 'keep_max': value}
def box(x, y, w, h, color=DARK, r=18, **k): return {'type': 'image', 'rect': [x, y, w, h], 'src': shape(w, h, r, color), **k}
def img(x, y, w, h, src=None, **k):
    o = {'type': 'image', 'rect': [x, y, w, h]}
    if src: o['src'] = src
    return {**o, **k}
def spr(x, y, w, h, bind, tint=WHITE, **k): return {'type': 'image', 'rect': [x, y, w, h], 'bind': bind, 'src_format': 'module:p4g:spr/%d', 'src_hold': False, 'tint': tint, 'need_bind': bind, **k}
def label(x, y, w, h, bind=None, text=None, scale=5, color=WHITE, align='left', low=3, lines=1, **k):
    """One line, centred in h and shrunk to w; or `lines` wrapped lines from the top."""
    o = {'type': 'label', 'rect': [x, y, w, h], 'color': color, 'text_scale': scale, 'wrap_width': w, 'max_lines': lines}
    if bind: o['bind_text'] = bind
    if text is not None: o['text'] = text
    if align != 'left': o['align'] = align
    if lines == 1: o.update(text_center_h=h, fit_text=True, text_min_scale=min(low, scale))
    else: o['line_gap'] = 12
    return {**o, **k}
def value(x, y, w, h, bind, top=None, scale=5, color=WHITE, align='left', **k):
    o = {'type': 'value', 'rect': [x, y + (h - scale * 5) // 2, w, scale * 5], 'bind': bind, 'color': color, 'text_scale': scale, 'align': align}
    if top: o.update(max_bind=top, max_sep=' / ')
    return {**o, **k}
def bar(x, y, w, h, bind, top, color, bg=TRACK, **k):
    o = {'type': 'bar', 'rect': [x, y, w, h], 'bind': bind, 'color': color, 'bg': bg, 'frame': 0}
    o['max_bind' if isinstance(top, str) else 'max'] = top
    return {**o, **k}
def tap(x, y, w, h, action, **k): return {'type': 'image', 'rect': [x, y, w, h], 'src': 'module:p4g:fill', 'tint': '#00000000', 'on_tap': action, **k}

NAV = [1, 2, 3, 4, 5, 6, 7, 8, 9, 10]
def frame(n):
    """Background, header and tabs shared by the pages."""
    w = back()
    w.append(label(36, 10, 400 + E, 68, f'l.nav.{n}', scale=10, color=INK, low=6))
    w += [box(452 + E, 10, 752, 64, r=32),
          label(484 + E, 10, 100, 64, 'live.date', scale=6), label(594 + E, 10, 60, 64, 'live.weekday', scale=5, color=YELLOW, hide_bind='live.holiday', hide_eq=1),
          label(594 + E, 10, 60, 64, 'live.weekday', scale=5, color='#FFFF8A70', need_bind='live.holiday'),
          label(660 + E, 10, 200, 64, 'live.time', scale=5), label(872 + E, 10, 240, 64, 'live.weather_name', scale=5, align='right', color=SOFT),
          spr(1126 + E, 16, 56, 52, 'live.weather')]
    return w
def nav(n):
    w = []; d = (W - 65) // 5; b = d - 7
    for i, p in enumerate(NAV):
        x, y = 36 + i % 5 * d, 962 + i // 5 * 58; on = p == n or (n == 12 and p == 1)
        w.append(box(x, y, b, 52, YELLOW if on else DARK, 14))
        w.append(label(x + 8, y, b - 16, 52, 'l.nav.home' if p == 1 else f'l.nav.{p}', scale=5, color=INK if on else WHITE, align='center'))
        w.append(tap(x, y, b, 52, f'ui.open.{p}'))
    # What an action did, and loading.
    w += [box(W // 2 - 384, 868, 768, 72, '#FFF28C00', 20, need_bind='note.on'), label(W // 2 - 364, 868, 728, 72, 'note.text', scale=5, color=INK, align='center', need_bind='note.on'),
          box(W // 2 - 120, 868, 240, 56, '#E6FFF6D0', 20, need_bind='live.paused'), label(W // 2 - 110, 868, 220, 56, 'l.paused', scale=4, color=INK, align='center', need_bind='live.paused')]
    return w
def tabs(y=104):
    """Member selector."""
    p = (W - 71) // 7; b = p - 7; d = rep(7, p)
    return [box(36, y, b, 68, '#FF5A4520', 14, need_bind='member.{i}.present', **d), box(36, y, b, 68, CREAM, 14, need_bind='member.{i}.selected', **d),
            label(42, y, b - 12, 68, 'member.{i}.name', scale=5, color=INK, align='center', need_bind='member.{i}.selected', **d),
            label(42, y, b - 12, 68, 'member.{i}.name', scale=5, align='center', **show(('member.{i}.selected', 0)), need_bind='member.{i}.present', **d),
            tap(36, y, b, 68, 'member.select', payload='{i}', need_bind='member.{i}.present', **d)]
def vitals(x, y, w, p, gap=50, scale=4, **k):
    k = {'need_bind': f'{p}.present', **k}
    o = []
    for i, (n, c) in enumerate((('hp', HP), ('sp', SP))):
        o += [label(x, y + i * gap, 44, 24, 'l.' + n, scale=scale, color=c, **k), value(x + 44, y + i * gap, w - 44, 24, f'{p}.{n}', f'{p}.max_{n}', scale, align='right', **k),
              bar(x, y + i * gap + scale * 5 + 10, w, 9, f'{p}.{n}', f'{p}.max_{n}', c, **k)]
    return o
def affinities(x, y, step, prefix, size=48, icon=40, **k):
    """Seven elements; below each the game's own label, or a dash."""
    o = []
    order = [67, 68, 69, 70, 71, 73, 74]
    for j, s in enumerate(order):
        cx = x + j * step + step // 2
        o += [img(cx - size // 2, y, size, size, f'module:p4g:spr/{s}', tint=WHITE, **k),
              spr(cx - icon * 23 // 34 // 1, y + size + 4, icon * 46 // 34, icon, f'{prefix}{j}', tint=WHITE, tint_bind=f'{prefix}{j}.kind', tint_colors=AFF)]
        o.append(box(cx - 10, y + size + 4 + icon // 2 - 2, 20, 5, '#FF7A6840', 2, **{**k, **show((f'{prefix}{j}.kind', 0))}))
    return o
def buffs(x, y, step, p, scale=4, **k):
    o = []
    for j in range(3):
        for v, c, t in ((1, '#FF7BE07B', '+'), (-1, '#FFFF6A4D', '-')):
            o += [label(x + j * step, y, step - 22, 26, f'l.stage.{j}', scale=scale, color=c, **show((f'{p}.buff.{j}', v)), **k),
                  label(x + j * step + step - 24, y, 20, 26, text=t, scale=scale, color=c, **show((f'{p}.buff.{j}', v)), **k)]
    return o
def empty(bind, key, y=460): return [box(W // 2 - 320, y, 640, 110, r=24, need_bind=bind), label(W // 2 - 290, y, 580, 110, key, scale=6, align='center', need_bind=bind)]

pages, actions = [], {}
def page(n, pid, title, widgets, scrolls=None):
    p = {'id': pid, 'title': title, 'widgets': widgets}
    if scrolls: p['scrolls'] = scrolls
    pages.append((n, p))
def scroll(sid, x, y, w, h, count, row, on, reset=None):
    s = {'id': sid, 'rect': [x, y, w, h], 'count_bind': count, 'row_h': row, 'bar': YELLOW, 'bar_track': '#33FFFFFF', 'bar_w': 8, 'show_bind': on}
    if reset: s['reset_bind'] = reset
    return s

def home():
    w = frame(1); half = (W - 88) // 2; x = 52 + half; g = E // 4
    w += [box(36, 108, half, 196), label(64, 122, 200, 28, 'l.place', scale=4, color=YELLOW), label(64, 154, half - 56, 54, 'live.place', scale=7),
          label(64, 222, 200, 28, 'l.money', scale=4, color=YELLOW), label(64, 250, half - 56, 46, 'live.money', scale=6),
          box(x, 108, half, 196), label(x + 28, 122, 300, 28, 'l.next_event', scale=4, color=YELLOW)]
    r = rep(3, dy=46)
    w += [label(x + 28, 158, 96, 42, 'next.{i}.date', scale=5, color=SOFT, need_bind='next.{i}.present', **r), label(x + 132, 158, half - 152, 42, 'next.{i}.name', scale=5, need_bind='next.{i}.present', **r)]
    r = rep(4, 294 + g)
    k = dict(need_bind='member.{i}.party')
    w += [box(36, 320, 286 + g, 626, **k, **r), box(44, 328, 270 + g, 370, '#FF7A5B12', 14, **k, **r),
          img(48 + g // 2, 328, 262, 370, bind='member.{i}.unit', src_format='module:p4g:half/%d@370', src_hold=False, **k, **r),
          label(56, 704, 170 + g, 48, 'member.{i}.name', scale=6, **k, **r), label(214 + g, 704, 92, 48, 'member.{i}.lv', scale=4, align='right', color=YELLOW, **k, **r)]
    for o in vitals(56, 764, 246 + g, 'member.{i}', gap=58, scale=5, need_bind='member.{i}.party'): w.append({**o, **r})
    w += [label(56, 890, 246 + g, 40, 'member.{i}.ailment', scale=5, color='#FFFF8A70', align='center', **k, **r), tap(36, 320, 286 + g, 626, 'member.open', payload='{i}', **k, **r)]
    page(1, 'home', 'Main', w + nav(1))

def personas():
    w = frame(2); a = E * 2 // 5; b = E - a; r = rep(12, dy=66)
    w += [box(36, 104, 464 + a, 848), label(60, 112, 300, 40, 'l.nav.2', scale=4, color=YELLOW), label(300 + a, 112, 176, 40, 'persona.space', scale=5, align='right', color=SOFT),
          box(48, 156, 440 + a, 60, '#FF43321A', 12, need_bind='persona.{i}.present', **r), box(48, 156, 440 + a, 60, YELLOW, 12, need_bind='persona.{i}.picked', **r),
          label(66, 156, 44, 60, 'persona.{i}.lv', scale=5, color=ORANGE, need_bind='persona.{i}.present', **r),
          label(118, 156, 316 + a, 60, 'persona.{i}.name', scale=5, color=INK, need_bind='persona.{i}.picked', **r), label(118, 156, 316 + a, 60, 'persona.{i}.name', scale=5, **show(('persona.{i}.picked', 0)), need_bind='persona.{i}.present', **r),
          box(446 + a, 174, 24, 24, '#FFE2432A', 12, need_bind='persona.{i}.active', **r), tap(48, 156, 440 + a, 60, 'persona.select', payload='{i}', need_bind='persona.{i}.present', **r)]
    k = dict(need_bind='pd.ready')
    w += [box(516 + a, 104, 688 + b, 376, **k), box(852 + E, 112, 344, 360, '#FF7A5B12', 14, **k), img(846 + E, 114, 356, 356, bind='pd.id', src_format='module:p4g:persona/%d@356', src_hold=False, **k),
          label(540 + a, 116, 300 + b, 52, 'pd.name', scale=8, low=4, **k), label(540 + a, 172, 200 + b // 2, 34, 'pd.arcana', scale=5, color=YELLOW, **k), label(716 + E, 172, 124, 34, 'pd.lv', scale=5, align='right', color=SOFT, **k),
          label(540 + a, 212, 300 + b, 30, 'pd.next', scale=4, color=SOFT, **k)]
    for s in range(5):
        y = 258 + s * 42
        w += [label(540 + a, y, 70, 32, f'l.stat.{s}', scale=5, color=SOFT, **k), value(616 + a, y, 50, 32, f'pd.stat.{s}', scale=5, align='right', **k), bar(680 + a, y + 9, 156 + b, 14, f'pd.stat.{s}', 99, ORANGE, **k)]
    w += [box(516 + a, 492, 688 + b, 116, **k)] + affinities(524 + a, 500, 96 + b // 7, 'pd.aff.', 52, 40, **k)
    r = rep(8, 340 + b // 2, cols=2, row_dy=60); q = dict(need_bind='pd.skill.{i}.present')
    w += [box(516 + a, 620, 688 + b, 252, **k), spr(532 + a, 634, 44, 44, 'pd.skill.{i}.icon', **r), label(584 + a, 630, 188 + b // 2, 52, 'pd.skill.{i}.name', scale=5, **q, **r),
          label(774 + a + b // 2, 630, 72, 52, 'pd.skill.{i}.cost', scale=4, color=SOFT, align='right', **q, **r)]
    w += [box(516 + a, 884, 440 + b, 68, **k), label(534 + a, 884, 404 + b, 68, 'pd.nextskill', scale=4, color=SOFT, **k),
          box(972 + E, 884, 232, 68, '#FFE2432A', 16, need_bind='pd.can_equip'), label(982 + E, 884, 212, 68, 'l.equip', scale=6, align='center', need_bind='pd.can_equip'), tap(972 + E, 884, 232, 68, 'persona.equip', need_bind='pd.can_equip'),
          box(972 + E, 884, 232, 68, '#FF7A6840', 16, need_bind='pd.active'), label(982 + E, 884, 212, 68, 'l.equipped', scale=5, align='center', need_bind='pd.active')]
    page(2, 'personas', 'Persona', w + nav(2))

def skills():
    w = frame(3) + tabs(); k = dict(need_bind='skill.{i}.present')
    w += [box(36, 184, 1168 + E, 78, '#FF5A4520', 14), label(60, 184, 700, 78, 'skill.persona', scale=7, color=YELLOW)]
    r = rep(9, dy=76)
    w += [box(36, 270, 1168 + E, 70, r=14, **k, **r), spr(52, 283, 44, 44, 'skill.{i}.icon', **r), label(110, 270, 330 + E // 4, 70, 'skill.{i}.name', scale=6, **k, **r),
          label(452 + E // 4, 282, 600 + E * 3 // 4, 60, 'skill.{i}.help', scale=4, color=SOFT, lines=2, **{**k, 'line_gap': 8}, **r), label(1062 + E, 270, 122, 70, 'skill.{i}.cost', scale=5, align='right', color=YELLOW, **k, **r)]
    page(3, 'skills', 'Skills', w + nav(3))

def items():
    w = frame(4); a = E // 2; p = (W - 71) // 7; b = p - 7
    for t in range(7):
        x = 36 + t * p
        w += [box(x, 104, b, 60, '#FF5A4520', 14), box(x, 104, b, 60, CREAM, 14, **show(('item.tab', t))), label(x + 6, 104, b - 12, 60, f'l.tab.{t}', scale=5, align='center', hide_bind='item.tab', hide_eq=t),
              label(x + 6, 104, b - 12, 60, f'l.tab.{t}', scale=5, color=INK, align='center', **show(('item.tab', t))), tap(x, 104, b, 60, f'item.tab.{t}')]
    r = rep(256, dy=66, scroll='items'); k = dict(need_bind='item.{i}.present')
    w += [box(36, 176, 600 + a, 776), box(48, 188, 562 + a, 60, '#FF43321A', 12, **k, **r), box(48, 188, 562 + a, 60, YELLOW, 12, need_bind='item.{i}.picked', **r),
          spr(60, 196, 44, 44, 'item.{i}.icon', tint=ORANGE, **r), label(116, 188, 400 + a, 60, 'item.{i}.name', scale=5, color=INK, need_bind='item.{i}.picked', **r),
          label(116, 188, 400 + a, 60, 'item.{i}.name', scale=5, **show(('item.{i}.picked', 0)), need_bind='item.{i}.present', **r), label(524 + a, 188, 70, 60, 'item.{i}.count', scale=5, align='right', color=SOFT, **show(('item.{i}.picked', 0)), need_bind='item.{i}.present', **r),
          label(524 + a, 188, 70, 60, 'item.{i}.count', scale=5, align='right', color=INK, need_bind='item.{i}.picked', **r), tap(48, 188, 562 + a, 60, 'item.pick', payload='{i}', **k, **r),
          label(60, 520, 550 + a, 60, 'l.empty', scale=5, color=SOFT, align='center', need_bind='item.empty')]
    k = dict(need_bind='it.on')
    w += [box(652 + a, 176, 552 + a, 776), label(680 + a, 540, 496 + a, 60, 'l.pick_item', scale=5, color=SOFT, align='center', **show(('it.on', 0))),
          spr(676 + a, 196, 64, 64, 'it.icon', tint=YELLOW), label(756 + a, 192, 424 + a, 44, 'it.name', scale=7, low=4, **k), label(756 + a, 238, 424 + a, 30, 'it.count', scale=4, color=SOFT, **k),
          label(676 + a, 284, 504 + a, 32, 'it.stats', scale=4, color=YELLOW, **k), label(676 + a, 326, 504 + a, 200, 'it.help', scale=5, color=CREAM, lines=5, **k)]
    r = rep(4, dy=92); k = dict(need_bind='it.usable')
    w += [label(676 + a, 540, 504 + a, 34, 'l.use_on', scale=5, color=YELLOW, need_bind='it.one'), label(676 + a, 540, 504 + a, 34, 'l.use_all', scale=5, color=YELLOW, need_bind='it.all')]
    for i in range(4):
        y = 580 + i * 92; p = f'member.{i}'; q = dict(need_bind=f'it.ok.{i}'); off = {'need_bind': f'it.off.{i}'}
        w += [box(668 + a, y, 520 + a, 84, '#FF6B4E14', 14, **q), box(668 + a, y, 520 + a, 84, '#FF3A2C16', 14, **off),
              img(676 + a, y + 6, 72, 72, f'module:p4g:face/%d@72', bind=f'{p}.unit', src_format='module:p4g:face/%d@72', need_bind=f'it.mem.{i}'),
              ]
        w += [label(760 + a, y, 170 + a // 2, 84, f'{p}.name', scale=5, **q), label(760 + a, y, 170 + a // 2, 84, f'{p}.name', scale=5, color=GREY, **off)]
        for j, (n, c) in enumerate((('hp', HP), ('sp', SP))):
            w += [value(936 + a + a // 2, y + 4 + j * 38, 236 + a // 2, 24, f'{p}.{n}', f'{p}.max_{n}', 4, c, 'right', need_bind=f'it.mem.{i}'), bar(936 + a + a // 2, y + 33 + j * 38, 236 + a // 2, 5, f'{p}.{n}', f'{p}.max_{n}', c, need_bind=f'it.mem.{i}')]
        w.append(tap(668 + a, y, 520 + a, 84, f'item.use.{i}', **q))
    page(4, 'items', 'Items', w + nav(4), [scroll('items', 44, 184, 584 + a, 760, 'item.count', 66, 'item.ready', 'item.tab')])

def equip():
    w = frame(5) + tabs(); a = E // 2; r = rep(4, dy=192)
    w += [box(36, 184, 576 + a, 184, **r), box(36, 184, 576 + a, 184, '#FF6B4E14', need_bind='equip.{i}.picked', **r), label(140, 194, 300 + a, 28, 'l.slot.{i}', scale=4, color=YELLOW, **r),
          spr(56, 214, 64, 64, 'equip.{i}.icon', tint=ORANGE, **r), label(140, 226, 452 + a, 42, 'equip.{i}.name', scale=7, low=4, **r), label(140, 272, 452 + a, 28, 'equip.{i}.stats', scale=4, color=SOFT, **r),
          label(56, 304, 540 + a, 62, 'equip.{i}.help', scale=4, color=GREY, lines=2, **r)]
    for i in range(3): w.append(tap(36, 184 + i * 192, 576 + a, 184, f'slot.pick.{i}'))
    r = rep(96, dy=82, scroll='choices'); k = dict(need_bind='eqc.{i}.present')
    w += [box(628 + a, 184, 576 + a, 760), label(656 + a, 520, 520 + a, 80, 'l.pick_slot', scale=5, color=SOFT, align='center', lines=1, **show(('eqc.on', 0))),
          box(640 + a, 196, 538 + a, 76, '#FF43321A', 12, **k, **r), box(640 + a, 196, 538 + a, 76, '#FF6B4E14', 12, need_bind='eqc.{i}.worn', **r), spr(652 + a, 212, 44, 44, 'eqc.{i}.icon', tint=ORANGE, **r),
          label(708 + a, 198, 380 + a, 40, 'eqc.{i}.name', scale=5, **k, **r), label(708 + a, 238, 440 + a, 28, 'eqc.{i}.stats', scale=4, color=SOFT, **k, **r),
          label(1090 + E, 198, 76, 40, 'eqc.{i}.count', scale=4, align='right', color=SOFT, **k, **r), box(1138 + E, 208, 24, 24, '#FFE2432A', 12, need_bind='eqc.{i}.worn', **r), tap(640 + a, 196, 538 + a, 76, 'equip.choose', payload='{i}', **k, **r)]
    page(5, 'equip', 'Equipment', w + nav(5), [scroll('choices', 636 + a, 192, 560 + a, 744, 'eqc.count', 82, 'eqc.on')])

def status():
    w = frame(6) + tabs()
    w += [box(36, 184, 400, 768), box(44, 192, 384, 470, '#FF7A5B12', 14)]
    for i in range(7):
        k = show(('ui.member', i)); p = f'member.{i}'
        w += [img(44, 192, 384, 470, bind=p + '.unit', src_format='module:p4g:wide/%d@470', **k), label(60, 672, 240, 44, p + '.name', scale=7, low=4, **k), label(290, 672, 126, 44, p + '.lv', scale=5, color=YELLOW, align='right', **k)]
        w += [{**o, **k} | {'need_bind': p + '.present'} for o in vitals(60, 728, 352, p, 54, 5)]
        w += [label(60, 842, 352, 34, p + '.ailment', scale=5, color='#FFFF8A70', align='center', **k)]
    w += [label(60, 880, 352, 30, 'stat.persona', scale=5, color=YELLOW), label(60, 914, 352, 28, 'stat.next', scale=4, color=SOFT), box(452, 184, 752 + E, 268)]
    for s in range(5):
        y = 196 + s * 50
        w += [label(476, y, 80, 40, f'l.stat.{s}', scale=6, color=SOFT), value(562, y, 64, 40, f'stat.{s}', scale=6, align='right'), label(640, y, 70, 40, f'stat.{s}.bonus', scale=4, color='#FF7BE07B'), bar(716, y + 11, 464 + E, 18, f'stat.{s}', 99, ORANGE)]
    w += [box(452, 464, 752 + E, 120)] + affinities(460, 472, 105 + E // 7, 'stat.aff.', 54, 40, need_bind='stat.ready')
    w += [box(452, 596, 752 + E, 356), label(476, 606, 500, 32, 'l.social', scale=5, color=YELLOW, need_bind='stat.hero'), label(476, 606, 500, 32, 'l.skills', scale=5, color=YELLOW, **show(('stat.hero', 0)))]
    r = rep(5, dy=60)
    w += [label(476, 648, 220 + E // 4, 48, 'social.{i}.name', scale=5, need_bind='stat.hero', **r), label(706 + E // 4, 648, 250 + E // 4, 48, 'social.{i}.title', scale=5, color=SOFT, need_bind='stat.hero', **r),
          {'type': 'pips', 'rect': [966 + E // 2, 658, 214 + E // 2, 28], 'bind': 'social.{i}.rank', 'max': 5, 'color': YELLOW, 'bg': TRACK, 'need_bind': 'stat.hero', **r}]
    r = rep(8, 364 + E // 2, cols=2, row_dy=74); k = dict(need_bind='stat.skill.{i}.present')
    w += [spr(472, 652, 44, 44, 'stat.skill.{i}.icon', **r), label(526, 646, 196 + E // 2, 56, 'stat.skill.{i}.name', scale=5, **k, **r), label(726 + E // 2, 646, 94, 56, 'stat.skill.{i}.cost', scale=4, align='right', color=SOFT, **k, **r)]
    page(6, 'status', 'Status', w + nav(6))

def links():
    w = frame(7); a = E // 2; r = rep(23, dy=82, scroll='links'); k = dict(need_bind='link.{i}.present')
    w += [box(36, 104, 640 + a, 848), box(48, 116, 602 + a, 76, '#FF43321A', 12, **k, **r), box(48, 116, 602 + a, 76, '#FF8A6410', 12, need_bind='link.{i}.picked', **r),
          label(64, 118, 370 + a // 2, 40, 'link.{i}.name', scale=5, **k, **r), label(64, 158, 300 + a // 2, 28, 'link.{i}.arcana', scale=4, color=YELLOW, **k, **r),
          {'type': 'pips', 'rect': [444 + a // 2, 132, 150 + a // 2, 16], 'bind': 'link.{i}.rank', 'max': 10, 'gap': 3, 'color': YELLOW, 'bg': TRACK, **k, **r}, label(596 + a, 118, 44, 40, 'link.{i}.rank_text', scale=5, align='right', **k, **r),
          img(610 + a, 158, 28, 26, 'module:p4g:spr/393', tint=RED, **show(('link.{i}.status', 3)), **k, **r), tap(48, 116, 602 + a, 76, 'link.select', payload='{i}', **k, **r),
          label(60, 480, 590 + a, 60, 'l.empty', scale=5, color=SOFT, align='center', need_bind='link.empty')]
    k = dict(need_bind='ld.on')
    w += [box(692 + a, 104, 512 + a, 848), img(798 + a + a // 2, 124, 420, 420, bind='ld.card', src_format='module:p4g:card/%d@420', need_bind='ld.upright'), img(690 + a + a // 2, 118, 420, 420, bind='ld.card', src_format='module:p4g:card/%d@420', rotate=180, need_bind='ld.reversed'),
          label(716 + a, 560, 464 + a, 52, 'ld.name', scale=7, align='center', low=4, **k), label(716 + a, 614, 464 + a, 34, 'ld.arcana', scale=5, color=YELLOW, align='center', **k),
          {'type': 'pips', 'rect': [748 + a, 664, 400 + a, 24], 'bind': 'ld.rank', 'max': 10, 'gap': 6, 'color': YELLOW, 'bg': TRACK, **k}, label(716 + a, 700, 464 + a, 36, 'ld.rank_text', scale=6, align='center', **k),
          label(716 + a, 740, 464 + a, 30, 'ld.status', scale=5, align='center', color='#FFFF8A70', **k), label(716 + a, 782, 464 + a, 164, 'ld.help', scale=4, color=CREAM, lines=5, **k)]
    page(7, 'links', 'Social Links', w + nav(7), [scroll('links', 44, 112, 624 + a, 832, 'link.count', 82, 'link.ready')])

def quests():
    w = frame(8); a = E // 2; r = rep(69, dy=66, scroll='quests'); k = dict(need_bind='quest.{i}.present')
    w += [box(36, 104, 680 + a, 848), label(60, 112, 620 + a, 44, 'quest.header', scale=5, color=YELLOW), box(48, 164, 642 + a, 60, '#FF43321A', 12, **k, **r), box(48, 164, 642 + a, 60, '#FF8A6410', 12, need_bind='quest.{i}.picked', **r),
          label(60, 164, 52, 60, 'quest.{i}.number', scale=4, color=ORANGE, align='right', **k, **r), label(124, 164, 440 + a, 60, 'quest.{i}.name', scale=5, hide_bind='quest.{i}.done', hide_eq=1, **k, **r),
          label(124, 164, 440 + a, 60, 'quest.{i}.name', scale=5, color=GREY, need_bind='quest.{i}.done', **r), label(570 + a, 164, 110, 60, 'l.done', scale=4, color='#FF7BE07B', align='right', need_bind='quest.{i}.done', **r),
          img(572 + a, 172, 110, 38, 'module:p4g:spr/425', tint=YELLOW, need_bind='quest.{i}.new', **r), tap(48, 164, 642 + a, 60, 'quest.select', payload='{i}', **k, **r),
          label(60, 500, 630 + a, 60, 'l.empty', scale=5, color=SOFT, align='center', need_bind='quest.empty')]
    k = dict(need_bind='qd.on')
    w += [box(732 + a, 104, 472 + a, 848), label(756 + a, 124, 200, 40, 'qd.number', scale=6, color=ORANGE, **k), label(980 + E, 124, 200, 40, 'l.done', scale=5, color='#FF7BE07B', align='right', need_bind='qd.done'),
          label(756 + a, 180, 424 + a, 130, 'qd.name', scale=6, lines=3, **k), label(756 + a, 330, 424 + a, 600, 'qd.help', scale=5, color=CREAM, lines=14, **k)]
    page(8, 'quests', 'Quests', w + nav(8), [scroll('quests', 44, 160, 664 + a, 784, 'quest.count', 66, 'quest.ready')])

def calendar():
    w = frame(9); g = E // 7; r = rep(42, 166 + g, cols=7, row_dy=100)
    w += [box(36, 104, 1168 + E, 60), label(300, 104, 640 + E, 60, 'cal.title', scale=7, align='center', color=YELLOW), img(60, 108, 52, 52, 'file:img/prev.png', need_bind='cal.back'), img(1128 + E, 108, 52, 52, 'file:img/next.png', need_bind='cal.forward'),
          tap(36, 104, 240, 60, 'month.prev', need_bind='cal.back'), tap(964 + E, 104, 240, 60, 'month.next', need_bind='cal.forward')]
    for d in range(7): w.append(label(42 + d * (166 + g), 168, 160 + g, 36, f'l.wd.{d}', scale=5, color=RED if d == 0 else INK, align='center'))
    k = dict(need_bind='cal.{i}.present')
    w += [box(41, 206, 160 + g, 94, '#FF2B1B06', 12, **k, **r), box(41, 206, 160 + g, 94, '#FF8A6410', 12, need_bind='cal.{i}.picked', **r), box(41, 206, 160 + g, 94, '#99FFF6D0', 12, need_bind='cal.{i}.past', **r),
          box(47, 212, 56, 44, RED, 12, need_bind='cal.{i}.today', **r),
          label(44, 212, 62, 44, 'cal.{i}.text', scale=6, align='center', color='#FFFF8A70', need_bind='cal.{i}.holiday', **r), label(44, 212, 62, 44, 'cal.{i}.text', scale=6, align='center', hide_bind='cal.{i}.holiday', hide_eq=1, **k, **r),
          spr(138 + g, 214, 54, 46, 'cal.{i}.weather', tint=CREAM, **r), box(52, 272, 138 + g, 14, ORANGE, 7, need_bind='cal.{i}.event', **r), tap(41, 206, 160 + g, 94, 'day.pick', payload='{i}', **k, **r)]
    w += [box(36, 812, 1168 + E, 140), label(64, 822, 1112 + E, 44, 'cal.day', scale=6, color=YELLOW), label(64, 872, 1112 + E, 72, 'cal.detail', scale=5, lines=2)]
    page(9, 'calendar', 'Calendar', w + nav(9))

def dungeon():
    w = frame(10); k = dict(need_bind='map.ready')
    w += [box(36, 104, 856, 848), img(44, 108, 840, 840, src_bind='map.key', **k)]
    w += [img(44 - 22, 108 - 22, 44, 44, 'file:img/chest.png', x_bind=f'map.chest.{i}.x', y_bind=f'map.chest.{i}.y', need_bind=f'map.chest.{i}.on') for i in range(8)]
    w += [img(44 - 22, 108 - 22, 44, 44, 'file:img/shadow.png', x_bind=f'map.shadow.{i}.x', y_bind=f'map.shadow.{i}.y', need_bind=f'map.shadow.{i}.on') for i in range(15)]
    w += [img(44 - 28, 108 - 28, 56, 56, 'file:img/arrow.png', x_bind='map.px', y_bind='map.py', rotate_bind='map.rot', **k),
          label(76, 480, 776, 90, 'l.no_map', scale=6, color=SOFT, align='center', **show(('map.ready', 0))),
          box(908, 104, 296 + E, 848), label(928, 116, 256, 28, 'l.place', scale=4, color=YELLOW), label(928, 150, 256 + E, 100, 'live.place', scale=5, lines=3)]
    for j, (pic, key, bind) in enumerate((('arrow', 'l.you', None), ('chest', 'l.chests', 'map.chests'), ('shadow', 'l.shadows', 'map.shadows'))):
        y = 262 + j * 48; w += [img(928, y, 44, 44, f'file:img/{pic}.png', **k), label(984, y, 150 + E, 44, key, scale=4, **k)]
        if bind: w.append(value(1136 + E, y, 48, 44, bind, scale=5, align='right', color=YELLOW, **k))
    w += [box(930, 423, 40, 10, '#FFD64820', 3, **k), label(984, 406, 200 + E, 44, 'l.door', scale=4, **k),
          box(930, 552, 40, 40, '#5AFFE240', 4, **k), label(984, 550, 200 + E, 44, 'l.unexplored', scale=4, **k)]
    for y, key, plate, step in ((454, 'l.exit', '#FF3A2408', '#FFFFE240'), (502, 'l.stairs', '#FFFFE240', '#FF3A2408')):
        w += [box(930, y + 2, 40, 40, '#FFFFE240', 4, **k), box(934, y + 6, 32, 32, plate, 0, **k)] + [box(938, y + 11 + j * 9, 24, 4, step, 0, **k) for j in range(3)] + [label(984, y, 200 + E, 44, key, scale=4, **k)]
    for i in range(4):
        y = 604 + i * 86; p = f'member.{i}'; q = dict(need_bind=p + '.party')
        w += [label(928, y, 256 + E, 26, p + '.name', scale=4, **q)] + [o for j, (n, c) in enumerate((('hp', HP), ('sp', SP))) for o in (bar(928, y + 32 + j * 24, 170 + E, 12, f'{p}.{n}', f'{p}.max_{n}', c, **q), value(1104 + E, y + 26 + j * 24, 80, 24, f'{p}.{n}', None, 4, c, 'right', **q))]
    page(10, 'map', 'Map', w + nav(10))

def start():
    page(11, 'start', 'Start', back() + [box(W // 2 - 500, 330, 1000, 400, r=40), label(W // 2 - 460, 390, 920, 90, text='Persona 4 Golden', scale=14, color=YELLOW, align='center', low=8),
                                label(W // 2 - 460, 490, 920, 50, text='companion', scale=7, color=SOFT, align='center'), label(W // 2 - 460, 600, 920, 70, 'status', scale=6, align='center', low=4)])

def battle():
    w = frame(12); g = E // 4; r = rep(4, 294 + g); k = dict(need_bind='member.{i}.party')
    w += [box(36, 104, 286 + g, 202, **k, **r), img(44, 112, 72, 72, bind='member.{i}.unit', src_format='module:p4g:face/%d@72', src_hold=False, **k, **r), label(126, 112, 188 + g, 40, 'member.{i}.name', scale=5, **k, **r),
          label(126, 152, 188 + g, 30, 'member.{i}.ailment', scale=4, color='#FFFF8A70', **k, **r)]
    w += [{**o, **r} for o in vitals(54, 186, 250 + g, 'member.{i}', 42, 4, need_bind='member.{i}.party')]
    w += [{**o, **r} for o in buffs(54, 270, 84 + g // 3, 'member.{i}', 4, need_bind='member.{i}.party')]
    r = rep(5, dy=128); k = dict(need_bind='en.{i}.present')
    w += [box(36, 312, 1168 + E, 120, **k, **r), label(60, 318, 420 + g, 42, 'en.{i}.name', scale=6, **k, **r), label(60, 360, 250 + g // 2, 28, 'en.{i}.info', scale=4, color=YELLOW, **k, **r), label(316 + g // 2, 360, 164 + g // 2, 28, 'en.{i}.ailment', scale=4, color='#FFFF8A70', align='right', **k, **r),
          bar(60, 402, 200 + g, 14, 'en.{i}.hp', 'en.{i}.max_hp', HP, **k, **r), label(270 + g, 394, 210, 30, 'en.{i}.hp_text', scale=4, align='right', **k, **r)]
    w += [{**o, **r} for o in affinities(496 + g, 320, 82 + E // 14, 'en.{i}.aff.', 54, 40, need_bind='en.{i}.present')]
    for j in range(3): w += [{**o, 'rect': [1086 + E, 322 + j * 36, o['rect'][2] if o['rect'][2] > 20 else 20, 26], **r} if n % 2 == 0 else {**o, 'rect': [1166 + E, 322 + j * 36, 20, 26], **r} for n, o in enumerate(buffs(0, 0, 96, 'en.{i}', 4, need_bind='en.{i}.present')[j * 4:j * 4 + 4])]
    w += empty('en.empty', 'l.no_battle')
    page(12, 'battle', 'Battle', w + nav(12))

backdrop(); markers()
LAYOUT = (home, personas, skills, items, equip, status, links, quests, calendar, dungeon, start, battle)
for f in LAYOUT: f()
def act(name, action, argument): actions[name] = {'kind': 'module', 'action': action, 'argument': argument}
for p in NAV: act(f'ui.open.{p}', 'ui_open', p)
for n, a in (('member.select', 'member_select'), ('member.open', 'member_open'), ('persona.select', 'persona_select'), ('item.pick', 'item_pick'), ('link.select', 'link_select'), ('quest.select', 'quest_select'), ('day.pick', 'day_pick'), ('equip.choose', 'equip_choose')): act(n, a, '$payload')
for t in range(7): act(f'item.tab.{t}', 'item_tab', t)
for s in range(3): act(f'slot.pick.{s}', 'slot_pick', s)
for i in range(4): act(f'item.use.{i}', 'item_use', i)
act('persona.equip', 'persona_equip', 0); act('month.prev', 'month_shift', 0); act('month.next', 'month_shift', 1)

def strip(o):
    """Drop Nones, and anchor aligned text: the runtime centres a label or value on rect x and
    ends right-aligned text there, while the pages above give the box the text sits in."""
    o = {k: v for k, v in o.items() if v is not None}
    if o['type'] in ('label', 'value') and o.get('align', 'left') != 'left':
        x, y, w, h = o['rect']
        o['rect'] = [x + (w // 2 if o['align'] == 'center' else w), y, 0, h]
    return o
def unroll(w):
    """The items of a repeated widget as widgets of their own: a repeat has one column pitch for both canvases."""
    r = {k: v for k, v in w.items() if not k.startswith('repeat')}; out = []
    for i in range(w['repeat']):
        c = w.get('repeat_cols', 0); x, y, a, b = w['rect']; dx = w.get('repeat_dx', 0)
        x, y = (x + i % c * dx, y + i // c * w.get('repeat_row_dy', 0)) if c else (x + i * dx, y + i * w.get('repeat_dy', 0))
        out.append({**{k: v.replace('{i}', str(i)) if isinstance(v, str) else v for k, v in r.items()}, 'rect': [x, y, a, b]})
    return out
def both(wide, narrow):
    """One widget (or scroll region) list for the two canvases: `rect` is the 4:3 one, `rect_alt` the 31:27 one."""
    out = []; assert len(wide) == len(narrow)
    for a, b in zip(wide, narrow):
        pairs = zip(unroll(a), unroll(b)) if a.get('repeat_dx') != b.get('repeat_dx') else [(a, b)]
        for p, q in pairs:
            p = dict(p); own = ('rect', 'wrap_width', 'src')
            assert {k: v for k, v in p.items() if k not in own} == {k: v for k, v in q.items() if k not in own}, (p, q)
            if p['rect'] != q['rect']: p['rect_alt'] = q['rect']
            if p.get('wrap_width') != q.get('wrap_width'): p['wrap_width_alt'] = q['wrap_width']
            if p.get('src') != q.get('src'): # a rounded box of another width: its corners keep their size
                n = int(p['src'].split('_')[1]); p.update(fill='slice', slice=[n, n, n, n])
            out.append(p)
    return out
wide, pages = [(n, {**p, 'widgets': [strip(w) for w in p['widgets']]}) for n, p in pages], []
W, E = NARROW, 0
for f in LAYOUT: f()
pages = [(n, {**p, 'widgets': both(p['widgets'], [strip(w) for w in q['widgets']]), **({'scrolls': both(p['scrolls'], q['scrolls'])} if 'scrolls' in p else {})}) for (n, p), (_, q) in zip(wide, pages)]
outputs = sorted({v for _, p in pages for w in p['widgets'] for k, v in w.items() if (k == 'bind' or k.endswith('_bind') or k == 'bind_text') and isinstance(v, str)})
# The Russian translation's main carries an all-zero build ID; the module's code fingerprints decide.
module = {'abi': 1, 'build_ids': [BUILD, '0' * 64], 'libraries': {}}
manifest = {'format': 1, 'title_id': TITLE, 'name': NAME, 'min_runtime': 18, 'requires_module': True, 'poll_hz': 60, 'canvas_w': WIDE, 'canvas_h': H, 'canvas_alt': {'w': NARROW, 'h': H, 'when': 'narrow'}, 'background': '#FFFFD60A',
            'font': 'file:p4g_font.txt', 'font_atlas': 'module:p4g_font', 'module_outputs': outputs, 'module': module, 'actions': actions,
            'page_binds': [{'point': 'ui.page', 'equals': n, 'when_equal': {'page': p['id'], 'transition': 'fade', 'duration_ms': 140}} for n, p in pages],
            'pages': [p for _, p in sorted(pages, key=lambda x: (x[0] != 11, x[0]))],
            'haptics': {'enabled': True, 'respect_system': True, 'tap': 'click', 'write': 'confirm', 'refused': 'reject'}}
(OUT / 'dualscreen/manifest.json').write_text(json.dumps(manifest, indent=1, ensure_ascii=False) + '\n', encoding='utf8', newline='\n')
(OUT / 'dualscreen/p4g_font.txt').write_text('P4GFONT\nThe companion draws text with the font of your own copy of the game (data_e.cpk, init.bin, system/font/font0.fnt). This file holds no game data.\n', newline='\n')
(OUT / 'package.json').write_text(json.dumps({'format': 1, 'type': 'dual-screen-mod', 'title_id': TITLE, 'name': NAME, 'version': VERSION, 'min_runtime': 18, 'requires_module': True, 'module': module}, indent=2) + '\n', newline='\n')
for f in IMG.glob('*.png'):
    if f.name not in made: f.unlink()
print(len(pages), 'pages', sum(len(p['widgets']) for _, p in pages), 'widgets', len(made), 'images', sum(f.stat().st_size for f in IMG.glob('*.png')) // 1024, 'KB')
if CHECK:
    names = lambda root: {f.relative_to(root).as_posix() for f in root.rglob('*') if f.is_file() and f.name != 'README.md'}
    differs = names(OUT) ^ names(PACKAGE) | {n for n in names(OUT) & names(PACKAGE) if not n.endswith('.png')
                                             and (OUT / n).read_text(encoding='utf8') != (PACKAGE / n).read_text(encoding='utf8')}
    SCRATCH.cleanup()
    if differs: sys.exit('out of date, run tools/p4g/gen_manifest.py: ' + ', '.join(sorted(differs)))
    print('up to date')
