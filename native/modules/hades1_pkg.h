// SPDX-FileCopyrightText: Copyright 2026 Sickops
// Hades (2020) copy of the Hades II companion's hades2_pkg (by Sickops), kept separate so the two
// companions never share code; adapted for Hades 1 (see tools/hades/README.md).
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "core/mods/dsmod_module_abi.h"
#include "core/mods/dsmod_module_extensions.h"

#include <cstdint>
#include <mutex>
#include <optional>
#include <string>
#include <string_view>
#include <unordered_map>
#include <utility>
#include <vector>

namespace Hades1 {

struct RgbaImage {
    std::uint32_t width = 0;
    std::uint32_t height = 0;
    std::vector<std::uint8_t> rgba;
};

struct SubAtlasRect {
    std::string pkg_name;   // e.g. "GUI", "BiomeMap", "MainMenu"
    std::string atlas_name; // e.g. "GUI_GUI11"
    std::uint32_t x = 0;
    std::uint32_t y = 0;
    std::uint32_t w = 0;
    std::uint32_t h = 0;
};

struct LinearAtlas {
    std::uint32_t width = 0;
    std::uint32_t height = 0;
    std::uint32_t bw = 1;
    std::uint32_t bh = 1;
    std::uint32_t bpb = 4;
    std::uint32_t bx = 0;
    std::uint32_t by = 0;
    enum class Format { Astc, Bc7, Bc3, Rgba } fmt = Format::Astc;
    std::vector<std::uint8_t> linear;
};

/// Where a game keeps its packages (defaults: Hades II). Hades 1 sets its own (hades1 module).
struct PkgLayout {
    std::string dir = "Packages/NVN/";  // RomFS folder of the .pkg / .pkg_manifest files
    bool base_fallback = true;          // read "base:" + dir first (Hades II's unpatched RomFS)
    std::vector<std::string> packages{"GUI", "BiomeMap", "MainMenu"};
    std::vector<std::string> anim_files{
        "Game/Animations/GUI_Boons_VFX.sjson",   "Game/Animations/GUI_HUD_VFX.sjson",
        "Game/Animations/GUI_Menu_VFX.sjson",    "Game/Animations/GUI_Screens_VFX.sjson",
        "Game/Animations/GUI_VFX.sjson",         "Game/Animations/Items_General_VFX.sjson"};
};

/// Reads Hades II .pkg / .pkg_manifest (LZ4-chunked v7) + BNTX (ASTC/BCn) directly from RomFS.
class PkgArchive {
public:
    void SetLayout(PkgLayout layout) {
        std::lock_guard lock(mu_);
        layout_ = std::move(layout);
        index_loaded_ = false;
        subtextures_.clear();
        aliases_.clear();
        atlas_cache_.clear();
    }

    /// Load manifest + animation name->path aliases from RomFS (idempotent).
    bool EnsureIndex(const EdenDsmodHostApi& host);

    /// Decode a subtexture or animation name (e.g. "Boon_Zeus_27" or "GUI\\Screens\\BoonSelectSymbols\\Zeus").
    std::optional<RgbaImage> LoadTexture(const EdenDsmodHostApi& host,
                                         EdenDsmodAstcDecoder astc_fn, void* astc_userdata,
                                         std::string_view name);

    std::size_t SubtextureCount() const { return subtextures_.size(); }
    std::size_t AliasCount() const { return aliases_.size(); }

private:
    bool IndexSingleManifest(const EdenDsmodHostApi& host, const char* pkg_name);
    const LinearAtlas* LoadAtlas(const EdenDsmodHostApi& host, std::string_view pkg_name,
                                 std::string_view atlas_base_name);

    std::mutex mu_;
    PkgLayout layout_;
    bool index_loaded_ = false;
    std::unordered_map<std::string, SubAtlasRect> subtextures_;   // normalized lowercase backslash path -> rect
    std::unordered_map<std::string, std::string> aliases_;        // lowercase anim name -> normalized path

    struct CachedAtlas {
        std::string name;
        LinearAtlas atlas;
    };
    std::vector<CachedAtlas> atlas_cache_; // small LRU (up to 4 atlases)
};

} // namespace Hades1
