#pragma once

#include "snapshot.h"
#include <algorithm>
#include <cstddef>
#include <cstring>

namespace spira::loadout::read_detail {

inline uint16_t half(const uint8_t* p) {
    return static_cast<uint16_t>(p[0] | unsigned(p[1]) << 8);
}

// The UI must never combine a sorted ID array with the previous counts.
// The two passes also reject a bag or equipment change mid-copy. All reads
// stay below one 4 KiB host page, including X's 4,400-byte equipment table.
template<std::size_t N, class Read>
bool stable(const Read& read, std::size_t at, uint8_t (&out)[N]) {
    constexpr std::size_t chunk = N <= 4096 ? N : 2048;
    uint8_t check[chunk];
    for (std::size_t i = 0; i < N; i += chunk)
        if (!read(at + i, out + i, std::min(chunk, N - i))) return false;
    for (std::size_t i = 0; i < N; i += chunk) {
        const auto n = std::min(chunk, N - i);
        if (!read(at + i, check, n) || std::memcmp(out + i, check, n)) return false;
    }
    return true;
}

inline bool vacant(uint16_t id) { return !id || id == 0xff || id == 0xffff; }

// The IDs and quantities are parallel arrays. A previously owned item may
// still have a valid ID at zero quantity. Ignore that stale identity.
template<unsigned Slots, unsigned First, unsigned Types, class Add>
bool stacks(const uint8_t (&data)[Slots * 3], Add add) {
    bool seen[Types]{};
    for (unsigned slot = 0; slot < Slots; ++slot) {
        const auto quantity = data[Slots * 2 + slot];
        if (!quantity) continue;
        const auto id = half(data + slot * 2);
        // Empty slots do not carry the item or accessory tag. Their count
        // is independent and may be nonzero. ID zero *with* a tag is real.
        if (vacant(id)) continue;
        if (quantity > 99 || id < First || id >= First + Types || seen[id - First])
            return false;
        seen[id - First] = true;
        add(slot, id, quantity);
    }
    return true;
}

template<unsigned Types, class Read>
void items(const Read& read, std::size_t at, Snapshot& out) {
    uint8_t bag[256 * 3];
    int count = 0;
    if (stable(read, at, bag) &&
        stacks<256, 0x2000, Types>(bag, [&](unsigned, uint16_t id, uint8_t quantity) {
            out.items[count++] = {id, quantity};
        })) {
        out.item_count = count;
        out.items_known = true;
    }
}

} // namespace spira::loadout::read_detail
