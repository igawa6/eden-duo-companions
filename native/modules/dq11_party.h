// DRAGON QUEST XI S: the party as the game's own menu shows it, from the running game (read-only). dq11_party.inc holds numbers and
// ids only: what each level takes is read at run time from the player's own game files.
//
// UE 4.18, offsets found live (December 2026):
//   GameInstance → GamePlayer +0x128: gold +0xC0 (what its GetGold returns), all eight companions +0xF0 {pointer, count}, the present
//   party in its order +0x100 {pointer, count}: a byte each, 0..7
//   A companion: name +0x40 (an FString of 4-byte characters, in the player's language), which of the eight +0x75, level +0x78, HP +0x7C,
//   MP +0x80, own values +0x84 (nine: kStrength..kMending, max HP, max MP), EXP +0xB0, skill points +0xB4, what seeds added +0x1A0
//   (nine as above), worn +0x5D8 {pointer, count}: {FName item, u8 slot, 7 unused}, joined +0x651, away +0x653;
//   the totals with gear, seeds and skills +0x5EC: the nine, then attack and defence. The game keeps those itself, for its menu and
//   its battles, and works them out again when it next needs them after a change (+0x5D1).
#pragma once

#include <array>
#include <map>
#include <optional>
#include <span>
#include <string>
#include <vector>

#include "dq11_items.h"

namespace dq11 {

#include "dq11_party.inc"

inline constexpr int kMembers = 8;
/// Hand, other hand (a shield, or a second weapon), head, body, two accessories: the game's slots 1 to 6.
inline constexpr int kSlots = 6;

struct Member {
    int who = 0; ///< 0..7
    std::string name;
    int level = 0, hp = 0, mp = 0, exp = 0, skill_points = 0;
    std::array<int, kValues> values{};
    std::array<int, kSlots> worn{}; ///< indexes into kItems, kNoItem or kUnknownItem
};
struct Party {
    std::vector<Member> members; ///< the present party in its order, then who else has joined
    int gold = 0;
};
/// The party, or nothing while there is none (title screen, loading) or it does not make sense. Someone who has not joined yet is
/// never in it. `names`: kept by the caller from one read to the next.
std::optional<Party> ReadParty(const MemRead& read, u64 main_base, std::map<std::uint32_t, std::string>& names);

/// A text of the game's (an FString of 4-byte characters, up to 39 of them) as UTF-8; "" if there is none.
std::string ReadGameText(const MemRead& read, u64 at);

/// The EXP each level from 1 on takes in all, from a decoded kLevelTables file; empty if it is not as expected.
std::vector<int> ParseLevels(std::span<const u8> file);
/// The EXP still missing for the next level; -1: there is none, or it is not known.
int ToNext(const Member& member, std::span<const int> levels);

} // namespace dq11
