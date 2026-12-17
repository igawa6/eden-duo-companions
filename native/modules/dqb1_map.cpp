// SPDX-License-Identifier: GPL-3.0-or-later
#include "dqb1_map.h"
#include <algorithm>
#include <cmath>
#include <cstring>

namespace dqb1 {
namespace {
using dsmod_sdk::Le16;
using dsmod_sdk::Le32;
const std::string MapKey = "module:dqb1:map/";
constexpr u64 OwnerToWorld = 0x20, WorldToData = 0x140;
constexpr int Margin = 14, SmallestView = 96, LargestPicture = 2048;
constexpr int BlocksShown = 112; // from top to bottom, before the player zooms

bool Read(const EdenDsmodHostApi& h, u64 at, void* out, std::size_t n) {
    return dsmod_sdk::ReadGuest<dsmod_sdk::MissingIsMapped::Reject>(h, at, out, n);
}
bool Pointer(u64 p) { return p >= 0x1000000 && p < (u64{1} << 39) && (p & 7) == 0; }

constexpr u32 Deep = 0x2438A8, DeepMark = 0x2F46BE, Shallow = 0x2F7FDB, ShallowMark = 0x58A2EE, Foam = 0xBFE9FF;
constexpr u32 Swamp = 0x7B45C4, SwampMark = 0xA06FE6, Magma = 0xF2603A, MagmaMark = 0xFFB057;

// What each block looks like from above; numbers are the game's own block numbers.
constexpr u32 Paint(u8 b) {
    switch (b) {
    case 1: return 0x55586A;                                     // bedrock
    case 2: return 0xA9743F; case 3: return 0x58B548; case 4: return 0x98D454; case 5: return 0x7A4B2A;
    case 6: return 0xC88A52; case 7: return 0x74903F; case 8: return 0xD2CCBD; case 9: return 0xBDB6A6;
    case 10: return 0x4A4663; case 11: return 0xF0DDA4; case 12: return 0xDDB878; case 13: return 0xE7CB8B;
    case 14: return 0xA8463C; case 15: return 0x8A8590; case 16: case 81: return 0x7F5AA8; case 17: return 0x6E4C8E;
    case 18: return 0xF4F9FF; case 19: return 0xE4EEFB; case 20: return 0xA9DDF5; case 21: return 0x8D8F99;
    case 22: return 0xA3A5AE; case 23: return 0x54545F; case 25: return Magma;
    case 26: return 0xA7997C; case 27: return 0x8C9A66; case 28: return 0x98896D; case 29: return 0xB4573C;
    case 30: case 31: case 32: return 0xC9A06A; case 33: case 34: case 35: return 0x8F5B36;
    case 36: case 37: return 0x9DA4AE; case 39: case 40: return 0xB2B8C4; case 41: case 42: return 0xCBD0DA;
    case 43: return 0xB07A45; case 44: return 0xA86D3E; case 45: return 0xADB1B8; case 46: return 0xE0C56B;
    case 47: return 0xC08A50; case 48: return 0x9C6238; case 49: return 0x8C6BB8; case 50: return 0x5F86C9;
    case 51: case 52: return 0xC9384A; case 53: case 54: return 0xC9CDD6; case 57: return 0xB58343; case 58: return 0x4E79B5;
    case 60: return 0x58B5EA; case 61: return 0x8CD6E8; case 62: return 0x4A4A52; case 63: return 0xB87545;
    case 64: return 0xA8877A; case 65: return 0xC8D2DC; case 66: return 0xE8C050; case 67: return 0x8E7BE0;
    case 68: return 0xD8405A; case 69: return 0x58C0C8; case 70: return 0xE09A4A; case 73: return 0xC0834A;
    case 74: return 0xCFA86E; case 75: return 0xB98A5C; case 76: return 0x57A848; case 77: return 0xB4573C;
    case 78: return 0x9A8F80; case 79: return 0x6E4B8C; case 82: return 0xD8DC5A; case 85: return 0xE9CF92;
    case 86: return 0xE8845A; case 87: return 0xBFE3F0; case 88: return 0xE8E2CE; case 89: return 0x7B6FA8;
    case 90: return 0x2C2C38; case 91: return 0x8C8C96; case 92: return 0xF2F2F6; case 93: return 0x8A5A34;
    case 94: return 0xD83A3A; case 95: return 0x8B45C4; case 96: return 0xF08CC0; case 97: return 0x2F9A48;
    case 98: return 0x9AE04C; case 99: return 0xF0903A; case 100: return 0xF2DC4A; case 101: return 0x2A3C88;
    case 102: return 0x3F78E0; case 103: return 0xE8D6B0; case 104: return 0x4CD0DC; case 105: return 0xC4CCD6;
    case 106: return 0xE8C040; case 107: return 0x4C9CF0; case 108: return 0xC8503C;
    case 110: case 111: case 112: return 0x5C5470;
    default: return 0x9A8F9A;
    }
}
bool Soft(u8 b) { return b == 3 || b == 4 || b == 7 || b == 16 || b == 76 || b == 81 || b == 82; } // grows grass

u32 Hash(int x, int y) {
    u32 h = static_cast<u32>(x) * 0x9E3779B1u ^ static_cast<u32>(y) * 0x85EBCA77u;
    h ^= h >> 15;
    h *= 0x2C1B3C6Du;
    return h ^ h >> 13;
}
u32 Lit(u32 c, int percent) {
    const auto one = [&](int shift) { return static_cast<u32>(std::min(255, static_cast<int>(c >> shift & 255) * percent / 100)) << shift; };
    return one(16) | one(8) | one(0);
}
// Small pictures, 8 x 8 units: . clear, d dark edge, a main, l light, t trunk
struct Pic { const char* row[8]; u32 d, a, l, t; float blocks; };
constexpr Pic Tree{{"..dddd..", ".dallad.", "dallaaad", "dalaaaad", "daaaaadd", ".ddaadd.", "...tt...", "...tt..."}, 0x14532D, 0x1F8A3F, 0x58C458, 0x5B3A1E, 3.2f};
constexpr Pic BigTree{{"..dddd..", ".dallad.", "dallaaad", "dalaaaad", "daaaaadd", ".ddaadd.", "...tt...", "...tt..."}, 0x14532D, 0x1B7A38, 0x4FB850, 0x5B3A1E, 5.5f};
constexpr Pic Palm{{".dd..dd.", "dalddlad", "daaaaaad", ".ddttdd.", ".d.tt.d.", "...tt...", "..tt....", "..tt...."}, 0x1A5E2E, 0x2FA548, 0x7ADB6A, 0x8A5A2E, 3.6f};
constexpr Pic Cedar{{"...dd...", "..dlad..", "..dlad..", ".dlaaad.", ".dlaaad.", "dlaaaaad", "dddddddd", "...tt..."}, 0x123F33, 0x1E6E50, 0x4FA884, 0x5B3A1E, 3.4f};
constexpr Pic Dead{{".t....t.", ".tt..tt.", "..t..t..", "..tttt..", "...tt...", "...tt...", "...tt...", "..tttt.."}, 0, 0, 0, 0x6B5A4C, 2.8f};
constexpr Pic Cactus{{"...dd...", "..dald..", ".ddald..", "daddaldd", "dadaadad", "ddaaaadd", "..daad..", "..daad.."}, 0x1F5C2C, 0x3F9A48, 0x86D07A, 0, 2.4f};
constexpr Pic Rock{{"........", "..dddd..", ".dllaad.", "dllaaaad", "dlaaaaad", "daaaaaad", ".dddddd.", "........"}, 0x4E4B55, 0x8C8894, 0xBDB9C4, 0, 1.8f};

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
    void Stamp(const Pic& k, int cx, int cy, int px) { // stands on the square whose middle is cx, cy
        const int n = std::max(3, static_cast<int>(k.blocks * static_cast<float>(px))), x = cx - n / 2, y = cy + px / 2 - n;
        for (int j = 0; j < n; ++j) for (int i = 0; i < n; ++i) {
            const char c = k.row[j * 8 / n][i * 8 / n];
            if (c != '.') Dot(x + i, y + j, c == 'd' ? k.d : c == 'a' ? k.a : c == 'l' ? k.l : k.t);
        }
    }
};
} // namespace

bool ParseGrid(const u8* head, Grid& out) {
    Grid g;
    const u32 count = Le32(head + 0x1204);
    g.wide = Le16(head + 0x1208) / ChunkSide;
    g.deep = Le16(head + 0x120A) / ChunkSide;
    if (Le32(head + 0x1200) != GridCells || count < 1 || count > MaxChunks || g.wide < 1 || g.deep < 1 || g.wide * g.deep != GridCells)
        return false;
    g.count = static_cast<int>(count);
    int used = 0;
    for (int i = 0; i < GridCells; ++i) {
        g.chunk[i] = Le16(head + i * 2);
        if (g.chunk[i] == 0xFFFF) continue;
        if (g.chunk[i] >= count) return false;
        ++used;
    }
    if (!used) return false;
    out = g;
    return true;
}

Thing Kind(u32 id) {
    switch (id) {
    case 29: case 28: case 249: return Thing::Tree;
    case 31: return Thing::BigTree;
    case 33: case 34: return Thing::Palm;
    case 37: case 38: case 40: return Thing::Cedar;
    case 22: case 23: case 42: case 159: return Thing::Dead;
    case 16: case 17: case 18: return Thing::Cactus;
    case 3: case 12: case 25: case 27: case 32: case 36: case 166: return Thing::Bush;
    case 2: case 4: case 5: case 6: case 8: case 9: case 10: case 13: case 14: case 15: case 20: case 21: case 24: return Thing::Flower;
    case 41: case 123: return Thing::Rock;
    case 76: case 175: case 176: case 177: case 178: return Thing::Roof;
    case 69: case 70: case 71: case 72: case 73: case 206: return Thing::Door;
    case 78: case 79: case 80: case 81: case 82: case 83: case 84: case 85: return Thing::Light;
    case 115: case 116: return Thing::Banner;
    case 1: case 7: case 11: case 19: case 26: case 122: case 124: case 163: case 221: case 253: return Thing::None; // too small to matter
    default: return id ? Thing::Made : Thing::None;
    }
}

Top LookDown(const u8* blocks, const u8* wet, const u8* placed) {
    Top t;
    int left = Columns;
    for (int y = ChunkSide - 1; y >= 0 && left; --y) {
        const u8* layer = blocks + y * Columns;
        for (int i = 0; i < Columns; ++i) {
            // 200 and up are squares a thing takes up, not ground.
            if (t.block[i] || !layer[i] || layer[i] >= 200) continue;
            t.block[i] = layer[i];
            t.height[i] = static_cast<u8>(y);
            --left;
        }
    }
    for (int i = 0; i < Columns; ++i) { // two levels of half a byte for each square; only lowest ground lies under water
        if (t.height[i] > 1) continue;
        const int shift = (i & 1) * 4, upper = wet[Columns / 2 + i / 2] >> shift & 15, lower = wet[i / 2] >> shift & 15;
        t.wet[i] = static_cast<u8>(upper ? upper : t.height[i] < 1 ? lower : 0);
    }
    std::array<u8, Columns> at{};
    const int count = Le16(placed);
    for (int k = 0; count <= 1024 && k < count; ++k) {
        const u32 v = Le32(placed + 4 + k * 4);
        const int i = static_cast<int>((v >> 19 & 31) * ChunkSide + (v >> 9 & 31)), y = static_cast<int>(v >> 14 & 31);
        const Thing kind = Kind(v & 0x1FF);
        if (kind == Thing::None || !t.block[i] || y <= t.height[i] || (t.thing[i] != Thing::None && y < at[i])) continue;
        t.thing[i] = kind;
        at[i] = static_cast<u8>(y);
    }
    return t;
}

Land FindLand(const World& w, int bx, int bz) {
    Land land{w.grid.wide * 4, w.grid.deep * 4, {}};
    std::vector<u8> solid(static_cast<std::size_t>(land.wide) * land.deep);
    for (int cz = 0; cz < w.grid.deep; ++cz) for (int cx = 0; cx < w.grid.wide; ++cx) {
        const int k = w.grid.At(cx, cz);
        if (k < 0) continue;
        for (int i = 0; i < Columns; ++i)
            if (w.tops[k].block[i] && w.tops[k].wet[i] != 1)
                solid[(cz * 4 + (i / ChunkSide >> 3)) * land.wide + cx * 4 + (i % ChunkSide >> 3)] = 1;
    }
    // The nearest land within three patches of the spot, then everything joined to it.
    const int px = bx >> 3, pz = bz >> 3;
    int start = -1, best = 99;
    for (int z = std::max(0, pz - 3); z <= std::min(land.deep - 1, pz + 3); ++z) for (int x = std::max(0, px - 3); x <= std::min(land.wide - 1, px + 3); ++x) {
        const int d = (x - px) * (x - px) + (z - pz) * (z - pz);
        if (solid[z * land.wide + x] && d < best) { best = d; start = z * land.wide + x; }
    }
    if (start < 0) return land;
    land.patch.assign(solid.size(), 0);
    std::vector<int> todo{start};
    land.patch[start] = 1;
    const auto around = [&](int at, int reach, auto&& f) {
        const int x = at % land.wide, z = at / land.wide;
        for (int j = std::max(0, z - reach); j <= std::min(land.deep - 1, z + reach); ++j) for (int i = std::max(0, x - reach); i <= std::min(land.wide - 1, x + reach); ++i) f(j * land.wide + i);
    };
    std::vector<int> all;
    while (!todo.empty()) {
        const int at = todo.back();
        todo.pop_back();
        all.push_back(at);
        around(at, 1, [&](int n) { if (solid[n] && !land.patch[n]) { land.patch[n] = 1; todo.push_back(n); } });
    }
    for (const int at : all) around(at, 2, [&](int n) { if (!land.patch[n]) land.patch[n] = 2; });
    return land;
}

MapView FitView(const Land& l) {
    int x0 = l.wide, z0 = l.deep, x1 = -1, z1 = -1;
    for (int z = 0; z < l.deep; ++z) for (int x = 0; x < l.wide; ++x) {
        if (l.patch.empty() || l.patch[z * l.wide + x] != 1) continue;
        x0 = std::min(x0, x); x1 = std::max(x1, x);
        z0 = std::min(z0, z); z1 = std::max(z1, z);
    }
    const int widest = std::min(l.wide, l.deep) * 8;
    if (x1 < 0) return {0, 0, widest};
    const int side = std::clamp(std::max(x1 - x0, z1 - z0) * 8 + 8 + 2 * Margin, std::min(SmallestView, widest), widest);
    return {std::clamp((x0 + x1 + 1) * 4 - side / 2, 0, l.wide * 8 - side), std::clamp((z0 + z1 + 1) * 4 - side / 2, 0, l.deep * 8 - side), side};
}

Picture PaintMap(const World& w, const Land& land, const MapView& v) {
    const int px = std::clamp(LargestPicture / std::max(v.side, 1), 1, 8);
    Picture out{v.side * px, {}};
    out.rgba.resize(static_cast<std::size_t>(out.side) * out.side * 4);
    Canvas c{out};
    struct Spot { u8 block{}, height{}, wet{}; Thing thing{}; };
    const auto at = [&](int bx, int bz) {
        const u8 near = land.At(bx, bz);
        const int k = near ? w.grid.At(bx >> 5, bz >> 5) : -1, i = (bz & 31) * ChunkSide + (bx & 31);
        if (k < 0) return Spot{};
        const Top& t = w.tops[k];
        if (near == 2 && t.wet[i] != 1) return Spot{}; // land that belongs to another island
        return Spot{t.block[i], t.height[i], t.wet[i], t.thing[i]};
    };
    const int u = std::max(1, px / 4);
    const auto liquid = [](const Spot& s) { return !s.block || s.wet; };
    struct Stand { int x, z; Thing kind; };
    std::vector<Stand> stands;
    for (int tz = 0; tz < v.side; ++tz) for (int tx = 0; tx < v.side; ++tx) {
        const int bx = v.x + tx, bz = v.z + tz, X = tx * px, Y = tz * px;
        const Spot s = at(bx, bz);
        const u32 h = Hash(bx, bz);
        if (liquid(s)) {
            const bool open = !s.block, purple = s.wet == 3, hot = !open && !purple && s.block == 25;
            c.Box(X, Y, px, px, open ? Deep : purple ? Swamp : hot ? Magma : Shallow);
            if (h % 23 == 0) c.Box(X, Y + (h >> 8) % px, px + px / 2, u, open ? DeepMark : purple ? SwampMark : hot ? MagmaMark : ShallowMark);
            if (purple || hot) continue;
            const auto land_at = [&](int dx, int dz) { return !liquid(at(bx + dx, bz + dz)); };
            if (land_at(0, -1)) c.Box(X, Y, px, u, Foam);
            if (land_at(0, 1)) c.Box(X, Y + px - u, px, u, Foam);
            if (land_at(-1, 0)) c.Box(X, Y, u, px, Foam);
            if (land_at(1, 0)) c.Box(X + px - u, Y, u, px, Foam);
            continue;
        }
        // Higher ground is lighter; every step up or down gets a lit or a shaded edge, as if the light
        // came from the top left.
        const u32 base = s.thing == Thing::Roof ? 0xC2523C : Paint(s.block);
        const int light = 84 + s.height + static_cast<int>(h % 7) - 3;
        c.Box(X, Y, px, px, Lit(base, light));
        if (px >= 3 && Soft(s.block) && h % 3 == 0) c.Box(X + (h >> 4) % px, Y + (h >> 8) % px, 1, std::min(u + 1, px), Lit(base, light - 14));
        const auto rise = [&](int dx, int dz) { const Spot n = at(bx + dx, bz + dz); return (liquid(n) ? 1 : n.height) - s.height; };
        const int n = rise(0, -1), west = rise(-1, 0), south = rise(0, 1), east = rise(1, 0);
        if (south < 0) c.Box(X, Y + px - u, px, u, Lit(base, light - std::min(44, 16 - south * 5)));
        if (east < 0) c.Box(X + px - u, Y, u, px, Lit(base, light - std::min(44, 16 - east * 5)));
        if (n < 0) c.Box(X, Y, px, u, Lit(base, light + 16));
        if (west < 0) c.Box(X, Y, u, px, Lit(base, light + 12));
        if (n > 0 || west > 0) { // in the shadow of a higher neighbour
            const int deep = std::min(px, std::max(1, px * std::min(std::max(n, west), 4) / 5));
            if (n > 0) c.Box(X, Y, px, deep, Lit(base, light - 24));
            if (west > 0) c.Box(X, Y, deep, px, Lit(base, light - 24));
        }
        if (s.thing != Thing::None && s.thing != Thing::Roof) stands.push_back({tx, tz, s.thing});
    }
    for (const auto& [tx, tz, kind] : stands) {
        const int X = tx * px, Y = tz * px, cx = X + px / 2, cy = Y + px / 2, e = std::max(1, px / 5);
        const auto chip = [&](u32 edge, u32 fill) { c.Box(X, Y, px, px, edge); c.Box(X + e, Y + e, px - 2 * e, px - 2 * e, fill); };
        switch (kind) {
        case Thing::Tree: c.Stamp(Tree, cx, cy, px); break;
        case Thing::BigTree: c.Stamp(BigTree, cx, cy, px); break;
        case Thing::Palm: c.Stamp(Palm, cx, cy, px); break;
        case Thing::Cedar: c.Stamp(Cedar, cx, cy, px); break;
        case Thing::Dead: c.Stamp(Dead, cx, cy, px); break;
        case Thing::Cactus: c.Stamp(Cactus, cx, cy, px); break;
        case Thing::Rock: c.Stamp(Rock, cx, cy, px); break;
        case Thing::Bush: c.Box(X, Y, px, px, 0x1F7A38); c.Box(X, Y, std::max(1, px / 2), std::max(1, px / 2), 0x58C458); break;
        case Thing::Flower: {
            static constexpr u32 Petals[]{0xFFFFFF, 0xFFD0E4, 0xFFE67A};
            c.Box(cx - u / 2, cy - u / 2, std::max(1, px / 3), std::max(1, px / 3), Petals[Hash(v.x + tx, v.z + tz) % 3]);
            break;
        }
        case Thing::Door: chip(0x4A2A14, 0xE0A050); break;
        case Thing::Light: chip(0x8A4A18, 0xFFE27A); break;
        case Thing::Banner: chip(0x8A1F30, 0xFF5A6E); break;
        case Thing::Made: chip(0x5A3C22, 0xB98A58); break;
        case Thing::None: case Thing::Roof: break;
        }
    }
    return out;
}

void IslandMap::Forget() {
    data = 0;
    whole = ok = dirty = false;
    look_timer = 0;
}

bool IslandMap::ReadChunk(const EdenDsmodHostApi& h, int k) {
    blocks.resize(BlockBytes);
    wet.resize(WetBytes);
    placed.resize(PlacedBytes);
    if (!Read(h, data + BlocksAt + k * BlockBytes, blocks.data(), BlockBytes) || !Read(h, data + WetAt + k * WetBytes, wet.data(), WetBytes) ||
        !Read(h, data + PlacedAt + k * PlacedBytes, placed.data(), PlacedBytes))
        return false;
    const Top now = LookDown(blocks.data(), wet.data(), placed.data());
    if (now == world.tops[k])
        return true;
    world.tops[k] = now;
    if (!whole || land.patch.empty())
        return true;
    for (int cell = 0; cell < GridCells && !dirty; ++cell) { // only the island on show is worth a new picture
        if (world.grid.chunk[cell] != k) continue;
        const int cx = cell % world.grid.wide * 4, cz = cell / world.grid.wide * 4;
        for (int i = 0; i < 16; ++i) dirty |= land.patch[(cz + i / 4) * land.wide + cx + i % 4] != 0;
    }
    return true;
}

void IslandMap::Update(const EdenDsmodHostApi& h, u64 owner, float x, float z, bool open) {
    if (!open && whole && data)
        return; // read once ahead of time, then left alone until the map is looked at
    const int bx = static_cast<int>(std::floor(x)) + world.grid.wide * ChunkSide / 2, bz = static_cast<int>(std::floor(z)) + world.grid.deep * ChunkSide / 2;
    if (--look_timer <= 0) {
        look_timer = 30;
        u64 w{}, d{};
        std::vector<u8> head(HeadBytes);
        Grid g;
        if (!Read(h, owner + OwnerToWorld, &w, 8) || !Pointer(w) || !Read(h, w + WorldToData, &d, 8) || !Pointer(d) || !Read(h, d, head.data(), head.size()) ||
            !ParseGrid(head.data(), g)) {
            Forget();
            return;
        }
        if (d != data || !(g == world.grid)) { // another chapter, or land that has just appeared
            data = d;
            world.grid = g;
            world.tops.assign(g.count, {});
            land = {};
            cursor = 0;
            whole = false;
            look_timer = 1;
            return;
        }
    }
    if (!data)
        return;
    const auto lost = [&] { Forget(); };
    for (int budget = whole ? 4 : 12; budget-- && cursor < world.grid.count; ++cursor)
        if (!ReadChunk(h, cursor)) return lost();
    if (cursor >= world.grid.count) {
        cursor = 0;
        if (!whole) whole = dirty = true;
    }
    if (!whole)
        return;
    near = (near + 1) % 9; // what is being built beside you shows first
    if (const int k = world.grid.At((bx >> 5) + near % 3 - 1, (bz >> 5) + near / 3 - 1); k >= 0 && !ReadChunk(h, k)) return lost();
    const bool moved = land.At(bx, bz) == 0 && (land.patch.empty() || look_timer == 15);
    ++since;
    if (!open || next.number != shown.number || !(moved || (dirty && since > 90))) // one picture at a time, not too often
        return;
    Land now = FindLand(world, bx, bz);
    if (now.patch.empty()) { // out at sea or falling: what was shown stays
        if (land.patch.empty()) return;
        if (!dirty) return;
    } else {
        land = std::move(now);
        view = FitView(land);
    }
    dirty = false;
    since = wait = 0;
    ok = true;
    next = {++count, view};
    auto s = std::make_shared<Scene>(Scene{world, land, view, next.number});
    const std::scoped_lock guard(lock);
    scene = std::move(s);
}

void IslandMap::Publish(const EdenDsmodHostApi& h, float px, float pz) {
    if (next.number != shown.number) {
        int done;
        {
            const std::scoped_lock guard(lock);
            done = drawn;
        }
        // Drawn, then a moment for the app to take the picture in. Never asked for: try again.
        if (done == next.number ? ++settle > 12 : (settle = 0, false))
            shown = next;
        else if (++wait > 1200)
            next = shown, dirty = true;
    }
    const auto num = [&](const char* k, s64 v) { h.publish_i64(h.userdata, k, v); };
    const auto key = [&](const char* k, const Sheet& s) { h.publish_text(h.userdata, k, s.number ? (MapKey + std::to_string(s.number)).c_str() : ""); };
    num("map.on", ok);
    num("map.off", !ok);
    key("map.next", next);
    key("map.src", shown);
    if (!ok)
        return;
    // The map page's world is a 1000 x 1000 square, up is larger; the picture fills it.
    const MapView& v = shown.number ? shown.view : next.view;
    const double k = 1000.0 / v.side;
    const double x = (world.grid.wide * ChunkSide / 2 + px - v.x) * k, y = 1000 - (world.grid.deep * ChunkSide / 2 + pz - v.z) * k;
    const double half = std::min(500.0, BlocksShown / 2 * k);
    const auto mid = [&](double p) { // moves in steps of eight squares, so the page is not redrawn all the time
        return std::clamp(std::round(p / (8 * k)) * 8 * k, half, 1000 - half);
    };
    h.publish_f64(h.userdata, "map.me_x", x);
    h.publish_f64(h.userdata, "map.me_y", y);
    num("map.x0", std::lround(mid(x) - half));
    num("map.x1", std::lround(mid(x) + half));
    num("map.y0", std::lround(mid(y) - half));
    num("map.y1", std::lround(mid(y) + half));
}

bool IslandMap::Load(const std::string& key, Picture& out) {
    if (!key.starts_with(MapKey))
        return false;
    std::shared_ptr<const Scene> s;
    {
        const std::scoped_lock guard(lock);
        s = scene;
    }
    if (!s)
        return false;
    out = PaintMap(s->world, s->land, s->view);
    const std::scoped_lock guard(lock);
    drawn = std::max(drawn, s->number);
    return true;
}
} // namespace dqb1
