// SPDX-License-Identifier: GPL-3.0-or-later
// The item names, copied from the running game. None are shipped: this file knows the shape of the
// game's item text table, and dqb1_items.inc which row of it each item uses.
//
// Like the game's other data tables it starts with a row count, 60 zero bytes and one u32 number per
// row (0, 1, 2 ...). The rows follow: seven offsets to UTF-8 text, each counted from where the offset
// itself is stored, and two numbers. The first text is the name in small letters; the menus start it
// with a capital, and so does this. The table stays loaded, usually a megabyte above the start of the
// player's data, and is looked for a few pages at a time.
#pragma once
#include "core/mods/modules/dsmod_module_sdk.h"
#include <string>
#include <vector>

namespace dqb1 {
using namespace dsmod_sdk::int_types;
#include "dqb1_items.inc" // GroupNames, ItemGroup, ItemText

class Names {
public:
    // One small step of the search. True once, on the sample the names arrive.
    bool Step(const EdenDsmodHostApi& host, u64 player_data);
    bool Found() const { return !names.empty(); }
    // "Item 123" until the names are found, and for an item the game has no name for.
    std::string Of(u16 id) const;

private:
    bool Load(const EdenDsmodHostApi& host, u64 table);

    std::vector<std::string> names; // by item id
    u64 near{}, cursor{};
    int rest{}, passes{};
};
} // namespace dqb1
