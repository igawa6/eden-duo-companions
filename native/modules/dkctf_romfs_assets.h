// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "core/mods/dsmod_module_abi.h"
#include "core/mods/dsmod_module_extensions.h"

#include <array>
#include <cstdint>
#include <mutex>
#include <string_view>
#include <unordered_map>
#include <vector>

namespace dktf {

enum class SpriteId : uint8_t {
    GameLogoLarge = 0,
    ParchmentBackground,
    KongNormalK,
    KongNormalO,
    KongNormalN,
    KongNormalG,
    KongHardK,
    KongHardO,
    KongHardN,
    KongHardG,
    MenuBarrelDk,
    BonusTallyPuzzle,
    BonusTallyPuzzleCutout,
    PickupPuzzle,
    PickupBalloon,
    PickupCoin,
    PickupBanana,
    MedalBronze,
    MedalSilver,
    MedalGold,
    MedalSuperGold,
    MedalGrey,
    CheckmarkMedium,
    Count
};

enum class FontRole : uint8_t {
    Display = 0, // [3] DKCTF_Indy_NWPB Regular  — Big HUD Numbers, Nav Tabs, Card Headers (ALL-CAPS)
    Heading = 1, // [2] DKCTF_BullyNarrow_NWPB   — Stage Names, World Names, Modal Row Titles (Mixed Case)
    Body    = 2, // [4] DKCTF_VogelBold_NWPB     — Subtitles, Timers, Waiting Pill, Small Labels
    Count
};

struct SpriteRgba {
    int width = 0;
    int height = 0;
    std::vector<uint8_t> rgba; // tightly packed RGBA8, top-down

    bool valid() const {
        return width > 0 && height > 0 &&
               rgba.size() == static_cast<size_t>(width) * static_cast<size_t>(height) * 4u;
    }
};

struct GlyphEdge {
    float x0, y0, x1, y1;
};

struct VectorGlyph {
    int16_t advance = 0;
    std::vector<GlyphEdge> edges;
    bool present = false;
};

struct VectorFont {
    bool loaded = false;
    int16_t ascent = 16384;
    int16_t descent = 3072;
    std::array<VectorGlyph, 95> ascii{}; // ASCII 32..126
};

struct RasterGlyph {
    int x_off = 0;
    int y_off = 0; // relative to top of line (ascent already applied)
    int width = 0;
    int height = 0;
    int advance_px = 0;
    std::vector<uint8_t> alpha; // width * height coverage (0..255)
};

class RomfsAssetBank {
public:
    // Lazily loads curated TXTR sprites & gfxfontlib fonts from UI/UIPak.pak via host->read_romfs().
    // Safe to call repeatedly; caches results in RAM and gracefully falls back if RomFS is unavailable.
    bool ensure_loaded(const EdenDsmodHostApi* host, const EdenDsmodHostExtensions* ext);

    const SpriteRgba* sprite(SpriteId id) const;
    bool has_fonts() const { return fonts_loaded_; }
    bool has_any_sprites() const { return sprites_loaded_; }

    int measure_text_w(FontRole role, int px_size, std::string_view s) const;
    int line_height(FontRole role, int px_size) const;
    const RasterGlyph* get_glyph(FontRole role, int px_size, char ch) const;

private:
    bool load_uipak(const EdenDsmodHostApi* host, const EdenDsmodHostExtensions* ext);
    bool load_txtr(const EdenDsmodHostApi* host, const EdenDsmodHostExtensions* ext,
                   uint64_t off, uint64_t sz, SpriteRgba& out);
    bool load_gfxfontlib(const EdenDsmodHostApi* host, uint64_t off, uint64_t sz);

    mutable std::mutex mutex_;
    bool attempted_complete_ = false;
    int attempt_count_ = 0;
    bool sprites_loaded_ = false;
    bool fonts_loaded_ = false;

    std::array<SpriteRgba, static_cast<size_t>(SpriteId::Count)> sprites_{};
    std::array<VectorFont, static_cast<size_t>(FontRole::Count)> fonts_{};
    mutable std::unordered_map<uint32_t, RasterGlyph> glyph_cache_;
};

} // namespace dktf
