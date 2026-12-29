#pragma once

#include "dsmod_module_abi.h"
#include <cstdint>
#include <cstring>

namespace spira {

// The host maps each collection program separately from main and the game
// heap. DSMod v25 exposes loaded guest mappings through is_mapped, but has
// no module enumeration callback. Test a bounded number of widely spaced
// guest pages, then validate the public NRO header at the mapping boundary.
// Only the writable data and BSS are exposed to the roster readers.
class NroData {
public:
    uint64_t begin() const { return first_; }
    uint64_t end() const { return last_; }
    uint32_t image_bytes() const { return image_; }
    uint32_t bss_bytes() const { return bss_; }

    // Atlas revalidates the program before sampling room-specific data.
    bool matches(const EdenDsmodHostApi& h, const uint8_t (&id)[32]) const {
        uint8_t actual[32];
        return first_ && main_ == h.main_base && h.read_memory &&
               h.read_memory(h.userdata, module_ + 0x40, actual, sizeof actual) &&
               std::memcmp(actual, id, sizeof actual) == 0;
    }

    // Finds the program with this full ID, independent of the collection
    // launcher's main build. Any other loaded program is passed over.
    bool sample(const EdenDsmodHostApi& host, const uint8_t (&id)[32],
                const NroData* previous = nullptr) {
        if (!host.main_base || !host.is_mapped || !host.read_memory ||
            host.main_size > UINT64_MAX - host.main_base) {
            clear();
            return false;
        }
        if (main_ != host.main_base) {
            clear();
            main_ = host.main_base;
            step_ = 0;
        }
        if (module_) {
            // An unload can leave an old address reserved. Ask the host again.
            // The address stays as the first one to try: a new search is slow.
            if (header(host, module_, id)) return true;
            if (first_) step_ = 0;
            first_ = last_ = 0;
            image_ = bss_ = 0;
        }
        // The collection can reuse the other game's mapping. Treat the
        // old location only as a hint. Its header, build ID and writable
        // range must all verify anew before exposing any program data.
        if (previous && previous->main_ == main_ && previous->module_ != module_ &&
            previous->module_ && header(host, previous->module_, id)) return true;
        const uint64_t main_end = main_ + host.main_size;
        const uint64_t heap_lo = host.get_heap_begin ? host.get_heap_begin(host.userdata) : 0;
        const uint64_t heap_hi = host.get_heap_end ? host.get_heap_end(host.userdata) : 0;
        const auto guest_page = [&](uint64_t page) {
            if (!page || (page >= main_ && page < main_end) ||
                (heap_lo && page >= heap_lo && page < heap_hi)) return false;
            return host.is_mapped(host.userdata, page, 1) != EDEN_DSMOD_FALSE;
        };
        // Each of these programs has a large static allocation. No full
        // address-space walk, OS mapping queries or retained guest pointers.
        // Eden Duo places a program anywhere in a region of about 512 GiB that
        // starts just below main, other hosts within 16 GiB of either side.
        // Both programs are over 900 MiB, so this spacing cannot step over one.
        constexpr uint64_t spacing = 768ull << 20;
        constexpr uint64_t page = 4096;
        constexpr uint64_t below = 16ull << 30, above = 512ull << 30;
        constexpr unsigned steps = unsigned((below + above) / spacing) + 1;
        const uint64_t origin = main_ & ~(page - 1);
        for (unsigned i = 0; i < 12; ++i) {
            const unsigned n = step_;
            step_ = (n + 1) % steps;
            const uint64_t ahead = n * spacing;
            if (ahead > UINT64_MAX - origin || origin + ahead <= below) continue;
            const uint64_t point = origin + ahead - below;
            if (!guest_page(point)) continue;

            uint64_t high = point, low = 0;
            for (uint64_t gap = page; gap <= (2ull << 30); gap *= 2) {
                if (gap >= point) break;
                const uint64_t probe = point - gap;
                if (!guest_page(probe)) { low = probe; break; }
                high = probe;
            }
            if (!low) return false;
            while (high - low > page) {
                const uint64_t mid = low + (((high - low) / page / 2) * page);
                if (guest_page(mid)) high = mid;
                else low = mid;
            }
            // Stop after one boundary probe in a sample, including misses.
            if (header(host, high, id)) return true;
            return false;
        }
        return false;
    }

private:
    static uint32_t word(const uint8_t* p) {
        return uint32_t(p[0]) | (uint32_t(p[1]) << 8) |
               (uint32_t(p[2]) << 16) | (uint32_t(p[3]) << 24);
    }
    void clear() {
        module_ = first_ = last_ = 0;
        image_ = bss_ = 0;
    }
    bool header(const EdenDsmodHostApi& h, uint64_t base, const uint8_t (&id)[32]) {
        uint8_t data[0x2c], actual[32];
        if (!base || base > UINT64_MAX - 0x3c ||
            !h.read_memory(h.userdata, base + 0x10, data, sizeof data)) return false;
        if (data[0] != 'N' || data[1] != 'R' || data[2] != 'O' || data[3] != '0') return false;
        // Header fields are 32-bit. Promote before combining offsets and sizes.
        const uint64_t image = word(data + 8), bss = word(data + 0x28);
        const uint64_t text = word(data + 0x10), text_len = word(data + 0x14);
        const uint64_t ro = word(data + 0x18), ro_len = word(data + 0x1c);
        const uint64_t rw = word(data + 0x20), rw_len = word(data + 0x24);
        if (text || text_len < 0x60 || !ro_len || !rw_len || text_len > ro ||
            ro + ro_len > rw || rw + rw_len > image || image >= (1ull << 30) ||
            bss < (64ull << 20) || image + bss >= (2ull << 30) ||
            image + bss > UINT64_MAX - base) return false;
        if (!h.read_memory(h.userdata, base + 0x40, actual, sizeof actual) ||
            std::memcmp(actual, id, sizeof actual) != 0) return false;
        const uint64_t first = base + rw, last = base + image + bss;
        if (!h.is_mapped(h.userdata, first, 1) || !h.is_mapped(h.userdata, last - 1, 1)) return false;
        module_ = base;
        image_ = uint32_t(image);
        bss_ = uint32_t(bss);
        first_ = first;
        last_ = last;
        return true;
    }

    uint64_t main_ = 0, module_ = 0, first_ = 0, last_ = 0;
    uint32_t image_ = 0, bss_ = 0;
    unsigned step_ = 0;
};
} // namespace spira
