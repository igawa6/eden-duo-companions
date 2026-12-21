# The Witcher 3 tools

| File | What it does |
|---|---|
| `gen_manifest.py` | Writes `packages/TheWitcher3/package.json` and `dualscreen/manifest.json`: one overlay slot per detail tile (levels 3 and 4) and `PinSlots` pin slots from `native/modules/w3_plan.h`. `--check` exits 1 when the committed files differ (CTest `dsmod-w3-manifest`). |
| `gen_art.py` | Draws the pill behind the hub name and the buttons. Needs Pillow. |

The module is `native/modules/0100E67012924000.cpp` with:

| File | Part |
|---|---|
| `w3_files` | the game's bundles (zstd, Oodle Kraken) and `texture.cache`, read through the host's romfs reader |
| `w3_map` | the hubs, their map settings, pin lists (CR2W) and the world map screen's icon atlas |
| `w3_art` | the map pictures, tiles and pin pictures, made on the host's asset worker; which tiles and pins each hub has |
| `w3_reader` | which world is loaded and where Geralt stands and faces, read from the running game |
| `w3_plan` | what the map shows each tick: the home view, the detail tiles in view, the pins in view, the arrow |
| `w3_module` | one tick: reads, plans and publishes |
