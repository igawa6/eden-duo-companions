"""Stats tab in the v0.23 design language (v0.29): tools/mockups/m_stats_battle.py in battle,
tools/mockups/m_stats.py (Whis's Stamp Book look, "Battle Record") outside battles.

In battle: a fighter picker (Team + each member of your team, by team size: 1 = one wide card, 2-3 = full
cards, 4-5 = compact cards), the chosen fighter's headline numbers against the opponent team, a share bar and
twelve counters with a split bar each. Members' numbers come from their own BattleResult records (native
module sz.st_m<i>_*), the team's from all of them (sz.st_a_*), the opponent team's from sz.st_e_*.
The choice is the integer flag st.sel (0 = Team, i = member i-1), set by tapping a card.
"""
import theme as _theme
from theme import (Image, ImageDraw, ImageFilter, W, A, fit, glow, panel, text, tabs, background, font, pill,
                   WHITE, CYAN, INK, ORANGE)
import battle as btl
import hud

LAV = (86, 80, 142)
OPP = (255, 130, 110)
MUTE = (200, 214, 240)
Y0, Y1 = 116, 216          # picker cards
SPLIT_W = 520
FN_W = 162            # name + form picture on full cards (the 4-card row leaves 278 - 116)

LIVE_ROWS = [('blast', 'Blasts'), ('ult', 'Ultimate Blasts'), ('skill', 'Skills'), ('kiblast', 'Ki Blasts'),
             ('sc', 'Super Counters'), ('guard', 'Guards'), ('charge', 'Ki Charges'), ('throw', 'Throws'),
             ('zc', 'Z-Counters'), ('rc', 'Revenge Counters'), ('spark', 'Sparking! Mode'), ('tf', 'Transformations')]
# (key, title, opponent / sub value, sub label)
TILES = [('dmg', 'Damage dealt', 'sz.st_e_dmg', 'Opponent'), ('taken', 'Damage taken', 'sz.st_e_taken', 'Opponent'),
         ('combo', 'Best combo', 'st.v_cdmg', 'Damage'), ('kills', 'KOs', 'sz.st_e_kills', 'Opponent')]
WIDE = {'dmg', 'taken', 'cdmg'}
# All-time totals (module: largest Zen-Oh's Orders progress per mission type).
REC_TILES = [(53, 'TitleIcon_00041', 'Wins', ''), (7, 'TitleIcon_00042', 'Offline battles', ''),
             (16, 'TitleIcon_00028', 'Best combo', 'hits'), (48, 'TitleIcon_00002', 'Best damage', 'in one battle')]
REC_ROWS = [(18, 'Ki Charges'), (19, 'Guards'), (20, 'Blasts'), (21, 'Ultimate Blasts'), (36, 'Skills'),
            (22, 'Throws'), (33, 'Z-Counters'), (34, 'Revenge Counters'), (35, 'Super Counters'),
            (37, 'Sparking! Mode'), (38, 'Sparking! Combos'), (39, 'Transformations'), (42, 'Speed Impacts'),
            (43, 'Crash Impacts'), (44, 'Power Impacts'), (45, 'Blast Impacts'), (40, 'Emotes'),
            (17, 'No-damage wins'), (51, 'Ring-out wins'), (52, 'Time-up wins'), (41, 'Dragon Dash'),
            (54, 'Win streak')]
def disc(img, size, ring=(255, 255, 255, 200)):
    """A square game icon cut to a circle with a thin ring (v0.37: no pasted-square look)."""
    im = fit(img, size, size)
    m = Image.new('L', (size * 4, size * 4))
    ImageDraw.Draw(m).ellipse([0, 0, size * 4 - 1, size * 4 - 1], fill=255)
    m = m.resize((size, size), Image.LANCZOS)
    from PIL import ImageChops
    im.putalpha(ImageChops.multiply(im.split()[3], m))
    out = Image.new('RGBA', (size, size))
    out.alpha_composite(im)
    ImageDraw.Draw(out).ellipse([1, 1, size - 2, size - 2], outline=ring, width=2)
    return out


STYLES = {  # number pictures: size, colour, outline, outline colour, shear, black weight
    'rq': (20, WHITE, 2, (30, 26, 70), 0.12, True),      # the "+" of capped values, smaller than the number
    'bq': (34, WHITE, 3, (30, 26, 70), 0.12, True),
    'tb': (50, WHITE, 3, INK, 0.12, True),
    'ts': (20, (150, 170, 200), 0, INK, 0.0, False),
    'ro': (28, ORANGE, 2, INK, 0.12, True),
    're': (28, OPP, 2, INK, 0.12, True),
    'rb': (58, WHITE, 3, (30, 26, 70), 0.12, True),
    'rr': (28, WHITE, 2, (30, 26, 70), 0.12, True),
    'pc': (28, WHITE, 2, INK, 0.12, True),
}


def entries_geom(n):
    """Picker cards for a team of n: [(x, w)], compact?"""
    if n <= 1:
        return [(40, W - 80)], False
    e = n + 1
    compact = e > 4
    gap = 12 if compact else 16
    w = (W - 80 - gap * (e - 1)) // e
    return [(40 + i * (w + gap), w) for i in range(e)], compact


class Numbers:
    """Per-character pictures (tabular digits, comma, plus) for each style, like the HUD's HP digits."""

    def __init__(self, folder):
        self.m = {}
        for st, (size, col, stroke, sf, it, black) in STYLES.items():
            f = font(size, black)
            pad = stroke + int(size * it) + 6
            h = int(size * 1.7)
            cw = {k: int(round(f.getlength(v))) for k, v in {**{str(d): str(d) for d in range(10)}, 'c': ',', 'p': '+', 'pct': '%'}.items()}
            dig = max(cw[str(d)] for d in range(10))
            cap = -f.getbbox('0', anchor='ls')[1]
            base = int(round(h / 2 + cap / 2))
            for k, v in {**{str(d): str(d) for d in range(10)}, 'c': ',', 'p': '+', 'pct': '%'}.items():
                wch = dig if k.isdigit() else cw[k]
                cell = Image.new('RGBA', (wch + 2 * pad, h))
                ImageDraw.Draw(cell).text((pad + (wch - cw[k]) / 2, base), v, font=f, fill=col,
                                          stroke_width=stroke, stroke_fill=sf, anchor='ls')
                if it:
                    cell = cell.transform(cell.size, Image.AFFINE, (1, it, -it * h / 2, 0, 1, 0), Image.BICUBIC)
                cell.save(folder / f'{st}_{k}.png')
            self.m[st] = (dig, cw, pad, h)

    def number(self, image, value, st, right, cy, gate, count, comma=True):
        """Right-aligned value ending at `right`, centred on cy. Needs derived(value, count, gate)."""
        dig, cw, pad, h = self.m[st]
        out, x = [], right
        y = int(cy - h / 2)
        for i in range(count):
            if comma and i == 3:
                x -= cw['c']
                out.append(image([x - pad, y, cw['c'] + 2 * pad, h], f'st/{st}_c.png', need_bind=f'{value}.s3'))
            x -= dig
            out.append({'type': 'image', 'rect': [x - pad, y, dig + 2 * pad, h], 'src_format': f'file:art/st/{st}_%d.png',
                        'bind': f'{value}.d{i}', 'src_hold': False, 'need_bind': gate if i == 0 else f'{value}.s{i}'})
        return out

    def char(self, image, st, k, left, cy, gate):
        dig, cw, pad, h = self.m[st]
        return image([left - pad, int(cy - h / 2), cw[k] + 2 * pad, h], f'st/{st}_{k}.png', need_bind=gate)


def digits_derived(value, count, gate):
    out = []
    for i in range(count):
        out.append({'name': f'{value}.d{i}', 'expr': f'floor({value} / {10 ** i}) % 10'})
        if i:
            out.append({'name': f'{value}.s{i}', 'expr': f'{gate} && {value} >= {10 ** i}'})
    return out


def pic(path, size, draw):
    im = Image.new('RGBA', size)
    draw(im)
    im.save(path, optimize=True)


def rule(im, y, x0=40, x1=W - 40, blur=3, width=4):
    line = Image.new('RGBA', (W, 40))
    ImageDraw.Draw(line).rectangle([x0, 18, x1, 18 + width - 1], fill=ORANGE + (255,))
    line = line.filter(ImageFilter.GaussianBlur(blur))
    ImageDraw.Draw(line).rectangle([x0, 19, x1, 20], fill=(255, 230, 160, 255))
    im.alpha_composite(line, (0, y))


def split_name(names, key):
    full = names['fighter'][key]
    nm, _, paren = full.partition(' (')
    return nm, names['form'].get(key) or paren.rstrip(')')


# ---------------------------------------------------------------------------------------------- live
def card_pic(path, w, on, team_n=None, compact=False):
    """Card frame (and the Team entry's emblem and text), with room for the selected glow."""
    m = 14
    im = Image.new('RGBA', (w + 2 * m, Y1 - Y0 + 2 * m))
    box = [m, m, m + w, m + Y1 - Y0]
    if on:
        glow(im, box, ORANGE, 12, 200)
    panel(im, box, fill=(60, 34, 6, 235) if on else (6, 14, 34, 220),
          outline=(ORANGE + (255,)) if on else (150, 190, 255, 90), r=16, width=3 if on else 2)
    if team_n:
        sz = 64 if compact else 72
        em = disc(A('TitleIcon_00042'), sz, (255, 210, 120, 220))
        if compact:
            im.alpha_composite(em, (m + (w - sz) // 2, m + 6))
            text(im, (m + w / 2, m + Y1 - Y0 - 20), 'Team', 22, WHITE, stroke=2, anchor='mm', italic=0.15)
        else:
            im.alpha_composite(em, (m + 14, m + 14))
            text(im, (m + 100, m + 34), 'Team', 30, WHITE, stroke=3, anchor='lm', italic=0.15)
            text(im, (m + 100, m + 68), f'All {team_n} fighters', 20, MUTE, black=False, anchor='lm', max_w=w - 110)
    elif team_n == 0:  # the only fighter: a note on the wide card
        text(im, (m + w - 30, m + 70), 'Only fighter in this battle', 20, (220, 200, 160), black=False, anchor='rm')
    im.save(path)
    return m


def picker(names, st, image, tap, actions, flags):
    w_ = []
    for key in names['fighter']:
        nm, form = split_name(names, key)
        pic(st / f'fn_{key}.png', (FN_W, 84), lambda c, nm=nm, form=form: (
            text(c, (0, 32), nm, 30, WHITE, stroke=3, anchor='lm', italic=0.15, max_w=FN_W - 8),
            form and text(c, (0, 64), form, 20, CYAN, black=False, anchor='lm', max_w=FN_W - 8)))
        pic(st / f'fc_{key}.png', (170, 46), lambda c, nm=nm, form=form: (
            text(c, (85, 13), nm, 21, WHITE, stroke=2, anchor='mm', italic=0.15, max_w=160),
            form and text(c, (85, 35), form, 16, CYAN, black=False, anchor='mm', max_w=160)))
    pic(st / 'dot.png', (12, 12), lambda c: ImageDraw.Draw(c).ellipse([0, 0, 11, 11], fill=(120, 255, 110, 255)))
    flags['st.sel'] = 0
    for j in range(6):
        actions[f'st.sel{j}'] = {'kind': 'flag', 'flag': 'st.sel', 'value': j}
    for n in range(1, 6):
        geo, compact = entries_geom(n)
        for j, (x, w) in enumerate(geo):
            team_entry = n > 1 and j == 0
            mi = 0 if n == 1 else j - 1          # team member shown on this card
            sel = 0 if n == 1 else j
            for on in (False, True):
                nm = f'st/card{n}_{j}_{"on" if on else "off"}.png'
                m = card_pic(st.parent / nm, w, on, team_n=(n if team_entry else (0 if n == 1 else None)), compact=compact)
            rect = [x - m, Y0 - m, w + 2 * m, Y1 - Y0 + 2 * m]
            w_.append(image(rect, f'st/card{n}_{j}_off.png', need_bind=f'st.n{n}'))
            w_.append(image(rect, f'st/card{n}_{j}_on.png', need_bind=f'st.c{n}_{sel}'))
            if not team_entry:
                g = f'st.b{n}_{mi}'
                if compact:
                    w_ += [{'type': 'image', 'rect': [x + (w - 62) // 2, Y0 + 2, 62, 62], 'src_bind': f'sz.tm{mi}_bust',
                            'src_hold': False, 'need_bind': g},
                           {'type': 'image', 'rect': [x + (w - 170) // 2, Y1 - 48, 170, 46], 'src_format': 'file:art/st/fc_%d.png',
                            'bind': f'sz.tm{mi}_key', 'src_hold': False, 'need_bind': g}]
                else:
                    w_ += [{'type': 'image', 'rect': [x + 8, Y0 + 2, 96, 96], 'src_bind': f'sz.tm{mi}_bust',
                            'src_hold': False, 'need_bind': g},
                           {'type': 'image', 'rect': [x + 108, Y0 + 8, FN_W, 84], 'src_format': 'file:art/st/fn_%d.png',
                            'bind': f'sz.tm{mi}_key', 'src_hold': False, 'need_bind': g}]
                w_.append(image([x + w - 22, Y0 + 10, 12, 12], 'st/dot.png', need_bind=f'st.f{n}_{mi}'))
                if n == 1:  # Episode fighters ("S_0000_00") are not in the module's team list: your own fighter
                    w_ += [{'type': 'image', 'rect': [x + 8, Y0 + 2, 96, 96], 'src_bind': 'sz.bust',
                            'src_hold': False, 'need_bind': 'st.solo'},
                           {'type': 'image', 'rect': [x + 108, Y0 + 8, FN_W, 84], 'src_format': 'file:art/st/fn_%d.png',
                            'bind': 'chara.key', 'src_hold': False, 'need_bind': 'st.solo_n'},
                           image([x + w - 22, Y0 + 10, 12, 12], 'st/dot.png', need_bind='st.solo')]
            if n > 1:
                w_.append(tap([x, Y0, w, Y1 - Y0], f'st.sel{j}', need_bind=f'st.n{n}', keep_max=0))
    return w_


def live_base(im):
    text(im, (40, 50), 'Battle Stats', 50, WHITE, stroke=3, anchor='lm', italic=0.18, shadow=True)
    sub = 'Live  ·  this battle'
    text(im, (W - 40, 54), sub, 24, MUTE, black=False, anchor='rm')
    lx = W - 40 - int(font(24, False).getlength(sub)) - 36   # "● on field" legend left of the subtitle
    text(im, (lx - 18, 55), 'on field', 18, (150, 220, 140), black=False, anchor='rm')
    rule(im, 74)
    legend = Image.new('RGBA', im.size)
    ImageDraw.Draw(legend).ellipse([lx - 12, 49, lx, 61], fill=(120, 255, 110, 255))
    im.alpha_composite(legend)
    for i, (k, t, _, sub) in enumerate(TILES):
        x = 40 + i * 294
        hi = i == 0
        panel(im, [x, 240, x + 278, 400], fill=(6, 14, 34, 215), outline=(ORANGE + (255,)) if hi else (150, 190, 255, 90),
              r=16, width=3 if hi else 2)
        text(im, (x + 18, 268), t, 24, (190, 205, 235), black=False, anchor='lm')
        text(im, (x + 18, 378), sub, 20, (150, 170, 200), black=False, anchor='lm')
        if k == 'combo':
            text(im, (x + 260, 340), 'hits', 22, (190, 205, 235), black=False, anchor='rb')  # on the number's baseline
    hud.slant_track(im, 360, 420, 720, 26, slant=10)
    panel(im, [24, 470, W - 24, 942], fill=(4, 10, 26, 190), outline=(120, 170, 255, 70), r=18)
    for cx in (40, 632):
        text(im, (cx + 548, 500), 'OPP.', 18, (255, 120, 100), anchor='rm', italic=0.15)
    for i, (k, label) in enumerate(LIVE_ROWS):
        col, r = divmod(i, 6)
        x0, y = 40 + col * 592, 524 + r * 68
        layer = Image.new('RGBA', im.size)
        d = ImageDraw.Draw(layer)
        d.polygon([(x0 + 10, y), (x0 + 568, y), (x0 + 558, y + 58), (x0, y + 58)],
                  fill=(14, 26, 56, 230) if r % 2 == 0 else (10, 20, 44, 230))
        d.rounded_rectangle([x0 + 22, y + 42, x0 + 22 + SPLIT_W, y + 50], 4, fill=(50, 62, 88, 255))
        im.alpha_composite(layer)
        text(im, (x0 + 22, y + 20), label, 24, WHITE, black=False, anchor='lm')


def live_widgets(names, st, image, num):
    w_ = []
    for i, (k, t, sub, _) in enumerate(TILES):
        x = 40 + i * 294
        w_ += num.number(image, f'st.v_{k}', 'tb', x + 260 - (52 if k == 'combo' else 0), 322, 'st.ok', 7 if k in WIDE else 4)
        w_ += num.number(image, sub, 'ts', x + 260, 378, 'st.ok', 7 if sub.endswith(('dmg', 'taken', 'cdmg')) else 4)
    # share bar
    pic(st / 'sh_team.png', (310, 40), lambda c: text(c, (0, 20), "Team damage vs opponent's", 22, MUTE, black=False, anchor='lm', max_w=306))
    pic(st / 'sh_solo.png', (310, 40), lambda c: text(c, (0, 20), "Your damage vs opponent's", 22, MUTE, black=False, anchor='lm', max_w=306))
    pic(st / 'sh_any.png', (310, 40), lambda c: text(c, (0, 20), 'Share of team damage', 22, MUTE, black=False, anchor='lm', max_w=306))
    for key in names['fighter']:
        nm, _ = split_name(names, key)
        pic(st / f'sh_{key}.png', (310, 40), lambda c, nm=nm: text(c, (0, 20), f"{nm}'s share of team damage", 22, MUTE,
                                                                  black=False, anchor='lm', max_w=306))
        pic(st / f'hn_{key}.png', (300, 30), lambda c, nm=nm: text(c, (298, 15), nm.upper(), 18, ORANGE, anchor='rm',
                                                                  italic=0.15, max_w=280))
    pic(st / 'hn_team.png', (300, 30), lambda c: text(c, (298, 15), 'TEAM', 18, ORANGE, anchor='rm', italic=0.15))
    w_ += [image([40, 412, 310, 40], 'st/sh_team.png', need_bind='st.lt'),
           image([40, 412, 310, 40], 'st/sh_solo.png', need_bind='st.ls'),
           image([40, 412, 310, 40], 'st/sh_any.png', need_bind='st.lu'),
           {'type': 'image', 'rect': [40, 412, 310, 40], 'src_format': 'file:art/st/sh_%d.png', 'bind': 'st.key',
            'src_hold': False, 'need_bind': 'st.lm'}]
    hud.slant_fill(720, 26, ORANGE + (255,), slant=10).save(st / 'share.png')
    w_.append({'type': 'bar', 'rect': [360, 420, 720, 26], 'bind': 'st.share', 'max': 10000, 'fill_dir': 'right',
               'image': 'file:art/st/share.png', 'color': '#00000000', 'bg': '#00000000', 'frame': 0, 'need_bind': 'st.ok'})
    dig, cw, pad, h = num.m['pc']
    w_ += num.number(image, 'st.pct', 'pc', W - 40 - cw['pct'], 433, 'st.ok', 3, comma=False)
    w_.append(num.char(image, 'pc', 'pct', W - 40 - cw['pct'], 433, 'st.ok'))
    for cx in (40, 632):
        w_ += [image([cx + 470 - 300, 485, 300, 30], 'st/hn_team.png', need_bind='st.hteam'),
               {'type': 'image', 'rect': [cx + 470 - 300, 485, 300, 30], 'src_format': 'file:art/st/hn_%d.png',
                'bind': 'st.key', 'src_hold': False, 'need_bind': 'st.named'}]
    for i, (k, label) in enumerate(LIVE_ROWS):
        col, r = divmod(i, 6)
        x0, y = 40 + col * 592, 524 + r * 68
        w_ += num.number(image, f'st.v_{k}', 'ro', x0 + 470, y + 20, 'st.ok', 4)
        w_ += num.number(image, f'sz.st_e_{k}', 're', x0 + 548, y + 20, 'st.ok', 4)
        w_.append({'type': 'bar', 'rect': [x0 + 22, y + 42, SPLIT_W, 8], 'bind': f'st.r_{k}', 'max': 10000,
                   'color': '#FFF9A017', 'bg': '#FFFF7864', 'frame': 0, 'need_bind': f'st.h_{k}'})
    return w_


# -------------------------------------------------------------------------------------------- record
def record_pic(path):
    im = background()
    # v0.37: same header as Battle Stats (title is a widget: "Battle Record" outside battles, "Battle Stats" in them)
    rule(im, 74)
    # the "All-time" subtitle is its own picture (record_sub.png): in battle the Battle | Global pills sit there
    for i, (t, ic, title, cap) in enumerate(REC_TILES):
        x = 30 + i * 298
        box = [x, 150, x + 282, 360]
        glow(im, box, (150, 140, 255), 12, 90)
        panel(im, box, fill=LAV + (235,), outline=(200, 200, 255, 160), r=18, width=3)
        wm = fit(A('T_UI_Mission_List00_Stamp_Bas'), 150, 150)
        wm.putalpha(wm.split()[3].point(lambda a: a // 6))
        im.alpha_composite(wm, (x + 130, 190))
        im.alpha_composite(disc(A(ic), 92), (x + 16, 166))
        text(im, (x + 122, 192), title, 24, WHITE, black=False, anchor='lm', max_w=150)
        if cap:
            text(im, (x + 264, 338), cap, 20, (210, 215, 250), black=False, anchor='rm')
    panel(im, [24, 378, W - 24, 942], fill=(14, 22, 60, 200), outline=(150, 170, 255, 90), r=18)
    for i, (t, label) in enumerate(REC_ROWS):
        col, r = divmod(i, 11)
        x0, y = 40 + col * 592, 392 + r * 49
        layer = Image.new('RGBA', im.size)
        ImageDraw.Draw(layer).polygon([(x0 + 12, y), (x0 + 568, y), (x0 + 556, y + 42), (x0, y + 42)],
                                      fill=(LAV + (220,)) if r % 2 == 0 else (70, 66, 124, 220))
        im.alpha_composite(layer)
        im.alpha_composite(fit(A('T_UI_Mission_Index_Normal'), 12, 34), (x0 + 12, y + 4))
        text(im, (x0 + 38, y + 21), label, 24, WHITE, black=False, anchor='lm')
        if t == 41:
            text(im, (x0 + 540, y + 31), 'km', 20, (220, 220, 250), anchor='rb', italic=0.12)
    im.crop((0, 0, W, 950)).save(path)


def record_widgets(st, image, num):
    fit(A('T_UI_Mission_Index_done'), 12, 34).save(st / 'idx_done.png')
    sub = "All-time  ·  from your Zen-Oh's Orders"
    sp = Image.new('RGBA', (560, 60))
    text(sp, (540, 24), sub, 24, (210, 215, 245), black=False, anchor='rm', shadow=True)  # same line as "Live · this battle"
    sp.alpha_composite(fit(A('T_UI_Mission_Tab_Select_Icon'), 30, 23), (540 - 30 - int(font(24, False).getlength(sub)) - 12, 12))
    for nm, t in (('rec_title', 'Battle Record'), ('live_title', 'Battle Stats')):
        tp = Image.new('RGBA', (560, 80))
        text(tp, (40, 50), t, 50, WHITE, stroke=3, anchor='lm', italic=0.18, shadow=True)
        tp.save(st / f'{nm}.png')
    sp.save(st / 'record_sub.png')
    w_ = [image([0, 0, W, 950], 'st/record.png', need_bind='st.glob'),
          image([W - 20 - 560, 30, 560, 60], 'st/record_sub.png', need_bind='st.gsub'),
          image([0, 0, 560, 80], 'st/rec_title.png', need_bind='st.gsub'),
          image([0, 0, 560, 80], 'st/live_title.png', need_bind='st.gin')]
    for i, (t, *_rest) in enumerate(REC_TILES):
        x = 30 + i * 298
        w_ += num.number(image, f'sz.g{t}', 'rb', x + 250, 294, f'g{t}.on', 6)
        w_.append(num.char(image, 'bq', 'p', x + 250, 282, f'g{t}.cap'))
    for i, (t, _) in enumerate(REC_ROWS):
        col, r = divmod(i, 11)
        x0, y = 40 + col * 592, 392 + r * 49
        w_.append(image([x0 + 12, y + 4, 12, 34], 'st/idx_done.png', need_bind=f'g{t}.pos'))
        right = x0 + (504 if t == 41 else 528)
        w_ += num.number(image, f'sz.g{t}', 'rr', right, y + 21, f'g{t}.on', 7)
        w_.append(num.char(image, 'rq', 'p', right, y + 15, f'g{t}.cap'))
    return w_


def build(names, art, image, tap, save_page, tab_taps, actions, flags):
    st = art / 'st'
    st.mkdir(exist_ok=True)
    num = Numbers(st)
    # v0.40.5: the page itself is only the background and tabs; the Battle Stats layout (st/live.png, in battle) and
    # the Battle Record (st/record.png, otherwise) are pictures over it, so a first visit from the menu never
    # shows the battle layout before the record arrives.
    im = background()
    tabs(im, 'Stats')
    lv = background()
    live_base(lv)
    lv.crop((0, 0, W, 950)).save(st / 'live.png')
    w_ = [image([0, 0, W, 950], 'st/live.png', need_bind='st.live')]
    w_ += picker(names, st, image, tap, actions, flags)
    w_ += live_widgets(names, st, image, num)
    record_pic(st / 'record.png')
    w_ += record_widgets(st, image, num)
    # In battle: Battle | Global (this battle's numbers, or the all-time Battle Record)
    actions['st.view0'] = {'kind': 'flag', 'flag': 'st.view', 'value': 0}
    actions['st.view1'] = {'kind': 'flag', 'flag': 'st.view', 'value': 1}
    flags['st.view'] = 0
    for j, (label, x) in enumerate((('Battle', 406), ('Global', 608))):  # centred between title and subtitle
        for on in (0, 1):
            p_ = Image.new('RGBA', (190 + 28, 48 + 28))
            pill(p_, [14, 14, 14 + 190, 14 + 48], selected=bool(on), label=label, size=26)
            p_.save(st / f'view{j}_{on}.png')
        w_ += [image([x - 14, 26 - 14, 190 + 28, 48 + 28], f'st/view{j}_0.png', need_bind=f'st.vx{j}'),
               image([x - 14, 26 - 14, 190 + 28, 48 + 28], f'st/view{j}_1.png', need_bind=f'st.vw{j}'),
               tap([x, 18, 190, 64], f'st.view{j}', need_bind='st.ok', keep_max=0)]
    _theme.WAIT_DATA['stats'] = (btl.waiting(st / 'wait.png', (18, 16, 1222, 950), 'Waiting for game data',
                                             'Your stats appear once your save has loaded'), (18, 16))
    w_.append(image([18, 16, 1204, 934], 'st/wait.png', need_bind='st.nodata'))
    return save_page(im, 'stats', w_ + tab_taps())


def pick(field, src):
    """Ternary chain over the selection: Team = sz.st_a_<field>, member i = <src i>."""
    e = f'sz.st_a_{field}' if src is None else src(None)
    for i in range(4, -1, -1):
        e = f'(st.s == {i + 1} ? {src(i) if src else f"sz.st_m{i}_{field}"} : {e})'
    return e


def derived():
    out = [{'name': 'st.ok', 'expr': 'sz.st_ok >= 1'},
           {'name': 'st.glob', 'expr': 'sz.g_ok >= 1 && (sz.st_ok < 1 || @flag:st.view >= 1)'},
           {'name': 'st.gsub', 'expr': 'sz.g_ok >= 1 && sz.st_ok < 1'},
           {'name': 'st.live', 'expr': 'sz.st_ok >= 1 && @flag:st.view < 1'},
           {'name': 'st.vw0', 'expr': 'st.live'},
           {'name': 'st.vw1', 'expr': 'st.ok && @flag:st.view >= 1'},
           {'name': 'st.vx0', 'expr': 'st.ok && st.vw0 < 1'}, {'name': 'st.vx1', 'expr': 'st.ok && st.vw1 < 1'},
           {'name': 'st.gin', 'expr': 'st.ok && st.glob'},
           {'name': 'st.any', 'expr': 'sz.st_ok >= 1 || sz.g_ok >= 1'},
           {'name': 'st.nodata', 'expr': '(sz.ob_state >= 1 || battle.live >= 1) && st.any < 1'},  # v0.40.4: before that, the shared wait
           {'name': 'st.s', 'expr': 'sz.team_n >= 2 && @flag:st.sel >= 1 && @flag:st.sel <= sz.team_n ? @flag:st.sel : 0'},
           {'name': 'st.n1', 'expr': 'st.live && sz.team_n <= 1'},
           {'name': 'st.solo', 'expr': 'st.n1 && sz.tm0_ok < 1 && sz.face_ok >= 1'},
           {'name': 'st.solo_n', 'expr': 'st.solo && chara.named'}]
    out += [{'name': f'st.n{n}', 'expr': f'st.live && sz.team_n == {n}'} for n in range(2, 6)]
    for n in range(1, 6):
        geo, _ = entries_geom(n)
        for j in range(len(geo)):
            out.append({'name': f'st.c{n}_{j}', 'expr': f'st.n{n} && st.s == {j}'})
        for mi in range(n):
            out += [{'name': f'st.b{n}_{mi}', 'expr': f'st.n{n} && sz.tm{mi}_ok >= 1'},
                    {'name': f'st.f{n}_{mi}', 'expr': f'st.n{n} && sz.tm{mi}_on >= 1'}]
    for k in [t[0] for t in TILES] + ['cdmg'] + [r[0] for r in LIVE_ROWS]:
        out.append({'name': f'st.v_{k}', 'expr': pick(k, None)})
    out += [{'name': 'st.key', 'expr': pick('key', lambda i: f'sz.tm{i}_key' if i is not None else '-1')},
            {'name': 'st.named', 'expr': 'st.ok && st.s >= 1 && st.key >= 0'},
            {'name': 'st.hteam', 'expr': 'st.ok && !st.named'},
            {'name': 'st.lm', 'expr': 'st.named'},
            {'name': 'st.lu', 'expr': 'st.ok && st.s >= 1 && st.key < 0'},
            {'name': 'st.lt', 'expr': 'st.ok && st.s == 0 && sz.team_n >= 2'},
            {'name': 'st.ls', 'expr': 'st.ok && sz.team_n <= 1'},
            {'name': 'st.share', 'expr': 'clamp(st.s >= 1 ? (sz.st_a_dmg > 0 ? round(st.v_dmg / sz.st_a_dmg * 10000) : 0)'
                                         ' : (sz.st_a_dmg + sz.st_e_dmg > 0 ? round(sz.st_a_dmg / (sz.st_a_dmg + sz.st_e_dmg) * 10000) : 0), 0, 10000)'},
            {'name': 'st.pct', 'expr': 'round(st.share / 100)'}]
    out += digits_derived('st.pct', 3, 'st.ok')
    for k, _, sub, _ in TILES:
        out += digits_derived(f'st.v_{k}', 7 if k in WIDE else 4, 'st.ok')
        out += digits_derived(sub, 7 if sub.endswith(('dmg', 'taken', 'cdmg')) else 4, 'st.ok')
    for k, _ in LIVE_ROWS:
        out += [{'name': f'st.r_{k}', 'expr': f'st.v_{k} + sz.st_e_{k} > 0 ? round(st.v_{k} / (st.v_{k} + sz.st_e_{k}) * 10000) : 0'},
                {'name': f'st.h_{k}', 'expr': f'st.ok && st.v_{k} + sz.st_e_{k} > 0'}]
        out += digits_derived(f'st.v_{k}', 4, 'st.ok')
        out += digits_derived(f'sz.st_e_{k}', 4, 'st.ok')
    for t in {t for t, *_ in REC_TILES} | {t for t, _ in REC_ROWS}:
        out += [{'name': f'g{t}.on', 'expr': f'st.glob && sz.g{t} >= 0'},
                {'name': f'g{t}.cap', 'expr': f'g{t}.on && sz.g{t}_c >= 1'},
                {'name': f'g{t}.pos', 'expr': f'g{t}.on && sz.g{t} > 0'},
                *digits_derived(f'sz.g{t}', 7, f'g{t}.on')]
    return out
