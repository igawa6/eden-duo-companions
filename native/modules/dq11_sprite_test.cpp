// Host test for dq11_sprite: made-up pictures, packed and not, and the table.
#include "dq11_sprite.h"

#include <cassert>
#include <cstdio>
#include <cstring>

#include "dq11_bestiary.h"

using namespace dq11;

namespace {
void Put(std::vector<u8>& to, u32 v) {
    for (int i = 0; i < 4; ++i) to.push_back(static_cast<u8>(v >> 8 * i));
}
std::vector<u8> Head(u32 w, u32 h) {
    std::vector<u8> f;
    Put(f, 1), Put(f, 12), Put(f, 12 + w * h * 4), Put(f, 4 + w * h * 4), Put(f, w | h << 16);
    return f;
}

void Unpacks() {
    // 4 x 4: clear, but for two red pixels in the second row
    const auto f = Head(4, 4);
    std::vector<u8> plain(64);
    for (const int p : {5, 6}) plain[static_cast<std::size_t>(p) * 4] = 200, plain[static_cast<std::size_t>(p) * 4 + 3] = 255;
    auto g = f; // nothing packed
    for (std::size_t i = 0; i < plain.size(); ++i) {
        if (i % 8 == 0) g.push_back(0);
        g.push_back(plain[i]);
    }
    const auto a = DecodeSprite(g);
    assert(a && a->width == 2 && a->height == 1 && a->rgba[0] == 200 && a->rgba[3] == 255 && a->rgba[4] == 200);
    // packed: a zero and 18 more copied from one back, another zero; the red pixel; the same pixel again from four back; zeros to the end
    auto k = f;
    for (const int b : {0x41, 0, 0xF0, 0, 0, 200, 0, 0, 255, 0x10, 3}) k.push_back(static_cast<u8>(b)); // 28 bytes of the picture
    for (const int b : {0x60, 0, 0xF0, 0, 0xE0, 0}) k.push_back(static_cast<u8>(b));
    const auto c = DecodeSprite(k);
    assert(c && c->rgba == a->rgba && c->width == 2);
    // damaged files
    assert(!DecodeSprite({}) && !DecodeSprite(f) && !DecodeSprite(std::span(g).first(g.size() - 1)));
    auto bad = f;
    for (const int b : {0x80, 0xF0, 9}) bad.push_back(static_cast<u8>(b)); // a copy from before the start
    assert(!DecodeSprite(bad));
    bad = g, bad[4] = 13;
    assert(!DecodeSprite(bad));
    bad = g, bad[16] = 0;
    assert(!DecodeSprite(bad));
    auto clear = f; // nothing in it
    for (int i = 0; i < 64; ++i) {
        if (i % 8 == 0) clear.push_back(0);
        clear.push_back(0);
    }
    assert(!DecodeSprite(clear));
}

void Fits() {
    const Image two{2, 1, {200, 0, 0, 255, 0, 100, 0, 255}};
    const auto on = SpriteOn(two, 8);
    const auto at = [&](u32 x, u32 y) { return &on.rgba[(y * 8 + x) * 4]; };
    assert(on.width == 8 && on.height == 8 && at(0, 0)[3] == 0 && at(0, 7)[3] == 0); // in the middle, above and below it nothing
    assert(at(0, 3)[0] == 200 && at(3, 5)[0] == 200 && at(4, 2)[1] == 100 && at(4, 2)[0] == 0 && at(7, 4)[3] == 255);
    const auto small = SpriteOn(Image{4, 4, std::vector<u8>(64, 255)}, 2);
    assert(small.rgba == std::vector<u8>(16, 255));
    assert(SpriteOn(Image{}, 4).rgba == std::vector<u8>(64, 0));
}

void Table() {
    for (int i = 0; i < static_cast<int>(std::size(kMonsters)); ++i) assert(SpriteOfEntry(i) >= 0 && SpriteOfEntry(i) < SpriteCount() && SpriteOf(kMonsters[i].id) == SpriteOfEntry(i));
    assert(SpriteOf("M005_E001_S01") == SpriteOf("M005_E001") && SpriteOf("M005_E001") >= 0);
    assert(SpriteOf("M999_E999") == -1 && SpriteOf("") == -1 && SpriteOfEntry(-1) == -1 && SpriteOfEntry(100000) == -1);
    std::string why;
    assert(!ReadSprite(0, [](const char*, u64, void*, std::size_t) { return std::size_t(0); }, &why) && !why.empty());
    assert(!ReadSprite(-1, {}) && !ReadSprite(SpriteCount(), {}));
}
} // namespace

int main() {
    Unpacks(), Fits(), Table();
    std::puts("dq11_sprite: ok");
}
