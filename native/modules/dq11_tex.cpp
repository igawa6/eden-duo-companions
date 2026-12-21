// DRAGON QUEST XI S: area map pictures (see dq11_tex.h).
#include "dq11_tex.h"

#include <cstring>

namespace dq11 {
namespace {

u32 Le32(const u8* p) {
    return u32{p[0]} | u32{p[1]} << 8 | u32{p[2]} << 16 | u32{p[3]} << 24;
}

void Expand565(unsigned c, u8 rgb[3]) {
    const unsigned r = (c >> 11) & 31, g = (c >> 5) & 63, b = c & 31;
    rgb[0] = static_cast<u8>((r << 3) | (r >> 2));
    rgb[1] = static_cast<u8>((g << 2) | (g >> 4));
    rgb[2] = static_cast<u8>((b << 3) | (b >> 2));
}

} // namespace

void DecodeBc1Block(const u8* block, u8 out[64]) {
    const unsigned c0 = block[0] | block[1] << 8, c1 = block[2] | block[3] << 8;
    u8 pal[4][4];
    Expand565(c0, pal[0]);
    Expand565(c1, pal[1]);
    pal[0][3] = pal[1][3] = 255;
    for (int k = 0; k < 3; ++k) {
        if (c0 > c1) {
            pal[2][k] = static_cast<u8>((2 * pal[0][k] + pal[1][k]) / 3);
            pal[3][k] = static_cast<u8>((pal[0][k] + 2 * pal[1][k]) / 3);
        } else {
            pal[2][k] = static_cast<u8>((pal[0][k] + pal[1][k]) / 2);
            pal[3][k] = 0;
        }
    }
    pal[2][3] = 255;
    pal[3][3] = c0 > c1 ? 255 : 0;
    const u32 bits = Le32(block + 4);
    for (int i = 0; i < 16; ++i)
        std::memcpy(out + i * 4, pal[(bits >> (2 * i)) & 3], 4);
}

std::optional<Image> DecodeMapTexture(std::span<const u8> uexp, const TexPin& pin, u32 step, std::string* why) {
    const auto fail = [why](const char* reason) -> std::optional<Image> {
        if (why) *why = reason;
        return std::nullopt;
    };
    if (step != 1 && step != 2 && step != 4) return fail("step");
    // step divides 4, so whole 4x4 blocks always average down evenly
    if (!pin.width || !pin.height || pin.width > 4096 || pin.height > 4096 || pin.width % 4 || pin.height % 4)
        return fail("texture pin size");
    const std::uint64_t want = std::uint64_t{pin.width / 4} * (pin.height / 4) * 8;
    if (want != pin.data_bytes || pin.format_at < 16 || pin.data_at != std::uint64_t{pin.format_at} + 8 + 36)
        return fail("texture pin layout");
    if (std::uint64_t{pin.data_at} + pin.data_bytes + 8 > uexp.size()) return fail("texture too short");
    const u8* p = uexp.data();
    if (Le32(p + pin.format_at - 16) != pin.width || Le32(p + pin.format_at - 12) != pin.height ||
        Le32(p + pin.format_at - 8) != 1 || Le32(p + pin.format_at - 4) != 8 ||
        std::memcmp(p + pin.format_at, "PF_DXT1", 8) != 0)
        return fail("texture format");
    const u8* bulk = p + pin.data_at - 20; // flags, element count, size, u64 offset
    if (Le32(bulk) != 0x48 || Le32(bulk + 4) != pin.data_bytes || Le32(bulk + 8) != pin.data_bytes)
        return fail("texture bulk header");
    const u8* after = p + pin.data_at + pin.data_bytes;
    if (Le32(after) != pin.width || Le32(after + 4) != pin.height) return fail("texture trailer");

    const u32 W = pin.width / step, H = pin.height / step, columns = pin.width / 4;
    Image img{W, H, std::vector<u8>(std::size_t{W} * H * 4)};
    // One row of 4x4 blocks at a time, full size, then averaged down into the output.
    std::vector<u8> band(std::size_t{pin.width} * 4 * 4);
    for (u32 by = 0; by < pin.height / 4; ++by) {
        for (u32 bx = 0; bx < columns; ++bx) {
            u8 tile[64];
            DecodeBc1Block(p + pin.data_at + (std::size_t{by} * columns + bx) * 8, tile);
            for (u32 r = 0; r < 4; ++r)
                std::memcpy(band.data() + (std::size_t{r} * pin.width + bx * 4) * 4, tile + r * 16, 16);
        }
        for (u32 r = 0; r < 4; r += step) {
            u8* d = img.rgba.data() + (std::size_t{by * 4 + r} / step) * W * 4;
            for (u32 x = 0; x < W; ++x) {
                for (u32 c = 0; c < 4; ++c) {
                    unsigned sum = 0;
                    for (u32 dy = 0; dy < step; ++dy)
                        for (u32 dx = 0; dx < step; ++dx)
                            sum += band[(std::size_t{r + dy} * pin.width + x * step + dx) * 4 + c];
                    d[x * 4 + c] = static_cast<u8>((sum + step * step / 2) / (step * step));
                }
            }
        }
    }
    return img;
}

} // namespace dq11
