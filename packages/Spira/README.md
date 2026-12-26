# Spira for FINAL FANTASY X/X-2 HD Remaster

One Android arm64 companion covers both games in the English Switch collection 1.0.0 (`0100BC300CB48000`, main build `1CE9F39DDB8A1A93`). It needs DSMod runtime 25 or later. It checks the collection build and the full ID of the active program before displaying live data. The launcher can stay on the waiting page until a new game or a save has loaded.

## Using the lower screen

- **Party** follows the game in progress. Tap the arrows for more members. In battle a signed number beside a bar shows a recent HP or MP change. X shows Overdrive and Defend. X-2 shows known dresspheres and story percentage.
- **Journey** tracks selected milestones. **Collections** groups items and other optional goals. Tap X or X-2 at the top to browse that game's lists. Tap a circle to mark an entry by hand. Manual checks persist on the device and may carry across saves. Checks supplied by the game, including X's language volumes and X-2's owned outfits, follow the loaded save.
- **Spoilers** stay covered until you reveal an entry or list. Select a row, then tap the bottom strip to see its name. Tap again for a hint. Some acquired items show their names automatically. Switching lists hides revealed entries again. The 139 X and 111 X-2 entries are selected goals. The checkmarks never affect the game's completion percentage.
- **Dialogue** keeps up to 96 recent subtitle cards per game in memory. Enable English subtitles. Tap Earlier, Later or Latest to review them. Auto open can follow a conversation from Party and return when it ends. It leaves combat and manual browsing alone. Fast skips, hidden screens and unsupported pages can leave gaps. Closing the game clears the history.

Spira reads game memory and local files. It never writes game memory, sends game inputs, edits saves or saves conversation text. The image worker decodes portraits from the player's game when needed. A drawn emblem fills in where a face is unavailable. No game art, fonts, dialogue or save data ship in the package.

## Build and test

Use Python 3.10 or newer, a C++17 compiler, zlib development headers and [Eden Duo](https://github.com/igawa6/eden-duo)'s `src/core/mods` headers. For Android, use the NDK and the shared release script's Bash and `sha256sum` tools. Tested with Python 3.14 and NDK 28.2.13676358. Set `EDEN_SOURCE_ROOT` to the Eden Duo checkout and `ANDROID_NDK_HOME` to the NDK directory. Run from this repository's root.

```sh
python3 -m venv .venv
. .venv/bin/activate
python -m pip install -r tools/spira/requirements.txt
python tools/spira/fetch_fonts.py
python tools/spira/build.py --sdk "$EDEN_SOURCE_ROOT/src"
GAMES=spira SPIRA_ANDROID_SO="$PWD/build/spira/0100BC300CB48000.so" \
  bash tools/build_release.sh dist
python tools/spira/checks.py dist/0100BC300CB48000-Spira-0.1.0.dsmod.zip
```

The explicit font setup downloads three pinned, hash-checked [Google Fonts](https://github.com/google/fonts) files to `build/spira/fonts`. Barlow Semi Condensed and Spectral use the SIL Open Font License. The build works offline after setup and needs no game files. It compiles the journal, checks every touch target and runs synthetic reader, rendering and module tests before building and stripping the library. The shared packager adds the library digest. Set `SPIRA_VERSION` to override the release version.

For just the tests and previews, skip the Android steps and run the following after font setup. These previews use invented data and emblems. They contain no player captures.

```sh
python tools/spira/build.py --sdk "$EDEN_SOURCE_ROOT/src" --host-only --preview build/spira/previews
```

The [layout generator](../../tools/spira/manifest.py) uses group sizes from the native tracker. Pass `--write-manifest` to the build script after changing the layout. Normal builds fail when the checked-in layout differs. Keep persistent flag names stable across releases.

## Coverage

Early play was tested with the full collection and copied saves on an AYN Thor running Android 13 and Turnip T31 in an isolated Peanuts Native 0.2.3-based build. X showed both active HP totals and Defend. X-2 followed damage in two fights and a 4 MP skill cost. Five sampled English subtitle pages in X and seven in X-2 matched the top screen. See the [original test report](https://github.com/Borealising/Spira-Companion/blob/v0.1.0/CHANGELOG.md#test-scope).

Standalone Eden Duo gameplay, later party members, creature teams, all outfits, partly translated Al Bhed dialogue in X-2 and other languages remain unverified. The companion targets X and X-2 only.

[Native module](../../native/modules/spira/src/module.cpp) · [X reader](../../native/modules/spira/tests/x/README.md) · [X-2 reader](../../native/modules/spira/tests/x2/README.md) · [Portrait tests](../../native/modules/spira/tests/icons/README.md) · [Journal references, contains spoilers](../../native/modules/spira/src/tracker/sources.md)

Spira by [Borealising](https://github.com/Borealising/Spira-Companion), [GPLv3](../../LICENSE). The [font licenses](dualscreen/licenses/) are included in the package.
