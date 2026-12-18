# Dragon Quest Builders 2 tools

| File | What it does |
|---|---|
| `gen_manifest.py` | Writes `packages/DragonQuestBuilders2/package.json` and `dualscreen/manifest.json`. `--check` exits 1 when the committed files differ (CTest `dsmod-dqb2-manifest`). |
| `gen_art.py` | Draws every picture and the font atlas of the package. Needs Pillow and the Exo 2 font file. |

The module is `native/modules/010042000A986000.cpp` with:

| File | Part |
|---|---|
| `dqb2_reader` | finds the player's data; the values the pages bind |
| `dqb2_names` | the item names, copied from the running game |
| `dqb2_map` | decodes the game's mini-map squares and draws the picture |
| `dqb2_items.inc` | numbers only: one type and one text row per item id |
