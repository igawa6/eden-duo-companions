// SPDX-FileCopyrightText: Copyright 2026 Eden DSMod fork
// SPDX-License-Identifier: GPL-3.0-or-later

#include "xc3_chars.h"

#include <cassert>
#include <cstdint>
#include <vector>

namespace {
using namespace xc3::layout;

constexpr std::uint64_t Vtable = 0x80406000ull + CharacterStatsVtable;

void Put16(std::vector<std::uint8_t>& b, std::size_t o, std::uint16_t v) {
    b[o] = std::uint8_t(v);
    b[o + 1] = std::uint8_t(v >> 8);
}

void Put32(std::vector<std::uint8_t>& b, std::size_t o, std::uint32_t v) {
    Put16(b, o, std::uint16_t(v));
    Put16(b, o + 2, std::uint16_t(v >> 16));
}

/// Noah's record as the game holds it at level 16: class 2, rank 5, 833 CP.
std::vector<std::uint8_t> Noah() {
    std::vector<std::uint8_t> b(CharacterStride);
    Put32(b, CharacterSelected, 2);
    Put32(b, CharacterStats, std::uint32_t(Vtable));
    Put32(b, CharacterStats + 4, std::uint32_t(Vtable >> 32));
    Put32(b, CharacterStats + 8, 16);
    const std::size_t cls = CharacterClasses + ClassRecordSize;
    Put32(b, cls + ClassCp, 833);
    b[cls + ClassLevel] = 5;
    const std::uint16_t arts[ArtCount]{0x28, 0x09, 0xFFFF, 0xFFFF, 0x1E, 0x21, 0x23};
    for (std::uint32_t i = 0; i < ArtCount; ++i) {
        Put16(b, cls + ClassArts + i * ArtSize, arts[i]);
        Put16(b, cls + ClassArts + i * ArtSize + 2, 2); // not an id
    }
    const std::uint16_t skills[SkillCount]{5, 8, 7, 6, 1, 0xFFFF, 0xFFFF, 0xFFFF};
    for (std::uint32_t i = 0; i < SkillCount; ++i) {
        Put16(b, cls + ClassSkills + i * SkillSize, skills[i]);
        Put16(b, cls + ClassSkills + i * SkillSize + 2, 2);
        Put16(b, cls + ClassSkills + i * SkillSize + 4, 1);
    }
    Put16(b, cls + ClassAccessories, 0x118);
    Put16(b, cls + ClassAccessories + 2, 11);
    Put16(b, cls + ClassAccessories + 4, 5);
    // One gem slot open, holding kind 7; the other bytes are as the game leaves them.
    for (std::uint32_t i = 0; i < 8; ++i)
        b[cls + ClassGems + i] = 0xFF;
    b[cls + ClassGems] = 7;
    b[cls + ClassGemSlots + 1] = 1;
    Put32(b, CharacterStats + StatsExperience, 15413);
    Put32(b, CharacterStats + StatsHp, 2181);
    const std::uint16_t stats[StatsListCount]{117, 15, 68, 37, 44, 30, 5, 27};
    for (std::uint32_t i = 0; i < StatsListCount; ++i)
        Put16(b, CharacterStats + StatsList + i * 2, stats[i]);
    // Class 4 is on its way to being unlocked, class 5 unlocked at rank 1 (its points stay).
    Put16(b, CharacterClasses + 3 * ClassRecordSize + ClassUnlockPoints, 2985);
    Put16(b, CharacterClasses + 4 * ClassRecordSize + ClassUnlockPoints, 1575);
    b[CharacterClasses + 4 * ClassRecordSize + ClassLevel] = 1;
    return b;
}

void ReadsTheCurrentClass() {
    const auto kit = xc3::ReadKit(Noah(), Vtable);
    assert(kit);
    assert(kit->klass == 2 && kit->rank == 5 && kit->cp == 833);
    assert(kit->arts[0] == 0x28 && kit->arts[1] == 0x09 && kit->arts[2] == 0 &&
           kit->arts[4] == 0x1E && kit->arts[6] == 0x23);
    assert(kit->skills[0] == 5 && kit->skills[4] == 1 && kit->skills[5] == 0);
    assert(kit->accessories[0].id == 0x118 && kit->accessories[0].type == 5 &&
           kit->accessories[0].index == 11);
    assert(kit->accessories[1].id == 0);
    assert(kit->art_locked[2] && kit->art_locked[3] && !kit->art_locked[4]);
    assert(kit->art_levels[1] == 2 && kit->art_levels[2] == 0);
    assert(kit->skill_locked[5] && !kit->skill_locked[4] && kit->skill_levels[4] == 2);
    assert(kit->gem_slots == 1 && kit->gems[0] == 7 && kit->gems[1] == GemEmpty);
    assert(kit->level == 16 && kit->experience == 15413 && kit->hp == 2181);
    assert(kit->stats[0] == 117 && kit->stats[7] == 27);
}

void ListsClasses() {
    const auto classes = xc3::ReadClasses(Noah(), 27);
    assert(classes.size() == 3);
    assert(classes[0].klass == 2 && classes[0].rank == 5 && classes[0].cp == 833);
    assert(classes[1].klass == 4 && classes[1].rank == 0 && classes[1].points_left == 2985);
    assert(classes[2].klass == 5 && classes[2].rank == 1 && classes[2].points_left == 0);
    assert(xc3::ReadClasses(Noah(), 3).size() == 1);
}

void ReadsAnOuroborosForm() {
    std::vector<std::uint8_t> b(OuroborosStride);
    Put16(b, 0, 1);
    const std::uint16_t arts[OuroborosArtCount]{480, 474, 475, 479, 481};
    for (std::uint32_t i = 0; i < OuroborosArtCount; ++i) {
        Put16(b, OuroborosArts + i * 4, arts[i]);
        Put16(b, OuroborosArts + i * 4 + 2, 1);
    }
    for (std::uint32_t i = 0; i < OuroborosSkillCount; ++i)
        Put16(b, OuroborosSkills + i * 6, 0xFFFF);
    Put16(b, OuroborosSkills, 153);
    Put16(b, OuroborosSkills + 2, 1);
    Put16(b, OuroborosSkills + 6, 113);
    Put16(b, OuroborosSkills + 8, 2);
    Put32(b, OuroborosSp, 31);
    Put32(b, OuroborosTree, 0x10F);
    const auto form = xc3::ReadOuroboros(b, 1);
    assert(form);
    assert(form->arts[0].id == 480 && form->arts[4].id == 481 && form->arts[2].level == 1);
    assert(form->skill_count == 2 && form->skills[1].id == 113 && form->skills[1].level == 2);
    assert(form->sp == 31 && form->tree == 0x10F);
    assert(!xc3::ReadOuroboros(b, 2));
    b.resize(OuroborosStride - 1);
    assert(!xc3::ReadOuroboros(b, 1));
}

void RejectsOtherData() {
    auto b = Noah();
    assert(!xc3::ReadKit(b, Vtable + 8));
    b.resize(CharacterStride - 1);
    assert(!xc3::ReadKit(b, Vtable));
    b = Noah();
    Put32(b, CharacterSelected, 0);
    assert(!xc3::ReadKit(b, Vtable));
    b = Noah();
    Put32(b, CharacterSelected, CharacterClassCount + 1);
    assert(!xc3::ReadKit(b, Vtable));
    b = Noah();
    Put32(b, CharacterStats + 8, 0);
    assert(!xc3::ReadKit(b, Vtable));
}
void ReadsTheClassWhileTheStoryHoldsAnother() {
    auto b = Noah();
    b[CharacterSelected + 1] = 1; // the class to give back
    const auto kit = xc3::ReadKit(b, Vtable);
    assert(kit && kit->klass == 2);
}

using xc3::Grow;

/// Three classes as the game's table has them: 1 and 3 Kevesi, 2 Agnian. Each teaches three
/// arts and two skills at rank 1, hands on a master art at ranks 1 and 10 and a master skill at
/// ranks 5 and 15 -- the later of each pair standing first in the class's own list, as the
/// Tactician's do -- and raises its arts and skills at ranks 5, 10, 15 and 20.
const xc3::ClassGrowth* Growth(std::uint32_t klass) {
    static const auto make = [](std::uint8_t nation, std::uint16_t base) {
        xc3::ClassGrowth g{nation, {}};
        for (std::uint16_t i = 0; i < 3; ++i)
            g.steps.push_back({1, Grow::Art, std::uint16_t(base + i)});
        for (std::uint8_t rank : {5, 10, 15, 20}) {
            g.steps.push_back({rank, Grow::ArtLevel, 0});
            g.steps.push_back({rank, Grow::SkillLevel, 0});
        }
        g.steps.push_back({1, Grow::MasterArt, std::uint16_t(base + 2)});
        g.steps.push_back({10, Grow::MasterArt, base});
        g.steps.push_back({20, Grow::MasterArt, 0}); // the talent art, which no slot here takes
        for (std::uint16_t i = 0; i < 2; ++i)
            g.steps.push_back({1, Grow::Skill, std::uint16_t(base + 100 + i)});
        g.steps.push_back({5, Grow::MasterSkill, std::uint16_t(base + 101)});
        g.steps.push_back({15, Grow::MasterSkill, std::uint16_t(base + 100)});
        return g;
    };
    static const xc3::ClassGrowth table[]{make(1, 10), make(2, 20), make(1, 30)};
    return klass >= 1 && klass <= 3 ? &table[klass - 1] : nullptr;
}

void LevelsFollowTheRank() {
    const xc3::ClassGrowth& g = *Growth(1);
    assert(xc3::GrowthLevel(g, 1, Grow::ArtLevel) == 1);
    assert(xc3::GrowthLevel(g, 9, Grow::ArtLevel) == 2);
    assert(xc3::GrowthLevel(g, 10, Grow::SkillLevel) == 3);
    assert(xc3::GrowthLevel(g, 20, Grow::ArtLevel) == 5);
}

void ListsWhatASlotCanTake() {
    using C = xc3::Choice;
    const auto own = xc3::ClassArtChoices(*Growth(2), 2, 9);
    assert((own == std::vector<C>{{20, 2, 2}, {21, 2, 2}, {22, 2, 2}}));
    // Class 2 (Agnian) at rank 9, class 1 (Kevesi) at rank 10, class 3 (Kevesi) at rank 4,
    // class 4 not in the table.
    const std::vector<xc3::ClassEntry> classes{{1, 10, 0, 0}, {2, 9, 0, 0}, {3, 4, 0, 0}, {4, 3, 0, 0}};
    // As class 2: the Kevesi classes' master arts, each from its rank; none of its own. The
    // list runs backwards: the last class first, a class's arts in the reverse of its own list
    // (not of the ranks that give them), the character's first class last.
    assert((xc3::MasterArtChoices(classes, 2, 1, Growth) == std::vector<C>{{32, 1, 3}, {12, 3, 1}, {10, 3, 1}}));
    assert((xc3::MasterArtChoices(classes, 2, 3, Growth) == std::vector<C>{{12, 3, 1}, {10, 3, 1}, {32, 1, 3}}));
    // As class 1: only the Agnian class's, and class 3 is of the same nation.
    assert((xc3::MasterArtChoices(classes, 1, 1, Growth) == std::vector<C>{{22, 2, 2}}));
    // Master skills come from every other class that has reached their rank, and run forwards:
    // the first class's, then the others' in class order.
    assert((xc3::MasterSkillChoices(classes, 3, 2, Growth) == std::vector<C>{{121, 2, 2}, {111, 3, 1}}));
    assert((xc3::MasterSkillChoices(classes, 3, 1, Growth) == std::vector<C>{{111, 3, 1}, {121, 2, 2}}));
    assert((xc3::MasterSkillChoices(classes, 1, 1, Growth) == std::vector<C>{{121, 2, 2}}));
    // A class's own are in the order of its skill list.
    const std::vector<xc3::ClassEntry> high{{1, 20, 0, 0}, {2, 1, 0, 0}};
    assert((xc3::MasterSkillChoices(high, 2, 1, Growth) == std::vector<C>{{110, 5, 1}, {111, 5, 1}}));
    // A class still being unlocked gives nothing.
    const std::vector<xc3::ClassEntry> locked{{1, 0, 0, 500}, {2, 3, 0, 0}};
    assert(xc3::MasterArtChoices(locked, 2, 1, Growth).empty());
    assert(xc3::MasterArtChoices(classes, 4, 1, Growth).empty());
}

void OpensTreeNodesNextToAcquiredOnes() {
    // 1 - 2 - 3, and 4 off 2.
    const std::vector<xc3::TreeNode> nodes{
        {2, 100, 15, {2}}, {2, 101, 20, {1, 3, 4}}, {1, 400, 45, {2}}, {3, 400, 150, {2}}};
    assert(xc3::TreeNodeOpen(nodes, 0b0001, 2));
    assert(!xc3::TreeNodeOpen(nodes, 0b0001, 3) && !xc3::TreeNodeOpen(nodes, 0b0001, 1));
    assert(xc3::TreeNodeOpen(nodes, 0b0011, 3) && xc3::TreeNodeOpen(nodes, 0b0011, 4));
    assert(!xc3::TreeNodeOpen(nodes, 0, 1));
    assert(!xc3::TreeNodeOpen(nodes, 0b0011, 0) && !xc3::TreeNodeOpen(nodes, 0b0011, 5));
    // A line written on one node only joins both: 2 names 3, 3 names nothing.
    const std::vector<xc3::TreeNode> one_sided{{2, 100, 15, {2}}, {2, 101, 20, {1, 3}}, {1, 400, 45, {}}};
    assert(xc3::TreeNodeOpen(one_sided, 0b011, 3) && !xc3::TreeNodeOpen(one_sided, 0b001, 3));
    assert(xc3::TreeNodeOpen(one_sided, 0b100, 2) && !xc3::TreeNodeOpen(one_sided, 0b100, 1));
}
} // namespace

int main() {
    ReadsTheCurrentClass();
    RejectsOtherData();
    ListsClasses();
    ReadsAnOuroborosForm();
    ReadsTheClassWhileTheStoryHoldsAnother();
    LevelsFollowTheRank();
    ListsWhatASlotCanTake();
    OpensTreeNodesNextToAcquiredOnes();
    return 0;
}
