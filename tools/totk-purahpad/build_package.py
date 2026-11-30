#!/usr/bin/env python3
"""Build and package the Tears of the Kingdom Purah Pad companion mod for Eden Duo."""

import subprocess
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
PACKAGE_DIR = ROOT / "packages" / "TearsOfTheKingdomPurahPad"
OUTPUT_DIR = ROOT / "dist"

TITLE_ID = "0100F2C0115B6000"
BUILD_IDS = [
    "277178B7DBA1B6D4",
    "082CE09B06E33A12",
    "D5AD6AC71EF53E3E",
    "B424BE150A8E7D78",
    "9A10ED9435C06733",
    "6F32C68DD3BC7D77",
]
VERSION = "1.0.0-sickops"
NAME = "Tears of the Kingdom companion (Purah Pad)"
MIN_RUNTIME = "22"


def main():
    OUTPUT_DIR.mkdir(parents=True, exist_ok=True)
    builder_script = ROOT / "tools" / "build_dualscreen_package.py"

    so_path = PACKAGE_DIR / "dualscreen" / "modules" / "android-arm64-v8a" / f"{TITLE_ID}.so"
    cmd = [
        sys.executable,
        str(builder_script),
        "--package", str(PACKAGE_DIR),
        "--output", str(OUTPUT_DIR),
        "--title-id", TITLE_ID,
        "--name", NAME,
        "--version", VERSION,
        "--min-runtime", MIN_RUNTIME,
        "--module", f"android-arm64-v8a={so_path}",
    ]
    for b in BUILD_IDS:
        cmd.extend(["--build-id", b])

    print(f"Building {TITLE_ID}.dsmod.zip...")
    res = subprocess.run(cmd)
    if res.returncode != 0:
        print("Packaging failed.")
        sys.exit(res.returncode)

    zip_file = OUTPUT_DIR / f"{TITLE_ID}.dsmod.zip"
    if zip_file.exists():
        compact_script = ROOT / "tools" / "compact_zip.py"
        subprocess.run([sys.executable, str(compact_script), str(zip_file)])
        print(f"Done! Created ready-to-install package at:\n  {zip_file}")


if __name__ == "__main__":
    main()
