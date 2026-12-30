# Spira for FINAL FANTASY X/X-2 HD Remaster

One Android arm64 companion covers both games in the English Switch collection 1.0.0 (`0100BC300CB48000`, main build `1CE9F39DDB8A1A93`). It needs DSMod runtime 25 or later. It checks the collection build and the full ID of the active program before displaying live data. The two adventures share one package and keep separate notes.

## Using the lower screen

X and X-2 preview side by side as soon as the collection menu appears. Each panel plays up to six short, silent scenes from your installation, fading between them independently. Hold either side to bring it forward or tap it to browse a guide. Start a game on the upper screen and its panel expands into Home when Spira detects the program loading. Turn **Transitions** off on Home for a still launcher.

Press **Minus + ZR** together (Select + R2 on an AYN Thor with standard bindings). Release both and move with the D-pad or left stick. A gold line marks the highlighted title. Press **A** to open a guide or activate a control. Press **B** to return control to the game. Use touch to pan or pinch the map.

- **Home** opens automatically when the collection loads X or X-2. Browse either guide at the launcher. The guide selector disappears when a game starts. Tap the location for Map, a shortcut for its page or a portrait for Status. Transitions toggles the 150 ms highlight on bottom tab changes.
- **Party** shows active members and reserves. In X, Growth shows Sphere Levels, AP and eight field stats. Modes lists the 17 Overdrive modes and remaining requirements. In X-2 the same rows stay in place in battle, with signed HP and MP changes beside each bar.
- **Map** follows the player when the field supplies a reliable position. Pinch to zoom, drag or tap a marker. Region connects visited stops and cycles known services. Past visits asks before revealing places from other saves. A marked route cannot guarantee an exit is open.
- **Journal** tracks 139 goals in X and 111 in X-2. Tap the circle to change a manual check, Pin to show one goal on Home or Next to find the next unfinished entry. Tap the bottom strip to uncover a name, then again for a hint. Names of some acquired items appear automatically. Checks, pins and visits stay on this device and may carry between saves. Live records follow the loaded game.
- **Monster Arena** in X tracks 102 species in 13 areas. Set a goal of one, five or ten of each species. Here selects the current area where supported. Next area skips completed sets. Full first-capture sets count toward the area checklist.
- **Creature Creator** in X-2 shows recruits, reserves and trap pod counts. Fiend Arena lists cup availability and entry counts, including losses. Tap Show names to reveal hidden cups. A dash means the game reading is unavailable.
- **Loadout** lists items and equipment. Select a slot to compare compatible pieces. The current and five recent battle reports summarize observed HP and MP changes. Events between samples can cancel out. Reports cannot identify what caused a change.
- **Dialogue** keeps up to 96 recent subtitle cards per game in memory. Enable English subtitles. Tap Earlier, Later or Latest to review them. Tap a ribbon to bookmark a subtitle and Saved to review up to 96 saved cards per game. Auto open can follow a conversation from Home or Party and return when it ends. It leaves combat and manual browsing alone. Fast skips, hidden screens and unsupported pages can leave gaps. Closing the game or loading a save more than five seconds earlier clears the corresponding history and bookmarks.

Spira reads game memory and local files. It never writes game memory, sends game inputs, edits saves or writes conversations to disk. The image worker decodes launch illustrations, title art, portraits, fonts, battle digits and menu textures from the player's game when needed. The launcher uses Android’s software AVC decoder. If video or artwork is unavailable, it uses stills or original scenery. A drawn emblem fills in where a face is unavailable. The package includes open fallback fonts and no game files or player data.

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
python tools/spira/checks.py dist/0100BC300CB48000-Spira-1.3.0.dsmod.zip
```

The explicit font setup downloads three pinned, hash-checked [Google Fonts](https://github.com/google/fonts) files to `build/spira/fonts`. Barlow Semi Condensed and Spectral use the SIL Open Font License. The build works offline after setup and needs no game files. It compiles the journal, checks every touch target and runs synthetic reader, rendering and module tests before building and stripping the library. The shared packager adds the library digest. Set `SPIRA_VERSION` to override the release version.

For just the tests and previews, skip the Android steps and run the following after font setup. These previews use invented data and emblems. They contain no player captures.

```sh
python tools/spira/build.py --sdk "$EDEN_SOURCE_ROOT/src" --host-only --preview build/spira/previews
```

The [layout generator](../../tools/spira/manifest.py) uses group sizes from the native tracker. Pass `--write-manifest` to the build script after changing the layout. Normal builds fail when the checked-in layout differs. Keep persistent flag names stable across releases.

## Coverage

Spira 1.3.0 includes synthetic tests for both game readers, the runtime, portraits, the launch screen, tab and shortcut routing, all 250 journal bindings, the two collection trackers, character progression, map markers, equipment comparisons, battle reports and dialogue bookmarks.

The [1.3.0 device report](https://github.com/Borealising/Spira-Companion/blob/v1.3.0/docs/1.3.0.md#ayn-thor-results) covers both games on an AYN Thor, frame timing, controller navigation and the limits of the early-game checks. The new launcher reads both movie directories from the base game and the X-2 title artwork from the add-on. A missing clip on one side leaves the other side playing.

The 1.2.1 AYN Thor checks used the English 1.0.0 collection on Eden Duo 1.4.2 and an isolated Peanuts Native test app. The opening Zanarkand map now tracks Tidus in both hosts. Auron's Power Break took his MP from 33 to 25 in both. X-2 kept the field rows in battle and displayed signed changes. [Thor results and remaining coverage](https://github.com/Borealising/Spira-Companion/blob/v1.2.1/docs/1.2.1.md#ayn-thor-results)

The [1.1.0 report](https://github.com/igawa6/eden-duo-companions/pull/148#issuecomment-8110764708) and [1.0.0 test build report](https://github.com/igawa6/eden-duo-companions/pull/148#issuecomment-8109724323) document earlier builds. A crash at the first X battle transition on the 1.0.0 test build did not recur on retry. Its cause remains unknown.

[Native module](../../native/modules/spira/src/module.cpp) · [X reader](../../native/modules/spira/tests/x/README.md) · [X-2 reader](../../native/modules/spira/tests/x2/README.md) · [Portrait tests](../../native/modules/spira/tests/icons/README.md) · [Journal references, contains spoilers](../../native/modules/spira/src/tracker/sources.md)

Spira by [Borealising](https://github.com/Borealising/Spira-Companion), [GPLv3](../../LICENSE). Journal artwork adapts [Tabler Icons v3.34.1](https://github.com/tabler/tabler-icons/tree/v3.34.1) under the MIT license. All [license notices](dualscreen/licenses/) are included in the package.
