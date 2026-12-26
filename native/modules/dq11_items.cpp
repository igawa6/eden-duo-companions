// See dq11_items.h.
#include "dq11_items.h"

#include <algorithm>
#include <cstring>

namespace dq11 {
namespace {
bool Ptr(const MemRead& read, u64 at, u64* out) {
    return read(at, out, 8) && *out > 0x1000000 && *out < (UINT64_C(1) << 48) && *out % 8 == 0;
}
bool Manager(const MemRead& read, u64 main_base, u64* out) {
    u64 engine = 0, instance = 0;
    return Ptr(read, main_base + kGEngine, &engine) && Ptr(read, engine + 0xC90, &instance) && Ptr(read, instance + 0x130, out);
}
struct Array {
    u64 data;
    std::int32_t count, room;
};
struct Stack {
    GameName name;
    std::int32_t count, most, slot;
    u8 category, junk[3];
};
static_assert(sizeof(Stack) == 24);

constexpr int kCommonBag = 8, kEquipmentBag = 9, kKeyBag = 10, kRecipeBag = 11;
constexpr u8 kCategoryUsable = 26, kCategoryKey = 27, kCategoryMaterial = 28;

ItemKind KindOf(int bag, u8 category) {
    if (bag == kRecipeBag) return kRecipeBook;
    return category == kCategoryUsable ? kUsable : category == kCategoryKey ? kKeyItem : category == kCategoryMaterial ? kMaterial : kEquipment;
}
} // namespace

int FindItem(std::string_view id) {
    const auto* end = std::end(kItems);
    const auto* it = std::lower_bound(std::begin(kItems), end, id, [](const ItemEntry& p, std::string_view v) { return std::string_view(p.id) < v; });
    return it != end && it->id == id ? static_cast<int>(it - std::begin(kItems)) : kUnknownItem;
}

int ItemOf(const MemRead& read, u64 main_base, std::map<std::uint32_t, std::string>& names, GameName name) {
    auto it = names.find(name.name);
    if (it == names.end()) {
        const auto text = NameOf(read, main_base, name.name);
        if (!text) return kUnknownItem;
        it = names.emplace(name.name, *text).first;
    }
    if (it->second == "None" && name.number == 0) return kNoItem;
    return FindItem(name.number ? it->second + "_" + std::to_string(name.number - 1) : it->second);
}

std::optional<Bags> ReadBags(const MemRead& read, u64 main_base, std::map<std::uint32_t, std::string>& names, std::span<const int> members) {
    u64 manager = 0;
    if (!Manager(read, main_base, &manager)) return std::nullopt;
    Bags out;
    const auto take = [&](int bag, int owner) {
        Array list{};
        if (!read(manager + 0x128 + 0x30 * static_cast<u64>(bag), &list, sizeof list) || list.count < 0 || list.count > list.room || list.count > 2000) return false;
        if (list.count == 0) return true;
        std::vector<u64> shared(static_cast<std::size_t>(list.count) * 2); // {the object, its count of owners}
        if (!list.data || !read(list.data, shared.data(), shared.size() * 8)) return false;
        for (std::size_t i = 0; i < shared.size(); i += 2) {
            Stack s{};
            if (shared[i] < 0x1000000 || shared[i] % 8 || !read(shared[i] + 0x10, &s, sizeof s) || s.count < 1 || s.count > 9999) continue;
            const int item = ItemOf(read, main_base, names, s.name);
            if (item != kNoItem) out[KindOf(bag, s.category)].push_back({item, s.count, owner, owner >= 0 && s.slot > 0, s.name, bag, static_cast<int>(i / 2)});
        }
        return true;
    };
    for (const int bag : {kCommonBag, kEquipmentBag, kKeyBag, kRecipeBag})
        if (!take(bag, -1)) return std::nullopt;
    for (const int who : members)
        if (who >= 0 && who < kCommonBag && !take(who, who)) return std::nullopt;
    return out;
}

std::optional<std::array<int, kValues>> ReadItemValues(const MemRead& read, u64 main_base, ItemRows& rows, GameName name) {
    u64 manager = 0, table = 0;
    Array list{};
    if (!Manager(read, main_base, &manager) || !Ptr(read, manager + 0x38, &table) || !read(table + 0x40, &list, sizeof list)) return std::nullopt;
    if (list.data != rows.data || list.count != rows.count) {
        struct Row {
            std::uint32_t name, number;
            u64 at, next;
        };
        if (!list.data || list.count < 1 || list.count > 10000) return std::nullopt;
        std::vector<Row> all(static_cast<std::size_t>(list.count));
        if (!read(list.data, all.data(), all.size() * sizeof(Row))) return std::nullopt;
        rows = {list.data, list.count, {}};
        for (const auto& r : all) rows.at.emplace(std::pair{r.name, r.number}, r.at);
    }
    const auto it = rows.at.find({name.name, name.number});
    std::int32_t own[2], adds[9];
    if (it == rows.at.end() || it->second < 0x1000000 || !read(it->second + 0x98, own, sizeof own) || !read(it->second + 0xB8, adds, sizeof adds)) return std::nullopt;
    std::array<int, kValues> out{};
    out[kAttack] = own[0], out[kDefence] = own[1];
    constexpr Value Order[9]{kStrength, kResilience, kDeftness, kAgility, kMight, kMending, kMaxHp, kMaxMp, kCharm};
    for (std::size_t i = 0; i < 9; ++i) out[Order[i]] = adds[i];
    for (const int v : out)
        if (v < -999 || v > 999) return std::nullopt;
    return out;
}

} // namespace dq11
