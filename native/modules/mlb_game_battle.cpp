// SPDX-FileCopyrightText: Copyright 2026 Fab
// SPDX-License-Identifier: GPL-3.0-or-later
// The battle as the battle page shows it: the brothers' battle characters (each battle actor's BattleCharaBase component,
// found among the levels' actors), their level, max HP and four stats without and with the battle's changes, and the
// ailment each carries (UCmpBattleCharaBase's m_AilmentInfos, EquipmentAvails, BattlePlugActiveAvails and AilmentAvails,
// read from the game's code and checked in battle on 2026-11-29). Research (dev builds): every battle character's HP,
// ailments and changes logged on every change, and an ailment attached through the character's own AttachAilment (as the
// game's debug menu does), called through the load plan's hook.
#include <algorithm>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

#include "mlb_battle_layout.h"
#include "mlb_game.h"

namespace MlbGame {
namespace {
using u8 = std::uint8_t;
using s32 = std::int32_t;
using u32 = std::uint32_t;
using u64 = std::uint64_t;
// TSparseArray (UE 4.27): allocation bits (inline words, secondary) and free count
constexpr u64 AllocInline = 0x10, AllocSecondary = 0x20, FreeCount = 0x34;
// m_AilmentInfos, a TMap<E_BATTLE_AILMENT_ID, FAilmentInfo> (the info at +8, not reflected, read from the game's code): the
// element's size, the turns left, the turns, the turn starts so far, the hits taken, the times attached
constexpr u64 InfoStride = 0xF8, InfoLeft = 0x10, InfoTurns = 0x14, InfoTicks = 0x18, InfoHits = 0x1C, InfoAttached = 0x98;
// the avails' maps, TMap<E_AVAIL_TYPE, int32>; the types: 2 max HP, 5 POW, 6 DEF, 7 SPEED, 8 STACHE
constexpr u64 AvailStride = 0x10;
constexpr int MaxHpType = 2, PowType = 5, Types = 9;
constexpr s32 MaxEntries = 64;
// ULevel::Actors (not reflected in 4.27)
constexpr u64 LevelActors = 0x98;
constexpr s32 MaxActors = 1 << 16;
// the brothers read every few samples; looked for again a while later when missing
constexpr u32 ReadTicks = 4, FindTicks = 60;
// a brother alone (Mario before Luigi joins, or with Luigi kidnapped) once the other has not come in that many searches; the
// other then looked for only now and then
constexpr u32 AloneSearches = 3, AloneFindTicks = 300;
// CharaParam's members by their names' start (a Blueprint struct: <name>_<n>_<guid>)
constexpr const char* ParamNames[7]{"Level_", "LifeMax_", "Life_", "Attack_", "Defense_", "Speed_", "Hige_"};
enum Param { PLevel, PLifeMax, PLife, PAttack, PDefense, PSpeed, PHige };
// the hook's calls (native/mlb_hook.s), as in mlb_game_items.cpp
constexpr u32 CallRequest = 0x100, CallDone = 0x104, CallCount = 0x108, CallRecords = 0x110, CallParams = 0x800, CallEnd = 0x2000;
constexpr int AilmentCall = 11, PlugCall = 12;
// UFunction::ParmsSize (u16)
constexpr u64 FunctionParmsSize = 0xB6;
// E_BATTLE_PHASE: a brother (or an enemy) picks his command, or the target
constexpr u8 PhaseCommandWait = 3, PhaseCommandTarget = 4;
// E_BATTLE_COMMAND_TYPE: the Battle Plugs block; a ring's blocks at most
constexpr u8 CommandPlug = 9;
constexpr s32 MaxCommands = 16;
// E_PlugMenu_PlugChange_Sequence (read in battle): 0 the plugs' list, 1 an outlet to fill, 7 / 8 a plug's / an outlet's
// explanation
constexpr u8 SequencePlugDetail = 7, SequenceSlotDetail = 8;
namespace B = MlbBattle;
// the calls that open the Battle Plugs menu as the plug block does once the brother's jump has hit it
constexpr const char* PlugBlockCalls[]{"CloseUICommandSelect", "StartUIPlugList", "CloseBossStateUI"};
constexpr const char* AilmentNames[]{"None",     "Tumble",  "HammerTumble", "Vertigo",   "Burn",      "PlayerBurn",     "Freeze",
                                     "Ghost",    "Paralyze", "ElectricShock", "Isolated", "Puppeting", "ParalyzeHammer", "BodySlamDamage",
                                     "CureFire", "CureIce",  "Wingless",     "Anger",     "Exit",      "ForceDown",      "RegenerateHP",
                                     "RegenerateBP"};
constexpr const char* AvailNames[]{"?", "HP", "MaxHP", "BP", "MaxBP", "POW", "DEF", "SPEED", "STACHE"};

std::string Hex(u64 v) {
    char s[24];
    std::snprintf(s, sizeof s, "%llX", static_cast<unsigned long long>(v));
    return s;
}

std::string AilmentName(int id) {
    return id >= 0 && id < static_cast<int>(std::size(AilmentNames)) ? AilmentNames[id] : "#" + std::to_string(id);
}

template <class T>
void Put(std::vector<u8>& params, u32 at, T v) {
    if (at + sizeof v <= params.size())
        std::memcpy(params.data() + at, &v, sizeof v);
}
} // namespace

std::vector<std::uint64_t> Game::SetElements(std::uint64_t set, std::uint64_t stride) {
    std::vector<u64> out;
    const u64 data = Ptr(set);
    s32 n{}, free{};
    if (!set || !data || !ue.Get(set + 8, n) || n <= 0 || n > MaxEntries || !ue.Get(set + FreeCount, free))
        return out;
    std::vector<u32> alloc;
    if (free > 0) {
        u64 secondary{};
        alloc.resize(static_cast<std::size_t>((n + 31) / 32));
        if (!ue.Get(set + AllocSecondary, secondary) || !ue.Read(secondary ? secondary : set + AllocInline, alloc.data(), alloc.size() * 4))
            return out;
    }
    for (s32 i = 0; i < n; ++i)
        if (alloc.empty() || alloc[static_cast<std::size_t>(i >> 5)] >> (i & 31) & 1)
            out.push_back(data + stride * static_cast<u64>(i));
    return out;
}

bool Game::ReadBrother(std::uint64_t chara, BattleBrother& out) {
    const u64 cls = ue.Class(chara);
    if (cls != chara_param_class) {
        chara_param_class = cls, chara_param = {};
        const auto param = ue.PropertyOffset(cls, "CharaParam");
        if (const u64 strct = param ? ue.PropertyStruct(cls, "CharaParam") : 0)
            ue.Properties(strct, [&](const std::string& n, const std::string&, u32 offset) {
                for (std::size_t k = 0; k < std::size(ParamNames); ++k)
                    if (!chara_param[k] && n.starts_with(ParamNames[k]))
                        chara_param[k] = *param + offset;
            });
    }
    if (std::find(chara_param.begin(), chara_param.end(), 0u) != chara_param.end())
        return false;
    s32 param[7]{};
    for (std::size_t k = 0; k < 7; ++k)
        if (!ue.Get(chara + chara_param[k], param[k]))
            return false;
    const auto avails = [&](std::string_view name) {
        std::array<int, Types> v{};
        for (const u64 e : SetElements(Field(chara, name), AvailStride)) {
            u8 type{};
            s32 value{};
            if (ue.Get(e, type) && ue.Get(e + 4, value) && type < Types)
                v[type] += value;
        }
        return v;
    };
    const auto gear = avails("EquipmentAvails"), plugs = avails("BattlePlugActiveAvails"), changes = avails("AilmentAvails");
    BattleBrother b;
    b.level = param[PLevel];
    b.max_hp = param[PLifeMax] + gear[MaxHpType] + plugs[MaxHpType];
    for (int k = 0; k < 4; ++k) {
        b.shown[static_cast<std::size_t>(k)] = param[PAttack + k] + gear[PowType + k] + plugs[PowType + k];
        b.changed[static_cast<std::size_t>(k)] = b.shown[static_cast<std::size_t>(k)] + changes[PowType + k];
    }
    // the one ailment the page shows (a brother carries one at a time)
    for (const u64 e : SetElements(Field(chara, "m_AilmentInfos"), InfoStride)) {
        u8 id{};
        s32 ticks{}, hits{};
        if (ue.Get(e, id) && MlbBattle::Shown(id) && ue.Get(e + InfoTicks, ticks) && ue.Get(e + InfoHits, hits)) {
            b.ailment = id, b.ticks = ticks, b.hits = hits;
            break;
        }
    }
    out = b;
    return true;
}

std::uint64_t Game::CharaUi(int b) {
    if (battle_ui[b] && ue.Class(battle_ui[b]) != battle_ui_class[b])
        battle_ui[b] = 0;
    if (!battle_ui[b] && battle_chara[b] && (battle_ui[b] = FindCharaUi(battle_chara[b])))
        battle_ui_class[b] = ue.Class(battle_ui[b]);
    return battle_ui[b];
}

bool Game::PlugBlockOpen() {
    // a brother's ring as BattleCharaUI's ResetCommands built it: the blocks the story has opened, less this battle's hidden ones
    for (int b = 0; b < 2; ++b) {
        const u64 at = CharaUi(b) ? Field(battle_ui[b], "CurrentCommands") : 0;
        u64 data{};
        s32 n{};
        u8 commands[MaxCommands]{};
        if (at && ue.Get(at, data) && ue.Get(at + 8, n) && n > 0 && n <= MaxCommands && ue.Read(data, commands, static_cast<std::size_t>(n)) &&
            std::find(commands, commands + n, CommandPlug) != commands + n)
            return true;
    }
    return false;
}

std::uint64_t Game::FindCharaUi(std::uint64_t chara) {
    // UCmpBattleCharaBase::m_UI: the brother's BattleCharaUI_C (created under his actor's capsule, not one of its components)
    const u64 ui = Ptr(Field(chara, "m_UI"));
    return ui && ClassName(ui) == "BattleCharaUI_C" ? ui : 0;
}

void Game::SampleBattleStep(const EdenDsmodHostApi& host, Battle& out, bool trace) {
    // the process, from the battle's main actor
    if (battle_process && ue.Class(battle_process) != battle_process_class)
        battle_process = 0;
    if (!battle_process && battle_main)
        if ((battle_process = Ptr(Field(battle_main, "BattleProcess"))))
            battle_process_class = ue.Class(battle_process);
    u8 phase{};
    u64 teban{}, data{};
    s32 n{};
    if (const u64 waiting = battle_process ? Field(battle_process, "WaitingTeban") : 0; waiting && ue.Get(waiting, data) && ue.Get(waiting + 8, n) && n > 0)
        ue.Get(data, teban);
    const bool read = battle_process && ue.Get(Field(battle_process, "Phase"), phase);
    // whose choice: the first character waiting for his turn, a brother's character or his actor
    int turn = -1;
    for (int b = 0; b < 2; ++b)
        if (teban && battle_chara[b] && (teban == battle_chara[b] || teban == ue.Outer(battle_chara[b])))
            turn = b;
    int step = 0;
    bool plugs = false;
    std::string guide;
    const bool choosing = read && turn >= 0 && phase == PhaseCommandWait;
    if (!choosing || turn != out.turn)
        ring_seen = false;
    if (read && turn >= 0 && phase == PhaseCommandTarget) {
        step = 2;
    } else if (choosing) {
        // a block's list or the plugs' menu up, else the block ring (or the idle camera after it, a turn lost to an ailment never shows it)
        const u64 layout = Ptr(Field(ui_manager, "BattleLayoutWidget")), menu = layout ? Ptr(Field(layout, "MiraclePlug_PlugChange")) : 0;
        plugs = OnScreen(menu);
        guide = plugs ? PlugGuide(menu) : std::string{};
        const bool list = plugs || (layout && (OnScreen(Ptr(Field(layout, "UiWD_BattleBrotherAtackList"))) || OnScreen(Ptr(Field(layout, "UiWD_BattleItemList")))));
        ring_seen = ring_seen || OnScreen(Ptr(Field(ui_manager, "BattleCommandSelect")));
        step = list ? 2 : ring_seen ? 1 : 0;
    }
    if (trace && (step != out.step || turn != out.turn || plugs != out.plug_menu || guide != out.plug_guide) && host.log)
        host.log(host.userdata, EDEN_DSMOD_LOG_INFO,
                 ("MLB DSMod battle: phase " + std::to_string(phase) + ", turn " + std::to_string(turn) + ", step " + std::to_string(step) +
                  (plugs ? ", plugs menu " + guide : ""))
                     .c_str());
    out.step = step, out.turn = turn, out.plug_menu = plugs, out.plug_guide = std::move(guide);
}

std::string Game::PlugGuide(std::uint64_t menu) {
    u8 sequence{};
    if (!ue.Get(Field(menu, "Sequence"), sequence))
        return {};
    // E_PlugMenu_PlugChange_Sequence: a plug's or an outlet's explanation, its own guide only Close
    if (sequence == SequencePlugDetail || sequence == SequenceSlotDetail)
        return std::to_string(B::RowB) + "c";
    const u64 layout = Ptr(Field(menu, "PlugChangeLayoutWidget"));
    if (!layout)
        return {};
    // the guide the layout was handed (ChangePlugSetInputGuide's GuideInfo) stays in its event graph's frame
    if (const u64 cls = ue.Class(layout); cls != guide_class) {
        guide_class = cls, guide_list = 0, guide_stride = 0, guide_text = 0;
        std::string name = ue.ObjectName(cls);
        if (name.ends_with("_C"))
            name.resize(name.size() - 2);
        if (const u64 graph = Function(cls, "ExecuteUbergraph_" + name)) {
            const auto at = ue.PropertyOffset(graph, "K2Node_Event_GuideInfo");
            const auto [strct, size] = ue.ArrayStruct(graph, "K2Node_Event_GuideInfo");
            if (at && strct)
                ue.Properties(strct, [&](const std::string& n, const std::string&, u32 offset) {
                    if (n.starts_with("GuideText_"))
                        guide_list = *at, guide_stride = size, guide_text = offset;
                });
        }
    }
    const u64 frame = Ptr(Field(layout, "UberGraphFrame"));
    u64 data{};
    s32 n{};
    if (!guide_stride || !frame || !ue.Get(frame + guide_list, data) || !ue.Get(frame + guide_list + 8, n) || n <= 0 || n > 8)
        return {};
    // each entry a copy of one of the menu's InputGuideInfo fields: its FText shares their text data
    struct Entry {
        const char* field;
        int row;
        char word;
    };
    constexpr Entry Entries[]{{"InputGuideInfo_PlugSelect_A", B::RowA, 'u'}, {"InputGuideInfo_EmptySlotSelect_A", B::RowA, 's'},
                              {"InputGuideInfo_EquippedSlotSelect_A", B::RowA, 'e'}, {"InputGuideInfo_X", B::RowX, 'i'},
                              {"InputGuideInfo_Y", B::RowY, 'r'}, {"InputGuideInfo_B", B::RowB, 'b'}};
    u64 texts[std::size(Entries)]{};
    for (std::size_t k = 0; k < std::size(Entries); ++k)
        if (const u64 f = Field(menu, Entries[k].field))
            ue.Get(f + guide_text, texts[k]);
    std::string out;
    for (s32 i = 0; i < n; ++i) {
        u64 text{};
        if (!ue.Get(data + guide_stride * static_cast<u64>(i) + guide_text, text) || !text)
            continue;
        for (std::size_t k = 0; k < std::size(Entries); ++k)
            if (texts[k] == text) {
                out += (out.empty() ? "" : ".") + std::to_string(Entries[k].row) + Entries[k].word;
                break;
            }
    }
    return out;
}

void Game::SendPlugBlock(const EdenDsmodHostApi& host, const Battle& battle, bool trace) {
    const auto log = [&](const std::string& line) {
        if (host.log)
            host.log(host.userdata, EDEN_DSMOD_LOG_INFO, ("MLB DSMod battle: " + line).c_str());
    };
    if (battle.step != 1 || battle.turn < 0 || call_pending || !Hooked() || hook->mailbox_size < CallEnd)
        return log("plugs block not picked: no block to pick now");
    const int b = battle.turn;
    CharaUi(b);
    // first the idle camera's end, as any button does while it plays (it hides the whole UI, the menu with it); harmless when
    // it does not play. Its one parameter, the caller's name (an FName, only logged), stays None
    const auto find = [&](u64 object, const char* name) {
        u64 fn{};
        for (u64 cls = object ? ue.Class(object) : 0; cls && !fn; cls = ue.Super(cls))
            fn = Function(cls, name);
        return fn;
    };
    std::pair<u64, u64> batch[1 + std::size(PlugBlockCalls)]{{battle_process, find(battle_process, "ReturnCommandCamera")}};
    for (std::size_t k = 0; k < std::size(PlugBlockCalls); ++k)
        batch[k + 1] = {battle_ui[b], find(battle_ui[b], PlugBlockCalls[k])};
    std::uint16_t camera_parms{};
    if (batch[0].second && (!ue.Get(batch[0].second + FunctionParmsSize, camera_parms) || camera_parms > 16))
        batch[0].second = 0;
    // not while he jumps at a block or has just hit one: that block's own command is on its way
    u8 jumping{}, hit{};
    if (battle_ui[b] && ((ue.Get(Field(battle_chara[b], "IsCommandSelectJump"), jumping) && jumping) || (ue.Get(Field(battle_ui[b], "IsBlockHit"), hit) && hit)))
        return log("plugs block not picked: a block is being hit");
    u32 request{}, done{};
    if (!battle_ui[b] || std::any_of(std::begin(batch), std::end(batch), [](const auto& c) { return !c.first || !c.second; }) ||
        !hook->load_u32(hook->userdata, CallRequest, &request) || !hook->load_u32(hook->userdata, CallDone, &done) || request != done)
        return log("plugs block not picked: " + std::string{battle_ui[b] ? "the game's functions are missing" : "no battle UI found"});
    // each call alone in an empty room
    bool ok = true;
    for (u32 k = 0; ok && k < std::size(batch); ++k) {
        const u32 record = CallRecords + 24 * k, room = CallParams + 16 * k;
        ok = hook->store_u64(hook->userdata, room, 0) && hook->store_u64(hook->userdata, room + 8, 0) && hook->store_u64(hook->userdata, record, batch[k].first) &&
             hook->store_u64(hook->userdata, record + 8, batch[k].second) && hook->store_u64(hook->userdata, record + 16, hook->mailbox_address + room);
    }
    ok = ok && hook->store_u32(hook->userdata, CallCount, static_cast<u32>(std::size(batch))) && hook->store_u32(hook->userdata, CallRequest, request + 1);
    if (!ok)
        return log("plugs block not picked: the mailbox refused the calls");
    calls = {Sent{CallParams, 16, PlugCall, b, battle_ui[b], batch[2].second}};
    call_pending = request + 1, call_waited = 0;
    if (trace)
        log(std::string{"Battle Plugs block picked for "} + (b ? "Luigi" : "Mario"));
}

std::string Game::BattleState(std::uint64_t chara) {
    s32 life{}, life_max{};
    std::string out = chara_param[PLife] && ue.Get(chara + chara_param[PLife], life) && ue.Get(chara + chara_param[PLifeMax], life_max)
                          ? "HP " + std::to_string(life) + "/" + std::to_string(life_max)
                          : "HP ?";
    out += " |";
    for (const u64 e : SetElements(Field(chara, "m_AilmentInfos"), InfoStride)) {
        u8 id{};
        s32 left{}, turns{}, ticks{}, hits{}, attached{};
        ue.Get(e, id), ue.Get(e + InfoLeft, left), ue.Get(e + InfoTurns, turns), ue.Get(e + InfoTicks, ticks), ue.Get(e + InfoHits, hits),
            ue.Get(e + InfoAttached, attached);
        out += " " + AilmentName(id) + " " + std::to_string(left) + "/" + std::to_string(turns) + " tick " + std::to_string(ticks) + " hit " +
               std::to_string(hits) + " x" + std::to_string(attached);
    }
    out += " | avails";
    for (const u64 e : SetElements(Field(chara, "AilmentAvails"), AvailStride)) {
        u8 type{};
        s32 value{};
        ue.Get(e, type), ue.Get(e + 4, value);
        out += std::string{" "} + (type < std::size(AvailNames) ? AvailNames[type] : "?") + (value >= 0 ? "+" : "") + std::to_string(value);
    }
    return out;
}

void Game::SampleBattle(const EdenDsmodHostApi& host, bool battle, Battle& out, bool trace) {
    const auto log = [&](const std::string& line) {
        if (trace && host.log)
            host.log(host.userdata, EDEN_DSMOD_LOG_INFO, ("MLB DSMod battle: " + line).c_str());
    };
    // research: the attach asked for, the game's answer
    if (trace && call_pending && Hooked() && !calls.empty() && calls.front().kind == AilmentCall) {
        u32 done{};
        u8 taken{};
        if (hook->load_u32(hook->userdata, CallDone, &done) && done == call_pending &&
            ue.Get(hook->mailbox_address + calls.front().at + ailment_call.offsets[3], taken))
            log(std::string{taken ? "attached " : "refused "} + AilmentName(calls.front().stat & 0xFF) + " to " + (calls.front().stat >> 8 ? "Luigi" : "Mario"));
    }
    if (!battle) {
        battle_chara[0] = battle_chara[1] = 0, battle_wait = 0, battle_searches = 0, battle_logged.clear(), battle_others.clear();
        battle_last = {}, out = {};
        SampleDamageTint(host, false, trace);
        return;
    }
    // the characters: kept while their classes hold, looked for among the levels' actors while a brother is missing
    for (int b = 0; b < 2; ++b)
        if (battle_chara[b] && ue.Class(battle_chara[b]) != battle_chara_class[b])
            battle_chara[b] = 0;
    if ((!battle_chara[0] || !battle_chara[1]) && (!battle_wait || !--battle_wait)) {
        ++battle_searches;
        battle_wait = (battle_chara[0] || battle_chara[1]) && battle_searches > AloneSearches ? AloneFindTicks : FindTicks;
        battle_others.clear();
        for (const u64 lvl : levels) {
            u64 data{};
            s32 num{};
            if (!lvl || !ue.Get(lvl + LevelActors, data) || !ue.Get(lvl + LevelActors + 8, num) || num < 0 || num > MaxActors)
                continue;
            std::vector<u64> actors(static_cast<std::size_t>(num));
            if (num && !ue.Read(data, actors.data(), actors.size() * 8))
                continue;
            for (const u64 actor : actors) {
                const std::string cls = actor ? ClassName(actor) : "";
                if (!cls.starts_with("Act_BtlChr_"))
                    continue;
                const u64 chara = Ptr(Field(actor, "BattleCharaBase"));
                if (!chara)
                    continue;
                const int b = cls == "Act_BtlChr_Mario_C" ? 0 : cls == "Act_BtlChr_Luigi_C" ? 1 : -1;
                if (b >= 0)
                    battle_chara[b] = chara, battle_chara_class[b] = ue.Class(chara);
                else if (trace && battle_others.size() < 8)
                    battle_others.emplace_back(cls.substr(11), chara);
            }
        }
        if (battle_chara[0] || battle_chara[1]) {
            std::string found = "Mario " + Hex(battle_chara[0]) + ", Luigi " + Hex(battle_chara[1]);
            for (const auto& [name, object] : battle_others)
                found += ", " + name + " " + Hex(object);
            log(found);
        }
    }
    // the state is made anew every sample: the battle's is kept here between its reads, and stays known until the battle
    // ends (a read that fails keeps the last one, so the page never flips back and forth)
    if (battle_ticks++ % ReadTicks == 0) {
        std::array<BattleBrother, 2> read{};
        bool ok = battle_chara[0] || battle_chara[1];
        for (int b = 0; b < 2; ++b)
            if (battle_chara[b])
                ok = ok && ReadBrother(battle_chara[b], read[static_cast<std::size_t>(b)]), read[static_cast<std::size_t>(b)].present = true;
        if (ok && ((battle_chara[0] && battle_chara[1]) || battle_searches >= AloneSearches))
            battle_last.brothers = read, battle_last.known = true;
        // the Battle Plugs block, once a brother's ring has it, stays for the rest of the battle
        if (!battle_last.plugs_open && (battle_last.plugs_open = PlugBlockOpen()) && trace)
            log("the Battle Plugs block is in the ring");
    }
    SampleBattleStep(host, battle_last, trace);
    if (plug_block_asked.exchange(false))
        SendPlugBlock(host, battle_last, trace);
    SampleDamageTint(host, true, trace);
    out = battle_last;
    if (!trace)
        return;
    std::string line;
    for (int b = 0; b < 2; ++b)
        if (battle_chara[b])
            line += std::string{b ? "; Luigi " : "Mario "} + BattleState(battle_chara[b]);
    for (const auto& [name, object] : battle_others)
        line += "; " + name + " " + BattleState(object);
    if (!line.empty() && line != battle_logged)
        log(line), battle_logged = line;
#if MLB_DEV
    // research: an ailment to attach, AttachAilment(id, no attacker, the table's turns), alone in its batch of calls
    const int order = ailment_order.load();
    if (order < 0 || call_pending || !Hooked() || hook->mailbox_size < CallEnd)
        return;
    ailment_order = -1;
    const int b = order >> 8 & 1, id = order & 0xFF;
    const u64 chara = battle_chara[b];
    u32 request{}, done{};
    if (!chara || !Bind(ailment_call, chara, "AttachAilment", {"Byte", "Object", "Int", "Bool"}) ||
        !hook->load_u32(hook->userdata, CallRequest, &request) || !hook->load_u32(hook->userdata, CallDone, &done) || request != done) {
        log("cannot attach " + AilmentName(id) + " to " + (b ? "Luigi" : "Mario"));
        return;
    }
    std::vector<u8> p((ailment_call.size + 7) & ~7u);
    const auto& o = ailment_call.offsets;
    Put(p, o[0], static_cast<u8>(id)), Put(p, o[1], u64{0}), Put(p, o[2], s32{0});
    bool ok = true;
    for (u32 w = 0; ok && w < p.size(); w += 4) {
        u32 word{};
        std::memcpy(&word, p.data() + w, 4);
        ok = hook->store_u32(hook->userdata, CallParams + w, word);
    }
    ok = ok && hook->store_u64(hook->userdata, CallRecords, chara) && hook->store_u64(hook->userdata, CallRecords + 8, ailment_call.function) &&
         hook->store_u64(hook->userdata, CallRecords + 16, hook->mailbox_address + CallParams) && hook->store_u32(hook->userdata, CallCount, 1) &&
         hook->store_u32(hook->userdata, CallRequest, request + 1);
    if (!ok) {
        log("cannot attach " + AilmentName(id) + ": the mailbox refused the call");
        return;
    }
    calls = {Sent{CallParams, ailment_call.size, AilmentCall, order, chara, ailment_call.function}};
    call_pending = request + 1, call_waited = 0;
    log("attaching " + AilmentName(id) + " to " + (b ? "Luigi" : "Mario"));
#endif
}

} // namespace MlbGame
