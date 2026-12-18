# Sea of Stars tools

Generators and build steps for the [Sea of Stars companion](../../packages/SeaOfStars/README.md),
title `01008C0016544000`, game 3.0.60151a (update `v983040`, main build
`A98AED47B317106CCE87C4A68291621600000000000000000000000000000000`).

The module source is in [`native/modules/sea-of-stars/`](../../native/modules/sea-of-stars/): `companion.c`, its tests
`test_companion.c`, the game-thread helper `touch_guest.c` with the shared mailbox layout `touch_abi.h`, and three
lookup headers. `charted_areas.h` maps level ids to chart bounds, `menu_icons.h` maps item and move ids to picture
file names, and `enemy_portraits.h` maps atlas and palette hashes to picture file names. The headers hold no pixels,
fonts or game text; the pictures they name are made by the player from their own game files.

| File | What it does | Needs game files |
|---|---|---|
| `package.py manifest` | Writes `packages/SeaOfStars/dualscreen/manifest.json`, the HUD icons (`hud_icons.py`, drawn in code) and the chart marker atlas | no |
| `package.py module` | Builds the stripped Android arm64 module and runs the tests on this machine | no |
| `package.py load-plan` | Writes `packages/SeaOfStars/dualscreen/guest/<build>/load-plan.json` (format 2, mailbox 4096 bytes) with `build_touch.py` | the update's main NSO, or with `--layout` only the seven layout numbers of its header |
| `make_charts.py`, `make_navigation.py` | Draw the area charts and find save points and exits | yes |
| `extract_portraits.py`, `extract_icons.py`, `extract_enemies.py`, `extract_fonts.py` | Copy party portraits, item and move icons, enemy portraits and the two bitmap fonts | yes |
| `package.py user-folder` | Puts all of that into a user folder, with `charts/map-areas.json` | yes (the outputs above) |
| `package.py headers` | Regenerates the three lookup headers (maintainers only) | yes (the outputs above) |

Python 3.10 or newer with Pillow; the game-file steps also need UnityPy and lz4. The module steps need an LLVM
toolchain with Clang, LLD and llvm-strip (the Android NDK's `toolchains/llvm/prebuilt/<host>/bin` has them) and the
SDK headers of an Eden Duo checkout (`<checkout>/src`, holding `core/mods/dsmod_module_abi.h`).

## Build the package

```sh
python3 tools/sea-of-stars/package.py manifest
python3 tools/sea-of-stars/package.py module --sdk <Eden Duo checkout>/src --llvm-bin <llvm bin> --out out/sos
SEA_OF_STARS_DUMP=<dump> python3 tools/sea-of-stars/package.py load-plan --llvm-bin <llvm bin>
GAMES=sos SOS_ANDROID_SO=out/sos/01008C0016544000.so tools/build_release.sh out/
```

The load plan is made once from the main NSO and committed; the release script only packs it.

## Make the user folder (players)

Set `SEA_OF_STARS_DUMP` to a folder holding your own dump of game 3.0.60151a:

| Path | Contents |
| --- | --- |
| `base/romfs/Data/StreamingAssets/aa` | The base game's Unity addressables |
| `update/fake/Data/StreamingAssets/aa` | The update's Unity addressables |
| `update/exefs/main` | The update's main NSO |

Then, from this folder (the chart step can take several minutes):

```sh
python3 -m pip install Pillow UnityPy lz4
python3 make_charts.py
python3 make_navigation.py
python3 extract_portraits.py
python3 extract_icons.py
python3 extract_enemies.py
python3 package.py user-folder --out out
```

`out/user/01008C0016544000/` is the user folder; copy its contents as the package README says. It refuses a dump whose
pictures would not match the names in the committed headers. It also writes the game's two bitmap faces to `fonts/`;
the package uses Copy 10/56 (`package.py manifest --font kroeger` or `--font builtin` picks another face for a build of
your own). Without the fonts the page uses the runtime's own lettering. Keep the user folder with your own game files:
it is made from them and is not for sharing.
