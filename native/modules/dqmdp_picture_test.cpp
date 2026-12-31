// SPDX-License-Identifier: GPL-3.0-or-later
// Host tests for dqmdp_picture and the map table: keys, drawing, fog. All pictures here are made up.
#include <cmath>
#include <cstdio>

#include "dqmdp_picture.h"

using namespace dqmdp;
static int failures = 0;
#define CHECK(c) do { if (!(c)) { std::printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #c); ++failures; } } while (0)

namespace {
Image Solid(u32 w, u32 h, u8 r, u8 a = 255) { Image i{w, h, {}}; for (u32 n = 0; n < w * h; ++n) i.rgba.insert(i.rgba.end(), {r, 0, 0, a}); return i; }
const u8* At(const Image& i, u32 x, u32 y) { return &i.rgba[4 * (y * i.width + x)]; }

void KeyRoundTrip() {
    PictureKey k; k.map = 11; k.season = 2; k.floor = 3; k.hidden.assign(13, false); k.hidden[0] = k.hidden[12] = true;
    k.columns = 38; k.rows = 45; k.wide = 81; k.high = 96; k.seen.emplace(81 * 96, false); (*k.seen)[0] = (*k.seen)[37 * 96 + 47] = (*k.seen)[81 * 96 - 1] = true;
    const std::string t = WriteKey(k); const auto back = ReadKey(t); CHECK(back && *back == k); CHECK(t.size() < 2000);
    PictureKey plain; plain.map = 0; const auto p = ReadKey(WriteKey(plain)); CHECK(p && *p == plain && !p->seen);
}
void BrokenKeysAreRefused() {
    for (const char* t : {"", "11", "11/0/0", "x/0/0//", "11/4/0//", "11/0/9//", "11/0/0//38,45,81,96,A", "11/0/0//38,45,900,900,A", "11/0/0/*/"}) CHECK(!ReadKey(t));
}
void GroundIsDrawnUpright() {
    Image tex = Solid(4, 4, 10); for (u32 x = 0; x < 4; ++x) tex.rgba[4 * x] = 200; // Unity's first row = the bottom
    Image out{4, 4, std::vector<u8>(64)}; DrawPart(out, 100.f, {0, 0, 100, 100, 0, 0, -1, 0, -1}, tex);
    CHECK(At(out, 1, 3)[0] == 200 && At(out, 1, 0)[0] == 10 && At(out, 0, 0)[3] == 255);
}
void SmallPartLandsWhereTheWorldSays() {
    Image out{100, 100, std::vector<u8>(40000)}; DrawPart(out, 100.f, {30, 20, 10, 4, 0, 0, -1, 0, 0}, Solid(8, 8, 90)); // 30 m east, 20 m north
    CHECK(At(out, 80, 30)[0] == 90 && At(out, 80, 30)[3] == 255); CHECK(At(out, 80, 34)[3] == 0 && At(out, 70, 30)[3] == 0 && At(out, 20, 70)[3] == 0);
    Image turned{100, 100, std::vector<u8>(40000)}; DrawPart(turned, 100.f, {30, 20, 10, 4, 90, 0, -1, 0, 0}, Solid(8, 8, 90));
    CHECK(At(turned, 80, 34)[3] == 255 && At(turned, 84, 30)[3] == 0);
}
void ClearPixelsLeaveTheGround() {
    Image out = Solid(10, 10, 50); DrawPart(out, 10.f, {0, 0, 10, 10, 0, 0, -1, 0, 0}, Solid(4, 4, 250, 0)); CHECK(At(out, 5, 5)[0] == 50);
    DrawPart(out, 10.f, {0, 0, 10, 10, 0, 0, -1, 0, 0}, Solid(4, 4, 250, 128)); CHECK(std::abs(At(out, 5, 5)[0] - 150) < 3 && At(out, 5, 5)[3] == 255);
}
PictureKey Plains() { // the grid the game had after the first steps on the plains: standing at (35.8, 96.8)
    PictureKey k; k.map = 11; k.columns = 38; k.rows = 45; k.wide = 81; k.high = 96; k.seen.emplace(81 * 96, false);
    for (int c = 37; c <= 42; ++c) for (int r = 47; r <= 52; ++r) (*k.seen)[c * 96 + r] = true;
    return k;
}
void FogClearsAroundThePlayer() {
    const PictureKey k = Plains();
    CHECK(Visible(k, 35.8f, 96.8f) == 1.f); CHECK(Visible(k, 30.f, 90.f) == 1.f);  // between cells too
    CHECK(Visible(k, -20.f, 40.f) == 1.f && Visible(k, -45.f, 40.f) == 0.f);     // first cell and beyond it
    CHECK(Visible(k, 80.f, 140.f) == 1.f && Visible(k, 105.f, 140.f) == 0.f); CHECK(Visible(k, -400.f, 700.f) == 0.f);
    CHECK(Visible(PictureKey{}, 5.f, 5.f) == 1.f); // a place without fog
}
void FogHidesThePicture() {
    const Map* m = FindMap(11); CHECK(m && m->fog); if (!m) return;
    Image out = Solid(1024, 1024, 77); HideUnexplored(out, *m, Plains());
    const auto px = [&](float x, float z) { return At(out, u32((x - m->cx) / m->size * 1024 + 512), u32(512 - (z - m->cz) / m->size * 1024)); };
    CHECK(px(35.8f, 96.8f)[3] == 255 && px(35.8f, 96.8f)[0] == 77); CHECK(px(-60, 90)[3] == 0 && px(35, 180)[3] == 0 && px(-300, 500)[3] == 0);
}
void ViewFitsWhatIsExplored() {
    const Map* m = FindMap(11); CHECK(m); if (!m) return; const Bounds b = ViewOf(*m, Plains()); // explored: x -42..102, z 18..162
    CHECK(b.x0 <= -42 && b.x1 >= 102 && b.z0 <= 18 && b.z1 >= 162); CHECK(std::abs(b.x1 - b.x0 - 360) < 1 && std::abs(b.z1 - b.z0 - 230) < 1); // never closer than the picture is sharp
    CHECK(b.x0 >= m->x0 && b.x1 <= m->x1 && b.z0 >= m->z0 && b.z1 <= m->z1);
    PictureKey wide = Plains(); (*wide.seen)[20 * 96 + 80] = true; const Bounds w = ViewOf(*m, wide); CHECK(w.x0 <= -382 && w.z1 >= 722 && w.x1 >= 102 && w.z0 <= 18 && w.x1 < 200); // grows with it
    PictureKey none; none.seen.emplace(); const Bounds all = ViewOf(*m, none); CHECK(all.x0 == m->x0 && all.x1 == m->x1 && all.z0 == m->z0 && all.z1 == m->z1);
    const Map* t = FindMap(0); const Bounds town = ViewOf(*t, PictureKey{}); CHECK(town.x0 == t->x0 && town.z1 == t->z1);
}
void TableMakesSense() {
    const Map* t = FindMap(0); CHECK(t && t->size == 128 && t->cx == 10 && t->cz == 40 && !t->fog); CHECK(!FindMap(5) && !FindMap(-1));
    int maps = 0;
    for (int id = 0; id < 400; ++id) if (const Map* m = FindMap(id)) {
        ++maps; bool ground[4] = {};
        for (int i = 0; i < m->parts; ++i) { const Part& p = kPartTable[m->part + i]; const Pin& n = kPinTable[p.pin];
            CHECK(p.w > 0 && p.h > 0 && p.floor <= m->floors && n.width <= 2048 && n.height <= 2048 && n.bytes >= ((n.width + n.block - 1) / n.block) * ((n.height + n.block - 1) / n.block) * 16u);
            if (p.name < 0) for (int s = 0; s < 4; ++s) ground[s] |= p.season < 0 || p.season == s; }
        CHECK(ground[0]); CHECK(m->size > 0 && m->x1 > m->x0 && m->z1 > m->z0);
    }
    CHECK(maps == 97);
}
void PartsFollowSeasonFloorAndStory() {
    const Map* t = FindMap(0); PictureKey k; k.map = 0; k.season = 2; k.hidden.assign(t->parts, false); int shown = 0, ground = 0;
    for (int i = 0; i < t->parts; ++i) if (PartShown(*t, i, k)) { ++shown; ground += kPartTable[t->part + i].name < 0; }
    CHECK(ground == 1 && shown == 2); // autumn's ground and the tower
    for (int i = 0; i < t->parts; ++i) if (kPartTable[t->part + i].name >= 0) { k.hidden[i] = true; CHECK(!PartShown(*t, i, k)); }
}
} // namespace

int main() {
    KeyRoundTrip(); BrokenKeysAreRefused(); GroundIsDrawnUpright(); SmallPartLandsWhereTheWorldSays(); ClearPixelsLeaveTheGround();
    FogClearsAroundThePlayer(); FogHidesThePicture(); ViewFitsWhatIsExplored(); TableMakesSense(); PartsFollowSeasonFloorAndStory();
    std::printf(failures ? "picture: %d FAILED\n" : "picture: ok\n", failures);
    return failures != 0;
}
