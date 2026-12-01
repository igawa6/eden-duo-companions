# The Legend of Zelda: Tears of the Kingdom Purah Pad

Title `0100F2C0115B6000`, supported game versions **1.0.0 – 1.2.0** (`082CE09B06E33A12`, `D5AD6AC71EF53E3E`, `B424BE150A8E7D78`, `9A10ED9435C06733`, `6F32C68DD3BC7D77`). Other game versions, 1.4.3 included, are refused and the companion says so.
Companion `1.0.0-sickops` for Eden Duo (`min_runtime: 22` or newer).

> **This companion changes your game.** Equip, fuse, pouch edits, meals/elixirs and fast travel act directly on the running game. On game version 1.2.0 it also patches the game's code when the game loads (a small helper for hold, fuse and Zonai actions), and for some actions it presses buttons for you. Keep a backup of your save.

> Players on game version **1.4.3**: use the read-only [Tears of the Kingdom companion 1.0.0 by aldotms89](https://github.com/igawa6/eden-duo-companions/releases/tag/tears-of-the-kingdom-1.0.0) (built on [AurelioB](https://github.com/AurelioB)'s TotK Native, kept untouched in `packages/TearsOfTheKingdom/`). Both companions use title `0100F2C0115B6000`, so installing one replaces the other.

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
| `dualscreen/<BUILD16>.json` | Per-build metadata for TotK v1.0.0 – v1.2.0. |
| `dualscreen/load-plans/` | Guest helper load plan for v1.2.0 (`min_runtime >= 19`); source in `native/helper/totk/totk-hook.S`. |
| `native/modules/totk_purahpad.cpp` | Native companion module (`DecodeFont`, `LoadImage`, live memory sampling & actions). |
| `native/modules/totk_assets.cpp` | Runtime RomFS BNTX/ASTC/BFOTF decoder and procedural Purah Pad UI renderer. |

## Building the Package

`tools/totk-purahpad/gen_manifest.py` rewrites the pages of `dualscreen/manifest.json` in place.

The native module builds through CMake with the other modules (`native/README.md`): target
`dsmod-totk-purahpad`, output `totk-purahpad/0100F2C0115B6000.so` in the build folder (its own folder,
so it does not clash with `dsmod-totk`, the other Tears of the Kingdom module). With `-DBUILD_TESTING=ON`
the `dsmod-totk-purahpad` test checks the module table and the build gate. Strip the Linux and Android
modules and package them with the release script:

```sh
GAMES=totk-purahpad TOTK_PURAHPAD_LINUX_SO=build/totk-purahpad/0100F2C0115B6000.so \
  TOTK_PURAHPAD_ANDROID_SO=build-android/totk-purahpad/0100F2C0115B6000.so tools/build_release.sh dist
```

## Credits and feedback

Written from scratch by [Sickops](https://ko-fi.com/sickops) for igawa6's Eden Duo (with no code copied from TotK Native or `packages/TearsOfTheKingdom/`, which remains untouched). Code: GPL-3.0-or-later.
