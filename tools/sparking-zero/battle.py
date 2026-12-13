"""Battle tab v2 (v0.25): quick shortcuts on top instead of a HUD header, the five move tiles below.
Pixel reference: tools/mockups/m_battle2.py (docs/design/mockup_battle2_a.png / _b.png).

Transform panel: up to 4 forms in wheel order (D-pad Up + Y / X / A / B). Switch panel: up to 4 benched teammates
(D-pad Left + Y / X / A / B). A card is one tap = that wheel pick. While the game's own timer runs (switch:
ChangeWaitSecond pawn+0x2A48/0x2A50; transform: StyleChange pawn+0x2A44/0x2A4C) the portrait is grey and its colour
comes back from the bottom up (image `fill_bind` over the module's grey bust). No forms / no teammates: one calm
message in that panel instead of empty frames.
"""
from theme import (spark_frame, spark_banner, Image, ImageDraw, W, A, fit, glow, panel, text, font, background, tabs,
                   WHITE, CYAN, INK, ORANGE)

PANELS = {'transform': [24, 18, 612, 282], 'switch': [628, 18, W - 24, 282]}
MT = 300
TH = (940 - MT - 16) // 2
RECTS = {'b1': [24, MT, 350, TH], 'b2': [24, MT + TH + 16, 350, TH],
         's1': [866, MT, 350, TH], 's2': [866, MT + TH + 16, 350, TH],
         'ub': [390, MT, 460, 940 - MT]}
COMBOS = {'b1': ['ZR', '+', 'Y'], 'b2': ['ZR', '+', 'X'], 's1': ['ZR', '+', 'DUp'], 's2': ['ZR', '+', 'DLeft'],
          'ub': ['ZR', '+', 'A']}
TITLES = {'b1': 'BLAST 1', 'b2': 'BLAST 2', 's1': 'SKILL 1', 's2': 'SKILL 2', 'ub': 'ULTIMATE BLAST'}
SLOT = {'b1': 'Blast 1', 'b2': 'Blast 2', 's1': 'Skill 1', 's2': 'Skill 2', 'ub': 'Ultimate Blast'}
CAT_COLORS = {'0': (90, 200, 255), '4': (255, 170, 60)}
GREEN_T = (120, 255, 110)
NEED = (255, 150, 80)
SOFT = (200, 210, 230)
KO_RED = (255, 90, 80)
CW, CGAP = 132, 9
FACES = 'yxab'


def card_rects(key):
    x0, y0, x1, y1 = PANELS[key]
    cx = x0 + (x1 - x0 - (4 * CW + 3 * CGAP)) // 2
    return [[cx + i * (CW + CGAP), y0 + 60, CW, y1 - y0 - 72] for i in range(4)]


# ---------- drawing helpers (tools/mockups/m_battle2.py) ----------
def dpad(im, x, y, size, lit):
    m = 4
    layer = Image.new('RGBA', (size + 2 * m, size + 2 * m))
    d = ImageDraw.Draw(layer)
    t = size // 3
    o = m
    d.rounded_rectangle((o + t - 3, o - 3, o + 2 * t + 3, o + size + 3), 6, fill=(20, 20, 20, 255))
    d.rounded_rectangle((o - 3, o + t - 3, o + size + 3, o + 2 * t + 3), 6, fill=(20, 20, 20, 255))
    arms = {'Up': (t, 0, 2 * t, t + 2), 'Down': (t, 2 * t - 2, 2 * t, size), 'Left': (0, t, t + 2, 2 * t),
            'Right': (2 * t - 2, t, size, 2 * t)}
    for k, (a0, b0, a1, b1) in arms.items():
        d.rounded_rectangle((o + a0, o + b0, o + a1, o + b1), 5, fill=(255, 255, 255, 255) if k == lit else (90, 90, 96, 255))
    d.rectangle((o + t, o + t, o + 2 * t, o + 2 * t), fill=(90, 90, 96, 255))
    im.alpha_composite(layer, (x - m, y - m))


def combo(im, x, y, parts, h=40):
    for p in parts:
        if p == '+':
            text(im, (x + 3, y + h / 2), '+', 30, WHITE, stroke=3, anchor='lm')
            x += 30
        elif p.startswith('D'):
            dpad(im, x, y, h, p[1:])
            x += h + 6
        else:
            g = fit(A({'ZR': 'Pad_11_sw', 'Y': 'Pad_04_sw', 'X': 'Pad_05_sw', 'A': 'Pad_02_sw'}[p]), h, h)
            im.alpha_composite(g, (x, y))
            x += h + 6


def tag_pill(im, x, y, label, col):
    w = int(font(20).getlength(label)) + 34
    layer = Image.new('RGBA', im.size)
    ImageDraw.Draw(layer).rounded_rectangle([x - w // 2, y, x + w // 2, y + 32], 16, fill=(0, 0, 0, 150),
                                            outline=col + (255,), width=3)
    im.alpha_composite(layer)
    text(im, (x, y + 16), label, 20, col, anchor='mm', italic=0.12)


def bunum(im, n, x, y, h):
    for ch in str(n):
        g = A(f'T_UI_BuNum_{int(ch):02d}')
        g = fit(g, int(g.width * h / g.height), h)
        im.alpha_composite(g, (x, y))
        x += int(g.width * 0.78)
    return x


def pic(path, size, draw):
    im = Image.new('RGBA', size)
    draw(im)
    im.save(path, optimize=True)


def img(rect, fmt, bind, need):
    return {'type': 'image', 'rect': rect, 'src_format': fmt, 'bind': bind, 'src_hold': False, 'need_bind': need}


def two_lines(c, s, w, y, size, col, black=True, stroke=2):
    """Centred on one line if it fits, else wrapped onto two."""
    f = font(size, black)
    if f.getlength(s) <= w - 8:
        text(c, (w / 2, y), s, size, col, black=black, stroke=stroke, anchor='mm', italic=0.12 if black else 0)
        return
    # v0.37: same size on one or two lines; only names that cannot fit two lines go to three smaller ones
    words = s.split()
    def split(n, f):
        best = None
        import itertools
        for cuts in itertools.combinations(range(1, len(words)), n - 1):
            parts = [' '.join(words[a:b]) for a, b in zip((0,) + cuts, cuts + (len(words),))]
            m = max(f.getlength(p) for p in parts)
            if best is None or m < best[0]:
                best = (m, parts)
        return best
    for n, sz in ((2, size), (3, size - 4)):
        if len(words) < n:
            continue
        f = font(sz, black)
        m, parts = split(n, f)
        if m <= w - 8 or n == 3:
            step = 21 if n == 2 else 15
            # v0.39.4: three lines are centred in the picture (they used to centre on y and lose the top line)
            cy = y if n == 2 else c.height / 2
            for j, line in enumerate(parts):
                text(c, (w / 2, cy + (j - (n - 1) / 2) * step), line, sz, col, black=black, stroke=stroke, anchor='mm',
                     italic=0.12 if black else 0, max_w=w - 6)
            return
    text(c, (w / 2, y), s, size, col, black=black, stroke=stroke, anchor='mm', italic=0.12 if black else 0, max_w=w - 6)


# ---------- static art ----------
def draw_tile_static(im, mid):
    x, y, w, h = RECTS[mid]
    panel(im, [x, y, x + w, y + h], fill=(6, 14, 34, 210), outline=(150, 190, 255, 90), r=16, width=2)
    strip = Image.new('RGBA', (w - 6, 58))
    ImageDraw.Draw(strip).rounded_rectangle([0, 0, w - 6, 80], 14, fill=(255, 255, 255, 18))
    im.alpha_composite(strip, (x + 3, y + 3))
    cx = x + w // 2
    big = mid == 'ub'
    # v0.37: touch-only companion: the slot title sits in the header band instead of controller glyphs
    text(im, (cx, y + 32), TITLES[mid], 22, (170, 200, 240), black=False, anchor='mm')
    if big:
        text(im, (cx, y + h - 218), 'SPARKING!', 22, (130, 120, 170), anchor='mm', italic=0.15)
        bx, bw, by = cx - 180, 360, y + h - 198
        layer = Image.new('RGBA', im.size)
        d = ImageDraw.Draw(layer)
        d.polygon([(bx + 12, by), (bx + bw, by), (bx + bw - 12, by + 22), (bx, by + 22)], fill=(18, 20, 28, 235),
                  outline=(255, 255, 255, 120))
        im.alpha_composite(layer)


def draw_panel_static(im, key):
    x0, y0, x1, y1 = PANELS[key]
    panel(im, [x0, y0, x1, y1], fill=(4, 10, 26, 190), outline=(120, 170, 255, 80), r=18)
    if key == 'transform':
        from hud import lit_icon
        im.alpha_composite(lit_icon(fit(A('HUDA_StyleChange_Icon'), 46, 46)), (x0 + 14, y0 + 8))
        text(im, (x1 - 88, y0 + 31), 'SKILL', 20, (170, 210, 255), anchor='rm', italic=0.15)
    text(im, (x0 + 68, y0 + 31), key.upper(), 28, WHITE, stroke=3, anchor='lm', italic=0.18, shadow=True)


def draw_frames(im, key):
    for (x, y, w, h) in card_rects(key):   # empty slots: faint frames (cards cover them when filled)
        layer = Image.new('RGBA', im.size)
        ImageDraw.Draw(layer).rounded_rectangle([x, y, x + w, y + h], 14, fill=(255, 255, 255, 8),
                                                outline=(150, 190, 255, 45), width=2)
        im.alpha_composite(layer)


def make(names, art, image):
    """Returns (base picture, shortcut widgets, {mid: tile widgets}, shortcut tap/sent widgets)."""
    bd = art / 'bt'
    bd.mkdir(exist_ok=True)
    im = background()
    for key in PANELS:
        draw_panel_static(im, key)
    clean = im.copy()        # without slot frames: the "nothing here" messages are cut from this
    for key in PANELS:
        draw_frames(im, key)
    for mid in RECTS:
        draw_tile_static(im, mid)
    tabs(im, 'Battle')
    short, taps = shortcut_widgets(names, bd, image, clean)
    tiles = {mid: tile_widgets(mid, names, bd, image) for mid in RECTS}
    return im, short, tiles, taps


# ---------- shortcuts ----------
def card_art(bd, w, h):
    ps = w - 10
    bg = Image.new('RGBA', (w, h))
    panel(bg, [0, 0, w - 1, h - 1], fill=(6, 14, 34, 235), outline=(150, 190, 255, 90), r=14)
    ImageDraw.Draw(bg).rounded_rectangle([5, 5, w - 6, 5 + ps], 10, fill=(20, 40, 80, 120))
    bg.save(bd / 'card.png')
    pad = 16
    ring = Image.new('RGBA', (w + 2 * pad, h + 2 * pad))
    glow(ring, [pad, pad, pad + w, pad + h], ORANGE, 12, 170)
    layer = Image.new('RGBA', ring.size)
    ImageDraw.Draw(layer).rounded_rectangle([pad, pad, pad + w, pad + h], 14, outline=ORANGE + (255,), width=3)
    ring.alpha_composite(layer)
    ring.save(bd / 'card_ring.png')
    sent = Image.new('RGBA', (w, h))
    ImageDraw.Draw(sent).rounded_rectangle([1, 1, w - 2, h - 2], 14, outline=(255, 255, 255, 255), width=4)
    ImageDraw.Draw(sent).rounded_rectangle([w // 2 - 46, ps // 2 - 14, w // 2 + 46, ps // 2 + 22], 18, fill=(0, 0, 0, 210))
    text(sent, (w / 2, ps / 2 + 4), 'SENT', 22, WHITE, anchor='mm', italic=0.18)
    sent.save(bd / 'card_sent.png')
    # cost badges (BuNum in a dark disc), cooldown pills, need texts, K.O.
    for c in range(0, 21):
        def badge(im, c=c):
            if c == 0:  # free (reverting to the base form): no badge
                return
            layer = Image.new('RGBA', im.size)
            ImageDraw.Draw(layer).ellipse([1, 1, 42, 42], fill=(0, 0, 0, 190), outline=(120, 180, 255, 220), width=2)
            im.alpha_composite(layer)
            g = Image.new('RGBA', (120, 60))
            bunum(g, c, 0, 0, 30 if c < 10 else 25)
            g = g.crop(g.getbbox())
            im.alpha_composite(g, (22 - g.width // 2, 22 - g.height // 2))
        pic(bd / f'cb_{c}.png', (44, 44), badge)
        if c:
            pic(bd / f'need_{c}.png', (w, 30), lambda im, c=c: text(im, (w / 2, 15), f'Need {c} more', 18, NEED,
                                                                     stroke=3, anchor='mm', italic=0.1))
    for s in range(1, 61):
        def pill(im, s=s):
            layer = Image.new('RGBA', im.size)
            ImageDraw.Draw(layer).rounded_rectangle([1, 1, 61, 31], 15, fill=(0, 0, 0, 200), outline=(255, 230, 150, 200), width=2)
            im.alpha_composite(layer)
            text(im, (31, 16), f'{s} s', 20, (255, 230, 150), stroke=2, anchor='mm', italic=0.12)
        pic(bd / f'cdp_{s}.png', (62, 32), pill)
    pic(bd / 'ko.png', (w, 60), lambda im: text(im, (w / 2, 30), 'K.O.', 38, KO_RED, stroke=4, anchor='mm', italic=0.15,
                                                shadow=True))


def shortcut_widgets(names, bd, image, base):
    w0, h0 = CW, card_rects('transform')[0][3]
    ps = w0 - 10
    card_art(bd, w0, h0)
    # names: forms by fighter key (the form's title, else the fighter), teammates by fighter key
    for key, full in names['fighter'].items():
        nm, _, paren = full.partition(' (')
        form = names['form'].get(key) or nm
        pic(bd / f'fn_{key}.png', (w0, 56), lambda c, s=form: two_lines(c, s, w0, 22, 17, WHITE))  # one size for all
        pic(bd / f'sn_{key}.png', (w0, 40), lambda c, s=nm: text(c, (w0 / 2, 20), s, 22, WHITE, stroke=2, anchor='mm',
                                                                  italic=0.15, max_w=w0 - 10))
    out, taps = [], []
    for key in ('transform', 'switch'):
        tf = key == 'transform'
        for i, (x, y, w, h) in enumerate(card_rects(key)):
            f = FACES[i]
            mid = ('tf' if tf else 'sw') + f
            slot = f'sz.{"tf" if tf else "sw"}{i}'
            ok = f'{mid}.on'
            prog = 'tf.prog' if tf else 'sw.prog'
            pr = [x + 5, y + 5, ps, ps]
            out += [image([x, y, w, h], 'bt/card.png', need_bind=ok),
                    {'type': 'image', 'rect': pr, 'src_bind': f'{slot}_bustg', 'src_hold': False,
                     'need_bind': f'{mid}.grey'},
                    {'type': 'image', 'rect': pr, 'src_bind': f'{slot}_bust', 'src_hold': False,
                     'need_bind': f'{mid}.col'},
                    ]
            if not tf:  # switching is only a cooldown: colour comes back from the bottom up as it runs out
                out.append({'type': 'image', 'rect': pr, 'src_bind': f'{slot}_bust', 'src_hold': False,
                            'fill_bind': prog, 'max': 10000, 'need_bind': f'{mid}.filling'})
            if tf:
                out += [img([x, y + 5 + ps, w, 56], 'file:art/bt/fn_%d.png', f'{slot}_key', ok),
                        img([x + 9, y + 9, 44, 44], 'file:art/bt/cb_%d.png', f'{slot}_cost', ok),
                        img([x, y + ps - 22, w, 30], 'file:art/bt/need_%d.png', f'{mid}.need', f'{mid}.shortnc')]
            else:
                out += [img([x, y + 5 + ps + 2, w, 40], 'file:art/bt/sn_%d.png', f'{slot}_key', ok),
                        {'type': 'rect', 'rect': [x + 12, y + ps + 49, w - 24, 8], 'color': '#FF141414', 'frame': 0,
                         'need_bind': ok},
                        {'type': 'bar', 'rect': [x + 13, y + ps + 50, w - 26, 6], 'bind': f'{mid}.fill', 'max': 10000,
                         'color': '#FF7CE846', 'bg': '#FF141414', 'frame': 0, 'need_bind': f'{mid}.hp_ok'},
                        image([x, y + 5 + ps / 2 - 30, w, 60], 'bt/ko.png', need_bind=f'{mid}.ko')]
            if not tf:  # countdown pill for the switch cooldown (forms just stay grey until usable)
                out.append(img([x + w - 68, y + 8, 62, 32], 'file:art/bt/cdp_%d.png', 'sz.sw_cd',  # top corner, off the face
                               f'{mid}.filling'))
            out.append(image([x - 16, y - 16, w + 32, h + 32], 'bt/card_ring.png', need_bind=f'{mid}.col'))
            taps.append((mid, [x, y, w, h]))
    # panel headers: your Skill Count (transform), switch state (switch)
    x0, y0, x1, y1 = PANELS['transform']
    g0 = A('T_UI_BuNum_00')
    dw = int(g0.width * 48 / g0.height)
    adv = int(dw * 0.78)
    for n in range(10):
        fit(A(f'T_UI_BuNum_{n:02d}'), dw, 48).save(bd / f'hn_{n}.png')
    out += [img([x1 - 62, y0 + 7, dw, 48], 'file:art/bt/hn_%d.png', 'skill.raw', 'bt.sk1'),
            img([x1 - 62, y0 + 7, dw, 48], 'file:art/bt/hn_%d.png', 'skill.raw.d1', 'bt.sk2'),
            img([x1 - 62 + adv, y0 + 7, dw, 48], 'file:art/bt/hn_%d.png', 'skill.raw.d0', 'bt.sk2')]
    sx0, sy0, sx1, sy1 = PANELS['switch']
    for name, tex in (('swi_on', 'T_UI_Team_Icon_Timer'), ('swi_off', 'T_UI_Team_Icon_Timer_Off')):
        fit(A(tex), 46, 46).save(bd / f'{name}.png')
    pic(bd / 'sw_ready.png', (200, 40), lambda c: text(c, (190, 20), 'Ready', 26, (230, 255, 120), stroke=2, anchor='rm',
                                                       italic=0.12))
    for s in range(1, 61):
        pic(bd / f'swh_{s}.png', (200, 40), lambda c, s=s: text(c, (190, 20), f'{s} s', 26, (255, 160, 90), stroke=2,
                                                               anchor='rm', italic=0.12))
    # v0.39.2: no "Ready" / countdown in the header while the story locks switching
    out += [image([sx0 + 14, sy0 + 8, 46, 46], 'bt/swi_on.png', need_bind='sw.hdron'),
            image([sx0 + 14, sy0 + 8, 46, 46], 'bt/swi_off.png', need_bind='!sw.hdron'),
            image([sx1 - 208, sy0 + 11, 200, 40], 'bt/sw_ready.png', need_bind='sw.hdron'),
            img([sx1 - 208, sy0 + 11, 200, 40], 'file:art/bt/swh_%d.png', 'sz.sw_cd', 'sw.hdrwait')]
    # nothing to show: one calm line in the panel instead of four empty frames
    for key, title, sub, gate in (('transform', 'No transformations', 'This fighter has no other forms', 'tf.none'),
                                  ('switch', 'Fighting solo', 'No teammates to switch to', 'sw.solo'),
                                  # Episode missions that script these themselves (TeamSetting bNoFormChange / bNoChange)
                                  ('transform', 'Locked in this battle', 'The story decides when you transform', 'tf.lock'),
                                  ('switch', 'Locked in this battle', 'The story decides who fights', 'sw.lock')):
        x0, y0, x1, y1 = PANELS[key]
        box = (x0 + 6, y0 + 58, x1 - 6, y1 - 6)
        cover = base.crop(box)
        text(cover, (cover.width / 2, cover.height / 2 - 16), title, 30, (220, 228, 245), stroke=3, anchor='mm',
             italic=0.18)
        text(cover, (cover.width / 2, cover.height / 2 + 22), sub, 20, (170, 185, 210), black=False, anchor='mm')
        name = f'{"lock" if gate.endswith("lock") else "none"}_{key}'
        cover.save(bd / f'{name}.png')
        out.append(image([box[0], box[1], box[2] - box[0], box[3] - box[1]], f'bt/{name}.png', need_bind=gate))
    return out, taps


# ---------- move tiles ----------
def tile_widgets(mid, names, bd, image):
    x, y, w, h = RECTS[mid]
    cx = x + w // 2
    big = mid == 'ub'
    out = []
    table = names['skills_by_forte_id'] if mid in ('s1', 's2') else names.get(mid, {})
    bind = f'sz.{mid}' if mid in ('s1', 's2') else f'mv.{mid}'  # v0.30: the pawn's real moves
    ny = y + (148 if big else 130 if mid in ('s1', 's2') else 112)  # skills: name centred above the cost
    size = 40 if big else 34
    nr = [x + 6, ny - 34, w - 12, 68]

    def name_pic(path, s):
        pic(path, (nr[2], nr[3]), lambda c: text(c, (nr[2] / 2, 34), s, size, WHITE, stroke=3, anchor='mm', italic=0.15,
                                                 shadow=True, max_w=w - 30))
    name_pic(bd / f'{mid}_slot.png', SLOT[mid])
    pre = 'b1' if mid == 'b2' else mid       # Blast 1 and 2 share one picture set (move codes, same size)
    if mid != 'b2':
        for key, s in table.items():
            name_pic(bd / f'{pre}n_{key}.png', s)
    out += [image(nr, f'bt/{mid}_slot.png', need_bind=f'!{mid}.named'),
            img(nr, f'file:art/bt/{pre}n_%d.png', bind, f'{mid}.named')]
    if mid in ('b1', 'b2', 'ub'):
        pr = [x + 6, y + (178 if big else 138), w - 12, 40]
        for key, s in names['blast_category'].items():
            col = CAT_COLORS.get(key, (140, 255, 120))
            pic(bd / f'{mid}c_{key}.png', (pr[2], pr[3]),
                lambda c, s=s, col=col: tag_pill(c, pr[2] // 2, 4, s.upper(), col))
        er = [x + 6, y + (224 if big else 180), w - 12, 30]
        for key, s in names['blast_ability'].items():
            if s == 'None':
                continue
            pic(bd / f'{mid}e_{key}.png', (er[2], er[3]),
                lambda c, s=s: text(c, (er[2] / 2, 15), s, 20, SOFT, black=False, anchor='mm', max_w=er[2] - 8))
        out += [img(pr, f'file:art/bt/{mid}c_%d.png', f'sz.{mid}cat', f'{mid}.tagged'),
                img(er, f'file:art/bt/{mid}e_%d.png', f'sz.{mid}abil', f'{mid}.effect')]
    sr = [x + 10, y + h - 56, w - 20, 44]
    if mid in ('b1', 'b2'):
        seg_on, seg_off = A('T_UI_SpGauge_00'), A('T_UI_SpGauge_Base')
        for n in range(1, 6):
            span = n * 50 - 4
            off, on = Image.new('RGBA', (span, 22)), Image.new('RGBA', (span, 22))
            for i in range(n):
                off.alpha_composite(fit(seg_off, 46, 22), (i * 50, 0))
                on.alpha_composite(fit(seg_on, 46, 22), (i * 50, 0))
            off.save(bd / f'segoff_{n}.png')
            on.save(bd / f'segon_{n}.png')
            r = [cx - (n * 50) // 2, y + h - 84, span, 22]
            out += [image(r, f'bt/segoff_{n}.png', need_bind=f'{mid}.seg{n}'),
                    {'type': 'bar', 'rect': r, 'bind': f'{mid}.prog', 'max': 10000, 'image': f'file:art/bt/segon_{n}.png',
                     'color': '#00000000', 'bg': '#00000000', 'frame': 0, 'need_bind': f'{mid}.seg{n}'}]
        for v in range(1, 101):
            k = f'{v // 10}' if v % 10 == 0 else f'{v / 10:.1f}'
            pic(bd / f'{mid}nd_{v}.png', (sr[2], sr[3]),
                lambda c, k=k: text(c, (sr[2] / 2, 22), f'× Need {k} more Ki', 24, NEED, stroke=2, anchor='mm', italic=0.1))
    elif mid in ('s1', 's2'):
        cr = [cx - 120, y + h - 112, 240, 62]
        for v in range(0, 21):
            def draw(c, v=v):
                xs = 60 - (int(A('T_UI_BuNum_00').width * 50 / 72 * 0.78) if v >= 10 else 0)
                bunum(c, v, xs, 6, 50)
                text(c, (108, 32), 'Skill', 24, (170, 210, 255), anchor='lm', italic=0.15)
            pic(bd / f'{mid}cs_{v}.png', (cr[2], cr[3]), draw)
            if v:
                pic(bd / f'{mid}nd_{v}.png', (sr[2], sr[3]),
                    lambda c, v=v: text(c, (sr[2] / 2, 22), f'× Need {v} more Skill', 24, NEED, stroke=2, anchor='mm',
                                        italic=0.1))
        out.append(img(cr, f'file:art/bt/{mid}cs_%d.png', f'{mid}.costv', f'{mid}.costok'))
    pic(bd / f'{mid}_ready.png', (sr[2], sr[3]), lambda c: text(c, (sr[2] / 2, 22), 'READY', 28, GREEN_T, stroke=3,
                                                                 anchor='mm', italic=0.15))
    if big:
        # the Ultimate Blast waits on Sparking!: its gauge lives in this tile
        bx, bw, by = cx - 180, 360, y + h - 198
        fill = Image.new('RGBA', (bw, 22))
        ImageDraw.Draw(fill).polygon([(15, 3), (bw, 3), (bw - 12, 19), (3, 19)], fill=(186, 90, 255, 255))
        fill.save(bd / 'spf.png')
        spark_frame(w, h, pad=18, seed=3, bolts=12).save(bd / 'ub_spark.png')
        spark_banner(340, 58).save(bd / 'ub_spban.png')
        pic(bd / 'spk_on.png', (300, 36), lambda c: text(c, (150, 18), 'SPARKING!', 22, (220, 170, 255), anchor='mm',
                                                         italic=0.15))
        pic(bd / 'ub_need.png', (sr[2], sr[3]), lambda c: text(c, (sr[2] / 2, 22), 'Sparking! required', 24, NEED,
                                                               stroke=2, anchor='mm', italic=0.1))
        out += [{'type': 'bar', 'rect': [bx, by, bw, 22], 'bind': 'bt.spk', 'max': 10000, 'image': 'file:art/bt/spf.png',
                 'color': '#00000000', 'bg': '#00000000', 'frame': 0, 'need_bind': 'gauge.ready'},
                image([cx - 150, y + h - 236, 300, 36], 'bt/spk_on.png', need_bind='bt.spkon'),
                # Sparking! Mode active: the Ultimate tile is charged with lightning and wears a SPARKING! plate
                image([x - 18, y - 18, w + 36, h + 36], 'bt/ub_spark.png', need_bind='bt.spkon'),
                image([cx - 170, y + h - 256, 340, 58], 'bt/ub_spban.png', need_bind='bt.spkon'),  # replaces the label
                image(sr, 'bt/ub_need.png', need_bind='ub.shortv'), image(sr, f'bt/{mid}_ready.png', need_bind='ub.ready')]
    else:
        out += [image(sr, f'bt/{mid}_ready.png', need_bind=f'{mid}.ready'),
                img(sr, f'file:art/bt/{mid}nd_%d.png', f'{mid}.needv', f'{mid}.shortv')]
    # v0.39.5: the mission forbids this move for now (it unlocks during the battle)
    pic(bd / f'{mid}_lock.png', (sr[2], sr[3]), lambda c: text(c, (sr[2] / 2, 22), 'Locked for now', 24, (190, 200, 225),
                                                               stroke=2, anchor='mm', italic=0.1))
    out.append(image(sr, f'bt/{mid}_lock.png', need_bind=f'{mid}.lock'))
    pad = 20
    ring = Image.new('RGBA', (w + 2 * pad, h + 2 * pad))
    box = [pad, pad, pad + w, pad + h]
    glow(ring, box, ORANGE, 14, 170)
    layer = Image.new('RGBA', ring.size)
    ImageDraw.Draw(layer).rounded_rectangle(box, radius=16, outline=ORANGE + (255,), width=3)
    ring.alpha_composite(layer)
    ring.save(bd / f'{mid}_ring.png')
    dim = Image.new('RGBA', (w, h))
    ImageDraw.Draw(dim).rounded_rectangle([0, 0, w - 1, h - 1], 16, fill=(4, 8, 20, 90))
    dim.save(bd / f'{mid}_dim.png')
    out += [image([x - pad, y - pad, w + 2 * pad, h + 2 * pad], f'bt/{mid}_ring.png', need_bind=f'{mid}.ready'),
            image([x, y, w, h], f'bt/{mid}_dim.png', need_bind=f'{mid}.dimx')]
    return out


def sent_pic(path, w, h):
    im = Image.new('RGBA', (w, h))
    layer = Image.new('RGBA', (w, h))
    d = ImageDraw.Draw(layer)
    d.rounded_rectangle([1, 1, w - 2, h - 2], 16, outline=(255, 255, 255, 255), width=4)
    d.rounded_rectangle([w // 2 - 70, h - 64, w // 2 + 70, h - 18], 23, fill=(0, 0, 0, 200), outline=(255, 255, 255, 230), width=3)
    im.alpha_composite(layer)
    text(im, (w / 2, h - 41), 'SENT', 26, WHITE, stroke=0, anchor='mm', italic=0.18)
    im.save(path)


def waiting(path, box, title, sub):
    x0, y0, x1, y1 = box
    bg = background().crop(box)
    panel(bg, [6, 6, x1 - x0 - 6, y1 - y0 - 6], fill=(4, 10, 26, 200), outline=(120, 170, 255, 70), r=18)
    cx, cy = (x1 - x0) / 2, (y1 - y0) / 2
    text(bg, (cx, cy - 24), title, 52, WHITE, stroke=3, anchor='mm', italic=0.2, shadow=True)
    text(bg, (cx, cy + 42), sub, 26, (200, 214, 240), black=False, anchor='mm')
    bg.save(path)
    return bg


def points(fighter):
    """Transform wait (StyleChange): pawn +0x2A44 seconds waited, +0x2A4C the full wait."""
    return {'tfcd.wait': {'type': 'f32', 'ptr': fighter + ['0x2A44']},
            'tfcd.max': {'type': 'f32', 'ptr': fighter + ['0x2A4C']}}


def derived():
    out = [{'name': 'bt.sk1', 'expr': 'gauge.ready && skill.raw < 10'},
           {'name': 'bt.sk2', 'expr': 'gauge.ready && skill.raw >= 10'},
           {'name': 'bt.spk', 'expr': 'gauge.ready ? round(clamp(spark.raw / ki.max, 0, 1) * 10000) : 0'},
           {'name': 'bt.spkon', 'expr': 'gauge.ready && spark.raw > 0'},
           {'name': 'sw.icon', 'expr': 'team.ok && sz.sw_cd <= 0 && sw.count > 0'},
           {'name': 'sw.solo', 'expr': 'battle.live && sz.team_n <= 1'},
           {'name': 'tf.lock', 'expr': 'battle.live && (sz.ep_noform >= 1 || sz.tut >= 1) && tf.none < 1'},  # v0.40.10: the opening tutorial too
           {'name': 'sw.lock', 'expr': 'battle.live && sz.ep_nochange >= 1 && sw.solo < 1'},
           {'name': 'sw.hdron', 'expr': 'team.ok && sz.sw_cd <= 0 && sw.count > 0 && sz.ep_nochange < 1'},
           {'name': 'sw.hdrwait', 'expr': 'team.ok && sz.sw_cd > 0 && sw.count > 0 && sz.ep_nochange < 1'},
           {'name': 'sw.prog', 'expr': 'sz.sw_cd > 0 && cd.max > 0 ? round(clamp(cd.wait / cd.max, 0, 1) * 10000) : 10000'},
           {'name': 'tf.cdok', 'expr': 'tfcd.max > 0 && tfcd.max < 600 && tfcd.wait >= 0'},
           {'name': 'tf.cdleft', 'expr': 'battle.live && tf.cdok ? ceil(clamp(tfcd.max - tfcd.wait, 0, 60)) : 0'},
           {'name': 'tf.cool', 'expr': 'tf.cdleft > 0'},
           {'name': 'tf.prog', 'expr': 'tf.cool ? round(clamp(tfcd.wait / tfcd.max, 0, 1) * 10000) : 10000'}]
    for mid in ('b1', 'b2'):
        out.append({'name': f'{mid}.nseg', 'expr': f'clamp(ceil({mid}.costv / 10), 1, 5)'})
        out += [{'name': f'{mid}.seg{n}', 'expr': f'{mid}.costok && {mid}.costv > 0 && {mid}.nseg == {n}'} for n in range(1, 6)]
    for i, f in enumerate(FACES):
        out += [{'name': f'tf{f}.on', 'expr': f'battle.live && sz.tf{i}_ok >= 1'},
                {'name': f'tf{f}.col', 'expr': f'tf{f}.on && tf{f}.ready && tf.cool < 1'},
                {'name': f'tf{f}.filling', 'expr': f'tf{f}.on && tf.cool'},
                {'name': f'tf{f}.grey', 'expr': f'tf{f}.on && (tf.cool || tf{f}.short)'},
                {'name': f'tf{f}.shortnc', 'expr': f'tf{f}.on && tf{f}.short && tf.cool < 1'},
                {'name': f'sw{f}.on', 'expr': f'battle.live && sz.sw{i}_ok >= 1'},
                {'name': f'sw{f}.col', 'expr': f'sw{f}.on && sw{f}.ready'},
                {'name': f'sw{f}.filling', 'expr': f'sw{f}.on && sw{f}.cool'},
                {'name': f'sw{f}.grey', 'expr': f'sw{f}.on && (sw{f}.cool || sw{f}.ko)'}]
    return out
