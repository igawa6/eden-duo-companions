# FINAL FANTASY I-V (Pixel Remaster) companion tools

Build, test and packaging tools for the five companions in `packages/FinalFantasyI` to `packages/FinalFantasyV`. Their C sources are in [`native/modules/ffpr/`](../../native/modules/ffpr/). These modules are plain C and are built by `build_all.py` here, not by the CMake tree in `native/modules`.

| File | What it does |
| --- | --- |
| `build_all.py` | For each of the five games: compiles the Android arm64 module, compiles the simulated-memory test program for the PC and runs it, checks the module (ELF64 AArch64 shared object, exactly the three `eden_dsmod_get_*` entry points, no imports), generates the manifest, writes `<TITLEID>-FF<roman>_Live_Map_and_HP-<version>.dsmod.zip` (for example `01000EA014150000-FFI_Live_Map_and_HP-2.2.0.dsmod.zip`) and opens the package again to check it. |
| `dashboard.py` | The page generator. `live_manifest()` returns the whole `dualscreen/manifest.json` for one game: the Map page (minimap or world map, enemy list in battle, party column), the Party, Stats and Enemies pages, the screen-off page, nine themes, the saved switches and the actions. Standard library only. Imported by `build_all.py`. |
| `make_extras.py` | Generates `native/modules/ffpr/ff<n>/extras_profile.h` and `extras_report.json` for all five games from a local IL2CPP dump: field offsets, type slots and enum numbers for the enemy list, ailments, target highlight, landmarks, details, party info, chests, battle opening, experience, encounter counter and the stitched map. A class, field or enum that is missing or ambiguous turns its feature off (`FEATURE_... 0`) and is listed in the report; nothing is guessed. |
| `make_profiles.py` | Generates `game_profile.h`, `world_profile.h` and `info.json` for FINAL FANTASY II to V from a local dump: the build gate, the party and map field offsets, and for each world map picture the place of its bytes in the game's bundle and a checksum. FINAL FANTASY I keeps the same values by hand in `ffi_live.c` and `ffi_world.h`. |
| `re_tools/disasm.py` | Disassembles one function of a locally dumped main NSO and labels calls with names from the IL2CPP `script.json`. |
| `re_tools/xref.py` | Lists the functions that call a given function. |
| `re_tools/find.py` | Lists the addresses of the FINAL FANTASY I methods and type slots the companion relies on (reads ff1-update/il2cpp/script.json). |
| `re_tools/verify_semantics.py` | Checks, per game, that the game's own code reads the fields the companion relies on in the way the companion assumes. |
| `re_tools/verify_new_features.py` | The same kind of check for the fields added in 2.0.0, 2.1.0 and 2.2.0. |

The tools in `re_tools/` read your own dump and print parts of the game's code. Their output is for your own PC and must not be committed or posted.

## What has been tested

- Host: Peanuts Native 0.2.0 on an AYN Thor. Not tested on Eden Duo.
- Only FINAL FANTASY I has run on the device, in versions 0.4.0, 1.0.0 and 2.0.0.
- Versions 2.1.0 (the stitched scrolling town map) and 2.2.0 are tested on a PC only, against simulated game memory.
- FINAL FANTASY II-V have never run on a device.
- Each package declares min_runtime 25 (Peanuts Native runtime numbering).

## Requirements

- Python 3. `build_all.py` and `dashboard.py` need only the standard library.
- An LLVM toolchain with clang for `aarch64-linux-android` (the module), `lld` and `llvm-readelf`, and a C compiler for the test programs on the build machine (see `FFPR_HOST_CC` below). One llvm-mingw release with the Android target was used here, on Windows.
- The companion SDK headers `core/mods/dsmod_module_abi.h` and `core/mods/dsmod_module_extensions.h` from the host's source tree.
- Only for regenerating headers: your own game dump (see below). `make_profiles.py` also needs the `UnityPy` and `lz4` Python packages. `re_tools/disasm.py` needs `capstone`.

No game files are needed to build, test or package: the generated headers for the supported builds are committed.

## Build and test

```sh
FFPR_LLVM_BIN=/path/to/llvm/bin python tools/ffpr/build_all.py --sdk /path/to/eden-duo/src
```

On Windows PowerShell: `$env:FFPR_LLVM_BIN = 'C:\path\to\llvm\bin'; python tools\ffpr\build_all.py --sdk C:\path\to\eden-duo\src`.

| Setting | Meaning |
| --- | --- |
| `--sdk`, `FFPR_SDK_INCLUDE` | The folder that holds `core/mods/`. `EDEN_SOURCE_ROOT` is used as `<root>/src` when neither is given. Required. |
| `--out` | Build folder. Default: `build/ffpr` at the repository root. |
| `FFPR_LLVM_BIN` | The toolchain's `bin` folder. Unset: the tools are taken from PATH. |
| `FFPR_HOST_CC` | The compiler for the tests. Unset: `x86_64-w64-mingw32-clang` on Windows if the toolchain has it, else `clang`. |
| `FFPR_RUNTIME_PARSER` | Optional: the runtime's `mod_manifest.cpp`. When set, every manifest key must be one that parser reads. Unset: that one check is skipped. |

For each game the script prints one line with the package name, the module size, the widget count and "3 test groups passed". It stops with an error if a compile fails, a test group does not pass, the module exports or imports anything unexpected, or the package does not match the checks.

The tests (`test_ffi_live.c` for FINAL FANTASY I, `test_live.c` for II to V, both with `test_extras.h`) compile the module source into a PC program and feed it fake guest memory. The three groups are:

1. Build gate, HP, KO and maximum HP, field and world map readback, marker and scene changes.
2. and 3. The battle, party, statistics, landmark and stitched-map logic, once for each of the two table layouts of the game's dictionaries.

The test program also prints every value name the module publishes. `build_all.py` uses that list to check that every value a widget waits for is really published, and that every theme is complete on every page.

Two layout checks run on every manifest. Contrast: every text, in every theme, is checked against each background that can be under it (the gates of both are respected), and must reach 3:1 at text scale 4 or more and 4.5:1 at scale 3 or less; a text that `fit_text` may shrink counts at its smallest scale. Only the screen-off page's dim "Tap to wake" is exempt. Overlap: on the Party, Stats, Enemies and screen-off pages no two texts may overlap at their widest (`WORST_TEXT` and `WORST_NUMBER` in `build_all.py`, else the wrap width) unless their gates are never set together (`EXCLUSIVE` and `EXCLUSIVE_KEYS`). The Map page as a whole is left out of the overlap check: its map and battle states share one panel by design. Its enemy rows are checked on their own (name, HP numbers at five digits, the last hit and "Defeated" must not meet), and its parked-vehicle squares must be drawn before the landmark squares, with a "Vehicle" legend entry gated on `vehicle.any`. The Party page's card grid is checked as well, including FINAL FANTASY II's cards, which have no Lv and EXP line.

For FINAL FANTASY I and II (one of each module source) the tests are built and run once more with `FFPR_TEST_WITHOUT_VEHICLES`, which switches the vehicle markers off; they must still pass and publish no vehicle value ("tests also pass with the vehicle markers switched off").

What the tests prove is the logic. They cannot prove that the running game keeps its data where its program file says, or how the page looks on a screen.

Run with two arguments, the test programs also decode the world maps from your own romfs (`test_ffi_live <bundle> <out.rgba>`, `test_live <romfs root> <out folder>`); `build_all.py` never does this. Their output is game art and stays on your machine.

## Packaging and the committed manifests

Each manifest carries the SHA-256 of its module, so the committed manifests belong to the modules this build produces: with llvm-mingw 20261202 the build reproduces the 2.2.0 packages byte for byte. The modules are packaged as the linker wrote them (not stripped; they hold no debug sections and no build paths). Package them only with `build_all.py`, not with `tools/build_dualscreen_package.py` or `tools/build_release.sh`: that packager refuses any library that still has a `.symtab` section, and the committed manifests pin the SHA-256 of these unstripped modules.

## Supported builds

| Game | Title ID | Update | Main NSO build ID |
| --- | --- | --- | --- |
| FINAL FANTASY I | `01000EA014150000` | v262144 (1.2.0) | `6B0BD4F481C4114952B2702DEFC18BCD` |
| FINAL FANTASY II | `01006B7014156000` | v196608 (1.2.0) | `C3E3F12D5C46367DA151BE3710FE2B84` |
| FINAL FANTASY III | `01002E2014158000` | v196608 (1.2.0) | `A2FD98846A80B5918DAB52822AD807AE` |
| FINAL FANTASY IV | `01004B301415A000` | v262144 (1.2.0) | `820F132913929855E52B88C24D6AEF22` |
| FINAL FANTASY V | `0100AA201415C000` | v327680 (1.2.0) | `398E519CEA82A9BD850888B1B04FCCBC` |

## Regenerating the per-game headers from your own dump

The headers in `native/modules/ffpr/ff1` to `ff5` belong to the builds above. For another game update they must be generated again from a dump you make from your own copy of the game.

1. Prepare one folder that holds `ff1-update` ... `ff5-update` and pass it with `--dumps <folder>` to the two generators, or set `FFPR_DUMPS` (the re_tools read only `FFPR_DUMPS`). Each `ff<n>-update` holds:
   - `exefs/main`: the game's main NSO. Only its build ID is read.
   - `il2cpp/dump.cs`, `il2cpp/script.json` and `il2cpp/il2cpp.h`: the output of an IL2CPP dumper run on your own `main` and `global-metadata.dat`.
   - For `make_profiles.py` only (II to V): `romfs/` with the game's asset bundles, and `gps.csv`, the game's GPS table exported with the columns `id`, `map_id`, `asset_name` and `gps_screen`.
2. Run `python tools/ffpr/make_profiles.py --dumps <folder>` (II to V), then `python tools/ffpr/make_extras.py --dumps <folder>` (all five; add `3` to do only FINAL FANTASY III).
3. Read the line `make_extras.py` prints for each game. Every feature should say `ok`. A feature that says `MISSING` is compiled out, and `extras_report.json` says which class or field was not found.
4. For FINAL FANTASY I, put the new build ID and offsets into `ffi_live.c` and `ffi_world.h` by hand. `build_all.py` refuses to build when the build ID in `extras_profile.h` and the one in the module source differ.
5. Run `build_all.py --sdk <folder>`. Then check the result against the game's own screens before trusting it; `re_tools/verify_semantics.py` and `re_tools/verify_new_features.py` repeat the code checks against your dump.

The generated headers hold offsets, enum numbers, block positions and checksums only. Do not commit anything else from a dump: no `dump.cs`, no `script.json`, no bundles, no pictures, no binaries and no keys.
