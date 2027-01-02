# Bayonetta 3 companion

Title `01004A4010FEA000`. Game version **1.2.0** only (main build `B47CC79B88B7091EA514B2B725C50AE01C6F00DF`); other builds are refused. Companion `1.0.1`, `min_runtime` 22.

> **Read-only.** The module reads the game's memory and the player's own RomFS (`EDEN_DSMOD_CAP_ROMFS_READ`). It has no write actions and never changes the game or the save.

## Pages

- **Battle:** character (Bayonetta, Viola or Jeanne), health, magic and the red and yellow lollipop timers, equipped demons and weapons. During a verse, combo, time and damage with the medal each one is worth so far, what is left for Platinum, the running chain, and whether Pure Platinum is still possible. Verses without targets show the numbers only. Below, the medals of the current run.
- **Chapter:** Umbran Tears in the order they appear, best award, and the medal, time, combo and damage of every verse. Results of the current run appear as soon as a verse ends, with a pink edge; the game itself only adds them to the saved bests at the end of the chapter.
- **Arsenal:** weapons, Infernal Demons, accessories, lollipops, Witch Hearts and Moon Pearls. Tap one for the game's own name and description. Weapons and demons not yet obtained stay unnamed.
- **Records:** award, tears and Pure Platinum verses of every chapter on each difficulty. Names of chapters not reached yet stay hidden. Tap a chapter to open it.

## No game assets

The pictures, lettering and texts are decoded at run time from `ui_000.pkz`, `font_000.pkz` and `Text_000.pkz` in the player's own game. `dualscreen/fonts/b3.font` is a 7-byte marker that asks the module for its font. Text and art are US English only.

## Tested

On an AYN Thor with Eden Duo 1.4.2 and Peanuts Native 0.2.3. The screenshots were rendered on a desktop with sample values.
