# Rhythm Heaven Groove timing companion

Title `0100D9F01D474000`, base game without updates (`main` build ID `03FF4A3BEC96BDE3`). `min_runtime` 17, no native module.

## Code patches

The data file patches `main` when the game starts. Each patch has a `why` line. Together they:

- record the judged offset of each press into an unused part of the game's own (switched off) timing statistics, and stop the routine that clears that area at stage start;
- keep the stage goal, the menu record and whether Beatspell is up, so the page can read them;
- clear the press history when a new screen is created.

The companion writes nothing to the save.

## Limits

- Minigames show the effects and history but no millisecond value.
- Beatspell shows no input display: it judges its spells itself, and what reaches the history there does not match the player's presses on them.
- The bottom screen is redrawn at about 30 fps in the Peanuts Native app, so the effects are tuned for that.

## Checked

- Eden Duo 1.4.2 on an AYN Thor: the companion loads and works.
- Most of the play testing was on a locally patched Peanuts Native test build: stages, remixes, rhythm toys and score attack. The music-note goal and the replay score blend were compared with the game's own results.
- Not every stage and remix has been played.
