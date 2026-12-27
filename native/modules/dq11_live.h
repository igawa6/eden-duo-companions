// DRAGON QUEST XI S: which pickups are there right now, from the running game (read-only).
//
// The game's files hold a pickup's copies for every part of the story. Once a level is loaded, the game removes those that
// do not belong to the present part, so what is left in the level's list of actors is what the hero can really find.
// A sparkle's spot is an actor that stays, the sparkle on it another that goes away once picked up.
// Shopkeepers, inns and the like need no such look: each part of the story has its own levels of people, and only the
// present part's are loaded.
// What the hero already has is in the game's save flags, which also cover levels that are not loaded.
//
// UE 4.18, offsets found live (December 2026):
//   Pawn (dq11_world.h) → Outer +0x20 (its level) → Outer +0x20 (the world) → Levels +0x128 {pointer, count}
//   ULevel: Outer +0x20 (its package, named after the level), Actors +0xB0 {pointer, count}; a removed actor leaves a null
//   UObject: Class +0x10, Name +0x18, Outer +0x20; AActor: RootComponent +0x170 → RelativeLocation +0x198
//   GameInstance → BP_GameFlag +0x108 → groups +0x60 {pointer, count}; a group: its kind +0x34 (8: chests, pots, sparkles...),
//   its flags +0x38 {pointer, count}: 32 bytes each, {FName, the value as an FString of 4-byte characters, ...}.
//   "0": not yet; a chest, pot or gathering spot that was emptied "15"; a sparkle picked up -2147483648 until it is back
//   pots and barrels: the id of their contents +0x4B8 (FName; None on the ones that are only for show)
#pragma once

#include <map>
#include <optional>
#include <string>
#include <vector>

#include "dq11_pickups.h"
#include "dq11_world.h"

namespace dq11 {

struct LiveItem {
    int level; ///< index into kLevels
    Kind kind;
    float x, y, z;
    bool spot = false; ///< the place of a sparkle, whether or not it is there
};
struct LiveItems {
    std::string world;        ///< "PL_M01"
    std::vector<bool> loaded; ///< per kLevels
    std::vector<LiveItem> items;
};
/// Everything that can be picked up in the levels now loaded, or nothing while there is no hero or the lists do not make sense.
/// `names`: kept by the caller from one read to the next.
std::optional<LiveItems> ReadItems(const MemRead& read, u64 main_base, std::map<std::uint32_t, std::string>& names);

/// The kind of an actor by its class name; nothing for the rest.
std::optional<Kind> KindOfClass(const std::string& name);

/// For each of kPickups, whether to mark it: false once its level is loaded without it, or when the present world never loads its level.
/// A pickup that cannot be told (its level is not loaded yet) stays true; a sparkle counts as there while its spot is.
/// A place is there while one of its levels is loaded.
std::vector<bool> Present(const LiveItems& live);

/// One of the game's save flags: its name (an FName) and its value as text of 4-byte characters.
struct SaveFlag {
    std::uint32_t name, number;
    u64 text;
    std::int32_t length, room, next, slot;
};
static_assert(sizeof(SaveFlag) == 32);
struct FlagList {
    u64 data; ///< where the list is in the game
    std::vector<SaveFlag> flags;
};
/// All flags of a kind, or nothing if they cannot be read.
std::optional<FlagList> ReadFlags(const MemRead& read, u64 main_base, int kind);
/// A flag's name; "" for one that is not plain ASCII.
std::string FlagName(const MemRead& read, u64 main_base, std::map<std::uint32_t, std::string>& names, const SaveFlag& flag);

/// Where each pickup's flag is in the game's list, worked out once (it looks up some 1300 names).
struct FlagIndex {
    u64 data = 0;
    int count = 0;
    std::vector<int> at; ///< per kPickups: the flag's place in the list, -1: none
};
/// For each of kPickups, whether its flag says the hero has it; nothing if the flags cannot be read.
std::optional<std::vector<bool>> Flagged(const MemRead& read, u64 main_base, std::map<std::uint32_t, std::string>& names, FlagIndex& index);

/// Where each quest's flags are in the game's list (kind 6), worked out once.
struct QuestIndex {
    u64 data = 0;
    int count = 0;
    std::vector<int> progress, valid; ///< per kQuests, -1: none
};
/// For each of kQuests how far it is (QuestState); kQuestUnknown for one that is not to be had yet, or no longer. Nothing if the
/// flags cannot be read. "/Quest/Progress_Q_010": the state as a number, 1 while the quest is only planned; "/Quest/IsValid_Q_010":
/// 't' from when it can be had.
std::optional<std::vector<int>> ReadQuests(const MemRead& read, u64 main_base, std::map<std::uint32_t, std::string>& names, QuestIndex& index);

/// How to mark each of kPickups.
enum class Mark : u8 { kNone, kHere, kTaken };
std::vector<Mark> Marks(const LiveItems& live, const std::vector<bool>& flagged);
/// Who gives a quest is marked only once it can be had, and as taken when it is finished. `states`: per kQuests, or empty: none known.
void MarkQuests(std::vector<Mark>& marks, const std::vector<int>& states);

} // namespace dq11
