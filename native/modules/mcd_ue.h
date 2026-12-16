// UE 4.22 reflection reader over guest memory for Minecraft Dungeons (title 01006C100EC08000), one build only.
//
// Same shape as the UE 4.27 reader used for FANTASY LIFE i (fli_ue), ported to
// 4.22: names are a table of pointers to heap entries (no FNamePool), properties are UObjects (no FField), the
// UObject array item is 0x18 bytes. Read only: nothing here writes guest memory.
//
// Evidence tags used in comments and in kOffsetRows:
//   V  verified by an independent disassembly check
//   R  verified once, not repeated by the independent check
//   I  inferred (class sizes or conventions, no reader seen). Wrong guesses must show up in the self-check.
//   D  verified statically (disassembly or the game's own property tables); not seen on a live process.
//      In the Static block a status of I means the fact is only inferred.
//
// Threading: one thread (the host's sample thread). Caches are not locked.
#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <functional>
#include <initializer_list>
#include <map>
#include <optional>
#include <string>
#include <string_view>
#include <unordered_map>
#include <unordered_set>
#include <vector>

#include "core/mods/dsmod_module_abi.h"

namespace McdUe {

using u8 = std::uint8_t;
using u16 = std::uint16_t;
using u32 = std::uint32_t;
using s32 = std::int32_t;
using u64 = std::uint64_t;
using s64 = std::int64_t;

// ---- the build this reader is for -------------------------------------------------------------------------------
// NSO module ID of main for game 1.17.0.0 (V). The ID is 16 bytes; the host's build_id[] is 32.
inline constexpr char kBuildIdHex[] = "13F573E3017996E41E3018A128EA6944";
inline constexpr std::size_t kBuildIdBytes = 16;

// main+offsets of the three globals (V). A signature scanner can fill Roots instead.
namespace Main {
inline constexpr u64 ObjectArray = 0x86da9d8; // the FUObjectArray itself (in .bss)
inline constexpr u64 NamesSlot = 0x86d4438;   // slot holding a pointer to the name table object (heap, lazily created)
inline constexpr u64 EngineSlot = 0x8def788;  // GEngine
} // namespace Main

// ---- layouts ----------------------------------------------------------------------------------------------------
namespace Off {
// name table object P = *(NamesSlot)
inline constexpr u64 NameChunkTable = 0x0;   // 256 chunk pointers, 0x800 bytes (V)
inline constexpr u64 NameCount = 0x800;      // int32 NumElements (V)
inline constexpr u32 NameChunkShift = 14;    // 16384 entry pointers per chunk (V)
inline constexpr u32 NameChunkMask = 0x3fff; // (V)
inline constexpr u32 NameChunkSlots = 256;   // table size 0x800 / 8 (V by size)
// FNameEntry (one heap allocation per name)
inline constexpr u64 EntryFlags = 0x8;  // u32 (Index << 1) | wide; bit 0 = wide (V reader; the writer of the wide bit was not seen)
inline constexpr u64 EntryChars = 0xc;  // NUL-terminated, 1-byte (ASCII) or UTF-16 (V)
// FUObjectArray
inline constexpr u64 ObjTable = 0x10;   // FUObjectItem** chunk table (V)
inline constexpr u64 ObjNum = 0x24;     // int32 NumElements (V)
inline constexpr u32 ObjChunkShift = 16; // 65536 items per chunk (V)
inline constexpr u32 ObjChunkMask = 0xffff;
inline constexpr u64 ItemSize = 0x18;   // FUObjectItem: +0 Object*, +8 Flags, +0x10 SerialNumber (V)
// UObject
inline constexpr u64 ObjFlags = 0x08;   // (V)
inline constexpr u64 ObjIndex = 0x0c;   // InternalIndex (V)
inline constexpr u64 ObjClass = 0x10;   // (V)
inline constexpr u64 ObjName = 0x18;    // FName {int32 index, int32 number}; number = suffix + 1 (V)
inline constexpr u64 ObjOuter = 0x20;   // (V)
inline constexpr u64 ObjSize = 0x28;
// UField / UStruct
inline constexpr u64 FieldNext = 0x28;       // (V)
inline constexpr u64 StructSuper = 0x40;     // (V)
inline constexpr u64 StructChildren = 0x48;  // head of the UField chain: UProperty and UFunction mixed (V)
inline constexpr u64 StructSize = 0x50;      // PropertiesSize (V)
inline constexpr u64 StructAlign = 0x54;     // MinAlignment (V)
// UProperty (sizeof 0x70)
inline constexpr u64 PropArrayDim = 0x30;    // (V)
inline constexpr u64 PropElemSize = 0x34;    // (V)
inline constexpr u64 PropFlags = 0x38;       // u64 (V)
inline constexpr u64 PropOffset = 0x44;      // Offset_Internal (V)
inline constexpr u64 PropBase = 0x70;        // first byte after UProperty
// subclass data
inline constexpr u64 StructPropStruct = 0x70; // UStructProperty::Struct (R)
inline constexpr u64 ArrayPropInner = 0x70;   // UArrayProperty::Inner (V)
inline constexpr u64 BoolFieldSize = 0x70;    // (I) order FieldSize, ByteOffset, ByteMask, FieldMask
inline constexpr u64 BoolByteOffset = 0x71;   // (V)
inline constexpr u64 BoolByteMask = 0x72;     // (V)
inline constexpr u64 BoolFieldMask = 0x73;    // (V)
// UObjectPropertyBase::PropertyClass. INFERRED (class size 0x78, ctor sets ElementSize 8, no direct reader found).
// This is the single place to change if the first device run shows another value.
inline constexpr u64 ObjectPropClass = 0x70;  // (I)
inline constexpr u64 ClassPropMeta = 0x78;    // UClassProperty::MetaClass (I)
// engine chain (V)
inline constexpr u64 EngineViewport = 0x750;   // UEngine::GameViewport
inline constexpr u64 ViewportInstance = 0x78;  // UGameViewportClient -> UGameInstance
inline constexpr u64 InstanceLocalPlayers = 0x38; // TArray<ULocalPlayer*>: data +0x38, num +0x40
inline constexpr u64 LocalPlayerController = 0x30;
inline constexpr u64 ControllerPawn = 0x360;   // AController::Pawn
inline constexpr u64 ActorRoot = 0x158;        // AActor::RootComponent (R)
inline constexpr u64 ActorOwner = 0x108;       // AActor::Owner (R)
} // namespace Off

struct OffsetRow {
    const char* name;
    u64 value;
    char evidence; // 'V', 'R', 'D' or 'I'
};
extern const OffsetRow kOffsetRows[];
extern const std::size_t kOffsetRowCount;

// ---- limits (every loop and allocation is bounded) ---------------------------------------------------------------
inline constexpr std::size_t kMaxRead = 0x4000;
inline constexpr u32 kMaxNames = 256u * 16384u;      // table size
inline constexpr u32 kMinNames = 0x25c;              // engine hardcoded names (V, REPORT section 1b)
inline constexpr s32 kMaxObjects = 0x1000000;
inline constexpr u32 kMaxNameUnits = 1024;           // NAME_SIZE
inline constexpr int kMaxChain = 4096;               // fields in one struct's Children chain
inline constexpr int kMaxSuperDepth = 32;
inline constexpr s32 kMaxArray = 0x1000000;
inline constexpr std::size_t kMaxStringUnits = 1024;
inline constexpr std::size_t kNameCacheMax = 65536;

// An 8-byte aligned user-space pointer. The host's read decides the rest.
inline bool PlausiblePtr(u64 p) { return p >= 0x10000 && (p >> 48) == 0 && (p & 7) == 0; }

// ---- time -------------------------------------------------------------------------------------------------------
// One clock for every budget in the module (microseconds, monotonic). A test replaces it (SetTestClock) with a simulated one that a fake
// memory advances by the cost of each read, so the PC test can measure how long a section runs. Production never sets it.
s64 NowUs();
void SetTestClock(std::function<s64()> fn); // empty = the real steady clock

// Build gate. `id` is the host's build_id[] (32 bytes). Bytes 0..7 must match. Bytes 8..15 must match, or all of bytes
// 8..31 are zero (a host that only knows the first 8 bytes). Any non-zero byte past 16 is a mismatch.
bool BuildIdMatches(const u8* id, std::size_t n);
// supports_build() text: upper- or lower-case hex, 16..64 digits; same rule, digits past 32 must be '0'.
bool BuildHexMatches(const char* hex);

// Absolute addresses of the three roots. FixedRoots fills them from main_base for this build only and refuses
// any other build; a scanner can fill the same struct.
struct Roots {
    u64 names_slot{}, object_array{}, engine_slot{};
    u64 main_base{}; // for the few .bss globals that are not roots of the reflection data (the emerald key)
};
bool FixedRoots(const EdenDsmodHostApi& host, Roots& out);

// ---- data -------------------------------------------------------------------------------------------------------
struct ObjectHeader {
    u32 flags{};
    s32 index{-1};
    u64 cls{};
    u32 name_index{}, name_number{};
    u64 outer{};
};

// what says that the object at an address is the same object as before: its slot in the object array, the slot's serial number, its class, and its FName (the name number of an instance is unique:
// "GameBP_C_2147...."). An address alone is not enough: the allocator hands a freed address to the next object.
struct ObjectIdent {
    s32 index{-1}, serial{};
    u64 cls{};
    u32 name_index{}, name_number{};
    bool operator==(const ObjectIdent& o) const { return index == o.index && serial == o.serial && cls == o.cls && name_index == o.name_index && name_number == o.name_number; }
    bool operator!=(const ObjectIdent& o) const { return !(*this == o); }
};

struct TArrayHeader { // 16 bytes, no padding
    u64 data{};
    s32 num{};
    s32 max{};
};

struct PropInfo {
    u64 address{};
    u64 owner{}; // the struct whose Children chain held it
    u64 next{};
    std::string name, type; // type: the property class name, e.g. "FloatProperty"
    u32 offset{}, element_size{}, array_dim{};
    u64 flags{};
    // Extra data, by type. extra is the Struct (StructProperty), the Inner property (ArrayProperty) or the
    // PropertyClass (ObjectProperty and its siblings; INFERRED offset). meta is ClassProperty's MetaClass (inferred).
    u64 extra{}, meta{};
    bool has_extra{};
    u8 bool_byte_offset{}, bool_byte_mask{}, bool_field_mask{};
};

struct CheckItem {
    std::string id;
    bool pass{};
    bool core{}; // part of the live-run self-check
    std::string detail;
};
struct SelfCheckResult {
    std::vector<CheckItem> items;
    bool CoreOk() const;
    int Passed(bool core_only) const;
    int Total(bool core_only) const;
    // "PASS 11/11 core, 2/3 extra | names_root=ok name_none=FAIL ..." short enough to publish as text
    std::string Summary() const;
    // one line per item with its detail, for the log
    std::string Details() const;
};

struct ChainOffsets {
    // order: GameViewport, viewport->instance, instance->LocalPlayers, LocalPlayer->controller, controller->Pawn
    static constexpr int kN = 5;
    u32 value[kN]{};
    bool by_name[kN]{};  // value came from reflection
    bool mismatch[kN]{}; // by-name value differs from the verified fixed offset
    std::string Describe() const;
};

struct PlayerChain {
    u64 engine{}, viewport{}, game_instance{}, local_players{}, local_player{}, controller{}, pawn{};
    s32 local_player_count{};
    std::string failed_at; // empty when the pawn was reached
    bool ok() const { return pawn != 0 && failed_at.empty(); }
};

struct ReadStats {
    u64 ok{}, bad{};
    // time spent INSIDE the host's read_memory, per call. A read over kSlowReadUs is a stall of the host (its /proc/self/maps refresh, a kernel lock,
    // the thread descheduled), not work of the module: its time is kept apart so a section's overrun can be told from the host's share.
    u64 slow_reads{}, slow_us{}, max_read_us{};
    u64 torn{};        // Stable<> reads whose two samples differed
    u64 cycles{};      // cyclic Next / Super chains cut
    u64 index_mismatch{}, index_read_fail{}, name_index_mismatch{};
    u64 duplicate_classes{};
    u64 class_alts{}, neg_expired{}; // second class objects under one name, "missing" answers asked again after their time
    u64 hdr_win_hits{}, hdr_win_reads{}, hdr_win_fail{}; // object headers served from a window read (see ReadHeaderWin), windows read, windows that could not be read
    u64 classes_learned{}; // classes added to the index from a live object (see LearnClassChain)
};

// ---- the reader --------------------------------------------------------------------------------------------------
class Reflection {
public:
    bool Attach(const EdenDsmodHostApi& host, const Roots& roots);
    bool Attached() const { return host_ != nullptr && roots_.names_slot && roots_.object_array; }
    const Roots& roots() const { return roots_; }
    const ReadStats& stats() const { return stats_; }

    // When true, a name entry whose stored index differs from the index looked up is rejected (default: counted only).
    void SetStrictNameIndex(bool strict) { strict_name_index_ = strict; }

    // -- raw reads (everything below goes through Read) --
    // One call to the host's read_memory (which checks the range itself: the module no longer calls is_mapped first, on the Peanuts host
    // that check is two more reads of memory, and read_memory repeats it).
    bool Read(u64 at, void* out, std::size_t size);
    // 250 us. A read of this reader is about 3 us when nothing is wrong; one at 250 us or more waited on the host (its range table, a
    // kernel lock, the thread descheduled). sections "over" budget with no read over 1 ms were counted as the module's own time, but the reads in them
    // took 300 to 900 us each: that is the host, not the module.
    static constexpr s64 kSlowReadUs = 250;
    // Microseconds spent in reads over kSlowReadUs since the start (a section subtracts its value at the start from its value at the end).
    u64 SlowReadUs() const { return stats_.slow_us; }
    template <class T>
    bool Get(u64 at, T& out) { return Read(at, &out, sizeof(T)); }
    // A pointer value: read ok and (null or plausible). out is 0 on failure.
    bool ReadPtr(u64 at, u64& out);
    // Two reads of the same range that must agree (values sampled from the unsynchronised tick thread).
    template <class T>
    bool Stable(u64 at, T& out) {
        T a{}, b{};
        if (!Read(at, &a, sizeof a) || !Read(at, &b, sizeof b))
            return false;
        if (std::memcmp(&a, &b, sizeof a) != 0) {
            ++stats_.torn;
            return false;
        }
        out = a;
        return true;
    }
    bool StablePtr(u64 at, u64& out);
    bool ReadS32(u64 at, s32& out) { return Get(at, out); }
    bool ReadU32(u64 at, u32& out) { return Get(at, out); }
    bool ReadF32(u64 at, float& out) { return Get(at, out); }
    bool ReadTArray(u64 at, TArrayHeader& out);
    // FName at `at` as display text; empty on failure
    bool ReadFName(u64 at, std::string& out);
    // FString (TArray<TCHAR>, UTF-16): at most kMaxStringUnits units; non-ASCII becomes '?'
    bool ReadFString(u64 at, std::string& out);
    // a BoolProperty's value inside the owner object at `base`
    std::optional<bool> ReadBoolProp(u64 base, const PropInfo& p);

    // -- names --
    bool NamesReady(); // the table root is non-null (the slot is filled lazily by the game)
    u64 NamesRoot() const { return names_root_; }
    u32 NameCount();
    std::string Name(u32 index);                      // "" on any failure
    std::string FName(u32 index, u32 number);         // display: Name + "_" + (number - 1) when number != 0
    // a name entry's raw fields for the self-check: stored index (flags >> 1) and the wide bit
    bool NameEntryFlags(u32 index, u32& stored_index, bool& wide);

    // -- objects --
    s32 ObjectCount();
    u64 Object(s32 index); // 0 on any failure or a freed slot
    bool ReadHeader(u64 object, ObjectHeader& out);
    // the same header from a window of memory around the object. The sweeps visit the objects of consecutive indices, which the game allocated one after the other, so the headers
    // of many neighbours sit in one 8 KiB window: one read serves many objects. down: the
    // sweep goes to lower indices, so the window extends below the object. A window that cannot be read (unmapped neighbour) is cut at the page of the object, then falls back to ReadHeader.
    bool ReadHeaderWin(u64 object, bool down, ObjectHeader& out);
    // the address of an object array item (the chunk pointer is read once and kept for a second while a fast walk is on); 0 on failure.
    u64 ItemAddress(s32 index);
    // while on (the hider's selection steps, see FastWalk), the object count is kept for 50 ms, chunk pointers for 1 s, and object headers come from window reads. Nothing else changes: the
    // validation before a store and every other reader run with it off.
    void SetFastWalk(bool on) {
        fast_walk_ = on;
        hdr_win_.clear();
        fw_count_ = 0; // the caches live within one scope (one step of the selection)
        for (u64& c : fw_chunks_)
            c = 0;
    }
    bool fast_walk() const { return fast_walk_; }
    struct FastWalk {
        Reflection& r;
        explicit FastWalk(Reflection& rr) : r(rr) { r.SetFastWalk(true); }
        ~FastWalk() { r.SetFastWalk(false); }
    };
    std::string ObjectName(u64 object);
    u64 ClassOf(u64 object);
    bool ObjectIdentity(u64 object, ObjectIdent& out); // 4 reads: the header, the chunk table and chunk, the item's serial number
    void DropLevelCaches() { class_cache_.clear(); slot_cache_.clear(); } // the class tables are keyed by class address: forgotten at a level change
    std::string ClassName(u64 object);        // the name of the object's class
    std::string OuterPath(u64 object);        // "/Script/Engine.Actor", sub-objects joined with ':'
    // header readable, class pointer plausible and named, InternalIndex in range and Object(InternalIndex) == object
    bool VerifyObject(u64 object);
    bool InstanceIsA(u64 object, std::string_view class_name);
    bool ClassIsA(u64 cls, std::string_view class_name);
    u64 Super(u64 strct);

    // -- class index (resumable sweep of the object array) --
    // Reads up to max_objects objects (and stops after about budget_us microseconds). True when the sweep reached the
    // object count; it can be called again later to pick up objects created since.
    bool IndexStep(int max_objects, int budget_us);
    // true once ONE pass over the object array has reached its end, and it stays true. An earlier version answered "the cursor has reached the CURRENT count":
    // the array grows by hundreds of thousands of entries while a level loads, every tail step that ended on its object limit made it false again, and the HUD
    // pass, the hider's scan and its walk properties (all of which wait for it) did not run for the 14 minutes on the device. IndexCaughtUp() is the exact one.
    bool IndexDone() const { return index_primed_; }
    bool IndexCaughtUp() const { return index_done_; }
    s32 IndexCursor() const { return index_cursor_; }
    std::size_t IndexedClasses() const { return classes_.size(); }
    // A second, independent pass over the object array for instances (the class index above only keeps classes). Starts at
    // `cursor` and visits live objects (plausible pointer, header readable, InternalIndex equal to the slot) until
    // max_objects slots were looked at or about budget_us microseconds passed. Returns the next cursor; a value >= ObjectCount()
    // means the pass is finished. item_flags is FUObjectItem::Flags (+8), the header's own flags are in h.flags.
    // The clock is read before EVERY object (a header read is the only thing that can take long), so a pass ends at most one read after its budget.
    s32 SweepObjects(s32 cursor, int max_objects, int budget_us, const std::function<void(u64 object, const ObjectHeader& h, u32 item_flags)>& visit);
    // The same pass from the END of the array towards index 0 (objects made last first: the HUD's widgets of a level are created after most of
    // the level). `cursor` is the next index to visit (start: ObjectCount() - 1); the return value is the next one, -1 when index 0 was visited.
    s32 SweepObjectsDown(s32 cursor, int max_objects, int budget_us, const std::function<void(u64 object, const ObjectHeader& h, u32 item_flags)>& visit);
    // a class that is not in the index (the index is one pass over a growing array; a class registered behind its cursor is never met) is learned
    // from a live object: its class pointer and the Super chain above it enter the index under their object names. Returns how many names were new.
    int LearnClassChain(u64 cls);
    // Why FindPropertyInfo has no answer: "class X is not indexed", "X.p is not in the property list of X" or "the property list of X could not be read
    // completely". Empty when the property is found.
    std::string WhyNoProperty(std::string_view class_name, std::string_view prop_name);
    u64 FindClass(std::string_view name) const;   // first UClass / generated class with that object name (0: none)
    // every class object met under that name (the first one is FindClass, up to 4 more are kept): a second object with the same name does not hide the first
    // one's property list, and the first one is not the only candidate when its property chain is empty or short (a class met while it was still being built)
    std::vector<u64> FindClasses(std::string_view name) const;
    // the log line that settles "property missing" on the next run: for each class object of that name its address, outer (package), size, and per struct
    // of the Super chain how many properties were walked, whether the walk was complete, and the first names; then what the cache said and what a fresh walk finds.
    std::string DescribeWalk(std::string_view class_name, std::string_view prop_name);
    // the raw Children chain of a struct: each node's address, class and name (properties and functions alike), at most `max` nodes. Settles "the live walk misses a
    // property the static table has": either the node is not in the chain, or it is there under another class or name.
    std::string DescribeChildren(u64 strct, int max);
    u64 FindStruct(std::string_view name) const;  // first UScriptStruct with that name

    // -- properties --
    // Properties of `strct` (and its supers when include_supers): entries of the Children chain whose class name ends in
    // "Property" (UFunction and other entries are skipped, their Next is still followed). visit returns false to stop.
    // Returns true when every chain was read to its end (no read failure, cycle or cap).
    bool WalkProperties(u64 strct, bool include_supers, const std::function<bool(const PropInfo&)>& visit);
    bool ReadProperty(u64 property, PropInfo& out); // one property object by address; false if not a *Property
    bool FindProperty(u64 strct, std::string_view name, PropInfo& out);
    std::optional<PropInfo> FindPropertyInfo(std::string_view class_name, std::string_view prop_name); // cached
    std::optional<u32> FindPropertyOffset(std::string_view class_name, std::string_view prop_name);
    std::string DescribeExtra(const PropInfo& p); // struct / class / inner type name for logging

    // -- object graph --
    // The first object reachable from `root` (the root itself first) whose class is `class_name` or derives from it,
    // following ObjectProperty fields and TArray<ObjectProperty> fields, at most max_depth levels and max_nodes objects.
    u64 FindInstanceOf(u64 root, std::string_view class_name, int max_depth, int max_nodes);

    // -- engine chain --
    // GameViewport / GameInstance / LocalPlayers / PlayerController / Pawn offsets: by name when the class index has the
    // classes, the verified fixed value otherwise. A disagreement is flagged and the by-name value is used.
    ChainOffsets ResolveChainOffsets();
    PlayerChain WalkPlayerChain(const ChainOffsets& offsets);
    void SetChainRecheck(u64 walks) { chain_recheck_ = walks ? walks : 1; } // see WalkPlayerChain

    // -- self-check: the live-run self-check plus cross-checks --
    SelfCheckResult SelfCheck();

private:
    struct ClassCache {
        std::string name;
        std::vector<std::string> chain; // own name first, then supers
        bool is_class{}, is_struct{};
        bool chain_done{};
    };
    struct ObjSlot {
        u32 offset{}, dim{};
        bool array{};
    };
    bool NameEntry(u32 index, u64& entry);
    bool ReadUnits(u64 at, bool wide, std::size_t max_units, std::string& out, std::size_t* units = nullptr);
    ClassCache* ClassInfo(u64 cls);
    bool ReadFieldHead(u64 node, u8 (&head)[0x30]);
    bool DecodeProperty(u64 node, const u8 (&head)[0x30], const std::string& type, u64 owner, PropInfo& out);
    const std::vector<ObjSlot>* ObjectSlots(u64 cls);

    const EdenDsmodHostApi* host_{};
    Roots roots_{};
    ReadStats stats_{};
    bool fast_walk_{}, in_win_read_{};
    s64 fw_count_t_{}, fw_chunk_t_{};
    s32 fw_count_{};
    u64 fw_chunks_[64]{};
    u64 hdr_win_base_{};
    int hdr_win_served_{}, hdr_win_poor_{}, hdr_win_off_{}; // objects the current window served; consecutive poor windows; calls left with windows off (neighbours not adjacent in memory)
    std::vector<u8> hdr_win_; // the window ReadHeaderWin keeps
    bool strict_name_index_{};
    u64 names_root_{};
    std::unordered_map<u32, std::string> name_cache_;
    std::unordered_map<u64, ClassCache> class_cache_;
    std::unordered_map<u64, std::vector<ObjSlot>> slot_cache_;
    std::unordered_map<std::string, u64> classes_, structs_;
    std::unordered_map<std::string, u64> classes_lc_; // lower-case name -> class (UE names compare case-insensitively); the exact name is looked up first
    std::unordered_map<std::string, std::optional<PropInfo>> prop_cache_; // found properties only (a property that was missing is in prop_neg_)
    std::unordered_map<std::string, s64> prop_neg_;                         // key -> when a COMPLETE walk found nothing; trusted for kNegativeTtlUs, then asked again
    std::unordered_map<std::string, std::vector<u64>> class_alts_;
    static constexpr s64 kNegativeTtlUs = 2000000;
    void AddClassAlt(const std::string& name, u64 cls);
    s32 index_cursor_{};
    u64 chain_walks_{}, chain_recheck_{1}, isa_ptr_[5]{}, isa_walk_[5]{};
    bool index_done_{};
    bool index_primed_{};
};

// =====================================================================================================================
// HUD values: level curve, cooldown arithmetic, and the readers for slots, effects, arrows and emeralds.
// Source of every fact below: static analysis of the game's code and property tables.
// =====================================================================================================================

// ---- level curve (pure; reimplements main's 0x578610 / 0x5784b0 / 0xaf4ee0, see cooldown-xp/xp.py) -------------------
// t[0] = 500, t[k+1] = t[k] + 1100 + 600 k, 1,666 thresholds, then 1,000,000 XP per level. level = 1 + count(t <= xp).
inline constexpr std::size_t kXpTableSize = 1666;
inline constexpr s64 kXpFirst = 500, kXpStep = 600, kXpCap = 1000000;
struct XpLevel {
    bool valid{};         // false for a negative or out-of-range XP
    s32 level{};          // 1-based
    s64 start{}, end{};   // XP at the start of this level and of the next one
    s32 progress_pm{};    // floor(1000 * (xp - start) / (end - start)), 0..999 (never 1000: the next level starts at `end`)
};
XpLevel LevelFromXp(s64 xp);              // valid for 0 <= xp <= INT32_MAX (mXp is an int32)
std::size_t XpTableCount();               // generated thresholds (kXpTableSize)
s64 XpThreshold(std::size_t k);           // t[k]; 0 when k is out of range

// ---- cooldown arithmetic (pure) ---------------------------------------------------------------------------------
// remaining = start - now + duration. False when the numbers cannot be a cooldown: non-finite, duration not in
// (0, 1e6], now outside [0, 1e9], start outside [0, now + 1]. On true, `remaining` is clamped to [0, duration] (0 = expired).
bool CooldownRemaining(float now, float start, float duration, float& remaining);
// ceil(1000 * remaining / duration) clamped to 0..1000: any remaining time reads as at least 1, so "cooling" never rounds to ready.
s32 PermilleRemaining(float remaining, float duration);

// Letters, digits and single spaces only: everything else becomes a space. Used for every text the host may draw (.diag keys).
std::string DiagSafe(std::string_view s, std::size_t max_len = 480);

// ---- static facts that have NO UProperty (every one keyed to build 13F573E3017996E41E3018A128EA6944 only) -------------
// Status: D = verified statically by the static analysis (disassembly), I = inferred.
// A fact with a UProperty (HudField below, mXp, Health, ...) is resolved by name; its fixed offset is only a cross-check.
namespace Static {
// ASC: the component the cooldown effects hang on. Its identity (pawn+0x8b0) is item 1 of the live-run list.
inline constexpr u64 AscWorld = 0xf0;            // D  [ASC+0xf0] = UWorld*. the static analysis (a)(b); no code address given.
inline constexpr u64 WorldTimeSeconds = 0x528;   // D  f32 TimeSeconds. UWorld::Tick, 0x2d81814.
// Active effect container, at ActiveGameplayEffects (a property, 0x838). Per-effect code at 0xa5660.
inline constexpr u64 EffData = 0xe0;             // D  container+0xe0: FActiveGameplayEffect* data
inline constexpr u64 EffNum = 0xe8;              // D  container+0xe8: int32 num
inline constexpr u64 EffStride = 0x378;          // D  sizeof one effect
inline constexpr u64 EffSpec = 0x18;             // D  e+0x18: the spec; its first member is Def (the effect definition pointer)
inline constexpr u64 EffDuration = 0x70;         // D  e+0x70: f32 Duration
inline constexpr u64 EffStartTime = 0x2d8;       // D  e+0x2d8: f32 StartWorldTime
inline constexpr u64 EffSkipFlag = 0x2df;        // D  e+0x2df: u8, non-zero = skip the effect
inline constexpr u64 EffBlock = 0x2e0;           // the bytes of one effect this reader looks at (up to and including the flag)
// The three TArray<FName> that can carry a cooldown tag. THE SHAPE IS D; WHICH ONE CARRIES THE TAG IS I (live-run item 2).
inline constexpr u64 DefTagsA = 0x2b8;           // Def+0x2b8: data, +0x2c0 num
inline constexpr u64 DefTagsB = 0x318;           // Def+0x318: data, +0x320 num
inline constexpr u64 SpecTags = 0x178;           // (e+0x18)+0x178: data, +0x180 num
// Cheap fallback: the ASC's tag-count array (0xfab250).
inline constexpr u64 AscTagCounts = 0xf88;       // D  TArray header (data, +0xf90 num)
inline constexpr u64 TagCountStride = 0x14;      // D  FName at +0, int32 count at +8
inline constexpr u64 TagCountValue = 8;          // D
// Components of an actor: AActor::OwnedComponents, a TSet<UActorComponent*>. Offset from the static analysis (D); the TSet element layout
// (16-byte elements: pointer, HashNextId, HashIndex; free slots hold links instead of a pointer) is UE 4.22 source knowledge (I).
inline constexpr u64 ActorOwnedComponents = 0x2b0;
inline constexpr u64 SetElementStride = 16;
// Emeralds: the game's getter 0xb234a0 (LootUnlocker.GetEmeraldCount). The save-data object is mSaveData (a property).
inline constexpr u64 SaveVecBegin = 0xf8;        // D  CharacterSaveData+0xf8: begin of a vector of 12-byte entries
inline constexpr u64 SaveVecEnd = 0x100;         // D  +0x100: end
inline constexpr u64 SaveEntrySize = 12;         // D  {u64 key, i32 amount}
inline constexpr u64 EmeraldKeyGlobal = 0x8509690; // I  main+0x8509690: .bss pointer p; key = *(u64*)p, flag u8 at p+8 must be non-zero
inline constexpr u64 EmeraldKeyFlag = 8;         // I
// Arrows: ArrowItemSlot::GetCount 0xcdb8f0 returns slot+0x1fc (ItemSlot.Count, a property) only while this weak pointer is valid.
inline constexpr u64 ArrowWeakPtr = 0x2a8;       // D  FWeakObjectPtr {int32 index, int32 serial}; checked as a diagnostic only
// The hotbar widget of an item slot (DungeonsHotbarSlotItemSlotLite, class size 0x2b0). Its refresh function 0x604400 stores one byte at
// +0x2ad: bit0 of `w20`, which is 1 when ItemSlot::CanActivateSlot (0xd55d00) says no, or when 0xd51ef0 says the item is not
// usable; the widget then greys its icon (virtual call with ~w20). The byte is not a UProperty (the property table ends at 0x2a0).
// Location and writer D; "1 = greyed, 0 = usable" I (read from the disassembly, never seen on a live process).
inline constexpr u64 WidgetDisabled = 0x2ad;
// the sibling byte +0x2ac is the widget's cached "busy" state: its Tick polls ItemSlot::IsBusy (0xd55d80: ItemSlot.Instance->IsBusy(), vtable +0x660; false for most items,
// the toggled-on state of a TogglableItemInstance, an active bee nest, a thrown fishing hook, arrow crafting) at 0x604310, and when it changes shows or hides BusyFrameLite (+0x250,
// visibility 4 / 1) and hides or shows InnerFrameDecorLite and InnerDecorINVBoxLite; SetBusy (0x604800) writes the same byte. The page's gold "active" border follows it.
// Location and writer D (disassembly of 0x604310, 0x604800; the sibling byte +0x2ad is the one device runs confirmed); "1 = busy" D, never seen live. +0x2a8 is the activation flash
// timer (a float, 1.0 at StartActiveFlash 0x6046d0, counting down to 0 over about a second; ActivatedFrameLite and ItemActivateFlashLite fade with it): logged only.
inline constexpr u64 WidgetBusy = 0x2ac;
inline constexpr u64 WidgetFlash = 0x2a8;
// the facts the rebuilt usable / busy state reads (every one without a UProperty; D = read from the disassembly, I = inferred; main+ values are for build 13f573e3 only, as the other globals).
// ItemSlot::CanActivateSlot 0xd55d00: Instance != 0, Count != 0, byte slot+0x224 == 0, owner not dead (0xa227d0), then ItemInstance vfunc +0x640. IsBusy 0xd55d80 = instance vfunc +0x660.
inline constexpr u64 SlotCountToBlocked = 0x1fc;       // D ItemSlot.Count, read together with the byte at +0x224 in one read
inline constexpr u64 SlotBlockedByte = 0x224;          // D "slot busy" byte checked by CanActivateSlot (0 = free)
inline constexpr u64 InstBlocker = 0x4b8;              // D ItemInstance+0x4b8: an interface whose vfunc +0x18 blocks activation (not rebuilt: its target was not found; the cooldown stands in, I)
inline constexpr u64 InstItemKey = 0x4d0;              // D ItemInstance.ItemId, the key of the item definition table (two int32)
inline constexpr u64 TogglableOn = 0x4e6;              // D TogglableItemInstance: on (also its IsBusy 0x730c30); +0x4e7 = may be switched off (its CanActivate 0x731120 returns it while on)
inline constexpr u64 ArrowCraftBusy = 0x51c;           // D ArrowCraftingItemInstance IsBusy 0xced590 returns this byte
inline constexpr u64 ArrowCraftWeak = 0x520;           // D weak pointer whose target's vfunc +0x418 (a slot's count) > 0 blocks activation (0xced5a0); target class I (ItemSlot / ArrowItemSlot)
inline constexpr u64 ArrowCraftEquip = 0x528;          // D EquipmentComponent (a property); CanActivate ends with "the equipment's slot of type 0xf holds an instance" (a bow)
inline constexpr u64 BeeBusyByte = 0x508, BeeNestPtr = 0x500; // D BeeNestItemInstance IsBusy 0xceebe0: byte != 0 or nest pointer != 0
inline constexpr u64 FishHookPtr = 0x508;              // D FishingRodItemInstance IsBusy 0xcff160: the thrown hook pointer != 0
inline constexpr u64 ItemDefRegistry = 0x850a2c0;      // I main+: the item definition table (entries at +0, buckets at +0x38 / *(+0x40), bucket count at +0x48; entry 0x18 bytes: key, value, next at +0x10)
inline constexpr u64 ItemDefCost = 0x94;               // D definition + 0x94: the soul cost (d1cdf0, what GetSoulCost 0xcea5f0 returns)
inline constexpr u64 WidgetMinClassSize = 0x2ae;  // the widget class must be at least this big for the byte to be inside it
// FUObjectItem::Flags (UE 4.22 EInternalObjectFlags) and UObject flags (EObjectFlags) that mark an object as dead or a template.
inline constexpr u32 kItemUnreachable = 1u << 28, kItemPendingKill = 1u << 29;
inline constexpr u32 kObjClassDefault = 0x10, kObjBeginDestroyed = 0x8000, kObjFinishDestroyed = 0x10000;
} // namespace Static

// The four item slots. Identified by the FName in their cooldown provider (D), or by object name when that is unreadable.
struct SlotRow {
    const char* key;         // manifest key stem: art1 .. art3, potion
    const char* object_name; // D  name given by the PlayerCharacter constructor (0x6c5190)
    const char* tag;         // D  cooldown tag at EffectBasedCooldownProvider+0x38
    u8 slot_type;            // D  ItemSlot.SlotTypeId (12 = artifact, 0 = potion)
};
inline constexpr int kSlotCount = 4; // art1, art2, art3, potion (index 3)
extern const SlotRow kSlotRows[kSlotCount];

// Hard caps on every loop in the HUD readers.
inline constexpr int kMaxEffects = 256;
inline constexpr int kMaxTagsPerArray = 64;
inline constexpr int kMaxTagCounts = 256;
inline constexpr int kMaxComponents = 512;
inline constexpr int kMaxSpawnedAttributes = 64;
inline constexpr int kMaxSaveEntries = 1024;

// ---- fields resolved by property name (fixed offset = cross-check) -----------------------------------------------------
enum HudField : int {
    F_AckPawn,      // PlayerController.AcknowledgedPawn 0x3b0 (D)
    F_PawnAsc,      // BaseCharacter.AbilitySystem 0x8b0 (D)
    F_PawnEquip,    // PlayerCharacter.EquipmentComponent 0xe68 (D)
    F_PawnXp,       // PlayerCharacter.PlayerExperienceComponent 0xe90 (D)
    F_PawnLazySave, // PlayerCharacter.CharacterLazySaveComponent 0xee0 (D)
    F_EquipSlots,   // EquipmentComponent.EquipmentSlots 0x130 (D)
    F_AscSpawned,   // AbilitySystemComponent.SpawnedAttributes 0x188 (D)
    F_AscEffects,   // AbilitySystemComponent.ActiveGameplayEffects 0x838 (D)
    F_SlotCount,    // ItemSlot.Count 0x1fc (D)
    F_SlotProvider, // ItemSlot.CooldownProvider 0x230 (D)
    F_SlotType,     // ItemSlot.SlotTypeId 0x1f8 (D)
    F_SlotInstance, // ItemSlot.Instance 0x208 (offset D; "holds an item" meaning I)
    F_ProvTag,      // EffectBasedCooldownProvider.CooldownTag 0x38 (D)
    F_BpComps,      // Actor.BlueprintCreatedComponents 0x310 (D), looked up through PlayerCharacter
    F_SaveData,     // CharacterSerializeComponent.mSaveData 0x100 (D)
    F_WidgetSlot,   // DungeonsHotbarSlotItemSlotLite.ItemSlot 0x230 (D): the ItemSlot a hotbar widget shows
    F_ItemIdName,   // ItemInstance.ItemIdName 0x450 (D), a NameProperty: the internal id of the item ("populated" is I)
    // the arrow counter's own source (optional rows: a build without them only loses the special arrows, nothing else)
    F_AmmoSlot,     // RangedAttackComponent.AmmoSlot 0x360 (D), a weak pointer {index, serial}: the slot the game's hexagon counts (GetCurrentAmmoSlot 0xafbd00 resolves it)
    F_AmmoClass,    // ArrowItemSlot.AmmoCounterLiteContentWidgetClass 0x268 (D), a class: the counter widget of this ammunition (UMG_ArrowCounter_<Type>Lite_Content_C)
    F_N
};
struct FieldRef {
    u32 value{};      // the offset used: by-name when found, else the fixed one
    u32 fixed{};
    bool by_name{};   // value came from reflection
    bool mismatch{};  // by-name value differs from the fixed one
    bool bad_type{};  // found by name but not the property type this reader expects: the feature that needs it is off
};
struct HudOffsets {
    FieldRef f[F_N];
    bool resolved{}; // every field found by name
    int Mismatches() const;
    int BadTypes() const;
    std::string Describe() const; // letters, digits and spaces only: names of fields that are not by-name, mismatched or mistyped
};

// ---- live-run checklist -----------------------------------------------------------
enum class CheckState { Ok, Fail, Pending, Manual };
struct HudCheckItem {
    std::string id;
    CheckState state{CheckState::Pending};
    std::string detail;
};
struct HudCheck {
    std::vector<HudCheckItem> items;
    std::string Summary() const; // letters, digits and spaces only
    std::string Details() const; // one line per item
};

// ---- the ammunition of the arrow counter --------------------------------------------------------------------------
// One kind per counter widget class of the game (UMG_ArrowCounter_<X>Lite_Content_C) and per ArrowItemSlot component of BP_PlayerCharacter.
enum AmmoKind : int { AK_Normal, AK_Fire, AK_Lightning, AK_Harpoon, AK_Rocket, AK_Conduit, AK_Poison, AK_Tnt, AK_Torment, AK_Trident, AK_Void, AK_Other, AK_N };
const char* AmmoKindName(int kind); // words
int AmmoKindOfWidget(std::string_view widget_class_name); // -1 when the name is not one of the game's counters
int AmmoKindOfSlotName(std::string_view slot_object_name); // -1 when not one of the pawn's arrow slots

// ---- the HUD reader ------------------------------------------------------------------------------------------------
struct HudStats {
    u64 walks_quick{}, tag_cache_hits{};
    u64 walks{}, walk_fail{}, walk_oversize{}, effects_seen{}, effects_skipped{}, effects_bad{}, effects_expired{};
    u64 count_fail{}, disagree{}, slot_name_mismatch{}, slot_type_mismatch{}, resolves{}, torn_effects{};
    // the tag-count array and the effect walk can differ for a moment; these say which kind of difference it was
    u64 count_lag{};          // count says cooling, the walk found only an expired effect that is still in the container (benign)
    u64 skipped_match{};      // count says cooling, the walk found only an effect with its skip flag set
    u64 disagree_persist{};   // a disagreement that lasted two walks in a row (the others were one-walk blips)
    u64 fallback_hits{};      // a cooldown tag found only in a Def array (the confirmed array, spec+0x178, did not carry it)
    u64 cd_starts{}, cd_ends{}, early_ends{}; // cooldown episodes seen by the walk; early = ended before the time it started with
    u64 count_leads{};        // the tag count said cooling before any matching effect was in the container
    u64 widget_sweeps{}, widget_found{}, widget_dups{}, widget_lost{}, usable_reads{}, usable_bad{}, widget_small{};
    u64 widget_visits{};      // objects the widget passes looked at (a pass ends when all three slots are matched: it need not reach index 0)
    u64 widget_tail_passes{}, widget_tail_visits{};
    u64 widget_skip_heavy{}, widget_skip_resolving{}, widget_skip_budget{}; // ticks where the pass was due but did not run, by reason
    u64 widget_paused{};      // samples a pass stood still because the page does not show the dock
    u64 widget_cands{};       // hotbar widget instances the passes have seen (kept; matched to the slots again every 30 samples, without a pass)
    u64 widget_rematched{};   // ... and how many times that match found a widget a pass had missed
    u64 id_reads{}, id_none{}, id_notitem{};
    int ack{};          // 0 unknown, 1 equals the pawn, 2 differs, 3 unreadable
};

class Hud {
public:
    explicit Hud(Reflection& ue) : ue_(ue) {}

    // Property names to offsets, once the class index exists. Cached; call again until `offsets().resolved`.
    void ResolveOffsets();
    const HudOffsets& offsets() const { return off_; }

    // The current pawn and its controller (0 = none). A different pawn drops everything that was cached for the old one.
    void SetPawn(u64 pawn, u64 controller);
    u64 pawn() const { return pawn_; }
    // Called every sample. Structure (ASC, slots, attribute sets) is re-found only when the pawn changed, something stopped
    // verifying, or after a 2 s / 10 s retry. The effect walk, tag counts, presence and emeralds run at most every kWalkEvery
    // samples (10 Hz at the host's 60 Hz sample rate); arrows are read every call.
    // `heavy_ok` false = the module gave this sample's one heavy slot to another section: the structure resolution, the widget pass, the
    // effect walk and the emerald read wait (they stay due and run in the next sample that is given the slot); the few light reads still run.
    void Tick(u64 sample, bool heavy_ok = true);
    // True when Tick would do heavy work in this sample (a structure step, a widget pass step, the effect walk): the module's one heavy slot per
    // sample goes round the sections that have something due.
    bool HeavyDue(u64 sample) const;
    // The dock page is shown: only then does a widget pass run (a lost or missing widget is looked for while the page needs it).
    void SetWantWidgets(bool want) { want_widgets_ = want; }
    bool WantWidgets() const { return want_widgets_; }
    // while true, an arrow count of 0 is not given out (Arrows() has nothing): after a level load the game's slot reads Count 0 with a valid weak pointer for 2 to 5 s before it fills in the
    // real number. The module sets it for a few seconds after a load and after a new hero; a count above 0 is always given.
    void SetArrowZeroHold(bool hold) { arrow_zero_hold_ = hold; }
    bool Resolving() const { return resolving_; } // the structure step is part way (it resumes in the next heavy sample)
    static constexpr u64 kWalkEvery = 6;
    u64 next_emerald_{0}; // the unpaced emerald read's own schedule (see Hud::Tick)
    static constexpr u64 kHoldScalar = 6;  // samples a value stays valid after its last good read
    static constexpr u64 kHoldSlow = 24;   // the same for values read at 10 Hz
    // the module reads the game about 3 times a second (mcd_rates.h). `period` is the number of ticks between two passes (1 = every tick, as before): a value must
    // outlive two of them, the cooldowns advance on the module's own clock between passes, and Touch keeps the tick number current on the ticks that read nothing.
    void SetPeriod(u64 period);
    void Touch(u64 sample) { sample_ = sample; }
    // The structure is found, no pass is part way and the widgets are known: from here on a pass is only the periodic reads, and the module runs it at the sample rate.
    bool Settled() const;
    // the widget pass is running and the dock page is shown (the hotbar widgets are missing): the module gives the HUD lane most of the heavy slots until it ends
    bool SweepUrgent() const;
    // the direct path to the hotbar widgets (controller.SharedUI.PlayerHUD.<hotbar>.PermanentItemSlotsLite.PermanentItemNLite, every step by property name, offsets read from each
    // live object's own class). It replaces the pass over the object array as the way the three widgets are found; the pass starts only as a fallback (a property name is missing in the live
    // class, or the path has not delivered kPathGraceUs after the hero appeared) and, in the log-only variants (probe on), runs beside the path for comparison. Every widget the path
    // names goes through the same checks as one the pass met (live object, class, ItemSlot equal to the pawn's slot) before it is handed on; the hider validates it again before any store.
    void SetPathProbe(bool on) { path_probe_ = on; }
    static constexpr s64 kPathGraceUs = 5000000;   // the fallback pass starts this long after the hero appeared when the path has not delivered
    // how long a missing property of the path has to stay missing before the pass over the object array starts for it; a test sets 0 to describe the fallback quickly
    static void SetPathMissingGraceUs(s64 us) { path_missing_grace_us_ = us; }
    static inline s64 path_missing_grace_us_ = kPathGraceUs;
    static constexpr u64 kPathRecheck = 60;        // ticks between two cheap re-reads of a held path (5 reads)
    struct PathStats {
        u64 resolves{}, resolve_reads{};  // full walks of the chain, and the reads they made
        u64 rechecks{}, recheck_reads{};  // cheap re-reads while held, and the reads they made
        u64 resolve_max{};                // the most reads one walk made
        u64 learns{}, delivered{}, rejected{}, fallback_opened{}, class_changes{};
        u64 lines{};
    };
    const PathStats& path_stats() const { return path_stats_; }
    bool PathHeld() const;   // the three widgets (of the slots known) are the ones the path named
    bool SweepAllowed() const { return path_probe_ || path_fallback_; }
    u64 World(); // the world object the ability system component points at (two reads; 0 = not found)
    bool TickPart(u64 sample, bool heavy_ok, int part); // one part of a paced pass: see mcd_ue.cpp
    static constexpr int kPassParts = 4;

    // Holders of the module's scalar rows. 0 when not (yet) found.
    u64 HolderAttrSet(std::string_view class_name);       // from ASC.SpawnedAttributes, by class name
    u64 HolderPawnMember(std::string_view property_name); // a component pointer on the pawn, by property name

    bool StructureComplete() const;
    std::optional<s32> Cooldown(int slot) const;   // 0..2 artifacts, 3 potion: remaining permille 0..1000
    std::optional<bool> Present(int slot) const;   // 0..2: the slot holds an item
    std::optional<s32> Arrows() const;
    // the game's arrow counter is the CURRENT AMMO SLOT of the pawn's RangedAttackComponent (UMG_Hotbar_ArrowSlot_WidgetLite calls GetCurrentAmmoSlot and shows its GetDisplayCount, which is
    // ItemSlot.Count for an ammo slot). The pawn owns one ArrowItemSlot per ammunition (BP_PlayerCharacter: ArrowItemSlot, BurningArrowSlot, ThunderingArrowSlot, ... see AmmoKind); a quiver makes
    // its slot the current one. Arrows() stays the normal slot's count.
    struct AmmoInfo {
        bool valid{};      // the current ammo slot was read (and is an ArrowItemSlot of this pawn)
        bool special{};    // it is not the normal arrow slot and holds arrows: the hexagon shows its number and its type
        int kind{-1};      // AmmoKind of the current slot, -1 unknown
        s32 count{-1};     // the current slot's Count
        s32 normal{-1};    // the normal slot's Count
        u64 slot{};
        std::string name, widget; // the slot's object name and its counter widget class name (words, for the log)
    };
    AmmoInfo Ammo() const;
    std::string DiagAmmo() const;
    std::optional<s32> Emeralds() const;            // from the save-data vector; its key is INFERRED
    const std::string& EmeraldStatus() const { return emerald_status_; }
    u8 ArrayMask(int slot) const { return slot >= 0 && slot < kSlotCount ? arrays_[slot] : 0; } // bit0 DefTagsA, bit1 DefTagsB, bit2 SpecTags
    bool Disagree(int slot) const { return slot >= 0 && slot < kSlotCount && disagree_[slot]; }
    int CooldownSource(int slot) const { return slot >= 0 && slot < kSlotCount ? cd_src_[slot] : 0; } // 0 none, 1 effect walk, 2 tag count
    // Slot usable according to the game's own hotbar widget (0..2 artifacts): false = the game greys the icon (not enough souls,
    // or the slot is busy, or the item cannot be used). nullopt when no widget was found for the slot or the byte is not 0 / 1.
    std::optional<bool> SlotUsable(int slot) const;
    // the game's own "busy" (active) state of the hotbar widget of an artifact slot (0..2): true while the game shows its busy frame; nullopt without a read
    std::optional<bool> SlotActive(int slot) const;
    // the hotbar widget's Tick writes the greyed (+0x2ad) and busy (+0x2ac) bytes, and does not tick while the dock is hidden. While the module hides
    // the dock both states are rebuilt from the game's own state (see RebuildSlot); while it is visible the widget byte is the truth and every disagreement with the rebuild is logged.
    void SetDockHidden(bool hidden) { dock_hidden_ = hidden; }
    void SetSouls(bool valid, double souls) { souls_ok_ = valid; souls_ = souls; }
    // the hero's health. CanActivateSlot (0xd55d00) is false while the owner's health component says health <= 0 (0xa227d0, tail test `fcmp s8,#0; cset le`), so the hotbar widgets
    // grey every slot while the hero is dead. Not readable: the rebuild cannot judge (unknown), as for the souls.
    void SetHealth(bool valid, double health) { health_ok_ = valid; health_ = health; }
    // a level is loading (the loading screen is up, or the inventory has not arrived yet): the old slots have no instance then, so nothing is rebuilt or compared
    // `pause` stops only the comparison with the widget (dock visible) and its streaks; with the dock hidden the rebuild keeps running, so its result is there before the loading screen ends
    //. `freeze` is the 400 ms between the start of the load and the screen being shown: nothing is rebuilt, so the slots do not change before the screen is up.
    void SetRebuildPause(bool pause, bool freeze) { rb_pause_ = pause; rb_freeze_ = freeze; }
    std::string DiagRebuild() const;
    // The hotbar widget the last sweep matched to artifact slot 0..2 (0 = none): the player's own, found by its ItemSlot pointer. The dock hider uses them
    // as the anchors that name the live dock among the copies of the same widget classes the game keeps for other screens.
    u64 SlotWidget(int slot) const { return slot >= 0 && slot < 3 ? widget_[slot] : 0; }
    // what the dock hider is given to start from: the matched widget of each slot, else a live instance of the hotbar widget class that a pass has seen
    // but could not match to a slot (yet): it is a real hotbar widget all the same, and the hider checks its liveness itself. the pass found the
    // matched widgets 80 s late; the instances were there all along.
    std::array<u64, 3> Anchors();
    // The internal item id of the item in slot 0..3 (ItemInstance.ItemIdName), raw as the game stores it; nullopt for an empty
    // slot, an instance that is not an ItemInstance, or the name "None".
    std::optional<std::string> ItemId(int slot) const;
    // One line per cooldown start / end / early end / count lead and per change of difference class, oldest first; clears them.
    std::vector<std::string> TakeEvents();
    const HudStats& stats() const { return stats_; }

    // Letters, digits and spaces only.
    std::string DiagStructure() const;
    std::string DiagCooldown() const;
    std::string DiagUsable() const;
    std::string DiagEvents() const; // the last few events, for a text key
    HudCheck Check() const;

private:
    struct TagKey {
        u32 idx{}, num{};
        bool known{};
    };
    struct Structure {
        u64 asc{}, world{}, xp{}, lazy{}, equip{}, arrow{}, ranged{};
        struct AmmoRec {
            u64 obj{};
            int kind{-1};
            std::string name, widget;
            bool weak_ok{};
        };
        std::vector<AmmoRec> ammo; // every ArrowItemSlot of the pawn
        u64 slot[kSlotCount]{};
        u64 provider[kSlotCount]{};
        TagKey tag[kSlotCount];
        bool by_tag[kSlotCount]{};
        std::vector<u64> spawned;
        int n_equip{}, n_bp{}, n_owned{};
    };
    bool Usable(HudField f) const { return !off_.f[f].bad_type && off_.f[f].value != 0; }
    u64 Ptr(u64 base, HudField f);
    bool Good(u64 object, std::string_view class_name);
    bool StableHeader(u64 at, TArrayHeader& h);
    void Reset();
    void ResolveStep(s64 deadline);
    void ResolveComponent(u64 c);
    void VerifyStructure();
    void CollectComponents(std::vector<u64>& out);
    void ArrowStep();
    bool Walk();
    void WidgetStep(s64 t_end);
    bool WidgetSweepWanted() const;
    void SlowStep(bool light, bool heavy);
    void ReadUsable();
    void ReadItemIds();
    void HudHead(u64 sample, bool heavy_ok, s64 t_end, s64 widget_end = 0);
    void Event(std::string line);
    bool ScanNames(u64 header_at, const TagKey (&tags)[kSlotCount], bool (&hit)[kSlotCount], const bool* want = nullptr);
    bool TagCounts(bool (&cooling)[kSlotCount]);
    void ReadPresence();
    void ReadEmeralds();

    Reflection& ue_;
    HudOffsets off_;
    HudStats stats_;
    u64 pawn_{}, controller_{}, sample_{};
    u64 next_resolve_{}, next_verify_{}, next_walk_{}, next_offsets_{};
    int resolve_attempts_{};
    Structure st_;
    bool structure_valid_{};
    u64 world_verified_{};
    // results, with the sample until which each stays valid
    s32 cd_pm_[kSlotCount]{};
    // what the walk saw of the running cooldowns, to advance them between passes on the module's own clock
    float cd_rem_[kSlotCount]{}, cd_dur_[kSlotCount]{};
    s64 cd_clock_us_[kSlotCount]{};
    float last_walk_now_{-1.0f};
    struct TagCacheEntry {
        u64 addr, def, start;
        u32 dur;
        u64 filled;
        bool a[kSlotCount], b[kSlotCount], c[kSlotCount];
    };
    std::vector<TagCacheEntry> tag_cache_;
    u64 tag_sig_{}, walk_n_{};
    static constexpr u64 kTagCacheAge = 30; // walks (10 s at the default rate) after which an effect's tags are read again
    u64 ack_n_{};
    u64 pres_ptr_[3]{}, pres_sample_{~0ull}, weak_n_{};
    bool pres_ptr_ok_[3]{};
    u64 quick_n_{}, usable_pass_{}, em_key_{}, em_key_save_{}, em_key_n_{};
    static constexpr u64 kFullWalkEvery = 3; // every third pass reads the effects even when the count says nothing cools
    bool clock_running_{true};
    u64 hold_scalar_{kHoldScalar}, hold_slow_{kHoldSlow}, period_{1};
    u64 cd_until_[kSlotCount]{};
    u8 cd_src_[kSlotCount]{};
    u8 arrays_[kSlotCount]{}; // sticky until the pawn changes
    bool disagree_[kSlotCount]{};
    bool present_[kSlotCount]{};
    u64 present_until_[kSlotCount]{};
    s32 arrows_{};
    u64 arrows_until_{};
    bool arrow_weak_ok_{};
    bool arrow_zero_hold_{};   // set by the module, not reset with the pawn
    bool arrow_known_{};       // the weak pointer has been valid since the pawn was set: only then is Count the game's number
    void CheckArrowWeak();
    // usable and busy rebuilt from game state
    struct Rebuilt {
        bool known{};
        bool disabled{}, busy{};
        int cls{};          // 0 base ItemInstance (or a Blueprint class that adds nothing), 1 togglable, 2 arrow crafting, 3 bee nest, 4 fishing rod
        float cost{-1};
        s32 count{-1};
        bool cooling{}, blocked{}, toggled{}, empty{}, held{};
        std::string why;    // the first reason it is disabled, for the log
    };
    bool RebuildSlot(int i, Rebuilt& r);
    float ItemCost(u64 inst);
    bool BowEquipped(u64 equip);
    void RebuildStep();
    bool dock_hidden_{}, souls_ok_{}, health_ok_{};
    double health_{};
    double souls_{};
    u64 rb_inst_[3]{};
    int rb_cls_[3]{};
    float rb_cost_[3]{-1, -1, -1};
    u64 rb_cost_retry_[3]{};
    u8 rb_cost_tries_[3]{};     // failed cost lookups since the item changed: the rebuild waits for the cost, up to three lookups
    bool rb_hold_[3]{};         // the disabled value of the last pass in which the item was not busy (the widget does not refresh it while busy)
    bool rb_hold_valid_[3]{};
    bool rb_pause_{}, rb_freeze_{};
    u32 rb_mode_logs_{}, rb_unknown_n_{}, rb_pause_n_{};
    u8 widget_byte_[3]{};         // the last disabled byte read from the widget, apart from the published state (the rebuild writes usable_raw_ while hidden)
    bool widget_byte_seen_[3]{};
    u64 rb_pass_{}, rb_bow_until_{};
    bool rb_bow_{};
    u8 rb_streak_[3]{};
    bool rb_disagree_[3]{};
    u32 rb_logs_{}, rb_agree_n_{}, rb_disagree_n_{}, rb_used_n_{};
    bool rb_hidden_last_{};
    s32 rb_last_[3]{-1, -1, -1};
    // the current ammo slot
    void AmmoStep();
    void ChooseNormalSlot();
    Structure::AmmoRec* AmmoRecOf(u64 obj, bool create);
    u64 WeakObject(const std::array<s32, 2>& w);
    void AmmoLog(const char* why);
    AmmoInfo ammo_;
    std::array<s32, 2> ammo_w_{-1, 0};
    u64 ammo_obj_{}, ammo_check_{}, ammo_until_{};
    s32 ammo_last_count_{-2};
    int ammo_last_kind_{-2};
    u64 ammo_last_obj_{~0ull};
    bool ammo_last_special_{};
    u32 ammo_logs_{};
    u64 ammo_changes_{};
    s32 emeralds_{};
    u64 emeralds_until_{};
    std::string emerald_status_{"none"};
    u64 save_verified_{};
    bool walk_ever_ok_{}, count_ever_ok_{}, count_ever_disagree_{}, emerald_ever_ok_{}, fallback_ever_{};
    // cooldown episodes (per slot): world time and remaining time when the walk first saw it, and what the count said when
    bool cool_prev_[kSlotCount]{};
    float cool_start_now_[kSlotCount]{}, cool_start_rem_[kSlotCount]{}, cool_dur_[kSlotCount]{};
    float count_since_[kSlotCount]{};   // world time at which the count first said cooling with no live match
    bool count_active_[kSlotCount]{};   // ... and whether that is the case now
    bool id_ok_[kSlotCount]{};
    u8 diff_class_[kSlotCount]{};       // 0 none, 1 lag, 2 skipped match, 3 unexplained
    u8 dis_streak_[kSlotCount]{};
    std::vector<std::string> events_;
    std::vector<std::string> recent_events_; // the last few, kept for DiagEvents
    // hotbar widgets
    bool widget_class_checked_{};
    u64 widget_cls_{};
    bool widget_too_small_{};
    s32 sweep_cursor_{}, sweep_lo_{};   // the pass runs from both ends of the object array towards the middle (hi down, lo up)
    bool sweeping_{};
    s64 sweep_t0_{};                    // when the pass (or the first look for a missing widget) began, for the "widgets found in" line
    bool found_logged_{};
    s32 sweep_start_count_{};
    u64 next_recheck_{}, next_class_try_{}, next_state_log_{};
    const char* gate_{"idle"}; // why the pass is not running, for the diagnostics text (words only)
    std::vector<u64> cand_;             // instances of the hotbar widget class seen by the passes (at most kMaxCands)
    static constexpr std::size_t kMaxCands = 64; // 32
    void AdoptMatches(const u64 (&map)[3]);
    // ---- the path ----
    struct PathClassInfo {
        std::map<std::string, PropInfo> found;
        s64 learned_us{};
        bool complete{};
    };
    struct PathView {
        u64 ctrl{}, shared{}, phud{}, hotbar{}, slots{}, item[3]{};
        u32 off_shared{}, off_phud{}, off_hotbar{}, off_slots{}, off_item[3]{};
        std::string hotbar_name;
        int hotbar_ix{-1}, setup{-1}; // setup: HudSetupDone 0 / 1, -1 = no such property
        u64 pc{};                     // the hotbar's PlayerController
    };
    const PathClassInfo* PathClass(u64 cls, std::initializer_list<const char*> names);
    const PropInfo* PathFind(const PathClassInfo* ci, const char* name, const char* type);
    bool PathClassIs(u64 cls, int id, const char* name);
    bool PathResolve(PathView& trace, std::vector<PathView>& views);
    bool PathRecheck();
    void PathStep();
    void PathWorldChange();
    void PathMatch(const std::vector<PathView>& views);
    bool PathWidgetOk(u64 w, int slot);
    void PathLog(const PathView& v, bool force);
    void PathCompare(bool force);
    void PathOpenFallback(const char* why);
    void DropWidgets();
    bool AllHeld() const;
    bool path_adopting_{}, path_held_seen_{};
    s64 path_wait_t0_{}; // where the fallback's 5 s count starts: the hero's arrival, or the moment held widgets were lost
    u64 path_retry_at_{};
    bool path_probe_{}, path_fallback_{}, path_missing_{}, path_delivered_{};
    // a property that the path cannot find is a reason for the fallback only when it stays missing for kPathGraceUs; what was missing, in which class, is named in the line
    s64 path_missing_t0_{};
    u64 path_find_cls_{};
    std::string path_missing_what_;
    u64 path_ctrl_{}, next_path_check_{}, next_path_log_{};
    s64 world_t0_{}, pawn_t0_{}, path_us_{}, sweep_end_us_{};
    u64 path_map_[3]{}, sweep_final_[3]{}, path_checked_[3]{};
    bool sweep_final_set_{}, sweep_started_{}, cmp_logged_{}, path_offsets_logged_{};
    std::string path_sig_;
    int path_lines_world_{};
    u64 path_learn_tick_{~0ull};
    PathView path_view_, path_trace_;
    std::map<u64, PathClassInfo> path_classes_;
    std::map<std::pair<u64, int>, bool> path_cls_ok_;
    PathStats path_stats_;
    void WidgetVisit(u64 object, const ObjectHeader& h, u32 item_flags);
    // the objects made since the last pass began (their array index is above the count that pass saw: one device run found the three widgets at 297305 where the
    // first pass had seen 286509 objects, and only the second pass, 30 s and one whole array later, met them). Looked at every 3 s while a widget is missing.
    void TailStep(s64 t_end);
    s32 tail_cursor_{}, pass_count_{};
    bool tail_active_{};
    u64 next_tail_{};
    void RecheckCandidates();
    bool want_widgets_{true};
    u64 next_sweep_{};
    u64 next_light_{}, widget_check_at_{};
    u64 sweep_map_[3]{};
    static constexpr int kSweepBudgetUs = 800;
    static constexpr s64 kTickBudgetUs = 1300, kWidgetReserveUs = 250, kWalkReserveUs = 500, kWalkMarginUs = 150;
    bool resolving_{};
    int res_stage_{};
    std::size_t res_i_{};
    s32 res_spawned_i_{};
    TArrayHeader res_spawned_h_;
    std::vector<u64> res_comps_;
    std::unordered_map<u64, bool> widget_class_cache_;
    u64 widget_[3]{};
    bool usable_[3]{};
    u64 usable_until_[3]{};
    u8 usable_raw_[3]{};
    bool busy_[3]{};              // the widget's busy byte (+0x2ac)
    u64 busy_until_[3]{};
    s32 busy_logged_[3]{-1, -1, -1};
    bool flash_on_[3]{};          // probe: the activation flash timer (+0x2a8) was above 0.5 at the last read
    int flash_logs_{};
    // item ids
    u64 id_instance_[kSlotCount]{};
    std::string id_[kSlotCount];
    u64 id_until_[kSlotCount]{};
};

// A readable name from an internal identifier by rule alone (no lookup table): letters and digits only, a space between
// lower-to-upper case changes, letter / digit changes and acronym ends ("FireworksArrow" -> "Fireworks Arrow",
// "HTMLParser2" -> "HTML Parser 2"), underscores / hyphens / dots / spaces become one space, every word starts with a capital letter
// and the rest of a word is lower case unless it is an acronym kept from a mixed-case id (an id with no lower-case letter at
// all is title-cased word by word). Any other byte (control, non-ASCII, punctuation) is a separator. A trailing UE blueprint
// "_C" and a leading "Item_" style prefix are NOT removed. At most max_len characters, cut at a word boundary. Empty for no word.
std::string PrettyIdentifier(std::string_view raw, std::size_t max_len = 28);

} // namespace McdUe
