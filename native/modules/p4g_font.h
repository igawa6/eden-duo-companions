// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
// The game's own lettering: data_e.cpk -> init.bin (Atlus PAK) -> system/font/font0.fnt, 64x64 4bpp
// glyphs decoded by p5r_font.h. Unlike p5r_font::BuildAtlas this one packs only the glyphs that
// exist, so a code point run that reaches Cyrillic does not cost a mostly empty atlas.
#include "core/mods/modules/dsmod_module_sdk.h"
#include "p4g_text.h"
#include "p5r_font.h"
#include "p5r_romfs_assets.h"
#include <algorithm>
#include <string>
#include <vector>

namespace p4g_font {

constexpr uint32_t First = 0x20, Last = 0x451, Wanted = 176, Columns = 16;

/// data_e.cpk -> init.bin -> one member.
inline bool ReadInit(const EdenDsmodHostApi& host, const char* member, std::vector<uint8_t>& out) {
    out.clear();
    if (!host.read_romfs) return false;
    p5r_assets::Cpk cpk;
    p5r_assets::Cpk::Entry entry;
    std::vector<uint8_t> init;
    std::vector<p5r_assets::PakEntry> members;
    if (!cpk.Open(p5r_assets::HostReader(host), "data_e.cpk") || !cpk.Find("init.bin", entry) ||
        entry.extract > (size_t(64) << 20) || !cpk.ReadEntry(entry, init) || !p5r_assets::ParsePak(init, members))
        return false;
    const auto file = p5r_assets::PakFind(members, member);
    out.assign(file.begin(), file.end());
    return !out.empty();
}

/// True for the Russian mod's font. The orders are told apart by glyph widths: glyphs 41, 73 and 76
/// are the narrow I, i and l of the retail order, and the full-width И, и/й-sized letters of the mod's.
inline bool IsRussian(const p5r_font::Decoded& f) {
    if (f.count < 128) return false;
    auto width = [&](size_t g) { return f.cuts[g][1] - f.cuts[g][0]; };
    const int digit = width(16); // "0" has the same place in both
    return width(41) * 10 > digit * 7 && width(73) * 10 > digit * 7 && width(76) * 10 > digit * 7;
}

struct Result { p5r_font::Atlas atlas; bool russian{}; };

/// The translation's font was redrawn on a background that is not quite empty: drop that haze.
inline uint8_t Ink(uint8_t v) { return v <= 24 ? 0 : uint8_t((v - 24) * 255 / 231); }

inline bool Build(const std::vector<uint8_t>& file, Result& out) {
    p5r_font::Decoded f;
    if (!p5r_font::Decode(file.data(), file.size(), f, Wanted)) return false;
    out.russian = IsRussian(f);
    auto& a = out.atlas;
    a = {};
    const size_t cell = size_t(f.cell_w) * f.cell_h;
    auto rows = [&](int g, uint32_t& top, uint32_t& bottom) {
        top = f.cell_h; bottom = 0;
        for (uint32_t y = 0; y < f.cell_h; ++y)
            for (uint32_t x = 0; x < f.cell_w; ++x)
                if (f.coverage[size_t(g) * cell + y * f.cell_w + x] > 100) { top = std::min(top, y); bottom = y + 1; break; }
        return bottom > top;
    };
    uint32_t top{}, baseline{};
    if (!rows(p4g_text::Glyph('H', out.russian), top, baseline)) return false;
    a.line_height = baseline - top;
    // Lower every glyph by what rises above cap height (the marks of Ё and Й), so text stays inside
    // the widget the host repaints.
    uint32_t highest = top;
    for (uint32_t cp : {uint32_t('b'), uint32_t('d'), uint32_t('l'), uint32_t(0x401), uint32_t(0x419)}) {
        uint32_t t{}, b{};
        const int g = p4g_text::Glyph(cp, out.russian);
        if (g >= 0 && uint32_t(g) < f.count && rows(g, t, b)) highest = std::min(highest, t);
    }
    const uint32_t overshoot = std::min<uint32_t>(top - highest, 8);
    a.width = Columns * f.cell_w;
    a.height = (f.count + Columns - 1) / Columns * f.cell_h;
    a.rgba.assign(size_t(a.width) * a.height * 4, 0xff);
    for (size_t i = 3; i < a.rgba.size(); i += 4) a.rgba[i] = 0;
    for (uint32_t g = 0; g < f.count; ++g)
        for (uint32_t y = 0; y < f.cell_h; ++y)
            for (uint32_t x = 0; x < f.cell_w; ++x)
                a.rgba[((size_t(g / Columns) * f.cell_h + y) * a.width + g % Columns * f.cell_w + x) * 4 + 3] =
                    Ink(f.coverage[g * cell + y * f.cell_w + x]);
    a.glyphs.resize(Last - First + 1);
    for (uint32_t cp = First; cp <= Last; ++cp) {
        const int g = p4g_text::Glyph(cp, out.russian);
        if (g < 0 || uint32_t(g) >= f.count) continue;
        auto& k = a.glyphs[cp - First];
        if (cp == ' ') { k.advance = uint16_t((f.cell_w * 7 + 12) / 25); continue; }
        const auto [left, right] = f.cuts[size_t(g)];
        k.x = uint16_t(g % int(Columns) * f.cell_w + left);
        k.y = uint16_t(g / int(Columns) * f.cell_h);
        k.w = uint16_t(right - left);
        k.h = uint16_t(f.cell_h);
        k.bearing_y = int16_t(baseline - overshoot);
        k.advance = uint16_t(right - left);
    }
    a.glyphs[0xa0 - First] = a.glyphs[0];
    return true;
}
inline bool Load(const EdenDsmodHostApi& host, Result& out) {
    std::vector<uint8_t> file;
    return ReadInit(host, "system/font/font0.fnt", file) && Build(file, out);
}

} // namespace p4g_font
