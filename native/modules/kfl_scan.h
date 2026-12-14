// SPDX-FileCopyrightText: Copyright 2026 Eden DSMod fork
// SPDX-License-Identifier: GPL-3.0-or-later

// Heap sweeps in 64 KiB reads. A read the host refuses is retried page by page, so one unreadable
// page costs only itself (device 0.14.8 under NCE: whole slices were skipped, and the stage's
// control and Mission.Manager in them never seen).
#pragma once

#include <cstddef>
#include <cstdint>
#include <cstring>
#include <functional>
#include <vector>

namespace KflScan {

using u64 = std::uint64_t;
inline constexpr std::size_t Chunk = 0x10000, Page = 0x1000;

/// Calls fn(address, word) for each 8-aligned word of [lo, hi) until fn returns true. Returns the
/// number of pages that could not be read; `stopped` tells whether fn stopped the sweep.
template <class Read, class Fn>
int Sweep(const Read& read, u64 lo, u64 hi, std::vector<unsigned char>& buf, Fn&& fn, bool& stopped) {
    stopped = false;
    int bad = 0;
    if (buf.size() < Chunk)
        buf.resize(Chunk);
    const auto words = [&](u64 at, std::size_t n) {
        for (std::size_t i = 0; i + 8 <= n; i += 8) {
            u64 w;
            std::memcpy(&w, &buf[i], 8);
            if (fn(at + i, w))
                return true;
        }
        return false;
    };
    for (u64 at = lo; at < hi && !stopped; at += Chunk) {
        const std::size_t n = static_cast<std::size_t>(hi - at < Chunk ? hi - at : Chunk) & ~std::size_t{7};
        if (n == 0)
            break;
        if (read(at, buf.data(), n)) {
            stopped = words(at, n);
            continue;
        }
        for (u64 p = at; p < at + n && !stopped;) { // page by page, page-aligned pieces
            const u64 next = ((p / Page) + 1) * Page;
            const std::size_t m = static_cast<std::size_t>((next < at + n ? next : at + n) - p);
            if (read(p, buf.data(), m))
                stopped = words(p, m);
            else
                ++bad;
            p += m;
        }
    }
    return bad;
}

} // namespace KflScan
