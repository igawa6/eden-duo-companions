#!/usr/bin/env python3
# SPDX-FileCopyrightText: Copyright 2026 jadesigns.
# SPDX-License-Identifier: GPL-3.0-or-later
"""Region output checks for the SO2R generators (stdlib only).

    python3 tools/so2r/test_regions.py
"""
import json
import subprocess
import sys
import tempfile
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
GEN = ROOT / "tools" / "so2r" / "gen_manifest.py"


def generate(region):
    with tempfile.TemporaryDirectory() as tmp:
        out = Path(tmp) / "manifest.json"
        subprocess.run(
            [sys.executable, str(GEN), "--region", region, "--output", str(out)],
            check=True,
            stdout=subprocess.DEVNULL,
        )
        return json.loads(out.read_text(encoding="utf-8"))


def test_hk_manifest_identity():
    m = generate("hk")
    assert m["title_id"] == "0100C5601A2E2000", m["title_id"]
    assert m["load_plan"] == "plans/<build>.json", m["load_plan"]
    assert "HK" in m["_about"] or "港版" in m["_about"], m["_about"]
    assert m["font_atlas"] == "module:fontpage_{p}", m["font_atlas"]
    assert m["font_page_h"] == 1024, m["font_page_h"]
    texts = json.dumps(m, ensure_ascii=False)
    assert "等待游戏" in texts, "HK fixed label missing"


def test_us_manifest_unchanged():
    m = generate("us")
    assert m["title_id"] == "010065301A2E0000", m["title_id"]
    assert m["load_plan"] == "plans/<build>.json", m["load_plan"]


def test_hk_text_scale_matches_us():
    def scales(o, out):
        if isinstance(o, dict):
            for k, v in o.items():
                if k in ("text_scale", "text_min_scale"):
                    out.append((k, v))
                else:
                    scales(v, out)
        elif isinstance(o, list):
            for v in o:
                scales(v, out)
        return out
    us = scales(generate("us"), [])
    hk = scales(generate("hk"), [])
    assert us == hk, "HK text scales must stay at the US values (the font is scaled by line_height, not 2x)"


if __name__ == "__main__":
    test_hk_manifest_identity()
    test_us_manifest_unchanged()
    test_hk_text_scale_matches_us()
    print("ok: SO2R region manifests")
