// SPDX-License-Identifier: GPL-3.0-or-later
#include "dqmww_reader.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstring>

namespace dqmww {
namespace {
constexpr u64 kNames = 0x97d5938, kInstance = 0xa7ff870, kAreas = 0xa802ba8, kSave = 0xa800150; ///< from main
constexpr int kAreaRows = 99;
constexpr u32 kAstc6 = 0x33; ///< Unreal's number for ASTC 6 x 6

template <class T> T Get(const Game& g, u64 at, T otherwise = {}) {
    T v{};
    return at > 0xffff && g.read(at, &v, sizeof v) ? v : otherwise;
}
/// Reads the pointer at `at`, then the one at each further offset; 0 as soon as one is missing.
template <class... Offsets> u64 Follow(const Game& g, u64 at, Offsets... more) {
    u64 p = Get<u64>(g, at);
    ((p = p ? Get<u64>(g, p + static_cast<u64>(more)) : 0), ...);
    return p;
}
/// The items of an Unreal array of pointers, or nothing if it is longer than it can be.
std::vector<u64> Items(const Game& g, u64 at, int most) {
    const int n = Get<int>(g, at + 8);
    const u64 data = Get<u64>(g, at);
    if (n <= 0 || n > most || !data)
        return {};
    std::vector<u64> v(static_cast<std::size_t>(n));
    return g.read(data, v.data(), v.size() * 8) ? v : std::vector<u64>{};
}
std::string Name(const Game& g, u64 object) {
    const u32 id = object ? Get<u32>(g, object + 0x18) : 0;
    const u64 block = id ? Get<u64>(g, g.main + kNames + u64{id >> 16} * 8) : 0;
    const u64 at = block ? block + u64{id & 0xffff} * 2 : 0;
    const u32 head = at ? Get<std::uint16_t>(g, at) : 0, n = head >> 6;
    if (!n || n > 200 || head & 1)
        return {};
    std::string s(n, '\0');
    return g.read(at + 2, s.data(), n) ? s : std::string{};
}
std::string Class(const Game& g, u64 object) {
    return object ? Name(g, Get<u64>(g, object + 0x10)) : std::string{};
}
std::string Utf8(const std::u16string& t) {
    std::string s;
    for (std::size_t i = 0; i < t.size(); ++i) {
        u32 c = t[i];
        if (c >= 0xd800 && c < 0xdc00 && i + 1 < t.size() && t[i + 1] >= 0xdc00 && t[i + 1] < 0xe000)
            c = 0x10000 + ((c - 0xd800) << 10) + (t[++i] - 0xdc00u);
        const auto put = [&s](u32 v) { s += static_cast<char>(v); };
        if (c < 0x80) {
            put(c);
        } else if (c < 0x800) {
            put(0xc0 | c >> 6), put(0x80 | (c & 0x3f));
        } else if (c < 0x10000) {
            put(0xe0 | c >> 12), put(0x80 | (c >> 6 & 0x3f)), put(0x80 | (c & 0x3f));
        } else {
            put(0xf0 | c >> 18), put(0x80 | (c >> 12 & 0x3f)), put(0x80 | (c >> 6 & 0x3f)), put(0x80 | (c & 0x3f));
        }
    }
    return s;
}
/// An Unreal string: pointer, length with the closing zero.
std::string Text(const Game& g, u64 at) {
    const u64 data = Get<u64>(g, at);
    const int n = Get<int>(g, at + 8);
    if (!data || n < 2 || n > 256)
        return {};
    std::u16string t(static_cast<std::size_t>(n - 1), u'\0');
    return g.read(data, t.data(), t.size() * 2) ? Utf8(t) : std::string{};
}
/// The C++ library's string: up to 22 characters are kept inside it.
std::string ShortText(const Game& g, u64 at, std::size_t most) {
    std::array<u8, 24> b{};
    if (!g.read(at, b.data(), b.size()))
        return {};
    if (!(b[0] & 1))
        return {reinterpret_cast<const char*>(b.data()) + 1, std::min<std::size_t>(b[0] / 2, 22)};
    u64 n = 0, data = 0;
    std::memcpy(&n, b.data() + 8, 8);
    std::memcpy(&data, b.data() + 16, 8);
    if (n > most)
        return {};
    std::string s(static_cast<std::size_t>(n), '\0');
    return g.read(data, s.data(), s.size()) ? s : std::string{};
}
/// The entry with this key in a std::map, or 0.
template <class K> u64 Find(const Game& g, u64 map, K key) {
    u64 n = Get<u64>(g, map + 8);
    for (int depth = 0; n && depth < 64; ++depth) {
        const auto k = Get<K>(g, n + 0x20);
        if (k == key)
            return n;
        n = Get<u64>(g, n + (key < k ? 0u : 8u));
    }
    return 0;
}
/// Where a texture's pixels lie. Peanuts Native keeps its own record: size and address. Under Eden Duo the record is the console graphics
/// driver's: size and graphics address, and the memory pool that says where the program itself sees those bytes.
void ReadPixels(const Game& g, u64 record, Texture& t) {
    t.bytes = Get<u64>(g, record + 0x38);
    t.pixels = Get<u64>(g, record + 0x60);
    if (t.bytes)
        return;
    t.bytes = t.pixels >> 16;
    t.pixels = 0;
    const u64 at = Get<u64>(g, record + 0x68), pool = Get<u64>(g, record + 0x18);
    std::array<u64, 4> p{}; // first and last graphics address, address, size
    if (pool && g.read(pool + 0x20, p.data(), sizeof p) && p[2] && at >= p[0] && at < p[1] && t.bytes <= p[1] - at)
        t.pixels = p[2] + (at - p[0]);
}
std::optional<Texture> ReadTexture(const Game& g, u64 object) {
    Texture t;
    t.object = object;
    const u64 data = object ? Get<u64>(g, object + 0x148) : 0, record = object ? Follow(g, object + 0x118, 0x10, 0x68) : 0;
    if (!data || !record || (Get<u32>(g, data + 12) & 0xff) != kAstc6)
        return std::nullopt;
    t.width = Get<u32>(g, data);
    t.height = Get<u32>(g, data + 4);
    ReadPixels(g, record, t);
    if (!t.width || !t.height || t.width > 4096 || t.height > 4096 || !t.pixels || !BlockHeight((t.width + 5) / 6, (t.height + 5) / 6, t.bytes))
        return std::nullopt;
    t.name = Name(g, object);
    return t.name.empty() ? std::nullopt : std::optional(std::move(t));
}
} // namespace

Live FindField(const Game& g, std::string* why) {
    const auto say = [why](const char* t) {
        if (why)
            *why = t;
        return Live{};
    };
    const u64 instance = Get<u64>(g, g.main + kInstance);
    if (!instance)
        return say("the game is still starting");
    if (Class(g, instance) != "AppGameInstance")
        return say("the game's main object cannot be read");
    const u64 world = Follow(g, instance + 0x30, 0x2c0);
    if (!world)
        return say("no world is open");
    if (Get<int>(g, world + 0x1f8) > 256)
        return say("the list of levels cannot be read");
    Live live{Where::Away, 0};
    for (const u64 level : Items(g, world + 0x1f0, 256)) {
        const u64 script = level ? Get<u64>(g, level + 0xf0) : 0;
        const std::string cls = Class(g, script);
        if (cls == "L_MainMenu_C")
            live.where = Where::Title;
        if (cls != "L_Field_C")
            continue;
        const u64 field = Get<u64>(g, script + 0x2c8);
        if (Class(g, field) == "LevelFieldData")
            return {Where::Field, field};
    }
    return live;
}

std::optional<Place> ReadPlace(const Game& g, u64 field) {
    Place p;
    const u64 root = Follow(g, field + 0xc8, 0x1b8);
    std::array<double, 6> pose{}; // where, then pitch, yaw, roll
    if (!root || !g.read(root + 0x140, pose.data(), sizeof pose))
        return std::nullopt;
    for (const double v : pose)
        if (!std::isfinite(v) || std::abs(v) > 1e7)
            return std::nullopt;
    p.x = pose[0];
    p.y = pose[1];
    p.facing = std::fmod(std::fmod(pose[4] + 90.0, 360.0) + 360.0, 360.0);
    p.widget = Follow(g, field + 0x110, 0x28, 0xd8, 0x358, 0x378);
    if (!p.widget || Get<u8>(g, p.widget + 0x6bc) != 1)
        return std::nullopt;
    p.row = Get<int>(g, p.widget + 0x6b8, -1);
    p.map = Class(g, p.widget); // W_<area>_C
    if (p.row < 0 || p.row >= kAreaRows || p.map.size() < 5 || !p.map.starts_with("W_") || !p.map.ends_with("_C"))
        return std::nullopt;
    p.map = p.map.substr(2, p.map.size() - 4);
    return p;
}

std::optional<Area> ReadArea(const Game& g, const Place& place) {
    Area a;
    const u64 list = Get<u64>(g, place.widget + 0x498);
    const int n = list ? Get<int>(g, list + 0x38) : 0;
    const u64 rows = list ? Get<u64>(g, list + 0x30) : 0;
    for (int i = 0; i < std::min(n, 400) && a.size <= 0; ++i) {
        const u64 r = rows + 0x38 * static_cast<u64>(i);
        if (Text(g, r) != place.map)
            continue;
        a.x = Get<double>(g, r + 0x10);
        a.y = Get<double>(g, r + 0x18);
        a.size = Get<int>(g, r + 0x28);
    }
    if (!(a.size > 0) || !std::isfinite(a.x) || !std::isfinite(a.y))
        return std::nullopt;
    a.fog = true; // better hide too much than too little
    float brush = 2500.f;
    const u64 table = Get<u64>(g, g.main + kAreas);
    for (int i = 0; table && i < kAreaRows; ++i) {
        const u64 r = table + 0x148 * static_cast<u64>(i);
        if (Text(g, r + 0x68) != place.map)
            continue;
        a.fog = Get<u8>(g, r + 0x4c, 1) != 0;
        brush = Get<float>(g, r + 0x48, brush);
        break;
    }
    a.reach = std::isfinite(brush) ? std::clamp(brush, 0.f, 20000.f) / static_cast<float>(a.size) * kCells : 0.f;
    return a;
}

Cells ReadExplored(const Game& g, int row) {
    constexpr std::size_t size = kCells * kCells;
    Cells cells(size);
    const u64 save = Follow(g, g.main + kInstance, 0x5c8), entry = save ? Find<int>(g, save + 0x798, row) : 0;
    const std::string t = entry ? ShortText(g, entry + 0x28, size) : std::string{};
    if (t.size() == size)
        for (std::size_t i = 0; i < size; ++i)
            cells[i] = t[i] == '1';
    return cells;
}

std::optional<Texture> ReadPicture(const Game& g, const Place& place) {
    const u64 material = Follow(g, place.widget + 0x3a8, 0x1a8);
    const int n = material ? Get<int>(g, material + 0x1d0) : 0;
    const u64 values = material ? Get<u64>(g, material + 0x1c8) : 0;
    for (int i = 0; values && i < std::min(n, 16); ++i) // the material's pictures: the area, and the game's own fog
        if (auto t = ReadTexture(g, Get<u64>(g, values + 0x28 * static_cast<u64>(i) + 0x10)); t && t->width >= 256)
            return t;
    return std::nullopt;
}

std::optional<std::vector<u8>> CopyPixels(const Game& g, const Texture& t) {
    if (t.bytes > 32u << 20 || ReadTexture(g, t.object) != t)
        return std::nullopt;
    std::vector<u8> px(static_cast<std::size_t>(t.bytes));
    if (!g.read(t.pixels, px.data(), px.size()) || ReadTexture(g, t.object) != t)
        return std::nullopt;
    return px;
}

std::vector<Pin> ReadPins(const Game& g, const Place& place) {
    std::vector<Pin> pins;
    for (const u64 w : Items(g, place.widget + 0x4a0, 400)) {
        if (!w)
            continue;
        Pin p;
        p.kind = Get<int>(g, w + 0x388, -1);
        p.x = Get<double>(g, w + 0x390);
        p.y = Get<double>(g, w + 0x398);
        const auto picture = ReadTexture(g, Follow(g, w + 0x370, 0x1a8));
        if (p.kind < 0 || !picture || !std::isfinite(p.x) || !std::isfinite(p.y) || (p.x == 0 && p.y == 0))
            continue;
        p.picture = *picture;
        pins.push_back(std::move(p));
    }
    return pins;
}

std::string ReadAreaName(const Game& g, u64 field) {
    const u64 text = Follow(g, field + 0x110, 0x28, 0xd8, 0x380, 0x360, 0x188);
    return text ? Text(g, text + 0x20) : std::string{};
}

Party ReadParty(const Game& g) {
    Party party;
    const u64 team = Follow(g, g.main + kSave, 0x188);
    std::array<u64, 8> places{};
    if (!team || !g.read(team + 0x18, places.data(), sizeof places))
        return party;
    for (std::size_t i = 0; i < places.size(); ++i) {
        const u64 entry = places[i] ? Find<u64>(g, team, places[i]) : 0, body = entry ? Get<u64>(g, entry + 0x28) : 0;
        if (!body)
            continue;
        const auto number = [&](u64 at) { // two halves that are XORed
            const auto v = Get<std::array<u32, 2>>(g, body + at);
            return static_cast<int>(v[0] ^ v[1]);
        };
        Monster m{ShortText(g, body + 0x78, 64), Get<int>(g, body + 0x64, -1) + 1, number(0x40), number(8), number(0x48), number(0x10)};
        const auto sane = [](int v, int most) { return v >= 0 && v <= 99999 && most >= 0 && most <= 99999; };
        if (!m.name.empty() && m.level > 0 && m.level < 1000 && sane(m.hp, m.hp_max) && sane(m.mp, m.mp_max))
            (i < 4 ? party.front : party.reserve).push_back(std::move(m));
    }
    return party;
}

Arrow SteadyArrow(const std::optional<Arrow>& last, const Arrow& now) {
    if (!last)
        return now;
    const double turned = std::abs(std::remainder(now.heading - last->heading, 360.0));
    const bool moved = std::hypot(now.x - last->x, now.y - last->y) >= 1.0 || turned >= 4.0;
    return moved && now.at_ms - last->at_ms >= 250 ? now : *last;
}
} // namespace dqmww
