# 4:3 (`1440×1080`) Wide Layout Toolkit

Tools for adding, verifying, and visually previewing Eden Duo 1.4.2+ `canvas_wide` (`1440×1080`)
alternate layouts without altering the default 8:7 (`1240×1080`) layout.

## Files

- `add_wide_layout.py` — Idempotent `canvas_wide` generator and parity/lint checker.
- `preview.py` + `preview.html` — Zero-dependency local browser tool that renders every
  companion's **8:7 (`1240×1080`)** and **4:3 (`1440×1080`)** pages side-by-side, loads real
  `file:` PNG assets, visualizes scroll regions and widget diffs, and tracks visual verification.

## Manifest rules (Eden Duo 1.4.2+, runtime 26)

1. Keep `canvas_w: 1240`, `canvas_h: 1080`, and existing `min_runtime` unchanged.
2. Add top-level `"canvas_wide": {"w": 1440, "h": 1080}`.
3. Put 4:3 positions in `rect_alt` (and `scrolls[].rect_alt`, `wrap_width_alt` when changed).
   Omit `rect_alt` whenever it equals `rect`.
4. Use `need_bind: "@screen.canvas_alt"` for wide-only background extensions/twins (e.g., extra
   tiled columns on MK8D / Wonder) so 8:7 and older runtimes stay identical to `main`.
5. Packages that already define a portrait `canvas_alt` (e.g., `MyTimeAtSandrock`,
   `PokemonLegendsZA`) cannot share `rect_alt` with `canvas_wide`.

## Usage

Apply wide layouts to all configured packages (or one package):

```bash
python3 tools/wide_layout/add_wide_layout.py --all
python3 tools/wide_layout/add_wide_layout.py MetroidDread
```

Verify 8:7 parity against `origin/main`, idempotency, scroll sync, and zero redundant `rect_alt`:

```bash
python3 tools/wide_layout/add_wide_layout.py --check --all
```

Launch the side-by-side visual preview tool:

```bash
python3 tools/wide_layout/preview.py
# Open http://127.0.0.1:8765
```

## Adding another companion

1. Add a transform function (or map the package name to `transform_center_with_full_bg`) in
   `PACKAGES` inside `add_wide_layout.py`.
2. If the companion has a generator in `tools/<game>/gen_manifest.py`, call
   `apply_wide_layout("<PackageName>", manifest)` (or embed `rect_alt` directly in the generator)
   so future regenerations preserve the 4:3 layout.
3. Run `python3 tools/wide_layout/add_wide_layout.py --check <PackageName>` and visually inspect
   every page in `preview.py`.
