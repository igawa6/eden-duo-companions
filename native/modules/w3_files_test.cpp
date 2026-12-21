// SPDX-License-Identifier: GPL-3.0-or-later
// The Witcher 3 companion: the romfs readers (bundles, texture caches, map tiles) on made-up
// files built here. No game data.
#include "w3_files.h"
#include "w3_test_files.h"
#include <algorithm>
#include <cassert>
#include <cstdio>
#include <cstring>
#include <map>
#include <string>
#include <vector>

namespace {
using namespace w3test;

void BundleReadsRawZstdAndOodle() {
    const Bytes raw{'a', ';', 'b'};
    // a zstd frame: single segment, 1-byte content size, one raw last block of 5 bytes
    const Bytes zst{0x28, 0xb5, 0x2f, 0xfd, 0x20, 0x05, 0x29, 0x00, 0x00, 'h', 'e', 'l', 'l', 'o'};
    // an Oodle Kraken stream holding one uncompressed chunk (header 0x4C, decoder 6)
    const Bytes ood{0x4c, 0x06, 'w', 'o', 'l', 'f'};
    Files f;
    f.files["content/content0/bundles/x.bundle"] =
        MakeBundle({{"gameplay\\a.csv", {raw, 0}}, {"game\\z.w2em", {zst, 7}}, {"dlc\\o.w2em", {ood, 8}}},
                   {3, 5, 4});
    const auto romfs = f.Romfs();
    const auto list = w3::ListBundle(romfs, "content/content0/bundles/x.bundle");
    assert(list.size() == 3);
    assert(list[1].name == "game\\z.w2em" && list[1].size == 5 && list[1].comp == 7);
    const auto a = w3::ReadBundleFile(romfs, "content/content0/bundles/x.bundle", "gameplay\\a.csv");
    assert(a && *a == raw);
    const auto z = w3::ReadBundleFile(romfs, "content/content0/bundles/x.bundle", "game\\z.w2em");
    assert(z && std::string(z->begin(), z->end()) == "hello");
    const auto o = w3::ReadBundleFile(romfs, "content/content0/bundles/x.bundle", "dlc\\o.w2em");
    assert(o && std::string(o->begin(), o->end()) == "wolf");
    assert(!w3::ReadBundleFile(romfs, "content/content0/bundles/x.bundle", "missing"));
    assert(!w3::ReadBundleFile(romfs, "content/nope.bundle", "game\\z.w2em"));
    assert(w3::ListBundle(romfs, "content/nope.bundle").empty());
}

void CacheIndexKeepsMapTilesAndLaterCachesWin() {
    Files f;
    f.files["content/content0/texture.cache"] =
        MakeCache({{"gameplay\\gui_new\\maps\\novigrad\\level2\\tile1x1.jpg", Bytes(20, 1)},
                   {"characters\\geralt\\face.xbm", Bytes(20, 2)}},
                  1024, 1024, 704512);
    f.files["content/patch0/texture.cache"] =
        MakeCache({{"gameplay\\gui_new\\maps\\novigrad\\level2\\tile1x1.jpg", Bytes(30, 3)}}, 1024,
                  1024, 704512);
    const std::vector<std::string> caches{"content/content0/texture.cache",
                                          "content/patch0/texture.cache", "content/content9/texture.cache"};
    const auto tiles = w3::MapTiles(f.Romfs(), caches);
    assert(tiles.size() == 1);
    const auto& t = tiles.at("gameplay\\gui_new\\maps\\novigrad\\level2\\tile1x1.jpg");
    assert(t.cache == "content/patch0/texture.cache" && t.packed == 30 && t.size == 704512);
    assert(t.width == 1024 && t.height == 1024 && t.offset == 0);
}

void TileBlocksUnpackAndDeswizzle() {
    // 12x6 pixels = 2x1 ASTC 6x6 blocks, block height 1. Inside a 64 x 8 GOB the bytes go in
    // 16 x 2 pieces: x 0-15 of row 0 at offset 0, x 16-31 of row 0 at offset 32.
    Bytes swz(512, 0);
    for (int i = 0; i < 16; ++i) {
        swz[i] = 0xA0;
        swz[32 + i] = 0xB0;
    }
    const auto lin = w3::Deswizzle(swz, 2, 1, 1);
    assert(lin.size() == 32 && lin[0] == 0xA0 && lin[15] == 0xA0 && lin[16] == 0xB0);

    // a tile stored with the 10-byte header and an uncompressed Kraken chunk
    const std::uint32_t usize = 64u * 8u; // one GOB: a 1-block-tall texture has block height 1
    Bytes stream{0x4c, 0x06};
    Bytes body(usize, 0);
    for (int i = 0; i < 16; ++i)
        body[i] = 0xC0;
    AddBytes(stream, body.data(), body.size());
    Bytes stored;
    Add32(stored, static_cast<std::uint32_t>(stream.size()));
    Add32(stored, usize);
    stored.push_back(0);
    stored.push_back(0);
    AddBytes(stored, stream.data(), stream.size());
    Files f;
    f.files["content/patch0/texture.cache"] = MakeCache({{"gameplay\\gui_new\\maps\\spiral\\level2\\tile0x0.jpg", stored}}, 6, 6, usize);
    const std::vector<std::string> caches{"content/patch0/texture.cache"};
    const auto tiles = w3::MapTiles(f.Romfs(), caches);
    const auto blocks = w3::ReadTileBlocks(f.Romfs(), tiles.begin()->second);
    assert(blocks && blocks->size() == 16 && (*blocks)[0] == 0xC0 && (*blocks)[15] == 0xC0);
}

// A file that says it is `size` bytes: `head` at its start, `tail` at its end, zeros between.
struct BigFile {
    std::uint64_t size;
    Bytes head, tail;
};
// A romfs over such files that remembers the largest read it was asked for.
struct Recording {
    std::map<std::string, BigFile> files;
    std::size_t largest = 0;
    w3::Romfs Romfs() {
        w3::Romfs r;
        r.size = [this](std::string_view p) -> std::optional<std::uint64_t> {
            const auto it = files.find(std::string{p});
            if (it == files.end())
                return std::nullopt;
            return it->second.size;
        };
        r.read = [this](std::string_view p, std::uint64_t off, std::uint8_t* out, std::size_t n) {
            largest = std::max(largest, n);
            const auto it = files.find(std::string{p});
            if (it == files.end() || off + n > it->second.size)
                return false;
            const BigFile& f = it->second;
            std::memset(out, 0, n);
            for (std::uint64_t i = off; i < off + n && i < f.head.size(); ++i)
                out[i - off] = f.head[i];
            const std::uint64_t tail_at = f.size - f.tail.size();
            for (std::uint64_t i = std::max(off, tail_at); i < off + n; ++i)
                out[i - off] = f.tail[i - tail_at];
            return true;
        };
        return r;
    }
};

// A cache footer that claims `count` entries and a `names`-byte name table.
Bytes CacheFooter(std::uint32_t count, std::uint32_t names) {
    Bytes b;
    Add32(b, 0);
    Add32(b, 0);
    Add32(b, 1);
    Add32(b, count);
    Add32(b, names);
    Add32(b, 0);
    AddBytes(b, "HCXT", 4);
    Add32(b, 6);
    return b;
}

void SizesFromTheFilesNeverMakeBigReads() {
    constexpr std::uint64_t GiB = 1ull << 30;
    constexpr std::uint32_t MiB = 1u << 20;
    Recording r;
    const auto romfs = r.Romfs();

    // A range past the end of the file is refused before anything is read.
    r.files["small.bundle"] = {100, {}, {}};
    assert(!w3::ReadRange(romfs, "small.bundle", 0, 64 * MiB));
    assert(!w3::ReadRange(romfs, "small.bundle", 90, 20));
    assert(r.largest == 0);
    assert(w3::ReadRange(romfs, "small.bundle", 90, 10));

    // A bundle entry whose packed size runs past the bundle's end.
    Bytes past = MakeBundle({{"game\\a.w2em", {Bytes{'x'}, 0}}}, {1});
    Put32(past, 0x20 + 0x118, 64 * MiB);
    r.files["past.bundle"] = {past.size(), past, {}};
    r.largest = 0;
    assert(!w3::ReadBundleFile(romfs, "past.bundle", "game\\a.w2em"));
    assert(r.largest <= past.size());

    // Inside a big bundle, an entry far bigger than any file the companion reads (the largest
    // real one is the 3.4 MiB world map screen): refused before it is read.
    for (const auto [packed, size] : {std::pair{40 * MiB, 1u}, std::pair{1u, 40 * MiB}}) {
        Bytes big = MakeBundle({{"game\\a.w2em", {Bytes{'x'}, 7}}}, {1});
        Put32(big, 0x20 + 0x118, packed);
        Put32(big, 0x20 + 0x114, size);
        r.files["big.bundle"] = {GiB, big, {}};
        r.largest = 0;
        assert(!w3::ReadBundleFile(romfs, "big.bundle", "game\\a.w2em"));
        assert(r.largest <= big.size());
    }

    // Texture caches: the real ones hold at most 9,303 entries and 0.65 MiB of names.
    const std::vector<std::string> caches{"content/content0/texture.cache"};
    r.files[caches[0]] = {GiB, {}, CacheFooter(2'000'000, 16)};
    r.largest = 0;
    assert(w3::MapTiles(romfs, caches).empty());
    assert(r.largest <= 32);
    r.files[caches[0]] = {GiB, {}, CacheFooter(1, 100 * MiB)};
    r.largest = 0;
    assert(w3::MapTiles(romfs, caches).empty());
    assert(r.largest <= 32);
}
} // namespace

int main() {
    BundleReadsRawZstdAndOodle();
    CacheIndexKeepsMapTilesAndLaterCachesWin();
    TileBlocksUnpackAndDeswizzle();
    SizesFromTheFilesNeverMakeBigReads();
    std::puts("w3_files: all passed");
    return 0;
}
