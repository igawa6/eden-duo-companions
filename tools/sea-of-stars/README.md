# Sea of Stars Thor Companion

For Switch title `01008C0016544000`, game version **3.0.60151a** (update `v983040`).
Companion **3.3.0** checks all 32 bytes of this update's main NSO build ID.

```text
A98AED47B317106CCE87C4A68291621600000000000000000000000000000000
```

The package requires companion runtime 25 and currently builds an Android ARM64 module.
The contributor tested the original 2.2.1 build using Peanuts Native 0.2.1 on an AYN Thor.
The build from this directory reads locally generated artwork and chart data from the player's user folder.

- Follow the party's live HP and MP during exploration and combat.
- Browse the charts, gear, skills, bag, relics, lineup and bestiary on the touchscreen.
- Inspect combatants, action timing, locks, shields and affinities when the game exposes the corresponding state.
- Use the native menu shortcuts when the guest helper is unavailable.

## Version 3.3.0

Each chart keeps three waypoint slots for this session. Select A, B or C.
Gold marks saved slots and teal marks the active slot. Tap Pin and then a
position on the map, or tap Here on an empty slot to mark your position.
Clear removes only the active pin. Switching slots cancels a pending tap.
Only the selected pin appears. The compass gives a straight-line bearing and
distance in chart units when the player is on that chart. It ignores obstacles.

In battle, open Threats and choose Next turn or Lowest HP. The HP order uses
current HP, with the countdown breaking ties. Tap an enemy for details.

## Version 3.2.0

Tap Recap, then Older or Newer to browse the five latest encounters in this
session, including the current fight. Tap Party to restore the status card.
With up to three members, the recap identifies the enemy with the largest
observed HP drop and shows its portrait when available. Four members leave
space for the totals only. A new encounter returns to the party view.

Tap Gold to toggle between the balance and the change since the first valid
balance this session. Loading another save can affect this difference. Tap
Species in the session footer to open the Bestiary.

## Version 3.1.0

Tap the party focus card to switch between party status and the enemy HP
recap during or after an encounter. The recap tracks observed HP loss, healing
and the largest single drop between samples. Several hits can occur between
samples. The next fight resets these totals. This card fits up to four party members.

Skills shows how many casts the selected member can afford and the remaining MP
after one cast. It uses the displayed MP cost only and excludes combo moves.
Outside Chart, the footer counts battles and distinct recorded species for this session.

## Version 3.0.0

The party sidebar shows total HP and MP for up to six members. Bars appear only
when every member has a known maximum for that stat. With up to four members,
the sidebar highlights the lowest HP percentage, or the lowest current MP if
HP limits are unknown. Battle counters replace the field shortcuts during combat.

Skills with an orange mark cost more MP than the selected character has.
Select a move to see the shortfall. Combo costs are separate.

## Build from your own game files

The three checked-in headers let you compile `companion.c` and run `test_companion.c`
with the SDK before extracting any game files. `charted_areas.h` maps level IDs to
chart bounds. `menu_icons.h` maps item and move IDs to local icon filenames.
`enemy_portraits.h` maps atlas and palette hashes to local portrait filenames.
The headers contain no pixels, fonts or localized strings. The full packaging
steps below regenerate the headers and require the player's own dump.

Use Python 3.10 or newer with Pillow, UnityPy and lz4, an LLVM toolchain with Clang and LLD, and
the companion SDK headers from the Eden Duo source tree. The include directory passed to
`--sdk` must contain `core/mods/dsmod_module_abi.h` and
`core/mods/dsmod_module_extensions.h`.

Set `SEA_OF_STARS_DUMP` to the directory containing these paths:

| Path | Contents |
| --- | --- |
| `base/romfs/Data/StreamingAssets/aa` | Base game's Unity addressables |
| `update/fake/Data/StreamingAssets/aa` | Update's Unity addressables, from its `fake` tree |
| `update/exefs/main` | Updated main NSO |

Run from this directory. Chart extraction can take several minutes.

```sh
python -m pip install Pillow UnityPy lz4
python make_charts.py
python make_navigation.py
python extract_portraits.py
python extract_icons.py
python extract_enemies.py
python package.py --sdk /path/to/eden-duo/src --llvm-bin /path/to/llvm/bin
```

The default build uses the game's Copy 10/56 bitmap font. Add `--font kroeger` to
`package.py` for Kroeger, or `--font builtin` for the runtime lettering. The two
bitmap faces are extracted from the local update into the title's user directory
under `fonts/`. Keep the metrics and PNG files together. No font data goes into
the mod ZIP.

Install the ZIP from `dist/` through the game's **Add-ons** menu. Copy the contents of
`dist/user/01008C0016544000/` into the title's `dualscreen/user/01008C0016544000/`
directory before launching. The root is `<app private files>/peanuts-rt/` for Peanuts Native
and the Eden Duo data directory for Eden Duo. Keep the local user data with your own game files.
