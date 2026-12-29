# Native companions

Game-specific C++ sources, tests and development tools live in [`modules/`](modules/).
They build independently of the emulator and are installed only through `.dsmod.zip` packages.
Link's Awakening is declarative and has no native module.

## Compatible host and dependencies

Use the igawa6 [Eden Duo](https://github.com/igawa6/eden-duo) checkout at `v1.2.0`
(commit `8c28fd5d745d1ba5756a85dee00f5587ce0b35ad`, runtime 19), or a tested SDK-compatible
successor.
The generic C ABI and header-only SDK stay in that repository. Select its absolute path with
`-DEDEN_SOURCE_ROOT=...`; the build fails clearly if the SDK is missing. A C ABI version alone
does not guarantee that every optional extension or helper is available in an older checkout.

Initialize its submodules and configure Eden Duo once to populate its dependency cache, following
the Eden Duo build instructions. Native builds reuse its fmt 12.1.0 and nlohmann/json 3.12.0
headers, zstd decoder sources and third-party BC/STB decoders. `EDEN_CPM_CACHE` can override the
cache location. No emulator library is linked. This source move does not change licenses.

Game-independent host headers remain available at their existing `core/mods/...` include paths.
Companion headers use local includes. Keep the native modules together: Fire Emblem uses Dread's
map utility and Persona 5's publication filter. These helpers are companion source, not host code.

## Linux and tests

Run from this repository:

```sh
cmake -S native/modules -B build-native-linux -G Ninja \
  -DEDEN_SOURCE_ROOT=/absolute/path/to/eden-duo \
  -DCMAKE_BUILD_TYPE=Release -DBUILD_TESTING=OFF
cmake --build build-native-linux --parallel 4 --target \
  dsmod-p5r dsmod-dread dsmod-mk8d dsmod-wonder dsmod-acnh dsmod-fe3h dsmod-isaac \
  dsmod-lp dsmod-lp-pearl dsmod-ctr dsmod-dq3 dsmod-ce dsmod-p3p dsmod-fee dsmod-mpr
```

To run the existing synthetic tests, configure another build with `-DBUILD_TESTING=ON`, build
its default target, then run `ctest --test-dir <build-directory> --output-on-failure`.
Tests requiring your own game dump skip without it, except `dsmod-isaac-reader`: it fails unless
its fixtures are configured (`ISAAC_ABP_IMAGE`, `ISAAC_REP_IMAGE`, `ISAAC_ROMFS`, `ISAAC_FILE`, from
the configure environment or `-D`), or `-DISAAC_FIXTURES_OPTIONAL=ON` reports it as skipped.
Test executables, fixtures and development tools stay in the source/build tree and are not
passed to the release package script.

Persona 3 Portable can also be configured on its own with `-DEDEN_P3P_STANDALONE=ON`.
With `-DBUILD_TESTING=ON`, the default build includes `p3p-module-test` and CTest registers it
as `dsmod-p3p`. See [the P3P tools](../tools/p3p/README.md) for standalone commands and compatibility.
Metroid Prime Remastered can be configured without the unrelated modules' CPM dependencies with
`-DEDEN_MPR_STANDALONE=ON`; build its `dsmod-mpr` target.

## Android arm64

```sh
cmake -S native/modules -B build-native-android -G Ninja \
  -DEDEN_SOURCE_ROOT=/absolute/path/to/eden-duo \
  -DCMAKE_TOOLCHAIN_FILE="$ANDROID_SDK_ROOT/ndk/28.2.13676358/build/cmake/android.toolchain.cmake" \
  -DANDROID_ABI=arm64-v8a -DANDROID_PLATFORM=android-24 -DANDROID_STL=c++_static \
  -DCMAKE_BUILD_TYPE=Release -DBUILD_TESTING=OFF -DEDEN_ACNH_BUILD_DIAGNOSTICS=OFF
cmake --build build-native-android --parallel 4 --target \
  dsmod-p5r dsmod-dread dsmod-mk8d dsmod-wonder dsmod-acnh dsmod-fe3h dsmod-isaac \
  dsmod-lp dsmod-lp-pearl dsmod-ctr dsmod-dq3 dsmod-ce dsmod-p3p dsmod-fee dsmod-mpr
```

Keep this build outside Gradle's `.cxx` directories. Use `c++_static` so the installed module does
not require a separately distributed `libc++_shared.so`. ACNH diagnostics default to off.

| Target | Library |
|---|---|
| `dsmod-p5r` | `01005CA01580E000.so` |
| `dsmod-p3p` | `0100DCD01525A000.so` |
| `dsmod-dread` | `010093801237C000.so` |
| `dsmod-mpr` | `010012101468C000.so` |
| `dsmod-mk8d` | `0100152000022000.so` |
| `dsmod-wonder` | `010015100B514000.so` |
| `dsmod-acnh` | `01006F8002326000.so` |
| `dsmod-fe3h` | `010055D009F78000.so` |
| `dsmod-fee` | `0100A6301214E000.so` |
| `dsmod-isaac` | `010021C000B6A000.so` |
| `dsmod-lp` | `0100000011D90000.so` |
| `dsmod-lp-pearl` | `010018E011D92000.so` |
| `dsmod-ctr` | `0100F9F00C696000.so` |
| `dsmod-dq3` | `01003E601E324000.so` |
| `dsmod-ce` | `0100C510166F0000.so` |
| `dsmod-ot0` (development, runtime 22) | `01005270232F2000.so` |
| `dsmod-cotl` (runtime 22) | `01002E7016C46000.so` |
| `dsmod-ffr` (runtime 25) | `0100606026F12000.so` |
| `dsmod-totk` (runtime 22, opt-in) | `0100F2C0115B6000.so` |
| `dsmod-rtdx` (runtime 18) | `01003D200BAA2000.so` |
| `dsmod-ff6` (runtime 25, opt-in) | `0100AA001415E000.so` |
| `dsmod-fli` (runtime 25, opt-in) | `0100755017EE0000.so` |
| `dsmod-sz` (runtime 17, opt-in) | `010035F022078000.so` |
| `dsmod-kirby` (runtime 17; research tools with `-DEDEN_KIRBY_BUILD_DEV=ON`, off by default) | `01006B601380E000.so` |
| `dsmod-mlb` (runtime 22; research tools with `-DEDEN_MLB_BUILD_DEV=ON`, off by default) | `01006D0017F7A000.so` |
| `dsmod-xc3` (runtime 25; the memory probe with `-DEDEN_XC3_BUILD_PROBE=ON`, off by default) | `010074F013262000.so` |
| `dsmod-xcom2` (runtime 25, opt-in, Android only) | `0100D0B00FB74001.so` |
| `dsmod-xcom2-wotc` (runtime 25, opt-in, Android only) | `0100D0B00FB74002.so` |

Strip each platform's library with the matching toolchain's `llvm-strip --strip-all` and pass
only those libraries to [`tools/build_release.sh`](../tools/build_release.sh), as documented in
[`tools/README.md`](../tools/README.md). Existing published APKs, archives and release tags are
unchanged by this repository move.

The opt-in `dsmod-ot0` target implements revealed local maps, native protagonist parts and adaptive Formation for Octopath Traveler 0
update 1.0.5. Its test targets are `dsmod-ot0-pak-test`, `dsmod-ot0-image-test`,
`dsmod-ot0-reader-test`, `dsmod-ot0-appearance-test`, `dsmod-ot0-exploration-test`,
`dsmod-ot0-map-test`, `dsmod-ot0-screen-test`, and `dsmod-ot0-test`; run with
`ctest --test-dir <build-directory> -R '^dsmod-ot0($|-)' --output-on-failure`.
Set `OT0_PAK` to your own merged `pakchunk0-Switch.pak` to additionally validate all pinned
members and real-asset ABI rendering. Private fixtures are optional and never packaged.
Package only this development companion with `GAMES=ot0`, `OT0_LINUX_SO` and
`OT0_ANDROID_SO`; see its [scope](../packages/OctopathTraveler0/README.md).

The opt-in `dsmod-ffr` target is the FINAL FANTASY RESONANCE companion for update 1.0.1. It reuses
the vendored ooz and the runtime's BC decoder. Its test target `dsmod-ffr-test` needs no game files:
`ctest --test-dir <build-directory> -R '^dsmod-ffr$' --output-on-failure`. Package it with
`GAMES=ffr`, `FFR_LINUX_SO` and `FFR_ANDROID_SO`; see [`tools/ffr/README.md`](../tools/ffr/README.md).
Its fast travel, item use, equipment, quest tracking and menu sounds use a format-2 guest helper, [`helper/ffr_guest_helper.S`](helper/ffr_guest_helper.S). The committed
`packages/FinalFantasyResonance/dualscreen/guest/<build>/load-plan.json` is built from it by `tools/ffr/build_helper_plan.py`,
from the player's own exefs `main`; the script checks every word of main the plan relies on.

The opt-in `dsmod-totk` target is The Legend of Zelda: Tears of the Kingdom 1.4.3. It is read-only and needs no
game files to test: `ctest --test-dir <build-directory> -R '^dsmod-totk$' --output-on-failure`. Package it with
`GAMES=totk TOTK_LINUX_SO=… TOTK_ANDROID_SO=… tools/build_release.sh`; see [`../packages/TearsOfTheKingdom/README.md`](../packages/TearsOfTheKingdom/README.md).

The opt-in `dsmod-xc3` target is the Xenoblade Chronicles 3 companion for version 2.2.0. Its tests need no game
files: `ctest --test-dir <build-directory> -R '^dsmod-xc3-' --output-on-failure`. The release module leaves out
the memory probe (`-DEDEN_XC3_BUILD_PROBE=ON` builds it in). Package it with `GAMES=xc3`, `XC3_LINUX_SO` and
`XC3_ANDROID_SO`; see [`../packages/XenobladeChronicles3/README.md`](../packages/XenobladeChronicles3/README.md).
Its skip travel, marker, class, art, skill, gem, accessory, Soul Tree, quest and quick-save actions use a
format-2 guest helper, [`helper/xc3_guest_helper.S`](helper/xc3_guest_helper.S). The committed
`packages/XenobladeChronicles3/dualscreen/guest/<build>/load-plan.json` is built from it by
`tools/xenoblade-chronicles-3/build_helper_plan.py`, from the player's own exefs `main`.

The opt-in `dsmod-ff6` target is the FINAL FANTASY VI (Pixel Remaster) companion for update v458752. It
writes nothing to the game except its one option, "Hide battle menu on top" (1.0.0 slides the Map picture between copies: it publishes the window onto the picture, `map.vx` / `map.vy` / `map.vz`, from the game's camera each sample; 0.9.1 turns the Map page the right way up and draws a facing arrow from the game's own minimap values, `map.dir` / `map.mx` / `map.my`; 0.9.0 adds the colour themes (flag `ff6.theme`, persisted; the page background and the base colour of every window are generated once per theme and gated on the flag) and a second layout pass, and publishes party/bparty `has_mp`, the status page layouts `party<i>.l3/.l4/.mp_l3/.mp_l4`, `enemy.layout`, `enemy<i>.st`, `bc.target` and `bc.empty`; 0.8.0 restyles every page from tools/ff6/gen_manifest.py and publishes ref.has_desc; 0.7.0: the package's guest helper `helper/ff6_guest_helper.S`, a format-2 load plan built by `tools/ff6/build_helper_plan.py` from the player's own `main`, `helper/FF6-HELPER.md`; the module only sets the option word and a lease in the helper's mailbox, `modules/ff6_helper_mailbox.h`) (0.3.1 publishes the battle values; 0.4.0 walks the game's own menu cursor through the runtime's gated button actions, the pattern of the FINAL FANTASY RESONANCE module; 0.5.0 adds read-only item, key item, esper and magic lists; 0.6.0 adds the Map page: the field minimap's render texture copied through the runtime's texture readback, `eden_dsmod_get_texture_extensions`). 1.0.1 compares the whole 32-byte build ID and reads one game file: the waiting page's picture, `module:ff6art:1`, is the gallery Texture2D in `romfs:/Data/StreamingAssets/aa/Switch/gl_ff6_c002_c00_assets_all.bundle`, decoded by `modules/0100AA001415E000_unity.h` (UnityFS with LZ4 blocks, the serialized file's object table, Texture2D in the Unity 2020.3 layout, Tegra block-linear BC3), with `EDEN_DSMOD_CAP_ROMFS_READ`; `ff6.art` says whether the bundle is there. Its tests are `dsmod-ff6` (build gate, synthetic samples, a synthetic bundle) and `dsmod-ff6-manifest` (`tools/ff6/test_manifest.py`). Package it with
`tools/build_dualscreen_package.py --package packages/FinalFantasyVI --module android-arm64-v8a=<stripped .so> --build-id E77331AA7883B588 --min-runtime 25`;
see [`../packages/FinalFantasyVI/README.md`](../packages/FinalFantasyVI/README.md).

The FINAL FANTASY I-V (Pixel Remaster) companions are in [`modules/ffpr/`](modules/ffpr/). Unlike the other modules they are plain C with no library imports, and they are not part of this CMake tree: `python tools/ffpr/build_all.py --sdk <Eden Duo checkout>/src` compiles, tests and packages all five (the LLVM tools come from `FFPR_LLVM_BIN` when set, otherwise from `PATH`; see the tools README for `--out`, `FFPR_HOST_CC` and `FFPR_RUNTIME_PARSER`). `ffi_live.c` is the FINAL FANTASY I module (`01000EA014150000.so`); `live.c` is built four times, once with each of the generated header folders `ff2` to `ff5`, for FINAL FANTASY II (`01006B7014156000.so`), III (`01002E2014158000.so`), IV (`01004B301415A000.so`) and V (`0100AA201415C000.so`). `extras.h`, `stitch.h` and `plain_keys.h` are shared by both sources. Each package declares min_runtime 25 and texture readback; each module accepts one exact game build and only reads the game. Only an Android arm64-v8a library is built; there is no Linux library. The tests (`test_ffi_live.c`, `test_live.c`, `test_extras.h`) run on the PC against fake guest memory and need no game files. The shared `art.h` reader resolves character and enemy sprites at runtime. All five companions were smoke-tested on an AYN Thor with Peanuts Native 0.2.1. See [`../tools/ffpr/README.md`](../tools/ffpr/README.md).

[Spira](modules/spira/) covers both games in FINAL FANTASY X/X-2 HD Remaster 1.0.0. Its C++17 module uses the DSMod headers and zlib. The [standalone build](../packages/Spira/README.md) runs the host tests, generates lettering from pinned open fonts and builds the Android arm64 library for `GAMES=spira`.

The Sea of Stars companion is in [`modules/sea-of-stars/`](modules/sea-of-stars/), also plain C outside this CMake tree: `python3 tools/sea-of-stars/package.py module --sdk <Eden Duo checkout>/src --llvm-bin <llvm bin>` builds the stripped Android arm64-v8a library (`01008C0016544000.so`) and runs `test_companion.c` against fake guest memory with the committed lookup headers, no game files needed. `touch_guest.c` is its format-2 guest helper (mailbox layout in `touch_abi.h`, one 4096-byte page), turned into `packages/SeaOfStars/dualscreen/guest/<build>/load-plan.json` by `package.py load-plan` from the update's main NSO. The package declares min_runtime 25; the module accepts one exact game build. See [`../tools/sea-of-stars/README.md`](../tools/sea-of-stars/README.md).

The opt-in `dsmod-fli` target is the FANTASY LIFE i: The Girl Who Steals Time companion for game 2.2.0 only (Unreal Engine 4.27; all 32 bytes of the build ID are compared).
It finds FNamePool and GUObjectArray, reads the player, party, quests and Lives through UE reflection, and decodes the minimap
pictures, the logo, text and the UI font from the player's own paks at runtime (`fli_iostore`, `fli_texture`, `fli_art`,
`fli_text`, `fli_font`). Its only writes are the two hide options, which set the opacity of the game's own HUD card widgets and
put it back. Its tests are `dsmod-fli` (the pak container, name map and texture parsers on synthetic data) and
`dsmod-fli-manifest` (`tools/fantasy-life-i/test_manifest.py`). The manifest is generated by `tools/fantasy-life-i/gen_manifest.py`. Package it with
`tools/build_dualscreen_package.py --package packages/FantasyLifeI --module android-arm64-v8a=<stripped .so> --build-id 6E4502B822CB1204 --min-runtime 25`;
see [`../packages/FantasyLifeI/README.md`](../packages/FantasyLifeI/README.md).

The opt-in `dsmod-sz` target is the DRAGON BALL Sparking! ZERO companion for game update 2.0.76 only (Unreal Engine 5; all 32 bytes of the build ID are compared).
It reads the battle, the missions and the save through hard-coded pointer chains, draws every picture itself from the companion's own drawing steps
and the player's own game files (the pak key is found at run time in the game's code; none is stored), and writes only the HUD visibility bytes
while the HUD tab is open, putting them back afterwards. Its test is `dsmod-sz` (build gate and the drawing-step table). The generators are in `tools/sparking-zero`
(see its README). Package it with `tools/build_dualscreen_package.py --package packages/SparkingZero --module android-arm64-v8a=<stripped .so> --build-id 68EDAFD68C7BC1A1 --min-runtime 17`;
see [`../packages/SparkingZero/README.md`](../packages/SparkingZero/README.md).

The opt-in `dsmod-xcom2` and `dsmod-xcom2-wotc` targets are the XCOM 2 and XCOM 2: War of the Chosen companions for the
XCOM 2 Collection, update v131072: one source, `xcom2.cpp`, built once per program (`XCOM_TITLE_ID`). Each accepts only its own
program's build. It reads the game through UE3 reflection, and its only writes are the top-screen HUD switches (a switched-off
part of the game's Flash HUD has its visible bit and opacity cleared, the Avatar Project's meter is also moved above the screen,
and each is handed back when switched on). Only an Android
arm64-v8a library is built. The pages are generated by `tools/xcom2/make_package.py`. Package them with
`GAMES="xcom2 xcom2-wotc" XCOM2_ANDROID_SO=… XCOM2_WOTC_ANDROID_SO=… tools/build_release.sh`; see
[`../packages/XCOM2Tactical/README.md`](../packages/XCOM2Tactical/README.md).

## Source provenance

The module tree was transferred from igawa6/eden-duo commit
`60c1ef31b600511927f5fb10f0cd34918e99a7a2`, preserving existing copyright and license notices.
Only include paths, standalone build configuration and documentation change in the migration.
Use that immutable commit to locate source for the original companion releases; development
after the migration takes place here.
