"""Game-styled drawing helpers for the companion (v0.23 design language, docs/DESIGN_LANGUAGE.md).
Same code as tools/mockups/szmock.py so pages match the mockups pixel for pixel; textures and fonts come
from companion/gameart (copied from the user's own game files by tools/ioextract; private build only)."""
import os
from pathlib import Path
from functools import lru_cache
from PIL import Image, ImageDraw, ImageFont, ImageFilter, ImageChops

GA = Path(__file__).resolve().parent / 'gameart'
W, H = 1240, 1080
FB = str(GA / 'fonts/NeueFrutigerWorld-Black.otf')
FD = str(GA / 'fonts/NeueFrutigerWorld-Bold.otf')


@lru_cache(maxsize=64)
def _tex(name):
    return Image.open(GA / 'tex' / f'{name}.png').convert('RGBA')


def A(name):
    """A game texture copied into companion/gameart/tex."""
    return _tex(name).copy()


# Palette sampled from the game (menus, dialogs, Zen-Oh's Orders, Whis's Stamp Book, HUD textures).
ORANGE = (249, 160, 23)      # CMN_Button_OnlyBase / selected menu pill #F9A017
ORANGE_HI = (242, 173, 13)   # T_Com_BTNBase_Select #F2AD0D
ORANGE_DEEP = (249, 106, 4)  # Menu_MenuButton_on #F96A04
NAVY = (36, 79, 123)         # unselected main-menu item #244F7B
DIALOG = (36, 35, 37)        # dialog box #242325
CREAM = (255, 224, 156)      # Zen-Oh order card #FFE09C
CARD_HDR = (209, 158, 82)    # card header band #D19E52
TEAL = (85, 182, 167)        # Zen-Oh frame #55B6A7
TEAL_DK = (40, 111, 103)     # Zen-Oh title bar #286F67
TEAL_TXT = (171, 234, 213)   # Zen-Oh title text #ABEAD5
PROG = (247, 146, 23)        # order progress #F79217
CYAN = (117, 227, 255)       # Whis index (open) #75E3FF
YELLOW = (255, 225, 57)      # Whis index (active) #FFE139
GREEN = (84, 241, 65)        # Whis index (done) #54F141
HP_GREEN = (164, 246, 75)
KI = (255, 214, 40)
SPARK = (186, 90, 255)
WHITE = (255, 255, 255)
INK = (16, 18, 30)


@lru_cache(maxsize=128)
def font(size, black=True):
    return ImageFont.truetype(FB if black else FD, size)


def text(im, xy, s, size, fill=WHITE, black=True, stroke=0, stroke_fill=INK, anchor='la', italic=0.0,
         shadow=False, max_w=None):
    """Game-style text: Neue Frutiger, optional outline, drop shadow and italic shear (menu headers)."""
    f = font(size, black)
    while max_w and f.getlength(s) > max_w and size > 10:
        size -= 1
        f = font(size, black)
    pad = stroke + 8 + int(size * italic) + 6
    bb = f.getbbox(s, stroke_width=stroke)
    tw, th = bb[2] - bb[0] + 2 * pad, bb[3] - bb[1] + 2 * pad
    layer = Image.new('RGBA', (tw, th))
    d = ImageDraw.Draw(layer)
    if shadow:
        d.text((pad - bb[0] + 3, pad - bb[1] + 4), s, font=f, fill=(0, 0, 0, 150), stroke_width=stroke,
               stroke_fill=(0, 0, 0, 150))
        layer = layer.filter(ImageFilter.GaussianBlur(2))
        d = ImageDraw.Draw(layer)
    d.text((pad - bb[0], pad - bb[1]), s, font=f, fill=fill, stroke_width=stroke, stroke_fill=stroke_fill)
    if italic:
        layer = layer.transform(layer.size, Image.AFFINE, (1, italic, -italic * th / 2, 0, 1, 0), Image.BICUBIC)
    x, y = xy
    asc = -bb[1]
    if anchor[0] == 'm': x -= tw / 2
    elif anchor[0] == 'r': x -= tw - pad
    else: x -= pad
    if anchor[1] == 'm':  # v0.39.2: centre on the cap height (a 'j' or 'g' used to lift the whole line)
        cb = f.getbbox('H')
        y -= (pad - bb[1]) + (cb[1] + cb[3]) / 2
    elif anchor[1] == 'b': y -= th - pad
    else: y -= pad
    im.alpha_composite(layer, (int(x), int(y)))
    return f.getlength(s)


def fit(img, w, h):
    return img.resize((int(w), int(h)), Image.LANCZOS)


def nine(src, w, h, b):
    """9-slice a texture to w x h keeping b-pixel borders."""
    sw, sh = src.size
    out = Image.new('RGBA', (w, h))
    xs = [(0, b, 0, b), (b, sw - b, b, w - b), (sw - b, sw, w - b, w)]
    ys = [(0, b, 0, b), (b, sh - b, b, h - b), (sh - b, sh, h - b, h)]
    for sx0, sx1, dx0, dx1 in xs:
        for sy0, sy1, dy0, dy1 in ys:
            if dx1 > dx0 and dy1 > dy0 and sx1 > sx0 and sy1 > sy0:
                out.alpha_composite(src.crop((sx0, sy0, sx1, sy1)).resize((dx1 - dx0, dy1 - dy0), Image.LANCZOS), (dx0, dy0))
    return out


def tint(img, rgb, keep_light=True):
    """Colourise a greyscale/neutral texture (the game tints its HUD bars by material)."""
    r, g, b, a = img.split()
    lum = Image.merge('RGB', (r, g, b)).convert('L')
    col = Image.new('RGB', img.size, rgb)
    if keep_light:
        out = ImageChops.multiply(col, Image.merge('RGB', (lum, lum, lum)).point(lambda v: min(255, int(v * 1.6))))
    else:
        out = col
    out = out.convert('RGBA')
    out.putalpha(a)
    return out


def glow(im, box, rgb, radius=14, strength=160):
    x0, y0, x1, y1 = box
    layer = Image.new('RGBA', im.size)
    ImageDraw.Draw(layer).rounded_rectangle(box, radius=10, outline=rgb + (strength,), width=8)
    im.alpha_composite(layer.filter(ImageFilter.GaussianBlur(radius)))


def panel(im, box, fill=(0, 0, 0, 152), outline=(255, 255, 255, 70), r=14, width=2):
    layer = Image.new('RGBA', im.size)
    ImageDraw.Draw(layer).rounded_rectangle(box, radius=r, fill=fill, outline=outline, width=width)
    im.alpha_composite(layer)


def slant_rect(d, x, y, w, h, fill, slant=10, outline=None):
    d.polygon([(x + slant, y), (x + w, y), (x + w - slant, y + h), (x, y + h)], fill=fill, outline=outline)


def vslice(src, w, h, top, bottom):
    """Scale a texture to width w (aspect kept), then stretch only its middle to reach height h."""
    s = w / src.width
    src = fit(src, w, int(src.height * s))
    t, b = int(top * s), int(bottom * s)
    out = Image.new('RGBA', (w, h))
    out.alpha_composite(src.crop((0, 0, w, t)), (0, 0))
    out.alpha_composite(src.crop((0, src.height - b, w, src.height)), (0, h - b))
    out.alpha_composite(src.crop((0, t, w, src.height - b)).resize((w, max(1, h - t - b)), Image.LANCZOS), (0, t))
    return out


@lru_cache(maxsize=1)
def pill_base():
    """CMN_Button_OnlyBase_all has a clean rounded left end only (a stray sliver at x 0..8, the right end cut flat):
    keep x 9..73 and mirror it for the right end, so selected pills are symmetric (polish v0.37)."""
    t = A('CMN_Button_OnlyBase_all').crop((9, 3, 74, 62))  # also drop the 3 px clear rows: same height as the others
    out = Image.new('RGBA', (130, 59))
    out.alpha_composite(t, (0, 0))
    out.alpha_composite(t.transpose(Image.FLIP_LEFT_RIGHT), (65, 0))
    return out


def pill(im, box, selected=False, label=None, size=30):
    """Menu pill: the game's orange CMN_Button base when selected, dark glass with a light rim otherwise."""
    x0, y0, x1, y1 = box
    w, h = x1 - x0, y1 - y0
    if selected:
        glow(im, box, ORANGE, 14, 220)
        # The texture's 30 px caps need a pill at least ~72 px tall: draw smaller pills at that height and scale
        # them down, or the caps overlap and leave a notch at the left end.
        sc = max(1.0, 72 / h)
        base = nine(pill_base(), int(round(w * sc)), int(round(h * sc)), 28)
        im.alpha_composite(base.resize((w, h), Image.LANCZOS) if sc > 1 else base, (x0, y0))
    else:
        layer = Image.new('RGBA', im.size)
        ImageDraw.Draw(layer).rounded_rectangle(box, radius=h // 2, fill=(0, 0, 0, 150),
                                                outline=(255, 255, 255, 150), width=3)
        im.alpha_composite(layer)
    if label:
        text(im, ((x0 + x1) / 2, (y0 + y1) / 2), label, size, (70, 34, 0) if selected else WHITE,
             stroke=0 if selected else 3, anchor='mm', italic=0.18)


# v0.40.3: each tab's "Waiting for game data" panel and where it sits ({page: (image, (x, y))}); save_page builds
# the tab's default picture from it, shown until the game data is in.
WAIT_DATA = {}


def background(kind='battle'):
    """Deep blue like the battle menus / Whis's Stamp Book, with the HUD's halftone dots."""
    im = Image.new('RGBA', (W, H))
    d = ImageDraw.Draw(im)
    for y in range(H):
        t = y / H
        d.line([(0, y), (W, y)], fill=(int(8 + 6 * t), int(18 + 26 * t), int(46 + 40 * t), 255))
    # soft light bloom top-right (Whis book / main menu lighting)
    bloom = Image.new('RGBA', (W, H))
    ImageDraw.Draw(bloom).ellipse([700, -300, 1500, 400], fill=(60, 140, 255, 70))
    im.alpha_composite(bloom.filter(ImageFilter.GaussianBlur(120)))
    # halftone dots
    dots = Image.new('RGBA', (W, H))
    dd = ImageDraw.Draw(dots)
    for y in range(0, H, 14):
        for x in range((y // 14) % 2 * 7, W, 14):
            a = int(18 * (1 - abs(x / W - 0.25)))
            if a > 2:
                dd.ellipse([x, y, x + 3, y + 3], fill=(120, 170, 255, a))
    im.alpha_composite(dots)
    return im


TABS = ['HUD', 'Battle', 'Objectives', 'Stats']


def tabs(im, active):
    """Bottom tabs styled as the main menu's carousel tiles (orange = selected). Touch only: no controller glyphs."""
    y0, y1 = 974, 1046
    w = (W - 72 - 3 * 16) // 4
    panel(im, [12, 952, W - 12, H - 10], fill=(0, 0, 0, 120), outline=(255, 255, 255, 40), r=18)
    for i, t in enumerate(TABS):
        x0 = 36 + i * (w + 16)
        pill(im, [x0, y0, x0 + w, y1], selected=(t == active), label=t, size=34)


def header_bar(im, title, sub=None, icon=None, y=24):
    """Section title like Whis's Stamp Book: big italic title, orange glow underline."""
    x = 40
    if icon is not None:
        im.alpha_composite(fit(icon, 64, 64), (x, y - 4))
        x += 78
    text(im, (x, y + 30), title, 44, WHITE, stroke=3, anchor='lm', italic=0.2, shadow=True)
    line = Image.new('RGBA', (W, 30))
    ImageDraw.Draw(line).rectangle([40, 12, W - 40, 15], fill=ORANGE + (255,))
    line = line.filter(ImageFilter.GaussianBlur(3))
    ImageDraw.Draw(line).rectangle([40, 13, W - 40, 14], fill=(255, 220, 140, 255))
    im.alpha_composite(line, (0, y + 62))
    if sub:
        text(im, (W - 40, y + 34), sub, 24, (200, 214, 240), black=False, anchor='rm')




SPARK_GLOW = (170, 90, 255)
SPARK_EDGE = (150, 235, 255)


def spark_frame(w, h, pad=18, r=18, seed=7, bolts=10):
    """Sparking! Mode treatment: a violet aura around a w x h box with a bright cyan edge and small lightning arcs
    along it (the game's Sparking! aura colours). Returns a (w + 2*pad) x (h + 2*pad) picture; the box sits at pad."""
    import random
    rnd = random.Random(seed)
    im = Image.new('RGBA', (w + 2 * pad, h + 2 * pad))
    box = [pad, pad, pad + w - 1, pad + h - 1]
    aura = Image.new('RGBA', im.size)
    ImageDraw.Draw(aura).rounded_rectangle(box, radius=r, outline=SPARK_GLOW + (255,), width=10)
    im.alpha_composite(aura.filter(ImageFilter.GaussianBlur(6)))
    im.alpha_composite(aura.filter(ImageFilter.GaussianBlur(3)))
    edge = Image.new('RGBA', im.size)
    d = ImageDraw.Draw(edge)
    d.rounded_rectangle(box, radius=r, outline=SPARK_EDGE + (255,), width=3)
    # lightning: short jagged arcs that leave the edge and come back
    per = 2 * (w + h)
    for k in range(bolts):
        t = (k + rnd.random() * 0.6) / bolts * per
        pts = []
        for j in range(6):
            u = t + j * 9
            if u < w: x, y, nx, ny = pad + u, pad, 0, -1
            elif u < w + h: x, y, nx, ny = pad + w, pad + (u - w), 1, 0
            elif u < 2 * w + h: x, y, nx, ny = pad + w - (u - w - h), pad + h, 0, 1
            else: x, y, nx, ny = pad, pad + h - (u - 2 * w - h), -1, 0
            off = rnd.uniform(2, 10) if 0 < j < 5 else 0
            pts.append((x - nx * off, y - ny * off))  # v0.37: arcs bend inward, never past the panel edge
        d.line(pts, fill=(235, 250, 255, 255), width=2)
    im.alpha_composite(edge.filter(ImageFilter.GaussianBlur(1.2)))
    im.alpha_composite(edge)
    return im


def spark_banner(w, h, label='SPARKING!', size=None):
    """A glowing 'SPARKING!' plate: violet glass, cyan rim, big italic white text with a violet glow."""
    im = Image.new('RGBA', (w, h))
    layer = Image.new('RGBA', (w, h))
    ImageDraw.Draw(layer).polygon([(18, 4), (w - 4, 4), (w - 18, h - 4), (4, h - 4)], fill=(60, 20, 110, 225),
                                  outline=SPARK_EDGE + (255,))
    im.alpha_composite(layer)
    glowt = Image.new('RGBA', (w, h))
    size = size or int(h * 0.62)
    text(glowt, (w / 2, h / 2), label, size, SPARK_GLOW, stroke=6, stroke_fill=SPARK_GLOW, anchor='mm', italic=0.2)
    im.alpha_composite(glowt.filter(ImageFilter.GaussianBlur(5)))
    text(im, (w / 2, h / 2), label, size, WHITE, stroke=3, stroke_fill=(70, 20, 130), anchor='mm', italic=0.2)
    return im
