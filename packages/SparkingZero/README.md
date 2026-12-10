# DRAGON BALL Sparking! ZERO companion 0.40.12

A second-screen companion for DRAGON BALL Sparking! ZERO: a live HUD, your moves as touch buttons, Zen-Oh's Orders and Episode Battle objectives, and battle stats.

| Compatibility | Details |
| --- | --- |
| Game | DRAGON BALL Sparking! ZERO, title ID `010035F022078000`, game update 2.0.76 (main NSO build ID `68EDAFD68C7BC1A1AF50B82AAC838018`) |
| Runtime | Companion runtime **17** or newer, Android arm64-v8a |

On any other game version the module does not load and nothing is read. The second screen then says "Needs game update 2.0.76", with the host's reason below it.

Tested on Peanuts Native on an AYN Thor, and on the Eden Duo desktop build. Developed with heavy AI assistance (Claude).

## Pages

| Page | What it shows |
| --- | --- |
| **HUD** | Both fighters' health, Ki, Skill Count, Sparking! state, and whether switching and transforming are ready. While this tab is open the game's own HUD on the first screen is hidden. |
| **Battle** | Your Blasts, Ultimate, Skills, transformations and team switches as touch buttons, with their costs, what you still need, and which moves you can use right now (moves an Episode mission has locked show "Locked for now"). Hold a move for its details. |
| **Objectives** | Zen-Oh's Orders that can still move in this battle, closest to done first, counted live (All orders or My fighters). In an Episode Battle: the battle's objective, alternate objective and failure conditions with time left, and the saga's routes. On the Episode map, touch and hold an episode for its details. |
| **Stats** | In a battle: this battle's numbers for your team (or one fighter) against the opponent's. Global: your all-time Battle Record. |

Until the save has loaded, every tab shows one "Waiting for game data" screen.

## How it works

- The package holds the layout and the native module, which carries the memory map for update 2.0.76. It contains no game artwork, text, fonts or keys.
- Every picture is drawn by the module (`native/modules/sz_art.inc`) from the companion's own drawing steps (`sz_art_recipes_gen.h`) and the player's own game files: the Neue Frutiger fonts and the English Game/Data/Event/Scenario text tables from `pakchunk0-Switch.pak`, and 34 UI textures and the fighters' portraits from the IoStore containers. Game text is referred to by table key, textures by name.
- The pak key is found at run time in the running game's code. No key is stored.
- **This companion changes your game.** While the HUD tab is open in a battle, it hides the game's own HUD on the first screen by writing the visibility byte of each top-level HUD widget, and turns off the game's UI invalidation flag so that change is drawn. It puts both back when you leave the tab or the battle, or close the companion. The move buttons press the same controller buttons you would. Nothing else is written, and your save is not changed. Meant for offline play.

## Build and test

```sh
cmake -S native/modules -B build -DEDEN_SOURCE_ROOT=/path/to/eden-duo -DBUILD_TESTING=ON
cmake --build build --target dsmod-sz dsmod-sz-test && ctest --test-dir build -R dsmod-sz
```

`dsmod-sz` builds with `-Wall -Wextra -Werror` (third-party sources with warnings off). The test checks the build gate (all 32 bytes) and that the embedded drawing steps inflate, load, and cover the pages every tab opens on.

The page generator and the drawing-step recorder are in `tools/sparking-zero` (see its README). Regenerating them needs fonts, textures and text extracted from your own copy of the game, which are not in this repository.

Source and history: https://github.com/bitesnake3/sparking-zero-thor-companion
