// SPDX-FileCopyrightText: Copyright 2026 Eden DSMod fork
// SPDX-License-Identifier: GPL-3.0-or-later

// The items page's rows and their sort orders.
#pragma once

#include <algorithm>
#include <cstdint>
#include <string>
#include <vector>

namespace xc3 {

/// The items page's sort chips, in chip order. Recent is the game's "Most Recent".
enum class ItemSort : std::uint8_t { Recent, Name, Default, Count };
inline constexpr std::uint32_t ItemSorts = std::uint32_t(ItemSort::Count);

struct ItemRow {
    std::string name;
    std::uint16_t id = 0;
    std::uint8_t rarity = 0; ///< 0 common, 1 rare, 2 legendary (sys.bdat's rarity column)
    std::uint32_t amount = 0, serial = 0;
};

/// Recent: newest pickup first. Name: A-Z, then rarity. Default: item id order, as the game's
/// tables list them. Ties keep id order, so equal names stay in a stable place.
inline void SortItems(std::vector<ItemRow>& rows, ItemSort sort) {
    std::stable_sort(rows.begin(), rows.end(), [sort](const ItemRow& a, const ItemRow& b) {
        switch (sort) {
        case ItemSort::Recent:
            if (a.serial != b.serial)
                return a.serial > b.serial;
            break;
        case ItemSort::Name:
            if (a.name != b.name)
                return a.name < b.name;
            if (a.rarity != b.rarity)
                return a.rarity < b.rarity;
            break;
        default:
            break;
        }
        return a.id < b.id;
    });
}

} // namespace xc3
