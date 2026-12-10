"""Render packaged pages from their image widgets, on Windows or Linux."""
import argparse
import json
from pathlib import Path
from PIL import Image

ROOT = Path(__file__).resolve().parent


def render(page, flashes=()):
    package = ROOT / 'pkg' / 'dualscreen'
    manifest = json.loads((package / 'manifest.json').read_text(encoding='utf-8'))
    selected = next(p for p in manifest['pages'] if p['id'] == page)
    result = Image.new('RGBA', (manifest['canvas_w'], manifest['canvas_h']), '#08152b')
    for widget in selected['widgets']:
        if widget['type'] != 'image':
            continue
        gate = widget.get('need_bind', '')
        if gate and gate.removeprefix('@flag:').split('.')[0] not in flashes:
            continue
        if not widget['src'].startswith('file:'):
            continue
        source = Image.open(package / widget['src'][5:]).convert('RGBA')
        x, y, width, height = widget['rect']
        result.alpha_composite(source.resize((width, height), Image.Resampling.LANCZOS), (x, y))
    return result.convert('RGB')


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('page', nargs='?', default='all')
    parser.add_argument('flashes', nargs='*')
    parser.add_argument('--output', type=Path, default=ROOT / 'previews')
    args = parser.parse_args()
    manifest = json.loads((ROOT / 'pkg/dualscreen/manifest.json').read_text(encoding='utf-8'))
    pages = [p['id'] for p in manifest['pages']] if args.page == 'all' else [args.page]
    args.output.mkdir(parents=True, exist_ok=True)
    for page in pages:
        target = args.output / (page + ('-sent' if args.flashes else '') + '.png')
        render(page, set(args.flashes)).save(target)
        print(target)
