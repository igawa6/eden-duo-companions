// See dq11_ui.h.
#include "dq11_ui.h"

#include <algorithm>

#include <cstring>

#if defined(__GNUC__) // the vendored decoder as it is: only BC7 is used here
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wunused-function"
#endif
#define BCDEC_IMPLEMENTATION
#define BCDEC_STATIC
#include "third_party/bcdec/bcdec.h"
#if defined(__GNUC__)
#pragma GCC diagnostic pop
#endif

namespace dq11 {
namespace {
u32 Le32(const u8* p) {
    return u32{p[0]} | u32{p[1]} << 8 | u32{p[2]} << 16 | u32{p[3]} << 24;
}
} // namespace

int FindUi(std::string_view name) {
    for (std::size_t i = 0; i < std::size(kUi); ++i)
        if (name == kUi[i].name) return static_cast<int>(i);
    return -1;
}

std::optional<Image> DecodeUiTexture(std::span<const u8> uexp, const TexPin& pin, std::string* why) {
    const auto fail = [why](const char* reason) -> std::optional<Image> {
        if (why) *why = reason;
        return std::nullopt;
    };
    if (!pin.width || !pin.height || pin.width > 1024 || pin.height > 1024 || pin.width % 4 || pin.height % 4)
        return fail("picture pin size");
    if (pin.data_bytes != pin.width * pin.height || pin.format_at < 16 || pin.data_at != std::uint64_t{pin.format_at} + 7 + 36)
        return fail("picture pin layout");
    if (std::uint64_t{pin.data_at} + pin.data_bytes + 8 > uexp.size()) return fail("picture too short");
    const u8* p = uexp.data();
    const u8* head = p + pin.format_at - 16;
    if (Le32(head) != pin.width || Le32(head + 4) != pin.height || Le32(head + 8) != 1 || Le32(head + 12) != 7 ||
        std::memcmp(p + pin.format_at, "PF_BC7", 7) != 0)
        return fail("picture format");
    const u8* bulk = p + pin.data_at - 20;
    if (Le32(bulk) != 0x48 || Le32(bulk + 4) != pin.data_bytes || Le32(bulk + 8) != pin.data_bytes) return fail("picture bulk header");
    const u8* after = p + pin.data_at + pin.data_bytes;
    if (Le32(after) != pin.width || Le32(after + 4) != pin.height) return fail("picture trailer");
    Image img{pin.width, pin.height, std::vector<u8>(std::size_t{pin.width} * pin.height * 4)};
    const u8* block = p + pin.data_at;
    for (u32 y = 0; y < pin.height; y += 4)
        for (u32 x = 0; x < pin.width; x += 4, block += 16)
            bcdec_bc7(block, img.rgba.data() + (std::size_t{y} * pin.width + x) * 4, static_cast<int>(pin.width * 4));
    return img;
}

Image OnSquare(const Image& picture, u32 rgb) {
    const u32 side = std::max(picture.width, picture.height), left = (side - picture.width) / 2, top = (side - picture.height) / 2;
    Image out{side, side, std::vector<u8>(std::size_t{side} * side * 4, 0)};
    for (std::size_t i = 0; i < out.rgba.size(); i += 4) out.rgba[i] = static_cast<u8>(rgb >> 16), out.rgba[i + 1] = static_cast<u8>(rgb >> 8), out.rgba[i + 2] = static_cast<u8>(rgb), out.rgba[i + 3] = 255;
    for (u32 y = 0; y < picture.height; ++y)
        std::copy_n(&picture.rgba[std::size_t{y} * picture.width * 4], std::size_t{picture.width} * 4, &out.rgba[(std::size_t{y + top} * side + left) * 4]);
    return out;
}

const GuestHead* FindGuest(std::string_view id) {
    for (const auto& g : kGuests)
        if (id == g.id) return &g;
    return nullptr;
}

Image HeadOf(const Image& picture, const GuestHead& head) {
    const u32 side = head.side, fade = side / 8;
    if (!fade || head.left + side > picture.width || head.top + side > picture.height || picture.rgba.size() != std::size_t{picture.width} * picture.height * 4) return {};
    Image out{side, side, std::vector<u8>(std::size_t{side} * side * 4)};
    for (u32 y = 0; y < side; ++y) {
        const u8* from = &picture.rgba[(std::size_t{y + head.top} * picture.width + head.left) * 4];
        for (u32 x = 0; x < side; ++x) {
            u8* to = &out.rgba[(std::size_t{y} * side + x) * 4];
            std::copy_n(from + std::size_t{x} * 4, 4, to);
            const u32 edge = std::min({x, side - 1 - x, side - 1 - y});
            if (edge < fade) to[3] = static_cast<u8>(to[3] * edge / fade);
        }
    }
    return out;
}

void Grey(Image& m) {
    for (std::size_t i = 0; i + 3 < m.rgba.size(); i += 4) {
        const int light = (m.rgba[i] * 54 + m.rgba[i + 1] * 183 + m.rgba[i + 2] * 19) >> 8;
        m.rgba[i] = m.rgba[i + 1] = m.rgba[i + 2] = static_cast<u8>(light * 3 / 5);
        m.rgba[i + 3] = static_cast<u8>(m.rgba[i + 3] * 4 / 5);
    }
}

Image PointerPicture(const Image& arrow) {
    const u32 w = arrow.width / 2, h = arrow.height / 2, side = kPointerSide;
    if (!w || !h || w > side || h > side / 2 || arrow.rgba.size() != std::size_t{arrow.width} * arrow.height * 4) return {};
    Image out{side, side, std::vector<u8>(std::size_t{side} * side * 4)};
    // the arrow's lowest drawn row, so its tip stands clear of a 40 px icon whatever margin the picture has
    u32 foot = 0;
    for (u32 y = 0; y < arrow.height; ++y)
        for (u32 x = 0; x < arrow.width; ++x)
            if (arrow.rgba[(std::size_t{y} * arrow.width + x) * 4 + 3] > 40) foot = y / 2;
    const int left = static_cast<int>(side - w) / 2, top = static_cast<int>(side / 2) - 22 - static_cast<int>(foot);
    for (u32 y = 0; y < h; ++y) {
        const int oy = top + static_cast<int>(y);
        if (oy < 0 || oy >= static_cast<int>(side)) continue;
        for (u32 x = 0; x < w; ++x) {
            unsigned sum[3]{}, alpha = 0;
            for (u32 k = 0; k < 4; ++k) {
                const u8* s = arrow.rgba.data() + (std::size_t{y * 2 + k / 2} * arrow.width + x * 2 + k % 2) * 4;
                for (int c = 0; c < 3; ++c) sum[c] += s[c] * s[3];
                alpha += s[3];
            }
            u8* d = out.rgba.data() + (static_cast<std::size_t>(oy) * side + static_cast<std::size_t>(left) + x) * 4;
            for (int c = 0; c < 3; ++c) d[c] = alpha ? static_cast<u8>(sum[c] / alpha) : 0;
            d[3] = static_cast<u8>(alpha / 4);
        }
    }
    return out;
}

} // namespace dq11
