#!/usr/bin/env python3
"""Generate the 62 custom UI PNGs of the Persona 3 Portable companion.

Every image is drawn by the scripts in tools/p3p/art/ with Pillow (shapes and
OFL Inter lettering). No game art is used. The Inter fonts are not stored in
this repository; fetch them with art/fetch_inter.py (SHA-256 pinned).

PNG bytes depend on the Pillow version, so --check compares decoded RGBA
pixels with the committed images instead of file hashes.

Run: python3 tools/p3p/gen_thor_assets.py [--output PATH | --check]
"""
from __future__ import annotations

import argparse
import os
from pathlib import Path
import subprocess
import sys
import tempfile

HERE=Path(__file__).resolve().parent
ROOT=HERE.parents[1]
SCRIPTS=HERE/"art"
DEFAULT_OUT=ROOT/"packages"/"Persona3Portable"/"dualscreen"/"img"
EXPECTED=62
GROUPS=[
    ("titles.py",31),
    ("main_titles.py",3),
    ("footers.py",2),
    ("geometry.py",15),
    ("persona_panels.py",2),
    ("rings.py",2),
    ("start_and_words.py",7),
]


def run(script: str, *args: str) -> None:
    subprocess.run([sys.executable,str(SCRIPTS/script),*map(str,args)],check=True)


def generate(output: Path) -> None:
    font_dir=Path(os.environ.get("P3P_INTER_FONT_DIR","/usr/share/fonts/opentype/inter"))
    for name in ("Inter-BlackItalic.otf","InterDisplay-BoldItalic.otf"):
        if not (font_dir/name).is_file():
            raise FileNotFoundError(f"{font_dir/name}: run art/fetch_inter.py and set P3P_INTER_FONT_DIR")
    output.mkdir(parents=True,exist_ok=True)
    for old in output.glob("*.png"):
        old.unlink()
    with tempfile.TemporaryDirectory(prefix="p3p-art-") as temp:
        for script,count in GROUPS:
            folder=Path(temp)/script.removesuffix(".py")
            run(script,"--output",str(folder))
            pngs=list(folder.glob("*.png"))
            if len(pngs)!=count:
                raise ValueError(f"{script}: expected {count} graphics, got {len(pngs)}")
            for src in pngs:
                dest=output/src.name
                if dest.exists():
                    raise ValueError(f"Duplicated generated name: {src.name}")
                dest.write_bytes(src.read_bytes())
    files=sorted(output.glob("*.png"))
    if len(files)!=EXPECTED:
        raise ValueError(f"Expected {EXPECTED} generated assets; got {len(files)}")


def check() -> int:
    from PIL import Image
    bad=[]
    with tempfile.TemporaryDirectory(prefix="p3p-art-check-") as temp:
        out=Path(temp)
        generate(out)
        for new in sorted(out.glob("*.png")):
            old=DEFAULT_OUT/new.name
            if not old.is_file():
                bad.append(f"{new.name}: not committed")
                continue
            a=Image.open(new).convert("RGBA")
            b=Image.open(old).convert("RGBA")
            if a.size!=b.size or a.tobytes()!=b.tobytes():
                bad.append(f"{new.name}: pixels differ")
        extra={p.name for p in DEFAULT_OUT.glob("*.png")}-{p.name for p in out.glob("*.png")}
        bad+=[f"{name}: committed but not generated" for name in sorted(extra)]
    for line in bad:
        print("FAIL:",line)
    if not bad:
        print(f"PASS: {EXPECTED} generated PNGs match the committed pixels")
    return 1 if bad else 0


def main():
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--output",type=Path,default=DEFAULT_OUT)
    parser.add_argument("--check",action="store_true",
                        help="generate into a temp dir and compare pixels with the committed PNGs")
    args=parser.parse_args()
    if args.check:
        sys.exit(check())
    generate(args.output)
    print(f"Generated {EXPECTED} UI assets into {args.output}")


if __name__=="__main__":
    main()
