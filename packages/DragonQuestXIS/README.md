# DRAGON QUEST XI S: Echoes of an Elusive Age - Definitive Edition

A bottom-screen map for DRAGON QUEST XI S, made by mrsnicoleahall. The black map and the pickups by GregVasquezTech.

| | |
|---|---|
| Title ID | `01006C300E9F0000` |
| Game version | 1.0.3 (update v196608), main build `1719AABFA5EAE42B` (the only build the module reads) |
| Package | `min_runtime` 22, native module required |
| Tested with | Eden Duo 1.4.2 on an AYN Thor Max (Android arm64), December 2026 |
| Languages | The companion's own text and the item names are English |

## What the bottom screen shows

- The game's own map picture of the area the hero is in (the same picture its minimap and area map use), with the game's own
  arrow where he stands, pointing the way he faces, and the name the game writes on
  screen for the part he is in ("Cobblestone Tor - Summit", not the title its map shares with the parts beside it).
- The map is drawn on true black: the parchment the game paints it on is taken out.
- Icons for places and for what can be picked up, all off at first. A small faint chest at the top right opens a short list with a switch for
  each kind (shops and services, camps and travel, chests, sparkly spots, gathering spots, pots with barrels and wardrobes, bookshelves) and how many the map has;
  a red tick marks the ones that are on, and the choice is remembered. What the hero already has is counted ("1/3") and shown in
  grey; the list's last switch, Collected items, hides it instead. A tap beside the list closes it. A tap on an icon
  points it out and opens a card with what is in it, each item with its own picture; a tap on the card, or on the icon
  again, closes it.
- The list and the card are drawn with the game's own menu window, icons and font.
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
  decoder) and the pictures DXT1 (`dq11_tex.cpp`), shown whole up to 1100 px a side, else at half size (the largest, 2100 px, at 1050 px).
- **Where on the picture.** Each area's picture was made by a minimap camera in its level. Its centre and
  width, and which picture and camera each area row uses, are pinned too (280 cameras, 562 rows). 104 rows the first version
  had no camera for (the whole of one city among them) now have theirs, so the arrow shows there as well.
- **The parchment** (`dq11_ink.cpp`). Every page is painted on the same sheet. The module works the bare sheet out
  from nine small pages, once, then blackens what matches it by colour and by difference. World maps are left alone.
- **The pickups** (`dq11_pickups.inc`: kind, place, amounts and item numbers) were read from the levels and the item
  tables: 1197 on 176 pictures. Chests and pots name their page; for the others the level's floor volumes do. Some levels are
  loaded moved (Cobblestone Tor) or turned half round (Gondolia, its map camera too); the numbers here are the places after that.
  Item names come from the player's own `DT_TextPackItem`, pinned and checked like the pictures.
- **Which of them are there now** (`dq11_live.cpp`). The files hold copies for every part of the story. The running game removes
  those that do not belong to the present part, so once a second the module reads the lists of actors of the loaded levels
  and marks only the pickups found there. Where a level is not loaded yet, its pickups stay marked.
- **What the hero already has** is read from the game's own save flags (the game instance's flag manager), one for each chest, pot,
  gathering spot and sparkle. A sparkle that has come back is marked again.
- **The places** (in the same table) are the marks of the game's own map, read from its levels: 237 shops, inns, churches,
  goddess statues, banks, casinos, camps, horse bells, piers, landing points and wells. The game's own icons mark them. Each part of the
  story has its own levels of people, and a place is marked while one of the levels that hold it is loaded, so shops of another part
  stay off the map. Shopkeepers whose mark the game itself keeps switched off are left out.
- **The look of the game's menus** (`dq11_ui.inc`: numbers and ids). The window, the icons, the item pictures (BC7), the English
  font (drawn into an atlas by `dq11_font.cpp`) and the names of the parts are pinned and checked the same way. Nothing of them
  is in this package. If the font cannot be read, the runtime's built-in one is used.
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

On the same device, 25 December 2026, in Cobblestone and Cobblestone Tor:

- The black map, the game-style list, icons and font, and the name of the part he is in.
- The pickups against the running game: only those of the present part of the story, chests, pots and sparkles turning
  grey within about a second of being taken. About 60 fps while playing.
- The places against the levels the game had loaded in Cobblestone: its church and its item shop, and no others.

## Not checked yet

- Pickups and places in other areas, on the device.
- Gathering spots that were emptied and have grown back may stay grey. Which books were read is not shown. Quest-only sparkles, plain pots without a table
  entry and what lies inside wells are not marked. The 2D mode is not covered.
- Other areas, towns, dungeons and the world map on the device. Their pictures, cameras and rows were read
  from the game's files on a computer; the world maps have no
  camera and show no arrow.
- Bars, magic doors and roots of Yggdrasil are not marked either.
- On horseback, on a boat or on any other mount (the hero's position is read relative to what he is attached
  to, so the arrow may be off there).
- Other game versions (refused by the build check).

## Build and test

    cmake --build <dir> --target dsmod-dq11 && ctest --test-dir <dir> -R dsmod-dq11

`tools/dragon-quest-xi-s/` has the page generator, a plain Android build and a host test script without cmake.

The tests use made-up archives, pictures and game memory; no game files are needed.
