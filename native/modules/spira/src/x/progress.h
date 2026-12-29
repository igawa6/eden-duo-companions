#pragma once

#include <array>
#include <cstdint>

namespace spira::x {
// Only the permanent field roster has a Sphere Grid. The index is the
// character's table row, never a position in today's formation.
struct Progress {
    static constexpr unsigned heroes = 7, modes = 17;
    static constexpr uint32_t ap_limit = 999999999;
    uint8_t hero = 0xff;
    int8_t levels = -1;
    uint8_t spent = 0;
    uint32_t total = 0, carried = 0;
    std::array<uint8_t, 8> stats{};

    int8_t drive = -1;
    uint32_t learned = 0;
    std::array<uint16_t, modes> remaining{};

    bool present() const { return hero < heroes; }
    bool has_mode(unsigned id) const { return id < modes && (learned & (1u << id)); }
    bool equipped() const { return present() && has_mode(drive); }
    bool operator!=(const Progress& p) const {
        return hero != p.hero || levels != p.levels || spent != p.spent ||
               total != p.total || carried != p.carried || stats != p.stats ||
               drive != p.drive || learned != p.learned || remaining != p.remaining;
    }
};

// Parameters come from the mounted remaster, independently for each ally.
// The two fractional terms round down separately. Spending a level moves it
// to the used counter, so it does not make the next one cheaper.
struct ApCurve {
    uint8_t cubic = 0, quadratic = 0, linear = 0;
    uint32_t late = 0;

    uint32_t target(const Progress& p) const {
        if (!p.present() || p.levels < 0 || p.levels >= 99 || p.spent > 101 ||
            !linear || !late || late > Progress::ap_limit) return 0;
        const unsigned n = p.spent + p.levels;
        const unsigned square = n * n;
        const unsigned threshold = n > 100 ? late :
            (square * n * cubic) / 100 + (square * quadratic) / 10 + (n + 1) * linear;
        // A sample during distribution can contain AP for the following
        // level. Never present an underflowed or extrapolated distance.
        return p.carried < threshold ? threshold : 0;
    }
};
} // namespace spira::x
