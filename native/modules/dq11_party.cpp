// See dq11_party.h.
#include "dq11_party.h"

#include <algorithm>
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
template <class T> T At(std::span<const u8> bytes, std::size_t at) {
    T v{};
    std::memcpy(&v, bytes.data() + at, sizeof v);
    return v;
}

std::string Text(const MemRead& read, const Array& s) {
    std::string out;
    if (s.count < 2 || s.count > 40 || s.room < s.count || !s.data) return out;
    std::vector<std::uint32_t> t(static_cast<std::size_t>(s.count));
    if (!read(s.data, t.data(), t.size() * 4) || t.back() != 0) return out;
    t.pop_back();
    for (const auto c : t) {
        if (c < 0x20 || c > 0x10FFFF || (c >= 0xD800 && c < 0xE000)) return {};
        if (c < 0x80) {
            out += static_cast<char>(c);
        } else if (c < 0x800) {
            out += static_cast<char>(0xC0 | c >> 6), out += static_cast<char>(0x80 | (c & 63));
        } else {
            if (c < 0x10000) out += static_cast<char>(0xE0 | c >> 12);
            else out += static_cast<char>(0xF0 | c >> 18), out += static_cast<char>(0x80 | (c >> 12 & 63));
            out += static_cast<char>(0x80 | (c >> 6 & 63)), out += static_cast<char>(0x80 | (c & 63));
        }
    }
    return out;
}

struct Worn {
    std::uint32_t name, number;
    u8 slot, junk[7]; // (the game leaves whatever was there behind the slot)
};
static_assert(sizeof(Worn) == 16);

int Gear(const MemRead& read, u64 main_base, std::map<std::uint32_t, std::string>& names, const Worn& w) {
    auto it = names.find(w.name);
    if (it == names.end()) {
        const auto name = NameOf(read, main_base, w.name);
        if (!name) return kSlotUnknown;
        it = names.emplace(w.name, *name).first;
    }
    if (it->second == "None" && w.number == 0) return kSlotEmpty;
    // "W_SWD_1045" is kept as the name W_SWD and the number 1045 + 1; "W_SWD_0045" is a name of its own
    return FindGear(w.number ? it->second + "_" + std::to_string(w.number - 1) : it->second);
}

/// A companion, or nothing if the numbers do not make sense. `joined`: with the party, though perhaps not in it now.
std::optional<Member> ReadCompanion(const MemRead& read, u64 main_base, std::map<std::uint32_t, std::string>& names, u64 at, bool* joined) {
    std::array<u8, 0x660> b{};
    if (!read(at + 0x40, b.data() + 0x40, b.size() - 0x40)) return std::nullopt;
    Member m;
    m.who = b[0x75];
    m.level = At<std::int32_t>(b, 0x78), m.hp = At<std::int32_t>(b, 0x7C), m.mp = At<std::int32_t>(b, 0x80);
    m.exp = At<std::int32_t>(b, 0xB0), m.skill_points = At<std::int32_t>(b, 0xB4);
    if (m.who >= kMembers || m.level < 1 || m.level > 99 || m.hp < 0 || m.hp > 9999 || m.mp < 0 || m.mp > 9999 || m.exp < 0 || m.skill_points < 0) return std::nullopt;
    const bool totals = At<std::int32_t>(b, 0x5EC + 4 * kMaxHp) > 0; // (not worked out yet: his own values and the seeds')
    for (int v = 0; v < kValues; ++v) {
        const std::size_t own = static_cast<std::size_t>(v < 9 ? v : v == kAttack ? kStrength : kResilience) * 4;
        m.values[static_cast<std::size_t>(v)] = totals ? At<std::int32_t>(b, 0x5EC + 4 * static_cast<std::size_t>(v)) : At<std::int32_t>(b, 0x84 + own) + At<std::int32_t>(b, 0x1A0 + own);
        if (m.values[static_cast<std::size_t>(v)] < 0 || m.values[static_cast<std::size_t>(v)] > 9999) return std::nullopt;
    }
    m.name = Text(read, At<Array>(b, 0x40));
    m.worn.fill(kSlotEmpty);
    const auto worn = At<Array>(b, 0x5D8);
    if (worn.count > 0 && worn.count <= 16 && worn.data) {
        std::vector<Worn> list(static_cast<std::size_t>(worn.count));
        if (read(worn.data, list.data(), list.size() * sizeof(Worn)))
            for (const auto& w : list)
                if (w.slot >= 1 && w.slot <= kSlots) m.worn[static_cast<std::size_t>(w.slot - 1)] = Gear(read, main_base, names, w);
    }
    *joined = b[0x651] == 1 && b[0x653] == 0;
    return m;
}
} // namespace

std::optional<Party> ReadParty(const MemRead& read, u64 main_base, std::map<std::uint32_t, std::string>& names) {
    u64 engine = 0, instance = 0, player = 0;
    Array all{}, now{};
    Party party;
    if (!Ptr(read, main_base + kGEngine, &engine) || !Ptr(read, engine + 0xC90, &instance) || !Ptr(read, instance + 0x128, &player) ||
        !read(player + 0xF0, &all, sizeof all) || !read(player + 0x100, &now, sizeof now) || !read(player + 0xC0, &party.gold, 4))
        return std::nullopt;
    if (all.count != kMembers || !all.data || now.count < 1 || now.count > kMembers || !now.data || party.gold < 0) return std::nullopt;
    std::array<u64, kMembers> at{};
    std::vector<u8> order(static_cast<std::size_t>(now.count));
    if (!read(all.data, at.data(), sizeof at) || !read(now.data, order.data(), order.size())) return std::nullopt;
    std::array<std::optional<Member>, kMembers> who;
    std::array<bool, kMembers> joined{};
    for (const u64 a : at) {
        bool with = false;
        if (a < 0x1000000 || a % 8) continue;
        if (auto m = ReadCompanion(read, main_base, names, a, &with)) {
            const auto i = static_cast<std::size_t>(m->who);
            joined[i] = with, who[i] = std::move(m);
        }
    }
    const auto take = [&](std::size_t i) {
        if (i < who.size() && who[i]) party.members.push_back(std::move(*who[i])), who[i].reset();
    };
    for (const u8 i : order) take(i);
    for (std::size_t i = 0; i < who.size(); ++i)
        if (joined[i]) take(i);
    if (party.members.empty()) return std::nullopt;
    return party;
}

int FindGear(std::string_view id) {
    const auto* end = std::end(kGear);
    const auto* it = std::lower_bound(std::begin(kGear), end, id, [](const GearPin& g, std::string_view v) { return std::string_view(g.id) < v; });
    return it != end && it->id == id ? static_cast<int>(it - std::begin(kGear)) : kSlotUnknown;
}

std::vector<int> ParseLevels(std::span<const u8> file) {
    constexpr std::size_t First = 45, Row = 80, Levels = 99, Exp = 12;
    std::vector<int> out;
    if (file.size() != First + Row * Levels + 4) return out;
    for (std::size_t i = 0; i < Levels; ++i) {
        out.push_back(At<std::int32_t>(file, First + Row * i + Exp));
        if (i ? out[i] <= out[i - 1] : out[i] != 0) return {};
    }
    return out;
}

int ToNext(const Member& member, std::span<const int> levels) {
    const auto next = static_cast<std::size_t>(member.level); // (level 1 is the first)
    return next < levels.size() ? std::max(0, levels[next] - member.exp) : -1;
}

} // namespace dq11
