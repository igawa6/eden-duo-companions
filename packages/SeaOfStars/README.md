# Sea of Stars

A second-screen companion for Sea of Stars, made by SeverusQT.

| | |
|---|---|
| Title ID | `01008C0016544000` |
| Game version | 3.0.60151a (update `v983040`), main build `A98AED47B317106CCE87C4A68291621600000000000000000000000000000000`; the module compares all 32 bytes and refuses any other build |
| Package | `min_runtime` 25, native module required (Android arm64 only), format-2 guest helper |
| Pictures and fonts | made by you from your own game files, in the title's user folder (below) |

## What the bottom screen shows

One page with seven tabs and a party sidebar.

- **Chart**: the chart of the area you are in, or the home world, the second world and the Sea of Nightmare, with
  save points, exits and where you stand. Three waypoint slots (A, B, C) per chart for this session: tap **Pin** and a
  place on the chart, or **Here** for where you stand. A compass gives the straight-line bearing and distance to the
  selected pin; it does not know about walls.
- **Gear**: each member's weapon, armour and trinkets, with the stat change of a candidate before you equip it.
- **Skills**: each member's moves and their MP cost, how many casts the MP allows and what is left after one.
- **Bag** and **Relics**: what you carry, snacks you can use, and the relics you own and have on.
- **Lineup**: the party order, with swaps.
- **Bestiary**: the species met this session.
- **Battle**: enemy HP, the turn countdown, locks, shields and affinities when the game has them; a Threats list by next
  turn or lowest HP; and a recap of the last five fights with the biggest HP drop seen.
- The sidebar shows HP and MP of up to six members, party totals and gold.

## This companion changes your game

The package carries a small helper that is put into the game's code when the game loads: a hook in
`RPGCamera.LateUpdate` (`main+0x2417580`) that runs once a frame, reads the party, battle and inventory state for the
module, and, only after a tap, calls the game's own functions to equip a weapon, armour or trinket, swap two lineup
members, use a snack or put a relic on or off. These run only while you are free to move in the field or on the world
map, not in a battle, and the result is checked; otherwise the companion says the action is not available. A used snack is gone and gear, lineup and relics change as if you had used the game's menus, and the game
writes that into your save the next time it saves. The companion never writes your save file itself. The helper's hook
stays in place until the game closes. Keep a backup of your save.

Without the helper (when it could not be put in as the game loaded; the log says why) the Gear and Lineup tabs
show a pad of game buttons instead (A, B, X, Y, + and the D-pad) that press those buttons for you, so you make the
change in the game's own menus.

## Make your user folder

The charts, portraits, icons, enemy portraits and the two bitmap fonts are not in the package. You make them once from
your own dump of game 3.0.60151a with the tools in [`tools/sea-of-stars/`](../../tools/sea-of-stars/README.md)
(Python with Pillow, UnityPy and lz4):

1. Dump the base game and update `v983040` and set `SEA_OF_STARS_DUMP` to the folder that holds `base/romfs/...`,
   `update/fake/...` and `update/exefs/main` (layout in the tools README).
2. Run, from `tools/sea-of-stars/`: `make_charts.py`, `make_navigation.py`, `extract_portraits.py`,
   `extract_icons.py`, `extract_enemies.py`, then `package.py user-folder --out out`.
3. Copy the contents of `out/user/01008C0016544000/` into the title's user folder:

   | Host | User folder |
   |---|---|
   | Eden Duo, Android | `/sdcard/Android/data/<Eden Duo app id>/files/dualscreen/user/01008C0016544000/` |
   | Eden Duo, Linux | `~/.local/share/eden/dualscreen/user/01008C0016544000/` |
   | Eden Duo, Windows | `%APPDATA%\eden\dualscreen\user\01008C0016544000\` |

4. Start the game. Without the user folder the companion still runs, with empty charts and pictures and the
   runtime's own lettering.

## Build and test

    python3 tools/sea-of-stars/package.py manifest
    python3 tools/sea-of-stars/package.py module --sdk <Eden Duo checkout>/src --llvm-bin <llvm bin> --out out/sos
    GAMES=sos SOS_ANDROID_SO=out/sos/01008C0016544000.so tools/build_release.sh out/

`module` builds the stripped Android arm64 library and runs `native/modules/sea-of-stars/test_companion.c`, which
drives the whole module against an invented game in memory with the committed lookup headers. The load plan in
`dualscreen/guest/<build>/load-plan.json` is made once from the update's main NSO with `package.py load-plan`.

## Licence and credits

GPL-3.0-or-later. The HUD icons and the chart marker atlas are drawn in code by `tools/sea-of-stars/hud_icons.py`.
Every other picture and both fonts come from the player's own game files and are never shipped.
