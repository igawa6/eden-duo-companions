# Metroid Prime Remastered companion

Title `010012101468C000`, base game version 1.0.0 (v0), main build
`67C9CA1428222752F951021464A7B3597EB98FEC`. Requires Eden Duo 1.1.0 or newer
(runtime 17). The module is pinned to this exact build and refuses other builds. Current
package: `1.0.0`.

The companion provides:

- a live, player-centred map built at runtime from the player's own CMAP and ROOM data, including
  room geometry, adjacent rooms, doors, pickups and Chozo Artifacts;
- energy, energy tanks, missiles and power bombs;
- touch selectors for acquired beams and visors that follow the game's **Swap Beam and Visor**
  setting automatically when a save loads and when the pause menu closes;
- an Inventory browser for upgrades, equipment and ammo capacities;
- a Log Book browser for completed scans and their text;
- configurable pickup visibility and a target-information popup.

The live energy, ammo, beam, visor and player data, map selection and rotation, room transitions,
pickup collection, Inventory and Log Book were tested on an AYN Thor with Eden Duo 1.4.0. The
companion is fail-closed: unsupported builds do not expose memory values, and live data remains
hidden until its complete validation route passes.

Development build `1.0.4-dev` adds the game's Save Station, Missile Station, elevator, and
directional arrow icons to the active room and visible direct neighbors. The bottom map uses
the game's authored marker positions and visibility rules and displays a larger Samus marker.

## Package contents

| Path | Purpose |
|---|---|
| `dualscreen/manifest.json` | Pages, widgets, settings and actions. |
| `dualscreen/67C9CA1428222752.json` | Exact-build declarative memory points. |
| `native/modules/010012101468C000.cpp` | Build gate, live readers, RomFS decoders and generated map/images. |
| `native/modules/mpr_pak_paths.inc` | Game file paths only, used to locate the player's PAK files. |

The package contains only companion-authored UI art. Game icons, map geometry, scan text and
other game content are decoded at runtime from the player's own game files; no extracted game
assets are included.

## Rebuilding

Build the native module for Linux and Android arm64, strip both outputs, then package it through
the repository release script:

```sh
cmake -S native/modules -B build-mpr -G Ninja \
  -DEDEN_SOURCE_ROOT=/absolute/path/to/eden-duo -DEDEN_MPR_STANDALONE=ON \
  -DCMAKE_BUILD_TYPE=Release
cmake --build build-mpr --target dsmod-mpr
llvm-strip --strip-all build-mpr/010012101468C000.so

GAMES="mpr" MPR_LINUX_SO=build-mpr/010012101468C000.so \
  MPR_ANDROID_SO=/path/to/android/010012101468C000.so \
  tools/build_release.sh dist
```

For Android, configure the same source tree with the NDK toolchain,
`-DANDROID_ABI=arm64-v8a -DANDROID_PLATFORM=android-24 -DANDROID_STL=c++_static`, then strip the
result with the NDK's `llvm-strip`.

## Credits and license

- Companion by [dhjohn0](https://github.com/dhjohn0).
- The PAK path list is generated from PrimeRecomp's `romfs_files.h` and remains under its MIT
  license; see `native/modules/NOTICE-MetroidPrimeRemastered.txt`.
- Metroid Prime Remastered by Nintendo and Retro Studios. This fan project is not affiliated
  with or endorsed by Nintendo, Retro Studios or the Eden project.

Companion code and authored package assets: GPL-3.0-or-later, except the MIT-licensed path list
noted above.
