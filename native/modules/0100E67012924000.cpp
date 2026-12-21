// SPDX-License-Identifier: GPL-3.0-or-later
// The Witcher 3: Wild Hunt (0100E67012924000) companion module: the C ABI around w3::Companion
// (Geralt's place, read from memory; the hub maps, pins and icons, read from the player's own
// game files, Blood and Wine's from the add-on). Reads only.
#include "core/mods/dsmod_module_extensions.h"
#include "core/mods/modules/dsmod_module_sdk.h"
#include "w3_module.h"
#include <atomic>
#include <cctype>
#include <cstring>
#include <memory>

namespace {
constexpr std::uint64_t TitleId = UINT64_C(0x0100E67012924000);
// update 4.04b (v262144), the only build this has been run on.
constexpr const char* Build = "B151A224A429F9A7";

struct Module {
    EdenDsmodHostApi host{}; // a copy: the romfs reader keeps using it from the asset worker
    std::unique_ptr<w3::Companion> companion;
};

EdenDsmodBool SupportsBuild(const char* id) {
    if (!id || std::strlen(id) < 16)
        return EDEN_DSMOD_FALSE;
    for (int i = 0; i < 16; ++i)
        if (std::toupper(static_cast<unsigned char>(id[i])) != Build[i])
            return EDEN_DSMOD_FALSE;
    return EDEN_DSMOD_TRUE;
}
void* Create(const EdenDsmodHostApi* h, const char*) {
    try {
        if (!dsmod_sdk::HostAbiMatches(h) || h->title_id != TitleId || !h->is_mapped ||
            !h->read_memory || !h->read_romfs || !h->publish_i64 || !h->publish_f64 || !h->publish_text)
            return nullptr;
        auto m = std::make_unique<Module>();
        m->host = *h;
        m->companion = std::make_unique<w3::Companion>(w3::HostRomfs(&m->host));
        return m.release();
    } catch (...) {
        return nullptr;
    }
}
void Destroy(void* p) {
    delete static_cast<Module*>(p);
}
void Sample(void* p, const EdenDsmodHostApi* h) {
    static std::atomic_flag said = ATOMIC_FLAG_INIT;
    try {
        if (p && h)
            static_cast<Module*>(p)->companion->Sample(*h);
    } catch (...) {
        if (!said.test_and_set() && h && h->log)
            h->log(h->userdata, EDEN_DSMOD_LOG_ERROR, "Witcher 3 companion: sample failed");
    }
}
void Tick(void*, const EdenDsmodHostApi*) {}
void Configure(void* p, const EdenDsmodHostExtensions* ext) {
    if (!p || !ext || ext->version != EDEN_DSMOD_EXT_VERSION || ext->struct_size != sizeof(*ext) ||
        ext->abi_hash != EDEN_DSMOD_EXT_HASH || !ext->decode_astc)
        return;
    void* userdata = ext->userdata;
    const EdenDsmodAstcDecoder decode = ext->decode_astc;
    static_cast<Module*>(p)->companion->SetAstcDecoder(
        [userdata, decode](const std::uint8_t* blocks, std::size_t size, std::uint32_t w, std::uint32_t h,
                           std::uint32_t bw, std::uint32_t bh, std::vector<std::uint8_t>& rgba) {
            if (!w || !h || std::uint64_t{w} * h * 4 > (std::uint64_t{64} << 20))
                return false;
            rgba.assign(std::size_t{w} * h * 4, 0);
            return decode(userdata, w, h, bw, bh, blocks, size, rgba.data(), rgba.size()) != 0;
        });
}
EdenDsmodBool OnAction(void*, const char*, std::int64_t) {
    return EDEN_DSMOD_FALSE; // the package's buttons are the runtime's own view actions
}
EdenDsmodBool LoadImage(void* p, const EdenDsmodHostApi* h, const char* key, void* receiver,
                        EdenDsmodImageSink sink) {
    try {
        if (!p || !key || !sink)
            return EDEN_DSMOD_FALSE;
        const auto img = static_cast<Module*>(p)->companion->LoadImage(key);
        if (!img) {
            // a tile or pin picture the game does not have is normal; say so for the rest
            if (h && h->log && std::strncmp(key, "module:w3:tile/", 15) != 0) {
                const std::string line = std::string{"Witcher 3 map: could not read "} + key +
                                         " from the game's files";
                h->log(h->userdata, EDEN_DSMOD_LOG_WARNING, line.c_str());
            }
            return EDEN_DSMOD_FALSE;
        }
        sink(receiver, img->width, img->height, img->rgba.data(), img->rgba.size());
        return EDEN_DSMOD_TRUE;
    } catch (...) {
        return EDEN_DSMOD_FALSE;
    }
}
const EdenDsmodModuleApi Api{EDEN_DSMOD_MODULE_ABI_VERSION, sizeof(EdenDsmodModuleApi), 0,
                             EDEN_DSMOD_MODULE_ABI_HASH, TitleId, "The Witcher 3: Wild Hunt",
                             EDEN_DSMOD_CAP_EXTENSIONS | EDEN_DSMOD_CAP_ROMFS_READ |
                                 EDEN_DSMOD_CAP_NO_TICK_WHEN_HIDDEN,
                             &SupportsBuild, &Create, &Destroy, &Sample, &Tick};
const EdenDsmodModuleExtensions Extensions{EDEN_DSMOD_EXT_VERSION,
                                           sizeof(EdenDsmodModuleExtensions), EDEN_DSMOD_EXT_HASH,
                                           &Configure, &OnAction, &LoadImage};
} // namespace
DSMOD_SDK_EXPORT_MODULE(Api)
DSMOD_SDK_EXPORT_EXTENSIONS(Extensions)
