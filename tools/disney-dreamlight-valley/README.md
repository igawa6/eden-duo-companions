# Disney Dreamlight Valley tools

| File | What it does |
|---|---|
| `gen_manifest.py` | Writes `packages/DisneyDreamlightValley/package.json` and `dualscreen/manifest.json`, the map composite's layers from the `Pieces` table in `native/modules/ddv_art.h`. `--check` exits 1 when the committed files differ (CTest `dsmod-ddv-manifest`). |
| `gen_art.py` | Draws the marker and the area-name pill. Needs Pillow. |

The module is `native/modules/0100D39012C1A000.cpp` with:

| File | Part |
|---|---|
| `ddv_reader` | where the player stands, the area and the values the page binds |
| `ddv_art` | the map pictures, the area grid and the area names, read from the player's own game files |
