// SPDX-License-Identifier: GPL-3.0-or-later
// DRAGON QUEST XI S: Echoes of an Elusive Age - Definitive Edition (01006C300E9F0000) companion module, build 1719AABF.
// Serves the game's own area map pictures to the bottom screen ("module:map/<picture index>"), read from the player's
// pak through read_romfs (dq11_pak.h) and decoded at half size (dq11_tex.h). Which picture, and the hero's arrow on it,
// come from live memory (dq11_world.h, read-only): the area row the game's own map shows, and the hero's place and facing.
#include <atomic>
#include <chrono>
#include <optional>
#include <cmath>
#include <limits>
#include <cctype>
#include <cstdlib>
#include <cstring>
#include <string>

#include "core/mods/modules/dsmod_module_sdk.h"
#include "dq11_maps.h"
#include "dq11_world.h"

namespace {
constexpr std::uint64_t TitleId = UINT64_C(0x01006C300E9F0000);
constexpr const char* Builds[]{"1719AABFA5EAE42B"}; // update v196608 (1.0.3)
constexpr const char* MapKey = "module:map/";

EdenDsmodBool SupportsBuild(const char* id) {
    if (!id || std::strlen(id) < 16)
        return EDEN_DSMOD_FALSE;
    for (const char* b : Builds) {
        int i = 0;
        while (i < 16 && std::toupper(static_cast<unsigned char>(id[i])) == b[i])
            ++i;
        if (i == 16)
            return EDEN_DSMOD_TRUE;
    }
    return EDEN_DSMOD_FALSE;
}

struct Companion {
    int picture = -1;  ///< the picture last published as map.src (kept through loading screens)
    std::string why;   ///< the last reason no hero was read, logged once per change
    std::optional<dq11::Arrow> arrow; ///< the arrow last published (SteadyArrow)
    bool shown = false;               ///< whether map.me_x / map.me_y last held a place
};

void* Create(const EdenDsmodHostApi* h, const char*) {
    try {
        if (!dsmod_sdk::HostAbiMatches(h) || h->title_id != TitleId || !h->read_memory || !h->publish_text ||
            !h->read_romfs)
            return nullptr;
        return new Companion;
    } catch (...) {
        return nullptr;
    }
}
void Destroy(void* p) {
    delete static_cast<Companion*>(p);
}
void Sample(void* p, const EdenDsmodHostApi* h) {
    try {
        if (!p || !h)
            return;
        auto& c = *static_cast<Companion*>(p);
        const dq11::MemRead read = [h](std::uint64_t a, void* out, std::size_t n) {
            return (!h->is_mapped || h->is_mapped(h->userdata, a, n)) && h->read_memory(h->userdata, a, out, n);
        };
        std::string why;
        const auto hero = dq11::ReadHero(read, h->main_base, &why);
        const auto view = hero ? dq11::PlaceHero(*hero) : std::nullopt;
        constexpr double None = std::numeric_limits<double>::quiet_NaN();
        const bool changed = view && view->picture != c.picture;
        if (view)
            c.picture = view->picture;
        else if (hero)
            why = "no picture for map row " + hero->row;
        if (why != c.why && h->log) {
            if (!why.empty())
                h->log(h->userdata, EDEN_DSMOD_LOG_INFO, ("DQ XI companion: " + why).c_str());
            c.why = why;
        }
        if (c.picture >= 0)
            h->publish_text(h->userdata, "map.src", (std::string(MapKey) + std::to_string(c.picture)).c_str());
        if (h->publish_f64) {
            const bool show = view && view->marker;
            const auto now = static_cast<std::uint64_t>(std::chrono::duration_cast<std::chrono::milliseconds>(
                                                            std::chrono::steady_clock::now().time_since_epoch())
                                                            .count());
            const double heading = show ? view->heading : 0.0;
            if (show) {
                // a new picture or a hidden arrow coming back: place it at once, otherwise steady it
                const dq11::Arrow a = dq11::SteadyArrow(c.shown && !changed ? c.arrow : std::nullopt,
                                                        {view->x, view->y, heading, now});
                c.arrow = a;
                h->publish_f64(h->userdata, "map.me_x", a.x);
                h->publish_f64(h->userdata, "map.me_y", a.y);
                h->publish_f64(h->userdata, "map.me_dir", std::round(a.heading));
            } else {
                h->publish_f64(h->userdata, "map.me_x", None);
                h->publish_f64(h->userdata, "map.me_y", None);
                h->publish_f64(h->userdata, "map.me_dir", 0.0);
                c.arrow.reset();
            }
            c.shown = show;
        }
    } catch (...) {
    }
}
void Tick(void*, const EdenDsmodHostApi*) {}
void Configure(void*, const EdenDsmodHostExtensions*) {}
EdenDsmodBool OnAction(void*, const char*, std::int64_t) {
    return EDEN_DSMOD_FALSE;
}

/// "module:map/<index>" → the decoded picture (half size: the largest, 2100 x 2100, becomes 1050 x 1050).
EdenDsmodBool LoadImage(void* p, const EdenDsmodHostApi* host, const char* key, void* receiver,
                        EdenDsmodImageSink sink) {
    try {
        if (!p || !host || !host->read_romfs || !key || !sink || std::strncmp(key, MapKey, std::strlen(MapKey)) != 0)
            return EDEN_DSMOD_FALSE;
        char* end = nullptr;
        const unsigned long i = std::strtoul(key + std::strlen(MapKey), &end, 10);
        if (end == key + std::strlen(MapKey) || *end || i >= std::size(dq11::kPictures))
            return EDEN_DSMOD_FALSE;
        const auto& pin = dq11::kPictures[i];
        const dq11::RomfsRead read = [host](const char* path, std::uint64_t offset, void* out, std::size_t size) {
            return host->read_romfs(host->userdata, path, offset, out, size);
        };
        std::string why;
        auto file = dq11::ReadMember(pin, dq11::kBlocks, read, &why);
        if (!file) {
            if (host->log)
                host->log(host->userdata, EDEN_DSMOD_LOG_WARNING, ("DQ XI companion: map " + std::to_string(i) + ": " + why).c_str());
            return EDEN_DSMOD_FALSE;
        }
        auto img = dq11::DecodeMapTexture(*file, pin.tex, 2, &why);
        if (!img) {
            if (host->log)
                host->log(host->userdata, EDEN_DSMOD_LOG_WARNING, ("DQ XI companion: map " + std::to_string(i) + ": " + why).c_str());
            return EDEN_DSMOD_FALSE;
        }
        sink(receiver, img->width, img->height, img->rgba.data(), img->rgba.size());
        return EDEN_DSMOD_TRUE;
    } catch (...) {
        return EDEN_DSMOD_FALSE;
    }
}

const EdenDsmodModuleApi Api{EDEN_DSMOD_MODULE_ABI_VERSION, sizeof(EdenDsmodModuleApi), 0,
                             EDEN_DSMOD_MODULE_ABI_HASH, TitleId, "DRAGON QUEST XI S",
                             EDEN_DSMOD_CAP_EXTENSIONS | EDEN_DSMOD_CAP_ROMFS_READ, &SupportsBuild, &Create, &Destroy,
                             &Sample, &Tick};
const EdenDsmodModuleExtensions Extensions{EDEN_DSMOD_EXT_VERSION, sizeof(EdenDsmodModuleExtensions),
                                           EDEN_DSMOD_EXT_HASH, &Configure, &OnAction, &LoadImage};
} // namespace
DSMOD_SDK_EXPORT_MODULE(Api)
DSMOD_SDK_EXPORT_EXTENSIONS(Extensions)
