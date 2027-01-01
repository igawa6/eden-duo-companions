// SPDX-License-Identifier: GPL-3.0-or-later
// A made-up piece of game memory, laid out like the running game (update 1.0.6). No game data in it.
#pragma once
#include <cmath>
#include <cstdio>
#include <cstring>
#include <map>

#include "dqmdp_reader.h"

using namespace dqmdp;
static int failures = 0;
#define CHECK(c) do { if (!(c)) { std::printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #c); ++failures; } } while (0)

namespace {
constexpr u64 kMain = 0x742266f000;

struct Memory {
    std::map<u64, std::vector<u8>> at; u64 next = 0x40d0000000;
    u64 make(std::size_t n) { const u64 a = next; next += (n + 0x3f) & ~u64{0xf}; at[a].resize(n); return a; }
    template <class T> void set(u64 a, T v) { for (auto& [s, b] : at) if (a >= s && a + sizeof v <= s + b.size()) { std::memcpy(b.data() + (a - s), &v, sizeof v); return; } std::printf("bad set\n"); ++failures; }
    MemRead reader() const { return [this](u64 a, void* out, std::size_t n) { auto i = at.upper_bound(a); if (i == at.begin()) return false; --i; if (a - i->first > i->second.size() || n > i->second.size() - (a - i->first)) return false; std::memcpy(out, i->second.data() + (a - i->first), n); return true; }; }
    u64 text(const std::u16string& t) { const u64 a = make(0x14 + 2 * t.size() + 2); set<int>(a + 0x10, int(t.size())); for (std::size_t i = 0; i < t.size(); ++i) set<char16_t>(a + 0x14 + 2 * i, t[i]); return a; }
    u64 array(const std::vector<u64>& v) { const u64 a = make(0x20 + 8 * v.size()); set<u64>(a + 0x18, v.size()); for (std::size_t i = 0; i < v.size(); ++i) set(a + 0x20 + 8 * i, v[i]); return a; }
    u64 dict(const std::vector<std::pair<u64, u64>>& v) { const u64 d = make(0x50), e = make(0x20 + 24 * (v.size() + 2)); set(d + 0x18, e); set<int>(d + 0x20, int(v.size()) + 1); set<u64>(e + 0x18, v.size() + 2);
        set<int>(e + 0x20, -1); for (std::size_t i = 0; i < v.size(); ++i) { set<int>(e + 0x38 + 24 * i, 7); set(e + 0x40 + 24 * i, v[i].first); set(e + 0x48 + 24 * i, v[i].second); } return d; } // the first entry is a freed one
    u64 secret(int v, int key) { const u64 a = make(0x20); set<int>(a + 0x10, v ^ key); set<int>(a + 0x14, key); return a; }
    u64 chars(const char* t) { const u64 a = make(64); for (int i = 0; t[i]; ++i) set<char>(a + i, t[i]); return a; }
};

struct World {
    Memory m; u64 core, book, player, env, timer, navi, image, panel, details, array, core_class;
    u64 slot(const std::u16string& name, const std::u16string& level, int hp, int hp_max, int mp, int mp_max) {
        const auto label = [&](const std::u16string& t) { const u64 a = m.make(0xe0); m.set(a + 0xd0, m.text(t)); return a; };
        const auto gauge = [&](int v, int most) { const u64 g = m.make(0x30), p = m.make(0x18); m.set(g + 0x28, p); m.set(p + 0x10, v); m.set(p + 0x14, most); return g; };
        const u64 s = m.make(0x50); m.set(s + 0x30, label(name)); m.set(s + 0x38, label(level)); m.set(s + 0x40, gauge(hp, hp_max)); m.set(s + 0x48, gauge(mp, mp_max)); return s;
    }
    u64 body(const std::u16string& name, int hp, int mp, int hp_max, int mp_max) {
        const u64 b = m.make(0xa0), basic = m.make(0x20); m.set(basic + 0x18, m.array({m.secret(hp_max, 0x1ea1a295), m.secret(mp_max, 77)})); m.set(b + 0x28, basic);
        m.set(b + 0x30, m.text(name)); m.set(b + 0x38, m.secret(hp, 0x5716ac94)); m.set(b + 0x40, m.secret(mp, 0x7f927af5)); return b;
    }
    World() {
        const u64 table_at = m.next = kMain + 0x9CD5E28; m.make(8); m.next = 0x40d0000000;
        const u64 table = m.make(8 * 17000); m.set(table_at, table);
        const auto cls = [&](int i, const char* space, const char* name, u64 obj) { const u64 c = m.make(0x140), st = m.make(16); m.set(table + 8 * i, c); m.set(c + 0x10, m.chars(name)); m.set(c + 0x18, m.chars(space)); m.set(c + 0xb8, st); m.set(st, obj); m.set(obj, c); return c; };
        core = m.make(0xa0); book = m.make(0xd0); core_class = cls(14710, "Scene.Field", "Core", core); cls(16899, "SaveData", "BookOfAdventure", book); m.set<u64>(core + 0x10, 0x41000000);
        player = m.make(0x40); env = m.make(0x30); m.set(book + 0x28, player); m.set(player + 0x28, env);
        const float pose[4] = {35.76f, -13.73f, 96.85f, 256.76f}; for (int i = 0; i < 4; ++i) m.set(player + 0x10 + 4 * i, pose[i]);
        m.set<int>(env + 0x10, 11); m.set<int>(env + 0x18, 2);
        timer = m.make(0x30); m.set(core + 0x88, timer); m.set(timer + 0x14, 281.6f);
        const u64 canvas = m.make(0x80); navi = m.make(0x70); image = m.make(0x100); m.set(core + 0x70, canvas); m.set(canvas + 0x40, navi); m.set(navi + 0x20, image); m.set<int>(image + 0x80, 11);
        const u64 field = m.make(0x40), label = m.make(0xe0); m.set(canvas + 0x20, field); m.set(field + 0x28, label); m.set(label + 0xd0, m.text(u"Pl\u00e4ins<br>"));
        panel = m.make(0x20); m.set(canvas + 0x38, panel); m.set(panel + 0x18, m.array({slot(u"Test Turnip", u"2", 41, 44, 21, 21), slot(u"WWWWWWWW", u"99", 0, 0, 0, 0)}));
        array = m.make(0x20); m.set(core + 0x30, array); m.set(array + 0x10, m.array({m.array({body(u"Test Turnip", 29, 18, 41, 21), 0, body(u"Pebble", 7, 3, 20, 9), 0}), m.array({0, 0, 0, 0})}));
        details = m.make(0x18); m.set(book + 0x70, details); std::vector<u64> lists;
        for (int c = 0; c < 81; ++c) { const u64 l = m.make(0x20), a = m.make(0x20 + 96); m.set(l + 0x10, a); m.set<int>(l + 0x18, 96); m.set<u64>(a + 0x18, 96); for (int r = 0; r < 96; ++r) m.set<u8>(a + 0x20 + r, c >= 37 && c <= 42 && r >= 47 && r <= 52); lists.push_back(l); }
        const u64 outer = m.make(0x20), data = m.make(0x20); m.set(outer + 0x10, m.array(lists)); m.set<int>(outer + 0x18, 81); m.set<int>(data + 0x10, 38); m.set<int>(data + 0x14, 45); m.set(data + 0x18, outer);
        m.set(details + 0x10, m.dict({{0, m.dict({})}, {11, m.dict({{0, data}})}}));
    }
    std::optional<Game> game(std::string* why = nullptr) const { return FindGame(m.reader(), kMain, why); }
};
} // namespace
