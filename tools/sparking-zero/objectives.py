"""Objectives tab in the v0.23 design language: tools/mockups/m_objectives.py (Zen-Oh's Orders) and m_episode.py
(Episode Battle), as live widgets. Data: the module's sz.o<i>_* rows / sz.ob_* state and sz.ep_* episode texts.

Zen-Oh view: the game's mission frame (T_UI_Mission_BG_01) with cream order cards (T_UI_Mission_StampCard_Base03):
title, progress bar (orange; green once complete), "cur / target" pill, "+N this battle", percent, or the game's
Complete stamp / reward gift. Episode view (sz.ep_ok): deep-space page, the battle's title plate with the opponent's
bust, and Objective / Alternate objective / Failure conditions blocks.
"""
import json
import random
from pathlib import Path
import theme as _theme
from theme import (Image, ImageDraw, ImageFilter, ImageChops, W, H, A, fit, glow, panel, text, font, background, tabs, vslice, pill,
                   WHITE, ORANGE, TEAL_TXT, PROG, GREEN, INK)

ROOT = Path(__file__).resolve().parent
ROWS = 40                            # orders the module lists; the page scrolls through them
X0, Y0, CW, CH, STEP = 46, 148, W - 92, 116, 121  # v0.37: six cards fit the viewport exactly
BX, BY, BW = 30, 60, 520
VIEW = [X0 - 10, 144, CW + 20, 730]  # scroll viewport: the card column; ends above the frame's zigzag band            # progress bar inside a card
GAIN = (40, 130, 40)
PCT = (150, 86, 20)
SAGA = {'00': "Goku's Saga", '01': "Goku's Saga", '02': "Goku's Saga", '03': "Goku's Saga",
        '04': "Vegeta's Saga", '05': "Vegeta's Saga", '06': "Vegeta's Saga",
        '07': "Gohan's Saga", '08': "Gohan's Saga", '11': "Piccolo's Saga", '12': "Piccolo's Saga",
        '17': "Future Trunks's Saga", '18': "Future Trunks's Saga", '21': "Frieza's Saga", '23': "Frieza's Saga",
        '28': "Goku Black's Saga", '29': "Goku Black's Saga", '30': "Jiren's Saga", '31': "Jiren's Saga"}
EP = [('c', 'Objective', (120, 255, 110), None), ('a', 'Alternate objective', (90, 200, 255), 'AI_DecisionBranch_Active'),
      ('d', 'Failure conditions', (255, 110, 90), 'AI_Map_piece_Battle')]
EP_Y, EP_H, EP_GAP = 262, 214, 18


def pic(path, size, draw, colours=0):
    im = Image.new('RGBA', size)
    draw(im)
    if colours:
        im = im.quantize(colours, Image.Quantize.FASTOCTREE)
    im.save(path, optimize=True)


def img(rect, fmt, bind, need):
    return {'type': 'image', 'rect': rect, 'src_format': fmt, 'bind': bind, 'src_hold': False, 'need_bind': need}


# ---------- Zen-Oh's Orders ----------
def frame(im):
    fr = A('T_UI_Mission_BG_01')
    s = W / fr.width
    fr = fit(fr, W, int(fr.height * s))
    top, bot = fr.crop((0, 0, W, 104)), fr.crop((0, fr.height - 100, W, fr.height))
    mid = fr.crop((0, 104, W, fr.height - 100)).resize((W, 940 - 204), Image.LANCZOS)
    im.alpha_composite(top, (0, 4)); im.alpha_composite(mid, (0, 108)); im.alpha_composite(bot, (0, 844))
    # emblem fills the frame's disc (centre 65, 66), as in the game's own Zen-Oh's Orders header
    # The texture's circle is not centred in its 128 px square (opaque x 15..121, y 10..117) and a faint
    # halo makes getbbox() the whole square: crop to the opaque part, then centre it on the disc (65.5, 66.5).
    ic = A('T_UI_Mission_TitleIcon00')
    ic = ic.crop(ic.split()[3].point(lambda a: 255 if a > 128 else 0).getbbox())
    ic = ic.resize((72, 72), Image.LANCZOS)
    layer = Image.new('RGBA', im.size)
    layer.alpha_composite(ic, (30, 31))          # 30 + 36 = 66 -> drawn on a half-pixel shift below
    layer = layer.transform(layer.size, Image.AFFINE, (1, 0, 0.5, 0, 1, 0.5), Image.BICUBIC)
    im.alpha_composite(layer)
    # the frame texture's two light corner squares (empty slots in the game's frame) -> frame rim colour
    d = ImageDraw.Draw(im)
    for x0 in (28, 1190):
        d.rounded_rectangle([x0, 893, x0 + 27, 921], 4, fill=(120, 195, 180, 255))
    text(im, (114, 68), "Zen-Oh's Orders", 38, TEAL_TXT, stroke=3, stroke_fill=(14, 52, 48), anchor='lm', shadow=True)


def card_pic(path):
    card = A('T_UI_Mission_StampCard_Base03')
    c = Image.new('RGBA', (CW, CH))
    c.alpha_composite(vslice(card.crop((0, 250, card.width, card.height)), CW, CH - 40, 20, 36), (0, 40))
    c.alpha_composite(fit(card.crop((0, 0, card.width, 250)), CW, 44), (0, 0))
    d = ImageDraw.Draw(c)
    d.rounded_rectangle([BX, BY, BX + BW, BY + 12], 6, fill=(26, 26, 26, 255))
    d.rounded_rectangle([BX + 540, BY - 7, BX + 700, BY + 19], 13, fill=(113, 92, 59, 255))
    c.save(path)


def zen(o, image, base):
    data = json.loads((ROOT / 'data' / 'missions.json').read_text(encoding='utf-8'))
    card_pic(o / 'card.png')
    for st, strength in (('done', 230), ('claim', 120)):
        g = Image.new('RGBA', (CW + 40, CH + 40))
        glow(g, [20, 20, 20 + CW, 20 + CH], (255, 250, 170), 12, strength)
        g.save(o / f'glow_{st}.png')
    for name, col in (('open', PROG), ('fin', GREEN)):
        f = Image.new('RGBA', (BW - 4, 8))
        ImageDraw.Draw(f).rounded_rectangle([0, 0, BW - 5, 7], 4, fill=col + (255,))
        f.save(o / f'fill_{name}.png')
    for i, m in enumerate(data['missions']):
        pic(o / f'tt_{i}.png', (860, 44), lambda c, s=m['title']: text(c, (16, 23), s, 24, WHITE, stroke=2,
                                                                       stroke_fill=(110, 62, 14), anchor='lm', max_w=820),
            colours=64)
    # "cur / target": cur right-aligned before the pill's centre, "/ target" from it (one picture per target)
    f22 = font(22)
    dig = max(int(round(f22.getlength(str(n)))) for n in range(10))
    cw_ = int(round(f22.getlength(',')))
    top = f22.getbbox('0', anchor='ls')[1]
    base_y = int(round(15 - top / 2))
    PAD = 4
    for k, v in [(str(n), str(n)) for n in range(10)] + [('c', ',')]:
        gw = dig if k != 'c' else cw_
        cell = Image.new('RGBA', (gw + 2 * PAD, 30))
        ImageDraw.Draw(cell).text((PAD + (gw - int(round(f22.getlength(v)))) / 2, base_y), v, font=f22, fill=WHITE,
                                  anchor='ls')
        cell.save(o / f'cn_{k}.png')
    for i, (target, _cond) in enumerate(data['tails']):
        pic(o / f'tg_{i}.png', (150, 30), lambda c, t=target: text(c, (0, 15), f'/ {t:,}', 22, WHITE, anchor='lm'))
    for p in range(101):
        pic(o / f'pc_{p}.png', (170, 56), lambda c, p=p: text(c, (162, 28), f'{p}%', 38, PCT, anchor='rm', italic=0.15),
            colours=32)
    done = Image.new('RGBA', (350, CH))
    done.alpha_composite(fit(A('T_UI_Mission_Complete_00'), 220, 89), (0, 34))
    done.alpha_composite(fit(A('T_UI_Mission_List00_Stamp_00'), 96, 96), (230, 12))
    done.save(o / 'done.png')
    claim = Image.new('RGBA', (420, CH))
    gift = A('T_UI_MissionA_Reward_Giftbox_All')
    gift = gift.crop(gift.getbbox())
    gift.thumbnail((132, 74))
    claim.alpha_composite(gift, (420 - 34 - gift.width, 40 + (CH - 52 - gift.height) // 2))
    text(claim, (420 - 196, 78), 'Reward waiting', 24, PCT, anchor='rm')
    claim.save(o / 'claim.png')
    for n in range(1, 100):
        def more(c, n=n):  # v0.39.2: a dark chip over the zigzag strip (was light text on the pattern, and "+ 99+")
            s = f'{"99+" if n == 99 else n} more {"order needs" if n == 1 else "orders need"} other fighters, stages or modes'
            tw = font(21, False).getlength(s)
            ImageDraw.Draw(c).rounded_rectangle([500 - tw / 2 - 18, 3, 500 + tw / 2 + 18, 37], radius=17,
                                                fill=(10, 48, 44, 225), outline=(150, 235, 220, 150), width=2)
            text(c, (500, 20), s, 21, (225, 255, 246), black=False, anchor='mm')
        pic(o / f'more_{n}.png', (1000, 40), more)
    for name, s in (('sub_live', 'Closest first  ·  live this battle'), ('sub_all', 'Rewards first  ·  all your orders'),
                    ('sub_ep', 'Closest first  ·  saved progress')):
        pic(o / f'{name}.png', (600, 36), lambda c, s=s: text(c, (596, 18), s, 22, (16, 70, 64), black=False, anchor='rm'))
    w = [image([W - 44 - 600, 106, 600, 36], 'o/sub_live.png', need_bind='ob.live'),   # same line as the filter pills
         image([W - 44 - 600, 106, 600, 36], 'o/sub_all.png', need_bind='ob.idle'),
         image([W - 44 - 600, 106, 600, 36], 'o/sub_ep.png', need_bind='ob.epsub')]
    pill_cx = X0 + BX + 620
    rows = []
    if True:
        i, y = '{i}', Y0  # one template per widget, repeated ROWS times STEP apart (below)
        on = f'sz.o{i}_on'
        rows += [image([X0 - 20, y - 20, CW + 40, CH + 40], 'o/glow_done.png', need_bind=f'ob{i}.done'),
              image([X0 - 20, y - 20, CW + 40, CH + 40], 'o/glow_claim.png', need_bind=f'ob{i}.claim'),
              image([X0, y, CW, CH], 'o/card.png', need_bind=on),
              img([X0 + 10, y + 1, 860, 44], 'file:art/o/tt_%d.png', f'sz.o{i}_t', on),
              {'type': 'bar', 'rect': [X0 + BX + 2, y + BY + 2, BW - 4, 8], 'bind': f'ob{i}.fill', 'max': 10000,
               'image': 'file:art/o/fill_open.png', 'color': '#00000000', 'bg': '#00000000', 'frame': 0,
               'need_bind': f'ob{i}.open'},
              {'type': 'bar', 'rect': [X0 + BX + 2, y + BY + 2, BW - 4, 8], 'bind': f'ob{i}.fill', 'max': 10000,
               'image': 'file:art/o/fill_fin.png', 'color': '#00000000', 'bg': '#00000000', 'frame': 0,
               'need_bind': f'ob{i}.fin'},
              img([pill_cx - 8, y + BY - 9, 150, 30], 'file:art/o/tg_%d.png', f'sz.o{i}_tail', on)]
        x = pill_cx - 14
        for k in range(7):
            if k == 3:
                x -= cw_
                rows.append(image([x - PAD, y + BY - 9, cw_ + 2 * PAD, 30], 'o/cn_c.png', need_bind=f'sz.o{i}_cur.s3'))
            x -= dig
            rows.append(img([x - PAD, y + BY - 9, dig + 2 * PAD, 30], 'file:art/o/cn_%d.png', f'sz.o{i}_cur.d{k}',
                         on if k == 0 else f'sz.o{i}_cur.s{k}'))
        rows += [img([X0 + CW - 196, y + BY - 20, 170, 56], 'file:art/o/pc_%d.png', f'sz.o{i}_pct', f'ob{i}.open'),
              image([X0 + CW - 350, y, 350, CH], 'o/done.png', need_bind=f'ob{i}.done'),
              image([X0 + CW - 420, y, 420, CH], 'o/claim.png', need_bind=f'ob{i}.claim')]
    region = {'id': 'ob.list', 'rect': VIEW, 'count_bind': 'ob.rows', 'row_h': STEP, 'pad': 8,
              'show_bind': 'ob.scroll', 'reset_bind': 'battle.live', 'bar': '#FFFFE09C', 'bar_track': '#40143430', 'bar_w': 6}
    for k, r in enumerate(rows):
        r.update({'repeat': ROWS, 'repeat_dy': STEP, 'repeat_bind': 'ob.rows', 'scroll': region if k == 0 else 'ob.list'})
    w += rows
    w.append(img([W // 2 - 500, 888, 1000, 40], 'file:art/o/more_%d.png', 'ob.more', 'ob.morelive'))
    # one calm cream card in the frame when there is nothing to list
    for name, title, sub in (('ob_empty', 'Nothing left to do here', 'Every order this team can move is complete'),
                             ('ob_mine', 'No orders for your fighters', 'Tap All orders to see the rest'),
                             ('ob_train', "Training doesn't count", "Zen-Oh's Orders only move in real battles"),
                             ('ob_cpu', "CPU vs CPU doesn't count", "Zen-Oh's Orders only move when you fight")):
        card = A('T_UI_Mission_StampCard_Base03')
        c = Image.new('RGBA', (CW, 220))
        c.alpha_composite(vslice(card.crop((0, 250, card.width, card.height)), CW, 220 - 40, 20, 36), (0, 40))
        c.alpha_composite(fit(card.crop((0, 0, card.width, 250)), CW, 44), (0, 0))
        text(c, (CW / 2, 104), title, 38, WHITE, stroke=3, stroke_fill=(110, 62, 14), anchor='mm', italic=0.15)
        text(c, (CW / 2, 160), sub, 24, PCT, black=False, anchor='mm')
        c.save(o / f'{name}.png')
    # before the save has loaded: the same calm panel as the other tabs (whole page, frame included)
    import battle as btl
    # Full width: the Zen-Oh frame's glow reaches the canvas edges, so cover all of it, panel where the others have it.
    wt = background().crop((0, 0, W, 950))
    panel(wt, [24, 22, 1216, 944], fill=(4, 10, 26, 200), outline=(120, 170, 255, 70), r=18)
    text(wt, (620, 483 - 24), 'Waiting for game data', 52, WHITE, stroke=3, anchor='mm', italic=0.2, shadow=True)
    text(wt, (620, 483 + 42), "Your Zen-Oh's Orders appear once your save has loaded", 26, (200, 214, 240), black=False, anchor='mm')
    wt.save(o / 'ob_wait.png')
    _theme.WAIT_DATA['objectives'] = (wt, (0, 0))
    w += [image([X0, 380, CW, 220], 'o/ob_empty.png', need_bind='ob.empty_all'),
          image([X0, 380, CW, 220], 'o/ob_mine.png', need_bind='ob.empty_mine'),
          image([X0, 380, CW, 220], 'o/ob_train.png', need_bind='ob.train'),
          image([X0, 380, CW, 220], 'o/ob_cpu.png', need_bind='ob.cpu'),
          image([0, 0, W, 950], 'o/ob_wait.png', need_bind='ob.wait')]
    return w


# ---------- Episode Battle ----------
def space_bg():
    im = Image.new('RGBA', (W, H), (5, 8, 22, 255))
    neb = Image.new('RGBA', (W, H))
    d = ImageDraw.Draw(neb)
    d.ellipse([-260, 80, 520, 700], fill=(160, 70, 40, 90))
    d.ellipse([760, -120, 1400, 380], fill=(40, 90, 220, 110))
    d.ellipse([400, 700, 1300, 1200], fill=(70, 40, 150, 70))
    im.alpha_composite(neb.filter(ImageFilter.GaussianBlur(110)))
    rnd = random.Random(7)
    st = ImageDraw.Draw(im)
    for _ in range(260):
        x, y, r = rnd.randrange(W), rnd.randrange(H), rnd.choice([1, 1, 1, 2])
        st.ellipse([x, y, x + r, y + r], fill=(220, 230, 255, rnd.randrange(60, 220)))
    return im


def badge(im, x, y, label, col, fill_a=230):
    w = int(font(22).getlength(label)) + 40
    layer = Image.new('RGBA', im.size)
    ImageDraw.Draw(layer).rounded_rectangle([x - w, y, x, y + 40], 20, fill=col + (fill_a,), outline=(255, 255, 255, 180),
                                            width=2)
    im.alpha_composite(layer)
    text(im, (x - w / 2, y + 20), label, 22, (20, 20, 30) if sum(col) > 400 else WHITE, anchor='mm', italic=0.15)


def episode(e, image):
    data = json.loads((ROOT / 'data' / 'episode.json').read_text(encoding='utf-8'))
    bg = space_bg()
    text(bg, (40, 52), 'Episode Battle', 50, (200, 205, 220), anchor='lm', italic=0.15, shadow=True)
    plate = [40, 100, W - 40, 236]
    glow(bg, plate, (255, 200, 90), 14, 120)
    panel(bg, plate, fill=(235, 238, 245, 235), outline=(255, 255, 255, 255), r=14, width=3)
    for j, (k, title, col, icon) in enumerate(EP):
        y = EP_Y + j * (EP_H + EP_GAP)
        panel(bg, [40, y, W - 40, y + EP_H], fill=(8, 12, 30, 200), outline=col + (150,), r=16, width=2)
        bar = Image.new('RGBA', (10, EP_H - 28))
        ImageDraw.Draw(bar).rounded_rectangle([0, 0, 9, EP_H - 29], 5, fill=col + (255,))
        bg.alpha_composite(bar.filter(ImageFilter.GaussianBlur(5)), (52, y + 14)); bg.alpha_composite(bar, (52, y + 14))
        # v0.37: one heading marker for all three sections: a 30 px gem in the section colour, centred on the title
        gem = Image.new('RGBA', (44, 44))
        gd = ImageDraw.Draw(gem)
        gd.polygon([(22, 4), (40, 22), (22, 40), (4, 22)], fill=col + (90,))
        gem = gem.filter(ImageFilter.GaussianBlur(3))
        ImageDraw.Draw(gem).polygon([(22, 8), (36, 22), (22, 36), (8, 22)], fill=col + (255,), outline=(255, 255, 255, 220))
        bg.alpha_composite(gem, (74, y + 18))
        text(bg, (124, y + 40), title, 30, col, stroke=3, anchor='lm', italic=0.18, shadow=True)
    bg = bg.crop((0, 0, W, 950))
    bg.save(e / 'ep_page.png')
    w = [image([0, 0, W, 950], 'e/ep_page.png', need_bind='ep.on')]
    # title plate: saga, battle title, orange underline (one picture per title)
    for i, (key, s) in enumerate(zip(data['keys'], data['texts'])):
        if key.startswith('ST_ADIF_TITLE'):
            saga = SAGA.get(key.split('_')[3], 'Episode Battle')

            def draw(c, s=s, saga=saga):
                text(c, (30, 40), saga, 24, (90, 96, 120), black=False, anchor='lm')
                tw = text(c, (30, 90), s, 44, (30, 120, 200), anchor='lm', italic=0.15, max_w=780)
                ImageDraw.Draw(c).rectangle([30, 122, 30 + max(200, min(800, int(tw) + 60)), 126], fill=ORANGE + (255,))
            pic(e / f'tp_{i}.png', (840, 136), draw, colours=64)
        else:
            def body(c, s=s):
                text(c, (34, 23), s, 30, WHITE, stroke=2, anchor='lm', italic=0.1, max_w=1040)
            pic(e / f'el_{i}.png', (1080, 46), body, colours=64)
    pic(e / 'tp_none.png', (840, 136), lambda c: text(c, (30, 80), 'Episode Battle', 44, (30, 120, 200), anchor='lm',
                                                     italic=0.15))
    w += [image([40, 100, 840, 136], 'e/tp_none.png', need_bind='ep.notitle'),
          img([40, 100, 840, 136], 'file:art/e/tp_%d.png', 'sz.ep_title', 'ep.title'),
          # opponent bust on the right of the plate, standing on its bottom edge
          {'type': 'image', 'rect': [W - 46 - 236, 0, 236, 236], 'src_bind': 'sz.op_bust', 'src_hold': False,
           'need_bind': 'ep.bust'}]
    for k, title, col, icon in EP:
        dia = Image.new('RGBA', (22, 22))
        ImageDraw.Draw(dia).polygon([(11, 0), (22, 11), (11, 22), (0, 11)], fill=col + (255,))
        dia.save(e / f'dia_{k}.png')
    for j, (k, title, col, icon) in enumerate(EP):
        y = EP_Y + j * (EP_H + EP_GAP)
        for r in range(3):
            ty = y + 92 + r * 46
            w += [image([84, ty - 11, 22, 22], f'e/dia_{k}.png', need_bind=f'ep.{k}{r}'),
                  img([84, ty - 23, 1080, 46], 'file:art/e/el_%d.png', f'sz.ep_{k}{r}', f'ep.{k}{r}')]
    pic(e / 'none_a.png', (1080, 46), lambda c: text(c, (34, 23), 'None for this battle', 30, (130, 136, 156), stroke=2,
                                                    anchor='lm', italic=0.1))
    y = EP_Y + EP_H + EP_GAP
    w.append(image([84, y + 92 - 23, 1080, 46], 'e/none_a.png', need_bind='ep.none_a'))
    # Timed objective / alternate: the mission's own clock condition (sz.ep_tl_<k> seconds) and what is left of it.
    # One number, one meaning: bar and big number both show time LEFT; the caption gives the limit.
    x0, x1 = 118, W - 300
    track = Image.new('RGBA', (x1 - x0, 16))
    ImageDraw.Draw(track).rounded_rectangle([0, 0, x1 - x0 - 1, 15], 8, fill=(20, 24, 40, 255), outline=(255, 255, 255, 60))
    track.save(e / 'ttrack.png')
    for name, col in (('tblue', (90, 200, 255)), ('torange', (255, 190, 60))):
        f = Image.new('RGBA', (x1 - x0 - 4, 12))
        ImageDraw.Draw(f).rounded_rectangle([0, 0, x1 - x0 - 5, 11], 7, fill=col + (255,))
        f.save(e / f'{name}.png')
    for v in range(0, 601):
        m, s_ = divmod(v, 60)
        pic(e / f'tl_{v}.png', (200, 60), lambda c, m=m, s_=s_: text(c, (196, 30), f'{m}:{s_:02d}', 46, WHITE, stroke=3,
                                                                       anchor='rm', italic=0.12), colours=32)
        if v:
            pic(e / f'tc_{v}.png', (600, 32), lambda c, m=m, s_=s_: text(c, (0, 16), f'Must be done within {m}:{s_:02d}', 22,
                                                                          (150, 170, 200), black=False, anchor='lm'), colours=32)
    pic(e / 'tl_lbl.png', (200, 30), lambda c: text(c, (196, 15), 'TIME LEFT', 20, (150, 200, 255), anchor='rm', italic=0.12))
    pic(e / 'tl_up.png', (200, 30), lambda c: text(c, (196, 15), "Time's up", 20, (255, 120, 100), anchor='rm', italic=0.12))
    pic(e / 'tc_hold.png', (600, 32), lambda c: text(c, (0, 16), 'Hold out until the clock runs out', 22, (150, 170, 200),
                                                    black=False, anchor='lm'))
    for j, k in ((0, 'c'), (1, 'a')):
        y = EP_Y + j * (EP_H + EP_GAP)
        g = f'ep.timed_{k}'
        w += [image([x0, y + 150, x1 - x0, 16], 'e/ttrack.png', need_bind=g),
              {'type': 'bar', 'rect': [x0 + 2, y + 152, x1 - x0 - 4, 12], 'bind': f'ep.tfrac_{k}', 'max': 10000,
               'image': 'file:art/e/tblue.png', 'color': '#00000000', 'bg': '#00000000', 'frame': 0, 'need_bind': f'ep.tblue_{k}'},
              {'type': 'bar', 'rect': [x0 + 2, y + 152, x1 - x0 - 4, 12], 'bind': f'ep.tfrac_{k}', 'max': 10000,
               'image': 'file:art/e/torange.png', 'color': '#00000000', 'bg': '#00000000', 'frame': 0, 'need_bind': f'ep.torange_{k}'},
              image([W - 70 - 196, y + 113, 200, 30], 'e/tl_lbl.png', need_bind=f'ep.tlive_{k}'),
              image([W - 70 - 196, y + 113, 200, 30], 'e/tl_up.png', need_bind=f'ep.tup_{k}'),
              img([W - 70 - 196, y + 136, 200, 60], 'file:art/e/tl_%d.png', f'ep.tleft_{k}', g),
              (img([x0, y + 178, 600, 32], 'file:art/e/tc_%d.png', f'ep.tlim_{k}', g) if k == 'a'
               else image([x0, y + 178, 600, 32], 'e/tc_hold.png', need_bind=g))]
    pill = Image.new('RGBA', (320, 44))
    badge(pill, 318, 2, 'In progress', (60, 70, 100))
    pill.save(e / 'inprog.png')
    w.append(image([W - 64 - 318, EP_Y + 18, 320, 44], 'e/inprog.png', need_bind='ep.live'))
    return w


# ---------- Routes (v0.38): every battle of the saga's chart map, what-ifs branching off ----------
# Rows come from data/routes.json (tools/routes_build.py); the module publishes per row sz.rt_k<i> (glyph:
# 0 section, 1 cleared, 2 open, 3 locked, 6 what-if found, 7 what-if locked), sz.rt_p<i> (picture r/t_<n>.png:
# 2*row + 1 for the locked variant) and sz.rt_h<i> (1 now playing, 2 last played).
RT_ROWS = 100
RT_H = 64
RT_VIEW = [40, 348, W - 80, 552]       # list viewport (y 348..900); the hold hint sits below it
RT_GX = 70                             # node glyph centre, relative to the row's left edge (x 40)
BLUE, GREY, DIM = (90, 200, 255), (120, 128, 150), (150, 158, 180)
SAGAS = None


def rt_row_pic(path, r, locked):
    c = Image.new('RGBA', (W - 80, RT_H))
    d = ImageDraw.Draw(c)
    if r['t'] == 'section':
        lab = ('What-if  ·  ' if r['if'] else '') + r['title']
        tw = text(c, (20, 36), lab, 26, (120, 200, 255) if r['if'] else (255, 200, 120), stroke=2, anchor='lm',
                  italic=0.15, max_w=900)
        d.rectangle([20 + int(min(tw, 900)) + 26, 36, W - 120, 38], fill=((90, 170, 255, 110) if r['if'] else (255, 180, 80, 100)))
    elif r['t'] == 'node':
        s = '???' if (locked and r['route'] == 'if') else r['title']
        col = WHITE if not locked else GREY
        text(c, (RT_GX + 46, 33), s, 28, col, stroke=2 if not locked else 0, anchor='lm', italic=0.1, max_w=W - 80 - 140 - 230)
    else:
        # elbow from the spine to a diamond, then a label line and the condition / title line
        x0 = RT_GX
        col = BLUE if not locked else GREY
        d.line([(x0 + 16, 4), (x0 + 16, 30), (x0 + 52, 30)], fill=col + (200,), width=3)
        gx, gy = x0 + 70, 30
        dia = [(gx, gy - 13), (gx + 13, gy), (gx, gy + 13), (gx - 13, gy)]
        d.polygon(dia, fill=(col + (255,)) if not locked else (20, 26, 44, 255), outline=col + (255,))
        if not locked:
            d.polygon(dia, outline=(255, 255, 255, 200))
        kind = {'if': 'WHAT-IF  ·  ' + (r['route'] or ''), 'alt': 'ALTERNATE OUTCOME', 'rejoin': 'BACK TO THE STORY'}[r['kind']]
        if locked: kind += '  ·  LOCKED'
        text(c, (gx + 30, 17), kind, 17, col, anchor='lm', max_w=W - 80 - gx - 60)
        how = ('Choose: ' if r.get('choice') else 'Needs: ') + r['cond'] if r['cond'] else ''
        if not locked:
            line = r['title'] + (f'  ·  {how}' if how else '')
            text(c, (gx + 30, 44), line, 22, (215, 225, 245), black=False, anchor='lm', max_w=W - 80 - gx - 60)
        else:
            show = r['title'] if r['kind'] == 'rejoin' else '???'
            text(c, (gx + 30, 44), show + (f'  ·  {how}' if how else ''), 22, DIM, black=False, anchor='lm',
                 max_w=W - 80 - gx - 60)
    return c


def routes(r, image):
    global SAGAS
    data = json.loads((ROOT / 'data' / 'routes.json').read_text(encoding='utf-8'))
    SAGAS = data['sagas']
    for sg in SAGAS:
        for row in sg['rows']:
            for v in (0, 1):
                rt_row_pic(r / f't_{2 * row["pic"] + v}.png', row, v == 1).quantize(48, Image.Quantize.FASTOCTREE).save(
                    r / f't_{2 * row["pic"] + v}.png', optimize=True)
    bg = background().crop((0, 0, W, 950))
    text(bg, (40, 52), 'Routes', 50, (200, 205, 220), anchor='lm', italic=0.15, shadow=True)
    panel(bg, [40, 96, W - 40, 186], fill=(0, 0, 0, 130), outline=(255, 255, 255, 60), r=16)
    for x, g in ((86, 'l'), (W - 86, 'r')):
        lay = Image.new('RGBA', bg.size)
        ImageDraw.Draw(lay).ellipse([x - 30, 141 - 30, x + 30, 141 + 30], fill=(0, 0, 0, 170), outline=(255, 255, 255, 170), width=3)
        bg.alpha_composite(lay)
        pts = [(x + 7, 141 - 13), (x - 9, 141), (x + 7, 141 + 13)] if g == 'l' else [(x - 7, 141 - 13), (x + 9, 141), (x - 7, 141 + 13)]
        ImageDraw.Draw(bg).line(pts, fill=WHITE + (255,), width=5, joint='curve')
    panel(bg, [40, 198, W - 40, 336], fill=(8, 12, 30, 190), outline=(255, 255, 255, 50), r=16)
    bg.save(r / 'rt_page.png')
    w = [image([0, 0, W, 950], 'r/rt_page.png', need_bind='rt.vis')]
    # saga name + counters
    for k, sg in enumerate(SAGAS):
        pic(r / f'sg_{k}.png', (560, 70), lambda c, s=sg['name']: text(c, (0, 35), s, 40, WHITE, stroke=3, anchor='lm',
                                                                     italic=0.18, shadow=True, max_w=550))
    for v in range(0, 121):
        pic(r / f'nd_{v}.png', (90, 34), lambda c, v=v: text(c, (88, 17), str(v), 28, WHITE, stroke=2, anchor='rm', italic=0.1),
            colours=32)
        pic(r / f'nb_{v}.png', (90, 34), lambda c, v=v: text(c, (88, 17), str(v), 28, BLUE, stroke=2, anchor='rm', italic=0.1),
            colours=32)
        pic(r / f'tt_{v}.png', (300, 34), lambda c, v=v: text(c, (4, 17), f'/ {v}  episodes cleared', 20, (200, 214, 240),
                                                            black=False, anchor='lm'), colours=32)
        pic(r / f'wt_{v}.png', (300, 34), lambda c, v=v: text(c, (4, 17), f'/ {v}  what-ifs found', 20, (170, 210, 245),
                                                            black=False, anchor='lm'), colours=32)
    w += [img([128, 106, 560, 70], 'file:art/r/sg_%d.png', 'sz.rt_saga', 'rt.vis'),
          img([700, 107, 90, 34], 'file:art/r/nd_%d.png', 'rt.done', 'rt.vis'),
          img([792, 107, 300, 34], 'file:art/r/tt_%d.png', 'rt.total', 'rt.vis'),
          img([700, 141, 90, 34], 'file:art/r/nb_%d.png', 'rt.wf', 'rt.vis'),
          img([792, 141, 300, 34], 'file:art/r/wt_%d.png', 'rt.wt', 'rt.vis'),
          {'type': 'rect', 'rect': [40, 100, 110, 82], 'color': '#00000000', 'frame': 0, 'on_tap': 'rt.prev',
           'need_bind': 'rt.arrows', 'keep_max': 0},
          {'type': 'rect', 'rect': [W - 150, 100, 110, 82], 'color': '#00000000', 'frame': 0, 'on_tap': 'rt.next',
           'need_bind': 'rt.arrows', 'keep_max': 0}]
    # glyphs: 1 cleared (green dot), 2 open (white ring), 3 locked (grey lock); 0/6/7 draw nothing
    for k in range(8):
        g = Image.new('RGBA', (60, 60))
        d = ImageDraw.Draw(g)
        col = {1: (120, 255, 110), 2: (235, 240, 255), 3: (110, 118, 140)}.get(k)
        if col:
            if k != 3:
                halo = Image.new('RGBA', (60, 60))
                ImageDraw.Draw(halo).ellipse([8, 8, 52, 52], fill=col + (110,))
                g.alpha_composite(halo.filter(ImageFilter.GaussianBlur(5)))
                d = ImageDraw.Draw(g)
            d.ellipse([11, 11, 49, 49], fill=(10, 14, 30, 255), outline=col + (255,), width=4)
            if k == 1: d.ellipse([19, 19, 41, 41], fill=col + (255,))
            if k == 3:
                d.rounded_rectangle([21, 28, 39, 42], 3, fill=col + (255,))
                d.arc([23, 17, 37, 33], 180, 360, fill=col + (255,), width=3)
        g.save(r / f'g_{k}.png')
    spine = Image.new('RGBA', (6, RT_H))
    ImageDraw.Draw(spine).rectangle([1, 0, 4, RT_H], fill=(255, 255, 255, 70))
    spine.save(r / 'spine.png')
    hl = Image.new('RGBA', (W - 80, RT_H))
    lay = Image.new('RGBA', hl.size)
    ImageDraw.Draw(lay).rounded_rectangle([RT_GX + 34, 6, W - 80 - 24, RT_H - 6], 18, fill=ORANGE + (60,))
    hl.alpha_composite(lay.filter(ImageFilter.GaussianBlur(8)))
    ImageDraw.Draw(hl).rounded_rectangle([RT_GX + 34, 6, W - 80 - 24, RT_H - 6], 18, fill=(60, 30, 0, 150), outline=ORANGE + (255,),
                                         width=3)
    hl.save(r / 'here.png')
    for k, lab in ((1, 'NOW PLAYING'), (2, 'LAST PLAYED'), (3, 'YOU ARE HERE')):
        pic(r / f'tag_{k}.png', (220, RT_H), lambda c, lab=lab: text(c, (200, RT_H // 2), lab, 19, ORANGE, anchor='rm'))
    pic(r / 'tag_0.png', (220, RT_H), lambda c: None)
    rows = []
    i, y = '{i}', RT_VIEW[1]
    rows += [image([40 + RT_GX - 3, y, 6, RT_H], 'r/spine.png', need_bind=f'rt{i}.spine'),
             image([40, y, W - 80, RT_H], 'r/here.png', need_bind=f'rt{i}.here'),
             img([40, y, W - 80, RT_H], 'file:art/r/t_%d.png', f'sz.rt_p{i}', f'rt{i}.on'),
             img([40 + RT_GX - 30, y + 2, 60, 60], 'file:art/r/g_%d.png', f'sz.rt_k{i}', f'rt{i}.node'),
             img([W - 40 - 244, y, 220, RT_H], 'file:art/r/tag_%d.png', f'sz.rt_h{i}', f'rt{i}.here'),
             {'type': 'rect', 'rect': [40, y, W - 80, RT_H], 'color': '#00000000', 'frame': 0, 'on_hold': f'rt.hold{i}',
              'hold_ms': 350, 'need_bind': f'rt{i}.hold', 'keep_max': 0}]
    region = {'id': 'rt.list', 'rect': RT_VIEW, 'count_bind': 'rt.rows', 'row_h': RT_H, 'pad': 0,
              'show_bind': 'rt.nodet', 'reset_bind': 'sz.rt_saga', 'bar': '#C0FFFFFF', 'bar_track': '#30FFFFFF', 'bar_w': 6,
              # v0.38.2: keep the "you are here" / "now playing" row in view, following the map cursor
              'follow_bind': 'sz.rt_here', 'follow_open': True}
    for k, row in enumerate(rows):
        row.update({'repeat': RT_ROWS, 'repeat_dy': RT_H, 'repeat_bind': 'rt.rows', 'scroll': region if k == 0 else 'rt.list'})
    w += rows
    pic(r / 'hint.png', (W - 80, 36), lambda c: text(c, ((W - 80) / 2, 18), 'Hold an episode to see its story, objectives and record',
                                                     20, (150, 165, 200), black=False, anchor='mm'))
    w.append(image([40, 904, W - 80, 36], 'r/hint.png', need_bind='rt.nodet'))
    # (v0.38.3's map-cursor debug line removed in v0.38.4: the cursor is read from the LocalSingleton)
    # pinned card: where you are (now playing / last played) and the what-if right after it
    pic(r / 'nohere.png', (W - 80, 138), lambda c: (text(c, ((W - 80) / 2, 52), 'Pick an episode on the map to start', 30, WHITE,
                                                         stroke=2, anchor='mm', italic=0.12),
                                                    text(c, ((W - 80) / 2, 96), 'Your last played battle shows here', 22,
                                                         (170, 185, 215), black=False, anchor='mm')))
    w += [image([40, 198, W - 80, 138], 'r/nohere.png', need_bind='rt.nohere'),
          img([40, 268, W - 80, RT_H], 'file:art/r/t_%d.png', 'sz.rt_bp', 'rt.hasbr'),
          {'type': 'rect', 'rect': [40, 198, W - 80, 138], 'color': '#00000000', 'frame': 0, 'on_hold': 'rt.holdhere',
           'hold_ms': 350, 'need_bind': 'rt.holdh', 'keep_max': 0}]
    # v0.39.2: the "here" row sits at the top when a what-if follows it, else centred in the card (no empty half)
    for y, gate in ((204, 'rt.hasbr'), (235, 'rt.hereonly')):
        w += [image([40, y, W - 80, RT_H], 'r/here.png', need_bind=gate),
              img([40, y, W - 80, RT_H], 'file:art/r/t_%d.png', 'sz.rt_hp', gate),
              img([40 + RT_GX - 30, y + 2, 60, 60], 'file:art/r/g_%d.png', 'sz.rt_hs', gate),
              img([W - 40 - 244, y, 220, RT_H], 'file:art/r/tag_%d.png', 'sz.rt_hk', gate)]
    return w


def wrap(s, size, width, black=False):
    """Greedy word wrap for the details text (the game's synopses come pre-broken at ~40 columns)."""
    f = font(size, black)
    out, line = [], ''
    for word in s.split():
        t = (line + ' ' + word).strip()
        if f.getlength(t) <= width or not line:
            line = t
        else:
            out.append(line); line = word
    if line: out.append(line)
    return out


def rt_detail_pic(path, d):
    """v0.38.5: the opponent's bust sits top right (a module picture over this one); title and the first story lines
    keep clear of it, the rest of the story uses the full width."""
    PW, PH = 1160, 600
    BUST_W, BUST_H = 270, 236          # area kept free top right when there is an opponent
    c = Image.new('RGBA', (PW, PH))
    dd = ImageDraw.Draw(c)
    side = PW - (BUST_W if d.get('enemy') else 0) - 20
    lab = ('What-if  ·  ' if d['is_if'] else '') + (d['route'] or '') + (f"  ·  {d['chapter']}" if d['chapter'] else '')
    text(c, (10, 24), lab, 26, (120, 200, 255) if d['is_if'] else (255, 200, 120), anchor='lm', italic=0.12, max_w=side)
    tw = text(c, (10, 84), d['title'], 56, WHITE, stroke=3, anchor='lm', italic=0.18, shadow=True, max_w=side - 10)
    dd.rectangle([10, 124, 10 + max(260, min(side - 10, int(tw) + 50)), 128], fill=ORANGE + (255,))
    blocks = []
    if d['obj']: blocks.append(('Objective', (120, 255, 110), d['obj'][:3]))
    if d['alt']: blocks.append(('Alternate objective', (90, 200, 255), d['alt'][:1]))
    obj_h = sum(36 + 38 * len(v) + 10 for _, _, v in blocks)
    paras = [' '.join(l.strip() for l in p.split('\n') if l.strip()) for p in d['syn'].split('\n\n')]
    paras = [p for p in paras if p]
    top, room = 148, PH - 148 - obj_h - 14

    def flow(size):
        """Lines as (y, text): narrower while beside the bust, full width below it."""
        lh, gap = int(size * 1.32), int(size * 0.55)
        f = font(size, False)
        out, y = [], top
        for p in paras:
            line = ''
            for word in p.split():
                width = (side - 20) if y < BUST_H + 6 else PW - 30
                t = (line + ' ' + word).strip()
                if f.getlength(t) <= width or not line:
                    line = t
                else:
                    out.append((y, line)); y += lh; line = word
            if line: out.append((y, line)); y += lh
            y += gap
        return out, lh, y - gap - top
    for size in range(30, 17, -1):
        lines, lh, used = flow(size)
        if used <= room: break
    end = top
    for y, l in lines:
        if y + lh > top + room: break
        text(c, (12, y + lh // 2), l, size, (220, 228, 246), black=False, anchor='lm')
        end = y + lh
    # v0.39.3: objectives follow the story (they used to sit at the bottom, leaving a gap above them)
    y = min(PH - obj_h, end + 18)
    for name, col, lines_ in blocks:
        text(c, (12, y + 18), name, 26, col, stroke=2, anchor='lm', italic=0.15)
        y += 36
        for l in lines_:
            dd.polygon([(22, y + 19 - 9), (31, y + 19), (22, y + 19 + 9), (13, y + 19)], fill=col + (255,))
            text(c, (44, y + 19), l, 30, WHITE, stroke=2, anchor='lm', italic=0.08, max_w=PW - 60)
            y += 38
        y += 10
    c.quantize(48, Image.Quantize.FASTOCTREE).save(path, optimize=True)
    used = max(end, y if blocks else end)
    if d.get('enemy'): used = max(used, BUST_H)
    return used  # content height inside the picture (it sits at y 28 on the page)


# v0.39.3: the record block (divider, CLEARED / Won N, LEADS TO) moves up under short stories. Its divider sits at
# one of these page ys; the module publishes the slot per detail picture (sz.rt_dslot, native/sz/rt_slots_gen.h).
DET_SLOTS = [360, 450, 540, 629]


def routes_detail(r, image):
    """Hold a row: its episode in full (v0.38.1). Flag rt.sel = row + 1; the module publishes sz.rt_d*."""
    slots = {}
    for sg in SAGAS:
        for d in sg['details']:
            used = rt_detail_pic(r / f'd_{d["pic"]}.png', d)
            need = 28 + used + 14
            slots[d['pic']] = next((k for k, y in enumerate(DET_SLOTS) if y >= need), len(DET_SLOTS) - 1)
    n = max(slots) + 1 if slots else 0
    hdr = ['// Generated by companion/objectives.py (routes_detail): record-block slot per detail picture.', '#pragma once',
           '#include <cstdint>', f'static const int kDetSlotN = {n};',
           'static const uint8_t kDetSlot[' + str(max(n, 1)) + '] = {' + ','.join(str(slots.get(i, len(DET_SLOTS) - 1)) for i in range(max(n, 1))) + '};']
    (ROOT / 'data' / 'rt_slots_gen.h').write_text('\n'.join(hdr) + '\n')  # copied to native/sz/ for the module build
    if (ROOT.parent / 'native' / 'sz').is_dir():
        (ROOT.parent / 'native' / 'sz' / 'rt_slots_gen.h').write_text('\n'.join(hdr) + '\n')
    ov = Image.new('RGBA', (W, 950), (0, 0, 0, 215))
    panel(ov, [24, 16, W - 24, 940], fill=(8, 12, 30, 255), outline=(255, 200, 120, 160), r=20, width=3)
    band = Image.new('RGBA', ov.size)
    ImageDraw.Draw(band).ellipse([-200, -260, W + 200, 200], fill=(255, 150, 60, 46))
    band = band.filter(ImageFilter.GaussianBlur(60))
    mask = Image.new('L', ov.size, 0)
    ImageDraw.Draw(mask).rounded_rectangle([27, 19, W - 27, 937], 18, fill=255)
    band.putalpha(ImageChops.multiply(band.split()[3], mask))
    ov.alpha_composite(band)
    pic(r / 'det_div.png', (W - 88, 2), lambda c: ImageDraw.Draw(c).rectangle([0, 0, W - 88, 1], fill=(255, 200, 120, 70)))
    text(ov, (W / 2, 912), 'Tap anywhere to close', 22, (255, 200, 120), anchor='mm')
    ov.save(r / 'det_bg.png')
    # v0.39.3: centred in the panel, no divider under it
    pic(r / 'det_lock.png', (1160, 860), lambda c: (text(c, (580, 410), 'Locked', 52, GREY, stroke=3, anchor='mm', italic=0.18),
                                                   text(c, (580, 480), 'Clear the episodes before it to open this one', 26,
                                                        DIM, black=False, anchor='mm')))
    for k, lab, col in ((1, 'NOT CLEARED YET', (235, 240, 255)), (2, 'CLEARED', (120, 255, 110))):
        pic(r / f'ds_{k}.png', (300, 40), lambda c, lab=lab, col=col: text(c, (4, 20), lab, 26, col, stroke=2, anchor='lm', italic=0.15))
    pic(r / 'ds_0.png', (300, 40), lambda c: None)
    for v in range(100):
        pic(r / f'dc_{v}.png', (300, 40), lambda c, v=v: text(c, (4, 20), 'Not won yet' if v == 0 else
                                                            f'Won {v} time{"s" if v != 1 else ""}', 28, (215, 225, 245),
                                                            black=False, anchor='lm'), colours=32)
        pic(r / f'da_{v}.png', (600, 40), lambda c, v=v: text(c, (4, 20), 'Alternate objective: not cleared yet' if v == 0 else
                                                            f'Alternate objective cleared {v} time{"s" if v != 1 else ""}', 28,
                                                            BLUE, black=False, anchor='lm'), colours=32)
    pic(r / 'leads.png', (400, 34), lambda c: text(c, (4, 17), 'LEADS TO', 24, (255, 200, 120), anchor='lm', italic=0.12))
    halo = Image.new('RGBA', (300, 300))
    ImageDraw.Draw(halo).ellipse([30, 40, 270, 280], fill=(255, 170, 80, 120))
    halo = halo.filter(ImageFilter.GaussianBlur(34))
    halo.save(r / 'det_halo.png')
    w = [image([0, 0, W, 950], 'r/det_bg.png', need_bind='rt.det'),
         image([W - 40 - 284, 10, 300, 300], 'r/det_halo.png', need_bind='rt.dbust'),
         {'type': 'image', 'rect': [W - 40 - 252, 24, 236, 236], 'src_bind': 'sz.rt_dbust', 'src_hold': False,
          'need_bind': 'rt.dbust'},
         img([40, 28, 1160, 600], 'file:art/r/d_%d.png', 'sz.rt_dp', 'rt.dshow'),
         image([40, 28, 1160, 860], 'r/det_lock.png', need_bind='rt.dlock')]
    for k, dy in enumerate(DET_SLOTS):  # record block at slot k (offsets as in v0.38: divider 629, row 640, ...)
        o = dy - 629
        w += [image([44, dy, W - 88, 2], 'r/det_div.png', need_bind=f'rt.ds{k}'),
              img([44, 640 + o, 300, 40], 'file:art/r/ds_%d.png', 'sz.rt_dst', f'rt.ds{k}'),
              img([290, 640 + o, 300, 40], 'file:art/r/dc_%d.png', 'rt.dn', f'rt.dbat{k}'),
              img([560, 640 + o, 600, 40], 'file:art/r/da_%d.png', 'rt.da', f'rt.dalt{k}'),
              image([44, 700 + o, 400, 34], 'r/leads.png', need_bind=f'rt.db0on{k}'),
              img([40, 736 + o, W - 80, RT_H], 'file:art/r/t_%d.png', 'sz.rt_db0', f'rt.db0on{k}'),
              img([40, 800 + o, W - 80, RT_H], 'file:art/r/t_%d.png', 'sz.rt_db1', f'rt.db1on{k}')]
    w += [{'type': 'rect', 'rect': [0, 0, W, 950], 'color': '#00000000', 'frame': 0, 'on_tap': 'rt.close',
          'need_bind': 'rt.det', 'keep_max': 0}]
    return w


def build(art, image):
    o, e, r = art / 'o', art / 'e', art / 'r'
    o.mkdir(exist_ok=True)
    e.mkdir(exist_ok=True)
    r.mkdir(exist_ok=True)
    im = background()
    frame(im)
    tabs(im, 'Objectives')
    w = zen(o, image, im) + episode(e, image) + routes(r, image) + toggles(o, image) + routes_detail(r, image)
    return im, w


ACTIONS = {'ob.view0': {'kind': 'flag', 'flag': 'ob.view', 'value': 0}, 'ob.view1': {'kind': 'flag', 'flag': 'ob.view', 'value': 1},
           'ob.view2': {'kind': 'flag', 'flag': 'ob.view', 'value': 2},
           'ob.map0': {'kind': 'flag', 'flag': 'ob.view', 'value': 2}, 'ob.map1': {'kind': 'flag', 'flag': 'ob.view', 'value': 1},
           'rt.next': {'kind': 'flag', 'flag': 'rt.n', 'cycle': 1000}, 'rt.prev': {'kind': 'flag', 'flag': 'rt.p', 'cycle': 1000},
           'rt.close': {'kind': 'flag', 'flag': 'rt.sel', 'value': 0}, 'rt.holdhere': {'kind': 'flag', 'flag': 'rt.sel', 'value': 1000},
           'ob.mine0': {'kind': 'flag', 'flag': 'ob.mine', 'value': 0}, 'ob.mine1': {'kind': 'flag', 'flag': 'ob.mine', 'value': 1}}
FLAGS = {'ob.view': 0, 'ob.mine': 0, 'rt.n': 0, 'rt.p': 0, 'rt.sel': 0}
for _i in range(100):  # hold row i: rt.sel = i + 1 (1000 = the pinned "here" card)
    ACTIONS[f'rt.hold{_i}'] = {'kind': 'flag', 'flag': 'rt.sel', 'value': _i + 1}
# Episode Battle view switch (v0.39.1): one segmented control in the same place on every view, so it never
# jumps while you toggle. It sits in the strip every view leaves free: right of the Zen-Oh's Orders banner's slant
# (x ~520 at the tray's height) and left of the opponent's bust on Episode (x 958): centred in that strip on
# x 747 with ~28 px clear on the left and ~12 px on the right, vertically on the title row.
# A dark tray holds the segments, so it reads the same over the stars (Episode, Routes) and the zigzag (Zen-Oh).
SEG_CX, SEG_Y, SEG_H, SEG_PAD = 747, 30, 44, 6


def seg_row(items):
    """[(label, width)] -> [(label, [x, y, w, h])], centred on SEG_CX, touching (the tray shows the split)."""
    total = sum(w for _, w in items)
    x = SEG_CX - total // 2
    out = []
    for label, w in items:
        out.append((label, [x, SEG_Y, w, SEG_H]))
        x += w
    return out


_VIEW = dict(seg_row([('Episode', 108), ('Routes', 108), ("Zen-Oh's Orders", 170)]))
VIEW_PILLS = [('Episode', _VIEW['Episode']), ("Zen-Oh's Orders", _VIEW["Zen-Oh's Orders"]), ('Routes', _VIEW['Routes'])]
# On the Episode Battle map (no battle): Routes | Zen-Oh's Orders, same tray and centre.
MAP_PILLS = seg_row([('Routes', 130), ("Zen-Oh's Orders", 170)])
# In battle, Zen-Oh's Orders: All orders | My fighters (orders for your team's fighters only; module reads ob.mine).
MINE_PILLS = [('All orders', [62, 104, 170, 40]), ('My fighters', [244, 104, 170, 40])]


def pill_pic(path, w, h, label, on, size):
    im = Image.new('RGBA', (w + 28, h + 28))
    pill(im, [14, 14, 14 + w, 14 + h], selected=on, label=label, size=size)
    im.save(path)


def seg_pic(path, w, h, label, on, size):
    """A segment of the view switch: the orange pill when selected, just its label otherwise (the tray is the rim)."""
    im = Image.new('RGBA', (w + 28, h + 28))
    if on:
        pill(im, [14 + 2, 14 + 1, 14 + w - 2, 14 + h - 1], selected=True, label=label, size=size)
    else:
        text(im, (14 + w / 2, 14 + h / 2), label, size, (220, 228, 245), stroke=3, anchor='mm', italic=0.18)
    im.save(path)


def tray_pic(path, pills):
    x0 = pills[0][1][0] - SEG_PAD
    x1 = max(r[0] + r[2] for _, r in pills) + SEG_PAD
    w, h = x1 - x0, SEG_H + 2 * SEG_PAD
    im = Image.new('RGBA', (w + 16, h + 16))
    sh = Image.new('RGBA', im.size)
    ImageDraw.Draw(sh).rounded_rectangle([8, 11, 8 + w, 11 + h], radius=h // 2, fill=(0, 0, 0, 110))
    im.alpha_composite(sh.filter(ImageFilter.GaussianBlur(4)))
    ImageDraw.Draw(im).rounded_rectangle([8, 8, 8 + w, 8 + h], radius=h // 2, fill=(8, 14, 34, 228),
                                         outline=(255, 255, 255, 120), width=2)
    im.save(path)
    return [x0 - 8, SEG_Y - SEG_PAD - 8, w + 16, h + 16]


def toggles(o, image):
    w = []
    for group, pills, flag, size in (('view', VIEW_PILLS, 'ob.v', 18), ('mine', MINE_PILLS, 'ob.f', 18), ('map', MAP_PILLS, 'ob.m', 18)):
        gate = {'view': 'ob.vtabs', 'mine': 'ob.fon', 'map': 'ob.mtabs'}[group]
        seg = group != 'mine'
        if seg:
            ordered = sorted(pills, key=lambda p: p[1][0])
            w.append(image(tray_pic(o / f'{group}_tray.png', ordered), f'o/{group}_tray.png', need_bind=gate))
        for j, (label, (x, y, pw, ph)) in enumerate(pills):
            for on in (0, 1):
                (seg_pic if seg else pill_pic)(o / f'{group}{j}_{on}.png', pw, ph, label, on, size)
            w += [image([x - 14, y - 14, pw + 28, ph + 28], f'o/{group}{j}_0.png', need_bind=f'{flag}{j}x'),
                  image([x - 14, y - 14, pw + 28, ph + 28], f'o/{group}{j}_1.png', need_bind=f'{flag}{j}'),
                  {'type': 'rect', 'rect': [x, y - 6, pw, ph + 12], 'color': '#00000000', 'frame': 0,
                   'on_tap': f'ob.{group}{j}', 'need_bind': gate, 'keep_max': 0}]
    return w


def derived():
    out = [{'name': 'ep.vis', 'expr': 'sz.ep_ok >= 1 && @flag:ob.view < 1'},
           # Routes: chosen in an Episode Battle, or the default on the Episode Battle map (until Zen-Oh's is picked)
           {'name': 'rt.onmap', 'expr': 'sz.rt_map >= 1 && battle.live < 1 && sz.ep_ok < 1'},
           {'name': 'rt.vis', 'expr': 'sz.rt_ok >= 1 && ((sz.ep_ok >= 1 && @flag:ob.view == 2) || (rt.onmap && @flag:ob.view != 1))'},
           {'name': 'ob.vtabs', 'expr': 'sz.ep_ok >= 1 && rt.det < 1'},
           {'name': 'ob.mtabs', 'expr': 'rt.onmap && sz.rt_ok >= 1 && rt.det < 1'},
           {'name': 'ob.v0', 'expr': 'ep.vis'},
           {'name': 'ob.v1', 'expr': 'sz.ep_ok >= 1 && @flag:ob.view == 1'},
           {'name': 'ob.v2', 'expr': 'sz.ep_ok >= 1 && rt.vis'},
           {'name': 'ob.m0', 'expr': 'ob.mtabs && rt.vis'}, {'name': 'ob.m1', 'expr': 'ob.mtabs && rt.vis < 1'},
           {'name': 'ob.v2x', 'expr': 'ob.vtabs && ob.v2 < 1'},
           {'name': 'ob.m0x', 'expr': 'ob.mtabs && ob.m0 < 1'}, {'name': 'ob.m1x', 'expr': 'ob.mtabs && ob.m1 < 1'},
           {'name': 'rt.rows', 'expr': f'rt.vis ? clamp(sz.rt_n, 0, {RT_ROWS}) : 0'},
           {'name': 'rt.done', 'expr': 'clamp(sz.rt_done, 0, 120)'}, {'name': 'rt.total', 'expr': 'clamp(sz.rt_total, 0, 120)'},
           {'name': 'rt.wf', 'expr': 'clamp(sz.rt_wf, 0, 120)'}, {'name': 'rt.wt', 'expr': 'clamp(sz.rt_wt, 0, 120)'},
           {'name': 'rt.hashere', 'expr': 'rt.vis && sz.rt_here >= 0 && sz.rt_hp >= 0'},
           # hold-for-details overlay
           {'name': 'rt.det', 'expr': 'rt.vis && @flag:rt.sel >= 1 && sz.rt_dp >= -1 && sz.rt_dsel == @flag:rt.sel'},
           {'name': 'rt.nodet', 'expr': 'rt.vis && rt.det < 1'},
           {'name': 'rt.dbgon', 'expr': 'rt.nodet && rt.onmap'},
           {'name': 'rt.arrows', 'expr': 'rt.nodet'},
           {'name': 'rt.holdh', 'expr': 'rt.nodet && rt.hashere'},
           {'name': 'rt.dshow', 'expr': 'rt.det && sz.rt_dst >= 1 && sz.rt_dp >= 0'},
           {'name': 'rt.dlock', 'expr': 'rt.det && rt.dshow < 1'},
           {'name': 'rt.dbust', 'expr': 'rt.dshow && sz.rt_dbok >= 1'},
           {'name': 'rt.dbat', 'expr': 'rt.dshow && sz.rt_dbat >= 1'},
           {'name': 'rt.dalt', 'expr': 'rt.dbat && sz.rt_dalt >= 1'},
           {'name': 'rt.dn', 'expr': 'clamp(sz.rt_dn, 0, 99)'}, {'name': 'rt.da', 'expr': 'clamp(sz.rt_da, 0, 99)'},
           {'name': 'rt.db0on', 'expr': 'rt.dshow && sz.rt_db0 >= 0'}, {'name': 'rt.db1on', 'expr': 'rt.dshow && sz.rt_db1 >= 0'},
           {'name': 'rt.dslot', 'expr': f'clamp(sz.rt_dslot, 0, {len(DET_SLOTS) - 1})'},
           {'name': 'rt.nohere', 'expr': 'rt.vis && rt.hashere < 1'},
           {'name': 'rt.hasbr', 'expr': 'rt.hashere && sz.rt_bp >= 0'},
           {'name': 'rt.hereonly', 'expr': 'rt.hashere && sz.rt_bp < 0'},
           {'name': 'ob.fon', 'expr': 'battle.live && sz.ob_state >= 1 && (sz.ob_where == 0 || sz.ob_where == 3) && ep.vis < 1 && rt.vis < 1'},
           {'name': 'ob.f0', 'expr': 'ob.fon && @flag:ob.mine < 1'},
           {'name': 'ob.f1', 'expr': 'ob.fon && @flag:ob.mine >= 1'},
           {'name': 'ob.v0x', 'expr': 'ob.vtabs && ob.v0 < 1'}, {'name': 'ob.v1x', 'expr': 'ob.vtabs && ob.v1 < 1'},
           {'name': 'ob.f0x', 'expr': 'ob.fon && ob.f0 < 1'}, {'name': 'ob.f1x', 'expr': 'ob.fon && ob.f1 < 1'},
           {'name': 'ob.empty_all', 'expr': 'ob.empty && ob.f1 < 1 && ep.vis < 1 && rt.vis < 1'},
           {'name': 'ob.empty_mine', 'expr': 'ob.empty && ob.f1 && ep.vis < 1 && rt.vis < 1'},
           {'name': 'ob.epsub', 'expr': '0'},
           {'name': 'ob.live', 'expr': 'battle.live && (sz.ob_where == 0 || sz.ob_where == 3) && sz.ob_state >= 1 && sz.ob_n >= 1 && ep.vis < 1 && rt.vis < 1'},
           {'name': 'ob.idle', 'expr': 'battle.live < 1 && sz.ob_state >= 1 && sz.ob_n >= 1 && rt.vis < 1'},
           {'name': 'ob.morelive', 'expr': 'ob.has_more && battle.live && @flag:ob.mine < 1 && rt.vis < 1'},
           {'name': 'ep.bust', 'expr': 'ep.vis && sz.op_ok >= 1'},
           {'name': 'ep.live', 'expr': 'ep.vis && battle.live'}]
    for k in range(len(DET_SLOTS)):  # v0.39.3: record block at the detail picture's slot
        out += [{'name': f'rt.ds{k}', 'expr': f'rt.dshow && rt.dslot == {k}'},
                {'name': f'rt.dbat{k}', 'expr': f'rt.dbat && rt.dslot == {k}'},
                {'name': f'rt.dalt{k}', 'expr': f'rt.dalt && rt.dslot == {k}'},
                {'name': f'rt.db0on{k}', 'expr': f'rt.db0on && rt.dslot == {k}'},
                {'name': f'rt.db1on{k}', 'expr': f'rt.db1on && rt.dslot == {k}'}]
    for k in ('c', 'a'):
        out += [{'name': f'ep.timed_{k}', 'expr': f'ep.vis && sz.ep_tl_{k} > 0 && sz.ep_left_{k} >= 0'},
                {'name': f'ep.tleft_{k}', 'expr': f'clamp(sz.ep_left_{k}, 0, 600)'},
                {'name': f'ep.tlim_{k}', 'expr': f'clamp(sz.ep_tl_{k}, 1, 600)'},
                {'name': f'ep.tfrac_{k}', 'expr': f'ep.timed_{k} ? round(clamp(sz.ep_left_{k} / sz.ep_tl_{k}, 0, 1) * 10000) : 0'},
                {'name': f'ep.tblue_{k}', 'expr': f'ep.timed_{k} && sz.ep_left_{k} * 10 > sz.ep_tl_{k} * 3'},
                {'name': f'ep.torange_{k}', 'expr': f'ep.timed_{k} && sz.ep_left_{k} * 10 <= sz.ep_tl_{k} * 3'},
                {'name': f'ep.tlive_{k}', 'expr': f'ep.timed_{k} && sz.ep_left_{k} > 0'},
                {'name': f'ep.tup_{k}', 'expr': f'ep.timed_{k} && sz.ep_left_{k} <= 0'}]
    out += [{'name': 'ob.rows', 'expr': f'sz.ob_state >= 1 ? clamp(sz.ob_n, 0, {ROWS}) : 0'},
            {'name': 'ob.scroll', 'expr': 'ob.rows >= 1 && ep.vis < 1 && rt.vis < 1'},
            {'name': 'ob.wait', 'expr': 'battle.live >= 1 && sz.ob_state < 1 && ep.vis < 1 && rt.vis < 1'}]
    for i in range(RT_ROWS):
        out += [{'name': f'rt{i}.on', 'expr': f'rt.vis && sz.rt_n > {i}'},
                {'name': f'rt{i}.spine', 'expr': f'rt{i}.on && sz.rt_k{i} >= 1'},
                {'name': f'rt{i}.node', 'expr': f'rt{i}.on && sz.rt_k{i} >= 1 && sz.rt_k{i} <= 3'},
                {'name': f'rt{i}.here', 'expr': f'rt{i}.on && sz.rt_h{i} >= 1'},
                {'name': f'rt{i}.hold', 'expr': f'rt{i}.on && rt.nodet && sz.rt_k{i} >= 1'}]
    for i in range(ROWS):
        out += [{'name': f'ob{i}.open', 'expr': f'sz.o{i}_on >= 1 && sz.o{i}_st == 0'},
                {'name': f'ob{i}.fin', 'expr': f'sz.o{i}_on >= 1 && sz.o{i}_st >= 1'}]
    return out
