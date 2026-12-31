# DRAGON BALL Z: KAKAROT companion: generators

These scripts produce the committed outputs of the KAKAROT companion. They are the same files as in the companion's own repository (https://github.com/bitesnake3/kakarot-thor-companion), and they run in that layout: `companion/` and `tools/` side by side, with the module in `native/kk/`. To regenerate, run them there and copy the outputs here (see the last table).

## Inputs

None of these are in this repository, and they must never be committed: they come from **your own** copy of the game (update 1.70). The outputs hold row names, places, costs and other numbers only; the module reads text and pictures from the player's game at run time.

| Input | What it is | Where it comes from |
| --- | --- | --- |
| `build/map-art/*.uasset`, `*.uexp` | Data tables: areas, quests, skills, items, recipes, Community links | The game's `pakchunk*-Switch.pak` files (UE pak v8, zlib, not encrypted) |
| `build/map-fields.json` | Map bounds and landmark centres | The map parameter table in the same paks |
| `build/dlc_quests.json`, `dlc_loot.json`, `dlc_places.json` | Quests, rewards and place names of the DLC stories | Read from the tables of the running game |

`companion/gen.py` needs none of them: it works from the JSON files next to it, which are included.

## Steps

Python 3 with Pillow. Run from the root of the companion's repository.

1. Only for a new game version: the table scripts, in this order.

| Script | Writes |
| --- | --- |
| `tools/atlas.py` | `kk_atlas_gen.inc`: areas and quest ranges |
| `tools/mapparam.py` | `companion/mapparam.json`: map bounds and landmarks |
| `tools/skilltree.py` | `companion/skilltree.json`: skill positions, links and costs |
| `tools/dlctrees.py` | `companion/dlctrees.json`: the same for the DLC stories (run before `progression.py`) |
| `tools/skillnames.py` | `kk_names_gen.inc`: skills named by another skill's text row |
| `tools/progression.py` | `kk_progress_gen.inc`, `kk_next.inc`: skills, items and quests |
| `tools/story.py` | `kk_story_gen.inc`: item goals and rewards |
| `tools/searchareas.py` | `kk_areas_gen.inc`: the quest step each search area belongs to |
| `tools/cookbook.py` | `kk_cookbook_gen.inc`: recipes, meal boosts, vehicle parts, gifts and where items are found |
| `tools/dlcquests.py` | `kk_quests_gen.inc`: quests, item goals and rewards of the DLC stories (from `build/dlc_quests.json` and `build/dlc_loot.json`, read from a running game) |
| `tools/community.py` | `kk_links.inc`, `kk_touchspots.inc`, `companion/sockets.json`, `companion/sockrooms.json`: emblem links, places and touch sizes (uses `tools/community_links.json`) |
| `tools/substories.py` | `kk_substories_gen.inc`: when and where a substory can start (uses `tools/substories.json`) |

2. `python3 companion/gen.py --press`: `kk_press_gen.inc` (the button list), only after a button changed.
3. `python3 companion/gen.py`: `package/dualscreen/manifest.json` and `img/`, and `kk_points_gen.inc`, `kk_maps_gen.inc`, `kk_landmarks_gen.inc` and `kk_tree_layout.inc`. The backdrops in `companion/ui/` are drawn for this project.
4. Build the module, then step 3 again to pack it.
5. Checks, none of which needs the game: `check_release.py`, `check_motion_binds.py` and the `check_*.cjs` files take the finished package; the `check_*.cpp` files compile with `-Inative/kk`. `check_skills.py`, `check_features.py` and `check_radar.py` write a C++ test to `build/`.

## Outputs, and where they go in this repository

| Generated (companion's repository) | Here |
| --- | --- |
| `package/dualscreen/manifest.json` | `packages/Kakarot/dualscreen/manifest.json`, with the name "DRAGON BALL Z: KAKAROT dual screen" |
| `package/dualscreen/img/`, `E99DFFA39354B606.json` | `packages/Kakarot/dualscreen/` |
| `native/kk/kk_*` | `native/modules/`, same names, without the code of the test build (`KK_PROBE`) |
| `native/kk/kk_module.cpp` | `native/modules/010051C0134F8000.cpp` |

`kk_assets.cpp` uses this repository's `third_party/stb_*.h`, `sz_stb.cpp` and the host's `bc_decoder` instead of its own copies.
