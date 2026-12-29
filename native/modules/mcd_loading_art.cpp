// SPDX-License-Identifier: GPL-3.0-or-later
//
// Minecraft Dungeons companion, loading screen art. See mcd_loading_art.h. Drawn from scratch: formulas, small grids and a
// palette; nothing of the game (no game asset, texture or font is read or copied).
#include "mcd_loading_art.h"

#include <algorithm>
#include <cmath>
#include <cstring>

namespace McdLoad {

namespace {

struct Rgb {
    int r, g, b;
};

int Clamp8(int v) { return v < 0 ? 0 : (v > 255 ? 255 : v); }

// ---------------------------------------------------------------------------------------------------- palette (own)
constexpr Rgb kWallA{0x3c, 0x3f, 0x4b}, kWallB{0x34, 0x37, 0x42}, kWallC{0x2d, 0x30, 0x3a}, kMortar{0x17, 0x18, 0x1e}, kMoss{0x33, 0x4d, 0x38};
constexpr Rgb kNiche{0x12, 0x13, 0x18}, kNicheEdge{0x4b, 0x4e, 0x5a};
constexpr Rgb kBeam{0x2b, 0x1f, 0x18}, kBeamLt{0x3d, 0x2c, 0x20}, kBeamDk{0x1c, 0x14, 0x10};
constexpr Rgb kSlabA{0x48, 0x45, 0x4b}, kSlabB{0x40, 0x3e, 0x45}, kSlabC{0x39, 0x37, 0x3e}, kJoint{0x16, 0x15, 0x1b}, kLip{0x5a, 0x57, 0x5f};
constexpr Rgb kIron{0x4d, 0x51, 0x5d}, kIronLt{0x7d, 0x84, 0x95}, kIronDk{0x2b, 0x2e, 0x37};
constexpr Rgb kStick{0x7a, 0x4e, 0x27}, kStickDk{0x4b, 0x2f, 0x17};
constexpr Rgb kFlameOut{0xe2, 0x56, 0x1b}, kFlameMid{0xff, 0x93, 0x28}, kFlameIn{0xff, 0xd0, 0x5e}, kFlameCore{0xff, 0xf2, 0xbb};
constexpr Rgb kOutline{0x2a, 0x17, 0x0c}, kWood{0x93, 0x5f, 0x2d}, kWoodLt{0xb8, 0x82, 0x42}, kWoodDk{0x65, 0x3d, 0x1d}, kWoodDeep{0x4a, 0x2a, 0x14};
constexpr Rgb kGold{0xf7, 0xc5, 0x31}, kGoldDk{0xb4, 0x80, 0x1a}, kGoldLt{0xff, 0xe6, 0x86};
constexpr Rgb kInside{0x14, 0x0c, 0x08}, kEyeW{0xf6, 0xf2, 0xe8}, kPupil{0x1b, 0x1d, 0x26}, kBlush{0xe0, 0x78, 0x6e}, kMouth{0x45, 0x1e, 0x18};
constexpr Rgb kEmG{0x2f, 0xc1, 0x5c}, kEmLt{0x8e, 0xf4, 0xa6}, kEmDk{0x12, 0x84, 0x3c}, kEmOut{0x0b, 0x4a, 0x24}, kEmShine{0xe8, 0xff, 0xee};
constexpr Rgb kStoneLine{0x4a, 0x4d, 0x55}, kStoneIn{0x24, 0x26, 0x2c};

std::uint32_t Hash(int a, int b) {
    std::uint32_t h = static_cast<std::uint32_t>(a) * 374761393u + static_cast<std::uint32_t>(b) * 668265263u + 0x9e3779b9u;
    h = (h ^ (h >> 13)) * 1274126177u;
    return h ^ (h >> 16);
}

// 4 x 4 ordered dither thresholds (0..15)
constexpr int kBayer[4][4] = {{0, 8, 2, 10}, {12, 4, 14, 6}, {3, 11, 1, 9}, {15, 7, 13, 5}};
float Thresh(int x, int y) { return (static_cast<float>(kBayer[y & 3][x & 3]) + 0.5f) / 16.0f; }

struct Canvas {
    int rgb[kSceneH][kSceneW][3];
    void Put(int x, int y, Rgb c) {
        if (x < 0 || y < 0 || x >= kSceneW || y >= kSceneH)
            return;
        rgb[y][x][0] = c.r;
        rgb[y][x][1] = c.g;
        rgb[y][x][2] = c.b;
    }
    Rgb Get(int x, int y) const { return {rgb[y][x][0], rgb[y][x][1], rgb[y][x][2]}; }
    void Rect(int x, int y, int w, int h, Rgb c) {
        for (int j = 0; j < h; ++j)
            for (int i = 0; i < w; ++i)
                Put(x + i, y + j, c);
    }
};

int Mod(int a, int m) { return ((a % m) + m) % m; }

// ---------------------------------------------------------------------------------------------------- the hop (frames 40..57)
constexpr int kHopStart = 40, kHopLen = 18;
struct Hop {
    int dy;      // chest height above its resting place
    int squash;  // body height taken away
    int stretch; // body height added
    int lid;     // 0 closed, 1 crack, 2 open, 3 wide
    int em;      // emerald height above the chest's rim, -1 = not out
    int spin;    // emerald spin step 0..3
    int eyes;    // 0 look right, 1 wide, 2 happy, 3 blink, 4 squint
    int mouth;   // 0 smile, 1 open, 2 big smile
};
constexpr Hop kHop[kHopLen] = {
    {0, 2, 0, 0, -1, 0, 4, 0},  // h0 crouch
    {0, 3, 0, 0, -1, 0, 4, 0},  // h1 deeper
    {3, 0, 1, 0, -1, 0, 1, 1},  // h2 push off
    {8, 0, 1, 0, -1, 0, 1, 1},  // h3
    {13, 0, 0, 1, -1, 0, 1, 1}, // h4 lid cracks
    {16, 0, 0, 2, 3, 0, 1, 1},  // h5 lid opens, the emerald shows
    {18, 0, 0, 3, 12, 1, 1, 1}, // h6
    {18, 0, 0, 3, 21, 2, 1, 1}, // h7
    {17, 0, 0, 3, 26, 3, 1, 1}, // h8 top
    {15, 0, 0, 3, 25, 0, 1, 1}, // h9
    {11, 0, 0, 3, 19, 1, 1, 1}, // h10
    {7, 0, 0, 2, 13, 2, 1, 1},  // h11
    {3, 0, 0, 2, 7, 3, 1, 1},   // h12
    {0, 2, 0, 2, 2, 0, 2, 2},   // h13 lands, the emerald drops in
    {0, 3, 0, 1, -1, 0, 2, 2},  // h14 gone in, the lid comes down
    {0, 1, 0, 0, -1, 0, 2, 2},  // h15 shut
    {1, 0, 1, 0, -1, 0, 2, 2},  // h16 little bounce
    {0, 0, 0, 0, -1, 0, 0, 0},  // h17 done
};
constexpr int kEmXo[kHopLen] = {0, 0, 0, 0, 0, 0, 1, 2, 3, 3, 2, 1, 0, 0, 0, 0, 0, 0};

int HopIndex(int frame) {
    const int h = frame - kHopStart;
    return h >= 0 && h < kHopLen ? h : -1;
}

// ---------------------------------------------------------------------------------------------------- the background
void DrawWall(Canvas& c, int frame) {
    // timber beam along the top (scrolls with the wall)
    for (int y = 0; y < 8; ++y)
        for (int x = 0; x < kSceneW; ++x) {
            const int wx = x + frame;
            Rgb col = kBeam;
            if (y == 0)
                col = kBeamDk;
            else if (y == 1 || y == 2)
                col = kBeamLt;
            else if (y == 7)
                col = kBeamDk;
            const int grain = static_cast<int>(Hash(Mod(wx, 72) / 6, y) % 9);
            if (y >= 3 && y <= 6 && grain == 0)
                col = kBeamDk;
            // a peg every 36 px
            const int px = Mod(wx, 36);
            if ((px == 17 || px == 18) && (y == 3 || y == 4))
                col = kBeamLt;
            c.Put(x, y, col);
        }
    // bricks: 12 x 8, rows offset by 6
    for (int y = 8; y < 64; ++y)
        for (int x = 0; x < kSceneW; ++x) {
            const int row = (y - 8) / 8, ly = (y - 8) % 8;
            const int bx = x + frame + ((row & 1) ? 6 : 0);
            const int idx = Mod(bx, 72) / 12, lx = Mod(bx, 12);
            Rgb col;
            if (lx == 11 || ly == 7) {
                col = kMortar;
            } else {
                const int t = static_cast<int>(Hash(idx, row) % 100);
                col = t < 32 ? kWallA : (t < 68 ? kWallB : kWallC);
                if (Hash(idx + 7, row + 3) % 19 == 0 && ly >= 4)
                    col = kMoss;
                if (lx == 0 && ly < 7)
                    col = {col.r + 7, col.g + 7, col.b + 8};
                else if (ly == 0)
                    col = {col.r + 5, col.g + 5, col.b + 6};
                else if (ly == 6)
                    col = {col.r - 6, col.g - 6, col.b - 6};
            }
            c.Put(x, y, col);
        }
    // the niche between the torches: an arched recess every 72 px, centred on world x = 0
    for (int y = 22; y < 64; ++y)
        for (int x = 0; x < kSceneW; ++x) {
            const int dx = Mod(x + frame + 36, 72) - 36;
            const int ax = dx < 0 ? -dx : dx;
            if (ax > 12)
                continue;
            const int top = 22 + (ax >= 11 ? 5 : ax >= 10 ? 3 : ax >= 8 ? 2 : ax >= 6 ? 1 : 0);
            Rgb col = kNiche;
            bool in = false, edge = false;
            if (ax <= 10 && y >= top + 1)
                in = true;
            else if (ax <= 11 && y >= top)
                edge = true;
            if (ax == 11 && y >= top + 3)
                edge = true;
            if (ax == 10 && y >= top + 3 && y < 64)
                edge = ax == 11 ? true : false;
            if (in) {
                // a faint back wall inside: darker bricks, one joint line
                col = ((y - 22) % 8 == 7) ? Rgb{0x0d, 0x0e, 0x12} : kNiche;
                if (ax == 10)
                    col = {0x0d, 0x0e, 0x12};
                c.Put(x, y, col);
            } else if (edge) {
                c.Put(x, y, kNicheEdge);
            }
        }
    // skirting: a row of larger stones along the foot of the wall
    for (int x = 0; x < kSceneW; ++x) {
        const int bx = x + frame, idx = Mod(bx, 72) / 18, lx = Mod(bx, 18);
        const int t = static_cast<int>(Hash(idx, 99) % 3);
        Rgb base = t == 0 ? kSlabA : (t == 1 ? kSlabB : kSlabC);
        for (int y = 58; y < 64; ++y) {
            Rgb col = base;
            if (lx == 17 || y == 63)
                col = kJoint;
            else if (y == 58)
                col = {base.r + 9, base.g + 9, base.b + 10};
            c.Put(x, y, col);
        }
    }
}

void DrawFloor(Canvas& c, int frame) {
    for (int y = 64; y < kSceneH; ++y)
        for (int x = 0; x < kSceneW; ++x) {
            Rgb col;
            if (y == 64) {
                col = kJoint;
            } else if (y == 65) {
                col = kLip;
            } else {
                const int r = (y - 66) / 9, ly = (y - 66) % 9;
                const int fx = x + 2 * frame + r * 8;
                const int idx = Mod(fx, 144) / 24, lx = Mod(fx, 24);
                if (lx == 23 || ly == 8) {
                    col = kJoint;
                } else {
                    const int t = static_cast<int>(Hash(idx, r + 40) % 100);
                    col = t < 34 ? kSlabA : (t < 70 ? kSlabB : kSlabC);
                    if (ly == 0)
                        col = {col.r + 8, col.g + 8, col.b + 9};
                    if (Hash(idx + 3, r) % 7 == 0 && lx > 6 && lx < 14 && ly == 4)
                        col = {col.r - 10, col.g - 10, col.b - 10}; // a chip
                }
            }
            c.Put(x, y, col);
        }
}

// torch flame: columns of the shape, tip first. width = half width, lean = shift of the centre in px
struct Flame {
    int rows;
    int hw[11];
    int lean[11];
};
constexpr Flame kFlames[4] = {
    {10, {0, 1, 1, 2, 2, 2, 2, 2, 1, 1, 0}, {0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0}},
    {10, {0, 1, 1, 2, 2, 2, 2, 2, 1, 1, 0}, {-1, -1, 0, 0, 0, 0, 0, 0, 0, 0, 0}},
    {11, {0, 0, 1, 2, 2, 2, 3, 2, 2, 1, 1}, {1, 1, 1, 0, 0, 0, 0, 0, 0, 0, 0}},
    {9, {0, 1, 2, 2, 2, 2, 2, 1, 1, 0, 0}, {0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0}},
};
constexpr int kFlick[12] = {0, 6, 2, -4, 5, 8, 1, -5, -2, 4, 7, -3};   // light level in percent
constexpr int kFlameSeq[12] = {0, 1, 2, 1, 3, 2, 0, 2, 1, 3, 1, 2};

constexpr int kTorchBase = 34;                  // y of the flame's lowest row
int TorchX(int j, int frame) { return 36 + 72 * j - frame; }

void DrawTorchBody(Canvas& c, int tx) {
    // wall plate, bracket arm, stick, iron cup
    c.Rect(tx - 2, kTorchBase + 8, 5, 8, kIronDk);
    c.Rect(tx - 1, kTorchBase + 9, 3, 6, kIron);
    c.Put(tx - 1, kTorchBase + 9, kIronLt);
    c.Rect(tx - 1, kTorchBase + 1, 3, 9, kStick);
    c.Put(tx - 1, kTorchBase + 1, kStickDk);
    c.Rect(tx + 1, kTorchBase + 2, 1, 8, kStickDk);
    c.Rect(tx - 3, kTorchBase - 1, 7, 3, kIronDk);
    c.Rect(tx - 2, kTorchBase, 5, 2, kIron);
    c.Rect(tx - 2, kTorchBase, 5, 1, kIronLt);
}

void DrawFlame(Canvas& c, int tx, int variant) {
    const Flame& f = kFlames[variant];
    const int top = kTorchBase - f.rows + 1;
    for (int r = 0; r < f.rows; ++r) {
        const int hw = f.hw[r], cx = tx + f.lean[r];
        for (int x = -hw; x <= hw; ++x) {
            Rgb col = kFlameOut;
            const int ax = x < 0 ? -x : x;
            if (ax <= hw - 1 && r >= 2)
                col = kFlameMid;
            if (ax <= hw - 2 && r >= 4)
                col = kFlameIn;
            if (ax == 0 && r >= f.rows - 4 && r <= f.rows - 2)
                col = kFlameCore;
            c.Put(cx + x, top + r, col);
        }
    }
}

// ---------------------------------------------------------------------------------------------------- light
struct Light {
    int x, y;
    float amp;
};

// the light that reaches (x, y): torches, with a falloff that stays wider along the floor
float LightAt(const Light* ls, int n, int x, int y) {
    float s = 0.0f;
    for (int i = 0; i < n; ++i) {
        const float dx = static_cast<float>(x - ls[i].x), dy = static_cast<float>(y - ls[i].y) * 0.72f;
        const float d = std::sqrt(dx * dx + dy * dy);
        const float k = 1.0f - d / 62.0f;
        if (k > 0.0f)
            s += ls[i].amp * k * k;
    }
    return std::min(1.0f, s);
}

void LightPass(Canvas& c, const Light* ls, int n) {
    // ambient (cool) to torch (warm), five dithered steps; a vignette of four dithered steps over the edges
    const float amb[3] = {0.50f, 0.56f, 0.82f}, hot[3] = {1.85f, 1.32f, 0.78f};
    for (int y = 0; y < kSceneH; ++y)
        for (int x = 0; x < kSceneW; ++x) {
            const float L = LightAt(ls, n, x, y);
            const int q = static_cast<int>(std::floor(L * 4.0f + Thresh(x, y)));
            const float lq = static_cast<float>(std::min(4, q)) / 4.0f;
            const float ex = std::fabs(static_cast<float>(x) - kSceneW / 2.0f + 0.5f) / (kSceneW / 2.0f);
            const float ey = std::fabs(static_cast<float>(y) - kSceneH / 2.0f + 0.5f) / (kSceneH / 2.0f);
            const float e = std::max(ex, ey * 0.92f);
            const float vv = std::max(0.0f, (e - 0.58f) / 0.42f) * 3.0f;
            const int vq = std::min(3, static_cast<int>(std::floor(vv + Thresh(x + 2, y + 1))));
            const float vk = 1.0f - 0.16f * static_cast<float>(vq);
            for (int ch = 0; ch < 3; ++ch) {
                const float m = amb[ch] + (hot[ch] - amb[ch]) * lq;
                c.rgb[y][x][ch] = Clamp8(static_cast<int>(static_cast<float>(c.rgb[y][x][ch]) * m * vk));
            }
        }
}

// ---------------------------------------------------------------------------------------------------- sprites
struct Look {
    int cx;      // centre x of the chest
    int bottom;  // y of the soles when standing
};

void Eye(Canvas& c, int x, int y, int mode) {
    // x, y: top left of a 5 wide eye box
    switch (mode) {
    case 0: // looks right
        c.Rect(x, y + 1, 5, 4, kEyeW);
        c.Rect(x + 1, y, 3, 6, kEyeW);
        c.Rect(x + 2, y + 1, 3, 4, kPupil);
        c.Put(x + 2, y + 1, kEyeW); // the shine
        break;
    case 1: // wide open
        c.Rect(x, y, 5, 6, kEyeW);
        c.Rect(x + 1, y - 1, 3, 8, kEyeW);
        c.Rect(x + 1, y + 1, 3, 4, kPupil);
        c.Put(x + 1, y + 1, kEyeW);
        break;
    case 2: // happy: ^ ^
        c.Put(x + 2, y + 1, kPupil);
        c.Put(x + 1, y + 2, kPupil);
        c.Put(x + 3, y + 2, kPupil);
        c.Put(x, y + 3, kPupil);
        c.Put(x + 4, y + 3, kPupil);
        break;
    case 3: // blink
        c.Rect(x, y + 3, 5, 1, kPupil);
        break;
    default: // squint: half a lid
        c.Rect(x, y + 2, 5, 3, kEyeW);
        c.Rect(x + 2, y + 2, 3, 3, kPupil);
        c.Rect(x, y + 1, 5, 1, kWoodDeep);
        break;
    }
}

void Foot(Canvas& c, int x, int sole, int lift) {
    const int y = sole - 3 - lift;
    c.Rect(x + 1, y, 4, 1, kOutline);
    c.Rect(x, y + 1, 6, 2, kOutline);
    c.Rect(x + 1, y + 1, 4, 1, kWoodDeep);
    c.Rect(x + 1, y + 2, 4, 1, kWoodDk);
    c.Rect(x + 1, y + 3, 4, 1, kOutline);
}

void StrapAndRivets(Canvas& c, int x, int y, int h) {
    c.Rect(x, y, 3, h, kIron);
    c.Rect(x, y, 1, h, kIronLt);
    c.Rect(x + 2, y, 1, h, kIronDk);
    for (int j = 1; j < h; j += 4)
        c.Put(x + 1, y + j, kIronDk);
}

void BodyAndFace(Canvas& c, int x0, int bw, int top, int bh, const Hop* hop, int blink, int look) {
    // outline, fill, planks
    c.Rect(x0, top, bw, bh, kOutline);
    c.Rect(x0 + 1, top + 1, bw - 2, bh - 2, kWood);
    c.Rect(x0 + 1, top + 1, bw - 2, 1, kWoodLt);
    c.Rect(x0 + 1, top + bh - 3, bw - 2, 2, kWoodDk);
    for (int y = top + 5; y < top + bh - 3; y += 4)
        c.Rect(x0 + 1, y, bw - 2, 1, kWoodDk);
    StrapAndRivets(c, x0 + 2, top + 1, bh - 2);
    StrapAndRivets(c, x0 + bw - 5, top + 1, bh - 2);
    // face
    const int cx = x0 + bw / 2;
    int eyes = hop ? hop->eyes : (blink ? 3 : 0);
    (void)look;
    const int ey = top + 2;
    if (bh >= 9) {
        Eye(c, cx - 8, ey, eyes);
        Eye(c, cx + 3, ey, eyes);
        const int my = top + bh - 5;
        const int mouth = hop ? hop->mouth : 0;
        if (mouth == 1) { // open
            c.Rect(cx - 1, my, 2, 2, kMouth);
        } else if (mouth == 2) { // big smile
            c.Rect(cx - 2, my, 4, 1, kMouth);
            c.Rect(cx - 1, my + 1, 2, 1, kMouth);
            c.Put(cx - 3, my - 1, kMouth);
            c.Put(cx + 2, my - 1, kMouth);
        } else {
            c.Put(cx - 2, my, kMouth);
            c.Put(cx + 1, my, kMouth);
            c.Rect(cx - 1, my + 1, 2, 1, kMouth);
        }
        if (eyes == 2 || (hop && hop->mouth == 2)) { // blush
            c.Rect(cx - 10, top + 8, 2, 1, kBlush);
            c.Rect(cx + 8, top + 8, 2, 1, kBlush);
        }
    }
}

void LidClosed(Canvas& c, int x0, int bw, int y) {
    // 8 rows, y is its top
    c.Rect(x0 + 1, y, bw - 2, 1, kOutline);
    c.Rect(x0, y + 1, bw, 7, kOutline);
    c.Rect(x0 + 1, y + 1, bw - 2, 1, kWoodLt);
    c.Rect(x0 + 1, y + 2, bw - 2, 3, kWood);
    c.Rect(x0 + 1, y + 5, bw - 2, 1, kWoodDk);
    c.Rect(x0 + 1, y + 6, bw - 2, 1, kWoodDeep);
    c.Put(x0 + 2, y + 2, kWoodLt);
    c.Put(x0 + 3, y + 2, kWoodLt);
    StrapAndRivets(c, x0 + 2, y + 1, 6);
    StrapAndRivets(c, x0 + bw - 5, y + 1, 6);
}

void LidSlab(Canvas& c, int x0, int bw, int y, int h, int inset) {
    // a raised lid seen from the front, its underside showing: dark wood with an iron strap on each side
    c.Rect(x0 + inset, y, bw - 2 * inset, h, kOutline);
    c.Rect(x0 + inset + 1, y + 1, bw - 2 * inset - 2, h - 2, kWoodDeep);
    if (h >= 4)
        c.Rect(x0 + inset + 1, y + 1, bw - 2 * inset - 2, 1, kWoodDk);
    c.Rect(x0 + inset + 2, y + 1, 2, h - 2, kIronDk);
    c.Rect(x0 + bw - inset - 4, y + 1, 2, h - 2, kIronDk);
}

void Emerald(Canvas& c, int cx, int top, int spin) {
    static const char* const kGrid[10] = {
        "..ooooo..", ".oHHHHGo.", "oHSHGGGJo", "oHHGGGGJo", "oGGGGGJJo", "oGGGGGJJo", "oGGGGJJJo", ".oGGGJJo.", "..oGJJo..", "...ooo...",
    };
    static const int kW[4] = {9, 7, 3, 7};
    const int w = kW[spin & 3];
    const bool flip = (spin & 3) == 3;
    for (int y = 0; y < 10; ++y)
        for (int x = 0; x < w; ++x) {
            int sx = w == 9 ? x : (x * 9 + 4) / w;
            if (w == 3)
                sx = 3 + x * 3;
            if (flip)
                sx = 8 - sx;
            if (sx < 0 || sx > 8)
                continue;
            const char ch = kGrid[y][sx];
            Rgb col;
            switch (ch) {
            case 'o': col = kEmOut; break;
            case 'H': col = kEmLt; break;
            case 'S': col = kEmShine; break;
            case 'G': col = kEmG; break;
            case 'J': col = kEmDk; break;
            default: continue;
            }
            if (w == 3 && ch != 'o')
                col = (x == 1) ? kEmG : kEmDk;
            c.Put(cx - w / 2 + x, top + y, col);
        }
}

void Sparkle(Canvas& c, int x, int y, int size, Rgb col) {
    c.Put(x, y, kEmShine);
    c.Put(x - 1, y, col);
    c.Put(x + 1, y, col);
    c.Put(x, y - 1, col);
    c.Put(x, y + 1, col);
    if (size >= 2) {
        c.Put(x - 2, y, col);
        c.Put(x + 2, y, col);
        c.Put(x, y - 2, col);
        c.Put(x, y + 2, col);
    }
}

// additive soft glow, dithered
void Glow(Canvas& c, int gx, int gy, float R, const float add[3], float strength) {
    const int x0 = std::max(0, static_cast<int>(gx - R)), x1 = std::min(kSceneW - 1, static_cast<int>(gx + R));
    const int y0 = std::max(0, static_cast<int>(gy - R)), y1 = std::min(kSceneH - 1, static_cast<int>(gy + R));
    for (int y = y0; y <= y1; ++y)
        for (int x = x0; x <= x1; ++x) {
            const float dx = static_cast<float>(x - gx), dy = static_cast<float>(y - gy) * 1.15f;
            const float d = std::sqrt(dx * dx + dy * dy);
            const float k = 1.0f - d / R;
            if (k <= 0.0f)
                continue;
            const int q = static_cast<int>(std::floor(k * k * strength * 4.0f + Thresh(x + 1, y + 3)));
            if (q <= 0)
                continue;
            const float lq = static_cast<float>(std::min(4, q)) / 4.0f;
            for (int ch = 0; ch < 3; ++ch)
                c.rgb[y][x][ch] = Clamp8(c.rgb[y][x][ch] + static_cast<int>(add[ch] * lq));
        }
}

void Shadow(Canvas& c, int cx, int y, float half_w, float strength) {
    for (int dy = -2; dy <= 2; ++dy)
        for (int dx = -static_cast<int>(half_w) - 1; dx <= static_cast<int>(half_w) + 1; ++dx) {
            const float u = static_cast<float>(dx) / half_w, v = static_cast<float>(dy) / 2.4f;
            const float k = 1.0f - (u * u + v * v);
            if (k <= 0.0f)
                continue;
            const int x = cx + dx, yy = y + dy;
            if (x < 0 || yy < 64 || x >= kSceneW || yy >= kSceneH)
                continue;
            const int q = static_cast<int>(std::floor(k * strength * 3.0f + Thresh(x, yy)));
            if (q <= 0)
                continue;
            const float f = 1.0f - 0.22f * static_cast<float>(std::min(3, q));
            for (int ch = 0; ch < 3; ++ch)
                c.rgb[yy][x][ch] = static_cast<int>(static_cast<float>(c.rgb[yy][x][ch]) * f);
        }
}

void Puff(Canvas& c, int x, int y, int age) {
    // a soft puff. age 0..7: the blob grows and
    // thins out. Each pixel is blended over what is behind it with a weight that falls off smoothly from the centre; the top left
    // is lighter than the bottom right so it keeps some volume. Integer maths only, so the frames stay identical on every host.
    const Rgb col{0x8a, 0x82, 0x7c}, dk{0x6a, 0x64, 0x62};
    const int r10 = 15 + age * 5;                      // radius in tenths of an art pixel: 1.5 .. 5.0
    const int fade = 100 - age * 11;                   // strength in percent: 100 .. 23
    const int up = age / 2;
    const int rr = (r10 + 9) / 10;
    for (int j = -rr; j <= rr; ++j)
        for (int i = -rr; i <= rr; ++i) {
            const int d2 = (i * i + j * j) * 100;      // tenths squared
            if (d2 >= r10 * r10)
                continue;
            const int t = 100 - d2 / (r10 * r10 / 100 + 1); // 100 at the centre, 0 at the rim (percent)
            const int w = t * t / 100 * fade / 100 * 80 / 100; // squared falloff, then the age, then at most 80 percent
            if (w <= 0)
                continue;
            const int px = x + i, py = y - up + j;
            if (px < 0 || py < 0 || px >= kSceneW || py >= kSceneH)
                continue;
            const Rgb s = (i + j) > 0 ? dk : col;
            const Rgb b = c.Get(px, py);
            c.Put(px, py, {b.r + (s.r - b.r) * w / 100, b.g + (s.g - b.g) * w / 100, b.b + (s.b - b.b) * w / 100});
        }
}

void DrawChest(Canvas& c, int frame, const Look& lk, int* rim_x, int* rim_y, int* lid_state) {
    const int h = HopIndex(frame);
    const Hop* hop = h >= 0 ? &kHop[h] : nullptr;
    const int step = frame % 4;
    const int bob = hop ? 0 : (step == 1 || step == 3 ? 1 : 0);
    const int dy = (hop ? hop->dy : 0) + bob;
    const int sole = lk.bottom - dy;
    const int legs = 4;
    const int squash = hop ? hop->squash : 0, stretch = hop ? hop->stretch : 0;
    const int bh = 13 - squash + stretch;
    const int bw = 24 + (squash >= 2 ? 2 : 0) - (stretch ? 1 : 0);
    const int x0 = lk.cx - bw / 2;
    const int body_top = sole - legs - bh;
    // feet
    int lift_l = 0, lift_r = 0;
    if (hop) {
        lift_l = lift_r = hop->dy > 0 ? 1 : 0;
    } else {
        lift_l = (step == 2) ? 2 : (step == 1 || step == 3 ? 1 : 0);
        lift_r = (step == 0) ? 2 : (step == 1 || step == 3 ? 1 : 0);
    }
    const int fx_spread = squash >= 2 ? 1 : 0;
    Foot(c, lk.cx - 9 - fx_spread, sole, lift_l);
    Foot(c, lk.cx + 4 + fx_spread, sole, lift_r);
    // body
    const bool blink = !hop && (frame == 20 || frame == 21 || frame == 62);
    BodyAndFace(c, x0, bw, body_top, bh, hop, blink, 0);
    const int lid = hop ? hop->lid : 0;
    *lid_state = lid;
    *rim_x = lk.cx;
    *rim_y = body_top;
    // the opening
    if (lid >= 1) {
        const int open_h = lid == 1 ? 2 : (lid == 2 ? 3 : 4);
        c.Rect(x0 + 1, body_top - open_h, bw - 2, open_h, kOutline);
        c.Rect(x0 + 2, body_top - open_h + 1, bw - 4, open_h - 1, kInside);
        // light from inside
        const int gx = lk.cx;
        c.Rect(gx - 4, body_top - 1, 9, 1, kEmG);
        if (lid >= 2)
            c.Rect(gx - 6, body_top - 2, 13, 1, {0x6c, 0xe0, 0x8a});
        if (lid == 1) {
            LidClosed(c, x0, bw, body_top - 8 - 2);
        } else if (lid == 2) {
            LidSlab(c, x0, bw, body_top - 3 - 8, 7, 1);
        } else {
            LidSlab(c, x0, bw, body_top - 4 - 6, 5, 3);
        }
    } else {
        LidClosed(c, x0, bw, body_top - 8);
    }
    // the clasp across the seam (closed) or on the body (open)
    const int lx = lk.cx - 2;
    if (lid == 0) {
        c.Rect(lx, body_top - 3, 4, 6, kOutline);
        c.Rect(lx + 1, body_top - 2, 2, 4, kGold);
        c.Put(lx + 1, body_top - 2, kGoldLt);
        c.Put(lx + 2, body_top + 1, kGoldDk);
        c.Put(lx + 1, body_top + 0, kOutline);
    } else {
        c.Rect(lx, body_top, 4, 3, kOutline);
        c.Rect(lx + 1, body_top, 2, 2, kGold);
        c.Put(lx + 1, body_top, kGoldLt);
    }
}

} // namespace

void RenderScene(int frame, std::uint8_t* rgba) {
    frame = Mod(frame, kFrames);
    static_assert(kFrames % 12 == 0 && kFrames % 4 == 0 && kFrames % 6 == 0 && (kFrames * 2) % 24 == 0 && (kFrames * 2) % 144 == 0, "loop must close");
    Canvas c;
    DrawWall(c, frame);
    DrawFloor(c, frame);
    // torches: the body behind the flame, the lights
    Light ls[5];
    int nl = 0;
    const int fl = frame % 12;
    for (int j = -1; j <= 3; ++j) {
        const int tx = TorchX(j, frame);
        if (tx < -16 || tx > kSceneW + 16)
            continue;
        DrawTorchBody(c, tx);
        ls[nl++] = {tx, kTorchBase - 5, 1.0f + static_cast<float>(kFlick[fl]) / 100.0f};
    }
    // chest geometry
    const Look lk{80, 86};
    LightPass(c, ls, nl);
    // flames are emissive: after the light pass
    for (int j = -1; j <= 3; ++j) {
        const int tx = TorchX(j, frame);
        if (tx < -16 || tx > kSceneW + 16)
            continue;
        DrawFlame(c, tx, kFlameSeq[fl]);
    }
    // the shadow under the chest, smaller when it is high
    {
        const int h = HopIndex(frame);
        const int dy = h >= 0 ? kHop[h].dy : 0;
        const float hw = 14.0f - static_cast<float>(dy) * 0.35f;
        Shadow(c, lk.cx, lk.bottom, std::max(7.0f, hw), dy > 10 ? 0.6f : 0.9f);
    }
    // dust behind the feet while trotting (a puff every 4 frames, three alive at a time)
    for (int k = 0; k < 2; ++k) {
        const int age = frame % 4 + 4 * k;
        const int spawn = Mod(frame - age, kFrames);
        const int hs = HopIndex(spawn);
        if (hs >= 0 && hs < 14)
            continue;
        Puff(c, lk.cx - 15 - age * 2, lk.bottom - 3, age);
    }
    // landing puffs
    {
        const int h = HopIndex(frame);
        if (h >= 13 && h <= 17) {
            const int a = (h - 13) * 2;
            Puff(c, lk.cx - 14 - a, lk.bottom - 3, a);
            Puff(c, lk.cx + 14 + a, lk.bottom - 3, a);
        }
    }
    int rim_x = 0, rim_y = 0, lid_state = 0;
    DrawChest(c, frame, lk, &rim_x, &rim_y, &lid_state);
    // emerald and light from the open chest
    const int h = HopIndex(frame);
    if (lid_state >= 1) {
        const float add[3] = {10.0f, 70.0f, 26.0f};
        Glow(c, rim_x, rim_y - 6, 24.0f, add, lid_state >= 2 ? 1.0f : 0.5f);
    }
    if (h >= 0 && kHop[h].em >= 0) {
        const int ey = rim_y - 11 - kHop[h].em;
        const int ex = rim_x + kEmXo[h];
        Emerald(c, ex, ey, kHop[h].spin);
        // sparkles around it, a few frames each
        const float addg[3] = {20.0f, 60.0f, 28.0f};
        Glow(c, ex, ey + 5, 14.0f, addg, 0.6f);
        const int s = h * 7;
        Sparkle(c, ex - 9 + (s % 5), ey + 1 + (s % 7) % 5, 1, kEmLt);
        Sparkle(c, ex + 8 - (s % 3), ey + 6 + (s % 4), (h % 2) + 1, kGoldLt);
    }
    if (h == 14) { // the flash as it drops in
        Sparkle(c, rim_x, rim_y - 3, 2, kGoldLt);
        Sparkle(c, rim_x - 7, rim_y - 6, 1, kEmLt);
        Sparkle(c, rim_x + 8, rim_y - 7, 1, kEmLt);
    }
    // the stone frame of the picture: two lines and a rivet in each corner
    for (int x = 0; x < kSceneW; ++x) {
        c.Put(x, 0, kStoneLine);
        c.Put(x, kSceneH - 1, kStoneLine);
        c.Put(x, 1, kStoneIn);
        c.Put(x, kSceneH - 2, kStoneIn);
    }
    for (int y = 0; y < kSceneH; ++y) {
        c.Put(0, y, kStoneLine);
        c.Put(kSceneW - 1, y, kStoneLine);
        c.Put(1, y, kStoneIn);
        c.Put(kSceneW - 2, y, kStoneIn);
    }
    for (int k = 0; k < 4; ++k) {
        const int x = (k & 1) ? kSceneW - 6 : 3, y = (k & 2) ? kSceneH - 6 : 3;
        c.Rect(x, y, 3, 3, kStoneLine);
        c.Put(x + 1, y + 1, kStoneIn);
    }
    for (int y = 0; y < kSceneH; ++y)
        for (int x = 0; x < kSceneW; ++x) {
            std::uint8_t* p = rgba + (static_cast<std::size_t>(y) * kSceneW + static_cast<std::size_t>(x)) * 4;
            p[0] = static_cast<std::uint8_t>(Clamp8(c.rgb[y][x][0]));
            p[1] = static_cast<std::uint8_t>(Clamp8(c.rgb[y][x][1]));
            p[2] = static_cast<std::uint8_t>(Clamp8(c.rgb[y][x][2]));
            p[3] = 255;
        }
}

} // namespace McdLoad
