# Artwork provenance

- `dualscreen/menu/background.png` is a procedural image made by
  `tools/metroid-prime-remastered/generate-menu-background.ps1`. The script starts with a
  near-black canvas and layers seeded red-orange gradients. The game's main menu was a reference
  for the palette and mood only. The script uses no game files or screenshots as input.
- `dualscreen/arm-cannon/` is original art made with an image generator for this companion, then
  cropped, shaped and given shadows by hand. A screenshot of the companion itself was used only as
  a layout reference. No screenshots of the game and no game files were given to the generator.
  The shipped art contains no screenshot pixels, game HUD textures, or baked-in map or readouts.

To rebuild the menu background, run this from the repository root in PowerShell on Windows:

```powershell
./tools/metroid-prime-remastered/generate-menu-background.ps1
```

Pass `-OutputPath` to write a copy somewhere else.

The map, its icons, the beam and visor icons and the Log Book text are not shipped. They are read
from the player's own game files at run time.
