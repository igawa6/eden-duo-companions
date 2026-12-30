# Unicorn Overlord Companion

- **Title ID:** `010069401ADB8000` (USA / Western)
- **Game Version:** `1.05` (`v262144`)
- **Main Build ID:** `C841FFE2717FF03A13990480C51DA73F091C04FA000000000000000000000000`
- **Minimum Runtime:** `18` (Module ABI `1`)

## Pages

- **Home (Overview):** Live Gold, Honors, Renown rank progress bar, Divine Shards, current region/clock/coordinates, leader portrait, and live Commander Next Steps (ready Rapport conversations, promotable allies, active/pinned quests, roster & gear summary).
- **Map:** Decodes Unicorn Overlord's own hand-painted `GUI/Minimap_BG.ftx` (1920×1080 BC7, CRILAYLA-compressed) live at runtime from your `romfs:/Unicorn.CPK` using the exact engine world-to-minimap transform (`0x225694` + `0x3f0f9c`). Auto-follows your player marker across Fevrith with on-screen **`-` / `+`** zoom presets (`Full` / `Wide` / `Med` / `Close` / `Near`) and **`Follow`** recenter, while still supporting free touch pan and pinch-zoom.
  - **Overworld layer filters:** `All`, `Deliver` (towns/cities needing deliveries), `Towns` (deliveries + restored towns + forts/citadels), `Quests` (gold star pinned active quest + violet `!` active quests), `Tasks` (cemeteries, stone slabs/circles, quarries, shrines, black markets, repairable bridges, active NPC/field tasks, treasure spots & nearby collectibles), and `Rapport` (ready conversations).
  - **Stage Battle map:** Automatically zooms tightly onto the active battlefield and plots Ally & Enemy Command Posts (crowns), Garrisons/Towns/Forts/Watchtowers/Bridges (faction-colored castle battlements), Neutral Structures & Barricades, Stage Collectibles/Items, and live deployed Ally & Enemy squads with HP bars.
- **Battle:** Auto-switches when entering a Stage Battle (toggleable in Settings). Displays live Valor points & gauge bar, live Stage Clock countdown (synced to the game's `StageDef` time limit and `[smgr + 0x9B8]` clock, or `[smgr + 0x8B0]` for special timed objectives), split-screen live tactical minimap, deployed squad HP & Stamina cards with leader portraits, and a **Deploy Matchup** view that scans every live enemy squad's 6 soldier slots (`class_id`, `level`, roles) to score your `U1–U10` squads against the stage's enemy army and recommend Front/Back arrangement fixes and Bench swaps from your recruited roster.
- **Squads:** 10-squad selector, 3×2 Front/Back formation grid with live runtime-decoded Vanillaware hero bust portraits (`CharaImg/CharaImg*.ftx` from `UnicornPatch.CPK` / `Unicorn.CPK`), class roles, AP/PP, intra-squad Rapport links, live Synergy Advisor, and Class Counter Matrix toggle.
- **Allies:** Full recruited roster with filters (`Recruited`, `Bench`, `Promotable`, `Unrecruited`), bust portrait detail card, next Rapport step, and Spoiler Shield protection for unrecruited allies.
- **Rapport:** Cross-references live bond points and watched-conversation bitmasks against the game's in-memory Rapport table to list `Ready Now`, `Near Next Lv`, and `All Bonds` with dual portraits and optional map distances.
- **Quests:** Tracks `Active`, `Completed`, `By Region`, and `Missables`. Tap any active quest row to pin/switch your active quest live in-game (`SAVE_BUF + 0x4231A0`), immediately updating Unicorn Overlord's top-screen `ZR` objective tracker and the Map's Gold Star marker, or tap **Unpin** to clear it.
- **Guide:** Quick-reference tabs for `Economy`, `Counters`, `Tactics`, and `Valor`.
- **Settings (`@settings`):** Persisted toggles for Auto-Switch to Battle HUD, Hide Top-Screen Minimap (`Off` / `Map Tab` / `Map + Battle`), Spoiler Shield (ON by default), Guide Tips, and Rapport Map Distances.

## Writes & Safety

**This companion changes your game.** Tapping an active quest row (or **Unpin**) on the Quests page writes a validated active quest ID (`quest_status[qid] == 2`, or `-1` to unpin) to `SAVE_BUF + 0x4231A0`, which is written to your save the next time the game saves. Use this at your own risk and keep a backup of your save.

All memory writes are strictly opt-in or user-triggered and guard-checked:
- **Hide Top-Screen Minimap (default Off):** Toggles the engine's `CUIForm` hide mask (`0x3c` at `+0x3d0`/`+0x7b0`, matching `UcUI_WorldInfo::Hide()` at `0x3eb0fc`) and `CTask` secondary draw-hide bit (`+0x410` bit 1, checked at `0x54eebc`) on verified `UcUI_FlMiniMap` / `UcUI_WorldInfo` / `UcUI_FlClock` and `UcUI_StMiniMap` widgets while on the Map (or Map + Battle) tab, and shifts the Overworld quest objective banner (`UcUI_FlQuestInfo`, `ParamMgr[0x10B4]` / `+0x214`) neatly up into the freed top-right corner. Both the minimap and quest HUD are restored immediately on leaving the tab, entering a stage, returning to the title screen, or when the second screen turns off (`__aux_present == 0`; never persisted in your save).
- **Tap-to-Pin Active Quest:** Writes a validated active quest ID (`quest_status[qid] == 2` or `-1` to unpin) to `SAVE_BUF + 0x4231A0` only when the player taps a quest row or **Unpin**.

## No Game Assets

This package ships no copyrighted game assets or game text. The bundled UI font (`font.mfnt` + `font.png`) is rasterized from Inter SemiBold under the SIL Open Font License 1.1 (`dualscreen/licenses/Inter-OFL.txt`), and all map pins are original vector drawings. All game textures, hero portraits, character/class/region/quest names (`MsgSheet/*.fms`), class tables, Rapport definitions, stage time limits, and quest definitions are decoded at runtime from the player's own game memory and `romfs` CPKs.
