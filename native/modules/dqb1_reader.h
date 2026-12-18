// SPDX-License-Identifier: GPL-3.0-or-later
// Dragon Quest Builders companion: everything that looks at the game. Read-only throughout --
// nothing in this module can write to game memory or to a save.
//
// Field offsets: position, hit points, hunger, attack, defence and carried items are in the public
// Switch cheat codes for this build; the stored items follow turtle-insect's save editor (GPL-3.0).
// Name and worn gear were found by comparing live memory with the game's own Status and Equipment
// pages. Item names are copied from the running game (see Names).
#pragma once
#include "core/mods/dsmod_module_abi.h"
#include "core/mods/dsmod_module_extensions.h"
#include "core/mods/modules/dsmod_module_sdk.h"
#include "dqb1_map.h"
#include "dqb1_names.h"
#include <array>
#include <iterator>
#include <string>
#include <vector>

namespace dqb1 {
using namespace dsmod_sdk::int_types;

inline constexpr u32 ItemCount = std::size(ItemGroup);
inline constexpr int GroupCount = std::size(GroupNames);
static_assert(std::size(ItemText) == ItemCount);

struct Slot {
    u16 id{};
    u16 count{}; // for gear: how much wear it has left
};
// In the game's own order in memory: 15 items and 16 pieces of gear on you, then the coffer's 192 and 64.
inline constexpr int CarrySlots = 15, GearSlots = 16, CofferSlots = 192, CofferGear = 64;
inline constexpr int OnYou = CarrySlots + GearSlots, Stored = CofferSlots + CofferGear, AllSlots = OnYou + Stored;
inline constexpr bool IsGear(int slot) {
    return (slot >= CarrySlots && slot < OnYou) || slot >= OnYou + CofferSlots;
}
// What is worn: five weapons or tools, then armour, shield and two accessories.
inline constexpr int Tools = 5, WornSlots = 9;

struct Row {
    u16 id{};
    u32 count{};
    bool carried{};
    int order{};
};
enum class Sort { Bag, Name, Most, Count };
enum class Scope { All, Carried, Stored };
struct Filter {
    std::string query; // upper-case ASCII letters, digits and spaces, as typed on the keyboard page
    int group = 0;
    Sort sort = Sort::Bag;
    Scope scope = Scope::All;
};
std::vector<Row> BuildRows(const std::array<Slot, AllSlots>& slots, const Filter& filter, const Names& names);

class Reader {
public:
    void Sample(const EdenDsmodHostApi& host);
    bool Action(const char* action, s64 argument);
    bool Ready() const { return ready; }
    const Names& ItemNames() const { return names; }
    // Draws one "module:dqb1:map/<n>" picture. Called from the host's picture worker.
    bool LoadMap(const std::string& key, Picture& out) { return map.Load(key, out); }

private:
    struct Live {
        u32 hp{}, max_hp{}, hunger{}, max_hunger{};
        float x{}, y{}, z{};
        u32 attack{}, defense{};
        std::string name;
        std::array<u16, WornSlots> worn{}; // item ids, 0 for an empty slot
        bool operator==(const Live&) const = default;
    };
    bool Find(const EdenDsmodHostApi& h, u64& owner, u64& base) const;
    bool ReadLive(const EdenDsmodHostApi& h, u64 base, Live& out, bool acquiring) const;
    bool ReadSlots(const EdenDsmodHostApi& h, u64 base, std::array<Slot, AllSlots>& out) const;
    void Publish(const EdenDsmodHostApi& h);
    void PublishBag(const EdenDsmodHostApi& h, const char* page);

    bool ready{};
    u64 owner{}, base{};
    Live live{};
    std::array<Slot, AllSlots> slots{};
    int bad_samples{}, slot_timer{};
    Names names;
    IslandMap map;

    Filter filter;
    std::vector<Row> rows;
    bool rows_dirty = true;
    s64 list_epoch{};
    int close_types{}; // samples left of the signal that closes the type page after a pick
};
} // namespace dqb1
