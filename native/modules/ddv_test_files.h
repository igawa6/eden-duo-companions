// SPDX-License-Identifier: GPL-3.0-or-later
// Test helpers, no game data: made-up Disney Dreamlight Valley item lists, text tables and zips,
// laid out as 1.25.3 lays them out (ddv_text.h), served as a ce_unity::RangeReader.
#pragma once
#include "chained_echoes_unity.h"
#include <algorithm>
#include <cstdint>
#include <cstring>
#include <map>
#include <memory>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace ddv_test {
using Bytes = std::vector<std::uint8_t>;

inline void Le(Bytes& b, std::uint64_t v, int n) {
    for (int i = 0; i < n; ++i)
        b.push_back(static_cast<std::uint8_t>(v >> (8 * i)));
}
inline void Append(Bytes& b, std::string_view s) {
    b.insert(b.end(), s.begin(), s.end());
}
inline void Varint(Bytes& b, std::uint64_t v) {
    for (; v >= 0x80; v >>= 7)
        b.push_back(static_cast<std::uint8_t>(v | 0x80));
    b.push_back(static_cast<std::uint8_t>(v));
}
inline void Tag(Bytes& b, int field, int wire) {
    Varint(b, static_cast<std::uint64_t>(field) << 3 | static_cast<unsigned>(wire));
}
inline void Num(Bytes& b, int field, std::uint64_t v) {
    Tag(b, field, 0), Varint(b, v);
}
inline void Str(Bytes& b, int field, std::string_view s) {
    Tag(b, field, 2), Varint(b, s.size()), Append(b, s);
}
inline void Message(Bytes& b, int field, const Bytes& m) {
    Tag(b, field, 2), Varint(b, m.size()), b.insert(b.end(), m.begin(), m.end());
}

// An item list (itemlist/*.json): per record {varint, varint length, message}; in the message,
// field 1 the id, 2 the internal name, 3 the name's text key, and fields the readers skip.
struct Item {
    std::uint64_t id;
    std::string name, key; // key "" = the record has no name key
};
inline Bytes ItemList(const std::vector<Item>& items) {
    Bytes out;
    for (const auto& it : items) {
        Bytes m;
        Num(m, 1, it.id);
        Str(m, 2, it.name);
        if (!it.key.empty())
            Str(m, 3, it.key);
        Str(m, 4, "guid:0123456789abcdef");
        Num(m, 10, 1);
        Tag(m, 11, 5), Le(m, 0x3f800000, 4); // a float
        Tag(m, 12, 1), Le(m, 42, 8);         // a double
        Bytes inner;
        Num(inner, 1, 2), Str(inner, 2, "nested");
        Message(m, 20, inner);
        Num(m, 999, 451177);
        Varint(out, it.id % 1000000);
        Varint(out, m.size());
        out.insert(out.end(), m.begin(), m.end());
    }
    return out;
}
// A .locbin text table: repeated {1: key, 2: text}.
inline Bytes LocTable(const std::vector<std::pair<std::string, std::string>>& entries) {
    Bytes t;
    for (const auto& [k, v] : entries) {
        Bytes e;
        Str(e, 1, k), Str(e, 2, v);
        Message(t, 1, e);
    }
    return t;
}
// Raw deflate made of stored blocks (RFC 1951 BTYPE 00): what a zip's method 8 may hold.
inline Bytes StoredDeflate(const Bytes& plain) {
    Bytes out;
    std::size_t at = 0;
    do {
        const std::size_t n = std::min<std::size_t>(plain.size() - at, 1000);
        out.push_back(at + n == plain.size() ? 1 : 0);
        Le(out, n, 2), Le(out, ~n & 0xFFFF, 2);
        out.insert(out.end(), plain.begin() + static_cast<std::ptrdiff_t>(at),
                   plain.begin() + static_cast<std::ptrdiff_t>(at + n));
        at += n;
    } while (at < plain.size());
    return out;
}
inline Bytes Zip(const std::vector<std::pair<std::string, Bytes>>& members, bool deflate) {
    Bytes z, dir;
    for (const auto& [name, plain] : members) {
        const auto packed = deflate ? StoredDeflate(plain) : plain;
        const int method = deflate ? 8 : 0;
        const std::size_t at = z.size();
        Le(z, 0x04034b50, 4), Le(z, 20, 2), Le(z, 0, 2), Le(z, method, 2), Le(z, 0, 4), Le(z, 0, 4);
        Le(z, packed.size(), 4), Le(z, plain.size(), 4), Le(z, name.size(), 2), Le(z, 0, 2);
        Append(z, name);
        z.insert(z.end(), packed.begin(), packed.end());
        Le(dir, 0x02014b50, 4), Le(dir, 20, 2), Le(dir, 20, 2), Le(dir, 0, 2), Le(dir, method, 2);
        Le(dir, 0, 4), Le(dir, 0, 4), Le(dir, packed.size(), 4), Le(dir, plain.size(), 4);
        Le(dir, name.size(), 2), Le(dir, 0, 2), Le(dir, 0, 2), Le(dir, 0, 2), Le(dir, 0, 2), Le(dir, 0, 4);
        Le(dir, at, 4), Append(dir, name);
    }
    const std::size_t dir_at = z.size();
    z.insert(z.end(), dir.begin(), dir.end());
    Le(z, 0x06054b50, 4), Le(z, 0, 4), Le(z, members.size(), 2), Le(z, members.size(), 2);
    Le(z, dir.size(), 4), Le(z, dir_at, 4), Le(z, 0, 2);
    return z;
}
inline ce_unity::RangeReader Files(std::map<std::string, Bytes> files) {
    auto shared = std::make_shared<std::map<std::string, Bytes>>(std::move(files));
    ce_unity::RangeReader r;
    r.size = [shared](std::string_view p) -> std::optional<std::uint64_t> {
        const auto it = shared->find(std::string{p});
        if (it == shared->end())
            return std::nullopt;
        return it->second.size();
    };
    r.read = [shared](std::string_view p, std::uint64_t at, std::uint8_t* out, std::size_t n) {
        const auto it = shared->find(std::string{p});
        if (it == shared->end() || at > it->second.size() || n > it->second.size() - at)
            return false;
        std::memcpy(out, it->second.data() + at, n);
        return true;
    };
    return r;
}
inline Bytes V(std::string_view s) {
    return {s.begin(), s.end()};
}
} // namespace ddv_test
