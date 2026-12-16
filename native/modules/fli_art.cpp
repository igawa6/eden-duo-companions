// SPDX-FileCopyrightText: Copyright 2026 blocker-3
// SPDX-License-Identifier: GPL-3.0-or-later
#include "fli_art.h"

#include <algorithm>
#include <atomic>
#include <cctype>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <set>
#include <utility>

namespace FliArt {
namespace {

constexpr const char* kUi = "Game/Content/Graphics/2D/UI/";

bool Hex(const std::string& s, std::size_t n) {
    return s.size() == n && std::all_of(s.begin(), s.end(), [](unsigned char c) { return std::isxdigit(c) != 0; });
}
bool Digits(const std::string& s) {
    return !s.empty() && std::all_of(s.begin(), s.end(), [](unsigned char c) { return std::isdigit(c) != 0; });
}
std::string Lower(std::string s) {
    for (char& c : s)
        c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    return s;
}

Source Pak(const char* chunk, const std::string& sub, const std::string& stem) {
    return {chunk, std::string(kUi) + sub + stem + ".uasset"};
}

struct Fixed {
    const char* name;
    const char* chunk;
    const char* sub;
    const char* stem;
};
constexpr Fixed kFixed[] = {
    {"panel", "pakchunk29-Switch", "Window/Tex/", "tex_window_000260"},
    {"gauge_track", "pakchunk29-Switch", "Com/Tex/", "tex_com_gauge_001020"},
    {"gauge_hp", "pakchunk29-Switch", "Com/Tex/", "tex_com_gauge_000010"},
    {"gauge_sp", "pakchunk29-Switch", "Com/Tex/", "tex_com_gauge_000020"},
    {"gauge_exp", "pakchunk29-Switch", "Com/Tex/", "tex_com_gauge_000030"},
    {"nameplate", "pakchunk29-Switch", "Character/Tex/", "tex_character_000020"},
    {"mapframe", "pakchunk21-Switch", "Map/Com/Tex/", "tex_map_100600"},
    {"mapmask", "pakchunk21-Switch", "Map/Com/Tex/", "tex_map_100610"},
    {"marker:player", "pakchunk20-Switch", "Icon/Map/", "tex_icon_map_mui000000"},
};

} // namespace

int LifeNumber(const std::string& life_id) {
    std::string d = Lower(life_id);
    if (d.rfind("life", 0) == 0)
        d = d.substr(4);
    if (!Digits(d) || d.size() > 6)
        return 0;
    const int n = std::stoi(d);
    return n >= 1 && n <= 14 ? n : 0;
}

std::string ChrId(const std::string& id) {
    std::string d = Lower(id);
    if (d.rfind("para_", 0) == 0)
        d = d.substr(5);
    if (d.rfind("chr", 0) == 0)
        d = d.substr(3);
    return Hex(d, 6) ? "chr" + d : std::string{};
}

std::string LifeKey(const std::string& life_id) {
    const int n = LifeNumber(life_id);
    return n ? "module:fli:art:life:life" + std::string(n < 10 ? "000" : "00") + std::to_string(n) : std::string{};
}

std::string ChrKey(const std::string& param_id, bool small) {
    const std::string id = ChrId(param_id);
    return id.empty() ? std::string{} : std::string("module:fli:art:") + (small ? "chrs:" : "chr:") + id;
}

std::vector<Source> Resolve(const std::string& name) {
    std::vector<Source> out;
    for (const Fixed& f : kFixed)
        if (name == f.name)
            return {Pak(f.chunk, f.sub, f.stem)};
    if (name == "logo") // the title logo: localized copy first, the plain one as the fallback
        return {{"pakchunk0-Switch", "Game/Content/L10N/en/Graphics/2D/UI/Icon/Logo/tex_icon_logo_000000.uasset"},
                Pak("pakchunk20-Switch", "Icon/Logo/", "tex_icon_logo_000000")};
    const auto colon = name.find(':');
    if (colon == std::string::npos)
        return out;
    const std::string kind = name.substr(0, colon), arg = name.substr(colon + 1);
    if (kind == "marker") {
        if (Digits(arg) && arg.size() == 6)
            out.push_back(Pak("pakchunk20-Switch", "Icon/Map/", "tex_icon_map_mui" + arg));
    } else if (kind == "life") {
        // "life0004" or "life0004/000020": the second part picks another variant of the icon (default 000040)
        const auto slash = arg.find('/');
        const std::string variant = slash == std::string::npos ? "000040" : arg.substr(slash + 1);
        const int n = LifeNumber(arg.substr(0, slash));
        if (n) {
            char id[8];
            if (n <= 4)
                std::snprintf(id, sizeof id, "b%02d", n);
            else if (n <= 7)
                std::snprintf(id, sizeof id, "c%02d", n - 4);
            else if (n == 8)
                std::snprintf(id, sizeof id, "g01");
            else
                std::snprintf(id, sizeof id, "w%02d", n - 8);
            const std::string stem = std::string("tex_icon_life_") + id + "_" + variant;
            // g01 is unlocalized (pakchunk20); the rest ship in the L10N tree of pakchunk0 (the art is language independent)
            out.push_back(Pak("pakchunk20-Switch", "Icon/Life/", stem));
            out.push_back({"pakchunk0-Switch", "Game/Content/L10N/en/Graphics/2D/UI/Icon/Life/" + stem + ".uasset"});
        }
    } else if (kind == "chr" || kind == "chrs") {
        const std::string id = ChrId(arg); // "chrXXXXVV"
        if (!id.empty()) {
            const std::string base = id.substr(0, 7); // "chrXXXX"
            const std::string vv = id.substr(7);
            if (kind == "chr") {
                out.push_back(Pak("pakchunk20-Switch", "Icon/Chr/", "tex_icon_" + id));
                out.push_back(Pak("pakchunk20-Switch", "Icon/Chr/", "tex_icon_" + base + "00"));
            } else {
                // the small set only has variants 10, 12, 13, 14
                const std::string v = vv == "10" || vv == "12" || vv == "13" || vv == "14" ? vv : "10";
                out.push_back(Pak("pakchunk20-Switch", "Icon/Chr_small/", "tex_icon_" + base + v));
                out.push_back(Pak("pakchunk20-Switch", "Icon/Chr_small/", "tex_icon_" + base + "10"));
            }
        }
    }
    return out;
}

namespace {
std::mutex g_log_mu;
#if FLI_RESEARCH
FILE* g_log_file = nullptr;
bool g_log_tried = false;
#endif
} // namespace

void Diag(const std::string& line) {
    std::lock_guard<std::mutex> lk(g_log_mu);
    const std::string l = "[fli] " + line;
    std::fprintf(stderr, "%s\n", l.c_str());
#if FLI_RESEARCH // research builds also append to fli-research.log next to the DM_CTL control file
    if (!g_log_tried) {
        g_log_tried = true;
        if (const char* ctl = std::getenv("DM_CTL")) {
            const std::string c = ctl;
            const auto slash = c.rfind('/');
            if (slash != std::string::npos && slash)
                g_log_file = std::fopen((c.substr(0, slash) + "/fli-research.log").c_str(), "a");
        }
    }
    if (g_log_file) {
        std::fprintf(g_log_file, "%s\n", l.c_str());
        std::fflush(g_log_file);
    }
#endif
}

FliIo::Container* Loader::Chunk(const std::string& chunk) {
    auto it = open.find(chunk);
    if (it == open.end()) {
        auto c = std::make_unique<FliIo::Container>();
        if (!c->Open(read, dir + chunk))
            return nullptr; // not cached: the container may become readable (romfs not yet mounted)
        it = open.emplace(chunk, std::move(c)).first;
    }
    return it->second.get();
}

bool Loader::DecodeAt(const Source& s, FliTex::Image& out, std::string* why) {
    auto fail = [&](const std::string& m) {
        if (why)
            *why = m;
        return false;
    };
    FliIo::Container* cp = Chunk(s.chunk);
    if (!cp)
        return fail("not found");
    FliIo::Container& c = *cp;
    const auto entry = c.Find(s.path);
    if (!entry)
        return fail("not found");
    std::vector<std::uint8_t> pkg, bulk;
    if (!c.Read(*entry, pkg))
        return fail("package read failed: " + s.path);
    if (const auto b = c.Sibling(*entry, FliIo::ChunkType::BulkData))
        c.Read(*b, bulk);
    auto img = FliTex::DecodeTexture(pkg, bulk, 1024);
    if (!img || img->w == 0 || img->h == 0)
        return fail("decode failed: " + s.path);
    out = std::move(*img);
    return true;
}

bool Loader::Decode(const std::string& name, FliTex::Image& out, std::string* why) {
    const auto cands = Resolve(name);
    if (cands.empty()) {
        if (why)
            *why = "unknown art name";
        return false;
    }
    std::string w;
    for (const Source& s : cands) {
        w.clear();
        if (DecodeAt(s, out, &w))
            return true;
        if (w != "not found") {
            if (why)
                *why = w;
            return false;
        }
    }
    if (why)
        *why = "not found";
    return false;
}

bool Loader::DecodeStem(const std::string& stem, FliTex::Image& out, std::string* why) {
    auto it = stem_index.find(stem);
    if (it == stem_index.end()) {
        // search the chunks' directory indexes, the map chunk first
        std::vector<std::string> order{"pakchunk21-Switch", "pakchunk20-Switch", "pakchunk29-Switch", "pakchunk0-Switch"};
        for (int i = 1; i <= 40; ++i)
            if (i != 20 && i != 21 && i != 29)
                order.push_back("pakchunk" + std::to_string(i) + "-Switch");
        for (const std::string& chunk : order) {
            if (walked.count(chunk))
                continue;
            FliIo::Container* c = Chunk(chunk);
            if (!c)
                continue;
            walked.insert(chunk);
            const auto t0 = std::chrono::steady_clock::now();
            int found = 0;
            c->Walk([&](const std::string& path, std::uint32_t) {
                const auto slash = path.rfind('/');
                const std::string f = slash == std::string::npos ? path : path.substr(slash + 1);
                if ((f.rfind("minimap_Map_", 0) == 0 || f.rfind("tex_icon_hugemap_", 0) == 0) && f.size() > 7 && f.compare(f.size() - 7, 7, ".uasset") == 0) {
                    stem_index[f.substr(0, f.size() - 7)] = {chunk, path};
                    ++found;
                }
            });
            Diag("art index " + chunk + ": " + std::to_string(found) + " minimap tiles in " +
                 std::to_string(std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - t0).count()) + " ms");
            it = stem_index.find(stem);
            if (it != stem_index.end())
                break;
        }
    }
    if (it == stem_index.end()) {
        if (why)
            *why = "stem not found: " + stem;
        return false;
    }
    return DecodeAt(it->second, out, why);
}

namespace {

std::mutex g_mu;
EdenDsmodHostApi g_host{};
std::unique_ptr<Loader> g_loader;
std::atomic<int> g_ok{0}, g_bad{0};
std::mutex g_seen_mu;
std::set<std::string> g_seen;            // "ok:<key>" / "bad:<key>" already logged
std::map<std::string, int> g_retries;    // failures per key, for the every-25th retry line

} // namespace

bool Load(const EdenDsmodHostApi& host, const std::string& name, void* receiver, EdenDsmodImageSink sink) {
    std::lock_guard<std::mutex> lk(g_mu);
    g_host = host; // the worker's copy is only valid for this call: the reader goes through the stored one
    if (!g_loader)
        g_loader = std::make_unique<Loader>(
            [](const std::string& file, std::uint64_t off, void* out, std::size_t n) -> std::size_t {
                return g_host.read_romfs ? g_host.read_romfs(g_host.userdata, file.c_str(), off, out, n) : 0;
            },
            "Game/Content/Paks/");
    const auto t0 = std::chrono::steady_clock::now();
    FliTex::Image img;
    std::string why;
    // "hmarker:050020" = tex_icon_hugemap_050020 (the huge maps' own icons, e.g. the active quest area badge), found by file name
    const bool ok = name.rfind("hmarker:", 0) == 0 && Digits(name.substr(8)) && name.size() == 14
                        ? g_loader->DecodeStem("tex_icon_hugemap_" + name.substr(8), img, &why)
                        : g_loader->Decode(name, img, &why);
    if (ok)
        sink(receiver, img.w, img.h, img.rgba.data(), img.rgba.size());
    ++(ok ? g_ok : g_bad);
    {
        std::lock_guard<std::mutex> sk(g_seen_mu);
        const long long ms = std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - t0).count();
        // every failure is logged (key + reason) the first time and then every 25th retry; successes once per key
        const std::string tag = (ok ? "ok:" : "bad:") + name;
        const bool first = g_seen.insert(tag).second;
        const int n = ++g_retries[tag];
        if (first || (!ok && n % 25 == 0)) {
            const std::string m = ok ? "art " + name + " " + std::to_string(img.w) + "x" + std::to_string(img.h) + " in " + std::to_string(ms) + " ms"
                                     : "art LOAD FAILED key=" + name + " reason=" + why + " (x" + std::to_string(n) + ")";
            Diag(m);
            if (host.log)
                host.log(host.userdata, EDEN_DSMOD_LOG_INFO, ("[fli] " + m).c_str());
        }
    }
    return ok;
}

namespace {
std::map<std::string, int> g_huge_status;
std::map<std::string, std::chrono::steady_clock::time_point> g_huge_retry; // failed picture -> when it may be tried again
std::map<std::string, int> g_huge_tries;
std::mutex g_huge_mu;
} // namespace

int HugeStatus(const std::string& arg) {
    std::lock_guard<std::mutex> lk(g_huge_mu);
    const auto it = g_huge_status.find(arg);
    if (it == g_huge_status.end())
        return 0;
    if (it->second == 2) {
        const auto rt = g_huge_retry.find(arg);
        if (rt != g_huge_retry.end() && std::chrono::steady_clock::now() >= rt->second) { // an I/O failure is offered again after ~10 s
            g_huge_retry.erase(rt);
            g_huge_status.erase(it);
            return 0;
        }
    }
    return it->second;
}

static std::string g_huge_dump_dir; // research: where to write each composed huge-map picture (empty = off)
void SetHugeDumpDir(const std::string& dir) {
    std::lock_guard<std::mutex> lk(g_mu);
    g_huge_dump_dir = dir;
}
bool LoadHuge(const EdenDsmodHostApi& host, const std::string& arg, void* receiver, EdenDsmodImageSink sink) {
    std::lock_guard<std::mutex> lk(g_mu);
    g_host = host;
    if (!g_loader)
        g_loader = std::make_unique<Loader>(
            [](const std::string& file, std::uint64_t off, void* out, std::size_t n) -> std::size_t {
                return g_host.read_romfs ? g_host.read_romfs(g_host.userdata, file.c_str(), off, out, n) : 0;
            },
            "Game/Content/Paks/");
    const auto t0 = std::chrono::steady_clock::now();
    auto since = [](std::chrono::steady_clock::time_point t) {
        return std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - t).count();
    };
    std::string why;
    bool ok = false;
    constexpr int kOut = 1024, kHalf = kOut / 2;
    std::vector<std::uint8_t> rgba;
    const auto us = arg.find('_');
    if (us == std::string::npos || !Digits(arg.substr(0, us)) || !Digits(arg.substr(us + 1)) || arg.size() - us > 6) {
        why = "bad key";
    } else {
        const std::string id = arg.substr(0, us);
        const int lt = std::atoi(arg.c_str() + us + 1);
        const int idx[4] = {lt, lt + 1, lt + 12, lt + 13}; // LT, RT, LB, RB
        rgba.assign(static_cast<std::size_t>(kOut) * kOut * 4, 255);
        ok = true;
        for (int t = 0; t < 4 && ok; ++t) {
            char stem[96];
            std::snprintf(stem, sizeof stem, "minimap_Map_%s_parts%03d", id.c_str(), idx[t]);
            FliTex::Image img;
            const auto d0 = std::chrono::steady_clock::now();
            if (!g_loader->DecodeStem(stem, img, &why)) {
                ok = false;
                break;
            }
            Diag(std::string("huge tile ") + stem + " " + std::to_string(img.w) + "x" + std::to_string(img.h) + " in " + std::to_string(since(d0)) + " ms");
            const int ox = (t & 1) * kHalf, oy = (t >> 1) * kHalf;
            for (int y = 0; y < kHalf; ++y)
                for (int x = 0; x < kHalf; ++x) {
                    const std::size_t sx = std::min<std::size_t>(img.w - 1, static_cast<std::size_t>(x) * img.w / kHalf);
                    const std::size_t sy = std::min<std::size_t>(img.h - 1, static_cast<std::size_t>(y) * img.h / kHalf);
                    std::uint8_t* d = &rgba[(static_cast<std::size_t>(oy + y) * kOut + ox + x) * 4];
                    std::copy_n(&img.rgba[(sy * img.w + sx) * 4], 3, d);
                    d[3] = 255;
                }
        }
    }
    if (ok)
        sink(receiver, kOut, kOut, rgba.data(), rgba.size());
    if (ok && !g_huge_dump_dir.empty())
        if (FILE* f = std::fopen((g_huge_dump_dir + "/fli-huge-" + arg + ".rgba").c_str(), "wb")) {
            std::fwrite(rgba.data(), 1, rgba.size(), f);
            std::fclose(f);
        }
    {
        std::lock_guard<std::mutex> hk(g_huge_mu);
        g_huge_status[arg] = ok ? 1 : 2;
        if (!ok && why != "bad key" && ++g_huge_tries[arg] <= 5)
            g_huge_retry[arg] = std::chrono::steady_clock::now() + std::chrono::seconds(10);
        else
            g_huge_retry.erase(arg);
    }
    const std::string m = ok ? "huge map " + arg + " composed in " + std::to_string(since(t0)) + " ms"
                             : "huge map LOAD FAILED " + arg + " reason=" + why;
    Diag(m);
    if (host.log)
        host.log(host.userdata, EDEN_DSMOD_LOG_INFO, ("[fli] " + m).c_str());
    ++(ok ? g_ok : g_bad);
    return ok;
}

bool Ok() {
    return g_ok.load() > 0;
}
int Decoded() {
    return g_ok.load();
}
int Failed() {
    return g_bad.load();
}

void ResetSession() {
    {
        std::lock_guard<std::mutex> lk(g_mu);
        g_loader.reset(); // the pak index is rebuilt from the new session's romfs
        g_host = {};
        g_huge_dump_dir.clear();
    }
    {
        std::lock_guard<std::mutex> lk(g_huge_mu);
        g_huge_status.clear();
        g_huge_retry.clear();
        g_huge_tries.clear();
    }
    {
        std::lock_guard<std::mutex> lk(g_seen_mu);
        g_seen.clear();
        g_retries.clear();
    }
    g_ok = 0;
    g_bad = 0;
}

} // namespace FliArt
