# FANTASY LIFE i: The Girl Who Steals Time companion 0.2.81

A second-screen companion for FANTASY LIFE i: The Girl Who Steals Time: your character and up to three companions, a minimap of the area you are in, your main quest and accepted requests, and your Lives. It is drawn with the game's own UI font and art, read from your own game files.

| Compatibility | Details |
| --- | --- |
| Game | FANTASY LIFE i: The Girl Who Steals Time, title ID `0100755017EE0000` |
| Game versions | 2.2.0 (main NSO build ID `6E4502B822CB1204`) is the tested build. 1.5.0 (build ID `74BCAC96835DB9AE`) is accepted by the module, but it has no stored memory layout and is not confirmed to work. See Limits. |
| Runtime | Companion runtime **25** or newer, Android arm64-v8a |

On any other game version the module does not load and nothing is read.

## This companion changes your game

It has two options on the Status page, **Hide my card up top** and **Hide party up top**. Each hides the game's own HUD card (your card, or the party cards) on the first screen while the second screen shows it. Both are off by default and are remembered.

While an option is on, the companion sets the opacity of those HUD widgets to 0. It puts the original opacity back when you turn the option off, close the companion or quit the game. Nothing else is written: no save data, stats or items, and it presses no buttons. Everything else in this companion only reads the game.

## Pages

A tab bar along the bottom switches between the four pages: **Status**, **Map**, **Quests** and **Lives**. The tab you had open is remembered.

| Page | What it shows |
| --- | --- |
| **Waiting** | Shown until you are in the field with a save loaded. It shows the game's own logo, read from your game at runtime, and a status line: waiting for the game, scanning, game data found, or could not find it on this build. |
| **Status** (tab) | Player card across the top: your Life icon in a large portrait slot, a name plate with your name and level, your current Life with its icon, and HP, SP and EXP gauges with `current / max` on them (HP turns orange at half or less and red at a quarter or less). Below left: the area-name plate and a round minimap with you (arrow) and each companion (dot), plus a legend. Below right: a card for each of up to three companions (portrait, name plate with level, Life icon and name, HP and SP gauges). The two **Hide ... up top** switches are at the bottom right. |
| **Map** | A large map of the current area that you can pan and zoom, with your marker. It says "Map not available here" where the game has no map for the area. |
| **Quests** | Your main quest with its title and current objective, and your accepted requests (up to eight) with the client and your progress. |
| **Lives** | All your Lives (up to fifteen) in two columns: icon, name, level, rank and a progress gauge. The Life you are playing now has a highlight. |

## Minimap

The minimap covers every area of the game that has one. The area's bounds are read at runtime from the game's own minimap data files (the GDSMapMinimap sheets), so it follows the game's own minimap. For the open-world area Ginormosia the companion draws the map the HUD itself builds from its tiles. Where the game has no minimap (houses, rooms, some event areas) the page shows a radar around your position with you and your companions instead.

## Install

In Peanuts Native (release app): **Settings › Screens › Dual-screen companions › Install from file**, or from a game's **Companion › Install from file**. Choose `0100755017EE0000-FantasyLifeI-0.2.81.dsmod.zip`.

## Limits

- Game 2.2.0 is the build this was developed and tested on. For 1.5.0 the module loads, but its memory layout is not stored for that build (the entry in the source is empty), so it relies on a scan that has not been confirmed there, and the hide options may not work. Report it if you try it.
- The round frame is drawn over a square map view, so it is a close approximation of a circle.
- Only the first three companions get a card.
- The facing tick on the radar uses eight compass steps and assumes the module reports the heading in degrees clockwise from north.
- Position (X, Y, Z) is published by the module but not shown.
- The hide options only hide the HUD cards that the game draws as part of its UI. They do not change anything else on the first screen.

## Assets and license

The package contains no game assets, fonts or text. At runtime the native module reads the game's UI font, frames, gauges, icons, portraits, logo, map markers, text and minimap data from your own game files and hands them to the companion; if they cannot be read, plain flat shapes and the runtime's built-in font are used. Code: GPL-3.0-or-later; see the repository LICENSE.
