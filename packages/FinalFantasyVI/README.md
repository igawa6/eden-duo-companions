# FINAL FANTASY VI (Pixel Remaster) companion

Title `0100AA001415E000`, game update v458752, main NSO build id `E77331AA7883B5886F853491D38D61EF`
(package gate: first 8 bytes `E77331AA7883B588`). Companion 1.0.0, runtime 25 or newer. Includes an
Android arm64-v8a module. On any other game version the module does not load and nothing is read.

A status page for the second screen. Its quick buttons and the battle input press controller buttons for you.

**This companion changes your game.** It has one option, **Hide battle menu on top**, that hides the game's own
battle menu windows on the first screen while the second screen shows them. The option is off by default; while it is
on, the companion keeps those windows at a scale too small to see, and it gives them back when you turn the option off,
close the companion or quit the game. Nothing else is written: no save data, no stats, no items, no input; the
windows keep working (they take input and move their cursors as always) and the party's HP/ATB window and the enemy
names stay on the first screen. Everything else in this companion only reads the game. Details under "Hide battle
menu on top" below.

Tested on Peanuts Native on a Retroid Pocket Duo; not tested on Eden Duo.

* **Header.** Play time and gil, and below them where you are: the area and map name, such as the town
  and the building in it. The line is hidden while the game gives no place.
* **Party.** One card for each party member: name, level, Front or Back row, then HP and MP
  as `current / maximum` with a bar under each. The cards fill the page: four members get four cards, up to three
  members get taller ones. A member with no MP (such as Wedge and Biggs) shows no MP block.
  * HP turns yellow at half or less, red at a quarter or less, and shows "KO" at 0.
  * Status effects (Poison, Sleep, Mute and so on) appear on a line in orange under the bars, only
    while the member has any.
* **Tab bar and quick buttons.** Every page except the battle page has a tab bar along the bottom (Party, Minimap, Lists, Records; the open page is gold). The status page also has Menu, Map and Encounters buttons (key cap shows the game button they press). Each one presses a game button for 6 frames and gives a click
  haptic. They only do something where the game itself accepts that button.

  | Button | Game button | Where |
  |---|---|---|
  | Menu | X | field, opens the main menu |
  | Map | Y | field, opens the world map or the area map |
  | Encounters | R3 (right stick click) | field, turns random encounters on or off |
  | Minimap | none | opens the Map page (below) |
  | Lists | none | opens the Lists page (below) |
  | Auto-battle | Y | shown instead of the Menu, Map and Encounters buttons while a battle is running |

* **Lists.** The Lists button opens four tabs: Items (consumables with their count), Key items, Espers
  (with who has each equipped) and Magic (a button for each party member; learned spells with their MP cost,
  then spells still being learned with their percentage). Twenty entries to a page with Prev and Next; tap an
  entry to see the game's description under the list, tap it again to hide it. The lists refresh twice a
  second and are not read during a fight. Tap the Party tab to go back to the status page. A page counter and the
  Prev and Next buttons show only when a list has more than one page.
* **Battle.** When a fight starts the second screen switches to a battle page by itself and returns to
  the status page when it ends. The top window shows up to six enemies still in the fight (name, HP bar with
  `current / maximum` and status effects; enemies of one kind are lettered A, B, ...); the rows get larger when
  there are fewer enemies. Below it, one row for each of up to four party members: name, HP and MP (not for a
  member with no MP) as `current / maximum` with bars, status effects and an ATB gauge. The party rows stay
  on the page while the command, spell and item lists are open under them. The character whose command menu is open has a brighter card with a gold frame. In
  turn-based battle (the game's Command battle type) there is no gauge and the card says so. The bottom
  row has the Auto: Off / Auto: On button (Y) and Settings. The status page keeps its Auto button during a
  fight too, for when you opened it by hand. The page change only happens when a fight starts or ends
  while the companion runs; it does not pull you out of a game that is not loaded.
* **Battle input.** While a character is choosing, the lower part of the battle page shows the game's own menu
  as buttons: that character's commands, then the spell or item list (ten to a page, with Page buttons and each
  spell's MP cost or each item's count), and in the target choice the enemy rows and the party cards become
  buttons. A tap does what a player would: the module reads the game's cursor, sends one D-pad press at a time
  (held a few frames, 320 ms apart) until the cursor is on the tapped entry, then A. Enemy targets are walked
  press by press and read back from the game's own target cursor. Back (B) shows in every list and target
  state; the Tab buttons send Left / Right for the command window's Change / Defend tabs. In the target choice the lower
  panel says "Choose a target". It gives up after
  6 s (10 s in a long spell list) or when the menu changes. A disabled command or spell (not enough MP) cannot
  be tapped.
* **Map.** The Minimap button opens a page with the game's own field minimap (the picture the game draws for its
  minimap, without its frame), copied from the GPU with the runtime's texture readback (`"module": {"texture_readback": true}`),
  about seven times a second while no fight runs (between copies the picture slides with the game's camera). The page switches to the battle page when a fight starts, as every page does. The
  game keeps drawing its own minimap on the first screen (ZR hides it there; the companion's copy keeps working). Without readback
  support in the host the page says so. The map is as large as the page allows, with the party's marker: a red arrow pointing the way the party faces, as in the game's own minimap, which moves off the centre near the edge of a map. The picture slides every frame between the copies, following the game's camera, and shows the middle 512 x 512 texels of the game's 592 x 592 minimap picture (a little less than the 544 x 544 the game's own minimap shows, so the picture has room to slide).
  On the world map the tab shows the game's world-map picture (the 800 x 800 sprite its GPS shows, read once a session) with the same red arrow at the party's place, turning as the party does. That read needs Peanuts Native, whose texture readback can decode the game's block-compressed texture (`EDEN_DSMOD_TEXTURE_DECODE_BLOCKS`); Eden Duo's runtime answers INVALID, the module stops asking and the page says "No map here" on the world map.
  Tap the Party tab to go back. The tab you had open (Party, Minimap, Lists or Records) comes back when a fight ends.
* **Hide battle menu on top.** The battle page's bottom row has a "Hide menu" switch (Off / On) (the setting is kept
  between sessions; it starts Off). While it is On, the game's own battle menu windows disappear from the first
  screen and the second screen's battle page is the menu: the command list (Attack, Magic, Item ...), the magic /
  Lore / Rage / Esper list, the item window, the target header (user, command and MP cost), the equipment window, the
  key help bar, the command and Blitz input windows and the banner with the command's name. The party HP/ATB window,
  the enemy names, the battle scene itself, the pause menu (+), the Setzer slot reels and the result screens stay
  drawn. Turning the button Off brings the windows back at once, as does closing the companion (the helper also gives
  them back by itself about a second and a half after the companion stops answering). The button says "n/a" while
  the game's helper is not running (a game that is not loaded yet, or one the companion could not install its helper
  into). The windows still exist and still run; only the drawing is switched off. In the Magic and Item lists the game
  itself hides the party HP window and enemy names to make room for the list, so with the option on the top screen
  shows only the battle scene there; HP and ATB stay on the bottom screen.
* **Records and settings.** The last tab (and the battle page's Settings button) opens a page with the steps,
  battles, defeated enemies, escapes, chests and saves counters and, under them, the **Theme** setting: three
  cards, tap one to choose. **Charcoal** (the default) has neutral graphite windows, warm off-white text and a gold
  accent; **Classic blue** is the earlier navy look; **Parchment** has warm dark brown windows. The text, the gold
  accent and the HP colours (white, yellow, orange, red) are the same in every theme. The choice applies to every
  page at once and is kept between sessions. The page switches to the waiting page and back by itself when a game
  is unloaded or loaded.
* **Waiting.** Until a game is loaded (the title screen has no party yet) the page shows the game's
  name and "Waiting for a game to be loaded".

**Controller focus.** Hold Minus and press ZR to move focus to the page with the D-pad (A presses the
focused button, B leaves; the same chord leaves too). A single button cannot start it: the runtime
takes only a chord of two or more buttons, and L3 and R3 are used by the game in the field. ZR is the
minimap size button there, so it may toggle that once as you enter.

## How it works

The module walks the game's own singletons (Unity IL2CPP) from the class slots in `main`: the
`UserDataManager` (save data, the party list `corpsList`, the owned characters, the current map id), the
`MessageManager` (every text of the loaded language, one dictionary of message id to text), the
`MasterManager` (the game's tables: maps, areas, conditions, character rows) and the `BattlePlugManager`
(battle flag). Every address was found for this one build with Il2CppDumper and checked against the
game's own getters by disassembly; any other build is refused by `supports_build` before a single address
is used. Reads are bounded, validated guest-memory reads, and the module publishes `ff6.*`, `loc.*`,
`party<k>.*` and the counters on every sample. A value it cannot read is left out or published as "not
ready"; nothing waits for the game.

* **Read only, except the hide option.** The module reads the game's memory and writes nothing there. The one
  option that changes the game does it through a small helper the package installs into the running game (a load
  plan, `guest/<build>/load-plan.json`, for this build only): once per frame, on the game's main thread, it sets the
  scale of eight battle menu windows to a value too small to see while the option is on and the companion has renewed
  its lease within the last 90 frames, and puts the scale the game last wrote back otherwise. It calls only
  `Component.get_transform` and `Transform.get_localScale` / `set_localScale`, checks that a window still exists
  before touching it, and never touches gameplay values or the save. Source: `native/helper/ff6_guest_helper.S`,
  notes: `native/helper/FF6-HELPER.md`; the plan is built by `tools/ff6/build_helper_plan.py` from your own
  `main` and carries no game code.
* **No game assets.** The package contains the module, the page layout and the Fira Sans font only; no
  art, font or text comes from the game. The names and place names are read from the running game's memory.
* **Message lookup.** The module hashes a message id the way the game's dictionary does and checks that
  once against a real entry of the table; if that fails it scans the table instead (the host log says
  which, once). Resolved texts are cached and dropped when the game reloads its texts.
* **English names, Latin font.** The page uses Fira Sans (SIL Open Font License 1.1, see
  `LICENSE-FiraSans.txt`), shipped as `ff6_font.mfnt` and `ff6_font.png` and drawn in capitals and small
  letters. It covers letters, digits and a few signs only. Names, places and status effects are shown as
  the game stores them in the loaded language, with tags removed, full-width letters made plain and
  anything else dropped, so a language that is not written in these letters comes out empty or gappy. A name the player has not
  chosen yet falls back to the character's default name, then to "??????" as the game shows it. A status effect whose
  text cannot be read falls back to a short English label.
* **Maximum HP and MP.** The game keeps no stored maximum. The module computes it the way the game's
  menu does, from the base value, the temporary bonus and the equipment term, capped at 9999 and 999
  (assumed standard caps), but it leaves out the percentage bonus that some learned esper abilities
  give. Those characters can show a maximum that is lower than the real one. The maximum shown is never
  lower than the current value, and the formula's own result is published as `party<k>.max_hp_calc` for
  checking.

## Published values

`ff6.ready`, `ff6.in_battle`, `ff6.auto_battle`, the battle values below, `party.count`, `owned.count`, `corps.count`, `gil`, `play.seconds`,
`play.text`, `steps`, `battles`, `escapes`, `chests`, `kills`, `saves`, `area.type`, `area.id`, `map.id`,
`loc.valid`, `loc.area`, `loc.map`, `loc.text`, `map.state` (0 waiting, 1 shown, 2 not found, 3 unsupported), `map.key`, `map.label` and, for party slots 0 to 3, `party<k>.present`, `id`,
`row`, `level`, `hp`, `mp`, `max_hp`, `max_mp`, `hp_state` (0 fine, 1 half or less, 2 quarter or less,
3 KO), `status`, `status_n`, `name`, `base_max_hp`, `base_max_mp`, `max_hp_calc` and `max_mp_calc`.

Battle values, read while a fight runs (zero or empty otherwise): `battle.active` (1 while the battle's
unit lists are valid), `battle.mode` (1 ATB, 2 turn-based, 0 unknown), `battle.wait` (1 when the game's
ATB setting is Wait), `battle.atb_max` (100), `battle.menu` (command menu state: 1 waiting, 2 a character
is choosing, 3 paused), `battle.sub` (the menu's sub-state: 1 command list, 2 and 3 item list and target,
4 and 5 magic list and target, 6 attack target, 7 and 8 equipment, 9 Sabin input, 10 slots),
`battle.active_name`, and, for up to six enemies, `enemy<k>.present`, `name`, `hp`, `max_hp`, `status` and
`status_n`, and for up to four party members `bparty<k>.present`, `name`, `hp`, `max_hp`, `mp`, `max_mp`,
`hp_state`, `atb` (0 to 100), `active`, `status` and `status_n`.

Code: GPL-3.0-or-later; see the repository LICENSE.
