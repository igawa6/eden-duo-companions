// SPDX-License-Identifier: GPL-3.0-or-later
// Dragon Quest Builders 2 companion: everything that looks at the game. Read-only throughout --
// nothing in this module can write to game memory or to a save.
//
// Field offsets come from public research: turtle-insect/DQB2 (GPL-3.0; save layout and the PC
// cheat table), and the public Switch cheat codes for 1.7.0, 1.7.1a and 1.7.3. Name, level, gear,
// island and maps were found by lining up a real 1.7.3 save with live memory. Where the pointer to
// the player's data sits is found at runtime and accepted only when every field behind it is in
// range (see Locate / Validate). Item names are copied from the running game (see Names).
#pragma once
#include "core/mods/dsmod_module_abi.h"
#include "core/mods/dsmod_module_extensions.h"
#include "core/mods/modules/dsmod_module_sdk.h"
#include "dqb2_map.h"
#include "dqb2_names.h"
#include <array>
#include <iterator>
#include <mutex>
#include <string>
#include <vector>

namespace dqb2 {
using namespace dsmod_sdk::int_types;

inline constexpr u32 ItemCount = std::size(ItemGroup);
inline constexpr int GroupCount = std::size(GroupNames);
static_assert(std::size(ItemText) == ItemCount);

struct Slot {
    u16 id{};
    u16 count{};
};
inline constexpr int MapIslands = 24;
inline constexpr int CarrySlots = 15, BagSlots = 420, AllSlots = CarrySlots + BagSlots;

struct Row {
    u16 id{};
    u32 count{};
    bool carried{};
    int order{};
};
enum class Sort { Bag, Name, Most, Count };
enum class Scope { All, Carried, Bag };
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
    u64 SlotOffset() const { return slot_offset; }
    // Draws one "module:dqb2:map/<n>" picture. Called from the host's picture worker.
    bool LoadMap(const std::string& key, Picture& out);
    const Names& ItemNames() const { return names; }

private:
    struct Live {
        u32 hp{}, max_hp{}, hunger{}, exp{};
        float x{}, y{}, z{}, time{}, stamina{};
        s64 gratitude{};
        u32 attack{}, defense{}, level{};
        std::string name;
        u16 weapon{}, hammer{}, shield{}, armour{};
        u32 island{}; // the game's own number, 1 is the Isle of Awakening
    };
    bool Validate(const EdenDsmodHostApi& h, u64 base, Live& out, bool acquiring) const;
    bool ReadSlots(const EdenDsmodHostApi& h, u64 base, std::array<Slot, AllSlots>& out) const;
    bool TrySlot(const EdenDsmodHostApi& h, u64 address);
    void Locate(const EdenDsmodHostApi& h);
    void Lose();
    void ReadAttack(const EdenDsmodHostApi& h);
    void ReadBuilder(const EdenDsmodHostApi& h);
    void Publish(const EdenDsmodHostApi& h);
    void UpdateMap(const EdenDsmodHostApi& h);
    void PublishMap(const EdenDsmodHostApi& h);
    void PublishBag(const EdenDsmodHostApi& h, const char* page);

    bool ready{};
    u64 slot_offset{}, owner{}, base{};
    Live live{};
    std::array<Slot, AllSlots> slots{};
    int bad_samples{}, slot_timer{};
    Names names;

    // Scan progress: byte offset from main's start, and which pass this is.
    u64 cursor{};
    int pass{}, rest{};
    u64 last_tried{};

    Filter filter;
    std::vector<Row> rows;
    bool rows_dirty = true;
    s64 list_epoch{};
    // The map. A new picture is asked for under a new number and shown once it has been drawn, so the
    // page never blinks. The lock is for what the picture worker touches.
    struct Sheet {
        int number{};
        MapView view;
    };
    bool ReadMap(const EdenDsmodHostApi& h, int index, Tiles& out) const;
    bool SeenHere(const EdenDsmodHostApi& h, int index) const;
    int MapIndex(const EdenDsmodHostApi& h) const;
    std::mutex map_lock;
    Tiles map_tiles{};
    Sheet map_next;
    int map_drawn{};
    Sheet map_shown;
    u64 map_hash{};
    int map_count{}, map_timer{}, map_wait{}, map_settle{};
    bool map_ok{};
    int close_types{}; // samples left of the signal that closes the type page after a pick
};
} // namespace dqb2
