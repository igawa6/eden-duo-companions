// SPDX-FileCopyrightText: Copyright 2026 blocker-3
// SPDX-License-Identifier: GPL-3.0-or-later
//
// FANTASY LIFE i: The Girl Who Steals Time companion module, title 0100755017EE0000, game 2.2.0 only.
//
// The module finds Unreal Engine 4.27's FNamePool and GUObjectArray (known main-relative roots for 2.2.0, else a slice-per-
// sample scan of main), walks GEngine -> GameViewport -> World -> GameInstance -> LocalPlayer -> PlayerController -> pawn
// through reflection names, and publishes the player, party, quests, Lives and minimap. Map pictures, the logo, text and the
// UI font are decoded from the player's own paks (read_romfs). The only writes to the game are the two hide options: they set
// the RenderOpacity of the game's own HUD card widgets (Slate offsets fixed for 2.2.0) through write_memory and put the
// original value back when the option is turned off, the module is destroyed or the widget goes away.
// supports_build and create compare all 32 bytes of the build ID, so nothing here runs on another build; there the host
// publishes module_error and the waiting page says which game version the companion needs.
#include <exception>
#include <mutex>
#include <string>
#include <type_traits>
#include <vector>

#include "core/mods/dsmod_module_abi.h"
#include "core/mods/dsmod_module_extensions.h"
#include "core/mods/modules/dsmod_module_sdk.h"
#include "fli_art.h"
#include "fli_font.h"
#include "fli_game.h"
#include "fli_map.h"
#include "fli_rt.h"

namespace {

constexpr std::uint64_t kTitleId = UINT64_C(0x0100755017EE0000);

// The whole 64-digit ID (the host passes it upper case, padded with zeros); a prefix or any other build is refused.
EdenDsmodBool SupportsBuild(const char* build_id) {
    return Fli::BuildFromHex(build_id) != 0 ? EDEN_DSMOD_TRUE : EDEN_DSMOD_FALSE;
}

constexpr const char* kChunk0 = "Game/Content/Paks/pakchunk0-Switch";

static_assert(sizeof(FliFont::Glyph) == sizeof(EdenDsmodFontGlyph) && std::is_standard_layout_v<FliFont::Glyph>, "glyph layout");

FliIo::FileReader RomfsReader(const EdenDsmodHostApi& h) {
    return [rd = h.read_romfs, ud = h.userdata](const std::string& file, std::uint64_t off, void* out, std::size_t n) -> std::size_t {
        return rd ? rd(ud, file.c_str(), off, out, n) : 0;
    };
}

struct Instance {
    Fli::Game game;
    FliMap::Art art;
    FliRt::Readback rt;
    FliFont::Loader font;
    std::mutex host_mu;
    EdenDsmodHostApi host{}; // a copy: read_romfs and userdata stay valid for the module's life (decode_font gets no host)
    bool have_host{};
    Instance() {
        game.SetArt(&art);
        game.SetRt(&rt);
        game.SetFontStatus(font.StatusPtr());
    }
    void KeepHost(const EdenDsmodHostApi& h) {
        std::lock_guard<std::mutex> lk(host_mu);
        host = h;
        have_host = true;
    }
    // Builds (once) the font atlas from the player's pakchunk0 pak with `h`'s romfs reader.
    bool EnsureFont(const EdenDsmodHostApi& h) {
        return h.read_romfs && font.Ensure(RomfsReader(h), kChunk0) != FliFont::SourceNone;
    }
};

void* Create(const EdenDsmodHostApi* host, const char*) {
    if (!dsmod_sdk::HostAbiMatches(host) || host->title_id != kTitleId || Fli::BuildFromBytes(host->build_id) == 0)
        return nullptr;
    try {
        FliArt::ResetSession(); // the art index and caches belong to one session
        if (host->log)
            host->log(host->userdata, EDEN_DSMOD_LOG_INFO, "[fli] FANTASY LIFE i companion module 1.0.0 ready");
        auto* in = new Instance;
        in->KeepHost(*host);
        return in;
    } catch (...) {
        return nullptr;
    }
}

void Destroy(void* p) {
    try {
        delete static_cast<Instance*>(p);
    } catch (...) {
    }
}

// Callbacks never let an exception reach the C ABI.
void SampleEntry(void* instance, const EdenDsmodHostApi* host) {
    try {
        if (instance && host && host->read_memory && host->is_mapped && host->publish_i64 && host->publish_f64 && host->publish_text) {
            auto* in = static_cast<Instance*>(instance);
            if (!in->have_host || in->host.read_romfs != host->read_romfs)
                in->KeepHost(*host);
            in->game.Sample(*host);
        }
    } catch (...) {
    }
}

void Tick(void*, const EdenDsmodHostApi*) {}

void Configure(void*, const EdenDsmodHostExtensions*) {}
EdenDsmodBool OnAction(void*, const char*, std::int64_t) {
    return EDEN_DSMOD_FALSE;
}
// Asset worker: "module:fli:map:<area>" is the area's map art, "module:fli:ui:<sprite>" a generated marker.
EdenDsmodBool LoadImage(void* instance, const EdenDsmodHostApi* host, const char* key, void* receiver, EdenDsmodImageSink sink) {
    try {
        if (!instance || !host || !key || !sink)
            return EDEN_DSMOD_FALSE;
        auto* in = static_cast<Instance*>(instance);
        const std::string k = key;
        static const std::string kCraft = "module:fli:craft:", kMap = "module:fli:map:", kUi = "module:fli:ui:", kFont = "module:fli:font/", kArt = "module:fli:art:", kHuge = "module:fli:huge:";
        if (k.rfind(kFont, 0) == 0) { // a page of the UI font atlas: "module:fli:font/<page>"
            const std::string num = k.substr(kFont.size());
            if (num.empty() || num.size() > 3 || num.find_first_not_of("0123456789") != std::string::npos || !in->EnsureFont(*host))
                return EDEN_DSMOD_FALSE;
            const auto atlas = in->font.Get();
            const auto page = static_cast<std::uint32_t>(std::stoul(num));
            if (!atlas || page >= atlas->pages.size())
                return EDEN_DSMOD_FALSE;
            std::vector<std::uint8_t> rgba;
            FliFont::PageRgba(*atlas, page, rgba);
            sink(receiver, FliFont::kPageW, FliFont::kPageH, rgba.data(), rgba.size());
            return EDEN_DSMOD_TRUE;
        }
#if FLI_RESEARCH
        {
            static std::once_flag survey_once;
            std::call_once(survey_once, [host] { FliMap::Survey(*host); });
        }
#endif
        if (k.rfind(kArt, 0) == 0)
            return FliArt::Load(*host, k.substr(kArt.size()), receiver, sink) ? EDEN_DSMOD_TRUE : EDEN_DSMOD_FALSE;
        if (k.rfind(kHuge, 0) == 0)
            return FliArt::LoadHuge(*host, k.substr(kHuge.size()), receiver, sink) ? EDEN_DSMOD_TRUE : EDEN_DSMOD_FALSE;
        if (k.rfind(kCraft, 0) == 0)
            return in->rt.Serve(receiver, sink) ? EDEN_DSMOD_TRUE : EDEN_DSMOD_FALSE;
        if (k.rfind(kMap, 0) == 0)
            return in->art.LoadMap(*host, k.substr(kMap.size()), receiver, sink) ? EDEN_DSMOD_TRUE : EDEN_DSMOD_FALSE;
        if (k.rfind(kUi, 0) == 0)
            return FliMap::Art::LoadSprite(k.substr(kUi.size()), receiver, sink) ? EDEN_DSMOD_TRUE : EDEN_DSMOD_FALSE;
    } catch (...) {
    }
    return EDEN_DSMOD_FALSE;
}

// decode_font: the package's font file ("file:font/fli_font.txt") is only a non-empty trigger; the game's own UI font is
// read from its pak. A false return (pak not readable yet) is retried by the host about once a second, 30 times; after
// that, or when neither Rodin nor Roboto can be read, the runtime keeps its built-in font.
EdenDsmodBool DecodeFont(void* instance, const std::uint8_t*, std::size_t, void* receiver, EdenDsmodFontSink sink) {
    try {
        if (!instance || !sink)
            return EDEN_DSMOD_FALSE;
        auto* in = static_cast<Instance*>(instance);
        EdenDsmodHostApi h;
        {
            std::lock_guard<std::mutex> lk(in->host_mu);
            h = in->host;
        }
        if (!in->EnsureFont(h))
            return EDEN_DSMOD_FALSE;
        const auto atlas = in->font.Get();
        if (!atlas || atlas->glyphs.empty())
            return EDEN_DSMOD_FALSE;
        sink(receiver, atlas->line_height, atlas->first_codepoint, reinterpret_cast<const EdenDsmodFontGlyph*>(atlas->glyphs.data()),
             static_cast<std::uint32_t>(atlas->glyphs.size()));
        return EDEN_DSMOD_TRUE;
    } catch (...) {
    }
    return EDEN_DSMOD_FALSE;
}

const EdenDsmodFontExtensions kFontExt = {EDEN_DSMOD_FONT_EXT_VERSION, sizeof(EdenDsmodFontExtensions), EDEN_DSMOD_FONT_EXT_HASH, DecodeFont};

void ConfigureTexture(void* instance, const EdenDsmodHostTextureApi* api) {
    try {
        if (instance)
            static_cast<Instance*>(instance)->rt.Configure(api);
    } catch (...) {
    }
}
const EdenDsmodModuleTextureExtensions kTexExt = {EDEN_DSMOD_TEXTURE_EXT_VERSION, sizeof(EdenDsmodModuleTextureExtensions), EDEN_DSMOD_TEXTURE_EXT_HASH,
                                                  ConfigureTexture};

const EdenDsmodModuleApi kApi = {
    EDEN_DSMOD_MODULE_ABI_VERSION,
    sizeof(EdenDsmodModuleApi),
    0,
    EDEN_DSMOD_MODULE_ABI_HASH,
    kTitleId,
    "FANTASY LIFE i companion",
    EDEN_DSMOD_CAP_EXTENSIONS | EDEN_DSMOD_CAP_ROMFS_READ | EDEN_DSMOD_CAP_WRITE_MEMORY | EDEN_DSMOD_CAP_NO_TICK_WHEN_HIDDEN,
    SupportsBuild,
    Create,
    Destroy,
    SampleEntry,
    Tick,
};

const EdenDsmodModuleExtensions kExt = {
    EDEN_DSMOD_EXT_VERSION, sizeof(EdenDsmodModuleExtensions), EDEN_DSMOD_EXT_HASH, Configure, OnAction, LoadImage,
};

} // namespace

DSMOD_SDK_EXPORT_MODULE(kApi)
DSMOD_SDK_EXPORT_EXTENSIONS(kExt)
DSMOD_SDK_EXPORT_FONT_EXTENSIONS(kFontExt)
DSMOD_SDK_DEFINE_GETTER(eden_dsmod_get_texture_extensions, EdenDsmodModuleTextureExtensions, EDEN_DSMOD_TEXTURE_EXT_VERSION,
                        EDEN_DSMOD_TEXTURE_EXT_HASH, kTexExt)
