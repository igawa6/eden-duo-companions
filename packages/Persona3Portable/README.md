# Persona 3 Portable Companion 1.1.0

A second-screen companion for Eden Duo that puts a version of the camp menu, the battle readout, the Tartarus map and dialogue choices on the bottom screen while the game stays on the top screen.

| Compatibility | Details |
| --- | --- |
| Game | Persona 3 Portable **1.0.0** (base game), title ID `0100DCD01525A000` |
| Eden Duo | **Eden Duo 1.3.0 or later** (companion runtime **22**) |

Other game versions are refused, and the companion says so.

## What's new in 1.1.0

- **A new look.** Every page is redesigned with large touch targets, page transitions and route colours: blue for the male protagonist, pink for the female protagonist.
- **New Start page** with Orpheus in a moon ring, drawn from your own game files.
- Everything the companion reads and does stays the same as in 1.0.1.

## Pages

| Page | What it shows |
| --- | --- |
| **Start** | Title lettering and Orpheus in a moon ring until a save is loaded. |
| **Main** | The camp menu, the date and time of day, yen and the party's HP and SP. |
| **Skill, Item, Persona, Equip, Status, S.Link, Calendar** | Laid out like the native camp menu, with the game's own descriptions for items, equipment and skills. Persona shows stats, affinities, skills, skill card and the next skill to learn. S.Link shows each link's rank, its Details line and the members' profiles. Calendar shows holidays, today and full moons. |
| **Battle** | Party HP/SP, ailments and stat changes; enemies with level, arcana, HP and affinities once analyzed. Opens by itself during battles. |
| **Map** | The Tartarus floor as the game's minimap reveals it, with the party's position and facing, stairs, chests, teleporter and nearby Shadows. |
| **Talk** | Choice lists in large text with the speaker and current line; tap to highlight, tap again to choose. |

Using items, changing equipment and changing Persona from the touch screen drive the game's own camp menu one button press at a time, then back out. Nothing is written to the game's memory.

The companion ships no game art: menus, fonts, portraits and text are read from your own game files. The page backgrounds, bands and lettering are drawn from source by the scripts in [`tools/p3p/`](../../tools/p3p/). English game resources only.

## Screenshots

Bottom screen captured on an AYN Thor. The save name is blurred.

| Start | Main | Battle |
| --- | --- | --- |
| ![Start page with the title lettering and Orpheus in a moon ring](../../screenshots/persona3portable/start.png) | ![Main page with the camp menu, date, yen and party HP and SP](../../screenshots/persona3portable/hub.png) | ![Battle page with party HP and SP and an enemy row](../../screenshots/persona3portable/battle.png) |

## Install

1. Use the archive `0100DCD01525A000-Persona3PortableDS-1.1.0.dsmod.zip`. Keep its filename.
2. In Eden Duo, long-press Persona 3 Portable, open **Add-ons**, choose **Install**, and select the ZIP. It installs over 1.0.1.
3. Start the game. The companion appears on the second screen.

## Testing

The Start, Main and Battle pages were checked on an AYN Thor on the male route. The female route and the other pages have not been checked on a device for this release.

## Building

The layout is plain JSON in [`tools/p3p/layout_v1_1.json`](../../tools/p3p/layout_v1_1.json); `python3 tools/p3p/gen_manifest.py` validates it and writes `dualscreen/manifest.json`. The 62 UI images are regenerated with `tools/p3p/gen_thor_assets.py` (see [`tools/p3p/README.md`](../../tools/p3p/README.md)). The native module is `native/modules/0100DCD01525A000.cpp`; release archives are built with `tools/build_release.sh` (`GAMES=p3p`).

## Credits

Companion and native module by [jschroeder1](https://github.com/jschroeder1). 1.1.0 redesign by [speerit1](https://github.com/speerit1).

UI lettering uses the [Inter](https://github.com/rsms/inter) typeface (SIL Open Font License 1.1); the font itself is not included.
