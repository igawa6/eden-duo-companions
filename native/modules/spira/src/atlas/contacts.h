#pragma once

#include <cstddef>
#include <cstdint>
#include <cstring>

namespace spira::atlas {

struct Contacts {
    int target = -1; // Worker index selected by the game, never a distance estimate.
    int count = 0;
    int rows[32]{};
    uint8_t kinds[32]{}; // Unidentified, save, shop, inn or travel.
};

namespace contact_detail {

inline uint16_t half(const uint8_t* p) {
    return uint16_t(unsigned(p[0]) | (unsigned(p[1]) << 8));
}
inline uint32_t word(const uint8_t* p) {
    return uint32_t(half(p)) | (uint32_t(half(p + 2)) << 16);
}

struct Scene {
    uint64_t table = 0;
    uint8_t groups[6]{};
    uint16_t target = 0xffff;
    uint8_t mode = 0;
    bool selecting = false;
    bool operator==(const Scene& other) const {
        return table == other.table && selecting == other.selecting &&
               target == other.target && mode == other.mode &&
               !std::memcmp(groups, other.groups, sizeof groups);
    }
};

// Interaction selection runs on a button press. The last target can outlive
// that check. Discover contacts while walking, but never highlight a stale ID.
template<class R>
bool scene(const R& v, Scene& s) {
    const uint64_t check = v.sequel ? 0x288 : 0x208;
    if (!v.state || v.state > UINT64_MAX - check - 6 ||
        v.count <= 0 || v.count >= 0xffff || v.player < 0 || v.player >= v.count) return false;
    uint8_t head[26], talk[6];
    if (!v.read(v.state, head, sizeof head) || !(head[0] & 1) || !(head[2] & 0x80) ||
        half(head + 10) != v.player || half(head + 12) != v.count ||
        !v.read(v.state + check, talk, sizeof talk) || talk[0] > 1 || talk[2] > 1) return false;
    s.table = v.pointer(v.state + (v.sequel ? 0x20 : 0x1c));
    if (!s.table || s.table != v.row(0)) return false;
    std::memcpy(s.groups, head + 20, sizeof s.groups);
    s.mode = talk[2];
    s.selecting = talk[0] == 1;
    s.target = s.selecting ? half(talk + 4) : 0xffff;
    return s.target == 0xffff || s.target < v.count;
}

struct Candidate {
    uint64_t model = 0;
    uint16_t identity = 0;
    uint8_t kind = 0;
};

// Signal reception (bit 3) is independent of worker and trigger activation.
// Only character contacts also check for a user-controlled actor. The game
// tests rectangular triggers separately, without that character condition.
inline bool enabled(uint32_t flags, bool stationary = false) {
    constexpr uint32_t active = (1u << 1) | (1u << 7);
    return (flags & active) == active && (stationary || !(flags & 0x80220u));
}

// Ordinary NPCs and save spheres can have no party member bound to them.
// A loaded model, interaction event and unsuppressed marker are still required.
template<class R>
bool candidate(const R& v, int index, Candidate& result) {
    if (index < 0 || index >= v.count || index == v.player) return false;
    const uint64_t row = v.row(index);
    const unsigned start = v.sequel ? 0x5a : 0x2e;
    const unsigned end = v.sequel ? 0x114 : 0xdc;
    if (!row || row > UINT64_MAX - end || v.stride(index) < end) return false;
    uint8_t data[0x114 - 0x5a];
    if (!v.read(row + start, data, end - start)) return false;
    const unsigned id = v.sequel ? 0xf8 : 0xc0;
    const auto* who = data + (id - start);
    const auto member = word(data + 18);
    if (half(data) != index || !enabled(word(data + 6)) ||
        (member > 7 && member != UINT32_MAX) ||
        who[2] != 1 || !(who[3] & 1) || (word(who + 24) & 0x80000000u)) return false;
    // Unlike the controller's worker table, both character handles are
    // full-width. Use the handle only to check stability, never follow it.
    const auto* handle = who - 24;
    result.model = word(handle) | (uint64_t(word(handle + 4)) << 32);
    result.identity = half(who);
    if (!result.model || (result.model & 3) || result.identity == 0xffff) return false;
    // Save spheres have specific object IDs. A character model alone
    // cannot tell us whether a shop or inn is currently doing business.
    result.kind = result.identity == 0x5001 || (!v.sequel && result.identity == 0x50ab) ? 1 : 0;
    return true;
}

} // namespace contact_detail

// Requires the build-gated view of the active field. A fast update checks
// the current target and only previously visible actors. A discovery pass
// never follows nonactor script rows.
template<class R>
bool contacts(const R& view, Contacts& out, bool include_all = true,
              const Contacts* previous = nullptr, contact_detail::Scene* snapshot = nullptr) {
    using contact_detail::Candidate;
    using contact_detail::Scene;
    out = {};
    Scene before, after;
    if (!contact_detail::scene(view, before)) return false;
    Contacts visible{};
    auto add = [&](int index) {
        Candidate first, second;
        if (!contact_detail::candidate(view, index, first) ||
            !contact_detail::candidate(view, index, second) ||
            first.model != second.model || first.identity != second.identity) return false;
        visible.rows[visible.count] = index;
        visible.kinds[visible.count++] = first.kind;
        return true;
    };
    if (before.target != 0xffff && add(before.target)) visible.target = before.target;
    if (include_all && view.count <= 256) {
        for (int i = 0; i < view.count && visible.count < 32; ++i)
            if (i != before.target && i != view.player) add(i);
    } else if (previous && previous->count > 0 && previous->count <= 32) {
        for (int i = 0; i < previous->count && visible.count < 32; ++i)
            if (previous->rows[i] != before.target) add(previous->rows[i]);
    }
    if (!contact_detail::scene(view, after) || !(before == after)) return false;
    if (snapshot) *snapshot = after;
    out = visible;
    return true;
}
} // namespace spira::atlas
