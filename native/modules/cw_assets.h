// SPDX-FileCopyrightText: Copyright 2026 aaron4567891-prog
// SPDX-License-Identifier: GPL-3.0-or-later
// Sonic Racing CrossWorlds companion: pictures from the player's own game files (nothing of the game ships in the
// package). An Unreal pak (version 11) read through the host's read_romfs: the index is AES-256 encrypted with the key
// the game keeps in main (read from the running game's memory, never stored), files are Oodle-compressed in blocks
// (ooz's Kraken decoder), and a cooked Texture2D keeps its mips after the "PF_BC7" format name as
// {u32 mip index, BC7 blocks, u32 width, height, depth} (BC7 decoded with bcdec).
#pragma once

#include <algorithm>
#include <cstdint>
#include <cstring>
#include <mutex>
#include <string>
#include <unordered_map>
#include <vector>

#include "core/mods/dsmod_module_abi.h"

extern "C" {
#include "third_party/tiny_aes/aes.h"
}
int Kraken_Decompress(const uint8_t* src, size_t src_len, uint8_t* dst, size_t dst_len);

#if defined(__GNUC__)   // the vendored decoder as it is: only BC7 is used here
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wunused-function"
#endif
#define BCDEC_IMPLEMENTATION
#define BCDEC_STATIC
#include "third_party/bcdec/bcdec.h"
#if defined(__GNUC__)
#pragma GCC diagnostic pop
#endif

namespace cw {
using u8 = std::uint8_t;
using u32 = std::uint32_t;
using u64 = std::uint64_t;
using s32 = std::int32_t;

struct Image {
    int w{}, h{};
    std::vector<u8> rgba;
};

class Pak {
public:
    // path: the pak inside the game's RomFS; key: the 32-byte AES key (null for an unencrypted index)
    bool Open(const EdenDsmodHostApi& h, const std::string& path, const u8* key) {
        std::lock_guard lk(mutex_);
        if (open_) return true;
        path_ = path;
        if (key) { std::memcpy(key_, key, 32); have_key_ = true; }
        const size_t size = h.read_romfs(h.userdata, path_.c_str(), 0, nullptr, 0);
        if (size < 0x100) return false;
        u8 foot[0xdd];
        if (h.read_romfs(h.userdata, path_.c_str(), size - sizeof foot, foot, sizeof foot) != sizeof foot) return false;
        u32 magic, version;
        std::memcpy(&magic, foot + 17, 4); std::memcpy(&version, foot + 21, 4);
        if (magic != 0x5A6F12E1 || version < 11) return false;
        const bool enc = foot[16] != 0;
        u64 ioff, isz;
        std::memcpy(&ioff, foot + 25, 8); std::memcpy(&isz, foot + 33, 8);
        for (int i = 0; i < 5; ++i) {
            const char* n = reinterpret_cast<const char*>(foot + 61 + 32 * i);
            methods_.emplace_back(n, strnlen(n, 32));
        }
        std::vector<u8> idx;
        if (!ReadAt(h, ioff, isz, enc, idx)) return false;
        size_t o = 0;
        std::string mount;
        if (!FStr(idx, o, mount)) return false;
        s32 count;
        if (!Take(idx, o, count)) return false;
        o += 8; // path hash seed
        s32 has_phi;
        if (!Take(idx, o, has_phi)) return false;
        if (has_phi) o += 8 + 8 + 20;
        s32 has_fdi;
        if (!Take(idx, o, has_fdi) || !has_fdi) return false;
        u64 doff, dsz;
        if (!Take(idx, o, doff) || !Take(idx, o, dsz)) return false;
        o += 20;
        s32 enc_size;
        if (!Take(idx, o, enc_size) || enc_size < 0 || o + size_t(enc_size) > idx.size()) return false;
        encoded_.assign(idx.begin() + o, idx.begin() + o + enc_size);
        std::vector<u8> dir;
        if (!ReadAt(h, doff, dsz, enc, dir)) return false;
        size_t d = 0;
        s32 ndirs;
        if (!Take(dir, d, ndirs)) return false;
        for (s32 i = 0; i < ndirs; ++i) {
            std::string dn;
            s32 nfiles;
            if (!FStr(dir, d, dn) || !Take(dir, d, nfiles)) return false;
            for (s32 j = 0; j < nfiles; ++j) {
                std::string fn;
                s32 at;
                if (!FStr(dir, d, fn) || !Take(dir, d, at)) return false;
                std::string full = dn + fn;
                while (!full.empty() && full[0] == '/') full.erase(0, 1);
                if (at != INT32_MIN) files_[full] = u32(at);
            }
        }
        open_ = true;
        return true;
    }
    bool Has(const std::string& name) {
        std::lock_guard lk(mutex_);
        return files_.count(name) != 0;
    }
    bool Read(const EdenDsmodHostApi& h, const std::string& name, std::vector<u8>& out) {
        std::lock_guard lk(mutex_);
        auto it = files_.find(name);
        if (it == files_.end()) return false;
        size_t r = it->second;
        u32 v;
        if (!Take(encoded_, r, v)) return false;
        u32 bsz = (v & 0x3f) << 11;
        if ((v & 0x3f) == 0x3f && !Take(encoded_, r, bsz)) return false;
        const u32 nblk = v >> 6 & 0xffff, enc = v >> 22 & 1, meth = v >> 23 & 0x3f;
        auto take_n = [&](bool small, u64& x) { if (small) { u32 t; if (!Take(encoded_, r, t)) return false; x = t; return true; } return Take(encoded_, r, x); };
        u64 off, raw, size;
        if (!take_n(v >> 31 & 1, off) || !take_n(v >> 30 & 1, raw)) return false;
        size = raw;
        if (meth && !take_n(v >> 29 & 1, size)) return false;
        u64 cur = 53 + (meth ? 4 + 16ull * nblk : 0);
        std::vector<std::pair<u64, u32>> blocks;
        if (nblk == 1 && !bsz) bsz = u32(raw);
        if (nblk == 1 && !enc) blocks.push_back({cur, u32(size)});
        else
            for (u32 i = 0; i < nblk; ++i) {
                u32 s;
                if (!Take(encoded_, r, s)) return false;
                blocks.push_back({cur, s});
                cur += enc ? (s + 15) & ~15u : s;
            }
        if (raw > MaxRead) return false;   // the whole file too (its blocks are each read through ReadAt)
        if (!meth) return ReadAt(h, off + (blocks.empty() ? 53 : blocks[0].first), size, enc, out);
        if (meth > methods_.size() || methods_[meth - 1] != "Oodle") return false;
        out.assign(size_t(raw) + 64, 0);
        u64 left = raw, at = 0;
        std::vector<u8> blk;
        for (auto& [s, n] : blocks) {
            const u64 k = std::min<u64>(left, bsz);
            if (!ReadAt(h, off + s, n, enc, blk)) return false;
            blk.resize(blk.size() + 64, 0);
            if (Kraken_Decompress(blk.data(), n, out.data() + at, size_t(k)) != int(k)) {
                if (k != n) return false;
                std::memcpy(out.data() + at, blk.data(), size_t(k)); // a block stored as it is
            }
            at += k; left -= k;
        }
        out.resize(size_t(raw));
        return true;
    }

private:
    template <class T> static bool Take(const std::vector<u8>& b, size_t& o, T& v) {
        if (o + sizeof(T) > b.size()) return false;
        std::memcpy(&v, b.data() + o, sizeof(T)); o += sizeof(T);
        return true;
    }
    static bool FStr(const std::vector<u8>& b, size_t& o, std::string& s) {
        s32 n;
        if (!Take(b, o, n)) return false;
        if (n == 0) { s.clear(); return true; }
        if (n > 0) {
            if (o + size_t(n) > b.size()) return false;
            s.assign(reinterpret_cast<const char*>(b.data() + o), size_t(n) - 1); o += size_t(n);
            return true;
        }
        const size_t chars = size_t(-n);
        if (o + chars * 2 > b.size()) return false;
        s.clear();
        for (size_t i = 0; i + 1 < chars; ++i) s += char(b[o + i * 2] < 128 ? b[o + i * 2] : '?');
        o += chars * 2;
        return true;
    }
    // Every read of the pak (the index, the directory, each block) is refused above MaxRead: a damaged pak cannot ask for gigabytes
    static constexpr u64 MaxRead = 64ull << 20;
    bool ReadAt(const EdenDsmodHostApi& h, u64 off, u64 n, bool enc, std::vector<u8>& out) {
        if (enc && !have_key_) return false;
        if (n > MaxRead) return false;
        const u64 want = enc ? (n + 15) & ~u64(15) : n;
        out.resize(size_t(want));
        for (u64 done = 0; done < want;) {
            const size_t chunk = size_t(std::min<u64>(want - done, 8u << 20));
            if (h.read_romfs(h.userdata, path_.c_str(), off + done, out.data() + done, chunk) != chunk) return false;
            done += chunk;
        }
        if (enc) {
            AES_ctx ctx;
            AES_init_ctx(&ctx, key_);
            for (u64 i = 0; i < want; i += 16) AES_ECB_decrypt(&ctx, out.data() + i);
        }
        out.resize(size_t(n));
        return true;
    }
    std::mutex mutex_;
    bool open_{}, have_key_{};
    std::string path_;
    u8 key_[32]{};
    std::vector<std::string> methods_;
    std::vector<u8> encoded_;
    std::unordered_map<std::string, u32> files_;
};

// The largest mip of a cooked BC7 Texture2D's .uexp that is at most `max_w` wide (the inline mips; a texture whose
// first mips live in a .ubulk keeps the smaller ones here)
inline bool DecodeTexture(const std::vector<u8>& uexp, int max_w, Image& img) {
    const char tag[] = "PF_BC7";
    auto it = std::search(uexp.begin(), uexp.end(), tag, tag + 6);
    if (it == uexp.end()) return false;
    size_t p = size_t(it - uexp.begin()) + 7 + 8; // the name and its NUL, the first-mip index, the mip count
    while (p + 4 < uexp.size()) {
        int w = -1;
        size_t size = 0;
        for (int s = 13; s >= 0; --s) {
            const int ww = 1 << s;
            const size_t sz = size_t((ww + 3) / 4) * size_t((ww + 3) / 4) * 16;
            const size_t q = p + 4 + sz;
            if (q + 12 > uexp.size()) continue;
            u32 dims[3];
            std::memcpy(dims, uexp.data() + q, 12);
            if (dims[0] == u32(ww) && dims[1] == u32(ww) && dims[2] == 1) { w = ww; size = sz; break; }
        }
        if (w < 0) return false;
        if (w <= max_w) {
            img.w = img.h = w;
            img.rgba.assign(size_t(w) * w * 4, 0);
            const u8* src = uexp.data() + p + 4;
            for (int by = 0; by < (w + 3) / 4; ++by)
                for (int bx = 0; bx < (w + 3) / 4; ++bx) {
                    u8 block[4 * 4 * 4];
                    bcdec_bc7(src, block, 16);
                    src += 16;
                    for (int y = 0; y < 4 && by * 4 + y < w; ++y)
                        std::memcpy(&img.rgba[(size_t(by * 4 + y) * w + bx * 4) * 4], block + y * 16, size_t(std::min(4, w - bx * 4)) * 4);
                }
            return true;
        }
        p += 4 + size + 12;
    }
    return false;
}

// The first inline mip of a cooked BC7 Texture2D of any power-of-two shape (the title art: 2048 x 1024, one mip)
inline bool DecodeTextureAny(const std::vector<u8>& uexp, Image& img) {
    const char tag[] = "PF_BC7";
    auto it = std::search(uexp.begin(), uexp.end(), tag, tag + 6);
    if (it == uexp.end()) return false;
    const size_t p = size_t(it - uexp.begin()) + 7 + 8;
    for (int sw = 12; sw >= 2; --sw)
        for (int sh = 12; sh >= 2; --sh) {
            const int w = 1 << sw, h = 1 << sh;
            const size_t sz = size_t(w / 4) * size_t(h / 4) * 16, q = p + 4 + sz;
            if (q + 12 > uexp.size()) continue;
            u32 dims[3];
            std::memcpy(dims, uexp.data() + q, 12);
            if (dims[0] != u32(w) || dims[1] != u32(h) || dims[2] != 1) continue;
            img.w = w; img.h = h;
            img.rgba.assign(size_t(w) * h * 4, 0);
            const u8* src = uexp.data() + p + 4;
            for (int by = 0; by < h / 4; ++by)
                for (int bx = 0; bx < w / 4; ++bx) {
                    u8 block[64];
                    bcdec_bc7(src, block, 16);
                    src += 16;
                    for (int y = 0; y < 4; ++y) std::memcpy(&img.rgba[(size_t(by * 4 + y) * w + bx * 4) * 4], block + y * 16, 16);
                }
            return true;
        }
    return false;
}

// Scale src into a dst x dst square (bilinear)
inline Image Scaled(const Image& s, int dw, int dh) {
    Image d;
    d.w = dw; d.h = dh;
    d.rgba.assign(size_t(dw) * dh * 4, 0);
    for (int y = 0; y < dh; ++y)
        for (int x = 0; x < dw; ++x) {
            const float fx = (x + 0.5f) * s.w / dw - 0.5f, fy = (y + 0.5f) * s.h / dh - 0.5f;
            const int x0 = std::clamp(int(fx), 0, s.w - 1), y0 = std::clamp(int(fy), 0, s.h - 1);
            const int x1 = std::min(x0 + 1, s.w - 1), y1 = std::min(y0 + 1, s.h - 1);
            const float ax = std::clamp(fx - x0, 0.f, 1.f), ay = std::clamp(fy - y0, 0.f, 1.f);
            for (int c = 0; c < 4; ++c) {
                auto px = [&](int xx, int yy) { return float(s.rgba[(size_t(yy) * s.w + xx) * 4 + c]); };
                const float v = (px(x0, y0) * (1 - ax) + px(x1, y0) * ax) * (1 - ay) + (px(x0, y1) * (1 - ax) + px(x1, y1) * ax) * ay;
                d.rgba[(size_t(y) * dw + x) * 4 + c] = u8(std::clamp(v + 0.5f, 0.f, 255.f));
            }
        }
    return d;
}
} // namespace cw
