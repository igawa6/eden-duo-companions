# Artwork provenance

- `dualscreen/menu/background.png` is a procedural image. The generator starts with a near-black canvas and layers seeded red-orange gradients. The game's main menu was a visual reference for the palette and mood. The generator uses no game files or screenshots as inputs.
- `dualscreen/arm-cannon/` contains original artwork generated with OpenAI ImageGen for the companion, with additional cropping, shaping, and shadow work for the shipped pieces. A screenshot of the companion was used as a layout reference during concept development. No screenshots of the game itself or extracted game files were supplied to the image generator. The shipped art contains no screenshot pixels, game HUD textures, or baked-in map or readouts.

To rebuild the menu background, run this from the repository root in Windows PowerShell or PowerShell on Windows:

```powershell
./tools/metroid-prime-remastered/generate-menu-background.ps1
```

Pass `-OutputPath` to write a copy somewhere else. Game-derived content such as the live map and Log Book is read from the player's game files at runtime.
