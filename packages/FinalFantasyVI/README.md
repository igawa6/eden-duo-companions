# FINAL FANTASY VI (Pixel Remaster) companion 1.0.1

A second-screen companion for FINAL FANTASY VI (Pixel Remaster): party status, a battle page you can play from, a minimap, and item and magic lists.

| Compatibility | Details |
| --- | --- |
| Game | FINAL FANTASY VI (Pixel Remaster), title ID `0100AA001415E000`, game update v458752 (main NSO build ID `E77331AA7883B5886F853491D38D61EF`) |
| Runtime | Companion runtime **25** or newer, Android arm64-v8a |

On any other game version the module does not load and nothing is read. The second screen then says "Needs update v458752", with the host's reason below it.

## This companion changes your game

It has one option, **Hide battle menu on top**, that hides the game's own battle menu windows on the first screen while the second screen shows them. It is off by default and works only on the supported build. While it is on, the companion keeps those windows at a scale too small to see. It gives them back when you turn the option off, close the companion or quit the game. The windows keep working, and the party's HP/ATB window and the enemy names stay on the first screen. Nothing else is written: no save data, stats or items. Everything else in this companion only reads the game.

The quick buttons and the battle input press controller buttons for you, but only where the game accepts that button.

Tested on Peanuts Native on a Retroid Pocket Duo. Not tested on Eden Duo.

## Pages

| Page | What it shows |
| --- | --- |
| **Party / field status** | Play time, gil and the current place. One card for each party member with name, level, Front or Back row, HP and MP bars (no MP block for members without MP) and status effects. HP turns yellow at half or less, red at a quarter or less, and shows "KO" at 0. Quick buttons: **Menu** (X), **Map** (Y) and **Encounters** (R3, turns random encounters on or off). |
| **Battle** | Opens by itself when a fight starts and closes when it ends. Up to six enemies with HP bars and status effects, and each party member's HP, MP and ATB gauge. The character choosing has a gold frame; turn-based (Command) battles have no gauge. Tap commands, spells, items (with MP cost or count) and targets in the game's own menu order, with Page buttons for long lists, Tab buttons for the Change / Defend tabs and Back (B) in every list. A command you cannot use (not enough MP) cannot be tapped, and a tap that does not finish gives up after a few seconds. An Auto: Off / On button (Y) switches auto-battle. |
| **Minimap** | The game's field minimap, drawn smoothly with an arrow showing the way the party faces. On the world map the arrow is drawn on Peanuts Native only. On Eden Duo the world map shows "No map here". The minimap needs texture readback from the host; without it the page says so. |
| **Lists** | Items, Key items, Magic (per party member, with MP costs) and Espers (with who has each equipped). Twenty entries to a page (Prev / Next); tap an entry for the game's description, tap again to hide it. |
| **Records and settings** | Steps, battles, defeated enemies, escapes, chests and saves counters, plus **Theme**: Charcoal (default), Classic blue or Parchment. The choice is remembered. |

The tab you had open comes back after a battle. Until a game is loaded, the second screen shows the game's own gallery illustration of Terra on the Magitek armor over Narshe, with "Waiting for a game to be loaded" in a strip below it. The module reads the picture from your game files (`gl_ff6_c002_c00_assets_all.bundle` in the romfs) each time the page opens. Without it, the page shows the plain card from 1.0.0.

## Hide battle menu on top

The battle page has a **Hide menu** switch (Off by default, remembered between sessions). While it is On, the game's battle menu windows (commands, magic, item and target windows, and the command-name banner) disappear from the first screen and the second screen's battle page is the menu. The party HP/ATB window, enemy names, the battle scene, the pause menu and the result screens stay. In the Magic and Item lists the game itself hides the party HP window, so the first screen then shows only the battle scene. The switch says "n/a" while the companion's helper is not running in the game.

## Limits

- The lists refresh twice a second and are not read during a fight.
- The game stores no maximum HP or MP. The companion computes it the way the game's menu does, but it leaves out the percentage bonus from some learned esper abilities, so those characters can show a maximum lower than the real one.
- The font covers Latin letters, digits and a few signs. A game language written in other letters shows empty or gappy names.
- Controller focus: hold Minus and press ZR to move focus to the page with the D-pad (A presses, B leaves). ZR is also the minimap size button, so it may toggle that once.

## Assets and license

The package contains no game assets. The minimap and world map pictures are read from the running game, and the waiting page's illustration from your own game files. The font is Fira Sans under the SIL Open Font License 1.1 (see `LICENSE-FiraSans.txt`). Code: GPL-3.0-or-later; see the repository LICENSE.

## Build and test

- **Module.** The opt-in `dsmod-ff6` target in `native/modules` (see `native/README.md`), built with `-Wall -Wextra -Werror`.
- **Tests.** Configure a host build with `-DBUILD_TESTING=ON`, then run `ctest --test-dir <build-directory> -R dsmod-ff6 --output-on-failure`. `dsmod-ff6` checks the build gate (only the whole 32-byte build ID of update v458752) and samples fake guest memory with no game loaded and with a small synthetic save. It also reads a synthetic asset bundle in the game's layout (UnityFS, LZ4, a block-linear BC3 Texture2D) through the waiting page's picture path, including a short bundle that must give no picture. `dsmod-ff6-manifest` runs `tools/ff6/test_manifest.py`, which needs only Python.
- **Manifest.** `python3 tools/ff6/gen_manifest.py` writes `dualscreen/manifest.json`.
- **Font.** `python3 tools/ff6/make_font.py --ttf FiraSans-Regular.ttf` writes `dualscreen/ff6_font.png` and `dualscreen/ff6_font.mfnt`. It needs the `fontTools` Python package. The shipped files came from Fira Sans Regular 4.203, SHA-256 `3dabf3d48bf4599f95cffd92f99ea426a014d5311f52a5eb5ec3af265e97cd97`, and the script rebuilds them byte for byte from that file. Fira Sans 4.203 is in [google/fonts](https://github.com/google/fonts/tree/main/ofl/firasans); the project is [mozilla/Fira](https://github.com/mozilla/Fira).
- **Guest helper.** `tools/ff6/build_helper_plan.py` builds `dualscreen/guest/<build>/load-plan.json` from your own exefs `main` (see `native/helper/FF6-HELPER.md`).
