#!/usr/bin/env python3
"""Geometric audit of a manifest's 4:3 (`rect_alt`) layout against its 8:7 (`rect`) layout.

Usage:
  python3 tools/wide_layout/audit.py --all            # summary for every canvas_wide package
  python3 tools/wide_layout/audit.py Persona5Royal -v # per-finding detail for one package

Pairs are only compared when they can be on screen together: same page, same visibility gate
(need_bind / hide_bind / hide_eq / anim bind) and same scroll region. Text extents are estimated
from the text length and text_scale (label/value rects are anchors, not boxes).

Findings:
  overlap     two widgets that were apart in 8:7 overlap in 4:3
  flip        left-to-right order of two widgets on the same row flipped
  split       two widgets that touched (<= 1 px) in 8:7 are apart in 4:3
  escape      a widget inside a container in 8:7 sticks out of it in 4:3
  offcanvas   a widget inside the 8:7 canvas leaves the 1440 canvas
  copies      outline / shadow copies of one label moved by different amounts
  stretch     a stretch-filled picture's aspect ratio changed by more than 4 % (info)
  unused      the page's content just moved without using the extra width (info)
  nofill      a visibility group spanning most of the 8:7 width gains < 150 px in 4:3 (info)
"""

from __future__ import annotations

import json
import sys
from pathlib import Path
from typing import Any

sys.path.insert(0, str(Path(__file__).resolve().parent))
import layout_engine as E  # noqa: E402

ROOT = Path(__file__).resolve().parents[2]
CHECKS = ("overlap", "flip", "split", "escape", "offcanvas", "copies")
INFO = ("stretch", "unused", "nofill")


def gate(w: dict[str, Any]) -> str:
    a = w.get("anim") or {}
    return json.dumps((w.get("need_bind"), w.get("hide_bind"), w.get("hide_eq"), a.get("bind"),
                       w.get("scroll") if isinstance(w.get("scroll"), str) else None),
                      sort_keys=True, default=str)


def extent(w: dict[str, Any], r: list[int]) -> tuple[float, float, float, float]:
    ww = dict(w)
    ww["rect"] = r
    if "wrap_width_alt" in w and r is w.get("rect_alt"):
        ww["wrap_width"] = w["wrap_width_alt"]
    n = E.make_widget_node(0, ww, text_points=False)
    return n.e0, n.e1, n.y0, n.y1


def audit_page(page: dict[str, Any]) -> dict[str, list[str]]:
    out: dict[str, list[str]] = {k: [] for k in CHECKS + INFO}
    # x_bind / y_bind widgets are drawn at rect + a module value: their rect is not a position
    ws = [(i, w) for i, w in enumerate(page.get("widgets", []))
          if isinstance(w.get("rect"), list) and len(w["rect"]) == 4
          and not w.get("x_bind") and not w.get("y_bind")
          and not (isinstance(w.get("rect_alt"), list) and w["rect_alt"][0] <= E.HIDE_X)
          and not w["rect"][0] <= E.HIDE_X]
    old = {i: extent(w, w["rect"]) for i, w in ws}
    new = {i: extent(w, w.get("rect_alt", w["rect"])) for i, w in ws}
    by_gate: dict[str, list[int]] = {}
    for i, w in ws:
        by_gate.setdefault(gate(w), []).append(i)
    wmap = dict(ws)

    def label(i: int) -> str:
        w = wmap[i]
        tag = w.get("id") or w.get("text") or w.get("bind_text") or w.get("src") or w.get("bind") or ""
        return f"[{i}] {w['type']} {str(tag)[:28]!r} {w['rect']}->{w.get('rect_alt', w['rect'])}"

    for i, w in ws:
        e0, e1, _, _ = old[i]
        n0, n1, _, _ = new[i]
        if w["type"] not in ("label", "value") and e0 >= -1 and e1 <= E.W + 1 and (n0 < -1 or n1 > E.W_WIDE + 1):
            out["offcanvas"].append(label(i))
        if w["type"] == "image" and w.get("fill") not in ("slice", "tile"):
            r, ra = w["rect"], w.get("rect_alt", w["rect"])
            if r[2] > 0 and r[3] > 0 and ra[2] / r[2] > 1.04:
                out["stretch"].append(f"{label(i)} x{ra[2] / r[2]:.2f}")

    for g, idxs in by_gate.items():
        idxs.sort(key=lambda i: old[i][2])
        for a_pos, a in enumerate(idxs):
            ao, an = old[a], new[a]
            wa = wmap[a]
            for b in idxs[a_pos + 1:]:
                bo, bn = old[b], new[b]
                if bo[2] >= ao[3]:
                    break
                if bo[3] <= ao[2] or min(ao[3], bo[3]) - max(ao[2], bo[2]) < 2:
                    continue
                wb = wmap[b]
                # containment (container-like widgets only)
                for p, c in ((a, b), (b, a)):
                    po, pn, co, cn = old[p], new[p], old[c], new[c]
                    pw = wmap[p]
                    if pw["type"] in ("label", "value") or pw["rect"][2] <= 0:
                        continue
                    inside_o = po[0] - 1 <= co[0] and co[1] <= po[1] + 1 and po[2] - 1 <= co[2] and co[3] <= po[3] + 1
                    really = min(po[1], co[1]) - max(po[0], co[0]) >= 1 or co[1] - co[0] == 0
                    if inside_o and really and (po[1] - po[0]) > (co[1] - co[0]):
                        inside_n = pn[0] - 2 <= cn[0] and cn[1] <= pn[1] + 2
                        if not inside_n:
                            out["escape"].append(f"{label(c)} out of {label(p)}")
                ov_o = min(ao[1], bo[1]) - max(ao[0], bo[0])
                ov_n = min(an[1], bn[1]) - max(an[0], bn[0])
                if ov_o <= 0 and ov_n > 2:
                    out["overlap"].append(f"{label(a)} x {label(b)}")
                if ov_o <= 0:
                    gap_o = max(ao[0], bo[0]) - min(ao[1], bo[1])
                    gap_n = max(an[0], bn[0]) - min(an[1], bn[1])
                    ra_, rb_ = wa["rect"], wb["rect"]
                    cells = (ra_[2], ra_[3]) == (rb_[2], rb_[3]) or min(ra_[2], rb_[2]) <= 2
                    if gap_o <= 1 and gap_n > gap_o + 2 and wa["type"] not in ("label", "value") \
                            and wb["type"] not in ("label", "value") and not cells:
                        out["split"].append(f"{label(a)} | {label(b)}")
                if ov_o <= 0 and (ao[0] + ao[1]) != (bo[0] + bo[1]):
                    before_o = (ao[0] + ao[1]) < (bo[0] + bo[1])
                    before_n = (an[0] + an[1]) < (bn[0] + bn[1])
                    if before_o != before_n and abs((ao[0] + ao[1]) - (bo[0] + bo[1])) > 4:
                        out["flip"].append(f"{label(a)} / {label(b)}")

    # outline copies
    groups: dict[str, list[int]] = {}
    for i, w in ws:
        if w["type"] in ("label", "value"):
            groups.setdefault(E._content_key(w), []).append(i)
    for idxs in groups.values():
        for a_pos, a in enumerate(idxs):
            for b in idxs[a_pos + 1:]:
                ra, rb = wmap[a]["rect"], wmap[b]["rect"]
                if abs(ra[0] - rb[0]) <= 8 and abs(ra[1] - rb[1]) <= 8:
                    da = wmap[a].get("rect_alt", ra)[0] - ra[0]
                    db = wmap[b].get("rect_alt", rb)[0] - rb[0]
                    if da != db:
                        out["copies"].append(f"{label(a)} dx {da} vs {label(b)} dx {db}")

    # nofill: per visibility group (need_bind etc.), content spanning >= 70% of the 8:7 width
    # should gain most of the extra width. Twins count with their 4:3 place.
    groups: dict[str, tuple[list, list]] = {}
    for w in page.get("widgets", []):
        r = w.get("rect")
        if not isinstance(r, list) or len(r) != 4 or w.get("x_bind") or w["type"] in ("label", "value"):
            continue
        ra = w.get("rect_alt", r)
        g = groups.setdefault(gate(w), ([], []))
        if r[0] > E.HIDE_X and r[2] < 0.9 * E.W:
            e = extent(w, r)
            g[0].append((e[0], e[1]))
        if ra[0] > E.HIDE_X and ra[2] < 0.9 * E.W_WIDE:
            e = extent(w, ra)
            g[1].append((e[0], e[1]))
    for g, (os_, ns_) in groups.items():
        if len(os_) < 3 or not ns_:
            continue
        o0, o1 = min(a for a, _ in os_), max(b for _, b in os_)
        n0, n1 = min(a for a, _ in ns_), max(b for _, b in ns_)
        if (o1 - o0) >= 0.7 * E.W and (n1 - n0) - (o1 - o0) < 150:
            out["nofill"].append(f"{g[:60]} {o0:.0f}..{o1:.0f} -> {n0:.0f}..{n1:.0f}")

    # unused width: content (excluding page-wide backdrops) only moved
    content = [i for i, w in ws if w["rect"][2] < 0.9 * E.W and w["type"] not in ("label", "value")]
    if content:
        o0 = min(old[i][0] for i in content)
        o1 = max(old[i][1] for i in content)
        n0 = min(new[i][0] for i in content)
        n1 = max(new[i][1] for i in content)
        if (o1 - o0) > 300 and (n1 - n0) - (o1 - o0) < 40 and (o1 - o0) < E.W - 60:
            out["unused"].append(f"content {o0:.0f}..{o1:.0f} -> {n0:.0f}..{n1:.0f}")
    return out


def audit_manifest(m: dict[str, Any]) -> dict[str, dict[str, list[str]]]:
    return {p["id"]: audit_page(p) for p in m.get("pages", []) if "widgets" in p}


def wide_packages() -> list[str]:
    out = []
    for d in sorted((ROOT / "packages").iterdir()):
        mp = d / "dualscreen" / "manifest.json"
        if mp.is_file() and '"canvas_wide"' in mp.read_text(encoding="utf-8"):
            out.append(d.name)
    return out


def main(argv: list[str]) -> int:
    verbose = "-v" in argv
    pkgs = wide_packages() if "--all" in argv else [a for a in argv if not a.startswith("-")]
    total = {k: 0 for k in CHECKS + INFO}
    for pkg in pkgs:
        m = json.loads((ROOT / "packages" / pkg / "dualscreen" / "manifest.json").read_text(encoding="utf-8"))
        res = audit_manifest(m)
        sums = {k: sum(len(v[k]) for v in res.values()) for k in CHECKS + INFO}
        for k in total:
            total[k] += sums[k]
        print(f"{pkg:<28} " + " ".join(f"{k}={sums[k]}" for k in CHECKS + INFO))
        if verbose:
            for pid, r in res.items():
                for k in CHECKS + INFO:
                    for line in r[k][:40]:
                        print(f"   {pid:<16} {k:<9} {line}")
    print(f"{'TOTAL':<28} " + " ".join(f"{k}={total[k]}" for k in CHECKS + INFO))
    return 0


if __name__ == "__main__":
    raise SystemExit(main(sys.argv[1:]))
