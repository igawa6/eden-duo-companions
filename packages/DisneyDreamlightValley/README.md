# Disney Dreamlight Valley

A bottom-screen map for Disney Dreamlight Valley, made by mrsnicoleahall.

| | |
|---|---|
| Title ID | `0100D39012C1A000` |
| Game version | 1.25.3 (update v4259840), main build `9A239D3DB569756D` (the only build the module reads) |
| Package | `min_runtime` 22, native module required |
| Tested with | Peanuts Native on an AYN Thor Max (Android arm64), December 2026 |
| Languages | English area names |

## What the bottom screen shows

- The valley map, the way the game's own map menu puts it together, with a marker where your villager
  stands. The marker's tip points the way you are going.
- The name of the area you are in, at the top.
- Pinch to zoom, drag to move; **Whole map** shows the whole valley again.
- Inside a house the marker steps aside, with a line saying it comes back when you step out into the
  valley. Before a save is loaded the page waits for your villager.

It only reads the game. Nothing is written to it or to your save.

## How it reads the game

- **Where you stand.** `SystemRoot` is found through its class pointer in main (`main+B14B0F8`, with the
  IL2CPP type table as a fallback) and checked by its class name. From there: the player's avatar, its
  transform (Unity's native transform hierarchy: local position, rotation and scale, parents walked up to
  the scene root), the area the game says the player is in, and how many scenes are stacked (one out in
  the valley, more indoors or in a realm). World position becomes map position by a scale and offset
  measured against the game's own map marker. Read ten times a second, sent every tick.
- **The map pictures.** The game's map menu draws the valley from nine pictures in
  `Data/StreamingAssets/aa/switch/ui-images-menu-map-hires_assets_all.bundle`. The module opens that
  bundle from the player's romfs with the repository's shared Unity reader (`chained_echoes_unity`: UnityFS
  blocks, the serialized file, Switch deswizzle), finds the nine textures by name, reads them (Unity 6000.0
  writes no type trees here, so `ddv_art.cpp` reads the Texture2D fields itself), decodes them with the
  host's ASTC decoder and hands them to the page as `module:ddv:map/<piece>` layers of the `valley`
  composite. The composite is preloaded, so the map is ready by the time a save is loaded. Where each piece
  sits is the `Pieces` table in `native/modules/ddv_art.h`: the menu's own layout numbers.
- **Which area a spot belongs to**, until the game names the area itself (it does once the player first
  moves after loading): the top piece that is opaque there.
- **The area names** come from the game's own English text table, `menu.locbin` in
  `Data/StreamingAssets/Localization/LocDB_en-US.zip` (the `label_village_area_*` entries), inflated with
  the Dread module's inflate. Until they are read the pill says Dreamlight Valley.
- If a picture cannot be read the page says so instead of showing an empty sea.

## Checked

- The private build this one grew from (the same reader and page, with the pictures packed in instead of
  read from the game) on the device above: the marker against the game's own map marker at three places
  (within 0.02 map units), the arrow following the direction of travel, the area names, the marker hiding
  in a house, and the frame rate: 29.79 fps with the companion on against 29.80 off.
- This package in the Peanuts companion runtime's own test program on a computer (`rt_test --module`, the
  game's romfs served through the same provider callbacks Peanuts uses for a `.nup`, with an invented
  player): the composite was built from the game's files in about a quarter of a second and the map page
  showed the map, the marker and the area name. The nine pictures match the private build's: every pixel
  within 1 on each channel except 26 of 11.3 million, all on partly see-through edges. The area grid and the names
  are the same.

## Not checked yet

- This package on the device itself, Eden Duo, other game versions (refused by the build check) and
  languages other than English.
- Realms (more than one scene on the stack, so the marker should hide as in a house), places the game adds
  after 1.25.3, and the valley's areas while they are still locked.

## Build and test

    cmake --build <dir> --target dsmod-ddv dsmod-ddv-reader-test && ctest --test-dir <dir> -R dsmod-ddv

    python3 tools/build_dualscreen_package.py --package packages/DisneyDreamlightValley --output out/ \
      --version 1.1.0 --min-runtime 22 --abi 1 --build-id 9A239D3DB569756D \
      --module android-arm64-v8a=<path to the module>

`dsmod-ddv-reader` runs the reader on an invented game in memory, with invented text tables in invented zips
and invented map pieces. `dsmod-ddv-art` decodes the real pictures, area grid and names from a romfs on disk
with Eden's own CPU ASTC decoder; it is skipped unless `DDV_TEST_ROMFS` points at the player's own extraction
(the two files named above, at their romfs paths). No game data is in the repository.

## Licence and credits

GPL-3.0-or-later. The marker and the pill are drawn by `tools/disney-dreamlight-valley/gen_art.py`; the font
is Exo 2 (SIL OFL 1.1, `dualscreen/LICENSE-Exo2.txt`), the same atlas as the Dragon Quest Builders 2
companion's.
