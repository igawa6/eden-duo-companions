#!/usr/bin/env python3
"""Test Spira, check the source manifest and build the Android arm64 module."""
import argparse
import json
import os
from pathlib import Path
import subprocess
import tempfile

import checks
import fetch_fonts
import lettering
from manifest import TITLE, manifest

TOOLS = Path(__file__).resolve().parent
ROOT = TOOLS.parents[1]
MODULE = ROOT / 'native/modules/spira'
MANIFEST = ROOT / 'packages/Spira/dualscreen/manifest.json'
FLAGS = ['-std=c++17', '-O2', '-fno-exceptions', '-fno-rtti', '-fvisibility=hidden',
         '-Wall', '-Wextra', '-Werror']


def run(*args):
    subprocess.run(args, cwd=MODULE, check=True)


def sources(directory):
    return sorted(path.relative_to(MODULE) for path in (MODULE / directory).glob('*.cpp'))


def check_layout(host, tmp, update):
    """Keep the 250 flag names and their touch targets in sync with the native journal."""
    helper = tmp / 'groups'
    run(*host, TOOLS / 'groups.cpp', 'src/tracker/tracker.cpp', '-o', helper)
    groups = [list(map(int, line.split())) for line in
              subprocess.check_output([helper], text=True).splitlines()]
    assert len(groups) == 2 and all(len(row) == 8 for row in groups)
    panel = manifest(groups)
    checks.check_manifest(panel, groups)
    if update:
        MANIFEST.write_text(json.dumps(panel, indent=2) + '\n', encoding='utf-8')
    if json.loads(MANIFEST.read_bytes()) != panel:
        raise SystemExit('Spira manifest is out of date. Regenerate with --write-manifest.')


def host_tests(host, tmp, readers, ui, preview):
    run(*host, 'tests/tracker/test_tracker.cpp', 'src/tracker/tracker.cpp', '-o', tmp / 'lists')
    run(tmp / 'lists')
    for name in ('x', 'x2', 'icons', 'atlas', 'loadout'):
        units = sources('src/' + name)
        if name == 'atlas':
            units.append('src/icons/archive.cpp')
        elif name == 'loadout':
            units.extend(sources('src/icons'))
        tests = sources('tests/' + name)
        assert tests, name
        for test in tests:
            output = tmp / (name + '-' + test.stem)
            run(*host, test, *units, '-lz', '-o', output)
            run(output)
    # Link the same UI into each synthetic test without recompiling every page.
    objects = []
    for i, source in enumerate(ui):
        obj = tmp / f'ui-{i}.o'
        run(*host, '-c', source, '-o', obj)
        objects.append(obj)
    for test in sources('tests/ui'):
        if not test.stem.endswith('_test'):
            continue
        output = tmp / test.stem
        # The digit tests provide a recording stub in place of the archive reader.
        units = ['src/ui/digits.cpp'] if test.stem == 'digits_test' else objects
        run(*host, test, *units, '-lz', '-o', output)
        run(output)
    run(*host, 'tests/ui/runtime.cpp', *readers, *objects, '-lz', '-o', tmp / 'runtime')
    run(tmp / 'runtime')
    print('Host checks passed for X, X-2, portraits, dialogue, journal and DSMod')
    if preview:
        from PIL import Image
        preview.mkdir(parents=True, exist_ok=True)
        run(*host, 'tests/ui/gallery.cpp', *objects, '-lz', '-o', tmp / 'gallery')
        run(tmp / 'gallery', tmp)
        for raw in tmp.glob('*.rgba'):
            image = Image.frombytes('RGBA', (1240, 1080), raw.read_bytes())
            image.save(preview / (raw.stem + '.png'))


def android(ndk, flags, tmp, readers, ui, output):
    clang = next((ndk / 'toolchains/llvm/prebuilt').glob('*/bin/aarch64-linux-android24-clang++'), None)
    if not clang:
        raise SystemExit('No Android arm64 compiler found under the requested NDK.')
    binary = tmp / (TITLE + '.so')
    run(clang, *flags, '-fPIC', '-shared', '-static-libstdc++',
        '-Wl,-z,defs,-z,max-page-size=16384,--exclude-libs,ALL',
        *readers, *ui, '-lz', '-lmediandk', '-o', binary)
    run(clang.parent / 'llvm-strip', '--strip-unneeded', binary)
    symbols = subprocess.check_output(
        [clang.parent / 'llvm-nm', '-D', '--defined-only', binary], text=True)
    exports = {line.split()[-1] for line in symbols.splitlines() if line.strip()}
    assert exports == {'eden_dsmod_get_module', 'eden_dsmod_get_extensions'}, exports
    output.mkdir(parents=True, exist_ok=True)
    dest = output / binary.name
    dest.write_bytes(binary.read_bytes())
    print(dest)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--sdk', required=True, type=Path, help="Eden Duo's src directory")
    parser.add_argument('--ndk', type=Path, default=os.getenv('ANDROID_NDK_HOME'))
    parser.add_argument('--out', type=Path, default=ROOT / 'build/spira')
    parser.add_argument('--write-manifest', action='store_true', help='refresh the checked-in touch layout')
    parser.add_argument('--host-only', action='store_true', help='run tests without a cross compiler')
    parser.add_argument('--preview', type=Path, help='write previews using synthetic data')
    opts = parser.parse_args()
    if not __debug__:
        parser.error('Run Python without optimization to keep the tests enabled')
    if not (opts.host_only or opts.ndk):
        parser.error('Set ANDROID_NDK_HOME or use --ndk')
    sdk = opts.sdk.resolve() / 'core/mods'
    for header in ('dsmod_module_abi.h', 'dsmod_module_extensions.h'):
        if not (sdk / header).is_file():
            parser.error(f'Missing {header}. Pass the Eden Duo src directory to --sdk.')
    fetch_fonts.prepare(fetch_fonts.FONT_DIR)
    with tempfile.TemporaryDirectory(prefix='spira-') as name:
        tmp = Path(name)
        flags = [*FLAGS, '-I' + str(tmp), '-I' + str(sdk), '-Isrc']
        host = [os.environ.get('CXX', 'c++'), *flags]
        check_layout(host, tmp, opts.write_manifest)
        lettering.bake(tmp)
        # Stable object order also makes the Android module match the standalone package.
        pages = sorted(path for name in ('atlas', 'icons', 'loadout', 'tracker', 'ui')
                       for path in sources('src/' + name))
        ui = [tmp / 'glyphs.cpp', *pages]
        readers = ['src/module.cpp', *sources('src/x'), *sources('src/x2')]
        host_tests(host, tmp, readers, ui, opts.preview)
        if not opts.host_only:
            android(opts.ndk.resolve(), flags, tmp, readers, ui, opts.out)


if __name__ == '__main__':
    main()
