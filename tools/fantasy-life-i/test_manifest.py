#!/usr/bin/env python3
# SPDX-FileCopyrightText: Copyright 2026 blocker-3
# SPDX-License-Identifier: GPL-3.0-or-later
"""test_manifest.py - checks of the FANTASY LIFE i package that need no game.

  * the committed manifest.json is what tools/fantasy-life-i/gen_manifest.py makes
  * one supported build, game 2.2.0 (6E4502B822CB1204): the manifest's module.build_ids, the module's whole 32-byte ID
    and the README; the old 1.5.0 build (74BCAC96835DB9AE) is nowhere
  * one version: gen_manifest.py's VERSION, the module's "companion module X ready" log line, the README's title and
    the manifest's text
  * the waiting page: "Needs game 2.2.0" and the host's module_error_message, both shown only with module_error, and
    the status lines hidden with it; fli.ready routes to that page

    python3 tools/fantasy-life-i/test_manifest.py
"""
import json
import os
import re
import subprocess
import sys
import tempfile

HERE = os.path.dirname(os.path.abspath(__file__))
REPO = os.path.dirname(os.path.dirname(HERE))
PKG = os.path.join(REPO, 'packages', 'FantasyLifeI')
MANIFEST = os.path.join(PKG, 'dualscreen', 'manifest.json')
README = os.path.join(PKG, 'README.md')
GEN = os.path.join(HERE, 'gen_manifest.py')
MODULES = os.path.join(REPO, 'native', 'modules')
MODULE = os.path.join(MODULES, '0100755017EE0000.cpp')
GAME = os.path.join(MODULES, 'fli_game.cpp')
BUILD16 = '6E4502B822CB1204'
BUILD = '6E4502B822CB120486285CE14F16E490' + '0' * 32
OLD_BUILD16 = '74BCAC96835DB9AE'


def read(path, mode='r'):
    with open(path, mode, **({} if 'b' in mode else {'encoding': 'utf-8'})) as f:
        return f.read()


def test_manifest_is_generated():
    with tempfile.TemporaryDirectory() as tmp:
        subprocess.run([sys.executable, GEN, tmp], check=True, stdout=subprocess.DEVNULL)
        fresh = read(os.path.join(tmp, 'manifest.json'), 'rb').replace(b'\r\n', b'\n')
    committed = read(MANIFEST, 'rb').replace(b'\r\n', b'\n')
    assert fresh == committed, 'manifest.json is out of date: run python3 tools/fantasy-life-i/gen_manifest.py'


def test_one_build(m):
    assert m['module']['build_ids'] == [BUILD16], m['module']['build_ids']
    sources = read(MODULE) + read(GAME)
    assert BUILD16 in sources, 'the module does not name build ' + BUILD16
    # the whole 32-byte ID the module compares (16 bytes, then zeros), as 64 upper-case hex digits
    hexes = re.findall(r'kBuildHex\[\] = "([0-9A-Fa-f]{64})"', sources)
    assert hexes == [BUILD], hexes
    readme = read(README)
    assert BUILD16 in readme and BUILD[:32] in readme, 'the README does not name build ' + BUILD16
    # the old 1.5.0 build is gone from the module, the README, the manifest and its generator
    for name, text in (('0100755017EE0000.cpp', read(MODULE)), ('fli_game.cpp', read(GAME)), ('README.md', readme),
                       ('manifest.json', read(MANIFEST)), ('gen_manifest.py', read(GEN))):
        assert OLD_BUILD16 not in text.upper(), 'the old 1.5.0 build %s is still in %s' % (OLD_BUILD16, name)


def test_one_version(m):
    gen = re.search(r"^VERSION = '([0-9]+\.[0-9]+\.[0-9]+)'", read(GEN), re.M)
    assert gen, 'no VERSION in gen_manifest.py'
    version = gen.group(1)
    log = re.findall(r'companion module ([0-9]+\.[0-9]+\.[0-9]+) ready', read(MODULE))
    assert log == [version], 'module log line %s != gen_manifest.py VERSION %s' % (log, version)
    title = re.search(r'^# .*companion ([0-9]+\.[0-9]+\.[0-9]+)\s*$', read(README), re.M)
    assert title and title.group(1) == version, 'README title %s != VERSION %s' % (title and title.group(1), version)
    # every version the manifest states (its _about text, and a version field if there is one) is the same
    stated = re.findall(r'companion ([0-9]+\.[0-9]+\.[0-9]+)', m.get('_about', ''))
    assert stated == [version], 'manifest _about %s != VERSION %s' % (stated, version)
    for key in ('version', 'package_version'):
        assert m.get(key, version) == version, '%s %s != VERSION %s' % (key, m.get(key), version)


def test_waiting_page(m):
    page = next(p for p in m['pages'] if p['id'] == 'waiting')
    ws = page['widgets']
    labels = [w for w in ws if w['type'] == 'label']
    need = [w for w in labels if w.get('text') == 'Needs game 2.2.0']
    assert len(need) == 1, 'the waiting page needs exactly one "Needs game 2.2.0" label, found %d' % len(need)
    assert need[0].get('need_bind') == 'module_error', need[0]
    reason = [w for w in labels if w.get('bind_text') == 'module_error_message']
    assert len(reason) == 1 and reason[0].get('need_bind') == 'module_error', reason
    # the status lines (waiting / scanning / found / not found) give way to it
    status = [w for w in labels if w.get('text') in ('Waiting for the game...', "Scanning the game's memory...",
                                                     'Game data found. Load a save to begin.',
                                                     "Could not find the game's data on this build.")]
    assert status and all(w.get('need_bind') == '!module_error' for w in status), status
    assert not [w for w in labels if 'update v' in (w.get('text') or '') or '1.5.0' in (w.get('text') or '')]
    ready = [b for b in m['page_binds'] if b.get('point') == 'fli.ready' and 'when_not_equal' in b]
    assert ready and ready[0]['when_not_equal']['page'] == 'waiting', ready


def main():
    m = json.loads(read(MANIFEST))
    failed = 0
    for test in (test_manifest_is_generated, test_one_build, test_one_version, test_waiting_page):
        try:
            test(m) if test.__code__.co_argcount else test()
        except (AssertionError, subprocess.CalledProcessError, StopIteration, KeyError) as e:
            failed += 1
            print('FAIL %s: %s' % (test.__name__, e or type(e).__name__), file=sys.stderr)
    if failed:
        sys.exit(1)
    print('fantasy life i package: ok')


if __name__ == '__main__':
    main()
