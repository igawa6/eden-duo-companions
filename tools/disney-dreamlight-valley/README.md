# Disney Dreamlight Valley tools

| File | What it does |
|---|---|
| `gen_manifest.py` | Writes `packages/DisneyDreamlightValley/package.json` and `dualscreen/manifest.json`, the map composite's layers from the `Pieces` table in `native/modules/ddv_art.h`. `--check` exits 1 when the committed files differ (CTest `dsmod-ddv-manifest`). |
| `gen_art.py` | Draws the marker, the pill, the ring round the villager the tracked quest sends you to and the quest card's boxes. Needs Pillow. |
| `gen_pin_font.py` | Writes `native/modules/ddv_pin_font.inc`, the Exo 2 Bold letters the module draws villagers' names on their pins with. Takes the font's `.ttf`. Needs Pillow. |

The module is `native/modules/0100D39012C1A000.cpp` with:

| File | Part |
|---|---|
| `ddv_reader` | where the player stands, the area and the values the page binds |
| `ddv_art` | the map pictures, the area grid and the area names, read from the player's own game files |
| `ddv_world` | the quests in progress, the HUD's tracked quest and the villagers in the scene, read from memory |
| `ddv_text` | quest and villager names and quest step text, read from the player's own game files on a thread of its own |
| `ddv_pin` | villagers' name pins, drawn on the device (`ddv_pin_font.inc`) |
| `ddv_test_files.h` | invented item lists, text tables and zips for the tests |
