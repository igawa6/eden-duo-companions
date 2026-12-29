// UE 4.22 reflection reader for Minecraft Dungeons 1.17.0.0. See mcd_ue.h.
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
// UE FNames compare case-insensitively.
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
    // the static analysis, facts without a UProperty; D = verified statically, I = inferred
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
    {"Static.SlotBlockedByte", Static::SlotBlockedByte, 'D'},
    {"Static.InstItemKey", Static::InstItemKey, 'D'},
    {"Static.TogglableOn", Static::TogglableOn, 'D'},
    {"Static.ArrowCraftBusy", Static::ArrowCraftBusy, 'D'},
    {"Static.ArrowCraftWeak", Static::ArrowCraftWeak, 'D'},
    {"Static.BeeBusyByte", Static::BeeBusyByte, 'D'},
    {"Static.FishHookPtr", Static::FishHookPtr, 'D'},
    {"Static.ItemDefRegistry", Static::ItemDefRegistry, 'I'},
    {"Static.ItemDefCost", Static::ItemDefCost, 'D'},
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

// one call, no is_mapped first. The host's read_memory checks the range itself and answers false for what it cannot read (the Peanuts host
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
    if (fast_walk_ && fw_count_ > 0 && NowUs() - fw_count_t_ < 50000)
        return fw_count_;
    s32 n = 0;
    if (!Attached() || !Get(roots_.object_array + Off::ObjNum, n) || n <= 0 || n > kMaxObjects)
        return 0;
    if (fast_walk_) {
        fw_count_ = n;
        fw_count_t_ = NowUs();
    }
    return n;
}

u64 Reflection::ItemAddress(s32 index) {
    if (index < 0)
        return 0;
    const u32 ci = static_cast<u32>(index) >> Off::ObjChunkShift;
    u64 chunk = 0;
    if (fast_walk_ && ci < 64 && fw_chunks_[ci] && NowUs() - fw_chunk_t_ < 1000000) {
        chunk = fw_chunks_[ci];
    } else {
        u64 table = 0;
        if (!ReadPtr(roots_.object_array + Off::ObjTable, table) || !table || !ReadPtr(table + 8ull * ci, chunk) || !chunk)
            return 0;
        if (fast_walk_ && ci < 64) {
            if (NowUs() - fw_chunk_t_ >= 1000000) {
                for (u64& c : fw_chunks_)
                    c = 0;
                fw_chunk_t_ = NowUs();
            }
            fw_chunks_[ci] = chunk;
        }
    }
    return chunk + Off::ItemSize * (static_cast<u32>(index) & Off::ObjChunkMask);
}

u64 Reflection::Object(s32 index) {
    const s32 n = ObjectCount();
    if (index < 0 || index >= n)
        return 0;
    u64 object = 0;
    const u64 item = ItemAddress(index);
    if (!item || !ReadPtr(item, object))
        return 0;
    return object;
}

bool Reflection::ReadHeader(u64 object, ObjectHeader& out) {
    out = {};
    if (!PlausiblePtr(object))
        return false;
    if (fast_walk_ && hdr_win_off_ == 0 && !in_win_read_) { // a window read serves the neighbours of the objects a selection step walks
        in_win_read_ = true;
        const bool ok = ReadHeaderWin(object, false, out);
        in_win_read_ = false;
        return ok;
    }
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

static inline void ParseHeader(const u8* b, ObjectHeader& out) {
    out.flags = Le32(b + Off::ObjFlags);
    out.index = static_cast<s32>(Le32(b + Off::ObjIndex));
    out.cls = Le64(b + Off::ObjClass);
    out.name_index = Le32(b + Off::ObjName);
    out.name_number = Le32(b + Off::ObjName + 4);
    out.outer = Le64(b + Off::ObjOuter);
}

bool Reflection::ReadHeaderWin(u64 object, bool down, ObjectHeader& out) {
    out = {};
    if (!PlausiblePtr(object))
        return false;
    constexpr std::size_t kWin = 8192;
    if (hdr_win_off_ > 0) { // the last windows served almost nothing (the objects are not allocated next to each other): single reads for a while, then try windows again
        --hdr_win_off_;
        const bool was = fast_walk_;
        fast_walk_ = false;
        const bool ok = ReadHeader(object, out);
        fast_walk_ = was;
        return ok;
    }
    if (!hdr_win_.empty() && object >= hdr_win_base_ && object + Off::ObjSize <= hdr_win_base_ + hdr_win_.size()) {
        ParseHeader(&hdr_win_[static_cast<std::size_t>(object - hdr_win_base_)], out);
        ++hdr_win_served_;
        ++stats_.hdr_win_hits;
        return true;
    }
    // a new window: [object, object + kWin) going up, [object + 0x28 - kWin, object + 0x28) going down; on a failed read only the object's own page part
    for (int attempt = 0; attempt < 2; ++attempt) {
        u64 lo, hi;
        if (down) {
            hi = object + Off::ObjSize;
            lo = attempt == 0 ? (hi > kWin ? hi - kWin : object) : (object & ~0xFFFull);
        } else {
            lo = object;
            hi = attempt == 0 ? object + kWin : std::max<u64>((object | 0xFFFull) + 1, object + Off::ObjSize);
        }
        if (hi - lo < Off::ObjSize || hi - lo > kWin + 0x1000)
            continue;
        std::vector<u8> buf(static_cast<std::size_t>(hi - lo));
        if (Read(lo, buf.data(), buf.size())) {
            hdr_win_poor_ = !hdr_win_.empty() && hdr_win_served_ < 3 ? hdr_win_poor_ + 1 : 0;
            if (hdr_win_poor_ >= 4) {
                hdr_win_poor_ = 0;
                hdr_win_off_ = 4096;
            }
            hdr_win_served_ = 1;
            hdr_win_base_ = lo;
            hdr_win_ = std::move(buf);
            ++stats_.hdr_win_reads;
            ParseHeader(&hdr_win_[static_cast<std::size_t>(object - lo)], out);
            return true;
        }
        ++stats_.hdr_win_fail;
    }
    hdr_win_.clear();
    const bool was = fast_walk_;
    fast_walk_ = false; // the plain read, not the window again
    const bool ok = ReadHeader(object, out);
    fast_walk_ = was;
    return ok;
}

std::string Reflection::ObjectName(u64 object) {
    ObjectHeader h;
    return ReadHeader(object, h) ? FName(h.name_index, h.name_number) : std::string{};
}

u64 Reflection::ClassOf(u64 object) {
    ObjectHeader h;
    return ReadHeader(object, h) && PlausiblePtr(h.cls) ? h.cls : 0;
}

bool Reflection::ObjectIdentity(u64 object, ObjectIdent& out) {
    out = ObjectIdent{};
    ObjectHeader h;
    if (!ReadHeader(object, h))
        return false;
    out.index = h.index;
    out.cls = h.cls;
    out.name_index = h.name_index;
    out.name_number = h.name_number;
    const u64 item = ItemAddress(h.index);
    s32 serial = 0;
    if (item && Read(item + 0x10, &serial, 4))
        out.serial = serial;
    return true;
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
    constexpr s32 kBatch = 64; // was 256; an item read that is thrown away at the budget costs 1.5 KB, not 6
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
            // the clock is read before EVERY object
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
    hdr_win_.clear(); // a window lives within one sweep call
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
                if (!ReadHeaderWin(object, false, h) || !PlausiblePtr(h.cls) || h.index != cursor + i)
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
    hdr_win_.clear();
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
                if (!ReadHeaderWin(object, true, h) || !PlausiblePtr(h.cls) || h.index != static_cast<s32>(first) + i)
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
            AddClassAlt(cname, cls); // the index holds another object under this name; this one is a candidate too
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
    // a fresh walk of every class object of the name. An earlier version stopped the walk at the property and still called the walk "complete": a stale "missing"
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
    const auto lc = classes_lc_.find(LowerCase(name)); // only when the exact name is not a class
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
    if (!found && ci_found) { // a name that differs only by case (an exact match, where there is one, wins)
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
    // "missing" is believed for 2 s, not for good. An earlier version cached it for the whole run: a class met while it was still being built has a short property
    // list, and the answer given then stood after the class was complete.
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
            result = ci; // case-insensitive; exact preferred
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
    // while the module walks the chain at the sample rate, an object that sits where it sat at the last check (same pointer, read again on every walk) is checked for its class again every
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
    // cross-checks (not part of the self-check)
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
// HUD values: level curve, cooldown arithmetic, slots, effects, arrows, emeralds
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

// ---- field table: every UProperty the static analysis names, resolved by name; `fixed` is the analysis offset (cross-check) -------------
namespace {
struct HudRow {
    HudField id;
    const char* cls;
    const char* prop;
    u32 fixed;
    const char* types; // accepted property classes, '|' separated
    bool optional = false; // a missing row does not make the offsets "unresolved" (only the feature that reads it is off)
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
    {F_AmmoSlot, "RangedAttackComponent", "AmmoSlot", 0x360, "WeakObjectProperty", true},
    {F_AmmoClass, "ArrowItemSlot", "AmmoCounterLiteContentWidgetClass", 0x268, "ClassProperty", true},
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
        if (row.optional && !r.by_name)
            continue; // not in this build: the special arrows are off, the log says so (ammo diag)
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
        } else if (!row.optional) {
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
        busy_until_[i] = 0; busy_logged_[i] = -1;
        usable_raw_[i] = 0;
    }
    sweeping_ = false;
    sweep_cursor_ = 0;
    sweep_lo_ = 0;
    next_sweep_ = 0;
    next_recheck_ = 0;
    cand_.clear();
    path_ctrl_ = 0; // the next PathStep starts a new world's path (PathWorldChange)
    path_delivered_ = false;
    path_fallback_ = false;
    widget_class_cache_.clear();
    path_classes_.clear(); // keyed by class address
    arrows_ = 0;
    arrows_until_ = 0;
    for (int i = 0; i < 3; ++i) {
        rb_inst_[i] = 0;
        rb_cost_[i] = -1;
        rb_streak_[i] = 0;
        rb_disagree_[i] = false;
        rb_last_[i] = -1;
    }
    rb_bow_until_ = 0;
    ammo_ = {};
    ammo_w_ = {-1, 0};
    ammo_obj_ = 0;
    ammo_check_ = 0;
    ammo_until_ = 0;
    ammo_last_obj_ = ~0ull;
    ammo_last_special_ = false;
    ammo_last_count_ = -2;
    arrow_weak_ok_ = false;
    arrow_known_ = false;
    emeralds_ = 0;
    emeralds_until_ = 0;
    emerald_status_ = "none";
    stats_.ack = 0;
}

void Hud::SetPawn(u64 pawn, u64 controller) {
    const u64 old_controller = controller_;
    controller_ = controller;
    if (pawn == pawn_) {
        if (old_controller && controller && old_controller != controller) { // another controller, the same pawn: the widgets belong to the old controller's HUD
            DropWidgets();
            world_t0_ = NowUs();
        }
        return;
    }
    Reset();
    pawn_ = pawn;
    pawn_t0_ = world_t0_ = pawn ? NowUs() : 0; // the hero's arrival: the time the path and the fallback rule count from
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

// the structure is found in stages, each ending on a clock check, so the roughly 160 components of a real pawn (about 4000 reads, the 17 to 27 ms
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
    ChooseNormalSlot();
    ammo_last_obj_ = ~0ull;
    ammo_w_ = {-1, 0};
    ammo_obj_ = 0;
    if (st_.ammo.size() > 1 || st_.ranged)
        AmmoLog("structure found");
    if (StructureComplete()) {
        next_resolve_ = UINT64_MAX;
        next_verify_ = sample_ + (period_ > 1 ? 360 : 120); // every 6 s at the sample rate (the module's chain walk sees a new pawn at once)
    } else {
        next_resolve_ = sample_ + (resolve_attempts_ < 10 ? 120 : 600);
    }
}

void Hud::ResolveComponent(u64 c) {
    if (!ue_.VerifyObject(c))
        return;
    if (!st_.ranged && off_.f[F_AmmoSlot].by_name && ue_.InstanceIsA(c, "RangedAttackComponent")) { // the component whose AmmoSlot is the game's current ammunition
        st_.ranged = c;
        return;
    }
    if (!ue_.InstanceIsA(c, "ItemSlot"))
        return;
    if (ue_.InstanceIsA(c, "ArrowItemSlot")) {
        if (!st_.arrow)
            st_.arrow = c;
        AmmoRecOf(c, true);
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
    for (const u64 o : {st_.asc, st_.xp, st_.lazy, st_.equip, st_.arrow, st_.ranged})
        ok = ok && (o == 0 || ue_.VerifyObject(o));
    for (int i = 0; i < kSlotCount; ++i)
        ok = ok && (st_.slot[i] == 0 || ue_.VerifyObject(st_.slot[i]));
    for (const u64 p : st_.spawned)
        ok = ok && ue_.VerifyObject(p);
    if (ok) {
        next_verify_ = sample_ + (period_ > 1 ? 360 : 120); // every 6 s at the sample rate (the module's chain walk sees a new pawn at once)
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
    // the effect walk (cooldowns, potion) is due before the widget pass is allowed to take the tick: the pass keeps its 800 us out of what is left after the walk's reserve, so a pass
    // over the object array no longer starves it. The walk then runs whatever the clock says (it ran in every non-sweep tick before).
    const bool walk_due = heavy_ok && !resolving_ && sample >= next_walk_;
    HudHead(sample, heavy_ok, t_end, walk_due ? t_end - kWalkReserveUs - kWalkMarginUs : t_end);
    const bool light = sample >= next_light_;
    const bool heavy = walk_due && !resolving_;
    if (light)
        next_light_ = sample + kWalkEvery;
    if (heavy)
        next_walk_ = sample + kWalkEvery;
    if (light || heavy)
        SlowStep(light, heavy);
    // the emerald count has its own step, not behind the heavy part's time reserve. While the HUD looks for the hotbar widgets (the dock page is shown and a widget is missing: a pass over
    // the whole object array, about 20 s on the device) the widget pass uses the tick's budget, the heavy part never got its reserve, and the count expired: the dock's emerald tile showed
    // a dash in runs 15, 18c and 19b while the diagnostics page (no widget pass) read it. It is a handful of reads.
    if (!resolving_ && sample >= next_emerald_) {
        next_emerald_ = sample + kWalkEvery;
        ReadEmeralds();
    }
}

// The structure, arrows and widget part of a tick (what Tick does before the slow reads); the same code for a whole tick and for part 0 of a paced pass.
void Hud::HudHead(u64 sample, bool heavy_ok, s64 t_end, s64 widget_end) {
    if (widget_end == 0)
        widget_end = t_end;
    PathStep(); // the hotbar widgets by the direct path (a few reads), before the pass over the object array is even considered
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
    if (heavy_ok && !resolving_ && NowUs() + kWidgetReserveUs < widget_end)
        WidgetStep(widget_end); // every granted sample: a pass over the object array is spread over many samples
    else if (want_widgets_ && WidgetSweepWanted() && (sweeping_ || (SweepAllowed() && sample >= next_sweep_)))
        ++(!heavy_ok ? stats_.widget_skip_heavy : resolving_ ? stats_.widget_skip_resolving : stats_.widget_skip_budget); // due and not run: which of the three
    if (want_widgets_ && sample >= next_state_log_ && (widget_[0] == 0 || widget_[1] == 0 || widget_[2] == 0) && st_.slot[0] != 0) {
        // one line per 30 s while a hotbar widget is missing: what keeps the pass from running
        next_state_log_ = sample + 1800;
        Event(std::string("hotbar pass state: gate ") + gate_ + ", class " + (widget_cls_ ? "found" : widget_class_checked_ ? "missing" : "by name") + ", index " +
              (ue_.IndexDone() ? "primed" : "not primed") + (ue_.IndexCaughtUp() ? " caught up" : " behind by " + std::to_string(std::max<s32>(0, ue_.ObjectCount() - ue_.IndexCursor()))) +
              ", skipped heavy " + std::to_string(stats_.widget_skip_heavy) + " resolving " + std::to_string(stats_.widget_skip_resolving) + " budget " + std::to_string(stats_.widget_skip_budget) +
              ", visits " + std::to_string(stats_.widget_visits) + " (tail " + std::to_string(stats_.widget_tail_visits) + " in " + std::to_string(stats_.widget_tail_passes) + " looks), passes " + std::to_string(stats_.widget_sweeps) + ", candidates " + std::to_string(cand_.size()));
    }
}

// one part of a paced pass (the module gives each part its own tick). Part 0 the structure, arrows, widgets, the controller's pawn check, slot presence and item ids; 1 the hotbar widgets'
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
            if (st_.arrow && (!arrow_known_ || (++weak_n_ % 10) == 0)) // a diagnostic, every tenth pass; every pass until the count is known
                CheckArrowWeak();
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

bool Hud::SweepUrgent() const {
    return pawn_ && want_widgets_ && sweeping_ && WidgetSweepWanted() && (widget_[0] == 0 || widget_[1] == 0 || widget_[2] == 0);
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
    return want_widgets_ && WidgetSweepWanted() && (sweeping_ || (SweepAllowed() && sample >= next_sweep_)); // the pass waits for the path (see SweepAllowed)
}

// the game's GetCount returns Count only while the slot's weak pointer to its item is valid. after a level load the slot reads Count 0 for about 2 s (weak pointer not valid, then valid with 0)
// before the game fills in 53, and the page showed that 0. The count counts as known once the weak pointer has been valid for this pawn; until then Arrows() has nothing.
void Hud::CheckArrowWeak() {
    std::array<s32, 2> w{};
    arrow_weak_ok_ = ue_.Stable(st_.arrow + Static::ArrowWeakPtr, w) && w[0] >= 0 && w[1] != 0 && ue_.Object(w[0]) != 0;
    if (arrow_weak_ok_)
        arrow_known_ = true;
}

void Hud::ArrowStep() {
    s32 c = 0;
    if (st_.arrow && Usable(F_SlotCount) && ue_.Stable(st_.arrow + off_.f[F_SlotCount].value, c) && c >= 0 && c <= 100000) {
        arrows_ = c;
        arrows_until_ = sample_ + hold_scalar_;
    }
    AmmoStep();
}

// ---- Hud: the current ammo slot -------------------------------------------------------------------------------------
const char* AmmoKindName(int kind) {
    static const char* const k[AK_N] = {"normal", "fire", "lightning", "harpoon", "rocket", "conduit", "poison", "tnt", "torment", "trident", "void", "other"};
    return kind >= 0 && kind < AK_N ? k[kind] : "unknown";
}

// The counter widget classes the game's hexagon creates.
int AmmoKindOfWidget(std::string_view n) {
    struct Row {
        const char* part;
        int kind;
    };
    static const Row rows[] = {{"UMG_ArrowCounter_NormalLite", AK_Normal},    {"UMG_ArrowCounter_FireLite", AK_Fire},         {"UMG_ArrowCounter_LightningLite", AK_Lightning},
                               {"UMG_ArrowCounter_HarpoonLite", AK_Harpoon},  {"UMG_ArrowCounter_RocketLite", AK_Rocket},     {"UMG_ArrowCounter_ConduitLite", AK_Conduit},
                               {"UMG_ArrowCounter_PoisonArrowLite", AK_Poison}, {"UMG_ArrowCounter_TNTLite", AK_Tnt},         {"UMG_ArrowCounter_TormentLite", AK_Torment},
                               {"UMG_ArrowCounter_TridentLite", AK_Trident},  {"UMG_ArrowCounter_VoidArrowLite", AK_Void}};
    for (const Row& r : rows)
        if (n.rfind(r.part, 0) == 0)
            return r.kind;
    return n.rfind("UMG_ArrowCounter_", 0) == 0 ? static_cast<int>(AK_Other) : -1;
}

// The component variables of BP_PlayerCharacter (the names in the pawn blueprint's export table: BurningArrowSlot_GEN_VARIABLE and so on). The instance carries the variable's name, possibly with a
// numeric suffix. Only a cross-check of the widget class (and the fallback when the class is not readable).
int AmmoKindOfSlotName(std::string_view n) {
    struct Row {
        const char* name;
        int kind;
    };
    static const Row rows[] = {{"ArrowItemSlot", AK_Normal},   {"BurningArrowSlot", AK_Fire},  {"ThunderingArrowSlot", AK_Lightning}, {"HeavyHarpoonSlot", AK_Harpoon},
                               {"FireworksArrowSlot", AK_Rocket}, {"ConduitArrowSlot", AK_Conduit}, {"PoisonArrowSlot", AK_Poison},   {"TNTArrowSlot", AK_Tnt},
                               {"TormentProjectileSlot", AK_Torment}, {"TridentArrowSlot", AK_Trident}, {"VoidArrowSlot", AK_Void}};
    for (const Row& r : rows) {
        const std::string_view rn(r.name);
        if (n.rfind(rn, 0) == 0 && (n.size() == rn.size() || n[rn.size()] == '_' || (n[rn.size()] >= '0' && n[rn.size()] <= '9')))
            return r.kind;
    }
    return -1;
}

// The slot record of an ArrowItemSlot (name, counter widget class, kind). `create`: make it when the slot is not known yet (a component made after the structure was found).
Hud::Structure::AmmoRec* Hud::AmmoRecOf(u64 obj, bool create) {
    for (Structure::AmmoRec& r : st_.ammo)
        if (r.obj == obj)
            return &r;
    if (!create || st_.ammo.size() >= 24 || !Good(obj, "ArrowItemSlot"))
        return nullptr;
    Structure::AmmoRec r;
    r.obj = obj;
    r.name = DiagSafe(ue_.ObjectName(obj), 40);
    if (off_.f[F_AmmoClass].by_name && !off_.f[F_AmmoClass].bad_type) {
        u64 cls = 0;
        if (ue_.StablePtr(obj + off_.f[F_AmmoClass].value, cls) && cls && ue_.VerifyObject(cls))
            r.widget = DiagSafe(ue_.ObjectName(cls), 56);
    }
    r.kind = AmmoKindOfWidget(r.widget);
    const int by_name = AmmoKindOfSlotName(ue_.ObjectName(obj));
    if (r.kind < 0)
        r.kind = by_name >= 0 ? by_name : static_cast<int>(AK_Other);
    st_.ammo.push_back(std::move(r));
    return &st_.ammo.back();
}

// The normal arrow slot: the one whose counter is the normal one, else the one named ArrowItemSlot, else the first one found.
void Hud::ChooseNormalSlot() {
    u64 pick = 0;
    for (const Structure::AmmoRec& r : st_.ammo)
        if (!pick && r.kind == AK_Normal && (r.widget.empty() ? true : AmmoKindOfWidget(r.widget) == AK_Normal))
            pick = r.obj;
    if (pick)
        st_.arrow = pick;
}

// A weak pointer {index, serial} to the object: the object array's item must hold an object and the same serial, and the object must not be unreachable or pending kill.
u64 Hud::WeakObject(const std::array<s32, 2>& w) {
    if (w[0] < 0 || w[1] == 0 || w[0] >= ue_.ObjectCount())
        return 0;
    const u64 at = ue_.ItemAddress(w[0]);
    u8 item[Off::ItemSize + 8] = {};
    if (!at || !ue_.Read(at, item, Off::ItemSize))
        return 0;
    u64 obj = 0;
    u32 flags = 0, serial = 0;
    std::memcpy(&obj, item, 8);
    std::memcpy(&flags, item + 8, 4);
    std::memcpy(&serial, item + 0x10, 4);
    if (!obj || static_cast<s32>(serial) != w[1] || (flags & (Static::kItemUnreachable | Static::kItemPendingKill)) != 0)
        return 0;
    return obj;
}

// Every tick: one 8-byte read of RangedAttackComponent.AmmoSlot. While it names the same slot nothing else is read but that slot's Count (and only when it is not the normal one, whose Count ArrowStep
// has read already); a changed pointer is resolved and the slot classified once (its name and counter class are cached per slot).
void Hud::AmmoStep() {
    if (!st_.ranged || !off_.f[F_AmmoSlot].by_name || off_.f[F_AmmoSlot].bad_type || !st_.arrow)
        return;
    std::array<s32, 2> w{};
    if (!ue_.Get(st_.ranged + off_.f[F_AmmoSlot].value, w))
        return;
    u64 obj = 0;
    if (w[0] >= 0 && w[1] != 0) {
        if (w == ammo_w_ && ammo_obj_ && sample_ < ammo_check_) {
            obj = ammo_obj_;
        } else {
            obj = WeakObject(w);
            ammo_check_ = sample_ + (period_ > 1 ? 18 : 30); // the same object is looked at again now and then (a freed slot with the same pair)
        }
    }
    ammo_w_ = w;
    ammo_obj_ = obj;
    AmmoInfo a;
    a.normal = arrows_until_ != 0 && sample_ <= arrows_until_ && arrow_known_ ? arrows_ : -1;
    Structure::AmmoRec* rec = obj ? AmmoRecOf(obj, true) : nullptr;
    if (rec) {
        a.valid = true;
        a.slot = obj;
        a.kind = rec->kind;
        a.name = rec->name;
        a.widget = rec->widget;
        if (obj == st_.arrow) {
            a.count = arrows_;
        } else if (Usable(F_SlotCount)) {
            s32 c = 0;
            if (ue_.Stable(obj + off_.f[F_SlotCount].value, c) && c >= 0 && c <= 100000)
                a.count = c;
        }
        // special: a slot of its own kind with arrows in it (a quiver whose arrows are used up hands the counter back to the normal slot: 0 is not shown as a type)
        a.special = obj != st_.arrow && rec->kind != AK_Normal && a.count > 0;
    }
    if (a.valid)
        ammo_until_ = sample_ + hold_scalar_;
    else if (ammo_until_ != 0 && sample_ <= ammo_until_ && !(w[0] < 0 || w[1] == 0))
        a = ammo_; // an unreadable pointer for a moment: the last answer stands for the hold time
    ammo_ = a;
    if (obj != ammo_last_obj_ || a.special != ammo_last_special_ || (a.special && a.count != ammo_last_count_)) {
        ++ammo_changes_;
        AmmoLog("current slot");
        ammo_last_obj_ = obj;
        ammo_last_special_ = a.special;
        ammo_last_count_ = a.special ? a.count : -2;
        ammo_last_kind_ = a.kind;
    }
}

// One line per change (a limit of 120 lines, then one line saying so): the current slot, its kind and counter class, both counts, and every other arrow slot with its Count (the log-only probe of
// the candidates: what a quiver does to the slots, whichever of them the game makes current).
void Hud::AmmoLog(const char* why) {
    if (ammo_logs_ > 120)
        return;
    if (++ammo_logs_ > 120) {
        Event("ammo log capped at 120 lines");
        return;
    }
    std::string s = std::string("ammo ") + why + ": " + (ammo_.valid ? ammo_.name : std::string("none")) + " kind " + AmmoKindName(ammo_.kind) + " counter '" + ammo_.widget + "' count " +
                    std::to_string(ammo_.count) + " normal " + std::to_string(ammo_.normal) + (ammo_.special ? " SPECIAL" : "") + "; slots";
    for (const Structure::AmmoRec& r : st_.ammo) {
        s32 c = -1;
        if (Usable(F_SlotCount))
            ue_.Stable(r.obj + off_.f[F_SlotCount].value, c);
        s += " " + r.name + "=" + std::to_string(c) + (r.obj == st_.arrow ? "(normal)" : "");
    }
    Event(std::move(s));
}

Hud::AmmoInfo Hud::Ammo() const {
    if (!ammo_.valid || ammo_until_ == 0 || sample_ > ammo_until_)
        return AmmoInfo{};
    return ammo_;
}

std::string Hud::DiagAmmo() const {
    std::string s = !st_.ranged ? "no ranged component" : !off_.f[F_AmmoSlot].by_name ? "no AmmoSlot property" : "ok";
    s += " slots " + std::to_string(st_.ammo.size());
    if (ammo_.valid)
        s += std::string(" current ") + AmmoKindName(ammo_.kind) + (ammo_.special ? " special" : "");
    else
        s += " no current slot";
    s += " changes " + std::to_string(ammo_changes_ < 1000 ? ammo_changes_ : 1000);
    return DiagSafe(s, 120);
}

// The reads of every sixth sample. `light` ones are a few dozen reads (the pawn acknowledgement, which items the slots hold, their ids, the widgets'
// byte); `heavy` ones are the effect walk (up to 256 effects), the tag counts and the emerald vector. In the original order, so a sample that does
// both is what an earlier version did.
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
        if (st_.arrow && (period_ <= 1 || !arrow_known_ || (++weak_n_ % 10) == 0)) // the game's GetCount returns Count only while this weak pointer is valid
            CheckArrowWeak();
    }
}

void Hud::ReadPresence() {
    for (int i = 0; i < 3; ++i) {
        u64 p = 0;
        pres_ptr_ok_[i] = false;
        if (!st_.slot[i] || !Usable(F_SlotInstance) || !ue_.StablePtr(st_.slot[i] + off_.f[F_SlotInstance].value, p))
            continue;
        pres_ptr_[i] = p; // the item ids use the same pointer in the same tick, no second read of it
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
    // the tag counts are read first. While the module reads at the sample rate (period_ > 1) and the count says that nothing cools (and no cooldown is shown), the effects are
    // not read in two of three passes: a cooldown that starts shows in the count at the same time as the effect or earlier, and the third pass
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
        // the effects are read in groups of up to 16, twice per group (one read each of about 12 KB), not twice per effect: the cost of a read is about the same for 700 bytes and for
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
            // what an effect's tag arrays say about the four slot tags does not change while the effect lives, and reading them was 12 reads per effect. At the sample rate the answer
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
        clock_running_ = last_walk_now_ < 0.0f || walk_now > last_walk_now_ + 0.001f; // the game clock stood still since the last walk: a pause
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
    // the class is looked up whenever it is not known yet, and the pass does not wait for it: the pass tests every object's class by NAME up the Super
    // chain (widget_class_cache_), so a class the index does not hold (yet) costs nothing; it is learned from the first instance the pass meets
    // (LearnClassChain), and the size check follows. An earlier version waited for IndexDone() here, which it made false again with every tail step of a growing array.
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
        if (!SweepAllowed()) { // the direct path looks for the widgets first; the pass is its fallback (and its comparison, in the log-only variants)
            gate_ = "waiting for the path";
            return;
        }
        if (widget_[0] != 0 && widget_[1] != 0 && widget_[2] != 0)
            sweep_t0_ = 0;
        if (!want_widgets_ || sample_ < next_sweep_) {
            gate_ = !want_widgets_ ? "page is not the dock" : "next pass later";
            if (want_widgets_)
                TailStep(t_end);
            return;
        }
        sweeping_ = true;
        sweep_started_ = true;
        if (sweep_t0_ == 0)
            sweep_t0_ = NowUs();
        found_logged_ = false;
        gate_ = "pass running";
        // from BOTH ends of the object array. one device run (580k entries, about half of them empty): the three live widgets were met only at the very end of a
        // pass from the newest object down, twice (a new object takes a freed low index, so "newest first" is not a position: UE reuses indices), and a pass
        // took 25 s. From the two ends a widget at either end is met in the first seconds; a widget in the middle costs the same as before.
        sweep_cursor_ = ue_.ObjectCount() - 1;
        pass_count_ = ue_.ObjectCount(); // what the tail step looks at later: the objects above this count
        sweep_start_count_ = pass_count_;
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
    sweep_end_us_ = NowUs(); // what the pass found, kept for the comparison with the path (hudpath line)
    for (int i = 0; i < 3; ++i)
        sweep_final_[i] = sweep_map_[i];
    sweep_final_set_ = true;
    if (path_delivered_ && PathHeld()) { // the path named the widgets already: the pass only compared; the path's widgets stay
        next_sweep_ = UINT64_MAX / 2;
        PathCompare(false);
        return;
    }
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
                // where it sat in the object array, so the next run can tell a low, a middle and a high index apart
                ObjectHeader h;
                const std::string at = ue_.ReadHeader(w, h) ? ", array index " + std::to_string(h.index) + " of " + std::to_string(ue_.ObjectCount()) : std::string{};
                Event(std::string(kSlotRows[i].key) + " hotbar widget found" + at + ", " + std::to_string(stats_.widget_visits) + " visits, " + std::to_string(stats_.widget_sweeps) + " passes done");
            }
            widget_[i] = w;
            usable_until_[i] = 0;
            busy_until_[i] = 0;
        }
    }
    // how long the three hotbar widgets took (the dock hider starts from them): the line the one device run questions ask for. "how" is what found them: the pass over the object array (cursor positions
    // say where), the instances an earlier pass had seen (matched again without a pass), or the tail step. The indices are logged to learn where the widgets sit next to the objects we hold.
    bool all = true;
    for (int i = 0; i < 3; ++i)
        all = all && (st_.slot[i] == 0 || widget_[i] != 0);
    if (all && !found_logged_ && (widget_[0] || widget_[1] || widget_[2])) {
        found_logged_ = true;
        const double ms = sweep_t0_ ? static_cast<double>(NowUs() - sweep_t0_) / 1000.0 : 0.0;
        sweep_t0_ = 0;
        const std::string how = path_adopting_ ? "path" : sweeping_ ? "full sweep" : tail_active_ ? "tail step" : "candidates matched again";
        ObjectHeader h;
        std::string idx;
        for (int i = 0; i < 3; ++i)
            idx += (i ? " " : "") + std::string(ue_.ReadHeader(widget_[i], h) ? std::to_string(h.index) : "-");
        const std::string pos = " (" + how + "; " + std::to_string(stats_.widget_visits) + " visits, top cursor " + std::to_string(sweep_cursor_) + " of " + std::to_string(sweep_start_count_) + ", bottom cursor " + std::to_string(sweep_lo_) +
                                "; header windows " + std::to_string(ue_.stats().hdr_win_hits) + " served by " + std::to_string(ue_.stats().hdr_win_reads) + " reads, " + std::to_string(ue_.stats().hdr_win_fail) + " failed; widget indices " + idx + ")";
        char b[64];
        std::snprintf(b, sizeof b, "hide: widgets found in %.0f ms", ms);
        Event(std::string(b) + pos);
    }
}

// The widget instances a pass has seen, matched to the slots again without a pass: a widget that was not bound to its slot when the pass met it (or whose slot
// object the HUD reader found later) is picked up here, at the cost of a few reads every 30 samples.
void Hud::RecheckCandidates() {
    if (sample_ < next_recheck_ || cand_.empty())
        return;
    next_recheck_ = sample_ + (sweeping_ ? 12 : period_ > 1 ? 90 : 30); // every 1.5 s at the sample rate; every 12 ticks while the pass runs (a few reads: a widget the pass met before its slot was known is matched at once)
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

// ---- Hud: the direct path to the hotbar widgets ----------------------------------------------------------------------
// the static analysis: controller.SharedUI -> SharedUI.PlayerHUD -> PlayerHUD.UMG_Hotbar_Solo / P1..P4 / XCloud -> hotbar.PermanentItemSlotsLite -> PermanentItem1Lite / 2Lite / 3Lite.
// Every step is by property name; the offset is read from the live object's own class (cached per class pointer: the classes are the same in every level). The chain is null for a while after a
// world change and the HUD setup sets controller.HudSetupDone when it is done, so nothing is read below the controller before that. the pass over the object array needed 15 to 37 s
// after every level change; the path is 2 reads a tick while the chain is null and about 15 once it is complete, then 5 reads a second to keep watch.
namespace {
constexpr const char* kPathHotbars[6] = {"UMG_Hotbar_Solo", "UMG_Hotbar_P1", "UMG_Hotbar_P2", "UMG_Hotbar_P3", "UMG_Hotbar_P4", "UMG_Hotbar_XCloud"};
constexpr const char* kPathItems[3] = {"PermanentItem1Lite", "PermanentItem2Lite", "PermanentItem3Lite"};
std::string PathHex(u64 v) {
    char b[24];
    std::snprintf(b, sizeof b, "0x%llX", static_cast<unsigned long long>(v));
    return b;
}
} // namespace

// The properties of one class that the path asks for, found in ONE walk of its property chain (own class first: the walk stops when every name was met exactly). At most one walk a tick (a class
// with a long chain costs hundreds of reads); an answer that lacks a name is believed for 2 s, then the class is walked again (a class met while it was still being built has a short list).
const Hud::PathClassInfo* Hud::PathClass(u64 cls, std::initializer_list<const char*> names) {
    path_find_cls_ = cls;
    const auto it = path_classes_.find(cls);
    if (it != path_classes_.end()) {
        bool all = true;
        for (const char* n : names)
            all = all && it->second.found.count(n) != 0;
        // an answer from a walk that did not finish (a read failed: an object that is being torn down) is believed for 0.3 s only
        if (all || NowUs() - it->second.learned_us < (it->second.complete ? 2000000 : 300000))
            return &it->second;
    }
    if (path_learn_tick_ == sample_)
        return nullptr; // pending: one walk a tick
    path_learn_tick_ = sample_;
    ++path_stats_.learns;
    PathClassInfo ci;
    ci.learned_us = NowUs();
    std::map<std::string, PropInfo> loose;
    std::size_t exact = 0;
    ci.complete = ue_.WalkProperties(cls, true, [&](const PropInfo& p) {
        for (const char* n : names) {
            if (p.name == n) {
                if (ci.found.emplace(n, p).second)
                    ++exact;
            } else if (EqualsNoCase(p.name, n)) {
                loose.emplace(n, p);
            }
        }
        return exact < names.size();
    });
    for (const auto& kv : loose)
        ci.found.emplace(kv.first, kv.second); // a name that differs only by case (an exact match wins)
    path_classes_[cls] = std::move(ci);
    return &path_classes_[cls];
}

const PropInfo* Hud::PathFind(const PathClassInfo* ci, const char* name, const char* type) {
    const auto it = ci ? ci->found.find(name) : std::map<std::string, PropInfo>::const_iterator{};
    if (!ci || it == ci->found.end() || it->second.type != type) {
        path_missing_ = true; // a property name (or its type) is not what the path expects in the live class: the fallback pass starts when it stays so (PathStep)
        path_missing_what_ = std::string("property ") + name + " (" + type + ") not in class '" + McdUe::DiagSafe(path_find_cls_ ? ue_.ObjectName(path_find_cls_) : std::string(), 50) + "' (" +
                             (!ci ? "no answer" : ci->complete ? "walk complete, " + std::to_string(ci->found.size()) + " of the names met" : "walk incomplete, " + std::to_string(ci->found.size()) + " of the names met") + ")";
        return nullptr;
    }
    return &it->second;
}

bool Hud::PathClassIs(u64 cls, int id, const char* name) {
    const auto key = std::make_pair(cls, id);
    const auto it = path_cls_ok_.find(key);
    if (it != path_cls_ok_.end())
        return it->second;
    const bool ok = ue_.ClassIsA(cls, name);
    path_cls_ok_[key] = ok;
    return ok;
}

// The whole chain, from the live controller. views: every hotbar of the PlayerHUD that has a PermanentItemSlotsLite, the one whose PlayerController is ours first. trace: how far the walk got
// (for the probe line). False: not complete (a null step, still pending, a refused class, a missing property); nothing is stored in that case.
bool Hud::PathResolve(PathView& tr, std::vector<PathView>& views) {
    views.clear();
    tr = PathView{};
    tr.ctrl = controller_;
    if (!controller_ || !PlausiblePtr(controller_)) {
        path_missing_ = true;
        path_missing_what_ = "no controller";
        return false;
    }
    const u64 cc = ue_.ClassOf(controller_);
    if (!cc)
        return false;
    const PathClassInfo* ci = PathClass(cc, {"SharedUI", "HudSetupDone"});
    if (!ci)
        return false;
    const PropInfo* ps = PathFind(ci, "SharedUI", "ObjectProperty");
    if (!ps)
        return false;
    tr.off_shared = ps->offset;
    if (const PropInfo* pd = PathFind(ci, "HudSetupDone", "BoolProperty")) {
        const auto b = ue_.ReadBoolProp(controller_, *pd);
        tr.setup = b ? (*b ? 1 : 0) : -1;
    }
    if (tr.setup == 0)
        return false; // the game has not finished the HUD setup (the chain below is null or half built)
    if (!ue_.ReadPtr(controller_ + ps->offset, tr.shared) || !tr.shared)
        return false;
    const u64 sc = ue_.ClassOf(tr.shared);
    if (!sc)
        return false;
    if (!PathClassIs(sc, 1, "BP_PlayerControllerSharedUI_C")) {
        ++path_stats_.rejected;
        return false;
    }
    ci = PathClass(sc, {"PlayerHUD"});
    const PropInfo* pp = ci ? PathFind(ci, "PlayerHUD", "ObjectProperty") : nullptr;
    if (!pp)
        return false;
    tr.off_phud = pp->offset;
    if (!ue_.ReadPtr(tr.shared + pp->offset, tr.phud) || !tr.phud)
        return false;
    const u64 hc = ue_.ClassOf(tr.phud);
    if (!hc)
        return false;
    if (!PathClassIs(hc, 2, "UMG_PlayerHUD_C")) {
        ++path_stats_.rejected;
        return false;
    }
    ci = PathClass(hc, {kPathHotbars[0], kPathHotbars[1], kPathHotbars[2], kPathHotbars[3], kPathHotbars[4], kPathHotbars[5]});
    if (!ci)
        return false;
    u32 hoff[6] = {};
    bool hhave[6] = {};
    u32 lo = ~0u, hi = 0;
    int present = 0;
    for (int k = 0; k < 6; ++k) {
        const auto it = ci->found.find(kPathHotbars[k]);
        if (it == ci->found.end() || it->second.type != "ObjectProperty")
            continue;
        hoff[k] = it->second.offset;
        hhave[k] = true;
        ++present;
        lo = std::min(lo, hoff[k]);
        hi = std::max(hi, hoff[k] + 8);
    }
    if (present == 0) {
        path_missing_ = true;
        path_missing_what_ = "no hotbar property in class '" + McdUe::DiagSafe(ue_.ObjectName(hc), 50) + "'";
        return false;
    }
    u64 hb[6] = {};
    if (hi - lo <= 1024) { // the six pointers sit close together: one read
        u8 buf[1024];
        if (!ue_.Read(tr.phud + lo, buf, hi - lo))
            return false;
        for (int k = 0; k < 6; ++k) {
            u64 v = 0;
            if (hhave[k]) {
                std::memcpy(&v, buf + (hoff[k] - lo), 8);
                hb[k] = PlausiblePtr(v) ? v : 0;
            }
        }
    } else {
        for (int k = 0; k < 6; ++k)
            if (hhave[k] && !ue_.ReadPtr(tr.phud + hoff[k], hb[k]))
                hb[k] = 0;
    }
    int cands = 0;
    for (const u64 p : hb)
        cands += p != 0;
    if (cands == 0)
        return false;
    std::vector<PathView> mine, other;
    for (int k = 0; k < 6; ++k) {
        if (!hb[k])
            continue;
        PathView v = tr;
        v.hotbar = hb[k];
        v.hotbar_ix = k;
        v.hotbar_name = kPathHotbars[k];
        v.off_hotbar = hoff[k];
        const u64 xc = ue_.ClassOf(v.hotbar);
        if (!xc)
            continue;
        if (!PathClassIs(xc, 3, "UMG_Hotbar2_C")) {
            ++path_stats_.rejected;
            continue;
        }
        const PathClassInfo* cx = PathClass(xc, {"PlayerController", "PermanentItemSlotsLite"});
        if (!cx)
            return false; // pending: next tick
        const PropInfo* psl = PathFind(cx, "PermanentItemSlotsLite", "ObjectProperty");
        if (!psl)
            continue;
        v.off_slots = psl->offset;
        const auto pcp = cx->found.find("PlayerController");
        if (cands > 1 && pcp != cx->found.end() && pcp->second.type == "ObjectProperty")
            ue_.ReadPtr(v.hotbar + pcp->second.offset, v.pc);
        if (!ue_.ReadPtr(v.hotbar + psl->offset, v.slots) || !v.slots)
            continue;
        const u64 sc2 = ue_.ClassOf(v.slots);
        if (!sc2)
            continue;
        if (!PathClassIs(sc2, 4, "UMG_HotbarPermanentItemsLite_C")) {
            ++path_stats_.rejected;
            continue;
        }
        const PathClassInfo* cs = PathClass(sc2, {kPathItems[0], kPathItems[1], kPathItems[2]});
        if (!cs)
            return false;
        u32 ilo = ~0u, ihi = 0;
        bool good = true;
        for (int i = 0; i < 3; ++i) {
            const auto it = cs->found.find(kPathItems[i]);
            if (it == cs->found.end() || it->second.type != "ObjectProperty") {
                path_missing_ = true;
                good = false;
                break;
            }
            v.off_item[i] = it->second.offset;
            ilo = std::min(ilo, v.off_item[i]);
            ihi = std::max(ihi, v.off_item[i] + 8);
        }
        if (!good)
            continue;
        if (ihi - ilo <= 1024) {
            u8 buf[1024];
            if (!ue_.Read(v.slots + ilo, buf, ihi - ilo))
                continue;
            for (int i = 0; i < 3; ++i) {
                u64 w = 0;
                std::memcpy(&w, buf + (v.off_item[i] - ilo), 8);
                v.item[i] = PlausiblePtr(w) ? w : 0;
            }
        } else {
            for (int i = 0; i < 3; ++i)
                ue_.ReadPtr(v.slots + v.off_item[i], v.item[i]);
        }
        (v.pc == controller_ && v.pc != 0 ? mine : other).push_back(v);
    }
    views = std::move(mine);
    for (PathView& v : other)
        views.push_back(std::move(v));
    if (!views.empty())
        tr = views.front();
    return !views.empty();
}

// While held: the five pointers of the chain again (controller.SharedUI, .PlayerHUD, .hotbar, .PermanentItemSlotsLite and the three items in one read). True when all are as they were.
bool Hud::PathRecheck() {
    const PathView& v = path_view_;
    u64 shared = 0, phud = 0, hotbar = 0, slots = 0;
    if (!ue_.ReadPtr(controller_ + v.off_shared, shared) || shared != v.shared || !ue_.ReadPtr(shared + v.off_phud, phud) || phud != v.phud || !ue_.ReadPtr(phud + v.off_hotbar, hotbar) || hotbar != v.hotbar ||
        !ue_.ReadPtr(hotbar + v.off_slots, slots) || slots != v.slots)
        return false;
    u32 lo = ~0u, hi = 0;
    for (int i = 0; i < 3; ++i) {
        lo = std::min(lo, v.off_item[i]);
        hi = std::max(hi, v.off_item[i] + 8);
    }
    if (hi - lo > 1024)
        return false;
    u8 buf[1024];
    if (!ue_.Read(slots + lo, buf, hi - lo))
        return false;
    for (int i = 0; i < 3; ++i) {
        u64 w = 0;
        std::memcpy(&w, buf + (v.off_item[i] - lo), 8);
        if (w != v.item[i])
            return false;
    }
    return true;
}

bool Hud::AllHeld() const {
    bool any = false;
    for (int i = 0; i < 3; ++i) {
        if (st_.slot[i] == 0)
            continue;
        any = true;
        if (widget_[i] == 0)
            return false;
    }
    return any;
}

bool Hud::PathHeld() const {
    if (!path_delivered_)
        return false;
    bool any = false;
    for (int i = 0; i < 3; ++i) {
        if (st_.slot[i] == 0)
            continue;
        any = true;
        if (widget_[i] == 0 || widget_[i] != path_map_[i])
            return false;
    }
    return any;
}

void Hud::DropWidgets() {
    for (int i = 0; i < 3; ++i) {
        widget_[i] = 0;
        usable_[i] = false;
        usable_until_[i] = 0;
        busy_until_[i] = 0; busy_logged_[i] = -1;
        usable_raw_[i] = 0;
        path_map_[i] = path_checked_[i] = 0;
    }
    path_delivered_ = false;
    sweeping_ = false;
    next_sweep_ = 0;
    cand_.clear();
}

// The same live-object checks the pass makes of an instance (WidgetVisit), before a widget the path named is handed on: a registered object, not being destroyed, not unreachable, of the hotbar slot widget class.
bool Hud::PathWidgetOk(u64 w, int slot) {
    if (path_checked_[slot] == w)
        return true;
    ObjectHeader h;
    if (!ue_.VerifyObject(w) || !ue_.ReadHeader(w, h) || (h.flags & (Static::kObjClassDefault | Static::kObjBeginDestroyed | Static::kObjFinishDestroyed)) != 0)
        return false;
    u32 item_flags = 0;
    const u64 ia = ue_.ItemAddress(h.index);
    if (!ia || !ue_.Get(ia + 8, item_flags) || (item_flags & (Static::kItemUnreachable | Static::kItemPendingKill)) != 0)
        return false;
    auto it = widget_class_cache_.find(h.cls);
    if (it == widget_class_cache_.end())
        it = widget_class_cache_.emplace(h.cls, ue_.ClassIsA(h.cls, "DungeonsHotbarSlotItemSlotLite")).first;
    if (!it->second)
        return false;
    path_checked_[slot] = w;
    return true;
}

void Hud::PathOpenFallback(const char* why) {
    if (path_fallback_)
        return;
    path_fallback_ = true;
    ++path_stats_.fallback_opened;
    next_sweep_ = 0;
    Event(std::string("hudpath: the pass over the object array starts as the fallback: ") + why);
}

// The views the walk found, matched to the pawn's slots by the widget's ItemSlot; the matches are checked as a swept widget would be, then handed on exactly as the pass hands its matches (AdoptMatches).
void Hud::PathMatch(const std::vector<PathView>& views) {
    u64 best[3] = {};
    int best_n = 0, slots_known = 0;
    const PathView* bv = nullptr;
    for (int i = 0; i < 3; ++i)
        slots_known += st_.slot[i] != 0;
    for (const PathView& v : views) {
        u64 m[3] = {};
        for (int k = 0; k < 3; ++k) {
            if (!v.item[k])
                continue;
            const u64 slot = Ptr(v.item[k], F_WidgetSlot);
            for (int i = 0; slot && i < 3; ++i)
                if (slot == st_.slot[i] && !m[i])
                    m[i] = v.item[k];
        }
        const int n = (m[0] != 0) + (m[1] != 0) + (m[2] != 0);
        if (n > best_n) {
            std::memcpy(best, m, sizeof best);
            best_n = n;
            bv = &v;
        }
        if (n >= slots_known)
            break;
    }
    if (!bv)
        return; // no hotbar shows one of the pawn's slots (yet): the chain is read again in a few ticks
    for (int i = 0; i < 3; ++i)
        if (best[i] && !PathWidgetOk(best[i], i)) {
            ++path_stats_.rejected;
            best[i] = 0;
        }
    if (!best[0] && !best[1] && !best[2])
        return;
    u64 map[3] = {widget_[0], widget_[1], widget_[2]};
    bool changed = false;
    for (int i = 0; i < 3; ++i)
        if (best[i] && best[i] != widget_[i]) {
            map[i] = best[i];
            changed = true;
        }
    path_view_ = *bv;
    for (int i = 0; i < 3; ++i)
        path_map_[i] = best[i] ? best[i] : path_map_[i];
    if (!path_delivered_) {
        path_us_ = NowUs(); // when the path named them (also when the pass had found the same objects first: the comparison line)
        path_delivered_ = true;
    }
    if (!changed)
        return;
    ++path_stats_.delivered;
    sweep_t0_ = pawn_t0_ ? pawn_t0_ : NowUs();
    path_adopting_ = true;
    AdoptMatches(map);
    path_adopting_ = false;
    if (sweeping_ && !path_probe_ && AllHeld()) { // the path was faster: the pass has nothing left to find
        sweeping_ = false;
        tail_active_ = false;
        next_sweep_ = UINT64_MAX / 2;
    }
}

void Hud::PathWorldChange() {
    path_ctrl_ = controller_;
    path_held_seen_ = false;
    path_wait_t0_ = 0; // counted again from the new world's hero (PathStep)
    path_delivered_ = false;
    path_fallback_ = false;
    path_missing_t0_ = 0;
    for (int i = 0; i < 3; ++i)
        path_map_[i] = sweep_final_[i] = path_checked_[i] = 0;
    path_view_ = PathView{};
    path_trace_ = PathView{};
    path_sig_.clear();
    path_lines_world_ = 0;
    cmp_logged_ = false;
    sweep_final_set_ = sweep_started_ = false;
    path_us_ = sweep_end_us_ = 0;
    next_path_check_ = next_path_log_ = path_retry_at_ = 0;
    found_logged_ = false;
    if (sweeping_) { // a pass that was looking for the old world's widgets
        sweeping_ = false;
        tail_active_ = false;
        next_sweep_ = 0;
    }
    if (!world_t0_)
        world_t0_ = NowUs();
}

// The probe line: the state of the chain, once for a world change and then once for each change of it (at most one every half second, 24 a world).
void Hud::PathLog(const PathView& v, bool force) {
    const std::string setup = v.setup < 0 ? "n/a" : std::to_string(v.setup);
    std::string line = "controller " + PathHex(v.ctrl) + " SharedUI off " + PathHex(v.off_shared) + " " + PathHex(v.shared) + " PlayerHUD off " + PathHex(v.off_phud) + " " + PathHex(v.phud) + " hotbar " +
                       (v.hotbar_name.empty() ? "-" : v.hotbar_name) + " off " + PathHex(v.off_hotbar) + " " + PathHex(v.hotbar) + " slots off " + PathHex(v.off_slots) + " " + PathHex(v.slots) + " item1/2/3 off " +
                       PathHex(v.off_item[0]) + "/" + PathHex(v.off_item[1]) + "/" + PathHex(v.off_item[2]) + " " + PathHex(v.item[0]) + "/" + PathHex(v.item[1]) + "/" + PathHex(v.item[2]) + " HudSetupDone " + setup;
    if (!path_offsets_logged_ && v.slots && v.item[0]) {
        path_offsets_logged_ = true; // once per run: what the research inferred against what the live classes say
        Event("hudpath: offsets read PlayerHUD " + PathHex(v.off_phud) + " (inferred 0x60, or 0x38 if the engine links Children in reverse), items " + PathHex(v.off_item[0]) + "/" + PathHex(v.off_item[1]) + "/" +
              PathHex(v.off_item[2]) + " (inferred 0x238/0x240/0x248, or 0x250/0x248/0x240 in reverse)");
    }
    if (line == path_sig_ && !force)
        return;
    if (path_lines_world_ >= 24 || (!force && sample_ < next_path_log_))
        return;
    path_sig_ = line;
    next_path_log_ = sample_ + 30;
    ++path_lines_world_;
    ++path_stats_.lines;
    Event("hudpath: " + line);
}

// The one line that compares the two ways of finding the widgets: when the path has delivered and the pass has ended (or, without the comparison pass, at once; or after 90 s).
void Hud::PathCompare(bool force) {
    if (cmp_logged_ || !path_delivered_)
        return;
    if (!force && path_probe_ && !sweep_final_set_ && NowUs() - path_us_ < 90000000)
        return;
    cmp_logged_ = true;
    char b[96];
    std::string line = "hudpath: widgets by path ";
    std::snprintf(b, sizeof b, "%.0f ms after the world line (%.0f ms after the hero), by sweep ", static_cast<double>(path_us_ - world_t0_) / 1000.0, static_cast<double>(path_us_ - pawn_t0_) / 1000.0);
    line += b;
    bool same = true, comparable = false;
    if (sweep_final_set_) {
        std::snprintf(b, sizeof b, "%.0f ms", static_cast<double>(sweep_end_us_ - world_t0_) / 1000.0);
        line += b;
        for (int i = 0; i < 3; ++i)
            if (sweep_final_[i] && path_map_[i]) {
                comparable = true;
                same = same && sweep_final_[i] == path_map_[i];
            }
    } else {
        line += sweep_started_ ? "not finished" : "not run";
    }
    line += std::string("; same objects: ") + (!comparable ? "n/a" : same ? "yes" : "no");
    line += "; reads: " + std::to_string(path_stats_.resolve_reads) + " in " + std::to_string(path_stats_.resolves) + " walks, held " + std::to_string(path_stats_.recheck_reads) + " in " + std::to_string(path_stats_.rechecks) + " checks";
    Event(line);
}

// Every tick (the HUD head): the path while the three widgets are missing, a cheap re-read every kPathRecheck ticks while it holds them.
void Hud::PathStep() {
    if (!pawn_)
        return;
    if (controller_ != path_ctrl_)
        PathWorldChange();
    // the 5 s of the fallback count time in which the widgets are NOT held in this world. They were counted from the hero's arrival, so when held widgets were lost at the end of a
    // mission (the old controller's chain went null) the fallback opened in the same tick. Held: the count is off; lost: it starts again; never held: it starts at the hero.
    if (AllHeld()) {
        path_held_seen_ = true;
        path_wait_t0_ = 0;
        // the three widgets are held, so no pass has anything to find. The fallback opened after a slow path (5.4 s, 5.5 s) stayed open and next_sweep_ stayed 0
        // when the path delivered while the MAP page was shown (no pass was running to be dropped, see PathMatch), so the first tick of the dock page started a pass over the whole
        // object array that ran for 16 s. A held set drops the fallback, a pass in flight and the pending request; a loss opens them again (the loss branch below and the recheck).
        if (!path_probe_) {
            path_fallback_ = false;
            if (sweeping_) {
                sweeping_ = false;
                tail_active_ = false;
            }
            next_sweep_ = UINT64_MAX / 2;
        }
    } else if (path_held_seen_) {
        path_held_seen_ = false;
        path_wait_t0_ = NowUs();
        path_fallback_ = false; // a fallback opened earlier in this world served its purpose; a missing property opens it again at once
    } else if (path_wait_t0_ == 0) {
        path_wait_t0_ = pawn_t0_ ? pawn_t0_ : NowUs();
    }
    const u64 r0 = ue_.stats().ok + ue_.stats().bad;
    const bool held_path = PathHeld();
    if (held_path) {
        if (sample_ < next_path_check_)
            return;
        next_path_check_ = sample_ + kPathRecheck;
        const bool same = PathRecheck();
        ++path_stats_.rechecks;
        path_stats_.recheck_reads += ue_.stats().ok + ue_.stats().bad - r0;
        if (same) {
            PathCompare(false);
            return;
        }
    } else if (AllHeld()) { // held by the pass: the path only watches, for the comparison line, when the probe is on
        if (!path_probe_ || sample_ < next_path_check_ || cmp_logged_)
            return;
        next_path_check_ = sample_ + kPathRecheck;
    } else if (sample_ < path_retry_at_) {
        return;
    }
    path_missing_ = false;
    PathView trace;
    std::vector<PathView> views;
    const u64 r1 = ue_.stats().ok + ue_.stats().bad;
    const bool ok = PathResolve(trace, views);
    ++path_stats_.resolves;
    const u64 used = ue_.stats().ok + ue_.stats().bad - r1;
    path_stats_.resolve_reads += used;
    path_stats_.resolve_max = std::max(path_stats_.resolve_max, used);
    path_trace_ = trace;
    PathLog(trace, ok); // a complete chain is always logged (the throttle is for the half-built states)
    if (ok) {
        const bool known = WidgetSweepWanted();
        if (known)
            PathMatch(views);
        if (!AllHeld())
            path_retry_at_ = sample_ + 6; // a complete chain that shows none of the pawn's slots yet: look again in 6 ticks
    }
    // the missing property was read from a controller that was being torn down at a level change (the class of a dying object has no SharedUI), and the pass over the
    // object array started for a world that was already gone. A missing property now has to stay missing for kPathGraceUs (a retry every 6 ticks) before it counts.
    if (path_missing_) {
        if (!path_missing_t0_)
            path_missing_t0_ = NowUs();
        if (path_missing_grace_us_ > 0 && path_retry_at_ < sample_ + 6)
            path_retry_at_ = sample_ + 6;
        if (NowUs() - path_missing_t0_ >= path_missing_grace_us_)
            PathOpenFallback(("a property of the path is missing in the live class (for 5 s): " + path_missing_what_).c_str());
    } else {
        path_missing_t0_ = 0;
    }
    if (!path_fallback_ && !AllHeld() && path_wait_t0_ && NowUs() - path_wait_t0_ >= kPathGraceUs)
        PathOpenFallback("the path has not delivered within 5 s (counted from the hero, or from the loss of the held widgets)");
    PathCompare(false);
}

// the matched widgets only (found by their slot: the player's own, live). earlier versions filled a missing anchor with a widget the pass had
// merely SEEN; one device run's first report came from such copies (no Slate widget, a dead early copy) and said NO ROOT.
std::array<u64, 3> Hud::Anchors() {
#ifdef MCD_PRE_012
    // a missing anchor is filled with a candidate the pass had merely seen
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
    // keep a frozen byte.
    const bool deep = sample_ >= widget_check_at_;
    if (deep)
        widget_check_at_ = sample_ + 30;
    // while the module reads at the sample rate the widget is verified about once a second (every third pass); the passes in between read only the byte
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
            busy_until_[i] = 0;
            next_sweep_ = sample_;
            // a pass in flight has already gone over part of the array; the widget that replaces this one (a level change frees its index, the game gives
            // it to the next object) may sit where the pass has been. one device run, mission: found 11 s after the loss, by a later pass. A new pass starts at once.
#ifndef MCD_PRE_012
            sweeping_ = false;
            tail_active_ = false;
#endif
            continue;
        }
        // one 8-byte read at +0x2a8 holds three things the widget's Tick stores: the activation flash timer (float, +0x2a8), the busy byte (+0x2ac) and the disabled byte
        // (+0x2ad, what the page's greyed look follows). An earlier version read the disabled byte alone (1 read, with its stability check); the three together cost the same.
        u64 blk = 0;
        if (!ue_.Stable(widget_[i] + Static::WidgetFlash, blk))
            continue;
        const u8 b = static_cast<u8>(blk >> 40);
        const u8 bb = static_cast<u8>(blk >> 32);
        if (b > 1) {
            ++stats_.usable_bad; // not a flag: this is not the byte the code stores
            usable_until_[i] = 0;
            busy_until_[i] = 0;
            continue;
        }
        // the line follows the byte itself, kept apart from usable_raw_, which the rebuild writes while the dock is hidden
        if (!widget_byte_seen_[i] || widget_byte_[i] != b)
            Event(std::string(kSlotRows[i].key) + " widget disabled byte " + std::to_string(b));
        widget_byte_seen_[i] = true;
        widget_byte_[i] = b;
        ++stats_.usable_reads;
        // while the dock is hidden the widget does not tick, so its bytes are frozen: they do not reach the page. The rebuild publishes (RebuildStep); when it cannot, the last
        // rebuilt value stays until its hold ends and then the slot is absent.
        if (dock_hidden_)
            continue;
        usable_raw_[i] = b;
        usable_[i] = b == 0;
        usable_until_[i] = sample_ + hold_slow_;
        float f2 = 0;
        const u32 fl = static_cast<u32>(blk);
        std::memcpy(&f2, &fl, sizeof f2);
        // the busy byte, the game's "active" border (see Static::WidgetBusy). A byte that is not 0 or 1 is not this flag: no value, no border.
        if (bb <= 1) {
            busy_[i] = bb != 0;
            busy_until_[i] = sample_ + hold_slow_;
            if (busy_logged_[i] != bb) { // every change, so a device run can set it against the main screen (a first read of 0 is not logged)
                if (busy_logged_[i] >= 0 || bb != 0) {
                    char tail[64];
                    std::snprintf(tail, sizeof tail, "%.2f", static_cast<double>(f2));
                    Event(std::string(kSlotRows[i].key) + " active " + std::to_string(busy_logged_[i] < 0 ? 0 : busy_logged_[i]) + " -> " + std::to_string(bb) + " (widget busy byte +0x2ac; flash timer " + tail + ")");
                }
                busy_logged_[i] = bb;
            }
        } else {
            busy_until_[i] = 0;
        }
        // probe (every variant, 60 lines at most): the activation flash of the widget (ActivatedFrameLite, a ~1 s fade after an item is used) starting, so a device run can tell which of
        // the two game frames the player means by "active": the flash (here) or the busy frame (the "active" lines above)
        {
            const bool on = f2 > 0.5f && f2 <= 1.5f;
            if (on && !flash_on_[i] && flash_logs_ < 60) {
                ++flash_logs_;
                char tail[32];
                std::snprintf(tail, sizeof tail, "%.2f", static_cast<double>(f2));
                Event(std::string(kSlotRows[i].key) + " activation flash started (widget +0x2a8 = " + tail + "; busy byte " + std::to_string(busy_until_[i] ? (busy_[i] ? 1 : 0) : -1) + ")");
            }
            flash_on_[i] = on;
        }
    }
    RebuildStep();
}

// ---- Hud: usable and busy rebuilt from game state --------------------------------------------------------------------
// The widget byte is what the page followed in earlier versions. The widget does not tick while the dock is hidden, so the bytes froze. What the widget's refresh (0x604400) stores is
//   disabled = !CanActivateSlot(slot)  (then, when it can: 0xd51ef0, a global state flag not rebuilt, taken as 0)
//   CanActivateSlot = Instance != 0 && Count != 0 && slot+0x224 == 0 && owner not dead && Instance->CanActivate()       (0xd55d00)
//   ItemInstance::CanActivate (0xcea370) = !blocker(+0x4b8 vfunc 0x18) && cost <= floor(souls), cost = definition+0x94 found by ItemId in the table at main+0x850a2c0
//   Togglable (0x731120): while on, the byte +0x4e7; else the base. ArrowCrafting (0xced5a0): false while the weak target at +0x520 has a count above 0; else blocker, cost, IsBusy (+0x51c), and the
//   equipment's slot of type 0xf must hold an instance. BeeNest (0xceec70) and FishingRod (0xd00750): blocker, cost, and not IsBusy.
//   busy = IsBusy (0xd55d80): Togglable +0x4e6, ArrowCrafting +0x51c, BeeNest +0x508 or +0x500 != 0, FishingRod +0x508 != 0, every other class false (0xcea430).
// Not rebuilt: the blocker interface (+0x4b8: where it points was not found; the cooldown stands in for it, inferred), the owner-dead test (the pawn is gone then and every value is absent), 0xd51ef0,
// and Blueprint overrides of the vtable slots (an artifact class of the game's Blueprints that overrides CanActivate is treated as the base).
float Hud::ItemCost(u64 inst) {
    const u64 main_base = ue_.roots().main_base;
    if (!main_base || !inst)
        return -1;
    std::array<s32, 2> key{};
    if (!ue_.Stable(inst + Static::InstItemKey, key))
        return -1;
    const u64 reg = main_base + Static::ItemDefRegistry;
    u8 hdr[0x4c];
    if (!ue_.Read(reg, hdr, sizeof hdr))
        return -1;
    u64 entries = 0, big = 0;
    s32 nb = 0;
    std::memcpy(&entries, hdr, 8);
    std::memcpy(&big, hdr + 0x40, 8);
    std::memcpy(&nb, hdr + 0x48, 4);
    if (!entries || nb <= 0 || (nb & (nb - 1)) != 0 || nb > (1 << 20))
        return -1;
    const u64 table = big ? big : reg + 0x38;
    s32 e = 0;
    if (!ue_.Get(table + 4ull * static_cast<u32>((key[0] + key[1]) & (nb - 1)), e))
        return -1;
    for (int n = 0; n < 24 && e >= 0; ++n) {
        u8 ent[0x18];
        if (!ue_.Read(entries + 0x18ull * static_cast<u32>(e), ent, sizeof ent))
            return -1;
        s32 k0 = 0, k1 = 0, next = -1;
        u64 def = 0;
        std::memcpy(&k0, ent, 4);
        std::memcpy(&k1, ent + 4, 4);
        std::memcpy(&def, ent + 8, 8);
        std::memcpy(&next, ent + 0x10, 4);
        if (k0 == key[0] && k1 == key[1]) {
            float cost = 0;
            if (!def || !ue_.Stable(def + Static::ItemDefCost, cost) || !(cost >= 0.0f && cost <= 5000.0f))
                return -1;
            return cost;
        }
        e = next;
    }
    return -1;
}

// "the bow": the equipment slot of type 0xf holds an instance (looked at about every half second)
bool Hud::BowEquipped(u64 equip) {
    if (rb_bow_until_ != 0 && sample_ <= rb_bow_until_)
        return rb_bow_;
    rb_bow_until_ = sample_ + 30;
    rb_bow_ = false;
    TArrayHeader h;
    if (!equip || !Usable(F_EquipSlots) || !Usable(F_SlotType) || !Usable(F_SlotInstance) || !StableHeader(equip + off_.f[F_EquipSlots].value, h) || h.num <= 0 || h.num > 64)
        return false;
    for (s32 k = 0; k < h.num; ++k) {
        u64 s = 0;
        u8 type = 0;
        if (!ue_.ReadPtr(h.data + 8ull * static_cast<u64>(k), s) || !s || !ue_.Get(s + off_.f[F_SlotType].value, type) || type != 0xf)
            continue;
        u64 inst = 0;
        rb_bow_ = ue_.ReadPtr(s + off_.f[F_SlotInstance].value, inst) && inst != 0;
        break;
    }
    return rb_bow_;
}

bool Hud::RebuildSlot(int i, Rebuilt& r) {
    r = {};
    const u64 slot = st_.slot[i];
    if (!slot || !Usable(F_SlotInstance) || !Usable(F_SlotCount) || !structure_valid_)
        return false;
    const u64 inst = id_instance_[i];
    if (!inst) { // an empty slot: CanActivateSlot is false
        r.known = r.empty = r.disabled = true;
        r.why = "empty";
        return true;
    }
    if (!id_ok_[i])
        return false;
    if (rb_inst_[i] != inst) { // a new item: its class and its cost
        rb_inst_[i] = inst;
        rb_cost_[i] = -1;
        rb_cost_retry_[i] = 0;
        rb_cost_tries_[i] = 0;
        rb_hold_valid_[i] = false;
        rb_cls_[i] = ue_.InstanceIsA(inst, "TogglableItemInstance") ? 1 : ue_.InstanceIsA(inst, "ArrowCraftingItemInstance") ? 2 : ue_.InstanceIsA(inst, "BeeNestItemInstance") ? 3 : ue_.InstanceIsA(inst, "FishingRodItemInstance") ? 4 : 0;
    }
    r.cls = rb_cls_[i];
    if (rb_cost_[i] < 0 && sample_ >= rb_cost_retry_[i]) {
        rb_cost_[i] = ItemCost(inst);
        if (rb_cost_[i] < 0 && rb_cost_tries_[i] < 255)
            ++rb_cost_tries_[i];
        rb_cost_retry_[i] = sample_ + 60;
    }
    r.cost = rb_cost_[i];
    // a cost above 0 and no souls yet (the level has just started), or a cost that has not been found yet: the state is not known, so nothing is published for it. The widget writes
    // its own 0, 1, 0 in the first 2.5 s of a camp as the souls are read and fill; guessing "usable" first would add a flicker of its own.
    if (r.cost < 0 && rb_cost_tries_[i] < 3)
        return false;
    if (r.cost > 0 && !souls_ok_)
        return false;
    if (!health_ok_) // whether the hero is dead is not known
        return false;
    const bool dead = health_ <= 0.0;
    // the slot: Count and the busy byte in one read
    u8 sb[0x30];
    s32 count = 0;
    u8 blocked = 0;
    if (off_.f[F_SlotCount].value == Static::SlotCountToBlocked) {
        if (!ue_.Read(slot + Static::SlotCountToBlocked, sb, Static::SlotBlockedByte - Static::SlotCountToBlocked + 1))
            return false;
        std::memcpy(&count, sb, 4);
        blocked = sb[Static::SlotBlockedByte - Static::SlotCountToBlocked];
    } else {
        return false;
    }
    if (count < 0 || count > 100000 || blocked > 1)
        return false;
    r.count = count;
    r.blocked = blocked != 0;
    const auto cd = Cooldown(i);
    r.cooling = cd.has_value() && *cd > 0;
    const bool soul_short = r.cost >= 0 && souls_ok_ && static_cast<double>(r.cost) > std::floor(souls_);
    auto fail = [&](const char* w) {
        r.disabled = true;
        if (r.why.empty())
            r.why = w;
    };
    // the class bytes
    u8 b[0x20] = {};
    bool toggled = false;
    std::string free_why; // why CanActivate is false for a class rule (0xced5a0: arrows left, no bow)
    switch (r.cls) {
    case 1:
        if (!ue_.Read(inst + Static::TogglableOn, b, 2) || b[0] > 1 || b[1] > 1)
            return false;
        toggled = b[0] != 0;
        r.busy = toggled;
        r.toggled = toggled;
        break;
    case 2: {
        u8 c[0x14];
        if (!ue_.Read(inst + Static::ArrowCraftBusy, c, sizeof c) || c[0] > 1)
            return false;
        r.busy = c[0] != 0;
        std::array<s32, 2> w{};
        std::memcpy(&w, c + 4, 8);
        u64 equip = 0;
        std::memcpy(&equip, c + 0x0c, 8);
        const u64 target = WeakObject(w);
        if (target) {
            s32 tc = 0;
            if (ue_.Stable(target + off_.f[F_SlotCount].value, tc) && tc > 0)
                free_why = "quiver arrows left";
        }
        if (free_why.empty() && !soul_short && !r.cooling && !BowEquipped(equip))
            free_why = "no bow";
        break;
    }
    case 3:
        if (!ue_.Read(inst + Static::BeeNestPtr, b, 9))
            return false;
        {
            u64 nest = 0;
            std::memcpy(&nest, b, 8);
            r.busy = b[8] != 0 || nest != 0;
        }
        break;
    case 4: {
        u64 hook = 0;
        if (!ue_.ReadPtr(inst + Static::FishHookPtr, hook))
            return false;
        r.busy = hook != 0;
        break;
    }
    default:
        break;
    }
    // the widget's Tick (0x6042c0) asks IsBusy first (0x604310) and calls the refresh (0x604400, the only writer of the disabled byte +0x2ad that was found) only when the slot is NOT
    // busy. While an item is in use the byte keeps what the last refresh before the use wrote. A quiver in use with arrows left showed disabled 0 for 80 s, a toggled item in use likewise. So:
    // not busy: the state is CanActivate (count, the slot's busy byte, cooldown, souls, the class rule); busy: the state of the last pass in which it was not busy.
    if (count == 0)
        fail("count 0");
    if (r.blocked)
        fail("slot busy byte");
    if (dead)
        fail("hero dead");
    if (r.cooling)
        fail("cooling down");
    if (soul_short)
        fail("souls below the cost");
    if (!free_why.empty())
        fail(free_why.c_str());
    if (r.busy) {
        r.held = true;
        r.disabled = rb_hold_valid_[i] ? rb_hold_[i] : false; // never seen not busy: it was started, so it could be started
        r.why = rb_hold_valid_[i] ? (r.disabled ? "held while active (greyed before)" : "") : "";
    } else {
        rb_hold_[i] = r.disabled;
        rb_hold_valid_[i] = true;
    }
    r.known = true;
    return true;
}

void Hud::RebuildStep() {
    ++rb_pass_;
    const bool hidden = dock_hidden_;
    if (rb_pause_) { // a level is loading: no comparison (the old slots have no instance); the streaks start again
        for (int i = 0; i < 3; ++i)
            rb_streak_[i] = 0;
        if (!hidden || rb_freeze_) { // visible: nothing to publish. Hidden before the loading screen is shown: nothing changes yet. Hidden behind the screen: the rebuild runs (below)
            ++rb_pause_n_;
            return;
        }
    }
    if (hidden != rb_hidden_last_) {
        rb_hidden_last_ = hidden;
        for (int i = 0; i < 3; ++i) {
            rb_streak_[i] = 0;
            rb_last_[i] = -1;
        }
        if (rb_mode_logs_ < 40) {
            ++rb_mode_logs_;
            Event(std::string("rebuild: dock ") + (hidden ? "hidden, usable and active come from game state" : "visible, the widget bytes are used again"));
        }
    }
    // visible: the rebuild runs now and then, only to be compared with the widget byte
    if (!hidden && (rb_pass_ % 4) != 0)
        return;
    for (int i = 0; i < 3; ++i) {
        Rebuilt r;
        if (!RebuildSlot(i, r) || !r.known) {
            // not known (souls or cost not read yet, a failed read): nothing is published. While hidden the page keeps the last rebuilt value until its hold (hold_slow_) ends and then the
            // slot is absent; the frozen widget byte never reaches it (ReadUsable skips it while hidden).
            ++rb_unknown_n_;
            continue;
        }
        const s32 code = (r.disabled ? 1 : 0) | (r.busy ? 2 : 0);
        if (hidden) {
            usable_[i] = !r.disabled;
            usable_until_[i] = sample_ + hold_slow_;
            usable_raw_[i] = r.disabled ? 1 : 0;
            busy_[i] = r.busy;
            busy_until_[i] = sample_ + hold_slow_;
            if (rb_last_[i] != code) {
                if (rb_logs_ < 100) {
                    ++rb_logs_;
                    Event(std::string(kSlotRows[i].key) + " rebuilt (dock hidden): " + (r.disabled ? "greyed (" + r.why + ")" : std::string("usable")) + (r.busy ? ", active" : ", not active") + ", class " +
                          std::to_string(r.cls) + ", cost " + std::to_string(static_cast<int>(r.cost)) + ", souls " + std::to_string(souls_ok_ ? static_cast<int>(souls_) : -1) + ", count " + std::to_string(r.count));
                }
                rb_last_[i] = code;
            }
            ++rb_used_n_;
            continue;
        }
        // visible: compare with the byte the widget wrote (read this pass)
        if (usable_until_[i] == 0 || sample_ > usable_until_[i])
            continue;
        const bool game_dis = usable_raw_[i] != 0;
        const bool have_busy = busy_until_[i] != 0 && sample_ <= busy_until_[i];
        const bool dis_diff = game_dis != r.disabled, busy_diff = have_busy && busy_[i] != r.busy;
        if (!dis_diff && !busy_diff) {
            ++rb_agree_n_;
            if (rb_disagree_[i] && rb_logs_ < 100) {
                ++rb_logs_;
                Event(std::string(kSlotRows[i].key) + " rebuild agrees with the widget again");
            }
            rb_streak_[i] = 0;
            rb_disagree_[i] = false;
            continue;
        }
        if (rb_streak_[i] < 255)
            ++rb_streak_[i];
        if (rb_streak_[i] >= 3 && !rb_disagree_[i]) { // three passes in a row: not the widget lagging a pass behind
            rb_disagree_[i] = true;
            ++rb_disagree_n_;
            if (rb_logs_ < 100) {
                ++rb_logs_;
                Event(std::string(kSlotRows[i].key) + " REBUILD DISAGREES: widget greyed " + (game_dis ? "1" : "0") + " rebuilt " + (r.disabled ? "1 (" + r.why + ")" : std::string("0")) + "; widget busy " +
                      (have_busy ? (busy_[i] ? "1" : "0") : "?") + " rebuilt " + (r.busy ? "1" : "0") + "; class " + std::to_string(r.cls) + " cost " + std::to_string(static_cast<int>(r.cost)) + " souls " +
                      std::to_string(souls_ok_ ? static_cast<int>(souls_) : -1) + " health " + std::to_string(health_ok_ ? static_cast<int>(health_) : -1) + " count " + std::to_string(r.count) + " blocked " + (r.blocked ? "1" : "0") + " cooling " + (r.cooling ? "1" : "0"));
            }
        }
    }
}

std::string Hud::DiagRebuild() const {
    return DiagSafe("rebuild used " + std::to_string(rb_used_n_) + " agree " + std::to_string(rb_agree_n_) + " disagree " + std::to_string(rb_disagree_n_) + " unknown " + std::to_string(rb_unknown_n_) + " paused " + std::to_string(rb_pause_n_) + (dock_hidden_ ? " hidden" : " visible"), 100);
}

std::optional<bool> Hud::SlotUsable(int slot) const {
    if (slot < 0 || slot >= 3 || usable_until_[slot] == 0 || sample_ > usable_until_[slot])
        return std::nullopt;
    return usable_[slot];
}

std::optional<bool> Hud::SlotActive(int slot) const {
    if (slot < 0 || slot >= 3 || busy_until_[slot] == 0 || sample_ > busy_until_[slot])
        return std::nullopt;
    return busy_[slot];
}

static u64 coarse(u64 n);

std::string Hud::DiagUsable() const {
    // the host writes a log line for every change of a published text, so a number that changes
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
    // the key (a global the game sets once) is read again every tenth pass at the sample rate, not on every one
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
    // between two passes a running cooldown advances on the module's monotonic clock (the pass reads its remaining time and duration and the game clock); while the game clock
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
    if (arrows_until_ == 0 || sample_ > arrows_until_ || !arrow_known_)
        return std::nullopt;
    if (arrows_ == 0 && arrow_zero_hold_)
        return std::nullopt;
    return arrows_;
}
std::optional<s32> Hud::Emeralds() const {
    if (emeralds_until_ == 0 || sample_ > emeralds_until_)
        return std::nullopt;
    return emeralds_;
}

// ---- Hud: diagnostics and the live-run checklist -------------------------------------------------------------------------------
// a count for a published text, rounded down to a power of two from 16 on (see DiagUsable)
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
