// SPDX-License-Identifier: GPL-3.0-or-later
#include <cmath>
#include <cstring>

#include "dqmww_check.h"
#include "dqmww_picture.h"

using namespace dqmww;
namespace {
Cells with(std::initializer_list<std::pair<int, int>> on) { Cells c(kCells * kCells); for (auto [x, y] : on) c[std::size_t(y * kCells + x)] = true; return c; }

void KnowsTheLayoutFromTheSize() {
    CHECK(BlockHeight(342, 342, 0x1ce400) == 1u);              // the area picture, 2048 x 2048
    CHECK(BlockHeight(16, 16, 0x1000) == 2u);                  // a 96 x 96 pin: one and two gobs take the same room, the console picks two
    CHECK(BlockHeight(8, 8, 0x400) == 1u);                     // a 48 x 48 pin
    CHECK(!BlockHeight(342, 342, 0x1000) && !BlockHeight(0, 8, 0x400) && !BlockHeight(9000, 9000, 0x400));
}
void PutsBlocksInOrder() {
    const u32 w = 9, h = 21; // three gobs across, three down
    for (const u32 stack : {1u, 2u, 4u}) {
        const u32 across = (w * 16 + 63) / 64, rows = (h + 8 * stack - 1) / (8 * stack) * 8 * stack; std::vector<u8> tiled(std::size_t{across} * 64 * rows);
        for (u32 y = 0; y < h; ++y) for (u32 x = 0; x < w * 16; ++x) { // the console's own rule, byte by byte
            const u32 gob = y / (8 * stack) * across * stack + x / 64 * stack + y / 8 % stack, gx = x % 64, gy = y % 8;
            tiled[std::size_t{gob} * 512 + ((gx & 32) << 3 | (gy & 6) << 5 | (gx & 16) << 1 | (gy & 1) << 4 | (gx & 15))] = u8(y * 7 + x / 16 * 3 + x % 16); }
        const auto out = Untile(tiled, w, h, stack); CHECK(out && out->size() == std::size_t{w} * h * 16); if (!out) continue;
        bool same = true; for (u32 y = 0; y < h; ++y) for (u32 x = 0; x < w * 16; ++x) same &= (*out)[std::size_t{y} * w * 16 + x] == u8(y * 7 + x / 16 * 3 + x % 16);
        CHECK(same); tiled.resize(tiled.size() / 2); CHECK(!Untile(tiled, w, h, stack));
    }
    CHECK(!Untile({}, 1, 1, 0) && !Untile({}, 5000, 5000, 1));
}
// Stands in for the emulator's decoder: a block's first byte is its colour.
bool Flat(u32 w, u32 h, const u8* in, std::size_t n, u8* out, std::size_t m) {
    const u32 bw = (w + 5) / 6, bh = (h + 5) / 6; if (n != std::size_t{bw} * bh * 16 || m != std::size_t{w} * h * 4) return false;
    for (u32 y = 0; y < h; ++y) for (u32 x = 0; x < w; ++x) { u8* p = out + 4 * (std::size_t{y} * w + x); const u8 v = in[(std::size_t{y / 6} * bw + x / 6) * 16]; p[0] = p[1] = p[2] = v; p[3] = v ? 255 : 0; }
    return true;
}
std::vector<u8> Tiled(u32 bw, u32 bh, u32 stack, const std::function<u8(u32, u32)>& colour) { // the inverse of Untile, by asking it where each block goes
    const u32 rows = (bh + 8 * stack - 1) / (8 * stack) * 8 * stack, across = (bw * 16 + 63) / 64; std::vector<u8> t(std::size_t{across} * 64 * rows);
    for (u32 y = 0; y < bh; ++y) for (u32 x = 0; x < bw; ++x) { const u32 xb = x * 16, gob = y / (8 * stack) * across * stack + xb / 64 * stack + y / 8 % stack; t[std::size_t{gob} * 512 + ((xb & 32) << 3 | (y & 6) << 5 | (xb & 16) << 1 | (y & 1) << 4)] = colour(x, y); }
    return t;
}
void DecodesInStrips() {
    const u32 side = 1500, blocks = 250; const auto colour = [](u32 x, u32 y) { return u8(1 + (x * 3 + y * 5) % 250); }; const auto t = Tiled(blocks, blocks, 16, colour); // the layout the console picks for this size
    int calls = 0; const Decoder d = [&](u32 w, u32 h, const u8* in, std::size_t n, u8* out, std::size_t m) { ++calls; return Flat(w, h, in, n, out, m); };
    const auto a = DecodePicture(d, t, side, side); CHECK(a && a->width == side && a->height == side && calls > 1); if (!a) return;
    bool same = true; for (u32 y = 0; y < side; y += 7) for (u32 x = 0; x < side; x += 7) same &= a->rgba[4 * (std::size_t{y} * side + x)] == colour(x / 6, y / 6); CHECK(same);
    const auto b = DecodePicture(d, t, side, side, 800); CHECK(b && b->width == 750 && b->height == 750); if (b) CHECK(b->rgba[4 * (std::size_t{300} * 750 + 301)] == colour(100, 100) && b->rgba.size() == 750u * 750 * 4);
    CHECK(!DecodePicture([](auto...) { return false; }, t, side, side)); CHECK(!DecodePicture(d, std::span(t).first(5000), side, side)); CHECK(!DecodePicture(d, t, 0, 10));
}
void UncoversRoundTheWalkedSquares() {
    const Cells c = with({{50, 50}}); const float middle = .505f;
    CHECK(Visible(c, 6, middle, middle) == 1.f && Visible(c, 6, middle + .042f, middle) == 1.f); CHECK(Visible(c, 6, middle + .052f, middle) == 0.f && Visible(c, 6, middle, middle - .052f) == 0.f); // the game's soft brush shows 84 % of its radius
    const float edge = Visible(c, 6, middle + .047f, middle); CHECK(edge > 0 && edge < 1);
    CHECK(Visible({}, 0, .1f, .9f) == 1.f); CHECK(Visible(with({}), 6, .5f, .5f) == 0.f); CHECK(Visible(c, 200, .01f, .01f) == 1.f);
}
void TileKeysKeepWhatMatters() {
    const Cells c = with({{2, 3}, {30, 40}, {99, 99}}); const std::string k = WriteTile(7, 5, 5.952f, c); CHECK(k.starts_with("7/5/595/") && k.size() < 300); // tile 5 covers squares 25..49
    const auto r = ReadTile(k); CHECK(r && r->generation == 7 && r->tile == 5 && std::abs(r->reach - 5.95f) < .001f && r->cells.size() == 10000); if (r) CHECK(r->cells[4030] && !r->cells[302] && !r->cells[9999]);
    CHECK(WriteTile(3, 15, 0, {}) == "3/15"); const auto plain = ReadTile("3/15"); CHECK(plain && plain->tile == 15 && plain->cells.empty());
    Cells far = c; far[std::size_t{99 * 100}] = true; CHECK(WriteTile(7, 5, 5.952f, far) == k); far[3520] = true; CHECK(WriteTile(7, 5, 5.952f, far) != k); // only squares that can reach the tile change its picture
    for (const char* bad : {"", "1", "x/2", "1/16", "1/-1", "1/2/", "1/2/595", "1/2/595/A", "1/2/595/AAAA*", "1/2/3/4/5", "-1/2", "1/2/99999999/A"}) CHECK(!ReadTile(bad));
    Cells all(10000, true); CHECK(WriteTile(123456, 15, 66.7f, all).size() < 2000);
    CHECK(TileSeen(5, 5.95f, c) && !TileSeen(3, 5.95f, c) && TileSeen(3, 0, {}) && TileSeen(4, 5.95f, with({{28, 40}})) && !TileSeen(4, 2.f, with({{28, 40}})));
}
Image Plain(u32 n) { Image i{n, n, std::vector<u8>(std::size_t{n} * n * 4)}; for (u32 y = 0; y < n; ++y) for (u32 x = 0; x < n; ++x) { u8* p = &i.rgba[4 * (std::size_t{y} * n + x)]; p[0] = u8(x / 8); p[1] = u8(y / 8); p[2] = 9; p[3] = 255; } return i; }
void CutsTilesThatFitTogether() {
    const Image m = Plain(1024); Image t = CutTile(m, *ReadTile("1/6")); CHECK(t.width == 256 && t.height == 256 && t.rgba[0] == 64 && t.rgba[1] == 32 && t.rgba[3] == 255);
    const Cells c = with({{24, 24}, {25, 26}, {40, 20}}); std::vector<Image> four; for (int i : {0, 1, 4, 5}) four.push_back(CutTile(m, *ReadTile(WriteTile(1, i, 6, c))));
    bool same = true, hidden = false, shown = false; const float reach = 6;
    for (u32 y = 180; y < 330; y += 3) for (u32 x = 180; x < 330; x += 3) { const Image& q = four[(y / 256) * 2 + x / 256]; const u8 a = q.rgba[4 * (std::size_t{y % 256} * 256 + x % 256) + 3]; const float v = Visible(c, reach, (float(x) + .5f) / 1024, (float(y) + .5f) / 1024); same &= std::abs(float(a) / 255 - v) < .2f; hidden |= a == 0; shown |= a == 255; }
    CHECK(same && hidden && shown); // also across the seams
    bool clean = true; for (const Image& q : four) for (std::size_t i = 0; i < q.rgba.size(); i += 4) clean &= q.rgba[i + 3] != 0 || (!q.rgba[i] && !q.rgba[i + 1] && !q.rgba[i + 2]); CHECK(clean); // hidden ground leaves no colour behind
}
void PicksAGoodView() {
    Image m{400, 400, std::vector<u8>(400 * 400 * 4)}; CHECK(ContentOf(m) == Box{}); for (u32 y = 100; y < 300; ++y) for (u32 x = 160; x < 240; ++x) m.rgba[4 * (std::size_t{y} * 400 + x) + 3] = 255;
    const Box b = ContentOf(m); CHECK(std::abs(b.x0 - .4f) < .01f && std::abs(b.x1 - .6f) < .01f && std::abs(b.y0 - .25f) < .01f && std::abs(b.y1 - .75f) < .01f); CHECK(ViewOf({}, 0, b) == b);
    const Box v = ViewOf(with({{80, 80}, {84, 88}}), 6, {}); CHECK(v.x0 < .75f && v.x1 > .895f && v.y0 < .75f && v.y1 > .935f && v.x1 - v.x0 >= .319f && v.x1 <= 1 && v.y1 <= 1);
    const Box corner = ViewOf(with({{0, 99}}), 6, {}); CHECK(corner.x0 == 0 && corner.y1 == 1 && corner.x1 >= .319f); CHECK(ViewOf(with({}), 6, b) == b);
    const Box inside = ViewOf(with({{50, 50}}), 6, b); CHECK(inside.x0 >= b.x0 && inside.x1 <= b.x1 && inside.y0 >= b.y0 && inside.y1 <= b.y1);
}
} // namespace
int main() {
    KnowsTheLayoutFromTheSize(); PutsBlocksInOrder(); DecodesInStrips(); UncoversRoundTheWalkedSquares(); TileKeysKeepWhatMatters(); CutsTilesThatFitTogether(); PicksAGoodView();
    std::printf(failures ? "picture: %d FAILED\n" : "picture: ok\n", failures); return failures != 0;
}
