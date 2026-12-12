# FINAL FANTASY I (Pixel Remaster) companion 2.2.0

A second-screen companion for FINAL FANTASY I (Pixel Remaster): the game's minimap and world map with the party marker, an enemy list with HP during battles, party HP and status, session statistics and a list of the enemies met.

| Compatibility | Details |
| --- | --- |
| Game | FINAL FANTASY I (Pixel Remaster), title ID `01000EA014150000`, game update v262144 (display version 1.2.0; main NSO build ID `6B0BD4F481C4114952B2702DEFC18BCD`) |
| Runtime | min_runtime **25** or newer (the runtime numbering of Peanuts Native, the host it was tested on), Android arm64-v8a. The package holds an Android module only; there is no Linux module. |

On any other game version the module does not load and nothing is read. The party panel then says "Reader has not started". If the host reports a loader error, the bottom of the Map page shows "Companion loader error" with the host's reason.

## This companion does not change your game

The module only reads game memory. It never calls the host's memory write function, installs no guest helper and presses no controller buttons. It does not touch save data. The only things stored are the companion's own saved switches on the host side: the theme, the Enemy details switch, the zoom level and four all-time totals.

## Tested

Host: Peanuts Native 0.2.0 on an AYN Thor. Of the five FINAL FANTASY I-V companions, this is the only one that has run on the device, in versions 0.4.0, 1.0.0 and 2.0.0. Seen on the device: the companion loads, the tabs switch pages, the world map with marker and landmarks, party HP matching the game, the enemy list in battle with repeated names, and the Stats and Enemies pages (1.0.0 and 0.4.0, photos). With 2.0.0 the map moved smoothly up and down but stuttered left and right (the owner's report; the place was not named).

Version 2.2.0, this version, adds the features listed under "New in 2.2.0"; they have been tested on a PC only. Version 2.1.0 added the stitched scrolling town map, aimed at that stutter; whether it was a town or dungeon stutter is not confirmed, and a stutter on the world map would not be changed by it. It has been tested on a PC only, against simulated game memory. It has not run on the device. The other features added in 2.0.0 (zoom, Party page, all-time totals, Danger bar, battle opening line) were also checked on the PC only. Not tested on Eden Duo.

The pictures in the repository README (`screenshots/final-fantasy-i-v/`) are PC renderings of the manifest with test data. They are not device screenshots.

## Pages

Four tabs at the top (Map, Party, Stats, Enemies) switch pages. A sideways swipe outside the map also changes page. A **Theme** button on each of the four tabbed pages steps through nine themes: Midnight, Classic, Black, Crystal, Light, Rose, Tower, Lunar and Wind. This game starts on **Light**. The choice is remembered.

| Page | What it shows |
| --- | --- |
| **Map** | Left: the game's own minimap inside towns and dungeons, or the world map, with a red party marker that glides at a constant speed between position changes and a short trail of dots. Tap the map to step through the whole view, zoom 1 and zoom 2; zoomed, the map follows the party. On the world map, squares mark places, exits and gates, grey for places not visited yet, with a "Visited n of m" count. Under the map: the name of the place the party is next to or inside, its shop types and its chest count. Right: one row per party member (4 rows) with name, level, HP numbers and bar, spell charges per spell level and ailments. HP turns amber when low and red at KO, the last HP change shows for a moment, and "LEVEL UP" shows after a level gain. Bottom: gil and play time, battles and enemies defeated this session, and the **Enemy details** switch (off by default, remembered). |
| **Map, during a battle** | The map panel becomes the enemy list: up to nine enemies, each instance separate even when names repeat, with HP numbers and bar, ailments, the last hit, a highlight on the enemy being targeted and "Defeated" when it falls. Above the list: "Preemptive strike", "Back attack" or "Enemies strike first", and "No escape" when the game says the party cannot run. Below it: a summary of the fight. With Enemy details on, each enemy also shows level, attack, defence, weaknesses and resistances, and a line shows the experience and gil the enemies carry. After the fight a short recap shows on the field and the map comes back. |
| **Party** | One wide card per member: name, level, total experience, HP with bar, spell charges per spell level, ailments and a line chart of HP as a share of maximum over the last two minutes. |
| **Stats** | This session: session time, time in battle, battles, enemies defeated, damage dealt, biggest hit, damage taken and gil from fights, plus the last four fights. All time: battles, defeated, damage and time, kept between sessions. A diagnostic line "Scrolling map pictures N dropped M" for the stitched map. A **Screen off** button shows a black page; a tap anywhere brings the Map page back. |
| **Enemies** | Every kind of enemy met this session, up to fourteen, with maximum HP, how many were met and defeated and, with Enemy details on, level, weaknesses and resistances. |

With Enemy details on, the Map page also shows a **Danger** bar on maps with random encounters: how close the next one is, from the game's own counter.

## New in 2.2.0

All of this has been tested on a PC only, against simulated game memory. None of it has run on the device yet.

- **Boss tag.** While a boss is still standing, its name in the enemy list is drawn in yellow (the colour of place squares) and the line above the list says "Boss" (for example "Back attack   Boss   No escape"). The Enemies page marks it "Boss", also with Enemy details off. The game's own boss flag is used (the enemy table column the game itself checks).
- **Buffs in battle.** Haste, Protect, Shell, Reflect, Regen, Float, Image and Invisible show for each party member during a fight: on the Map page as the first buff plus a count (for example "Haste +2"), on the Party page in full. Buffs on an enemy are added to its ailment line. Ailments always come first. While "LEVEL UP" shows for a member, it takes the place of that member's buff line. Whether FINAL FANTASY I puts these spells into the same status list as the later games is not confirmed; if it does not, the line stays empty.
- **Experience to the next level** shows on the Party page, from the game's own next-level figure. The game works that figure out only when it needs it (for example in its status menu), so after a fight it can stay hidden until the menu has been opened. It also hides while "LEVEL UP" shows and at the level cap.
- **Place name above the map.** Inside towns and dungeons the header over the map shows the place's name as the game's own map title gives it, in place of "Minimap". It is read once per map. It is made not to show the previous map's name while the game is still setting up the new map (checked on the PC only).
- **Ships and other vehicles on the world map.** Parked vehicles show as white squares on the world map. A "Vehicle" entry appears under the map while no shop line is shown there. A vehicle parked on a place's square is drawn under it and hidden. The one the party is riding is not marked. Standing next to one names it under the map when no place is nearer.
- **Easier-to-read target.** The enemy being targeted keeps a dark row with a coloured frame, so its text stays readable in every theme. The build now checks every text against every colour that can sit under it.
- **The same loading and error lines on every tab.** The Map, Party, Stats and Enemies pages each say "Reader has not started" when the module is not running, and show the loader error and the version line.
- **Tidier Party page.** One card grid on every member: HP, bar, the last HP change on the right, then experience to the next level and buffs on fixed rows.
- **No blank flash on small maps.** On a town or dungeon map that is not stitched, a changed picture is fetched in the background first and swapped in once it has arrived, so the map no longer goes blank for a moment while the picture changes.

## The stitched town map (new in 2.1.0)

Inside a town or dungeon the game's minimap is a window 34 tiles wide and tall. On a larger map the game scrolls the picture under a marker that stays where it is, and the host can fetch a new picture only about twice a second. Since 2.1.0 the module pastes every fetched picture into one picture of the whole map, at the place the game's minimap camera says it shows, and the page looks at that picture through a window (28 tiles) that follows the camera on every sample. Ground not seen yet is dark and fills in as you walk. Maps of 34 tiles or less, maps that wrap round and maps larger than 126 tiles a side are drawn the old way. One map of this game, 45 x 234 tiles, is too tall for one picture and is drawn the old way.

This part has been tested on a PC only. It has not been seen on a real screen.

## Limits

- One exact game build only (see the table above).
- The boss tag, buffs, place name and vehicle squares are read from fields found in the game's program file. They have not been seen working in the running game.
- Only the eight buffs above are listed; other positive effects are not shown.
- Vehicle squares are plain white squares with no label or icon on the map (the nearest one is named under the map); at most six are shown. A vehicle parked on a place's square is hidden under it.
- Maximum HP is the sum of the base, permanent, temporary and equipment values. Bonuses from passive abilities are left out, so a member with one can show a lower maximum than the game does.
- Enemy attack and defence are the fixed numbers from the game's enemy table, not values changed during the fight.
- The Danger bar is a gauge, not a step count: the game's counter does not move by a fixed amount per step. It stays hidden until the counter has moved on the current map.
- The battle opening line appears a moment after the fight starts and stays for the whole fight. A missing "No escape" does not prove the party can run.
- Hit numbers merge two hits that land in the same instant.
- The enemy list has nine rows and the Enemies page fourteen kinds; more are not shown.
- Shops, inns and stairs are not marked inside towns. Element names are shared between the five games.
- All-time totals are saved every 20 seconds while the second screen is on, so up to 20 seconds can be lost on exit.
- The module's own labels are in English. Names of characters, enemies and places are read from the running game.
- The minimap needs texture readback from the host; without it the map panel says "Texture readback unavailable".

## Assets and license

The package contains no game assets: only `package.json`, `dualscreen/manifest.json` and the module. The minimap picture is read back from the running game. The world map picture is decoded at run time from the player's own game files (romfs); the module source records where the picture's bytes lie in the bundle and a checksum of them, alongside the build ID, the field offsets and enum numbers; these numbers were taken from the contributor's own game files (generated in `ff1/extras_profile.h`, kept by hand in `ffi_live.c` and `ffi_world.h`). Names and enemy data are read from game memory. The page uses the host's built-in font. Code: GPL-3.0-or-later; see the repository LICENSE.

## Build and test

- **Sources.** `native/modules/ffpr/`: `ffi_live.c` with `ffi_world.h`, the shared headers `extras.h`, `stitch.h` and `plain_keys.h`, and the generated headers for this exact build in `native/modules/ffpr/ff1/`. The module is plain C with no library imports and is not part of the CMake tree.
- **Build, test and package.** `python tools/ffpr/build_all.py --sdk <Eden Duo checkout>/src` compiles the Android module, compiles and runs the simulated-memory tests on the build machine, writes `dualscreen/manifest.json` and the `.dsmod.zip` (into `build/ffpr`, or the folder given with `--out`) and opens the package again to check it. `--sdk` (or `FFPR_SDK_INCLUDE`) is the folder that holds the host's `core/mods/dsmod_module_abi.h` and `dsmod_module_extensions.h`. The LLVM tools (clang, lld, llvm-readelf) are taken from `FFPR_LLVM_BIN` when it is set, otherwise from `PATH`. See [`tools/ffpr/README.md`](../../tools/ffpr/README.md).
- **Tests.** `test_ffi_live.c` and `test_extras.h` need no game files: they feed the module fake guest memory. They check the build gate (only the whole build ID above), HP, KO and maximum HP, the field and world map readback path, the marker, scene changes, and the battle, party, statistics and stitched-map logic. Three test groups must pass for each game. Since 2.2.0 they also check the boss tag, buffs, next-level figure, map title, vehicle squares and the preloaded pictures of unstitched maps. `build_all.py` runs them once more with the vehicle markers switched off (once per module source), and checks every text's contrast and the Party page and enemy rows for overlaps.
- **Manifest.** `dualscreen/manifest.json` is generated by `tools/ffpr/dashboard.py` through `build_all.py`. It carries the SHA-256 of the built module, so a rebuild rewrites it.
- **Another game build.** The offsets belong to one build. To support another, regenerate the headers from your own dump as described in `tools/ffpr/README.md`.
