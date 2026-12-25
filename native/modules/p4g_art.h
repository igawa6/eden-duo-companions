// SPDX-FileCopyrightText: Copyright 2026 Eden DSMod fork
// SPDX-License-Identifier: GPL-3.0-or-later

// The game's own menu art for the P4G companion, read from the player's romfs (the package ships
// none of it) and served through load_image as "module:p4g:<key>". Adapted from p3p_art.h of
// github.com/igawa6/eden-duo-companions; both games share the formats.
//   fill               8x8 white, tinted by the manifest
//   spr/<n>            sprite n of the camp sheet (data_e.cpk -> init_free.bin -> init/camp.arc ->
//                      c_main01x2.spr): element, item and weather icons, white with alpha
//   persona/<id>       Persona artwork (data.cpk camp/persona/pst_<%03x>.tmx, 1024x1024)
//   bust/<unit>        camp portrait (data.cpk camp/bustup/c_cha<%02d>a.tmx, 1024x1024)
//   face/<unit>        the head of that portrait, square
//   half/<unit>        head and shoulders of that portrait; wide/<unit> the same, wider
//   card/<n>           Social Link arcana card (data.cpk commu/card/c_card<%02x>.tmx)
// Any key may end in "@<h>": resampled to h pixels high, aspect kept.
//
// Formats: TMX "TMX0" at +8, u8 palettes and palette format at +0x10, u16 w, h, u8 format, data at
// +0x40 (RGBA32, or 8/4-bit indexed with a CSM1 palette; alpha 0..0x80). SPR0: u16 texture and
// sprite counts at +0x14, tables of {0, offset}; sprite record: texture +0x14, u32 x1 y1 x2 y2
// +0x54 in layout pixels (the "x2" textures are twice that).
#pragma once

#include <algorithm>
#include <charconv>
#include <cmath>
#include <cstdio>
#include <cstdint>
#include <cstring>
#include <mutex>
#include <span>
#include <string>
#include <string_view>
#include <vector>

#include "core/mods/modules/dsmod_module_sdk.h"
#include "p5r_romfs_assets.h"

namespace p4g_art {

struct Image {
    uint32_t w{}, h{};
    std::vector<uint8_t> rgba;
};

inline uint32_t Le16(std::span<const uint8_t> d, size_t at) { return d[at] | d[at + 1] << 8; }
inline uint32_t Le32(std::span<const uint8_t> d, size_t at) {
    return d[at] | d[at + 1] << 8 | d[at + 2] << 16 | uint32_t(d[at + 3]) << 24;
}
inline uint8_t Alpha(uint8_t a) { return uint8_t(std::min(255, a * 2)); }

/// One TMX texture starting at `at`; false for an unknown format or a short buffer.
inline bool DecodeTmx(std::span<const uint8_t> d, size_t at, Image& out) {
    if (at > d.size() || d.size() - at < 0x40 || std::memcmp(&d[at + 8], "TMX0", 4)) return false;
    const uint32_t palettes = d[at + 0x10], palette_format = d[at + 0x11];
    const uint32_t w = Le16(d, at + 0x12), h = Le16(d, at + 0x14), format = d[at + 0x16];
    if (!w || !h || w > 4096 || h > 4096) return false;
    const size_t pixels = size_t(w) * h, data = at + 0x40, avail = d.size() - data;
    out.w = w; out.h = h; out.rgba.resize(pixels * 4);
    if (format == 0x00) {
        if (avail < pixels * 4) return false;
        std::memcpy(out.rgba.data(), &d[data], pixels * 4);
        for (size_t i = 3; i < out.rgba.size(); i += 4) out.rgba[i] = Alpha(out.rgba[i]);
        return true;
    }
    if ((format != 0x13 && format != 0x14) || palette_format != 0) return false;
    const size_t colors = format == 0x13 ? 256 : 16, table = colors * 4 * std::max<uint32_t>(1, palettes);
    const size_t index_bytes = format == 0x13 ? pixels : (pixels + 1) / 2;
    if (avail < table + index_bytes) return false;
    uint8_t palette[256][4];
    for (size_t i = 0; i < colors; ++i) {
        // CSM1 stores 256-colour palettes in 8-entry stripes: entry i lives at i with bits 3/4 swapped.
        const size_t src = colors == 256 ? (i & ~size_t(0x18)) | ((i & 8) << 1) | ((i & 16) >> 1) : i;
        std::memcpy(palette[i], &d[data + src * 4], 4);
        palette[i][3] = Alpha(palette[i][3]);
    }
    const size_t indices = data + table;
    for (size_t p = 0; p < pixels; ++p) {
        const uint8_t v = format == 0x13 ? d[indices + p] : (d[indices + p / 2] >> (p & 1 ? 4 : 0)) & 15;
        std::memcpy(&out.rgba[p * 4], palette[v], 4);
    }
    return true;
}

struct Sprite {
    uint32_t texture{}, x1{}, y1{}, x2{}, y2{};
};
constexpr uint32_t SpriteScale = 2; // the "x2" sheets are twice the layout the records use

/// Texture offsets and sprite records of an SPR0 sheet.
inline bool ParseSpr(std::span<const uint8_t> d, std::vector<size_t>& textures, std::vector<Sprite>& sprites) {
    if (d.size() < 0x20 || std::memcmp(&d[8], "SPR0", 4)) return false;
    const uint32_t tex_count = Le16(d, 0x14), spr_count = Le16(d, 0x16);
    const uint32_t tex_table = Le32(d, 0x18), spr_table = Le32(d, 0x1c);
    if (tex_table > d.size() || (d.size() - tex_table) / 8 < tex_count ||
        spr_table > d.size() || (d.size() - spr_table) / 8 < spr_count)
        return false;
    textures.clear(); sprites.clear();
    for (uint32_t i = 0; i < tex_count; ++i) {
        const uint32_t at = Le32(d, tex_table + 8 * i + 4);
        if (at >= d.size()) return false;
        textures.push_back(at);
    }
    for (uint32_t i = 0; i < spr_count; ++i) {
        const uint32_t at = Le32(d, spr_table + 8 * i + 4);
        if (at > d.size() || d.size() - at < 0x80) return false;
        sprites.push_back({Le32(d, at + 0x14), Le32(d, at + 0x54), Le32(d, at + 0x58), Le32(d, at + 0x5c), Le32(d, at + 0x60)});
    }
    return true;
}

/// Sprite n of a sheet, cropped out of its texture.
inline bool SpriteImage(std::span<const uint8_t> sheet, uint32_t n, Image& out) {
    std::vector<size_t> textures;
    std::vector<Sprite> sprites;
    if (!ParseSpr(sheet, textures, sprites) || n >= sprites.size()) return false;
    const Sprite s = sprites[n];
    Image tex;
    if (s.texture >= textures.size() || s.x2 <= s.x1 || s.y2 <= s.y1 || !DecodeTmx(sheet, textures[s.texture], tex))
        return false;
    const uint32_t x = s.x1 * SpriteScale, y = s.y1 * SpriteScale;
    const uint32_t w = std::min(s.x2 * SpriteScale, tex.w) - std::min(x, tex.w);
    const uint32_t h = std::min(s.y2 * SpriteScale, tex.h) - std::min(y, tex.h);
    if (!w || !h) return false;
    out.w = w; out.h = h; out.rgba.resize(size_t(w) * h * 4);
    for (uint32_t r = 0; r < h; ++r)
        std::memcpy(&out.rgba[size_t(r) * w * 4], &tex.rgba[(size_t(y + r) * tex.w + x) * 4], size_t(w) * 4);
    return true;
}

/// Area-average resample to h pixels high, aspect kept (premultiplied, so transparent edges do not
/// darken). Each output pixel averages the source box it covers, with fractional edge weights.
inline void Resize(Image& img, uint32_t h) {
    if (!img.w || !img.h || !h || h == img.h) return;
    const uint32_t w = std::max<uint32_t>(1, uint32_t((uint64_t(img.w) * h + img.h / 2) / img.h));
    // Separable: output pixel o covers source [o*scale, (o+1)*scale), weighted by overlap.
    struct Tap { uint32_t first; std::vector<float> weight; };
    auto taps = [](uint32_t src, uint32_t dst) {
        std::vector<Tap> out(dst);
        const double scale = double(src) / dst;
        for (uint32_t o = 0; o < dst; ++o) {
            const double a = o * scale, b = std::min<double>(src, (o + 1) * scale);
            const uint32_t i0 = std::min<uint32_t>(src - 1, uint32_t(a));
            const uint32_t i1 = std::clamp<uint32_t>(uint32_t(std::ceil(b)), i0 + 1, src);
            double total = 0;
            out[o].first = i0;
            for (uint32_t i = i0; i < i1; ++i) {
                const double wgt = std::min<double>(b, i + 1) - std::max<double>(a, i);
                out[o].weight.push_back(float(std::max(0.0, wgt)));
                total += std::max(0.0, wgt);
            }
            for (auto& v : out[o].weight) v = total > 0 ? float(v / total) : 1.0f / float(out[o].weight.size());
        }
        return out;
    };
    const auto tx = taps(img.w, w), ty = taps(img.h, h);
    std::vector<float> rows(size_t(w) * img.h * 4); // horizontal pass, premultiplied
    for (uint32_t y = 0; y < img.h; ++y)
        for (uint32_t x = 0; x < w; ++x) {
            float acc[4]{};
            for (size_t k = 0; k < tx[x].weight.size(); ++k) {
                const uint8_t* p = &img.rgba[(size_t(y) * img.w + tx[x].first + k) * 4];
                const float a = p[3] * tx[x].weight[k];
                for (int c = 0; c < 3; ++c) acc[c] += p[c] * a;
                acc[3] += a;
            }
            std::memcpy(&rows[(size_t(y) * w + x) * 4], acc, sizeof acc);
        }
    std::vector<uint8_t> out(size_t(w) * h * 4);
    for (uint32_t y = 0; y < h; ++y)
        for (uint32_t x = 0; x < w; ++x) {
            float acc[4]{};
            for (size_t k = 0; k < ty[y].weight.size(); ++k) {
                const float* p = &rows[(size_t(ty[y].first + k) * w + x) * 4];
                for (int c = 0; c < 4; ++c) acc[c] += p[c] * ty[y].weight[k];
            }
            uint8_t* o = &out[(size_t(y) * w + x) * 4];
            for (int c = 0; c < 3; ++c) o[c] = uint8_t(std::clamp(acc[3] > 0 ? acc[c] / acc[3] + 0.5f : 0.0f, 0.0f, 255.0f));
            o[3] = uint8_t(std::clamp(acc[3] + 0.5f, 0.0f, 255.0f));
        }
    img = {w, h, std::move(out)};
}

/// Part of a portrait below its top edge, centred on the ink of the upper part; w, h in percent.
inline void CropBust(Image& img, uint32_t percent_w, uint32_t percent_h) {
    uint32_t top = img.h;
    auto alpha = [&](uint32_t x, uint32_t y) { return img.rgba[(size_t(y) * img.w + x) * 4 + 3]; };
    for (uint32_t y = 0; y < img.h && top == img.h; ++y)
        for (uint32_t x = 0; x < img.w; ++x) if (alpha(x, y) > 64) { top = y; break; }
    const uint32_t w = img.w * percent_w / 100, h = img.h * percent_h / 100;
    uint64_t sum = 0, n = 0;
    for (uint32_t y = top; y < std::min(img.h, top + h * 2 / 3); y += 2)
        for (uint32_t x = 0; x < img.w; x += 2) if (alpha(x, y) > 64) { sum += x; ++n; }
    if (!n) return;
    const uint32_t centre = uint32_t(sum / n);
    const uint32_t x0 = std::min(centre > w / 2 ? centre - w / 2 : 0, img.w - w), y0 = std::min(top > 8 ? top - 8 : 0, img.h - h);
    Image out{w, h, std::vector<uint8_t>(size_t(w) * h * 4)};
    for (uint32_t y = 0; y < h; ++y)
        std::memcpy(&out.rgba[size_t(y) * w * 4], &img.rgba[(size_t(y0 + y) * img.w + x0) * 4], size_t(w) * 4);
    img = std::move(out);
}

inline bool Number(std::string_view s, int base, uint32_t limit, uint32_t& out) {
    if (s.empty() || s.size() > 4) return false;
    auto [end, ec] = std::from_chars(s.data(), s.data() + s.size(), out, base);
    return ec == std::errc{} && end == s.data() + s.size() && out <= limit;
}

/// Opened archives and the camp sheet, shared by load_image calls (any thread).
class Library {
public:
    bool Load(const EdenDsmodHostApi& host, std::string_view key, Image& out) {
        if (!key.starts_with("module:p4g:")) return false;
        key.remove_prefix(11);
        uint32_t height{};
        if (const auto at = key.find('@'); at != key.npos) {
            if (!Number(key.substr(at + 1), 10, 2048, height) || !height) return false;
            key = key.substr(0, at);
        }
        if (!Decode(host, key, out)) return false;
        Resize(out, height);
        return true;
    }

private:
    bool Decode(const EdenDsmodHostApi& host, std::string_view key, Image& out) {
        uint32_t n{};
        if (key == "fill") {
            out = {8, 8, std::vector<uint8_t>(8 * 8 * 4, 0xff)};
            return true;
        }
        std::scoped_lock guard{lock_};
        if (key.starts_with("spr/") && Number(key.substr(4), 10, 0xffff, n))
            return Camp(host) && SpriteImage(camp_, n, out);
        char path[48];
        if (key.starts_with("persona/") && Number(key.substr(8), 10, 0xfff, n) && n) {
            std::snprintf(path, sizeof path, "camp/persona/pst_%03x.tmx", n);
            return Shared(host, path, out);
        }
        if (key.starts_with("bust/") && Number(key.substr(5), 10, 8, n) && n) {
            std::snprintf(path, sizeof path, "camp/bustup/c_cha%02ua.tmx", n);
            return Shared(host, path, out);
        }
        if (key.starts_with("face/") && Number(key.substr(5), 10, 8, n) && n) {
            std::snprintf(path, sizeof path, "camp/bustup/c_cha%02ua.tmx", n);
            if (!Shared(host, path, out)) return false;
            CropBust(out, 46, 46);
            return true;
        }
        if (key.starts_with("wide/") && Number(key.substr(5), 10, 8, n) && n) {
            std::snprintf(path, sizeof path, "camp/bustup/c_cha%02ua.tmx", n);
            if (!Shared(host, path, out)) return false;
            CropBust(out, 67, 82);
            return true;
        }
        if (key.starts_with("half/") && Number(key.substr(5), 10, 8, n) && n) {
            std::snprintf(path, sizeof path, "camp/bustup/c_cha%02ua.tmx", n);
            if (!Shared(host, path, out)) return false;
            CropBust(out, 58, 82);
            return true;
        }
        if (key.starts_with("card/") && Number(key.substr(5), 10, 0x1b, n)) {
            std::snprintf(path, sizeof path, "commu/card/c_card%02x.tmx", n);
            return Shared(host, path, out);
        }
        return false;
    }
    bool Open(const EdenDsmodHostApi& host, p5r_assets::Cpk& cpk, bool& tried, const char* path) {
        if (cpk.IsOpen()) return true;
        if (tried || !host.read_romfs) return false;
        tried = true;
        return cpk.Open(p5r_assets::HostReader(host), path);
    }
    bool Shared(const EdenDsmodHostApi& host, const char* path, Image& out) {
        p5r_assets::Cpk::Entry entry;
        std::vector<uint8_t> bytes;
        return Open(host, shared_, shared_tried_, "data.cpk") && shared_.Find(path, entry) &&
               entry.extract <= (size_t(16) << 20) && shared_.ReadEntry(entry, bytes) && DecodeTmx(bytes, 0, out);
    }
    // The camp sheet is kept once read; the startup archive around it is not.
    bool Camp(const EdenDsmodHostApi& host) {
        if (!camp_.empty()) return true;
        if (camp_tried_) return false;
        p5r_assets::Cpk::Entry entry;
        std::vector<uint8_t> init;
        std::vector<p5r_assets::PakEntry> members, camp;
        if (!Open(host, english_, english_tried_, "data_e.cpk") || !english_.Find("init_free.bin", entry) ||
            entry.extract > (size_t(128) << 20) || !english_.ReadEntry(entry, init) ||
            !p5r_assets::ParsePak(init, members)) {
            camp_tried_ = true;
            return false;
        }
        camp_tried_ = true;
        const auto bin = p5r_assets::PakFind(members, "init/camp.arc");
        if (bin.empty() || !p5r_assets::ParsePak(bin, camp)) return false;
        const auto sheet = p5r_assets::PakFind(camp, "c_main01x2.spr");
        camp_.assign(sheet.begin(), sheet.end());
        return !camp_.empty();
    }
    std::mutex lock_;
    p5r_assets::Cpk english_, shared_;
    bool english_tried_{}, shared_tried_{}, camp_tried_{};
    std::vector<uint8_t> camp_;
};

} // namespace p4g_art
