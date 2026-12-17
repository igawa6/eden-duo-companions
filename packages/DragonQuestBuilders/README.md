# Dragon Quest Builders

A second-screen companion for the first Dragon Quest Builders, made by mrsnicoleahall.

| | |
|---|---|
| Title ID | `010008900705C000` |
| Game version | 1.0.0 and 1.0.1, which are the same program: main build `93A84D948C179001...` (the only build the module reads) |
| Package | `min_runtime` 22, native module required |
| Tested with | Eden Duo 1.4.2 on an AYN Thor Max (Android arm64), 17 December 2026 |
| Languages | English |

## What the bottom screen shows

- **You**: name, HP, hunger, attack, defence and everything being worn (five weapons or tools, armour,
  shield, two accessories).
- **Items**: the 15 items and 16 pieces of gear you carry, and the colossal coffer (192 items, 64 pieces
  of gear), with search, types and sorting.
- **Map**: the island you are on, drawn from the world as it is now, your own buildings included, with your
  place on it. Pinch to zoom, drag to move; the round button comes back to you.
- **Island**: how full your pockets and the coffer are, and where you are standing.

It only reads the game. Nothing is written to it or to your save.

## How it reads the game

- `[[main+9EE8D0]+48]` is the player's data. Position, HP, hunger, attack, defence and the carried items
  are where the public Switch cheat codes for this build have them; the coffer follows turtle-insect's
  save editor; the name and the worn gear were found for this companion. Every value is checked against a
  sensible range before anything is shown.
- **The map.** This game keeps no mini-map of the island, so the module draws one from the world itself.
  `[[owner+20]+140]` is the world in the same layout as the save file: a grid of 48 x 48 chunks, 32 x 32 x 32
  blocks of one byte for each chunk, half a byte of water for each square, and a list of the things placed in
  each chunk. The grid and the blocks follow turtle-insect's save editor and Sapphire645's chunk editor; the
  water and the packing of placed things were worked out for this companion. For every square the module keeps
  the top block, its height, the water and what stands there.
- The world is read once when a save loads, 12 chunks a sample, and after that only while the Map page is
  open, 5 chunks a sample. A new picture is drawn only when something on this island changed.
- Only the land joined to where you stand is shown. Other islands stay off the map until you reach them. The
  game has no record of explored ground that I could find, so the island you are on is shown whole.
- **Item names** come from the game's own item text table, which stays in memory while the game runs. The
  module looks for it around the player's data, 128 KB a sample, recognises it by its exact shape, copies
  the names once and stops looking. `native/modules/dqb1_items.inc` holds numbers only: for each item id,
  the type this companion files it under and its row in that table. No word of the game's text is shipped.
- If the table is not found the companion still works and shows `Item 123`. So do a few items the table
  has no name for (1701, 1854 to 1861 and 1920 to 1942).
- Letters outside U+0020 to U+00FF are not in the companion's font, so names that need them also show as
  numbers.

## Checked against the game's own screens

On the device above, early in the game: name, HP, hunger, attack, defence, the worn weapon and armour, the
carried items and the position. The game ran at 49 to 60 frames a second.

The map, with the same device and a save from chapter 1: in the first cave, on the hill outside it and at the
base in Cantlin. The marker follows the builder, north is up against the game's compass, and the ruins, lake,
trees and cliffs are where the game shows them. The game stayed at 59.6 frames a second with the Map page open.

## Graphics drivers on the AYN Thor Max

The driver decides how well the game itself runs:

| Driver | What happened |
|---|---|
| The device's own (Qualcomm 676.53) | Clean text and picture, and what I use. The game closed twice at the moment the builder leaves the first cave, with the same backtrace as Eden Duo issue 24. |
| Qualcomm 819.2 | Clean text, and it got past that moment, but both screens flicker. |
| Turnip, every version I tried from 24.1.0 to 27.0.0-devel | The game's own text is unreadable. |

The companion was installed each time; I have not repeated the crash without it. Saving often at the banner is a
good idea.

## Not checked yet

- A block placed by the player, watched appearing on the map. The tests cover it with an invented game.
- The map in chapters 2 to 4 and in free build: the world there should have the same layout, but my save is in
  chapter 1.
- The coffer, the shield, the accessories and tools 2 to 5: they follow the same layout, but the save used
  for testing had none of them.
- Languages other than English.
- Other devices, and a screen shared with the game.

## Build and test

    cmake --build <dir> --target dsmod-dqb1 dsmod-dqb1-reader-test && ctest --test-dir <dir> -R dsmod-dqb1

    python3 tools/build_dualscreen_package.py --package packages/DragonQuestBuilders --output out/ \
      --version 1.1.0 --min-runtime 22 --abi 1 --build-id 93A84D948C179001 \
      --module android-arm64-v8a=<path to the module>

The tests run the whole module on an invented game in memory. The pictures in `screenshots/` are the pages
drawn by Eden Duo's own renderer with the same kind of invented data.

## Licence and credits

GPL-3.0-or-later. Every picture is drawn by `tools/dragon-quest-builders/gen_art.py`; the font is Exo 2
(SIL OFL 1.1, `dualscreen/LICENSE-Exo2.txt`). Thanks to turtle-insect for the save editor, to Sapphire645 for the chunk editor, to the authors
of the public cheat codes, and to the players who listed the item numbers (the vitacheat wiki and the Steam
forum).
