// Synthetic fixtures for the asset layer tests: a pak v8 builder, a cooked texture builder, a block-linear swizzler and an in-memory
// file system behind a ReadFn. Everything is built from the layout constants; no game data is read or stored here.
#pragma once

#include <algorithm>
#include <cstdint>
#include <cstring>
#include <map>
#include <string>
#include <vector>

#include "mcd_pak.h"

namespace fx {

using Bytes = std::vector<std::uint8_t>;

inline void P8(Bytes& b, std::uint8_t v) { b.push_back(v); }
inline void P32(Bytes& b, std::uint32_t v) {
    for (int i = 0; i < 4; ++i)
        b.push_back(static_cast<std::uint8_t>(v >> (8 * i)));
}
inline void P64(Bytes& b, std::uint64_t v) {
    for (int i = 0; i < 8; ++i)
        b.push_back(static_cast<std::uint8_t>(v >> (8 * i)));
}
inline void PZ(Bytes& b, std::size_t n) { b.insert(b.end(), n, 0); }
// An Unreal FString (positive length, Latin-1, NUL terminated).
inline void PStr(Bytes& b, const std::string& s) {
    P32(b, static_cast<std::uint32_t>(s.size() + 1));
    b.insert(b.end(), s.begin(), s.end());
    b.push_back(0);
}

struct Item {
    std::string path; // below the mount point, e.g. "Dungeons/Content/UI/Materials/HotBar/x.uexp"
    Bytes data;
};

// The index entry of one file: name, offset, sizes, compression, sha1, flags, block size.
inline void IndexEntry(Bytes& idx, const std::string& name, std::uint64_t off, std::uint64_t csz, std::uint64_t usz, std::uint8_t comp = 0) {
    PStr(idx, name);
    P64(idx, off);
    P64(idx, csz);
    P64(idx, usz);
    P8(idx, comp);
    PZ(idx, 20);
    if (comp != 0)
        P32(idx, 0); // no blocks
    P8(idx, 0);
    P32(idx, 0);
}

// The footer of a v8 pak: GUID(16) encrypted(1) magic version index_offset index_size sha1(20) 4 x 32 compression names.
inline void Footer(Bytes& b, std::uint64_t index_off, std::uint64_t index_size, std::uint32_t version = 8, std::uint8_t encrypted = 0,
                   std::uint32_t magic = 0x5A6F12E1u) {
    PZ(b, 16);
    P8(b, encrypted);
    P32(b, magic);
    P32(b, version);
    P64(b, index_off);
    P64(b, index_size);
    PZ(b, 20);
    PZ(b, 128);
}

// A whole pak: records, index, footer. `index_hook` may edit the index blob before the footer is written (to make it hostile).
inline Bytes MakePak(const std::vector<Item>& items, const std::string& mount = "../../../") {
    Bytes out, idx;
    std::vector<std::uint64_t> offs;
    for (const Item& it : items) {
        offs.push_back(out.size());
        P64(out, 0);
        P64(out, it.data.size());
        P64(out, it.data.size());
        P8(out, 0);
        PZ(out, 20);
        P8(out, 0);
        P32(out, 0);
        out.insert(out.end(), it.data.begin(), it.data.end());
    }
    const std::uint64_t index_off = out.size();
    PStr(idx, mount);
    P32(idx, static_cast<std::uint32_t>(items.size()));
    for (std::size_t i = 0; i < items.size(); ++i)
        IndexEntry(idx, items[i].path, offs[i], items[i].data.size(), items[i].data.size());
    out.insert(out.end(), idx.begin(), idx.end());
    Footer(out, index_off, idx.size());
    return out;
}

// Files behind a ReadFn. Reads past the end return what exists (like the host); an unknown path returns 0.
struct Files {
    std::map<std::string, Bytes> f;
    int reads = 0;
    McdArt::ReadFn Fn() {
        return [this](const std::string& path, std::uint64_t off, void* out, std::size_t n) -> std::size_t {
            ++reads;
            const auto it = f.find(path);
            if (it == f.end())
                return 0;
            if (!out)
                return it->second.size();
            if (off >= it->second.size())
                return 0;
            const std::size_t k = std::min<std::size_t>(n, it->second.size() - static_cast<std::size_t>(off));
            std::memcpy(out, it->second.data() + off, k);
            return k;
        };
    }
};

// ---- block-linear (Tegra GOB) swizzle, written from the address formula, to build test input ----
inline std::uint32_t Pow2Ceil(std::uint32_t v) {
    std::uint32_t p = 1;
    while (p < v)
        p <<= 1;
    return p;
}
// `lin`: wb blocks x hb rows of bpb bytes. Returns the padded block-linear bytes (whole GOB columns x padded rows).
inline std::uint32_t BlockHeightFor(std::uint32_t rows, std::uint32_t bpb, std::uint32_t cap_bh) { // the module's rule, written out here again
    std::uint32_t bh;
    if (bpb == 4) {
        const std::uint64_t r = static_cast<std::uint64_t>(rows) + rows / 2;
        bh = r >= 128 ? 16 : r >= 64 ? 8 : r >= 32 ? 4 : r >= 16 ? 2 : 1;
    } else {
        bh = Pow2Ceil((rows + 7) / 8);
    }
    return std::min(cap_bh, bh);
}
inline Bytes SwizzleBh(const Bytes& lin, std::uint32_t wb, std::uint32_t hb, std::uint32_t bpb, std::uint32_t bh);
inline Bytes Swizzle(const Bytes& lin, std::uint32_t wb, std::uint32_t hb, std::uint32_t bpb, std::uint32_t cap_bh) {
    return SwizzleBh(lin, wb, hb, bpb, BlockHeightFor(hb, bpb, cap_bh));
}
// the same with the block height given (the real textures' heights, measured on their pictures)
inline Bytes SwizzleBh(const Bytes& lin, std::uint32_t wb, std::uint32_t hb, std::uint32_t bpb, std::uint32_t bh) {
    const std::uint32_t gh = (hb + 8 * bh - 1) / (8 * bh) * bh * 8;
    const std::uint32_t row_bytes = wb * bpb;
    const std::uint32_t wg = (row_bytes + 63) / 64;
    Bytes out(static_cast<std::size_t>(gh) * wg * 64, 0xEE);
    for (std::uint32_t y = 0; y < hb; ++y)
        for (std::uint32_t x = 0; x < row_bytes; ++x) {
            const std::uint32_t gob_x = x / 64, gob_y = y / 8;
            const std::uint32_t block = gob_y / bh, in_block = gob_y % bh;
            const std::uint64_t gob_index = static_cast<std::uint64_t>(block) * wg * bh + static_cast<std::uint64_t>(gob_x) * bh + in_block;
            const std::uint32_t xi = x % 64, yi = y % 8;
            const std::uint32_t a = (xi / 32) * 256 + (yi / 2) * 64 + ((xi % 32) / 16) * 32 + (yi % 2) * 16 + (xi % 16);
            out[static_cast<std::size_t>(gob_index * 512 + a)] = lin[static_cast<std::size_t>(y) * row_bytes + x];
        }
    return out;
}

// ---- a cooked 4.22 Texture2D (.uexp) ----
struct MipIn {
    std::uint32_t w, h;
    Bytes data; // swizzled bytes
};
inline Bytes MakeTexture(const std::string& format, std::uint32_t w, std::uint32_t h, const std::vector<MipIn>& mips, bool inline_flags = true) {
    Bytes b;
    PZ(b, 20);                        // tagged properties (opaque to the parser)
    P32(b, w);
    P32(b, h);
    P32(b, 1);                        // packed data
    P32(b, static_cast<std::uint32_t>(format.size() + 1));
    b.insert(b.end(), format.begin(), format.end());
    P8(b, 0);
    P32(b, 0);                        // first mip
    P32(b, static_cast<std::uint32_t>(mips.size()));
    for (const MipIn& m : mips) {
        P32(b, 1);                                        // cooked
        P32(b, inline_flags ? 0u : 0x1u);                 // bulk flags: 0 = inline; 1 = elsewhere
        P32(b, static_cast<std::uint32_t>(m.data.size()));
        P32(b, static_cast<std::uint32_t>(m.data.size()));
        P64(b, 0);
        if (inline_flags)
            b.insert(b.end(), m.data.begin(), m.data.end());
        P32(b, m.w);
        P32(b, m.h);
        P32(b, 1);
    }
    return b;
}

// A BGRA8 texture of w x h with pixel(x, y) = {b, g, r, a} from `px`, one mip.
template <class F>
inline Bytes BgraTexture(std::uint32_t w, std::uint32_t h, F px) {
    Bytes lin;
    for (std::uint32_t y = 0; y < h; ++y)
        for (std::uint32_t x = 0; x < w; ++x) {
            const auto v = px(x, y); // std::array<uint8_t,4> {r,g,b,a}
            lin.push_back(v[2]);
            lin.push_back(v[1]);
            lin.push_back(v[0]);
            lin.push_back(v[3]);
        }
    return MakeTexture("PF_B8G8R8A8", w, h, {{w, h, Swizzle(lin, w, h, 4, 16)}});
}

} // namespace fx
