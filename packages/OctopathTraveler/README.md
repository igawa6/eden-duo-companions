# OCTOPATH TRAVELER companion

English companion for Switch update **1.0.5** (v327680), title `010057D006492000`,
build `67DACC049CEEE8585B1583336C565B4300000000000000000000000000000000`.
Requires runtime 25 (Eden Duo 1.4.0 or later).

**This companion changes your game.** Battle commands by touch are on from the start. Using items and changing gear by touch are off until you switch them on. All of them run the game's own code, so what they do is written to your save the next time the game saves. The companion also adds a small helper to the running game when it starts. Keep a backup of your save.

**Version 1.0.0** includes Journey, Party, Tales, Map, a treasure finder, an automatic battle screen, and healing with items and changing gear by touch. The pages open once you start or load a game.

**Journey** shows your location, money and play time, and has two views.

The **Party** view shows HP, SP, experience, JP and who waits at the tavern.
Tap a traveler to open them on the Party page.
At the bottom, choose the **background** of every page: **True black** (the default) or **Textured**, the game's own dark texture.
Your choice is kept between launches.

The **This area** view shows what there is on the map you are on:

- The current **objective** of the story, the **danger** level of the enemies, how many **chests** you have opened and, in towns,
  your **reputation**.
- A list of the chests, shops and people here. Tap one for its details. A chest that only a thief can open says so.
- For a shop, what it sells. Prices you cannot afford are red.
- For a person, what each traveler in your party can do with them, with the level it needs or the chance of success.

Chests you have not opened, and what chests and people hold, stay hidden until you tap **Show all chests and what people hold**.
That choice is kept too, and it also counts for the chests on the Map page.
Hidden items are only listed once somebody has told you about them.

With that choice on, the list of chests is also a **treasure finder**: every chest you have not opened has an arrow and a distance that
change as you walk. Up means up on the game's screen, and the way is a straight line, so a wall or a cliff may be in between.
It also says when a chest is higher up, lower down, inside a building, or locked with nobody here who can open it.
Tap a chest for a radar with you in the middle, and **All chests** to go back to the list.

**Party** lists everyone who has joined, with HP and SP. Tap a traveler, then choose a view:

- **Gear** shows what they wear and their attributes. The attributes leave the weapons out, as the game's status menu does.
- **Skills** shows the skills of both jobs with their SP cost, the JP needed for the next one and the equipped support skills.
  A job's divine skill stays hidden until its other skills are learned.
- **Items** shows the bag in five groups.

Tap a piece of gear, a skill or an item to read its description. Skills are changed in the game's menu.

**Change by touch** is a switch on the Gear view, off until you turn it on. Tap a place, then a piece from your bag: the attributes show what
would change before you tap **Put it on** or **Take it off**. A piece someone else wears shows their portrait and has to be taken off first.
It works for the travelers in the party; those at the tavern change their gear there. The rules below apply to it too.

**Use by touch** is a switch beside an item that restores HP or SP or revives. It is off until you turn it on. Then tap who should get
the item: the game uses it as from its own menu, and takes one out of the bag. When it would do nothing, the game refuses and you keep it.

Both are not possible during a battle, a story scene or while the game's menu is open.
They need a small helper that the companion adds to the running game, in a place the game does not use; nothing of your copy is changed.
Without it the page says that touch is not ready.

When an item was used, a notice at the top of the companion tells for a few seconds who got it, their HP or SP before and after, and how many are left.

**Tales** is the journal, in two views:

- **Main Story** shows each traveler's chapters and how far along they are. Tap a traveler, a chapter and a step to read what happened.
  At the top is what to do now, or the town where the next chapter begins and its recommended level, in red when your party is below it.
  For travelers you have not met, **Show where to meet travelers** tells you the town. It is off until you tap it.
- **Side Stories** lists the ones you have taken on, those under way first, with who asked and where. Finished ones also show how they
  ended and the reward.

Steps, chapters and side stories you have not come to yet are not shown. The page only shows things.

**Map** is the game's world map. Drag to move it and pinch to zoom, or tap **Where I am** and **Whole map**.

- A **yellow ring** is where you are, a **green ring** is where the story leads. A **gold mark** is a side story under way, and a
  **portrait** is a traveler whose next chapter begins there.
- Tap a place for its danger level, how many chests you have opened, its shops, the chapters that begin there with their recommended
  level, and your side stories there. Tap it again, tap an empty spot or tap **X** to close it.

Places you have not visited stay hidden, as on the game's own map, unless the story leads you there. The page only shows things.

**Battle** replaces the field tabs during encounters and returns to your previous tab afterward.

- The top row shows up to four enemies with HP, shields, break status and weaknesses. Tap **Next** or **Previous**
  for larger groups. The strip below shows this turn and the next.
- In the middle are the actions. Tap one to choose it, as if you had picked it in the game's own menu. Actions that happen
  at once, such as defending or fleeing, ask for a second tap.
- Under them, tap **−** or **+** to **Boost** less or more, and pick which **Weapon** to attack with. Longer lists have **Previous** and **Next**.
- To aim, tap the card of an enemy or a traveler. Tap it again, or tap **Confirm**, to go ahead. **Back** returns to the last menu.
- The bottom row shows each traveler's HP, SP, BP and status effects.

Enemy HP stays hidden until Analyze. Weaknesses appear as you discover them. Tap **Reveal HP & weaknesses**
to show everything or **Hide spoilers** to restore the default. Your choice is kept when you relaunch the game.

The companion reads memory and loads art, fonts and names from your copy of the game. It never edits save files. Only **Use by touch**, **Change by touch** and the battle commands act in the game, and only when you tap them.

## Checked on the device

AYN Thor, Peanuts Native 0.2.3, 26 December 2026, early in the first chapter with one traveler: Journey with its area view and the treasure finder,
Party, Tales, Map, the battle screen opening by itself, the background and spoiler choices after a relaunch, healing with items by touch,
changing gear by touch, and in battle: attacking, boosting, changing the weapon, aiming at an
enemy and fleeing by touch.

27 December 2026, with the helper in its final place and a second traveler who had just joined: half an hour of play with many battles, using skills
and items and defending by touch, an item outside battle, and changing the second traveler's gear by touch. In battle with both travelers: items used on each
of them, and **Back**.

## Not checked yet

- On the device: more than two travelers, a second job and its weapons, support skills, the tavern.
- Side stories, finished chapters, traveling peddlers, a lost reputation, and the path actions of the other travelers.
- Items that revive or that heal everyone.
- The chance of success of a path action and the percentages on **Tales**, compared with the game's own.
- The Linux module. Frame generation was off in every test of the touch actions.
- Other languages: names and texts are always the English ones. Other game versions are refused by the build check.

Most of these were run on a computer against the game's own files, with made-up progress.

## Build and test

    cmake --build <dir> --target dsmod-octopath-traveler && ctest --test-dir <dir> -R dsmod-octopath-traveler

[`tools/octopath-traveler/`](../../tools/octopath-traveler/README.md) has the page generator, the helper's builder and its test, a plain Android build and a
host test script without cmake. The tests use made-up archives and game memory; no game files are needed.

## Licence and credits

GPL-3.0-or-later, by [GeigeeTech](https://github.com/GeigeeTech). The package holds no art, text, audio or level data of the game.
OCTOPATH TRAVELER belongs to its owners.
