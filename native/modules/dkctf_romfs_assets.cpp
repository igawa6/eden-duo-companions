// SPDX-License-Identifier: GPL-3.0-or-later
#include "dkctf_romfs_assets.h"

#include "core/mods/modules/dsmod_module_sdk.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstring>
#include <limits>
#include <string>
#include <vector>

namespace dktf {

namespace {

using dsmod_sdk::Be16;
using dsmod_sdk::Be32;
using dsmod_sdk::Be64;
using dsmod_sdk::Le16;
using dsmod_sdk::Le32;

constexpr const char* kUiPakPath = "UI/UIPak.pak";

using Guid16 = std::array<uint8_t, 16>;

struct SpriteSpec {
    SpriteId id;
    Guid16 guid;
};

constexpr std::array<SpriteSpec, static_cast<size_t>(SpriteId::Count)> kSpriteSpecs{{
    // game_logo_large (912x512, ASTC 5x5)
    {SpriteId::GameLogoLarge,
     {0x07, 0xf4, 0x3e, 0x0c, 0x50, 0x1f, 0x4c, 0x8f, 0xa4, 0xfa, 0xbf, 0xa9, 0x17, 0xff, 0x14, 0x2d}},
    // parchment_background (1304x648, ASTC 5x5)
    {SpriteId::ParchmentBackground,
     {0xca, 0x83, 0x45, 0x57, 0xf9, 0x0c, 0x44, 0xb2, 0x88, 0xb6, 0x83, 0x41, 0xde, 0x91, 0x3d, 0x00}},
    // kong_counter_k/o/n/g (128x128, ASTC 5x5)
    {SpriteId::KongNormalK,
     {0x46, 0x6c, 0x2d, 0x63, 0x5e, 0xe2, 0x48, 0xcc, 0x86, 0x4e, 0x30, 0x4c, 0xdc, 0x51, 0xc1, 0x3d}},
    {SpriteId::KongNormalO,
     {0x5d, 0x3a, 0x15, 0x5f, 0x8a, 0x88, 0x4d, 0x09, 0xb6, 0x86, 0x0a, 0x2b, 0xbb, 0xf8, 0xc7, 0x8c}},
    {SpriteId::KongNormalN,
     {0xa4, 0x2b, 0x08, 0xd7, 0x3f, 0xe7, 0x40, 0x92, 0xbc, 0x64, 0x42, 0x70, 0x0c, 0x4b, 0x1a, 0x25}},
    {SpriteId::KongNormalG,
     {0x92, 0x46, 0xbe, 0x6c, 0xbb, 0x31, 0x42, 0x98, 0x9c, 0x81, 0x35, 0x43, 0x72, 0xc0, 0x66, 0x84}},
    // kong_counter_k/o/n/g_blue (84x84, ASTC 5x5)
    {SpriteId::KongHardK,
     {0x98, 0x9e, 0x6f, 0xbf, 0x19, 0x74, 0x4c, 0x35, 0xbe, 0x2a, 0x7f, 0x03, 0xf5, 0x01, 0x4a, 0x7f}},
    {SpriteId::KongHardO,
     {0x41, 0xc6, 0xe9, 0x9b, 0xb8, 0x08, 0x46, 0x1b, 0xa6, 0x7f, 0xe8, 0xc9, 0xc5, 0xa9, 0x9a, 0xf2}},
    {SpriteId::KongHardN,
     {0x4a, 0x3f, 0xcf, 0x61, 0x7b, 0x8b, 0x49, 0x48, 0xab, 0x55, 0x46, 0xcf, 0xfd, 0x7d, 0x7f, 0xa4}},
    {SpriteId::KongHardG,
     {0xb4, 0xd3, 0x45, 0xbc, 0xfb, 0x6d, 0x43, 0x75, 0x85, 0xce, 0x15, 0x82, 0xfd, 0x78, 0x86, 0x69}},
    // menu_barrel_dk (76x76, RGBA8)
    {SpriteId::MenuBarrelDk,
     {0xce, 0x51, 0x9d, 0x95, 0x1d, 0x34, 0x44, 0x13, 0xac, 0xa6, 0xe4, 0x33, 0xde, 0x2a, 0x97, 0xc9}},
    // bonus_tally_puzzle (256x256, ASTC 5x5)
    {SpriteId::BonusTallyPuzzle,
     {0xa7, 0x5a, 0xa1, 0x3c, 0x91, 0x9c, 0x4a, 0x03, 0xa8, 0xb0, 0x76, 0xdd, 0xc3, 0xad, 0x75, 0x6e}},
    // bonus_tally_puzzle_cutout (128x256, ASTC 5x5)
    {SpriteId::BonusTallyPuzzleCutout,
     {0x9a, 0xed, 0x15, 0xc5, 0x1d, 0xb5, 0x43, 0x12, 0xb1, 0x4b, 0xcc, 0x50, 0x5a, 0x87, 0xe5, 0x98}},
    // pickup_puzzle (64x64, ASTC 5x5)
    {SpriteId::PickupPuzzle,
     {0xe5, 0x59, 0xcc, 0x04, 0x81, 0xe3, 0x48, 0x14, 0xa7, 0xc7, 0xd0, 0xf3, 0xcf, 0x97, 0xab, 0x6a}},
    // pickup_balloon (64x64, ASTC 5x5)
    {SpriteId::PickupBalloon,
     {0x5f, 0x10, 0x91, 0xc4, 0x37, 0x33, 0x4d, 0x6a, 0xaf, 0xc0, 0x3b, 0x52, 0x09, 0x3a, 0xc6, 0x03}},
    // pickup_coin (64x64, ASTC 5x5)
    {SpriteId::PickupCoin,
     {0x21, 0xec, 0x1d, 0x57, 0xd7, 0x41, 0x49, 0xe7, 0xa8, 0x1c, 0xf8, 0x29, 0xc9, 0x34, 0xec, 0x7e}},
    // pickup_banana (64x64, RGBA8)
    {SpriteId::PickupBanana,
     {0xb0, 0xbc, 0xdd, 0xfa, 0x9c, 0x50, 0x41, 0xcc, 0x9b, 0x24, 0xf0, 0xb6, 0xee, 0xd0, 0xf1, 0xda}},
    // time_attack_bronze/silver/gold/supergold_small (128x128, ASTC 5x5)
    {SpriteId::MedalBronze,
     {0x73, 0xec, 0xec, 0x82, 0x30, 0x20, 0x4a, 0x67, 0x9d, 0x8e, 0x67, 0xdc, 0x74, 0x08, 0xd6, 0x3a}},
    {SpriteId::MedalSilver,
     {0xf1, 0x1a, 0x65, 0x49, 0x29, 0xb3, 0x4c, 0x41, 0xbc, 0xcd, 0xaf, 0xa9, 0x2b, 0x6e, 0x59, 0xa7}},
    {SpriteId::MedalGold,
     {0xe1, 0x57, 0xa8, 0xf1, 0x4a, 0xa4, 0x44, 0x4b, 0xa6, 0x69, 0x3d, 0x83, 0x56, 0xa9, 0xf5, 0x9a}},
    {SpriteId::MedalSuperGold,
     {0x6b, 0x48, 0x62, 0x95, 0xf1, 0xc8, 0x44, 0x90, 0x95, 0xb2, 0x6c, 0x3c, 0xb8, 0x1b, 0x6a, 0xe2}},
    // map_time_attack_grey (64x64, RGBA8)
    {SpriteId::MedalGrey,
     {0x2c, 0x46, 0xba, 0xad, 0x74, 0x09, 0x46, 0xf3, 0x8a, 0xbf, 0x64, 0x81, 0x44, 0xc9, 0x9b, 0xfb}},
    // checkmark_medium (64x64, RGBA8)
    {SpriteId::CheckmarkMedium,
     {0xe8, 0xbb, 0xf7, 0xd2, 0xdb, 0x2b, 0x43, 0x9a, 0xae, 0x97, 0xe9, 0x69, 0x36, 0xa6, 0x82, 0xe3}},
}};

constexpr Guid16 kGfxFontLibGuid = {
    0xb3, 0x02, 0x1f, 0xa4, 0x21, 0x3e, 0x42, 0x9a, 0xb0, 0xfb, 0x27, 0x8e, 0x7f, 0x7b, 0x63, 0x8e};

// ---- Minimal Self-Contained RFC 1950 / RFC 1951 (zlib / deflate) Inflater ----

struct DeflateReader {
    const uint8_t* data = nullptr;
    size_t size = 0;
    size_t pos = 0;
    uint32_t bitbuf = 0;
    int bitcnt = 0;

    bool ensure_bits(int n) {
        while (bitcnt < n) {
            if (pos >= size)
                return false;
            bitbuf |= static_cast<uint32_t>(data[pos++]) << bitcnt;
            bitcnt += 8;
        }
        return true;
    }

    uint32_t read_bits(int n, bool& ok) {
        if (n == 0)
            return 0;
        if (!ensure_bits(n)) {
            ok = false;
            return 0;
        }
        const uint32_t v = bitbuf & ((1u << n) - 1u);
        bitbuf >>= n;
        bitcnt -= n;
        return v;
    }

    void align_byte() {
        bitbuf = 0;
        bitcnt = 0;
    }
};

struct HuffTable {
    static constexpr int kMaxBits = 15;
    std::array<int, kMaxBits + 1> count{};
    std::array<int, kMaxBits + 1> first_code{};
    std::array<int, kMaxBits + 1> first_sym{};
    std::vector<uint16_t> symbols;

    bool build(const uint8_t* lengths, int num_syms) {
        count.fill(0);
        for (int i = 0; i < num_syms; ++i) {
            if (lengths[i] > kMaxBits)
                return false;
            if (lengths[i] > 0)
                ++count[lengths[i]];
        }
        int code = 0;
        int total = 0;
        for (int bits = 1; bits <= kMaxBits; ++bits) {
            code = (code + count[bits - 1]) << 1;
            first_code[bits] = code;
            first_sym[bits] = total;
            total += count[bits];
        }
        symbols.assign(static_cast<size_t>(total), 0);
        auto next_idx = first_sym;
        for (int sym = 0; sym < num_syms; ++sym) {
            const int len = lengths[sym];
            if (len > 0) {
                symbols[static_cast<size_t>(next_idx[len]++)] = static_cast<uint16_t>(sym);
            }
        }
        return true;
    }

    int decode(DeflateReader& br, bool& ok) const {
        int code = 0;
        for (int bits = 1; bits <= kMaxBits; ++bits) {
            const uint32_t bit = br.read_bits(1, ok);
            if (!ok)
                return -1;
            code = (code << 1) | static_cast<int>(bit);
            const int idx = code - first_code[bits];
            if (idx >= 0 && idx < count[bits]) {
                return symbols[static_cast<size_t>(first_sym[bits] + idx)];
            }
        }
        ok = false;
        return -1;
    }
};

bool inflate_zlib(const uint8_t* src, size_t src_size, std::vector<uint8_t>& out, size_t max_out = 32u * 1024u * 1024u) {
    if (!src || src_size < 6)
        return false;
    const uint8_t cmf = src[0];
    const uint8_t flg = src[1];
    if ((cmf & 0x0Fu) != 8u || ((static_cast<uint32_t>(cmf) * 256u + flg) % 31u) != 0u)
        return false;
    size_t hdr_len = 2;
    if (flg & 0x20u) {
        if (src_size < 10)
            return false;
        hdr_len = 6;
    }

    DeflateReader br{src + hdr_len, src_size - hdr_len, 0, 0, 0};
    out.clear();

    static constexpr uint16_t kLenBase[29] = {
        3,  4,  5,  6,  7,  8,  9,  10, 11,  13,  15,  17,  19,  23, 27,
        31, 35, 43, 51, 59, 67, 83, 99, 115, 131, 163, 195, 227, 258};
    static constexpr uint8_t kLenExtra[29] = {
        0, 0, 0, 0, 0, 0, 0, 0, 1, 1, 1, 1, 2, 2, 2, 2, 3, 3, 3, 3, 4, 4, 4, 4, 5, 5, 5, 5, 0};
    static constexpr uint16_t kDistBase[30] = {
        1,   2,   3,   4,   5,   7,    9,    13,   17,   25,   33,   49,   65,    97,    129,
        193, 257, 385, 513, 769, 1025, 1537, 2049, 3073, 4097, 6145, 8193, 12289, 16385, 24577};
    static constexpr uint8_t kDistExtra[30] = {
        0, 0, 0, 0, 1, 1, 2, 2, 3, 3, 4, 4, 5, 5, 6, 6, 7, 7, 8, 8, 9, 9, 10, 10, 11, 11, 12, 12, 13, 13};
    static constexpr uint8_t kClOrder[19] = {
        16, 17, 18, 0, 8, 7, 9, 6, 10, 5, 11, 4, 12, 3, 13, 2, 14, 1, 15};

    HuffTable fixed_lit, fixed_dist;
    bool fixed_ready = false;

    bool ok = true;
    uint32_t bfinal = 0;
    while (!bfinal && ok) {
        bfinal = br.read_bits(1, ok);
        const uint32_t btype = br.read_bits(2, ok);
        if (!ok)
            return false;

        if (btype == 0) {
            br.align_byte();
            if (br.pos + 4 > br.size)
                return false;
            const uint16_t len = Le16(br.data + br.pos);
            const uint16_t nlen = Le16(br.data + br.pos + 2);
            br.pos += 4;
            if (static_cast<uint16_t>(~len) != nlen || br.pos + len > br.size)
                return false;
            if (out.size() + len > max_out)
                return false;
            out.insert(out.end(), br.data + br.pos, br.data + br.pos + len);
            br.pos += len;
        } else if (btype == 1 || btype == 2) {
            HuffTable dyn_lit, dyn_dist;
            const HuffTable* lit_tbl = nullptr;
            const HuffTable* dist_tbl = nullptr;

            if (btype == 1) {
                if (!fixed_ready) {
                    uint8_t ll[288]{};
                    for (int i = 0; i <= 143; ++i) ll[i] = 8;
                    for (int i = 144; i <= 255; ++i) ll[i] = 9;
                    for (int i = 256; i <= 279; ++i) ll[i] = 7;
                    for (int i = 280; i <= 287; ++i) ll[i] = 8;
                    uint8_t dl[32]{};
                    for (int i = 0; i < 32; ++i) dl[i] = 5;
                    fixed_lit.build(ll, 288);
                    fixed_dist.build(dl, 32);
                    fixed_ready = true;
                }
                lit_tbl = &fixed_lit;
                dist_tbl = &fixed_dist;
            } else {
                const int hlit = static_cast<int>(br.read_bits(5, ok)) + 257;
                const int hdist = static_cast<int>(br.read_bits(5, ok)) + 1;
                const int hclen = static_cast<int>(br.read_bits(4, ok)) + 4;
                if (!ok || hlit > 286 || hdist > 30)
                    return false;
                uint8_t cl_lens[19]{};
                for (int i = 0; i < hclen; ++i) {
                    cl_lens[kClOrder[i]] = static_cast<uint8_t>(br.read_bits(3, ok));
                }
                if (!ok)
                    return false;
                HuffTable cl_tbl;
                if (!cl_tbl.build(cl_lens, 19))
                    return false;

                std::vector<uint8_t> lengths(static_cast<size_t>(hlit + hdist), 0);
                int idx = 0;
                while (idx < hlit + hdist && ok) {
                    const int sym = cl_tbl.decode(br, ok);
                    if (!ok || sym < 0)
                        return false;
                    if (sym < 16) {
                        lengths[static_cast<size_t>(idx++)] = static_cast<uint8_t>(sym);
                    } else if (sym == 16) {
                        if (idx == 0)
                            return false;
                        const int rep = static_cast<int>(br.read_bits(2, ok)) + 3;
                        const uint8_t prev = lengths[static_cast<size_t>(idx - 1)];
                        for (int r = 0; r < rep && idx < hlit + hdist; ++r)
                            lengths[static_cast<size_t>(idx++)] = prev;
                    } else if (sym == 17) {
                        const int rep = static_cast<int>(br.read_bits(3, ok)) + 3;
                        for (int r = 0; r < rep && idx < hlit + hdist; ++r)
                            lengths[static_cast<size_t>(idx++)] = 0;
                    } else if (sym == 18) {
                        const int rep = static_cast<int>(br.read_bits(7, ok)) + 11;
                        for (int r = 0; r < rep && idx < hlit + hdist; ++r)
                            lengths[static_cast<size_t>(idx++)] = 0;
                    } else {
                        return false;
                    }
                }
                if (!ok || !dyn_lit.build(lengths.data(), hlit) ||
                    !dyn_dist.build(lengths.data() + hlit, hdist)) {
                    return false;
                }
                lit_tbl = &dyn_lit;
                dist_tbl = &dyn_dist;
            }

            while (ok) {
                const int sym = lit_tbl->decode(br, ok);
                if (!ok || sym < 0)
                    return false;
                if (sym < 256) {
                    if (out.size() >= max_out)
                        return false;
                    out.push_back(static_cast<uint8_t>(sym));
                } else if (sym == 256) {
                    break;
                } else {
                    const int li = sym - 257;
                    if (li < 0 || li >= 29)
                        return false;
                    const uint32_t len = kLenBase[li] + br.read_bits(kLenExtra[li], ok);
                    const int di = dist_tbl->decode(br, ok);
                    if (!ok || di < 0 || di >= 30)
                        return false;
                    const uint32_t dist = kDistBase[di] + br.read_bits(kDistExtra[di], ok);
                    if (!ok || dist == 0 || dist > out.size() || out.size() + len > max_out)
                        return false;
                    for (uint32_t k = 0; k < len; ++k) {
                        const uint8_t b = out[out.size() - dist];
                        out.push_back(b);
                    }
                }
            }
        } else {
            return false;
        }
    }
    return ok;
}

// ---- Tegra X1 NVN Block-Linear Deswizzler ----

inline uint32_t div_round_up(uint32_t a, uint32_t b) {
    return (a + b - 1u) / b;
}

uint32_t tegra_block_height_gobs(uint32_t height_blocks, uint32_t max_gobs = 16u) {
    uint32_t bh = max_gobs;
    while (bh > 1u && height_blocks <= bh * 5u) {
        bh >>= 1u;
    }
    return bh;
}

bool deswizzle_tegra_x1(const uint8_t* swizzled, size_t swizzled_size, uint32_t width_blocks,
                        uint32_t height_blocks, uint32_t bpp, std::vector<uint8_t>& linear_out) {
    const uint32_t row_bytes = width_blocks * bpp;
    const uint32_t width_gobs = div_round_up(row_bytes, 64u);
    uint32_t bh_gobs = tegra_block_height_gobs(height_blocks, 16u);
    while (bh_gobs > 1u) {
        const size_t need = static_cast<size_t>(width_gobs) *
                            div_round_up(height_blocks, 8u * bh_gobs) * bh_gobs * 512u;
        if (need <= swizzled_size)
            break;
        bh_gobs >>= 1u;
    }

    linear_out.assign(static_cast<size_t>(width_blocks) * height_blocks * bpp, 0);
    for (uint32_t y = 0; y < height_blocks; ++y) {
        const uint32_t block_y = y / (8u * bh_gobs);
        const uint32_t gob_in_block = (y / 8u) % bh_gobs;
        const uint32_t ly = y & 7u;
        for (uint32_t xb = 0; xb < width_blocks; ++xb) {
            const uint32_t x_byte = xb * bpp;
            const uint32_t gob_x = x_byte / 64u;
            const uint32_t lx = x_byte & 63u;
            const uint32_t gob_off = ((lx >> 5) << 8) + ((ly >> 1) << 6) + (((lx & 31u) >> 4) << 5) +
                                     ((ly & 1u) << 4) + (lx & 15u);
            const size_t src_off =
                (static_cast<size_t>((block_y * width_gobs + gob_x) * bh_gobs + gob_in_block) * 512u) +
                gob_off;
            if (src_off + bpp > swizzled_size)
                return false;
            const size_t dst_off = (static_cast<size_t>(y) * width_blocks + xb) * bpp;
            std::memcpy(linear_out.data() + dst_off, swizzled + src_off, bpp);
        }
    }
    return true;
}

void flip_rgba_vertical(std::vector<uint8_t>& rgba, int w, int h) {
    const size_t stride = static_cast<size_t>(w) * 4u;
    std::vector<uint8_t> tmp(stride);
    for (int y = 0; y < h / 2; ++y) {
        uint8_t* row_a = rgba.data() + static_cast<size_t>(y) * stride;
        uint8_t* row_b = rgba.data() + static_cast<size_t>(h - 1 - y) * stride;
        std::memcpy(tmp.data(), row_a, stride);
        std::memcpy(row_a, row_b, stride);
        std::memcpy(row_b, tmp.data(), stride);
    }
}

void trim_sprite_transparent(SpriteRgba& sp) {
    if (!sp.valid())
        return;
    int min_x = sp.width, min_y = sp.height, max_x = -1, max_y = -1;
    for (int y = 0; y < sp.height; ++y) {
        const uint8_t* row = sp.rgba.data() + static_cast<size_t>(y) * static_cast<size_t>(sp.width) * 4u;
        for (int x = 0; x < sp.width; ++x) {
            if (row[x * 4 + 3] > 12u) {
                min_x = std::min(min_x, x);
                max_x = std::max(max_x, x);
                min_y = std::min(min_y, y);
                max_y = std::max(max_y, y);
            }
        }
    }
    if (max_x < min_x || max_y < min_y)
        return;
    // Keep 1px transparent safety margin for bilinear edge filtering
    min_x = std::max(0, min_x - 1);
    min_y = std::max(0, min_y - 1);
    max_x = std::min(sp.width - 1, max_x + 1);
    max_y = std::min(sp.height - 1, max_y + 1);
    const int nw = max_x - min_x + 1;
    const int nh = max_y - min_y + 1;
    if (nw == sp.width && nh == sp.height)
        return;

    std::vector<uint8_t> cropped(static_cast<size_t>(nw) * static_cast<size_t>(nh) * 4u, 0);
    for (int y = 0; y < nh; ++y) {
        const uint8_t* src = sp.rgba.data() + (static_cast<size_t>(min_y + y) * static_cast<size_t>(sp.width) +
                                               static_cast<size_t>(min_x)) * 4u;
        uint8_t* dst = cropped.data() + static_cast<size_t>(y) * static_cast<size_t>(nw) * 4u;
        std::memcpy(dst, src, static_cast<size_t>(nw) * 4u);
    }
    sp.width = nw;
    sp.height = nh;
    sp.rgba = std::move(cropped);
}

// ---- SWF DefineFont3 (Tag 75) MSB-First BitReader & Parser ----

struct SwfBitReader {
    const uint8_t* data = nullptr;
    size_t size = 0;
    size_t byte_pos = 0;
    int bit_pos = 0;

    uint32_t ub(int n) {
        uint32_t val = 0;
        for (int i = 0; i < n; ++i) {
            if (byte_pos >= size)
                return val;
            const uint32_t bit = (data[byte_pos] >> (7 - bit_pos)) & 1u;
            val = (val << 1) | bit;
            if (++bit_pos == 8) {
                bit_pos = 0;
                ++byte_pos;
            }
        }
        return val;
    }

    int32_t sb(int n) {
        if (n <= 0)
            return 0;
        uint32_t v = ub(n);
        if (v & (1u << (n - 1))) {
            v |= (~0u << n);
        }
        return static_cast<int32_t>(v);
    }
};

void parse_swf_glyph_edges(const uint8_t* data, size_t size, size_t offset, std::vector<GlyphEdge>& edges) {
    SwfBitReader br{data, size, offset, 0};
    const int num_fill_bits = static_cast<int>(br.ub(4));
    const int num_line_bits = static_cast<int>(br.ub(4));
    float x = 0.0f;
    float y = 0.0f;

    for (int iter = 0; iter < 4096 && br.byte_pos < size; ++iter) {
        const uint32_t type_flag = br.ub(1);
        if (type_flag == 0) {
            const uint32_t flags = br.ub(5);
            if (flags == 0)
                break;
            const bool state_new = (flags & 16u) != 0;
            const bool state_line = (flags & 8u) != 0;
            const bool state_fill1 = (flags & 4u) != 0;
            const bool state_fill0 = (flags & 2u) != 0;
            const bool state_move = (flags & 1u) != 0;
            if (state_move) {
                const int mb = static_cast<int>(br.ub(5));
                x = static_cast<float>(br.sb(mb));
                y = static_cast<float>(br.sb(mb));
            }
            if (state_fill0)
                br.ub(num_fill_bits);
            if (state_fill1)
                br.ub(num_fill_bits);
            if (state_line)
                br.ub(num_line_bits);
            if (state_new)
                break;
        } else {
            const uint32_t straight = br.ub(1);
            const int nb = static_cast<int>(br.ub(4)) + 2;
            if (straight) {
                const uint32_t gen = br.ub(1);
                float dx = 0.0f, dy = 0.0f;
                if (gen) {
                    dx = static_cast<float>(br.sb(nb));
                    dy = static_cast<float>(br.sb(nb));
                } else {
                    const uint32_t vert = br.ub(1);
                    if (vert)
                        dy = static_cast<float>(br.sb(nb));
                    else
                        dx = static_cast<float>(br.sb(nb));
                }
                const float nx = x + dx;
                const float ny = y + dy;
                edges.push_back(GlyphEdge{x, y, nx, ny});
                x = nx;
                y = ny;
            } else {
                const float cdx = static_cast<float>(br.sb(nb));
                const float cdy = static_cast<float>(br.sb(nb));
                const float adx = static_cast<float>(br.sb(nb));
                const float ady = static_cast<float>(br.sb(nb));
                const float cx = x + cdx;
                const float cy = y + cdy;
                const float nx = cx + adx;
                const float ny = cy + ady;
                float px = x, py = y;
                constexpr int kSteps = 6;
                for (int k = 1; k <= kSteps; ++k) {
                    const float t = static_cast<float>(k) / static_cast<float>(kSteps);
                    const float u = 1.0f - t;
                    const float qx = u * u * x + 2.0f * u * t * cx + t * t * nx;
                    const float qy = u * u * y + 2.0f * u * t * cy + t * t * ny;
                    edges.push_back(GlyphEdge{px, py, qx, qy});
                    px = qx;
                    py = qy;
                }
                x = nx;
                y = ny;
            }
        }
    }
}

bool parse_define_font3(const uint8_t* tbody, size_t tlen, uint16_t& out_font_id, VectorFont& out_font) {
    if (tlen < 12)
        return false;
    out_font_id = Le16(tbody);
    const uint8_t flags = tbody[2];
    const bool has_layout = (flags & 0x80u) != 0;
    const bool wide_offsets = (flags & 0x08u) != 0;
    const uint8_t nlen = tbody[4];
    size_t pos = 5u + nlen;
    if (pos + 2u > tlen)
        return false;
    const uint16_t num_glyphs = Le16(tbody + pos);
    pos += 2u;

    const size_t off_table_start = pos;
    const size_t off_entry_sz = wide_offsets ? 4u : 2u;
    if (off_table_start + static_cast<size_t>(num_glyphs + 1u) * off_entry_sz > tlen)
        return false;

    const uint32_t code_table_off =
        wide_offsets ? Le32(tbody + off_table_start + static_cast<size_t>(num_glyphs) * 4u)
                     : Le16(tbody + off_table_start + static_cast<size_t>(num_glyphs) * 2u);
    const size_t ct_pos = off_table_start + code_table_off;
    if (ct_pos + static_cast<size_t>(num_glyphs) * 2u > tlen)
        return false;

    const size_t layout_pos = ct_pos + static_cast<size_t>(num_glyphs) * 2u;
    const bool valid_layout = has_layout && (layout_pos + 6u + static_cast<size_t>(num_glyphs) * 2u <= tlen);
    out_font.ascent = valid_layout ? static_cast<int16_t>(Le16(tbody + layout_pos)) : 16384;
    out_font.descent = valid_layout ? static_cast<int16_t>(Le16(tbody + layout_pos + 2u)) : 3072;

    for (uint16_t gi = 0; gi < num_glyphs; ++gi) {
        const uint16_t cp = Le16(tbody + ct_pos + static_cast<size_t>(gi) * 2u);
        if (cp < 32u || cp > 126u)
            continue;
        const uint32_t goff =
            wide_offsets ? Le32(tbody + off_table_start + static_cast<size_t>(gi) * 4u)
                         : Le16(tbody + off_table_start + static_cast<size_t>(gi) * 2u);
        const size_t shape_pos = off_table_start + goff;
        if (shape_pos >= tlen)
            continue;

        auto& vg = out_font.ascii[cp - 32u];
        vg.edges.clear();
        parse_swf_glyph_edges(tbody, tlen, shape_pos, vg.edges);
        vg.advance = valid_layout
                         ? static_cast<int16_t>(Le16(tbody + layout_pos + 6u + static_cast<size_t>(gi) * 2u))
                         : 10000;
        vg.present = true;
    }
    out_font.loaded = true;
    return true;
}

RasterGlyph rasterize_glyph(const VectorFont& font, const VectorGlyph& vg, int px_size) {
    RasterGlyph rg{};
    const float scale = static_cast<float>(px_size) / 20480.0f;
    rg.advance_px = std::max(1, static_cast<int>(std::lround(vg.advance * scale)));
    if (vg.edges.empty())
        return rg;

    float min_x = 1e9f, max_x = -1e9f;
    float min_y = 1e9f, max_y = -1e9f;
    const float baseline_y = static_cast<float>(font.ascent) * scale;
    for (const auto& e : vg.edges) {
        const float ax0 = e.x0 * scale;
        const float ay0 = baseline_y + e.y0 * scale;
        const float ax1 = e.x1 * scale;
        const float ay1 = baseline_y + e.y1 * scale;
        min_x = std::min({min_x, ax0, ax1});
        max_x = std::max({max_x, ax0, ax1});
        min_y = std::min({min_y, ay0, ay1});
        max_y = std::max({max_y, ay0, ay1});
    }

    const int x0_i = static_cast<int>(std::floor(min_x)) - 1;
    const int y0_i = static_cast<int>(std::floor(min_y)) - 1;
    const int x1_i = static_cast<int>(std::ceil(max_x)) + 1;
    const int y1_i = static_cast<int>(std::ceil(max_y)) + 1;
    const int w = std::clamp(x1_i - x0_i, 1, 256);
    const int h = std::clamp(y1_i - y0_i, 1, 256);

    rg.x_off = x0_i;
    rg.y_off = y0_i;
    rg.width = w;
    rg.height = h;
    rg.alpha.assign(static_cast<size_t>(w) * static_cast<size_t>(h), 0);

    constexpr int kSS = 4;
    const int sw = w * kSS;
    const int sh = h * kSS;
    std::vector<uint8_t> cov(static_cast<size_t>(w) * static_cast<size_t>(h), 0);
    std::vector<float> xs;
    xs.reserve(32);

    // Pre-transform edges into supersampled local coordinates
    struct SsEdge {
        float x0, y0, x1, y1, ymin, ymax, inv_dy;
    };
    std::vector<SsEdge> sedges;
    sedges.reserve(vg.edges.size());
    for (const auto& e : vg.edges) {
        const float sx0 = (e.x0 * scale - static_cast<float>(x0_i)) * kSS;
        const float sy0 = (baseline_y + e.y0 * scale - static_cast<float>(y0_i)) * kSS;
        const float sx1 = (e.x1 * scale - static_cast<float>(x0_i)) * kSS;
        const float sy1 = (baseline_y + e.y1 * scale - static_cast<float>(y0_i)) * kSS;
        if (std::abs(sy1 - sy0) <= 1e-4f)
            continue;
        sedges.push_back(SsEdge{sx0, sy0, sx1, sy1, std::min(sy0, sy1), std::max(sy0, sy1),
                                (sx1 - sx0) / (sy1 - sy0)});
    }

    for (int sy = 0; sy < sh; ++sy) {
        const float yc = static_cast<float>(sy) + 0.5f;
        xs.clear();
        for (const auto& e : sedges) {
            if (e.ymin <= yc && e.ymax > yc) {
                xs.push_back(e.x0 + (yc - e.y0) * e.inv_dy);
            }
        }
        if (xs.size() < 2)
            continue;
        std::sort(xs.begin(), xs.end());
        const int py = sy / kSS;
        uint8_t* row = cov.data() + static_cast<size_t>(py) * static_cast<size_t>(w);
        for (size_t k = 0; k + 1 < xs.size(); k += 2) {
            const int lx = std::max(0, static_cast<int>(std::ceil(xs[k] - 0.5f)));
            const int rx = std::min(sw, static_cast<int>(std::ceil(xs[k + 1] - 0.5f)));
            for (int sx = lx; sx < rx; ++sx) {
                ++row[sx / kSS];
            }
        }
    }

    for (size_t i = 0; i < cov.size(); ++i) {
        const int v = (static_cast<int>(cov[i]) * 255 + 8) / (kSS * kSS);
        rg.alpha[i] = static_cast<uint8_t>(std::clamp(v, 0, 255));
    }
    return rg;
}

} // namespace

bool RomfsAssetBank::ensure_loaded(const EdenDsmodHostApi* host, const EdenDsmodHostExtensions* ext) {
    std::lock_guard<std::mutex> lock(mutex_);
    if (attempted_complete_ || attempt_count_ >= 4)
        return sprites_loaded_ || fonts_loaded_;
    if (!host || !host->read_romfs)
        return false;

    ++attempt_count_;
    if (load_uipak(host, ext)) {
        attempted_complete_ = true;
        return true;
    }
    return false;
}

bool RomfsAssetBank::load_uipak(const EdenDsmodHostApi* host, const EdenDsmodHostExtensions* ext) {
    // Read initial header (128 KiB covers ADIR for UI/UIPak.pak ~60 KiB)
    std::vector<uint8_t> hdr(131072u, 0);
    const size_t got = host->read_romfs(host->userdata, kUiPakPath, 0, hdr.data(), hdr.size());
    if (got < 64)
        return false;
    hdr.resize(got);

    // Find "ADIR" chunk
    size_t adir_pos = std::string::npos;
    for (size_t i = 0; i + 28 <= hdr.size(); ++i) {
        if (hdr[i] == 'A' && hdr[i + 1] == 'D' && hdr[i + 2] == 'I' && hdr[i + 3] == 'R') {
            adir_pos = i;
            break;
        }
    }
    if (adir_pos == std::string::npos)
        return false;

    const uint32_t count = Be32(hdr.data() + adir_pos + 24);
    const size_t need_hdr = adir_pos + 28u + static_cast<size_t>(count) * 36u;
    if (need_hdr > hdr.size()) {
        if (need_hdr > 4u * 1024u * 1024u)
            return false;
        hdr.resize(need_hdr);
        const size_t got2 = host->read_romfs(host->userdata, kUiPakPath, 0, hdr.data(), hdr.size());
        if (got2 < need_hdr)
            return false;
    }

    int loaded_sprites = 0;
    size_t pos = adir_pos + 28u;
    for (uint32_t i = 0; i < count; ++i, pos += 36u) {
        const uint8_t* tag = hdr.data() + pos;
        const uint8_t* uid = hdr.data() + pos + 4u;
        const uint64_t off = Be64(hdr.data() + pos + 20u);
        const uint64_t sz = Be64(hdr.data() + pos + 28u);

        if (std::memcmp(tag, "TXTR", 4) == 0) {
            for (const auto& spec : kSpriteSpecs) {
                if (std::memcmp(uid, spec.guid.data(), 16) == 0) {
                    auto& dst = sprites_[static_cast<size_t>(spec.id)];
                    if (!dst.valid() && load_txtr(host, ext, off, sz, dst)) {
                        if (spec.id != SpriteId::ParchmentBackground) {
                            trim_sprite_transparent(dst);
                        }
                        ++loaded_sprites;
                    }
                    break;
                }
            }
        } else if (std::memcmp(tag, "GFX ", 4) == 0 && std::memcmp(uid, kGfxFontLibGuid.data(), 16) == 0) {
            if (!fonts_loaded_) {
                fonts_loaded_ = load_gfxfontlib(host, off, sz);
            }
        }
    }

    sprites_loaded_ = (loaded_sprites > 0);
    return sprites_loaded_ || fonts_loaded_;
}

bool RomfsAssetBank::load_txtr(const EdenDsmodHostApi* host, const EdenDsmodHostExtensions* ext,
                               uint64_t off, uint64_t sz, SpriteRgba& out) {
    if (sz < 80u || sz > 8u * 1024u * 1024u)
        return false;
    std::vector<uint8_t> raw(static_cast<size_t>(sz));
    if (host->read_romfs(host->userdata, kUiPakPath, off, raw.data(), raw.size()) != raw.size())
        return false;
    if (std::memcmp(raw.data(), "RFRM", 4) != 0 || std::memcmp(raw.data() + 20, "TXTR", 4) != 0)
        return false;

    const uint64_t head_len = Be64(raw.data() + 36);
    if (56u + head_len + 28u > raw.size() || head_len < 36u)
        return false;
    const uint8_t* hd = raw.data() + 56u;
    const uint32_t fmt = Be32(hd + 4);
    const uint32_t w = Be32(hd + 8);
    const uint32_t h = Be32(hd + 12);
    if (w == 0 || h == 0 || w > 2048u || h > 2048u)
        return false;

    const size_t gpu_off = static_cast<size_t>(56u + head_len);
    if (std::memcmp(raw.data() + gpu_off, "GPU ", 4) != 0)
        return false;
    const uint64_t gpu_len = Be64(raw.data() + gpu_off + 4);
    if (gpu_off + 24u + gpu_len > raw.size() || gpu_len < 8u)
        return false;

    const uint8_t* payload = raw.data() + gpu_off + 24u;
    const size_t payload_sz = static_cast<size_t>(gpu_len);

    std::vector<uint8_t> swizzled;
    if (payload_sz > 6u && payload[4] == 0x78u) {
        if (!inflate_zlib(payload + 4u, payload_sz - 4u, swizzled, 8u * 1024u * 1024u))
            return false;
    } else {
        swizzled.assign(payload, payload + payload_sz);
    }

    if (fmt == 12u) {
        // RGBA8
        std::vector<uint8_t> linear;
        if (!deswizzle_tegra_x1(swizzled.data(), swizzled.size(), w, h, 4u, linear))
            return false;
        flip_rgba_vertical(linear, static_cast<int>(w), static_cast<int>(h));
        out.width = static_cast<int>(w);
        out.height = static_cast<int>(h);
        out.rgba = std::move(linear);
        return true;
    }

    if (fmt == 55u || fmt == 54u || fmt == 58u) {
        if (!ext || !ext->decode_astc)
            return false;
        const uint32_t bw = (fmt == 58u) ? 8u : 5u;
        const uint32_t bh = (fmt == 54u) ? 4u : 5u;
        const uint32_t wb = div_round_up(w, bw);
        const uint32_t hb = div_round_up(h, bh);
        std::vector<uint8_t> linear;
        if (!deswizzle_tegra_x1(swizzled.data(), swizzled.size(), wb, hb, 16u, linear))
            return false;
        std::vector<uint8_t> rgba(static_cast<size_t>(w) * static_cast<size_t>(h) * 4u, 0);
        if (ext->decode_astc(ext->userdata, w, h, bw, bh, linear.data(), linear.size(), rgba.data(),
                             rgba.size()) != EDEN_DSMOD_TRUE) {
            return false;
        }
        flip_rgba_vertical(rgba, static_cast<int>(w), static_cast<int>(h));
        out.width = static_cast<int>(w);
        out.height = static_cast<int>(h);
        out.rgba = std::move(rgba);
        return true;
    }

    return false;
}

bool RomfsAssetBank::load_gfxfontlib(const EdenDsmodHostApi* host, uint64_t off, uint64_t sz) {
    if (sz < 256u || sz > 16u * 1024u * 1024u)
        return false;
    std::vector<uint8_t> raw(static_cast<size_t>(sz));
    if (host->read_romfs(host->userdata, kUiPakPath, off, raw.data(), raw.size()) != raw.size())
        return false;

    size_t cws_pos = std::string::npos;
    for (size_t i = 48u; i + 16u <= raw.size(); ++i) {
        if (raw[i] == 'C' && raw[i + 1] == 'W' && raw[i + 2] == 'S') {
            cws_pos = i;
            break;
        }
    }
    if (cws_pos == std::string::npos)
        return false;

    std::vector<uint8_t> body;
    if (!inflate_zlib(raw.data() + cws_pos + 8u, raw.size() - (cws_pos + 8u), body, 16u * 1024u * 1024u))
        return false;
    if (body.size() < 16u)
        return false;

    const uint32_t nbits = body[0] >> 3;
    const size_t rect_bytes = (5u + 4u * nbits + 7u) / 8u;
    size_t tpos = rect_bytes + 4u;

    bool any_font = false;
    while (tpos + 2u <= body.size()) {
        const uint16_t tc_len = Le16(body.data() + tpos);
        tpos += 2u;
        const uint16_t tcode = tc_len >> 6;
        uint32_t tlen = tc_len & 0x3Fu;
        if (tlen == 0x3Fu) {
            if (tpos + 4u > body.size())
                break;
            tlen = Le32(body.data() + tpos);
            tpos += 4u;
        }
        if (tpos + tlen > body.size())
            break;

        if (tcode == 75u && tlen >= 12u) {
            const uint16_t fid = Le16(body.data() + tpos);
            FontRole role = FontRole::Count;
            // Font ID 3 = DKCTF_Indy_NWPB (Display), ID 2 = DKCTF_BullyNarrow_NWPB (Heading), ID 4 = DKCTF_VogelBold_NWPB (Body)
            if (fid == 3u)
                role = FontRole::Display;
            else if (fid == 2u)
                role = FontRole::Heading;
            else if (fid == 4u)
                role = FontRole::Body;

            if (role != FontRole::Count) {
                uint16_t parsed_id = 0;
                if (parse_define_font3(body.data() + tpos, tlen, parsed_id,
                                       fonts_[static_cast<size_t>(role)])) {
                    any_font = true;
                }
            }
        }
        tpos += tlen;
        if (tcode == 0u)
            break;
    }
    return any_font;
}

const SpriteRgba* RomfsAssetBank::sprite(SpriteId id) const {
    const size_t idx = static_cast<size_t>(id);
    if (idx >= sprites_.size())
        return nullptr;
    return sprites_[idx].valid() ? &sprites_[idx] : nullptr;
}

int RomfsAssetBank::line_height(FontRole role, int px_size) const {
    const auto& f = fonts_[static_cast<size_t>(role)];
    if (!f.loaded)
        return px_size;
    const float scale = static_cast<float>(px_size) / 20480.0f;
    return std::max(8, static_cast<int>(std::lround((f.ascent + f.descent) * scale)));
}

int RomfsAssetBank::measure_text_w(FontRole role, int px_size, std::string_view s) const {
    const auto& f = fonts_[static_cast<size_t>(role)];
    if (!f.loaded || s.empty())
        return 0;
    const float scale = static_cast<float>(px_size) / 20480.0f;
    int total = 0;
    for (char ch : s) {
        if (ch >= 32 && ch <= 126) {
            const auto& vg = f.ascii[static_cast<size_t>(ch - 32)];
            if (vg.present) {
                total += std::max(1, static_cast<int>(std::lround(vg.advance * scale)));
                continue;
            }
        }
        total += std::max(4, px_size / 3);
    }
    return total;
}

const RasterGlyph* RomfsAssetBank::get_glyph(FontRole role, int px_size, char ch) const {
    if (ch < 32 || ch > 126)
        return nullptr;
    const auto& f = fonts_[static_cast<size_t>(role)];
    if (!f.loaded)
        return nullptr;
    const auto& vg = f.ascii[static_cast<size_t>(ch - 32)];
    if (!vg.present)
        return nullptr;

    const uint32_t key = (static_cast<uint32_t>(role) << 24) |
                         (static_cast<uint32_t>(std::clamp(px_size, 8, 255)) << 8) |
                         static_cast<uint32_t>(static_cast<uint8_t>(ch));
    std::lock_guard<std::mutex> lock(mutex_);
    auto it = glyph_cache_.find(key);
    if (it != glyph_cache_.end())
        return &it->second;

    auto [ins, _] = glyph_cache_.emplace(key, rasterize_glyph(f, vg, px_size));
    return &ins->second;
}

} // namespace dktf
