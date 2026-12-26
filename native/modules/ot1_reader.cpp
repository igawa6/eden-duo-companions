// SPDX-License-Identifier: GPL-3.0-or-later
#include "ot1_reader.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstring>

#include "ot1_files.h"  // PlainName

namespace ot1 {
namespace {

struct BuildRoots {
    const char* build;  // first 16 hex digits of the main NSO build id
    uint64_t names;     // FName's table: TStaticIndirectArrayThreadSafeRead<FNameEntry>*
    uint64_t objects;   // GUObjectArray
};
// From the code that uses them (tools/octopath-traveler/NOTES.md).
constexpr BuildRoots kBuilds[] = {
    {"67DACC049CEEE858", 0x499eb60, 0x49a5880},  // update 1.0.5 (v327680)
};

// Unreal Engine 4.18, 64 bits.
constexpr uint32_t kNamesPerChunk = 0x4000;
constexpr uint64_t kNameCount = 0x1000, kEntryText = 0x10;       // FNameEntry: index << 1 | wide, next, text
constexpr uint64_t kArrayItems = 0x10, kArrayMax = 0x18, kArrayNum = 0x1c, kItemSize = 0x18;
constexpr uint64_t kClass = 0x10, kName = 0x18;                  // UObject
constexpr uint64_t kNext = 0x28, kSuper = 0x30, kChildren = 0x38;  // UField, UStruct
constexpr uint64_t kStructSize = 0x40, kParamsSize = 0x8e;         // UStruct, UFunction
constexpr uint64_t kRowStruct = 0x28, kRowMap = 0x30, kRowSize = 0x18;  // UDataTable: FName -> data, two hash links
constexpr uint64_t kElementSize = 0x34, kOffset = 0x44, kTail = 0x70;  // UProperty; its subclasses' members start at 0x70

struct ObjectHeader {
    uint64_t vtable;
    uint32_t flags, index;
    uint64_t cls;
    uint32_t name, number;
};
static_assert(sizeof(ObjectHeader) == 0x20);

// LevelManager (native, not reflected): GetCurrentLevelDataID and GetCurrentLevelName return these.
constexpr uint64_t kLevelId = 0x36c, kLevelName = 0x378;

const std::vector<std::string> kWanted = {  // by Known
    "KSSaveDataManagerBP_C", "LevelManagerBP_C", "TimeManagerBP_C", "BattleManagerBP_C", "KSGameInstanceBP_C",
    "KSGameStatics:Default__KSGameStatics", "EventFunction:Default__EventFunction", "KSCharacterFunction:Default__KSCharacterFunction",
    "LibMainMenu_C:Default__LibMainMenu_C", "LibAilment_C:Default__LibAilment_C", "ItemFunction_C:Default__ItemFunction_C",
    "DataTable:ItemDB", "DataTable:AilmentData", "LibCharacter_C:Default__LibCharacter_C", "LibCharaUtil_C:Default__LibCharaUtil_C"};
constexpr int kScanBudget = 8192;  // object slots a tick

bool InBattle(const View& manager) {
    const int flow = manager.Int("CurrentFlow", -1);
    // Battle start through end-turn, plus tutorial, break and event turns.
    return ((flow >= 2 && flow <= 12) || (flow >= 19 && flow <= 21)) && !manager.Bool("IsViewerMode");
}

} // namespace

bool NoCase::operator()(const std::string& a, const std::string& b) const {
    return std::lexicographical_compare(a.begin(), a.end(), b.begin(), b.end(), [](unsigned char x, unsigned char y) { return std::tolower(x) < std::tolower(y); });
}

const char* const kBattleMenus[3] = {"CommandMainMenu", "CommandSecondMenu", "CommandThirdMenu"};
const char* const kSlotNames[kSlots] = {"Sword", "Lance", "Dagger", "Axe", "Bow", "Rod", "Shield", "Head", "Body", "Accessory_00", "Accessory_01"};
const char* const kStatNames[kStats] = {"HP", "MP", "BP", "SP", "ATK", "DEF", "MATK", "MDEF", "ACC", "EVA", "CON", "AGI"};

// ---- Engine ---------------------------------------------------------------------------------

bool Engine::Init(const EdenDsmodHostApi* host, const char* build_hex, std::string& why) {
    g.Set(host);
    const BuildRoots* r = nullptr;
    for (const BuildRoots& b : kBuilds)
        if (build_hex && std::strncmp(build_hex, b.build, 16) == 0) r = &b;
    if (!r) { why = "unsupported game version"; return false; }
    names_ = host->main_base + r->names;
    objects_ = host->main_base + r->objects;
    return true;
}

std::string Engine::Entry(uint32_t index) {
    const uint64_t table = g.Get<uint64_t>(names_);
    const int32_t count = g.Get<int32_t>(table + kNameCount);
    if (!table || count <= 0 || index >= uint32_t(count)) return {};
    const uint64_t chunk = g.Get<uint64_t>(table + 8ull * (index / kNamesPerChunk));
    const uint64_t entry = chunk ? g.Get<uint64_t>(chunk + 8ull * (index % kNamesPerChunk)) : 0;
    const uint32_t head = g.Get<uint32_t>(entry);
    if (!entry || head >> 1 != index) return {};
    std::string s;
    // (an entry is only as long as its text: read in small steps, so as not to run off its page)
    if (head & 1) {
        for (uint64_t at = entry + kEntryText; s.size() < 1024; at += 4) {  // TCHAR has 4 bytes here
            const uint32_t c = g.Get<uint32_t>(at);
            if (!c) break;
            s += c < 0x80 ? char(c) : '?';
        }
        return s;
    }
    for (uint64_t at = entry + kEntryText; s.size() < 1024;) {
        char part[8];
        const size_t n = 8 - size_t(at & 7);
        if (!g.Read(at, part, n)) break;
        const size_t len = strnlen(part, n);
        s.append(part, len);
        if (len < n) break;
        at += n;
    }
    return s;
}

std::string Engine::NameOf(uint32_t index, uint32_t number) {
    const uint64_t key = uint64_t(number) << 32 | index;
    auto it = name_cache_.find(key);
    if (it != name_cache_.end()) return it->second;
    std::string s = Entry(index);
    if (s.empty()) return s;  // (not there yet: not cached)
    if (number) s += "_" + std::to_string(number - 1);
    if (name_cache_.size() > 100000) name_cache_.clear();
    return name_cache_[key] = s;
}

std::string Engine::Name(uint64_t at) {
    uint32_t v[2];
    return g.Read(at, v, sizeof v) ? NameOf(v[0], v[1]) : std::string();
}

const std::string& Engine::ClassName(uint64_t cls) {
    auto it = class_names_.find(cls);
    if (it != class_names_.end()) return it->second;
    if (class_names_.size() > 20000) class_names_.clear();
    return class_names_[cls] = Name(cls + kName);
}

const Layout& Engine::Of(uint64_t strct) {
    auto it = layouts_.find(strct);
    if (it != layouts_.end()) return it->second;
    Layout l;
    uint64_t s = strct;
    for (int depth = 0; s && depth < 32; ++depth, s = g.Get<uint64_t>(s + kSuper)) {
        uint64_t f = g.Get<uint64_t>(s + kChildren);
        for (int n = 0; f && n < 4096; ++n, f = g.Get<uint64_t>(f + kNext)) {
            const std::string type = ClassName(g.Get<uint64_t>(f + kClass));
            if (type.size() < 8 || type.compare(type.size() - 8, 8, "Property") != 0) continue;  // a function
            Field d;
            d.type = type;
            d.size = g.Get<uint32_t>(f + kElementSize);
            d.offset = g.Get<uint32_t>(f + kOffset);
            if (d.offset > 0x100000 || d.size > 0x100000) continue;
            const uint64_t tail = g.Get<uint64_t>(f + kTail);
            if (type == "StructProperty") {
                d.inner = tail;
            } else if (type == "ArrayProperty" && tail) {
                d.item = g.Get<uint32_t>(tail + kElementSize);
                if (ClassName(g.Get<uint64_t>(tail + kClass)) == "StructProperty") d.inner = g.Get<uint64_t>(tail + kTail);
            } else if (type == "MapProperty" && tail) {
                const uint64_t value = g.Get<uint64_t>(f + kTail + 8);
                if (value && g.Get<uint32_t>(tail + kElementSize) == 4 && g.Get<uint32_t>(value + kElementSize) == 4) d.item = 4;
                if (value && g.Get<uint32_t>(tail + kElementSize) == 1 &&
                    ClassName(g.Get<uint64_t>(value + kClass)) == "StructProperty") {
                    d.item = g.Get<uint32_t>(value + kElementSize);
                    d.inner = g.Get<uint64_t>(value + kTail);
                }
            } else if (type == "BoolProperty") {  // size, byte offset, byte mask, field mask
                d.offset += uint32_t(tail >> 8 & 0xff);
                d.mask = uint8_t(tail >> 16);
            }
            l.emplace(PlainName(Name(f + kName)), std::move(d));  // (a child's member before its parent's)
        }
    }
    static const Layout none;
    if (l.empty()) return none;  // (not loaded yet: not cached)
    // Views borrow these layouts throughout a sample, including while other classes are being resolved.
    if (layouts_.size() >= 2000) return none;
    return layouts_[strct] = std::move(l);
}

bool Engine::Alive(const Object& o) const {
    ObjectHeader h{};
    return o.addr && g.Read(o.addr, &h, sizeof h) && h.cls == o.cls && h.index == o.index &&
           g.Get<uint64_t>(g.Get<uint64_t>(objects_ + kArrayItems) + kItemSize * o.index) == o.addr;
}

Object Engine::At(uint64_t addr) const {
    ObjectHeader h{};
    if (!addr || !g.Read(addr, &h, sizeof h)) return {};
    const Object o{addr, h.cls, uint32_t(h.index)};
    return Alive(o) ? o : Object{};
}

Object Engine::Function(uint64_t cls, const std::string& name) {
    for (int depth = 0; cls && depth < 32; ++depth, cls = g.Get<uint64_t>(cls + kSuper)) {
        uint64_t f = g.Get<uint64_t>(cls + kChildren);
        for (int n = 0; f && n < 4096; ++n, f = g.Get<uint64_t>(f + kNext)) {
            ObjectHeader h{};
            if (!g.Read(f, &h, sizeof h)) break;
            if (ClassName(h.cls) == "Function" && !NoCase()(NameOf(h.name, h.number), name) && !NoCase()(name, NameOf(h.name, h.number))) return {f, h.cls, h.index};
        }
    }
    return {};
}
uint32_t Engine::ParamsSize(const Object& function) const { return function ? g.Get<uint16_t>(function.addr + kParamsSize) : 0; }
uint32_t Engine::StructSize(uint64_t strct) const { return strct ? g.Get<uint32_t>(strct + kStructSize) : 0; }

int32_t Engine::Count() const {
    const int32_t num = g.Get<int32_t>(objects_ + kArrayNum), max = g.Get<int32_t>(objects_ + kArrayMax);
    return num > 0 && num <= max && max <= (8 << 20) ? num : 0;
}

bool Engine::Scan(const std::vector<std::string>& classes, std::vector<Object>& found, int budget) {
    found.resize(classes.size());
    const uint64_t items = g.Get<uint64_t>(objects_ + kArrayItems);
    const int32_t count = Count();
    if (!items || !count) return false;
    if (next_ >= count) next_ = 0;
    const int32_t end = std::min(count, next_ + budget);
    std::vector<uint8_t> slots(size_t(end - next_) * kItemSize);
    if (!g.Read(items + kItemSize * uint32_t(next_), slots.data(), slots.size())) { next_ = 0; return false; }
    for (int32_t i = next_; i < end; ++i) {
        uint64_t a;
        std::memcpy(&a, &slots[size_t(i - next_) * kItemSize], sizeof a);
        ObjectHeader h{};
        if (!a || !g.Read(a, &h, sizeof h) || !h.cls || h.index != uint32_t(i)) continue;
        const std::string& cls = ClassName(h.cls);
        const auto it = std::find_if(classes.begin(), classes.end(), [&](const std::string& wanted) {
            if (wanted.size() == cls.size()) return wanted == cls;
            if (wanted.size() < cls.size() || wanted[cls.size()] != ':' || wanted.compare(0, cls.size(), cls) != 0) return false;
            return wanted.compare(cls.size() + 1, std::string::npos, NameOf(h.name, h.number)) == 0;
        });
        if (it == classes.end() || (it->size() == cls.size() && NameOf(h.name, h.number).rfind("Default__", 0) == 0)) continue;
        Object& slot = found[size_t(it - classes.begin())];
        // A previous encounter's manager may still be waiting for garbage collection.
        if (slot && cls == kWanted[kBattleManager] && InBattle(View(*this, slot.addr, slot.cls))) continue;
        slot = {a, h.cls, h.index};
    }
    next_ = end;
    if (next_ < count) return false;
    next_ = 0;
    return true;
}

// ---- View -----------------------------------------------------------------------------------

const Field* View::Find(const char* name) const {
    if (!addr_ || !l_) return nullptr;
    auto it = l_->find(name);
    return it == l_->end() ? nullptr : &it->second;
}
uint64_t View::At(const char* name) const {
    const Field* f = Find(name);
    return f ? addr_ + f->offset : 0;
}
int View::Int(const char* name, int def) const {
    const Field* f = Find(name);
    if (!f) return def;
    if (f->size == 1) return e_->g.Get<uint8_t>(addr_ + f->offset, uint8_t(def));
    return f->size == 4 ? e_->g.Get<int32_t>(addr_ + f->offset, def) : def;
}
bool View::Bool(const char* name) const {
    const Field* f = Find(name);
    return f && f->mask && (e_->g.Get<uint8_t>(addr_ + f->offset) & f->mask) != 0;
}
std::string View::Name(const char* name) const {
    const Field* f = Find(name);
    return f && f->type == "NameProperty" ? e_->Name(addr_ + f->offset) : std::string();
}
uint64_t View::Pointer(const char* name) const {
    const Field* f = Find(name);
    return f && f->type == "ObjectProperty" ? e_->g.Get<uint64_t>(addr_ + f->offset) : 0;
}
View View::Struct(const char* name) const {
    const Field* f = Find(name);
    return f && f->type == "StructProperty" ? View(*e_, addr_ + f->offset, f->inner) : View();
}
View View::Object(const char* name) const {
    const uint64_t p = Pointer(name);
    const uint64_t cls = p ? e_->g.Get<uint64_t>(p + kClass) : 0;
    return cls ? View(*e_, p, cls) : View();
}
int View::Count(const char* name) const {
    const Field* f = Find(name);
    if (!f || f->type != "ArrayProperty") return 0;
    struct { uint64_t data; int32_t num, max; } a{};
    return e_->g.Read(addr_ + f->offset, &a, sizeof a) && a.data && a.num > 0 && a.num <= a.max && a.max <= (1 << 20) ? a.num : 0;
}
View View::Item(const char* name, int i) const {
    const Field* f = Find(name);
    if (!f || !f->inner || !f->item || i < 0 || i >= Count(name)) return {};
    return View(*e_, e_->g.Get<uint64_t>(addr_ + f->offset) + uint64_t(f->item) * uint32_t(i), f->inner);
}
uint64_t View::ObjectAt(const char* name, int i) const {
    const Field* f = Find(name);
    if (!f || f->inner || f->item != 8 || i < 0 || i >= Count(name)) return 0;
    const auto data = e_->g.Get<uint64_t>(addr_ + f->offset);
    return data ? e_->g.Get<uint64_t>(data + 8ull * i) : 0;
}
std::vector<int> View::Ints(const char* name, int max) const {
    const Field* f = Find(name);
    const int n = std::min(Count(name), max);
    std::vector<int> out;
    if (n <= 0 || f->item != 4) return out;
    out.resize(size_t(n));
    if (!e_->g.Read(e_->g.Get<uint64_t>(addr_ + f->offset), out.data(), out.size() * 4)) out.clear();
    return out;
}

std::vector<uint8_t> View::Bytes(const char* name, int max) const {
    const Field* f = Find(name);
    const int n = std::min(Count(name), max);
    if (n <= 0 || f->item != 1) return {};
    std::vector<uint8_t> bytes(size_t(n), 0);
    if (!e_->g.Read(e_->g.Get<uint64_t>(addr_ + f->offset), bytes.data(), bytes.size())) return {};
    return bytes;
}

std::vector<uint64_t> View::Pointers(const char* name, int max) const {
    const Field* f = Find(name);
    const int n = std::min(Count(name), max);
    if (n <= 0 || f->item != 8 || f->inner) return {};
    std::vector<uint64_t> pointers(size_t(n), 0);
    if (!e_->g.Read(e_->g.Get<uint64_t>(addr_ + f->offset), pointers.data(), pointers.size() * 8)) return {};
    return pointers;
}

std::vector<View> View::Objects(const char* name, int max) const {
    std::vector<View> views;
    for (uint64_t p : Pointers(name, max)) {
        ObjectHeader h{};
        if (p && e_->g.Read(p, &h, sizeof h) && h.cls && e_->Alive({p, h.cls, h.index}))
            views.emplace_back(*e_, p, h.cls);
    }
    return views;
}

std::vector<std::pair<int, int>> View::Pairs(const char* name, const char* first, const char* second, int max) const {
    const Field* f = Find(name);
    const int n = std::min(Count(name), max);
    if (n <= 0 || !f->inner || f->item < 8 || f->item > 4096) return {};
    const Layout& l = e_->Of(f->inner);
    const auto a = l.find(first), b = l.find(second);
    for (const auto& it : {a, b})
        if (it == l.end() || it->second.size != 4 || it->second.offset + 4 > f->item) return {};
    std::vector<uint8_t> raw(size_t(n) * f->item);
    if (!e_->g.Read(e_->g.Get<uint64_t>(addr_ + f->offset), raw.data(), raw.size())) return {};
    std::vector<std::pair<int, int>> out(size_t(n), {0, 0});
    for (size_t i = 0; i < out.size(); ++i) {
        std::memcpy(&out[i].first, &raw[i * f->item + a->second.offset], 4);
        std::memcpy(&out[i].second, &raw[i * f->item + b->second.offset], 4);
    }
    return out;
}

std::vector<int> View::Column(const char* name, const char* member, int max) const {
    const Field* f = Find(name);
    const int n = std::min(Count(name), max);
    if (n <= 0 || !f->inner || f->item < 4 || f->item > 4096) return {};
    const Layout& l = e_->Of(f->inner);
    const auto it = l.find(member);
    if (it == l.end() || it->second.size != 4 || it->second.offset + 4 > f->item) return {};
    std::vector<uint8_t> raw(size_t(n) * f->item);
    if (!e_->g.Read(e_->g.Get<uint64_t>(addr_ + f->offset), raw.data(), raw.size())) return {};
    std::vector<int> out(size_t(n), 0);
    for (size_t i = 0; i < out.size(); ++i) std::memcpy(&out[i], &raw[i * f->item + it->second.offset], 4);
    return out;
}

std::vector<View> View::MapValues(const char* name) const {
    const Field* f = Find(name);
    if (!f || f->type != "MapProperty" || !f->inner || !f->item || f->item > 4096) return {};
    // CharacterDisease is a sparse UE4 TMap<byte, ExecDiseaseHandler>. Its handler contains
    // object references, so the key is padded to eight bytes. Two hash links follow the pair.
    const uint64_t map = addr_ + f->offset;
    const uint64_t data = e_->g.Get<uint64_t>(map);
    const int count = e_->g.Get<int32_t>(map + 8);
    if (!data || count <= 0 || count > 128 || count > e_->g.Get<int32_t>(map + 12)) return {};
    const uint64_t words = e_->g.Get<int32_t>(map + 0x2c) > 128 ? e_->g.Get<uint64_t>(map + 0x20) : map + 0x10;
    uint32_t bits[4]{};
    if (!e_->g.Read(words, bits, (count + 31) / 32 * 4)) return {};
    const size_t stride = 16 + ((f->item + 7) & ~7u);
    std::vector<View> out;
    for (int i = 0; i < count; ++i)
        if (bits[i / 32] & (1u << (i % 32))) out.emplace_back(*e_, data + stride * i + 8, f->inner);
    return out;
}

std::vector<std::pair<int, int>> View::IntMap(const char* name, int max) const {
    const Field* f = Find(name);
    if (!f || f->type != "MapProperty" || f->inner || f->item != 4) return {};
    const uint64_t map = addr_ + f->offset, data = e_->g.Get<uint64_t>(map);
    const int count = e_->g.Get<int32_t>(map + 8), room = e_->g.Get<int32_t>(map + 0x2c);
    if (!data || count <= 0 || count > max || count > e_->g.Get<int32_t>(map + 12) || room < count) return {};
    std::vector<uint32_t> bits(size_t(count + 31) / 32);
    struct Pair { int32_t key, value; uint64_t links; };
    std::vector<Pair> raw{size_t(count)};
    if (!e_->g.Read(room > 128 ? e_->g.Get<uint64_t>(map + 0x20) : map + 0x10, bits.data(), bits.size() * 4) || !e_->g.Read(data, raw.data(), raw.size() * sizeof(Pair))) return {};
    std::vector<std::pair<int, int>> out;
    for (size_t i = 0; i < raw.size(); ++i)
        if (bits[i / 32] >> (i % 32) & 1) out.emplace_back(raw[i].key, raw[i].value);
    return out;
}

// ---- GameState ------------------------------------------------------------------------------

const Member* GameState::Find(int index) const {
    for (const Member& m : members)
        if (m.index == index) return &m;
    return nullptr;
}

std::vector<const Member*> GameState::Roster() const {
    std::vector<const Member*> all;
    auto add = [&](int index) {
        const Member* m = Find(index);
        if (m && std::find(all.begin(), all.end(), m) == all.end()) all.push_back(m);
    };
    for (int index : party) add(index);
    for (int index : reserve) add(index);
    return all;
}

uint64_t GameState::BagHash() const {
    uint64_t h = 1469598103934665603ull;
    for (const auto& [id, count] : bag) h = (h ^ (uint64_t(uint32_t(id)) << 32 | uint32_t(count))) * 1099511628211ull;
    return h;
}

const BattleUnit* BattleState::Find(uint64_t actor) const {
    if (!actor) return nullptr;
    for (const auto& unit : players) if (unit.actor == actor) return &unit;
    for (const auto& unit : enemies) if (unit.actor == actor) return &unit;
    return nullptr;
}

uint64_t GameState::Hash() const {
    uint64_t h = 1469598103934665603ull;
    auto mix = [&](int64_t v) {
        for (int i = 0; i < 8; ++i) h = (h ^ uint8_t(v >> (8 * i))) * 1099511628211ull;
    };
    mix(loaded), mix(money), mix(play_seconds / 60), mix(level);
    for (int p : party) mix(p);
    for (int r : reserve) mix(r);
    for (const Member& m : members) {
        for (int v : {m.index, m.character, m.level, m.exp, m.hp, m.sp, m.jp, m.first_job, m.second_job, int(m.learned), int(m.second_learned)}) mix(v);
        for (int v : m.gear) mix(v);
        for (int v : m.raised) mix(v);
        for (int v : m.supports) mix(v);
    }
    if (battle.Active()) {
        mix(battle.manager), mix(battle.flow), mix(battle.turn), mix(battle.active_actor);
        mix(battle.menu_step), mix(battle.boost), mix(battle.target);
        mix(battle.menu_list), mix(battle.menu_count), mix(battle.cursor), mix(battle.first), mix(battle.most_boost), mix(battle.weapon), mix(battle.single), mix(battle.aim), mix(battle.answer);
        const auto command = [&](const Command& entry) {
            mix(entry.enabled), mix(entry.type), mix(entry.label.size()), mix(entry.option.size());
            for (const auto* text : {&entry.label, &entry.ability, &entry.detail, &entry.option})
                for (char ch : *text) mix(ch);
        };
        for (const auto& entry : battle.choices) command(entry);
        command(battle.chosen);
        for (char ch : battle.menu_name) mix(ch);
        for (int weapon : battle.weapons) mix(weapon);
        for (uint64_t actor : battle.targets) mix(actor);
        for (const auto* group : {&battle.enemies, &battle.players}) {
            mix(group->size());
            for (const auto& u : *group) {
                mix(u.actor);
                for (int v : {u.id, u.hp, u.max_hp, u.sp, u.max_sp, u.bp, u.max_bp, u.shield, u.max_shield, u.level}) mix(v);
                mix(u.dead), mix(u.broken), mix(u.analysed), mix(u.weaknesses), mix(u.discovered), mix(u.locked);
                for (char ch : u.name_label) mix(ch);
                for (const auto& a : u.ailments) {
                    for (char ch : a.label) mix(ch);
                    mix(a.turns);
                }
            }
        }
        for (const auto* order : {&battle.order, &battle.next_order}) {
            mix(order->size());
            for (uint64_t actor : *order) mix(actor);
        }
    }
    return h;
}

// ---- Reader ---------------------------------------------------------------------------------

namespace {
uint16_t WeaknessBits(const std::vector<uint8_t>& weapons, const std::vector<uint8_t>& elements) {
    uint16_t mask = 0;
    for (size_t i = 0; i < weapons.size() && i < 6; ++i)
        if (weapons[i] == 1) mask |= 1u << i;
    for (size_t i = 1; i < elements.size() && i <= 6; ++i)
        if (elements[i] == 1) mask |= 1u << (7 + i);
    return mask;
}

BattleUnit ReadUnit(const View& actor, const View& save, bool enemy) {
    BattleUnit u;
    u.actor = actor.addr();
    u.enemy = enemy;
    u.id = actor.Int("CharaID");
    const View stats = actor.Struct("CurrentParameter");
    u.hp = actor.Int("CurrentHP", -1);
    u.max_hp = stats.Int("HP");
    u.dead = actor.Bool("Dead") || u.hp == 0;
    if (enemy) {
        const View data = actor.Struct("EnemyData");
        u.id = data.Int("EnemyID", u.id);
        u.name_label = data.Name("DisplayNameID");
        u.level = data.Int("EnemyLevel");
        u.shield = actor.Int("BreakPoint");
        u.max_shield = actor.Int("BreakMax");
        u.broken = actor.Bool("IsBreak");
        const View known = save.Item("EnemyInfoData", u.id);
        u.analysed = actor.Bool("IsAnalyse") || known.Bool("IsAnalyse");
        u.weaknesses = WeaknessBits(data.Bytes("WeaponResist", 7), data.Bytes("AttributeResist", 7));
        u.discovered = actor.Bool("IsWeakFullOpen") ? u.weaknesses :
                       u.weaknesses & (actor.Int("WeaknessOpen") | known.Int("WeaknessOpen"));
        if (actor.Bool("EnableWeakLock"))
            u.locked = WeaknessBits(actor.Bytes("WeakWeaponLockData", 7), actor.Bytes("WeakAttributeLockData", 7));
    } else {
        // BattlePlayerBP.GetHP and GetMP add the selected weapon separately from the other gear.
        const View gear = actor.Struct("EquipmentParameter");
        const View weapon = actor.Item("Equipment", actor.Int("MainWeapon", -1)).Struct("EquipmentRevision");
        const auto maximum = [&](const char* stat) {
            const int64_t total = int64_t(stats.Int(stat)) + gear.Int(stat) + weapon.Int(stat);
            return int(std::clamp<int64_t>(total, 0, 9999));
        };
        u.max_hp = maximum("HP");
        u.sp = actor.Int("CurrentMP", -1);
        u.max_sp = maximum("MP");
        u.bp = actor.Int("BoostPoint");
        u.max_bp = actor.Int("BoostMax", 5);
    }
    for (const View& effect : actor.MapValues("CharacterDisease")) {
        if (effect.Has("Enable") && !effect.Bool("Enable")) continue;
        auto label = effect.Name("DiseaseLabel");
        for (char& c : label) c = char(std::toupper(static_cast<unsigned char>(c)));  // (NoCase)
        if (label.empty() || label == "NONE" || label == "ANALYZE" || label == "BREAK_DOWN") continue;
        const int turns = effect.Struct("DiseaseData").Bool("EnableTurnCount") ? effect.Int("Counter") : 0;
        u.ailments.push_back({label, turns});
    }
    return u;
}

void ReadCommand(const View& manager, BattleState& battle, const MenuPage& turned) {
    // BattleManagerBP.PlayerTurn opens the command actor only while awaiting input; a tutorial takes the buttons from it.
    if (battle.flow != 5 || manager.Bool("IsTutorial")) return;
    const View menu = manager.Object("CommandMenuActor");
    if (!menu.Bool("OpenFlag")) return;
    const int step = menu.Int("Step", -1);
    if (step < 0 || step > 4) return;
    battle.menu_step = step;
    battle.boost = std::clamp(menu.Int("BoostLevel"), 0, 3);
    const View player = menu.Object("PlayerHandle");
    battle.most_boost = std::clamp(player.Int("BoostPoint"), 0, 3);
    if (step == 3) {
        const View target = menu.Object("TargetSelect"), ability = menu.Struct("SelectCommand");
        battle.single = target.Bool("TargetSingle");
        battle.targets = target.Pointers("TargetCharacter", 16);
        const int aim = target.Int("TargetIndex", -1);
        if (battle.single && aim >= 0 && aim < int(battle.targets.size())) battle.aim = aim, battle.target = battle.targets[size_t(aim)];
        battle.chosen.label = ability.Name("DisplayName"), battle.chosen.detail = ability.Name("Detail");
        battle.chosen.ability = battle.chosen.option = menu.Name("SelectActionLabel");
        battle.chosen.type = menu.Int("SelectCommandType");
        return;
    }
    if (step == 4) {
        battle.answer = menu.Object("CommonDialog").Int("FocusIndex", -1);
        return;
    }
    // GetSelectCommandMenuItem indexes through the visible list, skipping hidden rows.
    const View list = menu.Object(kBattleMenus[step]);
    const int index = list.Int("MenuIndex", -1);
    const int count = list.Count("ActiveIndexList");
    if (index < 0 || index >= count || count > 1024) return;
    int page = index / kCommandRows;
    if (turned.list == list.addr() && turned.cursor == index && turned.boost == battle.boost && turned.page * kCommandRows < count) page = std::max(0, turned.page);
    const int first = page * kCommandRows;
    const auto visible = list.Ints("ActiveIndexList", std::min(count, first + kCommandRows));
    if (first >= int(visible.size())) return;
    battle.menu_list = list.addr();
    battle.menu_name = step ? list.Name("SubMenuName") : "";
    battle.menu_count = count;
    battle.cursor = index;
    battle.first = first;
    static constexpr const char* levels[] = {"NoBoost", "BoostLv1", "BoostLv2", "BoostLv3"};
    for (int i = first; i < int(visible.size()); ++i) {
        const View entry = list.Item("CommandMenuItem", visible[i]);
        const View set = entry.Struct("CommandSet");
        auto ability = set.Name(levels[battle.boost]);
        if (ability.empty() || ability == "None") ability = set.Name("NoBoost");
        battle.choices.push_back({entry.Name("DisplayName"), std::move(ability), entry.Name("DetailText"), entry.Name("Option"), entry.Int("Type"), entry.Bool("NormalAttack"),
                                  entry.Bool("Enable") && !entry.Bool("CommandDisable")});
        if (step == 0 && battle.choices.back().attack && battle.choices.back().enabled) battle.attack = i;
    }
    if (step == 0) {
        for (uint8_t kind : player.Bytes("EquipmentWeapon", kWeapons)) battle.weapons.push_back(kind);
        battle.weapon = player.Int("MainWeaponIndex", -1);
        if (battle.weapon >= int(battle.weapons.size())) battle.weapon = -1;
    }
}

BattleState ReadBattle(const View& manager, const View& save, const MenuPage& turned) {
    BattleState battle;
    if (!InBattle(manager)) return {};
    for (const View& actor : manager.Objects("BattlePlayer", 4)) {
        if (actor.Has("CurrentHP") && actor.Int("CharaID") > 0)
            battle.players.push_back(ReadUnit(actor, save, false));
    }
    for (const View& actor : manager.Objects("BattleEnemy", 16)) {
        if (!actor.Has("CurrentHP") || actor.Bool("EnemyForReserve") || actor.Bool("IsExceptField")) continue;
        auto unit = ReadUnit(actor, save, true);
        if (unit.id > 0 && !unit.dead) battle.enemies.push_back(std::move(unit));
    }
    if (battle.players.empty() || battle.enemies.empty()) return {};
    battle.manager = manager.addr();
    battle.active_actor = manager.Pointer("ActiveCharacter");
    battle.flow = manager.Int("CurrentFlow");
    battle.turn = manager.Int("BattleTurnCounter");
    ReadCommand(manager, battle, turned);
    const View order = manager.Object("BattleActionOrder");
    for (const View& actor : order.Objects("ActionOrder", 32))
        if (battle.Find(actor.addr())) battle.order.push_back(actor.addr());
    // The last one of a turn is no longer in the list while acting.
    if (battle.order.empty() && battle.Find(battle.active_actor)) battle.order.push_back(battle.active_actor);
    for (const View& actor : order.Objects("NextOrder", 32))
        if (battle.Find(actor.addr())) battle.next_order.push_back(actor.addr());
    return battle;
}
} // namespace

void Reader::Update(const EdenDsmodHostApi* host, GameState& out) {
    e_.Set(host);
    found_.resize(kKnown);
    bool missing = false;
    for (Object& o : found_) {
        if (o && !e_.Alive(o)) o = {};
        missing |= !o;
    }
    // A finished manager may linger across encounters. Keep sampling it in case it is
    // reused, but also look for a replacement with a smaller budget after the first pass.
    const Object& battle = found_[kBattleManager];
    const bool finished = battle && View(e_, battle.addr, battle.cls).Int("CurrentFlow") == 18;
    if ((missing || finished) && idle_-- <= 0) {
        idle_ = 0;
        const bool field = passed_ && found_[kTimeManager] && found_[kLevelManager] && found_[kSaveManager];
        if (e_.Scan(kWanted, found_, field ? kScanBudget / 4 : kScanBudget)) passed_ = true, idle_ = 30;
    }

    GameState s;
    if (const Object& o = found_[kTimeManager]) s.play_seconds = std::clamp(View(e_, o.addr, o.cls).Int("GamePlayTime"), 0, 3599999);
    if (const Object& o = found_[kLevelManager]) {
        s.level = e_.g.Get<int32_t>(o.addr + kLevelId);
        s.level_name = e_.Name(o.addr + kLevelName);
        // The title screen has no map, or one called MainTitle. A game that is being played stays so while it changes maps.
        const auto same = [](const std::string& a, const char* b) { return !NoCase()(a, b) && !NoCase()(b, a); };
        const bool title = same(s.level_name, "MainTitle"), named = s.level > 0 && !s.level_name.empty() && !same(s.level_name, "None");
        if (title) playing_ = {};
        else if (named) playing_ = o;
        s.on_map = playing_ && playing_.addr == o.addr && playing_.index == o.index;
    }
    const Object& m = found_[kSaveManager];
    const View save = m ? View(e_, m.addr, m.cls).Object("SaveData") : View();
    if (save) {
        s.loaded = true;
        const View backpack = save.Struct("PlayerBackpack");
        s.money = backpack.Int("Money");
        // The bag is a map of the manager's; the save's own list is only brought up to date now and then.
        const View owner(e_, m.addr, m.cls);
        const char* const live = "AccessBackpackItem";
        for (const auto& [id, count] : owner.Has(live) ? owner.IntMap(live, 4096) : backpack.Pairs("ItemList", "ItemID", "Num", 4096))
            if (id > 0 && count > 0) s.bag.emplace_back(id, count);
        const View party = save.Struct("PlayerParty");
        const std::vector<int> main = party.Ints("MainMemberID", 4);
        for (size_t i = 0; i < main.size(); ++i) s.party[i] = main[i];
        for (int r : party.Ints("SubMemberID", 8))
            if (r >= 0) s.reserve.push_back(r);
        std::vector<int> want(s.party.begin(), s.party.end());
        want.insert(want.end(), s.reserve.begin(), s.reserve.end());
        for (int index : want) {
            const View c = index >= 0 ? save.Item("PlayerMember", index) : View();
            if (!c || s.Find(index)) continue;
            Member p;
            p.index = index;
            p.character = c.Int("CharacterID");
            p.level = c.Int("Level"), p.exp = c.Int("Exp"), p.hp = c.Int("RawHP"), p.sp = c.Int("RawMP"), p.jp = c.Int("JobPoint"), p.story = c.Int("MainMissionProgressCnt");
            p.first_job = c.Int("FirstJobID", -1), p.second_job = c.Int("SecondJobID", -1);
            const auto learned = [&](int job) {
                uint16_t bits = 0;
                const std::vector<uint8_t> flags = c.Item("AcquisitionAbilityList", job).Bytes("AcquisitionFlag", 16);
                for (size_t i = 0; i < flags.size(); ++i) bits |= uint16_t((flags[i] ? 1u : 0u) << i);
                return bits;
            };
            p.learned = learned(p.first_job), p.second_learned = learned(p.second_job);
            const View gear = c.Struct("Equipment"), raised = c.Struct("DopingParam");
            for (size_t i = 0; i < kSlots; ++i) p.gear[i] = gear.Int(kSlotNames[i], -1);
            for (size_t i = 0; i < kStats; ++i) p.raised[i] = raised.Int(kStatNames[i]);
            p.supports = c.Ints("EquipSupportSkill", 8);
            s.members.push_back(std::move(p));
        }
        if (battle && s.on_map)
            s.battle = ReadBattle(View(e_, battle.addr, battle.cls), save, menu_page);
    }
    out = std::move(s);
}

Standing Reader::Where() {
    Standing s;
    const Object& game = found_.empty() ? playing_ : found_[kGameInstance];
    if (!game || found_.empty()) return s;
    const auto players = View(e_, game.addr, game.cls).Objects("LocalPlayers", 1);
    if (players.empty()) return s;
    // Each of these comes and goes with the map.
    const auto next = [&](const View& v, const char* name) {
        const uint64_t p = v.Pointer(name);
        ObjectHeader h{};
        return p && e_.g.Read(p, &h, sizeof h) && h.cls && e_.Alive({p, h.cls, h.index}) ? View(e_, p, h.cls) : View();
    };
    const View body = next(next(players[0], "PlayerController"), "Pawn");
    if (!body.Has("refHouseEnterObject")) return s;  // not the character who walks around
    const View root = next(body, "RootComponent");
    const uint64_t at = root.At("RelativeLocation"), half = root.At("CapsuleHalfHeight");
    float v[3];
    if (!at || !e_.g.Read(at, v, sizeof v)) return s;
    for (float f : v) if (!std::isfinite(f) || std::fabs(f) > 1e6f) return s;
    const float middle = half ? e_.g.Get<float>(half) : 0;
    return {true, v[0], v[1], v[2] - (std::isfinite(middle) && middle > 0 && middle < 500 ? middle : 0)};
}
World Reader::ReadWorld(int level, const std::vector<int>& people) {
    World w;
    const Object m = found_.size() > kSaveManager ? found_[kSaveManager] : Object{};
    const View save = m ? View(e_, m.addr, m.cls).Object("SaveData") : View();
    if (!save) return w;
    w.level = level;
    w.flags = save.Ints("BitFlag", 4096);
    w.boxes = save.Item("MapData", level).Bytes("TreasureStateArray", 256);
    w.standing = save.Column("TownData", "ConnectionValue", 64);
    w.progress = save.Int("MainProgressPoint");
    w.following[0] = save.Int("LureFollowNPCUniqueID"), w.following[1] = save.Int("LeadFollowNPCUniqueID");
    for (int id : people) {
        const View v = save.Item("NPCEventList", id);
        if (!v) continue;
        PersonState& p = w.people[id];
        p.down = v.Bool("IsSwoon"), p.heard = v.Bool("HearFlag");
        p.taken = v.Bytes("IsPurchasedItem", 64);
    }
    return w;
}

Journal Reader::ReadJournal() {
    Journal j;
    const Object m = found_.size() > kSaveManager ? found_[kSaveManager] : Object{};
    const View save = m ? View(e_, m.addr, m.cls).Object("SaveData") : View();
    if (!save) return j;
    j.events = save.Ints("EventCheckFlag", 4096), j.flags = save.Ints("BitFlag", 4096);
    j.order = save.Ints("SubMissionOrder", 512), j.visited = save.Ints("VisitedMap", 64);
    j.progress = save.Int("MainProgressPoint");
    for (int r = 0, n = std::min(8, save.Count("SubMissionData")); r < n; ++r) {
        const View region = save.Item("SubMissionData", r);
        const std::vector<int> state = region.Ints("MissionState", 256), ending = region.Ints("ClearIndex", 256);
        auto& list = j.sides.emplace_back();
        for (size_t i = 0; i < state.size(); ++i) list.emplace_back(state[i], i < ending.size() ? ending[i] : 0);
    }
    return j;
}

Object Reader::Of(Known what) const {
    const Object o = size_t(what) < found_.size() ? found_[size_t(what)] : Object{};
    return e_.Alive(o) ? o : Object{};
}

Row Reader::RowOf(Known table, const std::string& name) {
    const Object t = Of(table);
    const uint64_t data = t ? e_.g.Get<uint64_t>(t.addr + kRowMap) : 0;
    const int32_t count = t ? e_.g.Get<int32_t>(t.addr + kRowMap + 8) : 0;
    if (!data || count <= 0 || count > 20000 || name.empty()) return {};
    std::vector<uint8_t> raw(size_t(count) * kRowSize);
    if (!e_.g.Read(data, raw.data(), raw.size())) return {};
    for (int32_t i = 0; i < count; ++i) {
        Row r;
        std::memcpy(r.name.data(), &raw[size_t(i) * kRowSize], 8), std::memcpy(&r.addr, &raw[size_t(i) * kRowSize + 8], 8);
        const std::string is = r.addr ? e_.NameOf(r.name[0], r.name[1]) : std::string();
        if (is.size() != name.size() || NoCase()(is, name) || NoCase()(name, is)) continue;
        r.type = e_.g.Get<uint64_t>(t.addr + kRowStruct);
        return r;
    }
    return {};
}

std::string Reader::Status() const {
    std::string s = "objects " + std::to_string(e_.Count()) + (passed_ ? "" : " (first pass)");
    for (size_t i = 0; i < found_.size(); ++i)
        if (!found_[i]) s += ", no " + kWanted[i].substr(0, kWanted[i].find(':'));
    return s;
}

} // namespace ot1
