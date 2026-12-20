// SPDX-License-Identifier: GPL-3.0-or-later
// The Witcher 3 companion tests: made-up romfs files (bundles, texture caches). No game data.
#pragma once
#include "w3_files.h"
#include "w3_reader.h"
#include <cassert>
#include <cstring>
#include <map>
#include <string>
#include <tuple>
#include <vector>

namespace w3test {
using Bytes = std::vector<std::uint8_t>;


inline void Put32(Bytes& b, std::size_t at, std::uint32_t v) {
    if (b.size() < at + 4)
        b.resize(at + 4);
    for (int i = 0; i < 4; ++i)
        b[at + i] = static_cast<std::uint8_t>(v >> (8 * i));
}
inline void Add32(Bytes& b, std::uint32_t v) {
    Put32(b, b.size(), v);
}
inline void AddBytes(Bytes& b, const void* p, std::size_t n) {
    const auto* c = static_cast<const std::uint8_t*>(p);
    b.insert(b.end(), c, c + n);
}

struct Files {
    std::map<std::string, Bytes> files;
    w3::Romfs Romfs() {
        w3::Romfs r;
        r.size = [this](std::string_view p) -> std::optional<std::uint64_t> {
            const auto it = files.find(std::string{p});
            if (it == files.end())
                return std::nullopt;
            return it->second.size();
        };
        r.read = [this](std::string_view p, std::uint64_t off, std::uint8_t* out, std::size_t n) {
            const auto it = files.find(std::string{p});
            if (it == files.end() || off + n > it->second.size())
                return false;
            std::memcpy(out, it->second.data() + off, n);
            return true;
        };
        return r;
    }
};

// A POTATO70 bundle: 0x20-byte header, then 0x140-byte entries, then the data.
inline Bytes MakeBundle(const std::vector<std::pair<std::string, std::pair<Bytes, std::uint32_t>>>& items,
                 const std::vector<std::uint32_t>& sizes) {
    Bytes b(0x20, 0);
    std::memcpy(b.data(), "POTATO70", 8);
    const std::uint32_t table = static_cast<std::uint32_t>(items.size() * 0x140);
    Put32(b, 16, table);
    b.resize(0x20 + table, 0);
    std::uint32_t at = 0x20 + table;
    for (std::size_t i = 0; i < items.size(); ++i) {
        const std::size_t e = 0x20 + i * 0x140;
        std::memcpy(b.data() + e, items[i].first.data(), items[i].first.size());
        Put32(b, e + 0x114, sizes[i]);
        Put32(b, e + 0x118, static_cast<std::uint32_t>(items[i].second.first.size()));
        Put32(b, e + 0x11c, at);
        Put32(b, e + 0x13c, items[i].second.second);
        at += static_cast<std::uint32_t>(items[i].second.first.size());
    }
    for (const auto& it : items)
        AddBytes(b, it.second.first.data(), it.second.first.size());
    return b;
}

// A texture.cache: data pages, then the name table, the 52-byte entries and a 32-byte footer.
inline Bytes MakeCache(const std::vector<std::pair<std::string, Bytes>>& items, std::uint32_t w,
                std::uint32_t h, std::uint32_t unpacked) {
    Bytes b;
    std::vector<std::uint32_t> pages;
    for (const auto& it : items) {
        b.resize((b.size() + 4095) / 4096 * 4096, 0);
        pages.push_back(static_cast<std::uint32_t>(b.size() / 4096));
        AddBytes(b, it.second.data(), it.second.size());
    }
    Bytes names;
    std::vector<std::uint32_t> name_at;
    for (const auto& it : items) {
        name_at.push_back(static_cast<std::uint32_t>(names.size()));
        AddBytes(names, it.first.c_str(), it.first.size() + 1);
    }
    AddBytes(b, names.data(), names.size());
    for (std::size_t i = 0; i < items.size(); ++i) {
        Add32(b, 0x1234 + static_cast<std::uint32_t>(i)); // hash
        Add32(b, name_at[i]);
        Add32(b, pages[i]);
        Add32(b, static_cast<std::uint32_t>(items[i].second.size()));
        Add32(b, unpacked);
        Add32(b, 512);
        Add32(b, w | (h << 16));
        Add32(b, 0x00010001);
        for (int k = 0; k < 5; ++k)
            Add32(b, 0);
    }
    Add32(b, 0); // crc
    Add32(b, 0);
    Add32(b, static_cast<std::uint32_t>(b.size() / 4096));
    Add32(b, static_cast<std::uint32_t>(items.size()));
    Add32(b, static_cast<std::uint32_t>(names.size()));
    Add32(b, 0);
    AddBytes(b, "HCXT", 4);
    Add32(b, 6);
    return b;
}

inline void Put16(Bytes& b, std::uint16_t v) {
    b.push_back(static_cast<std::uint8_t>(v));
    b.push_back(static_cast<std::uint8_t>(v >> 8));
}
inline void PutF(Bytes& b, float f) {
    std::uint32_t v;
    std::memcpy(&v, &f, 4);
    Add32(b, v);
}

// A minimal CR2W: names, one export, and the export's property stream.
struct Cr2wBuilder {
    std::vector<std::string> names{""};
    std::uint16_t N(const std::string& s) {
        for (std::size_t i = 0; i < names.size(); ++i)
            if (names[i] == s)
                return static_cast<std::uint16_t>(i);
        names.push_back(s);
        return static_cast<std::uint16_t>(names.size() - 1);
    }
    // a property: u16 name, u16 type, u32 size (counting itself), value
    void Prop(Bytes& b, const std::string& name, const std::string& type, const Bytes& value) {
        Put16(b, N(name));
        Put16(b, N(type));
        Add32(b, static_cast<std::uint32_t>(value.size() + 4));
        b.insert(b.end(), value.begin(), value.end());
    }
    Bytes Build(const std::string& cls, const Bytes& props) {
        const std::uint16_t cls_name = N(cls);
        Bytes strings;
        std::vector<std::uint32_t> at;
        for (const auto& n : names) {
            at.push_back(static_cast<std::uint32_t>(strings.size()));
            strings.insert(strings.end(), n.begin(), n.end());
            strings.push_back(0);
        }
        Bytes f(0x28 + 30 * 4, 0);
        std::memcpy(f.data(), "CR2W", 4);
        Put32(f, 4, 163);
        const std::size_t s_off = f.size();
        f.insert(f.end(), strings.begin(), strings.end());
        const std::size_t n_off = f.size();
        for (auto a : at) {
            Add32(f, a);
            Add32(f, 0);
        }
        const std::size_t e_off = f.size();
        const std::size_t data_off = e_off + 24;
        Put16(f, cls_name);
        Put16(f, 0);
        Add32(f, 0);
        Add32(f, static_cast<std::uint32_t>(props.size() + 1));
        Add32(f, static_cast<std::uint32_t>(data_off));
        Add32(f, 0);
        Add32(f, 0);
        f.push_back(0);
        f.insert(f.end(), props.begin(), props.end());
        Put32(f, 0x28 + 0, static_cast<std::uint32_t>(s_off));
        Put32(f, 0x28 + 4, static_cast<std::uint32_t>(strings.size()));
        Put32(f, 0x28 + 12, static_cast<std::uint32_t>(n_off));
        Put32(f, 0x28 + 16, static_cast<std::uint32_t>(names.size()));
        Put32(f, 0x28 + 48, static_cast<std::uint32_t>(e_off));
        Put32(f, 0x28 + 52, 1);
        return f;
    }
};

inline Bytes Pin(Cr2wBuilder& c, const std::string& type, float x, float y) {
    Bytes e{0};
    Bytes name;
    Put16(name, c.N("wo_sign"));
    c.Prop(e, "entityName", "CName", name);
    c.Prop(e, "entityTags", "TagList", Bytes{1, 2, 3, 4, 5});
    Bytes vec{0};
    Bytes fx, fy, fz;
    PutF(fx, x);
    PutF(fy, y);
    PutF(fz, 7.5f);
    c.Prop(vec, "X", "Float", fx);
    c.Prop(vec, "Y", "Float", fy);
    c.Prop(vec, "Z", "Float", fz);
    Put16(vec, 0);
    c.Prop(e, "entityPosition", "Vector", vec);
    Bytes radius;
    PutF(radius, 3.0f);
    c.Prop(e, "entityRadius", "Float", radius);
    Bytes t;
    Put16(t, c.N(type));
    c.Prop(e, "entityType", "CName", t);
    Put16(e, 0);
    return e;
}

// A CEntityMapPinsResource holding `pins` (type, x, y).
inline Bytes PinsFile(const std::vector<std::tuple<std::string, float, float>>& pins) {
    Cr2wBuilder c;
    Bytes arr;
    Add32(arr, static_cast<std::uint32_t>(pins.size()));
    for (const auto& [type, x, y] : pins) {
        const Bytes e = Pin(c, type, x, y);
        arr.insert(arr.end(), e.begin(), e.end());
    }
    Bytes props;
    c.Prop(props, "mappinsInfo", "array:2,0,SEntityMapPinInfo", arr);
    Put16(props, 0);
    return c.Build("CEntityMapPinsResource", props);
}
// ---- a made-up running game, for the live reader (the offsets in w3_reader.h) ----
namespace game {
using u64 = std::uint64_t;
inline std::map<u64, std::vector<std::uint8_t>> mem;

inline std::vector<std::uint8_t>* Block(u64 at, std::size_t n, u64& off) {
    auto it = mem.upper_bound(at);
    if (it == mem.begin())
        return nullptr;
    --it;
    off = at - it->first;
    return off + n <= it->second.size() ? &it->second : nullptr;
}
inline EdenDsmodBool Mapped(void*, u64 at, u64 n) {
    u64 off;
    return Block(at, n, off) ? EDEN_DSMOD_TRUE : EDEN_DSMOD_FALSE;
}
inline EdenDsmodBool ReadM(void*, u64 at, void* out, std::size_t n) {
    u64 off;
    auto* b = Block(at, n, off);
    if (!b)
        return EDEN_DSMOD_FALSE;
    std::memcpy(out, b->data() + off, n);
    return EDEN_DSMOD_TRUE;
}
template <typename T>
void PutMem(u64 at, T v) {
    u64 off;
    auto* b = Block(at, sizeof v, off);
    assert(b);
    std::memcpy(b->data() + off, &v, sizeof v);
}

constexpr u64 Main = 0x7a00000000, Game = 0x4200000000, Handle = 0x4200001000,
              World = 0x4200002000, File = 0x4200003000, Name = 0x4200004000,
              Layer = 0x4200005000, Other = 0x4200006000, Player = 0x4200007000,
              Array = 0x4200008000;

inline void MakeGame(const char* world = "novigrad.w2w") {
    mem.clear();
    mem[Main + w3::off::GameSite] = std::vector<std::uint8_t>(16);
    mem[Main + 0x3e12fe0] = std::vector<std::uint8_t>(8);  // the GOT slot the site names
    mem[Main + 0x4119c90] = std::vector<std::uint8_t>(8);  // the global it points at
    for (u64 b : {Game, Handle, World, File, Name, Layer, Other, Player, Array})
        mem[b] = std::vector<std::uint8_t>(0x1000);
    // adrp x8, <GOT page>; ldr x8, [x8, #0xfe0]; ldr x8, [x8] -- as in the game's code
    PutMem(Main + w3::off::GameSite, std::uint32_t{0x9001e588});
    PutMem(Main + w3::off::GameSite + 4, std::uint32_t{0xf947f108});
    PutMem(Main + w3::off::GameSite + 8, std::uint32_t{0xf9400108});
    PutMem(Main + 0x3e12fe0, Main + 0x4119c90);
    PutMem(Main + 0x4119c90, Game);
    PutMem(Game + w3::off::GameWorld, Handle);
    PutMem(Handle + w3::off::HandleObject, World);
    PutMem(World, Main + w3::off::WorldVtable);
    PutMem(World + w3::off::WorldFile, File);
    PutMem(File + w3::off::FileWorld, World);
    PutMem(File + w3::off::FileName, Name);
    std::memcpy(mem[Name].data(), world, std::strlen(world) + 1);
    PutMem(World + w3::off::WorldLayer, Layer);
    PutMem(Layer, Main + w3::off::LayerVtable);
    // the layer's children: Other, then the player
    PutMem(Layer + w3::off::FirstChild, Other);
    PutMem(Other, Main + 0x1234560);
    PutMem(Other + w3::off::Parent, Layer);
    PutMem(Other + w3::off::NextSibling, Player);
    PutMem(Player, Main + w3::off::PlayerVtable);
    PutMem(Player + w3::off::Parent, Layer);
    // facing east (+x): forward row (1, 0, 0); standing at (100.5, -42.25, 3)
    const float m[16]{0, -1, 0, 0, 1, 0, 0, 0, 0, 0, 1, 0, 100.5f, -42.25f, 3, 1};
    std::memcpy(mem[Player].data() + w3::off::Matrix, m, sizeof m);
    // the world's entity array (begin, end): Other and the player
    PutMem(World + w3::off::EntitiesBegin, Array);
    PutMem(World + w3::off::EntitiesEnd, Array + 0x20);
    PutMem(Array, Other);
    PutMem(Array + 8, Player);
}

inline EdenDsmodHostApi Host() {
    EdenDsmodHostApi h{};
    h.main_base = Main;
    h.is_mapped = Mapped;
    h.read_memory = ReadM;
    return h;
}

} // namespace game
} // namespace w3test
