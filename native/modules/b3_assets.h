// SPDX-License-Identifier: GPL-3.0-or-later
// Bayonetta 3 (1.2.0) asset reader: PKZ archives, DAT bundles, UVD sprite tables, XT1 textures
// (ASTC / BC3, block linear), MCD glyph sheets, FTB fonts and PTD text. Everything is read from the
// player's own game files at run time; nothing of the game ships with the companion.
#pragma once
#include <cstddef>
#include <cstdint>
#include <functional>
#include <map>
#include <memory>
#include <string>
#include <string_view>
#include <vector>

namespace b3 {
using u8 = std::uint8_t;
using u16 = std::uint16_t;
using u32 = std::uint32_t;
using u64 = std::uint64_t;
using Bytes = std::vector<u8>;

/// Straight-alpha RGBA8 picture.
struct Image {
    int w = 0, h = 0;
    Bytes px;
    Image() = default;
    Image(int w_, int h_) : w(w_), h(h_), px(std::size_t(w_) * h_ * 4) {}
    explicit operator bool() const { return w > 0 && h > 0; }
    u8* at(int x, int y) { return &px[(std::size_t(y) * w + x) * 4]; }
    const u8* at(int x, int y) const { return &px[(std::size_t(y) * w + x) * 4]; }
};

/// read(path, offset, out, size) -> bytes read; out == nullptr returns the file size.
using RomfsRead = std::function<std::size_t(const char*, u64, void*, std::size_t)>;
/// astc(w, h, bw, bh, in, in_size, out, out_size)
using AstcDecode = std::function<bool(u32, u32, u32, u32, const u8*, std::size_t, u8*, std::size_t)>;

struct Glyph {
    int sheet = -1; // index into Assets::kUi
    int x = 0, y = 0, w = 0, h = 0;
    int advance = 0;
};

class Assets {
public:
    Assets(RomfsRead read, AstcDecode astc) : read_(std::move(read)), astc_(std::move(astc)) {}

    /// A named sprite of the UI bundles (core_, hud_, menu_, title_...). Empty image when missing.
    Image Sprite(std::string_view name);
    /// Glyph picture (white, alpha = coverage) of an in-game message font: 4 = display, 10 = serif, 7 = sans.
    Image GlyphImage(int font, char32_t c, int* advance);
    /// Glyph picture from the full Latin fallback font (font_02).
    Image FallbackGlyph(char32_t c);
    /// UI text by its label ("COP_NAME_WP_B_002"); empty when missing.
    const std::string& Text(const std::string& label);
    /// Drops decoded bundles (they are read again on demand).
    void Trim();
    const std::string& error() const { return error_; }
    bool ok() const { return ok_; }

private:
    struct Tex { u32 fmt = 0, w = 0, h = 0, bhl = 0; std::size_t off = 0, size = 0; u32 id = 0; };
    struct Spr { u32 tex = 0; int x = 0, y = 0, w = 0, h = 0; };
    struct Bundle {
        bool tried = false, ok = false;
        std::map<std::string, Spr, std::less<>> sprites;
        std::vector<Tex> tex, mess;
        std::map<u32, Glyph> glyphs; // font << 16 | char
        Bytes dtt;
        std::size_t main_off = 0, mess_off = 0;
    };
    static constexpr int kUi = 4;
    Bundle ui_[kUi];
    struct { bool tried = false; std::map<u16, Glyph> g; std::vector<Tex> tex; Bytes dtt; std::size_t off = 0; } fb_;
    std::map<u32, std::string> text_;
    bool text_tried_ = false;
    RomfsRead read_;
    AstcDecode astc_;
    std::string error_;
    bool ok_ = false;

    Bytes Entry(const char* archive, const char* name);
    bool LoadUi(int i, bool pixels);
    bool LoadFallback();
    void LoadText();
    Image Region(const Bytes& data, std::size_t base, const Tex& t, int x, int y, int w, int h);
};
} // namespace b3
