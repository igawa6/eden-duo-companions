// SPDX-License-Identifier: GPL-3.0-or-later
// Dragon Quest Builders 2 (010042000A986000) companion module: the C ABI around dqb2::Reader.
#include "dqb2_reader.h"
#include <atomic>
#include <cctype>
#include <cstring>

namespace {
constexpr std::uint64_t TitleId = UINT64_C(0x010042000A986000);
// 1.7.3 (v393216), the only build this has been run on.
constexpr const char* Build = "4F3D7E03666AF9B8";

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
        return new dqb2::Reader;
    } catch (...) {
        return nullptr;
    }
}
void Destroy(void* p) {
    delete static_cast<dqb2::Reader*>(p);
}
void Sample(void* p, const EdenDsmodHostApi* h) {
    static std::atomic_flag said = ATOMIC_FLAG_INIT;
    try {
        if (p && h)
            static_cast<dqb2::Reader*>(p)->Sample(*h);
    } catch (...) {
        if (!said.test_and_set() && h->log)
            h->log(h->userdata, EDEN_DSMOD_LOG_ERROR, "DQB2 companion: sample failed");
    }
}
void Tick(void*, const EdenDsmodHostApi*) {}
void Configure(void*, const EdenDsmodHostExtensions*) {}
EdenDsmodBool OnAction(void* p, const char* action, std::int64_t argument) {
    try {
        return p && static_cast<dqb2::Reader*>(p)->Action(action, argument) ? EDEN_DSMOD_TRUE
                                                                            : EDEN_DSMOD_FALSE;
    } catch (...) {
        return EDEN_DSMOD_FALSE;
    }
}
EdenDsmodBool LoadImage(void* p, const EdenDsmodHostApi*, const char* key, void* receiver,
                        EdenDsmodImageSink sink) {
    try {
        dqb2::Picture pic;
        if (!p || !key || !sink || !static_cast<dqb2::Reader*>(p)->LoadMap(key, pic))
            return EDEN_DSMOD_FALSE;
        sink(receiver, pic.side, pic.side, pic.rgba.data(), pic.rgba.size());
        return EDEN_DSMOD_TRUE;
    } catch (...) {
        return EDEN_DSMOD_FALSE;
    }
}
const EdenDsmodModuleApi Api{EDEN_DSMOD_MODULE_ABI_VERSION, sizeof(EdenDsmodModuleApi), 0,
                             EDEN_DSMOD_MODULE_ABI_HASH, TitleId, "Dragon Quest Builders 2",
                             EDEN_DSMOD_CAP_EXTENSIONS, &SupportsBuild, &Create, &Destroy, &Sample,
                             &Tick};
const EdenDsmodModuleExtensions Extensions{EDEN_DSMOD_EXT_VERSION,
                                           sizeof(EdenDsmodModuleExtensions), EDEN_DSMOD_EXT_HASH,
                                           &Configure, &OnAction, &LoadImage};
} // namespace
DSMOD_SDK_EXPORT_MODULE(Api)
DSMOD_SDK_EXPORT_EXTENSIONS(Extensions)
