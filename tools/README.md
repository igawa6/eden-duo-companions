# Tools

| Path | What it does |
|------|--------------|
| `build_dualscreen_package.py` | Packs a `packages/<Game>/` directory plus optional native modules into a reproducible `<TITLEID>.dsmod.zip`. It validates the package first: `file:` references, module sha256 pins, build IDs and JSON. |
| `companion_text.py` | Builds the caption files (`assets/text/<language>.msbt`) of a package that follows the game's language from `tools/<game>/companion_text.json`, and points a generated page at them. Add a language there. `--check` verifies the files. |
| `compact_zip.py` | Rewrites `dualscreen/manifest.json` inside an archive without whitespace, then refuses package metadata over 4 MiB, or over 8 MiB at `min_runtime` 27 (PACKAGE_FORMAT.md section 5). |
| `build_release.sh` | Builds release archives with their release names, `<TITLEID>-<Name>DS-<version>.dsmod.zip`. `GAMES` picks a subset. |
| `p5r/` | Persona 5 Royal page generators: manifest, art recipe table and package directory. See [`p5r/README.md`](p5r/README.md). |
| `cotl/` | Cult of the Lamb manifest and table generators. See [`cotl/README.md`](cotl/README.md). |
| `p3p/` | Persona 3 Portable manifest and code-fingerprint generators, plus bounded NSO, save and archive readers. See [`p3p/README.md`](p3p/README.md). |
| `dread/` | Metroid Dread page generator, the asset-free conversion and the Python reference for the module's map generator. See [`dread/README.md`](dread/README.md). |
| `links-awakening/` | Notes on the Link's Awakening package, which is maintained by hand. |
| `mk8d/` | Mario Kart 8 Deluxe page generator: manifest and per-build data files. See [`mk8d/README.md`](mk8d/README.md). |
| `wonder/` | Super Mario Bros. Wonder page generator: manifest and per-build data files. See [`wonder/README.md`](wonder/README.md). |
| `luminescent-platinum/` | Pokémon Brilliant Diamond / Shining Pearl (Luminescent Platinum) page and guest load-plan generators, string tables and manifest tests. |
| `ctr/` | Crash Team Racing Nitro-Fueled page generator. |
| `dq3/` | Dragon Quest III HD-2D Remake page and guest load-plan generators, with the load-plan test. |
| `za/` | Pokémon Legends: Z-A manifest, Android package, and guest load-plan generators. See [the build guide](za/README.md). |
| `chained-echoes/` | Chained Echoes page generator. |
| `xenoblade-chronicles-3/` | Xenoblade Chronicles 3 manifest generator and format-2 guest load-plan builder. See [`packages/XenobladeChronicles3/README.md`](../packages/XenobladeChronicles3/README.md). |
| [`spira/`](spira/) | FINAL FANTASY X/X-2 HD Remaster · Build the Android module, run synthetic tests and generate the touch layout. [Instructions](../packages/Spira/README.md) |
| `ffpr/` | FINAL FANTASY I-V (Pixel Remaster): build, test and packaging script, page generator and offset generators. See [`ffpr/README.md`](ffpr/README.md). |
| `sea-of-stars/` | Sea of Stars: page generator, module build and test, guest load-plan builder, and the tools that make the player's user folder from their own game files. See [`sea-of-stars/README.md`](sea-of-stars/README.md). |
| `fantasy-life-i/` | FANTASY LIFE i: The Girl Who Steals Time page generator (`gen_manifest.py`, standard library only). See [`packages/FantasyLifeI/README.md`](../packages/FantasyLifeI/README.md). |

## Requirements

- Python 3.10 or newer.
- [Pillow](https://pypi.org/project/Pillow/), for `p5r/`, `dread/bctex_decode.py` and `dread/dread_af/cmp_live*.py`.
- [mercury-engine-data-structures](https://pypi.org/project/mercury-engine-data-structures/) (which brings `construct`), only for the Dread romfs tools in `dread/`.
- `llvm-strip`, for `p5r/build_pkg_af.sh`.
- `sha256sum`, `mktemp` and bash, for the shell scripts.

`build_dualscreen_package.py`, `compact_zip.py`, `build_release.sh`, `mk8d/gen_manifest.py`, `wonder/gen_manifest.py` and `p3p/gen_manifest.py` need only the Python standard library.

## Building the release archives

The native modules are built from this repository’s `native/modules` source tree. Each module's output is named after its title ID:

```sh
cmake -S native/modules -B build-mods -G Ninja -DCMAKE_BUILD_TYPE=Release \
  -DEDEN_SOURCE_ROOT="/absolute/path/to/eden-duo"
ninja -C build-mods dsmod-p5r dsmod-dread dsmod-mk8d dsmod-wonder dsmod-acnh dsmod-fe3h dsmod-isaac
llvm-strip --strip-all -o p5r-linux.so build-mods/01005CA01580E000.so
llvm-strip --strip-all -o dread-linux.so build-mods/010093801237C000.so
llvm-strip --strip-all -o mk8d-linux.so build-mods/0100152000022000.so
llvm-strip --strip-all -o wonder-linux.so build-mods/010015100B514000.so
llvm-strip --strip-all -o acnh-linux.so build-mods/01006F8002326000.so
llvm-strip --strip-all -o fe3h-linux.so build-mods/010055D009F78000.so
llvm-strip --strip-all -o isaac-linux.so build-mods/010021C000B6A000.so
```

The module tree is a standalone CMake project. It takes fmt and nlohmann_json headers from Eden
Duo's CPM cache (`.cache/cpm`), so configure Eden Duo once first. Build the `android-arm64-v8a`
variants the same way with the Android NDK toolchain file (`-DANDROID_ABI=arm64-v8a
-DANDROID_STL=c++_static`). See [native/README.md](../native/README.md) for the complete target list, SDK compatibility,
tests and Android commands. Then, from this repository:

```sh
P5R_LINUX_SO=p5r-linux.so P5R_ANDROID_SO=p5r-android.so \
DREAD_LINUX_SO=dread-linux.so DREAD_ANDROID_SO=dread-android.so \
MK8D_LINUX_SO=mk8d-linux.so MK8D_ANDROID_SO=mk8d-android.so \
WONDER_LINUX_SO=wonder-linux.so WONDER_ANDROID_SO=wonder-android.so \
ACNH_LINUX_SO=acnh-linux.so ACNH_ANDROID_SO=acnh-android.so \
FE3H_LINUX_SO=fe3h-linux.so FE3H_ANDROID_SO=fe3h-android.so \
ISAAC_LINUX_SO=isaac-linux.so ISAAC_ANDROID_SO=isaac-android.so \
GAMES="p5r dread la mk8d wonder acnh fe3h isaac" \
tools/build_release.sh dist
```

`build_release.sh` takes the build IDs from each package's manifest and pins each module's sha256
in `package.json` and `dualscreen/manifest.json`. The archives are reproducible: the same inputs
give byte-identical zips. To build only some archives, list them in `GAMES`, for example
`GAMES="mk8d" MK8D_LINUX_SO=... MK8D_ANDROID_SO=... tools/build_release.sh dist`.

## Metroid Prime Remastered

Build `dsmod-mpr` for Linux and Android arm64, strip each platform's library, and package only
this companion with:

```sh
GAMES="mpr" MPR_LINUX_SO=mpr-linux.so MPR_ANDROID_SO=mpr-android.so \
  tools/build_release.sh dist
```

`MPR_VERSION` overrides the companion version (default `1.0.0`). The package declares runtime 17
and supports only the game version 1.0.0 build listed in its manifest; it is not in the default
`GAMES` list. See
[`../packages/MetroidPrimeRemastered/README.md`](../packages/MetroidPrimeRemastered/README.md).

## Game files

None of these tools needs game files to build a release archive from the committed packages. The
generators in `p5r/` and `dread/` read **your own** game files (an unpacked romfs) only to
regenerate a manifest or to check the modules' output. Their paths are set through environment
variables (`P5R_*`, `DREAD_ROMFS`). Nothing they read is written into a package except our own
layout values and romfs references.

## Animal Crossing, Fire Emblem and Isaac

Their package sources are in `packages/AnimalCrossingNH`,
`packages/FireEmblemThreeHouses` and `packages/BindingOfIsaac`. They require
Eden Duo 1.1.0. Build `dsmod-acnh`, `dsmod-fe3h` and `dsmod-isaac` from
this repository’s native-module CMake tree, then strip each platform's library.
Pass `ACNH_LINUX_SO` / `ACNH_ANDROID_SO`, `FE3H_LINUX_SO` / `FE3H_ANDROID_SO`
and `ISAAC_LINUX_SO` / `ISAAC_ANDROID_SO` to `tools/build_release.sh`.
Use `GAMES="acnh fe3h isaac"` to build only the three new packages.
The supplied manifests and data tables are the 1.0.0 package sources.
Isaac's English EID data is credited in the main README.

## Pokémon, Crash Team Racing, Dragon Quest III and Chained Echoes

Their package sources are in `packages/LuminescentPlatinum`, `packages/LuminescentPlatinumPearl`,
`packages/CrashTeamRacingNitroFueled`, `packages/DragonQuest3HD2D` and `packages/ChainedEchoes`.
Build `dsmod-lp`, `dsmod-lp-pearl`, `dsmod-ctr`, `dsmod-dq3` and `dsmod-ce`, strip each platform's
library, and pass `LP_*_SO`, `LP_PEARL_*_SO`, `CTR_*_SO`, `DQ3_*_SO` and `CE_*_SO` to
`tools/build_release.sh` (`GAMES="lp lp-pearl ctr dq3 ce"`). The two Pokémon packages pin their
module hashes in the manifest and need Eden Duo 1.2.0 (runtime 19); the other three need runtime 18.

## Persona 3 Portable

Build `dsmod-p3p` for Linux and Android arm64, strip each platform's library, and package only
P3P with:

```sh
GAMES="p3p" P3P_LINUX_SO=p3p-linux.so P3P_ANDROID_SO=p3p-android.so \
  tools/build_release.sh dist
```

`P3P_VERSION` overrides the companion version (default `1.0.0`). The package declares runtime 19
and supports only the base-game build listed in its manifest. All features were tested on an
AYN Thor with Eden Duo 1.3.2.2; full multilingual support is not claimed. See
[`p3p/README.md`](p3p/README.md) for the generator, standalone tests and English-resource limitations.

## FINAL FANTASY RESONANCE

Build `dsmod-ffr` for Linux and Android arm64, strip each platform's library, and package only
this companion with:

```sh
GAMES="ffr" FFR_LINUX_SO=ffr-linux.so FFR_ANDROID_SO=ffr-android.so \
  tools/build_release.sh dist
```

`FFR_VERSION` overrides the companion version (default `1.0.13`). The package declares runtime 25
and supports only update 1.0.1. The manifest is generated by `ffr/gen_manifest.py` (standard
library only). See [`ffr/README.md`](ffr/README.md) for the development tools.

## The Legend of Zelda: Tears of the Kingdom

Build `dsmod-totk` (or `totk/build_module.sh`) for Linux and Android arm64, strip each library, then package it with

```sh
GAMES="totk" TOTK_LINUX_SO=totk-linux.so TOTK_ANDROID_SO=totk-android.so tools/build_release.sh dist
```

`TOTK_VERSION` overrides the version (default `1.0.0`). The package supports game version 1.4.3 only and declares
runtime 22. `totk/gen_manifest.py` writes the manifest (standard library only). The pictures, font and item text are
not in the package: the player builds an art pack from their own RomFS with `totk/make_art.py` and puts it in the
title's `user:` folder (`totk/push_art.sh` does that over adb); see
[`../packages/TearsOfTheKingdom/README.md`](../packages/TearsOfTheKingdom/README.md). Parts of these tools are ported
from TotK Native (MIT), see `packages/TearsOfTheKingdom/dualscreen/NOTICE-TotKNative.txt`.
