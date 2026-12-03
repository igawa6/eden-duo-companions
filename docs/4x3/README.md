# Community 4:3 companion variants

These seven optional companions use a 1280 × 960 logical canvas. They were accepted on a Retroid Pocket Duo. The current device runs Eden Duo 1.4.1. Use the matching title ID and game update from the table.

## Devices

| Handheld | Lower screen | Validation |
|---|---|---|
| [Retroid Pocket Duo](https://www.goretroid.com/products/retroid-pocket-duo-handheld) | 1280 × 960 | Tested on hardware |
| [Retroid Pocket Duo Lite Plus](https://www.goretroid.com/products/retroid-pocket-duo-lite-handheld) | 1280 × 960 | 4:3 layout target, hardware test pending |
| [AYANEO Pocket DS](https://next.ayaneo.com/article/890) | 1024 × 768 | 4:3 layout target, hardware test pending |
| [Anbernic RG DDS](https://anbernic.com/products/rg-dds) | 960 × 720 | 4:3 layout target, hardware test pending |

Eden Duo can draw this canvas at a uniform scale and map touches back to canvas coordinates. Font legibility, touch behavior, display routing, and game performance depend on the device and firmware.

## Downloads and screenshots

Download the matching `.dsmod.zip` under **Assets** in the [4:3 review release](https://github.com/LPF970915/eden-duo-companions/releases/tag/4x3-preview-2026-12-03). The filename follows `<Title ID>-<CompanionName>-4x3-<PackageVersion>.dsmod.zip`, and `PackageVersion` matches what Eden Duo shows in Add-ons. The release archives are the tested builds with their filenames updated. See the [SHA-256 list](../../variants/4x3/SHA256SUMS) and [package index](../../variants/4x3/index.json).

| Game | Title ID | Tested game update | Companion version | RP Duo screenshot |
|---|---|---|---|---|
| Pokémon Sword | `0100ABF008968000` | 1.3.2 | `1.0.2+4x3.11` | [Pokédex](../../screenshots/4x3/pokemon-sword.jpg) |
| Pokémon Shield | `01008DB008C2C000` | 1.3.2 | `1.0.2+4x3.11` | [Town map](../../screenshots/4x3/pokemon-shield.jpg) |
| Pokémon Brilliant Diamond | `0100000011D90000` | 1.3.0, original game | `1.0.1` | [Party](../../screenshots/4x3/pokemon-brilliant-diamond.jpg) |
| Pokémon Shining Pearl | `010018E011D92000` | 1.3.0, original game | `1.0.1` | [Title screens](../../screenshots/4x3/pokemon-shining-pearl.jpg) |
| The Legend of Zelda: Breath of the Wild | `01007EF00011E000` | 1.9.0 | `1.1.0+4x3.14` | [Field companion](../../screenshots/4x3/breath-of-the-wild.jpg) |
| Persona 5 Royal, Asia | `01004B10157F2000` | 1.0.2 | `1.1.0+4x3.5` | [Companion menu](../../screenshots/4x3/persona5royal-asia.jpg) |
| Animal Crossing: New Horizons | `01006F8002326000` | 3.0.3 | `1.0.2` | [Island map](../../screenshots/4x3/animal-crossing-new-horizons.jpg) |

Each image pairs gameplay above its companion view in physical dual-screen mode. Virtual controls are hidden, and the 1280 × 960 lower image contains only the active companion area. Sword, Shield, Brilliant Diamond, Shining Pearl and Breath of the Wild were captured for this review on Eden Duo 1.4.1. P5R Asia and Animal Crossing use retained images from their acceptance sessions. The P5R pair shows the prologue and its live companion menu from the same session.

Shining Pearl and Brilliant Diamond have separate packages. The P5R package targets the Asian title ID. Breath of the Wild 1.6.0 and Brilliant Diamond with Luminescent Platinum have separate upstream coverage and are outside this validation matrix.

## Install

1. Long-press the matching game in Eden Duo, open **Add-ons**, then select **Install → Dual screen mods** and choose the downloaded ZIP.
2. Enable one companion for the title. Importing a variant can replace the installed companion for that title. Keep the previous ZIP if you want to switch back.
3. Use **Automatic** or **Physical** dual-screen mode and **Fit** under **Companion Ratio**. Restart the game after swapping companions.

The layouts include Simplified Chinese interface improvements where the companion supports them. P5R retains some upstream English artwork and text. Sword and Shield use the user's own console firmware glyphs for CJK text. The packages use the player's game files at runtime.

[4:3 implementation and validation notes](PORTING.md) · [Variant source and build notes](../../variants/4x3/README.md)
