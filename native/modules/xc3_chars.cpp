// SPDX-FileCopyrightText: Copyright 2026 Eden DSMod fork
// SPDX-License-Identifier: GPL-3.0-or-later

#include "xc3_chars.h"

#include <algorithm>

namespace xc3 {
namespace {
using namespace layout;

std::uint16_t U16(std::span<const std::uint8_t> b, std::size_t o) {
    return std::uint16_t(b[o] | b[o + 1] << 8);
}

std::uint32_t U32(std::span<const std::uint8_t> b, std::size_t o) {
    return std::uint32_t(U16(b, o)) | std::uint32_t(U16(b, o + 2)) << 16;
}

std::uint64_t U64(std::span<const std::uint8_t> b, std::size_t o) {
    return std::uint64_t(U32(b, o)) | std::uint64_t(U32(b, o + 4)) << 32;
}

std::uint16_t Slot(std::uint16_t id) {
    return id == 0xFFFF ? 0 : id;
}
} // namespace

std::optional<Kit> ReadKit(std::span<const std::uint8_t> record, std::uint64_t stats_vtable) {
    if (record.size() < CharacterStride || U64(record, CharacterStats) != stats_vtable)
        return std::nullopt;
    const std::uint32_t level = U32(record, CharacterStats + 8);
    // The class is a byte; the one after it holds the class to give back while the story has
    // swapped the character's.
    const std::uint32_t sel = record[CharacterSelected];
    if (level < 1 || level > 99 || sel < 1 || sel > CharacterClassCount)
        return std::nullopt;
    const std::size_t cls = CharacterClasses + std::size_t(sel - 1) * ClassRecordSize;
    Kit kit;
    kit.klass = sel;
    kit.rank = record[cls + ClassLevel];
    kit.cp = U32(record, cls + ClassCp);
    kit.level = level;
    kit.experience = U32(record, CharacterStats + StatsExperience);
    kit.hp = U32(record, CharacterStats + StatsHp);
    for (std::uint32_t i = 0; i < StatsListCount; ++i)
        kit.stats[i] = U16(record, CharacterStats + StatsList + i * 2);
    for (std::uint32_t i = 0; i < ArtCount; ++i) {
        const std::uint16_t id = U16(record, cls + ClassArts + i * ArtSize);
        kit.arts[i] = Slot(id);
        kit.art_locked[i] = id == 0xFFFF;
        kit.art_levels[i] = kit.arts[i] ? record[cls + ClassArts + i * ArtSize + 2] : 0;
    }
    for (std::uint32_t i = 0; i < SkillCount; ++i) {
        const std::uint16_t id = U16(record, cls + ClassSkills + i * SkillSize);
        kit.skills[i] = Slot(id);
        kit.skill_locked[i] = id == 0xFFFF;
        kit.skill_levels[i] = kit.skills[i] ? record[cls + ClassSkills + i * SkillSize + 2] : 0;
    }
    kit.gem_slots = std::min<std::uint32_t>(
        GemCount, std::uint32_t(record[cls + ClassGemSlots]) + record[cls + ClassGemSlots + 1]);
    for (std::uint32_t i = 0; i < kit.gem_slots; ++i)
        if (const std::uint8_t kind = record[cls + ClassGems + i]; kind < GemKinds)
            kit.gems[i] = kind;
    for (std::uint32_t i = 0; i < AccessoryCount; ++i) {
        const std::size_t a = cls + ClassAccessories + i * AccessorySize;
        const std::uint16_t id = Slot(U16(record, a)), type = U16(record, a + 4);
        if (id != 0 && type != 0)
            kit.accessories[i] = {id, type, U16(record, a + 2)};
    }
    return kit;
}

std::vector<ClassEntry> ReadClasses(std::span<const std::uint8_t> record, std::uint32_t count) {
    std::vector<ClassEntry> out;
    if (record.size() < CharacterStride)
        return out;
    for (std::uint32_t k = 0; k < std::min(count, CharacterClassCount); ++k) {
        const std::size_t cls = CharacterClasses + std::size_t(k) * ClassRecordSize;
        const std::uint32_t rank = record[cls + ClassLevel], points = U16(record, cls + ClassUnlockPoints);
        if (rank || points)
            out.push_back({k + 1, rank, U32(record, cls + ClassCp), rank ? 0 : points});
    }
    return out;
}

std::optional<Ouroboros> ReadOuroboros(std::span<const std::uint8_t> record, std::uint32_t id) {
    if (record.size() < OuroborosStride || id == 0 || U16(record, 0) != id)
        return std::nullopt;
    Ouroboros o;
    for (std::uint32_t i = 0; i < OuroborosArtCount; ++i) {
        const std::size_t at = OuroborosArts + i * 4;
        o.arts[i] = {Slot(U16(record, at)), U16(record, at + 2)};
    }
    for (std::uint32_t i = 0; i < OuroborosSkillCount; ++i) {
        const std::size_t at = OuroborosSkills + i * 6;
        const std::uint16_t skill = Slot(U16(record, at));
        if (skill)
            o.skills[o.skill_count++] = {skill, U16(record, at + 2)};
    }
    o.sp = U32(record, OuroborosSp);
    o.tree = U64(record, OuroborosTree);
    return o;
}

std::uint32_t GrowthLevel(const ClassGrowth& growth, std::uint32_t rank, Grow level) {
    std::uint32_t n = 1;
    for (const GrowthStep& s : growth.steps)
        n += s.kind == level && s.rank <= rank;
    return n;
}

namespace {
/// What the listed classes hand on, oldest first: `first`'s (the character's own class), then
/// the others' in class order; of each class the arts or skills of its own list (`own`) that a
/// `master` step has given by the class's rank, in that list's order. `current` and the classes
/// `skip` rules out give nothing; an art or skill two classes give is listed once.
std::vector<Choice> FromOthers(std::span<const ClassEntry> classes, std::uint32_t current,
                               std::uint32_t first, const GrowthOf& growth, Grow own, Grow master,
                               Grow level, const std::function<bool(const ClassGrowth&)>& skip) {
    std::vector<Choice> out;
    const auto add = [&](const ClassEntry& c) {
        const ClassGrowth* g = c.klass != current && c.rank ? growth(c.klass) : nullptr;
        if (!g || skip(*g))
            return;
        const auto given = [&](std::uint16_t id) {
            return std::any_of(g->steps.begin(), g->steps.end(), [&](const GrowthStep& s) {
                return s.kind == master && s.id == id && s.rank <= c.rank;
            });
        };
        const auto put = [&](std::uint16_t id) {
            if (std::none_of(out.begin(), out.end(), [&](const Choice& o) { return o.id == id; }))
                out.push_back({id, std::uint8_t(GrowthLevel(*g, c.rank, level)), std::uint8_t(c.klass)});
        };
        for (const GrowthStep& s : g->steps)
            if (s.kind == own && s.id && given(s.id))
                put(s.id);
        // One the class's own list does not name still shows, after those.
        for (const GrowthStep& s : g->steps)
            if (s.kind == master && s.id && s.rank <= c.rank)
                put(s.id);
    };
    for (const ClassEntry& c : classes)
        if (c.klass == first)
            add(c);
    for (const ClassEntry& c : classes)
        if (c.klass != first)
            add(c);
    return out;
}
} // namespace

std::vector<Choice> ClassArtChoices(const ClassGrowth& growth, std::uint32_t klass, std::uint32_t rank) {
    std::vector<Choice> out;
    const std::uint8_t level = std::uint8_t(GrowthLevel(growth, rank, Grow::ArtLevel));
    for (const GrowthStep& s : growth.steps)
        if (s.kind == Grow::Art && s.id && s.rank <= rank &&
            std::none_of(out.begin(), out.end(), [&](const Choice& o) { return o.id == s.id; }))
            out.push_back({s.id, level, std::uint8_t(klass)});
    return out;
}

std::vector<Choice> MasterArtChoices(std::span<const ClassEntry> classes, std::uint32_t current,
                                     std::uint32_t first, const GrowthOf& growth) {
    const ClassGrowth* own = growth(current);
    if (!own)
        return {};
    auto out = FromOthers(classes, current, first, growth, Grow::Art, Grow::MasterArt, Grow::ArtLevel,
                          [&](const ClassGrowth& g) { return g.nation == own->nation; });
    std::reverse(out.begin(), out.end());
    return out;
}

std::vector<Choice> MasterSkillChoices(std::span<const ClassEntry> classes, std::uint32_t current,
                                       std::uint32_t first, const GrowthOf& growth) {
    return FromOthers(classes, current, first, growth, Grow::Skill, Grow::MasterSkill, Grow::SkillLevel,
                      [](const ClassGrowth&) { return false; });
}

bool TreeNodeOpen(std::span<const TreeNode> nodes, std::uint64_t acquired, std::uint32_t node) {
    const auto has = [&](std::uint32_t n) { return n >= 1 && n <= 64 && (acquired >> (n - 1) & 1); };
    if (node < 1 || node > nodes.size() || has(node))
        return false;
    const auto& links = nodes[node - 1].links;
    if (std::any_of(links.begin(), links.end(), has))
        return true;
    // A line can be written on one of its two nodes only (Noah's tree has four of those).
    for (std::uint32_t other = 1; other <= nodes.size(); ++other) {
        const auto& back = nodes[other - 1].links;
        if (has(other) && std::find(back.begin(), back.end(), node) != back.end())
            return true;
    }
    return false;
}

} // namespace xc3
