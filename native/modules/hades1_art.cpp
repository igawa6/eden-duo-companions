// SPDX-FileCopyrightText: Copyright 2026 Sickops
// SPDX-License-Identifier: GPL-3.0-or-later

#include "hades1_art.h"

#define STB_TRUETYPE_IMPLEMENTATION
#include "third_party/stb_truetype.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>

namespace Hades1 {
namespace {

std::vector<std::uint8_t> ReadRomfsBytes(const EdenDsmodHostApi& host, const char* path) {
    if (!host.read_romfs || !path)
        return {};
    std::vector<std::uint8_t> out;
    std::vector<std::uint8_t> chunk(65536);
    std::uint64_t off = 0;
    while (out.size() < 8 * 1024 * 1024) {
        const std::size_t got = host.read_romfs(host.userdata, path, off, chunk.data(), chunk.size());
        if (got == 0)
            break;
        out.insert(out.end(), chunk.begin(), chunk.begin() + got);
        off += got;
        if (got < chunk.size())
            break;
    }
    return out;
}

std::uint32_t ReadU32LE(const std::uint8_t* p) {
    return static_cast<std::uint32_t>(p[0]) | (static_cast<std::uint32_t>(p[1]) << 8) |
           (static_cast<std::uint32_t>(p[2]) << 16) | (static_cast<std::uint32_t>(p[3]) << 24);
}

std::int32_t ReadI32LE(const std::uint8_t* p) {
    return static_cast<std::int32_t>(ReadU32LE(p));
}

float ReadF32LE(const std::uint8_t* p) {
    const std::uint32_t u = ReadU32LE(p);
    float f = 0.0f;
    std::memcpy(&f, &u, sizeof(float));
    return f;
}

bool Read7BitU32(const std::vector<std::uint8_t>& b, std::size_t& p, std::uint32_t& out) {
    out = 0;
    for (int shift = 0; shift < 35; shift += 7) {
        if (p >= b.size())
            return false;
        const std::uint8_t c = b[p++];
        out |= static_cast<std::uint32_t>(c & 0x7Fu) << shift;
        if ((c & 0x80u) == 0)
            return true;
    }
    return false;
}

bool ReadUtf8Cp(const std::vector<std::uint8_t>& b, std::size_t& p, std::uint32_t& cp) {
    if (p >= b.size())
        return false;
    const std::uint8_t c0 = b[p++];
    if (c0 < 0x80u) {
        cp = c0;
        return true;
    }
    if ((c0 & 0xE0u) == 0xC0u) {
        if (p >= b.size())
            return false;
        cp = ((c0 & 0x1Fu) << 6) | (b[p++] & 0x3Fu);
        return true;
    }
    if ((c0 & 0xF0u) == 0xE0u) {
        if (p + 1 >= b.size())
            return false;
        const std::uint8_t c1 = b[p++];
        const std::uint8_t c2 = b[p++];
        cp = ((c0 & 0x0Fu) << 12) | ((c1 & 0x3Fu) << 6) | (c2 & 0x3Fu);
        return true;
    }
    if ((c0 & 0xF8u) == 0xF0u) {
        if (p + 2 >= b.size())
            return false;
        const std::uint8_t c1 = b[p++];
        const std::uint8_t c2 = b[p++];
        const std::uint8_t c3 = b[p++];
        cp = ((c0 & 0x07u) << 18) | ((c1 & 0x3Fu) << 12) | ((c2 & 0x3Fu) << 6) | (c3 & 0x3Fu);
        return true;
    }
    return false;
}

} // namespace

bool ArtProvider::TryLoadXnbFont(const EdenDsmodHostApi& host, const char* romfs_path) {
    const auto b = ReadRomfsBytes(host, romfs_path);
    if (b.size() < 64 || std::memcmp(b.data(), "XNBw\x06\x00", 6) != 0)
        return false;

    const std::uint32_t w = ReadU32LE(b.data() + 14);
    const std::uint32_t h = ReadU32LE(b.data() + 18);
    const std::uint32_t tsz = ReadU32LE(b.data() + 26);
    if (w == 0 || w > 2048 || h == 0 || h > 2048 || tsz != w * h || 30 + tsz + 32 > b.size())
        return false;

    std::size_t p = 30 + tsz;
    std::uint32_t n1 = 0, n2 = 0, n3 = 0, n4 = 0;
    if (!Read7BitU32(b, p, n1) || n1 == 0 || n1 > 4096 || p + n1 * 16 > b.size())
        return false;

    struct IRect {
        std::int32_t x, y, w, h;
    };
    std::vector<IRect> gb(n1);
    for (std::uint32_t i = 0; i < n1; ++i, p += 16) {
        gb[i] = {ReadI32LE(&b[p]), ReadI32LE(&b[p + 4]), ReadI32LE(&b[p + 8]), ReadI32LE(&b[p + 12])};
    }

    if (!Read7BitU32(b, p, n2) || n2 != n1 || p + n2 * 16 > b.size())
        return false;
    std::vector<IRect> cr(n2);
    for (std::uint32_t i = 0; i < n2; ++i, p += 16) {
        cr[i] = {ReadI32LE(&b[p]), ReadI32LE(&b[p + 4]), ReadI32LE(&b[p + 8]), ReadI32LE(&b[p + 12])};
    }

    if (!Read7BitU32(b, p, n3) || n3 != n1)
        return false;
    std::vector<std::uint32_t> chars(n3);
    for (std::uint32_t i = 0; i < n3; ++i) {
        if (!ReadUtf8Cp(b, p, chars[i]))
            return false;
    }

    if (p + 12 > b.size())
        return false;
    const float spacing = ReadF32LE(&b[p + 4]);
    p += 12; // int32 lineSpacing, float spacing, int32 capExtra

    if (!Read7BitU32(b, p, n4) || n4 != n1 || p + n4 * 12 > b.size())
        return false;

    struct Kern {
        float left, width, right;
    };
    std::vector<Kern> kern(n4);
    for (std::uint32_t i = 0; i < n4; ++i, p += 12) {
        kern[i] = {ReadF32LE(&b[p]), ReadF32LE(&b[p + 4]), ReadF32LE(&b[p + 8])};
    }

    std::int32_t base_y = 41;
    std::int32_t cap_h = 25;
    for (std::uint32_t i = 0; i < n1; ++i) {
        if (chars[i] == 'A' && gb[i].h > 0) {
            cap_h = gb[i].h;
            base_y = cr[i].y + gb[i].h;
            break;
        }
    }

    atlas_w_ = w;
    atlas_h_ = h;
    line_height_ = static_cast<std::uint32_t>(std::max<std::int32_t>(16, cap_h + 3));

    font_atlas_rgba_.resize(static_cast<std::size_t>(w) * h * 4);
    const std::uint8_t* alpha = b.data() + 30;
    for (std::size_t idx = 0; idx < static_cast<std::size_t>(w) * h; ++idx) {
        font_atlas_rgba_[idx * 4 + 0] = 255;
        font_atlas_rgba_[idx * 4 + 1] = 255;
        font_atlas_rgba_[idx * 4 + 2] = 255;
        font_atlas_rgba_[idx * 4 + 3] = alpha[idx];
    }

    glyphs_.assign(kGlyphCount, EdenDsmodFontGlyph{});
    for (std::uint32_t i = 0; i < n1; ++i) {
        const std::uint32_t cp = chars[i];
        if (cp < kFirstCp || cp >= kFirstCp + kGlyphCount)
            continue;
        if (gb[i].x < 0 || gb[i].y < 0 || gb[i].w < 0 || gb[i].h < 0)
            continue;
        auto& g = glyphs_[cp - kFirstCp];
        g.x = static_cast<std::uint16_t>(gb[i].x);
        g.y = static_cast<std::uint16_t>(gb[i].y);
        g.w = static_cast<std::uint16_t>(gb[i].w);
        g.h = static_cast<std::uint16_t>(gb[i].h);
        g.bearing_x = static_cast<std::int16_t>(std::lround(cr[i].x + kern[i].left));
        g.bearing_y = static_cast<std::int16_t>(base_y - cr[i].y);
        const long adv = std::lround(kern[i].left + kern[i].width + kern[i].right + spacing);
        g.advance = static_cast<std::uint16_t>(std::max<long>(cp == ' ' ? 6L : 1L, adv));
    }

    if (host.log) {
        char buf[160];
        std::snprintf(buf, sizeof(buf), "Hades XNB font loaded: %s (%ux%u, line_h=%u)",
                      romfs_path, atlas_w_, atlas_h_, line_height_);
        host.log(host.userdata, EDEN_DSMOD_LOG_INFO, buf);
    }
    font_ready_ = true;
    return true;
}

std::vector<std::uint8_t> ArtProvider::LoadFallbackTtfBytes(const EdenDsmodHostApi* host) const {
    if (host) {
        for (const char* p :
             {"sysfont:nintendo_udsg-r_std_003", "sysfont:nintendo_udsg-r_ko_003"}) {
            if (auto b = ReadRomfsBytes(*host, p); !b.empty())
                return b;
        }
    }
    return {};
}

bool ArtProvider::EnsureFontBuilt(const EdenDsmodHostApi* host) {
    if (font_ready_)
        return true;

    if (host) {
        // Authentic Hades II Supergiant UI font directly from RomFS (language-aware with EN fallback).
        const std::string l_p22 = "Fonts/bin/720p/" + lang_ + "/P22UndergroundSCHeavy.xnb";
        const std::string l_p22_base = "base:" + l_p22;
        const std::string l_lato = "Fonts/bin/720p/" + lang_ + "/LatoBold.xnb";
        const std::string l_lato_base = "base:" + l_lato;
        for (const char* xp : {l_p22.c_str(),
                               l_p22_base.c_str(),
                               l_lato.c_str(),
                               l_lato_base.c_str(),
                               "Fonts/bin/720p/en/P22UndergroundSCHeavy.xnb",
                               "base:Fonts/bin/720p/en/P22UndergroundSCHeavy.xnb",
                               "Fonts/bin/720p/en/LatoBold.xnb",
                               "base:Fonts/bin/720p/en/LatoBold.xnb"}) {
            if (TryLoadXnbFont(*host, xp))
                return true;
        }
    }

    const auto ttf = LoadFallbackTtfBytes(host);
    if (ttf.empty())
        return false;

    stbtt_fontinfo info{};
    const int offset = stbtt_GetFontOffsetForIndex(ttf.data(), 0);
    if (offset < 0 || !stbtt_InitFont(&info, ttf.data(), offset))
        return false;

    atlas_w_ = 512;
    atlas_h_ = 512;
    line_height_ = 22;
    std::vector<std::uint8_t> alpha(atlas_w_ * atlas_h_, 0);
    const float pixel_h = 26.0f;
    const float scale = stbtt_ScaleForPixelHeight(&info, pixel_h);

    glyphs_.assign(kGlyphCount, EdenDsmodFontGlyph{});
    std::uint32_t pen_x = 2, pen_y = 2, row_h = 0;

    for (std::uint32_t i = 0; i < kGlyphCount; ++i) {
        const int cp = static_cast<int>(kFirstCp + i);
        int adv = 0, lsb = 0;
        stbtt_GetCodepointHMetrics(&info, cp, &adv, &lsb);
        int x0 = 0, y0 = 0, x1 = 0, y1 = 0;
        stbtt_GetCodepointBitmapBox(&info, cp, scale, scale, &x0, &y0, &x1, &y1);
        const std::uint32_t gw = static_cast<std::uint32_t>(std::max(0, x1 - x0));
        const std::uint32_t gh = static_cast<std::uint32_t>(std::max(0, y1 - y0));

        if (pen_x + gw + 2 >= atlas_w_) {
            pen_x = 2;
            pen_y += row_h + 2;
            row_h = 0;
        }
        if (pen_y + gh + 2 >= atlas_h_)
            break;

        if (gw > 0 && gh > 0) {
            stbtt_MakeCodepointBitmap(&info, &alpha[pen_y * atlas_w_ + pen_x],
                                      static_cast<int>(gw), static_cast<int>(gh),
                                      static_cast<int>(atlas_w_), scale, scale, cp);
        }

        auto& g = glyphs_[i];
        g.x = static_cast<std::uint16_t>(pen_x);
        g.y = static_cast<std::uint16_t>(pen_y);
        g.w = static_cast<std::uint16_t>(gw);
        g.h = static_cast<std::uint16_t>(gh);
        g.bearing_x = static_cast<std::int16_t>(x0);
        g.bearing_y = static_cast<std::int16_t>(-y0);
        g.advance = static_cast<std::uint16_t>(std::max(1, static_cast<int>(std::round(adv * scale))));

        pen_x += gw + 2;
        row_h = std::max(row_h, gh);
    }

    font_atlas_rgba_.resize(atlas_w_ * atlas_h_ * 4);
    for (std::size_t p = 0; p < atlas_w_ * atlas_h_; ++p) {
        font_atlas_rgba_[p * 4 + 0] = 255;
        font_atlas_rgba_[p * 4 + 1] = 255;
        font_atlas_rgba_[p * 4 + 2] = 255;
        font_atlas_rgba_[p * 4 + 3] = alpha[p];
    }

    font_ready_ = true;
    return true;
}

bool ArtProvider::DecodeFont(const EdenDsmodHostApi* host, void* receiver, EdenDsmodFontSink sink) {
    if (!sink)
        return false;
    std::lock_guard lock(mu_);
    const EdenDsmodHostApi* h = host ? host : host_;
    if (!EnsureFontBuilt(h))
        return false;
    sink(receiver, line_height_, kFirstCp, glyphs_.data(), static_cast<std::uint32_t>(glyphs_.size()));
    return true;
}

bool ArtProvider::LoadImage(const EdenDsmodHostApi* host, const char* key, void* receiver,
                            EdenDsmodImageSink sink) {
    if (!key || !sink)
        return false;
    std::string_view k(key);
    constexpr std::string_view kTexPrefix = "module:hades:tex:";
    if (k.starts_with(kTexPrefix)) {
        const EdenDsmodHostApi* h = nullptr;
        EdenDsmodAstcDecoder astc = nullptr;
        void* astc_ud = nullptr;
        {
            std::lock_guard lock(mu_);
            h = host ? host : host_;
            astc = astc_fn_;
            astc_ud = astc_userdata_;
        }
        if (!h)
            return false;
        if (auto img = pkg_.LoadTexture(*h, astc, astc_ud, k.substr(kTexPrefix.size()))) {
            // Auto-trim transparent padding & soft outer glow on God / Boss door symbols so the
            // solid emblem fills the icon box at the same visual scale as Obols / Life / Pom.
            const std::string_view tex_name = k.substr(kTexPrefix.size());
            if ((tex_name.find("BoonSelectSymbols") != std::string_view::npos ||
                 tex_name.find("GUI\\Icons\\Boss") != std::string_view::npos ||
                 tex_name.find("Items\\Loot\\PreviewOnly\\") != std::string_view::npos) &&
                img->width > 16 && img->height > 16 &&
                img->rgba.size() >= static_cast<std::size_t>(img->width) * img->height * 4) {
                auto find_bounds = [&](std::uint8_t alpha_thresh,
                                       std::uint32_t& min_x, std::uint32_t& min_y,
                                       std::uint32_t& max_x, std::uint32_t& max_y) -> bool {
                    min_x = img->width;
                    min_y = img->height;
                    max_x = 0;
                    max_y = 0;
                    for (std::uint32_t y = 0; y < img->height; ++y) {
                        const std::uint8_t* row =
                            img->rgba.data() + static_cast<std::size_t>(y) * img->width * 4;
                        for (std::uint32_t x = 0; x < img->width; ++x) {
                            if (row[x * 4 + 3] >= alpha_thresh) {
                                if (x < min_x) min_x = x;
                                if (x > max_x) max_x = x;
                                if (y < min_y) min_y = y;
                                if (y > max_y) max_y = y;
                            }
                        }
                    }
                    return max_x > min_x && max_y > min_y;
                };
                std::uint32_t min_x = 0, min_y = 0, max_x = 0, max_y = 0;
                // Use alpha >= 128 first to ignore wide faint outer glows around god symbols.
                bool found = find_bounds(128, min_x, min_y, max_x, max_y);
                if (!found)
                    found = find_bounds(24, min_x, min_y, max_x, max_y);
                if (found) {
                    const std::uint32_t bw = max_x - min_x + 1;
                    const std::uint32_t bh = max_y - min_y + 1;
                    const std::uint32_t side = std::max(bw, bh);
                    const std::uint32_t dst_side = side;
                    if (dst_side > 8 && dst_side < std::max(img->width, img->height)) {
                        std::vector<std::uint8_t> cropped(
                            static_cast<std::size_t>(dst_side) * dst_side * 4, 0);
                        const std::uint32_t ox = (side - bw) / 2;
                        const std::uint32_t oy = (side - bh) / 2;
                        for (std::uint32_t y = 0; y < bh; ++y) {
                            const std::uint8_t* src =
                                img->rgba.data() +
                                (static_cast<std::size_t>(min_y + y) * img->width + min_x) * 4;
                            std::uint8_t* dst =
                                cropped.data() +
                                (static_cast<std::size_t>(oy + y) * dst_side + ox) * 4;
                            std::memcpy(dst, src, static_cast<std::size_t>(bw) * 4);
                        }
                        sink(receiver, dst_side, dst_side, cropped.data(), cropped.size());
                        return true;
                    }
                }
            }
            sink(receiver, img->width, img->height, img->rgba.data(), img->rgba.size());
            return true;
        }
        return false;
    }
    if (k == "module:hades:font") {
        std::lock_guard lock(mu_);
        const EdenDsmodHostApi* h = host ? host : host_;
        if (!EnsureFontBuilt(h))
            return false;
        sink(receiver, atlas_w_, atlas_h_, font_atlas_rgba_.data(), font_atlas_rgba_.size());
        return true;
    }
    if (k == "module:hades:scrim") {
        // Subtle feathered dark vignette scrim to preserve contrast behind small text over rich art.
        constexpr std::uint32_t W = 128, H = 64;
        std::vector<std::uint8_t> rgba(W * H * 4);
        for (std::uint32_t y = 0; y < H; ++y) {
            const float vy = std::sin(static_cast<float>(y + 0.5f) / H * 3.14159265f);
            for (std::uint32_t x = 0; x < W; ++x) {
                const float vx = std::sin(static_cast<float>(x + 0.5f) / W * 3.14159265f);
                const float a = std::clamp(std::pow(vx * vy, 0.35f) * 212.0f, 0.0f, 212.0f);
                const std::size_t idx = (y * W + x) * 4;
                rgba[idx + 0] = 9;
                rgba[idx + 1] = 8;
                rgba[idx + 2] = 15;
                rgba[idx + 3] = static_cast<std::uint8_t>(a);
            }
        }
        sink(receiver, W, H, rgba.data(), rgba.size());
        return true;
    }
    return false;
}

} // namespace Hades1
