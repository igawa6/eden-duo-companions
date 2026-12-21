// SPDX-License-Identifier: GPL-3.0-or-later
// Disney Dreamlight Valley (0100D39012C1A000) companion module: the C ABI around ddv::Reader (the
// player's place, the quests and the villagers, read from memory), ddv::Art (the valley map and
// area names) and ddv::Text (quest and villager names and step text), both read from the player's
// own game files, and ddv_pin (villagers' name pins, drawn here).
#include "ddv_pin.h"
#include "ddv_reader.h"
#include "ddv_text.h"
#include "core/mods/dsmod_module_extensions.h"
#include "core/mods/modules/dsmod_module_sdk.h"
#include <atomic>
#include <cctype>
#include <charconv>
#include <cstring>
#include <memory>
#include <string>

namespace {
constexpr std::uint64_t TitleId = UINT64_C(0x0100D39012C1A000);
// 1.25.3 (update v4259840), the only build this has been run on.
constexpr const char* Build = "9A239D3DB569756D";

struct Module {
    EdenDsmodHostApi host{}; // a copy: the romfs reader keeps using it from the asset worker
    std::unique_ptr<ddv::Art> art;
    std::unique_ptr<ddv::Text> text; // its own thread, stopped and joined before `host` goes
    std::unique_ptr<ddv::Reader> reader;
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
            !h->read_memory || !h->publish_i64 || !h->publish_f64 || !h->publish_text)
            return nullptr;
        auto m = std::make_unique<Module>();
        m->host = *h;
        m->art = std::make_unique<ddv::Art>(ce_unity::MakeHostRangeReader(&m->host));
        m->text = std::make_unique<ddv::Text>(ce_unity::MakeHostRangeReader(&m->host));
        m->text->Start(); // reads the text tables below the game's threads; Sample never waits on it
        m->reader = std::make_unique<ddv::Reader>(m->art.get(), m->text.get());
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
            static_cast<Module*>(p)->reader->Sample(*h);
    } catch (...) {
        if (!said.test_and_set() && h && h->log)
            h->log(h->userdata, EDEN_DSMOD_LOG_ERROR, "Dreamlight companion: sample failed");
    }
}
void Tick(void*, const EdenDsmodHostApi*) {}
void Configure(void* p, const EdenDsmodHostExtensions* ext) {
    if (!p || !ext || ext->version != EDEN_DSMOD_EXT_VERSION || ext->struct_size != sizeof(*ext) ||
        ext->abi_hash != EDEN_DSMOD_EXT_HASH || !ext->decode_astc)
        return;
    static_cast<Module*>(p)->art->SetAstcDecoder(ce_unity::MakeHostAstcDecoder(ext->userdata, ext->decode_astc));
}
EdenDsmodBool OnAction(void*, const char*, std::int64_t) {
    return EDEN_DSMOD_FALSE; // the package's only action (Whole map) is the runtime's own
}
EdenDsmodBool LoadImage(void* p, const EdenDsmodHostApi* h, const char* key, void* receiver,
                        EdenDsmodImageSink sink) {
    try {
        if (!p || !key || !sink)
            return EDEN_DSMOD_FALSE;
        auto& m = *static_cast<Module*>(p);
        const std::string_view k{key};
        if (k.starts_with(ddv::PinPrefix)) {
            // a villager's pin: the Reader only shows one once the villager's name has been read
            int id = 0;
            const auto digits = k.substr(ddv::PinPrefix.size());
            const auto [end, ec] = std::from_chars(digits.data(), digits.data() + digits.size(), id);
            ce_unity::Image pin;
            const bool whole = ec == std::errc{} && end == digits.data() + digits.size();
            const auto name = whole ? m.text->Villager(id) : std::nullopt;
            if (!name || !ddv::DrawPin(*name, pin))
                return EDEN_DSMOD_FALSE;
            sink(receiver, pin.width, pin.height, pin.rgba.data(), pin.rgba.size());
            return EDEN_DSMOD_TRUE;
        }
        const auto img = m.art->LoadImage(key);
        if (!img) {
            if (h && h->log) {
                const std::string line = std::string{"Dreamlight map: could not read "} + key +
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
                             EDEN_DSMOD_MODULE_ABI_HASH, TitleId, "Disney Dreamlight Valley",
                             EDEN_DSMOD_CAP_EXTENSIONS | EDEN_DSMOD_CAP_ROMFS_READ, &SupportsBuild,
                             &Create, &Destroy, &Sample, &Tick};
const EdenDsmodModuleExtensions Extensions{EDEN_DSMOD_EXT_VERSION,
                                           sizeof(EdenDsmodModuleExtensions), EDEN_DSMOD_EXT_HASH,
                                           &Configure, &OnAction, &LoadImage};
} // namespace
DSMOD_SDK_EXPORT_MODULE(Api)
DSMOD_SDK_EXPORT_EXTENSIONS(Extensions)
