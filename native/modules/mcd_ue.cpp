// UE 4.22 reflection reader for Minecraft Dungeons 1.17.0.0. See mcd_ue.h. Draft 0.0.3 (one device run so far, see followup/LIVE.md).
#include "mcd_ue.h"
#include <cstdio>
#include <cstdlib>

#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <cstdio>

namespace McdUe {
namespace {

constexpr bool EndsWith(std::string_view s, std::string_view suffix) {
    return s.size() >= suffix.size() && s.substr(s.size() - suffix.size()) == suffix;
}
// 0.0.13: UE FNames compare case-insensitively (the game's PanelWidget property is "slots", the tables say "Slots": run 9).
bool EqualsNoCase(std::string_view a, std::string_view b) {
    if (a.size() != b.size())
        return false;
    for (std::size_t i = 0; i < a.size(); ++i) {
        const char x = a[i] >= 'A' && a[i] <= 'Z' ? static_cast<char>(a[i] + 32) : a[i];
        const char y = b[i] >= 'A' && b[i] <= 'Z' ? static_cast<char>(b[i] + 32) : b[i];
        if (x != y)
            return false;
    }
    return true;
}
std::string LowerCase(std::string_view a) {
    std::string s(a);
    for (char& c : s)
        if (c >= 'A' && c <= 'Z')
            c = static_cast<char>(c + 32);
    return s;
}
bool IsPropertyType(std::string_view type) { return type.size() > 8 && EndsWith(type, "Property"); }
bool IsObjectBase(std::string_view type) {
    return type == "ObjectProperty" || type == "ClassProperty" || type == "WeakObjectProperty" || type == "LazyObjectProperty" ||
           type == "SoftObjectProperty" || type == "SoftClassProperty";
}
std::string Hex(u64 v) {
    char s[24];
    std::snprintf(s, sizeof s, "0x%llX", static_cast<unsigned long long>(v));
    return s;
}
int HexVal(char c) {
    if (c >= '0' && c <= '9')
        return c - '0';
    if (c >= 'a' && c <= 'f')
        return c - 'a' + 10;
    if (c >= 'A' && c <= 'F')
        return c - 'A' + 10;
    return -1;
}
u32 Le32(const u8* p) {
    u32 v;
    std::memcpy(&v, p, 4);
    return v;
}
u64 Le64(const u8* p) {
    u64 v;
    std::memcpy(&v, p, 8);
    return v;
}

} // namespace

const OffsetRow kOffsetRows[] = {
    {"Main.ObjectArray", Main::ObjectArray, 'V'},
    {"Main.NamesSlot", Main::NamesSlot, 'V'},
    {"Main.EngineSlot", Main::EngineSlot, 'V'},
    {"Names.Count", Off::NameCount, 'V'},
    {"NameEntry.Flags", Off::EntryFlags, 'V'},
    {"NameEntry.Chars", Off::EntryChars, 'V'},
    {"ObjArray.Table", Off::ObjTable, 'V'},
    {"ObjArray.Num", Off::ObjNum, 'V'},
    {"ObjArray.ItemSize", Off::ItemSize, 'V'},
    {"UObject.Index", Off::ObjIndex, 'V'},
    {"UObject.Class", Off::ObjClass, 'V'},
    {"UObject.Name", Off::ObjName, 'V'},
    {"UObject.Outer", Off::ObjOuter, 'V'},
    {"UField.Next", Off::FieldNext, 'V'},
    {"UStruct.Super", Off::StructSuper, 'V'},
    {"UStruct.Children", Off::StructChildren, 'V'},
    {"UStruct.Size", Off::StructSize, 'V'},
    {"UProperty.ArrayDim", Off::PropArrayDim, 'V'},
    {"UProperty.ElementSize", Off::PropElemSize, 'V'},
    {"UProperty.Offset", Off::PropOffset, 'V'},
    {"StructProperty.Struct", Off::StructPropStruct, 'R'},
    {"ArrayProperty.Inner", Off::ArrayPropInner, 'V'},
    {"BoolProperty.ByteOffset", Off::BoolByteOffset, 'V'},
    {"BoolProperty.FieldMask", Off::BoolFieldMask, 'V'},
    {"ObjectProperty.PropertyClass", Off::ObjectPropClass, 'I'},
    {"ClassProperty.MetaClass", Off::ClassPropMeta, 'I'},
    {"Engine.GameViewport", Off::EngineViewport, 'V'},
    {"Viewport.GameInstance", Off::ViewportInstance, 'V'},
    {"GameInstance.LocalPlayers", Off::InstanceLocalPlayers, 'V'},
    {"LocalPlayer.PlayerController", Off::LocalPlayerController, 'V'},
    {"Controller.Pawn", Off::ControllerPawn, 'V'},
    {"Actor.RootComponent", Off::ActorRoot, 'R'},
    {"Actor.Owner", Off::ActorOwner, 'R'},
    // FINDINGS (cooldown-xp), facts without a UProperty; D = verified statically, I = inferred
    {"Static.AscWorld", Static::AscWorld, 'D'},
    {"Static.WorldTimeSeconds", Static::WorldTimeSeconds, 'D'},
    {"Static.EffData", Static::EffData, 'D'},
    {"Static.EffNum", Static::EffNum, 'D'},
    {"Static.EffStride", Static::EffStride, 'D'},
    {"Static.EffSpec", Static::EffSpec, 'D'},
    {"Static.EffDuration", Static::EffDuration, 'D'},
    {"Static.EffStartTime", Static::EffStartTime, 'D'},
    {"Static.EffSkipFlag", Static::EffSkipFlag, 'D'},
    {"Static.DefTagsA", Static::DefTagsA, 'I'},
    {"Static.DefTagsB", Static::DefTagsB, 'I'},
    {"Static.SpecTags", Static::SpecTags, 'I'},
    {"Static.AscTagCounts", Static::AscTagCounts, 'D'},
    {"Static.TagCountStride", Static::TagCountStride, 'D'},
    {"Static.ActorOwnedComponents", Static::ActorOwnedComponents, 'D'},
    {"Static.SaveVecBegin", Static::SaveVecBegin, 'D'},
    {"Static.SaveVecEnd", Static::SaveVecEnd, 'D'},
    {"Static.SaveEntrySize", Static::SaveEntrySize, 'D'},
    {"Static.EmeraldKeyGlobal", Static::EmeraldKeyGlobal, 'I'},
    {"Static.ArrowWeakPtr", Static::ArrowWeakPtr, 'D'},
    {"Static.WidgetDisabled", Static::WidgetDisabled, 'D'}, // location and writer D; polarity (1 = greyed) I
};
const std::size_t kOffsetRowCount = sizeof(kOffsetRows) / sizeof(kOffsetRows[0]);

// ---- build gate -------------------------------------------------------------------------------------------------
bool BuildIdMatches(const u8* id, std::size_t n) {
    if (!id || n < 8)
        return false;
    u8 expect[kBuildIdBytes];
    for (std::size_t i = 0; i < kBuildIdBytes; ++i)
        expect[i] = static_cast<u8>(HexVal(kBuildIdHex[2 * i]) * 16 + HexVal(kBuildIdHex[2 * i + 1]));
    for (std::size_t i = 0; i < 8; ++i)
        if (id[i] != expect[i])
            return false;
    // bytes 8.. : the rest of the ID, or zeros when the host only knows the first 8 bytes
    bool rest_zero = true;
    for (std::size_t i = 8; i < n; ++i)
        rest_zero = rest_zero && id[i] == 0;
    if (rest_zero)
        return true;
    for (std::size_t i = 8; i < kBuildIdBytes; ++i)
        if (i >= n || id[i] != expect[i])
            return false;
    for (std::size_t i = kBuildIdBytes; i < n; ++i)
        if (id[i] != 0)
            return false;
    return true;
}

bool BuildHexMatches(const char* hex) {
    if (!hex)
        return false;
    const std::size_t len = std::strlen(hex);
    if (len < 16 || len > 64 || len % 2 != 0)
        return false;
    u8 bytes[32]{};
    std::size_t nbytes = 0;
    for (std::size_t i = 0; i < len; i += 2) {
        const int hi = HexVal(hex[i]), lo = HexVal(hex[i + 1]);
        if (hi < 0 || lo < 0)
            return false;
        const u8 v = static_cast<u8>(hi * 16 + lo);
        if (nbytes < sizeof bytes)
            bytes[nbytes++] = v;
        else if (v != 0)
            return false; // digits past 32 bytes must be zero
    }
    return BuildIdMatches(bytes, nbytes);
}

bool FixedRoots(const EdenDsmodHostApi& host, Roots& out) {
    out = {};
    if (!BuildIdMatches(host.build_id, sizeof host.build_id) || host.main_base == 0)
        return false;
    constexpr u64 kMaxOff = 0x10000000;
    if (host.main_base > UINT64_MAX - kMaxOff)
        return false;
    out.names_slot = host.main_base + Main::NamesSlot;
    out.object_array = host.main_base + Main::ObjectArray;
    out.engine_slot = host.main_base + Main::EngineSlot;
    out.main_base = host.main_base;
    return true;
}

// ---- raw reads --------------------------------------------------------------------------------------------------
bool Reflection::Attach(const EdenDsmodHostApi& host, const Roots& roots) {
    host_ = &host;
    roots_ = roots;
    names_root_ = 0;
    name_cache_.clear();
    class_cache_.clear();
    slot_cache_.clear();
    classes_.clear();
    classes_lc_.clear();
    structs_.clear();
    prop_cache_.clear();
    index_cursor_ = 0;
    index_done_ = false;
    index_primed_ = false;
    stats_ = {};
    if (!host.is_mapped || !host.read_memory || !roots.names_slot || !roots.object_array) {
        host_ = nullptr;
        return false;
    }
    return true;
}

namespace {
std::function<s64()>& TestClock() {
    static std::function<s64()> fn;
    return fn;
}
} // namespace

s64 NowUs() {
    const auto& t = TestClock();
    if (t)
        return t();
    return std::chrono::duration_cast<std::chrono::microseconds>(std::chrono::steady_clock::now().time_since_epoch()).count();
}
void SetTestClock(std::function<s64()> fn) { TestClock() = std::move(fn); }

// 0.0.8: one call, no is_mapped first. The host's read_memory checks the range itself and answers false for what it cannot read (the Peanuts host
// checks it with two reads of its own, so the module's own check made every read two reads dearer: five reads of memory per Read, now three).
// The call is timed: a read over kSlowReadUs is a stall of the host's side (see ReadStats).
bool Reflection::Read(u64 at, void* out, std::size_t size) {
    bool ok = false;
    if (host_ && at && size && size <= kMaxRead && at <= UINT64_MAX - size && host_->read_memory) {
        const s64 t0 = NowUs();
        ok = host_->read_memory(host_->userdata, at, out, size);
        const s64 dt = NowUs() - t0;
        if (dt >= kSlowReadUs) {
            ++stats_.slow_reads;
            stats_.slow_us += static_cast<u64>(dt);
        }
        if (dt > 0 && static_cast<u64>(dt) > stats_.max_read_us)
            stats_.max_read_us = static_cast<u64>(dt);
    }
    ++(ok ? stats_.ok : stats_.bad);
    return ok;
}

bool Reflection::ReadPtr(u64 at, u64& out) {
    out = 0;
    u64 v = 0;
    if (!Read(at, &v, 8))
        return false;
    if (v && !PlausiblePtr(v))
        return false;
    out = v;
    return true;
}

bool Reflection::StablePtr(u64 at, u64& out) {
    out = 0;
    u64 v = 0;
    if (!Stable(at, v))
        return false;
    if (v && !PlausiblePtr(v))
        return false;
    out = v;
    return true;
}

bool Reflection::ReadTArray(u64 at, TArrayHeader& out) {
    out = {};
    TArrayHeader h;
    if (!Get(at, h))
        return false;
    if (h.num < 0 || h.max < h.num || h.max > kMaxArray)
        return false;
    if (h.num > 0 && !PlausiblePtr(h.data))
        return false;
    out = h;
    return true;
}

bool Reflection::ReadFName(u64 at, std::string& out) {
    out.clear();
    u32 w[2];
    if (!Read(at, w, 8))
        return false;
    out = FName(w[0], w[1]);
    return !out.empty();
}

// Reads units until a NUL, in segments that end on 16-byte boundaries so that a read never crosses a page that the
// string does not reach (the entry is an exact-size heap allocation).
bool Reflection::ReadUnits(u64 at, bool wide, std::size_t max_units, std::string& out, std::size_t* units_out) {
    out.clear();
    if (units_out)
        *units_out = 0;
    if (wide && (at & 1))
        return false;
    u64 cur = at;
    std::size_t units = 0;
    for (;;) {
        const std::size_t seg = static_cast<std::size_t>(16 - (cur & 15));
        u8 buf[16];
        if (!Read(cur, buf, seg))
            return false;
        const std::size_t step = wide ? 2 : 1;
        for (std::size_t i = 0; i + step <= seg; i += step) {
            const u32 v = wide ? static_cast<u32>(buf[i] | buf[i + 1] << 8) : buf[i];
            if (v == 0) {
                if (units_out)
                    *units_out = units;
                return true;
            }
            if (units >= max_units)
                return false; // no terminator within the cap
            if (v < 0x20 || (!wide && v >= 0x7f))
                return false; // not a name
            out.push_back(v < 0x7f ? static_cast<char>(v) : '?');
            ++units;
        }
        cur += seg;
    }
}

bool Reflection::ReadFString(u64 at, std::string& out) {
    out.clear();
    TArrayHeader h;
    if (!ReadTArray(at, h))
        return false;
    if (h.num == 0)
        return true;
    if (static_cast<std::size_t>(h.num) > kMaxStringUnits + 1 || !h.data || (h.data & 1))
        return false;
    std::size_t units = 0;
    if (!ReadUnits(h.data, true, kMaxStringUnits, out, &units) || units + 1 != static_cast<std::size_t>(h.num)) {
        out.clear();
        return false;
    }
    return true;
}

std::optional<bool> Reflection::ReadBoolProp(u64 base, const PropInfo& p) {
    if (p.type != "BoolProperty")
        return std::nullopt;
    u8 byte = 0;
    if (!Get(base + p.offset + p.bool_byte_offset, byte))
        return std::nullopt;
    // FieldMask is the mask UE applies (255 for a native bool, the single bit for a bitfield)
    return (byte & p.bool_field_mask) != 0;
}

// ---- names ------------------------------------------------------------------------------------------------------
bool Reflection::NamesReady() {
    if (names_root_)
        return true;
    u64 p = 0;
    if (!Attached() || !ReadPtr(roots_.names_slot, p) || !p)
        return false;
    names_root_ = p;
    return true;
}

u32 Reflection::NameCount() {
    s32 n = 0;
    if (!NamesReady() || !Get(names_root_ + Off::NameCount, n) || n <= 0 || static_cast<u32>(n) > kMaxNames)
        return 0;
    return static_cast<u32>(n);
}

bool Reflection::NameEntry(u32 index, u64& entry) {
    entry = 0;
    const u32 count = NameCount();
    if (index >= count)
        return false;
    const u32 ci = index >> Off::NameChunkShift;
    u64 chunk = 0, e = 0;
    if (ci >= Off::NameChunkSlots || !ReadPtr(names_root_ + Off::NameChunkTable + 8ull * ci, chunk) || !chunk ||
        !ReadPtr(chunk + 8ull * (index & Off::NameChunkMask), e) || !e)
        return false;
    entry = e;
    return true;
}

bool Reflection::NameEntryFlags(u32 index, u32& stored_index, bool& wide) {
    u64 entry = 0;
    u32 flags = 0;
    if (!NameEntry(index, entry) || !Get(entry + Off::EntryFlags, flags))
        return false;
    stored_index = flags >> 1;
    wide = (flags & 1) != 0;
    return true;
}

std::string Reflection::Name(u32 index) {
    const auto hit = name_cache_.find(index);
    if (hit != name_cache_.end())
        return hit->second;
    u64 entry = 0;
    u32 flags = 0;
    if (!NameEntry(index, entry) || !Get(entry + Off::EntryFlags, flags))
        return {};
    if ((flags >> 1) != index) {
        ++stats_.name_index_mismatch;
        if (strict_name_index_)
            return {};
    }
    std::string out;
    if (!ReadUnits(entry + Off::EntryChars, (flags & 1) != 0, kMaxNameUnits, out) || out.empty())
        return {};
    if (name_cache_.size() >= kNameCacheMax)
        name_cache_.clear();
    name_cache_.emplace(index, out);
    return out;
}

std::string Reflection::FName(u32 index, u32 number) {
    std::string s = Name(index);
    if (s.empty())
        return s;
    if (number)
        s += "_" + std::to_string(static_cast<u64>(number) - 1);
    return s;
}

// ---- objects ----------------------------------------------------------------------------------------------------
s32 Reflection::ObjectCount() {
    s32 n = 0;
    if (!Attached() || !Get(roots_.object_array + Off::ObjNum, n) || n <= 0 || n > kMaxObjects)
        return 0;
    return n;
}

u64 Reflection::Object(s32 index) {
    const s32 n = ObjectCount();
    if (index < 0 || index >= n)
        return 0;
    u64 table = 0, chunk = 0, object = 0;
    if (!ReadPtr(roots_.object_array + Off::ObjTable, table) || !table ||
        !ReadPtr(table + 8ull * (static_cast<u32>(index) >> Off::ObjChunkShift), chunk) || !chunk ||
        !ReadPtr(chunk + Off::ItemSize * (static_cast<u32>(index) & Off::ObjChunkMask), object))
        return 0;
    return object;
}

bool Reflection::ReadHeader(u64 object, ObjectHeader& out) {
    out = {};
    if (!PlausiblePtr(object))
        return false;
    u8 b[Off::ObjSize];
    if (!Read(object, b, sizeof b))
        return false;
    out.flags = Le32(b + Off::ObjFlags);
    out.index = static_cast<s32>(Le32(b + Off::ObjIndex));
    out.cls = Le64(b + Off::ObjClass);
    out.name_index = Le32(b + Off::ObjName);
    out.name_number = Le32(b + Off::ObjName + 4);
    out.outer = Le64(b + Off::ObjOuter);
    return true;
}

std::string Reflection::ObjectName(u64 object) {
    ObjectHeader h;
    return ReadHeader(object, h) ? FName(h.name_index, h.name_number) : std::string{};
}

u64 Reflection::ClassOf(u64 object) {
    ObjectHeader h;
    return ReadHeader(object, h) && PlausiblePtr(h.cls) ? h.cls : 0;
}

Reflection::ClassCache* Reflection::ClassInfo(u64 cls) {
    const auto hit = class_cache_.find(cls);
    if (hit != class_cache_.end())
        return &hit->second;
    ObjectHeader h;
    if (!ReadHeader(cls, h))
        return nullptr;
    std::string name = FName(h.name_index, h.name_number);
    if (name.empty())
        return nullptr;
    if (class_cache_.size() >= 8192)
        class_cache_.clear();
    ClassCache c;
    // `name` is the name of the class object `cls`; the flags describe objects OF that class
    c.is_class = name == "Class" || EndsWith(name, "GeneratedClass");
    c.is_struct = name == "ScriptStruct" || name == "UserDefinedStruct";
    c.name = std::move(name);
    return &class_cache_.emplace(cls, std::move(c)).first->second;
}

std::string Reflection::ClassName(u64 object) {
    const u64 cls = ClassOf(object);
    if (!cls)
        return {};
    const ClassCache* c = ClassInfo(cls);
    return c ? c->name : std::string{};
}

u64 Reflection::Super(u64 strct) {
    u64 s = 0;
    return PlausiblePtr(strct) && ReadPtr(strct + Off::StructSuper, s) ? s : 0;
}

bool Reflection::ClassIsA(u64 cls, std::string_view class_name) {
    std::unordered_set<u64> seen;
    u64 cur = cls;
    for (int depth = 0; cur && depth < kMaxSuperDepth; ++depth) {
        if (!seen.insert(cur).second) {
            ++stats_.cycles;
            break;
        }
        const ClassCache* c = ClassInfo(cur);
        if (!c)
            break;
        if (c->name == class_name || EqualsNoCase(c->name, class_name))
            return true;
        cur = Super(cur);
    }
    return false;
}

bool Reflection::InstanceIsA(u64 object, std::string_view class_name) {
    const u64 cls = ClassOf(object);
    return cls && ClassIsA(cls, class_name);
}

std::string Reflection::OuterPath(u64 object) {
    std::vector<std::string> parts;
    std::unordered_set<u64> seen;
    u64 cur = object;
    for (int i = 0; cur && i < 16; ++i) {
        if (!seen.insert(cur).second)
            break;
        ObjectHeader h;
        if (!ReadHeader(cur, h))
            break;
        const std::string n = FName(h.name_index, h.name_number);
        if (n.empty())
            break;
        parts.push_back(n);
        cur = h.outer;
    }
    std::string out;
    for (std::size_t i = parts.size(); i-- > 0;) {
        if (!out.empty())
            out += (i + 2 == parts.size()) ? '.' : ':';
        out += parts[i];
    }
    return out;
}

bool Reflection::VerifyObject(u64 object) {
    ObjectHeader h;
    if (!ReadHeader(object, h) || !PlausiblePtr(h.cls) || h.index < 0)
        return false;
    if (FName(h.name_index, h.name_number).empty() || !ClassInfo(h.cls))
        return false;
    return Object(h.index) == object;
}

// ---- class index ------------------------------------------------------------------------------------------------
bool Reflection::IndexStep(int max_objects, int budget_us) {
    if (!Attached() || !NamesReady())
        return false;
    const s32 count = ObjectCount();
    if (count <= 0)
        return false;
    const s64 start = NowUs();
    int processed = 0;
    constexpr s32 kBatch = 64; // 0.0.8: was 256; an item read that is thrown away at the budget costs 1.5 KB, not 6
    while (index_cursor_ < count && processed < max_objects) {
        if (NowUs() - start > budget_us)
            return false;
        const u32 first = static_cast<u32>(index_cursor_);
        s32 batch = std::min<s32>({kBatch, count - index_cursor_, static_cast<s32>(Off::ObjChunkMask + 1 - (first & Off::ObjChunkMask)),
                                   max_objects - processed});
        u64 table = 0, chunk = 0;
        std::vector<u8> items(static_cast<std::size_t>(batch) * Off::ItemSize);
        const bool ok = ReadPtr(roots_.object_array + Off::ObjTable, table) && table &&
                        ReadPtr(table + 8ull * (first >> Off::ObjChunkShift), chunk) && chunk &&
                        Read(chunk + Off::ItemSize * (first & Off::ObjChunkMask), items.data(), items.size());
        if (!ok) {
            ++stats_.index_read_fail;
            index_cursor_ += batch;
            processed += batch;
            continue;
        }
        for (s32 i = 0; i < batch; ++i) {
            // 0.0.8: the clock is read before EVERY object (a header read is a system call or three; 16 of them between two checks was the 0.0.7 rule)
            if (NowUs() - start > budget_us) {
                index_cursor_ += i;
                return false;
            }
            const u64 object = Le64(&items[static_cast<std::size_t>(i) * Off::ItemSize]);
            if (!PlausiblePtr(object))
                continue;
            ObjectHeader h;
            if (!ReadHeader(object, h) || !PlausiblePtr(h.cls))
                continue;
            if (h.index != index_cursor_ + i) {
                ++stats_.index_mismatch;
                continue;
            }
            const ClassCache* c = ClassInfo(h.cls);
            if (!c || (!c->is_class && !c->is_struct))
                continue;
            const bool is_class = c->is_class;
            std::string name = FName(h.name_index, h.name_number);
            if (name.empty())
                continue;
            auto& map = is_class ? classes_ : structs_;
            const std::string key = name;
            if (is_class)
                classes_lc_.emplace(LowerCase(name), object);
            const auto ins = map.emplace(std::move(name), object);
            if (!ins.second && ins.first->second != object) {
                ++stats_.duplicate_classes;
                if (is_class)
                    AddClassAlt(key, object);
            }
        }
        index_cursor_ += batch;
        processed += batch;
    }
    index_done_ = index_cursor_ >= count;
    if (index_done_)
        index_primed_ = true;
    return index_done_;
}

s32 Reflection::SweepObjects(s32 cursor, int max_objects, int budget_us, const std::function<void(u64, const ObjectHeader&, u32)>& visit) {
    const s32 count = Attached() ? ObjectCount() : 0;
    if (count <= 0 || cursor < 0)
        return count > 0 ? count : 0;
    const s64 start = NowUs();
    int processed = 0;
    constexpr s32 kBatch = 64;
    while (cursor < count && processed < max_objects) {
        if (NowUs() - start > budget_us)
            return cursor;
        const u32 first = static_cast<u32>(cursor);
        const s32 batch = std::min<s32>({kBatch, count - cursor, static_cast<s32>(Off::ObjChunkMask + 1 - (first & Off::ObjChunkMask)), max_objects - processed});
        u64 table = 0, chunk = 0;
        std::vector<u8> items(static_cast<std::size_t>(batch) * Off::ItemSize);
        const bool ok = ReadPtr(roots_.object_array + Off::ObjTable, table) && table && ReadPtr(table + 8ull * (first >> Off::ObjChunkShift), chunk) &&
                        chunk && Read(chunk + Off::ItemSize * (first & Off::ObjChunkMask), items.data(), items.size());
        if (ok) {
            for (s32 i = 0; i < batch; ++i) {
                if (NowUs() - start > budget_us) // before every object (see IndexStep)
                    return cursor + i;
                const u8* item = &items[static_cast<std::size_t>(i) * Off::ItemSize];
                const u64 object = Le64(item);
                if (!PlausiblePtr(object))
                    continue;
                ObjectHeader h;
                if (!ReadHeader(object, h) || !PlausiblePtr(h.cls) || h.index != cursor + i)
                    continue;
                visit(object, h, Le32(item + 8));
            }
        } else {
            ++stats_.index_read_fail;
        }
        cursor += batch;
        processed += batch;
    }
    return cursor;
}

s32 Reflection::SweepObjectsDown(s32 cursor, int max_objects, int budget_us, const std::function<void(u64, const ObjectHeader&, u32)>& visit) {
    const s32 count = Attached() ? ObjectCount() : 0;
    if (count <= 0 || cursor < 0)
        return -1;
    if (cursor >= count)
        cursor = count - 1;
    const s64 start = NowUs();
    int processed = 0;
    constexpr s32 kBatch = 64;
    while (cursor >= 0 && processed < max_objects) {
        if (NowUs() - start > budget_us)
            return cursor;
        // the items [cursor - batch + 1, cursor], inside one chunk of the object array
        const u32 top = static_cast<u32>(cursor);
        const s32 in_chunk = static_cast<s32>(top & Off::ObjChunkMask) + 1;
        const s32 batch = std::min<s32>({kBatch, in_chunk, max_objects - processed});
        const u32 first = top - static_cast<u32>(batch) + 1;
        u64 table = 0, chunk = 0;
        std::vector<u8> items(static_cast<std::size_t>(batch) * Off::ItemSize);
        const bool ok = ReadPtr(roots_.object_array + Off::ObjTable, table) && table && ReadPtr(table + 8ull * (first >> Off::ObjChunkShift), chunk) &&
                        chunk && Read(chunk + Off::ItemSize * (first & Off::ObjChunkMask), items.data(), items.size());
        if (ok) {
            for (s32 i = batch - 1; i >= 0; --i) {
                if (NowUs() - start > budget_us)
                    return static_cast<s32>(first) + i;
                const u8* item = &items[static_cast<std::size_t>(i) * Off::ItemSize];
                const u64 object = Le64(item);
                if (!PlausiblePtr(object))
                    continue;
                ObjectHeader h;
                if (!ReadHeader(object, h) || !PlausiblePtr(h.cls) || h.index != static_cast<s32>(first) + i)
                    continue;
                visit(object, h, Le32(item + 8));
            }
        } else {
            ++stats_.index_read_fail;
        }
        cursor -= batch;
        processed += batch;
    }
    return cursor;
}

int Reflection::LearnClassChain(u64 cls) {
    int added = 0;
    std::unordered_set<u64> seen;
    for (int depth = 0; cls && PlausiblePtr(cls) && depth < kMaxSuperDepth && seen.insert(cls).second; ++depth) {
        const ClassCache* c = ClassInfo(cls);
        const std::string cname = c ? c->name : std::string{};
        ObjectHeader hd;
        const ClassCache* meta = ReadHeader(cls, hd) && PlausiblePtr(hd.cls) ? ClassInfo(hd.cls) : nullptr;
        if (cname.empty() || !meta || !meta->is_class) // the object must itself be a UClass (its class is "Class" or a generated class)
            break;
        classes_lc_.emplace(LowerCase(cname), cls);
        const auto ins = classes_.emplace(cname, cls);
        if (ins.second) {
            ++added;
            ++stats_.classes_learned;
        } else if (ins.first->second != cls) {
            AddClassAlt(cname, cls); // 0.0.11: the index holds another object under this name; this one is a candidate too
        }
        cls = Super(cls);
    }
    return added;
}

void Reflection::AddClassAlt(const std::string& name, u64 cls) {
    std::vector<u64>& v = class_alts_[name];
    if (v.size() < 4 && std::find(v.begin(), v.end(), cls) == v.end()) {
        v.push_back(cls);
        ++stats_.class_alts;
    }
}

std::vector<u64> Reflection::FindClasses(std::string_view name) const {
    std::vector<u64> out;
    const u64 first = FindClass(name);
    if (first)
        out.push_back(first);
    const auto it = class_alts_.find(std::string(name));
    if (it != class_alts_.end())
        for (const u64 c : it->second)
            if (std::find(out.begin(), out.end(), c) == out.end())
                out.push_back(c);
    return out;
}

std::string Reflection::DescribeWalk(std::string_view class_name, std::string_view prop_name) {
    const std::vector<u64> all = FindClasses(class_name);
    std::string out = std::string(class_name) + ": " + std::to_string(all.size()) + " class object(s)";
    for (std::size_t k = 0; k < all.size(); ++k) {
        const u64 cls = all[k];
        ObjectHeader h;
        u32 size = 0;
        Get(cls + Off::StructSize, size);
        char head[96];
        std::snprintf(head, sizeof head, " #%zu at 0x%llX size 0x%X", k, static_cast<unsigned long long>(cls), size);
        out += head;
        out += ReadHeader(cls, h) && h.outer ? " outer " + ObjectName(h.outer) : std::string(" outer none");
        u64 s = cls;
        std::unordered_set<u64> seen;
        for (int depth = 0; s && depth < 6 && seen.insert(s).second; ++depth) {
            int n = 0;
            std::string names;
            const bool complete = WalkProperties(s, false, [&](const PropInfo& p) {
                if (n++ < 12)
                    names += (names.empty() ? "" : ",") + p.name;
                return true;
            });
            out += " | " + ObjectName(s) + " " + std::to_string(n) + " props" + (complete ? "" : " INCOMPLETE") + " (" + names + (n > 12 ? ",..." : "") + ")";
            s = Super(s);
        }
        out += ";";
    }
    const std::string key = std::string(class_name) + '\x1f' + std::string(prop_name);
    const auto pos = prop_cache_.find(key);
    const auto neg = prop_neg_.find(key);
    out += pos != prop_cache_.end() ? " cache: found" : neg != prop_neg_.end() ? " cache: missing for " + std::to_string((NowUs() - neg->second) / 1000) + " ms" : " cache: none";
    return out;
}

std::string Reflection::DescribeChildren(u64 strct, int max) {
    u64 node = 0;
    if (!strct || !ReadPtr(strct + Off::StructChildren, node))
        return "Children unreadable";
    std::string out;
    int n = 0;
    std::unordered_set<u64> seen;
    for (; node && n < max && seen.insert(node).second; ++n) {
        char b[24];
        std::snprintf(b, sizeof b, "0x%llX", static_cast<unsigned long long>(node));
        out += std::string(out.empty() ? "" : ", ") + b + ":" + ClassName(node) + ":" + ObjectName(node);
        u64 next = 0;
        if (!ReadPtr(node + Off::FieldNext, next))
            break;
        node = next;
    }
    return out.empty() ? "no children" : out + (node && n >= max ? ", ..." : "");
}

std::string Reflection::WhyNoProperty(std::string_view class_name, std::string_view prop_name) {
    const std::vector<u64> all = FindClasses(class_name);
    if (all.empty())
        return "class " + std::string(class_name) + " is not indexed";
    if (FindPropertyInfo(class_name, prop_name))
        return {};
    // 0.0.11: a fresh walk of every class object of the name. 0.0.10 stopped the walk at the property and still called the walk "complete": a stale "missing"
    // answer in the cache then read as "not in the property list" although the walk had found it. A fresh find is cached and means: no problem.
    bool every_complete = true;
    for (const u64 cls : all) {
        bool found = false;
        PropInfo hit;
        bool ci_found = false;
        PropInfo ci_hit;
        const bool complete = WalkProperties(cls, true, [&](const PropInfo& p) {
            if (p.name == prop_name) {
                found = true;
                hit = p;
                return false;
            }
            if (!ci_found && EqualsNoCase(p.name, prop_name)) {
                ci_found = true;
                ci_hit = p;
            }
            return true;
        });
        if (!found && ci_found) {
            found = true;
            hit = ci_hit;
        }
        if (found) {
            prop_cache_[std::string(class_name) + '\x1f' + std::string(prop_name)] = hit;
            prop_neg_.erase(std::string(class_name) + '\x1f' + std::string(prop_name));
            ++stats_.neg_expired;
            return {};
        }
        every_complete = every_complete && complete;
    }
    return (every_complete ? std::string(class_name) + "." + std::string(prop_name) + " is not in the property list of " + std::string(class_name)
                           : "the property list of " + std::string(class_name) + " could not be read completely");
}

u64 Reflection::FindClass(std::string_view name) const {
    const auto it = classes_.find(std::string(name));
    if (it != classes_.end())
        return it->second;
    const auto lc = classes_lc_.find(LowerCase(name)); // 0.0.13: only when the exact name is not a class
    return lc == classes_lc_.end() ? 0 : lc->second;
}

u64 Reflection::FindStruct(std::string_view name) const {
    const auto it = structs_.find(std::string(name));
    return it == structs_.end() ? 0 : it->second;
}

// ---- properties -------------------------------------------------------------------------------------------------
bool Reflection::ReadFieldHead(u64 node, u8 (&head)[0x30]) { return PlausiblePtr(node) && Read(node, head, sizeof head); }

bool Reflection::DecodeProperty(u64 node, const u8 (&head)[0x30], const std::string& type, u64 owner, PropInfo& out) {
    u8 tail[Off::PropBase - 0x30];
    if (!Read(node + 0x30, tail, sizeof tail))
        return false;
    u8 b[Off::PropBase];
    std::memcpy(b, head, 0x30);
    std::memcpy(b + 0x30, tail, sizeof tail);
    PropInfo p;
    p.address = node;
    p.owner = owner;
    p.next = Le64(b + Off::FieldNext);
    p.type = type;
    p.array_dim = Le32(b + Off::PropArrayDim);
    p.element_size = Le32(b + Off::PropElemSize);
    p.flags = Le64(b + Off::PropFlags);
    p.offset = Le32(b + Off::PropOffset);
    // sanity: reject what no property can look like
    if (p.array_dim == 0 || p.array_dim > 0x10000 || p.element_size == 0 || p.element_size > 0x100000 || p.offset > 0x1000000)
        return false;
    p.name = FName(Le32(b + Off::ObjName), Le32(b + Off::ObjName + 4));
    if (p.name.empty())
        return false;
    if (type == "StructProperty") {
        p.has_extra = ReadPtr(node + Off::StructPropStruct, p.extra) && p.extra;
    } else if (type == "ArrayProperty") {
        p.has_extra = ReadPtr(node + Off::ArrayPropInner, p.extra) && p.extra;
    } else if (IsObjectBase(type)) {
        p.has_extra = ReadPtr(node + Off::ObjectPropClass, p.extra) && p.extra; // INFERRED offset
        if (type == "ClassProperty" || type == "SoftClassProperty")
            ReadPtr(node + Off::ClassPropMeta, p.meta); // inferred
    } else if (type == "BoolProperty") {
        u8 bb[4];
        if (Read(node + Off::BoolFieldSize, bb, 4)) {
            p.bool_byte_offset = bb[1];
            p.bool_byte_mask = bb[2];
            p.bool_field_mask = bb[3];
            p.has_extra = true;
        }
    }
    out = std::move(p);
    return true;
}

bool Reflection::ReadProperty(u64 property, PropInfo& out) {
    out = {};
    u8 head[0x30];
    if (!ReadFieldHead(property, head))
        return false;
    ObjectHeader h;
    if (!ReadHeader(property, h) || !PlausiblePtr(h.cls))
        return false;
    const ClassCache* c = ClassInfo(h.cls);
    if (!c || !IsPropertyType(c->name))
        return false;
    const std::string type = c->name;
    return DecodeProperty(property, head, type, 0, out);
}

bool Reflection::WalkProperties(u64 strct, bool include_supers, const std::function<bool(const PropInfo&)>& visit) {
    bool complete = true;
    std::unordered_set<u64> seen_structs;
    for (int depth = 0; strct && depth < kMaxSuperDepth; ++depth) {
        if (!seen_structs.insert(strct).second) {
            ++stats_.cycles;
            complete = false;
            break;
        }
        u64 node = 0;
        if (!ReadPtr(strct + Off::StructChildren, node)) {
            complete = false;
            break;
        }
        std::unordered_set<u64> seen;
        int n = 0;
        for (; node && n < kMaxChain; ++n) {
            if (!seen.insert(node).second) {
                ++stats_.cycles;
                complete = false;
                break;
            }
            u8 head[0x30];
            if (!ReadFieldHead(node, head)) {
                complete = false;
                break;
            }
            const u64 cls = Le64(head + Off::ObjClass);
            const u64 next = Le64(head + Off::FieldNext);
            const ClassCache* c = PlausiblePtr(cls) ? ClassInfo(cls) : nullptr;
            if (!c) {
                complete = false;
                break;
            }
            if (IsPropertyType(c->name)) {
                const std::string type = c->name;
                PropInfo p;
                if (DecodeProperty(node, head, type, strct, p)) {
                    if (!visit(p))
                        return complete;
                } else {
                    complete = false;
                }
            }
            if (next && !PlausiblePtr(next)) {
                complete = false;
                break;
            }
            node = next;
        }
        if (n >= kMaxChain && node)
            complete = false;
        if (!include_supers)
            break;
        strct = Super(strct);
    }
    if (strct && include_supers && seen_structs.size() >= static_cast<std::size_t>(kMaxSuperDepth))
        complete = false;
    return complete;
}

bool Reflection::FindProperty(u64 strct, std::string_view name, PropInfo& out) {
    bool found = false, ci_found = false;
    PropInfo ci;
    WalkProperties(strct, true, [&](const PropInfo& p) {
        if (p.name == name) {
            out = p;
            found = true;
            return false;
        }
        if (!ci_found && EqualsNoCase(p.name, name)) {
            ci_found = true;
            ci = p;
        }
        return true;
    });
    if (!found && ci_found) { // 0.0.13: a name that differs only by case (an exact match, where there is one, wins)
        out = ci;
        found = true;
    }
    return found;
}

std::optional<PropInfo> Reflection::FindPropertyInfo(std::string_view class_name, std::string_view prop_name) {
    std::string key(class_name);
    key += '\x1f';
    key += prop_name;
    const auto hit = prop_cache_.find(key);
    if (hit != prop_cache_.end())
        return hit->second;
    // 0.0.11: "missing" is believed for 2 s, not for good. 0.0.10 cached it for the whole run: a class met while it was still being built has a short property
    // list, and the answer given then stood after the class was complete (run 6: PanelWidget.Slots "not in the property list" for 14 minutes).
    const auto neg = prop_neg_.find(key);
    if (neg != prop_neg_.end()) {
        if (NowUs() - neg->second < kNegativeTtlUs)
            return std::nullopt;
        prop_neg_.erase(neg);
        ++stats_.neg_expired;
    }
    const std::vector<u64> all = FindClasses(class_name);
    if (all.empty())
        return std::nullopt; // not indexed (yet): do not cache
    bool every_complete = true;
    for (const u64 cls : all) {
        std::optional<PropInfo> result, ci;
        const bool complete = WalkProperties(cls, true, [&](const PropInfo& p) {
            if (p.name == prop_name) {
                result = p;
                return false;
            }
            if (!ci && EqualsNoCase(p.name, prop_name))
                ci = p;
            return true;
        });
        if (!result && ci)
            result = ci; // 0.0.13: case-insensitive; exact preferred
        if (result) {
            prop_cache_.emplace(std::move(key), result);
            return result;
        }
        every_complete = every_complete && complete;
    }
    if (every_complete)
        prop_neg_[key] = NowUs(); // a negative result is kept (for a while) only when every chain was read
    return std::nullopt;
}

std::optional<u32> Reflection::FindPropertyOffset(std::string_view class_name, std::string_view prop_name) {
    const auto info = FindPropertyInfo(class_name, prop_name);
    if (!info)
        return std::nullopt;
    return info->offset;
}

std::string Reflection::DescribeExtra(const PropInfo& p) {
    if (!p.has_extra)
        return {};
    if (p.type == "StructProperty" || IsObjectBase(p.type))
        return ObjectName(p.extra);
    if (p.type == "ArrayProperty") {
        PropInfo inner;
        if (!ReadProperty(p.extra, inner))
            return "?";
        std::string s = inner.type;
        if (inner.has_extra && (inner.type == "StructProperty" || IsObjectBase(inner.type)))
            s += ":" + ObjectName(inner.extra);
        return s;
    }
    return {};
}

// ---- object graph -----------------------------------------------------------------------------------------------
const std::vector<Reflection::ObjSlot>* Reflection::ObjectSlots(u64 cls) {
    const auto hit = slot_cache_.find(cls);
    if (hit != slot_cache_.end())
        return &hit->second;
    std::vector<ObjSlot> slots;
    const bool complete = WalkProperties(cls, true, [&](const PropInfo& p) {
        if (slots.size() >= 128)
            return false;
        if (p.type == "ObjectProperty") {
            slots.push_back({p.offset, std::min<u32>(p.array_dim, 16), false});
        } else if (p.type == "ArrayProperty" && p.has_extra) {
            PropInfo inner;
            if (ReadProperty(p.extra, inner) && inner.type == "ObjectProperty")
                slots.push_back({p.offset, 1, true});
        }
        return true;
    });
    if (!complete)
        return nullptr; // do not cache a partial list
    if (slot_cache_.size() >= 4096)
        slot_cache_.clear();
    return &slot_cache_.emplace(cls, std::move(slots)).first->second;
}

u64 Reflection::FindInstanceOf(u64 root, std::string_view class_name, int max_depth, int max_nodes) {
    struct Node {
        u64 object;
        int depth;
    };
    std::vector<Node> queue;
    std::unordered_set<u64> seen;
    if (!PlausiblePtr(root))
        return 0;
    queue.push_back({root, 0});
    seen.insert(root);
    int visited = 0;
    const std::size_t queue_cap = static_cast<std::size_t>(std::max(max_nodes, 1)) * 4;
    for (std::size_t head = 0; head < queue.size() && visited < max_nodes; ++head) {
        const Node n = queue[head];
        ObjectHeader h;
        if (!ReadHeader(n.object, h) || !PlausiblePtr(h.cls))
            continue;
        ++visited;
        if (ClassIsA(h.cls, class_name) && VerifyObject(n.object))
            return n.object;
        if (n.depth >= max_depth)
            continue;
        const std::vector<ObjSlot>* slots = ObjectSlots(h.cls);
        if (!slots)
            continue;
        const std::vector<ObjSlot> list = *slots; // the cache may be cleared by nested calls
        for (const ObjSlot& s : list) {
            if (!s.array) {
                for (u32 d = 0; d < s.dim && queue.size() < queue_cap; ++d) {
                    u64 p = 0;
                    if (ReadPtr(n.object + s.offset + 8ull * d, p) && p && seen.insert(p).second)
                        queue.push_back({p, n.depth + 1});
                }
            } else {
                TArrayHeader a;
                if (!ReadTArray(n.object + s.offset, a) || a.num <= 0)
                    continue;
                const s32 num = std::min<s32>(a.num, 64);
                for (s32 i = 0; i < num && queue.size() < queue_cap; ++i) {
                    u64 p = 0;
                    if (ReadPtr(a.data + 8ull * static_cast<u64>(i), p) && p && seen.insert(p).second)
                        queue.push_back({p, n.depth + 1});
                }
            }
        }
    }
    return 0;
}

// ---- engine chain -----------------------------------------------------------------------------------------------
std::string ChainOffsets::Describe() const {
    static const char* const kNames[kN] = {"GameViewport", "GameInstance", "LocalPlayers", "PlayerController", "Pawn"};
    std::string s;
    for (int i = 0; i < kN; ++i) {
        if (i)
            s += ' ';
        s += kNames[i];
        s += '=' + Hex(value[i]);
        s += by_name[i] ? (mismatch[i] ? "(name,MISMATCH)" : "(name)") : "(fixed)";
    }
    return s;
}

ChainOffsets Reflection::ResolveChainOffsets() {
    struct Row {
        const char *cls, *prop;
        u32 fixed;
    };
    const Row rows[ChainOffsets::kN] = {
        {"Engine", "GameViewport", static_cast<u32>(Off::EngineViewport)},
        {"GameViewportClient", "GameInstance", static_cast<u32>(Off::ViewportInstance)},
        {"GameInstance", "LocalPlayers", static_cast<u32>(Off::InstanceLocalPlayers)},
        {"LocalPlayer", "PlayerController", static_cast<u32>(Off::LocalPlayerController)},
        {"Controller", "Pawn", static_cast<u32>(Off::ControllerPawn)},
    };
    ChainOffsets o;
    for (int i = 0; i < ChainOffsets::kN; ++i) {
        const auto v = FindPropertyOffset(rows[i].cls, rows[i].prop);
        if (v) {
            o.value[i] = *v;
            o.by_name[i] = true;
            o.mismatch[i] = *v != rows[i].fixed;
        } else {
            o.value[i] = rows[i].fixed;
        }
    }
    return o;
}

PlayerChain Reflection::WalkPlayerChain(const ChainOffsets& o) {
    PlayerChain c;
    ++chain_walks_;
    // 0.0.18: while the module walks the chain at the sample rate, an object that sits where it sat at the last check (same pointer, read again on every walk) is checked for its class again every
    // chain_recheck_ walks, not on every one (each check was about 3 of the 24 reads of a walk)
    const auto is_a = [&](int slot, u64 p, const char* cls) {
        if (chain_recheck_ > 1 && isa_ptr_[slot] == p && chain_walks_ - isa_walk_[slot] < chain_recheck_)
            return true;
        const bool ok = InstanceIsA(p, cls);
        isa_ptr_[slot] = ok ? p : 0;
        isa_walk_[slot] = chain_walks_;
        return ok;
    };
    if (!Attached()) {
        c.failed_at = "not attached";
        return c;
    }
    if (!StablePtr(roots_.engine_slot, c.engine) || !c.engine) {
        c.failed_at = "engine";
        return c;
    }
    if (!StablePtr(c.engine + o.value[0], c.viewport) || !c.viewport || !is_a(0, c.viewport, "GameViewportClient")) {
        c.failed_at = "viewport";
        return c;
    }
    if (!StablePtr(c.viewport + o.value[1], c.game_instance) || !c.game_instance || !is_a(1, c.game_instance, "GameInstance")) {
        c.failed_at = "game_instance";
        return c;
    }
    TArrayHeader players;
    if (!Stable(c.game_instance + o.value[2], players) || players.num < 0 || players.max < players.num || players.max > 64 ||
        players.num < 1 || !PlausiblePtr(players.data)) {
        c.failed_at = "local_players";
        return c;
    }
    c.local_players = players.data;
    c.local_player_count = players.num;
    if (!StablePtr(players.data, c.local_player) || !c.local_player || !is_a(2, c.local_player, "LocalPlayer")) {
        c.failed_at = "local_player";
        return c;
    }
    if (!StablePtr(c.local_player + o.value[3], c.controller) || !c.controller || !is_a(3, c.controller, "PlayerController")) {
        c.failed_at = "controller";
        return c;
    }
    if (!StablePtr(c.controller + o.value[4], c.pawn) || !c.pawn || !is_a(4, c.pawn, "Pawn")) {
        c.pawn = 0;
        c.failed_at = "pawn";
        return c;
    }
    return c;
}

// ---- self-check -------------------------------------------------------------------------------------------------
bool SelfCheckResult::CoreOk() const {
    for (const CheckItem& i : items)
        if (i.core && !i.pass)
            return false;
    return Total(true) > 0;
}
int SelfCheckResult::Passed(bool core_only) const {
    int n = 0;
    for (const CheckItem& i : items)
        n += i.pass && (!core_only || i.core);
    return n;
}
int SelfCheckResult::Total(bool core_only) const {
    int n = 0;
    for (const CheckItem& i : items)
        n += !core_only || i.core;
    return n;
}
std::string SelfCheckResult::Summary() const {
    const int core_total = Total(true), all_total = Total(false) - core_total;
    const int core_pass = Passed(true), extra_pass = Passed(false) - core_pass;
    std::string s = CoreOk() ? "PASS " : "FAIL ";
    s += std::to_string(core_pass) + "/" + std::to_string(core_total) + " core, " + std::to_string(extra_pass) + "/" + std::to_string(all_total) +
         " extra |";
    for (const CheckItem& i : items) {
        s += ' ';
        s += i.id;
        s += i.pass ? "=ok" : "=FAIL";
    }
    return s;
}
std::string SelfCheckResult::Details() const {
    std::string s;
    for (const CheckItem& i : items) {
        s += i.pass ? "ok   " : "FAIL ";
        s += i.core ? "core  " : "extra ";
        s += i.id;
        if (!i.detail.empty())
            s += ": " + i.detail;
        s += '\n';
    }
    return s;
}

SelfCheckResult Reflection::SelfCheck() {
    SelfCheckResult r;
    auto add = [&](const char* id, bool core, bool pass, std::string detail) { r.items.push_back({id, pass, core, std::move(detail)}); };

    const bool names = NamesReady();
    add("names_root", true, names, names ? "root " + Hex(names_root_) : "slot is null or unreadable (names not created yet?)");
    const struct {
        const char* id;
        u32 index;
        const char* expect;
    } fixed_names[] = {{"name0_none", 0, "None"}, {"name1_byte", 1, "ByteProperty"}, {"name2_int", 2, "IntProperty"}, {"name3_bool", 3, "BoolProperty"}};
    for (const auto& n : fixed_names) {
        const std::string got = names ? Name(n.index) : std::string{};
        add(n.id, true, got == n.expect, "got '" + got + "'");
    }
    {
        int ok = 0;
        std::string d;
        for (u32 i = 0; i < 4 && names; ++i) {
            u32 stored = 0;
            bool wide = false;
            if (NameEntryFlags(i, stored, wide) && stored == i) {
                ++ok;
                if (wide)
                    d += " wide@" + std::to_string(i);
            }
        }
        add("name_entry_index", false, ok == 4, std::to_string(ok) + "/4 entries store their own index" + d);
    }
    {
        const u32 n = NameCount();
        add("name_count", false, n >= kMinNames && n <= kMaxNames, "count " + std::to_string(n));
    }
    const s32 count = ObjectCount();
    add("object_count", false, count > 0, "count " + std::to_string(count));
    {
        bool pass = false;
        std::string d = "object 0 unreadable";
        ObjectHeader h;
        const u64 o0 = Object(0);
        if (o0 && ReadHeader(o0, h)) {
            const std::string name = FName(h.name_index, h.name_number), cls = ClassName(o0);
            pass = name.rfind("/Script/", 0) == 0 && cls == "Package" && h.index == 0;
            d = "name '" + name + "' class '" + cls + "' InternalIndex " + std::to_string(h.index);
        }
        add("obj0_script_package", true, pass, d);
    }
    {
        int ok = 0, bad = 0;
        const s32 probes[] = {0, 1, 2, 3, 100, count / 2, count - 1};
        for (const s32 i : probes) {
            if (i < 0 || i >= count)
                continue;
            const u64 o = Object(i);
            ObjectHeader h;
            if (!o || !ReadHeader(o, h))
                continue;
            (h.index == i ? ok : bad)++;
        }
        add("internal_index", true, ok >= 3 && bad == 0, std::to_string(ok) + " match, " + std::to_string(bad) + " differ");
    }
    {
        const u64 a = FindClass("Object"), b = FindClass("Actor");
        std::string d = "Object " + Hex(a) + " Actor " + Hex(b) + " (" + std::to_string(IndexedClasses()) + " classes, cursor " +
                        std::to_string(index_cursor_) + "/" + std::to_string(count) + (index_done_ ? "" : ", index incomplete") + ")";
        add("class_found", true, a && b, d);
    }
    {
        const struct {
            const char *cls, *prop, *expect;
        } rows[] = {{"Actor", "RootComponent", "SceneComponent"}, {"Actor", "Owner", "Actor"}, {"Controller", "Pawn", "Pawn"}};
        bool pass = false;
        std::string d = "no ObjectProperty row found";
        for (const auto& row : rows) {
            const auto info = FindPropertyInfo(row.cls, row.prop);
            if (!info)
                continue;
            const std::string where = std::string(row.cls) + "." + row.prop;
            if (info->type != "ObjectProperty") {
                d = where + " type " + info->type;
                continue;
            }
            if (!info->has_extra) {
                d = where + ": +" + Hex(Off::ObjectPropClass) + " is null or implausible";
                continue;
            }
            const std::string cname = ClassName(info->extra), oname = ObjectName(info->extra);
            pass = cname == "Class" && oname == row.expect;
            d = where + ": +" + Hex(Off::ObjectPropClass) + " -> " + Hex(info->extra) + " class '" + cname + "' name '" + oname + "'";
            break;
        }
        add("objprop_class_0x70", true, pass, d);
    }
    // cross-checks (not part of the VERIFY.md list)
    {
        u64 e = 0;
        const bool ok = StablePtr(roots_.engine_slot, e) && e && VerifyObject(e);
        add("gengine", false, ok, "GEngine " + Hex(e) + (ok ? " class " + ClassName(e) : ""));
    }
    {
        const ChainOffsets co = ResolveChainOffsets();
        bool any_name = false, any_mismatch = false;
        for (int i = 0; i < ChainOffsets::kN; ++i) {
            any_name = any_name || co.by_name[i];
            any_mismatch = any_mismatch || co.mismatch[i];
        }
        add("chain_offsets", false, any_name && !any_mismatch, co.Describe());
    }
    {
        const auto root = FindPropertyOffset("Actor", "RootComponent"), owner = FindPropertyOffset("Actor", "Owner");
        const bool ok = root && owner && *root == Off::ActorRoot && *owner == Off::ActorOwner;
        add("actor_offsets", false, ok,
            "RootComponent " + (root ? Hex(*root) : std::string("?")) + " Owner " + (owner ? Hex(*owner) : std::string("?")));
    }
    return r;
}

// =====================================================================================================================
// HUD values: level curve, cooldown arithmetic, slots, effects, arrows, emeralds (see mcd_ue.h and FINDINGS.md)
// =====================================================================================================================
const SlotRow kSlotRows[kSlotCount] = {
    {"art1", "ArtifactItemSlot1", "Cooldown.Slot1", 12},
    {"art2", "ArtifactItemSlot2", "Cooldown.Slot2", 12},
    {"art3", "ArtifactItemSlot3", "Cooldown.Slot3", 12},
    {"potion", "HealthPotionSlot", "Cooldown.SlotHealthPotion", 0},
};

namespace {
const std::vector<s64>& XpTable() {
    static const std::vector<s64> table = [] {
        std::vector<s64> v;
        s64 cur = kXpFirst, inc = kXpFirst + kXpStep;
        for (;;) { // the game's constructor 0x578610: push, advance, stop once the increment passed the cap
            v.push_back(cur);
            cur += inc;
            if (inc > kXpCap)
                break;
            inc += kXpStep;
        }
        return v;
    }();
    return table;
}
} // namespace

std::size_t XpTableCount() { return XpTable().size(); }
s64 XpThreshold(std::size_t k) { return k < XpTable().size() ? XpTable()[k] : 0; }

XpLevel LevelFromXp(s64 xp) {
    XpLevel r;
    if (xp < 0 || xp > INT32_MAX)
        return r;
    const std::vector<s64>& t = XpTable();
    const s64 linear = t.back() + kXpCap;
    if (xp >= linear) {
        const s64 n = (xp - linear) / kXpCap + 1;
        r.level = static_cast<s32>(static_cast<s64>(t.size()) + 1 + n);
        r.start = t.back() + n * kXpCap;
        r.end = r.start + kXpCap;
    } else {
        const std::size_t k = static_cast<std::size_t>(std::upper_bound(t.begin(), t.end(), xp) - t.begin()); // thresholds <= xp
        r.level = static_cast<s32>(k + 1);
        r.start = k ? t[k - 1] : 0;
        r.end = k < t.size() ? t[k] : linear;
    }
    r.progress_pm = static_cast<s32>((xp - r.start) * 1000 / (r.end - r.start));
    r.valid = true;
    return r;
}

bool CooldownRemaining(float now, float start, float duration, float& remaining) {
    remaining = 0.0f;
    if (!std::isfinite(now) || !std::isfinite(start) || !std::isfinite(duration))
        return false;
    if (duration <= 0.0f || duration > 1e6f || now < 0.0f || now > 1e9f || start < 0.0f || start > now + 1.0f)
        return false;
    double rem = static_cast<double>(start) + static_cast<double>(duration) - static_cast<double>(now);
    rem = std::min(std::max(rem, 0.0), static_cast<double>(duration));
    remaining = static_cast<float>(rem);
    return true;
}

s32 PermilleRemaining(float remaining, float duration) {
    if (!std::isfinite(remaining) || !std::isfinite(duration) || duration <= 0.0f)
        return 0;
    const double r = std::min(std::max(static_cast<double>(remaining), 0.0), static_cast<double>(duration));
    const double pm = std::ceil(r * 1000.0 / static_cast<double>(duration));
    return static_cast<s32>(std::min(std::max(pm, 0.0), 1000.0));
}

std::string DiagSafe(std::string_view s, std::size_t max_len) {
    std::string out;
    bool space = true; // collapse runs and trim the front
    for (const char c : s) {
        const bool ok = (c >= '0' && c <= '9') || (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z');
        if (ok) {
            out.push_back(c);
            space = false;
        } else if (!space) {
            out.push_back(' ');
            space = true;
        }
        if (out.size() >= max_len)
            break;
    }
    while (!out.empty() && out.back() == ' ')
        out.pop_back();
    return out;
}

// ---- field table: every UProperty FINDINGS names, resolved by name; `fixed` is the FINDINGS offset (cross-check) -------------
namespace {
struct HudRow {
    HudField id;
    const char* cls;
    const char* prop;
    u32 fixed;
    const char* types; // accepted property classes, '|' separated
};
constexpr HudRow kHudRows[] = {
    {F_AckPawn, "PlayerController", "AcknowledgedPawn", 0x3b0, "ObjectProperty"},
    {F_PawnAsc, "PlayerCharacter", "AbilitySystem", 0x8b0, "ObjectProperty"},
    {F_PawnEquip, "PlayerCharacter", "EquipmentComponent", 0xe68, "ObjectProperty"},
    {F_PawnXp, "PlayerCharacter", "PlayerExperienceComponent", 0xe90, "ObjectProperty"},
    {F_PawnLazySave, "PlayerCharacter", "CharacterLazySaveComponent", 0xee0, "ObjectProperty"},
    {F_EquipSlots, "EquipmentComponent", "EquipmentSlots", 0x130, "ArrayProperty"},
    {F_AscSpawned, "AbilitySystemComponent", "SpawnedAttributes", 0x188, "ArrayProperty"},
    {F_AscEffects, "AbilitySystemComponent", "ActiveGameplayEffects", 0x838, "StructProperty"},
    {F_SlotCount, "ItemSlot", "Count", 0x1fc, "IntProperty"},
    {F_SlotProvider, "ItemSlot", "CooldownProvider", 0x230, "ObjectProperty"},
    {F_SlotType, "ItemSlot", "SlotTypeId", 0x1f8, "EnumProperty|ByteProperty"},
    {F_SlotInstance, "ItemSlot", "Instance", 0x208, "ObjectProperty"},
    {F_ProvTag, "EffectBasedCooldownProvider", "CooldownTag", 0x38, "StructProperty"},
    {F_BpComps, "PlayerCharacter", "BlueprintCreatedComponents", 0x310, "ArrayProperty"}, // declared on Actor; found through the supers
    {F_SaveData, "CharacterSerializeComponent", "mSaveData", 0x100, "ObjectProperty"},
    {F_WidgetSlot, "DungeonsHotbarSlotItemSlotLite", "ItemSlot", 0x230, "ObjectProperty"},
    {F_ItemIdName, "ItemInstance", "ItemIdName", 0x450, "NameProperty"},
};

bool TypeOk(const std::string& type, const char* accepted) {
    const std::string_view a(accepted);
    std::size_t p = 0;
    while (p <= a.size()) {
        std::size_t q = a.find('|', p);
        if (q == std::string_view::npos)
            q = a.size();
        if (a.substr(p, q - p) == type)
            return true;
        p = q + 1;
    }
    return false;
}

const HudRow& RowOf(HudField id) {
    for (const HudRow& r : kHudRows)
        if (r.id == id)
            return r;
    return kHudRows[0];
}
} // namespace

int HudOffsets::Mismatches() const {
    int n = 0;
    for (const FieldRef& r : f)
        n += r.mismatch;
    return n;
}
int HudOffsets::BadTypes() const {
    int n = 0;
    for (const FieldRef& r : f)
        n += r.bad_type;
    return n;
}
std::string HudOffsets::Describe() const {
    std::string s;
    for (int i = 0; i < F_N; ++i) {
        const FieldRef& r = f[i];
        const HudRow& row = RowOf(static_cast<HudField>(i));
        const char* what = !r.by_name ? "unresolved" : r.bad_type ? "badtype" : r.mismatch ? "mismatch" : nullptr;
        if (!what)
            continue;
        if (!s.empty())
            s += ' ';
        char b[160];
        std::snprintf(b, sizeof b, "%s %s %s fixed %x found %x", what, row.cls, row.prop, r.fixed, r.value);
        s += DiagSafe(b);
    }
    return s.empty() ? "all by name and equal to the static offsets" : s;
}

void Hud::ResolveOffsets() {
    bool all = true;
    for (const HudRow& row : kHudRows) {
        FieldRef f;
        f.fixed = row.fixed;
        f.value = row.fixed;
        const auto info = ue_.FindPropertyInfo(row.cls, row.prop);
        if (info) {
            f.by_name = true;
            f.value = info->offset;
            f.mismatch = f.value != row.fixed;
            f.bad_type = !TypeOk(info->type, row.types);
        } else {
            all = false;
        }
        off_.f[row.id] = f;
    }
    off_.resolved = all;
}

// ---- Hud: small helpers ------------------------------------------------------------------------------------------------
u64 Hud::Ptr(u64 base, HudField f) {
    u64 p = 0;
    if (!base || !Usable(f) || !ue_.StablePtr(base + off_.f[f].value, p))
        return 0;
    return p;
}

bool Hud::Good(u64 object, std::string_view class_name) {
    return object && ue_.VerifyObject(object) && ue_.InstanceIsA(object, class_name);
}

bool Hud::StableHeader(u64 at, TArrayHeader& h) {
    h = {};
    TArrayHeader t;
    if (!ue_.Stable(at, t))
        return false;
    if (t.num < 0 || t.max < t.num || t.max > kMaxArray || (t.num > 0 && !PlausiblePtr(t.data)))
        return false;
    h = t;
    return true;
}

void Hud::Reset() {
    st_ = {};
    resolving_ = false;
    res_comps_.clear();
    structure_valid_ = false;
    world_verified_ = 0;
    save_verified_ = 0;
    next_resolve_ = next_verify_ = next_walk_ = 0;
    resolve_attempts_ = 0;
    last_walk_now_ = -1.0f;
    clock_running_ = true;
    em_key_ = em_key_save_ = 0;
    tag_cache_.clear();
    tag_sig_ = 0;
    usable_pass_ = quick_n_ = 0;
    for (int i = 0; i < kSlotCount; ++i) {
        cd_pm_[i] = 0;
        cd_rem_[i] = cd_dur_[i] = 0.0f;
        cd_until_[i] = 0;
        cd_src_[i] = 0;
        arrays_[i] = 0;
        disagree_[i] = false;
        present_[i] = false;
        present_until_[i] = 0;
        cool_prev_[i] = false;
        cool_start_now_[i] = cool_start_rem_[i] = cool_dur_[i] = 0.0f;
        count_active_[i] = false;
        count_since_[i] = 0.0f;
        diff_class_[i] = 0;
        dis_streak_[i] = 0;
        id_instance_[i] = 0;
        id_ok_[i] = false;
        id_[i].clear();
        id_until_[i] = 0;
    }
    for (int i = 0; i < 3; ++i) {
        widget_[i] = 0;
        usable_[i] = false;
        usable_until_[i] = 0;
        usable_raw_[i] = 0;
    }
    sweeping_ = false;
    sweep_cursor_ = 0;
    sweep_lo_ = 0;
    next_sweep_ = 0;
    next_recheck_ = 0;
    cand_.clear();
    widget_class_cache_.clear();
    arrows_ = 0;
    arrows_until_ = 0;
    arrow_weak_ok_ = false;
    emeralds_ = 0;
    emeralds_until_ = 0;
    emerald_status_ = "none";
    stats_.ack = 0;
}

void Hud::SetPawn(u64 pawn, u64 controller) {
    controller_ = controller;
    if (pawn == pawn_)
        return;
    Reset();
    pawn_ = pawn;
}

// ---- Hud: structure (ASC, attribute sets, components, slots) -----------------------------------------------------------------
void Hud::CollectComponents(std::vector<u64>& out) {
    out.clear();
    std::unordered_set<u64> seen;
    auto add = [&](u64 p) {
        if (p && out.size() < static_cast<std::size_t>(kMaxComponents) && seen.insert(p).second)
            out.push_back(p);
    };
    auto from_array = [&](u64 at, int& count) {
        TArrayHeader h;
        if (!StableHeader(at, h) || h.num <= 0 || h.num > kMaxComponents)
            return;
        for (s32 i = 0; i < h.num; ++i) {
            u64 p = 0;
            if (ue_.ReadPtr(h.data + 8ull * static_cast<u64>(i), p) && p) {
                add(p);
                ++count;
            }
        }
    };
    st_.n_equip = st_.n_bp = st_.n_owned = 0;
    if (st_.equip && Usable(F_EquipSlots))
        from_array(st_.equip + off_.f[F_EquipSlots].value, st_.n_equip);
    if (Usable(F_BpComps))
        from_array(pawn_ + off_.f[F_BpComps].value, st_.n_bp);
    // OwnedComponents: a TSet; its sparse array of 16-byte elements is read as pointers and every one is verified as an
    // object later (a free slot holds two int32 links that never verify).
    TArrayHeader h;
    if (StableHeader(pawn_ + Static::ActorOwnedComponents, h) && h.num > 0 && h.num <= kMaxComponents) {
        std::vector<u8> buf(static_cast<std::size_t>(h.num) * Static::SetElementStride);
        if (ue_.Read(h.data, buf.data(), buf.size())) {
            for (s32 i = 0; i < h.num; ++i) {
                const u64 p = Le64(&buf[static_cast<std::size_t>(i) * Static::SetElementStride]);
                if (PlausiblePtr(p)) {
                    add(p);
                    ++st_.n_owned;
                }
            }
        }
    }
}

// 0.0.8: the structure is found in stages, each ending on a clock check, so the roughly 160 components of a real pawn (about 4000 reads, the 17 to 27 ms
// `hud` sections of the third device run after every pawn change) spread over several samples instead of one. The partly filled `st_` is safe to read
// meanwhile: every reader checks its own pointer, as it does before the first resolve.
void Hud::ResolveStep(s64 deadline) {
    if (!resolving_) {
        ++stats_.resolves;
        ++resolve_attempts_;
        st_ = {};
        res_comps_.clear();
        res_i_ = 0;
        res_spawned_i_ = 0;
        res_stage_ = 0;
        resolving_ = true;
    }
    if (res_stage_ == 0) {
        st_.asc = Ptr(pawn_, F_PawnAsc);
        if (!Good(st_.asc, "AbilitySystemComponent"))
            st_.asc = 0;
        st_.xp = Ptr(pawn_, F_PawnXp);
        if (!Good(st_.xp, "PlayerExperienceComponent"))
            st_.xp = 0;
        st_.lazy = Ptr(pawn_, F_PawnLazySave);
        if (!Good(st_.lazy, "CharacterSerializeComponent"))
            st_.lazy = 0;
        st_.equip = Ptr(pawn_, F_PawnEquip);
        if (!Good(st_.equip, "EquipmentComponent"))
            st_.equip = 0;
        res_stage_ = 1;
        res_spawned_h_ = {};
        if (st_.asc && Usable(F_AscSpawned)) {
            TArrayHeader h;
            if (StableHeader(st_.asc + off_.f[F_AscSpawned].value, h) && h.num > 0 && h.num <= kMaxSpawnedAttributes)
                res_spawned_h_ = h;
        }
    }
    if (res_stage_ == 1) {
        while (res_spawned_i_ < res_spawned_h_.num) {
            if (NowUs() >= deadline)
                return;
            u64 p = 0;
            if (ue_.ReadPtr(res_spawned_h_.data + 8ull * static_cast<u64>(res_spawned_i_), p) && p && Good(p, "AttributeSet"))
                st_.spawned.push_back(p);
            ++res_spawned_i_;
        }
        res_stage_ = 2;
    }
    if (res_stage_ == 2) {
        if (NowUs() >= deadline)
            return;
        CollectComponents(res_comps_);
        res_stage_ = 3;
    }
    while (res_i_ < res_comps_.size()) {
        if (NowUs() >= deadline)
            return;
        ResolveComponent(res_comps_[res_i_++]);
    }
    resolving_ = false;
    res_comps_.clear();
    structure_valid_ = true;
    if (StructureComplete()) {
        next_resolve_ = UINT64_MAX;
        next_verify_ = sample_ + (period_ > 1 ? 360 : 120); // 0.0.18: every 6 s at the sample rate (the module's chain walk sees a new pawn at once)
    } else {
        next_resolve_ = sample_ + (resolve_attempts_ < 10 ? 120 : 600);
    }
}

void Hud::ResolveComponent(u64 c) {
    if (!ue_.VerifyObject(c) || !ue_.InstanceIsA(c, "ItemSlot"))
        return;
    if (ue_.InstanceIsA(c, "ArrowItemSlot")) {
        if (!st_.arrow)
            st_.arrow = c;
        return;
    }
    const std::string name = ue_.ObjectName(c);
    TagKey tk;
    std::string tag_name;
    const u64 prov = Ptr(c, F_SlotProvider);
    u64 provider = 0;
    if (prov && Usable(F_ProvTag) && Good(prov, "EffectBasedCooldownProvider")) {
        std::array<u32, 2> w{};
        if (ue_.Stable(prov + off_.f[F_ProvTag].value, w)) {
            tag_name = ue_.FName(w[0], w[1]);
            if (!tag_name.empty()) {
                tk = {w[0], w[1], true};
                provider = prov;
            }
        }
    }
    int row = -1;
    bool by_tag = false;
    for (int r = 0; r < kSlotCount && row < 0; ++r)
        if (!tag_name.empty() && tag_name == kSlotRows[r].tag) {
            row = r;
            by_tag = true;
        }
    for (int r = 0; r < kSlotCount && row < 0; ++r)
        if (name == kSlotRows[r].object_name)
            row = r;
    if (row < 0 || st_.slot[row])
        return; // not one of the four, or a second object claiming the same slot (the first stays)
    if (by_tag && name != kSlotRows[row].object_name)
        ++stats_.slot_name_mismatch;
    u8 type = 0;
    if (Usable(F_SlotType) && ue_.Stable(c + off_.f[F_SlotType].value, type) && type != kSlotRows[row].slot_type)
        ++stats_.slot_type_mismatch;
    st_.slot[row] = c;
    st_.provider[row] = provider;
    st_.tag[row] = tk;
    st_.by_tag[row] = by_tag;
}

bool Hud::StructureComplete() const {
    if (!structure_valid_ || !st_.asc || !st_.xp || !st_.lazy || !st_.arrow)
        return false;
    for (int i = 0; i < kSlotCount; ++i)
        if (!st_.slot[i])
            return false;
    bool health = false, item = false;
    for (const u64 p : st_.spawned) {
        health = health || ue_.InstanceIsA(p, "HealthAttributeSet");
        item = item || ue_.InstanceIsA(p, "ItemAttributeSet");
    }
    return health && item;
}

void Hud::VerifyStructure() {
    bool ok = Ptr(pawn_, F_PawnAsc) == st_.asc && Ptr(pawn_, F_PawnXp) == st_.xp && ue_.VerifyObject(pawn_);
    for (const u64 o : {st_.asc, st_.xp, st_.lazy, st_.equip, st_.arrow})
        ok = ok && (o == 0 || ue_.VerifyObject(o));
    for (int i = 0; i < kSlotCount; ++i)
        ok = ok && (st_.slot[i] == 0 || ue_.VerifyObject(st_.slot[i]));
    for (const u64 p : st_.spawned)
        ok = ok && ue_.VerifyObject(p);
    if (ok) {
        next_verify_ = sample_ + (period_ > 1 ? 360 : 120); // 0.0.18: every 6 s at the sample rate (the module's chain walk sees a new pawn at once)
    } else {
        next_resolve_ = sample_; // something stopped being the object it was: find everything again now
        resolve_attempts_ = 0;
        structure_valid_ = false;
    }
}

u64 Hud::HolderAttrSet(std::string_view class_name) {
    for (const u64 p : st_.spawned)
        if (ue_.InstanceIsA(p, class_name))
            return p;
    return 0;
}

u64 Hud::HolderPawnMember(std::string_view property_name) {
    if (!pawn_)
        return 0;
    const auto info = ue_.FindPropertyInfo("PlayerCharacter", property_name);
    if (!info || info->type != "ObjectProperty")
        return 0;
    u64 p = 0;
    if (!ue_.StablePtr(pawn_ + info->offset, p) || !p)
        return 0;
    const std::string want = info->has_extra ? ue_.ObjectName(info->extra) : std::string{};
    if (!ue_.VerifyObject(p) || (!want.empty() && !ue_.InstanceIsA(p, want)))
        return 0;
    return p;
}

// ---- Hud: values ---------------------------------------------------------------------------------------------------------
void Hud::Tick(u64 sample, bool heavy_ok) {
    sample_ = sample;
    if (!pawn_)
        return;
    // The heavy part of one tick has a time budget: the structure step, the widget pass step and the effect walk share it, each checks the clock before it
    // starts, and what does not fit stays due for the next sample the module gives this section the heavy slot.
    const s64 t_end = NowUs() + kTickBudgetUs;
    HudHead(sample, heavy_ok, t_end);
    const bool light = sample >= next_light_;
    const bool heavy = heavy_ok && !resolving_ && sample >= next_walk_ && NowUs() + kWalkReserveUs < t_end;
    if (light)
        next_light_ = sample + kWalkEvery;
    if (heavy)
        next_walk_ = sample + kWalkEvery;
    if (light || heavy)
        SlowStep(light, heavy);
    // 0.0.23: the emerald count has its own step, not behind the heavy part's time reserve. While the HUD looks for the hotbar widgets (the dock page is shown and a widget is missing: a pass over
    // the whole object array, about 20 s on the device) the widget pass uses the tick's budget, the heavy part never got its reserve, and the count expired: the dock's emerald tile showed
    // a dash in runs 15, 18c and 19b while the diagnostics page (no widget pass) read it. It is a handful of reads.
    if (!resolving_ && sample >= next_emerald_) {
        next_emerald_ = sample + kWalkEvery;
        ReadEmeralds();
    }
}

// The structure, arrows and widget part of a tick (what Tick does before the slow reads); the same code for a whole tick and for part 0 of a paced pass.
void Hud::HudHead(u64 sample, bool heavy_ok, s64 t_end) {
    if (heavy_ok) {
        if (!off_.resolved && ue_.IndexDone() && sample >= next_offsets_) {
            ResolveOffsets();
            next_offsets_ = sample + 120;
        }
        if (resolving_ || sample >= next_resolve_)
            ResolveStep(t_end);
        else if (sample >= next_verify_)
            VerifyStructure();
    }
    ArrowStep();
    if (heavy_ok && !resolving_ && NowUs() + kWidgetReserveUs < t_end)
        WidgetStep(t_end); // every granted sample: a pass over the object array is spread over many samples
    else if (want_widgets_ && WidgetSweepWanted() && (sweeping_ || sample >= next_sweep_))
        ++(!heavy_ok ? stats_.widget_skip_heavy : resolving_ ? stats_.widget_skip_resolving : stats_.widget_skip_budget); // due and not run: which of the three
    if (want_widgets_ && sample >= next_state_log_ && (widget_[0] == 0 || widget_[1] == 0 || widget_[2] == 0) && st_.slot[0] != 0) {
        // 0.0.10: one line per 30 s while a hotbar widget is missing: what keeps the pass from running (run 5b could not tell: "pending" for 14 minutes)
        next_state_log_ = sample + 1800;
        Event(std::string("hotbar pass state: gate ") + gate_ + ", class " + (widget_cls_ ? "found" : widget_class_checked_ ? "missing" : "by name") + ", index " +
              (ue_.IndexDone() ? "primed" : "not primed") + (ue_.IndexCaughtUp() ? " caught up" : " behind by " + std::to_string(std::max<s32>(0, ue_.ObjectCount() - ue_.IndexCursor()))) +
              ", skipped heavy " + std::to_string(stats_.widget_skip_heavy) + " resolving " + std::to_string(stats_.widget_skip_resolving) + " budget " + std::to_string(stats_.widget_skip_budget) +
              ", visits " + std::to_string(stats_.widget_visits) + " (tail " + std::to_string(stats_.widget_tail_visits) + " in " + std::to_string(stats_.widget_tail_passes) + " looks), passes " + std::to_string(stats_.widget_sweeps) + ", candidates " + std::to_string(cand_.size()));
    }
}

// 0.0.18: one part of a paced pass (the module gives each part its own tick). Part 0 the structure, arrows, widgets, the controller's pawn check, slot presence and item ids; 1 the hotbar widgets'
// usable bytes; 2 the effect walk and tag counts; 3 emeralds and the arrow weak pointer. Parts 0, 2 and 3 wait for the module's heavy slot (heavy_ok); false = not run, still due.
bool Hud::TickPart(u64 sample, bool heavy_ok, int part) {
    sample_ = sample;
    if (!pawn_)
        return true;
    const s64 t_end = NowUs() + kTickBudgetUs;
    switch (part) {
    case 0:
        if (!heavy_ok)
            return false;
        HudHead(sample, true, t_end);
        if (controller_ && Usable(F_AckPawn) && (++ack_n_ % 10) == 1) { // a diagnostic: every tenth pass
            u64 a = 0;
            stats_.ack = ue_.StablePtr(controller_ + off_.f[F_AckPawn].value, a) ? (a == pawn_ ? 1 : 2) : 3;
        }
        ReadPresence();
        ReadItemIds();
        return true;
    case 1:
        ReadUsable();
        return true;
    case 2:
        if (!heavy_ok)
            return false;
        if (!resolving_)
            Walk();
        return true;
    default:
        if (!heavy_ok)
            return false;
        if (!resolving_) {
            ReadEmeralds();
            if (st_.arrow && (++weak_n_ % 10) == 0) { // 0.0.18: a diagnostic, every tenth pass
                std::array<s32, 2> w{};
                arrow_weak_ok_ = ue_.Stable(st_.arrow + Static::ArrowWeakPtr, w) && w[0] >= 0 && w[1] != 0 && ue_.Object(w[0]) != 0;
            }
        }
        return true;
    }
}

u64 Hud::World() {
    u64 w = 0;
    if (!st_.asc || !Usable(F_AscEffects) || !ue_.StablePtr(st_.asc + Static::AscWorld, w))
        return 0;
    return w;
}

void Hud::SetPeriod(u64 period) {
    period_ = std::max<u64>(1, period);
    hold_scalar_ = std::max<u64>(kHoldScalar, 2 * period_ + 2);
    hold_slow_ = std::max<u64>(kHoldSlow, 2 * period_ + 2);
}

bool Hud::Settled() const {
    if (!pawn_ || resolving_ || !structure_valid_ || !st_.asc || !st_.xp || !st_.lazy || !st_.arrow || !off_.resolved)
        return false;
    for (int i = 0; i < kSlotCount; ++i)
        if (!st_.slot[i])
            return false;
    if (sweeping_ || (want_widgets_ && WidgetSweepWanted() && (widget_[0] == 0 || widget_[1] == 0 || widget_[2] == 0)))
        return false;
    return true;
}

bool Hud::WidgetSweepWanted() const {
    if (widget_too_small_ || !Usable(F_WidgetSlot))
        return false;
    for (int i = 0; i < 3; ++i)
        if (st_.slot[i] != 0)
            return true;
    return false;
}

bool Hud::HeavyDue(u64 sample) const {
    if (!pawn_)
        return false;
    if (resolving_ || (!off_.resolved && ue_.IndexDone() && sample >= next_offsets_) || (next_resolve_ != UINT64_MAX && sample >= next_resolve_) || sample >= next_verify_ ||
        sample >= next_walk_)
        return true;
    return want_widgets_ && WidgetSweepWanted() && (sweeping_ || sample >= next_sweep_);
}

void Hud::ArrowStep() {
    s32 c = 0;
    if (!st_.arrow || !Usable(F_SlotCount) || !ue_.Stable(st_.arrow + off_.f[F_SlotCount].value, c) || c < 0 || c > 100000)
        return;
    arrows_ = c;
    arrows_until_ = sample_ + hold_scalar_;
}

// The reads of every sixth sample. `light` ones are a few dozen reads (the pawn acknowledgement, which items the slots hold, their ids, the widgets'
// byte); `heavy` ones are the effect walk (up to 256 effects), the tag counts and the emerald vector. In the original order, so a sample that does
// both is what 0.0.7 did.
void Hud::SlowStep(bool light, bool heavy) {
    if (light && controller_ && Usable(F_AckPawn)) {
        u64 a = 0;
        stats_.ack = ue_.StablePtr(controller_ + off_.f[F_AckPawn].value, a) ? (a == pawn_ ? 1 : 2) : 3;
    }
    if (light)
        ReadPresence();
    if (heavy)
        Walk();
    if (light) {
        ReadItemIds();
        ReadUsable();
    }
    if (heavy) {
        if (st_.arrow && (period_ <= 1 || (++weak_n_ % 10) == 0)) { // the game's GetCount returns Count only while this weak pointer is valid: checked as a diagnostic (0.0.18: every tenth pass at the sample rate)
            std::array<s32, 2> w{};
            arrow_weak_ok_ = ue_.Stable(st_.arrow + Static::ArrowWeakPtr, w) && w[0] >= 0 && w[1] != 0 && ue_.Object(w[0]) != 0;
        }
    }
}

void Hud::ReadPresence() {
    for (int i = 0; i < 3; ++i) {
        u64 p = 0;
        pres_ptr_ok_[i] = false;
        if (!st_.slot[i] || !Usable(F_SlotInstance) || !ue_.StablePtr(st_.slot[i] + off_.f[F_SlotInstance].value, p))
            continue;
        pres_ptr_[i] = p; // 0.0.18: the item ids use the same pointer in the same tick, no second read of it
        pres_ptr_ok_[i] = true;
        pres_sample_ = sample_;
        present_[i] = p != 0;
        present_until_[i] = sample_ + hold_slow_;
    }
}

bool Hud::ScanNames(u64 header_at, const TagKey (&tags)[kSlotCount], bool (&hit)[kSlotCount], const bool* want) {
    TArrayHeader h;
    if (!ue_.Stable(header_at, h) || h.num < 0 || h.max < h.num || h.max > kMaxArray)
        return false;
    if (h.num == 0)
        return true;
    if (h.num > kMaxTagsPerArray || !PlausiblePtr(h.data))
        return false;
    u8 a[kMaxTagsPerArray * 8], b[kMaxTagsPerArray * 8];
    const std::size_t n = static_cast<std::size_t>(h.num) * 8;
    if (!ue_.Read(h.data, a, n) || !ue_.Read(h.data, b, n))
        return false;
    if (std::memcmp(a, b, n) != 0) {
        ++stats_.torn_effects;
        return false;
    }
    for (s32 i = 0; i < h.num; ++i) {
        const u32 idx = Le32(a + 8 * i), num = Le32(a + 8 * i + 4);
        for (int t = 0; t < kSlotCount; ++t)
            if (tags[t].known && tags[t].idx == idx && tags[t].num == num && (!want || want[t]))
                hit[t] = true;
    }
    return true;
}

bool Hud::TagCounts(bool (&cooling)[kSlotCount]) {
    for (bool& c : cooling)
        c = false;
    TArrayHeader h;
    if (!StableHeader(st_.asc + Static::AscTagCounts, h) || h.num > kMaxTagCounts)
        return false;
    if (h.num == 0)
        return true;
    u8 a[kMaxTagCounts * Static::TagCountStride], b[kMaxTagCounts * Static::TagCountStride];
    const std::size_t n = static_cast<std::size_t>(h.num) * Static::TagCountStride;
    if (!ue_.Read(h.data, a, n) || !ue_.Read(h.data, b, n))
        return false;
    if (std::memcmp(a, b, n) != 0) {
        ++stats_.torn_effects;
        return false;
    }
    for (s32 i = 0; i < h.num; ++i) {
        const u8* e = a + static_cast<std::size_t>(i) * Static::TagCountStride;
        const u32 idx = Le32(e), num = Le32(e + 4);
        const s32 count = static_cast<s32>(Le32(e + Static::TagCountValue));
        for (int t = 0; t < kSlotCount; ++t)
            if (st_.tag[t].known && st_.tag[t].idx == idx && st_.tag[t].num == num && count > 0)
                cooling[t] = true;
    }
    return true;
}

bool Hud::Walk() {
    bool any_known = false;
    for (int i = 0; i < kSlotCount; ++i)
        any_known = any_known || (st_.slot[i] && st_.tag[i].known);
    if (!st_.asc || !any_known)
        return false;
    ++stats_.walks;
    TagKey tags[kSlotCount];
    for (int i = 0; i < kSlotCount; ++i)
        if (st_.slot[i])
            tags[i] = st_.tag[i];
    ++walk_n_;
    {
        u64 sig = 1469598103934665603ull; // the slots' tags: the cache of what the effects say about them is only good for these
        for (int i = 0; i < kSlotCount; ++i)
            sig = (sig ^ (static_cast<u64>(tags[i].idx) << 8 ^ tags[i].num ^ (tags[i].known ? 0x100000000ull : 0))) * 1099511628211ull;
        if (sig != tag_sig_) {
            tag_sig_ = sig;
            tag_cache_.clear();
        }
    }

    struct Best {
        bool match{};
        float rem{}, dur{};
    } best[kSlotCount];
    u8 seen[kSlotCount]{};
    // effects that carry a slot's tag but do not count as running: expired and still in the container, or flagged to be skipped
    bool ex_match[kSlotCount]{}, sk_match[kSlotCount]{}, fb_hit[kSlotCount]{};
    float walk_now = -1.0f;
    s32 n_effects = 0;
    // 0.0.18: the tag counts are read first. While the module reads at the sample rate (period_ > 1) and the count says that nothing cools (and no cooldown is shown), the effects are
    // not read in two of three passes: a cooldown that starts shows in the count at the same time as the effect or earlier (the count led the walk in run 8), and the third pass
    // still reads every effect, so an effect the count does not show is found within one second.
    bool cooling[kSlotCount];
    const bool count_ok = TagCounts(cooling);
    bool quick = false;
    if (period_ > 1 && count_ok) {
        bool busy = false;
        for (int t = 0; t < kSlotCount; ++t)
            busy = busy || cooling[t] || (cd_until_[t] != 0 && sample_ <= cd_until_[t] && cd_pm_[t] > 0);
        quick = !busy && (++quick_n_ % kFullWalkEvery) != 0;
        if (quick)
            ++stats_.walks_quick;
        { static int nn=0; if (getenv("MCD_DBG") && ++nn%30==0) fprintf(stderr,"WALK busy %d quick %d cool %d%d%d%d\n",busy,quick,cooling[0],cooling[1],cooling[2],cooling[3]); }
    }
    std::string listing; // "index/arrays/remaining/duration/skip" of the effects that carry one of the four tags, for the event lines
    int listed = 0;

    const bool walk_ok = [&]() -> bool {
        u64 world = 0;
        float now = 0.0f;
        if (!Usable(F_AscEffects) || !ue_.StablePtr(st_.asc + Static::AscWorld, world) || !world)
            return false;
        if (world != world_verified_) {
            if (!Good(world, "World"))
                return false;
            world_verified_ = world;
        }
        if (!ue_.Stable(world + Static::WorldTimeSeconds, now) || !std::isfinite(now) || now < 0.0f || now > 1e9f)
            return false;
        if (quick) {
            walk_now = now;
            n_effects = 0;
            return true;
        }
        const u64 cont = st_.asc + off_.f[F_AscEffects].value;
        u64 data = 0;
        s32 num = 0;
        if (!ue_.StablePtr(cont + Static::EffData, data) || !ue_.Stable(cont + Static::EffNum, num))
            return false;
        if (num < 0 || num > kMaxEffects) {
            ++stats_.walk_oversize;
            return false;
        }
        if (num > 0 && !data)
            return false;
        walk_now = now;
        n_effects = num;
        int bad_reads = 0, good_reads = 0;
        // 0.0.18: the effects are read in groups of up to 16, twice per group (one read each of about 12 KB), not twice per effect: the cost of a read is about the same for 700 bytes and for
        // 12 KB. A group that cannot be read in one piece (the memory ends inside it) is read effect by effect as before.
        constexpr s32 kGroup = 16;
        static_assert(Static::EffStride * (kGroup - 1) + Static::EffBlock <= kMaxRead, "a group of effects is one read");
        std::vector<u8> ga, gb;
        s32 g_lo = 0, g_hi = 0;
        bool g_ok = false;
        for (s32 i = 0; i < num; ++i) {
            const u64 e = data + Static::EffStride * static_cast<u64>(i);
            if (i >= g_hi) {
                g_lo = i;
                g_hi = std::min<s32>(num, i + kGroup);
                const std::size_t span = Static::EffStride * static_cast<u64>(g_hi - g_lo - 1) + Static::EffBlock;
                ga.resize(span);
                gb.resize(span);
                g_ok = g_hi - g_lo > 1 && ue_.Read(e, ga.data(), span) && ue_.Read(e, gb.data(), span);
            }
            u8 a_loc[Static::EffBlock], b_loc[Static::EffBlock];
            const u8 *a = a_loc, *b = b_loc;
            if (g_ok) {
                a = ga.data() + Static::EffStride * static_cast<u64>(i - g_lo);
                b = gb.data() + Static::EffStride * static_cast<u64>(i - g_lo);
            } else if (!ue_.Read(e, a_loc, sizeof a_loc) || !ue_.Read(e, b_loc, sizeof b_loc)) {
                ++stats_.effects_bad;
                if (++bad_reads > 8)
                    return false;
                continue;
            }
            ++good_reads;
            if (std::memcmp(a + Static::EffSpec, b + Static::EffSpec, 8) != 0 || std::memcmp(a + Static::EffDuration, b + Static::EffDuration, 4) != 0 ||
                std::memcmp(a + Static::EffStartTime, b + Static::EffStartTime, 8) != 0) {
                ++stats_.torn_effects;
                continue;
            }
            ++stats_.effects_seen;
            // The skip flag excludes the effect from the running time, but its tags are still looked at: a flagged effect that carries
            // a slot's tag explains why the tag count says "cooling" while no effect runs (class "skip" in the events).
            const bool skipped = a[Static::EffSkipFlag] != 0;
            if (skipped)
                ++stats_.effects_skipped;
            float dur = 0.0f, start = 0.0f, rem = 0.0f;
            std::memcpy(&dur, a + Static::EffDuration, 4);
            std::memcpy(&start, a + Static::EffStartTime, 4);
            if (!CooldownRemaining(now, start, dur, rem)) {
                if (!skipped) {
                    ++stats_.effects_bad;
                    continue;
                }
                rem = 0.0f;
                dur = 0.0f;
            } else if (!skipped && rem <= 0.0f) {
                ++stats_.effects_expired;
            }
            // The confirmed array first (the spec's tag container at spec+0x178, seen on a device); the two Def arrays only for the
            // slots whose tag it did not carry in this effect (a fallback that is counted and reported).
            bool hit_a[kSlotCount]{}, hit_b[kSlotCount]{}, hit_c[kSlotCount]{};
            const u64 def = Le64(a + Static::EffSpec);
            // 0.0.18: what an effect's tag arrays say about the four slot tags does not change while the effect lives, and reading them was 12 reads per effect. At the sample rate the answer
            // is kept for an effect (same address, definition, start time and duration) and read again after kTagCacheAge walks; it is dropped when the slots' tags change.
            TagCacheEntry* ce = nullptr;
            bool cached = false;
            if (period_ > 1) {
                const u64 start8 = Le64(a + Static::EffStartTime);
                const u32 dur4 = Le32(a + Static::EffDuration);
                for (TagCacheEntry& c : tag_cache_)
                    if (c.addr == e && c.def == def && c.start == start8 && c.dur == dur4) {
                        ce = &c;
                        break;
                    }
                if (ce && walk_n_ - ce->filled < kTagCacheAge) {
                    std::memcpy(hit_a, ce->a, sizeof hit_a);
                    std::memcpy(hit_b, ce->b, sizeof hit_b);
                    std::memcpy(hit_c, ce->c, sizeof hit_c);
                    ++stats_.tag_cache_hits;
                    cached = true;
                } else if (!ce) {
                    if (tag_cache_.size() >= 64)
                        tag_cache_.erase(tag_cache_.begin());
                    tag_cache_.push_back({e, def, start8, dur4, 0, {}, {}, {}});
                    ce = &tag_cache_.back();
                }
            }
            if (!cached) {
                bool scans_ok = ScanNames(e + Static::EffSpec + Static::SpecTags, tags, hit_c);
                bool want[kSlotCount]{};
                bool need_fallback = false;
                for (int t = 0; t < kSlotCount; ++t) {
                    want[t] = tags[t].known && !hit_c[t];
                    need_fallback = need_fallback || want[t];
                }
                if (need_fallback && PlausiblePtr(def)) {
                    scans_ok = ScanNames(def + Static::DefTagsA, tags, hit_a, want) && scans_ok;
                    scans_ok = ScanNames(def + Static::DefTagsB, tags, hit_b, want) && scans_ok;
                }
                if (ce) {
                    if (scans_ok) {
                        std::memcpy(ce->a, hit_a, sizeof hit_a);
                        std::memcpy(ce->b, hit_b, sizeof hit_b);
                        std::memcpy(ce->c, hit_c, sizeof hit_c);
                        ce->filled = walk_n_ + ((e >> 4) % 15); // staggered, so the entries do not all fall due in the same pass
                    } else {
                        ce->addr = 0; // a scan that failed is not kept
                    }
                }
            }
            for (int t = 0; t < kSlotCount; ++t) {
                const u8 mask = static_cast<u8>((hit_a[t] ? 1 : 0) | (hit_b[t] ? 2 : 0) | (hit_c[t] ? 4 : 0));
                if (!mask)
                    continue;
                seen[t] = static_cast<u8>(seen[t] | mask);
                if (mask & 3)
                    fb_hit[t] = true;
                if (listed < 10) {
                    ++listed;
                    char item[96];
                    std::snprintf(item, sizeof item, " %s:e%d/%s%s%s/%.1f/%.1f/%s", kSlotRows[t].key, static_cast<int>(i), (mask & 1) ? "a" : "",
                                  (mask & 2) ? "b" : "", (mask & 4) ? "c" : "", static_cast<double>(rem), static_cast<double>(dur), skipped ? "skip" : "run");
                    listing += item;
                }
                if (skipped) {
                    sk_match[t] = true;
                    continue;
                }
                if (rem > 0.0f && (!best[t].match || rem > best[t].rem))
                    best[t] = {true, rem, dur};
                else if (rem <= 0.0f)
                    ex_match[t] = true;
            }
        }
        return num == 0 || good_reads > 0; // a container that cannot be read at all is a failure, not an empty one
    }();

    if (walk_ok) {
        walk_ever_ok_ = true;
        clock_running_ = last_walk_now_ < 0.0f || walk_now > last_walk_now_ + 0.001f; // 0.0.18: the game clock stood still since the last walk: a pause
        last_walk_now_ = walk_now;
    } else {
        ++stats_.walk_fail;
    }
    if (count_ok)
        count_ever_ok_ = true;
    else
        ++stats_.count_fail;

    static const char* const kClass[] = {"agree", "lag", "skip", "unexplained", "walkonly"};
    for (int t = 0; t < kSlotCount; ++t) {
        if (!st_.slot[t] || !st_.tag[t].known)
            continue;
        arrays_[t] = static_cast<u8>(arrays_[t] | seen[t]);
        if (fb_hit[t]) {
            ++stats_.fallback_hits;
            fallback_ever_ = true;
        }
        s32 pm = 0;
        u8 src = 0, cls = 0;
        bool dis = false;
        const bool count_cool = count_ok && cooling[t];
        if (walk_ok) {
            if (best[t].match) {
                pm = PermilleRemaining(best[t].rem, best[t].dur);
                src = 1;
                dis = count_ok && !cooling[t];
                cls = dis ? 4 : 0;
            } else if (count_cool) {
                src = 1;
                if (ex_match[t]) {
                    cls = 1; // the effect ran out and the game has not removed it (and its tag count) yet: ready, not a disagreement
                    ++stats_.count_lag;
                } else if (sk_match[t]) {
                    cls = 2; // only a flagged effect carries the tag: the game's own cooldown query skips it as well
                    ++stats_.skipped_match;
                } else {
                    pm = 1000; // the count says cooling and no effect carries the tag at all: yes/no only, shown as just used
                    src = 2;
                    dis = true;
                    cls = 3;
                }
            } else {
                src = 1;
            }
        } else if (count_ok) {
            pm = cooling[t] ? 1000 : 0;
            src = 2;
        } else {
            continue; // neither source readable: leave the old value to expire
        }
        disagree_[t] = dis;
        if (dis) {
            ++stats_.disagree;
            count_ever_disagree_ = true;
            if (dis_streak_[t] < 250)
                ++dis_streak_[t];
            if (dis_streak_[t] == 2)
                ++stats_.disagree_persist;
        } else {
            dis_streak_[t] = 0;
        }
        cd_pm_[t] = pm;
        cd_src_[t] = src;
        cd_until_[t] = sample_ + hold_slow_;
        cd_rem_[t] = (src == 1 && best[t].match) ? best[t].rem : 0.0f;
        cd_dur_[t] = (src == 1 && best[t].match) ? best[t].dur : 0.0f;
        cd_clock_us_[t] = NowUs();

        // ---- events: what the two sources said and when (for the device run) ----
        const std::string key = kSlotRows[t].key;
        char buf[200];
        if (walk_ok && cls != diff_class_[t]) {
            std::snprintf(buf, sizeof buf, " now %.2f effects %d count %d walk %s", static_cast<double>(walk_now), static_cast<int>(n_effects), count_cool ? 1 : 0,
                          best[t].match ? "live" : "none");
            Event(key + " class " + kClass[diff_class_[t]] + " to " + kClass[cls] + buf + (cls || diff_class_[t] ? listing : std::string{}));
            diff_class_[t] = cls;
        }
        if (walk_ok) { // the count leading the walk: the count says cooling while no effect runs yet, then one appears
            if (count_cool && !best[t].match) {
                if (!count_active_[t]) {
                    count_active_[t] = true;
                    count_since_[t] = walk_now;
                }
            } else {
                if (best[t].match && count_active_[t] && walk_now >= count_since_[t] && walk_now - count_since_[t] > 0.05f) {
                    ++stats_.count_leads;
                    std::snprintf(buf, sizeof buf, " count led the walk by %.2f s", static_cast<double>(walk_now - count_since_[t]));
                    Event(key + buf);
                }
                count_active_[t] = false;
            }
        }
        const bool cool_now = pm > 0;
        if (cool_now && !cool_prev_[t]) {
            ++stats_.cd_starts;
            cool_start_now_[t] = walk_ok ? walk_now : -1.0f;
            cool_start_rem_[t] = best[t].match ? best[t].rem : -1.0f;
            cool_dur_[t] = best[t].match ? best[t].dur : -1.0f;
            std::snprintf(buf, sizeof buf, " cd start now %.2f remaining %.2f of %.2f src %s count %d arrays %d", static_cast<double>(walk_now),
                          static_cast<double>(cool_start_rem_[t]), static_cast<double>(cool_dur_[t]), src == 2 ? "count" : "walk", count_cool ? 1 : 0,
                          static_cast<int>(arrays_[t]));
            Event(key + buf);
        } else if (!cool_now && cool_prev_[t]) {
            ++stats_.cd_ends;
            const float elapsed = (walk_ok && cool_start_now_[t] >= 0.0f) ? walk_now - cool_start_now_[t] : -1.0f;
            const bool early = elapsed >= 0.0f && cool_start_rem_[t] > 0.0f && elapsed + 0.5f < cool_start_rem_[t];
            if (early)
                ++stats_.early_ends;
            std::snprintf(buf, sizeof buf, " cd end elapsed %.2f expected %.2f early %d count %d class %s", static_cast<double>(elapsed),
                          static_cast<double>(cool_start_rem_[t]), early ? 1 : 0, count_cool ? 1 : 0, kClass[cls]);
            Event(key + buf + (early ? listing : std::string{}));
        }
        cool_prev_[t] = cool_now;
    }
    return walk_ok;
}

void Hud::Event(std::string line) {
    if (events_.size() >= 64)
        events_.erase(events_.begin());
    events_.push_back(line);
    recent_events_.push_back(std::move(line));
    if (recent_events_.size() > 3)
        recent_events_.erase(recent_events_.begin());
}

std::vector<std::string> Hud::TakeEvents() {
    std::vector<std::string> out;
    out.swap(events_);
    return out;
}

std::string Hud::DiagEvents() const {
    std::string s;
    for (const std::string& e : recent_events_)
        s += e + " ";
    return DiagSafe(s);
}

// ---- Hud: item ids ------------------------------------------------------------------------------------------------------
void Hud::ReadItemIds() {
    if (!Usable(F_SlotInstance) || !Usable(F_ItemIdName))
        return;
    for (int t = 0; t < kSlotCount; ++t) {
        if (!st_.slot[t])
            continue;
        u64 p = 0;
        if (t < 3 && pres_sample_ == sample_ && pres_ptr_ok_[t])
            p = pres_ptr_[t];
        else if (!ue_.StablePtr(st_.slot[t] + off_.f[F_SlotInstance].value, p))
            continue;
        if (!p) { // an empty slot
            id_[t].clear();
            id_until_[t] = 0;
            id_instance_[t] = 0;
            id_ok_[t] = false;
            continue;
        }
        if (p != id_instance_[t]) { // a new instance: is it an ItemInstance at all?
            id_instance_[t] = p;
            id_ok_[t] = ue_.VerifyObject(p) && ue_.InstanceIsA(p, "ItemInstance");
            id_[t].clear();
            id_until_[t] = 0;
            if (!id_ok_[t])
                ++stats_.id_notitem;
        }
        if (!id_ok_[t])
            continue;
        std::array<u32, 2> w{};
        if (!ue_.Stable(p + off_.f[F_ItemIdName].value, w))
            continue;
        ++stats_.id_reads;
        const std::string name = ue_.FName(w[0], w[1]);
        if (name.empty() || name == "None") {
            ++stats_.id_none;
            id_[t].clear();
            id_until_[t] = 0;
            continue;
        }
        if (name != id_[t])
            Event(std::string(kSlotRows[t].key) + " item id " + name);
        id_[t] = name;
        id_until_[t] = sample_ + hold_slow_;
    }
}

std::optional<std::string> Hud::ItemId(int slot) const {
    if (slot < 0 || slot >= kSlotCount || id_until_[slot] == 0 || sample_ > id_until_[slot] || id_[slot].empty())
        return std::nullopt;
    return id_[slot];
}

// ---- Hud: hotbar widgets (the game's own greyed-out state) -------------------------------------------------------------------
void Hud::WidgetVisit(u64 object, const ObjectHeader& h, u32 item_flags) {
        if ((item_flags & (Static::kItemUnreachable | Static::kItemPendingKill)) != 0 ||
            (h.flags & (Static::kObjClassDefault | Static::kObjBeginDestroyed | Static::kObjFinishDestroyed)) != 0)
            return;
        auto it = widget_class_cache_.find(h.cls);
        if (it == widget_class_cache_.end())
            it = widget_class_cache_.emplace(h.cls, ue_.ClassIsA(h.cls, "DungeonsHotbarSlotItemSlotLite")).first;
        if (!it->second)
            return;
        if (cand_.size() < kMaxCands && std::find(cand_.begin(), cand_.end(), object) == cand_.end()) {
            cand_.push_back(object);
            ++stats_.widget_cands;
            if (!widget_cls_ && ue_.LearnClassChain(h.cls) > 0) // the index missed the class: it is learned from the instance
                next_class_try_ = 0;
        }
        const u64 slot = Ptr(object, F_WidgetSlot);
        for (int i = 0; slot && i < 3; ++i) {
            if (slot != st_.slot[i])
                continue;
            if (sweep_map_[i] && sweep_map_[i] != object)
                ++stats_.widget_dups; // two live widgets show the same slot: the first met stays
            else
                sweep_map_[i] = object;
        }
}

void Hud::WidgetStep(s64 t_end) {
    // 0.0.10: the class is looked up whenever it is not known yet, and the pass does not wait for it: the pass tests every object's class by NAME up the Super
    // chain (widget_class_cache_), so a class the index does not hold (yet) costs nothing; it is learned from the first instance the pass meets
    // (LearnClassChain), and the size check follows. 0.0.9 waited for IndexDone() here, which it made false again with every tail step of a growing array.
    if (!widget_class_checked_ && sample_ >= next_class_try_) {
        next_class_try_ = sample_ + 120;
        widget_cls_ = ue_.FindClass("DungeonsHotbarSlotItemSlotLite");
        if (widget_cls_ || ue_.IndexDone()) {
            widget_class_checked_ = widget_cls_ != 0 || ue_.IndexCaughtUp();
            u32 size = 0;
            if (widget_cls_ && (!ue_.Get(widget_cls_ + Off::StructSize, size) || size < Static::WidgetMinClassSize)) {
                widget_too_small_ = true;
                ++stats_.widget_small;
                Event("hotbar widget class is smaller than the disabled byte, usable is off");
            }
        }
    }
    if (!WidgetSweepWanted()) {
        gate_ = !Usable(F_WidgetSlot) ? "no ItemSlot offset" : widget_too_small_ ? "class too small" : "no slots";
        return;
    }
    if (!sweeping_) {
        if (!want_widgets_ || sample_ < next_sweep_) {
            gate_ = !want_widgets_ ? "page is not the dock" : "next pass later";
            if (want_widgets_)
                TailStep(t_end);
            return;
        }
        sweeping_ = true;
        gate_ = "pass running";
        // 0.0.9: from BOTH ends of the object array. Run 4 (580k entries, about half of them empty): the three live widgets were met only at the very end of a
        // pass from the newest object down, twice (a new object takes a freed low index, so "newest first" is not a position: UE reuses indices), and a pass
        // took 25 s. From the two ends a widget at either end is met in the first seconds; a widget in the middle costs the same as before.
        sweep_cursor_ = ue_.ObjectCount() - 1;
        pass_count_ = ue_.ObjectCount(); // what the tail step looks at later: the objects above this count
        tail_active_ = false;
        sweep_lo_ = 0;
        for (u64& m : sweep_map_)
            m = 0;
    }
    if (!want_widgets_) { // the page does not show the dock: the pass stands still where it is
        ++stats_.widget_paused;
        return;
    }
    const auto visit = [&](u64 object, const ObjectHeader& h, u32 item_flags) { WidgetVisit(object, h, item_flags); };
    const s32 hi_before = sweep_cursor_, lo_before = sweep_lo_;
    const int budget = static_cast<int>(std::min<s64>(kSweepBudgetUs, std::max<s64>(t_end - NowUs(), 0)));
    if (sweep_lo_ <= sweep_cursor_) {
        const s32 span = sweep_cursor_ - sweep_lo_ + 1;
        sweep_lo_ = ue_.SweepObjects(sweep_lo_, std::min<s32>(2048, (span + 1) / 2), budget / 2, visit);
    }
    if (sweep_lo_ <= sweep_cursor_) {
        const s32 span = sweep_cursor_ - sweep_lo_ + 1;
        sweep_cursor_ = ue_.SweepObjectsDown(sweep_cursor_, std::min<s32>(2048, span), std::max<int>(budget - static_cast<int>(budget / 2), 0), visit);
    }
    stats_.widget_visits += static_cast<u64>(std::max<s32>(sweep_lo_ - lo_before, 0)) + static_cast<u64>(std::max<s32>(hi_before - sweep_cursor_, 0));
    bool matched = true;
    for (int i = 0; i < 3; ++i)
        matched = matched && (st_.slot[i] == 0 || sweep_map_[i] != 0);
    if (sweep_lo_ <= sweep_cursor_ && !matched)
        return; // the pass continues at the next heavy sample
    sweeping_ = false;
    ++stats_.widget_sweeps;
    tail_cursor_ = pass_count_;
    next_tail_ = sample_ + 180;
    AdoptMatches(sweep_map_);
    bool all = true;
    for (int i = 0; i < 3; ++i)
        all = all && (st_.slot[i] == 0 || widget_[i] != 0);
    // A pass ends as soon as the three slots are matched, or when the two ends meet. Found: no new pass until a widget is lost or the pawn changes (every
    // sample re-checks the three: object, slot, flags). Missing (no HUD on screen, a menu, a widget not bound to its slot yet): the instances the pass saw
    // are matched again every 30 samples (RecheckCandidates, a few reads), and another pass follows after 30 s, only while the dock page is shown.
    next_sweep_ = sample_ + (all ? UINT64_MAX / 2 : 1800);
}

void Hud::TailStep(s64 t_end) {
    if (!WidgetSweepWanted() || (sample_ < next_tail_ && !tail_active_) || pass_count_ <= 0)
        return;
    bool missing = false;
    for (int i = 0; i < 3; ++i)
        missing = missing || (st_.slot[i] != 0 && widget_[i] == 0);
    if (!missing) {
        tail_active_ = false;
        return;
    }
    const s32 count = ue_.ObjectCount();
    if (!tail_active_) {
        if (tail_cursor_ >= count) {
            next_tail_ = sample_ + 180; // nothing new since
            return;
        }
        tail_active_ = true;
        ++stats_.widget_tail_passes;
        for (int i = 0; i < 3; ++i)
            sweep_map_[i] = widget_[i];
    }
    const int budget = static_cast<int>(std::min<s64>(kSweepBudgetUs, std::max<s64>(t_end - NowUs(), 0)));
    const s32 before = tail_cursor_;
    tail_cursor_ = ue_.SweepObjects(tail_cursor_, 2048, budget, [&](u64 object, const ObjectHeader& h, u32 item_flags) { WidgetVisit(object, h, item_flags); });
    stats_.widget_tail_visits += static_cast<u64>(std::max<s32>(tail_cursor_ - before, 0));
    stats_.widget_visits += static_cast<u64>(std::max<s32>(tail_cursor_ - before, 0));
    const bool matched_all = sweep_map_[0] && sweep_map_[1] && sweep_map_[2];
    AdoptMatches(sweep_map_);
    if (tail_cursor_ >= ue_.ObjectCount() || matched_all) {
        tail_active_ = false;
        next_tail_ = sample_ + 180;
    }
}

void Hud::AdoptMatches(const u64 (&map)[3]) {
    for (int i = 0; i < 3; ++i) {
        const u64 w = map[i];
        if (w != widget_[i]) {
            if (w) {
                ++stats_.widget_found;
                // where it sat in the object array, so the next run can tell a low, a middle and a high index apart (run 4: found at the end of a pass, the position unknown)
                ObjectHeader h;
                const std::string at = ue_.ReadHeader(w, h) ? ", array index " + std::to_string(h.index) + " of " + std::to_string(ue_.ObjectCount()) : std::string{};
                Event(std::string(kSlotRows[i].key) + " hotbar widget found" + at + ", " + std::to_string(stats_.widget_visits) + " visits, " + std::to_string(stats_.widget_sweeps) + " passes done");
            }
            widget_[i] = w;
            usable_until_[i] = 0;
        }
    }
}

// The widget instances a pass has seen, matched to the slots again without a pass: a widget that was not bound to its slot when the pass met it (or whose slot
// object the HUD reader found later) is picked up here, at the cost of a few reads every 30 samples.
void Hud::RecheckCandidates() {
    if (sample_ < next_recheck_ || cand_.empty())
        return;
    next_recheck_ = sample_ + (period_ > 1 ? 90 : 30); // 0.0.18: every 1.5 s at the sample rate
    u64 map[3] = {widget_[0], widget_[1], widget_[2]};
    bool changed = false;
    for (std::size_t k = 0; k < cand_.size();) {
        const u64 w = cand_[k];
        ObjectHeader h;
        if (!ue_.VerifyObject(w) || !ue_.ReadHeader(w, h) || (h.flags & (Static::kObjBeginDestroyed | Static::kObjFinishDestroyed)) != 0) {
            cand_.erase(cand_.begin() + static_cast<std::ptrdiff_t>(k)); // gone
            continue;
        }
        ++k;
        const u64 slot = Ptr(w, F_WidgetSlot);
        for (int i = 0; slot && i < 3; ++i)
            if (slot == st_.slot[i] && map[i] == 0) {
                map[i] = w;
                changed = true;
            }
    }
    if (changed) {
        ++stats_.widget_rematched;
        AdoptMatches(map);
    }
}

// 0.0.12: the matched widgets only (found by their slot: the player's own, live). 0.0.9 to 0.0.11 filled a missing anchor with a widget the pass had
// merely SEEN; run 7's first report came from such copies (no Slate widget, a dead early copy) and said NO ROOT.
std::array<u64, 3> Hud::Anchors() {
#ifdef MCD_PRE_012
    // 0.0.9 to 0.0.11 (kept only so the tests can show the new cases failing on that behaviour): a missing anchor is filled with a candidate the pass had merely seen
    std::array<u64, 3> a{widget_[0], widget_[1], widget_[2]};
    std::size_t next = 0;
    for (int i = 0; i < 3; ++i) {
        if (a[static_cast<std::size_t>(i)])
            continue;
        for (; next < cand_.size(); ++next) {
            const u64 c = cand_[next];
            if (c != a[0] && c != a[1] && c != a[2]) {
                a[static_cast<std::size_t>(i)] = c;
                ++next;
                break;
            }
        }
    }
    return a;
#else
    return {widget_[0], widget_[1], widget_[2]};
#endif
}

void Hud::ReadUsable() {
    RecheckCandidates();
    // every 30 samples: the widget is still a live object (not being destroyed, not unreachable). A widget the game dropped and rebuilt would otherwise
    // keep a frozen byte (0.0.7 found the new one by its periodic pass, which 0.0.8 no longer makes).
    const bool deep = sample_ >= widget_check_at_;
    if (deep)
        widget_check_at_ = sample_ + 30;
    // 0.0.18: while the module reads at the sample rate the widget is verified about once a second (every third pass); the passes in between read only the byte
    const bool verify = period_ <= 1 || (usable_pass_++ % 3) == 0;
    for (int i = 0; i < 3; ++i) {
        if (!widget_[i])
            continue;
        bool dead = verify && (!ue_.VerifyObject(widget_[i]) || Ptr(widget_[i], F_WidgetSlot) != st_.slot[i]);
        if (!dead && deep && verify) {
            ObjectHeader h;
            dead = !ue_.ReadHeader(widget_[i], h) || (h.flags & (Static::kObjBeginDestroyed | Static::kObjFinishDestroyed)) != 0;
        }
        if (dead) {
            ++stats_.widget_lost;
            Event(std::string(kSlotRows[i].key) + " hotbar widget lost");
            widget_[i] = 0;
            usable_until_[i] = 0;
            next_sweep_ = sample_;
            // 0.0.12: a pass in flight has already gone over part of the array; the widget that replaces this one (a level change frees its index, the game gives
            // it to the next object) may sit where the pass has been. Run 7, mission: found 11 s after the loss, by a later pass. A new pass starts at once.
#ifndef MCD_PRE_012
            sweeping_ = false;
            tail_active_ = false;
#endif
            continue;
        }
        u8 b = 0;
        if (!ue_.Stable(widget_[i] + Static::WidgetDisabled, b))
            continue;
        if (b > 1) {
            ++stats_.usable_bad; // not a flag: this is not the byte the code stores
            usable_until_[i] = 0;
            continue;
        }
        if (usable_until_[i] == 0 || usable_raw_[i] != b)
            Event(std::string(kSlotRows[i].key) + " widget disabled byte " + std::to_string(b));
        usable_raw_[i] = b;
        usable_[i] = b == 0;
        usable_until_[i] = sample_ + hold_slow_;
        ++stats_.usable_reads;
    }
}

std::optional<bool> Hud::SlotUsable(int slot) const {
    if (slot < 0 || slot >= 3 || usable_until_[slot] == 0 || sample_ > usable_until_[slot])
        return std::nullopt;
    return usable_[slot];
}

static u64 coarse(u64 n);

std::string Hud::DiagUsable() const {
    // 0.0.9: the host writes a log line for every change of a published text (run 4: 682 lines of this one, 10916 of the hider's), so a number that changes
    // every sample is rounded down to a power of two from 16 on (a count that grows every sample changes this text 12 times in 4000 samples, not 4000).
    const u64 vis = coarse(stats_.widget_visits);
    std::string s = "visits " + std::to_string(vis) + " widget class " + std::string(widget_cls_ ? (widget_too_small_ ? "toosmall" : "ok") : (widget_class_checked_ ? "missing" : "byname")) + " sweeps " +
                    std::to_string(stats_.widget_sweeps) + " found " + std::to_string(stats_.widget_found) + " dups " + std::to_string(stats_.widget_dups) +
                    " lost " + std::to_string(stats_.widget_lost) + " reads " + std::to_string(coarse(stats_.usable_reads)) + " bad " + std::to_string(stats_.usable_bad) + " cands " + std::to_string(cand_.size()) + " gate " + gate_ +
                    " rematched " + std::to_string(stats_.widget_rematched);
    for (int i = 0; i < 3; ++i)
        s += std::string(" ") + kSlotRows[i].key + " " + (widget_[i] ? (usable_until_[i] ? (usable_raw_[i] ? "greyed" : "usable") : "noread") : "nowidget");
    s += " ids";
    for (int i = 0; i < kSlotCount; ++i)
        s += std::string(" ") + kSlotRows[i].key + (id_until_[i] ? " ok" : id_instance_[i] ? (id_ok_[i] ? " none" : " notitem") : " empty");
    return DiagSafe(s);
}

void Hud::ReadEmeralds() {
    std::string& status = emerald_status_;
    const u64 main_base = ue_.roots().main_base;
    u64 save = 0, p = 0, key = 0, begin = 0, end = 0;
    u8 flag = 0;
    if (!st_.lazy || !Usable(F_SaveData) || !ue_.StablePtr(st_.lazy + off_.f[F_SaveData].value, save) || !save) {
        status = "nosave";
        return;
    }
    if (save != save_verified_) {
        if (!Good(save, "CharacterSaveData")) {
            status = "saveclass";
            return;
        }
        save_verified_ = save;
    }
    // 0.0.18: the key (a global the game sets once) is read again every tenth pass at the sample rate, not on every one
    if (period_ > 1 && em_key_ != 0 && em_key_save_ == save && (++em_key_n_ % 10) != 0) {
        key = em_key_;
    } else {
        if (!main_base || !ue_.StablePtr(main_base + Static::EmeraldKeyGlobal, p) || !p) {
            status = "nokey";
            return;
        }
        if (!ue_.Stable(p + Static::EmeraldKeyFlag, flag) || !ue_.Stable(p, key)) {
            status = "keyread";
            return;
        }
        if (flag == 0) {
            status = "keyflag";
            return;
        }
        if (key == 0) {
            status = "keyzero";
            return;
        }
        em_key_ = key;
        em_key_save_ = save;
    }
    std::array<u64, 2> be{};
    if (!ue_.Stable(save + Static::SaveVecBegin, be)) {
        status = "vecread";
        return;
    }
    begin = be[0];
    end = be[1];
    if (begin == 0 && end == 0) {
        status = "empty";
        return;
    }
    if (begin < 0x10000 || (begin >> 48) != 0 || (end >> 48) != 0 || end < begin) {
        status = "vecbad";
        return;
    }
    const u64 bytes = end - begin;
    if (bytes % Static::SaveEntrySize != 0 || bytes > static_cast<u64>(kMaxSaveEntries) * Static::SaveEntrySize) {
        status = "vecsize";
        return;
    }
    if (bytes == 0) {
        status = "empty";
        return;
    }
    u8 a[kMaxSaveEntries * Static::SaveEntrySize], b[kMaxSaveEntries * Static::SaveEntrySize];
    if (!ue_.Read(begin, a, bytes) || !ue_.Read(begin, b, bytes)) {
        status = "vecread";
        return;
    }
    if (std::memcmp(a, b, bytes) != 0) {
        ++stats_.torn_effects;
        status = "torn";
        return;
    }
    int matches = 0;
    s32 amount = 0;
    for (u64 off = 0; off < bytes; off += Static::SaveEntrySize) {
        if (Le64(a + off) == key) {
            ++matches;
            std::memcpy(&amount, a + off + 8, 4);
        }
    }
    if (matches == 0) {
        status = "nomatch";
        return;
    }
    if (matches > 1) {
        status = "dupkey";
        return;
    }
    if (amount < 0 || amount > 999999999) {
        status = "range";
        return;
    }
    emeralds_ = amount;
    emeralds_until_ = sample_ + hold_slow_;
    emerald_ever_ok_ = true;
    status = "ok";
}

std::optional<s32> Hud::Cooldown(int slot) const {
    if (slot < 0 || slot >= kSlotCount || cd_until_[slot] == 0 || sample_ > cd_until_[slot])
        return std::nullopt;
    // 0.0.18: between two passes a running cooldown advances on the module's monotonic clock (the pass reads its remaining time and duration and the game clock); while the game clock
    // did not move between the last two passes (a pause) it stands still. The next pass puts it right. Not more than two pass lengths ahead.
    if (period_ > 1 && cd_src_[slot] == 1 && cd_rem_[slot] > 0.0f && cd_dur_[slot] > 0.0f && clock_running_) {
        float el = static_cast<float>(static_cast<double>(NowUs() - cd_clock_us_[slot]) / 1e6);
        const float cap = static_cast<float>(period_) / 30.0f; // two passes, at 60 ticks a second
        if (el < 0.0f)
            el = 0.0f;
        if (el > cap)
            el = cap;
        return PermilleRemaining(std::max(0.0f, cd_rem_[slot] - el), cd_dur_[slot]);
    }
    return cd_pm_[slot];
}
std::optional<bool> Hud::Present(int slot) const {
    if (slot < 0 || slot >= 3 || present_until_[slot] == 0 || sample_ > present_until_[slot])
        return std::nullopt;
    return present_[slot];
}
std::optional<s32> Hud::Arrows() const {
    if (arrows_until_ == 0 || sample_ > arrows_until_)
        return std::nullopt;
    return arrows_;
}
std::optional<s32> Hud::Emeralds() const {
    if (emeralds_until_ == 0 || sample_ > emeralds_until_)
        return std::nullopt;
    return emeralds_;
}

// ---- Hud: diagnostics and the live-run checklist -------------------------------------------------------------------------------
// 0.0.9: a count for a published text, rounded down to a power of two from 16 on (see DiagUsable)
static u64 coarse(u64 n) {
    if (n < 16)
        return n;
    u64 p = 16;
    while (p * 2 <= n)
        p *= 2;
    return p;
}

std::string Hud::DiagStructure() const {
    int slots = 0;
    for (const u64 s : st_.slot)
        slots += s != 0;
    static const char* const kAck[] = {"unknown", "same", "differs", "unreadable"};
    std::string s = std::string("asc ") + (st_.asc ? "ok" : "none") + " xp " + (st_.xp ? "ok" : "none") + " save " + (st_.lazy ? "ok" : "none") +
                    " equip " + (st_.equip ? "ok" : "none") + " arrow " + (st_.arrow ? "ok" : "none") + " slots " + std::to_string(slots) + " attr " +
                    std::to_string(st_.spawned.size()) + " comps equip " + std::to_string(st_.n_equip) + " bp " + std::to_string(st_.n_bp) + " owned " +
                    std::to_string(st_.n_owned) + " ack " + kAck[stats_.ack & 3] + " resolves " + std::to_string(stats_.resolves) + " walks " +
                    std::to_string(coarse(stats_.walks)) + " walkfail " + std::to_string(stats_.walk_fail) + " countfail " + std::to_string(stats_.count_fail) +
                    " emerald " + emerald_status_;
    return DiagSafe(s);
}

std::string Hud::DiagCooldown() const {
    std::string s;
    for (int t = 0; t < kSlotCount; ++t) {
        if (!s.empty())
            s += ' ';
        std::string arr;
        for (int b = 0; b < 3; ++b)
            if (arrays_[t] & (1 << b))
                arr += static_cast<char>('a' + b);
        static const char* const kSrc[] = {"none", "walk", "count"};
        s += std::string(kSlotRows[t].key) + " arr " + (arr.empty() ? "none" : arr) + " src " + kSrc[cd_src_[t] % 3] + " dis " + (disagree_[t] ? "1" : "0");
    }
    s += " arrays a Def2b8 b Def318 c Spec178 lag " + std::to_string(stats_.count_lag) + " skip " + std::to_string(stats_.skipped_match) + " persist " +
         std::to_string(stats_.disagree_persist) + " fallback " + std::to_string(stats_.fallback_hits) + " starts " + std::to_string(stats_.cd_starts) +
         " ends " + std::to_string(stats_.cd_ends) + " early " + std::to_string(stats_.early_ends) + " leads " + std::to_string(stats_.count_leads);
    return DiagSafe(s);
}

std::string HudCheck::Summary() const {
    int n[4]{};
    for (const HudCheckItem& i : items)
        ++n[static_cast<int>(i.state)];
    std::string s = "HUD " + std::to_string(n[0]) + " ok " + std::to_string(n[1]) + " fail " + std::to_string(n[2]) + " pending " + std::to_string(n[3]) + " manual";
    static const char* const kName[] = {"ok", "FAIL", "pending", "manual"};
    for (const HudCheckItem& i : items)
        s += " " + i.id + " " + kName[static_cast<int>(i.state)];
    return DiagSafe(s);
}

std::string HudCheck::Details() const {
    static const char* const kName[] = {"ok     ", "FAIL   ", "pending", "manual "};
    std::string s;
    for (const HudCheckItem& i : items) {
        s += kName[static_cast<int>(i.state)];
        s += ' ' + i.id;
        if (!i.detail.empty())
            s += ": " + i.detail;
        s += '\n';
    }
    return s;
}

HudCheck Hud::Check() const {
    HudCheck c;
    auto add = [&](const char* id, CheckState st, std::string detail) { c.items.push_back({id, st, std::move(detail)}); };
    const bool have_pawn = pawn_ != 0;
    // 0. every named field found by name and equal to the static offset
    add("offsets_by_name", off_.resolved && off_.Mismatches() == 0 && off_.BadTypes() == 0 ? CheckState::Ok : off_.resolved ? CheckState::Fail : CheckState::Pending,
        off_.Describe());
    // 1 (live item 1). The ASC the cooldown effects sit on is pawn+AbilitySystem: its container and the world clock must read
    add("asc_is_pawn_asc", !have_pawn ? CheckState::Pending : walk_ever_ok_ ? CheckState::Ok : stats_.walk_fail > 0 ? CheckState::Fail : CheckState::Pending,
        std::string("asc ") + (st_.asc ? "found" : "none") + ", walks " + std::to_string(stats_.walks) + ", failed " + std::to_string(stats_.walk_fail) +
            ", seen effects " + std::to_string(stats_.effects_seen) + ". The effects of the HUD sit on this ASC only if a cooldown shows up in the walk");
    int slots = 0, by_tag = 0;
    for (int i = 0; i < kSlotCount; ++i) {
        slots += st_.slot[i] != 0;
        by_tag += st_.slot[i] != 0 && st_.by_tag[i];
    }
    add("slots_found", !have_pawn ? CheckState::Pending : slots == kSlotCount ? CheckState::Ok : resolve_attempts_ >= 2 ? CheckState::Fail : CheckState::Pending,
        std::to_string(slots) + " of 4 item slots, " + std::to_string(by_tag) + " by provider tag, name mismatches " + std::to_string(stats_.slot_name_mismatch) +
            ", slot type mismatches " + std::to_string(stats_.slot_type_mismatch));
    // 2 (live item 2). Which of the three tag arrays carries the cooldown tag: seen only while a cooldown runs
    u8 any = 0;
    for (const u8 m : arrays_)
        any = static_cast<u8>(any | m);
    std::string which;
    for (int t = 0; t < kSlotCount; ++t)
        which += std::string(t ? ", " : "") + kSlotRows[t].key + " " + std::to_string(arrays_[t]);
    add("tag_array", any ? CheckState::Ok : CheckState::Pending,
        any ? "bit0 Def+0x2b8, bit1 Def+0x318, bit2 spec+0x178 per slot: " + which : "use an artifact or the potion once, then read this again");
    add("tag_array_fallback", fallback_ever_ ? CheckState::Fail : any ? CheckState::Ok : CheckState::Pending,
        fallback_ever_ ? "a cooldown tag was found only in a Def array (" + std::to_string(stats_.fallback_hits) + " times): the confirmed array spec+0x178 did not carry it"
                       : "the confirmed array spec+0x178 carried every tag seen");
    add("tag_count", count_ever_disagree_ ? CheckState::Fail : count_ever_ok_ ? CheckState::Ok : CheckState::Pending,
        "tag-count array " + std::string(count_ever_ok_ ? "readable" : "not read yet") + ", disagreements with the effect walk " + std::to_string(stats_.disagree));
    add("usable_widget", widget_too_small_ || stats_.usable_bad > 0 ? CheckState::Fail : stats_.usable_reads > 0 ? CheckState::Ok : CheckState::Pending,
        DiagUsable() + ". Compare the greyed slots with the game while souls are short (one artifact greyed = not enough souls)");
    add("item_ids", stats_.id_notitem > 0 && stats_.id_reads == 0 ? CheckState::Fail : stats_.id_reads > stats_.id_none ? CheckState::Ok : CheckState::Pending,
        "reads " + std::to_string(stats_.id_reads) + ", name None " + std::to_string(stats_.id_none) + ", not an ItemInstance " + std::to_string(stats_.id_notitem));
    // 3 (live item 3). The emerald key
    add("emerald_key", emerald_ever_ok_ ? CheckState::Ok : !have_pawn ? CheckState::Pending : (emerald_status_ == "none" ? CheckState::Pending : CheckState::Fail),
        "status " + emerald_status_ + " (ok: key flag set and one entry matches; compare the number with the HUD)");
    // 4 (live item 4). ArrowItemSlot is among the owned components and Count tracks the HUD number: the second half is manual
    add("arrow_slot", !have_pawn ? CheckState::Pending : (st_.arrow && arrows_until_ ? CheckState::Manual : resolve_attempts_ >= 2 ? CheckState::Fail : CheckState::Pending),
        std::string(st_.arrow ? "slot found, Count " + std::to_string(arrows_) : std::string("slot not found")) + ", weak pointer " +
            (arrow_weak_ok_ ? "valid" : "not valid") + ". Compare Count with the HUD arrow number");
    // 5 (live item 5). XP to level: manual, the module cannot see the HUD
    add("xp_curve", CheckState::Manual, "500 XP must read level 2 and 1600 XP level 3 on the HUD; the curve itself is unit tested against xp.py");
    return c;
}

std::string PrettyIdentifier(std::string_view raw, std::size_t max_len) {
    // 0 separator, 1 upper, 2 lower, 3 digit; every other byte (control, NUL, non-ASCII) is a separator
    auto kind = [](char c) { return (c >= 'A' && c <= 'Z') ? 1 : (c >= 'a' && c <= 'z') ? 2 : (c >= '0' && c <= '9') ? 3 : 0; };
    constexpr std::size_t kMaxInput = 256;
    if (raw.size() > kMaxInput)
        raw = raw.substr(0, kMaxInput);
    bool any_lower = false;
    for (const char c : raw)
        any_lower = any_lower || kind(c) == 2;
    std::vector<std::string> words;
    std::string cur;
    auto flush = [&]() {
        if (!cur.empty())
            words.push_back(std::move(cur));
        cur.clear();
    };
    for (const char c : raw) {
        const int k = kind(c);
        if (k == 0) {
            flush();
            continue;
        }
        if (!cur.empty()) {
            const int pk = kind(cur.back());
            if (pk == 2 && k == 1) {
                flush(); // fooBar
            } else if ((pk != 3 && k == 3) || (pk == 3 && k != 3)) {
                flush(); // letter <-> digit
            } else if (pk == 1 && k == 2 && cur.size() >= 2 && kind(cur[cur.size() - 2]) == 1) {
                const char last = cur.back(); // HTMLParser: the last capital belongs to the next word
                cur.pop_back();
                flush();
                cur.push_back(last);
            }
        }
        cur.push_back(c);
    }
    flush();
    std::string out;
    for (std::string w : words) {
        bool has_lower = false;
        for (const char c : w)
            has_lower = has_lower || kind(c) == 2;
        const bool acronym = any_lower && !has_lower && w.size() >= 2 && kind(w[0]) == 1; // a run of capitals inside a mixed-case id
        if (!acronym)
            for (std::size_t i = 0; i < w.size(); ++i)
                if (kind(w[i]) != 3)
                    w[i] = static_cast<char>(i == 0 ? (w[i] >= 'a' && w[i] <= 'z' ? w[i] - 32 : w[i]) : (w[i] >= 'A' && w[i] <= 'Z' ? w[i] + 32 : w[i]));
        if (out.empty()) {
            out = w.substr(0, max_len); // a single word longer than the limit is cut hard
        } else if (out.size() + 1 + w.size() <= max_len) {
            out += ' ';
            out += w;
        } else {
            break;
        }
    }
    return out;
}

} // namespace McdUe
