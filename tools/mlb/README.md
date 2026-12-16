# Mario & Luigi: Brothership tools

`packages/MarioAndLuigiBrothership/dualscreen/` is asset-free. `manifest.json` holds the page
layout, colours and page logic. Every piece of game art in it is a `module:mlb:...` key that the
module decodes from the player's own game files at runtime: `01006D0017F7A000.cpp` and `mlb_*.cpp`
under `native/modules` read the IoStore and pak archives (Oodle through `third_party/ooz`), BC
textures, the game's fonts (through `third_party/stb_truetype.h`), its localisation tables and its
data tables.

The load plan in `dualscreen/loadplan/` is the module's hook into build 1.0.1. It is assembled from
`native/modules/mlb_hook.s`.

## Regenerating the package

```sh
python3 tools/mlb/gen_manifest.py         # the release manifest
python3 tools/mlb/gen_manifest.py --dev   # adds the research actions used on the desktop test build
python3 tools/mlb/gen_load_plan.py        # the load plan (needs clang from the Android NDK: NDK=<ndk root>)
python3 tools/mlb/gen_manifest.py --check   # compares with the committed manifest (ctest dsmod-mlb-manifest)
python3 tools/mlb/gen_load_plan.py --check  # compares with the committed load plan (ctest dsmod-mlb-load-plan)
```

Both scripts need only the Python standard library and no game files. Running them reproduces the
committed files exactly. The research actions work only with a module built with
`-DEDEN_MLB_BUILD_DEV=ON`; the release module refuses them.
