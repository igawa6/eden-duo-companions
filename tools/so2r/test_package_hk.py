#!/usr/bin/env python3
# SPDX-FileCopyrightText: Copyright 2026 Eden DSMod fork
# SPDX-License-Identifier: GPL-3.0-or-later
"""Build and inspect the HK SO2R archive.

    EDEN_SOURCE_ROOT=/path/to/eden-duo python3 tools/so2r/test_package_hk.py
"""
import json
import os
import subprocess
import sys
import zipfile
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
TITLE = "0100C5601A2E2000"
BUILD = "E133BB0DDC051598"
PLAN = ROOT / "packages" / "StarOceanTheSecondStoryRHK" / "dualscreen" / "plans" / (
    "E133BB0DDC051598EC5DC7D0B36755A700000000000000000000000000000000.json")


def main():
    eden = os.environ.get("EDEN_SOURCE_ROOT")
    if not eden:
        print("skip: EDEN_SOURCE_ROOT not set")
        return 0
    out = subprocess.check_output(
        [str(ROOT / "tools" / "so2r" / "make_package.sh"), "--hk", eden],
        text=True,
        stderr=subprocess.STDOUT,
    ).strip().splitlines()[-1]
    archive = ROOT / out
    assert archive.is_file(), archive
    with zipfile.ZipFile(archive) as z:
        names = set(z.namelist())
        pkg = json.loads(z.read("package.json"))
        manifest = json.loads(z.read("dualscreen/manifest.json"))
        assert pkg["title_id"] == TITLE and pkg["version"] == "1.0.0", pkg
        assert manifest["title_id"] == TITLE, manifest["title_id"]
        assert manifest["load_plan"] == "plans/<build>.json", manifest["load_plan"]
        assert manifest["font_atlas"] == "module:fontpage_{p}", manifest["font_atlas"]
        assert manifest["module"]["build_ids"] == [BUILD], manifest["module"]["build_ids"]
        assert f"dualscreen/plans/{PLAN.name}" in names
        assert "dualscreen/pictures.idx" in names
        assert "dualscreen/modules/android-arm64-v8a/0100C5601A2E2000.so" in names
    print(f"ok: HK package {archive.relative_to(ROOT)}")
    return 0


if __name__ == "__main__":
    sys.exit(main())
