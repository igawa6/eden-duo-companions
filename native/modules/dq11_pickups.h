// DRAGON QUEST XI S: what can be picked up on each area picture, pinned from the game's levels and item tables
// (dq11_pickups.inc: numbers only). The items' names are read at run time from the player's own game files.
#pragma once

#include <cstdint>
#include <span>
#include <string>
#include <vector>

#include "dq11_pak.h"

namespace dq11 {

enum Kind : u8 { kChest, kSparkle, kGather, kPot, kBook, kService, kTravel, kQuest, kKinds };

struct ItemPin {
    int item; ///< index into kItemNameAt, -1: none
    int count;
};
struct PickupPin {
    u8 kind;
    int x, y, z; ///< world units
    int gold;
    ItemPin items[3]; ///< a gathering spot has up to three
    bool monster;     ///< a chest that is a monster in disguise
    int place = -1;   ///< kService and kTravel: index into kPlaces; kQuest (who gives it): into kQuests
    int level[5] = {-1, -1, -1, -1, -1}; ///< the levels that hold it or its copies for other parts of the story, into kLevels
    const char* flag = nullptr; ///< pickups: the game's save flag for having it; copies for other parts of the story share one
    bool goes = false; ///< a bed the story takes away from its level
};
/// What the game's own map marks: the name and its icon in kUi (dq11_ui.h).
struct PlaceInfo {
    const char *name, *picture;
};
inline constexpr PlaceInfo kPlaces[] = {
    {"Weapon shop", "weapon"}, {"Armour shop", "armour"}, {"Item shop", "items"}, {"Inn", "inn"}, {"A bed to rest in", "inn"},
    {"Church", "church"}, {"Goddess statue", "church"}, {"Bank", "bank"}, {"Casino tokens", "tokens"}, {"Casino prizes", "chest"},
    {"Mini medals", "medal"}, {"Camp", "camp"}, {"Horse bell", "bell"}, {"Landing point", "landing"}, {"Landing point", "whale"},
    {"Pier", "pier"}, {"Gondola", "gondola"}, {"Well", "well"}};
struct QuestPin {
    const char* id; ///< "Q_010"
    u32 name_at;
};
/// How far a side quest is, as the game counts it; what lies between is on the way.
enum QuestState : int { kQuestUnknown = 0, kQuestOpen = 2, kQuestAccepted = 3, kQuestAchieved = 9, kQuestDone = 10 };
/// A level of the game that holds pickups or places, and the worlds that load it.
struct LevelPin {
    const char* name;
    const char* worlds[3];
    bool read; ///< its actors say what is there; for shopkeepers it is enough that the level is loaded
};
struct PagePin {
    u32 picture;
    u32 first; ///< into kPagePickups
    u32 count;
};
#include "dq11_pickups.inc"

inline constexpr int kMaxPins = 96; ///< the manifest's marker slots

struct Pin {
    int pickup; ///< index into kPickups
    double x, y; ///< in the map widget's area (0..1000, y up)
};
/// The pickups on a picture as seen by one of its cameras, in table order; none for camera -1.
std::vector<Pin> PagePins(int picture, int camera);

void AddUtf8(std::string& s, u32 character);
/// The name at `at` in a decoded text table (an FString), as UTF-8 with its first letter a capital; empty if malformed.
std::string ItemName(std::span<const u8> text, u32 at);

struct CardRow {
    std::string name;    ///< "Iron ore", "80 gold"
    std::string amount;  ///< "x3", empty for one
    const char* picture; ///< name in kUi (dq11_ui.h)
};
inline constexpr int kCardRows = 3;
struct Card {
    std::string title;         ///< what it is: "Treasure chest"
    std::vector<CardRow> rows; ///< what is in it: 1 to kCardRows
};
/// The icon a pickup or place is marked with: a name in kUi. `state` (QuestState): of a kQuest's quest. The game's sign for someone
/// to talk to while it is open or achieved, its scroll in between.
const char* PinPicture(const PickupPin& p, int state = kQuestUnknown);
/// `text`: the decoded item text, or empty while it is not read (the amounts show without names).
Card CardFor(const PickupPin& p, std::span<const u8> text, bool taken = false);
/// A quest giver's card. `text`: the decoded kQuestText, or empty.
Card QuestCard(const PickupPin& p, std::span<const u8> text, int state);

} // namespace dq11
