// SPDX-FileCopyrightText: Copyright 2026 blocker-3
// SPDX-License-Identifier: GPL-3.0-or-later
#include "fli_game.h"

#include <algorithm>
#include <atomic>
#include <cctype>
#include <cerrno>
#include <cstdlib>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <ctime>
#include <deque>
#include <functional>
#include <map>
#include <memory>
#include <set>
#include <string>
#include <thread>
#include <tuple>
#include <unordered_map>
#include <vector>

#include "fli_art.h"
#include "fli_map.h"
#include "fli_rt.h"
#include "fli_text.h"
#include "fli_ue.h"

namespace Fli {
namespace {
using u8 = std::uint8_t;
using u32 = std::uint32_t;
using s32 = std::int32_t;
using u64 = std::uint64_t;
using s64 = std::int64_t;

// ---- conventions to flip after the device run --------------------------------------------------------------------
// Radar canvas (520x520, centre 260,260): world +X -> screen right, world +Y -> screen down (UE editor top view).
// EXP to the next level L -> L+1: true = V[L+1]-V[L] (GDSCharaLevelConfig cumulative), false = V[L]-V[L-1]. Unsettled: READY logs both.
constexpr bool kExpStepUsesNextLevel = true;
constexpr const char* kChunk0 = "Game/Content/Paks/pakchunk0-Switch";
constexpr int kRadarSize = 520, kRadarCentre = 260;
constexpr double kRadarUnitsPerPx = 10.0;
constexpr double kRadarXSign = 1.0, kRadarYSign = 1.0;
// map.yaw_deg = fmod(UE yaw + kYawOffsetDeg + 360, 360): 0 = screen up, clockwise.
constexpr double kYawOffsetDeg = 90.0;
// The map widget's view: half the visible side in picture pixels (of FliMap::kSide), and the marker heading offset
// (UE yaw 0 = +X; the picture's up is world -> picture dependent, tuned on the device).
constexpr double kMapViewHalf = 48.0; // picture px of FliMap::kSide (1024; the runtime render target is 2048): the game's HUD minimap shows about 92 render target px (46 here) around the player
constexpr double kMapYawOffsetDeg = 180.0;
// fli.map.rot = kMapRotSign * (camera yaw + 180): the clockwise turn of the map view (the HUD minimap is camera-up)
constexpr double kMapRotSign = -1.0;
// The ring layer (fli.rim.*): marks pinned to the frame ring, kRimR screen px from the round map's centre, turned with the view
// (kRimRotSign: the layer's turn against fli.map.rot). Pinned marks past kRimSnap of the view half go to the ring.
constexpr double kRimR = 264.0, kRimSnap = 240.0 / 264.0, kRimRotSign = 1.0;

// Per-build roots (main-relative). FILL-IN POINT: paste the "[fli] ROOTS" log line's values here to skip the scan.
struct KnownRoots {
    int build; // Fli::BuildFromBytes: 2 = game 2.2.0
    u64 name_blocks, object_array;
};
constexpr KnownRoots kKnownRoots[] = {
    {2, 0x9DC04B8, 0x9E196F0}, // 2.2.0 (found by the scan on device)
    {0, 0, 0},
};
// While the game boots, its engine tables are not filled in yet, so the roots cannot be found. Until kRootsGiveUp has passed
// since the first try, a miss is retried every kRootsRetry and the waiting page keeps saying "Scanning".
constexpr auto kRootsRetry = std::chrono::seconds(2), kRootsGiveUp = std::chrono::seconds(90);

// The one supported build, game 2.2.0: the main NSO build ID, 16 bytes, then zeros to the full 32 (64 hex digits).
constexpr char kBuildHex[] = "6E4502B822CB120486285CE14F16E49000000000000000000000000000000000";

constexpr int kScanBudgetUs = 3000, kSweepBudgetUs = 3000, kJobBudgetUs = 3000;
constexpr int kResearchLineCap = 40000;
constexpr const char* kWatchWords[] = {"status", "param", "party", "member", "life", "job", "exp", "level", "hp", "sp", "map",
                                       "minimap", "area", "field", "player", "chara", "companion", "ally", "buddy"};
// "rsx" research pass (quests, lives, party details): class-name words (case sensitive, matched against the class and every super),
// words that exclude a class, and the HUD widget classes whose text blocks are dumped
constexpr const char* kRsxWords[] = {"GDD", "Quest", "Request", "Life", "Rank", "Equip", "Buff", "Condition", "StatusEffect", "Ailment", "Inventory", "Item",
                                     "Party", "Clock", "Time", "Weather", "Subsystem", "GameInstance", "SaveData", "Progress", "Mission", "Objective", "Navi", "Noun"};
constexpr const char* kRsxSkipWords[] = {"Widget", "Texture", "Material", "Anim", "Mesh", "Sound", "Audio", "Particle", "Niagara", "Montage", "Skeleton",
                                         "Curve", "Font", "Image", "Brush", "Slate"};
constexpr const char* kRsxWidgetWords[] = {"Quest", "Navi", "Mission", "Objective", "Request"};
constexpr const char* kRsxEngineBases[] = {"Object", "Actor", "Pawn", "Character", "Controller", "PlayerController", "ActorComponent", "SceneComponent",
                                           "PrimitiveComponent", "StaticMeshComponent", "SkeletalMeshComponent", "MeshComponent", "Widget", "UserWidget", "Info"};
// objects dumped without truncation: class name, array elements and map pairs shown (the counts are always shown)
struct RsxFullCfg {
    const char* name;
    int arr, map;
};
constexpr RsxFullCfg kRsxFull[] = {{"GDDCharaStatus", 200, 200}, {"GDDPhaseStatus", 50, 50},     {"GDDNpcStatus", 120, 60},     {"GDDDynamicQuestConfig", 30, 30},
                                   {"GDSQuestConfig", 10, 10},   {"GDDInventoryStatus", 40, 40}, {"GDDGuildStatus", 40, 40},    {"GDDRecipeStatus", 3, 3},
                                   {"GDDHugeMapStatus", 20, 20}, {"GDSLifeText", 200, 200},      {"GDSLifeText_Noun", 200, 200}};
constexpr int kRsxMaxLine = 1400;
constexpr const char* kRsxCompWords[] = {"Equip", "StatusEffect", "Buff", "Item", "Status", "Param", "Life", "Chara", "Condition", "Inventory", "Ailment"};
constexpr int kRsxPassLines = 12000, kRsxAutoRuns = 3, kRsxMaxRuns = 10, kRsxPerClass = 3;
[[maybe_unused]] constexpr const char* kPartyWords[] = {"companion", "buddy", "party", "ally", "member"};

std::string Lower(std::string s) {
    for (char& c : s)
        c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    return s;
}
std::string Hex(u64 v) {
    char s[24];
    std::snprintf(s, sizeof s, "%llX", static_cast<unsigned long long>(v));
    return s;
}
std::vector<std::string> Tokens(const std::string& s) {
    std::vector<std::string> out;
    std::string cur;
    auto flush = [&] {
        if (!cur.empty())
            out.push_back(cur);
        cur.clear();
    };
    for (std::size_t i = 0; i < s.size(); ++i) {
        const unsigned char c = static_cast<unsigned char>(s[i]);
        if (!std::isalnum(c)) {
            flush();
            continue;
        }
        if (!cur.empty()) {
            const unsigned char p = static_cast<unsigned char>(s[i - 1]);
            const unsigned char n = i + 1 < s.size() ? static_cast<unsigned char>(s[i + 1]) : 0;
            if ((std::isupper(c) && (std::islower(p) || std::isdigit(p) || (std::isupper(p) && std::islower(n)))) ||
                (std::isdigit(c) && !std::isdigit(p)))
                flush();
        }
        cur += static_cast<char>(std::tolower(c));
    }
    flush();
    return out;
}
bool Has(const std::vector<std::string>& t, std::initializer_list<const char*> any) {
    for (const auto& x : t)
        for (const char* a : any)
            if (x == a)
                return true;
    return false;
}

std::string Utf8(const std::vector<char16_t>& w) {
    std::string out;
    for (std::size_t i = 0; i < w.size(); ++i) {
        u32 c = w[i];
        if (c == 0)
            break;
        if (c >= 0xD800 && c < 0xDC00 && i + 1 < w.size() && w[i + 1] >= 0xDC00 && w[i + 1] < 0xE000)
            c = 0x10000 + ((c - 0xD800) << 10) + (w[++i] - 0xDC00);
        if (c < 0x80)
            out += static_cast<char>(c);
        else if (c < 0x800)
            out += {static_cast<char>(0xC0 | c >> 6), static_cast<char>(0x80 | (c & 0x3F))};
        else if (c < 0x10000)
            out += {static_cast<char>(0xE0 | c >> 12), static_cast<char>(0x80 | ((c >> 6) & 0x3F)), static_cast<char>(0x80 | (c & 0x3F))};
        else
            out += {static_cast<char>(0xF0 | c >> 18), static_cast<char>(0x80 | ((c >> 12) & 0x3F)),
                    static_cast<char>(0x80 | ((c >> 6) & 0x3F)), static_cast<char>(0x80 | (c & 0x3F))};
    }
    return out;
}

enum Slot { HP, HPMAX, SP, SPMAX, LEVEL, EXP, EXPNEXT, LIFE, NAME, NSLOTS };
enum Kind : u8 { KNone, KI8, KU8, KI16, KU16, KI32, KU32, KI64, KF32, KF64, KName, KStr };

Kind KindOf(const std::string& type) {
    if (type == "IntProperty") return KI32;
    if (type == "UInt32Property") return KU32;
    if (type == "Int64Property" || type == "UInt64Property") return KI64;
    if (type == "Int16Property") return KI16;
    if (type == "UInt16Property") return KU16;
    if (type == "Int8Property") return KI8;
    if (type == "ByteProperty" || type == "EnumProperty") return KU8;
    if (type == "FloatProperty") return KF32;
    if (type == "DoubleProperty") return KF64;
    if (type == "NameProperty") return KName;
    if (type == "StrProperty") return KStr;
    return KNone;
}

struct Fld {
    u32 off{};
    Kind kind{KNone};
    int score{-1};
    std::string path;
};
struct Resolved {
    Fld f[NSLOTS];
    int numeric{};
};
struct Flat {
    std::string path, leaf, type;
    u32 off;
    int depth;
};
struct ClassInfo {
    std::string name;
    u32 name_idx{}, gen{}; // the class object's FName index when read, and the sweep generation it was last checked in
    std::vector<std::string> chain;
    bool pawn{}, character{}, engine{}, datatable{}, textblock{}, icon{}, progressbar{}, hud_main{}, hud_sub{}, mapcls{}, imgcls{}, texcls{}, rsx{}, rsxw{}, userwidget{}, mmtop{}, grp_main{}, grp_sub{}, wcomp{}, top_main{}, top_sub{}, widget{};
};
struct PropInfo {
    s64 off{-1};
    std::string type;
    u64 field{};
};

// which slot (if any) a property fills, and how well
int Classify(const Flat& p, Slot& slot) {
    const auto leaf = Tokens(p.leaf), path = Tokens(p.path);
    const Kind k = KindOf(p.type);
    if (k == KNone)
        return -1;
    const bool numeric = k != KName && k != KStr;
    if (Has(path, {"rate", "ratio", "recover", "regen", "percent", "pct", "bonus", "buff", "mult", "scale", "ui", "icon", "text",
                   "color", "widget", "delay", "timer", "time", "span"}))
        return -1;
    const bool max = Has(path, {"max", "maximum"}), next = Has(path, {"next", "need", "required", "req", "total"});
    const bool hp = Has(path, {"hp", "health"}), sp = Has(path, {"sp", "stamina", "mp"});
    const bool exp = Has(path, {"exp", "xp", "experience"}), level = Has(path, {"level", "lv", "lvl"});
    const int tidy = 12 - static_cast<int>(leaf.size()) - 3 * p.depth;
    if (numeric) {
        if (hp && !sp) { slot = max ? HPMAX : HP; return tidy; }
        if (sp && !hp) { slot = max ? SPMAX : SP; return tidy; }
        if (exp && !hp && !sp) {
            if (max && !next) return -1;
            slot = next ? EXPNEXT : EXP;
            return tidy;
        }
        if (level && !exp && !max && !next && !hp && !sp) { slot = LEVEL; return tidy + (Has(leaf, {"level", "lv"}) ? 2 : 0); }
    }
    if (!hp && !sp && !exp && Has(leaf, {"job", "life", "class", "profession", "vocation"}) && !Has(leaf, {"id"}) ) {
        slot = LIFE;
        return tidy;
    }
    if (!numeric && Has(leaf, {"name"}) && !Has(path, {"file", "path", "class", "asset", "tag", "socket", "bone", "folder"})) {
        slot = NAME;
        return tidy + (Has(path, {"character", "chara", "display", "player"}) ? 4 : 0);
    }
    return -1;
}

struct Vals {
    bool has[NSLOTS]{};
    double v[NSLOTS]{};
    std::string text[NSLOTS];
};

// FliText lookups another change adds (ItemName, LifeRankName): resolved at compile time, empty text until the header has them
template <class T>
auto RankNameOf(const T& t, int rank, int) -> decltype(std::string(t.LifeRankName(rank))) {
    return t.LifeRankName(rank);
}
template <class T>
std::string RankNameOf(const T&, int, long) {
    return {};
}

} // namespace

int BuildFromHex(const char* id) {
    if (!id)
        return 0;
    for (std::size_t i = 0; i < sizeof(kBuildHex); ++i) // includes the terminator: the ID must be exactly the 64 digits
        if (std::toupper(static_cast<unsigned char>(id[i])) != static_cast<unsigned char>(kBuildHex[i]))
            return 0;
    return 2;
}

int BuildFromBytes(const u8* id) {
    if (!id)
        return 0;
    char hex[65];
    for (int i = 0; i < 32; ++i)
        std::snprintf(hex + 2 * i, 3, "%02X", id[i]);
    return BuildFromHex(hex);
}

struct Game::Impl {
    using Clock = std::chrono::steady_clock;

    const EdenDsmodHostApi* h{};
    FliUe::Reflection ue;
    FliUe::RootScanner scanner;
    int build{};
    int scan_state{0};
    bool attached{};
    bool scan_started{}, roots_tried{};
    int roots_misses{};
    Clock::time_point roots_first_try{};
    Clock::time_point retry_at{}, sweep_retry_at{}, last_beat{}, last_actors{}, sweep_done_at{}, comps_at{};
    int log_count{};
    int research_lines{};
    bool research_capped{};

    // caches
    std::unordered_map<u64, ClassInfo> classes;
    std::unordered_map<std::string, PropInfo> props;
    std::unordered_map<u64, Resolved> resolved;

    // sweep
    struct Tally {
        int count{};
        u64 first{};
    };
    std::unordered_map<u64, Tally> tally;
    s32 sweep_idx{};
    bool sweeping{}, sweep_done{};
    u64 engine{}, engine_class{};
    std::vector<std::pair<u64, u64>> stat_instances; // (class, object)
    std::vector<u64> icon_objs, datatables, textblocks, progressbars, hud_main, hud_sub, map_objs, img_objs, tex_objs;
    std::vector<u64> hud_wc; // WidgetComponent instances (a "3D" card would be drawn through one)
    std::vector<u64> hud_top_main, hud_top_sub; // live MenuTop_RPG_CharaMain_C / MenuTop_RPG_CharaSub_C: their trees hold the card groups
    std::vector<u64> hud_grp_main, hud_grp_sub; // MenuGroup3D_RPG_CharaMain_C / MenuGroup_RPG_CharaSub_C instances (the cards' own groups)
    std::vector<u64> rsx_widgets; // live quest / navigation / mission user widgets (research pass)
    std::map<u64, std::vector<u64>> rsx_objs; // class -> its first live instances (research pass), rebuilt by every sweep

    // chain
    int stage{-1};
    u64 world{}, pc{}, pawn{}, ps{};
    std::vector<u64> pawn_comps;
    u64 pawn_comps_for{};
    std::string area;
    bool dumped{};

    // party
    u64 party[3]{};
    std::set<u64> logged_pawn_classes;

    std::deque<std::function<void()>> jobs;
    int heartbeat_lines{};

    // Every line goes to the host log and stderr. Research builds (FLI_RESEARCH) also append it to fli-research.log in the
    // folder of the DM_CTL control file and read their trigger files there; normal builds open no files of their own.
    FILE* out_file{};
    std::string log_dir;
    bool dump_req{};
    Clock::time_point dump_poll{};
    bool out_tried{};
    void Log(const std::string& s) {
        const std::string line = "[fli] " + s;
        if (h && h->log)
            h->log(h->userdata, EDEN_DSMOD_LOG_INFO, line.c_str());
        std::fprintf(stderr, "%s\n", line.c_str());
#if FLI_RESEARCH
        if (!out_tried) {
            out_tried = true;
            if (const char* ctl = std::getenv("DM_CTL")) {
                const std::string c = ctl;
                const auto slash = c.rfind('/');
                if (slash != std::string::npos && slash)
                    log_dir = c.substr(0, slash);
            }
            out_file = log_dir.empty() ? nullptr : std::fopen((log_dir + "/fli-research.log").c_str(), "a");
            if (!out_file)
                err = "log file: " + std::string(log_dir.empty() ? "DM_CTL not set" : std::strerror(errno));
        }
#endif
        if (out_file) {
            std::fprintf(out_file, "%s\n", line.c_str());
            std::fflush(out_file);
        }
    }
    std::string err;
    void LogR(const std::string& s) {
        if (!FLI_RESEARCH)
            return;
        if (research_lines >= kResearchLineCap) {
            if (!research_capped) {
                research_capped = true;
                Log("research log cap reached");
            }
            return;
        }
        ++research_lines;
        Log(s);
    }
    static long long Us(Clock::time_point a) {
        return std::chrono::duration_cast<std::chrono::microseconds>(Clock::now() - a).count();
    }

    // ---- reflection helpers ----------------------------------------------------------------------------------
    // Classes are cached by address. Area changes free blueprint classes and load others, which can land at a freed class's address: each
    // sweep generation re-checks an entry's name once and rebuilds it when the address now holds another class.
    u32 class_gen{1};
    const ClassInfo& Info(u64 cls) {
        auto it = classes.find(cls);
        u32 idx{};
        if (it != classes.end()) {
            if (it->second.gen == class_gen)
                return it->second;
            idx = ue.NameIndex(cls);
            if (idx && idx == it->second.name_idx) {
                it->second.gen = class_gen;
                return it->second;
            }
        } else {
            idx = ue.NameIndex(cls);
        }
        ClassInfo ci;
        ci.name_idx = idx;
        ci.gen = idx ? class_gen : 0; // an unreadable name is checked again next time
        ci.name = ue.ObjectName(cls);
        u64 c = cls;
        for (int i = 0; c && i < 24; ++i, c = ue.Super(c))
            ci.chain.push_back(ue.ObjectName(c));
        for (const auto& n : ci.chain) {
            ci.pawn |= n == "Pawn";
            ci.character |= n == "Character";
            ci.engine |= n == "GameEngine";
            ci.datatable |= n == "DataTable";
            ci.textblock |= n.find("TextBlock") != std::string::npos;
            ci.userwidget |= n == "UserWidget";
            ci.widget |= n == "Widget";
            ci.icon |= n == "MapIconMenuLayer" || n == "MiniMapIconWidget" || n.rfind("rpg02_", 0) == 0;
            ci.hud_main |= n == "MenuLayer_RPG_CharaMain_C";
            ci.mmtop |= n == "MenuTop_RPG_MiniMap_C";
            ci.wcomp |= n.find("WidgetComponent") != std::string::npos;
            ci.grp_main |= n == "MenuGroup3D_RPG_CharaMain_C";
            ci.top_main |= n == "MenuTop_RPG_CharaMain_C";
            ci.top_sub |= n == "MenuTop_RPG_CharaSub_C";
            ci.grp_sub |= n == "MenuGroup_RPG_CharaSub_C";
            ci.hud_sub |= n == "MenuLayer_RPG_CharaSub_C";
            ci.progressbar |= n.find("ProgressBar") != std::string::npos || n.find("Gauge") != std::string::npos;
        }
        {
            bool skip = false, hit = false;
            for (const auto& n : ci.chain) {
                for (const char* w : kRsxSkipWords)
                    skip |= n.find(w) != std::string::npos;
                if (n != "Object")
                    for (const char* w : kRsxWords)
                        hit |= n.find(w) != std::string::npos;
            }
            ci.rsx = hit && !skip;
            if (ci.userwidget)
                for (const char* w : kRsxWidgetWords)
                    ci.rsxw |= ci.name.find(w) != std::string::npos;
        }
        {
            static const char* exact[] = {"MapManagerSubsystem", "MapCameraManager", "GDDHugeMapStatus", "BP_MapGlobalParam_C", "MapGlobalParam",
                                          "MapStreamingManager", "SceneMapLaunchDataAsset", "Landscape", "LandscapeProxy", "GDSMapMinimap",
                                          "GDSCraftMiniMapSetting", "GDSHugeMapData", "GDSMapData", "MapEnvManager", "TextureRenderTarget2D",
                                          "SceneCaptureComponent2D", "CanvasRenderTarget2D"};
            const std::string low = Lower(ci.name);
            ci.mapcls = low.find("minimap") != std::string::npos || low.find("texturebuilder") != std::string::npos ||
                        low.find("craftmap") != std::string::npos;
            ci.texcls = ci.name == "Texture2D" || ci.name == "TextureRenderTarget2D" || ci.name == "CanvasRenderTarget2D" ||
                        ci.name == "Texture2DDynamic";
            for (const char* e : exact)
                ci.mapcls |= ci.name == e;
            static const char* imgs[] = {"Image", "CustomImage", "MaterialInstanceDynamic", "RetainerBox", "TextureRenderTarget2D", "CanvasRenderTarget2D",
                                         "SceneCaptureComponent2D", "Border"};
            for (const char* e : imgs)
                ci.imgcls |= ci.name == e;
        }
        if (it != classes.end()) {
            it->second = std::move(ci);
            return it->second;
        }
        return classes.emplace(cls, std::move(ci)).first->second;
    }
    std::string ChainText(u64 cls) {
        std::string s;
        for (const auto& n : Info(cls).chain)
            s += (s.empty() ? "" : ">") + n;
        return s;
    }
    const PropInfo& Prop(u64 cls, const char* name) {
        const std::string key = Hex(cls) + "/" + std::to_string(Info(cls).name_idx) + ":" + name; // per class identity, not just its address
        auto it = props.find(key);
        if (it != props.end())
            return it->second;
        PropInfo pi;
        std::vector<u64> fl;
        FliUe::Reflection::FieldInfo fi;
        u64 c = cls;
        for (int d = 0; c && d < 32 && pi.off < 0; ++d, c = ue.Super(c)) {
            ue.Fields(c, fl);
            for (u64 f : fl)
                if (ue.Field(f, fi) && fi.name == name) {
                    pi = {static_cast<s64>(fi.offset), fi.type, f};
                    break;
                }
        }
        return props.emplace(key, std::move(pi)).first->second;
    }
    bool PlausibleObject(u64 p) {
        return p > 0x10000 && (p & 7) == 0 && ue.Class(p) > 0x10000;
    }
    // A freed UObject still passes PlausibleObject (its memory keeps ClassPrivate). Live also needs the object array to still hold it: its
    // InternalIndex (UObjectBase +0xC) names a slot whose object pointer is the object itself. The EInternalObjectFlags (PendingKill /
    // Unreachable) are not read: the FUObjectItem here is 0x28 bytes, not the stock 0x18, so the flags' offset is not certain.
    // The object array's layout, checked once from the objects themselves: every live UObject's InternalIndex (UObjectBase +0xC in UE 4.27)
    // names its own slot. Try the FUObjectItem strides and keep the one under which sampled slots hold objects that name themselves.
    int live_state{}; // 0 not checked yet, 1 confirmed (Live checks the slot), -1 not confirmed (Live is then PlausibleObject)
    u64 live_off{0xC};
    void CheckObjectLayout() {
        const s32 n = ue.Count();
        if (live_state != 0 || n < 2000)
            return;
        std::vector<s32> samples;
        for (s32 i = 1; i < 600; i += 3)
            samples.push_back(i);
        for (s32 i = 1000; i < n && samples.size() < 400; i += 997)
            samples.push_back(i);
        struct Try { u32 stride; u64 off; int ok, bad; };
        std::vector<Try> tries;
        // the stride: 0x14 on 2.2.0 (packed FUObjectItem; 0x28 read every second object only); the index: +0xC as in stock UE 4.27, searched over the first 0x40 bytes
        std::vector<std::pair<u32, u64>> combos;
        for (u32 stride : {0x14u, 0x18u, 0x28u})
            combos.push_back({stride, 0xC});
        for (u64 off = 0; off < 0x40; off += 4)
            if (off != 0xC)
                combos.push_back({ue.ItemSize(), off});
        for (const auto& [stride, off] : combos) {
            {
                Try t{stride, off, 0, 0};
                for (s32 i : samples) {
                    const u64 o = ue.ObjectWithStride(i, stride);
                    s32 idx{};
                    if (!o || (o & 7) || !ue.Get(o + off, idx))
                        continue;
                    ++(idx == i ? t.ok : t.bad);
                }
                tries.push_back(t);
            }
        }
        std::string line = "object layout check (" + std::to_string(samples.size()) + " slots, item size now 0x" + Hex(ue.ItemSize()) + "):";
        for (s32 i : {1, 2, 3, 100, 1000}) { // raw words of a few objects, to see where this build keeps the index
            const u64 o = ue.Object(i);
            u32 w[16]{};
            if (!o || !ue.Get(o, w))
                continue;
            line += " slot " + std::to_string(i) + " [";
            for (int k = 0; k < 16; ++k)
                line += (k ? " " : "") + Hex(w[k]);
            line += "]";
        }
        // the slot's FUObjectItem itself (object pointer, flags, cluster root, serial...)
        {
            u64 table{}, chunk{};
            u32 it[10]{};
            if (ue.Attached() && ue.Get(ue.ObjectArray() + 0x10, table) && ue.Get(table, chunk) && chunk && ue.Get(chunk + u64{ue.ItemSize()} * 1000, it)) {
                line += " item 1000 [";
                for (int k = 0; k < 10; ++k)
                    line += (k ? " " : "") + Hex(it[k]);
                line += "]";
            }
        }
        const Try* best = nullptr;
        for (const Try& t : tries) {
            if (t.ok > 0 || t.off == 0xC)
                line += " stride 0x" + Hex(t.stride) + "/+0x" + Hex(t.off) + " " + std::to_string(t.ok) + " ok " + std::to_string(t.bad) + " bad;";
            if (!best || t.ok > best->ok)
                best = &t;
        }
        // a clear winner only: most samples name themselves, and few disagree
        if (best && best->ok >= 40 && best->ok >= 9 * best->bad) {
            if (best->stride != ue.ItemSize()) {
                line += " -> item size 0x" + Hex(best->stride);
                ue.SetItemSize(best->stride);
            }
            live_off = best->off;
            live_state = 1;
            line += " -> liveness check on (index at +0x" + Hex(live_off) + ")";
        } else {
            live_state = -1;
            line += " -> no clear layout, liveness check OFF";
        }
        Log(line);
    }
    bool Live(u64 p) {
        if (!PlausibleObject(p))
            return false;
        if (live_state <= 0)
            return true; // not confirmed (yet): no stronger test than PlausibleObject
        s32 idx{};
        return ue.Get(p + live_off, idx) && idx >= 0 && idx < ue.Count() && ue.Object(idx) == p && !(ue.ItemFlags(idx) & (3u << 28)); // not Unreachable / PendingKill
    }
    u64 Ptr(u64 obj, const char* name) {
        if (!obj)
            return 0;
        const u64 cls = ue.Class(obj);
        const PropInfo& pi = Prop(cls, name);
        u64 v{};
        if (pi.off < 0 || !ue.Get(obj + static_cast<u64>(pi.off), v) || !PlausibleObject(v))
            return 0;
        return v;
    }
    // pointers of a TArray (8-byte stride) or TSet (16-byte elements) property
    void PtrList(u64 obj, const char* name, std::size_t max, std::vector<u64>& out) {
        const u64 cls = ue.Class(obj);
        const PropInfo& pi = Prop(cls, name);
        if (pi.off < 0)
            return;
        u64 data{};
        s32 num{};
        if (!ue.Get(obj + static_cast<u64>(pi.off), data) || !ue.Get(obj + static_cast<u64>(pi.off) + 8, num) || !data || num <= 0)
            return;
        const std::size_t stride = pi.type == "SetProperty" ? 16 : 8;
        const std::size_t n = std::min<std::size_t>(static_cast<std::size_t>(num), max);
        std::vector<u8> buf(n * stride);
        if (!ue.Read(data, buf.data(), buf.size()))
            return;
        for (std::size_t i = 0; i < n; ++i) {
            u64 p;
            std::memcpy(&p, &buf[i * stride], 8);
            if (PlausibleObject(p) && std::find(out.begin(), out.end(), p) == out.end())
                out.push_back(p);
        }
    }
    void Components(u64 obj, std::vector<u64>& out) {
        out.clear();
        PtrList(obj, "BlueprintCreatedComponents", 96, out);
        PtrList(obj, "InstanceComponents", 96, out);
        PtrList(obj, "OwnedComponents", 128, out);
    }
    std::string ReadFString(u64 at) {
        u64 data{};
        s32 num{};
        if (!ue.Get(at, data) || !ue.Get(at + 8, num) || !data || num <= 1 || num > 128)
            return {};
        std::vector<char16_t> w(static_cast<std::size_t>(num));
        if (!ue.Read(data, w.data(), w.size() * 2))
            return {};
        return Utf8(w);
    }
    std::string ReadFName(u64 at) {
        u32 n[2];
        if (!ue.Read(at, n, 8))
            return {};
        std::string s = ue.Name(n[0]);
        if (n[1])
            s += "_" + std::to_string(n[1] - 1);
        return s;
    }
    bool ReadNum(u64 at, Kind k, double& out) {
        union {
            u8 b[8];
            std::int8_t i8;
            std::int16_t i16;
            std::uint16_t u16;
            s32 i32;
            u32 u32v;
            s64 i64;
            float f;
            double d;
        } v{};
        const std::size_t size = k == KI8 || k == KU8 ? 1 : k == KI16 || k == KU16 ? 2 : k == KI32 || k == KU32 || k == KF32 ? 4 : 8;
        if (!ue.Read(at, v.b, size))
            return false;
        switch (k) {
        case KI8: out = v.i8; break;
        case KU8: out = v.b[0]; break;
        case KI16: out = v.i16; break;
        case KU16: out = v.u16; break;
        case KI32: out = v.i32; break;
        case KU32: out = v.u32v; break;
        case KI64: out = static_cast<double>(v.i64); break;
        case KF32: out = std::isfinite(v.f) ? v.f : 0; break;
        case KF64: out = std::isfinite(v.d) ? v.d : 0; break;
        default: return false;
        }
        return true;
    }

    // ---- stat discovery by property name -------------------------------------------------------------------------
    void Flatten(u64 cls, u32 base, const std::string& prefix, int depth, std::vector<Flat>& out) {
        std::vector<u64> fl;
        FliUe::Reflection::FieldInfo fi;
        u64 c = cls;
        for (int d = 0; c && d < 32 && out.size() < 800; ++d, c = ue.Super(c)) {
            ue.Fields(c, fl);
            for (u64 f : fl) {
                if (!ue.Field(f, fi))
                    continue;
                out.push_back({prefix + fi.name, fi.name, fi.type, base + fi.offset, depth});
                if (fi.type == "StructProperty" && depth < 2) {
                    const u64 s = ue.FieldStruct(f);
                    const std::string sn = s ? ue.ObjectName(s) : std::string{};
                    if (s && sn != "Vector" && sn != "Rotator" && sn != "Transform" && sn != "Quat" && sn != "Vector2D" &&
                        sn != "LinearColor" && sn != "Color" && sn != "Guid" && sn != "DateTime" && sn != "Timespan" &&
                        sn != "Vector4" && sn != "SoftObjectPath" && sn != "Box")
                        Flatten(s, base + fi.offset, prefix + fi.name + ".", depth + 1, out);
                }
            }
        }
    }
    const Resolved& Resolve(u64 cls) {
        auto it = resolved.find(cls);
        if (it != resolved.end())
            return it->second;
        Resolved r;
        std::vector<Flat> flat;
        Flatten(cls, 0, "", 0, flat);
        for (const Flat& p : flat) {
            Slot slot{};
            const int score = Classify(p, slot);
            if (score >= 0 && score > r.f[slot].score)
                r.f[slot] = {p.off, KindOf(p.type), score, p.path};
        }
        for (int s = HP; s <= EXPNEXT; ++s)
            r.numeric += r.f[s].kind != KNone;
        return resolved.emplace(cls, std::move(r)).first->second;
    }
    Vals Gather(const std::vector<u64>& sources, std::string* from = nullptr) {
        struct Ranked {
            u64 obj;
            const Resolved* r;
        };
        std::vector<Ranked> rank;
        for (u64 o : sources) {
            const u64 cls = ue.Class(o);
            if (cls)
                rank.push_back({o, &Resolve(cls)});
        }
        std::stable_sort(rank.begin(), rank.end(), [](const Ranked& a, const Ranked& b) { return a.r->numeric > b.r->numeric; });
        Vals out;
        for (const Ranked& rk : rank)
            for (int s = 0; s < NSLOTS; ++s) {
                const Fld& f = rk.r->f[s];
                if (out.has[s] || f.kind == KNone || (s != LIFE && s != NAME && rk.r->numeric == 0))
                    continue;
                if (s == NAME || (s == LIFE && (f.kind == KName || f.kind == KStr))) {
                    std::string t = f.kind == KStr ? ReadFString(rk.obj + f.off) : f.kind == KName ? ReadFName(rk.obj + f.off) : std::string{};
                    if (!t.empty()) {
                        out.has[s] = true;
                        out.text[s] = t;
                    }
                } else {
                    double v;
                    if (ReadNum(rk.obj + f.off, f.kind, v)) {
                        out.has[s] = true;
                        out.v[s] = v;
                        if (s == LIFE)
                            out.text[s] = std::to_string(static_cast<long long>(v));
                    }
                }
                if (from && out.has[s])
                    *from += std::string(" s") + std::to_string(s) + "=" + ue.ObjectName(ue.Class(rk.obj)) + "." + f.path;
            }
        return out;
    }

    // ---- position -----------------------------------------------------------------------------------------------
    bool ReadVec(u64 comp, const char* name, double v[3]) {
        const u64 cls = ue.Class(comp);
        const PropInfo& pi = Prop(cls, name);
        if (pi.off < 0)
            return false;
        const u32 size = ue.StructSize(ue.FieldStruct(pi.field));
        if (size >= 24) {
            double d[3];
            if (!ue.Read(comp + static_cast<u64>(pi.off), d, sizeof d))
                return false;
            std::copy(d, d + 3, v);
        } else {
            float f[3];
            if (!ue.Read(comp + static_cast<u64>(pi.off), f, sizeof f))
                return false;
            for (int i = 0; i < 3; ++i)
                v[i] = std::isfinite(f[i]) ? f[i] : 0;
        }
        return true;
    }
    // Yaw (degrees) of the view the player sees: the camera manager's cached POV, else the controller's ControlRotation.
    // The HUD minimap is camera-up (settings minimapOrientMode), so the map widget turns by this.
    bool CameraYaw(double& yaw) {
        double rot[3];
        if (const u64 pcm = Ptr(pc, "PlayerCameraManager")) {
            const u64 cc = ue.Class(pcm);
            const PropInfo& a = Prop(cc, "CameraCachePrivate");
            const u64 s1 = a.off >= 0 ? ue.FieldStruct(a.field) : 0;
            const PropInfo& b = s1 ? Prop(s1, "POV") : Prop(0, "");
            const u64 s2 = s1 && b.off >= 0 ? ue.FieldStruct(b.field) : 0;
            const PropInfo& c = s2 ? Prop(s2, "Rotation") : Prop(0, "");
            if (s2 && c.off >= 0) {
                const u64 at = pcm + static_cast<u64>(a.off) + static_cast<u64>(b.off) + static_cast<u64>(c.off);
                if (ue.StructSize(ue.FieldStruct(c.field)) >= 24) {
                    double d[3];
                    if (ue.Read(at, d, sizeof d) && std::isfinite(d[1])) {
                        yaw = d[1];
                        return true;
                    }
                } else {
                    float f[3];
                    if (ue.Read(at, f, sizeof f) && std::isfinite(f[1])) {
                        yaw = f[1];
                        return true;
                    }
                }
            }
        }
        if (pc && ReadVec(pc, "ControlRotation", rot)) {
            yaw = rot[1];
            return true;
        }
        return false;
    }
    // GDDSystemData.m_permanent.minimapOrientMode (the Options "minimap" setting): 1 = camera-up (the default, measured), else north-up.
    // -1 = unreadable (treated as camera-up).
    int sys_gen{-1};
    u64 sys_obj{}, sys_cls{};
    int MinimapOrient() {
        if (sys_gen != hud_gen) {
            sys_gen = hud_gen;
            sys_obj = sys_cls = 0;
            for (const auto& [cls, t] : tally)
                if (t.first && Info(cls).name == "GDDSystemData") {
                    sys_cls = cls, sys_obj = t.first;
                    break;
                }
        }
        if (!sys_obj || ue.Class(sys_obj) != sys_cls)
            return -1;
        const PropInfo& p = Prop(sys_cls, "m_permanent");
        const u64 st = p.off >= 0 ? ue.FieldStruct(p.field) : 0;
        const PropInfo& m = st ? Prop(st, "minimapOrientMode") : Prop(0, "");
        u8 v{};
        if (!st || m.off < 0 || !ue.Get(sys_obj + static_cast<u64>(p.off) + static_cast<u64>(m.off), v) || v > 8)
            return -1;
        return v;
    }
    bool Position(u64 actor, double& x, double& y, double& z, double& yaw) {
        const u64 root = Ptr(actor, "RootComponent");
        double loc[3], rot[3] = {0, 0, 0};
        if (!root || !ReadVec(root, "RelativeLocation", loc))
            return false;
        ReadVec(root, "RelativeRotation", rot); // FRotator: pitch, yaw, roll
        x = loc[0], y = loc[1], z = loc[2], yaw = rot[1];
        return true;
    }

    // ---- roots ---------------------------------------------------------------------------------------------------
    void StepRoots() {
        if (attached)
            return;
        if (!scan_started && Clock::now() >= retry_at) {
            if (!roots_tried)
                roots_tried = true, roots_first_try = Clock::now();
            for (const KnownRoots* k = kKnownRoots; k->build; ++k)
                if (k->build == build && k->name_blocks && k->object_array &&
                    ue.Attach(*h, h->main_base + k->name_blocks, h->main_base + k->object_array)) {
                    attached = true;
                    scan_state = 2;
                    roots_names = k->name_blocks;
                    roots_objects = k->object_array;
                    Log("roots from the known table: name_blocks=main+0x" + Hex(k->name_blocks) + " object_array=main+0x" + Hex(k->object_array));
                    return;
                }
            scanner.Begin(*h);
            scan_started = true;
            if (scan_state != 3)
                scan_state = 1;
            if (roots_misses < 2)
                Log("root scan started (main size 0x" + Hex(h->main_size) + ", build " + std::to_string(build) + ")");
        }
        if (!scan_started)
            return;
        const bool done = scanner.Step(kScanBudgetUs, [&](const std::string& s) { Log("scan: " + s); });
        if (!done)
            return;
        scan_started = false;
        if (scanner.Found()) {
            const auto r = scanner.Result();
            if (ue.Attach(*h, h->main_base + r.name_blocks, h->main_base + r.object_array)) {
                attached = true;
                scan_state = 2;
                roots_names = r.name_blocks;
                roots_objects = r.object_array;
                Log("ROOTS build=" + std::to_string(build) + " name_blocks=main+0x" + Hex(r.name_blocks) + " object_array=main+0x" +
                    Hex(r.object_array) + " (paste into kKnownRoots; objects " + std::to_string(ue.Count()) + ")");
                return;
            }
        }
        err = "no roots found";
        if (Clock::now() - roots_first_try < kRootsGiveUp) { // still booting: try again soon, keep saying "Scanning"
            retry_at = Clock::now() + kRootsRetry;
            if (roots_misses++ == 0)
                Log("root scan finished without roots; the game may still be starting, retrying every 2 s");
            return;
        }
        scan_state = 3;
        retry_at = Clock::now() + std::chrono::seconds(10);
        Log("root scan finished without roots; retrying in 10 s");
    }

    // ---- object sweep: finds GameEngine, tallies classes ------------------------------------------------------------
    void StartSweep() {
        CheckObjectLayout();
        ++class_gen;
        tally.clear();
        sweep_idx = 0;
        sweeping = true;
        sweep_done = false;
        stat_instances.clear();
        datatables.clear();
        textblocks.clear();
        progressbars.clear();
        hud_main.clear();
        hud_sub.clear();
        hud_grp_main.clear();
        hud_grp_sub.clear();
        hud_top_main.clear();
        hud_top_sub.clear();
        hud_wc.clear();
        rsx_objs.clear();
        rsx_widgets.clear();
        icon_objs.clear();
        map_objs.clear();
        img_objs.clear();
        tex_objs.clear();
    }
    void StepSweep() {
        if (!sweeping) {
            if (!sweep_done && Clock::now() >= sweep_retry_at)
                StartSweep();
            return;
        }
        const auto start = Clock::now();
        const s32 total = ue.Count();
        std::vector<u64> objs;
        std::vector<u32> oflags;
        while (sweep_idx < total) {
            if (Us(start) > kSweepBudgetUs)
                return;
            const s32 chunk_end = (sweep_idx / 65536 + 1) * 65536 - 1;
            const s32 first = std::min({sweep_idx + 2047, chunk_end, total - 1});
            ue.ObjectsDown(first, first - sweep_idx + 1, objs, &oflags);
            if (objs.empty()) {
                sweep_idx = first + 1;
                continue;
            }
            for (auto it = objs.rbegin(); it != objs.rend(); ++it) {
                if (!*it)
                    continue;
                // objects the GC is about to free (the previous area's): EInternalObjectFlags Unreachable (1 << 28) / PendingKill (1 << 29)
                if (live_state > 0 && (oflags[static_cast<std::size_t>(objs.rend() - it - 1)] & (3u << 28)))
                    continue;
                const u64 cls = ue.Class(*it);
                if (!cls)
                    continue;
                Tally& t = tally[cls];
                const ClassInfo& ci = Info(cls);
                if (ci.datatable && datatables.size() < 4000)
                    datatables.push_back(*it);
                if (ci.textblock && textblocks.size() < 6000)
                    textblocks.push_back(*it);
                if (ci.progressbar && progressbars.size() < 3000)
                    progressbars.push_back(*it);
                if ((ci.hud_main || ci.hud_sub) && ue.ObjectName(*it).rfind("Default__", 0) != 0) {
                    if (ci.hud_main && hud_main.size() < 8)
                        hud_main.push_back(*it);
                    if (ci.hud_sub && hud_sub.size() < 8)
                        hud_sub.push_back(*it);
                }
                if (ci.wcomp && hud_wc.size() < 8 && ue.ObjectName(*it).rfind("Default__", 0) != 0)
                    hud_wc.push_back(*it);
                if ((ci.top_main || ci.top_sub) && ue.ObjectName(*it).rfind("Default__", 0) != 0) {
                    auto& tl = ci.top_main ? hud_top_main : hud_top_sub;
                    if (tl.size() < 64)
                        tl.push_back(*it);
                }
                if ((ci.grp_main || ci.grp_sub) && ue.ObjectName(*it).rfind("Default__", 0) != 0) {
                    auto& gl = ci.grp_main ? hud_grp_main : hud_grp_sub;
                    if (gl.size() < 128)
                        gl.push_back(*it);
                }
                if (FLI_RESEARCH && ci.rsx) {
                    auto& inst = rsx_objs[cls];
                    if (static_cast<int>(inst.size()) < kRsxPerClass && ue.ObjectName(*it).rfind("Default__", 0) != 0)
                        inst.push_back(*it);
                }
                if (FLI_RESEARCH && ci.rsxw && rsx_widgets.size() < 400 && ue.ObjectName(*it).rfind("Default__", 0) != 0)
                    rsx_widgets.push_back(*it);
                if (ci.icon && icon_objs.size() < 3000 && ue.ObjectName(*it).rfind("Default__", 0) != 0)
                    icon_objs.push_back(*it);
                if (ci.texcls && tex_objs.size() < 40000)
                    tex_objs.push_back(*it);
                if ((ci.mapcls && (map_objs.size() < 600 || ci.mmtop)) || (ci.imgcls && img_objs.size() < 60000)) {
                    if (ue.ObjectName(*it).rfind("Default__", 0) != 0)
                        (ci.mapcls ? map_objs : img_objs).push_back(*it);
                }
                if (t.first == 0 || (ci.engine && !engine)) {
                    const std::string n = ue.ObjectName(*it);
                    if (n.rfind("Default__", 0) == 0)
                        continue;
                    t.first = *it;
                    if (ci.engine && !engine)
                        engine = *it, engine_class = cls;
                }
                ++t.count;
            }
            sweep_idx = first + 1;
        }
        sweeping = false;
        sweep_done = engine != 0;
        sweep_pawn = pawn != 0;
        sweep_done_at = Clock::now();
        if (!engine) {
            sweep_retry_at = Clock::now() + std::chrono::seconds(5);
            Log("sweep of " + std::to_string(total) + " objects: no GameEngine yet, retrying");
            return;
        }
        Log("sweep of " + std::to_string(total) + " objects, " + std::to_string(tally.size()) + " classes; GameEngine 0x" + Hex(engine) +
            " class " + ChainText(engine_class) + " datatables " + std::to_string(datatables.size()));
        ++hud_gen;
        std::reverse(hud_sub.begin(), hud_sub.end());
        std::reverse(hud_main.begin(), hud_main.end());
        { // drop what was freed while the sweep ran (only the short lists; the big texture / image lists are not checked)
            const auto prune = [this](std::vector<u64>& v) { v.erase(std::remove_if(v.begin(), v.end(), [this](u64 o) { return !Live(o); }), v.end()); };
            prune(hud_main), prune(hud_sub), prune(hud_grp_main), prune(hud_grp_sub), prune(hud_top_main), prune(hud_top_sub), prune(hud_wc);
            prune(icon_objs), prune(map_objs);
        }
        PickObjects();
        icon_live.clear();
        for (u64 o : icon_objs) { // the HUD minimap's icon widgets: rpg02_01_icon1_* and any other MiniMapIconWidget subclass
            const ClassInfo& ci = Info(ue.Class(o));
            if (ci.name.rfind("rpg02_01_icon1_", 0) == 0 || std::find(ci.chain.begin(), ci.chain.end(), "MiniMapIconWidget") != ci.chain.end())
                icon_live.push_back({o, ue.Class(o)});
        }
        PickMiniMap(); // the HUD minimap, kept between sweeps (tally is rebuilt while a sweep runs)
        if (dump_req) {
            dump_req = false;
            jobs.push_back([this] { DumpWidgets(); });
            QueueIconResearch();
        }
        for (const auto& [cls, t] : tally) {
            const std::string low = Lower(Info(cls).name);
            if (!t.first || stat_instances.size() >= 12)
                continue;
            if ((low.find("status") != std::string::npos || low.find("param") != std::string::npos ||
                 low.find("party") != std::string::npos) &&
                low.find("widget") == std::string::npos && low.find("anim") == std::string::npos &&
                low.find("material") == std::string::npos && low.find("texture") == std::string::npos &&
                low.find("effect") == std::string::npos && low.find("ui") != 0)
                stat_instances.push_back({cls, t.first});
        }
    }

    // ---- research dump ---------------------------------------------------------------------------------------------
    struct Line {
        Impl& self;
        std::string text;
        void Add(const std::string& item) {
            if (text.size() + item.size() > 420)
                Flush();
            text += item + " ";
        }
        void Flush() {
            if (!text.empty())
                self.LogR(text);
            text.clear();
        }
    };
    std::set<u64> dumped_structs;
    bool widget_stop{}, obj_vals{};
    s32 arr_cap{6};
    void DumpProps(const std::string& label, u64 cls, bool structs, int level = 0) {
        std::vector<u64> fl;
        FliUe::Reflection::FieldInfo fi;
        std::vector<u64> nested;
        u64 c = cls;
        for (int d = 0; c && d < 32; ++d, c = ue.Super(c)) {
            if (widget_stop && ue.ObjectName(c) == "UserWidget")
                break;
            Line line{*this, "props " + label + "/" + ue.ObjectName(c) + ":"};
            ue.Fields(c, fl);
            for (u64 f : fl) {
                if (!ue.Field(f, fi))
                    continue;
                std::string item = fi.name + ":" + fi.type + "@" + Hex(fi.offset);
                if (fi.type == "StructProperty") {
                    const u64 s = ue.FieldStruct(f);
                    item += "<" + ue.ObjectName(s) + ">";
                    nested.push_back(s);
                } else if (fi.type == "ArrayProperty") {
                    FliUe::Reflection::FieldInfo in;
                    const u64 inner = ue.FieldInner(f);
                    if (inner && ue.Field(inner, in)) {
                        item += "<" + in.type;
                        if (in.type == "StructProperty") {
                            const u64 s = ue.FieldStruct(inner);
                            item += " " + ue.ObjectName(s);
                            nested.push_back(s);
                        }
                        item += ">";
                    }
                }
                line.Add(item);
            }
            line.Flush();
        }
        if (!structs)
            return;
        for (u64 s : nested) {
            const std::string sn = ue.ObjectName(s);
            if (!s || !dumped_structs.insert(s).second || dumped_structs.size() > 400 || sn == "Vector" || sn == "Rotator" ||
                sn == "Transform" || sn == "Quat" || sn == "LinearColor" || sn == "Vector2D")
                continue;
            DumpProps("struct " + sn, s, level < 3, level + 1);
        }
    }
    void DumpObject(const std::string& label, u64 obj) {
        if (!obj) {
            LogR("obj " + label + " = null");
            return;
        }
        const u64 cls = ue.Class(obj);
        LogR("obj " + label + " 0x" + Hex(obj) + " name " + ue.ObjectName(obj) + " class " + ChainText(cls));
        DumpProps(label, cls, true);
    }
    // scalar values of an object (or struct) by property name, structs followed two levels down
    void ValuesOf(Line& line, const std::string& prefix, u64 base, u64 cls, int depth) {
        std::vector<u64> fl;
        FliUe::Reflection::FieldInfo fi;
        u64 c = cls;
        for (int d = 0; c && d < 32; ++d, c = ue.Super(c)) {
            if (widget_stop && ue.ObjectName(c) == "UserWidget")
                break;
            ue.Fields(c, fl);
            for (u64 f : fl) {
                if (!ue.Field(f, fi))
                    continue;
                const u64 at = base + fi.offset;
                const std::string& t = fi.type;
                std::string v;
                char buf[40];
                if (t == "IntProperty") {
                    s32 x;
                    if (ue.Get(at, x))
                        v = std::to_string(x);
                } else if (t == "UInt32Property") {
                    u32 x;
                    if (ue.Get(at, x))
                        v = std::to_string(x);
                } else if (t == "Int64Property" || t == "UInt64Property") {
                    s64 x;
                    if (ue.Get(at, x))
                        v = std::to_string(x);
                } else if (t == "Int16Property" || t == "UInt16Property") {
                    std::uint16_t x;
                    if (ue.Get(at, x))
                        v = std::to_string(x);
                } else if (t == "ByteProperty" || t == "EnumProperty") {
                    u8 x;
                    if (ue.Get(at, x))
                        v = std::to_string(x);
                } else if (t == "FloatProperty") {
                    float x;
                    if (ue.Get(at, x) && std::isfinite(x)) {
                        std::snprintf(buf, sizeof buf, "%g", static_cast<double>(x));
                        v = buf;
                    }
                } else if (t == "DoubleProperty") {
                    double x;
                    if (ue.Get(at, x) && std::isfinite(x)) {
                        std::snprintf(buf, sizeof buf, "%g", x);
                        v = buf;
                    }
                } else if (t == "NameProperty") {
                    u32 x;
                    if (ue.Get(at, x))
                        v = ue.Name(x);
                } else if (t == "BoolProperty") {
                    if (const auto b = ue.BoolProperty(c, fi.name)) {
                        u8 x;
                        if (ue.Get(base + b->first, x))
                            v = (x & b->second) ? "true" : "false";
                    }
                } else if (obj_vals && t == "ObjectProperty") {
                    u64 o{};
                    if (ue.Get(at, o) && o && PlausibleObject(o))
                        v = ue.ObjectName(o) + "(" + Info(ue.Class(o)).name + ")";
                } else if (obj_vals && t == "StrProperty") {
                    v = ReadFString(at);
                } else if (t == "StructProperty" && depth < (obj_vals ? 6 : 3)) {
                    if (const u64 s = ue.FieldStruct(f))
                        ValuesOf(line, prefix + fi.name + ".", at, s, depth + 1);
                    continue;
                } else if (t == "ArrayProperty" && depth < (obj_vals ? 6 : 3)) {
                    u64 data = 0;
                    s32 num = 0;
                    FliUe::Reflection::FieldInfo in;
                    const u64 inner = ue.FieldInner(f);
                    if (!ue.Get(at, data) || !ue.Get(at + 8, num) || !inner || !ue.Field(inner, in))
                        continue;
                    line.Add(prefix + fi.name + ".num=" + std::to_string(num));
                    if (in.type == "StructProperty") {
                        const auto [st, es] = ue.ArrayStruct(c, fi.name);
                        for (s32 i = 0; st && es && data && i < num && i < arr_cap; ++i)
                            ValuesOf(line, prefix + fi.name + "[" + std::to_string(i) + "].", data + u64{es} * i, st, depth + 1);
                    } else if (obj_vals && (in.type == "FloatProperty" || in.type == "IntProperty" || in.type == "DoubleProperty")) {
                        for (s32 i = 0; data && i < num && i < 24; ++i) {
                            char b[40];
                            if (in.type == "IntProperty") {
                                s32 x{};
                                if (ue.Get(data + 4u * i, x))
                                    line.Add(prefix + fi.name + "[" + std::to_string(i) + "]=" + std::to_string(x));
                            } else if (in.type == "FloatProperty") {
                                float x{};
                                if (ue.Get(data + 4u * i, x)) {
                                    std::snprintf(b, sizeof b, "%g", static_cast<double>(x));
                                    line.Add(prefix + fi.name + "[" + std::to_string(i) + "]=" + b);
                                }
                            } else {
                                double x{};
                                if (ue.Get(data + 8u * i, x)) {
                                    std::snprintf(b, sizeof b, "%g", x);
                                    line.Add(prefix + fi.name + "[" + std::to_string(i) + "]=" + b);
                                }
                            }
                        }
                    } else if (in.type == "ObjectProperty") {
                        for (s32 i = 0; data && i < num && i < 12; ++i) {
                            u64 o = 0;
                            if (ue.Get(data + 8u * i, o) && o)
                                line.Add(prefix + fi.name + "[" + std::to_string(i) + "]=" + ue.ObjectName(o) + "(" + Info(ue.Class(o)).name + ")");
                        }
                    }
                    continue;
                }
                if (!v.empty())
                    line.Add(prefix + fi.name + "=" + v);
            }
        }
    }
    void DumpValues(const std::string& label, u64 obj) {
        if (!obj)
            return;
        Line line{*this, "vals " + label + " 0x" + Hex(obj) + ":"};
        ValuesOf(line, "", obj, ue.Class(obj), 0);
        line.Flush();
    }
    // classes by name: every game-data class (GDD*), managers and anything about party / life / job / level
    void Targeted() {
        std::vector<std::pair<std::string, std::pair<u64, u64>>> picks;
        for (const auto& [cls, t] : tally) {
            if (!t.first)
                continue;
            const std::string name = Info(cls).name, low = Lower(name);
            const bool pick = name.rfind("GDD", 0) == 0 || low.find("charamanager") != std::string::npos || low.find("scnchara") == 0 ||
                              low.find("subplayer") != std::string::npos || low.find("battlechara") != std::string::npos ||
                              low.find("party") != std::string::npos || low.find("lifeskill") != std::string::npos || low.find("job") != std::string::npos ||
                              low == "playerstate" || low.find("gamedata") != std::string::npos || low.find("savedata") != std::string::npos ||
                              low.find("charastatus") != std::string::npos || low.find("avatar") != std::string::npos;
            if (pick && low.find("widget") == std::string::npos && low.find("anim") == std::string::npos && low.find("btt_") != 0 && low.find("bts_") != 0 &&
                low.find("btd_") != 0 && low.find("btdecorator") != 0 && low.find("btservice") != 0)
                picks.push_back({name, {cls, t.first}});
        }
        std::sort(picks.begin(), picks.end());
        LogR("targeted classes: " + std::to_string(picks.size()));
        for (std::size_t i = 0; i < picks.size() && i < 120; ++i) {
            const auto [cls, obj] = picks[i].second;
            const std::string n = picks[i].first;
            jobs.push_back([this, n, cls, obj] {
                LogR("target " + n + " first instance 0x" + Hex(obj) + " chain " + ChainText(cls));
                DumpProps("target " + n, cls, true);
                DumpValues("target " + n, obj);
            });
        }
        jobs.push_back([this] {
            DumpValues("Pawn", pawn);
            DumpValues("PlayerState", ps);
            DumpValues("PlayerController", pc);
            std::vector<u64> comps;
            if (pawn)
                Components(pawn, comps);
            for (u64 cmp : comps)
                if (Info(ue.Class(cmp)).name.find("Component") != std::string::npos && Info(ue.Class(cmp)).name.find("Mesh") == std::string::npos)
                    DumpValues("PawnComp " + Info(ue.Class(cmp)).name, cmp);
            Log("RESEARCH TARGETS END (" + std::to_string(research_lines) + " lines)");
        });
    }
    void Raw(const std::string& label, u64 at, std::size_t bytes) {
        std::vector<u8> buf(bytes);
        if (!ue.Read(at, buf.data(), bytes)) {
            Log("raw " + label + " 0x" + Hex(at) + " unreadable");
            return;
        }
        for (std::size_t i = 0; i < bytes; i += 0x30) {
            std::string l = "raw " + label + "+" + Hex(i) + ":";
            for (std::size_t j = 0; j < 0x30 && i + j < bytes; j += 8) {
                u64 v;
                std::memcpy(&v, &buf[i + j], 8);
                l += " " + Hex(v);
            }
            Log(l);
        }
    }
    void DebugRaw() {
        std::set<std::string> seen;
        u64 cls = ue.Class(engine);
        for (int d = 0; cls && d < 3; ++d, cls = ue.Super(cls)) {
            std::vector<u64> fl;
            ue.Fields(cls, fl);
            for (u64 f : fl) {
                FliUe::Reflection::FieldInfo fi;
                if (!ue.Field(f, fi) || !seen.insert(fi.type).second || seen.size() > 14)
                    continue;
                Raw("field " + fi.name + " type " + fi.type + " off " + Hex(fi.offset), f, 0x90);
            }
        }
    }
    void QueueResearch(u64 vp, u64 gi, u64 lp) {
        dumped = true;
        Log("RESEARCH BEGIN (grep \"[fli]\" in logcat; lines: obj/props/cls/struct/pawn)");
        const u64 e = engine, w = world, p = pawn, c = pc, s = ps;
        jobs.push_back([=, this] { DumpObject("GEngine", e); });
        jobs.push_back([=, this] { DumpObject("GameViewport", vp); });
        jobs.push_back([=, this] { DumpObject("World", w); });
        jobs.push_back([=, this] { DumpObject("GameInstance", gi); });
        jobs.push_back([=, this] { DumpObject("LocalPlayer0", lp); });
        jobs.push_back([=, this] { DumpObject("PlayerController", c); });
        jobs.push_back([=, this] { DumpObject("Pawn", p); });
        jobs.push_back([=, this] { DumpObject("PlayerState", s); });
        jobs.push_back([=, this] {
            std::vector<u64> comps;
            if (p)
                Components(p, comps);
            LogR("pawn components: " + std::to_string(comps.size()));
            for (std::size_t i = 0; i < comps.size() && i < 40; ++i)
                DumpObject("PawnComp" + std::to_string(i), comps[i]);
        });
        jobs.push_back([=, this] {
            std::vector<std::pair<int, std::string>> rows;
            std::vector<std::pair<u64, std::string>> top;
            for (const auto& [cls, t] : tally) {
                const std::string name = Info(cls).name, low = Lower(name);
                bool match = false;
                for (const char* w2 : kWatchWords)
                    match |= low.find(w2) != std::string::npos;
                if (!match)
                    continue;
                std::string sup = Info(cls).chain.size() > 1 ? Info(cls).chain[1] : "";
                if (Info(cls).chain.size() > 2)
                    sup += ">" + Info(cls).chain[2];
                rows.push_back({t.count, "cls " + name + " x" + std::to_string(t.count) + " : " + sup});
                if ((low.find("status") != std::string::npos || low.find("param") != std::string::npos ||
                     low.find("party") != std::string::npos) &&
                    low.find("widget") == std::string::npos && low.find("anim") == std::string::npos &&
                    low.find("material") == std::string::npos && low.find("texture") == std::string::npos)
                    top.push_back({cls, name});
            }
            std::sort(rows.begin(), rows.end(), [](const auto& a, const auto& b) { return a.first != b.first ? a.first > b.first : a.second < b.second; });
            for (std::size_t i = 0; i < rows.size() && i < 600; ++i)
                LogR(rows[i].second);
            std::sort(top.begin(), top.end(), [&](const auto& a, const auto& b) {
                return tally[a.first].count != tally[b.first].count ? tally[a.first].count > tally[b.first].count : a.second < b.second;
            });
            for (std::size_t i = 0; i < top.size() && i < 14; ++i)
                jobs.push_back([this, cls = top[i].first, n = top[i].second] { DumpProps("top " + n, cls, true); });
            jobs.push_back([this] { Targeted(); });
            jobs.push_back([this] { Log("RESEARCH END (" + std::to_string(research_lines) + " lines)"); });
        });
    }
    // ---- rsx research pass: where does the game keep quests, lives and party details? -----------------------------------------
    // One pass per area (a few per session, or on demand: create <files>/fli-rsx) logs lines prefixed "rsx2 " (grep "rsx2 "):
    //   rsx WC <class> xN               live widget classes about quests / navigation / missions / objectives / requests
    //   rsx T <class> <widget> <text block> vis=<n> = 'text'     text blocks under such widgets (the HUD's quest objective)
    //   rsx O <Class>#k 0x.. name=.. chain=.. outer=.. count=N   one live object of an interesting class (GDD*, quests, lives, items, ...)
    //   rsx P <Class>#k <Declaring class>: name:Type@off=value ...   its reflected properties (arrays: count and the first 6 elements)
    // The work is sliced across samples by the job queue; a pass stops at kRsxPassLines lines.
    struct Rsx {
        struct Item {
            u64 cls;
            int count;
            std::vector<u64> objs;
            std::string tag; // "player", "party1".. for the player's / a party member's actor and components
            int arr{-1}, map{-1}; // >= 0: dumped without truncation, showing that many array elements / map pairs
        };
        std::vector<Item> plan;
        std::vector<std::string> pre;
        std::vector<u64> tbs, ws, sc;
        std::size_t pi{}, ti{}, ci{}, oi{}, si{}, fi{}, wi{}, sci{};
        int nfields{}, line0{}, phase{}, lines{}, objects{}, texts{}, tb_widget{}, tb_text{}, wtexts{};
        bool open{}, done{}, fl_loaded{}, obj_full{}, gdd{};
        int obj_arr{}, obj_map{};
        u64 obj{}, cls{};
        std::string label, prefix, text, area;
        std::vector<u64> supers, fl;
    };
    bool rsx_busy{}, rsx_force{};
    int rsx_stage{}, rsx_runs{}, rsx_auto_runs{};
    std::string rsx_seen_area, rsx_done_area;
    Clock::time_point rsx_seen_at{}, rsx_last{}, rsx_stage_at{};

    // value-dump limits of the current field (RsxLimits): truncated for most objects, wide open for the ones in kRsxFull
    int rv_arr{6}, rv_map{20}, rv_depth{3}, rv_str{120};
    std::size_t rv_struct{360}, rv_total{900};
    Clock::time_point rv_t0{};
    void RsxLimits(bool full, int arr, int map) {
        rv_arr = full ? arr : 6;
        rv_map = full ? map : 20;
        rv_depth = full ? 8 : 3;
        rv_str = full ? 400 : 120;
        rv_struct = full ? 60000 : 360;
        rv_total = full ? 60000 : 900;
        rv_t0 = Clock::now();
    }
    bool RsxLate() const { return Us(rv_t0) > 40000; } // one field never holds the game thread for long

    static std::string RsxClean(std::string s, std::size_t max = 120) {
        for (char& c : s)
            if (c == '\n' || c == '\r' || c == '\t')
                c = ' ';
        if (s.size() > max) {
            while (max > 0 && (static_cast<unsigned char>(s[max]) & 0xC0) == 0x80)
                --max;
            s.resize(max);
            s += "~";
        }
        return s;
    }
    // one log line per kRsxMaxLine bytes; a continuation starts with the first two words of the line and "+"
    // control bytes and invalid UTF-8 would make the host drop the whole log line
    static std::string RsxUtf8(const std::string& in) {
        std::string o;
        o.reserve(in.size());
        for (std::size_t i = 0; i < in.size();) {
            const unsigned char c = static_cast<unsigned char>(in[i]);
            std::size_t n = c < 0x80 ? 1 : (c >> 5) == 6 ? 2 : (c >> 4) == 14 ? 3 : (c >> 3) == 30 ? 4 : 0;
            bool ok = n && i + n <= in.size() && (c >= 0x20 || c == 0);
            for (std::size_t k = 1; ok && k < n; ++k)
                ok = (static_cast<unsigned char>(in[i + k]) & 0xC0) == 0x80;
            if (ok && c != 0) {
                o.append(in, i, n);
                i += n;
            } else {
                o += '?';
                ++i;
            }
        }
        return o;
    }
    void RsxEmit(Rsx& r, const std::string& s_in) {
        const std::string s = RsxUtf8(s_in);
        std::string head;
        {
            const std::size_t a = s.find(' '), b = a == std::string::npos ? a : s.find(' ', a + 1);
            head = s.substr(0, b == std::string::npos ? s.size() : b);
            if (head.size() > 60)
                head.resize(60);
        }
        std::size_t pos = 0;
        bool first = true;
        while (pos < s.size()) {
            if (r.lines >= kRsxPassLines) {
                r.done = true;
                return;
            }
            std::size_t cut = std::min(s.size(), pos + static_cast<std::size_t>(kRsxMaxLine));
            if (cut < s.size()) {
                const std::size_t sp = s.rfind(' ', cut);
                if (sp != std::string::npos && sp > pos + kRsxMaxLine / 2)
                    cut = sp;
                else
                    while (cut > pos + 1 && (static_cast<unsigned char>(s[cut]) & 0xC0) == 0x80)
                        --cut;
            }
            const std::string chunk = s.substr(pos, cut - pos);
            pos = cut;
            if (pos < s.size() && s[pos] == ' ')
                ++pos;
            ++r.lines;
            LogR("rsx2 " + (first ? chunk : head + " + " + chunk));
            first = false;
        }
    }
    void RsxFlush(Rsx& r) {
        if (!r.text.empty())
            RsxEmit(r, r.prefix + r.text);
        r.text.clear();
    }
    std::string RsxTypeName(const FliUe::Reflection::FieldInfo& f, int d = 0) {
        std::string t = f.type;
        if (t.size() > 8 && t.compare(t.size() - 8, 8, "Property") == 0)
            t.resize(t.size() - 8);
        if (d >= 2)
            return t;
        auto sub = [&](u64 p) {
            FliUe::Reflection::FieldInfo x;
            return p && ue.Field(p, x) ? RsxTypeName(x, d + 1) : std::string{"?"};
        };
        if (f.type == "StructProperty") {
            const u64 st = ue.FieldStruct(f.field);
            t += "<" + (st ? ue.ObjectName(st) : std::string{"?"}) + ">";
        } else if (f.type == "ArrayProperty") {
            t += "<" + sub(ue.FieldInner(f.field)) + ">";
        } else if (f.type == "SetProperty") {
            t += "<" + sub(ue.FieldStruct(f.field)) + ">";
        } else if (f.type == "MapProperty") {
            t += "<" + sub(ue.FieldStruct(f.field)) + "," + sub(ue.FieldInner(f.field)) + ">";
        }
        return t;
    }
    // a property value as short text. owner/base: the class or struct declaring the field and the address of its instance (bools sit
    // in a shared byte); elem: the field is an array / map / set inner property (no owner lookups)
    std::string RsxVal(u64 owner, u64 base, const FliUe::Reflection::FieldInfo& fi, u64 at, int depth, bool elem) {
        const std::string& t = fi.type;
        char b[48];
        if (t == "Int64Property") {
            s64 x;
            return ue.Get(at, x) ? std::to_string(x) : "?";
        }
        if (t == "UInt64Property") {
            u64 x;
            return ue.Get(at, x) ? std::to_string(x) : "?";
        }
        const Kind k = KindOf(t);
        if (k != KNone && k != KName && k != KStr && k != KI64) {
            double d;
            if (!ReadNum(at, k, d))
                return "?";
            if (k == KF32 || k == KF64) {
                std::snprintf(b, sizeof b, "%g", d);
                return b;
            }
            return std::to_string(static_cast<long long>(d));
        }
        if (t == "NameProperty")
            return ReadFName(at);
        if (t == "StrProperty")
            return "\"" + RsxClean(ReadFString(at), static_cast<std::size_t>(rv_str)) + "\"";
        if (t == "TextProperty")
            return "'" + RsxClean(ReadFText(at), static_cast<std::size_t>(rv_str)) + "'";
        if (t == "BoolProperty") {
            if (elem)
                return "?";
            if (const auto bp = ue.BoolProperty(owner, fi.name)) {
                u8 x;
                if (ue.Get(base + bp->first, x))
                    return (x & bp->second) ? "true" : "false";
            }
            return "?";
        }
        if (t == "ObjectProperty" || t == "ObjectPtrProperty" || t == "ClassProperty" || t == "ClassPtrProperty" || t == "WeakObjectProperty") {
            u64 o{};
            if (t == "WeakObjectProperty") {
                s32 idx{};
                if (!ue.Get(at, idx))
                    return "?";
                o = idx > 0 ? ue.Object(idx) : 0;
            } else if (!ue.Get(at, o)) {
                return "?";
            }
            if (!o)
                return "null";
            if (!PlausibleObject(o))
                return "0x" + Hex(o);
            return ue.ObjectName(ue.Class(o)) + ":" + ue.ObjectName(o);
        }
        if (t == "StructProperty") {
            const u64 st = ue.FieldStruct(fi.field);
            if (!st)
                return "{?}";
            const std::string sn = ue.ObjectName(st);
            if (depth >= rv_depth)
                return "{" + sn + "}";
            std::string out = sn + "{";
            std::vector<u64> fl;
            FliUe::Reflection::FieldInfo f2;
            u64 c = st;
            for (int d = 0; c && d < 8 && out.size() < rv_struct && !RsxLate(); ++d, c = ue.Super(c)) {
                ue.Fields(c, fl);
                for (u64 f : fl) {
                    if (!ue.Field(f, f2))
                        continue;
                    out += f2.name + "=" + RsxVal(c, at, f2, at + f2.offset, depth + 1, false) + " ";
                    if (out.size() >= rv_struct || RsxLate()) {
                        out += "~";
                        break;
                    }
                }
            }
            if (out.back() == ' ')
                out.pop_back();
            return out + "}";
        }
        if (t == "ArrayProperty") {
            u64 data{};
            s32 num{};
            if (!ue.Get(at, data) || !ue.Get(at + 8, num))
                return "[?]";
            std::string out = "[" + std::to_string(num) + "]";
            const u64 inner = ue.FieldInner(fi.field);
            FliUe::Reflection::FieldInfo in;
            if (num <= 0 || num > 1000000 || !data || depth >= rv_depth || !inner || !ue.Field(inner, in))
                return out;
            u32 es = in.type == "StructProperty" && !elem ? ue.ArrayStruct(owner, fi.name).second : 0;
            if (!es)
                ue.Get(inner + 0x34, es); // FProperty::ElementSize
            if (es == 0 || es > 65536)
                return out + "(stride?)";
            out += "<" + RsxTypeName(in, 1) + ">:";
            s32 i = 0;
            for (; i < num && i < rv_arr && out.size() < rv_total && !RsxLate(); ++i) {
                const u64 el = data + u64{es} * static_cast<u64>(i);
                out += " " + RsxVal(owner, el, in, el, depth + 1, true) + (i + 1 < num && i + 1 < rv_arr ? " |" : "");
            }
            if (i < num)
                out += " ..";
            return out;
        }
        if (t == "MapProperty" || t == "SetProperty") {
            // TMap / TSet = TSparseArray (data, ArrayNum, ArrayMax) + allocation bit array (4 inline words @+0x10, heap pointer @+0x20,
            // NumBits @+0x28) + FirstFreeIndex @+0x30 + NumFreeIndices @+0x34, then the hash. Element = key (set: value) at 0, map value at
            // the layout's ValueOffset, the whole element `stride` bytes (the layout sits behind the key / value property pointers)
            const bool is_map = t == "MapProperty";
            u64 data{}, sec{};
            s32 num{}, nbits{}, nfree{};
            if (!ue.Get(at, data) || !ue.Get(at + 8, num) || !ue.Get(at + 0x28, nbits) || !ue.Get(at + 0x34, nfree))
                return "?";
            std::string out = std::string(is_map ? "map[" : "set[") + std::to_string(num - nfree) + "]";
            if (num <= 0 || num > 2000000 || !data || depth >= rv_depth)
                return out;
            const u64 kp = ue.FieldStruct(fi.field), vp = is_map ? ue.FieldInner(fi.field) : 0;
            FliUe::Reflection::FieldInfo kf, vf;
            if (!kp || !ue.Field(kp, kf) || (is_map && (!vp || !ue.Field(vp, vf))))
                return out + "(props?)";
            s32 lay[6]{};
            u32 val_off = 0, stride = 0;
            if (is_map) {
                ue.Read(fi.field + 0x80, lay, sizeof lay); // ValueOffset, HashNextId, HashIndex, set size, alignment, sparse size
                val_off = static_cast<u32>(lay[0]);
                stride = static_cast<u32>(std::max(lay[3], lay[5]));
                if (val_off < 4 || val_off > 4096)
                    return out + "(layout?)";
            } else {
                ue.Read(fi.field + 0x78, lay, 5 * sizeof(s32)); // HashNextId, HashIndex, size, alignment, sparse size
                stride = static_cast<u32>(std::max(lay[2], lay[4]));
            }
            if (stride < 8 || stride > 16384)
                return out + "(layout?)";
            const s32 scan = std::min({num, nbits, 8192});
            u32 inl[4]{};
            std::vector<u32> big;
            const u32* bits = inl;
            ue.Read(at + 0x10, inl, sizeof inl);
            ue.Get(at + 0x20, sec);
            if (sec) {
                big.resize(static_cast<std::size_t>((scan + 31) / 32));
                if (!ue.Read(sec, big.data(), big.size() * 4))
                    return out + "(bits?)";
                bits = big.data();
            } else if (scan > 128) {
                return out + "(bits?)";
            }
            int shown = 0;
            for (s32 i = 0; i < scan && shown < rv_map && out.size() < rv_total && !RsxLate(); ++i) {
                if (!((bits[i >> 5] >> (i & 31)) & 1))
                    continue;
                const u64 el = data + u64{stride} * static_cast<u64>(i);
                out += shown ? " | " : " ";
                out += RsxVal(owner, el, kf, el, depth + 1, true);
                if (is_map)
                    out += "=>" + RsxVal(owner, el + val_off, vf, el + val_off, depth + 1, true);
                ++shown;
            }
            if (shown < num - nfree)
                out += " ..";
            return out;
        }
        return "<" + t + ">";
    }
    static const RsxFullCfg* RsxCfg(const std::string& n) {
        for (const auto& c : kRsxFull)
            if (n == c.name)
                return &c;
        return nullptr;
    }
    static bool RsxTextClass(const std::string& n) {
        return n.rfind("GDS", 0) == 0 && (n.find("Text") != std::string::npos || n.find("Noun") != std::string::npos || n.find("Rank") != std::string::npos);
    }
    int RsxRank(u64 cls) {
        const std::string& n = Info(cls).name;
        if (RsxCfg(n))
            return -1;
        if (n.rfind("GDD", 0) == 0 || RsxTextClass(n))
            return 0;
        for (const char* w : kRsxWords)
            if (n.find(w) != std::string::npos)
                return 1;
        return 2;
    }
    // research: GDDNpcStatus.m_permanent.CraftAreaInhabitantInfo[0..2] in full (questInfo = CraftAreaInhabitantQuestInfo) and its reflected schema
    void RsxNpcQuest(Rsx& r) {
        u64 obj{}, cls{};
        for (const auto& [c, t] : tally)
            if (t.first && Info(c).name == "GDDNpcStatus")
                obj = t.first, cls = c;
        if (!obj)
            return;
        const PropInfo& perm = Prop(cls, "m_permanent");
        const u64 group = perm.off >= 0 ? ue.FieldStruct(perm.field) : 0;
        if (!group)
            return;
        const PropInfo& arr = Prop(group, "CraftAreaInhabitantInfo");
        const auto [es, size] = ue.ArrayStruct(group, "CraftAreaInhabitantInfo");
        u64 data{};
        s32 num{};
        if (arr.off < 0 || !es || !size || !ue.Get(obj + static_cast<u64>(perm.off) + static_cast<u64>(arr.off), data) ||
            !ue.Get(obj + static_cast<u64>(perm.off) + static_cast<u64>(arr.off) + 8, num) || !data || num <= 0)
            return;
        const PropInfo& qi = Prop(es, "questInfo");
        FliUe::Reflection::FieldInfo fi;
        if (qi.off >= 0 && ue.Field(qi.field, fi)) {
            if (const u64 qs = ue.FieldStruct(qi.field)) {
                std::string line = "Q schema " + ue.ObjectName(qs) + ":";
                std::vector<u64> fl;
                FliUe::Reflection::FieldInfo f;
                ue.Fields(qs, fl);
                for (u64 fp : fl)
                    if (ue.Field(fp, f))
                        line += " " + f.name + ":" + RsxTypeName(f) + "@" + Hex(f.offset);
                r.pre.push_back(line);
            }
            RsxLimits(true, 40, 40);
            for (s32 i = 0; i < 3 && i < num; ++i) {
                const u64 el = data + static_cast<u64>(i) * size;
                r.pre.push_back("Q inhabitant" + std::to_string(i) + " questInfo " + RsxVal(es, el, fi, el + static_cast<u64>(qi.off), 0, false));
            }
        }
        // the whole first entries too
        FliUe::Reflection::FieldInfo whole;
        whole.type = "StructProperty";
        whole.name = "inhabitant";
        whole.field = arr.field ? ue.FieldInner(arr.field) : 0;
        if (whole.field) {
            RsxLimits(true, 40, 40);
            for (s32 i = 0; i < 3 && i < num; ++i) {
                const u64 el = data + static_cast<u64>(i) * size;
                r.pre.push_back("Q inhabitant" + std::to_string(i) + " full " + RsxVal(group, el, whole, el, 0, false));
            }
        }
    }
    void RsxStart(bool forced) {
        auto r = std::make_shared<Rsx>();
        r->area = area;
        std::vector<std::tuple<int, std::string, u64>> order;
        for (const auto& [cls, objs] : rsx_objs)
            if (!objs.empty() && Info(cls).rsx)
                order.emplace_back(RsxRank(cls), Info(cls).name, cls);
        std::sort(order.begin(), order.end());
        // the player's and the party members' actors with their status / equipment components first
        const std::pair<const char*, u64> actors[4] = {{"player", pawn}, {"party1", party[0]}, {"party2", party[1]}, {"party3", party[2]}};
        std::vector<u64> comps;
        for (const auto& [tag, a] : actors) {
            if (!a || !PlausibleObject(a))
                continue;
            const u64 ac = ue.Class(a);
            Rsx::Item ai{ac, 1, {a}, tag};
            r->plan.push_back(ai);
            Components(a, comps);
            std::string names;
            int nc = 0;
            for (u64 c : comps) {
                const u64 cc = ue.Class(c);
                if (!cc)
                    continue;
                const std::string& cn = Info(cc).name;
                names += cn + " ";
                bool hit = false, skip = false;
                for (const char* w : kRsxCompWords)
                    hit |= cn.find(w) != std::string::npos;
                for (const char* w : kRsxSkipWords)
                    skip |= cn.find(w) != std::string::npos;
                if (hit && !skip && nc < 12) {
                    ++nc;
                    Rsx::Item ci{cc, 1, {c}, tag, 60, 60};
                    r->plan.push_back(ci);
                }
            }
            r->pre.push_back("AC " + std::string(tag) + " " + ue.ObjectName(a) + " " + Info(ac).name + " comps: " + names);
        }
        for (const auto& o : order) {
            const u64 cls = std::get<2>(o);
            const auto t = tally.find(cls);
            r->plan.push_back({cls, t == tally.end() ? 0 : t->second.count, rsx_objs[cls], {}, -1, -1});
        }
        for (const auto& [cls, t] : tally) {
            const std::string& n = Info(cls).name;
            for (const char* w : kRsxWidgetWords)
                if (t.first && n.find(w) != std::string::npos) {
                    r->pre.push_back("WC " + n + " x" + std::to_string(t.count) + " first=0x" + Hex(t.first) + " chain=" + ChainText(cls));
                    break;
                }
            // text / rank / quest tables: how many live, and (S lines) the reflected schema of the ones with no live object
            if (n.rfind("GDS", 0) == 0 && (RsxTextClass(n) || n.find("Quest") != std::string::npos || RsxCfg(n))) {
                r->pre.push_back("TXC " + n + " x" + std::to_string(t.count));
                if (t.count == 0)
                    r->sc.push_back(cls);
            }
        }
        RsxNpcQuest(*r);
        for (const auto& [cls, t] : tally) { // where buffs / debuffs / status effects might live
            const std::string& n = Info(cls).name;
            bool hit = false, skip = false;
            for (const char* w : {"Condition", "Buff", "StatusEffect", "Ailment", "Debuff", "Abnormal", "StatusChange"})
                hit |= n.find(w) != std::string::npos;
            for (const char* w : kRsxSkipWords)
                skip |= n.find(w) != std::string::npos;
            if (hit && !skip && t.count > 0)
                r->pre.push_back("CC " + n + " x" + std::to_string(t.count) + " first=0x" + Hex(t.first) + " chain=" + ChainText(cls));
        }
        r->tbs = textblocks;
        r->ws = rsx_widgets;
        rsx_busy = true;
        ++rsx_runs;
        if (!forced)
            ++rsx_auto_runs;
        rsx_done_area = area;
        rsx_last = Clock::now();
        Log("RSX BEGIN pass " + std::to_string(rsx_runs) + (forced ? " (requested)" : "") + " area " + area + " classes " + std::to_string(r->plan.size()) +
            " textblocks " + std::to_string(r->tbs.size()) + " widgets " + std::to_string(r->ws.size()));
        jobs.push_back([this, r] { RsxStep(r); });
        if (FLI_RESEARCH && (slate_mw_off < 0 || slate_op_off < 0))
            StartSlateProbe(); // research: rsx3 lines, the Slate bridge offsets of an unknown build
    }
    // the text blocks (and other FText widgets) under a user widget's widget tree, nested user widgets included
    void RsxWidgetWalk(Rsx& r, u64 w) {
        auto root = [&](u64 uw) {
            const u64 tree = Ptr(uw, "WidgetTree");
            return tree ? Ptr(tree, "RootWidget") : u64{0};
        };
        std::vector<u64> q, kids;
        if (const u64 rt = root(w))
            q.push_back(rt);
        const std::string wn = Info(ue.Class(w)).name + " " + ue.ObjectName(w);
        for (std::size_t qi = 0; qi < q.size() && q.size() < 400; ++qi) {
            const u64 n = q[qi], cls = ue.Class(n);
            if (!cls)
                continue;
            const ClassInfo& ci = Info(cls);
            const PropInfo& pt = Prop(cls, "Text");
            if (pt.off >= 0 && pt.type == "TextProperty") {
                const std::string txt = ReadFText(n + static_cast<u64>(pt.off));
                if (!txt.empty()) {
                    const PropInfo& pv = Prop(cls, "Visibility");
                    u8 vis{};
                    if (pv.off >= 0)
                        ue.Get(n + static_cast<u64>(pv.off), vis);
                    ++r.wtexts;
                    RsxEmit(r, "T " + wn + " " + ue.ObjectName(n) + " " + ci.name + " vis=" + std::to_string(vis) + " = '" + RsxClean(txt, 200) + "'");
                }
            }
            if (ci.userwidget)
                if (const u64 rt = root(n))
                    if (std::find(q.begin(), q.end(), rt) == q.end())
                        q.push_back(rt);
            kids.clear();
            PtrList(n, "Slots", 64, kids);
            for (u64 slot : kids) {
                const u64 c = Ptr(slot, "Content");
                if (c && std::find(q.begin(), q.end(), c) == q.end())
                    q.push_back(c);
            }
        }
    }
    void RsxStep(const std::shared_ptr<Rsx>& rp) {
        Rsx& r = *rp;
        const auto start = Clock::now();
        while (!r.done && Us(start) < 1500) {
            if (r.phase == 0) { // widget class names, actors, text tables
                if (r.pi >= r.pre.size()) {
                    r.phase = 1;
                    continue;
                }
                RsxEmit(r, r.pre[r.pi++]);
            } else if (r.phase == 1) { // text blocks under the quest / navigation widgets (through their outers)
                if (r.ti >= r.tbs.size()) {
                    RsxEmit(r, "TBDIAG textblocks " + std::to_string(r.tbs.size()) + " under_quest_widget " + std::to_string(r.tb_widget) + " with_text " +
                                   std::to_string(r.tb_text));
                    r.phase = 4;
                    continue;
                }
                const u64 tb = r.tbs[r.ti++];
                const u64 tcls = ue.Class(tb);
                if (!tcls)
                    continue;
                u64 w{}, o = tb;
                for (int d = 0; d < 8 && o && !w; ++d) {
                    o = ue.Outer(o);
                    const u64 oc = o ? ue.Class(o) : 0;
                    if (!oc)
                        break;
                    const std::string& cn = Info(oc).name;
                    for (const char* wd : kRsxWidgetWords)
                        if (cn.find(wd) != std::string::npos)
                            w = o;
                }
                const PropInfo& pt = Prop(tcls, "Text");
                if (!w || pt.off < 0)
                    continue;
                ++r.tb_widget;
                const std::string txt = ReadFText(tb + static_cast<u64>(pt.off));
                if (txt.empty())
                    continue;
                ++r.tb_text;
                const PropInfo& pv = Prop(tcls, "Visibility");
                u8 vis{};
                if (pv.off >= 0)
                    ue.Get(tb + static_cast<u64>(pv.off), vis);
                ++r.texts;
                RsxEmit(r, "T " + Info(ue.Class(w)).name + " " + ue.ObjectName(w) + " " + ue.ObjectName(tb) + OuterChain(tb, 2) + " vis=" + std::to_string(vis) + " = '" +
                               RsxClean(txt, 200) + "'");
            } else if (r.phase == 4) { // widget-tree walk of every live quest / navigation user widget
                if (r.wi >= r.ws.size()) {
                    RsxEmit(r, "WALKDIAG widgets " + std::to_string(r.ws.size()) + " texts " + std::to_string(r.wtexts));
                    r.phase = 5;
                    continue;
                }
                const u64 w = r.ws[r.wi++];
                if (PlausibleObject(w))
                    RsxWidgetWalk(r, w);
            } else if (r.phase == 5) { // schema of text / quest tables that have no live object
                if (r.sci >= r.sc.size()) {
                    r.phase = 2;
                    continue;
                }
                const u64 cls = r.sc[r.sci++];
                std::string line = "S " + Info(cls).name + ": ";
                std::vector<u64> fl;
                FliUe::Reflection::FieldInfo f;
                u64 c = cls;
                for (int d = 0; c && d < 6; ++d, c = ue.Super(c)) {
                    const std::string cn = ue.ObjectName(c);
                    bool base = false;
                    for (const char* e : kRsxEngineBases)
                        base |= cn == e;
                    if (base)
                        continue;
                    ue.Fields(c, fl);
                    for (u64 fp : fl)
                        if (ue.Field(fp, f))
                            line += f.name + ":" + RsxTypeName(f) + "@" + Hex(f.offset) + " ";
                }
                RsxEmit(r, line);
            } else { // reflected values of the live objects
                if (!r.open) {
                    if (r.ci >= r.plan.size()) {
                        Log("RSX END pass " + std::to_string(rsx_runs) + " lines " + std::to_string(r.lines) + " objects " + std::to_string(r.objects) + " texts " +
                            std::to_string(r.texts) + "+" + std::to_string(r.wtexts) + (r.lines >= kRsxPassLines ? " (line cap)" : ""));
                        r.done = true;
                        break;
                    }
                    const Rsx::Item& it = r.plan[r.ci];
                    if (r.oi >= it.objs.size()) {
                        ++r.ci;
                        r.oi = 0;
                        continue;
                    }
                    const u64 obj = it.objs[r.oi++];
                    if (!PlausibleObject(obj) || ue.Class(obj) != it.cls)
                        continue;
                    r.obj = obj;
                    r.cls = it.cls;
                    ++r.objects;
                    const std::string& cname = Info(it.cls).name;
                    r.label = (it.tag.empty() ? "" : it.tag + ":") + cname + "#" + std::to_string(r.oi - 1);
                    r.obj_arr = it.arr;
                    r.obj_map = it.map;
                    if (const RsxFullCfg* cfg = RsxCfg(cname)) {
                        r.obj_arr = cfg->arr;
                        r.obj_map = cfg->map;
                    } else if (it.arr < 0 && RsxTextClass(cname)) {
                        r.obj_arr = r.obj_map = 10;
                    }
                    r.obj_full = r.obj_arr >= 0;
                    r.gdd = cname.rfind("GDD", 0) == 0;
                    RsxEmit(r, "O " + r.label + " 0x" + Hex(obj) + " name=" + ue.ObjectName(obj) + " chain=" + ChainText(it.cls) + " outer=" + OuterChain(obj, 3) +
                                   " count=" + std::to_string(it.count) + (r.obj_full ? " full" : ""));
                    r.supers.clear();
                    r.nfields = 0;
                    r.line0 = r.lines;
                    u64 c = it.cls;
                    for (int d = 0; c && d < 24; ++d, c = ue.Super(c)) {
                        const std::string cn = ue.ObjectName(c);
                        bool base = false;
                        for (const char* e : kRsxEngineBases)
                            base |= cn == e;
                        if (!base)
                            r.supers.push_back(c);
                    }
                    r.si = 0;
                    r.fl_loaded = false;
                    r.open = true;
                    continue;
                }
                if (ue.Class(r.obj) != r.cls || r.si >= r.supers.size()) { // gone, or all classes of the chain done
                    if (r.open && (r.gdd || r.obj_full))
                    {
                        RsxFlush(r);
                        RsxEmit(r, "E " + r.label + " fields=" + std::to_string(r.nfields) + " lines=" + std::to_string(r.lines - r.line0) + " size=0x" + Hex(ue.StructSize(r.cls)) +
                                       " classes=" + std::to_string(r.supers.size()) + " class_done=" + std::to_string(r.si));
                        if (r.nfields == 0 && PlausibleObject(r.obj))
                            Raw("rsx2 R " + r.label, r.obj + 0x28, 0x100);
                    }
                    RsxFlush(r);
                    r.open = false;
                    continue;
                }
                if (!r.fl_loaded) {
                    RsxFlush(r);
                    ue.Fields(r.supers[r.si], r.fl);
                    r.fi = 0;
                    r.fl_loaded = true;
                    r.prefix = "P " + r.label + " " + ue.ObjectName(r.supers[r.si]) + ":";
                }
                if (r.fi >= r.fl.size()) {
                    RsxFlush(r);
                    ++r.si;
                    r.fl_loaded = false;
                    continue;
                }
                FliUe::Reflection::FieldInfo f;
                ++r.nfields;
                if (!ue.Field(r.fl[r.fi++], f))
                    continue;
                const bool qr = r.gdd && (f.name.find("Quest") != std::string::npos || f.name.find("Request") != std::string::npos);
                if (r.obj_full)
                    RsxLimits(true, r.obj_arr, r.obj_map);
                else if (qr)
                    RsxLimits(true, 40, 40);
                else
                    RsxLimits(false, 0, 0);
                std::string ty = f.type;
                if (ty.size() > 8 && ty.compare(ty.size() - 8, 8, "Property") == 0)
                    ty.resize(ty.size() - 8);
                const std::string item = f.name + ":" + ty + "@" + Hex(f.offset) + "=" + RsxVal(r.supers[r.si], r.obj, f, r.obj + f.offset, 0, false);
                if (r.prefix.size() + r.text.size() + item.size() > (r.obj_full || qr ? 1300u : 520u))
                    RsxFlush(r);
                r.text += (r.text.empty() ? "" : " ") + item;
            }
        }
        if (r.done && r.lines >= kRsxPassLines)
            Log("RSX END pass " + std::to_string(rsx_runs) + " (line cap) objects " + std::to_string(r.objects) + " texts " + std::to_string(r.texts));
        if (r.done)
            rsx_busy = false;
        else
            jobs.push_front([this, rp] { RsxStep(rp); });
    }
    // the trigger: once per new area (10 s after arriving, at most kRsxAutoRuns per session) or when <files>/fli-rsx appears; a fresh sweep first
    // so the object lists are current
    void StepRsx() {
        if (!FLI_RESEARCH || rsx_busy)
            return;
        const auto now = Clock::now();
        if (area != rsx_seen_area) {
            rsx_seen_area = area;
            rsx_seen_at = now;
        }
        if (rsx_stage == 0) {
            const bool due = pawn && sweep_pawn && !area.empty() && area != "TitleLevel" && area != rsx_done_area && rsx_auto_runs < kRsxAutoRuns &&
                             now - rsx_seen_at > std::chrono::seconds(10) && now - rsx_last > std::chrono::seconds(20);
            if (!(rsx_force || due) || sweeping || !sweep_done || rsx_runs >= kRsxMaxRuns)
                return;
            StartSweep();
            rsx_stage = 1;
            rsx_stage_at = now;
            return;
        }
        if (now - rsx_stage_at > std::chrono::seconds(180)) {
            rsx_stage = 0;
            rsx_force = false;
            rsx_last = now;
            return;
        }
        if (sweeping || !sweep_done)
            return;
        rsx_stage = 0;
        const bool forced = rsx_force;
        rsx_force = false;
        RsxStart(forced);
    }

    void RunJobs() {
        const auto start = Clock::now();
        while (!jobs.empty() && Us(start) < kJobBudgetUs) {
            auto job = std::move(jobs.front());
            jobs.pop_front();
            job();
        }
    }

    // ---- chain ---------------------------------------------------------------------------------------------------
    void StepChain() {
        world = pc = pawn = ps = 0;
        int st = 0;
        u64 vp{}, gi{}, lp{};
        if (engine && ue.Class(engine) == engine_class) {
            st = 1;
            vp = Ptr(engine, "GameViewport");
            if (vp) {
                st = 2;
                world = Ptr(vp, "World");
            }
            if (world) {
                st = 3;
                gi = Ptr(world, "OwningGameInstance");
            }
            if (gi) {
                st = 4;
                std::vector<u64> lps;
                PtrList(gi, "LocalPlayers", 4, lps);
                lp = lps.empty() ? 0 : lps[0];
            }
            if (lp) {
                st = 5;
                pc = Ptr(lp, "PlayerController");
            }
            if (pc) {
                st = 6;
                pawn = Ptr(pc, "AcknowledgedPawn");
                if (!pawn)
                    pawn = Ptr(pc, "Pawn");
                ps = Ptr(pc, "PlayerState");
            }
            if (pawn) {
                st = 7;
                if (!ps)
                    ps = Ptr(pawn, "PlayerState");
            }
        } else if (engine) {
            Log("GameEngine object changed; sweeping again");
            sweep_done = false;
            engine = 0;
            StartSweep();
        }
        if (st != stage) {
            static const char* names[] = {"no engine", "engine", "viewport", "world", "gameinstance", "localplayer", "controller", "pawn"};
            Log(std::string("chain stage ") + names[st] + " (engine 0x" + Hex(engine) + " world 0x" + Hex(world) + " pc 0x" + Hex(pc) +
                " pawn 0x" + Hex(pawn) + " ps 0x" + Hex(ps) + ")");
            stage = st;
        }
#if FLI_RESEARCH
        if (!dumped && sweep_done && engine && (pawn || Clock::now() - sweep_done_at > std::chrono::seconds(900)))
            QueueResearch(vp, gi, lp);
#endif
    }

    void RefreshComps(u64 obj, std::vector<u64>& out) {
        Components(obj, out);
    }

    // ---- party ---------------------------------------------------------------------------------------------------
    // The companions are the occupied entries of the friend / support / guest status arrays (a character status handle and a
    // param id), ordered by m_addOrder. Their world actors (ScnCharaManager.m_scnCharaList, matched by m_charaStHdl) only give
    // the radar position.
    int party_names_logged{}, party_scan_n{};
    std::string roster_sig;
    void StepParty() {
        if (!world || !pawn || !sc.resolved)
            return;
        if (Clock::now() - party_scan_at < std::chrono::milliseconds(1000))
            return;
        party_scan_at = Clock::now();
        std::vector<u64> actors;
        if (scn_mgr && ue.Class(scn_mgr) == scn_cls && Live(scn_mgr))
            PtrList(scn_mgr, "m_scnCharaList", 600, actors);
        std::unordered_map<u32, u64> by_handle;
        std::vector<std::pair<std::string, u64>> by_name;
        for (u64 a : actors) {
            by_name.push_back({ue.ObjectName(a), a});
            const u64 cls = ue.Class(a);
            const PropInfo& ph = Prop(cls, "m_charaStHdl");
            u32 h{};
            if (ph.off >= 0 && ue.Get(a + static_cast<u64>(ph.off), h) && h)
                by_handle[h] = a;
        }
        if (party_names_logged < 3 && party_scan_n++ % 30 == 0) {
            ++party_names_logged;
            Line l{*this, "scn chara actors (" + std::to_string(actors.size()) + "):"};
            for (std::size_t i = 0; i < actors.size() && i < 60; ++i)
                l.Add(ue.ObjectName(actors[i]) + "(" + Info(ue.Class(actors[i])).name + ")");
            l.Flush();
        }
        struct Cand {
            u32 order;
            int k, idx;
            u32 handle;
            std::string param;
            u32 lv;
        };
        std::vector<Cand> cands;
        std::string skipped;
        for (int k : {1, 3, 2}) {
            u64 data;
            s32 num;
            if (!ArrayAt(k, data, num))
                continue;
            const ElemLayout& e = sc.el[k];
            std::vector<u8> buf(static_cast<std::size_t>(num) * e.size);
            if (!ue.Read(data, buf.data(), buf.size()))
                continue;
            for (s32 i = 0; i < num; ++i) {
                const u8* b = &buf[static_cast<std::size_t>(i) * e.size];
                u32 h{}, pn{};
                std::memcpy(&h, b + e.hdl, 4);
                if (e.param >= 0)
                    std::memcpy(&pn, b + e.param, 4);
                u32 hp0{};
                if (e.now_hp >= 0)
                    std::memcpy(&hp0, b + e.now_hp, 4);
                if (h && !pn && k != 1 && hp0 > 0 && e.param >= 0) {
                    // a temporary guest / support member whose param id reads None: keep it (the name then comes from the HUD / actor)
                    skipped += std::string(kArrays[k]) + "[" + std::to_string(i) + "] h" + std::to_string(h) + " param None hp" + std::to_string(hp0) + " (kept); ";
                } else if (!h || !pn) {
                    if (h)
                        skipped += std::string(kArrays[k]) + "[" + std::to_string(i) + "] h" + std::to_string(h) + " param None hp" + std::to_string(hp0) + " (skipped); ";
                    continue;
                }
                bool dup = false;
                for (const Cand& o : cands)
                    dup |= o.handle == h;
                if (dup)
                    continue;
                std::uint16_t ord{};
                if (e.add_order >= 0)
                    std::memcpy(&ord, b + e.add_order, 2);
                std::uint16_t lv{};
                if (e.lv >= 0 && e.lvk == KU16)
                    std::memcpy(&lv, b + e.lv, 2);
                cands.push_back({ord ? ord : 0xFFFFu, k, i, h, pn ? ue.Name(pn) : std::string{}, lv});
            }
        }
        std::sort(cands.begin(), cands.end(), [](const Cand& a, const Cand& b) {
            return std::tie(a.order, a.k, a.idx) < std::tie(b.order, b.k, b.idx);
        });
        std::string sig;
        for (const Cand& c : cands)
            sig += std::string(kArrays[c.k]) + "[" + std::to_string(c.idx) + "] h" + std::to_string(c.handle) + " " + c.param + " ord" +
                   std::to_string(c.order) + " lv" + std::to_string(c.lv) + (by_handle.count(c.handle) ? " actor " + ue.ObjectName(by_handle[c.handle]) : " no-handle-actor") + "; ";
        sig += "| hud sub " + std::to_string(hud_sub.size()) + ":";
        for (std::size_t i = 0; i < hud_sub.size(); ++i)
            sig += " " + ue.ObjectName(hud_sub[i]) + "='" + (i < hud_names.size() ? hud_names[i] : std::string{}) + "'";
        if (!skipped.empty())
            sig += " | not listed: " + skipped;
        if (sig != roster_sig) {
            roster_sig = sig;
            LogR("roster: " + sig);
        }
        for (int i = 0; i < 3; ++i) {
            const Cand* c = i < static_cast<int>(cands.size()) ? &cands[static_cast<std::size_t>(i)] : nullptr;
            const u32 h = c ? c->handle : 0;
            if (h != party_hdl[i]) {
                party_hdl[i] = h;
                m_text_name[i] = false; // another character in the slot: its name is looked up again
                party_arr[i] = c ? c->k : -1;
                party_idx[i] = c ? c->idx : -1;
                actor_names[i] = c ? c->param : std::string{};
            }
            u64 actor = h && by_handle.count(h) ? by_handle[h] : 0;
            if (!actor && c)
                for (const auto& [n, a] : by_name)
                    if (n.size() > c->param.size() && n.compare(0, c->param.size(), c->param) == 0 && n[c->param.size()] == '_')
                        actor = a;
            party[i] = actor && Live(actor) ? actor : 0;
        }
    }

    // ---- game data: GDDCharaStatus ---------------------------------------------------------------------------------
    // GDDCharaStatus.m_permanent (CharaStatusGroupP) holds four arrays of CharaStatusP subclasses; all offsets are
    // resolved by property name at runtime.
    struct MapDesc {
        s64 off{-1};
        Kind key{KNone}, val{KNone};
        u32 val_off{8}, stride{20};
        bool ok{};
    };
    struct ElemLayout {
        u64 st{};
        u32 size{};
        s64 hdl{-1}, now_hp{-1}, now_sp{-1}, max_hp{-1}, max_sp{-1}, rnow_hp{-1}, rnow_sp{-1}, param{-1}, name{-1}, life_id{-1}, lv{-1},
            exp{-1};
        s64 add_order{-1};
        Kind lvk{KNone}, expk{KNone};
        MapDesc lv_map, exp_map;
        bool valid() const { return st && size && hdl >= 0 && now_hp >= 0; }
    };
    struct StatusCtx {
        u64 obj{}, cls{};
        bool resolved{};
        s64 perm_off{-1};
        ElemLayout el[4]; // avatar, friend, guest, support
        s64 arr_off[4]{-1, -1, -1, -1};
        int bad{};
    } sc;
    static constexpr const char* kArrays[4] = {"m_stAvatarP", "m_stFriendP", "m_stGuestP", "m_stSupportP"};
    u64 scn_mgr{}, scn_cls{};
    Clock::time_point status_at{}, party_scan_at{}, status_resweep_at{};
    int hpdiff_logs{};

    MapDesc MapOf(u64 st, const char* name) {
        MapDesc d;
        const PropInfo& pi = Prop(st, name);
        if (pi.off < 0 || pi.type != "MapProperty")
            return d;
        d.off = pi.off;
        FliUe::Reflection::FieldInfo k, v;
        const u64 kp = ue.FieldStruct(pi.field), vp = ue.FieldInner(pi.field);
        if (!kp || !vp || !ue.Field(kp, k) || !ue.Field(vp, v))
            return d;
        d.key = KindOf(k.type);
        d.val = KindOf(v.type);
        s32 lay[6]{};
        // FScriptMapLayout as read on the device: ValueOffset, HashNextIdOffset, HashIndexOffset, element Size, alignment, sparse size
        if (ue.Read(pi.field + 0x80, lay, sizeof lay) && lay[0] >= 4 && lay[0] <= 48 && lay[3] >= 12 && lay[3] <= 80 && lay[0] < lay[3]) {
            d.val_off = static_cast<u32>(lay[0]);
            d.stride = static_cast<u32>(lay[3]);
        }
        Log("map " + std::string(name) + " key " + k.type + " value " + v.type + " layout " + std::to_string(lay[0]) + "," + std::to_string(lay[1]) + "," +
            std::to_string(lay[2]) + "," + std::to_string(lay[3]) + "," + std::to_string(lay[4]) + "," + std::to_string(lay[5]) + " -> valoff " +
            std::to_string(d.val_off) + " stride " + std::to_string(d.stride));
        d.ok = d.key == KName && d.val != KNone && d.val != KStr && d.val != KName;
        return d;
    }
    // (raw FName, value) of every live element of a TMap<FName, number>
    bool MapRead(u64 map, const MapDesc& d, std::vector<std::pair<u64, double>>& out) {
        out.clear();
        u64 data{}, sec{};
        s32 num{}, nbits{};
        u32 inl[4]{};
        if (!d.ok || !ue.Get(map, data) || !ue.Get(map + 8, num) || !ue.Get(map + 0x28, nbits) || !data || num <= 0 || num > 4096 || nbits < num)
            return false;
        if (!ue.Read(map + 0x10, inl, sizeof inl) || !ue.Get(map + 0x20, sec))
            return false;
        std::vector<u32> big;
        const u32* bits = inl;
        if (sec) {
            big.resize(static_cast<std::size_t>((num + 31) / 32));
            if (!ue.Read(sec, big.data(), big.size() * 4))
                return false;
            bits = big.data();
        } else if (num > 128)
            return false;
        std::vector<u8> buf(static_cast<std::size_t>(num) * d.stride);
        if (!ue.Read(data, buf.data(), buf.size()))
            return false;
        for (s32 i = 0; i < num; ++i) {
            if (!((bits[i >> 5] >> (i & 31)) & 1))
                continue;
            const u8* e = &buf[static_cast<std::size_t>(i) * d.stride];
            u64 key;
            std::memcpy(&key, e, 8);
            double v = 0;
            const u8* p = e + d.val_off;
            switch (d.val) {
            case KI8: v = static_cast<std::int8_t>(*p); break;
            case KU8: v = *p; break;
            case KI16: { std::int16_t x; std::memcpy(&x, p, 2); v = x; break; }
            case KU16: { std::uint16_t x; std::memcpy(&x, p, 2); v = x; break; }
            case KI32: { s32 x; std::memcpy(&x, p, 4); v = x; break; }
            case KU32: { u32 x; std::memcpy(&x, p, 4); v = x; break; }
            case KI64: { s64 x; std::memcpy(&x, p, 8); v = static_cast<double>(x); break; }
            case KF32: { float x; std::memcpy(&x, p, 4); v = std::isfinite(x) ? x : 0; break; }
            case KF64: { double x; std::memcpy(&x, p, 8); v = std::isfinite(x) ? x : 0; break; }
            default: break;
            }
            out.push_back({key, v});
        }
        return true;
    }
    std::string RawName(u64 raw) {
        std::string s = ue.Name(static_cast<u32>(raw));
        if (const u32 n = static_cast<u32>(raw >> 32))
            s += "_" + std::to_string(n - 1);
        return s;
    }

    ElemLayout LayoutOf(u64 st, u32 size) {
        ElemLayout e;
        e.st = st;
        e.size = size;
        auto off = [&](const char* n) { return Prop(st, n).off; };
        e.hdl = off("m_charaStHdl");
        e.now_hp = off("m_nowHp");
        e.now_sp = off("m_nowSp");
        e.max_hp = off("rateMaxHp");
        e.max_sp = off("rateMaxSp");
        e.rnow_hp = off("rateNowHp");
        e.rnow_sp = off("rateNowSp");
        e.param = off("m_paramId");
        e.name = off("m_name");
        e.life_id = off("m_lifeId");
        e.add_order = off("m_addOrder");
        const PropInfo& lv = Prop(st, "m_lv");
        const PropInfo& ex = Prop(st, "m_exp");
        if (lv.type == "MapProperty")
            e.lv_map = MapOf(st, "m_lv");
        else {
            e.lv = lv.off;
            e.lvk = KindOf(lv.type);
        }
        if (ex.type == "MapProperty")
            e.exp_map = MapOf(st, "m_exp");
        else {
            e.exp = ex.off;
            e.expk = KindOf(ex.type);
        }
        return e;
    }

    void PickObjects() {
        u64 st_obj{}, st_cls{};
        scn_mgr = scn_cls = 0;
        for (const auto& [cls, t] : tally) {
            if (!t.first)
                continue;
            const std::string& n = Info(cls).name;
            if (n == "GDDCharaStatus")
                st_obj = t.first, st_cls = cls;
            else if (n == "ScnCharaManager")
                scn_mgr = t.first, scn_cls = cls;
        }
        if (st_obj != sc.obj || st_cls != sc.cls) {
            sc = StatusCtx{};
            sc.obj = st_obj;
            sc.cls = st_cls;
            Log("GDDCharaStatus 0x" + Hex(st_obj) + " ScnCharaManager 0x" + Hex(scn_mgr));
        }
    }
    bool ResolveStatus() {
        if (sc.resolved)
            return true;
        if (!sc.obj)
            return false;
        const PropInfo& perm = Prop(sc.cls, "m_permanent");
        if (perm.off < 0)
            return false;
        const u64 group = ue.FieldStruct(perm.field);
        if (!group)
            return false;
        sc.perm_off = perm.off;
        for (int k = 0; k < 4; ++k) {
            sc.arr_off[k] = Prop(group, kArrays[k]).off;
            const auto [st, size] = ue.ArrayStruct(group, kArrays[k]);
            if (st && size)
                sc.el[k] = LayoutOf(st, size);
            Log(std::string("status array ") + kArrays[k] + " off " + Hex(static_cast<u64>(sc.arr_off[k])) + " elem " + (st ? ue.ObjectName(st) : "?") +
                " size " + Hex(size));
        }
        sc.resolved = sc.el[0].valid();
        return sc.resolved;
    }
    // data pointer and count of one status array
    bool ArrayAt(int k, u64& data, s32& num) {
        if (sc.arr_off[k] < 0 || !sc.el[k].valid())
            return false;
        const u64 at = sc.obj + static_cast<u64>(sc.perm_off) + static_cast<u64>(sc.arr_off[k]);
        return ue.Get(at, data) && ue.Get(at + 8, num) && data && num > 0 && num <= 4096;
    }

    struct Chara {
        bool ok{};
        u32 handle{};
        Vals v;
        std::string param;
        u64 life_raw{};
    };
    std::unordered_map<std::string, std::string> life_names;
    std::string LifeName(const std::string& id) {
        const auto it = life_names.find(id);
        return it == life_names.end() ? id : it->second;
    }
    bool ReadChara(int k, u64 base, Chara& c) {
        const ElemLayout& e = sc.el[k];
        c = Chara{};
        u32 hdl{}, hp{}, spv{}, mhp{}, msp{}, nhp{}, nsp{};
        if (!ue.Get(base + static_cast<u64>(e.hdl), hdl))
            return false;
        c.handle = hdl;
        auto u = [&](s64 o, u32& out) { return o >= 0 && ue.Get(base + static_cast<u64>(o), out); };
        if (!u(e.now_hp, hp) || !u(e.now_sp, spv))
            return false;
        u(e.max_hp, mhp), u(e.max_sp, msp), u(e.rnow_hp, nhp), u(e.rnow_sp, nsp);
        c.v.has[HP] = c.v.has[SP] = true;
        c.v.v[HP] = hp, c.v.v[SP] = spv;
        c.v.has[HPMAX] = c.v.has[SPMAX] = true;
        c.v.v[HPMAX] = mhp, c.v.v[SPMAX] = msp;
        if (hdl && hpdiff_logs < 60 && mhp && (hp != nhp || nhp != mhp || spv != nsp)) {
            ++hpdiff_logs;
            LogR("hpdiff k=" + std::to_string(k) + " nowHp " + std::to_string(hp) + " rateNowHp " + std::to_string(nhp) + " rateMaxHp " +
                std::to_string(mhp) + " nowSp " + std::to_string(spv) + " rateNowSp " + std::to_string(nsp) + " rateMaxSp " + std::to_string(msp));
        }
        if (e.param >= 0) {
            c.param = ReadFName(base + static_cast<u64>(e.param));
            if (c.param == "None")
                c.param.clear();
        }
        if (e.name >= 0) {
            c.v.text[NAME] = ReadFString(base + static_cast<u64>(e.name));
            c.v.has[NAME] = !c.v.text[NAME].empty();
        }
        if (e.life_id >= 0) {
            ue.Get(base + static_cast<u64>(e.life_id), c.life_raw);
            const std::string id = ReadFName(base + static_cast<u64>(e.life_id));
            if (id != "None" && !id.empty())
                c.v.text[LIFE] = id, c.v.has[LIFE] = true;
        }
        std::vector<std::pair<u64, double>> kv;
        if (e.lv_map.off >= 0) {
            if (MapRead(base + static_cast<u64>(e.lv_map.off), e.lv_map, kv))
                for (const auto& [key, v] : kv)
                    if (key == c.life_raw)
                        c.v.has[LEVEL] = true, c.v.v[LEVEL] = v;
        } else if (e.lv >= 0 && e.lvk != KNone) {
            double v;
            if (ReadNum(base + static_cast<u64>(e.lv), e.lvk, v))
                c.v.has[LEVEL] = true, c.v.v[LEVEL] = v;
        }
        if (e.exp_map.off >= 0) {
            if (MapRead(base + static_cast<u64>(e.exp_map.off), e.exp_map, kv))
                for (const auto& [key, v] : kv)
                    if (key == c.life_raw)
                        c.v.has[EXP] = true, c.v.v[EXP] = v;
        } else if (e.exp >= 0 && e.expk != KNone) {
            double v;
            if (ReadNum(base + static_cast<u64>(e.exp), e.expk, v))
                c.v.has[EXP] = true, c.v.v[EXP] = v;
        }
        c.ok = true;
        return true;
    }
    // the element of array k with this handle (-1: none)
    int FindHandle(int k, u32 handle, u64* base_out = nullptr) {
        u64 data;
        s32 num;
        if (!handle || !ArrayAt(k, data, num))
            return -1;
        const ElemLayout& e = sc.el[k];
        std::vector<u8> buf(static_cast<std::size_t>(num) * e.size);
        if (!ue.Read(data, buf.data(), buf.size()))
            return -1;
        for (s32 i = 0; i < num; ++i) {
            u32 h;
            std::memcpy(&h, &buf[static_cast<std::size_t>(i) * e.size + static_cast<std::size_t>(e.hdl)], 4);
            if (h == handle) {
                if (base_out)
                    *base_out = data + static_cast<u64>(i) * e.size;
                return i;
            }
        }
        return -1;
    }

    // ---- research 2: map decoding, data tables, text sources ------------------------------------------------------------
    void DumpMaps() {
        if (!ResolveStatus())
            return;
        u64 data;
        s32 num;
        if (!ArrayAt(0, data, num))
            return;
        const ElemLayout& e = sc.el[0];
        for (const MapDesc* m : {&e.lv_map, &e.exp_map}) {
            std::vector<std::pair<u64, double>> kv;
            std::string line = std::string("avatar map ") + (m == &e.lv_map ? "m_lv" : "m_exp") + ":";
            if (MapRead(data + static_cast<u64>(m->off), *m, kv))
                for (const auto& [key, v] : kv)
                    line += " " + RawName(key) + "=" + std::to_string(static_cast<long long>(v));
            else
                line += " unreadable";
            LogR(line);
        }
        Raw("avatar.m_lv", data + static_cast<u64>(e.lv_map.off), 0x50);
    }
    bool LooksLikeMap(u64 at, u32& num) {
        u64 data{};
        s32 n{}, mx{}, bits{}, hs{};
        if (!ue.Get(at, data) || !ue.Get(at + 8, n) || !ue.Get(at + 12, mx) || !ue.Get(at + 0x28, bits) || !ue.Get(at + 0x48, hs))
            return false;
        num = static_cast<u32>(n);
        return data > 0x10000 && (data & 7) == 0 && n > 0 && n <= mx && mx < (1 << 22) && bits == n && hs > 0 && (hs & (hs - 1)) == 0;
    }
    void DumpTables() {
        std::vector<std::pair<std::string, u64>> named;
        for (u64 o : datatables)
            named.push_back({ue.ObjectName(o), o});
        std::sort(named.begin(), named.end());
        LogR("datatables: " + std::to_string(named.size()));
        const char* words[] = {"exp", "level", "lv", "life", "text", "name", "job", "chara", "param", "status"};
        int dumped = 0;
        Line line{*this, "dt names:"};
        for (const auto& [n, o] : named)
            line.Add(n);
        line.Flush();
        for (const auto& [n, o] : named) {
            const std::string low = Lower(n);
            bool match = false;
            for (const char* w : words)
                match |= low.find(w) != std::string::npos;
            if (!match || dumped >= 24)
                continue;
            const u64 rs = Ptr(o, "RowStruct");
            if (!rs)
                continue;
            ++dumped;
            LogR("dt " + n + " rowstruct " + ue.ObjectName(rs));
            DumpProps("dt " + n, rs, false);
            u32 num{};
            s64 mo = -1;
            for (u32 off = 0x28; off < 0x120; off += 8)
                if (LooksLikeMap(o + off, num)) {
                    mo = off;
                    break;
                }
            if (mo < 0) {
                LogR("dt " + n + ": row map not found");
                continue;
            }
            LogR("dt " + n + " rows " + std::to_string(num) + " map@" + Hex(static_cast<u64>(mo)));
            u64 data{};
            ue.Get(o + static_cast<u64>(mo), data);
            for (u32 i = 0; i < num && i < 4; ++i) {
                u64 key{}, row{};
                if (!ue.Get(data + 24ull * i, key) || !ue.Get(data + 24ull * i + 8, row) || !row)
                    continue;
                Line l{*this, "dt " + n + " row " + RawName(key) + ":"};
                ValuesOf(l, "", row, rs, 0);
                l.Flush();
            }
        }
    }
    void DumpClassNames() {
        static const char* words[] = {"exp", "table", "master", "text", "loc", "string", "lang", "message", "dictionary", "gds", "gdm", "param",
                                      "level", "life", "npc", "name"};
        std::vector<std::string> rows;
        for (const auto& [cls, t] : tally) {
            const std::string& n = Info(cls).name;
            const std::string low = Lower(n);
            bool match = false;
            for (const char* w : words)
                match |= low.find(w) != std::string::npos;
            if (!match || low.find("texture") != std::string::npos || low.find("widget") != std::string::npos || low.find("material") != std::string::npos ||
                low.rfind("btt_", 0) == 0 || low.rfind("bp_", 0) == 0 || low.find("anim") != std::string::npos || n.size() > 60 || low.find("property") != std::string::npos)
                continue;
            rows.push_back(n + " x" + std::to_string(t.count));
        }
        std::sort(rows.begin(), rows.end());
        Line l{*this, "class names:"};
        for (const auto& r : rows)
            l.Add(r);
        l.Flush();
    }
    // FText -> its display string: the text data's shared string pointer sits at an offset that differs per build, so look for it
    std::string ReadFText(u64 at) {
        u64 data{};
        if (!ue.Get(at, data) || data < 0x10000 || (data & 7))
            return {};
        u64 q[16]{};
        if (!ue.Read(data, q, sizeof q))
            return {};
        for (int i = 1; i < 16; ++i) {
            if (q[i] < 0x10000 || (q[i] & 7))
                continue;
            u64 fs{};
            s32 num{}, mx{};
            if (!ue.Get(q[i], fs) || !ue.Get(q[i] + 8, num) || !ue.Get(q[i] + 12, mx) || fs < 0x10000 || (fs & 1) || num < 1 || num > 200 || mx < num || mx > 4096)
                continue;
            std::vector<char16_t> w(static_cast<std::size_t>(num));
            if (!ue.Read(fs, w.data(), w.size() * 2) || w.back() != 0)
                continue;
            bool ok = num > 1;
            for (int k = 0; k + 1 < num && ok; ++k)
                ok = w[static_cast<std::size_t>(k)] >= 0x20 && w[static_cast<std::size_t>(k)] < 0xD800;
            if (ok)
                return Utf8(w);
        }
        return {};
    }
    std::string OuterChain(u64 o, int n) {
        std::string s;
        for (int i = 0; i < n && o; ++i) {
            o = ue.Outer(o);
            if (o)
                s += "<" + ue.ObjectName(o);
        }
        return s;
    }
    void DumpWidgets() {
        std::size_t shown = 0;
        Line l{*this, ""};
        for (u64 o : textblocks) {
            if (shown >= 420)
                break;
            const u64 cls = ue.Class(o);
            const PropInfo& pi = Prop(cls, "Text");
            if (pi.off < 0)
                continue;
            const std::string t = ReadFText(o + static_cast<u64>(pi.off));
            if (t.empty())
                continue;
            const std::string chain = OuterChain(o, 3);
            static const char* keys[] = {"RPG_", "Party", "Gauge", "Exp", "Character_Detail", "Life_Detail", "CharaMain"};
            bool hit = false;
            for (const char* k : keys)
                hit |= chain.find(k) != std::string::npos;
            if (!hit)
                continue;
            ++shown;
            LogR("tb " + ue.ObjectName(o) + chain + " = '" + t + "' 0x" + Hex(o));
        }
        LogR("textblocks " + std::to_string(textblocks.size()) + " shown " + std::to_string(shown) + (textblocks.empty() ? "" : " class " + ChainText(ue.Class(textblocks[0]))));
        std::size_t bars = 0;
        for (u64 o : progressbars) {
            const u64 cls = ue.Class(o);
            const PropInfo& pi = Prop(cls, "Percent");
            float pct{};
            if (pi.off < 0 || !ue.Get(o + static_cast<u64>(pi.off), pct) || bars >= 300)
                continue;
            ++bars;
            char b[32];
            std::snprintf(b, sizeof b, "%g", static_cast<double>(pct));
            LogR("bar " + ue.ObjectName(o) + OuterChain(o, 3) + " percent " + b + " class " + Info(cls).name + " 0x" + Hex(o));
        }
        LogR("progressbars " + std::to_string(progressbars.size()));
    }
    void DumpHud() {
        LogR("hud main " + std::to_string(hud_main.size()) + " sub " + std::to_string(hud_sub.size()));
        auto text_of = [&](u64 widget, const char* member, const std::string& label) {
            const u64 tb = HudTb(widget, member);
            if (!tb) {
                const PropInfo& m = Prop(ue.Class(widget), member);
                u64 raw{};
                if (m.off >= 0)
                    ue.Get(widget + static_cast<u64>(m.off), raw);
                LogR("hud " + label + "." + member + " widget 0x" + Hex(widget) + " " + ue.ObjectName(widget) + " class " + ChainText(ue.Class(widget)) + " off " +
                     Hex(static_cast<u64>(m.off)) + " raw 0x" + Hex(raw) + " rawclass 0x" + Hex(ue.Class(raw)));
                return;
            }
            const PropInfo& pi = Prop(ue.Class(tb), "Text");
            LogR("hud " + label + "." + member + " tb 0x" + Hex(tb) + " class " + ChainText(ue.Class(tb)) + " Text@" + Hex(static_cast<u64>(pi.off)) + " -> '" +
                 ReadFText(tb + static_cast<u64>(pi.off)) + "'");
            if (pi.off < 0)
                return;
            u64 data{};
            ue.Get(tb + static_cast<u64>(pi.off), data);
            Raw("ftext", tb + static_cast<u64>(pi.off), 0x10);
            Raw("textdata", data, 0x60);
            u64 q[12]{};
            ue.Read(data, q, sizeof q);
            for (int i = 1; i < 12; ++i)
                if (q[i] > 0x10000 && !(q[i] & 7))
                    Raw("textdata.q" + std::to_string(i), q[i], 0x30);
        };
        for (std::size_t i = 0; i < hud_main.size(); ++i) {
            text_of(hud_main[i], "Text_Life_Name", "main" + std::to_string(i));
            text_of(hud_main[i], "Text_Chara_Name", "main" + std::to_string(i));
        }
        for (std::size_t i = 0; i < hud_sub.size(); ++i)
            text_of(hud_sub[i], "Text_Name", "sub" + std::to_string(i));
    }
    void DumpWidgetClasses() {
        static const char* pats[] = {"CharaMain", "CharaGau", "Character_Exp", "RPG_Party", "PartyChara", "RPG_Chara", "Detail_Param_Life", "Detail_Status_Param",
                                     "RPG_Status", "RPG_Hud", "RPG_Main", "Character_Button"};
        std::vector<std::pair<std::string, std::pair<u64, u64>>> picks;
        std::string all;
        for (const auto& [cls, t] : tally) {
            const std::string n = Info(cls).name;
            if (!t.first || (n.rfind("MenuLayer_", 0) != 0 && n.rfind("MenuGroup_", 0) != 0))
                continue;
            if (n.find("RPG") != std::string::npos)
                all += n + " x" + std::to_string(t.count) + " ";
            for (const char* p : pats)
                if (n.find(p) != std::string::npos) {
                    picks.push_back({n, {cls, t.first}});
                    break;
                }
        }
        LogR("rpg menu classes: " + all);
        std::sort(picks.begin(), picks.end());
        for (std::size_t i = 0; i < picks.size() && i < 24; ++i) {
            const auto [cls, obj] = picks[i].second;
            const std::string n = picks[i].first;
            jobs.push_back([this, n, cls, obj] {
                widget_stop = true;
                LogR("wcls " + n + " 0x" + Hex(obj) + " chain " + ChainText(cls));
                DumpProps("wcls " + n, cls, true);
                DumpValues("wcls " + n, obj);
                widget_stop = false;
            });
        }
    }
    void QueueResearch2() {
        jobs.push_back([this] { DumpHud(); });
        jobs.push_back([this] { DumpWidgetClasses(); });
        jobs.push_back([this] { DumpWidgets(); });
        jobs.push_back([this] { DumpMaps(); });
        jobs.push_back([this] { DumpClassNames(); });
        jobs.push_back([this] { DumpTables(); });
        jobs.push_back([this] {
            static const char* names[] = {"GDSCharaLevelConfig", "GDSLifeMasterSetting", "GDSLifeText_Noun", "GDSCharaText_Noun", "GDSInstantCharaLevelConfig",
                                          "GDULife", "GDUNpc", "FriendNpcController", "GDSFriendNpcLimitConfig", "GDSLicenseDataTable", "GDSLicenseRankData",
                                          "GDSSystemText_Noun", "GDSSkillText_Noun", "NpcManager", "GDSMenuCreateData"};
            for (const auto& [cls, t] : tally) {
                const std::string n = Info(cls).name;
                for (const char* w : names)
                    if (n == w && t.first) {
                        const u64 c = cls, o = t.first;
                        jobs.push_back([this, n, c, o] {
                            LogR("r2 " + n + " 0x" + Hex(o) + " chain " + ChainText(c));
                            DumpProps("r2 " + n, c, true);
                            DumpValues("r2 " + n, o);
                        });
                    }
            }
        });
        jobs.push_back([this] { Log("RESEARCH2 END (" + std::to_string(research_lines) + " lines)"); });
    }
    // Map research (one boot): the minimap transform candidates, dumped with object-valued properties and long arrays.
    void DumpMapClass(const std::vector<u64>& objs, u64 cls, u64 first, std::size_t instances, s32 rows) {
        const std::string n = Info(cls).name;
        widget_stop = n.rfind("Menu", 0) == 0;
        LogR("mm cls " + n + " chain " + ChainText(cls) + " first 0x" + Hex(first));
        DumpProps("mm " + n, cls, true);
        obj_vals = true;
        arr_cap = rows;
        std::size_t shown = 0;
        for (u64 o : objs)
            if (ue.Class(o) == cls && shown++ < instances) {
                Line line{*this, "mmv " + n + " " + ue.ObjectName(o) + " 0x" + Hex(o) + OuterChain(o, 3) + ":"};
                ValuesOf(line, "", o, cls, 0);
                line.Flush();
                if (n == "GDSMapMinimap" || n == "GDSMapData" || n == "GDSHugeMapData" || n == "GDSCraftMiniMapSetting")
                    DumpGdsMap(o, cls, n == "GDSMapMinimap" ? 60 : 3);
            }
        obj_vals = false;
        arr_cap = 6;
        widget_stop = false;
    }
    // GameDataAsset sheets: m_dataMap is a TMap<FName, row struct>
    void DumpGdsMap(u64 obj, u64 cls, int max_rows) {
        const PropInfo& pi = Prop(cls, "m_dataMap");
        if (pi.off < 0 || pi.type != "MapProperty") {
            LogR("gds: no m_dataMap");
            return;
        }
        const u64 vp = ue.FieldInner(pi.field);
        FliUe::Reflection::FieldInfo vf;
        if (!vp || !ue.Field(vp, vf)) {
            LogR("gds: value property unreadable");
            return;
        }
        const u64 rs = vf.type == "StructProperty" ? ue.FieldStruct(vp) : 0;
        s32 lay[6]{};
        ue.Read(pi.field + 0x80, lay, sizeof lay);
        const u32 val_off = static_cast<u32>(lay[0]), stride = static_cast<u32>(lay[3]);
        const u64 map = obj + static_cast<u64>(pi.off);
        u64 data{}, sec{};
        s32 num{}, nbits{};
        u32 inl[4]{};
        ue.Get(map, data), ue.Get(map + 8, num), ue.Get(map + 0x28, nbits), ue.Read(map + 0x10, inl, sizeof inl), ue.Get(map + 0x20, sec);
        LogR("gds " + ue.ObjectName(cls) + " rows " + std::to_string(num) + " valoff " + std::to_string(val_off) + " stride " + std::to_string(stride) +
             " rowstruct " + (rs ? ue.ObjectName(rs) : std::string{"?"}));
        if (!rs || !data || num <= 0 || num > 20000 || stride < 12 || stride > 4096 || nbits < num)
            return;
        std::vector<u32> big;
        const u32* bits = inl;
        if (sec) {
            big.resize(static_cast<std::size_t>((nbits + 31) / 32));
            if (!ue.Read(sec, big.data(), big.size() * 4))
                return;
            bits = big.data();
        }
        std::string keys;
        int shown = 0;
        for (s32 i = 0; i < nbits && i < 20000; ++i) {
            if (!((bits[i >> 5] >> (i & 31)) & 1))
                continue;
            const u64 e = data + static_cast<u64>(i) * stride;
            u64 key{};
            ue.Get(e, key);
            const std::string kn = RawName(key);
            keys += kn + " ";
            if (shown < max_rows) {
                ++shown;
                Line l{*this, "gds row " + kn + ":"};
                ValuesOf(l, "", e + val_off, rs, 0);
                l.Flush();
            }
        }
        LogR("gds keys: " + keys.substr(0, 1500));
    }
    // Runtime-built / map-ish textures: render targets in full, Texture2D by name with the size read from the platform data.
    void DumpTextures(const std::vector<u64>& texs) {
        std::map<std::string, int> counts;
        int shown = 0;
        for (u64 o : texs) {
            const u64 cls = ue.Class(o);
            const std::string cn = Info(cls).name, on = ue.ObjectName(o), low = Lower(on);
            ++counts[cn];
            const bool rt = cn != "Texture2D";
            const bool hit = low.find("map") != std::string::npos || low.find("mini") != std::string::npos || low.find("craft") != std::string::npos ||
                             low.find("island") != std::string::npos || low.find("uimap") != std::string::npos;
            if ((!rt && !hit) || shown++ > 400)
                continue;
            const std::string head = "tex " + cn + " " + on + " 0x" + Hex(o) + OuterChain(o, 3);
            if (rt) {
                obj_vals = true;
                Line line{*this, head + ":"};
                ValuesOf(line, "", o, cls, 0);
                line.Flush();
                obj_vals = false;
                Raw("rt " + on, o, 0x120);
                continue;
            }
            // FTexturePlatformData* somewhere in the object: SizeX,SizeY in range, PixelFormat small
            std::string info = " nopd";
            std::vector<u8> buf(0x400);
            if (ue.Read(o, buf.data(), buf.size()))
                for (std::size_t i = 0x30; i + 8 <= buf.size(); i += 8) {
                    u64 p;
                    std::memcpy(&p, &buf[i], 8);
                    s32 pd[8]{};
                    if (p < 0x10000 || !ue.Read(p, pd, sizeof pd) || pd[0] < 16 || pd[0] > 8192 || pd[1] < 16 || pd[1] > 8192 || pd[3] < 0 || pd[3] > 120)
                        continue;
                    u64 mips{};
                    s32 nm{};
                    ue.Get(p + 24, mips), ue.Get(p + 32, nm);
                    info = " pd@" + Hex(i) + "=0x" + Hex(p) + " " + std::to_string(pd[0]) + "x" + std::to_string(pd[1]) + " fmt " + std::to_string(pd[3]) +
                           " mips " + std::to_string(nm) + " mip0 0x" + Hex(mips);
                    break;
                }
            LogR(head + info);
        }
        std::string c;
        for (const auto& [k, n] : counts)
            c += k + "=" + std::to_string(n) + " ";
        LogR("tex counts " + c + " of " + std::to_string(texs.size()));
    }
    // the textures a (dynamic) material instance binds: dump each one fully (render targets: size, format, raw header)
    void DumpMidTextures(u64 mid, u64 cls) {
        const PropInfo& pa = Prop(cls, "TextureParameterValues");
        if (pa.off < 0)
            return;
        const auto [st, es] = ue.ArrayStruct(cls, "TextureParameterValues");
        u64 data{};
        s32 num{};
        ue.Get(mid + static_cast<u64>(pa.off), data), ue.Get(mid + static_cast<u64>(pa.off) + 8, num);
        if (!st || !es || !data || num <= 0 || num > 16)
            return;
        const PropInfo& pv = Prop(st, "ParameterValue");
        for (s32 i = 0; pv.off >= 0 && i < num; ++i) {
            u64 t{};
            if (!ue.Get(data + u64{es} * i + static_cast<u64>(pv.off), t) || !t || !PlausibleObject(t))
                continue;
            const u64 tc = ue.Class(t);
            LogR("midtex " + ue.ObjectName(mid) + "[" + std::to_string(i) + "] -> " + ue.ObjectName(t) + " 0x" + Hex(t) + " " + Info(tc).name);
            obj_vals = true;
            Line line{*this, "midtexv " + ue.ObjectName(t) + ":"};
            ValuesOf(line, "", t, tc, 0);
            line.Flush();
            obj_vals = false;
            Raw("midtex " + ue.ObjectName(t), t, 0x120);
        }
    }
    u64 BrushObj(u64 img) {
        const PropInfo& pb = Prop(ue.Class(img), "Brush");
        if (pb.off < 0)
            return 0;
        const u64 bs = ue.FieldStruct(pb.field);
        const PropInfo& pr = Prop(bs, "ResourceObject");
        u64 v{};
        if (pr.off >= 0 && ue.Get(img + static_cast<u64>(pb.off) + static_cast<u64>(pr.off), v) && v && PlausibleObject(v))
            return v;
        return 0;
    }
    std::string MidTex(u64 mid) {
                if (!mid)
                    return "-";
                const u64 cls = ue.Class(mid);
                const PropInfo& pa = Prop(cls, "TextureParameterValues");
                if (pa.off < 0)
                    return ue.ObjectName(mid);
                const auto [st, es] = ue.ArrayStruct(cls, "TextureParameterValues");
                u64 data{};
                s32 num{};
                ue.Get(mid + static_cast<u64>(pa.off), data), ue.Get(mid + static_cast<u64>(pa.off) + 8, num);
                if (!st || !es || !data || num <= 0 || num > 16)
                    return "notex";
                const PropInfo& pv = Prop(st, "ParameterValue");
                std::string r;
                for (s32 i = 0; pv.off >= 0 && i < num; ++i) {
                    u64 t{};
                    if (ue.Get(data + u64{es} * i + static_cast<u64>(pv.off), t) && t && PlausibleObject(t))
                        r += ue.ObjectName(t) + ",";
                }
                return r;
            }
    struct HugeWin {
        std::string area_id; // "200000"
        int lt{};            // tile number of the left-top tile
    };
    // The 2x2 tiles ("minimap_Map_<id>_parts<NNN>") the HUD minimap material binds right now, as a window (left-top tile number):
    // the four numbers must be n, n+1, n+12, n+13 on the 12x12 grid.
    bool ReadHugeWindow(HugeWin& out) {
        const u64 mid = mm_top ? Ptr(mm_top, "minimapMatDynamic") : 0;
        if (!mid)
            return false;
        const std::string tiles = MidTex(mid);
        std::string id;
        int nums[4], n = 0;
        std::size_t pos = 0;
        while ((pos = tiles.find("minimap_Map_", pos)) != std::string::npos && n < 4) {
            pos += 12;
            const auto us = tiles.find("_parts", pos);
            const auto comma = tiles.find(',', pos);
            if (us == std::string::npos || us > comma)
                return false;
            const std::string tid = tiles.substr(pos, us - pos);
            const std::string num = tiles.substr(us + 6, comma - us - 6);
            if (tid.empty() || num.empty() || num.size() > 3 || tid.find_first_not_of("0123456789") != std::string::npos ||
                num.find_first_not_of("0123456789") != std::string::npos || (!id.empty() && id != tid))
                return false;
            id = tid;
            nums[n++] = std::stoi(num);
        }
        if (n != 4)
            return false;
        const int lt = *std::min_element(nums, nums + 4);
        int want[4] = {lt, lt + 1, lt + 12, lt + 13};
        std::sort(nums, nums + 4);
        std::sort(want, want + 4);
        if (!std::equal(nums, nums + 4, want) || lt % 12 == 11 || lt > 143)
            return false;
        out.area_id = id;
        out.lt = lt;
        return true;
    }
    u64 widget_cls_of(u64 cls) {
        for (u64 c = cls; c; c = ue.Super(c))
            if (ue.ObjectName(c) == "Widget")
                return c;
        return cls;
    }
    void QueueIconResearch() {
        auto objs = std::make_shared<std::vector<u64>>(icon_objs);
        auto imgs = std::make_shared<std::vector<u64>>(img_objs);
        Log("ICONRESEARCH BEGIN icons " + std::to_string(objs->size()));
        jobs.push_back([this, imgs] { // research: every picture widget under the HUD minimap that is shown right now
            int n = 0;
            for (u64 o : *imgs) {
                if (Prop(ue.Class(o), "Brush").off < 0)
                    continue;
                const std::string chain = OuterChain(o, 6);
                if (chain.find("RPG_MiniMap") == std::string::npos || n >= 900)
                    continue;
                const PropInfo& pv = Prop(widget_cls_of(ue.Class(o)), "Visibility");
                u8 vis{};
                if (pv.off >= 0)
                    ue.Get(o + static_cast<u64>(pv.off), vis);
                if (vis == 1 || vis == 2)
                    continue;
                ++n;
                const u64 br = BrushObj(o);
                LogR("mmimg " + ue.ObjectName(o) + chain + " vis=" + std::to_string(vis) + " tex=" + (br ? MidTex(br) : std::string("-")));
            }
        });
        jobs.push_back([this, objs] {
            std::map<std::string, int> cnt;
            std::map<std::string, u64> first;
            for (u64 o : *objs) {
                const std::string n = Info(ue.Class(o)).name;
                ++cnt[n];
                first.emplace(n, o);
            }
            for (const auto& [n, c] : cnt)
                LogR("iconcls " + n + " x" + std::to_string(c));
            auto objprop = [&](u64 o, const char* n) {
                const PropInfo& p = Prop(ue.Class(o), n);
                u64 v{};
                if (p.off >= 0 && ue.Get(o + static_cast<u64>(p.off), v) && v && PlausibleObject(v))
                    return v;
                return u64{};
            };
            auto widget_cls = [&](u64 cls) {
                for (u64 c = cls; c; c = ue.Super(c))
                    if (ue.ObjectName(c) == "Widget")
                        return c;
                return cls;
            };
            auto mid_tex = [&](u64 mid) { return MidTex(mid); };
            for (const auto& [n, o] : first) {
                if (n.rfind("rpg02_", 0) != 0)
                    continue;
                widget_stop = true;
                DumpProps("icon " + n, ue.Class(o), true);
                widget_stop = false;
            }
            int shown = 0;
            for (u64 o : *objs) {
                const std::string n = Info(ue.Class(o)).name;
                if (n.rfind("rpg02_", 0) != 0 || shown++ >= 80)
                    continue;
                obj_vals = true;
                Line l0{*this, "ri 0x" + Hex(o) + " " + n + OuterChain(o, 2) + ":"};
                ValuesOf(l0, "", o, widget_cls(ue.Class(o)), 0);
                widget_stop = true;
                ValuesOf(l0, "", o, ue.Class(o), 0);
                widget_stop = false;
                l0.Flush();
                if (const u64 slot = objprop(o, "Slot")) {
                    Line l2{*this, "ri.slot " + ChainText(ue.Class(slot)) + ":"};
                    ValuesOf(l2, "", slot, ue.Class(slot), 0);
                    l2.Flush();
                }
                if (const u64 img = objprop(o, "Icon_Basic")) {
                    Line l3{*this, "ri.img " + ChainText(ue.Class(img)) + ":"};
                    ValuesOf(l3, "", img, ue.Class(img), 0);
                    l3.Flush();
                    LogR("ri.tex " + mid_tex(BrushObj(img)));
                }
                obj_vals = false;
            }
            LogR("ri shown " + std::to_string(shown));
        });
        jobs.push_back([this] { Log("ICONRESEARCH END (" + std::to_string(research_lines) + " lines)"); });
    }
    void QueueMapResearch() {
        Log("MAPRESEARCH BEGIN map_objs " + std::to_string(map_objs.size()) + " img_objs " + std::to_string(img_objs.size()));
        auto objs = std::make_shared<std::vector<u64>>(map_objs);
        auto imgs = std::make_shared<std::vector<u64>>(img_objs);
        std::map<u64, int> by_cls;
        for (u64 o : *objs)
            ++by_cls[ue.Class(o)];
        for (const auto& [cls, n] : by_cls) {
            const std::string name = Info(cls).name;
            const bool big = name == "GDSMapMinimap" || name == "GDSMapData" || name == "GDSHugeMapData" || name == "GDSCraftMiniMapSetting";
            const u64 first = tally.count(cls) ? tally[cls].first : 0;
            jobs.push_back([this, objs, cls, first, big] { DumpMapClass(*objs, cls, first, big ? 1 : 4, big ? 400 : 6); });
        }
        jobs.push_back([this, imgs] {
            int shown = 0;
            for (u64 o : *imgs) {
                const std::string chain = OuterChain(o, 8);
                const bool uim = ue.ObjectName(o).find("uimap") != std::string::npos || ue.ObjectName(o).find("minimap") != std::string::npos;
                if (!uim && chain.find("MiniMap") == std::string::npos && chain.find("Minimap") == std::string::npos)
                    continue;
                if (!uim && shown++ >= 8)
                    continue;
                const u64 cls = ue.Class(o);
                obj_vals = true;
                Line line{*this, "mmw " + Info(cls).name + " " + ue.ObjectName(o) + " 0x" + Hex(o) + chain + ":"};
                ValuesOf(line, "", o, cls, 0);
                line.Flush();
                obj_vals = false;
                if (uim)
                    DumpMidTextures(o, cls);
            }
            LogR("mmw shown " + std::to_string(shown) + " of img_objs " + std::to_string(imgs->size()));
        });
        auto texs = std::make_shared<std::vector<u64>>(tex_objs);
        jobs.push_back([this, texs] { DumpTextures(*texs); });
        jobs.push_back([this] { Log("MAPRESEARCH END (" + std::to_string(research_lines) + " lines)"); });
    }
    bool r2_queued{}, sweep_pawn{}, r2_resweep{};

    // ---- status sampling (throttled) --------------------------------------------------------------------------------
    struct Member {
        bool present{};
        std::string name, life, life_id, chr; // chr: the character's param id ("para_chr002500"), the key of its portrait
        Vals v;
        bool pos{};
        double x{}, y{};
    };
    Vals pv_cache;
    std::string pname_cache;
    Member members_cache[3];
    int count_cache{};
    bool m_text_name[3]{};
    u32 party_hdl[3]{};
    int party_arr[3]{-1, -1, -1}, party_idx[3]{-1, -1, -1};
    std::string actor_names[3];

    // HUD text (the game's own localized strings): the main widget's life name, the party widgets' names
    std::string hud_life;
    std::vector<std::string> hud_names;
    Clock::time_point hud_at{}, hud_resweep_at{};
    std::map<std::pair<u64, std::string>, u64> hud_tb; // (HUD widget, text block name) -> text block, found through the widget tree's outers
    u64 HudTb(u64 widget, const char* member) {
        if (hud_tb_for != hud_gen) {
            hud_tb_for = hud_gen;
            hud_tb.clear();
            for (u64 t : textblocks) {
                const u64 tree = ue.Outer(t), w = tree ? ue.Outer(tree) : 0;
                if (w && (std::find(hud_main.begin(), hud_main.end(), w) != hud_main.end() || std::find(hud_sub.begin(), hud_sub.end(), w) != hud_sub.end()))
                    hud_tb[{w, ue.ObjectName(t)}] = t;
            }
        }
        const auto it = hud_tb.find({widget, member});
        return it == hud_tb.end() ? 0 : it->second;
    }
    int hud_gen{}, hud_tb_for{-1};
    std::string WidgetText(u64 widget, const char* member) {
        const u64 tb = HudTb(widget, member);
        if (!tb)
            return {};
        const PropInfo& pi = Prop(ue.Class(tb), "Text");
        return pi.off < 0 ? std::string{} : ReadFText(tb + static_cast<u64>(pi.off));
    }
    void RefreshHud() {
        if (Clock::now() - hud_at < std::chrono::milliseconds(1000))
            return;
        hud_at = Clock::now();
        if (sweeping) // the lists are being rebuilt: keep the last names (an area change clears them)
            return;
        hud_life.clear();
        hud_names.clear();
        bool stale = hud_main.empty();
        for (u64 w : hud_main)
            stale |= ue.Class(w) == 0;
        if (!hud_main.empty() && !stale) {
            hud_life = WidgetText(hud_main[0], "Text_Life_Name");
            for (u64 w : hud_sub)
                hud_names.push_back(ue.Class(w) ? WidgetText(w, "Text_Name") : std::string{});
        } else if (pawn && !sweeping && Clock::now() >= hud_resweep_at) {
            hud_resweep_at = Clock::now() + std::chrono::seconds(15);
            StartSweep();
        }
        if (hud_life != hud_log_life) {
            hud_log_life = hud_life;
            Log("hud life name '" + hud_life + "' sub names " + std::to_string(hud_names.size()));
            for (const std::string& n : hud_names)
                Log("hud sub name '" + n + "'");
        }
    }
    std::string hud_log_life;
    // ---- Slate bridge probe (rsx3 lines) ------------------------------------------------------------------------------------------
    // UMG does not push UObject property writes to Slate, so the top-screen cards are hidden on the Slate side: UWidget::MyWidget (a
    // TWeakPtr<SWidget>, not reflected: object pointer + reference controller) and the SWidget's Visibility attribute byte (EVisibility raw:
    // Visible 7, Collapsed 0, Hidden 8, HitTestInvisible 1, SelfHitTestInvisible 5). Both offsets are found at runtime from ~200 live widgets:
    //   rsx3 H   histogram of the (pointer, controller) pair offsets (pointer's vtable inside the main image, controller counts 1..1000)
    //   rsx3 V   SWidget byte offsets ranked by how many sampled widgets match the UMG Visibility -> raw value mapping
    //   rsx3 O   SWidget float offsets matching the UWidget RenderOpacity
    //   rsx3 B   the TAttribute's bIsSet byte and the delegate bytes after it, over the sample
    //   rsx3 D   hex dump around the visibility byte of the CharaMain widget
    //   rsx3 RESULT   what was accepted (nothing is ever written unless both offsets are accepted)
    s64 slate_mw_off{-1}, slate_op_off{-1};
    int slate_tries{}, slate_zero_n{}, slate_zero_m{};
    bool probe_busy{};
    Clock::time_point probe_next{};
    bool InMain(u64 p) const { return h && p >= h->main_base && p < h->main_base + h->main_size; }
    bool SlateValid(u64 sw) {
        u64 vt{};
        return sw > 0x10000 && (sw & 7) == 0 && ue.Get(sw, vt) && InMain(vt);
    }
    struct Probe {
        struct W {
            u64 obj, cls;
            u32 limit;
            u8 vis;
            float op;
            bool uw;
        };
        std::vector<W> ws;
        std::vector<std::vector<std::pair<u32, u64>>> cands; // (offset, SWidget pointer) of every pointer + controller pair
        std::map<u32, int> hist;
        std::size_t i{};
        int phase{}, with_hit{};
        s64 mw{-1};
        std::vector<u8> bufs;
        std::vector<std::size_t> sample; // indexes into ws of the widgets whose SWidget was read
        u64 hud0{};
        bool log{};
    };
    static constexpr std::size_t kProbeBytes = 0x300;
    // The sample is the widgets the game really constructed: the HUD roots, the minimap and its icon widgets, and everything in their widget
    // trees (WidgetTree -> RootWidget -> Slots[].Content, nested user widgets included), so most have a live Slate widget.
    void StartSlateProbe() {
        if (probe_busy || !ue.Attached() || !h || (slate_mw_off >= 0 && slate_op_off >= 0))
            return;
        auto p = std::make_shared<Probe>();
        std::set<u64> seen;
        constexpr std::size_t kMax = 420;
        auto add = [&](u64 o) {
            if (p->ws.size() >= kMax || !o || !seen.insert(o).second || !PlausibleObject(o) || ue.ObjectName(o).rfind("Default__", 0) == 0)
                return false;
            const u64 cls = ue.Class(o);
            u64 c = cls;
            u32 limit = 0;
            for (int d = 0; c && d < 32; ++d, c = ue.Super(c))
                if (ue.ObjectName(c) == "Widget") {
                    limit = ue.StructSize(c);
                    break;
                }
            if (limit < 0x60 || limit > 0x200)
                limit = 0x140;
            Probe::W w{o, cls, limit, 255, 1.0f, Info(cls).userwidget};
            const PropInfo& pv = Prop(cls, "Visibility");
            const PropInfo& po = Prop(cls, "RenderOpacity");
            u8 v{};
            if (pv.off < 0 || !ue.Get(o + static_cast<u64>(pv.off), v) || v > 4)
                return false;
            w.vis = v;
            float f{};
            if (po.off >= 0 && ue.Get(o + static_cast<u64>(po.off), f) && std::isfinite(f))
                w.op = f;
            p->ws.push_back(w);
            return true;
        };
        std::vector<u64> q, visited, kids;
        auto walk = [&](u64 root, std::size_t cap) {
            q.assign(1, root);
            std::size_t got = 0;
            for (std::size_t qi = 0; qi < q.size() && got < cap && p->ws.size() < kMax; ++qi) {
                const u64 n = q[qi];
                if (std::find(visited.begin(), visited.end(), n) != visited.end())
                    continue;
                visited.push_back(n);
                if (!PlausibleObject(n))
                    continue;
                got += add(n);
                if (Info(ue.Class(n)).userwidget) {
                    const u64 tree = Ptr(n, "WidgetTree"), rt = tree ? Ptr(tree, "RootWidget") : 0;
                    if (rt)
                        q.push_back(rt);
                }
                kids.clear();
                PtrList(n, "Slots", 64, kids);
                for (u64 slot : kids)
                    if (const u64 c = Ptr(slot, "Content"))
                        q.push_back(c);
            }
        };
        p->hud0 = hud_main.empty() ? 0 : hud_main[0];
        for (u64 o : hud_main)
            walk(o, 90);
        for (u64 o : hud_sub)
            walk(o, 40);
        if (mm_top)
            walk(mm_top, 120);
        // the minimap's icon widgets (many Visibility=1 collapsed ones), then any other live icon widget
        for (std::size_t i = 0; i < icon_live.size() && i < 160; ++i)
            walk(icon_live[i].obj, 3);
        for (u64 o : rsx_widgets)
            walk(o, 12);
        LogR("rsx3 W constructed-widget sample " + std::to_string(p->ws.size()) + " (hud_main " + std::to_string(hud_main.size()) + " hud_sub " + std::to_string(hud_sub.size()) +
             " mm_top " + (mm_top ? "yes" : "no") + " icons " + std::to_string(icon_live.size()) + ")");
        if (p->ws.size() < 10)
            return;
        p->cands.resize(p->ws.size());
        p->log = true;
        probe_busy = true;
        ++slate_tries;
        LogR("rsx3 BEGIN try " + std::to_string(slate_tries) + " widgets " + std::to_string(p->ws.size()));
        jobs.push_back([this, p] { ProbeStep(p); });
    }
    void ProbeStep(const std::shared_ptr<Probe>& pp) {
        Probe& p = *pp;
        const auto start = Clock::now();
        while (p.phase < 2 && Us(start) < 1500) {
            if (p.i >= p.ws.size()) {
                if (p.phase == 0) { // pick the MyWidget offset
                    std::vector<std::pair<int, u32>> top;
                    for (const auto& [off, c] : p.hist)
                        top.push_back({c, off});
                    std::sort(top.begin(), top.end(), [](const auto& a, const auto& b) { return a.first != b.first ? a.first > b.first : a.second < b.second; });
                    std::string s = "rsx3 H widgets " + std::to_string(p.ws.size()) + " with_pair " + std::to_string(p.with_hit) + ":";
                    for (std::size_t k = 0; k < top.size() && k < 10; ++k)
                        s += " 0x" + Hex(top[k].second) + "=" + std::to_string(top[k].first);
                    LogR(s);
                    for (const auto& [cnt, off] : top)
                        if (cnt >= 20 && cnt * 10 >= p.with_hit * 9 && (p.mw < 0 || static_cast<s64>(off) < p.mw))
                            p.mw = off; // MyWidget comes before MyGCWidget: the lowest offset of those present in >= 90% of the widgets with a pair
                    for (std::size_t k = 0; k < top.size() && k < 3; ++k) { // what the other offsets are: user widgets only? the same pointer as the accepted one?
                        int uw = 0, same = 0, n = 0;
                        for (std::size_t wi = 0; wi < p.ws.size(); ++wi) {
                            u64 pt{}, pm{};
                            for (const auto& pr : p.cands[wi]) {
                                if (pr.first == top[k].second)
                                    pt = pr.second;
                                if (static_cast<s64>(pr.first) == p.mw)
                                    pm = pr.second;
                            }
                            if (!pt)
                                continue;
                            ++n;
                            uw += p.ws[wi].uw;
                            same += pt == pm;
                        }
                        LogR("rsx3 H2 0x" + Hex(top[k].second) + ": widgets " + std::to_string(n) + " userwidget_class " + std::to_string(uw) + " same_ptr_as_accepted " + std::to_string(same));
                    }
                    if (p.mw < 0) {
                        LogR("rsx3 RESULT no MyWidget offset accepted");
                        p.phase = 3;
                        break;
                    }
                    p.phase = 1;
                    p.i = 0;
                    continue;
                }
                p.phase = 2;
                break;
            }
            const std::size_t wi = p.i++;
            const Probe::W& w = p.ws[wi];
            if (!PlausibleObject(w.obj) || ue.Class(w.obj) != w.cls)
                continue;
            if (p.phase == 0) {
                const std::size_t n = (w.limit - 0x28) / 8;
                std::vector<u64> q(n);
                if (!ue.Read(w.obj + 0x28, q.data(), n * 8))
                    continue;
                for (std::size_t k = 0; k + 1 < n; ++k) {
                    const u64 ptr = q[k], rc = q[k + 1];
                    if (ptr < 0x10000 || (ptr & 7) || (ptr >> 48) || rc < 0x10000 || (rc & 7) || (rc >> 48) || ptr == rc)
                        continue;
                    u64 vt{};
                    s32 cnt[2]{};
                    if (!ue.Get(ptr, vt) || !InMain(vt) || !ue.Read(rc + 8, cnt, 8) || cnt[0] < 1 || cnt[0] > 1000 || cnt[1] < 1 || cnt[1] > 1000)
                        continue;
                    p.cands[wi].push_back({static_cast<u32>(0x28 + k * 8), ptr});
                }
                if (!p.cands[wi].empty())
                    ++p.with_hit;
                for (const auto& pr : p.cands[wi])
                    ++p.hist[pr.first];
            } else { // read the SWidget behind the accepted offset
                if (std::find_if(p.cands[wi].begin(), p.cands[wi].end(), [&](const auto& pr) { return pr.first == static_cast<u32>(p.mw); }) == p.cands[wi].end())
                    continue;
                u64 sw{};
                if (!ue.Get(w.obj + static_cast<u64>(p.mw), sw))
                    continue;
                std::vector<u8> buf(kProbeBytes);
                if (!ue.Read(sw, buf.data(), buf.size()))
                    continue;
                p.bufs.insert(p.bufs.end(), buf.begin(), buf.end());
                p.sample.push_back(wi);
            }
        }
        if (p.phase == 2)
            ProbeFinish(p);
        if (p.phase >= 2) {
            probe_busy = false;
            probe_next = Clock::now() + std::chrono::seconds(30);
        } else {
            jobs.push_front([this, pp] { ProbeStep(pp); });
        }
    }
    void ProbeFinish(Probe& p) {
        static const u8 expect[5] = {7, 0, 8, 1, 5};
        const std::size_t n = p.sample.size();
        int per[5]{};
        for (std::size_t s : p.sample)
            ++per[p.ws[s].vis];
        int dist = 0;
        for (int c : per)
            dist += c >= 3;
        LogR("rsx3 S distinct " + std::to_string(dist) + " sampled " + std::to_string(n) + " by Visibility 0..4: " + std::to_string(per[0]) + "," + std::to_string(per[1]) + "," + std::to_string(per[2]) + "," +
             std::to_string(per[3]) + "," + std::to_string(per[4]));
        std::vector<std::pair<int, std::size_t>> vk;
        for (std::size_t k = 8; k < kProbeBytes; ++k) {
            int hits = 0;
            for (std::size_t i = 0; i < n; ++i)
                hits += p.bufs[i * kProbeBytes + k] == expect[p.ws[p.sample[i]].vis];
            vk.push_back({hits, k});
        }
        std::sort(vk.begin(), vk.end(), [](const auto& a, const auto& b) { return a.first != b.first ? a.first > b.first : a.second < b.second; });
        for (std::size_t i = 0; i < vk.size() && i < 6; ++i)
            LogR("rsx3 V off=0x" + Hex(vk[i].second) + " hit=" + std::to_string(vk[i].first) + " miss=" + std::to_string(static_cast<int>(n) - vk[i].first));
        // RenderOpacity: the SWidget's float equals the UWidget's RenderOpacity (the Visibility attribute is delegate-bound, so only this is written)
        int op_hn = 0, op_h1 = 0, op_nn = 0, op_n1 = 0;
        std::size_t op_k = 0;
        {
            int nn = 0, n1 = 0;
            std::vector<std::tuple<int, int, std::size_t>> ok;
            for (std::size_t i = 0; i < n; ++i)
                (std::fabs(p.ws[p.sample[i]].op - 1.0f) > 1e-3f ? nn : n1)++;
            for (std::size_t k = 8; k + 4 <= kProbeBytes; k += 4) {
                int hn = 0, h1 = 0;
                for (std::size_t i = 0; i < n; ++i) {
                    float f;
                    std::memcpy(&f, &p.bufs[i * kProbeBytes + k], 4);
                    const float op = p.ws[p.sample[i]].op;
                    if (std::isfinite(f) && std::fabs(f - op) < 1e-4f)
                        (std::fabs(op - 1.0f) > 1e-3f ? hn : h1)++;
                }
                ok.emplace_back(hn, h1, k);
            }
            std::sort(ok.begin(), ok.end(), [](const auto& a, const auto& b) { return a > b; });
            if (!ok.empty())
                op_hn = std::get<0>(ok[0]), op_h1 = std::get<1>(ok[0]), op_k = std::get<2>(ok[0]), op_nn = nn, op_n1 = n1;
            for (std::size_t i = 0; i < ok.size() && i < 3; ++i)
                LogR("rsx3 O off=0x" + Hex(std::get<2>(ok[i])) + " hit_not1=" + std::to_string(std::get<0>(ok[i])) + "/" + std::to_string(nn) + " hit_1=" +
                     std::to_string(std::get<1>(ok[i])) + "/" + std::to_string(n1));
        }
        const bool accept = op_k >= 8 && op_nn >= 5 && op_hn == op_nn && (op_hn + op_h1) * 100 >= static_cast<int>(n) * 95;
        const std::size_t kv = vk.empty() ? 0 : vk[0].second;
        if (!vk.empty()) { // TAttribute: value byte, bIsSet (kv+1), then the delegate (unbound = all zero)
            int set = 0, zero = 0;
            for (std::size_t i = 0; i < n; ++i) {
                const u8* b = &p.bufs[i * kProbeBytes];
                set += kv + 1 < kProbeBytes && b[kv + 1] != 0;
                bool z = kv + 0x38 <= kProbeBytes;
                for (std::size_t k = kv + 8; z && k < kv + 0x38; ++k)
                    z = b[k] == 0;
                zero += z;
            }
            slate_zero_n = zero;
            slate_zero_m = static_cast<int>(n);
            LogR("rsx3 B at 0x" + Hex(kv) + ": bIsSet(+1) nonzero " + std::to_string(set) + "/" + std::to_string(n) + ", delegate bytes +8..+0x37 all zero " + std::to_string(zero) + "/" +
                 std::to_string(n));
            for (std::size_t i = 0; i < n; ++i)
                if (p.ws[p.sample[i]].obj == p.hud0) {
                    const std::size_t from = kv > 0x80 ? kv - 0x80 : 0;
                    for (std::size_t o = from; o < from + 0x100 && o < kProbeBytes; o += 32) {
                        std::string line = "rsx3 D 0x" + Hex(o) + ":";
                        char t[8];
                        for (std::size_t k = o; k < o + 32 && k < kProbeBytes; ++k) {
                            std::snprintf(t, sizeof t, " %02X", p.bufs[i * kProbeBytes + k]);
                            line += t;
                        }
                        LogR(line);
                    }
                }
        }
        if (accept) {
            slate_mw_off = p.mw;
            slate_op_off = static_cast<s64>(op_k);
            LogR("rsx3 RESULT mywidget_off=0x" + Hex(static_cast<u64>(p.mw)) + " slate_opacity_off=0x" + Hex(op_k) + " hit_not1 " + std::to_string(op_hn) + "/" + std::to_string(op_nn) + " hit_1 " + std::to_string(op_h1) + "/" + std::to_string(op_n1));
            Log("hide: Slate offsets found, MyWidget@0x" + Hex(static_cast<u64>(p.mw)) + " opacity@0x" + Hex(op_k));
        } else {
            Log("hide: Slate opacity offset not found (try " + std::to_string(slate_tries) + ")");
            LogR("rsx3 RESULT opacity offset not accepted (best 0x" + Hex(op_k) + " not1 " + std::to_string(op_hn) + "/" + std::to_string(op_nn) + " 1 " + std::to_string(op_h1) + "/" + std::to_string(op_n1) + ")");
        }
    }

    // ---- hiding the game's own top-screen cards (fli.hide_pc / fli.hide_party) -------------------------------------------------------
    // The player card (MenuGroup3D_RPG_CharaMain_C) and the party cards (MenuGroup_RPG_CharaSub_C) are drawn by the game on the top screen.
    // UMG ignores UObject writes, so when the option is on, the Slate widget behind each card widget (UWidget::MyWidget at +0xF8) gets its
    // RenderOpacity float (+0x1CC) written to 0 through the host's bounded write_memory. Both offsets are fixed for game 2.2.0, the only build
    // the module runs on (the probe above is research only). Nothing is written unless the Slate widget is live and its vtable is inside the
    // main image. The original opacity is remembered per widget and put back when the option is turned off, when the widget leaves the
    // sweep's lists, and from the destructor.
    int UVis(u64 w) {
        const PropInfo& pv = Prop(ue.Class(w), "Visibility");
        u8 v{};
        return pv.off >= 0 && ue.Get(w + static_cast<u64>(pv.off), v) ? v : -1;
    }
    // Every widget of a card's tree that has a live Slate widget gets RenderOpacity 0 (the first constructed one on each branch: opacity is inherited by
    // the children). The card's root user widget may have no Slate widget of its own (then its WidgetTree children are used).
    struct HideTarget {
        u64 uobj{}, cls{}, sw{};
        s64 off{};
        float orig{1.0f};
        bool owned{};
    };
    struct HideRec {
        u64 cls{};
        int group{}; // 0 player card, 1 party cards
        std::vector<HideTarget> tg;
        bool owned{}; // any target holds our zero
        Clock::time_point scan_at{};
        std::string why, logged_why;
        bool info_owned{};
    };
    std::map<u64, HideRec> hide_recs;
    std::vector<u64> hide_list[2];
    std::string hide_list_sig[2];
    int hide_list_gen{-1}, hide_list_logs{};
    Clock::time_point hide_list_at{};
    std::string hide_sig;
    decltype(EdenDsmodHostApi::write_memory) wm_fn{};
    void* wm_user{};
    s64 hide_read[2]{-3, -3};
    int hidden_now[2]{}, hide_writes{}, hide_fails{}, hide_unresolved{}, hide_mode_seen{}, hide_logs{}, hide_bound{};

    bool HideWrite(u64 at, const void* v, std::size_t n) {
        if (!wm_fn || build != 2) // writes only with game 2.2.0's fixed Slate offsets
            return false;
        const bool ok = wm_fn(wm_user, at, v, n) != 0;
        ++(ok ? hide_writes : hide_fails);
        return ok;
    }
    bool HideAlive(u64 obj, const HideRec& r) { return obj > 0x10000 && (obj & 7) == 0 && ue.Class(obj) == r.cls && Live(obj); }
    // the SWidget behind the TWeakPtr at uobj+off; 0 and `why` when it is not a live one
    u64 WeakSw(u64 uobj, s64 off, std::string* why) {
        u64 pr[2]{};
        s32 cnt[2]{};
        if (!ue.Read(uobj + static_cast<u64>(off), pr, sizeof pr)) {
            if (why)
                *why = "unreadable";
            return 0;
        }
        if (!pr[0]) {
            if (why)
                *why = "null";
            return 0;
        }
        if (!SlateValid(pr[0])) {
            if (why)
                *why = "vtable outside module";
            return 0;
        }
        if (pr[1] < 0x10000 || !ue.Read(pr[1] + 8, cnt, sizeof cnt) || cnt[0] < 1 || cnt[0] > 1000) {
            if (why)
                *why = "no live reference";
            return 0;
        }
        return pr[0];
    }
    void HideScan(u64 root, HideRec& r) {
        std::vector<HideTarget> found;
        std::vector<u64> q{root}, kids;
        std::string why, invalid;
        int visited = 0, constructed = 0;
        for (std::size_t qi = 0; qi < q.size() && qi < 200; ++qi) {
            const u64 n = q[qi];
            if (!PlausibleObject(n))
                continue;
            const u64 cls = ue.Class(n);
            const ClassInfo& ci = Info(cls);
            if (!ci.widget) // only a UWidget has the MyWidget weak pointer: never read or write through anything else
                continue;
            ++visited;
            if (ci.name.find("Invalidat") != std::string::npos || ci.name.find("Retainer") != std::string::npos)
                invalid += " " + ci.name + ":" + ue.ObjectName(n);
            bool covered = false;
            for (s64 off : {slate_mw_off, s64{0x108}}) {
                if (off == 0x108 && !ci.userwidget)
                    continue;
                std::string w;
                const u64 sw = WeakSw(n, off, &w);
                if (!sw) {
                    if (qi == 0)
                        why += (why.empty() ? "" : ", ") + std::string("root@") + Hex(static_cast<u64>(off)) + " " + w;
                    continue;
                }
                covered = true;
                bool dup = false;
                for (const HideTarget& t : found)
                    dup |= t.sw == sw;
                if (!dup)
                    found.push_back({n, cls, sw, off, 1.0f, false});
            }
            if (covered) {
                ++constructed;
                continue; // its children inherit the opacity
            }
            if (ci.userwidget) {
                const u64 tree = Ptr(n, "WidgetTree"), rt = tree ? Ptr(tree, "RootWidget") : 0;
                if (rt && std::find(q.begin(), q.end(), rt) == q.end())
                    q.push_back(rt);
            }
            kids.clear();
            PtrList(n, "Slots", 64, kids);
            for (u64 slot : kids)
                if (const u64 c = Ptr(slot, "Content"))
                    if (std::find(q.begin(), q.end(), c) == q.end())
                        q.push_back(c);
        }
        if (found.empty()) { // no live Slate widget in the card's own tree: the nearest live user-widget ancestor that is specific to a card (CharaMain / CharaSub)
            u64 o = ue.Outer(root);
            for (int d = 0; d < 14 && o; ++d, o = ue.Outer(o)) {
                const u64 cls = ue.Class(o);
                if (!cls)
                    break;
                const ClassInfo& ci = Info(cls);
                if (!ci.userwidget || !ci.widget)
                    continue;
                const bool specific = ci.name.find("CharaMain") != std::string::npos || ci.name.find("CharaSub") != std::string::npos;
                bool took = false;
                for (s64 off : {slate_mw_off, s64{0x108}}) {
                    const u64 sw = WeakSw(o, off, nullptr);
                    if (!sw)
                        continue;
                    if (specific) {
                        found.push_back({o, cls, sw, off, 1.0f, false});
                        took = true;
                    } else {
                        why += (why.empty() ? "" : ", ") + std::string("ancestor ") + ci.name + " live but not card-specific";
                    }
                }
                if (took) {
                    why += (why.empty() ? "" : ", ") + std::string("via ancestor ") + ci.name + ":" + ue.ObjectName(o);
                    break;
                }
            }
        }
        // keep what we already hold; let go of widgets that are no longer targets
        for (HideTarget& o : r.tg) {
            bool kept = false;
            for (HideTarget& t : found)
                if (t.sw == o.sw) {
                    t.orig = o.orig, t.owned = o.owned, kept = true;
                }
            if (!kept && o.owned && ue.Class(o.uobj) == o.cls && Info(o.cls).widget && WeakSw(o.uobj, o.off, nullptr) == o.sw) {
                float cur{};
                if (ue.Get(o.sw + static_cast<u64>(slate_op_off), cur) && cur == 0.0f)
                    HideWrite(o.sw + static_cast<u64>(slate_op_off), &o.orig, sizeof o.orig);
            }
        }
        r.tg = std::move(found);
        r.why = "nodes " + std::to_string(visited) + " targets " + std::to_string(r.tg.size()) + " constructed_branches " + std::to_string(constructed) +
                (why.empty() ? "" : " | " + why) + (invalid.empty() ? "" : " | invalidation:" + invalid);
    }
    // hide: keep the targets' SWidget RenderOpacity at 0 (every sample); !hide: put back what we replaced. True: hidden by us now.
    bool HideApply(u64 obj, HideRec& r, bool hide) {
        if (slate_mw_off < 0 || slate_op_off < 0)
            return false;
        if (hide && (r.tg.empty() || Clock::now() - r.scan_at > std::chrono::milliseconds(1500))) {
            r.scan_at = Clock::now();
            HideScan(obj, r);
        }
        bool any = false;
        for (HideTarget& t : r.tg) {
            // the target must still be what we scanned: the object, and its weak pointer to the same SWidget with live references
            if (ue.Class(t.uobj) != t.cls || !Info(t.cls).widget || WeakSw(t.uobj, t.off, nullptr) != t.sw) {
                t.owned = false;
                t.sw = 0;
                r.scan_at = Clock::time_point{}; // look again next sample
                continue;
            }
            const u64 at = t.sw + static_cast<u64>(slate_op_off);
            float cur{};
            if (!ue.Get(at, cur) || !std::isfinite(cur))
                continue;
            if (hide) {
                if (cur != 0.0f) {
                    const float zero = 0.0f;
                    if (!HideWrite(at, &zero, sizeof zero))
                        continue;
                    if (!t.owned)
                        t.orig = cur;
                    t.owned = true;
                }
                any |= t.owned;
            } else {
                if (t.owned && cur == 0.0f) // only put back what is still ours
                    HideWrite(at, &t.orig, sizeof t.orig);
                t.owned = false;
            }
        }
        if (!hide)
            r.tg.erase(std::remove_if(r.tg.begin(), r.tg.end(), [](const HideTarget& t) { return !t.owned; }), r.tg.end());
        r.owned = any || (!hide && false);
        for (const HideTarget& t : r.tg)
            r.owned |= t.owned;
        return hide && any;
    }
    // research: the UWidget ancestors of a card root (outer chain) with their Slate state, and the instance counts of the card groups
    // a widget that belongs to the widget blueprint class / a package (the archetype), not to a live user widget's tree
    bool HideIsTemplate(u64 obj) {
        u64 o = ue.Outer(obj);
        for (int d = 0; d < 8 && o; ++d, o = ue.Outer(o)) {
            const u64 cls = ue.Class(o);
            if (!cls)
                return true;
            const std::string& n = Info(cls).name;
            if (n == "Level" || n == "World") // owned by something in the level (a 3D widget component, an actor): a live instance
                return false;
            if (n == "WidgetBlueprintGeneratedClass" || n == "Package" || n == "BlueprintGeneratedClass")
                return true;
            if (n == "WidgetTree")
                continue;
            if (Info(cls).userwidget || n == "BP_GameInstance_C" || n.find("GameInstance") != std::string::npos)
                return false;
        }
        return false;
    }
    // a live Slate widget beats the template guess (needs the offsets)
    bool HideLive(u64 o) { return slate_mw_off >= 0 && (WeakSw(o, slate_mw_off, nullptr) || WeakSw(o, 0x108, nullptr)); }
    bool hide_kept_logged[2]{}, hide_diag_logged[2]{};
    std::map<std::string, int> hide_dropped[2]; // why candidates were dropped, last list rebuild
    Clock::time_point hide_area_at{};
    // true = drop the object (not plausible, or a template without a live Slate widget)
    bool HideSkip(u64 o, int g, const char* kind) {
        if (!Live(o)) {
            ++hide_dropped[g][std::string(kind) + " implausible"];
            return true;
        }
        if (!HideIsTemplate(o))
            return false;
        if (HideLive(o)) {
            if (!hide_kept_logged[g]) {
                hide_kept_logged[g] = true;
                Log(std::string("hide: kept ") + (g == 0 ? "pc " : "party ") + kind + " " + Info(ue.Class(o)).name + " " + ue.ObjectName(o) + " only because its Slate widget is live, it looks like a template (outer " + OuterChain(o, 5) + ")");
            }
            return false;
        }
        ++hide_dropped[g][std::string(kind) + " template " + Info(ue.Class(o)).name];
        return true;
    }
    void HideAreaChanged() {
        hide_resweeps = 0;
        hide_area_at = Clock::now();
        hide_kept_logged[0] = hide_kept_logged[1] = hide_diag_logged[0] = hide_diag_logged[1] = false;
        if (slate_mw_off < 0 || slate_op_off < 0)
            slate_tries = 0; // keep probing in the new area
    }
    // Everything the module remembers about the old area's objects is dropped and found again by the sweep this starts (hide_recs stay so
    // their Slate zeros are put back by the normal restore path).
    void AreaChangedReset() {
        mm_top = mm_top_cls = 0;
        huge_win_ok = false;
        huge_win = HugeWin{};
        icon_live.clear();
        icons_keep.clear();
        icons_out.clear();
        for (u64& a : party)
            a = 0;
        scn_mgr = scn_cls = 0;
        phase_obj = phase_cls = 0;
        hud_tb_for = -1;
        hud_tb.clear();
        hide_list[0].clear();
        hide_list[1].clear();
        hide_list_gen = -1;
        hud_life.clear();
        hud_names.clear();
        hud_log_life.clear();
        for (bool& b : m_text_name)
            b = false;
        map_kind = "none";
        health_at = Clock::now();
        health_stage = 0;
        StartSweep(); // also bumps class_gen: every cached class is checked again
    }
    Clock::time_point hide_last_on[2]{};
    bool hide_eff[2]{}, hide_logged_want[2]{};
    int hide_info_logs{};
    // one INFO line when a card gets hidden and one when it is put back
    void HideInfo(HideRec& r, u64 obj) {
        if (r.owned == r.info_owned || hide_info_logs >= 40)
            return;
        r.info_owned = r.owned;
        ++hide_info_logs;
        Log(std::string("hide ") + (r.group == 0 ? "pc" : "party") + " card " + ue.ObjectName(obj) + (r.owned ? ": hidden (" + std::to_string(r.tg.size()) + " Slate widget(s))" : ": restored"));
    }
    int anc_logs{};
    void HideAncestors(u64 obj) {
        u64 o = obj;
        for (int d = 0; d < 14 && o && anc_logs < 120; ++d, o = ue.Outer(o)) {
            const u64 cls = ue.Class(o);
            if (!cls) {
                LogR("rsx3 HUDANC d" + std::to_string(d) + " 0x" + Hex(o) + " (no class)");
                break;
            }
            ++anc_logs;
            const ClassInfo& ci = Info(cls);
            bool widget = false;
            for (const std::string& n : ci.chain)
                widget |= n == "Widget";
            if (!widget) {
                LogR("rsx3 HUDANC d" + std::to_string(d) + " (not a widget) " + ci.name + " " + ue.ObjectName(o));
                continue;
            }
            std::string w8, w1;
            const u64 s8 = WeakSw(o, slate_mw_off, &w8), s1 = ci.userwidget ? WeakSw(o, 0x108, &w1) : 0;
            float op = -1;
            if (s8 && slate_op_off >= 0)
                ue.Get(s8 + static_cast<u64>(slate_op_off), op);
            std::string tree;
            if (ci.userwidget) { // the top-level children of its widget tree
                const u64 tr = Ptr(o, "WidgetTree"), rt = tr ? Ptr(tr, "RootWidget") : 0;
                if (rt) {
                    tree = " tree root " + Info(ue.Class(rt)).name + ":" + ue.ObjectName(rt) + " children";
                    std::vector<u64> kids;
                    PtrList(rt, "Slots", 16, kids);
                    for (u64 slot : kids)
                        if (const u64 c = Ptr(slot, "Content"))
                            tree += " " + Info(ue.Class(c)).name + ":" + ue.ObjectName(c);
                }
            }
            LogR("rsx3 HUDANC d" + std::to_string(d) + " " + ci.name + " " + ue.ObjectName(o) + " vis " + std::to_string(UVis(o)) + " F8 " + (s8 ? "live" : w8) + " 108 " +
                 (ci.userwidget ? (s1 ? "live" : w1) : std::string{"-"}) + " opacity " + std::to_string(op) + tree);
        }
    }
    std::string hide_grp_sig;
    int hide_tops[2]{-1, -1}, hide_resweeps{};
    Clock::time_point hide_resweep_at{};
    void HideGroupLog() {
        std::string s = "main " + std::to_string(hud_grp_main.size()) + ":";
        for (u64 o : hud_grp_main)
            s += " " + ue.ObjectName(o) + "=" + (WeakSw(o, slate_mw_off, nullptr) ? "live" : "dead") + "/" + (WeakSw(o, 0x108, nullptr) ? "live" : "dead") + "/vis" + std::to_string(UVis(o));
        s += " | sub " + std::to_string(hud_grp_sub.size()) + ":";
        for (u64 o : hud_grp_sub)
            s += " " + ue.ObjectName(o) + "=" + (WeakSw(o, slate_mw_off, nullptr) ? "live" : "dead") + "/" + (WeakSw(o, 0x108, nullptr) ? "live" : "dead") + "/vis" + std::to_string(UVis(o));
        if (s != hide_grp_sig) {
            hide_grp_sig = s;
            LogR("rsx3 HUDGRP " + s);
            for (u64 o : hud_wc)
                if (PlausibleObject(o))
                    HugeValues("rsx3 HUDWC", o);
        }
    }
    void HideRestoreAll() {
        if (!wm_fn || !ue.Attached())
            return;
        for (auto& [obj, r] : hide_recs)
            if (r.owned) // HideApply checks every Slate target itself (class, widget class, weak pointer, vtable, reference count, our zero still there)
                HideApply(obj, r, false);
        hide_recs.clear();
        hidden_now[0] = hidden_now[1] = 0;
    }
    void StepHudHide() {
        static const char* derived[2] = {"fli.hide_pc_live", "fli.hide_party_live"};
        static const char* plain[2] = {"@flag:fli.hide_pc", "@flag:fli.hide_party"};
        bool want[2];
        for (int g = 0; g < 2; ++g) {
            // the derived point's value one tick behind (as the Super Mario Odyssey module reads its hide flag), else the flag itself
            const s64 d = h->get_i64 ? h->get_i64(h->userdata, derived[g], -1) : -2;
            hide_read[g] = d;
            want[g] = d == 0 || d == 1 ? d != 0 : (h->get_i64 && h->get_i64(h->userdata, plain[g], 0) != 0);
        }
        { // each option on its own: a short dip of one flag (the derived point is evaluated a tick behind) must not restore that card; the other flag is never involved
            const auto now = Clock::now();
            for (int g = 0; g < 2; ++g) {
                if (want[g])
                    hide_last_on[g] = now;
                else if (hide_eff[g] && now - hide_last_on[g] < std::chrono::milliseconds(400))
                    want[g] = true;
                hide_eff[g] = want[g];
            }
            if (want[0] != hide_logged_want[0] || want[1] != hide_logged_want[1]) {
                hide_logged_want[0] = want[0], hide_logged_want[1] = want[1];
                if (hide_list_logs < 40) {
                    ++hide_list_logs;
                    Log(std::string("hide options: my card ") + (want[0] ? "on" : "off") + ", party " + (want[1] ? "on" : "off"));
                }
            }
        }
        if (!sweeping && (hide_list_gen != hud_gen || Clock::now() - hide_list_at > std::chrono::seconds(1))) {
            // Targets: the card groups under the LIVE top widgets (MenuTop_RPG_CharaMain_C / MenuTop_RPG_CharaSub_C: WidgetTree -> RootWidget -> Slots), the sweep's
            // group list only as a fallback; templates (outer = the widget blueprint class or a package) never. Live ones first. The MenuLayer_* roots do not paint:
            // they are counted in the log line only.
            hide_list_gen = hud_gen;
            hide_list_at = Clock::now();
            for (int g = 0; g < 2; ++g) {
                std::vector<u64> found;
                hide_dropped[g].clear();
                auto add_unique = [&](u64 o) {
                    if (std::find(found.begin(), found.end(), o) == found.end())
                        found.push_back(o);
                };
                int tops = 0;
                for (u64 top : g == 0 ? hud_top_main : hud_top_sub) {
                    if (HideSkip(top, g, "top"))
                        continue;
                    ++tops;
                    const u64 tree = Ptr(top, "WidgetTree"), rt = tree ? Ptr(tree, "RootWidget") : 0;
                    std::vector<u64> q, kids;
                    if (rt)
                        q.push_back(rt);
                    for (std::size_t qi = 0; qi < q.size() && qi < 80; ++qi) {
                        const u64 n = q[qi];
                        const ClassInfo& ci = Info(ue.Class(n));
                        if (g == 0 ? ci.grp_main : ci.grp_sub) {
                            add_unique(n);
                            continue;
                        }
                        if (ci.userwidget)
                            if (const u64 t2 = Ptr(n, "WidgetTree"))
                                if (const u64 r2 = Ptr(t2, "RootWidget"); r2 && std::find(q.begin(), q.end(), r2) == q.end())
                                    q.push_back(r2);
                        kids.clear();
                        PtrList(n, "Slots", 64, kids);
                        for (u64 slot : kids)
                            if (const u64 c = Ptr(slot, "Content"); c && std::find(q.begin(), q.end(), c) == q.end())
                                q.push_back(c);
                    }
                }
                hide_tops[g] = tops;
                const std::size_t from_tops = found.size();
                for (u64 o : g == 0 ? hud_grp_main : hud_grp_sub)
                    if (!HideSkip(o, g, "group"))
                        add_unique(o);
                // The sweep can miss the live group and top widgets while it still finds the cards inside them (MenuLayer_RPG_CharaSub_C). From each such card,
                // walk up the outer chain (card -> WidgetTree -> group) to the group that owns it.
                int from_roots = 0;
                for (u64 root : g == 0 ? hud_main : hud_sub) {
                    if (HideSkip(root, g, "root"))
                        continue;
                    u64 o = ue.Outer(root);
                    for (int d = 0; d < 6 && o; ++d, o = ue.Outer(o)) {
                        const ClassInfo& oi = Info(ue.Class(o));
                        if (g == 0 ? oi.grp_main : oi.grp_sub) {
                            if (std::find(found.begin(), found.end(), o) == found.end()) {
                                found.push_back(o);
                                ++from_roots;
                            }
                            break;
                        }
                    }
                }
                std::vector<u64> live, dead;
                for (u64 o : found) {
                    const bool lv = slate_mw_off >= 0 && (WeakSw(o, slate_mw_off, nullptr) || WeakSw(o, 0x108, nullptr));
                    (lv ? live : dead).push_back(o);
                }
                int roots_live = 0;
                for (u64 o : g == 0 ? hud_main : hud_sub)
                    roots_live += slate_mw_off >= 0 && PlausibleObject(o) && WeakSw(o, slate_mw_off, nullptr) != 0;
                hide_list[g] = live;
                for (std::size_t i = 0; i < dead.size() && i < 4; ++i)
                    hide_list[g].push_back(dead[i]);
                if (want[g] && hide_list[g].empty() && !hide_diag_logged[g] && !sweeping && sweep_done && Clock::now() - hide_area_at > std::chrono::seconds(30)) {
                    hide_diag_logged[g] = true;
                    std::string d = std::string("hide: no ") + (g == 0 ? "pc" : "party") + " target 30 s after entering " + area + ": sweep tops " + std::to_string((g == 0 ? hud_top_main : hud_top_sub).size()) +
                                    ", groups " + std::to_string((g == 0 ? hud_grp_main : hud_grp_sub).size()) + ", roots " + std::to_string((g == 0 ? hud_main : hud_sub).size()) + ", offsets " +
                                    (slate_mw_off >= 0 && slate_op_off >= 0 ? "known" : "unknown") + "; dropped:";
                    if (hide_dropped[g].empty())
                        d += " nothing";
                    for (const auto& [why, n] : hide_dropped[g])
                        d += " [" + why + " x" + std::to_string(n) + "]";
                    Log(d);
                    if (g == 0) {
                        // which HUD widget classes the game does have here (the player's card may be another class in this area)
                        std::vector<std::string> seen;
                        for (const auto& [cls, t] : tally) {
                            const ClassInfo& ci = Info(cls);
                            const std::string& n = ci.name;
                            if (!(ci.userwidget || n.rfind("Menu", 0) == 0))
                                continue;
                            if (n.find("Chara") == std::string::npos && n.find("Status") == std::string::npos && n.find("Player") == std::string::npos &&
                                n.find("Hud") == std::string::npos && n.find("HUD") == std::string::npos && n.find("Avatar") == std::string::npos)
                                continue;
                            std::string e = n + " x" + std::to_string(t.count);
                            if (t.first && PlausibleObject(t.first))
                                e += std::string(HideLive(t.first) ? " live" : " -") + (HideIsTemplate(t.first) ? " tmpl" : "") + " outer " + OuterChain(t.first, 4);
                            seen.push_back(e);
                        }
                        std::sort(seen.begin(), seen.end());
                        std::string c = "hide: HUD classes in " + area + " (" + std::to_string(seen.size()) + "):";
                        for (std::size_t i = 0; i < seen.size() && i < 40; ++i)
                            c += (i ? " | " : " ") + seen[i];
                        Log(c);
                    }
                }
                const std::string s = std::string(g == 0 ? "pc" : "party") + ": live top widgets " + std::to_string(tops) + ", card groups " + std::to_string(found.size()) + " (from tops " +
                                      std::to_string(from_tops) + ", from cards " + std::to_string(from_roots) + ", live " + std::to_string(live.size()) + "), MenuLayer roots " + std::to_string((g == 0 ? hud_main : hud_sub).size()) + " (live " +
                                      std::to_string(roots_live) + ", not used)";
                if (want[g] && s != hide_list_sig[g] && hide_list_logs < 40) {
                    hide_list_sig[g] = s;
                    ++hide_list_logs;
                    Log("hide targets " + s);
                }
            }
        }
        // The party HUD (MenuTop_RPG_CharaSub_C) can be built after the last sweep, and the group reached from the cards alone may be one that does not paint:
        // while an option is on and its live top widget is missing, sweep again (at most every 15 s, 20 times per area).
        if (!sweeping && sweep_done && hide_resweeps < 20 && Clock::now() >= hide_resweep_at && ((want[0] && hide_tops[0] == 0) || (want[1] && hide_tops[1] == 0))) {
            hide_resweep_at = Clock::now() + std::chrono::seconds(15);
            ++hide_resweeps;
            LogR("hide: top widget missing, sweeping again");
            StartSweep();
        }
        wm_fn = h->write_memory;
        wm_user = h->userdata;
        const bool resolved = slate_mw_off >= 0 && slate_op_off >= 0;
        if (!resolved && !hud_main.empty() && !probe_busy && !sweeping && sweep_done && slate_tries < 6 && Clock::now() >= probe_next)
            StartSlateProbe();
        const bool can = wm_fn != nullptr && attached && resolved;
        if (FLI_RESEARCH && can && (want[0] || want[1]) && !sweeping && sweep_done)
            HideGroupLog();
        int count[2] = {0, 0};
        for (auto it = hide_recs.begin(); it != hide_recs.end();) {
            const u64 obj = it->first;
            HideRec& r = it->second;
            const std::vector<u64>& list = hide_list[r.group];
            if (!HideAlive(obj, r)) { // freed or reused: put our zeros back wherever the Slate widget is still the one we hid (HideApply validates each target)
                if (r.owned)
                    HideApply(obj, r, false);
                it = hide_recs.erase(it);
                continue;
            }
            const bool on = can && want[r.group];
            if (!sweeping && sweep_done && std::find(list.begin(), list.end(), obj) == list.end()) {
                HideApply(obj, r, false);
                it = hide_recs.erase(it);
                continue;
            }
            if (FLI_RESEARCH && on && r.why != r.logged_why && hide_logs < 60) {
                r.logged_why = r.why;
                ++hide_logs;
                Log("hide " + std::string(r.group == 0 ? "pc" : "party") + " card 0x" + Hex(obj) + " " + ue.ObjectName(obj) + " vis " + std::to_string(UVis(obj)) + " outer " + OuterChain(obj, 3) + ": " + r.why);
            }
            if (HideApply(obj, r, on))
                ++count[r.group];
            HideInfo(r, obj);
            if (!on && !r.owned) {
                it = hide_recs.erase(it);
                continue;
            }
            ++it;
        }
        if (can && !sweeping && sweep_done) {
            for (int g = 0; g < 2; ++g) {
                if (!want[g])
                    continue;
                for (u64 obj : hide_list[g]) {
                    if (hide_recs.count(obj) || !Live(obj))
                        continue;
                    HideRec r;
                    r.cls = ue.Class(obj);
                    r.group = g;
                    const ClassInfo& ci = Info(r.cls);
                    if (!(g == 0 ? ci.grp_main : ci.grp_sub) || !ci.widget || ue.NameIndex(r.cls) != ci.name_idx)
                        continue;
                    hide_mode_seen = 3;
                    if (HideApply(obj, r, true))
                        ++count[g];
                    else
                        ++hide_unresolved;
                    if (FLI_RESEARCH)
                        HideAncestors(obj);
                    if (FLI_RESEARCH && hide_logs < 40) {
                        ++hide_logs;
                        Log(std::string("hide ") + (g == 0 ? "pc" : "party") + " card 0x" + Hex(obj) + " " + ue.ObjectName(obj) + " opacity@" +
                            Hex(static_cast<u64>(slate_op_off)) + " (MyWidget@" + Hex(static_cast<u64>(slate_mw_off)) + ")" + (r.owned ? " hidden" : " (not hidden)"));
                    }
                    HideInfo(r, obj);
                    hide_recs.emplace(obj, r);
                }
            }
        }
        {
            const std::string sig = "want " + std::to_string(want[0]) + std::to_string(want[1]) + " resolved " + std::to_string(resolved) + " recs " + std::to_string(hide_recs.size()) +
                                    " hidden " + std::to_string(count[0]) + "," + std::to_string(count[1]) + " writes " + std::to_string(hide_writes) + " fails " + std::to_string(hide_fails) +
                                    " bound " + std::to_string(hide_bound) + " unresolved " + std::to_string(hide_unresolved) + " probes " + std::to_string(slate_tries);
            if (sig != hide_sig && (want[0] || want[1] || !hide_sig.empty())) {
                hide_sig = sig;
                LogR("rsx3 HIDE " + sig);
            }
        }
        hidden_now[0] = count[0];
        hidden_now[1] = count[1];
    }
    void PublishHide() {
        I("fli.hud_hidden_pc", hidden_now[0] > 0);
        I("fli.hud_hidden_party", hidden_now[1] > 0);
        I("fli.diag.hide_pc_read", hide_read[0]);
        I("fli.diag.hide_party_read", hide_read[1]);
        I("fli.diag.hide_mode", hide_mode_seen);
        I("fli.diag.hide_recs", static_cast<s64>(hide_recs.size()));
        I("fli.diag.hide_writes", hide_writes);
        I("fli.diag.hide_fails", hide_fails);
        I("fli.diag.hide_unresolved", hide_unresolved);
        I("fli.diag.hide_bound", hide_bound);
        I("fli.diag.hide_slate_off", slate_op_off);
        I("fli.diag.hide_mywidget_off", slate_mw_off);
        I("fli.diag.hide_slate_tries", slate_tries);
    }
    void RefreshStatus() {
        if (Clock::now() - status_at < std::chrono::milliseconds(200))
            return;
        status_at = Clock::now();
        pv_cache = Vals{};
        pname_cache.clear();
        for (Member& m : members_cache)
            m = Member{};
        count_cache = 0;
        if (sc.obj && (ue.Class(sc.obj) != sc.cls || !Live(sc.obj))) {
            Log("GDDCharaStatus object gone; sweeping again");
            sc = StatusCtx{};
            if (!sweeping)
                StartSweep();
        }
        RefreshHud();
        if (!ResolveStatus())
            return;
        u64 data;
        s32 num;
        Chara av;
        if (ArrayAt(0, data, num) && ReadChara(0, data, av)) {
            pv_cache = av.v;
            pname_cache = av.v.text[NAME];
            if (av.v.has[LIFE]) {
                pv_life_id = av.v.text[LIFE]; // the raw id ("life0004"): the art key comes from it, pv_cache keeps the display name
                if (pv_life_id != pv_life_logged) {
                    pv_life_logged = pv_life_id;
                    Log("player life id '" + pv_life_id + "' name '" + texts.LifeName(pv_life_id) + "' hud '" + hud_life + "' art key '" + FliArt::LifeKey(pv_life_id) + "'");
                }
                if (!hud_life.empty())
                    life_names[av.v.text[LIFE]] = hud_life;
                const std::string tn = TextsOk() ? texts.LifeName(av.v.text[LIFE]) : std::string{};
                pv_cache.text[LIFE] = tn.empty() ? LifeName(av.v.text[LIFE]) : tn;
            }
            sc.bad = 0;
        } else if (++sc.bad > 25 && !sweeping && Clock::now() >= status_resweep_at) {
            // the instance found at the title screen holds no avatar: look again
            status_resweep_at = Clock::now() + std::chrono::seconds(10);
            Log("avatar status unreadable; sweeping again");
            sc.bad = 0;
            StartSweep();
        }
        for (int i = 0; i < 3; ++i) {
            Member& m = members_cache[i];
            const u64 actor = party[i];
            if (!party_hdl[i])
                continue;
            m.present = true;
            ++count_cache;
            const u32 handle = party_hdl[i];
            Chara c;
            bool found = false;
            if (handle && party_arr[i] >= 0) {
                u64 d;
                s32 n;
                if (ArrayAt(party_arr[i], d, n) && party_idx[i] < n &&
                    ReadChara(party_arr[i], d + static_cast<u64>(party_idx[i]) * sc.el[party_arr[i]].size, c) && c.handle == handle)
                    found = true;
            }
            if (!found && handle) {
                for (int k : {1, 3, 2, 0}) {
                    u64 base = 0;
                    const int idx = FindHandle(k, handle, &base);
                    if (idx >= 0 && ReadChara(k, base, c)) {
                        party_arr[i] = k, party_idx[i] = idx;
                        found = true;
                        Log("party" + std::to_string(i) + " handle " + std::to_string(handle) + " -> " + kArrays[k] + "[" + std::to_string(idx) + "] " +
                            c.param);
                        break;
                    }
                }
            }
            if (found) {
                m.v = c.v;
                m.chr = c.param;
                m.life_id = c.v.text[LIFE];
                m.name = c.v.text[NAME].empty() ? c.param : c.v.text[NAME];
                if (c.v.has[LIFE]) {
                    const std::string tn = TextsOk() ? texts.LifeName(c.v.text[LIFE]) : std::string{};
                    m.life = tn.empty() ? LifeName(c.v.text[LIFE]) : tn;
                } else if (TextsOk() && !c.param.empty()) { // NpcCharaStatusP has no life field: the companion's default Life from its GDSCharaParameter row
                    m.life_id = texts.CharaLife(c.param);
                    m.life = m.life_id.empty() ? std::string{} : texts.LifeName(m.life_id);
                    if (party_life_logged[i] != m.life_id) {
                        party_life_logged[i] = m.life_id;
                        Log("party" + std::to_string(i) + " " + c.param + " default life '" + m.life_id + "' -> '" + m.life + "'");
                    }
                }
                if (TextsOk() && !c.param.empty()) {
                    const std::string cn = texts.CharaName(c.param);
                    if (!cn.empty())
                        m.name = cn, m_text_name[i] = true;
                }
            }
            if (!m_text_name[i] && static_cast<std::size_t>(i) < hud_names.size() && !hud_names[static_cast<std::size_t>(i)].empty())
                m.name = hud_names[static_cast<std::size_t>(i)];
            if (m.name.empty())
                m.name = actor_names[i];
            double z, yaw;
            m.pos = actor && Live(actor) && Position(actor, m.x, m.y, z, yaw);
        }
    }

    // ---- TMap walk, equipment, Lives, quest (tab data) ---------------------------------------------------------------------------------
    // layout of a TMap<FName, V> property: value offset, element stride, the value's struct (0 if none) and number kind
    bool MapLayoutOf(const PropInfo& pi, u32& val_off, u32& stride, u64& vstruct, Kind& vkind) {
        if (pi.off < 0 || pi.type != "MapProperty")
            return false;
        const u64 vp = ue.FieldInner(pi.field);
        FliUe::Reflection::FieldInfo vf;
        if (!vp || !ue.Field(vp, vf))
            return false;
        vstruct = vf.type == "StructProperty" ? ue.FieldStruct(vp) : 0;
        vkind = KindOf(vf.type);
        s32 lay[6]{};
        if (!ue.Read(pi.field + 0x80, lay, sizeof lay) || lay[0] < 4 || lay[0] > 4096)
            return false;
        val_off = static_cast<u32>(lay[0]);
        stride = static_cast<u32>(std::max(lay[3], lay[5]));
        return stride >= 12 && stride <= 16384 && val_off < stride;
    }
    // (raw FName key, address of the value) of every live element of the TMap at `map`
    bool MapElems(u64 map, u32 val_off, u32 stride, std::vector<std::pair<u64, u64>>& out) {
        out.clear();
        u64 data{}, sec{};
        s32 num{}, nbits{};
        u32 inl[4]{};
        if (!ue.Get(map, data) || !ue.Get(map + 8, num) || !ue.Get(map + 0x28, nbits) || !data || num <= 0 || nbits < num || nbits > 1024)
            return false;
        if (!ue.Read(map + 0x10, inl, sizeof inl) || !ue.Get(map + 0x20, sec))
            return false;
        std::vector<u32> big;
        const u32* bits = inl;
        if (sec) {
            big.resize(static_cast<std::size_t>((nbits + 31) / 32));
            if (!ue.Read(sec, big.data(), big.size() * 4))
                return false;
            bits = big.data();
        } else if (nbits > 128) {
            return false;
        }
        for (s32 i = 0; i < nbits; ++i) {
            if (!((bits[i >> 5] >> (i & 31)) & 1))
                continue;
            const u64 el = data + static_cast<u64>(i) * stride;
            u64 key{};
            if (ue.Get(el, key))
                out.emplace_back(key, el + val_off);
        }
        return true;
    }
    static int LifeIndex(const std::string& id) {
        if (id.size() < 5 || id.rfind("life", 0) != 0)
            return -1;
        int n = 0;
        for (std::size_t i = 4; i < id.size(); ++i) {
            if (!std::isdigit(static_cast<unsigned char>(id[i])))
                return -1;
            n = n * 10 + (id[i] - '0');
        }
        return n;
    }

    // equipment and status effects are not shown (the game keeps no readable item records): every row stays hidden
    void PublishEquip(const std::string& p) {
        for (int j = 0; j < 7; ++j)
            I(p + "equip" + std::to_string(j) + ".present", 0);
        I(p + "equip.count", 0);
        for (int j = 0; j < 4; ++j)
            I(p + "cond" + std::to_string(j) + ".present", 0);
        I(p + "cond.count", 0);
    }

    // Lives tab: the avatar's per-Life maps (m_lifeStatus{licenseRank}, m_lv, m_exp), life ids life0000..life0014
    struct LifeRow {
        bool seen{};
        int lv{}, rank{}, exp{};
    };
    LifeRow life_rows[15];
    int life_cur{-1};
    Clock::time_point lives_at{};
    std::string lives_logged;
    void StepLives() {
        if (!sc.resolved || Clock::now() - lives_at < std::chrono::seconds(2))
            return;
        lives_at = Clock::now();
        u64 base{};
        s32 num{};
        if (!ArrayAt(0, base, num))
            return;
        const u64 st = sc.el[0].st;
        LifeRow rows[15];
        std::vector<std::pair<u64, u64>> el;
        u32 vo{}, stride{};
        u64 vs{};
        Kind vk{};
        {
            const PropInfo& pi = Prop(st, "m_lifeStatus");
            if (MapLayoutOf(pi, vo, stride, vs, vk) && vs && MapElems(base + static_cast<u64>(pi.off), vo, stride, el)) {
                const PropInfo& rk = Prop(vs, "licenseRank");
                for (const auto& [key, at] : el) {
                    const int i = LifeIndex(RawName(key));
                    double d{};
                    if (i >= 0 && i < 15 && rk.off >= 0 && ReadNum(at + static_cast<u64>(rk.off), KindOf(rk.type), d))
                        rows[i].seen = true, rows[i].rank = static_cast<int>(d);
                }
            }
        }
        for (int m = 0; m < 2; ++m) {
            const PropInfo& pi = Prop(st, m == 0 ? "m_lv" : "m_exp");
            if (!MapLayoutOf(pi, vo, stride, vs, vk) || vk == KNone || !MapElems(base + static_cast<u64>(pi.off), vo, stride, el))
                continue;
            for (const auto& [key, at] : el) {
                const int i = LifeIndex(RawName(key));
                double d{};
                if (i >= 0 && i < 15 && ReadNum(at, vk, d))
                    (m == 0 ? rows[i].lv : rows[i].exp) = static_cast<int>(d), rows[i].seen = true;
            }
        }
        const PropInfo& cur = Prop(st, "m_lifeId");
        life_cur = cur.off >= 0 ? LifeIndex(ReadFName(base + static_cast<u64>(cur.off))) : -1;
        std::copy(rows, rows + 15, life_rows);
        std::string sig;
        for (int i = 0; i < 15; ++i)
            sig += std::to_string(rows[i].lv) + "/" + std::to_string(rows[i].rank) + "/" + std::to_string(rows[i].exp) + ",";
        sig += "cur" + std::to_string(life_cur);
        if (sig != lives_logged) {
            lives_logged = sig;
            LogR("lives (lv/rank/exp): " + sig);
        }
    }
    void PublishLives() {
        int count = 0;
        for (int i = 0; i < 15; ++i) {
            const LifeRow& r = life_rows[i];
            if (!(r.seen && r.rank > 0)) // rank 0 = not taken up ("Brand New" and the locked ones)
                continue;
            const std::string p = "fli.life" + std::to_string(count) + ".";
            char id[16];
            std::snprintf(id, sizeof id, "life%04d", i);
            I(p + "present", 1);
            std::string nm = TextsOk() ? texts.LifeName(id) : std::string{};
            if (nm.empty())
                nm = LifeName(id);
            T(p + "name", nm);
            T(p + "icon", FliArt::LifeKey(id));
            I(p + "lv", r.lv);
            T(p + "rank", TextsOk() ? RankNameOf(texts, r.rank, 0) : std::string{});
            I(p + "rank_n", r.rank);
            s64 mx = 0;
            if (TextsOk() && texts.HasExp() && r.lv >= 1)
                mx = static_cast<s64>(ExpStep(r.lv, kExpStepUsesNextLevel));
            I(p + "prog", mx > 0 ? r.exp : (r.lv >= 100 ? 1 : r.exp));
            I(p + "prog_max", mx > 0 ? mx : (r.lv >= 100 ? 1 : std::max(r.exp, 1)));
            I(p + "current", i == life_cur);
            ++count;
        }
        for (int j = count; j < 15; ++j) {
            const std::string p = "fli.life" + std::to_string(j) + ".";
            I(p + "present", 0);
            I(p + "current", 0);
        }
        I("fli.life.count", count);
    }

    // Quests tab: GDDPhaseStatus.m_volatile.{titleText, purposeText} and m_permanent.currentPhase.chapter_no
    struct QuestState {
        bool present{};
        std::string title, objective;
        int chapter{};
    } quest;
    u64 phase_obj{}, phase_cls{};
    Clock::time_point quest_at{};
    std::string quest_logged;
    std::string ReadTextAt(u64 at, const std::string& type) {
        return type == "TextProperty" ? ReadFText(at) : type == "StrProperty" ? ReadFString(at) : std::string{};
    }
    void StepQuest() {
        if (!pawn || Clock::now() - quest_at < std::chrono::milliseconds(1000))
            return;
        quest_at = Clock::now();
        if (!phase_obj || ue.Class(phase_obj) != phase_cls || !Live(phase_obj)) {
            phase_obj = 0;
            for (const auto& [cls, t] : tally)
                if (t.first && Info(cls).name == "GDDPhaseStatus")
                    phase_obj = t.first, phase_cls = cls;
            if (!phase_obj) {
                quest = QuestState{};
                return;
            }
        }
        QuestState q;
        const PropInfo& vol = Prop(phase_cls, "m_volatile");
        if (vol.off >= 0)
            if (const u64 vg = ue.FieldStruct(vol.field)) {
                const PropInfo& tt = Prop(vg, "titleText");
                const PropInfo& pt = Prop(vg, "purposeText");
                const u64 at = phase_obj + static_cast<u64>(vol.off);
                if (tt.off >= 0)
                    q.title = ReadTextAt(at + static_cast<u64>(tt.off), tt.type);
                if (pt.off >= 0)
                    q.objective = ReadTextAt(at + static_cast<u64>(pt.off), pt.type);
            }
        const PropInfo& perm = Prop(phase_cls, "m_permanent");
        if (perm.off >= 0)
            if (const u64 pg = ue.FieldStruct(perm.field)) {
                const PropInfo& cp = Prop(pg, "currentPhase");
                if (cp.off >= 0)
                    if (const u64 cs = ue.FieldStruct(cp.field)) {
                        const PropInfo& cn = Prop(cs, "chapter_no");
                        double d{};
                        if (cn.off >= 0 && ReadNum(phase_obj + static_cast<u64>(perm.off) + static_cast<u64>(cp.off) + static_cast<u64>(cn.off), KindOf(cn.type), d))
                            q.chapter = static_cast<int>(d);
                    }
            }
        q.present = !q.objective.empty();
        if (q.title.empty() && q.chapter > 0 && TextsOk())
            q.title = texts.ChapterTitle(q.chapter);
        if (q.title.empty() && q.chapter > 0)
            q.title = "Chapter " + std::to_string(q.chapter);
        quest = q;
        const std::string sig = std::to_string(q.chapter) + "|" + q.title + "|" + q.objective;
        if (sig != quest_logged) {
            quest_logged = sig;
            LogR("quest chapter " + std::to_string(q.chapter) + " title '" + q.title + "' objective '" + q.objective + "'");
        }
    }
    void PublishQuest() {
        I("fli.quest.present", quest.present);
        T("fli.quest.title", quest.title);
        T("fli.quest.objective", quest.objective);
        I("fli.quest.chapter", quest.chapter);
        // accepted requests: not located yet
        I("fli.req.count", 0);
        for (int i = 0; i < 8; ++i) {
            const std::string p = "fli.req" + std::to_string(i) + ".";
            I(p + "present", 0);
            T(p + "name", "");
            T(p + "client", "");
            T(p + "progress", "");
        }
    }

    std::string pv_life_id, pv_life_logged;
    std::string party_life_logged[3];
    int diag_font = -1, diag_art = -1;

    // ---- publish -------------------------------------------------------------------------------------------------
    void I(const std::string& k, s64 v) { h->publish_i64(h->userdata, k.c_str(), v); }
    void F(const std::string& k, double v) { h->publish_f64(h->userdata, k.c_str(), v); }
    void T(const std::string& k, const std::string& v) { h->publish_text(h->userdata, k.c_str(), v.c_str()); }
    static s64 R(double v) { return std::isfinite(v) ? static_cast<s64>(std::llround(v)) : 0; }

    static double Radar(double d, double sign) { return kRadarCentre + sign * d / kRadarUnitsPerPx; }

    void Publish(const Vals& pv, const std::string& player_name, bool ready) {
        I("fli.ready", ready);
        I("fli.build", build);
        I("fli.scan", scan_state);
        I("fli.scan_pct", attached ? 100 : scanner.Percent());
        I("fli.reads_ok", static_cast<s64>(FliUe::Stats().ok));
        I("fli.reads_bad", static_cast<s64>(FliUe::Stats().bad));
        I("fli.name_cands", static_cast<s64>(scanner.NameCands()));
        I("fli.object_cands", static_cast<s64>(scanner.ObjectCands()));
        T("fli.names_off", attached || scanner.Found() ? "0x" + Hex(roots_names) : "");
        T("fli.objects_off", attached || scanner.Found() ? "0x" + Hex(roots_objects) : "");
        T("fli.layout", scanner.Layout());
        T("fli.err", err);
        T("player.name", player_name);
        T("player.life", pv.text[LIFE]);
        T("player.life_art", FliArt::LifeKey(pv_life_id));
        I("fli.art_ok", FliArt::Ok());
        {
            const int fo = font_status ? font_status->load(std::memory_order_acquire) : 0, ao = FliArt::Ok() ? 1 : 0;
            if (fo != diag_font || ao != diag_art) {
                diag_font = fo, diag_art = ao;
                Log("fli.font_ok=" + std::to_string(fo) + " fli.art_ok=" + std::to_string(ao) + " art decoded=" + std::to_string(FliArt::Decoded()) +
                    " failed=" + std::to_string(FliArt::Failed()));
            }
        }
        I("player.level", R(pv.v[LEVEL]));
        I("player.hp", R(pv.v[HP]));
        I("player.hp_max", R(pv.v[HPMAX]));
        I("player.sp", R(pv.v[SP]));
        I("player.sp_max", R(pv.v[SPMAX]));
        const ExpInfo xi = ExpOf(pv);
        I("fli.text_ok", TextsOk());
        I("fli.font_ok", font_status ? font_status->load(std::memory_order_acquire) : 0);
        I("player.exp", R(pv.v[EXP]));
        I("player.exp_next", xi.next);
        I("player.exp_pct", xi.pct);
    }

    // ---- the real minimap: picture-space binds for the manifest's map widget (world box 0..kSide, y up) ---------------------------
    FliMap::Art* art{};
    FliRt::Readback* rt{};
    const std::atomic<int>* font_status{};
    bool xf_over{};
    FliMap::Xf xf_val;
    std::string tex_over;
    // huge open-world maps (Ginormosia): no GDSMapMinimap row; the HUD material's 2x2 tiles are composed instead (fli-huge.txt = "T cx cy radius")
    double huge_t{20000}, huge_cx{0}, huge_cy{0}, huge_r{5600};
    HugeWin huge_win;
    bool huge_win_ok{};
    Clock::time_point huge_read_at{};
    std::string huge_logged;
    Clock::time_point xf_poll{};
    std::string map_logged, bounds_logged;

    // The area's GDSMapMinimap row ("<Map id>_minimap": world minX/maxX/minY/maxY over the whole area texture) gives the transform:
    //   u = (maxY - Y) / (maxY - minY)   (screen right = world -Y),   v = (X - minX) / (maxX - minX)   (screen down = world +X)
    struct RowXf {
        bool ok{};
        FliMap::Xf xf;
        Clock::time_point at{};
    };
    std::map<std::string, RowXf> row_cache;
    std::string row_area;
    u64 row_cls{};
    s32 row_idx{};
    bool row_scanning{};
    void StartRowScan(const std::string& area) {
        row_cls = 0;
        for (const auto& [cls, t] : tally)
            if (t.first && Info(cls).name == "GDSMapMinimap")
                row_cls = cls;
        row_area = area;
        row_idx = 0;
        // The area's sheet can load after the last sweep: with no class from the sweep, the scan matches the class by name.
        row_scanning = true;
    }
    std::set<std::string> row_why_logged;
    void RowWhy(const std::string& area, const std::string& why) {
        if (row_why_logged.size() < 200 && row_why_logged.insert(area + "|" + why).second)
            Log("minimap row " + area + ": " + why);
    }
    bool ReadMinimapRow(u64 obj, u64 cls, const std::string& area) {
        const std::string on = ue.ObjectName(obj);
        const PropInfo& pi = Prop(cls, "m_dataMap");
        if (pi.off < 0 || pi.type != "MapProperty")
            return RowWhy(area, on + ": no m_dataMap MapProperty"), false;
        const u64 vp = ue.FieldInner(pi.field);
        FliUe::Reflection::FieldInfo vf;
        if (!vp || !ue.Field(vp, vf) || vf.type != "StructProperty")
            return RowWhy(area, on + ": m_dataMap value is not a struct (" + vf.type + ")"), false;
        const u64 rs = ue.FieldStruct(vp);
        s32 lay[6]{};
        ue.Read(pi.field + 0x80, lay, sizeof lay);
        const u32 val_off = static_cast<u32>(lay[0]), stride = static_cast<u32>(lay[3]);
        const u64 map = obj + static_cast<u64>(pi.off);
        u64 data{}, sec{};
        s32 num{}, nbits{};
        u32 inl[4]{};
        ue.Get(map, data), ue.Get(map + 8, num), ue.Get(map + 0x28, nbits), ue.Read(map + 0x10, inl, sizeof inl), ue.Get(map + 0x20, sec);
        if (!rs || !data || num <= 0 || num > 4096 || stride < 12 || stride > 4096 || nbits < num || nbits > 4096)
            return RowWhy(area, on + ": map layout num " + std::to_string(num) + " stride " + std::to_string(stride) + " bits " + std::to_string(nbits) +
                                    " valoff " + std::to_string(val_off) + (rs ? "" : " no row struct") + (data ? "" : " no data")),
                   false;
        std::vector<u32> big;
        const u32* bits = inl;
        if (sec) {
            big.resize(static_cast<std::size_t>((nbits + 31) / 32));
            if (!ue.Read(sec, big.data(), big.size() * 4))
                return RowWhy(area, on + ": bit array unreadable"), false;
            bits = big.data();
        } else if (nbits > 128) {
            return RowWhy(area, on + ": " + std::to_string(nbits) + " bits but no heap bit array"), false;
        }
        std::string keys, mm_only_name;
        u64 mm_only{};
        int mm_rows = 0;
        for (s32 i = 0; i < nbits; ++i) {
            if (!((bits[i >> 5] >> (i & 31)) & 1))
                continue;
            const u64 e = data + static_cast<u64>(i) * stride + val_off;
            u64 key{};
            ue.Get(data + static_cast<u64>(i) * stride, key);
            const std::string kn = RawName(key);
            if (keys.size() < 300)
                keys += " " + kn;
            // Base Camp spells its row "Map_000100_minimap", other areas "minimap_Map_100300": take either, and failing both the
            // sheet's only minimap row (each area has a sheet of its own).
            if (Lower(kn).find("minimap") == std::string::npos)
                continue;
            ++mm_rows;
            if (!mm_only)
                mm_only = e, mm_only_name = kn;
            if (kn.find(area) == std::string::npos && row_logged.count(kn))
                continue;
            if (row_logged.insert(kn).second) {
                obj_vals = true;
                Line l{*this, "minimap row " + kn + ":"};
                ValuesOf(l, "", e, rs, 0);
                l.Flush();
                obj_vals = false;
            }
            if (kn != area + "_minimap" && kn != "minimap_" + area)
                continue;
            if (RowBounds(e, rs, area, on, kn))
                return true;
            return false;
        }
        if (mm_rows == 1 && RowBounds(mm_only, rs, area, on, mm_only_name))
            return true;
        RowWhy(area, on + ": no minimap row for " + area + " (" + std::to_string(mm_rows) + " minimap rows); keys:" + keys);
        return false;
    }
    bool RowBounds(u64 e, u64 rs, const std::string& area, const std::string& on, const std::string& kn) {
        {
            double v[4]{};
            static const char* names[4] = {"minX", "maxX", "minY", "maxY"};
            for (int k = 0; k < 4; ++k) {
                const PropInfo& f = Prop(rs, names[k]);
                if (f.off < 0 || !ReadNum(e + static_cast<u64>(f.off), KindOf(f.type), v[k]))
                    return RowWhy(area, on + ": field " + names[k] + " unreadable"), false;
            }
            if (!(v[1] > v[0]) || !(v[3] > v[2]))
                return RowWhy(area, on + ": bad bounds X " + std::to_string(v[0]) + ".." + std::to_string(v[1]) + " Y " + std::to_string(v[2]) + ".." + std::to_string(v[3])), false;
            FliMap::Xf x;
            x.u0 = v[3] / (v[3] - v[2]);
            x.dudy = -1.0 / (v[3] - v[2]);
            x.v0 = -v[0] / (v[1] - v[0]);
            x.dvdx = 1.0 / (v[1] - v[0]);
            row_cache[area] = {true, x, Clock::now()};
            Log("minimap row " + area + " (" + kn + "): X " + std::to_string(v[0]) + ".." + std::to_string(v[1]) + " Y " + std::to_string(v[2]) + ".." + std::to_string(v[3]));
            return true;
        }
    }
    std::set<std::string> row_logged;
    void StepRowScan() {
        if (!row_scanning)
            return;
        const auto start = Clock::now();
        const s32 total = ue.Count();
        std::vector<u64> objs;
        while (row_idx < total) {
            if (Us(start) > kSweepBudgetUs)
                return;
            const s32 chunk_end = (row_idx / 65536 + 1) * 65536 - 1;
            const s32 first = std::min({row_idx + 2047, chunk_end, total - 1});
            ue.ObjectsDown(first, first - row_idx + 1, objs);
            row_idx = first + 1;
            for (u64 o : objs) {
                const u64 cls = o ? ue.Class(o) : 0;
                if (!cls || (row_cls ? cls != row_cls : Info(cls).name != "GDSMapMinimap"))
                    continue;
                const std::string n = ue.ObjectName(o);
                if (n.rfind("Default__", 0) == 0 || n.rfind(row_area, 0) != 0)
                    continue;
                row_scanning = false;
                row_cls = cls;
                RowWhy(row_area, "sheet " + n);
                if (!ReadMinimapRow(o, cls, row_area))
                    row_cache[row_area] = {false, {}, Clock::now()};
                return;
            }
        }
        row_scanning = false;
        row_cache[row_area] = {false, {}, Clock::now()};
        RowWhy(row_area, "no GDSMapMinimap sheet");
    }
    std::string map_title;
    Clock::time_point mpc_at{};
    double rtmp[3]{};
    bool hud_log{};
    // ---- the HUD minimap's icons (rpg02_01_icon1_* : WB_MinimapIconWidget : MiniMapIconWidget) -------------------------
    // Every icon the HUD draws is one of these widgets: m_trans.Translation is its world position, m_iconId the picture
    // ("ICON_MAP160000" -> tex_icon_map_mui160000), m_iconScale its size (x 32 px), Visibility / m_visibleFlags bit 0 whether
    // the HUD shows it right now (in range, or clamped to the rim for the "outside" kinds).
    struct IconProps {
        s64 vis{-1}, flags{-1}, icon{-1}, id{-1}, scale{-1}, prio{-1}, trans{-1}, sub{-1}, type{-1}, basic{-1};
        bool trans_d{}, scale_d{};
    };
    struct IconRef {
        u64 obj, cls;
    };
    struct IconOut {
        double x, y, scale;
        int prio;
        std::string digits;
        u64 obj{};
    };
    std::vector<IconRef> icon_live;
    std::map<std::pair<u64, u32>, IconProps> icon_props; // per class identity (address + name index), like Prop()
    Clock::time_point icon_resweep_at{};
    const IconProps& IconPropsOf(u64 cls) {
        const std::pair<u64, u32> key{cls, Info(cls).name_idx};
        auto it = icon_props.find(key);
        if (it != icon_props.end())
            return it->second;
        IconProps ip;
        ip.vis = Prop(cls, "Visibility").off;
        ip.flags = Prop(cls, "m_visibleFlags").off;
        ip.icon = Prop(cls, "m_iconId").off;
        ip.id = Prop(cls, "m_id").off;
        ip.prio = Prop(cls, "m_drawPriority").off;
        ip.sub = Prop(cls, "m_SubId").off;
        ip.basic = Prop(cls, "Icon_Basic").off;
        ip.type = Prop(cls, "m_iconType").off;
        const PropInfo& sc = Prop(cls, "m_iconScale");
        if (sc.off >= 0) {
            ip.scale = sc.off;
            ip.scale_d = ue.StructSize(ue.FieldStruct(sc.field)) >= 16;
        }
        const PropInfo& tr = Prop(cls, "m_trans");
        if (tr.off >= 0) {
            const u64 ts = ue.FieldStruct(tr.field);
            const PropInfo& tt = Prop(ts, "Translation");
            if (tt.off >= 0) {
                ip.trans = tr.off + tt.off;
                ip.trans_d = ue.StructSize(ue.FieldStruct(tt.field)) >= 24;
            }
        }
        return icon_props.emplace(key, ip).first->second;
    }
    std::vector<IconOut> icons_out;
    std::set<std::string> research_w_done;
    std::map<std::string, std::pair<IconOut, Clock::time_point>> icons_keep;
    int icons_prev[4]{};
    // the ring layer: quest and north marks drawn on the frame ring above the map (fli.rim.<group><i>), like the HUD's rim
    static constexpr int kRimCap[4] = {4, 5, 2, 2};
    int rim_prev[4]{};
    void ClearRim(const int* used = nullptr) {
        static constexpr const char* kG[4] = {"ics", "icn", "icl", "icx"};
        for (int g = 0; g < 4; ++g) {
            for (int j = used ? used[g] : 0; j < rim_prev[g]; ++j)
                I(std::string("fli.rim.") + kG[g] + std::to_string(j) + ".on", 0);
            rim_prev[g] = used ? used[g] : 0;
        }
    }
    std::string icons_sig, icons_all_sig;
    Clock::time_point icons_at{}, mm_lists_at{}, mm_live_at{};
    u64 mm_top{}, mm_top_cls{};
    std::string huge_tiles_logged;
    Clock::time_point mpc_dump_at{};
    bool mpc_defaults_logged{};
    static constexpr const char* kPartyMarker[3] = {"110000", "110000", "110000"}; // the game's own map dots (module:fli:art:marker:<id>)
    // Several MenuTop_RPG_MiniMap_C instances can exist (unused ones too): keep the one that has the live material and icon list
    Clock::time_point mm_pick_at{};
    void PickMiniMap() {
        u64 best{}, bcls{};
        int bscore = -1;
        for (u64 o : map_objs) {
            if (!Live(o))
                continue;
            const u64 cls = ue.Class(o);
            if (Info(cls).name != "MenuTop_RPG_MiniMap_C")
                continue;
            int score = Ptr(o, "minimapMatDynamic") ? 2 : 0;
            std::vector<u64> v;
            PtrList(o, "m_iconList", 4, v);
            score += v.empty() ? 0 : 1;
            if (o == mm_top && Live(mm_top))
                score += 1; // stay on the current one when equal
            if (score >= bscore)
                best = o, bcls = cls, bscore = score;
        }
        if (!best) { // not in the sweep: the minimap is the outer of its icon widgets' tree
            for (std::size_t i = 0; i < icon_live.size() && i < 24 && !best; ++i) {
                u64 o = icon_live[i].obj;
                for (int d = 0; d < 5 && o && !best; ++d) {
                    o = ue.Outer(o);
                    if (o && Info(ue.Class(o)).name == "MenuTop_RPG_MiniMap_C" && Live(o))
                        best = o, bcls = ue.Class(o);
                }
            }
        }
        if (best && best != mm_top) {
            Log("minimap widget 0x" + Hex(best) + " (score " + std::to_string(bscore) + ")");
            mm_top = best, mm_top_cls = bcls;
        }
    }
    // The HUD makes icon widgets as the player moves, between our object sweeps: take the live ones from the minimap's own
    // m_iconList (MenuTop_RPG_MiniMap_C) about once a second, on top of what the last sweep found.
    void RefreshIconsFromMinimap() {
        if (Clock::now() - mm_live_at < std::chrono::seconds(1))
            return;
        mm_live_at = Clock::now();
        if (!mm_top || ue.Class(mm_top) != mm_top_cls || !Live(mm_top)) { // not seen by the sweep: climb from an icon widget (icon -> WidgetTree -> minimap)
            mm_top = 0;
            for (std::size_t i = 0; i < icon_live.size() && i < 24 && !mm_top; ++i) {
                u64 o = icon_live[i].obj;
                for (int d = 0; d < 5 && o && !mm_top; ++d) {
                    o = ue.Outer(o);
                    if (o && Info(ue.Class(o)).name == "MenuTop_RPG_MiniMap_C" && Live(o))
                        mm_top = o, mm_top_cls = ue.Class(o);
                }
            }
            if (!mm_top)
                return;
        }
        std::set<u64> have;
        for (const IconRef& r : icon_live)
            have.insert(r.obj);
        {
            std::vector<u64> v;
            PtrList(mm_top, "m_iconList", 400, v);
            if (v.empty()) // another (unused) instance of the class: find the live one through the icons next time
                mm_top = 0;
            for (u64 o : v) {
                if (!o || have.count(o) || !Live(o))
                    continue;
                const u64 c = ue.Class(o);
                if (c && Info(c).name.rfind("rpg02_01_icon1_", 0) == 0) {
                    icon_live.push_back({o, c});
                    have.insert(o);
                }
            }
        }
    }
    // ---- research: huge maps (Ginormosia) have no GDSMapMinimap row; learn how the HUD maps world -> picture ------------------
    std::set<std::string> huge_done;
    std::map<std::string, int> huge_widget_n;
    Clock::time_point huge_at{};
    std::string TexInfo(u64 o) { // " WxH fmt N" read from the FTexturePlatformData pointer somewhere in the object, "" if none
        std::vector<u8> buf(0x400);
        if (!ue.Read(o, buf.data(), buf.size()))
            return "";
        for (std::size_t i = 0x30; i + 8 <= buf.size(); i += 8) {
            u64 p;
            std::memcpy(&p, &buf[i], 8);
            s32 pd[8]{};
            if (p < 0x10000 || !ue.Read(p, pd, sizeof pd) || pd[0] < 16 || pd[0] > 16384 || pd[1] < 16 || pd[1] > 16384 || pd[3] < 0 || pd[3] > 120)
                continue;
            return " " + std::to_string(pd[0]) + "x" + std::to_string(pd[1]) + " fmt " + std::to_string(pd[3]);
        }
        return "";
    }
    void HugeValues(const std::string& head, u64 o) {
        const u64 cls = ue.Class(o);
        const bool ws = widget_stop;
        const s32 ac = arr_cap;
        obj_vals = true, arr_cap = 32;
        Line line{*this, head + " " + ue.ObjectName(o) + "(" + Info(cls).name + "):"};
        ValuesOf(line, "", o, cls, 0);
        line.Flush();
        obj_vals = false, arr_cap = ac, widget_stop = ws;
    }
    void ResearchHugeMap(const std::string& area) {
        if (Clock::now() - huge_at < std::chrono::seconds(10))
            return;
        huge_at = Clock::now();
        // 1. the HUD minimap widget and its material(s): every value, every Scalar/Vector/Texture parameter by name
        u64 top = 0;
        for (const auto& [cls, t] : tally)
            if (t.first && Info(cls).name == "MenuTop_RPG_MiniMap_C")
                top = t.first;
        if (!top)
            top = mm_top;
        if (!top)
            LogR("hugew " + area + ": no MenuTop_RPG_MiniMap_C found");
        else if (huge_widget_n[area]++ < 12) {
            widget_stop = true;
            HugeValues("hugew widget", top);
            widget_stop = false;
            std::set<u64> mids;
            std::vector<u64> fl;
            FliUe::Reflection::FieldInfo fi;
            u64 c = ue.Class(top);
            for (int d = 0; c && d < 32; ++d, c = ue.Super(c)) {
                if (ue.ObjectName(c) == "UserWidget")
                    break;
                ue.Fields(c, fl);
                for (u64 f : fl) {
                    u64 o{};
                    if (!ue.Field(f, fi) || fi.type != "ObjectProperty" || !ue.Get(top + fi.offset, o) || !o || !PlausibleObject(o))
                        continue;
                    u64 m = o;
                    if (Prop(ue.Class(o), "TextureParameterValues").off < 0) // not a material: maybe an image whose brush holds one
                        m = BrushObj(o);
                    if (m && PlausibleObject(m) && Prop(ue.Class(m), "TextureParameterValues").off >= 0 && mids.insert(m).second && mids.size() <= 6) {
                        LogR("hugew mat from " + fi.name + " 0x" + Hex(m) + " " + ue.ObjectName(m));
                        HugeValues("hugew mid", m);
                        const PropInfo& pa = Prop(ue.Class(m), "TextureParameterValues");
                        const auto [st, es] = ue.ArrayStruct(ue.Class(m), "TextureParameterValues");
                        u64 data{};
                        s32 num{};
                        ue.Get(m + static_cast<u64>(pa.off), data), ue.Get(m + static_cast<u64>(pa.off) + 8, num);
                        const PropInfo& pv = st ? Prop(st, "ParameterValue") : pa;
                        for (s32 i = 0; st && es && data && num > 0 && num <= 16 && pv.off >= 0 && i < num; ++i) {
                            u64 t{};
                            if (!ue.Get(data + u64{es} * i + static_cast<u64>(pv.off), t) || !t || !PlausibleObject(t))
                                continue;
                            LogR("hugew tex[" + std::to_string(i) + "] " + ue.ObjectName(t) + " " + Info(ue.Class(t)).name + TexInfo(t));
                            if (Info(ue.Class(t)).name != "Texture2D")
                                HugeValues("hugew rt", t);
                        }
                    }
                }
            }
            LogR("hugew mats " + std::to_string(mids.size()));
        }
        if (!huge_done.insert(area).second)
            return;
        // 2. datatables about maps, and the huge-map / Map_200000 rows
        auto has = [](const std::string& low, std::initializer_list<const char*> ws) {
            for (const char* w : ws)
                if (low.find(w) != std::string::npos)
                    return true;
            return false;
        };
        int shown = 0;
        for (u64 o : datatables) {
            const std::string n = ue.ObjectName(o);
            if (!has(Lower(n), {"map", "minimap", "huge", "area", "world"}) || shown >= 60)
                continue;
            const u64 rs = Ptr(o, "RowStruct");
            u32 num{};
            s64 mo = -1;
            for (u32 off = 0x28; off < 0x120; off += 8)
                if (LooksLikeMap(o + off, num)) {
                    mo = off;
                    break;
                }
            ++shown;
            LogR("hugedt " + n + " rowstruct " + (rs ? ue.ObjectName(rs) : "?") + " rows " + (mo < 0 ? "?" : std::to_string(num)));
            u64 data{};
            if (mo < 0 || !rs || !ue.Get(o + static_cast<u64>(mo), data))
                continue;
            int rows = 0;
            for (u32 i = 0; i < num && i < 6000 && rows < 8; ++i) {
                u64 key{}, row{};
                if (!ue.Get(data + 24ull * i, key) || !ue.Get(data + 24ull * i + 8, row) || !row)
                    continue;
                const std::string rn = RawName(key);
                if (rn.rfind("Map_200000", 0) != 0 && Lower(rn).find("hugemap") == std::string::npos)
                    continue;
                ++rows;
                Line l{*this, "hugedt " + n + " row " + rn + ":"};
                ValuesOf(l, "", row, rs, 0);
                l.Flush();
            }
        }
        LogR("hugedt listed " + std::to_string(shown) + " of " + std::to_string(datatables.size()));
        // 3. textures
        std::map<std::string, int> counts;
        int tn = 0;
        for (u64 o : tex_objs) {
            const std::string on = ue.ObjectName(o), low = Lower(on);
            if (!has(low, {"hugemap", "minimap", "uimap", "map_2000"}))
                continue;
            ++counts[Info(ue.Class(o)).name];
            if (tn++ < 80)
                LogR("hugetex " + on + " " + Info(ue.Class(o)).name + TexInfo(o));
        }
        std::string cs;
        for (const auto& [k, v] : counts)
            cs += k + "=" + std::to_string(v) + " ";
        LogR("hugetex total " + std::to_string(tn) + " of " + std::to_string(tex_objs.size()) + " " + cs);
    }
    // research (<files>/fli-hudpos): what the HUD minimap widgets really hold, to find the icons the HUD draws that no m_iconId widget explains
    // (house / extra rocks / bubbles): the pool arrays vs our sweep, the icon parents' child counts, and the layer's QuestItems.
    void ResearchMinimapLists() {
        if (Clock::now() - mm_lists_at < std::chrono::seconds(10))
            return;
        mm_lists_at = Clock::now();
        std::set<u64> live;
        for (const IconRef& r : icon_live)
            live.insert(r.obj);
        for (const auto& [cls, t] : tally) {
            const std::string& cn = Info(cls).name;
            if (!t.first || (cn != "MenuTop_RPG_MiniMap_C" && cn != "MenuLayer_RPG_MiniMap_C"))
                continue;
            std::string out = "mmlists " + cn + " " + ue.ObjectName(t.first) + ":";
            for (const char* arr : {"m_iconList", "m_icons", "QuestItems"}) {
                std::vector<u64> v;
                PtrList(t.first, arr, 200, v);
                int missing = 0;
                std::map<std::string, int> hist;
                for (u64 o : v) {
                    ++hist[Info(ue.Class(o)).name];
                    missing += live.count(o) ? 0 : 1;
                }
                out += std::string(" ") + arr + "=" + std::to_string(v.size()) + "(not in sweep " + std::to_string(missing) + ")";
                for (const auto& [n, c] : hist)
                    out += " " + n + "x" + std::to_string(c);
            }
            for (const char* par : {"m_iconParent", "m_outsideIconParent", "Icons_RetainerBox", "Icons_Outside"}) {
                const u64 pw = Ptr(t.first, par);
                if (!pw)
                    continue;
                std::vector<u64> sl;
                PtrList(pw, "Slots", 300, sl);
                int vis_n = 0;
                std::map<std::string, int> hist;
                for (u64 sx : sl) {
                    const u64 c = Ptr(sx, "Content");
                    if (!c)
                        continue;
                    ++hist[Info(ue.Class(c)).name];
                    u8 v{};
                    const PropInfo& pv = Prop(widget_cls_of(ue.Class(c)), "Visibility");
                    if (pv.off >= 0 && ue.Get(c + static_cast<u64>(pv.off), v) && v != 1 && v != 2)
                        ++vis_n;
                }
                out += std::string(" ") + par + ".children=" + std::to_string(sl.size()) + " notCollapsed=" + std::to_string(vis_n);
                for (const auto& [n, c] : hist)
                    out += " " + n + "x" + std::to_string(c);
            }
            Log(out);
        }
        // the picture widgets under any widget with a not-collapsed icon: a bubble / house may be a child image, not the icon itself
        int n = 0;
        for (const IconRef& r : icon_live) {
            const IconProps& ip = IconPropsOf(r.cls);
            u8 vis{}, flags{};
            if (ip.vis < 0 || ip.flags < 0 || !ue.Get(r.obj + static_cast<u64>(ip.vis), vis) || !ue.Get(r.obj + static_cast<u64>(ip.flags), flags))
                continue;
            if (vis == 1 || vis == 2 || !(flags & 1) || n++ >= 24)
                continue;
            std::string line = "mmkids " + Info(r.cls).name + " 0x" + Hex(r.obj) + ":";
            for (const char* g : {"Group_Icon", "Icon_Basic", "Icon_Pin", "Icon", "Arrow_Pin", "ActiveEvent"}) {
                const u64 w = Ptr(r.obj, g);
                if (!w)
                    continue;
                u8 v{};
                const PropInfo& pv = Prop(widget_cls_of(ue.Class(w)), "Visibility");
                if (pv.off >= 0)
                    ue.Get(w + static_cast<u64>(pv.off), v);
                line += std::string(" ") + g + "(" + Info(ue.Class(w)).name + " v" + std::to_string(v) + ")";
                std::vector<u64> sl;
                PtrList(w, "Slots", 16, sl);
                for (u64 sx : sl) {
                    const u64 c = Ptr(sx, "Content");
                    if (!c)
                        continue;
                    u8 cv{};
                    const PropInfo& pc = Prop(widget_cls_of(ue.Class(c)), "Visibility");
                    if (pc.off >= 0)
                        ue.Get(c + static_cast<u64>(pc.off), cv);
                    line += " [" + ue.ObjectName(c) + " " + Info(ue.Class(c)).name + " v" + std::to_string(cv) + " " + MidTex(BrushObj(c)) + "]";
                }
                line += ";";
            }
            Log(line);
        }
    }
    // The icons the HUD shows right now (world positions), throttled; resweeps when the widgets were replaced.
    const std::vector<IconOut>& HudIcons() {
        if (Clock::now() - icons_at < std::chrono::milliseconds(150))
            return icons_out;
        icons_at = Clock::now();
        icons_out.clear();
        RefreshIconsFromMinimap();
        int alive = 0;
        std::string all_sig;
        for (const IconRef& r : icon_live) {
            if (ue.Class(r.obj) != r.cls || !Live(r.obj))
                continue;
            ++alive;
            const IconProps& ip = IconPropsOf(r.cls);
            if (ip.vis < 0 || ip.flags < 0 || ip.icon < 0 || ip.trans < 0)
                continue;
            u8 vis{}, flags{};
            ue.Get(r.obj + static_cast<u64>(ip.vis), vis);
            ue.Get(r.obj + static_cast<u64>(ip.flags), flags);
            u32 nm{};
            ue.Get(r.obj + static_cast<u64>(ip.icon), nm);
            const std::string icon = ue.Name(nm);
            if (FLI_RESEARCH && hud_log && icon != "None") { // research: every picture widget with its live state, shown or not (the "w" lines above only show the first sight)
                std::string idn = "?";
                u32 n9{};
                if (ip.id >= 0 && ue.Get(r.obj + static_cast<u64>(ip.id), n9))
                    idn = ue.Name(n9);
                double l2[3]{};
                if (ip.trans_d) {
                    ue.Read(r.obj + static_cast<u64>(ip.trans), l2, sizeof l2);
                } else {
                    float f2[3]{};
                    if (ue.Read(r.obj + static_cast<u64>(ip.trans), f2, sizeof f2))
                        l2[0] = f2[0], l2[1] = f2[1];
                }
                all_sig += " " + icon.substr(icon.size() > 6 ? icon.size() - 6 : 0) + ":" + idn.substr(0, 24) + "/v" + std::to_string(vis) + "f" + std::to_string(flags) + "@" +
                           std::to_string(static_cast<int>(l2[0])) + "," + std::to_string(static_cast<int>(l2[1]));
            }
            if (FLI_RESEARCH && hud_log && (icon != "None" || (vis != 1 && vis != 2 && (flags & 1)) || Info(r.cls).name.find("simple") == std::string::npos)) { // research: every widget with a picture, shown or not
                u32 n2{}, n3{};
                u8 ty{};
                if (ip.id >= 0)
                    ue.Get(r.obj + static_cast<u64>(ip.id), n2);
                if (ip.sub >= 0)
                    ue.Get(r.obj + static_cast<u64>(ip.sub), n3);
                if (ip.type >= 0)
                    ue.Get(r.obj + static_cast<u64>(ip.type), ty);
                float lf[3]{};
                double ld[3]{};
                if (ip.trans_d)
                    ue.Read(r.obj + static_cast<u64>(ip.trans), ld, sizeof ld);
                else if (ue.Read(r.obj + static_cast<u64>(ip.trans), lf, sizeof lf))
                    ld[0] = lf[0], ld[1] = lf[1];
                char b[500];
                std::string tx = "-";
                {
                    for (const char* nmx : {"Icon_Basic", "Icon_Pin", "Icon", "Arrow_Pin", "ActiveEvent"}) {
                        const PropInfo& pb = Prop(r.cls, nmx);
                        u64 img{};
                        if (pb.off >= 0 && ue.Get(r.obj + static_cast<u64>(pb.off), img) && img && PlausibleObject(img)) {
                            u8 iv{};
                            const PropInfo& pvv = Prop(widget_cls_of(ue.Class(img)), "Visibility");
                            if (pvv.off >= 0)
                                ue.Get(img + static_cast<u64>(pvv.off), iv);
                            tx += std::string(nmx) + "(v" + std::to_string(iv) + ")=" + MidTex(BrushObj(img)) + ";";
                        }
                    }
                }
                std::snprintf(b, sizeof b, "w %s %s id=%.30s sub=%s ty=%d vis=%d fl=%d tex=%s", Info(r.cls).name.c_str(), icon.c_str(), ue.Name(n2).c_str(),
                              ue.Name(n3).c_str(), ty, vis, flags, tx.c_str());
                if (research_w_done.insert(std::string(b) + (Info(r.cls).name.find("simple") == std::string::npos ? std::to_string(r.obj) : std::string())).second) {
                    char c[560];
                    std::snprintf(c, sizeof c, "%s @%d,%d", b, static_cast<int>(ld[0]), static_cast<int>(ld[1]));
                    Log(c);
                }
            }
            if (vis == 1 || vis == 2 || !(flags & 1))
                continue;
            if (icon.size() != 14 || icon.rfind("ICON_MAP", 0) != 0)
                continue;
            std::string id;
            if (ip.id >= 0 && ue.Get(r.obj + static_cast<u64>(ip.id), nm))
                id = ue.Name(nm);
            if (id == "None" || (id == "PartyChr" && icon == "ICON_MAP000000")) // the player's arrow is drawn separately; allies (110000) stay
                continue;
            std::string digits = icon.substr(8);
            if (ip.basic >= 0 && Info(r.cls).name.find("suddenly_event") == std::string::npos) { // the picture the widget really draws (its material's texture) can differ from m_iconId, e.g. the quest "!"
                u64 img{};
                if (ue.Get(r.obj + static_cast<u64>(ip.basic), img) && img && PlausibleObject(img)) {
                    const std::string t = MidTex(BrushObj(img));
                    const auto at = t.find("tex_icon_map_mui");
                    if (at != std::string::npos && t.size() >= at + 22 && std::isdigit(static_cast<unsigned char>(t[at + 16])) &&
                        std::isdigit(static_cast<unsigned char>(t[at + 21])))
                        digits = t.substr(at + 16, 6);
                }
            }
            double loc[3]{};
            if (ip.trans_d) {
                if (!ue.Read(r.obj + static_cast<u64>(ip.trans), loc, sizeof loc))
                    continue;
            } else {
                float f[3]{};
                if (!ue.Read(r.obj + static_cast<u64>(ip.trans), f, sizeof f))
                    continue;
                for (int i = 0; i < 3; ++i)
                    loc[i] = f[i];
            }
            if (!std::isfinite(loc[0]) || !std::isfinite(loc[1]))
                continue;
            double scale = 1;
            if (ip.scale >= 0) {
                if (ip.scale_d) {
                    double d{};
                    if (ue.Get(r.obj + static_cast<u64>(ip.scale), d) && std::isfinite(d) && d > 0)
                        scale = d;
                } else {
                    float f{};
                    if (ue.Get(r.obj + static_cast<u64>(ip.scale), f) && std::isfinite(f) && f > 0)
                        scale = f;
                }
            }
            u8 prio{};
            if (ip.prio >= 0)
                ue.Get(r.obj + static_cast<u64>(ip.prio), prio);
            icons_out.push_back({loc[0], loc[1], scale, prio, digits, r.obj});
        }
        {   // the HUD hands its icon widgets around between frames: keep a fixed icon for a moment after its widget goes (no flicker)
            const auto now = Clock::now();
            std::set<std::string> cur;
            for (const IconOut& ic : icons_out) {
                const std::string k = ic.digits + "@" + std::to_string(ic.obj); // per widget: a moving NPC's bubble leaves no copies behind
                cur.insert(k);
                icons_keep[k] = {ic, now};
            }
            for (auto it = icons_keep.begin(); it != icons_keep.end();) {
                if (cur.count(it->first)) {
                    ++it;
                } else if (now - it->second.second > std::chrono::milliseconds(700) || it->second.first.digits == "010000") {
                    it = icons_keep.erase(it);
                } else {
                    icons_out.push_back(it->second.first);
                    ++it;
                }
            }
        }
        std::stable_sort(icons_out.begin(), icons_out.end(), [](const IconOut& a, const IconOut& b) { return a.prio < b.prio; });
        if (FLI_RESEARCH && hud_log) { // research: <files>/fli-hudpos present
            std::string sig = "icons live " + std::to_string(icon_live.size()) + " alive " + std::to_string(alive) + " shown " + std::to_string(icons_out.size()) + ":";
            for (const IconOut& ic : icons_out)
                sig += " " + ic.digits + "@" + std::to_string(static_cast<int>(ic.x)) + "," + std::to_string(static_cast<int>(ic.y));
            if (sig != icons_sig) {
                icons_sig = sig;
                Log(sig);
            }
        }
        if (FLI_RESEARCH && hud_log) {
            if (all_sig != icons_all_sig) {
                icons_all_sig = all_sig;
                Log("icons all:" + all_sig);
            }
            ResearchMinimapLists();
        }
        if (pawn && !sweeping && Clock::now() >= icon_resweep_at) { // the HUD creates icon widgets as the player moves: look again every few seconds
            icon_resweep_at = Clock::now() + std::chrono::seconds(icon_live.empty() || alive == 0 ? 5 : 8);
            StartSweep();
        }
        return icons_out;
    }
    // ---- the world map tab (fli.wmap.*): the whole area picture north-up, every HUD icon at its picture position ------------------------
    // Normal areas: the full minimap texture (the picture is the whole texture, so the view rect is the whole 0..kSide box). Huge areas
    // (Ginormosia): the 2x2-tile composite of the minimap window, view rect = the composite. Positions use the minimap's own transform.
    struct WmCtx {
        bool known{}, huge{}, usable{};
        FliMap::Xf xf;
        std::string base;
        int st{};
    } wm;
    std::vector<IconOut> wm_icons;
    int wm_prev[4]{};
    std::string wm_sig, wm_why, wm_cnt, mm_dbg;
    int mm_dbg_n{};
    int wm_cnt_logs{};
    void PublishWorldMap(bool have_pos, double px, double py, double pyaw, const Member* members) {
        const bool ok = wm.known && have_pos && wm.st == 1;
        const bool want = wm.known && have_pos && wm.st != 2;
        constexpr double side = FliMap::kSide;
        auto pic = [&](double x, double y, double& mx, double& my) {
            double u, v;
            wm.xf.Apply(x, y, u, v);
            mx = u * side;
            my = (1.0 - v) * side;
        };
        double mx = 0, my = 0;
        if (wm.known && have_pos)
            pic(px, py, mx, my);
        struct Dot {
            double x, y;
            std::string src;
            int g;
        };
        std::vector<Dot> dots;
        double pq[3][2]{};
        bool pon[3]{};
        if (ok) {
            constexpr int kCap[4] = {24, 24, 8, 6};
            int used[4] = {0, 0, 0, 0};
            for (const IconOut& ic : wm_icons) {
                if (ic.digits == "110000") // allies: drawn from their own positions below
                    continue;
                const int g = ic.scale < 0.9 ? 0 : ic.scale < 1.2 ? 1 : ic.scale < 1.8 ? 2 : 3;
                if (used[g] >= kCap[g])
                    continue;
                double qx, qy;
                pic(ic.x, ic.y, qx, qy);
                if (qx < -side * 0.05 || qx > side * 1.05 || qy < -side * 0.05 || qy > side * 1.05)
                    continue;
                ++used[g];
                dots.push_back({qx, qy, ic.digits.rfind("710", 0) == 0 ? std::string("module:fli:art:hmarker:050000") : "module:fli:art:marker:" + ic.digits, g});
            }
            for (int i = 0; i < 3; ++i)
                if (members[i].present && members[i].pos) {
                    pic(members[i].x, members[i].y, pq[i][0], pq[i][1]);
                    pon[i] = true;
                }
        }
        // skip when nothing changed (positions to half a picture pixel)
        std::string sig = std::to_string(ok) + std::to_string(want) + wm.base + "|" + std::to_string(std::llround(mx * 2)) + "," + std::to_string(std::llround(my * 2)) + "," +
                          std::to_string(std::llround(pyaw));
        for (const Dot& d : dots)
            sig += ";" + std::to_string(d.g) + ":" + std::to_string(std::llround(d.x * 2)) + "," + std::to_string(std::llround(d.y * 2)) + d.src;
        for (int i = 0; i < 3; ++i)
            sig += pon[i] ? ";p" + std::to_string(std::llround(pq[i][0] * 2)) + "," + std::to_string(std::llround(pq[i][1] * 2)) : ";-";
        T("fli.wmap.base", wm.known ? wm.base : std::string{});
        I("fli.wmap.ok", ok);
        I("fli.wmap.want", want);
        F("fli.wmap.px", mx);
        F("fli.wmap.py", my);
        F("fli.wmap.yaw", std::fmod(std::fmod(pyaw + kMapYawOffsetDeg, 360.0) + 360.0, 360.0));
        F("fli.wmap.vx0", 0);
        F("fli.wmap.vy0", 0);
        F("fli.wmap.vx1", side);
        F("fli.wmap.vy1", side);
        {
            const std::string why = "usable " + std::to_string(wm.usable) + " known " + std::to_string(wm.known) + " have_pos " + std::to_string(have_pos) + " huge " +
                                    std::to_string(wm.huge) + " status " + std::to_string(wm.st) + " -> ok " + std::to_string(ok) + " want " + std::to_string(want) + " base '" + wm.base + "'";
            if (why != wm_why) {
                wm_why = why;
                LogR("wmap " + why);
            }
        }
        {
            const std::string cs = std::to_string(wm_icons.size()) + "/" + std::to_string(dots.size());
            if (cs != wm_cnt && wm_cnt_logs < 40) {
                wm_cnt = cs;
                ++wm_cnt_logs;
                LogR("wmap icons from HUD/placed " + cs + " ok " + std::to_string(ok));
                std::string dd;
                {
                    int cnt[4] = {0, 0, 0, 0};
                    int n = 0;
                    static constexpr const char* kG[4] = {"ics", "icn", "icl", "icx"};
                    for (const Dot& d : dots) {
                        const std::string pk = std::string("fli.wmap.") + kG[d.g] + std::to_string(cnt[d.g]++) + ".";
                        if (n++ < 6)
                            dd += " " + pk + "x=" + std::to_string(static_cast<int>(d.x)) + " y=" + std::to_string(static_cast<int>(d.y)) + " src=" + d.src + ";";
                    }
                }
                LogR("wmap dots (first 6):" + dd + " view " + std::to_string(0) + ".." + std::to_string(static_cast<int>(side)) + " px " + std::to_string(static_cast<int>(mx)) + " py " + std::to_string(static_cast<int>(my)));
                LogR("wmap minimap dots for comparison (first 6):" + mm_dbg);
            }
        }
        static constexpr const char* kGroup[4] = {"ics", "icn", "icl", "icx"};
        int used[4] = {0, 0, 0, 0};
        for (const Dot& d : dots) {
            const std::string p = std::string("fli.wmap.") + kGroup[d.g] + std::to_string(used[d.g]++) + ".";
            F(p + "x", d.x);
            F(p + "y", d.y);
            T(p + "src", d.src);
        }
        constexpr int kCap[4] = {24, 24, 8, 6};
        for (int g = 0; g < 4; ++g) {
            for (int j = used[g]; j < kCap[g] && j < wm_prev[g]; ++j)
                T(std::string("fli.wmap.") + kGroup[g] + std::to_string(j) + ".src", std::string{});
            wm_prev[g] = used[g];
        }
        for (int i = 0; i < 3; ++i) {
            const std::string p = "fli.wmap.party" + std::to_string(i) + ".";
            F(p + "x", pq[i][0]);
            F(p + "y", pq[i][1]);
            T(p + "src", pon[i] ? std::string("module:fli:art:marker:") + kPartyMarker[i] : std::string{});
        }
    }
    void PublishMap(const std::string& area_now, bool have_pos, double px, double py, double pyaw, const Member* members) {
        FliMap::Xf xf;
        const bool usable = art && !area_now.empty() && area_now != "TitleLevel";
        wm = WmCtx{};
        wm_icons.clear();
        mm_dbg.clear();
        mm_dbg_n = 0;
        wm.usable = usable;
        if (usable && FLI_RESEARCH && !log_dir.empty() && Clock::now() - xf_poll > std::chrono::seconds(2)) {
            // calibration aids: <files>/fli-xf.txt = "u0 v0 dudx dudy dvdx dvdy" overrides the transform,
            // <files>/fli-tex.txt = a texture name under the area's Tex folder shown instead of the area art
            xf_poll = Clock::now();
            if (FILE* f = std::fopen((log_dir + "/fli-hudpos").c_str(), "r")) {
                hud_log = true;
                std::fclose(f);
            } else {
                hud_log = false;
            }
            if (FILE* f = std::fopen((log_dir + "/fli-xf.txt").c_str(), "r")) {
                FliMap::Xf t;
                xf_over = std::fscanf(f, "%lf %lf %lf %lf %lf %lf", &t.u0, &t.v0, &t.dudx, &t.dudy, &t.dvdx, &t.dvdy) == 6;
                if (xf_over)
                    xf_val = t;
                std::fclose(f);
            } else {
                xf_over = false;
            }
            if (FILE* f = std::fopen((log_dir + "/fli-huge.txt").c_str(), "r")) {
                double t[4];
                if (std::fscanf(f, "%lf %lf %lf %lf", &t[0], &t[1], &t[2], &t[3]) == 4 && t[0] > 1 && t[3] > 1)
                    huge_t = t[0], huge_cx = t[1], huge_cy = t[2], huge_r = t[3];
                std::fclose(f);
            }
            tex_over.clear();
            if (FILE* f = std::fopen((log_dir + "/fli-tex.txt").c_str(), "r")) {
                char b[160]{};
                if (std::fscanf(f, "%159s", b) == 1)
                    tex_over = b;
                std::fclose(f);
            }
        }
        // the area's bounds from its GDSMapMinimap sheet in the game files (read once with the texts): no race with the game
        // loading and freeing the sheet; the live sheet is only searched for when the files do not have the area
        int fb[4]{};
        const bool file_bounds = usable && TextsOk() && texts.MinimapBounds(area_now, fb);
        if (file_bounds && bounds_logged != area_now) {
            bounds_logged = area_now;
            Log("minimap bounds for " + area_now + " from the game files: X " + std::to_string(fb[0]) + ".." + std::to_string(fb[1]) + " Y " + std::to_string(fb[2]) + ".." +
                std::to_string(fb[3]));
        }
        if (usable && have_pos && sweep_done && !row_scanning && !file_bounds) {
            const auto it = row_cache.find(area_now);
            if (it == row_cache.end() || (!it->second.ok && Clock::now() - it->second.at > std::chrono::seconds(10)))
                StartRowScan(area_now);
        }
        bool known = false;
        // the live row (or the built-in table) is the fallback after the HUD's tiled window: a huge area (Ginormosia) also has a row,
        // but no single map texture, so the row must not win over its tiles
        bool row_known = false;
        FliMap::Xf row_xf{};
        if (usable && have_pos) {
            const auto it = row_cache.find(area_now);
            if (xf_over)
                xf = xf_val, known = true;
            else if (file_bounds) {
                // u = (maxY - Y) / (maxY - minY), v = (X - minX) / (maxX - minX): the same convention as the live rows
                xf = FliMap::Xf{};
                xf.u0 = static_cast<double>(fb[3]) / (fb[3] - fb[2]);
                xf.dudy = -1.0 / (fb[3] - fb[2]);
                xf.v0 = -static_cast<double>(fb[0]) / (fb[1] - fb[0]);
                xf.dvdx = 1.0 / (fb[1] - fb[0]);
                known = true;
            } else if (it != row_cache.end() && it->second.ok)
                row_xf = it->second.xf, row_known = true;
            else
                row_known = FliMap::Find(area_now, row_xf);
        }
        // no row: a huge open-world area whose HUD minimap material binds four 512x512 tiles of a 12x12 grid
        bool huge = false;
        std::string huge_arg;
        if (usable && have_pos && !known) {
            if (!mm_top || (!huge_win_ok && Clock::now() - mm_pick_at > std::chrono::seconds(1))) {
                mm_pick_at = Clock::now();
                PickMiniMap();
            }
            if (mm_top && !Live(mm_top))
                mm_top = mm_top_cls = 0;
            if (!mm_top)
                huge_win_ok = false;
            if (mm_top && Clock::now() - huge_read_at > std::chrono::milliseconds(200)) {
                huge_read_at = Clock::now();
                huge_win_ok = ReadHugeWindow(huge_win) && area_now == "Map_" + huge_win.area_id; // the window of another area is not this one's
                FliArt::SetHugeDumpDir(FLI_RESEARCH && hud_log ? log_dir : std::string{});
            }
            if (huge_win_ok && area_now == "Map_" + huge_win.area_id) {
                huge = known = true;
                huge_arg = huge_win.area_id + "_" + std::to_string(huge_win.lt);
                const double tt = huge_t, r0 = huge_win.lt / 12, c0 = huge_win.lt % 12;
                // picture (1024 = 2 tiles): u = ((cy + 6T - y)/T - c0) / 2 (screen right = world -Y), v = ((x - cx + 6T)/T - r0) / 2:
                // the same convention as the GDSMapMinimap rows (v grows with +X; the map widget's box is y-up, so v = 0 is the top row)
                xf.u0 = 0.5 * ((huge_cy + 6 * tt) / tt - c0);
                xf.dudx = 0;
                xf.dudy = -0.5 / tt;
                xf.v0 = 0.5 * ((6 * tt - huge_cx) / tt - r0);
                xf.dvdx = 0.5 / tt;
                xf.dvdy = 0;
                if (huge_logged != huge_arg) {
                    huge_logged = huge_arg;
                    Log("hugemap window " + huge_arg + " tt=" + std::to_string(tt) + " c=" + std::to_string(huge_cx) + "," + std::to_string(huge_cy) +
                        " r=" + std::to_string(huge_r) + " at " + std::to_string(px) + " " + std::to_string(py));
                }
            }
        }
        if (!known && row_known)
            xf = row_xf, known = true;
        map_kind = !known ? (usable ? "radar" : "none") : huge ? "huge" : file_bounds ? "file" : "row";
        const std::string key = area_now + (tex_over.empty() ? "" : "|" + tex_over);
        // the HUD minimap's own runtime-built picture (terrain, ponds and houses the player placed), read back from the GPU
        double cam_yaw = 0;
        const bool have_cam = have_pos && CameraYaw(cam_yaw);
        if (FLI_RESEARCH && hud_log && usable && have_pos && Clock::now() - mpc_at > std::chrono::milliseconds(700)) {
            // research: <files>/fli-hudpos present = log the player and camera yaw twice a second, dump the first readback
            mpc_at = Clock::now();
            char b[200];
            double c1 = 0;
            ReadVec(pc, "ControlRotation", rtmp);
            c1 = rtmp[1];
            std::snprintf(b, sizeof b, "hudpos %.1f %.1f yaw %.1f cam %.1f (%d) control %.1f orient %d", px, py, pyaw, cam_yaw, have_cam, c1, MinimapOrient());
            Log(b);
        }
        // Base Camp (Map_000100) is the player-built island: the only area with a runtime minimap render target
        const std::uint32_t rtk = rt && h && usable && have_pos && area_now == "Map_000100"
                                      ? (rt->Step(*h, true, hud_log ? log_dir.c_str() : nullptr), rt->Key())
                                      : 0;
        I("fli.map.rt", rtk != 0);
        T("fli.map.base", known ? (rtk ? "module:fli:craft:" + std::to_string(rtk) : huge ? "module:fli:huge:" + huge_arg : "module:fli:map:" + key) : std::string{});
        const int st = known ? (rtk ? 1 : huge ? FliArt::HugeStatus(huge_arg) : art->Status(key)) : 0;
        I("fli.map.ok", st == 1);
        I("fli.map.want", known && st != 2);
        wm.known = known, wm.huge = huge, wm.xf = xf, wm.st = st;
        wm.base = known ? (rtk ? "module:fli:craft:" + std::to_string(rtk) : huge ? "module:fli:huge:" + huge_arg : "module:fli:map:" + key) : std::string{};
        if (known && map_logged != area_now) {
            map_logged = area_now;
            Log("map transform known for " + area_now);
        }
        if (!known) {
            if (FLI_RESEARCH && hud_log && usable && have_pos) { // research: huge maps have no transform; log the HUD's own data and its icons anyway
                HudIcons();
                ResearchHugeMap(area_now);
                if (!world && Clock::now() - mpc_dump_at > std::chrono::seconds(3)) {
                    mpc_dump_at = Clock::now();
                    Log("hugempc no world pointer");
                }
                if (world && Clock::now() - mpc_dump_at > std::chrono::seconds(3)) { // the HUD's MiniMapParam values (non-reflected TMaps after Collection + World)
                    mpc_dump_at = Clock::now();
                    std::vector<u64> insts;
                    PtrList(world, "ParameterCollectionInstances", 64, insts);
                    if (!mpc_defaults_logged) {
                        std::string l = "hugempc list world 0x" + Hex(world) + " n=" + std::to_string(insts.size()) + ":";
                        for (u64 in : insts)
                        {
                            l += " " + ue.ObjectName(in) + "[";
                            const u64 wmm = mm_top ? Ptr(mm_top, "m_miniMapParam") : 0;
                            for (u64 o = 0x28; o < 0x300; o += 8) {
                                u64 v{};
                                ue.Get(in + o, v);
                                if (v && (v == wmm || v == world))
                                    l += Hex(o) + (v == world ? "=world," : "=MINIMAP,");
                            }
                            l += "]";
                        }
                        l += " want=" + (mm_top ? Hex(Ptr(mm_top, "m_miniMapParam")) : std::string("nomm"));
                        Log(l);
                    }
                    const u64 want = mm_top ? Ptr(mm_top, "m_miniMapParam") : 0;
                    for (u64 in : insts) {
                        u64 col{};
                        ue.Get(in + 0x28, col); // UObject header, then Collection (not reflected here), World (weak), the two TMaps
                        if (!col || (col != want && Lower(ue.ObjectName(col)).find("minimap") == std::string::npos))
                            continue;
                        struct { s64 off = 0x28; } pc_;
                        std::string out = "hugempc " + ue.ObjectName(col) + " at " + std::to_string(static_cast<int>(px)) + " " + std::to_string(static_cast<int>(py)) + ":";
                        for (int m = 0; m < 2 && pc_.off >= 0; ++m) { // scalar map (FName, float), then vector map (FName, FLinearColor)
                            const u64 map = in + static_cast<u64>(pc_.off) + 16 + static_cast<u64>(m) * 80;
                            u64 data{};
                            s32 num{};
                            ue.Get(map, data), ue.Get(map + 8, num);
                            const u64 es = m == 0 ? 20 : 32;
                            out += m == 0 ? " S" : " V";
                            out += std::to_string(num);
                            for (s32 i = 0; data && i < num && i < 24; ++i) {
                                u32 nm{};
                                float f[4]{};
                                ue.Get(data + es * i, nm);
                                ue.Read(data + es * i + 8, f, m == 0 ? 4 : 16);
                                char b[160];
                                if (m == 0)
                                    std::snprintf(b, sizeof b, " %s=%.3f", ue.Name(nm).c_str(), f[0]);
                                else
                                    std::snprintf(b, sizeof b, " %s=(%.3f %.3f %.3f %.3f)", ue.Name(nm).c_str(), f[0], f[1], f[2], f[3]);
                                out += b;
                            }
                        }
                        Log(out);
                        Raw("hugempc raw", in + static_cast<u64>(pc_.off), 0xC0);
                        if (!mpc_defaults_logged) { // the collection's declared parameters (names and defaults)
                            mpc_defaults_logged = true;
                            obj_vals = true;
                            Line line{*this, "hugempc decl " + ue.ObjectName(col) + ":"};
                            ValuesOf(line, "", col, ue.Class(col), 0);
                            line.Flush();
                            obj_vals = false;
                        }
                    }
                }
                if (mm_top) { // the four tiles the HUD material shows: log each change with the player's position
                    const u64 mid = Ptr(mm_top, "minimapMatDynamic");
                    const std::string tiles = mid ? MidTex(mid) : std::string("-");
                    if (tiles != huge_tiles_logged) {
                        huge_tiles_logged = tiles;
                        char b[120];
                        std::snprintf(b, sizeof b, "hugetiles at %.1f %.1f: ", px, py);
                        Log(b + tiles);
                    }
                }
            }
            ClearRim();
            return;
        }
        // view half-width in picture px: huge maps show `huge_r` world units to the rim (a tile is 512 px of 1024 over huge_t units)
        constexpr double side = FliMap::kSide;
        const double half = huge ? huge_r * 512.0 / huge_t : kMapViewHalf;
        auto pic = [&](double x, double y, double& mx, double& my) {
            double u, v;
            xf.Apply(x, y, u, v);
            mx = u * side;
            my = (1.0 - v) * side;
        };
        double mx, my;
        pic(px, py, mx, my);
        F("fli.map.px", mx);
        F("fli.map.py", my);
        F("fli.map.yaw", std::fmod(std::fmod(pyaw + kMapYawOffsetDeg, 360.0) + 360.0, 360.0));
        // camera-up: turn the view so the camera's forward is up (map up = world -X, right = -Y, so forward is at yaw + 180 clockwise)
        const double view_rot = have_cam && MinimapOrient() != 0 ? std::fmod(std::fmod(kMapRotSign * (cam_yaw + 180.0), 360.0) + 360.0, 360.0) : 0.0;
        F("fli.map.rot", view_rot);
        const double cx = std::clamp(mx, 0.0, side), cy = std::clamp(my, 0.0, side);
        F("fli.map.vx0", cx - half);
        F("fli.map.vx1", cx + half);
        F("fli.map.vy0", cy - half);
        F("fli.map.vy1", cy + half);
        for (int i = 0; i < 3; ++i) {
            const std::string p = "fli.map.party" + std::to_string(i) + ".";
            const Member& m = members[i];
            // the HUD draws allies itself (yellow ICON_MAP110000 "PartyChr" widgets, published with its other icons): no second dot
            const bool on = false;
            double qx = 0, qy = 0;
            if (on)
                pic(m.x, m.y, qx, qy);
            F(p + "x", qx);
            F(p + "y", qy);
            I(p + "on", on);
            T(p + "src", on ? std::string("module:fli:art:marker:") + kPartyMarker[i] : std::string{});
        }
        // the HUD's own minimap icons (houses, rocks, NPC and quest marks, guide pins, trail dots), by size class
        {
            constexpr int kGroupCap[4] = {24, 24, 8, 6};
            constexpr const char* kGroup[4] = {"ics", "icn", "icl", "icx"};
            int used[4] = {0, 0, 0, 0};
            int rim_used[4] = {0, 0, 0, 0};
            // a picture direction from the player -> the ring layer: offsets from the layer's top-left (centre + kRimR)
            const double th = kRimRotSign * view_rot * 3.14159265358979323846 / 180.0, cs = std::cos(th), sn = std::sin(th);
            auto rim = [&](int g, double dx, double dy, const std::string& src) {
                const double len = std::hypot(dx, dy);
                if (rim_used[g] >= kRimCap[g] || len <= 0)
                    return;
                const double ux = dx / len, uy = -dy / len; // the map's marker y runs up the screen; the layer's runs down
                const std::string p = std::string("fli.rim.") + kGroup[g] + std::to_string(rim_used[g]++) + ".";
                F(p + "x", kRimR + kRimR * (ux * cs - uy * sn));
                F(p + "y", kRimR + kRimR * (ux * sn + uy * cs));
                T(p + "src", src);
                I(p + "on", 1);
            };
            wm_icons = HudIcons();
            for (const IconOut& ic : wm_icons) {
                const int g = ic.scale < 0.9 ? 0 : ic.scale < 1.2 ? 1 : ic.scale < 1.8 ? 2 : 3;
                if (used[g] >= kGroupCap[g])
                    continue;
                double qx, qy;
                pic(ic.x, ic.y, qx, qy);
                const double dx = qx - mx, dy = qy - my, len = std::hypot(dx, dy);
                // the HUD pins quest marks (any distance) and nearby active quest areas (710xxx, the red badges) to its rim;
                // anything else past the rim is cut off by its circle
                const bool quest = ic.digits == "230000" || ic.digits == "040400";
                const bool area_mark = ic.digits.rfind("710", 0) == 0; // the HUD hides the far ones itself (Visibility 1)
                const bool pinned = quest || area_mark;
                if (!pinned && len > half * 0.97)
                    continue;
                // past the snap radius a pinned mark sits on our frame ring (the ring layer), as the HUD puts it on its rim
                if (pinned && len > half * kRimSnap) {
                    rim(g, dx, dy, ic.digits.rfind("710", 0) == 0 ? std::string("module:fli:art:hmarker:050000") : "module:fli:art:marker:" + ic.digits);
                    continue;
                }
                const std::string p = std::string("fli.map.") + kGroup[g] + std::to_string(used[g]++) + ".";
                F(p + "x", qx);
                F(p + "y", qy);
                // the HUD draws an active quest area (710xxx) as its red badge (tex_icon_hugemap_050000)
                T(p + "src", ic.digits.rfind("710", 0) == 0 ? std::string("module:fli:art:hmarker:050000") : "module:fli:art:marker:" + ic.digits);
                if (mm_dbg_n++ < 6)
                    mm_dbg += " " + p + "x=" + std::to_string(static_cast<int>(qx)) + " y=" + std::to_string(static_cast<int>(qy)) + " src=" + (ic.digits.rfind("710", 0) == 0 ? std::string("hmarker:050000") : "marker:" + ic.digits) + ";";
            }
            if (have_cam) // the HUD's "G" on the rim is its north mark: world +X, i.e. picture down (measured on the Duo: up put it opposite the HUD's)
                rim(1, 0.0, 1.0, "module:fli:art:marker:050000");
            ClearRim(rim_used);
            for (int g = 0; g < 4; ++g)
                for (int j = used[g]; j < kGroupCap[g] && j < icons_prev[g]; ++j)
                    T(std::string("fli.map.") + kGroup[g] + std::to_string(j) + ".src", std::string{});
            std::copy(used, used + 4, icons_prev);
        }
    }

    void Sample(const EdenDsmodHostApi& host) {
        h = &host;
        StartTexts(host);
        PollTexts();
        if (!build)
            build = BuildFromBytes(host.build_id);
        if (build == 2 && (slate_mw_off < 0 || slate_op_off < 0)) { // 2.2.0 (6E4502B822CB1204): every log found exactly these, no probe needed
            slate_mw_off = 0xF8;
            slate_op_off = 0x1CC;
        }
        Vals pv;
        std::string pname;
        std::string area_now;
        double px = 0, py = 0, pz = 0, pyaw = 0;
        bool have_pos = false;
        Member members[3];
        int count = 0;

        if (!attached) {
            ue.Attach(host, 0, 0);
            StepRoots();
        } else {
            StepSweep();
            StepChain();
            RunJobs();
            StepParty();
            StepRsx();
            if (pawn && !sweep_pawn && !sweeping && !r2_resweep && sweep_done) {
                // the title-screen sweep knows few of the game's classes: look again once the pawn exists
                r2_resweep = true;
                StartSweep();
            }
            if (sweep_done && !r2_queued && sc.resolved && pawn && sweep_pawn) {
                r2_queued = true;
                if (std::getenv("FLI_MAP_RESEARCH_AT_BOOT") != nullptr && FLI_RESEARCH)
                    QueueMapResearch();
            }
            if (FLI_RESEARCH && !log_dir.empty() && Clock::now() - dump_poll > std::chrono::seconds(2)) {
                dump_poll = Clock::now();
                const std::string f = log_dir + "/fli-dump";
                if (FILE* d = std::fopen(f.c_str(), "r")) {
                    std::fclose(d);
                    std::remove(f.c_str());
                    if (!sweeping) {
                        dump_req = true;
                        StartSweep();
                    }
                }
                if (FLI_RESEARCH) { // <files>/fli-rsx: run the quest / lives / party research pass now
                    const std::string rf = log_dir + "/fli-rsx";
                    if (FILE* rd = std::fopen(rf.c_str(), "r")) {
                        std::fclose(rd);
                        std::remove(rf.c_str());
                        rsx_force = true;
                    }
                }
            }
            RefreshStatus();
            pv = pv_cache;
            pname = pname_cache;
            if (pawn)
                have_pos = Position(pawn, px, py, pz, pyaw);
            if (world) {
                const u64 pkg = ue.Outer(world);
                std::string n = pkg ? ue.ObjectName(pkg) : std::string{};
                const auto slash = n.rfind('/');
                area_now = slash == std::string::npos ? n : n.substr(slash + 1);
                if (area_now.empty())
                    area_now = ue.ObjectName(world);
                if (area_now != area) {
                    area = area_now;
                    HideAreaChanged();
                    AreaChangedReset();
                    Log("area -> " + area + " (world " + ue.ObjectName(world) + ")");
                }
            }
            for (int i = 0; i < 3; ++i) {
                members[i] = members_cache[i];
                if (!members[i].present)
                    continue;
                ++count;
                double z, yaw;
                members[i].pos = party[i] && Live(party[i]) && Position(party[i], members[i].x, members[i].y, z, yaw);
            }
        }

        if (pawn && sc.resolved && !ready_logged) {
            ready_logged = true;
            char pb[160];
            std::snprintf(pb, sizeof pb, "ready pos x=%.1f y=%.1f z=%.1f yaw=%.1f area=%s", px, py, pz, pyaw, area_now.c_str());
            Log(pb);
            Log("READY");
        }
        if (ready_logged && !exp_logged && text_state.load() >= 2) {
            exp_logged = true;
            LogExp("player", pv);
            for (int i = 0; i < 3; ++i)
                if (members[i].present)
                    LogExp("party" + std::to_string(i), members[i].v);
        }
        if (have_pos && pos_logs < 600 && Clock::now() - pos_log_at > std::chrono::milliseconds(1500) &&
            (std::fabs(px - pos_lx) > 25 || std::fabs(py - pos_ly) > 25)) {
            pos_log_at = Clock::now();
            pos_lx = px, pos_ly = py;
            ++pos_logs;
            char pb[160];
            std::snprintf(pb, sizeof pb, "pos t=%lld x=%.1f y=%.1f z=%.1f yaw=%.1f area=%s", static_cast<long long>(std::time(nullptr)), px, py, pz,
                          pyaw, area_now.c_str());
            Log(pb);
        }
        StepHudHide();
        Publish(pv, pname, pawn != 0);
        PublishHide();
        if (attached) {
            StepLives();
            StepQuest();
        }
        PublishLives();
        PublishQuest();
        PublishEquip("player.");
        I("party.count", count);
        for (int i = 0; i < 3; ++i) {
            const std::string p = "party" + std::to_string(i) + ".";
            const Member& m = members[i];
            I(p + "present", m.present);
            T(p + "name", m.name);
            T(p + "life", m.life);
            T("fli.legend.party" + std::to_string(i) + ".src", m.present ? std::string("module:fli:art:marker:") + kPartyMarker[i] : std::string{});
            T(p + "chr", m.present ? FliArt::ChrKey(m.chr) : std::string{});
            T(p + "chr_small", m.present ? FliArt::ChrKey(m.chr, true) : std::string{});
            T(p + "life_art", m.present ? FliArt::LifeKey(m.life_id) : std::string{});
            const ExpInfo mx = ExpOf(m.v);
            I(p + "exp", R(m.v.v[EXP]));
            I(p + "exp_next", mx.next);
            I(p + "exp_pct", mx.pct);
            I(p + "level", R(m.v.v[LEVEL]));
            I(p + "hp", R(m.v.v[HP]));
            I(p + "hp_max", R(m.v.v[HPMAX]));
            I(p + "sp", R(m.v.v[SP]));
            I(p + "sp_max", R(m.v.v[SPMAX]));
            PublishEquip(p);
        }
        T("map.area", area_now);
        F("map.x", have_pos ? px : 0);
        F("map.y", have_pos ? py : 0);
        F("map.z", have_pos ? pz : 0);
        F("map.yaw_deg", have_pos ? std::fmod(std::fmod(pyaw + kYawOffsetDeg, 360.0) + 360.0, 360.0) : 0);
        I("radar.px", kRadarCentre);
        I("radar.py", kRadarCentre);
        for (int i = 0; i < 3; ++i) {
            const std::string p = "radar" + std::to_string(i) + ".";
            const Member& m = members[i];
            double sx = kRadarCentre, sy = kRadarCentre;
            bool on = false;
            if (m.present && m.pos && have_pos) {
                sx = Radar(m.x - px, kRadarXSign);
                sy = Radar(m.y - py, kRadarYSign);
                on = sx >= 0 && sx <= kRadarSize && sy >= 0 && sy <= kRadarSize;
                sx = std::clamp(sx, 0.0, double{kRadarSize});
                sy = std::clamp(sy, 0.0, double{kRadarSize});
            }
            I(p + "x", R(sx));
            I(p + "y", R(sy));
            I(p + "on", on);
        }
        StepRowScan();
        PublishMap(area_now, have_pos, px, py, pyaw, members);
        PublishWorldMap(have_pos, px, py, pyaw, members);
        StepHealth(have_pos);
        if (area_now != title_for) {
            title_for = area_now;
            title.clear();
            title_tried.clear();
        }
        if (title.empty() && TextsOk() && !area_now.empty() && title_tried != area_now) {
            title_tried = area_now;
            title = texts.MapName(area_now);
            if (title.empty() && area_now.rfind("Map_5", 0) == 0) // interiors (houses, shops): no GDSMapText row exists for them
                title = area_now.rfind("Map_5000", 0) == 0 ? "Your House" : "Indoors";
            Log("map title for " + area_now + ": '" + title + "'");
        }
        if (FLI_RESEARCH && !survey_titles_logged && TextsOk()) { // research: the title of every area the IoStore survey found
            const std::vector<std::string> ids = FliMap::SurveyAreas();
            if (!ids.empty()) {
                survey_titles_logged = true;
                std::string l;
                for (const std::string& a : ids) {
                    l += a + "=" + texts.MapName(a) + " | ";
                    if (l.size() > 380)
                        Log("survey titles " + l), l.clear();
                }
                if (!l.empty())
                    Log("survey titles " + l);
            }
        }
        if (!map_keys_logged && TextsOk()) {
            map_keys_logged = true;
            Log("map names " + std::to_string(texts.MapNameCount()) + ": " + texts.MapKeysSample(40));
        }
        T("map.title", title); // areas the game names nowhere (the opening scenes, Map_9xxxxx) get no title rather than their ID
        if (Clock::now() - last_beat > std::chrono::seconds(30) && heartbeat_lines < 200) {
            last_beat = Clock::now();
            ++heartbeat_lines;
            Log("beat scan=" + std::to_string(scan_state) + " stage=" + std::to_string(stage) + " area=" + area_now + " hp=" +
                std::to_string(R(pv.v[HP])) + "/" + std::to_string(R(pv.v[HPMAX])) + " lv=" + std::to_string(R(pv.v[LEVEL])) +
                " party=" + std::to_string(count));
        }
    }
    // One line per area, 20 s after entering it (and again at 60 s when something was not ok): which features found their data.
    std::string map_kind{"none"};
    Clock::time_point health_at{};
    int health_stage{2}; // 0 waiting for 20 s, 1 waiting for 60 s (something was not ok), 2 done
    void StepHealth(bool have_pos) {
        if (health_stage >= 2 || area.empty() || area == "TitleLevel")
            return;
        const auto el = Clock::now() - health_at;
        if (el < std::chrono::seconds(health_stage == 0 ? 20 : 60))
            return;
        const bool player = pawn != 0 && have_pos, hp = pv_cache.has[HP] && pv_cache.v[HPMAX] > 0;
        int expected = 0, found = 0;
        for (int i = 0; i < 3; ++i)
            if (party_hdl[i]) {
                ++expected;
                found += party[i] != 0;
            }
        bool names = !hud_life.empty();
        for (int i = 0; i < 3; ++i)
            if (party_hdl[i] && !(static_cast<std::size_t>(i) < hud_names.size() && !hud_names[static_cast<std::size_t>(i)].empty()))
                names = false;
        const char* hide[2];
        for (int g = 0; g < 2; ++g)
            hide[g] = !hide_eff[g] ? "off" : hidden_now[g] > 0 ? "hidden" : "no target";
        const char* quests = quest.present ? "ok" : phase_obj ? "n/a" : "missing";
        bool lives = false;
        for (const LifeRow& r : life_rows)
            lives |= r.seen && r.rank > 0;
        const bool mm = mm_top != 0;
        const bool bad = !player || !hp || found < expected || !wm.known || !mm || !names || std::string(hide[0]) == "no target" || std::string(hide[1]) == "no target" ||
                         std::string(quests) == "missing" || !lives;
        Log("health " + area + " after " + (health_stage == 0 ? "20" : "60") + " s: player " + (player ? "ok" : "missing") + " hp " + (hp ? "ok" : "missing") + ", party " +
            std::to_string(found) + "/" + std::to_string(expected) + ", map " + map_kind + " transform " + (wm.known ? "known" : "unknown") + ", minimap widget " + (mm ? "yes" : "no") +
            ", icons " + std::to_string(icons_out.size()) + ", hud names " + (names ? "ok" : "missing") + ", hide pc " + hide[0] + ", hide party " + hide[1] + ", quests " + quests +
            ", lives " + (lives ? "ok" : "missing"));
        health_stage = health_stage == 0 && bad ? 1 : 2;
    }
    std::string title, title_for, title_tried;
    bool map_keys_logged{}, survey_titles_logged{};
    bool beat_logged{}, ready_logged{};
    int pos_logs{};
    Clock::time_point pos_log_at{};
    double pos_lx{1e30}, pos_ly{1e30};
    u64 roots_names{}, roots_objects{};

    // ---- text / EXP tables (zen packages of pakchunk0): loaded once on a worker thread, read-only afterwards --------------
    FliText::Texts texts;
    std::thread text_thread;
    EdenDsmodHostApi text_host{};
    std::atomic<int> text_state{0}; // 0 not started, 1 loading, 2 loaded, 3 failed
    int text_logged{};
    bool exp_logged{};
    ~Impl() {
        try {
            HideRestoreAll();
        } catch (...) {
        }
        if (text_thread.joinable())
            text_thread.join();
    }
    bool TextsOk() const { return text_state.load(std::memory_order_acquire) == 2; }
    void StartTexts(const EdenDsmodHostApi& host) {
        if (text_state.load() != 0 || !host.read_romfs)
            return;
        text_host = host;
        text_state.store(1);
        text_thread = std::thread([this] {
            bool ok = false;
            try {
                const EdenDsmodHostApi& hh = text_host;
                ok = texts.Load(
                    [&hh](const std::string& file, std::uint64_t off, void* out, std::size_t n) -> std::size_t {
                        return hh.read_romfs ? hh.read_romfs(hh.userdata, file.c_str(), off, out, n) : 0;
                    },
                    kChunk0);
            } catch (...) {
            }
            text_state.store(ok ? 2 : 3, std::memory_order_release);
        });
    }
    void PollTexts() {
        const int st = text_state.load(std::memory_order_acquire);
        if (st >= 2 && !text_logged) {
            text_logged = st;
            if (st == 2) {
                int levels = 0;
                for (int l = 1; l <= 100; ++l)
                    levels += texts.ExpForLevel(FliText::ExpKind::Chara, l) > 0 || l == 1 ? 1 : 0;
                if (!texts.HasExp())
                    levels = 0;
                Log("text loaded chara_lifes=" + std::to_string(texts.CharaLifeCount()) + " lifes=" + std::to_string(texts.LifeCount()) + " charas=" + std::to_string(texts.CharaCount()) +
                    " exp_levels=" + std::to_string(levels) + " minimap_sheets=" + std::to_string(texts.MinimapSheetCount()));
                if (FLI_RESEARCH)
                    for (std::size_t from = 0; from < texts.MinimapSheetCount(); from += 6)
                        Log("minimap sheets " + texts.MinimapSample(from + 6).substr(texts.MinimapSample(from).size()));
            } else {
                Log("text load FAILED (pakchunk0 unreadable or packages not found)");
            }
        }
    }
    // EXP bar numbers for one character: {exp, next, pct 0..1000}; the module's own reads when the table is not available
    struct ExpInfo {
        s64 exp{}, next{}, pct{};
    };
    std::uint64_t ExpStep(int level, bool next_level) const {
        const auto k = FliText::ExpKind::Chara;
        if (level < 1 || level >= 100)
            return 0;
        return next_level ? texts.ExpForLevel(k, level + 1) - texts.ExpForLevel(k, level)
                          : (level > 1 ? texts.ExpForLevel(k, level) - texts.ExpForLevel(k, level - 1) : 0);
    }
    ExpInfo ExpOf(const Vals& v) const {
        ExpInfo r;
        if (v.has[EXP])
            r.exp = R(v.v[EXP]);
        r.next = R(v.v[EXPNEXT]);
        if (TextsOk() && texts.HasExp() && v.has[LEVEL]) {
            const auto step = ExpStep(R(v.v[LEVEL]), kExpStepUsesNextLevel);
            if (step > 0)
                r.next = static_cast<s64>(step);
        }
        r.pct = v.has[EXP] && r.next > 0 ? std::clamp<s64>(R(v.v[EXP] * 1000.0 / static_cast<double>(r.next)), 0, 1000) : 0;
        return r;
    }
    void LogExp(const std::string& who, const Vals& v) {
        if (!v.has[LEVEL])
            return;
        const int lv = static_cast<int>(R(v.v[LEVEL]));
        Log("exp " + who + " lv=" + std::to_string(lv) + " exp=" + std::to_string(R(v.v[EXP])) + " next_a=" + std::to_string(ExpStep(lv, true)) +
            " next_b=" + std::to_string(ExpStep(lv, false)));
    }
};

Game::Game() : impl(std::make_unique<Impl>()) {}
Game::~Game() = default;
void Game::Shutdown() {
    impl->HideRestoreAll();
}
void Game::Sample(const EdenDsmodHostApi& host) {
    impl->Sample(host);
}
void Game::SetRt(FliRt::Readback* r) {
    impl->rt = r;
}
void Game::SetArt(FliMap::Art* a) {
    impl->art = a;
}
void Game::SetFontStatus(const std::atomic<int>* status) {
    impl->font_status = status;
}

} // namespace Fli
