"""Populate the local glyph baker's three SIL Open Font License inputs."""
import argparse
import hashlib
from pathlib import Path
import urllib.request

FONT_DIR = Path(__file__).resolve().parents[2] / 'build/spira/fonts'
REVISION = 'ba5b6e57f9ba58c967fbe54dafb5eaa12fcc77c9'
SOURCE = 'https://raw.githubusercontent.com/google/fonts/' + REVISION + '/ofl/'
FONTS = {
    'barlowsemicondensed/BarlowSemiCondensed-Medium.ttf':
        '4998b693a190b76f2b11315844345a8546c1e2e6a320905507a9eed04edf8b48',
    'barlowsemicondensed/BarlowSemiCondensed-SemiBold.ttf':
        'bd299f4bc5b44d30be8d42e9bad3a5df7d66af1cd55d0ed72a8b8916360a1424',
    'spectral/Spectral-MediumItalic.ttf':
        '82388c41e76d6417ce9947418fa2cda1ed99f24d4ff295b2f05572178127663f',
}

def verify(data, path, digest):
    if hashlib.sha256(data).hexdigest() != digest:
        raise ValueError(f'Unexpected font data for {path}')

def prepare(folder, allow_network=False):
    for name, digest in FONTS.items():
        path = folder / name
        if path.exists():
            verify(path.read_bytes(), name, digest)
            continue
        if not allow_network:
            raise FileNotFoundError('Run python3 tools/spira/fetch_fonts.py to install the typefaces')
        with urllib.request.urlopen(SOURCE + name, timeout=30) as response:
            data = response.read(1024 * 1024)
        verify(data, name, digest)
        path.parent.mkdir(parents=True, exist_ok=True)
        with path.open('xb') as file:
            file.write(data)
        print('Installed', name)

if __name__ == '__main__':
    cli = argparse.ArgumentParser(description=__doc__)
    cli.add_argument('--destination', type=Path, default=FONT_DIR)
    prepare(cli.parse_args().destination, allow_network=True)
