// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cstdint>

namespace dktf::theme {

struct Rgba {
    uint8_t r;
    uint8_t g;
    uint8_t b;
    uint8_t a;

    constexpr uint32_t to_argb() const {
        return (uint32_t(a) << 24) | (uint32_t(r) << 16) | (uint32_t(g) << 8) | uint32_t(b);
    }
};

constexpr Rgba rgb(uint8_t r, uint8_t g, uint8_t b, uint8_t a = 255) {
    return Rgba{r, g, b, a};
}

// ---- Core "Tiki Timber & Snowmad Frost" Palette ----
inline constexpr Rgba VolcanicSlate     = rgb(0x12, 0x17, 0x1A); // #12171A
inline constexpr Rgba CarvedStoneBand   = rgb(0x18, 0x20, 0x24); // #182024
inline constexpr Rgba TeakPanel         = rgb(0x21, 0x1B, 0x16); // #211B16
inline constexpr Rgba DriftwoodPanel    = rgb(0x2A, 0x22, 0x1B); // #2A221B
inline constexpr Rgba DriftwoodElevated = rgb(0x34, 0x2A, 0x21); // #342A21
inline constexpr Rgba BronzeBorder      = rgb(0x4E, 0x3B, 0x2B); // #4E3B2B
inline constexpr Rgba BrassHighlight    = rgb(0x8C, 0x6A, 0x43); // #8C6A43
inline constexpr Rgba WoodGrainNotch    = rgb(0x17, 0x12, 0x0E); // #17120E

// ---- Accents & Semantic States ----
inline constexpr Rgba BananaAmber       = rgb(0xF5, 0xB8, 0x2E); // #F5B82E
inline constexpr Rgba DkGoldShadow      = rgb(0xC8, 0x7A, 0x19); // #C87A19
inline constexpr Rgba CanopyEmerald     = rgb(0x38, 0xA8, 0x56); // #38A856
inline constexpr Rgba CanopyEmeraldDark = rgb(0x1E, 0x63, 0x31); // #1E6331
inline constexpr Rgba BarrelCrimson     = rgb(0xE0, 0x3C, 0x31); // #E03C31
inline constexpr Rgba BarrelCrimsonDark = rgb(0x8C, 0x22, 0x1B); // #8C221B

// ---- Snowmad Frost (Hard Mode) ----
inline constexpr Rgba SnowmadFrost      = rgb(0x5B, 0xC8, 0xF5); // #5BC8F5
inline constexpr Rgba SnowmadIceBorder  = rgb(0x2D, 0x6B, 0x8E); // #2D6B8E
inline constexpr Rgba SnowmadDeepFrost  = rgb(0x1B, 0x3E, 0x54); // #1B3E54

// ---- Recessed / Uncollected & Text ----
inline constexpr Rgba RecessedStone     = rgb(0x1C, 0x23, 0x27); // #1C2327
inline constexpr Rgba RecessedStoneEdge = rgb(0x2E, 0x39, 0x40); // #2E3940
inline constexpr Rgba TextPrimary       = rgb(0xF5, 0xED, 0xDE); // #F5EDDE
inline constexpr Rgba TextMuted         = rgb(0xA6, 0x99, 0x88); // #A69988
inline constexpr Rgba TextDim           = rgb(0x6E, 0x64, 0x58); // #6E6458
inline constexpr Rgba ShadowBlack       = rgb(0x09, 0x0B, 0x0D); // #090B0D

// ---- Buddy Kong Trim Colors ----
inline constexpr Rgba DiddyCrimson      = rgb(0xE0, 0x3C, 0x31); // #E03C31
inline constexpr Rgba DixiePink         = rgb(0xEC, 0x6F, 0xA8); // #EC6FA8
inline constexpr Rgba DixieGold         = rgb(0xF5, 0xB8, 0x2E); // #F5B82E
inline constexpr Rgba CrankyAmber       = rgb(0xD9, 0x8A, 0x2B); // #D98A2B
inline constexpr Rgba CrankyTeal        = rgb(0x3C, 0xA6, 0xA6); // #3CA6A6

// ---- World / Island Theme Accents (W1..W7) ----
inline constexpr Rgba WorldAccents[7] = {
    rgb(0x38, 0xA8, 0x56), // W1 Lost Mangroves — Jungle Green
    rgb(0xD9, 0x7B, 0x29), // W2 Autumn Heights — Autumn Amber
    rgb(0xE8, 0xB3, 0x39), // W3 Bright Savannah — Savannah Gold
    rgb(0x2F, 0xA4, 0xB8), // W4 Sea Breeze Cove — Ocean Teal
    rgb(0xC8, 0x4B, 0x8A), // W5 Juicy Jungle — Berry Magenta
    rgb(0x5B, 0xC8, 0xF5), // W6 Donkey Kong Island — Frozen Cyan
    rgb(0xD9, 0xA4, 0x41), // W7 Secret Seclusion — Temple Gold
};

// ---- Canvas Dimensions ----
inline constexpr int CanvasW = 1240;
inline constexpr int CanvasH = 1080;
inline constexpr int HeaderH = 76;
inline constexpr int NavBarH = 92;

} // namespace dktf::theme
