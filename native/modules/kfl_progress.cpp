// SPDX-FileCopyrightText: Copyright 2026 Eden DSMod fork
// SPDX-License-Identifier: GPL-3.0-or-later

#include "kfl_progress.h"

#include <vector>

namespace KflProgress {
namespace {
constexpr u64 MaxEntries = 512; // the largest table (Figures) has 257

bool Rd(const ReadFn& read, u64 at, u64& out) {
    out = 0;
    return at >= 0x1000 && read(at, &out, sizeof out);
}

u32 Lo(u64 v) {
    return static_cast<u32>(v);
}

/// A table's entries (pointers for object entries, values for enum entries), low 32 bits not cut.
bool Table(const ReadFn& read, u64 table, std::vector<u64>& out) {
    u64 count, data;
    if (!Rd(read, table + TableCount, count) || count == 0 || count > MaxEntries ||
        !Rd(read, table + TableData, data) || data < 0x1000)
        return false;
    out.assign(count, 0);
    return read(data, out.data(), count * sizeof(u64));
}

/// An array's data pointer, when it has at least `need` elements.
bool Array(const ReadFn& read, u64 array, u32 need, u64& data) {
    u64 count;
    return Rd(read, array + ArrayCount, count) && Lo(count) >= need && Lo(count) <= 64 &&
           Rd(read, array + ArrayData, data) && data >= 0x1000;
}

bool ReadStage(const ReadFn& read, u64 at, Stage& s) {
    u64 f[4], mission[2], phases_at, rescued_at;
    if (!read(at, f, sizeof f) || !read(f[3], mission, sizeof mission) ||
        !Array(read, mission[0], MissionSlots, phases_at) || !Array(read, mission[1], RescueSlots, rescued_at))
        return false;
    u64 phases[MissionSlots];
    std::uint32_t rescued[RescueSlots];
    if (!read(phases_at, phases, sizeof phases) || !read(rescued_at, rescued, sizeof rescued))
        return false;
    s.unlocked = Lo(f[0]) != 0;
    s.cleared = Lo(f[1]) != 0;
    s.best = Lo(f[2]);
    for (int i = 0; i < MissionSlots; ++i)
        s.phase[i] = static_cast<std::uint8_t>(Lo(phases[i]) <= u32{Successed} ? Lo(phases[i]) : u32{Secret});
    for (int i = 0; i < RescueSlots; ++i)
        s.rescued[i] = rescued[i] != 0;
    return true;
}

/// Calls fn(fields) for every entry of an object table but the first (Invalid); `n` fields each.
template <class Fn>
bool EachEntry(const ReadFn& read, u64 table, int n, Fn&& fn) {
    std::vector<u64> entries;
    if (!Table(read, table, entries))
        return false;
    u64 f[8]{};
    for (std::size_t i = 1; i < entries.size(); ++i)
        if (read(entries[i], f, n * sizeof(u64)))
            fn(i, f);
    return true;
}
} // namespace

bool Read(const ReadFn& read, u64 root, Progress& out) {
    out = {};
    u64 r[RootTown / 8 + 1];
    if (root < 0x1000 || !read(root, r, sizeof r))
        return false;
    // stages
    std::vector<u64> stages;
    if (!Table(read, r[RootStoryStages / 8], stages) || stages.size() != StageCount)
        return false;
    for (int i = 0; i < StageCount; ++i)
        if (!ReadStage(read, stages[i], out.stages[i]))
            return false;
    // the last stage picked on the world map
    u64 key[5];
    if (read(r[RootPlayer / 8] + PlayerLastCategory, key, sizeof key)) {
        out.last_category = Lo(key[0]);
        out.last_level = Lo(key[1]);
        out.last_index = Lo(key[(PlayerLastIndex - PlayerLastCategory) / 8]);
    }
    // town
    const u64 town = r[RootTown / 8];
    u64 level, street, spend;
    std::vector<u64> unlock;
    if (!Rd(read, town + TownLevelAt, level) || !Rd(read, town + TownStreetLive, street) ||
        !Rd(read, town + TownFoodSpend, spend))
        return false;
    out.town_level = Lo(level);
    out.street_live = Lo(street);
    out.food_spend = Lo(spend);
    u64 unlock_table;
    if (Rd(read, town + TownUnlock, unlock_table) && Table(read, unlock_table, unlock))
        for (std::size_t i = 0; i < unlock.size() && i < UnlockCount; ++i)
            out.unlock[i] = static_cast<std::uint8_t>(Lo(unlock[i]) & 0xFF);
    // collection
    EachEntry(read, r[RootFigures / 8], 2, [&](std::size_t i, const u64* f) {
        ++out.figures_total;
        out.figures_got += Lo(f[1]) > 0;
        if (i < FigureCount)
            out.figure_got[i] = Lo(f[1]) > 0;
    });
    EachEntry(read, r[RootAbilities / 8], 2, [&](std::size_t i, const u64* f) {
        if (i < AbilityCount)
            out.ability_gotten[i] = Lo(f[1]) != 0;
        out.ability_count = static_cast<u32>(i + 1);
    });
    EachEntry(read, r[RootSubKinds / 8], 6, [&](std::size_t i, const u64* f) {
        if (i >= SubKindCount)
            return;
        out.blueprint[i] = Lo(f[0]) != 0;
        out.evolved[i] = Lo(f[5]) != 0;
    });
    EachEntry(read, r[RootCstages / 8], 3, [&](std::size_t i, const u64* f) {
        ++out.cstage_total;
        out.cstage_cleared += Lo(f[1]) != 0;
        if (i < CstageCount)
            out.cstages[i] = {Lo(f[0]) != 0, Lo(f[1]) != 0, Lo(f[2])};
    });
    return true;
}

} // namespace KflProgress
