// SPDX-FileCopyrightText: Copyright 2026 blocker-3
// SPDX-License-Identifier: GPL-3.0-or-later
#include "fli_map.h"

#include <algorithm>
#include <mutex>
#include <map>
#include <cctype>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <iterator>
#include <optional>
#include <string>
#include <vector>

#include "fli_art.h"
#include "fli_iostore.h"
#include "fli_texture.h"

namespace FliMap {
namespace {

constexpr const char* kContainer = "Game/Content/Paks/pakchunk21-Switch";

struct Entry {
    const char* area;
    bool known;
    Xf xf;
};
// Seeded from device calibration (tools/fantasy-life-i/NOTES.md).
constexpr Entry kAreas[] = {
    // GDSMapMinimap row Map_000100_minimap: world X/Y -17000..17000 over the whole texture; screen up = -X, screen right = -Y.
    {"Map_000100", true, {0.5, 0.5, 0, -1.0 / 34000, 1.0 / 34000, 0}},
};

} // namespace

bool Find(const std::string& area, Xf& out) {
    for (const Entry& e : kAreas)
        if (e.known && area == e.area) {
            out = e.xf;
            return true;
        }
    return false;
}

std::string TexturePath(const std::string& area) {
    if (area.rfind("Map_", 0) != 0 || area.size() < 5)
        return {};
    const std::string id = area.substr(4);
    if (!std::all_of(id.begin(), id.end(), [](char c) { return c >= '0' && c <= '9'; }))
        return {};
    return "Game/Content/Graphics/2D/UI/Map/" + area + "/Tex/tex_map" + id + "_000000.uasset";
}

namespace {
std::mutex survey_mu;
std::vector<std::string> survey_areas;
} // namespace

std::vector<std::string> SurveyAreas() {
    std::lock_guard<std::mutex> lk(survey_mu);
    return survey_areas;
}

void Survey(const EdenDsmodHostApi& host) {
    const auto t0 = std::chrono::steady_clock::now();
    auto log = [](const std::string& m) { FliArt::Diag("survey " + m); }; // fli-research.log (the asset worker's host log is not kept)
    struct Area {
        std::string sheet_chunk, rows, tex_chunk;
        int tex_files = 0;
        bool tex_main = false;
    };
    std::map<std::string, Area> areas;
    auto area_of = [](const std::string& path, const std::string& after) -> std::string {
        const auto p = path.find(after);
        if (p == std::string::npos)
            return {};
        const auto s = p + after.size();
        const auto e = path.find('/', s);
        return e == std::string::npos ? std::string{} : path.substr(s, e - s);
    };
    int chunks = 0, sheets = 0;
    for (int i = 0; i <= 60; ++i) {
        const std::string chunk = "pakchunk" + std::to_string(i) + "-Switch";
        FliIo::Container c;
        if (!c.Open(
                [&host](const std::string& file, std::uint64_t off, void* out, std::size_t n) -> std::size_t {
                    return host.read_romfs ? host.read_romfs(host.userdata, file.c_str(), off, out, n) : 0;
                },
                "Game/Content/Paks/" + chunk))
            continue;
        ++chunks;
        std::vector<std::pair<std::string, std::uint32_t>> sheet_entries;
        c.Walk([&](const std::string& path, std::uint32_t entry) {
            if (const std::string a = area_of(path, "/GameData/Map/"); !a.empty() && a.rfind("Map_", 0) == 0) {
                areas[a];
                if (path.size() > 21 && path.compare(path.size() - 21, 21, "_GDSMapMinimap.uasset") == 0)
                    sheet_entries.push_back({a, entry});
            }
            if (const std::string a = area_of(path, "/UI/Map/"); !a.empty() && a.rfind("Map_", 0) == 0 && path.find("/Tex/tex_map") != std::string::npos) {
                Area& ar = areas[a];
                ++ar.tex_files;
                if (path == TexturePath(a)) {
                    ar.tex_main = true;
                    ar.tex_chunk = chunk;
                }
            }
        });
        for (const auto& [a, entry] : sheet_entries) {
            ++sheets;
            Area& ar = areas[a];
            ar.sheet_chunk = chunk;
            std::vector<std::uint8_t> pkg;
            if (!c.Read(entry, pkg)) {
                ar.rows = "(unreadable)";
                continue;
            }
            // the package's name batch holds the row keys as plain strings (back to back, no separators): collect every
            // run of [A-Za-z0-9_] around "minimap", case ignored
            std::string text(pkg.begin(), pkg.end()), low = text;
            for (char& ch : low)
                ch = static_cast<char>(std::tolower(static_cast<unsigned char>(ch)));
            auto word = [](char ch) { return std::isalnum(static_cast<unsigned char>(ch)) || ch == '_'; };
            std::string found;
            for (std::size_t p = low.find("minimap"); p != std::string::npos; p = low.find("minimap", p + 7)) {
                std::size_t b = p, e = p + 7;
                while (b > 0 && word(text[b - 1]) && p - b < 40)
                    --b;
                while (e < text.size() && word(text[e]) && e - p < 48)
                    ++e;
                const std::string w = text.substr(b, e - b);
                if (found.find(w) == std::string::npos && found.size() < 300)
                    found += (found.empty() ? "" : ",") + w;
            }
            ar.rows = found.empty() ? "(none)" : found;
        }
    }
    std::vector<std::string> ids;
    int rule_ok = 0, no_sheet = 0, no_tex = 0;
    for (const auto& [a, ar] : areas) {
        ids.push_back(a);
        const bool spelled = ar.rows.find(a + "_minimap") != std::string::npos || ar.rows.find("minimap_" + a) != std::string::npos;
        rule_ok += spelled;
        no_sheet += ar.sheet_chunk.empty();
        no_tex += !ar.tex_main;
        log(a + " sheet=" + (ar.sheet_chunk.empty() ? "-" : ar.sheet_chunk) + " rows=" + (ar.rows.empty() ? "-" : ar.rows) + " match=" + (spelled ? "yes" : "NO") +
            " tex=" + (ar.tex_main ? ar.tex_chunk : "-") + " texfiles=" + std::to_string(ar.tex_files));
    }
    const long long ms = std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - t0).count();
    log("done: " + std::to_string(areas.size()) + " areas, " + std::to_string(sheets) + " sheets in " + std::to_string(chunks) + " containers, name matches " +
        std::to_string(rule_ok) + ", without sheet " + std::to_string(no_sheet) + ", without main texture " + std::to_string(no_tex) + ", " + std::to_string(ms) + " ms");
    std::lock_guard<std::mutex> lk(survey_mu);
    survey_areas = std::move(ids);
}

bool Art::LoadMap(const EdenDsmodHostApi& host, const std::string& area, void* receiver, EdenDsmodImageSink sink) {
    const auto t0 = std::chrono::steady_clock::now();
    auto fail = [&](const char* why, bool retry = true) { // retry: an I/O or decode failure is tried again after ~10 s (Status), "not found" never
        {
            std::lock_guard<std::mutex> lk(mu);
            status[area] = 2;
            if (retry && ++tries[area] <= 5)
                retry_at[area] = std::chrono::steady_clock::now() + std::chrono::seconds(10);
            else
                retry_at.erase(area);
        }
        if (host.log) {
            const std::string m = "[fli] map art " + area + ": " + why;
            host.log(host.userdata, EDEN_DSMOD_LOG_INFO, m.c_str());
        }
        return false;
    };
    // "<area>|<texture name>": a research override of the picture (a layer under .../Tex/)
    const auto bar = area.find('|');
    std::string path = TexturePath(area.substr(0, bar));
    if (path.empty())
        return fail("no texture path", false);
    if (bar != std::string::npos)
        path = path.substr(0, path.rfind('/') + 1) + area.substr(bar + 1) + ".uasset";
    const EdenDsmodHostApi h = host; // the worker's copy, valid for this call
    // The map chunk first; an area whose map ships in another chunk is looked up there (once per area, only when the map chunk lacks it).
    std::vector<std::string> order{kContainer, "Game/Content/Paks/pakchunk20-Switch", "Game/Content/Paks/pakchunk29-Switch", "Game/Content/Paks/pakchunk0-Switch"};
    for (int i = 1; i <= 40; ++i)
        if (i != 20 && i != 21 && i != 29)
            order.push_back("Game/Content/Paks/pakchunk" + std::to_string(i) + "-Switch");
    FliIo::Container c;
    std::optional<std::uint32_t> entry;
    int opened = 0;
    for (const std::string& chunk : order) {
        c = FliIo::Container{};
        if (!c.Open(
                [&h](const std::string& file, std::uint64_t off, void* out, std::size_t n) -> std::size_t {
                    return h.read_romfs ? h.read_romfs(h.userdata, file.c_str(), off, out, n) : 0;
                },
                chunk))
            continue;
        ++opened;
        if ((entry = c.Find(path)))
            break;
    }
    if (!opened)
        return fail("container not readable");
    if (!entry)
        return fail(("texture not found: " + path).c_str(), false);
    std::vector<std::uint8_t> pkg, bulk;
    if (!c.Read(*entry, pkg))
        return fail("package read failed");
    if (const auto b = c.Sibling(*entry, FliIo::ChunkType::BulkData))
        c.Read(*b, bulk);
    auto img = FliTex::DecodeTexture(pkg, bulk, kSide);
    if (!img || img->w == 0 || img->h == 0)
        return fail("decode failed");
    // the world box spans exactly kSide x kSide: stretch a non-square or smaller texture to it
    if (img->w != static_cast<std::uint32_t>(kSide) || img->h != static_cast<std::uint32_t>(kSide)) {
        std::vector<std::uint8_t> out(static_cast<std::size_t>(kSide) * kSide * 4);
        for (int y = 0; y < kSide; ++y)
            for (int x = 0; x < kSide; ++x) {
                const std::size_t sx = std::min<std::size_t>(img->w - 1, static_cast<std::size_t>(x) * img->w / kSide);
                const std::size_t sy = std::min<std::size_t>(img->h - 1, static_cast<std::size_t>(y) * img->h / kSide);
                std::copy_n(&img->rgba[(sy * img->w + sx) * 4], 4, &out[(static_cast<std::size_t>(y) * kSide + x) * 4]);
            }
        img->rgba.swap(out);
        img->w = img->h = kSide;
    }
    for (std::size_t i = 3; i < img->rgba.size(); i += 4)
        img->rgba[i] = 255;
    sink(receiver, img->w, img->h, img->rgba.data(), img->rgba.size());
    const long long ms = std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - t0).count();
    {
        std::lock_guard<std::mutex> lk(mu);
        status[area] = 1;
        last_ms = ms;
    }
    if (host.log) {
        const std::string m = "[fli] map art " + area + " ready in " + std::to_string(ms) + " ms";
        host.log(host.userdata, EDEN_DSMOD_LOG_INFO, m.c_str());
    }
    return true;
}

int Art::Status(const std::string& area) const {
    std::lock_guard<std::mutex> lk(mu);
    const auto it = status.find(area);
    if (it == status.end())
        return 0;
    if (it->second == 2) {
        const auto rt = retry_at.find(area);
        if (rt != retry_at.end() && std::chrono::steady_clock::now() >= rt->second) { // a failed read is offered again (the asset want drops to 0 and rises again)
            retry_at.erase(rt);
            status.erase(it);
            return 0;
        }
    }
    return it->second;
}

long long Art::LastMs() const {
    std::lock_guard<std::mutex> lk(mu);
    return last_ms;
}

bool Art::LoadSprite(const std::string& name, void* receiver, EdenDsmodImageSink sink) {
    constexpr int N = 64;
    std::vector<std::uint8_t> px(static_cast<std::size_t>(N) * N * 4, 0);
    auto put = [&](int x, int y, std::uint8_t r, std::uint8_t g, std::uint8_t b, std::uint8_t a) {
        if (x < 0 || y < 0 || x >= N || y >= N)
            return;
        std::uint8_t* p = &px[(static_cast<std::size_t>(y) * N + x) * 4];
        p[0] = r, p[1] = g, p[2] = b, p[3] = a;
    };
    if (name == "player") {
        // an arrow pointing up (north): tip (32,4), base corners (10,58) and (54,58), notch at (32,44)
        auto inside = [](double x, double y, double x0, double y0, double x1, double y1, double x2, double y2) {
            const double d1 = (x - x1) * (y0 - y1) - (x0 - x1) * (y - y1), d2 = (x - x2) * (y1 - y2) - (x1 - x2) * (y - y2),
                         d3 = (x - x0) * (y2 - y0) - (x2 - x0) * (y - y0);
            return !((d1 < 0 || d2 < 0 || d3 < 0) && (d1 > 0 || d2 > 0 || d3 > 0));
        };
        auto arrow = [&](double x, double y) {
            return inside(x, y, 32, 4, 10, 58, 32, 44) || inside(x, y, 32, 4, 32, 44, 54, 58);
        };
        static const int ox[] = {-3, 3, 0, 0, -2, 2, -2, 2}, oy[] = {0, 0, -3, 3, -2, -2, 2, 2};
        for (int y = 0; y < N; ++y)
            for (int x = 0; x < N; ++x) {
                const double fx = x + 0.5, fy = y + 0.5;
                if (!arrow(fx, fy))
                    continue;
                bool edge = false;
                for (int k = 0; k < 8 && !edge; ++k)
                    edge = !arrow(fx + ox[k], fy + oy[k]);
                if (edge)
                    put(x, y, 20, 20, 20, 255);
                else
                    put(x, y, 255, 214, 74, 255);
            }
    } else if (name.size() == 4 && name.rfind("dot", 0) == 0) {
        static const std::uint8_t col[3][3] = {{0xE8, 0x73, 0x5A}, {0x5A, 0xB4, 0xE8}, {0xB4, 0x8A, 0xE8}};
        const int k = std::clamp(name[3] - '0', 0, 2);
        for (int y = 0; y < N; ++y)
            for (int x = 0; x < N; ++x) {
                const double r = std::hypot(x + 0.5 - 32, y + 0.5 - 32);
                if (r <= 24)
                    put(x, y, 255, 255, 255, 255);
                if (r <= 18)
                    put(x, y, col[k][0], col[k][1], col[k][2], 255);
            }
    } else if (name == "blank") {
        for (std::size_t i = 0; i < px.size(); i += 4)
            px[i] = 10, px[i + 1] = 28, px[i + 2] = 31, px[i + 3] = 255;
    } else {
        return false;
    }
    sink(receiver, N, N, px.data(), px.size());
    return true;
}

} // namespace FliMap
