# XCOM 2 and War of the Chosen tools

Generator and art for [`packages/XCOM2Tactical`](../../packages/XCOM2Tactical/README.md) (program `0100D0B00FB74001`) and
[`packages/WaroftheChosenTactical`](../../packages/WaroftheChosenTactical/README.md) (program `0100D0B00FB74002`), both from the
XCOM 2 Collection, update v131072. The native module is [`native/modules/xcom2.cpp`](../../native/modules/xcom2.cpp)
(`dsmod-xcom2`, `dsmod-xcom2-wotc`).

| File | What it does |
|---|---|
| `make_package.py` | Writes both packages: `package.json`, `dualscreen/manifest.json` (10 pages; `rect` for 4:3 and `rect_alt` for the `canvas_alt` 1240x1080 layout), the pictures and the font. Python 3.10+, standard library (Pillow only to convert new backgrounds; macOS `sips` otherwise). |
| `design/assets.py` | Draws every picture the pages use as SVG and rasterises it with headless Chrome (`CHROME` names the binary). All of it is the companion's own drawing; nothing comes from the game. |
| `design/font/` | Barlow Condensed (SIL Open Font License, `OFL.txt`), the bitmap font made from it (`xcom_font.bin`, `xcom_font_atlas.png`; `atlas*.html` and `dom*.html` lay it out in Chrome), and `adv_header.py`, which writes `native/modules/xcom2_font_adv.h`. |

## Rebuilding

```sh
python3 tools/xcom2/make_package.py                         # pages only, pictures kept
python3 tools/xcom2/design/assets.py /tmp/xcom2-art          # redraw the pictures, then
python3 tools/xcom2/make_package.py --art /tmp/xcom2-art      # pages and pictures
```

`make_package.py` checks every page before writing: each picture exists, each tap names an action, no text is drawn below
`text_scale` 3, and it notes anything that leaves a canvas.

## The module

Build it with the module tree (`native/README.md`) or by hand with the NDK; it needs only the SDK headers:

```sh
for t in 1 2; do
  "$NDK/aarch64-linux-android24-clang++" -std=c++20 -O2 -fPIC -shared -fvisibility=hidden -static-libstdc++ -Wall -Wextra -Werror \
    -I<eden-duo>/src -Inative/modules -DXCOM_TITLE_ID=0x0100D0B00FB7400$t native/modules/xcom2.cpp \
    -o 0100D0B00FB7400$t.so -Wl,--gc-sections -Wl,--exclude-libs,ALL
  "$NDK/llvm-strip" --strip-all 0100D0B00FB7400$t.so
done
GAMES="xcom2 xcom2-wotc" XCOM2_ANDROID_SO=0100D0B00FB74001.so XCOM2_WOTC_ANDROID_SO=0100D0B00FB74002.so \
  tools/build_release.sh dist
```

Each module accepts only its own program's build (`SupportsBuild`). Three addresses are pinned per build (the UE3 name table,
`GEngine` and the object table, as offsets into `main`); the rest is found through UE3 reflection at run time, so the state
objects and their properties are looked up by name. Guest reads go through a cache of 512-byte lines, emptied every tick.

The module's only memory writes are the top-screen HUD switches: a switched-off part of the game's Flash HUD has its visible
bit and opacity cleared (and while aiming, one element's height on screen held), and is handed back to the game when switched
on again. Taps that select a soldier, an ability or a target press the game's own buttons through the runtime's `button`
actions, gated by the module (`steer_active`, `want_<button>`), one press per 100 ms at most.
