#pragma once
#include <cstdint>

namespace spira::loadout {

// IDs retain their game-specific namespace. No guest pointer or text is
// carried across threads. An empty bag is distinct from a failed sample.
struct Item {
    uint16_t id = 0;
    uint8_t quantity = 0;

    bool operator==(const Item& other) const {
        return id == other.id && quantity == other.quantity;
    }
};

enum class Kind : uint8_t { Weapon, Armor, Accessory };
struct Gear {
    uint16_t id = 0;
    Kind kind = Kind::Weapon;
    uint8_t quantity = 0;
    int8_t wearer = -1, owner = -1; // Current Frame::party index, or absent.
    uint8_t slots = 0;
    uint16_t abilities[4]{}; // A zero entry denotes an empty slot.
    uint8_t character = 0; // X's weapon and armor names depend on the character.
    uint8_t slot = 0;      // Original inventory slot or X-2 accessory position.

    bool operator==(const Gear& other) const {
        if (id != other.id || kind != other.kind || quantity != other.quantity ||
            wearer != other.wearer || owner != other.owner || slots != other.slots ||
            character != other.character || slot != other.slot) return false;
        for (int i = 0; i < 4; ++i)
            if (abilities[i] != other.abilities[i]) return false;
        return true;
    }
};

struct Snapshot {
    bool items_known = false, gear_known = false;
    int item_count = 0, gear_count = 0;
    Item items[256]{};
    Gear gear[256]{};
    uint16_t wearers = 0; // Eligible Frame::party indices, including unarmed members.

    bool operator==(const Snapshot& other) const {
        if (items_known != other.items_known || gear_known != other.gear_known ||
            wearers != other.wearers || item_count != other.item_count || gear_count != other.gear_count) return false;
        for (int i = 0; i < item_count; ++i)
            if (!(items[i] == other.items[i])) return false;
        for (int i = 0; i < gear_count; ++i)
            if (!(gear[i] == other.gear[i])) return false;
        return true;
    }
    bool operator!=(const Snapshot& other) const { return !(*this == other); }
};
} // namespace spira::loadout
