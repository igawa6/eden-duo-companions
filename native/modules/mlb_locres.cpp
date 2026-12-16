// SPDX-FileCopyrightText: Copyright 2026 Fab
// SPDX-License-Identifier: GPL-3.0-or-later
#include "mlb_locres.h"

#include <cstring>
#include <vector>

namespace MlbUe {
namespace {
using u8 = std::uint8_t;
using u32 = std::uint32_t;

constexpr u8 Magic[16]{0x0E, 0x14, 0x74, 0x75, 0x67, 0x4A, 0x03, 0xFC, 0x4A, 0x15, 0x90, 0x9D, 0xC3, 0x37, 0x7F, 0x1B};

struct Cursor {
    std::span<const u8> d;
    std::size_t at;
    bool ok{true};
    const u8* Take(std::size_t n) {
        if (!ok || n > d.size() - at)
            return ok = false, nullptr;
        const u8* p = d.data() + at;
        at += n;
        return p;
    }
    template <class T>
    T Get() {
        T v{};
        if (const u8* p = Take(sizeof(T)))
            std::memcpy(&v, p, sizeof(T));
        return v;
    }
    // an FString as UTF-8 (ANSI is Latin-1, negative lengths UTF-16)
    std::string String() {
        const auto n = Get<std::int32_t>();
        std::string out;
        if (n < -0x100000 || n > 0x100000)
            return ok = false, out;
        const std::size_t count = static_cast<std::size_t>(n < 0 ? -n : n);
        const u8* p = Take(n < 0 ? count * 2 : count);
        auto put = [&](u32 c) {
            if (c < 0x80) {
                out += static_cast<char>(c);
            } else if (c < 0x800) {
                out += static_cast<char>(0xC0 | c >> 6), out += static_cast<char>(0x80 | (c & 0x3F));
            } else if (c < 0x10000) {
                out += static_cast<char>(0xE0 | c >> 12), out += static_cast<char>(0x80 | (c >> 6 & 0x3F)),
                    out += static_cast<char>(0x80 | (c & 0x3F));
            } else {
                out += static_cast<char>(0xF0 | c >> 18), out += static_cast<char>(0x80 | (c >> 12 & 0x3F)),
                    out += static_cast<char>(0x80 | (c >> 6 & 0x3F)), out += static_cast<char>(0x80 | (c & 0x3F));
            }
        };
        for (std::size_t i = 0; p && i < count; ++i) {
            u32 c = n < 0 ? p[2 * i] | p[2 * i + 1] << 8 : p[i];
            if (n < 0 && c >= 0xD800 && c < 0xDC00 && i + 1 < count) {
                c = 0x10000 + ((c - 0xD800) << 10) + ((p[2 * i + 2] | p[2 * i + 3] << 8) - 0xDC00);
                ++i;
            }
            if (c)
                put(c);
        }
        return out;
    }
    // past an FString, without reading it
    void Skip() {
        const auto n = Get<std::int32_t>();
        if (n < -0x100000 || n > 0x100000) {
            ok = false;
            return;
        }
        const std::size_t count = static_cast<std::size_t>(n < 0 ? -n : n);
        Take(n < 0 ? count * 2 : count);
    }
};

} // namespace

std::optional<std::string> LocresLookup(std::span<const u8> locres, std::string_view ns, std::string_view key) {
    Cursor c{locres, 0};
    const u8* magic = c.Take(16);
    const u8 version = c.Get<u8>();
    if (!magic || std::memcmp(magic, Magic, 16) != 0 || version < 2 || version > 3)
        return std::nullopt;
    const auto strings_at = c.Get<std::int64_t>();
    if (version >= 3)
        c.Get<u32>(); // entries
    const u32 namespaces = c.Get<u32>();
    std::int32_t found = -1;
    for (u32 i = 0; c.ok && i < namespaces && found < 0; ++i) {
        c.Get<u32>(); // hash
        const bool here = c.String() == ns;
        const u32 keys = c.Get<u32>();
        for (u32 k = 0; c.ok && k < keys; ++k) {
            c.Get<u32>();
            const bool match = c.String() == key;
            c.Get<u32>(); // source string hash
            const auto index = c.Get<std::int32_t>();
            if (here && match)
                found = index;
        }
    }
    if (!c.ok || found < 0 || strings_at < 0 || static_cast<std::uint64_t>(strings_at) >= locres.size())
        return std::nullopt;
    Cursor s{locres, static_cast<std::size_t>(strings_at)};
    const auto count = s.Get<std::int32_t>();
    for (std::int32_t i = 0; s.ok && i < count; ++i) {
        if (i == found) {
            std::string text = s.String();
            return s.ok ? std::optional{std::move(text)} : std::nullopt;
        }
        s.Skip();
        s.Get<std::int32_t>(); // reference count
    }
    return std::nullopt;
}

std::unordered_map<std::string, std::string> LocresLookup(std::span<const u8> locres, std::string_view ns,
                                                          const std::unordered_set<std::string>& keys) {
    std::unordered_map<std::string, std::string> out;
    Cursor c{locres, 0};
    const u8* magic = c.Take(16);
    const u8 version = c.Get<u8>();
    if (!magic || std::memcmp(magic, Magic, 16) != 0 || version < 2 || version > 3)
        return out;
    const auto strings_at = c.Get<std::int64_t>();
    if (version >= 3)
        c.Get<u32>(); // entries
    // the wanted keys by their string's index (keys of the same text share one)
    std::unordered_map<std::int32_t, std::vector<std::string>> wanted;
    const u32 namespaces = c.Get<u32>();
    for (u32 i = 0; c.ok && i < namespaces; ++i) {
        c.Get<u32>(); // hash
        const bool here = c.String() == ns;
        const u32 count = c.Get<u32>();
        for (u32 k = 0; c.ok && k < count; ++k) {
            c.Get<u32>();
            std::string key = c.String();
            c.Get<u32>(); // source string hash
            const auto index = c.Get<std::int32_t>();
            if (here && keys.contains(key))
                wanted[index].push_back(std::move(key));
        }
    }
    if (!c.ok || wanted.empty() || strings_at < 0 || static_cast<std::uint64_t>(strings_at) >= locres.size())
        return out;
    Cursor s{locres, static_cast<std::size_t>(strings_at)};
    const auto count = s.Get<std::int32_t>();
    std::size_t left = wanted.size();
    for (std::int32_t i = 0; s.ok && i < count && left; ++i) {
        if (const auto w = wanted.find(i); w != wanted.end()) {
            const std::string text = s.String();
            if (s.ok)
                for (const std::string& key : w->second)
                    out.emplace(key, text);
            --left;
        } else
            s.Skip();
        s.Get<std::int32_t>(); // reference count
    }
    return out;
}

} // namespace MlbUe
