// SPDX-License-Identifier: GPL-3.0-or-later
#include "ddv_reader.h"
#include "core/mods/modules/dsmod_module_sdk.h"
#include "ddv_text.h"
#include "ddv_world.h"
#include <algorithm>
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
// World position and rotation of a managed UnityEngine.Transform: its own local values, then each
// parent's in turn (usually none: characters hang off the scene root, which is the identity).
bool WalkTransform(const EdenDsmodHostApi& h, u64 managed, double& x, double& y, double& z, Quat& rot,
                   const char** step) {
    const u64 native = managed ? Ptr(h, managed + off::ObjectNative) : 0;
    const u64 hierarchy = native ? Ptr(h, native + off::TransformHierarchy) : 0;
    std::int32_t index = -1;
    if (!hierarchy || !Read(h, native + off::TransformIndex, &index, sizeof index) || index < 0)
        return false;
    const u64 local = Ptr(h, hierarchy + off::HierarchyLocal), parents = Ptr(h, hierarchy + off::HierarchyParents);
    if (!local || !parents)
        return false;
    if (step)
        *step = "position";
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
    return true;
}
} // namespace

bool TransformPosition(const EdenDsmodHostApi& h, u64 managed, double& x, double& y, double& z) {
    Quat rot{0, 0, 0, 1};
    return WalkTransform(h, managed, x, y, z, rot, nullptr);
}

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
    double x = 0, y = 0, z = 0;
    Quat rot{0, 0, 0, 1};
    if (!WalkTransform(h, Ptr(h, avatar + off::AvatarTransform), x, y, z, rot, &step))
        return false;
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
    ReadWorld(h, now);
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
    PublishWorld(h);
}

void Reader::ReadWorld(const EdenDsmodHostApi& h, std::chrono::steady_clock::time_point now) {
    using std::chrono::milliseconds;
    // Names and step text come from the player's own files, read on Text's thread: an answer not
    // read yet is asked for now and shows on a later reading.
    const auto villager_name = [&](int id) {
        return text_ && id ? text_->Villager(id).value_or("") : std::string{};
    };
    if (now >= next_tracked_) {
        next_tracked_ = now + milliseconds(500);
        Tracked t;
        quest_on_ = ReadTracked(h, t);
        tracked_mission_ = quest_on_ ? t.mission : 0;
        quest_name_ = text_ && tracked_mission_ ? text_->Quest(tracked_mission_).value_or("") : "";
        lines_.clear();
        target_villager_ = 0;
        for (const Objective& o : t.objectives) {
            if (lines_.size() >= MaxLines)
                break;
            Line line{o.text, {}, o.done};
            if (o.has_amount) {
                char amount[32];
                std::snprintf(amount, sizeof amount, "%.0f/%.0f", o.cur, o.target);
                line.amount = amount;
            }
            if (!o.done && !target_villager_)
                target_villager_ = o.villager;
            lines_.push_back(std::move(line));
        }
    }
    if (now >= next_quests_) {
        next_quests_ = now + milliseconds(1000);
        rows_.clear();
        std::vector<Quest> quests;
        if (const u64 root = text_ ? SystemRootInstance(h) : 0; root && ReadQuests(h, root, quests)) {
            for (const Quest& q : quests) {
                // both asked at once, so a new quest's name and step arrive together
                const auto name = text_->Quest(q.mission);
                const auto step = q.step_key.empty() ? std::nullopt : text_->Step(q.step_key);
                if (!name || name->empty())
                    continue; // the game's own bookkeeping slots have no name
                Row row{*name, {}, q.mission == tracked_mission_ && tracked_mission_ != 0};
                if (step && !step->empty())
                    row.next = FillIn(*step, villager_name(q.villager));
                if (row.tracked)
                    rows_.insert(rows_.begin(), std::move(row));
                else if (rows_.size() < MaxRows)
                    rows_.push_back(std::move(row));
            }
            if (rows_.size() > MaxRows)
                rows_.resize(MaxRows);
        }
    }
    if (now >= next_villagers_) {
        next_villagers_ = now + milliseconds(500);
        pins_.clear();
        std::vector<Villager> vs;
        if (const u64 root = on_ && text_ ? SystemRootInstance(h) : 0; root && ReadVillagers(h, root, vs)) {
            for (const Villager& v : vs) {
                const std::string name = villager_name(v.id);
                if (name.empty() || name[0] == '{' || pins_.size() >= MaxPins)
                    continue; // a pin shows the villager's name: none until the game's files give one
                const double mx = MapScale * v.x + MapOffX, my = MapScale * v.z + MapOffY;
                if (std::abs(mx) > MapHalfW || std::abs(my) > MapHalfH)
                    continue;
                pins_.push_back({mx, my, std::string{PinPrefix} + std::to_string(v.id), v.id});
            }
        }
        // The villager the quest sends you to is drawn last, so another villager's name never hides it.
        std::stable_partition(pins_.begin(), pins_.end(), [&](const Pin& p) { return p.id != target_villager_; });
    }
}

void Reader::PublishWorld(const EdenDsmodHostApi& h) const {
    char key[32];
    h.publish_i64(h.userdata, "q.on", quest_on_);
    h.publish_i64(h.userdata, "q.none", quest_on_ && lines_.empty() && quest_name_.empty());
    h.publish_i64(h.userdata, "q.some", quest_on_ && !(lines_.empty() && quest_name_.empty()));
    h.publish_text(h.userdata, "q.name", quest_name_.c_str());
    h.publish_i64(h.userdata, "q.n", static_cast<std::int64_t>(lines_.size()));
    for (std::size_t i = 0; i < lines_.size(); ++i) {
        std::snprintf(key, sizeof key, "q.t%zu", i);
        h.publish_text(h.userdata, key, lines_[i].text.c_str());
        std::snprintf(key, sizeof key, "q.a%zu", i);
        h.publish_text(h.userdata, key, lines_[i].amount.c_str());
        std::snprintf(key, sizeof key, "q.done%zu", i);
        h.publish_i64(h.userdata, key, lines_[i].done);
        std::snprintf(key, sizeof key, "q.open%zu", i);
        h.publish_i64(h.userdata, key, !lines_[i].done);
    }
    h.publish_i64(h.userdata, "ql.n", static_cast<std::int64_t>(rows_.size()));
    for (std::size_t i = 0; i < rows_.size(); ++i) {
        std::snprintf(key, sizeof key, "ql.name%zu", i);
        h.publish_text(h.userdata, key, rows_[i].name.c_str());
        std::snprintf(key, sizeof key, "ql.next%zu", i);
        h.publish_text(h.userdata, key, rows_[i].next.c_str());
        std::snprintf(key, sizeof key, "ql.tracked%zu", i);
        h.publish_i64(h.userdata, key, rows_[i].tracked);
    }
    const bool pins = on_;
    bool ring = false;
    h.publish_i64(h.userdata, "v.n", pins ? static_cast<std::int64_t>(pins_.size()) : 0);
    for (std::size_t i = 0; pins && i < pins_.size(); ++i) {
        std::snprintf(key, sizeof key, "v%zu.x", i);
        h.publish_f64(h.userdata, key, pins_[i].x);
        std::snprintf(key, sizeof key, "v%zu.y", i);
        h.publish_f64(h.userdata, key, pins_[i].y);
        std::snprintf(key, sizeof key, "v%zu.pic", i);
        h.publish_text(h.userdata, key, pins_[i].pic.c_str());
        if (!ring && target_villager_ && pins_[i].id == target_villager_) {
            ring = true;
            h.publish_f64(h.userdata, "t.x", pins_[i].x);
            h.publish_f64(h.userdata, "t.y", pins_[i].y);
            h.publish_text(h.userdata, "t.pic", "file:img/ring.png");
        }
    }
    // the ring's marker animates, so the map redraws every frame only while this is 1
    h.publish_i64(h.userdata, "t.on", ring);
}
} // namespace ddv
