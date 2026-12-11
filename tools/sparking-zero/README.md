# DRAGON BALL Sparking! ZERO companion: generators

These are the scripts that produce the committed outputs of the Sparking! ZERO companion. They are kept as they run in the companion's own repository (https://github.com/bitesnake3/sparking-zero-thor-companion), whose layout they expect (`companion/`, `companion/data/`, `native/sz/`).

| Script | Produces |
| --- | --- |
| `gen.py` (with `design.py`, `theme.py`, `battle.py`, `hud.py`, `objectives.py`, `stats.py`) | `packages/SparkingZero/dualscreen/manifest.json` and, for checking, every page picture as PNG |
| `validate.py` | Checks the manifest: bounds, touch targets, the original move inputs and timings |
| `record.py` + `rpil/` | Runs the page code under a recording Pillow shim and writes each picture as a graph of drawing steps |
| `recipe_text.py` | Replaces every game string in the steps with a reference (table key and range) into the game's own text tables, and checks that none is left |
| `recipe_bin.py` | Packs the steps and writes `native/modules/sz_art_recipes_gen.h` |
| `replay.py`, `art_compare.py` | Replay the steps with Pillow and compare them with the PNGs |
| `missions_build.py`, `episode_build.py`, `routes_build.py` | `sz_missions_gen.h`, `sz_episode_gen.h`, `sz_routes_gen.h`: Zen-Oh's Orders, Episode Battle and Routes tables (IDs, keys and numbers only) |
| `preview.py` | Renders pages from the manifest for review |

Running them needs files extracted from **your own** copy of the game: the fonts and UI textures (`companion/gameart/`), the English text tables and the mission and episode data (`companion/data/`, `companion/names.json`). None of these are in this repository and they must never be committed. The outputs refer to game text by table key and to textures by name only, and the module reads them from the player's game at run time.
