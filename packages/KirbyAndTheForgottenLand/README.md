# Kirby and the Forgotten Land

A second-screen companion for Kirby and the Forgotten Land, made by AlterDigga.

| | |
|---|---|
| Title ID | `01004D300C5AE000` |
| Game version | 1.1.0, main build `A6CE40DC3AEDB1BE...` (the only build the module reads) |
| Package | `min_runtime` 22, native module required |
| Tested with | Peanuts Native on an AYN Thor Max (Android arm64); headless with eden-cli on Linux |
| Languages | The game's, where it uses the Latin alphabet; captions in English and Spanish |

## What the bottom screen shows

Four tabs drawn in the game's style (its font, icons and mission stars, decoded from the player's
own romfs at runtime), in this order:

- **NOW**: the stage being played (from the game's current map path), its Waddle Dees and its
  missions. Missions not yet revealed show as `???`. Inside a stage the missions and cages update
  live, before the game saves them at the stage's end, with the progress of counted missions
  (`2/5`). Loading screens inside a stage keep the page as it was.
- **TOWN**: rescued Waddle Dees, the town level, which places in town are open, the Waddle Live!
  level and what was spent at the café.
- **COLLECTION**: Copy Abilities (tap for each one's description and the shop's Power and
  Rapid-Fire stars), figures (a scroll list; figures not owned yet are question marks) and the
  Treasure Roads by world with best times (undiscovered roads show as `???`).
- **STAGES**: the reached worlds with their stages, Waddle Dees and missions. Worlds not reached
  yet are not shown, to avoid spoilers.
- Star Coins and Rare Stones are on the NOW and COLLECTION tabs.

The page follows the game: NOW when a stage starts, TOWN in Waddle Dee Town, COLLECTION on the
world map. Swipe left and right to change tabs.

It only reads the game. Nothing is written.

## How it reads the game

- The live save tree lives in the current scene's Basil script VM (`[[[main+A65F58]+8]+C7468]`,
  Data heap at vm+0x208 / size vm+0x200). The module finds the `Storage.File.Root` object there by
  its class descriptor, 1 MiB of heap per tick, and reads stages, missions, collection and town
  from it.
- The current place is the map path the scene heap keeps as text (`Town/Town/Step`,
  `Wmap/Wmap/Step`, `Level<w>/Stage<s>/Step`).
- The live missions come from the stage's `Scn.Step.Mission.Manager`: the scene's
  `Scn.Step.SceneChangeCtrl` leads to `Scn.Step.Modules`, which holds it at +0x210; if that control
  is not found, the manager is searched in the heap directly. Under Peanuts Native many class names
  do not read, so an unnamed object in the manager's slot is taken when its shape fits (a control
  with a missions array).
- Cost: about 0.1-0.2 ms a sample on average (60 samples a second, measured headless). The scene
  heap searches are spread over samples and rest while nothing is missing; VmSeq's heaps (the
  fallback Roots) are scanned whole every 30 samples between scenes, every 600 otherwise.
- Names and texts come from the game's MSBT files, the tables from its XBIN files (romfs `yaml/`),
  pictures from its layout archives. The package ships no game art or text.

## Untested

- Other game versions (refused by the build check).
- Languages other than English and Latin American Spanish, and the Spanish pages with a save loaded.
- Eden Duo on a device: the device tests ran on Peanuts Native; Eden was tested headless only.
- The Nintendo Switch 2 Edition and its Star-Crossed World.
