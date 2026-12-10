"""HUD tab in the v0.23 design language: a pixel match for tools/mockups/m_hud.py (docs/design/mockup_hud.png).

Static parts are baked into the page picture; everything that changes is a widget drawn from pictures
made here with the same helpers as the mockup (theme.py), so the live page looks exactly like the design.
You on top, your opponent (the fighter you target) below, mirrored.
"""
import theme as _theme
from theme import (Image, ImageDraw, W, A, fit, glow, panel, text, tabs, background, spark_frame, spark_banner,
                   WHITE, CYAN, INK)

TOP_Y = (22, 492)
SIDE_H = 452
NAME_H = 92          # name + form picture height
KI_LBL = (255, 226, 90)


def lit_icon(icon):
    """The transform icon when a form is ready: cyan glow ring, blue disc, the arrow brightened (like the lit switch)."""
    from PIL import ImageEnhance, ImageFilter
    w, h = icon.size
    out = Image.new('RGBA', (w, h))
    ring = Image.new('RGBA', (w, h))
    ImageDraw.Draw(ring).ellipse([6, 6, w - 7, h - 7], outline=(110, 220, 255, 255), width=5)
    out.alpha_composite(ring.filter(ImageFilter.GaussianBlur(4)))
    ImageDraw.Draw(out).ellipse([8, 8, w - 9, h - 9], fill=(24, 74, 150, 255), outline=(150, 230, 255, 255), width=3)
    k = w / 80
    ImageDraw.Draw(out).polygon([(40 * k, 17 * k), (57 * k, 40 * k), (47 * k, 40 * k), (47 * k, 52 * k), (40 * k, 64 * k),
                                 (33 * k, 52 * k), (33 * k, 40 * k), (23 * k, 40 * k)], fill=(255, 255, 255, 255))
    return out


def ImageChops_lighter_mask(icon):
    """Mask of the icon's light strokes (the arrow), not its dark disc."""
    lum = icon.convert('L')
    a = icon.split()[3]
    m = lum.point(lambda v: 255 if v > 40 else 0)
    from PIL import ImageChops
    return ImageChops.multiply(m, a)


def geom(flip):
    fx = W - 24 - 360 if flip else 34
    ix = 40 if flip else 400
    iw = W - 24 - 400 - 30 if flip else W - 24 - 400 - 16
    return fx, ix, iw


def slant_fill(w, h, col, slant=16, flip=False):
    """The lit part of the mockup's slanted bar at 100 %, alone on a transparent picture (bar `image`)."""
    im = Image.new('RGBA', (w, h))
    d = ImageDraw.Draw(im)
    if flip:
        d.polygon([(slant, 3), (w - 3, 3), (w - slant - 1, h - 3), (3, h - 3)], fill=col)
    else:
        d.polygon([(slant + 3, 3), (w, 3), (w - slant, h - 3), (3, h - 3)], fill=col)
    d.line([(slant + 6, 6), (w - slant - 8, 6)], fill=(255, 255, 255, 90), width=3)
    return im


def slant_track(im, x, y, w, h, back=(18, 20, 28, 235), slant=16):
    layer = Image.new('RGBA', im.size)
    d = ImageDraw.Draw(layer)
    pts = [(x + slant, y), (x + w, y), (x + w - slant, y + h), (x, y + h)]
    d.polygon(pts, fill=back)
    d.polygon(pts, outline=(255, 255, 255, 120))
    im.alpha_composite(layer)


def bust_bindings(side):
    return ('sz.bust', 'sz.face_ok') if side == 'me' else ('sz.op_bust', 'sz.op_ok')


def text_art(path, size, draw):
    """A transparent picture of `size`; draw(im) paints into it."""
    im = Image.new('RGBA', size)
    draw(im)
    im.save(path, optimize=True)


def hud_page(names, art, image, save_page, tab_taps):
    """Returns the HUD page. `art` is the package art folder; image/save_page come from design.py."""
    hd = art / 'hud'
    hd.mkdir(exist_ok=True)
    im = background()
    widgets = []
    # Skill Count digits (T_UI_BuNum_00..09) at the mockup's 112 px height.
    g0 = A('T_UI_BuNum_00')
    dw = int(g0.width * 112 / g0.height)
    adv = int(dw * 0.78)
    for n in range(10):
        fit(A(f'T_UI_BuNum_{n:02d}'), dw, 112).save(hd / f'bn_{n}.png', optimize=True)
    # HP digits: one picture per character, tabular, in the mockup's HP style (30 px, outline 3, sheared).
    hp_chars = {str(n): str(n) for n in range(10)}
    hp_chars.update({'c': ',', 's': '/'})
    from theme import font
    f30 = font(30)
    cw = {k: int(round(f30.getlength(v))) for k, v in hp_chars.items()}
    dig = max(cw[str(n)] for n in range(10))
    sp = int(round(f30.getlength(' ')))
    PAD = 14
    top = f30.getbbox('0', anchor='ls')[1]
    base = int(round(30 - top / 2))          # digits sit centred on the cell's middle, all on one baseline
    for k, v in hp_chars.items():
        w = (dig if k.isdigit() else cw[k]) + 2 * PAD
        cell = Image.new('RGBA', (w, 60))
        ImageDraw.Draw(cell).text((PAD + ((dig if k.isdigit() else cw[k]) - cw[k]) / 2, base), v, font=f30,
                                  fill=WHITE, stroke_width=3, stroke_fill=INK, anchor='ls')
        # the same shear text() applies to a whole line, about the cell's middle
        cell = cell.transform(cell.size, Image.AFFINE, (1, 0.12, -0.12 * 30, 0, 1, 0), Image.BICUBIC)
        cell.save(hd / f'hp_{k}.png')

    def hp_number(value, right, y, gate, count=6):
        """Right-aligned `value` ending at `right` (the digit_derived `.d<i>` / `.s<i>` values)."""
        out, x = [], right
        for i in range(count):
            if i == 3:
                x -= cw['c']
                out.append(image([x - PAD, y - 30, cw['c'] + 2 * PAD, 60], 'hud/hp_c.png', need_bind=f'{value}.s3'))
            x -= dig
            need = gate if i == 0 else f'{value}.s{i}'
            out.append({'type': 'image', 'rect': [x - PAD, y - 30, dig + 2 * PAD, 60],
                        'src_format': 'file:art/hud/hp_%d.png', 'bind': f'{value}.d{i}', 'src_hold': False,
                        'need_bind': need})
        return out, x

    # Ki "Ki  2.6 / 5" in tenths, both alignments; switch "Ready" / "N s"; transform states.
    for t in range(51):
        s = f'Ki  {t // 10}.{t % 10} / 5'
        text_art(hd / f'ki_l_{t}.png', (230, 60), lambda c, s=s: text(c, (10, 30), s, 30, KI_LBL, stroke=3, anchor='lm', italic=0.12))
        text_art(hd / f'ki_r_{t}.png', (230, 60), lambda c, s=s: text(c, (220, 30), s, 30, KI_LBL, stroke=3, anchor='rm', italic=0.12))
    text_art(hd / 'sw_ready.png', (240, 50), lambda c: text(c, (10, 25), 'Ready', 30, (230, 255, 120), stroke=2, anchor='lm', italic=0.12))
    # v0.38.2: Episode Battles that lock switching / transforming (module sz.ep_nochange / sz.ep_noform)
    for k in ('sw', 'tf'):
        text_art(hd / f'{k}_lock.png', (300, 50), lambda c, k=k: text(c, (10, 25), 'Locked' if k == 'sw' else 'Locked in this battle', 24, (255, 150, 120),
                                                               black=False, anchor='lm', italic=0.12))
    text_art(hd / 'sw_solo.png', (240, 50), lambda c: text(c, (10, 25), 'No team', 24, (120, 132, 156), black=False, anchor='lm', italic=0.12))
    for c_ in range(1, 61):
        text_art(hd / f'sw_{c_}.png', (240, 50), lambda c, c_=c_: text(c, (10, 25), f'{c_} s', 30, (255, 160, 90), stroke=2, anchor='lm', italic=0.12))
    tf_states = {'none': 'No forms', '0': 'Not enough skill'}
    tf_states.update({str(n): f'{n} form{"s" if n > 1 else ""} ready' for n in range(1, 5)})
    for k, s in tf_states.items():
        col = WHITE if k not in ('none', '0') else (150, 160, 180)
        text_art(hd / f'tf_{k}.png', (300, 50), lambda c, s=s, col=col: text(c, (10, 25), s, 26, col, stroke=2, anchor='lm', black=False))
    # Icons: switch ready (with glow) / off; transform lit / dimmed.
    on = Image.new('RGBA', (124, 124))
    glow(on, [28, 28, 98, 98], (240, 240, 120), 10, 160)
    on.alpha_composite(fit(A('T_UI_Team_Icon_Timer'), 96, 96), (14, 14))
    on.save(hd / 'sw_on.png')
    off = Image.new('RGBA', (124, 124))
    off.alpha_composite(fit(A('T_UI_Team_Icon_Timer_Off'), 96, 96), (14, 14))
    off.save(hd / 'sw_off.png')
    fil = Image.new('RGBA', (124, 124))
    fil.alpha_composite(fit(A('T_UI_Team_Icon_Timer'), 96, 96), (14, 14))
    fil.save(hd / 'sw_fill.png')
    tfi = fit(A('HUDA_StyleChange_Icon'), 80, 80)
    lit_icon(tfi).save(hd / 'tf_on.png')
    dim = tfi.copy()
    dim.putalpha(dim.split()[3].point(lambda a: a * 35 // 100))
    dim.save(hd / 'tf_off.png')

    for side, y0, flip in (('me', TOP_Y[0], False), ('op', TOP_Y[1], True)):
        fx, ix, iw = geom(flip)
        al = 'rm' if flip else 'lm'
        nx = ix + iw - 20 if flip else ix + 20
        g = f'{side}.hud'
        # ---- static: panel, halftone gauge base, name plate, tracks, labels ----
        panel(im, [24, y0, W - 24, y0 + SIDE_H], fill=(4, 10, 26, 170), outline=(120, 170, 255, 70), r=18)
        mg = fit(A('T_UI_MainGauge_Base'), 1100, 252)
        im.alpha_composite(mg.transpose(Image.FLIP_LEFT_RIGHT) if flip else mg, (70, y0 + 96))
        nb = fit(A('T_UI_NameBase'), iw, 54)
        im.alpha_composite(nb.transpose(Image.FLIP_LEFT_RIGHT) if flip else nb, (ix, y0 + 36))
        slant_track(im, ix, y0 + 140, iw, 54)
        # v0.37 polish: HP, Ki and Sparking! rows share one outer edge; labels sit in a 170 px column on it
        barw = iw - 170
        sw = barw // 5
        kx = ix + (iw - barw if flip else 0)
        for i in range(5):
            im.alpha_composite(fit(A('T_UI_SpGauge_Base'), sw - 6, 40), (kx + i * sw, y0 + 214))
        spx, spw = kx, sw * 5 - 6
        slant_track(im, spx, y0 + 278, spw, 26)
        lx = ix if flip else ix + iw
        text(im, (lx, y0 + 291), 'SPARKING!', 22, (130, 120, 170), anchor='lm' if flip else 'rm', italic=0.15)
        sx = ix + (40 if flip else 0)
        text(im, (sx + 104, y0 + 352), 'SWITCH', 22, (210, 220, 150), anchor='lm', italic=0.15)
        tx = sx + 340
        text(im, (tx + 92, y0 + 352), 'TRANSFORM', 22, (170, 210, 255), anchor='lm', italic=0.15)
        # ---- tag (YOU / OPPONENT, or the CPU sides in CPU vs CPU) ----
        for k, s, col in (('p', 'OPPONENT' if flip else 'YOU', (255, 120, 100) if flip else (255, 170, 80)),
                          ('c', 'CPU 2' if flip else 'CPU 1', (255, 120, 100) if flip else (255, 170, 80))):
            text_art(hd / f'tag_{side}_{k}.png', (iw, 40),
                     lambda c, s=s, col=col: text(c, (nx - ix, 20), s, 20, col, anchor=al, italic=0.15))
        widgets += [image([ix, y0 + 2, iw, 40], f'hud/tag_{side}_p.png', need_bind='!w.cpu'),
                    image([ix, y0 + 2, iw, 40], f'hud/tag_{side}_c.png', need_bind='w.cpu')]
        # ---- portrait: bust from the module, then the blue arc over it, then the Skill Count ----
        # Sparking! Mode active (the gauge only holds a value while it drains): electric frame around this side,
        # a violet aura behind the fighter and a SPARKING! plate over the Ki row.
        if side == 'me':
            spark_frame(W - 48, SIDE_H, pad=12).save(hd / 'sp_frame.png')
            au = Image.new('RGBA', (360, 360))
            ImageDraw.Draw(au).ellipse([40, 40, 320, 320], fill=(170, 90, 255, 150))
            au.filter(__import__('PIL.ImageFilter', fromlist=['x']).GaussianBlur(40)).save(hd / 'sp_aura.png')
        widgets += [image([12, y0 - 12, W - 24, SIDE_H + 24], 'hud/sp_frame.png', need_bind=f'{side}.spkon'),
                    image([fx - 5, y0 + 1, 360, 360], 'hud/sp_aura.png', need_bind=f'{side}.spkon')]
        bust, ok = bust_bindings(side)
        widgets.append({'type': 'image', 'rect': [fx + 10, y0 + 16, 330, 330], 'src_bind': bust,
                        'src_hold': False, 'need_bind': ok})
        ax = fx + (130 if flip else -40)
        arc = fit(A('T_UI_BuGauge_Base'), 300, 230)
        lit = fit(A('T_UI_BuGauge_00'), 300, 230)
        if flip:
            arc, lit = arc.transpose(Image.FLIP_LEFT_RIGHT), lit.transpose(Image.FLIP_LEFT_RIGHT)
        # the arc runs off the canvas edge in the design: keep only its on-screen part
        cl, cr = max(0, -ax), max(0, ax + 300 - W)
        arc, lit = arc.crop((cl, 0, 300 - cr, 230)), lit.crop((cl, 0, 300 - cr, 230))
        arc.save(hd / f'arc_{side}.png')
        lit.save(hd / f'arcl_{side}.png')
        ar = [ax + cl, y0 + 210, 300 - cl - cr, 230]
        widgets.append(image(ar, f'hud/arc_{side}.png', need_bind=g))  # reaches past the waiting panel: gate it
        # the lit arc rises with progress toward the next Skill Count (full at the fighter's cap)
        widgets.append({'type': 'bar', 'rect': ar, 'bind': f'{side}.skp', 'max': 10000,
                        'fill_dir': 'up', 'image': f'file:art/hud/arcl_{side}.png', 'color': '#00000000',
                        'bg': '#00000000', 'frame': 0, 'need_bind': g})
        bx = fx + (210 if flip else 40)
        b2 = min(bx, W - adv - dw)  # two digits stay on the canvas
        widgets += [{'type': 'image', 'rect': [bx, y0 + 318, dw, 112], 'src_format': 'file:art/hud/bn_%d.png',
                     'bind': f'{side}.sk', 'src_hold': False, 'need_bind': f'{side}.sk1only'},
                    {'type': 'image', 'rect': [b2, y0 + 318, dw, 112], 'src_format': 'file:art/hud/bn_%d.png',
                     'bind': f'{side}.sk.d1', 'src_hold': False, 'need_bind': f'{side}.sk2'},
                    {'type': 'image', 'rect': [b2 + adv, y0 + 318, dw, 112], 'src_format': 'file:art/hud/bn_%d.png',
                     'bind': f'{side}.sk.d0', 'src_hold': False, 'need_bind': f'{side}.sk2'}]
        # SKILL sits on the number's baseline on its inner side (right of it for you, left for the opponent)
        text_art(hd / f'skl_{side}.png', (120, 40),
                 lambda c: text(c, (120 if flip else 0, 36), 'SKILL', 20, (170, 210, 255), anchor='rb' if flip else 'lb', italic=0.15))
        if flip:
            widgets += [image([bx - 124, y0 + 388, 120, 40], f'hud/skl_{side}.png', need_bind=f'{side}.sk1only'),
                        image([b2 - 124, y0 + 388, 120, 40], f'hud/skl_{side}.png', need_bind=f'{side}.sk2')]
        else:
            widgets += [image([bx + dw + 2, y0 + 388, 120, 40], f'hud/skl_{side}.png', need_bind=f'{side}.sk1only'),
                        image([b2 + adv + dw + 2, y0 + 388, 120, 40], f'hud/skl_{side}.png', need_bind=f'{side}.sk2')]
        # ---- name + form ----
        for key, full in names['fighter'].items():
            # "Goku (Super)" -> Goku over "Super"; a transformation shows its form name instead
            nm, _, paren = full.partition(' (')
            form = names['form'].get(key) or paren.rstrip(')')

            def draw(c, nm=nm, form=form):
                text(c, (nx - ix, 63 - 38), nm, 38, WHITE, stroke=3, anchor=al, italic=0.15, shadow=True, max_w=iw - 60)
                if form:
                    text(c, (nx - ix, 108 - 38), form, 24, CYAN, black=False, anchor=al)
            text_art(hd / f'n_{side}_{key}.png', (iw, NAME_H), draw)
        widgets.append({'type': 'image', 'rect': [ix, y0 + 38, iw, NAME_H], 'src_format': f'file:art/hud/n_{side}_%d.png',
                        'bind': 'hm.key' if side == 'me' else 'ho.key', 'src_hold': False,
                        'need_bind': 'hm.named' if side == 'me' else 'ho.named'})
        # ---- HP ----
        slant_fill(iw, 54, (124, 232, 70, 255)).save(hd / f'hpf_{side}.png')
        widgets.append({'type': 'bar', 'rect': [ix, y0 + 140, iw, 54], 'bind': f'{side}.hfill', 'max': 10000,
                        'fill_dir': 'left' if flip else 'right', 'image': f'file:art/hud/hpf_{side}.png',
                        'color': '#00000000', 'bg': '#00000000', 'frame': 0, 'need_bind': g})
        # "32,718 / 40,000": max right-aligned, then " / ", then the current value right-aligned before it.
        if flip:
            end = ix + iw - 26
        else:
            end = ix + 26 + int(round(f30.getlength('32,718 / 40,000')))
        w_max, x = hp_number(f'{side}.hpm', end, y0 + 168, g, count=5)  # the pen must stop at the max's first digit
        widgets += w_max
        x -= sp
        x -= cw['s']
        widgets.append(image([x - PAD, y0 + 138, cw['s'] + 2 * PAD, 60], 'hud/hp_s.png', need_bind=g))
        x -= sp
        widgets += hp_number(f'{side}.hpc', x, y0 + 168, g)[0]
        # ---- Ki: five lit segments over the static empty ones ----
        segon = fit(A('T_UI_SpGauge_00'), sw - 6, 40)
        segon.save(hd / 'kiseg.png')
        for i in range(5):
            k = 4 - i if flip else i
            widgets.append({'type': 'bar', 'rect': [kx + k * sw, y0 + 214, sw - 6, 40], 'bind': f'{side}.kiseg{i}',
                            'max': 2000, 'fill_dir': 'left' if flip else 'right', 'image': 'file:art/hud/kiseg.png',
                            'color': '#00000000', 'bg': '#00000000', 'frame': 0, 'need_bind': g})
        widgets.append({'type': 'image', 'rect': [ix - 10 if flip else ix + iw - 220, y0 + 204, 230, 60],
                        'src_format': f'file:art/hud/ki_{"l" if flip else "r"}_%d.png', 'bind': f'{side}.kit',
                        'src_hold': False, 'need_bind': g})
        spark_banner(sw * 5 + 22, 56).save(hd / f'sp_ban_{side}.png')  # covers the slanted segment ends too
        widgets.append(image([kx - 14, y0 + 206, sw * 5 + 22, 56], f'hud/sp_ban_{side}.png', need_bind=f'{side}.spkon'))
        # ---- Sparking! ----
        slant_fill(spw, 26, (186, 90, 255, 255)).save(hd / f'spf_{side}.png')
        widgets.append({'type': 'bar', 'rect': [spx, y0 + 278, spw, 26], 'bind': f'{side}.spk', 'max': 10000,
                        'fill_dir': 'left' if flip else 'right', 'image': f'file:art/hud/spf_{side}.png',
                        'color': '#00000000', 'bg': '#00000000', 'frame': 0, 'need_bind': g})
        text_art(hd / f'spk_{side}.png', (220, 40),
                 lambda c: text(c, (10 if flip else 210, 20), 'SPARKING!', 22, (220, 170, 255), anchor='lm' if flip else 'rm', italic=0.15))
        widgets.append(image([lx - 10 if flip else lx - 210, y0 + 271, 220, 40], f'hud/spk_{side}.png',
                             need_bind=f'{side}.spkon'))
        # ---- Switch (the game's own ChangeWaitSecond timer) ----
        widgets += [image([sx - 14, y0 + 308, 124, 124], 'hud/sw_on.png', need_bind=f'{side}.swready'),
                    image([sx - 14, y0 + 308, 124, 124], 'hud/sw_off.png', need_bind=f'{side}.swoff'),
                    # v0.36: while the timer runs the lit icon fills from the bottom, like the game's own HUD
                    image([sx - 14, y0 + 308, 124, 124], 'hud/sw_fill.png', fill_bind=f'{side}.swprog', max=10000,
                          need_bind=f'{side}.swwait'),
                    image([sx + 94, y0 + 359, 240, 50], 'hud/sw_ready.png', need_bind=f'{side}.swready'),
                    image([sx + 94, y0 + 359, 240, 50], 'hud/sw_solo.png', need_bind=f'{side}.solo'),
                    image([sx + 94, y0 + 359, 300, 50], 'hud/sw_lock.png', need_bind=f'{side}.swlock'),
                    {'type': 'image', 'rect': [sx + 94, y0 + 359, 240, 50], 'src_format': 'file:art/hud/sw_%d.png',
                     'bind': f'{side}.cd', 'src_hold': False, 'need_bind': f'{side}.swwait'}]
        # ---- Transform ----
        widgets += [image([tx, y0 + 330, 80, 80], 'hud/tf_on.png', need_bind=f'{side}.tfon'),
                    image([tx, y0 + 330, 80, 80], 'hud/tf_off.png', need_bind=f'!{side}.tfon'),
                    image([tx + 82, y0 + 359, 300, 50], 'hud/tf_none.png', need_bind=f'{side}.tfnone'),
                    image([tx + 82, y0 + 359, 300, 50], 'hud/tf_lock.png', need_bind=f'{side}.tflock'),
                    {'type': 'image', 'rect': [tx + 82, y0 + 359, 300, 50], 'src_format': 'file:art/hud/tf_%d.png',
                     'bind': f'{side}.tfn', 'src_hold': False, 'need_bind': f'{side}.tfsome'}]
    # ---- waiting: before a battle one calm panel over both sides; no target, one over the opponent ----
    def waiting(path, box, title, sub):
        x0, y0_, x1, y1 = box
        bg = background().crop(box)
        panel(bg, [6, 6, x1 - x0 - 6, y1 - y0_ - 6], fill=(4, 10, 26, 200), outline=(120, 170, 255, 70), r=18)
        cx, cy = (x1 - x0) / 2, (y1 - y0_) / 2
        text(bg, (cx, cy - 24), title, 52, WHITE, stroke=3, anchor='mm', italic=0.2, shadow=True)
        text(bg, (cx, cy + 42), sub, 26, (200, 214, 240), black=False, anchor='mm')
        bg.save(path)
        return bg
    waiting(hd / 'wait.png', (18, 16, 1222, 950), 'Waiting for battle', 'Both fighters appear here when the battle starts')
    widgets.append(image([18, 16, 1204, 934], 'hud/wait.png', need_bind='!me.hud'))
    _theme.WAIT_DATA['hud'] = (waiting(hd / 'wait_data.png', (18, 16, 1222, 950), 'Waiting for game data',
                                       'Fighters appear here once your save has loaded'), (18, 16))
    waiting(hd / 'wait_op.png', (18, 486, 1222, 950), 'No opponent in sight', 'Your target appears here')
    widgets.append(image([18, 486, 1204, 464], 'hud/wait_op.png', need_bind='hud.noop'))
    tabs(im, 'HUD')
    return save_page(im, 'hud', widgets + tab_taps())


def hud_derived(sel):
    """Values the page above needs (sel(a, b) = your fighter's a, or in CPU vs CPU the left side's b)."""
    out = [{'name': 'hud.noop', 'expr': 'me.hud && op.hud < 1'}]
    for side in ('me', 'op'):
        wait = sel('cd.wait', 'cv.cdwait') if side == 'me' else sel('op.cdwait', 'cvo.cdwait')
        wmax = sel('cd.max', 'cv.cdmax') if side == 'me' else sel('op.cdmax', 'cvo.cdmax')
        solo = 'sz.team_n <= 1' if side == 'me' else 'sz.op_team_n <= 1'
        out += [
            {'name': f'{side}.cdok', 'expr': f'{wmax} > 0 && {wmax} < 600 && {wait} >= 0'},
            {'name': f'{side}.cd', 'expr': f'{side}.hud && {side}.cdok ? ceil(clamp({wmax} - {wait}, 0, 60)) : 0'},
            {'name': f'{side}.solo', 'expr': f'{side}.hud && ({solo})'},
            # the story's lock applies to your team only (Episode Battles; not in CPU vs CPU)
            {'name': f'{side}.swlock', 'expr': f'{side}.hud && {side}.solo < 1 && sz.ep_nochange >= 1 && w.mine' if side == 'me' else '0'},
            {'name': f'{side}.swready', 'expr': f'{side}.hud && {side}.solo < 1 && {side}.swlock < 1 && {side}.cd <= 0'},
            {'name': f'{side}.swwait', 'expr': f'{side}.hud && {side}.solo < 1 && {side}.swlock < 1 && {side}.cd > 0'},
            {'name': f'{side}.swoff', 'expr': f'{side}.hud && {side}.swready < 1'},
            {'name': f'{side}.swprog', 'expr': f'{side}.cdok ? round(clamp({wait} / {wmax}, 0, 1) * 10000) : 0'},
        ]
    # Transform: yours from the module's form list and your Skill Count; the opponent's from its own forms.
    out += [
        # v0.36: CPU vs CPU too (the module's fighter is CPU 1 there); Skill Count from this side's own value
        {'name': 'me.tfk', 'expr': 'me.hud && (w.mine || w.cpu) && sz.tf0_ok >= 0'},
        {'name': 'me.tfn', 'expr': ' + '.join(f'(sz.tf{i}_ok >= 1 && sz.tf{i}_cost <= me.sk)' for i in range(4))},
        {'name': 'me.tfforms', 'expr': ' + '.join(f'(sz.tf{i}_ok >= 1)' for i in range(4))},
        {'name': 'me.tflock', 'expr': 'me.tfk && me.tfforms >= 1 && (sz.ep_noform >= 1 || sz.tut >= 1) && w.mine'},
        {'name': 'me.tfnone', 'expr': 'me.tfk && me.tfforms < 1'},
        {'name': 'me.tfsome', 'expr': 'me.tfk && me.tfforms >= 1 && me.tflock < 1'},
        {'name': 'op.tfk', 'expr': 'op.hud && sz.otf0_ok >= 0'},
        {'name': 'op.tfn', 'expr': ' + '.join(f'(sz.otf{i}_ok >= 1 && sz.otf{i}_cost <= op.sk)' for i in range(4))},
        {'name': 'op.tfforms', 'expr': ' + '.join(f'(sz.otf{i}_ok >= 1)' for i in range(4))},
        {'name': 'op.tfnone', 'expr': 'op.tfk && op.tfforms < 1'},
        {'name': 'op.tfsome', 'expr': 'op.tfk && op.tfforms >= 1'},
        {'name': 'op.tflock', 'expr': '0'},
    ]
    out += [{'name': f'{s}.tfon', 'expr': f'{s}.tfsome && {s}.tfn >= 1'} for s in ('me', 'op')]
    return out


def hud_points(fighter, watch):
    """Switch timer points (pawn +0x2A48 ChangeWaitSecond, +0x2A50 its max) for you, your target and CPU sides."""
    return {
        'cd.wait': {'type': 'f32', 'ptr': fighter + ['0x2A48']},
        'cd.max': {'type': 'f32', 'ptr': fighter + ['0x2A50']},
        'op.cdwait': {'type': 'f32', 'ptr': fighter + ['0x2A80', '0x2A48']},
        'op.cdmax': {'type': 'f32', 'ptr': fighter + ['0x2A80', '0x2A50']},
        'cv.cdwait': {'type': 'f32', 'ptr': watch + ['0x2A48']},
        'cv.cdmax': {'type': 'f32', 'ptr': watch + ['0x2A50']},
        'cvo.cdwait': {'type': 'f32', 'ptr': watch + ['0x2A80', '0x2A48']},
        'cvo.cdmax': {'type': 'f32', 'ptr': watch + ['0x2A80', '0x2A50']},
    }
