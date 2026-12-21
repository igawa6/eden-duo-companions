# Disney Dreamlight Valley

A bottom-screen map and quest card for Disney Dreamlight Valley, made by mrsnicoleahall.

| | |
|---|---|
| Title ID | `0100D39012C1A000` |
| Game version | 1.25.3 (update v4259840), main build `9A239D3DB569756D` (the only build the module reads) |
| Package | `min_runtime` 22, native module required |
| Tested with | An AYN Thor Max (Android arm64), December 2026 |
| Languages | English names and quest steps (the quest card shows whatever the game's own tracker shows) |

## What the bottom screen shows

- The valley map, the way the game's own map menu puts it together, with a marker where your villager
  stands. The marker's tip points the way you are going.
- The name of the area you are in, at the top.
- Pinch to zoom, drag to move; **Whole map** shows the whole valley again.
- Inside a house the marker steps aside, with a line saying it comes back when you step out into the
  valley. Before a save is loaded the page waits for your villager.
- **The quest card** (new in 1.1.0), under the map: the quest you are tracking, its name and its
  objectives exactly as the game's own quest tracker shows them, with the same counts ("2/5") and done
  ones ticked.
- **Quests** (new in 1.1.0): every quest in progress, the tracked one first, each with its name and what
  to do next, villagers' names filled in. **< Map** goes back.
- **Villagers on the map** (new in 1.1.0): each villager out in the valley, at their spot, as a dot with
  their name. The villager the tracked quest sends you to has a pulsing gold ring and is drawn on top.
  **Villagers** turns them off and on (remembered).

It only reads the game. Nothing is written to it or to your save.

## How it reads the game

- **Where you stand.** `SystemRoot` is found through its class pointer in main (`main+B14B0F8`, with the
  IL2CPP type table as a fallback) and checked by its class name. From there: the player's avatar, its
  transform (Unity's native transform hierarchy: local position, rotation and scale, parents walked up to
  the scene root), the area the game says the player is in, and how many scenes are stacked (one out in
  the valley, more indoors or in a realm). World position becomes map position by a scale and offset
  measured against the game's own map marker. Read ten times a second, sent every tick.
- **The map pictures.** The game's map menu draws the valley from nine pictures in
  `Data/StreamingAssets/aa/switch/ui-images-menu-map-hires_assets_all.bundle`. The module opens that
  bundle from the player's romfs with the repository's shared Unity reader (`chained_echoes_unity`: UnityFS
  blocks, the serialized file, Switch deswizzle), finds the nine textures by name, reads them (Unity 6000.0
  writes no type trees here, so `ddv_art.cpp` reads the Texture2D fields itself), decodes them with the
  host's ASTC decoder and hands them to the page as `module:ddv:map/<piece>` layers of the `valley`
  composite. The composite is preloaded, so the map is ready by the time a save is loaded. Where each piece
  sits is the `Pieces` table in `native/modules/ddv_art.h`: the menu's own layout numbers.
- **Which area a spot belongs to**, until the game names the area itself (it does once the player first
  moves after loading): the top piece that is opaque there.
- **The area names** come from the game's own English text table, `menu.locbin` in
  `Data/StreamingAssets/Localization/LocDB_en-US.zip` (the `label_village_area_*` entries), inflated with
  the Dread module's inflate. Until they are read the pill says Dreamlight Valley.
- If a picture cannot be read the page says so instead of showing an empty sea.
- **The tracked quest** is read from the HUD's own quest tracker: `BaseUiRoot.Instance` (the `UiRoot`,
  checked by class name) -> its menu stack -> the `HudMenu` -> `_questTracker`: the tracked quest's id and
  the list of objective lines the HUD draws, each with its text, done flag, counts and the villager it
  names. The text is the game's own, already filled in, so the card needs no text of its own. Read twice a
  second.
- **The quests in progress** come from the save data in memory: `SystemRoot` -> client -> profile ->
  world -> the mission slots (a protobuf map of queues of `MissionSlot`s). For each slot that is in
  progress: its quest id, the step it is on, and that step's first objective not yet done, with the text
  key of its description and the villager it names. Read once a second.
- **The villagers** come from `SystemRoot._systems`: the `CharacterManager` (found by class name) and its
  set of characters in the scene, each with its item id and transform (walked like the player's). Read
  twice a second, only while the map is showing the valley.
- **Quest names, quest steps and villager names** come from the player's own game files, the same way the
  area names do: `Data/StreamingAssets/itemlist/Mission.json` and `Character.json` (not JSON: a run of
  records, each a protobuf message whose field 1 is the quest's or villager's id and field 3 the text key
  of its name) and the English text table, `LocDB_en-US.zip`. A text key `<table>.<key>` names its table,
  the zip member `<table>.locbin` (matched without regard to case: some keys and members differ in case);
  a step's key comes from memory, as above. The text is cleaned for the page's font (Latin-1 only, the
  game's markup tags removed, curly quotes and dashes made plain). It is read on the module's own thread,
  below the game's threads: the villager names and the quests' name keys once when the companion starts
  (the zip's directory is kept, about 400 KB), each quest's own table only when that quest is first
  seen, and every answer kept. Sampling never waits for a file: a name not read yet shows on the next
  reading.
- **The villagers' pins** are drawn by the module itself when the page asks for `module:ddv:pin/<id>`: a dot
  and the villager's short name in a pill, in Exo 2 Bold (the glyphs, in `ddv_pin_font.inc`, are made by
  `tools/disney-dreamlight-valley/gen_pin_font.py` from the font). The ring and the quest card's boxes are
  pictures drawn by `gen_art.py`.

## Checked

1.1.0:

- The private build this version grew from (the same memory readers and pages, with the game's text and
  the pins packed in instead of read from the player's files and drawn by the module) ran on the device
  above with the quest card, the Quests page, the villagers' pins and the ring, at no cost in frame rate
  (its sample took about 0.21 ms a tick).
- On a computer, against the player's own 1.25.3 files: every quest name (663), villager name (122) and
  quest step (12,047 step keys in `Mission.json`) read by `ddv_text` is the same, letter for letter, as the
  private build's packed-in text, and every villager's pin draws. The pins look the same as the private
  build's, except that a villager's short name is now made by a general rule (drop "The", a title or a
  possessive; a long name cut to its first word) instead of a list of names: 31 of the 119 pins show a
  different short name.
- The readers and the published values on an invented game in memory with invented files (below).

1.1.0 itself has not been run on the device yet: the text thread, the pins drawn by the module and the new
pages are only checked by the tests and the computer runs above.

1.0.0:

- The private build this one grew from (the same reader and page, with the pictures packed in instead of
  read from the game) on the device above: the marker against the game's own map marker at three places
  (within 0.02 map units), the arrow following the direction of travel, the area names, the marker hiding
  in a house, and the frame rate: 29.79 fps with the companion on against 29.80 off.
- This package in the Peanuts companion runtime's own test program on a computer (`rt_test --module`, the
  game's romfs served through the same provider callbacks Peanuts uses for a `.nup`, with an invented
  player): the composite was built from the game's files in about a quarter of a second and the map page
  showed the map, the marker and the area name. The nine pictures match the private build's: every pixel
  within 1 on each channel except 26 of 11.3 million, all on partly see-through edges. The area grid and the names
  are the same.

## Not checked yet

- Other game versions (refused by the build check) and languages other than English.
- Realms (more than one scene on the stack, so the marker should hide as in a house), places the game adds
  after 1.25.3, and the valley's areas while they are still locked.
- Quests whose next step sends you to a place or an item rather than a villager (the ring only follows
  villagers), and villagers in Eternity Isle and other places outside the valley map.

## Build and test

    cmake --build <dir> --target dsmod-ddv dsmod-ddv-reader-test dsmod-ddv-text-test dsmod-ddv-world-test \
      dsmod-ddv-pin-test && ctest --test-dir <dir> -R dsmod-ddv

    python3 tools/build_dualscreen_package.py --package packages/DisneyDreamlightValley --output out/ \
      --version 1.1.0 --min-runtime 22 --abi 1 --build-id 9A239D3DB569756D \
      --module android-arm64-v8a=<path to the module>

`dsmod-ddv-reader` runs the reader on an invented game in memory, with invented text tables in invented zips
and invented map pieces. `dsmod-ddv-text` reads invented item lists and text tables (`ddv_test_files.h`),
`dsmod-ddv-world` the quests, the tracked quest and the villagers from an invented game in memory and what
the page is given for them, and `dsmod-ddv-pin` draws pins for invented names. `dsmod-ddv-art` decodes the
real pictures, area grid and names, reads every quest and villager name and quest step and draws every
villager's pin from a romfs on disk, with Eden's own CPU ASTC decoder; it is skipped unless `DDV_TEST_ROMFS`
points at the player's own extraction (the four files named above, at their romfs paths). No game data is
in the repository.

## Licence and credits

GPL-3.0-or-later. The marker, the pill, the ring and the boxes are drawn by
`tools/disney-dreamlight-valley/gen_art.py`; the font is Exo 2 (SIL OFL 1.1, `dualscreen/LICENSE-Exo2.txt`),
the same atlas as the Dragon Quest Builders 2 companion's, and the pins' letters are Exo 2 Bold.
