// SPDX-FileCopyrightText: Copyright 2026 Eden DSMod fork
// SPDX-License-Identifier: GPL-3.0-or-later

#include <cassert>
#include <cstdio>

#include "xc3_items.h"

namespace {
using xc3::ItemRow;
using xc3::ItemSort;

std::vector<ItemRow> Sample() {
    return {{"Smushi Rice", 2018, 0, 7, 612},
            {"Bunnit Meat", 2389, 0, 2, 49},
            {"Razzle Basil", 2015, 1, 4, 613},
            {"Bunnit Meat", 2390, 2, 1, 700}};
}

std::vector<std::uint16_t> Ids(const std::vector<ItemRow>& rows) {
    std::vector<std::uint16_t> ids;
    for (const ItemRow& r : rows)
        ids.push_back(r.id);
    return ids;
}

void TestRecent() {
    auto rows = Sample();
    xc3::SortItems(rows, ItemSort::Recent);
    assert((Ids(rows) == std::vector<std::uint16_t>{2390, 2015, 2018, 2389}));
}

void TestName() {
    auto rows = Sample();
    xc3::SortItems(rows, ItemSort::Name);
    // Equal names: common before legendary.
    assert((Ids(rows) == std::vector<std::uint16_t>{2389, 2390, 2015, 2018}));
}

void TestDefault() {
    auto rows = Sample();
    xc3::SortItems(rows, ItemSort::Default);
    assert((Ids(rows) == std::vector<std::uint16_t>{2015, 2018, 2389, 2390}));
}

void TestRarityLabel() {
    assert(xc3::RarityLabel("Wiltflower", 0) == "Wiltflower");
    assert(xc3::RarityLabel("Wiltflower", 1) == "{c:#FFEBC94A}Wiltflower{/c}");
    assert(xc3::RarityLabel("Wiltflower", 2) == "{c:#FFC88CF5}Wiltflower{/c}");
}
} // namespace

int main() {
    TestRecent();
    TestName();
    TestDefault();
    TestRarityLabel();
    std::puts("xc3 items: ok");
    return 0;
}
