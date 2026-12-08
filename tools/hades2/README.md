# Hades II Nocturnal Grimoire Tools

Generator, build, and test guide for [`packages/HadesII`](../../packages/HadesII/README.md) (`dsmod-hades2`, title `0100A00019DE0000`, supported builds **v655360** `A862861FA2EEEDEA` and **v0** `5219053E5EB156BE`).

| File | What it does |
|---|---|
| `gen_manifest.py` | Rebuilds all 26 pages, scroll regions, `page_binds`, and 451 actions inside `packages/HadesII/dualscreen/manifest.json` plus `packages/HadesII/package.json`. Uses Python 3.10+ stdlib only. |

## Architecture notes

- **100% RomFS & Live Lua 5.2 VM**: Unlike static offset tables, Hades II stores live game state (`CurrentRun`, `GameState`, `ActiveScreens`, `MapState`, `TraitData`, `MetaUpgradeData`, `ShrineUpgrades`, `GardenData`, `WeaponShopItemData`, `FamiliarData`, `StoreItemPins`, `CodexData`, etc.) inside Supergiant's Lua 5.2 VM globals table (`_G`). `hades2_lua.cpp` resolves `_G` across both supported NSO builds and safely traverses Lua arrays, hash tables, and `InheritFrom` chains via bounded `host.read_memory` calls.
- **No Shipped Assets**: Textures are decoded on demand from `.pkg` archives (`module:hades2:tex:<Path>`), fonts from `Fonts/bin/720p/<lang>/P22UndergroundSCHeavy.xnb` (falling back to Nintendo `sysfont:` TTFs only for CJK/non-Latin glyphs), and game text from `Game/Text/<lang>/*.sjson`. All host disk file reads are excluded from the runtime module.
- **Auto-Crop Door Symbols**: `BoonSelectSymbols\*`, `GUI\Icons\Boss`, and `Items\Loot\PreviewOnly\*` textures have wide outer alpha glow halos in Supergiant's `.pkg` sheets; `hades2_art.cpp` automatically crops them around their solid core (`alpha >= 128`) so Olympian symbols match Obols/Life/Pom door icons at full size.

## Regenerate Manifest & Run Offline Tests

```sh
python tools/hades2/gen_manifest.py
```

Native CTest targets (`-DBUILD_TESTING=ON`):

- `dsmod-hades2-sjson`: tests SJSON comment/multiline parsing, `InheritFrom` resolution, placeholder interpolation, and tag stripping (optionally runs against an external dump if `HADES2_ROMFS_DIR` is set).
- `dsmod-hades2-reader`: simulates full Hades II Lua 5.2 tables in synthetic guest memory and verifies `SampleRun`, `SampleBoonsAndDuos`, `SampleStuff`, `SampleRelations`, `SampleCodex`, `SampleArcana`, `SampleArmory`, `SampleFates`, `SamplePath`, `SampleVowsPinsRecords`, and `SampleUpgradeChoice`, plus 60 Hz cache replay stability.
