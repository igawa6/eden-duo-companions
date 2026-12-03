#!/usr/bin/env python3
# SPDX-FileCopyrightText: Copyright 2026 blocker-3
# SPDX-License-Identifier: GPL-3.0-or-later
"""test_manifest.py - checks of the FINAL FANTASY VI (Pixel Remaster) package that need no game.

  * the committed manifest.json is what tools/ff6/gen_manifest.py makes
  * one build everywhere: the manifest's module.build_ids, the module's whole 32-byte ID and the README
  * the waiting page: the game's gallery picture from the module with ff6.art, else the 1.0.0 card, which says
    "Needs update v458752" and the host's module_error_message with module_error; ff6.ready routes to that page
  * no game art in the package: the font atlas is its only picture
  * the font: ff6_font.mfnt's header and every glyph record inside ff6_font.png

    python3 tools/ff6/test_manifest.py
"""
import json
import os
import re
import struct
import subprocess
import sys
import tempfile

HERE = os.path.dirname(os.path.abspath(__file__))
REPO = os.path.dirname(os.path.dirname(HERE))
PKG = os.path.join(REPO, 'packages', 'FinalFantasyVI', 'dualscreen')
MODULE = os.path.join(REPO, 'native', 'modules', '0100AA001415E000.cpp')
BUILD16 = 'E77331AA7883B588'
BUILD = 'E77331AA7883B5886F853491D38D61EF' + '0' * 32


def read(path, mode='r'):
    with open(path, mode, **({} if 'b' in mode else {'encoding': 'utf-8'})) as f:
        return f.read()


def test_manifest_is_generated():
    with tempfile.TemporaryDirectory() as tmp:
        subprocess.run([sys.executable, os.path.join(HERE, 'gen_manifest.py'), tmp], check=True,
                       stdout=subprocess.DEVNULL)
        fresh = read(os.path.join(tmp, 'manifest.json'), 'rb').replace(b'\r\n', b'\n')
    committed = read(os.path.join(PKG, 'manifest.json'), 'rb').replace(b'\r\n', b'\n')
    assert fresh == committed, 'manifest.json is out of date: run python3 tools/ff6/gen_manifest.py'


def test_one_build(m):
    assert m['module']['build_ids'] == [BUILD16], m['module']['build_ids']
    src = read(MODULE)
    hexes = re.findall(r'kBuildHex\[\] = "([0-9A-F]{64})"', src)
    assert hexes == [BUILD], hexes
    body = re.search(r'kBuildId\[32\] = \{([^}]*)\}', src).group(1)
    raw = bytes(int(b, 16) for b in re.findall(r'0x([0-9A-F]{2})', body)).ljust(32, b'\0')
    assert raw.hex().upper() == BUILD, raw.hex()
    readme = read(os.path.join(REPO, 'packages', 'FinalFantasyVI', 'README.md'))
    assert BUILD[:32] in readme and 'v458752' in readme


def test_waiting_page(m):
    page = next(p for p in m['pages'] if p['id'] == 'waiting')
    ws = page['widgets']
    def labels(text):
        return [w for w in ws if w['type'] == 'label' and (w.get('text') or w.get('bind_text')) == text]
    # With ff6.art the game's gallery picture, from the module (the package ships no picture of it), and a strip of text.
    art = [w for w in ws if w['type'] == 'image']
    assert len(art) == 1 and art[0]['src'] == 'module:ff6art:1' and art[0]['need_bind'] == 'ff6.art', art
    strip, card = labels('Waiting for a game to be loaded')
    assert strip['need_bind'] == 'ff6.art' and strip['rect'][1] > art[0]['rect'][1] + art[0]['rect'][3], strip
    # Without it the 1.0.0 card, which says "Needs update v458752" and the host's reason when module_error is set.
    assert card['need_bind'] == '!ff6.art' and card['hide_bind'] == 'module_error' and card['hide_eq'] == 1, card
    assert [w['need_bind'] for w in labels('FINAL FANTASY VI')] == ['ff6.art', '!ff6.art']
    assert labels('Needs update v458752')[0].get('need_bind') == 'module_error'
    assert labels('module_error_message')[0].get('need_bind') == 'module_error'
    ready = [b for b in m['page_binds'] if b.get('point') == 'ff6.ready' and 'when_not_equal' in b]
    assert ready and ready[0]['when_not_equal']['page'] == 'waiting', ready


def test_no_game_art():
    pictures = []
    for root, _dirs, files in os.walk(PKG):
        pictures += [f for f in files if f.lower().endswith(('.png', '.bntx', '.dds', '.jpg', '.bundle', '.ress'))]
    assert pictures == ['ff6_font.png'], pictures


def test_font():
    mfnt = read(os.path.join(PKG, 'ff6_font.mfnt'), 'rb')
    png = read(os.path.join(PKG, 'ff6_font.png'), 'rb')
    assert mfnt[:4] == b'MFNT' and png[:8] == b'\x89PNG\r\n\x1a\n' and png[12:16] == b'IHDR'
    w, h = struct.unpack('>II', png[16:24])
    line_height, count = struct.unpack_from('<II', mfnt, 0x1C)
    first, = struct.unpack_from('<I', mfnt, 0x28)
    assert line_height == 25 and count == 1 + 0xFF - 0x20 + 1 and first == 0x60, (line_height, count, first)
    assert len(mfnt) == first + 14 * count
    for i in range(count):
        x, y, gw, gh, _bx, _by, adv = struct.unpack_from('<HHHHhhH', mfnt, first + 14 * i)
        assert x + gw <= w and y + gh <= h and adv > 0, (i, x, y, gw, gh, adv)


def main():
    m = json.loads(read(os.path.join(PKG, 'manifest.json')))
    test_manifest_is_generated()
    test_one_build(m)
    test_waiting_page(m)
    test_no_game_art()
    test_font()
    print('ff6 package: ok')


if __name__ == '__main__':
    main()
