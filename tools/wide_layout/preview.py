#!/usr/bin/env python3
"""Visual side-by-side 8:7 (1240x1080) vs 4:3 (1440x1080) companion layout debugger.

Zero external dependencies (Python stdlib + HTML5 Canvas).

Usage:
  python3 tools/wide_layout/preview.py [port]
  # Opens or serves http://127.0.0.1:8765
"""

from http.server import ThreadingHTTPServer, BaseHTTPRequestHandler
from urllib.parse import urlparse, unquote
import json
import mimetypes
import os
import subprocess
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
REPO_ROOT = os.path.normpath(os.path.join(HERE, "..", ".."))
PKGS_DIR = os.path.join(REPO_ROOT, "packages")
STATE_PATH = os.path.join(os.path.expanduser("~"), ".cache", "eden_duo_wide_verify.json")
PORT = int(sys.argv[1]) if len(sys.argv) > 1 else 8765


def load_state():
    if os.path.isfile(STATE_PATH):
        try:
            return json.load(open(STATE_PATH, encoding="utf-8"))
        except Exception:
            pass
    return {}


def save_state(st):
    os.makedirs(os.path.dirname(STATE_PATH), exist_ok=True)
    with open(STATE_PATH, "w", encoding="utf-8") as f:
        json.dump(st, f, indent=2)


def lint_manifest(pkg, m):
    issues = []
    cw = m.get("canvas_w", 1240)
    ch = m.get("canvas_h", 1080)
    cwide = m.get("canvas_wide")
    ww_c = cwide.get("w", cw) if isinstance(cwide, dict) else cw
    wh_c = cwide.get("h", ch) if isinstance(cwide, dict) else ch

    for p in m.get("pages", []):
        pid = p.get("id", "?")
        scrolls = {s["id"]: s for s in p.get("scrolls", []) if "id" in s}
        oob = 0
        redundant = 0
        distorted = 0
        for w in p.get("widgets", []):
            r = w.get("rect")
            ra = w.get("rect_alt")
            if not isinstance(r, list) or len(r) != 4:
                continue
            if ra is not None:
                if ra == r:
                    redundant += 1
                x, y, rw, rh = ra
                if not w.get("x_bind") and not w.get("y_bind") and not w.get("scroll") and not w.get("repeat"):
                    # Only flag OOB if the original 8:7 rect was NOT already intentionally overhanging
                    orig_oob = r[0] < -20 or r[1] < -20 or (r[2] > 0 and r[0] + r[2] > cw + 24) or (r[3] > 0 and r[1] + r[3] > ch + 24)
                    new_oob = x < -20 or y < -20 or (rw > 0 and x + rw > ww_c + 24) or (rh > 0 and y + rh > wh_c + 24)
                    if new_oob and not orig_oob:
                        oob += 1
                if r[2] > 0 and r[3] > 0 and ra[2] > 0 and ra[3] > 0:
                    if 0.85 <= r[2] / r[3] <= 1.18 and max(r[2], r[3]) <= 260 and w.get("type") == "image":
                        if abs((ra[2] / ra[3]) - (r[2] / r[3])) > 0.12:
                            distorted += 1
        scroll_warn = 0
        for sid, sc in scrolls.items():
            sr = sc.get("rect", [0, 0, 0, 0])
            sra = sc.get("rect_alt", sr)
            kids = [w for w in p.get("widgets", []) if w.get("scroll") == sid]
            if kids and any("rect_alt" in k for k in kids) and "rect_alt" not in sc:
                scroll_warn += 1
            if sra[0] < 0 or sra[0] + sra[2] > ww_c + 4:
                oob += 1
        if oob:
            issues.append(f"{pid}: {oob} out-of-bounds rect_alt")
        if redundant:
            issues.append(f"{pid}: {redundant} redundant rect_alt == rect")
        if distorted:
            issues.append(f"{pid}: {distorted} aspect-stretched square icons")
        if scroll_warn:
            issues.append(f"{pid}: {scroll_warn} scroll region missing rect_alt")
    return issues


def list_packages():
    state = load_state()
    out = []
    try:
        mod_out = subprocess.check_output(
            ["git", "-C", REPO_ROOT, "status", "--porcelain", "packages/"], text=True
        )
        modified_pkgs = {
            line[3:].split("/")[1]
            for line in mod_out.splitlines()
            if line[3:].startswith("packages/") and "/" in line[3:][9:]
        }
    except Exception:
        modified_pkgs = set()

    for name in sorted(os.listdir(PKGS_DIR)):
        mp = os.path.join(PKGS_DIR, name, "dualscreen", "manifest.json")
        if not os.path.isfile(mp):
            continue
        try:
            m = json.load(open(mp, encoding="utf-8"))
        except Exception as e:
            out.append({"name": name, "error": str(e)})
            continue
        cwide = m.get("canvas_wide")
        calt = m.get("canvas_alt")
        issues = lint_manifest(name, m) if cwide else []
        st = state.get(name, {})
        out.append({
            "name": name,
            "title": m.get("name", name),
            "pages": len(m.get("pages", [])),
            "widgets": sum(len(p.get("widgets", [])) for p in m.get("pages", [])),
            "has_wide": bool(cwide),
            "has_alt": bool(calt),
            "modified": name in modified_pkgs,
            "issues": issues,
            "status": st.get("status", "pending"),
            "note": st.get("note", ""),
        })
    return out


class Handler(BaseHTTPRequestHandler):
    def log_message(self, fmt, *args):
        pass

    def _send_json(self, obj, code=200):
        data = json.dumps(obj).encode("utf-8")
        self.send_response(code)
        self.send_header("Content-Type", "application/json; charset=utf-8")
        self.send_header("Content-Length", str(len(data)))
        self.send_header("Cache-Control", "no-store")
        self.end_headers()
        self.wfile.write(data)

    def do_GET(self):
        path = urlparse(self.path).path

        if path in ("/", "/index.html"):
            html = open(os.path.join(HERE, "preview.html"), "rb").read()
            self.send_response(200)
            self.send_header("Content-Type", "text/html; charset=utf-8")
            self.send_header("Content-Length", str(len(html)))
            self.send_header("Cache-Control", "no-store")
            self.end_headers()
            self.wfile.write(html)
            return

        if path == "/api/packages":
            self._send_json(list_packages())
            return

        if path.startswith("/api/manifest/"):
            pkg = unquote(path[len("/api/manifest/"):])
            mp = os.path.join(PKGS_DIR, pkg, "dualscreen", "manifest.json")
            if not os.path.isfile(mp):
                self._send_json({"error": "not found"}, 404)
                return
            m = json.load(open(mp, encoding="utf-8"))
            self._send_json({
                "manifest": m,
                "issues": lint_manifest(pkg, m),
                "state": load_state().get(pkg, {"status": "pending", "note": ""}),
            })
            return

        if path.startswith("/asset/"):
            rel = unquote(path[len("/asset/"):])
            parts = rel.split("/", 1)
            if len(parts) != 2:
                self.send_error(404)
                return
            pkg, sub = parts
            full = os.path.normpath(os.path.join(PKGS_DIR, pkg, "dualscreen", sub))
            base = os.path.normpath(os.path.join(PKGS_DIR, pkg, "dualscreen"))
            if not full.startswith(base + os.sep) or not os.path.isfile(full):
                self.send_error(404)
                return
            ctype, _ = mimetypes.guess_type(full)
            data = open(full, "rb").read()
            self.send_response(200)
            self.send_header("Content-Type", ctype or "application/octet-stream")
            self.send_header("Content-Length", str(len(data)))
            self.end_headers()
            self.wfile.write(data)
            return

        self.send_error(404)

    def do_POST(self):
        if urlparse(self.path).path == "/api/verify":
            n = int(self.headers.get("Content-Length", "0"))
            body = json.loads(self.rfile.read(n).decode("utf-8"))
            pkg = body.get("package")
            if not pkg:
                self._send_json({"error": "missing package"}, 400)
                return
            st = load_state()
            st[pkg] = {
                "status": body.get("status", "pending"),
                "note": body.get("note", ""),
            }
            save_state(st)
            self._send_json({"ok": True, "state": st[pkg]})
            return
        self.send_error(404)


if __name__ == "__main__":
    srv = ThreadingHTTPServer(("127.0.0.1", PORT), Handler)
    print(f"Eden Duo 4:3 Visual Debugger running at http://127.0.0.1:{PORT}", flush=True)
    srv.serve_forever()
