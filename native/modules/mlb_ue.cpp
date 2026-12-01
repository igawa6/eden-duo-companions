// SPDX-FileCopyrightText: Copyright 2026 Fab
// SPDX-License-Identifier: GPL-3.0-or-later
#include "mlb_ue.h"

#include <cstdio>
#include <algorithm>
#include <cctype>
#include <cstring>

#include "core/mods/modules/dsmod_module_sdk.h"

namespace MlbUe {
namespace {
using u8 = std::uint8_t;
using u16 = std::uint16_t;
using u32 = std::uint32_t;
using s32 = std::int32_t;
using u64 = std::uint64_t;

// main's .data starts here in 1.0.1 (the image is 0x7693000 bytes with .bss)
constexpr u64 DataStart = 0x5B03000;
constexpr u32 ChunkElements = 64 * 1024, ItemSize = 0x18;
// UObjectBase
constexpr u64 ObjClass = 0x10, ObjName = 0x18, ObjOuter = 0x20;
// UStruct, FField, FProperty
constexpr u64 StructSuper = 0x40, StructChildProperties = 0x50, StructPropertiesSize = 0x58, StructMinAlignment = 0x5C;
constexpr u64 FieldClass = 0x08, FieldNext = 0x20, FieldName = 0x28, PropertyOffsetInternal = 0x4C;
// what follows FProperty (0x78 bytes): FStructProperty::Struct, FBoolProperty's FieldSize, ByteOffset, ByteMask, FieldMask
constexpr u64 PropertyEnd = 0x78, BoolByteOffset = PropertyEnd + 1, BoolFieldMask = PropertyEnd + 3;

std::string Hex(u64 v) {
    char s[24];
    std::snprintf(s, sizeof s, "%llX", static_cast<unsigned long long>(v));
    return s;
}

} // namespace

bool Reflection::Read(u64 at, void* out, std::size_t size) const {
    return host && dsmod_sdk::ReadGuest<dsmod_sdk::MissingIsMapped::Reject>(*host, at, out, size);
}

#if MLB_DEV
Reflection::Roots Reflection::Scan(const EdenDsmodHostApi& host, const std::function<void(const std::string&)>& log) {
    Roots roots{};
    Reflection r;
    r.host = &host;
    std::vector<u8> page(0x1000);
    for (u64 off = DataStart; off + 0x1000 <= host.main_size; off += 0x1000) {
        if (!r.Read(host.main_base + off, page.data(), page.size()))
            continue;
        for (u32 i = 0; i + 0x30 <= page.size(); i += 8) {
            u64 p;
            std::memcpy(&p, &page[i], 8);
            // FNamePool block 0 starts with "None" then "ByteProperty" (u16 header: len << 6 | hash << 1 | wide)
            u8 head[24];
            if (p && (p & 1) == 0 && r.Read(p, head, sizeof head)) {
                u16 h0, h1;
                std::memcpy(&h0, head, 2), std::memcpy(&h1, head + 6, 2);
                if (h0 >> 6 == 4 && std::memcmp(head + 2, "None", 4) == 0 && h1 >> 6 == 12 &&
                    std::memcmp(head + 8, "ByteProperty", 12) == 0) {
                    log("name blocks at main+" + Hex(off + i) + " -> " + Hex(p));
                    if (!roots.name_blocks)
                        roots.name_blocks = off + i;
                }
            }
            // FUObjectArray: 3 ints and a bool, then FChunkedFixedUObjectArray {Objects, PreAllocated, Max, Num,
            // MaxChunks, NumChunks}
            s32 max, num, max_chunks, chunks;
            std::memcpy(&max, &page[i + 0x20], 4), std::memcpy(&num, &page[i + 0x24], 4);
            std::memcpy(&max_chunks, &page[i + 0x28], 4), std::memcpy(&chunks, &page[i + 0x2C], 4);
            u64 table;
            std::memcpy(&table, &page[i + 0x10], 8);
            if (num > 1000 && num <= max && max <= (1 << 23) && chunks == (num + ChunkElements - 1) / ChunkElements &&
                max_chunks == (max + ChunkElements - 1) / ChunkElements && table) {
                u64 chunk0;
                if (r.Read(table, &chunk0, 8) && chunk0) {
                    log("object array at main+" + Hex(off + i) + " num " + std::to_string(num) + " max " + std::to_string(max));
                    if (!roots.object_array)
                        roots.object_array = off + i;
                }
            }
        }
    }
    return roots;
}
#endif

bool Reflection::Attach(const EdenDsmodHostApi& h, u64 name_blocks, u64 object_array) {
    host = &h;
    blocks = name_blocks;
    objects = object_array;
    if (blocks && Name(0) != "None")
        blocks = objects = 0;
    return blocks != 0;
}

u32 Reflection::NameIndex(u64 object) const {
    u32 index;
    return object && Get(object + ObjName, index) ? index : 0;
}

std::string Reflection::Name(u32 index) const {
    u64 block;
    if (!blocks || !Get(blocks + 8 * u64{index >> 16}, block) || !block)
        return {};
    const u64 at = block + 2 * u64{index & 0xFFFF};
    u16 header;
    if (!Get(at, header))
        return {};
    const u32 len = header >> 6;
    std::string out;
    if (header & 1) { // wide: ASCII range kept, the rest as '?'
        std::vector<u16> w(len);
        if (!len || !Read(at + 2, w.data(), len * 2))
            return {};
        for (u16 c : w)
            out += c < 0x80 ? static_cast<char>(c) : '?';
    } else {
        out.resize(len);
        if (!len || !Read(at + 2, out.data(), len))
            return {};
    }
    return out;
}

u32 Reflection::FindName(std::string_view name) const {
    u64 block;
    if (!blocks || !Get(blocks, block) || !block)
        return 0;
    // the entries one after another: a header (length << 6 | wide), the characters, 2-byte aligned
    for (u32 offset = 0; offset < 0x20000;) {
        u16 header;
        if (!Get(block + offset, header))
            return 0;
        const u32 len = header >> 6, bytes = (header & 1 ? 2 : 1) * len;
        if (!len)
            return 0;
        // names compare without case, as FName does
        if (!(header & 1) && len == name.size()) {
            std::string text(len, '\0');
            if (Read(block + offset + 2, text.data(), len) &&
                std::equal(text.begin(), text.end(), name.begin(), [](char a, char b) { return std::tolower(static_cast<unsigned char>(a)) == std::tolower(static_cast<unsigned char>(b)); }))
                return offset / 2;
        }
        offset += (2 + bytes + 1) & ~1u;
    }
    return 0;
}

s32 Reflection::Count() const {
    s32 n;
    return objects && Get(objects + 0x24, n) ? n : 0;
}

u64 Reflection::Object(s32 index) const {
    u64 table, chunk, object;
    if (!objects || index < 0 || index >= Count() || !Get(objects + 0x10, table) ||
        !Get(table + 8 * u64(index / ChunkElements), chunk) || !chunk ||
        !Get(chunk + u64{ItemSize} * (index % ChunkElements), object))
        return 0;
    return object;
}

void Reflection::ObjectsDown(s32 first, s32 count, std::vector<u64>& out) const {
    out.clear();
    u64 table, chunk;
    if (!objects || first < 0 || first >= Count() || count <= 0 || !Get(objects + 0x10, table) ||
        !Get(table + 8 * u64(first / ChunkElements), chunk) || !chunk)
        return;
    const s32 low = std::max(first - count + 1, first - first % static_cast<s32>(ChunkElements));
    std::vector<u8> items(static_cast<std::size_t>(first - low + 1) * ItemSize);
    if (!Read(chunk + u64{ItemSize} * (low % ChunkElements), items.data(), items.size()))
        return;
    for (s32 i = first; i >= low; --i) {
        u64 object;
        std::memcpy(&object, &items[static_cast<std::size_t>(i - low) * ItemSize], 8);
        out.push_back(object);
    }
}

std::string Reflection::ObjectName(u64 object) const {
    u32 name[2];
    if (!object || !Read(object + ObjName, name, 8))
        return {};
    std::string s = Name(name[0]);
    if (name[1])
        s += "_" + std::to_string(name[1] - 1);
    return s;
}

u64 Reflection::Class(u64 object) const {
    u64 c;
    return object && Get(object + ObjClass, c) ? c : 0;
}

u64 Reflection::Outer(u64 object) const {
    u64 o;
    return object && Get(object + ObjOuter, o) ? o : 0;
}

u64 Reflection::Super(u64 cls) const {
    u64 s;
    return cls && Get(cls + StructSuper, s) ? s : 0;
}

void Reflection::Properties(u64 cls, const std::function<void(const std::string&, const std::string&, u32)>& visit) const {
    u64 field;
    if (!cls || !Get(cls + StructChildProperties, field))
        return;
    for (int n = 0; field && n < 4096; ++n) {
        u32 name[2], offset;
        u64 field_class, next;
        u32 type_name;
        if (!Read(field + FieldName, name, 8) || !Get(field + FieldClass, field_class) || !Get(field_class, type_name) ||
            !Get(field + PropertyOffsetInternal, offset) || !Get(field + FieldNext, next))
            return;
        visit(Name(name[0]), Name(type_name), offset);
        field = next;
    }
}

std::optional<u32> Reflection::PropertyOffset(u64 cls, std::string_view name) const {
    for (int depth = 0; cls && depth < 32; ++depth, cls = Super(cls)) {
        std::optional<u32> found;
        Properties(cls, [&](const std::string& n, const std::string&, u32 offset) {
            if (!found && n == name)
                found = offset;
        });
        if (found)
            return found;
    }
    return std::nullopt;
}

u64 Reflection::FindProperty(u64 cls, std::string_view name) const {
    for (int depth = 0; cls && depth < 32; ++depth, cls = Super(cls)) {
        u64 field;
        if (!Get(cls + StructChildProperties, field))
            return 0;
        for (int n = 0; field && n < 4096; ++n) {
            u32 fname[2];
            u64 next;
            if (!Read(field + FieldName, fname, 8) || !Get(field + FieldNext, next))
                return 0;
            if (Name(fname[0]) == name)
                return field;
            field = next;
        }
    }
    return 0;
}

u64 Reflection::PropertyStruct(u64 cls, std::string_view name) const {
    u64 strct{};
    const u64 field = FindProperty(cls, name);
    return field && Get(field + PropertyEnd, strct) ? strct : 0;
}

std::pair<u64, u32> Reflection::ArrayStruct(u64 cls, std::string_view name) const {
    u64 inner{}, strct{};
    u32 size{}, align{};
    const u64 field = FindProperty(cls, name);
    if (!field || !Get(field + PropertyEnd, inner) || !inner || !Get(inner + PropertyEnd, strct) || !strct)
        return {};
    // the struct's size rounded up to its alignment, as an array lays its elements
    if (!Get(strct + StructPropertiesSize, size) || !Get(strct + StructMinAlignment, align) || !align || align > 16)
        return {strct, 0};
    return {strct, (size + align - 1) / align * align};
}

std::optional<std::pair<u32, u8>> Reflection::BoolProperty(u64 cls, std::string_view name) const {
    const u64 field = FindProperty(cls, name);
    u32 offset{};
    u8 byte{}, mask{};
    if (!field || !Get(field + PropertyOffsetInternal, offset) || !Get(field + BoolByteOffset, byte) || !Get(field + BoolFieldMask, mask))
        return std::nullopt;
    return std::pair{offset + byte, mask};
}

} // namespace MlbUe
