// SPDX-License-Identifier: GPL-3.0-or-later
#include "dqb2_reader.h"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>

namespace dqb2 {
namespace {
using dsmod_sdk::Le16;
using dsmod_sdk::Le32;
using dsmod_sdk::Le64;

// main + G -> owner; owner + 0x60 -> player data; owner + 0x48 -> battle stats.
const std::string MapKey = "module:dqb2:map/";
constexpr u64 OwnerToBase = 0x60, OwnerToBattle = 0x48;
constexpr u64 PlayerBlock = 0x954B0; // x, y, z; +0x14 hp, +0x16 max hp, +0x1C hunger, +0x24 stamina
constexpr u64 LevelBlock = 0x95608; // experience (u32), then the level (u16)
constexpr u64 IslandAt = 0xA0, NameAt = 0xA5;
constexpr u64 MapsAt = 0x30A9E0;
constexpr u64 GearAt = 0xB8E0D4; // weapon; +4 hammer, +0x2C shield, +0x30 armour
constexpr u64 GratitudeAt = 0x7E5744, TimeAt = 0x7E57C8;
constexpr u64 AttackAt = 0x1010, DefenseAt = 0x1016;
constexpr u64 InventoryAt = 0xB88120; // the same in 1.7.0, 1.7.1a and 1.7.3
constexpr u64 BagAfterInventory = 0x5924;
constexpr float DayLength = 1200.0f;

// G was 0x13DC3F8 in 1.7.0 and 0x13E1F88 in 1.7.3, so a later build's is looked for around there
// first, then in the whole of main's writable data.
constexpr u64 NearBegin = 0x1370000, NearEnd = 0x1450000, WideBegin = 0xC00000;
constexpr u64 WidePad = 0x400000, Page = 0x1000;
constexpr int PagesPerSample = 24, RestSamples = 45;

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
        const bool carried = i < CarrySlots;
        if (!s.id || (f.scope == Scope::Carried && !carried) || (f.scope == Scope::Bag && carried))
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
            same->count += s.count;
        else
            rows.push_back({s.id, s.count, carried, i});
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

bool Reader::ReadSlots(const EdenDsmodHostApi& h, u64 at,
                       std::array<Slot, AllSlots>& out) const {
    std::array<u8, CarrySlots * 4> a;
    std::array<u8, BagSlots * 4> b;
    if (!Read(h, at + InventoryAt, a.data(), a.size()) ||
        !Read(h, at + InventoryAt + BagAfterInventory, b.data(), b.size()))
        return false;
    for (int i = 0; i < AllSlots; ++i) {
        const u8* p = i < CarrySlots ? &a[i * 4] : &b[(i - CarrySlots) * 4];
        out[i] = {Le16(p), Le16(p + 2)};
        if (out[i].id >= ItemCount || out[i].count > 9999)
            return false;
    }
    return true;
}

bool Reader::Validate(const EdenDsmodHostApi& h, u64 at, Live& out, bool acquiring) const {
    std::array<u8, 0x28> p;
    std::array<u8, 8> e, t;
    std::array<u8, 4> g;
    if (!Read(h, at + PlayerBlock, p.data(), p.size()))
        return false;
    Live v;
    v.x = LeF(&p[0]);
    v.y = LeF(&p[4]);
    v.z = LeF(&p[8]);
    v.hp = Le16(&p[0x14]);
    v.max_hp = Le16(&p[0x16]);
    v.hunger = Le16(&p[0x1C]);
    v.stamina = LeF(&p[0x24]);
    if (v.max_hp < 1 || v.max_hp > 2000 || v.hp > 2000 || v.hunger > 10000 ||
        !Sane(v.stamina, 0, 1000) || !Sane(v.x, -20000, 20000) || !Sane(v.y, -20000, 20000) ||
        !Sane(v.z, -20000, 20000))
        return false;
    // max_hp is the base maximum: a bonus can put hp above it, so that is no reason to refuse.
    if (acquiring && (v.hp < 1 || (v.x == 0 && v.y == 0 && v.z == 0)))
        return false;
    if (!Read(h, at + LevelBlock, e.data(), e.size()) || !Read(h, at + TimeAt, t.data(), 4) ||
        !Read(h, at + GratitudeAt, g.data(), g.size()))
        return false;
    v.exp = Le32(&e[0]);
    v.level = Le16(&e[4]);
    v.time = LeF(t.data());
    v.gratitude = static_cast<std::int32_t>(Le32(g.data()));
    if (v.exp > 99999999 || v.level > 99 || !Sane(v.time, 0, DayLength + 1) || v.gratitude < 0 ||
        v.gratitude > 99999999)
        return false;
    out = v;
    return true;
}

bool Reader::TrySlot(const EdenDsmodHostApi& h, u64 address) {
    u64 o{}, b{};
    Live v;
    std::array<Slot, AllSlots> s;
    if (!Read(h, address, &o, 8) || !Pointer(o) || !Read(h, o + OwnerToBase, &b, 8) ||
        !Pointer(b) || !Validate(h, b, v, true) || !ReadSlots(h, b, s))
        return false;
    slot_offset = address - h.main_base;
    owner = o;
    base = b;
    live = v;
    slots = s;
    ready = true;
    bad_samples = slot_timer = 0;
    rows_dirty = true;
    if (h.log) {
        char line[96];
        std::snprintf(line, sizeof line, "DQB2 companion: player data found at main+0x%llX",
                      (unsigned long long)slot_offset);
        h.log(h.userdata, EDEN_DSMOD_LOG_INFO, line);
    }
    return true;
}

void Reader::Locate(const EdenDsmodHostApi& h) {
    if (rest > 0) {
        --rest;
        return;
    }
    // Three quick looks near the known place for every look through all of main's data.
    const bool wide = pass % 4 == 3;
    const u64 begin = wide ? WideBegin : NearBegin;
    const u64 end = wide ? std::max<u64>(h.main_size, NearEnd) + WidePad : NearEnd;
    if (cursor < begin)
        cursor = begin;
    std::array<u8, Page> bytes;
    for (int n = 0; n < PagesPerSample && cursor < end; ++n, cursor += Page) {
        if (!Read(h, h.main_base + cursor, bytes.data(), Page))
            continue;
        for (u64 i = 0; i < Page; i += 8) {
            const u64 value = Le64(&bytes[i]);
            if (!Pointer(value) || value == last_tried)
                continue;
            last_tried = value;
            if (TrySlot(h, h.main_base + cursor + i))
                return;
        }
    }
    if (cursor >= end) {
        cursor = 0;
        last_tried = 0;
        rest = RestSamples;
        ++pass;
    }
}

void Reader::Lose() {
    ready = false;
    owner = base = 0;
    cursor = 0;
    rest = 0;
    last_tried = 0;
}

void Reader::ReadAttack(const EdenDsmodHostApi& h) {
    u64 q{};
    std::array<u8, 8> b;
    live.attack = live.defense = 0;
    if (!Read(h, owner + OwnerToBattle, &q, 8) || !Pointer(q) ||
        !Read(h, q + AttackAt, b.data(), b.size()))
        return;
    const u32 attack = Le16(&b[0]), defense = Le16(&b[DefenseAt - AttackAt]);
    if (attack >= 1 && attack <= 9999 && defense <= 9999) {
        live.attack = attack;
        live.defense = defense;
    }
}

void Reader::ReadBuilder(const EdenDsmodHostApi& h) {
    std::array<u8, 0x40> n;
    std::array<u8, 0x34> g;
    if (Read(h, base + IslandAt, n.data(), n.size())) {
        live.island = n[0];
        const char* name = reinterpret_cast<const char*>(&n[NameAt - IslandAt]);
        live.name.assign(name, strnlen(name, 30));
    }
    if (Read(h, base + GearAt, g.data(), g.size())) {
        const auto item = [&](int at) { return Le16(&g[at]) < ItemCount ? Le16(&g[at]) : u16{0}; };
        live.weapon = item(0);
        live.hammer = item(4);
        live.shield = item(0x2C);
        live.armour = item(0x30);
    }
}

void Reader::Sample(const EdenDsmodHostApi& h) {
    if (!ready) {
        Locate(h);
    } else {
        u64 o{}, b{};
        Live v;
        if (Read(h, h.main_base + slot_offset, &o, 8) && Pointer(o) &&
            Read(h, o + OwnerToBase, &b, 8) && Pointer(b) && Validate(h, b, v, false)) {
            owner = o;
            base = b;
            live = v;
            bad_samples = 0;
        } else if (++bad_samples > 90) {
            Lose();
        }
    }
    if (ready && bad_samples == 0) {
        ReadAttack(h);
        if (--slot_timer <= 0) {
            slot_timer = 10;
            std::array<Slot, AllSlots> got;
            if (ReadSlots(h, base, got) &&
                std::memcmp(got.data(), slots.data(), sizeof got) != 0) {
                slots = got;
                rows_dirty = true;
            }
        }
        ReadBuilder(h);
        if (names.Step(h, base))
            rows_dirty = true;
    }
    Publish(h);
}

void Reader::Publish(const EdenDsmodHostApi& h) {
    const auto num = [&](const char* k, s64 v) { h.publish_i64(h.userdata, k, v); };
    const auto text = [&](const char* k, const std::string& v) {
        h.publish_text(h.userdata, k, v.c_str());
    };
    num("dq.ready", ready);
    num("types.close", close_types > 0);
    if (close_types > 0)
        --close_types;
    if (!ready) {
        char line[96];
        std::snprintf(line, sizeof line, "Game version %02X%02X%02X%02X  -  look %d",
                      h.build_id[0], h.build_id[1], h.build_id[2], h.build_id[3], pass + 1);
        text("dq.diag", line);
        return;
    }
    num("you.hp", live.hp);
    num("you.maxhp", std::max(live.max_hp, live.hp));
    num("you.hplow", live.hp * 4 <= live.max_hp);
    num("you.hunger", (live.hunger + 99) / 100); // the game rounds up
    num("you.hungry", live.hunger <= 2500);
    num("you.exp", live.exp);
    num("you.stats", live.attack != 0);
    num("you.attack", live.attack);
    num("you.defense", live.defense);
    text("you.name", live.name.empty() ? "Builder" : live.name);
    num("you.levelled", live.level != 0);
    num("you.level", live.level);
    text("gear.weapon", live.weapon ? names.Of(live.weapon) : "Nothing");
    text("gear.hammer", live.hammer ? names.Of(live.hammer) : "Nothing");
    text("gear.shield", live.shield ? names.Of(live.shield) : "Nothing");
    text("gear.armour", live.armour ? names.Of(live.armour) : "Nothing");
    num("isle.hearts", live.gratitude);
    num("isle.day", static_cast<s64>(live.time / DayLength * 100));
    num("isle.sun", static_cast<s64>(live.time / DayLength * 1000)); // marker position, thousandths
    num("isle.x", std::lround(live.x));
    num("isle.y", std::lround(live.y));
    num("isle.z", std::lround(live.z));

    int carried = 0, bagged = 0;
    s64 pieces = 0;
    for (int i = 0; i < AllSlots; ++i) {
        if (!slots[i].id)
            continue;
        (i < CarrySlots ? carried : bagged)++;
        pieces += slots[i].count;
    }
    num("carry.used", carried);
    num("bag.used", bagged);
    num("bag.free", BagSlots - bagged);
    num("bag.pieces", pieces);
    num("bag.full", bagged >= BagSlots - 20);

    const char* page = h.get_text ? h.get_text(h.userdata, "__page") : nullptr;
    PublishBag(h, page ? page : "bag");
    if (page && std::strcmp(page, "map") == 0)
        UpdateMap(h);
    PublishMap(h);
}

// Where each island's map is kept, by the game's own island number. The rest have no map.
static int IndexOf(u32 island) {
    switch (island) {
    case 1: case 2: case 3: case 4: case 5: return static_cast<int>(island) - 1;
    case 9: return 7;   // Angler's Isle
    case 10: return 8;  // Skelkatraz
    case 12: return 10; // Buildertopia Alpha, Beta, Gamma
    case 13: return 11;
    case 16: return 13;
    case 14: return 12; // Blossom Bay
    default: return -1;
    }
}

bool Reader::SeenHere(const EdenDsmodHostApi& h, int index) const {
    const int x = static_cast<int>(std::floor(live.x / 8)) + MapSide / 2;
    const int y = static_cast<int>(std::floor(live.z / 8)) + MapSide / 2;
    std::array<u8, 2> t;
    return index >= 0 && x >= 0 && y >= 0 && x < MapSide && y < MapSide &&
           Read(h, base + MapsAt + index * MapStride + (y * MapSide + x) * 2, t.data(), 2) &&
           Decode(Le16(t.data())).seen;
}

// The map you are on. The game uncovers it around you, so the square you stand on is always seen:
// that is the check, and the way to find the map should the island number ever be out of date.
int Reader::MapIndex(const EdenDsmodHostApi& h) const {
    const int named = IndexOf(live.island);
    if (SeenHere(h, named))
        return named;
    int found = -1;
    for (int i = 0; i < MapIslands; ++i) {
        if (!SeenHere(h, i))
            continue;
        if (found >= 0)
            return -1;
        found = i;
    }
    return found;
}

bool Reader::ReadMap(const EdenDsmodHostApi& h, int index, Tiles& out) const {
    std::vector<u8> bytes(MapBytes);
    if (index < 0 || !Read(h, base + MapsAt + index * MapStride, bytes.data(), MapBytes))
        return false;
    for (int i = 0; i < MapSquares; ++i)
        out[i] = Le16(&bytes[i * 2]);
    return LooksLikeMap(out);
}

void Reader::UpdateMap(const EdenDsmodHostApi& h) {
    if (--map_timer > 0)
        return;
    map_timer = 30;
    Tiles now;
    map_ok = ReadMap(h, MapIndex(h), now);
    if (!map_ok)
        return;
    const u64 hash = dsmod_sdk::Fnv1a64(reinterpret_cast<const u8*>(now.data()), MapBytes);
    if (hash == map_hash || map_next.number != map_shown.number) // one picture at a time
        return;
    map_hash = hash;
    const std::scoped_lock lock(map_lock);
    map_tiles = now;
    map_next = {++map_count, FitView(now)};
    map_wait = 0;
}

void Reader::PublishMap(const EdenDsmodHostApi& h) {
    if (map_next.number != map_shown.number) {
        int drawn;
        {
            const std::scoped_lock lock(map_lock);
            drawn = map_drawn;
        }
        // Drawn, then a moment for the app to take the picture in. Never asked for: try again.
        if (drawn == map_next.number ? ++map_settle > 12 : (map_settle = 0, false))
            map_shown = map_next;
        else if (++map_wait > 1200)
            map_hash = 0, map_next = map_shown;
    }
    const auto num = [&](const char* k, s64 v) { h.publish_i64(h.userdata, k, v); };
    const auto key = [&](const char* k, const Sheet& s) {
        h.publish_text(h.userdata, k, s.number ? (MapKey + std::to_string(s.number)).c_str() : "");
    };
    num("map.on", map_ok);
    num("map.off", !map_ok);
    key("map.next", map_next);
    key("map.src", map_shown);
    if (!map_ok)
        return;
    // The map page's world is a 1000 x 1000 square, up is larger; the picture fills it.
    const MapView& v = map_shown.number ? map_shown.view : map_next.view;
    const double k = 1000.0 / v.side;
    const double x = (MapSide / 2 + live.x / 8 - v.x) * k, y = 1000 - (MapSide / 2 + live.z / 8 - v.y) * k;
    const double half = std::min(500.0, 14 * k); // 28 squares of the map from top to bottom
    const auto mid = [&](double p) { // moves in steps of two squares, so the page is not redrawn all the time
        return std::clamp(std::round(p / (2 * k)) * 2 * k, half, 1000 - half);
    };
    h.publish_f64(h.userdata, "map.me_x", x);
    h.publish_f64(h.userdata, "map.me_y", y);
    num("map.x0", std::lround(mid(x) - half));
    num("map.x1", std::lround(mid(x) + half));
    num("map.y0", std::lround(mid(y) - half));
    num("map.y1", std::lround(mid(y) + half));
}

bool Reader::LoadMap(const std::string& key, Picture& out) {
    if (!key.starts_with(MapKey))
        return false;
    Tiles t;
    Sheet s;
    {
        const std::scoped_lock lock(map_lock);
        t = map_tiles;
        s = map_next;
    }
    if (!s.number)
        return false;
    out = PaintMap(t, s.view);
    const std::scoped_lock lock(map_lock);
    map_drawn = std::max(map_drawn, s.number);
    return true;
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
    static constexpr const char* SortNames[]{"Bag order", "A to Z", "Most first"};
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
} // namespace dqb2
