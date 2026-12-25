// Host test for dq11_ui and dq11_font: a made-up picture, and the pinned tables' own consistency. No game data.
#include "dq11_ui.h"

#undef NDEBUG
#include <cassert>
#include <cstdio>
#include <cstring>
#include <set>

#include "dq11_maps.h"
#include "dq11_pickups.h"
#include "dq11_test_files.h"

using namespace dq11;
using namespace dq11::test;

namespace {

/// A BC7 mode 5 block of one opaque colour: 7-bit colour end points both `c`, alpha 255.
void SolidBc7(u8* at, u32 r, u32 g, u32 b) {
    std::memset(at, 0, 16);
    int bit = 0;
    const auto put = [&](u32 v, int n) {
        for (int i = 0; i < n; ++i, ++bit) at[bit / 8] |= static_cast<u8>((v >> i & 1) << (bit % 8));
    };
    put(1u << 5, 6), put(0, 2); // mode 5, no rotation
    for (u32 v : {r, g, b}) put(v, 7), put(v, 7);
    put(255, 8), put(255, 8);
}

Bytes Picture(u32 w, u32 h, TexPin* pin) {
    const u32 format_at = 40, data_at = format_at + 7 + 36, n = w * h;
    Bytes b(data_at + n + 8, 0xEE);
    Put32(b, format_at - 16, w), Put32(b, format_at - 12, h), Put32(b, format_at - 8, 1), Put32(b, format_at - 4, 7);
    std::memcpy(b.data() + format_at, "PF_BC7", 7);
    Put32(b, data_at - 20, 0x48), Put32(b, data_at - 16, n), Put32(b, data_at - 12, n);
    for (u32 i = 0; i < n / 16; ++i) SolidBc7(b.data() + data_at + i * 16, i ? 0 : 127, 0, i ? 127 : 0);
    Put32(b, data_at + n, w), Put32(b, data_at + n + 4, h);
    *pin = {w, h, format_at, data_at, n};
    return b;
}

void Pictures() {
    TexPin pin;
    const Bytes file = Picture(8, 4, &pin);
    const auto img = DecodeUiTexture(file, pin);
    assert(img && img->width == 8 && img->height == 4);
    assert(img->rgba[0] == 255 && img->rgba[2] == 0 && img->rgba[3] == 255);                // first block red
    assert(img->rgba[4 * 4] == 0 && img->rgba[4 * 4 + 2] == 255 && img->rgba[4 * 4 + 3] == 255); // second blue
    std::string why;
    TexPin p = pin;
    p.width = 12;
    assert(!DecodeUiTexture(file, p, &why) && why == "picture pin layout");
    p = pin, p.width = 6;
    assert(!DecodeUiTexture(file, p, &why) && why == "picture pin size");
    Bytes bad = file;
    bad.pop_back();
    assert(!DecodeUiTexture(bad, pin, &why) && why == "picture too short");
    bad = file, bad[pin.format_at + 5] = '5';
    assert(!DecodeUiTexture(bad, pin, &why) && why == "picture format");
    bad = file, bad[pin.data_at - 20] = 1;
    assert(!DecodeUiTexture(bad, pin, &why) && why == "picture bulk header");
    bad = file, bad[pin.data_at + pin.data_bytes] = 1;
    assert(!DecodeUiTexture(bad, pin, &why) && why == "picture trailer");
}

void Pointer() {
    Image a{64, 64, std::vector<u8>(64 * 64 * 4)};
    for (u32 y = 10; y < 40; ++y) a.rgba[(y * 64 + 32) * 4 + 3] = a.rgba[(y * 64 + 33) * 4 + 3] = 255; // an upright bar
    const Image p = PointerPicture(a);
    assert(p.width == kPointerSide && p.height == kPointerSide);
    const auto alpha = [&](u32 x, u32 y) { return int(p.rgba[(y * kPointerSide + x) * 4 + 3]); };
    assert(alpha(80, 58) == 255 && alpha(80, 59) == 0 && alpha(80, 80) == 0); // its foot 22 px above the middle
    assert(PointerPicture(Image{}).rgba.empty());
}

void Tables() {
    std::set<std::string> names;
    for (const auto& u : kUi) {
        assert(names.insert(u.name).second);
        assert(u.pak < std::size(kPakPaths) && u.first_block + u.block_count <= std::size(kUiBlocks));
        assert(u.tex.data_bytes == u.tex.width * u.tex.height && u.tex.data_at + u.tex.data_bytes + 8 <= u.raw);
    }
    for (const char* n : {"window", "line", "check", "pointer", "hero", "chest", "sparkle", "gather", "pot", "book", "gold"})
        assert(FindUi(n) >= 0);
    assert(FindUi("") < 0 && FindUi("nothing") < 0);
    static_assert(std::size(kItemIcon) == std::size(kItemNameAt) && std::size(kRowTitleAt) == std::size(kRows));
    for (const auto i : kItemIcon) assert(i < std::size(kUi));
    for (const auto at : kRowTitleAt) assert(at + 4 < kTitleText.raw);
    // the parts of one map have names of their own: Cobblestone Tor's face, path and summit share a picture
    const auto title = [](std::string_view row) {
        for (std::size_t i = 0; i < std::size(kRows); ++i)
            if (row == kRows[i].row) return kRowTitleAt[i];
        return 0u;
    };
    assert(title("D01_3F_01") && title("D01_3F_02") && title("D01_3F_03"));
    assert(title("D01_3F_01") != title("D01_3F_02") && title("D01_3F_02") != title("D01_3F_03") && title("D01_3F_01") != title("D01_3F_03"));
}

void Greys() {
    Image m{2, 1, {200, 40, 40, 255, 255, 255, 255, 0}};
    Grey(m);
    assert(m.rgba[0] == m.rgba[1] && m.rgba[1] == m.rgba[2] && m.rgba[0] < 60 && m.rgba[3] == 204);
    assert(m.rgba[4] == 153 && m.rgba[7] == 0);
}

void Fonts() {
    assert(!RasteriseFont({}) && !RasteriseFont(Bytes(4096, 0)));
    FontAtlas f;
    f.coverage.assign(std::size_t{kFontSide} * kFontSide, 0);
    f.coverage[5] = 77;
    const Image page = FontPage(f);
    assert(page.rgba[5 * 4] == 255 && page.rgba[5 * 4 + 3] == 77 && page.rgba[3] == 0);
}

} // namespace

int main() {
    Pictures();
    Pointer();
    Tables();
    Greys();
    Fonts();
    std::puts("dq11 ui: ok");
}
