// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
// Reader for Persona 4 Golden (Switch, v1.0.2). Every address below was traced in the executable;
// the fingerprints in p4g_pins.inc guard the code it relies on, so another build (or a build whose
// code was changed) is refused instead of misread. The Russian translation mod replaces only data
// after the code, so the same fingerprints hold for it. Derived from the Persona 3 Portable reader
// (same engine) of github.com/igawa6/eden-duo-companions.
#include "core/mods/dsmod_module_abi.h"
#include "p4g_text.h"
#include <cstdio>
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <map>
#include <optional>
#include <set>
#include <stdexcept>
#include <string>
#include <vector>

namespace p4g {
using u8 = uint8_t; using u16 = uint16_t; using u32 = uint32_t; using u64 = uint64_t;
using Bytes = std::vector<u8>;
template<class T> T At(const Bytes& b, size_t at) {
    if (at > b.size() || sizeof(T) > b.size() - at) throw std::runtime_error("truncated record");
    T v; std::memcpy(&v, b.data() + at, sizeof(v)); return v;
}
struct Pin { u64 offset; size_t size; u64 hash; };
#include "p4g_pins.inc"

constexpr int Heroes = 8;              // unit IDs 1..8; 5 (Rise) only supports and has no turn
constexpr int EmptyCostume = 0x700;

struct PersonaRow {
    int slot{}, id{}, level{}; u32 exp{}; std::array<int, 8> skills{}; std::array<int, 5> stats{};
    bool operator==(const PersonaRow&) const = default;
};
struct Member {
    int id{}, level{}, hp{}, sp{}, max_hp{}, max_sp{}; u32 status{}, exp{};
    std::array<u8, 3> buffs{};
    std::array<int, 4> equip{};        // weapon, armor, accessory, costume
    PersonaRow persona;                // hero: the equipped one; persona.id 0 if none
    int base_hp{}, base_sp{}, accessory_skill{};
    std::map<int, int> effects;        // weapon and armor effect -> count
    std::string name;
    bool operator==(const Member&) const = default;
};
struct Snapshot {
    int day{}, time{}, money{}, sequence{}, equipped{-1}, capacity{};
    bool battle{}, dungeon{}, holiday{}, quiet{}; // quiet: nothing that owns this state is running
    std::vector<Member> members;       // hero, party in slot order, then the rest who joined
    int party{};                       // the first `party` members are the active party
    std::vector<PersonaRow> stock;
    std::array<int, 5> social{};
    bool operator==(const Snapshot&) const = default;
};
struct Skill { int id{}, type{}, cost{}, element{-1}; std::string name; };
struct Item { int id{}, count{}; std::string name; bool operator==(const Item&) const = default; };
struct ItemRecord { u32 type{}, category{}, skill{}, wear{}; int attack{}, hit{}, defense{}, evade{}, place{}, effect{}; };
struct Healing {                       // what the camp menu can do with a consumable
    bool all{}; int hp_kind{}, hp{}, sp_kind{}, sp{}; u32 cures{};
    bool Any() const { return hp_kind || sp_kind || cures; }
};
struct SocialLink { int id{}, arcana{}, rank{}, status{}; std::string arcana_name, name; }; // status 0, 1 max, 2 reversed, 3 broken
struct Quest { int id{}, number{}; bool fresh{}, done{}; std::string name; };
struct Event { int month{}, day{}; std::string name; };
struct Enemy {
    int id{}, level{}, hp{}, sp{}, max_hp{}, max_sp{}; bool hidden{}, secret{}; u32 status{}; std::array<u8, 3> buffs{};
    std::string name, arcana; std::array<int, 7> affinity{}; // Affinity; -1 unknown
};
enum Affinity { Normal, Weak, Resist, Null, Repel, Drain };
struct FloorMap {
    static constexpr int W = 16, H = 24;
    std::array<u8, W * H> kind{}, sides{}, doors{}, stairs{}, seen{}; // doors: closed ones, by side as `sides`; stairs: 1 back, 2 on
    int floor{}; float x{}, z{}, forward_x{}, forward_z{};
    struct Icon { float x{}, z{}; };
    std::vector<Icon> chests, shadows;
};

// ---- rules reproduced from the game's code -------------------------------------------------

/// Unit maximum HP/SP (0x717d0 / 0x71ec0): passives, then weapon and armor effects.
inline int Maximum(int base, const std::set<int>& skills, const std::map<int, int>& effects, bool sp) {
    int total = base;
    for (int i = 0; i < 3; ++i) if (skills.contains((sp ? 0x213 : 0x210) + i)) total += base * (i + 1) / 10;
    if (skills.contains(sp ? 0x24e : 0x24d)) total += base / 2;
    if (skills.contains(0x22c)) total += sp ? -(base / 2) : base;
    if (skills.contains(0x22d)) total += sp ? base : -(base / 2);
    for (auto [effect, count] : effects) {
        const int first = sp ? 0x1f : 0x1a;
        if (effect >= first && effect < first + 5) total += count * (effect - first + 1) * 10;
        if (effect == (sp ? 0x8a : 0x5b)) total += count * 100;
    }
    return std::min(999, total);
}
/// Skill cost 0x781d0 for party units. record: the 0x2c-byte SKILL.TBL entry.
inline int SkillCost(const Bytes& record, int max_hp, int max_sp, const std::set<int>& skills, bool triple) {
    const u32 cost = At<u16>(record, 8), extra = At<u16>(record, 0xa);
    u32 total;
    bool half;
    if (record.at(6) == 1) { total = u32(max_hp) * cost / 100 + extra; half = skills.contains(0x22b); }
    else if (record.at(6) == 2) {
        total = record.at(0) & 0x10 ? u32(max_sp) * cost / 100 + extra : cost + extra;
        half = skills.contains(0x22a);
    } else return 0;
    if (!total) return 0;
    if (triple) total *= 3;
    if (half) total /= 2;
    return std::max(1, int(total));
}
/// Accessory stat bonus 0x7c860 (record fields plus equipment effects) for stat 0..4: St Ma En Ag Lu.
inline int StatBonus(const Bytes& accessory, const std::map<int, int>& effects, int s) {
    static constexpr int field[5]{0x14, 0x18, 0x16, 0x1a, 0x1c}, first[5]{0x01, 0x0b, 0x06, 0x10, 0x15}, ten[5]{0x56, 0x58, 0x57, 0x59, 0x5a};
    auto count = [&](int e) { auto it = effects.find(e); return it == effects.end() ? 0 : it->second; };
    int total = At<u16>(accessory, field[s]) + 10 * count(ten[s]) + 10 * count(0x8b);
    for (int k = 1; k <= 5; ++k) total += k * (count(first[s] + k - 1) + count(0x3f + k - 1));
    return total;
}
/// EXP a stock Persona needs for a level (float32 as the game computes it).
inline int PersonaExp(int level, int base_level) {
    if (level < 2) return 0;
    const float l = float(std::min(level, 99));
    const volatile float cube = l * 1.4f * l * l; // volatile: no fused multiply-add
    const volatile float slope = float(base_level) * -0.019f;
    const volatile float product = cube * float(slope + 3.7f);
    return int(product + 10.0f);
}
inline Affinity AffinityOf(u16 raw) {
    if (raw & 0x400) return Drain;
    if (raw & 0x200) return Repel;
    if (raw & 0x100) return Null;
    if (raw & 0x1000) return Resist;
    if (raw & 0x800) return Weak;
    return Normal;
}
/// Calendar: day 0 is April 1, 2011.
inline int MonthLength(int month) {
    static constexpr int days[]{31, 29, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31}; // February 2012
    return days[month - 1];
}
inline std::pair<int, int> MonthDay(int day) {
    int month = 4;
    while (day >= MonthLength(month)) { day -= MonthLength(month); month = month % 12 + 1; }
    return {month, day + 1};
}
inline int MonthStart(int month) {
    int d = 0;
    for (int m = 4; m != month; m = m % 12 + 1) d += MonthLength(m);
    return d;
}
inline int Weekday(int day) { return (day % 7 + 5) % 7; } // 0 Sunday
/// The skills a Persona still learns (0x7be20): {level, skill}. rows: {u8 level or offset, u8 kind, u16 skill}.
inline std::vector<std::pair<int, int>> NextSkills(const Bytes& rows, int base, int level, const std::array<int, 8>& known) {
    std::vector<std::pair<int, int>> out;
    for (size_t i = 0; i + 4 <= rows.size(); i += 4) {
        if (!rows[i + 1]) break;
        const int at = base + rows[i], skill = At<u16>(rows, i + 2);
        if (rows[i + 1] != 1 || at <= level || at > 99 || !skill) continue;
        if (std::find(known.begin(), known.end(), skill) == known.end()) out.emplace_back(at, skill);
    }
    return out;
}
/// Battle stat stages, one's-complement nibbles (0x72ec0): 1 raised, -1 lowered. At, Df, Hit/Ev.
inline std::array<int, 3> Stages(const std::array<u8, 3>& b) {
    auto nibble = [](int v) { v &= 15; return v > 7 ? v - 15 : v; };
    auto sign = [](int a, int b) { const int up = a > 0 || b > 0, down = a < 0 || b < 0; return up - down; };
    return {sign(nibble(b[0]), nibble(b[0] >> 4)), sign(nibble(b[1] >> 4), 0), sign(nibble(b[1]), nibble(b[2]))};
}
/// What the camp menu does with an item's skill record (0xf2950, 0x76b60).
inline Healing HealingOf(const Bytes& r) {
    Healing h;
    h.all = r.at(0xc) == 1;
    if (r.at(0x15) == 5 || r.at(0x15) == 0xb) { h.hp_kind = r[0x15]; h.hp = At<u16>(r, 0x16); }
    if (r.at(0x18) == 5 || r.at(0x18) == 0xb) { h.sp_kind = r[0x18]; h.sp = At<u16>(r, 0x1a); }
    if (r.at(0x1c) == 2 && r.at(0x1d) >= 100) h.cures = At<u32>(r, 0x20);
    return h;
}
constexpr u32 KnockedOut = 0x80000;
struct Healed { int hp{}, sp{}; u32 status{}; bool changed{}; };
/// The unit after a healing item; changed is false when the game would refuse it.
inline Healed Apply(const Healing& h, int hp, int sp, u32 status, int max_hp, int max_sp) {
    Healed r{hp, sp, status, false};
    if (status & KnockedOut || hp <= 0) {
        if (!(h.cures & KnockedOut)) return r;
        r.status &= ~h.cures;
        const int gain = h.hp_kind == 0xb ? max_hp * h.hp / 100 : h.hp_kind ? h.hp : 1;
        r.hp = std::clamp(gain, 1, max_hp);
        r.changed = true;
        return r;
    }
    if (h.hp_kind) r.hp = std::max(hp, std::min(max_hp, hp + (h.hp_kind == 0xb ? max_hp * h.hp / 100 : h.hp)));
    if (h.sp_kind) r.sp = std::max(sp, std::min(max_sp, sp + (h.sp_kind == 0xb ? max_sp * h.sp / 100 : h.sp)));
    r.status &= ~h.cures;
    r.changed = r.hp != hp || r.sp != sp || r.status != status;
    return r;
}

class Reader {
public:
    explicit Reader(const EdenDsmodHostApi& h) : host(h) {}
    void UpdateHost(const EdenDsmodHostApi& h) {
        if (h.main_base != host.main_base) { pins_ok = false; tables.clear(); table_at = 0; text_known = false; }
        host = h;
    }
    int last_sequence{-1};
    bool russian{};

    Bytes Read(u64 at, size_t n) const {
        if (!at || !n || n > 0x10000 || at + n < at || !host.is_mapped || !host.read_memory ||
            !host.is_mapped(host.userdata, at, n)) throw std::runtime_error("memory unavailable");
        Bytes b(n);
        if (!host.read_memory(host.userdata, at, b.data(), n)) throw std::runtime_error("memory read failed");
        return b;
    }
    /// Where the game's sequence stands, for the log.
    std::string Describe() const {
        std::string s;
        auto add = [&](const char* name, auto&& f) {
            char t[48]; s += ' '; s += name; s += '=';
            try { std::snprintf(t, sizeof t, "%llx", static_cast<unsigned long long>(f())); s += t; } catch (const std::exception& e) { s += e.what(); }
        };
        add("base", [&] { return host.main_base; });
        add("observer", [&] { return Get<u64>(Main(0x4a89290)); });
        for (u64 at : {u64(0x38), u64(0x40), u64(0x48)}) add("task", [&] { return Get<u64>(Get<u64>(Main(0x4a89290)) + at); });
        add("sequence", [&] { return Get<u64>(Get<u64>(Get<u64>(Main(0x4a89290)) + 0x48)); });
        add("language", [&] { return Get<u32>(Main(0x1d201960)); });
        add("calendar", [&] { return Get<u64>(Var(0x9b8950)); });
        add("unit", [&] { return Get<u64>(Var(0x9f8ac0)); });
        return s;
    }
    template<class T> T Get(u64 at) const { return At<T>(Read(at, sizeof(T)), 0); }
    u64 Main(u64 offset) const { return host.main_base + offset; }
    /// The pointer stored in a main variable.
    u64 Var(u64 offset) const {
        const u64 p = Get<u64>(Main(offset));
        if (!p || p % 2) throw std::runtime_error("game data not loaded");
        return p;
    }

    bool Sample(Snapshot& out, std::string& why) {
        try {
            if (!pins_ok) {
                for (const auto& pin : Pins) {
                    u64 hash = UINT64_C(14695981039346656037);
                    for (u8 byte : Read(Main(pin.offset), pin.size)) hash = (hash ^ byte) * UINT64_C(1099511628211);
                    if (hash != pin.hash) throw std::runtime_error("unsupported game version");
                }
                pins_ok = true;
            }
            const Context before = Scene();
            if (before.sequence < 3 || before.sequence == 12) throw std::runtime_error("no game loaded");
            if (Get<int32_t>(Main(0x1d201960)) != 1) throw std::runtime_error("only the English language slot is supported");
            LoadText();
            flags = Read(Var(0x4a89ff0), 0x300);
            Snapshot first = Values(before), second = Values(before);
            const Context after = Scene();
            if (!(first == second) || !(before == after)) throw std::runtime_error("changing");
            out = std::move(second); why = "ready"; return true;
        } catch (const std::exception& e) { out = {}; why = e.what(); return false; }
    }

    bool Flag(int id) const { return size_t(id / 32 * 4 + 4) <= flags.size() && (At<u32>(flags, size_t(id / 32 * 4)) >> (id % 32) & 1); }
    std::string Text(u64 at, size_t n) const { auto b = Read(at, n); return p4g_text::Decode(b, russian); }
    std::string ArcanaName(int n) const { return n < 0 || n > 40 ? "" : Text(Var(0x885760) + u64(n) * 21, 21); }
    std::string SkillName(int n) const { return n < 0 || n >= 624 ? "" : Text(Var(0x885768) + u64(n) * 23, 23); }
    std::string EnemyName(int n) const { return n < 0 || n >= 368 ? "" : Text(Var(0x885770) + u64(n) * 21, 21); }
    std::string PersonaName(int n) const {
        if (n == 0xe0) n = 1; // the copy used in the dream battle: its table name is a spoiler the game never shows
        return n < 0 || n >= 256 ? "" : Text(Var(0x885778) + u64(n) * 21, 21); }
    std::string ItemName(int n) const { return n < 0 || n >= 2560 ? "" : Text(Var(0x9f8a90) + u64(n) * 24, 24); }
    ItemRecord ItemInfo(int n) const {
        const auto r = ItemBytes(n);
        ItemRecord i;
        i.type = At<u32>(r, 0); i.category = At<u32>(r, 4); i.attack = At<u16>(r, 8); i.hit = At<u16>(r, 0xa);
        i.defense = At<u16>(r, 0x10); i.evade = At<u16>(r, 0x12); i.place = r.at(0x20); i.skill = At<u32>(r, 0x24);
        i.effect = At<u16>(r, 0x28); i.wear = At<u32>(r, 0x30);
        return i;
    }
    Bytes ItemCounts() const { return Read(Var(0x9b8a30) + 0x30, 0xa00); }
    Bytes SkillRecord(int id) const {
        if (id <= 0 || id >= 0x1d8) throw std::runtime_error("no skill record");
        return Read(Var(0x885658) + u64(id) * 0x2c, 0x2c);
    }

    /// Skills of a member's Persona (and accessory) with their costs.
    std::vector<Skill> Skills(const Member& m, const PersonaRow& p) const {
        std::vector<int> ids;
        for (int id : p.skills) if (id > 0 && id < 624) ids.push_back(id);
        if (m.accessory_skill > 0 && m.accessory_skill < 624 && std::find(ids.begin(), ids.end(), m.accessory_skill) == ids.end())
            ids.push_back(m.accessory_skill);
        const std::set<int> owned(ids.begin(), ids.end());
        const int hp = Maximum(m.base_hp, owned, m.effects, false), sp = Maximum(m.base_sp, owned, m.effects, true);
        const auto elements = Read(Var(0x885650), 624 * 2);
        std::vector<Skill> out;
        for (int id : ids) {
            Skill s; s.id = id; s.element = elements[size_t(id) * 2]; s.name = SkillName(id);
            if (id < 0x1d8) { const auto r = SkillRecord(id); s.type = r.at(6); s.cost = SkillCost(r, hp, sp, owned, m.effects.contains(0x8c)); }
            out.push_back(std::move(s));
        }
        return out;
    }
    std::array<int, 5> StatBonuses(const Member& m) const {
        const auto accessory = ItemBytes(m.equip[2]);
        std::array<int, 5> out{};
        for (int s = 0; s < 5; ++s) out[s] = StatBonus(accessory, m.effects, s);
        return out;
    }
    struct PersonaInfo { int arcana{}, base_level{}, next_exp{-1}, next_level{}, next_skill{}; std::array<int, 7> affinity{}; };
    PersonaInfo Info(const Member& owner, const PersonaRow& p) const {
        if (p.id <= 0 || p.id >= 256) throw std::runtime_error("no Persona");
        PersonaInfo i;
        const auto r = Read(Var(0x885690) + u64(p.id) * 0xe, 0xe);
        i.arcana = r[2]; i.base_level = r[3];
        i.affinity = Affinities(Read(Var(0x885698) + u64(p.id) * 0x20, 0x20));
        std::vector<std::pair<int, int>> next;
        if (p.id >= 0xc0 && p.id < 0xd8) {
            const u64 party = Var(0x8856b0) + u64(p.id - 0xc0) * 0x26e;
            next = NextSkills(Read(party + 4, 32 * 4), 0, p.level, p.skills);
            if (p.level < 99) {
                const int unit = Get<u16>(party);
                if (unit < 1 || unit > 10) throw std::runtime_error("invalid Persona owner");
                i.next_exp = std::max(0, Get<int32_t>(Var(0x8856b8) + u64(unit) * 0x188 + u64(p.level + 1) * 4 - 0x318) - int(p.exp));
            }
        } else {
            next = NextSkills(Read(Var(0x8856a0) + u64(p.id) * 0x46 + 6, 16 * 4), i.base_level, p.level, p.skills);
            if (p.level < 99) i.next_exp = std::max(0, PersonaExp(p.level + 1, i.base_level) - int(p.exp));
        }
        (void)owner;
        if (!next.empty()) { i.next_level = next.front().first; i.next_skill = next.front().second; }
        return i;
    }
    int HeroNextExp(const Member& hero) const {
        if (hero.level >= 99) return -1;
        return std::max(0, Get<int32_t>(Main(0x75ab40) + u64(hero.level) * 4) - int(hero.exp));
    }
    struct SocialStat { std::string name, title; int rank{}, points{}, next{-1}; };
    std::vector<SocialStat> SocialStats(const Snapshot& v) const {
        const u64 thresholds = Var(0x9fac58), names = Var(0x9facf0), titles = Var(0x9fac50) + 8;
        std::vector<SocialStat> out;
        for (int s = 0; s < 5; ++s) {
            SocialStat t; t.points = v.social[s];
            const auto row = Read(thresholds + u64(s) * 8 + 8, 8);
            int sum = 0;
            t.rank = 5;
            for (int k = 1; k <= 4; ++k) { sum += At<u16>(row, size_t(k - 1) * 2); if (t.points < sum) { t.rank = k; t.next = sum - t.points; break; } }
            t.name = Text(names + 8 + u64(s) * 14, 14);
            t.title = Text(titles + u64(s) * 0x46 + u64(t.rank - 1) * 0xe, 0xe);
            out.push_back(std::move(t));
        }
        return out;
    }
    /// Owned items of one companion tab, in ID order.
    static constexpr int Tabs = 7;
    std::vector<Item> Items(int tab) const {
        static constexpr std::array<std::array<int, 4>, Tabs> pages{{{3, -1, -1, -1}, {0, 9, 1, 2}, {6, -1, -1, -1}, {5, -1, -1, -1}, {4, -1, -1, -1}, {8, -1, -1, -1}, {7, -1, -1, -1}}};
        const auto counts = ItemCounts();
        const auto names = Read(Var(0x9f8a90), 2560 * 24);
        std::vector<Item> out;
        for (int page : pages.at(size_t(tab)))
            for (int id = page * 256; page >= 0 && id < page * 256 + 256; ++id)
                if (counts[size_t(id)] && id != EmptyCostume) {
                    Item i{id, counts[size_t(id)], p4g_text::Decode(std::span(names).subspan(size_t(id) * 24, 24), russian)};
                    if (!p4g_text::Placeholder(i.name)) out.push_back(std::move(i));
                }
        return out;
    }
    /// What a member can put in a slot (0 weapon, 1 armor, 2 accessory): owned items whose wear mask
    /// allows them, the worn one first.
    std::vector<Item> Choices(const Member& m, int slot) const {
        static constexpr std::array<std::array<int, 2>, 3> pages{{{0, 9}, {1, -1}, {2, -1}}};
        const auto counts = ItemCounts();
        std::vector<Item> out;
        const int worn = m.equip.at(size_t(slot));
        out.push_back({worn, counts.at(size_t(worn)) + 1, ItemName(worn)});
        for (int page : pages.at(size_t(slot))) {
            if (page < 0) continue;
            const auto records = Read(Var(0x9f8a88) + u64(page) * 256 * 0x44, 256 * 0x44);
            for (int k = 0; k < 256; ++k) {
                const int id = page * 256 + k;
                if (id == worn || !counts[size_t(id)] || !(At<u32>(records, size_t(k) * 0x44 + 0x30) >> (m.id + 4) & 1)) continue;
                out.push_back({id, counts[size_t(id)], ItemName(id)});
            }
        }
        return out;
    }
    std::vector<SocialLink> Links() const {
        const auto records = Read(Var(0x9fabf0) + 4, 23 * 0x10);
        const auto info = Read(Var(0x9fac00) + 8, 35 * 0x64);
        std::vector<std::pair<int, SocialLink>> rows;
        for (int i = 0; i < 23; ++i) {
            const size_t at = size_t(i) * 0x10;
            const u32 state = At<u32>(records, at);
            SocialLink l; l.id = At<u16>(records, at + 4); l.rank = At<u16>(records, at + 6);
            if (!l.id) continue;
            if (l.id >= 35 || l.rank > 10) throw std::runtime_error("invalid Social Link");
            l.arcana = info[size_t(l.id) * 0x64 + 8];
            l.status = state & 2 ? 3 : state & 1 ? 2 : l.rank >= 10 ? 1 : 0;
            l.arcana_name = ArcanaName(l.arcana);
            l.name = Text(Var(0x9fac08) + 8 + u64(l.id) * 64, 64);
            rows.emplace_back(int(At<u32>(info, size_t(l.id) * 0x64)), std::move(l));
        }
        std::stable_sort(rows.begin(), rows.end(), [](const auto& a, const auto& b) { return a.first < b.first; });
        std::vector<SocialLink> out;
        for (auto& [race, link] : rows) out.push_back(std::move(link));
        return out;
    }
    /// Requests heard of so far: open ones first, then the finished.
    std::vector<Quest> Quests() {
        const auto rows = Table("cmpQuestTable.ctd"), names = Table("cmpQuestItem.ctd");
        std::vector<Quest> open, done;
        for (size_t i = 0; i < rows.count; ++i) {
            const size_t at = i * rows.width;
            if (!Flag(int(At<u32>(rows.data, at)))) continue;
            Quest q; q.id = At<int16_t>(rows.data, at + 0xc); q.number = int(i) + 1;
            q.fresh = Flag(int(At<u32>(rows.data, at + 4))); q.done = Flag(int(At<u32>(rows.data, at + 8)));
            if (q.id < 1 || size_t(q.id) > names.count) continue;
            q.name = p4g_text::Decode(std::span(names.data).subspan(size_t(q.id - 1) * names.width, names.width), russian);
            (q.done ? done : open).push_back(std::move(q));
        }
        open.insert(open.end(), done.begin(), done.end());
        return open;
    }
    /// The calendar's own notes whose condition holds.
    std::vector<Event> Events() {
        const auto rows = Table("cmpCalTable.ctd"), names = Table("cmpCalendarItem.ctd");
        std::vector<Event> out;
        for (size_t i = 0; i < rows.count; ++i) {
            const size_t at = i * rows.width;
            const u32 flag = At<u32>(rows.data, at + 4);
            const size_t name = At<u16>(rows.data, at + 8);
            if ((flag && !Flag(int(flag))) || name >= names.count) continue;
            Event e{At<u16>(rows.data, at), At<u16>(rows.data, at + 2),
                    p4g_text::Decode(std::span(names.data).subspan(name * names.width, names.width), russian)};
            if (e.month >= 1 && e.month <= 12 && e.day >= 1 && !p4g_text::Placeholder(e.name)) out.push_back(std::move(e));
        }
        return out;
    }
    struct DayInfo { bool holiday{}; int weather{}; };
    /// Weather 0 sunny, 1 rain, 2 cloud, 3 snow, 4 fog, 5 storm, 6 passing storm, 7 thunder.
    DayInfo Day(int day, int time, bool today) const {
        if (day < 0 || day > 365) return {};
        const auto r = Read(Main(0x73f0d8) + u64(day) * 6, 6);
        DayInfo d{r[0] != 0 || Weekday(day) == 0, time >= 2 && time <= 5 ? At<u16>(r, 4) : At<u16>(r, 2)};
        static constexpr int forced[]{0, 1, 2, 3, 4, 7};
        if (today) for (int i = 0; i < 6; ++i) if (Flag(0x1203 + i)) d.weather = forced[i];
        if (d.weather > 7) d.weather = 0;
        return d;
    }
    /// Name of the place: the dungeon floor inside the TV, else the field map; empty if unnamed.
    std::string Place() const {
        const Context c = Scene();
        u64 name = 0;
        if (c.dungeon) {
            const int floor = DungeonFloor(c);
            if (floor > 0 && floor < 180) name = Get<u64>(Var(0x76ded8 + 8) + u64(floor) * 8);
        }
        if (!name) {
            const auto at = Read(Var(0x792ab8), 8);
            const int major = At<int32_t>(at, 0), minor = At<int32_t>(at, 4);
            if (major < 0 || major > 39 || minor < 0 || minor > 255) return {};
            const u64 row = Get<u64>(Main(0x76df90 + u64(major) * 8));
            const int index = row ? Get<u16>(row + u64(minor) * 2) : 0;
            if (index <= 0 || index >= 300) return {};
            name = Get<u64>(Var(0x76de90 + 8) + u64(index) * 8);
        }
        if (!name) return {};
        for (size_t n : {size_t(96), size_t(32)}) try { return Text(name, n); } catch (...) {}
        return {};
    }
    std::vector<Enemy> Enemies() const {
        const u64 battle = Get<u64>(Main(0x885638));
        if (!battle) throw std::runtime_error("no battle");
        const u64 known = Get<u64>(Main(0x885630));
        std::vector<Enemy> out;
        std::set<u64> visited;
        for (u64 node = Get<u64>(battle + 0x1c0); node; node = Get<u64>(node + 0x520)) {
            if (node % 4 || !visited.insert(node).second || visited.size() > 64) throw std::runtime_error("battle changing");
            if (!(Get<u8>(node + 0x20) & 1)) continue;
            const u64 w = Get<u64>(node + 0x38);
            if (!w || Get<u8>(w + 0xa2) != 1) continue;
            const u64 at = Get<u64>(w + 0xcf0);
            if (!at) continue;
            const auto u = Read(at, 0x84);
            Enemy e; e.id = At<u16>(u, 2);
            if (!(At<u16>(u, 0) & 4) || e.id <= 0 || e.id >= 368) continue;
            const auto r = Read(Var(0x885670) + u64(e.id) * 0x3c, 0x3c);
            e.level = u[6]; e.hp = At<u16>(u, 8); e.sp = At<u16>(u, 0xa); e.status = At<u32>(u, 0xc);
            for (size_t k = 0; k < 3; ++k) e.buffs[k] = u[0x1c + k];
            e.max_hp = std::max<int>(e.hp, At<u16>(r, 4)); e.max_sp = std::max<int>(e.sp, At<u16>(r, 6));
            const u16 kind = At<u16>(r, 0);
            e.hidden = kind & 8;
            e.secret = kind & 0x4004; // 0x86040: bosses, Reapers and Hands have "?" for level and HP on the native Analyze panel
            e.arcana = ArcanaName(r[2]); e.name = EnemyName(e.id);
            if (e.hp <= 0 || e.status & KnockedOut) continue;
            e.affinity = Affinities(Read(Var(0x885678) + u64(e.id) * 0x20, 0x20));
            static constexpr int elements[]{0, 1, 2, 3, 4, 6, 7};
            const bool all = !(kind & 0x4004) && Flag(0x1403) && Flag(0x1408), none = !(kind & 0x4004) && Flag(0x1403) && Flag(0x1409);
            for (int k = 0; k < 7; ++k) {
                const int bit = e.id * 8 + elements[k];
                if (none || (!all && !(known && Get<u32>(known + u64(bit / 32) * 4) >> (bit % 32) & 1))) e.affinity[k] = -1;
            }
            out.push_back(std::move(e));
            if (out.size() >= 8) break;
        }
        return out;
    }
    /// The dungeon floor around the leader, limited to what the game's own minimap shows.
    FloorMap Map() const {
        const Context c = Scene();
        if (!c.dungeon || c.battle) throw std::runtime_error("not in a dungeon");
        FloorMap m;
        m.floor = DungeonFloor(c);
        const auto plan_data = Read(Main(0x9ff068) + 0xcc, 0x10 + FloorMap::H * 0x100);
        const u8* const grid = plan_data.data() + 0x10;
        const auto explored = Read(Var(0x4a70c70), FloorMap::H * 2);
        // As the game's minimap: 0x1416 shows the whole floor, 0x1417 turns the map off.
        const bool whole = Flag(0x1416), off = Flag(0x1417);
        auto door = [&](int x, int y) { return x >= 0 && x < FloorMap::W && y >= 0 && y < FloorMap::H ? grid[size_t(y) * 0x100 + size_t(x) * 0x10 + 0xb] : u8(0); };
        int cells = 0;
        for (int i = 0; i < FloorMap::W * FloorMap::H; ++i) {
            const size_t at = size_t(i / FloorMap::W) * 0x100 + size_t(i % FloorMap::W) * 0x10;
            m.sides[i] = grid[at + 0xa] & 15;
            // 2: kept free around the rooms by the floor generator; no open side: the unused corner of a room's square.
            m.kind[i] = grid[at] == 1 && m.sides[i] ? 1 : 0; cells += m.kind[i];
            m.stairs[i] = m.kind[i] && grid[at + 4] == 6;
            // A door is noted on both cells it joins (0x1d51e0 opens it on both); a mark on one side only is no door.
            constexpr int dx[4]{0, -1, 0, 1}, dy[4]{-1, 0, 1, 0};
            for (int k = 0; k < 4; ++k) {
                const u8 a = door(i % FloorMap::W, i / FloorMap::W), b = door(i % FloorMap::W + dx[k], i / FloorMap::W + dy[k]); const int o = k ^ 2;
                if ((a >> k & 1) && (b >> o & 1) && !((a >> (k + 4) & 1) && (b >> (o + 4) & 1))) m.doors[i] |= u8(1 << k);
            }
            m.seen[i] = m.kind[i] && (whole || At<u16>(explored, size_t(i / FloorMap::W) * 2) >> (i % FloorMap::W) & 1);
        }
        if (!cells) throw std::runtime_error("no floor plan here");
        // The stairs on: the first inner cell of the room at the plan's exit (0x2bbe50).
        for (int k = 0; k < 4; ++k) {
            const int x = plan_data[2] + (k & 1), y = plan_data[3] + (k >> 1);
            if (x >= FloorMap::W || y >= FloorMap::H || grid[size_t(y) * 0x100 + size_t(x) * 0x10 + 1] >> 4 != 2) continue;
            m.stairs[size_t(y * FloorMap::W + x)] = 2; break;
        }
        const auto matrix = Read(Var(0xa11450 + 0x58) + 0x330, 0x40);
        m.forward_x = At<float>(matrix, 0x20); m.forward_z = At<float>(matrix, 0x28);
        m.x = At<float>(matrix, 0x30); m.z = At<float>(matrix, 0x38);
        const float y = At<float>(matrix, 0x34);
        if (!std::isfinite(m.x) || !std::isfinite(m.z) || !std::isfinite(y) || !std::isfinite(m.forward_x) || !std::isfinite(m.forward_z))
            throw std::runtime_error("position unavailable");
        // Floors without a minimap (the dream, the studio) keep no record: remember where the leader has been.
        const bool recorded = !off && std::any_of(m.seen.begin(), m.seen.end(), [](u8 s) { return s != 0; });
        u64 plan = 14695981039346656037u ^ u64(m.floor);
        for (int i = 0; i < FloorMap::W * FloorMap::H; ++i) plan = (plan ^ u64(m.kind[i] | m.sides[i] << 1)) * 1099511628211u;
        if (plan != walked_plan) { walked_plan = plan; walked.fill(false); }
        const int here_x = int(std::floor((m.x + 600) / 1200)), here_z = int(std::floor((m.z + 600) / 1200));
        if (here_x >= 0 && here_x < FloorMap::W && here_z >= 0 && here_z < FloorMap::H) walked[size_t(here_z * FloorMap::W + here_x)] = true;
        for (int i = 0; i < FloorMap::W * FloorMap::H; ++i) if (!recorded) m.seen[i] = m.kind[i] && walked[size_t(i)];
        auto seen = [&](float x, float z) {
            const int cx = int(std::floor((x + 600) / 1200)), cz = int(std::floor((z + 600) / 1200));
            return std::isfinite(x) && std::isfinite(z) && cx >= 0 && cx < FloorMap::W && cz >= 0 && cz < FloorMap::H && m.seen[size_t(cz * FloorMap::W + cx)];
        };
        if (off) return m; // the game shows no minimap here: the walked cells only
        const auto chests = Read(Main(0xa1a7b8), 8 * 0x190);
        for (size_t at = 0; at < chests.size(); at += 0x190) {
            if (!At<u32>(chests, at) || At<u32>(chests, at + 8) == 1) continue;
            const FloorMap::Icon k{At<float>(chests, at + 0x170), At<float>(chests, at + 0x178)};
            if (seen(k.x, k.z) || (Flag(0x1013) && std::isfinite(k.x) && std::isfinite(k.z))) m.chests.push_back(k);
        }
        const float range = Flag(0x1012) ? 6000.f : 2400.f;
        for (int i = 0; i < 15; ++i) try {
            const auto unit = Read(Main(0xa13350) + u64(i) * 0x7c0, 0x68);
            if (!At<u64>(unit, 0x48) || !At<u64>(unit, 0x58) || !At<u64>(unit, 0x60)) continue;
            const auto pos = Read(At<u64>(unit, 0x58) + 0x360, 12);
            const FloorMap::Icon k{At<float>(pos, 0), At<float>(pos, 8)};
            const float dy = At<float>(pos, 4) - y, dx = k.x - m.x, dz = k.z - m.z;
            if (std::isfinite(dy) && std::sqrt(dx * dx + dy * dy + dz * dz) < range && (Flag(0x1012) || seen(k.x, k.z))) m.shadows.push_back(k);
        } catch (const std::exception&) {}
        return m;
    }

    // ---- guarded writes ---------------------------------------------------------------------
    // The same values the native camp menu writes, only while no menu, battle, event or scene
    // change is running, each checked against what the companion last showed.
    enum class Result { Done, Busy, Changed, Refused, Failed };

    /// 0x7d4f0: the hero's equipped Persona is the s16 at P + 0xa30.
    Result EquipPersona(int slot, int expected_id) {
        Snapshot v; std::string why;
        if (!Sample(v, why) || !v.quiet) return Result::Busy;
        auto row = std::find_if(v.stock.begin(), v.stock.end(), [&](const PersonaRow& p) { return p.slot == slot; });
        if (row == v.stock.end() || row->id != expected_id) return Result::Changed;
        if (v.equipped == slot) return Result::Refused;
        const u64 at = Var(0x9b8a30) + 0xa30;
        if (!Store<int16_t>(at, int16_t(v.equipped), int16_t(slot))) return Result::Failed;
        ClampHero(slot);
        return Result::Done;
    }
    /// 0xedc10: the worn item goes back to the bag (cap 99), the new one leaves it.
    Result Equip(int unit, int slot, int worn, int item) {
        Snapshot v; std::string why;
        if (slot < 0 || slot > 2 || !Sample(v, why) || !v.quiet) return Result::Busy;
        const Member* m = Find(v, unit);
        if (!m || m->equip[size_t(slot)] != worn) return Result::Changed;
        if (worn == item) return Result::Refused;
        const auto choices = Choices(*m, slot);
        if (std::none_of(choices.begin(), choices.end(), [&](const Item& i) { return i.id == item; })) return Result::Changed;
        const u64 counts = Var(0x9b8a30) + 0x30, at = Unit(unit) + 0x4c + u64(slot) * 2;
        const u8 mine = Get<u8>(counts + u64(item)), back = Get<u8>(counts + u64(worn));
        if (!mine) return Result::Changed;
        // The new item leaves the bag first: an interrupted change can lose one item, never copy it.
        if (!Store<u8>(counts + u64(item), mine, u8(mine - 1))) return Result::Failed;
        if (!Store<u16>(at, u16(worn), u16(item))) { Store<u8>(counts + u64(item), u8(mine - 1), mine); return Result::Failed; }
        if (back <= 98) Store<u8>(counts + u64(worn), back, u8(back + 1));
        ClampVitals(unit);
        return Result::Done;
    }
    /// 0xf2950 / 0x76b60 for healing, curing and reviving consumables.
    Result UseItem(int item, int unit) {
        Snapshot v; std::string why;
        if (!Sample(v, why) || !v.quiet) return Result::Busy;
        const auto heal = HealingFor(item);
        if (!heal) return Result::Refused;
        const u64 count_at = Var(0x9b8a30) + 0x30 + u64(item);
        const u8 count = Get<u8>(count_at);
        if (!count) return Result::Changed;
        bool any = false;
        for (int i = 0; i < v.party; ++i) {
            const auto& m = v.members[size_t(i)];
            if (heal->all || m.id == unit) any |= Apply(*heal, m.hp, m.sp, m.status, m.max_hp, m.max_sp).changed;
        }
        if (!any) return Result::Refused;
        if (!Store<u8>(count_at, count, u8(count - 1))) return Result::Failed;
        for (int i = 0; i < v.party; ++i) {
            const auto& m = v.members[size_t(i)];
            if (!heal->all && m.id != unit) continue;
            const auto r = Apply(*heal, m.hp, m.sp, m.status, m.max_hp, m.max_sp);
            const u64 at = Unit(m.id);
            if (r.status != m.status) Store<u32>(at + 0xc, m.status, r.status);
            if (r.hp != m.hp) Store<u16>(at + 8, u16(m.hp), u16(r.hp));
            if (r.sp != m.sp) Store<u16>(at + 0xa, u16(m.sp), u16(r.sp));
        }
        return Result::Done;
    }
    /// The healing a consumable does in the camp menu, if that is all it does.
    std::optional<Healing> HealingFor(int item) const {
        if (item < 0x300 || item >= 0x400) return std::nullopt;
        const auto info = ItemInfo(item);
        if ((info.place != 0 && info.place != 2) || !info.skill || info.skill >= 0x1d8) return std::nullopt;
        const auto h = HealingOf(SkillRecord(int(info.skill)));
        return h.Any() ? std::optional(h) : std::nullopt;
    }

private:
    EdenDsmodHostApi host;
    bool pins_ok{}, text_known{};
    Bytes flags;
    u64 table_at{};
    std::map<std::string, std::pair<u64, u32>> tables;
    mutable u64 walked_plan{};
    mutable std::array<bool, size_t(FloorMap::W * FloorMap::H)> walked{};

    // Sequences (the names in the game's table at [0x4a89298]): 1 initread, 2 startread, 3 BATTLE, 5 EVENT, 6 FIELD,
    // 7 TOOL EVENT, 8 DUNGEON, 10 calendar, 12 TITLE, 13 NAME ENTRY, 17 LMAP, 18 MOVIE.
    struct Context {
        int sequence{}; bool busy{}, camp{}, script{}; u64 battle{}, dungeon{};
        bool operator==(const Context&) const = default;
    };
    struct Rows { Bytes data; size_t count{}, width{}; };

    static const Member* Find(const Snapshot& v, int unit) {
        for (const auto& m : v.members) if (m.id == unit) return &m;
        return nullptr;
    }
    u64 Unit(int id) const { return Var(0x9f8ac0) + u64(id - 1) * 0x84; }
    Bytes ItemBytes(int n) const {
        if (n < 0 || n >= 2560) throw std::runtime_error("invalid item");
        return Read(Var(0x9f8a88) + u64(n) * 0x44, 0x44);
    }
    static std::array<int, 7> Affinities(const Bytes& r) {
        static constexpr size_t elements[]{0, 1, 2, 3, 4, 6, 7};
        std::array<int, 7> out{};
        for (size_t k = 0; k < 7; ++k) out[k] = AffinityOf(At<u16>(r, elements[k] * 2));
        return out;
    }
    template<class T> bool Store(u64 at, T expected, T value) {
        if (!host.write_memory || Get<T>(at) != expected) return false;
        return host.write_memory(host.userdata, at, &value, sizeof value) && Get<T>(at) == value;
    }
    /// 0x1126e0 after a change of equipment: HP and SP never exceed the new maximum.
    void ClampVitals(int unit) {
        Snapshot v; std::string why;
        if (!Sample(v, why)) return;
        if (const Member* m = Find(v, unit)) {
            const u64 at = Unit(unit);
            if (true_max_hp[size_t(unit)] && m->hp > true_max_hp[size_t(unit)]) Store<u16>(at + 8, u16(m->hp), u16(true_max_hp[size_t(unit)]));
            if (true_max_sp[size_t(unit)] && m->sp > true_max_sp[size_t(unit)]) Store<u16>(at + 0xa, u16(m->sp), u16(true_max_sp[size_t(unit)]));
        }
    }
    void ClampHero(int) { ClampVitals(1); }
    /// Which order of glyph codes the game's texts use: the retail arcana table starts with ASCII.
    void LoadText() {
        if (text_known) return;
        const auto raw = Read(Var(0x885760), 21 * 23);
        int retail = 0, names = 0;
        for (size_t i = 1; i < 23; ++i) {
            const u8* s = &raw[i * 21];
            if (!s[0]) continue;
            ++names;
            retail += s[0] >= 'A' && s[0] <= 'Z' && s[1] >= 'a' && s[1] <= 'z';
        }
        if (names < 10) throw std::runtime_error("text not loaded");
        // In the mod's order both bytes of "Ду", "Ма", ... are below 0x60 for the capital and the
        // English names' second letters (all lower case) are 0x61..0x7a in every entry.
        static constexpr std::string_view first[]{"Fool", "Magician", "Priestess", "Empress", "Emperor"};
        bool english = false;
        for (size_t i = 0; i < 23 && !english; ++i)
            for (auto f : first) english |= std::memcmp(&raw[i * 21], f.data(), f.size()) == 0;
        russian = !english;
        text_known = true;
        (void)retail;
    }
    int DungeonFloor(const Context& c) const { return Get<int32_t>(Get<u64>(c.dungeon + 0x48) + 4); }

    /// A table of init/cmpTable.bin as the game keeps it loaded.
    Rows Table(const char* name) {
        const u64 at = Var(0x9b8a28);
        if (at != table_at || tables.empty()) {
            tables.clear(); table_at = at;
            const u32 n = Get<u32>(at);
            if (!n || n > 256) throw std::runtime_error("menu tables not loaded");
            u64 p = at + 4;
            for (u32 i = 0; i < n; ++i) {
                const auto head = Read(p, 0x24);
                const u32 size = At<u32>(head, 0x20);
                if (size > 0x100000) throw std::runtime_error("menu tables damaged");
                std::string key;
                for (size_t k = 0; k < 32 && head[k]; ++k) key += char(head[k]);
                tables[key] = {p + 0x24, size}; p += 0x24 + size;
            }
        }
        const auto it = tables.find(name);
        if (it == tables.end() || it->second.second < 0x10) throw std::runtime_error("menu table missing");
        const auto head = Read(it->second.first, 0x10);
        Rows r; r.count = At<u32>(head, 4);
        const u32 bytes = At<u32>(head, 0);
        if (!r.count || r.count > 4096 || bytes > it->second.second - 0x10 + 0xf || bytes % r.count) throw std::runtime_error("menu table damaged");
        r.width = bytes / r.count;
        r.data = Read(it->second.first + 0x10, bytes);
        return r;
    }

    Context Scene() const {
        Context c;
        const u64 observer = Get<u64>(Main(0x4a89290));
        if (!observer) throw std::runtime_error("game starting");
        const auto task = Read(observer, 0x58);
        if (At<u64>(task, 0x38) != Main(0x2de6c0) || At<u64>(task, 0x40) != Main(0x2de7c0)) throw std::runtime_error("sequence unavailable");
        const auto seq = Read(At<u64>(task, 0x48), 0x20);
        c.sequence = At<int32_t>(seq, 4);
        c.busy = At<u8>(seq, 0) & 1;
        const_cast<Reader*>(this)->last_sequence = c.sequence;
        c.battle = Get<u64>(Main(0x885638));
        const auto heads = Read(Main(0x1d201ae0), 24);
        std::set<u64> visited;
        for (size_t i = 0; i < 3; ++i)
            for (u64 node = At<u64>(heads, i * 8); node;) {
                if (node % 4 || !visited.insert(node).second || visited.size() > 512) throw std::runtime_error("changing");
                const auto t = Read(node, 0x58);
                const u64 fn = At<u64>(t, 0x38);
                if (fn == Main(0x10ed00) || fn == Main(0xf2e40)) c.camp = true; // "cmpSystemMain" and its item page
                if (fn == Main(0x2e1040)) c.script = true; // a conversation or scene
                if (fn == Main(0x1cd290)) c.dungeon = node;
                node = At<u64>(t, 0x50);
            }
        return c;
    }
    std::string PersonName(int id) const {
        try {
            if (id == 1) {
                // The strings the game draws (0x111a80): the saved copies at state + 0xc and + 0x1e
                // are in the language's own encoding (0x2cca80), not in glyph codes.
                const auto name = Text(Main(0x9b8a4a), 18);
                return name.empty() ? Text(Main(0x9b8a38), 18) : name;
            }
            return Text(Get<u64>(Var(0x75aa20 + 8) + u64(id) * 8), 24);
        } catch (const std::exception&) { return {}; }
    }
    static PersonaRow Persona(const Bytes& b, size_t at, int slot) {
        PersonaRow p; p.slot = slot; p.id = At<u16>(b, at + 2); p.level = b.at(at + 4); p.exp = At<u32>(b, at + 8);
        for (size_t k = 0; k < 8; ++k) p.skills[k] = At<u16>(b, at + 0xc + k * 2);
        for (size_t s = 0; s < 5; ++s)
            p.stats[s] = std::clamp(b.at(at + 0x1c + s) + int8_t(b.at(at + 0x21 + s)) + int8_t(b.at(at + 0x26 + s)), 0, 99);
        return p;
    }
    std::array<int, 9> true_max_hp{}, true_max_sp{};
    Snapshot Values(const Context& c) {
        Snapshot v;
        const auto calendar = Read(Var(0x9b8950), 12);
        v.day = At<u16>(calendar, 0); v.time = calendar[2]; v.sequence = c.sequence;
        if (v.day > 365 || v.time > 15) throw std::runtime_error("calendar unavailable");
        v.battle = c.battle != 0; v.dungeon = c.dungeon != 0;
        v.quiet = (c.sequence == 6 || c.sequence == 8) && !c.busy && !c.camp && !c.script && !c.battle;
        const auto s = Read(Var(0x9b8a30), 0xc80), units = Read(Var(0x9f8ac0), Heroes * 0x84);
        v.money = At<int32_t>(s, 0);
        v.equipped = At<int16_t>(s, 0xa30);
        v.capacity = Flag(0x1202) ? 12 : Flag(0x1201) ? 10 : Flag(0x1200) ? 8 : 6;
        for (int i = 0; i < 12; ++i) {
            const size_t at = 0xa34 + size_t(i) * 0x30;
            if (!(s[at] & 1)) continue;
            const auto p = Persona(s, at, i);
            if (p.id > 0 && p.id < 256) v.stock.push_back(p);
        }
        // Flags that record who has joined (0xf6820).
        static constexpr int joined[]{0, 0, 0x30, 0x31, 0x32, 0x34, 0x33, 0x36, 0x35};
        std::vector<int> order{1};
        auto add = [&](int id) { if (id >= 1 && id <= Heroes && id != 5 && std::find(order.begin(), order.end(), id) == order.end()) order.push_back(id); };
        for (size_t i = 0; i < 3; ++i) add(At<u16>(s, 4 + i * 2));
        v.party = int(order.size());
        for (int id = 2; id <= Heroes; ++id) if (Flag(joined[id])) add(id);
        for (int id : order) {
            const size_t at = size_t(id - 1) * 0x84;
            Member m; m.id = id;
            if (At<u16>(units, at + 2) != id && id != 1) { if (int(v.members.size()) < v.party) --v.party; continue; }
            m.hp = At<u16>(units, at + 8); m.sp = At<u16>(units, at + 0xa); m.status = At<u32>(units, at + 0xc);
            for (size_t k = 0; k < 3; ++k) m.buffs[k] = units[at + 0x1c + k];
            for (size_t k = 0; k < 4; ++k) m.equip[k] = At<u16>(units, at + 0x4c + k * 2);
            if (id == 1) {
                m.level = units[at + 6]; m.exp = At<u32>(units, at + 0x40);
                for (size_t k = 0; k < 5; ++k) v.social[k] = At<u16>(units, at + 0x34 + k * 2);
                for (const auto& p : v.stock) if (p.slot == v.equipped) m.persona = p;
            } else {
                m.persona = Persona(units, at + 0x54, 0);
                m.level = m.persona.level; m.exp = m.persona.exp;
            }
            if (m.level < 1 || m.level > 99) throw std::runtime_error("no game loaded");
            std::set<int> skills(m.persona.skills.begin(), m.persona.skills.end());
            m.accessory_skill = int(At<u32>(ItemBytes(m.equip[2]), 0x24));
            skills.insert(m.accessory_skill);
            ++m.effects[At<u16>(ItemBytes(m.equip[0]), 0x28)];
            ++m.effects[At<u16>(ItemBytes(m.equip[1]), 0x28)];
            const auto base = Read(Main(0x75accc) + u64(m.level) * 0x2c + u64(id) * 4 - 44, 4);
            m.base_hp = At<u16>(base, 0); m.base_sp = At<u16>(base, 2);
            m.max_hp = true_max_hp[size_t(id)] = Maximum(m.base_hp, skills, m.effects, false);
            m.max_sp = true_max_sp[size_t(id)] = Maximum(m.base_sp, skills, m.effects, true);
            m.max_hp = std::max(m.max_hp, m.hp); m.max_sp = std::max(m.max_sp, m.sp);
            m.name = PersonName(id);
            v.members.push_back(std::move(m));
        }
        if (v.members.empty()) throw std::runtime_error("no game loaded");
        v.holiday = Day(v.day, v.time, false).holiday;
        return v;
    }
};
} // namespace p4g
