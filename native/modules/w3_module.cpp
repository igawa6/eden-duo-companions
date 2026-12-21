// SPDX-License-Identifier: GPL-3.0-or-later
#include "w3_module.h"
#include <cmath>
#include <limits>

namespace w3 {

Romfs HostRomfs(const EdenDsmodHostApi* host) {
    Romfs r;
    if (!host || !host->read_romfs)
        return r;
    r.size = [host](std::string_view p) -> std::optional<std::uint64_t> {
        const std::string path{p};
        const std::size_t n = host->read_romfs(host->userdata, path.c_str(), 0, nullptr, 0);
        return n ? std::optional<std::uint64_t>{n} : std::nullopt;
    };
    r.read = [host](std::string_view p, std::uint64_t off, std::uint8_t* out, std::size_t n) {
        const std::string path{p};
        constexpr std::size_t Chunk = 32u << 20;
        while (n > 0) {
            const std::size_t k = std::min(n, Chunk);
            if (host->read_romfs(host->userdata, path.c_str(), off, out, k) != k)
                return false;
            off += k, out += k, n -= k;
        }
        return true;
    };
    return r;
}

Companion::Companion(Romfs romfs, Reader::Clock clock) : art_(std::move(romfs)), reader_(std::move(clock)) {}

void Companion::Sample(const EdenDsmodHostApi& h) {
    const Index* index = art_.Ready();
    Pose pose;
    const bool read = reader_.Read(h, pose);
    const Hub* hub = read ? HubForWorld(pose.world) : nullptr;
    const HubArt* art = index && hub ? index->For(*hub) : nullptr;
    const bool missing = index && index->missing;
    const char* why = !read     ? reader_.Why()
                      : !index  ? "map"
                      : missing ? "files"
                      : !art    ? "no map here"
                                : "ok";
    h.publish_i64(h.userdata, "w3.ready", art != nullptr);
    h.publish_i64(h.userdata, "w3.noart", missing);
    h.publish_i64(h.userdata, "w3.nomap", read && index && !missing && !art);
    h.publish_text(h.userdata, "w3.diag", why);
    if (!art) {
        home_.reset();
        arrow_.reset();
        return;
    }

    std::optional<View> view;
    if (h.get_f64) {
        constexpr double None = std::numeric_limits<double>::quiet_NaN();
        const auto get = [&h](const char* name) { return h.get_f64(h.userdata, name, None); };
        const View v{get("@map_view_cx:hub"), get("@map_view_cy:hub"), get("@map_view_ppw:hub"),
                     get("@map_view_w:hub"), get("@map_view_h:hub")};
        if (std::isfinite(v.cx) && std::isfinite(v.cy) && std::isfinite(v.ppw) && std::isfinite(v.w) && std::isfinite(v.h))
            view = v;
    }
    if (home_hub_ != hub)
        home_.reset(), arrow_.reset();
    const Planned plan = Plan(*art, pose, view, home_);
    const Marker arrow = SteadyMarker(arrow_, {plan.me_x, plan.me_y, plan.yaw, reader_.Now()},
                                      view ? std::optional<double>{view->ppw} : std::nullopt);
    home_ = plan.home;
    arrow_ = arrow;
    home_hub_ = hub;
    h.publish_text(h.userdata, "w3.area", plan.area.c_str());
    h.publish_text(h.userdata, "w3.base", plan.base.c_str());
    h.publish_f64(h.userdata, "w3.x", arrow.x);
    h.publish_f64(h.userdata, "w3.y", arrow.y);
    h.publish_f64(h.userdata, "w3.yaw", arrow.yaw);
    static constexpr const char* Home[4]{"w3.home.x0", "w3.home.y0", "w3.home.x1", "w3.home.y1"};
    for (int i = 0; i < 4; ++i)
        h.publish_f64(h.userdata, Home[i], plan.home[i]);
    for (const auto& o : plan.overlays)
        h.publish_text(h.userdata, o.name.c_str(), o.key.c_str());
    std::string name;
    for (std::size_t i = 0; i < plan.pins.size(); ++i) {
        const std::string slot = "w3.pin." + std::to_string(i) + ".";
        h.publish_f64(h.userdata, (name = slot + "x").c_str(), plan.pins[i].x);
        h.publish_f64(h.userdata, (name = slot + "y").c_str(), plan.pins[i].y);
        h.publish_text(h.userdata, (name = slot + "icon").c_str(), plan.pins[i].icon.c_str());
    }
}

} // namespace w3
