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

void Guests() {
    for (const auto& g : kGuests) { // each has its picture, with the head inside
        const int i = FindUi(std::string("guest-") + g.id);
        assert(i >= 0 && g.left + g.side <= kUi[i].tex.width && g.top + g.side <= kUi[i].tex.height && FindGuest(g.id) == &g);
    }
    assert(!FindGuest("GN99999") && !FindGuest(""));
    Image wide{64, 32, std::vector<u8>(64 * 32 * 4, 200)};
    wide.rgba[(4 * 64 + 40) * 4] = 7;
    const auto head = HeadOf(wide, {"x", 24, 0, 32});
    const auto alpha = [&](int x, int y) { return head.rgba[static_cast<std::size_t>(y * 32 + x) * 4 + 3]; };
    assert(head.width == 32 && head.height == 32 && head.rgba[(4 * 32 + 16) * 4] == 7);
    assert(alpha(16, 0) == 200 && alpha(16, 31) == 0 && alpha(0, 5) == 0 && alpha(31, 5) == 0 && alpha(2, 5) == 100 && alpha(16, 16) == 200);
    assert(HeadOf(wide, {"x", 40, 0, 32}).rgba.empty() && HeadOf(wide, {"x", 0, 8, 32}).rgba.empty() && HeadOf(wide, {"x", 0, 0, 4}).rgba.empty());
}
void Widths() {
    FontAtlas font;
    font.glyphs.resize(0x2027 - kFontFirst); // every letter 10 wide in every size
    for (auto& g : font.glyphs) g.advance = 10;
    assert(TextWidth(font, "Imp A", 4) == 50 && TextWidth(font, "", 4) == 0 && TextWidth(font, "Imp", 7) == 30 && TextWidth(font, "\xC3\xA9t\xC3\xA9", 4) == 30);
    assert(LineCount(font, "Slime", 4, 50) == 1 && LineCount(font, "one two three", 4, 70) == 2 && LineCount(font, "one two three", 4, 40) == 3 && LineCount(font, "", 4, 10) == 1);
    using Two = std::pair<std::string, std::string>;
    assert(InTwo(font, "vicious hard-boiled egg A", 3) == Two("vicious", "hard-boiled egg A") || InTwo(font, "vicious hard-boiled egg A", 3) == Two("vicious hard-boiled", "egg A"));
    assert(InTwo(font, "a big slime B", 3) == Two("a big", "slime B") && InTwo(font, "Slime", 3) == Two("Slime", ""));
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
    f.coverage.assign(std::size_t{kFontSide} * kFontSide * 2, 0);
    f.coverage[5] = 77, f.coverage[std::size_t{kFontSide} * kFontSide + 6] = 78;
    const Image page = FontPage(f, 0), next = FontPage(f, 1);
    assert(page.rgba[5 * 4] == 255 && page.rgba[5 * 4 + 3] == 77 && page.rgba[3] == 0);
    assert(next.rgba[6 * 4 + 3] == 78 && next.rgba[5 * 4 + 3] == 0 && FontPage(f, 2).rgba.empty() && FontPage(f, kFontPages).rgba.empty());
    // the letters of other sizes: 'A' at 5 is place 33 of the second block
    assert(Sized("A b", 4) == "A b" && Sized("A", 10) == "A" && Sized("", 7).empty());
    assert(Sized("A", 5) == "\xC9\xA9" && Sized("A", 3) == "\xC6\xA1"); // U+0269, U+01A1
    assert(Sized("A A", 5) == "\xC9\xA9\xCA\xA7 \xC9\xA9");             // U+02A7 before the plain space
    assert(Sized("\xC3\xA9", 5) == "\xCB\xB1");                         // e acute: U+02F1
    assert(Sized("\xE2\x80\x99", 3) == "\xC9\x83");                     // a right quote: U+0243
    assert(Sized("\xC5\x8D", 5) == "\xC5\x8D" && Sized("\xE2\x99\xA5", 9) == "\xE2\x99\xA5"); // none of their own
}

} // namespace

int main() {
    Pictures();
    Pointer();
    Tables();
    Greys();
    Guests();
    Widths();
    Fonts();
    std::puts("dq11 ui: ok");
}
