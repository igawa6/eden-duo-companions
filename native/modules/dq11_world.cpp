// See dq11_world.h.
#include "dq11_world.h"

#include <cmath>
#include <cstring>

#include "dq11_maps.h"

namespace dq11 {
namespace {

bool Ptr(const MemRead& read, u64 at, u64* out) {
    u64 v = 0;
    if (!read(at, &v, 8) || v == 0 || (v & 7) != 0)
        return false;
    *out = v;
    return true;
}

} // namespace

std::optional<std::string> NameOf(const MemRead& read, u64 main_base, std::uint32_t i) {
    u64 names = 0, chunk = 0, entry = 0;
    if (!Ptr(read, main_base + kGNames, &names) || !Ptr(read, names + 8 * (i / 16384), &chunk) ||
        !Ptr(read, chunk + 8 * (i % 16384), &entry))
        return std::nullopt;
    std::int32_t index = 0;
    if (!read(entry, &index, 4) || (index & 1) || static_cast<std::uint32_t>(index >> 1) != i)
        return std::nullopt;
    std::string name; // 8 bytes at a time: entries are 8-byte aligned, so this never reads past the entry's last word
    for (int w = 0; w < 8; ++w) {
        char buf[8];
        if (!read(entry + 0x10 + 8 * w, buf, sizeof buf))
            return std::nullopt;
        const void* nul = std::memchr(buf, 0, sizeof buf);
        name.append(buf, nul ? static_cast<const char*>(nul) - buf : sizeof buf);
        if (nul)
            return name;
    }
    return std::nullopt;
}

std::optional<HeroState> ReadHero(const MemRead& read, u64 main_base, std::string* why) {
    const auto fail = [&](const char* w) -> std::optional<HeroState> {
        if (why) *why = w;
        return std::nullopt;
    };
    u64 eng, gi, players, lp, pc, pawn, root, hud, umg, mc;
    if (!Ptr(read, main_base + kGEngine, &eng)) return fail("no engine");
    if (!Ptr(read, eng + 0xC90, &gi)) return fail("no game instance");
    if (!Ptr(read, gi + 0x48, &players) || !Ptr(read, players, &lp)) return fail("no local player");
    if (!Ptr(read, lp + 0x40, &pc)) return fail("no player controller");
    if (!Ptr(read, pc + 0x3A0, &pawn)) return fail("no hero");
    if (!Ptr(read, pawn + 0x170, &root)) return fail("no hero root component");
    // ComponentToWorld, not RelativeLocation: on a mount he hangs on it, and his relative place is near 0, 0, 0
    float at[7]; // rotation (quaternion x, y, z, w), then x, y, z
    if (!read(root + 0x1C0, at, sizeof at)) return fail("hero location unreadable");
    for (float f : at)
        if (!std::isfinite(f)) return fail("hero location not finite");
    const double qx = at[0], qy = at[1], qz = at[2], qw = at[3];
    if (std::fabs(qx * qx + qy * qy + qz * qz + qw * qw - 1) > 0.05) return fail("hero rotation unreadable");
    const double yaw = std::atan2(2 * (qw * qz + qx * qy), 1 - 2 * (qy * qy + qz * qz)) * 180 / 3.14159265358979323846;
    if (!Ptr(read, pc + 0x420, &hud) || !Ptr(read, hud + 0x610, &umg) || !Ptr(read, umg + 0x218, &mc))
        return fail("no map controller");
    std::uint32_t row[2];
    if (!read(mc + 0x1D0, row, sizeof row) || row[0] == 0) return fail("no map row");
    auto name = NameOf(read, main_base, row[0]);
    if (!name) return fail("map row name unreadable");
    if (row[1]) *name += "_" + std::to_string(row[1] - 1);
    std::uint32_t area[2];
    std::string there;
    if (read(mc + 0x1C8, area, sizeof area) && area[0] != 0)
        if (const auto a = NameOf(read, main_base, area[0])) there = *a + (area[1] ? "_" + std::to_string(area[1] - 1) : "");
    return HeroState{at[4], at[5], at[6], static_cast<float>(yaw), std::move(*name), std::move(there)};
}

double HeadingFromYaw(double yaw) {
    double h = std::fmod(yaw + 90.0, 360.0);
    return h < 0 ? h + 360.0 : h;
}

Arrow SteadyArrow(const std::optional<Arrow>& last, const Arrow& now) {
    if (!last)
        return now;
    if (now.at_ms - last->at_ms < ArrowMinMs)
        return *last;
    const double moved = std::hypot(now.x - last->x, now.y - last->y);
    const double turned = std::fabs(std::remainder(now.heading - last->heading, 360.0));
    return moved >= ArrowStep || turned >= ArrowStepDeg ? now : *last;
}

std::optional<MapView> PlaceHero(const HeroState& hero) {
    for (const auto& r : kRows) {
        if (hero.row != r.row) continue;
        MapView v{static_cast<int>(r.picture), r.camera, false, 500, 500, HeadingFromYaw(hero.yaw)};
        if (r.camera >= 0) {
            const auto& c = kCameras[r.camera];
            const double u = (hero.x - c.cx) / c.width + 0.5, w = (hero.y - c.cy) / c.width + 0.5;
            v.x = u * 1000.0;
            v.y = (1.0 - w) * 1000.0;
            v.marker = u >= 0 && u <= 1 && w >= 0 && w <= 1;
        }
        v.row = static_cast<int>(&r - kRows);
        return v;
    }
    return std::nullopt;
}

} // namespace dq11
