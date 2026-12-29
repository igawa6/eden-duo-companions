// PC test for mcd_ue and the 01006C100EC08000 module against a synthetic little-endian memory image.
// The image is built here from the layout constants only: it holds no game data.
//
//   build and run: the CMake test dsmod-mcd (native/modules/CMakeLists.txt); exit code 0 = every check passed
#include <chrono>
#include <algorithm>
#include <array>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <functional>
#include <map>
#include <string>
#include <vector>

#include "mcd_ue.h"

extern "C" const EdenDsmodModuleApi* eden_dsmod_get_module(std::uint32_t host_abi_version, std::uint64_t host_abi_hash);

using namespace McdUe;

static int g_checks = 0, g_fail = 0;
#define CHECK(cond)                                                          \
    do {                                                                     \
        ++g_checks;                                                          \
        if (!(cond)) {                                                       \
            ++g_fail;                                                        \
            std::printf("FAIL line %d: %s\n", __LINE__, #cond);              \
        }                                                                    \
    } while (0)

// ---- fake guest memory -------------------------------------------------------------------------------------------
struct FakeMem {
    std::map<u64, std::array<u8, 4096>> pages;
    std::function<void(u64, std::size_t)> hook; // called before every read
    u64 reads = 0;
    bool wrote = false; // the host's write_memory was called (stage 0, a toggle that is off and every other module test: never)
    // The dock hider's tests: every write call is recorded; they take effect only when allow_writes is set.
    struct WriteRec {
        u64 addr;
        std::vector<u8> data;
        bool applied;
    };
    std::vector<WriteRec> writes;
    bool allow_writes = false;
    bool fail_next_write = false; // the next call returns false (a host that refuses)
    bool corrupt_next_write = false; // the next call reports success but stores something else (a read back mismatch)

    u8* Page(u64 a, bool create) {
        auto it = pages.find(a >> 12);
        if (it == pages.end()) {
            if (!create)
                return nullptr;
            it = pages.emplace(a >> 12, std::array<u8, 4096>{}).first;
            it->second.fill(0);
        }
        return it->second.data();
    }
    void Map(u64 a, std::size_t n) {
        for (u64 p = a >> 12; p <= (a + (n ? n - 1 : 0)) >> 12; ++p)
            Page(p << 12, true);
    }
    void Write(u64 a, const void* src, std::size_t n) { // a page span at a time
        const u8* s = static_cast<const u8*>(src);
        while (n) {
            const std::size_t k = std::min<std::size_t>(n, 4096 - (a & 0xfff));
            std::memcpy(Page(a, true) + (a & 0xfff), s, k);
            a += k;
            s += k;
            n -= k;
        }
    }
    void W8(u64 a, u8 v) { Write(a, &v, 1); }
    void W32(u64 a, u32 v) { Write(a, &v, 4); }
    void W64(u64 a, u64 v) { Write(a, &v, 8); }
    u64 R64(u64 a) {
        u64 v = 0;
        Read(a, &v, 8);
        return v;
    }
    void WF(u64 a, float v) { Write(a, &v, 4); }
    bool Mapped(u64 a, u64 n) {
        if (!n || a + n < a)
            return false;
        for (u64 p = a >> 12; p <= (a + n - 1) >> 12; ++p)
            if (!pages.count(p))
                return false;
        return true;
    }
    bool Read(u64 a, void* out, std::size_t n) {
        ++reads;
        if (hook)
            hook(a, n);
        if (!Mapped(a, n))
            return false;
        u8* d = static_cast<u8*>(out);
        while (n) {
            const std::size_t k = std::min<std::size_t>(n, 4096 - (a & 0xfff));
            std::memcpy(d, Page(a, false) + (a & 0xfff), k);
            a += k;
            d += k;
            n -= k;
        }
        return true;
    }
};

struct Capture {
    std::map<std::string, std::string> text;
    std::map<std::string, double> f64;
    std::map<std::string, std::int64_t> i64;
    std::map<std::string, u64> addr;
    std::vector<std::string> logs;
    u64 publish_calls{}; // every publish_i64/f64/text/address call (the host takes a mutex-free map insertion with a string key for each)
    std::map<std::string, int> text_changes; // how often each published text changed (the host writes a log line for every change)
};
struct Ctx {
    FakeMem* mem;
    Capture cap;
    std::map<std::string, std::int64_t> i64_in; // get_i64 answers (absent: the caller's fallback)
    std::map<std::string, std::string> text_in;  // get_text answers (absent: null)
    u64 heap_begin = 0, heap_end = 0;
};

static EdenDsmodBool CbMapped(void* ud, u64 a, u64 n) { return static_cast<Ctx*>(ud)->mem->Mapped(a, n); }
static EdenDsmodBool CbRead(void* ud, u64 a, void* out, size_t n) { return static_cast<Ctx*>(ud)->mem->Read(a, out, n); }
static EdenDsmodBool CbWrite(void* ud, u64 a, const void* src, size_t n) {
    FakeMem& m = *static_cast<Ctx*>(ud)->mem;
    m.wrote = true;
    FakeMem::WriteRec rec{a, std::vector<u8>(static_cast<const u8*>(src), static_cast<const u8*>(src) + n), false};
    if (!m.allow_writes || m.fail_next_write || n > 64 || !m.Mapped(a, n)) {
        m.fail_next_write = false;
        m.writes.push_back(rec);
        return EDEN_DSMOD_FALSE;
    }
    rec.applied = true;
    m.writes.push_back(rec);
    std::vector<u8> d = rec.data;
    if (m.corrupt_next_write) {
        m.corrupt_next_write = false;
        d[0] = static_cast<u8>(d[0] ^ 0x5a);
    }
    m.Write(a, d.data(), n);
    return EDEN_DSMOD_TRUE;
}
static std::int64_t CbGetI64(void* ud, const char* k, std::int64_t fb) {
    const auto& m = static_cast<Ctx*>(ud)->i64_in;
    const auto it = m.find(k);
    return it == m.end() ? fb : it->second;
}
static const char* CbGetText(void* ud, const char* k) {
    const auto& m = static_cast<Ctx*>(ud)->text_in;
    const auto it = m.find(k);
    return it == m.end() ? nullptr : it->second.c_str();
}
static u64 CbHeapBegin(void* ud) { return static_cast<Ctx*>(ud)->heap_begin; }
static u64 CbHeapEnd(void* ud) { return static_cast<Ctx*>(ud)->heap_end; }
static void CbLog(void* ud, u32, const char* m) { static_cast<Ctx*>(ud)->cap.logs.push_back(m); }
static void CbI64(void* ud, const char* k, std::int64_t v) { ++static_cast<Ctx*>(ud)->cap.publish_calls; static_cast<Ctx*>(ud)->cap.i64[k] = v; }
static void CbF64(void* ud, const char* k, double v) { ++static_cast<Ctx*>(ud)->cap.publish_calls; static_cast<Ctx*>(ud)->cap.f64[k] = v; }
static void CbText(void* ud, const char* k, const char* v) {
    Capture& c = static_cast<Ctx*>(ud)->cap;
    ++c.publish_calls;
    std::string& old = c.text[k];
    if (old != v)
        ++c.text_changes[k];
    old = v;
}
static void CbAddr(void* ud, const char* k, u64 v) { ++static_cast<Ctx*>(ud)->cap.publish_calls; static_cast<Ctx*>(ud)->cap.addr[k] = v; }

static const u8 kGoodBuild[16] = {0x13, 0xF5, 0x73, 0xE3, 0x01, 0x79, 0x96, 0xE4, 0x1E, 0x30, 0x18, 0xA1, 0x28, 0xEA, 0x69, 0x44};

static EdenDsmodHostApi MakeHost(Ctx& ctx, u64 main_base, const u8* build, std::size_t build_n) {
    EdenDsmodHostApi h{};
    h.abi_version = EDEN_DSMOD_MODULE_ABI_VERSION;
    h.struct_size = sizeof h;
    h.abi_hash = EDEN_DSMOD_MODULE_ABI_HASH;
    h.userdata = &ctx;
    h.title_id = UINT64_C(0x01006C100EC08000);
    std::memcpy(h.build_id, build, build_n);
    h.main_base = main_base;
    h.main_size = 0x9640000;
    h.is_mapped = CbMapped;
    h.read_memory = CbRead;
    h.write_memory = CbWrite;
    h.get_i64 = CbGetI64;
    h.get_text = CbGetText;
    h.log = CbLog;
    h.publish_i64 = CbI64;
    h.publish_f64 = CbF64;
    h.publish_text = CbText;
    h.publish_address = CbAddr;
    return h;
}

// ---- the synthetic world -----------------------------------------------------------------------------------------
// One complete player: a PlayerCharacter with the layout of the static analysis (real property names and offsets), an ability system
// component with an effect container, item slots with cooldown providers, an arrow slot, a save-data vector.
constexpr int kEffN = 8;
constexpr u64 kEffStride = 0x378;
struct Player {
    u64 pawn = 0, asc = 0, health_set = 0, item_set = 0, equip = 0, xpc = 0, lazy = 0, save = 0, arrow = 0;
    u64 slot[4] = {}, prov[4] = {};
    u64 inst[4] = {}; // ItemInstance objects held by the slots (0 = empty)
    u64 effects = 0, tagcounts = 0, owned = 0, bp = 0, equip_slots = 0, save_vec = 0;
    u64 def[kEffN] = {};
    u32 tag[4] = {};
    u32 other_tag = 0;
    u64 EffAddr(int i) const { return effects + kEffStride * static_cast<u64>(i); }
};

struct World {
    FakeMem mem;
    u64 main_base = 0x10000000;
    u64 heap = 0x40000000;
    u64 names_root = 0, names_chunk0 = 0, objarr = 0, objtable = 0, objchunk0 = 0;
    u32 next_name = 0, name_count_floor = 0;
    s32 next_obj = 0;
    std::map<std::string, u32> name_idx;
    std::map<u64, u64> last_child;
    std::map<std::string, u64> cls;
    // scene
    u64 pkg0 = 0, pkg_engine = 0, pkg_game = 0, engine = 0, viewport = 0, gi = 0, players = 0, lp = 0, pc = 0, pawn = 0, asc = 0, health_set = 0, item_set = 0;
    u64 prop_controller_pawn = 0, prop_arrows = 0, world_obj = 0, key_obj = 0;
    u64 ls_a = 0, ls_b = 0, not_ls = 0;   // two LoadingScreenInitializer objects and one object of another class
    void LsWire(u64 obj) { mem.W64(gi + 0xc8, obj); }
    void LsSet(u64 obj, int v) { mem.W8(obj + 0x2f0, static_cast<u8>(v)); }
    u64 widget[3] = {}; // DungeonsHotbarSlotItemSlotLite objects of artifact slots 1..3
    u64 c_widget = 0;
    u64 emerald_key = 0x1122334455667788ull;
    Player A;

    u64 Alloc(std::size_t n) {
        const u64 a = heap;
        heap += (n + 15) & ~u64{15};
        mem.Map(a, n);
        return a;
    }
    void PutName(u32 idx, const std::string& s, bool wide, u32 stored) {
        const std::size_t unit = wide ? 2 : 1;
        const u64 e = Alloc(0xc + (s.size() + 1) * unit);
        mem.W64(e, 0);
        mem.W32(e + 8, (stored << 1) | (wide ? 1u : 0u));
        for (std::size_t i = 0; i <= s.size(); ++i) {
            const u8 c = i < s.size() ? static_cast<u8>(s[i]) : 0;
            if (wide) {
                const u16 w = c;
                mem.Write(e + 0xc + 2 * i, &w, 2);
            } else {
                mem.W8(e + 0xc + i, c);
            }
        }
        SetEntry(idx, e);
    }
    void SetEntry(u32 idx, u64 entry) {
        const u32 ci = idx >> 14;
        u64 chunk = 0;
        mem.Read(names_root + 8 * ci, &chunk, 8);
        if (!chunk) {
            chunk = Alloc(0x20000);
            mem.W64(names_root + 8 * ci, chunk);
        }
        mem.W64(chunk + 8 * (idx & 0x3fff), entry);
    }
    u32 AddName(const std::string& s, bool wide = false) {
        const u32 idx = next_name++;
        PutName(idx, s, wide, idx);
        mem.W32(names_root + 0x800, std::max(next_name, name_count_floor));
        name_idx[s] = idx;
        return idx;
    }
    u32 Idx(const std::string& s) {
        const auto it = name_idx.find(s);
        return it != name_idx.end() ? it->second : AddName(s);
    }
    // The address of object array item i.
    u64 ItemAt(u32 i) {
        u64 chunk = 0;
        mem.Read(objtable + 8ull * (i >> 16), &chunk, 8);
        return chunk + 0x18ull * (i & 0xffff);
    }
    s32 Register(u64 obj) {
        const s32 i = next_obj++;
        mem.W32(obj + 0xc, static_cast<u32>(i));
        mem.W64(ItemAt(static_cast<u32>(i)), obj);
        mem.W32(objarr + 0x24, static_cast<u32>(next_obj));
        return i;
    }
    // Pads the array to `total` entries (chunks allocated as needed): the next `filler_n` entries all point at `filler` (a widget class object: a sweep that keeps
    // widgets by index meets filler_n of them before anything registered later), the rest are empty. What is registered afterwards gets an index >= total.
    void PadObjects(s32 total, s32 filler_n, u64 filler) {
        for (u32 c = 0; c <= static_cast<u32>(total - 1) >> 16; ++c) {
            u64 chunk = 0;
            mem.Read(objtable + 8ull * c, &chunk, 8);
            if (!chunk)
                mem.W64(objtable + 8ull * c, Alloc(0x18 * 65536));
        }
        for (s32 i = next_obj; i < next_obj + filler_n; ++i)
            mem.W64(ItemAt(static_cast<u32>(i)), filler);
        next_obj = total;
        mem.W32(objarr + 0x24, static_cast<u32>(next_obj));
    }
    void Init(u64 obj, u64 c, const std::string& name, u64 outer, u32 number = 0) {
        mem.W64(obj + 0x10, c);
        mem.W32(obj + 0x18, Idx(name));
        mem.W32(obj + 0x1c, number);
        mem.W64(obj + 0x20, outer);
    }
    u64 MakeClass(const std::string& name, u64 super, u64 pkg) {
        const u64 o = Alloc(0x210);
        Init(o, cls["Class"], name, pkg);
        mem.W64(o + 0x40, super);
        Register(o);
        cls[name] = o;
        return o;
    }
    u64 MakeStruct(const std::string& name, u64 pkg) {
        const u64 o = Alloc(0x98);
        Init(o, cls["ScriptStruct"], name, pkg);
        Register(o);
        cls["S:" + name] = o;
        return o;
    }
    void Append(u64 strct, u64 field) {
        const auto it = last_child.find(strct);
        if (it == last_child.end())
            mem.W64(strct + 0x48, field);
        else
            mem.W64(it->second + 0x28, field);
        last_child[strct] = field;
    }
    u64 MakeProp(u64 owner, const char* type, const std::string& name, u32 offset, u32 size, u32 dim = 1) {
        const u64 p = Alloc(0x80);
        Init(p, cls[type], name, owner);
        mem.W32(p + 0x30, dim);
        mem.W32(p + 0x34, size);
        mem.W64(p + 0x38, 0x10);
        mem.W32(p + 0x44, offset);
        Register(p);
        Append(owner, p);
        return p;
    }
    u64 MakeObjProp(u64 owner, const std::string& name, u32 offset, u64 target_class) {
        const u64 p = MakeProp(owner, "ObjectProperty", name, offset, 8);
        mem.W64(p + 0x70, target_class);
        return p;
    }
    u64 MakeStructProp(u64 owner, const std::string& name, u32 offset, u32 size, u64 strct) {
        const u64 p = MakeProp(owner, "StructProperty", name, offset, size);
        mem.W64(p + 0x70, strct);
        return p;
    }
    // TArray<UObject*> property with its inner ObjectProperty
    u64 MakeObjArray(u64 owner, const std::string& name, u32 offset, u64 target_class) {
        const u64 p = MakeProp(owner, "ArrayProperty", name, offset, 16);
        const u64 inner = Alloc(0x80);
        Init(inner, cls["ObjectProperty"], name + "_Inner", p);
        mem.W32(inner + 0x30, 1);
        mem.W32(inner + 0x34, 8);
        mem.W64(inner + 0x70, target_class);
        Register(inner);
        mem.W64(p + 0x70, inner);
        return p;
    }
    u64 MakeFunc(u64 owner, const std::string& name) {
        const u64 f = Alloc(0x100);
        Init(f, cls["Function"], name, owner);
        Register(f);
        Append(owner, f);
        return f;
    }
    u64 MakeInst(const char* class_name, const std::string& name, std::size_t size, u64 outer) {
        const u64 o = Alloc(size);
        Init(o, cls[class_name], name, outer);
        Register(o);
        return o;
    }

    // ---- helpers for the player scene ----
    void PutArray(u64 header_at, const std::vector<u64>& items) {
        const u64 d = items.empty() ? 0 : Alloc(items.size() * 8);
        for (std::size_t i = 0; i < items.size(); ++i)
            mem.W64(d + 8 * i, items[i]);
        mem.W64(header_at, d);
        mem.W32(header_at + 8, static_cast<u32>(items.size()));
        mem.W32(header_at + 12, static_cast<u32>(items.size()));
    }
    void PutNames(u64 header_at, const std::vector<u32>& idx) { // TArray<FName>
        const u64 d = idx.empty() ? 0 : Alloc(idx.size() * 8);
        for (std::size_t i = 0; i < idx.size(); ++i) {
            mem.W32(d + 8 * i, idx[i]);
            mem.W32(d + 8 * i + 4, 0);
        }
        mem.W64(header_at, d);
        mem.W32(header_at + 8, static_cast<u32>(idx.size()));
        mem.W32(header_at + 12, static_cast<u32>(idx.size()));
    }
    // arr: 0 = Def+0x2b8, 1 = Def+0x318, 2 = spec+0x178
    void SetTags(const Player& p, int eff, int arr, const std::vector<u32>& idx) {
        const u64 e = p.EffAddr(eff);
        PutNames(arr == 0 ? p.def[eff] + 0x2b8 : arr == 1 ? p.def[eff] + 0x318 : e + 0x18 + 0x178, idx);
    }
    void PutEffect(Player& p, int i, float dur, float start, u8 flag = 0) {
        const u64 e = p.EffAddr(i);
        if (!p.def[i])
            p.def[i] = Alloc(0x400);
        mem.W64(e + 0x18, p.def[i]);
        mem.WF(e + 0x70, dur);
        mem.WF(e + 0x2d8, start);
        mem.W8(e + 0x2df, flag);
    }
    void SetTagCounts(Player& p, const std::vector<std::pair<u32, s32>>& entries) {
        const u64 d = entries.empty() ? 0 : Alloc(entries.size() * 0x14);
        for (std::size_t i = 0; i < entries.size(); ++i) {
            mem.W32(d + 0x14 * i, entries[i].first);
            mem.W32(d + 0x14 * i + 4, 0);
            mem.W32(d + 0x14 * i + 8, static_cast<u32>(entries[i].second));
        }
        mem.W64(p.asc + 0xf88, d);
        mem.W32(p.asc + 0xf90, static_cast<u32>(entries.size()));
        mem.W32(p.asc + 0xf94, static_cast<u32>(entries.size()));
    }
    void SetSaveEntries(Player& p, const std::vector<std::pair<u64, s32>>& entries) {
        const u64 d = Alloc(entries.size() * 12 + 16);
        for (std::size_t i = 0; i < entries.size(); ++i) {
            mem.W64(d + 12 * i, entries[i].first);
            mem.W32(d + 12 * i + 8, static_cast<u32>(entries[i].second));
        }
        p.save_vec = d;
        mem.W64(p.save + 0xf8, d);
        mem.W64(p.save + 0x100, d + 12 * entries.size());
    }

    Player BuildPlayer(const std::string& sfx, u64 outer) {
        Player p;
        p.pawn = MakeInst("PlayerCharacter", "PlayerCharacter_C" + sfx, 0x1120, outer);
        p.asc = MakeInst("DungeonsAbilitySystemComponent", "AbilitySystemComponent_0" + sfx, 0x1190, p.pawn);
        p.health_set = MakeInst("HealthAttributeSet", "HealthAttributeSet_0" + sfx, 0x88, p.asc);
        p.item_set = MakeInst("ItemAttributeSet", "ItemAttributeSet_0" + sfx, 0x68, p.asc);
        p.equip = MakeInst("EquipmentComponent", "EquipmentComponent_0" + sfx, 0x1a0, p.pawn);
        p.xpc = MakeInst("PlayerExperienceComponent", "PlayerExperienceComponent_0" + sfx, 0x170, p.pawn);
        p.lazy = MakeInst("CharacterLazySaveComponent", "CharacterLazySaveComponent_0" + sfx, 0x148, p.pawn);
        p.save = MakeInst("CharacterSaveData", "CharacterSaveData_0" + sfx, 0x580, p.lazy);
        static const char* const kSlotNames[4] = {"ArtifactItemSlot1", "ArtifactItemSlot2", "ArtifactItemSlot3", "HealthPotionSlot"};
        static const char* const kTags[4] = {"Cooldown.Slot1", "Cooldown.Slot2", "Cooldown.Slot3", "Cooldown.SlotHealthPotion"};
        for (int i = 0; i < 4; ++i) {
            p.slot[i] = MakeInst("ItemSlot", kSlotNames[i], 0x258, p.pawn);
            p.prov[i] = MakeInst("EffectBasedCooldownProvider", "EffectBasedCooldownProvider_" + std::to_string(i) + sfx, 0x40, p.slot[i]);
            p.tag[i] = Idx(kTags[i]);
            mem.W32(p.prov[i] + 0x38, p.tag[i]);
            mem.W64(p.slot[i] + 0x230, p.prov[i]);
            mem.W8(p.slot[i] + 0x1f8, i < 3 ? 12 : 0);
        }
        p.other_tag = Idx("Status.Other");
        p.arrow = MakeInst("ArrowItemSlot", "ArrowItemSlot_0" + sfx, 0x2b0, p.pawn);
        mem.W32(p.arrow + 0x1fc, 38);
        u32 weak_index = 0;
        mem.Read(p.item_set + 0xc, &weak_index, 4);
        mem.W32(p.arrow + 0x2a8, weak_index); // weak pointer {index, serial}
        mem.W32(p.arrow + 0x2ac, 1);
        // ItemSlot.Instance: artifacts 1 and 2 and the potion hold an ItemInstance with an id, artifact 3 is empty
        static const char* const kIds[4] = {"FireworksArrow", "SOUL_HEALER", nullptr, "HealthPotion"};
        for (int i = 0; i < 4; ++i) {
            if (!kIds[i])
                continue;
            p.inst[i] = MakeInst("ItemInstance", std::string("ItemInstance_") + std::to_string(i) + sfx, 0x4e0, p.slot[i]);
            mem.W32(p.inst[i] + 0x450, Idx(kIds[i]));
            mem.W32(p.inst[i] + 0x454, 0);
            mem.W64(p.slot[i] + 0x208, p.inst[i]);
        }

        mem.W64(p.pawn + 0x8b0, p.asc);
        mem.W64(p.pawn + 0xe68, p.equip);
        mem.W64(p.pawn + 0xe90, p.xpc);
        mem.W64(p.pawn + 0xee0, p.lazy);
        mem.W32(p.xpc + 0x160, 3500);
        mem.W64(p.lazy + 0x100, p.save);
        PutArray(p.equip + 0x130, {p.slot[0], p.slot[1], p.slot[2], p.slot[3]});
        PutArray(p.pawn + 0x310, {p.arrow});
        // OwnedComponents: a TSet, 16-byte elements; one free slot holds two int32 links
        {
            p.owned = Alloc(16 * 9);
            const u64 items[9] = {p.slot[0], p.slot[1], p.slot[2], p.slot[3], p.arrow, p.equip, p.xpc, 0x1000000008ull, p.lazy};
            for (int i = 0; i < 9; ++i) {
                mem.W64(p.owned + 16 * static_cast<u64>(i), items[i]);
                mem.W32(p.owned + 16 * static_cast<u64>(i) + 8, 0xffffffffu);
            }
            mem.W64(p.pawn + 0x2b0, p.owned);
            mem.W32(p.pawn + 0x2b8, 9);
            mem.W32(p.pawn + 0x2bc, 9);
        }
        PutArray(p.asc + 0x188, {p.health_set, p.item_set});
        mem.W64(p.asc + 0xf0, world_obj);
        mem.WF(p.health_set + 0x30, 80.0f);
        mem.WF(p.health_set + 0x34, 120.0f);
        mem.WF(p.item_set + 0x4c, 7.0f);
        mem.WF(p.item_set + 0x50, 100.0f);

        // effects (now = 100)
        p.effects = Alloc(kEffStride * kEffN);
        mem.W64(p.asc + 0x838 + 0xe0, p.effects);
        mem.W32(p.asc + 0x838 + 0xe8, kEffN);
        mem.W32(p.asc + 0x838 + 0xec, kEffN);
        PutEffect(p, 0, 20.0f, 85.0f);        // slot 1, 5 s left
        SetTags(p, 0, 0, {p.tag[0]});
        PutEffect(p, 1, 8.0f, 99.0f);         // slot 2, 7 of 8 s left
        SetTags(p, 1, 1, {p.other_tag, p.tag[1]});
        PutEffect(p, 2, 30.0f, 70.0f);        // slot 3, expired
        SetTags(p, 2, 2, {p.tag[2]});
        PutEffect(p, 3, 10.0f, 99.5f);        // potion, 9.5 of 10 s left
        SetTags(p, 3, 0, {p.tag[3]});
        PutEffect(p, 4, 10.0f, 99.0f);        // not a cooldown of ours
        SetTags(p, 4, 0, {p.other_tag});
        PutEffect(p, 5, 100.0f, 99.0f, 1);    // flagged: skipped although it would read 99 s left
        SetTags(p, 5, 0, {p.tag[0]});
        PutEffect(p, 6, 4.0f, 95.0f);         // slot 1, expired
        SetTags(p, 6, 0, {p.tag[0]});
        PutEffect(p, 7, 20.0f, 90.0f);        // slot 1, 10 s left: the largest remaining wins
        SetTags(p, 7, 0, {p.tag[0]});
        for (int i = 0; i < kEffN; ++i) { // the arrays an effect does not use stay empty but well formed
            for (int a = 0; a < 3; ++a) {
                const u64 hdr = a == 0 ? p.def[i] + 0x2b8 : a == 1 ? p.def[i] + 0x318 : p.EffAddr(i) + 0x18 + 0x178;
                u32 n = 0;
                mem.Read(hdr + 8, &n, 4);
                if (n == 0)
                    PutNames(hdr, {});
            }
        }
        SetTagCounts(p, {{p.tag[0], 1}, {p.tag[1], 1}, {p.tag[2], 0}, {p.tag[3], 1}, {p.other_tag, 5}});
        // emeralds
        SetSaveEntries(p, {{emerald_key + 1, 7}, {emerald_key, 321}, {emerald_key + 2, 9}});
        return p;
    }

    World() {
        names_root = Alloc(0x808);
        names_chunk0 = Alloc(0x20000);
        mem.W64(names_root, names_chunk0);
        mem.W64(main_base + Main::NamesSlot, names_root);
        for (const char* n : {"None", "ByteProperty", "IntProperty", "BoolProperty"})
            AddName(n);
        objarr = main_base + Main::ObjectArray;
        objtable = Alloc(0x100);
        objchunk0 = Alloc(0x18 * 65536);
        mem.W64(objarr + 0x10, objtable);
        mem.W64(objtable, objchunk0);
        mem.W32(objarr + 0x20, 0x200000);
        mem.W32(objarr + 0x24, 0);
        mem.W32(objarr + 0x28, 32);
        mem.W32(objarr + 0x2c, 1);

        // object 0: the /Script/CoreUObject package; objects 1 and 2: the classes "Class" and "Package"
        pkg0 = Alloc(0x80);
        const u64 class_class = Alloc(0x210), class_package = Alloc(0x210);
        cls["Class"] = class_class;
        cls["Package"] = class_package;
        Init(pkg0, class_package, "/Script/CoreUObject", 0);
        Register(pkg0);
        Init(class_class, class_class, "Class", pkg0);
        Register(class_class);
        Init(class_package, class_class, "Package", pkg0);
        Register(class_package);
        for (const char* t : {"Function", "ScriptStruct", "ByteProperty", "IntProperty", "BoolProperty", "FloatProperty", "ObjectProperty", "StructProperty",
                              "ArrayProperty", "Int64Property", "ClassProperty", "EnumProperty", "NameProperty"})
            MakeClass(t, 0, pkg0);

        pkg_engine = Alloc(0x80);
        Init(pkg_engine, class_package, "/Script/Engine", 0);
        Register(pkg_engine);
        pkg_game = Alloc(0x80);
        Init(pkg_game, class_package, "/Script/Dungeons", 0);
        Register(pkg_game);

        const u64 c_object = MakeClass("Object", 0, pkg0);
        const u64 c_actor = MakeClass("Actor", c_object, pkg_engine);
        const u64 c_scene = MakeClass("SceneComponent", c_object, pkg_engine);
        const u64 c_actorcomp = MakeClass("ActorComponent", c_object, pkg_engine);
        const u64 c_pawn = MakeClass("Pawn", c_actor, pkg_engine);
        const u64 c_char = MakeClass("Character", c_pawn, pkg_engine);
        const u64 c_base = MakeClass("BaseCharacter", c_char, pkg_game);
        const u64 c_player = MakeClass("PlayerCharacter", c_base, pkg_game);
        const u64 c_ctrl = MakeClass("Controller", c_actor, pkg_engine);
        const u64 c_pc = MakeClass("PlayerController", c_ctrl, pkg_engine);
        const u64 c_lp = MakeClass("LocalPlayer", c_object, pkg_engine);
        const u64 c_gi = MakeClass("GameInstance", c_object, pkg_engine);
        const u64 c_dgi = MakeClass("DungeonsGameInstance", c_gi, pkg_game);
        const u64 c_lsi = MakeClass("LoadingScreenInitializer", c_object, pkg_game); // the game's loading state; the instances exist but gi.LSInitializer points to none until a test wires it
        const u64 c_gvc = MakeClass("GameViewportClient", c_object, pkg_engine);
        MakeClass("DungeonsGameViewportClient", c_gvc, pkg_game);
        const u64 c_eng = MakeClass("Engine", c_object, pkg_engine);
        MakeClass("World", c_object, pkg_engine);
        const u64 c_attr = MakeClass("AttributeSet", c_object, pkg_engine);
        const u64 c_hset = MakeClass("HealthAttributeSet", c_attr, pkg_game);
        const u64 c_iset = MakeClass("ItemAttributeSet", c_attr, pkg_game);
        const u64 c_ascbase = MakeClass("AbilitySystemComponent", c_actorcomp, pkg_engine);
        MakeClass("DungeonsAbilitySystemComponent", c_ascbase, pkg_game);
        const u64 c_slot = MakeClass("ItemSlot", c_actorcomp, pkg_game);
        MakeClass("ArrowItemSlot", c_slot, pkg_game);
        const u64 c_prov = MakeClass("EffectBasedCooldownProvider", c_object, pkg_game);
        const u64 c_equip = MakeClass("EquipmentComponent", c_actorcomp, pkg_game);
        MakeClass("PlayerExperienceComponent", c_actorcomp, pkg_game);
        const u64 c_ser = MakeClass("CharacterSerializeComponent", c_actorcomp, pkg_game);
        MakeClass("CharacterLazySaveComponent", c_ser, pkg_game);
        const u64 c_save = MakeClass("CharacterSaveData", c_object, pkg_game);
        const u64 c_holder = MakeClass("AttrHolder", c_attr, pkg_game); // a class with an FGameplayAttributeData property (reader tests)
        const u64 c_item = MakeClass("ItemInstance", c_object, pkg_game);
        const u64 c_userwidget = MakeClass("UserWidget", c_object, pkg_engine);
        c_widget = MakeClass("DungeonsHotbarSlotItemSlotLite", c_userwidget, pkg_game);
        mem.W32(c_widget + 0x50, 0x2b0); // UStruct::PropertiesSize
        MakeProp(c_item, "NameProperty", "ItemIdName", 0x450, 8);
        MakeObjProp(c_widget, "ItemSlot", 0x230, c_slot);

        const u64 s_attr = MakeStruct("GameplayAttributeData", pkg_engine);
        MakeProp(s_attr, "FloatProperty", "BaseValue", 0, 4);
        MakeProp(s_attr, "FloatProperty", "CurrentValue", 4, 4);
        const u64 s_tag = MakeStruct("GameplayTag", pkg_engine);
        const u64 s_effects = MakeStruct("ActiveGameplayEffectsContainer", pkg_engine);

        // Actor: a UFunction first, then RootComponent / Owner, then a function again (functions share the chain)
        MakeFunc(c_actor, "K2_GetActorLocation");
        MakeObjProp(c_actor, "Owner", static_cast<u32>(Off::ActorOwner), c_actor);
        MakeFunc(c_actor, "GetOwner");
        MakeObjProp(c_actor, "RootComponent", static_cast<u32>(Off::ActorRoot), c_scene);
        MakeObjProp(c_ctrl, "Pawn", static_cast<u32>(Off::ControllerPawn), c_pawn);
        prop_controller_pawn = last_child[c_ctrl];
        MakeObjProp(c_pc, "AcknowledgedPawn", 0x3b0, c_pawn);
        MakeObjProp(c_lp, "PlayerController", static_cast<u32>(Off::LocalPlayerController), c_pc);
        MakeObjArray(c_gi, "LocalPlayers", static_cast<u32>(Off::InstanceLocalPlayers), c_lp);
        MakeObjProp(c_gvc, "GameInstance", static_cast<u32>(Off::ViewportInstance), c_gi);
        MakeObjProp(c_eng, "GameViewport", static_cast<u32>(Off::EngineViewport), c_gvc);
        // BaseCharacter.AbilitySystem; PlayerCharacter: an int, a bool bitfield and the components of the static analysis
        MakeObjProp(c_base, "AbilitySystem", 0x8b0, c_ascbase);
        MakeProp(c_player, "IntProperty", "Emeralds", 0x400, 4);
        prop_arrows = last_child[c_player];
        const u64 p_flag = MakeProp(c_player, "BoolProperty", "bIsRolling", 0x404, 1);
        mem.W8(p_flag + 0x70, 1);
        mem.W8(p_flag + 0x71, 2);
        mem.W8(p_flag + 0x72, 0x04);
        mem.W8(p_flag + 0x73, 0x04);
        MakeObjProp(c_player, "EquipmentComponent", 0xe68, c_equip);
        MakeObjProp(c_player, "PlayerExperienceComponent", 0xe90, cls["PlayerExperienceComponent"]);
        MakeObjProp(c_player, "CharacterLazySaveComponent", 0xee0, cls["CharacterLazySaveComponent"]);
        MakeObjArray(c_player, "BlueprintCreatedComponents", 0x310, c_actorcomp); // really on Actor; found through the supers
        // ASC
        MakeObjArray(c_ascbase, "SpawnedAttributes", 0x188, c_attr);
        MakeStructProp(c_ascbase, "ActiveGameplayEffects", 0x838, 0x100, s_effects);
        // attribute sets: plain floats
        MakeProp(c_hset, "FloatProperty", "Health", 0x30, 4);
        MakeProp(c_hset, "FloatProperty", "MaxHealth", 0x34, 4);
        MakeProp(c_iset, "FloatProperty", "Souls", 0x4c, 4);
        MakeProp(c_iset, "FloatProperty", "MaxSouls", 0x50, 4);
        MakeStructProp(c_holder, "Data", 0x30, 8, s_attr);
        // item slots, providers, equipment, XP, save data
        MakeProp(c_slot, "EnumProperty", "SlotTypeId", 0x1f8, 1);
        MakeProp(c_slot, "IntProperty", "Count", 0x1fc, 4);
        MakeObjProp(c_slot, "Instance", 0x208, c_object);
        MakeObjProp(c_slot, "CooldownProvider", 0x230, c_prov);
        MakeStructProp(c_prov, "CooldownTag", 0x38, 8, s_tag);
        MakeObjArray(c_equip, "EquipmentSlots", 0x130, c_slot);
        MakeProp(cls["PlayerExperienceComponent"], "IntProperty", "mXp", 0x160, 4);
        MakeObjProp(c_ser, "mSaveData", 0x100, c_save);

        // instances
        engine = MakeInst("Engine", "GameEngine_0", 0x800, pkg_engine);
        viewport = MakeInst("DungeonsGameViewportClient", "DungeonsGameViewportClient_0", 0x100, engine);
        gi = MakeInst("DungeonsGameInstance", "DungeonsGameInstance_0", 0x100, engine);
        MakeObjProp(c_dgi, "LSInitializer", 0xc8, c_lsi);
        MakeProp(c_lsi, "ByteProperty", "LoadingState", 0x2f0, 1);
        ls_a = MakeInst("LoadingScreenInitializer", "LoadingScreenInitializer_0", 0x400, engine);
        ls_b = MakeInst("LoadingScreenInitializer", "LoadingScreenInitializer_1", 0x400, engine);
        not_ls = MakeInst("World", "World_ls", 0x100, engine);
        lp = MakeInst("LocalPlayer", "LocalPlayer_0", 0x100, engine);
        pc = MakeInst("PlayerController", "PlayerController_0", 0x400, engine);
        world_obj = MakeInst("World", "World_0", 0x638, pkg_engine);
        mem.WF(world_obj + 0x528, 100.0f);
        key_obj = Alloc(16);
        mem.W64(key_obj, emerald_key);
        mem.W8(key_obj + 8, 1);
        mem.W64(main_base + Static::EmeraldKeyGlobal, key_obj);
        A = BuildPlayer("", engine);
        for (int i = 0; i < 3; ++i) { // the hotbar widgets: usable (disabled byte 0)
            widget[i] = MakeInst("DungeonsHotbarSlotItemSlotLite", "HotbarSlotLite_" + std::to_string(i), 0x2b0, engine);
            mem.W64(widget[i] + 0x230, A.slot[i]);
        }
        pawn = A.pawn;
        asc = A.asc;
        health_set = A.health_set;
        item_set = A.item_set;
        players = Alloc(16);
        mem.W64(main_base + Main::EngineSlot, engine);
        mem.W64(engine + Off::EngineViewport, viewport);
        mem.W64(viewport + Off::ViewportInstance, gi);
        mem.W64(gi + Off::InstanceLocalPlayers, players);
        mem.W32(gi + Off::InstanceLocalPlayers + 8, 1);
        mem.W32(gi + Off::InstanceLocalPlayers + 12, 4);
        mem.W64(players, lp);
        mem.W64(lp + Off::LocalPlayerController, pc);
        mem.W64(pc + Off::ControllerPawn, pawn);
        mem.W64(pc + 0x3b0, pawn);
        mem.W32(pawn + 0x400, 321);
        mem.W8(pawn + 0x406, 0x04); // bIsRolling: offset 0x404 + byte offset 2
        // pad the name table count past the engine's hardcoded names
        name_count_floor = 700;
        mem.W32(names_root + 0x800, std::max<u32>(next_name, name_count_floor));
    }

    EdenDsmodHostApi Host(Ctx& ctx) { return MakeHost(ctx, main_base, kGoodBuild, sizeof kGoodBuild); }
};

static Reflection MakeReflection(const EdenDsmodHostApi& host) {
    Reflection r;
    Roots roots;
    CHECK(FixedRoots(host, roots));
    CHECK(r.Attach(host, roots));
    return r;
}

// ---- tests -------------------------------------------------------------------------------------------------------
static void TestBuildGate() {
    u8 id[32] = {};
    std::memcpy(id, kGoodBuild, 16);
    CHECK(BuildIdMatches(id, 32));
    u8 half[32] = {};
    std::memcpy(half, kGoodBuild, 8);
    CHECK(BuildIdMatches(half, 32)); // a host that only knows the first 8 bytes
    u8 bad[32];
    std::memcpy(bad, id, 32);
    bad[0] ^= 1;
    CHECK(!BuildIdMatches(bad, 32));
    std::memcpy(bad, id, 32);
    bad[20] = 1;
    CHECK(!BuildIdMatches(bad, 32)); // junk past the 16 bytes
    std::memcpy(bad, id, 32);
    bad[10] ^= 0xff;
    CHECK(!BuildIdMatches(bad, 32)); // second half of the ID differs
    CHECK(!BuildIdMatches(nullptr, 32));
    CHECK(!BuildIdMatches(id, 4));
    const u8 zero[32] = {};
    CHECK(!BuildIdMatches(zero, 32));

    CHECK(BuildHexMatches("13F573E3017996E41E3018A128EA6944"));
    CHECK(BuildHexMatches("13f573e3017996e41e3018a128ea6944"));
    CHECK(BuildHexMatches("13F573E3017996E41E3018A128EA69440000000000000000000000000000000"
                          "0"));
    CHECK(BuildHexMatches("13F573E3017996E4"));
    CHECK(BuildHexMatches("13F573E3017996E40000000000000000"));
    CHECK(!BuildHexMatches("13F573E3017996E41E3018A128EA6945"));
    CHECK(!BuildHexMatches("13F573E3017996E41E3018A128EA694400000000000000000000000000000001"));
    CHECK(!BuildHexMatches("B0EFB225B0EFB225B0EFB225B0EFB225"));
    CHECK(!BuildHexMatches("13F573E3017996E"));  // odd length
    CHECK(!BuildHexMatches("13F573E3"));         // too short
    CHECK(!BuildHexMatches("13F573E3017996EZ")); // not hex
    CHECK(!BuildHexMatches(nullptr));

    Ctx ctx;
    World w;
    ctx.mem = &w.mem;
    EdenDsmodHostApi host = w.Host(ctx);
    Roots roots;
    CHECK(FixedRoots(host, roots));
    CHECK(roots.names_slot == w.main_base + 0x86d4438 && roots.object_array == w.main_base + 0x86da9d8 && roots.engine_slot == w.main_base + 0x8def788);
    host.build_id[3] ^= 1;
    CHECK(!FixedRoots(host, roots));
    CHECK(roots.names_slot == 0);
    host = w.Host(ctx);
    host.main_base = 0;
    CHECK(!FixedRoots(host, roots));
}

static void TestNames() {
    Ctx ctx;
    World w;
    ctx.mem = &w.mem;
    EdenDsmodHostApi host = w.Host(ctx);
    Reflection r = MakeReflection(host);

    CHECK(r.NamesReady());
    CHECK(r.Name(0) == "None");
    CHECK(r.Name(1) == "ByteProperty" && r.Name(2) == "IntProperty" && r.Name(3) == "BoolProperty");
    CHECK(r.NameCount() == 700);
    u32 stored = 99;
    bool wide = true;
    CHECK(r.NameEntryFlags(2, stored, wide) && stored == 2 && !wide);

    // FName display: number is suffix + 1
    const u32 foo = w.AddName("Foo");
    CHECK(r.FName(foo, 0) == "Foo");
    CHECK(r.FName(foo, 1) == "Foo_0");
    CHECK(r.FName(foo, 4) == "Foo_3");
    CHECK(r.FName(0xFFFFFF, 0).empty());

    // wide entry: ASCII kept, the rest '?'
    const u32 wide_idx = 650;
    {
        const u64 e = w.Alloc(0xc + 12);
        w.mem.W64(e, 0);
        w.mem.W32(e + 8, (wide_idx << 1) | 1);
        const u16 chars[6] = {'W', 'i', 0x4E2D, 'e', 0, 0};
        w.mem.Write(e + 0xc, chars, sizeof chars);
        w.SetEntry(wide_idx, e);
    }
    CHECK(r.Name(wide_idx) == "Wi?e");
    CHECK(r.NameEntryFlags(wide_idx, stored, wide) && wide && stored == wide_idx);

    // an entry that stores another index: counted by default, rejected in strict mode
    w.PutName(651, "Mismatch", false, 5);
    CHECK(r.Name(651) == "Mismatch");
    CHECK(r.stats().name_index_mismatch == 1);
    Reflection strict = MakeReflection(host);
    strict.SetStrictNameIndex(true);
    CHECK(strict.Name(651).empty());

    // unterminated within the cap, exactly at the cap, control byte, high byte
    w.PutName(652, std::string(1100, 'A'), false, 652);
    CHECK(r.Name(652).empty());
    w.PutName(653, std::string(1024, 'B'), false, 653);
    CHECK(r.Name(653).size() == 1024);
    w.PutName(654, std::string("ab\x01" "c"), false, 654);
    CHECK(r.Name(654).empty());
    w.PutName(655, std::string("ab\xC3"), false, 655);
    CHECK(r.Name(655).empty());

    // a name that ends on the last byte of the last mapped page, and one that runs into an unmapped page
    {
        const u64 page = 0x70000000, e = page + 0xFF0;
        w.mem.Map(page, 1);
        w.mem.W64(e, 0);
        w.mem.W32(e + 8, 656u << 1);
        w.mem.W8(e + 0xc, 'E');
        w.mem.W8(e + 0xd, 'd');
        w.mem.W8(e + 0xe, 0);
        w.SetEntry(656, e);
        CHECK(r.Name(656) == "Ed");
        const u64 page2 = 0x71000000, e2 = page2 + 0xFF0;
        w.mem.Map(page2, 1);
        w.mem.W64(e2, 0);
        w.mem.W32(e2 + 8, 657u << 1);
        for (int i = 0; i < 4; ++i)
            w.mem.W8(e2 + 0xc + i, static_cast<u8>('A' + i));
        w.SetEntry(657, e2);
        CHECK(r.Name(657).empty());
    }
    CHECK(r.Name(658).empty());   // null entry pointer
    CHECK(r.Name(700).empty());   // at the count
    CHECK(r.Name(0xFFFFFFFFu).empty());

    // an oversized count invalidates the table
    w.mem.W32(w.names_root + 0x800, 0x7fffffff);
    Reflection big = MakeReflection(host);
    CHECK(big.NameCount() == 0 && big.Name(1).empty());
    w.mem.W32(w.names_root + 0x800, 700);

    // the chunk boundary: name 16384 + 5 lives in chunk 1
    w.mem.W32(w.names_root + 0x800, 20000);
    w.PutName(16389, "InChunkOne", false, 16389);
    Reflection r3 = MakeReflection(host);
    CHECK(r3.Name(16389) == "InChunkOne");
    w.mem.W32(w.names_root + 0x800, 700);

    // a null root, then an implausible one
    {
        Ctx c2;
        World w2;
        c2.mem = &w2.mem;
        EdenDsmodHostApi h2 = w2.Host(c2);
        w2.mem.W64(w2.main_base + Main::NamesSlot, 0);
        Reflection rn = MakeReflection(h2);
        CHECK(!rn.NamesReady() && rn.Name(0).empty() && rn.NameCount() == 0);
        CHECK(!rn.SelfCheck().CoreOk());
        w2.mem.W64(w2.main_base + Main::NamesSlot, 0x1235);
        Reflection ru = MakeReflection(h2);
        CHECK(!ru.NamesReady());
        w2.mem.W64(w2.main_base + Main::NamesSlot, 0x7fffff0000); // plausible but unmapped
        Reflection rm = MakeReflection(h2);
        CHECK(rm.NamesReady() && rm.Name(0).empty());
    }
    CHECK(!w.mem.wrote);
}

static void IndexAll(Reflection& r) {
    for (int i = 0; i < 10000 && !r.IndexStep(4096, 10000000); ++i) {
    }
    CHECK(r.IndexDone());
}

static void TestObjects() {
    Ctx ctx;
    World w;
    ctx.mem = &w.mem;
    EdenDsmodHostApi host = w.Host(ctx);
    Reflection r = MakeReflection(host);

    CHECK(r.ObjectCount() == w.next_obj);
    const u64 o0 = r.Object(0);
    CHECK(o0 == w.pkg0);
    ObjectHeader h;
    CHECK(r.ReadHeader(o0, h) && h.index == 0 && h.cls == w.cls["Package"]);
    CHECK(r.ObjectName(o0) == "/Script/CoreUObject" && r.ClassName(o0) == "Package");
    CHECK(r.Object(-1) == 0 && r.Object(r.ObjectCount()) == 0);
    CHECK(r.OuterPath(w.pawn) == "/Script/Engine.GameEngine_0:PlayerCharacter_C");
    CHECK(r.OuterPath(w.pkg0) == "/Script/CoreUObject");
    CHECK(r.VerifyObject(w.pawn) && r.VerifyObject(w.pkg0));
    CHECK(!r.VerifyObject(0) && !r.VerifyObject(0x1235) && !r.VerifyObject(0x7fffff0000));

    CHECK(r.InstanceIsA(w.pawn, "Pawn") && r.InstanceIsA(w.pawn, "Actor") && r.InstanceIsA(w.pawn, "Object") && r.InstanceIsA(w.pawn, "PlayerCharacter"));
    CHECK(!r.InstanceIsA(w.pawn, "Controller") && !r.InstanceIsA(0, "Pawn"));

    // an object whose InternalIndex is not its slot
    const u64 fake = w.MakeInst("Actor", "Fake", 0x40, w.pkg_engine);
    w.mem.W32(fake + 0xc, 3);
    CHECK(!r.VerifyObject(fake));
    w.mem.W32(fake + 0xc, 0xFFFFFFFFu);
    CHECK(!r.VerifyObject(fake));
    // a freed slot
    ObjectHeader hh;
    CHECK(r.ReadHeader(w.health_set, hh));
    w.mem.W64(w.objchunk0 + 0x18 * static_cast<u64>(hh.index), 0);
    CHECK(r.Object(hh.index) == 0 && !r.VerifyObject(w.health_set));
    w.mem.W64(w.objchunk0 + 0x18 * static_cast<u64>(hh.index), w.health_set);
    CHECK(r.VerifyObject(w.health_set));

    // hostile counts
    w.mem.W32(w.objarr + 0x24, 0x40000000);
    CHECK(r.ObjectCount() == 0 && r.Object(0) == 0);
    w.mem.W32(w.objarr + 0x24, 0xFFFFFFFFu);
    CHECK(r.ObjectCount() == 0);
    w.mem.W32(w.objarr + 0x24, static_cast<u32>(w.next_obj));

    // a cyclic Super chain ends
    const u64 ca = w.MakeClass("CycA", 0, w.pkg0), cb = w.MakeClass("CycB", ca, w.pkg0);
    w.mem.W64(ca + 0x40, cb);
    CHECK(!r.ClassIsA(ca, "Nothing"));
    CHECK(r.stats().cycles >= 1);
    CHECK(r.ClassIsA(cb, "CycA"));
    CHECK(!w.mem.wrote);
}

static void TestIndex() {
    Ctx ctx;
    World w;
    ctx.mem = &w.mem;
    EdenDsmodHostApi host = w.Host(ctx);
    Reflection r = MakeReflection(host);
    CHECK(!r.IndexStep(100, -1) && r.IndexCursor() == 0); // no budget, no progress
    int steps = 0;
    while (!r.IndexStep(7, 10000000) && steps < 1000)
        ++steps;
    CHECK(r.IndexDone() && steps > 3);
    CHECK(r.FindClass("Actor") == w.cls["Actor"]);
    CHECK(r.FindClass("PlayerCharacter") == w.cls["PlayerCharacter"]);
    CHECK(r.FindStruct("GameplayAttributeData") == w.cls["S:GameplayAttributeData"]);
    CHECK(r.FindClass("Nope") == 0 && r.FindClass("GameplayAttributeData") == 0 && r.FindStruct("Actor") == 0);
    CHECK(r.IndexedClasses() > 20);

    // resume: new objects are picked up; a second "Actor" is counted, the first one stays
    const u64 actor = w.cls["Actor"]; // MakeClass overwrites the map entry with the duplicate
    const u64 dup = w.MakeClass("Actor", 0, w.pkg0);
    const u64 late = w.MakeClass("LateClass", 0, w.pkg0);
    IndexAll(r);
    CHECK(r.FindClass("LateClass") == late);
    CHECK(r.FindClass("Actor") == actor && r.FindClass("Actor") != dup);
    CHECK(r.stats().duplicate_classes == 1);
    // an object whose InternalIndex disagrees with its slot is skipped and counted
    const u64 bad = w.MakeClass("BadIndex", 0, w.pkg0);
    w.mem.W32(bad + 0xc, 5);
    IndexAll(r);
    CHECK(r.FindClass("BadIndex") == 0 && r.stats().index_mismatch == 1);
    CHECK(!w.mem.wrote);
}

static void TestProperties() {
    Ctx ctx;
    World w;
    ctx.mem = &w.mem;
    EdenDsmodHostApi host = w.Host(ctx);
    Reflection r = MakeReflection(host);
    IndexAll(r);

    const u64 actor = r.FindClass("Actor");
    std::vector<std::string> names;
    CHECK(r.WalkProperties(actor, false, [&](const PropInfo& p) {
        names.push_back(p.name);
        return true;
    }));
    CHECK((names == std::vector<std::string>{"Owner", "RootComponent"})); // the two UFunction entries are skipped
    names.clear();
    CHECK(r.WalkProperties(actor, false, [&](const PropInfo& p) {
        names.push_back(p.name);
        return false;
    }));
    CHECK(names.size() == 1);

    PropInfo p;
    CHECK(r.FindProperty(w.cls["PlayerCharacter"], "RootComponent", p)); // found in a super class
    CHECK(p.offset == 0x158 && p.type == "ObjectProperty" && p.has_extra && p.extra == w.cls["SceneComponent"] && p.owner == actor);
    CHECK(r.DescribeExtra(p) == "SceneComponent");
    CHECK(!r.FindProperty(w.cls["PlayerCharacter"], "NoSuchProperty", p));

    const auto off = r.FindPropertyOffset("Controller", "Pawn");
    CHECK(off && *off == 0x360);
    u64 before = w.mem.reads;
    CHECK(r.FindPropertyOffset("Controller", "Pawn") == off);
    CHECK(w.mem.reads == before); // cached
    CHECK(!r.FindPropertyOffset("Controller", "NoSuchProp"));
    before = w.mem.reads;
    CHECK(!r.FindPropertyOffset("Controller", "NoSuchProp"));
    CHECK(w.mem.reads == before); // the negative result is cached too
    CHECK(!r.FindPropertyOffset("NoSuchClass", "x"));

    const auto flag = r.FindPropertyInfo("PlayerCharacter", "bIsRolling");
    CHECK(flag && flag->type == "BoolProperty" && flag->bool_byte_offset == 2 && flag->bool_byte_mask == 4 && flag->bool_field_mask == 4 && flag->offset == 0x404);
    if (flag) {
        CHECK(r.ReadBoolProp(w.pawn, *flag) == std::optional<bool>(true));
        w.mem.W8(w.pawn + 0x406, 0);
        CHECK(r.ReadBoolProp(w.pawn, *flag) == std::optional<bool>(false));
        w.mem.W8(w.pawn + 0x406, 0x04);
    }
    const auto em = r.FindPropertyInfo("PlayerCharacter", "Emeralds");
    CHECK(em && !r.ReadBoolProp(w.pawn, *em).has_value());

    const auto health = r.FindPropertyInfo("AttrHolder", "Data");
    CHECK(health && health->type == "StructProperty" && health->has_extra && health->extra == w.cls["S:GameplayAttributeData"]);
    if (health) {
        CHECK(r.DescribeExtra(*health) == "GameplayAttributeData");
        PropInfo f;
        CHECK(r.FindProperty(health->extra, "CurrentValue", f) && f.offset == 4 && f.type == "FloatProperty");
    }
    const auto players = r.FindPropertyInfo("GameInstance", "LocalPlayers");
    CHECK(players && players->type == "ArrayProperty" && r.DescribeExtra(*players) == "ObjectProperty:LocalPlayer");

    // hostile: a cyclic Next chain, a garbage head pointer, an unmapped head pointer, an impossible property
    const u64 cyc = w.MakeClass("CycleClass", 0, w.pkg0);
    const u64 pa = w.MakeProp(cyc, "IntProperty", "PA", 0x10, 4), pb = w.MakeProp(cyc, "IntProperty", "PB", 0x18, 4);
    w.mem.W64(pb + 0x28, pa);
    int visited = 0;
    CHECK(!r.WalkProperties(cyc, false, [&](const PropInfo&) {
        ++visited;
        return true;
    }));
    CHECK(visited == 2 && r.stats().cycles >= 1);
    const u64 garbage = w.MakeClass("GarbageHead", 0, w.pkg0);
    w.mem.W64(garbage + 0x48, 0x1235);
    CHECK(!r.WalkProperties(garbage, false, [](const PropInfo&) { return true; }));
    const u64 unmapped = w.MakeClass("UnmappedHead", 0, w.pkg0);
    w.mem.W64(unmapped + 0x48, 0x7fffff0000);
    CHECK(!r.WalkProperties(unmapped, false, [](const PropInfo&) { return true; }));
    const u64 odd = w.MakeClass("OddProp", 0, w.pkg0);
    w.MakeProp(odd, "IntProperty", "ZeroSize", 0x10, 0);
    w.MakeProp(odd, "IntProperty", "Fine", 0x14, 4);
    names.clear();
    CHECK(!r.WalkProperties(odd, false, [&](const PropInfo& q) {
        names.push_back(q.name);
        return true;
    }));
    CHECK((names == std::vector<std::string>{"Fine"}));
    // a cyclic Super chain
    const u64 s1 = w.MakeClass("SupA", 0, w.pkg0), s2 = w.MakeClass("SupB", s1, w.pkg0);
    w.MakeProp(s1, "IntProperty", "OnlyInA", 0x20, 4);
    w.mem.W64(s1 + 0x40, s2);
    CHECK(r.FindProperty(s2, "OnlyInA", p));
    CHECK(!r.FindProperty(s2, "Missing", p));
    CHECK(!r.WalkProperties(s2, true, [](const PropInfo&) { return true; }));
    // a chain longer than the cap
    const u64 longc = w.MakeClass("LongChain", 0, w.pkg0);
    for (int i = 0; i < kMaxChain + 10; ++i)
        w.MakeProp(longc, "IntProperty", "L" + std::to_string(i), 0x10, 4);
    visited = 0;
    CHECK(!r.WalkProperties(longc, false, [&](const PropInfo&) {
        ++visited;
        return true;
    }));
    CHECK(visited == kMaxChain);
    CHECK(!w.mem.wrote);
}

static void TestTypedReads() {
    Ctx ctx;
    World w;
    ctx.mem = &w.mem;
    EdenDsmodHostApi host = w.Host(ctx);
    Reflection r = MakeReflection(host);

    const u64 at = w.Alloc(64);
    TArrayHeader a;
    w.mem.W64(at, 0x40001000);
    w.mem.W32(at + 8, 2);
    w.mem.W32(at + 12, 4);
    CHECK(r.ReadTArray(at, a) && a.data == 0x40001000 && a.num == 2 && a.max == 4);
    w.mem.W32(at + 8, 0xFFFFFFFFu);
    CHECK(!r.ReadTArray(at, a));
    w.mem.W32(at + 8, 5); // num > max
    CHECK(!r.ReadTArray(at, a));
    w.mem.W32(at + 8, 2);
    w.mem.W32(at + 12, 0x7fffffff); // oversized
    CHECK(!r.ReadTArray(at, a));
    w.mem.W32(at + 12, 4);
    w.mem.W64(at, 0); // elements but no data
    CHECK(!r.ReadTArray(at, a));
    w.mem.W32(at + 8, 0);
    CHECK(r.ReadTArray(at, a) && a.num == 0);

    // FString: UTF-16 "Hi", num counts the terminator
    const u64 str = w.Alloc(32);
    const u16 hi[3] = {'H', 'i', 0};
    w.mem.Write(str, hi, sizeof hi);
    w.mem.W64(at, str);
    w.mem.W32(at + 8, 3);
    w.mem.W32(at + 12, 3);
    std::string s;
    CHECK(r.ReadFString(at, s) && s == "Hi");
    w.mem.W32(at + 8, 2); // length disagrees with the terminator
    w.mem.W32(at + 12, 3);
    CHECK(!r.ReadFString(at, s));
    w.mem.W32(at + 8, 5000);
    w.mem.W32(at + 12, 5000);
    CHECK(!r.ReadFString(at, s));
    w.mem.W64(at, 0);
    w.mem.W32(at + 8, 0);
    w.mem.W32(at + 12, 0);
    CHECK(r.ReadFString(at, s) && s.empty());

    CHECK(r.ReadFName(w.pawn + 0x18, s) && s == "PlayerCharacter_C");
    CHECK(!r.ReadFName(0x7fffff0000, s));

    u64 p = 1;
    w.mem.W64(at + 16, 0);
    CHECK(r.ReadPtr(at + 16, p) && p == 0);
    w.mem.W64(at + 16, 0x1235);
    CHECK(!r.ReadPtr(at + 16, p) && p == 0);
    w.mem.W64(at + 16, 0x40001000);
    CHECK(r.ReadPtr(at + 16, p) && p == 0x40001000);
    CHECK(!r.ReadPtr(0x7fffff0000, p));
    u32 v = 0;
    float f = 0;
    CHECK(!r.Read(0, &v, 4) && !r.Read(at, &v, 0) && !r.Read(at, &v, kMaxRead + 1) && !r.Read(~u64{0} - 3, &v, 8));
    w.mem.WF(at + 24, 2.5f);
    CHECK(r.ReadF32(at + 24, f) && f == 2.5f);

    // torn read: the value changes between the two samples
    const u64 addr = w.pawn + 0x400;
    int n = 0;
    w.mem.hook = [&](u64 a2, std::size_t) {
        if (a2 == addr && ++n == 2)
            w.mem.W32(addr, 999);
    };
    CHECK(!r.Stable(addr, v));
    CHECK(r.stats().torn == 1);
    w.mem.hook = nullptr;
    CHECK(r.Stable(addr, v) && v == 999);
    CHECK(!w.mem.wrote);
}

static void TestChain() {
    Ctx ctx;
    World w;
    ctx.mem = &w.mem;
    EdenDsmodHostApi host = w.Host(ctx);
    {
        Reflection r = MakeReflection(host);
        IndexAll(r);
        const ChainOffsets o = r.ResolveChainOffsets();
        for (int i = 0; i < ChainOffsets::kN; ++i)
            CHECK(o.by_name[i] && !o.mismatch[i]);
        CHECK(o.value[0] == 0x750 && o.value[1] == 0x78 && o.value[2] == 0x38 && o.value[3] == 0x30 && o.value[4] == 0x360);
        const PlayerChain c = r.WalkPlayerChain(o);
        CHECK(c.ok() && c.engine == w.engine && c.viewport == w.viewport && c.game_instance == w.gi && c.local_player == w.lp && c.controller == w.pc &&
              c.pawn == w.pawn && c.local_player_count == 1 && c.local_players == w.players);
    }
    {
        // before the class index exists the fixed offsets are used and the chain still walks
        Reflection r = MakeReflection(host);
        const ChainOffsets o = r.ResolveChainOffsets();
        for (int i = 0; i < ChainOffsets::kN; ++i)
            CHECK(!o.by_name[i]);
        CHECK(r.WalkPlayerChain(o).ok());
    }
    Reflection r = MakeReflection(host);
    IndexAll(r);
    const ChainOffsets o = r.ResolveChainOffsets();
    // each link broken in turn
    w.mem.W64(w.main_base + Main::EngineSlot, 0);
    CHECK(r.WalkPlayerChain(o).failed_at == "engine");
    w.mem.W64(w.main_base + Main::EngineSlot, w.engine);
    w.mem.W64(w.engine + 0x750, w.pc); // the wrong class
    CHECK(r.WalkPlayerChain(o).failed_at == "viewport");
    w.mem.W64(w.engine + 0x750, w.viewport);
    w.mem.W32(w.gi + 0x40, 0);
    CHECK(r.WalkPlayerChain(o).failed_at == "local_players");
    w.mem.W32(w.gi + 0x40, 1);
    w.mem.W64(w.pc + 0x360, 0);
    const PlayerChain np = r.WalkPlayerChain(o);
    CHECK(np.failed_at == "pawn" && np.pawn == 0 && np.controller == w.pc);
    w.mem.W64(w.pc + 0x360, w.engine); // a non-pawn object
    CHECK(r.WalkPlayerChain(o).failed_at == "pawn");
    w.mem.W64(w.pc + 0x360, 0x1235); // implausible
    CHECK(r.WalkPlayerChain(o).failed_at == "pawn");
    w.mem.W64(w.pc + 0x360, w.pawn);
    CHECK(r.WalkPlayerChain(o).ok());

    // the pawn pointer changes between the two reads
    int n = 0;
    w.mem.hook = [&](u64 a, std::size_t) {
        if (a == w.pc + 0x360 && ++n == 2)
            w.mem.W64(w.pc + 0x360, w.engine);
    };
    CHECK(r.WalkPlayerChain(o).failed_at == "pawn" && r.stats().torn >= 1);
    w.mem.hook = nullptr;
    w.mem.W64(w.pc + 0x360, w.pawn);

    // by-name differs from the fixed offset: flagged, and the by-name value is used
    w.mem.W32(w.prop_controller_pawn + 0x44, 0x364);
    Reflection r2 = MakeReflection(host);
    IndexAll(r2);
    const ChainOffsets o2 = r2.ResolveChainOffsets();
    CHECK(o2.by_name[4] && o2.mismatch[4] && o2.value[4] == 0x364);
    CHECK(o2.Describe().find("MISMATCH") != std::string::npos);
    CHECK(r2.WalkPlayerChain(o2).failed_at == "pawn");
    // the cross-check item reports it; the core list does not depend on it
    bool chain_item_failed = false;
    for (const CheckItem& it : r2.SelfCheck().items)
        chain_item_failed = chain_item_failed || (it.id == "chain_offsets" && !it.pass);
    CHECK(chain_item_failed);
    w.mem.W32(w.prop_controller_pawn + 0x44, 0x360);
    CHECK(!w.mem.wrote);
}

static void TestInstanceSearch() {
    Ctx ctx;
    World w;
    ctx.mem = &w.mem;
    EdenDsmodHostApi host = w.Host(ctx);
    Reflection r = MakeReflection(host);
    IndexAll(r);
    CHECK(r.FindInstanceOf(w.pawn, "HealthAttributeSet", 3, 300) == w.health_set);
    CHECK(r.FindInstanceOf(w.pawn, "ItemAttributeSet", 3, 300) == w.item_set);
    CHECK(r.FindInstanceOf(w.pawn, "HealthAttributeSet", 1, 300) == 0); // too shallow
    CHECK(r.FindInstanceOf(w.pawn, "HealthAttributeSet", 3, 2) == 0);   // node cap
    CHECK(r.FindInstanceOf(w.pawn, "Pawn", 0, 1) == w.pawn);
    CHECK(r.FindInstanceOf(w.pawn, "DoesNotExist", 3, 300) == 0);
    CHECK(r.FindInstanceOf(0, "Pawn", 3, 300) == 0 && r.FindInstanceOf(0x1235, "Pawn", 3, 300) == 0);
    // a cycle in the graph: the attribute array holds the pawn again
    const u64 spawned = [&] {
        u64 p = 0;
        r.Get(w.asc + 0x188, p);
        return p;
    }();
    w.mem.W64(w.A.slot[0] + 0x208, 0); // the slots hold the item set as well; take those paths away
    w.mem.W64(w.A.slot[1] + 0x208, 0);
    w.mem.W64(spawned + 8, w.pawn);
    CHECK(r.FindInstanceOf(w.pawn, "ItemAttributeSet", 3, 300) == 0);
    w.mem.W64(spawned + 8, w.item_set);
    // an oversized array header is refused
    w.mem.W32(w.asc + 0x190, 0x7fffffff);
    CHECK(r.FindInstanceOf(w.pawn, "HealthAttributeSet", 3, 300) == 0);
    w.mem.W32(w.asc + 0x190, 2);
    CHECK(r.FindInstanceOf(w.pawn, "HealthAttributeSet", 3, 300) == w.health_set);
    CHECK(!w.mem.wrote);
}

static const CheckItem* Find(const SelfCheckResult& r, const char* id) {
    for (const CheckItem& i : r.items)
        if (i.id == id)
            return &i;
    return nullptr;
}

static void TestSelfCheck() {
    Ctx ctx;
    World w;
    ctx.mem = &w.mem;
    EdenDsmodHostApi host = w.Host(ctx);
    {
        Reflection r = MakeReflection(host);
        IndexAll(r);
        const SelfCheckResult res = r.SelfCheck();
        if (!res.CoreOk() || res.Passed(false) != res.Total(false))
            std::printf("%s", res.Details().c_str());
        CHECK(res.CoreOk() && res.Passed(false) == res.Total(false));
        CHECK(res.Total(true) == 9 && res.Summary().rfind("PASS 9/9 core", 0) == 0);
    }
    {
        Reflection r = MakeReflection(host); // no class index yet
        const SelfCheckResult res = r.SelfCheck();
        CHECK(!res.CoreOk() && Find(res, "class_found") && !Find(res, "class_found")->pass);
        CHECK(Find(res, "names_root")->pass && res.Summary().rfind("FAIL", 0) == 0);
    }
    {
        // name 0 is not "None"
        u64 chunk = 0, entry = 0;
        w.mem.Read(w.names_root, &chunk, 8);
        w.mem.Read(chunk, &entry, 8);
        w.mem.W8(entry + 0xc, 'X');
        Reflection r = MakeReflection(host);
        IndexAll(r);
        const SelfCheckResult res = r.SelfCheck();
        CHECK(!res.CoreOk() && !Find(res, "name0_none")->pass && Find(res, "name1_byte")->pass);
        w.mem.W8(entry + 0xc, 'N');
    }
    {
        // object 0 is not a /Script/ package
        u64 o0 = w.pkg0;
        w.mem.W32(o0 + 0x18, w.Idx("Transient"));
        Reflection r = MakeReflection(host);
        IndexAll(r);
        CHECK(!Find(r.SelfCheck(), "obj0_script_package")->pass);
        w.mem.W32(o0 + 0x18, w.Idx("/Script/CoreUObject"));
    }
    {
        // an InternalIndex that does not match its slot
        u64 o3 = 0;
        w.mem.Read(w.objchunk0 + 0x18 * 3, &o3, 8);
        w.mem.W32(o3 + 0xc, 77);
        Reflection r = MakeReflection(host);
        IndexAll(r);
        CHECK(!Find(r.SelfCheck(), "internal_index")->pass);
        w.mem.W32(o3 + 0xc, 3);
    }
    {
        // ObjectProperty class pointer at +0x70: an instance instead of a class, then null
        Reflection r0 = MakeReflection(host);
        IndexAll(r0);
        const auto root = r0.FindPropertyInfo("Actor", "RootComponent");
        CHECK(root.has_value());
        w.mem.W64(root->address + 0x70, w.pawn);
        {
            Reflection r = MakeReflection(host);
            IndexAll(r);
            const SelfCheckResult res = r.SelfCheck();
            const CheckItem* it = Find(res, "objprop_class_0x70");
            CHECK(it && !it->pass);
        }
        // A null class pointer on one row does not fail the check while another row still shows the constant is right
        // (all rows share Off::ObjectPropClass); only when every row is null does it fail, with "null" in the detail.
        const auto owner = r0.FindPropertyInfo("Actor", "Owner");
        const auto pawnp = r0.FindPropertyInfo("Controller", "Pawn");
        CHECK(owner.has_value() && pawnp.has_value());
        w.mem.W64(root->address + 0x70, 0);
        {
            Reflection r = MakeReflection(host);
            IndexAll(r);
            const SelfCheckResult res = r.SelfCheck();
            const CheckItem* it = Find(res, "objprop_class_0x70");
            CHECK(it && it->pass);
        }
        w.mem.W64(owner->address + 0x70, 0);
        w.mem.W64(pawnp->address + 0x70, 0);
        {
            Reflection r = MakeReflection(host);
            IndexAll(r);
            const SelfCheckResult res = r.SelfCheck();
            const CheckItem* it = Find(res, "objprop_class_0x70");
            CHECK(it && !it->pass && it->detail.find("null") != std::string::npos);
        }
        w.mem.W64(owner->address + 0x70, w.cls["Actor"]);
        w.mem.W64(pawnp->address + 0x70, w.cls["Pawn"]);
        w.mem.W64(root->address + 0x70, w.cls["SceneComponent"]);
    }
    {
        Reflection r = MakeReflection(host);
        IndexAll(r);
        CHECK(r.SelfCheck().CoreOk());
    }
    CHECK(!w.mem.wrote);
}

static bool LogHas(const Capture& c, const std::string& part) {
    for (const std::string& l : c.logs)
        if (l.find(part) != std::string::npos)
            return true;
    return false;
}

// TestModule ran on the wall clock. The module's passes have time budgets (McdUe::NowUs), so on a slow run (the sanitizer build, a busy machine) a pass ended early, the first
// resolution of health failed and the next one came 60 samples later: mcd.health was published after sample 4 in about half of the runs and after sample 133 in the others, and the test
// read it after 120. A clock that never advances ends no budget.
// The unit tests of the HUD reader and the hider run with a clock that never advances: no time budget ever ends a step, so the tests do not depend on how fast
// the machine (or an ASan build) is. The tests of the budgets themselves inject a clock that charges time per read (TestSectionBudgets).
struct ConstClock {
    ConstClock() { McdUe::SetTestClock([] { return McdUe::s64{5000000}; }); }
    ~ConstClock() { McdUe::SetTestClock({}); }
};
static void TestModule() {
    ConstClock const_clock;
    Ctx ctx;
    World w;
    ctx.mem = &w.mem;
    EdenDsmodHostApi host = w.Host(ctx);
    const EdenDsmodModuleApi* api = eden_dsmod_get_module(EDEN_DSMOD_MODULE_ABI_VERSION, EDEN_DSMOD_MODULE_ABI_HASH);
    CHECK(api && api->title_id == UINT64_C(0x01006C100EC08000));
    CHECK(eden_dsmod_get_module(EDEN_DSMOD_MODULE_ABI_VERSION, 1) == nullptr);
    CHECK(api->supports_build("13F573E3017996E41E3018A128EA6944") == EDEN_DSMOD_TRUE);
    CHECK(api->supports_build("B0EFB225B0EFB225B0EFB225B0EFB225") == EDEN_DSMOD_FALSE);

    void* inst = api->create(&host, "{\"mcd_discover\":[\"PlayerCharacter\",\"HealthAttributeSet\",\"NoSuchClass\"]}");
    CHECK(inst != nullptr);
    for (int i = 0; i < 120; ++i)
        api->sample(inst, &host);
    const Capture& c = ctx.cap;
    CHECK(c.text.at("mcd.state") == "Running");
    CHECK(c.text.at("mcd.check").rfind("PASS 9/9 core", 0) == 0);
    CHECK(c.i64.at("mcd.build_ok") == 1 && c.i64.at("mcd.chain.ok") == 1);
    CHECK(c.addr.at("mcd.pawn") == w.pawn && c.text.at("mcd.pawn.class") == "PlayerCharacter");
    CHECK(c.f64.at("mcd.health") == 80.0 && c.f64.at("mcd.max_health") == 120.0);
    CHECK(c.f64.at("mcd.souls") == 7.0 && c.i64.at("mcd.emeralds") == 321);
    CHECK(c.text.at("mcd.health.src") == "HealthAttributeSet.Health" && c.i64.count("mcd.health.unconfirmed") == 0);
    CHECK(c.i64.at("mcd.level") == 4 && c.i64.at("mcd.arrows") == 38);
    CHECK(LogHas(c, "disc PlayerCharacter.Emeralds IntProperty off=0x400"));
    CHECK(LogHas(c, "disc HealthAttributeSet.Health FloatProperty off=0x30"));
    CHECK(LogHas(c, "disc NoSuchClass: class not found"));
    CHECK(c.text.count("mcd.disc.props") == 1 && c.text.at("mcd.disc.progress") == "3/3");
    CHECK(LogHas(c, "health <- HealthAttributeSet.Health"));
    // values follow the game
    w.mem.WF(w.health_set + 0x30, 55.0f);
    for (int i = 0; i < 12; ++i)
        api->sample(inst, &host);
    CHECK(ctx.cap.f64.at("mcd.health") == 55.0);
    // the pawn goes away: the values are dropped
    w.mem.W64(w.pc + 0x360, 0);
    for (int i = 0; i < 20; ++i)
        api->sample(inst, &host);
    CHECK(ctx.cap.i64.at("mcd.chain.ok") == 0);
    api->destroy(inst);

    // a different build: refused, and no guest read at all
    {
        Ctx c2;
        World w2;
        c2.mem = &w2.mem;
        u8 other[16] = {0xB0, 0xEF, 0xB2, 0x25};
        EdenDsmodHostApi h2 = MakeHost(c2, w2.main_base, other, sizeof other);
        const u64 reads_before = w2.mem.reads;
        void* i2 = api->create(&h2, nullptr);
        CHECK(i2 != nullptr);
        for (int i = 0; i < 10; ++i)
            api->sample(i2, &h2);
        CHECK(c2.cap.i64.at("mcd.build_ok") == 0 && c2.cap.text.at("mcd.state").rfind("Refused", 0) == 0);
        CHECK(w2.mem.reads == reads_before && c2.cap.f64.count("mcd.health") == 0);
        api->destroy(i2);
    }
    // the name table does not exist yet, and appears later
    {
        Ctx c3;
        World w3;
        c3.mem = &w3.mem;
        EdenDsmodHostApi h3 = w3.Host(c3);
        w3.mem.W64(w3.main_base + Main::NamesSlot, 0);
        void* i3 = api->create(&h3, nullptr);
        for (int i = 0; i < 40; ++i)
            api->sample(i3, &h3);
        CHECK(c3.cap.text.at("mcd.state") == "Waiting for the engine's name table");
        w3.mem.W64(w3.main_base + Main::NamesSlot, w3.names_root);
        for (int i = 0; i < 150; ++i)
            api->sample(i3, &h3);
        CHECK(c3.cap.text.at("mcd.state") == "Running" && c3.cap.f64.at("mcd.health") == 80.0);
        api->destroy(i3);
        CHECK(!w3.mem.wrote);
    }
    CHECK(!w.mem.wrote);
}

// ===================================================================================================================
// HUD tests: level curve, cooldown arithmetic, the Hud reader (slots, effects, arrows, emeralds), hostile inputs, and the module
// ===================================================================================================================
static bool IsDiagSafe(const std::string& s) {
    for (std::size_t i = 0; i < s.size(); ++i) {
        const char c = s[i];
        const bool ok = (c >= '0' && c <= '9') || (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || c == ' ';
        if (!ok)
            return false;
    }
    return s.find("  ") == std::string::npos && (s.empty() || (s.front() != ' ' && s.back() != ' '));
}

static void TestXpCurve() {
    CHECK(XpTableCount() == kXpTableSize && kXpTableSize == 1666);
    CHECK(XpThreshold(0) == 500 && XpThreshold(1) == 1600 && XpThreshold(2) == 3300 && XpThreshold(3) == 5600 && XpThreshold(4) == 8500);
    CHECK(XpThreshold(1665) == 833000000 && XpThreshold(1666) == 0 && XpThreshold(~std::size_t{0}) == 0);
    bool closed = true; // t[k] = 500 + 1100 k + 300 k (k - 1)
    for (std::size_t k = 0; k < kXpTableSize; ++k) {
        const s64 kk = static_cast<s64>(k);
        closed = closed && XpThreshold(k) == 500 + 1100 * kk + 300 * kk * (kk - 1);
    }
    CHECK(closed);
    struct G {
        s64 xp;
        s32 level;
        s64 start, end;
        s32 pm;
    };
    // golden values printed by cooldown-xp/xp.py
    const G golden[] = {
        {0, 1, 0, 500, 0},           {499, 1, 0, 500, 998},         {500, 2, 500, 1600, 0},       {1599, 2, 500, 1600, 999},
        {1600, 3, 1600, 3300, 0},    {3299, 3, 1600, 3300, 999},    {3300, 4, 3300, 5600, 0},     {3500, 4, 3300, 5600, 86},
        {5599, 4, 3300, 5600, 999},  {5600, 5, 5600, 8500, 0},      {832999999, 1666, 832000500, 833000000, 999},
        {833000000, 1667, 833000000, 834000000, 0},                 {833999999, 1667, 833000000, 834000000, 999},
        {834000000, 1668, 834000000, 835000000, 0},                 {834999999, 1668, 834000000, 835000000, 999},
        {835000000, 1669, 835000000, 836000000, 0},                 {2147483647, 2981, 2147000000, 2148000000, 483},
    };
    for (const G& g : golden) {
        const XpLevel l = LevelFromXp(g.xp);
        CHECK(l.valid && l.level == g.level && l.start == g.start && l.end == g.end && l.progress_pm == g.pm);
    }
    // 500 -> level 2, 1,600 -> level 3, 3,300 -> level 4, and the boundaries around every threshold
    CHECK(LevelFromXp(500).level == 2 && LevelFromXp(1600).level == 3 && LevelFromXp(3300).level == 4);
    bool edges = true;
    for (std::size_t k = 0; k < kXpTableSize; ++k) {
        const s64 t = XpThreshold(k);
        edges = edges && LevelFromXp(t - 1).level == static_cast<s32>(k + 1) && LevelFromXp(t).level == static_cast<s32>(k + 2) &&
                LevelFromXp(t + 1).level == static_cast<s32>(k + 2) && LevelFromXp(t - 1).progress_pm <= 999 && LevelFromXp(t).progress_pm == 0;
    }
    CHECK(edges);
    // a brute-force reference for the first levels, and the invariants everywhere
    bool brute = true;
    for (s64 xp = 0; xp <= 40000; ++xp) {
        s32 n = 1;
        for (std::size_t k = 0; k < kXpTableSize && XpThreshold(k) <= xp; ++k)
            ++n;
        const XpLevel l = LevelFromXp(xp);
        brute = brute && l.valid && l.level == n && l.start <= xp && xp < l.end && l.progress_pm >= 0 && l.progress_pm <= 999;
    }
    CHECK(brute);
    bool mono = true;
    s32 last = 0;
    for (s64 xp = 0; xp <= INT32_MAX; xp += 99991) {
        const XpLevel l = LevelFromXp(xp);
        mono = mono && l.valid && l.level >= last && l.start <= xp && xp < l.end && l.progress_pm >= 0 && l.progress_pm <= 999;
        last = l.level;
    }
    CHECK(mono);
    // the region past the table: 1,000,000 XP per level
    CHECK(LevelFromXp(834000000 + 1000000 * 100).level == 1668 + 100 && LevelFromXp(834000000 + 1000000 * 100 - 1).level == 1668 + 99);
    // garbage
    CHECK(!LevelFromXp(-1).valid && !LevelFromXp(INT32_MIN).valid && !LevelFromXp(static_cast<s64>(INT32_MAX) + 1).valid);
    CHECK(!LevelFromXp(INT64_MIN).valid && !LevelFromXp(INT64_MAX).valid);
    CHECK(!LevelFromXp(-1).valid && LevelFromXp(-1).level == 0 && LevelFromXp(-1).progress_pm == 0);
}

static void TestCooldownMath() {
    float rem = -1;
    CHECK(CooldownRemaining(100.0f, 90.0f, 20.0f, rem) && rem == 10.0f);
    CHECK(CooldownRemaining(100.0f, 70.0f, 30.0f, rem) && rem == 0.0f); // expired
    CHECK(CooldownRemaining(100.0f, 100.0f, 10.0f, rem) && rem == 10.0f);
    CHECK(CooldownRemaining(100.0f, 100.5f, 10.0f, rem) && rem == 10.0f); // a start a little ahead of the clock clamps to the duration
    CHECK(CooldownRemaining(100.0f, 0.0f, 5.0f, rem) && rem == 0.0f);
    const float nan = std::numeric_limits<float>::quiet_NaN(), inf = std::numeric_limits<float>::infinity();
    CHECK(!CooldownRemaining(100.0f, 90.0f, nan, rem) && rem == 0.0f);
    CHECK(!CooldownRemaining(100.0f, 90.0f, -5.0f, rem));
    CHECK(!CooldownRemaining(100.0f, 90.0f, 0.0f, rem));
    CHECK(!CooldownRemaining(100.0f, 90.0f, inf, rem) && !CooldownRemaining(100.0f, 90.0f, -inf, rem));
    CHECK(!CooldownRemaining(100.0f, 90.0f, 2e6f, rem));
    CHECK(!CooldownRemaining(nan, 90.0f, 20.0f, rem) && !CooldownRemaining(inf, 90.0f, 20.0f, rem) && !CooldownRemaining(-1.0f, 0.0f, 20.0f, rem));
    CHECK(!CooldownRemaining(2e9f, 90.0f, 20.0f, rem));
    CHECK(!CooldownRemaining(100.0f, nan, 20.0f, rem) && !CooldownRemaining(100.0f, inf, 20.0f, rem) && !CooldownRemaining(100.0f, -1.0f, 20.0f, rem));
    CHECK(!CooldownRemaining(100.0f, 102.0f, 20.0f, rem) && !CooldownRemaining(100.0f, 500.0f, 20.0f, rem));
    CHECK(PermilleRemaining(10.0f, 20.0f) == 500 && PermilleRemaining(7.0f, 8.0f) == 875 && PermilleRemaining(9.5f, 10.0f) == 950);
    CHECK(PermilleRemaining(0.001f, 20.0f) == 1); // any time left never reads as ready
    CHECK(PermilleRemaining(20.0f, 20.0f) == 1000 && PermilleRemaining(30.0f, 20.0f) == 1000);
    CHECK(PermilleRemaining(0.0f, 20.0f) == 0 && PermilleRemaining(-1.0f, 20.0f) == 0);
    CHECK(PermilleRemaining(nan, 20.0f) == 0 && PermilleRemaining(5.0f, nan) == 0 && PermilleRemaining(5.0f, 0.0f) == 0 && PermilleRemaining(5.0f, -1.0f) == 0);
    CHECK(PermilleRemaining(inf, 20.0f) == 0 && PermilleRemaining(5.0f, inf) == 0);
}

static void TestDiagSafe() {
    CHECK(DiagSafe("a(b)=c_d [e] 'f'") == "a b c d e f");
    CHECK(DiagSafe("  ((x))  ") == "x");
    CHECK(DiagSafe("").empty() && DiagSafe("()[]").empty());
    CHECK(DiagSafe("PASS 9/9 core, 2/3 extra | names_root=ok") == "PASS 9 9 core 2 3 extra names root ok");
    CHECK(DiagSafe("abcdefghij", 4).size() == 4);
    CHECK(IsDiagSafe(DiagSafe("\x01\xff\n\t weird \"text\"")));
}

// A reader with the class index built and the HUD field names resolved, over a fresh world.
struct Rig {
    ConstClock const_clock;
    Ctx ctx;
    World w;
    EdenDsmodHostApi host{};
    Reflection r;
    Hud hud{r};
    u64 sample = 1;
    explicit Rig(bool resolve = true) {
        ctx.mem = &w.mem;
        host = w.Host(ctx);
        Roots roots;
        FixedRoots(host, roots);
        r.Attach(host, roots);
        IndexAll(r);
        if (resolve)
            hud.ResolveOffsets();
    }
    Rig(const Rig&) = delete;
    Rig& operator=(const Rig&) = delete;
    void Reindex() {
        r = Reflection();
        Roots roots;
        FixedRoots(host, roots);
        r.Attach(host, roots);
        IndexAll(r);
    }
    void Set(u64 pawn) { hud.SetPawn(pawn, w.pc); }
    void Run(int n) {
        for (int i = 0; i < n; ++i)
            hud.Tick(sample++);
    }
    // enough samples for every held value to expire
    void Expire() { Run(60); }
};

// Effects 5 (flagged to be skipped) and 6 (expired) of the fixture also carry slot 1's tag. Tests that want "no effect carries
// the tag at all" take them away first; with them present the same situation is the benign class "skip" / "lag".
static void NoDecoys(World& w) {
    for (const int e : {5, 6})
        for (int a = 0; a < 3; ++a)
            w.SetTags(w.A, e, a, {});
}

static void TestHudHappy() {
    Rig g;
    World& w = g.w;
    Hud& h = g.hud;
    CHECK(w.next_name < 640); // the fixture must not collide with the names the name tests place at 650 and up
    CHECK(h.offsets().resolved && h.offsets().Mismatches() == 0 && h.offsets().BadTypes() == 0);
    CHECK(h.offsets().Describe() == "all by name and equal to the static offsets");
    CHECK(h.offsets().f[F_AscEffects].value == 0x838 && h.offsets().f[F_SlotCount].value == 0x1fc && h.offsets().f[F_BpComps].value == 0x310);
    CHECK(!h.Cooldown(0) && !h.Arrows() && !h.Emeralds() && !h.Present(0));
    g.Set(w.pawn);
    g.Run(40);
    CHECK(h.StructureComplete() && h.pawn() == w.pawn);
    CHECK(h.Cooldown(0) == 500 && h.Cooldown(1) == 875 && h.Cooldown(2) == 0 && h.Cooldown(3) == 950);
    CHECK(h.Present(0) == true && h.Present(1) == true && h.Present(2) == false && !h.Present(3) && !h.Present(-1));
    CHECK(h.Arrows() == 38 && h.Emeralds() == 321 && h.EmeraldStatus() == "ok");
    // which array carried each tag (bit0 Def+0x2b8, bit1 Def+0x318, bit2 spec+0x178)
    CHECK(h.ArrayMask(0) == 1 && h.ArrayMask(1) == 2 && h.ArrayMask(2) == 4 && h.ArrayMask(3) == 1 && h.ArrayMask(9) == 0);
    for (int i = 0; i < 4; ++i)
        CHECK(h.CooldownSource(i) == 1 && !h.Disagree(i));
    CHECK(h.stats().ack == 1 && h.stats().disagree == 0 && h.stats().walk_fail == 0 && h.stats().walks >= 6);
    CHECK(h.stats().effects_skipped >= 1 && h.stats().effects_expired >= 2 && h.stats().slot_name_mismatch == 0 && h.stats().slot_type_mismatch == 0);
    CHECK(!h.Cooldown(4) && !h.Cooldown(-1));
    CHECK(h.HolderAttrSet("HealthAttributeSet") == w.health_set && h.HolderAttrSet("ItemAttributeSet") == w.item_set && h.HolderAttrSet("Nothing") == 0);
    CHECK(h.HolderPawnMember("PlayerExperienceComponent") == w.A.xpc && h.HolderPawnMember("Emeralds") == 0 && h.HolderPawnMember("NoSuch") == 0);
    const HudCheck hc = h.Check();
    auto state = [&](const char* id) {
        for (const HudCheckItem& i : hc.items)
            if (i.id == id)
                return i.state;
        return CheckState::Fail;
    };
    CHECK(state("offsets_by_name") == CheckState::Ok && state("asc_is_pawn_asc") == CheckState::Ok && state("slots_found") == CheckState::Ok);
    CHECK(state("tag_array") == CheckState::Ok && state("tag_count") == CheckState::Ok && state("emerald_key") == CheckState::Ok);
    CHECK(state("arrow_slot") == CheckState::Manual && state("xp_curve") == CheckState::Manual);
    CHECK(IsDiagSafe(hc.Summary()) && IsDiagSafe(h.DiagStructure()) && IsDiagSafe(h.DiagCooldown()) && IsDiagSafe(h.offsets().Describe()));
    CHECK(hc.Details().find("xp_curve") != std::string::npos);

    // the clock moves on: the same effects, less time left
    w.mem.WF(w.world_obj + 0x528, 105.0f);
    g.Run(12);
    CHECK(h.Cooldown(0) == 250 && h.Cooldown(1) == 250 && h.Cooldown(2) == 0 && h.Cooldown(3) == 450);
    w.mem.WF(w.world_obj + 0x528, 130.0f); // everything expired; the game drops the effects and the counts together
    w.SetTagCounts(w.A, {});
    g.Run(12);
    CHECK(h.Cooldown(0) == 0 && h.Cooldown(1) == 0 && h.Cooldown(3) == 0);
    // an effect appears: the remaining time of the largest one is used
    w.mem.WF(w.world_obj + 0x528, 100.0f);
    w.SetTagCounts(w.A, {{w.A.tag[0], 1}, {w.A.tag[1], 1}, {w.A.tag[3], 1}});
    g.Run(12);
    CHECK(h.Cooldown(0) == 500);
    // arrows track the game, slot 3 gets an item
    w.mem.W32(w.A.arrow + 0x1fc, 12);
    w.mem.W64(w.A.slot[2] + 0x208, w.item_set);
    g.Run(12);
    CHECK(h.Arrows() == 12 && h.Present(2) == true);
    // the values never write guest memory
    CHECK(!w.mem.wrote);
}

static void TestHudTagArrays() {
    // the cooldown tag in each of the three arrays in turn, then in two at once
    for (int which = 0; which < 3; ++which) {
        Rig g;
        World& w = g.w;
        for (int e = 0; e < kEffN; ++e)
            for (int a = 0; a < 3; ++a)
                w.SetTags(w.A, e, a, {});
        w.SetTags(w.A, 7, which, {w.A.tag[0]}); // effect 7: slot 1, 10 s left
        g.Set(w.pawn);
        g.Run(40);
        CHECK(g.hud.Cooldown(0) == 500 && g.hud.ArrayMask(0) == (1 << which) && g.hud.CooldownSource(0) == 1 && !g.hud.Disagree(0));
        CHECK(g.hud.Check().items.size() >= 6);
    }
    Rig g;
    World& w = g.w;
    for (int e = 0; e < kEffN; ++e)
        for (int a = 0; a < 3; ++a)
            w.SetTags(w.A, e, a, {});
    w.SetTags(w.A, 7, 0, {w.A.other_tag, w.A.tag[0]});
    w.SetTags(w.A, 7, 2, {w.A.tag[0], w.A.tag[1]});
    g.Set(w.pawn);
    g.Run(40);
    // in earlier versions the confirmed array (spec+0x178) is searched first and the Def arrays only for a tag it did not carry in that
    // effect: slot 1's tag is in a and c here, so only c is recorded (it was 5 when every array was scanned)
    CHECK(g.hud.ArrayMask(0) == 4 && g.hud.ArrayMask(1) == 4 && g.hud.Cooldown(0) == 500);
    CHECK(g.hud.stats().fallback_hits == 0);
    // an effect that is expired, or skipped by its flag, still shows which array carries the tag, but only an active one counts
    CHECK(!w.mem.wrote);
}

static void TestHudTagCountFallback() {
    {
        // the effect walk cannot run (no world): the tag counts decide, yes or no
        Rig g;
        World& w = g.w;
        w.mem.W64(w.A.asc + 0xf0, 0);
        g.Set(w.pawn);
        g.Run(40);
        CHECK(g.hud.Cooldown(0) == 1000 && g.hud.Cooldown(1) == 1000 && g.hud.Cooldown(2) == 0 && g.hud.Cooldown(3) == 1000);
        CHECK(g.hud.CooldownSource(0) == 2 && g.hud.stats().walk_fail > 0 && g.hud.stats().disagree == 0);
        const HudCheck hc = g.hud.Check();
        bool asc_fail = false;
        for (const HudCheckItem& i : hc.items)
            asc_fail = asc_fail || (i.id == "asc_is_pawn_asc" && i.state == CheckState::Fail);
        CHECK(asc_fail);
    }
    {
        // the two disagree both ways
        Rig g;
        World& w = g.w;
        w.SetTagCounts(w.A, {{w.A.tag[0], 0}, {w.A.tag[1], 1}, {w.A.tag[2], 1}, {w.A.tag[3], 1}});
        g.Set(w.pawn);
        g.Run(40);
        CHECK(g.hud.Cooldown(0) == 500 && g.hud.Disagree(0) && g.hud.CooldownSource(0) == 1); // effect running, count says no: the walk wins
        // slot 3: the count says cooling and its only effect is expired but still in the container: that is expiry lag, ready and no
        // disagreement
        CHECK(g.hud.Cooldown(2) == 0 && !g.hud.Disagree(2) && g.hud.CooldownSource(2) == 1 && g.hud.stats().count_lag > 0);
        CHECK(!g.hud.Disagree(1) && !g.hud.Disagree(3) && g.hud.stats().disagree > 0);
        bool count_fail = false;
        for (const HudCheckItem& i : g.hud.Check().items)
            count_fail = count_fail || (i.id == "tag_count" && i.state == CheckState::Fail);
        CHECK(count_fail);
    }
    {
        // both sources die after having worked: the values expire instead of staying
        Rig g;
        World& w = g.w;
        g.Set(w.pawn);
        g.Run(40);
        CHECK(g.hud.Cooldown(0) == 500);
        w.mem.W64(w.A.asc + 0xf0, 0);
        w.mem.W32(w.A.asc + 0xf90, 0x7fffffff);
        g.Run(10);
        CHECK(g.hud.Cooldown(0) == 500); // still within the hold time
        g.Expire();
        CHECK(!g.hud.Cooldown(0) && !g.hud.Cooldown(1) && !g.hud.Cooldown(2) && !g.hud.Cooldown(3));
        CHECK(g.hud.stats().count_fail > 0 && g.hud.Present(0) == true); // presence is a separate read and still works
        // and they come back
        w.mem.W64(w.A.asc + 0xf0, w.world_obj);
        w.mem.W32(w.A.asc + 0xf90, 5);
        g.Run(12);
        CHECK(g.hud.Cooldown(0) == 500);
    }
}

static void TestHudHostileEffects() {
    const float nan = std::numeric_limits<float>::quiet_NaN(), inf = std::numeric_limits<float>::infinity();
    auto fresh = [](Rig& g) {
        g.Set(g.w.pawn);
        g.Run(40);
    };
    // bad timing in effect 7 (the 10 s one): it is ignored, effect 0 (5 s left) is used
    {
        const float bad_dur[] = {nan, -5.0f, 0.0f, inf, -inf, 2e6f, 1e30f};
        for (const float d : bad_dur) {
            Rig g;
            g.w.mem.WF(g.w.A.EffAddr(7) + 0x70, d);
            fresh(g);
            CHECK(g.hud.Cooldown(0) == 250 && g.hud.stats().effects_bad > 0 && !g.hud.Disagree(0));
        }
        const float bad_start[] = {nan, -1.0f, 500.0f, inf, 1e30f};
        for (const float s : bad_start) {
            Rig g;
            g.w.mem.WF(g.w.A.EffAddr(7) + 0x2d8, s);
            fresh(g);
            CHECK(g.hud.Cooldown(0) == 250 && g.hud.stats().effects_bad > 0);
        }
    }
    {
        // every slot-1 effect is garbage: no match, the count says cooling -> yes/no, flagged as a disagreement
        Rig g;
        g.w.mem.WF(g.w.A.EffAddr(7) + 0x70, nan);
        g.w.mem.WF(g.w.A.EffAddr(0) + 0x70, nan);
        NoDecoys(g.w);
        fresh(g);
        CHECK(g.hud.Cooldown(0) == 1000 && g.hud.Disagree(0) && g.hud.CooldownSource(0) == 2);
    }
    {
        // garbage and cyclic Def pointers: the array in the spec still works, the Def ones are skipped
        const u64 defs[] = {0x1235, 0x7fffff0000ull, 0};
        for (const u64 d : defs) {
            Rig g;
            g.w.mem.W64(g.w.A.EffAddr(7) + 0x18, d);
            g.w.mem.W64(g.w.A.EffAddr(0) + 0x18, d);
            NoDecoys(g.w);
            fresh(g);
            CHECK(g.hud.Cooldown(0) == 1000 && g.hud.Disagree(0)); // tags were in the Def arrays: nothing found, the count decides
            CHECK(g.hud.Cooldown(2) == 0 && g.hud.ArrayMask(2) == 4);   // slot 3 has its tag in the spec array
        }
        Rig g;
        g.w.mem.W64(g.w.A.EffAddr(7) + 0x18, g.w.A.EffAddr(7)); // Def points at the effect itself
        g.w.mem.W64(g.w.A.EffAddr(0) + 0x18, g.w.A.EffAddr(0));
        NoDecoys(g.w);
        fresh(g);
        CHECK(g.hud.Cooldown(0) == 1000 && g.hud.Disagree(0));
        // the Def is another effect's Def: it matches that one's tags
        Rig g2;
        g2.w.mem.W64(g2.w.A.EffAddr(7) + 0x18, g2.w.A.def[1]); // slot 2's definition: the tag array B holds slot 2's tag
        fresh(g2);
        CHECK(g2.hud.Cooldown(0) == 250 && g2.hud.Cooldown(1) == 500); // effect 7 now counts for slot 2 and has the most time left
    }
    {
        // hostile tag arrays: absurd counts, wild data pointers, unmapped data
        struct Hdr {
            u64 data;
            u32 num, max;
        };
        const Hdr hdrs[] = {{0x1235, 1, 1}, {0x7fffff0000ull, 1, 1}, {0, 5, 5}, {0x40000000, 0x7fffffff, 0x7fffffff}, {0x40000000, 100, 100}, {0x40000000, 5, 2}, {0x40000000, 0xffffffffu, 0xffffffffu}};
        for (const Hdr& hd : hdrs) {
            Rig g;
            const u64 at = g.w.A.def[7] + 0x2b8, at0 = g.w.A.def[0] + 0x2b8;
            for (const u64 a : {at, at0}) {
                g.w.mem.W64(a, hd.data);
                g.w.mem.W32(a + 8, hd.num);
                g.w.mem.W32(a + 12, hd.max);
            }
            NoDecoys(g.w);
            fresh(g);
            CHECK(g.hud.Cooldown(0) == 1000 && g.hud.Disagree(0)); // the arrays are refused, the count decides
            CHECK(g.hud.Cooldown(1) == 875);                        // other effects are not affected
        }
    }
    {
        // the container itself: oversized and negative counts, garbage data pointers, no cap overrun
        const u32 counts[] = {kMaxEffects + 1, 100000, 0x7fffffff, 0xffffffffu, 0x80000000u};
        for (const u32 n : counts) {
            Rig g;
            g.w.mem.W32(g.w.A.asc + 0x838 + 0xe8, n);
            fresh(g);
            CHECK(g.hud.stats().walk_oversize > 0 && g.hud.stats().walk_fail > 0 && g.hud.CooldownSource(0) == 2 && g.hud.Cooldown(0) == 1000);
        }
        const u64 datas[] = {0x1235, 0x7fffff0000ull, 0, 3};
        for (const u64 d : datas) {
            Rig g;
            g.w.mem.W64(g.w.A.asc + 0x838 + 0xe0, d);
            fresh(g);
            CHECK(g.hud.stats().walk_fail > 0 && g.hud.CooldownSource(0) == 2);
        }
        // the count is at the cap but the memory ends after two effects: reads fail, the walk gives up, nothing overruns
        Rig g;
        const u64 page = 0x72000000;
        g.w.mem.Map(page, 0x1000);
        g.w.mem.W64(g.w.A.asc + 0x838 + 0xe0, page + 0x1000 - 2 * 0x378);
        g.w.mem.W32(g.w.A.asc + 0x838 + 0xe8, kMaxEffects);
        fresh(g);
        CHECK(g.hud.stats().walk_fail > 0 && g.hud.stats().effects_bad > 8 && g.hud.CooldownSource(0) == 2);
    }
    {
        // the world: not a World, NaN or negative or huge time, unreadable
        const u64 worlds[] = {0, 0x1235, 0x7fffff0000ull};
        for (const u64 wp : worlds) {
            Rig g;
            g.w.mem.W64(g.w.A.asc + 0xf0, wp);
            fresh(g);
            CHECK(g.hud.stats().walk_fail > 0 && g.hud.CooldownSource(0) == 2);
        }
        Rig g;
        g.w.mem.W64(g.w.A.asc + 0xf0, g.w.pawn); // an object of another class
        fresh(g);
        CHECK(g.hud.stats().walk_fail > 0);
        const float times[] = {nan, -1.0f, inf, 2e9f};
        for (const float t : times) {
            Rig g2;
            g2.w.mem.WF(g2.w.world_obj + 0x528, t);
            fresh(g2);
            CHECK(g2.hud.stats().walk_fail > 0 && g2.hud.CooldownSource(0) == 2);
        }
    }
    {
        // a torn read: effect 7 changes between the two samples of its block
        Rig g;
        const u64 e7 = g.w.A.EffAddr(7);
        int n = 0;
        g.w.mem.hook = [&](u64 a, std::size_t sz) {
            if (a <= e7 && e7 < a + sz && ++n == 2) // the group read or the effect's own read: the second one
                g.w.mem.WF(e7 + 0x70, 5.0f); // now expired
        };
        fresh(g);
        g.w.mem.hook = nullptr;
        CHECK(g.hud.stats().torn_effects >= 1 && g.hud.Cooldown(0) == 250);
        // a torn tag array
        Rig g2;
        const u64 arr = g2.w.A.def[7] + 0x2b8;
        u64 data = 0;
        g2.w.mem.Read(arr, &data, 8);
        int m = 0;
        g2.w.mem.hook = [&](u64 a, std::size_t) {
            if (a == data && ++m == 2)
                g2.w.mem.W32(data, g2.w.A.other_tag);
        };
        fresh(g2);
        g2.w.mem.hook = nullptr;
        CHECK(g2.hud.stats().torn_effects >= 1);
    }
    {
        // an effect that is cyclic in memory: the array of effects is the same effect over and over
        Rig g;
        const u64 e0 = g.w.A.EffAddr(0);
        g.w.mem.W64(g.w.A.asc + 0x838 + 0xe0, e0);
        g.w.mem.W32(g.w.A.asc + 0x838 + 0xe8, 4);
        fresh(g);
        CHECK(g.hud.Cooldown(0) == 250); // effect 0 counted four times (stride 0x378: the others are the next real effects)
    }
    {
        // the flagged effect would read 990 and must stay ignored; clearing the flag brings it in
        Rig g;
        fresh(g);
        CHECK(g.hud.Cooldown(0) == 500);
        g.w.mem.W8(g.w.A.EffAddr(5) + 0x2df, 0);
        g.Run(12);
        CHECK(g.hud.Cooldown(0) == 990);
    }
}

static void TestHudSlots() {
    auto go = [](Rig& g) {
        g.Set(g.w.pawn);
        g.Run(400);
    };
    {
        // slot 2 does not exist anywhere
        Rig g;
        World& w = g.w;
        w.PutArray(w.A.equip + 0x130, {w.A.slot[0], w.A.slot[2], w.A.slot[3]});
        w.mem.W64(w.A.owned + 16, 0);
        go(g);
        CHECK(!g.hud.Cooldown(1) && !g.hud.Present(1) && !g.hud.StructureComplete());
        CHECK(g.hud.Cooldown(0) == 500 && g.hud.Cooldown(3) == 950 && g.hud.Present(0) == true);
        CHECK(g.hud.stats().resolves >= 2);
        bool fail = false;
        for (const HudCheckItem& i : g.hud.Check().items)
            fail = fail || (i.id == "slots_found" && i.state == CheckState::Fail);
        CHECK(fail);
    }
    {
        // the provider is gone: found by object name, but then there is no tag to match
        Rig g;
        g.w.mem.W64(g.w.A.slot[2] + 0x230, 0);
        go(g);
        CHECK(!g.hud.Cooldown(2) && g.hud.Present(2) == false && g.hud.StructureComplete() && g.hud.Cooldown(0) == 500);
        // the tag name cannot be read: same
        Rig g2;
        g2.w.mem.W32(g2.w.A.prov[0] + 0x38, 0x7ffffff);
        go(g2);
        CHECK(!g2.hud.Cooldown(0) && g2.hud.Present(0) == true && g2.hud.Cooldown(1) == 875);
    }
    {
        // the tag says slot 1, the object name says something else: the tag wins and the mismatch is counted
        Rig g;
        g.w.mem.W32(g.w.A.slot[0] + 0x18, g.w.Idx("RenamedSlot"));
        g.w.mem.W8(g.w.A.slot[0] + 0x1f8, 7);
        go(g);
        CHECK(g.hud.Cooldown(0) == 500 && g.hud.stats().slot_name_mismatch >= 1 && g.hud.stats().slot_type_mismatch >= 1);
    }
    {
        // two objects claim slot 1: the first found stays (equipment slots come first)
        Rig g;
        World& w = g.w;
        const u64 dup = w.MakeInst("ItemSlot", "ArtifactItemSlot1", 0x258, w.A.pawn);
        const u64 prov = w.MakeInst("EffectBasedCooldownProvider", "EffectBasedCooldownProvider_dup", 0x40, dup);
        w.mem.W32(prov + 0x38, w.A.tag[0]);
        w.mem.W64(dup + 0x230, prov);
        w.PutArray(w.A.pawn + 0x310, {dup, w.A.arrow});
        w.mem.W64(dup + 0x208, 0); // the duplicate is empty; the real one holds an item
        go(g);
        CHECK(g.hud.Present(0) == true && g.hud.Cooldown(0) == 500);
    }
    {
        // components only through OwnedComponents (equipment list empty, blueprint list empty)
        Rig g;
        g.w.mem.W32(g.w.A.equip + 0x138, 0);
        g.w.mem.W32(g.w.A.pawn + 0x318, 0);
        go(g);
        CHECK(g.hud.StructureComplete() && g.hud.Cooldown(1) == 875 && g.hud.Arrows() == 38);
        // only through the equipment list and the blueprint list (OwnedComponents empty or garbage)
        const u32 nums[] = {0, 0x7fffffff, 100000};
        for (const u32 n : nums) {
            Rig g2;
            g2.w.mem.W32(g2.w.A.pawn + 0x2b8, n);
            go(g2);
            CHECK(g2.hud.StructureComplete() && g2.hud.Cooldown(1) == 875 && g2.hud.Arrows() == 38);
        }
        // only through the blueprint list: slots and arrow both there
        Rig g3;
        g3.w.mem.W32(g3.w.A.pawn + 0x2b8, 0);
        g3.w.mem.W32(g3.w.A.equip + 0x138, 0);
        g3.w.PutArray(g3.w.A.pawn + 0x310, {g3.w.A.slot[0], g3.w.A.slot[1], g3.w.A.slot[2], g3.w.A.slot[3], g3.w.A.arrow});
        go(g3);
        CHECK(g3.hud.StructureComplete() && g3.hud.Cooldown(3) == 950);
    }
    {
        // no arrow slot anywhere; and arrows that are not numbers
        Rig g;
        g.w.mem.W32(g.w.A.pawn + 0x318, 0);
        g.w.mem.W64(g.w.A.owned + 16 * 4, 0);
        go(g);
        CHECK(!g.hud.Arrows() && !g.hud.StructureComplete() && g.hud.Cooldown(0) == 500);
        bool fail = false;
        for (const HudCheckItem& i : g.hud.Check().items)
            fail = fail || (i.id == "arrow_slot" && i.state == CheckState::Fail);
        CHECK(fail);
        const u32 counts[] = {0xffffffffu, 0x80000000u, 100001u, 0x7fffffffu};
        for (const u32 c : counts) {
            Rig g2;
            g2.w.mem.W32(g2.w.A.arrow + 0x1fc, c);
            go(g2);
            CHECK(!g2.hud.Arrows());
        }
        Rig g3; // an invalid weak pointer: the game's Count is not meaningful yet: nothing is reported until the pointer has been valid
        g3.w.mem.W32(g3.w.A.arrow + 0x2ac, 0);
        go(g3);
        bool weak_text = false;
        for (const HudCheckItem& i : g3.hud.Check().items)
            weak_text = weak_text || (i.id == "arrow_slot" && i.detail.find("not valid") != std::string::npos);
        CHECK(!g3.hud.Arrows() && weak_text);
        g3.w.mem.W32(g3.w.A.arrow + 0x2ac, 1); // the pointer becomes valid (as in the fixture)
        go(g3);
        CHECK(g3.hud.Arrows() == 38);
        Rig g4;
        go(g4);
        bool weak_ok = false;
        for (const HudCheckItem& i : g4.hud.Check().items)
            weak_ok = weak_ok || (i.id == "arrow_slot" && i.detail.find("weak pointer valid") != std::string::npos);
        CHECK(weak_ok);
        // a count of 0 is not given out while the module holds it (a few seconds after a load: the slot reads 0 with a valid pointer before the game fills in the number); a count above 0 always is
        Rig g5;
        g5.w.mem.W32(g5.w.A.arrow + 0x1fc, 0);
        g5.hud.SetArrowZeroHold(true);
        go(g5);
        CHECK(!g5.hud.Arrows());
        g5.hud.SetArrowZeroHold(false);
        go(g5);
        CHECK(g5.hud.Arrows() == 0);
        g5.hud.SetArrowZeroHold(true);
        g5.w.mem.W32(g5.w.A.arrow + 0x1fc, 53);
        go(g5);
        CHECK(g5.hud.Arrows() == 53);
    }
    {
        // cycles and garbage in the component lists: the pawn itself, the ASC, duplicates, wild pointers
        Rig g;
        World& w = g.w;
        w.PutArray(w.A.equip + 0x130, {w.A.pawn, w.A.asc, w.A.slot[0], w.A.slot[0], 0x1235, 0x7fffff0000ull, w.A.equip, w.A.slot[1], w.A.slot[2], w.A.slot[3]});
        w.PutArray(w.A.pawn + 0x310, {w.A.pawn, 0, w.A.arrow, w.A.arrow});
        go(g);
        CHECK(g.hud.StructureComplete() && g.hud.Cooldown(0) == 500 && g.hud.Arrows() == 38);
    }
    {
        // the attribute set array is hostile: no sets, no crash
        Rig g;
        g.w.mem.W32(g.w.A.asc + 0x190, 0x7fffffff);
        go(g);
        CHECK(g.hud.HolderAttrSet("HealthAttributeSet") == 0 && !g.hud.StructureComplete());
        Rig g2;
        g2.w.PutArray(g2.w.A.asc + 0x188, {g2.w.A.pawn, 0x1235, 0, g2.w.A.health_set});
        go(g2);
        CHECK(g2.hud.HolderAttrSet("HealthAttributeSet") == g2.w.health_set && g2.hud.HolderAttrSet("ItemAttributeSet") == 0 && !g2.hud.StructureComplete());
    }
    {
        // the object that was found stops being an object: the structure is found again
        Rig g;
        go(g);
        const u64 resolves = g.hud.stats().resolves;
        g.w.mem.W64(g.w.objchunk0 + 0x18 * 0, g.w.pkg0); // untouched slot, to be sure the array still works
        s32 idx = -1;
        g.r.Get(g.w.A.slot[1] + 0xc, idx);
        g.w.mem.W64(g.w.objchunk0 + 0x18 * static_cast<u64>(idx), 0); // slot 2 is freed
        g.Run(300);
        CHECK(g.hud.stats().resolves > resolves && !g.hud.Cooldown(1) && g.hud.Cooldown(0) == 500);
    }
}

static void TestHudOffsets() {
    {
        // a by-name offset that differs from the static analysis: reported, and the by-name value is used
        Rig g(false);
        const auto info = g.r.FindPropertyInfo("ItemSlot", "Count");
        CHECK(info.has_value());
        g.w.mem.W32(info->address + 0x44, 0x200);
        g.w.mem.W32(g.w.A.arrow + 0x200, 77);
        g.Reindex();
        g.hud.ResolveOffsets();
        CHECK(g.hud.offsets().Mismatches() == 1 && g.hud.offsets().f[F_SlotCount].value == 0x200 && g.hud.offsets().f[F_SlotCount].fixed == 0x1fc);
        CHECK(g.hud.offsets().Describe().find("mismatch ItemSlot Count fixed 1fc found 200") != std::string::npos);
        g.Set(g.w.pawn);
        g.Run(40);
        CHECK(g.hud.Arrows() == 77);
        bool fail = false;
        for (const HudCheckItem& i : g.hud.Check().items)
            fail = fail || (i.id == "offsets_by_name" && i.state == CheckState::Fail);
        CHECK(fail);
    }
    {
        // a property of another type than expected: the feature that needs it is off
        Rig g(false);
        const auto info = g.r.FindPropertyInfo("ItemSlot", "Count");
        CHECK(info.has_value());
        g.w.mem.W64(info->address + 0x10, g.w.cls["FloatProperty"]);
        g.Reindex();
        g.hud.ResolveOffsets();
        CHECK(g.hud.offsets().BadTypes() == 1 && g.hud.offsets().Describe().find("badtype ItemSlot Count") != std::string::npos);
        g.Set(g.w.pawn);
        g.Run(40);
        CHECK(!g.hud.Arrows() && g.hud.Cooldown(0) == 500);
    }
    {
        // a property that is not there: the fixed offset is used, flagged unresolved, and resolution is retried
        Rig g(false);
        const auto info = g.r.FindPropertyInfo("EffectBasedCooldownProvider", "CooldownTag");
        CHECK(info.has_value());
        g.w.mem.W32(info->address + 0x18, g.w.Idx("NotTheTag"));
        Rig& rr = g;
        Reflection fresh_reflection; // the old reflection cached the property; read through a new one
        Roots roots;
        FixedRoots(rr.host, roots);
        fresh_reflection.Attach(rr.host, roots);
        IndexAll(fresh_reflection);
        Hud h2(fresh_reflection);
        h2.ResolveOffsets();
        CHECK(!h2.offsets().resolved && !h2.offsets().f[F_ProvTag].by_name && h2.offsets().f[F_ProvTag].value == 0x38);
        CHECK(h2.offsets().Describe().find("unresolved EffectBasedCooldownProvider CooldownTag") != std::string::npos);
        h2.SetPawn(rr.w.pawn, rr.w.pc);
        for (u64 s = 1; s < 40; ++s)
            h2.Tick(s);
        CHECK(h2.Cooldown(0) == 500); // the fixed offset still reads the right place
    }
}

static void TestHudPawnSwap() {
    Rig g;
    World& w = g.w;
    Player b = w.BuildPlayer("B", w.engine);
    w.mem.WF(b.health_set + 0x30, 33.0f);
    w.mem.W32(b.xpc + 0x160, 10);
    w.mem.W32(b.arrow + 0x1fc, 7);
    w.mem.WF(b.EffAddr(7) + 0x2d8, 99.0f); // slot 1: 19 of 20 s left
    w.SetSaveEntries(b, {{w.emerald_key, 55}});
    g.Set(w.pawn);
    g.Run(40);
    CHECK(g.hud.Cooldown(0) == 500 && g.hud.Arrows() == 38 && g.hud.Emeralds() == 321 && g.hud.stats().ack == 1);
    // swap: nothing of the old pawn survives
    g.Set(b.pawn);
    CHECK(!g.hud.Cooldown(0) && !g.hud.Cooldown(1) && !g.hud.Arrows() && !g.hud.Emeralds() && !g.hud.Present(0) && g.hud.ArrayMask(0) == 0);
    CHECK(g.hud.HolderAttrSet("HealthAttributeSet") == 0 && g.hud.EmeraldStatus() == "none");
    g.Run(40);
    CHECK(g.hud.Cooldown(0) == 950 && g.hud.Arrows() == 7 && g.hud.Emeralds() == 55 && g.hud.HolderAttrSet("HealthAttributeSet") == b.health_set);
    CHECK(g.hud.stats().ack == 2); // the controller still acknowledges the first pawn
    w.mem.W64(w.pc + 0x3b0, b.pawn);
    g.Run(12);
    CHECK(g.hud.stats().ack == 1);
    // the pawn goes: everything is gone at once, and stays gone
    g.Set(0);
    g.Run(40);
    CHECK(!g.hud.Cooldown(0) && !g.hud.Arrows() && !g.hud.Emeralds() && !g.hud.Present(0) && g.hud.pawn() == 0);
    // and back to the first one
    w.mem.W64(w.pc + 0x3b0, w.pawn);
    g.Set(w.pawn);
    g.Run(40);
    CHECK(g.hud.Cooldown(0) == 500 && g.hud.Arrows() == 38 && g.hud.Emeralds() == 321);
    CHECK(!w.mem.wrote);
}

static void TestHudEmeralds() {
    struct Case {
        const char* name;
        const char* status;
        std::function<void(World&)> mutate;
    };
    auto key_global = [](World& w) { return w.main_base + Static::EmeraldKeyGlobal; };
    const std::vector<Case> cases = {
        {"baseline", "ok", [](World&) {}},
        {"flag clear", "keyflag", [](World& w) { w.mem.W8(w.key_obj + 8, 0); }},
        {"key global null", "nokey", [&](World& w) { w.mem.W64(key_global(w), 0); }},
        {"key global garbage", "nokey", [&](World& w) { w.mem.W64(key_global(w), 0x1235); }},
        {"key object unmapped", "keyread", [&](World& w) { w.mem.W64(key_global(w), 0x7fffff0000ull); }},
        {"key zero", "keyzero", [](World& w) { w.mem.W64(w.key_obj, 0); }},
        {"duplicate key", "dupkey", [](World& w) { w.SetSaveEntries(w.A, {{w.emerald_key, 1}, {w.emerald_key, 2}}); }},
        {"negative amount", "range", [](World& w) { w.SetSaveEntries(w.A, {{w.emerald_key, -5}}); }},
        {"huge amount", "range", [](World& w) { w.SetSaveEntries(w.A, {{w.emerald_key, 1000000000}}); }},
        {"no entry", "nomatch", [](World& w) { w.SetSaveEntries(w.A, {{w.emerald_key + 1, 5}, {w.emerald_key + 2, 6}}); }},
        {"empty vector", "empty", [](World& w) { w.SetSaveEntries(w.A, {}); }},
        {"null vector", "empty", [](World& w) { w.mem.W64(w.A.save + 0xf8, 0); w.mem.W64(w.A.save + 0x100, 0); }},
        {"size not a multiple", "vecsize", [](World& w) { w.mem.W64(w.A.save + 0x100, w.A.save_vec + 13); }},
        {"oversized vector", "vecsize", [](World& w) { w.mem.W64(w.A.save + 0x100, w.A.save_vec + 12 * 2000); }},
        {"end before begin", "vecbad", [](World& w) { w.mem.W64(w.A.save + 0x100, w.A.save_vec - 12); }},
        {"begin garbage", "vecbad", [](World& w) { w.mem.W64(w.A.save + 0xf8, 0x1235); w.mem.W64(w.A.save + 0x100, 0x1235 + 12); }},
        {"begin top bits", "vecbad", [](World& w) { w.mem.W64(w.A.save + 0xf8, 0xffff000000010000ull); w.mem.W64(w.A.save + 0x100, 0xffff000000010000ull + 12); }},
        {"begin unmapped", "vecread", [](World& w) { w.mem.W64(w.A.save + 0xf8, 0x7fffff0000ull); w.mem.W64(w.A.save + 0x100, 0x7fffff0000ull + 12); }},
        {"save data is another class", "saveclass", [](World& w) { w.mem.W64(w.A.lazy + 0x100, w.A.pawn); }},
        {"save data null", "nosave", [](World& w) { w.mem.W64(w.A.lazy + 0x100, 0); }},
        {"save data garbage", "nosave", [](World& w) { w.mem.W64(w.A.lazy + 0x100, 0x1235); }},
        {"no save component", "nosave", [](World& w) { w.mem.W64(w.A.pawn + 0xee0, 0); }},
    };
    for (const Case& c : cases) {
        Rig g;
        c.mutate(g.w);
        g.Set(g.w.pawn);
        g.Run(40);
        const bool ok = std::string(c.status) == "ok";
        if (g.hud.EmeraldStatus() != c.status || (ok != g.hud.Emeralds().has_value()))
            std::printf("emerald case '%s': status '%s', value %s\n", c.name, g.hud.EmeraldStatus().c_str(), g.hud.Emeralds() ? "present" : "absent");
        CHECK(g.hud.EmeraldStatus() == c.status);
        CHECK(ok == g.hud.Emeralds().has_value());
        CHECK(!ok || g.hud.Emeralds() == 321);
    }
    {
        // a torn vector read
        Rig g;
        const u64 begin = g.w.A.save_vec;
        int n = 0;
        g.w.mem.hook = [&](u64 a, std::size_t) {
            if (a == begin && ++n == 2)
                g.w.mem.W32(begin + 8, 999);
        };
        g.Set(g.w.pawn);
        g.Run(1);
        g.w.mem.hook = nullptr;
        CHECK(g.hud.EmeraldStatus() == "torn" && !g.hud.Emeralds());
        g.w.mem.W32(begin + 8, 7);
        g.w.mem.W64(begin + 12 + 8 - 8, g.w.emerald_key + 1); // keep the key entry intact
        g.Run(12);
        CHECK(g.hud.EmeraldStatus() != "torn");
    }
    {
        // the value goes away after it was good: it is not kept
        Rig g;
        g.Set(g.w.pawn);
        g.Run(40);
        CHECK(g.hud.Emeralds() == 321);
        g.w.mem.W8(g.w.key_obj + 8, 0);
        g.Run(10);
        CHECK(g.hud.Emeralds() == 321); // held for a moment
        g.Run(200); // the count is held for 3 s
        CHECK(!g.hud.Emeralds() && g.hud.EmeraldStatus() == "keyflag");
        bool fail = false;
        for (const HudCheckItem& i : g.hud.Check().items)
            fail = fail || (i.id == "emerald_key" && i.state == CheckState::Ok);
        CHECK(fail); // it did work once: the checklist keeps that fact
    }
}

// ---- module level ------------------------------------------------------------------------------------------------------
static bool HasI(const Capture& c, const char* k) { return c.i64.count(k) != 0; }
static bool AllDiagSafe(const Capture& c) {
    bool ok = true;
    for (const auto& kv : c.text) {
        const std::string& k = kv.first;
        if (k.size() > 5 && k.compare(k.size() - 5, 5, ".diag") == 0 && !IsDiagSafe(kv.second)) {
            std::printf("diag text not safe: %s = '%s'\n", k.c_str(), kv.second.c_str());
            ok = false;
        }
    }
    return ok;
}

static void TestModuleHud() {
    constexpr std::int64_t kAbs = -2000000000;
    const EdenDsmodModuleApi* api = eden_dsmod_get_module(EDEN_DSMOD_MODULE_ABI_VERSION, EDEN_DSMOD_MODULE_ABI_HASH);
    CHECK(api != nullptr);
    {
        Ctx ctx;
        World w;
        ctx.mem = &w.mem;
        EdenDsmodHostApi host = w.Host(ctx);
        void* inst = api->create(&host, nullptr);
        for (int i = 0; i < 400; ++i)
            api->sample(inst, &host);
        const Capture& c = ctx.cap;
        CHECK(c.text.at("mcd.state") == "Running");
        // scalars from the attribute sets and the XP component
        CHECK(c.f64.at("mcd.health") == 80.0 && c.f64.at("mcd.max_health") == 120.0 && c.f64.at("mcd.souls") == 7.0 && c.f64.at("mcd.max_souls") == 100.0);
        CHECK(c.i64.at("mcd.xp") == 3500 && c.i64.at("mcd.level") == 4 && c.i64.at("mcd.xp_pm") == 86);
        CHECK(c.i64.at("mcd.arrows") == 38 && c.i64.at("mcd.emeralds") == 321);
        CHECK(c.i64.at("mcd.art1.cd") == 500 && c.i64.at("mcd.art2.cd") == 875 && c.i64.at("mcd.art3.cd") == 0 && c.i64.at("mcd.potion.cd") == 950);
        CHECK(c.i64.at("mcd.art1.present") == 1 && c.i64.at("mcd.art2.present") == 1 && c.i64.at("mcd.art3.present") == 0);
        CHECK(c.i64.at("mcd.hud.ok") == 1 && c.i64.at("mcd.chain.ok") == 1);
        // the first device run matched arrows and emeralds against the game's HUD: unconfirmed is published for nothing now
        //
        for (const char* k : {"health", "max_health", "souls", "max_souls", "xp", "level", "arrows", "emeralds"})
            CHECK(!HasI(c, (std::string("mcd.") + k + ".unconfirmed").c_str()));
        CHECK(c.text.at("mcd.health.src") == "HealthAttributeSet.Health" && c.text.at("mcd.souls.src") == "ItemAttributeSet.Souls");
        CHECK(c.text.at("mcd.xp.src") == "PlayerExperienceComponent.mXp" && c.text.count("mcd.level.src") == 1);
        // names come from the item ids (slot 3 is empty: nothing is published for it)
        CHECK(c.text.at("mcd.art1.name") == "Fireworks Arrow" && c.text.at("mcd.art2.name") == "Soul Healer" && c.text.count("mcd.art3.name") == 0 &&
              c.text.at("mcd.potion.name") == "Health Potion");
        // diagnostics: the four mirrors the manifest asks for, the new ones, all letters digits and spaces
        for (const char* k : {"mcd.check.diag", "mcd.state.diag", "mcd.chain.offsets.diag", "mcd.disc.props.diag", "mcd.hud.diag", "mcd.cd.diag", "mcd.hud.offsets.diag",
                              "mcd.hud.check.diag"})
            CHECK(c.text.count(k) == 1);
        CHECK(AllDiagSafe(c));
        CHECK(c.text.at("mcd.state.diag") == "running");
        CHECK(c.text.at("mcd.cd.diag").find("art1 arr a src walk dis 0") != std::string::npos && c.text.at("mcd.cd.diag").find("art2 arr b src walk dis 0") != std::string::npos);
        CHECK(c.text.at("mcd.cd.diag").find("art3 arr c") != std::string::npos);
        CHECK(c.text.at("mcd.hud.offsets.diag").find("all by name and equal to the static offsets") != std::string::npos);
        CHECK(c.text.at("mcd.hud.check.diag").rfind("HUD ", 0) == 0 && c.text.at("mcd.hud.check.diag").find("tag array ok") != std::string::npos);
        CHECK(c.i64.at("mcd.cd.walk_fail") == 0 && c.i64.at("mcd.cd.disagree") == 0 && c.i64.at("mcd.cd.walks") > 10);
        CHECK(LogHas(c, "health <- HealthAttributeSet.Health") && LogHas(c, "xp <- PlayerExperienceComponent.mXp") && LogHas(c, "hud check"));
        CHECK(LogHas(c, "layout Static.AscTagCounts=0xF88 [D]") && LogHas(c, "layout Static.EmeraldKeyGlobal=0x8509690 [I]"));
        CHECK(!LogHas(c, "MISMATCH"));

        // values follow the game
        w.mem.WF(w.health_set + 0x30, 55.0f);
        w.mem.W32(w.A.xpc + 0x160, 500);
        w.mem.W32(w.A.arrow + 0x1fc, 12);
        w.mem.WF(w.world_obj + 0x528, 105.0f);
        for (int i = 0; i < 40; ++i)
            api->sample(inst, &host);
        CHECK(ctx.cap.f64.at("mcd.health") == 55.0 && ctx.cap.i64.at("mcd.level") == 2 && ctx.cap.i64.at("mcd.xp_pm") == 0 && ctx.cap.i64.at("mcd.arrows") == 12);
        CHECK(ctx.cap.i64.at("mcd.art1.cd") == 250 && ctx.cap.i64.at("mcd.potion.cd") == 450);
        // negative XP: the three XP keys go absent, the rest stays
        w.mem.W32(w.A.xpc + 0x160, 0xffffffffu);
        for (int i = 0; i < 40; ++i)
            api->sample(inst, &host);
        CHECK(ctx.cap.i64.at("mcd.xp") == kAbs && ctx.cap.i64.at("mcd.level") == kAbs && ctx.cap.i64.at("mcd.xp_pm") == kAbs && ctx.cap.f64.at("mcd.health") == 55.0);
        w.mem.W32(w.A.xpc + 0x160, 1600);
        for (int i = 0; i < 40; ++i)
            api->sample(inst, &host);
        CHECK(ctx.cap.i64.at("mcd.level") == 3 && ctx.cap.i64.at("mcd.xp") == 1600);
        // a value that cannot be read any more turns absent instead of staying
        w.mem.W32(w.A.asc + 0xf90, 0x7fffffff);
        w.mem.W64(w.A.asc + 0xf0, 0);
        for (int i = 0; i < 80; ++i)
            api->sample(inst, &host);
        CHECK(ctx.cap.i64.at("mcd.art1.cd") == kAbs && ctx.cap.i64.at("mcd.potion.cd") == kAbs && ctx.cap.i64.at("mcd.art1.present") == 1);
        CHECK(ctx.cap.f64.at("mcd.health") == 55.0 && ctx.cap.i64.at("mcd.hud.ok") == 1);
        w.mem.W64(w.A.asc + 0xf0, w.world_obj);
        w.mem.W32(w.A.asc + 0xf90, 5);
        for (int i = 0; i < 40; ++i)
            api->sample(inst, &host);
        CHECK(ctx.cap.i64.at("mcd.art1.cd") == 250);

        // the pawn is swapped while the module runs: the second player's numbers, none of the first one's
        Player b = w.BuildPlayer("B", w.engine);
        w.mem.WF(b.health_set + 0x30, 33.0f);
        w.mem.W32(b.xpc + 0x160, 10);
        w.mem.W32(b.arrow + 0x1fc, 7);
        w.mem.WF(b.EffAddr(7) + 0x2d8, 99.0f);
        w.mem.W64(b.slot[1] + 0x208, 0); // artifact 2 is empty here
        w.SetSaveEntries(b, {{w.emerald_key, 55}});
        w.mem.W64(w.pc + 0x360, b.pawn);
        for (int i = 0; i < 200; ++i)
            api->sample(inst, &host);
        CHECK(ctx.cap.f64.at("mcd.health") == 33.0 && ctx.cap.i64.at("mcd.xp") == 10 && ctx.cap.i64.at("mcd.level") == 1 && ctx.cap.i64.at("mcd.arrows") == 7);
        CHECK(ctx.cap.i64.at("mcd.emeralds") == 55 && ctx.cap.i64.at("mcd.art1.cd") == 700 && ctx.cap.i64.at("mcd.art2.present") == 0 && ctx.cap.i64.at("mcd.hud.ok") == 1);
        CHECK(ctx.cap.addr.at("mcd.pawn") == b.pawn);
        // a slot that is missing on the new pawn: absent, not the old pawn's number
        w.PutArray(b.equip + 0x130, {b.slot[0], b.slot[2], b.slot[3]});
        w.mem.W64(b.owned + 16, 0);
        w.mem.W64(w.pc + 0x360, w.pawn);
        for (int i = 0; i < 100; ++i)
            api->sample(inst, &host);
        w.mem.W64(w.pc + 0x360, b.pawn);
        for (int i = 0; i < 400; ++i)
            api->sample(inst, &host);
        CHECK(ctx.cap.i64.at("mcd.art2.cd") == kAbs && ctx.cap.i64.at("mcd.art2.present") == kAbs && ctx.cap.i64.at("mcd.art1.cd") == 700);
        // the pawn goes away: everything is absent and the dock gate is 0
        w.mem.W64(w.pc + 0x360, 0);
        for (int i = 0; i < 40; ++i)
            api->sample(inst, &host);
        for (const char* k : {"mcd.xp", "mcd.level", "mcd.xp_pm", "mcd.arrows", "mcd.emeralds", "mcd.art1.cd", "mcd.art2.cd", "mcd.art3.cd", "mcd.potion.cd",
                              "mcd.art1.present", "mcd.art2.present", "mcd.art3.present"})
            CHECK(ctx.cap.i64.at(k) == kAbs);
        CHECK(ctx.cap.f64.at("mcd.health") == static_cast<double>(kAbs) && ctx.cap.f64.at("mcd.max_health") == static_cast<double>(kAbs) &&
              ctx.cap.f64.at("mcd.souls") == static_cast<double>(kAbs) && ctx.cap.f64.at("mcd.max_souls") == static_cast<double>(kAbs));
        CHECK(ctx.cap.i64.at("mcd.hud.ok") == 0 && ctx.cap.i64.at("mcd.chain.ok") == 0);
        CHECK(AllDiagSafe(ctx.cap));
        api->destroy(inst);
        CHECK(!w.mem.wrote);
    }
    {
        // a pawn without a slot from the start and without arrows: those keys are never published at all
        Ctx ctx;
        World w;
        ctx.mem = &w.mem;
        w.PutArray(w.A.equip + 0x130, {w.A.slot[0], w.A.slot[2], w.A.slot[3]});
        w.mem.W64(w.A.owned + 16, 0);
        w.mem.W32(w.A.pawn + 0x318, 0);
        w.mem.W64(w.A.owned + 16 * 4, 0);
        EdenDsmodHostApi host = w.Host(ctx);
        void* inst = api->create(&host, nullptr);
        for (int i = 0; i < 400; ++i)
            api->sample(inst, &host);
        const Capture& c = ctx.cap;
        CHECK(c.i64.count("mcd.art2.cd") == 0 && c.i64.count("mcd.art2.present") == 0 && c.i64.count("mcd.arrows") == 0 && c.i64.count("mcd.arrows.unconfirmed") == 0);
        CHECK(c.i64.at("mcd.art1.cd") == 500 && c.f64.at("mcd.health") == 80.0 && c.i64.at("mcd.hud.ok") == 1);
        api->destroy(inst);
    }
    {
        // candidates off: nothing of the HUD is published, the dock gate stays 0
        Ctx ctx;
        World w;
        ctx.mem = &w.mem;
        EdenDsmodHostApi host = w.Host(ctx);
        void* inst = api->create(&host, "{\"mcd_candidates\": false}");
        for (int i = 0; i < 200; ++i)
            api->sample(inst, &host);
        CHECK(ctx.cap.f64.count("mcd.health") == 0 && ctx.cap.i64.count("mcd.art1.cd") == 0 && ctx.cap.i64.at("mcd.hud.ok") == 0);
        api->destroy(inst);
    }
    {
        // an offset by name that differs from the static analysis is reported in the diagnostics and the log
        Ctx ctx;
        World w;
        ctx.mem = &w.mem;
        EdenDsmodHostApi host = w.Host(ctx);
        {
            Reflection tmp;
            Roots roots;
            FixedRoots(host, roots);
            tmp.Attach(host, roots);
            IndexAll(tmp);
            const auto info = tmp.FindPropertyInfo("HealthAttributeSet", "Health");
            CHECK(info.has_value());
            w.mem.W32(info->address + 0x44, 0x38); // Health moves to 0x38: the value there is the next float
            w.mem.WF(w.health_set + 0x38, 61.0f);
        }
        void* inst = api->create(&host, nullptr);
        for (int i = 0; i < 300; ++i)
            api->sample(inst, &host);
        CHECK(ctx.cap.f64.at("mcd.health") == 61.0);
        CHECK(LogHas(ctx.cap, "MISMATCH HealthAttributeSet.Health by name 56, FINDINGS 48") && ctx.cap.text.at("mcd.hud.offsets.diag").find("HealthAttributeSet Health") != std::string::npos);
        api->destroy(inst);
    }
    {
        // a scalar property of the wrong type is not used
        Ctx ctx;
        World w;
        ctx.mem = &w.mem;
        EdenDsmodHostApi host = w.Host(ctx);
        {
            Reflection tmp;
            Roots roots;
            FixedRoots(host, roots);
            tmp.Attach(host, roots);
            IndexAll(tmp);
            const auto info = tmp.FindPropertyInfo("ItemAttributeSet", "Souls");
            CHECK(info.has_value());
            w.mem.W64(info->address + 0x10, w.cls["Int64Property"]);
        }
        void* inst = api->create(&host, nullptr);
        for (int i = 0; i < 300; ++i)
            api->sample(inst, &host);
        CHECK(ctx.cap.f64.count("mcd.souls") == 0 && ctx.cap.f64.at("mcd.max_souls") == 100.0 && LogHas(ctx.cap, "is Int64Property, not what the reader expects"));
        api->destroy(inst);
    }
    // a read of the value is stable: torn float reads are refused, never published half-way
    {
        Ctx ctx;
        World w;
        ctx.mem = &w.mem;
        EdenDsmodHostApi host = w.Host(ctx);
        void* inst = api->create(&host, nullptr);
        for (int i = 0; i < 300; ++i)
            api->sample(inst, &host);
        const u64 addr = w.health_set + 0x30;
        int n = 0;
        w.mem.hook = [&](u64 a, std::size_t) {
            if (a == addr)
                w.mem.WF(addr, (++n % 2) ? 70.0f : 71.0f); // changes between the two samples, every time
        };
        const std::int64_t torn_before = ctx.cap.i64.at("mcd.torn");
        for (int i = 0; i < 7; ++i) // health is read every 6th tick
            api->sample(inst, &host);
        w.mem.hook = nullptr;
        CHECK(ctx.cap.i64.at("mcd.torn") > torn_before);
        CHECK(ctx.cap.f64.at("mcd.health") == 80.0 || ctx.cap.f64.at("mcd.health") == 70.0 || ctx.cap.f64.at("mcd.health") == 71.0);
        // when it keeps being torn past the hold time, it is absent
        w.mem.hook = [&](u64 a, std::size_t) {
            if (a == addr)
                w.mem.WF(addr, (++n % 2) ? 70.0f : 71.0f);
        };
        for (int i = 0; i < 60; ++i) // the hold is two health periods and two ticks
            api->sample(inst, &host);
        w.mem.hook = nullptr;
        CHECK(ctx.cap.f64.at("mcd.health") == static_cast<double>(kAbs) && ctx.cap.i64.at("mcd.hud.ok") == 0);
        for (int i = 0; i < 20; ++i)
            api->sample(inst, &host);
        CHECK(ctx.cap.f64.at("mcd.health") != static_cast<double>(kAbs) && ctx.cap.i64.at("mcd.hud.ok") == 1);
        api->destroy(inst);
    }
}

// ---- readable names, usable, tag-array order, difference classes, events ----------------------------------------------------
static bool PrettySafe(const std::string& s, std::size_t max_len) {
    if (s.size() > max_len)
        return false;
    for (const char c : s)
        if (!((c >= '0' && c <= '9') || (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || c == ' '))
            return false;
    return s.find("  ") == std::string::npos && (s.empty() || (s.front() != ' ' && s.back() != ' '));
}

static void TestPrettyIdentifier() {
    auto P = [](std::string_view s, std::size_t n = 28) { return PrettyIdentifier(s, n); };
    CHECK(P("FireworksArrow") == "Fireworks Arrow");
    CHECK(P("SOUL_HEALER") == "Soul Healer");             // no lower-case letter at all: every word is title-cased
    CHECK(P("soul-healer.v2") == "Soul Healer V 2");
    CHECK(P("Corrupted_Beacon_C") == "Corrupted Beacon C"); // a trailing _C is NOT stripped (documented)
    CHECK(P("HTMLParser2") == "HTML Parser 2");            // an acronym inside a mixed-case id stays
    CHECK(P("TNTBlock") == "TNT Block");
    CHECK(P("Item2Go") == "Item 2 Go");
    CHECK(P("ARROW") == "Arrow" && P("a") == "A" && P("7") == "7" && P("x9y") == "X 9 Y");
    CHECK(P("Beacon_2") == "Beacon 2");
    // nothing readable
    CHECK(P("") == "" && P("   ") == "" && P("__--..__") == "" && P("!@#$%^&*()") == "");
    // hostile input: NUL, control bytes, non-ASCII, a UTF-8 sequence, CR/LF, a very long run
    CHECK(P(std::string_view("Fire\0Arrow", 10)) == "Fire Arrow");
    CHECK(P("Fire\r\n\t\x01\x1b[31mArrow") == "Fire 31 M Arrow");
    CHECK(P("Caf\xC3\xA9" "Au") == "Caf Au" && P("\xFF\xFE\xFD") == "" && P("A\x80" "B") == "A B");
    CHECK(P(std::string(10000, 'A')) == std::string(1, 'A') + std::string(27, 'a')); // cut hard to the limit, all capitals = one word
    CHECK(P(std::string(10000, 'a')) == std::string(1, 'A') + std::string(27, 'a'));
    {
        std::string many;
        for (int i = 0; i < 400; ++i)
            many += "Word_";
        const std::string r = P(many);
        CHECK(r == "Word Word Word Word Word"); // a sixth word would make 29 characters: cut at the word boundary
    }
    CHECK(P("AlphaBetaGamma", 11) == "Alpha Beta" && P("AlphaBetaGamma", 5) == "Alpha" && P("AlphaBetaGamma", 4) == "Alph" && P("AlphaBetaGamma", 0) == "");
    CHECK(P("AbAbAbAbAbAbAbAbAbAbAbAbAbAbAbAbAbAbAbAbAbAbAbAbAbAbAbAbAb", 28).size() <= 28);
    // the idea of a fuzz: random bytes, the output is always plain, bounded and trimmed
    std::uint32_t x = 12345;
    for (int n = 0; n < 4000; ++n) {
        std::string in;
        const int len = static_cast<int>((x = x * 1664525u + 1013904223u) >> 24) % 90;
        for (int i = 0; i < len; ++i) {
            x = x * 1664525u + 1013904223u;
            const unsigned r = (x >> 16) & 0xff;
            in.push_back(static_cast<char>((r % 3 == 0) ? "_-. ABCxyz019"[r % 13] : static_cast<char>(r)));
        }
        for (const std::size_t m : {std::size_t{0}, std::size_t{1}, std::size_t{7}, std::size_t{28}})
            if (!PrettySafe(P(in, m), m)) {
                CHECK(false);
                break;
            }
    }
    CHECK(true);
}

static void TestHudItemIds() {
    Rig g;
    World& w = g.w;
    Hud& h = g.hud;
    CHECK(!h.ItemId(0) && !h.ItemId(5) && !h.ItemId(-1));
    g.Set(w.pawn);
    g.Run(40);
    CHECK(h.ItemId(0) == "FireworksArrow" && h.ItemId(1) == "SOUL_HEALER" && !h.ItemId(2) && h.ItemId(3) == "HealthPotion");
    CHECK(h.stats().id_reads > 0 && h.stats().id_none == 0 && h.stats().id_notitem == 0);
    CHECK(PrettyIdentifier(*h.ItemId(0)) == "Fireworks Arrow" && PrettyIdentifier(*h.ItemId(1)) == "Soul Healer");
    // the id changes (a new item in the slot), with an FName number
    w.mem.W32(w.A.inst[1] + 0x450, w.Idx("Ghost_Cloak"));
    w.mem.W32(w.A.inst[1] + 0x454, 3); // number 3 = suffix _2
    g.Run(12);
    CHECK(h.ItemId(1) == "Ghost_Cloak_2");
    bool event = false;
    for (const std::string& e : h.TakeEvents())
        event = event || e.find("art2 item id Ghost_Cloak_2") != std::string::npos;
    CHECK(event && h.TakeEvents().empty());
    // an instance that is not an ItemInstance gives no name (and is counted)
    w.mem.W64(w.A.slot[2] + 0x208, w.item_set);
    g.Run(12);
    CHECK(!h.ItemId(2) && h.stats().id_notitem > 0 && h.Present(2) == true);
    // the name None is "no id"
    w.mem.W32(w.A.inst[0] + 0x450, 0);
    w.mem.W32(w.A.inst[0] + 0x454, 0);
    g.Expire();
    CHECK(!h.ItemId(0) && h.stats().id_none > 0);
    // an emptied slot drops the id at once
    w.mem.W64(w.A.slot[3] + 0x208, 0);
    g.Run(12);
    CHECK(!h.ItemId(3));
    // an unreadable instance pointer
    w.mem.W64(w.A.slot[1] + 0x208, 0x7fffff0000ull);
    g.Expire();
    CHECK(!h.ItemId(1));
    CHECK(IsDiagSafe(h.DiagUsable()));
    CHECK(!w.mem.wrote);
}

// the game's own busy (active) frame: the widget's byte at +0x2ac (what its Tick stores from ItemSlot::IsBusy and SetBusy writes; BusyFrameLite is shown while it is 1).
static void TestHudActive() {
    Rig g;
    World& w = g.w;
    Hud& h = g.hud;
    CHECK(!h.SlotActive(0) && !h.SlotActive(3) && !h.SlotActive(-1));
    g.Set(w.pawn);
    g.Run(40);
    CHECK(h.SlotActive(0) == false && h.SlotActive(1) == false && h.SlotActive(2) == false && !h.SlotActive(3)); // read, and not busy
    (void)h.TakeEvents();
    // artifact 2 becomes busy (a toggled-on item): active at once, only that slot, with a log event naming the change and the flash timer
    w.mem.W8(w.widget[1] + 0x2ac, 1);
    w.mem.WF(w.widget[1] + 0x2a8, 0.75f);
    g.Run(12);
    CHECK(h.SlotActive(1) == true && h.SlotActive(0) == false && h.SlotActive(2) == false);
    bool on = false;
    for (const std::string& e : h.TakeEvents())
        on = on || (e.find("art2 active 0 -> 1") != std::string::npos && e.find("flash timer 0.75") != std::string::npos);
    CHECK(on);
    // the usable byte is a different byte: greying does not make a slot active
    w.mem.W8(w.widget[0] + 0x2ad, 1);
    g.Run(12);
    CHECK(h.SlotActive(0) == false && h.SlotUsable(0) == false && h.SlotActive(1) == true);
    w.mem.W8(w.widget[0] + 0x2ad, 0);
    // and back
    w.mem.W8(w.widget[1] + 0x2ac, 0);
    g.Run(12);
    CHECK(h.SlotActive(1) == false);
    bool off = false;
    for (const std::string& e : h.TakeEvents())
        off = off || e.find("art2 active 1 -> 0") != std::string::npos;
    CHECK(off);
    // a byte that is not 0 or 1 is not the flag: no value
    w.mem.W8(w.widget[2] + 0x2ac, 7);
    g.Expire();
    CHECK(!h.SlotActive(2) && h.SlotActive(0) == false);
    w.mem.W8(w.widget[2] + 0x2ac, 0);
    g.Run(12);
    CHECK(h.SlotActive(2) == false);
    // the probe: the activation flash timer going up on slot 3 is logged once (and does not make the slot active)
    w.mem.WF(w.widget[2] + 0x2a8, 1.0f);
    g.Run(12);
    bool flash = false;
    for (const std::string& e : h.TakeEvents())
        flash = flash || e.find("art3 activation flash started") != std::string::npos;
    CHECK(flash && h.SlotActive(2) == false);
    w.mem.WF(w.widget[2] + 0x2a8, 0.0f);
    // the values expire with the reads, and a lost pawn keeps nothing
    w.mem.W8(w.widget[0] + 0x2ac, 1);
    g.Run(12);
    CHECK(h.SlotActive(0) == true);
    g.Set(0);
    CHECK(!h.SlotActive(0) && !h.SlotActive(1) && !h.SlotActive(2));
    CHECK(!w.mem.wrote);
}

static void TestHudUsable() {
    {
        Rig g;
        World& w = g.w;
        Hud& h = g.hud;
        CHECK(!h.SlotUsable(0) && !h.SlotUsable(3) && !h.SlotUsable(-1));
        g.Set(w.pawn);
        g.Run(40);
        CHECK(h.SlotUsable(0) == true && h.SlotUsable(1) == true && h.SlotUsable(2) == true && !h.SlotUsable(3) && !h.SlotUsable(-1));
        CHECK(h.stats().widget_found == 3 && h.stats().widget_sweeps >= 1 && h.stats().usable_reads > 0 && h.stats().usable_bad == 0 && h.stats().widget_dups == 0);
        // the game greys artifact 1
        w.mem.W8(w.widget[0] + 0x2ad, 1);
        g.Run(12);
        CHECK(h.SlotUsable(0) == false && h.SlotUsable(1) == true && h.SlotUsable(2) == true);
        w.mem.W8(w.widget[0] + 0x2ad, 0);
        g.Run(12);
        CHECK(h.SlotUsable(0) == true);
        // a byte that is not 0 or 1 is not trusted, and its value expires
        w.mem.W8(w.widget[1] + 0x2ad, 2);
        g.Expire();
        CHECK(!h.SlotUsable(1) && h.stats().usable_bad > 0 && h.SlotUsable(0) == true);
        w.mem.W8(w.widget[1] + 0x2ad, 0);
        g.Run(12);
        CHECK(h.SlotUsable(1) == true);
        // the widget of slot 3 now shows slot 1: it no longer is slot 3's widget, and it is a second widget for slot 1
        w.mem.W64(w.widget[2] + 0x230, w.A.slot[0]);
        g.Run(200);
        CHECK(!h.SlotUsable(2) && h.stats().widget_lost > 0 && h.stats().widget_dups > 0 && h.SlotUsable(0) == true);
        bool lost = false;
        for (const std::string& e : h.TakeEvents())
            lost = lost || e.find("art3 hotbar widget lost") != std::string::npos;
        CHECK(lost);
        CHECK(h.Check().items.size() >= 9);
        CHECK(IsDiagSafe(h.DiagUsable()) && h.DiagUsable().find("art1 usable") != std::string::npos && h.DiagUsable().find("art3 nowidget") != std::string::npos);
        // pawn lost and back: nothing is kept, then everything is found again
        g.Set(0);
        CHECK(!h.SlotUsable(0) && !h.ItemId(0));
        g.Set(w.pawn);
        w.mem.W64(w.widget[2] + 0x230, w.A.slot[2]);
        g.Run(200);
        CHECK(h.SlotUsable(0) == true && h.SlotUsable(2) == true);
        CHECK(!w.mem.wrote);
    }
    {
        // dead and template widgets are not used: pending-kill item, class default object, begun destroying
        Rig g;
        World& w = g.w;
        auto item_flags = [&](u64 obj) {
            u32 idx = 0;
            w.mem.Read(obj + 0xc, &idx, 4);
            return w.objchunk0 + 0x18 * static_cast<u64>(idx) + 8;
        };
        w.mem.W32(item_flags(w.widget[0]), Static::kItemPendingKill);
        w.mem.W32(w.widget[1] + 0x8, Static::kObjClassDefault);
        g.Set(w.pawn);
        g.Run(40);
        CHECK(!g.hud.SlotUsable(0) && !g.hud.SlotUsable(1) && g.hud.SlotUsable(2) == true && g.hud.stats().widget_found == 1);
        w.mem.W32(item_flags(w.widget[0]), Static::kItemUnreachable);
        w.mem.W32(w.widget[1] + 0x8, Static::kObjBeginDestroyed);
        g.Run(300);
        CHECK(!g.hud.SlotUsable(0) && !g.hud.SlotUsable(1) && g.hud.SlotUsable(2) == true);
        // both come back to life: found by the next sweep (every 30 s while a widget is missing)
        w.mem.W32(item_flags(w.widget[0]), 0);
        w.mem.W32(w.widget[1] + 0x8, 0);
        g.Run(1900);
        CHECK(g.hud.SlotUsable(0) == true && g.hud.SlotUsable(1) == true);
    }
    {
        // a class too small to hold the byte: usable is off and says so
        Rig g;
        World& w = g.w;
        w.mem.W32(w.c_widget + 0x50, 0x2ad);
        g.Set(w.pawn);
        g.Run(60);
        CHECK(!g.hud.SlotUsable(0) && !g.hud.SlotUsable(1) && !g.hud.SlotUsable(2) && g.hud.stats().widget_small == 1 && g.hud.stats().widget_sweeps == 0);
        bool fail = false;
        for (const HudCheckItem& i : g.hud.Check().items)
            fail = fail || (i.id == "usable_widget" && i.state == CheckState::Fail);
        CHECK(fail); // a class that cannot hold the byte is a failure of the check
    }
    {
        // no hotbar on screen (no widget objects at all): nothing is published, the sweep repeats, and a widget that appears is picked up
        Rig g;
        World& w = g.w;
        u64 saved[3];
        for (int i = 0; i < 3; ++i) {
            u32 idx = 0;
            w.mem.Read(w.widget[i] + 0xc, &idx, 4);
            const u64 at = w.objchunk0 + 0x18 * static_cast<u64>(idx);
            saved[i] = at;
            w.mem.W64(at, 0);
        }
        g.Set(w.pawn);
        g.Run(1900);
        CHECK(!g.hud.SlotUsable(0) && g.hud.stats().widget_found == 0 && g.hud.stats().widget_sweeps >= 2);
        for (int i = 0; i < 3; ++i)
            w.mem.W64(saved[i], w.widget[i]);
        g.Run(1900);
        CHECK(g.hud.SlotUsable(0) == true && g.hud.SlotUsable(1) == true && g.hud.SlotUsable(2) == true);
    }
}

static void TestHudConfirmedArray() {
    {
        // the layout the device run showed: every cooldown tag in the spec array (c). Nothing falls back.
        Rig g;
        World& w = g.w;
        for (int e = 0; e < kEffN; ++e)
            for (int a = 0; a < 3; ++a)
                w.SetTags(w.A, e, a, {});
        const std::vector<u32> tags[kEffN] = {{w.A.tag[0]}, {w.A.other_tag, w.A.tag[1]}, {w.A.tag[2]}, {w.A.tag[3]}, {w.A.other_tag}, {w.A.tag[0]}, {w.A.tag[0]}, {w.A.tag[0]}};
        for (int e = 0; e < kEffN; ++e)
            w.SetTags(w.A, e, 2, tags[e]);
        g.Set(w.pawn);
        g.Run(40);
        CHECK(g.hud.Cooldown(0) == 500 && g.hud.Cooldown(1) == 875 && g.hud.Cooldown(2) == 0 && g.hud.Cooldown(3) == 950);
        for (int t = 0; t < 4; ++t)
            CHECK(g.hud.ArrayMask(t) == 4 && !g.hud.Disagree(t));
        CHECK(g.hud.stats().fallback_hits == 0 && g.hud.DiagCooldown().find("fallback 0") != std::string::npos);
        bool ok = false;
        for (const HudCheckItem& i : g.hud.Check().items)
            ok = ok || (i.id == "tag_array_fallback" && i.state == CheckState::Ok);
        CHECK(ok);
    }
    {
        // a Def array used by itself is the fallback: still found, counted, reported
        Rig g;
        World& w = g.w;
        g.Set(w.pawn);
        g.Run(40);
        CHECK(g.hud.Cooldown(0) == 500 && g.hud.stats().fallback_hits > 0 && g.hud.DiagCooldown().find("fallback 0") == std::string::npos);
        bool fail = false;
        for (const HudCheckItem& i : g.hud.Check().items)
            fail = fail || (i.id == "tag_array_fallback" && i.state == CheckState::Fail && i.detail.find("Def array") != std::string::npos);
        CHECK(fail);
        CHECK(IsDiagSafe(g.hud.DiagCooldown()));
    }
    {
        // the tag in c and also in a for the same effect: c wins, a is not even consulted for that slot (no fallback hit)
        Rig g;
        World& w = g.w;
        for (int e = 0; e < kEffN; ++e)
            for (int a = 0; a < 3; ++a)
                w.SetTags(w.A, e, a, {});
        w.SetTags(w.A, 7, 0, {w.A.tag[0]});
        w.SetTags(w.A, 7, 2, {w.A.tag[0]});
        g.Set(w.pawn);
        g.Run(40);
        CHECK(g.hud.Cooldown(0) == 500 && g.hud.ArrayMask(0) == 4 && g.hud.stats().fallback_hits == 0);
    }
}

static void TestHudDifferenceClasses() {
    {
        // the effect ran out and the game has not removed it or its count yet: lag, ready, no disagreement
        Rig g;
        World& w = g.w;
        g.Set(w.pawn);
        g.Run(40);
        w.mem.WF(w.world_obj + 0x528, 130.0f);
        g.Run(40);
        CHECK(g.hud.Cooldown(0) == 0 && g.hud.Cooldown(1) == 0 && g.hud.Cooldown(3) == 0 && !g.hud.Disagree(0) && !g.hud.Disagree(1) && !g.hud.Disagree(3));
        CHECK(g.hud.stats().count_lag > 0 && g.hud.stats().disagree == 0 && g.hud.stats().skipped_match == 0);
        bool cls = false, cd_end = false;
        for (const std::string& e : g.hud.TakeEvents()) {
            cls = cls || e.find("art1 class agree to lag") != std::string::npos;
            cd_end = cd_end || e.find("art1 cd end") != std::string::npos;
        }
        CHECK(cls && cd_end);
        // the container drops the effects and the counts together: back to agreement, one more event
        w.SetTagCounts(w.A, {});
        for (int e = 0; e < kEffN; ++e)
            for (int a = 0; a < 3; ++a)
                w.SetTags(w.A, e, a, {});
        g.Run(40);
        bool back = false;
        for (const std::string& e : g.hud.TakeEvents())
            back = back || e.find("art1 class lag to agree") != std::string::npos;
        CHECK(back && g.hud.Cooldown(0) == 0);
    }
    {
        // only a flagged effect carries the tag while the count says cooling: skip, ready, no disagreement
        Rig g;
        World& w = g.w;
        NoDecoys(w);
        for (const int e : {0, 7})
            for (int a = 0; a < 3; ++a)
                w.SetTags(w.A, e, a, {});
        w.SetTags(w.A, 5, 0, {w.A.tag[0]}); // the flagged one
        g.Set(w.pawn);
        g.Run(40);
        CHECK(g.hud.Cooldown(0) == 0 && !g.hud.Disagree(0) && g.hud.CooldownSource(0) == 1 && g.hud.stats().skipped_match > 0 && g.hud.stats().disagree == 0);
        bool cls = false;
        for (const std::string& e : g.hud.TakeEvents())
            cls = cls || (e.find("art1 class agree to skip") != std::string::npos && e.find("art1:e5/a/") != std::string::npos && e.find("/skip") != std::string::npos);
        CHECK(cls);
    }
    {
        // nothing carries the tag at all and the count says cooling: unexplained, a disagreement that lasts (counted as persistent)
        Rig g;
        World& w = g.w;
        NoDecoys(w);
        for (const int e : {0, 7})
            for (int a = 0; a < 3; ++a)
                w.SetTags(w.A, e, a, {});
        g.Set(w.pawn);
        g.Run(40);
        CHECK(g.hud.Cooldown(0) == 1000 && g.hud.Disagree(0) && g.hud.CooldownSource(0) == 2 && g.hud.stats().disagree_persist >= 1);
        bool cls = false, start = false;
        for (const std::string& e : g.hud.TakeEvents()) {
            cls = cls || e.find("art1 class agree to unexplained") != std::string::npos;
            start = start || (e.find("art1 cd start") != std::string::npos && e.find("src count") != std::string::npos);
        }
        CHECK(cls && start);
        // an effect shows up later: the count led the walk, and by how long
        w.mem.WF(w.world_obj + 0x528, 101.0f);
        g.Run(12);
        w.mem.WF(w.world_obj + 0x528, 102.5f);
        w.SetTags(w.A, 7, 2, {w.A.tag[0]});
        g.Run(12);
        CHECK(g.hud.Cooldown(0) > 0 && g.hud.Cooldown(0) < 1000 && !g.hud.Disagree(0) && g.hud.stats().count_leads == 1);
        bool led = false;
        for (const std::string& e : g.hud.TakeEvents())
            led = led || e.find("art1 count led the walk by 2.50 s") != std::string::npos;
        CHECK(led);
    }
    {
        // a one-walk blip is not persistent: the count says no for exactly one walk while the effect runs
        Rig g;
        World& w = g.w;
        g.Set(w.pawn);
        g.Run(40);
        const u64 before = g.hud.stats().disagree_persist;
        w.SetTagCounts(w.A, {{w.A.tag[1], 1}, {w.A.tag[3], 1}});
        g.Run(6);
        CHECK(g.hud.Disagree(0) && g.hud.stats().disagree > 0);
        w.SetTagCounts(w.A, {{w.A.tag[0], 1}, {w.A.tag[1], 1}, {w.A.tag[3], 1}});
        g.Run(40);
        CHECK(!g.hud.Disagree(0) && g.hud.stats().disagree_persist == before);
    }
}

static void TestHudCooldownEvents() {
    {
        // a cooldown that ends when it should: elapsed matches, not early
        Rig g;
        World& w = g.w;
        g.Set(w.pawn);
        g.Run(40);
        bool start = false;
        for (const std::string& e : g.hud.TakeEvents())
            start = start || e.find("art1 cd start now 100.00 remaining 10.00 of 20.00 src walk count 1") != std::string::npos;
        CHECK(start && g.hud.stats().cd_starts == 3 && g.hud.stats().cd_ends == 0); // art1, art2 and the potion
        w.mem.WF(w.world_obj + 0x528, 110.5f);
        w.SetTagCounts(w.A, {{w.A.tag[1], 1}, {w.A.tag[3], 1}});
        g.Run(40);
        bool end = false;
        for (const std::string& e : g.hud.TakeEvents())
            end = end || e.find("art1 cd end elapsed 10.50 expected 10.00 early 0") != std::string::npos;
        CHECK(end && g.hud.stats().early_ends == 0 && g.hud.stats().cd_ends >= 1);
    }
    {
        // the cooldown vanishes with time left (the event of the device run: dock READY while the game shows a cooldown)
        Rig g;
        World& w = g.w;
        g.Set(w.pawn);
        g.Run(40);
        g.hud.TakeEvents();
        for (const int e : {0, 5, 6, 7})
            for (int a = 0; a < 3; ++a)
                w.SetTags(w.A, e, a, {});
        w.SetTagCounts(w.A, {{w.A.tag[1], 1}, {w.A.tag[3], 1}});
        g.Run(40);
        CHECK(g.hud.Cooldown(0) == 0 && g.hud.stats().early_ends >= 1);
        bool early = false;
        for (const std::string& e : g.hud.TakeEvents())
            early = early || (e.find("art1 cd end elapsed 0.00 expected 10.00 early 1") != std::string::npos);
        CHECK(early);
        CHECK(g.hud.DiagEvents().size() > 10 && IsDiagSafe(g.hud.DiagEvents()) && IsDiagSafe(g.hud.DiagCooldown()));
    }
    {
        // the event queue is bounded: a flapping slot cannot grow it
        Rig g;
        World& w = g.w;
        g.Set(w.pawn);
        g.Run(40);
        for (int i = 0; i < 400; ++i) {
            w.SetTagCounts(w.A, {{w.A.tag[0], (i & 1) ? 1 : 0}, {w.A.tag[1], 1}, {w.A.tag[3], 1}});
            g.Run(6);
        }
        CHECK(g.hud.TakeEvents().size() <= 64 && g.hud.TakeEvents().empty());
    }
}

static void TestModuleUsableNames() {
    constexpr std::int64_t kAbs = -2000000000;
    const EdenDsmodModuleApi* api = eden_dsmod_get_module(EDEN_DSMOD_MODULE_ABI_VERSION, EDEN_DSMOD_MODULE_ABI_HASH);
    Ctx ctx;
    World w;
    ctx.mem = &w.mem;
    EdenDsmodHostApi host = w.Host(ctx);
    void* inst = api->create(&host, nullptr);
    for (int i = 0; i < 400; ++i)
        api->sample(inst, &host);
    Capture& c = ctx.cap;
    CHECK(c.i64.at("mcd.art1.usable") == 1 && c.i64.at("mcd.art2.usable") == 1 && c.i64.at("mcd.art3.usable") == 1);
    CHECK(c.text.at("mcd.art1.name") == "Fireworks Arrow" && c.text.at("mcd.art2.name") == "Soul Healer" && c.text.at("mcd.potion.name") == "Health Potion" &&
          c.text.count("mcd.art3.name") == 0);
    CHECK(c.text.count("mcd.usable.diag") == 1 && c.text.count("mcd.cd.events.diag") == 1 && c.i64.at("mcd.cd.starts") >= 3 && c.i64.at("mcd.cd.fallback") > 0);
    CHECK(c.i64.at("mcd.cd.lag") == 0 && c.i64.at("mcd.cd.early_ends") == 0 && c.i64.at("mcd.cd.disagree_persist") == 0);
    CHECK(LogHas(c, "[mcd] cd art1 cd start") && LogHas(c, "[mcd] art2 name 'Soul Healer' from item id 'SOUL HEALER'"));
    CHECK(c.i64.count("mcd.art1.unconfirmed") == 0 && c.i64.count("mcd.emeralds.unconfirmed") == 0 && c.i64.count("mcd.arrows.unconfirmed") == 0);
    CHECK(c.text.at("mcd.arrows.src") == "ArrowItemSlot.Count");
    // the game greys artifact 2 (not enough souls)
    w.mem.W8(w.widget[1] + 0x2ad, 1);
    for (int i = 0; i < 40; ++i)
        api->sample(inst, &host);
    CHECK(c.i64.at("mcd.art1.usable") == 1 && c.i64.at("mcd.art2.usable") == 0 && c.i64.at("mcd.art3.usable") == 1);
    // a hostile item id: the name is plain text whatever the id holds, and a gone id publishes an empty name
    w.mem.W32(w.A.inst[0] + 0x450, w.Idx("  __fire--Arrow__!!  <b>x</b>"));
    for (int i = 0; i < 40; ++i)
        api->sample(inst, &host);
    CHECK(PrettySafe(c.text.at("mcd.art1.name"), 28) && c.text.at("mcd.art1.name") == "Fire Arrow B X B");
    // an id with control and non-ASCII bytes: whatever the name reader makes of it, the published name is plain text
    w.mem.W32(w.A.inst[0] + 0x450, w.Idx("CafÃ©[0m_Blade"));
    for (int i = 0; i < 40; ++i)
        api->sample(inst, &host);
    CHECK(PrettySafe(c.text.at("mcd.art1.name"), 28));
    w.mem.W64(w.A.slot[0] + 0x208, 0);
    for (int i = 0; i < 40; ++i)
        api->sample(inst, &host);
    CHECK(c.text.at("mcd.art1.name").empty() && c.text.at("mcd.art2.name") == "Soul Healer");
    // widgets vanish: usable goes absent instead of staying
    for (int i = 0; i < 3; ++i) {
        u32 idx = 0;
        w.mem.Read(w.widget[i] + 0xc, &idx, 4);
        w.mem.W64(w.objchunk0 + 0x18 * static_cast<u64>(idx), 0);
    }
    for (int i = 0; i < 200; ++i)
        api->sample(inst, &host);
    CHECK(c.i64.at("mcd.art1.usable") == kAbs && c.i64.at("mcd.art2.usable") == kAbs && c.i64.at("mcd.art3.usable") == kAbs);
    CHECK(AllDiagSafe(c) && !w.mem.wrote);
    // the pawn goes away: names and usable are absent too
    w.mem.W64(w.pc + 0x360, 0);
    for (int i = 0; i < 40; ++i)
        api->sample(inst, &host);
    CHECK(c.i64.at("mcd.art1.usable") == kAbs && c.text.at("mcd.art2.name").empty() && c.text.at("mcd.potion.name").empty());
    api->destroy(inst);
}

#include "01006C100EC08000_hide_tests.inc"
#include "01006C100EC08000_path_tests.inc"
#include "01006C100EC08000_snapshot_tests.inc"

// ---- what the module reads, per tick and per second, section by section ------------------------------------------------------------
// The module as the host drives it (one sample and one tick per host tick), in four scenes: the hide switch off with nothing happening, the hide switch off in a fight-like scene (cooldowns
// running, health and souls moving), and the same two with the dock hidden. `ReadProfile` returns the reads the module made (the host's count of read_memory calls) over a stretch of ticks.
struct Profile {
    double per_tick = 0;     // module reads a tick, average
    double per_second = 0;   // at 60 ticks a second
    u64 worst = 0;           // the most reads any one tick carried
    int ticks_with_reads = 0, ticks = 0;
    std::string window;      // the module's own window line (reads by section)
    u64 worst_in_window = 0;
};
struct ProfileScene {
    ConstClock const_clock; // the sweeps' wall-clock budgets (McdUe::NowUs) made the read counts depend on machine speed (ASan); a clock that never advances ends no budget
    Ctx ctx;
    HideWorld w;
    EdenDsmodHostApi host{};
    const EdenDsmodModuleApi* api = nullptr;
    void* inst = nullptr;
    explicit ProfileScene(bool toggle, const char* config, HideOpts o = HideOpts{}) : w(o) {
        ctx.mem = &w.mem;
        w.mem.allow_writes = true;
        ctx.heap_begin = 0x40000000;
        ctx.heap_end = 0x60000000;
        ctx.i64_in[McdHide::kFlagKey] = toggle ? 1 : 0;
        ctx.i64_in["__aux_present"] = 1;
        ctx.text_in["__page"] = "dock";
        host = w.Host(ctx);
        host.get_heap_begin = CbHeapBegin;
        host.get_heap_end = CbHeapEnd;
        host.capabilities = EDEN_DSMOD_CAP_WRITE_MEMORY;
        api = eden_dsmod_get_module(EDEN_DSMOD_MODULE_ABI_VERSION, EDEN_DSMOD_MODULE_ABI_HASH);
        inst = api->create(&host, config);
    }
    ~ProfileScene() { api->destroy(inst); }
    void Tick() {
        api->sample(inst, &host);
        api->tick(inst, &host);
    }
    void Warm(int n) {
        for (int i = 0; i < n; ++i)
            Tick();
    }
    // `mutate(i)` runs before each tick (the game's side: health moving, the clock)
    Profile Measure(int n, const std::function<void(int)>& mutate = {}) {
        Profile p;
        ctx.cap.logs.clear();
        const u64 r0 = w.mem.reads;
        for (int i = 0; i < n; ++i) {
            if (mutate)
                mutate(i);
            const u64 b = w.mem.reads;
            Tick();
            const u64 d = w.mem.reads - b;
            p.worst = std::max(p.worst, d);
            p.ticks_with_reads += d > 0 ? 1 : 0;
            ++p.ticks;
        }
        p.per_tick = static_cast<double>(w.mem.reads - r0) / n;
        p.per_second = p.per_tick * 60.0;
        for (const std::string& l : ctx.cap.logs)
            if (l.find("reads per call over") != std::string::npos)
                p.window = l;
        return p;
    }
};
static void PrintProfile(const char* what, const Profile& p) {
    std::printf("read profile, %s: %.2f reads a tick = %.0f a second, worst tick %llu, ticks with a read %d of %d\n  %s\n", what, p.per_tick, p.per_second, static_cast<unsigned long long>(p.worst),
                p.ticks_with_reads, p.ticks, p.window.c_str());
}
static void TestReadProfile() {
    constexpr int kN = 1800;
    const auto fight = [](ProfileScene& s) {
        return [&s](int i) {
            s.w.mem.WF(s.w.health_set + 0x30, 50.0f + static_cast<float>(i % 40));
            s.w.mem.WF(s.w.item_set + 0x4c, static_cast<float>(i % 90));
        };
    };
    Profile idle_off, fight_off, idle_on, fight_on;
    {
        ProfileScene s(false, "{\"mcd_hide_stage\": 2}");
        s.w.SetTagCounts(s.w.A, {});
        s.w.mem.WF(s.w.world_obj + 0x528, 130.0f); // every cooldown is over
        s.Warm(2400);
        idle_off = s.Measure(kN);
        PrintProfile("hide off, idle", idle_off);
        // a fight: the three cooldowns and the potion run (the clock stays where the effects started), health and souls move every tick
        s.w.SetTagCounts(s.w.A, {{s.w.A.tag[0], 1}, {s.w.A.tag[1], 1}, {s.w.A.tag[2], 0}, {s.w.A.tag[3], 1}, {s.w.A.other_tag, 5}});
        s.w.mem.WF(s.w.world_obj + 0x528, 100.0f);
        s.Warm(120);
        fight_off = s.Measure(kN, fight(s));
        PrintProfile("hide off, fight", fight_off);
    }
    {
        ProfileScene s(true, "{\"mcd_hide_stage\": 2}");
        s.w.SetTagCounts(s.w.A, {});
        s.w.mem.WF(s.w.world_obj + 0x528, 130.0f);
        s.Warm(2400);
        const bool hiding = s.ctx.cap.i64.at("mcd.hide.state") == 1;
        idle_on = s.Measure(kN);
        PrintProfile("hiding, idle", idle_on);
        s.w.SetTagCounts(s.w.A, {{s.w.A.tag[0], 1}, {s.w.A.tag[1], 1}, {s.w.A.tag[2], 0}, {s.w.A.tag[3], 1}, {s.w.A.other_tag, 5}});
        s.w.mem.WF(s.w.world_obj + 0x528, 100.0f);
        s.Warm(120);
        fight_on = s.Measure(kN, fight(s));
        PrintProfile("hiding, fight", fight_on);
        CHECK(hiding && s.ctx.cap.i64.at("mcd.hide.state") == 1 && s.ctx.cap.i64.at("mcd.hide.validation_failures") == 0);
    }
    // limits: health and souls at 10 Hz and the effect walk at 6 Hz raised the reads (idle 308 to 404 a second, fight 441 to 678); the limits sit a fifth above. // The limits
    CHECK(idle_off.per_second <= 480 && idle_off.worst <= 100 && idle_off.ticks_with_reads * 100 <= idle_off.ticks * 55);
    CHECK(fight_off.per_second <= 760 && fight_off.worst <= 110);
    CHECK(idle_on.per_second <= 600 && idle_on.worst <= 110);
    CHECK(fight_on.per_second <= 880 && fight_on.worst <= 130);
}

// The sample rate from the manifest: honoured, and clamped to 1..60 (0, a huge number and a negative one end at the clamps; no key = 3 a second)
static void TestSampleRateKey() {
    const auto per_second = [](const char* cfg) {
        ProfileScene s(false, cfg);
        s.Warm(1500);
        return s.Measure(600).per_second;
    };
    const double d3 = per_second("{\"mcd_hide_stage\": 0}"), h1 = per_second("{\"mcd_hide_stage\": 0, \"mcd_sample_hz\": 1}"), h3 = per_second("{\"mcd_hide_stage\": 0, \"mcd_sample_hz\": 3}");
    const double h10 = per_second("{\"mcd_sample_hz\": 10}"), h60 = per_second("{\"mcd_sample_hz\": 60}");
    std::printf("sample rate key: default %.0f, 1 Hz %.0f, 3 Hz %.0f, 10 Hz %.0f, 60 Hz %.0f reads a second\n", d3, h1, h3, h10, h60);
    CHECK(std::fabs(d3 - h3) < 1.0 && h1 < h3 * 0.6 && h10 > h3 * 1.5 && h60 > h10);
    CHECK(std::fabs(per_second("{\"mcd_sample_hz\": 0}") - h1) < 1.0);        // below the range: 1
    CHECK(std::fabs(per_second("{\"mcd_sample_hz\": 999}") - h60) < 1.0);     // above it: 60
    CHECK(std::fabs(per_second("{\"mcd_sample_hz\": \"x\"}") - d3) < 1.0);    // not a number: the default
}

// No published value lags the game by more than its sample period (health: its own, the rest: the sample period of 20 ticks), at every phase
static void TestPublishedLag() {
    ProfileScene s(false, "{\"mcd_hide_stage\": 0}");
    s.Warm(1500);
    const auto lag = [&](const char* key, u64 addr, float base, int limit) {
        int worst = 0;
        for (int ph = 0; ph < 20; ++ph) {
            s.Warm(ph + 1);
            const float v = base + static_cast<float>(ph + 1);
            s.w.mem.WF(addr, v);
            int n = 0;
            while (n < 60) {
                s.Tick();
                ++n;
                if (s.ctx.cap.f64.count(key) && std::fabs(s.ctx.cap.f64.at(key) - v) < 1e-3)
                    break;
            }
            worst = std::max(worst, n);
        }
        return worst <= limit;
    };
    CHECK(lag("mcd.health", s.w.health_set + 0x30, 20.0f, 11));
    CHECK(lag("mcd.souls", s.w.item_set + 0x4c, 20.0f, 21));
}

// The cooldown display: between two passes it advances on the module's own clock (smoothly, not in steps of a pass), and stands still while the game clock does
static void TestCooldownSmooth() {
    ProfileScene s(false, "{\"mcd_hide_stage\": 0}");
    McdUe::s64 now = 50000000;
    McdUe::SetTestClock([&] { return now; });
    s.w.mem.WF(s.w.world_obj + 0x528, 100.0f);
    const auto tick = [&] {
        now += 16667;
        s.Tick();
    };
    for (int i = 0; i < 1500; ++i)
        tick();
    // the game clock stands still: the display stands still
    std::vector<std::int64_t> frozen;
    for (int i = 0; i < 80; ++i) {
        tick();
        frozen.push_back(s.ctx.cap.i64.at("mcd.art1.cd"));
    }
    bool still = true;
    for (std::size_t i = 10; i < frozen.size(); ++i)
        still = still && frozen[i] == frozen[10];
    CHECK(frozen[10] > 0 && still);
    // the game clock runs: the display falls on every tick between two passes, never goes up, and never lags a pass by more than a step
    float t = 100.0f;
    std::vector<std::int64_t> run;
    for (int i = 0; i < 200; ++i) {
        t += 1.0f / 60.0f;
        s.w.mem.WF(s.w.world_obj + 0x528, t);
        tick();
        if (i >= 60)
            run.push_back(s.ctx.cap.i64.at("mcd.art1.cd"));
    }
    int falls = 0;
    bool monotone = true;
    for (std::size_t i = 1; i < run.size(); ++i) {
        monotone = monotone && run[i] <= run[i - 1];
        falls += run[i] < run[i - 1] ? 1 : 0;
    }
    std::printf("cooldown display: %d falling ticks of %d, from %lld to %lld permille\n", falls, static_cast<int>(run.size()), static_cast<long long>(run.front()), static_cast<long long>(run.back()));
    CHECK(monotone && run.front() > run.back() && falls >= 40);
    McdUe::SetTestClock({});
}

#include "mcd_map.h"
#include "01006C100EC08000_map_tests.inc"
#include <array>
#include <chrono>
#include "mcd_mapview.h"
#include "mcd_path_dump.h"
#include "01006C100EC08000_map_view_tests.inc"
#include "01006C100EC08000_path_core_tests.inc"
#include "01006C100EC08000_reuse_tests.inc"
#include "01006C100EC08000_load_tests.inc"
#include "01006C100EC08000_switch_tests.inc"
#include "01006C100EC08000_arrow_tests.inc"
#include "01006C100EC08000_rebuild_tests.inc"

static const char* g_where = "start"; // the test being run, named by the handler below when a test throws (the output is unbuffered, a crash used to lose it)

static int RealMain();
int main() {
    try {
        return RealMain();
    } catch (const std::exception& e) {
        std::fprintf(stderr, "EXCEPTION in %s: %s\n", g_where, e.what());
        return 3;
    }
}
static int RealMain() {
    std::setvbuf(stdout, nullptr, _IONBF, 0); // keep output ahead of a sanitizer abort
    McdUe::Hud::SetPathMissingGraceUs(0); // the fallback tests run without the 5 s wait for a missing property; the tests of that wait set it
    if (const char* rep = getenv("MCD_ONLY_MODULE")) { // TestModule alone, repeated (a flaky key lookup was seen once in three full runs)
        for (int i = 0, n = std::atoi(rep); i < n; ++i) {
            g_where = "TestModule"; TestModule();
        }
        std::printf("%d checks, %d failed\n", g_checks, g_fail);
        return g_fail != 0;
    }
    if (getenv("MCD_ONLY_SWITCH")) { // a quick run of the switch test alone
        g_where = "TestSwitchLag"; TestSwitchLag();
        g_where = "TestNeedlessPass"; TestNeedlessPass();
        g_where = "TestSpecialArrows"; TestSpecialArrows();
        g_where = "TestSpecialArrowReads"; TestSpecialArrowReads();
        g_where = "TestRebuiltUsable"; TestRebuiltUsable(); g_where = "TestRebuiltReplay"; TestRebuiltReplay(); g_where = "TestRebuiltLevelStart"; TestRebuiltLevelStart(); g_where = "TestRebuiltCleanup"; TestRebuiltCleanup(); g_where = "TestRebuiltLoad"; TestRebuiltLoad(); g_where = "TestRebuiltDead"; TestRebuiltDead();
        g_where = "TestRebuiltReads"; TestRebuiltReads();
        std::printf("%d checks, %d failed\n", g_checks, g_fail);
        return g_fail != 0;
    }
    g_where = "TestBuildGate"; TestBuildGate();
    g_where = "TestNames"; TestNames();
    g_where = "TestObjects"; TestObjects();
    g_where = "TestIndex"; TestIndex();
    g_where = "TestProperties"; TestProperties();
    g_where = "TestTypedReads"; TestTypedReads();
    g_where = "TestChain"; TestChain();
    g_where = "TestInstanceSearch"; TestInstanceSearch();
    g_where = "TestSelfCheck"; TestSelfCheck();
    g_where = "TestModule"; TestModule();
    g_where = "TestXpCurve"; TestXpCurve();
    g_where = "TestCooldownMath"; TestCooldownMath();
    g_where = "TestDiagSafe"; TestDiagSafe();
    g_where = "TestHudHappy"; TestHudHappy();
    g_where = "TestHudTagArrays"; TestHudTagArrays();
    g_where = "TestHudTagCountFallback"; TestHudTagCountFallback();
    g_where = "TestHudHostileEffects"; TestHudHostileEffects();
    g_where = "TestHudSlots"; TestHudSlots();
    g_where = "TestHudOffsets"; TestHudOffsets();
    g_where = "TestHudPawnSwap"; TestHudPawnSwap();
    g_where = "TestHudEmeralds"; TestHudEmeralds();
    g_where = "TestModuleHud"; TestModuleHud();
    g_where = "TestPrettyIdentifier"; TestPrettyIdentifier();
    g_where = "TestHudItemIds"; TestHudItemIds();
    g_where = "TestHudUsable"; TestHudUsable();
    g_where = "TestHudActive"; TestHudActive();
    g_where = "TestHudConfirmedArray"; TestHudConfirmedArray();
    g_where = "TestHudDifferenceClasses"; TestHudDifferenceClasses();
    g_where = "TestHudCooldownEvents"; TestHudCooldownEvents();
    g_where = "TestModuleUsableNames"; TestModuleUsableNames();
    g_where = "TestHide"; TestHide();
    g_where = "TestHudPath"; TestHudPath();
    g_where = "TestHudPathLoss"; TestHudPathLoss();
    g_where = "TestHudPathHiderValidation"; TestHudPathHiderValidation();
    g_where = "TestHidePathTiming"; TestHidePathTiming();
    g_where = "TestModuleSnapshotPublishing"; TestModuleSnapshotPublishing();
    g_where = "TestReadProfile"; TestReadProfile();
    g_where = "TestSampleRateKey"; TestSampleRateKey();
    g_where = "TestPublishedLag"; TestPublishedLag();
    g_where = "TestCooldownSmooth"; TestCooldownSmooth();
    if (getenv("MCD_HIDESTART")) { // only the hide start timing
        g_where = "TestHideStartTime"; TestHideStartTime();
        g_where = "TestHeaderWindow"; TestHeaderWindow();
        g_where = "TestHidePathTiming"; TestHidePathTiming();
        std::printf("%d checks, %d failed\n", g_checks, g_fail);
        return g_fail ? 1 : 0;
    }
    if (getenv("MCD_MAPONLY")) {
        g_where = "TestEmeraldsStay"; TestEmeraldsStay();
        g_where = "TestMapHiddenCounter"; TestMapHiddenCounter();
        g_where = "TestStatActorNearGameBp"; TestStatActorNearGameBp();
        g_where = "TestMapRenderLog"; TestMapRenderLog();
    g_where = "TestMapViewZoom"; TestMapViewZoom();
        g_where = "TestMapViewRender"; TestMapViewRender();
        g_where = "TestMapViewMarkers"; TestMapViewMarkers();
        g_where = "TestMapPins"; TestMapPins();
        g_where = "TestObjectiveMarker"; TestObjectiveMarker();
        g_where = "TestPathCore"; TestPathCore();
        g_where = "TestAddressReuse"; TestAddressReuse();
        g_where = "TestLoadWatch"; TestLoadWatch();
        g_where = "TestLoadReplays"; TestLoadReplays();
        g_where = "TestLoadState"; TestLoadState();
        g_where = "TestSwitchLag"; TestSwitchLag();
        g_where = "TestNeedlessPass"; TestNeedlessPass();
        g_where = "TestSpecialArrows"; TestSpecialArrows();
        g_where = "TestSpecialArrowReads"; TestSpecialArrowReads();
        g_where = "TestRebuiltUsable"; TestRebuiltUsable(); g_where = "TestRebuiltReplay"; TestRebuiltReplay(); g_where = "TestRebuiltLevelStart"; TestRebuiltLevelStart(); g_where = "TestRebuiltCleanup"; TestRebuiltCleanup(); g_where = "TestRebuiltLoad"; TestRebuiltLoad(); g_where = "TestRebuiltDead"; TestRebuiltDead();
        g_where = "TestRebuiltReads"; TestRebuiltReads();
        g_where = "TestLoadScreen"; TestLoadScreen();
        g_where = "TestMapViewData"; TestMapViewData();
        g_where = "TestMapViewLevels"; TestMapViewLevels();
    g_where = "TestMapViewNoRows"; TestMapViewNoRows();
    g_where = "TestMapViewBigLevel"; TestMapViewBigLevel();
    g_where = "TestMapViewWholeFit"; TestMapViewWholeFit();
        std::printf("%d checks, %d failed\n", g_checks, g_fail);
        return g_fail ? 1 : 0;
    }
    g_where = "TestMapHelpers"; TestMapHelpers();
    g_where = "TestMapProbe"; TestMapProbe();
    g_where = "TestMapProbeRetry"; TestMapProbeRetry();
    g_where = "TestMapProbeWorldChange"; TestMapProbeWorldChange();
    g_where = "TestMapProbeReads"; TestMapProbeReads();
    g_where = "TestEmeraldsStay"; TestEmeraldsStay();
    g_where = "TestMapHiddenCounter"; TestMapHiddenCounter();
    g_where = "TestStatActorNearGameBp"; TestStatActorNearGameBp();
    g_where = "TestMapRenderLog"; TestMapRenderLog();
    g_where = "TestMapViewZoom"; TestMapViewZoom();
    g_where = "TestMapViewRender"; TestMapViewRender();
    g_where = "TestMapViewMarkers"; TestMapViewMarkers();
    g_where = "TestMapPins"; TestMapPins();
    g_where = "TestObjectiveMarker"; TestObjectiveMarker();
    g_where = "TestPathCore"; TestPathCore();
    g_where = "TestAddressReuse"; TestAddressReuse();
    g_where = "TestLoadWatch"; TestLoadWatch();
    g_where = "TestLoadReplays"; TestLoadReplays();
        g_where = "TestLoadState"; TestLoadState();
        g_where = "TestSwitchLag"; TestSwitchLag();
        g_where = "TestNeedlessPass"; TestNeedlessPass();
        g_where = "TestSpecialArrows"; TestSpecialArrows();
        g_where = "TestSpecialArrowReads"; TestSpecialArrowReads();
        g_where = "TestRebuiltUsable"; TestRebuiltUsable(); g_where = "TestRebuiltReplay"; TestRebuiltReplay(); g_where = "TestRebuiltLevelStart"; TestRebuiltLevelStart(); g_where = "TestRebuiltCleanup"; TestRebuiltCleanup(); g_where = "TestRebuiltLoad"; TestRebuiltLoad(); g_where = "TestRebuiltDead"; TestRebuiltDead();
        g_where = "TestRebuiltReads"; TestRebuiltReads();
    g_where = "TestLoadScreen"; TestLoadScreen();
    g_where = "TestMapViewData"; TestMapViewData();
    g_where = "TestMapViewTabAndReads"; TestMapViewTabAndReads();
    g_where = "TestMapViewLevels"; TestMapViewLevels();
    g_where = "TestMapViewNoRows"; TestMapViewNoRows();
    g_where = "TestMapViewBigLevel"; TestMapViewBigLevel();
    g_where = "TestMapViewWholeFit"; TestMapViewWholeFit();
    std::printf("%d checks, %d failed\n", g_checks, g_fail);
    return g_fail ? 1 : 0;
}
