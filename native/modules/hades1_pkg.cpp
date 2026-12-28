// SPDX-FileCopyrightText: Copyright 2026 Sickops
// SPDX-License-Identifier: GPL-3.0-or-later

#include "hades1_pkg.h"

#include "bc_decoder.h"
#include "lz4.h"

#include <algorithm>
#include <array>
#include <cctype>
#include <cstdio>
#include <cstring>
#include <span>

namespace Hades1 {
namespace {

constexpr std::uint32_t kPkgChunkSize = 0x2000000u; // 32 MiB

std::string NormalizeKey(std::string_view s) {
    std::string out;
    out.reserve(s.size());
    for (char c : s) {
        if (c == '/')
            c = '\\';
        out.push_back(static_cast<char>(std::tolower(static_cast<unsigned char>(c))));
    }
    return out;
}

std::string BaseAtlasName(std::string_view full) {
    const auto pos = full.find_last_of("\\/");
    std::string_view tail = (pos == std::string_view::npos) ? full : full.substr(pos + 1);
    return std::string(tail);
}

std::uint16_t U16(std::span<const std::uint8_t> b, std::size_t off) {
    return static_cast<std::uint16_t>(b[off] | (b[off + 1] << 8));
}

std::uint32_t U32(std::span<const std::uint8_t> b, std::size_t off) {
    return static_cast<std::uint32_t>(b[off] | (b[off + 1] << 8) | (b[off + 2] << 16) |
                                      (b[off + 3] << 24));
}

std::uint32_t U32BE(std::span<const std::uint8_t> b, std::size_t off) {
    return static_cast<std::uint32_t>((b[off] << 24) | (b[off + 1] << 16) | (b[off + 2] << 8) |
                                      b[off + 3]);
}

std::uint64_t U64(std::span<const std::uint8_t> b, std::size_t off) {
    return static_cast<std::uint64_t>(U32(b, off)) |
           (static_cast<std::uint64_t>(U32(b, off + 4)) << 32);
}

bool Fits(std::span<const std::uint8_t> b, std::size_t off, std::size_t len) {
    return off <= b.size() && len <= b.size() - off;
}

/// Streaming reader over a RomFS .pkg or .pkg_manifest file (handles LZ4 chunked v7).
class RomfsPkgReader {
public:
    RomfsPkgReader(const EdenDsmodHostApi& host, const char* path)
        : host_(host), path_(path) {}

    bool Init() {
        std::uint8_t hdr[4]{};
        if (!ReadRaw(hdr, 4))
            return false;
        if (hdr[3] != 7)
            return false;
        lz4_ = (hdr[0] == 0x20);
        uncompressed_ = (hdr[0] == 0x00);
        if (!lz4_ && !uncompressed_)
            return false;
        return LoadNextChunk();
    }

    bool ReadBytes(void* out, std::size_t n) {
        auto* dst = static_cast<std::uint8_t*>(out);
        while (n > 0) {
            if (buf_pos_ >= buf_.size()) {
                if (!LoadNextChunk())
                    return false;
            }
            const std::size_t avail = buf_.size() - buf_pos_;
            const std::size_t take = std::min(n, avail);
            std::memcpy(dst, buf_.data() + buf_pos_, take);
            dst += take;
            buf_pos_ += take;
            n -= take;
        }
        return true;
    }

    bool SkipBytes(std::size_t n) {
        while (n > 0) {
            if (buf_pos_ >= buf_.size()) {
                if (!LoadNextChunk())
                    return false;
            }
            const std::size_t avail = buf_.size() - buf_pos_;
            const std::size_t take = std::min(n, avail);
            buf_pos_ += take;
            n -= take;
        }
        return true;
    }

    bool ReadU8(std::uint8_t& v) { return ReadBytes(&v, 1); }

    bool ReadU32(std::uint32_t& v) {
        std::uint8_t b[4];
        if (!ReadBytes(b, 4))
            return false;
        v = U32(b, 0);
        return true;
    }

    bool ReadU32BE(std::uint32_t& v) {
        std::uint8_t b[4];
        if (!ReadBytes(b, 4))
            return false;
        v = U32BE(b, 0);
        return true;
    }

    bool Read7BitInt(std::uint32_t& out) {
        out = 0;
        for (int shift = 0; shift < 35; shift += 7) {
            std::uint8_t b = 0;
            if (!ReadU8(b))
                return false;
            out |= static_cast<std::uint32_t>(b & 0x7Fu) << shift;
            if ((b & 0x80u) == 0)
                return true;
        }
        return false;
    }

    bool ReadString(std::string& out) {
        std::uint32_t len = 0;
        if (!Read7BitInt(len) || len > 4096)
            return false;
        out.resize(len);
        return len == 0 || ReadBytes(out.data(), len);
    }

    bool EndOfChunk() { return LoadNextChunk(); }

private:
    bool ReadRaw(void* dst, std::size_t n) {
        if (!host_.read_romfs || !path_)
            return false;
        auto* p = static_cast<std::uint8_t*>(dst);
        std::size_t total = 0;
        while (total < n) {
            const std::size_t got =
                host_.read_romfs(host_.userdata, path_, raw_off_, p + total, n - total);
            if (got == 0)
                return false;
            raw_off_ += got;
            total += got;
        }
        return true;
    }

    bool LoadNextChunk() {
        const std::uint32_t target_sz = (raw_off_ <= 4) ? (kPkgChunkSize - 4) : kPkgChunkSize;
        buf_pos_ = 0;
        if (uncompressed_) {
            buf_.resize(target_sz);
            std::size_t total = 0;
            while (total < target_sz) {
                const std::size_t got = host_.read_romfs(host_.userdata, path_, raw_off_,
                                                         buf_.data() + total, target_sz - total);
                if (got == 0)
                    break;
                raw_off_ += got;
                total += got;
            }
            buf_.resize(total);
            return total > 0;
        }
        std::uint8_t is_comp = 0;
        if (!ReadRaw(&is_comp, 1))
            return false;
        if (is_comp == 0) {
            buf_.resize(target_sz);
            return ReadRaw(buf_.data(), target_sz);
        }
        std::uint8_t sz_buf[4]{};
        if (!ReadRaw(sz_buf, 4))
            return false;
        const std::uint32_t comp_sz = U32BE(sz_buf, 0);
        if (comp_sz == 0 || comp_sz > 64 * 1024 * 1024)
            return false;
        std::vector<char> comp(comp_sz);
        if (!ReadRaw(comp.data(), comp_sz))
            return false;
        buf_.assign(target_sz, 0);
        const int dec = LZ4_decompress_safe(comp.data(), reinterpret_cast<char*>(buf_.data()),
                                            static_cast<int>(comp_sz), static_cast<int>(target_sz));
        if (dec < 0)
            return false;
        return true;
    }

    const EdenDsmodHostApi& host_;
    const char* path_;
    std::uint64_t raw_off_ = 0;
    bool lz4_ = false;
    bool uncompressed_ = false;
    std::vector<std::uint8_t> buf_;
    std::size_t buf_pos_ = 0;
};

// Tegra X1 2D block-linear deswizzle (from wonder_assets.cpp / mk8d_assets.cpp)
std::uint32_t Pdep(std::uint32_t value, std::uint32_t mask) {
    std::uint32_t out = 0, bit = 1;
    for (int i = 0; i < 32; ++i) {
        if ((mask >> i) & 1u) {
            if (value & bit)
                out |= 1u << i;
            bit <<= 1;
        }
    }
    return out;
}

std::optional<std::vector<std::uint8_t>> Unswizzle2d(std::span<const std::uint8_t> src,
                                                     std::uint32_t bpp, std::uint32_t width,
                                                     std::uint32_t height, std::uint32_t block_h) {
    if (!bpp || !width || !height || block_h > 4)
        return std::nullopt;
    const std::uint32_t gob_h = 8u << block_h;
    const std::uint32_t bw = (width * bpp + 63u) / 64u;
    const std::uint32_t bh = (height + gob_h - 1u) / gob_h;
    const std::size_t need = static_cast<std::size_t>(bw) * bh * (512u << block_h);
    if (src.size() < need)
        return std::nullopt;
    std::vector<std::uint8_t> out(static_cast<std::size_t>(width) * height * bpp);
    const std::uint32_t gob_bytes = 512u << block_h;
    const std::uint32_t gob_y_mask = 0x0D0u | (((gob_h - 1u) & ~0x7u) << 6);
    for (std::uint32_t y = 0; y < height; ++y) {
        const std::uint32_t sy = Pdep(y, 0x0D0u) | ((y & ~0x7u & (gob_h - 1u)) << 6);
        const std::uint32_t g_y = y / gob_h;
        for (std::uint32_t x = 0; x < width; ++x) {
            const std::uint32_t bx = x * bpp;
            const std::uint32_t g_x = bx / 64u;
            const std::uint32_t in_gob = Pdep(bx & 63u, 0x12Fu) | (sy & gob_y_mask);
            const std::size_t s_off =
                (static_cast<std::size_t>(g_y) * bw + g_x) * gob_bytes + in_gob;
            const std::size_t d_off = (static_cast<std::size_t>(y) * width + x) * bpp;
            if (s_off + bpp <= src.size())
                std::memcpy(out.data() + d_off, src.data() + s_off, bpp);
        }
    }
    return out;
}

std::optional<LinearAtlas> ParseBntxLinear(std::span<const std::uint8_t> bntx) {
    if (bntx.size() < 0x30 || std::memcmp(bntx.data(), "BNTX", 4) != 0)
        return std::nullopt;
    const std::uint32_t count = U32(bntx, 0x24);
    const std::uint64_t arr = U64(bntx, 0x28);
    if (!count || !Fits(bntx, arr, 8))
        return std::nullopt;
    const std::uint64_t o = U64(bntx, arr);
    if (!Fits(bntx, o, 0xa0) || std::memcmp(bntx.data() + o, "BRTI", 4) != 0)
        return std::nullopt;

    const std::uint16_t tile = U16(bntx, o + 0x12);
    const std::uint32_t fmt = U32(bntx, o + 0x1c);
    const std::uint32_t w = U32(bntx, o + 0x24);
    const std::uint32_t h = U32(bntx, o + 0x28);
    const std::uint32_t layout = U32(bntx, o + 0x34);
    const std::uint32_t size = U32(bntx, o + 0x50);
    const std::uint64_t mip = U64(bntx, o + 0x70);
    if (!w || !h || w > 8192 || h > 8192 || !Fits(bntx, mip, 8))
        return std::nullopt;
    const std::uint64_t img_off = U64(bntx, mip);
    if (!Fits(bntx, img_off, size))
        return std::nullopt;

    LinearAtlas out;
    out.width = w;
    out.height = h;
    const std::uint32_t fc = fmt >> 8;
    if (fc == 0x2D) { // ASTC 4x4
        out.bw = 4; out.bh = 4; out.bpb = 16; out.fmt = LinearAtlas::Format::Astc;
    } else if (fc == 0x20) { // BC7
        out.bw = 4; out.bh = 4; out.bpb = 16; out.fmt = LinearAtlas::Format::Bc7;
    } else if (fc == 0x1C) { // BC3
        out.bw = 4; out.bh = 4; out.bpb = 16; out.fmt = LinearAtlas::Format::Bc3;
    } else if (fc == 0x0B) { // R8G8B8A8
        out.bw = 1; out.bh = 1; out.bpb = 4; out.fmt = LinearAtlas::Format::Rgba;
    } else {
        return std::nullopt;
    }

    out.bx = (w + out.bw - 1) / out.bw;
    out.by = (h + out.bh - 1) / out.bh;
    auto src = bntx.subspan(img_off, size);
    if (tile == 0) {
        auto u = Unswizzle2d(src, out.bpb, out.bx, out.by, layout & 7u);
        if (!u)
            return std::nullopt;
        out.linear = std::move(*u);
    } else if (tile == 1) {
        const std::size_t row = static_cast<std::size_t>(out.bx) * out.bpb;
        if (row * out.by > src.size())
            return std::nullopt;
        out.linear.assign(src.begin(), src.begin() + row * out.by);
    } else {
        return std::nullopt;
    }
    return out;
}

// Hades 1 (Switch) atlas entry: "XNBw", version u8, flags u8, file size u32, then Supergiant's
// texture record: format u32 (0x1C = BC7), width u32, height u32, mip count u32, data size u32,
// then the top mip.
std::optional<LinearAtlas> ParseXnbLinear(std::span<const std::uint8_t> xnb) {
    if (xnb.size() < 30)
        return std::nullopt;
    const std::uint32_t fmt = U32(xnb, 10);
    const std::uint32_t w = U32(xnb, 14);
    const std::uint32_t h = U32(xnb, 18);
    const std::uint32_t size = U32(xnb, 26);
    if (!w || !h || w > 8192 || h > 8192 || !Fits(xnb, 30, size))
        return std::nullopt;
    LinearAtlas out;
    out.width = w;
    out.height = h;
    if (fmt == 0x1C) {
        out.bw = 4; out.bh = 4; out.bpb = 16; out.fmt = LinearAtlas::Format::Bc7;
    } else if (fmt == 0x00) {
        out.bw = 1; out.bh = 1; out.bpb = 4; out.fmt = LinearAtlas::Format::Rgba;
    } else {
        return std::nullopt;
    }
    out.bx = (w + out.bw - 1) / out.bw;
    out.by = (h + out.bh - 1) / out.bh;
    const std::size_t need = static_cast<std::size_t>(out.bx) * out.by * out.bpb;
    if (need > size)
        return std::nullopt;
    out.linear.assign(xnb.begin() + 30, xnb.begin() + 30 + need);
    if (out.fmt == LinearAtlas::Format::Rgba) // stored as BGRA
        for (std::size_t i = 0; i + 3 < out.linear.size(); i += 4)
            std::swap(out.linear[i], out.linear[i + 2]);
    return out;
}

std::optional<RgbaImage> DecodeSubRect(const LinearAtlas& la, const SubAtlasRect& sr,
                                       EdenDsmodAstcDecoder astc_fn, void* astc_userdata) {
    if (sr.w == 0 || sr.h == 0 ||
        static_cast<std::uint64_t>(sr.x) + sr.w > la.width ||
        static_cast<std::uint64_t>(sr.y) + sr.h > la.height)
        return std::nullopt;
    const std::uint32_t bx0 = sr.x / la.bw;
    const std::uint32_t by0 = sr.y / la.bh;
    const std::uint32_t bx1 = (sr.x + sr.w + la.bw - 1) / la.bw;
    const std::uint32_t by1 = (sr.y + sr.h + la.bh - 1) / la.bh;
    const std::uint32_t sub_bx = bx1 - bx0;
    const std::uint32_t sub_by = by1 - by0;
    const std::uint32_t tw = sub_bx * la.bw;
    const std::uint32_t th = sub_by * la.bh;
    if (tw > 4096 || th > 4096)
        return std::nullopt;

    std::vector<std::uint8_t> sub_blocks(static_cast<std::size_t>(sub_bx) * sub_by * la.bpb);
    const std::size_t dst_stride = static_cast<std::size_t>(sub_bx) * la.bpb;
    for (std::uint32_t r = 0; r < sub_by; ++r) {
        const std::size_t s_off = (static_cast<std::size_t>(by0 + r) * la.bx + bx0) * la.bpb;
        const std::size_t d_off = static_cast<std::size_t>(r) * dst_stride;
        std::memcpy(sub_blocks.data() + d_off, la.linear.data() + s_off, dst_stride);
    }

    std::vector<std::uint8_t> tile_rgba(static_cast<std::size_t>(tw) * th * 4);
    if (la.fmt == LinearAtlas::Format::Astc) {
        if (!astc_fn)
            return std::nullopt;
        // Host decode_astc caps single calls at <= 2048 px / 16 MiB; decode in <= 256-block chunks.
        constexpr std::uint32_t kChunkBlocks = 256;
        std::vector<std::uint8_t> chunk_blocks;
        std::vector<std::uint8_t> chunk_rgba;
        for (std::uint32_t cby = 0; cby < sub_by; cby += kChunkBlocks) {
            const std::uint32_t nb_y = std::min(kChunkBlocks, sub_by - cby);
            const std::uint32_t ch_px = nb_y * la.bh;
            for (std::uint32_t cbx = 0; cbx < sub_bx; cbx += kChunkBlocks) {
                const std::uint32_t nb_x = std::min(kChunkBlocks, sub_bx - cbx);
                const std::uint32_t cw_px = nb_x * la.bw;
                chunk_blocks.resize(static_cast<std::size_t>(nb_x) * nb_y * la.bpb);
                for (std::uint32_t r = 0; r < nb_y; ++r) {
                    const std::size_t s =
                        (static_cast<std::size_t>(cby + r) * sub_bx + cbx) * la.bpb;
                    std::memcpy(chunk_blocks.data() + static_cast<std::size_t>(r) * nb_x * la.bpb,
                                sub_blocks.data() + s, static_cast<std::size_t>(nb_x) * la.bpb);
                }
                chunk_rgba.resize(static_cast<std::size_t>(cw_px) * ch_px * 4);
                if (astc_fn(astc_userdata, cw_px, ch_px, la.bw, la.bh, chunk_blocks.data(),
                            chunk_blocks.size(), chunk_rgba.data(),
                            chunk_rgba.size()) != EDEN_DSMOD_TRUE) {
                    return std::nullopt;
                }
                for (std::uint32_t py = 0; py < ch_px; ++py) {
                    const std::size_t dst_off =
                        (static_cast<std::size_t>(cby * la.bh + py) * tw + cbx * la.bw) * 4;
                    const std::size_t src_off = static_cast<std::size_t>(py) * cw_px * 4;
                    std::memcpy(tile_rgba.data() + dst_off, chunk_rgba.data() + src_off, cw_px * 4);
                }
            }
        }
    } else if (la.fmt == LinearAtlas::Format::Bc7 || la.fmt == LinearAtlas::Format::Bc3) {
        // bcn decodes one 4x4 block per call into dst already offset to the block's corner.
        for (std::uint32_t by = 0; by < sub_by; ++by) {
            for (std::uint32_t bx = 0; bx < sub_bx; ++bx) {
                const std::uint8_t* blk =
                    sub_blocks.data() + (static_cast<std::size_t>(by) * sub_bx + bx) * la.bpb;
                std::uint8_t* dst =
                    tile_rgba.data() + (static_cast<std::size_t>(by) * 4 * tw + bx * 4) * 4;
                if (la.fmt == LinearAtlas::Format::Bc7)
                    bcn::DecodeBc7(blk, dst, bx * 4, by * 4, tw, th);
                else
                    bcn::DecodeBc3(blk, dst, bx * 4, by * 4, tw, th);
            }
        }
    } else {
        tile_rgba = std::move(sub_blocks);
    }

    const std::uint32_t ox = sr.x - bx0 * la.bw;
    const std::uint32_t oy = sr.y - by0 * la.bh;
    RgbaImage cropped;
    cropped.width = sr.w;
    cropped.height = sr.h;
    cropped.rgba.resize(static_cast<std::size_t>(sr.w) * sr.h * 4);
    for (std::uint32_t row = 0; row < sr.h; ++row) {
        const std::size_t src_off = (static_cast<std::size_t>(oy + row) * tw + ox) * 4;
        const std::size_t dst_off = static_cast<std::size_t>(row) * sr.w * 4;
        std::memcpy(cropped.rgba.data() + dst_off, tile_rgba.data() + src_off, sr.w * 4);
    }
    // Keep huge textures (e.g. BiomeMap 2686x2667 = 28.6 MiB) comfortably under DSMod's 16 MiB cap.
    while ((cropped.width > 1360 || cropped.height > 1360) && cropped.width >= 4 &&
           cropped.height >= 4) {
        const std::uint32_t nw = cropped.width / 2;
        const std::uint32_t nh = cropped.height / 2;
        std::vector<std::uint8_t> half(static_cast<std::size_t>(nw) * nh * 4);
        for (std::uint32_t y = 0; y < nh; ++y) {
            const std::size_t r0 = static_cast<std::size_t>(y * 2) * cropped.width * 4;
            const std::size_t r1 = static_cast<std::size_t>(y * 2 + 1) * cropped.width * 4;
            for (std::uint32_t x = 0; x < nw; ++x) {
                const std::size_t c0 = static_cast<std::size_t>(x * 2) * 4;
                const std::size_t c1 = static_cast<std::size_t>(x * 2 + 1) * 4;
                const std::size_t d = (static_cast<std::size_t>(y) * nw + x) * 4;
                for (int k = 0; k < 4; ++k) {
                    half[d + k] = static_cast<std::uint8_t>(
                        (cropped.rgba[r0 + c0 + k] + cropped.rgba[r0 + c1 + k] +
                         cropped.rgba[r1 + c0 + k] + cropped.rgba[r1 + c1 + k] + 2) >>
                        2);
                }
            }
        }
        cropped.width = nw;
        cropped.height = nh;
        cropped.rgba = std::move(half);
    }
    return cropped;
}

std::string ReadRomfsText(const EdenDsmodHostApi& host, const char* path) {
    if (!host.read_romfs || !path)
        return {};
    std::string out;
    std::vector<char> chunk(65536);
    std::uint64_t off = 0;
    while (out.size() < 4 * 1024 * 1024) {
        const std::size_t got = host.read_romfs(host.userdata, path, off, chunk.data(), chunk.size());
        if (got == 0)
            break;
        out.append(chunk.data(), got);
        off += got;
        if (got < chunk.size())
            break;
    }
    return out;
}

void ParseAnimSjson(std::string_view s, std::unordered_map<std::string, std::string>& aliases) {
    std::size_t i = 0;
    std::string cur_name, cur_path;
    auto skip_ws = [&]() {
        while (i < s.size() && std::isspace(static_cast<unsigned char>(s[i])))
            ++i;
    };
    auto read_q = [&]() -> std::string {
        if (i >= s.size() || s[i] != '"')
            return {};
        ++i;
        std::string r;
        while (i < s.size() && s[i] != '"') {
            if (s[i] == '\\' && i + 1 < s.size() && (s[i + 1] == '\\' || s[i + 1] == '"')) {
                r.push_back(s[i + 1]);
                i += 2;
            } else {
                r.push_back(s[i++]);
            }
        }
        if (i < s.size() && s[i] == '"')
            ++i;
        return r;
    };
    int depth = 0;
    while (i < s.size()) {
        skip_ws();
        if (i >= s.size())
            break;
        if (s[i] == '{') {
            ++depth;
            if (depth == 2) {
                cur_name.clear();
                cur_path.clear();
            }
            ++i;
            continue;
        }
        if (s[i] == '}') {
            if (depth == 2 && !cur_name.empty() && !cur_path.empty()) {
                aliases[NormalizeKey(cur_name)] = NormalizeKey(cur_path);
            }
            if (depth > 0)
                --depth;
            ++i;
            continue;
        }
        if (s[i] == '"') {
            read_q();
            continue;
        }
        if (depth == 2 && (std::isalpha(static_cast<unsigned char>(s[i])) || s[i] == '_')) {
            const std::size_t ks = i;
            while (i < s.size() && (std::isalnum(static_cast<unsigned char>(s[i])) || s[i] == '_'))
                ++i;
            const std::string_view key = s.substr(ks, i - ks);
            skip_ws();
            if (i < s.size() && s[i] == '=') {
                ++i;
                skip_ws();
                if (i < s.size() && s[i] == '"') {
                    std::string val = read_q();
                    if (key == "Name")
                        cur_name = std::move(val);
                    else if (key == "FilePath")
                        cur_path = std::move(val);
                }
            }
            continue;
        }
        ++i;
    }
}

} // namespace

bool PkgArchive::IndexSingleManifest(const EdenDsmodHostApi& host, const char* pkg_name) {
    const std::string p2 = layout_.dir + pkg_name + ".pkg_manifest";
    const std::string p1 = "base:" + p2;
    RomfsPkgReader m_base(host, p1.c_str());
    RomfsPkgReader m_root(host, p2.c_str());
    RomfsPkgReader* r = layout_.base_fallback && m_base.Init() ? &m_base
                        : m_root.Init()                       ? &m_root
                                                              : nullptr;
    if (!r)
        return false;

    struct PendingAtlasSub {
        std::string key;
        std::uint32_t x, y, w, h;
    };
    std::vector<PendingAtlasSub> pending_subs;

    while (true) {
        std::uint8_t code = 0;
        if (!r->ReadU8(code))
            break;
        if (code == 0xBE) {
            if (!r->EndOfChunk())
                break;
            continue;
        }
        if (code == 0xFF)
            break;
        if (code == 0xDE) {
            std::uint32_t sz = 0;
            if (!r->ReadU32BE(sz) || sz < 12 || sz > 16 * 1024 * 1024)
                break;
            std::vector<std::uint8_t> chunk(sz);
            if (!r->ReadBytes(chunk.data(), sz))
                break;
            std::span<const std::uint8_t> sp(chunk);
            const std::uint32_t magic = U32BE(sp, 0);
            const std::uint32_t ver = U32BE(sp, 4);
            const std::uint32_t n_sub = U32BE(sp, 8);
            if (magic != 0x7FB1776Bu)
                continue;
            pending_subs.clear();
            std::size_t p = 12;
            for (std::uint32_t s = 0; s < n_sub && p < sp.size(); ++s) {
                const std::uint8_t slen = sp[p++];
                if (!Fits(sp, p, slen + 16 + 24 + 4 + 1))
                    break;
                std::string sub_name(reinterpret_cast<const char*>(sp.data() + p), slen);
                p += slen;
                const std::uint32_t rx = U32BE(sp, p);
                const std::uint32_t ry = U32BE(sp, p + 4);
                const std::uint32_t rw = U32BE(sp, p + 8);
                const std::uint32_t rh = U32BE(sp, p + 12);
                p += 16;
                p += (ver >= 4) ? (24 + 4) : 24;
                const std::uint8_t hc = sp[p++];
                if (!Fits(sp, p, static_cast<std::size_t>(hc) * 8))
                    break;
                p += static_cast<std::size_t>(hc) * 8;
                if (!sub_name.empty() && rw > 0 && rh > 0)
                    pending_subs.push_back(PendingAtlasSub{NormalizeKey(sub_name), rx, ry, rw, rh});
            }
            continue;
        }
        if (code == 0xDD) {
            std::string aname;
            if (!r->ReadString(aname))
                break;
            const std::string atlas_base = BaseAtlasName(aname);
            for (auto& ps : pending_subs) {
                auto it = subtextures_.find(ps.key);
                if (it == subtextures_.end() ||
                    static_cast<std::uint64_t>(ps.w) * ps.h >
                        static_cast<std::uint64_t>(it->second.w) * it->second.h) {
                    subtextures_[std::move(ps.key)] =
                        SubAtlasRect{pkg_name, atlas_base, ps.x, ps.y, ps.w, ps.h};
                }
            }
            pending_subs.clear();
            continue;
        }
        std::uint32_t entry_sz = 0;
        std::string entry_name;
        if (!r->ReadU32(entry_sz) || !r->ReadString(entry_name))
            break;
        if (!r->SkipBytes(entry_sz))
            break;
    }
    return true;
}

bool PkgArchive::EnsureIndex(const EdenDsmodHostApi& host) {
    if (index_loaded_)
        return true;
    if (!host.read_romfs)
        return false;

    bool any = false;
    for (const auto& pkg : layout_.packages) {
        if (IndexSingleManifest(host, pkg.c_str()))
            any = true;
    }
    if (!any)
        return false;

    for (const auto& anim_path : layout_.anim_files) {
        if (auto txt = ReadRomfsText(host, anim_path.c_str()); !txt.empty())
            ParseAnimSjson(txt, aliases_);
    }

    index_loaded_ = !subtextures_.empty();
    if (host.log) {
        char buf[160];
        std::snprintf(buf, sizeof(buf), "Hades PKG index: loaded=%d subtextures=%zu aliases=%zu",
                      index_loaded_ ? 1 : 0, subtextures_.size(), aliases_.size());
        host.log(host.userdata, EDEN_DSMOD_LOG_INFO, buf);
    }
    return index_loaded_;
}

const LinearAtlas* PkgArchive::LoadAtlas(const EdenDsmodHostApi& host, std::string_view pkg_name,
                                         std::string_view atlas_base_name) {
    const std::string cache_key = std::string(pkg_name) + ":" + std::string(atlas_base_name);
    for (const auto& c : atlas_cache_) {
        if (c.name == cache_key)
            return &c.atlas;
    }

    const std::string p2 = layout_.dir + std::string(pkg_name) + ".pkg";
    const std::string p1 = "base:" + p2;
    RomfsPkgReader p_base(host, p1.c_str());
    RomfsPkgReader p_root(host, p2.c_str());
    RomfsPkgReader* r = layout_.base_fallback && p_base.Init() ? &p_base
                        : p_root.Init()                       ? &p_root
                                                              : nullptr;
    if (!r)
        return nullptr;

    while (true) {
        std::uint8_t code = 0;
        if (!r->ReadU8(code))
            break;
        if (code == 0xBE) {
            if (!r->EndOfChunk())
                break;
            continue;
        }
        if (code == 0xFF)
            break;
        if (code == 0xDE) {
            std::uint32_t sz = 0;
            if (!r->ReadU32BE(sz) || !r->SkipBytes(sz))
                break;
            continue;
        }
        if (code == 0xDD) {
            std::string aname;
            if (!r->ReadString(aname))
                break;
            continue;
        }
        std::string entry_name;
        std::uint32_t entry_sz = 0;
        if (!r->ReadString(entry_name) || !r->ReadU32BE(entry_sz))
            break;
        if (code == 0xAD && BaseAtlasName(entry_name) == atlas_base_name) {
            constexpr std::uint32_t kMaxAtlasEntryBytes = 64u * 1024u * 1024u;
            if (entry_sz == 0 || entry_sz > kMaxAtlasEntryBytes)
                return nullptr;
            std::vector<std::uint8_t> data(entry_sz);
            if (!r->ReadBytes(data.data(), entry_sz))
                return nullptr;
            std::optional<LinearAtlas> la;
            if (data.size() >= 4 && std::memcmp(data.data(), "XNBw", 4) == 0) {
                la = ParseXnbLinear(data); // Hades 1
            } else {
                const std::array<std::uint8_t, 4> magic{'B', 'N', 'T', 'X'};
                auto it = std::search(data.begin(), data.end(), magic.begin(), magic.end());
                if (it == data.end())
                    return nullptr;
                la = ParseBntxLinear(std::span<const std::uint8_t>(
                    &*it, static_cast<std::size_t>(data.end() - it)));
            }
            if (!la)
                return nullptr;
            if (atlas_cache_.size() >= 8)
                atlas_cache_.erase(atlas_cache_.begin());
            atlas_cache_.push_back(CachedAtlas{cache_key, std::move(*la)});
            return &atlas_cache_.back().atlas;
        }
        if (!r->SkipBytes(entry_sz))
            break;
    }
    return nullptr;
}

std::optional<RgbaImage> PkgArchive::LoadTexture(const EdenDsmodHostApi& host,
                                                 EdenDsmodAstcDecoder astc_fn, void* astc_userdata,
                                                 std::string_view name) {
    std::lock_guard lock(mu_);
    if (!EnsureIndex(host))
        return std::nullopt;

    std::string key = NormalizeKey(name);
    if (auto ait = aliases_.find(key); ait != aliases_.end())
        key = ait->second;

    auto sit = subtextures_.find(key);
    if (sit == subtextures_.end()) {
        static int miss_logs = 0;
        if (host.log && miss_logs < 10) {
            ++miss_logs;
            std::string msg = "Hades PKG miss: " + key;
            host.log(host.userdata, EDEN_DSMOD_LOG_WARNING, msg.c_str());
        }
        return std::nullopt;
    }

    const SubAtlasRect& sr = sit->second;
    const LinearAtlas* atlas = LoadAtlas(host, sr.pkg_name, sr.atlas_name);
    if (!atlas) {
        static int fail_logs = 0;
        if (host.log && fail_logs < 10) {
            ++fail_logs;
            char buf[256];
            std::snprintf(buf, sizeof(buf),
                          "Hades PKG fail: key=%s atlas=%s load_atlas=0",
                          key.c_str(), sr.atlas_name.c_str());
            host.log(host.userdata, EDEN_DSMOD_LOG_WARNING, buf);
        }
        return std::nullopt;
    }
    auto cropped = DecodeSubRect(*atlas, sr, astc_fn, astc_userdata);
    if (!cropped) {
        static int dec_logs = 0;
        if (host.log && dec_logs < 10) {
            ++dec_logs;
            char buf[256];
            std::snprintf(buf, sizeof(buf),
                          "Hades PKG decode fail: key=%s astc=%d rect=(%u,%u,%u,%u) aw=%u ah=%u",
                          key.c_str(), astc_fn ? 1 : 0, sr.x, sr.y, sr.w, sr.h, atlas->width,
                          atlas->height);
            host.log(host.userdata, EDEN_DSMOD_LOG_WARNING, buf);
        }
        return std::nullopt;
    }
    static bool logged_ok = false;
    if (!logged_ok && host.log) {
        logged_ok = true;
        char buf[192];
        std::snprintf(buf, sizeof(buf), "Hades PKG decoded OK: %s (%ux%u from %s)",
                      key.c_str(), sr.w, sr.h, sr.atlas_name.c_str());
        host.log(host.userdata, EDEN_DSMOD_LOG_INFO, buf);
    }
    return cropped;
}

} // namespace Hades1
