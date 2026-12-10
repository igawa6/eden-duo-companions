// SPDX-FileCopyrightText: Copyright 2026 blocker-3
// SPDX-License-Identifier: GPL-3.0-or-later
#include "fli_font.h"
#include "fli_art.h"

#include <algorithm>
#include <cmath>
#include <cstring>

#if defined(__clang__)
#pragma clang fp contract(off)
#endif
#define STBTT_STATIC
#define STB_TRUETYPE_IMPLEMENTATION
#if defined(__GNUC__) // GCC and clang: stb_truetype's own warnings (unused static functions, compares, casts) stay out of -Werror
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wunused-function"
#pragma GCC diagnostic ignored "-Wunused-parameter"
#pragma GCC diagnostic ignored "-Wsign-compare"
#pragma GCC diagnostic ignored "-Wconversion"
#pragma GCC diagnostic ignored "-Wshadow"
#pragma GCC diagnostic ignored "-Wimplicit-fallthrough"
#pragma GCC diagnostic ignored "-Wmissing-field-initializers"
#pragma GCC diagnostic ignored "-Wcast-qual"
#endif
#include "third_party/stb_truetype.h"
#if defined(__GNUC__)
#pragma GCC diagnostic pop
#endif

// third_party/ooz (Kraken, Mermaid, Selkie, Leviathan); writes up to 64 bytes past dst_len
int Kraken_Decompress(const std::uint8_t* src, std::size_t src_len, std::uint8_t* dst, std::size_t dst_len);

namespace FliFont {
namespace {
using u8 = std::uint8_t;
using u32 = std::uint32_t;
using u64 = std::uint64_t;

constexpr std::size_t kOodleSlack = 64;
constexpr std::uint32_t kPakMagic = 0x5A6F12E1u;
constexpr const char* kRodin = "Game/Content/menu/_test/font/FOT-RodinNTLGPro-DB.ufont";
constexpr const char* kRobotoBold = "Engine/Content/EngineFonts/Faces/RobotoBold.ufont";
constexpr const char* kRobotoRegular = "Engine/Content/EngineFonts/Faces/RobotoRegular.ufont";

u32 Le32(const u8* p) {
    return p[0] | p[1] << 8 | p[2] << 16 | static_cast<u32>(p[3]) << 24;
}
u64 Le64(const u8* p) {
    return Le32(p) | static_cast<u64>(Le32(p + 4)) << 32;
}

// A little-endian cursor that fails closed.
struct Cur {
    const u8* p;
    std::size_t n, at{};
    bool ok{true};
    const u8* Take(std::size_t k) {
        if (!ok || k > n - at)
            return ok = false, nullptr;
        const u8* r = p + at;
        at += k;
        return r;
    }
    u32 U32() {
        const u8* r = Take(4);
        return r ? Le32(r) : 0;
    }
    u64 U64() {
        const u8* r = Take(8);
        return r ? Le64(r) : 0;
    }
    std::string FStr() {
        const auto len = static_cast<std::int32_t>(U32());
        std::string s;
        if (len > 0) {
            if (const u8* r = Take(static_cast<std::size_t>(len)))
                s.assign(reinterpret_cast<const char*>(r), static_cast<std::size_t>(len) - 1);
        } else if (len < 0) {
            if (len < -4096) {
                ok = false;
                return s;
            }
            if (const u8* r = Take(static_cast<std::size_t>(-len) * 2))
                for (int i = 0; i < -len - 1; ++i)
                    s += r[2 * i + 1] ? '?' : static_cast<char>(r[2 * i]);
        }
        return s;
    }
};

bool ReadAll(const FliIo::FileReader& rd, const std::string& file, u64 off, std::size_t n, std::vector<u8>& out) {
    out.resize(n);
    return n == 0 || rd(file, off, out.data(), n) == n;
}

} // namespace

bool Pak::Open(FliIo::FileReader reader, const std::string& pak_path) {
    read = std::move(reader);
    path = pak_path;
    files.clear();
    methods.clear();
    const std::size_t size = read(path, 0, nullptr, 0);
    constexpr std::size_t kTail = 0xE1;
    if (size < kTail)
        return false;
    std::vector<u8> t;
    if (!ReadAll(read, path, size - kTail, kTail, t))
        return false;
    // the magic sits 0xCC (UE 4.27, five 32-byte method names) or 0xC8 bytes from the end of a v11 footer
    std::size_t m = 0;
    for (std::size_t back : {std::size_t{0xCC}, std::size_t{0xC8}})
        if (!m && Le32(&t[kTail - back]) == kPakMagic && Le32(&t[kTail - back + 4]) == 11)
            m = kTail - back;
    if (!m)
        return false;
    const bool encrypted = t[m - 1] != 0;
    const u64 index_off = Le64(&t[m + 8]), index_size = Le64(&t[m + 16]);
    for (std::size_t at = m + 44; at + 32 <= kTail && methods.size() < 5; at += 32)
        methods.emplace_back(reinterpret_cast<const char*>(&t[at]), strnlen(reinterpret_cast<const char*>(&t[at]), 32));
    if (encrypted || index_size == 0 || index_size > (64u << 20) || index_off > size || index_size > size - index_off)
        return false;
    std::vector<u8> idx;
    if (!ReadAll(read, path, index_off, static_cast<std::size_t>(index_size), idx))
        return false;
    Cur c{idx.data(), idx.size()};
    c.FStr(); // mount point ("../../../")
    c.U32();  // file count
    c.U64();  // path hash seed
    if (c.U32()) { // path hash index: offset, size, hash
        c.U64();
        c.U64();
        c.Take(20);
    }
    if (!c.U32()) // no full directory index
        return false;
    const u64 dir_off = c.U64(), dir_size = c.U64();
    c.Take(20);
    const u32 enc_size = c.U32();
    const u8* enc = c.Take(enc_size);
    if (!c.ok || !enc || dir_off > size || dir_size > size - dir_off || dir_size > (64u << 20))
        return false;
    encoded.assign(enc, enc + enc_size);
    std::vector<u8> dir;
    if (!ReadAll(read, path, dir_off, static_cast<std::size_t>(dir_size), dir))
        return false;
    Cur d{dir.data(), dir.size()};
    const u32 nd = d.U32();
    for (u32 i = 0; i < nd && d.ok; ++i) {
        std::string dn = d.FStr();
        const u32 nf = d.U32();
        for (u32 k = 0; k < nf && d.ok; ++k) {
            std::string fn = d.FStr();
            const u32 at = d.U32();
            if (d.ok) {
                std::string full = dn + fn;
                while (!full.empty() && full[0] == '/')
                    full.erase(0, 1);
                files.emplace(std::move(full), at);
            }
        }
    }
    return d.ok && !files.empty();
}

bool Pak::ReadFile(std::string_view name, std::vector<u8>& out) const {
    const auto it = files.find(std::string{name});
    if (it == files.end() || it->second + 4 > encoded.size())
        return false;
    Cur e{encoded.data(), encoded.size(), it->second};
    const u32 v = e.U32();
    u32 block_size = (v & 0x3F) << 11;
    if ((v & 0x3F) == 0x3F)
        block_size = e.U32();
    const u32 nblocks = v >> 6 & 0xFFFF, method = v >> 23 & 0x3F;
    if (v >> 22 & 1) // encrypted
        return false;
    const u64 off = v >> 31 & 1 ? e.U32() : e.U64();
    const u64 raw = v >> 30 & 1 ? e.U32() : e.U64();
    const u64 stored = method ? (v >> 29 & 1 ? e.U32() : e.U64()) : raw;
    if (!e.ok || raw > (64u << 20))
        return false;
    // the entry's own header repeats the record (53 bytes) and, when compressed, a block table (4 + 16 per block)
    u64 cur = 53 + (method ? 4 + 16 * u64{nblocks} : 0);
    if (nblocks == 1 && !block_size)
        block_size = static_cast<u32>(raw);
    if (!method) {
        out.resize(static_cast<std::size_t>(raw));
        return read(path, off + cur, out.data(), out.size()) == out.size();
    }
    if (method > methods.size() || methods[method - 1].substr(0, 5) != "Oodle" || block_size == 0)
        return false;
    out.clear();
    out.reserve(static_cast<std::size_t>(raw));
    std::vector<u8> packed, plain;
    u64 left = raw;
    for (u32 b = 0; b < nblocks; ++b) {
        const u32 z = nblocks == 1 ? static_cast<u32>(stored) : e.U32();
        if (!e.ok || z > (4u << 20))
            return false;
        const u32 n = static_cast<u32>(std::min<u64>(left, block_size));
        packed.resize(z);
        if (!ReadAll(read, path, off + cur, z, packed))
            return false;
        plain.resize(n + kOodleSlack);
        if (Kraken_Decompress(packed.data(), packed.size(), plain.data(), n) != static_cast<int>(n))
            return false;
        out.insert(out.end(), plain.begin(), plain.begin() + n);
        left -= n;
        cur += z;
    }
    return left == 0;
}

std::pair<const u8*, std::size_t> FontBytes(const std::vector<u8>& blob) {
    // plain OpenType/CFF ("OTTO"), TrueType (00 01 00 00) or "true"; tolerate a short header in front
    for (std::size_t at = 0; at < 64 && at + 12 < blob.size(); ++at) {
        const u8* p = &blob[at];
        const bool otto = std::memcmp(p, "OTTO", 4) == 0, ttf = (p[0] == 0 && p[1] == 1 && p[2] == 0 && p[3] == 0) ||std::memcmp(p, "true", 4) == 0;
        if (otto || ttf) {
            const unsigned tables = p[4] << 8 | p[5];
            if (tables >= 4 && tables < 64)
                return {p, blob.size() - at};
        }
    }
    return {nullptr, 0};
}

bool Rasterise(const std::vector<u8>& blob, int cap, Atlas& out) {
    const auto [data, size] = FontBytes(blob);
    (void)size;
    if (!data || cap < 4)
        return false;
    stbtt_fontinfo f;
    if (!stbtt_InitFont(&f, data, stbtt_GetFontOffsetForIndex(data, 0)))
        return false;
    int bx0, by0, bx1, by1;
    if (!stbtt_GetCodepointBox(&f, 'H', &bx0, &by0, &bx1, &by1) || by1 <= 0)
        return false;
    const float scale = static_cast<float>(cap) / static_cast<float>(by1); // cap height == `cap` pixels
    struct Range {
        u32 lo, hi;
    };
    static const Range ranges[] = {
        {0x20, 0x7E},     // ASCII
        {0xA0, 0xFF},     // Latin-1
        {0x100, 0x17F},   // Latin Extended-A
        {0x2010, 0x2027}, // dashes, quotes, bullet, ellipsis
        {0x2030, 0x203A}, // per mille ... single angle quotes
        {0x20AC, 0x20AC}, // euro
        {0x2122, 0x2122}, // trade mark
        {0x2190, 0x2193}, // arrows
        {0x25A0, 0x25CF}, // geometric shapes
        {0x2605, 0x2606}, // stars
        {0x266A, 0x266B}, // notes
    };
    struct Item {
        u32 cp;
        int x0, y0, x1, y1;
        int adv;
        std::vector<u8> bmp;
    };
    std::vector<Item> items;
    for (const Range& r : ranges)
        for (u32 cp = r.lo; cp <= r.hi; ++cp) {
            if (!stbtt_FindGlyphIndex(&f, static_cast<int>(cp)))
                continue;
            Item it{cp, 0, 0, 0, 0, 0, {}};
            int adv = 0, lsb = 0;
            stbtt_GetCodepointHMetrics(&f, static_cast<int>(cp), &adv, &lsb);
            it.adv = static_cast<int>(std::lround(static_cast<float>(adv) * scale));
            stbtt_GetCodepointBitmapBox(&f, static_cast<int>(cp), scale, scale, &it.x0, &it.y0, &it.x1, &it.y1);
            const int w = it.x1 - it.x0, h = it.y1 - it.y0;
            if (w > 0 && h > 0 && w < 256 && h < 256) {
                it.bmp.assign(static_cast<std::size_t>(w) * h, 0);
                stbtt_MakeCodepointBitmap(&f, it.bmp.data(), w, h, w, scale, scale, static_cast<int>(cp));
            } else {
                it.x1 = it.x0, it.y1 = it.y0;
            }
            items.push_back(std::move(it));
        }
    if (items.size() < 90) // not a Latin font
        return false;
    out = Atlas{};
    out.line_height = static_cast<u32>(cap);
    out.pixel_size = static_cast<int>(std::lround(scale / stbtt_ScaleForMappingEmToPixels(&f, 1.0f))); // em pixels
    for (u32 cp = 0xE000; cp <= 0xF8FF; ++cp)
        if (stbtt_FindGlyphIndex(&f, static_cast<int>(cp)))
            out.pua.push_back(cp);
    const u32 last = items.back().cp;
    out.glyphs.assign(last - kFirstCodepoint + 1, Glyph{0, 0, 0, 0, 0, 0, static_cast<std::uint16_t>(cap / 2)});
    // shelf packing, two pixels apart, never across a page boundary
    constexpr int kPad = 2;
    int px = kPad, py = kPad, row_h = 0;
    u32 page = 0;
    out.pages.emplace_back(std::size_t{kPageW} * kPageH, 0);
    for (Item& it : items) {
        const int w = it.x1 - it.x0, h = it.y1 - it.y0;
        Glyph& g = out.glyphs[it.cp - kFirstCodepoint];
        g.advance = static_cast<std::uint16_t>(std::max(0, it.adv));
        out.present.push_back(it.cp);
        if (w <= 0 || h <= 0)
            continue;
        if (px + w + kPad > static_cast<int>(kPageW)) {
            px = kPad;
            py += row_h + kPad;
            row_h = 0;
        }
        if (py + h + kPad > static_cast<int>(kPageH)) {
            ++page;
            out.pages.emplace_back(std::size_t{kPageW} * kPageH, 0);
            px = kPad, py = kPad, row_h = 0;
        }
        std::vector<u8>& pg = out.pages[page];
        for (int y = 0; y < h; ++y)
            std::memcpy(&pg[static_cast<std::size_t>(py + y) * kPageW + px], &it.bmp[static_cast<std::size_t>(y) * w], static_cast<std::size_t>(w));
        g.x = static_cast<std::uint16_t>(px);
        g.y = static_cast<std::uint16_t>(page * kPageH + py);
        g.w = static_cast<std::uint16_t>(w);
        g.h = static_cast<std::uint16_t>(h);
        g.bearing_x = static_cast<std::int16_t>(it.x0);
        g.bearing_y = static_cast<std::int16_t>(-it.y0); // stb: y0 is negative above the baseline
        px += w + kPad;
        row_h = std::max(row_h, h);
    }
    return page < 60;
}

void PageRgba(const Atlas& a, u32 page, std::vector<u8>& rgba) {
    rgba.assign(std::size_t{kPageW} * kPageH * 4, 255);
    if (page >= a.pages.size())
        return;
    const std::vector<u8>& src = a.pages[page];
    for (std::size_t i = 0; i < src.size(); ++i)
        rgba[i * 4 + 3] = src[i];
}

int Loader::Ensure(const FliIo::FileReader& read, const std::string& chunk0, int skip_below) {
    std::lock_guard<std::mutex> lk(mu);
    if (atlas)
        return status.load();
    Pak pak;
    if (!pak.Open(read, chunk0 + ".pak")) {
        static bool logged = false;
        if (!logged) {
            logged = true;
            FliArt::Diag("font LOAD FAILED: cannot open " + chunk0 + ".pak (retried by the host)");
        }
        return 0;
    }
    const struct {
        const char* name;
        int source;
    } order[] = {{kRodin, SourceRodin}, {kRobotoBold, SourceRoboto}, {kRobotoRegular, SourceRoboto}};
    for (const auto& s : order) {
        if (s.source < skip_below)
            continue;
        std::vector<u8> blob;
        auto a = std::make_shared<Atlas>();
        if (pak.ReadFile(s.name, blob) && Rasterise(blob, kCap, *a)) {
            atlas = std::move(a);
            status.store(s.source, std::memory_order_release);
            FliArt::Diag(std::string("font ok: ") + s.name + " source=" + std::to_string(s.source) + " glyphs=" + std::to_string(atlas->glyphs.size()));
            return s.source;
        }
        FliArt::Diag(std::string("font LOAD FAILED: ") + s.name + " (read or rasterise failed)");
    }
    return 0;
}

std::shared_ptr<const Atlas> Loader::Get() const {
    std::lock_guard<std::mutex> lk(mu);
    return atlas;
}

} // namespace FliFont
