# DRAGON QUEST XI S: Echoes of an Elusive Age - Definitive Edition

A bottom-screen map for DRAGON QUEST XI S, made by mrsnicoleahall.

| | |
|---|---|
| Title ID | `01006C300E9F0000` |
| Game version | 1.0.3 (update v196608), main build `1719AABFA5EAE42B` (the only build the module reads) |
| Package | `min_runtime` 22, native module required |
| Tested with | Eden Duo 1.4.2 on an AYN Thor Max (Android arm64), December 2026 |
| Languages | Tested in English; the module itself shows no text |

## What the bottom screen shows

- The game's own map picture of the area the hero is in (the same picture its minimap and area map use),
  with a gold arrow where he stands, pointing the way he faces.
- When he walks into another area, that area's picture. Pinch to zoom, drag to move.
- Before a save is loaded the page is empty; on loading screens the last picture stays up.

It only reads the game. Nothing is written to it or to your save.

## How it reads the game

- **Which area, and where the hero is.** From the game's engine object (main+0x8501D88): its game instance,
  the first local player and its controller, then the hero's position and turn from his root component, and
  the area row the game's own minimap is showing from the HUD's map controller. Every pointer must be
  readable, non-null and 8-byte aligned before it is followed; a broken chain (title screen, loading)
  keeps the last picture and is logged once.
- **The map pictures** are read from the player's own `pakchunk0-Switch.pak` and `pakchunk1-Switch.pak`
  through `read_romfs`. The module never reads the archives' index: `dq11_maps.inc` pins each picture as
  {archive, offset, length, size, block lengths, CRC-32 of the stored bytes, CRC-32 of the decoded file},
  and a read is refused unless both checksums match, so another build or a damaged file gives no picture,
  never a wrong one. The blocks are LZ5 2.0 (`dq11_lz5.c`, its Huffman streams through zstd's HUF
  decoder) and the pictures DXT1 (`dq11_tex.cpp`), shown at half size (the largest, 2100 px, at 1050 px).
- **Where on the picture.** Each area's picture was made by a minimap camera in its level. Its centre and
  width, and which picture and camera each area row uses, are pinned too (238 cameras, 562 rows).
- **Frame rate.** The map area names a picture of its own (one dark pixel) so the page is not taken for an
  animated one, and the arrow changes at most 4 times a second, once the hero has moved 2 units on the map
  or turned 4°.

`dq11_maps.inc` holds numbers only: no pictures and no text from the game. They were read on a computer
from the game's files (the archives' entries, the `DT_UIMapInfo` table and each level's `BP_MiniMapCamera`
actors); the tool that did it is not included, as it needs a copy of the game to run.

## Checked

On the device above, 21 December 2026, starting from the game's Cobblestone Tor (the area row `D01_3F_01`):

- The picture, the arrow where the game's own minimap puts the hero and the way he faces, following him
  as he walks, from a save loaded through the title screen.
- The frame rate, with a development build of this module: 30.0 fps (the game's cap) with the map and with
  the companion switched off. Inside one launch, 40 s each of the same walk with no arrow, an arrow that
  never turns and the full arrow: 64 and 62, 60 and 57, and 67 frames over 50 ms in 26.5 s, no difference
  beyond the game's own variation (21 to 40 such frames in 20 s from one launch to the next with the
  companion off).

## Not checked yet

- Other areas, towns, dungeons and the world map on the device. Their pictures, cameras and rows were read
  from the game's files on a computer; one area row (`D01_2F_02`) has no camera and shows its picture with
  no arrow.
- Points of interest (inns, shops, churches) are not drawn.
- On horseback, on a boat or on any other mount (the hero's position is read relative to what he is attached
  to, so the arrow may be off there).
- Other game versions (refused by the build check).

## Build and test

    cmake --build <dir> --target dsmod-dq11 && ctest --test-dir <dir> -R dsmod-dq11

The tests use made-up archives, pictures and game memory; no game files are needed.
