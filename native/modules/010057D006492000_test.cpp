// SPDX-License-Identifier: GPL-3.0-or-later
// OCTOPATH TRAVELER companion: tests on a made up game. The second half of main draws pages from a real game's files when
// OT1_ROMFS names a folder with the dumped romfs (OT1_OUT: where the pictures go, as PAM files).
#include <algorithm>
#include <cassert>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <functional>
#include <map>
#include <set>
#include <string>
#include <thread>
#include <vector>

#include "core/mods/modules/dsmod_module_sdk.h"
#include "ot1_data.h"
#include "ot1_files.h"
#include "ot1_map.h"
#include "ot1_pages.h"
#include "ot1_reader.h"
#include "ot1_tales.h"
#include "ot1_touch.h"

extern "C" const EdenDsmodModuleApi* eden_dsmod_get_module(uint32_t, uint64_t);
extern "C" const EdenDsmodModuleExtensions* eden_dsmod_get_extensions(uint32_t, uint64_t);

namespace {
int checks = 0;
#define CHECK(x) (++checks, (x) ? void() : (std::printf("%s:%d: %s\n", __FILE__, __LINE__, #x), std::abort()))

// A guest with an Unreal 4.18 name table, object array and reflected classes, at made up addresses.
struct FakeGame {
    static constexpr uint64_t kMain = 0x8000000, kHeap = 0x20000000;
    static constexpr uint64_t kNames = kMain + 0x499eb60, kObjects = kMain + 0x49a5880;
    std::vector<uint8_t> heap = std::vector<uint8_t>(4 << 20);
    std::map<uint64_t, uint64_t> main;  // the few words of .bss in use
    uint64_t top = 64;
    std::map<std::string, uint32_t> ids;
    uint64_t table, chunk, items;
    int32_t objects = 0;
    uint64_t cls_class = 0;

    template <class T> void Put(uint64_t a, T v) {
        assert(a >= kHeap && a + sizeof v <= kHeap + heap.size());
        std::memcpy(&heap[a - kHeap], &v, sizeof v);
    }
    uint64_t New(size_t n) { const uint64_t a = kHeap + top; top += (n + 15) & ~size_t(15); assert(top < heap.size()); return a; }
    FakeGame() {
        table = New(0x1008), chunk = New(8 * 0x4000), items = New(0x18 * 4096);
        Put(table, chunk);
        main[kNames] = table, main[kObjects + 0x10] = items;
        Id("None");
        cls_class = Make(0, "Class", 0x100);
        Put(cls_class + 0x10, cls_class);
    }
    uint32_t Id(const std::string& s, bool wide = false) {
        auto it = ids.find(s);
        if (it != ids.end()) return it->second;
        const uint32_t id = uint32_t(ids.size());
        const uint64_t e = New(0x10 + (s.size() + 1) * 4);
        Put(e, uint32_t(id << 1 | (wide ? 1 : 0)));
        for (size_t i = 0; i < s.size(); ++i) wide ? Put(e + 0x10 + 4 * i, uint32_t(uint8_t(s[i]))) : Put(e + 0x10 + i, s[i]);
        Put(chunk + 8 * id, e);
        ids[s] = id;
        Put(table + 0x1000, int32_t(ids.size()));
        return id;
    }
    uint64_t Make(uint64_t cls, const std::string& name, size_t size, uint32_t number = 0) {
        const uint64_t o = New(size);
        Put(o + 0xc, objects), Put(o + 0x10, cls), Put(o + 0x18, Id(name)), Put(o + 0x1c, number);
        Put(items + 0x18 * uint32_t(objects), o);
        ++objects;
        main[kObjects + 0x18] = uint64_t(uint32_t(objects)) << 32 | 4096;  // max, count
        return o;
    }
    uint64_t Class(const std::string& name) { return Make(cls_class, name, 0x100); }
    uint64_t Meta(const std::string& type) {  // the class of a property
        static std::map<std::pair<FakeGame*, std::string>, uint64_t> known;
        uint64_t& c = known[{this, type}];
        return c ? c : c = Class(type);
    }
    std::map<uint64_t, uint64_t> last;
    uint64_t Prop(uint64_t owner, const std::string& type, const std::string& name, uint32_t offset, uint32_t size, uint64_t tail = 0) {
        const uint64_t p = Make(Meta(type), name, 0x80);
        Put(p + 0x34, size), Put(p + 0x44, offset), Put(p + 0x70, tail);
        if (owner) {
            if (last[owner]) Put(last[owner] + 0x28, p);
            else Put(owner + 0x38, p);
            last[owner] = p;
        }
        return p;
    }
    // A function of a class: its parameters are its first properties.
    struct Param { const char *type, *name; uint32_t offset, size; };
    uint64_t Func(uint64_t owner, const std::string& name, const std::vector<Param>& params) {
        const uint64_t f = Make(Meta("Function"), name, 0x100);
        uint32_t size = 0;
        for (const Param& p : params) Prop(f, p.type, p.name, p.offset, p.size, std::strcmp(p.type, "BoolProperty") ? 0 : 0x10001), size = std::max(size, p.offset + p.size);
        Put(f + 0x8e, uint16_t(size));
        if (last[owner]) Put(last[owner] + 0x28, f);
        else Put(owner + 0x38, f);
        return last[owner] = f;
    }
    // A map as the engine keeps it: slots of `stride` bytes and a bit for each that is used, on the heap past 128.
    uint64_t Map(uint64_t at, int32_t count, size_t stride) {
        const uint64_t d = New(size_t(count) * stride);
        Put(at, d), Put(at + 8, count), Put(at + 12, count), Put(at + 0x28, count), Put(at + 0x2c, std::max(count, 128));
        uint64_t bits = at + 0x10;
        if (count > 128) Put(at + 0x20, bits = New(size_t(count + 31) / 32 * 4));
        for (int32_t i = 0; i < count; i += 32) Put(bits + uint64_t(i / 8), count - i >= 32 ? ~0u : (1u << (count - i)) - 1);
        return d;
    }
    uint64_t Array(uint64_t at, int32_t count, size_t item) {
        const uint64_t d = New(size_t(count) * item + 16);
        Put(at, d), Put(at + 8, count), Put(at + 12, count);
        return d;
    }
};

FakeGame* game;
std::vector<uint32_t>* mailbox;  // of the helper in main, when it is there
uint32_t hook_word = 0xD102C3FF;
EdenDsmodBool ReadMemory(void*, uint64_t a, void* out, size_t n) {
    if (a == FakeGame::kMain + ot1::kHookAt && n == 4) { std::memcpy(out, &hook_word, 4); return 1; }
    if (const uint64_t at = a - FakeGame::kMain - ot1::kMailboxAt; mailbox && at + n <= ot1::kMailboxSize) { std::memcpy(out, reinterpret_cast<uint8_t*>(mailbox->data()) + at, n); return 1; }
    if (a >= FakeGame::kHeap && a + n <= FakeGame::kHeap + game->heap.size()) { std::memcpy(out, &game->heap[a - FakeGame::kHeap], n); return 1; }
    for (const auto& [at, v] : game->main)
        if (a >= at && a + n <= at + 8) { std::memcpy(out, reinterpret_cast<const uint8_t*>(&v) + (a - at), n); return 1; }
    return 0;
}
EdenDsmodBool WriteMemory(void*, uint64_t a, const void* in, size_t n) {  // the module writes to its mailbox and nowhere else
    const uint64_t at = a - FakeGame::kMain - ot1::kMailboxAt;
    CHECK(mailbox && hook_word == ot1::kHookWord && n == 4 && at % 4 == 0 && at + n <= ot1::kMailboxSize);
    std::memcpy(reinterpret_cast<uint8_t*>(mailbox->data()) + at, in, n);
    return 1;
}
std::string romfs;
size_t ReadRomfs(void*, const char* path, uint64_t off, void* out, size_t n) {
    if (romfs.empty()) return 0;
    std::FILE* f = std::fopen((romfs + "/" + path).c_str(), "rb");
    if (!f) return 0;
    size_t got = 0;
#ifdef _WIN32
    _fseeki64(f, out ? int64_t(off) : 0, out ? SEEK_SET : SEEK_END);
    got = out ? std::fread(out, 1, n, f) : size_t(_ftelli64(f));
#else
    fseeko(f, out ? off_t(off) : 0, out ? SEEK_SET : SEEK_END);
    got = out ? std::fread(out, 1, n, f) : size_t(ftello(f));
#endif
    std::fclose(f);
    return got;
}
std::map<std::string, std::string> texts;
std::map<std::string, int64_t> ints;
int64_t textured = 0, contents = 0, touch = 0, gear_touch = 0, reveal = 0, meet = 0;

// The game's managers and save with one to eight characters.
struct Scene {
    uint64_t save, manager, level_manager, member_data, main_ids, sub_ids, bag, supports[8], learned[8][12];
    uint64_t flags, boxes, people, towns;  // the story flags, one map's chests, the townsfolk, the reputations
    uint64_t visited;
    uint64_t events, orders, sides[8];  // the stories
    uint64_t players, control, root;  // the way to where the player stands
    void Stand(FakeGame& g, float x, float y, float z) const { g.Put(root + 0x15c, x), g.Put(root + 0x160, y), g.Put(root + 0x164, z + 90); }
    static constexpr uint32_t kPerson = 24;
    void Event(FakeGame& g, int n) const {
        int32_t v = 0;
        CHECK(ReadMemory(nullptr, events + 4 * uint64_t(n / 32), &v, 4));
        g.Put(events + 4 * uint64_t(n / 32), v | int32_t(1u << (n % 32)));
    }
    // A side story by its region and place in the list: 1 under way, 2 done.
    void Side(FakeGame& g, int region, int place, int state, int ending) const {
        uint64_t at[2]{};
        CHECK(ReadMemory(nullptr, sides[region], &at[0], 8) && ReadMemory(nullptr, sides[region] + 16, &at[1], 8));
        g.Put(at[0] + 4 * uint64_t(place), int32_t(state)), g.Put(at[1] + 4 * uint64_t(place), int32_t(ending));
    }
    void Flag(FakeGame& g, int n, bool on = true) const {
        const uint64_t at = flags + 4 * uint64_t(n / 32);
        int32_t v = 0;
        CHECK(ReadMemory(nullptr, at, &v, 4));
        g.Put(at, on ? v | int32_t(1u << (n % 32)) : v & ~int32_t(1u << (n % 32)));
    }
    static constexpr uint32_t kMember = 0x200;
    void Hold(FakeGame& g, size_t slot, int id, int count) const { g.Put(bag + 16 * slot, int32_t(id)), g.Put(bag + 16 * slot + 4, int32_t(count)); }
    int Held(int id) const {
        for (uint64_t slot = 0; slot < 2000; ++slot) {
            int32_t v[2];
            CHECK(ReadMemory(nullptr, bag + 16 * slot, v, 8));
            if (v[0] == id) return v[1];
        }
        return 0;
    }
};
Scene Build(FakeGame& g) {
    Scene s{};
    const std::string guid = "_4F0A1B2C3D4E5F60718293A4B5C6D7E8";
    const uint64_t backpack = g.Class("PlayerBackpack"), party = g.Class("PlayerParty"), member = g.Class("SaveCharacterData"), gear = g.Class("SaveEquipmentDataID"), param = g.Class("CharacterParam");
    g.Prop(backpack, "IntProperty", "Money_2" + guid, 0, 4);
    const uint64_t held = g.Class("BackpackItem"), job = g.Class("SaveAcquisitionAbility");
    g.Prop(held, "IntProperty", "ItemID_1" + guid, 0, 4);
    g.Prop(held, "IntProperty", "Num_2" + guid, 4, 4);
    g.Prop(backpack, "ArrayProperty", "ItemList_4" + guid, 0x80, 16, g.Prop(0, "StructProperty", "held", 0, 8, held));
    g.Prop(job, "ArrayProperty", "AcquisitionFlag_1" + guid, 0, 16, g.Prop(0, "BoolProperty", "flag", 0, 1));
    g.Prop(member, "ArrayProperty", "AcquisitionAbilityList_3" + guid, 0xd0, 16, g.Prop(0, "StructProperty", "job", 0, 16, job));
    const uint64_t plain = g.Prop(0, "IntProperty", "inner", 0, 4);
    g.Prop(party, "ArrayProperty", "MainMemberID_3" + guid, 0, 16, plain);
    g.Prop(party, "ArrayProperty", "SubMemberID_5" + guid, 16, 16, plain);
    for (uint32_t i = 0; i < ot1::kSlots; ++i) g.Prop(gear, "IntProperty", std::string(ot1::kSlotNames[i]) + "_1" + guid, i * 4, 4);
    for (uint32_t i = 0; i < ot1::kStats; ++i) g.Prop(param, "IntProperty", std::string(ot1::kStatNames[i]) + "_1" + guid, i * 4, 4);
    uint32_t at = 0;
    for (const char* n : {"CharacterID", "Level", "Exp", "RawHP", "RawMP", "FirstJobID", "SecondJobID", "JobPoint"}) g.Prop(member, "IntProperty", std::string(n) + "_9" + guid, at, 4), at += 4;
    g.Prop(member, "StructProperty", "Equipment_7" + guid, 0x40, 44, gear);
    g.Prop(member, "StructProperty", "DopingParam_7" + guid, 0x80, 48, param);
    g.Prop(member, "ArrayProperty", "EquipSupportSkill_8" + guid, 0xc0, 16, plain);

    g.Prop(member, "IntProperty", "MainMissionProgressCnt_87" + guid, 0xe0, 4);

    const uint64_t native = g.Class("KSSaveGame"), save = g.Class("KSSaveGameBP_C");
    g.Put(save + 0x30, native);
    g.Prop(native, "BoolProperty", "Flag", 0x28, 1, uint64_t(1) | uint64_t(2) << 8 | uint64_t(4) << 16);
    g.Prop(save, "StructProperty", "PlayerBackpack", 0x90, 4, backpack);
    g.Prop(save, "StructProperty", "PlayerParty", 0xa0, 32, party);
    const uint64_t item = g.Prop(0, "StructProperty", "item", 0, Scene::kMember, member);
    g.Prop(save, "ArrayProperty", "PlayerMember", 0xd0, 16, item);
    const uint64_t byte = g.Prop(0, "ByteProperty", "byte", 0, 1), map = g.Class("SaveMapData"), person = g.Class("SaveNPCData"), town = g.Class("SaveTownData");
    g.Prop(map, "ArrayProperty", "TreasureStateArray_2" + guid, 0, 16, byte);
    g.Prop(person, "BoolProperty", "IsSwoon_1" + guid, 0, 1, 0x10001);
    g.Prop(person, "BoolProperty", "HearFlag_7" + guid, 1, 1, 0x10001);
    g.Prop(person, "ArrayProperty", "IsPurchasedItem_4" + guid, 8, 16, byte);
    g.Prop(town, "IntProperty", "ConnectionValue_2" + guid, 0, 4);
    g.Prop(save, "ArrayProperty", "BitFlag", 0x160, 16, plain);
    g.Prop(save, "ArrayProperty", "MapData", 0x170, 16, g.Prop(0, "StructProperty", "map", 0, 16, map));
    g.Prop(save, "ArrayProperty", "NPCEventList", 0x180, 16, g.Prop(0, "StructProperty", "person", 0, Scene::kPerson, person));
    g.Prop(save, "ArrayProperty", "TownData", 0x190, 16, g.Prop(0, "StructProperty", "town", 0, 4, town));
    const uint64_t region = g.Class("SaveMissionData");
    g.Prop(region, "ArrayProperty", "MissionState_3" + guid, 0, 16, plain);
    g.Prop(region, "ArrayProperty", "ClearIndex_5" + guid, 16, 16, plain);
    g.Prop(save, "ArrayProperty", "EventCheckFlag", 0x1b0, 16, plain);
    g.Prop(save, "ArrayProperty", "SubMissionOrder", 0x1c0, 16, plain);
    g.Prop(save, "ArrayProperty", "VisitedMap", 0x1e0, 16, plain);
    g.Prop(save, "ArrayProperty", "SubMissionData", 0x1d0, 16, g.Prop(0, "StructProperty", "region", 0, 32, region));
    uint32_t number = 0x1a0;
    for (const char* n : {"MainProgressPoint", "LureFollowNPCUniqueID", "LeadFollowNPCUniqueID"}) g.Prop(save, "IntProperty", n, number, 4), number += 4;
    const uint64_t manager = g.Class("KSSaveDataManagerBP_C"), level = g.Class("LevelManagerBP_C"), time = g.Class("TimeManagerBP_C");
    g.Prop(manager, "ObjectProperty", "SaveData", 0x400, 8, save);
    const uint64_t names = g.Prop(manager, "MapProperty", "SomethingElse", 0x480, 80, g.Prop(0, "NameProperty", "key", 0, 8));
    g.Put(names + 0x78, plain);
    g.Put(g.Prop(manager, "MapProperty", "AccessBackpackItem", 0x410, 80, plain) + 0x78, g.Prop(0, "IntProperty", "value", 0, 4));
    g.Prop(time, "IntProperty", "GamePlayTime", 0x380, 4);

    const uint64_t game = g.Class("KSGameInstanceBP_C"), local = g.Class("LocalPlayer"), control = g.Class("KSPlayerControllerBP_C"), walker = g.Class("KSPlayerCharacter_C"), capsule = g.Class("CapsuleComponent");
    g.Prop(game, "ArrayProperty", "LocalPlayers", 0x38, 16, g.Prop(0, "ObjectProperty", "player", 0, 8, local));
    g.Prop(local, "ObjectProperty", "PlayerController", 0x30, 8, control), g.Prop(control, "ObjectProperty", "Pawn", 0x370, 8, walker);
    g.Prop(walker, "ObjectProperty", "RootComponent", 0x160, 8, capsule), g.Prop(walker, "ObjectProperty", "refHouseEnterObject", 0x700, 8, capsule);
    g.Prop(capsule, "StructProperty", "RelativeLocation", 0x15c, 12, g.Class("Vector")), g.Prop(capsule, "FloatProperty", "CapsuleHalfHeight", 0x400, 4);
    g.Make(game, "Default__KSGameInstanceBP_C", 0x100);
    const uint64_t instance = g.Make(game, "KSGameInstanceBP_C_0", 0x100, 1), player = g.Make(local, "LocalPlayer", 0x100, 1), body = g.Make(walker, "KSPlayerCharacter", 0x800, 1);
    s.control = g.Make(control, "KSPlayerControllerBP_C", 0x400, 1), s.root = g.Make(capsule, "CollisionCylinder", 0x500, 1);
    s.players = g.Array(instance + 0x38, 1, 8);
    g.Put(s.players, player), g.Put(player + 0x30, s.control), g.Put(s.control + 0x370, body), g.Put(body + 0x160, s.root), g.Put(s.root + 0x400, 90.f);

    g.Make(manager, "Default__KSSaveDataManagerBP_C", 0x500);
    s.save = g.Make(save, "KSSaveGameBP_C", 0x200, 3);
    s.manager = g.Make(manager, "KSSaveDataManagerBP_C", 0x500, 1);
    g.Put(s.manager + 0x400, s.save);
    s.level_manager = g.Make(level, "LevelManagerBP_C", 0x500, 1);
    const uint64_t t = g.Make(time, "TimeManagerBP_C", 0x500, 1);
    g.Put(t + 0x380, int32_t(31 * 3600 + 7 * 60 + 12));
    g.Put(s.level_manager + 0x36c, int32_t(94)), g.Put(s.level_manager + 0x378, g.Id("T_Cliff_L_A", true));
    g.Put(s.save + 0x90, int32_t(12480)), g.Put(s.save + 0x28 + 2, uint8_t(4));
    s.main_ids = g.Array(s.save + 0xa0, 4, 4), s.sub_ids = g.Array(s.save + 0xb0, 8, 4);
    s.member_data = g.Array(s.save + 0xd0, 10, Scene::kMember);
    for (int i = 0; i < 4; ++i) g.Put(s.main_ids + 4 * uint64_t(i), int32_t(-1));
    for (int i = 0; i < 8; ++i) g.Put(s.sub_ids + 4 * uint64_t(i), int32_t(-1));
    for (int i = 0; i < 8; ++i) {
        const uint64_t m = s.member_data + Scene::kMember * uint64_t(i);
        const int32_t v[8] = {i + 1, 1, 0, 250, 40, 0, -1, 0};
        for (int k = 0; k < 8; ++k) g.Put(m + 4 * uint64_t(k), v[k]);
        for (int k = 0; k < ot1::kSlots; ++k) g.Put(m + 0x40 + 4 * uint64_t(k), int32_t(-1));
        s.supports[i] = g.Array(m + 0xc0, 4, 4);
        const uint64_t learned = g.Array(m + 0xd0, 12, 16);
        for (int k = 0; k < 12; ++k) s.learned[i][k] = g.Array(learned + 16 * uint64_t(k), 12, 1);
    }
    g.Array(s.save + 0x90 + 0x80, 2000, 8);  // (the save's own list: not the bag while playing)
    s.bag = g.Map(s.manager + 0x410, 2000, 16);
    s.flags = g.Array(s.save + 0x160, 2048, 4);
    s.boxes = g.Array(g.Array(s.save + 0x170, 200, 16) + 16 * 94, 32, 1);
    s.people = g.Array(s.save + 0x180, 1301, Scene::kPerson), s.towns = g.Array(s.save + 0x190, 30, 4);
    s.visited = g.Array(s.save + 0x1e0, 7, 4);
    s.events = g.Array(s.save + 0x1b0, 1024, 4), s.orders = g.Array(s.save + 0x1c0, 200, 4);
    const uint64_t regions = g.Array(s.save + 0x1d0, 8, 32);
    for (int i = 0; i < 8; ++i) s.sides[i] = regions + 32 * uint64_t(i), g.Array(s.sides[i], 100, 4), g.Array(s.sides[i] + 16, 100, 4);
    for (int i = 0; i < 30; ++i) g.Put(s.towns + 4 * uint64_t(i), int32_t(25));
    g.Put(s.main_ids, int32_t(5));
    return s;
}
// The libraries and tables an item is used with, and a stand-in for the helper: it runs a list the same way, with what `answers`
// and `does` say for the game's functions.
struct Kit {
    FakeGame& g;
    uint64_t items, effects, item_row, effect_row, handler;
    std::map<std::string, uint32_t> answers{{"GetMainMenuEnable", 1}, {"CanMainMenuOpen", 1}, {"GetBackpackItemNum", 3}, {"Menu_CheckUseAilmentType", 1}, {"CanCharacterEquipToPart", 1}};
    std::function<void(const std::string&, const std::vector<uint8_t>&)> does;
    std::vector<uint32_t> box = std::vector<uint32_t>(ot1::kMailboxSize / 4);
    std::vector<std::string> calls;
    uint64_t object = 0;  // whose function is called now
    std::map<std::string, std::vector<uint8_t>> with;  // the parameters of a function's last call
    bool there = true;
    explicit Kit(FakeGame& game_) : g(game_) {
        using P = FakeGame::Param;
        const P world{"ObjectProperty", "WorldContextObject", 0, 8}, yes{"BoolProperty", "ReturnValue", 8, 1};
        const auto library = [&](const char* name) { const uint64_t c = g.Class(name); g.Make(c, std::string("Default__") + name, 0x40); return c; };
        const uint64_t statics = library("KSGameStatics"), events = library("EventFunction"), people = library("KSCharacterFunction"), menu = library("LibMainMenu_C"),
                       healing = library("LibAilment_C"), bag = library("ItemFunction_C");
        for (const char* n : {"GetMainMenuEnable", "GetBattleMode", "IsMainMenuOpen"}) g.Func(statics, n, {world, yes});
        g.Func(events, "IsEventPlaying", {{"BoolProperty", "ReturnValue", 0, 1}});
        g.Func(people, "GetKSInputMode", {world, {"EnumProperty", "ReturnValue", 8, 1}});
        g.Func(menu, "CanMainMenuOpen", {{"ObjectProperty", "__WorldContext", 0, 8}, yes});
        g.Func(bag, "GetBackpackItemNum", {{"NameProperty", "ItemLabel", 0, 8}, {"ObjectProperty", "__WorldContext", 8, 8}, {"IntProperty", "ItemNum", 16, 4}});
        g.Func(bag, "SubBackpackItem", {{"NameProperty", "itemId", 0, 8}, {"IntProperty", "SubNum", 8, 4}, {"ObjectProperty", "__WorldContext", 16, 8}});
        g.Func(healing, "Menu_GetEffectiveAilmentList", {{"IntProperty", "CharacterID", 0, 4}, {"ObjectProperty", "__WorldContext", 8, 8}, {"StructProperty", "EffectiveAilment", 16, 32}});
        g.Func(healing, "Menu_CheckUseAilmentType", {{"ArrayProperty", "CheckAilmentList", 0, 16}, {"StructProperty", "TargetAilment", 16, 32}, {"ObjectProperty", "__WorldContext", 48, 8},
                                                     {"BoolProperty", "CanUse", 56, 1}});
        g.Func(healing, "Menu_ExecAilment", {{"StructProperty", "Ailment", 0, 64}, {"IntProperty", "EnforceerID", 64, 4}, {"IntProperty", "TargetID", 68, 4}, {"IntProperty", "AbilityRatio", 72, 4},
                                            {"ObjectProperty", "__WorldContext", 80, 8}});
        const uint64_t wearing = library("LibCharacter_C"), taking = library("LibCharaUtil_C");
        g.Func(wearing, "CanCharacterEquipToPart", {{"IntProperty", "CharacterID", 0, 4}, {"ByteProperty", "EquipmentPart", 4, 1}, {"ObjectProperty", "__WorldContext", 8, 8}, {"BoolProperty", "Result", 16, 1}});
        g.Func(wearing, "EquipItem", {{"IntProperty", "CharacterID", 0, 4}, {"ByteProperty", "EquipPart", 4, 1}, {"NameProperty", "ItemLabel", 8, 8}, {"ObjectProperty", "__WorldContext", 16, 8}});
        g.Func(wearing, "RefreshEquipRevision", {{"ObjectProperty", "__WorldContext", 0, 8}});
        g.Func(taking, "RemoveEquipmentItemAndSetDefault", {{"IntProperty", "CharacterID", 0, 4}, {"ByteProperty", "EquipmentPart", 4, 1}, {"ObjectProperty", "__WorldContext", 8, 8}});
        g.Func(taking, "SetPlayerRoundingHPAndMP", {{"IntProperty", "CharacterID", 0, 4}, {"ObjectProperty", "__WorldContext", 8, 8}});
        const std::string guid = "_4F0A1B2C3D4E5F60718293A4B5C6D7E8";
        const uint64_t table = g.Class("DataTable");
        g.Make(table, "SomethingElse", 0x80);
        items = g.Make(table, "ItemDB", 0x80), effects = g.Make(table, "AilmentData", 0x80);
        item_row = g.Class("ItemDataBase"), effect_row = g.Class("Ailment"), handler = g.Class("AilmentHandler");
        g.Prop(item_row, "IntProperty", "ItemID_5" + guid, 0, 4);
        g.Prop(handler, "NameProperty", "AilmentName_2" + guid, 0, 8), g.Prop(handler, "IntProperty", "InvocationValue_3" + guid, 8, 4);
        g.Prop(item_row, "ArrayProperty", "Ailment_99" + guid, 0x30, 16, g.Prop(0, "StructProperty", "effect", 0, 24, handler));
        g.Put(effect_row + 0x40, uint32_t(56));
        g.Put(items + 0x28, item_row), g.Put(effects + 0x28, effect_row);
        const uint64_t rows = g.Map(effects + 0x30, 2, 0x18);
        for (int i = 0; i < 2; ++i) {
            const uint64_t row = g.New(56);
            g.Put(rows + 0x18 * uint64_t(i), g.Id(i ? "REVIVES" : "HEALS")), g.Put(rows + 0x18 * uint64_t(i) + 8, row), g.Put(row, uint8_t(0x40 + i)), g.Put(row + 55, uint8_t(0x50 + i));
        }
    }
    // The table's items: a row's name, the item's number, what it does.
    void Items(const std::vector<std::pair<std::string, int>>& all, const std::vector<std::pair<std::string, int>>& does_what) {
        const uint64_t rows = g.Map(items + 0x30, int32_t(all.size()), 0x18);
        for (size_t i = 0; i < all.size(); ++i) {
            const uint64_t row = g.New(0xa8);
            g.Put(rows + 0x18 * i, g.Id(all[i].first)), g.Put(rows + 0x18 * i + 8, row), g.Put(row, int32_t(all[i].second));
            const uint64_t list = g.Array(row + 0x30, 4, 24);
            for (size_t k = 0; k < 4; ++k) g.Put(list + 24 * k, g.Id(k < does_what.size() ? does_what[k].first : "0")), g.Put(list + 24 * k + 8, int32_t(k < does_what.size() ? does_what[k].second : 0));
        }
    }
    ot1::Mailbox Box() {
        return {[this](uint32_t at, uint32_t* v) { return at % 4 == 0 && at < ot1::kMailboxSize ? (*v = box[at / 4], true) : false; },
                [this](uint32_t at, uint32_t v) { return at % 4 == 0 && at < ot1::kMailboxSize ? (box[at / 4] = v, true) : false; }};
    }
    std::string NameAt(uint64_t object) const {
        uint32_t id = 0;
        CHECK(ReadMemory(nullptr, object + 0x18, &id, 4));
        for (const auto& [name, i] : g.ids) if (i == id) return name;
        return "";
    }
    // One frame of the game.
    void Tick() {
        if (!there || box[0] != ot1::kMailboxMagic || (++box[1], box[2] == box[8])) return;
        calls.clear(), with.clear();
        uint32_t code = 0, step = 0;
        if (box[4] != box[5] || !box[5]) code = 3;
        for (; !code && step < box[3]; ++step) {
            const uint32_t* s = &box[(0x40 + 0x40 * step) / 4];
            const uint64_t object = s[0] | uint64_t(s[1]) << 32, function = s[2] | uint64_t(s[3]) << 32;
            for (const auto& [at, what] : {std::pair(s[4], object), std::pair(s[5], function)}) {
                uint64_t is = 0;
                CHECK(ReadMemory(nullptr, g.items + 0x18 * at, &is, 8) && is == what);
            }
            for (uint32_t i = 0; i < s[13]; ++i) box[s[12] / 4 + i] = box[s[11] / 4 + i];
            const std::string name = NameAt(function);
            const auto* params = reinterpret_cast<const uint8_t*>(&box[s[6] / 4]);
            calls.push_back(name), with[name].assign(params, std::min(params + 0x60, reinterpret_cast<const uint8_t*>(box.data() + box.size())));
            this->object = object;
            if (does) does(name, with[name]);
            if (name == "Menu_GetEffectiveAilmentList") for (uint32_t i = 4; i < 12; ++i) box[s[6] / 4 + i] = 0xE0 + i;  // (the game's arrays)
            if (!s[8]) continue;
            const auto it = answers.find(name);
            box[s[7] / 4] = 0xAB000000 | (it == answers.end() ? 0 : it->second);
            if (s[8] == ~0u) box[s[7] / 4] = it == answers.end() ? 0 : it->second;
            if (((box[s[7] / 4] & s[8]) == s[9]) == bool(s[10])) { code = 5; break; }
        }
        box[9] = code, box[10] = step, box[8] = box[2];
    }
};
void SetMember(FakeGame& g, const Scene& s, int i, int level, int exp, int hp, int sp, int job, int jp) {
    const uint64_t m = s.member_data + Scene::kMember * uint64_t(i);
    g.Put(m + 4, level), g.Put(m + 8, exp), g.Put(m + 12, hp), g.Put(m + 16, sp), g.Put(m + 24, job), g.Put(m + 28, jp);
}

struct Encounter {
    uint64_t manager, first, third, player, menu, list, second, select, dialog, weapons;
};

Encounter BuildEncounter(FakeGame& g, const Scene& scene) {
    const auto base = g.Class("BattleCharacterBaseBP_C"), stats = g.Class("CharacterParam");
    const auto enemy = g.Class("BattleEnemyBP_C"), player = g.Class("BattlePlayerBP_C");
    const auto manager = g.Class("BattleManagerBP_C"), order = g.Class("BattleActionOrderBP_C");
    const auto data = g.Class("EnemyData"), known = g.Class("SaveEnemyData");
    const auto pointer = g.Prop(0, "ObjectProperty", "actor", 0, 8, base);
    using P = FakeGame::Param;
    const auto byte = g.Prop(0, "ByteProperty", "byte", 0, 1);
    constexpr uint64_t boolean = 0x10001;
    g.Put(enemy + 0x30, base), g.Put(player + 0x30, base);
    g.Prop(stats, "IntProperty", "HP", 0, 4);
    g.Prop(stats, "IntProperty", "MP", 4, 4);
    g.Prop(base, "IntProperty", "CharaID", 0x40, 4);
    g.Prop(base, "IntProperty", "CurrentHP", 0x44, 4);
    g.Prop(base, "IntProperty", "CurrentMP", 0x48, 4);
    g.Prop(base, "IntProperty", "BoostPoint", 0x4c, 4);
    g.Prop(base, "IntProperty", "Breakpoint", 0x50, 4);  // (as the game spells it)
    g.Prop(base, "IntProperty", "BreakMax", 0x54, 4);
    g.Prop(base, "BoolProperty", "IsBreak", 0x58, 1, boolean);
    g.Prop(base, "BoolProperty", "Dead", 0x59, 1, boolean);
    g.Prop(base, "StructProperty", "CurrentParameter", 0x60, 8, stats);
    const auto weapon = g.Class("Weapon");
    g.Prop(weapon, "StructProperty", "EquipmentRevision", 0, 8, stats);
    g.Prop(player, "StructProperty", "EquipmentParameter", 0x68, 8, stats);
    g.Prop(player, "ByteProperty", "MainWeapon", 0x70, 1);
    g.Prop(player, "ArrayProperty", "Equipment", 0x100, 16, g.Prop(0, "StructProperty", "weapon", 0, 8, weapon));
    const auto handler = g.Class("ExecDiseaseHandler"), disease = g.Class("Disease");
    g.Prop(disease, "BoolProperty", "EnableTurnCount", 0, 1, boolean);
    g.Prop(handler, "NameProperty", "DiseaseLabel", 0, 8);
    g.Prop(handler, "IntProperty", "Counter", 8, 4);
    g.Prop(handler, "StructProperty", "DiseaseData", 12, 4, disease);
    g.Prop(handler, "BoolProperty", "Enable", 16, 1, boolean);
    const auto map = g.Prop(base, "MapProperty", "CharacterDisease", 0x80, 80, byte);
    g.Put(map + 0x78, g.Prop(0, "StructProperty", "value", 0, 24, handler));
    g.Prop(data, "IntProperty", "EnemyID", 0, 4);
    g.Prop(data, "IntProperty", "EnemyLevel", 4, 4);
    g.Prop(data, "ArrayProperty", "WeaponResist", 8, 16, byte);
    g.Prop(data, "ArrayProperty", "AttributeResist", 24, 16, byte);
    g.Prop(enemy, "StructProperty", "EnemyData", 0x100, 40, data);
    g.Prop(enemy, "IntProperty", "WeaknessOpen", 0x130, 4);
    g.Prop(enemy, "BoolProperty", "EnableWeakLock", 0x134, 1, boolean);
    g.Prop(enemy, "ArrayProperty", "WeakAttributeLockData", 0x138, 16, byte);
    g.Prop(known, "IntProperty", "WeaknessOpen", 0, 4);
    g.Prop(known, "BoolProperty", "IsAnalyse", 4, 1, boolean);
    uint64_t save_class = 0;
    CHECK(ReadMemory(nullptr, scene.save + 0x10, &save_class, sizeof save_class));
    g.Prop(save_class, "ArrayProperty", "EnemyInfoData", 0xe0, 16, g.Prop(0, "StructProperty", "info", 0, 8, known));
    const auto memory = g.Array(scene.save + 0xe0, 120, 8);
    g.Put(memory + 56 * 8, 1), g.Put(memory + 56 * 8 + 4, uint8_t(1));
    g.Prop(order, "ArrayProperty", "ActionOrder", 0x40, 16, pointer);
    g.Prop(order, "ArrayProperty", "NextOrder", 0x50, 16, pointer);
    g.Prop(manager, "ByteProperty", "CurrentFlow", 0x40, 1);
    g.Prop(manager, "IntProperty", "BattleTurnCounter", 0x44, 4);
    g.Prop(manager, "ObjectProperty", "ActiveCharacter", 0x48, 8, base);
    g.Prop(manager, "ArrayProperty", "BattleEnemy", 0x50, 16, pointer);
    g.Prop(manager, "ArrayProperty", "BattlePlayer", 0x60, 16, pointer);
    g.Prop(manager, "ObjectProperty", "BattleActionOrder", 0x70, 8, order);
    const auto mgr = g.Make(manager, "BattleManager", 0x100);
    const auto timeline = g.Make(order, "Order", 0x100);
    const auto foes = g.Array(mgr + 0x50, 5, 8), party = g.Array(mgr + 0x60, 4, 8);
    g.Put(mgr + 0x58, 3);
    const auto current = g.Array(timeline + 0x40, 7, 8), next = g.Array(timeline + 0x50, 7, 8);
    g.Put(mgr + 0x44, 3), g.Put(mgr + 0x70, timeline);
    const auto menu = g.Class("BattleCommandMenuActor_C"), list = g.Class("BattleCommandMenu_C");
    const auto entry = g.Class("CommandMenuItem"), ability = g.Class("AbilitySet"), target = g.Class("BattleTargetSelectBP_C");
    g.Prop(manager, "ObjectProperty", "CommandMenuActor", 0x78, 8, menu);
    g.Prop(menu, "BoolProperty", "OpenFlag", 0x40, 1, boolean);
    g.Prop(menu, "ByteProperty", "Step", 0x41, 1);
    g.Prop(menu, "IntProperty", "BoostLevel", 0x44, 4);
    g.Prop(menu, "ObjectProperty", "CommandMainMenu", 0x48, 8, list);
    g.Prop(menu, "ObjectProperty", "TargetSelect", 0x50, 8, target);
    const auto dialog = g.Class("UICommonDialogBP_C"), widget = g.Class("BattleCommandMenuItem_C"), chosen = g.Class("Ability");
    g.Prop(manager, "BoolProperty", "IsTutorial", 0x80, 1, boolean);
    g.Prop(menu, "ByteProperty", "SelectCommandType", 0x42, 1);
    g.Prop(menu, "ObjectProperty", "PlayerHandle", 0x58, 8, player);
    g.Prop(menu, "StructProperty", "SelectCommand", 0x60, 16, chosen);
    g.Prop(menu, "NameProperty", "SelectActionLabel", 0x70, 8);
    g.Prop(menu, "ObjectProperty", "CommonDialog", 0x78, 8, dialog);
    g.Prop(menu, "ObjectProperty", "CommandSecondMenu", 0x80, 8, list);
    g.Prop(menu, "ObjectProperty", "CommandThirdMenu", 0x88, 8, list);
    g.Prop(chosen, "NameProperty", "DisplayName", 0, 8), g.Prop(chosen, "NameProperty", "Detail", 8, 8);
    g.Prop(dialog, "IntProperty", "FocusIndex", 0x40, 4);
    g.Prop(player, "ArrayProperty", "EquipmentWeapon", 0x120, 16, byte), g.Prop(player, "IntProperty", "MainWeaponIndex", 0x130, 4);
    g.Prop(list, "IntProperty", "CursorIndex", 0x44, 4), g.Prop(list, "NameProperty", "SubMenuName", 0x78, 8);
    g.Prop(list, "ArrayProperty", "MenuItemList", 0x68, 16, g.Prop(0, "ObjectProperty", "widget", 0, 8, widget));
    g.Func(widget, "CommandOutFocus", {});
    g.Func(menu, "IsClose", {{"BoolProperty", "Close", 0, 1}}), g.Func(menu, "GetBoostLevel", {{"IntProperty", "BoostLevel", 0, 4}}), g.Func(menu, "OnBoostChange", {{"BoolProperty", "add", 0, 1}});
    for (const char* n : {"UpdateHelpWindow", "UpdateActionOrderAnnounce", "OnMenuDecide", "OnMenuCancel"}) g.Func(menu, n, {});
    g.Func(list, "GetMenuIndex", {{"IntProperty", "Index", 0, 4}}), g.Func(list, "MoveMenuCursor", {{"IntProperty", "Value", 0, 4}}), g.Func(list, "UpdateMenuCursor", {});
    g.Func(list, "ChangeAttributeIcon", {{"IntProperty", "Index", 0, 4}, {"BoolProperty", "Instant", 4, 1}, {"BoolProperty", "DirNext", 5, 1}});
    g.Func(target, "GetSelectedIndex", {{"IntProperty", "Index", 0, 4}}), g.Func(target, "SelectNext", {}), g.Func(target, "SelectPrev", {});
    g.Func(player, "ChangeMainWeapon", {P{"BoolProperty", "Add", 0, 1}, P{"IntProperty", "WeaponIndex", 4, 4}});
    g.Func(dialog, "GetSelectData", {{"BoolProperty", "IsSelected", 0, 1}, {"IntProperty", "FocusIndex", 4, 4}}), g.Func(dialog, "CursorUp", {{"BoolProperty", "MoveCursor", 0, 1}});
    g.Func(dialog, "DialogDecide", {{"BoolProperty", "IsDecide", 0, 1}});
    g.Prop(list, "IntProperty", "MenuIndex", 0x40, 4);
    g.Prop(list, "ArrayProperty", "ActiveIndexList", 0x48, 16, g.Prop(0, "IntProperty", "index", 0, 4));
    g.Prop(list, "ArrayProperty", "CommandMenuItem", 0x58, 16, g.Prop(0, "StructProperty", "entry", 0, 48, entry));
    g.Prop(entry, "StructProperty", "CommandSet", 0, 16, ability);
    g.Prop(entry, "NameProperty", "DisplayName", 16, 8);
    g.Prop(entry, "BoolProperty", "Enable", 24, 1, boolean);
    g.Prop(entry, "BoolProperty", "CommandDisable", 25, 1, boolean);
    g.Prop(entry, "ByteProperty", "Type", 26, 1), g.Prop(entry, "BoolProperty", "NormalAttack", 27, 1, boolean);
    g.Prop(entry, "NameProperty", "Option", 32, 8), g.Prop(entry, "NameProperty", "DetailText", 40, 8);
    g.Prop(ability, "NameProperty", "NoBoost", 0, 8);
    g.Prop(ability, "NameProperty", "BoostLv1", 8, 8);
    g.Prop(target, "ArrayProperty", "TargetCharacter", 0x40, 16, pointer);
    g.Prop(target, "BoolProperty", "TargetSingle", 0x50, 1, boolean);
    g.Prop(target, "IntProperty", "TargetIndex", 0x54, 4);
    const auto actor = g.Make(menu, "CommandMenu", 0x100), main = g.Make(list, "Main", 0x80);
    const auto select = g.Make(target, "Target", 0x60);
    g.Put(mgr + 0x78, actor), g.Put(actor + 0x48, main), g.Put(actor + 0x50, select);
    const auto second = g.Make(list, "Second", 0x80), third = g.Make(list, "Third", 0x80), question = g.Make(dialog, "Dialog", 0x60);
    g.Put(actor + 0x80, second), g.Put(actor + 0x88, third), g.Put(actor + 0x78, question), g.Put(question + 0x40, 1);
    for (const uint64_t l : {main, second, third}) {  // eight places on the screen, each a widget
        const auto places = g.Array(l + 0x68, 8, 8);
        for (int i = 0; i < 8; ++i) g.Put(places + 8 * i, g.Make(widget, "Item", 0x40, i + 1));
    }
    // (the menu's first entry is one the game does not show)
    const auto fill = [&](uint64_t l, int count) {
        const auto indices = g.Array(l + 0x48, count, 4), entries = g.Array(l + 0x58, count + 1, 48) + 48;
        for (int i = 0; i < count; ++i) g.Put(indices + 4 * i, i + 1), g.Put(entries + 48 * i + 24, uint8_t(1));
        return entries;
    };
    const auto command = fill(main, 6), more = fill(second, 20);
    g.Put(command, g.Id("NORMAL_ATTACK_1")), g.Put(command + 8, g.Id("NORMAL_ATTACK_2")), g.Put(command + 27, uint8_t(1));
    g.Put(command + 48 + 16, g.Id("BASIC_COMMAND_011")), g.Put(command + 96 + 16, g.Id("BASIC_COMMAND_013"));
    g.Put(command + 144, g.Id("USE_ITEM")), g.Put(command + 192, g.Id("GUARD_1")), g.Put(command + 192 + 26, uint8_t(4));
    g.Put(command + 240, g.Id("Escape")), g.Put(command + 240 + 25, uint8_t(1)), g.Put(command + 240 + 26, uint8_t(3));
    for (int i : {1, 2, 3}) g.Put(command + 48 * i + 26, uint8_t(1));
    g.Put(more + 48 * 19, g.Id("BT_ABI_073")), g.Put(second + 0x78, g.Id("BASIC_COMMAND_011"));
    Encounter result{mgr, 0, 0, 0, actor, main, second, select, question, 0};
    for (int i = 0; i < 4; ++i) {
        const auto p = g.Make(player, "Player", 0x180, i + 1);
        g.Put(party + 8 * i, p), g.Put(current + 16 * i, p), g.Put(next + 8 * (3 - i), p);
        g.Put(p + 0x40, i + 1), g.Put(p + 0x44, i == 1 ? 235 : 1120 + 200 * i);
        g.Put(p + 0x48, 54 + i * 19), g.Put(p + 0x4c, 2 + i);
        g.Put(p + 0x60, 2200), g.Put(p + 0x64, 140);
        if (!i) {
            result.player = p;
            g.Put(actor + 0x58, p);
            const auto carried = result.weapons = g.Array(p + 0x120, 3, 1);
            g.Put(carried, uint8_t(1)), g.Put(carried + 1, uint8_t(2)), g.Put(carried + 2, uint8_t(4)), g.Put(p + 0x130, 1);
            g.Put(p + 0x68, 100), g.Put(p + 0x6c, 10), g.Put(p + 0x70, uint8_t(1));
            const auto weapons = g.Array(p + 0x100, 2, 8);
            g.Put(weapons, 999), g.Put(weapons + 8, 50), g.Put(weapons + 12, 5);
        }
    }
    g.Put(mgr + 0x48, result.player);
    const auto effects = g.Array(result.player + 0x80, 3, 40);
    g.Put(result.player + 0x90, 6);  // first slot is free, third is disabled
    g.Put(effects + 8, g.Id("SLEEP")), g.Put(effects + 24, uint8_t(1));
    g.Put(effects + 48, g.Id("Poison")), g.Put(effects + 56, 2);
    g.Put(effects + 60, uint8_t(1)), g.Put(effects + 64, uint8_t(1));
    g.Put(effects + 88, g.Id("BLIND"));
    for (int i = 0; i < 5; ++i) {
        const auto e = g.Make(enemy, "Enemy", 0x180, i + 1);
        g.Put(foes + 8 * i, e);
        if (i < 3) g.Put(current + 8 + 16 * i, e), g.Put(next + 32 + 8 * i, e);
        g.Put(e + 0x100, i == 0 ? 56 : i == 1 ? 94 : 1), g.Put(e + 0x104, 26 + i);
        g.Put(e + 0x44, 1120), g.Put(e + 0x60, 1976);
        g.Put(e + 0x50, i == 1 ? 0 : 3), g.Put(e + 0x54, 5), g.Put(e + 0x58, uint8_t(i == 1));
        const auto w = g.Array(e + 0x108, 7, 1), a = g.Array(e + 0x118, 7, 1);
        g.Put(w, uint8_t(1)), g.Put(w + 4, uint8_t(1)), g.Put(a + 1, uint8_t(1)), g.Put(a + 3, uint8_t(2));
        g.Put(e + 0x130, i ? 16 : 256);
        if (!i) result.first = e;
        if (i == 2) result.third = e;
    }
    g.Put(g.Array(select + 0x40, 2, 8) + 8, result.first);
    g.Put(select + 0x50, uint8_t(1)), g.Put(select + 0x54, 1);
    return result;
}

void Save(const std::string& path, int w, int h, const uint8_t* px) {
    std::FILE* f = std::fopen(path.c_str(), "wb");
    if (!f) return;
    std::fprintf(f, "P7\nWIDTH %d\nHEIGHT %d\nDEPTH 4\nMAXVAL 255\nTUPLTYPE RGB_ALPHA\nENDHDR\n", w, h);
    std::fwrite(px, 1, size_t(w) * size_t(h) * 4, f);
    std::fclose(f);
}
} // namespace

int main() {
    std::setvbuf(stdout, nullptr, _IONBF, 0);  // (abort drops what is buffered)
    // names
    CHECK(ot1::PlainName("Money_2_4F0A1B2C3D4E5F60718293A4B5C6D7E8") == "Money");
    CHECK(ot1::PlainName("Accessory_00_12_4F0A1B2C3D4E5F60718293A4B5C6D7E8") == "Accessory_00");
    CHECK(ot1::PlainName("Accessory_00") == "Accessory_00");
    CHECK(ot1::PlainName("PlayerParty_Set1") == "PlayerParty_Set1");
    CHECK(ot1::Grouped(1234567) == "1,234,567" && ot1::Grouped(0) == "0" && ot1::Grouped(999) == "999" && ot1::Grouped(-1000) == "-1,000");
    CHECK(ot1::Clock(31 * 3600 + 7 * 60 + 12) == "31:07");
    // texture layouts (a small one, a tall one, one on pages)
    CHECK(ot1::TilingOf(48, 48, 4).stride == 192 && ot1::TilingOf(48, 48, 4).block_height == 8);
    CHECK(ot1::TilingOf(300, 270, 8).stride == 3072 && ot1::TilingOf(300, 270, 8).block_height == 8);
    // broken input ends, it does not run away
    ot1::Table table;
    ot1::Image image;
    std::vector<ot1::PackageObject> objects;
    CHECK(!ot1::ParseObjects({}, {}, {"A"}, objects) && !ot1::ParseObjects(std::vector<uint8_t>(64, 0xff), {}, {"A"}, objects));
    CHECK(!ot1::ParseTable({}, {}, table) && !ot1::ParseTexture({}, {}, image));
    CHECK(!ot1::ParseTable(std::vector<uint8_t>(64, 0xff), std::vector<uint8_t>(64, 0xff), table));

    // the live reader on a made up game
    FakeGame g;
    game = &g;
    const Scene scene = Build(g);
    const Encounter fight = BuildEncounter(g, scene);
    Kit kit(g);
    EdenDsmodHostApi host{};
    host.abi_version = EDEN_DSMOD_MODULE_ABI_VERSION, host.struct_size = sizeof host, host.abi_hash = EDEN_DSMOD_MODULE_ABI_HASH;
    host.title_id = 0x010057D006492000ull, host.main_base = FakeGame::kMain, host.main_size = 0x5000000;
    const uint8_t build[8] = {0x67, 0xDA, 0xCC, 0x04, 0x9C, 0xEE, 0xE8, 0x58};
    std::memcpy(host.build_id, build, sizeof build);
    host.read_memory = ReadMemory, host.write_memory = WriteMemory, host.read_romfs = ReadRomfs;
    host.get_i64 = [](void*, const char* k, int64_t def) { return std::strcmp(k, "@flag:ot1.textured") == 0 ? textured : std::strcmp(k, "@flag:ot1.contents") == 0 ? contents : std::strcmp(k, "@flag:ot1.touch") == 0 ? touch : std::strcmp(k, "@flag:ot1.gear_touch") == 0 ? gear_touch : std::strcmp(k, "@flag:ot1.reveal") == 0 ? reveal : std::strcmp(k, "@flag:ot1.meet") == 0 ? meet : def; };
    host.publish_text = [](void*, const char* k, const char* v) { texts[k] = v; };
    host.publish_i64 = [](void*, const char* k, int64_t v) { ints[k] = v; };
    host.log = [](void*, uint32_t, const char* m) { std::printf("  log: %s\n", m); };

    ot1::Reader reader;
    std::string why;
    CHECK(!reader.Init(&host, "0000000000000000", why) && !why.empty());
    CHECK(reader.Init(&host, "67DACC049CEEE858", why));
    ot1::GameState s;
    reader.Update(&host, s);
    CHECK(s.loaded && s.money == 12480 && s.play_seconds == 31 * 3600 + 7 * 60 + 12);
    CHECK(s.level == 94 && s.level_name == "T_Cliff_L_A");
    CHECK(s.party[0] == 5 && s.party[1] == -1 && s.reserve.empty() && s.members.size() == 1);
    CHECK(s.members[0].character == 6 && s.members[0].hp == 250 && s.members[0].second_job == -1 && s.members[0].gear[0] == -1);
    // skills and the bag
    CHECK(s.members[0].first_job == 0 && s.members[0].learned == 0 && s.members[0].second_learned == 0 && s.bag.empty());
    const uint64_t unlearned = s.Hash(), no_bag = s.BagHash();
    g.Put(scene.learned[5][0] + 1, uint8_t(1)), g.Put(scene.learned[5][0] + 7, uint8_t(1)), g.Put(scene.learned[5][3], uint8_t(1));
    scene.Hold(g, 0, 12, 3), scene.Hold(g, 1, 13, 0), scene.Hold(g, 3, -1, 1);
    reader.Update(&host, s);
    CHECK(s.members[0].learned == 0x82 && s.bag.size() == 1 && s.bag[0] == std::make_pair(12, 3));
    CHECK(s.Hash() != unlearned && s.BagHash() != no_bag);
    g.Put(scene.learned[5][0] + 1, uint8_t(0)), g.Put(scene.learned[5][0] + 7, uint8_t(0)), g.Put(scene.learned[5][3], uint8_t(0));
    scene.Hold(g, 0, 12, 0);
    reader.Update(&host, s);
    CHECK(s.Hash() == unlearned && s.Roster().size() == 1);
    const uint64_t before = s.Hash();
    g.Put(scene.save + 0x90, int32_t(12481));
    reader.Update(&host, s);
    CHECK(s.money == 12481 && s.Hash() != before);
    ot1::Engine& e = reader.engine();
    CHECK(ot1::View(e, scene.save, g.main.empty() ? 0 : e.g.Get<uint64_t>(scene.save + 0x10)).Bool("Flag"));  // the parent's bit
    CHECK(ot1::View(e, scene.save, e.g.Get<uint64_t>(scene.save + 0x10)).Int("NoSuchMember", 7) == 7);
    // what only the area's page reads
    scene.Flag(g, 205), scene.Flag(g, 5487);
    g.Put(scene.boxes + 2, uint8_t(1)), g.Put(scene.save + 0x1a0, int32_t(3)), g.Put(scene.save + 0x1a4, int32_t(440));
    g.Put(scene.people + Scene::kPerson * 439, uint8_t(1)), g.Put(g.Array(scene.people + Scene::kPerson * 439 + 8, 3, 1) + 1, uint8_t(1));
    ot1::World world = reader.ReadWorld(94, {439, 440, 5000});
    CHECK(world.level == 94 && world.Flag(205) && world.Flag(5487) && !world.Flag(204) && !world.Flag(-1) && !world.Flag(1 << 20));
    CHECK(world.Between(0, 0) && world.Between(205, 0) && !world.Between(204, 0) && !world.Between(0, 205) && world.Between(205, 204));
    CHECK(world.boxes.size() == 32 && world.boxes[2] == 1 && world.boxes[1] == 0 && world.progress == 3 && world.following[0] == 440);
    CHECK(world.standing.size() == 30 && world.standing[22] == 25 && world.people.size() == 2 && !world.people[440].down);
    CHECK(world.people[439].down && !world.people[439].heard && world.people[439].taken == std::vector<uint8_t>({0, 1, 0}));
    // where the player stands: their feet, and nothing while there is no character to walk with
    scene.Stand(g, -120, 340, 1200);
    ot1::Standing me = reader.Where();
    CHECK(me.known && me.x == -120 && me.y == 340 && me.z == 1200);
    const uint64_t body = e.g.Get<uint64_t>(scene.control + 0x370);
    for (const uint64_t other : {uint64_t(0), scene.save, uint64_t(0x1234)}) g.Put(scene.control + 0x370, other), CHECK(!reader.Where().known);
    g.Put(scene.control + 0x370, body), g.Put(scene.root + 0x15c, std::nanf(""));
    CHECK(!reader.Where().known);
    scene.Stand(g, 0, 0, 0);
    // the way to a chest: up on the screen is +X, right is +Y
    me = reader.Where();
    const auto way = [&](float x, float y, float z) { ot1::Box b; b.x = x, b.y = y, b.z = z; return ot1::WayTo(me, b); };
    CHECK(me.known && way(500, 0, 0).turn == 0 && way(500, 500, 0).turn == 2 && way(0, 500, 0).turn == 4 && way(-500, 0, 0).turn == 8 && way(0, -500, 0).turn == 12 && way(500, -10, 0).turn == 0);
    CHECK(way(300, 400, 0).steps == 5 && way(300, 400, 0).right == 4 && way(300, 400, 0).down == -3 && way(7310, 0, 0).steps == 75 && way(5040, 0, 0).steps == 50);
    CHECK(way(80, 0, 100).Here() && !way(80, 0, 200).Here() && way(0, 0, 200).height == 1 && way(0, 0, -200).height == -1 && !way(200, 0, 0).Here());
    CHECK(ot1::WayTo({}, {}).turn == -1 && !ot1::WayTo({}, {}).Here());
    for (int turn = -1; turn < ot1::kTurns; ++turn) for (int more = 0; more < 8; ++more) {
        const ot1::WayLook a{ot1::WayLook::Size(more % 3), {turn, turn < 0 ? 0 : 12, turn < 0 ? 0 : more % 3 - 1}, (more & 1) != 0, (more & 2) != 0, (more & 4) != 0};
        ot1::WayLook b;
        CHECK(ot1::WayLook::Parse(a.Key(), b) && b.Key() == a.Key());
        const ot1::MarkLook c{ot1::Box::Kind(more % 3), (more & 1) != 0, (more & 4) != 0, turn};
        ot1::MarkLook d;
        CHECK(ot1::MarkLook::Parse(c.Key(), d) && d.Key() == c.Key());
    }
    ot1::WayLook no_way;
    ot1::MarkLook no_mark;
    for (const char* bad : {"", "1", "3:0:0:0:0", "0:16:0:0:0", "a:b:c:d:e"}) CHECK(!ot1::WayLook::Parse(bad, no_way));
    for (const char* bad : {"", "3:0:0:0", "0:0:0:16", "0:0:0"}) CHECK(!ot1::MarkLook::Parse(bad, no_mark));
    CHECK(world == reader.ReadWorld(94, {439, 440, 5000}) && reader.ReadWorld(95, {}).boxes.empty());
    g.Put(scene.people + Scene::kPerson * 439, uint8_t(0)), g.Put(scene.save + 0x1a4, int32_t(0));
    // what only the Tales page reads
    ot1::Journal journal = reader.ReadJournal();
    CHECK(journal.events.size() == 1024 && journal.sides.size() == 8 && journal.sides[7].size() == 100 && journal.order.size() == 200 && journal.progress == 3 && !journal.Event(6010));
    for (int n : {6010, 6020, 6030, 6040, 6050}) scene.Event(g, n);
    g.Put(scene.member_data + Scene::kMember * 5 + 0xe0, int32_t(50));
    reader.Update(&host, s);
    CHECK(s.members[0].story == 50 && reader.ReadJournal() != journal);
    journal = reader.ReadJournal();
    CHECK(journal.Event(6010) && journal.Event(6050) && !journal.Event(6011) && !journal.Event(-1) && !journal.Event(1 << 20) && journal.flags.size() == 2048);
    // a manager that goes away is not followed; it is found when it is back
    const uint64_t manager_class = e.g.Get<uint64_t>(scene.manager + 0x10);
    g.Put(scene.manager + 0x10, uint64_t(0));
    reader.Update(&host, s);
    CHECK(!s.loaded && s.money == 0);
    g.Put(scene.manager + 0x10, manager_class);
    for (int i = 0; i < 64 && !s.loaded; ++i) reader.Update(&host, s);
    CHECK(s.loaded);

    // an item by touch: the list, then the talk with the helper
    {
        kit.Items({{"OTHER", 6}, {"GRAPE", 7}}, {{"HEALS", 500}, {"REVIVES", 1}});
        for (int i = 0; i < 64 && !reader.Of(ot1::kEffectTable); ++i) reader.Update(&host, s);
        for (int k = 0; k < ot1::kKnown; ++k) CHECK(reader.Of(ot1::Known(k)));
        CHECK(reader.Of(ot1::kItemTable).addr == kit.items && !reader.RowOf(ot1::kItemTable, "NONE") && reader.RowOf(ot1::kItemTable, "grape").view(e).Int("ItemID") == 7);
        CHECK(!e.Function(reader.Of(ot1::kBag).cls, "NoSuchFunction") && e.ParamsSize(e.Function(reader.Of(ot1::kBag).cls, "subbackpackitem")) == 24);
        ot1::Steps steps;
        CHECK(!ot1::BuildItemUse(reader, {"GRAPE", 6, 6, false}, steps) && !ot1::BuildItemUse(reader, {"PLUM", 7, 6, false}, steps));
        CHECK(ot1::BuildItemUse(reader, {"GRAPE", 7, 6, false}, steps) && steps.size() == 12);
        // the module goes away, or comes back, while something tapped still waits for the paused game: it is not done later
        for (const bool closed : {false, true}) {
            ot1::Helper old, again;
            ot1::Helper::Answer said;
            CHECK(old.Bind(kit.Box()) && old.Send(steps, 0));
            if (closed) old.Close();
            else CHECK(again.Bind(kit.Box()));
            kit.calls.clear(), kit.Tick();
            CHECK(kit.calls.empty() && kit.box[9] == 3);
            if (closed) CHECK(again.Bind(kit.Box()));
            CHECK(again.Send(steps, 0));
            kit.Tick();
            CHECK(!kit.calls.empty() && again.Poll(1, said) == ot1::Helper::State::kAnswered && said.done);
        }
        ot1::Helper helper;
        ot1::Helper::Answer a;
        using State = ot1::Helper::State;
        CHECK(!helper.Send(steps, 0) && !helper.Bind({}) && !helper.Bound() && helper.Bind(kit.Box()) && helper.Bound() && !helper.Busy());
        CHECK(helper.Send(steps, 1000) && helper.Busy() && !helper.Send(steps, 1000) && helper.Poll(1100, a) == State::kWaiting);
        kit.Tick();
        CHECK(helper.Poll(1101, a) == State::kAnswered && a.done && !helper.Busy() && helper.Poll(1102, a) == State::kLost);
        CHECK(kit.calls == std::vector<std::string>({"GetBattleMode", "IsMainMenuOpen", "IsEventPlaying", "GetMainMenuEnable", "GetKSInputMode", "CanMainMenuOpen", "GetBackpackItemNum",
                                                     "Menu_GetEffectiveAilmentList", "Menu_CheckUseAilmentType", "Menu_ExecAilment", "Menu_ExecAilment", "SubBackpackItem"}));
        const auto word = [&](const char* f, size_t at) { uint32_t v = 0; std::memcpy(&v, &kit.with[f][at], 4); return v; };
        const uint32_t level = uint32_t(scene.level_manager), grape = g.Id("GRAPE");
        CHECK(word("GetBattleMode", 0) == level && word("CanMainMenuOpen", 0) == level && word("GetBackpackItemNum", 0) == grape && word("GetBackpackItemNum", 8) == level);
        CHECK(word("Menu_GetEffectiveAilmentList", 0) == 6 && word("Menu_CheckUseAilmentType", 8) == 4 && word("Menu_CheckUseAilmentType", 48) == level);
        for (uint32_t i = 4; i < 12; ++i) CHECK(word("Menu_CheckUseAilmentType", 4 * i) == 0xE0 + i);  // handed on
        CHECK(kit.with["Menu_ExecAilment"][0] == 0x41 && kit.with["Menu_ExecAilment"][55] == 0x51 && word("Menu_ExecAilment", 56) == 1);
        CHECK(word("Menu_ExecAilment", 64) == 6 && word("Menu_ExecAilment", 68) == 6 && word("Menu_ExecAilment", 72) == 100 && word("Menu_ExecAilment", 80) == level);
        CHECK(word("SubBackpackItem", 0) == grape && word("SubBackpackItem", 8) == 1 && word("SubBackpackItem", 16) == level);
        // every no ends it before anything is used, with its own reason
        for (const auto& [name, value, says] : {std::tuple("GetBattleMode", 1, "Not during a battle"), std::tuple("IsMainMenuOpen", 1, "Close the game's menu first"),
                                                std::tuple("IsEventPlaying", 1, "Not while the story plays"), std::tuple("GetMainMenuEnable", 0, "Not possible right now"),
                                                std::tuple("GetKSInputMode", 2, "Not possible right now"), std::tuple("CanMainMenuOpen", 0, "Not possible right now"),
                                                std::tuple("GetBackpackItemNum", 0, "There are none left"), std::tuple("Menu_CheckUseAilmentType", 0, "It would have no effect")}) {
            const auto was = kit.answers;
            kit.answers[name] = uint32_t(value);
            CHECK(helper.Send(steps, 2000));
            kit.Tick();
            CHECK(helper.Poll(2001, a) == State::kAnswered && !a.done && a.said_no && a.step < steps.size() && std::string(steps[a.step].no) == says && kit.calls.back() == name);
            CHECK(!kit.with.contains("Menu_ExecAilment") && !kit.with.contains("SubBackpackItem"));
            kit.answers = was;
        }
        // what the game fills has to fit its place whole, though only its start is written
        {
            ot1::Steps large = steps;
            const auto kept = std::find_if(large.begin(), large.end(), [](const ot1::Step& s) { return s.keeps; });
            CHECK(kept != large.end() && kept->params.size() == 16 && kept->whole == 48);
            kept->whole = 0x44;
            CHECK(!helper.Send(large, 2500) && !helper.Busy());
            kept->whole = 0x40;
            CHECK(helper.Send(large, 2500));
            kit.Tick();
            CHECK(helper.Poll(2501, a) == State::kAnswered && a.done);
        }
        // for everyone: asked about one, done to all
        CHECK(ot1::BuildItemUse(reader, {"GRAPE", 7, 6, true}, steps) && helper.Send(steps, 3000));
        kit.Tick();
        CHECK(helper.Poll(3001, a) == State::kAnswered && a.done && word("Menu_GetEffectiveAilmentList", 0) == 6 && word("Menu_ExecAilment", 68) == ~0u);
        // a change of gear: the same questions, then on or off
        {
            const std::vector<std::string> may{"GetBattleMode", "IsMainMenuOpen", "IsEventPlaying", "GetMainMenuEnable", "GetKSInputMode", "CanMainMenuOpen"};
            const auto with = [&](std::vector<std::string> more) { auto all = may; all.insert(all.end(), more.begin(), more.end()); return all; };
            const auto byte = [&](const char* f, size_t at) { return int(kit.with[f][at]); };
            CHECK(ot1::BuildGearChange(reader, {"GRAPE", 7, 6, 8}, steps) && steps.size() == 9 && helper.Send(steps, 3200));
            kit.Tick();
            CHECK(helper.Poll(3201, a) == State::kAnswered && a.done && kit.calls == with({"CanCharacterEquipToPart", "GetBackpackItemNum", "EquipItem"}));
            CHECK(word("CanCharacterEquipToPart", 0) == 6 && byte("CanCharacterEquipToPart", 4) == 8 && word("CanCharacterEquipToPart", 8) == level && word("GetBackpackItemNum", 0) == grape);
            CHECK(word("EquipItem", 0) == 6 && byte("EquipItem", 4) == 8 && word("EquipItem", 8) == grape && word("EquipItem", 16) == level);
            for (const auto& [name, says] : {std::pair("CanCharacterEquipToPart", "They cannot wear this"), std::pair("GetBackpackItemNum", "There are none left"), std::pair("CanMainMenuOpen", "Not possible right now")}) {
                const auto was = kit.answers;
                kit.answers[name] = 0;
                CHECK(helper.Send(steps, 3300));
                kit.Tick();
                CHECK(helper.Poll(3301, a) == State::kAnswered && !a.done && a.said_no && std::string(steps[a.step].no) == says && kit.calls.back() == name);
                kit.answers = was;
            }
            CHECK(ot1::BuildGearChange(reader, {"", 7, 6, 2}, steps) && steps.size() == 10 && helper.Send(steps, 3400));
            kit.Tick();
            CHECK(helper.Poll(3401, a) == State::kAnswered && a.done && kit.calls == with({"CanCharacterEquipToPart", "RemoveEquipmentItemAndSetDefault", "SetPlayerRoundingHPAndMP", "RefreshEquipRevision"}));
            CHECK(word("RemoveEquipmentItemAndSetDefault", 0) == 6 && byte("RemoveEquipmentItemAndSetDefault", 4) == 2 && word("RemoveEquipmentItemAndSetDefault", 8) == level);
            CHECK(word("SetPlayerRoundingHPAndMP", 0) == 6 && word("SetPlayerRoundingHPAndMP", 8) == level && word("RefreshEquipRevision", 0) == level);
            ot1::Steps none;
            CHECK(!ot1::BuildGearChange(reader, {"GRAPE", 7, 6, 11}, none) && !ot1::BuildGearChange(reader, {"GRAPE", 7, 6, -1}, none));
        }
        // no answer in time: given up, also when the game reads it later
        CHECK(helper.Send(steps, 4000) && helper.Poll(5500, a) == State::kWaiting && helper.Poll(5501, a) == State::kLost && !helper.Busy());
        kit.Tick();
        CHECK(kit.calls.empty() && helper.Send(steps, 6000));
        kit.Tick();
        CHECK(helper.Poll(6001, a) == State::kAnswered && a.done);
        // something is unloaded: there is no list
        const uint64_t cls = e.g.Get<uint64_t>(kit.effects + 0x10);
        g.Put(kit.effects + 0x10, uint64_t(0));
        CHECK(!reader.Of(ot1::kEffectTable) && !ot1::BuildItemUse(reader, {"GRAPE", 7, 6, false}, steps));
        g.Put(kit.effects + 0x10, cls);
        kit.box.assign(kit.box.size(), 0);
    }

    // the module: the title screen, then a game
    const EdenDsmodModuleApi* api = eden_dsmod_get_module(EDEN_DSMOD_MODULE_ABI_VERSION, EDEN_DSMOD_MODULE_ABI_HASH);
    const EdenDsmodModuleExtensions* ext = eden_dsmod_get_extensions(EDEN_DSMOD_EXT_VERSION, EDEN_DSMOD_EXT_HASH);
    CHECK(api && ext && api->supports_build("67dacc049ceee8585b1583336c565b43") && !api->supports_build("67dacc049ceee859"));
    const char* rom = std::getenv("OT1_ROMFS");
    const std::string out = std::getenv("OT1_OUT") ? std::getenv("OT1_OUT") : "";
    if (rom) romfs = rom;
    void* m = api->create(&host, nullptr);
    CHECK(m);
    struct Picture { uint32_t w = 0, h = 0; std::vector<uint8_t> px; } pic;
    const EdenDsmodImageSink sink = [](void* r, uint32_t w, uint32_t h, const uint8_t* p, size_t n) {
        CHECK(w && h && w <= 4096 && h <= 4096 && n == size_t(w) * h * 4 && n <= (16u << 20));  // (the runtime refuses any other)
        auto* q = static_cast<Picture*>(r);
        q->w = w, q->h = h, q->px.assign(p, p + n);
    };
    auto draw = [&](const char* name) {
        api->sample(m, &host);
        if (!ext->load_image(m, &host, texts["ot1.page"].c_str(), &pic, sink)) return false;
        if (!out.empty()) Save(out + "/" + name + ".pam", int(pic.w), int(pic.h), pic.px.data());
        return pic.w == ot1::kW && pic.h == ot1::kH;
    };
    g.Put(scene.level_manager + 0x378, g.Id("MainTitle"));
    api->sample(m, &host);
    CHECK(ints["ot1.playing"] == 0 && texts["ot1.page"].rfind("module:ot1:page:wait", 0) == 0);
    // the title before its map has a name: the empty save the game starts with is not the player's
    for (const char* name : {"None", "T_Cliff_L_A"}) {
        g.Put(scene.level_manager + 0x36c, int32_t(0)), g.Put(scene.level_manager + 0x378, g.Id(name));
        api->sample(m, &host);
        CHECK(!ints["ot1.playing"] && !ints["ot1.field"] && !ints["ot1.journey"] && texts["ot1.page"].starts_with("module:ot1:page:wait") && !ext->on_action(m, "tab", 1));
    }
    g.Put(scene.level_manager + 0x36c, int32_t(94));
    api->sample(m, &host);
    CHECK(ints["ot1.playing"] && ext->on_action(m, "tab", ot1::kMap));
    g.Put(scene.level_manager + 0x36c, int32_t(0)), g.Put(scene.level_manager + 0x378, g.Id("None"));  // between two maps
    api->sample(m, &host);
    CHECK(ints["ot1.playing"] && texts["ot1.page"].starts_with("module:ot1:page:map"));
    g.Put(scene.level_manager + 0x36c, int32_t(94)), g.Put(scene.level_manager + 0x378, g.Id("MainTitle"));  // back to the title
    api->sample(m, &host);
    CHECK(!ints["ot1.playing"] && texts["ot1.page"].starts_with("module:ot1:page:wait"));
    g.Put(scene.level_manager + 0x36c, int32_t(0)), g.Put(scene.level_manager + 0x378, g.Id("None"));
    api->sample(m, &host);
    CHECK(!ints["ot1.playing"]);
    g.Put(scene.level_manager + 0x36c, int32_t(94));
    if (rom) CHECK(draw("wait"));
    else CHECK(!ext->load_image(m, &host, texts["ot1.page"].c_str(), &pic, sink));
    CHECK(!ext->load_image(m, &host, "module:other", &pic, sink));
    g.Put(scene.level_manager + 0x378, g.Id("T_Cliff_L_A"));
    api->sample(m, &host);
    CHECK(ints["ot1.playing"] == 1 && texts["ot1.page"].rfind("module:ot1:page:journey", 0) == 0);

    if (rom) {
        ot1::GameFiles files;
        std::string err;
        const ot1::RomRead read = [](const char* p, uint64_t o, void* d, size_t n) { return ReadRomfs(nullptr, p, o, d, n); };
        CHECK(files.Open(read, err));
        ot1::Data data;
        if (!data.Load(files, "EN", err)) std::printf("%s\n", err.c_str());
        CHECK(err.empty());
        CHECK(data.characters.size() == 8 && data.jobs.size() == 12 && data.grow.size() == 99 && data.support_bonus.size() == 7);
        const auto* enemy = data.EnemyOf(56);
        CHECK(enemy && !enemy->name.empty() && !enemy->texture.empty());
        for (const auto& [row, text] : data.ability_details) CHECK(text.find("\xE2\x91\xB3") == std::string::npos && text.find("()") == std::string::npos);
        CHECK(data.Text("BT_ABI_DETAIL_001").find(" (") == std::string::npos && data.Text("BT_ABI_DETAIL_033").find(" leaves ") != std::string::npos);
        CHECK(data.ability_names.contains("NORMAL_ATTACK_1") && data.ability_names.contains("Escape") && data.ability_names.find("Escape") == data.ability_names.find("ESCAPE"));  // (as a running game spells it)
        ot1::Member t;
        t.character = 6, t.level = 1, t.gear.fill(-1);
        CHECK(data.Maximum(t, 0) == 250 && data.Maximum(t, 1) == 40);  // (a real save's numbers)
        for (const auto& b : data.support_bonus) t.supports.push_back(b.first);
        CHECK(data.Maximum(t, 0) == 750 && data.Maximum(t, 1) == 90);
        // the attributes with every support skill that raises one, then with the one that swaps the two attacks
        CHECK(data.Maximum(t, 4) > 50 && data.Maximum(t, 5) > 50 && data.Maximum(t, 6) > 50 && data.Maximum(t, 10) > 50 && data.Maximum(t, 11) > 50);
        t.supports.clear();
        const int physical = data.Maximum(t, 4), elemental = data.Maximum(t, 6);
        CHECK(data.swap_skill > 0 && physical != elemental);
        t.supports.push_back(data.swap_skill);
        CHECK(data.Maximum(t, 4) == elemental && data.Maximum(t, 6) == physical && data.Maximum(t, 0) == 250);
        t.supports.clear();
        for (const auto& [id, job] : data.jobs) {
            CHECK(job.skills.size() == 8 && job.price.size() == 8 && job.NextPrice(0xff) == 0 && job.NextPrice(0x3) > 0);
            for (const auto& skill : job.skills) CHECK(!skill.name.empty() && !skill.detail.empty() && skill.last == (&skill == &job.skills.back()));
        }
        CHECK(data.ability_rows.size() >= 48);
        for (const auto& [id, item] : data.items)
            if (item.pocket != ot1::Pocket::None && !item.name.empty()) CHECK(!data.Icon(item.icon).empty() && files.Has("UI/" + data.Icon(item.icon) + ".uasset"));
        for (const auto& [id, who] : data.characters) CHECK(!data.Icon(who.symbol).empty());
        for (const auto& [id, p] : data.places) CHECK(p.kind == ot1::PlaceKind::Other || p.level_name == "MainTitle" || p.level_name.rfind("E_", 0) == 0 || !p.name.empty());
        // true black unless the player picks the texture
        const auto lit = [&] {  // pixels of the empty strip between the cards and the background's row that are not black
            size_t n = 0;
            for (size_t y = 712; y < 880; ++y) for (size_t x = 0; x < pic.w; ++x) for (size_t k = 0; k < 3; ++k) n += pic.px[(y * pic.w + x) * 4 + k] != 0;
            return n;
        };
        CHECK(draw("journey1") && lit() == 0);
        const std::string black_key = texts["ot1.page"];
        textured = 1;
        CHECK(draw("journey1-textured") && lit() > 1000 && texts["ot1.page"] != black_key);
        CHECK(!ext->load_image(m, &host, black_key.c_str(), &pic, sink));
        textured = 0;
        CHECK(draw("journey1") && lit() == 0 && texts["ot1.page"] == black_key);
        // every map of the game, for a party that has everyone: with no flag set, then with every one
        ot1::Areas areas;
        if (!areas.Load(files, data, err)) std::printf("%s\n", err.c_str());
        CHECK(err.empty() && areas.count() > 150);
        ot1::GameState all;
        for (int i = 0; i < 4; ++i) all.party[size_t(i)] = i;
        for (int i = 0; i < 8; ++i) all.members.emplace_back(), all.members.back().index = i, all.members.back().character = i + 1, all.members.back().level = 6 * i + 1;
        size_t stores = 0, folk = 0, most = 0, acts[int(ot1::Act::Count)]{};
        for (const bool late : {false, true}) for (const bool second : {false, true}) for (const auto& [id, place] : data.places) {
            for (int i = 0; i < 4; ++i) all.party[size_t(i)] = i + (second ? 4 : 0);
            all.level = id, all.level_name = place.level_name;
            ot1::World w;
            w.level = id, w.flags.assign(2048, late ? -1 : 0), w.standing.assign(30, 25), w.progress = late ? 99 : 0;
            CHECK(!areas.At(data, all, ot1::World{}).known);
            const ot1::Area a = areas.At(data, all, w);
            CHECK(a.known && a == areas.At(data, all, w) && a.Hash() == areas.At(data, all, w).Hash() && a.Chests(true) == 0);
            CHECK(a.objective.empty() == !late || late);
            for (const auto& b : a.boxes) CHECK(b.item < 0 ? b.count > 0 : data.ItemOf(b.item) != nullptr);
            for (const auto& store : a.stores) {
                CHECK(!store.name.empty() && (store.trade < ot1::Trade::Inn || store.goods.empty()));
                for (const auto& [item, price] : store.goods) CHECK(price > 0 && !data.ItemOf(item)->name.empty() && store.goods.size() <= 22);
            }
            for (const auto& p : a.people) {
                CHECK(p.actions.size() <= 4 && p.carries.size() <= 5);
                for (const auto& x : p.actions) CHECK(x.low >= 0 && x.low <= x.high && x.high <= 100 && !data.Text(ot1::kActLabels[int(x.act)]).empty()), ++acts[int(x.act)];
                for (const auto& c : p.carries) CHECK(data.ItemOf(c.item) && (!c.steal || c.chance == -1 || c.chance >= 3));
            }
            stores += a.stores.size(), folk += a.people.size(), most = std::max(most, a.people.size());
        }
        CHECK(stores > 200 && folk > 500 && most > 20);
        for (const size_t n : acts) CHECK(n > 100);
        for (int i = 0; i < int(ot1::Act::Count); ++i) CHECK(!data.Icon(ot1::kActIcons[i]).empty() && files.Has("UI/" + data.Icon(ot1::kActIcons[i]) + ".uasset"));
        // Journey's second view, in the first town
        CHECK(!ext->on_action(m, "area_row", 0) && ext->on_action(m, "journey", 1) && !ext->on_action(m, "traveler", 0) && !ext->on_action(m, "journey", 2));
        for (int i = 0; i < 11; ++i) api->sample(m, &host);
        CHECK(texts["ot1.page"].starts_with("module:ot1:page:area") && ints["ot1.journey_tab"] && !ints["ot1.journey"] && ints["ot1.area"]);
        const std::string idle = texts["ot1.page"];
        scene.Flag(g, 5484);  // a step of the story played here
        for (int i = 0; i < 11; ++i) api->sample(m, &host);
        CHECK(texts["ot1.page"] != idle && draw("area1"));
        const auto unopened = pic.px;
        const std::string first_key = texts["ot1.page"];
        g.Put(scene.boxes + 1, uint8_t(1));  // the other chest
        for (int i = 0; i < 11; ++i) api->sample(m, &host);
        CHECK(texts["ot1.page"] != first_key && draw("area1-opened") && pic.px != unopened);
        g.Put(scene.boxes + 1, uint8_t(0));
        CHECK(ext->on_action(m, "area_row", 1) && draw("area1-store") && ext->on_action(m, "area_row", 4) && draw("area1-person"));
        contents = 1;
        CHECK(draw("area1-person-contents") && ext->on_action(m, "area_row", 0));
        for (int i = 0; i < 11; ++i) api->sample(m, &host);
        CHECK(draw("area1-contents"));
        // the way to the chests: the page stays still, and only the arrows change while the player walks
        const auto finder = [&](const char* name) {  // every picture of it, and a list of where they go, for tools that put them together
            if (!draw(name)) return false;
            std::FILE* f = out.empty() ? nullptr : std::fopen((out + "/" + name + ".finder").c_str(), "w");
            const auto show = [&](const std::string& key, int x, int y, uint32_t w, uint32_t h) {
                std::string file = key.substr(key.find("ot1:") + 4);
                std::replace(file.begin(), file.end(), ':', '_');
                if (!ext->load_image(m, &host, key.c_str(), &pic, sink) || pic.w != w || pic.h != h) return false;
                if (f) Save(out + "/" + file + ".pam", int(w), int(h), pic.px.data()), std::fprintf(f, "%d %d %s\n", x, y, file.c_str());
                return true;
            };
            bool good = true;
            for (int i = 0; i < ot1::kBoxMost; ++i) {
                const std::string n = std::to_string(i);
                if (ints["ot1.tall" + n] || ints["ot1.low" + n]) good &= show(texts["ot1.way" + n + ".src"], 954, ot1::kBoxY + int(ints["ot1.way" + n + ".y"]), ot1::kWayW, ot1::kWayH);
                const std::string mark = "ot1.mark" + n;
                if (ints["ot1.finding"] && !texts[mark + ".src"].empty())
                    good &= std::hypot(double(ints[mark + ".x"]), double(ints[mark + ".y"])) <= ot1::kRadarR && show(texts[mark + ".src"], ot1::kRadarX - ot1::kMark / 2 + int(ints[mark + ".x"]), ot1::kRadarY - ot1::kMark / 2 + int(ints[mark + ".y"]), ot1::kMark, ot1::kMark);
            }
            if (ints["ot1.far_key"]) good &= show(texts["ot1.far"], 980, 480, ot1::kFarW, ot1::kFarH);
            if (f) std::fclose(f);
            return good;
        };
        const auto rows = [&] { int n = 0; for (int i = 0; i < ot1::kBoxMost; ++i) n += int(ints["ot1.tall" + std::to_string(i)] + ints["ot1.low" + std::to_string(i)]); return n; };
        g.Put(scene.boxes + 2, uint8_t(0));
        for (int i = 0; i < 11; ++i) api->sample(m, &host);
        scene.Stand(g, -900, -400, -600);
        CHECK(finder("find-list") && rows() == 2 && !ints["ot1.finding"] && texts["ot1.way0.src"] == "module:ot1:way:1:6:9:0:0" && texts["ot1.way1.src"].ends_with(":1:2"));
        const std::string still = texts["ot1.page"], first_way = texts["ot1.way0.src"];
        scene.Stand(g, -900, 700, -600);
        CHECK(finder("find-list-2") && texts["ot1.page"] == still && texts["ot1.way0.src"] != first_way);
        CHECK(!ext->on_action(m, "find", 2) && !ext->on_action(m, "find_close", 0) && ext->on_action(m, "find", 0) && !ext->on_action(m, "find", 1));
        CHECK(finder("find-radar") && ints["ot1.finding"] && ints["ot1.far_key"] && !rows() && texts["ot1.page"] != still);
        CHECK(texts["ot1.mark1.src"] == "module:ot1:mark:1:0:1:-1" && ints["ot1.mark1.x"] < 0 && ints["ot1.mark1.y"] > 0 && texts["ot1.mark0.src"] == "module:ot1:mark:0:0:0:-1");  // the one looked for comes last
        const std::string radar = texts["ot1.page"];
        scene.Stand(g, -1560, 110, -600);
        CHECK(finder("find-here") && texts["ot1.page"] == radar && ints["ot1.mark1.x"] == 0);
        g.Put(scene.control + 0x370, uint64_t(0));  // a scene without the character
        CHECK(finder("find-lost") && ints["ot1.far_key"] && texts["ot1.mark1.src"].empty() && texts["ot1.far"].ends_with(":-1:0:0:0"));
        g.Put(scene.control + 0x370, e.g.Get<uint64_t>(scene.players) ? body : 0);
        g.Put(scene.boxes + 1, uint8_t(1));  // found
        for (int i = 0; i < 11; ++i) api->sample(m, &host);
        CHECK(finder("find-opened") && ints["ot1.finding"] && !ints["ot1.far_key"] && texts["ot1.page"] != radar);
        CHECK(ext->on_action(m, "find_close", 0) && finder("find-list-3") && rows() == 1 && !ext->on_action(m, "find", 0) && ext->on_action(m, "find", 1));
        contents = 0;  // hidden again: nothing of it is told
        CHECK(finder("find-off") && !rows() && !ints["ot1.finding"] && !ext->on_action(m, "find", 0));
        contents = 1;
        api->sample(m, &host);
        CHECK(!ints["ot1.finding"]);
        g.Put(scene.boxes + 1, uint8_t(0)), g.Put(scene.boxes + 2, uint8_t(1));
        for (int i = 0; i < 11; ++i) api->sample(m, &host);
        // the reputation is lost: everyone refuses
        g.Put(scene.towns + 4 * 22, int32_t(0));
        for (int i = 0; i < 11; ++i) api->sample(m, &host);
        CHECK(ext->on_action(m, "area_row", 4) && draw("area1-refused"));
        g.Put(scene.towns + 4 * 22, int32_t(25));
        contents = 0;
        // away and back while the view is closed: it is worked out again
        for (int i = 0; i < 11; ++i) api->sample(m, &host);
        const std::string here = texts["ot1.page"];
        CHECK(ext->on_action(m, "area_row", 0) && ext->on_action(m, "journey", 0) && !ext->on_action(m, "area_row", 0));
        for (const int away : {60, 94}) {
            g.Put(scene.level_manager + 0x36c, int32_t(away)), g.Put(scene.level_manager + 0x378, g.Id(away == 60 ? "D_River_1_1" : "T_Cliff_L_A"));
            api->sample(m, &host);
        }
        CHECK(ext->on_action(m, "journey", 1));
        for (int i = 0; i < 11; ++i) api->sample(m, &host);
        CHECK(ints["ot1.area"] && texts["ot1.page"].substr(texts["ot1.page"].rfind(':')) == here.substr(here.rfind(':')));
        CHECK(ext->on_action(m, "journey", 0));
        // the stories, for everyone at every point of theirs: nothing that has not happened is ever there
        ot1::Tales tales;
        if (!tales.Load(files, data, err)) std::printf("%s\n", err.c_str());
        CHECK(err.empty());
        for (int i = 0; i < 4; ++i) all.party[size_t(i)] = i;
        all.reserve = {4, 5, 6, 7};
        ot1::Journal j;
        const std::pair<int, std::string> nobody{0, ""};
        CHECK(!tales.At(all, j, nobody).known);
        j.events.assign(1024, -1), j.sides.assign(8, std::vector<std::pair<int, int>>(100)), j.progress = 0;
        size_t before_steps = 0, longest = 0;
        for (int at = 0; at <= 4000; at += 5) {
            for (auto& who : all.members) who.story = at;
            const ot1::Story story = tales.At(all, j, nobody);
            CHECK(story.known && story.tales.size() == 8 && story.sides.empty());
            size_t n = 0;
            for (const auto& t : story.tales) {
                CHECK(t.joined && t.chapter == at / 1000 + 1 && t.under_way == (at % 1000 != 0) && t.Reached() <= std::min(4, (at + 990) / 1000));
                CHECK(at < 4000 || t.percent == 100);
                if (at < 4000 && at % 1000 == 0) CHECK(!t.town.empty() && t.advised >= 5 && t.advised <= 45);
                else CHECK(t.town.empty() && !t.advised);
                for (const auto& chapter : t.steps) {
                    longest = std::max(longest, chapter.size());
                    for (const auto& step : chapter) ++n, CHECK(!step.title.empty() && !step.detail.empty() && step.detail.find_first_of("<{\\") == std::string::npos);
                }
            }
            CHECK(n >= before_steps);
            before_steps = n;
        }
        CHECK(before_steps > 400 && longest > size_t(ot1::kStepRows));
        j.events.assign(1024, 0);  // the events decide too
        CHECK(tales.At(all, j, nobody).tales[0].Reached() == 0);
        // the side stories: none, under way, done with each ending
        size_t known_sides = 0;
        for (const int state : {1, 2, 3}) for (const int ending : {0, 1, 2, 9}) {
            for (auto& region : j.sides) for (auto& x : region) x = {state, ending};
            const ot1::Story story = tales.At(all, j, nobody);
            known_sides = story.sides.size();
            CHECK(known_sides > 100 && story.Done() == (state > 1 ? int(known_sides) : 0) && story.Hash() == tales.At(all, j, nobody).Hash());
            for (const auto& x : story.sides) {
                CHECK(!x.title.empty() && !x.detail.empty() && !x.region.empty() && x.done == (state > 1) && (x.done || (x.result.empty() && !x.money && x.items.empty())));
                if (x.done) CHECK(!x.result.empty());
                for (const auto& [item, count] : x.items) CHECK(count > 0 && data.ItemOf(item));
            }
        }
        // in the module: one traveler in the first chapter, everyone else not met yet
        CHECK(!ext->on_action(m, "tale", 0) && ext->on_action(m, "tab", ot1::kTales) && draw("tales1"));
        CHECK(ints["ot1.tales_tab"] && ints["ot1.tales"] && !ints["ot1.tale_pages"] && !ints["ot1.sides"] && !ints["ot1.party"] && !ints["ot1.journey_tab"]);
        CHECK(texts["ot1.page"].starts_with("module:ot1:page:tales"));
        CHECK(ext->on_action(m, "step", 0) && !ext->on_action(m, "step", 4) && !ext->on_action(m, "chapter", 1) && !ext->on_action(m, "step_page", 1) && !ext->on_action(m, "side", 0));
        const std::string told_key = texts["ot1.page"];
        CHECK(draw("tales1-first") && texts["ot1.page"] != told_key);
        CHECK(ext->on_action(m, "tale", 3) && draw("tales1-not-met") && ints["ot1.meet_key"] && !ext->on_action(m, "step", 0) && !ext->on_action(m, "tale", 8));
        const auto unmet = pic.px;
        meet = 1;
        CHECK(draw("tales1-where") && pic.px != unmet && ints["ot1.meet_key"]);
        meet = 0;
        CHECK(draw("tales1-not-met") && pic.px == unmet);
        CHECK(ext->on_action(m, "tales_view", 1) && !ext->on_action(m, "step", 0) && draw("tales1-no-sides") && ints["ot1.sides"] && !ints["ot1.tales"]);
        CHECK(ext->on_action(m, "tales_view", 0) && ext->on_action(m, "tab", ot1::kJourney));
        // the world map: every place, then only what the game's own map would show
        ot1::Atlas atlas;
        if (!atlas.Load(files, data, err)) std::printf("%s\n", err.c_str());
        CHECK(err.empty() && atlas.sites().size() == 147);
        size_t goals = 0;
        for (const auto& x : atlas.sites()) {
            CHECK(!x.region.empty() && !x.levels.empty() && files.Has("UI/" + data.Icon(x.icon) + ".uasset"));
            for (int level : x.levels) CHECK(atlas.SiteOf(level) == &x - atlas.sites().data() && data.PlaceOf(level));
            goals += x.goal.size();
        }
        CHECK(goals > 40);
        for (const auto& [id, p] : data.places) CHECK(p.level_name == "MainTitle" || p.level_name.rfind("E_", 0) == 0 || atlas.SiteOf(id) >= 0);
        CHECK(atlas.At(0, ot1::Journal{}, ot1::Story{}).empty());
        ot1::Journal seen;
        seen.flags.assign(2048, 0), seen.visited.assign(7, 0);
        std::vector<ot1::Spot> spots = atlas.At(94, seen, ot1::Story{});
        CHECK(spots.size() == 1 && spots[0].here && spots[0].visited && !spots[0].goal);
        for (const auto& x : atlas.sites()) for (const auto& [from, to] : x.goal) {  // the story leads to a place until it has been there
            seen.flags.assign(2048, 0), seen.flags[size_t(from) / 32] |= int(1u << (from % 32));
            const auto leads = atlas.At(94, seen, ot1::Story{});
            CHECK(std::any_of(leads.begin(), leads.end(), [&](const auto& y) { return y.goal && atlas.sites()[size_t(y.site)].row == x.row && (y.here || !y.visited); }));
            if (to <= 0 || to == from) continue;
            seen.flags[size_t(to) / 32] |= int(1u << (to % 32));
            const auto after = atlas.At(94, seen, ot1::Story{});
            CHECK(std::none_of(after.begin(), after.end(), [&](const auto& y) { return y.goal && y.site == &x - atlas.sites().data() && x.goal.size() == 1; }));
        }
        seen.flags.assign(2048, 0), seen.visited.assign(7, -1);
        for (auto& who : all.members) who.story = 0;
        j.events.assign(1024, -1);
        for (auto& region : j.sides) for (auto& x : region) x = {1, 0};
        spots = atlas.At(94, seen, tales.At(all, j, nobody));
        size_t starts = 0, under_way = 0, most_stores = 0, most_sides = 0;
        for (const auto& x : spots) starts += x.starts.size(), under_way += x.sides.size(), most_sides = std::max(most_sides, x.sides.size());
        CHECK(spots.size() == 147 && spots.back().here && starts == 8 && under_way > 100);
        for (const auto& x : spots) {
            ot1::SpotFacts facts;
            for (int level : atlas.sites()[size_t(x.site)].levels) {
                all.level = level, all.level_name = data.PlaceOf(level)->level_name;
                ot1::World w;
                w.level = level, w.flags.assign(2048, -1), w.standing.assign(30, 25), w.progress = 99;
                facts.Add(areas.At(data, all, w));
            }
            CHECK(facts.known && facts.opened == 0 && ot1::CardHeight(x, facts) <= ot1::kCardH);
            most_stores = std::max(most_stores, facts.stores.size());
        }
        std::printf("  map: %zu places, %zu goals, at most %zu stores and %zu side stories at one place\n", spots.size(), goals, most_stores, most_sides);
        ot1::PinLook look, same;
        look.icon = "map_icon_town_01", look.kind = ot1::PlaceKind::Town, look.goal = look.side = true, look.who[1] = 8;
        CHECK(ot1::PinLook::Parse(look.Key(), same) && same.Key() == look.Key() && !ot1::PinLook::Parse("x:1", same) && !ot1::PinLook::Parse("", same));
        // in the module
        const auto picture = [&](const std::string& key, const char* name) {
            const bool ok = ext->load_image(m, &host, key.c_str(), &pic, sink);
            if (ok && std::getenv("OT1_OUT")) Save(std::string(std::getenv("OT1_OUT")) + "/" + name + ".pam", int(pic.w), int(pic.h), pic.px.data());
            return ok;
        };
        const auto slot = [&](const char* row) {
            int n = 0;
            for (const auto& [k, v] : ints) n += k.starts_with("ot1.pin") && k.ends_with(".x");
            for (int i = 0; i < n; ++i) for (const auto& x : atlas.sites())
                if (x.row == row && ints["ot1.pin" + std::to_string(i) + ".x"] == x.x && ints["ot1.pin" + std::to_string(i) + ".y"] == x.y) return i;
            return -1;
        };
        const auto map_draw = [&](const char* name) {  // the page, and a list of its pins with their pictures, for tools that put them together
            api->sample(m, &host), api->sample(m, &host);
            if (!draw(name)) return false;
            std::FILE* f = std::getenv("OT1_OUT") ? std::fopen((std::string(std::getenv("OT1_OUT")) + "/" + name + ".pins").c_str(), "w") : nullptr;
            for (int i = 0; ints.contains("ot1.pin" + std::to_string(i) + ".x"); ++i) {
                const std::string p = "ot1.pin" + std::to_string(i), key = texts[p + ".src"];
                std::string file = key.substr(key.rfind("pin:"));
                std::replace(file.begin(), file.end(), ':', '_');
                if (!picture(key, file.c_str()) || pic.w != uint32_t(ot1::kPin)) return false;
                if (f) std::fprintf(f, "%d %d %s\n", int(ints[p + ".x"]), int(ints[p + ".y"]), file.c_str());
            }
            for (int i = 0; ints.contains("ot1.town" + std::to_string(i) + ".x"); ++i) {
                const std::string p = "ot1.town" + std::to_string(i), key = texts[p + ".src"], file = "name_" + key.substr(key.rfind(':') + 1);
                if (!picture(key, file.c_str()) || pic.w != 2 * uint32_t(ot1::kPin)) return false;
                if (f) std::fprintf(f, "%d %d %s\n", int(ints[p + ".x"]), int(ints[p + ".y"]), file.c_str());
            }
            if (f) std::fprintf(f, "near %d %d %d %d\n", int(ints["ot1.near.x0"]), int(ints["ot1.near.y0"]), int(ints["ot1.near.x1"]), int(ints["ot1.near.y1"])), std::fclose(f);
            return true;
        };
        const auto forget = [&] { std::erase_if(ints, [](const auto& x) { return x.first.starts_with("ot1.pin") || x.first.starts_with("ot1.town"); }); };
        CHECK(!ext->on_action(m, "place", 0) && ext->on_action(m, "tab", ot1::kMap) && map_draw("map1"));
        CHECK(texts["ot1.page"].starts_with("module:ot1:page:map") && ints["ot1.map"] && !ints["ot1.card_left"] && !ints["ot1.card_right"] && !ints["ot1.journey_tab"]);
        CHECK(slot("eMAP_T_Cliff_L") >= 0 && ints["ot1.near.x1"] - ints["ot1.near.x0"] == 880);
        CHECK(picture("module:ot1:land", "land") && pic.w == ot1::kLandSpanX && !picture("module:ot1:land2", "none") && !picture("module:ot1:pin:x", "none") && !picture("module:ot1:name:147", "none") && !picture("module:ot1:name:x", "none") && !picture("module:ot1:card:1:0", "none"));
        CHECK(!ext->on_action(m, "place", 147) && !ext->on_action(m, "place", -1) && ext->on_action(m, "place", slot("eMAP_T_Cliff_L")));
        api->sample(m, &host), api->sample(m, &host);
        CHECK(ints["ot1.card_right"] && !ints["ot1.card_left"] && ints["ot1.card_right0"] && !ints["ot1.card_left0"] && picture(texts["ot1.card"], "card1-here"));
        CHECK(ext->on_action(m, "place", slot("eMAP_T_Cliff_L")));  // a second tap closes it
        api->sample(m, &host);
        CHECK(!ints["ot1.card_right"] && !ints["ot1.card_right0"] && !picture(texts["ot1.card"], "none"));
        CHECK(ext->on_action(m, "tab", ot1::kJourney));
        api->sample(m, &host);
        CHECK(!ints["ot1.map"]);
        forget();
        // the Party page: one traveler with the first job, then every view
        CHECK(!ext->on_action(m, "view", 1) && !ext->on_action(m, "traveler", 1) && ext->on_action(m, "traveler", 0));
        const uint64_t alone = scene.member_data + Scene::kMember * 5;
        SetMember(g, scene, 5, 5, 65, 356, 43, -1, 54);
        g.Put(alone + 20, int32_t(1));
        const int32_t worn[ot1::kSlots] = {1031, -1, 1229, -1, -1, -1, 1618, 1735, 1849, 1943, -1};
        for (int k = 0; k < ot1::kSlots; ++k) g.Put(alone + 0x40 + 4 * uint64_t(k), worn[k]);
        g.Put(scene.learned[5][1], uint8_t(1)), g.Put(scene.learned[5][1] + 1, uint8_t(1));
        api->sample(m, &host);
        CHECK(texts["ot1.page"].starts_with("module:ot1:page:party") && ints["ot1.party"] && !ints["ot1.journey"]);
        CHECK(ints["ot1.gear_tall"] && !ints["ot1.gear_short"] && !ints["ot1.skills"] && !ints["ot1.items"]);
        CHECK(draw("party-gear1"));
        CHECK(!ext->on_action(m, "gear", 7) && ext->on_action(m, "gear", 6) && draw("party-gear1-empty"));
        CHECK(!ext->on_action(m, "skill", 0) && !ext->on_action(m, "traveler", 2) && ext->on_action(m, "traveler", 1));
        CHECK(ext->on_action(m, "view", ot1::kSkills) && !ext->on_action(m, "skill", 8) && ext->on_action(m, "skill", 7));
        CHECK(draw("party-skills1") && ints["ot1.skills"] && !ints["ot1.gear_tall"]);
        CHECK(ext->on_action(m, "view", ot1::kItems) && draw("party-items-none") && !ext->on_action(m, "item", 0));
        // a full party and tavern in a dungeon
        for (int i = 0; i < 4; ++i) g.Put(scene.main_ids + 4 * uint64_t(i), int32_t(i)), g.Put(scene.sub_ids + 4 * uint64_t(i), int32_t(i + 4));
        SetMember(g, scene, 0, 32, 60000, 2210, 88, 7, 840), SetMember(g, scene, 1, 31, 56000, 412, 136, -1, 1204), SetMember(g, scene, 2, 31, 56100, 1480, 236, 9, 96), SetMember(g, scene, 3, 99, 9000000, 4100, 301, 5, 12000);
        for (int i = 4; i < 8; ++i) SetMember(g, scene, i, 18 + i, 9000, 300 * i - 900, 90, -1, 10);
        g.Put(scene.level_manager + 0x36c, int32_t(60)), g.Put(scene.level_manager + 0x378, g.Id("D_River_1_1"));
        CHECK(draw("party-items8") && ext->on_action(m, "tab", ot1::kJourney));
        CHECK(draw("journey8"));
        // Tales with everyone, each at another point, and more side stories than fit on a page
        for (int i = 0; i < 1024; ++i) g.Put(scene.events + 4 * uint64_t(i), int32_t(-1));
        const int32_t points[8] = {4000, 2000, 3050, 1000, 1040, 2120, 4000, 3600};
        for (int i = 0; i < 8; ++i) g.Put(scene.member_data + Scene::kMember * uint64_t(i) + 0xe0, points[i]);
        for (int r = 0; r < 8; ++r) scene.Side(g, r, 0, 2, 1), scene.Side(g, r, 1, 1, 0), scene.Side(g, r, 2, 2, 2), scene.Side(g, r, 6, 1, 0);
        g.Put(scene.orders, int32_t(7)), g.Put(scene.orders + 4, int32_t(1));
        const auto wait = [&] { for (int i = 0; i < 21; ++i) api->sample(m, &host); };
        CHECK(ext->on_action(m, "tab", ot1::kTales));
        wait();
        CHECK(draw("tales8") && ext->on_action(m, "tale", 1) && draw("tales8-next") && ext->on_action(m, "chapter", 0));
        wait();
        CHECK(ints["ot1.tale_pages"] && !ext->on_action(m, "step_page", 1) && ext->on_action(m, "step_page", -1) && ext->on_action(m, "step", 17) && draw("tales8-pages"));
        for (int i = 0; i < 8; ++i) CHECK(ext->on_action(m, "tale", i) && draw(("tales8-" + std::to_string(i)).c_str()));
        CHECK(ext->on_action(m, "tales_view", 1) && draw("sides8") && ints["ot1.side_pages"]);
        for (int i = 0; i < 11; ++i) CHECK(ext->on_action(m, "side", i) && draw(("sides8-" + std::to_string(i)).c_str()));
        CHECK(!ext->on_action(m, "side_page", -1));
        int leaves = 1;
        while (ext->on_action(m, "side_page", 1)) ++leaves;
        CHECK(leaves >= 2 && leaves <= 3 && ext->on_action(m, "side", 3) && !ext->on_action(m, "side", 11) && draw("sides8-last"));
        CHECK(ext->on_action(m, "tales_view", 0) && ext->on_action(m, "tab", ot1::kJourney));
        // the map with everyone, half of the land visited and side stories under way
        for (int i = 0; i < 7; ++i) g.Put(scene.visited + 4 * uint64_t(i), int32_t(i < 4 ? -1 : 0x0f0f0f0f));
        CHECK(ext->on_action(m, "tab", ot1::kMap));
        wait();
        CHECK(map_draw("map8") && ints["ot1.map"]);
        int cards = 0;
        for (int i = 0; ints.contains("ot1.pin" + std::to_string(i) + ".x"); ++i) {
            CHECK(ext->on_action(m, "place", i));
            api->sample(m, &host), api->sample(m, &host);
            CHECK(ints["ot1.card_right"] && picture(texts["ot1.card"], ("card8-" + std::to_string(i)).c_str()) && pic.w == uint32_t(ot1::kCardW));
            ++cards;
        }
        CHECK(cards > 90 && map_draw("map8-picked") && ext->on_action(m, "place_close", 0));
        api->sample(m, &host);
        CHECK(!ints["ot1.card_right"] && ext->on_action(m, "tab", ot1::kJourney));
        // the area with a full party: a dungeon, then the town with the most people
        CHECK(ext->on_action(m, "journey", 1));
        for (int i = 0; i < 11; ++i) api->sample(m, &host);
        CHECK(draw("area8-dungeon"));
        for (const auto& [id, place] : data.places) if (place.level_name == "T_Desert_S_A") g.Put(scene.level_manager + 0x36c, int32_t(id));
        g.Put(scene.level_manager + 0x378, g.Id("T_Desert_S_A"));
        contents = 1;
        api->sample(m, &host), api->sample(m, &host);
        // every map's chests have a place, are told apart by their numbers and fit the list
        CHECK(finder("find-town") && rows() >= 3);
        {
            size_t boxes = 0, longest = 0;
            for (const auto& [id, place] : data.places) {
                all.level = id, all.level_name = place.level_name;
                ot1::World w;
                w.level = id, w.flags.assign(2048, -1), w.standing.assign(30, 25), w.progress = 99;
                const ot1::Area a = areas.At(data, all, w);
                std::set<int> numbers;
                for (const auto& b : a.boxes) CHECK((b.x != 0 || b.y != 0) && numbers.insert(b.number).second && a.BoxOf(b.number) == &b);
                boxes += a.boxes.size(), longest = std::max(longest, a.boxes.size());
            }
            CHECK(boxes > 600 && longest > size_t(ot1::kBoxTallMost) && longest <= size_t(ot1::kBoxMost));
        }
        const int32_t town_id = e.g.Get<int32_t>(scene.level_manager + 0x36c);
        for (const auto& [id, place] : data.places) if (place.level_name == "D_River_3_2") g.Put(scene.level_manager + 0x36c, int32_t(id));
        g.Put(scene.level_manager + 0x378, g.Id("D_River_3_2"));
        api->sample(m, &host), api->sample(m, &host);
        CHECK(finder("find-most") && rows() > ot1::kBoxTallMost && ints["ot1.low0"] && !ints["ot1.tall0"] && ext->on_action(m, "find", 3) && finder("find-most-radar") && ext->on_action(m, "find_close", 0));
        g.Put(scene.level_manager + 0x36c, town_id), g.Put(scene.level_manager + 0x378, g.Id("T_Desert_S_A"));
        api->sample(m, &host), api->sample(m, &host);
        CHECK(draw("area8-town") && ints["ot1.area_pages"] && !ext->on_action(m, "area_page", -1));
        CHECK(ext->on_action(m, "area_row", 1) && draw("area8-store") && ext->on_action(m, "area_row", 8) && draw("area8-person"));
        int turned = 0;
        while (ext->on_action(m, "area_page", 1)) ++turned;
        CHECK(turned >= 1 && draw("area8-last"));
        contents = 0;
        g.Put(scene.level_manager + 0x36c, int32_t(60)), g.Put(scene.level_manager + 0x378, g.Id("D_River_1_1"));
        CHECK(ext->on_action(m, "journey", 0));
        api->sample(m, &host);
        // eight travelers, two jobs, support skills, a full bag
        std::vector<int> ids;
        for (const auto& [id, item] : data.items) if (item.pocket != ot1::Pocket::None && !item.name.empty()) ids.push_back(id);
        std::sort(ids.begin(), ids.end());
        CHECK(ids.size() > 500 && ids.size() <= 2000);
        for (size_t i = 0; i < ids.size(); ++i) scene.Hold(g, i, ids[i], int(1 + i * 7 % 99));
        const uint64_t hero = scene.member_data;
        g.Put(hero + 20, int32_t(2)), g.Put(hero + 24, int32_t(8));
        for (int k = 0; k < 8; ++k) g.Put(scene.learned[0][2] + uint64_t(k), uint8_t(1)), g.Put(scene.learned[0][8] + uint64_t(k), uint8_t(k < 3));
        int k = 0;
        for (const auto& b : data.support_bonus) if (k < 3) g.Put(scene.supports[0] + 4 * uint64_t(k++), int32_t(b.first));
        const auto best = [&](const char* icon) {  // the one with the longest text
            int id = -1;
            for (int i : ids) if (data.items[i].icon == icon && (id < 0 || data.items[i].detail.size() > data.items[id].detail.size())) id = i;
            return int32_t(id);
        };
        const char* const icons[ot1::kSlots] = {"sword", "lance", "dagger", "axe", "bow", "rod", "shield", "head", "body", "acce", "acce"};
        for (int i = 0; i < 10; ++i) g.Put(hero + 0x40 + 4 * uint64_t(i), best((std::string("eqp_part_icon_") + icons[i]).c_str()));
        api->sample(m, &host);
        CHECK(ext->on_action(m, "traveler", 4) && ext->on_action(m, "view", ot1::kGear) && draw("party-gear-tavern"));
        CHECK(ext->on_action(m, "traveler", 0) && draw("party-gear8") && ints["ot1.gear_short"] && !ints["ot1.gear_tall"]);
        CHECK(ext->on_action(m, "gear", 10) && !ext->on_action(m, "gear", 11));
        CHECK(ext->on_action(m, "view", ot1::kSkills) && draw("party-skills8") && ext->on_action(m, "skill", 15) && draw("party-skills8-secret") && ext->on_action(m, "skill", 16) && draw("party-skills8-support"));
        CHECK(ext->on_action(m, "view", ot1::kItems));
        for (int pocket = 0; pocket < ot1::kPockets; ++pocket) {
            CHECK(ext->on_action(m, "pocket", pocket) && !ext->on_action(m, "items", -1) && draw(("party-bag" + std::to_string(pocket)).c_str()));
            int pages = 1;
            while (ext->on_action(m, "items", 1)) ++pages;
            CHECK((pages > 1) == bool(ints["ot1.item_pages"]));
            const size_t all = data.PocketOf([&] { ot1::GameState w; reader.Update(&host, w); return w; }(), ot1::Pocket(pocket)).size();
            CHECK(size_t(pages) == (all + ot1::kItemRows - 1) / ot1::kItemRows);
            const int last = int(all) - (pages - 1) * ot1::kItemRows;
            CHECK(ext->on_action(m, "item", last - 1) && (last == ot1::kItemRows || !ext->on_action(m, "item", last)) && draw(("party-bag-last" + std::to_string(pocket)).c_str()));
        }
        // items by touch: only what heals has the switch, and nothing is asked of the game while that is off
        {
            const auto pick = [&](auto&& is) { for (int id : ids) if (is(data.items[id])) return id; return -1; };
            const int one = pick([](const ot1::Item& i) { return i.heals == ot1::kHealsHp && !i.everyone; }), all = pick([](const ot1::Item& i) { return i.heals == ot1::kHealsSp && i.everyone; }),
                      back = pick([](const ot1::Item& i) { return i.heals & ot1::kRevives; });
            CHECK(one > 0 && all > 0 && back > 0);
            int healing = 0;
            for (int id : ids) healing += data.items[id].heals != 0;
            CHECK(healing == 15);
            kit.Items({{data.items[one].row, one}, {data.items[all].row, all}, {data.items[back].row, back}}, {{"HEALS", 500}});
            for (size_t i = 0; i < ids.size(); ++i) scene.Hold(g, i, ids[i], 0);
            scene.Hold(g, 0, one, 2), scene.Hold(g, 1, all, 1), scene.Hold(g, 2, back, 4);
            const auto sample = [&](int n = 1) { while (n--) api->sample(m, &host); };
            const auto choose = [&](int id) {  // by its row, as a finger would
                sample();
                const auto list = data.PocketOf([&] { ot1::GameState w; reader.Update(&host, w); return w; }(), ot1::Pocket::Items);
                for (size_t i = 0; i < list.size(); ++i) if (list[i].first == id) {
                    CHECK(ext->on_action(m, "pocket", 0));
                    for (size_t page = 0; page < i / ot1::kItemRows; ++page) CHECK(ext->on_action(m, "items", 1));
                    CHECK(ext->on_action(m, "item", int64_t(i % ot1::kItemRows)));
                    sample();
                    return;
                }
                CHECK(false);
            };
            CHECK(ext->on_action(m, "pocket", 0));
            choose(one);
            CHECK(ints["ot1.use_key0"] && !ints["ot1.use_key1"] && !ints["ot1.use0"] && !ext->on_action(m, "use", 0) && draw("use-off"));
            touch = 1;
            CHECK(draw("use-one") && ints["ot1.use0"] && ints["ot1.use3"] && !ext->on_action(m, "use", 4) && !ext->on_action(m, "use", -1));
            // without the helper it says what to do
            CHECK(ext->on_action(m, "use", 1));
            CHECK(draw("use-no-helper") && kit.box[2] == 0);
            // hooked in, but it does not run yet
            mailbox = &kit.box, hook_word = ot1::kHookWord;
            sample();
            CHECK(kit.box[0] == ot1::kMailboxMagic && ext->on_action(m, "use", 1));
            sample();
            CHECK(kit.box[2] == 0);
            kit.Tick();
            const int32_t hurt = 412;
            const uint64_t second = scene.member_data + Scene::kMember;
            kit.does = [&](const std::string& name, const std::vector<uint8_t>& params) {
                if (name == "Menu_ExecAilment") { int32_t who; std::memcpy(&who, &params[68], 4); CHECK(who == 2 || who == -1); if (who == 2) g.Put(second + 12, hurt + 500); }
                if (name == "SubBackpackItem") { uint32_t id; std::memcpy(&id, &params[0], 4); for (int i : {one, all, back}) if (g.Id(data.items[i].row) == id) for (size_t k = 0; k < 3; ++k) if (int32_t(e.g.Get<int32_t>(scene.bag + 16 * k)) == i) scene.Hold(g, k, i, scene.Held(i) - 1); }
            };
            choose(one);
            CHECK(ext->on_action(m, "use", 1) && !ext->on_action(m, "use", 1));  // once
            sample(), kit.Tick(), sample();
            // what it did is told at the top once the game's numbers are there: on every page, and not for long
            const auto quiet = [&] {  // by its part of the page's key
                const std::string& k = texts["ot1.page"];
                size_t at = 0;
                for (int i = 0; i < 9; ++i) at = k.find(':', at) + 1;
                return k.compare(at, 2, "0:") == 0;
            };
            CHECK(scene.Held(one) == 1 && quiet());
            sample();
            CHECK(!quiet() && draw("use-done"));
            const auto top = [&] { return std::vector<uint8_t>(pic.px.begin(), pic.px.begin() + pic.w * 4 * 100); };
            const auto told = top();
            for (int tab : {ot1::kJourney, ot1::kTales, ot1::kMap}) {
                CHECK(ext->on_action(m, "tab", tab));
                sample();
                CHECK(!quiet() && draw(("use-told-" + std::to_string(tab)).c_str()) && top() == told);
            }
            CHECK(ext->on_action(m, "tab", ot1::kParty));
            std::this_thread::sleep_for(std::chrono::milliseconds(5100));
            sample();
            CHECK(quiet() && draw("use-told-over") && top() != told);
            choose(one);
            // the last one: nothing else takes its place
            CHECK(ext->on_action(m, "use", 1));
            g.Put(second + 12, hurt);
            sample(), kit.Tick(), sample(), sample();
            CHECK(!quiet() && scene.Held(one) == 0 && draw("use-last") && !ints["ot1.use_key0"] && !ints["ot1.use0"] && !ext->on_action(m, "use", 1));
            // for everyone, whoever is tapped
            choose(all);
            CHECK(draw("use-everyone") && ext->on_action(m, "use", 0));
            sample(), kit.Tick();
            for (int i = 0; i < 4; ++i) { const uint64_t at = scene.member_data + Scene::kMember * uint64_t(i) + 16; int32_t sp = 0; CHECK(ReadMemory(nullptr, at, &sp, 4)); g.Put(at, sp + 25 + i); }
            sample(2);
            CHECK(scene.Held(all) == 0 && !quiet() && draw("use-everyone-done"));
            // the game says no
            choose(back);
            kit.answers["Menu_CheckUseAilmentType"] = 0;
            CHECK(draw("use-revive") && ext->on_action(m, "use", 0));
            std::this_thread::sleep_for(std::chrono::milliseconds(5100));
            sample(), kit.Tick(), sample(3);
            CHECK(scene.Held(back) == 4 && quiet() && draw("use-refused"));  // nothing was used, so nothing is told
            // the switch goes off between the tap and the next look: what was tapped was meant; after it nothing more
            touch = 0;
            sample();
            CHECK(!ints["ot1.use0"] && ints["ot1.use_key0"] && !ext->on_action(m, "use", 0));
            // something that is not used up here has no switch
            for (size_t i = 0; i < ids.size(); ++i) scene.Hold(g, i, ids[i], int(1 + i * 7 % 99));
            choose(pick([](const ot1::Item& i) { return i.pocket == ot1::Pocket::Items && !i.heals; }));
            CHECK(!ints["ot1.use_key0"] && !ints["ot1.use_key1"]);
            touch = 1;
            for (int id : ids) if (data.items[id].heals) {
                choose(id);
                CHECK(ints["ot1.use_key1"] && ints["ot1.use0"] && draw(("use-paged-" + std::to_string(id)).c_str()));
            }
            touch = 0;
        }
        // gear by touch
        {
            const auto sample = [&](int n = 1) { while (n--) api->sample(m, &host); };
            const auto now = [&] { ot1::GameState w; reader.Update(&host, w); return w; };
            const auto worn = [&](int who, int slot) { return scene.member_data + Scene::kMember * uint64_t(who) + 0x40 + 4 * uint64_t(slot); };
            const auto of = [&](int slot) { std::vector<int> all; for (int id : ids) if (data.items[id].slot == slot && !data.items[id].nothing && data.items[id].pocket == ot1::Pocket::Gear) all.push_back(id); return all; };
            for (int slot = 0; slot < 10; ++slot) CHECK(of(slot).size() >= 8);
            int nothing = 0;
            for (const auto& [id, item] : data.items) nothing += item.nothing;
            CHECK(nothing == 6);  // one for each kind of weapon
            for (size_t i = 0; i < ids.size(); ++i) scene.Hold(g, i, ids[i], 0);
            const auto heads = of(7), charms = of(9), swords = of(0);
            kit.Items({{data.items[heads[0]].row, heads[0]}, {data.items[heads[1]].row, heads[1]}, {data.items[swords[0]].row, swords[0]}, {data.items[charms[0]].row, charms[0]}}, {});
            size_t at = 0;
            for (int i = 0; i < 3; ++i) scene.Hold(g, at++, heads[size_t(i)], 1);
            for (int id : charms) scene.Hold(g, at++, id, id == charms[0] ? 2 : 1);
            scene.Hold(g, at++, swords[0], 1);
            for (int who = 0; who < 8; ++who) for (int slot = 0; slot < 11; ++slot) g.Put(worn(who, slot), int32_t(-1));
            g.Put(worn(0, 7), int32_t(heads[0])), g.Put(worn(5, 7), int32_t(heads[2])), g.Put(worn(0, 0), int32_t(swords[0])), g.Put(worn(0, 9), int32_t(charms[0])), g.Put(worn(0, 10), int32_t(charms[1]));
            gear_touch = 0;
            CHECK(ext->on_action(m, "traveler", 0) && ext->on_action(m, "view", ot1::kGear));
            sample();
            const auto place = [&](int who, int slot) {
                const ot1::GameState w = now();
                const auto slots = data.SlotsOf(*w.Roster()[size_t(who)]);
                for (size_t i = 0; i < slots.size(); ++i) if (slots[i] == slot) return ext->on_action(m, "gear", int64_t(i)) != 0;
                return false;
            };
            const auto shut = [&] { sample(); return !ints["ot1.pieces"] && (ints["ot1.gear_tall"] || ints["ot1.gear_short"]); };
            // off: a tap only shows it
            CHECK(place(0, 7) && shut() && ints["ot1.gear_key"] && draw("gear-off") && !ext->on_action(m, "piece", 0) && !ext->on_action(m, "wear", 0));
            gear_touch = 1;
            sample();
            CHECK(draw("gear-on") && place(0, 7));
            sample();
            CHECK(ints["ot1.pieces"] && ints["ot1.wear"] && !ints["ot1.piece_pages"] && !ints["ot1.gear_tall"] && !ints["ot1.gear_short"] && !ints["ot1.gear_key"]);
            CHECK(draw("gear-list") && !ext->on_action(m, "gear", 0) && !ext->on_action(m, "piece", 3) && !ext->on_action(m, "piece_page", 1) && !ext->on_action(m, "piece_page", -1));
            // the one another traveler wears can be looked at only
            CHECK(ext->on_action(m, "piece", 2));
            sample();
            CHECK(!ints["ot1.wear"] && draw("gear-not-free") && !ext->on_action(m, "wear", 0));
            // the other: on
            kit.does = [&](const std::string& name, const std::vector<uint8_t>& params) {
                int32_t who; std::memcpy(&who, &params[0], 4);
                for (int i = 0; i < 8; ++i) if (now().members[size_t(i)].character == who) { who = i; break; }
                uint32_t row; std::memcpy(&row, &params[8], 4);
                if (name == "EquipItem") for (int id : ids) if (g.Id(data.items[id].row) == row) g.Put(worn(who, params[4]), int32_t(id));
                if (name == "RemoveEquipmentItemAndSetDefault") {
                    int32_t none = -1;
                    for (const auto& [id, item] : data.items) if (item.nothing && item.slot == params[4]) none = id;
                    g.Put(worn(who, params[4]), none);
                }
            };
            CHECK(ext->on_action(m, "piece", 1));
            sample();
            CHECK(ints["ot1.wear"] && draw("gear-compare") && ext->on_action(m, "wear", 0) && !ext->on_action(m, "wear", 0));
            int32_t on = 0;
            const auto wears = [&](int who, int slot) { CHECK(ReadMemory(nullptr, worn(who, slot), &on, 4)); return on; };
            sample(), kit.Tick(), sample(3);
            CHECK(wears(0, 7) == heads[1] && shut() && draw("gear-put-on"));
            // off again
            CHECK(place(0, 7));
            sample();
            CHECK(draw("gear-take-off") && ext->on_action(m, "wear", 0));
            sample(), kit.Tick(), sample(3);
            CHECK(wears(0, 7) == -1 && shut() && draw("gear-took-off"));
            // a weapon taken off leaves the game's stand-in, which is nothing here
            CHECK(place(0, 0));
            sample();
            CHECK(ext->on_action(m, "wear", 0));
            sample(), kit.Tick(), sample(3);
            CHECK(wears(0, 0) > 0 && data.items[on].nothing && !data.Worn(now().members[0], 0) && shut() && draw("gear-no-weapon"));
            CHECK(place(0, 0));
            sample();
            CHECK(ints["ot1.pieces"] && !ints["ot1.wear"] && draw("gear-nothing-worn") && !ext->on_action(m, "wear", 0) && ext->on_action(m, "piece", 0) && !ext->on_action(m, "piece", 1));
            // the game says no: the list stays, with the reason
            kit.answers["CanCharacterEquipToPart"] = 0;
            sample();
            CHECK(ext->on_action(m, "wear", 0));
            sample(), kit.Tick(), sample(2);
            CHECK(ints["ot1.pieces"] && draw("gear-refused") && data.items[wears(0, 0)].nothing);
            kit.answers["CanCharacterEquipToPart"] = 1;
            CHECK(ext->on_action(m, "piece_back", 0) && shut() && !ext->on_action(m, "piece_back", 0));
            // a long list; the piece in the other accessory place cannot be worn twice
            CHECK(place(0, 9));
            sample();
            CHECK(ints["ot1.piece_pages"] && draw("gear-pages") && ext->on_action(m, "piece", 1));
            sample();
            CHECK(!ints["ot1.wear"] && draw("gear-other-place") && ext->on_action(m, "piece", 0));
            int pages = 1;
            while (ext->on_action(m, "piece_page", 1)) ++pages;
            sample();
            CHECK(size_t(pages) == (charms.size() + ot1::kPieceRows - 1) / ot1::kPieceRows && draw("gear-last-page") && !ext->on_action(m, "piece", int64_t(charms.size()) - (pages - 1) * ot1::kPieceRows));
            // everything there is, one after the other: nothing runs out of its place
            for (int slot : {0, 6, 7, 8, 9}) {
                for (size_t i = 0; i < ids.size(); ++i) scene.Hold(g, i, ids[i], 1);
                sample(20);
                if (ints["ot1.pieces"]) CHECK(ext->on_action(m, "piece_back", 0));
                CHECK(place(0, slot));
                int page = 0;
                do sample(), CHECK(draw(("gear-all-" + std::to_string(slot) + "-" + std::to_string(page++)).c_str())); while (ext->on_action(m, "piece_page", 1));
            }
            // closed by anything else that is chosen, by the switch, and by leaving the party
            CHECK(ext->on_action(m, "view", ot1::kSkills) && ext->on_action(m, "view", ot1::kGear) && shut() && place(0, 7) && ext->on_action(m, "traveler", 1) && shut());
            CHECK(place(1, 7));
            gear_touch = 0;
            CHECK(shut());
            gear_touch = 1;
            CHECK(shut() && ext->on_action(m, "traveler", 5) && place(5, 7) && shut() && !ints["ot1.gear_key"] && draw("gear-tavern-on"));
            gear_touch = 0;
            std::this_thread::sleep_for(std::chrono::milliseconds(5100));
            sample();
            CHECK(ext->on_action(m, "view", ot1::kItems));
        }
        // the bag gets smaller while its last page is open
        CHECK(ext->on_action(m, "pocket", 1));
        for (size_t i = 0; i < ids.size(); ++i) scene.Hold(g, i, ids[i], 0);
        CHECK(draw("party-items-gone") && !ints["ot1.item_pages"] && ext->on_action(m, "tab", ot1::kJourney));
    }
    CHECK(!ext->on_action(m, "tab", ot1::kTabs));
    CHECK(ext->on_action(m, "tab", ot1::kMap));
    api->sample(m, &host);
    CHECK(texts["ot1.page"].starts_with("module:ot1:page:map") && ints["ot1.field"]);
    CHECK(!ints["ot1.commands"] && !ints["ot1.battle_controls"]);
    g.Put(fight.manager + 0x40, uint8_t(5));
    api->sample(m, &host);
    CHECK(!ints["ot1.commands"] && !ints["ot1.field"] && ints["ot1.battle_controls"]);
    g.Put(fight.menu + 0x40, uint8_t(1));
    reader.Update(&host, s);
    CHECK(s.battle.CanCommand() && s.battle.choices.size() == 6 && s.battle.choices[0].ability == "NORMAL_ATTACK_1");
    CHECK(s.battle.choices[1].label == "BASIC_COMMAND_011" && !s.battle.choices[5].enabled);
    CHECK(s.battle.Active() && s.battle.turn == 3 && s.battle.active_actor == fight.player);
    CHECK(s.battle.players.size() == 4 && s.battle.enemies.size() == 3);
    const auto& u = s.battle.players.front();
    CHECK(u.hp == 1120 && u.sp == 54 && u.bp == 2 && u.max_hp == 2350 && u.max_sp == 155);
    CHECK(s.battle.players[1].max_hp == 2200 && s.battle.players[1].max_sp == 140);
    CHECK(u.ailments.size() == 1 && u.ailments.front().label == "POISON" && u.ailments.front().turns == 2);
    const auto& first = s.battle.enemies.front();
    CHECK(first.id == 56 && first.analysed && first.weaknesses == 273 && first.discovered == 257);
    CHECK(!s.battle.enemies[1].analysed && s.battle.enemies[1].broken && s.battle.enemies[1].discovered == 16);
    CHECK(s.battle.order.size() == 7 && s.battle.order[1] == fight.first && s.battle.next_order.back() == fight.third);
    const auto normal = s.Hash();
    g.Put(fight.first + 0x134, uint8_t(1));
    g.Put(g.Array(fight.first + 0x138, 7, 1) + 1, uint8_t(1));
    reader.Update(&host, s);
    CHECK(s.battle.enemies[0].locked == 256 && s.Hash() != normal);
    api->sample(m, &host);
    CHECK(ints["ot1.battle_controls"] && texts["ot1.page"].starts_with("module:ot1:page:battle"));
    CHECK(ints["ot1.commands"] && !ext->on_action(m, "tab", ot1::kJourney));
    if (rom) CHECK(draw("battle"));
    const auto hidden = pic.px;
    const auto old_key = texts["ot1.page"];
    reveal = 1;
    api->sample(m, &host);
    CHECK(old_key != texts["ot1.page"]);
    if (rom) {
        CHECK(!ext->load_image(m, &host, old_key.c_str(), &pic, sink));
        CHECK(draw("battle-revealed"));
        auto changed = [&](int x, int y, int w, int h) {
            for (int row = y; row < y + h; ++row) {
                const auto offset = (row * pic.w + x) * 4;
                if (std::memcmp(hidden.data() + offset, pic.px.data() + offset, w * 4)) return true;
            }
            return false;
        };
        // Only the unanalysed enemy's HP bar and undiscovered weaknesses should change.
        CHECK(!changed(36, 245, 354, 6) && changed(442, 245, 354, 6));
        CHECK(!changed(36, 265, 52, 52) && changed(94, 265, 52, 52));
    }
    // The battle's menu by touch. What the game's scripts do with it, as far as the page goes by it:
    if (!mailbox) mailbox = &kit.box, hook_word = ot1::kHookWord;
    kit.answers.clear();
    int asked = 0, decided = 0, cancelled = 0;
    const auto num = [&](uint64_t at) { return e.g.Get<int32_t>(at); };
    kit.does = [&](const std::string& name, const std::vector<uint8_t>& with) {
        int32_t v = 0;
        std::memcpy(&v, with.data(), 4);
        const uint64_t on = kit.object;
        const auto step = [&](int by, int size) { return (num(on + 0x54) + by + size) % size; };
        if (name == "MoveMenuCursor") g.Put(on + 0x40, num(on + 0x40) + v);
        else if (name == "UpdateMenuCursor") g.Put(on + 0x44, std::min(num(on + 0x40), 7));
        else if (name == "OnBoostChange") CHECK(on == fight.menu), g.Put(on + 0x44, std::clamp(num(on + 0x44) + (with[0] ? 1 : -1), 0, std::min(3, num(fight.player + 0x4c))));
        else if (name == "SelectNext" || name == "SelectPrev") g.Put(on + 0x54, step(name == "SelectNext" ? 1 : -1, num(on + 0x48)));
        else if (name == "ChangeMainWeapon") g.Put(on + 0x130, (num(on + 0x130) + (with[0] ? 1 : 2)) % 3), kit.answers[name] = uint32_t(num(on + 0x130));
        else if (name == "OnMenuDecide") CHECK(on == fight.menu), ++decided;
        else if (name == "OnMenuCancel") CHECK(on == fight.menu), ++cancelled;
        else if (name == "CursorUp") g.Put(on + 0x40, 1 - num(on + 0x40));
        else if (name == "GetMenuIndex") kit.answers[name] = uint32_t(num(on + 0x40));
        else if (name == "GetBoostLevel") kit.answers[name] = uint32_t(num(on + 0x44));
        else if (name == "GetSelectedIndex") kit.answers[name] = e.g.Get<uint8_t>(on + 0x50) ? uint32_t(num(on + 0x54)) : 0xffffffffu;
        else if (name == "GetSelectData") kit.answers[name] = asked++ ? uint32_t(num(on + 0x40)) : 0;
    };
    const auto look = [&](int n = 1) { while (n--) api->sample(m, &host); };
    look(), kit.Tick(), look();
    if (!rom) CHECK(ext->on_action(m, "boost", 1)), look(), kit.Tick(), look(2), CHECK(num(fight.menu + 0x44) == 1 || kit.box[1] > 0), g.Put(fight.menu + 0x44, 0), look();
    using Calls = std::vector<std::string>;
    const Calls walk{"IsClose", "GetMenuIndex", "CommandOutFocus", "MoveMenuCursor", "UpdateMenuCursor", "UpdateHelpWindow", "UpdateActionOrderAnnounce", "GetMenuIndex"};
    const auto with = [](Calls first, const Calls& then) { first.insert(first.end(), then.begin(), then.end()); return first; };
    // a tap, the game's next frame and the answer
    const auto act = [&](const char* what, int64_t to) {
        kit.calls.clear(), asked = 0;
        if (!ext->on_action(m, what, to)) return false;
        look();
        CHECK(!ext->on_action(m, "choose", 0) && !ext->on_action(m, "weapon", 0));  // one at a time
        kit.Tick(), look(2);
        return !kit.calls.empty();
    };
    const auto says = [&](const char* what, int64_t to) { return ext->on_action(m, what, to) && (look(), kit.calls.clear(), kit.Tick(), kit.calls.empty()); };
    CHECK(ints["ot1.commands"] && ints["ot1.few"] && !ints["ot1.many"] && ints["ot1.weapons"] && !ints["ot1.menu_pages"] && !ints["ot1.back"] && !ints["ot1.aiming"] && !ints["ot1.asking"] && !ints["ot1.foes3"] && !ints["ot1.allies4"]);
    CHECK(!ext->on_action(m, "choose", 6) && !ext->on_action(m, "choose", -1) && !ext->on_action(m, "confirm", 0) && !ext->on_action(m, "back", 0) && !ext->on_action(m, "answer", 0) &&
          !ext->on_action(m, "foe", 0) && !ext->on_action(m, "ally", 0) && !ext->on_action(m, "menu_page", 1));
    // an entry: the cursor goes there in one go, then the menu's own button; no walk when it is there already
    CHECK(act("choose", 2) && kit.calls == with(walk, {"OnMenuDecide"}) && num(fight.list + 0x40) == 2 && decided == 1);
    CHECK(act("choose", 2) && kit.calls == Calls({"IsClose", "GetMenuIndex", "OnMenuDecide"}) && decided == 2);
    // one that cannot be used says so; one that happens at once waits for a second tap on the same one
    CHECK(says("choose", 5) && decided == 2);
    if (rom) CHECK(draw("battle-cannot"));
    CHECK(says("choose", 4) && decided == 2);
    if (rom) CHECK(draw("battle-armed"));
    CHECK(act("choose", 4) && decided == 3 && num(fight.list + 0x40) == 4);
    CHECK(says("choose", 4) && says("choose", 5) && says("choose", 4) && decided == 3);  // (a tap elsewhere in between)
    // a real button in between ends the waiting
    g.Put(fight.list + 0x40, 3), look();
    CHECK(says("choose", 4) && decided == 3);
    g.Put(fight.list + 0x40, 0), look();
    // the menu changed between the page and the tap, or the turn is over when the game reads the list: nothing is chosen
    CHECK(ext->on_action(m, "choose", 1));
    g.Put(fight.menu + 0x41, uint8_t(1)), look();
    kit.calls.clear(), kit.Tick(), look();
    CHECK(kit.calls.empty() && decided == 3);
    g.Put(fight.menu + 0x41, uint8_t(0)), look();
    kit.answers["IsClose"] = 1;
    CHECK(act("choose", 1) && kit.calls == Calls({"IsClose"}) && decided == 3);
    kit.answers["IsClose"] = 0;
    CHECK(ext->on_action(m, "choose", 1)), look(), g.Put(fight.list + 0x40, 5), kit.Tick(), look(2);
    CHECK(kit.calls == Calls({"IsClose", "GetMenuIndex"}) && decided == 3);
    g.Put(fight.list + 0x40, 0), look();
    // boost: up and down in one go, not past what there are points for
    CHECK(!ext->on_action(m, "boost", -1) && !ext->on_action(m, "boost", 0) && !ext->on_action(m, "boost", 2) && act("boost", 1) && num(fight.menu + 0x44) == 1);
    CHECK(act("boost", 1) && num(fight.menu + 0x44) == 2 && std::count(kit.calls.begin(), kit.calls.end(), "OnBoostChange") == 1);
    CHECK(says("boost", 1) && num(fight.menu + 0x44) == 2);
    if (rom) CHECK(draw("battle-boost"));
    CHECK(act("boost", -1) && num(fight.menu + 0x44) == 1 && act("boost", -1) && num(fight.menu + 0x44) == 0);
    // quick taps all count: before it is sent, and while the game has not answered
    CHECK(ext->on_action(m, "boost", 1) && ext->on_action(m, "boost", 1)), look(), kit.Tick(), look(2), kit.Tick(), look(2);
    CHECK(num(fight.menu + 0x44) == 2 && ext->on_action(m, "boost", -1)), look();
    CHECK(ext->on_action(m, "boost", -1) && !ext->on_action(m, "boost", -1)), kit.Tick(), look(2), kit.Tick(), look(2);
    CHECK(num(fight.menu + 0x44) == 0 && ext->on_action(m, "boost", 1) && ext->on_action(m, "boost", -1)), look(), kit.Tick(), look(2), kit.Tick(), look(2);
    CHECK(num(fight.menu + 0x44) == 0);
    // ... but not once the menu is another one
    CHECK(ext->on_action(m, "boost", 1) && ext->on_action(m, "boost", 1)), look(), kit.Tick(), g.Put(fight.manager + 0x80, uint8_t(1)), look(2), g.Put(fight.manager + 0x80, uint8_t(0)), look(2);
    kit.calls.clear(), kit.Tick(), look();
    CHECK(kit.calls.empty() && num(fight.menu + 0x44) == 1 && act("boost", -1));
    // the weapon of a normal attack, the short way round; the cursor is on Attack first
    g.Put(fight.list + 0x40, 3), look();
    CHECK(act("weapon", 0) && num(fight.player + 0x130) == 0 && num(fight.list + 0x40) == 0 && std::count(kit.calls.begin(), kit.calls.end(), "ChangeMainWeapon") == 1);
    CHECK(kit.with["ChangeAttributeIcon"][0] == 0 && kit.with["ChangeAttributeIcon"][5] == 0 && std::count(kit.calls.begin(), kit.calls.end(), "ChangeAttributeIcon") == 3);
    CHECK(act("weapon", 2) && num(fight.player + 0x130) == 2 && std::count(kit.calls.begin(), kit.calls.end(), "ChangeMainWeapon") == 1 && !ext->on_action(m, "weapon", 2) && !ext->on_action(m, "weapon", 3));
    // a long list: pages that do not move the game's cursor, until the player does
    g.Put(fight.menu + 0x41, uint8_t(1)), look();
    if (rom) {
        // the longest names there are: abilities, then items
        ot1::Data all;
        ot1::GameFiles game;
        std::string why;
        CHECK(game.Open([](const char* p, uint64_t o, void* d, size_t n) { return ReadRomfs(nullptr, p, o, d, n); }, why) && all.Load(game, "EN", why));
        const auto entries = e.g.Get<uint64_t>(fight.second + 0x58) + 48;
        std::vector<std::pair<std::string, std::string>> named(all.ability_names.begin(), all.ability_names.end()), things;
        for (const auto& [row, id] : all.item_rows) if (const auto* item = all.ItemOf(id); item && item->heals) things.emplace_back(row, item->name);
        const auto longest = [](const auto& a, const auto& b) { return std::pair(b.second.size(), a.first) < std::pair(a.second.size(), b.first); };
        std::sort(named.begin(), named.end(), longest), std::sort(things.begin(), things.end(), longest);
        named.erase(std::remove_if(named.begin(), named.end(), [&](const auto& n) { return !all.ability_costs.count(n.first) || all.ability_costs[n.first] <= 0; }), named.end());
        for (int i = 0; i < 19; ++i) g.Put(entries + 48 * i, g.Id(named.at(size_t(i) % named.size()).first));
        look(), CHECK(draw("battle-abilities"));
        for (int i = 0; i < 19; ++i) g.Put(entries + 48 * i, uint64_t(0)), g.Put(entries + 48 * i + 32, g.Id(things.at(size_t(i) % things.size()).first));
        look(), CHECK(draw("battle-items"));
        for (int i = 0; i < 19; ++i) g.Put(entries + 48 * i + 32, uint64_t(0));
        look();
    }
    CHECK(ints["ot1.commands"] && !ints["ot1.few"] && ints["ot1.many"] && ints["ot1.menu_pages"] && ints["ot1.back"] && !ints["ot1.weapons"] && !ext->on_action(m, "weapon", 0) && !ext->on_action(m, "menu_page", -1));
    CHECK(ext->on_action(m, "menu_page", 1)), look();
    CHECK(ext->on_action(m, "menu_page", 1)), look();
    CHECK(!ext->on_action(m, "menu_page", 1) && !ext->on_action(m, "choose", 2) && num(fight.second + 0x40) == 0);
    CHECK(act("choose", 1) && num(fight.second + 0x40) == 19 && decided == 4 && num(fight.second + 0x44) == 7);
    reader.Update(&host, s);
    CHECK(s.battle.choices.size() == 2 && s.battle.first == 18 && s.battle.choices[1].ability == "BT_ABI_073" && s.battle.Pages() == 3 && s.battle.cursor == 19);
    CHECK(ext->on_action(m, "menu_page", -1)), look(), g.Put(fight.second + 0x40, 2), look();
    CHECK(!ext->on_action(m, "menu_page", -1) && act("back", 0) && cancelled == 1);
    g.Put(fight.second + 0x40, 0), g.Put(fight.menu + 0x41, uint8_t(0)), look();
    // a tutorial has the buttons
    g.Put(fight.manager + 0x80, uint8_t(1)), look();
    CHECK(!ints["ot1.commands"] && !ext->on_action(m, "choose", 0));
    g.Put(fight.manager + 0x80, uint8_t(0)), look();
    CHECK(!ints["ot1.paging"] && !ext->on_action(m, "enemies", 1));
    g.Put(fight.manager + 0x58, 5);
    api->sample(m, &host);
    CHECK(ints["ot1.paging"]);
    if (rom) CHECK(draw("battle-four"));
    CHECK(ext->on_action(m, "enemies", 1) && !ext->on_action(m, "enemies", 1));
    if (rom) CHECK(draw("battle-more"));
    g.Put(fight.third + 0x59, uint8_t(1));
    api->sample(m, &host);
    CHECK(!ext->on_action(m, "enemies", -1));
    g.Put(fight.menu + 0x44, 1);
    reader.Update(&host, s);
    CHECK(s.battle.boost == 1 && s.battle.choices[0].ability == "NORMAL_ATTACK_2");
    const auto boosted = s.Hash();
    api->sample(m, &host);
    g.Put(fight.menu + 0x60, g.Id("BASIC_COMMAND_011"));
    g.Put(fight.menu + 0x41, uint8_t(3));
    reader.Update(&host, s);
    CHECK(s.Hash() != boosted && s.battle.target == fight.first && s.battle.choices.empty());
    api->sample(m, &host);
    CHECK(!ints["ot1.commands"] && ints["ot1.aiming"] && ints["ot1.back"] && ints["ot1.allies4"] && !ext->on_action(m, "choose", 0) && !ext->on_action(m, "boost", 0));
    if (rom) CHECK(draw("battle-target"));
    // aimed by the cards: a tap aims, a tap on the one that is aimed at is the go, as Confirm is
    decided = cancelled = 0;
    const auto targets = e.g.Get<uint64_t>(fight.select + 0x40);
    {
        const auto foes = e.g.Get<uint64_t>(fight.manager + 0x50);
        std::vector<uint64_t> live;
        for (int i = 0; i < 5; ++i) if (const auto one = e.g.Get<uint64_t>(foes + 8 * i); one != fight.third) live.push_back(one);
        g.Array(fight.select + 0x40, 4, 8);
        const auto list = e.g.Get<uint64_t>(fight.select + 0x40);
        for (int i = 0; i < 4; ++i) g.Put(list + 8 * i, live[size_t(i)]);
        g.Put(fight.select + 0x54, 0), look();
        CHECK(ints["ot1.foes4"] && !ext->on_action(m, "foe", 4) && !ext->on_action(m, "ally", 0) && !ext->on_action(m, "ally", 4));
        CHECK(act("foe", 1) && num(fight.select + 0x54) == 1 && !decided && kit.calls == Calls({"IsClose", "GetSelectedIndex", "SelectNext", "UpdateActionOrderAnnounce", "GetSelectedIndex"}));
        CHECK(act("foe", 3) && num(fight.select + 0x54) == 3 && act("foe", 0) && num(fight.select + 0x54) == 0 && std::count(kit.calls.begin(), kit.calls.end(), "SelectNext") == 1 && !decided);
        if (rom) CHECK(draw("battle-aim"));
        CHECK(act("foe", 0) && decided == 1 && kit.calls == Calls({"IsClose", "GetSelectedIndex", "OnMenuDecide"}) && act("confirm", 0) && decided == 2 && act("back", 0) && cancelled == 1);
        // aimed elsewhere on the game's screen meanwhile
        CHECK(ext->on_action(m, "confirm", 0)), look(), g.Put(fight.select + 0x54, 2), kit.Tick(), look(2);
        CHECK(kit.calls == Calls({"IsClose", "GetSelectedIndex"}) && decided == 2);
        // everyone at once
        g.Put(fight.select + 0x50, uint8_t(0)), look();
        if (rom) CHECK(draw("battle-all"));
        CHECK(act("foe", 2) && decided == 3 && act("confirm", 0) && decided == 4);
        // someone of the party
        const auto party = e.g.Get<uint64_t>(fight.manager + 0x60);
        for (int i = 0; i < 4; ++i) g.Put(list + 8 * i, e.g.Get<uint64_t>(party + 8 * i));
        g.Put(fight.select + 0x50, uint8_t(1)), g.Put(fight.select + 0x54, 0), look();
        CHECK(!ext->on_action(m, "foe", 0) && act("ally", 1) && num(fight.select + 0x54) == 1 && decided == 4);
        if (rom) CHECK(draw("battle-ally"));
        CHECK(act("ally", 1) && decided == 5);
        // a question
        g.Put(fight.menu + 0x41, uint8_t(4)), look();
        CHECK(ints["ot1.asking"] && !ints["ot1.back"] && !ints["ot1.aiming"] && !ext->on_action(m, "back", 0) && !ext->on_action(m, "answer", 2));
        if (rom) CHECK(draw("battle-question"));
        CHECK(act("answer", 1) && kit.calls == Calls({"IsClose", "GetSelectData", "GetSelectData", "DialogDecide"}));
        CHECK(act("answer", 0) && kit.calls == Calls({"IsClose", "GetSelectData", "CursorUp", "GetSelectData", "DialogDecide"}) && num(fight.dialog + 0x40) == 0);
        g.Put(fight.menu + 0x41, uint8_t(3));
    }
    (void)targets;
    g.Put(fight.manager + 0x58, 1), g.Put(fight.manager + 0x68, 1);
    g.Put(fight.menu + 0x41, uint8_t(0));
    if (rom) CHECK(draw("battle-solo"));
    api->sample(m, &host);
    CHECK(ints["ot1.commands"]);
    g.Put(fight.manager + 0x40, uint8_t(6));
    api->sample(m, &host);
    CHECK(!ints["ot1.commands"] && ints["ot1.battle_controls"] && !ints["ot1.field"]);
    if (rom) CHECK(draw("battle-enemy"));
    for (int flow : {9, 10, 11, 12, 19, 20, 21, 13, 14, 15, 16, 17, 18, 0}) {
        g.Put(fight.manager + 0x40, uint8_t(flow));
        api->sample(m, &host);
        CHECK(ints["ot1.battle_controls"] == ((flow >= 9 && flow <= 12) || flow >= 19));
        CHECK(!ints["ot1.commands"] && ints["ot1.field"] != ints["ot1.battle_controls"]);
    }
    CHECK(texts["ot1.page"].starts_with("module:ot1:page:map"));
    CHECK(ext->on_action(m, "tab", ot1::kJourney));
    // A new encounter can start while the previous manager still exists.
    g.Put(fight.manager + 0x40, uint8_t(18));
    const auto battle_class = e.g.Get<uint64_t>(fight.manager + 0x10);
    const auto replacement = g.Make(battle_class, "BattleManager", 0x100, 2);
    for (uint64_t offset = 0x48; offset <= 0x70; offset += 8)
        g.Put(replacement + offset, e.g.Get<uint64_t>(fight.manager + offset));
    g.Put(replacement + 0x40, uint8_t(2));
    for (int i = 0; i < 64 && !ints["ot1.battle_controls"]; ++i) api->sample(m, &host);
    CHECK(ints["ot1.battle_controls"]);
    api->destroy(m);
    std::printf("ot1: %d checks passed%s\n", checks, rom ? " (with the game's files)" : "");
}
