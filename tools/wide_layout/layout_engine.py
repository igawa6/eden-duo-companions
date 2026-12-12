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
                wrap=wrap, container=cont and not is_hgrid(w))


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
    return (c.x - TOL <= n.e0 and n.e1 <= c.x + c.w + TOL
            and c.y - TOL <= n.y0 and n.y1 <= c.y + c.h + TOL)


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
    terms = {id(n): gate_terms(n.obj) for n in nodes}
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


def _is_marker(k: "Node", span: float) -> bool:
    """A narrow widget positioned by x_bind (a marker / sprite drawn at rect.x + module value)."""
    return (k.kind == "widget" and k.obj is not None and bool(k.obj.get("x_bind"))
            and k.w < 0.5 * max(span, 1))


def solve_map(o0: float, o1: float, n0: float, n1: float, kids: Iterable[Node]) -> tuple[PMap, int]:
    extra = (n1 - n0) - (o1 - o0)
    kids = list(kids)
    span = o1 - o0
    # Widgets placed by x_bind get their x from the module (8:7 px) and constrain nothing here;
    # a stretchable child spanning the whole container (a backdrop) does not cover a margin.
    cons = [k for k in kids if not _is_marker(k, span)]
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


def _layout_group(node: Node, kids: list[Node], o0: float, o1: float, n0: float, n1: float) -> None:
    span = o1 - o0
    groups = _marker_groups(kids, span)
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


_NAME = re.compile(r"^@?[A-Za-z_][A-Za-z0-9_.:]*$")


def wide_gate(need_bind: Any) -> tuple[str, dict[str, Any] | None] | None:
    """need_bind for a wide-only twin of a widget gated by `need_bind`, plus the derived value
    it needs (None if the twin can use @screen.canvas_alt directly). None: cannot be expressed."""
    if need_bind is None:
        return "@screen.canvas_alt", None
    if not isinstance(need_bind, str):
        return None
    neg = need_bind.startswith("!")
    point = need_bind[1:] if neg else need_bind
    if not _NAME.match(point):
        return None
    name = ("not." + point if neg else point).replace("@", "at.").replace(":", ".") + ".wide"
    expr = f"{'!' if neg else ''}{point} && @screen.canvas_alt"
    return name, {"name": name, "expr": expr}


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
    if hints:
        for n in nodes + list(scroll_nodes.values()):
            hints(page, n)
    root = Node("root", None, -1, 0, 0, canvas_w, canvas_h, 0, canvas_w, 0, canvas_h, FREE, None,
                container=True)
    build_tree(nodes, scroll_nodes, root, canvas_w, canvas_h)
    layout(root, 0, new_w)

    new: dict[int, list[int]] = {n.idx: node_new_rect(n) for n in nodes}
    unify_copies(nodes, new)
    for n in nodes:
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
    derived: list[dict[str, Any]] = []
    for run in sorted(runs, key=lambda r: -r[-1]):
        last = widgets[run[-1]]
        x, y, rw, rh = last["rect"]
        overhang = x + rw - canvas_w
        gate, d = wide_gate(last.get("need_bind"))  # type: ignore[misc]
        if d is not None and d not in derived:
            derived.append(d)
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
        widgets[run[-1] + 1:run[-1] + 1] = twins
    return derived


def _set_alt(obj: dict[str, Any], r: list[int]) -> None:
    if list(r) != list(obj["rect"]):
        obj["rect_alt"] = [int(v) for v in r]
    else:
        obj.pop("rect_alt", None)
