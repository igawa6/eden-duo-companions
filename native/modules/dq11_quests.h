// DRAGON QUEST XI S: the side quests at length (dq11_quests.inc: numbers only): the game's own words for how far one is, what it
// pays and where it was given. The words are read at run time from the player's own game files; how far a quest is comes from the
// save flags (dq11_live.h, read-only).
#pragma once

#include <span>
#include <string>
#include <string_view>
#include <vector>

#include "dq11_browse.h"
#include "dq11_items.h"
#include "dq11_pickups.h"

namespace dq11 {

struct QuestInfo {
    u32 text_at[4];  ///< open, accepted, ready to hand in, finished
    ItemPin pays[2]; ///< {index into kItems, amount}, -1: none
    u32 words_at;    ///< the words for what it pays when that is no item, or 0
    int area;        ///< who gives it: index into kAreas
};
#include "dq11_quests.inc"
static_assert(std::size(kQuestInfo) == std::size(kQuests), "run gen_quests.py after gen_pickups.py");

enum QuestList { kUnderWay, kAvailable, kFinished, kQuestLists }; ///< the page's headings

/// The quests of each heading, into kQuests, in the game's order; under way: those ready to hand in first. `known`: whether the
/// player has been where a quest not yet accepted is given, so that no unseen place is given away.
std::vector<int> ListQuests(const std::vector<int>& states, QuestList list, const std::vector<bool>& known);

/// The text at `at` in the decoded kQuestText as UTF-8 on one line, without the game's colours and with `hero` for its hero; empty if
/// malformed.
std::string QuestText(std::span<const u8> text, u32 at, std::string_view hero);
/// What the game says about a quest that is as far as `state` (QuestState).
std::string QuestAbout(std::span<const u8> text, int quest, int state, std::string_view hero);
/// Whether the game's own journal shows what a quest pays: from when it is accepted.
bool QuestPaysShown(int state);
/// "Ready to hand in"
const char* QuestStateName(int state);

struct QuestGiver {
    int area = -1;   ///< index into kAreas
    int pickup = -1; ///< into kPickups
    int picture = -1;
};
/// Where to find the one who gave it on the maps of `area`: the first of `maps` (rows of kRows) that shows a mark which is there.
QuestGiver FindGiver(int quest, int area, const std::vector<Mark>& marks, const std::vector<int>& maps);

} // namespace dq11
