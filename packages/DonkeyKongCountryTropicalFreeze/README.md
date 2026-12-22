# Donkey Kong Country: Tropical Freeze

A dual-screen companion for Donkey Kong Country: Tropical Freeze, made by Sauce4117.

| | |
|---|---|
| Title ID | `0100C1F0051B6000` (Base `v0`) / `0100C1F0051B6800` (Update `v131072`) |
| Game builds | Update `v131072` (`F48BD40D89B529C1...`) and Base `v0` (`0E7A480A50A0D3DD...`) |
| Package | `min_runtime` 18, native module required (Android `arm64-v8a`) |
| Tested with | Peanuts Native and Eden Duo on an AYN Thor Max 16 (Qualcomm 8 Gen 2, Android `arm64-v8a`); headless `eden-cli` on Windows |

## What the bottom screen shows

- **Standby / Title & Top Header:** Displays the Tropical Freeze title logo (`Dual Screen Companion v1.0.0` on standby, `Select a Level` on non-playable World Map nodes) and a persistent top HUD showing the active stage badge & name, live **Bananas** (in-stage only), **Banana Coins**, and **Red Balloons**.
- **Level Tab:** Shows **K-O-N-G** letters (Normal & Hard Mode Blue), **Puzzle Pieces** (`collected / total`), compact **Secret Exits** and **Bonus Rooms** cards, and optional **Time Attack** medal targets (*Time Attack Display*).
- **Live Progress Overlay:** Interactive stage timeline (`FIT` and `FOLLOW` 2.5x zoom modes) accessible in-stage and from playable World Map nodes, featuring the live **DK** barrel cursor, positions for **K-O-N-G Letters**, **Puzzle Pieces**, **Bonus Rooms** (`B1`/`B2`), and **Secret Exits**, optional position percentages, and selectable `DIRECT` / `DOGLEG` connector lines.
- **World Tab:** Campaign summary strip (**Completion %**, **K-O-N-G**, **Puzzle Pieces**, optional **Time Attack**), vertical world tabs (**W1 Lost Mangroves** through **W7 Secret Seclusion**), and a scrollable stage list with per-stage collectibles, secret exits, 100% checkmarks, and optional Time Attack medals/best times.
- **Settings & Cheats Overlay:**
  - *Settings:* All Levels Visible on World List (`SHOW`/`HIDE`), Time Attack Display (`SHOW`/`HIDE`, default Hide), Live Tracker Percentages (`SHOW`/`HIDE`, default Hide), Live Tracker Connector Lines (`DIRECT`/`DOGLEG`, default Direct).
  - *Cheats (all default Off):* Infinite Hearts, Infinite Red Balloons, Infinite Banana Coins, Infinite Underwater Air, Infinite Vehicle Shield, and Infinite Banana Juice.

All UI textures and fonts are read at runtime from the player's own Switch RomFS (`UI/UIPak.pak`) via Eden Duo's `read_romfs` and `decode_astc` host APIs. The package ships zero Nintendo or Retro Studios assets.

## How it reads the game

- All live memory reads are gated until an active save slot is detected (`in_save_slot == true`).
- Resolves `CGameState` and `CPlayerState` directly in C++ for both supported builds:
  - Update `v131072`: `[[main + 0x5E1AEF8] + 0x20] + 0x08` (`CPlayerState` at `+0xB8`)
  - Base `v0`: `[[main + 0x5E52F08] + 0x20] + 0x08` (`CPlayerState` at `+0xB8`)
- Validates guest pointers before dereferencing and clamps counts/indices to valid bounds.
- Reads save-slot progress, active stage GUID, live collectibles, and player coordinates (`dk_world_x`/`dk_world_y`).

## What it writes

**Read-only by default.** No memory writes occur unless the user explicitly enables a toggle in the **Cheats** tab (all default Off). Because cheats write into the running game, modified Banana Coin or Red Balloon counts can persist into your save file — please keep a backup of your save before enabling any cheats:

- *Infinite Hearts*: Refills and locks DK & Buddy hearts at max.
- *Infinite Red Balloons*: Locks Red Balloon count at `99`.
- *Infinite Banana Coins*: Locks Banana Coin balance at `999`.
- *Infinite Underwater Air*: Prevents oxygen depletion while swimming.
- *Infinite Vehicle Shield*: Keeps Minecart & Rocket Barrel shields full.
- *Infinite Banana Juice*: Keeps equipped Banana Juice charges full.

## Untested

- Linux `x86_64` desktop builds (this package ships `android-arm64-v8a` only).
- Game builds other than `v0` (`0E7A480A50A0D3DD...`) and `v131072` (`F48BD40D89B529C1...`).
- Languages other than English.
