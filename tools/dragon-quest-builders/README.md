# Dragon Quest Builders tools

| File | What it does |
|---|---|
| `gen_items.py` | Writes `native/modules/dqb1_items.inc`: numbers only, one type and one text row per item id. `--check` exits 1 when the committed file differs (CTest `dsmod-dqb1-items`). |
| `gen_manifest.py` | Writes `packages/DragonQuestBuilders/package.json` and `dualscreen/manifest.json`. Run it after `gen_items.py`. `--check` as above (CTest `dsmod-dqb1-manifest`). |
| `gen_art.py` | Draws every picture and the font atlas of the package. Needs Pillow and the Exo 2 font file. |

The module is `native/modules/010008900705C000.cpp` with `dqb1_reader` (the player's data and the values the
pages bind), `dqb1_map` (the island map, read from the world and drawn) and `dqb1_names` (the item names, copied from the running game).
