// SPDX-FileCopyrightText: Copyright 2026 Fab
// SPDX-License-Identifier: GPL-3.0-or-later
// UE 4.27 reflection over guest memory: FNamePool names, GUObjectArray objects, class properties.
#pragma once

#include <cstdint>
#include <functional>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "core/mods/dsmod_module_abi.h"

#ifndef MLB_DEV
#define MLB_DEV 0
#endif

namespace MlbUe {

class Reflection {
public:
    // main+offsets of FNamePool's block table and of GUObjectArray, found by Scan or pinned
    struct Roots {
        std::uint64_t name_blocks{}, object_array{};
    };
#if MLB_DEV
    // research: searches main's data for both (slow, one-off)
    static Roots Scan(const EdenDsmodHostApi& host, const std::function<void(const std::string&)>& log);
#endif

    // absolute addresses of the block table and of GUObjectArray (0: no object array)
    bool Attach(const EdenDsmodHostApi& host, std::uint64_t name_blocks, std::uint64_t object_array);
    bool Attached() const { return blocks != 0; }
    std::string Name(std::uint32_t index) const;
    // the index of a name among the first block's (the engine's own names come first), 0 when not there
    std::uint32_t FindName(std::string_view name) const;
    std::int32_t Count() const;
    std::uint64_t Object(std::int32_t index) const;
    // the objects from `first` down to the start of its chunk, at most `count` of them (index first, first-1, ...)
    void ObjectsDown(std::int32_t first, std::int32_t count, std::vector<std::uint64_t>& out) const;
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

    template <class T>
    bool Get(std::uint64_t at, T& out) const {
        return Read(at, &out, sizeof(T));
    }
    bool Read(std::uint64_t at, void* out, std::size_t size) const;

private:
    // the FProperty named `name` in the class or its supers (0: none)
    std::uint64_t FindProperty(std::uint64_t cls, std::string_view name) const;
    const EdenDsmodHostApi* host{};
    std::uint64_t blocks{}, objects{};
};

} // namespace MlbUe
