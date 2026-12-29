# XCOM 2 Tactical

XCOM 2 in the **XCOM 2 Collection**: program `0100D0B00FB74001` (the collection's game list entry is `0100D0B00FB74000`),
update **v131072**, main build `D76A84B068F61C70`.
Companion `1.3.16` for **Peanuts Native** and **Eden Duo** (`min_runtime: 25`), Android arm64 only.

The War of the Chosen companion is its sibling, [`WaroftheChosenTactical`](../WaroftheChosenTactical/README.md): the same module
source, built for program `0100D0B00FB74002`.

## What it shows

- **Mission (`tactical`)**: the operation's name and objective, the turn, and the squad as cards (class, rank, health, cover,
  actions left, grenades and items; a fallen soldier greys out, a soldier with no actions left dims). The selected soldier's aim,
  mobility, will, defense, weapon and ammo. Every enemy in sight in a list that scrolls,
  with health as pips, armor as gold hexagons and a shield as an orange bar; one the selected soldier cannot target with any
  ability has a grey head and NO TARGET. The soldier's abilities as a row of tiles with charges and cooldowns,
  END TURN (tap twice) and CALL SKYRANGER (`R3`) when it is offered. The mission's timer
  shows turns left, soldiers left (an evacuation with no turn limit) or the security level in the game's own colour, and a
  MISSION COMPLETE or MISSION FAILED card stays up until the Avenger is back.
- **Aiming**: while the game aims a shot, the enemies panel becomes the shot panel: hit and crit chance with the game's own
  breakdown, damage, the rounds the shot takes, and a row of target heads (tap one to aim at it). The target's shield, health and
  armor show what the shot would take: grey for certain, gold only on the higher rolls, with KILL, POSSIBLE KILL and SHRED notes.
  The shield goes first, then the armor, less the shot's pierce, holds back its part. An ability with a target but no hit chance
  (Combat Protocol, a heal) shows the target the same way; for a squadmate, their health and what a heal gives back.
- **Touch control**: tap a soldier card to select that soldier, an ability tile to choose it, a target head to aim at it. The
  module does this by pressing the game's own buttons (`L`, `R`, `ZR`, the D-pad, `A`, `B`, `Minus`, `R3`), one press at a time.
- **Soldier (`soldier`)**: full stats and gear for the selected soldier, with health, armor and shield drawn as bars.
- **Objective (`objective`)**: the mission objectives (on a rescue, the game's counts: rescued of the number needed, still
  waiting, killed) and a map of the squad, the enemies in sight and the objective markers, turned with the game's camera.
- **The Avenger**: a standby page outside missions, then **Research**, **Engineering**, **Armory**, **Geoscape** and **Command**
  pages with the resource bar, projects under way, the roster (sorted by rank, class or status), the Geoscape's missions, dark events, the Avatar Project and
  the campaign's objectives.
- **Top-screen HUD (`hud`, `hqhud`)**: hide or show parts of the game's own HUD, one switch each (ability bar, soldier info,
  weapon, objectives, turn timer, concealment, button hints, health bars, enemy heads, shot details, the talking head; on the Avenger: resource bar,
  clock, events, objectives, warnings, department tabs, button hints, the Avatar Project's meter with its Dark Events
  button, and the talking head), with Immersive, Minimal and Vanilla presets. The choices are kept between sessions.

Two layouts: `1280x960` (4:3, such as the Retroid Pocket Duo) and `canvas_alt` `1240x1080` for panes narrower than 4:3, such as
the AYN Thor.

## Screenshots

The bottom screen on an AYN Thor (`canvas_alt` layout).

| Mission | Aiming | Top-screen HUD | Avenger |
|:---:|:---:|:---:|:---:|
| <img src="../../screenshots/xcom-2/01-mission.png" width="240" alt="XCOM 2: Mission"> | <img src="../../screenshots/xcom-2/02-aiming.png" width="240" alt="XCOM 2: Aiming"> | <img src="../../screenshots/xcom-2/03-hud.png" width="240" alt="XCOM 2: Top-screen HUD"> | <img src="../../screenshots/xcom-2/04-avenger.png" width="240" alt="XCOM 2: The Avenger"> |

## What it reads and writes

- It reads the running game. Three addresses are pinned for this one build (the Unreal Engine 3 name table, `GEngine` and the
  object table, as offsets into `main`); everything else is found through UE3 reflection at run time: the game's state objects
  and their properties, looked up by name. Any other build is refused (`SupportsBuild`).
- **Writes**: only the top-screen HUD's Flash display objects, and only for the parts the player switches off: their visible bit
  and opacity; while aiming, one element's height on screen so it stays put; and the Avatar Project's meter, which the game
  shows again every second, is moved above the screen while it is switched off. A part switched back on is handed back to the
  game. It never writes game state or saves.
- **Nothing of the hiding is saved.** The hidden parts exist only in the running game's memory: if Eden Duo is closed while a part
  is hidden, the game draws its HUD normally again on the next load. The companion keeps only its own switch positions (the
  runtime's persisted flags) and hides those parts again once it is running. While the second screen is gone (the companion
  switched off, ejected or closed), it hides nothing and steers nothing: the game has its own HUD until the screen is back.
- Touch control goes through the runtime's `button` actions (the game's own buttons), not memory writes.

## What ships

The pictures are the companion's own artwork, drawn as SVG by [`tools/xcom2/design/assets.py`](../../tools/xcom2/design/assets.py);
nothing is taken or traced from the game. The font is Barlow Condensed (SIL Open Font License), and its licence ships with it in
`dualscreen/font/OFL.txt`. Game text on the pages (names, abilities, objectives) is read from the running game.

## Device testing notes

- **Peanuts Native** on an **AYN Thor** (Snapdragon 8 Gen 2, Android 13; `canvas_alt` layout) and a **Retroid Pocket Duo**
  (Snapdragon 7 Gen 4, Android 16; 4:3 layout): missions, aiming, touch control, the Avenger pages and the HUD switches, over many
  versions of the companion.
- **Eden Duo 1.4.2** on the AYN Thor: the package is found, the module loads, `canvas_alt` is chosen and the Avenger pages work.
  Missions could not be tested there: on the Thor, Eden Duo is stopped by Android's low-memory killer while loading any XCOM 2
  mission, also with no companion installed.
- **Installing on Eden Duo**: the Add-ons installer refuses the package ("This package is for a different game"), because it
  compares it with the game list entry `0100D0B00FB74000`, while the game runs as `0100D0B00FB74001`. Unzipped by hand into
  `files/load/0100D0B00FB74001/<any name>/`, it loads.

## Layout

| Path | What it is |
|---|---|
| `dualscreen/manifest.json` | 10 pages, two layouts (`rect` and `rect_alt`), written by `tools/xcom2/make_package.py`. |
| `dualscreen/img/` | The companion's own pictures (white masks the pages tint, and two backgrounds). |
| `dualscreen/font/` | Barlow Condensed as a bitmap font, with its OFL licence. |
| `native/modules/xcom2.cpp` | The module (`dsmod-xcom2`; `dsmod-xcom2-wotc` is the same source with `XCOM_TITLE_ID=0x0100D0B00FB74002`). |
| `native/modules/xcom2_font_adv.h` | The font's advances, so the module wraps text as the runtime will. |

## Building the package

```sh
python3 tools/xcom2/make_package.py            # rewrites packages/XCOM2Tactical and packages/WaroftheChosenTactical
GAMES="xcom2 xcom2-wotc" XCOM2_ANDROID_SO=<stripped 0100D0B00FB74001.so> \
  XCOM2_WOTC_ANDROID_SO=<stripped 0100D0B00FB74002.so> tools/build_release.sh dist
```

See [`tools/xcom2/README.md`](../../tools/xcom2/README.md).

## Credits

Community companion by montotech. Code: GPL-3.0-or-later.
