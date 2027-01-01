// SPDX-License-Identifier: GPL-3.0-or-later
// A made-up piece of game memory, laid out like the running game (update 1.0.1). No game data in it.
#pragma once
#include <cmath>
#include <cstring>
#include <map>

#include "dqmww_check.h"
#include "dqmww_reader.h"

using namespace dqmww;
namespace {
constexpr u64 kMain = 0x742266f000;

struct Memory {
    std::map<u64, std::vector<u8>> at; u64 next = 0x75d0000000;
    u64 make(std::size_t n) { const u64 a = next; next += (n + 0x3f) & ~u64{0xf}; at[a].resize(n); return a; }
    u64 place(u64 a, std::size_t n) { at[a].resize(n); return a; }
    template <class T> void set(u64 a, T v) { auto i = at.upper_bound(a); if (i != at.begin() && a + sizeof v <= std::prev(i)->first + std::prev(i)->second.size()) { std::memcpy(std::prev(i)->second.data() + (a - std::prev(i)->first), &v, sizeof v); return; } std::printf("bad set\n"); ++failures; }
    MemRead reader() const { return [this](u64 a, void* out, std::size_t n) { auto i = at.upper_bound(a); if (i == at.begin()) return false; --i; if (a - i->first > i->second.size() || n > i->second.size() - (a - i->first)) return false; std::memcpy(out, i->second.data() + (a - i->first), n); return true; }; }
};

struct World {
    Memory m; std::map<std::string, int> names; std::map<std::string, u64> classes; u64 pool; int next_name = 40;
    u64 instance, world, levels, script, field, player, root, ui, screen, minimap, widget, label, save, team, slots, explored, pixels, map_texture, parameter, parameters; std::string spots = std::string(10000, '0');
    int name(const std::string& t) {
        if (const auto i = names.find(t); i != names.end()) return i->second;
        const int id = next_name; m.set<std::uint16_t>(pool + 2 * u64(id), std::uint16_t(t.size() << 6)); for (std::size_t i = 0; i < t.size(); ++i) m.set<char>(pool + 2 * u64(id) + 2 + i, t[i]); next_name += int(t.size() + 5) / 2; return names[t] = id | 1 << 16; // in the second block
    }
    u64 object(const std::string& cls, const std::string& n, std::size_t size) { u64& c = classes[cls]; if (!c) { c = m.make(0x40); m.set<int>(c + 0x18, name(cls)); } const u64 o = m.make(size); m.set(o + 0x10, c); m.set<int>(o + 0x18, name(n)); return o; }
    u64 list(u64 at, const std::vector<u64>& v) { const u64 a = m.make(8 * v.size() + 8); for (std::size_t i = 0; i < v.size(); ++i) m.set(a + 8 * i, v[i]); m.set(at, a); m.set<int>(at + 8, int(v.size())); m.set<int>(at + 12, int(v.size())); return a; }
    void string16(u64 at, const std::u16string& t) { const u64 a = m.make(2 * t.size() + 2); for (std::size_t i = 0; i < t.size(); ++i) m.set<char16_t>(a + 2 * i, t[i]); m.set(at, a); m.set<int>(at + 8, int(t.size()) + 1); m.set<int>(at + 12, int(t.size()) + 1); }
    void string8(u64 at, const std::string& t) { // the C++ library's string: short ones live inside it
        if (t.size() < 23) { m.set<u8>(at, u8(t.size() * 2)); for (std::size_t i = 0; i < t.size(); ++i) m.set<char>(at + 1 + i, t[i]); return; }
        const u64 a = m.make(t.size() + 1); for (std::size_t i = 0; i < t.size(); ++i) m.set<char>(a + i, t[i]); m.set<u64>(at, (t.size() + 16) | 1); m.set<u64>(at + 8, t.size()); m.set(at + 16, a); }
    bool driver = false; ///< textures as the console's own graphics driver keeps them (Eden Duo), not as Peanuts Native does
    u64 texture(const std::string& n, int side, u64 bytes) { const u64 t = object("Texture2D", n, 0x160), data = m.make(0x10), res = m.make(0x18), rhi = m.make(0x70), record = m.make(0x70), px = m.make(bytes);
        m.set(t + 0x148, data); m.set(data, side); m.set(data + 4, side); m.set(data + 12, 0x720033); m.set(t + 0x118, res); m.set(res + 0x10, rhi); m.set(rhi + 0x68, record); m.set<u8>(px, 77);
        if (!driver) { m.set<u64>(record + 0x38, bytes); m.set(record + 0x60, px); return t; }
        const u64 pool = m.make(0x40), graphics = 0x5131f0000; m.set(record + 0x18, pool); m.set<u64>(record + 0x60, bytes << 16 | 0xfe02); m.set<u64>(record + 0x68, graphics + 0x9200); // the texture lies inside a larger pool
        m.set<u64>(pool + 0x20, graphics); m.set<u64>(pool + 0x28, graphics + 0x9200 + bytes); m.set<u64>(pool + 0x30, px - 0x9200); m.set<u64>(pool + 0x38, 0x9200 + bytes); return t; }
    u64 pin(int kind, double x, double y, u64 tex) { const u64 w = object("W_MapIcon_C", "W_MapIcon_C_9", 0x3b0), i = object("Image", "_icon", 0x1b0); m.set(w + 0x370, i); m.set(i + 0x1a8, tex); m.set(w + 0x388, kind); m.set(w + 0x390, x); m.set(w + 0x398, y); return w; }
    u64 monster(const std::string& n, int level, int hp, int hpm, int mp, int mpm) { const u64 b = m.make(0x90); const auto number = [&](int at, int v) { m.set<int>(b + u64(at), v ^ 0x5ad00d); m.set<int>(b + u64(at) + 4, 0x5ad00d); }; number(8, hpm); number(0x10, mpm); number(0x40, hp); number(0x48, mp); m.set<int>(b + 0x64, level - 1); string8(b + 0x78, n); return b; }
    template <class K> u64 tree(const std::vector<std::pair<K, u64>>& sorted, std::size_t from, std::size_t to, u64 value_size) { if (from >= to) return 0; const std::size_t mid = (from + to) / 2; const u64 n = m.make(0x28 + value_size); m.set<K>(n + 0x20, sorted[mid].first); m.set(n + 0x28, sorted[mid].second); m.set(n, tree(sorted, from, mid, value_size)); m.set(n + 8, tree(sorted, mid + 1, to, value_size)); return n; }
    void level(const std::vector<std::string>& scripts) { std::vector<u64> v; for (const auto& s : scripts) { const u64 l = object("Level", "PersistentLevel", 0xf8); m.set(l + 0xf0, s == "L_Field_C" ? script : s.empty() ? 0 : object(s, s + "_0", 0x2d0)); v.push_back(l); } list(world + 0x1f0, v); }
    void show(const std::string& map, int row, u64 tex, const std::vector<u64>& pins) {
        widget = object("W_" + map + "_C", "W_" + map + "_C_1", 0x730); m.set(minimap + 0x378, widget); const u64 img = object("Image", "_map_image", 0x1b0), mat = object("MaterialInstanceDynamic", "MID", 0x1e0), values = m.make(0x50);
        m.set(widget + 0x3a8, img); m.set(img + 0x1a8, mat); m.set(mat + 0x1c8, values); m.set<int>(mat + 0x1d0, 2); m.set(values + 0x10, object("TextureRenderTarget2D", "Mist", 0x160)); m.set(values + 0x28 + 0x10, tex); list(widget + 0x4a0, pins); m.set(widget + 0x498, parameter); m.set(widget + 0x6b8, row); m.set<u8>(widget + 0x6bc, 1); }
    World() {
        m.place(kMain + 0x97d5938, 24); pool = m.make(0x20000); m.set(kMain + 0x97d5940, pool); m.place(kMain + 0xa7ff870, 8); m.place(kMain + 0xa800150, 8); m.place(kMain + 0xa802ba8, 8);
        instance = object("AppGameInstance", "G", 0x5d0); m.set(kMain + 0xa7ff870, instance); const u64 context = m.make(0x2c8); m.set(instance + 0x30, context); world = object("World", "PL_x", 0x200); m.set(context + 0x2c0, world);
        script = object("L_Field_C", "L_Field_C_0", 0x2d0); field = object("LevelFieldData", "LevelFieldData_1", 0x290); m.set(script + 0x2c8, field); level({"PL_x_C", "", "L_Field_C"});
        player = object("BP_Hero_C", "BP_Hero_C_1", 0x1c0); root = object("CapsuleComponent", "Capsule", 0x170); m.set(field + 0xc8, player); m.set(player + 0x1b8, root); m.set(root + 0x140, 1200.0); m.set(root + 0x148, -3400.0); m.set(root + 0x150, 70.0); m.set(root + 0x160, 46.7);
        ui = object("FieldUIManager", "U", 0x30); const u64 hud = m.make(0xe0); screen = object("W_Field_C", "S", 0x390); minimap = object("W_MiniMap_C", "M", 0x388); m.set(field + 0x110, ui); m.set(ui + 0x28, hud); m.set(hud + 0xd8, screen); m.set(screen + 0x358, minimap);
        const u64 sign = object("W_FieldName_C", "N", 0x368), block = object("TextBlock", "_text", 0x190); label = m.make(0x30); m.set(screen + 0x380, sign); m.set(sign + 0x360, block); m.set(block + 0x188, label); string16(label + 0x20, u"Br\u00e4mble Moor");
        parameter = object("MiniMapParameterData", "DA", 0x40); parameters = m.make(0x38 * 3); m.set(parameter + 0x30, parameters); m.set<int>(parameter + 0x38, 3);
        const auto param = [&](int i, const std::u16string& t, double x, double y, int side) { const u64 p = parameters + 0x38 * u64(i); string16(p, t); m.set(p + 0x10, x); m.set(p + 0x18, y); m.set(p + 0x28, side); m.set(p + 0x2c, side); }; param(0, u"aa", 0, 0, 1000); param(1, u"moor", 200, -400, 40000); param(2, u"keep", 0, 0, 20000);
        const u64 rows = m.make(0x148 * 99); m.set(kMain + 0xa802ba8, rows); for (int i = 0; i < 99; ++i) { const u64 r = rows + 0x148 * u64(i); string16(r + 0x68, i == 7 ? u"moor" : i == 8 ? u"keep" : u"zz"); m.set<u8>(r + 0x4c, i == 7); m.set<float>(r + 0x48, 2500.f); }
        map_texture = texture("moor_Scene", 2048, 0x1ce400); show("moor", 7, map_texture, {pin(kExit, 1000, -3000, texture("Line", 96, 0x1000)), 0, pin(6, -9000, 100, texture("Cave", 48, 0x400)), pin(kGoal, 5000, 6000, texture("Flag", 96, 0x1000))});
        for (int y = 40; y <= 45; ++y) for (int x = 50; x <= 53; ++x) spots[std::size_t(y * 100 + x)] = '1';
        save = m.make(0x7b0); m.set(instance + 0x5c8, save); explore({{3, std::string(10000, '1')}, {7, spots}, {9, "011"}});
        const u64 user = m.make(0x190); team = m.make(0x60); m.set(kMain + 0xa800150, user); m.set(user + 0x188, team);
        party({{1, monster("Test Turnip", 2, 29, 44, 11, 21)}, {3, monster("A name that is longer than usual \u2665", 99, 1480, 1622, 0, 304)}, {12, monster("Pebble", 1, 7, 20, 3, 9)}, {40, monster("Bench", 8, 50, 60, 5, 6)}}, {3, 1, 0, 12, 0, 40, 99, 0});
    }
    void explore(const std::vector<std::pair<int, std::string>>& v) { std::vector<std::pair<int, u64>> keys; for (auto& [k, t] : v) keys.emplace_back(k, 0); const u64 top = tree<int>(keys, 0, keys.size(), 0x18); m.set(save + 0x798, top); m.set(save + 0x7a0, top); m.set<u64>(save + 0x7a8, v.size());
        for (auto& [k, t] : v) { u64 n = top; while (true) { int key; m.reader()(n + 0x20, &key, 4); if (key == k) break; m.reader()(n + (k < key ? 0u : 8u), &n, 8); } string8(n + 0x28, t); } }
    void party(const std::vector<std::pair<u64, u64>>& all, const std::vector<u64>& places) { const u64 top = tree<u64>(all, 0, all.size(), 8); m.set(team, top); m.set(team + 8, top); m.set<u64>(team + 0x10, all.size()); for (std::size_t i = 0; i < 8; ++i) m.set(team + 0x18 + 8 * i, places[i]); }
    Game game() const { return {m.reader(), kMain}; }
};
} // namespace
