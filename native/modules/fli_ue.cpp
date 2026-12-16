// SPDX-FileCopyrightText: Copyright 2026 Fab
// SPDX-License-Identifier: GPL-3.0-or-later
#include "fli_ue.h"

#include <cstdio>
#include <chrono>
#include <algorithm>
#include <cctype>
#include <cstring>

#include "core/mods/modules/dsmod_module_sdk.h"

namespace FliUe {
namespace {
using u8 = std::uint8_t;
using u16 = std::uint16_t;
using u32 = std::uint32_t;
using s32 = std::int32_t;
using u64 = std::uint64_t;

constexpr u32 ChunkElements = 64 * 1024; // FUObjectItem size: Reflection::item_size (0x14 on 2.2.0, see fli_ue.h)
// UObjectBase
constexpr u64 ObjClass = 0x10, ObjName = 0x18, ObjOuter = 0x20;
// UStruct, FField, FProperty
constexpr u64 StructSuper = 0x40, StructChildProperties = 0x50, StructPropertiesSize = 0x58, StructMinAlignment = 0x5C;
constexpr u64 FieldClass = 0x08, FieldNext = 0x18, FieldName = 0x20, PropertyOffsetInternal = 0x44;
// what follows FProperty (0x78 bytes): FStructProperty::Struct, FBoolProperty's FieldSize, ByteOffset, ByteMask, FieldMask
constexpr u64 PropertyEnd = 0x70, ArrayInner = 0x78, BoolByteOffset = PropertyEnd + 1, BoolFieldMask = PropertyEnd + 3;

std::string Hex(u64 v) {
    char s[24];
    std::snprintf(s, sizeof s, "%llX", static_cast<unsigned long long>(v));
    return s;
}

} // namespace

ReadStats& Stats() {
    static ReadStats s;
    return s;
}

bool Reflection::Read(u64 at, void* out, std::size_t size) const {
    const bool ok = host && dsmod_sdk::ReadGuest<dsmod_sdk::MissingIsMapped::Reject>(*host, at, out, size);
    ++(ok ? Stats().ok : Stats().bad);
    return ok;
}

void RootScanner::Begin(const EdenDsmodHostApi& h) {
    host = &h;
    regions.clear();
    region_idx = 0;
    cursor = done = total = 0;
    found = false;
    roots = {};
    name_cands.clear();
    object_cands.clear();
    page_cache.clear();
    name_tried = object_tried = 0;
    const u64 size = h.main_size & ~u64{0xFFF};
    auto add = [&](u64 b, u64 e) {
        b = (b + 0xFFF) & ~u64{0xFFF};
        e = std::min<u64>(e & ~u64{0xFFF}, size);
        if (b < e)
            regions.push_back({b, e});
    };
    // NSO layout: main+4 holds the offset of the MOD0 header; its dynamic / bss start / bss end are relative to it
    u32 mod0_off = 0, head[8]{};
    char what[200];
    if (h.read_memory(h.userdata, h.main_base + 4, &mod0_off, 4) && mod0_off && mod0_off + 0x20 < h.main_size &&
        h.read_memory(h.userdata, h.main_base + mod0_off, head, sizeof head) && std::memcmp(head, "MOD0", 4) == 0) {
        const u64 dyn = mod0_off + static_cast<s32>(head[1]);
        const u64 bss_b = mod0_off + static_cast<s32>(head[2]);
        const u64 bss_e = mod0_off + static_cast<s32>(head[3]);
        std::snprintf(what, sizeof what, "mod0=%llX dyn=%llX bss=%llX-%llX main_size=%llX", (unsigned long long)mod0_off, (unsigned long long)dyn,
                      (unsigned long long)bss_b, (unsigned long long)bss_e, (unsigned long long)h.main_size);
        const u64 lo = std::min(dyn, bss_b);
        const u64 data_b = lo > 0x800000 ? ((lo - 0x800000) & ~u64{0xFFF}) : 0;
        add(bss_b, bss_e);
        add(data_b, bss_b);
        add(0, data_b);
        add(std::min(bss_e, size), size);
    } else {
        std::snprintf(what, sizeof what, "no MOD0 (mod0_off=%X) main_size=%llX; second half first", mod0_off, (unsigned long long)h.main_size);
        add(size * 2 / 5, size);
        add(0, size * 2 / 5);
    }
    layout = what;
    for (const Region& r : regions)
        total += r.end - r.begin;
    running = total != 0;
}

bool RootScanner::Validate(u64 name_blocks, u64 object_array, const std::function<void(const std::string&)>& log) const {
    Reflection r;
    if (!r.Attach(*host, name_blocks, object_array)) {
        log("validate: Attach failed (name 0 = '" + [&] { Reflection q; q.host = host; q.blocks = name_blocks; return q.Name(0); }() + "')");
        return false;
    }
    log("validate: count " + std::to_string(r.Count()));
    {
        u64 table = 0, chunk = 0;
        r.Get(object_array + 0x10, table);
        r.Get(table, chunk);
        u8 raw[0x120]{};
        r.Read(chunk, raw, sizeof raw);
        for (std::size_t i = 0; i < sizeof raw; i += 0x30) {
            std::string line = "validate: chunk0+" + Hex(i) + ":";
            for (std::size_t j = 0; j < 0x30 && i + j < sizeof raw; j += 8) {
                u64 v;
                std::memcpy(&v, raw + i + j, 8);
                line += " " + Hex(v);
            }
            log(line);
        }
    }
    for (s32 i = 0; i < 6; ++i) {
        const u64 o = r.Object(i);
        log("validate: obj " + std::to_string(i) + " = 0x" + Hex(o) + " name '" + r.ObjectName(o) + "' class 0x" + Hex(r.Class(o)) + " '" +
            r.ObjectName(r.Class(o)) + "'");
    }
    // the first object is the /Script/CoreUObject package; some of the next ones are classes
    const std::string first = r.ObjectName(r.Object(0));
    if (first.rfind("/Script/", 0) != 0 || r.ObjectName(r.Class(r.Object(0))) != "Package")
        return false;
    int classes = 0;
    for (s32 i = 1; i < 40 && i < r.Count(); ++i)
        classes += r.ObjectName(r.Class(r.Object(i))) == "Class";
    return classes >= 10;
}

bool RootScanner::Step(int budget_us, const std::function<void(const std::string&)>& log) {
    if (!running)
        return true;
    Reflection r;
    r.host = host;
    const auto start = std::chrono::steady_clock::now();
    constexpr u64 kChunk = 0x10000, kSlack = 0x40;
    std::vector<u8> buf(kChunk + kSlack);
    auto mapped = [&](u64 at, u64 size) {
        u8 probe;
        const bool ok = host->read_memory(host->userdata, at, &probe, 1) && host->read_memory(host->userdata, at + size - 1, &probe, 1);
        Stats().ok += ok ? 2 : 0;
        Stats().bad += ok ? 0 : 1;
        return ok;
    };
    while (region_idx < regions.size()) {
        const Region& reg = regions[region_idx];
        if (cursor < reg.begin)
            cursor = reg.begin;
        if (cursor >= reg.end) {
            ++region_idx;
            continue;
        }
        if (std::chrono::duration_cast<std::chrono::microseconds>(std::chrono::steady_clock::now() - start).count() > budget_us)
            return false;
        const u64 len = std::min<u64>(kChunk, reg.end - cursor);
        const u64 off = cursor;
        cursor += len;
        done += len;
        u64 got = std::min<u64>(len + kSlack, host->main_size - off);
        // one read for the chunk; a hole in the image falls back to its pages
        if (host->read_memory(host->userdata, host->main_base + off, buf.data(), got))
            ++Stats().ok;
        else {
            ++Stats().bad;
            got = 0;
            std::fill(buf.begin(), buf.end(), 0);
            for (u64 pg = 0; pg < len; pg += 0x1000) {
                if (host->read_memory(host->userdata, host->main_base + off + pg, buf.data() + pg, 0x1000)) {
                    ++Stats().ok;
                    got = pg + 0x1000;
                } else
                    ++Stats().bad;
            }
            if (!got)
                continue;
        }
        const u64 words = std::min<u64>(len, got) / 8;
        for (u64 w = 0; w < words; ++w) {
            u64 p;
            std::memcpy(&p, &buf[w * 8], 8);
            // a pointer outside main: the first FNamePool block starts with "None" then "ByteProperty"
            // (u16 header: len << 6 | hash << 1 | wide)
            if (p == 0 || (p >> 47) != 0 || (p & 7) != 0 || p < 0x100000 || (p >= host->main_base && p < host->main_base + host->main_size) ||
                (p & 0xFFF) > 0x1000 - 24)
                continue;
            const u64 pg = p >> 12;
            auto it = page_cache.find(pg);
            if (it == page_cache.end()) {
                if (page_cache.size() > 400000)
                    page_cache.clear();
                it = page_cache.emplace(pg, mapped(pg << 12, 0x1000) ? 1 : 0).first;
            }
            u8 head[24];
            if (!it->second || !host->read_memory(host->userdata, p, head, sizeof head))
                continue;
            ++Stats().ok;
            u16 h0, h1;
            std::memcpy(&h0, head, 2), std::memcpy(&h1, head + 6, 2);
            if (h0 >> 6 == 4 && std::memcmp(head + 2, "None", 4) == 0 && h1 >> 6 == 12 && std::memcmp(head + 8, "ByteProperty", 12) == 0) {
                log("name blocks at main+" + Hex(off + w * 8) + " -> " + Hex(p));
                name_cands.push_back(off + w * 8);
            }
        }
        // object array candidates: a start every 8 bytes whose Num/Max/chunk fields agree
        // (3 ints and a bool, then FChunkedFixedUObjectArray {Objects, PreAllocated, Max, Num, MaxChunks, NumChunks})
        for (u64 i = 0; i + 0x30 <= got && i < len; i += 8) {
            s32 max, num, max_chunks, chunks;
            std::memcpy(&max, &buf[i + 0x20], 4), std::memcpy(&num, &buf[i + 0x24], 4);
            if (!(num > 1000 && num <= max && max <= (1 << 23)))
                continue;
            std::memcpy(&max_chunks, &buf[i + 0x28], 4), std::memcpy(&chunks, &buf[i + 0x2C], 4);
            u64 table;
            std::memcpy(&table, &buf[i + 0x10], 8);
            // num > 1000 and num <= max <= 2^23 here, so both are positive; a negative chunk count can never match
            const auto chunks_for = [](s32 n) { return (static_cast<u32>(n) + ChunkElements - 1) / ChunkElements; };
            if (chunks >= 0 && max_chunks >= 0 && static_cast<u32>(chunks) == chunks_for(num) && static_cast<u32>(max_chunks) == chunks_for(max) && table) {
                u64 chunk0;
                if (r.Read(table, &chunk0, 8) && chunk0) {
                    log("object array candidate at main+" + Hex(off + i) + " num " + std::to_string(num) + " max " + std::to_string(max));
                    object_cands.push_back(off + i);
                }
            }
        }
        // pair the candidates found so far (a pair is validated once)
        if (name_tried < name_cands.size() || object_tried < object_cands.size()) {
            for (std::size_t n = 0; n < name_cands.size() && !found; ++n)
                for (std::size_t o = 0; o < object_cands.size() && !found; ++o) {
                    if (n < name_tried && o < object_tried)
                        continue;
                    if (Validate(host->main_base + name_cands[n], host->main_base + object_cands[o], log)) {
                        roots = {name_cands[n], object_cands[o]};
                        found = true;
                    }
                }
            name_tried = name_cands.size();
            object_tried = object_cands.size();
        }
        if (found) {
            running = false;
            return true;
        }
    }
    running = false;
    return true;
}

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
        !Get(chunk + u64{item_size} * (index % ChunkElements), object))
        return 0;
    return object;
}

u64 Reflection::ObjectWithStride(s32 index, u32 stride) const {
    u64 table, chunk, object;
    if (!objects || index < 0 || index >= Count() || !Get(objects + 0x10, table) ||
        !Get(table + 8 * u64(index / ChunkElements), chunk) || !chunk ||
        !Get(chunk + u64{stride} * (index % ChunkElements), object))
        return 0;
    return object;
}

u32 Reflection::ItemFlags(s32 index) const {
    u64 table, chunk;
    u32 flags;
    if (!objects || index < 0 || index >= Count() || !Get(objects + 0x10, table) ||
        !Get(table + 8 * u64(index / ChunkElements), chunk) || !chunk ||
        !Get(chunk + u64{item_size} * (index % ChunkElements) + 8, flags))
        return 0;
    return flags;
}

void Reflection::ObjectsDown(s32 first, s32 count, std::vector<u64>& out, std::vector<u32>* flags) const {
    out.clear();
    if (flags)
        flags->clear();
    u64 table, chunk;
    if (!objects || first < 0 || first >= Count() || count <= 0 || !Get(objects + 0x10, table) ||
        !Get(table + 8 * u64(first / ChunkElements), chunk) || !chunk)
        return;
    const s32 low = std::max(first - count + 1, first - first % static_cast<s32>(ChunkElements));
    std::vector<u8> items(static_cast<std::size_t>(first - low + 1) * item_size);
    if (!Read(chunk + u64{item_size} * (low % ChunkElements), items.data(), items.size()))
        return;
    for (s32 i = first; i >= low; --i) {
        u64 object;
        std::memcpy(&object, &items[static_cast<std::size_t>(i - low) * item_size], 8);
        out.push_back(object);
        if (flags) {
            u32 f;
            std::memcpy(&f, &items[static_cast<std::size_t>(i - low) * item_size + 8], 4);
            flags->push_back(f);
        }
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

void Reflection::Fields(u64 cls, std::vector<u64>& out) const {
    out.clear();
    u64 field;
    if (!cls || !Get(cls + StructChildProperties, field))
        return;
    for (int n = 0; field && n < 4096; ++n) {
        out.push_back(field);
        u64 next;
        if (!Get(field + FieldNext, next))
            return;
        field = next;
    }
}

bool Reflection::Field(u64 field, FieldInfo& out) const {
    u32 name[2], type_name;
    u64 field_class;
    if (!field || !Read(field + FieldName, name, 8) || !Get(field + FieldClass, field_class) || !Get(field_class, type_name) ||
        !Get(field + PropertyOffsetInternal, out.offset))
        return false;
    out.name = Name(name[0]);
    out.type = Name(type_name);
    out.field = field;
    return !out.name.empty();
}

u32 Reflection::StructSize(u64 strct) const {
    u32 size{};
    return strct && Get(strct + StructPropertiesSize, size) ? size : 0;
}

u64 Reflection::FieldStruct(u64 field) const {
    u64 s{};
    return field && Get(field + PropertyEnd, s) ? s : 0;
}

u64 Reflection::FieldInner(u64 field) const {
    u64 s{};
    return field && Get(field + ArrayInner, s) ? s : 0;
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
    if (!field || !Get(field + ArrayInner, inner) || !inner || !Get(inner + PropertyEnd, strct) || !strct)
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

} // namespace FliUe
