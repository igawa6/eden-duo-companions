# DRAGON BALL Z: KAKAROT companion 1.0.0

A second-screen companion for DRAGON BALL Z: KAKAROT: a live map, items and cooking, characters and the Skill Tree, quests, the Community boards, and a battle panel.

| Compatibility | Details |
| --- | --- |
| Game | DRAGON BALL Z: KAKAROT, title ID `010051C0134F8000`, game update 1.70 (main NSO build ID `E99DFFA39354B6068F8E7C984C77BC84`), with or without the DLC stories |
| Runtime | Companion runtime **17** or newer, Android arm64-v8a. Button animations need runtime 25 |
| Language | Tested with the game in English only |

On any other game version the module does not load and nothing is read.

Tested on Peanuts Native on an AYN Thor, and on the Eden Duo desktop build.

## Pages

| Page | What it shows |
| --- | --- |
| **Map** | The area or town you are in, with your position, quests, collectibles, shops and training spots. Tap a pin to track it, place your own marker, or filter the pins. World Map and Fast Travel open the game's own map. |
| **Items** | Heal the leader or a support, set the battle shortcuts, see what you can cook and what is missing, and where ingredients and materials come from. |
| **Characters** | Attacks, transformations, support attacks, stats, Know-How and the Skill Tree, for the leader and both supports. Which fighters can be played or only support is read from the game's own table. |
| **Story** | Main and side quests with goals, items to bring and rewards. |
| **Community** | All seven boards: place members, see their links, the points and the new rank. |
| **Battle** | Opens by itself in a fight: the locked enemy's HP, and super attacks, support attacks, transformations and items as touch buttons. Then a Victory page. |

Until a save has loaded, and while a scene plays, one waiting screen is shown. While the game is paused the bottom screen greys out and takes no touches.

## How it works

- The package holds the layout, plain shapes drawn for this project (`dualscreen/img/`), and the native module, which carries the memory map for update 1.70. It contains no game artwork, text, fonts or keys.
- Portraits, icons, maps, the UI font and the English text come from the player's own paks (`romfs:/AT/Content/Paks`), decoded by the module while the game runs. The paks are not encrypted, so no key is involved. Game text is referred to by table row, textures by name.
- **This companion changes your game**, in two ways.
  - *When you ask it to*, it does what the game's own menus do, in the game's memory: it learns a skill for its Z Orbs, uses a recovery item, and changes equipped attacks, Know-How, battle shortcuts and Community boards. **The game keeps these the next time it saves.** Each one is checked against the game's own rules and tables first, and refused if anything does not match.
  - *On the first screen*, while the Map tab is open, it hides the game's radar, quest banner and the notice below it, by writing the visibility byte of each of those widgets. It puts them back on the other tabs, when it loses track of the game's state, and when the companion closes. The World Map button sets two bytes of the field manager for one button press, so that the game opens the World Map directly, and puts them back.
- The battle buttons press the same controller buttons you would. Meant for offline play.

## Build and test

```sh
cmake -S native/modules -B build -DEDEN_SOURCE_ROOT=/path/to/eden-duo -DBUILD_TESTING=ON
cmake --build build --target dsmod-kk dsmod-kk-test && ctest --test-dir build -R dsmod-kk
```

`dsmod-kk` builds with `-Wall -Wextra -Werror`. The test checks the build gate (all 32 bytes, in `SupportsBuild` and in `Create`), that damaged paks and textures are refused, and that the module writes nothing when memory is unmapped, all zero, random or full of wild pointers.

Package it with `tools/build_dualscreen_package.py --package packages/Kakarot --module android-arm64-v8a=<stripped .so> --build-id E99DFFA39354B606 --min-runtime 17`.

The page generator and the table scripts are in `tools/kakarot` (see its README).

Source and history: https://github.com/bitesnake3/kakarot-thor-companion
