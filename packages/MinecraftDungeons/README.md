# Minecraft Dungeons companion

A second-screen companion for Minecraft Dungeons. You get your HUD on the second screen, a map of the level you are in, and a loading screen while a level loads.

| Compatibility | Details |
| --- | --- |
| Game | Minecraft Dungeons, title ID `01006C100EC08000` |
| Game version | 1.17.0.0 only (main NSO build ID `13F573E3017996E4`) |
| Runtime | Companion runtime **25** or newer, Android arm64-v8a |
| Tested on | Companion 0.0.55 on an AYN Thor with Peanuts Native. The Retroid Pocket Duo was last tested with 0.0.24. Not tested on Eden Duo. |

On any other game build, the companion stays off and leaves the game alone.

## Pages

| Page | What you see |
| --- | --- |
| **HUD** | The game's bottom HUD, redrawn on the second screen: your three artifact slots, the healing potion, the arrow count and your emeralds, then health, level and XP, and souls. The **Hide in-game dock** switch is here too. |
| **Map** | The map of your level with your position, the objective marker and its distance, a legend with chest and secret counts, and four zoom levels. |
| **Diagnostics** | What the companion found in the game, and how fast it reads it. Useful for bug reports. |

### HUD

- Each artifact slot shows its icon and name. A slot is ready, in use (a yellow frame), on cooldown (a light veil over the part of the slot that is still to go, with a line that moves as it runs down), or greyed out when the game will not let you use it: not enough souls, or your hero is dead.
- Special arrows: when a quiver with special arrows is in use, the arrow hexagon shows the special arrow count with that arrow's icon, and the normal arrow count in small type.
- Tap an artifact slot or the potion to press the pad button that uses it. The Diagnostics page has a switch that turns this off.

### Map

- The terrain you have explored is filled in. Your position is the white arrow, and the objective is the gold hexagon with its distance in metres.
- The legend names the markers (chests, secrets, objective, door, loot) and counts the chests and secrets you have found out of those in the level.
- Four zoom levels, from close to the whole level. The zoom you pick is kept.
- The door, merchant, captain and mystery map icons have not been seen on a device yet, so they are untested.

### Loading screen

While a level loads, the HUD and Map pages show a loading screen: a chest trotting down a torch-lit corridor, with the game's logo above it. The chest, the corridor and the word LOADING are drawn by the companion. The logo is read from your game files.

## Hiding the game's own HUD

You can turn on **Hide in-game dock** to hide the game's bottom HUD on the first screen, since you already see it on the second. It is off by default and is kept between sessions.

- The game's dock is hidden only while the second screen is on the HUD page. On the Map or Diagnostics page, or with the second screen off, the game's dock comes back.
- With the dock hidden, the slot states (ready, in use, cooldown, greyed out) and the special arrows still follow the game. The game stops updating its hidden HUD, so the companion works the states out from the game's own data. The map and the loading screen are not affected.
- Turn the switch off, close the companion or quit the game, and the game's HUD comes back. This is the only change the companion makes to the game. Everything else is read only.

## Pictures and font

The package has no game assets. The pictures and the UI font come from your own game files while you play. If they can't be read, you see plain shapes instead.

## Code

GPL-3.0-or-later; see the repository LICENSE.

- Module source: `native/modules` (`01006C100EC08000.cpp` and `mcd_*`).
- Make the manifest with `tools/minecraft-dungeons/gen_manifest.py`, and check it with `tools/minecraft-dungeons/validate_manifest.py`.
- Build the module with the Android NDK using `tools/minecraft-dungeons/build_module.sh`.
