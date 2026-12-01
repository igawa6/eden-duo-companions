# Tears of the Kingdom Purah Pad Tools

Generators, build notes, and verification details for [`packages/TearsOfTheKingdomPurahPad`](../../packages/TearsOfTheKingdomPurahPad/README.md) (`dsmod-totk-purahpad`, title `0100F2C0115B6000`, supported builds **1.2.0** `6F32C68DD3BC7D77` and **1.4.3** `277178B7DBA1B6D4`).

| File | What it does |
|---|---|
| `gen_manifest.py` | Rebuilds all five pages (`ready`, `map`, `inventory`, `compendium`, `quests`), widget bindings, unsupported-version overlay, and actions inside `packages/TearsOfTheKingdomPurahPad/dualscreen/manifest.json`. Needs Python 3.10+ stdlib only. |
| `gen_load_plans.py` | Assembles `native/helper/totk/totk-hook.S` (v1.2.0) and `native/helper/totk/totk-hook-143.S` (v1.4.3) with `clang --target=aarch64-none-elf -c`, parses `.text` and `.rela.text`, and writes or `--check`-verifies `packages/TearsOfTheKingdomPurahPad/dualscreen/load-plans/<BUILD64>.json`. |

## Rebuilding the guest load plans (1.2.0 and 1.4.3)

Both `1.2.0` (`6F32C68DD3BC7D77`) and `1.4.3` (`277178B7DBA1B6D4`) use format-2 guest helper plans injected into `main` on load:

- A single-instruction branch patch on a tail `ret` of the main-loop frame tick (`main+0xC30720` in 1.2.0, `main+0x580AD4` in 1.4.3) redirects execution to `totk_hook`, keeping all callee-saved registers intact.
- When idle, the helper writes the `"TOTK"` magic, mirrors the host `epoch`, increments a frame heartbeat, and returns immediately.
- On request (`req_seq != ack_seq` with matching `epoch`), the helper dispatches:
  1. `CMD_HOLD_MATERIALS` (call `PutAwayAll` optional, set carry mode `[PouchMgr+0x1ac4]=1`, `AddHoldMaterial` for 1–5 slots, `StartHold`, pause-exit carry trigger)
  2. `CMD_PUT_AWAY_ALL` (put away held items and clear hold UI state)
  3. `CMD_EXTRACT_ZONAI` (spawn selected `SpObj_*` Zonai capsule in front of Link)
  4. `CMD_SET_PURAH_SENSOR` (update GameData Enum `0x92d92e37` and optional String64 actor `0x1b39e32f`)

Each `.S` file encodes external `main` addresses as placeholder `totk_main_0x<HEX>` symbols paired with `adrp` + `add :lo12:` relocations, and `totk_mailbox` for the 4096-byte shared mailbox (`epoch` at `+8`).

To regenerate or verify both load plans using an AArch64-capable `clang` (including the Android NDK clang):

```sh
python tools/totk-purahpad/gen_load_plans.py --check
```

### Segment layout and symbol verification

The `layout.segments` / `bss_size` fields match the `main` NSO segment bounds from each game version's unpacked ELF (`text`, `rodata`, `data`, `.bss`). Function offsets in `totk-hook.S` (1.2.0) and `totk-hook-143.S` (1.4.3) were identified by matching `GameDataMgr`, `PouchMgr`, `Player` component accessors, and `AddHoldMaterial` / `StartHold` / `QueueEnum` / `QueueString64` cross-references across `1.2.0` and `1.4.3` `main` binaries. Note that on `1.4.3`, `PouchMgr` (`0x3a81678`) and `GameDataMgr` (`0x3ad66b0`) live directly in `.bss` pointers (loaded with a single dereference) rather than via `.got -> *ptr` double dereference.

## How the static C++ data headers were built

The headers under `native/modules/totk_*` ship **only identifiers, coordinates, hashes, recipes, armor upgrade tables, and fallback labels** — all game images, fonts, and localized strings are decoded at runtime from the player's own RomFS via `totk_assets.cpp` and `totk_msbt.h`.

Their contents were derived offline from user-provided TotK RomFS tables (parsed by custom local Python extraction scripts using standard SARC/Zstd + BYML readers against user game dumps, never shipped in the repo):

- **`totk_data.h`**: Map marker coordinates & layers (`MainField` / `MinusField` BYML / `LocationArea` placements) + 32-bit `MurmurHash3_32` Save/GameData discovery flags (Shrines, Lightroots, Towers, Dungeons, Dragon's Tears, Stables, Cities, Caves, 900 Korok flags in `totk_korok_hashes.h`), `PouchActorInfo` item metadata (`recover`, `price`, `life`, `category`), 509 Compendium actor IDs (`PictureBook` index), and 285 quest identifiers (`Challenge.byml`) with coordinates in **`totk_quest_coords.h`**.
- **`totk_boss_data.h`**: 260 overworld Major Boss placements (Talus, Hinox, Molduga, Frox, Flux Construct, Gleeok, Phantom Ganon) with 64-bit `DefeatHonor` Murmur/FNV save-flag IDs, coordinates, map layer, and actor IDs.
- **`totk_bonus_data.h`**: Food/elixir & armor effect metadata (`BonusMeta` keys matching `StaticMsg/Buff.msbt`, effect enum hashes from `GameDataList.Product.*.byml`, and `Armor_*` base defense / `set_id` / part).
- **`totk_combat_data.h` & `totk_extra_data.h`**: Weapon/Bow/Shield base attack/guard/durability, material Fuse attack power (`AttachmentActorInfo`), and Great Fairy upgrade rank material costs (`EnhancementMaterialInfo.byml`).
- **`totk_recipes.h` & `totk_recipes_catalog.h`**: Cooking recipe ingredient rules & meal catalog (`RecipeCard` / `CookData`).
- **`totk_icon_aliases.h` & `totk_warp_unlock.h`**: Fallback actor-to-icon mapping (`Item_*` / `Armor_*`) and Shrine/Tower GameData unlock hash tables.

## Device test coverage

- Tested live on **AYANEO Pocket DS**:
  - **v1.2.0 (`6F32C68DD3BC7D77`)** on **Eden Duo**: verified all 5 pages, MSBT quests/items/bosses/effects/regions, gear equip, fuse, hold materials, Zonai extract, Sensor+, weather/time.
  - **v1.4.3 (`277178B7DBA1B6D4`)** on **Eden Duo** and **Peanuts Native**: verified with both an early-game save (confirming right-arm `IsGet.Obj_*` ability unlock gating and non-empty pouch tab hiding) and a late-game save (equip, hold/fuse, fast travel, weather/time), with no bugs observed so far in testing.
  - **v1.0.0 (`082CE09B06E33A12`) and v1.1.0 (`D5AD6AC71EF53E3E`)**: tested on device and found to lack working support for all features; **1.0.0 – 1.1.2** and **1.2.1** are explicitly refused by `SupportsBuild` in `totk_purahpad.cpp` and verified by the `dsmod-totk-purahpad` test (`totk_purahpad_test.cpp`).
