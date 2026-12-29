#pragma once
#include "codec.h"

namespace spira::dialogue {

// Each verified game build supplies the table position relative to the
// beginning of its writable segment, and the layout of one message window.
struct Window {
    uint64_t table;
    uint32_t stride;
    uint16_t source;
    uint16_t slot;
    bool named_only = false;
    // Optional 20-byte player name slots relative to writable data. Only
    // consult the explicitly displayed speaker, subject to the caller's list.
    uint64_t name_slots = 0;
};

namespace detail {
inline uint16_t half(const uint8_t* p) {
    return uint16_t(p[0]) | (uint16_t(p[1]) << 8);
}
inline uint64_t pointer(const uint8_t* p) {
    uint64_t v = 0;
    for (unsigned i = 0; i < 8; ++i) v |= uint64_t(p[i]) << (i * 8);
    return v;
}
inline bool contains(uint64_t first, uint64_t end, uint64_t p, std::size_t n) {
    return first && p >= first && p < end && n <= end - p;
}
} // namespace detail

// Only the live window's selected page may be shown. The module and
// settings checks belong to the caller. No script or message table is read.
inline bool visible(const EdenDsmodHostApi& host, uint64_t first, uint64_t end,
                    Window layout, Utterance& out, const char* const* names = nullptr,
                    std::size_t name_count = 0) {
    out = {};
    constexpr std::size_t max_window = 0x140;
    constexpr std::size_t source_size = 8;
    constexpr std::size_t table_size = 8 * source_size;
    const std::size_t window_bytes = layout.source + source_size;
    if (!host.read_memory || !first || first >= end || end - first < table_size ||
        layout.table > end - first - table_size || layout.slot >= 8 ||
        layout.source < 0x30 || window_bytes > max_window || layout.stride < window_bytes) return false;
    uint8_t table[table_size];
    if (!host.read_memory(host.userdata, first + layout.table, table, sizeof table)) return false;
    const uint64_t base = detail::pointer(table);
    const uint64_t window = detail::pointer(table + source_size * layout.slot);
    if (!base || (base & 7) || window < base || window - base != uint64_t(layout.slot) * layout.stride)
        return false;
    for (unsigned i = 1; i <= 2; ++i) {
        const auto next = detail::pointer(table + i * source_size);
        if (next < base || next - base != uint64_t(i) * layout.stride) return false;
    }
    const auto heap = host.get_heap_begin ? host.get_heap_begin(host.userdata) : 0;
    const auto limit = host.get_heap_end ? host.get_heap_end(host.userdata) : 0;
    const auto read = [&](uint64_t at, uint8_t* buf, std::size_t n) {
        return (detail::contains(first, end, at, n) || detail::contains(heap, limit, at, n)) &&
               host.read_memory(host.userdata, at, buf, n);
    };
    const auto selected = [&]() -> uint64_t {
        uint8_t record[max_window];
        if (!read(window, record, window_bytes) || detail::half(record + 4) != layout.slot) return 0;
        const auto state = detail::half(record + 0x2c);
        if (state != 1 && state != 2) return 0;
        // The renderer transforms Al Bhed according to the primers owned.
        // The original English buffer could reveal letters still hidden.
        if (detail::half(record + 0x10) & 0x4000) return 0;
        return detail::pointer(record + layout.source);
    };
    const uint64_t page = selected();
    uint8_t data[512];
    if (!page || !read(page, data, sizeof data)) return false;
    Utterance value{};
    if (!decode(data, sizeof data, value, names, name_count)) return false;
    const auto title = detail::heading(data, sizeof data);
    if (layout.named_only && !value.speaker[0] && !title.body) return false;
    if (title.body && value.speaker[0] && layout.name_slots && layout.name_slots < end - first) {
        uint8_t name[20];
        const uint64_t offset = uint64_t(title.slot) * sizeof name;
        const auto slots = first + layout.name_slots;
        if (offset < end - slots && sizeof name <= end - slots - offset &&
            read(slots + offset, name, sizeof name)) {
            char label[sizeof name]{};
            std::size_t n = 0;
            while (n < sizeof name && name[n]) {
                const auto c = detail::letter(name[n]);
                if (!c) break;
                label[n++] = c;
            }
            // A custom name can differ from the standard roster label.
            if (n && n < sizeof name && !name[n]) {
                std::memset(value.speaker, 0, sizeof value.speaker);
                std::memcpy(value.speaker, label, n);
            }
        }
    }
    // Loading or closing a window can race with the copy. Do not display
    // a stale page if ownership or the selected line changed mid-sample.
    if (selected() != page) return false;
    uint8_t owner[8];
    if (!read(first + layout.table + source_size * layout.slot, owner, sizeof owner) ||
        detail::pointer(owner) != window) return false;
    out = value;
    return true;
}
} // namespace spira::dialogue
