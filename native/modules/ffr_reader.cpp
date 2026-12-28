// SPDX-FileCopyrightText: Copyright 2026 Daniel Vergara
// SPDX-License-Identifier: GPL-3.0-or-later
#include "ffr_reader.h"
#include "ffr_collectibles.h"
#include "ffr_rich.h"

#include <cctype>
#include <cmath>

#include <algorithm>
#include <cstdint>
#include <climits>
#include <cctype>
#include <array>
#include <map>
#include <chrono>
#include <cstddef>
#include <cstdio>
#include <cstring>

namespace ffr {
namespace {

struct BuildRoots {
    const char* build;   // first 16 hex digits of the main NSO build id
    uint64_t name_blocks;  // FNamePool Blocks[] (u32 CurrentBlock, u32 cursor just before)
    uint64_t object_array; // FUObjectArray::ObjObjects
};
// Update 1.0.1. Found by shape in .bss and checked live (tools/ffr/NOTES.md).
constexpr BuildRoots kBuilds[] = {
    {"84E182F72EE1DA4F", 0x7c54978, 0x7c8e6a0},
};

// Reflection offsets (UE 5.6 dump of /Script/mucha, tools/ffr/NOTES.md)
constexpr uint64_t kSaveMgrGameSave = 0x60;
constexpr uint64_t kSaveMap = 0x1a8, kSavePerMap = 0x1c8;  // CPP_MuchaGameSaveData.Map, SaveData_Map.perMapSaveDataMap
// CPP_MuchaGameSaveData.Progress (SaveData_Progress): Progress TArray<int32> +0, eventFlag TArray<bool> +0x10 (200 and 2048 long)
constexpr uint64_t kSaveProgress = 0x178;
constexpr int kFlagAwakeningPreview = 29;
constexpr uint64_t kSavePlayer = 0x28, kSaveUnitParams = 0x60, kSaveParty = 0x90, kSaveInventory = 0xa8, kSaveVisions = 0x118;
constexpr size_t kUnitParamSize = 0xa0;
constexpr uint64_t kMiniAreaMgr = 0x80, kMiniPropKey = 0x88, kMiniPlayerLoc = 0x170;
constexpr uint64_t kAreaMgrMapDA = 0x38, kAreaMgrAreaData = 0x40, kAreaMgrCurrent = 0x90;
constexpr uint64_t kUiMapLandCaptureDA = 0x30, kLandCaptureMap = 0x30;
constexpr uint64_t kBtlUnitMgr = 0x48, kBtlUnitList = 0x28, kBtlUnitParam = 0x838;
// CPP_UnitParameter (not reflected; found live): unit id +0xf8, level +0x100, HP/MP/BP +0x10c..,
// base max HP/MP/BP +0x120.., Attack/Defence/Intelligence/Mind/Divine/Agility +0x12c..
constexpr uint64_t kUpId = 0xf8, kUpLevel = 0x100, kUpHp = 0x10c, kUpMaxHp = 0x120, kUpStats = 0x12c;
constexpr uint64_t kPcPawn = 0x350, kActorRoot = 0x1b8, kSceneLoc = 0x140, kSceneRot = 0x158;
// USceneComponent's world position (ComponentToWorld's translation; RelativeLocation, kSceneLoc, is from its AttachParent +0xc8,
// so an actor attached to another, like a check point's icon riding on its NPC, is only right in world space from here)
constexpr uint64_t kSceneWorldLoc = 0x200;
constexpr uint64_t kAssetDataTables = 0xd0, kDataTableRows = 0x30;
constexpr uint8_t kDtItemConsumables = 39, kDtSkillData = 25, kDtItemEquipment = 44, kDtSkillEffect = 29, kDtPassiveSkill = 26, kDtCommandSkill = 27, kDtMasterSkill = 28, kDtItemVision = 45, kDtVisionAwakening = 46, kDtVisionSynchro = 47;

uint64_t NowMs() {
    return uint64_t(std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now().time_since_epoch()).count());
}

struct TArr {
    uint64_t data;
    int32_t num, max;
};

} // namespace

uint64_t GameState::Hash() const {
    uint64_t h = 1469598103934665603ull;
    auto mix = [&](const void* p, size_t n) {
        const uint8_t* b = static_cast<const uint8_t*>(p);
        for (size_t i = 0; i < n; ++i) h = (h ^ b[i]) * 1099511628211ull;
    };
    mix(&save_ok, 1);
    mix(&in_game, 1);
    mix(&money, 4);
    const int minutes = int(play_time / 60);  // (the header's device block, in a battle too)
    mix(&minutes, sizeof minutes);
    mix(&clock_minute, sizeof clock_minute);
    mix(&battery_pct, sizeof battery_pct);
    mix(&charging, sizeof charging);
    for (int p : party) mix(&p, 4);
    mix(&guest, 4);
    for (auto& u : units) {
        mix(&u.id, sizeof(int) * 8), mix(&u.level, sizeof(int) * 3), mix(u.stats, sizeof u.stats);
        mix(&u.sync_points, sizeof u.sync_points);
        mix(&u.sync_floor, sizeof u.sync_floor);
        mix(&u.sync_next, sizeof u.sync_next);
        mix(&u.sync_rank, sizeof u.sync_rank);
        for (int a : u.accessories) mix(&a, 4);
        const size_t levels = u.exp_curve.size();
        mix(&levels, sizeof levels), mix(u.exp_curve.data(), levels * sizeof(int));
    }
    for (auto& [id, curve] : exp_curves) mix(&id, 4), mix(curve.data(), curve.size() * sizeof(int));  // (the victory's bars)
    for (auto& [id, g] : level_gains) mix(&id, 4), mix(g.stats.data(), g.stats.size() * sizeof g.stats[0]), mix(&g.skills_ok, 1);
    for (auto& i : inventory) mix(&i, sizeof i);
    const bool tables[2] = {bool(vision_table), bool(abilities)};
    mix(tables, sizeof tables), mix(&awakening_preview, 1);
    for (auto& w : visions) {
        mix(&w.id, 4), mix(&w.awakening, 4);
        for (auto& [unit, pts] : w.points) mix(&unit, 4), mix(&pts, 4);
    }
    mix(&map.valid, 1);
    mix(&map.map_id, 4);
    mix(&map.area_id, 4);
    mix(&map.world, 1);
    mix(map.name.data(), map.name.size());
    mix(&in_battle, 1);
    mix(&tracked_quest, 4);
    for (auto& k : quests) { mix(&k.id, 4), mix(&k.prog, 4), mix(&k.can_track, 1); const size_t n = k.log.size(), nm = k.name.size() + k.name_src.size(); mix(&n, sizeof n), mix(&nm, sizeof nm); }
    mix(&menu.valid, 1), mix(&menu.open, 1), mix(&menu.state, 4), mix(&menu.cursor, 4), mix(&menu.actor, 4);
    mix(&menu.focus.cat, sizeof menu.focus.cat);
    mix(&menu.focus.id, sizeof menu.focus.id);
    for (auto& e : menu.entries) mix(&e, sizeof e);
    for (auto& e : menu.path) mix(&e, sizeof e);
    for (uint64_t t : menu.targets) mix(&t, 8);
    for (uint64_t t : menu.sub) mix(&t, 8);
    for (auto& f : menu.finish) {
        const int v[5] = {f.enable, f.skill, f.vision, f.uid, f.dir};
        mix(v, sizeof v), mix(&f.unit, 8);
    }
    mix(&map.danger, sizeof map.danger);
    for (auto& g : map.goals) mix(&g.main, 1), mix(&g.side, 1);  // (how many and which kind; their positions go out every tick)
    for (auto& b : battle) {
        const int v[] = {b.id, b.hp, b.max_hp, b.mp, b.max_mp, b.bp, b.max_bp};
        mix(v, sizeof v), mix(&b.enemy, 1), mix(&b.staggered, 1), mix(&b.owner, 8), mix(&b.uid, 4), mix(&b.face, 4);
        mix(&b.aff.ok, 1), mix(b.aff.of, sizeof b.aff.of), mix(&b.status_ok, 1);
        for (auto& t : b.status) mix(t.name.data(), t.name.size()), mix(&t.kind, 4);
        mix(&b.lb, sizeof b.lb), mix(&b.predicted_hp, sizeof b.predicted_hp);
    }
    mix(&records_ok, 1);
    for (auto& [id, r] : records) mix(&id, 4), mix(&r.analyzed, 1), mix(&r.defeats, 4), mix(&r.revealed, 2);
    mix(&turns_valid, 1), mix(&acting, 4), mix(&acting_phase, 4);
    for (auto& t : turns) mix(&t, sizeof t);
    for (const auto& change : changes) {
        const int values[] = {change.actor_id, change.target_id, change.hp, change.mp, change.ko};
        mix(values, sizeof values);
    }
    mix(&result.showing, 1), mix(&result.exp, 4), mix(&result.gil, 4), mix(&result.ap, 4);
    for (auto& u : result.units) mix(&u.id, sizeof(int) * 6), mix(&u.dead, 1);  // (field by field: the struct has padding)
    for (auto& w : result.visions) mix(&w, sizeof w);
    for (auto& i : result.items) mix(&i, sizeof i);
    for (auto& e : enemies) {  // (the texts come with the id; the HP and what is known change)
        const int v[6] = {e.id, e.count, e.alive, e.hp, e.defeated, e.known};
        mix(v, sizeof v), mix(&e.analyzed, 1), mix(&e.known_save, 1);
        for (auto& f : e.affinities) mix(&f.element, 1), mix(&f.resistance, 1), mix(&f.known, 1);
        for (auto& u : e.units) mix(&u.hp, 4), mix(&u.max_hp, 4), mix(&u.staggered, 1);
        const size_t n = e.name.text.size() + e.name.src.size();
        mix(&n, sizeof n);
    }
    size_t labels = 0;  // (the Libra's labels come in once the battle UI has loaded)
    for (auto& [k, t] : libra_text) labels += !t.text.empty() || !t.src.empty();
    mix(&labels, sizeof labels);
    mix(&result.enemies_ok, 1), mix(result.enemies.data(), result.enemies.size() * sizeof(int));
    mix(&stats.on, 1), mix(&stats.partial, 1), mix(&stats.records_ok, 1);
    const uint64_t took = stats.end_ms ? stats.end_ms - stats.start_ms : 0;  // (fixed once the results show)
    mix(&took, sizeof took);
    for (auto& m : stats.members) mix(&m, sizeof m);
    for (auto& [id, wins] : stats.wins_before) mix(&id, 4), mix(&wins, 4);
    for (const auto& e : bestiary) {
        mix(&e.id, 4), mix(&e.recent, 4), mix(&e.level, 4), mix(&e.max_hp, 4), mix(&e.defeats, 4), mix(&e.aff.ok, 1), mix(e.aff.of, 9);
        mix(&e.max_mp, 4), mix(&e.max_bp, 4), mix(&e.base_hp, 4), mix(&e.base_mp, 4), mix(&e.base_bp, 4);
        mix(&e.race.value, 4), mix(e.race.name.data(), e.race.name.size()), mix(&e.exp, 4), mix(&e.gil, 4), mix(&e.drops, sizeof e.drops);
        mix(&e.steal, sizeof e.steal);
        for (const auto* part : {&e.description, &e.description_ns, &e.description_src}) {
            const size_t size = part->size();
            mix(&size, sizeof size);
            mix(part->data(), size);
        }
        for (const auto& [id, label] : e.locations) {
            mix(&id, 4);
            mix(label.data(), label.size());
        }
    }
    mix(&in_dialog, 1), mix(&dialog_total, 4), mix(&dialog_first, 4);
    const bool effects_read = effects != nullptr;  // the descriptions' tokens fill in once the tables are read
    mix(&effects_read, 1);
    const bool skill_details_read = skill_details != nullptr;
    mix(&skill_details_read, 1);
    for (auto& d : dialog) mix(d.speaker.data(), d.speaker.size()), mix(d.text.data(), d.text.size());
    return h;
}

bool Reader::Init(const EdenDsmodHostApi* host, const char* build_hex, std::string& why) {
    g_.Set(host);
    main_ = host->main_base;
    const BuildRoots* r = nullptr;
    for (auto& b : kBuilds)
        if (build_hex && std::strncmp(build_hex, b.build, 16) == 0) r = &b;
    if (!r) { why = "unsupported build"; return false; }
    blocks_ = main_ + r->name_blocks;
    objarr_ = main_ + r->object_array;
    if (Name(0) != "None") {
        names_.clear();  // (Name keeps what it read, a miss too: a later try must read the pool again)
        why = "name pool did not validate";
        return false;
    }
    const int32_t mx = g_.Get<int32_t>(objarr_ + 16), num = g_.Get<int32_t>(objarr_ + 20);
    if (mx < 0x10000 || num <= 1000 || num > mx) { why = "object array did not validate"; return false; }
    return true;
}

std::string Reader::Name(uint32_t id) {
    auto it = names_.find(id);
    if (it != names_.end()) return it->second;
    const uint32_t block = id >> 16, off = (id & 0xffff) * 2;
    std::string s;
    const uint32_t cur = g_.Get<uint32_t>(blocks_ - 8);
    if (block <= cur && block < 8192) {
        const uint64_t base = g_.Get<uint64_t>(blocks_ + 8ull * block);
        const uint16_t hdr = g_.Get<uint16_t>(base + off);
        const uint32_t len = hdr >> 6;
        if (base && len && len < 1024) {
            if (hdr & 1) {
                std::vector<uint16_t> w(len);
                if (g_.Read(base + off + 2, w.data(), len * 2))
                    for (uint16_t c : w) s += c < 0x80 ? char(c) : '?';
            } else {
                s.resize(len);
                if (!g_.Read(base + off + 2, s.data(), len)) s.clear();
            }
        }
    }
    if (names_.size() > 200000) names_.clear();
    names_[id] = s;
    return s;
}

bool Reader::FindNames(const EdenDsmodHostApi* host, const std::vector<std::string>& want, std::vector<uint32_t>& ids) {
    g_.Set(host);
    if (ids.size() != want.size()) ids.assign(want.size(), 0), find_block_ = 0;
    if (std::all_of(ids.begin(), ids.end(), [](uint32_t i) { return i != 0; })) return true;
    if (!blocks_) return false;
    const uint32_t cur = g_.Get<uint32_t>(blocks_ - 8, ~0u), cursor = g_.Get<uint32_t>(blocks_ - 4);
    if (cur >= 8192) return false;
    if (find_block_ > cur) return true;  // searched (a missing one stays 0)
    const uint32_t block = find_block_++;
    const uint32_t size = block == cur ? std::min<uint32_t>(cursor, 0x20000) : 0x20000;
    const uint64_t base = g_.Get<uint64_t>(blocks_ + 8ull * block);
    find_buf_.resize(size);
    if (!base || !size || !g_.Read(base, find_buf_.data(), size)) return false;
    for (uint32_t off = 0; off + 2 <= size;) {
        const uint16_t hdr = uint16_t(find_buf_[off] | find_buf_[off + 1] << 8);
        const uint32_t len = hdr >> 6, bytes = len * ((hdr & 1) ? 2 : 1);
        if (!len || off + 2 + bytes > size) break;
        if (!(hdr & 1))
            for (size_t i = 0; i < want.size(); ++i)
                if (!ids[i] && want[i].size() == len && std::memcmp(find_buf_.data() + off + 2, want[i].data(), len) == 0)
                    ids[i] = block << 16 | off / 2;
        off += (2 + bytes + 1) & ~1u;
    }
    return find_block_ > cur || std::all_of(ids.begin(), ids.end(), [](uint32_t i) { return i != 0; });
}

std::string Reader::ClassName(uint64_t cls) {
    auto it = class_names_.find(cls);
    if (it != class_names_.end()) return it->second;
    std::string n = Name(g_.Get<uint32_t>(cls + 0x18));
    class_names_[cls] = n;
    return n;
}

// The class, or a blueprint subclass of it, is the field or card game mode (UStruct::SuperStruct at +0x40).
bool Reader::IsGameplayMode(uint64_t cls) {
    auto it = mode_classes_.find(cls);
    if (it != mode_classes_.end()) return it->second;
    bool yes = false;
    uint64_t c = cls;
    for (int depth = 0; c && depth < 16 && !yes; ++depth) {
        const std::string n = Name(g_.Get<uint32_t>(c + 0x18));
        yes = n == "CPP_MuchaGameModeField" || n == "CPP_MuchaGameModeCardgame";
        c = g_.Get<uint64_t>(c + 0x40);
    }
    mode_classes_[cls] = yes;
    return yes;
}

bool Reader::Alive(const Obj& o) const {
    if (!o.addr) return false;
    struct { uint64_t vt; int32_t flags, index; uint64_t cls; } h{};
    return g_.Read(o.addr, &h, sizeof h) && h.cls == o.cls && uint32_t(h.index) == o.index;
}

void Reader::Scan() {
    ++scans_;
    const uint64_t objs = g_.Get<uint64_t>(objarr_);
    const int32_t num = g_.Get<int32_t>(objarr_ + 20), nchunks = g_.Get<int32_t>(objarr_ + 28);
    if (!objs || num <= 0 || nchunks <= 0 || nchunks > 64) return;
    Obj save, quest, mini, btl, pc, am, mode, vm, mgr, wsub, wvm, wlist, dlg, mmvm, gwm, wpar, sact, stgt, backlog, rvm, rlay, mapm, svm;
    std::vector<Obj> ups, maps, lists;
    std::unordered_map<std::string, Obj> tables;
    std::vector<uint8_t> items;
    for (int32_t c = 0; c < nchunks; ++c) {
        const uint64_t chunk = g_.Get<uint64_t>(objs + 8ull * c);
        const int32_t n = std::min<int32_t>(0x10000, num - c * 0x10000);
        if (!chunk || n <= 0) continue;
        items.resize(size_t(n) * 0x18);
        if (!g_.Read(chunk, items.data(), items.size())) continue;
        for (int32_t i = 0; i < n; ++i) {
            uint64_t a;
            std::memcpy(&a, &items[size_t(i) * 0x18], 8);
            if (!a) continue;
            struct { uint64_t vt; int32_t flags, index; uint64_t cls; uint32_t name, number; } h{};
            if (!g_.Read(a, &h, sizeof h) || !h.cls) continue;
            const std::string& cn = ClassName(h.cls);
            if (cn.find("GameMode") != std::string::npos && IsGameplayMode(h.cls)) {
                if (Name(h.name).rfind("Default__", 0) != 0) mode = {a, h.cls, uint32_t(h.index)};
                continue;
            }
            if (cn == "DataTable") {
                if (Name(h.name).rfind("DT_MapData_", 0) == 0) maps.push_back({a, h.cls, uint32_t(h.index)});
                continue;
            }
            if (cn.find("BtlCmd") != std::string::npos) {  // the battle command menu (CPP_VM_BtlCmd, its lists, the manager)
                if (Name(h.name).rfind("Default__", 0) == 0) continue;
                // the game may use blueprint subclasses (VM_BtlCmd_C ...): match on the native ancestor
                if (IsA(h.cls, "CPP_VM_BtlCmd")) vm = {a, h.cls, uint32_t(h.index)};
                else if (IsA(h.cls, "CPP_UI_BtlCmdManager")) mgr = {a, h.cls, uint32_t(h.index)};
                else if (IsA(h.cls, "CPP_BtlCmdListBase")) lists.push_back({a, h.cls, uint32_t(h.index)});
                continue;
            }
            if (cn.find("WldMap") != std::string::npos) {  // the world map menu's view models (blueprint subclasses), its subsystem
                if (Name(h.name).rfind("Default__", 0) == 0) continue;
                if (cn == "CPP_DA_WldMapParameter") { if (Name(h.name) == "DA_WldMapParameter") wpar = {a, h.cls, uint32_t(h.index)}; }
                else if (cn == "CPP_UI_WldMapSubsystem") wsub = {a, h.cls, uint32_t(h.index)};
                else if (cn.find("MiniMap") == std::string::npos && IsA(h.cls, "CPP_VM_WldMap")) wvm = {a, h.cls, uint32_t(h.index)};
                else if (IsA(h.cls, "CPP_VM_WldMapLandmarkList")) wlist = {a, h.cls, uint32_t(h.index)};
                continue;
            }
            if (cn == "CPP_DA_LandmarkList") {
                if (Name(h.name) == "DA_LandmarkList") lm_list_ = {a, h.cls, uint32_t(h.index)};
                continue;
            }
            if (cn == "CPP_DA_MapLandmark") {  // a single entrance's landmark data, loaded with its area
                if (Name(h.name).rfind("Default__", 0) != 0) CacheLandmarkAsset(a);
                continue;
            }
            if (cn == "CPP_GameWidgetManagerSubsystem") {
                if (Name(h.name).rfind("Default__", 0) != 0) gwm = {a, h.cls, uint32_t(h.index)};
                continue;
            }
            if (cn == "CPP_VM_MainMenu") {
                if (Name(h.name).rfind("Default__", 0) != 0) mmvm = {a, h.cls, uint32_t(h.index)};
                continue;
            }
            if (cn == "CPP_DialogManager") {
                if (Name(h.name).rfind("Default__", 0) != 0) dlg = {a, h.cls, uint32_t(h.index)};
                continue;
            }
            if (cn == "CPP_DA_UI_SkillAction" || cn == "CPP_DA_UI_SkillTargeting") {
                const std::string n = Name(h.name);
                if (n == "DA_UI_SkillAction") sact = {a, h.cls, uint32_t(h.index)};
                else if (n == "DA_UI_SkillTargeting") stgt = {a, h.cls, uint32_t(h.index)};
                continue;
            }
            if (cn == "StringTable") { tables[Name(h.name)] = {a, h.cls, uint32_t(h.index)}; continue; }
            if (cn == "CPP_DA_BtlLibra" || cn == "CPP_DA_UI_Race" || cn == "CPP_DA_UI_Resistance") {  // the Libra's data (ReadLibra)
                const std::string n = Name(h.name);
                if (n == "DA_BtlLibra") libra_da_ = {a, h.cls, uint32_t(h.index)};
                else if (n == "DA_UI_Race") race_da_ = {a, h.cls, uint32_t(h.index)};
                else if (n == "DA_UI_Resistance") resist_da_ = {a, h.cls, uint32_t(h.index)};
                continue;
            }
            if (cn == "CPP_VM_BattleResult" || cn == "WBP_Btl_ResultLayout_C") {  // the battle results: their data, their layout
                if (Name(h.name).rfind("Default__", 0) != 0) (cn == "CPP_VM_BattleResult" ? rvm : rlay) = {a, h.cls, uint32_t(h.index)};
                continue;
            }
            if (cn == "CPP_MapManager" || cn == "VM_EncountSensor_C") {
                if (Name(h.name).rfind("Default__", 0) != 0) (cn == "CPP_MapManager" ? mapm : svm) = {a, h.cls, uint32_t(h.index)};
                continue;
            }
            if (cn == "CPP_BacklogSubsystem") {
                if (Name(h.name).rfind("Default__", 0) != 0) backlog = {a, h.cls, uint32_t(h.index)};
                continue;
            }
            const bool up = cn == "CPP_UnitParameter" || cn == "CPP_BtlUnitParameter";
            Obj* slot = cn == "CPP_MuchaSaveDataManager" ? &save : cn == "CPP_QuestSubsystem" ? &quest : cn == "CPP_MiniMapSubsystem" ? &mini : cn == "CPP_BtlManager" ? &btl
                      : cn == "CPP_MuchaPlayerController" ? &pc : cn == "CPP_AppAssetManager" ? &am : nullptr;
            if (!slot && !up) continue;
            if (Name(h.name).rfind("Default__", 0) == 0) continue;
            if (up) { if (cn == "CPP_UnitParameter") ups.push_back({a, h.cls, uint32_t(h.index)}); continue; }
            *slot = {a, h.cls, uint32_t(h.index)};  // the last (newest) one wins
        }
    }
    save_mgr_ = save;
    backlog_ = backlog;
    map_mgr_ = mapm;
    sensor_vm_ = svm;
    result_vm_ = rvm;
    result_layout_ = rlay;
    quest_sub_ = quest;
    string_tables_ = std::move(tables);
    minimap_ = mini;
    battle_ = btl;
    controller_ = pc;
    assets_ = am;
    unit_params_ = std::move(ups);
    map_tables_ = std::move(maps);
    game_mode_ = mode;
    cmd_vm_ = vm;
    cmd_mgr_ = mgr;
    cmd_lists_ = std::move(lists);
    wld_sub_ = wsub;
    wld_vm_ = wvm;
    wld_list_ = wlist;
    dialogs_ = dlg;
    main_vm_ = mmvm;
    widgets_ = gwm;
    wld_param_ = wpar;
    skill_action_ = sact, skill_targeting_ = stgt;
}

bool Reader::IsA(uint64_t cls, const char* base) {
    const auto key = std::make_pair(cls, std::string(base));
    auto it = isa_.find(key);
    if (it != isa_.end()) return it->second;
    bool yes = false;
    uint64_t c = cls;
    for (int depth = 0; c && depth < 16 && !yes; ++depth) {
        yes = Name(g_.Get<uint32_t>(c + 0x18)) == base;
        c = g_.Get<uint64_t>(c + 0x40);  // UStruct::SuperStruct
    }
    isa_[key] = yes;
    return yes;
}

uint64_t Reader::Resolve(int32_t index, int32_t serial) {
    (void)serial;
    if (index <= 0) return 0;
    const uint64_t objs = g_.Get<uint64_t>(objarr_);
    const uint64_t chunk = objs ? g_.Get<uint64_t>(objs + 8ull * uint32_t(index >> 16)) : 0;
    const uint64_t o = chunk ? g_.Get<uint64_t>(chunk + 0x18ull * uint32_t(index & 0xffff)) : 0;
    // The object must still be the one in that slot (UObject::InternalIndex)
    return o && g_.Get<int32_t>(o + 0xc) == index ? o : 0;
}

namespace {
// TMap element walk (TSparseArray + TBitArray<TInlineAllocator<4>>), stride = element size including the hash links.
// g: the guest, or any reader with Read(at, out, n).
template <class G, class F> void ForEachMap(const G& g, uint64_t map, size_t stride, F f) {
    auto get = [&](uint64_t at, auto v) { return g.Read(at, &v, sizeof v) ? v : decltype(v){}; };
    const uint64_t data = get(map, uint64_t{});
    const int32_t num = get(map + 8, int32_t{});
    if (!data || num <= 0 || num > 100000) return;
    const int32_t nfree = get(map + 0x34, int32_t{});
    const uint64_t secondary = get(map + 0x20, uint64_t{});
    const int32_t maxbits = get(map + 0x2c, int32_t{});
    const uint64_t words = secondary && maxbits > 128 ? secondary : map + 0x10;
    for (int32_t i = 0; i < num; ++i) {
        if (nfree > 0 && !((get(words + 4ull * (i / 32), uint32_t{}) >> (i % 32)) & 1)) continue;
        if (!f(data + stride * size_t(i))) return;
    }
}
} // namespace

void Reader::ReadSave(GameState& s) {
    const uint64_t save = g_.Get<uint64_t>(save_mgr_.addr + kSaveMgrGameSave);
    if (!save) { s.status = "no save object"; return; }
    s.save_object = save;
    s.money = g_.Get<int32_t>(save + kSavePlayer);
    s.play_time = g_.Get<float>(save + kSavePlayer + 0x10);
    if (!std::isfinite(s.play_time) || s.play_time < 0 || s.play_time > 1e10f) s.play_time = 0;
    s.difficulty = g_.Get<uint8_t>(save + kSavePlayer + 0x20);
    TArr party = g_.Get<TArr>(save + kSaveParty);
    const int32_t guest = g_.Get<int32_t>(save + kSaveParty + 0x10);  // SaveData_Party.guestUnitId (-1 or 0: none)
    s.guest = guest > 0 ? guest : 0;
    if (party.num > 0 && party.num <= 8) {
        s.party.resize(size_t(party.num));
        g_.Read(party.data, s.party.data(), s.party.size() * 4);
    }
    TArr units = g_.Get<TArr>(save + kSaveUnitParams);
    if (units.num > 0 && units.num <= 64) {
        std::vector<uint8_t> b(size_t(units.num) * kUnitParamSize);
        if (g_.Read(units.data, b.data(), b.size()))
            for (int i = 0; i < units.num; ++i) {
                const uint8_t* e = &b[size_t(i) * kUnitParamSize];
                UnitState u;
                std::memcpy(&u.id, e, 4);
                std::memcpy(&u.xp, e + 4, 4);
                std::memcpy(&u.hp, e + 8, 4);
                std::memcpy(&u.mp, e + 12, 4);
                std::memcpy(&u.vision, e + 0x20, 4);
                std::memcpy(&u.weapon, e + 0x24, 4);
                std::memcpy(&u.armor, e + 0x28, 4);
                TArr acc;
                std::memcpy(&acc, e + 0x30, sizeof acc);
                if (acc.num > 0 && acc.num <= 8) {
                    u.accessories.resize(size_t(acc.num));
                    g_.Read(acc.data, u.accessories.data(), u.accessories.size() * 4);
                }
                TArr sk;
                std::memcpy(&sk, e + 0x40, sizeof sk);
                if (sk.num > 0 && sk.num <= 32) {
                    u.skills.resize(size_t(sk.num));
                    g_.Read(sk.data, u.skills.data(), u.skills.size() * 4);
                }
                TArr seeds, innate;
                std::memcpy(&seeds, e + 0x10, sizeof seeds), std::memcpy(&innate, e + 0x60, sizeof innate);
                if (seeds.num > 0 && seeds.num <= 64) g_.Read(seeds.data, u.seeds, 4 * size_t(std::min(seeds.num, kParamTypes)));
                if (innate.num > 0 && innate.num <= 64) {
                    u.innate.resize(size_t(innate.num));
                    if (!g_.Read(innate.data, u.innate.data(), u.innate.size() * 4)) u.innate.clear();
                }
                u.join = e[0x80];
                u.usable = e[0x81] & 1;
                s.units.push_back(std::move(u));
            }
    }
    TArr vis = g_.Get<TArr>(save + kSaveVisions);  // SaveData_Vision (0x58): ID, awakeningPoint, synchroPoints Map<int, int>
    if (vis.num > 0 && vis.num <= 512) {
        std::vector<uint8_t> b(size_t(vis.num) * 0x58);
        if (g_.Read(vis.data, b.data(), b.size()))
            for (int i = 0; i < vis.num; ++i) {
                const uint8_t* e = &b[size_t(i) * 0x58];
                OwnedVision w;
                std::memcpy(&w.id, e, 4), std::memcpy(&w.awakening, e + 4, 4);
                if (w.id <= 0) continue;  // (an empty entry)
                s.collected.visions.push_back(w.id);
                ForEachMap(g_, vis.data + 0x58ull * size_t(i) + 8, 0x10, [&](uint64_t p) {
                    int32_t pair[2]{};
                    if (g_.Read(p, pair, sizeof pair)) w.points[pair[0]] = pair[1];
                    return true;
                });
                s.visions.push_back(std::move(w));
            }
        std::sort(s.visions.begin(), s.visions.end(), [](const OwnedVision& x, const OwnedVision& y) { return x.id < y.id; });
    }
    const TArr flags = g_.Get<TArr>(save + kSaveProgress + 0x10);
    s.awakening_preview = flags.num > kFlagAwakeningPreview && flags.num <= 65536 && g_.Get<uint8_t>(flags.data + kFlagAwakeningPreview) == 1;
    TArr inv = g_.Get<TArr>(save + kSaveInventory);
    if (inv.num > 0 && inv.num <= 4096) {
        s.inventory.resize(size_t(inv.num));
        g_.Read(inv.data, s.inventory.data(), s.inventory.size() * sizeof(ItemStack));
    }
    s.save_ok = !s.units.empty();
    ReadEnemyRecords(s, save);
    if (s.save_ok) ReadCollected(s, save);
}

// The pickups the save has collected. SaveData_Map.mapGimmick (+0x70): Map<int map id, SaveData_MapGimmick (0x110 element)>, each
// value starting with its treasure boxes, TArray<{id, uniqueId, bOpen, ..} 0x0c> (BP_MapGimmick_FieldItem's IsOpenTreasureBox looks
// a pickup up there by its map and unique actor id; a chest, by its id: its row's ID in MAP_GIMMICK_TREASURE_BOX_DATA, -1 for any
// other gimmick). A map's boxes are kept once the player has been there: a chest of a map not kept is not open. The radar
// treasures: their completion flags in SaveData_Progress.eventFlag (TArray<bool>, by flag number).
void Reader::ReadCollected(GameState& s, uint64_t save) {
    WorldCollection& c = s.collected;
    ForEachMap(g_, save + kSaveMap + 0x70, 0x110, [&](uint64_t e) {
        const int map_id = g_.Get<int32_t>(e);
        const auto floor = std::equal_range(std::begin(kFloorCollectibles), std::end(kFloorCollectibles), map_id,
                                            [](const auto& a, const auto& b) {
                                                if constexpr (std::is_same_v<std::decay_t<decltype(a)>, int>) return a < b.map_id;
                                                else return a.map_id < b;
                                            });
        const TArr boxes = g_.Get<TArr>(e + 8);
        struct Box { int32_t id, unique_id; uint8_t open, disable_trap, unlock; };
        static_assert(sizeof(Box) == 0x0c && offsetof(Box, open) == 8);
        if (boxes.num <= 0 || boxes.num > boxes.max || boxes.num > 1024 || !boxes.data) return true;
        std::vector<Box> rows(size_t(boxes.num));
        if (!g_.Read(boxes.data, rows.data(), rows.size() * sizeof(Box))) return true;
        std::bitset<256> opened;
        for (const Box& b : rows) {
            if (b.open && b.unique_id > 0 && b.unique_id < int(opened.size())) opened.set(size_t(b.unique_id));
            if (b.open && b.id >= 0 && b.id < 256 && map_id >= 0 && map_id < (1 << 22)) c.chests.push_back(WorldCollection::ChestKey(map_id, b.id));
        }
        if (map_id == kWorldMapId) c.pickups = opened;
        for (auto it = floor.first; it != floor.second; ++it)
            if (it->shard_index >= 0 && size_t(it->shard_index) < kTabletShardCount &&
                kWorldShardPins[it->shard_index].pickup_id < opened.size() && opened[kWorldShardPins[it->shard_index].pickup_id])
                c.tablet_shards.set(size_t(it->shard_index));
        return true;
    });
    const TArr flags = g_.Get<TArr>(save + kSaveProgress + 0x10);
    if (flags.data && flags.num > int(kFirstRadarTreasureFlag) && flags.num <= flags.max) {
        uint8_t radar[kRadarTreasureCount] = {};
        const size_t n = std::min<size_t>(kRadarTreasureCount, size_t(flags.num) - kFirstRadarTreasureFlag);
        if (g_.Read(flags.data + kFirstRadarTreasureFlag, radar, n))
            for (size_t i = 0; i < n; ++i) c.radar_treasures.set(i, radar[i] != 0);
    }
    std::sort(c.chests.begin(), c.chests.end());
    c.chests.erase(std::unique(c.chests.begin(), c.chests.end()), c.chests.end());
}

// The save's per-unit records: read again when another save object shows, and at most every 2 s (a scan made in a battle shows then)
void Reader::ReadEnemyRecords(GameState& s, uint64_t save) {
    const MemRead read = [&](uint64_t at, void* out, size_t n) { return g_.Read(at, out, n); };
    const NameOf name = [&](uint32_t id) { return Name(id); };
    const uint64_t cls = g_.Get<uint64_t>(save + 0x10);
    if (cls != record_cls_) record_cls_ = cls, record_layout_ = RecordLayoutOf(save_mgr_.cls, cls, read, name), records_save_ = 0;
    const uint64_t now = NowMs();
    if (save != records_save_ || now - records_ms_ > 2000) records_ = ReadRecords(save, record_layout_, read), records_save_ = save, records_ms_ = now;
    s.records = records_;
    s.records_ok = record_layout_.ok;
}

// A loaded DataTable (CPP_AppAssetManager.m_DataTableMap) by its row struct's name (UDataTable.RowStruct +0x28), 0 when none
uint64_t Reader::TableNamed(const std::string& row_struct) {
    uint64_t found = 0;
    ForEachMap(g_, assets_.addr + kAssetDataTables, 0x18, [&](uint64_t e) {
        const uint64_t dt = g_.Get<uint64_t>(e + 8), row = dt ? g_.Get<uint64_t>(dt + 0x28) : 0;
        if (row && Name(g_.Get<uint32_t>(row + 0x18)) == row_struct) found = dt;
        return !found;
    });

    return found;
}

// The status conditions' names and kinds (StatusInfoOf), from their detail table once it is loaded (looked for at most every 3 s)
void Reader::LoadStatusInfo() {
    const uint64_t now = NowMs();
    if (!status_info_.names.empty() || !assets_.addr || now - status_info_ms_ < 3000) return;
    status_info_ms_ = now;
    const MemRead read = [&](uint64_t at, void* out, size_t n) { return g_.Read(at, out, n); };
    const NameOf name = [&](uint32_t id) { return Name(id); };
    status_info_ = StatusInfoOf(TableNamed("UNIT_STATUSCONDITION_DETAIL_DATA"), read, name);
}

// Each member's own EXP curve (ExpCurve; static data, kept once found, a missing one looked for again at most every 3 s), given to
// the member only while it brackets its level and EXP
void Reader::LoadExpCurves(GameState& s) {
    const uint64_t now = NowMs();
    const MemRead read = [&](uint64_t at, void* out, size_t n) { return g_.Read(at, out, n); };
    const NameOf name = [&](uint32_t id) { return Name(id); };
    const bool missing = std::any_of(s.units.begin(), s.units.end(), [&](const UnitState& u) { return !exp_curves_.count(u.id); });
    if (missing && unit_table_ && assets_.addr && now - exp_curves_ms_ > 3000) {
        exp_curves_ms_ = now;
        if (!level_lists_) level_lists_ = TableNamed("UNIT_LEVEL_PARAMETER_LIST");
        for (const UnitState& u : s.units)
            if (!exp_curves_.count(u.id))
                if (std::vector<int> c = ExpCurve(unit_table_, u.id, level_lists_, read, name); !c.empty()) {
                    exp_curves_[u.id] = std::move(c);
                    level_gains_[u.id] = ReadLevelGains(unit_table_, u.id, level_lists_, read, name);
                }
    }
    s.exp_curves.insert(exp_curves_.begin(), exp_curves_.end());
    s.level_gains.insert(level_gains_.begin(), level_gains_.end());
    for (UnitState& u : s.units) {
        const auto c = exp_curves_.find(u.id);
        if (c == exp_curves_.end()) continue;
        const bool reserve = u.join == 0 && std::find(s.party.begin(), s.party.end(), u.id) == s.party.end();
        if (u.level < 1 && reserve) u.level = SavedExpLevel(u.xp, c->second);
        if (Brackets(c->second, u.level, u.xp)) u.exp_curve = c->second;
    }
}

// The unit table: its eDataTableType is not known, so it is the table whose row struct (UDataTable.RowStruct +0x28) is named
// UNIT_PARAMETER (looked for at most every 3 s until found)
void Reader::LoadUnitTable() {
    const uint64_t now = NowMs();
    if (unit_table_ || !assets_.addr || now - unit_table_ms_ < 3000) return;
    unit_table_ms_ = now;
    ForEachMap(g_, assets_.addr + kAssetDataTables, 0x18, [&](uint64_t e) {
        const uint64_t dt = g_.Get<uint64_t>(e + 8), row = dt ? g_.Get<uint64_t>(dt + 0x28) : 0;
        if (!row || Name(g_.Get<uint32_t>(row + 0x18)) != "UNIT_PARAMETER") return true;
        unit_table_ = dt, unit_row_ = row;
        return false;
    });
    const MemRead read = [&](uint64_t at, void* out, size_t n) { return g_.Read(at, out, n); };
    const NameOf name = [&](uint32_t id) { return Name(id); };
    if (!unit_table_) return;
    affinity_layout_ = AffinityLayoutOf(unit_row_, read, name);
    table_hp_ok_ = FindProperty(unit_row_, "MaxHitPoint", read, name).offset == 0x58;  // (the live max HP +0x120, 0xc8 on)
}

std::string Reader::SoftPath(uint64_t soft) {
    // TPersistentObjectPtr<FSoftObjectPath>: FWeakObjectPtr (8), then PackageName FName, AssetName FName
    const uint32_t pkg = g_.Get<uint32_t>(soft + 8), number = g_.Get<uint32_t>(soft + 12);
    std::string p = Name(pkg);
    if (number) p += "_" + std::to_string(number - 1);  // FName instance number (Town_01Gra_22 + 6 = Town_01Gra_22_5)
    if (p.rfind("/Game/", 0) == 0) return "FFRS/Content/" + p.substr(6) + ".uasset";
    return "";
}

bool Reader::ReadPlayer(const EdenDsmodHostApi* host, MapState& m) {
    g_.Set(host);
    if (!minimap_.addr) return false;
    struct { double x, y, z; } loc{}, rot{};
    // (the map id too: ReadMap and the 30 Hz read share the heading's history, and a map change starts it over)
    m.map_id = g_.Get<int32_t>(minimap_.addr + kMiniPropKey);
    bool ok = g_.Read(minimap_.addr + kMiniPlayerLoc, &loc, sizeof loc);
    if (controller_.addr) {  // the live pawn: PlayerController.AcknowledgedPawn -> RootComponent
        const uint64_t pawn = g_.Get<uint64_t>(controller_.addr + kPcPawn);
        const uint64_t root = pawn ? g_.Get<uint64_t>(pawn + kActorRoot) : 0;
        if (root && g_.Read(root + kSceneLoc, &loc, sizeof loc)) {
            g_.Read(root + kSceneRot, &rot, sizeof rot);  // pitch, yaw, roll
            ok = true;
        }
    }
    if (!ok || !std::isfinite(loc.x) || !std::isfinite(loc.y)) return false;
    // The land-capture layout is world space turned a quarter: land x = world Y, land y = -world X.
    m.px = loc.y, m.py = -loc.x, m.pz = loc.z;
    Heading(m, rot.y);
    return true;
}

void Reader::Heading(MapState& m, double yaw_fallback) {
    // The heading: the direction the player last moved in. The root component keeps one yaw while the character walks (the game turns
    // its mesh, not the actor), so the root's yaw is only the fallback before the first step. Land (dx, dy) with y down: the icon
    // points up at 0 degrees and turns clockwise, so the angle is atan2(dx, -dy). A jump of more than 20 m (a warp or a new map)
    // starts over; a step under 20 cm (standing, or jitter) keeps the last heading, and short steps add up until they pass it
    // (the world map's small character moves only a few cm a tick).
    {
        const double dx = m.px - last_px_, dy = m.py - last_py_, d2 = dx * dx + dy * dy;
        if (!have_pos_ || d2 > 2000.0 * 2000.0 || m.map_id != last_map_) {
            have_pos_ = true, last_px_ = m.px, last_py_ = m.py, last_map_ = m.map_id;
        } else if (d2 > 20.0 * 20.0) {
            heading_ = std::atan2(dx, -dy) * 180.0 / 3.14159265358979, have_heading_ = true;
            last_px_ = m.px, last_py_ = m.py;
        }
    }
    m.yaw = have_heading_ ? heading_ : yaw_fallback;
}

void Reader::ReadMap(GameState& s) {
    MapState& m = s.map;
    const uint64_t mini = minimap_.addr;
    m.map_id = g_.Get<int32_t>(mini + kMiniPropKey);
    ReadPlayer(g_.host(), m);
    const uint64_t area_mgr = g_.Get<uint64_t>(mini + kMiniAreaMgr);
    if (area_mgr) {
        m.area_id = g_.Get<int32_t>(area_mgr + kAreaMgrCurrent);
        const uint64_t ui_map = g_.Get<uint64_t>(area_mgr + kAreaMgrMapDA);
        const uint64_t land = ui_map ? g_.Get<uint64_t>(ui_map + kUiMapLandCaptureDA) : 0;
        // AreaDataMap: Map<int area, MapAreaData(0x20){Clarity.Color LinearColor +0, AreaBoxList}>: element 0x30. The colour is the
        // area's clarity now (DA_MapArea.ClarityMap), as the game's minimap tints it.
        std::map<int, std::array<float, 2>> clarity;  // area -> shade, opacity
        ForEachMap(g_, area_mgr + kAreaMgrAreaData, 0x30, [&](uint64_t e) {
            float c[4] = {};
            if (g_.Read(e + 8, c, sizeof c) && std::isfinite(c[0]) && std::isfinite(c[3]))
                clarity[g_.Get<int32_t>(e)] = {std::clamp(c[0], 0.f, 1.f), std::clamp(c[3], 0.f, 1.f)};
            return clarity.size() < 256;
        });
        if (land) {
            Story story;
            const bool told = ReadStory(story);
            // Map<int, MapLandCaptureData(0x70)>: key 0, value 8, element 0x80
            ForEachMap(g_, land + kLandCaptureMap, 0x80, [&](uint64_t e) {
                const int32_t key = g_.Get<int32_t>(e);
                if (key == kWorldMapId && m.map_id != kWorldMapId) {  // the world's islands, for the world view from here
                    ForEachMap(g_, e + 8 + 0x20, 0x130, [&](uint64_t a) {
                        Island is;
                        is.area = g_.Get<int32_t>(a);
                        struct { double x, y; } wl{}, bs{};
                        g_.Read(a + 8 + 0x50, &wl, sizeof wl);
                        g_.Read(a + 8 + 0x60, &bs, sizeof bs);
                        is.wx = wl.x, is.wy = wl.y, is.bw = bs.x, is.bh = bs.y;
                        ForEachMap(g_, a + 8, 0x38, [&](uint64_t t) {
                            is.texture = SoftPath(t + 8);
                            return is.texture.empty();
                        });
                        if (!is.texture.empty() && is.bw > 0 && is.bh > 0 && is.bw < 1e8 && is.bh < 1e8 && is.texture.find("/MapCapture/Wld/") != std::string::npos) {
                            ReadShown(a + 8, told ? &story : nullptr, is);
                            m.world_islands.push_back(is);
                        }
                        return m.world_islands.size() < 64;
                    });
                    return true;
                }
                if (key != m.map_id) return true;
                // MapLandCaptureData.AreaLandCaptureDataMap (+0x20): Map<int, LandCaptureData(0x120)>: element 0x130.
                // Every area of the map: the current one is the town or dungeon picture; on the world map each island is one.
                ForEachMap(g_, e + 8 + 0x20, 0x130, [&](uint64_t a) {
                    Island is;
                    is.area = g_.Get<int32_t>(a);
                    const uint64_t v = a + 8;
                    struct { double x, y; } wl{}, bs{};
                    g_.Read(v + 0x50, &wl, sizeof wl);
                    g_.Read(v + 0x60, &bs, sizeof bs);
                    is.wx = wl.x, is.wy = wl.y, is.bw = bs.x, is.bh = bs.y;
                    // LandTextureMap: Map<enum, SoftObject<Texture2D>(0x28)>: value 8, element 0x38
                    ForEachMap(g_, v, 0x38, [&](uint64_t t) {
                        is.texture = SoftPath(t + 8);
                        return is.texture.empty();
                    });
                    if (is.texture.empty() || !(is.bw > 0 && is.bh > 0 && is.bw < 1e8 && is.bh < 1e8)) return true;
                    if (is.area == m.area_id) m.texture = is.texture, m.wx = is.wx, m.wy = is.wy, m.bw = is.bw, m.bh = is.bh;
                    if (is.texture.find("/MapCapture/Wld/") != std::string::npos) {
                        ReadShown(v, told ? &story : nullptr, is);
                        m.islands.push_back(is);
                    } else if (m.layers.size() < 32) {
                        // only what the game's minimap shows: an area it lists with some opacity (the current one always)
                        const auto c = clarity.find(is.area);
                        const bool here = is.area == m.area_id;
                        const float shade = c != clarity.end() ? c->second[0] : 1.f, alpha = c != clarity.end() ? c->second[1] : here ? 1.f : 0.f;
                        if (alpha > 0.01f && shade > 0.01f) m.layers.push_back({is.texture, is.wx, is.wy, is.bw, is.bh, shade, alpha, here, g_.Get<int32_t>(v + 0x80)});
                    }
                    return m.islands.size() < 64;
                });
                return true;  // (go on: the world map's entry may come after)
            });
        }
    }
    // The world map: its areas are the islands' captures. Some islands have story variants at the same place (Wld_7 / 17 / 18,
    // near-identical pictures): one per place, the first the game shows, else the first.
    auto uniq = [](std::vector<Island>& v) {
        std::sort(v.begin(), v.end(), [](const Island& a, const Island& b) { return a.shown != b.shown ? a.shown : a.area < b.area; });
        std::vector<Island> u;
        for (auto& is : v) {
            bool dup = false;
            for (auto& o : u) dup = dup || (std::abs(o.wx - is.wx) < 300 && std::abs(o.wy - is.wy) < 300 && std::abs(std::max(o.bw, o.bh) - std::max(is.bw, is.bh)) < 600);
            if (!dup) u.push_back(is);
        }
        v = std::move(u);
    };
    uniq(m.islands);
    uniq(m.world_islands);
    m.world = !m.islands.empty();
    if (m.world) m.layers.clear();
    std::stable_sort(m.layers.begin(), m.layers.end(), [](const MapState::Layer& a, const MapState::Layer& b) { return a.prio < b.prio; });
    if (m.world) m.world_islands = m.islands;
    m.valid = m.map_id > 0;
    if (m.valid) {
        const MapRow& row = MapInfo(m.map_id);
        m.name = row.name;
        m.danger = row.danger;
    }
    if (m.valid) {
        // (the walks run on the quest list's clock: a quest change reaches the markers in the same tick it is read)
        const bool fresh = ReadQuests();
        const bool walk = fresh || walk_.map_id != m.map_id || walk_.area_id != m.area_id || walk_.world != m.world ||
                          walk_.preferred != preferred_quest_;
        if (walk) {
            ReadIcons(m);  // (on the world map only the objectives: its other icons are dozens of towns)
            walk_.map_id = m.map_id, walk_.area_id = m.area_id, walk_.world = m.world, walk_.preferred = preferred_quest_;
            walk_.icons = m.icons, walk_.goals = m.goals;
        } else {
            m.icons = walk_.icons, m.goals = walk_.goals;
        }
        ReadLandmarks(m);
        if (walk) ReadWorldGoals(m), walk_.world_goals = m.world_goals, ReadDwellings(m), walk_.dwellings = m.dwellings, walk_.areas = m.areas;
        else m.world_goals = walk_.world_goals, m.dwellings = walk_.dwellings, m.areas = walk_.areas;
    }
    if (m.valid && m.world) last_here_ = -1;  // out on the world map: no town to remember
}

namespace {
const char* IconForTag(const std::string& tag);
}

bool Reader::ReadStory(Story& st) {
    const uint64_t save = Alive(save_mgr_) ? g_.Get<uint64_t>(save_mgr_.addr + kSaveMgrGameSave) : 0;
    if (!save) return false;
    if (save != shown_save_) shown_save_ = save, land_shown_.clear();
    const TArr pg = g_.Get<TArr>(save + kSaveProgress), fl = g_.Get<TArr>(save + kSaveProgress + 0x10);
    if (!pg.data || pg.num <= 0 || pg.num > 4096 || !fl.data || fl.num <= 0 || fl.num > 65536) return false;
    st.progress.resize(size_t(pg.num)), st.flags.resize(size_t(fl.num));
    return g_.Read(pg.data, st.progress.data(), st.progress.size() * 4) && g_.Read(fl.data, st.flags.data(), st.flags.size());
}

bool Reader::Story::Holds(const std::string& cond) const {
    if (cond.empty()) return true;
    bool ok = false;
    return EvalCondition(cond, [&](int i) { return i >= 0 && i < int(progress.size()) ? progress[size_t(i)] : 0; },
                         [&](int i) { return i >= 0 && i < int(flags.size()) && flags[size_t(i)] != 0; }, ok) && ok;
}

// A landmass of the world map as the game's own map lists it: LandCaptureData.DisplayData (+0x90, MapAreaDisplayData).
// VisibleCondition (FString +0x8), judged by the game's world map each time it opens (1.0.1: 0x436aa50), in the syntax of the field
// objects' conditions. One not found yet may show all the same (it has no condition, or one the story meets early): the game decides.
void Reader::ReadShown(uint64_t capture, const Story* story, Island& is) {
    struct { uint64_t data; int32_t num, max; } fs{};
    const auto last = land_shown_.find(is.area);
    if (g_.Read(capture + 0x98, &fs, sizeof fs)) {
        const std::string cond = fs.num > 1 ? FStringAt(capture + 0x98, 512) : std::string();
        const bool read = fs.num <= 1 || !cond.empty();
        if (read && (cond.empty() || story)) {
            is.shown = cond.empty() || story->Holds(cond);
            land_shown_[is.area] = is.shown;
            return;
        }
    }
    is.shown = last != land_shown_.end() && last->second;  // (not readable now: as it was; never judged yet: not shown)
}

// The world map's spots besides its places (CPP_UI_WldMapSubsystem.FieldObjectListDA +0x38: DA_CollectedFiedObject,
// CPP_DA_CollectedFieldObjectList. DataList +0x30: TArray<CollectedFieldObjectData 0x60>: FieldObjectBaseData {TypeData +0x8,
// InteractTag +0x10}, Location +0x18, VisibleCondition FString +0x30). The game's map shows a row while its condition holds
// (checked live with the espers' dwellings: five rows, conditions such as {progress:13}==10; the world map's own FldObjDataMap
// held exactly the row whose condition held), in the icon its interact type is bound to (IconForTag). Besides the dwellings
// (MythicalBeast) that is the story's marked points (Check.Point) and its doors (Transition.Event). Those two need more than their
// condition (live: a door whose condition held was not in the world map's table), so they are shown only from that table
// (FldObjDataMap, filled while the world map is up: InteractTag +0x10, Location +0x30), as the game decides; the dwellings by their
// condition, which matched the table exactly. The places (Landmark) are ReadLandmarks', the rest is bound to no icon.
// The airship: SaveData_Map (CPP_MuchaGameSaveData +0x1a8) IsAlreadySpawnAirship +0x21, airShipLocation +0x28 (a vector),
// IsRidingAirShip +0x61; its icon is the game's for map 20001 (DA_MapIconBinding.MapIdBindMap: UI.Map.Icon.Airship), or the DLC
// airship's (UI.Map.Icon.Airship.DLC) while the player holds item 29520 (its ArtifactIconTagMap).
constexpr uint64_t kSaveAirshipOut = 0x1c9, kSaveAirshipLoc = 0x1d0, kSaveAirshipRiding = 0x209;
constexpr int kAirshipDlcItem = 29520;
void Reader::ReadDwellings(MapState& m) {
    m.dwellings.clear();
    m.areas.clear();
    const uint64_t list = Alive(wld_sub_) ? g_.Get<uint64_t>(wld_sub_.addr + 0x38) : 0;
    if (list && list != dwelling_list_) {  // (static data: read again only when it is another list)
        std::vector<DwellingRow> rows;
        // AreaDataMap (+0x40): Map<int row, AreaObjectData{Size: a vector}>, element 0x28 (key +0, Size.X +8)
        std::unordered_map<int32_t, double> area;
        ForEachMap(g_, list + 0x40, 0x28, [&](uint64_t e) {
            const double d = g_.Get<double>(e + 8);
            if (std::isfinite(d) && d > 0 && d < 1e6) area[g_.Get<int32_t>(e)] = d;
            return area.size() < 512;
        });
        const TArr dl = g_.Get<TArr>(list + 0x30);
        for (int32_t i = 0; dl.data && i < dl.num && i < 4096; ++i) {
            const uint64_t e = dl.data + 0x60ull * uint32_t(i);
            const std::string tag = Name(g_.Get<uint32_t>(e + 0x10));
            const char* icon = tag == "Field.Object.Interact.Type.MythicalBeast" ? IconForTag(tag) : nullptr;
            const auto a = area.find(i);
            if (!icon && a == area.end()) continue;
            struct { double x, y, z; } loc{};
            if (!g_.Read(e + 0x18, &loc, sizeof loc) || !std::isfinite(loc.x) || !std::isfinite(loc.y)) continue;
            rows.push_back({loc.y, -loc.x, FStringAt(e + 0x30, 256), icon ? icon : "", a != area.end() ? a->second : 0});  // land = (world Y, -world X)
        }
        if (dl.num > 0) dwelling_list_ = list, dwelling_rows_ = std::move(rows);
    }
    const uint64_t save = Alive(save_mgr_) ? g_.Get<uint64_t>(save_mgr_.addr + kSaveMgrGameSave) : 0;
    if (!save) return;
    struct { double x, y, z; } air{};
    if (g_.Get<uint8_t>(save + kSaveAirshipOut) & 1 && !(g_.Get<uint8_t>(save + kSaveAirshipRiding) & 1) &&
        g_.Read(save + kSaveAirshipLoc, &air, sizeof air) && std::isfinite(air.x) && std::isfinite(air.y)) {
        bool dlc = false;
        const TArr inv = g_.Get<TArr>(save + kSaveInventory);
        if (inv.data && inv.num > 0 && inv.num <= 4096) {
            std::vector<ItemStack> items(size_t(inv.num));
            if (g_.Read(inv.data, items.data(), items.size() * sizeof(ItemStack)))
                for (auto& it : items) dlc = dlc || (it.id == kAirshipDlcItem && it.num > 0);
        }
        m.dwellings.push_back({air.y, -air.x, dlc ? "ICON_MAP_L_AirShip2" : "ICON_MAP_L_AirShip"});
    }
    if (Alive(wld_sub_))  // the world map's own spots besides its places and dwellings
        ForEachMap(g_, wld_sub_.addr + 0x48, 0x60, [&](uint64_t e) {
            const uint64_t v = e + 8;
            const std::string tag = Name(g_.Get<uint32_t>(v + 0x10));
            const char* icon = tag == "Field.Object.Interact.Type.Landmark" || tag == "Field.Object.Interact.Type.MythicalBeast" ? nullptr : IconForTag(tag);
            struct { double x, y, z; } loc{};
            if (icon && g_.Read(v + 0x30, &loc, sizeof loc) && std::isfinite(loc.x) && std::isfinite(loc.y)) m.dwellings.push_back({loc.y, -loc.x, icon});
            return m.dwellings.size() < 64;
        });
    if (dwelling_rows_.empty()) return;
    Story story;
    if (!ReadStory(story)) return;
    for (auto& r : dwelling_rows_) {
        if (!story.Holds(r.cond)) continue;  // (a row without a condition is always shown)
        if (!r.icon.empty()) m.dwellings.push_back({r.x, r.y, r.icon});
        if (r.area > 0) m.areas.push_back({r.x, r.y, r.area});
    }
}

// A row of the game's landmark data (MAP_LANDMARK_DATA_LIST, 0x50): its variants at +0x08 ({Condition, mapId +0x10}, 0x18 each),
// its world location at +0x18. False when it could not be read whole (read again later).
bool Reader::ReadCatalogRow(uint64_t entry, CatalogRow& row) {
    TArr ld{};
    if (!g_.Read(entry + 8, &ld, sizeof ld)) return false;
    if (ld.num == 0) return true;  // (a row without a map: nothing to show)
    if (!ld.data || ld.num < 0 || ld.num > 32 || ld.max < ld.num) return false;
    struct { double x, y, z; } loc{};
    if (!g_.Read(entry + 0x18, &loc, sizeof loc)) return false;
    if (!std::isfinite(loc.x) || !std::isfinite(loc.y) || std::fabs(loc.x) > 1e8 || std::fabs(loc.y) > 1e8) return true;
    row.x = loc.x, row.y = loc.y;
    for (int32_t j = 0; j < ld.num; ++j) {
        int32_t id = 0;
        if (!g_.Read(ld.data + 0x18ull * uint32_t(j) + 0x10, &id, sizeof id)) return false;
        if (id > 0 && std::find(row.ids.begin(), row.ids.end(), id) == row.ids.end()) row.ids.push_back(id);
    }
    return true;
}

// A loaded DA_MapLandmark: its one row inline at +0x38, kept (once) for the catalog
void Reader::CacheLandmarkAsset(uint64_t asset) {
    if (landmark_assets_.size() >= 256) return;
    CatalogRow row;
    row.key = 20000 + int(landmark_assets_.size());
    if (!ReadCatalogRow(asset + 0x38, row) || row.ids.empty()) return;
    for (const CatalogRow& r : landmark_assets_)
        if (r.ids == row.ids && r.x == row.x && r.y == row.y) return;
    landmark_assets_.push_back(std::move(row));
}

// The places the world map shows, whether each was visited, and the one the player is in.
void Reader::ReadLandmarks(MapState& m) {
    std::unordered_map<int, uint8_t> flags;  // CPP_MuchaGameSaveData.Map.perMapSaveDataMap: Map<int, SaveData_PerMap{known, visited, cleared}>
    if (const uint64_t save = Alive(save_mgr_) ? g_.Get<uint64_t>(save_mgr_.addr + kSaveMgrGameSave) : 0)
        ForEachMap(g_, save + kSaveMap + kSavePerMap, 0x10, [&](uint64_t e) {
            const uint8_t b[2] = {g_.Get<uint8_t>(e + 4), g_.Get<uint8_t>(e + 5)};
            flags[g_.Get<int32_t>(e)] = uint8_t((b[0] & 1) | (b[1] & 1) << 1);
            return flags.size() < 4096;
        });
    auto flag = [&](const std::vector<int>& ids, uint8_t bit) {
        for (int i : ids) { auto it = flags.find(i); if (it != flags.end() && (it->second & bit)) return true; }
        return false;
    };
    auto add = [&](int key, int id, std::vector<int> ids, double wx, double wy) {
        Landmark l;
        l.key = key, l.map_id = id;
        l.x = wy, l.y = -wx;  // land = (world Y, -world X)
        for (int j : Mates(id)) if (std::find(ids.begin(), ids.end(), j) == ids.end()) ids.push_back(j);
        l.ids = std::move(ids);
        l.visited = flag(l.ids, 2);
        const MapRow& r = MapInfo(id);
        l.type = r.type, l.name = r.name, l.danger = r.danger;
        for (size_t j = 0; l.name.empty() && j < l.ids.size(); ++j) l.name = MapInfo(l.ids[j]).name;  // (a variant row may lack it)
        for (size_t j = 0; l.danger < 0 && j < l.ids.size(); ++j) l.danger = MapInfo(l.ids[j]).danger;
        if (l.name.empty()) {
            l.name_ns = r.name_ns, l.name_src = r.name_src;
            for (size_t j = 0; l.name_src.empty() && j < l.ids.size(); ++j) {
                const MapRow& v = MapInfo(l.ids[j]);
                l.name_ns = v.name_ns, l.name_src = v.name_src;
            }
        }
        m.landmarks.push_back(std::move(l));
    };
    // The world map's own table (CPP_UI_WldMapSubsystem.FldObjDataMap: the known places), filled once its menu has opened:
    // Map<int, StaticFieldObjectData(0x50)>: value +8, element 0x60. InteractTag +0x10, RelatedMapId +0x18, Location +0x30.
    // Only its places (Landmark): a door with a map to go to is a spot (ReadDwellings), not a place to travel to.
    if (Alive(wld_sub_))
        ForEachMap(g_, wld_sub_.addr + 0x48, 0x60, [&](uint64_t e) {
            const uint64_t v = e + 8;
            if (Name(g_.Get<uint32_t>(v + 0x10)) != "Field.Object.Interact.Type.Landmark") return m.landmarks.size() < 128;
            const int id = g_.Get<int32_t>(v + 0x18);
            struct { double x, y, z; } loc{};
            if (id > 0 && g_.Read(v + 0x30, &loc, sizeof loc) && std::isfinite(loc.x) && std::isfinite(loc.y)) {
                add(g_.Get<int32_t>(e), id, {id}, loc.x, loc.y);
                m.landmarks.back().landing = g_.Get<int32_t>(v + 0x48, -1);  // LandingPointId
            }
            return m.landmarks.size() < 128;
        });
    // Before that: the game's landmark list (DA_LandmarkList.DataList +0x38, MAP_LANDMARK_DATA_LIST 0x50: landmarkDataList +0x08
    // {Condition, mapId +0x10} 0x18 each, Location +0x18). A row is a place the player knows when one of its maps (or of their
    // group) is known in the save; it is named by the first such map.
    if (m.landmarks.empty() && Alive(lm_list_)) {
        TArr rows = g_.Get<TArr>(lm_list_.addr + 0x38);
        for (int32_t i = 0; rows.data && i < rows.num && i < 512; ++i) {
            const uint64_t e = rows.data + 0x50ull * uint32_t(i);
            TArr ld = g_.Get<TArr>(e + 8);
            std::vector<int> ids;
            for (int32_t j = 0; ld.data && j < ld.num && j < 8; ++j) {
                const int id = g_.Get<int32_t>(ld.data + 0x18ull * uint32_t(j) + 0x10);
                if (id > 0) ids.push_back(id);
            }
            int pick = -1;
            for (int id : ids) if (pick < 0 && flag({id}, 1)) pick = id;
            for (int id : ids) if (pick < 0 && flag(Mates(id), 1)) pick = id;
            struct { double x, y, z; } loc{};
            if (pick > 0 && g_.Read(e + 0x18, &loc, sizeof loc) && std::isfinite(loc.x) && std::isfinite(loc.y)) add(10000 + i, pick, ids, loc.x, loc.y);
        }
    }
    // The rest of the game's landmark catalog: every entrance the places above do not already hold, as places the game does not
    // show yet (known false). The list's rows are static: read once per list, and again until every row read whole.
    if (Alive(lm_list_) && lm_list_.addr != catalog_src_) {
        const TArr rows = g_.Get<TArr>(lm_list_.addr + 0x38);
        std::vector<CatalogRow> read;
        bool whole = rows.data && rows.num > 0 && rows.num <= 512 && rows.max >= rows.num;
        for (int32_t i = 0; whole && i < rows.num; ++i) {
            CatalogRow row;
            row.key = 10000 + i;
            whole = ReadCatalogRow(rows.data + 0x50ull * uint32_t(i), row);
            if (!row.ids.empty()) read.push_back(std::move(row));
        }
        if (whole && !read.empty()) catalog_ = std::move(read), catalog_src_ = lm_list_.addr;
    }
    auto held = [&](const CatalogRow& row) {
        std::vector<int> ids;  // its maps and their groups
        for (int id : row.ids)
            for (int j : Mates(id))
                if (std::find(ids.begin(), ids.end(), j) == ids.end()) ids.push_back(j);
        for (size_t i = 0; i < m.landmarks.size(); ++i) {
            const Landmark& l = m.landmarks[i];
            for (int id : ids)
                if (std::find(l.ids.begin(), l.ids.end(), id) != l.ids.end()) return true;
            // (another story variant of an entrance already there: a dungeon group's entrances share ids only sometimes)
            if (std::hypot(l.x - row.y, l.y + row.x) < 50) return true;
        }
        return false;
    };
    for (const auto* rows : {&catalog_, &landmark_assets_})
        for (const CatalogRow& row : *rows) {
            if (m.landmarks.size() >= 160 || held(row)) continue;
            int pick = -1;  // the variant the save knows, else the first with a map row
            for (int id : row.ids) if (pick < 0 && flag({id}, 1)) pick = id;
            for (int id : row.ids) if (pick < 0 && MapInfo(id).found) pick = id;
            add(row.key, pick > 0 ? pick : row.ids.front(), row.ids, row.x, row.y);
            m.landmarks.back().known = false;
        }
    std::sort(m.landmarks.begin(), m.landmarks.end(), [](const Landmark& a, const Landmark& b) {
        return a.known != b.known ? a.known : a.key < b.key;  // (the game's own places first)
    });
    if (m.world) return;
    if (m.map_id > 0) m.map_type = MapInfo(m.map_id).type;  // (DA_WldMapParameter.FastTravelMapTypeEnableMap {Dungeon: 0})
    // Where the player is: the place that is this map (or one of its group: a dungeon's floors); inside a building with a map of
    // its own, the last place found
    for (size_t i = 0; i < m.landmarks.size() && m.here < 0; ++i) {
        const auto& ids = m.landmarks[i].ids;
        if (std::find(ids.begin(), ids.end(), m.map_id) != ids.end()) m.here = int(i);
    }
    for (size_t i = 0; i < m.landmarks.size() && m.here < 0; ++i)
        if (m.landmarks[i].map_id == last_here_) m.here = int(i);
    if (m.here >= 0) last_here_ = m.landmarks[size_t(m.here)].map_id;
}

bool Reader::ReadUi(const EdenDsmodHostApi* host, UiState& u) {
    g_.Set(host);
    u = UiState{};
    if (!Alive(widgets_)) {
        const uint64_t now = NowMs();
        if (now - last_wm_scan_ms_ > 1500) { last_wm_scan_ms_ = now; Scan(); last_scan_ms_ = now; }
        if (!Alive(widgets_)) return false;
    }
    const uint64_t lay = g_.Get<uint64_t>(widgets_.addr + 0x30);  // CPP_EU_GameLayoutSubsystem.PrimaryGameLayout
    if (!lay) return false;
    if (lay != layout_ || layers_.empty()) {  // Layers (+0x3a0): Map<GameplayTag, CommonActivatableWidgetContainerBase*>, element 0x18
        layers_.clear();
        ForEachMap(g_, lay + 0x3a0, 0x18, [&](uint64_t e) {
            layers_.push_back({Name(g_.Get<uint32_t>(e)), g_.Get<uint64_t>(e + 8)});
            return layers_.size() < 32;
        });
        layout_ = lay;
        if (layers_.empty()) return false;
    }
    uint64_t cur = 0;
    if (!g_.Read(lay + 0x540, &cur, sizeof cur)) return false;  // CurrentInputTargetLayer
    for (auto& [tag, stack] : layers_) {
        const int32_t n = g_.Get<int32_t>(stack + 0x190 + 8);  // WidgetList.Num
        if (stack == cur) {
            u.input = tag;
            if (n > 0 && n <= 32) {
                const uint64_t list = g_.Get<uint64_t>(stack + 0x190);
                const uint64_t top = list ? g_.Get<uint64_t>(list + 8ull * (n - 1)) : 0;
                if (top) {
                    const auto& cls = ClassName(g_.Get<uint64_t>(top + 0x10));
                    u.load_menu = cls == "WBP_LoadLayout_C";
                    u.main_menu = tag == "UI.Layer.System" && cls == "WBP_MainMenuLayout_C";
                }
            }
        }
        if (tag == "UI.Layer.Event") u.event = n > 0;
        if (tag == "UI.Layer.Save") u.save = n > 0;
    }
    if (cur && u.input.empty()) u.input = "?";
    u.valid = true;
    return true;
}

// The minimap on the top screen. The field HUD (WBP_FieldLayout_C, the Game layer's widget) holds it in its WBP_MiniMapLayout
// property (+0x5a0, a WBP_MiniMapLayout_C: the map, its frame and its entries); the place name, the tracked quest and the
// button hints are its siblings. UWidget.Visibility is at +0xdc.
constexpr uint64_t kFieldMinimap = 0x5a0, kWidgetVisibility = 0xdc, kLayoutMiniMap = 0x368;
bool Reader::ReadMinimap(const EdenDsmodHostApi* host, Minimap& m, UiState* ui) {
    g_.Set(host);
    m = Minimap{};
    UiState u;
    if (!ReadUi(host, u)) return false;
    if (ui) *ui = u;
    for (auto& [tag, stack] : layers_) {
        if (tag != "UI.Layer.Game") continue;
        const TArr wl = g_.Get<TArr>(stack + 0x190);
        for (int i = 0; i < std::min(wl.num, 8); ++i) {
            const uint64_t w = g_.Get<uint64_t>(wl.data + 8ull * size_t(i));
            const uint64_t wcls = w ? g_.Get<uint64_t>(w + 0x10) : 0;
            if (!wcls || ClassName(wcls) != "WBP_FieldLayout_C") continue;
            const uint64_t mm = g_.Get<uint64_t>(w + kFieldMinimap);
            const uint64_t mcls = mm ? g_.Get<uint64_t>(mm + 0x10) : 0;
            if (!mcls || ClassName(mcls) != "WBP_MiniMapLayout_C" || (g_.Get<uint32_t>(mm + 8) >> 30) & 1) continue;
            m.widget = mm, m.cls = mcls;
            m.vis = g_.Get<uint8_t>(mm + kWidgetVisibility);
            const uint64_t in = g_.Get<uint64_t>(mm + kLayoutMiniMap);
            const uint64_t icls = in ? g_.Get<uint64_t>(in + 0x10) : 0;
            if (icls && ClassName(icls) == "WBP_MiniMap_C") m.inner = in, m.inner_vis = g_.Get<uint8_t>(in + kWidgetVisibility);
            return true;
        }
    }
    return false;
}

// The encounter sensor, as the minimap's WBP_EncountSensor works it out every frame (its widget does not tick while the minimap is
// hidden, so from the same sources): CPP_VM_EncountSensor.bIsDisplay (+0x70; the game's option, whether this map and way of moving
// have encounters) says whether it shows; the progress is 1 - CPP_MapManager.GetEncountMovementLengthParcentage (the distance left
// +0x1a8 over the distance drawn +0x1ac); the level is CPP_DA_EncountSensor.GetEncountLevel's: the first of EncountPercentLevelList
// (+0x50, floats: 0.5, 0.8, 1) not below it, else the last; its look EncountLevelDataList (+0x60, EncountSensorLevelData 0x24 each:
// ColorData {.., LinearColor +0xc}, BlinkSpeed +0x1c, BlinkSize +0x20).
bool Reader::ReadSensor(const EdenDsmodHostApi* host, EncounterSensor& e) {
    g_.Set(host);
    e = EncounterSensor{};
    if (!Alive(map_mgr_) || !Alive(sensor_vm_)) {
        const uint64_t now = NowMs();
        if (Alive(minimap_) && now - last_sensor_scan_ms_ > 3000) last_sensor_scan_ms_ = now, Scan(), last_scan_ms_ = now;
        if (!Alive(map_mgr_) || !Alive(sensor_vm_)) return false;
    }
    if (!(g_.Get<uint8_t>(sensor_vm_.addr + 0x70) & 1)) return true;
    const uint64_t da = g_.Get<uint64_t>(sensor_vm_.addr + 0x68);
    float len[2] = {0, 0};
    if (!da || !g_.Read(map_mgr_.addr + 0x1a8, len, sizeof len) || !(len[1] > 0) || !std::isfinite(len[0])) return true;
    const float v = 1.0f - len[0] / len[1];
    const TArr thr = g_.Get<TArr>(da + 0x50), lv = g_.Get<TArr>(da + 0x60);
    if (!thr.data || thr.num <= 0 || thr.num > 16 || !lv.data || lv.num <= 0 || lv.num > 16) return true;
    float t[16];
    if (!g_.Read(thr.data, t, 4ull * size_t(thr.num))) return true;
    int level = thr.num - 1;
    for (int i = 0; i < thr.num; ++i)
        if (t[i] >= v) { level = i; break; }
    if (level >= lv.num) return true;
    float d[9];
    if (!g_.Read(lv.data + 0x24ull * size_t(level), d, sizeof d)) return true;
    e.level = level, e.progress = std::clamp(v, 0.0f, 1.0f);
    e.r = d[3], e.g = d[4], e.b = d[5], e.a = d[6], e.speed = d[7], e.size = d[8];
    return true;
}

// The conversation. The game's backlog (CPP_BacklogSubsystem +0x30: TArray<BacklogData 0x48>, SpeakerName FText +0, Text FText +0x10)
// keeps the newest 30 lines; the line in the talk window is its newest. A talk window is up when the Event layer holds a talk layout
// (a CPP_WBP_Talk: WindowManager +0x598) with its window (+0x190, a CPP_WBP_TalkWindow).
constexpr uint64_t kBacklogList = 0x30, kBacklogStride = 0x48, kTalkWm = 0x598, kWmWindow = 0x190;
bool Reader::ReadTalk(const EdenDsmodHostApi* host, TalkState& t, bool scan) {
    g_.Set(host);
    t = TalkState{};
    UiState u;
    ReadUi(host, u);
    t.load_menu = u.valid && u.load_menu;
    if (u.valid && u.event)
        for (auto& [tag, stack] : layers_) {
            if (tag != "UI.Layer.Event") continue;
            const TArr wl = g_.Get<TArr>(stack + 0x190);
            for (int i = 0; i < std::min(wl.num, 8); ++i) {
                const uint64_t w = g_.Get<uint64_t>(wl.data + 8ull * size_t(i));
                const uint64_t cls = w ? g_.Get<uint64_t>(w + 0x10) : 0;
                if (!cls || !IsA(cls, "CPP_WBP_Talk")) continue;
                const uint64_t wm = g_.Get<uint64_t>(w + kTalkWm);
                const uint64_t win = wm ? g_.Get<uint64_t>(wm + kWmWindow) : 0;
                if (!win) continue;
                t.active = true;
            }
        }
    if (!Alive(backlog_)) {
        const uint64_t now = NowMs();
        if (scan && now - last_wm_scan_ms_ > 1500) { last_wm_scan_ms_ = now; Scan(); last_scan_ms_ = now; }
        if (!Alive(backlog_)) return false;
    }
    TArr bl{};
    if (!g_.Read(backlog_.addr + kBacklogList, &bl, sizeof bl)) return false;
    if (bl.num < 0 || bl.num > 30 || (bl.num && !bl.data)) return false;
    for (int i = 0; i < bl.num; ++i) {
        const uint64_t e = bl.data + kBacklogStride * uint64_t(i);
        t.backlog.push_back({FTextString(e, 128), FTextString(e + 0x10, 1024)});
    }
    t.valid = true;
    return true;
}

bool Reader::TravelAsset(const EdenDsmodHostApi* host, uint64_t& da, uint64_t& cls) {
    g_.Set(host);
    if (!Alive(wld_param_)) {
        const uint64_t now = NowMs();
        if (now - last_wm_scan_ms_ > 1500) { last_wm_scan_ms_ = now; Scan(); last_scan_ms_ = now; }
        if (!Alive(wld_param_)) return false;
    }
    da = wld_param_.addr, cls = wld_param_.cls;
    return true;
}

bool Reader::ItemAssets(const EdenDsmodHostApi* host, uint64_t& action, uint64_t& action_cls, uint64_t& target, uint64_t& target_cls) {
    g_.Set(host);
    if (!Alive(skill_action_)) {
        const uint64_t now = NowMs();
        if (now - last_wm_scan_ms_ > 1500) { last_wm_scan_ms_ = now; Scan(); last_scan_ms_ = now; }
        if (!Alive(skill_action_)) return false;
    }
    action = skill_action_.addr, action_cls = skill_action_.cls;
    const bool t = Alive(skill_targeting_);
    target = t ? skill_targeting_.addr : 0, target_cls = t ? skill_targeting_.cls : 0;
    return true;
}

int Reader::PlayerMapId(const EdenDsmodHostApi* host) {
    g_.Set(host);
    return Alive(minimap_) ? g_.Get<int32_t>(minimap_.addr + kMiniPropKey) : -1;
}

bool Reader::ReadWorldMenu(const EdenDsmodHostApi* host, WorldMenu& w, bool scan) {
    g_.Set(host);
    w = WorldMenu{};
    if (scan && !(Alive(wld_vm_) && Alive(wld_list_) && Alive(dialogs_) && Alive(main_vm_))) {
        const uint64_t now = NowMs();
        if (now - last_wm_scan_ms_ > 700) {
            last_wm_scan_ms_ = now;
            Scan();
            last_scan_ms_ = now;
        }
    }
    if (Alive(dialogs_)) w.dialog = g_.Get<uint64_t>(dialogs_.addr + 0x40) != 0;  // DialogWidget
    if (Alive(main_vm_)) {  // SceneDataStack (+0x80): the main menu's scenes, empty when it is closed
        const int32_t n = g_.Get<int32_t>(main_vm_.addr + 0x80 + 8);
        w.main_menu = n > 0 && n < 64 ? n : 0;
    }
    if (!Alive(wld_vm_) || !Alive(wld_list_)) return false;
    w.found = true;
    w.list_open = Name(g_.Get<uint32_t>(wld_vm_.addr + 0x180)) == "UI.WldMap.Scene.Location";  // SceneTag
    w.focus = g_.Get<int32_t>(wld_vm_.addr + 0x3a0 + 0x18);  // FocusObjectData.RelatedMapId
    w.can_travel = g_.Get<uint8_t>(wld_vm_.addr + 0x408) & 1;  // FastTravelBehavior.bCanTravel
    w.travel_dialog = Name(g_.Get<uint32_t>(wld_vm_.addr + 0x40c));  // FastTravelBehavior.DialogTag
    w.category = g_.Get<uint32_t>(wld_list_.addr + 0x90) != 0;  // DisplayCategory (None: the map is closed)
    TArr ids = g_.Get<TArr>(wld_list_.addr + 0xa8);  // DisplayLandmarkIdList
    if (ids.data && ids.num > 0 && ids.num < 256) {
        w.list.resize(size_t(ids.num));
        if (!g_.Read(ids.data, w.list.data(), w.list.size() * 4)) w.list.clear();
    }
    return true;
}

namespace {
// The game's interact tags (Field.Object.Interact.Type.*) and the minimap icon each shows (UI/Textures/Icon/MAP).
const char* IconForTag(const std::string& tag) {
    // The game's own binding, exactly (DA_MapIconBinding.InteractBindMap: interact tag -> UI.Map.Icon.*, then DT_MapEntryIcon's
    // texture for that tag). Types it binds to Null or to Point (Talk: no texture) show nothing, as on its minimap
    // (DA_MiniMapEntry.bHideElementWithoutIcon): plain Check, Check.Field, Gimmick, Transition, Treasure, Talk.
    static const std::pair<const char*, const char*> kTags[] = {
        {"Check.Map", "ICON_MAP_L_Check"},          {"Check.Point", "ICON_MAP_L_Check"},
        {"Colosseum.Boss", "ICON_MAP_L_ColosseumRank"}, {"Colosseum.Hunt", "ICON_MAP_L_ColosseumRank"},
        {"Colosseum.Rank", "ICON_MAP_L_ColosseumRank"}, {"Landmark", "ICON_MAP_L_Town"},
        {"MythicalBeast", "ICON_MAP_L_Beast"},      {"Save", "ICON_MAP_L_SavePoint"},
        {"Shop.Accessory", "ICON_MAP_L_AccessoryShop"}, {"Shop.Armor", "ICON_MAP_L_Armar"},
        {"Shop.Bank", "ICON_MAP_L_Check"},          {"Shop.Chocobo", "ICON_MAP_L_Chocobo"},
        {"Shop.DLC", "ICON_MAP_L_DLCshop"},         {"Shop.Fortunetelling", "ICON_MAP_L_Check"},
        {"Shop.Inn", "ICON_MAP_L_Bed"},             {"Shop.Music", "ICON_MAP_L_Check"},
        {"Shop.Race", "ICON_MAP_L_Check"},          {"Shop.Tool", "ICON_MAP_L_Shop"},
        {"Shop.Vision", "ICON_MAP_L_VisionUpdate"}, {"Shop.Weapon", "ICON_MAP_L_Weapon"},
        {"Transition.Event", "ICON_MAP_L_Interact"},
    };
    const std::string pre = "Field.Object.Interact.Type.";
    if (tag.rfind(pre, 0) != 0) return nullptr;
    const std::string t = tag.substr(pre.size());
    for (auto& [k, icon] : kTags)
        if (t == k) return icon;
    return nullptr;
}
} // namespace

// The quests (CPP_QuestSubsystem +0x38 QuestDataMap: Map<int, QuestData(0x98)>, element 0xa8). In QuestData: ID +0x10,
// Category +0x14 (EQuestCategory: 1 Main, 2 Sub, 3 Mini), Progression +0x68 (EQuestProgression: 1 Start, 2 Progress, 3 Complete).
// The journal: every quest of QuestDataMap (Map<int, QuestData 0x98>: value +8, element 0xa8). Its texts are read again only
// when the quest moves on (its progression or the length of its summary list).
void Reader::ReadQuestList(GameState& s) {
    if (!Alive(quest_sub_)) return;
    s.tracked_quest = g_.Get<int32_t>(quest_sub_.addr + 0x9c);  // PreferredQuestId
    const uint64_t now = NowMs();
    if (now - last_quest_list_ms_ >= 1000 || quest_list_.empty()) {
        last_quest_list_ms_ = now;
        std::vector<Quest> list;
        ForEachMap(g_, quest_sub_.addr + 0x38, 0xa8, [&](uint64_t e) {
            const uint64_t v = e + 8;
            uint8_t q[0x98];
            if (!g_.Read(v, q, sizeof q)) return true;
            Quest k;
            std::memcpy(&k.id, q + 0x10, 4);
            std::memcpy(&k.priority, q + 0x0c, 4);
            k.cat = q[0x14], k.prog = q[0x68];
            k.can_track = q[0x08] & 1, k.tracked = q[0x80] & 1;
            if (k.id <= 0 || k.cat < 1 || k.cat > 3 || k.prog > 3) return true;
            TArr sum{};
            std::memcpy(&sum, q + 0x58, sizeof sum);
            QuestTexts& t = quest_texts_[k.id];
            // (read again while the name is missing: the game loads a quest's texts some time after the quest itself)
            if (t.prog != k.prog || t.summaries != sum.num || (t.q.name.empty() && now - t.read_ms >= 3000)) {
                t.prog = k.prog, t.summaries = sum.num, t.read_ms = now;
                // (names are drawn plain: their markup, if any, is dropped; the story keeps it for the page to draw)
                t.q.name = PlainText(FTextString(v + 0x18)), t.q.subtitle = PlainText(FTextString(v + 0x28)), t.q.place = PlainText(FTextString(v + 0x38));
                t.q.name_ns.clear(), t.q.name_src.clear();
                if (t.q.name.empty()) StringTableSource(v + 0x18, t.q.name_ns, t.q.name_src);
                t.q.desc = FTextString(v + 0x48, 2048);
                t.q.log.clear();
                for (int32_t i = std::max(0, sum.num - 24); sum.data && i < sum.num; ++i) {  // the newest 24 (the last one holds the most)
                    std::string line = FTextString(sum.data + 0x10ull * uint32_t(i), 2048);
                    if (!line.empty()) t.q.log.push_back(std::move(line));
                }
                t.q.log = StoryEntries(t.q.log);  // (the story so far, once)
            }
            k.name_ns = t.q.name_ns, k.name_src = t.q.name_src;
            k.name = t.q.name, k.subtitle = t.q.subtitle, k.place = t.q.place, k.desc = t.q.desc, k.log = t.q.log;
            list.push_back(std::move(k));
            return list.size() < 1024;
        });
        quest_list_ = std::move(list);
    }
    s.quests = quest_list_;
    for (Quest& k : s.quests) k.tracked = k.id == s.tracked_quest;
}

bool Reader::QuestSystem(const EdenDsmodHostApi* host, uint64_t& sub, uint64_t& cls) {
    g_.Set(host);
    if (!Alive(quest_sub_)) return false;
    sub = quest_sub_.addr, cls = quest_sub_.cls;
    return true;
}

bool Reader::ReadQuests() {
    preferred_quest_ = quest_sub_.addr ? g_.Get<int32_t>(quest_sub_.addr + 0x9c, -1) : -1;  // PreferredQuestId (it can change any time)
    const uint64_t now = NowMs();
    const bool due = now - last_quest_ms_ >= 1000;  // (an empty list is read again every tick, but only the clock counts as fresh)
    if (!due && !quests_.empty()) return false;
    if (due) last_quest_ms_ = now;
    quests_.clear();
    if (!quest_sub_.addr) return due;
    ForEachMap(g_, quest_sub_.addr + 0x38, 0xa8, [&](uint64_t e) {
        uint8_t q[0x70];
        if (!g_.Read(e + 8, q, sizeof q)) return true;
        int32_t id;
        std::memcpy(&id, q + 0x10, 4);
        if (id > 0 && q[0x14] <= 3 && q[0x68] <= 3) quests_[id] = {q[0x14], q[0x68]};
        return quests_.size() < 4096;
    });
    return due;
}

int Reader::GoalKind(const int32_t* ids, int n, bool marked, bool& tracked) const {
    // its quests in progress: the main story's, side quests' (Sub, Mini); the marked one with unknown quests counts as the story's.
    // A side quest the player has not taken (progression 0) that this NPC's entry names: its giver. The game's quest table holds a
    // side quest only once the game has opened it (the story's chapters are all there ahead of time, so they never count).
    bool main_on = false, side_on = false, known = false, avail = false;
    tracked = false;
    for (int i = 0; i < n; ++i) {
        auto it = quests_.find(ids[i]);
        if (it == quests_.end()) continue;
        const QuestInfo q = it->second;
        const bool on = q.prog == 1 || q.prog == 2;
        known = true;
        if (q.cat == 1) main_on = main_on || on;
        else if (q.cat == 2 || q.cat == 3) side_on = side_on || on, avail = avail || q.prog == 0;
        if (on && ids[i] == preferred_quest_) tracked = true;
    }
    if (marked && !known) main_on = true;
    return (main_on ? 1 : 0) | (side_on ? 2 : 0) | (avail ? 4 : 0);  // bits: 1 main, 2 side, 4 a side quest to take
}

// One marker per spot (an NPC can be both a main and a side quest's), at most max: the tracked quest's first, then the story's
// (gold, drawn over the others), then the other side quests'
void AddGoal(std::vector<MapState::Goal>& goals, double x, double y, int kind, bool tracked, double near, double z) {
    for (auto& g : goals)
        if (std::abs(g.x - x) < near && std::abs(g.y - y) < near) {
            g.main = g.main || (kind & 1), g.side = g.side || (kind & 2), g.tracked = g.tracked || tracked, g.avail = g.avail || (kind & 4);
            return;
        }
    goals.push_back({x, y, z, (kind & 1) != 0, (kind & 2) != 0, tracked, (kind & 4) != 0});
}
void RankGoals(std::vector<MapState::Goal>& goals, size_t max) {
    std::stable_sort(goals.begin(), goals.end(), [](const MapState::Goal& a, const MapState::Goal& b) {
        const bool ga = a.main || a.side, gb = b.main || b.side;  // (quests to take after the ones under way)
        return ga != gb ? ga : a.tracked != b.tracked ? a.tracked : a.main > b.main;
    });
    if (goals.size() > max) goals.resize(max);
    // the story's first among the kept ones, so the gold one is drawn over the others
    std::stable_sort(goals.begin(), goals.end(), [](const MapState::Goal& a, const MapState::Goal& b) { return a.main > b.main; });
}

namespace {
// In the current area's box, or in a capture the minimap draws (each covers a square of side max(bw, bh), as the module draws it)
bool OnDrawnMap(const MapState& m, double x, double y) {
    if (!(m.bw > 0)) return true;
    if (std::abs(x - m.wx) <= m.bw / 2 && std::abs(y - m.wy) <= m.bh / 2) return true;
    for (const MapState::Layer& l : m.layers) {
        const double sd = std::max(l.bw, l.bh);
        if (sd > 0 && std::abs(x - l.wx) <= sd / 2 && std::abs(y - l.wy) <= sd / 2) return true;
    }
    return false;
}
} // namespace

// The minimap's entries (CPP_MiniMapSubsystem.EntryDataMap): the interact tag says what it is, the reference actor where it is.
// Only the current area's (indoors, the town's entries stay in the map), and never treasure: the game's map does not show it.
// An entry is an objective when the game marks it as the quest target, or when one of its quests (FieldObjectCoreData
// RelatedQuestIdList) is a quest in progress. Every entry is looked at (the cap applies after ranking, so the tracked quest's
// marker is never the one left out).
void Reader::ReadIcons(MapState& m) {
    // Map<int, MiniMapEntryData(0xd8)>: value +8, element 0xe8. In the value: ObjectData +0x60 (FieldObjectData: InteractTag +0x10,
    // RelatedQuestIdList +0x20, ReferenceActor soft pointer +0x30, whose FWeakObjectPtr is {index, serial}), BelongAreaId +0xb8,
    // bIsMarkedQuestTarget +0xbc.
    constexpr size_t kMaxGoals = 16;
    m.goals.clear();
    std::vector<WorldSpot> spots;
    ForEachMap(g_, minimap_.addr + 0xc0, 0xe8, [&](uint64_t e) {
        const uint64_t v = e + 8;
        struct { int32_t area; uint8_t goal; } tail{};
        if (!g_.Read(v + 0xb8, &tail, 5)) return true;
        // Property (MiniMapEntryProperty) +0: bIsValid, +1 bDefaultDisplay. The game's minimap makes no widget for an entry
        // without bDefaultDisplay (the medals lying about, some story points), so it never shows their icon.
        const bool shown = g_.Get<uint8_t>(v + 1) & 1;
        int32_t ids[16];
        int nids = 0;
        TArr rel = g_.Get<TArr>(v + 0x60 + 0x20);
        if (rel.data && rel.num > 0 && rel.num <= 16 && g_.Read(rel.data, ids, 4ull * size_t(rel.num))) nids = rel.num;
        bool tracked = false;
        const int kind = GoalKind(ids, nids, tail.goal & 1, tracked);
        const char* icon = nullptr;
        if (!m.world && shown) {
            const std::string itag = Name(g_.Get<uint32_t>(v + 0x60 + 0x10));
            icon = IconForTag(itag);
            if (!icon && itag == "Field.Object.Interact.Type.Talk") icon = kDotIcon;  // (also under a quest giver's "!", as the game)
        }
        const bool quest_place = m.world && (nids > 0 || (tail.goal & 1));  // (kept for the world view from a town)
        if (!icon && !kind && !quest_place) return true;
        // (area 0 is one too: a town drawn in several captures has its areas 0 and up; the interiors' entries are far away)
        if (!m.world && tail.area > 0 && m.area_id >= 0 && tail.area != m.area_id) return true;
        struct { int32_t index, serial; } weak{};
        if (!g_.Read(v + 0x60 + 0x30, &weak, sizeof weak)) return true;
        const uint64_t actor = Resolve(weak.index, weak.serial);
        const uint64_t root = actor ? g_.Get<uint64_t>(actor + kActorRoot) : 0;
        struct { double x, y, z; } loc{};
        if (!root || !g_.Read(root + kSceneWorldLoc, &loc, sizeof loc) || !std::isfinite(loc.x) || !std::isfinite(loc.y)) return true;
        const double x = loc.y, y = -loc.x;
        // an entry without an area: keep it when it lies on the map the companion draws, the current area's box or another capture
        // the game's minimap shows here (Olderion is four: the player walks across them while the game names one area)
        if (!m.world && tail.area <= 0 && !OnDrawnMap(m, x, y)) return true;
        if (kind) AddGoal(m.goals, x, y, kind, tracked, 50, loc.z);
        if (quest_place) spots.push_back({x, y, std::vector<int32_t>(ids, ids + nids), (tail.goal & 1) != 0});
        if (icon) m.icons.push_back({x, y, loc.z, icon});  // (Frame drops the duplicates, then keeps the manifest's 64 markers)
        return true;  // every entry: a dense town's icons must not cut off the objectives after them
    });
    RankGoals(m.goals, kMaxGoals);
    if (m.world) world_spots_ = std::move(spots);
}

// The world map's objectives in any map. Out on it, its own entries; in a town or dungeon, the places kept from the last time on
// it, and the world map's table of places (StaticFieldObjectData: RelatedQuestIdList +0x20, as FieldObjectCoreData's), each
// looked at again against the quests as they are now.
void Reader::ReadWorldGoals(MapState& m) {
    constexpr size_t kMaxGoals = 16;
    m.world_goals.clear();
    if (m.world) {
        m.world_goals = m.goals;
        return;
    }
    for (const WorldSpot& sp : world_spots_) {
        bool tracked = false;
        const int kind = GoalKind(sp.ids.data(), int(sp.ids.size()), sp.marked, tracked) & 3;  // (givers: on the local map only)
        if (kind) AddGoal(m.world_goals, sp.x, sp.y, kind, tracked, 600);
    }
    if (Alive(wld_sub_))
        ForEachMap(g_, wld_sub_.addr + 0x48, 0x60, [&](uint64_t e) {
            const uint64_t v = e + 8;
            TArr rel = g_.Get<TArr>(v + 0x20);
            int32_t ids[16];
            struct { double x, y, z; } loc{};
            if (!rel.data || rel.num <= 0 || rel.num > 16 || !g_.Read(rel.data, ids, 4ull * size_t(rel.num))) return true;
            if (!g_.Read(v + 0x30, &loc, sizeof loc) || !std::isfinite(loc.x) || !std::isfinite(loc.y)) return true;
            bool tracked = false;
            const int kind = GoalKind(ids, rel.num, false, tracked) & 3;  // (only ids the quest table knows count; no givers)
            if (kind) AddGoal(m.world_goals, loc.y, -loc.x, kind, tracked, 600);  // (the same town as a kept entry: one marker)
            return true;
        });
    RankGoals(m.world_goals, kMaxGoals);
}

namespace {
// CPP_UnitParameter from the unit id to the break gauge in one read: id +0xf8 .. HP +0x10c, MP +0x110, BP +0x114
// (UNIT_PARAMETER's order, the live object 0xc8 further on: Level 0x38 -> 0x100, HitPoint 0x44 -> 0x10c, Breakpoint 0x4c -> 0x114,
// MaxBreakPoint 0x60 -> 0x128)
struct UpHead {
    int32_t id, pad0, level, pad1, pad2, hp, mp, bp;
};
static_assert(sizeof(UpHead) == 0x20 && offsetof(UpHead, hp) == kUpHp - kUpId && offsetof(UpHead, level) == kUpLevel - kUpId);
constexpr uint64_t kUpMaxBp = 0x128;
// The unit's table row (UNIT_PARAMETER) is held at +0xc8: its FaceIconId (+0x188) and IsBoss (+0x150)
constexpr uint64_t kUpRow = 0xc8, kUpFaceIcon = kUpRow + 0x188, kUpIsBoss = kUpRow + 0x150;
void SetBreak(BattleUnit& b, int bp, int max_bp) {
    b.bp = bp, b.max_bp = max_bp;
    b.staggered = b.enemy && b.hp > 0 && max_bp > 0 && max_bp < 1000000 && bp <= 0;
}
constexpr uint64_t kBtlVisionOwner = 0x370;  // CPP_BtlUnitParameter.m_pVisionOwner: a vision fights for its owner's side
} // namespace

void Reader::ReadBattle(GameState& s) {
    const uint64_t um = g_.Get<uint64_t>(battle_.addr + kBtlUnitMgr);
    if (!um) return;
    TArr list = g_.Get<TArr>(um + kBtlUnitList);
    if (list.num <= 0 || list.num > 32) return;
    std::vector<uint64_t> units(size_t(list.num));
    if (!g_.Read(list.data, units.data(), units.size() * 8)) return;
    std::vector<BattleUnit> allies, enemies;
    std::unordered_map<uint64_t, bool> ally_unit;  // CPP_BtlUnit -> on the party's side
    struct Pending { BattleUnit b; uint64_t owner; };
    std::vector<Pending> visions;
    for (uint64_t u : units) {
        const uint64_t param = u ? g_.Get<uint64_t>(u + kBtlUnitParam) : 0;
        if (!param) continue;
        UpHead hd{};
        if (!g_.Read(param + kUpId, &hd, sizeof hd)) continue;
        BattleUnit b;
        b.param = param;
        b.unit = u;
        b.id = hd.id;
        b.hp = hd.hp;
        b.mp = hd.mp;
        int mx[3] = {-1, -1, -1};
        g_.Read(param + kUpMaxHp, mx, sizeof mx);
        b.max_hp = mx[0];
        b.max_mp = mx[1];
        b.max_bp = g_.Get<int32_t>(param + kUpMaxBp);
        b.bp = hd.bp;
        if (b.id <= 0 || b.hp < 0 || b.hp > 10000000) continue;
        b.face = g_.Get<int32_t>(param + kUpFaceIcon);
        if (b.face < 0 || b.face > 99999) b.face = 0;
        b.boss = g_.Get<uint8_t>(param + kUpIsBoss) & 1;
        b.level = hd.level > 0 && hd.level < 1000 ? hd.level : -1;
        b.enemy = !(s.guest && b.id == s.guest);  // a guest (a temporary ally) is not in the save's unit list
        for (auto& x : s.units)
            if (x.id == b.id) {
                b.enemy = false;
                if (x.max_hp > 0) b.max_hp = std::max(b.max_hp, x.max_hp);
                if (x.max_mp > 0) b.max_mp = std::max(b.max_mp, x.max_mp);
            }
        const uint64_t owner = g_.Get<uint64_t>(param + kBtlVisionOwner);
        if (b.enemy && owner) { visions.push_back({b, owner}); continue; }
        if (b.enemy && b.id >= 10000 && b.id < 14000) b.enemy = false;  // an esper the party summoned (a vision's id, no owner): the party's
        ally_unit[u] = !b.enemy;
        SetBreak(b, b.bp, b.max_bp);
        (b.enemy ? enemies : allies).push_back(b);
    }
    for (auto& v : visions) {  // a vision equipped to a party member stands with the party, beside its owner
        auto it = ally_unit.find(v.owner);
        // (an owner not among the units: a summon of the party's when its id is a vision's, as above)
        v.b.enemy = it != ally_unit.end() ? !it->second : !(v.b.id >= 10000 && v.b.id < 14000);
        if (!v.b.enemy) v.b.owner = v.owner;
        SetBreak(v.b, v.b.bp, v.b.max_bp);
        (v.b.enemy ? enemies : allies).push_back(v.b);
    }
    // the party in its own order (the game's formation), then anyone else on its side
    // (a vision ranks as its owner, after it)
    std::unordered_map<uint64_t, int> id_of;
    for (auto& a : allies) id_of[a.unit] = a.id;
    std::stable_sort(allies.begin(), allies.end(), [&](const BattleUnit& a, const BattleUnit& b) {
        auto rank = [&](const BattleUnit& u) {
            const int id = u.owner && id_of.count(u.owner) ? id_of[u.owner] : u.id;
            return int(std::find(s.party.begin(), s.party.end(), id) - s.party.begin()) * 2 + (u.owner ? 1 : 0);
        };
        return rank(a) < rank(b);
    });
    const MemRead read = [&](uint64_t at, void* out, size_t n) { return g_.Read(at, out, n); };
    for (auto& e : enemies) e.aff = ReadAffinities(e.param + kUpRow, affinity_layout_, read), e.race = ReadRace(e.param + kUpRow, affinity_layout_, read);
    for (auto* side : {&enemies, &allies})
        for (BattleUnit& b : *side) b.status_ok = ReadStatusList(b.param, status_info_, status_stride_, read, b.status);
    s.battle = std::move(enemies);
    s.battle.insert(s.battle.end(), allies.begin(), allies.end());
    s.in_battle = !s.battle.empty();
}

// The unit table's stats of the save's monsters (and of the enemies fought now), for the Bestiary and the battle cards, from the
// save's load on. A row's id is at +0x30 (the live unit's id +0xf8 and its row held at +0xc8; checked live, 30:11). Each live
// enemy's row is still compared with its table row (RowMatches): the table is refused for this launch at the first that does not
// match.
bool Reader::LoadUnitRows() {
    constexpr uint64_t kRowId = kUpId - kUpRow, kRowSaveId = 0x34;  // (UNIT_PARAMETER SortId +0x30: the live unit's id; SaveId +0x34)
    if (!unit_table_) return false;
    if (unit_rows_.empty()) {
        ForEachMap(g_, unit_table_ + kDataTableRows, 0x18, [&](uint64_t e) {
            if (const uint64_t row = g_.Get<uint64_t>(e + 8)) unit_rows_[g_.Get<int32_t>(row + kRowId)] = row;
            return unit_rows_.size() < 16384;
        });
        save_units_.clear();
        for (const auto& [id, row] : unit_rows_) save_units_[g_.Get<int32_t>(row + kRowSaveId)].push_back(id);
        for (auto& [sid, ids] : save_units_) std::sort(ids.begin(), ids.end());
    }

    return !unit_rows_.empty();
}

// The save's records come by SaveId: each goes to every unit that shares it, so that a monster's card (by its unit id) finds its own
// record, and the Bestiary's saved list shows the monster the record is of (the unit whose id is the SaveId, else the lowest), not
// whichever unit happens to have the SaveId as its id. A record no unit has stays under its SaveId, where no unit is filed.
void Reader::RecordsByUnit(GameState& s) {
    if (!s.records_ok || table_refused_ || !LoadUnitRows()) return;
    std::map<int, EnemyRecord> out, unfiled;
    for (const auto& [sid, r] : s.records) {
        const auto u = save_units_.find(sid);
        if (u == save_units_.end() || u->second.empty()) { unfiled[sid] = r; continue; }
        const bool own = std::find(u->second.begin(), u->second.end(), sid) != u->second.end();
        const int rep = own ? sid : u->second.front();
        for (int id : u->second) {
            EnemyRecord x = r;
            x.save_id = sid, x.primary = id == rep;
            out[id] = x;
        }
    }
    for (const auto& [sid, r] : unfiled) out.emplace(sid, r);
    s.records = std::move(out);
}

void Reader::ReadTableEnemies(GameState& s) {
    constexpr uint64_t kRowId = kUpId - kUpRow;
    static_assert(kRowId == 0x30 && kUpLevel - kUpRow == 0x38 && kUpMaxHp - kUpRow == 0x58);  // (RowMatches, TableEnemy)
    if (!unit_table_ || !s.records_ok || table_refused_) return;

    LoadUnitRows();

    // the guard: a live enemy's row is a copy of its table row (each enemy checked once)
    const MemRead read = [&](uint64_t at, void* out, size_t n) { return g_.Read(at, out, n); };
    for (const BattleUnit& b : s.battle) {
        const auto r = unit_rows_.find(b.id);
        if (!b.enemy || r == unit_rows_.end() || !table_checked_.insert(b.id).second) continue;
        table_refused_ = !RowMatches(b.param + kUpRow, r->second, affinity_layout_, read);
        if (table_refused_) return;
    }

    // each monster the save knows, read once (again when the difficulty changes)
    if (s.difficulty != table_difficulty_) table_cache_.clear(), table_difficulty_ = s.difficulty;
    const bool rescanned = table_description_scan_ms_ != last_scan_ms_;
    for (const auto& [id, rec] : s.records) {
        const bool fighting = std::any_of(s.battle.begin(), s.battle.end(), [&](const BattleUnit& b) { return b.enemy && b.id == id; });
        if (!rec.analyzed && rec.defeats <= 0 && !fighting) continue;
        auto c = table_cache_.find(id);
        const bool fresh = c == table_cache_.end();
        if (fresh || (rescanned && affinity_layout_.description && c->second.description.empty() && c->second.description_src.empty())) {
            const auto r = unit_rows_.find(id);
            const uint64_t row = r == unit_rows_.end() ? 0 : r->second;
            if (fresh) c = table_cache_.emplace(id, TableEnemy(id, row, affinity_layout_, table_hp_ok_, s.difficulty, read)).first;

            // a previously unavailable string table may now have been discovered
            if (row && affinity_layout_.description) {
                BestiaryEntry& entry = c->second;
                entry.description = FTextString(row + 0x20, 512);
                if (entry.description.empty()) StringTableSource(row + 0x20, entry.description_ns, entry.description_src);
            }
        }
        s.table_enemies[id] = c->second;
    }
    table_description_scan_ms_ = last_scan_ms_;

    // the enemies fought now: their base EXP and gil from the table (the Bestiary keeps them after the battle)
    for (BattleUnit& b : s.battle) {
        const auto t = s.table_enemies.find(b.id);
        if (b.enemy && t != s.table_enemies.end()) b.exp = t->second.exp, b.gil = t->second.gil, b.drops = t->second.drops;
    }
}

bool Reader::RefreshBattle(const EdenDsmodHostApi* host, GameState& s) {
    g_.Set(host);
    for (BattleUnit& b : s.battle) {
        UpHead hd{};
        if (!b.param || !g_.Read(b.param + kUpId, &hd, sizeof hd) || hd.id != b.id || hd.hp < 0 || hd.hp > 10000000) return false;
        b.hp = hd.hp;
        b.mp = hd.mp;
        SetBreak(b, hd.bp, b.max_bp);
    }
    return true;
}

namespace {
// CPP_VM_BtlCmd (reflection): CommandStack TArray<BtlCmdStackData 0x68> +0x88, FocusCmdData (BtlCmd_EntryValue) +0x100, bDisplayCmd +0x199.
// BtlCmdStackData: state +0, ActionKey {u8 category +4, int id +8}, Index +0xc, EntryIndex +0x18. BtlCmd_EntryValue: state +0,
// EntryIndex +4, Value.ActionKey +8, Value.TargetIdList +0x10. A list (CPP_BtlCmdListBase): BaseStackData +0x30, ActionKeyList +0x98.
constexpr uint64_t kVmStack = 0x88, kVmFocus = 0x100, kVmDisplay = 0x199;
constexpr uint64_t kListKeys = 0x98;  // (a list's BtlCmdVM is at +0x28)
constexpr uint64_t kUnitVmParam = 0x1a0, kUnitVmTarget = 0x1ba;  // CPP_VM_BtlUnitParam: BtlUnitParam, TargetSelectState
constexpr uint64_t kUnitVmAnalyzed = 0x1b8, kUnitVmElemResist = 0x100;  // its bIsAnalyzed, and CPP_VM_UnitParam.ElemResistDataList
// CPP_VM_UnitParam.HitPointVM (a CPP_VM_Point: CurrentPoint +0xb8, MaxPoint +0xbc). Its MaxPoint is the max HP the game shows (with the
// battle's level scaling and the equipment); the unit parameter's own +0x120 is the bare value (an enemy's 300 where the game shows 480)
constexpr uint64_t kUnitVmHpVm = 0x90, kPointMax = 0xbc;
struct Focus {
    uint8_t state, pad[3];
    int32_t entry;
    uint8_t cat, pad2[3];
    int32_t id;
    TArr targets;
};
static_assert(sizeof(Focus) == 0x20);
} // namespace

// The cheap part, every refresh: whether the window is up, the cursor and focused entry, the path, whose turn, the targets
void Reader::ReadMenuHead(GameState& s) {
    BattleMenu& mn = s.menu;
    const uint64_t vm = mn.vm;
    mn.open = g_.Get<uint8_t>(vm + kVmDisplay) & 1;
    Focus f{};
    if (!g_.Read(vm + kVmFocus, &f, sizeof f)) { mn.open = false; return; }
    mn.cursor = f.entry;
    mn.focus = {f.cat, f.id};
    mn.path.clear();
    TArr st = g_.Get<TArr>(vm + kVmStack);
    if (st.num > 0 && st.num <= 8) {
        std::vector<uint8_t> b(size_t(st.num) * 0x68);
        if (g_.Read(st.data, b.data(), b.size()))
            for (int i = 0; i < st.num; ++i) {
                ActionRef r;
                r.cat = b[size_t(i) * 0x68 + 4];
                std::memcpy(&r.id, &b[size_t(i) * 0x68 + 8], 4);
                if (r.id) mn.path.push_back(r);
            }
    }
    // CPP_BtlUnitManager: m_pCmdSelectUnit +0x38 (whose command). (Its m_TargetUnitList is filled once a target is confirmed
    // and kept into the next turn: not the pointer.)
    mn.actor = 0;
    mn.targets.clear();
    mn.sub.clear();
    if (mn.units) {
        const uint64_t sel = g_.Get<uint64_t>(mn.units + 0x38);
        for (auto& b : s.battle)
            if (sel && b.unit == sel) mn.actor = b.id;
    }
    // Choosing a target: the path ends in an action (a skill, Attack, Defend, an item), not a command list (cat 1, id < 1000)
    const bool action = !mn.path.empty() && !(mn.path.back().cat == 1 && mn.path.back().id < 1000);
    mn.state = mn.open && action ? 1 : 0;
    if (!mn.state) return;
    // The pointer: each unit's CPP_VM_BtlUnitParam.TargetSelectState (+0x1ba: 1 Main, the pointed unit; 2 Sub, the area's others)
    bool missing = false;
    for (auto& b : s.battle) {
        auto it = unit_vms_.find(b.param);
        if (it == unit_vms_.end() || g_.Get<uint64_t>(it->second + kUnitVmParam) != b.param) { missing = true; continue; }
        const uint8_t t = g_.Get<uint8_t>(it->second + kUnitVmTarget);
        if (t == 1) mn.targets.push_back(b.unit);
        else if (t == 2) mn.sub.push_back(b.unit);
    }
    const uint64_t now = NowMs();
    if (missing && now - last_vm_find_ms_ > 500) last_vm_find_ms_ = now, FindUnitVms(s);
}

// The battle units' view models (CPP_VM_BtlUnitParam, BtlUnitParam +0x1a0): one pass over the object array, at most twice a second
void Reader::FindUnitVms(const GameState& s) {
    const uint64_t objs = g_.Get<uint64_t>(objarr_);
    const int32_t num = g_.Get<int32_t>(objarr_ + 20), nchunks = g_.Get<int32_t>(objarr_ + 28);
    if (!objs || num <= 0 || nchunks <= 0 || nchunks > 64) return;
    std::unordered_map<uint64_t, bool> want;
    for (auto& b : s.battle) want[b.param] = true;
    unit_vms_.clear();
    std::vector<uint8_t> items;
    for (int32_t c = 0; c < nchunks; ++c) {
        const uint64_t chunk = g_.Get<uint64_t>(objs + 8ull * c);
        const int32_t n = std::min<int32_t>(0x10000, num - c * 0x10000);
        if (!chunk || n <= 0) continue;
        items.resize(size_t(n) * 0x18);
        if (!g_.Read(chunk, items.data(), items.size())) continue;
        for (int32_t i = 0; i < n; ++i) {
            uint64_t a;
            std::memcpy(&a, &items[size_t(i) * 0x18], 8);
            if (!a) continue;
            struct { uint64_t vt; int32_t flags, index; uint64_t cls; } h{};
            if (!g_.Read(a, &h, sizeof h) || !h.cls) continue;
            auto it = unit_vm_class_.find(h.cls);
            if (it == unit_vm_class_.end()) {
                const int kind = IsA(h.cls, "CPP_VM_BtlUnitParam") ? 1 : IsA(h.cls, "CPP_VM_BtlTimeLine") ? 2 : 0;
                it = unit_vm_class_.emplace(h.cls, kind == 1).first;
                if (kind == 2) timeline_class_[h.cls] = true;
            }
            if (timeline_class_.count(h.cls)) {
                if (Name(g_.Get<uint32_t>(a + 0x18)).rfind("Default__", 0) != 0) timeline_vm_ = {a, h.cls, uint32_t(h.index)};
                continue;
            }
            if (!it->second) continue;
            const uint64_t p = g_.Get<uint64_t>(a + kUnitVmParam);
            if (want.count(p)) unit_vms_[p] = a;
        }
    }
}

// The turn order: CPP_VM_BtlTimeLine.TurnVMMap (+0xd8, Map<EUIBtlTurnTimeLine, CPP_VM_BtlTurn*>, element 0x18) holds a view model per
// line (0 this turn, 1 the next, 2 an additional one), each with its EntryDataList (+0xa8, BtlTimelineEntryData 0x14: UnitUniqueId +0,
// DuplicateCount +4, BelongTimeline +8, BelongPhaseType +9) and bDisplay (+0xc9). The units' unique ids come from their view models
// (CPP_VM_BtlUnitParam.UniqueID +0x198).
constexpr uint64_t kTlTurnMap = 0xd8, kTurnEntries = 0xa8;
// A view model's gauges layout (PointLayoutOf), once per class; its class of gauge from its first one (none yet: not kept)
const PointLayout& Reader::Points(uint64_t vm) {
    static const PointLayout none;
    const uint64_t cls = g_.Get<uint64_t>(vm + 0x10);
    const auto it = point_layout_.find(cls);
    if (it != point_layout_.end()) return it->second;
    uint64_t gauge = 0;
    ForEachMap(g_, vm + 0xb0, 0x18, [&](uint64_t e) { gauge = g_.Get<uint64_t>(e + 8); return !gauge; });
    if (!gauge) return none;
    const MemRead read = [&](uint64_t at, void* out, size_t n) { return g_.Read(at, out, n); };
    const NameOf name = [&](uint32_t id) { return Name(id); };

    return point_layout_[cls] = PointLayoutOf(cls, g_.Get<uint64_t>(gauge + 0x10), read, name);
}

void Reader::ReadTimeline(GameState& s) {
    const MemRead read = [&](uint64_t at, void* out, size_t n) { return g_.Read(at, out, n); };
    const NameOf name = [&](uint32_t id) { return Name(id); };
    bool missing = false;
    for (auto& b : s.battle) {
        auto it = unit_vms_.find(b.param);
        if (it == unit_vms_.end() || g_.Get<uint64_t>(it->second + kUnitVmParam) != b.param) { missing = true; continue; }
        b.uid = g_.Get<int32_t>(it->second + 0x198);  // UniqueID
        const PointLayout& points = Points(it->second);
        if (!b.enemy) ReadGauge(it->second, points.lb, points, read, b.lb);
        if (s.menu.valid && s.menu.open && s.menu.state == 1 && !s.menu.targets.empty() &&
            b.unit && b.unit == s.menu.targets.front())
            b.predicted_hp = PredictedHp(it->second, points, read, name);
        // the elements the battle shows as seen: revealed on the card and in the Bestiary, as the save's own record would
        if (b.enemy && s.records_ok) {
            const uint64_t cls = g_.Get<uint64_t>(it->second + 0x10);
            auto r = resist_layout_.find(cls);
            if (r == resist_layout_.end()) r = resist_layout_.emplace(cls, ResistLayoutOf(cls, read, name)).first;
            if (const uint16_t seen = ReadRevealed(it->second, r->second, read)) s.records[b.id].revealed |= seen;
        }
    }
    const uint64_t now = NowMs();
    if ((missing || !Alive(timeline_vm_)) && now - last_vm_find_ms_ > 1000) last_vm_find_ms_ = now, FindUnitVms(s);
    if (!Alive(timeline_vm_)) return;
    struct Line { int line; uint64_t vm; };
    std::vector<Line> lines;
    ForEachMap(g_, timeline_vm_.addr + kTlTurnMap, 0x18, [&](uint64_t e) {
        const int k = g_.Get<uint8_t>(e);
        const uint64_t vm = g_.Get<uint64_t>(e + 8);
        if (vm && k <= 2) lines.push_back({k, vm});
        return lines.size() < 4;
    });
    std::sort(lines.begin(), lines.end(), [](const Line& a, const Line& b) { return a.line < b.line; });
    for (auto& l : lines) {
        const TArr arr = g_.Get<TArr>(l.vm + kTurnEntries);
        if (arr.num <= 0 || arr.num > 64) continue;
        std::vector<uint8_t> b(size_t(arr.num) * 0x14);
        if (!g_.Read(arr.data, b.data(), b.size())) continue;
        for (int i = 0; i < arr.num; ++i) {
            TurnEntry t;
            std::memcpy(&t.uid, &b[size_t(i) * 0x14], 4);
            t.line = l.line;
            t.phase = b[size_t(i) * 0x14 + 9];
            for (size_t u = 0; u < s.battle.size(); ++u)
                if (s.battle[u].uid >= 0 && s.battle[u].uid == t.uid) t.unit = int(u);
            s.turns.push_back(t);
        }
    }
    s.turns_valid = !lines.empty();
    // Who acts now. This turn's list (line 0) holds those still to act: a unit leaves it as its turn begins. So the one acting is
    // the first of the order last seen that is no longer listed: the previous read's list, or, as a new turn's list appears, the
    // previous read's next-turn list (it becomes this turn's).
    // An entry is its unit and its phase: a unit may act again in the extra phase (1), and the finish phase (2) is the
    // visions' resonance, with no unit (-1).
    std::vector<std::pair<int, int>> now_ids, next_ids;
    for (auto& t : s.turns) (t.line == 0 ? now_ids : next_ids).push_back({t.uid, t.phase});
    if (s.turns_valid && now_ids != turn_now_) {
        // (a new turn: the last list held no normal entries, only the extra actions and the finish that close a turn)
        auto normal = [](const std::vector<std::pair<int, int>>& v) {
            return std::any_of(v.begin(), v.end(), [](const std::pair<int, int>& e) { return e.second == 0; });
        };
        const bool new_turn = turn_now_.empty() || (!normal(turn_now_) && normal(now_ids));
        const auto& expect = new_turn ? turn_next_ : turn_now_;
        for (auto& e : expect)
            if (std::find(now_ids.begin(), now_ids.end(), e) == now_ids.end()) { acting_ = e; break; }
    }
    if (s.turns_valid) turn_now_ = now_ids, turn_next_ = next_ids;
    // An extra action (the bonus phase, after a stagger) works the other way: its entry stays at the head of this turn's list
    // while its unit acts, and leaves only as the next one starts. The command manager says so (CPP_UI_BtlCmdManager.CmdType
    // +0x30: 1, Additional), so the head entry is the one acting. The finish (CmdType 2, the visions' resonance) does the same:
    // its entry heads the list until the new turn's comes.
    const int cmd_type = Alive(cmd_mgr_) ? g_.Get<uint8_t>(cmd_mgr_.addr + 0x30) : 0;
    if (s.turns_valid && (cmd_type == 1 || cmd_type == 2) && !now_ids.empty() && now_ids.front().second == cmd_type)
        acting_ = now_ids.front();
    PhaseActor(s);
    s.acting_phase = acting_.second;
    for (size_t u = 0; u < s.battle.size(); ++u)
        if (acting_.first >= 0 && s.battle[u].uid == acting_.first) s.acting = int(u);
}

// The results. CPP_WBP_Btl_ResultLayout (WBP_Btl_ResultLayout_C, kept for the session) is a CommonActivatableWidget: bIsActive
// +0x3e0 while the results show (the battle is still on until they close). CPP_VM_BattleResult.BtlResultData +0x68
// (BTL_RESULT_DATA, kept after): itemDataList +0 (BTL_RESULT_ITEM_DATA 0xc: ItemId, Num), unitDataList +0x10 (BTL_RESULT_UNIT_DATA
// 0xd8: UnitId +0, beforeBattleExp +4, afterBattleExp +8, beforeBattleLevel +0xc, afterBattleLevel +0x10, ap +0x14, IsDead +0xce),
// visionDataList +0x30 (BTL_RESULT_VISION_DATA 0x30: VisionId +0, beforeBattleMR +4, afterBattleMR +8, ap +0x14, UnitId +0x18),
// baseExperience +0x40, bonusExperience +0x44, totalExperience +0x48, baseMoney +0x4c, beforeMoney +0x50, bonusMoney +0x54,
// totalMoney +0x58, baseAp +0x5c, bonusAp +0x60, totalAp +0x64.
void Reader::ReadResult(GameState& s) {
    BattleResult& r = s.result;
    if (!Alive(result_layout_) || !Alive(result_vm_)) {
        const uint64_t now = NowMs();
        if (now - last_result_find_ms_ > 3000) last_result_find_ms_ = now, Scan(), last_scan_ms_ = now;
        if (!Alive(result_layout_) || !Alive(result_vm_)) return;
    }
    if (!(g_.Get<uint8_t>(result_layout_.addr + 0x3e0) & 1)) return;
    uint8_t d[0x68];
    if (!g_.Read(result_vm_.addr + 0x68, d, sizeof d)) return;
    int v[10];
    std::memcpy(v, d + 0x40, sizeof v);
    r.exp = v[2], r.bonus_exp = v[1], r.gil_before = v[4], r.bonus_gil = v[5], r.gil = v[6], r.bonus_ap = v[8], r.ap = v[9];
    auto list = [&](int o, size_t size, int max, auto&& each) {
        TArr t;
        std::memcpy(&t, d + o, sizeof t);
        if (t.num <= 0 || t.num > max) return;
        std::vector<uint8_t> b(size_t(t.num) * size);
        if (!g_.Read(t.data, b.data(), b.size())) return;
        for (int i = 0; i < t.num; ++i) each(&b[size_t(i) * size]);
    };
    list(0x00, 0xc, 64, [&](const uint8_t* e) {
        BattleResult::Item it;
        std::memcpy(&it.id, e, 4), std::memcpy(&it.num, e + 4, 4);
        if (it.id > 0 && it.num > 0) r.items.push_back(it);
    });
    list(0x10, 0xd8, 8, [&](const uint8_t* e) {
        BattleResult::Unit u;
        int f[6];
        std::memcpy(f, e, sizeof f);
        u.id = f[0], u.exp_before = f[1], u.exp_after = f[2], u.level_before = f[3], u.level_after = f[4], u.ap = f[5];
        u.dead = e[0xce] & 1;
        if (u.id > 0) r.units.push_back(u);
    });
    list(0x30, 0x30, 8, [&](const uint8_t* e) {
        BattleResult::Vision w;
        int f[7];
        std::memcpy(f, e, sizeof f);
        w.id = f[0], w.rank_before = f[1], w.rank_after = f[2], w.ap = f[5], w.unit = f[6];
        if (w.id > 0) r.visions.push_back(w);
    });
    r.showing = !r.units.empty();

    // the enemies defeated, where the reflection vouches for the list (once per class)
    if (result_vm_.cls != result_cls_) {
        const MemRead read = [&](uint64_t at, void* out, size_t n) { return g_.Read(at, out, n); };
        const NameOf name = [&](uint32_t id) { return Name(id); };
        result_cls_ = result_vm_.cls, enemy_list_ = EnemyListOffset(result_vm_.cls, read, name);
    }
    const TArr enemies = enemy_list_ == 0x88 ? g_.Get<TArr>(result_vm_.addr + 0x88) : TArr{};
    if (enemies.num >= 0 && enemies.num <= 64 && (enemies.num == 0 || enemies.data)) {
        r.enemies.resize(size_t(enemies.num));
        r.enemies_ok = enemy_list_ == 0x88 && (r.enemies.empty() || g_.Read(enemies.data, r.enemies.data(), r.enemies.size() * 4));
        if (!r.enemies_ok) r.enemies.clear();
    }
}

// The resonance wheel (the game's Finish command). CPP_UI_BtlCmdManager.CmdType +0x30 (eBtlCmdType: Normal 0, Additional 1,
// Finish 2). CPP_VM_FinishCmd.EntryDataList +0x70: FinishCmdEntryData (0x20): bEnable +0, UnitUniqueId +4, VisionId +8, SkillId +0xc,
// DirectionProperty.RelatedNavigation +0x10 (EUINavigation). A unit's unique id: CPP_VM_BtlUnitParam.UniqueID +0x198.
namespace {
constexpr uint64_t kMgrCmdType = 0x30, kFinishEntries = 0x70, kUnitVmUid = 0x198;
}

void Reader::ReadFinish(GameState& s) {
    BattleMenu& mn = s.menu;
    mn.finish.clear();
    if (!mn.open || !mn.path.empty() || !Alive(cmd_mgr_) || g_.Get<uint8_t>(cmd_mgr_.addr + kMgrCmdType) != 2) return;
    mn.state = 2;
    mn.entries.clear();
    const uint64_t now = NowMs();
    if (!Alive(finish_vm_) && now - last_finish_find_ms_ > 500) {
        last_finish_find_ms_ = now;
        finish_vm_ = {};
        const uint64_t objs = g_.Get<uint64_t>(objarr_);
        const int32_t num = g_.Get<int32_t>(objarr_ + 20), nchunks = g_.Get<int32_t>(objarr_ + 28);
        std::vector<uint8_t> items;
        for (int32_t c = 0; objs && num > 0 && c < nchunks && c < 64; ++c) {
            const uint64_t chunk = g_.Get<uint64_t>(objs + 8ull * c);
            const int32_t n = std::min<int32_t>(0x10000, num - c * 0x10000);
            if (!chunk || n <= 0) continue;
            items.resize(size_t(n) * 0x18);
            if (!g_.Read(chunk, items.data(), items.size())) continue;
            for (int32_t i = 0; i < n; ++i) {
                uint64_t a;
                std::memcpy(&a, &items[size_t(i) * 0x18], 8);
                if (!a) continue;
                struct { uint64_t vt; int32_t flags, index; uint64_t cls; uint32_t name, number; } h{};
                if (!g_.Read(a, &h, sizeof h) || !h.cls) continue;
                auto it = finish_class_.find(h.cls);
                if (it == finish_class_.end()) it = finish_class_.emplace(h.cls, IsA(h.cls, "CPP_VM_FinishCmd")).first;
                if (it->second && Name(h.name).rfind("Default__", 0) != 0 && (!finish_vm_.addr || uint32_t(h.index) >= finish_vm_.index))
                    finish_vm_ = {a, h.cls, uint32_t(h.index)};
            }
        }
    }
    if (!Alive(finish_vm_)) return;
    TArr e = g_.Get<TArr>(finish_vm_.addr + kFinishEntries);
    if (e.num <= 0 || e.num > 8) return;
    std::vector<uint8_t> b(size_t(e.num) * 0x20);
    if (!g_.Read(e.data, b.data(), b.size())) return;
    std::unordered_map<int, uint64_t> by_uid;  // unique id -> CPP_BtlUnit
    bool missing = false;
    for (auto& u : s.battle) {
        auto it = unit_vms_.find(u.param);
        if (it == unit_vms_.end() || g_.Get<uint64_t>(it->second + kUnitVmParam) != u.param) { missing = true; continue; }
        by_uid[g_.Get<int32_t>(it->second + kUnitVmUid)] = u.unit;
    }
    if (missing && now - last_vm_find_ms_ > 500) last_vm_find_ms_ = now, FindUnitVms(s);
    for (int i = 0; i < e.num; ++i) {
        const uint8_t* d = &b[size_t(i) * 0x20];
        BattleMenu::Finish f;
        f.enable = d[0] & 1;
        std::memcpy(&f.uid, d + 4, 4);
        std::memcpy(&f.vision, d + 8, 4);
        std::memcpy(&f.skill, d + 0xc, 4);
        f.dir = d[0x10] <= 3 ? d[0x10] : -1;
        if (auto it = by_uid.find(f.uid); it != by_uid.end()) f.unit = it->second;
        if (f.skill > 0) mn.finish.push_back(f);
    }
}

// The open list holds the game's focused entry at the cursor (a list of an earlier turn or menu level does not)
bool Reader::ListMatches(const BattleMenu& mn) {
    if (!mn.list || mn.cursor < 0) return false;
    TArr keys = g_.Get<TArr>(mn.list + kListKeys);
    if (keys.num <= 0 || keys.num > 64 || mn.cursor >= keys.num || g_.Get<uint64_t>(mn.list + 0x28) != mn.vm) return false;
    uint8_t e[8];
    if (!g_.Read(keys.data + 8ull * uint32_t(mn.cursor), e, 8)) return false;
    int32_t id;
    std::memcpy(&id, e + 4, 4);
    return e[0] == mn.focus.cat && id == mn.focus.id;
}

void Reader::FindList(BattleMenu& mn) {
    // The lists are created as the player opens them: look over the object array for this menu's (CPP_BtlCmdListBase,
    // BtlCmdVM +0x28 == the menu) and take the one that holds the focused entry at the cursor; the newest wins a tie.
    const uint64_t objs = g_.Get<uint64_t>(objarr_);
    const int32_t num = g_.Get<int32_t>(objarr_ + 20), nchunks = g_.Get<int32_t>(objarr_ + 28);
    if (!objs || num <= 0 || nchunks <= 0 || nchunks > 64) return;
    std::vector<Obj> lists;
    std::vector<uint8_t> items;
    for (int32_t c = 0; c < nchunks; ++c) {
        const uint64_t chunk = g_.Get<uint64_t>(objs + 8ull * c);
        const int32_t n = std::min<int32_t>(0x10000, num - c * 0x10000);
        if (!chunk || n <= 0) continue;
        items.resize(size_t(n) * 0x18);
        if (!g_.Read(chunk, items.data(), items.size())) continue;
        for (int32_t i = 0; i < n; ++i) {
            uint64_t a;
            std::memcpy(&a, &items[size_t(i) * 0x18], 8);
            if (!a) continue;
            struct { uint64_t vt; int32_t flags, index; uint64_t cls; } h{};
            if (!g_.Read(a, &h, sizeof h) || !h.cls) continue;
            auto it = list_class_.find(h.cls);
            if (it == list_class_.end()) it = list_class_.emplace(h.cls, IsA(h.cls, "CPP_BtlCmdListBase")).first;
            if (it->second && g_.Get<uint64_t>(a + 0x28) == mn.vm) lists.push_back({a, h.cls, uint32_t(h.index)});
        }
    }
    cmd_lists_ = std::move(lists);
    uint64_t best = 0;
    uint32_t best_index = 0;
    for (const Obj& o : cmd_lists_) {
        BattleMenu t = mn;
        t.list = o.addr;
        if (ListMatches(t) && (!best || o.index >= best_index)) best = o.addr, best_index = o.index;
    }
    mn.list = best;
}

void Reader::ReadMenu(GameState& s) {
    BattleMenu& mn = s.menu;
    mn = BattleMenu{};
    if (!Alive(cmd_vm_)) return;
    mn.vm = cmd_vm_.addr;
    mn.units = g_.Get<uint64_t>(battle_.addr + kBtlUnitMgr);
    mn.list = menu_list_;
    ReadMenuHead(s);
    ReadFinish(s);
    if (mn.state == 2) {  // the resonance wheel, not a list (and no list search meanwhile)
        mn.list = 0;
        mn.valid = !mn.finish.empty();
        return;
    }
    if (!ListMatches(mn)) {
        mn.list = 0;
        for (const Obj& o : cmd_lists_) {  // the lists known already
            BattleMenu t = mn;
            t.list = o.addr;
            if (Alive(o) && ListMatches(t)) { mn.list = o.addr; break; }
        }
        const uint64_t now = NowMs();
        if (!mn.list && mn.open && now - last_find_ms_ > 100) last_find_ms_ = now, FindList(mn);
    }
    menu_list_ = mn.list;
    mn.entries.clear();
    if (mn.list) {
        TArr keys = g_.Get<TArr>(mn.list + kListKeys);
        std::vector<uint8_t> b(size_t(std::max(0, std::min(keys.num, 64))) * 8);
        if (!b.empty() && g_.Read(keys.data, b.data(), b.size()))
            for (size_t i = 0; i < b.size() / 8; ++i) {
                ActionRef r;
                r.cat = b[i * 8];
                std::memcpy(&r.id, &b[i * 8 + 4], 4);
                mn.entries.push_back(r);
            }
    }
    mn.valid = mn.open && ((mn.state == 1) || (!mn.entries.empty() && mn.cursor >= 0 && mn.cursor < int(mn.entries.size())));
}

bool Reader::RefreshMenu(const EdenDsmodHostApi* host, GameState& s) {
    g_.Set(host);
    if (!s.menu.vm) return true;
    ReadMenu(s);
    PhaseActor(s);
    return true;
}

// Whose command it is in an extra action or the finish. m_pCmdSelectUnit is not updated for them: it still names the last unit to
// act (an enemy, or another ally). In an extra action (CmdType 1) it is the unit at the head of this turn's list, an extra entry;
// in the finish (CmdType 2) it is the visions', no one unit's.
void Reader::PhaseActor(GameState& s) {
    const int cmd_type = Alive(cmd_mgr_) ? g_.Get<uint8_t>(cmd_mgr_.addr + 0x30) : 0;
    if ((cmd_type != 1 && cmd_type != 2) || turn_now_.empty() || turn_now_.front().second != cmd_type) return;
    s.menu.actor = 0;
    if (cmd_type == 1)
        for (auto& b : s.battle)
            if (b.uid >= 0 && b.uid == turn_now_.front().first) s.menu.actor = b.id;
}

std::string Reader::Debug() {
    char b[160];
    std::snprintf(b, sizeof b, "[vm %llx alive %d, mgr %llx, lists %zu, scans %u]", (unsigned long long)cmd_vm_.addr, Alive(cmd_vm_),
                  (unsigned long long)cmd_mgr_.addr, cmd_lists_.size(), scans_);
    return b;
}

void Reader::LoadEquipment() {
    if (equipment_loaded_ || !assets_.addr) return;
    // CPP_AppAssetManager.m_DataTableMap: Map<eDataTableType(u8), DataTable*>: value +8, element 0x18
    uint64_t dt = 0;
    ForEachMap(g_, assets_.addr + kAssetDataTables, 0x18, [&](uint64_t e) {
        if (g_.Get<uint8_t>(e) != kDtItemEquipment) return true;
        dt = g_.Get<uint64_t>(e + 8);
        return false;
    });
    if (!dt) return;
    // UDataTable.RowMap: Map<FName, uint8*>: value +8, element 0x18. Rows are EQUIPMENT_ITEM_DATA.
    ForEachMap(g_, dt + kDataTableRows, 0x18, [&](uint64_t e) {
        const uint64_t row = g_.Get<uint64_t>(e + 8);
        if (!row) return true;
        EquipInfo info;
        const int id = g_.Get<int32_t>(row + 8);
        info.type = g_.Get<uint8_t>(row + 0x7d);
        info.detail = g_.Get<uint8_t>(row + 0x7e);
        // params: Map<eUnitParameterType(u8), int>: value +4, element 0x10
        ForEachMap(g_, row + 0x80, 0x10, [&](uint64_t p) {
            const uint8_t k = g_.Get<uint8_t>(p);
            if (k < 21) info.params[k] = g_.Get<int32_t>(p + 4);
            return true;
        });
        TArr pl = g_.Get<TArr>(row + 0xd0);  // passiveList
        if (pl.num > 0 && pl.num <= 16) {
            info.passives.resize(size_t(pl.num));
            g_.Read(pl.data, info.passives.data(), info.passives.size() * 4);
        }
        if (id > 0) equipment_[id] = info;
        return true;
    });
    equipment_loaded_ = equipment_.size() > 10;
}

// The consumables (eDataTableType ItemConsumablesData 39: CONSUMABLES_ITEM_DATA) and their skills (SkillData 25: SKILL_DATA), as
// the game's item menus use them: checked live, Potion (1) is usableScene Any, skill 100010 HitPoint Single; Phoenix Down (4)
// targets the dead (defaultTargetState Dead); the party potions are TargetType Group; bombs are BattleOnly.
void Reader::LoadConsumables() {
    if (consumables_loaded_ || !assets_.addr) return;
    uint64_t items = 0, skills = 0;
    ForEachMap(g_, assets_.addr + kAssetDataTables, 0x18, [&](uint64_t e) {
        const uint8_t type = g_.Get<uint8_t>(e);
        if (type == kDtItemConsumables) items = g_.Get<uint64_t>(e + 8);
        if (type == kDtSkillData) skills = g_.Get<uint64_t>(e + 8);
        return true;
    });
    if (!items || !skills) return;
    std::unordered_map<int, uint64_t> skill_rows;
    ForEachMap(g_, skills + kDataTableRows, 0x18, [&](uint64_t e) {
        if (const uint64_t row = g_.Get<uint64_t>(e + 8)) skill_rows[g_.Get<int32_t>(row + 8)] = row;
        return true;
    });
    ForEachMap(g_, items + kDataTableRows, 0x18, [&](uint64_t e) {
        const uint64_t row = g_.Get<uint64_t>(e + 8);
        if (!row) return true;
        ConsumableInfo c;
        const int id = g_.Get<int32_t>(row + 8);
        const uint8_t scene = g_.Get<uint8_t>(row + 0x7d);  // eItemUsableScene: BattleOnly 1, MapOnly 2, Any 3
        c.field = scene == 2 || scene == 3;
        c.skill = g_.Get<int32_t>(row + 0x80);
        if (auto it = skill_rows.find(c.skill); it != skill_rows.end()) {
            const uint64_t sk = it->second;
            const uint8_t ptype = g_.Get<uint8_t>(sk + 0x7d), target = g_.Get<uint8_t>(sk + 0x7f), state = g_.Get<uint8_t>(sk + 0x83);
            c.kind = state == 1 ? ConsumableInfo::kRevive : ptype == 1 ? ConsumableInfo::kHp : ptype == 2 ? ConsumableInfo::kMp : ConsumableInfo::kOther;
            c.party = target == 2;  // eSkillTargetType Group
        }
        if (id > 0) consumables_[id] = c;
        return true;
    });
    consumables_loaded_ = consumables_.size() > 10;
}

namespace {
// An FProperty: its class name, Offset and ElementSize (field 0 when it cannot be read)
Property PropertyAt(uint64_t field, const MemRead& read, const NameOf& name) {
    uint64_t cls = 0;
    uint32_t cls_name = 0;
    Property p{field};
    if (!field || !read(field + 8, &cls, 8) || !read(cls, &cls_name, 4) || !read(field + 0x44, &p.offset, 4) || !read(field + 0x30, &p.size, 4))
        return {};
    p.cls = name(cls_name);

    return p;
}

// The reflection walk: a struct's properties, then its parents' (bounded: a broken list cannot loop); the first that `match` takes
template <class F> Property WalkProperties(uint64_t ustruct, const MemRead& read, const NameOf& name, F match) {
    auto ptr = [&](uint64_t at) { uint64_t v = 0; return at && read(at, &v, 8) ? v : 0; };
    auto fname = [&](uint64_t at) { uint32_t v = 0; return at && read(at, &v, 4) ? name(v) : std::string(); };

    for (int depth = 0; ustruct && depth < 8; ++depth, ustruct = ptr(ustruct + 0x40)) {
        uint64_t field = ptr(ustruct + 0x50);
        for (int k = 0; field && k < 512; ++k, field = ptr(field + 0x18)) {
            if (match(field, fname(ptr(field + 8)), ptr, fname)) return PropertyAt(field, read, name);
        }
    }

    return {};
}
} // namespace

int StructArrayOffset(uint64_t ustruct, const std::string& inner, const MemRead& read, const NameOf& name) {
    return WalkProperties(ustruct, read, name, [&](uint64_t field, const std::string& cls, auto& ptr, auto& fname) {
               const uint64_t element = ptr(field + 0x78);
               return cls == "ArrayProperty" && fname(ptr(element + 8)) == "StructProperty" && fname(ptr(element + 0x70) + 0x18) == inner;
           }).offset;
}

Property FindProperty(uint64_t ustruct, const std::string& prop, const MemRead& read, const NameOf& name) {
    return WalkProperties(ustruct, read, name, [&](uint64_t field, const std::string&, auto&, auto& fname) { return fname(field + 0x20) == prop; });
}

int EnemyListOffset(uint64_t vm_cls, const MemRead& read, const NameOf& name) {
    auto ptr = [&](uint64_t at) { uint64_t v = 0; return at && read(at, &v, 8) ? v : 0; };
    const Property data = FindProperty(vm_cls, "BtlResultData", read, name);
    const uint64_t rs = data.cls == "StructProperty" && data.offset == 0x68 ? ptr(data.field + 0x70) : 0;
    const Property list = FindProperty(rs, "enemyDataList", read, name);
    const Property inner = list.cls == "ArrayProperty" ? PropertyAt(ptr(list.field + 0x78), read, name) : Property{};
    const bool vouched = rs && FindProperty(rs, "unitDataList", read, name).offset == 0x10 && FindProperty(rs, "baseExperience", read, name).offset == 0x40;

    return vouched && list.offset == 0x20 && inner.cls == "IntProperty" && inner.size == 4 ? data.offset + list.offset : -1;
}

int EffectDurationOffset(uint64_t effect_row, const MemRead& read, const NameOf& name) {
    if (FindProperty(effect_row, "ParamList", read, name).offset != 0x38) return -1;
    const Property end = FindProperty(effect_row, "effectEndActionNum", read, name);

    return end.cls == "IntProperty" && end.offset == 0x10 ? end.offset : -1;
}

namespace {
int Align(int x, int a) { return (x + a - 1) / a * a; }
bool Primitive(int size) { return size == 1 || size == 2 || size == 4 || size == 8; }
// where a TMap's value sits in its pair (primitives align on their size)
int MapValueOffset(int key_size, int value_size) { return Align(key_size, value_size); }

struct ReadFn {  // a MemRead as ForEachMap's reader
    const MemRead& f;
    bool Read(uint64_t at, void* out, size_t n) const { return f(at, out, n); }
};

// An enum's raw values and the index of their names (after "::") in `known` (kElements, kReactions): 0 for None or Normal, -1 for
// any other name. UEnum Names +0x40: {FName, int64} 0x10 each.
template <size_t N> std::map<int64_t, int> EnumIndex(uint64_t uenum, const char* const (&known)[N], const MemRead& read, const NameOf& name) {
    struct { uint64_t data; int32_t num, max; } names{};
    std::map<int64_t, int> out;
    if (!uenum || !read(uenum + 0x40, &names, sizeof names) || names.num <= 0 || names.num > 256) return out;
    for (int32_t i = 0; i < names.num; ++i) {
        uint32_t n = 0;
        int64_t value = 0;
        if (!read(names.data + 0x10ull * size_t(i), &n, 4) || !read(names.data + 0x10ull * size_t(i) + 8, &value, 8)) return {};
        std::string full = name(n);
        const size_t colons = full.rfind("::");
        const std::string label = colons == std::string::npos ? full : full.substr(colons + 2);
        int index = label == "None" || label == "Normal" ? 0 : -1;
        for (size_t k = 1; k < N; ++k)
            if (label == known[k]) index = int(k);
        out[value] = index;
    }

    return out;
}

// The enum of an enum-typed property: a ByteProperty's at +0x70, an EnumProperty's at +0x78 (0 for any other)
uint64_t EnumOf(const Property& p, const MemRead& read) {
    uint64_t e = 0;
    const int at = p.cls == "ByteProperty" ? 0x70 : p.cls == "EnumProperty" ? 0x78 : 0;

    return at && read(p.field + uint64_t(at), &e, 8) ? e : 0;
}

// A BoolProperty's byte (Offset + its byte offset) and field mask (+0x71, +0x73)
bool BoolBits(const Property& p, const MemRead& read, int& at, uint8_t& mask) {
    uint8_t b[4] = {};
    if (p.cls != "BoolProperty" || !read(p.field + 0x70, b, 4) || !b[3]) return false;
    at = p.offset + b[1], mask = b[3];

    return true;
}

// A map property's key and value properties (+0x70, +0x78)
std::pair<Property, Property> MapTypes(const Property& p, const MemRead& read, const NameOf& name) {
    uint64_t key = 0, value = 0;
    if (p.cls != "MapProperty" || !read(p.field + 0x70, &key, 8) || !read(p.field + 0x78, &value, 8)) return {};

    return {PropertyAt(key, read, name), PropertyAt(value, read, name)};
}
} // namespace

namespace {
// An enum's raw values and their entry names (after "::"): None as "" (nothing), the _MAX entry left out (no name)
std::map<int64_t, std::string> EnumNames(uint64_t uenum, const MemRead& read, const NameOf& name) {
    struct { uint64_t data; int32_t num, max; } names{};
    std::map<int64_t, std::string> out;
    if (!uenum || !read(uenum + 0x40, &names, sizeof names) || names.num <= 0 || names.num > 256) return out;
    for (int32_t i = 0; i < names.num; ++i) {
        uint32_t n = 0;
        int64_t value = 0;
        if (!read(names.data + 0x10ull * size_t(i), &n, 4) || !read(names.data + 0x10ull * size_t(i) + 8, &value, 8)) return {};
        const std::string full = name(n);
        const size_t colons = full.rfind("::");
        const std::string label = colons == std::string::npos ? full : full.substr(colons + 2);
        const bool max = label.size() >= 3 && label.compare(label.size() - 3, 3, "MAX") == 0;
        if (!label.empty() && !max) out[value] = label == "None" ? "" : label;
    }

    return out;
}

// The name of an enum-typed property's enum (UEnum name +0x18), "" for any other property
std::string EnumName(const Property& p, const MemRead& read, const NameOf& name) {
    const uint64_t e = EnumOf(p, read);
    uint32_t n = 0;
    return e && read(e + 0x18, &n, 4) ? name(n) : std::string();
}
} // namespace

int MapStride(int key_size, int value_size) {
    const int pair_align = std::max(key_size, value_size);
    const int pair = Align(MapValueOffset(key_size, value_size) + value_size, pair_align);

    return Align(Align(pair, 4) + 8, std::max(pair_align, 4));  // then the set's HashNextId and HashIndex
}

RecordLayout RecordLayoutOf(uint64_t manager_cls, uint64_t save_cls, const MemRead& read, const NameOf& name) {
    RecordLayout l;
    auto ptr = [&](uint64_t at) { uint64_t v = 0; return at && read(at, &v, 8) ? v : 0; };

    // the cautions: the walk finds the offsets checked on a device
    const Property player = FindProperty(save_cls, "Player", read, name);
    const bool vouched = FindProperty(manager_cls, "m_pGameSaveData", read, name).offset == 0x60 && player.cls == "StructProperty" &&
                         player.offset == 0x28 && FindProperty(ptr(player.field + 0x70), "GameDifficulty", read, name).offset == 0x20 &&
                         StructArrayOffset(save_cls, "SaveData_UnitParameter", read, name) == 0x60;
    const Property list = vouched ? FindProperty(save_cls, "unitList", read, name) : Property{};
    const Property inner = list.cls == "ArrayProperty" ? PropertyAt(ptr(list.field + 0x78), read, name) : Property{};
    if (inner.cls != "StructProperty" || inner.size <= 0 || inner.size > 0x400) return l;

    // the record's fields, of the types read
    const uint64_t record = ptr(inner.field + 0x70);
    const Property id = FindProperty(record, "SaveId", read, name), defeats = FindProperty(record, "defeatNum", read, name);
    const Property analyzed = FindProperty(record, "IsAnalyzed", read, name), seen = FindProperty(record, "analyzedElments", read, name);
    const auto [key, value] = MapTypes(seen, read, name);
    if (id.cls != "IntProperty" || defeats.cls != "IntProperty" || !BoolBits(analyzed, read, l.analyzed, l.analyzed_mask) ||
        value.cls != "BoolProperty" || value.size != 1 || !Primitive(key.size))
        return l;
    l.element_of = EnumIndex(EnumOf(key, read), kElements, read, name);
    const bool inside = id.offset >= 0 && id.offset + 4 <= inner.size && defeats.offset >= 0 && defeats.offset + 4 <= inner.size &&
                        l.analyzed >= 0 && l.analyzed < inner.size && seen.offset >= 0 && seen.offset + 0x50 <= inner.size;
    if (l.element_of.empty() || !inside) return l;

    l.list = list.offset, l.stride = inner.size, l.id = id.offset, l.defeats = defeats.offset, l.elements = seen.offset;
    l.key_size = key.size, l.map_stride = MapStride(key.size, 1);
    l.ok = true;

    return l;
}

std::map<int, EnemyRecord> ReadRecords(uint64_t save, const RecordLayout& l, const MemRead& read) {
    struct { uint64_t data; int32_t num, max; } list{};
    std::map<int, EnemyRecord> out;
    if (!l.ok || !read(save + uint64_t(l.list), &list, sizeof list) || list.num <= 0 || list.num > 8192) return out;
    std::vector<uint8_t> b(size_t(list.num) * size_t(l.stride));
    if (!read(list.data, b.data(), b.size())) return out;

    // one record each: its id, scan, wins, and the elements seen (analyzedElments' entries set)
    for (int32_t i = 0; i < list.num; ++i) {
        const uint8_t* e = &b[size_t(i) * size_t(l.stride)];
        int32_t id = 0;
        EnemyRecord r;
        std::memcpy(&id, e + l.id, 4), std::memcpy(&r.defeats, e + l.defeats, 4);
        r.analyzed = e[l.analyzed] & l.analyzed_mask;
        ForEachMap(ReadFn{read}, list.data + size_t(i) * size_t(l.stride) + size_t(l.elements), size_t(l.map_stride), [&](uint64_t p) {
            int64_t key = 0;
            uint8_t on = 0;
            if (!read(p, &key, size_t(l.key_size)) || !read(p + uint64_t(l.key_size), &on, 1)) return false;
            const auto it = l.element_of.find(key);
            if (on && it != l.element_of.end() && it->second > 0) r.revealed |= uint16_t(1u << it->second);
            return true;
        });
        out[id] = r;
    }

    return out;
}

AffinityLayout AffinityLayoutOf(uint64_t unit_param, const MemRead& read, const NameOf& name) {
    AffinityLayout l;

    // the cautions: FaceIconId and IsBoss where they were checked on a device
    int boss_at = -1;
    uint8_t boss_mask = 0;
    const bool vouched = FindProperty(unit_param, "FaceIconId", read, name).offset == 0x188 &&
                         BoolBits(FindProperty(unit_param, "IsBoss", read, name), read, boss_at, boss_mask) && boss_at == 0x150;
    if (!vouched) return l;
    l.boss_mask = boss_mask;  // (the row's identity: apart from the affinities' validity)

    // the race: one byte where diagnostic 6 read it, named by its enum
    const Property race = FindProperty(unit_param, "Race", read, name);
    if (race.offset == 0x41 && race.size == 1) l.race_names = EnumNames(EnumOf(race, read), read, name);

    // the base EXP and gil: two Int where diagnostic 6 read them
    const Property exp = FindProperty(unit_param, "Experience", read, name), gil = FindProperty(unit_param, "Money", read, name);
    l.rewards = exp.cls == "IntProperty" && exp.offset == 0x154 && gil.cls == "IntProperty" && gil.offset == 0x158;

    // the drops: four Int where diagnostic 6 read them, each on its own
    static const char* const kDrops[4] = {"DropNormalItem", "DropNormalItemRate", "DropRareItem", "DropRareItemRate"};
    for (int k = 0; k < 4; ++k) {
        const Property p = FindProperty(unit_param, kDrops[k], read, name);
        l.drops[k] = p.cls == "IntProperty" && p.offset == 0x15c + 4 * k;
    }

    // the two steals and their shared rate, each checked independently
    static const char* const kSteal[3] = {"StealNormalItem", "StealRareItem", "StealItemRate"};
    for (int k = 0; k < 3; ++k) {
        const Property p = FindProperty(unit_param, kSteal[k], read, name);
        l.steal[k] = p.cls == "IntProperty" && p.offset == 0x16c + 4 * k;
    }

    // the MP and the break gauge: two Int where diagnostic 6 read them, each on its own
    static const char* const kPoints[2] = {"MaxMagicPoint", "MaxBreakPoint"};
    for (int k = 0; k < 2; ++k) {
        const Property p = FindProperty(unit_param, kPoints[k], read, name);
        l.points[k] = p.cls == "IntProperty" && p.offset == 0x5c + 4 * k;
    }

    const Property description = FindProperty(unit_param, "Description", read, name);
    l.description = description.cls == "TextProperty" && description.offset == 0x20;

    const Property list = FindProperty(unit_param, "ElementResistanceList", read, name);
    const auto [key, value] = MapTypes(list, read, name);  // (another shape, such as an array of pairs, is not read)
    if (!Primitive(key.size) || !Primitive(value.size)) return l;
    l.element_of = EnumIndex(EnumOf(key, read), kElements, read, name);
    l.reaction_of = EnumIndex(EnumOf(value, read), kReactions, read, name);
    if (l.element_of.empty() || l.reaction_of.empty()) return l;

    l.offset = list.offset, l.key_size = key.size, l.value_size = value.size;
    l.stride = MapStride(key.size, value.size), l.value_offset = MapValueOffset(key.size, value.size);
    l.ok = true;

    return l;
}

namespace {
// A DataTable's row struct (UDataTable.RowStruct +0x28) when it is named `want`, else 0
uint64_t RowStruct(uint64_t dt, const std::string& want, const MemRead& read, const NameOf& name) {
    uint64_t rs = 0;
    uint32_t n = 0;
    return dt && read(dt + 0x28, &rs, 8) && rs && read(rs + 0x18, &n, 4) && name(n) == want ? rs : 0;
}

// A DataTable's first row (RowMap +0x30, 0x18 per element) whose int at key_at is key, 0 when none
uint64_t RowWith(uint64_t dt, int key_at, int key, const MemRead& read) {
    uint64_t found = 0;
    ForEachMap(ReadFn{read}, dt + 0x30, 0x18, [&](uint64_t e) {
        uint64_t row = 0;
        int32_t v = 0;
        if (read(e + 8, &row, 8) && row && read(row + uint64_t(key_at), &v, 4) && v == key) found = row;
        return !found;
    });

    return found;
}
} // namespace

SkillDetails ReadSkillDetails(uint64_t table, const MemRead& read, const NameOf& name) {
    SkillDetails details;
    const uint64_t row_struct = RowStruct(table, "SKILL_DATA", read, name);
    const Property bundles = FindProperty(row_struct, "effectBundleList", read, name);
    if (!row_struct || bundles.cls != "ArrayProperty" || bundles.offset != 0xc8) return details;

    // columns and enum names from the vouched row struct
    const std::pair<const char*, int SkillDetail::*> numbers[] = {
        {"Cost", &SkillDetail::cost}, {"magnification", &SkillDetail::power},
        {"hitCount", &SkillDetail::hits}, {"accuracy", &SkillDetail::accuracy},
        {"criticalHitRate", &SkillDetail::critical},
    };
    std::vector<std::pair<int, int SkillDetail::*>> columns;
    for (const auto& [label, member] : numbers) {
        const Property p = FindProperty(row_struct, label, read, name);
        if (p.cls == "IntProperty" && p.size == 4 && p.offset >= 8) columns.emplace_back(p.offset, member);
    }
    const Property element = FindProperty(row_struct, "element", read, name);
    const Property status = FindProperty(row_struct, "statusCondition", read, name);
    const auto elements = Primitive(element.size) && EnumName(element, read, name) == "eElement"
                              ? EnumIndex(EnumOf(element, read), kElements, read, name) : std::map<int64_t, int>{};
    const auto statuses = Primitive(status.size) && EnumName(status, read, name) == "eUnitStatusCondition"
                              ? EnumNames(EnumOf(status, read), read, name) : std::map<int64_t, std::string>{};

    // values present on each skill
    ForEachMap(ReadFn{read}, table + kDataTableRows, 0x18, [&](uint64_t entry) {
        uint64_t row = 0;
        int32_t id = 0;
        if (!read(entry + 8, &row, 8) || !row || !read(row + 8, &id, 4) || id <= 0) return true;
        SkillDetail detail;
        for (const auto& [offset, member] : columns) {
            int32_t value = -1;
            if (read(row + uint64_t(offset), &value, 4) && value >= 0) detail.*member = value;
        }
        int64_t value = 0;
        if (!elements.empty() && element.offset >= 8 && read(row + uint64_t(element.offset), &value, size_t(element.size))) {
            const auto found = elements.find(value);
            if (found != elements.end()) detail.element = found->second;
        }
        value = 0;
        if (!statuses.empty() && status.offset >= 8 && read(row + uint64_t(status.offset), &value, size_t(status.size))) {
            const auto found = statuses.find(value);
            if (found != statuses.end()) detail.status = found->second;
        }
        details.emplace(id, std::move(detail));
        return true;
    });

    return details;
}

namespace {
bool IntAt(uint64_t rs, const char* n, int at, const MemRead& read, const NameOf& name) {
    const Property p = FindProperty(rs, n, read, name);
    return p.cls == "IntProperty" && p.offset == at;
}

// A character's level table (one DataTable of UNIT_LEVEL_PARAMETER rows, Level +8 and RequiredExperience +0xc): its UNIT_PARAMETER row
// (by its ID) holds LevelParamId (the walk vouched by ID +8 and Level +0x38), and the UNIT_LEVEL_PARAMETER_LIST row of that ID (ID +8)
// the table (DataTable +0x10). 0 when anything is off.
uint64_t LevelTable(uint64_t unit_table, int unit_id, uint64_t list_table, const MemRead& read, const NameOf& name) {
    // the character's row and its LevelParamId
    const uint64_t units = RowStruct(unit_table, "UNIT_PARAMETER", read, name);
    const Property param = FindProperty(units, "LevelParamId", read, name);
    if (!units || !IntAt(units, "ID", 8, read, name) || !IntAt(units, "Level", 0x38, read, name) || param.cls != "IntProperty") return 0;
    const uint64_t row = RowWith(unit_table, 8, unit_id, read);
    int32_t list_id = 0;
    if (!row || !read(row + uint64_t(param.offset), &list_id, 4)) return 0;

    // its level table: the DataTable of the list's row of that ID
    const uint64_t lists = RowStruct(list_table, "UNIT_LEVEL_PARAMETER_LIST", read, name);
    const Property table = FindProperty(lists, "DataTable", read, name);
    if (!lists || !IntAt(lists, "ID", 8, read, name) || table.cls != "ObjectProperty" || table.offset != 0x10) return 0;
    const uint64_t list_row = RowWith(list_table, 8, list_id, read);
    uint64_t levels = 0;
    if (!list_row || !read(list_row + 0x10, &levels, 8)) return 0;
    const uint64_t steps = RowStruct(levels, "UNIT_LEVEL_PARAMETER", read, name);

    return steps && IntAt(steps, "Level", 8, read, name) && IntAt(steps, "RequiredExperience", 0xc, read, name) ? levels : 0;
}

// A level table's rows by their Level, levels 1..N each once (empty when a row is not read, a level is there twice or one is missing)
std::map<int, uint64_t> LevelRows(uint64_t levels, const MemRead& read) {
    std::map<int, uint64_t> rows;
    bool bad = false;
    ForEachMap(ReadFn{read}, levels + 0x30, 0x18, [&](uint64_t e) {
        uint64_t r = 0;
        int32_t level = 0;
        bad = !read(e + 8, &r, 8) || !r || !read(r + 8, &level, 4) || level < 1 || level > 999 || !rows.emplace(level, r).second;
        return !bad;
    });
    if (bad || rows.size() < 2 || rows.rbegin()->first != int(rows.size())) return {};

    return rows;
}
} // namespace

std::vector<int> ExpCurve(uint64_t unit_table, int unit_id, uint64_t list_table, const MemRead& read, const NameOf& name) {
    const uint64_t levels = LevelTable(unit_table, unit_id, list_table, read, name);
    const std::map<int, uint64_t> rows = levels ? LevelRows(levels, read) : std::map<int, uint64_t>{};

    // the totals: level 1 needs nothing, each later level more than the one before (the steps: RequiredExperience)
    std::vector<int> total;
    int64_t sum = 0;
    for (const auto& [level, row] : rows) {
        int32_t need = 0;
        if (!read(row + 0xc, &need, 4) || (level == 1) != (need == 0) || need < 0 || (sum += need) > INT32_MAX) return {};
        total.push_back(int(sum));
    }

    return total;
}

LevelGains ReadLevelGains(uint64_t unit_table, int unit_id, uint64_t list_table, const MemRead& read, const NameOf& name) {
    static const char* const kColumns[kGainStats] = {"AddMaxHitPoint", "AddMaxMagicPoint", "AddAttack", "AddDefence",
                                                     "AddIntelligence", "AddMind", "AddAgility", "AddSkillEquipCost"};
    auto ptr = [&](uint64_t at) { uint64_t v = 0; return at && read(at, &v, 8) ? v : 0; };
    LevelGains g;
    const uint64_t levels = LevelTable(unit_table, unit_id, list_table, read, name);
    const std::map<int, uint64_t> rows = levels ? LevelRows(levels, read) : std::map<int, uint64_t>{};
    if (rows.empty()) return g;

    // each column where the diagnostics read it, on its own
    const uint64_t rs = RowStruct(levels, "UNIT_LEVEL_PARAMETER", read, name);
    bool column[kGainStats];
    for (int k = 0; k < kGainStats; ++k) column[k] = IntAt(rs, kColumns[k], 0x10 + 4 * k, read, name);
    const Property skills = FindProperty(rs, "AddSkills", read, name);
    const Property inner = skills.cls == "ArrayProperty" ? PropertyAt(ptr(skills.field + 0x78), read, name) : Property{};
    g.skills_ok = skills.offset == 0x30 && inner.cls == "IntProperty" && inner.size == 4;

    // each level's gains
    for (const auto& [level, row] : rows) {
        int32_t v[kGainStats] = {};
        std::array<int, kGainStats> stats;
        const bool ok = read(row + 0x10, v, sizeof v);
        for (int k = 0; k < kGainStats; ++k) stats[size_t(k)] = ok && column[k] ? v[k] : -1;
        g.stats.push_back(stats);
        struct { uint64_t data; int32_t num, max; } list{};
        std::vector<int> learnt;
        if (g.skills_ok && read(row + 0x30, &list, sizeof list) && list.num > 0 && list.num <= 64) {
            learnt.resize(size_t(list.num));
            if (!read(list.data, learnt.data(), learnt.size() * 4)) learnt.clear();
        }
        g.skills.push_back(std::move(learnt));
    }

    return g;
}

StatusInfo StatusInfoOf(uint64_t detail_table, const MemRead& read, const NameOf& name) {
    StatusInfo info;

    // the columns, where the diagnostics read them
    const uint64_t rs = RowStruct(detail_table, "UNIT_STATUSCONDITION_DETAIL_DATA", read, name);
    const Property cond = FindProperty(rs, "statusCondition", read, name);
    int bad_at = -1, debuff_at = -1;
    uint8_t bad_mask = 0, debuff_mask = 0;
    const bool vouched = rs && cond.offset == 8 && Primitive(cond.size) && EnumName(cond, read, name) == "eUnitStatusCondition" &&
                         BoolBits(FindProperty(rs, "isBadStatus", read, name), read, bad_at, bad_mask) && bad_at == 9 &&
                         BoolBits(FindProperty(rs, "isDebuff", read, name), read, debuff_at, debuff_mask) && debuff_at == 0xa;
    if (!vouched) return info;

    // the enum's names, and each row's kind
    info.names = EnumNames(EnumOf(cond, read), read, name);
    ForEachMap(ReadFn{read}, detail_table + 0x30, 0x18, [&](uint64_t e) {
        uint64_t row = 0;
        int64_t value = 0;
        uint8_t flags[2] = {};  // isBadStatus, isDebuff
        if (read(e + 8, &row, 8) && row && read(row + 8, &value, size_t(cond.size)) && read(row + 9, flags, 2))
            info.kind[value] = flags[1] & debuff_mask ? kStatusDebuff : flags[0] & bad_mask ? kStatusBad : kStatusBonus;
        return true;
    });

    return info;
}

bool ReadStatusList(uint64_t param, const StatusInfo& info, int& stride, const MemRead& read, std::vector<UnitStatus>& out) {
    out.clear();
    struct { uint64_t data; int32_t num, max; } list{};
    if (info.names.empty() || !read(param + 0x2b0, &list, sizeof list) || list.num < 0 || list.num > 16 || list.num > list.max) return false;

    // the values one element size reads: each must be named (and, to choose the size, neither -1 nor 0)
    auto values = [&](int size, bool choosing, std::vector<int64_t>& v) {
        v.clear();
        for (int32_t i = 0; i < list.num; ++i) {
            int32_t raw = 0;
            if (!read(list.data + uint64_t(i) * uint64_t(size), &raw, 4) || !info.names.count(raw) || (choosing && (raw == 0 || raw == -1))) return false;
            v.push_back(raw);
        }
        return true;
    };

    // the size: none needed for one element, the launch's once known, else the sizes that fit must agree
    std::vector<int64_t> found;
    if (list.num <= 1 || stride) {
        if (!values(stride ? stride : 4, false, found)) return false;
    } else {
        std::vector<int> fits;
        std::vector<int64_t> v;
        for (int size : {0xc, 0x10, 0x18, 0x20}) {
            if (!values(size, true, v)) continue;
            if (!fits.empty() && v != found) return false;  // two sizes, two lists: a doubt
            found = v, fits.push_back(size);
        }
        if (fits.empty()) return false;
        if (fits.size() == 1) stride = fits[0];
    }

    // each named one (None is nothing), with its kind
    for (int64_t raw : found) {
        const auto kind = info.kind.find(raw);
        if (!info.names.at(raw).empty()) out.push_back({info.names.at(raw), kind == info.kind.end() ? kStatusUnknown : kind->second});
    }

    return true;
}

PointLayout PointLayoutOf(uint64_t vm_cls, uint64_t point_cls, const MemRead& read, const NameOf& name) {
    PointLayout l;

    // the cautions: the view model's and the gauge's offsets read on a device, the map keyed by eUnitParameterType
    const Property map = FindProperty(vm_cls, "ParamPointVMMap", read, name), type = FindProperty(point_cls, "ParamType", read, name);
    const auto [key, value] = MapTypes(map, read, name);
    const bool vouched = FindProperty(vm_cls, "UniqueID", read, name).offset == 0x198 && FindProperty(vm_cls, "TargetSelectState", read, name).offset == 0x1ba &&
                         map.offset == 0xb0 && EnumName(key, read, name) == "eUnitParameterType" && Primitive(key.size) && value.cls == "ObjectProperty" &&
                         FindProperty(point_cls, "CurrentPoint", read, name).offset == 0xb8 && FindProperty(point_cls, "MaxPoint", read, name).offset == 0xbc &&
                         type.offset == 0xd8 && Primitive(type.size) && EnumName(type, read, name) == "eUnitParameterType";
    if (!vouched) return l;

    // the gauges' types by name, the levels where the walk finds them (none: no level read)
    for (const auto& [raw, entry] : EnumNames(EnumOf(key, read), read, name)) {
        if (entry == "HitPoint") l.hp = raw;
        if (entry == "LimitBurstPoint") l.lb = raw;
    }
    const Property level = FindProperty(point_cls, "CurrentLevel", read, name), max_level = FindProperty(point_cls, "MaxLevel", read, name);
    l.level = level.cls == "IntProperty" ? level.offset : -1, l.max_level = max_level.cls == "IntProperty" ? max_level.offset : -1;
    const Property predict = FindProperty(point_cls, "PredictPointVM", read, name);
    const Property enabled = FindProperty(point_cls, "bEnablePredict", read, name);
    if (predict.cls == "ObjectProperty" && predict.offset == 0xc0 && enabled.offset == 0xc8)
        BoolBits(enabled, read, l.predict_enabled, l.predict_mask);
    l.key_size = key.size, l.stride = MapStride(key.size, 8), l.type_size = type.size;
    l.ok = true;

    return l;
}

static uint64_t GaugeObject(uint64_t vm, int64_t type, const PointLayout& l, const MemRead& read) {
    if (!l.ok || type < 0) return 0;

    // the gauge of that type in the view model's map, and its own ParamType the same
    uint64_t gauge = 0;
    ForEachMap(ReadFn{read}, vm + 0xb0, size_t(l.stride), [&](uint64_t e) {
        int64_t key = 0;
        if (read(e, &key, size_t(l.key_size)) && key == type) read(e + uint64_t(MapValueOffset(l.key_size, 8)), &gauge, 8);
        return !gauge;
    });
    int64_t own = 0;

    return gauge && read(gauge + 0xd8, &own, size_t(l.type_size)) && own == type ? gauge : 0;
}

bool ReadGauge(uint64_t vm, int64_t type, const PointLayout& l, const MemRead& read, Gauge& out) {
    out = {};
    const uint64_t gauge = GaugeObject(vm, type, l, read);
    int32_t points[2] = {};  // CurrentPoint, MaxPoint
    if (!gauge || !read(gauge + 0xb8, points, 8) || points[1] <= 0) return false;

    out.cur = points[0], out.max = points[1];
    if (l.level >= 0) read(gauge + uint64_t(l.level), &out.level, 4);
    if (l.max_level >= 0) read(gauge + uint64_t(l.max_level), &out.max_level, 4);

    return true;
}

int PredictedHp(uint64_t vm, const PointLayout& l, const MemRead& read, const NameOf& name) {
    if (l.predict_enabled < 0 || !l.predict_mask) return -1;
    const uint64_t gauge = GaugeObject(vm, l.hp, l, read);
    uint8_t flags = 0;
    int32_t max = 0;
    uint64_t prediction = 0, cls = 0;
    uint32_t cls_name = 0;
    if (!gauge || !read(gauge + uint64_t(l.predict_enabled), &flags, 1) || !(flags & l.predict_mask) ||
        !read(gauge + 0xbc, &max, 4) || max <= 0 ||
        !read(gauge + 0xc0, &prediction, 8) || !prediction ||
        !read(prediction + 0x10, &cls, 8) || !cls ||
        !read(cls + 0x18, &cls_name, 4) || name(cls_name) != "CPP_VM_Point") return -1;

    // require a unique integer point in the prediction object
    std::vector<int> offsets;
    WalkProperties(cls, read, name, [&](uint64_t field, const std::string& kind, auto&, auto& fname) {
        if (kind != "IntProperty") return false;
        const std::string label = fname(field + 0x20);
        if (label.find("Point") != std::string::npos && label.find("Max") == std::string::npos) {
            const Property p = PropertyAt(field, read, name);
            if (p.size == 4 && p.offset >= 0x28) offsets.push_back(p.offset);
        }
        return false;
    });
    int32_t hp = -1;

    return offsets.size() == 1 && read(prediction + uint64_t(offsets[0]), &hp, 4) && hp >= 0 && hp <= max ? hp : -1;
}

ResistLayout ResistLayoutOf(uint64_t vm_cls, const MemRead& read, const NameOf& name) {
    ResistLayout l;
    auto ptr = [&](uint64_t at) { uint64_t v = 0; return at && read(at, &v, 8) ? v : 0; };

    // the list where the diagnostic read it, in the view model the checked offsets vouch for
    const Property list = FindProperty(vm_cls, "ElemResistDataList", read, name);
    const Property inner = list.cls == "ArrayProperty" ? PropertyAt(ptr(list.field + 0x78), read, name) : Property{};
    const bool vouched = FindProperty(vm_cls, "UniqueID", read, name).offset == 0x198 && FindProperty(vm_cls, "TargetSelectState", read, name).offset == 0x1ba &&
                         list.offset == 0x100 && inner.cls == "StructProperty" && inner.size > 0 && inner.size <= 0x40;
    if (!vouched) return l;

    // its element's fields: the element (by its enum's names) and whether it is analyzed
    const uint64_t data = ptr(inner.field + 0x70);
    const Property element = FindProperty(data, "element", read, name);
    if (!BoolBits(FindProperty(data, "bIsAnalyzed", read, name), read, l.analyzed, l.analyzed_mask) || l.analyzed >= inner.size ||
        !Primitive(element.size) || element.offset < 0 || element.offset + element.size > inner.size)
        return l;
    l.element_of = EnumIndex(EnumOf(element, read), kElements, read, name);
    if (l.element_of.empty()) return l;
    l.stride = inner.size, l.element = element.offset, l.element_size = element.size;
    l.ok = true;

    return l;
}

uint16_t ReadRevealed(uint64_t vm, const ResistLayout& l, const MemRead& read) {
    struct { uint64_t data; int32_t num, max; } list{};
    if (!l.ok || !read(vm + 0x100, &list, sizeof list) || list.num <= 0 || list.num > 16) return 0;

    // each element marked analyzed (an element the enum does not name is left out)
    uint16_t seen = 0;
    for (int32_t i = 0; i < list.num; ++i) {
        const uint64_t at = list.data + uint64_t(i) * uint64_t(l.stride);
        int64_t raw = 0;
        uint8_t flag = 0;
        if (!read(at + uint64_t(l.element), &raw, size_t(l.element_size)) || !read(at + uint64_t(l.analyzed), &flag, 1)) return 0;
        const auto e = l.element_of.find(raw);
        if ((flag & l.analyzed_mask) && e != l.element_of.end() && e->second > 0) seen |= uint16_t(1u << e->second);
    }

    return seen;
}

bool Brackets(const std::vector<int>& curve, int level, int xp) {
    const size_t l = size_t(level);
    return level >= 1 && l <= curve.size() && xp >= curve[l - 1] && (l == curve.size() || xp < curve[l]);
}

int SavedExpLevel(int xp, const std::vector<int>& curve) {
    if (curve.empty() || xp < curve.front()) return -1;

    return int(std::upper_bound(curve.begin(), curve.end(), xp) - curve.begin());
}

bool RowMatches(uint64_t live_row, uint64_t table_row, const AffinityLayout& l, const MemRead& read) {
    struct Head { int32_t id, pad, level; } live{}, row{};
    int32_t faces[2] = {};
    uint8_t boss[2] = {};
    const bool ok = l.boss_mask && read(live_row + 0x30, &live, sizeof live) && read(table_row + 0x30, &row, sizeof row) &&
                    read(live_row + 0x188, &faces[0], 4) && read(table_row + 0x188, &faces[1], 4) &&
                    read(live_row + 0x150, &boss[0], 1) && read(table_row + 0x150, &boss[1], 1);

    return ok && live.id == row.id && live.level == row.level && faces[0] == faces[1] && (boss[0] & l.boss_mask) == (boss[1] & l.boss_mask);
}

BestiaryEntry TableEnemy(int id, uint64_t row, const AffinityLayout& l, bool hp_ok, int difficulty, const MemRead& read) {
    BestiaryEntry e;
    e.id = id;
    int32_t level = 0, face = 0;
    uint8_t boss = 0;
    if (!row || !read(row + 0x38, &level, 4) || !read(row + 0x188, &face, 4) || !read(row + 0x150, &boss, 1)) return e;
    e.level = level > 0 && level < 1000 ? level : -1;

    // MaxHitPoint +0x58, MaxMagicPoint +0x5c, MaxBreakPoint +0x60, each on its own: base values, the battle's own on Normal only
    // (eGameDifficulty: 0 Easy, 1 Normal, 2 Expert; the battle scales them by the difficulty)
    int32_t v = 0;
    if (hp_ok && read(row + 0x58, &v, 4) && v > 0 && v < 100000000) e.base_hp = v;
    if (l.points[0] && read(row + 0x5c, &v, 4) && v >= 0 && v < 100000000) e.base_mp = v;
    if (l.points[1] && read(row + 0x60, &v, 4) && v >= 0 && v < 100000000) e.base_bp = v;
    if (difficulty == 1) e.max_hp = e.base_hp, e.max_mp = e.base_mp, e.max_bp = e.base_bp;
    e.face = std::clamp(face, 0, 99999);
    e.boss = boss & l.boss_mask;
    e.aff = ReadAffinities(row, l, read);
    e.race = ReadRace(row, l, read);
    int32_t reward[2] = {-1, -1};  // Experience +0x154, Money +0x158: the table's values (the difficulty's effect is not known)
    if (l.rewards && read(row + 0x154, reward, sizeof reward)) e.exp = std::max(reward[0], -1), e.gil = std::max(reward[1], -1);
    int32_t drops[4] = {-1, -1, -1, -1};  // DropNormalItem, its rate, DropRareItem, its rate (+0x15c on)
    if (read(row + 0x15c, drops, sizeof drops))
        for (int k = 0; k < 2; ++k) {
            if (l.drops[2 * k]) e.drops.item[k] = std::max(drops[2 * k], -1);
            if (l.drops[2 * k + 1]) e.drops.rate[k] = std::max(drops[2 * k + 1], -1);
        }

    int32_t steal[3] = {-1, -1, -1};
    for (int k = 0; k < 3; ++k) {
        if (!l.steal[k] || !read(row + 0x16c + 4 * k, &steal[k], 4)) steal[k] = -1;
        steal[k] = std::max(steal[k], -1);
    }
    e.steal = {{steal[0], steal[1]}, {steal[2], steal[2]}};

    return e;
}

Race ReadRace(uint64_t row, const AffinityLayout& l, const MemRead& read) {
    uint8_t v = 0;
    if (l.race_names.empty() || !row || !read(row + 0x41, &v, 1)) return {};
    const auto it = l.race_names.find(v);

    return it == l.race_names.end() || it->second.empty() ? Race{} : Race{v, it->second};
}

Affinities ReadAffinities(uint64_t row, const AffinityLayout& l, const MemRead& read) {
    Affinities a;
    int32_t num = 0;
    if (!l.ok || !row || !read(row + uint64_t(l.offset) + 8, &num, 4) || num < 0 || num > 64) return a;

    // each entry: a known element's reaction (an element not listed shows nothing; a reaction not known refuses the whole read)
    bool known = true;
    ForEachMap(ReadFn{read}, row + uint64_t(l.offset), size_t(l.stride), [&](uint64_t p) {
        int64_t key = 0, value = 0;
        known = read(p, &key, size_t(l.key_size)) && read(p + uint64_t(l.value_offset), &value, size_t(l.value_size));
        const auto e = l.element_of.find(key), r = l.reaction_of.find(value);
        known = known && e != l.element_of.end() && r != l.reaction_of.end() && r->second >= 0;
        if (known && e->second > 0) a.of[e->second] = uint8_t(r->second);
        return known;
    });
    a.ok = known;

    return a;
}

void SynchroMilestones(const std::vector<int>& milestones, UnitState& u) {
    // the last milestone reached and the next one
    for (int pts : milestones) {
        if (pts <= u.sync_points) u.sync_floor = std::max(u.sync_floor, pts);
        else if (u.sync_next < 0 || pts < u.sync_next) u.sync_next = pts;
    }

    // the Mastery Rank, as the game shows it (the mastery table's own level, 0 to 9): the distinct milestones above 0 points reached
    std::vector<int> reached;
    for (int pts : milestones)
        if (pts > 0 && pts <= u.sync_points) reached.push_back(pts);
    std::sort(reached.begin(), reached.end());
    u.sync_rank = int(std::unique(reached.begin(), reached.end()) - reached.begin());
}

LadderSpot LadderAt(const std::vector<VisionLevel>& ladder, int pts) {
    LadderSpot at;
    for (const VisionLevel& l : ladder) {
        if (l.pts <= pts) at.level = std::max(at.level, l.level), at.floor = std::max(at.floor, l.pts);
        else if (at.next < 0 || l.pts < at.next) at.next = l.pts;
    }

    return at;
}

const OwnedVision* VisionOwned(const GameState& s, int vision) {
    for (const OwnedVision& w : s.visions)
        if (w.id == vision) return &w;

    return nullptr;
}

// As the game adds a parameter up (its CPP_UnitParameter getter, NOTES.md): the base, the save's additions, the gear, and what every
// vision's Mastery Ranks have added to this character (kept whichever vision is on), then each lasting percentage of that sum. The
// percentages come from the gear's passives, the character's own, its equipped abilities, and the vision's unlocked passives.
StatLine StatsWith(const GameState& s, const UnitState& u, int vision) {
    StatLine out;
    if (u.level <= 0 || u.base[1] <= 0) return out;
    static const VisionTable no_visions;  // (not read yet: the stats without what the visions add)
    static const AbilityInfo no_abilities;
    const VisionTable& table = s.vision_table ? *s.vision_table : no_visions;
    const AbilityInfo& abilities = s.abilities ? *s.abilities : no_abilities;
    int sum[kParamTypes] = {}, parts[kParamTypes] = {};
    for (int k = 0; k < kParamTypes; ++k) sum[k] = u.base[k] + u.seeds[k];
    std::vector<int> passives = u.innate;

    // the gear
    auto wear = [&](int id) {
        const auto e = s.equipment.find(id);
        if (e == s.equipment.end()) return;
        for (int k = 0; k < kParamTypes; ++k) sum[k] += e->second.params[k];
        passives.insert(passives.end(), e->second.passives.begin(), e->second.passives.end());
    };
    wear(u.weapon), wear(u.armor);
    for (int id : u.accessories) wear(id);

    // the visions: every one's mastery parameters, then the worn one's abilities
    auto points = [&](const OwnedVision& w) {
        const auto p = w.points.find(u.id);
        return p == w.points.end() ? 0 : p->second;
    };
    std::vector<int> own;  // the worn vision's mastery passives: the game takes them off the equipped abilities when it goes on
    for (const OwnedVision& w : s.visions) {
        const auto info = table.find(w.id);
        if (info == table.end()) continue;
        for (const VisionLevel& l : info->second.mastery) {
            if (l.pts > points(w)) continue;
            for (auto [type, v] : l.flats) sum[type] += v;
            if (w.id == vision) own.insert(own.end(), l.passives.begin(), l.passives.end());
        }
        if (w.id != vision) continue;
        for (const VisionLevel& l : info->second.awakening) {
            if (l.pts > w.awakening) continue;
            for (auto [type, v] : l.flats) sum[type] += v;
            passives.insert(passives.end(), l.passives.begin(), l.passives.end());
        }
    }
    passives.insert(passives.end(), own.begin(), own.end());

    // the equipped abilities (a Mastery Ability stands for all its vision's mastery passives)
    for (int id : u.skills) {
        if (id <= 0 || std::find(own.begin(), own.end(), id) != own.end()) continue;
        passives.push_back(id);
        const auto master = abilities.master_vision.find(id);
        const auto info = master == abilities.master_vision.end() ? table.end() : table.find(master->second);
        if (info != table.end())
            for (const VisionLevel& l : info->second.mastery) passives.insert(passives.end(), l.passives.begin(), l.passives.end());
    }

    // HP, MP, then Attack, Defense, Magic, Spirit (their own type and their physical or magical one), Divine, Agility
    const int at[8] = {1, 2, 5, 6, 7, 8, 16, 9}, also[8] = {0, 0, 12, 13, 14, 15, 0, 0};
    int* const to[8] = {&out.max_hp, &out.max_mp, &out.stats[0], &out.stats[1], &out.stats[2], &out.stats[3], &out.stats[4], &out.stats[5]};
    for (int k = 0; k < 8; ++k) sum[at[k]] += also[k] ? sum[also[k]] : 0;
    for (int id : passives)
        if (const auto p = abilities.passive_pct.find(id); p != abilities.passive_pct.end())
            for (auto [type, v] : p->second) parts[type] += int(int64_t(sum[type]) * v / 100);
    for (int k = 0; k < 8; ++k) *to[k] = std::max(0, std::min(sum[at[k]] + parts[at[k]], 9999));
    out.ok = true;

    return out;
}

void Reader::LoadSkillTables() {
    if (skills_loaded_ || !assets_.addr) return;
    auto table = [&](uint8_t type) {
        uint64_t dt = 0;
        ForEachMap(g_, assets_.addr + kAssetDataTables, 0x18, [&](uint64_t e) {
            if (g_.Get<uint8_t>(e) != type) return true;
            dt = g_.Get<uint64_t>(e + 8);
            return false;
        });
        return dt;
    };
    const uint64_t effects = table(kDtSkillEffect), passives = table(kDtPassiveSkill), awaken = table(kDtVisionAwakening),
                   synchro = table(kDtVisionSynchro), skills = table(kDtSkillData), commands = table(kDtCommandSkill),
                   masters = table(kDtMasterSkill), items = table(kDtItemVision);
    if (skills && !skill_details_) {
        const MemRead read = [&](uint64_t at, void* out, size_t n) { return g_.Read(at, out, n); };
        const NameOf name = [&](uint32_t id) { return Name(id); };
        skill_details_ = std::make_shared<SkillDetails>(ReadSkillDetails(skills, read, name));
    }
    if (!effects || !passives || !awaken || !synchro) return;
    LoadEffects(effects, passives, skills);
    // SKILL_EFFECT_DATA: ID +8, EffectType +0xc, turns +0x10 (-1 lasting), its condition +0x20 (0 none), ParamList +0x38. A lasting parameter change (ParameterContinuousVariation, 3)
    // holds {value, eUnitParameterType, 2 = percent}: Tronn's "+10% MP" turns a base max MP of 68 into the 74 the game shows.
    std::unordered_map<int, std::pair<int, int>> pct_effects;
    ForEachMap(g_, effects + kDataTableRows, 0x18, [&](uint64_t e) {
        const uint64_t row = g_.Get<uint64_t>(e + 8);
        if (!row || g_.Get<uint8_t>(row + 0xc) != 3) return true;
        // (not for a few turns, as a Haste Opener; not on a condition, as "when poisoned")
        if (g_.Get<int32_t>(row + 0x10, -1) > 0 || g_.Get<uint8_t>(row + 0x20) != 0) return true;
        TArr pl = g_.Get<TArr>(row + 0x38);
        int32_t p[3];
        if (pl.num >= 3 && g_.Read(pl.data, p, sizeof p) && p[2] == 2 && p[1] > 0 && p[1] < 21 && p[0] > -100 && p[0] <= 1000)
            pct_effects[g_.Get<int32_t>(row + 8)] = {p[1], p[0]};
        return true;
    });
    // PASSIVE_SKILL_DATA: ID +8, effectBundleList +0x50 (SKILL_EFFECT_BUNDLE 0x18: effectId +0), bBattleOnly +0x60
    std::unordered_map<int, std::vector<std::pair<int, int>>> pct;
    ForEachMap(g_, passives + kDataTableRows, 0x18, [&](uint64_t e) {
        const uint64_t row = g_.Get<uint64_t>(e + 8);
        if (!row || (g_.Get<uint8_t>(row + 0x60) & 1)) return true;
        TArr bl = g_.Get<TArr>(row + 0x50);
        for (int k = 0; k < bl.num && k < 8; ++k) {
            auto it = pct_effects.find(g_.Get<int32_t>(bl.data + 0x18ull * size_t(k)));
            if (it != pct_effects.end()) pct[g_.Get<int32_t>(row + 8)].push_back(it->second);
        }
        return true;
    });
    // VISION_MASTERY_DATA: vision ID +8, level +0xc, masteryPoint +0x10 (points needed), detailData +0x18 (0x18 each: parameterType +0,
    // params +8). Types (eVisionMasteryParameterType): 1 a skill {id}, 2 a passive, 3 a command, 4 a Mastery Ability, 5 a base
    // parameter {eUnitParameterType, value}; 0 an unused place.
    auto visions = std::make_shared<VisionTable>();
    auto ladder = [&](uint64_t dt, std::vector<VisionLevel> VisionInfo::* into) {
        ForEachMap(g_, dt + kDataTableRows, 0x18, [&](uint64_t e) {
            const uint64_t row = g_.Get<uint64_t>(e + 8);
            if (!row) return true;
            VisionLevel m;
            m.level = g_.Get<int32_t>(row + 0xc), m.pts = g_.Get<int32_t>(row + 0x10);
            TArr dl = g_.Get<TArr>(row + 0x18);
            for (int k = 0; k < dl.num && k < 16; ++k) {
                const uint64_t d = dl.data + 0x18ull * size_t(k);
                TArr pl = g_.Get<TArr>(d + 8);
                int32_t p[2] = {-1, -1};
                if (pl.num >= 1) g_.Read(pl.data, p, 4 * size_t(std::min(pl.num, 2)));
                const uint8_t type = g_.Get<uint8_t>(d);
                if (p[0] <= 0) continue;
                if (type == 1) m.skills.push_back(p[0]);
                if (type == 2) m.passives.push_back(p[0]);
                if (type == 3) m.commands.push_back(p[0]);
                if (type == 4) m.masters.push_back(p[0]);
                if (type == 5 && pl.num >= 2 && p[0] < kParamTypes) m.flats.push_back({p[0], p[1]});
            }
            ((*visions)[g_.Get<int32_t>(row + 8)].*into).push_back(std::move(m));
            return true;
        });
    };
    ladder(awaken, &VisionInfo::awakening), ladder(synchro, &VisionInfo::mastery);
    for (auto& [id, info] : *visions)
        for (auto* l : {&info.awakening, &info.mastery})
            std::stable_sort(l->begin(), l->end(), [](const VisionLevel& x, const VisionLevel& y) { return x.pts < y.pts; });

    // VISION_ITEM_DATA: ID +8, finishBlowSkill +0x80, roles +0x90 (eUnitRole: 1 Attacker .. 6 Jammer)
    if (items)
        ForEachMap(g_, items + kDataTableRows, 0x18, [&](uint64_t e) {
            const uint64_t row = g_.Get<uint64_t>(e + 8);
            const auto it = row ? visions->find(g_.Get<int32_t>(row + 8)) : visions->end();
            if (it == visions->end()) return true;
            it->second.resonance = g_.Get<int32_t>(row + 0x80, -1);
            const TArr roles = g_.Get<TArr>(row + 0x90);
            for (int k = 0; k < roles.num && k < 6; ++k)
                if (const uint8_t r = g_.Get<uint8_t>(roles.data + size_t(k)); r >= 1 && r <= 6) it->second.roles.push_back(r);
            return true;
        });

    // the abilities' AP (SKILL_BASE_DATA: ID +8, equipCost +0x3c), and the Mastery Abilities' visions (MASTER_SKILL_DATA +0x50)
    auto abilities = std::make_shared<AbilityInfo>();
    for (uint64_t dt : {skills, passives, commands, masters}) {
        if (!dt) continue;
        ForEachMap(g_, dt + kDataTableRows, 0x18, [&](uint64_t e) {
            const uint64_t row = g_.Get<uint64_t>(e + 8);
            if (!row) return true;
            const int id = g_.Get<int32_t>(row + 8), cost = g_.Get<int32_t>(row + 0x3c, -1);
            if (cost >= 0 && cost < 1000) abilities->cost[id] = cost;
            if (dt == masters) abilities->master_vision[id] = g_.Get<int32_t>(row + 0x50);
            return true;
        });
    }
    abilities->passive_pct = std::move(pct);
    skills_loaded_ = !abilities->passive_pct.empty() && !visions->empty();
    abilities_ = std::move(abilities), vision_table_ = std::move(visions);
}

// The effects the descriptions' tokens name: every SKILL_EFFECT_DATA's ParamList (+0x38) and turns, and each passive's and skill's
// effects in order (their SKILL_EFFECT_BUNDLE list: effectId +0, 0x18 each). The passives' list is at the checked +0x50; the skills'
// offset comes from the game's reflection (UDataTable.RowStruct +0x28), trusted only when the same walk gives the passives' +0x50
// and the row structs carry the names they should. Anything else leaves the skills without effects: their tokens show the mark.
void Reader::LoadEffects(uint64_t effects, uint64_t passives, uint64_t skills) {
    const MemRead read = [&](uint64_t at, void* out, size_t n) { return g_.Read(at, out, n); };
    const NameOf name = [&](uint32_t id) { return Name(id); };

    // every effect's parameters, and its duration (effectEndActionNum) where the reflection vouches for it
    const int turn_at = EffectDurationOffset(g_.Get<uint64_t>(effects + 0x28), read, name);
    std::unordered_map<int, Effect> params;
    ForEachMap(g_, effects + kDataTableRows, 0x18, [&](uint64_t e) {
        const uint64_t row = g_.Get<uint64_t>(e + 8);
        TArr pl = row ? g_.Get<TArr>(row + 0x38) : TArr{};
        if (!row || pl.num < 0 || pl.num > 16) return true;
        Effect fx{std::vector<int>(size_t(pl.num))};
        const int turn = turn_at > 0 ? g_.Get<int32_t>(row + uint64_t(turn_at), -1) : -1;
        fx.turn = turn >= 0 && turn < 100 ? turn : -1;
        if (fx.params.empty() || g_.Read(pl.data, fx.params.data(), fx.params.size() * 4)) params[g_.Get<int32_t>(row + 8)] = std::move(fx);
        return true;
    });

    // a table's rows: id -> its effects' parameters, from the bundle list at `list`
    auto rows = [&](uint64_t dt, int list, std::unordered_map<int, EffectParams>& out) {
        ForEachMap(g_, dt + kDataTableRows, 0x18, [&](uint64_t e) {
            const uint64_t row = g_.Get<uint64_t>(e + 8);
            TArr bl = row ? g_.Get<TArr>(row + uint64_t(list)) : TArr{};
            if (!row || bl.num <= 0 || bl.num > 8) return true;
            EffectParams fx;
            for (int k = 0; k < bl.num; ++k) {
                auto it = params.find(g_.Get<int32_t>(bl.data + 0x18ull * size_t(k)));
                fx.push_back(it == params.end() ? Effect{} : it->second);
            }
            out[g_.Get<int32_t>(row + 8)] = std::move(fx);
            return true;
        });
    };
    auto table = std::make_shared<SkillEffects>();
    rows(passives, 0x50, table->passives);

    // the skills' list, through the reflection the passives' checked offset vouches for
    const uint64_t passive_row = g_.Get<uint64_t>(passives + 0x28), skill_row = skills ? g_.Get<uint64_t>(skills + 0x28) : 0;
    const bool vouched = Name(g_.Get<uint32_t>(passive_row + 0x18)) == "PASSIVE_SKILL_DATA" &&
                         StructArrayOffset(passive_row, "SKILL_EFFECT_BUNDLE", read, name) == 0x50 &&
                         Name(g_.Get<uint32_t>(skill_row + 0x18)) == "SKILL_DATA";
    const int list = vouched ? StructArrayOffset(skill_row, "SKILL_EFFECT_BUNDLE", read, name) : -1;
    if (list > 0) rows(skills, list, table->skills);

    effects_ = std::move(table);
}

// An FText from a string table, as displayed: TextData -> string table history (+0x20) -> shared display string (+0x40),
// whose FString is at +8 (this build; checked on MAP_DATA.Name).
std::string Reader::FTextString(uint64_t ftext, int max_chars) {
    const uint64_t td = g_.Get<uint64_t>(ftext);
    const uint64_t rec = td ? g_.Get<uint64_t>(td + 0x20) : 0;
    const uint64_t disp = rec ? g_.Get<uint64_t>(rec + 0x40) : 0;
    struct { uint64_t data; int32_t num, max; } fs{};
    const bool localized = disp && g_.Read(disp + 8, &fs, sizeof fs) && fs.data && fs.num > 1 && fs.num <= max_chars && fs.max >= fs.num;
    // A generated text (a formatted one: the quests' "Chapter 1 - ...") holds its string itself, an FString at +0x18
    if (!localized && !(td && g_.Read(td + 0x18, &fs, sizeof fs) && fs.data && fs.num > 1 && fs.num <= max_chars && fs.max >= fs.num && fs.max < 65536))
        return "";
    std::vector<uint16_t> w(size_t(fs.num));
    if (!g_.Read(fs.data, w.data(), w.size() * 2)) return "";
    std::string out;
    for (size_t i = 0; i + 1 < w.size(); ++i) {
        const uint32_t c = w[i];
        if (c < 0x80) out += char(c);
        else if (c < 0x800) { out += char(0xC0 | (c >> 6)); out += char(0x80 | (c & 0x3F)); }
        else { out += char(0xE0 | (c >> 12)); out += char(0x80 | ((c >> 6) & 0x3F)); out += char(0x80 | (c & 0x3F)); }
    }
    return out;
}

// An FString (data, num, max) as UTF-8
std::string Reader::FStringAt(uint64_t fstring, int max_chars) {
    struct { uint64_t data; int32_t num, max; } fs{};
    if (!g_.Read(fstring, &fs, sizeof fs) || !fs.data || fs.num <= 1 || fs.num > max_chars || fs.max < fs.num) return "";
    std::vector<uint16_t> w(size_t(fs.num));
    if (!g_.Read(fs.data, w.data(), w.size() * 2)) return "";
    std::string out;
    for (size_t i = 0; i + 1 < w.size(); ++i) {
        const uint32_t c = w[i];
        if (c < 0x80) out += char(c);
        else if (c < 0x800) { out += char(0xC0 | (c >> 6)); out += char(0x80 | (c & 0x3F)); }
        else { out += char(0xE0 | (c >> 12)); out += char(0x80 | ((c >> 6) & 0x3F)); out += char(0x80 | (c & 0x3F)); }
    }
    return out;
}

// A string table text the game has not looked up yet (no display string; the quest journal does that when it opens): its
// reference (TextData +0x20) names the table (FName +0x20) and the key (FTextKey index +0x28). The loaded UStringTable of that
// name holds its FStringTable at +0x28, whose KeysToEntries set (+0x20: elements of 0x20, the key's index at +0, the entry at
// +8) gives the entry, and the entry its source text (FString +0x10, the game's Japanese). Checked live on side quest 14:
// ST_EventQuestTitle, key 0x10b09, 「きれいごとを胸に抱いて」, which the game's ja locres has as EventQuestTitle_032.
bool Reader::StringTableSource(uint64_t ftext, std::string& ns, std::string& src) {
    const uint64_t td = g_.Get<uint64_t>(ftext);
    const uint64_t rec = td ? g_.Get<uint64_t>(td + 0x20) : 0;
    if (!rec) return false;
    const uint32_t table = g_.Get<uint32_t>(rec + 0x20), key = g_.Get<uint32_t>(rec + 0x28);
    const std::string path = Name(table);  // /Game/.../ST_EventQuestTitle.ST_EventQuestTitle
    const auto it = string_tables_.find(path.substr(path.rfind('.') + 1));
    if (it == string_tables_.end() || !Alive(it->second)) return false;
    const uint64_t st = g_.Get<uint64_t>(it->second.addr + 0x28);
    const TArr els = st ? g_.Get<TArr>(st + 0x20) : TArr{};
    if (!els.data || els.num <= 0 || els.num > 65536) return false;
    std::vector<uint8_t> b(size_t(els.num) * 0x20);
    if (!g_.Read(els.data, b.data(), b.size())) return false;
    for (size_t i = 0; i < size_t(els.num); ++i) {
        uint32_t k;
        uint64_t entry;
        std::memcpy(&k, &b[i * 0x20], 4);
        std::memcpy(&entry, &b[i * 0x20 + 8], 8);
        if (k != key || !entry) continue;
        src = FStringAt(entry + 0x10, 512);
        ns = it->first;
        return !src.empty() && !ns.empty();
    }
    return false;
}

Property MapDangerProperty(uint64_t row_struct, const MemRead& read, const NameOf& name) {
    const Property id = FindProperty(row_struct, "ID", read, name);
    const Property map_type = FindProperty(row_struct, "MapType", read, name);
    if (id.offset != 8 || id.cls != "IntProperty" || map_type.offset != 0x101) return {};
    const Property danger = FindProperty(row_struct, "DangerLevel", read, name);
    if (danger.offset < 8 || (danger.cls != "IntProperty" && danger.cls != "ByteProperty" && danger.cls != "EnumProperty")) return {};

    return danger.size == 1 || danger.size == 4 ? danger : Property{};
}

TextRef Reader::ReadTextRef(uint64_t ftext) {
    TextRef t;
    t.text = FTextString(ftext, 512);
    if (t.text.empty()) StringTableSource(ftext, t.ns, t.src);
    return t;
}

namespace {
constexpr uint64_t kSaveUnits = 0x70;  // CPP_MuchaGameSaveData.unitList: TArray<SaveData_Unit 0x60>
// UNIT_PARAMETER (the row the live unit parameter holds at +0xc8)
constexpr uint64_t kRowName = 0x10, kRowSaveId = 0x34, kRowLevel = 0x38, kRowRace = 0x41, kRowMaxHp = 0x58, kRowElemRes = 0x80,
                   kRowStatusRes = 0xd0, kRowBoss = 0x150, kRowDrop = 0x15c, kRowRareDrop = 0x164, kRowSteal = 0x16c,
                   kRowRareSteal = 0x170, kRowFace = 0x188, kRowTraits = 0x190;
constexpr uint64_t kFTextSize = 0x18;
} // namespace

void Reader::ReadLibra(GameState& s) {
    const uint64_t now = NowMs();
    bool missing = false;
    for (BattleUnit& b : s.battle) {  // the max HP the game shows, from each unit's view model
        const auto it = b.param ? unit_vms_.find(b.param) : unit_vms_.end();
        if (it == unit_vms_.end() || g_.Get<uint64_t>(it->second + kUnitVmParam) != b.param) { missing = true; continue; }
        const uint64_t hp = g_.Get<uint64_t>(it->second + kUnitVmHpVm);
        const int32_t mx = hp ? g_.Get<int32_t>(hp + kPointMax) : 0;
        if (mx > 0 && mx < 10000000) b.max_hp = mx;
    }
    // The labels, once the assets are there (they load with the battle UI), again while any is still empty
    if (now - libra_text_ms_ > 3000 && (libra_text_.empty() || std::any_of(libra_text_.begin(), libra_text_.end(), [](const auto& e) { return e.second.text.empty() && e.second.src.empty(); }))) {
        libra_text_ms_ = now;
        if (Alive(libra_da_))  // EntryStyleMap +0xc0: Map<GameplayTag, BtlLibraEntryStyle 0x40> (element 0x50; the style's Name at +8)
            ForEachMap(g_, libra_da_.addr + 0xc0, 0x50, [&](uint64_t e) {
                const std::string tag = Name(g_.Get<uint32_t>(e));
                const std::string k = tag.rfind("UI.Battle.Libra.Entry.Style.", 0) == 0 ? tag.substr(28) : tag;
                libra_text_[k] = ReadTextRef(e + 8 + 8);
                return true;
            });
        if (Alive(race_da_))  // RacePropertyMap +0x30: Map<eRace, UIRaceProperty {Name}> (element 0x20)
            ForEachMap(g_, race_da_.addr + 0x30, 0x20, [&](uint64_t e) {
                libra_text_["race" + std::to_string(g_.Get<uint8_t>(e))] = ReadTextRef(e + 8);
                return true;
            });
        if (Alive(resist_da_))  // ResistancePropertyMap +0x40: Map<eResistance, UIResistanceProperty {Name, ..}> (element 0x48)
            ForEachMap(g_, resist_da_.addr + 0x40, 0x48, [&](uint64_t e) {
                libra_text_["res" + std::to_string(g_.Get<uint8_t>(e))] = ReadTextRef(e + 8);
                return true;
            });
    }
    s.libra_text = libra_text_;
    // The kinds of enemy in the battle, in the order they stand
    std::vector<EnemyInfo> out;
    for (const BattleUnit& b : s.battle) {
        if (!b.enemy || !b.param) continue;
        auto it = std::find_if(out.begin(), out.end(), [&](const EnemyInfo& e) { return e.id == b.id; });
        if (it == out.end()) {
            EnemyInfo& r = libra_rows_[b.id];
            const bool texts_missing = r.name.text.empty() && r.name.src.empty();
            if (r.id != b.id || (texts_missing && now - libra_rows_ms_[b.id] > 3000)) {
                libra_rows_ms_[b.id] = now;
                const uint64_t row = b.param + kUpRow;
                r = EnemyInfo{};
                r.id = b.id;
                r.save_id = g_.Get<int32_t>(row + kRowSaveId);
                r.level = g_.Get<int32_t>(row + kRowLevel);
                r.race = g_.Get<uint8_t>(row + kRowRace);
                r.max_hp = g_.Get<int32_t>(row + kRowMaxHp);
                r.boss = g_.Get<uint8_t>(row + kRowBoss) & 1;
                r.face = g_.Get<int32_t>(row + kRowFace);
                r.name = ReadTextRef(row + kRowName);
                ForEachMap(g_, row + kRowElemRes, 0xc, [&](uint64_t e) {  // Map<eElement, eResistance>
                    uint8_t kv[2] = {};
                    if (g_.Read(e, kv, 2) && kv[0] < 9) r.resist[kv[0]] = kv[1];
                    return true;
                });
                ForEachMap(g_, row + kRowStatusRes, 0x10, [&](uint64_t e) {  // Map<eUnitStatusCondition, int percent>
                    if (g_.Get<int32_t>(e + 4) >= 100) r.immune.push_back(g_.Get<uint8_t>(e));
                    return true;
                });
                std::sort(r.immune.begin(), r.immune.end());
                auto item = [&](uint64_t off) { const int32_t v = g_.Get<int32_t>(row + off); return v > 0 ? v : -1; };
                r.drop = item(kRowDrop), r.rare_drop = item(kRowRareDrop), r.steal = item(kRowSteal), r.rare_steal = item(kRowRareSteal);
                const TArr tr = g_.Get<TArr>(row + kRowTraits);
                for (int32_t i = 0; tr.data && i < tr.num && i < 8; ++i) r.traits.push_back(ReadTextRef(tr.data + kFTextSize * uint64_t(i)));
            }
            out.push_back(r);
            it = out.end() - 1;
        }
        ++it->count;
        it->units.push_back({std::max(0, b.hp), b.max_hp > 0 ? b.max_hp : b.hp, b.staggered});
        if (b.hp > 0) {
            if (!it->alive) it->hp = b.hp, it->max_hp = b.max_hp > 0 ? b.max_hp : it->max_hp;
            ++it->alive;
        }
    }
    // What the save knows of them (about once a second: Libra and a hit with an element change it during the battle)
    if (now - libra_save_ms_ > 900) {
        libra_save_ms_ = now;
        libra_known_.clear();
        const uint64_t save = g_.Get<uint64_t>(save_mgr_.addr + kSaveMgrGameSave);
        const TArr ul = save ? g_.Get<TArr>(save + kSaveUnits) : TArr{};
        if (ul.data && ul.num > 0 && ul.num < 8192) {
            std::vector<uint8_t> b(size_t(ul.num) * 0x60);
            if (g_.Read(ul.data, b.data(), b.size()))
                for (int32_t i = 0; i < ul.num; ++i) {
                    int32_t sid, def;
                    std::memcpy(&sid, &b[size_t(i) * 0x60], 4);
                    if (std::none_of(out.begin(), out.end(), [&](const EnemyInfo& e) { return e.save_id == sid; })) continue;
                    std::memcpy(&def, &b[size_t(i) * 0x60 + 8], 4);
                    Known k;
                    k.analyzed = b[size_t(i) * 0x60 + 4] & 1;
                    k.defeated = def;
                    ForEachMap(g_, ul.data + 0x60ull * uint64_t(i) + 0x10, 0xc, [&](uint64_t e) {  // Map<eElement, bool>
                        uint8_t kv[2] = {};
                        if (g_.Read(e, kv, 2) && kv[0] < 16 && (kv[1] & 1)) k.known |= uint16_t(1u << kv[0]);
                        return true;
                    });
                    libra_known_[sid] = k;
                }
        }
    }
    for (EnemyInfo& e : out) {
        const auto k = libra_known_.find(e.save_id);
        if (k == libra_known_.end()) continue;
        e.known_save = true, e.analyzed = k->second.analyzed, e.defeated = k->second.defeated, e.known = k->second.known;
    }
    // What the battle knows now: the save only takes Libra and the elements found out when the battle ends, the units' view models
    // (CPP_VM_BtlUnitParam bIsAnalyzed +0x1b8, ElemResistDataList +0x100: UIUnitElemResistData {element, resistance,
    // bIsAnalyzed} 3 bytes each) have them at once, and the game's Libra window shows from them
    for (EnemyInfo& e : out) {
        uint64_t vm = 0;
        for (const BattleUnit& b : s.battle) {
            if (!b.enemy || b.id != e.id || !b.param) continue;
            const auto it = unit_vms_.find(b.param);
            if (it != unit_vms_.end() && g_.Get<uint64_t>(it->second + kUnitVmParam) == b.param) { vm = it->second; break; }
        }
        if (vm) {
            e.analyzed = e.analyzed || (g_.Get<uint8_t>(vm + kUnitVmAnalyzed) & 1);
            const TArr l = g_.Get<TArr>(vm + kUnitVmElemResist);
            uint8_t buf[3 * 16] = {};
            if (l.num >= 0 && l.num <= 16 && (l.num == 0 || (l.data && g_.Read(l.data, buf, size_t(l.num) * 3)))) {
                for (int32_t i = 0; i < l.num; ++i) {
                    const uint8_t el = buf[i * 3], res = buf[i * 3 + 1];
                    const bool known = e.analyzed || (buf[i * 3 + 2] & 1) || (el < 16 && (e.known >> el & 1));
                    if (known && el < 16) e.known |= uint16_t(1u << el);
                    e.affinities.push_back({el, res, known});
                }
                continue;
            }
        } else missing = true;
        for (int el = 1; el <= 8; ++el)  // (no view model: the table row, and what the save knows)
            if (e.resist[el]) e.affinities.push_back({uint8_t(el), e.resist[el], e.analyzed || (e.known >> el & 1)});
    }
    if (missing && now - last_vm_find_ms_ > 500) last_vm_find_ms_ = now, FindUnitVms(s);
    s.enemies = std::move(out);
}

void Reader::LoadMapRows() {
    if (rows_loaded_) return;
    size_t n = 0;
    const MemRead read = [&](uint64_t at, void* out, size_t count) { return g_.Read(at, out, count); };
    const NameOf name = [&](uint32_t id) { return Name(id); };
    for (const Obj& t : map_tables_) {
        if (!Alive(t)) continue;
        const uint64_t row_struct = RowStruct(t.addr, "MAP_DATA", read, name);
        const Property danger = MapDangerProperty(row_struct, read, name);
        ForEachMap(g_, t.addr + kDataTableRows, 0x18, [&](uint64_t e) {
            const uint64_t row = g_.Get<uint64_t>(e + 8);
            if (!row) return true;
            MapRow& r = map_rows_[g_.Get<int32_t>(row + 8)];
            r.found = true, r.row = row;
            r.group = g_.Get<int32_t>(row + 0x10);  // GroupId (a dungeon's floors share one)
            r.same = g_.Get<int32_t>(row + 0x18);   // sameMapId
            r.type = g_.Get<uint8_t>(row + 0x101);  // MapType
            int32_t value = 0;
            r.danger = danger.offset >= 0 && read(row + uint64_t(danger.offset), &value, size_t(danger.size)) && value >= 0 ? value : -1;
            ++n;
            return true;
        });
    }
    rows_loaded_ = n > 100;  // (the tables are all there: a few hundred maps)
}

const Reader::MapRow& Reader::MapInfo(int id) {
    LoadMapRows();
    MapRow& r = map_rows_[id];
    if (r.found && r.name.empty() && NowMs() - r.name_ms > 3000) {  // the name: looked up again until the game has it
        r.name_ms = NowMs();
        r.name = FTextString(r.row + 0x20);  // MAP_DATA.Name
        // (a place the player is not in: the game has not looked its name up, so its string table entry, for the locres)
        if (r.name.empty() && r.name_src.empty()) StringTableSource(r.row + 0x20, r.name_ns, r.name_src);
    }
    return r;
}

std::vector<int> Reader::Mates(int id) {
    std::vector<int> out{id};
    const MapRow& m = MapInfo(id);
    for (auto& [j, r] : map_rows_) {
        if (j == id || !r.found) continue;
        if ((m.group > 0 && (r.group == m.group || j == m.group)) || (m.same > 0 && (r.same == m.same || j == m.same))) out.push_back(j);
    }
    return out;
}

std::string Reader::MapName(int id) { return MapInfo(id).name; }

void Reader::ReadUnitParams(GameState& s) {
    std::unordered_map<int, uint64_t> by_id;
    for (const Obj& o : unit_params_)
        if (Alive(o)) by_id[g_.Get<int32_t>(o.addr + kUpId)] = o.addr;
    for (UnitState& u : s.units) {
        // The save's points belong to this specific wearer and equipped Vision (none yet: 0, when the player has it).
        const OwnedVision* w = VisionOwned(s, u.vision);
        if (w) {
            const auto p = w->points.find(u.id);
            u.sync_points = p == w->points.end() ? 0 : p->second;
        }
        if (const auto t = s.vision_table ? s.vision_table->find(u.vision) : VisionTable::const_iterator{}; w && s.vision_table && t != s.vision_table->end()) {
            std::vector<int> milestones;
            for (const VisionLevel& row : t->second.mastery) milestones.push_back(row.pts);
            if (!milestones.empty()) SynchroMilestones(milestones, u);
        }
        auto it = by_id.find(u.id);
        if (it == by_id.end()) continue;
        const uint64_t a = it->second;
        int32_t lv = g_.Get<int32_t>(a + kUpLevel), base[3] = {}, st[6] = {};
        g_.Read(a + kUpMaxHp, base, sizeof base);
        g_.Read(a + kUpStats, st, sizeof st);
        if (lv <= 0 || lv > 999 || base[0] <= 0) continue;
        u.level = lv;
        u.base[1] = base[0], u.base[2] = base[1];
        u.base[5] = st[0], u.base[6] = st[1], u.base[7] = st[2], u.base[8] = st[3], u.base[16] = st[4], u.base[9] = st[5];
        const StatLine now = StatsWith(s, u, u.vision);
        if (!now.ok) continue;
        u.max_hp = now.max_hp, u.max_mp = now.max_mp;
        std::copy(now.stats, now.stats + 6, u.stats);
    }
}

void Reader::Update(const EdenDsmodHostApi* host, GameState& out) {
    g_.Set(host);
    out = GameState{};
    const uint64_t now = NowMs();
    const bool stale = !Alive(save_mgr_) || !Alive(game_mode_) || (minimap_.addr && !Alive(minimap_)) || (battle_.addr && !Alive(battle_)) ||
                       (controller_.addr && !Alive(controller_));
    // The periodic rescan walks the whole object array (tens of thousands of reads): in a battle, where HP
    // must keep up, only when an object went away, or every 10 s.
    const bool battle_before = was_battle_;
    was_battle_ = false;
    // In a battle the command menu's objects appear after it starts: look again every 2 s until they are found
    const uint64_t period = battle_before ? (cmd_vm_.addr && Alive(cmd_vm_) ? 10000u : 2000u) : 3000u;
    if (stale || now - last_scan_ms_ > period) {
        Scan();
        last_scan_ms_ = now;
    }
    if (!save_mgr_.addr) { out.status = "waiting for the game"; return; }
    out.in_game = Alive(game_mode_);
    if (!out.in_game) return;  // title / boot: the save object holds default data until a game is loaded
    ReadSave(out);
    LoadEquipment();
    LoadSkillTables();
    LoadConsumables();
    LoadUnitTable();
    if (out.save_ok) RecordsByUnit(out);
    LoadStatusInfo();
    out.equipment = equipment_;
    out.consumables = consumables_;
    out.skill_details = skill_details_;
    out.effects = effects_;
    out.vision_table = vision_table_, out.abilities = abilities_;
    ReadQuestList(out);
    if (out.save_ok) ReadUnitParams(out);
    if (out.save_ok) LoadExpCurves(out);
    if (minimap_.addr) ReadMap(out);
    if (battle_.addr) ReadBattle(out);
    if (out.save_ok) ReadTableEnemies(out);
    if (out.in_battle) ReadMenu(out);
    if (out.in_battle) ReadLibra(out);
    if (out.in_battle) ReadResult(out);
    if (out.in_battle && !out.result.showing) ReadTimeline(out);  // (the results: the battle is won, its turns are over)
    else turn_now_.clear(), turn_next_.clear(), acting_ = {-1, -1};
    was_battle_ = out.in_battle;
}

void NoteBattleChanges(BattleChanges& log, GameState& s) {
    if (!s.in_battle) {
        log = {};
        s.changes.clear();
        return;
    }
    if (s.result.showing) {
        log.previous.clear();
        s.changes = log.rows;
        return;
    }

    // the timeline identifies the active unit; a returning command menu starts a new group
    const auto* actor = s.acting >= 0 && s.acting < int(s.battle.size()) ? &s.battle[size_t(s.acting)] : nullptr;
    const uint64_t active = actor ? actor->unit : 0;
    const bool choosing = s.menu.open;
    if (active != log.actor || s.acting_phase != log.phase || choosing != log.choosing) {
        log.actor = active;
        log.phase = s.acting_phase;
        log.choosing = choosing;
        log.turn_start = log.rows.size();
    }

    // compare successive observations of the same battle unit
    std::unordered_map<uint64_t, BattleChanges::Points> current;
    for (const BattleUnit& unit : s.battle) {
        if (!unit.unit) continue;
        current.emplace(unit.unit, BattleChanges::Points{unit.id, unit.hp, unit.mp});
        const auto old = log.previous.find(unit.unit);
        if (old == log.previous.end() || old->second.id != unit.id) continue;
        const int hp = unit.hp >= 0 && old->second.hp >= 0 ? unit.hp - old->second.hp : 0;
        const int mp = unit.mp >= 0 && old->second.mp >= 0 ? unit.mp - old->second.mp : 0;
        if (!hp && !mp) continue;
        const bool ko = hp < 0 && unit.hp == 0;
        auto& rows = log.rows;
        auto match = std::find_if(rows.rbegin(), rows.rend() - log.turn_start, [&](const BattleChange& change) {
            return change.target == unit.unit && change.target_id == unit.id;
        });
        if (match != rows.rend() - log.turn_start &&
            (!hp || !match->hp || (hp > 0) == (match->hp > 0)) &&
            (!mp || !match->mp || (mp > 0) == (match->mp > 0))) {
            match->hp += hp;
            match->mp += mp;
            match->ko |= ko;
        } else {
            rows.push_back({unit.unit, actor ? actor->id : 0, unit.id, hp, mp, ko});
            if (rows.size() > kBattleChangeRows) {
                rows.erase(rows.begin());
                if (log.turn_start) --log.turn_start;
            }
        }
    }
    log.previous = std::move(current);
    s.changes = log.rows;
}

void NoteBattleStats(BattleStats& st, const GameState& s, uint64_t now_ms, bool start_seen) {
    if (!s.in_battle) {
        st = {};
        return;
    }
    if (!st.on) {  // the battle starts (or the companion finds it under way)
        st.on = true, st.partial = !start_seen, st.start_ms = now_ms;
        st.records_ok = s.records_ok;
        for (const auto& [id, r] : s.records) st.wins_before[id] = r.defeats;
    }
    if (st.end_ms) return;  // (the results: the record is complete)
    if (s.result.showing) {
        st.end_ms = now_ms;
        return;
    }

    // the party's members (a Vision counts for its member), and the one acting
    auto member = [&](const BattleUnit& u) -> BattleStats::Member* {
        uint64_t unit = u.owner ? u.owner : u.unit;
        for (const BattleUnit& o : s.battle)
            if (o.unit == unit && !o.enemy && !o.owner)
                for (auto& m : st.members) if (m.id == o.id) return &m;
        return nullptr;
    };
    for (const BattleUnit& u : s.battle)
        if (!u.enemy && !u.owner && std::none_of(st.members.begin(), st.members.end(), [&](const auto& m) { return m.id == u.id; }))
            st.members.push_back({u.id});
    const BattleUnit* actor = s.acting >= 0 && s.acting < int(s.battle.size()) ? &s.battle[size_t(s.acting)] : nullptr;
    BattleStats::Member* acting = actor && !actor->enemy ? member(*actor) : nullptr;

    // each unit's HP change since the last read
    for (const BattleUnit& u : s.battle) {
        if (!u.unit || u.hp < 0) continue;
        const auto last = st.hp.find(u.unit);
        const int change = last != st.hp.end() && last->second.first == u.id ? u.hp - last->second.second : 0;
        st.hp[u.unit] = {u.id, u.hp};
        BattleStats::Member* m = !u.enemy && !u.owner ? member(u) : nullptr;
        if (m && change < 0) m->taken -= change;
        if (m && change > 0) m->healed += change;
        if (u.enemy && change < 0 && acting) acting->dealt -= change, acting->kos += u.hp == 0;
    }
}

std::vector<std::string> StoryEntries(const std::vector<std::string>& log) {
    std::vector<std::string> out;
    for (size_t i = 0; i < log.size(); ++i) {
        bool later = false;
        for (size_t j = i + 1; j < log.size() && !later; ++j) later = log[j].compare(0, log[i].size(), log[i]) == 0;
        if (!later) out.push_back(log[i]);
    }
    return out;
}

// ---- The conversation log ----
// A read's backlog continues the log where its first lines are the log's last ones (the longest such overlap), and its lines after
// that are new. No overlap (a new scene, or more than the whole backlog went by between reads): every line is new.
size_t TalkOverlap(const std::vector<TalkLine>& seen, const std::vector<TalkLine>& backlog) {
    for (size_t k = std::min(seen.size(), backlog.size()); k > 0; --k) {
        bool same = true;
        for (size_t i = 0; i < k && same; ++i) same = seen[seen.size() - k + i] == backlog[i];
        if (same) return k;
    }
    return 0;
}

const char* const kTalkGap = "- some lines were not captured -";

size_t MergeTalk(TalkLog& log, const std::vector<TalkLine>& backlog) {
    if (backlog.empty()) return 0;
    // a shorter read that is the start of the last window is a partial read (a window never shrinks): nothing new, the window stays
    if (backlog.size() < log.window.size() && std::equal(backlog.begin(), backlog.end(), log.window.begin())) return 0;
    const std::vector<TalkLine> before = std::move(log.window);
    log.window = backlog;
    // against the last window read (a log with no window yet: against its own last lines)
    size_t keep = TalkOverlap(before.empty() ? log.seen : before, backlog);
    bool gap = false;
    if (!keep && !before.empty() && backlog.size() >= before.size()) {  // a window never shrinks: lines went by unread
        const size_t recent = std::min<size_t>(log.seen.size(), 64);  // (a bad read in between: the log's recent lines still join it)
        const std::vector<TalkLine> tail(log.seen.end() - long(recent), log.seen.end());
        keep = TalkOverlap(tail, backlog);
        gap = !keep && !log.seen.empty();
    }
    size_t added = backlog.size() - keep;
    if (gap) log.seen.push_back({"", kTalkGap}), ++added;
    for (size_t i = keep; i < backlog.size(); ++i) log.seen.push_back(backlog[i]);
    return added;
}

void SeedTalk(TalkLog& log, const std::vector<TalkLine>& backlog) { log.window = backlog; }

bool NewGame(TalkLog& log, bool loaded, float play_time) {
    const bool other = loaded || (play_time > 0 && play_time < log.play_time - 1.f);  // (0: not read this time)
    if (other) log = TalkLog{};
    if (play_time > 0) log.play_time = play_time;
    return other;
}

int TalkWindow(const TalkLog& log, int first, std::vector<DialogLine>& out) {
    out.clear();
    const int n = int(log.seen.size());
    const int start = first < 0 ? std::max(0, n - kTalkWindow) : std::min(first, std::max(0, n - 1));
    const int end = std::min(n, start + kTalkWindow);
    for (int i = start; i < end; ++i) {
        out.push_back({PlainText(log.seen[size_t(i)].speaker), log.seen[size_t(i)].text});  // (the line's markup is drawn: ffr_rich.h)
    }

    return start;
}

Affinities EnemyAffinities(const Affinities& live, const GameState& s, int id) {
    const auto t = s.table_enemies.find(id);
    return live.ok || t == s.table_enemies.end() ? live : t->second.aff;
}

bool Scanned(const GameState& s, int id) {
    if (std::any_of(s.enemies.begin(), s.enemies.end(), [&](const EnemyInfo& e) { return e.id == id && e.analyzed; })) return true;
    const auto r = s.records_ok ? s.records.find(id) : s.records.end();

    return r != s.records.end() && r->second.analyzed;
}

namespace {
// The race is the game's Libra's "Type": unknown (the list's "Other") until the monster is scanned
std::vector<BestiaryEntry> HideUnscanned(std::vector<BestiaryEntry> list, const GameState& s) {
    for (BestiaryEntry& e : list)
        if (!Scanned(s, e.id)) e.race = {};

    return list;
}
} // namespace

std::vector<BestiaryEntry> MergeBestiary(const std::vector<BestiaryEntry>& met, const GameState& s) {
    if (!s.records_ok) return HideUnscanned(met, s);
    auto table = [&](int id) { const auto t = s.table_enemies.find(id); return t == s.table_enemies.end() ? nullptr : &t->second; };

    // the enemies met: the record's wins, the table's affinities when the battle did not read them
    std::vector<BestiaryEntry> out = met;
    for (BestiaryEntry& e : out) {
        const auto r = s.records.find(e.id);
        if (r != s.records.end()) e.defeats = r->second.defeats;
        e.aff = EnemyAffinities(e.aff, s, e.id);
        if (e.race.value == 0 && table(e.id)) e.race = table(e.id)->race;
        if (e.exp < 0 && table(e.id)) e.exp = table(e.id)->exp;
        if (e.gil < 0 && table(e.id)) e.gil = table(e.id)->gil;
        if (e.drops.item[0] < 0 && e.drops.item[1] < 0 && table(e.id)) e.drops = table(e.id)->drops;
        if (const BestiaryEntry* t = table(e.id)) {
            if (e.max_hp <= 0) e.max_hp = t->max_hp;  // (the battle's first; the table's are exact on Normal only)
            if (e.max_mp < 0) e.max_mp = t->max_mp;
            if (e.max_bp < 0) e.max_bp = t->max_bp;
            e.base_hp = t->base_hp, e.base_mp = t->base_mp, e.base_bp = t->base_bp;
            e.steal = t->steal;
            e.description = t->description;
            e.description_ns = t->description_ns;
            e.description_src = t->description_src;
        }
    }

    // then the save's other monsters, by id (allies, the guest and visions are not monsters)
    for (const auto& [id, r] : s.records) {
        const bool monster = id > 0 && !(id >= 10000 && id < 14000) && id != s.guest &&
                             std::none_of(s.units.begin(), s.units.end(), [&](const UnitState& u) { return u.id == id; });
        const bool known = r.analyzed || r.defeats > 0;  // (the PC mods' rule: scanned, or won against)
        if (!monster || !known || !r.primary) continue;  // (one unit for a SaveId's record: EnemyRecord::primary)
        const bool met_it = std::any_of(met.begin(), met.end(), [&](const BestiaryEntry& e) {
            if (e.id == id) return true;
            const auto m = s.records.find(e.id);  // (a variant met in this launch stands for the record already)
            return r.save_id && m != s.records.end() && m->second.save_id == r.save_id;
        });
        if (met_it) continue;
        BestiaryEntry e = table(id) ? *table(id) : BestiaryEntry{};
        e.id = id, e.defeats = r.defeats;
        out.push_back(e);
    }

    return HideUnscanned(std::move(out), s);
}

void NoteEnemies(BestiaryLog& b, const std::vector<BattleUnit>& battle, bool in_battle, const MapState& map) {
    if (!in_battle) {
        b.in_battle = false;
        if (map.map_id > 0) {
            b.field_map = map.map_id;
            b.field_name = map.name;
        }
        return;
    }
    if (!b.in_battle) {
        b.in_battle = true;
        ++b.battles;
        b.battle_map = map.map_id > 0 ? map.map_id : b.field_map;
        b.battle_name = map.map_id > 0 ? map.name : b.field_name;
    }
    if (map.map_id == b.battle_map && !map.name.empty()) b.battle_name = map.name;
    for (const BattleUnit& u : battle) {
        const bool vision = u.id >= 10000 && u.id < 14000;  // (the summons' ids: an enemy's own vision is not a monster)
        if (!u.enemy || vision || u.id <= 0) continue;

        // the entry for this id
        auto it = std::find_if(b.entries.begin(), b.entries.end(), [&](const BestiaryEntry& e) { return e.id == u.id; });
        if (it == b.entries.end()) {
            BestiaryEntry fresh;
            fresh.id = u.id;
            it = b.entries.insert(b.entries.end(), fresh);
        }

        // what the battle shows of it now
        it->recent = b.battles;
        if (u.level > 0) it->level = u.level;
        if (u.max_hp > 0) it->max_hp = u.max_hp;
        if (u.max_mp > 0) it->max_mp = u.max_mp;
        if (u.max_bp > 0) it->max_bp = u.max_bp;
        if (u.face > 0) it->face = u.face;
        it->boss = it->boss || u.boss;
        if (u.aff.ok) it->aff = u.aff;
        if (u.race.value > 0) it->race = u.race;
        if (u.exp >= 0) it->exp = u.exp;
        if (u.gil >= 0) it->gil = u.gil;
        if (u.drops.item[0] >= 0 || u.drops.item[1] >= 0) it->drops = u.drops;

        // keep the place captured at battle start, including for units that join later
        if (b.battle_map > 0) {
            auto& label = it->locations[b.battle_map];
            if (label.empty()) label = b.battle_name;
        }
    }
}

namespace {
struct CondParser {
    const std::string& s;
    const std::function<int(int)>& progress;
    const std::function<bool(int)>& flag;
    size_t p = 0;
    bool ok = true;
    void Skip() { while (p < s.size() && s[p] == ' ') ++p; }
    bool Eat(const char* t) {
        Skip();
        const size_t n = std::strlen(t);
        if (s.compare(p, n, t) != 0) return false;
        p += n;
        return true;
    }
    long Number() {
        Skip();
        long v = 0;
        const bool neg = p < s.size() && s[p] == '-';
        if (neg) ++p;
        if (p >= s.size() || !std::isdigit(uint8_t(s[p]))) { ok = false; return 0; }
        while (p < s.size() && std::isdigit(uint8_t(s[p]))) v = v * 10 + (s[p++] - '0');
        return neg ? -v : v;
    }
    long Primary() {
        Skip();
        if (Eat("!")) return !Primary();
        if (Eat("(")) {
            const long v = Or();
            if (!Eat(")")) ok = false;
            return v;
        }
        if (Eat("{progress:")) { const long n = Number(); if (!Eat("}")) ok = false; return progress(int(n)); }
        if (Eat("{flag:")) { const long n = Number(); if (!Eat("}")) ok = false; return flag(int(n)) ? 1 : 0; }
        return Number();
    }
    long Compare() {
        const long a = Primary();
        if (Eat("==")) return a == Primary();
        if (Eat("!=")) return a != Primary();
        if (Eat(">=")) return a >= Primary();
        if (Eat("<=")) return a <= Primary();
        if (Eat(">")) return a > Primary();
        if (Eat("<")) return a < Primary();
        return a;
    }
    long And() {
        long v = Compare();
        while (ok && (Eat("&&") || Eat("&"))) { const long w = Compare(); v = v && w; }
        return v;
    }
    long Or() {
        long v = And();
        while (ok && (Eat("||") || Eat("|"))) { const long w = And(); v = v || w; }
        return v;
    }
};
} // namespace

bool EvalCondition(const std::string& expr, const std::function<int(int)>& progress, const std::function<bool(int)>& flag, bool& ok) {
    CondParser c{expr, progress, flag};
    c.Skip();
    if (c.p >= expr.size()) return ok = true;
    const long v = c.Or();
    c.Skip();
    ok = c.ok && c.p == expr.size();
    return ok && v != 0;
}

} // namespace ffr
