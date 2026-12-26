// See dq11_bestiary.h.
#include "dq11_bestiary.h"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <numeric>

namespace dq11 {
namespace {
bool Ptr(const MemRead& read, u64 at, u64* out) {
    return read(at, out, 8) && *out > 0x1000000 && *out < (UINT64_C(1) << 48) && *out % 8 == 0;
}
/// One of the save's counts, as it lies in the game's hash map.
struct Count {
    GameName name;
    std::int32_t count, junk, next, slot;
};
static_assert(sizeof(Count) == 24);
constexpr std::int32_t MaxCounts = 4096;

bool Counts(const MemRead& read, u64 at, std::vector<Count>* out) {
    struct {
        u64 data;
        std::int32_t count, room;
    } list;
    static_assert(sizeof list == 16);
    if (!read(at, &list, sizeof list) || list.count < 0 || list.count > MaxCounts || list.room < list.count) return false;
    out->resize(static_cast<std::size_t>(list.count));
    return list.count == 0 || (list.data > 0x1000000 && list.data % 8 == 0 && read(list.data, out->data(), sizeof(Count) * out->size()));
}
template <class T> bool Get(std::span<const u8> file, std::size_t at, T* out) {
    if (file.size() < sizeof(T) || at > file.size() - sizeof(T)) return false;
    std::memcpy(out, file.data() + at, sizeof(T));
    return true;
}
/// kMonsters sorted by id.
const std::vector<int>& ById() {
    static const std::vector<int> all = [] {
        std::vector<int> v(std::size(kMonsters));
        std::iota(v.begin(), v.end(), 0);
        std::sort(v.begin(), v.end(), [](int a, int b) { return std::string_view(kMonsters[a].id) < kMonsters[b].id; });
        return v;
    }();
    return all;
}
constexpr std::size_t KindLength = 9; ///< "M005_E001"
} // namespace

int FindMonster(std::string_view id) {
    const auto& all = ById();
    const auto it = std::lower_bound(all.begin(), all.end(), id, [](int a, std::string_view v) { return std::string_view(kMonsters[a].id) < v; });
    return it != all.end() && kMonsters[*it].id == id ? *it : -1;
}

std::optional<MonsterStats> StatsOf(std::span<const u8> table, std::span<const u8> drops, int monster) {
    if (monster < 0 || monster >= static_cast<int>(std::size(kMonsters))) return std::nullopt;
    const std::size_t row = kMonsters[monster].row_at, drop = kMonsters[monster].drop_at;
    MonsterStats s;
    u8 family = 0;
    std::int32_t follow = 0;
    std::array<float, kElements> takes{};
    if (!Get(table, row + 92, &family) || family < 1 || family > std::size(kFamilies) || !Get(table, row + 153, &follow) || follow != 42 || !Get(table, row + 161, &takes)) return std::nullopt;
    s.family = family - 1;
    for (const auto& [at, to] : {std::pair<std::size_t, int*>{93, &s.level}, {105, &s.hp}, {109, &s.mp}, {113, &s.agility}, {125, &s.attack}, {129, &s.defence}})
        if (!Get(table, row + at, to)) return std::nullopt;
    for (const auto& [at, to] : {std::pair<std::size_t, int*>{12, &s.exp}, {20, &s.gold}, {32, &s.common_odds}, {44, &s.rare_odds}})
        if (!Get(drops, drop + at, to)) return std::nullopt;
    for (std::size_t e = 0; e < takes.size(); ++e) {
        if (!(takes[e] >= -1000 && takes[e] <= 1000)) return std::nullopt;
        s.takes[e] = static_cast<int>(std::lround(takes[e]));
    }
    return s;
}

std::optional<std::vector<int>> ReadBeaten(const MemRead& read, u64 main_base, std::map<std::uint32_t, std::string>& names) {
    u64 engine, instance, save;
    std::vector<Count> kinds, variants;
    if (!Ptr(read, main_base + kGEngine, &engine) || !Ptr(read, engine + 0xC90, &instance) || !Ptr(read, instance + 0x100, &save) ||
        !Counts(read, save + 0x390, &kinds))
        return std::nullopt;
    if (!Counts(read, save + 0x340, &variants)) variants.clear();
    const auto full = [&](GameName n) {
        auto it = names.find(n.name);
        if (it == names.end()) it = names.emplace(n.name, NameOf(read, main_base, n.name).value_or("")).first;
        return n.number ? it->second + "_" + std::to_string(n.number - 1) : it->second;
    };
    std::vector<int> out(std::size(kMonsters));
    for (const auto& c : kinds)
        if (c.name.name && c.count > 0)
            if (const int m = FindMonster(full(c.name)); m >= 0) out[static_cast<std::size_t>(m)] = c.count;
    // a kind of its own under a variant's id, such as a group of slimes, is only counted there
    for (const auto& c : variants)
        if (c.name.name && c.count > 0)
            if (const auto id = full(c.name); id.size() > KindLength)
                if (const int m = FindMonster(id); m >= 0 && out[static_cast<std::size_t>(m)] == 0) out[static_cast<std::size_t>(m)] = c.count;
    return out;
}

std::vector<int> ListBook(const std::vector<int>& beaten, BookOrder order, std::span<const u8> families) {
    std::vector<int> out;
    for (std::size_t i = 0; i < beaten.size() && i < std::size(kMonsters); ++i)
        if (beaten[i] > 0) out.push_back(static_cast<int>(i));
    const auto by = [&](auto&& key) { std::stable_sort(out.begin(), out.end(), [&](int a, int b) { return key(a) < key(b); }); };
    if (order == kByFamily && families.size() == std::size(kMonsters)) by([&](int m) { return int(families[static_cast<std::size_t>(m)]); });
    if (order == kByName) by([](int m) { return int(kMonsters[m].by_name); });
    if (order == kMostBeaten) by([&](int m) { return -beaten[static_cast<std::size_t>(m)]; });
    return out;
}

std::vector<int> PlacesOf(int monster, int acts) {
    std::vector<int> out;
    if (monster < 0 || monster >= static_cast<int>(std::size(kMonsters))) return out;
    std::size_t at = kMonsters[monster].first;
    for (int act = 0; act < 3 && act < acts; ++act)
        for (int i = 0; i < kMonsters[monster].lives[act]; ++i, ++at)
            if (std::find(out.begin(), out.end(), kLivesIn[at]) == out.end()) out.push_back(kLivesIn[at]);
    return out;
}

std::string ElementValue(int percent) {
    const int v = percent - 100;
    return v == 0 ? "\xE2\x80\x93" : v <= -100 ? "Immune" : (v > 0 ? "+" : "") + std::to_string(v) + "%";
}

} // namespace dq11
