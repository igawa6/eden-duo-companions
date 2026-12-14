# DRAGON BALL Sparking! ZERO companion: generators

These scripts produce the committed outputs of the Sparking! ZERO companion. They are the same files as in the companion's own repository (https://github.com/bitesnake3/sparking-zero-thor-companion, under `companion/` and `tools/`), and they run in that layout: the page scripts in `companion/`, with `companion/data/` and `companion/gameart/` beside them, the table scripts in `tools/`, and the headers written to `native/sz/` (create it, or link it to the repository's `module/` folder). To regenerate, run them there and copy the outputs here (see the last table).

## Inputs

None of these are in this repository, and they must never be committed: they come from **your own** copy of the game (update 2.0.76). The outputs only refer to game text by table key and to textures by name; the module reads both from the player's game at run time.

| Input | What it is | Where it comes from |
| --- | --- | --- |
| `companion/gameart/fonts/NeueFrutigerWorld-Black.otf`, `-Bold.otf` | The game's two UI fonts | `pakchunk0-Switch.pak` |
| `companion/gameart/tex/<name>.png` | The UI textures the pages use, as RGBA PNG, named as in `sz_art_tex_gen.h` | The IoStore containers (`.utoc`/`.ucas`), decoded from BC/ASTC |
| `companion/data/loc_en.json`, `loc_ep.json`, `loc_ep2.json` | English text as `{"Namespace\|Key": "text"}`: the Game, Episode Battle (`ST_ADIF_*`) and Event tables | The game's `.locres` files in `pakchunk0-Switch.pak` |
| `locres_all.json` (any path) | The Game, Data, Event and Scenario tables in one file, same format | As above |
| `companion/names.json` | Move, fighter and blast-category names per fighter key | The same text tables (`ST_BLASTSKILL`, `ST_BLASTULTIMATE`, `ST_BLASTFORTE`, `ST_CHR_NAME`, ...) |
| `companion/data/missions_raw.json`, `mission_types.txt`, `chartags.json`, `charblast.json`, `tagnames.json` | Zen-Oh's Orders data, the `ESSMissionType` names, fighter tags and blast groups | Reflection dumps of the game's `MissionData` and character data assets |
| `companion/data/routes_blocks.json` | The saga charts | Reflection dumps of every `SSDragonAdventureIFEventBlockDataAsset` |

## Steps

Python 3 with Pillow and NumPy. Run from the repository root unless noted.

1. `python3 tools/missions_build.py`, then `python3 tools/exact_blasts.py`: `companion/data/missions.json` and `native/sz/missions_gen.h` (order IDs, types, targets and the fighter-to-blast-group table).
2. `python3 tools/episode_build.py`: `companion/data/episode.json` and `native/sz/episode_gen.h` (sorted Episode Battle string-table keys).
3. `python3 tools/routes_build.py`: `companion/data/routes.json` and `native/sz/routes_gen.h` (route rows per saga).
4. `python3 companion/gen.py`: `companion/pkg/dualscreen/manifest.json`, `companion/points.json`, `native/sz/points_gen.h` (the data points the module reads), `native/sz/rt_slots_gen.h`, and every page picture as PNG under `companion/pkg/dualscreen/art/` (for checking only, never shipped). Then `python3 companion/validate.py` checks the manifest: bounds, touch targets, the move inputs and timings.
5. In `companion/`: `python3 record.py` runs step 4 again under the recording Pillow shim (`rpil/`) and writes `recipes/raw.json.gz`; `python3 recipe_text.py /path/to/locres_all.json` replaces every game string with a reference (table key and range) and fails if any is left; `python3 recipe_bin.py recipes/recipes.json.gz recipes/art_recipes.bin` packs the steps; `python3 recipe_bin.py --header recipes/art_recipes.bin ../native/sz/art_recipes_gen.h` writes the header. `tools/build_art.sh` in the companion's repository runs steps 4 and 5 and checks that every picture the manifest names has a recipe.
6. Optional checks: `replay.py` redraws the recorded steps with real Pillow and compares them with the PNGs from step 4; `art_compare.py` compares the module's own output (`test_art`) with them; `preview.py` renders pages from the manifest.

`sz_art_tex_gen.h` (the 34 texture names the drawing steps use, and their IoStore paths) is kept by hand.

## Outputs, and where they go in this repository

| Generated (companion's repository) | Here |
| --- | --- |
| `companion/pkg/dualscreen/manifest.json` | `packages/SparkingZero/dualscreen/manifest.json`, without its `libraries` entry (the package tool adds the module) |
| `companion/pkg/dualscreen/68EDAFD68C7BC1A1.json` (`{"points": {}}`) | `packages/SparkingZero/dualscreen/68EDAFD68C7BC1A1.json` |
| `companion/points.json` | `tools/sparking-zero/points.json` (read by `validate.py`) |
| `native/sz/<name>_gen.h` | `native/modules/sz_<name>_gen.h` (art_recipes, art_tex, episode, missions, points, routes, rt_slots) |
