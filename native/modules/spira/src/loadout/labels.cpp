#include "labels.h"

#include <cstddef>

namespace spira::loadout {
namespace {
// Inventory IDs are independent of the order the player sorts their bag.
// The two games share the first sixteen recovery items and several small
// runs of consumables. Look up by game first outside that common prefix.
constexpr const char* recovery[] = {
    "Potion", "Hi-Potion", "X-Potion", "Mega-Potion", "Ether", "Turbo Ether",
    "Phoenix Down", "Mega Phoenix", "Elixir", "Megalixir", "Antidote", "Soft",
    "Eye Drops", "Echo Screen", "Holy Water", "Remedy"
};
constexpr const char* ice[] = {"Antarctic Wind", "Arctic Wind", "Ice Gem"};
constexpr const char* fire[] = {"Bomb Fragment", "Bomb Core", "Fire Gem"};
constexpr const char* storm[] = {"Electro Marble", "Lightning Marble", "Lightning Gem",
                                  "Fish Scale", "Dragon Scale", "Water Gem"};
constexpr const char* other[] = {"Shadow Gem", "Shining Gem", "Blessed Gem", "Supreme Gem",
                                  "Poison Fang", "Silver Hourglass", "Gold Hourglass", "Candle of Life"};
constexpr const char* support[] = {
    "Chocobo Feather", "Chocobo Wing", "Lunar Curtain", "Light Curtain", "Star Curtain",
    "Healing Spring", "Mana Spring", "Stamina Spring", "Soul Spring"
};
constexpr const char* x_use[] = {"Power Distiller", "Mana Distiller", "Speed Distiller", "Ability Distiller",
                                 "Al Bhed Potion", "Healing Water", "Tetra Elemental"};
constexpr const char* x_bombs[] = {"Grenade", "Frag Grenade", "Sleeping Powder",
                                   "Dream Powder", "Silence Grenade", "Smoke Bomb"};
constexpr const char* x_rare[] = {"Petrify Grenade", "Farplane Shadow", "Farplane Wind",
                                  "Designer Wallet", "Dark Matter"};
constexpr const char* x_power[] = {"Purifying Salt", "Stamina Tablet", "Mana Tablet", "Twin Stars",
                                   "Stamina Tonic", "Mana Tonic", "Three Stars"};
constexpr const char* x_grid[] = {
    "Power Sphere", "Mana Sphere", "Speed Sphere", "Ability Sphere", "Fortune Sphere",
    "Attribute Sphere", "Special Sphere", "Skill Sphere", "Wht Magic Sphere", "Blk Magic Sphere",
    "Master Sphere", "Lv. 1 Key Sphere", "Lv. 2 Key Sphere", "Lv. 3 Key Sphere", "Lv. 4 Key Sphere",
    "HP Sphere", "MP Sphere", "Strength Sphere", "Defense Sphere", "Magic Sphere",
    "Magic Def Sphere", "Agility Sphere", "Evasion Sphere", "Accuracy Sphere", "Luck Sphere",
    "Clear Sphere", "Return Sphere", "Friend Sphere", "Teleport Sphere", "Warp Sphere"
};
constexpr const char* x_tools[] = {
    "Map", "Rename Card", "Musk", "Hypello Potion", "Shining Thorn", "Pendulum",
    "Amulet", "Door to Tomorrow", "Wings to Discovery", "Gambler's Spirit",
    "Underdog's Secret", "Winning Formula"
};
constexpr const char* x2_bombs[] = {
    "Budget Grenade", "Grenade", "L-Bomb", "M-Bomb", "S-Bomb", "Sleep Grenade",
    "Silence Grenade", "Dark Grenade", "Petrify Grenade"
};
constexpr const char* x2_power[] = {
    "Dispel Tonic", "Stamina Tablet", "Mana Tablet", "Stamina Tonic", "Mana Tonic",
    "Twin Stars", "Three Stars", "Hero Drink", "Gysahl Greens", "Sylkis Greens",
    "Mimett Greens", "Pahsana Greens"
};

constexpr const char* accessories[] = {
    "Iron Bangle", "Titanium Bangle", "Mythril Bangle", "Crystal Bangle",
    "Silver Bracer", "Gold Bracer", "Rune Bracer", "Wristband",
    "Power Wrist", "Hyper Wrist", "Power Gloves", "Kaiser Knuckles",
    "Mythril Gloves", "Diamond Gloves", "Crystal Gloves", "Amulet",
    "Tarot Card", "Talisman", "Pixie Dust", "Crystal Ball",
    "Defense Veil", "Mystery Veil", "Oath Veil", "Gauntlets",
    "Muscle Belt", "Black Belt", "Champion Belt", "Tiara",
    "Circlet", "Hypno Crown", "Regal Crown", "Rabite's Foot",
    "Fiery Gleam", "Red Ring", "NulBlaze Ring", "Crimson Ring",
    "Icy Gleam", "White Ring", "NulFrost Ring", "Snow Ring",
    "Lightning Gleam", "Yellow Ring", "NulShock Ring", "Ochre Ring",
    "Watery Gleam", "Blue Ring", "NulTide Ring", "Cerulean Ring",
    "Bloodlust", "Wring", "Black Ring", "Freezerburn",
    "Sublimator", "Electrocutioner", "Short Circuit", "Tetra Gloves",
    "Tetra Bracelet", "Tetra Band", "Tetra Guard", "Mortal Shock",
    "Stone Shock", "Dream Shock", "Mute Shock", "Blind Shock",
    "Venom Shock", "Chaos Shock", "Fury Shock", "Lag Shock",
    "System Shock", "Angel Earrings", "Gold Anklet", "Twist Headband",
    "White Cape", "Silver Glasses", "Star Pendant", "Black Choker",
    "Potpourri", "Gris-Gris Bag", "Pearl Necklace", "Pretty Orb",
    "Dragonfly Orb", "Beaded Brooch", "Glass Buckle", "Faerie Earrings",
    "Kinesis Badge", "Safety Bit", "Ribbon", "Wall Ring",
    "Favorite Outfit", "Lure Bracer", "Regen Bangle", "Haste Bangle",
    "Moon Bracer", "Shining Bracer", "Star Bracer", "Defense Bracer",
    "Recovery Bracer", "Speed Bracer", "Sword Lore", "Bushido Lore",
    "Arcane Lore", "Nature's Lore", "Black Lore", "White Lore",
    "Sword Tome", "Bushido Tome", "Nature's Tome", "Arcane Tome",
    "White Tome", "Black Tome", "Sprint Shoes", "AP Egg",
    "Cat's Bell", "Wizard Bracelet", "Charm Bangle", "Gold Hairpin",
    "Soul of Thamasa", "Heady Perfume", "Shmooth Shailing", "Key to Success",
    "Minerva's Plate", "Adamantite", "Force of Nature", "Cat Nip",
    "Iron Duke", "Ragnarok", "Enterprise", "Invincible"
};

constexpr const char* passives[] = {
    "Sensor", "First Strike", "Initiative", "Counterattack", "Evade & Counter",
    "Magic Counter", "Magic Booster", "Alchemy", "Auto-Potion", "Auto-Med",
    "Auto-Phoenix", "Piercing", "Half MP Cost", "One MP Cost", "Double Overdrive",
    "Triple Overdrive", "SOS Overdrive", "Overdrive to AP", "Double AP", "Triple AP",
    "No AP", "Pickpocket", "Master Thief", "Break HP Limit", "Break MP Limit",
    "Break Damage Limit", "Gillionaire", "HP Stroll", "MP Stroll", "No Encounters"
};
constexpr const char* protection[] = {
    "Confuseproof", "Confuse Ward", "Berserkproof", "Berserk Ward", "Curseproof",
    "Curse Ward", "Auto-Shell", "Auto-Protect", "Auto-Haste", "Auto-Regen",
    "Auto-Reflect", "SOS Shell", "SOS Protect", "SOS Haste", "SOS Regen", "SOS Reflect",
    "SOS NulTide", "SOS NulFrost", "SOS NulShock", "SOS NulBlaze"
};

template<std::size_t N>
std::string at(const char* const (&values)[N], unsigned index) {
    return index < N ? values[index] : "";
}

std::string x_item(unsigned i) {
    if (i < 23) return at(x_use, i - 16);
    if (i < 26) return at(ice, i - 23);
    if (i < 29) return at(fire, i - 26);
    if (i < 35) return at(storm, i - 29);
    if (i < 41) return at(x_bombs, i - 35);
    if (i < 49) return at(other, i - 41);
    if (i < 54) return at(x_rare, i - 49);
    if (i < 63) return at(support, i - 54);
    if (i < 70) return at(x_power, i - 63);
    if (i < 100) return at(x_grid, i - 70);
    return at(x_tools, i - 100);
}

std::string x2_item(unsigned i) {
    if (i < 25) return at(x2_bombs, i - 16);
    if (i < 28) return at(fire, i - 25);
    if (i < 31) return at(ice, i - 28);
    if (i < 37) return at(storm, i - 31);
    if (i < 45) return at(other, i - 37);
    if (i == 45) return "Farplane Shadow";
    if (i == 46) return "Dark Matter";
    if (i < 56) return at(support, i - 47);
    return at(x2_power, i - 56);
}

std::string accessory_info(unsigned i) {
    constexpr const char* stats[] = {
        "Max HP +20%", "Max HP +40%", "Max HP +60%", "Max HP +100%",
        "Max MP +40%", "Max MP +60%", "Max MP +100%", "Strength +10",
        "Strength +20", "Strength +30", "Strength +40", "Strength +50",
        "Defense +20", "Defense +40", "Defense +60", "Magic +10",
        "Magic +20", "Magic +30", "Magic +40", "Magic +50",
        "Magic defense +20", "Magic defense +40", "Magic defense +60",
        "Strength and defense +5", "Strength and defense +10",
        "Strength and defense +20", "Strength and defense +40",
        "Magic and magic defense +5", "Magic and magic defense +10",
        "Magic and magic defense +20", "Magic and magic defense +40", "Luck +100"
    };
    if (i < 32) return at(stats, i);
    if (i < 48) {
        constexpr const char* elements[] = {"Fire", "Ice", "Lightning", "Water"};
        return std::string(elements[(i - 32) / 4]) + " affinity";
    }
    if (i >= 59 && i <= 68) return "Adds a status effect to attacks";
    if (i >= 69 && i <= 86) return "Protection from status effects";
    if (i >= 98 && i <= 109) return "Grants a command while equipped";
    return {};
}
} // namespace

std::string name(Game game, const Item& item) {
    if (item.id < 0x2000 || (game != Game::X && game != Game::X2)) return {};
    const auto i = unsigned(item.id - 0x2000);
    if (i < 16) return at(recovery, i);
    return game == Game::X ? x_item(i) : x2_item(i);
}

std::string name(Game game, const Gear& g) {
    if (game == Game::X2 && g.kind == Kind::Accessory && g.id >= 0x9000)
        return at(accessories, g.id - 0x9000);
    if (game != Game::X || g.kind == Kind::Accessory || g.character >= 7 ||
        g.id < 0x5000 || g.id > 0x50a9) return {};
    // The localized table normally supplies the full name. With no matching
    // archive, identify ordinary starting pieces and distinguish other gear
    // by kind and its real position in the equipment list.
    constexpr const char* plain[] = {
        "Longsword", "Staff", "Dull Blade", "Spear", "Official Ball", "Moogle", "Claw"
    };
    constexpr const char* armor[] = {
        "Buckler", "Ring", "Bracer", "Armlet", "Armguard", "Bangle", "Targe"
    };
    const auto i = g.id - 0x5000;
    if (g.kind == Kind::Weapon) {
        if (i == 1) return g.character == 0 ? "Brotherhood" : plain[g.character];
        if (i == 69) {
            constexpr const char* starter[] = {"Slasher", "Spiked Rod", "Katana", "Harpoon",
                                               "Center Forward", "Stinger Mog", "Barbed Knuckles"};
            return starter[g.character];
        }
        if (i == 14 || i == 17 || i == 18 || (i >= 70 && i <= 73)) return plain[g.character];
    } else if (i == 110 || i == 157 || i >= 159) return armor[g.character];
    constexpr const char* weapon_type[] = {"Sword", "Staff", "Blade", "Spear", "Ball", "Doll", "Claw"};
    constexpr const char* armor_type[] = {"Shield", "Ring", "Bracer", "Armlet", "Armguard", "Bangle", "Targe"};
    const auto type = g.kind == Kind::Weapon ? weapon_type[g.character] : armor_type[g.character];
    return std::string(type) + " " + std::to_string(g.slot + 1);
}

std::string ability(Game game, uint16_t id) {
    if (game != Game::X || id < 0x8000 || id > 0x8080) return {};
    const auto i = unsigned(id - 0x8000);
    if (i < 30) return at(passives, i);
    if (i < 78) {
        constexpr const char* effects[] = {
            "Fire", "Ice", "Lightning", "Water", "Death", "Zombie",
            "Stone", "Poison", "Sleep", "Silence", "Dark", "Slow"
        };
        constexpr const char* elemental[] = {"strike", " Ward", "proof", " Eater"};
        constexpr const char* status[] = {"strike", "touch", "proof", " Ward"};
        const auto row = (i - 30) / 4, variant = (i - 30) % 4;
        return std::string(effects[row]) + (row < 4 ? elemental[variant] : status[variant]);
    }
    if (i < 98) return at(protection, i - 78);
    if (i < 122) {
        constexpr const char* stats[] = {"Strength", "Magic", "Defense", "Magic Def", "HP", "MP"};
        constexpr int base[] = {3, 5, 10, 20}, pools[] = {5, 10, 20, 30};
        const auto row = (i - 98) / 4, variant = (i - 98) % 4;
        return std::string(stats[row]) + " +" +
               std::to_string(row < 4 ? base[variant] : pools[variant]) + "%";
    }
    constexpr const char* special[] = {"Capture", "Aeon Immunities", "Distill Power",
        "Distill Mana", "Distill Speed", "Distill Ability", "Ribbon"};
    return at(special, i - 122);
}

std::string detail(Game game, const Item& item) {
    if (name(game, item).empty()) return {};
    const unsigned i = item.id - 0x2000;
    constexpr const char* help[] = {
        "Restores HP to one ally", "Restores more HP to one ally", "Fully restores one ally's HP",
        "Restores HP to the party", "Restores MP to one ally", "Restores more MP to one ally",
        "Revives one ally", "Revives fallen allies", "Restores HP and MP to one ally",
        "Restores HP and MP to the party", "Cures poison", "Cures petrification",
        "Cures darkness", "Cures silence", "Removes curse", "Cures several status effects"
    };
    if (i == 0) return "One ally gains 200 HP";
    if (i == 14) return game == Game::X ? "Cures Zombie and Curse" :
                                          "Cures Curse, Itchy and Pointless";
    if (game == Game::X) {
        if (i == 1) return "One ally gains 1,000 HP";
        if (i == 3) return "Each ally gains 2,000 HP";
        if (i == 4) return "One ally gains 100 MP";
        if (i == 5) return "One ally gains 500 MP";
    }
    if (i < 16) return at(help, i);
    if (game == Game::X) {
        if (i < 20) return "Changes the type of sphere an enemy drops";
        if (i == 20) return "Party HP +1,000. Cures poison, silence and petrification";
        if (i == 21) return "Heals the party for up to 9,999 HP per ally";
        if (i == 22) return "Heals the party and guards against four elements";
        if (i < 35) {
            constexpr const char* types[] = {"Ice", "Fire", "Lightning", "Water"};
            const auto type = types[(i - 23) / 3];
            return std::string(type) + ((i - 23) % 3 == 2 ? " damage over five hits" :
                                                            " damage to one enemy");
        }
        static constexpr const char* attacks[] = {
            "Hits the enemy group", "Hits the enemy group and inflicts Armor Break",
            "Damages one enemy and inflicts Sleep", "Damages enemies and inflicts Sleep",
            "Damages enemies and inflicts Silence", "Damages enemies and inflicts Darkness",
            "Cuts enemy HP in half", "Non-elemental damage to one enemy",
            "Heavy non-elemental damage to one enemy", "Heavy non-elemental damage to enemies",
            "Damages and poisons one enemy", "Inflicts Slow on one enemy",
            "Damages enemies and inflicts Slow", "Inflicts Doom on one enemy",
            "Petrifies the enemy group", "Attempts instant death on one enemy",
            "Attempts instant death on the enemy group", "For customization and mixing",
            "Heavy non-elemental damage to enemies"
        };
        if (i < 54) return at(attacks, i - 35);
        constexpr const char* boosts[] = {
            "Haste for one ally", "Haste for the party", "Shell for one ally",
            "Protect for one ally", "Reflect for one ally", "Regen for one ally",
            "Drains MP", "Drains HP", "Drains HP and MP", "Damages one enemy and removes buffs",
            "Doubles one ally's maximum HP", "Doubles one ally's maximum MP",
            "One ally spends no MP", "Doubles the party's maximum HP",
            "Doubles the party's maximum MP", "The party spends no MP"
        };
        if (i < 70) return at(boosts, i - 54);
        if (i < 81) return "Activates a Sphere Grid node";
        if (i < 85) return "Opens a level " + std::to_string(i - 80) + " lock on the Sphere Grid";
        if (i < 95) return "Adds a stat node to an empty Sphere Grid space";
        if (i == 95) return "Clears a stat node on the Sphere Grid";
        if (i < 100) return "Moves a character on the Sphere Grid";
        if (i == 100) return "World map";
        if (i == 101) return "Changes an aeon's name";
        return "Customization material";
    }
    if (i < 47) return "Battle item";
    if (i < 64) return "Combat support";
    return "Chocobo greens";
}

std::string detail(Game game, const Gear& gear) {
    if (name(game, gear).empty()) return {};
    if (game == Game::X) return "Equipment slot " + std::to_string(gear.slot + 1);
    const auto effect = accessory_info(gear.id - 0x9000);
    if (!effect.empty()) return effect;
    return gear.wearer >= 0 ? "Accessory slot " + std::to_string(gear.slot + 1) :
                              "Accessory in the party bag";
}
} // namespace spira::loadout
