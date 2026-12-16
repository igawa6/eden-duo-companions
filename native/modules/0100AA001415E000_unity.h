// SPDX-FileCopyrightText: Copyright 2026 blocker-3
// SPDX-License-Identifier: GPL-3.0-or-later

// FINAL FANTASY VI (Pixel Remaster): just enough of Unity's asset bundle format to take one Texture2D out of the
// game's own romfs at run time, so the companion package carries no game art. Unity 2020.3 on Switch:
//   * UnityFS bundle (format 6..8): big-endian header, block info (LZ4 / LZ4HC or stored), data blocks; the block
//     info lists the storage blocks and the file nodes (offset, size, path) in the joined, decompressed data.
//   * Serialized file (format 17..22): header, metadata (Unity version, platform, type table, object table), objects.
//   * Texture2D (class 28), Unity 2019.3 .. 2020.3 field order, without a type tree.
// Every reader is bounded: a short or malformed file gives false, never a read past the end.

#pragma once

#include <cstdint>
#include <cstring>
#include <functional>
#include <string>
#include <vector>

namespace ff6_unity {

// LZ4 block format (no frame): sequences of literals and back references.
inline bool Lz4Block(const uint8_t* src, size_t n, uint8_t* dst, size_t cap) {
    size_t i = 0, o = 0;
    while (i < n) {
        const uint8_t token = src[i++];
        size_t lit = token >> 4;
        if (lit == 15) {
            uint8_t b;
            do {
                if (i >= n) return false;
                b = src[i++];
                lit += b;
            } while (b == 255);
        }
        if (lit > n - i || lit > cap - o) return false;
        memcpy(dst + o, src + i, lit);
        i += lit, o += lit;
        if (i == n) break;  // the last sequence has literals only
        if (n - i < 2) return false;
        const size_t off = src[i] | (src[i + 1] << 8);
        i += 2;
        if (off == 0 || off > o) return false;
        size_t len = token & 15;
        if (len == 15) {
            uint8_t b;
            do {
                if (i >= n) return false;
                b = src[i++];
                len += b;
            } while (b == 255);
        }
        len += 4;
        if (len > cap - o) return false;
        for (size_t k = 0; k < len; ++k, ++o) dst[o] = dst[o - off];  // may overlap
    }
    return o == cap;
}

// A bounded cursor over bytes, either endianness.
struct Cursor {
    const uint8_t* d = nullptr;
    size_t n = 0, p = 0;
    bool big = false;
    bool ok = true;

    bool Need(size_t k) {
        if (!ok || k > n - p) ok = false;
        return ok;
    }
    uint64_t Uint(size_t k) {
        if (!Need(k)) return 0;
        uint64_t v = 0;
        for (size_t i = 0; i < k; ++i) v |= uint64_t{d[p + (big ? k - 1 - i : i)]} << (8 * i);
        p += k;
        return v;
    }
    uint8_t U8() { return static_cast<uint8_t>(Uint(1)); }
    uint16_t U16() { return static_cast<uint16_t>(Uint(2)); }
    uint32_t U32() { return static_cast<uint32_t>(Uint(4)); }
    int32_t I32() { return static_cast<int32_t>(Uint(4)); }
    uint64_t U64() { return Uint(8); }
    void Skip(size_t k) {
        if (Need(k)) p += k;
    }
    void Align(size_t a) {
        const size_t q = (p + a - 1) / a * a;
        if (q > n) ok = false;
        else p = q;
    }
    std::string CStr() {
        const void* e = ok && p < n ? memchr(d + p, 0, n - p) : nullptr;
        if (!e) {
            ok = false;
            return {};
        }
        std::string s(reinterpret_cast<const char*>(d + p), static_cast<const uint8_t*>(e) - (d + p));
        p += s.size() + 1;
        return s;
    }
    // Unity's aligned string / byte array: i32 length, bytes, align 4.
    bool Bytes(const uint8_t*& at, size_t& len) {
        const int32_t k = I32();
        if (k < 0 || !Need(static_cast<size_t>(k))) return ok = false;
        at = d + p, len = static_cast<size_t>(k);
        p += len;
        Align(4);
        return ok;
    }
    std::string AlignedString() {
        const uint8_t* at = nullptr;
        size_t len = 0;
        if (!Bytes(at, len)) return {};
        return std::string(reinterpret_cast<const char*>(at), len);
    }
};

// Random access to a file: read(offset, out, size) returns the bytes read.
using ReadAt = std::function<size_t(uint64_t, void*, size_t)>;

struct Node {
    uint64_t offset = 0, size = 0;
    std::string path;
};

// A UnityFS bundle: its nodes and the whole decompressed data (bundles here are a few MiB at most).
struct Bundle {
    std::vector<Node> nodes;
    std::vector<uint8_t> data;
};

inline bool Decompress(const uint8_t* src, size_t n, uint8_t* dst, size_t cap, uint32_t kind) {
    if (kind == 0) {
        if (n != cap) return false;
        memcpy(dst, src, n);
        return true;
    }
    if (kind == 2 || kind == 3) return Lz4Block(src, n, dst, cap);
    return false;  // LZMA (1) is not used by these bundles
}

inline bool ReadBundle(uint64_t file_size, const ReadAt& read, Bundle& out, size_t max_data = 64u << 20) {
    uint8_t head[256] = {};
    const size_t hn = read(0, head, file_size < sizeof(head) ? static_cast<size_t>(file_size) : sizeof(head));
    Cursor c{head, hn, 0, true};
    if (c.CStr() != "UnityFS") return false;
    const uint32_t format = c.U32();
    c.CStr();  // "5.x.x"
    c.CStr();  // engine version
    const uint64_t total = c.U64();
    const uint32_t info_c = c.U32(), info_u = c.U32(), flags = c.U32();
    if (!c.ok || format < 6 || format > 8 || total > file_size || info_c > (1u << 20) || info_u > (4u << 20)) return false;
    if (format >= 7) c.Align(16);  // the header is padded to 16 from 2019.4
    uint64_t at = c.p;
    uint64_t info_at = (flags & 0x80) ? file_size - info_c : at;  // block info at the end of the file, or after the header
    if (!(flags & 0x80)) at += info_c;
    if (flags & 0x200) at = (at + 15) / 16 * 16;  // BlockInfoNeedPaddingAtStart
    std::vector<uint8_t> raw(info_c), info(info_u);
    if (read(info_at, raw.data(), info_c) != info_c || !Decompress(raw.data(), info_c, info.data(), info_u, flags & 0x3F))
        return false;
    Cursor b{info.data(), info.size(), 0, true};
    b.Skip(16);  // uncompressed data hash
    const uint32_t blocks = b.U32();
    if (!b.ok || blocks > 4096) return false;
    struct Block {
        uint32_t u, c;
        uint16_t flags;
    };
    std::vector<Block> list(blocks);
    uint64_t sum = 0;
    for (auto& k : list) {
        k.u = b.U32(), k.c = b.U32(), k.flags = b.U16();
        sum += k.u;
    }
    const uint32_t nodes = b.U32();
    if (!b.ok || sum > max_data || nodes > 256) return false;
    out.nodes.clear();
    for (uint32_t i = 0; i < nodes; ++i) {
        Node nd;
        nd.offset = b.U64(), nd.size = b.U64();
        b.U32();  // flags
        nd.path = b.CStr();
        if (!b.ok || nd.offset > sum || nd.size > sum - nd.offset) return false;
        out.nodes.push_back(std::move(nd));
    }
    out.data.assign(static_cast<size_t>(sum), 0);
    size_t o = 0;
    for (const auto& k : list) {
        if (at + k.c > file_size) return false;  // before the resize: a damaged entry must not ask for gigabytes
        raw.resize(k.c);
        if (read(at, raw.data(), k.c) != k.c ||
            !Decompress(raw.data(), k.c, out.data.data() + o, k.u, k.flags & 0x3F))
            return false;
        at += k.c, o += k.u;
    }
    return true;
}

struct Object {
    int64_t path_id = 0;
    uint64_t start = 0, size = 0;  // in the serialized file
    int32_t class_id = 0;
};

struct Serialized {
    uint32_t format = 0;
    std::string unity;
    bool big = false;
    std::vector<Object> objects;
};

// The object table of a serialized file (format 17..22). Type trees are skipped: the texture's layout is known.
inline bool ReadSerialized(const uint8_t* d, size_t n, Serialized& s) {
    Cursor c{d, n, 0, true};
    c.U32();  // metadata size (pre-22)
    c.U32();  // file size (pre-22)
    s.format = c.U32();
    uint64_t data_at = c.U32();
    if (!c.ok || s.format < 17 || s.format > 22) return false;
    s.big = c.U8() != 0;
    c.Skip(3);
    if (s.format >= 22) {
        c.U32();  // metadata size
        c.U64();  // file size
        data_at = c.U64();
        c.U64();
    }
    c.big = s.big;
    s.unity = c.CStr();
    c.I32();  // target platform
    const bool trees = c.U8() != 0;
    const int32_t types = c.I32();
    if (!c.ok || types < 0 || types > 4096) return false;
    std::vector<int32_t> type_class(static_cast<size_t>(types));
    for (auto& cls : type_class) {
        cls = c.I32();
        c.U8();   // stripped
        c.U16();  // script type index
        if (cls == 114) c.Skip(16);  // script ID
        c.Skip(16);                  // old type hash
        if (trees) {
            const int32_t nodes = c.I32(), strings = c.I32();
            if (nodes < 0 || strings < 0) return false;
            c.Skip(static_cast<size_t>(nodes) * (s.format >= 19 ? 32 : 24) + static_cast<size_t>(strings));
            if (s.format >= 21) {
                const int32_t deps = c.I32();
                if (deps < 0) return false;
                c.Skip(static_cast<size_t>(deps) * 4);
            }
        }
        if (!c.ok) return false;
    }
    const int32_t count = c.I32();
    if (!c.ok || count < 0 || count > 1 << 20) return false;
    s.objects.clear();
    for (int32_t i = 0; i < count; ++i) {
        c.Align(4);
        Object o;
        o.path_id = static_cast<int64_t>(c.U64());
        o.start = s.format >= 22 ? c.U64() : c.U32();
        o.size = c.U32();
        const int32_t t = c.I32();
        if (!c.ok || t < 0 || t >= types) return false;
        o.class_id = type_class[static_cast<size_t>(t)];
        o.start += data_at;
        if (o.start > n || o.size > n - o.start) return false;
        s.objects.push_back(o);
    }
    return true;
}

// The fields of a Texture2D (class 28) that locate and describe its pixels (Unity 2020.3 layout).
struct Texture {
    std::string name;
    int32_t width = 0, height = 0, format = 0, mips = 0;
    uint32_t block_height_log2 = 0;  // Switch block-linear swizzle: m_PlatformBlob[2] = log2 of the block height in GOBs
    bool swizzled = false;
    const uint8_t* inline_data = nullptr;
    size_t inline_size = 0;
    uint64_t stream_offset = 0;
    uint32_t stream_size = 0;
    std::string stream_path;  // "archive:/CAB-.../CAB-....resS"
};

inline bool ReadTexture(const uint8_t* d, size_t n, bool big, Texture& t) {
    Cursor c{d, n, 0, big};
    t.name = c.AlignedString();
    c.I32();  // m_ForcedFallbackFormat
    c.Skip(2);  // m_DownscaleFallback, m_IsAlphaChannelOptional
    c.Align(4);
    t.width = c.I32(), t.height = c.I32();
    c.I32();  // m_CompleteImageSize
    c.I32();  // m_MipsStripped
    t.format = c.I32(), t.mips = c.I32();
    c.Skip(4);  // m_IsReadable, m_IsPreProcessed, m_IgnoreMasterTextureLimit, m_StreamingMipmaps
    c.Align(4);
    c.Skip(12);  // m_StreamingMipmapsPriority, m_ImageCount, m_TextureDimension
    c.Skip(24);  // m_TextureSettings
    c.Skip(8);   // m_LightmapFormat, m_ColorSpace
    const uint8_t* blob = nullptr;
    size_t blob_n = 0;
    if (!c.Bytes(blob, blob_n)) return false;
    t.swizzled = blob_n >= 12;
    if (t.swizzled) {
        Cursor b{blob, blob_n, 0, big};
        b.U32();
        b.U32();
        t.block_height_log2 = b.U32();
    }
    if (!c.Bytes(t.inline_data, t.inline_size)) return false;
    t.stream_offset = c.U64();
    t.stream_size = c.U32();
    t.stream_path = c.AlignedString();
    return c.ok && t.width > 0 && t.height > 0 && t.width <= 4096 && t.height <= 4096 && t.block_height_log2 <= 5;
}

// The byte offset of element (x bytes, y rows) in a Tegra block-linear surface: GOBs of 64 bytes x 8 rows,
// stacked 2^block_height_log2 GOBs high into blocks laid out left to right, then down.
inline size_t BlockLinear(size_t x, size_t y, size_t gobs_per_row, uint32_t block_height_log2) {
    const size_t bh = size_t{1} << block_height_log2;
    return (y / (8 * bh)) * bh * gobs_per_row * 512 + (x / 64) * bh * 512 + ((y % (8 * bh)) / 8) * 512 +
           ((x % 64) / 32) * 256 + ((y % 8) / 2) * 64 + ((x % 32) / 16) * 32 + (y % 2) * 16 + (x % 16);
}

// One BC3 (DXT5) block into a 4x4 RGBA patch at `out` (row pitch `pitch` bytes).
inline void DecodeBc3Block(const uint8_t* b, uint8_t* out, size_t pitch) {
    uint8_t a[8];
    a[0] = b[0], a[1] = b[1];
    for (int i = 2; i < 8; ++i) {
        if (a[0] > a[1]) a[i] = static_cast<uint8_t>(((8 - i) * a[0] + (i - 1) * a[1]) / 7);
        else if (i < 6) a[i] = static_cast<uint8_t>(((6 - i) * a[0] + (i - 1) * a[1]) / 5);
        else a[i] = i == 6 ? 0 : 255;
    }
    uint64_t ai = 0;
    for (int i = 0; i < 6; ++i) ai |= uint64_t{b[2 + i]} << (8 * i);
    const uint16_t c0 = static_cast<uint16_t>(b[8] | b[9] << 8), c1 = static_cast<uint16_t>(b[10] | b[11] << 8);
    uint8_t c[4][3];
    const auto rgb = [](uint16_t v, uint8_t* o) {
        o[0] = static_cast<uint8_t>((v >> 11) * 255 / 31);
        o[1] = static_cast<uint8_t>(((v >> 5) & 63) * 255 / 63);
        o[2] = static_cast<uint8_t>((v & 31) * 255 / 31);
    };
    rgb(c0, c[0]);
    rgb(c1, c[1]);
    for (int k = 0; k < 3; ++k) {  // BC3 colour always uses the four-colour mode
        c[2][k] = static_cast<uint8_t>((2 * c[0][k] + c[1][k]) / 3);
        c[3][k] = static_cast<uint8_t>((c[0][k] + 2 * c[1][k]) / 3);
    }
    const uint32_t ci = b[12] | b[13] << 8 | b[14] << 16 | static_cast<uint32_t>(b[15]) << 24;
    for (int y = 0; y < 4; ++y) {
        for (int x = 0; x < 4; ++x) {
            const int i = y * 4 + x;
            uint8_t* p = out + y * pitch + x * 4;
            const uint8_t* col = c[(ci >> (2 * i)) & 3];
            p[0] = col[0], p[1] = col[1], p[2] = col[2];
            p[3] = a[(ai >> (3 * i)) & 7];
        }
    }
}

constexpr int32_t kFormatDxt5 = 12;

// A BC3 texture's top mip to RGBA8, rows top-down (Unity stores them bottom-up).
inline bool DecodeBc3(const Texture& t, const uint8_t* data, size_t n, std::vector<uint8_t>& rgba) {
    if (t.format != kFormatDxt5) return false;
    const size_t bw = (static_cast<size_t>(t.width) + 3) / 4, bh = (static_cast<size_t>(t.height) + 3) / 4;
    const size_t gobs = (bw * 16 + 63) / 64;
    const size_t rows = t.swizzled ? (bh + (8u << t.block_height_log2) - 1) / (8u << t.block_height_log2) * (8u << t.block_height_log2) : bh;
    const size_t need = t.swizzled ? rows * gobs * 64 : bw * bh * 16;
    if (n < need) return false;
    const size_t pw = bw * 4, ph = bh * 4, pitch = pw * 4;
    std::vector<uint8_t> full(pitch * ph);
    for (size_t by = 0; by < bh; ++by)
        for (size_t bx = 0; bx < bw; ++bx) {
            const size_t at = t.swizzled ? BlockLinear(bx * 16, by, gobs, t.block_height_log2) : (by * bw + bx) * 16;
            DecodeBc3Block(data + at, full.data() + by * 4 * pitch + bx * 16, pitch);
        }
    const size_t w = static_cast<size_t>(t.width), h = static_cast<size_t>(t.height);
    rgba.assign(w * h * 4, 0);
    for (size_t y = 0; y < h; ++y) memcpy(rgba.data() + y * w * 4, full.data() + (h - 1 - y) * pitch, w * 4);
    return true;
}

// The first Texture2D of a bundle, decoded; its pixels come from its .resS node (or inline).
inline bool BundleTexture(const Bundle& b, Texture& t, std::vector<uint8_t>& rgba) {
    for (const auto& nd : b.nodes) {
        Serialized s;
        if (nd.path.size() >= 5 && nd.path.compare(nd.path.size() - 5, 5, ".resS") == 0) continue;
        const uint8_t* file = b.data.data() + nd.offset;
        if (!ReadSerialized(file, static_cast<size_t>(nd.size), s)) continue;
        for (const auto& o : s.objects) {
            if (o.class_id != 28 || !ReadTexture(file + o.start, static_cast<size_t>(o.size), s.big, t)) continue;
            if (t.inline_size) return DecodeBc3(t, t.inline_data, t.inline_size, rgba);
            const size_t slash = t.stream_path.rfind('/');
            const std::string res = slash == std::string::npos ? t.stream_path : t.stream_path.substr(slash + 1);
            for (const auto& r : b.nodes) {
                if (r.path != res || t.stream_offset > r.size || t.stream_size > r.size - t.stream_offset) continue;
                return DecodeBc3(t, b.data.data() + r.offset + t.stream_offset, t.stream_size, rgba);
            }
            return false;
        }
    }
    return false;
}

// The opaque columns of an RGBA picture (alpha >= 128 anywhere in the column), cut out with alpha forced to 255.
inline bool CropOpaqueColumns(const std::vector<uint8_t>& rgba, uint32_t w, uint32_t h, std::vector<uint8_t>& out,
                              uint32_t& ow) {
    uint32_t x0 = w, x1 = 0;
    for (uint32_t y = 0; y < h; ++y)
        for (uint32_t x = 0; x < w; ++x)
            if (rgba[(size_t{y} * w + x) * 4 + 3] >= 128) x0 = x < x0 ? x : x0, x1 = x > x1 ? x : x1;
    if (x0 > x1) return false;
    ow = x1 - x0 + 1;
    out.resize(size_t{ow} * h * 4);
    for (uint32_t y = 0; y < h; ++y) {
        memcpy(out.data() + size_t{y} * ow * 4, rgba.data() + (size_t{y} * w + x0) * 4, size_t{ow} * 4);
        for (uint32_t x = 0; x < ow; ++x) out[(size_t{y} * ow + x) * 4 + 3] = 255;
    }
    return true;
}

} // namespace ff6_unity
