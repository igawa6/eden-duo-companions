// SPDX-License-Identifier: GPL-3.0-or-later
// The Witcher 3 companion: the romfs readers (bundles, texture caches, map tiles) on made-up
// files built here. No game data.
#include "w3_files.h"
#include <cassert>
#include <cstdio>
#include <cstring>
#include <map>
#include <string>
#include <vector>

namespace {
using Bytes = std::vector<std::uint8_t>;

void Put32(Bytes& b, std::size_t at, std::uint32_t v) {
    if (b.size() < at + 4)
        b.resize(at + 4);
    for (int i = 0; i < 4; ++i)
        b[at + i] = static_cast<std::uint8_t>(v >> (8 * i));
}
void Add32(Bytes& b, std::uint32_t v) {
    Put32(b, b.size(), v);
}
void AddBytes(Bytes& b, const void* p, std::size_t n) {
    const auto* c = static_cast<const std::uint8_t*>(p);
    b.insert(b.end(), c, c + n);
}

struct Files {
    std::map<std::string, Bytes> files;
    w3::Romfs Romfs() {
        w3::Romfs r;
        r.size = [this](std::string_view p) -> std::optional<std::uint64_t> {
            const auto it = files.find(std::string{p});
            if (it == files.end())
                return std::nullopt;
            return it->second.size();
        };
        r.read = [this](std::string_view p, std::uint64_t off, std::uint8_t* out, std::size_t n) {
            const auto it = files.find(std::string{p});
            if (it == files.end() || off + n > it->second.size())
                return false;
            std::memcpy(out, it->second.data() + off, n);
            return true;
        };
        return r;
    }
};

// A POTATO70 bundle: 0x20-byte header, then 0x140-byte entries, then the data.
Bytes MakeBundle(const std::vector<std::pair<std::string, std::pair<Bytes, std::uint32_t>>>& items,
                 const std::vector<std::uint32_t>& sizes) {
    Bytes b(0x20, 0);
    std::memcpy(b.data(), "POTATO70", 8);
    const std::uint32_t table = static_cast<std::uint32_t>(items.size() * 0x140);
    Put32(b, 16, table);
    b.resize(0x20 + table, 0);
    std::uint32_t at = 0x20 + table;
    for (std::size_t i = 0; i < items.size(); ++i) {
        const std::size_t e = 0x20 + i * 0x140;
        std::memcpy(b.data() + e, items[i].first.data(), items[i].first.size());
        Put32(b, e + 0x114, sizes[i]);
        Put32(b, e + 0x118, static_cast<std::uint32_t>(items[i].second.first.size()));
        Put32(b, e + 0x11c, at);
        Put32(b, e + 0x13c, items[i].second.second);
        at += static_cast<std::uint32_t>(items[i].second.first.size());
    }
    for (const auto& it : items)
        AddBytes(b, it.second.first.data(), it.second.first.size());
    return b;
}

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

// A texture.cache: data pages, then the name table, the 52-byte entries and a 32-byte footer.
Bytes MakeCache(const std::vector<std::pair<std::string, Bytes>>& items, std::uint32_t w,
                std::uint32_t h, std::uint32_t unpacked) {
    Bytes b;
    std::vector<std::uint32_t> pages;
    for (const auto& it : items) {
        b.resize((b.size() + 4095) / 4096 * 4096, 0);
        pages.push_back(static_cast<std::uint32_t>(b.size() / 4096));
        AddBytes(b, it.second.data(), it.second.size());
    }
    Bytes names;
    std::vector<std::uint32_t> name_at;
    for (const auto& it : items) {
        name_at.push_back(static_cast<std::uint32_t>(names.size()));
        AddBytes(names, it.first.c_str(), it.first.size() + 1);
    }
    AddBytes(b, names.data(), names.size());
    for (std::size_t i = 0; i < items.size(); ++i) {
        Add32(b, 0x1234 + static_cast<std::uint32_t>(i)); // hash
        Add32(b, name_at[i]);
        Add32(b, pages[i]);
        Add32(b, static_cast<std::uint32_t>(items[i].second.size()));
        Add32(b, unpacked);
        Add32(b, 512);
        Add32(b, w | (h << 16));
        Add32(b, 0x00010001);
        for (int k = 0; k < 5; ++k)
            Add32(b, 0);
    }
    Add32(b, 0); // crc
    Add32(b, 0);
    Add32(b, static_cast<std::uint32_t>(b.size() / 4096));
    Add32(b, static_cast<std::uint32_t>(items.size()));
    Add32(b, static_cast<std::uint32_t>(names.size()));
    Add32(b, 0);
    AddBytes(b, "HCXT", 4);
    Add32(b, 6);
    return b;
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
