// See dq11_live.h.
#include "dq11_live.h"

#include <algorithm>
#include <cmath>
#include <cstring>

namespace dq11 {
namespace {

constexpr int MaxLevels = 512, MaxActors = 20000;
constexpr double Reach = 200; ///< a pot settles a little away from where its level puts it

bool Ptr(const MemRead& read, u64 at, u64* out) {
    u64 v = 0;
    if (!read(at, &v, 8) || v == 0 || (v & 7) != 0) return false;
    *out = v;
    return true;
}

/// A TArray of pointers; entries may be null.
bool Pointers(const MemRead& read, u64 at, int most, std::vector<u64>* out) {
    struct { u64 data; std::int32_t count, room; } a;
    if (!read(at, &a, sizeof a) || a.count < 0 || a.count > a.room || a.count > most || (a.data & 7) != 0) return false;
    out->assign(static_cast<std::size_t>(a.count), 0);
    return a.count == 0 || (a.data != 0 && read(a.data, out->data(), out->size() * 8));
}

struct Object {
    u64 cls;
    std::uint32_t name, number;
    u64 outer;
};
bool ReadObject(const MemRead& read, u64 at, Object* out) {
    return at != 0 && (at & 7) == 0 && read(at + 0x10, out, sizeof *out);
}

bool Starts(const std::string& s, const char* with) {
    return s.compare(0, std::strlen(with), with) == 0;
}

} // namespace

std::optional<Kind> KindOfClass(const std::string& n) {
    if (n == "BP_TreasureBox_Kira_C" || n == "BP_ScheduledKira_C") return kSparkle;
    if (Starts(n, "BP_TreasureBox_Kira")) return std::nullopt; // quest-only ones are not in the table
    if (Starts(n, "BP_TreasureBox")) return kChest;
    if (Starts(n, "BP_S101") || Starts(n, "BP_S102") || Starts(n, "BP_S103")) return kGather;
    if (Starts(n, "BP_Tubo") || Starts(n, "BP_Taru") || Starts(n, "BP_Closet")) return kPot;
    if (Starts(n, "BP_Bookshelf")) return kBook;
    if (n == "BP_HealSpotBed_C") return kService;
    return std::nullopt;
}

std::optional<LiveItems> ReadItems(const MemRead& read, u64 main_base, std::map<std::uint32_t, std::string>& names) {
    const auto name = [&](std::uint32_t i) -> const std::string& { // (without its number)
        auto it = names.find(i);
        if (it == names.end()) it = names.emplace(i, NameOf(read, main_base, i).value_or("")).first;
        return it->second;
    };
    const auto full = [&](const Object& o) { return name(o.name) + (o.number ? "_" + std::to_string(o.number - 1) : ""); };
    u64 eng, gi, players, lp, pc, pawn;
    Object hero, home, world;
    if (!Ptr(read, main_base + kGEngine, &eng) || !Ptr(read, eng + 0xC90, &gi) || !Ptr(read, gi + 0x48, &players) ||
        !Ptr(read, players, &lp) || !Ptr(read, lp + 0x40, &pc) || !Ptr(read, pc + 0x3A0, &pawn) ||
        !ReadObject(read, pawn, &hero) || !ReadObject(read, hero.outer, &home) || !ReadObject(read, home.outer, &world))
        return std::nullopt;
    LiveItems out;
    out.world = full(world);
    out.loaded.assign(std::size(kLevels), false);
    std::vector<u64> levels, actors;
    if (!Starts(out.world, "PL_") || !Pointers(read, home.outer + 0x128, MaxLevels, &levels)) return std::nullopt;
    std::map<u64, std::optional<Kind>> kinds; // by class
    std::map<u64, bool> is_spot;              // by class: a sparkle's spot
    std::map<u64, bool> has_id;               // by class: a pot that may be only for show
    for (const u64 at : levels) {
        Object level, package;
        if (!ReadObject(read, at, &level) || !ReadObject(read, level.outer, &package)) continue;
        const std::string level_name = full(package);
        int index = 0;
        while (index < int(std::size(kLevels)) && level_name != kLevels[index].name) ++index;
        if (index == int(std::size(kLevels))) continue;
        out.loaded[index] = true;
        if (!kLevels[index].read) continue;
        if (!Pointers(read, at + 0xB0, MaxActors, &actors)) return std::nullopt;
        for (const u64 actor : actors) {
            Object o, cls;
            if (actor == 0) continue;
            if (!ReadObject(read, actor, &o)) return std::nullopt;
            auto known = kinds.find(o.cls);
            if (known == kinds.end()) {
                if (!ReadObject(read, o.cls, &cls)) return std::nullopt;
                const std::string& cls_name = name(cls.name);
                known = kinds.emplace(o.cls, KindOfClass(cls_name)).first;
                is_spot[o.cls] = Starts(cls_name, "BP_ScheduledKira");
                has_id[o.cls] = Starts(cls_name, "BP_Tubo") || Starts(cls_name, "BP_Taru");
            }
            if (!known->second) continue;
            std::uint32_t id = 1;
            if (has_id[o.cls] && (!read(actor + 0x4B8, &id, 4) || id == 0)) continue; // only for show
            u64 root;
            float at3[3];
            if (!Ptr(read, actor + 0x170, &root) || !read(root + 0x198, at3, sizeof at3)) continue;
            out.items.push_back({index, *known->second, at3[0], at3[1], at3[2], is_spot[o.cls]});
        }
    }
    return out;
}

namespace {
bool Holds(const PickupPin& p, int level) {
    return std::find(std::begin(p.level), std::end(p.level), level) != std::end(p.level);
}

/// The pickup a live item stands for: the nearest of its kind in its level; -1: none in reach, or a bed.
int PickupOf(const LiveItem& item) {
    if (item.kind >= kService) return -1;
    double best = Reach;
    int found = -1;
    for (std::size_t i = 0; i < std::size(kPickups); ++i) {
        const auto& p = kPickups[i];
        if (p.kind != item.kind || !Holds(p, item.level)) continue;
        const double d = std::hypot(p.x - item.x, p.y - item.y, p.z - item.z);
        if (d < best) best = d, found = static_cast<int>(i);
    }
    return found;
}
} // namespace

std::vector<bool> Present(const LiveItems& live) {
    std::vector<bool> there(std::size(kPickups), true);
    for (std::size_t i = 0; i < std::size(kPickups); ++i) {
        bool holds = false, may = false;
        for (const int l : kPickups[i].level) {
            if (l < 0) continue;
            holds |= live.loaded[l];
            for (const char* w : kLevels[l].worlds) may |= w && live.world == w;
        }
        there[i] = kPickups[i].kind < kService ? !holds && may : holds;
        if (holds && kPickups[i].goes) // (its icon stands a little beside the bed; its level has no other)
            there[i] = std::any_of(live.items.begin(), live.items.end(), [&](const LiveItem& b) { return b.kind == kService && Holds(kPickups[i], b.level); });
    }
    for (const auto& item : live.items)
        if (const int i = PickupOf(item); i >= 0) there[i] = true;
    return there;
}

std::optional<std::vector<bool>> Flagged(const MemRead& read, u64 main_base, std::map<std::uint32_t, std::string>& names, FlagIndex& index) {
    struct Flag {
        std::uint32_t name, number;
        u64 text;
        std::int32_t length, room, next, slot;
    };
    static_assert(sizeof(Flag) == 32);
    u64 eng, gi, manager;
    std::vector<u64> groups;
    if (!Ptr(read, main_base + kGEngine, &eng) || !Ptr(read, eng + 0xC90, &gi) || !Ptr(read, gi + 0x108, &manager) ||
        !Pointers(read, manager + 0x60, 64, &groups))
        return std::nullopt;
    std::vector<Flag> flags;
    u64 data = 0;
    for (const u64 group : groups) {
        struct { std::int32_t kind; u64 data; std::int32_t count, room; } g;
        if (!group || !read(group + 0x34, &g.kind, 4) || g.kind != 8) continue;
        if (!read(group + 0x38, &g.data, 16) || g.count <= 0 || g.count > g.room || g.count > 20000 || (g.data & 7) != 0) return std::nullopt;
        flags.resize(static_cast<std::size_t>(g.count));
        if (!read(g.data, flags.data(), flags.size() * sizeof(Flag))) return std::nullopt;
        data = g.data;
        break;
    }
    if (flags.empty()) return std::nullopt;
    if (index.data != data || index.count != int(flags.size()) || index.at.size() != std::size(kPickups)) {
        std::map<std::string, int> by;
        for (std::size_t i = 0; i < flags.size(); ++i) {
            auto known = names.find(flags[i].name);
            if (known == names.end()) known = names.emplace(flags[i].name, NameOf(read, main_base, flags[i].name).value_or("")).first;
            by[known->second + (flags[i].number ? "_" + std::to_string(flags[i].number - 1) : "")] = int(i);
        }
        index.data = data, index.count = int(flags.size());
        index.at.assign(std::size(kPickups), -1);
        for (std::size_t i = 0; i < std::size(kPickups); ++i)
            if (const auto it = kPickups[i].flag ? by.find(kPickups[i].flag) : by.end(); it != by.end()) index.at[i] = it->second;
    }
    std::vector<bool> out(std::size(kPickups), false);
    for (std::size_t i = 0; i < std::size(kPickups); ++i) {
        std::uint32_t first = 0;
        if (index.at[i] < 0) continue;
        const Flag& f = flags[static_cast<std::size_t>(index.at[i])];
        if (f.length < 2 || !f.text || !read(f.text, &first, 4)) continue;
        out[i] = first == '-' || (kPickups[i].kind != kSparkle && first >= '1' && first <= '9');
    }
    return out;
}

std::vector<Mark> Marks(const LiveItems& live, const std::vector<bool>& flagged) {
    std::vector<Mark> out(std::size(kPickups), Mark::kNone);
    const auto there = Present(live);
    std::vector<bool> out_there(std::size(kPickups), false); // sparkles that are lying on their spots
    for (const auto& item : live.items)
        if (item.kind == kSparkle && !item.spot)
            if (const int i = PickupOf(item); i >= 0) out_there[i] = true;
    std::map<std::string_view, int> copies;
    for (const auto& p : kPickups)
        if (p.flag) ++copies[p.flag];
    for (std::size_t i = 0; i < std::size(kPickups); ++i) {
        const auto& p = kPickups[i];
        const bool taken = i < flagged.size() && flagged[i] && !out_there[i];
        if (there[i])
            out[i] = taken ? Mark::kTaken : Mark::kHere;
        else if (taken && copies[p.flag] == 1) // gone since, and it cannot be mistaken for a copy elsewhere
            out[i] = Mark::kTaken;
    }
    return out;
}

} // namespace dq11
