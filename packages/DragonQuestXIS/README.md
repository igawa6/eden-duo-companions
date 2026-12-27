# DRAGON QUEST XI S: Echoes of an Elusive Age - Definitive Edition

A bottom-screen companion for DRAGON QUEST XI S. The map (1.0.0) was made by mrsnicoleahall; the markers, the black background, the other pages and what is done by touch (1.1.0) by GregVasquezTech.

| | |
|---|---|
| Title ID | `01006C300E9F0000` |
| Game version | 1.0.3 (update v196608), main build `1719AABFA5EAE42B` (the only build the module reads) |
| Package | `min_runtime` 22, native module required |
| Tested with | Eden Duo 1.4.2 on an AYN Thor Max (Android arm64), December 2026 |
| Languages | English: the companion's own text and the game's texts it shows |

## What the bottom screen shows

Six pages, Map, Party, Items, Recipes, Quests and Bestiary, with their names at the foot of the screen; the game's own pointer marks the open one. A seventh, Battle, is only there during a fight.

- The game's own map picture of the area the hero is in (the same picture its minimap and area map use), with the game's own
  arrow where he stands, pointing the way he faces, and the name the game writes on
  screen for the part he is in (not the title its map shares with the parts beside it).
- The background is the game's own parchment on dark blue. Black background, the last line of the Filter list, makes every page true black instead, for OLED
  screens, and takes the parchment out of the maps; it is off at first and the choice is remembered.
- Icons for places and for what can be picked up. The story goal, quests, shops and services, and camps and travel are on at first; what can be picked up is off. The Filter button at the top right opens a short list with a switch for
  each kind (the story goal, quests, shops and services, camps and travel, chests, sparkly spots, gathering spots, pots with barrels and wardrobes, bookshelves) and how many the map has;
  a red tick marks the ones that are on, and the choice is remembered. What the hero already has is counted ("1/3") and shown in
  grey; the switch under the kinds, Collected items, hides it instead. The list's two buttons, Default and All, set every kind at once; each can still be switched by itself. The list scrolls. A tap beside the list closes it. A tap on an icon
  points it out and opens a card with what is in it, each item with its own picture; a tap on the card, or on the icon
  again, closes it.
- Story goal: the hint the game's own map screen gives, in a small frame at the foot of the map (at its top where it would cover the sign), and the game's pink sign on the way out
  that leads there, area by area, or on the goal's Zoom point on the world map. In the goal's own area, for hints that name no place and where
  no way on foot is known, only the hint shows.
- Quests: who gives each side quest, once it can be had. The game's purple sign means someone to talk to (a new quest, or one
  ready to hand in), its scroll a quest that was accepted, grey a finished one. The card has the quest's name and how far it is.
- Any area's map: the Places button opens the list of the places the hero has been to, and the world map with the
  Zoom points he can use; a tap on one opens that place's map. The arrows under the title turn to the area's other floors, the
  hero's arrow goes back to where he is, and so does walking into another area. A switch at the foot of the list adds the
  places not visited yet; it is off at first.
- The Party page: who is in the party, their HP and MP, and the party's gold. A tap
  on one of them shows him at length: experience and what the next level still takes, skill points, attack, defence and the other
  attributes as the game's own menu gives them, and what he wears. Who has not joined yet is not shown.
- The Items page: what the party has, under five headings (items, equipment, materials, key items, recipe books), in the
  order of the game's own bags. The face of the one who carries a thing stands beside it. A tap on a line shows it at the right: its picture, what the
  game says of it, who wears or carries it, and for gear what it adds.
- The Recipes page: the forging recipes learned so far, as weapons, armour and accessories; a red tick marks those there are materials
  for. A tap shows what a recipe takes, against what the party has, and what the piece adds. Recipes not learned yet are not shown. Its last heading, Mini
  Medals, has the rewards received and the next one, once the party has the book the medals are stamped in.
- The Quests page: the side quests under way (those ready to hand in first), those that can be had in places the hero has been to, and
  those finished; the story's present hint stands first among those under way. A tap shows what the game says of a quest at that point, its
  reward once it is accepted, as in the game's own journal, and where it was given. "Show on the map" opens that place's map with the one who gave it pointed out, whether or not the
  Quests switch is on. Quests that cannot be had yet are not shown.
- The Bestiary page: every kind of monster beaten so far and how often, in the order of the game's own book, by family, from A to Z or the most
  beaten first, each with its picture. A tap shows one at length: its HP, MP and other values, the experience and gold it is worth, how much more or less
  damage it takes from each of the seven elements, what it may drop and how often, where it lives as far as the present act, and what the game's book says of it. Kinds not beaten yet are not shown.
- The Battle page opens by itself when a fight begins, and gives way to the page before it when the fight is over. It shows whose turn it
  is and, as faces, who comes next, the monsters with their pictures and statuses, and the party's HP, MP and statuses, larger the fewer they are. A tap on a monster shows
  how much more or less damage it takes from each element, what it may drop, and the experience and gold it is worth; another tap puts that away. The Options button has four switches, all
  off at first: Monsters' HP; Monster details, which keeps those of one monster open; Details of new monsters (else those of a kind the party has not beaten
  yet stay hidden); and Pep gauge, a bar for each of the party with the points the game counts towards pepping up. The game's sign beside it lights up once it can
  happen at any turn. After the fight: experience, gold, items and new levels.
- The lists, the pages and the card are drawn with the game's own menu window, icons and font.
- When he walks into another area, that area's picture. Pinch to zoom, drag to move.
- Before a save is loaded the page is empty; on loading screens the last picture stays up.

**This companion changes your game.** Using items, changing gear and opening the game's skill screen by touch are off until you switch them on. They run the game's own code, so what you do with them is written to your save the next time the game saves. Even with them off, the companion adds a small helper to the running game when it starts. Keep a backup of your save.

Three things act in the game, and each is off until switched on.

**Use items by touch** is a switch under a usable item on the Items page. With it on, the companions stand below it with their HP and MP, and a tap on
one uses the item on them. The game's own code for its item menu does it: it takes one from the bag only if it had an effect, so a
healing item is not wasted on someone at full HP. The game's rules come first: not in a battle, with a menu open or during a scene. Items with an event of their
own (those that raise an attribute, or that travel) are left to the game's menu. Once the last one is used, no other item is chosen until you tap one.

**Change gear and use skill points by touch** is a switch at the foot of the Party page. With it on, a tap on one of the six places on the body lists what
that companion can wear there: what is worn now, then the best first, from the bags and from what the others carry and do not wear.
A tap on a piece shows each attribute as it is and as it would be, by the game's own sum, and what else would come off, such as a shield for a two-handed sword;
"Put it on" or "Take it off" then does it, with the game's own code and rules. As in the game's menu, a piece from the bag goes to the companion's own bag and what it replaces
goes back to the bag; with no room there nothing is changed. A second weapon is only listed for those who may hold one.

**Use skill points**, beside that switch, opens the game's own screen for them on the main screen, where the points are spent as always. B closes it.

All of these need frame generation to be off when the game starts; the page says so if their helper is not there. None works in a battle, with a menu open or during a scene.

## How it reads the game

- **Which area, and where the hero is.** From the game's engine object (main+0x8501D88): its game instance,
  the first local player and its controller, then the hero's position and turn from his root component, and
  the area row the game's own minimap is showing from the HUD's map controller. Every pointer must be
  readable, non-null and 8-byte aligned before it is followed; a broken chain (title screen, loading)
  keeps the last picture and is logged once.
- **The map pictures** are read from the player's own `pakchunk0-Switch.pak` and `pakchunk1-Switch.pak`
  through `read_romfs`. The module never reads the archives' index: `dq11_maps.inc` pins each picture as
  {archive, offset, length, size, block lengths, CRC-32 of the stored bytes, CRC-32 of the decoded file},
  and a read is refused unless both checksums match, so another build or a damaged file gives no picture,
  never a wrong one. The blocks are LZ5 2.0 (`dq11_lz5.c`, its Huffman streams through zstd's HUF
  decoder) and the pictures DXT1 (`dq11_tex.cpp`), shown whole up to 1100 px a side, else at half size (the largest, 2100 px, at 1050 px).
- **Where on the picture.** Each area's picture was made by a minimap camera in its level. Its centre and
  width, and which picture and camera each area row uses, are pinned too (280 cameras, 562 rows). 104 rows the first version
  had no camera for (the whole of one city among them) now have theirs, so the arrow shows there as well.
- **The parchment** (`dq11_ink.cpp`), taken out only with the black background on. Every page is painted on the same sheet. The module works the bare sheet out
  from nine small pages, once, then keeps what is bluer, greener or clearly lighter than the sheet, the shade around it
  and what it encloses, and blackens the rest. World maps are left alone.
- **The pickups** (`dq11_pickups.inc`: kind, place, amounts and item numbers) were read from the levels and the item
  tables: 1211 on 183 pictures. Chests and pots name their page; for the others the level's floor volumes do, or, outside those, the
  picture that draws the spot as lit ground (each darkens the other floors), then the nearest volume or named pickup. Of 235 pickups with a named page and
  more than one floor to choose from, this gives the right one for 232. Wells are maps of their own, listed as one more floor of their area. Some levels are
  loaded moved or turned half round (in one area its map camera too); the numbers here are the places after that.
  Item names come from the player's own `DT_TextPackItem`, pinned and checked like the pictures.
- **Which of them are there now** (`dq11_live.cpp`). The files hold copies for every part of the story. The running game removes
  those that do not belong to the present part, so once a second the module reads the lists of actors of the loaded levels
  and marks only the pickups found there. Where a level is not loaded yet, its pickups stay marked.
- **What the hero already has** is read from the game's own save flags (the game instance's flag manager), one for each chest, pot,
  gathering spot and sparkle. A sparkle that has come back is marked again.
- **The places** (in the same table) are the marks of the game's own map, read from its levels: 246 shops, inns, churches,
  goddess statues, banks, casinos, camps, horse bells, piers, landing points and wells. The game's own icons mark them. Each part of the
  story has its own levels of people, and a place is marked while one of the levels that hold it is loaded, so shops of another part
  stay off the map. Shopkeepers whose mark the game itself keeps switched off are left out.
- **The story goal** (`dq11_goal.inc`): the 416 hints' ids, where their words are in the player's own file, and the area each names; and
  137 ways between areas, from the levels' exits. Which hint stands is worked out by the game's own rule (its hint table and the script beside it): the hints of
  the step the story is at, of these the last one whose cutscenes have been seen, whose items are carried and whose place the hero is at; else the step before.
- **The quests** (in the same table): the 60 side quests' givers, from the levels. How far each quest is comes from the save flags
  (`/Quest/Progress_Q_010`: 2 open, 3 accepted, 9 achieved, 10 finished; `/Quest/IsValid_Q_010`: whether it can be had), their
  names from the player's own `DT_TextPackUI`.
- **The Quests page** (`dq11_quests.cpp`; `dq11_quests.inc`: numbers only) goes by the same flags, once a second while it is open. What the
  game says of a quest is read from the same file of the player's, where the table has the offset of each of its four texts; eight quests have none of
  their own for "ready to hand in" and keep the one before. The rewards' item numbers come from the game's item tables; they are
  shown from state 3 on, the rule the script of the game's journal has.
- **Other areas' maps** (`dq11_browse.cpp`; `dq11_browse.inc`: numbers and ids). Which places were visited, which Zoom points can be
  used and how far the story is are save flags too. The game has not loaded those areas, so what is marked there goes by the
  part of the story each level's name gives, and by what was collected.
- **What is done by touch** (`native/helper/dq11_guest_helper.S`, `dualscreen/guest/`, `dq11_helper.cpp`) go through a small helper inside the game, installed by the
  runtime's load plan. It replaces the first instruction of the field controller's tick, runs that instruction itself, and does nothing else until the companion asks.
  Asked, it makes the checks above with the game's own functions, on the game's own thread, and calls those its menus use an item, put on
  gear and open a screen with. An item is named with its bag, its place there and how many there are: if any of it has changed, nothing is used. A request the game did not take up within 1.5 seconds is given up, so nothing happens long after a tap. The load plan has the helper's own code, addresses in this
  build and the one instruction it replaces. `build_helper_plan.py` makes it and checks each address against the player's own copy of the program; `helper_test.py` runs it in an emulator.
- **The party** (`dq11_party.cpp`) is read once a second while its page is open (every five seconds otherwise), from the game instance's player object. The
  attributes are the totals the game keeps for its own menu, gear and seeds included. The eight tables of what each level takes are read from the player's own files; `dq11_party.inc` has numbers and ids only.
- **The items** (`dq11_items.cpp`) are read once a second while their page is open, from the game instance's item manager: a bag for each
  member, the common one, and those of equipment, key items and recipe books. What a piece of gear adds comes from the game's own
  item table in memory. The names, descriptions and pictures of the 2730 items are read from the player's own files; `dq11_items.inc` has
  numbers and ids only.
- **The recipes and the medals** (`dq11_recipes.cpp`) are read once a second while their page is open: the recipes known from the game
  instance's recipe book manager, the medals handed in from its medal manager, and what each recipe takes and each reward needs from the game's
  own tables in memory. The game keeps the rows of those tables packed until it needs one, so both forms are read. No recipe is in this package.
- **The bestiary** (`dq11_bestiary.cpp`) counts come from the save: per kind of monster at +0x390, per variant at +0x340. The names and the book's
  words are read from the game's English text file, the values from its monster and drop tables, each checked by its checksums as the pictures are;
  `dq11_bestiary.inc` only has ids, the places in those files, which items a monster may drop, and where it lives (739 of the book's 740 entries: one has no drops listed).
- **The monsters' pictures** (`dq11_sprite.cpp`) are those of the game's own 2D mode, as it has none ready of its 3D monsters. They are read from the player's own files, checked
  by their checksums, unpacked and made as large as they are shown. `dq11_sprites.inc` only has the places in the archive and which picture belongs to which monster (443 for the 739).
- **The fight** (`dq11_battle.cpp`) is read seven times a second while there is one, from the battle manager among the actors of the hero's own
  level: who takes part, the order of the turns, HP, statuses, how much of each element a monster takes, and what the fight brought. How many of a
  kind were beaten is the save's own count. The pep points are the game's own hidden ones, 0 to 100, kept from fight to fight; by its settings there is no chance below 50, 30% a turn
  from 50, 50% from 80, and at 100 it is certain. What each kind may drop (`dq11_battle.inc`: item and monster ids) comes from the game's monster tables.
- **The look of the game's menus** (`dq11_ui.inc`: numbers and ids). The window, the icons, the item pictures (BC7), the English
  font (drawn into an atlas by `dq11_font.cpp`) and the names of the parts are pinned and checked the same way. Nothing of them
  is in this package. The runtime enlarges letters by repeating their pixels, so the atlas has a set of letters for each size the
  pages use, and every text is shown at the one scale that is not enlarged (`Sized()`; `gen_manifest.py` does it to the pages' own
  words and writes `dq11_sizes.inc`, the module's texts and their sizes).
  If the font cannot be read, the runtime's built-in one is used, and it has only the letters of that one scale.
- **Frame rate.** The map area names a picture of its own (one dark pixel) so the page is not taken for an
  animated one, and the arrow changes at most 4 times a second, once the hero has moved 2 units on the map
  or turned 4°.

`dq11_maps.inc` holds numbers only: no pictures and no text from the game. They were read on a computer
from the game's files (the archives' entries, the `DT_UIMapInfo` table and each level's `BP_MiniMapCamera`
actors); `gen_tables.py` makes these tables from a copy of the game (see Build and test).

## Checked

On the device above, 21 December 2026, starting from the first area of the story (the area row `D01_3F_01`):

- The picture, the arrow where the game's own minimap puts the hero and the way he faces, following him
  as he walks, from a save loaded through the title screen.
- The frame rate, with a development build of this module: 30.0 fps (the game's cap) with the map and with
  the companion switched off. Inside one launch, 40 s each of the same walk with no arrow, an arrow that
  never turns and the full arrow: 64 and 62, 60 and 57, and 67 frames over 50 ms in 26.5 s, no difference
  beyond the game's own variation (21 to 40 such frames in 20 s from one launch to the next with the
  companion off).

On the same device, 25 December 2026, in the first village and the first area:

- The black map, the game-style list, icons and font, and the name of the part he is in.
- The pickups against the running game: only those of the present part of the story, chests, pots and sparkles turning
  grey within about a second of being taken. About 60 fps while playing.
- The places against the levels the game had loaded in the first village: its church and its item shop, and no others.
- Two open quests in the first city against the dots on the game's own minimap, one of them turning into the scroll once accepted, and the story goal: its hint and its sign on the way out to
  the castle, which moved on with the story.
- The Battle page opening and closing by itself, also in a fight after moving to another area, and with a guest beside the hero.
- The map with whole floors and corridors after the parchment is taken out.
- Using a healing item by touch, changing gear by touch, and opening the skill screen from the Party page (26 December 2026).
- The list of places, the Party page, the Items page's list, names and descriptions, the Quests page, and the Bestiary with 12 kinds in it.

## Not checked yet

- The Party page with more than the two companions of early act 1, and a second weapon or shield. One companion is always shown with the hair she has at first.
- On the Items page: recipe books, and what members other than the hero carry.
- Items by touch other than healing ones, and with more companions than there are early in act 1.
- The Recipes page on the device with recipes in it: none is learned at this point of act 1. The game's table was read from a copy of the running game's
  memory, with a made-up list of what is learned. The mini medals were not seen in the game yet either.
- The Bestiary with every monster beaten was only run on a computer. No monster was compared with the game's own book yet.
- On the Battle page: the pep points were read
  from the running game once, not yet followed up to pepping up, nor was anyone seen pepped up. More than one companion, bosses, monsters called in during a fight, and fleeing were not seen.
- Most quests: act 1 has few yet. The module was run on a computer with made-up progress, all 60 at each of their four stages.
- Changing gear by touch for a second weapon, for a shield beside a one-handed one, and with a full bag.
- The world map and its Zoom points, on the device. Quests ready to hand in (state 9) were not seen yet.
- The marks on a map the hero is not on are worked out, not seen: a few may belong to another step of the story.
- The story goal past the first city. A way the story has closed for a while may be suggested; only that city's front gate is known to be shut in act 1.
- The quests of the 2D mode are not marked.
- Pickups and places in other areas, on the device.
- Gathering spots that were emptied and have grown back may stay grey. Which books were read is not shown. Quest-only sparkles, plain pots without a table
  entry are not marked. The 2D mode is not covered.
- The insides of wells, on the device. A few pickups, and one weapon shop, may still be marked on the wrong floor.
- Other areas, towns, dungeons and the world map on the device. Their pictures, cameras and rows were read
  from the game's files on a computer; the world maps have no
  camera and show no arrow.
- Bars, magic doors and the glowing roots are not marked either.
- On horseback, on a boat or on any other mount. The hero's place is read from his place in the world, not from the one relative to
  what he sits on; on foot the two were the same in the running game.
- Other game versions (refused by the build check).

## Build and test

    cmake --build <dir> --target dsmod-dq11 && ctest --test-dir <dir> -R dsmod-dq11

`tools/dragon-quest-xi-s/` has the page generator, a plain Android build and a host test script without cmake.

The `dq11_*.inc` tables are rebuilt from your own copy of the game, an extracted RomFS of version 1.0.3 with base and update together:

    python3 tools/dragon-quest-xi-s/gen_tables.py --romfs <romfs> --zstd <zstd lib folder> --check

`--check` writes nothing and says which tables differ; without it they are written. It needs numpy and a C and C++ compiler. Its own
header says what each table comes from. Two things are kept from the present files: which picture and camera the first
version's map rows use, and a few choices made by hand, listed by id in the script (where some of the story's hints lead, the order of the exceptions in the game's hint script, and some 2D pictures).

The tests use made-up archives, pictures and game memory; no game files are needed.
