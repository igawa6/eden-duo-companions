# Star Ocean: The Second Story R (HK) — dual-screen companion

Game: **STAR OCEAN THE SECOND STORY R** 港版（Switch, title ID `0100C5601A2E2000`），
update **1.1.0**（build `E133BB0DDC051598`）。`min_runtime` 22。

**Use NCE, not JIT.** 设计与验证目标是 NCE；当前包尚未完成真机验证。

This package is for the Hong Kong release only. 美版 companion 在
`packages/StarOceanTheSecondStoryR`，两者不共用包。

## Status

Package built; RP Duo Lite Plus NCE validation is pending. The package ships **no game assets**. Pictures, the game's fonts and
the words on the pages are read at run time from the player's own game files and the game's own
text; `dualscreen/pictures.idx` holds only picture names and positions in those files.

## Compatibility

- Game: 港版 `0100C5601A2E2000`, update 1.1.0, build `E133BB0DDC051598`.
- Runtime: 22 or newer.
- Planned test device: RP Duo Lite Plus, latest Eden Duo, NCE, Simplified Chinese.
- Validation status: synthetic tests pass; real-device pages and HideHUD restore still need testing.
