# Don't Starve

A second-screen companion for Don't Starve: Nintendo Switch Edition, made by [Shimirus](https://github.com/Shimirus)
with the help of an AI assistant.

| | |
|---|---|
| Title ID | `0100751007ADA000` |
| Game version | 1.0.10 (update `v655360`), main build `5649325AFA6F4F47ABF8DA03FF7BA678`; any other build is refused |
| Package | companion 1.6.0, `min_runtime` 25, native module (Android arm64), format-2 guest helper |
| Tested on | AYN Thor Max with Peanuts Native 0.2.3. The Crock Pot page was only checked on a simulated game. Not tested on Eden Duo |

## What the second screen shows

- **Items**: what you carry, wear and have in the backpack, with counts, durability and freshness. Tap or hold an item for
  the actions the game allows for it at that moment, or to drop it.
- **Crafting**: what you can craft now (**Craftable**) and what you know but lack ingredients for (**Possible**), in the
  game's own categories. **Craft** makes the item; a structure is then placed on the main screen.
- **Map**: the explored part of the map with the game's ground, roads and icons, and your position. Pinch and drag.
- **Crock Pot**: available near a pot. The dishes you can cook with what you carry, worked out with the game's own rules,
  then **Cook** and **Collect**.
- **Guide**: dishes, a pot calculator, recipes and creatures. It works without a loaded game.

Item, category and action names follow the game's language. The companion's own captions and the guide are in English.

## This companion changes your game

It asks the game to act: a helper hooked in `cGame::Update` (`main+0x10A10`) runs a short Lua text on the game's own thread, and only after a tap does it craft, use, eat, equip, drop, cook or collect, through the functions the game itself uses. What changes that way (items used, dropped or cooked) is in your save the next time the game saves. Keep a backup of your save.

The module never writes the game's memory: it only leaves the request in the helper's mailbox. If the host does not install
the load plan, the pages stay readable and the buttons are not offered.

## Limits

- The guide covers the base game and Reign of Giants, not Shipwrecked or Hamlet.
- The inside of Hamlet's buildings is not on the map.

## No game assets

Item icons, map ground, map icons and the page titles' font are decoded at run time from your own copy of the game. The
text font is Nunito (SIL OFL 1.1) and the guide's pictures are rendered from Noto Color Emoji (SIL OFL 1.1); see
`dualscreen/licenses/`. The guide's texts are our own.

## French

`tools/dont-starve/gen_manifest.py --lang fr --out <dir>` writes the same package in French. See the
[tools README](../../tools/dont-starve/README.md).

Code: GPL-3.0-or-later.
