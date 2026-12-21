// SPDX-License-Identifier: GPL-3.0-or-later
// The Witcher 3 companion: the map pictures and the per-hub index, from made-up files and a
// made-up ASTC decoder that paints each 6x6 block with its first three bytes. No game data.
#include "w3_art.h"
#include "w3_test_files.h"
#include "za_sha256.h"
#include <cassert>
#include <cstdio>

namespace {
using namespace w3test;

// A block-linear image of bw x bh 16-byte blocks; block (x, y) starts with `paint(x, y)`.
template <typename Paint>
Bytes Swizzled(std::uint32_t bw, std::uint32_t bh, Paint paint) {
    const std::uint32_t gobs = w3::BlockHeightFor(bh);
    const std::size_t size = w3::SwizzledSize(bw, bh, gobs);
    // where each linear block lands: deswizzle a picture of slot numbers
    Bytes slots(size, 0);
    for (std::size_t s = 0; s < size / 16; ++s)
        Put32(slots, s * 16, static_cast<std::uint32_t>(s));
    const Bytes lin = w3::Deswizzle(slots, bw, bh, gobs);
    Bytes out(size, 0);
    for (std::uint32_t y = 0; y < bh; ++y)
        for (std::uint32_t x = 0; x < bw; ++x) {
            const std::size_t i = (static_cast<std::size_t>(y) * bw + x) * 16;
            const std::uint32_t slot = lin[i] | lin[i + 1] << 8 | lin[i + 2] << 16 | lin[i + 3] << 24;
            const std::array<std::uint8_t, 3> c = paint(x, y);
            std::memcpy(out.data() + slot * 16, c.data(), 3);
        }
    return out;
}

bool FakeDecode(const std::uint8_t* blocks, std::size_t size, std::uint32_t w, std::uint32_t h,
                std::uint32_t bw, std::uint32_t bh, std::vector<std::uint8_t>& rgba) {
    const std::uint32_t nx = (w + bw - 1) / bw, ny = (h + bh - 1) / bh;
    if (size != std::size_t{nx} * ny * 16)
        return false;
    rgba.assign(std::size_t{w} * h * 4, 0);
    for (std::uint32_t y = 0; y < h; ++y)
        for (std::uint32_t x = 0; x < w; ++x) {
            const std::uint8_t* b = blocks + (std::size_t{y / bh} * nx + x / bw) * 16;
            std::uint8_t* p = rgba.data() + (std::size_t{y} * w + x) * 4;
            p[0] = b[0], p[1] = b[1], p[2] = b[2], p[3] = 255;
        }
    return true;
}

// A 12 x 12 tile (2 x 2 blocks): block (x, y) painted (base + x, base + 10 * y, 7).
Bytes Tile(std::uint8_t base) {
    return Swizzled(2, 2, [base](std::uint32_t x, std::uint32_t y) {
        return std::array<std::uint8_t, 3>{static_cast<std::uint8_t>(base + x),
                                           static_cast<std::uint8_t>(base + 10 * y), 7};
    });
}

const char* Csv = "name;\tsize;\ta;\tb;\tc;\td;\tminLod;\tmaxLod;\r\n"
                  "none;\t0;\t0;\t0;\t0;\t0;\t0;\t0;\r\n"
                  "prolog_village;\t2000;\t0;\t0;\t0;\t0;\t1;\t3;\r\n"
                  "novigrad;\t8625;\t0;\t0;\t0;\t0;\t2;\t4;\r\n";

Files Game() {
    Files f;
    const std::string csv = Csv;
    const Bytes pins = PinsFile({{"RoadSign", 100.0f, -500.0f}, {"NoticeBoard", -250.0f, 750.0f}});
    f.files["content/content0/bundles/startup.bundle"] =
        MakeBundle({{"gameplay\\globals\\minimap_settings.csv", {Bytes(csv.begin(), csv.end()), 0}},
                    {"game\\hub_pins\\prolog_village.w2em", {pins, 0}}},
                   {static_cast<std::uint32_t>(csv.size()), static_cast<std::uint32_t>(pins.size())});
    f.files["content/content0/texture.cache"] =
        MakeCache({{"gameplay\\gui_new\\maps\\prolog_village\\level1\\tile0x0.jpg", Tile(10)},
                   {"gameplay\\gui_new\\maps\\prolog_village\\level1\\tile1x1.jpg", Tile(100)},
                   {"gameplay\\gui_new\\maps\\prolog_village\\level3\\tile5x2.jpg", Tile(200)}},
                  12, 12, 512);
    const Bytes bob_pins = PinsFile({{"Harbor", 250.0f, -1070.0f}});
    f.files["aoc:/dlc/bob/content/bundles/blob.bundle"] =
        MakeBundle({{"dlc\\bob\\data\\game\\hub_pins\\bob.w2em", {bob_pins, 0}}},
                   {static_cast<std::uint32_t>(bob_pins.size())});
    f.files["aoc:/dlc/bob/content/texture.cache"] =
        MakeCache({{"dlc\\bob\\data\\gameplay\\gui_new\\maps\\bob\\level0\\tile0x0.jpg", Tile(1)},
                   {"dlc\\bob\\data\\gameplay\\gui_new\\maps\\bob\\level2\\tile3x1.jpg", Tile(2)},
                   {"dlc\\bob\\data\\gameplay\\gui_new\\maps\\bob\\level4\\tile9x9.jpg", Tile(3)}},
                  12, 12, 512);
    return f;
}

const std::uint8_t* Px(const w3::Rgba& img, std::uint32_t x, std::uint32_t y) {
    return img.rgba.data() + (std::size_t{y} * img.width + x) * 4;
}

void IndexReadsHubsTilesAndPins() {
    Files f = Game();
    w3::Art art(f.Romfs());
    art.SetAstcDecoder(FakeDecode);
    assert(!art.Ready());
    const auto ready = art.LoadImage("module:w3:ready");
    assert(ready && ready->width == 1 && ready->height == 1 && ready->rgba.size() == 4);
    const w3::Index* index = art.Ready();
    assert(index);
    const auto* wo = index->For(*w3::HubForWorld("prolog_village.w2w"));
    assert(wo && wo->size == 2000 && wo->base_level == 1);
    assert(wo->detail_levels == std::vector<int>{3});
    assert(wo->Has(1, 0, 0) && wo->Has(1, 1, 1) && !wo->Has(1, 1, 0) && wo->Has(3, 5, 2));
    assert(!wo->Has(3, 8, 0) && !wo->Has(7, 0, 0) && !wo->Has(-1, 0, 0));
    assert(wo->pins.size() == 2 && wo->pins[1].type == "NoticeBoard");
    const auto* nov = index->For(*w3::HubForWorld("novigrad.w2w"));
    assert(nov && nov->size == 8625 && nov->base_level == 2 && nov->detail_levels.empty());
    // Toussaint: no settings row, its size is fixed; its base is the coarsest level that is at
    // least two tiles across, its pins and tiles come from the add-on
    const auto* bob = index->For(*w3::HubForWorld("bob.w2w"));
    assert(bob && bob->size == 8000 && bob->base_level == 2);
    assert(bob->detail_levels == std::vector<int>{4} && bob->Has(4, 9, 9));
    assert(bob->pins.size() == 1 && bob->pins[0].type == "Harbor");
    assert(!index->For(*w3::HubForWorld("spiral.w2w"))); // no settings row, no tiles
    assert(!index->missing);
}

void TilesDecodeAtHalfSize() {
    Files f = Game();
    w3::Art art(f.Romfs());
    assert(!art.LoadImage("module:w3:tile/prolog_village/1/0/0")); // no decoder yet
    art.SetAstcDecoder(FakeDecode);
    const auto t = art.LoadImage("module:w3:tile/prolog_village/1/0/0");
    assert(t && t->width == 6 && t->height == 6);
    assert(Px(*t, 0, 0)[0] == 10 && Px(*t, 0, 0)[1] == 10 && Px(*t, 0, 0)[3] == 255);
    assert(Px(*t, 3, 0)[0] == 11 && Px(*t, 0, 3)[1] == 20);
    assert(!art.LoadImage("module:w3:tile/prolog_village/1/1/0")); // not in the game
    assert(!art.LoadImage("module:w3:tile/nowhere/1/0/0"));
    assert(!art.LoadImage("module:w3:tile/prolog_village/1/0"));
    assert(!art.LoadImage("module:w3:tile/prolog_village/x/0/0"));
    assert(!art.LoadImage("module:w3:something"));
    const auto bob = art.LoadImage("module:w3:tile/bob/4/9/9");
    assert(bob && Px(*bob, 0, 0)[0] == 3);
}

void BaseComposesTilesNorthUp() {
    Files f = Game();
    w3::Art art(f.Romfs());
    art.SetAstcDecoder(FakeDecode);
    const auto b = art.LoadImage("module:w3:base/prolog_village");
    assert(b && b->width == w3::BaseSide && b->height == w3::BaseSide);
    // level 1: two tiles a side, 1024 px each. Tile row 0 is the south edge, so tile0x0 is the
    // bottom-left quarter and tile1x1 the top-right; a tile's own top row is its north edge.
    assert(Px(*b, 10, 1030)[0] == 10 && Px(*b, 10, 1030)[1] == 10);
    assert(Px(*b, 10, 2040)[1] == 20);
    assert(Px(*b, 1030, 10)[0] == 100 && Px(*b, 2040, 10)[0] == 101);
    assert(Px(*b, 1030, 1030)[3] == 0 && Px(*b, 10, 10)[3] == 0); // no tile there
    assert(!art.LoadImage("module:w3:base/spiral"));
}

void IconsCutFromTheAtlas() {
    // a made-up panel: two atlases the real ones' sizes, block (x, y) painted (x, y, atlas)
    Bytes file(64, 0x55);
    w3::SwfPin pin{};
    for (int a = 0; a < 2; ++a) {
        const std::uint32_t w = 1024, h = a == 0 ? 1024 : 780;
        const Bytes atlas = Swizzled((w + 5) / 6, (h + 5) / 6, [a](std::uint32_t x, std::uint32_t y) {
            return std::array<std::uint8_t, 3>{static_cast<std::uint8_t>(x), static_cast<std::uint8_t>(y),
                                               static_cast<std::uint8_t>(a)};
        });
        pin.atlases[a] = {file.size(), w, h, static_cast<std::uint32_t>(atlas.size())};
        AddBytes(file, atlas.data(), atlas.size());
    }
    za::crypto::Sha256 sha;
    sha.Update(file.data(), file.size());
    sha.Final(pin.sha256.data());
    Files f = Game();
    f.files["content/content0/bundles/r4gui.bundle"] =
        MakeBundle({{std::string(w3::WorldmapFile), {file, 0}}}, {static_cast<std::uint32_t>(file.size())});
    w3::Art art(f.Romfs(), pin);
    art.SetAstcDecoder(FakeDecode);
    // RoadSign: atlas 1, (64, 528) - (116, 592), 52 x 64, centred in a 64 x 64 square (map
    // markers are drawn square)
    const auto road = art.LoadImage("module:w3:icon/RoadSign");
    assert(road && road->width == 64 && road->height == 64);
    assert(Px(*road, 0, 0)[3] == 0 && Px(*road, 63, 63)[3] == 0);
    assert(Px(*road, 6, 0)[0] == 64 / 6 && Px(*road, 6, 0)[1] == 528 / 6 && Px(*road, 6, 0)[2] == 1);
    assert(Px(*road, 57, 63)[0] == 115 / 6 && Px(*road, 57, 63)[1] == 591 / 6);
    // BossAndTreasure: atlas 0, (816, 827) - (862, 893), 46 x 66
    const auto boss = art.LoadImage("module:w3:icon/BossAndTreasure");
    assert(boss && boss->width == 66 && Px(*boss, 10, 0)[2] == 0 && Px(*boss, 10, 0)[0] == 816 / 6);
    // Entrance reaches the atlas's last row (y1 = 1024)
    assert(art.LoadImage("module:w3:icon/Entrance"));
    assert(!art.LoadImage("module:w3:icon/NoSuchPin"));
    // another file: no icons, never wrong ones
    f.files["content/content0/bundles/r4gui.bundle"][0x20 + 0x140 + 3] ^= 1;
    w3::Art other(f.Romfs(), pin);
    other.SetAstcDecoder(FakeDecode);
    assert(!other.LoadImage("module:w3:icon/RoadSign"));
}

void ResizeAveragesAndStretches() {
    w3::Rgba img{2, 2, {0, 0, 0, 255, 200, 0, 0, 255, 0, 100, 0, 255, 0, 0, 40, 255}};
    const auto one = w3::Resize(img, 1, 1);
    assert(one.width == 1 && one.rgba[0] == 50 && one.rgba[1] == 25 && one.rgba[2] == 10 && one.rgba[3] == 255);
    const auto big = w3::Resize(img, 4, 4);
    assert(big.width == 4 && Px(big, 3, 0)[0] == 200 && Px(big, 0, 3)[1] == 100 && Px(big, 3, 3)[2] == 40);
}
} // namespace

int main() {
    IndexReadsHubsTilesAndPins();
    TilesDecodeAtHalfSize();
    BaseComposesTilesNorthUp();
    IconsCutFromTheAtlas();
    ResizeAveragesAndStretches();
    std::puts("w3_art: all passed");
    return 0;
}
