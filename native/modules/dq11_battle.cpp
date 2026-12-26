// See dq11_battle.h.
#include "dq11_battle.h"

#include <algorithm>
#include <cmath>
#include <cstring>

#include "dq11_party.h"

namespace dq11 {
namespace {
constexpr int MaxActors = 20000, MaxFighters = 32, MaxStatuses = 200, MaxKinds = 4096;
constexpr u8 MonsterSide = 2;

bool Ptr(const MemRead& read, u64 at, u64* out) {
    return read(at, out, 8) && *out > 0x1000000 && *out < (UINT64_C(1) << 48) && *out % 8 == 0;
}
struct Array {
    u64 data;
    std::int32_t count, room;
};
/// A list's elements; false if it does not make sense.
template <class T> bool List(const MemRead& read, u64 at, int most, std::vector<T>* out) {
    Array a{};
    out->clear();
    if (!read(at, &a, sizeof a) || a.count < 0 || a.count > a.room || a.count > most) return false;
    if (a.count == 0) return true;
    out->resize(static_cast<std::size_t>(a.count));
    return a.data > 0x1000000 && a.data < (UINT64_C(1) << 48) && read(a.data, out->data(), out->size() * sizeof(T));
}
struct Weak {
    std::int32_t index, serial;
};
/// The object a weak pointer stands for, 0: none, or it is gone.
u64 Object(const MemRead& read, u64 objects, Weak w) {
    struct {
        u64 object;
        std::int32_t flags, cluster, serial, unused;
    } item{};
    static_assert(sizeof item == 24);
    if (w.index <= 0 || w.index > 5000000 || w.serial == 0) return 0;
    if (!read(objects + 24 * static_cast<u64>(w.index), &item, sizeof item) || item.serial != w.serial || item.object % 8 || item.object < 0x1000000) return 0;
    return item.object;
}
std::string Full(const MemRead& read, u64 main_base, std::map<std::uint32_t, std::string>& names, GameName n) {
    auto it = names.find(n.name);
    if (it == names.end()) it = names.emplace(n.name, NameOf(read, main_base, n.name).value_or("")).first;
    return n.number ? it->second + "_" + std::to_string(n.number - 1) : it->second;
}
template <class T> T At(const std::vector<u8>& bytes, std::size_t at) {
    T v{};
    std::memcpy(&v, bytes.data() + at, sizeof v);
    return v;
}
/// "M005_E001" of "M005_E001_S01".
std::string_view Kind(std::string_view id) {
    return id.substr(0, 9);
}

struct Seen {
    Fighter fighter;
    bool foe;
    int letter;
};
std::optional<Seen> ReadFighter(const MemRead& read, u64 main_base, std::map<std::uint32_t, std::string>& names, u64 at) {
    std::vector<u8> b(0x1D8);
    if (!read(at, b.data(), b.size())) return std::nullopt;
    Seen out{};
    auto& f = out.fighter;
    out.foe = b[0x72] == MonsterSide;
    out.letter = At<std::int32_t>(b, 0xC0);
    f.level = At<std::int32_t>(b, 0x78), f.hp = At<std::int32_t>(b, 0x7C), f.mp = At<std::int32_t>(b, 0x80);
    f.max_hp = At<std::int32_t>(b, 0xA0), f.max_mp = At<std::int32_t>(b, 0xA4);
    if (!out.foe) {
        if (b[0x75] < kMembers) f.who = b[0x75];
        std::array<std::int32_t, 2> most{};
        if (f.who >= 0 && read(at + 0x5EC + 4 * kMaxHp, most.data(), sizeof most) && most[0] > 0) f.max_hp = most[0], f.max_mp = most[1];
    }
    if (f.level < 0 || f.level > 999 || f.hp < 0 || f.hp > 999999 || f.mp < 0 || f.mp > 999999) return std::nullopt;
    f.max_hp = std::clamp(f.max_hp, std::max(f.hp, 1), 999999), f.max_mp = std::clamp(f.max_mp, f.mp, 999999);
    for (const u64 name : {0x60, 0x50, 0x40})
        if (f.name = ReadGameText(read, at + name); !f.name.empty()) break;
    if (out.foe) {
        f.exp = std::max(0, At<std::int32_t>(b, 0xCC)), f.gold = std::max(0, At<std::int32_t>(b, 0xD0));
        std::vector<float> takes;
        f.takes.fill(100);
        if (List(read, at + 0x1C8, 256, &takes) && takes.size() > kElements)
            for (std::size_t e = 0; e < kElements; ++e)
                if (const float v = takes[e + 1]; std::isfinite(v) && std::abs(v) < 10000) f.takes[e] = static_cast<int>(std::lround(v));
        GameName id;
        if (read(at + 0x650, &id, sizeof id)) f.id = Full(read, main_base, names, id);
    }
    if (GameName id; !out.foe && f.who < 0 && read(at + 0x660, &id, sizeof id)) f.id = Full(read, main_base, names, id);
    u64 holder = 0, points = 0;
    float pep = 0;
    if (!out.foe && Ptr(read, at + 0x368, &points) && read(points + 0x34, &pep, sizeof pep) && pep >= 0 && pep <= 1000) f.pep = std::min(100, static_cast<int>(pep));
    std::vector<u64> statuses;
    if (Ptr(read, at + 0x360, &holder) && List(read, holder + 0x38, MaxStatuses, &statuses))
        for (const u64 s : statuses) {
            GameName id;
            std::int32_t turns = 0;
            if (s < 0x1000000 || s % 8 || !read(s + 0x38, &id, sizeof id) || !read(s + 0xEC, &turns, sizeof turns)) continue;
            const std::string name = Full(read, main_base, names, id);
            if (!out.foe && name.starts_with("Zone")) f.pepped = true; // ("ZoneP001": what being pepped up gives this companion)
            if (!out.foe && turns < 0) continue; // what the gear and the skills always give: the game shows no sign for it
            const int sign = SignOf(name);
            if (sign >= 0 && std::find(f.signs.begin(), f.signs.end(), sign) == f.signs.end()) f.signs.push_back(sign);
        }
    return out;
}
} // namespace

int SignOf(std::string_view status) {
    const auto* it = std::lower_bound(std::begin(kSigns), std::end(kSigns), status, [](const StatusSign& s, std::string_view v) { return std::string_view(s.id) < v; });
    return it != std::end(kSigns) && it->id == status ? it->ui : -1;
}

const MonsterDrop* DropsOf(std::string_view id) {
    for (const auto look : {id, Kind(id)}) {
        const auto* it = std::lower_bound(std::begin(kDrops), std::end(kDrops), look, [](const MonsterDrop& d, std::string_view v) { return std::string_view(d.id) < v; });
        if (it != std::end(kDrops) && it->id == look) return it;
    }
    return nullptr;
}

void AddLetters(std::vector<Fighter>& foes, const std::vector<int>& letters) {
    std::vector<std::string> named;
    for (const auto& f : foes) named.push_back(f.name);
    for (std::size_t i = 0; i < foes.size(); ++i) {
        std::vector<int> same; // the letters of those with this name
        int place = 0, own = 0;
        for (std::size_t k = 0; k < foes.size(); ++k) {
            if (named[k] != named[i]) continue;
            if (k == i) own = place;
            ++place;
            same.push_back(k < letters.size() ? letters[k] : 0);
        }
        if (place < 2 || named[i].empty()) continue;
        std::sort(same.begin(), same.end());
        const bool distinct = std::adjacent_find(same.begin(), same.end()) == same.end() && same.front() >= 0 && same.back() <= 26;
        const int letter = distinct ? letters[i] - (same.front() > 0 ? 1 : 0) : own;
        if (letter >= 0 && letter < 26) foes[i].name += std::string(" ") + static_cast<char>('A' + letter);
    }
}

namespace {
/// Whether the manager is still one of the game's objects. What it leaves behind when its area is closed can look the same for a long
/// time, so its place in the object list counts, not only what it holds.
bool StillThere(const MemRead& read, u64 main_base, const BattlePlace& place) {
    u64 cls = 0, level = 0, objects = 0, object = 0;
    std::int32_t index = 0;
    return place.manager && read(place.manager + 0x10, &cls, 8) && cls == place.cls && read(place.manager + 0x20, &level, 8) && level == place.level &&
           read(place.manager + 0xC, &index, 4) && index > 0 && index <= 5000000 && Ptr(read, main_base + kObjects, &objects) &&
           read(objects + 24 * static_cast<u64>(index), &object, 8) && object == place.manager;
}
} // namespace

bool FindBattle(const MemRead& read, u64 main_base, std::map<std::uint32_t, std::string>& names, BattlePlace& place) {
    const bool there = StillThere(read, main_base, place);
    if (!there) place = {};
    u64 engine, instance, players, player, controller, pawn, level, cls = 0;
    if (!Ptr(read, main_base + kGEngine, &engine) || !Ptr(read, engine + 0xC90, &instance) || !Ptr(read, instance + 0x48, &players) || !Ptr(read, players, &player) ||
        !Ptr(read, player + 0x40, &controller) || !Ptr(read, controller + 0x3A0, &pawn) || !Ptr(read, pawn + 0x20, &level))
        return there; // (no hero for a moment)
    if (there && level == place.level) return true;
    // The hero is somewhere else: that area has a manager of its own. Until it is found the old one will do, if there still is one.
    std::vector<u64> actors;
    if (!List(read, level + 0xB0, MaxActors, &actors)) return there;
    std::map<u64, bool> known;
    for (const u64 a : actors) {
        if (a < 0x1000000 || a % 8 || !read(a + 0x10, &cls, 8)) continue;
        auto it = known.find(cls);
        if (it == known.end()) {
            GameName name;
            it = known.emplace(cls, cls > 0x1000000 && cls % 8 == 0 && read(cls + 0x18, &name, sizeof name) && Full(read, main_base, names, name) == "BP_BattleManager_C").first;
        }
        if (it->second) {
            place = {a, cls, level};
            return true;
        }
    }
    return there;
}

std::string BattleState(const MemRead& read, const BattlePlace& place) {
    u64 status = 0, fighters = 0;
    std::array<u8, 6> flags{};
    Array a{};
    if (!place.manager) return "not found";
    if (!Ptr(read, place.manager + 0x4C0, &status) || !read(status + 0x34, flags.data(), flags.size())) return "no status";
    std::string out;
    for (const u8 f : flags) out += f < 10 ? static_cast<char>('0' + f) : '?';
    if (Ptr(read, place.manager + 0x4D0, &fighters) && read(fighters + 0x38, &a, sizeof a)) out += ", " + std::to_string(a.count) + " fighters";
    return out;
}

std::optional<Battle> ReadBattle(const MemRead& read, u64 main_base, std::map<std::uint32_t, std::string>& names, const BattlePlace& place) {
    u64 status = 0, result = 0, fighters = 0, turns = 0, objects = 0;
    std::array<u8, 6> flags{}; // +0x34: asked for, ready, ready for the blueprints, monsters there, begun, over
    if (!place.manager || !Ptr(read, place.manager + 0x4C0, &status) || !read(status + 0x34, flags.data(), flags.size()) || flags[1] != 1 || flags[3] != 1) return std::nullopt;
    Battle out;
    if (!Ptr(read, place.manager + 0x4C8, &result) || !Ptr(read, place.manager + 0x4D0, &fighters) || !Ptr(read, place.manager + 0x4F0, &turns) ||
        !Ptr(read, main_base + kObjects, &objects) || !read(status + 0x64, &out.round, 4))
        return std::nullopt;
    std::vector<u64> infos;
    if (!List(read, fighters + 0x38, MaxFighters, &infos)) return std::nullopt;
    std::vector<int> letters;
    std::map<u64, Turn> who;
    for (const u64 info : infos) {
        Weak weak{};
        u8 fled = 0;
        if (info < 0x1000000 || info % 8 || !read(info + 0x38, &weak, sizeof weak) || !read(info + 0x45, &fled, 1)) continue;
        const u64 at = Object(read, objects, weak);
        auto seen = at && !who.contains(at) ? ReadFighter(read, main_base, names, at) : std::nullopt;
        if (!seen) continue;
        auto& side = seen->foe ? out.foes : out.friends;
        if (side.size() >= static_cast<std::size_t>(seen->foe ? kMaxFoes : kMaxFriends)) continue;
        seen->fighter.fled = fled == 1;
        who[at] = {seen->foe, static_cast<int>(side.size())};
        if (seen->foe) letters.push_back(seen->letter);
        side.push_back(std::move(seen->fighter));
    }
    if (out.foes.empty() || out.friends.empty()) return std::nullopt;
    AddLetters(out.foes, letters);

    // how many of each kind were beaten
    struct Count {
        GameName name;
        std::int32_t count, junk, next, slot;
    };
    static_assert(sizeof(Count) == 24);
    u64 engine, instance, save;
    std::vector<Count> beaten;
    if (Ptr(read, main_base + kGEngine, &engine) && Ptr(read, engine + 0xC90, &instance) && Ptr(read, instance + 0x100, &save) && List(read, save + 0x390, MaxKinds, &beaten))
        for (const auto& c : beaten) {
            if (c.name.name == 0 || c.count <= 0) continue;
            const std::string id = Full(read, main_base, names, c.name);
            for (auto& f : out.foes)
                if (!f.id.empty() && Kind(f.id) == id) f.beaten = c.count;
        }

    out.over = flags[5] == 1;
    if (out.over) {
        std::int32_t gold = 0, exp = 0;
        u8 how = 0;
        struct Dropped {
            GameName name;
            u8 rest[0x30];
        };
        static_assert(sizeof(Dropped) == 0x38);
        std::vector<Dropped> items;
        out.won = read(result + 0x34, &how, 1) && how == 1;
        if (read(result + 0x40, &exp, 4) && read(result + 0x5C, &gold, 4)) out.exp = std::max(0, exp), out.gold = std::max(0, gold);
        if (List(read, result + 0x60, 64, &items))
            for (const auto& i : items)
                if (const int item = ItemOf(read, main_base, names, i.name); item != kNoItem) out.items.push_back(item);
        return out;
    }
    struct Next {
        Weak who;
        std::int32_t junk;
    };
    static_assert(sizeof(Next) == 12);
    const auto add = [&](Weak w) {
        const auto it = who.find(Object(read, objects, w));
        if (it == who.end()) return false;
        const auto& f = it->second.foe ? out.foes[static_cast<std::size_t>(it->second.index)] : out.friends[static_cast<std::size_t>(it->second.index)];
        if (f.hp == 0 || f.fled) return false;
        out.turns.push_back(it->second);
        return true;
    };
    Weak now{};
    std::vector<Next> next;
    if (read(turns + 0x34, &now, sizeof now)) out.acting = add(now);
    if (List(read, turns + 0x50, 64, &next))
        for (const auto& n : next) add(n.who);
    return out;
}

} // namespace dq11
