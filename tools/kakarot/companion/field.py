"""Area Map page (designs B "Full map" and C "Quest focus") for the Kakarot companion.

Every game picture, the UI font and the game's own words on this page are decoded on the device
from the player's game files by the native module (native/kk): sources named "module:kk:...".
The package itself only carries the companion's own drawn chrome (bars, panels, disks) and the
map's numeric layout (area bounds and landmark centres from the game's MapParam table).
"""
from pathlib import Path
import chrome
import json
from PIL import Image, ImageDraw, ImageFilter

ROOT = Path(__file__).resolve().parents[1]
W, H = 1240, 1080
TABS_Y = 936                     # the companion's six field tabs (same as every other page)
BAR_Y = 847                      # map control strip, just above the tabs
MAP_RECT = [0, 0, W, TABS_Y]
# Player arrow headings are warmed by the module (kk.meWarm): older hosts ignore "preload".
PRELOAD = []
VIEW = 'kk_map'
MAP_FIELDS = ROOT / 'companion' / 'mapparam.json'   # numbers only, see tools/mapparam.py

# Legend rows: (group bit, icon, game text row or None for the companion's own words, own words)
LEGEND = [
    (None, 'Micon20', 'Minimap_Mapicon_Player', ''),
    (4, 'Micon23', 'quest_menu_main_quest', ''),
    (3, 'Micon00', None, 'Shops and spots'),
    (2, 'Micon03', 'ZCW_WORLD_CATEGORY2', ''),
    (1, 'Micon28', 'Minimap_Mapicon_Player_Navi', ''),
]
SLOTS = 110  # native/kk/kk_module.cpp kSlots


def text(w, h, px, s, fill='FFFFFF', align='l', fx='-'):
    return f'module:kk:t:{w}:{h}:{px}:{align}:{fill}:{fx}:{s}'


def msg(w, h, px, row, fill='FFFFFF', align='l', fx='-'):
    return f'module:kk:s:{w}:{h}:{px}:{align}:{fill}:{fx}:{row}'


def tex(name, w=None, h=None):
    return f'module:kk:x:{name}' + (f':={w},{h}' if w else '')


# ------------------------------------------------------------------ own chrome (no game art)
def rgba(c, a=255):
    c = c.lstrip('#')
    return tuple(int(c[i:i + 2], 16) for i in (0, 2, 4)) + (a,)


def vgrad(w, h, stops):
    """Vertical gradient; stops = [(t, '#rrggbb', alpha)]."""
    im = Image.new('RGBA', (w, h))
    px = im.load()
    for y in range(h):
        t = y / max(1, h - 1)
        for (t0, c0, a0), (t1, c1, a1) in zip(stops, stops[1:]):
            if t0 <= t <= t1:
                k = (t - t0) / max(1e-6, t1 - t0)
                a, b = rgba(c0, a0), rgba(c1, a1)
                col = tuple(round(a[i] + (b[i] - a[i]) * k) for i in range(4))
                break
        for x in range(w):
            px[x, y] = col
    return im


def hgrad(w, h, stops):
    return vgrad(h, w, stops).transpose(Image.Transpose.ROTATE_270).transpose(Image.Transpose.FLIP_LEFT_RIGHT)


def aa(draw_fn, w, h, s=3):
    """Draw at s x scale and shrink, for smooth edges."""
    big = Image.new('RGBA', (w * s, h * s))
    draw_fn(ImageDraw.Draw(big), s)
    return big.resize((w, h), Image.Resampling.LANCZOS)


def vignette():
    w, h = MAP_RECT[2], MAP_RECT[3]
    m = Image.new('L', (w // 4, h // 4), 0)
    d = ImageDraw.Draw(m)
    d.rectangle((0, 0, w // 4, h // 4), fill=150)
    d.rounded_rectangle((26, 22, w // 4 - 26, h // 4 - 22), 40, fill=0)
    m = m.filter(ImageFilter.GaussianBlur(14)).resize((w, h), Image.Resampling.BILINEAR)
    im = Image.new('RGBA', (w, h), rgba('#071f0d'))
    im.putalpha(m)
    return im


def header():
    def draw(d, s):
        d.polygon([(0, 0), (0.97 * 570 * s, 0), (0, 0.87 * 165 * s)], fill=rgba('#160e03'))
        d.polygon([(0, 0), (0.97 * 570 * s, 0), (0, 0.87 * 159 * s)], fill=rgba('#4a1f06'))
        d.polygon([(0, 0), (0.91 * 570 * s, 0), (0, 0.83 * 152 * s)], fill=rgba('#fc800d'))
    return aa(draw, 570, 170)


def zone_bar(w=620, h=64):
    im = hgrad(w, h, [(0, '#f77809', 255), (.54, '#ffaf32', 255), (.8, '#ff8d12', 204), (1, '#ff8d12', 0)])
    line = hgrad(w, 3, [(0, '#562709', 255), (.96, '#562709', 0), (1, '#562709', 0)])
    im.alpha_composite(line, (0, 0))
    im.alpha_composite(line, (0, h - 3))
    return im


def bar():
    im = vgrad(W, TABS_Y - BAR_Y, [(0, '#2c1505', 255), (.055, '#2c1505', 255), (.06, '#f4ac3d', 255), (.1, '#ffb940', 255),
                              (.14, '#ffda7d', 255), (.62, '#f2c364', 255), (.94, '#ffe59e', 255), (.95, '#7b3511', 255),
                              (1, '#7b3511', 255)])
    d = ImageDraw.Draw(im)
    d.polygon([(0, 5), (41, 5), (0, TABS_Y - BAR_Y)], fill=rgba('#251408'))
    return im


def rule():
    return Image.new('RGBA', (2, 39), rgba('#6a3807', 82))


def disk(sign):
    def draw(d, s):
        r = 51 * s
        c = 51 * s
        d.ellipse((c - r, c - r, c + r, c + r), fill=rgba('#281005'))
        r -= 4 * s
        d.ellipse((c - r, c - r, c + r, c + r), fill=rgba('#ffa32f'))
        r -= 4 * s
        d.ellipse((c - r, c - r, c + r, c + r), fill=rgba('#4f2c17'))
        r2 = r * .82
        d.ellipse((c - r2, c - r, c + r2, c + r * .35), fill=rgba('#704629'))
        lw = int(3.7 * 1.15 * s)
        d.line([(c - 16 * s, c), (c + 16 * s, c)], fill=rgba('#ffedb9'), width=lw)
        if sign == '+':
            d.line([(c, c - 16 * s), (c, c + 16 * s)], fill=rgba('#ffedb9'), width=lw)
    return aa(draw, 102, 102)


def tick(size,on):
    k=4;im=Image.new('RGBA',(size*k,size*k));d=ImageDraw.Draw(im);u=size*k/38
    d.rounded_rectangle((4*u,4*u,34*u,34*u),5*u,rgba('#1b0f08cc' if not on else '#3a1a08'),rgba('#F3E3C4'),int(3*u))
    if on:d.line([(10*u,19*u),(17*u,27*u),(33*u,5*u)],rgba('#FF7A2E'),int(6*u),joint='curve')
    return im.resize((size,size),Image.LANCZOS)


def arrow(size,down):
    k=4;im=Image.new('RGBA',(size*k,size*k));d=ImageDraw.Draw(im);u=size*k/34
    p=[(6*u,22*u),(17*u,11*u),(28*u,22*u)]
    if down:p=[(x,33*u-y) for x,y in p]
    d.line(p,rgba('#FFF3D2'),int(5*u),joint='curve')
    return im.resize((size,size),Image.LANCZOS)


def glyph(kind, size=40, color='#241204'):
    def draw(d, s):
        k = s * size / 40
        lw = int(3.7 * k)
        col = rgba(color)
        if kind == 'center':
            for a, b in [((20, 3), (20, 11)), ((20, 29), (20, 37)), ((3, 20), (11, 20)), ((29, 20), (37, 20))]:
                d.line([(a[0] * k, a[1] * k), (b[0] * k, b[1] * k)], fill=col, width=lw)
            d.ellipse((7 * k, 7 * k, 33 * k, 33 * k), outline=col, width=lw)
            d.ellipse((18 * k, 18 * k, 22 * k, 22 * k), fill=col)
        elif kind == 'key':
            for y in (9, 20, 31):
                d.ellipse((4 * k, (y - 2) * k, 8 * k, (y + 2) * k), fill=col)
                d.line([(15 * k, y * k), (35 * k, y * k)], fill=col, width=lw)
        elif kind == 'x':
            d.line([(9 * k, 9 * k), (31 * k, 31 * k)], fill=col, width=lw)
            d.line([(9 * k, 31 * k), (31 * k, 9 * k)], fill=col, width=lw)
        elif kind == 'menu':
            d.line([(9 * k, 19 * k), (20 * k, 8 * k), (31 * k, 19 * k)], fill=col, width=lw, joint='curve')
            d.line([(20 * k, 9 * k), (20 * k, 32 * k)], fill=col, width=lw)
    return aa(draw, size, size)


def panel(w, h, top_tab=True, fill='#573422', alpha=245, grad=None):
    def draw(d, s):
        y0 = 14 * s if top_tab else 0
        if top_tab:
            d.polygon([(0, y0 + 2 * s), (w * s, 0), (w * s, y0 + 2 * s)], fill=rgba('#ef8221'))
        d.rectangle((0, y0, w * s - 1, h * s - 1), fill=rgba('#f57d13'))
        d.rectangle((5 * s, y0 + 5 * s, w * s - 5 * s - 1, h * s - 5 * s - 1), fill=rgba(fill, alpha))
    im = aa(draw, w, h)
    if grad:
        y0 = 14 if top_tab else 0
        g = hgrad(w - 10, h - y0 - 10, grad)
        im.alpha_composite(g, (5, y0 + 5))
    return im


def key_panel(w=380, h=530):
    def draw(d, s):
        d.rectangle((0, 14 * s, w * s, h * s), fill=rgba('#74381c'))
        d.polygon([(0, 11 * s), (w * s, 0), (w * s, 14 * s), (0, 14 * s)], fill=rgba('#fb7715'))
        d.rectangle((0, 14 * s, w * s - 1, (h - 9) * s), fill=rgba('#ef7720'))
        d.rectangle((5 * s, 19 * s, w * s - 1, (h - 14) * s), fill=rgba('#573422', 245))
        d.line([(28 * s, 98 * s), ((w - 22) * s, 98 * s)], fill=rgba('#a76a44'), width=2 * s)
    return aa(draw, w, h)


def track_button(w=170, h=62):
    def draw(d, s):
        d.rounded_rectangle((0, 0, w * s - 1, h * s - 1), h * s // 2, fill=rgba('#f8971f'))
        d.rounded_rectangle((3 * s, 3 * s, (w - 3) * s - 1, (h - 3) * s - 1), (h - 6) * s // 2, fill=rgba('#451d08'))
    im = aa(draw, w, h)
    inner = vgrad(w - 12, h - 12, [(0, '#ffb827', 255), (.54, '#ffe677', 255), (1, '#fca921', 255)])
    m = Image.new('L', inner.size, 0)
    ImageDraw.Draw(m).rounded_rectangle((0, 0, inner.width - 1, inner.height - 1), inner.height // 2, fill=255)
    inner.putalpha(m)
    im.alpha_composite(inner, (6, 6))
    return im


def ring(size=96):
    def draw(d, s):
        c, r = size * s / 2, size * s / 2 - 3 * s
        d.ellipse((c - r, c - r, c + r, c + r), fill=rgba('#ffb521', 70), outline=rgba('#fff7b2', 210), width=4 * s)
    return aa(draw, size, size)


def toast_box(w=800, h=74):
    def draw(d, s):
        d.rectangle((0, 0, w * s - 1, h * s - 1), fill=rgba('#fc8b19'))
        d.rectangle((3 * s, 3 * s, (w - 3) * s - 1, (h - 3) * s - 1), fill=rgba('#261707', 237))
    return aa(draw, w, h)


# ------------------------------------------------------------------ map data
def maps():
    """MapParam rows with a picture (field areas and town maps) and the landmarks. y grows up."""
    data = json.loads(MAP_FIELDS.read_text(encoding='utf8'))
    return data['maps'], data['landmarks']


def tables(rows, landmarks, folder):
    """Generated C++ tables for the module: map rows (key = index here) and landmarks."""
    head = '// Generated by companion/field.py from MapParam numbers. Do not edit.\n'
    (folder / 'kk_maps_gen.inc').write_text(head + '\n'.join(
        f'{{"{r[0]}", {i}, {r[6]}, "{r[7]}", {r[1]:.1f}, {r[2]:.1f}, {r[3]:.1f}, {r[4]:.1f}}},'
        for i, r in enumerate(rows)) + '\n', encoding='utf8')
    (folder / 'kk_landmarks_gen.inc').write_text(head + '\n'.join(
        f'{{{a}, {x:.1f}, {y:.1f}, "{m}"}},' for a, x, y, m in landmarks) + '\n', encoding='utf8')


# ------------------------------------------------------------------ page
def install(widgets, asset, action, hit, go, calc):
    """Fills the 'live' page and returns the manifest's top-level "map" object."""
    def img(rect, src, **kw):
        w = dict(type='image', rect=rect, color='#FFFFFFFF')
        if src:
            w['src'] = src
        w.update(kw)
        widgets.append(w)
        return w

    def own(x, y, im, **kw):
        return img([x, y, im.width, im.height], asset(im), **kw)

    def move(first, **kw):
        for w in widgets[first:]:
            w.update(kw)

    def mod(name, arg=0):
        return action(name.replace('.', '_') + ('' if arg == 0 else f'_{arg}'), kind='module', action=name, argument=arg)

    rows, landmarks = maps()
    tables(rows, landmarks, ROOT / 'native' / 'kk')
    # One slot space (kk.m0..108) shared by two groups so a tap's payload is the slot either way:
    # icons (your marker, map icons, story) and landmarks as their in-game names on a square canvas.
    pins = dict(group='pins', count=SLOTS, x='kk.m{i}.x', y='kk.m{i}.y', kind='kk.m{i}.kind', hide_when_kind=-1,
                icon_src_bind='kk.m{i}.pin', size=48)
    # The same markers larger, for a closer view. The module fills one of the four (kPinSizes).
    larger=[dict(group=f'p{b}',count=SLOTS,x='kk.m{i}.x',y='kk.m{i}.y',icon_src_bind='kk.m{i}.p'+str(b),size=z)
            for b,z in enumerate((62,78,94),1)]
    # Landmark pictures: a 256 px square canvas stands for 256 map pixels of a 1 km x 1 km area
    # picture (1080 px), so they scale with the map like the game's own (native/kk kMarkWorld).
    places = dict(group='places', count=SLOTS, x='kk.m{i}.x', y='kk.m{i}.y', kind='kk.m{i}.kind', hide_when_kind=-1,
                  icon_src_bind='kk.m{i}.place', size=256, size_world=round(256 * 1e6 / 1080))
    focus_ring = dict(group='ring', count=1, x='kk.ring.x', y='kk.ring.y', kind='kk.ring', hide_when_kind=-1,
                      icon_src_bind='kk.ringSrc', size=150)
    # Slot 0 is an arrow that has already loaded, slot 1 the current heading (kk_module.cpp).
    me = dict(group='me', count=2, x='kk.px', y='kk.py', icon_src_bind='kk.me{i}', size=96)
    # Each slot uses one of four world-sized canvases. Padding inside the
    # runtime texture gives the exact radius without an icon per zoom level.
    searches=[dict(group='search'+str(i),count=16,x='kk.s{i}x',y='kk.s{i}y',
                   kind='kk.s{i}b'+str(i),hide_when_kind=-1,icon_src_bind='kk.s{i}src',
                   size_world=span,size=256)
              for i,span in enumerate([10000,40000,160000,640000])]

    atlas = dict(style=dict(background='#FF2C6D32'), areas={}, zone_area={})
    for i, (row, lx, ly, rx, ry, tex_name, field_no, name) in enumerate(rows):
        # One sharpened picture per area. The module only asks for these keys (kk.area).
        key=str(1000+i)
        # The DAIMA maps are covered until the player gets there (native/kk/kk_fog.inc): one picture over the
        # whole map, below the markers. Slot 0 is the one that is up while the next one loads.
        cover=[dict(group='fog',count=2,x='kk.fogX',y='kk.fogY',kind='kk.fog'+str(85 if field_no==85 else 71),hide_when_kind=-1,
                    icon_src_bind='kk.fog{i}',size=1080,size_world=round(rx-lx))] if field_no in (71,81,85) else []
        # A town's pictures are drawn for its own, much smaller map.
        atlas['areas'][key]=dict(min=[lx, -ry], max=[rx, -ly], image=tex(tex_name)+':h2', clamp_view=False,
                                 dynamic_markers=[*cover,dict(places,size_world=round((rx-lx)*256/1080)) if row.startswith('area') else places,*searches,me,focus_ring,pins,*larger])
        atlas['zone_area'][key]=key

    zin=action('kk_zoom_in',kind='flag',flag='cmd.zoom',value=1)
    zout=action('kk_zoom_out',kind='flag',flag='cmd.zoom',value=2)
    center=action('kk_center',kind='flag',flag='cmd.zoom',value=3)
    reset=action('kk_reset',kind='view_reset',view=VIEW)
    travel=action('kk_world',kind='flag',flag='cmd.world',value=240)
    sel = action('kk_sel', kind='module', action='kk.sel', argument='$payload')

    # Map: the player's area, following the player until panned. Tap the area name to reset.
    local_start=len(widgets)
    widgets.append(dict(type='map', id=VIEW, rect=MAP_RECT, area='1003', area_bind='kk.area', area_label=False, bg='#FF2C6D32',
                        need_bind='kk.ready', pan_zoom=True, min_zoom=0.45, max_zoom=4.5,
                        view_rect_x0_bind='kk.vx0', view_rect_y0_bind='kk.vy0',
                        view_rect_x1_bind='kk.vx1', view_rect_y1_bind='kk.vy1', view_rect_pad=0,
                        on_map_tap=mod('kk.maptap'), on_marker_tap=sel, marker_tap_groups=['pins', 'p1', 'p2', 'p3', 'places'], marker_hit_px=56,
                        groups={'fog': {}, 'pins': {}, 'p1': {}, 'p2': {}, 'p3': {}, 'places': {}, 'ring': {}, 'me': {}, **{s['group']:{} for s in searches}}))
    own(0, 0, vignette())

    # Loads every heading once, hidden behind the tab bar.
    img([616, 1000, 8, 8], '', src_bind='kk.meWarm', need_bind='kk.ready')

    # Waiting state: no validated player in a field area.
    own(0, 0, Image.new('RGBA', (W, TABS_Y), rgba('#1f3f21')), hide_bind='kk.ready', keep_min=0, keep_max=0)
    own(140, 380, panel(960, 200, grad=[(0, '#32190f', 247), (1, '#593521', 251)]), hide_bind='kk.ready', keep_min=0, keep_max=0)
    img([200, 420, 840, 60], text(840, 60, 40, 'No local map here', 'FFD056', 'l', 's1D0B06'), hide_bind='kk.ready', keep_min=0, keep_max=0)
    img([200, 490, 840, 50], text(840, 50, 28, 'The map returns when you enter a mapped area.', 'FFF9ED'),
        hide_bind='kk.ready', keep_min=0, keep_max=0)

    # The zone name is a dark runtime string. Keep it on a light clipped ribbon.
    own(0, 28, chrome.slab(616, 84, '#ffdb74', '#502517'), need_bind='kk.ready', x_bind='mz')
    img([28, 38, 560, 64], '', src_bind='kk.zone', need_bind='kk.ready', x_bind='mz')
    calc('mapTools','kk.ready && kk.card == 0 && kk.keyOpen == 0')
    # One line of game text below the area and collection. Tracking and
    # temporary messages share this strip instead of stacking across the map.
    own(785,28,chrome.pill(429,84))
    for i in range(7):
        states=[f'module:kk:ball:{i}:{on}' for on in (0,1)]
        img([799+i*58,43,54,54],states[0],bind=f'db.ball{i}',src_names=states,y_bind=f'mb{i}')
    objective=calc('mapObjective','kk.hasObjective')
    mark=len(widgets)
    inset=26  # match the Dragon Ball capsule and center on the full canvas
    own(inset,126,chrome.slab(W-2*inset,70,'#361C11','#F8B342',86),need_bind=calc('mapMain','mapObjective && kk.subPin == 0'))
    own(inset,126,chrome.slab(W-2*inset,70,'#10244E','#5FB4F0',86),need_bind=calc('mapSub','mapObjective && kk.subPin'))
    img([inset+16,131,62,62],tex('Micon23',62,62),need_bind='mapMain');img([inset+16,131,62,62],tex('Micon25',62,62),need_bind='mapSub')
    img([inset+97,131,1040,60],'',src_bind='kk.mapObjective',need_bind=calc('noBag','mapObjective && kk.bagCounter == 0'))
    img([inset+97,131,770,60],'',src_bind='kk.mapObjective',need_bind=calc('withBag','mapObjective && kk.bagCounter'))
    img([inset+878,131,260,60],'',src_bind='kk.progressBag',need_bind='withBag')
    # The side quest that is going on, and what it still wants: the list under the game's own radar.
    side=calc('mapSide','kk.sideOn && kk.keyOpen == 0')
    own(inset,200,chrome.slab(W-2*inset,66,'#10244E','#5FB4F0',86),need_bind=side)
    img([inset+18,204,58,58],tex('Micon25',58,58),need_bind=side)
    img([inset+97,203,1000,60],'',src_bind='kk.sideText',need_bind=side)
    for blue,(fill,edge) in enumerate([('#2B150E','#F8B342'),('#0E1F45','#5FB4F0')]):
        for i in range(4):
            g=calc(f'mapWant{blue}{i}',f'kk.li{i}on && kk.listBlue == {blue} && kk.keyOpen == 0')
            own(inset+40,200+50*i,chrome.fade(560,48,[fill+'E8',fill+'D0'],True),need_bind=g,y_bind='kk.listY')
            own(inset+40,200+50*i,chrome.fade(5,48,[edge,edge]),need_bind=g,y_bind='kk.listY')
    for i in range(4):
        g=calc(f'mapWant{i}',f'kk.li{i}on && kk.keyOpen == 0')
        states=[asset(tick(38,on)) for on in (0,1)]
        img([inset+58,205+50*i,38,38],states[0],bind=f'kk.li{i}ok',src_names=states,need_bind=g,y_bind='kk.listY')
        img([inset+112,199+50*i,330,50],'',src_bind=f'kk.li{i}n',need_bind=g,y_bind='kk.listY')
        img([inset+450,199+50*i,130,50],'',src_bind=f'kk.li{i}c',need_bind=g,y_bind='kk.listY')
    move(mark,x_bind='mj')
    focus=mod('kk.focus')
    hit([inset,126,W-2*inset,70],focus,'Show objective',calc('mapJump','mapObjective && kk.hunt != 1 && kk.subPin == 0 && kk.canFocus && mapTools'))
    # The pinned recipe: a strip like the quests', under them, with its shopping list.
    pin=calc('mapCook','kk.rcOn && kk.keyOpen == 0 && kk.hunt != 1 && kk.ready')
    rc=dict(need_bind=pin,y_bind='kk.rcY')
    own(inset,126,chrome.slab(W-2*inset,66,'#1d3a16','#9BE05A',86),**rc)
    img([inset+18,130,58,58],'',src_bind='kk.rcArt',**rc)
    img([inset+97,129,640,56],'',src_bind='kk.rcName',**rc)
    img([inset+752,129,300,56],'',src_bind='kk.rcState',**rc)
    states=[asset(arrow(34,d)) for d in (0,1)]
    img([inset+1068,142,34,34],states[0],bind='kk.rcFold',src_names=states,**rc)
    own(inset+1130,142,glyph('x',34,'#fff8e0'),**rc)
    hit([inset,126,1110,66],mod('kk.cook',5),'Show or hide the shopping list',pin);widgets[-1].update(y_bind='kk.rcY')
    hit([inset+1112,120,96,76],mod('kk.cook',6),'Unpin the recipe',pin);widgets[-1].update(y_bind='kk.rcY')
    for i in range(5):
        g=calc(f'mapNeed{i}',f'mapCook && kk.rcRows > {i}');at=dict(need_bind=g,y_bind='kk.rcY')
        own(inset+40,198+50*i,chrome.fade(560,48,['#16300fE8','#16300fD0'],True),**at)
        own(inset+40,198+50*i,chrome.fade(5,48,['#9BE05A','#9BE05A']),**at)
        ticks=[asset(tick(38,on)) for on in (0,1)]
        img([inset+58,203+50*i,38,38],ticks[0],bind=f'kk.rcK{i}',src_names=ticks,**at)
        img([inset+112,197+50*i,330,50],'',src_bind=f'kk.rcN{i}',**at)
        img([inset+450,197+50*i,130,50],'',src_bind=f'kk.rcC{i}',**at)
    # A tap on the side quest rolls its list up. An arrow says so.
    for k,(cond,y) in enumerate([('mapSide && kk.listFold',200),('mapObjective && kk.subPin && kk.sideOn == 0 && kk.listFold',128)]):
        g=calc('mapFold'+str(k),cond+' && mapTools')
        states=[asset(arrow(34,d)) for d in (1,0,1)]
        img([W-inset-62,y+16,34,34],states[0],bind='kk.listFold',src_names=states,need_bind=g)
        hit([inset,y-2 if k else y,W-2*inset,70 if k else 66],mod('kk.listFold'),'Show or hide the list',g)
    hit([0,28,616,84],mod('kk.areaInfo'),'Area visits',calc('mapHome','kk.ready && kk.keyOpen == 0'))
    # Keep the zoom stack midway between the header and the visible footer.
    tool_w,gap=366,22
    margin=(W-3*tool_w-2*gap)//2
    size=104
    for card,bottom in enumerate((802,714)):
        visible=calc('mapZoom'+str(card),f'kk.ready && kk.keyOpen == 0 && kk.card == {card}')
        x=W-margin-size
        top=(196+bottom-2*size-gap)//2
        for i,act in enumerate((zin,zout)):
            y=top+i*(size+gap)
            button=chrome.pill(size,size)
            pen=ImageDraw.Draw(button)
            pen.rounded_rectangle((33,49,70,54),3,'#fff3d2')
            if not i:pen.rounded_rectangle((49,33,54,70),3,'#fff3d2')
            own(x,y,button,need_bind=visible)
            hit([x,y,size,size],act,'Zoom in' if i==0 else 'Zoom out',visible)
    # The area ribbon opens the session checklist. The neighbouring control resets pan.
    own(636,28,chrome.pill(108,84),need_bind='kk.ready')
    img([655,36,70,70],tex('Micon28',70,70),need_bind='kk.ready')
    hit([636,28,108,84],center,'Recenter','mapHome')
    mark=len(widgets)
    for mode in [1,2]:
        flag=calc('mapSheet'+str(mode),f'kk.sheet == {mode} && kk.keyOpen')
        own(32,234,chrome.panel(1176,679),need_bind=flag)
        def label(x,y,w,h,s,px=30,col='FFF4DF',align='c'):
            img([x,y,w,h],text(w,h,px,s,col,align),need_bind=flag)
        def btn(x,y,w,s,key,hot=False):
            own(x,y,chrome.pill(w,76,hot),need_bind=flag)
            label(x,y,w,76,s,30,'301910' if hot else 'FFF4DF')
            hit([x,y,w,76],key,s,flag)
        label(74,255,790,75,'Map filters' if mode==1 else 'Places visited this session',41,'FFDA56','l')
        btn(936,256,238,'Done',mod('kk.key' if mode==1 else 'kk.visitDone'),True)
        label(76,791,680,85,'Your objective and tracked pin always show' if mode==1 else 'Tap a row to show only those pins',27,'FFDA76','l')
        btn(766,797,400,'Show all' if mode==1 else 'Show unvisited',mod('kk.filter',mode+100))
    # One set of rows for both lists: the kinds of markers this area has (kFilters in kk_module.cpp).
    rows_bg=[asset(chrome.slab(368,66,c)) for c in ('#33231B','#592D1C')]
    for i in range(1,19):
        x=56+380*((i-1)%3);y=340+74*((i-1)//3);flag='kk.fr'+str(i)
        img([x,y,368,66],rows_bg[0],bind='kk.filter'+str(i),src_names=rows_bg,need_bind=flag)
        img([x+12,y+8,50,50],'',src_bind='kk.fi'+str(i),need_bind=flag)
        img([x+70,y,206,66],'',src_bind='kk.fn'+str(i),need_bind=flag)
        img([x+280,y,80,66],'',src_bind='kk.ft'+str(i),need_bind=flag)
        hit([x,y,368,66],mod('kk.filter',i),'Marker kind '+str(i),flag)

    move(mark,y_bind='mf')
    mark=len(widgets)
    # Slot labels come from the live marker, even after the last story chapter.
    own(32,714,chrome.panel(1176,200),need_bind='kk.card')
    img([58,765,96,96],'',src_bind='kk.card.icon',need_bind='kk.card')
    img([173,747,623,56],'',src_bind='kk.card.title',need_bind='kk.card')
    img([173,821,623,44],'',src_bind='kk.card.body',need_bind='kk.card')
    own(821,764,chrome.pill(234,100,True),need_bind='kk.card')
    img([863,789,150,50],'',src_bind='kk.card.btn',need_bind='kk.card')
    hit([821,764,234,100],mod('kk.track'),'Track or remove','kk.card')
    own(1071,764,chrome.pill(100,100),need_bind='kk.card')
    own(1103,796,glyph('x',36,'#fff8e0'),need_bind='kk.card')
    hit([1071,764,100,100],mod('kk.close'),'Close','kk.card')
    move(mark,y_bind='mk')
    mark=len(widgets)
    for offset in (0,1):
        y=130+offset*81
        chip=calc('tracking'+str(offset),f'kk.chipOn && kk.hasObjective == {offset}')
        own(35,y,chrome.pill(744,82),need_bind=chip)
        img([51,y+6,70,70],'',src_bind='kk.direction',need_bind=chip)
        img([121,y+13,580,56],'',src_bind='kk.chip',need_bind=chip)
        own(706,y+23,glyph('x',36,'#fff8e0'),need_bind=chip)
        hit([672,y,108,82],mod('kk.untrack'),'Stop tracking',chip)
    # Arrived: one tap tracks the next marker of the same kind.
    for offset in (0,1):
        y=130+offset*81
        show=calc('nextBar'+str(offset),f'kk.nextOn && kk.hasObjective == {offset}')
        own(35,y,chrome.pill(744,82),need_bind=show)
        img([62,y+13,150,56],text(150,56,30,'Arrived!','A5F564','l'),need_bind=show)
        img([215,y+13,330,56],'',src_bind='kk.next',need_bind=show)
        own(553,y+9,chrome.pill(136,64,True),need_bind=show)
        img([553,y+9,136,64],text(136,64,30,'Next','321708','c'),need_bind=show)
        hit([545,y,146,82],mod('kk.next',1),'Track the next one',show)
        own(706,y+23,glyph('x',36,'#fff8e0'),need_bind=show)
        hit([692,y,88,82],mod('kk.next',2),'Close',show)
    move(mark,x_bind='mc',y_bind='kk.drop')
    own(220,223,toast_box(),need_bind='kk.toastOn',scale_bind='mo')
    img([240,228,760,64],'',src_bind='kk.toast',need_bind='kk.toastOn',scale_bind='mo')

    worldOn=calc('mapTravel','kk.storyId < 7 && kk.worldOpen == 1 && kk.card == 0 && kk.focusing == 0 && kk.keyOpen == 0')
    fastOn=calc('mapFastTravel','kk.storyId >= 7 && kk.fastTravel == 1 && kk.card == 0 && kk.focusing == 0 && kk.keyOpen == 0')
    fastOff=calc('mapNoFast','kk.storyId >= 7 && kk.worldOpen != 1 && kk.fastTravel != 1 && kk.card == 0 && kk.focusing == 0 && kk.keyOpen == 0')
    worldOff=calc('mapNoTravel','kk.storyId < 7 && kk.worldOpen != 1 && kk.card == 0 && kk.focusing == 0 && kk.keyOpen == 0')
    follow=calc('followHero','mapTools && kk.focusing')
    why=mod('kk.whyTravel')
    for show,caption,color,act in [(worldOn,'World Map','FFF1D1',travel),(fastOn,'Fast Travel','FFF1D1',travel),(fastOff,'Fast Travel','A79D93',why),(worldOff,'World Map','A79D93',why),(follow,'Follow player','FFF1D1',focus)]:
        own(margin,802,chrome.pill(366,94) if act!=why else chrome.slab(366,94,'#3D3834','#7A7167',round_=True),need_bind=show)
        img([margin,802,366,94],text(366,94,35,caption,color,'c'),need_bind=show)
        if act:hit([margin,802,366,94],act,caption,show)
        if show==worldOn:
            import menu
            own(margin+328,796,menu.dot(34,'#2EA8FF'),y_bind='mq',need_bind=calc('awayDot','kk.awayDot && '+show))
    hit([785,28,429,84],mod('kk.hunt'),'Dragon Ball hunt','kk.ready')
    calc('usualTools','mapTools && kk.hunt != 1')
    hunting=calc('huntTools','mapTools && kk.hunt')
    for i,act in enumerate([mod('kk.nearest'),mod('kk.hunt')],1):
        x=margin+i*(tool_w+gap)
        own(x,802,chrome.pill(366,94,i==2),need_bind=hunting)
        if i==1:img([x,802,366,94],'',src_bind='kk.huntText',need_bind=hunting)
        else:img([x,802,366,94],text(366,94,34,'Exit hunt','301008','c'),need_bind=hunting)
        hit([x,802,366,94],act,'Nearest ball' if i==1 else 'Exit hunt',hunting)
    for i,act in enumerate([mod('kk.place'),mod('kk.key')],1):
        x=margin+i*(tool_w+gap)
        own(x,802,chrome.pill(366,94),need_bind='usualTools')
        if i==1:
            states=[text(366,94,34,s,'FFF1D1','c') for s in ('Place marker','Cancel')]
            img([x,802,366,94],states[0],bind='kk.placing',src_names=states,need_bind='usualTools')
        else:img([x,802,366,94],'',src_bind='kk.filterTitle',need_bind='usualTools')
        hit([x,802,366,94],act,'Place marker' if i==1 else 'Filters','usualTools')
    # One native view with fixed touch rectangles, below the persistent tab bar.
    # Completely suppress the map and its input while browsing.
    guards={}
    for widget in widgets[local_start:]:
        need=widget.get('need_bind')
        widget['need_bind']=calc(guards.setdefault(need,'vlocal'+str(len(guards))),'kk.at <= 0'+(' && '+need if need else ''))
    active=calc('atOpen','kk.at > 0')
    img([0,0,1240,926],'',src_bind='kk.atImage',need_bind=active,y_bind='ma')
    def tap(rect,n,gate):
        hit(rect,mod('kk.at',n),'Atlas '+str(n),gate)
    for x,w,n in [(753,251,4),(1017,198,3)]:tap([x,14,w,88],n,active)
    for i in range(5):tap([30,144+128*i,1180,116],10+i,calc('atList','kk.at == 4'))
    for i in range(3):tap([30+403*i,814,374,88],30+i,active)
    return atlas

def map_rules(action,calc):
    rules=[]
    def add(trigger,key,**options):
        rules.append(dict(flag='cmd.'+trigger,action=action(key,**options),every_ms=16))
    add('zoom','map.home',kind='view_reset',view=VIEW,enabled_bind='kk.zoomAck')
    add('zoom','map.consume',kind='flag',flag='cmd.zoom',value=0,enabled_bind='kk.zoomAck')
    for n,key in enumerate(['Minus','X'],1):
        gate=calc('mapPress'+key,f'kk.worldPulse == {n} && pc.pad')
        add('world','map.'+key,kind='button',button=key,frames=3,enabled_bind=gate)
    add('world','map.finish',kind='flag',flag='cmd.world',value='$'+calc('mapNext','kk.worldDone || @flag:cmd.world <= 1 ? 0 : @flag:cmd.world - 1'))
    return rules
