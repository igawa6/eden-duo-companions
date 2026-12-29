# Hades Companion Tools

Generator, build and test guide for [`packages/Hades`](../../packages/Hades/README.md)
(`dsmod-hades`, title `0100535012974000`, builds `D41357A3DA356B09` update v589824 / 1.0.38233 and
`C7C02B758C0E1840` base).

| File | What it does |
|---|---|
| `gen_manifest.py` | Writes `packages/Hades/dualscreen/manifest.json`, `hades_font.txt`, `packages/Hades/package.json` and the module's label table `native/modules/hades1_ui.inc`. Python 3.10+, stdlib only. |

## Regenerate

```sh
python3 tools/hades/gen_manifest.py
```

The `UI` table in `gen_manifest.py` holds every label in six languages; `GAME` maps a label to the
game's own text id, used instead when the game's text table has it. Rebuild the module after a
change: `hades1_ui.inc` is compiled in.

## Build

```sh
cmake -S native/modules -B /tmp/mods-android -G Ninja \
  -DEDEN_SOURCE_ROOT="/absolute/path/to/eden-duo" \
  -DCMAKE_TOOLCHAIN_FILE="$ANDROID_NDK/build/cmake/android.toolchain.cmake" \
  -DANDROID_ABI=arm64-v8a -DANDROID_PLATFORM=android-24 -DCMAKE_BUILD_TYPE=Release
cmake --build /tmp/mods-android --target dsmod-hades
"$ANDROID_NDK/toolchains/llvm/prebuilt/<host>/bin/llvm-strip" --strip-all \
  -o dist/0100535012974000.so /tmp/mods-android/0100535012974000.so
python3 tools/build_dualscreen_package.py --package packages/Hades --output dist --version 1.0.0 \
  --module android-arm64-v8a=dist/0100535012974000.so --abi 1 \
  --build-id D41357A3DA356B09 --build-id C7C02B758C0E1840 --min-runtime 25
```

Tested with NDK 28.2 and the Eden Duo 1.4.2 sources (`.cache/cpm` holding lz4).

## Test

```sh
cmake -S native/modules -B /tmp/mods-host -G Ninja -DBUILD_TESTING=ON \
  -DEDEN_SOURCE_ROOT="/absolute/path/to/eden-duo"
cmake --build /tmp/mods-host --target dsmod-hades-reader-test
ctest --test-dir /tmp/mods-host -R dsmod-hades-reader
```

`dsmod-hades-reader` needs no game files. It checks the Duo / Legendary prerequisite logic, and
fills a boon description from a trait table built in synthetic guest memory: boon menu values
(`10 » 15`), held boons, percent values, the `ExtractValues` fallback, and a stat line that
cannot be filled.

## Reader notes

- **`lua_State*`.** A global in `main`: update `main+0x2C26A68`, base `main+0x2531038`. Found
  statically: the Lua `PANIC` string leads to `panic()`, whose only caller is the inlined
  `lua_newstate`, which stores the state with `str x0, [global]`.
- **Globals.** The scripts' globals are `registry._LOADED._G`; `registry[LUA_RIDX_GLOBALS]` is an
  almost empty table in this build. Big tables (`_G`, `TraitData`) are read through the Lua 5.2
  string hash (seed at `global_State + 0x50`) instead of a scan. `Table::sizearray` is 4 bytes.
- **What the game shows.** `CurrentDeathAreaRoom` is set in the House and cleared when an escape
  starts; `ActiveScreens.BoonMenu` is the boon choice. The offered boons are
  `ScreenAnchors.ChoiceScreen.Components.PurchaseButtonN.Data`.
- **Language.** The engine's `Language` config option, a libc++ `std::string` in `main`: update
  `main+0xEEF428`, base `main+0xF0ED08`, found from its static initialiser
  (`adrp x0, obj; adrp x1, "Language"`). Its short-size byte can hold twice the size, so the code
  is cut at the first NUL.
- **Descriptions.** The tooltip data is the trait table itself. `DisplayDelta1` names a text
  template (`Increase1`, `Total1`, `PercentTotal1`…) that reads the `OldTotal`, `NewTotal`,
  `Additional` and `PercentIncrease` arrays (`TraitScripts.lua` `SetTraitTextData`). A trait the
  game's UI never showed has none of them; the reader then uses the n-th `ExtractValues` entry's
  `<ExtractAs>Total` or `<ExtractAs>` value.
- **Art.** `GUI.pkg` atlases are `XNBw` entries: format at +10 (`0x1C` BC7, `0` BGRA), width +14,
  height +18, data +30, linear (no swizzle). Hades 1 keeps a single GUI package and the
  `GUIAnimations` / `PortraitAnimations` tables (`Hades1::PkgLayout`).
- **Texts.** Some `.sjson` strings are wrapped in four quotes (`""""text""""`); the parser keeps
  them whole.
