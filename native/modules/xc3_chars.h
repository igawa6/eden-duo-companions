// SPDX-FileCopyrightText: Copyright 2026 Eden DSMod fork
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <optional>
#include <span>
#include <vector>

#include "xc3_layout.h"

namespace xc3 {

/// What a character has equipped on their current class. An id of 0 is an empty slot.
struct Kit {
    std::uint32_t klass = 0; ///< class id, 1 .. CharacterClassCount
    std::uint32_t rank = 0;
    std::uint32_t cp = 0;
    std::array<std::uint16_t, layout::ArtCount> arts{};
    std::array<std::uint16_t, layout::SkillCount> skills{};
    struct Accessory {
        std::uint16_t id = 0, type = 0;
        std::uint16_t index = 0; ///< its place in the accessory inventory
    };
    std::array<Accessory, layout::AccessoryCount> accessories{};
    /// Slots the character's level has not unlocked yet (their id reads as 0).
    std::array<bool, layout::ArtCount> art_locked{};
    std::array<bool, layout::SkillCount> skill_locked{};
    std::array<std::uint8_t, layout::ArtCount> art_levels{};
    std::array<std::uint8_t, layout::SkillCount> skill_levels{};
    /// The gem kind in each slot (0 .. GemKinds - 1), GemEmpty for none, and how many slots are
    /// unlocked.
    std::array<std::uint8_t, layout::GemCount> gems{layout::GemEmpty, layout::GemEmpty, layout::GemEmpty};
    std::uint32_t gem_slots = 0;
    std::uint32_t level = 0, experience = 0; ///< the character's; experience is the total
    std::uint32_t hp = 0;
    /// Attack, healing power, dexterity, agility, physical and ether defence %, critical and
    /// block rate %.
    std::array<std::uint16_t, layout::StatsListCount> stats{};
};

/// One of a character's classes: unlocked at rank 1 and up, else `points_left` to go.
struct ClassEntry {
    std::uint32_t klass = 0, rank = 0, cp = 0, points_left = 0;
};

/// An Ouroboros form's record.
struct Ouroboros {
    struct Entry {
        std::uint16_t id = 0, level = 0;
    };
    std::array<Entry, layout::OuroborosArtCount> arts{};
    std::array<Entry, layout::OuroborosSkillCount> skills{};
    std::uint32_t skill_count = 0, sp = 0;
    std::uint64_t tree = 0; ///< acquired Soul Tree nodes
};

/// Reads one character record of the game-data block (CharacterStride bytes). Empty unless the
/// record carries `stats_vtable` (main + CharacterStatsVtable) and a valid level and class.
std::optional<Kit> ReadKit(std::span<const std::uint8_t> record, std::uint64_t stats_vtable);

/// The classes of a character record that are unlocked or being unlocked, in class order.
/// `count` limits the class ids looked at (the playable classes come first).
std::vector<ClassEntry> ReadClasses(std::span<const std::uint8_t> record, std::uint32_t count);

/// Reads one Ouroboros record (OuroborosStride bytes) whose id is `id`; empty for other data.
std::optional<Ouroboros> ReadOuroboros(std::span<const std::uint8_t> record, std::uint32_t id);

/// What a class gives as it ranks up, by the kinds its growth table (btl.bdat) uses.
enum class Grow : std::uint8_t {
    Skill = 2,       ///< a class skill
    MasterSkill = 4, ///< a skill the other classes can take
    Art = 7,         ///< a class art
    MasterArt = 9,   ///< an art the other nation's classes can take
    ArtLevel = 17,   ///< the class's arts gain a level
    SkillLevel = 18, ///< the class's skills gain a level
};

struct GrowthStep {
    std::uint8_t rank = 0; ///< the class rank that gives it
    Grow kind{};
    std::uint16_t id = 0;  ///< the art or skill; 0 for a level
};

/// A class's growth for one character (a class art differs by who uses it).
struct ClassGrowth {
    std::uint8_t nation = 0; ///< 1 Kevesi, 2 Agnian
    std::vector<GrowthStep> steps;
};

/// The level a class's arts (Grow::ArtLevel) or skills (Grow::SkillLevel) have at a rank.
std::uint32_t GrowthLevel(const ClassGrowth& growth, std::uint32_t rank, Grow level);

/// Something a slot can be given: the art or skill, its level, the class it comes from.
struct Choice {
    std::uint16_t id = 0;
    std::uint8_t level = 0, klass = 0;
    bool operator==(const Choice&) const = default;
};

/// A class's growth by its id; null for a class without one.
using GrowthOf = std::function<const ClassGrowth*(std::uint32_t klass)>;

/// What the arts menu lists for a class art slot: the arts the class has taught by its rank.
std::vector<Choice> ClassArtChoices(const ClassGrowth& growth, std::uint32_t klass, std::uint32_t rank);

/// What the arts menu lists for a master art slot, in its order: the master arts of the
/// character's other classes that are of the other nation than `current`, each from the rank
/// that gives it. The menu's order runs back from the newest: the last class's arts first, each
/// class's in the reverse of its own art list, and the arts of `first` -- the class the
/// character started in, a party member's own id -- last.
std::vector<Choice> MasterArtChoices(std::span<const ClassEntry> classes, std::uint32_t current,
                                     std::uint32_t first, const GrowthOf& growth);

/// What the skills menu lists for a master skill slot, in its order: the master skills of the
/// character's other classes, each from the rank that gives it. This list runs forward:
/// `first`'s skills, then the other classes' in class order.
std::vector<Choice> MasterSkillChoices(std::span<const ClassEntry> classes, std::uint32_t current,
                                       std::uint32_t first, const GrowthOf& growth);

/// A Soul Tree node (a row of the form's tree table, from 1).
struct TreeNode {
    std::uint8_t kind = 0;  ///< 1 a new art, 2 a new skill, 3 an art upgrade, 4 a skill upgrade
    std::uint16_t id = 0;   ///< the art or skill
    std::uint16_t cost = 0; ///< in SP
    std::array<std::uint8_t, 5> links{}; ///< the nodes it joins, 0 = none
};

/// Whether the Soul Tree menu lets a node be acquired: it is not acquired yet and a line joins
/// it to one that is, whichever of the two nodes the table writes the line on. `acquired` has
/// bit node - 1 set for an acquired node.
bool TreeNodeOpen(std::span<const TreeNode> nodes, std::uint64_t acquired, std::uint32_t node);

} // namespace xc3
