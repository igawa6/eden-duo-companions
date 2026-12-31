# Plants vs. Zombies: Replanted Companion

- **Title ID:** `01008C50239BE000`
- **Game version:** 1.5.1 (`v393216`), the only one supported; other builds are refused
- **Main build ID:** `FD16CF39105B2A7A3FE4F5997AF8D1FB00000000000000000000000000000000`
- **Minimum runtime:** 22 (module ABI 1)

While you defend the lawn, the zombies stroll past the fence on the second screen, in the manner of the Nintendo DS version. There is nothing to tap: it is there to look at.

- **In a level.** The zombies the game sends out walk by a moment after they appear on the lawn, so nothing is given away. All 26 kinds have their own walk, in front of the yard being played: day, night, pool, fog, roof and roof at night. The game's progress bar with its flags runs along the bottom.
- **Fog levels.** The fog lies over the picture too, and a Blover clears it.
- **Dr. Zomboss.** He bends down, waits and spits fire and ice when he does so on the lawn. The bar shows the damage done to him.
- **Between levels.** The ground beneath the main menu. Open the achievements and the page goes on across both screens as you scroll.

**It never writes to the game.** The module only reads memory; your save is not touched.

**No game assets.** The package holds two plain shapes (a white dot and a gradient strip) and tables of names and numbers. Every picture is built on the device from your own copy: the zombies and Zomboss are animated live from the game's own skeletons, and the scenes, the achievements page and the lettering are put together from the game's own sprites, font and texts. The scenes take about four seconds in the background when the game starts.

## Crows (optional)

Replanted has no crows, so none are included. If you have your own pictures, crows will sit in the yard. Put them in the game's `user:` folder, in a folder named `crow`, as PNG files of 484 x 568: `CrowFlyFrames1` to `4`, `CrowLandFrames1` to `3`, `CrowTakeOffFrames1` and `2`, `CrowIdleFrames1`, `CrowIdleBlinkFrames1` and `2`, `CrowIdleCawFrames1`, `CrowIdlePeckFrames1` to `3`. Peanuts Native 0.2.3 keeps that folder in its private storage, so it cannot be used there yet.

## Limits

- Achievement texts and level names are in English.
- With many different zombies on screen at once they move a little less smoothly.

## Tested

AYN Thor with Peanuts Native 0.2.3: levels 4-6, 5-6 and 5-10, main menu. The game stayed at 59.6 fps. Pages rendered on a PC only, not yet seen on a device in this version: the achievements page. Not tested on Eden Duo, and there is no Linux build of the module.

## Build

The module is `dsmod-pvz` in `native/modules/CMakeLists.txt`; `01008C50239BE000_test.cpp` plays through made-up levels without the game. The `pvz_*_gen.inc` tables hold sprite names, places and timings.

Code: GPL-3.0-or-later. Not affiliated with PopCap or Electronic Arts. You need your own copy of the game.
