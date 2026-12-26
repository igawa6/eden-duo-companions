#pragma once

#include <cstdint>

namespace spira::tracker {

struct Item {
    const char* name;
    const char* hint;
};

struct Group {
    const char* name;
    const Item* items;
    int size;
};

// Save layout: one 64-bit word per group, bit i tracks item i, all zero-based.
// Once shipped, append groups and items rather than reordering existing flags.
using Flags = std::uint64_t;
inline constexpr int max_groups = 8;
inline constexpr int max_items = 60;
inline constexpr int primer_group = 1;
inline constexpr int dressphere_group = 1;

int groups(bool x2);
const Group& group(bool x2, int i);  // Out of range returns an empty group.
Flags mask(const Group& g);
bool checked(const Group& g, Flags flags, int index);
int count(const Group& g, Flags flags);

// Live group 0 evidence only. Recompute for each frame, including reloads.
Flags milestones(bool x2, int story, int chapter);

// Step forward (+1) or back (-1), wrapping once. Returns -1 for an empty
// list, invalid direction or no match. Pass -1 to start at the first/last.
int next(const Group& g, int current, int direction, Flags flags = 0,
         bool skip_checked = false);

}  // namespace spira::tracker
