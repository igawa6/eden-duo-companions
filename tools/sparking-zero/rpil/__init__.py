"""rpil: a recording stand-in for the parts of Pillow the companion's art code uses.

Every operation runs on a real Pillow image (so sizes, bounding boxes and text metrics are exact) and is also
recorded as an immutable node in a global graph. A saved picture is a root node; tools/recipes.py serializes the
graph so the module can redraw each picture on the device from the player's own game files.

Install before the art modules import PIL:  import rpil; rpil.install()
"""
import sys
import types

from PIL import Image as _PImage, ImageDraw as _PDraw, ImageFont as _PFont, ImageFilter as _PFilter, ImageChops as _PChops

# ---------------------------------------------------------------- graph
NODES = []          # node id -> dict(op=..., in=[ids], **args)
SAVED = {}          # saved path -> node id
TEX_DIR = None      # textures opened from here become 'tex' nodes
FONT_IDS = {}       # font file path -> short id


def _node(op, inputs=(), **args):
    NODES.append(dict(op=op, i=list(inputs), **args))
    return len(NODES) - 1


def _j(v):
    """JSON-friendly copy of an argument."""
    if isinstance(v, RImage):
        raise TypeError('image passed as a plain argument')
    if isinstance(v, (list, tuple)):
        return [_j(x) for x in v]
    if isinstance(v, float):
        return round(v, 4)
    if hasattr(v, 'value') and not isinstance(v, (int, str)):  # enums
        return int(v.value)
    return v


# ---------------------------------------------------------------- images
class RImage:
    """A real Pillow image plus the node that produces it."""

    def __init__(self, real, node):
        self._im = real
        self._n = node

    # --- queries (real values)
    @property
    def size(self): return self._im.size
    @property
    def width(self): return self._im.width
    @property
    def height(self): return self._im.height
    @property
    def mode(self): return self._im.mode
    @property
    def info(self): return self._im.info
    def getbbox(self, *a, **k): return self._im.getbbox(*a, **k)
    def getpixel(self, xy): return self._im.getpixel(xy)
    def getextrema(self): return self._im.getextrema()
    def getcolors(self, *a): return self._im.getcolors(*a)
    def histogram(self, *a): return self._im.histogram(*a)

    # --- new images
    def copy(self): return RImage(self._im.copy(), self._n)
    def crop(self, box=None):
        box = tuple(int(round(v)) for v in box) if box else (0, 0) + self.size
        return RImage(self._im.crop(box), _node('crop', [self._n], box=_j(box)))
    def resize(self, size, resample=None, box=None, reducing_gap=None):
        size = tuple(int(v) for v in size)
        if resample is None:
            resample = _PImage.Resampling.BICUBIC
        real = self._im.resize(size, resample, box=box, reducing_gap=reducing_gap)
        return RImage(real, _node('resize', [self._n], size=_j(size), rs=_j(resample), box=_j(box) if box else None,
                                  rg=reducing_gap))
    def transform(self, size, method, data=None, resample=0, fill=1, fillcolor=None):
        real = self._im.transform(size, method, data, resample, fill, fillcolor)
        return RImage(real, _node('transform', [self._n], size=_j(size), m=_j(method), data=_j(data), rs=_j(resample),
                                  fc=_j(fillcolor)))
    def transpose(self, method):
        return RImage(self._im.transpose(method), _node('transpose', [self._n], m=_j(method)))
    def rotate(self, angle, resample=0, expand=0, center=None, translate=None, fillcolor=None):
        real = self._im.rotate(angle, resample, expand, center, translate, fillcolor)
        return RImage(real, _node('rotate', [self._n], a=_j(angle), rs=_j(resample), ex=int(bool(expand)),
                                  c=_j(center), t=_j(translate), fc=_j(fillcolor)))
    def filter(self, f):
        if not isinstance(f, _PFilter.GaussianBlur):
            raise NotImplementedError(f'filter {type(f).__name__}')
        return RImage(self._im.filter(f), _node('blur', [self._n], r=_j(f.radius)))
    def convert(self, mode=None, *a, **k):
        return RImage(self._im.convert(mode, *a, **k), _node('convert', [self._n], mode=mode))
    def quantize(self, colors=256, method=None, *a, **k):
        real = self._im.quantize(colors, method, *a, **k)
        return RImage(real, _node('quantize', [self._n], n=colors, m=_j(method) if method is not None else None))
    def split(self):
        return tuple(RImage(b, _node('band', [self._n], b=k)) for k, b in enumerate(self._im.split()))
    def getchannel(self, ch):
        k = ch if isinstance(ch, int) else self._im.getbands().index(ch)
        return RImage(self._im.getchannel(k), _node('band', [self._n], b=k))
    def point(self, lut, mode=None):
        if callable(lut):
            bands = len(self._im.getbands())
            lut = [lut(i) for i in range(256)] * bands
        lut = [int(round(v)) for v in lut]
        return RImage(self._im.point(lut, mode), _node('point', [self._n], lut=lut, mode=mode))

    # --- in-place changes (a new node each time)
    def alpha_composite(self, im, dest=(0, 0), source=(0, 0)):
        self._im.alpha_composite(im._im, tuple(dest), tuple(source))
        self._n = _node('acomp', [self._n, im._n], d=_j(tuple(dest)), s=_j(tuple(source)))
    def paste(self, im, box=None, mask=None):
        rim = im._im if isinstance(im, RImage) else im
        rmask = mask._im if isinstance(mask, RImage) else mask
        self._im.paste(rim, box, rmask)
        ins = [self._n] + ([im._n] if isinstance(im, RImage) else []) + ([mask._n] if isinstance(mask, RImage) else [])
        self._n = _node('paste', ins, box=_j(box) if box is not None else None,
                        col=None if isinstance(im, RImage) else _j(im), hasim=isinstance(im, RImage),
                        hasmask=isinstance(mask, RImage))
    def putalpha(self, alpha):
        if isinstance(alpha, RImage):
            self._im.putalpha(alpha._im)
            self._n = _node('putalpha', [self._n, alpha._n])
        else:
            self._im.putalpha(alpha)
            self._n = _node('putalpha', [self._n], v=_j(alpha))
    def thumbnail(self, size, resample=None, reducing_gap=2.0):
        before = self._n
        if resample is None:
            resample = _PImage.Resampling.BICUBIC
        self._im.thumbnail(size, resample, reducing_gap)
        self._n = _node('thumbnail', [before], size=_j(tuple(size)), rs=_j(resample), rg=reducing_gap,
                        out=_j(self._im.size))

    # --- output
    def save(self, fp, format=None, **params):
        self._im.save(fp, format, **params)
        SAVED[str(fp)] = self._n

    def __repr__(self):
        return f'<RImage {self.mode} {self.size} node {self._n}>'


def _new(mode, size, color=0):
    size = tuple(int(v) for v in size)
    return RImage(_PImage.new(mode, size, color), _node('new', mode=mode, size=_j(size), col=_j(color)))


def _open(fp, *a, **k):
    from pathlib import Path
    p = Path(fp)
    if TEX_DIR is None or Path(TEX_DIR).resolve() not in p.resolve().parents:
        raise RuntimeError(f'rpil: only game textures may be opened, not {fp}')
    real = _PImage.open(fp)
    real.load()
    return RImage(real, _node('tex', name=p.stem, mode=real.mode))


def _alpha_composite(a, b):
    return RImage(_PImage.alpha_composite(a._im, b._im), _node('acomp2', [a._n, b._n]))


def _merge(mode, bands):
    return RImage(_PImage.merge(mode, [b._im for b in bands]), _node('merge', [b._n for b in bands], mode=mode))


def _composite(a, b, mask):
    return RImage(_PImage.composite(a._im, b._im, mask._im), _node('composite', [a._n, b._n, mask._n]))


# ---------------------------------------------------------------- fonts
class RFont:
    def __init__(self, path, size):
        self.real = _PFont.truetype(path, size)
        self.path = str(path)
        self.size = size
        self.fid = FONT_IDS.setdefault(self.path, f'f{len(FONT_IDS)}')
    def __getattr__(self, name):  # getlength, getbbox, getmetrics, getmask ...
        return getattr(self.real, name)


def _truetype(font=None, size=10, *a, **k):
    return RFont(font, size)


# ---------------------------------------------------------------- drawing
class RDraw:
    def __init__(self, im, mode=None):
        self.im = im
        self.d = _PDraw.Draw(im._im, mode)

    def _rec(self, op, **args):
        self.im._n = _node('draw', [self.im._n], f=op, **{k: _j(v) for k, v in args.items()})

    def rectangle(self, xy, fill=None, outline=None, width=1):
        self.d.rectangle(xy, fill, outline, width); self._rec('rect', xy=xy, fill=fill, ol=outline, w=width)
    def rounded_rectangle(self, xy, radius=0, fill=None, outline=None, width=1, corners=None):
        self.d.rounded_rectangle(xy, radius, fill, outline, width, corners=corners)
        self._rec('rrect', xy=xy, r=radius, fill=fill, ol=outline, w=width, c=corners)
    def polygon(self, xy, fill=None, outline=None, width=1):
        self.d.polygon(xy, fill, outline, width); self._rec('poly', xy=xy, fill=fill, ol=outline, w=width)
    def ellipse(self, xy, fill=None, outline=None, width=1):
        self.d.ellipse(xy, fill, outline, width); self._rec('ellipse', xy=xy, fill=fill, ol=outline, w=width)
    def line(self, xy, fill=None, width=0, joint=None):
        self.d.line(xy, fill, width, joint); self._rec('line', xy=xy, fill=fill, w=width, j=joint)
    def arc(self, xy, start, end, fill=None, width=1):
        self.d.arc(xy, start, end, fill, width); self._rec('arc', xy=xy, a0=start, a1=end, fill=fill, w=width)
    def point(self, xy, fill=None):
        self.d.point(xy, fill); self._rec('pt', xy=xy, fill=fill)

    def text(self, xy, text, fill=None, font=None, anchor=None, spacing=4, align='left', direction=None,
             features=None, language=None, stroke_width=0, stroke_fill=None, embedded_color=False, **k):
        if not isinstance(font, RFont):
            raise RuntimeError('rpil: text needs a truetype font')
        self.d.text(xy, text, fill, font.real, anchor, spacing, align, direction, features, language, stroke_width,
                    stroke_fill, embedded_color, **k)
        self._rec('text', xy=xy, s=text, fill=fill, font=font.fid, size=font.size, a=anchor, sw=stroke_width,
                  sf=stroke_fill)
    # queries
    def textbbox(self, xy, text, font=None, *a, **k):
        return self.d.textbbox(xy, text, font.real if isinstance(font, RFont) else font, *a, **k)
    def textlength(self, text, font=None, *a, **k):
        return self.d.textlength(text, font.real if isinstance(font, RFont) else font, *a, **k)


# ---------------------------------------------------------------- install
def install(tex_dir):
    global TEX_DIR
    TEX_DIR = tex_dir
    _PImage.init()  # load the real file-format plugins before 'PIL' is replaced
    pkg = types.ModuleType('PIL'); pkg.__path__ = []
    Img = types.ModuleType('PIL.Image')
    for name in dir(_PImage):
        if name.isupper() or name in ('Resampling', 'Transform', 'Transpose', 'Quantize', 'Dither', 'Palette'):
            setattr(Img, name, getattr(_PImage, name))
    Img.Image = RImage
    Img.new = _new
    Img.open = _open
    Img.alpha_composite = _alpha_composite
    Img.merge = _merge
    Img.composite = _composite
    Drw = types.ModuleType('PIL.ImageDraw'); Drw.Draw = RDraw; Drw.ImageDraw = RDraw
    Fnt = types.ModuleType('PIL.ImageFont'); Fnt.truetype = _truetype; Fnt.FreeTypeFont = RFont
    Flt = types.ModuleType('PIL.ImageFilter'); Flt.GaussianBlur = _PFilter.GaussianBlur
    Chp = types.ModuleType('PIL.ImageChops')
    Chp.multiply = lambda a, b: RImage(_PChops.multiply(a._im, b._im), _node('multiply', [a._n, b._n]))
    Enh = types.ModuleType('PIL.ImageEnhance')  # imported by hud.lit_icon but unused; fail loudly if used
    def _no(name):
        raise NotImplementedError(f'rpil: ImageEnhance.{name}')
    Enh.__getattr__ = _no
    sys.modules['PIL.ImageEnhance'] = Enh
    pkg.ImageEnhance = Enh
    # anything not replaced falls through to the real module (Pillow itself imports these names lazily)
    for m, real in ((Img, _PImage), (Drw, _PDraw), (Fnt, _PFont), (Flt, _PFilter), (Chp, _PChops)):
        m.__getattr__ = (lambda r: (lambda name: getattr(r, name)))(real)
    for m in (Img, Drw, Fnt, Flt, Chp):
        setattr(pkg, m.__name__.split('.')[1], m)
        sys.modules[m.__name__] = m
    sys.modules['PIL'] = pkg
