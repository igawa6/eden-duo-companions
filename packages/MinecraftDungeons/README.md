# Minecraft Dungeons companion (work in progress)

A second-screen companion for Minecraft Dungeons. You get your HUD on the second screen, and a map of the level you are in.

| Compatibility | Details |
| --- | --- |
| Game | Minecraft Dungeons, title ID `01006C100EC08000` |
| Game version | 1.17.0.0 only (main NSO build ID `13F573E3017996E4`) |
| Runtime | Companion runtime **25** or newer, Android arm64-v8a |
| Tested on | Peanuts Native on an AYN Thor and a Retroid Pocket Duo. Not tested on Eden Duo. |

On any other game build, the companion stays off and leaves the game alone.

## Hiding the game's own HUD

You can turn on **Hide in-game dock** to hide the game's bottom HUD on the first screen, since you already see it on the second. It is off by default. Turn it off, close the companion or quit the game, and the game's HUD comes back. This is the only change the companion makes to the game. Everything else is read only.

## Pages

| Page | What you see |
| --- | --- |
| **HUD** | The game's bottom HUD, redrawn along the top: the chest and map slots, your three artifacts with their cooldowns, the health heart, the healing potion, roll, arrows, emeralds, your level and the XP bar. Under it are hero cards for level, emeralds, health, XP, arrows and souls. The **Hide in-game dock** switch is here too. |
| **Map** | The map of your level with your position, the objective marker and its distance, the chests and secrets you have found, and four zoom levels. |
| **Diagnostics** | What the companion found in the game, and how fast it reads it. Useful for bug reports. |

## Pictures and font

The package has no game assets. The pictures and the UI font come from your own game files while you play. If they can't be read, you see plain shapes instead.

## Code

GPL-3.0-or-later; see the repository LICENSE.

- Module source: `native/modules` (`01006C100EC08000.cpp` and `mcd_*`).
- Make the manifest with `tools/minecraft-dungeons/gen_manifest.py`, and check it with `tools/minecraft-dungeons/validate_manifest.py`.
- Build the module with the Android NDK using `tools/minecraft-dungeons/build_module.sh`.
