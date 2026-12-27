// SPDX-License-Identifier: GPL-3.0-or-later
// The companion's own decoders for game_files.py. Not part of the companion.
#include <algorithm>
#include <cstdint>
#include <optional>
#include <vector>

#include "dq11_ink.h"
#include "dq11_lz5.h"
#include "dq11_tex.h"

#ifdef _WIN32
#define DQ_EXPORT extern "C" __declspec(dllexport)
#else
#define DQ_EXPORT extern "C"
#endif

namespace {
std::vector<std::vector<dq11::u8>> s_pages(dq11::kPaperPages.size());

std::optional<dq11::Image> Picture(const dq11::u8* data, std::size_t size, const dq11::u32* pin) {
    const dq11::TexPin p{pin[0], pin[1], pin[2], pin[3], pin[4]};
    return dq11::DecodeMapTexture({data, size}, p, dq11::MapStep(p));
}
} // namespace

/// The blocks of one entry, 64 KiB each but the last, into `raw` bytes. How many were written, or which block failed (-1 the first).
DQ_EXPORT long dq_blocks(const std::uint8_t* src, const std::uint32_t* at, const std::uint32_t* size, std::uint32_t count, std::uint8_t* out, std::size_t raw) {
    std::size_t done = 0;
    for (std::uint32_t i = 0; i < count; ++i) {
        const std::size_t want = std::min<std::size_t>(raw - done, 65536);
        if (dq_lz5_decode(src + at[i], size[i], out + done, want) != static_cast<long>(want)) return -static_cast<long>(i) - 1;
        done += want;
    }
    return static_cast<long>(done);
}

/// Page `i` of kPaperPages.
DQ_EXPORT int dq_paper(std::uint32_t i, const std::uint8_t* data, std::size_t size, const std::uint32_t* pin) {
    const auto img = Picture(data, size, pin);
    if (!img || i >= s_pages.size()) return 0;
    s_pages[i] = dq11::PaperTile(*img);
    return 1;
}

/// A map picture averaged to side x side: `light` its brightest channel, `drawn` whether the companion's black map keeps the point.
DQ_EXPORT int dq_ground(const std::uint8_t* data, std::size_t size, const std::uint32_t* pin, std::uint32_t side, std::uint8_t* light, std::uint8_t* drawn) {
    const auto img = Picture(data, size, pin);
    if (!img || !side) return 0;
    auto cut = *img;
    dq11::CutPaper(cut, dq11::MakePaper(s_pages));
    const auto mean = [&](const dq11::Image& m, std::uint32_t x, std::uint32_t y) {
        std::uint32_t sum[3]{}, n = 0;
        const auto end = [side](std::uint32_t i, std::uint32_t size) { return std::max(i * size / side + 1, (i + 1) * size / side); };
        for (std::uint32_t v = y * m.height / side; v < end(y, m.height); ++v)
            for (std::uint32_t u = x * m.width / side; u < end(x, m.width); ++u, ++n)
                for (int c = 0; c < 3; ++c) sum[c] += m.rgba[(std::size_t{v} * m.width + u) * 4 + c];
        return std::max({sum[0], sum[1], sum[2]}) / n;
    };
    for (std::uint32_t y = 0; y < side; ++y)
        for (std::uint32_t x = 0; x < side; ++x) {
            const auto l = mean(*img, x, y);
            light[y * side + x] = static_cast<std::uint8_t>(l);
            drawn[y * side + x] = mean(cut, x, y) * 2 > l;
        }
    return 1;
}
