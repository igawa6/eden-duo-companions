#!/usr/bin/env python3
"""Reference renderer: redraw recorded pictures from recipes/raw.json.gz with real Pillow and compare them with the
pictures gen.py wrote (pkg/dualscreen/art). This is the behaviour the module's C++ renderer has to match.

python3 replay.py [--out DIR] [--only PREFIX] [--fonts DIR] [--tex DIR]"""
import argparse
import gzip
import json
import sys
from collections import OrderedDict
from pathlib import Path

from PIL import Image, ImageDraw, ImageFont, ImageFilter, ImageChops

HERE = Path(__file__).resolve().parent


def tup(v):
    return tuple(tup(x) for x in v) if isinstance(v, list) else v


class Replay:
    def __init__(self, recipe, fonts_dir, tex_dir, cache_mb=900):
        self.r = recipe
        self.nodes = recipe['nodes']
        self.fonts_dir, self.tex_dir = Path(fonts_dir), Path(tex_dir)
        uses = [0] * len(self.nodes)
        for n in self.nodes:
            for i in n['i']:
                uses[i] += 1
        for root in recipe['pics'].values():
            uses[root] += 1
        self.shared = {k for k, u in enumerate(uses) if u > 1}
        self.cache = OrderedDict()
        self.cache_bytes, self.cache_cap = 0, cache_mb << 20
        self._fonts = {}

    def font(self, fid, size):
        k = (fid, size)
        if k not in self._fonts:
            self._fonts[k] = ImageFont.truetype(str(self.fonts_dir / self.r['fonts'][fid]), size)
        return self._fonts[k]

    def get(self, k, local):
        if k in local:
            return local[k]
        if k in self.cache:
            self.cache.move_to_end(k)
            return self.cache[k]
        # evaluate inputs first (iteratively, to keep the stack shallow on long chains)
        todo, order = [k], []
        while todo:
            x = todo.pop()
            if x in local or x in self.cache or x in order:
                continue
            order.append(x)
            todo.extend(i for i in self.nodes[x]['i'] if i not in local and i not in self.cache)
        order = sorted(order)
        left = {}
        for x in order:
            for i in self.nodes[x]['i']:
                left[i] = left.get(i, 0) + 1
        for x in order:
            im = self.eval(x, [self.lookup(i, local) for i in self.nodes[x]['i']])
            local[x] = im
            for i in self.nodes[x]['i']:  # free intermediates nothing else here still needs
                left[i] -= 1
                if left[i] == 0 and i != k and i in local:
                    del local[i]
            if x in self.shared:
                b = im.width * im.height * len(im.getbands())
                self.cache[x] = im
                self.cache_bytes += b
                while self.cache_bytes > self.cache_cap and self.cache:
                    _, old = self.cache.popitem(last=False)
                    self.cache_bytes -= old.width * old.height * len(old.getbands())
        return local[k]

    def lookup(self, i, local):
        if i in local:
            return local[i]
        if i in self.cache:
            return self.cache[i]
        return self.get(i, local)  # evicted meanwhile: rebuild

    def eval(self, k, ins):
        n = self.nodes[k]
        op = n['op']
        src = ins[0].copy() if ins else None
        if op == 'new':
            return Image.new(n['mode'], tup(n['size']), tup(n['col']))
        if op == 'tex':
            return Image.open(self.tex_dir / f"{n['name']}.png").convert(n['mode']) if n['mode'] != 'P' else \
                Image.open(self.tex_dir / f"{n['name']}.png")
        if op == 'crop':
            return src.crop(tup(n['box']))
        if op == 'resize':
            return src.resize(tup(n['size']), n['rs'], box=tup(n['box']) if n.get('box') else None, reducing_gap=n.get('rg'))
        if op == 'transform':
            return src.transform(tup(n['size']), n['m'], tup(n['data']), n['rs'], fillcolor=tup(n['fc']))
        if op == 'transpose':
            return src.transpose(n['m'])
        if op == 'rotate':
            return src.rotate(n['a'], n['rs'], n['ex'], tup(n['c']), tup(n['t']), tup(n['fc']))
        if op == 'blur':
            return src.filter(ImageFilter.GaussianBlur(n['r']))
        if op == 'convert':
            return src.convert(n['mode'])
        if op == 'quantize':
            return src.quantize(n['n'], n['m'])
        if op == 'band':
            return src.split()[n['b']]
        if op == 'point':
            return src.point(n['lut'], n['mode'])
        if op == 'acomp':
            src.alpha_composite(ins[1], tup(n['d']), tup(n['s']))
            return src
        if op == 'acomp2':
            return Image.alpha_composite(ins[0], ins[1])
        if op == 'paste':
            j = 1
            im = ins[j] if n['hasim'] else tup(n['col'])
            j += 1 if n['hasim'] else 0
            mask = ins[j] if n['hasmask'] else None
            src.paste(im, tup(n['box']) if n['box'] is not None else None, mask)
            return src
        if op == 'putalpha':
            src.putalpha(ins[1] if len(ins) > 1 else n['v'])
            return src
        if op == 'thumbnail':
            src.thumbnail(tup(n['size']), n['rs'], n['rg'])
            return src
        if op == 'merge':
            return Image.merge(n['mode'], ins)
        if op == 'composite':
            return Image.composite(ins[0], ins[1], ins[2])
        if op == 'multiply':
            return ImageChops.multiply(ins[0], ins[1])
        if op == 'draw':
            d = ImageDraw.Draw(src)
            f = n['f']
            xy = tup(n['xy'])
            fill = tup(n.get('fill'))
            if f == 'rect':
                d.rectangle(xy, fill, tup(n['ol']), n['w'])
            elif f == 'rrect':
                d.rounded_rectangle(xy, n['r'], fill, tup(n['ol']), n['w'], corners=tup(n['c']))
            elif f == 'poly':
                d.polygon(xy, fill, tup(n['ol']), n['w'])
            elif f == 'ellipse':
                d.ellipse(xy, fill, tup(n['ol']), n['w'])
            elif f == 'line':
                d.line(xy, fill, n['w'], n['j'])
            elif f == 'arc':
                d.arc(xy, n['a0'], n['a1'], fill, n['w'])
            elif f == 'pt':
                d.point(xy, fill)
            elif f == 'text':
                d.text(xy, n['s'], fill, self.font(n['font'], n['size']), n['a'], stroke_width=n['sw'],
                       stroke_fill=tup(n['sf']))
            else:
                raise ValueError(f)
            return src
        raise ValueError(op)

    def picture(self, name):
        return self.get(self.r['pics'][name], {})


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('--recipe', default=str(HERE / 'recipes' / 'raw.json.gz'))
    ap.add_argument('--art', default=str(HERE / 'pkg' / 'dualscreen' / 'art'))
    ap.add_argument('--fonts', default=str(HERE / 'gameart' / 'fonts'))
    ap.add_argument('--tex', default=str(HERE / 'gameart' / 'tex'))
    ap.add_argument('--only', default='')
    ap.add_argument('--out', default='')
    a = ap.parse_args()
    with gzip.open(a.recipe, 'rt', encoding='utf-8') as f:
        recipe = json.load(f)
    rp = Replay(recipe, a.fonts, a.tex)
    bad, n = [], 0
    for name in sorted(recipe['pics']):
        if not name.startswith(a.only):
            continue
        im = rp.picture(name)
        n += 1
        ref = Image.open(Path(a.art) / name)
        x, y = im.convert('RGBA'), ref.convert('RGBA')
        if x.size != y.size:
            bad.append((name, 'size', x.size, y.size)); continue
        diff = ImageChops.difference(x, y).getbbox()
        if diff:
            hist = ImageChops.difference(x, y).convert('L').getextrema()
            bad.append((name, 'pixels', diff, hist))
        if a.out:
            p = Path(a.out) / name
            p.parent.mkdir(parents=True, exist_ok=True)
            im.save(p)
    print(f'{n} pictures replayed, {len(bad)} differ')
    for b in bad[:40]:
        print(' ', *b)


if __name__ == '__main__':
    main()
