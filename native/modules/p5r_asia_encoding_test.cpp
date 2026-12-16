// SPDX-License-Identifier: GPL-3.0-or-later

#include "p5r_romfs_assets.h"

#include <array>
#include <cassert>
#include <string>

int main() {
    using p5r_assets::DecodeAtlusText;
    using p5r_assets::TextEncoding;

    // The same bytes are U+00E9 in the Western table and U+03C8 in the SC table.
    constexpr std::array<uint8_t, 2> glyph{0x84, 0x9e};
    std::string text;
    assert(DecodeAtlusText(glyph, text, {}, TextEncoding::Western));
    assert(text == "\xc3\xa9");
    assert(DecodeAtlusText(glyph, text, {}, TextEncoding::SimplifiedChinese));
    assert(text == "\xcf\x88");
    assert(DecodeAtlusText(glyph, text));
    assert(text == "\xc3\xa9");
}
