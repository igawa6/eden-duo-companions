#!/usr/bin/env python3
"""Headless screenshots of the simulator: 8:7 and 4:3 side by side for one page and state.

Usage:
  python3 tools/wide_layout/capture.py OUT.png Package [page_id] [key:val,key:val] [--scale 0.5]

Starts its own preview server on PREVIEW_PORT (default 8766) if nothing answers there.
"""
from __future__ import annotations

import os
import subprocess
import tempfile
import sys
import time
import urllib.parse
import urllib.request
from pathlib import Path

HERE = Path(__file__).resolve().parent
PORT = int(os.environ.get("PREVIEW_PORT", "8766"))
CHROME = os.environ.get("CHROME", "google-chrome")


def ensure_server() -> None:
    try:
        urllib.request.urlopen(f"http://127.0.0.1:{PORT}/", timeout=20).read()
        return
    except Exception:
        pass
    subprocess.Popen([sys.executable, str(HERE / "preview.py"), str(PORT)],
                     stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL, start_new_session=True)
    for _ in range(50):
        time.sleep(0.2)
        try:
            urllib.request.urlopen(f"http://127.0.0.1:{PORT}/", timeout=20).read()
            return
        except Exception:
            continue
    raise SystemExit("preview server did not start")


def capture(out: str, pkg: str, page: str | None = None, sets: str | None = None, scale: float = 0.5) -> None:
    ensure_server()
    q = {"pkg": pkg, "capture": "1", "scale": str(scale)}
    if page:
        q["page"] = page
    if sets:
        q["set"] = sets
    url = f"http://127.0.0.1:{PORT}/?" + urllib.parse.urlencode(q)
    w = int((1240 + 1440) * scale) + 24
    h = int(1080 * scale) + 8
    with tempfile.TemporaryDirectory(prefix="wide-capture-") as prof:
        subprocess.run([CHROME, "--headless=new", "--disable-gpu", "--hide-scrollbars",
                        f"--user-data-dir={prof}", f"--window-size={w},{h}",
                        "--virtual-time-budget=6000", f"--screenshot={os.path.abspath(out)}", url],
                       check=True, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL, timeout=120)


if __name__ == "__main__":
    args = [a for a in sys.argv[1:]]
    scale = 0.5
    if "--scale" in args:
        i = args.index("--scale")
        scale = float(args[i + 1])
        del args[i:i + 2]
    if len(args) < 2:
        raise SystemExit(__doc__)
    capture(args[0], args[1], args[2] if len(args) > 2 and args[2] else None,
            args[3] if len(args) > 3 else None, scale)
