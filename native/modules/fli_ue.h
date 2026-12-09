// SPDX-FileCopyrightText: Copyright 2026 Fab
// SPDX-License-Identifier: GPL-3.0-or-later
// UE 4.27 reflection over guest memory: FNamePool names, GUObjectArray objects, class properties.
#pragma once

#include <cstdint>
#include <functional>
#include <optional>
#include <string>
#include <string_view>
#include <unordered_map>
#include <algorithm>
#include <utility>
#include <vector>

#include "core/mods/dsmod_module_abi.h"

namespace FliUe {

class Reflection {
    friend class RootScanner;

public:
    // main+offsets of FNamePool's block table and of GUObjectArray, found by Scan or pinned
    struct Roots {
        std::uint64_t name_blocks{}, object_array{};
    };

    // absolute addresses of the block table and of GUObjectArray (0: no object array)
    bool Attach(const EdenDsmodHostApi& host, std::uint64_t name_blocks, std::uint64_t object_array);
    bool Attached() const { return blocks != 0; }
    std::string Name(std::uint32_t index) const;
    // the index of a name among the first block's (the engine's own names come first), 0 when not there
    std::uint32_t FindName(std::string_view name) const;
    std::int32_t Count() const;
    std::uint64_t Object(std::int32_t index) const;
    // the object pointer of slot `index` read with an item stride of `stride` bytes (layout check)
    std::uint64_t ObjectWithStride(std::int32_t index, std::uint32_t stride) const;
    // FUObjectItem size in bytes: 0x14 on FANTASY LIFE i 2.2.0 (packed {Object, Flags, ClusterRootIndex, SerialNumber}; the InternalIndex of
    // the object read in slot i is i only at this stride); the layout check can set another
    void SetItemSize(std::uint32_t size) { item_size = size; }
    std::uint32_t ItemSize() const { return item_size; }
    std::uint64_t ObjectArray() const { return objects; }
    // the objects from `first` down to the start of its chunk, at most `count` of them (index first, first-1, ...)
    // with `flags`: each slot's EInternalObjectFlags too (FUObjectItem +0x8)
    void ObjectsDown(std::int32_t first, std::int32_t count, std::vector<std::uint64_t>& out, std::vector<std::uint32_t>* flags = nullptr) const;
    // a slot's EInternalObjectFlags (FUObjectItem +0x8); 0 when unreadable
    std::uint32_t ItemFlags(std::int32_t index) const;
    std::string ObjectName(std::uint64_t object) const;
    // the FName comparison index of an object's name (0 = None or unreadable)
    std::uint32_t NameIndex(std::uint64_t object) const;
    std::uint64_t Class(std::uint64_t object) const;
    std::uint64_t Outer(std::uint64_t object) const;
    // the property's byte offset in its owner, searched through the class and its supers
    std::optional<std::uint32_t> PropertyOffset(std::uint64_t cls, std::string_view name) const;
    // a struct property's struct (FStructProperty::Struct), searched through the class and its supers (0: none)
    std::uint64_t PropertyStruct(std::uint64_t cls, std::string_view name) const;
    // an array property's struct elements (FArrayProperty::Inner): their struct and size (0: not a struct array)
    std::pair<std::uint64_t, std::uint32_t> ArrayStruct(std::uint64_t cls, std::string_view name) const;
    // a bool property's byte (from its owner's start) and the bit mask in it
    std::optional<std::pair<std::uint32_t, std::uint8_t>> BoolProperty(std::uint64_t cls, std::string_view name) const;
    // research: each property of a class (not its supers) as name, type, offset
    void Properties(std::uint64_t cls, const std::function<void(const std::string&, const std::string&, std::uint32_t)>& visit) const;
    std::uint64_t Super(std::uint64_t cls) const;
    // the FProperty pointers of a class (not its supers), in declaration order
    void Fields(std::uint64_t cls, std::vector<std::uint64_t>& out) const;
    struct FieldInfo {
        std::string name, type;
        std::uint32_t offset{};
        std::uint64_t field{};
    };
    bool Field(std::uint64_t field, FieldInfo& out) const;
    // size in bytes of a UStruct/UClass (UStruct::PropertiesSize)
    std::uint32_t StructSize(std::uint64_t strct) const;
    // the struct of a StructProperty / the inner FProperty of an ArrayProperty or SetProperty field
    std::uint64_t FieldStruct(std::uint64_t field) const;
    std::uint64_t FieldInner(std::uint64_t field) const;

    template <class T>
    bool Get(std::uint64_t at, T& out) const {
        return Read(at, &out, sizeof(T));
    }
    bool Read(std::uint64_t at, void* out, std::size_t size) const;

private:
    std::uint32_t item_size{0x14};
    // the FProperty named `name` in the class or its supers (0: none)
    std::uint64_t FindProperty(std::uint64_t cls, std::string_view name) const;
    const EdenDsmodHostApi* host{};
    std::uint64_t blocks{}, objects{};
};

// Finds FNamePool and GUObjectArray by sweeping main's pages a slice at a time (never stalls a frame).
class RootScanner {
public:
    void Begin(const EdenDsmodHostApi& host);
    // scans for about `budget_us` microseconds; true once finished (found or the whole image swept)
    bool Step(int budget_us, const std::function<void(const std::string&)>& log);
    bool Found() const { return found; }
    bool Running() const { return running; }
    const Reflection::Roots& Result() const { return roots; }
    // 0..100
    int Percent() const { return total ? static_cast<int>(std::min<std::uint64_t>(done, total) * 100 / total) : 0; }
    const std::string& Layout() const { return layout; }
    std::size_t NameCands() const { return name_cands.size(); }
    std::size_t ObjectCands() const { return object_cands.size(); }

private:
    bool Validate(std::uint64_t name_blocks, std::uint64_t object_array, const std::function<void(const std::string&)>& log) const;
    const EdenDsmodHostApi* host{};
    // regions of main (offsets, 4 KiB aligned) swept in order: .bss, the data before it, then the rest
    struct Region {
        std::uint64_t begin, end;
    };
    std::vector<Region> regions;
    std::size_t region_idx{};
    std::uint64_t cursor{}, total{}, done{}, zero_pages{};
    std::string layout;
    bool running{}, found{};
    Reflection::Roots roots{};
    std::vector<std::uint64_t> name_cands, object_cands;
    std::size_t name_tried{}, object_tried{};
    std::unordered_map<std::uint64_t, std::uint8_t> page_cache; // 4 KiB page of a candidate pointer -> mapped?
};

// Read accounting for every guest read the module makes (published as fli.reads_ok / fli.reads_bad)
struct ReadStats {
    std::uint64_t ok{}, bad{};
};
ReadStats& Stats();

} // namespace FliUe
