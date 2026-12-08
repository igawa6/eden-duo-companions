#!/usr/bin/env python3
"""Build the Asia-region Persona 5 Royal companion from the shared package."""

import argparse
import json
from pathlib import Path
import shutil
import subprocess
import sys
from tempfile import TemporaryDirectory


ROOT = Path(__file__).resolve().parents[2]
SOURCE = ROOT / "packages/Persona5Royal"
TITLE = "01004B10157F2000"
NAME = "Persona 5 Royal (Asia) live companion"


def change_region(source):
    source.update(title_id=TITLE, name=NAME)
    # The package builder supplies and pins the region-specific native modules.
    source["module"].pop("libraries", None)


def add_wide_layout(manifest):
    manifest["canvas_alt"] = {"w": 1440, "h": 1080, "when": "wide"}
    for page in manifest["pages"]:
        for widget in page["widgets"]:
            x, y, width, height = widget["rect"]
            if x == 0 and width == 1240 and widget["type"] in {"image", "rect"}:
                widget["rect_alt"] = [x, y, 1440, height]
            else:
                widget["rect_alt"] = [x + 100, y, width, height]
        # Keep repeated cells, text, and hit targets on the same origin and pitch.
        for region in page.get("scrolls", []):
            x, y, width, height = region["rect"]
            region["rect_alt"] = [x + 100, y, width, height]


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--output", type=Path, required=True)
    parser.add_argument("--module", action="append", required=True, metavar="PLATFORM=PATH",
                        help="Stripped dsmod-p5r-asia module for each platform being packaged")
    args = parser.parse_args()
    output = args.output.resolve()
    output.mkdir(parents=True, exist_ok=True)
    package = json.loads((SOURCE / "package.json").read_bytes())
    manifest = json.loads((SOURCE / "dualscreen/manifest.json").read_bytes())
    change_region(package)
    change_region(manifest)
    add_wide_layout(manifest)
    with TemporaryDirectory(prefix="p5r-asia-", dir=output) as temp:
        staging = Path(temp) / "source"
        ds = staging / "dualscreen"
        ds.mkdir(parents=True)
        (staging / "package.json").write_text(json.dumps(package), encoding="utf-8")
        (ds / "manifest.json").write_text(
            json.dumps(manifest, ensure_ascii=False, separators=(",", ":")), encoding="utf-8")
        shutil.copyfile(SOURCE / "dualscreen/p5r_art.rec", ds / "p5r_art.rec")
        commands = [sys.executable, str(ROOT / "tools/build_dualscreen_package.py"),
                    "--package", str(staging), "--output", temp, "--version", package["version"],
                    "--min-runtime", str(package["min_runtime"])]
        for build_id in package["module"]["build_ids"]:
            commands.extend(["--build-id", build_id])
        for lib in args.module:
            commands.extend(["--module", lib])
        subprocess.run(commands, check=True)
        built = Path(temp) / f"{TITLE}.dsmod.zip"
        subprocess.run([sys.executable, str(ROOT / "tools/compact_zip.py"), str(built)], check=True)
        destination = output / f"{TITLE}-Persona5RoyalAsiaDS-{package['version']}.dsmod.zip"
        built.replace(destination)
    print(destination)


if __name__ == "__main__":
    main()
