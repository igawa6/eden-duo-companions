// SPDX-License-Identifier: GPL-3.0-or-later
#include "dqb2_map.h"
#include <algorithm>

namespace dqb2 {
namespace {
constexpr u32 Deep = 0x2438A8, Shallow = 0x2F7FDB, Light = 0x63B7F0, Foam = 0xBFE9FF, Unseen = 0x15143A;

struct Ground {
    u32 base, dark, light;
    char pattern; // g grass, s sand, r rough, b bricks, c cobbles, w ripples
};
constexpr Ground Grounds[26]{
    {Deep, 0x1D2E90, 0x3550CC, 'w'},      {Shallow, 0x276FC6, 0x58A2EE, 'w'},
    {Light, 0x4CA3E2, 0x9AD8FF, 'w'},     {0xB4573C, 0x944330, 0xCE7050, 'b'},
    {0x0B0A1C, 0x060612, 0x1A1838, 'r'},  {0x4DBB4C, 0x3A9C42, 0x7BDB68, 'g'},
    {0x7B45C4, 0x5F319F, 0xA06FE6, 'g'},  {0xF2603A, 0xC73F2C, 0xFFB057, 'w'},
    {0xCFC8BC, 0xAFA798, 0xE9E4DA, 'r'},  {0x786D59, 0x5E5444, 0x958A74, 'c'},
    {0xB0643A, 0x8D4C2B, 0xCB8153, 'r'},  {0xC2A55E, 0xA0864A, 0xDAC17F, 'r'},
    {0x94755A, 0x775B45, 0xAF9073, 'r'},  {0xBB9468, 0x9B7750, 0xD4B088, 'r'},
    {0x8BE05C, 0x68C34A, 0xB4F58A, 'g'},  {0xF1DDA6, 0xDCC385, 0xFCF0CB, 's'},
    {0xF1DDA6, 0xDCC385, 0xFCF0CB, 's'},  {0x6A482A, 0x50341D, 0x86603E, 'r'},
    {0xEAF2FC, 0xC9D8EC, 0xFFFFFF, 's'},  {0xCBC964, 0xABA84C, 0xE5E38B, 'g'},
    {0xE66A5F, 0xC54C47, 0xF8958A, 'b'},  {0x9DA4AE, 0x7E8591, 0xBCC3CC, 'c'},
    {0x6F8CA6, 0x556F88, 0x92AEC6, 'c'},  {0xE0D8BE, 0xBDB497, 0xF3EDDA, 'b'},
    {0xD9A13B, 0xB07D28, 0xF2C56A, 'b'},  {0x7FC0B8, 0x5E9C96, 0xA7DDD6, 'b'},
};
constexpr u16 ShoreEnd = 790;

u16 Plain(u16 kind) { // a shore square is water of one of three depths
    if (kind < 26) return kind;
    if (kind < 116) return static_cast<u16>((kind - 26) / 15 % 3);
    return static_cast<u16>(std::min((kind - 116) / 225, 2));
}
u32 Hash(int x, int y) {
    u32 h = static_cast<u32>(x) * 0x9E3779B1u ^ static_cast<u32>(y) * 0x85EBCA77u;
    h ^= h >> 15;
    h *= 0x2C1B3C6Du;
    return h ^ h >> 13;
}
// Small pictures, 8 x 8 units: . clear, d dark edge, a main, l light, t trunk
constexpr const char* TreePic[8]{"..dddd..", ".dallad.", "dallaaad", "dalaaaad", "daaaaadd", ".ddaadd.", "...tt...", "...tt..."};
constexpr const char* PalmPic[8]{".dd..dd.", "dalddlad", "daaaaaad", ".ddttdd.", ".d.tt.d.", "...tt...", "..tt....", "..tt...."};
constexpr const char* RoomPic[8]{"........", "...dd...", "..dlld..", ".dllaad.", "dllaaaad", ".taaaat.", ".tattat.", ".tattat."};
constexpr const char* HillPic[8]{"........", "...dd...", "..dlld..", "..dllad.", ".dllaad.", ".dlaaaad", "dllaaaad", "dddddddd"};
struct Inks { u32 d, a, l, t; };

struct Canvas {
    Picture& p;
    void Dot(int x, int y, u32 c) {
        if (x < 0 || y < 0 || x >= p.side || y >= p.side) return;
        u8* o = &p.rgba[(static_cast<std::size_t>(y) * p.side + x) * 4];
        o[0] = static_cast<u8>(c >> 16); o[1] = static_cast<u8>(c >> 8); o[2] = static_cast<u8>(c); o[3] = 255;
    }
    void Box(int x, int y, int w, int h, u32 c) {
        for (int j = 0; j < h; ++j) for (int i = 0; i < w; ++i) Dot(x + i, y + j, c);
    }
    void Pic(const char* const* pic, int x, int y, int px, const Inks& k) {
        for (int j = 0; j < px; ++j) for (int i = 0; i < px; ++i) {
            const char c = pic[j * 8 / px][i * 8 / px];
            if (c != '.') Dot(x + i, y + j, c == 'd' ? k.d : c == 'a' ? k.a : c == 'l' ? k.l : k.t);
        }
    }
};
} // namespace

bool IsWater(u16 kind) { return Plain(kind) <= 2; }

Tile Decode(u16 raw) {
    Tile t;
    t.seen = raw & 0x8000;
    const u16 v = raw & 0x3FFF;
    if (!v) return t; // never written: open sea
    t.kind = static_cast<u16>((v - 1) / 11);
    if (t.kind > ShoreEnd) t.kind = 0;
    switch ((v - 1) % 11) {
    case 1: t.deco = Deco::Trees; break;
    case 3: t.deco = Deco::Palms; break;
    case 6: t.deco = Deco::Room; break;
    case 7: case 8: case 9: case 10: t.deco = Deco::Hill; break;
    default: if (raw & 0x4000 && !IsWater(t.kind)) t.deco = Deco::Hill;
    }
    return t;
}

MapView FitView(const Tiles& tiles) {
    int x0 = MapSide, y0 = MapSide, x1 = -1, y1 = -1;
    for (int y = 1; y < MapSide; ++y) for (int x = 0; x < MapSide; ++x) { // the first row can hold leftovers
        const Tile t = Decode(tiles[y * MapSide + x]);
        if (t.kind == 0 && !t.seen) continue;
        if (IsWater(t.kind) && !t.seen) continue;
        x0 = std::min(x0, x); x1 = std::max(x1, x);
        y0 = std::min(y0, y); y1 = std::max(y1, y);
    }
    if (x1 < 0) return {0, 0, MapSide};
    const int side = std::clamp(std::max(x1 - x0, y1 - y0) + 1 + 12, 48, MapSide);
    return {std::clamp((x0 + x1 + 1 - side) / 2, 0, MapSide - side),
            std::clamp((y0 + y1 + 1 - side) / 2, 0, MapSide - side), side};
}

bool LooksLikeMap(const Tiles& tiles) {
    int ground = 0, odd = 0;
    for (int i = MapSide; i < MapSquares; ++i) {
        const u16 v = tiles[i] & 0x3FFF;
        if (!v) continue;
        const int kind = (v - 1) / 11, deco = (v - 1) % 11;
        odd += kind > ShoreEnd || deco == 2 || deco == 4 || deco == 5;
        ground += !IsWater(static_cast<u16>(std::min<int>(kind, ShoreEnd)));
    }
    return ground >= 40 && odd * 50 < ground;
}

Picture PaintMap(const Tiles& tiles, const MapView& v) {
    const int px = std::clamp(1536 / std::max(v.side, 1), 6, 16);
    Picture out{v.side * px, {}};
    out.rgba.resize(static_cast<std::size_t>(out.side) * out.side * 4);
    Canvas c{out};
    const auto at = [&](int x, int y) {
        return x < 0 || y < 0 || x >= MapSide || y >= MapSide ? Tile{} : Decode(tiles[y * MapSide + x]);
    };
    const int u = std::max(1, px / 8); // one "pixel" of the drawn texture
    for (int ty = 0; ty < v.side; ++ty) for (int tx = 0; tx < v.side; ++tx) {
        const int mx = v.x + tx, my = v.y + ty, X = tx * px, Y = ty * px;
        const Tile t = at(mx, my);
        if (!t.seen) {
            c.Box(X, Y, px, px, Unseen);
            if ((mx + my) % 2 == 0) c.Box(X + px / 2 - u / 2, Y + px / 2 - u / 2, u, u, 0x2C2A66);
            continue;
        }
        const Ground& g = Grounds[Plain(t.kind)];
        const u32 h = Hash(mx, my);
        c.Box(X, Y, px, px, g.base);
        switch (g.pattern) {
        case 'w':
            if (h % 3 == 0) c.Box(X + (h >> 4) % (px / 2), Y + (h >> 8) % (px - u), 3 * u, u, g.light);
            else if (h % 3 == 1) c.Box(X + (h >> 4) % (px / 2), Y + (h >> 8) % (px - u), 3 * u, u, g.dark);
            break;
        case 'g':
            for (int k = 0; k < 3; ++k) {
                const u32 q = Hash(mx * 7 + k, my);
                c.Box(X + q % (px - u), Y + (q >> 8) % (px - 2 * u), u, 2 * u, k ? g.dark : g.light);
            }
            break;
        case 'b':
            c.Box(X, Y + px / 2 - u, px, u, g.dark); c.Box(X, Y + px - u, px, u, g.dark);
            c.Box(X + px / 4, Y, u, px / 2, g.dark); c.Box(X + px * 3 / 4, Y + px / 2, u, px / 2, g.dark);
            break;
        case 'c':
            c.Box(X, Y, px, u, g.light); c.Box(X, Y, u, px, g.light);
            c.Box(X, Y + px - u, px, u, g.dark); c.Box(X + px - u, Y, u, px, g.dark);
            break;
        default:
            for (int k = 0; k < (g.pattern == 's' ? 2 : 4); ++k) {
                const u32 q = Hash(mx * 5 + k, my);
                c.Box(X + q % (px - u), Y + (q >> 8) % (px - u), u, u, k % 2 ? g.light : g.dark);
            }
        }
        if (IsWater(t.kind)) { // a line of foam wherever the sea meets land already seen
            const auto land = [&](int dx, int dy) { const Tile n = at(mx + dx, my + dy); return n.seen && !IsWater(n.kind); };
            if (land(0, -1)) c.Box(X, Y, px, u, Foam);
            if (land(0, 1)) c.Box(X, Y + px - u, px, u, Foam);
            if (land(-1, 0)) c.Box(X, Y, u, px, Foam);
            if (land(1, 0)) c.Box(X + px - u, Y, u, px, Foam);
        }
        switch (t.deco) {
        case Deco::Trees: c.Pic(TreePic, X, Y, px, {0x14532D, 0x1F8A3F, 0x58C458, 0x5B3A1E}); break;
        case Deco::Palms: c.Pic(PalmPic, X, Y, px, {0x1A5E2E, 0x2FA548, 0x7ADB6A, 0x8A5A2E}); break;
        case Deco::Room: c.Pic(RoomPic, X, Y, px, {0x5A1F24, 0xD6453F, 0xFF8A6A, 0xFFF0C8}); break;
        case Deco::Hill: c.Pic(HillPic, X, Y, px, {0x4A3C33, 0x8C7562, 0xCDB79C, 0x4A3C33}); break;
        case Deco::None: break;
        }
    }
    return out;
}
} // namespace dqb2
