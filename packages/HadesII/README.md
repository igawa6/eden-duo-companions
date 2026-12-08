# Hades II Nocturnal Grimoire

Title `0100A00019DE0000`, supported builds: Update **v655360** (`A862861FA2EEEDEA`) and Base **v0** (`5219053E5EB156BE`).
Companion `1.0.0` for **Eden Duo** (`min_runtime: 25` or newer) and **Peanuts Native**.

> **Read-only by default (optional Crossroads actions via user RomFS bridge).** Every screen works 100% read-only from live game memory and the player's own RomFS files. If the user installs the optional Crossroads Lua mailbox script (`HadesII-DSMod-Bridge`) in their RomFS mod load path, Crossroads-only hub management actions (garden harvest/plant, Fates claim, Arcana toggle, Weapon/Familiar/Keepsake equip, Cauldron incantations, Wretched Broker, Charon Orders) also become active while standing in the Crossroads.

## Device testing notes

- **Update v655360 (`A862861FA2EEEDEA`)**: tested live on **AYANEO Pocket DS** with **Eden Duo** (`dev.igawa6.edenduo`) and **Peanuts Native** (`dev.nxnative.android.peanuts`), as well as Windows desktop Eden (`--aux-virtual`). Verified across all 26 companion pages: boot version check, live run dashboard, real-time Boon Choice helper, Duo/Element/Infusion tracking, Oath of the Unseen, Fated List, Codex, Bonds, Arcana, Arms & Aspects, Familiars, Keepsakes, Crossroads Garden, Cauldron, and Broker/Charon's Orders.

## Features

- **Boot Check (`boot`)**: Pre-run compatibility check displaying detected Game Build ID, Companion ABI/Runtime version, RomFS text/font status, optional Crossroads Lua bridge status, and live save readiness before auto-switching into gameplay.
- **Current Night (`run`, `choice`, `hex_detail`)**: Live Life + Death Defiances (`LastStands`), Magick (including primed/reserved Magick), Gold Crowns, Nocturnal Arm & Aspect, Biome progress (`Room X / Y`), Guardian distance hint, last 6 chamber reward icons, active Chaos curse countdown, clickable Selene Hex pill opening unlocked Path of Stars Talents (`hex_detail`), equipped Keepsake card (`keepsake`), Familiar & Tool showcase, current chamber character/God, available vs. collected Room Bonuses (greyed out once picked up), Exit Doors with `DUO!` indicators, and automatic real-time **Boon Choice Helper** (`choice`) highlighting Duo unlocks (`2/2` and `1/2` leads), Legendaries, Elemental Infusions, new Fated List boons, and slot replacement warnings.
- **Active Boons & Synergies (`boons`, `boons_detail`, `duos`, `duo_detail`, `vows`, `pins`, `records`)**: 5-Element affinity bar + active/pending Infusion status, scrollable Boon inspector with current rank stats + next Pom scaling, Duo tracker with instant bonus details on tap + prerequisite breakdown, active Oath of the Unseen Vows & Total Fear, Forget-Me-Not Pinned Recipes (`StoreItemPins`) with live ready alerts, and Night History / Records per Nocturnal Arm.
- **Altar, Arms, Familiars & Crossroads (`arcana`, `weapons`, `weapon_detail`, `familiars`, `familiar_detail`, `cauldron`, `market`, `garden`)**: Full Arcana deck (Grasp, Rank, next upgrade cost/bonus), all 6 Nocturnal Arms & 4 Aspects each (5-rank scaling breakdown), Animal Familiars & upgrades, Crossroads Garden plots & remaining combat countdowns, Cauldron Incantations & reagent requirements, and Wretched Broker + Charon's Stash Orders.
- **Book of Shadows (`codex`, `codex_detail`, `relations`, `fates`, `fates_detail`, `inventory`)**: Searchable/categorized Codex (160 entries with portraits and full-screen reader), Olympian & Chthonic Bonds (exact Heart gauges and Gift counts), Fated List Prophecies & Chaos Trials with completion checklists, and categorized Inventory (`Currencies`, `Mining`, `Harvest`, `All`).
- **100% RomFS Art, Font & Multi-Language**: Decodes Hades II's own `.pkg` / `.bntx` / ASTC textures (including auto-trimmed God/Boss door symbols), official `P22UndergroundSCHeavy.xnb` game font (plus Nintendo system font fallback for CJK/Cyrillic/Greek), and `.sjson` localized text tables directly from the player's RomFS (`15` supported languages, with full `ui.*` localization for EN, FR, DE, ES, IT, PT). Zero game assets shipped.

## Screenshots

| Current Night | Active Boons | Altar of Ashes | Book of Shadows |
|:---:|:---:|:---:|:---:|
| <img src="../../screenshots/hades-ii/01-run.png" width="240" alt="Hades II: Current Night"> | <img src="../../screenshots/hades-ii/02-boons.png" width="240" alt="Hades II: Active Boons"> | <img src="../../screenshots/hades-ii/03-altar.png" width="240" alt="Hades II: Altar of Ashes"> | <img src="../../screenshots/hades-ii/04-grimoire.png" width="240" alt="Hades II: Book of Shadows"> |

## Layout

| Path | What it is |
|---|---|
| `dualscreen/manifest.json` | 26 pages, 451 actions, smooth spring scroll regions, and auto-switch `page_binds`. |
| `dualscreen/hades2_font.txt` | Font descriptor routed to `module:hades2:font` (RomFS `P22UndergroundSCHeavy.xnb`). |
| `native/modules/0100A00019DE0000.cpp` | Native module entry point (`GetFontExtensions`, `GetExtensions`, action dispatch, 60 Hz sample pump). |
| `native/modules/hades2_lua.{cpp,h}` | Bounded Lua 5.2 VM table/TValue memory reader supporting pointer compression & hash/array scans. |
| `native/modules/hades2_reader.{cpp,h}` | Game state reader (`CurrentRun`, `GameState`, `ActiveScreens`, `MapState`, `GardenPlots`, `ShrineUpgrades`, `StoreItemPins`, etc.). |
| `native/modules/hades2_sjson.{cpp,h}` | Runtime RomFS SJSON parser with `InheritFrom` chaining, `{$TooltipData.*}` interpolation & tag cleanup. |
| `native/modules/hades2_art.{cpp,h}` | Runtime PKG/BNTX/ASTC texture loader, XNB bitmap font + `sysfont:` TTF fallback, auto-crop for door symbols. |
| `native/modules/hades2_pkg.{cpp,h}` | Supergiant `.pkg` / `.pkg_manifest` archive & DDS/ASTC/BNTX container decoder. |
| `native/modules/hades2_i18n.h` | Language index mapping (`1..15`) and multi-language UI string catalog. |

## Building the Package

- `python tools/hades2/gen_manifest.py` rewrites `packages/HadesII/dualscreen/manifest.json` and `packages/HadesII/package.json` in place.
- Build `dsmod-hades2` via CMake (`native/README.md`) and unit tests (`dsmod-hades2-sjson`, `dsmod-hades2-reader`), strip the `.so` with `llvm-strip --strip-all`, and package with:

```sh
GAMES=hades2 HADES2_LINUX_SO=build/0100A00019DE0000.so \
  HADES2_ANDROID_SO=build-android/0100A00019DE0000.so tools/build_release.sh dist
```

See [`tools/hades2/README.md`](../../tools/hades2/README.md) for generator and verification notes.

## Credits and feedback

Community companion by [Sickops](https://ko-fi.com/sickops) for igawa6's Eden Duo. Code: GPL-3.0-or-later.
