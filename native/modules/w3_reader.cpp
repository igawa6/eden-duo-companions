// SPDX-License-Identifier: GPL-3.0-or-later
#include "w3_reader.h"
#include "core/mods/modules/dsmod_module_sdk.h"
#include <chrono>
#include <cmath>
#include <cstring>
#include <vector>

namespace w3 {
namespace {
using u64 = std::uint64_t;
constexpr u64 MaxChildren = 8192, MaxEntities = 8192, SearchEveryMs = 1000;

bool Get(const EdenDsmodHostApi& h, u64 at, void* out, std::size_t n) {
    return dsmod_sdk::ReadGuest<dsmod_sdk::MissingIsMapped::Reject>(h, at, out, n);
}
u64 Ptr(const EdenDsmodHostApi& h, u64 at) {
    u64 v = 0;
    return Get(h, at, &v, sizeof v) ? v : 0;
}
// adrp x8, page; ldr x8, [x8, #imm]; ldr x8, [x8]  ->  the GOT slot's address (0 if not that code)
u64 DecodeSite(const EdenDsmodHostApi& h) {
    std::uint32_t w[3]{};
    const u64 pc = h.main_base + off::GameSite;
    if (!Get(h, pc, w, sizeof w) || (w[0] & 0x9F00001Fu) != 0x90000008u ||
        (w[1] & 0xFFC003FFu) != 0xF9400108u || w[2] != 0xF9400108u)
        return 0;
    std::int64_t imm = static_cast<std::int64_t>(((w[0] >> 5) & 0x7FFFF) << 2 | ((w[0] >> 29) & 3));
    if (imm & (1 << 20))
        imm -= 1 << 21;
    const u64 page = (pc & ~u64{0xFFF}) + static_cast<u64>(imm * 4096);
    return page + ((w[1] >> 10) & 0xFFF) * 8;
}
} // namespace

Reader::Reader(Clock clock) : clock_(std::move(clock)) {
    if (!clock_)
        clock_ = [] {
            return static_cast<u64>(std::chrono::duration_cast<std::chrono::milliseconds>(
                                        std::chrono::steady_clock::now().time_since_epoch())
                                        .count());
        };
}

u64 Reader::FindPlayer(const EdenDsmodHostApi& h, u64 world, u64 layer) {
    const u64 vt = h.main_base + off::PlayerVtable;
    const u64 begin = Ptr(h, world + off::EntitiesBegin), end = Ptr(h, world + off::EntitiesEnd);
    if (begin && end > begin && (end - begin) % 8 == 0) {
        std::vector<u64> list(std::min<u64>((end - begin) / 8, MaxEntities));
        if (Get(h, begin, list.data(), list.size() * 8))
            for (u64 e : list)
                if (e && Ptr(h, e) == vt && Ptr(h, e + off::Parent) == layer)
                    return e;
    }
    u64 p = Ptr(h, layer + off::FirstChild);
    for (u64 i = 0; p && i < MaxChildren; ++i, p = Ptr(h, p + off::NextSibling))
        if (Ptr(h, p) == vt)
            return p;
    return 0;
}

bool Reader::Read(const EdenDsmodHostApi& h, Pose& pose) {
    if (!global_) {
        const u64 slot = DecodeSite(h);
        global_ = slot ? Ptr(h, slot) : 0;
        if (!global_) {
            why_ = "code";
            return false;
        }
    }
    const u64 game = Ptr(h, global_);
    const u64 handle = game ? Ptr(h, game + off::GameWorld) : 0;
    const u64 world = handle ? Ptr(h, handle + off::HandleObject) : 0;
    if (!world || Ptr(h, world) != h.main_base + off::WorldVtable) {
        why_ = "world";
        return false;
    }
    const u64 file = Ptr(h, world + off::WorldFile);
    const u64 name = file && Ptr(h, file + off::FileWorld) == world ? Ptr(h, file + off::FileName) : 0;
    char buf[64]{};
    if (!name || !Get(h, name, buf, sizeof buf - 1)) {
        why_ = "file";
        return false;
    }
    const u64 layer = Ptr(h, world + off::WorldLayer);
    if (!layer || Ptr(h, layer) != h.main_base + off::LayerVtable) {
        why_ = "layer";
        return false;
    }
    const bool cached = player_ && Ptr(h, player_) == h.main_base + off::PlayerVtable &&
                        Ptr(h, player_ + off::Parent) == layer;
    if (!cached) {
        player_ = 0;
        const u64 now = clock_();
        if (failed_ && now - failed_at_ < SearchEveryMs) {
            why_ = "player";
            return false;
        }
        ++searches_;
        player_ = FindPlayer(h, world, layer);
        failed_ = !player_;
        failed_at_ = now;
        if (!player_) {
            why_ = "player";
            return false;
        }
    }
    float m[16];
    if (!Get(h, player_ + off::Matrix, m, sizeof m) || !std::isfinite(m[12]) ||
        !std::isfinite(m[13]) || !std::isfinite(m[4]) || !std::isfinite(m[5])) {
        why_ = "matrix";
        return false;
    }
    pose.world.assign(buf, strnlen(buf, sizeof buf));
    pose.x = m[12];
    pose.y = m[13];
    pose.z = m[14];
    double yaw = std::atan2(static_cast<double>(m[4]), static_cast<double>(m[5])) * 180.0 / M_PI;
    if (yaw < 0)
        yaw += 360.0;
    pose.yaw = yaw >= 360.0 ? 0.0 : yaw;
    why_ = "ok";
    return true;
}

} // namespace w3
