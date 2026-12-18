// SPDX-License-Identifier: GPL-3.0-or-later
#include "dqb1_reader.h"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>

namespace dqb1 {
namespace {
using dsmod_sdk::Le16;
using dsmod_sdk::Le32;

// main + 0x9EE8D0 -> owner; owner + 0x48 -> the player's data.
constexpr u64 OwnerAt = 0x9EE8D0, OwnerToBase = 0x48;
constexpr u64 PlayerAt = 0x1E360; // x, y, z; +0x16 max hp, +0x18 hp, +0x1A max hunger, +0x1C hunger
constexpr u64 NameAt = 0x31570;   // UTF-8
constexpr u64 AttackAt = 0x31A94; // attack, then defence, worn gear included
constexpr u64 ItemsAt = 0x36B30;  // every Slot in a row: items, gear, stored items, stored gear
constexpr u64 WornAt = 0x380AC;   // which piece of gear is in each place, 0xFFFF for none
constexpr int WornPlaces[WornSlots]{0, 1, 2, 3, 4, 6, 7, 8, 9};
constexpr u16 MaxId = 0x1000;

bool Read(const EdenDsmodHostApi& h, u64 at, void* out, std::size_t n) {
    return dsmod_sdk::ReadGuest<dsmod_sdk::MissingIsMapped::Reject>(h, at, out, n);
}
float LeF(const u8* p) {
    float f;
    const u32 v = Le32(p);
    std::memcpy(&f, &v, 4);
    return f;
}
bool Pointer(u64 p) {
    return p >= 0x1000000 && p < (u64{1} << 39) && (p & 7) == 0;
}
bool Sane(float v, float lo, float hi) {
    return std::isfinite(v) && v >= lo && v <= hi;
}
// Upper-case ASCII for searching and sorting: accents dropped, apostrophes left out ("KINGS" finds King's).
std::string FoldAll(const std::string& s) {
    static constexpr char Latin[] = "AAAAAAACEEEEIIIIDNOOOOO*OUUUUYTS"; // U+00C0 to U+00DF; the next 32 are their small letters
    std::string out;
    for (std::size_t i = 0; i < s.size(); ++i) {
        const u8 c = static_cast<u8>(s[i]);
        if (c == 0xC3 && i + 1 < s.size())
            out += Latin[static_cast<u8>(s[++i]) & 0x1F];
        else if (c != '\'')
            out += static_cast<char>(c >= 'a' && c <= 'z' ? c - 32 : c);
    }
    return out;
}
} // namespace

std::vector<Row> BuildRows(const std::array<Slot, AllSlots>& slots, const Filter& f, const Names& names) {
    std::vector<Row> rows;
    std::string query = FoldAll(f.query);
    // The game writes "Armour" and "Colour"; let the American spellings find them too.
    for (const auto& [us, uk] : {std::pair{"ARMOR", "ARMOUR"}, std::pair{"COLOR", "COLOUR"}})
        if (const auto at = query.find(us); at != std::string::npos)
            query.replace(at, 5, uk);
    for (int i = 0; i < AllSlots; ++i) {
        const Slot s = slots[i];
        const bool carried = i < OnYou;
        const u32 count = IsGear(i) ? 1 : s.count;
        if (!s.id || (f.scope == Scope::Carried && !carried) || (f.scope == Scope::Stored && carried))
            continue;
        if (f.group && (s.id >= ItemCount || ItemGroup[s.id] != f.group))
            continue;
        if (!query.empty() && FoldAll(names.Of(s.id)).find(query) == std::string::npos)
            continue;
        // Several stacks of one item in the same place read as one line with the total.
        const auto same = std::find_if(rows.begin(), rows.end(), [&](const Row& r) {
            return r.id == s.id && r.carried == carried;
        });
        if (same != rows.end())
            same->count += count;
        else
            rows.push_back({s.id, count, carried, i});
    }
    if (f.sort == Sort::Name) {
        std::stable_sort(rows.begin(), rows.end(), [&](const Row& a, const Row& b) {
            return FoldAll(names.Of(a.id)) < FoldAll(names.Of(b.id));
        });
    } else if (f.sort == Sort::Most) {
        std::stable_sort(rows.begin(), rows.end(),
                         [](const Row& a, const Row& b) { return a.count > b.count; });
    }
    return rows;
}

bool Reader::ReadSlots(const EdenDsmodHostApi& h, u64 at, std::array<Slot, AllSlots>& out) const {
    std::array<u8, AllSlots * 4> b;
    if (!Read(h, at + ItemsAt, b.data(), b.size()))
        return false;
    for (int i = 0; i < AllSlots; ++i) {
        out[i] = {Le16(&b[i * 4]), Le16(&b[i * 4 + 2])};
        if (out[i].id >= MaxId || (!IsGear(i) && out[i].count > 9999))
            return false;
    }
    return true;
}

bool Reader::Find(const EdenDsmodHostApi& h, u64& o, u64& b) const {
    return Read(h, h.main_base + OwnerAt, &o, 8) && Pointer(o) && Read(h, o + OwnerToBase, &b, 8) && Pointer(b);
}

bool Reader::ReadLive(const EdenDsmodHostApi& h, u64 at, Live& out, bool acquiring) const {
    std::array<u8, 0x20> p;
    std::array<u8, 0x20> n;
    std::array<u8, 4> a;
    std::array<u8, 20> w;
    std::array<u8, GearSlots * 4> g;
    if (!Read(h, at + PlayerAt, p.data(), p.size()) || !Read(h, at + NameAt, n.data(), n.size()) ||
        !Read(h, at + AttackAt, a.data(), a.size()) || !Read(h, at + WornAt, w.data(), w.size()) ||
        !Read(h, at + ItemsAt + CarrySlots * 4, g.data(), g.size()))
        return false;
    Live v;
    v.x = LeF(&p[0]);
    v.y = LeF(&p[4]);
    v.z = LeF(&p[8]);
    v.max_hp = Le16(&p[0x16]);
    v.hp = Le16(&p[0x18]);
    v.max_hunger = Le16(&p[0x1A]);
    v.hunger = Le16(&p[0x1C]);
    v.attack = Le16(&a[0]);
    v.defense = Le16(&a[2]);
    if (v.max_hp < 1 || v.max_hp > 2000 || v.hp > 2000 || v.max_hunger < 100 || v.max_hunger > 30000 ||
        v.hunger > v.max_hunger || v.attack > 9999 || v.defense > 9999 || !Sane(v.x, -20000, 20000) ||
        !Sane(v.y, -20000, 20000) || !Sane(v.z, -20000, 20000))
        return false;
    const char* name = reinterpret_cast<const char*>(n.data());
    v.name.assign(name, strnlen(name, n.size() - 1));
    if (acquiring && (v.hp < 1 || v.hp > v.max_hp || v.name.empty() || (v.x == 0 && v.y == 0 && v.z == 0)))
        return false;
    for (int i = 0; i < WornSlots; ++i) {
        const u16 k = Le16(&w[WornPlaces[i] * 2]);
        v.worn[i] = k < GearSlots ? Le16(&g[k * 4]) : u16{0};
    }
    out = v;
    return true;
}

void Reader::Sample(const EdenDsmodHostApi& h) {
    u64 o{}, b{};
    Live v;
    std::array<Slot, AllSlots> got;
    if (!Find(h, o, b) || !ReadLive(h, b, v, !ready) || (!ready && !ReadSlots(h, b, got))) {
        if (ready && ++bad_samples > 90) { // a second and a half of nonsense: back at the title
            ready = false;
            owner = base = 0;
            map.Forget();
        }
    } else {
        if (!ready || b != base)
            slot_timer = 0;
        ready = true;
        owner = o;
        base = b;
        live = v;
        bad_samples = 0;
        if (--slot_timer <= 0) {
            slot_timer = 10;
            if (ReadSlots(h, b, got) && std::memcmp(got.data(), slots.data(), sizeof got) != 0) {
                slots = got;
                rows_dirty = true;
            }
        }
        if (names.Step(h, base))
            rows_dirty = true;
    }
    Publish(h);
}

void Reader::Publish(const EdenDsmodHostApi& h) {
    const auto num = [&](const char* k, s64 v) { h.publish_i64(h.userdata, k, v); };
    const auto text = [&](const char* k, const std::string& v) { h.publish_text(h.userdata, k, v.c_str()); };
    num("dq.ready", ready);
    num("types.close", close_types > 0);
    if (close_types > 0)
        --close_types;
    if (!ready) {
        char line[64];
        std::snprintf(line, sizeof line, "Game version %02X%02X%02X%02X", h.build_id[0], h.build_id[1], h.build_id[2], h.build_id[3]);
        text("dq.diag", line);
        return;
    }
    num("you.hp", live.hp);
    num("you.maxhp", std::max(live.max_hp, live.hp));
    num("you.hplow", live.hp * 4 <= live.max_hp);
    const u32 food = (live.hunger * 100 + live.max_hunger - 1) / live.max_hunger; // the game rounds up
    num("you.hunger", food);
    num("you.hungry", food <= 25);
    num("you.attack", live.attack);
    num("you.defense", live.defense);
    text("you.name", live.name.empty() ? "Builder" : live.name);
    for (int i = 0; i < WornSlots; ++i) {
        const std::string n = std::to_string(i);
        num(("worn.on" + n).c_str(), live.worn[i] != 0);
        text(("worn.name" + n).c_str(), live.worn[i] ? names.Of(live.worn[i]) : "");
    }
    num("isle.x", std::lround(live.x));
    num("isle.y", std::lround(live.y));
    num("isle.z", std::lround(live.z));

    int used[4]{};
    for (int i = 0; i < AllSlots; ++i)
        if (slots[i].id)
            ++used[i < CarrySlots ? 0 : i < OnYou ? 1 : i < OnYou + CofferSlots ? 2 : 3];
    num("carry.used", used[0]);
    num("gear.used", used[1]);
    num("coffer.used", used[2]);
    num("cgear.used", used[3]);
    num("carry.full", used[0] >= CarrySlots);
    num("coffer.full", used[2] >= CofferSlots - 10);

    const char* page = h.get_text ? h.get_text(h.userdata, "__page") : nullptr;
    map.Update(h, owner, live.x, live.z, page && std::strcmp(page, "map") == 0);
    map.Publish(h, live.x, live.z);
    PublishBag(h, page ? page : "bag");
}

void Reader::PublishBag(const EdenDsmodHostApi& h, const char* page) {
    const bool list = std::strcmp(page, "bag") == 0, keys = std::strcmp(page, "search") == 0;
    if (!list && !keys && std::strcmp(page, "types") != 0)
        return;
    if (rows_dirty) {
        rows = BuildRows(slots, filter, names);
        rows_dirty = false;
    }
    const auto num = [&](const std::string& k, s64 v) { h.publish_i64(h.userdata, k.c_str(), v); };
    const auto text = [&](const std::string& k, const std::string& v) {
        h.publish_text(h.userdata, k.c_str(), v.c_str());
    };
    const int count = static_cast<int>(rows.size());
    num("list.count", count);
    const bool bare = std::none_of(std::begin(slots), std::end(slots), [](const auto& s) { return s.id != 0; });
    num("list.none", count == 0 && !bare);
    num("list.bare", bare);
    num("list.epoch", list_epoch);
    num("q.has", !filter.query.empty());
    text("q.text", filter.query);
    num("f.group", filter.group);
    num("f.grouped", filter.group != 0);
    num("f.scope", static_cast<int>(filter.scope));
    text("f.group.name", filter.group ? GroupNames[filter.group] : "Every type");
    static constexpr const char* SortNames[]{"In order", "A to Z", "Most first"};
    text("f.sort.name", SortNames[static_cast<int>(filter.sort)]);
    text("list.found", count == 1 ? "1 match" : std::to_string(count) + " matches");
    for (int g = 0; g < GroupCount; ++g)
        num("f.g" + std::to_string(g), filter.group == g);
    for (int s = 0; s < 3; ++s)
        num("f.s" + std::to_string(s), static_cast<int>(filter.scope) == s);

    // Only the rows on screen, with a margin for the one tick the scroll position is behind.
    int first = 0, last = std::min(count, 4);
    if (list) {
        const int at = h.get_i64 ? (int)h.get_i64(h.userdata, "@scroll_first:items", 0) : 0;
        first = std::clamp(at - 12, 0, count);
        last = std::min(count, at + 40);
    }
    for (int i = first; i < last; ++i) {
        const std::string n = std::to_string(i);
        text("row.name" + n, names.Of(rows[i].id));
        num("row.count" + n, rows[i].count);
        num("row.many" + n, rows[i].count > 1);
        num("row.here" + n, rows[i].carried);
    }
}

bool Reader::Action(const char* action, s64 a) {
    if (!action)
        return false;
    const std::string_view k = action;
    const Filter before = filter;
    if (k == "key") {
        if (a == 8) {
            if (filter.query.empty())
                return false;
            filter.query.pop_back();
        } else if (a == 0) {
            filter.query.clear();
        } else if ((a >= 'A' && a <= 'Z') || (a >= '0' && a <= '9') || a == ' ') {
            if (filter.query.size() >= 20 || (a == ' ' && filter.query.empty()))
                return false;
            filter.query += static_cast<char>(a);
        } else {
            return false;
        }
    } else if (k == "group" && a >= 0 && a < GroupCount) {
        filter.group = static_cast<int>(a);
        close_types = 20;
    } else if (k == "scope" && a >= 0 && a <= 2) {
        filter.scope = static_cast<Scope>(a);
    } else if (k == "sort") {
        filter.sort = static_cast<Sort>((static_cast<int>(filter.sort) + 1) % 3);
    } else {
        return false;
    }
    rows_dirty = true;
    if (before.query != filter.query || before.group != filter.group ||
        before.scope != filter.scope || before.sort != filter.sort)
        ++list_epoch; // back to the top of the list
    return true;
}
} // namespace dqb1
