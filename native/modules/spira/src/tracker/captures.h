#pragma once

#include <array>
#include <cstdint>

namespace spira::captures {
// These are optional, transient observations. A blank slot, a zero count and
// an unreadable record need to remain distinguishable on the lower screen.
struct Arena {
    static constexpr int span = 104;
    std::array<uint8_t, span> counts{};
    bool known = false;
    bool operator!=(const Arena& b) const {
        return known != b.known || counts != b.counts;
    }
};

struct Creature {
    uint32_t hp = 0, max_hp = 0, mp = 0, max_mp = 0;
    uint8_t level = 0, size = 0;
    bool active = false;
    std::array<char, 40> species{};
    bool operator==(const Creature& b) const {
        return hp == b.hp && max_hp == b.max_hp && mp == b.mp && max_mp == b.max_mp &&
               level == b.level && size == b.size &&
               active == b.active && species == b.species;
    }
};

struct Creator {
    std::array<Creature, 8> roster{};
    std::array<uint8_t, 4> pods{};
    std::array<uint8_t, 10> entries{};
    int count = -1, pod_count = -1, unlocked = -1;
    bool operator!=(const Creator& b) const {
        return count != b.count || pod_count != b.pod_count || unlocked != b.unlocked ||
               roster != b.roster || pods != b.pods || entries != b.entries;
    }
};
} // namespace spira::captures
