# DRAGON QUEST MONSTERS: The Withered World

A second-screen companion for DRAGON QUEST MONSTERS: The Withered World, made by mrsnicoleahall.

| | |
|---|---|
| Title ID | `01000F1021FB0000` |
| Game version | 1.0.1 (v65536), main build `0AB1F8E1ADFA5416` (the only build the module accepts) |
| Package | `min_runtime` 22, native module required |
| Tested with | Peanuts Native 0.2.3 and Eden Duo 1.4.2 on an AYN Thor Max (Android arm64), 31 December 2026 |

## What the bottom screen shows

- **The map** of the area you are in: the game's own picture, with an arrow where you stand, pointing the way you
  face. Pinch to zoom, drag to move; the corner button shows everything again, and so does half a minute without a
  touch.
- **Only what you have explored.** Where the game covers unexplored ground, so does the companion, from the same
  grid, and the view grows with it. Places the game does not cover, such as the castle, show whole.
- **Pins**: ways out, and the game's own pins for everything its map marks on ground you have uncovered. The goal
  always shows, as on the game's map.
- **The party**: name, level, HP and MP of your four monsters, and of up to four in reserve. The map and the party
  stay up during a battle; HP and MP change when it ends, because the game updates them then.

It only reads the game. Nothing is written to it or to your save.

## How it reads the game

- The game is Unreal Engine 5. The game instance at `main+0xA7FF870` leads to the open world; the script of its
  level `L_Field` holds the field's data: the player and the screen with the minimap. Every step checks the
  object's class by name, so a battle, a loading screen or the title is told apart and nothing is guessed.
- **Map pictures** are the texture the game's minimap is showing. The module copies it out of memory once per area,
  puts the blocks in order and has the host decode ASTC. It is then served in 16 tiles; uncovering ground makes new
  pictures only of the tiles it touches.
- A texture's address is kept differently by the two apps: Peanuts Native has its own record, under Eden Duo it is
  the console graphics driver's. The module knows both.
- **Explored ground** is the save's own grid of 100 x 100 squares per area. The game uncovers a soft circle round
  each; the companion shows slightly less than that, never more.
- The game keeps each monster's numbers as two halves that are xored.

## Checked against the game's own screens

On the device above, early in the story. In Peanuts Native:

- The Parchland: picture, arrow, explored ground and goal against the game's minimap and full map, before and after
  walking through covered ground;
- Witherwood Castle and its Throne Hall: whole map, ways out, pins, goal and a party of four;
- a battle: the map stays, a level gained shows at once, and the map goes on afterwards;
- the title screen: the waiting page;
- frame pacing with the second screen on and off: 29.84 and 29.84 frames a second in the castle against 29.89 and
  29.84 without, 29.89 in the open field while uncovering ground against 29.84 without. The game runs at 30. With the
  page shown the companion took 0.2 to 0.35 ms a tick on average.

In Eden Duo, with the same save: the waiting page, the field's map, the arrow, the goal and the party. Frame pacing
was not measured there.

## Not checked yet

- Every area but those three, including any with several floors.
- Monsters in reserve: the page switches to two rows of smaller cards, seen only with made-up values.
- Pinching, dragging and the corner button with this companion: they are the runtime's own.
- The Linux x86_64 build of the module.
- Other versions of the game (refused by the build check). The font has the Latin letters only.

The day and night clock is left out: it stands still this early in the story, so its value could not be confirmed.

## Build and test

    cmake --build <dir> --target dsmod-dqmww dsmod-dqmww-picture-test dsmod-dqmww-reader-test \
      dsmod-dqmww-module-test && ctest --test-dir <dir> -R dsmod-dqmww

    python3 tools/build_dualscreen_package.py --package packages/DragonQuestMonstersTheWitheredWorld --output out/ \
      --version 1.0.0 --min-runtime 22 --abi 1 --build-id 0AB1F8E1ADFA5416 \
      --module android-arm64-v8a=<path to the module>

The tests use a made-up game in memory. The pictures in `screenshots/` are the page drawn by Eden Duo's own renderer
with an invented area and invented monsters.

## Licence and credits

GPL-3.0-or-later. Every picture is drawn by `tools/dragon-quest-monsters-the-withered-world/gen_art.py`; the font is
Exo 2 (SIL OFL 1.1, `dualscreen/LICENSE-Exo2.txt`).
