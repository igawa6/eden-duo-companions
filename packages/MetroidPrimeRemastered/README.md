# Metroid Prime Remastered companion

Title `010012101468C000`, game version 1.0.0 (main build
`67C9CA1428222752F951021464A7B3597EB98FEC`). Companion 1.0.0, by
[dhjohn0](https://github.com/dhjohn0). Requires Eden Duo 1.1.0 or newer (runtime 17).

The companion only reads the game. It never writes game memory or patches game code. Touching a
beam, visor or map button sends the same controller buttons you would press yourself.

What it shows:

- a live map around Samus, built at run time from your own game files: the room you are in, the
  rooms next to it, doors, pickups, Chozo Artifacts and the game's own map icons (Save Stations,
  Missile Stations, elevators). It turns with Samus, also in Morph Ball;
- energy, energy tanks, missiles and power bombs;
- touch buttons for the beams and visors you have, following the game's Swap Beam and Visor
  setting. They are off outside gameplay;
- the Inventory: upgrades, suits, visors, movement and Chozo Artifacts, with the game's own
  descriptions;
- the Log Book: your completed scans by category, with their text from the game, and an optional
  popup when you lock on to something you have scanned;
- settings: which pickups the map shows, the lock-on popup, and a frame rate cap for the map.

Game version 1.0.0 only. On any other version the companion says so and shows no live values.
Live values stay hidden until every reading checks out. Tested by dhjohn0 on an AYN Thor with
Eden Duo 1.4.0.

## Package contents

| Path | Purpose |
|---|---|
| `dualscreen/manifest.json` | Pages, widgets, settings and actions. |
| `dualscreen/67C9CA1428222752.json` | Memory points for game version 1.0.0. |
| `dualscreen/arm-cannon/`, `dualscreen/menu/`, `dualscreen/settings-gear.png` | The companion's own pictures. See [ASSETS.md](ASSETS.md). |
| `native/modules/010012101468C000.cpp` | Build check, live readers, game file decoders, map and icon drawing. |
| `native/modules/010012101468C000_test.cpp` | Module test: module table, build check, start without game files. |
| `native/modules/mpr_pak_paths.inc` | Game file paths only, used to find the PAK files in your game. |

The package ships no game pictures, text or data. The map, its icons, the beam and visor icons
and the Log Book and Inventory text are read from your own game files. The companion's own
pictures are original art: the menu background comes from a committed script and the arm cannon
frame was made with an image generator, with no game pictures or files as input
([ASSETS.md](ASSETS.md)). The item and area names in the module are short English labels.

## Rebuilding

Build the native module for Linux and Android arm64, strip both, then package it with the
repository release script:

```sh
cmake -S native/modules -B build-mpr -G Ninja \
  -DEDEN_SOURCE_ROOT=/absolute/path/to/eden-duo -DEDEN_MPR_STANDALONE=ON \
  -DCMAKE_BUILD_TYPE=Release -DBUILD_TESTING=ON
cmake --build build-mpr --target dsmod-mpr mpr-module-test
ctest --test-dir build-mpr -R dsmod-mpr
llvm-strip --strip-all -o mpr-linux.so build-mpr/010012101468C000.so

GAMES="mpr" MPR_LINUX_SO=mpr-linux.so MPR_ANDROID_SO=mpr-android.so \
  tools/build_release.sh dist
```

For Android, configure the same source tree with the NDK toolchain,
`-DANDROID_ABI=arm64-v8a -DANDROID_PLATFORM=android-24 -DANDROID_STL=c++_static`, then strip the
result with the NDK's `llvm-strip`.

## Credits and license

- Companion by [dhjohn0](https://github.com/dhjohn0).
- The PAK path list comes from PrimeRecomp's `romfs_files.h` and stays under its MIT license; see
  `native/modules/NOTICE-MetroidPrimeRemastered.txt`.
- Metroid Prime Remastered is by Nintendo and Retro Studios. This fan project is not affiliated
  with or endorsed by Nintendo, Retro Studios or the Eden project.

Code and the companion's own pictures: GPL-3.0-or-later, except the MIT path list above.
