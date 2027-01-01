// SPDX-License-Identifier: GPL-3.0-or-later
#include "dqmdp_bundle.h"

#include <algorithm>
#include <cstring>

namespace dqmdp {
namespace {
constexpr u64 kMaxFile = 32u << 20;

u64 Be(const u8* p, int n) {
    u64 v = 0;
    while (n--)
        v = v << 8 | *p++;
    return v;
}
bool Unpack(u32 kind, std::span<const u8> in, std::span<u8> out) {
    if (kind == 0) {
        if (in.size() != out.size())
            return false;
        std::copy(in.begin(), in.end(), out.begin());
        return true;
    }
    return (kind == 2 || kind == 3) && Lz4Decode(in, out);
}
} // namespace

bool Lz4Decode(std::span<const u8> in, std::span<u8> out) {
    std::size_t i = 0, o = 0;
    const auto length = [&](std::size_t n, bool* ok) {
        if (n == 15) {
            u8 more = 255;
            while (more == 255) {
                if (i >= in.size()) {
                    *ok = false;
                    return n;
                }
                more = in[i++];
                n += more;
            }
        }
        return n;
    };
    while (i < in.size()) {
        const u8 token = in[i++];
        bool ok = true;
        const std::size_t literals = length(token >> 4, &ok);
        if (!ok || literals > in.size() - i || literals > out.size() - o)
            return false;
        std::copy_n(in.begin() + static_cast<std::ptrdiff_t>(i), literals, out.begin() + static_cast<std::ptrdiff_t>(o));
        i += literals;
        o += literals;
        if (i == in.size())
            break; // the last sequence has no copy
        if (in.size() - i < 2)
            return false;
        const std::size_t back = in[i] | in[i + 1] << 8;
        i += 2;
        const std::size_t copy = length(token & 15, &ok) + 4;
        if (!ok || !back || back > o || copy > out.size() - o)
            return false;
        for (std::size_t n = 0; n < copy; ++n, ++o)
            out[o] = out[o - back]; // may overlap itself
    }
    return o == out.size();
}

std::optional<std::vector<u8>> ReadBundleRange(const RomfsRead& read, const char* path, u64 at, u64 size, std::string* why) {
    const auto fail = [&](const char* reason) {
        if (why)
            *why = reason;
        return std::nullopt;
    };
    u8 head[128]{};
    if (!read(path, 0, head, sizeof head))
        return fail("the map file cannot be read");
    if (std::memcmp(head, "UnityFS", 8) != 0)
        return fail("the map file is not a UnityFS archive");
    std::size_t p = 8;
    const u64 version = Be(head + p, 4);
    p += 4;
    for (int text = 0; text < 2; ++text) { // two version texts
        while (p < sizeof head && head[p])
            ++p;
        ++p;
    }
    if (p + 20 > sizeof head)
        return fail("the map file has an unknown header");
    const u64 file = Be(head + p, 8), packed = Be(head + p + 8, 4), plain = Be(head + p + 12, 4), flags = Be(head + p + 16, 4);
    p += 20;
    if (version >= 7)
        p = (p + 15) & ~std::size_t{15};
    if (file > kMaxFile || packed > file || plain > (1u << 20) || plain < 20 || size > kMaxFile || at > kMaxFile)
        return fail("the map file has impossible sizes");
    const bool at_end = flags & 0x80;
    std::vector<u8> zlist(packed), list(plain);
    if (!read(path, at_end ? file - packed : p, zlist.data(), packed) || !Unpack(flags & 0x3f, zlist, list))
        return fail("the map file's block list is damaged");
    u64 pos = at_end ? p : p + packed;
    if (flags & 0x200)
        pos = (pos + 15) & ~u64{15};
    const u64 blocks = Be(list.data() + 16, 4);
    if (blocks > (plain - 20) / 10)
        return fail("the map file's block list is damaged");
    std::vector<u8> out(size), in, block;
    u64 start = 0, done = 0;
    for (u64 b = 0; b < blocks && done < size; ++b) {
        const u8* e = list.data() + 20 + 10 * b;
        const u64 raw = Be(e, 4), z = Be(e + 4, 4);
        if (raw > kMaxFile || z > file || pos > file || z > file - pos)
            return fail("the map file's block list is damaged");
        const u64 from = std::max(at, start), to = std::min(at + size, start + raw);
        if (from < to) {
            in.resize(z);
            block.resize(raw);
            if (!read(path, pos, in.data(), z) || !Unpack(static_cast<u32>(Be(e + 8, 2)) & 0x3f, in, block))
                return fail("a block of the map file is damaged");
            std::copy(block.begin() + static_cast<std::ptrdiff_t>(from - start), block.begin() + static_cast<std::ptrdiff_t>(to - start),
                      out.begin() + static_cast<std::ptrdiff_t>(from - at));
            done += to - from;
        }
        start += raw;
        pos += z;
    }
    if (done != size)
        return fail("the picture lies outside the map file");
    return out;
}

std::optional<std::vector<u8>> Untile(std::span<const u8> in, u32 wide, u32 high, u32 block_height) {
    if (!wide || !high || !block_height || wide > 1024 || high > 1024 || block_height > 32)
        return std::nullopt;
    const u32 gobs_wide = (wide * 16 + 63) / 64, tall = 8 * block_height;
    std::vector<u8> out(std::size_t{wide} * high * 16);
    for (u32 y = 0; y < high; ++y)
        for (u32 x = 0; x < wide; ++x) {
            const u32 xb = x * 16;
            const std::size_t gob = std::size_t{y / tall} * gobs_wide * block_height + std::size_t{xb / 64} * block_height + (y % tall) / 8;
            const std::size_t from = gob * 512 + (xb % 64) / 32 * 256 + (y % 8) / 2 * 64 + (xb % 32) / 16 * 32 + (y % 2) * 16;
            if (from + 16 > in.size())
                return std::nullopt;
            std::memcpy(out.data() + (std::size_t{y} * wide + x) * 16, in.data() + from, 16);
        }
    return out;
}
} // namespace dqmdp
