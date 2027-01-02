# Don't Starve companion tools

| File | What it does |
|---|---|
| `gen_manifest.py` | Writes `packages/DontStarve/` (manifest, font metrics, icons, load plan) and the generated module files `dstarve_letters.inc` and `dstarve_agent.inc`. `--check` only verifies the manifest, `package.json` and `dstarve_agent.inc` |
| `data.py`, `english.py` | The guide's data with its source texts in French, and their English translation |
| `agent.lua` | The Lua text the guest helper runs inside the game |
| `build_helper_plan.py` | Turns `native/helper/dstarve_guest_helper.c` into the format-2 load plan (called by `gen_manifest.py`) |
| `check_recipes.py` | Checks the pot calculator on every mix of four ingredients (105,280) against a second version of the rules |

Needs Python 3.10, Pillow, fontTools, clang with the AArch64 target, and Noto Color Emoji in
`/usr/share/fonts/truetype/noto/`.

```sh
python3 tools/dont-starve/gen_manifest.py
python3 tools/dont-starve/check_recipes.py
cmake --build <android build> --target dsmod-dont-starve        # see native/README.md
GAMES=dstarve DSTARVE_ANDROID_SO=<stripped .so> tools/build_release.sh dist
```

## French version

```sh
python3 tools/dont-starve/gen_manifest.py --lang fr --out build/DontStarveFR
python3 tools/build_dualscreen_package.py --package build/DontStarveFR --output dist --version 1.6.0 \
  --module android-arm64-v8a=<stripped .so> --build-id 5649325AFA6F4F47
```

The module is the same for both languages.
