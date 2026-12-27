# GTA San Andreas companion 1.0.0

A second-screen companion for Grand Theft Auto: San Andreas - The Definitive Edition: the game's radar map around CJ with the GPS route, and a status strip.

| Compatibility | Details |
| --- | --- |
| Game | Grand Theft Auto: San Andreas - The Definitive Edition, title ID `010065A014024000` |
| Game version | 1.0.8 only (main NSO build ID `B898981D361D0201A88E084895209FE7`) |
| Runtime | Companion runtime **25** or newer, Android arm64-v8a |
| Tested on | AYN Thor (Android 13), in a Peanuts Native build made from source: one 7-minute session in Los Santos, on foot and in cars. **Not tested in Eden Duo**, nor on another device |

On any other game version the module does not load, and nothing is read or written.

## What it shows

- **Map**: CJ's position and heading, the game's blips, and the route the game computes, missions included, with its length. Districts you have not discovered are dimmed, as on the game's map.
- **Strip**: weapon and ammunition, district, health, armour, wanted level, condition of the vehicle, clock and money. District names follow the console's language in English, French, German, Spanish, Italian and Portuguese; they are in English otherwise.

## Touch

- **+ / -**: more or less of the map around CJ, still following CJ.
- **Drag or pinch**: a free view. The target button goes back to CJ.
- **Frame button**: the whole map, then back.
- **Long press on the map**: sets the game's waypoint there. A long press on the waypoint removes it. The route shows once CJ is in a vehicle.

## This companion changes your game

A long press writes the map waypoint and asks the game to compute its route again, as the game's own map does. Nothing else is written, and no button is pressed.

## Limits

- Inside a building the map stays on its entrance.
- Buttons and messages are in English.

## Assets and license

The package contains no game art, fonts, text or map data. The module reads them from your own game files at run time, at pinned places whose checksums it verifies. The buttons, CJ's arrow and the level marks are drawn by `tools/gta-sa/make_art.py`. Code: GPL-3.0-or-later; see the repository LICENSE.
