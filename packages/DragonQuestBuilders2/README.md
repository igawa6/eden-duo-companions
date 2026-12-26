# Dragon Quest Builders 2

A second-screen companion for Dragon Quest Builders 2, made by mrsnicoleahall.

| | |
|---|---|
| Title ID | `010042000A986000` |
| Game version | 1.7.3, main build `4F3D7E03666AF9B8...` (the only build the module reads) |
| Package | `min_runtime` 22, native module required |
| Tested with | Eden Duo 1.4.1 on an AYN Thor Max (Android arm64), 16 December 2026 |
| Languages | English |

## What the bottom screen shows

- **You**: name, level, HP, hunger, attack, defence and the gear being worn.
- **Items**: the 15 slots you carry and the 420 in the bag, with search, types and sorting.
- **Map**: the island as explored so far, with your place on it. Pinch to zoom, drag to move; the round
  button comes back to you. A place the game keeps no map for says so.
- **Island**: gratitude points, how far through the day it is, bag space and position.

It only reads the game. Nothing is written to it or to your save.

## How it reads the game

- The pointer to the player's data is looked for in main's writable data (`main+13E1F88` in this build),
  96 KB a sample, and accepted only when every value behind it is in range. Offsets come from
  turtle-insect's save editor and PC cheat table and from the public Switch cheat codes; the name, level,
  gear, island and maps were found by lining up a save with live memory.
- **The map** is the game's own 256 x 256 square mini-map of explored ground. The module draws its own
  picture of it, and a new one only when something changed.
- **Item names** come from the game's own item text table, which stays in memory while the game runs. The
  module looks for it around the player's data, 128 KB a sample, recognises it by its exact shape, copies
  the names once and stops looking. `native/modules/dqb2_items.inc` holds numbers only: for each item id,
  the type this companion files it under and its row in that table. No word of the game's text is shipped.
- If the table is not found the companion still works and shows `Item 123`. So do the few items the game
  itself has no name for.
- Letters outside U+0020 to U+00FF are not in the companion's font, so names that need them also show as
  numbers.

## Checked against the game's own screens

On the device above, early in the story: HP, hunger, attack and defence; name, level and gear, changing as
they happen; an item picked up showing on the Items page; the map and the marker against the game's own
mini-map. The game held about 50 frames a second with each page open (not compared with the companion off).
The save files were byte for byte the same afterwards.

1.0.1 on the same device, with a save whose HP is above its base maximum (31 of 28): found as soon as the
save has loaded, where 1.0.0 stayed on "Looking for your builder".

## Not checked yet

- A full bag and moving things in and out of it, travelling between islands, a second save slot, where
  sunrise falls on the day bar, and a long session.
- Other versions of the game (refused by the build check) and languages other than English.
- Other devices, and a screen shared with the game.

## Build and test

    cmake --build <dir> --target dsmod-dqb2 dsmod-dqb2-reader-test && ctest --test-dir <dir> -R dsmod-dqb2

    python3 tools/build_dualscreen_package.py --package packages/DragonQuestBuilders2 --output out/ \
      --version 1.0.1 --min-runtime 22 --abi 1 --build-id 4F3D7E03666AF9B8 \
      --module android-arm64-v8a=<path to the module>

The tests run the whole module on an invented game in memory. The pictures in `screenshots/` are the pages
drawn by Eden Duo's own renderer with the same kind of invented data.

## Licence and credits

GPL-3.0-or-later. Every picture is drawn by `tools/dragon-quest-builders-2/gen_art.py` or by the module; the
font is Exo 2 (SIL OFL 1.1, `dualscreen/LICENSE-Exo2.txt`). Thanks to turtle-insect for the save editor and
the cheat table, to the community item list behind it, to Sapphire645 for the mini-map research, and to the
authors of the public cheat codes.
