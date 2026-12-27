# Spira for FINAL FANTASY X/X-2 HD Remaster

One Android arm64 companion covers both games in the English Switch collection 1.0.0 (`0100BC300CB48000`, main build `1CE9F39DDB8A1A93`). It needs DSMod runtime 25 or later. It checks the collection build and the full ID of the active program before displaying live data. The two adventures share one package and keep separate notes.

## Using the lower screen

- **Home** opens automatically when the collection loads X or X-2. At the launcher you can browse either adventure on the lower screen. Switching tabs or games there never sends game input. Home shows journal totals before a save loads, then the current area, portraits, progress, gil and play time. Tap Transitions to toggle the small highlight on bottom tab changes.
- **Party** follows the game in progress. Tap a portrait to inspect an ally, then use the arrows to switch members. In battle a signed number beside a bar shows a recent HP or MP change. X shows Overdrive and Defend. X-2 shows known dresspheres and story percentage.
- **Map** shows visited areas and routes. Pinch to zoom or drag a zoomed map. Tap a marker for details. Supported rooms can show a local floor, player arrow, exits and services. When coordinates are unavailable, as on the opening Zanarkand overpass, the floor can appear without a player arrow. Past visits can reveal locations from earlier saves and require confirmation.
- **Journal** includes Journey for story milestones and Collections for items and other optional goals. Tap X or X-2 at the top to browse that game's lists. Tap a circle to mark an entry by hand. Manual checks and visited rooms persist on the device and may carry across saves. Checks supplied by the game, including X's language volumes and X-2's owned outfits, follow the loaded save.
- **Spoilers** stay covered until you reveal an entry or list. Select a row, then tap the bottom strip to see its name. Tap again for a hint. Some acquired items show their names automatically. Switching lists hides revealed entries again. The 139 X and 111 X-2 entries are selected goals. The checkmarks never affect the game's completion percentage.
- **Loadout** lets you inspect items, equipped gear and other owned pieces. Battle reports summarize observed HP and MP changes. Events between samples can cancel out, and a report cannot identify the cause of a change.
- **Dialogue** keeps up to 96 recent subtitle cards per game in memory. Enable English subtitles. Tap Earlier, Later or Latest to review them. Tap a ribbon to bookmark a subtitle and Saved to review up to 96 saved cards per game. Auto open can follow a conversation from Home or Party and return when it ends. It leaves combat and manual browsing alone. Fast skips, hidden screens and unsupported pages can leave gaps. Closing the game or loading a save more than five seconds earlier clears the corresponding history and bookmarks.

Spira reads game memory and local files. It never writes game memory, sends game inputs, edits saves or writes conversations to disk. The image worker decodes portraits, fonts, battle digits and menu textures from the player's game when needed. A drawn emblem fills in where a face is unavailable. No game art, fonts, dialogue or save data ship in the package.

## Build and test

Use Python 3.10 or newer, a C++17 compiler, zlib development headers and [Eden Duo](https://github.com/igawa6/eden-duo)'s `src/core/mods` headers. For Android, use the NDK and the shared release script's Bash and `sha256sum` tools. Tested with Python 3.15 and NDK 28.2.13676358. Set `EDEN_SOURCE_ROOT` to the Eden Duo checkout and `ANDROID_NDK_HOME` to the NDK directory. Run from this repository's root.

```sh
python3 -m venv .venv
. .venv/bin/activate
python -m pip install -r tools/spira/requirements.txt
python tools/spira/fetch_fonts.py
python tools/spira/build.py --sdk "$EDEN_SOURCE_ROOT/src"
GAMES=spira SPIRA_ANDROID_SO="$PWD/build/spira/0100BC300CB48000.so" \
  bash tools/build_release.sh dist
python tools/spira/checks.py dist/0100BC300CB48000-Spira-1.1.0.dsmod.zip
```

The explicit font setup downloads three pinned, hash-checked [Google Fonts](https://github.com/google/fonts) files to `build/spira/fonts`. Barlow Semi Condensed and Spectral use the SIL Open Font License. The build works offline after setup and needs no game files. It compiles the journal, checks every touch target and runs synthetic reader, rendering and module tests before building and stripping the library. The shared packager adds the library digest. Set `SPIRA_VERSION` to override the release version.

For just the tests and previews, skip the Android steps and run the following after font setup. These previews use invented data and emblems. They contain no player captures.

```sh
python tools/spira/build.py --sdk "$EDEN_SOURCE_ROOT/src" --host-only --preview build/spira/previews
```

The [layout generator](../../tools/spira/manifest.py) uses group sizes from the native tracker. Pass `--write-manifest` to the build script after changing the layout. Normal builds fail when the checked-in layout differs. Keep persistent flag names stable across releases.

## Coverage

Version 1.1.0 includes synthetic tests for the game readers, tab and shortcut routing, maps, character status, inventory, battle reports, dialogue bookmarks, icons and all 250 journal bindings. The author also [played it on an AYN Thor](https://github.com/igawa6/eden-duo-companions/pull/148#issuecomment-8110764708): both games up to the first battle on Eden Duo 1.4.2, and X on a Peanuts Native test build. X-2 on Peanuts Native was not tested with this version. The opening Zanarkand roadway showed its floor without a player arrow.

The [1.0.0 test build report and screenshots](https://github.com/igawa6/eden-duo-companions/pull/148#issuecomment-8109724323) cover early play in X and X-2 on an AYN Thor in Eden Duo 1.4.2 and an isolated Peanuts Native build. One Eden Duo crash during the first X battle transition did not recur on retry. Its cause remains unknown. Existing X-2 saves, later parties, all outfits and partly translated Al Bhed subtitles still need live coverage.

[Native module](../../native/modules/spira/src/module.cpp) · [X reader](../../native/modules/spira/tests/x/README.md) · [X-2 reader](../../native/modules/spira/tests/x2/README.md) · [Portrait tests](../../native/modules/spira/tests/icons/README.md) · [Journal references, contains spoilers](../../native/modules/spira/src/tracker/sources.md)

Spira by [Borealising](https://github.com/Borealising/Spira-Companion), [GPLv3](../../LICENSE). Journal artwork adapts [Tabler Icons v3.34.1](https://github.com/tabler/tabler-icons/tree/v3.34.1) under the MIT license. All [license notices](dualscreen/licenses/) are included in the package.
