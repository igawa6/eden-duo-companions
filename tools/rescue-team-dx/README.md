# Pokémon Mystery Dungeon: Rescue Team DX: Explorer's Journal

Generator, recipes and tests for the Explorer's Journal package (`packages/ExplorersJournal`, games 1.0.0 to 1.0.2,
builds `CA19D0695861144B8A0FD0C438264A76`, `9DDA1EFEEF70DE46821AEA8429CA22CF` and `3AB632DEE82D59448599B2291F30994A`).
Native module: `native/modules/01003D200BAA2000.cpp` plus `rtdx_art.cpp`, `rtdx_db.cpp` and `rtdx_ui.cpp`
(CMake target `dsmod-rtdx`). One package serves all three builds: the module picks the right code pins from the
build id.

Nothing from the game is kept here: no pictures, no text and no game data.

- **Pictures** (portraits, item and Wonder Mail icons, backdrops) are decoded by the module from the player's
  own Unity bundles (ASTC textures, decoded by the host) at run time. The `rtdx_*_recipe.h` headers hold only
  where each picture sits (bundle name, offset, size, width, height) and a 64-bit FNV hash of the expected
  pixels, so the module can tell when a file is not the expected one.
- **The menu font** (glyph spacing and pixels) is read by the module from the player's own `ui.ab` at run time
  and handed to the host through `decode_font`. `rtdx_font_recipe.h` holds only where the two font tables and
  atlases sit and their hashes; the package's `ui/font.txt` is a one-line placeholder.
- **Text and data** (names, descriptions, camps, dungeons, items, Wonder Mail titles, codes and rewards) are read
  from the player's own `native_data` folder by the module (`rtdx_db.cpp`). The package carries identifiers
  and layout only.

## Build the package

Needs Python 3 with Pillow. No game files are needed: the manifest and every picture are generated from
`ids.json` (identifiers only) and `art.py` (our own drawing code).

```sh
python3 art.py /tmp/rtdx-art          # our own pictures: backgrounds, panels, buttons, badges
python3 gen3.py /tmp/rtdx-pkg 1.0.1   # manifest + generated pictures (same as packages/ExplorersJournal/dualscreen)
```

The output (including the placeholder `ui/font.txt`) matches the committed `packages/ExplorersJournal/dualscreen`.
`check_package.py` regenerates it in a temp folder and compares (manifest and font file byte for byte, pictures by decoded
pixels); it runs as the ctest `dsmod-rtdx-package`.

## Recipes (`recipes/`)

The `rtdx_*_recipe.h` headers hold identifiers only: bundle file names, byte offsets, sizes, dimensions, text
label hashes and 64-bit FNV hashes of the expected data. They hold no pictures, text, prices or table values.

- `font.py <ui.ab> <out.h>` and `mail.py` are self-contained: they read the player's own `ui.ab` and write
  `rtdx_font_recipe.h`.
- `datarecipe.py`, `items.py`, `recipe.py`, `sprites.py` and `wm.py` are maintainer tools used to locate data in
  the player's own bundles. They need your own game files plus a Unity bundle reader and the game's enum
  names (SkyEditor RomEditor constants, <https://github.com/tech-ticks/skyeditor.romeditor.rtdx>) that are not
  part of this repository, so they are not runnable from a clean checkout. Players never need them: the
  generated headers are committed.

The release archive is made by `tools/build_release.sh` with `GAMES=rtdx` (see its header for the module
paths).

## Build and test the module

The module builds with the repository's CMake (see `native/README.md`), target `dsmod-rtdx`:

```sh
cmake -S native/modules -B build -DEDEN_SOURCE_ROOT=/path/to/eden-duo -DBUILD_TESTING=ON
cmake --build build --target dsmod-rtdx dsmod-rtdx-test
ctest --test-dir build -R dsmod-rtdx
```

`dsmod-rtdx-test` with no arguments is a synthetic self-test: it builds a small `wonder_mail.bin` and
`reward.bin` in memory with made-up values, checks the table reader, and checks that the module accepts all three
supported builds, refuses another one, and keeps running with no game files. No game files are needed.

With `--romfs <native_data folder>` it prints the Wonder Mail table read from your own game, and
`check_gamedata.py <native_data folder> <dsmod-rtdx-test>` compares that with an independent Python reader
(74 mails: number, code, special-request flag).

