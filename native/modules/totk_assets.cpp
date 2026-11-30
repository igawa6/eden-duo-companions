// SPDX-FileCopyrightText: Copyright 2026 Eden DSMod fork
// SPDX-License-Identifier: GPL-3.0-or-later

#include "totk_assets.h"
#include "totk_bonus_data.h"
#include "totk_icon_aliases.h"

#include <algorithm>
#include <array>
#include <cctype>
#include <charconv>
#include <cmath>
#include <cstring>
#include <list>
#include <map>
#include <mutex>
#include <optional>
#include <span>
#include <string>
#include <unordered_map>
#include <vector>

#include <bc_decoder.h>
#define ZSTD_STATIC_LINKING_ONLY
#include <zstd.h>

#define STB_TRUETYPE_IMPLEMENTATION
#include "third_party/stb_truetype.h"

#include "core/mods/modules/dsmod_module_sdk.h"

namespace totk_assets {
namespace {
using namespace dsmod_sdk::int_types;
constexpr size_t MaxSource = 64 * 1024 * 1024;
constexpr u32 MaxDimension = 4096;

bool Fits(std::span<const u8> s, u64 o, u64 n) {
    return o <= s.size() && n <= s.size() - o;
}
u16 U16(std::span<const u8> s, u64 o) {
    return Fits(s, o, 2) ? dsmod_sdk::Le16(s.data() + o) : 0;
}
u32 U32(std::span<const u8> s, u64 o) {
    return Fits(s, o, 4) ? dsmod_sdk::Le32(s.data() + o) : 0;
}
u64 U64(std::span<const u8> s, u64 o) {
    return Fits(s, o, 8) ? dsmod_sdk::Le64(s.data() + o) : 0;
}
bool Magic(std::span<const u8> s, std::string_view m) {
    return s.size() >= m.size() && std::memcmp(s.data(), m.data(), m.size()) == 0;
}
u16 EU16(std::span<const u8> s, u64 o, bool be) {
    return !Fits(s, o, 2) ? 0 : (be ? static_cast<u16>(s[o] << 8 | s[o + 1]) : U16(s, o));
}
u32 EU32(std::span<const u8> s, u64 o, bool be) {
    return !Fits(s, o, 4) ? 0 : (be ? dsmod_sdk::Be32(s.data() + o) : U32(s, o));
}

constexpr std::uint32_t BfotfMagic = 0x7F9A0218;
constexpr std::uint32_t FirstCodepoint = 0x20;
constexpr std::uint32_t LastCodepoint = 0x2026;
constexpr std::uint32_t DefaultCap = 16;
constexpr std::uint32_t MinCap = 6, MaxCap = 160;
constexpr std::uint32_t MaxAtlas = 2048;
constexpr std::uint32_t Pad = 1;

inline std::uint32_t FontBe32(const std::uint8_t* p) {
    return std::uint32_t{p[0]} << 24 | std::uint32_t{p[1]} << 16 | std::uint32_t{p[2]} << 8 | p[3];
}

inline bool Rendered(std::uint32_t cp) {
    if (cp >= 0x20 && cp <= 0x7E) return true;
    if (cp >= 0xA0 && cp <= 0xFF) return true;
    switch (cp) {
    case 0x0152: case 0x0153: case 0x0178:
    case 0x2013: case 0x2014: case 0x2018: case 0x2019:
    case 0x201C: case 0x201D: case 0x2022: case 0x2026:
        return true;
    default:
        return false;
    }
}

inline std::uint32_t Fallback(std::uint32_t c) {
    static constexpr std::string_view latin1 =
        "AAAAAAACEEEEIIIIDNOOOOO*OUUUUYTSaaaaaaaceeeeiiiidnooooo/ouuuuyty";
    if (c >= 0xC0 && c <= 0xFF)
        return static_cast<unsigned char>(latin1[c - 0xC0]);
    switch (c) {
    case 0x0152: return 'O';
    case 0x0153: return 'o';
    case 0x0178: return 'Y';
    case 0x2018: case 0x2019: return '\'';
    case 0x201C: case 0x201D: return '"';
    case 0x2013: case 0x2014: return '-';
    case 0x2026: return '.';
    case 0x00A0: return ' ';
    default: return 0;
    }
}

struct FontSpec {
    std::string member{"ninP_RodinNTLG-B_DH_003_subset"};
    std::uint32_t cap{DefaultCap};
    std::string Canonical() const {
        return member + ":" + std::to_string(cap);
    }
};

inline std::string_view Trim(std::string_view s) {
    while (!s.empty() && std::isspace(static_cast<unsigned char>(s.front())))
        s.remove_prefix(1);
    while (!s.empty() && std::isspace(static_cast<unsigned char>(s.back())))
        s.remove_suffix(1);
    return s;
}

inline std::optional<FontSpec> ParseSpec(std::string_view text) {
    text = Trim(text);
    FontSpec spec;
    std::string_view name = text;
    if (const auto colon = text.rfind(':'); colon != std::string_view::npos) {
        name = Trim(text.substr(0, colon));
        const std::string_view num = Trim(text.substr(colon + 1));
        std::uint32_t cap{};
        const auto [end, ec] = std::from_chars(num.data(), num.data() + num.size(), cap);
        if (ec != std::errc{} || end != num.data() + num.size() || cap < MinCap || cap > MaxCap)
            return std::nullopt;
        spec.cap = cap;
    }
    if (name.ends_with(".bfotf"))
        name.remove_suffix(6);
    if (name.empty() || name == "totk" || name == "default") {
        spec.member = "ninP_RodinNTLG-B_DH_003_subset";
    } else {
        spec.member = std::string{name};
    }
    return spec;
}

inline std::optional<std::vector<std::uint8_t>> DecodeBfotf(std::span<const std::uint8_t> file) {
    if (file.size() < 8) return std::nullopt;
    const std::uint32_t key = FontBe32(file.data()) ^ BfotfMagic;
    const std::uint32_t size = FontBe32(file.data() + 4) ^ key;
    if (size == 0 || size > file.size() - 8) return std::nullopt;
    std::vector<std::uint8_t> out(size);
    const std::array<std::uint8_t, 4> k{static_cast<std::uint8_t>(key >> 24),
                                        static_cast<std::uint8_t>(key >> 16),
                                        static_cast<std::uint8_t>(key >> 8),
                                        static_cast<std::uint8_t>(key)};
    for (std::size_t i = 0; i < size; ++i)
        out[i] = file[8 + i] ^ k[i & 3];
    return out;
}

struct GlyphRaster {
    std::uint32_t cp{};
    int w{}, h{}, x0{}, y0{}, advance{};
    std::vector<std::uint8_t> coverage;
    std::uint32_t ax{}, ay{};
};

struct Format {
    u32 bw, bh, bpb, channels;
};
std::optional<Format> GetFormat(u32 f) {
    switch (f >> 8) {
    case 2:  return Format{1, 1, 1, 1};
    case 9:  return Format{1, 1, 2, 2};
    case 11:
    case 12: return Format{1, 1, 4, 4};
    case 26: return Format{4, 4, 8, 4};  // BC1
    case 27: return Format{4, 4, 16, 4}; // BC2
    case 28: return Format{4, 4, 16, 4}; // BC3
    case 29: return Format{4, 4, 8, 1};  // BC4
    case 30: return Format{4, 4, 16, 2}; // BC5
    case 32: return Format{4, 4, 16, 4}; // BC7
    case 45: return Format{4, 4, 16, 4}; // ASTC 4x4
    case 46: return Format{5, 4, 16, 4};
    case 47: return Format{5, 5, 16, 4};
    case 48: return Format{6, 5, 16, 4};
    case 49: return Format{6, 6, 16, 4};
    case 50: return Format{8, 5, 16, 4};
    case 51: return Format{8, 6, 16, 4};
    case 52: return Format{8, 8, 16, 4};
    case 53: return Format{10, 5, 16, 4};
    case 54: return Format{10, 6, 16, 4};
    case 55: return Format{10, 8, 16, 4};
    case 56: return Format{10, 10, 16, 4};
    case 57: return Format{12, 10, 16, 4};
    case 58: return Format{12, 12, 16, 4};
    default: return std::nullopt;
    }
}

u32 Pdep(u32 value, u32 mask) {
    u32 result = 0;
    for (u32 bit = 1; mask; bit += bit) {
        if (value & bit)
            result |= mask & (~mask + 1);
        mask &= mask - 1;
    }
    return result;
}

std::optional<std::vector<u8>> Unswizzle2d(std::span<const u8> source, u32 bpp, u32 width,
                                           u32 height, u32 block_height) {
    if (!bpp || block_height > 5)
        return std::nullopt;
    const u64 row_bytes = static_cast<u64>(width) * bpp;
    const u64 aligned_width = (row_bytes + 63) & ~UINT64_C(63);
    if (row_bytes * height > MaxSource)
        return std::nullopt;
    std::vector<u8> output(static_cast<size_t>(row_bytes * height), 0);
    const u32 stride = static_cast<u32>(aligned_width);
    const u32 gobs_x = stride >> 6;
    const u32 block_size = gobs_x << (9 + block_height);
    const u32 height_mask = (1u << block_height) - 1;
    for (u32 y = 0; y < height; ++y) {
        const u32 swizzled_y = Pdep(y, 0b011010000);
        const u32 block_y = y >> 3;
        const u32 offset_y =
            (block_y >> block_height) * block_size + ((block_y & height_mask) << 9);
        for (u32 x = 0; x < width; ++x) {
            const u32 byte_x = x * bpp;
            const u64 offset = static_cast<u64>(offset_y) +
                               (static_cast<u64>(byte_x >> 6) << (9 + block_height)) +
                               (Pdep(byte_x, 0b100101111) | swizzled_y);
            if (offset + bpp <= source.size()) {
                std::memcpy(output.data() + static_cast<size_t>(y) * row_bytes + byte_x,
                            source.data() + offset, bpp);
            }
        }
    }
    return output;
}

struct Texture {
    u32 w, h, format, size, arrays, layout, cmap;
    u16 tile;
    u64 image;
    std::string name;
};

std::span<const u8> BntxView(std::span<const u8> source) {
    const std::array<u8, 4> bm{'B', 'N', 'T', 'X'};
    auto it = std::search(source.begin(), source.end(), bm.begin(), bm.end());
    if (it == source.end())
        return {};
    auto b = source.subspan(static_cast<size_t>(it - source.begin()));
    if (b.size() < 0x30)
        return {};
    const u32 declared = U32(b, 0x1c);
    if (declared >= 0x30 && declared <= b.size())
        b = b.first(declared);
    return b;
}

std::vector<Texture> ParseBntxTextures(std::span<const u8> b) {
    std::vector<Texture> out;
    if (b.empty())
        return out;
    const u32 count = U32(b, 0x24);
    const u64 array = U64(b, 0x28);
    if (!count || count > 4096 || !Fits(b, array, u64{count} * 8))
        return out;
    for (u32 i = 0; i < count; ++i) {
        const u64 o = U64(b, array + u64{i} * 8);
        if (!Fits(b, o, 0xa0) || !Magic(b.subspan(o), "BRTI"))
            continue;
        Texture t{U32(b, o + 0x24), U32(b, o + 0x28), U32(b, o + 0x1c), U32(b, o + 0x50),
                  U32(b, o + 0x30), U32(b, o + 0x34), U32(b, o + 0x58), U16(b, o + 0x12),
                  0,                {}};
        const u64 mip = U64(b, o + 0x70);
        if (!Fits(b, mip, 8))
            continue;
        t.image = U64(b, mip);
        const u64 no = U64(b, o + 0x60);
        if (Fits(b, no, 2)) {
            const u16 nl = U16(b, no);
            if (Fits(b, no + 2, nl))
                t.name.assign(reinterpret_cast<const char*>(b.data() + no + 2), nl);
        }
        if (!t.w || !t.h || t.w > MaxDimension || t.h > MaxDimension || !t.arrays || t.image >= b.size())
            continue;
        out.push_back(std::move(t));
    }
    return out;
}

std::optional<Image> DecodeTexture(std::span<const u8> b, const Texture& t, AstcDecoder astc) {
    auto f = GetFormat(t.format);
    if (!f)
        return std::nullopt;
    const u32 bx = (t.w + f->bw - 1) / f->bw, by = (t.h + f->bh - 1) / f->bh;
    const size_t linear_size = static_cast<size_t>(bx) * by * f->bpb;
    const size_t array_size = t.size / t.arrays;
    if (!Fits(b, t.image, array_size))
        return std::nullopt;
    auto src = b.subspan(t.image, array_size);
    std::vector<u8> blocks(linear_size);
    if (t.tile == 0) {
        auto linear = Unswizzle2d(src, f->bpb, bx, by, t.layout & 7);
        if (!linear)
            return std::nullopt;
        blocks = std::move(*linear);
    } else if (t.tile == 1) {
        const size_t row = static_cast<size_t>(bx) * f->bpb;
        size_t pitch = (row + 31) / 32 * 32;
        if (pitch * by > src.size())
            pitch = row;
        if (pitch * by > src.size())
            return std::nullopt;
        for (u32 y = 0; y < by; ++y)
            std::memcpy(blocks.data() + y * row, src.data() + y * pitch, row);
    } else {
        return std::nullopt;
    }
    std::vector<u8> channels(static_cast<size_t>(t.w) * t.h * f->channels);
    const u32 fc = t.format >> 8;
    if (fc == 2 || fc == 9 || fc == 11) {
        if (blocks.size() < channels.size())
            return std::nullopt;
        std::copy_n(blocks.begin(), channels.size(), channels.begin());
    } else if (fc == 12) {
        if (blocks.size() < channels.size())
            return std::nullopt;
        for (size_t p = 0; p < channels.size(); p += 4) {
            channels[p] = blocks[p + 2];
            channels[p + 1] = blocks[p + 1];
            channels[p + 2] = blocks[p];
            channels[p + 3] = blocks[p + 3];
        }
    } else if (fc >= 45 && fc <= 58) {
        if (!astc.decode || !astc.decode(astc.userdata, t.w, t.h, f->bw, f->bh, blocks.data(),
                                         blocks.size(), channels.data(), channels.size()))
            return std::nullopt;
    } else {
        for (u32 y = 0; y < by; ++y)
            for (u32 x = 0; x < bx; ++x) {
                const u8* s = blocks.data() + (static_cast<size_t>(y) * bx + x) * f->bpb;
                u8* d = channels.data() + (static_cast<size_t>(y) * 4 * t.w + x * 4) * f->channels;
                switch (fc) {
                case 26: bcn::DecodeBc1(s, d, x * 4, y * 4, t.w, t.h); break;
                case 27: bcn::DecodeBc2(s, d, x * 4, y * 4, t.w, t.h); break;
                case 28: bcn::DecodeBc3(s, d, x * 4, y * 4, t.w, t.h); break;
                case 29: bcn::DecodeBc4(s, d, x * 4, y * 4, t.w, t.h, (t.format & 255) == 2); break;
                case 30: bcn::DecodeBc5(s, d, x * 4, y * 4, t.w, t.h, (t.format & 255) == 2); break;
                case 32: bcn::DecodeBc7(s, d, x * 4, y * 4, t.w, t.h); break;
                default: return std::nullopt;
                }
            }
    }
    Image out{t.w, t.h, std::vector<u8>(static_cast<size_t>(t.w) * t.h * 4)};
    for (size_t p = 0; p < static_cast<size_t>(t.w) * t.h; ++p)
        for (u32 c = 0; c < 4; ++c) {
            const u8 sel = static_cast<u8>(t.cmap >> (c * 8));
            out.rgba[p * 4 + c] =
                sel == 0   ? 0
                : sel == 1 ? 255
                           : (sel - 2u < f->channels ? channels[p * f->channels + sel - 2] : 0);
        }
    return out;
}

std::optional<Image> DecodeBntx(std::span<const u8> source, std::string_view texture_name, AstcDecoder astc) {
    const auto b = BntxView(source);
    for (const auto& t : ParseBntxTextures(b)) {
        if (texture_name.empty() || t.name == texture_name) {
            return DecodeTexture(b, t, astc);
        }
    }
    return std::nullopt;
}

template <typename F>
void SarcWalk(std::span<const u8> s, F&& visit) {
    if (s.size() < 0x20 || !Magic(s, "SARC"))
        return;
    const bool be = s[6] == 0xfe && s[7] == 0xff;
    const u32 hs = EU16(s, 4, be);
    const u32 data = EU32(s, 0xc, be);
    if (hs + 12 > s.size() || data > s.size() || !Magic(s.subspan(hs), "SFAT"))
        return;
    const u32 count = EU16(s, hs + 6, be);
    const u32 nodes = hs + 12;
    if (count > 8192 || nodes + count * 16 > s.size())
        return;
    const u32 sfnt = nodes + count * 16;
    if (sfnt + 8 > s.size() || !Magic(s.subspan(sfnt), "SFNT"))
        return;
    const u32 names = sfnt + EU16(s, sfnt + 4, be);
    for (u32 i = 0; i < count; ++i) {
        const u32 n = nodes + i * 16;
        const u32 attr = EU32(s, n + 4, be);
        const u32 begin = EU32(s, n + 8, be), end = EU32(s, n + 12, be);
        if (!(attr & 0x01000000))
            continue;
        const u64 no = names + u64{attr & 0xffffff} * 4;
        if (no >= s.size())
            continue;
        const auto zero = std::find(s.begin() + no, s.end(), 0);
        if (zero == s.end())
            continue;
        const std::string_view name(reinterpret_cast<const char*>(s.data() + no),
                                    static_cast<size_t>(zero - s.begin()) - no);
        if (begin <= end && u64{data} + end <= s.size()) {
            if (visit(name, s.subspan(data + begin, end - begin)))
                return;
        }
    }
}

std::optional<std::vector<u8>> SarcMember(std::span<const u8> s, std::string_view wanted) {
    std::optional<std::vector<u8>> out;
    SarcWalk(s, [&](std::string_view name, std::span<const u8> bytes) {
        if (name == wanted) {
            out.emplace(bytes.begin(), bytes.end());
            return true;
        }
        return false;
    });
    return out;
}

Image RescaleBilinear(const Image& src, u32 dst_w, u32 dst_h) {
    if (src.width == dst_w && src.height == dst_h) return src;
    Image dst{dst_w, dst_h, std::vector<u8>(static_cast<size_t>(dst_w) * dst_h * 4, 0)};
    const float x_ratio = static_cast<float>(src.width - 1) / std::max(1u, dst_w - 1);
    const float y_ratio = static_cast<float>(src.height - 1) / std::max(1u, dst_h - 1);
    for (u32 y = 0; y < dst_h; ++y) {
        const float sy = y * y_ratio;
        const u32 y_l = static_cast<u32>(sy);
        const u32 y_h = std::min(y_l + 1, src.height - 1);
        const float y_weight = sy - y_l;
        for (u32 x = 0; x < dst_w; ++x) {
            const float sx = x * x_ratio;
            const u32 x_l = static_cast<u32>(sx);
            const u32 x_h = std::min(x_l + 1, src.width - 1);
            const float x_weight = sx - x_l;

            const u8* p00 = &src.rgba[(y_l * src.width + x_l) * 4];
            const u8* p10 = &src.rgba[(y_l * src.width + x_h) * 4];
            const u8* p01 = &src.rgba[(y_h * src.width + x_l) * 4];
            const u8* p11 = &src.rgba[(y_h * src.width + x_h) * 4];

            u8* out = &dst.rgba[(y * dst_w + x) * 4];
            for (int c = 0; c < 4; ++c) {
                const float top = p00[c] * (1.0f - x_weight) + p10[c] * x_weight;
                const float bot = p01[c] * (1.0f - x_weight) + p11[c] * x_weight;
                out[c] = static_cast<u8>(std::clamp(std::round(top * (1.0f - y_weight) + bot * y_weight), 0.0f, 255.0f));
            }
        }
    }
    return dst;
}

void AlphaComposite(Image& base, const Image& overlay, u32 ox, u32 oy) {
    for (u32 y = 0; y < overlay.height; ++y) {
        if (oy + y >= base.height) break;
        for (u32 x = 0; x < overlay.width; ++x) {
            if (ox + x >= base.width) break;
            const u8* src = &overlay.rgba[(y * overlay.width + x) * 4];
            const u8 a = src[3];
            if (a == 0) continue;
            u8* dst = &base.rgba[((oy + y) * base.width + (ox + x)) * 4];
            if (a == 255) {
                std::memcpy(dst, src, 4);
            } else {
                const float alpha = a / 255.0f;
                const float inv_alpha = 1.0f - alpha;
                dst[0] = static_cast<u8>(src[0] * alpha + dst[0] * inv_alpha);
                dst[1] = static_cast<u8>(src[1] * alpha + dst[1] * inv_alpha);
                dst[2] = static_cast<u8>(src[2] * alpha + dst[2] * inv_alpha);
                dst[3] = static_cast<u8>(std::min(255.0f, dst[3] + a * inv_alpha));
            }
        }
    }
}

Image TintAlphaMask(const Image& in, u8 tr, u8 tg, u8 tb) {
    Image out{in.width, in.height, std::vector<u8>(in.rgba.size())};
    for (size_t i = 0; i < in.rgba.size(); i += 4) {
        const u8 lum = in.rgba[i];
        const u8 alp = in.rgba[i + 3];
        const u8 final_a = (alp == 255) ? lum : static_cast<u8>((lum * alp) / 255);
        out.rgba[i] = tr;
        out.rgba[i + 1] = tg;
        out.rgba[i + 2] = tb;
        out.rgba[i + 3] = final_a;
    }
    return out;
}

Image CompositeCenter(u32 w, u32 h, const std::vector<std::tuple<Image, u32, u32, std::optional<std::array<u8, 3>>>>& layers) {
    Image canvas{w, h, std::vector<u8>(static_cast<size_t>(w) * h * 4, 0)};
    for (const auto& [img, sw, sh, tint] : layers) {
        if (img.rgba.empty()) continue;
        Image layer = img;
        if (tint) {
            layer = TintAlphaMask(layer, (*tint)[0], (*tint)[1], (*tint)[2]);
        }
        if (layer.width != sw || layer.height != sh) {
            layer = RescaleBilinear(layer, sw, sh);
        }
        const u32 ox = (w > sw) ? (w - sw) / 2 : 0;
        const u32 oy = (h > sh) ? (h - sh) / 2 : 0;
        AlphaComposite(canvas, layer, ox, oy);
    }
    return canvas;
}

Image ColorizeBc5Ability(const Image& raw, std::array<u8, 3> core, std::array<u8, 3> glow) {
    Image out{raw.width, raw.height, std::vector<u8>(raw.rgba.size(), 0)};
    for (size_t i = 0; i < raw.rgba.size(); i += 4) {
        const float rv = raw.rgba[i] / 255.0f;
        const float gv = raw.rgba[i + 1] / 255.0f;
        const float a = std::min(1.0f, std::max(rv, gv * 1.15f));
        if (a <= 0.01f) continue;
        const float pr = std::min(255.0f, glow[0] * gv * (1.0f - rv * 0.6f) + core[0] * rv);
        const float pg = std::min(255.0f, glow[1] * gv * (1.0f - rv * 0.6f) + core[1] * rv);
        const float pb = std::min(255.0f, glow[2] * gv * (1.0f - rv * 0.6f) + core[2] * rv);
        out.rgba[i] = static_cast<u8>(pr);
        out.rgba[i + 1] = static_cast<u8>(pg);
        out.rgba[i + 2] = static_cast<u8>(pb);
        out.rgba[i + 3] = static_cast<u8>(a * 255.0f);
    }
    return out;
}

inline void SetPixel(Image& img, int x, int y, u8 r, u8 g, u8 b, u8 a = 255) {
    if (x < 0 || x >= static_cast<int>(img.width) || y < 0 || y >= static_cast<int>(img.height)) return;
    const size_t idx = (static_cast<size_t>(y) * img.width + x) * 4;
    img.rgba[idx] = r;
    img.rgba[idx + 1] = g;
    img.rgba[idx + 2] = b;
    img.rgba[idx + 3] = a;
}

Image CreateProceduralHeart(int variant) { // 0 = red, 1 = gold, 2 = empty
    constexpr int S = 64;
    Image img{S, S, std::vector<u8>(S * S * 4, 0)};
    for (int y = 0; y < S; ++y) {
        for (int x = 0; x < S; ++x) {
            const float nx = (x - S / 2.0f) / (S * 0.40f);
            const float ny = -(y - S / 2.2f) / (S * 0.40f);
            const float a = nx * nx + ny * ny - 1.0f;
            const float heart_eq = a * a * a - nx * nx * ny * ny * ny;
            if (heart_eq <= 0.05f) {
                const bool is_border = (heart_eq > -0.15f);
                if (is_border) {
                    if (variant == 0) SetPixel(img, x, y, 40, 5, 10, 240);
                    else if (variant == 1) SetPixel(img, x, y, 70, 50, 5, 240);
                    else if (variant == 3) SetPixel(img, x, y, 195, 45, 135, 245);
                    else SetPixel(img, x, y, 45, 42, 40, 220);
                } else {
                    if (variant == 0) {
                        const float spec = (nx < -0.2f && ny > 0.2f) ? 0.35f : 0.0f;
                        SetPixel(img, x, y, static_cast<u8>(230 + spec * 25), static_cast<u8>(30 + spec * 150), static_cast<u8>(45 + spec * 120), 255);
                    } else if (variant == 1) {
                        const float spec = (nx < -0.2f && ny > 0.2f) ? 0.35f : 0.0f;
                        SetPixel(img, x, y, static_cast<u8>(255), static_cast<u8>(205 + spec * 50), static_cast<u8>(35 + spec * 150), 255);
                    } else if (variant == 3) {
                        SetPixel(img, x, y, 32, 10, 38, 235);
                    } else {
                        SetPixel(img, x, y, 32, 30, 28, 170);
                    }
                }
            }
        }
    }
    return img;
}


Image CreateProceduralStamina() {
    constexpr int S = 64;
    Image img{S, S, std::vector<u8>(S * S * 4, 0)};
    const float cx = S / 2.0f, cy = S / 2.0f;
    for (int y = 0; y < S; ++y) {
        for (int x = 0; x < S; ++x) {
            const float d = std::hypot(x - cx, y - cy);
            if (d >= 14.0f && d <= 28.0f) {
                const bool border = (d <= 16.0f || d >= 26.0f);
                if (border) {
                    SetPixel(img, x, y, 220, 185, 45, 255);
                } else {
                    SetPixel(img, x, y, 45, 235, 95, 255);
                }
            }
        }
    }
    return img;
}


Image CreateProceduralBattery() {
    constexpr int S = 64;
    Image img{S, S, std::vector<u8>(S * S * 4, 0)};
    for (int y = 0; y < S; ++y) {
        for (int x = 0; x < S; ++x) {
            if (x >= 20 && x <= 44 && y >= 14 && y <= 50) {
                const bool border = (x == 20 || x == 44 || y == 14 || y == 50);
                if (border) {
                    SetPixel(img, x, y, 180, 145, 75, 255);
                } else if ((y >= 18 && y <= 26) || (y >= 29 && y <= 37) || (y >= 40 && y <= 47)) {
                    SetPixel(img, x, y, 25, 235, 215, 255);
                } else {
                    SetPixel(img, x, y, 15, 25, 30, 255);
                }
            } else if (x >= 27 && x <= 37 && y >= 10 && y < 14) {
                SetPixel(img, x, y, 210, 175, 85, 255);
            }
        }
    }
    return img;
}


Image CreateProceduralStaminaWheel(int level) {
    constexpr int S = 96;
    Image img{S, S, std::vector<u8>(S * S * 4, 0)};
    const float cx = S / 2.0f, cy = S / 2.0f;
    const float frac = std::clamp(level / 20.0f, 0.0f, 1.0f);
    constexpr float kPi = 3.14159265358979323846f;
    const float fill_angle = frac * 2.0f * kPi;

    for (int y = 0; y < S; ++y) {
        for (int x = 0; x < S; ++x) {
            const float dx = x - cx;
            const float dy = y - cy;
            const float d = std::hypot(dx, dy);

            if (d < 26.0f) {
                SetPixel(img, x, y, 14, 24, 28, 220);
                if (d >= 24.0f) {
                    SetPixel(img, x, y, 60, 232, 181, 180);
                }
            } else if (d >= 26.0f && d <= 42.0f) {
                float angle = std::atan2(dx, -dy);
                if (angle < 0.0f) angle += 2.0f * kPi;

                const bool is_border = (d <= 27.5f || d >= 40.5f);
                if (angle <= fill_angle && frac > 0.001f) {
                    if (is_border) {
                        SetPixel(img, x, y, 220, 255, 230, 255);
                    } else {
                        const float rim = std::abs(d - 34.0f) / 6.5f;
                        u8 r = static_cast<u8>(40 + rim * 30);
                        u8 g = static_cast<u8>(238 - rim * 20);
                        u8 b = static_cast<u8>(115 + rim * 60);
                        SetPixel(img, x, y, r, g, b, 255);
                    }
                } else {
                    if (is_border) {
                        SetPixel(img, x, y, 40, 70, 60, 180);
                    } else {
                        SetPixel(img, x, y, 18, 35, 30, 200);
                    }
                }
            } else if (d > 42.0f && d <= 44.5f) {
                SetPixel(img, x, y, 20, 40, 35, 120);
            }
        }
    }
    return img;
}


Image CreateProceduralBatteryCell(int segs, bool is_blue = false) {
    constexpr int W = 32;
    constexpr int H = 64;
    Image img{W, H, std::vector<u8>(W * H * 4, 0)};
    const int active_segs = std::clamp(segs, 0, 3);

    for (int y = 0; y < H; ++y) {
        for (int x = 0; x < W; ++x) {
            if (x >= 11 && x <= 20 && y >= 3 && y <= 8) {
                const bool edge = (x == 11 || x == 20 || y == 3);
                if (edge) {
                    SetPixel(img, x, y, 220, 185, 90, 255);
                } else {
                    SetPixel(img, x, y, 180, 145, 65, 255);
                }
                continue;
            }

            if (x >= 4 && x <= 27 && y >= 8 && y <= 58) {
                const bool frame = (x <= 5 || x >= 26 || y <= 9 || y >= 57);
                if (frame) {
                    SetPixel(img, x, y, 195, 160, 80, 255);
                    continue;
                }

                int seg_idx = -1;
                if (y >= 42 && y <= 54) seg_idx = 0;
                else if (y >= 27 && y <= 39) seg_idx = 1;
                else if (y >= 12 && y <= 24) seg_idx = 2;

                if (seg_idx >= 0) {
                    if (seg_idx < active_segs) {
                        const float cy_seg = (seg_idx == 0) ? 48.0f : ((seg_idx == 1) ? 33.0f : 18.0f);
                        const float dist_core = std::abs(y - cy_seg) / 6.0f + std::abs(x - 15.5f) / 10.0f;
                        if (is_blue) {
                            if (dist_core < 0.45f) {
                                SetPixel(img, x, y, 210, 245, 255, 255);
                            } else {
                                SetPixel(img, x, y, 25, 145, 255, 255);
                            }
                        } else {
                            if (dist_core < 0.45f) {
                                SetPixel(img, x, y, 220, 255, 245, 255);
                            } else {
                                SetPixel(img, x, y, 50, 235, 185, 255);
                            }
                        }
                    } else {
                        SetPixel(img, x, y, 12, 22, 26, 230);
                    }
                } else {
                    SetPixel(img, x, y, 35, 50, 52, 240);
                }
            }
        }
    }
    return img;
}


Image CreateProceduralRupee() {
    constexpr int S = 64;
    Image img{S, S, std::vector<u8>(S * S * 4, 0)};
    for (int y = 0; y < S; ++y) {
        for (int x = 0; x < S; ++x) {
            const float dx = std::abs(x - 32.0f);
            const float dy = std::abs(y - 32.0f);
            if (dx <= 17.0f && dy <= 27.0f && (dx * 1.5f + dy) <= 39.0f) {
                const bool edge = (dx >= 15.5f || dy >= 25.5f || (dx * 1.5f + dy) >= 36.5f);
                if (edge) {
                    SetPixel(img, x, y, 10, 80, 30, 255);
                } else {
                    const float facet = (x < 32) ? 0.2f : -0.1f;
                    SetPixel(img, x, y, static_cast<u8>(30 + facet * 50), static_cast<u8>(225 + facet * 30), static_cast<u8>(90 + facet * 40), 255);
                }
            }
        }
    }
    return img;
}


Image CreateProceduralStar(bool filled) {
    constexpr int S = 48;
    Image img{S, S, std::vector<u8>(S * S * 4, 0)};
    constexpr float kPi = 3.14159265f;
    // 5-pointed star polygon
    std::array<float, 10> vx{}, vy{};
    for (int i = 0; i < 10; ++i) {
        const float ang = -kPi * 0.5f + i * (kPi / 5.0f);
        const float rad = (i % 2 == 0) ? 20.5f : 8.8f;
        vx[i] = 24.0f + rad * std::cos(ang);
        vy[i] = 24.5f + rad * std::sin(ang);
    }
    auto in_star = [&](float px, float py) -> bool {
        bool inside = false;
        for (int i = 0, j = 9; i < 10; j = i++) {
            const bool cond = ((vy[i] > py) != (vy[j] > py)) &&
                              (px < (vx[j] - vx[i]) * (py - vy[i]) / ((vy[j] - vy[i]) + 1e-6f) + vx[i]);
            if (cond) inside = !inside;
        }
        return inside;
    };
    for (int y = 0; y < S; ++y) {
        for (int x = 0; x < S; ++x) {
            if (!in_star(x + 0.5f, y + 0.5f)) continue;
            bool border = false;
            for (int oy = -2; oy <= 2 && !border; ++oy) {
                for (int ox = -2; ox <= 2 && !border; ++ox) {
                    if (!in_star(x + 0.5f + ox, y + 0.5f + oy)) border = true;
                }
            }
            if (filled) {
                if (border) SetPixel(img, x, y, 110, 75, 10, 255);
                else SetPixel(img, x, y, 255, 218, 72, 255);
            } else {
                if (border) SetPixel(img, x, y, 100, 120, 130, 220);
                else SetPixel(img, x, y, 36, 48, 56, 170);
            }
        }
    }
    return img;
}

Image CreateProceduralPin(u8 r, u8 g, u8 b) {
    constexpr int S = 64;
    Image img{S, S, std::vector<u8>(S * S * 4, 0)};
    for (int y = 0; y < S; ++y) {
        for (int x = 0; x < S; ++x) {
            const float dx = x - 32.0f;
            const float dy = y - 24.0f;
            const float d_head = std::hypot(dx, dy);
            const bool in_head = (d_head <= 16.5f);
            const bool in_tail = (y >= 32 && y <= 58 && std::abs(dx) <= (58.0f - y) * 0.48f);
            if (!in_head && !in_tail) continue;
            const bool edge = (in_head && d_head >= 13.8f && y < 36) ||
                              (in_tail && (y >= 55 || std::abs(dx) >= (58.0f - y) * 0.48f - 2.3f));
            const bool core = (d_head <= 6.2f);
            if (edge) {
                SetPixel(img, x, y, 10, 16, 22, 255);
            } else if (core) {
                SetPixel(img, x, y, 255, 250, 230, 255);
            } else {
                SetPixel(img, x, y, r, g, b, 255);
            }
        }
    }
    return img;
}
Image CreateProceduralKorok(bool found) {
    constexpr int S = 64;
    Image img{S, S, std::vector<u8>(S * S * 4, 0)};
    for (int y = 0; y < S; ++y) {
        for (int x = 0; x < S; ++x) {
            const float dx = (x - 32.0f);
            const float dy = (y - 32.0f);
            const float r = std::hypot(dx, dy);
            const float angle = std::atan2(dy, dx);
            const float leaf_r = 22.0f + 6.0f * std::cos(angle * 2.0f + 1.2f);
            if (r <= leaf_r) {
                const bool border = (r >= leaf_r - 2.5f);
                if (border) {
                    SetPixel(img, x, y, found ? 160 : 20, found ? 120 : 80, found ? 20 : 25, 255);
                } else {
                    if (found) {
                        SetPixel(img, x, y, 255, 215, 35, 255);
                    } else {
                        SetPixel(img, x, y, 75, 205, 70, 255);
                    }
                }
                if ((std::hypot(dx + 6.0f, dy + 2.0f) <= 3.2f) || (std::hypot(dx - 6.0f, dy + 2.0f) <= 3.2f)) {
                    SetPixel(img, x, y, found ? 255 : 30, found ? 255 : 40, found ? 255 : 20, 255);
                }
            } else if (dx >= -2.0f && dx <= 2.0f && y >= 50 && y <= 58) {
                SetPixel(img, x, y, 120, 85, 45, 255);
            }
        }
    }
    return img;
}


Image CreateProceduralAbility(std::string_view ab) {
    constexpr int S = 144;
    Image img{S, S, std::vector<u8>(S * S * 4, 0)};
    const float cx = S / 2.0f, cy = S / 2.0f;
    u8 cr = 255, cg = 255, cb = 255;
    u8 gr = 50, gg = 200, gb = 255;
    if (ab == "ultrahand") {
        cr = 255; cg = 235; cb = 120; gr = 255; gg = 95; gb = 25;
    } else if (ab == "fuse") {
        cr = 210; cg = 255; cb = 245; gr = 30; gg = 225; gb = 185;
    } else if (ab == "ascend") {
        cr = 220; cg = 255; cb = 200; gr = 65; gg = 235; gb = 115;
    } else if (ab == "recall") {
        cr = 255; cg = 248; cb = 175; gr = 240; gg = 195; gb = 40;
    } else if (ab == "autobuild") {
        cr = 235; cg = 210; cb = 255; gr = 175; gg = 95; gb = 255;
    }

    for (int y = 0; y < S; ++y) {
        for (int x = 0; x < S; ++x) {
            const float d = std::hypot(x - cx, y - cy);
            if (d <= 66.0f) {
                const float alpha_pad = std::max(0.0f, 1.0f - (d / 66.0f));
                SetPixel(img, x, y, 12, 18, 22, static_cast<u8>(220 * alpha_pad));
                if (d >= 58.0f && d <= 64.0f) {
                    SetPixel(img, x, y, gr, gg, gb, 230);
                }
            }
        }
    }

    if (ab == "ultrahand") {
        for (int y = 20; y < S - 20; ++y) {
            for (int x = 20; x < S - 20; ++x) {
                const float dx = x - cx, dy = y - cy;
                if (std::hypot(dx, dy - 8.0f) <= 16.0f) {
                    SetPixel(img, x, y, cr, cg, cb, 255);
                }
                for (int finger = -2; finger <= 2; ++finger) {
                    const float fx = cx + finger * 10.0f;
                    const float fy = cy - 26.0f + std::abs(finger) * 5.0f;
                    if (std::hypot(x - fx, y - fy) <= 5.5f) {
                        SetPixel(img, x, y, cr, cg, cb, 255);
                    }
                }
            }
        }
    } else if (ab == "fuse") {
        for (int y = 20; y < S - 20; ++y) {
            for (int x = 20; x < S - 20; ++x) {
                const float dx = x - cx, dy = y - cy;
                const float d1 = std::abs(dx + dy * 0.5f) + std::abs(-dx * 0.5f + dy);
                const float d2 = std::abs(dx - dy * 0.5f) + std::abs(dx * 0.5f + dy);
                if (d1 <= 24.0f || d2 <= 24.0f) {
                    const bool edge = (d1 >= 19.0f && d1 <= 24.0f) || (d2 >= 19.0f && d2 <= 24.0f);
                    if (edge) SetPixel(img, x, y, cr, cg, cb, 255);
                    else SetPixel(img, x, y, gr, gg, gb, 180);
                }
            }
        }
    } else if (ab == "ascend") {
        for (int y = 25; y < S - 25; ++y) {
            for (int x = 25; x < S - 25; ++x) {
                const float dx = x - cx, dy = y - cy;
                if (std::abs(dy + 18.0f) <= 3.5f && std::abs(dx) <= 38.0f) {
                    SetPixel(img, x, y, cr, cg, cb, 255);
                }
                for (float off_y : {-4.0f, 14.0f}) {
                    const float dist = std::abs(dy - off_y) - (1.0f - std::abs(dx) / 24.0f) * 16.0f;
                    if (std::abs(dist) <= 3.5f && std::abs(dx) <= 24.0f) {
                        SetPixel(img, x, y, cr, cg, cb, 255);
                    }
                }
            }
        }
    } else if (ab == "recall") {
        for (int y = 20; y < S - 20; ++y) {
            for (int x = 20; x < S - 20; ++x) {
                const float dx = x - cx, dy = y - cy;
                const float r = std::hypot(dx, dy);
                const float a = std::atan2(dy, dx);
                if (r >= 18.0f && r <= 32.0f && (a < 1.8f || a > 2.8f)) {
                    SetPixel(img, x, y, cr, cg, cb, 255);
                }
                if (std::hypot(x - (cx - 16.0f), y - (cy - 22.0f)) <= 7.0f) {
                    SetPixel(img, x, y, gr, gg, gb, 255);
                }
            }
        }
    } else if (ab == "autobuild") {
        for (int y = 25; y < S - 25; ++y) {
            for (int x = 25; x < S - 25; ++x) {
                const float dx = x - cx, dy = y - cy;
                const float iso_top = std::abs(dx) * 0.5f + std::abs(dy + 12.0f);
                if (iso_top <= 18.0f) {
                    const bool border = (iso_top >= 15.0f);
                    SetPixel(img, x, y, border ? cr : gr, border ? cg : gg, border ? cb : gb, 240);
                }
                if (std::abs(dx) <= 18.0f && dy >= -4.0f && dy <= 22.0f) {
                    if (std::abs(dx) >= 15.0f || dy >= 19.0f || std::abs(dx) <= 2.0f) {
                        SetPixel(img, x, y, cr, cg, cb, 255);
                    }
                }
            }
        }
    } else if (ab == "camera") {
        // Appareil photo Sheikah Pru'ha : corps rectangulaire arrondi, objectif central, voyant lumineux
        for (int y = 20; y < S - 20; ++y) {
            for (int x = 20; x < S - 20; ++x) {
                const float dx = x - cx, dy = y - cy;
                // Corps de l'appareil
                if (std::abs(dx) <= 30.0f && dy >= -10.0f && dy <= 24.0f) {
                    const bool edge = (std::abs(dx) >= 27.0f || dy <= -7.0f || dy >= 21.0f);
                    SetPixel(img, x, y, edge ? cr : gr, edge ? cg : gg, edge ? cb : gb, edge ? 255 : 210);
                }
                // Viseur supérieur
                if (dx >= -22.0f && dx <= -6.0f && dy >= -18.0f && dy <= -10.0f) {
                    SetPixel(img, x, y, cr, cg, cb, 255);
                }
                // Déclencheur
                if (dx >= 10.0f && dx <= 22.0f && dy >= -15.0f && dy <= -10.0f) {
                    SetPixel(img, x, y, gr, gg, gb, 255);
                }
                // Objectif circulaire
                const float r_lens = std::hypot(dx, dy - 7.0f);
                if (r_lens <= 16.0f) {
                    if (r_lens >= 13.0f || r_lens <= 4.0f) {
                        SetPixel(img, x, y, cr, cg, cb, 255);
                    } else if (r_lens <= 11.0f && r_lens >= 6.0f) {
                        SetPixel(img, x, y, gr, gg, gb, 240);
                    }
                }
            }
        }
    }
    return img;
}


Image CreateProceduralAttachmentIcon(std::string_view actor) {
    constexpr int S = 96;
    Image img{S, S, std::vector<u8>(S * S * 4, 0)};
    const float cx = S / 2.0f, cy = S / 2.0f;

    const auto has = [&](std::string_view sub) {
        return actor.find(sub) != std::string_view::npos;
    };

    auto draw_talus_heart = [&](u8 r0, u8 g0, u8 b0, u8 r1, u8 g1, u8 b1,
                                u8 spot_r, u8 spot_g, u8 spot_b,
                                u8 vein_r, u8 vein_g, u8 vein_b,
                                bool use_veins, bool jagged) {
        static constexpr std::array<std::array<float, 3>, 6> kSpots = {{
            {-14.0f, -10.0f, 5.8f},
            { 12.0f, -13.0f, 5.2f},
            {-16.0f,  10.0f, 5.0f},
            {  2.0f,  -2.0f, 6.4f},
            { 15.0f,   9.0f, 5.6f},
            { -3.0f,  16.0f, 4.8f},
        }};
        for (int y = 8; y < S - 8; ++y) {
            for (int x = 8; x < S - 8; ++x) {
                const float ox = x - cx;
                const float oy = y - cy;
                const float dx = ox / 34.0f;
                const float dy = oy / 31.0f;
                float poly = std::max({
                    std::abs(dx) + std::abs(dy) * 0.42f,
                    std::abs(dy) + std::abs(dx) * 0.38f,
                    std::abs(dx * 0.72f + dy * 0.68f) * 1.15f,
                    std::abs(dx * 0.65f - dy * 0.75f) * 1.12f
                });
                if (jagged) {
                    const float spike = 0.08f * std::sin(std::atan2(dy, dx) * 7.0f + 0.6f);
                    poly -= spike;
                }
                if (poly <= 1.0f) {
                    const bool border = (poly >= 0.89f);
                    const float f1 = std::clamp(0.5f - (dx * 0.42f + dy * 0.48f), 0.0f, 1.0f);
                    const bool ridge = (std::abs(dx * 0.42f + dy * 0.32f - 0.05f) < 0.045f) ||
                                       (std::abs(dx * -0.52f + dy * 0.38f + 0.12f) < 0.045f);
                    float r = r1 + (r0 - r1) * f1;
                    float g = g1 + (g0 - g1) * f1;
                    float b = b1 + (b0 - b1) * f1;
                    if (ridge) {
                        r = std::min(255.0f, r * 1.16f + 12.0f);
                        g = std::min(255.0f, g * 1.16f + 12.0f);
                        b = std::min(255.0f, b * 1.16f + 12.0f);
                    }
                    if (!border) {
                        for (const auto& sp : kSpots) {
                            const float sd = std::hypot((ox - sp[0]) * 1.05f, (oy - sp[1]) * 0.92f) / sp[2];
                            if (sd <= 1.0f) {
                                const bool sp_hl = ((ox - sp[0]) + (oy - sp[1]) < -sp[2] * 0.35f) && sd > 0.45f;
                                if (use_veins && sd <= 0.55f) {
                                    r = vein_r; g = vein_g; b = vein_b;
                                } else {
                                    r = sp_hl ? std::min(255.0f, spot_r * 1.35f + 22.0f) : spot_r;
                                    g = sp_hl ? std::min(255.0f, spot_g * 1.35f + 22.0f) : spot_g;
                                    b = sp_hl ? std::min(255.0f, spot_b * 1.35f + 22.0f) : spot_b;
                                }
                            }
                        }
                        if (use_veins) {
                            const float v1 = std::abs(dx * 0.85f - dy * 0.55f + 0.06f * std::sin(dy * 9.0f));
                            const float v2 = std::abs(dx * 0.40f + dy * 0.90f - 0.14f + 0.05f * std::cos(dx * 8.0f));
                            const float vd = std::min(v1, v2);
                            if (vd < 0.075f && poly < 0.84f) {
                                const float t = 1.0f - (vd / 0.075f);
                                r = r + (vein_r - r) * t;
                                g = g + (vein_g - g) * t;
                                b = b + (vein_b - b) * t;
                            }
                        }
                    } else {
                        r *= 0.38f;
                        g *= 0.38f;
                        b *= 0.38f;
                    }
                    SetPixel(img, x, y,
                             static_cast<u8>(std::clamp(r, 12.0f, 255.0f)),
                             static_cast<u8>(std::clamp(g, 12.0f, 255.0f)),
                             static_cast<u8>(std::clamp(b, 12.0f, 255.0f)), 255);
                }
            }
        }
    };

    // 1. World-only boss drops & Talus hearts (exact visual identity)
    if (actor == "Item_Enemy_137") {
        // Coeur de Lithorok: pale granite boulder with dark mineral ore chunks
        draw_talus_heart(178, 182, 186, 86, 90, 98, 32, 36, 42, 0, 0, 0, false, false);
        return img;
    }
    if (actor == "Item_Enemy_138") {
        // Coeur de Lithorok nox: dark slate boulder with cyan luminous crystals
        draw_talus_heart(72, 86, 98, 34, 42, 50, 42, 165, 160, 85, 250, 228, true, false);
        return img;
    }
    if (actor == "Item_Enemy_139") {
        // Coeur de Lithorok rare: dark charcoal boulder with gleaming gold ore
        draw_talus_heart(78, 76, 86, 38, 36, 44, 195, 145, 32, 255, 224, 95, true, false);
        return img;
    }
    if (actor == "Item_Enemy_140") {
        // Coeur de Magrok: charred volcanic basalt with molten fiery orange lava veins
        draw_talus_heart(76, 48, 42, 38, 22, 20, 210, 72, 12, 255, 195, 45, true, false);
        return img;
    }
    if (actor == "Item_Enemy_141") {
        // Coeur de Cryorok: jagged frost-white and glacial-blue ice crystal boulder
        draw_talus_heart(232, 250, 255, 92, 178, 232, 185, 238, 255, 245, 254, 255, true, true);
        return img;
    }
    if (actor == "Item_Enemy_220") {
        // Machoire de Glagayla: curved twin-blade indigo carapace jaw with frost teeth
        for (int y = 8; y < S - 8; ++y) {
            for (int x = 8; x < S - 8; ++x) {
                const float dx = x - cx;
                const float dy = y - (cy + 4.0f);
                const float outer = std::hypot(dx * 0.92f, (dy + 6.0f) * 1.05f);
                const float inner = std::hypot(dx * 1.10f, (dy - 4.0f) * 1.08f);
                const bool crescent = (outer <= 36.0f && inner >= 16.0f && dy < 16.0f && std::abs(dx) > 5.0f);
                const bool tooth = (inner >= 12.0f && inner < 17.5f && dy < 12.0f && std::abs(dx) > 9.0f &&
                                    (static_cast<int>(std::atan2(dy - 4.0f, dx) * 10.0f) & 1) == 0);
                if (tooth) {
                    SetPixel(img, x, y, 182, 242, 255, 255);
                } else if (crescent) {
                    const bool rim = (outer >= 33.5f || inner <= 18.0f);
                    const float sh = std::clamp(1.0f - (dy + 20.0f) / 60.0f, 0.5f, 1.2f);
                    if (rim) SetPixel(img, x, y, 36, 22, 62, 255);
                    else SetPixel(img, x, y,
                                  static_cast<u8>(std::clamp(74.0f * sh, 30.0f, 130.0f)),
                                  static_cast<u8>(std::clamp(50.0f * sh, 20.0f, 95.0f)),
                                  static_cast<u8>(std::clamp(124.0f * sh, 50.0f, 195.0f)), 255);
                }
            }
        }
        return img;
    }
    if (actor == "Item_Enemy_221") {
        // Patte de Lithogohma: dark marbled volcanic rock club with crimson-orange veins
        draw_talus_heart(74, 48, 62, 36, 22, 32, 185, 58, 72, 255, 118, 68, true, true);
        return img;
    }
    if (actor == "Item_Enemy_225" || actor == "Item_Enemy_226" || actor == "Item_Enemy_227") {
        // Noyau de Golemax I/II/III: 3D isometric Zonai cube with glowing emerald runes
        const int tier = (actor == "Item_Enemy_227") ? 3 : (actor == "Item_Enemy_226" ? 2 : 1);
        const u8 top_rgb[3]   = {static_cast<u8>(tier == 3 ? 225 : (tier == 2 ? 142 : 146)), static_cast<u8>(tier == 3 ? 195 : (tier == 2 ? 168 : 152)), static_cast<u8>(tier == 3 ? 90 : (tier == 2 ? 122 : 146))};
        const u8 left_rgb[3]  = {static_cast<u8>(tier == 3 ? 168 : (tier == 2 ? 96 : 104)),  static_cast<u8>(tier == 3 ? 140 : (tier == 2 ? 122 : 110)), static_cast<u8>(tier == 3 ? 56 : (tier == 2 ? 86 : 106))};
        const u8 right_rgb[3] = {static_cast<u8>(tier == 3 ? 118 : (tier == 2 ? 68 : 74)),   static_cast<u8>(tier == 3 ? 96 : (tier == 2 ? 90 : 78)),   static_cast<u8>(tier == 3 ? 36 : (tier == 2 ? 64 : 76))};
        for (int y = 10; y < S - 10; ++y) {
            for (int x = 10; x < S - 10; ++x) {
                const float dx = x - cx;
                const float dy = y - cy;
                const float hx = std::abs(dx) / 30.0f;
                const float hy = (std::abs(dy) + std::abs(dx) * 0.56f) / 34.0f;
                if (hx <= 1.0f && hy <= 1.0f) {
                    const bool outer = (hx >= 0.90f || hy >= 0.90f);
                    const bool seam = (std::abs(dx) < 1.8f && dy >= 0.0f) ||
                                      (std::abs(dy - (-0.56f * std::abs(dx) + 2.0f)) < 1.8f && dy <= 4.0f);
                    const u8* col = (dy < -0.56f * std::abs(dx) + 2.0f) ? top_rgb : (dx < 0.0f ? left_rgb : right_rgb);
                    const float rune_d = std::max(std::abs(dx), std::abs(dy - (dy < 0 ? -13.0f : 12.0f)));
                    const bool rune = !outer && ((dy < -2.0f && std::abs(std::abs(dx) * 0.55f + std::abs(dy + 13.0f) - 9.0f) < 1.6f) ||
                                                 (dy > 2.0f && std::abs(rune_d - 16.0f) < 1.8f && std::abs(dx) > 5.0f));
                    if (outer || seam) {
                        SetPixel(img, x, y, 28, 34, 32, 255);
                    } else if (rune) {
                        SetPixel(img, x, y, tier == 3 ? 95 : 70, 255, tier == 3 ? 215 : 170, 255);
                    } else {
                        SetPixel(img, x, y, col[0], col[1], col[2], 255);
                    }
                }
            }
        }
        return img;
    }

    // 2. Explosive / Spiked / Special World Objects
    if (has("BarrelBomb") || has("TimerBarrelBomb")) {
        for (int y = 14; y < S - 14; ++y) {
            for (int x = 18; x < S - 18; ++x) {
                const float dx = x - cx, dy = y - cy;
                const float w_lim = 25.0f - (dy * dy) / 140.0f;
                if (std::abs(dx) <= w_lim && std::abs(dy) <= 32.0f) {
                    const bool border = (std::abs(dx) >= w_lim - 2.5f || std::abs(dy) >= 29.5f);
                    const bool hoop = (std::abs(std::abs(dy) - 16.0f) <= 2.5f);
                    const bool skull = (std::hypot(dx, dy) <= 7.5f);
                    if (border || hoop) SetPixel(img, x, y, 42, 44, 48, 255);
                    else if (skull) SetPixel(img, x, y, 255, 232, 130, 255);
                    else {
                        const float sh = 1.0f - (dx / 45.0f);
                        SetPixel(img, x, y,
                                 static_cast<u8>(std::clamp(205.0f * sh, 95.0f, 250.0f)),
                                 static_cast<u8>(std::clamp(48.0f * sh, 20.0f, 80.0f)),
                                 static_cast<u8>(std::clamp(42.0f * sh, 20.0f, 70.0f)), 255);
                    }
                }
            }
        }
        return img;
    }
    if (has("Spike") || has("ArmorSpike")) {
        for (int y = 8; y < S - 8; ++y) {
            for (int x = 8; x < S - 8; ++x) {
                const float dx = x - cx, dy = y - cy;
                const float r = std::hypot(dx, dy);
                const float a = std::atan2(dy, dx);
                const float spike_r = 24.0f + 11.0f * std::max(0.0f, std::cos(a * 8.0f));
                if (r <= spike_r) {
                    const bool border = (r >= spike_r - 2.2f);
                    const float sh = std::clamp(0.95f - (dx + dy) / 68.0f, 0.35f, 1.35f);
                    if (border) SetPixel(img, x, y, 28, 32, 38, 255);
                    else SetPixel(img, x, y,
                                  static_cast<u8>(std::clamp(92.0f * sh, 30.0f, 210.0f)),
                                  static_cast<u8>(std::clamp(98.0f * sh, 34.0f, 215.0f)),
                                  static_cast<u8>(std::clamp(110.0f * sh, 40.0f, 225.0f)), 255);
                }
            }
        }
        return img;
    }
    if (has("SnowBall")) {
        for (int y = 12; y < S - 12; ++y) {
            for (int x = 12; x < S - 12; ++x) {
                const float dx = x - cx, dy = y - cy;
                const float r = std::hypot(dx, dy);
                if (r <= 31.0f) {
                    const bool border = (r >= 28.5f);
                    const float sh = std::clamp(0.92f - (dx * 0.4f + dy * 0.5f) / 48.0f, 0.65f, 1.0f);
                    if (border) SetPixel(img, x, y, 130, 165, 190, 255);
                    else SetPixel(img, x, y,
                                  static_cast<u8>(232 * sh), static_cast<u8>(244 * sh), static_cast<u8>(255 * sh), 255);
                }
            }
        }
        return img;
    }
    if (has("Pot")) {
        for (int y = 14; y < S - 12; ++y) {
            for (int x = 18; x < S - 18; ++x) {
                const float dx = x - cx, dy = y - (cy + 3.0f);
                const bool neck = (dy >= -28.0f && dy <= -18.0f && std::abs(dx) <= (dy < -24.0f ? 17.0f : 12.0f));
                const float body = std::hypot(dx / 25.0f, (dy - 4.0f) / 26.0f);
                if (neck || body <= 1.0f) {
                    const bool border = (!neck && body >= 0.90f) || (neck && std::abs(dx) >= 14.5f);
                    const float sh = std::clamp(1.0f - (dx + dy * 0.4f) / 55.0f, 0.55f, 1.25f);
                    if (border) SetPixel(img, x, y, 92, 48, 30, 255);
                    else SetPixel(img, x, y,
                                  static_cast<u8>(std::clamp(185.0f * sh, 90.0f, 235.0f)),
                                  static_cast<u8>(std::clamp(112.0f * sh, 50.0f, 165.0f)),
                                  static_cast<u8>(std::clamp(72.0f * sh, 30.0f, 115.0f)), 255);
                }
            }
        }
        return img;
    }

    // 3. Generic World Materials & Props
    const bool is_lava = has("Lava") || has("DungeonBoss_Goron_Rock");
    const bool is_luminous = has("Luminous") || has("Light") || has("RockParts_C_S_05");
    const bool is_rock = has("Rock") || has("Stone") || has("Boulder") || has("Pebble") ||
                         has("LiftRock") || has("Grave") || has("Statue") || has("Block") ||
                         has("FallFloor") || has("Debris") || has("MeatRock") ||
                         has("Enemy_145") || has("Enemy_146");
    const bool is_ice  = has("Ice") || has("Icicle");
    const bool is_wood = has("Wood") || has("Log") || has("Lumber") || has("Board") ||
                         has("Barrel") || has("Kibako") || has("Box") || has("Raft") || has("Wagon") ||
                         has("Wheel") || has("Cart") || has("Shelter") || has("Scaffold") || has("Tree") ||
                         has("Sail") || has("Pole") || has("Stick");
    const bool is_iron = has("Iron") || has("Metal") || has("Steel") || has("Cage") || has("Train") ||
                         has("Chain") || has("Weapon") || has("Fence") || has("Chassis") || has("Gear");

    if (is_rock || is_lava || is_luminous) {
        draw_talus_heart(
            is_lava ? 98 : (is_luminous ? 92 : 142),
            is_lava ? 56 : (is_luminous ? 222 : 148),
            is_lava ? 52 : (is_luminous ? 208 : 156),
            is_lava ? 48 : (is_luminous ? 42 : 76),
            is_lava ? 26 : (is_luminous ? 120 : 80),
            is_lava ? 24 : (is_luminous ? 115 : 86),
            92, 96, 102,
            is_lava ? 255 : (is_luminous ? 160 : 120),
            is_lava ? 125 : (is_luminous ? 255 : 126),
            is_lava ? 25 : (is_luminous ? 245 : 134),
            is_lava || is_luminous, false);
    } else if (is_ice) {
        draw_talus_heart(228, 248, 255, 92, 175, 228, 180, 236, 255, 245, 254, 255, true, true);
    } else if (is_wood) {
        for (int y = 14; y < S - 14; ++y) {
            for (int x = 12; x < S - 12; ++x) {
                const float dx = x - cx;
                const float dy = y - cy;
                if (std::abs(dx) <= 32.0f && std::abs(dy) <= 24.0f) {
                    const bool border = (std::abs(dx) >= 29.0f || std::abs(dy) >= 21.0f);
                    const bool band = (std::abs(std::abs(dx) - 18.0f) <= 2.5f);
                    const bool grain = ((y % 7) == 0);
                    if (border) {
                        SetPixel(img, x, y, 68, 42, 22, 255);
                    } else if (band) {
                        SetPixel(img, x, y, 105, 112, 120, 255);
                    } else {
                        const float sh = 1.0f - (dy / 48.0f);
                        const u8 r = static_cast<u8>(std::clamp((grain ? 145.0f : 178.0f) * sh, 70.0f, 225.0f));
                        const u8 g = static_cast<u8>(std::clamp((grain ? 96.0f : 122.0f) * sh, 45.0f, 175.0f));
                        const u8 b = static_cast<u8>(std::clamp((grain ? 52.0f : 68.0f) * sh, 25.0f, 115.0f));
                        SetPixel(img, x, y, r, g, b, 255);
                    }
                }
            }
        }
    } else if (is_iron) {
        for (int y = 8; y < S - 8; ++y) {
            for (int x = 8; x < S - 8; ++x) {
                const float dx = x - cx;
                const float dy = y - cy;
                const float r = std::hypot(dx, dy);
                if (r <= 30.0f) {
                    const bool border = (r >= 27.0f);
                    const float spec = std::max(0.0f, 1.0f - std::hypot(dx + 10.0f, dy + 10.0f) / 22.0f);
                    if (border) {
                        SetPixel(img, x, y, 35, 42, 48, 255);
                    } else {
                        const u8 v = static_cast<u8>(std::clamp(85.0f + spec * 145.0f, 45.0f, 240.0f));
                        SetPixel(img, x, y, v, static_cast<u8>(std::min(255, v + 6)), static_cast<u8>(std::min(255, v + 14)), 255);
                    }
                }
            }
        }
    } else {
        return RescaleBilinear(CreateProceduralAbility("fuse"), S, S);
    }
    return img;
}


static std::mutex g_totk_dict_mutex;
static ZSTD_DDict* g_totk_ddict{nullptr};
static std::vector<u8> g_totk_ddict_buf;
static bool g_totk_ddict_tried{false};

inline void EnsureTotkDict(const RomfsReader& read) {
    std::lock_guard lock{g_totk_dict_mutex};
    if (g_totk_ddict_tried) return;
    g_totk_ddict_tried = true;
    const auto raw_pack = read("Pack/ZsDic.pack.zs");
    if (!raw_pack || raw_pack->size() < 4) return;
    const unsigned long long sz = ZSTD_getFrameContentSize(raw_pack->data(), raw_pack->size());
    if (sz == ZSTD_CONTENTSIZE_ERROR || sz == ZSTD_CONTENTSIZE_UNKNOWN || sz > 16 * 1024 * 1024) return;
    std::vector<u8> sarc_bytes(static_cast<size_t>(sz));
    const size_t got = ZSTD_decompress(sarc_bytes.data(), sarc_bytes.size(), raw_pack->data(), raw_pack->size());
    if (ZSTD_isError(got) || got != sarc_bytes.size()) return;
    auto dict_member = SarcMember(sarc_bytes, "zs.zsdic");
    if (dict_member && !dict_member->empty()) {
        g_totk_ddict_buf = std::move(*dict_member);
        g_totk_ddict = ZSTD_createDDict(g_totk_ddict_buf.data(), g_totk_ddict_buf.size());
    }
}

inline std::optional<std::vector<u8>> DecompressTotkZstd(std::span<const u8> in, const RomfsReader& read) {
    if (in.size() < 4) return std::nullopt;
    if (dsmod_sdk::Le32(in.data()) != 0xFD2FB528u) {
        return std::vector<u8>(in.begin(), in.end());
    }
    const unsigned long long sz = ZSTD_getFrameContentSize(in.data(), in.size());
    if (sz == ZSTD_CONTENTSIZE_ERROR || sz == ZSTD_CONTENTSIZE_UNKNOWN || sz > MaxSource)
        return std::nullopt;
    std::vector<u8> out(static_cast<size_t>(sz));
    const u32 dict_id = ZSTD_getDictID_fromFrame(in.data(), in.size());
    if (dict_id != 0) {
        EnsureTotkDict(read);
        std::lock_guard lock{g_totk_dict_mutex};
        if (!g_totk_ddict) return std::nullopt;
        ZSTD_DCtx* dctx = ZSTD_createDCtx();
        if (!dctx) return std::nullopt;
        const size_t got = ZSTD_decompress_usingDDict(dctx, out.data(), out.size(), in.data(), in.size(), g_totk_ddict);
        ZSTD_freeDCtx(dctx);
        if (ZSTD_isError(got) || got != out.size()) return std::nullopt;
        return out;
    } else {
        const size_t got = ZSTD_decompress(out.data(), out.size(), in.data(), in.size());
        if (ZSTD_isError(got) || got != out.size()) return std::nullopt;
        return out;
    }
}

} // namespace

struct Decoder::Impl {
    explicit Impl(size_t b) : budget(b) {}
    ~Impl() = default;

    size_t budget, used{0};
    AstcDecoder astc{};
    std::mutex mutex;
    std::unordered_map<std::string, std::shared_ptr<const Image>> images;
    std::list<std::string> lru;

    // Cached Common Combined BNTX bytes across calls
    std::vector<u8> common_bntx;
    bool common_bntx_tried{false};

    std::optional<std::vector<u8>> DecompressZstd(std::span<const u8> in, const RomfsReader& read) {
        return DecompressTotkZstd(in, read);
    }

    void EnsureCommonBntx(const RomfsReader& read) {
        if (common_bntx_tried) return;
        common_bntx_tried = true;
        static const char* const kCandidates[] = {
            "UI/LayoutArchive/Common.Product.143.Nin_NX_NVN.blarc.zs",
            "UI/LayoutArchive/Common.Product.142.Nin_NX_NVN.blarc.zs",
            "UI/LayoutArchive/Common.Product.141.Nin_NX_NVN.blarc.zs",
            "UI/LayoutArchive/Common.Product.140.Nin_NX_NVN.blarc.zs",
            "UI/LayoutArchive/Common.Product.130.Nin_NX_NVN.blarc.zs",
            "UI/LayoutArchive/Common.Product.120.Nin_NX_NVN.blarc.zs",
            "UI/LayoutArchive/Common.Product.112.Nin_NX_NVN.blarc.zs",
            "UI/LayoutArchive/Common.Product.111.Nin_NX_NVN.blarc.zs",
            "UI/LayoutArchive/Common.Product.110.Nin_NX_NVN.blarc.zs",
            "UI/LayoutArchive/Common.Product.100.Nin_NX_NVN.blarc.zs",
        };
        for (const char* path : kCandidates) {
            const auto raw = read(path);
            if (!raw) continue;
            const auto sarc_bytes = DecompressZstd(*raw, read);
            if (!sarc_bytes) continue;
            auto bntx_bytes = SarcMember(*sarc_bytes, "timg/__Combined.bntx");
            if (bntx_bytes && !bntx_bytes->empty()) {
                common_bntx = std::move(*bntx_bytes);
                break;
            }
        }
    }

    std::optional<Image> GetCommonTexture(std::string_view name, const RomfsReader& read) {
        EnsureCommonBntx(read);
        if (common_bntx.empty()) return std::nullopt;
        return DecodeBntx(common_bntx, name, astc);
    }
};

Decoder::Decoder(size_t budget) : impl_(std::make_unique<Impl>(budget)) {}
Decoder::~Decoder() = default;

void Decoder::SetAstcDecoder(AstcDecoder decoder) {
    std::scoped_lock lock{impl_->mutex};
    impl_->astc = decoder;
}

std::shared_ptr<const Image> Decoder::Load(const RomfsReader& read, std::string_view key) {
    constexpr std::string_view prefix = "module:totk:";
    if (!key.starts_with(prefix)) return nullptr;
    const std::string_view path = key.substr(prefix.size());
    const std::string k{key};

    {
        std::scoped_lock lock{impl_->mutex};
        if (const auto it = impl_->images.find(k); it != impl_->images.end()) {
            impl_->lru.remove(k);
            impl_->lru.push_front(k);
            return it->second;
        }
    }

    std::optional<Image> decoded;

    // 1. Map Layers: "map/surface", "map/sky", "map/depths"
    if (path.starts_with("map/")) {
        const std::string_view layer = path.substr(4);
        char pfx = 'G';
        u8 bg_r = 24, bg_g = 30, bg_b = 26;
        if (layer == "sky") {
            pfx = 'S';
            bg_r = 16; bg_g = 28; bg_b = 38;
        } else if (layer == "depths") {
            pfx = 'U';
            bg_r = 8; bg_g = 10; bg_b = 18;
        }

        // Stitched map at 2160 x 1800 (180x180 per tile, 12x10 grid, 15.55 MB RGBA8 < 16MB MaxImageBytes)
        Image map{2160, 1800, std::vector<u8>(2160u * 1800u * 4, 0)};
        for (size_t p = 0; p < map.rgba.size(); p += 4) {
            map.rgba[p]     = bg_r;
            map.rgba[p + 1] = bg_g;
            map.rgba[p + 2] = bg_b;
            map.rgba[p + 3] = 255;
        }

        static const char* const kTileSuffixes[] = {
            ".bntx.zs", "_T.bntx.zs", "_TT.bntx.zs", "_TTT.bntx.zs", "_TTTT.bntx.zs",
            "_T_A_A.bntx.zs", "_T_B_A.bntx.zs", "_T_B_B.bntx.zs",
            "_T_A.bntx.zs", "_TT_A.bntx.zs", "_TTT_A.bntx.zs", "_TTTT_A.bntx.zs",
            "_T_B.bntx.zs", "_TT_B.bntx.zs", "_TTT_B.bntx.zs", "_TTTT_B.bntx.zs"
        };

        for (int col = 0; col < 12; ++col) {
            for (int row = 0; row < 10; ++row) {
                char stem[64];
                std::snprintf(stem, sizeof(stem), "UI/Map/MainField/%c_%02d-%02d_02", pfx, col, row);
                for (const char* suf : kTileSuffixes) {
                    const std::string full_tile = std::string(stem) + suf;
                    const auto raw = read(full_tile);
                    if (!raw) continue;
                    const auto bntx_bytes = impl_->DecompressZstd(*raw, read);
                    if (!bntx_bytes) continue;
                    auto tile_img = DecodeBntx(*bntx_bytes, "", impl_->astc);
                    if (!tile_img) continue;
                    // Rescale tile from 300x300 to 180x180
                    Image tile_scaled = RescaleBilinear(*tile_img, 180, 180);
                    AlphaComposite(map, tile_scaled, col * 180, row * 180);
                    break;
                }
            }
        }
        decoded = std::move(map);
    }
    // 2. Abilities: "ability/{ultrahand,fuse,ascend,recall,autobuild}"
    else if (path.starts_with("ability/")) {
        const std::string_view ab = path.substr(8);
        const char* txtg_name = nullptr;
        std::array<u8, 3> core{255, 255, 255}, glow{50, 200, 255};
        if (ab == "ultrahand") {
            txtg_name = "TexToGo/Icon_Ultrahand_01_Fia.txtg";
            core = {255, 235, 120}; glow = {255, 95, 25};
        } else if (ab == "fuse") {
            txtg_name = "TexToGo/Icon_Scrabuild_01_Fia.txtg";
            core = {210, 255, 245}; glow = {30, 225, 185};
        } else if (ab == "ascend") {
            txtg_name = "TexToGo/Icon_Tooreroof_01_Fia.txtg";
            core = {220, 255, 200}; glow = {65, 235, 115};
        } else if (ab == "recall") {
            txtg_name = "TexToGo/Icon_Modoreco_01_Fia.txtg";
            core = {255, 248, 175}; glow = {240, 195, 40};
        } else if (ab == "autobuild") {
            txtg_name = "TexToGo/Icon_Blueprint_01_Fia.txtg";
            core = {235, 210, 255}; glow = {175, 95, 255};
        } else if (ab == "camera") {
            txtg_name = "TexToGo/Icon_Camera_01_Fia.txtg";
            core = {220, 245, 255}; glow = {60, 200, 255};
        }

        if (txtg_name) {
            const auto data = read(txtg_name);
            if (data && data->size() >= 0x80) {
                const u16 w = U16(*data, 8);
                const u16 h = U16(*data, 10);
                const u8 mips = (*data)[14];
                const u64 zstd_pos = 0x50 + mips * 12;
                const u32 comp_sz = U32(*data, 0x70);
                if (Fits(*data, zstd_pos, comp_sz)) {
                    const auto raw_bc5 = impl_->DecompressZstd(std::span<const u8>(data->data() + zstd_pos, comp_sz), read);
                    if (raw_bc5) {
                        Texture t{};
                        t.w = w; t.h = h;
                        t.format = 0x1E01; // BC5
                        t.size = static_cast<u32>(raw_bc5->size());
                        t.arrays = 1;
                        t.layout = 2; // block_height = 2
                        t.tile = 0;
                        t.cmap = 0x05040302; // R, G, B, A
                        t.image = 0;
                        auto bc5_img = DecodeTexture(*raw_bc5, t, impl_->astc);
                        if (bc5_img) {
                            decoded = ColorizeBc5Ability(*bc5_img, core, glow);
                        }
                    }
                }
            }
        }
        if (!decoded || decoded->rgba.empty()) {
            decoded = CreateProceduralAbility(ab);
        }
    }
    // 3. UI Icons & Multi-layer Composites: "ui/..."
    else if (path.starts_with("ui/")) {
        const std::string_view name = path.substr(3);
        if (name == "totk_logo") {
            auto el = impl_->GetCommonTexture("Logo_Element_L^s", read);
            auto full_logo = impl_->GetCommonTexture("Logo_EN_L_Full_00^w", read);
            if (full_logo) {
                if (el) {
                    decoded = CompositeCenter(760, 340, {
                        {el.value_or(Image{}), 320, 320, std::array<u8, 3>{75, 215, 165}},
                        {*full_logo, 345, 320, std::nullopt},
                    });
                } else {
                    decoded = CompositeCenter(760, 340, {
                        {*full_logo, 345, 320, std::nullopt},
                    });
                }
            } else {
                auto text = impl_->GetCommonTexture("Logo_FR_L_00^s", read);
                if (!text) text = impl_->GetCommonTexture("Logo_EN_L_00^s", read);
                decoded = CompositeCenter(760, 340, {
                    {el.value_or(Image{}), 310, 310, std::array<u8, 3>{75, 215, 165}},
                    {text.value_or(Image{}), 720, 250, std::array<u8, 3>{245, 232, 195}},
                });
            }
        } else if (name == "marker_shrine") {
            auto base = impl_->GetCommonTexture("Nt_MapDungeonNew_02^w", read);
            auto frame = impl_->GetCommonTexture("MapIconDungeon_L_Frame^s", read);
            auto icon = impl_->GetCommonTexture("MapIconDungeon_L_Icon^s", read);
            decoded = CompositeCenter(64, 64, {
                {base.value_or(Image{}), 64, 64, std::nullopt},
                {frame.value_or(Image{}), 54, 54, std::array<u8, 3>{15, 185, 255}},
                {icon.value_or(Image{}), 46, 46, std::array<u8, 3>{135, 240, 255}},
            });
        } else if (name == "marker_lightroot") {
            auto base = impl_->GetCommonTexture("Nt_MapDungeonNew_02^w", read);
            auto frame = impl_->GetCommonTexture("MapIconArrivalPoint_L_FrameL^s", read);
            auto icon = impl_->GetCommonTexture("MapIconArrivalPoint_L_FrameIcon^s", read);
            decoded = CompositeCenter(64, 64, {
                {base.value_or(Image{}), 64, 64, std::nullopt},
                {frame.value_or(Image{}), 54, 54, std::array<u8, 3>{15, 185, 255}},
                {icon.value_or(Image{}), 46, 46, std::array<u8, 3>{175, 250, 255}},
            });
        } else if (name == "marker_tower") {
            auto base = impl_->GetCommonTexture("Nt_MapTowerNewF_01^w", read);
            auto frame = impl_->GetCommonTexture("MapIconTower_00^s", read);
            auto icon = impl_->GetCommonTexture("MapIconTower_01^s", read);
            decoded = CompositeCenter(64, 64, {
                {base.value_or(Image{}), 64, 64, std::nullopt},
                {frame.value_or(Image{}), 54, 54, std::array<u8, 3>{15, 185, 255}},
                {icon.value_or(Image{}), 48, 48, std::array<u8, 3>{135, 240, 255}},
            });
        } else if (name == "marker_tear") {
            auto mask = impl_->GetCommonTexture("MapIconDragonTears_00^s", read);
            if (mask) decoded = TintAlphaMask(*mask, 145, 245, 215);
        } else if (name == "marker_dungeon") {
            auto mask = impl_->GetCommonTexture("MapIconDungeonLarge_L_Rito^s", read);
            if (mask) decoded = TintAlphaMask(*mask, 120, 245, 195);
        } else if (name == "marker_city") {
            decoded = impl_->GetCommonTexture("MapIconBuildingVillage_58x58^w", read);
        } else if (name == "marker_stable") {
            decoded = impl_->GetCommonTexture("MapIconBuildingStableInn_58x58^w", read);
        } else if (name == "marker_cave") {
            decoded = impl_->GetCommonTexture("MapIconCaveL_72x72^w", read);
        } else if (name == "marker_korok") {
            decoded = impl_->GetCommonTexture("MapIconKorok^w", read);
            if (!decoded || decoded->rgba.empty()) {
                decoded = CreateProceduralKorok(false);
            }
        } else if (name == "marker_korok_found") {
            decoded = CreateProceduralKorok(true);
        } else if (name == "marker_boss") {
            auto mask = impl_->GetCommonTexture("MapIconSkull_72x72^w", read);
            if (!mask || mask->rgba.empty()) {
                mask = impl_->GetCommonTexture("Nt_EnemyMark_00^s", read);
            }
            if (mask && !mask->rgba.empty()) {
                decoded = TintAlphaMask(*mask, 245, 72, 68);
            }
        } else if (name == "marker_boss_done") {
            auto mask = impl_->GetCommonTexture("MapIconSkull_72x72^w", read);
            if (!mask || mask->rgba.empty()) {
                mask = impl_->GetCommonTexture("Nt_EnemyMark_01^s", read);
            }
            if (mask && !mask->rgba.empty()) {
                decoded = TintAlphaMask(*mask, 76, 198, 150);
            }
        } else if (name.starts_with("pouch_tab/")) {
            static const char* const kPouchTex[8] = {
                "IconWeapon_72x72^s",
                "IconBow_72x72^s",
                "IconShield_72x72^s",
                "IconEquipment_72x72^s",
                "IconMaterial_72x72^s",
                "IconCuisine_72x72^s",
                "PouchIconRTEnergy_58x58^s",
                "IconTreasure_72x72^s",
            };
            const int idx = std::atoi(std::string(name.substr(10)).c_str());
            if (idx >= 0 && idx < 8) {
                if (auto m = impl_->GetCommonTexture(kPouchTex[idx], read); m && !m->rgba.empty()) {
                    decoded = TintAlphaMask(*m, 248, 243, 224);
                }
            }
        } else if (name == "weather/0") {
            // Verified in Common BNTX: Nt_WeatherIcon_02=Sun, 01=Cloud, 00=Rain, 03=Storm, 04=Snow
            if (auto m = impl_->GetCommonTexture("Nt_WeatherIcon_02^s", read); m && !m->rgba.empty()) decoded = TintAlphaMask(*m, 255, 220, 100);
        } else if (name == "weather/1") {
            if (auto m = impl_->GetCommonTexture("Nt_WeatherIcon_01^s", read); m && !m->rgba.empty()) decoded = TintAlphaMask(*m, 200, 215, 225);
        } else if (name == "weather/2") {
            if (auto m = impl_->GetCommonTexture("Nt_WeatherIcon_00^s", read); m && !m->rgba.empty()) decoded = TintAlphaMask(*m, 115, 195, 255);
        } else if (name == "weather/3") {
            if (auto m = impl_->GetCommonTexture("Nt_WeatherIcon_03^s", read); m && !m->rgba.empty()) decoded = TintAlphaMask(*m, 245, 230, 95);
        } else if (name == "weather/4") {
            if (auto m = impl_->GetCommonTexture("Nt_WeatherIcon_04^s", read); m && !m->rgba.empty()) decoded = TintAlphaMask(*m, 220, 245, 255);
        } else if (name == "sage/wind") {
            decoded = impl_->GetCommonTexture("SageSoulIcon_Wind^s", read);
        } else if (name == "sage/fire") {
            decoded = impl_->GetCommonTexture("SageSoulIcon_Fire^s", read);
        } else if (name == "sage/water") {
            decoded = impl_->GetCommonTexture("SageSoulIcon_Water^s", read);
        } else if (name == "sage/thunder") {
            decoded = impl_->GetCommonTexture("SageSoulIcon_Thunder^s", read);
        } else if (name == "sage/soul") {
            decoded = impl_->GetCommonTexture("SageSoulIcon_Soul^s", read);
        } else if (name == "marker_player") {
            decoded = impl_->GetCommonTexture("Nt_MapPlayerIconNew_00^s", read);
            if (!decoded || decoded->rgba.empty()) {
                decoded = impl_->GetCommonTexture("Nt_MapIconPlayer_01^w", read);
            }
            if (!decoded || decoded->rgba.empty()) {
                constexpr int S = 76;
                Image pimg{};
                pimg.width = S;
                pimg.height = S;
                pimg.rgba.assign(S * S * 4, 0);
                for (int y = 0; y < S; ++y) {
                    for (int x = 0; x < S; ++x) {
                        const float fx = (x - S / 2.0f);
                        const float fy = (y - 8.0f);
                        bool in_tri = false;
                        if (fy >= 0.0f && fy <= 52.0f) {
                            const float half_w = (fy / 52.0f) * 26.0f;
                            const float notch_y = 40.0f + (std::abs(fx) / 26.0f) * 12.0f;
                            if (std::abs(fx) <= half_w && fy <= notch_y) {
                                in_tri = true;
                            }
                        }
                        bool in_border = false;
                        if (fy >= -3.0f && fy <= 55.0f) {
                            const float half_w = (std::max(0.0f, fy) / 52.0f) * 29.0f + 2.5f;
                            const float notch_y = 37.0f + (std::abs(fx) / 29.0f) * 12.0f;
                            if (std::abs(fx) <= half_w && fy <= notch_y + 3.5f) {
                                in_border = true;
                            }
                        }
                        const int idx = (y * S + x) * 4;
                        if (in_tri) {
                            const float dist = std::abs(fx) / 26.0f;
                            pimg.rgba[idx + 0] = static_cast<u8>(60 + dist * 30);
                            pimg.rgba[idx + 1] = static_cast<u8>(232 - dist * 20);
                            pimg.rgba[idx + 2] = static_cast<u8>(181 - dist * 20);
                            pimg.rgba[idx + 3] = 255;
                        } else if (in_border) {
                            pimg.rgba[idx + 0] = 11;
                            pimg.rgba[idx + 1] = 17;
                            pimg.rgba[idx + 2] = 20;
                            pimg.rgba[idx + 3] = 240;
                        }
                    }
                }
                decoded = std::move(pimg);
            }
        } else if (name == "marker_pin") {
            decoded = impl_->GetCommonTexture("Nt_MapPinNewFL_00^w", read);
        } else if (name == "icon_heart") {
            auto mask = impl_->GetCommonTexture("BonusIcon72_Heart_00^s", read);
            if (mask) {
                decoded = TintAlphaMask(*mask, 245, 50, 65);
            } else {
                auto frame = impl_->GetCommonTexture("HeartFrameL_00^w", read);
                auto fill = impl_->GetCommonTexture("HeartWL_00^s", read);
                decoded = CompositeCenter(52, 52, {
                    {frame.value_or(Image{}), 50, 50, std::nullopt},
                    {fill.value_or(Image{}), 42, 42, std::array<u8, 3>{245, 50, 65}},
                });
            }
            if (!decoded || decoded->rgba.empty()) decoded = CreateProceduralHeart(0);
        } else if (name == "icon_heart_gold") {
            auto mask = impl_->GetCommonTexture("BonusIcon72_Heart_00^s", read);
            if (mask) {
                decoded = TintAlphaMask(*mask, 255, 215, 45);
            } else {
                auto frame = impl_->GetCommonTexture("HeartFrameL_00^w", read);
                auto fill = impl_->GetCommonTexture("HeartWL_00^s", read);
                decoded = CompositeCenter(52, 52, {
                    {frame.value_or(Image{}), 50, 50, std::nullopt},
                    {fill.value_or(Image{}), 42, 42, std::array<u8, 3>{255, 215, 45}},
                });
            }
            if (!decoded || decoded->rgba.empty()) decoded = CreateProceduralHeart(1);
        } else if (name == "icon_heart_empty" || name == "icon_heart_q1" || name == "icon_heart_q2" || name == "icon_heart_q3") {
            auto mask = impl_->GetCommonTexture("BonusIcon72_Heart_00^s", read);
            Image empty_img;
            if (mask) {
                empty_img = TintAlphaMask(*mask, 45, 42, 40);
            } else {
                auto frame = impl_->GetCommonTexture("HeartFrameL_00^w", read);
                auto fill = impl_->GetCommonTexture("HeartWL_00^s", read);
                empty_img = CompositeCenter(52, 52, {
                    {frame.value_or(Image{}), 50, 50, std::nullopt},
                    {fill.value_or(Image{}), 42, 42, std::array<u8, 3>{40, 38, 35}},
                });
            }
            if (empty_img.rgba.empty()) empty_img = CreateProceduralHeart(2);
            if (name != "icon_heart_empty" && !empty_img.rgba.empty()) {
                Image full_img;
                if (mask) {
                    full_img = TintAlphaMask(*mask, 245, 50, 65);
                } else {
                    auto frame = impl_->GetCommonTexture("HeartFrameL_00^w", read);
                    auto fill = impl_->GetCommonTexture("HeartWL_00^s", read);
                    full_img = CompositeCenter(52, 52, {
                        {frame.value_or(Image{}), 50, 50, std::nullopt},
                        {fill.value_or(Image{}), 42, 42, std::array<u8, 3>{245, 50, 65}},
                    });
                }
                if (full_img.rgba.empty()) full_img = CreateProceduralHeart(0);
                if (full_img.width == empty_img.width && full_img.height == empty_img.height) {
                    const int q = (name == "icon_heart_q1") ? 1 : ((name == "icon_heart_q2") ? 2 : 3);
                    const int hw = static_cast<int>(empty_img.width) / 2;
                    const int hh = static_cast<int>(empty_img.height) / 2;
                    for (int y = 0; y < static_cast<int>(empty_img.height); ++y) {
                        for (int x = 0; x < static_cast<int>(empty_img.width); ++x) {
                            const bool active = (q == 1) ? (x < hw && y < hh)
                                              : ((q == 2) ? (x < hw) : (x < hw || y >= hh));
                            if (active) {
                                const size_t idx = static_cast<size_t>(y * static_cast<int>(empty_img.width) + x) * 4;
                                if (full_img.rgba[idx + 3] > 0) {
                                    empty_img.rgba[idx + 0] = full_img.rgba[idx + 0];
                                    empty_img.rgba[idx + 1] = full_img.rgba[idx + 1];
                                    empty_img.rgba[idx + 2] = full_img.rgba[idx + 2];
                                    empty_img.rgba[idx + 3] = full_img.rgba[idx + 3];
                                }
                            }
                        }
                    }
                }
            }
            decoded = std::move(empty_img);
        } else if (name == "icon_heart_gloom") {
            auto mask = impl_->GetCommonTexture("BonusIcon72_Heart_00^s", read);
            Image gloom_img;
            if (mask) {
                gloom_img = TintAlphaMask(*mask, 36, 12, 42);
            } else {
                auto frame = impl_->GetCommonTexture("HeartFrameL_00^w", read);
                auto fill = impl_->GetCommonTexture("HeartWL_00^s", read);
                gloom_img = CompositeCenter(52, 52, {
                    {frame.value_or(Image{}), 50, 50, std::array<u8, 3>{195, 45, 135}},
                    {fill.value_or(Image{}), 42, 42, std::array<u8, 3>{32, 10, 38}},
                });
            }
            if (gloom_img.rgba.empty()) gloom_img = CreateProceduralHeart(3);
            if (!gloom_img.rgba.empty()) {
                const int w = static_cast<int>(gloom_img.width);
                const int h = static_cast<int>(gloom_img.height);
                for (int y = h / 5; y < (h * 4) / 5; ++y) {
                    const int jag = ((y / 4) % 2 == 0) ? -2 : 2;
                    const int cx = (w / 2) + ((y - h / 2) / 3) + jag;
                    for (int dx = -1; dx <= 1; ++dx) {
                        const int x = cx + dx;
                        if (x >= 0 && x < w) {
                            const size_t idx = static_cast<size_t>(y * w + x) * 4;
                            if (gloom_img.rgba[idx + 3] > 60) {
                                gloom_img.rgba[idx + 0] = 215;
                                gloom_img.rgba[idx + 1] = 55;
                                gloom_img.rgba[idx + 2] = 145;
                                gloom_img.rgba[idx + 3] = 255;
                            }
                        }
                    }
                }
            }
            decoded = std::move(gloom_img);
        } else if (name == "icon_stamina") {
            decoded = impl_->GetCommonTexture("Nt_PauseIconGanbari_00^w", read);
            if (!decoded || decoded->rgba.empty()) {
                auto mask = impl_->GetCommonTexture("BonusIcon72_Ganbari_00^s", read);
                if (mask) decoded = TintAlphaMask(*mask, 65, 235, 115);
            }
            if (!decoded || decoded->rgba.empty()) decoded = CreateProceduralStamina();
        } else if (name == "icon_battery") {
            decoded = impl_->GetCommonTexture("LoadEnergy_00^w", read);
            if (!decoded || decoded->rgba.empty()) {
                auto mask = impl_->GetCommonTexture("BonusIcon72_DecreaseZonauEnergy_00^s", read);
                if (mask) decoded = TintAlphaMask(*mask, 30, 225, 185);
            }
            if (!decoded || decoded->rgba.empty()) decoded = CreateProceduralBattery();
        } else if (name == "icon_rupee") {
            decoded = impl_->GetCommonTexture("Nt_RupeeIconNew_00^w", read);
            if (!decoded || decoded->rgba.empty()) {
                auto mask = impl_->GetCommonTexture("BonusIcon72_Rupee_00^s", read);
                if (mask) decoded = TintAlphaMask(*mask, 50, 220, 120);
            }
            if (!decoded || decoded->rgba.empty()) decoded = CreateProceduralRupee();
        } else if (name == "icon_star_on") {
            decoded = CreateProceduralStar(true);
        } else if (name == "icon_star_off") {
            decoded = CreateProceduralStar(false);
        } else if (name == "pin_custom") {
            decoded = CreateProceduralPin(45, 230, 210);
        } else if (name == "pin_quest") {
            decoded = CreateProceduralPin(255, 206, 56);
        } else if (name.starts_with("stamina_wheel_")) {
            int lvl = 20;
            const std::string lvl_str(name.substr(14));
            for (char c : lvl_str) {
                if (c >= '0' && c <= '9') {
                    lvl = lvl * 10 + (c - '0');
                }
            }
            if (!lvl_str.empty()) {
                lvl = std::clamp(std::atoi(lvl_str.c_str()), 0, 20);
            }
            decoded = CreateProceduralStaminaWheel(lvl);
        } else if (name.starts_with("battery_cell_blue_")) {
            int segs = 3;
            const std::string seg_str(name.substr(18));
            if (!seg_str.empty()) {
                segs = std::clamp(std::atoi(seg_str.c_str()), 0, 3);
            }
            decoded = CreateProceduralBatteryCell(segs, true);
        } else if (name.starts_with("battery_cell_")) {
            int segs = 3;
            const std::string seg_str(name.substr(13));
            if (!seg_str.empty()) {
                segs = std::clamp(std::atoi(seg_str.c_str()), 0, 3);
            }
            decoded = CreateProceduralBatteryCell(segs, false);
        }
    }
    // 4. Inventory Item & Fused Weapon/Shield Icons: "icon/<ActorName>" or "fused_icon/<Base>+<Fuse>"
    else if (path.starts_with("icon/") || path.starts_with("fused_icon/")) {
        auto decode_actor_icon = [&](const std::string& actor, u32 target_sz) -> Image {
            const std::string icon_path = "UI/Tex/Icon/" + actor + ".bntx.zs";
            auto raw = read(icon_path);
            if (!raw) {
                raw = read("UI/Tex/SpecialParts/" + actor + ".bntx.zs");
            }
            if (!raw) {
                if (const char* alias = totk_data::FindIconAlias(actor.c_str())) {
                    raw = read(std::string("UI/Tex/Icon/") + alias + ".bntx.zs");
                    if (!raw) {
                        raw = read(std::string("UI/Tex/SpecialParts/") + alias + ".bntx.zs");
                    }
                }
            }

            std::string base_sp = actor;
            if (const auto bpos = base_sp.find("_Bundle_"); bpos != std::string::npos) {
                base_sp = base_sp.substr(0, bpos);
                if (!raw) raw = read("UI/Tex/Icon/" + base_sp + ".bntx.zs");
                if (!raw) raw = read("UI/Tex/SpecialParts/" + base_sp + ".bntx.zs");
            }
            if (!raw && base_sp.find("_Capsule_") != std::string::npos) {
                std::string sp_stem = base_sp.substr(0, base_sp.find("_Capsule_"));
                raw = read("UI/Tex/Icon/" + sp_stem + "_Capsule_A_01.bntx.zs");
                if (!raw) raw = read("UI/Tex/SpecialParts/" + sp_stem + "_A_01.bntx.zs");
                if (!raw) raw = read("UI/Tex/SpecialParts/" + sp_stem + ".bntx.zs");
            } else if (!raw && base_sp.starts_with("SpObj_")) {
                std::string sp_stem = base_sp;
                if (sp_stem.ends_with("_MiniGame")) {
                    sp_stem.resize(sp_stem.size() - 9);
                }
                if (sp_stem.size() > 5 &&
                    (sp_stem.substr(sp_stem.size() - 5, 2) == "_A" ||
                     sp_stem.substr(sp_stem.size() - 5, 2) == "_B")) {
                    sp_stem = sp_stem.substr(0, sp_stem.size() - 5);
                }
                raw = read("UI/Tex/Icon/" + sp_stem + "_Capsule_A_01.bntx.zs");
                if (!raw) raw = read("UI/Tex/SpecialParts/" + sp_stem + "_A_01.bntx.zs");
                if (!raw) raw = read("UI/Tex/Icon/" + sp_stem + ".bntx.zs");
            }

            if (!raw) {
                const char* mapped_icon = nullptr;
                if (actor == "Item_Enemy_223") mapped_icon = "Item_Enemy_123";
                else if (actor.starts_with("BombFruit")) mapped_icon = "BombFruit";
                else if (actor.starts_with("FireFruit")) mapped_icon = "FireFruit";
                else if (actor.starts_with("IceFruit")) mapped_icon = "IceFruit";
                else if (actor.starts_with("WaterFruit")) mapped_icon = "WaterFruit";
                else if (actor.starts_with("LightFruit")) mapped_icon = "LightFruit";
                else if (actor.starts_with("ConfusionFruit")) mapped_icon = "ConfusionFruit";
                else if (actor.starts_with("ElectricFruit") || actor.starts_with("ElectricalFruit")) mapped_icon = "ElectricalFruit";
                else if (actor.starts_with("Smokeeball") || actor.starts_with("SmokeFruit")) mapped_icon = "SmokeFruit";
                else if (actor.starts_with("BeeHome")) mapped_icon = "BeeHome";
                else if (actor.starts_with("Item_Mushroom_D")) mapped_icon = "Item_MushroomGet_D";
                else if (actor.starts_with("Item_Mushroom_K")) mapped_icon = "Item_MushroomGet_K";
                else if (actor == "BoarMeat") mapped_icon = "Item_Meat_01";
                else if (actor == "Item_Cook_C_17") mapped_icon = "Item_Cook_C_17_LifeMaxUp";
                else if (actor.starts_with("Item_Cook_C_17_")) {
                    if (actor.find("Guts") != std::string::npos) mapped_icon = "Item_Cook_C_17_StaminaRecover";
                    else if (actor.find("ExStamina") != std::string::npos || actor.find("Stamina_") != std::string::npos) mapped_icon = "Item_Cook_C_17_ExStaminaMaxUp";
                    else if (actor.find("MaxLife") != std::string::npos || actor.find("LifeMax") != std::string::npos) mapped_icon = "Item_Cook_C_17_LifeMaxUp";
                    else if (actor.find("Light") != std::string::npos) mapped_icon = "Item_Cook_C_17_LightEmission";
                    else if (actor.find("Slip") != std::string::npos) mapped_icon = "Item_Cook_C_17_NotSlippy";
                    else if (actor.find("Silent") != std::string::npos || actor.find("Quiet") != std::string::npos) mapped_icon = "Item_Cook_C_17_QuietnessUp";
                    else if (actor.find("Speed") != std::string::npos) mapped_icon = "Item_Cook_C_17_AllSpeed";
                    else if (actor.find("Attack") != std::string::npos) mapped_icon = "Item_Cook_C_17_AttackUp";
                    else if (actor.find("Defense") != std::string::npos) mapped_icon = "Item_Cook_C_17_DefenseUp";
                    else if (actor.find("Burn") != std::string::npos) mapped_icon = "Item_Cook_C_17_ResistBurn";
                    else if (actor.find("Cold") != std::string::npos) mapped_icon = "Item_Cook_C_17_ResistCold";
                    else if (actor.find("Hot") != std::string::npos) mapped_icon = "Item_Cook_C_17_ResistHot";
                    else if (actor.find("Electric") != std::string::npos) mapped_icon = "Item_Cook_C_17_ResistElectric";
                    else mapped_icon = "Item_Cook_C_17_LifeMaxUp";
                }
                if (mapped_icon) {
                    raw = read(std::string("UI/Tex/Icon/") + mapped_icon + ".bntx.zs");
                }
                if (!raw) {
                    if (const auto rpos = actor.find("_ReadyMade"); rpos != std::string::npos) {
                        raw = read("UI/Tex/Icon/" + actor.substr(0, rpos) + ".bntx.zs");
                    }
                }
            }
            if (!raw && actor.starts_with("Item_Plant_") && !actor.starts_with("Item_PlantGet_")) {
                std::string code = actor.substr(11);
                if (const auto up = code.find('_'); up != std::string::npos) {
                    code = code.substr(0, up);
                }
                if (!code.empty()) {
                    raw = read("UI/Tex/Icon/Item_PlantGet_" + code + ".bntx.zs");
                }
            }

            if (!raw) {
                std::string stripped = actor;
                static constexpr std::string_view kSuffixes[] = {
                    "_ForAttachment", "_TemporaryOwnedByNpc", "_OwnedByNpc", "_Static",
                    "_forDisplay", "_GoronDisplay", "_NoBurned", "_MercenarySoldier",
                    "_MiniGame", "_BP"
                };
                bool changed = true;
                while (changed) {
                    changed = false;
                    for (std::string_view sfx : kSuffixes) {
                        if (stripped.ends_with(sfx)) {
                            stripped.resize(stripped.size() - sfx.size());
                            changed = true;
                            break;
                        }
                    }
                }
                if (stripped != actor) {
                    raw = read("UI/Tex/Icon/" + stripped + ".bntx.zs");
                }
                if (!raw && !stripped.starts_with("Item_Enemy_") && !stripped.starts_with("SpObj_") &&
                    stripped.find('_') != std::string::npos) {
                    std::string base_actor = stripped.substr(0, stripped.rfind('_'));
                    raw = read("UI/Tex/Icon/" + base_actor + ".bntx.zs");
                }
            }

            if (raw) {
                const auto bntx_bytes = impl_->DecompressZstd(*raw, read);
                if (bntx_bytes) {
                    auto img = DecodeBntx(*bntx_bytes, "", impl_->astc);
                    if (img) {
                        return RescaleBilinear(*img, target_sz, target_sz);
                    }
                }
            }
            Image fallback = CreateProceduralAttachmentIcon(actor);
            if (target_sz != fallback.width) {
                return RescaleBilinear(fallback, target_sz, target_sz);
            }
            return fallback;
        };

        if (path.starts_with("fused_icon/")) {
            const std::string spec(path.substr(11));
            const size_t plus = spec.find('+');
            if (plus != std::string::npos) {
                const std::string base_actor = spec.substr(0, plus);
                const std::string fuse_actor = spec.substr(plus + 1);
                Image base_img = decode_actor_icon(base_actor, 128);
                Image fuse_img = decode_actor_icon(fuse_actor, 72);
                const u32 ox = base_actor.starts_with("Weapon_Shield_") ? ((128u - 72u) / 2u) : (128u - 72u - 4u);
                const u32 oy = base_actor.starts_with("Weapon_Shield_") ? ((128u - 72u) / 2u) : 4u;
                AlphaComposite(base_img, fuse_img, ox, oy);
                decoded = std::move(base_img);
            } else {
                decoded = decode_actor_icon(spec, 128);
            }
        } else {
            decoded = decode_actor_icon(std::string(path.substr(5)), 96);
        }
    }
    // 5. Game Font Atlas: "font/<spec>"
    else if (path.starts_with("font/")) {
        const auto font = BuildFontAtlas(read, path.substr(5));
        if (font && !font->atlas.rgba.empty()) {
            decoded = font->atlas;
        }
    }
    // 6. Status Bonus Icons from Common.blarc: "bonus/<EffectKey>"
    else if (path.starts_with("bonus/")) {
        const std::string_view key_sv = path.substr(6);
        const auto* meta = totk_bonus::FindBonusByKey(key_sv);
        const std::string stem = meta ? std::string(meta->icon_stem) : std::string(key_sv);
        const std::array<u8, 3> tint = meta ? std::array<u8, 3>{meta->r, meta->g, meta->b}
                                            : std::array<u8, 3>{255, 255, 255};
        auto sh = impl_->GetCommonTexture("BonusIcon72Sh_" + stem + "_00^s", read);
        if (!sh && (stem == "MiasmaGuard" || stem == "DecreaseZonauEnergy")) {
            sh = impl_->GetCommonTexture("BonusIcon72Sh_Pouch_" + stem + "_00^s", read);
        }
        auto fg_w = impl_->GetCommonTexture("BonusIcon72_" + stem + "_00^w", read);
        if (fg_w) {
            uint64_t luma_sum = 0, luma_cnt = 0;
            for (size_t pi = 0; pi + 3 < fg_w->rgba.size(); pi += 4) {
                if (fg_w->rgba[pi + 3] > 32) {
                    luma_sum += fg_w->rgba[pi] + fg_w->rgba[pi + 1] + fg_w->rgba[pi + 2];
                    luma_cnt += 3;
                }
            }
            const bool is_dark_mask = (luma_cnt > 0 && (luma_sum / luma_cnt) < 80);
            const std::optional<std::array<u8, 3>> use_tint = is_dark_mask ? std::optional<std::array<u8, 3>>(tint) : std::nullopt;
            if (sh) {
                decoded = CompositeCenter(72, 72, {
                    {*sh, 72, 72, std::array<u8, 3>{8, 12, 16}},
                    {*fg_w, 66, 66, use_tint},
                });
            } else if (is_dark_mask) {
                decoded = TintAlphaMask(*fg_w, tint[0], tint[1], tint[2]);
            } else {
                decoded = std::move(*fg_w);
            }
        } else {
            auto fg_s = impl_->GetCommonTexture("BonusIcon72_" + stem + "_00^s", read);
            if (fg_s) {
                if (sh) {
                    decoded = CompositeCenter(72, 72, {
                        {*sh, 72, 72, std::array<u8, 3>{8, 12, 16}},
                        {*fg_s, 66, 66, tint},
                    });
                } else {
                decoded = TintAlphaMask(* fg_s, tint[0], tint[1], tint[2]);
                }
            }
        }
    }
    // 7. In-game Compendium Boss Icons from UI/Tex/PictureBook: "boss/<0..6>" and "boss_done/<0..6>"
    else if (path.starts_with("boss/") || path.starts_with("boss_done/")) {
        const bool is_done = path.starts_with("boss_done/");
        const std::string_view idx_sv = path.substr(is_done ? 10 : 5);
        int bkind = 0;
        if (!idx_sv.empty() && idx_sv[0] >= '0' && idx_sv[0] <= '6') {
            bkind = idx_sv[0] - '0';
        }
        static constexpr std::array<const char*, 7> kBossPicPaths = {{
            "UI/Tex/PictureBook/Enemy_Golem_Junior_Icon.bntx.zs",             // 0: Lithorok (Talus)
            "UI/Tex/PictureBook/Enemy_Giant_Senior_Icon.bntx.zs",             // 1: Hinox / Stalnox
            "UI/Tex/PictureBook/Enemy_Sandworm_Icon.bntx.zs",                 // 2: Moldarquor (Molduga)
            "UI/Tex/PictureBook/Enemy_Mogurudo_Senior_Icon.bntx.zs",          // 3: Gigatracien (Frox)
            "UI/Tex/PictureBook/Enemy_Zonau_BlockMaster_Senior_Icon.bntx.zs", // 4: Golem max (Flux Construct)
            "UI/Tex/PictureBook/Enemy_Drake_Mix_Icon.bntx.zs",                // 5: Griotor (Gleeok)
            "UI/Tex/PictureBook/Enemy_PhantomGanon_Icon.bntx.zs",             // 6: Fantôme de Ganon
        }};
        if (auto raw = read(kBossPicPaths[static_cast<size_t>(bkind)])) {
            if (auto bntx_bytes = impl_->DecompressZstd(*raw, read)) {
                if (auto img = DecodeBntx(*bntx_bytes, "", impl_->astc)) {
                    Image scaled = RescaleBilinear(*img, 72, 72);
                    // Frame with a subtle circular badge border (Red/Gold if alive, Emerald Green if defeated)
                    const float cx = 35.5f, cy = 35.5f;
                    for (u32 y = 0; y < 72; ++y) {
                        for (u32 x = 0; x < 72; ++x) {
                            const float dx = static_cast<float>(x) - cx;
                            const float dy = static_cast<float>(y) - cy;
                            const float r = std::sqrt(dx * dx + dy * dy);
                            u8* px = &scaled.rgba[(y * 72 + x) * 4];
                            if (r > 35.0f) {
                                px[0] = px[1] = px[2] = px[3] = 0;
                            } else if (r >= 31.0f) {
                                px[0] = is_done ? 60 : 255;
                                px[1] = is_done ? 232 : 95;
                                px[2] = is_done ? 181 : 78;
                                px[3] = 245;
                            } else if (px[3] < 180) {
                                // Dark backdrop behind transparent compendium silhouette
                                const u8 a = px[3];
                                const u8 bg_r = is_done ? 14 : 28;
                                const u8 bg_g = is_done ? 36 : 16;
                                const u8 bg_b = is_done ? 30 : 18;
                                px[0] = static_cast<u8>((px[0] * a + bg_r * (255 - a)) / 255);
                                px[1] = static_cast<u8>((px[1] * a + bg_g * (255 - a)) / 255);
                                px[2] = static_cast<u8>((px[2] * a + bg_b * (255 - a)) / 255);
                                px[3] = 235;
                            }
                        }
                    }
                    decoded = std::move(scaled);
                }
            }
        }
    }
    // 8. Hyrule Compendium Thumbnails: "pb/<Actor>" -> UI/Tex/PictureBook/<Actor>_Icon.bntx.zs
    else if (path.starts_with("pb/")) {
        const std::string actor(path.substr(3));
        if (!actor.empty()) {
            const std::string pb_path = "UI/Tex/PictureBook/" + actor + "_Icon.bntx.zs";
            if (auto raw = read(pb_path)) {
                if (auto bntx_bytes = impl_->DecompressZstd(*raw, read)) {
                    if (auto img = DecodeBntx(*bntx_bytes, "", impl_->astc)) {
                        decoded = RescaleBilinear(*img, 76, 76);
                    }
                }
            }
        }
    }

    if (!decoded || decoded->rgba.empty()) {
        return nullptr;
    }

    auto shared = std::make_shared<const Image>(std::move(*decoded));
    {
        std::scoped_lock lock{impl_->mutex};
        impl_->images.emplace(k, shared);
        impl_->lru.push_front(k);
        impl_->used += shared->rgba.size();
        while (impl_->used > impl_->budget && impl_->lru.size() > 1) {
            const auto old = impl_->lru.back();
            impl_->lru.pop_back();
            if (const auto it = impl_->images.find(old); it != impl_->images.end()) {
                impl_->used -= it->second->rgba.size();
                impl_->images.erase(it);
            }
        }
    }
    return shared;
}

namespace {

std::shared_ptr<const FontAtlas> BuildFontAtlasImpl(const RomfsReader& read, const FontSpec& spec) {
    const auto archive_z = read("Font/Font.Nin_NX_NVN.bfarc.zs");
    if (!archive_z) return nullptr;
    const auto archive = DecompressTotkZstd(*archive_z, read);
    if (!archive) return nullptr;
    auto member = SarcMember(*archive, "scft/" + spec.member + ".bfotf");
    if (!member) {
        member = SarcMember(*archive, "scft/ninP_RodinNTLG-B_DH_003_subset.bfotf");
    }
    if (!member) return nullptr;
    const auto otf = DecodeBfotf(*member);
    if (!otf || otf->size() < 12) return nullptr;

    stbtt_fontinfo info{};
    const int offset = stbtt_GetFontOffsetForIndex(otf->data(), 0);
    if (offset < 0 || !stbtt_InitFont(&info, otf->data(), offset))
        return nullptr;

    float cap_units = 0.0f;
    for (const int probe : {'H', 'E', 'I'}) {
        int x0, y0, x1, y1;
        const int gi = stbtt_FindGlyphIndex(&info, probe);
        if (gi != 0 && stbtt_GetGlyphBox(&info, gi, &x0, &y0, &x1, &y1) && y1 > 0) {
            cap_units = static_cast<float>(y1);
            break;
        }
    }
    if (cap_units <= 0.0f) {
        int ascent, descent, gap;
        stbtt_GetFontVMetrics(&info, &ascent, &descent, &gap);
        cap_units = static_cast<float>(ascent) * 0.7f;
    }
    if (cap_units <= 0.0f) return nullptr;
    const float scale = static_cast<float>(spec.cap) / cap_units;

    std::vector<GlyphRaster> rasters;
    std::map<std::uint32_t, std::size_t> by_cp;
    for (std::uint32_t cp = FirstCodepoint; cp <= LastCodepoint; ++cp) {
        if (!Rendered(cp)) continue;
        const int gi = stbtt_FindGlyphIndex(&info, static_cast<int>(cp));
        if (gi == 0) continue;
        GlyphRaster r;
        r.cp = cp;
        int adv, lsb, x1, y1;
        stbtt_GetGlyphHMetrics(&info, gi, &adv, &lsb);
        r.advance = static_cast<int>(std::lround(static_cast<float>(adv) * scale));
        stbtt_GetGlyphBitmapBox(&info, gi, scale, scale, &r.x0, &r.y0, &x1, &y1);
        r.w = std::max(0, x1 - r.x0);
        r.h = std::max(0, y1 - r.y0);
        if (r.w > 0 && r.h > 0) {
            if (r.w > 1024 || r.h > 1024) return nullptr;
            r.coverage.assign(static_cast<std::size_t>(r.w) * r.h, 0);
            stbtt_MakeGlyphBitmap(&info, r.coverage.data(), r.w, r.h, r.w, scale, scale, gi);
            if (std::all_of(r.coverage.begin(), r.coverage.end(), [](auto v) { return v == 0; })) {
                r.w = r.h = 0;
                r.coverage.clear();
            }
        } else {
            r.w = r.h = 0;
        }
        by_cp.emplace(cp, rasters.size());
        rasters.push_back(std::move(r));
    }
    if (by_cp.find('A') == by_cp.end() && by_cp.find('0') == by_cp.end())
        return nullptr;

    std::uint32_t width = 0, height = 0;
    for (std::uint32_t w = 128; w <= MaxAtlas; w *= 2) {
        std::uint32_t x = 0, y = 0, shelf = 0;
        bool fits = true;
        for (auto& r : rasters) {
            if (r.w == 0) continue;
            const std::uint32_t cw = static_cast<std::uint32_t>(r.w) + 2 * Pad;
            const std::uint32_t ch = static_cast<std::uint32_t>(r.h) + 2 * Pad;
            if (cw > w) {
                fits = false;
                break;
            }
            if (x + cw > w) {
                x = 0;
                y += shelf;
                shelf = 0;
            }
            r.ax = x + Pad;
            r.ay = y + Pad;
            x += cw;
            shelf = std::max(shelf, ch);
        }
        const std::uint32_t h = y + shelf;
        if (fits && h <= w) {
            width = w;
            height = std::max<std::uint32_t>(h, 1);
            break;
        }
    }
    if (width == 0) return nullptr;

    auto out = std::make_shared<FontAtlas>();
    out->atlas.width = width;
    out->atlas.height = height;
    out->atlas.rgba.assign(std::size_t{width} * height * 4, 0);
    for (std::size_t i = 0; i < out->atlas.rgba.size(); i += 4) {
        out->atlas.rgba[i] = out->atlas.rgba[i + 1] = out->atlas.rgba[i + 2] = 0xFF;
    }
    for (const auto& r : rasters) {
        for (int y = 0; y < r.h; ++y) {
            for (int x = 0; x < r.w; ++x) {
                out->atlas.rgba[((std::size_t{r.ay} + y) * width + r.ax + x) * 4 + 3] =
                    r.coverage[static_cast<std::size_t>(y) * r.w + x];
            }
        }
    }

    const auto glyph_of = [](const GlyphRaster& r) {
        EdenDsmodFontGlyph g{};
        if (r.w > 0) {
            g.x = static_cast<std::uint16_t>(r.ax);
            g.y = static_cast<std::uint16_t>(r.ay);
            g.w = static_cast<std::uint16_t>(r.w);
            g.h = static_cast<std::uint16_t>(r.h);
            g.bearing_x = static_cast<std::int16_t>(r.x0);
            g.bearing_y = static_cast<std::int16_t>(-r.y0);
        }
        g.advance = static_cast<std::uint16_t>(std::max(0, r.advance));
        return g;
    };

    EdenDsmodFontGlyph blank{};
    if (const auto it = by_cp.find(' '); it != by_cp.end()) {
        blank.advance = glyph_of(rasters[it->second]).advance;
    } else {
        blank.advance = static_cast<std::uint16_t>((spec.cap + 1) / 2);
    }

    // eden-duo scales glyphs by (text_scale * 5) / line_height, expecting line_height ~= cap height.
    // Using 0.93 * cap gives line_height = 15 for cap=16 (exact 1:1 blit at text_scale=3).
    out->line_height = std::max<std::uint32_t>(
        1u, static_cast<std::uint32_t>(std::lround(static_cast<float>(spec.cap) * 0.93f)));
    out->first_codepoint = FirstCodepoint;
    out->glyphs.resize(LastCodepoint - FirstCodepoint + 1, blank);
    for (std::uint32_t cp = FirstCodepoint; cp <= LastCodepoint; ++cp) {
        auto& slot = out->glyphs[cp - FirstCodepoint];
        if (const auto it = by_cp.find(cp); it != by_cp.end()) {
            slot = glyph_of(rasters[it->second]);
        } else if (const std::uint32_t alt = Fallback(cp); alt != 0) {
            if (const auto a = by_cp.find(alt); a != by_cp.end()) {
                slot = glyph_of(rasters[a->second]);
            }
        }
    }
    return out;
}

} // namespace

std::shared_ptr<const FontAtlas> BuildFontAtlas(const RomfsReader& read, std::string_view spec_text) {
    const auto spec = ParseSpec(spec_text);
    if (!spec || !read) return nullptr;
    static std::mutex font_mutex;
    static std::map<std::string, std::shared_ptr<const FontAtlas>> font_cache;
    const std::string key = spec->Canonical();
    std::lock_guard lock{font_mutex};
    if (const auto it = font_cache.find(key); it != font_cache.end())
        return it->second;
    std::shared_ptr<const FontAtlas> built;
    try {
        built = BuildFontAtlasImpl(read, *spec);
    } catch (...) {
        built = nullptr;
    }
    if (built) {
        font_cache.emplace(key, built);
    }
    return built;
}

std::optional<std::string> ParseFontSpec(std::span<const std::uint8_t> bytes) {
    if (bytes.size() > 4096) return std::nullopt;
    std::string_view text{reinterpret_cast<const char*>(bytes.data()), bytes.size()};
    if (text.starts_with("\xEF\xBB\xBF"))
        text.remove_prefix(3);
    while (!text.empty()) {
        const auto nl = text.find('\n');
        std::string_view line = text.substr(0, nl);
        text = nl == std::string_view::npos ? std::string_view{} : text.substr(nl + 1);
        if (const auto hash = line.find('#'); hash != std::string_view::npos)
            line = line.substr(0, hash);
        line = Trim(line);
        if (line.empty()) continue;
        const auto spec = ParseSpec(line);
        if (!spec) return std::nullopt;
        return spec->Canonical();
    }
    return std::nullopt;
}

bool WalkSarcArchive(const RomfsReader& read, const std::string& path,
                     const std::function<void(std::string_view, std::span<const std::uint8_t>)>& visitor) {
    if (!read || !visitor) return false;
    const auto raw = read(path);
    if (!raw) return false;
    const auto sarc = DecompressTotkZstd(*raw, read);
    if (!sarc) return false;
    if (sarc->size() < 0x20 || !Magic(*sarc, "SARC")) return false;
    SarcWalk(*sarc, [&](std::string_view n, std::span<const std::uint8_t> b) {
        visitor(n, b);
        return false;
    });
    return true;
}

} // namespace totk_assets
