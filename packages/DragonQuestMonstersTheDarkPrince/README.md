# DRAGON QUEST MONSTERS: The Dark Prince

A second-screen companion for DRAGON QUEST MONSTERS: The Dark Prince, made by mrsnicoleahall.

| | |
|---|---|
| Title ID | `0100A77018EA0000` |
| Game version | 1.0.6 (v393216), main build `99C5DEFFA2A401BA` (the only build the module accepts) |
| Package | `min_runtime` 22, native module required |
| Tested with | Peanuts Native 0.2.3 and Eden Duo 1.4.2 on an AYN Thor Max (Android arm64), 31 December 2026 |

## What the bottom screen shows

- **The map** of the area you are in, in the season it is: the game's own picture, with a gold arrow where you
  stand, pointing the way you face. Pinch to zoom, drag to move; the corner button shows everything again, and
  so does half a minute without a touch.
- **Only what you have explored.** Where the game hides unexplored ground, so does the companion, from the same
  grid, and the view grows with it. Parts and places the story has not switched on yet stay hidden too.
- **Places**: ways out, inns, vaults, shops, travel points and ladders, and the red pin of the story's next stop
  when the game's map shows one.
- **The season**, and the time left until it changes while the game's clock runs.
- **The party**: name, level, HP and MP of up to four monsters, also in battle.

It only reads the game. Nothing is written to it or to your save.

## How it reads the game

- The game is Unity 2020.3 (IL2CPP). Its class list hangs off `main+0x9CD5E28`; `Scene.Field.Core` (14710) and
  `SaveData.BookOfAdventure` (16899) are taken from it only when their names and namespaces match, and the object
  behind each must point back to its class. Everything else is a field of these two. Values are read ten times a
  second at most, the slow ones twice a second.
- **Map pictures** come from the player's `Data/StreamingAssets/AB/2d/map/*` (UnityFS). `dqmdp_maps.inc` holds, for
  97 areas, where each picture's bytes sit in its file, its size and block layout, and where it goes on the map,
  with the season and floor it belongs to. The module unpacks LZ4 itself, puts the blocks in order and has the host
  decode ASTC. No picture and no text ships.
- **Explored ground** is the save's own grid of 20 m cells. It travels in the picture's key, so a new picture is
  made only when you uncover something.
- The game keeps HP, MP and attributes next to a random key, xored with it.

## Checked against the game's own screens

On the device above, early in the story, from a new game. In Peanuts Native:

- the first town and the field around it: picture, arrow, way out, inn, shop, vault and the story pin against the
  game's own map and mini-map, before and after walking through unexplored ground;
- changing between the two areas: the page stays up during the loading screen and shows the new area when it ends;
- name, level, HP and MP against the game's own panel, changing in battle;
- frame pacing: with the companion on, a walk across the field and 30 s of uncovering new ground showed every frame
  on time at the game's 30 frames a second, apart from the loading screen between the areas; a walk with it off was
  the same. The companion took 0.12 ms a tick on average.

In Eden Duo, with the same save: the waiting page, the field's map, the arrow while walking, dragging the map, the
corner button and the return after half a minute. Frame pacing was not measured there. The save files were byte for
byte the same afterwards.

## Not checked yet

- **The season clock running.** At this point of the story the game holds it, and the companion then shows no time.
  That the value counts down in seconds was read from the game's code.
- **Areas with several floors**, and every area but those two: their pictures were read from the game's files and put
  together on a computer.
- A party of more than one monster, and large ones.
- Pinching to zoom, which the test tools cannot do: it is the runtime's own gesture.
- Random dungeons and the wells have no map picture in the game's files; the page says so there.
- Other versions of the game (refused by the build check). The font has the Latin letters only.

## Build and test

    cmake --build <dir> --target dsmod-dqmdp dsmod-dqmdp-bundle-test dsmod-dqmdp-picture-test \
      dsmod-dqmdp-reader-test dsmod-dqmdp-module-test && ctest --test-dir <dir> -R dsmod-dqmdp

    python3 tools/build_dualscreen_package.py --package packages/DragonQuestMonstersTheDarkPrince --output out/ \
      --version 1.0.0 --min-runtime 22 --abi 1 --build-id 99C5DEFFA2A401BA \
      --module android-arm64-v8a=<path to the module>

The tests use made-up archives and a made-up game in memory. The pictures in `screenshots/` are the page drawn by
Eden Duo's own renderer with an invented island and invented monsters.

## Licence and credits

GPL-3.0-or-later. Every picture is drawn by `tools/dragon-quest-monsters-the-dark-prince/gen_art.py`; the font is
Exo 2 (SIL OFL 1.1, `dualscreen/LICENSE-Exo2.txt`).
