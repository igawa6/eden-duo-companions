// SPDX-License-Identifier: GPL-3.0-or-later
#include "dqmdp_reader.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstring>

namespace dqmdp {
namespace {
constexpr u64 kClassList = 0x9CD5E28; ///< from main's base
constexpr u64 kCoreClass = 14710, kBookClass = 16899;

template <class T> T Get(const Game& g, u64 at, T otherwise = {}) {
    T v{};
    return at >= 0x1000 && g.read(at, &v, sizeof v) ? v : otherwise;
}
/// Follows object fields; 0 if a link is missing.
template <class... Offsets> u64 Follow(const Game& g, u64 at, Offsets... offsets) {
    for (const u64 o : {static_cast<u64>(offsets)...})
        if (!at || !(at = Get<u64>(g, at + o)))
            return 0;
    return at;
}
bool Named(const Game& g, u64 text, const char* want) {
    char have[32]{};
    const std::size_t n = std::strlen(want) + 1;
    return n <= sizeof have && text >= 0x1000 && g.read(text, have, n) && std::memcmp(have, want, n) == 0;
}
/// The single object a class keeps in its first static field.
u64 Single(const Game& g, u64 list, u64 index, const char* space, const char* name) {
    const u64 cls = Get<u64>(g, list + 8 * index);
    if (!cls || !Named(g, Get<u64>(g, cls + 0x10), name) || !Named(g, Get<u64>(g, cls + 0x18), space))
        return 0;
    const u64 object = Follow(g, cls, 0xb8, 0);
    return object && Get<u64>(g, object) == cls ? object : 0;
}
struct Entry {
    u64 key, value;
};
std::vector<Entry> Entries(const Game& g, u64 dictionary) {
    const u64 data = Follow(g, dictionary, 0x18);
    const int used = dictionary ? Get<int>(g, dictionary + 0x20) : 0;
    std::vector<Entry> out;
    if (!data || used <= 0 || used > 4096)
        return out;
    struct Raw {
        int hash, next;
        u64 key, value;
    };
    std::vector<Raw> raw(static_cast<std::size_t>(used));
    if (!g.read(data + 0x20, raw.data(), raw.size() * sizeof(Raw)))
        return out;
    for (const Raw& r : raw)
        if (r.hash >= 0) // a freed entry has -1
            out.push_back({r.key, r.value});
    return out;
}
std::vector<u64> Items(const Game& g, u64 array, u64 most) {
    const u64 n = array ? Get<u64>(g, array + 0x18) : 0;
    std::vector<u64> out;
    if (!n || n > most)
        return out;
    out.resize(n);
    if (!g.read(array + 0x20, out.data(), 8 * n))
        out.clear();
    return out;
}
/// A game text as UTF-8, without <tags>.
std::string Text(const Game& g, u64 object, int most = 80) {
    const int n = object ? Get<int>(g, object + 0x10) : 0;
    if (n <= 0 || n > most)
        return {};
    std::u16string raw(static_cast<std::size_t>(n), u'\0');
    if (!g.read(object + 0x14, raw.data(), raw.size() * 2))
        return {};
    std::string out;
    bool tag = false;
    for (std::size_t i = 0; i < raw.size(); ++i) {
        u32 c = raw[i];
        if (c == '<')
            tag = true;
        if (!tag) {
            if (c >= 0xd800 && c < 0xdc00 && i + 1 < raw.size())
                c = 0x10000 + ((c - 0xd800) << 10) + (static_cast<u32>(raw[++i]) - 0xdc00);
            if (c < 0x80) {
                out += static_cast<char>(c < 0x20 ? ' ' : c);
            } else {
                const int more = c < 0x800 ? 1 : c < 0x10000 ? 2 : 3;
                out += static_cast<char>((0xff00 >> (more + 1) & 0xff) | c >> (6 * more));
                for (int b = more - 1; b >= 0; --b)
                    out += static_cast<char>(0x80 | (c >> (6 * b) & 0x3f));
            }
        }
        if (c == '>')
            tag = false;
    }
    return out;
}
/// The game stores its numbers next to a random key, xored with it.
int Number(const Game& g, u64 object) {
    std::array<int, 2> v{};
    return object && g.read(object + 0x10, v.data(), sizeof v) ? v[0] ^ v[1] : -1;
}
u64 MapImage(const Game& g) {
    return Follow(g, g.core, 0x70, 0x40, 0x20);
}
} // namespace

std::optional<Game> FindGame(const MemRead& read, u64 main_base, std::string* why) {
    Game g{read, 0, 0};
    const u64 list = Get<u64>(g, main_base + kClassList);
    const auto fail = [&](const char* reason) {
        if (why)
            *why = reason;
        return std::nullopt;
    };
    if (!list)
        return fail("the game has not started its scripts yet");
    g.core = Single(g, list, kCoreClass, "Scene.Field", "Core");
    if (!g.core || !Get<u64>(g, g.core + 0x10)) // the engine's half is gone once the field closes
        return fail("no field is open");
    g.book = Single(g, list, kBookClass, "SaveData", "BookOfAdventure");
    if (!g.book)
        return fail("no save is open");
    return g;
}

std::optional<Place> ReadPlace(const Game& g) {
    const u64 player = Follow(g, g.book, 0x28), env = Follow(g, player, 0x28);
    std::array<float, 4> pose{};
    std::array<int, 3> where{};
    if (!env || !g.read(player + 0x10, pose.data(), sizeof pose) || !g.read(env + 0x10, where.data(), sizeof where))
        return std::nullopt;
    for (const float v : pose)
        if (!std::isfinite(v) || std::abs(v) > 20000.f)
            return std::nullopt;
    if (where[0] < 0 || where[0] > 9999 || where[2] < 0 || where[2] > 3)
        return std::nullopt;
    return Place{where[0], where[2], pose[0], pose[2], pose[3]};
}

int ReadFloor(const Game& g) {
    const u64 image = MapImage(g);
    for (const u64 at : {0xb8u, 0xb4u})
        if (const int floor = image ? Get<int>(g, image + at) : 0; floor > 0 && floor <= 8)
            return floor;
    return 0;
}

void ReadExplored(const Game& g, const Map& map, PictureKey& key) {
    key.columns = key.rows = key.wide = key.high = 0;
    key.seen.reset();
    if (!map.fog)
        return;
    key.seen.emplace(); // unexplored until the grid says otherwise
    const auto areas = Entries(g, Follow(g, g.book, 0x70, 0x10));
    const auto area = std::find_if(areas.begin(), areas.end(), [&](const Entry& e) { return static_cast<int>(e.key) == map.id; });
    if (area == areas.end())
        return;
    const auto floors = Entries(g, area->value);
    auto floor = std::find_if(floors.begin(), floors.end(), [&](const Entry& e) { return static_cast<int>(e.key) == key.floor; });
    if (floor == floors.end() && floors.size() == 1)
        floor = floors.begin();
    if (floor == floors.end())
        return;
    const int columns = Get<int>(g, floor->value + 0x10), rows = Get<int>(g, floor->value + 0x14);
    const u64 outer = Follow(g, floor->value, 0x18), first = Follow(g, outer, 0x10);
    const int wide = outer ? Get<int>(g, outer + 0x18) : 0;
    if (!first || columns < 0 || columns > 999 || rows < 0 || rows > 999 || wide <= 0 || wide > 999)
        return;
    const auto lists = Items(g, first, 1024);
    if (lists.size() < static_cast<std::size_t>(wide))
        return;
    const int high = Get<int>(g, lists[0] + 0x18);
    if (high <= 0 || high > 999 || wide * high > 24000)
        return;
    std::vector<bool> seen(static_cast<std::size_t>(wide * high));
    std::vector<u8> column(static_cast<std::size_t>(high));
    for (int c = 0; c < wide; ++c) {
        const u64 list = lists[static_cast<std::size_t>(c)], bits = Follow(g, list, 0x10);
        if (!bits || Get<int>(g, list + 0x18) != high || !g.read(bits + 0x20, column.data(), column.size()))
            return;
        for (int r = 0; r < high; ++r)
            seen[static_cast<std::size_t>(c * high + r)] = column[static_cast<std::size_t>(r)] != 0;
    }
    key.columns = columns;
    key.rows = rows;
    key.wide = wide;
    key.high = high;
    key.seen = std::move(seen);
}

Hidden ReadHidden(const Game& g, const Map& map) {
    Hidden h{std::vector<bool>(static_cast<std::size_t>(map.parts)), std::vector<bool>(static_cast<std::size_t>(map.points))};
    const u64 image = MapImage(g);
    if (!image || Get<int>(g, image + 0x80, -1) != map.id) { // still another area's map: show nothing the story might hide
        for (int i = 0; i < map.parts; ++i)
            h.parts[static_cast<std::size_t>(i)] = kPartTable[map.part + i].name >= 0;
        h.points.assign(h.points.size(), true);
        return h;
    }
    for (const Entry& e : Entries(g, Follow(g, image, 0x60))) {
        if (!e.value || Get<u8>(g, e.value + 0x11, 1))
            continue;
        const std::string name = Text(g, e.key);
        for (int i = 0; i < map.parts; ++i)
            if (const int n = kPartTable[map.part + i].name; n >= 0 && name == kNameTable[n])
                h.parts[static_cast<std::size_t>(i)] = true;
        for (int i = 0; i < map.points; ++i)
            if (name == kNameTable[kPointTable[map.point + i].name])
                h.points[static_cast<std::size_t>(i)] = true;
    }
    return h;
}

std::string ReadAreaName(const Game& g) {
    return Text(g, Follow(g, g.core, 0x70, 0x20, 0x28, 0xd0));
}

std::optional<int> ReadSeasonSeconds(const Game& g) {
    const u64 timer = Follow(g, g.core, 0x88);
    const float left = timer ? Get<float>(g, timer + 0x14) : 0.f;
    if (!timer || Get<int>(g, timer + 0x28, 1) != 0 || !(left >= 0.f && left < 6000.f)) // +0x28: why the clock stands still
        return std::nullopt;
    return static_cast<int>(std::ceil(left));
}

std::vector<Pin2> ReadStoryPins(const Game& g) {
    std::vector<Pin2> out;
    for (const u64 pin : Items(g, Follow(g, MapImage(g), 0x18), 16)) {
        const u64 object = Follow(g, pin, 0x10); // the engine's half of the pin, its first component is the transform
        if (!object || Get<u8>(g, object + 0x56) != 1) // switched on; the next byte is 0 while another screen covers the map
            continue;
        const u64 transform = Follow(g, object, 0x30, 8), nodes = Follow(g, transform, 0x38, 0x18);
        const int index = transform ? Get<int>(g, transform + 0x40, -1) : -1;
        std::array<float, 2> at{};
        if (!nodes || index < 0 || index > 1000000 || !g.read(nodes + 48 * static_cast<u64>(index), at.data(), sizeof at))
            continue;
        if (std::isfinite(at[0]) && std::isfinite(at[1]) && std::abs(at[0]) < 20000.f && std::abs(at[1]) < 20000.f && out.size() < 4)
            out.push_back({at[0], at[1]});
    }
    return out;
}

std::vector<Monster> ReadParty(const Game& g) {
    std::vector<Monster> out;
    const auto sides = Items(g, Follow(g, g.core, 0x30, 0x10), 4); // party, reserve
    if (sides.empty())
        return out;
    struct Slot {
        std::string name, level;
        int hp_max, mp_max;
        bool used;
    };
    std::vector<Slot> panel;
    for (const u64 s : Items(g, Follow(g, g.core, 0x70, 0x38, 0x18), 8))
        panel.push_back({Text(g, Follow(g, s, 0x30, 0xd0)), Text(g, Follow(g, s, 0x38, 0xd0)), Get<int>(g, Follow(g, s, 0x40, 0x28) + 0x14, -1),
                         Get<int>(g, Follow(g, s, 0x48, 0x28) + 0x14, -1), false});
    for (const u64 body : Items(g, sides[0], 8)) {
        if (!body)
            continue; // a large monster takes several places
        Monster m;
        m.name = Text(g, Follow(g, body, 0x30));
        m.hp = Number(g, Follow(g, body, 0x38));
        m.mp = Number(g, Follow(g, body, 0x40));
        const auto basic = Items(g, Follow(g, body, 0x28, 0x18), 64);
        m.hp_max = basic.size() > 1 ? Number(g, basic[0]) : -1;
        m.mp_max = basic.size() > 1 ? Number(g, basic[1]) : -1;
        const auto s = std::find_if(panel.begin(), panel.end(), [&](const Slot& p) { return !p.used && p.name == m.name; });
        if (s != panel.end()) { // the panel knows the level, and the most with equipment
            s->used = true;
            if (!s->level.empty() && s->level.size() <= 3 && std::all_of(s->level.begin(), s->level.end(), [](char c) { return c >= '0' && c <= '9'; }))
                m.level = std::stoi(s->level);
            if (s->hp_max >= m.hp && s->mp_max >= m.mp) {
                m.hp_max = s->hp_max;
                m.mp_max = s->mp_max;
            }
        }
        const auto sane = [](int v, int most) { return v >= 0 && v <= 99999 && most >= 0 && most <= 99999; };
        if (!m.name.empty() && sane(m.hp, m.hp_max) && sane(m.mp, m.mp_max) && out.size() < 4)
            out.push_back(std::move(m));
    }
    return out;
}

Arrow SteadyArrow(const std::optional<Arrow>& last, const Arrow& now) {
    if (!last)
        return now;
    const double turned = std::abs(std::remainder(now.heading - last->heading, 360.0));
    const bool moved = std::hypot(now.x - last->x, now.y - last->y) >= 2.0 || turned >= 4.0;
    return moved && now.at_ms - last->at_ms >= 250 ? now : *last;
}
} // namespace dqmdp
