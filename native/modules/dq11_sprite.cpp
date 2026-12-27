// See dq11_sprite.h.
#include "dq11_sprite.h"

#include <algorithm>
#include <cmath>
#include <cstring>

#include "dq11_bestiary.h"

namespace dq11 {
namespace {
#include "dq11_sprites.inc"
static_assert(std::size(kSpriteOf) == std::size(kMonsters));
constexpr std::size_t Head = 53;       ///< of a file that is stored as it is
constexpr std::size_t KindLength = 9;  ///< "M057_E001"
constexpr u32 MaxSide = 512;

u32 Word(std::span<const u8> file, std::size_t at) {
    u32 v = 0;
    std::memcpy(&v, file.data() + at, 4);
    return v;
}
} // namespace

int SpriteCount() { return static_cast<int>(std::size(kSprites)); }

int SpriteOfEntry(int monster) {
    return monster >= 0 && monster < static_cast<int>(std::size(kSpriteOf)) && kSpriteOf[monster] < std::size(kSprites) ? kSpriteOf[monster] : -1;
}

int SpriteOf(std::string_view monster) {
    int m = FindMonster(monster);
    if (m < 0 && monster.size() > KindLength) m = FindMonster(monster.substr(0, KindLength));
    return SpriteOfEntry(m);
}

std::optional<std::vector<u8>> ReadSprite(int sprite, const RomfsRead& read, std::string* why) {
    if (sprite < 0 || sprite >= SpriteCount()) return std::nullopt;
    const auto& pin = kSprites[sprite];
    if (pin.block_count) return ReadMember({"sprite", pin.pak, pin.offset, pin.span, pin.raw, pin.first_block, pin.block_count, pin.crc_stored, pin.crc_decoded, {}}, kSpriteBlocks, read, why);
    std::vector<u8> all(pin.span);
    if (!read || pin.span != Head + pin.raw || read(kPakPaths[pin.pak], pin.offset, all.data(), all.size()) != all.size() || Crc32(all) != pin.crc_stored) {
        if (why) *why = "not as in the pinned build";
        return std::nullopt;
    }
    all.erase(all.begin(), all.begin() + Head);
    return all;
}

std::optional<Image> DecodeSprite(std::span<const u8> file) {
    if (file.size() < 20 || Word(file, 0) != 1 || Word(file, 4) != 12) return std::nullopt;
    const u32 w = Word(file, 16) & 0xFFFF, h = Word(file, 16) >> 16;
    if (!w || !h || w > MaxSide || h > MaxSide || Word(file, 12) != 4 + w * h * 4) return std::nullopt;
    const std::size_t size = std::size_t(w) * h * 4;
    std::vector<u8> all;
    all.reserve(size + 18);
    for (std::size_t at = 20; all.size() < size;) {
        if (at >= file.size()) return std::nullopt;
        const u8 flags = file[at++];
        for (int bit = 7; bit >= 0 && all.size() < size; --bit) {
            if (at + (flags >> bit & 1) >= file.size()) return std::nullopt;
            if (!(flags >> bit & 1)) {
                all.push_back(file[at++]);
                continue;
            }
            const std::size_t length = (file[at] >> 4) + 3u, back = (std::size_t(file[at] & 15) << 8 | file[at + 1]) + 1;
            at += 2;
            if (back > all.size()) return std::nullopt;
            for (std::size_t i = 0; i < length; ++i) all.push_back(all[all.size() - back]);
        }
    }
    u32 left = w, top = h, right = 0, bottom = 0;
    for (u32 y = 0; y < h; ++y)
        for (u32 x = 0; x < w; ++x)
            if (all[(std::size_t(y) * w + x) * 4 + 3] > 8) left = std::min(left, x), right = std::max(right, x + 1), top = std::min(top, y), bottom = std::max(bottom, y + 1);
    if (left >= right) return std::nullopt;
    Image out{right - left, bottom - top, {}};
    for (u32 y = top; y < bottom; ++y) out.rgba.insert(out.rgba.end(), all.begin() + static_cast<std::ptrdiff_t>((std::size_t(y) * w + left) * 4), all.begin() + static_cast<std::ptrdiff_t>((std::size_t(y) * w + right) * 4));
    return out;
}

Image SpriteOn(const Image& sprite, u32 side) {
    Image out{side, side, std::vector<u8>(std::size_t(side) * side * 4)};
    if (!sprite.width || !sprite.height || sprite.rgba.size() != std::size_t(sprite.width) * sprite.height * 4) return out;
    // each pixel of the square is the mean of what it covers of the sprite: a sprite's pixel stays a square with clean edges at any size
    const double step = static_cast<double>(std::max(sprite.width, sprite.height)) / side;
    const double x0 = (sprite.width - side * step) / 2, y0 = (sprite.height - side * step) / 2;
    const auto cover = [&](double from, u32 most, auto&& each) {
        const double to = from + step;
        for (int i = std::max(0, static_cast<int>(std::floor(from))); i < static_cast<int>(most) && i < to; ++i)
            if (const double part = std::min(to, i + 1.0) - std::max(from, double(i)); part > 0) each(static_cast<u32>(i), part);
    };
    for (u32 y = 0; y < side; ++y)
        for (u32 x = 0; x < side; ++x) {
            double sum[4]{};
            cover(y0 + y * step, sprite.height, [&](u32 sy, double py) {
                cover(x0 + x * step, sprite.width, [&](u32 sx, double px) {
                    const u8* p = &sprite.rgba[(std::size_t(sy) * sprite.width + sx) * 4];
                    const double a = px * py * p[3];
                    for (int k = 0; k < 3; ++k) sum[k] += a * p[k];
                    sum[3] += a;
                });
            });
            u8* to = &out.rgba[(std::size_t(y) * side + x) * 4];
            if (sum[3] <= 0) continue;
            for (int k = 0; k < 3; ++k) to[k] = static_cast<u8>(std::clamp(std::lround(sum[k] / sum[3]), 0L, 255L));
            to[3] = static_cast<u8>(std::clamp(std::lround(sum[3] / (step * step)), 0L, 255L));
        }
    return out;
}

} // namespace dq11
