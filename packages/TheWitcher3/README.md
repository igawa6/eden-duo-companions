# The Witcher 3: Wild Hunt

A bottom-screen map for The Witcher 3: Wild Hunt, made by mrsnicoleahall.

| | |
|---|---|
| Title ID | `0100E67012924000` |
| Game version | 4.04b (update v262144), main build `B151A224A429F9A7` (the only build the module reads) |
| Package | `min_runtime` 25, native module required |
| Tested with | Eden Duo 1.4.2 and Peanuts Native on an AYN Thor Max (Android arm64), December 2026 |
| Languages | English hub names |

## What the bottom screen shows

- The map of the hub Geralt is in (White Orchard, Velen & Novigrad, Skellige, Kaer Morhen, Toussaint, the
  Isle of Mists, the Spiral and the Royal Palace in Vizima), drawn from the game's own world map tiles,
  with Geralt's arrow, the game's own arrow picture, pointing the way he faces.
- The pins of the game's world map (signposts, notice boards, monster nests, places of power, bandit camps,
  hidden treasure, cave entrances, harbors and the rest) with the game's own pictures.
- The hub's name at the top. **Whole map** shows the whole hub; **Find Geralt** goes back to the view
  around him. Pinch to zoom, drag to move; closer in, the map's finer tiles load.
- Before a save is loaded, on loading screens and in places with no world map, the page waits and says
  so.

It only reads the game. Nothing is written to it or to your save.

## How it reads the game

- **Where Geralt is.** The game object is found through the code that reads it (main+0x1627fc, whose words are
  checked before anything is read), then its world, the loaded world's file name (which hub it is) and
  Geralt (`CR4Player`, checked by its class) in the world's entity list. His position and facing come from
  his world matrix. Read every tick; a failed search waits a second before the next.
- **The map pictures.** Each hub's tiles (`gameplay\gui_new\maps\<hub>\level<L>\tile<X>x<Y>.jpg`) are read
  from the player's own `texture.cache` files (ASTC 6x6, Oodle Kraken, deswizzled) with the host's ASTC
  decoder. Blood and Wine's come from its add-on. The hub's whole map is made from its base level at 2048 px;
  closer in, the module names the finer tiles in view (512 px each) at the level that suits the zoom,
  with the level before it underneath while they load, so only what is seen is read.
- **The pins** come from each hub's `hub_pins\<hub>.w2em` in the game's bundles (zstd and Kraken), the
  hubs' sizes and levels from `minimap_settings.csv`, and the pin pictures from the world map screen's own
  icon atlas in `r4gui.bundle` (checked against a SHA-256, so a different file gives no pictures, never
  wrong ones). Hearts of Stone's own pins are not read: the add-on reader opens only one add-on.
- **Frame rate.** Every change of the bottom screen is a whole-page copy and upload in the host, so the
  page changes only when it has to. The map's area names a picture of its own (one dark pixel; the hub's
  picture comes from `w3.base`): without one the runtime takes the map for an animated one and redraws the
  whole page about 15 times a second, even with the game paused. The view around Geralt moves only when he
  walks out of its middle, and his arrow moves once he has moved 2 px on the map or turned 4°, at most 4
  times a second (on horseback or zoomed in, 2 px come many times a second).

## Checked

On the device above, 20 December 2026, in Peanuts Native:

- White Orchard: the map, the pins, the hub name, the arrow against the game's own minimap, **Whole map**,
  **Find Geralt** and the finer tiles closer in.
- The frame rate while Geralt walks for 45 s, from the game's own frame log (60 fps cap), with the map
  against the bottom screen switched off (switching it pauses the game, so the pause menu is closed again
  before each half):

  | | map | screen off |
  |---|---|---|
  | the view around Geralt, as the map opens | 59.56 fps | 59.58 fps |
  | zoomed in x2.5 with the finer tiles (the zoom a pinch gives) | 59.52 fps | 59.16 fps |

  Before the area named its picture: 58.56 against 59.38.

In Eden Duo 1.4.2, with the update and both expansions installed: White Orchard's map, pins, hub name, the arrow
where the game's minimap puts Geralt, **Whole map** and **Find Geralt**. The frame rate was not measured there.

## Not checked yet

- Riding Roach or a boat (not tried on the device).
- Other game versions (refused by the build check) and languages other than English.
- The other hubs on the device. Their maps, sizes and pins were read from the game's files on a computer and
  looked right. Toussaint has no row in the map settings: its size is taken as 8000 and its levels from its
  tiles.

## Build and test

    cmake --build <dir> --target dsmod-w3 && ctest --test-dir <dir> -R dsmod-w3

    python3 tools/build_dualscreen_package.py --package packages/TheWitcher3 --output out/ \
      --version 1.0.0 --min-runtime 25 --abi 1 --build-id B151A224A429F9A7 \
      --module android-arm64-v8a=<path to the module>

`dsmod-w3-files`, `-map`, `-art`, `-reader`, `-plan` and `-module` run each part on invented files and an
invented game in memory. No game data is in the repository.

## Licence and credits

GPL-3.0-or-later. The pill is drawn by `tools/the-witcher-3/gen_art.py`; the font is Exo 2 (SIL OFL 1.1,
`dualscreen/LICENSE-Exo2.txt`), the same atlas as the other companions'. Oodle Kraken is read with the
vendored ooz (GPL-3.0-or-later), zstd with the emulator's own decoder.
