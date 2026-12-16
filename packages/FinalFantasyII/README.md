# FINAL FANTASY II (Pixel Remaster) companion 1.0.0

A second-screen companion for FINAL FANTASY II (Pixel Remaster): the game's minimap and world map with the party marker, an enemy list with HP during battles, party HP and status, session statistics and a list of the enemies met.

| Compatibility | Details |
| --- | --- |
| Game | FINAL FANTASY II (Pixel Remaster), title ID `01006B7014156000`, game update v196608 (display version 1.2.0; main NSO build ID `C3E3F12D5C46367DA151BE3710FE2B84`) |
| Runtime | min_runtime **25** or newer (Eden Duo 1.4.0 or newer), Android arm64-v8a. The package holds an Android module only; there is no Linux module. |

The reader requires the exact game build above. It reads game memory and files without modifying your save.

## Dashboard

The Field page puts the map and party side by side. During battle the dashboard shows monster sprites, targets and enemy HP. Party shows character sprites, HP history and status. Map expands the map, Items lists inventory, Enemies records encounters, History shows recent fights and Options controls the display.

The read-only Android modules load character and monster sprites from the player's matching game files at runtime. The lookup tables contain identifiers, byte ranges and checksums. The packages include original interface icons and ship no game sprites. Some enemies or jobs may lack a matching image.

## Device checks

All five companions launched and responded to the Party tab on an AYN Thor running Peanuts Native 0.2.1. The FF I battle check covered Goblin art and target changes. The FF V world-map check covered Bartz, Lenna and Galuf with their sprites and live HP and MP. These were targeted checks.

## The stitched town map

Inside a town or dungeon the game's minimap is a window 34 tiles wide and tall. On a larger map the game scrolls the picture under a marker that stays where it is, and the host can fetch a new picture only about twice a second. The module pastes every fetched picture into one picture of the whole map, at the place the game's minimap camera says it shows, and the page looks at that picture through a window (28 tiles) that follows the camera on every sample. Ground not seen yet is dark and fills in as you walk. Maps of 34 tiles or less, maps that wrap round and maps larger than 126 tiles a side are drawn the old way.

Stitching has been tested with simulated data. Coverage of scrolling maps on hardware is incomplete.

## Limits

- One exact game build only (see the table above).
- The boss tag, buffs, place name and vehicle squares are read from fields found in the game's program file. They have not been seen working in the running game.
- Only eight buffs are listed; other positive effects are not shown.
- Vehicle squares are plain white squares with no label or icon on the map (the nearest one is named under the map); at most six are shown. A vehicle parked on a place's square is hidden under it.
- Maximum HP is the sum of the base, permanent, temporary and equipment values. Bonuses from passive abilities are left out, so a member with one can show a lower maximum than the game does. Maximum MP is the base, permanent and temporary values, without equipment. This game has no character levels, so no level or experience is shown.
- Enemy attack and defence are the fixed numbers from the game's enemy table, not values changed during the fight.
- The Danger bar is a gauge, not a step count: the game's counter does not move by a fixed amount per step. It stays hidden until the counter has moved on the current map.
- The battle opening line appears a moment after the fight starts and stays for the whole fight. A missing "No escape" does not prove the party can run.
- Hit numbers merge two hits that land in the same instant.
- The enemy list has nine rows and the Enemies page fourteen kinds; more are not shown.
- Shops, inns and stairs are not marked inside towns. Element names are shared between the five games.
- All-time totals are saved every 20 seconds while the second screen is on, so up to 20 seconds can be lost on exit.
- The module's own labels are in English. Names of characters, enemies and places are read from the running game.
- The minimap needs texture readback from the host; without it the map panel says "Texture readback unavailable".

## Assets and license

The package contains no game assets: only `package.json`, `dualscreen/manifest.json` and the module. The minimap picture is read back from the running game. The world map picture is decoded at run time from the player's own game files (romfs); the module source records where the picture's bytes lie in the bundle, a checksum of them and a short numeric table from map ID to picture, alongside the build ID, the field offsets and enum numbers; these numbers were generated from the contributor's own game files. Names and enemy data are read from game memory. The page uses the host's built-in font. Code: GPL-3.0-or-later; see the repository LICENSE.

## Build and test

- **Sources.** `native/modules/ffpr/`: `live.c` with `world_map.h` (shared by FINAL FANTASY II to V), the shared headers `extras.h`, `stitch.h` and `plain_keys.h`, and the generated headers for this exact build in `native/modules/ffpr/ff2/`. The module is plain C with no library imports and is not part of the CMake tree.
- **Build, test and package.** `python tools/ffpr/build_all.py --sdk <Eden Duo checkout>/src` compiles the Android module, compiles and runs the simulated-memory tests on the build machine, writes `dualscreen/manifest.json` and the `.dsmod.zip` (into `build/ffpr`, or the folder given with `--out`) and opens the package again to check it. `--sdk` (or `FFPR_SDK_INCLUDE`) is the folder that holds the host's `core/mods/dsmod_module_abi.h` and `dsmod_module_extensions.h`. The LLVM tools (clang, lld, llvm-readelf) are taken from `FFPR_LLVM_BIN` when it is set, otherwise from `PATH`. See [`tools/ffpr/README.md`](../../tools/ffpr/README.md).
- **Tests.** `test_live.c` and `test_extras.h` need no game files: they feed the module fake guest memory. They check the build gate (only the whole build ID above), HP, KO and maximum HP, the field and world map readback path, the marker, scene changes, and the battle, party, statistics and stitched-map logic. Three test groups must pass for each game. They also check the boss tag, buffs, next-level figure, map title, vehicle squares and the preloaded pictures of unstitched maps. `build_all.py` runs them once more with the vehicle markers switched off (once per module source), and checks every text's contrast and the Party page and enemy rows for overlaps.
- **Manifest.** `dualscreen/manifest.json` is generated by `tools/ffpr/dashboard.py` through `build_all.py`. It carries the SHA-256 of the built (stripped) module, so a rebuild rewrites it.
- **Release.** `tools/build_release.sh` packs the module that `build_all.py` built (`GAMES=ff1` to `ff5`, `FF1_ANDROID_SO` to `FF5_ANDROID_SO`).
- **Another game build.** The offsets belong to one build. To support another, regenerate the headers from your own dump as described in `tools/ffpr/README.md`.
