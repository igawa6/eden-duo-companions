# Hades Companion

Title `0100535012974000`. Supported builds: update **v589824** (game 1.0.38233, `D41357A3DA356B09`)
and base **v0** (`C7C02B758C0E1840`). Companion `1.0.1`, `min_runtime: 25`.

> **Read-only.** The module reads the game's memory and the player's own RomFS
> (`EDEN_DSMOD_CAP_ROMFS_READ`). It declares no write capability and never changes the game or
> the save. Taps only choose what the second screen shows.

## Device testing notes

- **Update v589824 (`D41357A3DA356B09`)**: tested on an **AYN Thor** with a Peanuts Native test
  build. Checked against the game's own screens: House and run detection,
  Health, Death Defiance, Obols, Heat, weapon and aspect, boons with icons, Exit Doors, the Duos
  page, the start page, French and English detection, and the tap-for-details panels (Pact,
  resources, boon offers with the game's numbers, boons, Duos, doors, weapon aspect) on an
  end-game save. The fixes found in that pass (held boon values, Duo prerequisite layout,
  resource doors) are checked offline with the reader test.
- **Base v0 (`C7C02B758C0E1840`)**: tested on the same AYN Thor with Peanuts Native, built
  without the update (companion 1.0.1).

## Screenshots

| Escape | Boon Choice | Active Boons |
|:---:|:---:|:---:|
| <img src="../../screenshots/hades/01-run.png" width="240" alt="Hades: Escape"> | <img src="../../screenshots/hades/02-choice.png" width="240" alt="Hades: Boon Choice"> | <img src="../../screenshots/hades/03-boons.png" width="240" alt="Hades: Active Boons"> |
| **House of Hades** | **Start** | **Tap for details** |
| <img src="../../screenshots/hades/04-house.png" width="240" alt="Hades: House of Hades"> | <img src="../../screenshots/hades/05-start.png" width="240" alt="Hades: Start page"> | <img src="../../screenshots/hades/06-weapon-detail.png" width="240" alt="Hades: weapon aspect detail"> |

## Pages

The companion follows the game: the start page before a save is loaded, the House page between
escapes, the Escape page in a run, and the boon choice page while a god's offer is on screen.
The dock switches between Escape, Boons, Duos and House at any time.

- **Start (`boot`)**: a Codex character (portrait, name, epithet and the first entry of their
  Codex page), changed every 20 seconds. No save is loaded yet, so it only shows characters met in
  the House or the first escape (Zagreus, Hades, Nyx, Achilles, Hypnos, Cerberus, Skelly); the save's records (escape attempts, escapes, best Heat,
  favourite weapon) when the game already holds them; one diagnostics line that turns red only on
  an error.
- **Escape (`run`)**: biome and chamber with its Codex portrait, Health bar, Death Defiances as the
  HUD's icons, weapon and aspect, keepsake and companion, Exit Doors with the reward behind each
  (god symbol or reward preview), and the boons at a glance.
- **Boons (`boons`)**: every boon with its icon, rarity frame, god, rarity and level (Poms are
  counted as copies of the trait).
- **Duos & Legendaries (`duos`)**: every Duo and Legendary with at least one prerequisite met,
  available ones first, with what is still missing.
- **House (`house`)**: the House room, the next escape's weapon, keepsake, companion and Heat, and
  the realm's resources (Darkness, Gems, Chthonic Keys, Nectar, Diamonds, Ambrosia, Titan Blood,
  Obols).
- **Boon choice (`choice`)**: opens by itself on the god's offer. Each boon is tagged `DUO!`,
  `LEGENDARY!`, `Unlocks: <Duo>`, Upgrade, Exchange or New, and the god's Duos and Legendaries
  are listed underneath.

## Tap for details

Tap an item to open its detail over the page; tap anywhere to close it. It also closes by itself
when the game changes screen.

| Where | What you tap | What it shows |
|---|---|---|
| Boon choice | an offer | rarity, the description with the game's own numbers (`10 » 15`), the Duo it unlocks |
| Boons, Escape | a boon | god, rarity, level and the description with its current values |
| Duos, boon choice | a Duo or Legendary | its description and each prerequisite set, green once owned |
| Escape, House | weapon, keepsake, companion | the aspect, keepsake or companion effect and its rarity |
| Escape | an Exit Door | the Codex text of the god or reward behind it |
| House | a resource | its Codex entry |
| Header, House | Heat | the Pact of Punishment: each active condition, its rank and points |

Descriptions are the game's own texts filled from the trait's live table. A stat line whose value
the game has not computed (a Duo not taken yet) is left out instead of showing a wrong number.

## Languages

The companion reads the game's language setting and follows it, including a change made in game.
Game names (boons, gods, weapons, keepsakes, Codex) come from the game's text files. The
companion's own labels are translated into English, French, German, Spanish, Italian and
Brazilian Portuguese, and use the game's own wording where the game has it. Other game languages
show these labels in English.

## Known limits

- The save's records on the start page only show if the game holds them before a save is loaded.
- Long "Missing:" lines on the Duos page are cut to one line; tap the row for the full list.
- Hades has no readable XNB font in its RomFS, so text uses the Nintendo system font.

## No game assets

The package ships no game files. Art is decoded at runtime from the player's
`Content/Win/Packages/720p/GUI.pkg`, texts from `Content/Game/Text/<language>/*.sjson`; the
module only holds text and texture identifiers.

## Layout

| Path | What it is |
|---|---|
| `dualscreen/manifest.json` | 6 pages, 145 actions, generated by `tools/hades/gen_manifest.py` |
| `dualscreen/hades_font.txt` | Font descriptor routed to `module:hades:font` (system font atlas) |
| `native/modules/0100535012974000.cpp` | Module entry point: supported builds, art layout, tap actions |
| `native/modules/hades1_reader.{cpp,h}` | Game state reader and detail panels |
| `native/modules/hades1_ui.inc` | Translated labels, generated with the manifest |
| `native/modules/hades1_lua.{cpp,h}` | Bounded Lua 5.2 table reader |
| `native/modules/hades1_sjson.{cpp,h}` | RomFS `.sjson` text catalog |
| `native/modules/hades1_pkg.{cpp,h}` | `.pkg` / `.pkg_manifest` reader, XNBw BC7 and BGRA atlases |
| `native/modules/hades1_art.{cpp,h}` | Texture provider (`module:hades:tex:`) and system-font atlas |
| `native/modules/hades1_reader_test.cpp` | CTest `dsmod-hades-reader` |

`hades1_lua`, `hades1_sjson`, `hades1_pkg` and `hades1_art` started as copies of the Hades II
companion's files (by Sickops) and are kept separate, so a change to one companion never affects
the other. Build and test steps: [tools/hades/README.md](../../tools/hades/README.md).

Code: GPL-3.0-or-later.
