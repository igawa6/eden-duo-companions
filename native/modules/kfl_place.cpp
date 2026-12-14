// SPDX-FileCopyrightText: Copyright 2026 Eden DSMod fork
// SPDX-License-Identifier: GPL-3.0-or-later

#include "kfl_place.h"

#include <cstring>
#include <vector>

namespace KflPlace {
namespace {
constexpr std::size_t Chunk = 0x10000;

bool Number(std::string_view s, int& out) {
    if (s.empty() || s.size() > 2)
        return false;
    out = 0;
    for (const char c : s) {
        if (c < '0' || c > '9')
            return false;
        out = out * 10 + (c - '0');
    }
    return true;
}

// The first 4 bytes of the paths worth a closer look.
bool Interesting(const unsigned char* p) {
    return std::memcmp(p, "Town", 4) == 0 || std::memcmp(p, "Wmap", 4) == 0 || std::memcmp(p, "Leve", 4) == 0;
}
} // namespace

Place Parse(std::string_view text) {
    Place p;
    const auto a = text.find('/');
    const auto b = a == std::string_view::npos ? a : text.find('/', a + 1);
    if (b == std::string_view::npos || text.substr(b + 1) != "Step" || a == 0 || b == a + 1)
        return p;
    for (const char c : text)
        if (c < 0x21 || c > 0x7E)
            return p;
    const auto first = text.substr(0, a), second = text.substr(a + 1, b - a - 1);
    p.path = std::string(text);
    if (first == "Town")
        p.kind = Kind::Town;
    else if (first == "Wmap")
        p.kind = Kind::Wmap;
    else if (first.starts_with("Level") && second.starts_with("Stage") && Number(first.substr(5), p.level) &&
             Number(second.substr(5), p.stage))
        p.kind = Kind::Stage;
    else
        p.kind = Kind::Other, p.level = p.stage = -1;
    return p;
}

std::string Finder::ReadText(const ReadFn& read, u64 at) const {
    char buf[MaxText + 1]{};
    if (!read(at, buf, MaxText) && !read(at, buf, 16))
        return {};
    return std::string(buf, strnlen(buf, MaxText));
}

void Finder::Restart(u64 lo, u64 hi, u64 scene) {
    lo_ = lo, hi_ = hi, scene_ = scene;
    scan_at_ = (lo + 7) & ~u64{7};
    best_at_ = 0, best_ = {};
    found_at_ = 0, found_ = {};
    done_ = false;
}

Place Finder::Sample(const ReadFn& read, u64 lo, u64 hi, u64 scene) {
    if (lo == 0 || hi <= lo)
        return {};
    if (lo != lo_ || hi != hi_ || scene != scene_)
        Restart(lo, hi, scene);
    // the known path still there? Then nothing to do until the scene changes.
    if (done_ && found_at_) {
        if (Parse(ReadText(read, found_at_)).path == found_.path)
            return found_;
        Restart(lo, hi, scene);
    }
    if (done_) // nothing found last pass (a loading scene): keep looking
        Restart(lo, hi, scene);
    std::vector<unsigned char> buf(Chunk + 8);
    const u64 end = hi - scan_at_ < Budget ? hi : scan_at_ + Budget;
    for (u64 at = scan_at_; at < end; at += Chunk) {
        const std::size_t n = static_cast<std::size_t>(end - at < Chunk ? end - at : Chunk);
        if (n < 8 || !read(at, buf.data(), n))
            continue;
        for (std::size_t k = 0; k + 8 <= n; k += 8) {
            if (!Interesting(&buf[k]))
                continue;
            const auto place = Parse(ReadText(read, at + k));
            if (place.kind > best_.kind)
                best_ = place, best_at_ = at + k;
        }
    }
    scan_at_ = end;
    if (end < hi)
        return {};
    done_ = true;
    found_ = best_, found_at_ = best_at_;
    return found_;
}

} // namespace KflPlace
