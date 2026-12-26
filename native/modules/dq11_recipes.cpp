// See dq11_recipes.h.
#include "dq11_recipes.h"

#include <algorithm>
#include <array>
#include <cstring>

namespace dq11 {
namespace {
bool Ptr(const MemRead& read, u64 at, u64* out) {
    return read(at, out, 8) && *out > 0x1000000 && *out < (UINT64_C(1) << 48) && *out % 8 == 0;
}
struct Array {
    u64 data;
    std::int32_t count, room;
};
using Key = std::pair<std::uint32_t, std::uint32_t>;

/// The list at `at`, of things of type T; nothing if it is not one.
template <class T> std::optional<std::vector<T>> List(const MemRead& read, u64 at, int most) {
    Array list{};
    if (!read(at, &list, sizeof list) || list.count < 0 || list.count > most) return std::nullopt;
    std::vector<T> out(static_cast<std::size_t>(list.count));
    if (list.count && (!list.data || !read(list.data, out.data(), out.size() * sizeof(T)))) return std::nullopt;
    return out;
}

struct Unpacked {
    GameName name;
    u64 at, next;
};
struct Packed {
    GameName name;
    u64 at;
    std::int32_t size, room, next, hash;
};
static_assert(sizeof(Unpacked) == 24 && sizeof(Packed) == 32);

/// One row, in either of its forms.
struct Row {
    std::array<u8, 0x90> bytes{};
    bool packed = false;
};
struct Table {
    std::map<Key, u64> unpacked;
    std::map<Key, std::pair<u64, int>> packed;
    std::vector<GameName> names, order;

    static std::optional<Table> Read(const MemRead& read, u64 at) {
        const auto rows = List<Unpacked>(read, at + 0x40, 10000);
        const auto bytes = List<Packed>(read, at + 0xA0, 10000);
        auto names = List<GameName>(read, at + 0xF0, 100000);
        if (!rows || !bytes || !names) return std::nullopt;
        Table out;
        for (const auto& r : *bytes) out.packed.emplace(Key{r.name.name, r.name.number}, std::pair{r.at, r.size}), out.order.push_back(r.name);
        for (const auto& r : *rows)
            if (out.unpacked.emplace(Key{r.name.name, r.name.number}, r.at).second && !out.packed.contains({r.name.name, r.name.number})) out.order.push_back(r.name);
        out.names = std::move(*names);
        return out;
    }
    /// The row's bytes: `size` of an unpacked one, or all of a packed one, which must have `packed_size`.
    std::optional<Row> Find(const MemRead& read, GameName name, std::size_t size, int packed_size) const {
        Row out;
        const Key key{name.name, name.number};
        if (const auto it = unpacked.find(key); it != unpacked.end() && it->second > 0x1000000 && read(it->second, out.bytes.data(), size)) return out;
        const auto it = packed.find(key);
        out.packed = true;
        if (it == packed.end() || it->second.second != packed_size || it->second.first < 0x1000000 ||
            !read(it->second.first, out.bytes.data(), static_cast<std::size_t>(packed_size)))
            return std::nullopt;
        return out;
    }
    GameName Name(const Row& row, std::size_t at) const {
        GameName out;
        std::memcpy(&out, row.bytes.data() + at, sizeof out);
        if (!row.packed) return out;
        if (out.name >= names.size()) return {};
        const GameName base = names[out.name];
        return {base.name, out.number ? out.number : base.number};
    }
};
int Number(const Row& row, std::size_t at) {
    std::int32_t out = 0;
    std::memcpy(&out, row.bytes.data() + at, sizeof out);
    return out;
}
} // namespace

std::optional<Crafts> ReadCrafts(const MemRead& read, u64 main_base, std::map<std::uint32_t, std::string>& names, CraftTables& tables) {
    u64 engine = 0, instance = 0, items = 0, books = 0, medals = 0, table = 0;
    if (!Ptr(read, main_base + kGEngine, &engine) || !Ptr(read, engine + 0xC90, &instance) || !Ptr(read, instance + 0x130, &items) ||
        !Ptr(read, instance + 0x140, &books) || !Ptr(read, instance + 0x148, &medals))
        return std::nullopt;
    const auto of = [&](GameName name) { return ItemOf(read, main_base, names, name); };
    Crafts out;

    struct Known {
        GameName name;
        u8 rest[0x18];
    };
    static_assert(sizeof(Known) == 0x20);
    const auto known = List<Known>(read, books + 0x58, 2000);
    if (!known) return std::nullopt;
    std::optional<Table> recipes;
    for (const auto& k : *known) {
        const Key key{k.name.name, k.name.number};
        auto it = tables.recipes.find(key);
        if (it == tables.recipes.end()) {
            if (!recipes && (!Ptr(read, books + 0x40, &table) || !(recipes = Table::Read(read, table)))) return std::nullopt;
            const auto row = recipes->Find(read, k.name, 0x88, 140);
            if (!row) continue;
            Recipe recipe;
            recipe.name = recipes->Name(*row, row->packed ? 0 : 8);
            recipe.item = of(recipe.name);
            if (recipe.item < 0) continue;
            for (std::size_t i = 0; i < 5; ++i) {
                const std::size_t at = row->packed ? 0x2C + 12 * i : 0x38 + 0x10 * i;
                const int count = Number(*row, at + 8);
                if (count < 1 || count > 999) continue;
                const GameName what = recipes->Name(*row, at);
                const int item = of(what);
                const auto word = names.find(what.name);
                // (an empty place is named "None" or "-", and may have a number left over)
                if (item != kNoItem && !(word != names.end() && word->second == "-")) recipe.needs.push_back({item, count});
            }
            it = tables.recipes.emplace(key, std::move(recipe)).first;
        }
        out.recipes.push_back(it->second);
    }
    std::ranges::sort(out.recipes, {}, &Recipe::item);

    std::int32_t handed = 0;
    if (!read(medals + 0x48, &handed, sizeof handed)) return std::nullopt;
    out.handed_in = std::clamp(handed, 0, 999);
    if (tables.rewards.empty()) {
        std::optional<Table> rewards;
        if (!Ptr(read, medals + 0x38, &table) || !(rewards = Table::Read(read, table))) return std::nullopt;
        for (const auto& name : rewards->order) {
            const auto row = rewards->Find(read, name, 0x18, 20);
            if (!row) continue;
            Reward r;
            r.name = rewards->Name(*row, row->packed ? 0 : 8), r.item = of(r.name), r.medals = Number(*row, row->packed ? 8 : 0x10);
            if (r.item >= 0 && r.medals > 0 && r.medals < 1000) tables.rewards.push_back(r);
        }
        std::ranges::sort(tables.rewards, {}, &Reward::medals);
    }
    out.rewards = tables.rewards;

    const auto bag = List<std::array<u64, 2>>(read, items + 0x128 + 0x30 * 12, 2000);
    if (!bag) return std::nullopt;
    const int medal = FindItem("I_USE_045");
    for (const auto& [thing, owners] : *bag) {
        GameName name;
        std::int32_t count = 0;
        if (thing < 0x1000000 || thing % 8 || !read(thing + 0x10, &name, sizeof name) || !read(thing + 0x18, &count, sizeof count)) continue;
        if (count > 0 && count < 10000 && of(name) == medal) out.medals += count;
    }
    return out;
}

} // namespace dq11
