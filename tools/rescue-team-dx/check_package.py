# SPDX-FileCopyrightText: Copyright 2026 Eden DSMod fork
# SPDX-License-Identifier: GPL-3.0-or-later
"""Regenerates packages/ExplorersJournal/dualscreen with art.py + gen3.py into a temp folder and compares it with the
committed copy: same file list, identical manifest.json and font.txt, and identical decoded pixels for every picture
(compressed PNG bytes can differ between Pillow versions). Exit 0 = same, 1 = differs, 77 = Pillow missing (skipped).
Usage: check_package.py"""
import os, subprocess, sys, tempfile

HERE = os.path.dirname(os.path.abspath(__file__))
PKG = os.path.normpath(os.path.join(HERE, "..", "..", "packages", "ExplorersJournal", "dualscreen"))
try:
    from PIL import Image
except ImportError:
    print("Pillow missing: skipped")
    sys.exit(77)

def files(root):
    return sorted(os.path.relpath(os.path.join(d, f), root) for d, _, fs in os.walk(root) for f in fs)

def main():
    with tempfile.TemporaryDirectory() as tmp:
        os.makedirs(os.path.join(tmp, "ui"))
        for cmd in ([sys.executable, "-I", os.path.join(HERE, "art.py"), os.path.join(tmp, "ui")],
                    [sys.executable, "-I", os.path.join(HERE, "gen3.py"), tmp, "1.0.0"]):
            if subprocess.run(cmd, stdout=subprocess.DEVNULL).returncode:
                print("generator failed:", cmd[2])
                return 1
        a, b = files(tmp), files(PKG)
        if a != b:
            print("file list differs:", sorted(set(a) ^ set(b))[:10])
            return 1
        bad = []
        for f in a:
            p, q = os.path.join(tmp, f), os.path.join(PKG, f)
            if f.endswith(".png"):
                x, y = Image.open(p).convert("RGBA"), Image.open(q).convert("RGBA")
                same = x.size == y.size and x.tobytes() == y.tobytes()
            else:
                same = open(p, "rb").read() == open(q, "rb").read()
            if not same:
                bad.append(f)
        if bad:
            print("differs from the committed package:", bad[:10])
            return 1
    print("package matches the generator: %d files" % len(a))
    return 0

sys.exit(main())
