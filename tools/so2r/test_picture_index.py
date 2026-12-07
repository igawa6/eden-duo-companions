#!/usr/bin/env python3
# SPDX-FileCopyrightText: Copyright 2026 Eden DSMod fork
# SPDX-License-Identifier: GPL-3.0-or-later
"""Check the HK picture index generator (needs the local HK dumps).

    SO2R_HK_BASE_ROMFS=... SO2R_HK_UPDATE_ROMFS=... python3 tools/so2r/test_picture_index.py

Skips (exit 0) when the dumps are not configured.
"""
import os
import subprocess
import sys
import tempfile
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
GEN = ROOT / "tools" / "so2r" / "build_picture_index.py"


def main():
    base = os.environ.get("SO2R_HK_BASE_ROMFS")
    update = os.environ.get("SO2R_HK_UPDATE_ROMFS")
    if not base or not update:
        print("skip: SO2R_HK_BASE_ROMFS / SO2R_HK_UPDATE_ROMFS not set")
        return 0
    with tempfile.TemporaryDirectory() as tmp:
        subprocess.run(
            [sys.executable, str(GEN), base, tmp, update, "--font", "so2r_font_zhcn"],
            check=True,
            stdout=subprocess.DEVNULL,
        )
        idx = (Path(tmp) / "pictures.idx").read_text(encoding="utf-8")
        assert "F so2r_font_zhcn " in idx, "missing zhcn font record"
        line = next(l for l in idx.splitlines() if l.startswith("B ") and "Data/StreamingAssets/text_icon_switch " in l)
        assert line.split()[3] == "236409", line
    print("ok: HK picture index")
    return 0


if __name__ == "__main__":
    sys.exit(main())
