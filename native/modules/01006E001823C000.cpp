// SPDX-FileCopyrightText: Copyright 2026 aaron4567891-prog
// SPDX-License-Identifier: GPL-3.0-or-later
// Sonic Racing CrossWorlds (01006E001823C000) dual-screen companion module.
//
// Reads the race from Unreal Engine 5's own reflection, so field offsets are looked up by name at run time:
//   GUObjectArray (FChunkedFixedUObjectArray, items of 0x14 bytes) and FNamePool are at fixed places in
//   main for the one supported build (v786432, main D2B8094093CE27AE8C624765C054360F);
//   UnionRacerStatusObject (one per racer): Rank, CurrentLapCount, ElapsedRatio, DriverId (EDriverId),
//   IsPlayable, bInGoal, RingCount, CurrentDomainNumber, AppCurrentDomainPosition;
//   UnionRaceInfo: MinutePart / SecondPart / MillimeterSecondPart, IsRaceStateCountdown / OnRace / Finish,
//   RaceCountDownValue.
// The course map is traced from where the racers drive (no course data is read): a grid of visited cells per
// race domain (CrossWorlds moves the race between worlds), drawn by the module as a picture.
// Text uses the console's shared font (sysfont:), rasterised here with stb_truetype.

#include "core/mods/dsmod_module_abi.h"
#include "core/mods/dsmod_module_extensions.h"
#include "core/mods/modules/dsmod_module_sdk.h"

#define STB_TRUETYPE_IMPLEMENTATION
#define STBTT_STATIC
#include "third_party/stb_truetype.h"
#include "cw_assets.h"

#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <mutex>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <vector>

namespace {
using namespace dsmod_sdk::int_types;

constexpr u64 TitleId = UINT64_C(0x01006E001823C000);
constexpr u8 BuildId[16]{0xD2, 0xB8, 0x09, 0x40, 0x93, 0xCE, 0x27, 0xAE,
                         0x8C, 0x62, 0x47, 0x65, 0xC0, 0x54, 0x36, 0x0F};
constexpr u64 ObjArrayOff = 0x8938658; // FChunkedFixedUObjectArray: Objects @0, NumElements @0x14
constexpr u64 NamePoolOff = 0x88e08e8; // FNamePool: CurrentBlock @8, Blocks[] @0x10
constexpr u32 ItemSize = 0x14;
constexpr int MaxRacers = 12;

// map picture (canvas rect of the map widget in the manifest)
constexpr int MapW = 840, MapH = 1080;
constexpr int MapSq = 800, MapPad = 20, MapPadY = 6; // above the item box (bottom right corner, from y 820) and the bottom panels
constexpr double CellCm = 300.0; // trail grid: 3 m

double NowS() {
    using namespace std::chrono;
    return duration<double>(steady_clock::now().time_since_epoch()).count();
}

struct Racer {
    u64 obj{};
    int idx{}, rank{}, lap{}, rings{}, domain{};
    float ratio{};
    int driver{};
    bool player{}, goal{};
    int item{}, item_state{}, item_count{};
    double x{}, y{};
};

struct Trail {
    std::unordered_set<u64> cells;
    double minx{1e30}, maxx{-1e30}, miny{1e30}, maxy{-1e30};
};

struct Module {
    const EdenDsmodHostApi* host{};
    u64 base{};
    // Unreal
    bool names_ok{};
    u32 names_block{}; // the last name block scanned (scans resume there: the pool grows as the game loads)
    double last_names{};
    std::unordered_map<std::string, u32> want; // name -> FName index
    std::unordered_map<u32, std::string> driver_names;
    u64 cls_status{}, cls_raceinfo{}, cls_class{}, enum_driver{};
    struct Off {
        int item = -1, rank = -1, lap = -1, ratio = -1, driver = -1, playable = -1, goal = -1, rings = -1, domain = -1, pos = -1, idx = -1;
        int min = -1, sec = -1, ms = -1, countdown = -1, onrace = -1, finish = -1, cdval = -1;
    } off;
    bool offs_ok{};
    std::vector<u64> status_objs;
    u64 raceinfo{};
    double last_scan{}, last_find{}, last_diag{};
    const char* stage = "start";
    double stage_ms{};
    // launch detection
    int last_count{};
    double count_stable_since{};
    bool booted{};
    // race state
    std::vector<Racer> racers;
    std::unordered_map<int, Trail> trails;
    int view_domain{-1};
    double vx0{}, vy0{}, vscale{1};
    std::mutex trail_mutex; // trails + view, shared with the image worker
    int trail_epoch{}, trail_cells_drawn{};
    double last_trail_publish{};
    // last result (menu page)
    int last_rank{-1};
    std::string last_time;
    // font
    std::mutex font_mutex;
    std::vector<u8> font_rgba;
    int font_w{}, font_h{};
    std::vector<u8> ttf; // the shared font's bytes, for text drawn into pictures
    // game pictures (paks) and the HUD's course map
    std::array<cw::Pak, 64> paks;   // pakchunk<N>-Switch.pak, opened when first needed
    std::array<int, 64> pak_state{}; // 0 not tried, 1 open, 2 absent
    std::mutex pak_mutex;
    int hud_hidden{};
    // character select
    std::vector<u64> sel_windows;
    std::vector<int> sel_chars;  // each grid button's EDriverId
    u64 sel_buttons_ptr{};
    int sel_focus{-1}, sel_target{-1};
    double sel_press_at{}, sel_target_at{};
    bool sel_confirm{};
    std::vector<u64> all_images;        // every Image widget (from the last scan)
    std::vector<u64> sel_images;        // the pictures of the select window (the grid on the top screen)
    std::unordered_map<u64, u8> sel_shown_as;
    u64 sel_images_for{};
    size_t sel_hide_at{};
    int sel_hidden{};
    int kart_moved{};
    double last_mapview{}, last_dots{};
    std::array<s64, 12> dot_x{}, dot_y{};
    std::mutex img_mutex;
    std::unordered_map<std::string, cw::Image> icons; // decoded portraits by code
    u64 hud_map{};                                     // the race HUD's course map widget (a UnionRaceMinimap)
    u64 hud_map_cls{};                                 // its class when it was found: a freed widget is not written to
    double last_restore{};
    std::vector<u64> raceinfos, huds;                  // every candidate; the live one is picked each tick
    const char* map_why = "";
    std::unordered_map<u64, u32> class_names;          // a class object's FName, read once
    struct MapView { bool ok{}; std::string tex; double size{70000}, ox{}, oy{}, angle{}; bool mirror{}; } mapv;
    struct MapOff { int image = -1, brush = -1, rate = -1, angle = -1, offset = -1, mirror = -1; } moff;
};

// ---- guest reads ---------------------------------------------------------------------------------
template <class T> bool Rd(const EdenDsmodHostApi& h, u64 at, T& out) {
    return dsmod_sdk::ReadGuest<dsmod_sdk::MissingIsMapped::AssumeMapped>(h, at, &out, sizeof(T));
}
u64 Rq(const EdenDsmodHostApi& h, u64 at) { u64 v{}; return Rd(h, at, v) ? v : 0; }
u32 Rw(const EdenDsmodHostApi& h, u64 at) { u32 v{}; return Rd(h, at, v) ? v : 0; }

// ---- FNamePool ------------------------------------------------------------------------------------
// Entry: u16 header (wide bit 0, length bits 6..15), then the characters; offsets in units of 2 bytes.
bool ScanNames(Module& m) {
    const auto& h = *m.host;
    const u64 pool = m.base + NamePoolOff;
    const u32 cur = Rw(h, pool + 8);
    if (cur == 0 || cur > 8192) return false;
    std::vector<u8> blk(0x40000);
    for (u32 b = m.names_block; b <= cur; ++b) {
        const u64 bp = Rq(h, pool + 0x10 + b * 8ull);
        if (!bp) continue;
        size_t got = 0;
        for (; got < blk.size(); got += 0x1000)
            if (!dsmod_sdk::ReadGuest<dsmod_sdk::MissingIsMapped::AssumeMapped>(h, bp + got, blk.data() + got, 0x1000)) break;
        for (size_t off = 0; off + 2 <= got;) {
            const u32 hd = blk[off] | blk[off + 1] << 8, wide = hd & 1, n = hd >> 6;
            if (n == 0) break;
            const size_t bytes = wide ? n * 2 : n;
            if (off + 2 + bytes > got) break;
            if (!wide) {
                std::string s(reinterpret_cast<const char*>(&blk[off + 2]), n);
                if (auto it = m.want.find(s); it != m.want.end()) it->second = (b << 16) | u32(off / 2);
            }
            off = (off + 2 + bytes + 1) & ~size_t(1);
        }
    }
    m.names_block = cur;
    if (m.want["None"] != 0) return false; // block 0 starts with "None"
    return m.want["UnionRacerStatusObject"] != UINT32_MAX && m.want["Class"] != UINT32_MAX;
}
std::string NameText(Module& m, u32 idx) {
    const auto& h = *m.host;
    const u64 bp = Rq(h, m.base + NamePoolOff + 0x10 + (idx >> 16) * 8ull);
    if (!bp) return {};
    const u64 e = bp + (idx & 0xffff) * 2ull;
    u16 hd{};
    if (!Rd(h, e, hd) || (hd & 1)) return {};
    const u32 n = hd >> 6;
    if (n == 0 || n > 1024) return {};
    std::string s(n, '\0');
    if (!dsmod_sdk::ReadGuest<dsmod_sdk::MissingIsMapped::AssumeMapped>(h, e + 2, s.data(), n)) return {};
    return s;
}

// ---- objects ---------------------------------------------------------------------------------------
template <class F> void ForEachObject(Module& m, F&& f) {
    const auto& h = *m.host;
    const u64 arr = m.base + ObjArrayOff;
    const u64 chunks = Rq(h, arr);
    const s32 num = s32(Rw(h, arr + 0x14));
    if (!chunks || num <= 0 || num > 8000000) return;
    std::vector<u8> chunk(size_t(0x10000) * ItemSize);
    for (s32 c = 0; c * 0x10000 < num; ++c) {
        const u64 cp = Rq(h, chunks + c * 8ull);
        if (!cp) continue;
        const s32 n = std::min<s32>(0x10000, num - c * 0x10000);
        if (!dsmod_sdk::ReadGuest<dsmod_sdk::MissingIsMapped::AssumeMapped>(h, cp, chunk.data(), size_t(n) * ItemSize)) continue;
        for (s32 i = 0; i < n; ++i) {
            u64 obj;
            std::memcpy(&obj, &chunk[size_t(i) * ItemSize], 8);
            if (obj) f(obj);
        }
    }
}
int ObjectCount(Module& m) { return s32(Rw(*m.host, m.base + ObjArrayOff + 0x14)); }

// UObject: ClassPrivate @0x10, NamePrivate @0x18
void FindClasses(Module& m) {
    const auto& h = *m.host;
    const u32 n_status = m.want["UnionRacerStatusObject"], n_info = m.want["UnionRaceInfo"], n_class = m.want["Class"],
              n_enum = m.want["EDriverId"];
    std::vector<std::pair<u64, u32>> named;
    ForEachObject(m, [&](u64 o) {
        const u32 nm = Rw(h, o + 0x18);
        if (nm == n_status || nm == n_info || nm == n_enum || nm == n_class) named.emplace_back(o, nm);
    });
    // the class object "Class": an object named Class whose class is itself
    for (auto& [o, nm] : named)
        if (nm == n_class && Rq(h, o + 0x10) == o) m.cls_class = o;
    for (auto& [o, nm] : named) {
        const u64 c = Rq(h, o + 0x10);
        if (nm == n_status && c == m.cls_class) m.cls_status = o;
        if (nm == n_info && c == m.cls_class) m.cls_raceinfo = o;
        if (nm == n_enum && c && Rw(h, c + 0x18) == m.want["Enum"]) m.enum_driver = o;
    }
}

// UStruct: SuperStruct @0x40, ChildProperties @0x50; FField: Next @0x18, Name @0x20; FProperty: Offset @0x44
std::unordered_map<std::string, int> g_field_cache;
int FieldOffsetUncached(Module& m, u64 cls, const char* name);
int FieldOffset(Module& m, u64 cls, const char* name) {
    char k[160];
    std::snprintf(k, sizeof k, "%llx/%s", (unsigned long long)cls, name);
    if (auto it = g_field_cache.find(k); it != g_field_cache.end()) return it->second;
    const int o = FieldOffsetUncached(m, cls, name);
    if (o >= 0) g_field_cache[k] = o;
    return o;
}
int FieldOffsetUncached(Module& m, u64 cls, const char* name) {
    const auto& h = *m.host;
    const u32 want = m.want[name];
    if (want == UINT32_MAX) return -1;
    for (u64 c = cls; c; c = Rq(h, c + 0x40))
        for (u64 f = Rq(h, c + 0x50), guard = 0; f && guard < 4000; f = Rq(h, f + 0x18), ++guard)
            if (Rw(h, f + 0x20) == want) { s32 o{}; return Rd(h, f + 0x44, o) ? o : -1; }
    return -1;
}

std::string Pretty(std::string s) {
    if (auto p = s.find("::"); p != std::string::npos) s = s.substr(p + 2);
    for (const char* suffix : {"Racer"}) {
        const size_t n = std::strlen(suffix);
        if (s.size() > n && s.compare(s.size() - n, n, suffix) == 0) s.resize(s.size() - n);
    }
    if (s == "DrEggman") return "Dr. Eggman";
    if (s.rfind("Extnd", 0) == 0) return "Guest";
    std::string out;
    for (size_t i = 0; i < s.size(); ++i) {
        if (i && std::isupper(static_cast<unsigned char>(s[i])) && std::islower(static_cast<unsigned char>(s[i - 1]))) out += ' ';
        out += s[i];
    }
    return out;
}

// UEnum: Names TArray<TPair<FName, int64>> @0x40
void ReadDriverNames(Module& m) {
    const auto& h = *m.host;
    if (!m.enum_driver) return;
    const u64 p = Rq(h, m.enum_driver + 0x40);
    const s32 n = s32(Rw(h, m.enum_driver + 0x48));
    if (!p || n <= 0 || n > 1024) return;
    for (s32 i = 0; i < n; ++i) {
        const u32 nm = Rw(h, p + i * 16ull);
        s64 v{};
        Rd(h, p + i * 16ull + 8, v);
        const std::string t = NameText(m, nm);
        if (!t.empty()) m.driver_names[u32(v)] = Pretty(t);
    }
}

bool ResolveOffsets(Module& m) {
    auto& o = m.off;
    const u64 s = m.cls_status, r = m.cls_raceinfo;
    o.item = FieldOffset(m, s, "ItemInfo"); o.rank = FieldOffset(m, s, "Rank"); o.lap = FieldOffset(m, s, "CurrentLapCount"); o.ratio = FieldOffset(m, s, "ElapsedRatio");
    o.driver = FieldOffset(m, s, "DriverId"); o.playable = FieldOffset(m, s, "IsPlayable"); o.goal = FieldOffset(m, s, "bInGoal");
    o.rings = FieldOffset(m, s, "RingCount"); o.domain = FieldOffset(m, s, "CurrentDomainNumber");
    o.pos = FieldOffset(m, s, "AppCurrentDomainPosition"); o.idx = FieldOffset(m, s, "RacerIndex");
    if (r) {
        o.min = FieldOffset(m, r, "MinutePart"); o.sec = FieldOffset(m, r, "SecondPart"); o.ms = FieldOffset(m, r, "MillimeterSecondPart");
        o.countdown = FieldOffset(m, r, "IsRaceStateCountdown"); o.onrace = FieldOffset(m, r, "IsRaceStateOnRace");
        o.finish = FieldOffset(m, r, "IsRaceStateFinish"); o.cdval = FieldOffset(m, r, "RaceCountDownValue");
    }
    return o.rank >= 0 && o.lap >= 0 && o.driver >= 0 && o.playable >= 0 && o.pos >= 0;
}

void ScanInstances(Module& m) {
    const auto& h = *m.host;
    std::vector<u64> st;
    u64 ri = 0, hud = 0;
    std::vector<u64> ris, hds;
    const u32 n_default = m.want["Default__UnionRacerStatusObject"], n_default_ri = m.want["Default__UnionRaceInfo"];
    const u32 n_hud = m.want["WBP_Race_HUD_CourseMap_C"], n_hud_def = m.want["Default__WBP_Race_HUD_CourseMap_C"];
    // the HUD widget's class: one class object of that name (class objects are the objects whose class is "Class")
    u64 hud_cls = 0;
    std::vector<u64> hud_objs;
    std::vector<std::pair<u64, u64>> objs;
    ForEachObject(m, [&](u64 o) {
        const u64 c = Rq(h, o + 0x10);
        if (c == m.cls_status && Rw(h, o + 0x18) != n_default) st.push_back(o);
        else if (c == m.cls_raceinfo && m.cls_raceinfo && Rw(h, o + 0x18) != n_default_ri) {
            ris.push_back(o); if (!ri) ri = o;
        } else if (c) objs.emplace_back(o, c);
    });
    // the HUD widget's class (a widget blueprint class, not a plain Class): every distinct class's name, each read once
    m.class_names.clear(); // read afresh each scan: a freed class's address is reused by another (the HUD's widget class loads with the race)
    if (n_hud != UINT32_MAX || m.want["WBP_CharaSelect_Sub_Window_C"] != UINT32_MAX)
        for (auto& [o, c] : objs) {
            auto it = m.class_names.find(c);
            if (it == m.class_names.end()) it = m.class_names.emplace(c, Rw(h, c + 0x18)).first;
            if (it->second == n_hud) hud_cls = c;
        }
    u64 sel_cls = 0;
    const u32 n_sel = m.want["WBP_CharaSelect_Sub_Window_C"], n_sel_def = m.want["Default__WBP_CharaSelect_Sub_Window_C"];
    if (n_sel != UINT32_MAX)
        for (auto& [c, nm] : m.class_names) if (nm == n_sel) { sel_cls = c; break; }
    std::vector<u64> sels;
    if (sel_cls)
        for (auto& [o, c] : objs) if (c == sel_cls && Rw(h, o + 0x18) != n_sel_def) sels.push_back(o);
    m.sel_windows = std::move(sels);
    {   // every Image widget, for hiding the select grid on the top screen
        u64 img_cls = 0;
        const u32 n_img = m.want["Image"];
        for (auto& [c, nm] : m.class_names) if (nm == n_img && Rq(h, c + 0x10) == m.cls_class) { img_cls = c; break; }
        m.all_images.clear();
    }
    if (hud_cls)
        for (auto& [o, c] : objs)
            if (c == hud_cls && Rw(h, o + 0x18) != n_hud_def) {
                if (!hud) hud = o;
                hds.push_back(o);
            }
    m.status_objs = std::move(st);
    m.raceinfo = ri;
    m.hud_map = hud;
    m.raceinfos = std::move(ris); m.huds = std::move(hds);
    (void)hud_objs;
}

// ---- text ------------------------------------------------------------------------------------------
std::string Ordinal(int n) {
    const char* sfx = (n % 100 >= 11 && n % 100 <= 13) ? "th" : n % 10 == 1 ? "st" : n % 10 == 2 ? "nd" : n % 10 == 3 ? "rd" : "th";
    return std::to_string(n) + sfx;
}

// ---- map --------------------------------------------------------------------------------------------
void FitView(Module& m, const Trail& t) {
    const double pad = 2000;
    const double w = std::max(1.0, (t.maxy - t.miny) + 2 * pad), hgt = std::max(1.0, (t.maxx - t.minx) + 2 * pad);
    m.vscale = std::min(MapW / w, MapH / hgt);
    // screen x = world Y, screen y = -world X (top-down, X forward)
    m.vx0 = (t.miny - pad) - (MapW / m.vscale - w) / 2;
    m.vy0 = (t.maxx + pad) + (MapH / m.vscale - hgt) / 2;
}
void ToScreen(const Module& m, double x, double y, double& sx, double& sy) {
    sx = (y - m.vx0) * m.vscale;
    sy = (m.vy0 - x) * m.vscale;
}

// The course map the race HUD shows: its texture (a package path) and the minimap's placement numbers
u64 FieldProp(Module& m, u64 cls, const char* name) {
    const auto& h = *m.host;
    const u32 want = m.want[name];
    if (want == UINT32_MAX) return 0;
    for (u64 c = cls; c; c = Rq(h, c + 0x40))
        for (u64 f = Rq(h, c + 0x50), guard = 0; f && guard < 4000; f = Rq(h, f + 0x18), ++guard)
            if (Rw(h, f + 0x20) == want) return f;
    return 0;
}
void HideTopMap(Module& m, u64 widget) {
    const auto& h = *m.host;
    if (!h.write_memory) return;
    int hidden = 0;
    for (const char* field : {"DMY_CourseMapTexture", "DMY_CourseMapTextureRT"}) {
        const int io = FieldOffset(m, Rq(h, widget + 0x10), field);
        const u64 img = io >= 0 ? Rq(h, widget + io) : 0;
        if (!img) continue;
        const u64 icls = Rq(h, img + 0x10);
        const int bo = FieldOffset(m, icls, "Brush");
        static int da_cached = -1;
        if (da_cached < 0) {
            const u64 bprop = FieldProp(m, icls, "Brush");
            const u64 bstruct = bprop ? Rq(h, bprop + 0x70) : 0; // FStructProperty::Struct
            da_cached = bstruct ? FieldOffset(m, bstruct, "DrawAs") : -1;
        }
        const int da = da_cached;
        if (bo < 0 || da < 0 || da > 0xC0) continue;
        u8 cur{};
        if (!Rd(h, img + bo + da, cur) || cur > 5) continue; // ESlateBrushDrawType: 0 = NoDrawType
        // only while the second screen shows this page: on one screen (or with the pane closed) the game's own map stays
        static std::unordered_map<u64, u8> shown_as;
        const bool aux = !h.get_i64 || h.get_i64(h.userdata, "__aux_present", 1) != 0;
        if (cur != 0) shown_as[img] = cur;
        if (aux) {
            if (cur != 0) { const u8 zero = 0; h.write_memory(h.userdata, img + bo + da, &zero, 1); }
            ++hidden;
        } else if (cur == 0) {
            const auto it = shown_as.find(img);
            const u8 back = it != shown_as.end() ? it->second : u8(3); // 3 = Image
            h.write_memory(h.userdata, img + bo + da, &back, 1);
        }
    }
    m.hud_hidden = hidden;
}
void ReadMapView(Module& m) {
    const auto& h = *m.host;
    Module::MapView v;
    m.mapv = v;
    if (m.huds.empty()) { m.map_why = "no hud widget"; return; }
    const u64 cls = Rq(h, m.huds[0] + 0x10);
    auto& o = m.moff;
    if (o.image < 0 || o.rate < 0 || o.angle < 0 || o.offset < 0) {
        o.image = FieldOffset(m, cls, "DMY_CourseMapTexture"); o.rate = FieldOffset(m, cls, "MinimapCourseRate");
        o.angle = FieldOffset(m, cls, "MinimapCourseAngle"); o.offset = FieldOffset(m, cls, "MinimapCourseOffset");
        o.mirror = FieldOffset(m, cls, "bMirrorCourse");
    }
    if (o.image < 0) { m.map_why = "no image field"; return; }
    if (o.rate < 0 || o.angle < 0 || o.offset < 0) { m.map_why = "no minimap fields"; return; }
    u64 w = 0, img = 0; // two live widgets: the one whose course map image is set
    for (u64 c : m.huds) if (const u64 i = Rq(h, c + o.image)) { w = c; img = i; }
    if (!img) { m.map_why = "image not set"; return; }
    m.hud_map = w;
    m.hud_map_cls = Rq(h, w + 0x10);
    HideTopMap(m, w);
    if (o.brush < 0) o.brush = FieldOffset(m, Rq(h, img + 0x10), "Brush");
    if (o.brush < 0) { m.map_why = "no brush field"; return; }
    const u64 tex = Rq(h, img + o.brush + 0x80); // FSlateBrush::ResourceObject
    if (!tex) { m.map_why = "no texture"; return; }
    const u64 pkg = Rq(h, tex + 0x20);           // the texture's outer: its package, named by its path
    const std::string path = pkg ? NameText(m, Rw(h, pkg + 0x18)) : std::string{};
    if (path.rfind("/Game/", 0) != 0) { m.map_why = "texture path"; return; }
    float rate{}, ang{};
    double off[2]{};
    u8 mir{};
    Rd(h, w + o.rate, rate); Rd(h, w + o.angle, ang);
    dsmod_sdk::ReadGuest<dsmod_sdk::MissingIsMapped::AssumeMapped>(h, w + o.offset, off, sizeof off);
    if (o.mirror >= 0) Rd(h, w + o.mirror, mir);
    if (!(rate > 0.01f && rate < 100.f)) { m.map_why = "rate"; return; }
    v.ok = true; v.tex = "UNION/Content/" + path.substr(6) + ".uexp";
    v.size = 100000.0 / rate; v.ox = off[0]; v.oy = off[1]; v.angle = ang; v.mirror = mir != 0;
    m.mapv = v;
}
// A course position on the HUD map picture, 0..1 each way (the HUD's own placement, checked against the racers on stg1016)
void MapUV(const Module::MapView& v, double x, double y, double& u, double& w) {
    double a = (x + v.ox) / v.size, b = (y + v.oy) / v.size;
    if (v.mirror) b = -b;
    int k = ((int(std::lround(v.angle / 90.0)) % 4) + 4) % 4;
    for (; k > 0; --k) { const double t = a; a = -b; b = t; }
    u = a + 0.5; w = b + 0.5;
}
const char* IconCode(const std::string& n) {
    static const std::pair<const char*, const char*> codes[]{
        {"Sonic", "son"}, {"Tails", "tai"}, {"Knuckles", "knu"}, {"Amy", "amy"}, {"Dr. Eggman", "egg"}, {"Shadow", "sha"},
        {"Rouge", "rou"}, {"Silver", "sil"}, {"Blaze", "bla"}, {"Metal Sonic", "met"}, {"Omega", "ome"}, {"Vector", "vec"},
        {"Espio", "esp"}, {"Charmy", "cha"}, {"Zavok", "zav"}, {"Zazz", "zaz"}, {"Cream", "cre"}, {"Big", "big"},
        {"Eggpawn", "egp"}, {"Sage", "sag"}, {"Jet", "jet"}, {"Wave", "wav"}, {"Storm", "sto"}, {"Super Sonic", "sonSp"},
        {"Werehog", "whg"}, {"Tails Prime", "taiPr"}, {"Knuckles Prime", "knuPr"}, {"Amy Prime", "amyPr"}};
    for (auto& [name, code] : codes) if (n == name) return code;
    for (auto& [name, code] : codes) if (n.rfind(name, 0) == 0 && n.size() > std::strlen(name) && n[std::strlen(name)] == ' ' && std::strcmp(code, "son") != 0) return code;
    return nullptr;
}

// EItemId (v786432): the name shown and the race HUD's icon file (UI_Race_HUD_ItemIcon_<file>), "" when the game has none by that name
struct ItemLook { const char* name; const char* icon; };
const ItemLook Items[]{{"", ""}, {"Ring Pack", "PackagingRing_01"}, {"Homing Punch", "HomingPunch_01"}, {"Drill", "YellowDrill_01"},
    {"Spike Ball", "IronBall_01"}, {"Boost", "WhiteBoost_01"}, {"Monster Truck", "MonsterTruck_01"}, {"King Boom Boo", "SummoningRing_01"},
    {"Rocket Punch", "RocketPunch_01"}, {"King Boost", "WhiteBoostKing_01"}, {"Laser", "CyanLaser_01"}, {"Void", "VioletVoid_01"},
    {"Body Cut", "BodyCut_01"}, {"Slicer", "Slicer_01"}, {"Slime", "Slime_01"}, {"Splash", ""}, {"Dark Chao", "DarkChao_01"}, {"Magnet", ""},
    {"Bomb", "Bomb_01"}, {"Bomb", "Bomb_02"}, {"Bomb", "Bomb_03"}, {"Warp Ring", "WarpRing_01"}, {"Omochao", "OmoChao_01"}, {"Shield", "Shield_01"},
    {"Boost x2", "WhiteBoost_02"}, {"Homing Punch x2", "HomingPunch_02"}, {"Homing Punch x3", "HomingPunch_03"}, {"Rocket Punch x2", "RocketPunch_02"},
    {"Rocket Punch x3", "RocketPunch_03"}, {"Warp Ring", "WarpRing_01"}, {"Weight", "Weight_01"}, {"Item", "Extnd09_01"}};
bool PublishSelect(Module& m);
void PublishRace(Module& m) {
    const auto& h = *m.host;
    auto P = [&](const char* n, s64 v) { h.publish_i64(h.userdata, n, v); };
    auto T = [&](const char* n, const std::string& v) { h.publish_text(h.userdata, n, v.c_str()); };
    char key[64];

    // race clock and state
    int mi = 0, se = 0, ms = 0;
    bool countdown = false, onrace = false, finish = false;
    int cdv = 0;
    for (u64 c : m.raceinfos) { // the live one: a leftover keeps a zero race state
        u8 f[3]{};
        if (m.off.countdown >= 0) Rd(h, c + m.off.countdown, f[0]);
        if (m.off.onrace >= 0) Rd(h, c + m.off.onrace, f[1]);
        if (m.off.finish >= 0) Rd(h, c + m.off.finish, f[2]);
        if (f[0] || f[1] || f[2]) { m.raceinfo = c; break; }
    }
    if (m.raceinfo) {
        const auto& o = m.off;
        s32 v{};
        u8 b{};
        if (o.min >= 0 && Rd(h, m.raceinfo + o.min, v)) mi = v;
        if (o.sec >= 0 && Rd(h, m.raceinfo + o.sec, v)) se = v;
        if (o.ms >= 0 && Rd(h, m.raceinfo + o.ms, v)) ms = v;
        if (o.countdown >= 0 && Rd(h, m.raceinfo + o.countdown, b)) countdown = b;
        if (o.onrace >= 0 && Rd(h, m.raceinfo + o.onrace, b)) onrace = b;
        if (o.finish >= 0 && Rd(h, m.raceinfo + o.finish, b)) finish = b;
        if (o.cdval >= 0 && Rd(h, m.raceinfo + o.cdval, v)) cdv = v;
    }
    char tbuf[32];
    std::snprintf(tbuf, sizeof tbuf, "%d:%02d.%03d", mi, se, std::clamp(ms, 0, 999));

    // racers
    m.racers.clear();
    for (u64 o : m.status_objs) {
        Racer r;
        r.obj = o;
        const auto& f = m.off;
        s32 v{};
        u8 b{};
        float fl{};
        double p[3]{};
        (void)v; (void)b; (void)fl;
        static thread_local std::vector<u8> blk;
        const size_t span = size_t(std::max({f.rank, f.lap, f.rings, f.idx, f.ratio, f.driver, f.playable, f.goal, f.domain, f.pos + 16})) + 8;
        if (span > 0x4000) continue;
        blk.resize(span);
        if (!dsmod_sdk::ReadGuest<dsmod_sdk::MissingIsMapped::AssumeMapped>(h, o, blk.data(), span)) continue;
        u64 cls{};
        std::memcpy(&cls, &blk[0x10], 8);
        if (cls != m.cls_status) continue;
        auto I = [&](int off) { s32 x{}; if (off >= 0) std::memcpy(&x, &blk[off], 4); return x; };
        r.rank = I(f.rank); r.lap = I(f.lap); r.rings = I(f.rings); r.idx = I(f.idx);
        if (f.ratio >= 0) std::memcpy(&r.ratio, &blk[f.ratio], 4);
        if (f.driver >= 0) r.driver = blk[f.driver];
        if (f.playable >= 0) r.player = blk[f.playable];
        if (f.goal >= 0) r.goal = blk[f.goal];
        if (f.domain >= 0) r.domain = blk[f.domain];
        std::memcpy(p, &blk[f.pos], 16); r.x = p[0]; r.y = p[1];
        if (f.item >= 0 && size_t(f.item) + 3 <= span) { r.item = blk[f.item]; r.item_state = blk[f.item + 1]; r.item_count = blk[f.item + 2]; }
        if (r.rank < 0 || r.rank >= 64 || !std::isfinite(r.x) || !std::isfinite(r.y)) continue;
        if (r.x == 0 && r.y == 0 && r.ratio == 0) continue; // a leftover record (menu / previous race), never on the course
        bool dup = false;
        for (auto& o2 : m.racers)
            if (o2.idx == r.idx) { dup = true; if (std::fabs(o2.ratio) < std::fabs(r.ratio)) o2 = r; break; }
        if (!dup) m.racers.push_back(r);
    }
    std::sort(m.racers.begin(), m.racers.end(), [](const Racer& a, const Racer& b) { return a.rank < b.rank; });
    const Racer* me = nullptr;
    for (const auto& r : m.racers) if (r.player) { me = &r; break; }

    const bool in_race = !m.racers.empty() && (countdown || onrace || finish);
    const bool sel = false; // the character select page was taken out (kept in the source, not run)
    P("cw.race", in_race ? 1 : 0);
    P("cw.sel", sel ? 1 : 0);
    P("cw.menu", (!in_race && !sel && m.booted) ? 1 : 0);
    if (!in_race) return;

    // trail: every racer's cell in its domain
    {
        std::lock_guard lk(m.trail_mutex);
        for (const auto& r : m.racers) {
            if (std::fabs(r.x) < 1 && std::fabs(r.y) < 1) continue;
            Trail& t = m.trails[r.domain];
            const s64 cx = s64(std::floor(r.x / CellCm)), cy = s64(std::floor(r.y / CellCm));
            if (t.cells.insert(u64(cx) << 32 ^ u64(u32(cy))).second) {
                t.minx = std::min(t.minx, r.x); t.maxx = std::max(t.maxx, r.x);
                t.miny = std::min(t.miny, r.y); t.maxy = std::max(t.maxy, r.y);
            }
        }
        const int dom = me ? me->domain : (m.racers.empty() ? 0 : m.racers[0].domain);
        Trail& t = m.trails[dom];
        const double now = NowS();
        const int cells = int(t.cells.size());
        if (dom != m.view_domain || (cells != m.trail_cells_drawn && now - m.last_trail_publish > 1.5)) {
            m.view_domain = dom;
            if (cells > 0) FitView(m, t);
            m.trail_cells_drawn = cells;
            m.last_trail_publish = now;
            ++m.trail_epoch;
        }
    }
    if (const double tn = NowS(); tn - m.last_mapview > 1.0) { m.last_mapview = tn; ReadMapView(m); }
    if (m.mapv.ok) T("map.key", "module:cw:map:" + m.mapv.tex);
    else {
        std::snprintf(key, sizeof key, "module:cw:trail:%d:%d", m.view_domain, m.trail_epoch);
        T("map.key", key);
    }

    // header
    T("race.time", tbuf);
    P("race.countdown", countdown && !onrace ? 1 : 0);
    P("race.cd", cdv);
    P("race.finish", finish ? 1 : 0);
    if (me) {
        T("race.pos", Ordinal(me->rank + 1));
        T("race.of", "/ " + std::to_string(m.racers.size()));
        T("race.lap", "LAP " + std::to_string(std::max(1, me->lap + 1)));
        T("race.rings", std::to_string(me->rings));
        // the held item: state 1-2 the roulette, 3 held, 4 in use
        const bool held = me->item > 0 && me->item < int(std::size(Items)) && me->item_state >= 3;
        const bool roll = me->item_state == 1 || me->item_state == 2;
        P("item.v", held ? 1 : 0); P("item.roll", roll ? 1 : 0); P("item.none", !held && !roll ? 1 : 0);
        const ItemLook& il = Items[held ? me->item : 0];
        P("item.pic", held && *il.icon ? 1 : 0); P("item.txt", held && !*il.icon ? 1 : 0);
        T("item.icon", held && *il.icon ? std::string("module:cw:item:") + il.icon : std::string());
        T("item.name", held ? il.name : "");
        if (finish || me->goal) { m.last_rank = me->rank + 1; m.last_time = tbuf; }
    }

    // standings (by rank) and map dots (same order)
    bool move_dots = false;
    if (const double tn = NowS(); tn - m.last_dots > 0.066) { m.last_dots = tn; move_dots = true; }
    for (int i = 0; i < MaxRacers; ++i) {
        const bool v = i < int(m.racers.size());
        std::snprintf(key, sizeof key, "s%d.v", i); P(key, v);
        if (!v) { std::snprintf(key, sizeof key, "d%d.v", i); P(key, 0); continue; }
        const Racer& r = m.racers[i];
        auto nit = m.driver_names.find(u32(r.driver));
        {
            // one text size for every name: the long ones in their short form
            std::string nm = nit != m.driver_names.end() ? nit->second : "Racer";
            std::snprintf(key, sizeof key, "s%d.name", i); T(key, nm);
        }
        std::snprintf(key, sizeof key, "s%d.rank", i); T(key, std::to_string(r.rank + 1));
        std::snprintf(key, sizeof key, "s%d.lap", i); T(key, r.goal ? "GOAL" : "L" + std::to_string(std::max(1, r.lap + 1)));
        std::snprintf(key, sizeof key, "s%d.me", i); P(key, r.player);
        bool have_font;
        { std::lock_guard lk(m.font_mutex); have_font = !m.ttf.empty(); }
        std::snprintf(key, sizeof key, "module:cw:badge:%d:%d", r.driver, have_font ? 1 : 0); // a new key once the font lands
        { char k2[32]; std::snprintf(k2, sizeof k2, "s%d.badge", i); T(k2, key); std::snprintf(k2, sizeof k2, "d%d.badge", i); T(k2, key); }
        std::snprintf(key, sizeof key, "s%d.rings", i); T(key, std::to_string(r.rings));
        if (const char* code = IconCode(nit != m.driver_names.end() ? nit->second : "")) {
            std::snprintf(key, sizeof key, "module:cw:icon:%s:sq", code); { char k2[32]; std::snprintf(k2, sizeof k2, "s%d.icon", i); T(k2, key); }
            std::snprintf(key, sizeof key, "module:cw:icon:%s:round", code); { char k2[32]; std::snprintf(k2, sizeof k2, "d%d.icon", i); T(k2, key); }
        } else {
            char k2[32];
            std::snprintf(k2, sizeof k2, "s%d.icon", i); T(k2, "");
            std::snprintf(k2, sizeof k2, "d%d.icon", i); T(k2, "");
        }
        double sx, sy;
        bool on_map;
        if (m.mapv.ok) {
            double u, w;
            MapUV(m.mapv, r.x, r.y, u, w);
            sx = MapPad + u * MapSq; sy = MapPadY + w * MapSq;
            on_map = r.domain == (me ? me->domain : r.domain) && u >= 0 && u <= 1 && w >= 0 && w <= 1;
        } else {
            std::lock_guard lk(m.trail_mutex);
            ToScreen(m, r.x, r.y, sx, sy);
            on_map = r.domain == m.view_domain && sx >= 0 && sy >= 0 && sx <= MapW && sy <= MapH;
        }
        std::snprintf(key, sizeof key, "d%d.v", i); P(key, on_map && !r.player);
        std::snprintf(key, sizeof key, "d%d.me", i); P(key, on_map && r.player);
        if (move_dots) { m.dot_x[i] = s64(std::lround(sx)); m.dot_y[i] = s64(std::lround(sy)); }
        std::snprintf(key, sizeof key, "d%d.x", i); P(key, m.dot_x[i]);
        std::snprintf(key, sizeof key, "d%d.y", i); P(key, m.dot_y[i]);
        std::snprintf(key, sizeof key, "d%d.n", i); T(key, std::to_string(r.rank + 1));
    }
}

// The character select grid: the buttons of the window's panel (8 a row), each with its EDriverId, and the focused one.
// A tap asks for a cell: the module then asks the page for D-pad presses (nav.*) until the game's cursor is there.
bool PublishSelect(Module& m) {
    const auto& h = *m.host;
    auto P = [&](const char* n, s64 v) { h.publish_i64(h.userdata, n, v); };
    auto T = [&](const char* n, const std::string& v) { h.publish_text(h.userdata, n, v.c_str()); };
    u64 win = 0;
    for (u64 w : m.sel_windows) {
        const int go = FieldOffset(m, Rq(h, w + 0x10), "UniformGridPanelCharaIcon");
        if (go >= 0 && Rq(h, w + go)) { win = w; break; }
    }
    int dir_up = 0, dir_down = 0, dir_left = 0, dir_right = 0, press_a = 0;
    bool ok = false;
    if (win) {
        const int po = FieldOffset(m, Rq(h, win + 0x10), "ButtonsPanel");
        const u64 panel = po >= 0 ? Rq(h, win + po) : 0;
        const u64 pcls = panel ? Rq(h, panel + 0x10) : 0;
        const int bo = pcls ? FieldOffset(m, pcls, "Buttons") : -1, fo = pcls ? FieldOffset(m, pcls, "LastFocusedButtonIndex") : -1;
        if (bo >= 0 && fo >= 0) {
            const u64 ptr = Rq(h, panel + bo);
            const s32 n = s32(Rw(h, panel + bo + 8));
            if (ptr && n > 0 && n <= 64) {
                if (ptr != m.sel_buttons_ptr || int(m.sel_chars.size()) != n) {
                    m.sel_chars.assign(n, -1);
                    for (s32 i = 0; i < n; ++i) {
                        const u64 b = Rq(h, ptr + i * 8ull);
                        const int co = b ? FieldOffset(m, Rq(h, b + 0x10), "CharaIndex") : -1;
                        s32 ci = -1;
                        if (co >= 0) Rd(h, b + co, ci);
                        m.sel_chars[i] = ci;
                    }
                    m.sel_buttons_ptr = ptr;
                }
                s32 focus = -1;
                Rd(h, panel + fo, focus);
                m.sel_focus = focus;
                ok = true;
                const double now = NowS();
                if (m.sel_target >= n || now - m.sel_target_at > 5.0) { m.sel_target = -1; m.sel_confirm = false; }
                if (m.sel_target >= 0 && now - m.sel_press_at > 0.2) {
                    if (focus == m.sel_target) { if (m.sel_confirm) press_a = 1; m.sel_target = -1; m.sel_confirm = false; }
                    else {
                        const int fr = focus / 8, fc = focus % 8, tr = m.sel_target / 8, tc = m.sel_target % 8;
                        // along the row first while the cursor's row has that column, then between rows
                        if (fc != tc && (tr == fr || (fr * 8 + tc) < n)) (tc > fc ? dir_right : dir_left) = 1;
                        else if (fr != tr) (tr > fr ? dir_down : dir_up) = 1;
                        else (tc > fc ? dir_right : dir_left) = 1;
                    }
                    m.sel_press_at = now;
                }
                char key[48];
                for (int i = 0; i < 24; ++i) {
                    const bool v = i < n && m.sel_chars[i] >= 0;
                    std::snprintf(key, sizeof key, "c%d.v", i); P(key, v);
                    std::snprintf(key, sizeof key, "c%d.f", i); P(key, v && i == focus);
                    std::string icon;
                    if (v) {
                        auto nit = m.driver_names.find(u32(m.sel_chars[i]));
                        if (const char* code = IconCode(nit != m.driver_names.end() ? nit->second : "")) icon = std::string("module:cw:icon:") + code + ":sq";
                    }
                    std::snprintf(key, sizeof key, "c%d.icon", i); T(key, icon);
                }
                auto nit = focus >= 0 && focus < n ? m.driver_names.find(u32(m.sel_chars[focus])) : m.driver_names.end();
                T("sel.name", nit != m.driver_names.end() ? nit->second : "");
            }
        }
    }
    // the grid on the top screen: its pictures are not drawn while the second screen shows it (and are put back without one)
    if (ok && h.write_memory) {
        if (m.sel_images_for != win && !m.all_images.empty()) {
            m.sel_images.clear();
            for (u64 img : m.all_images) {
                u64 o = img;
                for (int d = 0; d < 10 && o; ++d) { o = Rq(h, o + 0x20); if (o == win) { m.sel_images.push_back(img); break; } }
            }
            m.sel_images_for = win; m.sel_hide_at = 0; m.sel_hidden = 0;
        }
        static int bo = -1, da = -1;
        if (!m.sel_images.empty() && (bo < 0 || da < 0)) {
            const u64 icls = Rq(h, m.sel_images[0] + 0x10);
            bo = FieldOffset(m, icls, "Brush");
            const u64 bprop = FieldProp(m, icls, "Brush");
            const u64 bstruct = bprop ? Rq(h, bprop + 0x70) : 0;
            da = bstruct ? FieldOffset(m, bstruct, "DrawAs") : -1;
        }
        if (bo >= 0 && da >= 0 && da <= 0xC0 && !m.sel_images.empty()) {
            const bool aux = !h.get_i64 || h.get_i64(h.userdata, "__aux_present", 1) != 0;
            const size_t batch = m.sel_hidden < int(m.sel_images.size()) ? 600 : 120;
            for (size_t k = 0; k < batch; ++k) {
                const u64 img = m.sel_images[m.sel_hide_at % m.sel_images.size()];
                ++m.sel_hide_at;
                u8 cur{};
                if (!Rd(h, img + bo + da, cur) || cur > 5) continue;
                if (cur != 0) m.sel_shown_as[img] = cur;
                if (aux) { if (cur != 0) { const u8 z = 0; h.write_memory(h.userdata, img + bo + da, &z, 1); } ++m.sel_hidden; }
                else if (cur == 0) { const auto it = m.sel_shown_as.find(img); if (it != m.sel_shown_as.end()) h.write_memory(h.userdata, img + bo + da, &it->second, 1); }
            }
        }
    }
    P("nav.up", dir_up); P("nav.down", dir_down); P("nav.left", dir_left); P("nav.right", dir_right); P("nav.a", press_a);
    P("nav.any", dir_up | dir_down | dir_left | dir_right | press_a);
    return ok;
}

void Diag(Module& m, int count) {
    const auto& h = *m.host;
    char d[480];
    std::snprintf(d, sizeof d, "CW: %s (%.0f ms) | names %d status %llx info %llx enum %llx offs %d | objs %d boot %d | records %zu racers %zu raceinfo %llx hud %llx hid %d kart %d map %s",
                  m.stage, m.stage_ms, m.names_ok, (unsigned long long)m.cls_status, (unsigned long long)m.cls_raceinfo, (unsigned long long)m.enum_driver,
                  m.offs_ok, count, m.booted, m.status_objs.size(), m.racers.size(), (unsigned long long)m.raceinfo, (unsigned long long)m.hud_map, m.hud_hidden, m.kart_moved,
                  m.mapv.ok ? m.mapv.tex.c_str() + std::min<size_t>(m.mapv.tex.size(), 40) : m.map_why);
    if (h.log) h.log(h.userdata, EDEN_DSMOD_LOG_WARNING, d);
    h.publish_text(h.userdata, "cw.dbg", d);
}
void SampleBody(Module& m);
void Sample(Module& m) {
    const double now = NowS();
    const double t0 = now;
    SampleBody(m);
    const double ms = (NowS() - t0) * 1000;
    if (ms > m.stage_ms) m.stage_ms = ms;
    if (now - m.last_diag > 5.0) { m.last_diag = now; Diag(m, ObjectCount(m)); m.stage_ms = 0; }
}
void SampleBody(Module& m) {
    const auto& h = *m.host;
    const double now = NowS();
    // launch: the object table still growing at start-up
    const int count = ObjectCount(m);
    if (!m.booted) { // past the boot: the engine's objects have been loaded for a few seconds (in the menus the count never settles)
        if (count <= 60000) m.count_stable_since = now;
        else if (now - m.count_stable_since > 6.0) m.booted = true;
    }
    if (!m.names_ok) {
        if (now - m.last_find < 2.0) { h.publish_i64(h.userdata, "cw.race", 0); return; }
        m.last_find = now;
        m.stage = "names"; m.names_ok = ScanNames(m);
        if (!m.names_ok) return;
    }
    if (!m.cls_status || !m.enum_driver || !m.cls_raceinfo) {
        if (now - m.last_find < 2.0 && m.cls_status) goto have;
        m.last_find = now;
        m.stage = "classes"; FindClasses(m);
        if (m.enum_driver && m.driver_names.empty()) ReadDriverNames(m);
        if (!m.cls_status) { h.publish_i64(h.userdata, "cw.race", 0); h.publish_i64(h.userdata, "cw.menu", m.booted); return; }
    }
have:
    if (now - m.last_names > 5.0 && (m.want["DMY_CourseMapTexture"] == UINT32_MAX || m.want["MinimapCourseRate"] == UINT32_MAX)) {
        m.last_names = now; m.stage = "names again"; ScanNames(m);
        if (m.want["DMY_CourseMapTexture"] != UINT32_MAX) m.moff = Module::MapOff{};
    }
    m.stage = "offsets"; if (!m.offs_ok) m.offs_ok = ResolveOffsets(m);
    if (!m.offs_ok) return;
    bool valid = !m.status_objs.empty() && m.raceinfo;
    for (u64 o : m.status_objs) if (Rq(h, o + 0x10) != m.cls_status) { valid = false; break; }
    if (valid && m.raceinfo && Rq(h, m.raceinfo + 0x10) != m.cls_raceinfo) valid = false;
    const bool need_hud = valid && m.huds.empty();
    if (!valid ? now - m.last_scan > 3.0 : need_hud ? now - m.last_scan > 4.0 : false) {
        m.last_scan = now;
        const size_t before = m.status_objs.size();
        m.stage = "scan"; ScanInstances(m);
        if (m.class_names.size() > 200000) m.class_names.clear();
        if (m.status_objs.empty() && before) {
            std::lock_guard lk(m.trail_mutex);
            m.trails.clear(); m.view_domain = -1; m.trail_cells_drawn = 0;
        }
    }
    m.stage = "publish"; PublishRace(m); m.stage = "ok";
    const std::string last = m.last_rank > 0 ? ("Last race: " + Ordinal(m.last_rank) + "   " + m.last_time) : std::string("Pick a race to start");
    h.publish_text(h.userdata, "menu.last", last.c_str());
}

// ---- pictures ---------------------------------------------------------------------------------------
void Disc(std::vector<u8>& px, int w, int hgt, int cx, int cy, int rad, u32 rgba) {
    for (int y = cy - rad; y <= cy + rad; ++y)
        for (int x = cx - rad; x <= cx + rad; ++x) {
            if (x < 0 || y < 0 || x >= w || y >= hgt) continue;
            const int dx = x - cx, dy = y - cy;
            if (dx * dx + dy * dy > rad * rad) continue;
            u8* p = &px[(size_t(y) * w + x) * 4];
            p[0] = rgba >> 24; p[1] = rgba >> 16; p[2] = rgba >> 8; p[3] = rgba;
        }
}
bool TrailImage(Module& m, std::vector<u8>& px, int& w, int& hgt) {
    w = MapW; hgt = MapH;
    px.assign(size_t(w) * hgt * 4, 0);
    for (int y = 0; y < hgt; ++y)       // light checkerboard, as the Mario Kart 8 Deluxe companion
        for (int x = 0; x < w; ++x) {
            u8* p = &px[(size_t(y) * w + x) * 4];
            const bool dark = ((x / 64) + (y / 64)) & 1;
            p[0] = p[1] = p[2] = dark ? 0xE4 : 0xF2; p[3] = 0xFF;
        }
    std::vector<u64> cells;
    double vx0, vy0, vscale;
    {
        std::lock_guard lk(m.trail_mutex);
        auto it = m.trails.find(m.view_domain);
        if (it == m.trails.end()) return true;
        cells.assign(it->second.cells.begin(), it->second.cells.end());
        vx0 = m.vx0; vy0 = m.vy0; vscale = m.vscale;
    }
    const int rad = std::max(9, int(std::lround(CellCm * vscale * 1.2)));
    for (int pass = 0; pass < 2; ++pass)
        for (u64 c : cells) {
            const double cx = (double(s32(c >> 32)) + 0.5) * CellCm, cy = (double(s32(u32(c))) + 0.5) * CellCm;
            const double sx = (cy - vx0) * vscale, sy = (vy0 - cx) * vscale;
            if (pass == 0) Disc(px, w, hgt, int(sx), int(sy), rad + 4, 0x0D5BA8FF);   // road edge
            else Disc(px, w, hgt, int(sx), int(sy), rad, 0x1E88E5FF);                  // road
        }
    return true;
}

// character colours and initials for the badges (by the name the EDriverId enum gives)
struct Look { const char* name; u32 rgba; const char* ini; };
const Look Looks[]{{"Sonic", 0x1E5EE8FF, "So"}, {"Tails", 0xF59A23FF, "Ta"}, {"Knuckles", 0xD8242CFF, "Kn"}, {"Amy", 0xF06AA8FF, "Am"},
                   {"Dr. Eggman", 0xC8312DFF, "Eg"}, {"Shadow", 0x2B2B33FF, "Sh"}, {"Rouge", 0x9C6BD0FF, "Ro"}, {"Silver", 0x9FB8C8FF, "Si"},
                   {"Blaze", 0x8E3FC2FF, "Bl"}, {"Metal Sonic", 0x26408FFF, "MS"}, {"Omega", 0xB8262BFF, "Om"}, {"Vector", 0x2E9E48FF, "Ve"},
                   {"Espio", 0x7B4BB8FF, "Es"}, {"Charmy", 0xE8C21AFF, "Ch"}, {"Zavok", 0xC0392BFF, "Zv"}, {"Zazz", 0xE85FA8FF, "Zz"},
                   {"Cream", 0xF2B867FF, "Cr"}, {"Big", 0x8460C8FF, "Bi"}, {"Eggpawn", 0xD9502BFF, "EP"}, {"Sage", 0x6E7787FF, "Sa"},
                   {"Jet", 0x2FA35BFF, "Je"}, {"Wave", 0x8A4FC8FF, "Wa"}, {"Storm", 0x6F6F78FF, "St"}, {"Super Sonic", 0xF5C518FF, "SS"},
                   {"Werehog", 0x2A3F7AFF, "Wh"}};
Look LookFor(Module& m, int driver) {
    auto it = m.driver_names.find(u32(driver));
    const std::string n = it != m.driver_names.end() ? it->second : "";
    for (const auto& l : Looks) if (n == l.name) return l;
    for (const auto& l : Looks) if (!n.empty() && n.rfind(l.name, 0) == 0) return l; // "Sonic Racer", "Eggpawn Blue" ...
    static thread_local std::string ini;
    ini = n.size() >= 2 ? n.substr(0, 2) : "?";
    return {"", 0x5B6B82FF, ini.c_str()};
}
void TextInto(Module& m, std::vector<u8>& px, int w, int hgt, const char* text, float size_px, u32 rgba) {
    std::vector<u8> ttf;
    { std::lock_guard lk(m.font_mutex); ttf = m.ttf; }
    if (ttf.empty()) return;
    stbtt_fontinfo fi;
    if (!stbtt_InitFont(&fi, ttf.data(), stbtt_GetFontOffsetForIndex(ttf.data(), 0))) return;
    const float sc = stbtt_ScaleForPixelHeight(&fi, size_px);
    int asc, desc, gap;
    stbtt_GetFontVMetrics(&fi, &asc, &desc, &gap);
    float tw = 0;
    for (const char* c = text; *c; ++c) { int adv, lsb; stbtt_GetCodepointHMetrics(&fi, *c, &adv, &lsb); tw += adv * sc; }
    float pen = (w - tw) / 2;
    const int baseline = int(hgt / 2 + (asc + desc) * sc / 2);
    for (const char* c = text; *c; ++c) {
        int adv, lsb, x0, y0, x1, y1;
        stbtt_GetCodepointHMetrics(&fi, *c, &adv, &lsb);
        stbtt_GetCodepointBitmapBox(&fi, *c, sc, sc, &x0, &y0, &x1, &y1);
        const int gw = x1 - x0, gh = y1 - y0;
        if (gw > 0 && gh > 0) {
            std::vector<u8> bmp(size_t(gw) * gh);
            stbtt_MakeCodepointBitmap(&fi, bmp.data(), gw, gh, gw, sc, sc, *c);
            for (int j = 0; j < gh; ++j)
                for (int i = 0; i < gw; ++i) {
                    const int x = int(pen) + x0 + i, y = baseline + y0 + j;
                    if (x < 0 || y < 0 || x >= w || y >= hgt) continue;
                    const u8 a = bmp[size_t(j) * gw + i];
                    u8* p = &px[(size_t(y) * w + x) * 4];
                    for (int k = 0; k < 3; ++k) p[k] = u8((((rgba >> (24 - 8 * k)) & 0xFF) * a + p[k] * (255 - a)) / 255);
                }
        }
        pen += adv * sc;
    }
}
bool BadgeImage(Module& m, int driver, std::vector<u8>& px, int& w, int& hgt) {
    w = hgt = 96;
    px.assign(size_t(w) * hgt * 4, 0);
    const Look l = LookFor(m, driver);
    Disc(px, w, hgt, 48, 48, 47, 0xFFFFFFFF);  // white ring
    Disc(px, w, hgt, 48, 48, 41, l.rgba);
    const u32 c = l.rgba;
    const int lum = int((c >> 24) * 3 + ((c >> 16) & 0xFF) * 6 + ((c >> 8) & 0xFF)) / 10;
    TextInto(m, px, w, hgt, l.ini, 46.0f, lum > 170 ? 0x1A1A1AFF : 0xFFFFFFFF);
    return true;
}

// ---- game pictures ----
constexpr u64 PakKeyOff = 0x58965f0; // where main keeps the pak's AES key (v786432); read from the game, never stored
// A game file from whichever pak holds it (a pak's names are relative to its mount point: "UNION/Content/..." or "Content/...")
bool ReadGameFile(Module& m, const EdenDsmodHostApi& h, const std::string& name, std::vector<u8>& out) {
    std::lock_guard lk(m.pak_mutex);
    const std::string alt = name.rfind("UNION/", 0) == 0 ? name.substr(6) : name;
    for (int i = 0; i < int(m.paks.size()); ++i) {
        if (m.pak_state[i] == 0) {
            u8 key[32];
            if (!dsmod_sdk::ReadGuest<dsmod_sdk::MissingIsMapped::AssumeMapped>(h, m.base + PakKeyOff, key, sizeof key)) return false;
            char path[80];
            std::snprintf(path, sizeof path, "UNION/Content/Paks/pakchunk%d-Switch.pak", i);
            m.pak_state[i] = m.paks[i].Open(h, path, key) ? 1 : 2;
            std::memset(key, 0, sizeof key);
        }
        if (m.pak_state[i] != 1) continue;
        if (m.paks[i].Has(name)) return m.paks[i].Read(h, name, out);
        if (m.paks[i].Has(alt)) return m.paks[i].Read(h, alt, out);
    }
    return false;
}
bool Portrait(Module& m, const EdenDsmodHostApi& h, const std::string& code, bool round, cw::Image& out) {
    cw::Image src;
    {
        std::lock_guard lk(m.img_mutex);
        if (auto it = m.icons.find(code); it != m.icons.end()) src = it->second;
    }
    if (src.rgba.empty()) {
        const std::string dir = "UNION/Content/01_Union/UI/CharaMachineSelect/CharaSelect/Texture/CharaIcon/UI_CharaIcon_" + code;
        std::vector<u8> uexp;
        if (!ReadGameFile(m, h, dir + "_01.uexp", uexp) && !ReadGameFile(m, h, dir + "_02.uexp", uexp)) return false;
        if (!cw::DecodeTexture(uexp, 256, src)) return false;
        std::lock_guard lk(m.img_mutex);
        m.icons[code] = src;
    }
    const int S = round ? 96 : 128;
    cw::Image sc = cw::Scaled(src, S, S);
    if (!round) { // the portrait on a white tile with rounded corners
        const float rad = 16;
        for (int y = 0; y < S; ++y)
            for (int x = 0; x < S; ++x) {
                u8* q = &sc.rgba[(size_t(y) * S + x) * 4];
                const float dx = std::max({0.f, rad - x, x - (S - 1 - rad)}), dy = std::max({0.f, rad - y, y - (S - 1 - rad)});
                const bool in = dx * dx + dy * dy <= rad * rad;
                const int a = q[3];
                for (int k = 0; k < 3; ++k) q[k] = u8((q[k] * a + 255 * (255 - a)) / 255);
                q[3] = in ? 255 : 0;
            }
    }
    if (round) { // a disc with a white ring, as the Mario Kart 8 Deluxe map markers
        std::vector<u8> px(size_t(S) * S * 4, 0);
        const float c = (S - 1) / 2.0f, r_out = S / 2.0f - 1, r_in = r_out - 6;
        for (int y = 0; y < S; ++y)
            for (int x = 0; x < S; ++x) {
                const float d = std::hypot(x - c, y - c);
                u8* p = &px[(size_t(y) * S + x) * 4];
                const u8* q = &sc.rgba[(size_t(y) * S + x) * 4];
                if (d <= r_in) { // portrait over white
                    const int a = q[3];
                    for (int k = 0; k < 3; ++k) p[k] = u8((q[k] * a + 255 * (255 - a)) / 255);
                    p[3] = 255;
                } else if (d <= r_out) { p[0] = p[1] = p[2] = 255; p[3] = 255; }
                else if (d <= r_out + 1) { p[0] = p[1] = p[2] = 40; p[3] = 160; }
            }
        sc.rgba = std::move(px);
    }
    out = std::move(sc);
    return true;
}
bool CourseMap(Module& m, const EdenDsmodHostApi& h, const std::string& path, cw::Image& out) {
    std::vector<u8> uexp;
    if (!ReadGameFile(m, h, path, uexp)) return false;
    cw::Image tex;
    if (!cw::DecodeTexture(uexp, 1024, tex)) return false;
    const cw::Image sc = cw::Scaled(tex, MapSq, MapSq);
    out.w = MapW; out.h = MapH;
    out.rgba.assign(size_t(MapW) * MapH * 4, 0);
    for (int y = 0; y < MapH; ++y)
        for (int x = 0; x < MapW; ++x) {
            u8* p = &out.rgba[(size_t(y) * MapW + x) * 4];
            const bool dark = ((x / 64) + (y / 64)) & 1;
            p[0] = p[1] = p[2] = dark ? 0xE4 : 0xF2; p[3] = 0xFF;
            const int sx = x - MapPad, sy = y - MapPadY;
            if (sx < 0 || sy < 0 || sx >= MapSq || sy >= MapSq) continue;
            const u8* q = &sc.rgba[(size_t(sy) * MapSq + sx) * 4];
            // the HUD's white road in blue (the game tints it too); the dark finish-line squares stay dark
            const int a = q[3];
            const int lum = (q[0] + q[1] + q[2]) / 3;
            const int rr = 0x1E * lum / 255, gg = 0x88 * lum / 255, bb = 0xE5 * lum / 255;
            p[0] = u8((rr * a + p[0] * (255 - a)) / 255); p[1] = u8((gg * a + p[1] * (255 - a)) / 255); p[2] = u8((bb * a + p[2] * (255 - a)) / 255);
        }
    return true;
}

// <the app's cache folder>/cw_splash_v1.bin, from the process name (the game runs in "<package>:game"); "" when it cannot be told
std::string SplashCachePath() {
    char name[256]{};
    if (FILE* f = std::fopen("/proc/self/cmdline", "rb")) { const size_t n = std::fread(name, 1, sizeof name - 1, f); name[n] = 0; std::fclose(f); }
    std::string pkg = name;
    if (const auto c = pkg.find(':'); c != std::string::npos) pkg.resize(c);
    if (pkg.empty() || pkg.find('/') != std::string::npos) return {};
    return "/data/data/" + pkg + "/cache/cw_splash_v1.bin";
}

// font: printable ASCII from the shared font, white glyphs on a transparent atlas
struct FontOut { std::vector<EdenDsmodFontGlyph> glyphs; int line_h{}; };
bool BuildFont(Module& m, const u8* ttf, size_t size, FontOut& out) {
    stbtt_fontinfo fi;
    if (!stbtt_InitFont(&fi, ttf, stbtt_GetFontOffsetForIndex(ttf, 0))) return false;
    const float px_h = 34.0f;
    const float sc = stbtt_ScaleForPixelHeight(&fi, px_h);
    int asc, desc, gap;
    stbtt_GetFontVMetrics(&fi, &asc, &desc, &gap);
    out.line_h = int(std::lround((asc - desc + gap) * sc));
    const int W = 512, H = 512;
    std::vector<u8> rgba(size_t(W) * H * 4, 0);
    int x = 1, y = 1, row_h = 0;
    for (int cp = 32; cp < 127; ++cp) {
        int adv, lsb, x0, y0, x1, y1;
        stbtt_GetCodepointHMetrics(&fi, cp, &adv, &lsb);
        stbtt_GetCodepointBitmapBox(&fi, cp, sc, sc, &x0, &y0, &x1, &y1);
        const int gw = std::max(0, x1 - x0), gh = std::max(0, y1 - y0);
        if (x + gw + 1 >= W) { x = 1; y += row_h + 1; row_h = 0; }
        if (y + gh + 1 >= H) return false;
        std::vector<u8> bmp(size_t(gw) * gh + 1);
        if (gw && gh) stbtt_MakeCodepointBitmap(&fi, bmp.data(), gw, gh, gw, sc, sc, cp);
        for (int j = 0; j < gh; ++j)
            for (int i = 0; i < gw; ++i) {
                u8* p = &rgba[(size_t(y + j) * W + x + i) * 4];
                p[0] = p[1] = p[2] = 255; p[3] = bmp[size_t(j) * gw + i];
            }
        EdenDsmodFontGlyph g{};
        g.x = u16(x); g.y = u16(y); g.w = u16(gw); g.h = u16(gh);
        g.bearing_x = s16(x0); g.bearing_y = s16(-y0); // the glyph top above the baseline (y0 is negative above it)
        g.advance = u16(std::lround(adv * sc));
        out.glyphs.push_back(g);
        x += gw + 1;
        row_h = std::max(row_h, gh);
    }
    std::lock_guard lk(m.font_mutex);
    m.font_rgba = std::move(rgba); m.font_w = W; m.font_h = H;
    m.ttf.assign(ttf, ttf + size);
    return true;
}

// ---- ABI ----------------------------------------------------------------------------------------------
EdenDsmodBool SupportsBuild(const char* build_id) {
    if (!build_id || std::strlen(build_id) < 16) return EDEN_DSMOD_FALSE;
    char want[33];
    for (int i = 0; i < 16; ++i) std::snprintf(want + i * 2, 3, "%02X", BuildId[i]);
    for (int i = 0; i < 16; ++i)
        if (std::toupper(static_cast<unsigned char>(build_id[i])) != want[i]) return EDEN_DSMOD_FALSE;
    return EDEN_DSMOD_TRUE;
}

void* Create(const EdenDsmodHostApi* host, const char*) {
    try {
        if (!dsmod_sdk::HostAbiMatches(host) || host->title_id != TitleId || !host->read_memory ||
            std::memcmp(host->build_id, BuildId, sizeof BuildId) != 0)
            return nullptr;
        auto* m = new Module{};
        m->base = host->main_base;
        for (const char* n : {"None", "Class", "Enum", "UnionRacerStatusObject", "UnionRaceInfo", "EDriverId",
                              "Default__UnionRacerStatusObject", "Default__UnionRaceInfo", "Rank", "CurrentLapCount",
                              "ElapsedRatio", "DriverId", "IsPlayable", "bInGoal", "RingCount", "CurrentDomainNumber",
                              "AppCurrentDomainPosition", "RacerIndex", "MinutePart", "SecondPart", "MillimeterSecondPart",
                              "IsRaceStateCountdown", "IsRaceStateOnRace", "IsRaceStateFinish", "RaceCountDownValue",
                              "WBP_Race_HUD_CourseMap_C", "DMY_CourseMapTexture", "Brush", "MinimapCourseRate", "MinimapCourseAngle",
                              "MinimapCourseOffset", "bMirrorCourse", "Default__WBP_Race_HUD_CourseMap_C", "DMY_CourseMapTextureRT", "DrawAs", "ItemInfo", "WBP_CharaSelect_Sub_Window_C", "Default__WBP_CharaSelect_Sub_Window_C",
                              "UniformGridPanelCharaIcon", "ButtonsPanel", "Buttons", "LastFocusedButtonIndex", "CharaIndex", "Image", "DMY_3DMachine", "Slot", "LayoutData", "CanvasPanelSlot"})
            m->want[n] = UINT32_MAX;
        return m;
    } catch (...) {
        return nullptr;
    }
}
void Destroy(void* p) { delete static_cast<Module*>(p); }
void SampleCallback(void* p, const EdenDsmodHostApi* host) {
    static bool reported = false;
    try {
        if (!p || !host) return;
        auto* m = static_cast<Module*>(p);
        m->host = host;
        Sample(*m);
    } catch (...) {
        if (!reported && host && host->log) { reported = true; host->log(host->userdata, EDEN_DSMOD_LOG_ERROR, "CrossWorlds companion: sample failed"); }
    }
}
// The host calls this, not the sample, while the second screen is not shown (one-screen device, pane closed, display unplugged):
// the game's own map on the top screen is put back here, since nothing below shows one any more.
void TickCallback(void* p, const EdenDsmodHostApi* host) {
    try {
        if (!p || !host || !host->get_i64 || !host->read_memory) return;
        if (host->get_i64(host->userdata, "__aux_present", 1) != 0) return;
        auto* m = static_cast<Module*>(p);
        const double now = NowS();
        if (now - m->last_restore < 0.5) return;
        m->last_restore = now;
        m->host = host;
        if (!m->hud_map || !m->hud_map_cls || Rq(*host, m->hud_map + 0x10) != m->hud_map_cls) return; // the race HUD is gone
        HideTopMap(*m, m->hud_map);
    } catch (...) {
    }
}
void ConfigureCallback(void*, const EdenDsmodHostExtensions*) {}
EdenDsmodBool ActionCallback(void* p, const char* action, std::int64_t argument) {
    if (!p || !action) return EDEN_DSMOD_FALSE;
    auto* m = static_cast<Module*>(p);
    if (std::strcmp(action, "sel_tap") == 0) { // a cell of the character grid: move the game's cursor there; the focused cell: confirm
        if (argument < 0 || argument >= int(m->sel_chars.size())) return EDEN_DSMOD_FALSE;
        m->sel_confirm = argument == m->sel_focus;
        m->sel_target = int(argument); m->sel_target_at = NowS(); m->sel_press_at = 0;
        return EDEN_DSMOD_TRUE;
    }
    return EDEN_DSMOD_FALSE;
}
EdenDsmodBool LoadImageCallback(void* p, const EdenDsmodHostApi* host, const char* key, void* receiver, EdenDsmodImageSink sink) {
    try {
        if (!p || !key || !sink) return EDEN_DSMOD_FALSE;
        auto* m = static_cast<Module*>(p);
        std::string k = key;
        if (k.rfind("module:", 0) == 0) k = k.substr(7);
        if (k.rfind("cw:trail:", 0) == 0) {
            std::vector<u8> px;
            int w, hgt;
            if (!TrailImage(*m, px, w, hgt)) return EDEN_DSMOD_FALSE;
            sink(receiver, u32(w), u32(hgt), px.data(), px.size());
            return EDEN_DSMOD_TRUE;
        }
        if (k.rfind("cw:icon:", 0) == 0 && host) {
            const std::string rest = k.substr(8);
            const auto colon = rest.rfind(':');
            cw::Image img;
            if (colon == std::string::npos || !Portrait(*m, *host, rest.substr(0, colon), rest.substr(colon + 1) == "round", img)) return EDEN_DSMOD_FALSE;
            sink(receiver, u32(img.w), u32(img.h), img.rgba.data(), img.rgba.size());
            return EDEN_DSMOD_TRUE;
        }
        if (k.rfind("cw:item:", 0) == 0 && host) {
            std::vector<u8> uexp;
            cw::Image tex;
            if (!ReadGameFile(*m, *host, "UNION/Content/01_Union/UI/Race/Texture/ItemIcon/UI_Race_HUD_ItemIcon_" + k.substr(8) + ".uexp", uexp) ||
                !cw::DecodeTexture(uexp, 256, tex)) return EDEN_DSMOD_FALSE;
            const cw::Image img = cw::Scaled(tex, 224, 224);
            sink(receiver, u32(img.w), u32(img.h), img.rgba.data(), img.rgba.size());
            return EDEN_DSMOD_TRUE;
        }
        if (k == "cw:art:splash" && host) { // the title's key art, cropped to the page, with the game's logo over it
            // Composing it reads two of the game's files (the pak's index, 3 MB of BC7), a second or more: the result is kept in
            // the app's own cache folder on this device, so a later start shows it at once
            const std::string cache = SplashCachePath();
            if (!cache.empty()) {
                if (FILE* f = std::fopen(cache.c_str(), "rb")) {
                    u32 hd[3]{};
                    std::vector<u8> px(size_t(1240) * 1080 * 4);
                    const bool ok = std::fread(hd, 4, 3, f) == 3 && hd[0] == 0x31535743 && hd[1] == 1240 && hd[2] == 1080 &&
                                    std::fread(px.data(), 1, px.size(), f) == px.size();
                    std::fclose(f);
                    if (ok) { sink(receiver, 1240, 1080, px.data(), px.size()); return EDEN_DSMOD_TRUE; }
                }
            }
            std::vector<u8> uexp;
            cw::Image art, logo;
            if (!ReadGameFile(*m, *host, "UNION/Content/01_Union/UI/TitleMenu/Texture/UI_KeyVisual_01.uexp", uexp) || !cw::DecodeTextureAny(uexp, art)) return EDEN_DSMOD_FALSE;
            const int W = 1240, H = 1080;
            const int sw = art.w * H / art.h;                 // cover: the full height, the middle of the width
            cw::Image bg = cw::Scaled(art, sw, H);
            std::vector<u8> px(size_t(W) * H * 4);
            const int x0 = (sw - W) / 2;
            for (int y = 0; y < H; ++y) {
                std::memcpy(&px[size_t(y) * W * 4], &bg.rgba[(size_t(y) * sw + x0) * 4], size_t(W) * 4);
                if (y > H - 220) { // darker towards the bottom edge, for the line of text there
                    const int k2 = 255 - (y - (H - 220)) * 170 / 220;
                    for (int x = 0; x < W; ++x) { u8* q = &px[(size_t(y) * W + x) * 4]; q[0] = u8(q[0] * k2 / 255); q[1] = u8(q[1] * k2 / 255); q[2] = u8(q[2] * k2 / 255); }
                }
            }
            for (size_t i = 3; i < px.size(); i += 4) px[i] = 255;
            if (ReadGameFile(*m, *host, "UNION/Content/L10N/en/01_Union/UI/TitleMenu/Texture/UI_TitleMenu_Logo.uexp", uexp) && cw::DecodeTextureAny(uexp, logo)) {
                const int lw = 760, lh = logo.h * lw / logo.w, lx = (W - lw) / 2, ly = 40;
                const cw::Image ls = cw::Scaled(logo, lw, lh);
                for (int y = 0; y < lh; ++y)
                    for (int x = 0; x < lw; ++x) {
                        const u8* q = &ls.rgba[(size_t(y) * lw + x) * 4];
                        u8* d = &px[(size_t(ly + y) * W + lx + x) * 4];
                        const int a2 = q[3];
                        for (int c = 0; c < 3; ++c) d[c] = u8((q[c] * a2 + d[c] * (255 - a2)) / 255);
                    }
            }
            if (!cache.empty()) {
                const std::string tmp = cache + ".tmp";
                if (FILE* f = std::fopen(tmp.c_str(), "wb")) {
                    const u32 hd[3]{0x31535743, u32(W), u32(H)};
                    const bool ok = std::fwrite(hd, 4, 3, f) == 3 && std::fwrite(px.data(), 1, px.size(), f) == px.size();
                    std::fclose(f);
                    if (ok) std::rename(tmp.c_str(), cache.c_str()); else std::remove(tmp.c_str());
                }
            }
            sink(receiver, u32(W), u32(H), px.data(), px.size());
            return EDEN_DSMOD_TRUE;
        }
        if (k.rfind("cw:map:", 0) == 0 && host) {
            cw::Image img;
            if (!CourseMap(*m, *host, k.substr(7), img)) return EDEN_DSMOD_FALSE;
            sink(receiver, u32(img.w), u32(img.h), img.rgba.data(), img.rgba.size());
            return EDEN_DSMOD_TRUE;
        }
        if (k.rfind("cw:badge:", 0) == 0) {
            std::vector<u8> px;
            int w, hgt;
            if (!BadgeImage(*m, std::atoi(k.c_str() + 9), px, w, hgt)) return EDEN_DSMOD_FALSE;
            sink(receiver, u32(w), u32(hgt), px.data(), px.size());
            return EDEN_DSMOD_TRUE;
        }
        if (k == "cw:font") {
            std::lock_guard lk(m->font_mutex);
            if (m->font_rgba.empty()) return EDEN_DSMOD_FALSE;
            sink(receiver, u32(m->font_w), u32(m->font_h), m->font_rgba.data(), m->font_rgba.size());
            return EDEN_DSMOD_TRUE;
        }
        if (k == "cw:dot" || k == "cw:dotme") {
            const int s = 40;
            std::vector<u8> px(size_t(s) * s * 4, 0);
            Disc(px, s, s, s / 2, s / 2, s / 2 - 1, 0x0B0F1AFF);
            Disc(px, s, s, s / 2, s / 2, s / 2 - 5, k == "cw:dot" ? 0xE8ECF4FF : 0xFFC21AFF);
            sink(receiver, s, s, px.data(), px.size());
            return EDEN_DSMOD_TRUE;
        }
        return EDEN_DSMOD_FALSE;
    } catch (...) {
        return EDEN_DSMOD_FALSE;
    }
}
EdenDsmodBool DecodeFontCallback(void* p, const uint8_t* bytes, size_t size, void* receiver, EdenDsmodFontSink sink) {
    try {
        if (!p || !bytes || size < 64 || !sink) return EDEN_DSMOD_FALSE;
        FontOut out;
        if (!BuildFont(*static_cast<Module*>(p), bytes, size, out)) return EDEN_DSMOD_FALSE;
        sink(receiver, u32(out.line_h), 32, out.glyphs.data(), u32(out.glyphs.size()));
        return EDEN_DSMOD_TRUE;
    } catch (...) {
        return EDEN_DSMOD_FALSE;
    }
}

const EdenDsmodModuleApi ModuleApi{EDEN_DSMOD_MODULE_ABI_VERSION,
                                   sizeof(EdenDsmodModuleApi),
                                   0,
                                   EDEN_DSMOD_MODULE_ABI_HASH,
                                   TitleId,
                                   "Sonic Racing CrossWorlds DSMod",
                                   EDEN_DSMOD_CAP_EXTENSIONS | EDEN_DSMOD_CAP_ROMFS_READ | EDEN_DSMOD_CAP_WRITE_MEMORY | EDEN_DSMOD_CAP_SOURCE_PREFIXES |
                                       EDEN_DSMOD_CAP_SOURCE_SYSFONT,
                                   &SupportsBuild,
                                   &Create,
                                   &Destroy,
                                   &SampleCallback,
                                   &TickCallback};
const EdenDsmodModuleExtensions ModuleExtensions{EDEN_DSMOD_EXT_VERSION, sizeof(EdenDsmodModuleExtensions), EDEN_DSMOD_EXT_HASH,
                                                 &ConfigureCallback, &ActionCallback, &LoadImageCallback};
const EdenDsmodFontExtensions FontExtensions{EDEN_DSMOD_FONT_EXT_VERSION, sizeof(EdenDsmodFontExtensions),
                                             EDEN_DSMOD_FONT_EXT_HASH, &DecodeFontCallback};
} // namespace

DSMOD_SDK_EXPORT_MODULE(ModuleApi)
DSMOD_SDK_EXPORT_EXTENSIONS(ModuleExtensions)
DSMOD_SDK_EXPORT_FONT_EXTENSIONS(FontExtensions)
