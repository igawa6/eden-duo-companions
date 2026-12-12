#!/usr/bin/env python3
"""Relationship-preserving 1240 -> 1440 horizontal layout engine for Eden Duo `canvas_wide`.

Only x positions and widths change; y, fonts, colours and art stay as they are.

How a page is widened
---------------------
1. Every widget (and every scroll region) gets a horizontal *extent* and a *rigidity*:
   - text (labels / values without a wrap width), icons, near-square or small art, pills,
     horizontal `repeat` grids and `x_bind` widgets are HARD rigid: they keep their exact width;
   - other stretch-filled pictures are SOFT rigid: they stretch only when nothing else can;
   - rects, buttons, bars, maps, 9-slice / tiled pictures, scroll regions and wrapped text
     blocks are FREE: they may widen.
2. Widgets are arranged in a containment tree: a widget's parent is the smallest container
   (rect / picture / button / bar / map / scroll region) that encloses it. Page-sized
   backgrounds are not containers.
3. Each container gets ONE monotone piecewise-linear map from its old span to its new span,
   built from its direct children: the extra width goes only into intervals that no rigid child
   covers (interior gaps and stretchable children first, outer margins at a lower weight), so
   the slope is exactly 1 under every rigid child and >= 1 everywhere else.
   Consequences, for every pair of siblings: nothing that did not overlap starts to overlap,
   left-to-right order never flips, pieces that touched still touch (a 3-piece banner keeps its
   caps flush), a grid of touching cells stays tight, and children stay inside their parent.
4. FREE children take the mapped span of their rect and lay out their own children
   recursively; rigid children keep their width and move by the map of their anchor (the text
   anchor for labels, the left edge where the slope is 1, else the centre).
5. A child centred in its parent stays centred (unless something touches it, which would break).
6. Copies of the same label drawn a few px apart (outline / shadow copies) move together.
"""

from __future__ import annotations

import json
import re
from dataclasses import dataclass, field
from typing import Any, Callable, Iterable

W = 1240
H = 1080
W_WIDE = 1440

FREE = 0
SOFT = 10
HARD = 1000

MARGIN = 11            # cost of an outer margin (uncovered, touching the container edge):
                       # free gaps and stretchable widgets grow first, then soft art, then margins
TOL = 4                # containment tolerance in px

_MARKUP = re.compile(r"\{/?c(?::[^}]*)?\}|\{[a-z_]+:[^}]*\}")


# ---- text extent estimate ----------------------------------------------------------------------
def text_chars(w: dict[str, Any]) -> int:
    t = w.get("type")
    if t == "value":
        n = 4 + len(str(w.get("text", ""))) + len(str(w.get("suffix", "")))
        if w.get("max_sep"):
            n += 4 + len(str(w["max_sep"]))
        return n
    if "text" in w and isinstance(w["text"], str) and w["text"]:
        lines = _MARKUP.sub("", w["text"]).split("\n")
        return max(len(s) for s in lines)
    if w.get("text_map"):
        vals = [v for v in w["text_map"].values() if isinstance(v, str) and not v.startswith("msbt:")]
        if vals:
            return max(len(_MARKUP.sub("", v)) for v in vals)
    return 8


def text_scale(w: dict[str, Any]) -> int:
    s = w.get("text_scale", 3)
    return s if isinstance(s, (int, float)) and s > 0 else 3


def text_est_width(w: dict[str, Any]) -> int:
    return int(round(text_chars(w) * text_scale(w) * 3.2))


# ---- repeat extent -----------------------------------------------------------------------------
def repeat_span(w: dict[str, Any]) -> tuple[int, int]:
    """(min dx offset, max dx offset) covered by horizontal repeats."""
    dx = w.get("repeat_dx", 0) or 0
    n = int(w.get("repeat", 1) or 1)
    if not dx or n <= 1:
        return 0, 0
    cols = int(w.get("repeat_cols", 0) or 0)
    ncols = min(cols, n) if cols > 0 else n
    off = (ncols - 1) * dx
    return min(0, off), max(0, off)


def is_hgrid(w: dict[str, Any]) -> bool:
    lo, hi = repeat_span(w)
    return hi - lo > 0


# ---- nodes -------------------------------------------------------------------------------------
@dataclass(eq=False)
class Node:
    kind: str                      # "widget" | "scroll" | "root"
    obj: dict[str, Any] | None     # the widget / scroll dict
    idx: int                       # widget index (or -1)
    x: int                         # rect
    y: int
    w: int
    h: int
    e0: float                      # horizontal extent used for layout / rigidity
    e1: float
    y0: float
    y1: float
    cost: int
    scroll: str | None             # scroll membership (None = page)
    text: bool = False             # label / value
    wrap: bool = False             # wrapped label block (FREE text)
    container: bool = False
    children: list["Node"] = field(default_factory=list)
    parent: "Node | None" = None
    shift: float = 0.0             # for rigid nodes
    span: tuple[float, float] | None = None   # new (x0, x1) for FREE nodes
    terms: frozenset[str] | None = None       # gate terms override (grid family nodes)
    grid: dict[str, Any] | None = None        # grid family: dx, ncols, c0, c1, card, pitch

    @property
    def area(self) -> int:
        return max(0, self.w) * max(0, self.h)


def classify(w: dict[str, Any], canvas_w: int = W) -> tuple[int, bool]:
    """(cost, is_container) for a widget."""
    t = w.get("type")
    x, y, rw, rh = w["rect"]
    if t in ("label", "value"):
        if t == "label" and (w.get("wrap_width") or 0) > 0 and not w.get("auto_w"):
            return FREE, False
        return HARD, False
    if t == "pips":
        return HARD, False
    can_contain = t in ("rect", "image", "button", "bar", "map") and rw > 0 and rh > 0
    if is_hgrid(w):
        return HARD, False
    if t == "image" and rw >= 300 and str(w.get("color", "")).upper().startswith("#00") and not w.get("x_bind"):
        return FREE, can_contain     # invisible tap target: free to widen with its row
    if w.get("x_bind"):
        return HARD, can_contain
    if rw <= 0 or rh <= 0:
        return HARD, False
    if t == "map":
        return FREE, True
    if w.get("pill") and abs(rw - rh) <= 12:
        return HARD, can_contain
    if t == "image":
        if w.get("fill") in ("slice", "tile"):
            if rh > 0 and 0.8 <= rw / rh <= 1.25 and max(rw, rh) <= 200:
                return HARD, True      # square frame around an icon: keep it square
            return FREE, True
        ratio = rw / rh
        dynamic = bool(w.get("src_bind")) and not w.get("src") and rw < 0.9 * canvas_w
        if not dynamic and (rw >= 0.5 * canvas_w or rw * rh >= 0.2 * canvas_w * H):
            return FREE, True          # backdrop / big panel: accept the stretch
        if ratio >= 6 and rh <= 24 and rw >= 100:
            return FREE, True          # thin divider / rule
        if rw <= 40 and rh >= 3 * rw:
            return HARD, True          # thin vertical edge / rule: never widen
        if (0.6 <= ratio <= 1.6 and max(rw, rh) <= 320) or (rw <= 128 and rh <= 128):
            return HARD, True          # icon / portrait / emblem
        return SOFT, True
    if t in ("rect", "button", "bar"):
        if rw <= 76 and rh <= 76:
            return HARD, True
        if w.get("pill") and rw <= 90 and rh <= 50:
            return HARD, True
        if t == "bar" and 0.72 <= rw / rh <= 1.38 and max(rw, rh) <= 320:
            return HARD, True          # round gauge
        return FREE, True
    return HARD, False


def make_widget_node(idx: int, w: dict[str, Any], text_points: bool = True) -> Node:
    x, y, rw, rh = w["rect"]
    cost, cont = classify(w)
    t = w.get("type")
    is_text = t in ("label", "value")
    wrap = False
    if is_text:
        align = w.get("align", "left")
        if cost == FREE:
            ext = w["wrap_width"]
            wrap = True
        elif w.get("auto_w") and rw > 0:
            ext = rw
            align = "left"
        elif text_points:
            # Layout treats plain text as its anchor point: moving an anchor never changes the
            # text's width, and with slope >= 1 everywhere nothing can come closer than in 8:7.
            # Estimated widths would make similar rows map differently (columns would jitter).
            ext = 0
        else:
            ext = text_est_width(w)
        if align == "center":
            e0, e1 = x - ext / 2.0, x + ext / 2.0
        elif align == "right":
            e0, e1 = x - ext, x
        else:
            e0, e1 = x, x + ext
        sc = text_scale(w)
        y0, y1 = y, y + max(rh, sc * 5)
    else:
        lo, hi = repeat_span(w)
        e0, e1 = x + lo, x + rw + hi
        y0, y1 = y, y + rh
    sid = w.get("scroll") if isinstance(w.get("scroll"), str) else None
    return Node("widget", w, idx, x, y, rw, rh, e0, e1, y0, y1, cost, sid, text=is_text,
                wrap=wrap, container=cont and not is_hgrid(w) and not w.get("x_bind"))


def make_scroll_node(s: dict[str, Any]) -> Node:
    x, y, rw, rh = s["rect"]
    return Node("scroll", s, -1, x, y, rw, rh, x, x + rw, y, y + rh, FREE, None, container=True)


# ---- tree --------------------------------------------------------------------------------------
def gate_terms(w: dict[str, Any] | None) -> frozenset[str]:
    """Visibility conditions of a widget as a set of terms (need_bind a&b -> {a, b}, ...)."""
    if not w:
        return frozenset()
    terms: set[str] = set()
    nb = w.get("need_bind")
    if isinstance(nb, str):
        terms.update("n:" + t.strip() for t in nb.split("&") if t.strip())
    elif nb is not None:
        terms.add("n:" + json.dumps(nb, sort_keys=True))
    hb = w.get("hide_bind")
    if hb is not None:
        terms.add("h:" + json.dumps([hb, w.get("hide_eq")], sort_keys=True, default=str))
    a = w.get("anim") or {}
    if a.get("bind"):
        terms.add("a:" + str(a["bind"]))
    if w.get("show_bind"):
        terms.add("s:" + str(w["show_bind"]))
    return frozenset(terms)


def _encloses(c: Node, n: Node) -> bool:
    if not (c.y - TOL <= n.y0 and n.y1 <= c.y + c.h + TOL):
        return False
    if c.x - TOL <= n.e0 and n.e1 <= c.x + c.w + TOL:
        return True
    # A piece that pokes slightly past the container edge (a 3-slice bar whose cap overlaps the
    # panel border) still belongs to it, or it would get a different map than its other caps.
    over = max(0.0, c.x - n.e0) + max(0.0, n.e1 - (c.x + c.w))
    return n.w > 0 and over <= 12 and over <= 0.1 * (n.e1 - n.e0) and n.e0 > c.x - 12 \
        and n.e1 < c.x + c.w + 12


def build_tree(nodes: list[Node], scroll_nodes: dict[str, Node], root: Node,
               canvas_w: int = W, canvas_h: int = H) -> None:
    def is_backdrop(c: Node) -> bool:
        # Page backgrounds and full-width bands are not containers: their edges map to the
        # canvas edges anyway, and a separate map inside them would only split widgets that
        # straddle the band edge from their neighbours outside it.
        return (c.w >= 0.92 * canvas_w and c.h >= 0.8 * canvas_h) or (
            c.x <= 4 and c.x + c.w >= canvas_w - 4) or (
            c.x < -4 or c.x + c.w > canvas_w + 4)   # overhanging decoration, not a frame

    containers = [n for n in nodes if n.container and not is_backdrop(n)]
    order = {id(n): i for i, n in enumerate(nodes)}
    terms = {id(n): n.terms if n.terms is not None else gate_terms(n.obj) for n in nodes}
    for n in nodes:
        best: Node | None = None
        best_key: tuple = ()
        for c in containers:
            if c is n or c.scroll != n.scroll or not terms[id(c)] <= terms[id(n)]:
                continue
            if order[id(c)] > order[id(n)]:
                continue    # drawn on top of n: an overlay / frame, not its container
            if c.area < n.area or (c.area == n.area and order[id(c)] > order[id(n)]):
                continue
            if c.area == n.area and (c.x, c.y, c.w, c.h) != (n.x, n.y, n.w, n.h):
                continue
            if not _encloses(c, n):
                continue
            # most specific gate first (a gated panel's own widgets belong to it, not to an
            # ungated sprite that happens to sit under them), then the tightest box
            key = (-len(terms[id(c)]), c.area, order[id(c)])
            if best is None or key < best_key:
                best, best_key = c, key
        if best is None and n.scroll and n.scroll in scroll_nodes:
            best = scroll_nodes[n.scroll]
        n.parent = best or root
        n.parent.children.append(n)
    for s in scroll_nodes.values():
        best = None
        st = gate_terms(s.obj)
        for c in containers:
            if c.scroll is not None or c.area <= s.area or not _encloses(c, s) or not terms[id(c)] <= st:
                continue
            if best is None or c.area < best.area:
                best = c
        s.parent = best or root
        s.parent.children.append(s)
    # A container exactly covered by a rigid child of the same rect is rigid too (a picture with
    # a same-size frame / hit rect must not split).
    for n in nodes:
        for k in n.children:
            if (k.x, k.y, k.w, k.h) == (n.x, n.y, n.w, n.h) and k.cost > n.cost:
                n.cost = k.cost
    _make_row_families([root] + nodes + list(scroll_nodes.values()))
    # A container with an x_bind child: that child's travel is in 8:7 px, keep the track rigid.
    # A track (slider, timeline, gauge) with an x_bind marker: the marker travels in 8:7 px, so
    # keep the track rigid. Big panels that merely contain a moving cursor still widen.
    for n in nodes + list(scroll_nodes.values()):
        if n.cost < HARD and n.w < 0.5 * canvas_w and any(
                k.obj is not None and k.obj.get("x_bind") and k.kind == "widget" and not k.text
                for k in n.children):
            n.cost = HARD


# ---- piecewise map -----------------------------------------------------------------------------
class PMap:
    """Monotone piecewise-linear map. `xs` may repeat a point (a jump: virtual margin)."""

    def __init__(self, xs: list[float], ys: list[float]):
        self.xs, self.ys = xs, ys

    def _eval(self, x: float, right: bool) -> float:
        xs, ys = self.xs, self.ys
        if x < xs[0] or (x == xs[0] and not right):
            return ys[0] + (x - xs[0])
        if x > xs[-1] or (x == xs[-1] and right):
            return ys[-1] + (x - xs[-1])
        # last index i with xs[i] <= x (right) / first index with xs[i] >= x (left)
        if right:
            i = max(j for j in range(len(xs)) if xs[j] <= x)
            if i == len(xs) - 1:
                return ys[i]
            a, b = xs[i], xs[i + 1]
            return ys[i] if b == a else ys[i] + (x - a) * (ys[i + 1] - ys[i]) / (b - a)
        i = min(j for j in range(len(xs)) if xs[j] >= x)
        if i == 0:
            return ys[0]
        a, b = xs[i - 1], xs[i]
        return ys[i] if b == a else ys[i - 1] + (x - a) * (ys[i] - ys[i - 1]) / (b - a)

    def lo(self, x: float) -> float:
        return self._eval(x, False)

    def hi(self, x: float) -> float:
        return self._eval(x, True)

    def __call__(self, x: float) -> float:
        return (self.lo(x) + self.hi(x)) / 2.0

    def rigid_shift(self, a: float, b: float) -> float | None:
        """Shift of a rigid extent [a, b] if the map has slope 1 across it, else None."""
        s0 = self.hi(a) - a
        s1 = self.lo(b) - b
        return s0 if abs(s1 - s0) < 0.5 else None


# x_bind names used as slide offsets on the current page (some widget has a real rect x): their
# widgets are laid out by their rect and move as one block. Other binds give absolute positions.
_REL_BINDS: set[str] = set()
# Absolute x_bind markers of the current page: (scroll, y0, y1), y range None when y_bind moves
# them too. A run of cells they can be drawn over must not spread (the module places them in
# 8:7 px over the 8:7 cells).
_ABS_MARKERS: list[tuple[Any, float | None, float | None, int, int]] = []


def _multiple(v: float, units: tuple[float, ...]) -> bool:
    return any(u > 8 and any(abs(v - k * u) <= 6 for k in range(1, 10)) for u in units)


def _marker_over(sid: Any, y0: float, y1: float, cw: float, ch: float, pitch: float) -> bool:
    """A cursor / item sprite the module places on these cells: same scroll, may reach their
    rows, and sized in whole cells (w a multiple of the cell width or pitch, h of the height)."""
    for ms, my0, my1, mw, mh in _ABS_MARKERS:
        if ms != sid:
            continue
        if my0 is not None and min(my1, y1) - max(my0, y0) <= 0:
            continue
        if _multiple(mw, (cw, pitch)) and _multiple(mh, (ch,)):
            return True
    return False


def relative_binds(widgets: list[dict[str, Any]], canvas_w: int = W) -> set[str]:
    """Binds used as a slide offset by a compact block (a sliding side panel and its buttons):
    some member has a real rect x and all members fit in half the canvas width. Cursors spread
    over a whole grid stay markers (they follow their host panel)."""
    ext: dict[str, list[float]] = {}
    rel = set()
    for w in widgets:
        xb = w.get("x_bind")
        r = w.get("rect") or [0, 0, 0, 0]
        if not xb:
            continue
        e = ext.setdefault(str(xb), [r[0], r[0] + r[2]])
        e[0] = min(e[0], r[0])
        e[1] = max(e[1], r[0] + r[2])
        if abs(r[0]) > 16:
            rel.add(str(xb))
    return {b for b in rel if ext[b][1] - ext[b][0] < 0.5 * canvas_w}


def _is_floating(k: "Node", span: float) -> bool:
    """A wide widget placed by x_bind (a pannable map / strip): it neither constrains nor
    contains the layout; it keeps its size and moves with the container centre."""
    return (k.kind == "widget" and k.obj is not None and bool(k.obj.get("x_bind"))
            and k.w >= 0.5 * max(span, 1))


def _is_marker(k: "Node", span: float) -> bool:
    """A narrow widget positioned by x_bind (a marker / sprite drawn at rect.x + module value)."""
    # Only absolutely placed markers (rect x ~ 0: the module supplies the screen position).
    # A bound widget with a real rect x is an offset from that anchor and moves with it.
    return (k.kind == "widget" and k.obj is not None and bool(k.obj.get("x_bind"))
            and k.w < 0.5 * max(span, 1) and str(k.obj.get("x_bind")) not in _REL_BINDS)


def solve_map(o0: float, o1: float, n0: float, n1: float, kids: Iterable[Node]) -> tuple[PMap, int]:
    extra = (n1 - n0) - (o1 - o0)
    kids = list(kids)
    span = o1 - o0
    # Widgets placed by x_bind get their x from the module (8:7 px) and constrain nothing here;
    # a stretchable child spanning the whole container (a backdrop) does not cover a margin.
    cons = [k for k in kids if not _is_marker(k, span) and not _is_floating(k, span)]
    cover = [k for k in cons if not (k.cost < HARD and k.e0 <= o0 + 4 and k.e1 >= o1 - 4 and span > 0)]
    if o1 - o0 <= 0:
        mid = (n0 + n1) / 2.0 - (o0 + o1) / 2.0
        return PMap([o0, o1], [o0 + mid, o1 + mid]), FREE
    pts = {o0, o1}
    for k in cons:
        for e in (k.e0, k.e1):
            if o0 < e < o1:
                pts.add(e)
    xs = sorted(pts)
    ivs = []
    for a, b in zip(xs, xs[1:]):
        cov = [k.cost for k in cover if k.e0 <= a + 1e-6 and k.e1 >= b - 1e-6]
        margin = not cov and (a == o0 or b == o1)
        cost = max(cov) if cov else (MARGIN if margin else FREE)
        ivs.append((a, b, cost, margin))
    # Lowest cost level whose intervals are long enough to take the extra width without a
    # steep slope (at most ~2x); thin slivers of free space alone would make visible gaps.
    level = FREE
    for lv in sorted({c for _, _, c, _ in ivs}):
        level = lv
        if lv >= HARD or sum(b - a for a, b, c, _ in ivs if c <= lv) >= extra:
            break
    if level >= HARD and any(c < HARD for _, _, c, _ in ivs):
        level = max(c for _, _, c, _ in ivs if c < HARD)
    if level >= HARD:
        # Everything is rigid: keep it tight and centred; the extra goes to two virtual margins.
        xs2 = [o0] + xs + [o1]
        ys2 = [n0, n0 + extra / 2.0]
        for a, b, _, _ in ivs:
            ys2.append(ys2[-1] + (b - a))
        ys2.append(n1)
        return PMap(xs2, ys2), level
    # Free gaps and stretchable widgets take the extra first; soft (picture) intervals and
    # margins take a smaller share so art distorts as little as possible.
    share = {FREE: 1.0, SOFT: 0.35, MARGIN: 0.5}
    weights = [(b - a) * share.get(c, 1.0) if c <= level else 0.0 for a, b, c, m in ivs]
    total = sum(weights)
    if total <= 0:
        weights = [b - a for a, b, _, _ in ivs]
        total = sum(weights) or 1.0
    ys = [n0]
    for (a, b, _, _), wt in zip(ivs, weights):
        ys.append(ys[-1] + (b - a) + extra * wt / total)
    ys[-1] = n1
    return PMap(xs, ys), level


# ---- layout ------------------------------------------------------------------------------------
def _relation_ok(k: Node, a: float, b: float, sibs: list[Node], new_ext: dict[int, tuple[float, float]]) -> bool:
    """Moving k's extent to (a, b) keeps every vertically overlapping sibling's relation."""
    for s in sibs:
        if s is k or s.y1 <= k.y0 or s.y0 >= k.y1:
            continue
        sa, sb = new_ext[id(s)]
        if s.e1 <= k.e0 + 0.5:                     # s left of k
            if sb > a + 0.5 + max(0.0, s.e1 - k.e0):
                return False
            if abs(s.e1 - k.e0) <= 2 and abs(sb - a) > 2:
                return False                       # touching pair must keep touching
        elif s.e0 >= k.e1 - 0.5:                   # s right of k
            if sa < b - 0.5 - max(0.0, k.e1 - s.e0):
                return False
            if abs(s.e0 - k.e1) <= 2 and abs(sa - b) > 2:
                return False
        elif s.e0 <= k.e0 and k.e1 <= s.e1:        # s encloses k
            if not (sa - 1 <= a and b <= sb + 1):
                return False
        elif k.e0 <= s.e0 and s.e1 <= k.e1:        # k encloses s
            if not (a - 1 <= sa and sb <= b + 1):
                return False
    return True


def layout(node: Node, n0: float, n1: float) -> None:
    node.span = (n0, n1)
    o0, o1 = (node.x, node.x + node.w) if node.kind != "root" else (0, node.w)
    if node.kind == "family":
        _layout_family(node, n0, n1)
        return
    if not node.children:
        return
    if node.kind == "scroll" and any(k.e1 > o1 + 8 or k.e0 < o0 - 8 for k in node.children):
        # Content wider than the viewport (a horizontally scrolling strip): the viewport widens
        # to show more of it; the content keeps its place relative to the viewport's left edge.
        for k in node.children:
            _place_rigid(k, n0 - o0)
        return
    if node.cost >= SOFT and node.kind != "root" and abs((n1 - n0) - (o1 - o0)) < 0.5:
        shift = n0 - o0
        for k in node.children:
            _place_rigid(k, shift)
        return
    # One map for all children, whatever their gates: overlays that are never on screen together
    # still constrain each other a little, but anything that may be visible together stays
    # consistent (no overlap, no split between a panel and the button drawn on it).
    _layout_group(node, node.children, o0, o1, n0, n1)


def _alone_in_row(k: Node, kids: list[Node], o0: float, o1: float) -> bool:
    """A wide (>= 60% of the container) child that no sibling overlaps vertically (full-width
    stretchable siblings -- backdrops, bands -- widen edge to edge anyway and do not count)."""
    span = o1 - o0
    if k.w < 0.6 * span or k.h < 24:
        return False
    for s in kids:
        if s is k or _is_marker(s, span):
            continue
        if s.cost < HARD and s.e0 <= o0 + 4 and s.e1 >= o1 - 4:
            continue
        if min(s.y1, k.y1) - max(s.y0, k.y0) > 2:
            return False
    return True


def _marker_groups(kids: list[Node], span: float) -> list[list[Node]]:
    """Markers (x_bind) that may sit over any of several horizontally separate panels sharing
    their gate: those panels, the markers and whatever sits on the panels must move as one block
    (the module places the markers in 8:7 px)."""
    groups: list[list[Node]] = []
    seen: set[str] = set()
    for k in kids:
        if not _is_marker(k, span):
            continue
        nb = k.obj.get("need_bind")
        if not nb or nb in seen:
            continue
        seen.add(nb)
        hosts = [s for s in kids if not _is_marker(s, span) and not s.text and s.obj is not None
                 and s.obj.get("need_bind") == nb and 0 < s.w < 0.9 * span and s.h > 0]
        apart = any(a.e1 <= b.e0 or b.e1 <= a.e0 for a in hosts for b in hosts)
        if not apart:
            continue
        group = [s for s in kids if s.obj is not None and s.obj.get("need_bind") == nb
                 and (s in hosts or _is_marker(s, span) or s.text)]
        group += [s for s in kids if s not in group and not _is_marker(s, span) and any(
            f.x <= (s.e0 + s.e1) / 2.0 <= f.x + f.w and f.y <= s.y + s.h / 2.0 <= f.y + f.h
            and s.e1 - s.e0 <= f.w + 40 for f in hosts)]
        groups.append(group)
    return groups


def _clusters(kids: list[Node], lo, hi) -> list[list[Node]]:
    """Split kids into groups whose [lo, hi) ranges overlap or touch (transitively)."""
    items = sorted(kids, key=lo)
    out: list[list[Node]] = []
    end = None
    for k in items:
        if out and end is not None and lo(k) <= end + 2:
            out[-1].append(k)
            end = max(end, hi(k))
        else:
            out.append([k])
            end = hi(k)
    return out


def _poor_fit(kids: list[Node], o0: float, o1: float, n0: float, n1: float) -> bool:
    gm, level = solve_map(o0, o1, n0, n1, kids)
    if level >= HARD:
        return True
    extra_ = (n1 - n0) - (o1 - o0)
    # Any visibility state whose content spans most of the box must gain most of the extra.
    for members in _gate_sets(kids):
        body_ = [k for k in members if not _is_marker(k, o1 - o0) and not _is_floating(k, o1 - o0)
                 and not k.text and not (k.cost < HARD and k.e1 - k.e0 >= 0.9 * (o1 - o0))]
        if not body_:
            continue
        lo_, hi_ = min(k.e0 for k in body_), max(k.e1 for k in body_)
        lo_, hi_ = max(lo_, o0), min(hi_, o1)
        if hi_ - lo_ >= 0.7 * (o1 - o0) and (gm(hi_) - gm(lo_)) - (hi_ - lo_) < 0.5 * extra_:
            return True
    extra0 = (n1 - n0) - (o1 - o0)
    if level < MARGIN:
        # Thin slivers taking all the extra (a stripe of free space beside rigid content) would
        # only open a gap; widths that grow more than ~4x mean the content is not filling.
        grow = [((yb - ya) - (b - a), b - a) for a, b, ya, yb in zip(gm.xs, gm.xs[1:], gm.ys, gm.ys[1:])]
        recv = sum(w for e, w in grow if e > 0.5)
        return recv < 0.25 * extra0
    # Margins only: fine when the extra is shared by both sides, poor when one side takes it
    # all (the content would just slide over).
    extra = (n1 - n0) - (o1 - o0)
    mid = (o0 + o1) / 2.0
    left = sum((yb - ya) - (b - a) for a, b, ya, yb in zip(gm.xs, gm.xs[1:], gm.ys, gm.ys[1:])
               if (a + b) / 2.0 < mid)
    if max(left, extra - left) > 0.85 * extra:
        return True
    # Both margins grow: poor when the content gains nothing although it spans most of the box.
    body = [k for k in kids if not _is_marker(k, o1 - o0) and not _is_floating(k, o1 - o0)
            and not (k.cost < HARD and k.e1 - k.e0 >= 0.9 * (o1 - o0))]
    if not body:
        return False
    lo = min(k.e0 for k in body)
    hi = max(k.e1 for k in body)
    return (hi - lo) >= 0.7 * (o1 - o0) and (gm(hi) - gm(lo)) - (hi - lo) < 0.25 * extra


def _terms_of(k: Node) -> frozenset[str]:
    return k.terms if k.terms is not None else gate_terms(k.obj)


def _walk(nodes: list[Node]):
    for n in nodes:
        yield n
        yield from _walk(n.children)


def _snapshot(nodes: list[Node]) -> list[tuple[Node, float, Any, Any]]:
    return [(n, n.shift, n.span, dict(n.grid) if n.grid else None) for n in _walk(nodes)]


def _restore(saved: list[tuple[Node, float, Any, Any]]) -> None:
    for n, sh, sp, gd in saved:
        n.shift, n.span = sh, sp
        if gd is not None:
            n.grid = gd


def _new_x(k: Node) -> tuple[float, float]:
    if k.kind in ("widget", "scroll"):
        r = node_new_rect(k)
        return r[0] + (k.e0 - k.x), r[0] + r[2] + (k.e1 - k.x - k.w)
    if k.span is not None:
        return k.span[0] + (k.e0 - k.x), k.span[1] + (k.e1 - k.x - k.w)
    return k.e0 + k.shift, k.e1 + k.shift


def _relations_kept(always: list[Node], gated: list[Node]) -> bool:
    """Widgets that are always visible against gated ones laid out with another map: whatever
    contained / sat beside / sat apart from each other in 8:7 must still do so."""
    for u in always:
        if u.text or u.e1 - u.e0 < 24:
            continue
        ua, ub = _new_x(u)
        for v in gated:
            if v.text or v.e1 - v.e0 < 24 or min(u.y1, v.y1) - max(u.y0, v.y0) <= 0:
                continue
            va, vb = _new_x(v)
            if u.e0 - 1 <= v.e0 and v.e1 <= u.e1 + 1:
                if not (ua - 2 <= va and vb <= ub + 2):
                    return False
            elif v.e0 - 1 <= u.e0 and u.e1 <= v.e1 + 1:
                if not (va - 2 <= ua and ub <= vb + 2):
                    return False
            elif u.e1 <= v.e0 + 1:
                if ub > va + 2:
                    return False
            elif v.e1 <= u.e0 + 1:
                if vb > ua + 2:
                    return False
    return True


def _gate_sets(kids: list[Node]) -> list[list[Node]]:
    """Partition kids by visibility: kids whose gate-term sets nest (one a subset of the other)
    share a group; ungated kids form their own group. One group means no split."""
    def terms(k: Node) -> frozenset[str]:
        if k.terms is not None:
            return k.terms
        return gate_terms(k.obj)

    keys = sorted({terms(k) for k in kids if terms(k)}, key=len)
    parent = {key: key for key in keys}

    def find(x):
        while parent[x] != x:
            parent[x] = parent[parent[x]]
            x = parent[x]
        return x

    for i, a in enumerate(keys):
        for b in keys[i + 1:]:
            if a <= b or b <= a:
                parent[find(b)] = find(a)
    groups: dict[Any, list[Node]] = {}
    for k in kids:
        t = terms(k)
        groups.setdefault(find(t) if t else None, []).append(k)
    return list(groups.values())


def _xy_split(node: Node, kids: list[Node], o0: float, o1: float, n0: float, n1: float) -> bool:
    """Fallback when one map cannot place the extra width (rigid pieces in different rows cover
    the whole span): lay out vertically separate bands independently, and inside a band, the
    horizontally separate columns as stretchable groups. Returns False when nothing splits."""
    flow = [k for k in kids if not _is_marker(k, o1 - o0) and not _is_floating(k, o1 - o0)
            and not (k.cost < HARD and k.e1 - k.e0 >= 0.9 * (o1 - o0))]
    if len(flow) < 2:
        return False
    # Mutually exclusive states (different gates) never show together: give each its own map.
    gsets = _gate_sets(kids)
    if len(gsets) > 1:
        saved = _snapshot(kids)
        for gi, members in enumerate(gsets):
            grp = Node("group", None, -1, int(o0), 0, int(o1 - o0), 1, o0, o1, 0, 1, FREE,
                       node.scroll, container=True)
            grp.children = members
            _layout_group(grp, members, o0, o1, n0, n1)
        always = [k for k in next((g_ for g_ in gsets if not _terms_of(g_[0])), [])
                  if k.obj is not None or not any(gate_terms(c.obj) for c in _walk(k.children) if c.obj)]
        if always and not _relations_kept(always, [k for k in kids if _terms_of(k)]):
            _restore(saved)
        else:
            return True
    bands = _clusters(flow, lambda k: k.y0, lambda k: k.y1)
    if len(bands) > 1:
        for band in bands:
            grp = Node("group", None, -1, int(o0), int(min(k.y0 for k in band)), int(o1 - o0),
                       1, o0, o1, 0, 1, FREE, node.scroll, container=True)
            grp.children = band + [k for k in kids if k not in flow and band is bands[0]]
            _layout_group(grp, grp.children, o0, o1, n0, n1)
        return True
    cols = _clusters(flow, lambda k: k.e0, lambda k: k.e1)
    if len(cols) > 1:
        vnodes = []
        for col in cols:
            c0 = min(k.e0 for k in col)
            c1 = max(k.e1 for k in col)
            y0 = min(k.y0 for k in col)
            y1 = max(k.y1 for k in col)
            v = Node("group", None, -1, int(c0), int(y0), int(round(c1)) - int(c0), int(y1 - y0),
                     int(c0), int(round(c1)), y0, y1, FREE, node.scroll, container=True)
            v.children = col
            vnodes.append(v)
        rest = [k for k in kids if k not in flow]
        grp = Node("group", None, -1, int(o0), 0, int(o1 - o0), 1, o0, o1, 0, 1, FREE, node.scroll,
                   container=True)
        grp.children = vnodes + rest
        _layout_group(grp, grp.children, o0, o1, n0, n1, allow_split=False)
        return True
    return False


def _proportional(kids: list[Node], o0: float, o1: float, n0: float, n1: float) -> None:
    """Last resort when rigid pieces interleave across the whole span: fixed-size pieces keep
    their size and move their centre (text: anchor) proportionally; stretchable pieces scale
    their edges and then re-touch the fixed neighbours they touched in 8:7. Centres only move
    apart, so nothing overlaps."""
    sc = (n1 - n0) / (o1 - o0) if o1 > o0 else 1.0

    def p(x: float) -> float:
        return n0 + (x - o0) * sc

    plan: dict[int, tuple[str, float, float]] = {}
    for k in kids:
        if _is_marker(k, o1 - o0) or _is_floating(k, o1 - o0):
            c = (o0 + o1) / 2.0
            plan[id(k)] = ("rigid", p(c) - c, 0.0)
        elif k.text and not k.wrap:
            plan[id(k)] = ("rigid", p(k.x) - k.x, 0.0)
        elif k.wrap:
            plan[id(k)] = ("wrap", p(k.e0), p(k.e1))
        elif k.cost < HARD:
            plan[id(k)] = ("box", p(k.x), p(k.x + k.w))
        else:
            c = (k.e0 + k.e1) / 2.0
            plan[id(k)] = ("rigid", p(c) - c, 0.0)
    rigid = [k for k in kids if plan[id(k)][0] == "rigid" and not k.text]
    for k in kids:
        kind, a, b = plan[id(k)]
        if kind != "box":
            continue
        for r in rigid:
            if min(r.y1, k.y1) - max(r.y0, k.y0) <= 0:
                continue
            sh = plan[id(r)][1]
            if abs(r.e1 - k.x) <= 1:
                a = min(a, r.e1 + sh)
            if abs(k.x + k.w - r.e0) <= 1:
                b = max(b, r.e0 + sh)
        plan[id(k)] = (kind, a, b)
    for k in kids:
        kind, a, b = plan[id(k)]
        if kind == "box":
            k.shift = a - k.x
            layout(k, a, b)
        elif kind == "wrap":
            k.span = (a, b)
            k.shift = 0.0
        else:
            _place_rigid(k, a)


def _layout_group(node: Node, kids: list[Node], o0: float, o1: float, n0: float, n1: float,
                  allow_split: bool = True) -> None:
    span = o1 - o0
    if allow_split and node.kind != "scroll" and (n1 - n0) - span > 0.5 and _poor_fit(kids, o0, o1, n0, n1):
        if _xy_split(node, kids, o0, o1, n0, n1):
            return
        if len(kids) >= 2:
            _proportional(kids, o0, o1, n0, n1)
            return
    groups = _marker_groups(kids, span)
    taken = {id(x) for grp in groups for x in grp}
    by_bind: dict[str, list[Node]] = {}
    for k in kids:
        if (k.kind == "widget" and k.obj is not None and k.obj.get("x_bind") and id(k) not in taken
                and str(k.obj["x_bind"]) in _REL_BINDS and not _is_floating(k, span)):
            by_bind.setdefault(str(k.obj["x_bind"]), []).append(k)
    groups += [g_ for g_ in by_bind.values() if len(g_) >= 2]
    grouped: dict[int, tuple[float, float]] = {}
    virtual = []
    for grp in groups:
        solid = [s for s in grp if not _is_marker(s, span)]
        g0, g1 = min(s.e0 for s in solid), max(s.e1 for s in solid)
        virtual.append(Node("widget", None, -1, int(g0), 0, int(g1 - g0), 1, g0, g1, 0, 1, HARD, None))
        for s in grp:
            grouped[id(s)] = (g0, g1)
    g, level = solve_map(o0, o1, n0, n1, kids + virtual)
    pc_old = (o0 + o1) / 2.0
    pc_new = (n0 + n1) / 2.0
    # pass 1: mapped extents
    plan: dict[int, tuple[str, float, float]] = {}
    new_ext: dict[int, tuple[float, float]] = {}
    xb_shift = g(pc_old) - pc_old
    for k in kids:
        stretch = k.cost == FREE or (k.cost == SOFT and SOFT <= level < HARD)
        if k.cost == SOFT and k.w >= (o1 - o0) - 8 and node.kind != "root":
            stretch = True      # a face filling its widening frame (shadow + face 3-piece bars)
        if id(k) in grouped:
            g0, g1 = grouped[id(k)]
            rs = g.rigid_shift(g0, g1)
            d = rs if rs is not None else (g(g0) + g(g1)) / 2.0 - (g0 + g1) / 2.0
            plan[id(k)] = ("rigid", d, 0.0)
            new_ext[id(k)] = (k.e0 + d, k.e1 + d)
        elif _is_floating(k, o1 - o0):
            plan[id(k)] = ("rigid", xb_shift, 0.0)
            new_ext[id(k)] = (k.e0 + xb_shift, k.e1 + xb_shift)
        elif _is_marker(k, o1 - o0):
            # drawn at rect.x + module value: every bound widget of the container moves as one
            plan[id(k)] = ("rigid", xb_shift, 0.0)
            new_ext[id(k)] = (k.e0 + xb_shift, k.e1 + xb_shift)
        elif stretch and not k.text and _alone_in_row(k, kids, o0, o1):
            # a wide panel with nothing beside it: dock both edges to the container's new edges
            a, b = n0 + (k.x - o0), n1 - (o1 - (k.x + k.w))
            plan[id(k)] = ("box", a, b)
            new_ext[id(k)] = (a + (k.e0 - k.x), b + (k.e1 - k.x - k.w))
        elif stretch and not k.text:
            a, b = g.lo(k.x), g.hi(k.x + k.w)
            plan[id(k)] = ("box", a, b)
            new_ext[id(k)] = (a + (k.e0 - k.x), b + (k.e1 - k.x - k.w))
        elif stretch and k.wrap:
            a, b = g.hi(k.e0), g.lo(k.e1)
            plan[id(k)] = ("wrap", a, b)
            new_ext[id(k)] = (a, b)
        else:
            rs = g.rigid_shift(k.e0, k.e1)
            if rs is not None:
                shift = rs
            elif k.text:
                shift = g.hi(k.x) - k.x
            else:
                shift = (g.hi(k.e0) + g.lo(k.e1)) / 2.0 - (k.e0 + k.e1) / 2.0
            plan[id(k)] = ("rigid", shift, 0.0)
            new_ext[id(k)] = (k.e0 + shift, k.e1 + shift)
    # markers ride on the panel they are drawn over: the largest sibling sharing their need_bind
    # moves its centre by d -> markers move by d (else the container centre's shift).
    for k in kids:
        if not _is_marker(k, o1 - o0) or id(k) in grouped:
            continue
        nb = k.obj.get("need_bind")
        hosts = [s for s in kids if s is not k and not _is_marker(s, o1 - o0) and not s.text
                 and nb and s.obj is not None and s.obj.get("need_bind") == nb]
        if hosts:
            h = max(hosts, key=lambda s: s.w * s.h)
            a, b = new_ext[id(h)]
            d = (a + b) / 2.0 - (h.e0 + h.e1) / 2.0
            plan[id(k)] = ("rigid", d, 0.0)
            new_ext[id(k)] = (k.e0 + d, k.e1 + d)
    # pass 2: keep children that were centred in the container centred, when no sibling objects
    if node.kind != "scroll":
        for k in kids:
            if _is_marker(k, o1 - o0) or id(k) in grouped:
                continue
            anchor = k.x if k.text else (k.e0 + k.e1) / 2.0
            if abs(anchor - pc_old) > 3 or (o1 - o0) <= (k.e1 - k.e0) + 8:
                continue
            a, b = new_ext[id(k)]
            d = pc_new - (pc_old + (a + b) / 2.0 - anchor) if k.text else pc_new - (a + b) / 2.0
            if abs(d) < 0.5:
                continue
            if _relation_ok(k, a + d, b + d, kids, new_ext):
                new_ext[id(k)] = (a + d, b + d)
                kind, p, q = plan[id(k)]
                plan[id(k)] = (kind, p + d, q + d) if kind != "rigid" else (kind, p + d, 0.0)
    # pass 3: commit
    for k in kids:
        kind, p, q = plan[id(k)]
        if kind == "box":
            k.shift = p - k.x
            layout(k, p, q)
        elif kind == "wrap":
            k.span = (p, q)
            k.shift = 0.0
        else:
            _place_rigid(k, p)


def _markers_follow_rigid_runs(nodes: list[Node], root: Node) -> None:
    """Module-placed markers sized in whole cells of a rigid run (cursor, item sprites) take that
    run's shift, so they still land on the cells they were computed for."""
    runs = [f for f in _walk([root]) if f.kind == "family" and f.cost >= HARD and f.grid]
    if not runs:
        return
    for n in nodes:
        w = n.obj
        if n.kind != "widget" or not w or not w.get("x_bind"):
            continue
        if str(w["x_bind"]) in _REL_BINDS:
            continue
        mine = [f for f in runs if f.scroll == n.scroll and f.children
                and (w.get("y_bind") or min(f.y1, n.y1) - max(f.y0, n.y0) > 0)]
        shifts = {round(f.children[0].shift) for f in mine}
        if mine and max(shifts) - min(shifts) <= 1:
            _place_rigid(n, mine[0].children[0].shift)


def _make_row_families(parents: list[Node]) -> None:
    """Runs of >= 3 same-size siblings in a row (or a slanted row) with a constant pitch no wider than 1.3x their
    width (cards, slots, cells drawn one by one) become a row family: their slots widen evenly
    instead of the whole run moving as one rigid block."""
    for par in parents:
        kids = [k for k in par.children if k.kind == "widget" and not k.text and k.w > 0 and k.h > 0
                and not (k.obj or {}).get("x_bind")]
        by_shape: dict[tuple, list[Node]] = {}
        for k in kids:
            by_shape.setdefault((k.w, k.h, k.scroll), []).append(k)
        for (w, h, sid), run in by_shape.items():
            run.sort(key=lambda k: (k.x, k.y))
            # chain each cell to its right neighbour (same row, or a slanted row with a constant
            # y step), then split the chains into maximal regular runs (constant dx and dy)
            succ: dict[int, Node] = {}
            used: set[int] = set()
            for k in run:
                cands = [o for o in run if 0 < o.x - k.x <= 1.3 * w and abs(o.y - k.y) < h / 2.0
                         and id(o) not in used]
                if cands:
                    o = min(cands, key=lambda o: (abs(o.y - k.y) > 2, o.x - k.x, abs(o.y - k.y)))
                    succ[id(k)] = o
                    used.add(id(o))
            seqs: list[list[Node]] = []
            for k in run:
                if id(k) in used:
                    continue
                chain = [k]
                while id(chain[-1]) in succ:
                    chain.append(succ[id(chain[-1])])
                cur = [chain[0]]
                for o in chain[1:]:
                    if len(cur) < 2 or (abs((o.x - cur[-1].x) - (cur[1].x - cur[0].x)) <= 2
                                        and abs((o.y - cur[-1].y) - (cur[1].y - cur[0].y)) <= 2):
                        cur.append(o)
                    else:
                        seqs.append(cur)
                        cur = [o]
                seqs.append(cur)
            for seq in seqs:
                if len(seq) < 3:
                    continue
                pitch = (seq[-1].x - seq[0].x) / (len(seq) - 1)
                rigid = _marker_over(sid, min(k.y0 for k in seq), max(k.y1 for k in seq), w, h, pitch)
                x0, x1 = seq[0].x, seq[-1].x + w
                e0 = min(k.e0 for k in seq)
                e1 = max(k.e1 for k in seq)
                y0 = min(k.y0 for k in seq)
                y1 = max(k.y1 for k in seq)
                fam = Node("family", None, -1, x0, int(y0), x1 - x0, int(y1 - y0), e0, e1, y0, y1,
                           HARD if rigid else FREE, sid, container=False,
                           grid={"row": True, "pitch0": pitch, "ncols": len(seq), "w": w,
                                 "card": all(k.cost < HARD for k in seq)})
                # dividers / spacers in the gaps between cells travel with their gap
                gap = pitch - w
                gaps: list[tuple[Node, int, float]] = []
                if gap > 0:
                    for o in par.children:
                        if o in seq or o.kind != "widget" or o.text or o.children:
                            continue
                        if o.y0 < y0 - 2 or o.y1 > y1 + 2:
                            continue
                        for i in range(len(seq) - 1):
                            g0 = seq[i].x + w
                            if g0 - 2 <= o.e0 and o.e1 <= g0 + gap + 2 and o.e1 - o.e0 <= gap + 4:
                                rel = ((o.e0 + o.e1) / 2.0 - g0) / gap
                                gaps.append((o, i, rel))
                                break
                        else:
                            # a divider just outside either end follows that end's cell
                            if seq[0].x - gap - 2 <= o.e0 and o.e1 <= seq[0].x + 1:
                                gaps.append((o, -1, 0.0))
                            elif seq[-1].x + w - 1 <= o.e0 and o.e1 <= seq[-1].x + w + gap + 2:
                                gaps.append((o, len(seq), 0.0))
                if rigid:
                    # end caps / frame pieces touching the run travel with it
                    for o in par.children:
                        if o in seq or o.kind != "widget" or o.text or o.e1 - o.e0 > 3 * w:
                            continue
                        if any(o is g[0] for g in gaps) or o.y0 < y0 - 2 or o.y1 > y1 + 2:
                            continue
                        if abs(o.e1 - seq[0].e0) <= 2 or abs(o.e0 - seq[-1].e1) <= 2:
                            gaps.append((o, -1, 0.0))
                fam.grid["gaps"] = gaps
                pos = min(par.children.index(k) for k in seq)
                for k in seq + [g[0] for g in gaps]:
                    par.children.remove(k)
                    k.parent = fam
                fam.children = seq + ([g[0] for g in gaps] if rigid else [])
                fam.parent = par
                par.children.insert(pos, fam)


def _layout_family(fam: Node, n0: float, n1: float) -> None:
    """A grid family (horizontal repeats sharing one pitch and column count) widened to
    [n0, n1]: every column slot grows by the same amount. A card filling its column widens with
    the slot (its contents laid out inside it); otherwise the column content is centred in the
    wider slot. The new pitch is stored for the wide-only twins."""
    gd = fam.grid
    assert gd is not None
    if gd.get("row"):
        n = gd["ncols"]
        extra = max(0.0, (n1 - n0) - (fam.e1 - fam.e0))
        base = n0 + (fam.x - fam.e0)
        spans = []
        cells = fam.children[:n]
        for i, k in enumerate(cells):
            if gd["card"]:
                d = extra / n            # every slot (card) widens
                left = base + i * (gd["pitch0"] + d)
                if d > 0:
                    layout(k, left, left + gd["w"] + d)
                    k.shift = left - k.x
                else:
                    _place_rigid(k, left - k.x)
                spans.append((left, left + gd["w"] + d))
            else:
                d = extra / (n - 1)      # fixed cells: the ends stay, the gaps widen
                left = base + i * (gd["pitch0"] + d)
                _place_rigid(k, left - k.x)
                spans.append((left, left + gd["w"]))
        for o, i, rel in gd.get("gaps", []):
            if i < 0:
                _place_rigid(o, spans[0][0] - cells[0].x)
            elif i >= n:
                _place_rigid(o, spans[-1][1] - (cells[-1].x + cells[-1].w))
            else:
                g0, g1 = spans[i][1], spans[i + 1][0]
                _place_rigid(o, g0 + rel * (g1 - g0) - (o.e0 + o.e1) / 2.0)
        return
    col = fam.children[0]
    ncols, dx = gd["ncols"], gd["dx"]
    extra = (n1 - n0) - (fam.e1 - fam.e0)
    d = max(0.0, extra / ncols)
    if extra < 0.5:
        gd["pitch"] = dx
        _place_rigid(col, n0 - fam.e0)
        return
    gd["pitch"] = dx + d
    c0, c1 = gd["c0"], gd["c1"]
    if gd["card"]:
        layout(col, n0, n0 + (c1 - c0) + d)
    else:
        _place_rigid(col, n0 + d / 2.0 - c0)


def _place_rigid(n: Node, shift: float) -> None:
    n.shift = shift
    n.span = None
    for k in n.children:
        _place_rigid(k, shift)


# ---- result ------------------------------------------------------------------------------------
def node_new_rect(n: Node) -> list[int]:
    if n.kind == "widget" and n.wrap and n.span is not None:
        return [int(round(_wrap_anchor(n))), n.y, n.w, n.h]
    if n.span is not None and n.kind in ("widget", "scroll") and not n.text:
        a, b = n.span
        x0 = int(round(a))
        return [x0, n.y, max(n.w, int(round(b)) - x0), n.h]
    return [int(round(n.x + n.shift)), n.y, n.w, n.h]


def _wrap_anchor(n: Node) -> float:
    a, b = n.span  # type: ignore[misc]
    align = n.obj.get("align", "left")  # type: ignore[union-attr]
    if align == "center":
        return (a + b) / 2.0
    if align == "right":
        return b
    return a


def wrap_width_new(n: Node) -> int | None:
    if n.kind == "widget" and n.wrap and n.span is not None:
        a, b = n.span
        return int(round(b - a))
    return None


def _content_key(w: dict[str, Any]) -> str:
    return json.dumps((w.get("type"), w.get("text"), w.get("bind_text"), w.get("bind"), w.get("text_src"),
            w.get("text_bind"), w.get("need_bind"), w.get("hide_bind"), w.get("scroll"),
            w.get("align", "left")), sort_keys=True, default=str)


def unify_copies(nodes: list[Node], new: dict[int, list[int]]) -> None:
    """Outline / shadow copies of one label (same content, a few px apart) share one dx."""
    texts = [n for n in nodes if n.text]
    groups: dict[tuple, list[Node]] = {}
    for n in texts:
        groups.setdefault(_content_key(n.obj), []).append(n)  # type: ignore[arg-type]
    for members in groups.values():
        if len(members) < 2:
            continue
        members.sort(key=lambda m: (m.y, m.x))
        clusters: list[list[Node]] = []
        for m in members:
            for cl in clusters:
                if any(abs(m.x - o.x) <= 8 and abs(m.y - o.y) <= 8 for o in cl):
                    cl.append(m)
                    break
            else:
                clusters.append([m])
        for cl in clusters:
            if len(cl) < 2:
                continue
            main = next((m for m in cl if not m.obj.get("outline_copy")), cl[len(cl) // 2])  # type: ignore[union-attr]
            dx = new[main.idx][0] - main.x
            for m in cl:
                r = new[m.idx]
                new[m.idx] = [m.x + dx, r[1], r[2], r[3]]


def unify_slice_stacks(nodes: list[Node], new: dict[int, list[int]]) -> None:
    """Shapes drawn as stacks of thin horizontal slices (rounded / gradient highlights: rows of
    1-8 px, each a few px narrower or wider than the next) must widen as one shape: every slice
    takes the transform of the stack's biggest slice and keeps its own inset."""
    thin = [n for n in nodes if n.kind == "widget" and not n.text and n.obj is not None
            and not n.obj.get("x_bind") and 0 < n.h <= 8 and n.w > 8]
    thin.sort(key=lambda n: (n.scroll or "", n.y, n.x))
    used: set[int] = set()
    for a in thin:
        if id(a) in used:
            continue
        stack = [a]
        used.add(id(a))
        grown = True
        while grown:
            grown = False
            for b in thin:
                if id(b) in used or b.scroll != a.scroll:
                    continue
                for c in stack:
                    if not (abs(b.y - (c.y + c.h)) <= 1 or abs(c.y - (b.y + b.h)) <= 1):
                        continue
                    lo, hi = max(b.x, c.x), min(b.x + b.w, c.x + c.w)
                    if hi - lo >= 0.9 * max(b.w, c.w) and abs(b.x - c.x) <= 8 \
                            and abs((b.x + b.w) - (c.x + c.w)) <= 8:
                        stack.append(b)
                        used.add(id(b))
                        grown = True
                        break
        if len(stack) < 3:
            continue
        ref = max(stack, key=lambda n: (n.h, n.w))
        rx, _, rw, _ = new[ref.idx]
        for m in stack:
            r = new[m.idx]
            new[m.idx] = [rx + (m.x - ref.x), r[1], max(1, rw - (ref.w - m.w)), r[3]]


_NAME = re.compile(r"^@?[A-Za-z_][A-Za-z0-9_.:]*$")
_BARE = re.compile(r"^(@[A-Za-z0-9_.:]*|[A-Za-z_][A-Za-z0-9_.]*)$")
_TPL = re.compile(r"\{i(?:\+(\d+))?\}")


def _expr_name(name: str) -> str:
    return name if _BARE.match(name) else f"'{name}'"


def wide_gate(need_bind: Any, count: int = 1) -> tuple[str, list[dict[str, Any]]] | None:
    """need_bind for a wide-only twin of a widget gated by `need_bind`, plus the derived values
    it needs ([] when the twin can use @screen.canvas_alt directly). A per-instance gate
    ("x{i}.on", "x{i+12}.on") keeps its template; one derived value per instance 0..count-1.
    None: cannot be expressed."""
    if need_bind is None:
        return "@screen.canvas_alt", []
    if not isinstance(need_bind, str) or not need_bind or "'" in need_bind or any(c.isspace() for c in need_bind):
        return None
    neg = need_bind.startswith("!")
    point = need_bind[1:] if neg else need_bind
    if not point:
        return None
    gate = ("not." + point if neg else point).replace("@", "at.").replace(":", ".") + ".wide"
    tpls = list(_TPL.finditer(point))
    if "{" in _TPL.sub("", point) or "}" in _TPL.sub("", point):
        return None
    insts = range(max(1, count)) if tpls else [None]
    derived = []
    for i in insts:
        def sub(text: str) -> str:
            return text if i is None else _TPL.sub(lambda mo: str(i + int(mo.group(1) or 0)), text)
        derived.append({"name": sub(gate),
                        "expr": f"{'!' if neg else ''}{_expr_name(sub(point))} && @screen.canvas_alt"})
    return gate, derived


def tile_runs(widgets: list[dict[str, Any]], canvas_w: int = W) -> list[list[int]]:
    """Rows of identical touching pictures that overflow both canvas edges (a tiled backdrop)."""
    groups: dict[str, list[int]] = {}
    for i, w in enumerate(widgets):
        if w.get("type") != "image" or not isinstance(w.get("rect"), list) or w.get("scroll"):
            continue
        if w.get("x_bind") or w.get("repeat") or not w.get("src"):
            continue
        x, y, rw, rh = w["rect"]
        key = json.dumps([w.get("src"), y, rw, rh, w.get("need_bind"), w.get("hide_bind"),
                          w.get("hide_eq"), w.get("anim"), w.get("flip_x"), w.get("src_rect")],
                         sort_keys=True, default=str)
        groups.setdefault(key, []).append(i)
    runs = []
    for idxs in groups.values():
        idxs.sort(key=lambda i: widgets[i]["rect"][0])
        run = [idxs[0]]
        for i in idxs[1:]:
            pr = widgets[run[-1]]["rect"]
            if widgets[i]["rect"][0] == pr[0] + pr[2]:
                run.append(i)
            else:
                if len(run) >= 2:
                    runs.append(run)
                run = [i]
        if len(run) >= 2:
            runs.append(run)
    out = []
    for run in runs:
        first, last = widgets[run[0]]["rect"], widgets[run[-1]]["rect"]
        if first[0] <= 0 and last[0] + last[2] >= canvas_w:
            out.append(sorted(run))
    return out


def widen_page(page: dict[str, Any], *, canvas_w: int = W, canvas_h: int = H,
               new_w: int = W_WIDE,
               hints: Callable[[dict[str, Any], Node], None] | None = None) -> list[dict[str, Any]]:
    """Compute and store rect_alt / wrap_width_alt / scrolls[].rect_alt for one page.

    Returns the derived values the page's wide-only twins need (the caller adds them to the
    manifest's `derived` list)."""
    widgets = page.get("widgets", [])
    _REL_BINDS.clear()
    _REL_BINDS.update(relative_binds(widgets, canvas_w))
    _ABS_MARKERS.clear()
    for w in widgets:
        xb = w.get("x_bind")
        r = w.get("rect") or [0, 0, 0, 0]
        if xb and str(xb) not in _REL_BINDS and not w.get("label_bind") and w.get("type") != "label":
            if w.get("y_bind"):
                _ABS_MARKERS.append((w.get("scroll"), None, None, r[2], r[3]))
            else:
                _ABS_MARKERS.append((w.get("scroll"), r[1], r[1] + r[3], r[2], r[3]))
    runs = [r for r in tile_runs(widgets, canvas_w) if wide_gate(widgets[r[0]].get("need_bind"))]
    in_run = {i for r in runs for i in r}
    nodes = []
    for i, w in enumerate(widgets):
        r = w.get("rect")
        if not isinstance(r, list) or len(r) != 4 or i in in_run:
            continue
        if w.get("type") == "image" and 0 < r[2] <= 2 and 0 < r[3] <= 2:
            continue    # 1x1 / 2x2 preloader: never seen, keep it as it is (no rect_alt)
        nodes.append(make_widget_node(i, w))
    scroll_nodes = {s["id"]: make_scroll_node(s) for s in page.get("scrolls", [])
                    if isinstance(s.get("rect"), list) and len(s["rect"]) == 4 and "id" in s}
    nodes, families = _make_families(nodes, page, canvas_w)
    if hints:
        for n in nodes + list(scroll_nodes.values()):
            hints(page, n)
    root = Node("root", None, -1, 0, 0, canvas_w, canvas_h, 0, canvas_w, 0, canvas_h, FREE, None,
                container=True)
    build_tree(nodes, scroll_nodes, root, canvas_w, canvas_h)
    layout(root, 0, new_w)
    _markers_follow_rigid_runs(nodes + list(scroll_nodes.values()), root)

    members = [m for f in families for m in f.children[0].children]
    allw = [n for n in nodes if n.kind == "widget"] + members
    new: dict[int, list[int]] = {n.idx: node_new_rect(n) for n in allw}
    unify_copies(allw, new)
    unify_slice_stacks(allw, new)
    for n in allw:
        r = new[n.idx]
        if n.x < 0 and r[0] < n.x and r[2] > 0:
            # art hanging off the left edge never moves further out
            new[n.idx] = [n.x, r[1], max(1, r[2] - (n.x - r[0])), r[3]]
    inserts: list[tuple[int, list[dict[str, Any]]]] = []
    derived: list[dict[str, Any]] = []
    regrid: set[int] = set()
    for f in families:
        gd = f.grid
        assert gd is not None
        pitch = int(round(gd.get("pitch", gd["dx"])))
        if pitch == gd["dx"]:
            continue
        for m in f.children[0].children:
            w = m.obj
            assert w is not None
            # The twin lives off canvas in 8:7 (rect) and at its 4:3 place (rect_alt); the
            # original goes off canvas in 4:3. No gate needed; older runtimes never see the twin.
            r = w["rect"]
            t = {k: v for k, v in w.items() if k not in ("rect_alt", "wrap_width_alt", "id")}
            t["rect"] = [HIDE_X, r[1], r[2], r[3]]
            t["rect_alt"] = [int(v) for v in new[m.idx]]
            t["repeat_dx"] = pitch
            ww = wrap_width_new(m)
            if ww is not None and ww != w.get("wrap_width"):
                t["wrap_width_alt"] = ww
            inserts.append((m.idx, [t]))
            w["rect_alt"] = [HIDE_X, w["rect"][1], w["rect"][2], w["rect"][3]]
            w.pop("wrap_width_alt", None)
            regrid.add(m.idx)
    for n in allw:
        if n.idx in regrid:
            continue
        w = n.obj
        assert w is not None
        _set_alt(w, new[n.idx])
        ww = wrap_width_new(n)
        if ww is not None and ww != w.get("wrap_width"):
            w["wrap_width_alt"] = ww
        else:
            w.pop("wrap_width_alt", None)
        inline = w.get("scroll")
        if isinstance(inline, dict) and isinstance(inline.get("rect"), list):
            sr = inline["rect"]
            dx = new[n.idx][0] - n.x
            dw = new[n.idx][2] - n.w
            _set_alt(inline, [sr[0] + dx, sr[1], sr[2] + dw, sr[3]])
    for s in scroll_nodes.values():
        _set_alt(s.obj, node_new_rect(s))  # type: ignore[arg-type]

    # Tiled backdrops stay where they are; wide-only twins continue the row to the new edge.
    for run in runs:
        last = widgets[run[-1]]
        x, y, rw, rh = last["rect"]
        overhang = x + rw - canvas_w
        gate, dvs = wide_gate(last.get("need_bind"), _instances(last))  # type: ignore[misc]
        derived += [dv for dv in dvs if dv not in derived]
        for i in run:
            widgets[i].pop("rect_alt", None)
        twins = []
        nx = x + rw
        while nx < new_w + overhang:
            t = {k: v for k, v in last.items() if k not in ("rect_alt", "id")}
            t["rect"] = [nx, y, rw, rh]
            t["need_bind"] = gate
            twins.append(t)
            nx += rw
        inserts.append((run[-1], twins))
    for after, twins in sorted(inserts, key=lambda it: -it[0]):
        widgets[after + 1:after + 1] = twins
    return derived


HIDE_X = -20000   # rect_alt x of an original replaced by a wide-only twin (drawn off canvas)


def _instances(w: dict[str, Any]) -> int:
    try:
        return max(1, int(w.get("repeat", 1) or 1))
    except (TypeError, ValueError):
        return 1


def _make_families(nodes: list[Node], page: dict[str, Any], canvas_w: int) -> tuple[list[Node], list[Node]]:
    """Group horizontal repeat grids sharing scroll, pitch and column count into family nodes
    (a stretchable node holding one column node whose children are the members, instance 0)."""
    xscroll = {s.get("id") for s in page.get("scrolls", []) if "x" in str(s.get("axes", "y"))}
    groups: dict[tuple, list[Node]] = {}
    for n in nodes:
        w = n.obj
        if n.kind != "widget" or w is None or not is_hgrid(w) or (w.get("x_bind") and str(w.get("x_bind")) not in _REL_BINDS):
            continue
        dx = w.get("repeat_dx", 0)
        if not isinstance(dx, int) or dx <= 0 or n.scroll in xscroll or isinstance(w.get("scroll"), dict):
            continue
        lo, hi = repeat_span(w)
        ncols = hi // dx + 1
        groups.setdefault((n.scroll, dx, ncols), []).append(n)
    # split each pitch group into clusters whose first columns overlap (separate grids that
    # happen to share a pitch stay separate)
    clusters: list[tuple[tuple, list[Node]]] = []
    for key, mem in groups.items():
        spans = []
        for m in mem:
            a, b = (m.e0, m.e0 + 1) if m.text else (m.x, m.x + m.w)
            spans.append((a, b, m))
        spans.sort(key=lambda t: t[0])
        cur: list[Node] = []
        hi = None
        for a, b, m in spans:
            if cur and hi is not None and a > hi:
                clusters.append((key, cur))
                cur, hi = [], None
            cur.append(m)
            hi = b if hi is None else max(hi, b)
        if cur:
            clusters.append((key, cur))
    families: list[Node] = []
    taken: set[int] = set()
    for (sid, dx, ncols), mem in clusters:
        ext0 = [(m.x, m.x + m.w) if not m.text else (m.e0, m.e1) for m in mem]
        cc0 = min(a for a, _ in ext0)
        cc1 = max(b for _, b in ext0)
        if cc1 - cc0 <= 0 or cc1 - cc0 > 1.25 * dx + 4:
            continue    # columns overlap heavily: not a clean grid
        if _marker_over(sid, min(m.y0 for m in mem), max(m.y1 for m in mem), cc1 - cc0,
                        max(m.h for m in mem), dx):
            continue    # module-placed markers sit on these cells: the grid keeps its pitch
        for m in mem:
            single = {k: v for k, v in m.obj.items() if k not in ("repeat_dx",)}  # type: ignore[union-attr]
            c, _ = classify(single, canvas_w)
            m.cost = c
            m.container = False
            if m.text:
                m.e1 = m.e0 + (m.e1 - m.e0)   # text extents are instance 0 already
            else:
                m.e0, m.e1 = m.x, m.x + m.w
        c0 = min(m.e0 for m in mem)
        c1 = max(m.e1 for m in mem)
        if c1 - c0 <= 0 or c1 - c0 > 1.25 * dx + 4:
            continue    # columns overlap heavily: not a clean grid
        y0 = min(m.y0 for m in mem)
        y1 = max(m.y1 for m in mem)
        card = any(not m.text and m.cost < HARD and m.w >= 0.85 * (c1 - c0) for m in mem)
        terms = frozenset.intersection(*[gate_terms(m.obj) for m in mem])
        col = Node("column", None, -1, int(c0), int(y0), int(c1 - c0), int(y1 - y0), c0, c1, y0, y1,
                   FREE, sid, container=True, terms=terms)
        u1 = c1 + (ncols - 1) * dx
        fam = Node("family", None, -1, int(c0), int(y0), int(u1 - c0), int(y1 - y0), c0, u1, y0, y1,
                   FREE, sid, container=False, terms=terms,
                   grid={"dx": dx, "ncols": ncols, "c0": c0, "c1": c1, "card": card})
        for m in sorted(mem, key=lambda m: m.idx):
            m.parent = col
            col.children.append(m)
            taken.add(id(m))
        col.parent = fam
        fam.children.append(col)
        fam.idx = min(m.idx for m in mem)
        families.append(fam)
    rest = [n for n in nodes if id(n) not in taken]
    # families take their first member's place in drawing order
    out: list[Node] = []
    pending = sorted(families, key=lambda f: f.idx)
    for n in rest:
        while pending and pending[0].idx < n.idx:
            out.append(pending.pop(0))
        out.append(n)
    out += pending
    return out, families


def _set_alt(obj: dict[str, Any], r: list[int]) -> None:
    if list(r) != list(obj["rect"]):
        obj["rect_alt"] = [int(v) for v in r]
    else:
        obj.pop("rect_alt", None)
