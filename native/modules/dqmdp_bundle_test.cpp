// SPDX-License-Identifier: GPL-3.0-or-later
// Host tests for dqmdp_bundle: LZ4, the UnityFS archive and the console's picture order. All data here is made up.
#include <cstdio>
#include <cstring>

#include "dqmdp_bundle.h"

using namespace dqmdp;
static int failures = 0;
#define CHECK(c) do { if (!(c)) { std::printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #c); ++failures; } } while (0)
using Bytes = std::vector<u8>;

namespace {
Bytes Unpack(const Bytes& in, std::size_t n, bool* ok) { Bytes out(n); *ok = Lz4Decode(in, out); return out; }
void Be(Bytes& b, u64 v, int n) { while (n--) b.push_back(static_cast<u8>(v >> (8 * n))); }
/// Stores bytes as one LZ4 sequence of literals.
Bytes Literals(const Bytes& d) {
    Bytes o; const std::size_t n = d.size();
    o.push_back(static_cast<u8>((n < 15 ? n : 15) << 4));
    if (n >= 15) { std::size_t r = n - 15; for (; r >= 255; r -= 255) o.push_back(255); o.push_back(static_cast<u8>(r)); }
    o.insert(o.end(), d.begin(), d.end());
    return o;
}
/// A version 8 archive: header, block list (at the end or after the header), 1000-byte blocks, every other one packed.
Bytes Archive(const Bytes& data, bool list_at_end) {
    Bytes list(16), body; const std::size_t blocks = (data.size() + 999) / 1000;
    Be(list, blocks, 4);
    for (std::size_t i = 0; i < blocks; ++i) {
        const Bytes raw(data.begin() + i * 1000, data.begin() + std::min(data.size(), (i + 1) * 1000)), z = i % 2 ? raw : Literals(raw);
        Be(list, raw.size(), 4); Be(list, z.size(), 4); Be(list, i % 2 ? 0 : 3, 2);
        body.insert(body.end(), z.begin(), z.end());
    }
    Be(list, 0, 4); // no directory entries needed
    const Bytes zl = Literals(list);
    Bytes a; for (const char* s : {"UnityFS", "", "", ""}) { if (*s) { a.insert(a.end(), s, s + 8); Be(a, 8, 4); a.insert(a.end(), {'5', 0, '6', 0}); break; } }
    const std::size_t sized = a.size(); Be(a, 0, 8); Be(a, zl.size(), 4); Be(a, list.size(), 4); Be(a, 0x43u | (list_at_end ? 0x80u : 0u) | 0x200u, 4);
    while (a.size() % 16) a.push_back(0);
    if (!list_at_end) { a.insert(a.end(), zl.begin(), zl.end()); while (a.size() % 16) a.push_back(0); }
    a.insert(a.end(), body.begin(), body.end());
    if (list_at_end) a.insert(a.end(), zl.begin(), zl.end());
    for (int i = 0; i < 8; ++i) a[sized + i] = static_cast<u8>(static_cast<u64>(a.size()) >> (8 * (7 - i)));
    return a;
}
RomfsRead Reader(const Bytes& file) {
    return [&file](const char* path, u64 at, void* out, std::size_t n) {
        if (std::strcmp(path, "/a") || at > file.size() || n > file.size() - at) return false;
        std::memcpy(out, file.data() + at, n); return true;
    };
}

void LiteralsAndOverlappingCopy() {
    bool ok; // "abc", then 9 more bytes from 3 back, then the literal "!"
    CHECK(Unpack({0x35, 'a', 'b', 'c', 3, 0, 0x10, '!'}, 13, &ok) == Bytes({'a','b','c','a','b','c','a','b','c','a','b','c','!'}) && ok);
}
void BrokenLz4IsRefused() {
    bool ok;
    Unpack({0x35, 'a', 'b', 'c', 4, 0, 0x10, '!'}, 13, &ok); CHECK(!ok); // copies from before the start
    Unpack({0x35, 'a', 'b'}, 13, &ok); CHECK(!ok);                       // literals run out
    Unpack({0x30, 'a', 'b', 'c'}, 2, &ok); CHECK(!ok);                   // more than fits
    Unpack({0x30, 'a', 'b', 'c'}, 4, &ok); CHECK(!ok);                   // less than asked
    Unpack({0xf0, 255, 255}, 9, &ok); CHECK(!ok);                        // length never ends
}
void RangeAcrossBlocks() {
    Bytes data(3456); for (std::size_t i = 0; i < data.size(); ++i) data[i] = static_cast<u8>(i * 7 + i / 256);
    for (bool end : {false, true}) {
        const Bytes file = Archive(data, end); std::string why;
        const auto r = ReadBundleRange(Reader(file), "/a", 900, 1500, &why);
        CHECK(r && *r == Bytes(data.begin() + 900, data.begin() + 2400)); if (!r) std::printf("  %s\n", why.c_str());
        const auto last = ReadBundleRange(Reader(file), "/a", 3400, 56); CHECK(last && last->back() == data.back());
        CHECK(!ReadBundleRange(Reader(file), "/a", 3400, 57, &why) && !why.empty());
    }
}
void NotAnArchive() {
    std::string why; const Bytes junk(400, 'x');
    CHECK(!ReadBundleRange(Reader(junk), "/a", 0, 10, &why) && !why.empty());
    CHECK(!ReadBundleRange(Reader(junk), "/missing", 0, 10, &why));
    Bytes cut = Archive(Bytes(3000, 5), true); cut.resize(cut.size() / 2); CHECK(!ReadBundleRange(Reader(cut), "/a", 0, 10, &why));
}
void UntilePutsBlocksInRowOrder() {
    // 9 blocks wide = 3 gobs, 20 rows, 2 gobs per block: place every block by the hardware's rule and expect row order back.
    const u32 W = 9, H = 20, BH = 2; Bytes in(3 * 64 * 8 * BH * 2);
    for (u32 y = 0; y < H; ++y) for (u32 x = 0; x < W; ++x) {
        const u32 xb = x * 16, gob = (y / 16) * 3 * BH + (xb / 64) * BH + (y % 16) / 8, in_gob = ((xb % 64) / 32) * 256 + ((y % 8) / 2) * 64 + ((xb % 32) / 16) * 32 + (y % 2) * 16;
        in[gob * 512 + in_gob] = static_cast<u8>(y * W + x + 1);
    }
    const auto out = Untile(in, W, H, BH); CHECK(out && out->size() == W * H * 16);
    if (out) for (u32 i = 0; i < W * H; ++i) if ((*out)[i * 16] != i + 1) { CHECK(!"block in the wrong place"); break; }
    in.resize(in.size() - 1024); CHECK(!Untile(in, W, H, BH));
}
} // namespace

int main() {
    LiteralsAndOverlappingCopy(); BrokenLz4IsRefused(); RangeAcrossBlocks(); NotAnArchive(); UntilePutsBlocksInRowOrder();
    std::printf(failures ? "bundle: %d FAILED\n" : "bundle: ok\n", failures);
    return failures != 0;
}
