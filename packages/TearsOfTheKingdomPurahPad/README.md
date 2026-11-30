# The Legend of Zelda: Tears of the Kingdom companion (Purah Pad)

Title `0100F2C0115B6000`, supported game versions **1.0.0 – 1.2.0** and **1.4.3** (`082CE09B06E33A12`, `D5AD6AC71EF53E3E`, `B424BE150A8E7D78`, `9A10ED9435C06733`, `6F32C68DD3BC7D77`, `277178B7DBA1B6D4`).
Companion `1.0.0-sickops` for Eden Duo (`min_runtime: 22` or newer).

> **Save backup warning:** This companion writes directly to the running game when using interactive actions (equip, fuse, pouch edits, meals/elixirs, and fast travel). Keep a backup of your save file before using it.

> On game version **1.4.3**, you can choose between this interactive Purah Pad edition (`1.0.0-sickops`) and the read-only [Tears of the Kingdom companion 1.0.0 by aldotms89](https://github.com/igawa6/eden-duo-companions/releases/tag/tears-of-the-kingdom-1.0.0) (built on [AurelioB](https://github.com/AurelioB)'s TotK Native, kept untouched in `packages/TearsOfTheKingdom/`). Installing one replaces the other for title `0100F2C0115B6000`.

## Features

- **Purah Pad (`ready`)**: Live mini-map centered on Link with `-`/`+` zoom, quarter-heart + gloom-broken + yellow bonus heart display, stamina wheel, Zonai Energy Battery (`X / 16`), weather forecast, active food buff, Sage Vow toggles, 1-tap Purah Pad abilities, and equipped Weapon/Bow/Shield cards.
- **Hyrule Map (`map`)**: Sky, Surface, and Depths layers with real-time completion tracking (152 Shrines, 120 Lightroots, 15 Skyview Towers, 900 Koroks, 260 Major Bosses), To-Do / All filter, custom pins (`0/8`), Purah Sensor+, and 1-tap Fast Travel.
- **Pouch & Crafting (`inventory`)**: All 8 categories (Weapons, Bows, Shields, Armor, Materials, Meals/Elixirs, Zonai Devices, Key Items) with RomFS icons, equip/eat/hold/fuse actions, custom armor sets, Great Fairy upgrade materials & `2*` set bonus status, Fuse Simulator, and Recipe Grimoire.
- **Compendium & Adventure Log (`compendium`, `quests`)**: 509 Compendium entries with missing/acquired filters & 1-tap Sensor+, plus 285 Quests across 4 categories with map pinning.

The package ships **no game assets**: icons, map tiles, game font (`Font/Font.Nin_NX_NVN.bfarc.zs`), and localized game text (shrines, quests, bosses, items, recipes) are decoded at runtime from the player's own RomFS.

## Layout

| Path | What it is |
|---|---|
| `dualscreen/manifest.json` | Pages, widgets, actions, page binds, and derived state. |
| `dualscreen/totk_font.txt` | Font selector (`nintendo_NTLG-DB_DH_002:30`) decoded at runtime from RomFS. |
| `dualscreen/<BUILD16>.json` | Per-build metadata for TotK v1.0.0 – v1.2.0 and v1.4.3. |
| `dualscreen/load-plans/` | Guest helper load plans for v1.2.0 and v1.4.3 (`min_runtime >= 19`). |
| `native/modules/totk_purahpad.cpp` | Native companion module (`DecodeFont`, `LoadImage`, live memory sampling & actions). |
| `native/modules/totk_assets.cpp` | Runtime RomFS BNTX/ASTC/BFOTF decoder and procedural Purah Pad UI renderer. |

## Building the Package

```sh
python tools/totk-purahpad/gen_manifest.py
python tools/totk-purahpad/compile_so.py
python tools/totk-purahpad/build_package.py
```

## Credits and feedback

Written from scratch by [Sickops](https://ko-fi.com/sickops) for igawa6's Eden Duo (with no code copied from TotK Native or `packages/TearsOfTheKingdom/`, which remains untouched). Code: GPL-3.0-or-later.
