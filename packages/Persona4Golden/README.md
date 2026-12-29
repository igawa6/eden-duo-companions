# Persona 4 Golden

A second-screen companion for Persona 4 Golden: the camp menu's pages, the dungeon map and the battle readout, live on the bottom screen.

| | |
|---|---|
| Title ID | `010062B01525C000` |
| Game version | **1.0.2** (build `66B2B6D53549A636...`) |
| Package | `min_runtime` 18, native module required (Android `arm64-v8a`) |
| Tested with | Peanuts Native 0.2.2.1 and 0.2.3 on a Retroid Pocket Duo; the game in English and in Russian translation |

## Pages

| Page | What it shows |
|---|---|
| **Main** | Date, time of day, weather, place, money, the party's HP and SP, the next calendar events |
| **Personas, Skills, Status** | Stock, stats, affinities, skills with costs and descriptions, the next skill to learn, social stats |
| **Items, Equipment** | The bag by category and each member's gear, with the game's own descriptions |
| **Social Links, Quests, Calendar** | Ranks and link details, open and finished quests, holidays, events and the TV forecast |
| **Map** | The dungeon floor as the game's own map has it: explored cells, closed doors, entrance, stairs on, chests, Shadows the minimap shows |
| **Battle** | Party HP/SP, ailments and stat changes; enemies with level, HP and the affinities the game's Analyze knows. Opens by itself |

What the game hides stays hidden: unknown affinities, bosses' level and HP, unexplored cells.

## Screen shapes

Every page is laid out twice, for 4:3 (1440x1080, Retroid Pocket Duo) and 31:27 (1240x1080, AYN Thor). The default canvas is 4:3 and `canvas_alt` with `"when": "narrow"` takes over on a narrower pane. That needs runtime 25; runtimes 18-24 always show 4:3.

## What it writes

**This companion changes your game.** Three actions change the running game, and with it what you save next: equipping a stock Persona, changing a weapon, armor or accessory, and using a healing item. They write the values the game's camp menu writes, only while you walk freely (not in a menu, a talk, a scene or a battle), and only after checking that the current values are the ones shown. Nothing is written without a tap. Keep a backup of your save.

## How it reads the game

- The module checks fingerprints of the game code it relies on (`p4g_pins.inc`) before it reads anything. The package also accepts an all-zero build ID, because the main of a Russian translation carries none; the fingerprints decide then.
- Texts, icons, portraits and the font come from the player's own `data_e.cpk` and `data.cpk`. The package holds no game assets; its images are plain shapes drawn by `tools/p4g/gen_manifest.py`.
- Shares the archive reader with Persona 5 Royal and Persona 3 Portable. It now also reads archives whose table of contents stands after the content, as translation mods write them.

## Not checked on a device

- A full party, changing equipment of anyone but the protagonist, and Social Links and Quests with entries
- A boss battle since bosses' level and HP were hidden
- An AYN Thor; the 31:27 layout was checked on the Duo
- Linux `x86_64`, which is built for the tests only

Dialogue choices, the town map and costumes are not covered.

## Build and test

Build `dsmod-p4g` ([native build guide](../../native/README.md)), strip it, then

```sh
GAMES="p4g" P4G_ANDROID_SO=p4g-android.so tools/build_release.sh dist
```

`ctest -R dsmod-p4g` runs the module test and checks that the committed manifest matches its generator. See [`tools/p4g`](../../tools/p4g/README.md).

Contributed by [revvv991](https://github.com/revvv991). The module follows the Persona 3 Portable one by [jschroeder1](https://github.com/jschroeder1). Code: GPL-3.0-or-later.
