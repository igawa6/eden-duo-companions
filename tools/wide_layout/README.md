# 4:3 (`1440×1080`) Wide Layout Toolkit

Tools for adding, checking and previewing Eden Duo 1.4.2+ `canvas_wide` (`1440×1080`) alternate
layouts without changing the default 8:7 (`1240×1080`) layout.

## Files

- `add_wide_layout.py` — applies the wide layout to a package (or `--all`) and checks it
  (`--check`): 8:7 parity with `origin/main`, idempotency, scroll regions, redundant `rect_alt`.
- `layout_engine.py` — the layout engine (below). Generators call it through
  `apply_wide_layout("<Package>", manifest)`, so a regenerated manifest keeps its 4:3 layout.
- `audit.py` — geometric audit of every page's 4:3 layout against its 8:7 layout.
- `preview.py` + `preview.html` — local simulator: every page in 8:7 and 4:3 side by side, real
  `file:` art, mock values, taps, scrolling, map panning, verification notes.
- `capture.py` — headless screenshots of the simulator for one page and state.

## Manifest rules (Eden Duo 1.4.2+, runtime 26)

1. Keep `canvas_w: 1240`, `canvas_h: 1080` and `min_runtime` as they are.
2. Add `"canvas_wide": {"w": 1440, "h": 1080}`.
3. Put 4:3 positions in `rect_alt` (and `scrolls[].rect_alt`, `wrap_width_alt`); leave them out
   where they equal the 8:7 value.
4. Wide-only twins use `need_bind: "@screen.canvas_alt"`, or a derived value named `<gate>.wide`
   (`"<gate> && @screen.canvas_alt"`) when the original widget has its own gate. Removing
   `canvas_wide`, every `rect_alt` / `wrap_width_alt`, these twins and the `.wide` derived values
   gives back the `origin/main` manifest exactly. So does removing the off-canvas grid twins
   (`rect` x = -20000, see below).
5. Only `rect`, `wrap_width` and scroll `rect` switch with the canvas. `anim.box` does not: an
   animated group moved past x = 1240 is clipped while it animates (about 200 ms) and then draws
   normally.

## How the engine widens a page

Only x positions and widths change.

1. **Rigidity.** Text (labels and values without a wrap width), icons, near-square or small art,
   pills, horizontal `repeat` grids and `x_bind` widgets keep their width. Other stretch-filled
   pictures are *soft*: they stretch only when nothing else can. Rects, buttons, bars, maps,
   9-slice / tiled pictures, scroll regions, wrapped text and big pictures may widen.
2. **Containers.** A widget's parent is the smallest earlier-drawn rect / picture / button / bar /
   map / scroll region that encloses it and whose gate is part of the widget's gate. Page
   backgrounds, full-width bands and pictures hanging off the canvas are not containers.
3. **One map per container.** Each container gets one monotone piecewise-linear map from its
   8:7 span to its 4:3 span. The extra width goes to intervals no rigid child covers: free gaps and
   stretchable widgets first, then soft art (at a smaller share), then the outer margins. The map's
   slope is exactly 1 under every rigid child and at least 1 everywhere else, so siblings never
   start to overlap, never swap order, pieces that touched keep touching (3-piece banners, grids of
   touching cells) and children stay inside their parent. If everything is rigid, the content
   stays tight and centred.
4. Children centred in their container stay centred unless that would break a neighbour.
   Outline / shadow copies of one label move together. Content wider than a horizontally
   scrolling region keeps its place; the viewport shows more of it.
5. A row of identical tiles that already overflows both canvas edges stays where it is and gets
   wide-only twin tiles out to the new edge. 1×1 / 2×2 preloader pictures are left alone.
6. **Grids and rows.** A `repeat_dx` grid is one block whose columns all grow by the same amount.
   Its new pitch can't go in `rect_alt`, so the original gets `rect_alt` x = -20000 (off canvas
   in 4:3) and an off-canvas twin (`rect` x = -20000, no `id`) carries the 4:3 rect and the new
   `repeat_dx`. Old runtimes never draw the twin, and removing the twins gives back `origin/main`.
   Three or more same-size cells drawn one by one at a constant pitch (in a row, or in a slanted
   row with a constant y step) form a row family: cards widen evenly, fixed cells keep their size
   and only the gaps grow. Dividers in the gaps move with their gap.
7. **Fallback when one map cannot fill.** A map counts as poor if everything in it is rigid, if
   one side's margin takes almost all the extra, if thin slivers take it, or if any visibility
   state spanning 70%+ of the box gains less than half of it. The engine then lays out each
   visibility state on its own (only if every always-visible widget keeps its 8:7 relation to the
   gated ones), then separate horizontal bands, then separate columns.
8. **`x_bind`.** A bind whose widgets all sit at x ≈ 0 gives absolute 8:7 positions; those
   markers follow their host panel. A bind used as a slide offset by a compact block (a sliding
   side panel and its buttons) moves as one rigid block that docks to its edge. A wide bound
   widget (a pannable map) keeps its size and moves with its container's centre. If
   module-placed markers sized in whole cells (a cursor, item sprites) can be drawn over a run
   of cells, that run stays one rigid block (with its dividers and end caps) and the markers take
   its shift, so they still land on their cells.
9. Shapes drawn as stacks of thin slices (rounded or gradient highlights) widen as one shape.
   Pieces that poke a few px past a panel edge still belong to that panel. Art hanging off the
   left edge never moves further out.

## Usage

```bash
python3 tools/wide_layout/add_wide_layout.py --all          # apply to every configured package
python3 tools/wide_layout/add_wide_layout.py MetroidDread   # or one package
python3 tools/wide_layout/add_wide_layout.py --check --all  # parity / idempotency / scroll checks
python3 tools/wide_layout/audit.py --all                    # overlap / order / split / escape audit, plus nofill (a visibility state spanning 70%+ of the 8:7 width that gains < 150 px)
python3 tools/wide_layout/audit.py Persona5Royal -v         # every finding for one package
python3 tools/wide_layout/preview.py                        # simulator at http://127.0.0.1:8765
python3 tools/wide_layout/capture.py out.png ResidentEvil4 case 'key:1,other:0'
```

## Adding another companion

1. Add the package to `ENGINE_PACKAGES` in `add_wide_layout.py`.
2. If the package has a generator (`tools/<game>/gen_manifest.py`), call
   `apply_wide_layout("<Package>", manifest)` at the end so regenerating keeps the layout.
3. Run `add_wide_layout.py --check <Package>` and `audit.py <Package> -v`, then look at every page
   (and its overlays, using `capture.py`'s key:value overrides) in the simulator.
