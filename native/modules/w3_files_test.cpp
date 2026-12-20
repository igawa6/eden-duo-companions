// SPDX-License-Identifier: GPL-3.0-or-later
// The Witcher 3 companion: the romfs readers (bundles, texture caches, map tiles) on made-up
// files built here. No game data.
#include "w3_files.h"
#include "w3_test_files.h"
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
} // namespace

int main() {
    BundleReadsRawZstdAndOodle();
    CacheIndexKeepsMapTilesAndLaterCachesWin();
    TileBlocksUnpackAndDeswizzle();
    std::puts("w3_files: all passed");
    return 0;
}
