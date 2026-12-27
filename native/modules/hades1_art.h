// SPDX-FileCopyrightText: Copyright 2026 Sickops
// Hades (2020) copy of the Hades II companion's hades2_art (by Sickops), kept separate so the two
// companions never share code; adapted for Hades 1 (see tools/hades/README.md).
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "core/mods/dsmod_module_abi.h"
#include "core/mods/dsmod_module_extensions.h"
#include "hades1_pkg.h"

#include <cstdint>
#include <mutex>
#include <string>
#include <vector>

namespace Hades1 {

class ArtProvider {
public:
    static constexpr std::uint32_t kFirstCp = 0x20;
    static constexpr std::uint32_t kGlyphCount = 0x100 - 0x20; // 0x20..0xFF (ASCII + Latin-1 French)

    bool DecodeFont(const EdenDsmodHostApi* host, void* receiver, EdenDsmodFontSink sink);
    bool LoadImage(const EdenDsmodHostApi* host, const char* key, void* receiver,
                   EdenDsmodImageSink sink);

    void SetHost(const EdenDsmodHostApi* host) {
        std::lock_guard lock(mu_);
        host_ = host;
    }

    bool SetLanguage(std::string_view lang) {
        std::lock_guard lock(mu_);
        if (lang.empty() || lang == lang_)
            return false;
        lang_ = std::string(lang);
        font_ready_ = false;
        return true;
    }

    void SetPkgLayout(PkgLayout layout) { pkg_.SetLayout(std::move(layout)); }

    void SetHostExtensions(const EdenDsmodHostExtensions* ext) {
        std::lock_guard lock(mu_);
        if (ext) {
            astc_fn_ = ext->decode_astc;
            astc_userdata_ = ext->userdata;
        }
    }

private:
    bool EnsureFontBuilt(const EdenDsmodHostApi* host);
    bool TryLoadXnbFont(const EdenDsmodHostApi& host, const char* romfs_path);
    std::vector<std::uint8_t> LoadFallbackTtfBytes(const EdenDsmodHostApi* host) const;

    std::mutex mu_;
    const EdenDsmodHostApi* host_ = nullptr;
    EdenDsmodAstcDecoder astc_fn_ = nullptr;
    void* astc_userdata_ = nullptr;
    PkgArchive pkg_;
    std::string lang_ = "en";
    bool font_ready_ = false;
    std::uint32_t atlas_w_ = 512;
    std::uint32_t atlas_h_ = 512;
    std::uint32_t line_height_ = 28;
    std::vector<std::uint8_t> font_atlas_rgba_;
    std::vector<EdenDsmodFontGlyph> glyphs_;
};

} // namespace Hades1
