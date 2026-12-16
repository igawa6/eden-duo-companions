# The Legend of Zelda: Tears of the Kingdom Purah Pad

Title `0100F2C0115B6000`, supported game versions **1.2.0** (`6F32C68DD3BC7D77`) and **1.4.3** (`277178B7DBA1B6D4`). Other game versions (**1.0.0 – 1.1.2**, **1.2.1**) are refused and the companion says so. Players on game versions 1.0.0 to 1.1.2 should keep Purah Pad `1.0.0-sickops`; this update no longer supports those versions.
Companion `1.0.0-sickops.3` for Eden Duo (`min_runtime: 22` or newer) and Peanuts Native.

Eden Duo 1.4.2 adds the optional 1440×1080 layout on wide panes alongside the default 1240×1080 layout.

> **This companion changes your game.** Equip, fuse, pouch edits, meals/elixirs and fast travel act directly on the running game. On both supported versions (1.2.0 and 1.4.3) it also patches the game's code when the game loads (a small helper for hold, fuse, Purah Sensor+, and Zonai capsule actions), and for some actions it presses buttons for you. Keep a backup of your save.

> On game version **1.4.3** you can choose this companion or the read-only one: the [Tears of the Kingdom companion 1.0.0 by aldotms89](https://github.com/igawa6/eden-duo-companions/releases/tag/tears-of-the-kingdom-1.0.0) (built on [AurelioB](https://github.com/AurelioB)'s TotK Native, kept untouched in `packages/TearsOfTheKingdom/`). Both companions use title `0100F2C0115B6000`, so installing one replaces the other.

## Device testing notes

- **1.2.0 (`6F32C68DD3BC7D77`)**: tested on Pocket DS with Eden Duo (live HUD, map, pouch equip/fuse/hold/eat, Zonai capsule deploy, Compendium, Adventure Log MSBT text, weather/time).
- **1.4.3 (`277178B7DBA1B6D4`)**: tested on Pocket DS with both **Eden Duo** (`dev.igawa6.edenduo`) and **Peanuts Native** (`dev.nxnative.android.peanuts`), including early-game save unlock gating (`IsGet.Obj_*` ability visibility, non-empty inventory tab visibility), weather/forecast (`WorldMgr` BSS/GOT lookup), pouch equip (`GetPouchMgrAddr` module-vs-heap bounds), and guest helper actions (`CMD_HOLD_MATERIALS`, `CMD_PUT_AWAY_ALL`, `CMD_EXTRACT_ZONAI`, `CMD_SET_PURAH_SENSOR`). No bugs have turned up in my tests on either platform so far, and feedback is very welcome if any issue shows up so I can fix it.
- **1.0.0 (`082CE09B06E33A12`) and 1.1.0 (`D5AD6AC71EF53E3E`)**: tested on device; some features do not work properly on those versions, so **1.0.0 – 1.1.2** are refused at startup cleanly alongside **1.2.1**.

## Features

- **Purah Pad (`ready`)**: Live mini-map centered on Link with `-`/`+` zoom, quarter-heart + gloom-broken + yellow bonus heart display, stamina wheel, Zonai Energy Battery (`X / 16`), weather forecast, active food buff, Sage Vow toggles, 1-tap Purah Pad abilities (auto-gated to unlocked abilities), and equipped Weapon/Bow/Shield cards.
- **Hyrule Map (`map`)**: Sky, Surface, and Depths layers with real-time completion tracking (152 Shrines, 120 Lightroots, 15 Skyview Towers, 900 Koroks, 260 Major Bosses), To-Do / All filter, custom pins (`0/8`), Purah Sensor+, and 1-tap Fast Travel.
- **Pouch & Crafting (`inventory`)**: All 8 categories (Weapons, Bows, Shields, Armor, Materials, Meals/Elixirs, Zonai Devices, Key Items) with RomFS icons (tabs auto-hidden when empty/locked), equip/eat/hold/fuse actions, custom armor sets, Great Fairy upgrade materials & `2*` set bonus status, Fuse Simulator, and Recipe Grimoire.
- **Compendium & Adventure Log (`compendium`, `quests`)**: 509 Compendium entries with missing/acquired filters & 1-tap Sensor+, plus 285 Quests across 4 categories with map pinning.

The package ships **no game assets**: icons, map tiles, game font (`Font/Font.Nin_NX_NVN.bfarc.zs`), and localized game text (items, shrines, locations/regions, bosses via `ActorMsg/Boss.msbt` & `PictureBook.msbt`, buffs/effects via `StaticMsg/Buff.msbt` & `CookEffect.msbt`, quests via `ChallengeMsg/Info_*.msbt`) are decoded at runtime from the player's own RomFS.

## Layout

| Path | What it is |
|---|---|
| `dualscreen/manifest.json` | Pages, widgets, actions, page binds, and derived state. |
| `dualscreen/totk_font.txt` | Font selector (`nintendo_NTLG-DB_DH_002:30`) decoded at runtime from RomFS. |
| `dualscreen/<BUILD16>.json` | Per-build metadata for TotK v1.2.0 and v1.4.3. |
| `dualscreen/load-plans/` | Guest helper load plans for v1.2.0 and v1.4.3 (`min_runtime >= 19`); sources in `native/helper/totk/totk-hook.S` and `native/helper/totk/totk-hook-143.S`. |
| `native/modules/totk_purahpad.cpp` | Native companion module (`DecodeFont`, `LoadImage`, live memory sampling & actions). |
| `native/modules/totk_assets.cpp` | Runtime RomFS BNTX/ASTC/BFOTF decoder and procedural Purah Pad UI renderer. |
| `native/modules/totk_msbt.h` | Runtime `Mals/<lang>.Product.*.sarc.zs` MSBT parser for items, quests, bosses, buffs/effects, and locations/regions. |

## Building the Package

- `python tools/totk-purahpad/gen_manifest.py` rewrites `dualscreen/manifest.json` in place.
- `python tools/totk-purahpad/gen_load_plans.py [--check]` compiles/verifies `dualscreen/load-plans/<BUILD64>.json` from `native/helper/totk/totk-hook.S` (1.2.0) and `native/helper/totk/totk-hook-143.S` (1.4.3). See [`tools/totk-purahpad/README.md`](../../tools/totk-purahpad/README.md).

The native module builds through CMake with the other modules (`native/README.md`): target `dsmod-totk-purahpad`, output `totk-purahpad/0100F2C0115B6000.so` in the build folder (its own folder, so it does not clash with `dsmod-totk`, the other Tears of the Kingdom module). With `-DBUILD_TESTING=ON` the `dsmod-totk-purahpad` test checks the module table and the build gate (`1.2.0` and `1.4.3` accepted; `1.0.0–1.1.2`, `1.2.1`, and unknown IDs refused). Strip the Linux and Android modules and package them with the release script:

```sh
GAMES=totk-purahpad TOTK_PURAHPAD_LINUX_SO=build/totk-purahpad/0100F2C0115B6000.so \
  TOTK_PURAHPAD_ANDROID_SO=build-android/totk-purahpad/0100F2C0115B6000.so tools/build_release.sh dist
```

## Credits and feedback

Written from scratch by [Sickops](https://ko-fi.com/sickops) for igawa6's Eden Duo (with no code copied from TotK Native or `packages/TearsOfTheKingdom/`, which remains untouched). Code: GPL-3.0-or-later.
