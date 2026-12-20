// SPDX-License-Identifier: GPL-3.0-or-later
#include "ddv_reader.h"
#include "core/mods/modules/dsmod_module_sdk.h"
#include <cmath>
#include <cstdio>
#include <cstring>
#include <limits>

namespace ddv {
namespace {
bool Read(const EdenDsmodHostApi& h, u64 at, void* out, std::size_t n) {
    return dsmod_sdk::ReadGuest<dsmod_sdk::MissingIsMapped::Reject>(h, at, out, n);
}
u64 Ptr(const EdenDsmodHostApi& h, u64 at) {
    u64 v = 0;
    return Read(h, at, &v, sizeof v) ? v : 0;
}
bool NameIs(const EdenDsmodHostApi& h, u64 klass, const char* want) {
    char name[16]{};
    const u64 p = Ptr(h, klass + off::ClassName);
    return p && Read(h, p, name, std::strlen(want) + 1) && std::strcmp(name, want) == 0;
}
struct Quat { double x, y, z, w; };
Quat Mul(const Quat& a, const Quat& b) {
    return {a.w * b.x + a.x * b.w + a.y * b.z - a.z * b.y, a.w * b.y - a.x * b.z + a.y * b.w + a.z * b.x,
            a.w * b.z + a.x * b.y - a.y * b.x + a.z * b.w, a.w * b.w - a.x * b.x - a.y * b.y - a.z * b.z};
}
void Rotate(const Quat& q, double& x, double& y, double& z) {
    // v + 2w(u x v) + 2u x (u x v)
    const double tx = 2 * (q.y * z - q.z * y), ty = 2 * (q.z * x - q.x * z), tz = 2 * (q.x * y - q.y * x);
    const double nx = x + q.w * tx + (q.y * tz - q.z * ty), ny = y + q.w * ty + (q.z * tx - q.x * tz),
                 nz = z + q.w * tz + (q.x * ty - q.y * tx);
    x = nx, y = ny, z = nz;
}
} // namespace

bool ReadPose(const EdenDsmodHostApi& h, Pose& out, const char** why) {
    out = {};
    const char* dummy;
    const char*& step = why ? *why : dummy;
    step = "class";
    u64 klass = Ptr(h, h.main_base + off::SystemRootClassVar);
    if (!klass || !NameIs(h, klass, "SystemRoot")) {
        const u64 table = Ptr(h, h.main_base + off::TypeInfoTableVar);
        klass = table ? Ptr(h, table + off::SystemRootTypeIndex * 8) : 0;
        if (!klass || !NameIs(h, klass, "SystemRoot"))
            return false;
    }
    step = "avatar";
    const u64 statics = Ptr(h, klass + off::ClassStatics);
    const u64 root = statics ? Ptr(h, statics) : 0;
    const u64 avatar = root ? Ptr(h, root + off::RootAvatar) : 0;
    if (!avatar)
        return false;
    step = "scenes";
    const u64 stack = Ptr(h, root + off::RootSceneStack);
    const u64 list = stack ? Ptr(h, stack + off::SceneStackList) : 0;
    std::int32_t scenes = 0;
    if (!list || !Read(h, list + off::ListSize, &scenes, sizeof scenes) || scenes < 1 || scenes > 64)
        return false;
    out.scenes = scenes;
    step = "transform";
    const u64 managed = Ptr(h, avatar + off::AvatarTransform);
    const u64 native = managed ? Ptr(h, managed + off::ObjectNative) : 0;
    const u64 hierarchy = native ? Ptr(h, native + off::TransformHierarchy) : 0;
    std::int32_t index = -1;
    if (!hierarchy || !Read(h, native + off::TransformIndex, &index, sizeof index) || index < 0)
        return false;
    const u64 local = Ptr(h, hierarchy + off::HierarchyLocal), parents = Ptr(h, hierarchy + off::HierarchyParents);
    if (!local || !parents)
        return false;
    step = "position";
    // World position and rotation: the player's own, then each parent's in turn (usually none:
    // the player hangs off the scene root, which is the identity).
    double x = 0, y = 0, z = 0;
    Quat rot{0, 0, 0, 1};
    bool first = true;
    for (int depth = 0; index >= 0 && depth < 32; ++depth) {
        float t[12];
        if (!Read(h, local + static_cast<u64>(index) * off::LocalStride, t, sizeof t))
            return false;
        const Quat q{t[4], t[5], t[6], t[7]};
        if (!(std::isfinite(t[0]) && std::isfinite(t[1]) && std::isfinite(t[2]) && std::isfinite(q.w)))
            return false;
        if (first) {
            x = t[0], y = t[1], z = t[2], rot = q, first = false;
        } else {
            x *= t[8], y *= t[9], z *= t[10];
            Rotate(q, x, y, z);
            x += t[0], y += t[1], z += t[2];
            rot = Mul(q, rot);
        }
        std::int32_t parent = -1;
        if (!Read(h, parents + static_cast<u64>(index) * 4, &parent, sizeof parent))
            return false;
        if (parent == index)
            break;
        index = parent;
    }
    std::uint8_t area[8]{};
    if (Read(h, avatar + off::AvatarArea, area, sizeof area)) {
        std::int32_t value;
        std::memcpy(&value, area + 4, sizeof value);
        out.has_area = area[0] != 0;
        out.area = out.has_area ? value : -1;
    }
    double fx = 0, fy = 0, fz = 1;
    Rotate(rot, fx, fy, fz);
    out.found = true;
    step = "";
    out.x = x, out.y = y, out.z = z;
    out.heading = std::fmod(std::atan2(fx, fz) * 180.0 / 3.14159265358979323846 + 360.0, 360.0);
    return true;
}

void Reader::Sample(const EdenDsmodHostApi& h) {
    const auto now = std::chrono::steady_clock::now();
    if (now >= next_) {
        next_ = now + std::chrono::milliseconds(100);
        Pose p;
        const char* why = "";
        ready_ = ReadPose(h, p, &why);
        why_ = why;
        mx_ = MapScale * p.x + MapOffX, my_ = MapScale * p.z + MapOffY;
        if (ready_ && p.scenes == 1) {
            const double dx = p.x - ax_, dz = p.z - az_, d = std::sqrt(dx * dx + dz * dz);
            if (!have_anchor_ || d > 25.0) { // first reading, or a jump (fast travel): start again here
                have_anchor_ = true, ax_ = p.x, az_ = p.z;
            } else if (d > 0.6) {
                heading_ = std::fmod(std::atan2(dx, dz) * 180.0 / 3.14159265358979323846 + 360.0, 360.0);
                moved_ = true, ax_ = p.x, az_ = p.z;
            }
            if (!moved_)
                heading_ = p.heading;
        } else {
            have_anchor_ = false;
        }
        // Out in the valley: one scene on the stack, inside the map, and not in a place the game
        // names outside the valley's eight areas. The game names the area once the player first
        // moves; until then (just after loading) it comes from where the map's pieces are drawn.
        const bool outside = ready_ && p.scenes == 1 && std::abs(mx_) <= MapHalfW && std::abs(my_) <= MapHalfH;
        const bool valley = !p.has_area || (p.area >= 0 && p.area < AreaCount);
        on_ = outside && valley;
        const int area = !on_ ? -1 : p.has_area ? p.area : art_ ? art_->AreaAt(mx_, my_) : -1;
        const char* name = art_ ? art_->AreaName(area) : nullptr;
        area_ = name && *name ? name : "Dreamlight Valley";
        if (why_ != last_why_ && h.log) {
            char line[96];
            std::snprintf(line, sizeof line, "Dreamlight map: %s", *why_ ? why_ : "reading the player");
            h.log(h.userdata, EDEN_DSMOD_LOG_INFO, line);
        }
        last_why_ = why_;
    }
    const double nan = std::numeric_limits<double>::quiet_NaN();
    h.publish_i64(h.userdata, "ddv.ready", ready_);
    h.publish_text(h.userdata, "ddv.diag", *why_ ? why_ : "ok");
    h.publish_i64(h.userdata, "map.on", on_);
    h.publish_i64(h.userdata, "map.off", ready_ && !on_);
    h.publish_f64(h.userdata, "map.me_x", on_ ? mx_ : nan);
    h.publish_f64(h.userdata, "map.me_y", on_ ? my_ : nan);
    h.publish_f64(h.userdata, "map.heading", on_ ? heading_ : 0.0);
    h.publish_text(h.userdata, "map.area", area_);
    h.publish_i64(h.userdata, "map.noart", art_ && art_->MissingArt());
}
} // namespace ddv
