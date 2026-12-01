// SPDX-FileCopyrightText: Copyright 2026 Eden DSMod fork
// SPDX-License-Identifier: GPL-3.0-or-later

// The Legend of Zelda: Tears of the Kingdom (Title 0100F2C0115B6000)
// Real-time Purah Pad Dual Screen Companion module:
//   - Connects to gmd::GameDataMgr -> gmd::ChangeableDataStore on game versions 1.2.0 and 1.4.3
//   - Live PlayerStatus: Position (X, Y, Z), Hearts, MaxHearts, ExtraHearts, Gloom BreakHearts,
//     Stamina, MaxStamina, Zonai Battery Energy, Rupees
//   - Live Equipped Gear & Full Pouch Inventory (Weapons, Bows, Arrows, Shields, Armor,
//     Materials, Food, Zonai Devices, Key Items) with RomFS MSBT localized names & icons
//   - Live 3-Layer Interactive Map (Surface, Sky, Depths) with real extracted TOTK markers
//   - Zero bundled assets: all maps, ability icons, UI icons and item textures are decoded
//     at runtime directly from the running game's RomFS via LoadImageCallback!

#include "core/mods/dsmod_module_abi.h"
#include "core/mods/dsmod_module_extensions.h"
#include "core/mods/modules/dsmod_module_sdk.h"
#include "totk_assets.h"
#include "totk_bonus_data.h"
#include "totk_boss_data.h"
#include "totk_korok_hashes.h"
#include "totk_bridge.h"
#include "totk_data.h"
#include "totk_combat_data.h"
#include "totk_extra_data.h"
#include "totk_i18n.h"
#include "totk_msbt.h"
#include "totk_quest_coords.h"
#include "totk_recipes.h"
#include "totk_warp_unlock.h"

#include <algorithm>
#include <array>
#include <atomic>
#include <cctype>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <memory>
#include <string>
#include <vector>

#if defined(__ANDROID__)
#include <android/log.h>
#define TOTK_LOG(...) __android_log_print(ANDROID_LOG_INFO, "TOTK_MOD", __VA_ARGS__)
#else
#define TOTK_LOG(...)
#endif

namespace {
using namespace dsmod_sdk::int_types;

constexpr u64 TitleId = UINT64_C(0x0100F2C0115B6000);

template <class T>
inline bool ReadGuest(const EdenDsmodHostApi& h, u64 addr, T& out) {
    return addr >= 0x10000 && addr <= UINT64_MAX - sizeof(T) &&
           h.read_memory &&
           (!h.is_mapped || h.is_mapped(h.userdata, addr, sizeof(T))) &&
           h.read_memory(h.userdata, addr, &out, sizeof(T));
}

template <class T>
inline bool WriteGuest(const EdenDsmodHostApi& h, u64 addr, const T& in) {
    return addr >= 0x10000 && addr <= UINT64_MAX - sizeof(T) &&
           h.write_memory &&
           (!h.is_mapped || h.is_mapped(h.userdata, addr, sizeof(T))) &&
           h.write_memory(h.userdata, addr, &in, sizeof(T));
}

inline bool ReadGuestBytes(const EdenDsmodHostApi& h, u64 addr, void* out, size_t sz) {
    return addr >= 0x10000 && addr <= UINT64_MAX - sz &&
           h.read_memory &&
           (!h.is_mapped || h.is_mapped(h.userdata, addr, sz)) &&
           h.read_memory(h.userdata, addr, out, sz);
}

inline bool WriteGuestBytes(const EdenDsmodHostApi& h, u64 addr, const void* in, size_t sz) {
    return addr >= 0x10000 && addr <= UINT64_MAX - sz &&
           h.write_memory &&
           (!h.is_mapped || h.is_mapped(h.userdata, addr, sz)) &&
           h.write_memory(h.userdata, addr, in, sz);
}

EdenDsmodBool SupportsBuild(const char* build_id) {
    if (!build_id || std::strlen(build_id) < 16) {
        return EDEN_DSMOD_FALSE;
    }
    static constexpr std::array<std::string_view, 2> kKnownBuilds = {
        "6F32C68DD3BC7D77", // 1.2.0
        "277178B7DBA1B6D4", // 1.4.3
    };
    const std::string_view prefix(build_id, 16);
    for (const auto known : kKnownBuilds) {
        bool eq = true;
        for (size_t i = 0; i < 16; ++i) {
            if (std::toupper(static_cast<unsigned char>(prefix[i])) != known[i]) {
                eq = false;
                break;
            }
        }
        if (eq) return EDEN_DSMOD_TRUE;
    }
    return EDEN_DSMOD_FALSE;
}

const totk_data::ItemInfo* FindItemInfo(const char* actor) {
    if (!actor || !actor[0]) {
        return nullptr;
    }
    size_t lo = 0;
    size_t hi = totk_data::kItemCount;
    while (lo < hi) {
        const size_t mid = lo + (hi - lo) / 2;
        const int cmp = std::strcmp(totk_data::kItems[mid].actor, actor);
        if (cmp == 0) {
            return &totk_data::kItems[mid];
        }
        if (cmp < 0) {
            lo = mid + 1;
        } else {
            hi = mid;
        }
    }
    return nullptr;
}

std::string GetFriendlyActorNameFr(const std::string& actor, const totk_data::ItemInfo* info) {
    if (info && info->name_fr && info->name_fr[0] != '\0' && std::strcmp(info->name_fr, actor.c_str()) != 0) {
        return info->name_fr;
    }
    if (actor.empty()) return {};
    // Strip _Capsule_A_01 or trailing variant codes to check base actor in kItems
    if (actor.find("_Capsule_") != std::string::npos) {
        std::string base = actor.substr(0, actor.find("_Capsule_"));
        const auto* binfo = FindItemInfo(base.c_str());
        if (binfo && binfo->name_fr && binfo->name_fr[0] != '\0' && std::strcmp(binfo->name_fr, base.c_str()) != 0) {
            return binfo->name_fr;
        }
        std::string cap = base + "_Capsule_A_01";
        const auto* cinfo = FindItemInfo(cap.c_str());
        if (cinfo && cinfo->name_fr && cinfo->name_fr[0] != '\0' && std::strcmp(cinfo->name_fr, cap.c_str()) != 0) {
            return cinfo->name_fr;
        }
    }
    if (actor.rfind("Animal_Fish_", 0) == 0) {
        const std::string item_act = std::string("Item_FishGet_") + actor.substr(12);
        if (const auto* finfo = FindItemInfo(item_act.c_str())) {
            if (finfo->name_fr && finfo->name_fr[0] && std::strcmp(finfo->name_fr, item_act.c_str()) != 0) {
                return finfo->name_fr;
            }
        }
    }
    if (actor.rfind("Animal_Insect_", 0) == 0) {
        const std::string item_act = std::string("Item_InsectGet_") + actor.substr(14);
        if (const auto* iinfo = FindItemInfo(item_act.c_str())) {
            if (iinfo->name_fr && iinfo->name_fr[0] && std::strcmp(iinfo->name_fr, item_act.c_str()) != 0) {
                return iinfo->name_fr;
            }
        }
    }
    const auto has = [&](const char* sub) {
        return actor.find(sub) != std::string::npos;
    };
    if (actor == "Item_Enemy_223") return "Aile géante de Reine gibdo";
    if (actor == "Item_Enemy_220") return "Mâchoire de Glagayla";
    if (actor == "Item_Enemy_221") return "Patte de Lithogohma";
    if (actor == "Item_Enemy_225") return "Noyau de Golemax";
    if (actor == "Item_Enemy_226") return "Noyau de Golemax amélioré";
    if (actor == "Item_Enemy_227") return "Noyau de Golemax ultime";
    if (has("RockParts") || has("Boulder") || has("Rock_")) {
        if (has("_L_") || has("Large")) return "Gros rocher";
        return "Rocher";
    }
    if (has("LiftRock") || has("Stone") || has("Pebble")) return "Pierre";
    if (has("Lava")) return "Roche volcanique";
    if (has("Luminous")) return "Gemme lumos";
    if (has("Icicle")) return "Stalactite de glace";
    if (has("Ice")) return "Bloc de glace";
    if (has("WoodWheel") || has("Wheel")) return "Roue en bois";
    if (has("WoodSail") || has("Sail")) return "Voile";
    if (has("WoodRaft")) return "Radeau";
    if (has("WoodBoard") || has("WoodSquare") || has("WoodRectangle")) return "Planche de bois";
    if (has("Log") || has("Tree")) return "Rondin de bois";
    if (has("Lumber") || has("Wood")) return "Poutre de bois";
    if (has("Barrel") || has("BombBarrel")) return has("Bomb") ? "Tonneau d'explosifs" : "Tonneau";
    if (has("IronBall") || has("SpikeBall")) return "Boulet métallique";
    if (has("Iron") || has("Metal") || has("Steel")) return "Bloc métallique";
    if (has("Spike")) return "Plaque à pointes";
    if (has("BombFruit")) return "Fleur bombe";
    if (has("FireFruit")) return "Fruit de feu";
    if (has("IceFruit")) return "Fruit de gel";
    if (has("WaterFruit")) return "Fruit d'eau";
    if (has("ElectricFruit") || has("ElectricalFruit")) return "Fruit de foudre";
    if (has("LightFruit")) return "Graine lumos";
    if (has("ConfusionFruit")) return "Fleur confusion";
    if (has("Smokeeball") || has("SmokeFruit")) return "Champi fumigène";
    if (has("BeeHome")) return "Rayon de miel";
    if (has("DgnObj_")) return "Artefact de sanctuaire";
    if (has("SpObj_")) return "Artéfact soneau";
    if (has("Item_Enemy_")) return "Matériau de monstre";
    return actor;
}

int GetArmorSlotKind(const std::string& actor, const totk_data::ItemInfo* info) {
    if (info && info->category) {
        if (std::strcmp(info->category, "ArmorHead") == 0) return 0;
        if (std::strcmp(info->category, "ArmorUpper") == 0) return 1;
        if (std::strcmp(info->category, "ArmorLower") == 0) return 2;
    }
    if (actor.find("_Head") != std::string::npos) return 0;
    if (actor.find("_Upper") != std::string::npos) return 1;
    if (actor.find("_Lower") != std::string::npos) return 2;
    return 0;
}

inline std::string ToLowerAsciiOrUtf8(const char* s) {
    std::string out;
    if (!s) return out;
    for (; *s; ++s) {
        unsigned char c = static_cast<unsigned char>(*s);
        out.push_back((c >= 'A' && c <= 'Z') ? static_cast<char>(c - 'A' + 'a') : static_cast<char>(c));
    }
    return out;
}

struct ArmorSetBonusMeta {
    const char* buff_key;
    const char* bonus_fr;
    bool needs_fairy_2star;
};

inline ArmorSetBonusMeta GetArmorSetBonusMeta(u16 set_id) {
    switch (set_id) {
        case 2: case 25: case 62: case 63: case 64: case 65: case 68:
            return {"SwordBeamUp", "Rayon épée +", true};
        case 3:  return {"DecreaseSwimStamina", "Nage dash éco", true};
        case 4:  return {"SetBonus_ResistElectric", "Anti-élec", true};
        case 5:  return {"ResistFreeze", "Anti-gel", true};
        case 6:  return {"ResistBurn", "Anti-feu", true};
        case 7: case 45: return {"NightMoveSpeedUp", "Vitesse nuit +", true};
        case 8:  return {"DecreaseWallJumpStamina", "Escalade éco", true};
        case 9:  return {"StalDisguise", "Maître des os", true};
        case 19: return {"ResitLightning", "Anti-foudre", true};
        case 20: case 40: case 67: return {"DecreaseChargeAttackStamina", "Att. chargée éco", true};
        case 24: return {"NoFallDamage", "Chute sans dégâts", true};
        case 28: return {"NoSlip", "Anti-glisse", true};
        case 29: return {"LightFootprint", "Halo lumineux", true};
        case 30: return {"ChargePowerUpHot", "Att. chaleur", true};
        case 31: return {"ChargePowerUpThunderstorm", "Att. orage", true};
        case 32: return {"ChargePowerUpCold", "Att. froid", true};
        case 34: return {"RupeeGuard", "Garde rubis", false};
        case 35: return {"ZonauEnergyHealUp", "Rech. batterie +", true};
        case 36: return {"AttackUp", "Attaque +", true};
        case 39: return {"MiasmaDefenseUp", "Anti-miasmes +", true};
        case 48: case 53: return {"NightMoveSpeedUp", "Vitesse nuit +", false};
        case 58: return {"StalDisguise", "Maître des os", false};
        default: return {nullptr, nullptr, false};
    }
}

inline void FormatFoodBonus(bool has_bonus, const std::string& label, u32 eff_hash, s32 eff_level, s32 eff_time,
                            char* out, size_t out_sz,
                            const char* lv_pfx = "Nv.",
                            const char* wheel_word = "roue",
                            const char* yellow_hearts_pfx = "Coeurs jaunes") {
    if (!out || out_sz == 0) return;
    out[0] = '\0';
    if (!has_bonus || label.empty()) return;
    const auto* bm = eff_hash ? totk_bonus::FindBonusByEnumHash(eff_hash) : nullptr;
    if (bm && std::strcmp(bm->key, "LifeMaxUp") == 0 && eff_level > 0) {
        const int h_whole = eff_level / 4;
        const int h_rem = eff_level % 4;
        if (h_rem == 0) std::snprintf(out, out_sz, "%s +%d", yellow_hearts_pfx, h_whole);
        else std::snprintf(out, out_sz, "%s +%d.%d", yellow_hearts_pfx, h_whole, h_rem * 25 / 10);
        return;
    }
    if (bm && std::strcmp(bm->key, "LifeRepair") == 0 && eff_level > 0) {
        std::snprintf(out, out_sz, "%s +%d", label.c_str(), std::max(1, eff_level / 4));
        return;
    }
    if (bm && (std::strcmp(bm->key, "StaminaRecover") == 0 || std::strcmp(bm->key, "ExStaminaMaxUp") == 0) && eff_level > 0) {
        const int tenths = (eff_level <= 25) ? (eff_level * 2) : (eff_level / 100);
        std::snprintf(out, out_sz, "%s +%d.%d %s", label.c_str(), tenths / 10, tenths % 10, wheel_word);
        return;
    }
    if (eff_level > 0 && eff_time > 0) {
        std::snprintf(out, out_sz, "%s %s%d · %02d:%02d", label.c_str(), lv_pfx, eff_level, eff_time / 60, eff_time % 60);
    } else if (eff_level > 0) {
        std::snprintf(out, out_sz, "%s %s%d", label.c_str(), lv_pfx, eff_level);
    } else if (eff_time > 0) {
        std::snprintf(out, out_sz, "%s · %02d:%02d", label.c_str(), eff_time / 60, eff_time % 60);
    } else {
        std::snprintf(out, out_sz, "%s", label.c_str());
    }
}

std::string ResolveFuseActorName(const std::string& actor) {
    if (actor == "SpObj_CookSet_Capsule_A_01") return "SpObj_CookSetOnFire_A_01";
    const auto pos = actor.find("_Capsule_");
    if (pos != std::string::npos) {
        return actor.substr(0, pos) + actor.substr(pos + 8);
    }
    return actor;
}

std::string GetItemIconPath(const char* actor, const totk_data::ItemInfo* /*info*/, int category) {
    if (actor && actor[0]) {
        return std::string("module:totk:icon/") + actor;
    }
    switch (category) {
        case 0: return "module:totk:icon/Weapon_Sword_070";
        case 1: return "module:totk:icon/Weapon_Bow_038";
        case 2: return "module:totk:icon/Weapon_Shield_030";
        case 3: return "module:totk:icon/Armor_001_Head";
        case 4: return "module:totk:icon/Item_Ore_L";
        case 5: return "module:totk:icon/Item_Cook_A_01";
        default: return "module:totk:ability/autobuild";
    }
}

constexpr uint8_t KIND_BOSS_MARKER = 12;

const char* GetMarkerIconPath(uint8_t kind) {
    switch (kind) {
        case totk_data::KIND_SHRINE:    return "module:totk:ui/marker_shrine";
        case totk_data::KIND_LIGHTROOT: return "module:totk:ui/marker_lightroot";
        case totk_data::KIND_TOWER:     return "module:totk:ui/marker_tower";
        case totk_data::KIND_TEAR:      return "module:totk:ui/marker_tear";
        case totk_data::KIND_DUNGEON:   return "module:totk:ui/marker_dungeon";
        case totk_data::KIND_CITY:      return "module:totk:ui/marker_city";
        case totk_data::KIND_STABLE:    return "module:totk:ui/marker_stable";
        case totk_data::KIND_CAVE:      return "module:totk:ui/marker_cave";
        case totk_data::KIND_KOROK:     return "module:totk:ui/marker_korok";
        case KIND_BOSS_MARKER:          return "module:totk:ui/marker_boss";
        default:                        return "module:totk:ui/marker_pin";
    }
}

// ============================================================================
// TOTK gmd::ChangeableDataStore Hash-Table Reader
// ============================================================================
namespace totk_mem {

[[maybe_unused]] constexpr std::array<u64, 8> kGameDataMgrOffsets = {
    0x4557b20ULL, // 1.0.0
    0x4630cc8ULL, // 1.1.0
    0x4631cc8ULL, // 1.1.1
    0x4630e98ULL, // 1.1.2
    0x461f3e8ULL, // 1.2.0
    0x46223e8ULL, // 1.2.1
    0x45f76f8ULL, // 1.2.0 alt
    0x3ad66b0ULL, // 1.4.3
};

// TOTK ChangeableDataStore variable hashes (primary Murmur3 target hashes from GameDataList)
constexpr u32 kHashLife         = 0x31ab5580U;
constexpr u32 kHashLifeAlt      = 0x0355c603U;
constexpr u32 kHashMaxLife      = 0xfbe01da1U;
constexpr u32 kHashMaxLifeAlt   = 0xaf7068e9U;
constexpr u32 kHashExtraLife    = 0x8703cb91U;
constexpr u32 kHashExtraLifeAlt = 0x054dedbeU;
constexpr u32 kHashBreakLife    = 0xd6c8bca9U;
constexpr u32 kHashBreakLifeAlt = 0x4717128eU;
constexpr u32 kHashCurrentRupee = 0xa77921d7U;
constexpr u32 kHashRupeeAlt     = 0xc995bbb8U;

constexpr u32 kHashStamina      = 0x6eecea3aU;
constexpr u32 kHashStaminaAlt   = 0x1372cb24U;
constexpr u32 kHashMaxStamina   = 0xf9212c74U;
constexpr u32 kHashMaxStaminaAlt= 0xdc24f72bU;
[[maybe_unused]] constexpr u32 kHashExtraStamina = 0x21044752U;
constexpr u32 kHashEnergy       = 0xdc0cac64U;
constexpr u32 kHashEnergyAlt    = 0xa124d842U;
constexpr u32 kHashMaxEnergy    = 0xafd01d68U;
constexpr u32 kHashMaxEnergyAlt = 0x694f1d2dU;
constexpr u32 kHashExtraEnergy  = 0x1d31a0d0U;
constexpr u32 kHashBatteryUpNum = 0xc3f3ba9aU; // BatteryExchange_BatteryUpNum (Int[19])

constexpr u32 kHashCurrentPos   = 0x307d7d97U;
constexpr u32 kHashCurrentPosAlt= 0xbf031fb5U;
constexpr u32 kHashSavePos      = 0xc884818dU;
constexpr u32 kHashSavePosAlt   = 0x796246eaU;

constexpr u32 kHashEquipWeaponName = 0x7b2b5333U;
constexpr u32 kHashEquipWeaponAlt  = 0x1719538fU;
[[maybe_unused]] constexpr u32 kHashEquipWeaponLife = 0x8b12d062U;
constexpr u32 kHashEquipBowName    = 0x1f8e3ed5U;
constexpr u32 kHashEquipBowAlt     = 0x53711589U;
[[maybe_unused]] constexpr u32 kHashEquipBowLife    = 0x60589200U;
constexpr u32 kHashEquipShieldName = 0x8d1f1cf7U;
constexpr u32 kHashEquipShieldAlt  = 0xd1db100cU;
[[maybe_unused]] constexpr u32 kHashEquipShieldLife = 0xc3416d19U;
[[maybe_unused]] constexpr u32 kHashEquipArmorHead  = 0xc10af0d8U;
[[maybe_unused]] constexpr u32 kHashEquipArmorUpper = 0xecdef5f9U;
[[maybe_unused]] constexpr u32 kHashEquipArmorLower = 0x26a351cdU;

constexpr u32 kHashPouchWeaponName     = 0x65efd0beU;
constexpr u32 kHashPouchWeaponNameAlt  = 0x654b596dU;
constexpr u32 kHashPouchWeaponLife     = 0x8b12d062U;
constexpr u32 kHashPouchWeaponLifeAlt  = 0x66cee9b4U;
constexpr u32 kHashPouchWeaponFuse     = 0x80707cadU;
constexpr u32 kHashPouchWeaponFuseAlt  = 0xef9b444bU;
constexpr u32 kHashPouchBowName        = 0x791c4a0bU;
constexpr u32 kHashPouchBowNameAlt     = 0xaab7268cU;
constexpr u32 kHashPouchBowLife        = 0x60589200U;
constexpr u32 kHashPouchBowLifeAlt     = 0xd33f849fU;
constexpr u32 kHashPouchBowEffType     = 0xcc78cb4fU;
constexpr u32 kHashPouchBowEffVal      = 0x16ad4ef4U;
[[maybe_unused]] constexpr u32 kHashPouchArrowName      = 0x24dd3262U;
constexpr u32 kHashPouchArrowStock     = 0x53b27d94U;
constexpr u32 kHashPouchShieldName     = 0x273190f4U;
constexpr u32 kHashPouchShieldNameAlt  = 0xf54d88e5U;
constexpr u32 kHashPouchShieldLife     = 0xc3416d19U;
constexpr u32 kHashPouchShieldLifeAlt  = 0x09f58a5bU;
constexpr u32 kHashPouchShieldFuse     = 0xc95833d9U;
constexpr u32 kHashPouchArmorName      = 0x754e8549U;
constexpr u32 kHashPouchMaterialName   = 0xd96ebf12U;
constexpr u32 kHashPouchMaterialStock  = 0xde2d8500U;
constexpr u32 kHashPouchFoodName       = 0x7c0f89adU;
constexpr u32 kHashPouchFoodRecover     = 0x9d3b5847U;
constexpr u32 kHashPouchFoodStock       = 0x2a952a60U;
constexpr u32 kHashPouchFoodEffect      = 0x6f743e98U;
constexpr u32 kHashPouchFoodEffectLevel = 0x904a7213U;
constexpr u32 kHashPouchFoodEffectTime  = 0xf097cefaU;
constexpr u32 kHashPouchFoodSellPrice   = 0xaa2d65f8U;
constexpr u32 kHashPouchFoodPrice       = 0x2e470848U;
constexpr u32 kHashPouchZonaiName       = 0xa86f2f10U;
constexpr u32 kHashPouchZonaiStock      = 0x60d16ab0U;
constexpr u32 kHashPouchKeyItemName     = 0x22c6530aU;
constexpr u32 kHashPouchKeyItemStock    = 0x60fac288U;

constexpr u32 kHashBuffEffect           = 0x83561dcaU;
constexpr u32 kHashBuffEffectAlt        = 0xd0cfecddU;
constexpr u32 kHashBuffLevel            = 0xc66e58f2U;
constexpr u32 kHashBuffTime             = 0x73c77732U;

constexpr u32 kHashMatShortCutCat       = 0x99103245U;
constexpr u32 kHashMatShortCutIdx       = 0x5976a9aeU;
constexpr s32 kValMatShortCutMaterial   = 957554845;

constexpr std::array<u32, 5> kHashSageGet = {
    0x463ac522U, // Wind / Babil
    0x30351796U, // Fire / Yunobo
    0xf6e42b3bU, // Water / Sidon
    0x5b1cd8c0U, // Electric / Riju
    0xda6d9225U, // Soul / Mineru
};
constexpr std::array<u32, 5> kHashSageSummon = {
    0x90fc8be3U,
    0xc4ce50b4U,
    0x0993def3U,
    0x4b598322U,
    0xb6035faeU,
};
constexpr std::array<const char*, 5> kSageIcons = {
    "module:totk:ui/sage/wind",
    "module:totk:ui/sage/fire",
    "module:totk:ui/sage/water",
    "module:totk:ui/sage/thunder",
    "module:totk:ui/sage/soul",
};

// TOTK Ability selection hash (Enum[1370])
constexpr u32 kHashAbility = 0xf6e7eacdU;
// Ability values: 0=None, 1=UltraHand, 2=OneTouchBond, 3=CeilingClipper, 4=ReverseRecorder, 5=AutoBuilder, 6=SheikahCamera
constexpr std::array<s32, 6> kAbilityValues = {
    static_cast<s32>(3351623274U), // 0: Emprise (UltraHand)
    static_cast<s32>(1539898299U), // 1: Amalgame (OneTouchBond)
    static_cast<s32>(3998349380U), // 2: Infiltration (CeilingClipper)
    static_cast<s32>(2583291556U), // 3: Rétrospective (ReverseRecorder)
    static_cast<s32>(2217905382U), // 4: Duplicata (AutoBuilder)
    static_cast<s32>(911336024U),  // 5: Appareil photo (SheikahCamera)
};

inline bool ValidateDataStore(const EdenDsmodHostApi& h, u64 ds) {
    if (ds < 0x100000 || (ds & 7) != 0) {
        return false;
    }
    u32 int_count = 0, int_cap = 0;
    u64 int_arr = 0, int_buckets = 0;
    u32 vec3_count = 0;
    u64 vec3_arr = 0, vec3_buckets = 0;
    if (!ReadGuest(h, ds + 0x0d0, int_count) ||
        !ReadGuest(h, ds + 0x0d8, int_arr) ||
        !ReadGuest(h, ds + 0x0e0, int_buckets) ||
        !ReadGuest(h, ds + 0x0ec, int_cap) ||
        !ReadGuest(h, ds + 0x3d0, vec3_count) ||
        !ReadGuest(h, ds + 0x3d8, vec3_arr) ||
        !ReadGuest(h, ds + 0x3e0, vec3_buckets)) {
        return false;
    }
    return int_count >= 3000 && int_count <= 15000 &&
           int_cap >= int_count && int_cap <= 65536 &&
           int_arr >= 0x100000 && (int_arr & 7) == 0 &&
           int_buckets >= 0x100000 && (int_buckets & 7) == 0 &&
           vec3_count >= 20 && vec3_count <= 80 &&
           vec3_arr >= 0x100000 && (vec3_arr & 7) == 0 &&
           vec3_buckets >= 0x100000 && (vec3_buckets & 7) == 0;
}

inline u64 FindDataStore(const EdenDsmodHostApi& h, u64& cached_mgr_addr) {
    if (!h.main_base) {
        return 0;
    }
    if (cached_mgr_addr) {
        u64 mgr = 0, ds = 0;
        if (ReadGuest(h, cached_mgr_addr, mgr) && mgr >= 0x100000 && (mgr & 7) == 0) {
            if (ReadGuest(h, mgr, ds) && ds >= 0x100000 && (ds & 7) == 0 && ValidateDataStore(h, ds)) {
                return ds;
            }
            if (ValidateDataStore(h, mgr)) {
                return mgr;
            }
        }
        cached_mgr_addr = 0;
    }
    constexpr std::array<u64, 11> all_offsets = {
        0x4557b20ULL, 0x4557b40ULL, // 1.0.0
        0x4630cc8ULL, 0x4630aa0ULL, // 1.1.0
        0x4631cc8ULL, 0x4630e98ULL, // 1.1.1, 1.1.2
        0x461f3e8ULL, 0x461f1c8ULL, // 1.2.0
        0x46223e8ULL,               // 1.2.1
        0x45f76f8ULL,               // 1.2.0 alt
        0x3ad66b0ULL                // 1.4.3
    };
    for (u64 off : all_offsets) {
        const u64 addr = h.main_base + off;
        u64 mgr = 0, ds = 0;
        if (ReadGuest(h, addr, mgr) && mgr >= 0x100000 && (mgr & 7) == 0) {
            if (ReadGuest(h, mgr, ds) && ds >= 0x100000 && (ds & 7) == 0 && ValidateDataStore(h, ds)) {
                cached_mgr_addr = addr;
                return ds;
            }
            if (ValidateDataStore(h, mgr)) {
                cached_mgr_addr = addr;
                return mgr;
            }
        }
    }
    return 0;
}

inline bool LookupSlotIndex(const EdenDsmodHostApi& h, u64 ds, u64 slot_base, u32 target_hash,
                            u32& out_index, u64& out_arr, u32& out_count) {
    if (!target_hash || !ds) {
        return false;
    }
    u32 count = 0, cap = 0;
    u64 arr = 0, buckets = 0;
    bool valid = false;

    // Check exact table descriptor layout (+0x08 count, +0x10 arr, +0x18 buckets, +0x24 cap)
    if (ReadGuest(h, ds + slot_base + 0x08, count) &&
        ReadGuest(h, ds + slot_base + 0x10, arr) &&
        ReadGuest(h, ds + slot_base + 0x18, buckets) &&
        ReadGuest(h, ds + slot_base + 0x24, cap) &&
        count > 0 && count <= 65536 && cap >= count && cap <= 65536 &&
        arr >= 0x100000 && buckets >= 0x100000) {
        valid = true;
    }
    // Check alternate table descriptor layout (+0x10 count, +0x18 arr, +0x20 buckets, +0x2c cap)
    else if (ReadGuest(h, ds + slot_base + 0x10, count) &&
             ReadGuest(h, ds + slot_base + 0x18, arr) &&
             ReadGuest(h, ds + slot_base + 0x20, buckets) &&
             ReadGuest(h, ds + slot_base + 0x2c, cap) &&
             count > 0 && count <= 65536 && cap >= count && cap <= 65536 &&
             arr >= 0x100000 && buckets >= 0x100000) {
        valid = true;
    }

    if (!valid) {
        return false;
    }

    u32 idx = target_hash % cap;
    const u32 max_probes = std::min<u32>(cap, 4096U);
    for (u32 probe = 0; probe < max_probes; ++probe) {
        struct Bucket {
            u32 hash;
            u32 entry_idx;
        } b{};
        if (!ReadGuest(h, buckets + static_cast<u64>(idx) * 8ULL, b)) {
            return false;
        }
        if (b.hash == target_hash) {
            if (b.entry_idx < count) {
                out_index = b.entry_idx;
                out_arr = arr;
                out_count = count;
                return true;
            }
            return false;
        }
        if (b.hash == 0 || b.entry_idx == 0xFFFFFFFFU) {
            return false;
        }
        idx = (idx + 1 < cap) ? (idx + 1) : 0;
    }
    return false;
}

inline bool LookupSlotDual(const EdenDsmodHostApi& h, u64 ds, u64 slot_base, u32 hash1, u32 hash2,
                          u32& out_index, u64& out_arr, u32& out_count) {
    if (LookupSlotIndex(h, ds, slot_base, hash1, out_index, out_arr, out_count)) {
        return true;
    }
    if (hash2 && hash2 != hash1) {
        return LookupSlotIndex(h, ds, slot_base, hash2, out_index, out_arr, out_count);
    }
    return false;
}

inline u32 MurmurHash3_32(const char* key, u32 seed = 0) {
    if (!key) return 0;
    const size_t len = std::strlen(key);
    const size_t nblocks = len / 4;
    u32 h1 = seed;
    constexpr u32 c1 = 0xcc9e2d51U;
    constexpr u32 c2 = 0x1b873593U;
    const uint8_t* data = reinterpret_cast<const uint8_t*>(key);
    for (size_t i = 0; i < nblocks; ++i) {
        u32 k1 = 0;
        std::memcpy(&k1, data + i * 4, 4);
        k1 *= c1;
        k1 = (k1 << 15) | (k1 >> 17);
        k1 *= c2;
        h1 ^= k1;
        h1 = (h1 << 13) | (h1 >> 19);
        h1 = h1 * 5U + 0xe6546b64U;
    }
    const uint8_t* tail = data + nblocks * 4;
    u32 k1 = 0;
    switch (len & 3) {
        case 3: k1 ^= static_cast<u32>(tail[2]) << 16; [[fallthrough]];
        case 2: k1 ^= static_cast<u32>(tail[1]) << 8;  [[fallthrough]];
        case 1: k1 ^= static_cast<u32>(tail[0]);
                k1 *= c1;
                k1 = (k1 << 15) | (k1 >> 17);
                k1 *= c2;
                h1 ^= k1;
    }
    h1 ^= static_cast<u32>(len);
    h1 ^= (h1 >> 16);
    h1 *= 0x85ebca6bU;
    h1 ^= (h1 >> 13);
    h1 *= 0xc2b2ae35U;
    h1 ^= (h1 >> 16);
    return h1;
}

inline bool ReadInt(const EdenDsmodHostApi& h, u64 ds, u32 hash1, u32 hash2, s32& out_val, u64* out_val_addr = nullptr) {
    for (u64 slot : {0x0c8ULL, 0x0c0ULL, 0x128ULL, 0x120ULL, 0x428ULL, 0x3c0ULL, 0x6c8ULL, 0x660ULL, 0x180ULL, 0x240ULL}) {
        u32 idx = 0, count = 0;
        u64 arr = 0;
        if (LookupSlotDual(h, ds, slot, hash1, hash2, idx, arr, count)) {
            for (u64 stride : {0x28ULL, 0x40ULL, 0x20ULL, 0x30ULL, 0x38ULL}) {
                for (u64 off : {0x1cULL, 0x28ULL, 0x18ULL, 0x20ULL, 0x14ULL}) {
                    const u64 val_addr = arr + static_cast<u64>(idx) * stride + off;
                    s32 test_val = 0;
                    if (ReadGuest(h, val_addr, test_val)) {
                        out_val = test_val;
                        if (out_val_addr) {
                            *out_val_addr = val_addr;
                        }
                        return true;
                    }
                }
            }
        }
    }
    return false;
}

inline bool ReadBool(const EdenDsmodHostApi& h, u64 ds, u32 hash, bool& out_val) {
    for (u64 slot : {0x000ULL, 0x008ULL}) {
        u32 idx = 0, count = 0;
        u64 arr = 0;
        if (LookupSlotIndex(h, ds, slot, hash, idx, arr, count)) {
            u8 b = 0;
            if (ReadGuest(h, arr + static_cast<u64>(idx) * 0x18ULL + 0x16ULL, b)) {
                out_val = (b != 0);
                return true;
            }
        }
    }
    return false;
}

inline bool ReadFloat(const EdenDsmodHostApi& h, u64 ds, u32 hash1, u32 hash2, float& out_val, u64* out_val_addr = nullptr) {
    for (u64 slot : {0x188ULL, 0x180ULL, 0x308ULL, 0x300ULL, 0x368ULL, 0x1e0ULL, 0x360ULL}) {
        u32 idx = 0, count = 0;
        u64 arr = 0;
        if (LookupSlotDual(h, ds, slot, hash1, hash2, idx, arr, count)) {
            // 1. Probe structured float entries requiring genuine positive value (> 0.01f)
            for (u64 stride : {0x28ULL, 0x20ULL, 0x30ULL, 0x38ULL}) {
                for (u64 off : {0x1cULL, 0x18ULL, 0x20ULL, 0x14ULL}) {
                    const u64 val_addr = arr + static_cast<u64>(idx) * stride + off;
                    float test_val = 0.0f;
                    if (ReadGuest(h, val_addr, test_val) && std::isfinite(test_val) && test_val > 0.01f && test_val <= 100000.0f) {
                        out_val = test_val;
                        if (out_val_addr) *out_val_addr = val_addr;
                        return true;
                    }
                }
            }
            // 2. Fallback for valid zero values (e.g. exhausted stamina / zero energy)
            for (u64 stride : {0x28ULL, 0x20ULL, 0x30ULL, 0x38ULL}) {
                for (u64 off : {0x1cULL, 0x18ULL, 0x20ULL, 0x14ULL}) {
                    const u64 val_addr = arr + static_cast<u64>(idx) * stride + off;
                    float test_val = 0.0f;
                    if (ReadGuest(h, val_addr, test_val) && std::isfinite(test_val) && test_val >= 0.0f && test_val <= 100000.0f) {
                        out_val = test_val;
                        if (out_val_addr) *out_val_addr = val_addr;
                        return true;
                    }
                }
            }
        }
    }
    return false;
}

inline bool ReadVec3(const EdenDsmodHostApi& h, u64 ds, u32 hash1, u32 hash2, std::array<float, 3>& out_xyz, u64* out_val_addr = nullptr) {
    for (u64 slot : {0x3c8ULL, 0x3c0ULL, 0x420ULL, 0x428ULL}) {
        u32 idx = 0, count = 0;
        u64 arr = 0;
        if (LookupSlotDual(h, ds, slot, hash1, hash2, idx, arr, count)) {
            // Verified at 0x0af82cc: Vec3f table entry stride is 0x40 (LSL #6) and Vec3f data is at entry + 0x24
            for (u64 stride : {0x40ULL, 0x38ULL, 0x30ULL, 0x28ULL, 0x48ULL, 0x20ULL}) {
                for (u64 off : {0x24ULL, 0x20ULL, 0x1cULL, 0x18ULL, 0x14ULL}) {
                    const u64 val_addr = arr + static_cast<u64>(idx) * stride + off;
                    std::array<float, 3> v{};
                    if (ReadGuest(h, val_addr, v) &&
                        std::isfinite(v[0]) && std::isfinite(v[1]) && std::isfinite(v[2]) &&
                        std::abs(v[0]) <= 8000.0f && std::abs(v[2]) <= 8000.0f &&
                        (std::abs(v[0]) > 0.01f || std::abs(v[1]) > 0.01f || std::abs(v[2]) > 0.01f)) {
                        out_xyz = v;
                        if (out_val_addr) *out_val_addr = val_addr;
                        return true;
                    }
                }
            }
        }
    }
    return false;
}

inline bool WriteVec3(const EdenDsmodHostApi& h, u64 ds, u32 hash1, u32 hash2, const std::array<float, 3>& xyz, bool log_details = false) {
    if (!h.write_memory || ds < 0x100000) return false;
    u64 exact_addr = 0;
    std::array<float, 3> dummy{};
    bool found_read = ReadVec3(h, ds, hash1, hash2, dummy, &exact_addr);
    bool wrote_exact = false;
    if (found_read && exact_addr >= 0x100000) {
        wrote_exact = WriteGuest(h, exact_addr, xyz);
    }
    bool wrote_slot = false;
    for (u64 slot : {0x3c8ULL, 0x3c0ULL, 0x420ULL, 0x428ULL}) {
        u32 idx = 0, count = 0;
        u64 arr = 0;
        if (LookupSlotDual(h, ds, slot, hash1, hash2, idx, arr, count)) {
            const u64 val_addr = arr + static_cast<u64>(idx) * 0x40ULL + 0x24ULL;
            if (WriteGuest(h, val_addr, xyz)) {
                wrote_slot = true;
            }
        }
    }
    if (log_details && h.log) {
        char log_v[144];
        std::snprintf(log_v, sizeof(log_v), "[TOTK_VEC3] h=0x%08x exact_addr=0x%llx w_ex=%d w_slot=%d",
            hash1, static_cast<unsigned long long>(exact_addr), wrote_exact ? 1 : 0, wrote_slot ? 1 : 0);
        h.log(h.userdata, EDEN_DSMOD_LOG_INFO, log_v);
    }
    return wrote_exact || wrote_slot;
}

inline bool WriteInt(const EdenDsmodHostApi& h, u64 ds, u32 hash1, u32 hash2, s32 val) {
    if (!h.write_memory || ds < 0x100000) return false;
    for (u64 slot : {0x0c8ULL, 0x0c0ULL, 0x128ULL, 0x120ULL, 0x428ULL, 0x3c0ULL, 0x6c8ULL, 0x660ULL, 0x180ULL, 0x240ULL}) {
        u32 idx = 0, count = 0;
        u64 arr = 0;
        if (LookupSlotDual(h, ds, slot, hash1, hash2, idx, arr, count)) {
            u64 target_addr = 0;
            s32 dummy = 0;
            if (ReadInt(h, ds, hash1, hash2, dummy, &target_addr) && target_addr >= 0x100000) {
                return WriteGuest(h, target_addr, val);
            }
            const u64 fallback_addr = arr + static_cast<u64>(idx) * 0x28ULL + 0x1cULL;
            return WriteGuest(h, fallback_addr, val);
        }
    }
    return false;
}

inline bool QueueInt(const EdenDsmodHostApi& h, u64 ds, u32 hash1, u32 hash2, s32 val) {
    if (!h.write_memory || ds < 0x100000) return false;
    bool ok = WriteInt(h, ds, hash1, hash2, val);
    for (u64 slot : {0x0c8ULL, 0x0c0ULL}) {
        u64 buckets = 0, q_arr = 0;
        u32 cap = 0, q_cap = 0, q_state = 0;
        if (!ReadGuest(h, ds + slot + 0x18ULL, buckets) ||
            !ReadGuest(h, ds + slot + 0x24ULL, cap) ||
            !ReadGuest(h, ds + slot + 0x28ULL, q_cap) ||
            !ReadGuest(h, ds + slot + 0x30ULL, q_arr) ||
            !ReadGuest(h, ds + slot + 0x38ULL, q_state)) {
            continue;
        }
        if (buckets < 0x100000 || cap == 0 || cap > 65536 || q_arr < 0x100000 || q_cap == 0 || q_cap > 65536) {
            continue;
        }
        u32 var_id = 0;
        for (u32 cand : {hash1, hash2}) {
            if (cand == 0 || var_id != 0) continue;
            const u32 start = cand % cap;
            for (u32 step = 0; step < cap && step < 512; ++step) {
                const u32 cur = (start + step) % cap;
                u32 b_key = 0;
                if (!ReadGuest(h, buckets + static_cast<u64>(cur) * 8ULL, b_key)) break;
                if (b_key == cand) { var_id = cand; break; }
                if (b_key == 0) break;
            }
        }
        const u32 write_cnt = q_state & 0xfffffU;
        const u32 commit_cnt = (q_state >> 20) & 0xffU;
        if (var_id != 0 && write_cnt < q_cap) {
            struct IntWriteReq { s32 new_val; u32 var_id; u32 pad; };
            const IntWriteReq req{val, var_id, 0};
            const u64 req_addr = q_arr + static_cast<u64>(write_cnt) * sizeof(IntWriteReq);
            const u32 next_commit = ((q_state & 0x0ff00000U) != 0x0ff00000U)
                ? (((commit_cnt + 1U) & 0xffU) << 20)
                : 0U;
            const u32 new_state = (q_state & 0xf0000000U) | next_commit | ((write_cnt + 1U) & 0xfffffU);
            if (WriteGuest(h, req_addr, req) && WriteGuest(h, ds + slot + 0x38ULL, new_state)) {
                ok = true;
            }
        }
        if (var_id != 0) break;
    }
    return ok;
}

inline bool WriteBool(const EdenDsmodHostApi& h, u64 ds, u32 hash, uint8_t val) {
    if (!h.write_memory || ds < 0x100000) return false;
    for (u64 slot : {0x008ULL, 0x000ULL, 0x068ULL, 0x060ULL}) {
        u32 idx = 0, count = 0;
        u64 arr = 0;
        if (LookupSlotIndex(h, ds, slot, hash, idx, arr, count)) {
            if (slot == 0x008ULL || slot == 0x000ULL) {
                return WriteGuest(h, arr + static_cast<u64>(idx) * 0x18ULL + 0x16ULL, val);
            }
            WriteGuest(h, arr + static_cast<u64>(idx) * 0x18ULL + 0x16ULL, val);
            for (u64 stride : {0x20ULL, 0x28ULL, 0x18ULL}) {
                for (u64 off : {0x18ULL, 0x1cULL, 0x14ULL}) {
                    WriteGuest(h, arr + static_cast<u64>(idx) * stride + off, val);
                }
            }
            return true;
        }
    }
    return false;
}

inline bool QueueBool(const EdenDsmodHostApi& h, u64 ds, u32 hash, bool val) {
    if (!h.write_memory || ds < 0x100000 || hash == 0) return false;
    bool ok = WriteBool(h, ds, hash, val ? 1 : 0);
    for (u64 slot : {0x008ULL, 0x000ULL}) {
        u64 buckets = 0, q_arr = 0;
        u32 cap = 0, q_cap = 0, q_state = 0;
        if (!ReadGuest(h, ds + slot + 0x20ULL, buckets) ||
            !ReadGuest(h, ds + slot + 0x2cULL, cap) ||
            !ReadGuest(h, ds + slot + 0x30ULL, q_cap) ||
            !ReadGuest(h, ds + slot + 0x38ULL, q_arr) ||
            !ReadGuest(h, ds + slot + 0x40ULL, q_state)) {
            continue;
        }
        if (buckets < 0x100000 || cap == 0 || cap > 131072 || q_arr < 0x100000 || q_cap == 0 || q_cap > 65536) {
            continue;
        }
        u32 var_id = 0;
        const u32 start = hash % cap;
        for (u32 step = 0; step < cap && step < 512; ++step) {
            const u32 cur = (start + step) % cap;
            u32 b_key = 0;
            if (!ReadGuest(h, buckets + static_cast<u64>(cur) * 8ULL, b_key)) break;
            if (b_key == hash) { var_id = hash; break; }
            if (b_key == 0) break;
        }
        const u32 write_cnt = q_state & 0xfffffU;
        const u32 commit_cnt = (q_state >> 20) & 0xffU;
        if (var_id != 0 && write_cnt < q_cap) {
            struct BoolWriteReq { u8 new_val; u8 pad[3]; u32 var_id; };
            const BoolWriteReq req{static_cast<u8>(val ? 1 : 0), {0, 0, 0}, var_id};
            const u64 req_addr = q_arr + static_cast<u64>(write_cnt) * sizeof(BoolWriteReq);
            const u32 next_commit = ((q_state & 0x0ff00000U) != 0x0ff00000U)
                ? (((commit_cnt + 1U) & 0xffU) << 20)
                : 0U;
            const u32 new_state = (q_state & 0xf0000000U) | next_commit | ((write_cnt + 1U) & 0xfffffU);
            if (WriteGuest(h, req_addr, req) && WriteGuest(h, ds + slot + 0x40ULL, new_state)) {
                ok = true;
            }
        }
        if (var_id != 0) break;
    }
    return ok;
}

inline bool ReadBool64Key(const EdenDsmodHostApi& h, u64 ds, u64 key64, bool& out_val, bool allow_dbg = false) {
    if (!h.read_memory || ds < 0x100000 || key64 == 0) return false;
    u32 khash = 0;
    {
        u32 k0 = static_cast<u32>(key64 & 0xffffffffULL);
        u32 k1 = static_cast<u32>(key64 >> 32);
        k0 *= 0xcc9e2d51U; k0 = (k0 << 15) | (k0 >> 17); k0 *= 0x1b873593U;
        khash ^= k0; khash = (khash << 13) | (khash >> 19); khash = khash * 5U + 0xe6546b64U;
        k1 *= 0xcc9e2d51U; k1 = (k1 << 15) | (k1 >> 17); k1 *= 0x1b873593U;
        khash ^= k1; khash = (khash << 13) | (khash >> 19); khash = khash * 5U + 0xe6546b64U;
        khash ^= 8U; khash ^= (khash >> 16); khash *= 0x85ebca6bU; khash ^= (khash >> 13); khash *= 0xc2b2ae35U; khash ^= (khash >> 16);
    }

    // 0. Sorted 64-bit key array (TotK Bool64bitKey table: {u32 cnt, u64 ptr16}, entry+0x0c = bool byte)
    // Try known 1.2.0/1.2.1 offset 0xc58 first, otherwise auto-discover in ds+0x000..0xf00 (e.g. 1.0.0)
    {
        static u64 s_b64_off = 0xc58ULL;
        static bool s_b64_scanned = false;
        auto try_sorted_b64 = [&](u64 off) -> bool {
            u32 b64_cnt = 0;
            u64 b64_arr = 0;
            if (!ReadGuest(h, ds + off, b64_cnt) || !ReadGuest(h, ds + off + 8ULL, b64_arr)) return false;
            if (b64_cnt < 100 || b64_cnt > 262144 || b64_arr < 0x100000 || (b64_arr & 7ULL) != 0) return false;
            u64 k0 = 0, k1 = 0, k2 = 0;
            if (!ReadGuest(h, b64_arr, k0) || !ReadGuest(h, b64_arr + 16ULL, k1) || !ReadGuest(h, b64_arr + 32ULL, k2)) return false;
            if (!(k0 > 0x10000ULL && k0 < k1 && k1 < k2)) return false;
            s64 lo = 0, hi = static_cast<s64>(b64_cnt) - 1;
            while (lo < hi) {
                const s64 mid = (lo + hi) / 2;
                u64 mk = 0;
                if (!ReadGuest(h, b64_arr + static_cast<u64>(mid) * 16ULL, mk)) { lo = static_cast<s64>(b64_cnt); break; }
                if (mk == key64) { lo = mid; break; }
                if (mk < key64) lo = mid + 1;
                else hi = mid - 1;
            }
            if (lo >= 0 && lo < static_cast<s64>(b64_cnt)) {
                u64 fk = 0;
                u8 fval = 0;
                if (ReadGuest(h, b64_arr + static_cast<u64>(lo) * 16ULL, fk) && fk == key64 &&
                    ReadGuest(h, b64_arr + static_cast<u64>(lo) * 16ULL + 0x0cULL, fval)) {
                    out_val = (fval != 0);
                    return true;
                }
            }
            return false;
        };
        if (try_sorted_b64(s_b64_off)) return true;
        if (!s_b64_scanned) {
            s_b64_scanned = true;
            for (u64 off = 0x000ULL; off <= 0xf00ULL; off += 8ULL) {
                u32 cnt = 0;
                u64 arr = 0;
                if (!ReadGuest(h, ds + off, cnt) || !ReadGuest(h, ds + off + 8ULL, arr)) continue;
                if (cnt < 200 || cnt > 262144 || arr < 0x100000 || (arr & 7ULL) != 0) continue;
                u64 k0 = 0, k1 = 0, k2 = 0;
                if (ReadGuest(h, arr, k0) && ReadGuest(h, arr + 16ULL, k1) && ReadGuest(h, arr + 32ULL, k2) &&
                    k0 > 0x10000ULL && k0 < k1 && k1 < k2) {
                    TOTK_LOG("[TOTK_B64_SCAN] candidate ds+0x%llx cnt=%u arr=0x%llx k0=0x%llx",
                             static_cast<unsigned long long>(off), cnt,
                             static_cast<unsigned long long>(arr), static_cast<unsigned long long>(k0));
                    s_b64_off = off;
                    if (try_sorted_b64(off)) return true;
                }
            }
        }
    }

    // 1. Standard GameData map slots (verified live on 1.0.0: +0x668 has 281 entries, +0x788 has 1265, etc.)
    for (u64 base_off : {0x668ULL, 0x788ULL, 0x7e8ULL, 0xc30ULL, 0xc08ULL, 0x248ULL, 0x2a8ULL, 0x908ULL, 0x540ULL, 0xaf8ULL, 0x000ULL, 0x008ULL, 0x060ULL, 0x068ULL}) {
        u32 count = 0, cap = 0;
        u64 arr = 0, buckets = 0;
        if (ReadGuest(h, ds + base_off + 0x08ULL, count) &&
            ReadGuest(h, ds + base_off + 0x10ULL, arr) &&
            ReadGuest(h, ds + base_off + 0x18ULL, buckets) &&
            ReadGuest(h, ds + base_off + 0x24ULL, cap) &&
            count > 0 && count <= 262144 && cap >= count && cap <= 524288 &&
            arr >= 0x100000 && buckets >= 0x100000 && (arr & 7ULL) == 0 && (buckets & 7ULL) == 0) {
            for (u32 cand_k : {khash, static_cast<u32>(key64 & 0xffffffffULL), static_cast<u32>(key64 >> 32)}) {
                if (cand_k == 0) continue;
                const u32 start = cand_k % cap;
                for (u32 step = 0; step < cap && step < 256; ++step) {
                    const u32 cur = (start + step) % cap;
                    u32 bk = 0, bidx = 0;
                    if (!ReadGuest(h, buckets + static_cast<u64>(cur) * 8ULL, bk) ||
                        !ReadGuest(h, buckets + static_cast<u64>(cur) * 8ULL + 4ULL, bidx)) break;
                    if (bk == cand_k && bidx < count) {
                        u64 raw = 0;
                        if (ReadGuest(h, arr + static_cast<u64>(bidx) * 0x18ULL + 0x10ULL, raw)) {
                            out_val = ((raw & 0xffff000000000000ULL) != 0) ? ((raw & 0xffULL) != 0) : ((raw & 0xff0000ULL) != 0);
                            return true;
                        }
                        u8 b = 0;
                        if (ReadGuest(h, arr + static_cast<u64>(bidx) * 0x18ULL + 0x16ULL, b)) {
                            out_val = (b != 0);
                            return true;
                        }
                    }
                    if (bk == 0) break;
                }
            }
        }
    }

    // 2. Direct 64-bit bucket table search (u64 key + u32/u64 meta)
    for (u64 off = 0x4e0ULL; off <= 0xc80ULL; off += 8ULL) {
        u32 cap = 0;
        u64 buckets = 0;
        if (!ReadGuest(h, ds + off, buckets) || buckets < 0x100000 || (buckets & 7ULL) != 0) continue;
        if (!ReadGuest(h, ds + off + 12ULL, cap) || cap < 64 || cap > 262144) continue;
        const u32 start = static_cast<u32>(key64 % cap);
        for (u32 step = 0; step < cap && step < 128; ++step) {
            const u32 cur = (start + step) % cap;
            u64 bk64 = 0, bm = 0;
            if (!ReadGuest(h, buckets + static_cast<u64>(cur) * 16ULL, bk64) ||
                !ReadGuest(h, buckets + static_cast<u64>(cur) * 16ULL + 8ULL, bm)) break;
            if (bk64 == key64) {
                out_val = (((bm >> 32) & 0xffULL) != 0);
                return true;
            }
            if (bk64 == 0 && (bm == 0 || bm == 0x0000ff0000000000ULL)) break;
        }
    }

    (void)allow_dbg;
    return false;
}

[[maybe_unused]] inline bool WriteBoolArrayElement(const EdenDsmodHostApi& h, u64 ds, u32 hash, size_t element_idx, bool val) {
    if (!h.write_memory || ds < 0x100000) return false;
    for (u64 slot : {0x068ULL, 0x060ULL, 0x0c8ULL, 0x0c0ULL, 0x428ULL, 0x420ULL}) {
        u32 idx = 0, count = 0;
        u64 arr = 0;
        if (LookupSlotIndex(h, ds, slot, hash, idx, arr, count)) {
            for (u64 stride : {0x40ULL, 0x38ULL, 0x48ULL, 0x30ULL}) {
                const u64 entry_addr = arr + static_cast<u64>(idx) * stride;
                for (u64 ptr_off : {0x28ULL, 0x20ULL, 0x18ULL}) {
                    u64 data_ptr = 0;
                    if (!ReadGuest(h, entry_addr + ptr_off, data_ptr) || data_ptr < 0x100000) continue;
                    u32 len = 0;
                    if (ReadGuest(h, entry_addr + ptr_off - 8, len) && len > 0 && len <= 4096) {
                        if (element_idx >= len) continue;
                    }
                    // BoolArray in TotK stores bit-packed bytes at data_ptr + (element_idx >> 3)
                    uint8_t b = 0;
                    if (ReadGuest(h, data_ptr + (element_idx / 8), b)) {
                        if (val) b |= static_cast<uint8_t>(1U << (element_idx % 8));
                        else b &= static_cast<uint8_t>(~(1U << (element_idx % 8)));
                        WriteGuest(h, data_ptr + (element_idx / 8), b);
                        return true;
                    }
                }
            }
        }
    }
    return false;
}

inline bool ReadIntArray(const EdenDsmodHostApi& h, u64 ds, u32 hash1, u32 hash2, std::vector<s32>& out_vec, u32 max_len = 120, int schema_idx = -1) {
    for (u64 slot : {0x128ULL, 0x120ULL, 0x488ULL, 0x480ULL, 0x118ULL, 0x420ULL, 0x2a8ULL, 0x2a0ULL}) {
        u32 count = 0, cap = 0;
        u64 arr = 0, buckets = 0;
        bool valid = false;
        if (ReadGuest(h, ds + slot + 0x08, count) &&
            ReadGuest(h, ds + slot + 0x10, arr) &&
            ReadGuest(h, ds + slot + 0x18, buckets) &&
            ReadGuest(h, ds + slot + 0x24, cap) &&
            count > 0 && count <= 65536 && arr >= 0x100000) {
            valid = true;
        } else if (ReadGuest(h, ds + slot + 0x10, count) &&
                   ReadGuest(h, ds + slot + 0x18, arr) &&
                   ReadGuest(h, ds + slot + 0x20, buckets) &&
                   ReadGuest(h, ds + slot + 0x2c, cap) &&
                   count > 0 && count <= 65536 && arr >= 0x100000) {
            valid = true;
        }
        if (!valid) continue;

        auto extract_ints = [&](u64 entry_addr) -> std::vector<s32> {
            for (u64 ptr_off : {0x28ULL, 0x20ULL, 0x18ULL, 0x78ULL}) {
                u64 data_ptr = 0;
                if (!ReadGuest(h, entry_addr + ptr_off, data_ptr) || data_ptr < 0x100000) {
                    continue;
                }
                u32 len = 0;
                if (!ReadGuest(h, entry_addr + ptr_off - 8, len) || len == 0 || len > 1000) {
                    len = max_len;
                }
                const u32 read_len = std::min(len, max_len);
                std::vector<s32> res(read_len);
                if (ReadGuestBytes(h, data_ptr, res.data(), read_len * sizeof(s32))) {
                    return res;
                }
            }
            return {};
        };

        // 1. Primary Hash Lookup via Buckets
        u32 idx = 0, bcount = 0;
        u64 barr = 0;
        if (hash1 != 0 && LookupSlotDual(h, ds, slot, hash1, hash2, idx, barr, bcount)) {
            for (u64 stride : {0x40ULL, 0x48ULL, 0x38ULL, 0x30ULL, 0x50ULL}) {
                const u64 entry_addr = barr + static_cast<u64>(idx) * stride;
                auto res = extract_ints(entry_addr);
                if (!res.empty()) {
                    out_vec = std::move(res);
                    return true;
                }
            }
        }

        // Only use schema_idx fallback on the IntArray table (0x128 / 0x120)
        if (slot != 0x128ULL && slot != 0x120ULL) continue;

        // 2. Direct Schema Index via Bucket Lookup
        if (schema_idx >= 0 && buckets >= 0x100000 && cap > 0) {
            const u32 start_probe = static_cast<u32>(schema_idx) % cap;
            for (u32 step = 0; step < cap && step < 512; ++step) {
                const u32 cur_bidx = (start_probe + step) % cap;
                u32 b_schema = 0, b_entry_idx = 0;
                if (!ReadGuest(h, buckets + static_cast<u64>(cur_bidx) * 8, b_schema) ||
                    !ReadGuest(h, buckets + static_cast<u64>(cur_bidx) * 8 + 4, b_entry_idx)) {
                    break;
                }
                if (b_schema == static_cast<u32>(schema_idx)) {
                    if (b_entry_idx < count) {
                        for (u64 stride : {0x40ULL, 0x48ULL, 0x38ULL, 0x30ULL, 0x50ULL}) {
                            const u64 entry_addr = arr + static_cast<u64>(b_entry_idx) * stride;
                            auto res = extract_ints(entry_addr);
                            if (!res.empty()) {
                                out_vec = std::move(res);
                                return true;
                            }
                        }
                    }
                    break;
                }
                if (b_schema == 0) break;
            }
        }

        // 3. Direct Index fallback
        if (schema_idx >= 0 && static_cast<u32>(schema_idx) < count) {
            for (u64 stride : {0x40ULL, 0x48ULL, 0x38ULL, 0x30ULL, 0x50ULL}) {
                const u64 entry_addr = arr + static_cast<u64>(schema_idx) * stride;
                auto res = extract_ints(entry_addr);
                if (!res.empty()) {
                    out_vec = std::move(res);
                    return true;
                }
            }
        }
    }
    return false;
}

inline bool WriteIntArrayElement(const EdenDsmodHostApi& h, u64 ds, u32 hash1, u32 hash2, size_t element_idx, s32 val, int schema_idx = -1) {
    if (!h.write_memory || ds < 0x100000) return false;
    for (u64 slot : {0x128ULL, 0x120ULL, 0x488ULL, 0x480ULL, 0x118ULL, 0x420ULL, 0x2a0ULL}) {
        u32 count = 0, cap = 0;
        u64 arr = 0, buckets = 0;
        bool valid = false;
        if (ReadGuest(h, ds + slot + 0x08, count) &&
            ReadGuest(h, ds + slot + 0x10, arr) &&
            ReadGuest(h, ds + slot + 0x18, buckets) &&
            ReadGuest(h, ds + slot + 0x24, cap) &&
            count > 0 && count <= 65536 && arr >= 0x100000) {
            valid = true;
        } else if (ReadGuest(h, ds + slot + 0x10, count) &&
                   ReadGuest(h, ds + slot + 0x18, arr) &&
                   ReadGuest(h, ds + slot + 0x20, buckets) &&
                   ReadGuest(h, ds + slot + 0x2c, cap) &&
                   count > 0 && count <= 65536 && arr >= 0x100000) {
            valid = true;
        }
        if (!valid) continue;

        auto write_elem = [&](u64 entry_addr) -> bool {
            for (u64 ptr_off : {0x28ULL, 0x20ULL, 0x18ULL, 0x78ULL}) {
                u64 data_ptr = 0;
                if (!ReadGuest(h, entry_addr + ptr_off, data_ptr) || data_ptr < 0x100000) {
                    continue;
                }
                u32 len = 0;
                if (!ReadGuest(h, entry_addr + ptr_off - 8, len) || len == 0 || len > 1000) {
                    len = 256;
                }
                if (element_idx < len) {
                    bool ok = WriteGuest(h, data_ptr + static_cast<u64>(element_idx) * sizeof(s32), val);
                    if (ok && h.log) {
                        char log_w[160];
                        std::snprintf(log_w, sizeof(log_w), "[TOTK_WRITE_OK] slot=0x%llx entry=0x%llx ptr=0x%llx idx=%zu val=%d",
                                      static_cast<unsigned long long>(slot),
                                      static_cast<unsigned long long>(entry_addr),
                                      static_cast<unsigned long long>(data_ptr),
                                      element_idx, val);
                        h.log(h.userdata, EDEN_DSMOD_LOG_INFO, log_w);
                    }
                    return ok;
                }
            }
            return false;
        };

        // 1. Primary Hash Lookup via Buckets
        u32 idx = 0, bcount = 0;
        u64 barr = 0;
        if (hash1 != 0 && LookupSlotDual(h, ds, slot, hash1, hash2, idx, barr, bcount)) {
            for (u64 stride : {0x40ULL, 0x48ULL, 0x38ULL, 0x30ULL, 0x50ULL}) {
                const u64 entry_addr = barr + static_cast<u64>(idx) * stride;
                if (write_elem(entry_addr)) return true;
            }
        }

        // Only use schema_idx fallback on the IntArray table (0x128 / 0x120)
        if (slot != 0x128ULL && slot != 0x120ULL) continue;

        // 2. Direct Schema Index via Bucket Lookup
        if (schema_idx >= 0 && buckets >= 0x100000 && cap > 0) {
            const u32 start_probe = static_cast<u32>(schema_idx) % cap;
            for (u32 step = 0; step < cap && step < 512; ++step) {
                const u32 cur_bidx = (start_probe + step) % cap;
                u32 b_schema = 0, b_entry_idx = 0;
                if (!ReadGuest(h, buckets + static_cast<u64>(cur_bidx) * 8, b_schema) ||
                    !ReadGuest(h, buckets + static_cast<u64>(cur_bidx) * 8 + 4, b_entry_idx)) {
                    break;
                }
                if (b_schema == static_cast<u32>(schema_idx)) {
                    if (b_entry_idx < count) {
                        for (u64 stride : {0x40ULL, 0x48ULL, 0x38ULL, 0x30ULL, 0x50ULL}) {
                            const u64 entry_addr = arr + static_cast<u64>(b_entry_idx) * stride;
                            if (write_elem(entry_addr)) return true;
                        }
                    }
                    break;
                }
                if (b_schema == 0) break;
            }
        }

        // 3. Direct Index fallback
        if (schema_idx >= 0 && static_cast<u32>(schema_idx) < count) {
            for (u64 stride : {0x40ULL, 0x48ULL, 0x38ULL, 0x30ULL, 0x50ULL}) {
                const u64 entry_addr = arr + static_cast<u64>(schema_idx) * stride;
                if (write_elem(entry_addr)) return true;
            }
        }
    }
    return false;
}

inline bool ReadEnumArray(const EdenDsmodHostApi& h, u64 ds, u32 hash, std::vector<u32>& out_vec, u32 max_len = 120) {
    constexpr u32 kNoneHash = 0xb6efd429U; // mmh3("None")
    static bool s_logged_diag = false;
    u64 hit_slot = 0, hit_arr = 0;
    u32 hit_idx = 0;
    std::vector<u32> fallback_vec;
    for (u64 slot : {0x2a8ULL, 0x2a0ULL, 0x298ULL, 0x290ULL, 0x248ULL, 0x240ULL}) {
        u32 idx = 0, count = 0;
        u64 arr = 0;
        if (!LookupSlotIndex(h, ds, slot, hash, idx, arr, count)) {
            continue;
        }
        hit_slot = slot;
        hit_idx = idx;
        hit_arr = arr;
        for (u64 stride : {0x40ULL, 0x48ULL, 0x50ULL, 0x58ULL, 0x60ULL, 0x38ULL, 0x68ULL, 0x70ULL, 0x78ULL, 0x80ULL, 0x88ULL, 0x90ULL}) {
            const u64 entry_addr = arr + static_cast<u64>(idx) * stride;
            for (u64 ptr_off = 0x18ULL; ptr_off <= 0x80ULL; ptr_off += 8ULL) {
                u64 data_ptr = 0;
                if (!ReadGuest(h, entry_addr + ptr_off, data_ptr) || data_ptr < 0x100000 || (data_ptr & 3ULL)) {
                    continue;
                }
                u32 len = 0;
                if (!ReadGuest(h, entry_addr + ptr_off - 8, len) || len < 30 || len > 512) {
                    continue;
                }
                const u32 read_len = std::min(len, max_len);
                std::vector<u32> res(read_len);
                if (!ReadGuestBytes(h, data_ptr, res.data(), read_len * sizeof(u32))) {
                    continue;
                }
                // Skip the static GameEffect enum definition table (None, ResistHot, ResistBurn, ResistCold...)
                if (res.size() >= 4 && res[1] == 0x1df7a011U && res[2] == 0x11383afdU && res[3] == 0x9b6d98fbU) {
                    continue;
                }
                u32 valid_hits = 0;
                u32 non_none_hits = 0;
                for (u32 v : res) {
                    if (v == kNoneHash || v == 0xb6eede09U) {
                        ++valid_hits;
                    } else if (totk_bonus::FindBonusByEnumHashOnly(v) != nullptr) {
                        ++valid_hits;
                        ++non_none_hits;
                    }
                }
                if (valid_hits >= read_len / 2 && valid_hits >= 10) {
                    if (non_none_hits > 0) {
                        out_vec = std::move(res);
                        return true;
                    }
                    if (fallback_vec.empty()) {
                        fallback_vec = std::move(res);
                    }
                }
            }
        }
    }
    if (!fallback_vec.empty()) {
        out_vec = std::move(fallback_vec);
        return true;
    }
    if (!s_logged_diag && h.log) {
        s_logged_diag = true;
        char lbuf[160];
        std::snprintf(lbuf, sizeof(lbuf), "[TOTK_ENUMA] hash=0x%08x hit_slot=0x%llx idx=%u arr=0x%llx",
                      hash, static_cast<unsigned long long>(hit_slot), hit_idx, static_cast<unsigned long long>(hit_arr));
        h.log(h.userdata, EDEN_DSMOD_LOG_INFO, lbuf);
    }
    return false;
}

inline std::atomic<bool>& IsBuild143Ref() {
    static std::atomic<bool> is_143{false};
    return is_143;
}

inline bool IsBuild143() {
    return IsBuild143Ref().load(std::memory_order_relaxed);
}

inline u64 GetPouchMgrAddr(const EdenDsmodHostApi& h) {
    if (!h.main_base || !h.read_memory) return 0;
    const u64 main_span = std::max<u64>(h.main_size, 0x5000000ULL);
    auto is_outside_main = [&](u64 ptr) -> bool {
        return ptr < h.main_base || ptr >= h.main_base + main_span;
    };
    struct PouchSlot { u64 off; bool direct; };
    static constexpr PouchSlot kPouchMgrOffsets[] = {
        {0x4621028ULL, false}, // 1.2.0 (.got -> sInstance)
        {0x455db58ULL, false}, // 1.0.0 (.got -> sInstance)
        {0x3a81678ULL, true},  // 1.4.3 (direct sInstance)
    };
    for (const auto& slot : kPouchMgrOffsets) {
        u64 sinst_ptr = 0;
        if (!ReadGuest(h, h.main_base + slot.off, sinst_ptr) || sinst_ptr < 0x100000 || (sinst_ptr & 7ULL)) {
            continue;
        }
        if (slot.direct) {
            u32 buf_idx = 0;
            u64 pm1f0 = 0;
            if (is_outside_main(sinst_ptr) &&
                ReadGuest(h, sinst_ptr + 0x188ULL, buf_idx) && buf_idx < 2 &&
                ReadGuest(h, sinst_ptr + 0x1f0ULL, pm1f0)) {
                return sinst_ptr;
            }
            continue;
        }
        u64 pm = 0;
        if (ReadGuest(h, sinst_ptr, pm) && pm >= 0x100000 && (pm & 7ULL) == 0) {
            u64 vtbl = 0;
            if (ReadGuest(h, pm + 0x0ULL, vtbl) && vtbl >= 0x100000 && (vtbl & 7ULL) == 0) {
                return pm;
            }
        }
        // Fallback if off points directly to sInstance
        u64 vtbl_direct = 0;
        if (ReadGuest(h, sinst_ptr + 0x0ULL, vtbl_direct) && vtbl_direct >= 0x100000 && (vtbl_direct & 7ULL) == 0 &&
            is_outside_main(sinst_ptr)) {
            return sinst_ptr;
        }
    }
    return 0;
}

inline s32 ResolveActiveEquipBuf(const EdenDsmodHostApi& h) {
    u64 pm = GetPouchMgrAddr(h);
    if (pm >= 0x100000) {
        u32 buf_idx = 0;
        if (ReadGuest(h, pm + 0x188ULL, buf_idx) && buf_idx < 2) {
            return static_cast<s32>(buf_idx);
        }
    }
    return 0;
}

inline void TriggerEquipmentRefresh(const EdenDsmodHostApi& h, int category, int part_idx, s32 slot_idx,
                                    const std::string& actor, const std::string& fuse_actor, s32 cur_life);

inline bool QueueIntArrayElement(const EdenDsmodHostApi& h, u64 ds, u32 hash1,
                                 u32 element_idx, s32 val, s32 schema_idx = -1) {
    if (!h.write_memory || ds < 0x100000) return false;
    for (u64 slot : {0x128ULL, 0x120ULL}) {
        u32 count = 0, cap = 0, q_cap = 0, q_state = 0;
        u64 arr = 0, buckets = 0, q_arr = 0;
        const bool read_ok =
            ReadGuest(h, ds + slot + 0x08, count) &&
            ReadGuest(h, ds + slot + 0x10, arr) &&
            ReadGuest(h, ds + slot + 0x18, buckets) &&
            ReadGuest(h, ds + slot + 0x24, cap) &&
            ReadGuest(h, ds + slot + 0x28, q_cap) &&
            ReadGuest(h, ds + slot + 0x30, q_arr) &&
            ReadGuest(h, ds + slot + 0x38, q_state);
        if (!read_ok) continue;

        if (count == 0 || count > 65536 || arr < 0x100000 || buckets < 0x100000 ||
            cap == 0 || cap > 65536 || q_arr < 0x100000 || q_cap == 0 || q_cap > 65536) {
            if (h.log) {
                char msg[224];
                std::snprintf(msg, sizeof(msg),
                    "[TOTK_QUEUE_DBG] skip slot=0x%llx cnt=%u cap=%u arr=0x%llx b=0x%llx q_cap=%u q_arr=0x%llx q_state=0x%x",
                    static_cast<unsigned long long>(slot), count, cap,
                    static_cast<unsigned long long>(arr), static_cast<unsigned long long>(buckets),
                    q_cap, static_cast<unsigned long long>(q_arr), q_state);
                h.log(h.userdata, EDEN_DSMOD_LOG_INFO, msg);
            }
            continue;
        }

        u32 var_id = 0;
        if (hash1 != 0) {
            const u32 start = hash1 % cap;
            for (u32 step = 0; step < cap && step < 512; ++step) {
                const u32 cur = (start + step) % cap;
                u32 b_key = 0;
                if (!ReadGuest(h, buckets + static_cast<u64>(cur) * 8ULL, b_key)) break;
                if (b_key == hash1) {
                    var_id = hash1;
                    break;
                }
                if (b_key == 0) break;
            }
        }
        if (var_id == 0 && schema_idx >= 0) {
            for (u32 b = 0; b < cap; ++b) {
                u32 b_key = 0, b_entry_idx = 0;
                if (!ReadGuest(h, buckets + static_cast<u64>(b) * 8ULL, b_key) ||
                    !ReadGuest(h, buckets + static_cast<u64>(b) * 8ULL + 4ULL, b_entry_idx)) {
                    break;
                }
                if (b_key != 0 && b_entry_idx == static_cast<u32>(schema_idx)) {
                    var_id = b_key;
                    break;
                }
            }
        }

        const u32 write_cnt = q_state & 0xfffffU;
        const u32 commit_cnt = (q_state >> 20) & 0xffU;
        if (var_id != 0 && write_cnt < q_cap) {
            struct IntArrayWriteReq {
                s32 new_val;
                s32 elem_idx;
                u32 var_id;
                u32 pad;
            };
            const IntArrayWriteReq req{val, static_cast<s32>(element_idx), var_id, 0};
            const u64 req_addr = q_arr + static_cast<u64>(write_cnt) * sizeof(IntArrayWriteReq);
            const u32 next_commit = ((q_state & 0x0ff00000U) != 0x0ff00000U)
                ? (((commit_cnt + 1U) & 0xffU) << 20)
                : 0U;
            const u32 new_state = (q_state & 0xf0000000U) | next_commit | ((write_cnt + 1U) & 0xfffffU);
            if (WriteGuest(h, req_addr, req) && WriteGuest(h, ds + slot + 0x38, new_state)) {
                s32 dirty_cnt = 0;
                ReadGuest(h, ds + slot + 0x50, dirty_cnt);
                if (h.log) {
                    char msg[192];
                    std::snprintf(msg, sizeof(msg),
                        "[TOTK_QUEUE_INT] slot=0x%llx var=0x%08x idx=%u val=%d q_cap=%u q_state=0x%x->0x%x dirty=%d",
                        static_cast<unsigned long long>(slot), var_id, element_idx, val,
                        q_cap, q_state, new_state, dirty_cnt);
                    h.log(h.userdata, EDEN_DSMOD_LOG_INFO, msg);
                }
                return true;
            }
        }
        if (h.log) {
            char msg[192];
            std::snprintf(msg, sizeof(msg),
                "[TOTK_QUEUE_DBG] fail slot=0x%llx hash=0x%08x var=0x%08x q_cap=%u q_state=0x%x",
                static_cast<unsigned long long>(slot), hash1, var_id, q_cap, q_state);
            h.log(h.userdata, EDEN_DSMOD_LOG_INFO, msg);
        }
    }
    return WriteIntArrayElement(h, ds, hash1, 0, element_idx, val, schema_idx);
}

inline bool IsValidActorName(const char* s, size_t max_len = 64) {
    if (!s || !std::isalnum(static_cast<unsigned char>(s[0]))) return false;
    size_t len = 0;
    while (len < max_len && s[len] != '\0') {
        char c = s[len];
        if (!std::isalnum(static_cast<unsigned char>(c)) && c != '_' && c != '-') return false;
        ++len;
    }
    return len >= 3;
}

inline std::string ExtractSafeString64(const EdenDsmodHostApi& h, u64 fixed_str_addr) {
    std::array<char, 80> raw{};
    if (!ReadGuestBytes(h, fixed_str_addr, raw.data(), raw.size())) {
        return {};
    }
    raw[raw.size() - 1] = '\0';
    if (IsValidActorName(raw.data())) {
        return std::string(raw.data());
    }
    u64 cstr_ptr = 0;
    std::memcpy(&cstr_ptr, raw.data(), 8);
    if (cstr_ptr >= fixed_str_addr + 8 && cstr_ptr <= fixed_str_addr + 32) {
        const size_t off = static_cast<size_t>(cstr_ptr - fixed_str_addr);
        if (raw[off] == '\0') {
            return {};
        }
        if (IsValidActorName(raw.data() + off)) {
            return std::string(raw.data() + off);
        }
        return {};
    }
    if (cstr_ptr >= 0x100000 && (cstr_ptr & 0xff00000000000000ULL) == 0) {
        std::array<char, 64> ext{};
        if (ReadGuestBytes(h, cstr_ptr, ext.data(), ext.size())) {
            ext[ext.size() - 1] = '\0';
            if (IsValidActorName(ext.data())) {
                return std::string(ext.data());
            }
        }
    }
    if (IsValidActorName(raw.data() + 8)) {
        return std::string(raw.data() + 8);
    }
    if (IsValidActorName(raw.data() + 0x10)) {
        return std::string(raw.data() + 0x10);
    }
    if (IsValidActorName(raw.data() + 0x18)) {
        return std::string(raw.data() + 0x18);
    }
    return {};
}

inline bool ReadString64(const EdenDsmodHostApi& h, u64 ds, u32 hash1, u32 hash2, std::string& out_str) {
    auto is_valid_equip_actor = [](const char* s, size_t max_len = 63) -> size_t {
        if (!s || !std::isupper(static_cast<unsigned char>(s[0]))) return 0;
        size_t len = 0;
        bool has_underscore = false;
        while (len < max_len && s[len] != '\0') {
            const char c = s[len];
            if (!std::isalnum(static_cast<unsigned char>(c)) && c != '_') return 0;
            if (c == '_') has_underscore = true;
            ++len;
        }
        if (!has_underscore || len < 6) return 0;
        if ( std::strncmp(s, "Weapon_", 7) == 0 ||
             std::strncmp(s, "Armor_", 6) == 0 ||
             std::strncmp(s, "Item_", 5) == 0 ||
             std::strncmp(s, "SpObj_", 6) == 0 ||
             std::strncmp(s, "Obj_", 4) == 0 ) {
            return len;
        }
        return 0;
    };
    for (u64 slot : {0x608ULL, 0x600ULL, 0x5a8ULL, 0x540ULL, 0x660ULL, 0x780ULL}) {
        u32 idx = 0, count = 0;
        u64 arr = 0;
        if (LookupSlotDual(h, ds, slot, hash1, hash2, idx, arr, count)) {
            for (u64 stride : {0x90ULL, 0x80ULL, 0x70ULL, 0x108ULL, 0x60ULL, 0x50ULL}) {
                const u64 entry_addr = arr + static_cast<u64>(idx) * stride;

                // 1. Check heap string pointers
                for (u64 ptr_off : {0x68ULL, 0x78ULL, 0x18ULL, 0x28ULL, 0x0ULL}) {
                    u64 raw_ptr = 0;
                    if (ReadGuest(h, entry_addr + ptr_off, raw_ptr) && raw_ptr >= 0x100000 && (raw_ptr & 0xff00000000000000ULL) == 0) {
                        std::array<char, 64> sbuf{};
                        if (ReadGuestBytes(h, raw_ptr, sbuf.data(), sizeof(sbuf) - 1)) {
                            const size_t len = is_valid_equip_actor(sbuf.data());
                            if (len > 0) {
                                out_str.assign(sbuf.data(), len);
                                return true;
                            }
                        }
                    }
                }

                // 2. Check inline string buffer
                std::array<uint8_t, 0x90> buf{};
                if (ReadGuestBytes(h, entry_addr, buf.data(), buf.size())) {
                    for (size_t off = 0x18; off + 0x50 <= 0x90; off += 8) {
                        u64 ptr = 0;
                        s32 cap = 0;
                        std::memcpy(&ptr, buf.data() + off, 8);
                        std::memcpy(&cap, buf.data() + off + 8, 4);
                        if (cap == 64 && ptr == entry_addr + off + 0x10) {
                            const char* s = reinterpret_cast<const char*>(buf.data() + off + 0x10);
                            const size_t len = is_valid_equip_actor(s);
                            if (len > 0) {
                                out_str.assign(s, len);
                                return true;
                            }
                        }
                    }
                    const char* s = reinterpret_cast<const char*>(buf.data() + 0x18);
                    if (size_t len = is_valid_equip_actor(s); len > 0) {
                        out_str.assign(s, len);
                        return true;
                    }
                    const char* s2 = reinterpret_cast<const char*>(buf.data() + 0x28);
                    if (size_t len = is_valid_equip_actor(s2); len > 0) {
                        out_str.assign(s2, len);
                        return true;
                    }
                }
            }
        }
    }
    return false;
}

[[maybe_unused]] inline bool WriteString64(const EdenDsmodHostApi& h, u64 ds, u32 hash1, u32 hash2, const std::string& str) {
    if (!h.write_memory || ds < 0x100000 || str.empty() || str.size() > 63) return false;
    for (u64 slot : {0x608ULL, 0x600ULL, 0x5a8ULL, 0x540ULL, 0x660ULL, 0x780ULL}) {
        u32 idx = 0, count = 0;
        u64 arr = 0;
        if (LookupSlotDual(h, ds, slot, hash1, hash2, idx, arr, count)) {
            for (u64 stride : {0x90ULL, 0x80ULL, 0x70ULL, 0x108ULL, 0x60ULL, 0x50ULL}) {
                const u64 entry_addr = arr + static_cast<u64>(idx) * stride;

                // 1. Check heap string pointers
                for (u64 ptr_off : {0x68ULL, 0x78ULL, 0x18ULL, 0x28ULL, 0x0ULL}) {
                    u64 raw_ptr = 0;
                    if (ReadGuest(h, entry_addr + ptr_off, raw_ptr) && raw_ptr >= 0x100000 && (raw_ptr & 0xff00000000000000ULL) == 0) {
                        std::array<char, 64> sbuf{};
                        if (ReadGuestBytes(h, raw_ptr, sbuf.data(), sizeof(sbuf) - 1)) {
                            if (std::isalnum(static_cast<unsigned char>(sbuf[0]))) {
                                char wbuf[64]{};
                                std::strncpy(wbuf, str.c_str(), sizeof(wbuf) - 1);
                                return WriteGuestBytes(h, raw_ptr, wbuf, sizeof(wbuf));
                            }
                        }
                    }
                }

                // 2. Check inline string buffer
                std::array<uint8_t, 0x90> buf{};
                if (ReadGuestBytes(h, entry_addr, buf.data(), buf.size())) {
                    for (size_t off = 0x18; off + 0x50 <= 0x90; off += 8) {
                        u64 ptr = 0;
                        s32 cap = 0;
                        std::memcpy(&ptr, buf.data() + off, 8);
                        std::memcpy(&cap, buf.data() + off + 8, 4);
                        if (cap == 64 && ptr == entry_addr + off + 0x10) {
                            char wbuf[64]{};
                            std::strncpy(wbuf, str.c_str(), sizeof(wbuf) - 1);
                            return WriteGuestBytes(h, entry_addr + off + 0x10, wbuf, sizeof(wbuf));
                        }
                    }
                    const char* s = reinterpret_cast<const char*>(buf.data() + 0x18);
                    if (std::isalnum(static_cast<unsigned char>(s[0]))) {
                        char wbuf[64]{};
                        std::strncpy(wbuf, str.c_str(), sizeof(wbuf) - 1);
                        return WriteGuestBytes(h, entry_addr + 0x18, wbuf, sizeof(wbuf));
                    }
                }
            }
        }
    }
    return false;
}

inline bool ReadString64Array(const EdenDsmodHostApi& h, u64 ds, u32 hash1, u32 hash2,
                             std::vector<std::string>& out_vec, u32 max_len = 60,
                             int schema_idx = -1, const char* prefix_filter = nullptr) {
    for (u64 slot : {0x668ULL, 0x660ULL, 0x608ULL, 0x600ULL, 0x640ULL, 0x5a8ULL, 0x780ULL, 0x480ULL}) {
        u32 count = 0, cap = 0;
        u64 arr = 0, buckets = 0;
        bool valid_desc = false;
        if (ReadGuest(h, ds + slot + 0x08, count) &&
            ReadGuest(h, ds + slot + 0x10, arr) &&
            ReadGuest(h, ds + slot + 0x18, buckets) &&
            ReadGuest(h, ds + slot + 0x24, cap) &&
            count > 0 && count <= 65536 && arr >= 0x100000) {
            valid_desc = true;
        } else if (ReadGuest(h, ds + slot + 0x10, count) &&
                   ReadGuest(h, ds + slot + 0x18, arr) &&
                   ReadGuest(h, ds + slot + 0x20, buckets) &&
                   ReadGuest(h, ds + slot + 0x2c, cap) &&
                   count > 0 && count <= 65536 && arr >= 0x100000) {
            valid_desc = true;
        }
        if (!valid_desc) continue;

        auto extract_entries = [&](u64 entry_addr) -> std::vector<std::string> {
            for (u64 ptr_off : {0x78ULL, 0x70ULL, 0x68ULL, 0x28ULL, 0x20ULL}) {
                u64 elem_arr = 0;
                if (!ReadGuest(h, entry_addr + ptr_off, elem_arr) || elem_arr < 0x100000) {
                    continue;
                }
                u32 len = 0;
                if (!ReadGuest(h, entry_addr + ptr_off - 8, len) || len == 0 || len > 1000) {
                    len = max_len;
                }
                for (u64 elem_stride : {0x50ULL, 0x48ULL, 0x40ULL, 0x60ULL}) {
                    const u32 read_len = std::min(len, max_len);
                    std::vector<std::string> temp_vec;
                    temp_vec.reserve(read_len);
                    bool has_non_empty = false;
                    for (u32 i = 0; i < read_len; ++i) {
                        const u64 item_addr = elem_arr + static_cast<u64>(i) * elem_stride;
                        std::string s = ExtractSafeString64(h, item_addr);
                        if (!s.empty()) {
                            has_non_empty = true;
                        }
                        temp_vec.push_back(std::move(s));
                    }
                    if (has_non_empty) {
                        return temp_vec;
                    }
                }
            }
            return {};
        };

        // 1. Direct Hash Lookup via Buckets
        u32 idx = 0, bcount = 0;
        u64 barr = 0;
        if (LookupSlotDual(h, ds, slot, hash1, hash2, idx, barr, bcount)) {
            for (u64 stride : {0x90ULL, 0x88ULL, 0x80ULL, 0x98ULL, 0x108ULL}) {
                const u64 entry_addr = barr + static_cast<u64>(idx) * stride;
                auto res = extract_entries(entry_addr);
                if (!res.empty()) {
                    out_vec = std::move(res);
                    return true;
                }
            }
        }

        // 2. Direct Scan by Prefix Filter (robust across all game updates)
        if (prefix_filter && prefix_filter[0]) {
            const size_t pflen = std::strlen(prefix_filter);
            const u32 scan_max = std::min<u32>(count, 80);
            for (u32 k = 0; k < scan_max; ++k) {
                for (u64 stride : {0x90ULL, 0x88ULL, 0x80ULL, 0x98ULL}) {
                    const u64 entry_addr = arr + static_cast<u64>(k) * stride;
                    auto res = extract_entries(entry_addr);
                    if (!res.empty()) {
                        bool match = false;
                        for (const auto& item_str : res) {
                            if (!item_str.empty()) {
                                if (std::strncmp(item_str.c_str(), prefix_filter, pflen) == 0) {
                                    match = true;
                                }
                                break;
                            }
                        }
                        if (match) {
                            out_vec = std::move(res);
                            return true;
                        }
                    }
                }
            }
        }

        // 3. Direct Index fallback
        if (schema_idx >= 0 && static_cast<u32>(schema_idx) < count) {
            for (u64 stride : {0x90ULL, 0x88ULL, 0x80ULL, 0x98ULL, 0x108ULL}) {
                const u64 entry_addr = arr + static_cast<u64>(schema_idx) * stride;
                auto res = extract_entries(entry_addr);
                if (!res.empty()) {
                    if (!prefix_filter) {
                        out_vec = std::move(res);
                        return true;
                    }
                    bool match = false;
                    for (const auto& item_str : res) {
                        if (!item_str.empty()) {
                            if (std::strncmp(item_str.c_str(), prefix_filter, std::strlen(prefix_filter)) == 0) {
                                match = true;
                            }
                            break;
                        }
                    }
                    if (match) {
                        out_vec = std::move(res);
                        return true;
                    }
                }
            }
        }
    }
    return false;
}

inline bool WriteString64ArrayElement(const EdenDsmodHostApi& h, u64 ds, u32 hash1, u32 hash2,
                                      size_t element_idx, const std::string& val, int schema_idx = -1) {
    if (!h.write_memory || ds < 0x100000 || val.size() > 63) return false;
    for (u64 slot : {0x668ULL, 0x660ULL, 0x608ULL, 0x600ULL, 0x640ULL, 0x5a8ULL, 0x780ULL, 0x480ULL}) {
        u32 count = 0, cap = 0;
        u64 arr = 0, buckets = 0;
        bool valid_desc = false;
        if (ReadGuest(h, ds + slot + 0x08, count) &&
            ReadGuest(h, ds + slot + 0x10, arr) &&
            ReadGuest(h, ds + slot + 0x18, buckets) &&
            ReadGuest(h, ds + slot + 0x24, cap) &&
            count > 0 && count <= 65536 && arr >= 0x100000) {
            valid_desc = true;
        } else if (ReadGuest(h, ds + slot + 0x10, count) &&
                   ReadGuest(h, ds + slot + 0x18, arr) &&
                   ReadGuest(h, ds + slot + 0x20, buckets) &&
                   ReadGuest(h, ds + slot + 0x2c, cap) &&
                   count > 0 && count <= 65536 && arr >= 0x100000) {
            valid_desc = true;
        }
        if (!valid_desc) continue;

        auto write_entry = [&](u64 entry_addr) -> bool {
            for (u64 ptr_off : {0x78ULL, 0x70ULL, 0x68ULL, 0x28ULL, 0x20ULL}) {
                u64 elem_arr = 0;
                if (!ReadGuest(h, entry_addr + ptr_off, elem_arr) || elem_arr < 0x100000) continue;
                u32 len = 0;
                if (!ReadGuest(h, entry_addr + ptr_off - 8, len) || len == 0 || len > 1000) len = 120;
                if (element_idx >= len) continue;
                for (u64 elem_stride : {0x50ULL, 0x48ULL, 0x40ULL, 0x60ULL}) {
                    const u64 item_addr = elem_arr + static_cast<u64>(element_idx) * elem_stride;
                    u64 str_ptr = 0;
                    s32 str_cap = 0;
                    if (ReadGuest(h, item_addr + 0x08, str_ptr) && ReadGuest(h, item_addr + 0x10, str_cap) &&
                        str_ptr >= 0x100000 && str_cap >= 16 && str_cap <= 256) {
                        char wbuf[64]{};
                        if (!val.empty()) std::strncpy(wbuf, val.c_str(), sizeof(wbuf) - 1);
                        return WriteGuestBytes(h, str_ptr, wbuf, sizeof(wbuf));
                    }
                    u64 str_ptr0 = 0;
                    s32 str_cap0 = 0;
                    if (ReadGuest(h, item_addr, str_ptr0) && ReadGuest(h, item_addr + 0x08, str_cap0) &&
                        str_ptr0 >= 0x100000 && str_cap0 >= 16 && str_cap0 <= 256) {
                        char wbuf[64]{};
                        if (!val.empty()) std::strncpy(wbuf, val.c_str(), sizeof(wbuf) - 1);
                        return WriteGuestBytes(h, str_ptr0, wbuf, sizeof(wbuf));
                    }
                }
            }
            return false;
        };

        u32 idx = 0, bcount = 0;
        u64 barr = 0;
        if (LookupSlotDual(h, ds, slot, hash1, hash2, idx, barr, bcount)) {
            for (u64 stride : {0x90ULL, 0x88ULL, 0x80ULL, 0x98ULL, 0x108ULL}) {
                if (write_entry(barr + static_cast<u64>(idx) * stride)) return true;
            }
        }
        if (schema_idx >= 0 && static_cast<u32>(schema_idx) < count) {
            for (u64 stride : {0x90ULL, 0x88ULL, 0x80ULL, 0x98ULL, 0x108ULL}) {
                if (write_entry(arr + static_cast<u64>(schema_idx) * stride)) return true;
            }
        }
    }
    return false;
}

inline bool ReadEnum(const EdenDsmodHostApi& h, u64 ds, u32 hash, s32& out_val, u64* out_val_addr = nullptr) {
    for (u64 slot : {0x248ULL, 0x240ULL}) {
        u32 idx = 0, count = 0;
        u64 arr = 0;
        if (LookupSlotIndex(h, ds, slot, hash, idx, arr, count)) {
            // Verified TOTK Enum struct layout: stride = 0x38, default at +0x18, live value at +0x1c (and +0x20)
            const u64 entry38 = arr + static_cast<u64>(idx) * 0x38ULL;
            s32 test_val = 0;
            if (ReadGuest(h, entry38 + 0x1cULL, test_val)) {
                out_val = test_val;
                if (out_val_addr) *out_val_addr = entry38 + 0x1cULL;
                return true;
            }
        }
    }
    return false;
}

inline bool IsShrineUnlocked(const EdenDsmodHostApi& h, u64 ds, const totk_data::WarpFlagEntry* wf,
                             u32* out_st43 = nullptr, u32* out_st378 = nullptr) {
    if (!wf || wf->flag_type != 1 || ds < 0x100000) return false;
    s32 v1 = 0, v2 = 0;
    const bool ok1 = ReadEnum(h, ds, wf->gd_hash, v1);
    const u32 u1 = static_cast<u32>(v1);
    if (out_st43) *out_st43 = ok1 ? u1 : 0U;
    // Verified in 1.2.0 (0x01a9a5cc..0x01a9a7a0):
    //   Struct[43] (Location_DungeonNNN): Open (0x1818ec02), Enter (0x7e731eee), Clear (0x62965740)
    //   Struct[378] (DungeonNNN): PointAndActiveWarp (0x5d07718e), Open (0x1818ec02), Enter (0x7e731eee), Clear (0x62965740)
    //   (Exclude Hidden=0x04a35d72, Close=0x8a88c430, Appear=0x7698141c, Point=0xbca71842 which are NOT warp-unlocked!)
    if (ok1 && (u1 == 0x1818ec02U || u1 == 0x7e731eeeU || u1 == 0x62965740U)) {
        return true;
    }
    if (wf->gd_hash2 != 0) {
        const bool ok2 = ReadEnum(h, ds, wf->gd_hash2, v2);
        const u32 u2 = static_cast<u32>(v2);
        if (out_st378) *out_st378 = ok2 ? u2 : 0U;
        if (ok2 && (u2 == 0x5d07718eU || u2 == 0x1818ec02U || u2 == 0x7e731eeeU || u2 == 0x62965740U)) {
            return true;
        }
    }
    return false;
}

inline bool WriteEnum(const EdenDsmodHostApi& h, u64 ds, u32 hash, s32 val) {
    for (u64 slot : {0x248ULL, 0x240ULL, 0x2a8ULL, 0x2a0ULL}) {
        u32 idx = 0, count = 0;
        u64 arr = 0;
        if (LookupSlotIndex(h, ds, slot, hash, idx, arr, count)) {
            WriteGuest(h, arr + static_cast<u64>(idx) * 4ULL, val);
            for (u64 stride : {0x38ULL, 0x30ULL, 0x28ULL}) {
                for (u64 off : {0x1cULL, 0x18ULL}) {
                    WriteGuest(h, arr + static_cast<u64>(idx) * stride + off, val);
                }
            }
            return true;
        }
    }
    return false;
}

inline bool ValidatePlayerMgrOffset(const EdenDsmodHostApi& h, u64 off,
                                    const std::array<float, 3>& expected_xyz,
                                    u64& out_actor, u64& out_tr, u64& out_pos_obj,
                                    u64& out_actor_pos_off) {
    out_actor = 0;
    out_tr = 0;
    out_pos_obj = 0;
    out_actor_pos_off = 0;
    if (!h.main_base || !off) return false;
    u64 p1 = 0, p2 = 0, player_actor = 0;
    if (!ReadGuest(h, h.main_base + off, p1) || p1 < 0x100000 || (p1 & 7ULL)) return false;
    if (!ReadGuest(h, p1 + 0x0ULL, p2) || p2 < 0x100000 || (p2 & 7ULL)) return false;
    if (!ReadGuest(h, p2 + 0x60ULL, player_actor) || player_actor < 0x100000 || (player_actor & 7ULL)) return false;

    const bool has_expected = (std::abs(expected_xyz[0]) > 0.5f || std::abs(expected_xyz[2]) > 0.5f);
    struct Layout { u64 tr_off; u64 pos_off; };
    static constexpr Layout kLayouts[] = {
        {0x220ULL, 0x2acULL}, // 1.0.0 verified (0x01256c7c, 0x00af433c)
        {0x228ULL, 0x2f0ULL}, // 1.2.0 / 1.2.1
        {0x220ULL, 0x2e8ULL}, // alt
    };
    for (const auto& lay : kLayouts) {
        u64 tr = 0;
        if (!ReadGuest(h, player_actor + lay.tr_off, tr) || tr < 0x100000 || (tr & 7ULL)) continue;
        std::array<float, 3> xyz{};
        if (!ReadGuest(h, player_actor + lay.pos_off, xyz)) continue;
        if (!std::isfinite(xyz[0]) || !std::isfinite(xyz[1]) || !std::isfinite(xyz[2])) continue;
        if (has_expected) {
            if (std::abs(xyz[0] - expected_xyz[0]) > 50.0f || std::abs(xyz[2] - expected_xyz[2]) > 50.0f) {
                continue;
            }
        } else if (std::abs(xyz[0]) > 15000.0f || std::abs(xyz[1]) > 15000.0f || std::abs(xyz[2]) > 15000.0f ||
                   (std::abs(xyz[0]) < 0.01f && std::abs(xyz[1]) < 0.01f && std::abs(xyz[2]) < 0.01f)) {
            continue;
        }
        u64 pos_obj = 0;
        for (u64 po_off : {0xe0ULL, 0xe8ULL}) {
            u64 cand = 0;
            std::array<float, 3> po_xyz{};
            if (ReadGuest(h, tr + po_off, cand) && cand >= 0x100000 && (cand & 3ULL) == 0 &&
                ReadGuest(h, cand + 0x0ULL, po_xyz) &&
                std::isfinite(po_xyz[0]) && std::abs(po_xyz[0] - xyz[0]) <= 5.0f &&
                std::abs(po_xyz[2] - xyz[2]) <= 5.0f) {
                pos_obj = cand;
                break;
            }
        }
        out_actor = player_actor;
        out_tr = tr;
        out_pos_obj = pos_obj;
        out_actor_pos_off = lay.pos_off;
        return true;
    }
    return false;
}

inline u64 FindPlayerMgrOffset(const EdenDsmodHostApi& h, const std::array<float, 3>& expected_xyz) {
    static u64 cached_base = 0;
    static u64 cached_off = 0;
    if (!h.main_base || !h.read_memory) return 0;
    if (cached_base == h.main_base && cached_off != 0) {
        u64 a = 0, t = 0, po = 0, apo = 0;
        if (ValidatePlayerMgrOffset(h, cached_off, expected_xyz, a, t, po, apo)) return cached_off;
    }
    static constexpr u64 kKnownOffsets[] = {
        0x4559628ULL, // 1.0.0
        0x4623e50ULL, // 1.2.1
        0x4620e50ULL, // 1.2.0
    };
    for (u64 off : kKnownOffsets) {
        u64 a = 0, t = 0, po = 0, apo = 0;
        if (ValidatePlayerMgrOffset(h, off, expected_xyz, a, t, po, apo)) {
            cached_base = h.main_base;
            cached_off = off;
            return off;
        }
    }
    return 0;
}

inline bool ResolvePlayerActor(const EdenDsmodHostApi& h,
                               const std::array<float, 3>& expected_xyz,
                               u64& out_actor, u64& out_tr, u64& out_pos_obj,
                               u64& out_actor_pos_off, u64& out_cc_body,
                               bool log_details = false, u64* out_warp_mgr = nullptr);

inline u64 FindGameLifeComponent(const EdenDsmodHostApi& h, const std::array<float, 3>& expected_xyz) {
    u64 actor = 0, tr = 0, po = 0, apo = 0, cb = 0;
    const u64 mgr_off = FindPlayerMgrOffset(h, expected_xyz);
    if (mgr_off == 0 || !ValidatePlayerMgrOffset(h, mgr_off, expected_xyz, actor, tr, po, apo)) {
        ResolvePlayerActor(h, expected_xyz, actor, tr, po, apo, cb);
    }
    auto check_life_comp = [&](u64 lc) -> bool {
        if (lc < 0x100000 || (lc & 7ULL)) return false;
        u64 slot0 = 0;
        u32 hash0 = 0;
        if (!ReadGuest(h, lc + 0x1830ULL, slot0) || slot0 < 0x100000 || (slot0 & 7ULL)) return false;
        if (!ReadGuest(h, slot0 + 0xcULL, hash0)) return false;
        if (hash0 == kHashLife || hash0 == kHashLifeAlt) return true;
        // Fallback: slot0+0x8 holds current HP (quarters >= 0 && <= 240) and lc+0x1838 holds LifeMax
        s32 hp = -1, hpmax = -1;
        u64 slot_max = 0;
        if (ReadGuest(h, slot0 + 0x8ULL, hp) && hp >= 0 && hp <= 240 &&
            ReadGuest(h, lc + 0x1838ULL, slot_max) && slot_max >= 0x100000 &&
            ReadGuest(h, slot_max + 0x8ULL, hpmax) && hpmax >= 12 && hpmax <= 240) {
            return true;
        }
        return false;
    };
    if (tr >= 0x100000) {
        u64 lc = 0;
        if (ReadGuest(h, tr + 0x2f8ULL, lc) && check_life_comp(lc)) return lc;
        for (u64 off = 0x200ULL; off <= 0x420ULL; off += 8ULL) {
            if (ReadGuest(h, tr + off, lc) && check_life_comp(lc)) return lc;
        }
    }
    if (actor >= 0x100000) {
        u64 lc = 0;
        for (u64 off = 0x200ULL; off <= 0x480ULL; off += 8ULL) {
            if (ReadGuest(h, actor + off, lc) && check_life_comp(lc)) return lc;
        }
    }
    return 0;
}

inline bool UpdatePlayerGameLife(const EdenDsmodHostApi& h, u64 ds, const std::array<float, 3>& expected_xyz,
                                  s32 new_life_q, s32 new_extra_q, s32 new_break_q, u64* out_lc = nullptr) {
    bool updated_lc = false;
    const u64 lc = FindGameLifeComponent(h, expected_xyz);
    if (out_lc) *out_lc = lc;
    if (lc >= 0x100000 && h.write_memory) {
        auto write_slot = [&](u64 slot_off, u32 expected_hash, u32 alt_hash, s32 val) {
            if (val < 0) return;
            u64 obj = 0;
            u32 obj_hash = 0;
            if (ReadGuest(h, lc + slot_off, obj) && obj >= 0x100000 &&
                ReadGuest(h, obj + 0xcULL, obj_hash) &&
                (obj_hash == expected_hash || obj_hash == alt_hash || obj_hash != 0)) {
                if (WriteGuest(h, obj + 0x8ULL, val)) {
                    updated_lc = true;
                }
            }
        };
        write_slot(0x1830ULL, kHashLife, kHashLifeAlt, new_life_q);
        write_slot(0x1840ULL, kHashExtraLife, kHashExtraLifeAlt, new_extra_q);
        write_slot(0x1848ULL, kHashBreakLife, kHashBreakLifeAlt, new_break_q);
    }
    bool updated_gd = false;
    if (ds >= 0x100000 && h.write_memory) {
        if (new_life_q >= 0) updated_gd |= QueueInt(h, ds, kHashLife, kHashLifeAlt, new_life_q);
        if (new_extra_q >= 0) updated_gd |= QueueInt(h, ds, kHashExtraLife, kHashExtraLifeAlt, new_extra_q);
        if (new_break_q >= 0) updated_gd |= QueueInt(h, ds, kHashBreakLife, kHashBreakLifeAlt, new_break_q);
    }
    return updated_lc || updated_gd;
}

inline bool LookupStructFieldHash(const EdenDsmodHostApi& h, u64 struct_desc, u32 field_hash, u32& out_elem_hash) {
    out_elem_hash = 0;
    if (!h.read_memory || struct_desc < 0x100000 || field_hash == 0) return false;
    u64 m = 0;
    if (!ReadGuest(h, struct_desc, m) || m < 0x100000 || (m & 7ULL)) return false;
    u64 buckets = 0;
    u32 cap = 0;
    if (!ReadGuest(h, m + 0x08ULL, buckets) || !ReadGuest(h, m + 0x14ULL, cap) ||
        buckets < 0x100000 || cap == 0 || cap > 65536) {
        return false;
    }
    const u32 start = field_hash % cap;
    for (u32 step = 0; step < cap && step < 128; ++step) {
        const u32 cur = (start + step) % cap;
        u32 bk = 0, bval = 0;
        if (!ReadGuest(h, buckets + static_cast<u64>(cur) * 8ULL, bk) ||
            !ReadGuest(h, buckets + static_cast<u64>(cur) * 8ULL + 4ULL, bval)) break;
        if (bk == field_hash && bval != 0) {
            out_elem_hash = bval;
            return true;
        }
        if (bk == 0) break;
    }
    return false;
}

[[maybe_unused]] inline bool QueueEnumByHash(const EdenDsmodHostApi& h, u64 ds, u32 elem_hash, s32 val) {
    if (!h.read_memory || !h.write_memory || ds < 0x100000 || elem_hash == 0) return false;
    bool ok = WriteEnum(h, ds, elem_hash, val);
    // QueueStructEnum / QueueEnum at ds + 0x2a8 (verified 0x00821380..0x00821478)
    for (u64 base : {0x2a8ULL, 0x2a0ULL}) {
        u32 q_cap = 0, q_state = 0;
        u64 q_arr = 0;
        if (!ReadGuest(h, ds + base + 0x28ULL, q_cap) ||
            !ReadGuest(h, ds + base + 0x30ULL, q_arr) ||
            !ReadGuest(h, ds + base + 0x38ULL, q_state)) {
            continue;
        }
        if (q_arr < 0x100000 || q_cap == 0 || q_cap > 65536) continue;
        const u32 write_cnt = q_state & 0xfffffU;
        const u32 commit_cnt = (q_state >> 20) & 0xffU;
        if (write_cnt < q_cap) {
            struct EnumWriteReq { s32 new_val; s32 zero_flag; u32 var_id; };
            const EnumWriteReq req{val, 0, elem_hash};
            const u64 req_addr = q_arr + static_cast<u64>(write_cnt) * sizeof(EnumWriteReq);
            const u32 next_commit = ((q_state & 0x0ff00000U) != 0x0ff00000U)
                ? (((commit_cnt + 1U) & 0xffU) << 20)
                : 0U;
            const u32 new_state = (q_state & 0xf0000000U) | next_commit | ((write_cnt + 1U) & 0xfffffU);
            if (WriteGuest(h, req_addr, req) && WriteGuest(h, ds + base + 0x38ULL, new_state)) {
                ok = true;
                break;
            }
        }
    }
    return ok;
}

[[maybe_unused]] inline u64 ResolveSceneCompsArray(const EdenDsmodHostApi& h, u32 min_cnt = 0x13) {
    if (!h.main_base || !h.read_memory) return 0;
    for (u64 gs_got : {0x4557a20ULL, 0x461f190ULL, 0x4622190ULL}) {
        u64 sinst = 0, scene = 0, comp_mgr = 0, arr = 0;
        u32 mgr_cnt = 0;
        if (ReadGuest(h, h.main_base + gs_got, sinst) && sinst >= 0x100000 && (sinst & 7ULL) == 0 &&
            ReadGuest(h, sinst, scene) && scene >= 0x100000 && (scene & 7ULL) == 0 &&
            ReadGuest(h, scene + 0x1e8ULL, comp_mgr) && comp_mgr >= 0x100000 && (comp_mgr & 7ULL) == 0 &&
            ReadGuest(h, comp_mgr + 0x50ULL, mgr_cnt) && mgr_cnt >= min_cnt && mgr_cnt < 0x400 &&
            ReadGuest(h, comp_mgr + 0x58ULL, arr) && arr >= 0x100000 && (arr & 7ULL) == 0) {
            return arr;
        }
    }
    // 1.4.3: kSceneSlot (0x3ADD238) -> module -> +0x1e8 scene -> +0x50 cnt / +0x58 comps arr
    {
        u64 mod = 0, scene = 0, arr = 0;
        u32 mgr_cnt = 0;
        if (ReadGuest(h, h.main_base + 0x3add238ULL, mod) && mod >= 0x100000 && (mod & 7ULL) == 0 &&
            ReadGuest(h, mod + 0x1e8ULL, scene) && scene >= 0x100000 && (scene & 7ULL) == 0 &&
            ReadGuest(h, scene + 0x50ULL, mgr_cnt) && mgr_cnt >= min_cnt && mgr_cnt < 0x400 &&
            ReadGuest(h, scene + 0x58ULL, arr) && arr >= 0x100000 && (arr & 7ULL) == 0) {
            return arr;
        }
    }
    return 0;
}

[[maybe_unused]] inline u64 FindCompanionMgr(const EdenDsmodHostApi& h,
                            u64* out_slot0 = nullptr,
                            u64* out_stride = nullptr,
                            u64* out_flags_rel = nullptr) {
    const u64 arr = ResolveSceneCompsArray(h, 0x17);
    if (!arr) return 0;
    u64 cm = 0;
    if (ReadGuest(h, arr + 0xb0ULL, cm) && cm >= 0x100000 && (cm & 7ULL) == 0) {
        struct CmLayout { u64 slot0; u64 stride; u64 flags_rel; };
        static constexpr CmLayout kLayouts[] = {
            {0x168ULL, 0x120ULL, 0x118ULL}, // 1.2.0 / 1.4.3 (desc at cm+0x1e0)
            {0x150ULL, 0x100ULL, 0x0f8ULL}, // 1.0.0         (desc at cm+0x1c8)
        };
        for (const auto& lay : kLayouts) {
            u32 eh = 0;
            if (LookupStructFieldHash(h, cm + lay.slot0 + 0x78ULL, 0xdcfdbbfdU, eh) ||
                LookupStructFieldHash(h, cm + lay.slot0 + 0x78ULL, 0x01f9c7f5U, eh)) {
                if (out_slot0) *out_slot0 = lay.slot0;
                if (out_stride) *out_stride = lay.stride;
                if (out_flags_rel) *out_flags_rel = lay.flags_rel;
                return cm;
            }
        }
    }
    return 0;
}

[[maybe_unused]] inline int FindCompanionSlotForSage(const EdenDsmodHostApi& h, u64 cm, u64 slot0, u64 stride, int sage_idx) {
    if (sage_idx < 0 || sage_idx >= 5 || cm < 0x100000) return sage_idx;
    const u32 target_get = kHashSageGet[sage_idx];
    const u32 target_sum = kHashSageSummon[sage_idx];
    for (int k = 0; k < 5; ++k) {
        u32 gh = 0;
        const u64 desc_ptr = cm + slot0 + 0x78ULL + static_cast<u64>(k) * stride;
        if ((LookupStructFieldHash(h, desc_ptr, 0xade0ef78U, gh) && gh == target_get) ||
            (LookupStructFieldHash(h, desc_ptr, 0xe2d35fd8U, gh) && gh == target_sum)) {
            return k;
        }
    }
    return sage_idx;
}

inline u64 FindAvatarMgr(const EdenDsmodHostApi& h) {
    const u64 arr = ResolveSceneCompsArray(h, 0x13);
    if (!arr) return 0;
    u64 am = 0;
    if (ReadGuest(h, arr + 0x90ULL, am) && am >= 0x100000 && (am & 7ULL) == 0) {
        u32 gh = 0;
        if (LookupStructFieldHash(h, am + 0xb8ULL, 0x28cab8beU, gh) ||
            LookupStructFieldHash(h, am + 0xb8ULL, 0xe2d35fd8U, gh)) {
            return am;
        }
    }
    return 0;
}

inline int FindAvatarSlotForSage(const EdenDsmodHostApi& h, u64 am, int sage_idx) {
    if (sage_idx < 0 || sage_idx >= 5 || am < 0x100000) return sage_idx;
    const u32 target_get = kHashSageGet[sage_idx];
    const u32 target_sum = kHashSageSummon[sage_idx];
    for (int j = 0; j < 5; ++j) {
        u32 gh = 0;
        const u64 desc_ptr = am + 0xb8ULL + static_cast<u64>(j) * 0x10ULL;
        if ((LookupStructFieldHash(h, desc_ptr, 0xe2d35fd8U, gh) && gh == target_sum) ||
            (LookupStructFieldHash(h, desc_ptr, 0xade0ef78U, gh) && gh == target_get)) {
            return j;
        }
    }
    return sage_idx;
}

inline int ReadArm64SimpleGetter(const EdenDsmodHostApi& h, u64 fn_addr, bool is_float, u64& out_off) {
    if (!h.read_memory || fn_addr < 0x100000 || (fn_addr & 3ULL)) return 0;
    std::array<u32, 6> insns{};
    if (!ReadGuestBytes(h, fn_addr, insns.data(), sizeof(insns))) return 0;
    if (is_float) {
        // ldr s0, [x0, #imm] followed by ret (0xd65f03c0)
        for (size_t i = 0; i + 1 < insns.size(); ++i) {
            if ((insns[i] & 0xffc003ffU) == 0xbd400000U && insns[i + 1] == 0xd65f03c0U) {
                out_off = static_cast<u64>((insns[i] >> 10) & 0xfffU) * 4ULL;
                return 1;
            }
        }
    } else {
        // ldr w0, [x0, #imm]; ret  OR  ldrb w0, [x0, #imm]; ret
        for (size_t i = 0; i + 1 < insns.size(); ++i) {
            if ((insns[i] & 0xffc003ffU) == 0xb9400000U && insns[i + 1] == 0xd65f03c0U) {
                out_off = static_cast<u64>((insns[i] >> 10) & 0xfffU) * 4ULL;
                return 4;
            }
            if ((insns[i] & 0xffc003ffU) == 0x39400000U && insns[i + 1] == 0xd65f03c0U) {
                out_off = static_cast<u64>((insns[i] >> 10) & 0xfffU);
                return 1;
            }
        }
    }
    return 0;
}

inline bool IsWorldLoaded(const EdenDsmodHostApi& h, u64* out_wm = nullptr, u64* out_tw = nullptr) {
    if (!h.main_base || !h.read_memory) return false;
    struct WmSlot { u64 off; bool direct; };
    // Verified: 1.0.0 0x45579e8, 1.2.0 0x461f158 (0x00e4d8b8), 1.2.1 0x4622158,
    //           1.4.3 BSS 0x3a83968 / GOT 0x395dc20
    static constexpr WmSlot kSlots143[] = {
        {0x3a83968ULL, true},
        {0x395dc20ULL, false},
        {0x45579e8ULL, false},
        {0x461f158ULL, false},
        {0x4622158ULL, false},
    };
    static constexpr WmSlot kSlotsLegacy[] = {
        {0x45579e8ULL, false},
        {0x461f158ULL, false},
        {0x4622158ULL, false},
        {0x3a83968ULL, true},
        {0x395dc20ULL, false},
    };
    const WmSlot* slots = IsBuild143() ? kSlots143 : kSlotsLegacy;
    const size_t nslots = 5;
    for (size_t i = 0; i < nslots; ++i) {
        const auto& slot = slots[i];
        u64 sinst = 0, wm = 0, tw = 0;
        if (!ReadGuest(h, h.main_base + slot.off, sinst) || sinst < 0x100000 || (sinst & 7ULL)) {
            continue;
        }
        if (slot.direct) {
            wm = sinst;
        } else {
            if (!ReadGuest(h, sinst, wm) || wm < 0x100000 || (wm & 7ULL)) {
                continue;
            }
        }
        if (ReadGuest(h, wm + 0xd0ULL, tw) && tw >= 0x100000 && (tw & 7ULL) == 0) {
            if (out_wm) *out_wm = wm;
            if (out_tw) *out_tw = tw;
            return true;
        }
    }
    return false;
}

inline void ReadWorldEnv(const EdenDsmodHostApi& h, u64 ds, const std::array<float, 3>& expected_xyz,
                         float& out_hour, int& out_weather, float& out_temp, bool& out_sneak, bool allow_dbg = false,
                         std::array<int, 4>* out_forecast = nullptr) {
    if (!h.main_base || !h.read_memory) return;
    static bool s_env_logged = false;

    // 0. Clock directly from GameDataStore Ints (verified in 1.0.0 0x01198418 & 1.2.0 0x00e4da04!)
    s32 gd_hr = -1, gd_min = -1;
    if (ds >= 0x100000) {
        ReadInt(h, ds, 0x10bceeacU, 0, gd_hr);
        ReadInt(h, ds, 0x44c7be31U, 0, gd_min);
        if (gd_hr >= 0 && gd_hr <= 23 && gd_min >= 0 && gd_min <= 59) {
            out_hour = static_cast<float>(gd_hr) + static_cast<float>(gd_min) / 60.0f;
        }
    }

    // 1. Ambient/Sensible Temperature from PlayerActor + 0x228 -> +0x518 -> +0x14c (verified 1.2.0 0x00705f2c / 0x0202844c),
    //    with fallback to PlayerActor + 0x368/0x370, and Sneak Blackboard from tr.
    u64 actor = 0, tr = 0, po = 0, apo = 0, cb = 0;
    const u64 mgr_off = FindPlayerMgrOffset(h, expected_xyz);
    if (mgr_off == 0 || !ValidatePlayerMgrOffset(h, mgr_off, expected_xyz, actor, tr, po, apo)) {
        ResolvePlayerActor(h, expected_xyz, actor, tr, po, apo, cb);
    }
    bool got_temp = false;
    if (actor >= 0x100000) {
        u64 p228 = 0, p518 = 0;
        if (ReadGuest(h, actor + 0x228ULL, p228) && p228 >= 0x100000 && (p228 & 7ULL) == 0 &&
            ReadGuest(h, p228 + 0x518ULL, p518) && p518 >= 0x100000 && (p518 & 7ULL) == 0) {
            float t = 0.0f;
            if (ReadGuest(h, p518 + 0x14cULL, t) && std::isfinite(t) && t >= -80.0f && t <= 150.0f) {
                out_temp = t;
                got_temp = true;
            }
        }
        if (!got_temp) {
            for (u64 tc_off : {0x370ULL, 0x368ULL, 0x378ULL, 0x360ULL}) {
                u64 temp_comp = 0;
                if (ReadGuest(h, actor + tc_off, temp_comp) && temp_comp >= 0x3000000000ULL && (temp_comp & 7ULL) == 0) {
                    float t = 0.0f;
                    if (ReadGuest(h, temp_comp + 0x10ULL, t) && std::isfinite(t) && t >= -60.0f && t <= 120.0f && std::abs(t) > 0.001f) {
                        out_temp = t;
                        got_temp = true;
                        break;
                    }
                }
            }
        }
        if (tr >= 0x100000) {
            u64 bb_holder = 0, bb = 0, bkts = 0, barray = 0;
            u32 cap = 0, blen = 0;
            if (ReadGuest(h, tr + 0x0ULL, bb_holder) && bb_holder >= 0x100000 &&
                ReadGuest(h, bb_holder + 0x10ULL, bb) && bb >= 0x100000 &&
                ReadGuest(h, bb + 0x1c8ULL, bkts) && bkts >= 0x100000 &&
                ReadGuest(h, bb + 0x1d4ULL, cap) && cap > 0 && cap < 4096 &&
                ReadGuest(h, bb + 0x198ULL, blen) && blen > 0 && blen < 4096 &&
                ReadGuest(h, bb + 0x1a0ULL, barray) && barray >= 0x100000) {
                constexpr u32 kSneakHash = 0x37b91de0U;
                const u32 st = kSneakHash % cap;
                for (u32 step = 0; step < cap && step < 64; ++step) {
                    const u32 cur = (st + step) % cap;
                    u32 bk = 0; s32 bidx = -1;
                    if (!ReadGuest(h, bkts + cur * 8ULL, bk) ||
                        !ReadGuest(h, bkts + cur * 8ULL + 4ULL, bidx)) break;
                    if (bk == kSneakHash && bidx >= 0 && static_cast<u32>(bidx) < blen) {
                        u8 v = 0;
                        if (ReadGuest(h, barray + static_cast<u64>(bidx), v)) {
                            out_sneak = (v != 0);
                        }
                        break;
                    }
                    if (bk == 0) break;
                }
            }
        }
    }

    // 2. Time & Weather via WorldMgr -> +0xd0 TimeWeatherMgr
    // Verified in 1.2.0 (0x012180a8..0x012184c0): +0x1f0/+0x1f4/+0x1f8/+0x220 live DIRECTLY on tw!
    u64 wm = 0, tw = 0;
    bool got_wx = false;
    [[maybe_unused]] s32 raw_wx_enum = -1;
    u32 widx_dbg = 0;
    u64 dbg_sub = 0, dbg_warr = 0;
    u8 dbg_ov = 0, dbg_snow = 0;
    s32 dbg_ov_wx = 0;
    float dbg_sec3d = -1.0f;
    std::array<int, 4> fc_icons = {out_weather, out_weather, out_weather, out_weather};
    std::array<s32, 4> fc_raw = {-1, -1, -1, -1};
    if (IsWorldLoaded(h, &wm, &tw)) {
        auto map_wx_icon = [](s32 we) -> int {
            // TotK WeatherType (main_1.2.0.bin 0x042f3f68 / 0x01218190):
            // 0=Bluesky, 1=Cloudy, 2=Rain, 3=HeavyRain, 4=Snow, 5=HeavySnow,
            // 6=ThunderStorm, 7=ThunderRain, 8=BlueskyRain, 9=CaveRain, 10=SuperHeavySnow
            if (we <= 0) return 0; // Sun
            if (we == 1) return 1; // Cloudy
            if (we == 2 || we == 3 || we == 8 || we == 9) return 2; // Rain
            if (we == 4 || we == 5 || we == 10) return 4; // Snow
            if (we == 6 || we == 7) return 3; // Storm
            return std::clamp(we, 0, 4);
        };

        // 2a. Read 3-day total seconds (0..259200s) directly from tw + 0x10 (verified in 1.2.0: 0x0286f740)
        float sec3d = -1.0f;
        u64 t10 = 0;
        if (ReadGuest(h, tw + 0x10ULL, t10) && t10 >= 0x100000 && (t10 & 7ULL) == 0) {
            u8 flg = 0;
            ReadGuest(h, t10 + 0x0aULL, flg);
            const u64 toff = (flg & 2U) ? 0x50ULL : 0x20ULL;
            float s_cand = -1.0f;
            if (ReadGuest(h, t10 + toff + 0x08ULL, s_cand) && std::isfinite(s_cand) && s_cand >= 0.0f && s_cand <= 300000.0f) {
                sec3d = s_cand;
            }
        }
        if (sec3d < 0.0f) sec3d = out_hour * 3600.0f;
        dbg_sec3d = sec3d;

        // 2b. WeatherController sub = tw + (+0x250 / +0x240 / +0x248) and WeatherZone array warr = tw + 0x220
        // Verified in 1.2.0: 0x0286ec7c (GetForecastWeatherType) -> 0x008a99bc -> 0x008a9a2c
        float wf8 = 0.0f, wf4 = 0.0f;
        ReadGuest(h, tw + 0xf8ULL, wf8);
        ReadGuest(h, tw + 0xf4ULL, wf4);
        const u64 sub_off = (wf8 > 0.5f) ? 0x250ULL : ((wf4 > 0.5f) ? 0x240ULL : 0x248ULL);
        u64 sub = 0, warr = 0;
        ReadGuest(h, tw + sub_off, sub);
        ReadGuest(h, tw + 0x220ULL, warr);
        dbg_sub = sub;
        dbg_warr = warr;
        if (sub >= 0x100000 && (sub & 7ULL) == 0 && warr >= 0x100000 && (warr & 7ULL) == 0) {
            u32 widx = 0;
            ReadGuest(h, sub + 0x1cULL, widx);
            if (widx >= 0x34U) widx = 0;
            widx_dbg = widx;
            ReadGuest(h, sub + 0x11ULL, dbg_ov);
            ReadGuest(h, sub + 0x30ULL, dbg_ov_wx);
            ReadGuest(h, sub + 0x15cULL, dbg_snow);
            const u64 entry_base = warr + static_cast<u64>(widx) * 0x178ULL;
            for (int k = 0; k < 4; ++k) {
                s32 we = 0;
                bool slot_ok = false;
                if (dbg_ov & 1U) {
                    we = dbg_ov_wx;
                    slot_ok = true;
                } else {
                    const float tk = sec3d + static_cast<float>(k) * 14400.0f;
                    int day = static_cast<int>(std::floor(tk / 86400.0f));
                    const float rem = tk - static_cast<float>(day) * 86400.0f;
                    day = std::clamp(day, 0, 2);
                    const int tslot = std::clamp(static_cast<int>(std::floor(rem / 14400.0f)), 0, 5);
                    slot_ok = ReadGuest(h, entry_base + static_cast<u64>(day) * 0x78ULL + static_cast<u64>(tslot) * 4ULL + 0x0cULL, we);
                }
                if (slot_ok && we >= 0 && we <= 12) {
                    if (dbg_snow != 0) {
                        if (we == 2) we = 4;
                        else if (we == 3 || we == 7) we = 5;
                    }
                    fc_raw[k] = we;
                    fc_icons[k] = map_wx_icon(we);
                    if (k == 0) {
                        raw_wx_enum = we;
                        out_weather = fc_icons[0];
                        got_wx = true;
                    }
                }
            }
            if (out_forecast) *out_forecast = fc_icons;
        }
        u64 vtbl = 0;
        ReadGuest(h, tw, vtbl);
        if (!got_wx && vtbl >= 0x100000) {
            u64 fn_time = 0, fn_wx = 0, time_off = 0, wx_off = 0;
            if (gd_hr < 0 && ReadGuest(h, vtbl + 0x38ULL, fn_time) && ReadArm64SimpleGetter(h, fn_time, true, time_off)) {
                float sec = 0.0f;
                if (ReadGuest(h, tw + time_off, sec) && std::isfinite(sec)) {
                    if (sec >= 0.0f && sec <= 86400.0f) out_hour = sec / 3600.0f;
                    else if (sec > 24.0f && sec <= 360.0f) out_hour = sec / 15.0f;
                }
            }
            for (u64 wv_off : {0x1c8ULL, 0x1d0ULL, 0x208ULL, 0x290ULL, 0x1e0ULL}) {
                int kind = 0;
                if (ReadGuest(h, vtbl + wv_off, fn_wx) && (kind = ReadArm64SimpleGetter(h, fn_wx, false, wx_off)) > 0) {
                    s32 wv = -1;
                    if (kind == 4 && ReadGuest(h, tw + wx_off, wv) && wv >= 0 && wv <= 10) {
                        raw_wx_enum = wv;
                        out_weather = map_wx_icon(wv);
                        got_wx = true;
                        break;
                    } else if (kind == 1) {
                        u8 wb = 0;
                        if (ReadGuest(h, tw + wx_off, wb) && wb <= 10) {
                            raw_wx_enum = wb;
                            out_weather = map_wx_icon(wb);
                            got_wx = true;
                            break;
                        }
                    }
                }
            }
        }
    }
    static std::array<s32, 4> s_last_fc_raw = {-99, -99, -99, -99};
    static int s_env_dbg_ticks = 0;
    if (allow_dbg) ++s_env_dbg_ticks;
    if (allow_dbg && (!s_env_logged || (got_wx && fc_raw != s_last_fc_raw) || (!got_wx && (s_env_dbg_ticks % 120) == 1)) && h.log) {
        s_env_logged = true;
        s_last_fc_raw = fc_raw;
        char lb[280];
        std::snprintf(lb, sizeof(lb), "[TOTK_ENV2] tw=0x%llx sub=0x%llx warr=0x%llx widx=%u sec=%.0f ov=%u/%d sn=%u fc=[%d,%d,%d,%d] ok=%d",
                      static_cast<unsigned long long>(tw), static_cast<unsigned long long>(dbg_sub),
                      static_cast<unsigned long long>(dbg_warr), widx_dbg, dbg_sec3d,
                      dbg_ov, dbg_ov_wx, dbg_snow,
                      fc_raw[0], fc_raw[1], fc_raw[2], fc_raw[3], got_wx ? 1 : 0);
        h.log(h.userdata, EDEN_DSMOD_LOG_INFO, lb);
    }
}

inline u64 ResolvePlayerActorFromGameScene(const EdenDsmodHostApi& h,
                                             bool log_details = false,
                                             u64* out_warp_mgr = nullptr) {
    (void)log_details;
    if (!h.main_base || !h.read_memory) return 0;
    for (u64 got_off : {0x4557a20ULL, 0x461f190ULL, 0x4622190ULL}) {
        u64 sinst_ptr = 0, scene = 0;
        if (ReadGuest(h, h.main_base + got_off, sinst_ptr) && sinst_ptr >= 0x100000 && (sinst_ptr & 7ULL) == 0 &&
            ReadGuest(h, sinst_ptr, scene) && scene >= 0x100000 && (scene & 7ULL) == 0) {
            // Direct PlayerActor field seen in main 1.0.0 0x00e23910 / 0x01256c78
            u64 direct_actor = 0;
            if (ReadGuest(h, scene + 0x1f8ULL, direct_actor) && direct_actor >= 0x100000 && (direct_actor & 7ULL) == 0) {
                u64 tr_check = 0;
                if (ReadGuest(h, direct_actor + 0x220ULL, tr_check) && tr_check >= 0x100000) {
                    return direct_actor;
                }
            }
            for (u64 cm_off : {0x1e8ULL, 0x1f8ULL}) {
                u64 comp_mgr = 0;
                if (!ReadGuest(h, scene + cm_off, comp_mgr) || comp_mgr < 0x100000 || (comp_mgr & 7ULL)) continue;
                u64 arr = 0;
                if (!ReadGuest(h, comp_mgr + 0x58ULL, arr) || arr < 0x100000 || (arr & 7ULL)) continue;
                u64 wm = 0;
                if (ReadGuest(h, arr + 0x100ULL, wm) && wm >= 0x100000 && (wm & 7ULL) == 0) {
                    if (out_warp_mgr && !*out_warp_mgr) *out_warp_mgr = wm;
                }
                u64 rm = 0;
                if (!ReadGuest(h, arr + 0x68ULL, rm) || rm < 0x100000 || (rm & 7ULL)) continue;
                u64 rr18 = 0;
                if (!ReadGuest(h, rm + 0x18ULL, rr18) || rr18 < 0x100000 || (rr18 & 7ULL)) continue;
                u64 lh = 0;
                if (!ReadGuest(h, rr18 + 0x150ULL, lh) || lh < 0x100000 || (lh & 7ULL)) continue;
                const u64 link = lh + 0x10ULL;
                u64 l0 = 0, hld = 0;
                u32 gen_l = 0;
                if (ReadGuest(h, link + 0x00ULL, l0) &&
                    ReadGuest(h, link + 0x08ULL, hld) &&
                    ReadGuest(h, link + 0x10ULL, gen_l) &&
                    l0 != 0 && hld >= 0x100000 && (hld & 7ULL) == 0) {
                    u32 gen_h = 0;
                    u64 actor = 0;
                    if (ReadGuest(h, hld + 0x0cULL, gen_h) &&
                        ReadGuest(h, hld + 0x00ULL, actor) &&
                        gen_h == gen_l && actor >= 0x100000 && (actor & 7ULL) == 0) {
                        return actor;
                    }
                }
            }
        }
    }
    // 1.4.3: kSceneSlot (0x3ADD238) -> module -> +0x1e8 scene -> +0x58 comps -> comps[13] resident
    {
        const u64 arr = ResolveSceneCompsArray(h, 14);
        if (arr) {
            u64 wm = 0;
            if (ReadGuest(h, arr + 0x100ULL, wm) && wm >= 0x100000 && (wm & 7ULL) == 0) {
                if (out_warp_mgr && !*out_warp_mgr) *out_warp_mgr = wm;
            }
            u64 resident = 0, links = 0;
            u32 count = 0;
            if (ReadGuest(h, arr + 0x68ULL, resident) && resident >= 0x100000 && (resident & 7ULL) == 0 &&
                ReadGuest(h, resident + 0x20ULL, count) && count >= 1 && count <= 64 &&
                ReadGuest(h, resident + 0x28ULL, links) && links >= 0x100000 && (links & 7ULL) == 0) {
                for (u32 i = 0; i < count; ++i) {
                    u64 data = 0, actor = 0, name_ptr = 0;
                    if (!ReadGuest(h, links + static_cast<u64>(i) * 0x70ULL + 8ULL, data) || data < 0x100000) continue;
                    if (!ReadGuest(h, data + 0x40ULL, actor) || actor < 0x100000 || (actor & 7ULL)) continue;
                    if (!ReadGuest(h, actor + 0x218ULL, name_ptr) || name_ptr < 0x100000) continue;
                    char text[7] = {};
                    if (h.read_memory(h.userdata, name_ptr, text, sizeof(text)) && std::memcmp(text, "Player", 7) == 0) {
                        return actor;
                    }
                }
            }
        }
    }
    return 0;
}

inline u64 ResolvePlayerActorFromActorMgr(const EdenDsmodHostApi& h, bool log_details = false) {
    (void)log_details;
    if (!h.main_base || !h.read_memory) return 0;
    // MurmurHash3_x86_32("Player", 6, 0) used by ActorMgr's actor name BST at +0x38
    static constexpr u32 kPlayerNameHash = 0x08b37691U;

    for (u64 got_off : {0x461eee8ULL, 0x4621ee8ULL}) {
        u64 sinst_ptr = 0, actor_mgr = 0, root = 0;
        if (!ReadGuest(h, h.main_base + got_off, sinst_ptr) ||
            sinst_ptr < 0x100000 || (sinst_ptr & 7ULL)) {
            continue;
        }
        if (!ReadGuest(h, sinst_ptr, actor_mgr) ||
            actor_mgr < 0x100000 || (actor_mgr & 7ULL)) {
            continue;
        }
        ReadGuest(h, actor_mgr + 0x38ULL, root);
        u64 node = root;
        for (int depth = 0; depth < 64 && node >= 0x100000 && (node & 7ULL) == 0; ++depth) {
            u32 key = 0;
            if (!ReadGuest(h, node + 0x18ULL, key)) break;
            if (kPlayerNameHash < key) {
                if (!ReadGuest(h, node + 0x00ULL, node)) break;
            } else if (kPlayerNameHash > key) {
                if (!ReadGuest(h, node + 0x08ULL, node)) break;
            } else {
                u64 actor = 0;
                if (ReadGuest(h, node + 0x20ULL, actor) &&
                    actor >= 0x100000 && (actor & 7ULL) == 0) {
                    return actor;
                }
                break;
            }
        }
    }
    return 0;
}

inline bool ResolvePlayerActor(const EdenDsmodHostApi& h,
                               const std::array<float, 3>& expected_xyz,
                               u64& out_actor, u64& out_tr, u64& out_pos_obj,
                               u64& out_actor_pos_off, u64& out_cc_body,
                               bool log_details, u64* out_warp_mgr) {
    out_actor = 0;
    out_tr = 0;
    out_pos_obj = 0;
    out_actor_pos_off = 0;
    out_cc_body = 0;
    if (out_warp_mgr) *out_warp_mgr = 0;
    if (!h.main_base || !h.read_memory) return false;

    auto is_finite_world = [](const std::array<float, 3>& v) -> bool {
        return std::isfinite(v[0]) && std::isfinite(v[1]) && std::isfinite(v[2]) &&
               std::abs(v[0]) <= 20000.0f && std::abs(v[1]) <= 20000.0f && std::abs(v[2]) <= 20000.0f;
    };

    [[maybe_unused]] auto vt_rva = [&](u64 obj) -> s64 {
        u64 vt = 0;
        if (obj >= 0x100000 && (obj & 7ULL) == 0 && ReadGuest(h, obj, vt) && vt >= h.main_base) {
            return static_cast<s64>(vt - h.main_base);
        }
        return -1;
    };

    (void)log_details;
    auto inspect_actor = [&](u64 actor, const char* src) -> bool {
        (void)src;
        if (actor < 0x100000 || (actor & 7ULL)) return false;
        struct Lay { u64 tr_off; u64 pos_off; u64 live_off; };
        static constexpr Lay kLays[] = {
            {0x228ULL, 0x2f0ULL, 0x2b4ULL},
            {0x220ULL, 0x2e8ULL, 0x2acULL},
        };

        for (const auto& lay : kLays) {
            u64 tr = 0;
            if (!ReadGuest(h, actor + lay.tr_off, tr) || tr < 0x100000 || (tr & 7ULL)) {
                continue;
            }
            std::array<float, 3> xyz{};
            const bool pos_ok = ReadGuest(h, actor + lay.pos_off, xyz) && is_finite_world(xyz);
            std::array<float, 3> live_xyz{};
            const bool live_ok = ReadGuest(h, actor + lay.live_off, live_xyz) && is_finite_world(live_xyz);
            if (!pos_ok && !live_ok) {
                continue;
            }
            const auto& ref_xyz = pos_ok ? xyz : live_xyz;

            // Validate phys_obj = *(tr + 0x50) and phys_inner = *(phys_obj + 0x20)
            u64 phys_obj = 0;
            if (!ReadGuest(h, tr + 0x50ULL, phys_obj) || phys_obj < 0x100000 || (phys_obj & 7ULL) ||
                phys_obj == tr + 0xe0ULL) {
                continue;
            }
            u64 phys_inner = 0;
            if (!ReadGuest(h, phys_obj + 0x20ULL, phys_inner) || phys_inner < 0x100000 || (phys_inner & 7ULL)) {
                continue;
            }

            u64 pos_obj = 0;
            for (u64 po_off : {0xe0ULL, 0xe8ULL}) {
                u64 cand = 0;
                std::array<float, 3> po_xyz{};
                if (ReadGuest(h, tr + po_off, cand) && cand >= 0x100000 && (cand & 3ULL) == 0 &&
                    ReadGuest(h, cand + 0x0ULL, po_xyz) && is_finite_world(po_xyz) &&
                    ((pos_ok && std::abs(po_xyz[0] - xyz[0]) <= 5.0f && std::abs(po_xyz[2] - xyz[2]) <= 5.0f) ||
                     (live_ok && std::abs(po_xyz[0] - live_xyz[0]) <= 5.0f && std::abs(po_xyz[2] - live_xyz[2]) <= 5.0f))) {
                    pos_obj = cand;
                    break;
                }
            }

            u64 cc_body = 0;
            u64 cc10 = 0;
            if (ReadGuest(h, phys_inner + 0x10ULL, cc10) && cc10 >= 0x100000 && (cc10 & 7ULL) == 0) {
                u64 cc_in = 0;
                if (ReadGuest(h, cc10 + 0x08ULL, cc_in) && cc_in >= 0x100000 && (cc_in & 7ULL) == 0) {
                    u64 rb_in = 0;
                    if (ReadGuest(h, cc_in + 0x18ULL, rb_in) && rb_in >= 0x100000 && (rb_in & 7ULL) == 0) {
                        u64 b = 0;
                        if (ReadGuest(h, rb_in + 0x60ULL, b) && b >= 0x100000 && (b & 7ULL) == 0) {
                            cc_body = b;
                        }
                    }
                    if (!cc_body) {
                        u64 proxy = 0;
                        if (ReadGuest(h, cc_in + 0x20ULL, proxy) && proxy >= 0x100000 && (proxy & 7ULL) == 0) {
                            cc_body = proxy;
                        }
                    }
                }
            }
            if (!cc_body) {
                for (u64 cc_off : {0x150ULL, 0x148ULL, 0x158ULL, 0x140ULL, 0x160ULL}) {
                    u64 rb = 0;
                    if (!ReadGuest(h, phys_inner + cc_off, rb) || rb < 0x100000 || (rb & 7ULL)) continue;
                    for (u64 cb_off : {0x60ULL, 0x58ULL, 0x68ULL, 0x50ULL}) {
                        u64 cand_body = 0;
                        if (!ReadGuest(h, rb + cb_off, cand_body) || cand_body < 0x100000 || (cand_body & 7ULL)) continue;
                        float cx = 0.0f, cy = 0.0f, cz = 0.0f;
                        if (ReadGuest(h, cand_body + 0x14ULL, cx) &&
                            ReadGuest(h, cand_body + 0x24ULL, cy) &&
                            ReadGuest(h, cand_body + 0x34ULL, cz) &&
                            std::isfinite(cx) && std::isfinite(cy) && std::isfinite(cz) &&
                            (std::abs(cx) > 0.1f || std::abs(cz) > 0.1f) &&
                            std::abs(cx - ref_xyz[0]) <= 50.0f && std::abs(cy - ref_xyz[1]) <= 50.0f && std::abs(cz - ref_xyz[2]) <= 50.0f) {
                            cc_body = cand_body;
                            break;
                        }
                    }
                    if (cc_body) break;
                }
            }

            out_actor = actor;
            out_tr = tr;
            out_pos_obj = pos_obj;
            out_actor_pos_off = lay.pos_off;
            out_cc_body = cc_body;
            return true;
        }

        return false;
    };

    // 1. Primary path: ActorMgr singleton BST lookup for "Player"
    if (u64 am_actor = ResolvePlayerActorFromActorMgr(h, log_details)) {
        if (inspect_actor(am_actor, "am")) {
            return true;
        }
    }

    // 2. GameScene -> ComponentMgr -> ResidentActorMgr -> Player holder link
    if (u64 gs_actor = ResolvePlayerActorFromGameScene(h, log_details, out_warp_mgr)) {
        if (inspect_actor(gs_actor, "gs")) {
            return true;
        }
    }

    // 3. Direct path from PouchMgr -> eq_updater (+0x480) -> PlayerActor (+0x18)
    u64 pm = GetPouchMgrAddr(h);
    if (pm >= 0x100000) {
        for (u64 eq_off : {0x480ULL, 0x478ULL, 0x488ULL, 0x470ULL, 0x490ULL, 0x4a0ULL}) {
            u64 eq_updater = 0;
            if (!ReadGuest(h, pm + eq_off, eq_updater) || eq_updater < 0x100000 || (eq_updater & 7ULL)) continue;
            u64 actor = 0;
            ReadGuest(h, eq_updater + 0x18ULL, actor);
            if (inspect_actor(actor, "pm")) {
                return true;
            }
        }
    }

    // 4. Direct path from GOT static player struct (0x4623e50 / 0x4620e50)
    for (u64 got_off : {0x4623e50ULL, 0x4620e50ULL}) {
        u64 p1 = 0;
        if (ReadGuest(h, h.main_base + got_off, p1) && p1 >= 0x100000 && (p1 & 7ULL) == 0) {
            const u64 ptrs[3] = {p1 + 0x228, p1, p1 + 0x60};
            for (u64 ptr_addr : ptrs) {
                u64 actor = 0;
                if (ReadGuest(h, ptr_addr, actor) && inspect_actor(actor, "got")) {
                    return true;
                }
            }
        }
    }

    // 5. Fallback to legacy player manager search
    u64 mgr_off = FindPlayerMgrOffset(h, expected_xyz);
    if (mgr_off && ValidatePlayerMgrOffset(h, mgr_off, expected_xyz, out_actor, out_tr, out_pos_obj, out_actor_pos_off)) {
        u64 phys_obj = 0, phys_inner = 0, char_ctrl = 0, cc_body = 0;
        if (ReadGuest(h, out_tr + 0x50ULL, phys_obj) && phys_obj >= 0x100000 && (phys_obj & 7ULL) == 0 &&
            ReadGuest(h, phys_obj + 0x20ULL, phys_inner) && phys_inner >= 0x100000 && (phys_inner & 7ULL) == 0 &&
            ReadGuest(h, phys_inner + 0x150ULL, char_ctrl) && char_ctrl >= 0x100000 && (char_ctrl & 7ULL) == 0 &&
            ReadGuest(h, char_ctrl + 0x60ULL, cc_body) && cc_body >= 0x100000 && (cc_body & 7ULL) == 0) {
            out_cc_body = cc_body;
        }
        return true;
    }

    return false;
}

inline u64 ResolveWarpMgrAddr(const EdenDsmodHostApi& h) {
    const bool is_143 = IsBuild143();
    const u64 arr = ResolveSceneCompsArray(h, 0x21);
    if (arr) {
        if (is_143 && h.main_base) {
            const u64 expected_vt = h.main_base + 0x036d8f38ULL;
            for (u64 off = 0xd0ULL; off <= 0x128ULL; off += 8ULL) {
                u64 cand = 0, vt = 0;
                if (ReadGuest(h, arr + off, cand) && cand >= 0x100000 && (cand & 7ULL) == 0 &&
                    ReadGuest(h, cand, vt) && vt == expected_vt) {
                    return cand;
                }
            }
        }
        u64 warp_mgr = 0;
        if (ReadGuest(h, arr + 0x100ULL, warp_mgr) && warp_mgr >= 0x100000 && (warp_mgr & 7ULL) == 0) {
            return warp_mgr;
        }
    }
    if (is_143 || !h.main_base || !h.read_memory) {
        return 0;
    }
    for (u64 got_off : {0x461f190ULL, 0x4622190ULL}) {
        u64 sinst_ptr = 0, scene = 0;
        if (!ReadGuest(h, h.main_base + got_off, sinst_ptr) || sinst_ptr < 0x100000 || (sinst_ptr & 7ULL)) {
            continue;
        }
        if (!ReadGuest(h, sinst_ptr, scene) || scene < 0x100000 || (scene & 7ULL)) {
            continue;
        }
        for (u64 cm_off : {0x1e8ULL, 0x1f8ULL}) {
            u64 comp_mgr = 0, comp_arr = 0, warp_mgr = 0;
            if (ReadGuest(h, scene + cm_off, comp_mgr) && comp_mgr >= 0x100000 && (comp_mgr & 7ULL) == 0 &&
                ReadGuest(h, comp_mgr + 0x58ULL, comp_arr) && comp_arr >= 0x100000 && (comp_arr & 7ULL) == 0 &&
                ReadGuest(h, comp_arr + 0x100ULL, warp_mgr) && warp_mgr >= 0x100000 && (warp_mgr & 7ULL) == 0) {
                return warp_mgr;
            }
        }
    }
    return 0;
}

inline bool TriggerNativeWarpEvent(const EdenDsmodHostApi& h,
                                   const std::array<float, 3>& from_xyz,
                                   const std::array<float, 3>& target_xyz,
                                   bool is_depths = false) {
    if (!h.main_base || !h.read_memory || !h.write_memory) {
        return false;
    }

    const u64 warp_mgr = ResolveWarpMgrAddr(h);
    auto read_safe_str = [&](u64 off) -> std::string {
        if (warp_mgr < 0x100000) return {};
        u64 str_ptr = 0;
        if (!ReadGuest(h, warp_mgr + off, str_ptr) || str_ptr < 0x100000) {
            return {};
        }
        char buf[64]{};
        if (!ReadGuestBytes(h, str_ptr, buf, sizeof(buf) - 1)) {
            for (size_t i = 0; i < sizeof(buf) - 1; ++i) {
                u8 c = 0;
                if (!ReadGuest(h, str_ptr + i, c)) break;
                buf[i] = static_cast<char>(c);
                if (c == 0) break;
            }
        }
        buf[sizeof(buf) - 1] = '\0';
        const unsigned char c0 = static_cast<unsigned char>(buf[0]);
        if (c0 < 33 || c0 > 126) {
            return {};
        }
        return std::string(buf);
    };

    const std::string ev_168 = read_safe_str(0x168ULL);
    const std::string ev_208 = read_safe_str(0x208ULL);
    const std::string event_name = !ev_168.empty() ? ev_168 : (!ev_208.empty() ? ev_208 : "WarpOutEvent");

    const bool is_143 = IsBuild143();
    std::array<float, 3> cur_from_xyz = from_xyz;
    const u64 pi_coord_off = is_143 ? 0x660ULL : 0x618ULL;
    const std::array<u64, 2> pi_gots_legacy = {0x461fc90ULL, 0x4622c90ULL};
    const u64 pi_gots_143[1] = {0x0395ea40ULL};
    const u64* pi_ptr_begin = is_143 ? pi_gots_143 : pi_gots_legacy.data();
    const size_t pi_ptr_count = is_143 ? 1 : pi_gots_legacy.size();
    for (size_t i = 0; i < pi_ptr_count; ++i) {
        const u64 pi_got = pi_ptr_begin[i];
        u64 pi_ptr = 0, pi_inst = 0;
        std::array<float, 3> pcoords{};
        if (ReadGuest(h, h.main_base + pi_got, pi_ptr) && pi_ptr >= 0x100000 && (pi_ptr & 7ULL) == 0 &&
            ReadGuest(h, pi_ptr, pi_inst) && pi_inst >= 0x100000 && (pi_inst & 7ULL) == 0 &&
            ReadGuest(h, pi_inst + pi_coord_off, pcoords) &&
            std::isfinite(pcoords[0]) && std::isfinite(pcoords[1]) && std::isfinite(pcoords[2]) &&
            std::fabs(pcoords[0]) < 15000.0f && std::fabs(pcoords[1]) < 15000.0f && std::fabs(pcoords[2]) < 15000.0f) {
            cur_from_xyz = pcoords;
            break;
        }
    }

    const std::array<float, 3> zero_rot = {0.0f, 0.0f, 0.0f};
    if (warp_mgr >= 0x100000) {
        u64 anchor_str = 0;
        if (ReadGuest(h, warp_mgr + 0x40ULL, anchor_str) && anchor_str >= 0x100000) {
            const u8 nul = 0;
            WriteGuest(h, anchor_str, nul);
        }
        WriteGuest(h, warp_mgr + 0x18ULL, cur_from_xyz);
        WriteGuest(h, warp_mgr + 0x24ULL, target_xyz);
        WriteGuest(h, warp_mgr + 0x30ULL, zero_rot);
    }

    u64 event_mgr = 0;
    if (is_143) {
        u64 cand = 0;
        if (ReadGuest(h, h.main_base + 0x03ada558ULL, cand) && cand >= 0x100000 && (cand & 7ULL) == 0) {
            event_mgr = cand;
        }
    } else {
        for (u64 em_got : {0x461f3f8ULL, 0x46223f8ULL}) {
            u64 em_ptr = 0, cand = 0;
            if (ReadGuest(h, h.main_base + em_got, em_ptr) && em_ptr >= 0x100000 && (em_ptr & 7ULL) == 0 &&
                ReadGuest(h, em_ptr, cand) && cand >= 0x100000 && (cand & 7ULL) == 0) {
                event_mgr = cand;
                break;
            }
        }
    }

    u32 em_flags = 0;
    u64 cur_evt = 0;
    if (event_mgr >= 0x100000) {
        ReadGuest(h, event_mgr + 0xa8ULL, em_flags);
        ReadGuest(h, event_mgr + 0x58ULL, cur_evt);
        if ((em_flags & 0x809U) != 0 || cur_evt != 0) {
            return false;
        }
    }

    u64 list = 0, old_prev = 0, old_next = 0, free_head = 0, next_free = 0;
    u32 count = 0, cap = 0;
    bool list_valid = (event_mgr >= 0x100000);
    if (list_valid) {
        list = event_mgr + 0x2f0ULL;
        list_valid = ReadGuest(h, list + 0x00ULL, old_prev) &&
                     ReadGuest(h, list + 0x08ULL, old_next) &&
                     ReadGuest(h, list + 0x10ULL, count) &&
                     ReadGuest(h, list + 0x18ULL, free_head) &&
                     ReadGuest(h, list + 0x28ULL, cap) &&
                     cap > 0 && cap <= 128U && count < cap &&
                     free_head >= 0x100000 && (free_head & 3ULL) == 0 &&
                     old_prev >= 0x100000 && (old_prev & 3ULL) == 0 &&
                     ReadGuest(h, free_head + 0x00ULL, next_free) &&
                     (next_free == 0 || (next_free >= 0x100000 && (next_free & 3ULL) == 0));
    }
    (void)old_next;

    u32 prio_idx = 0;
    {
        u64 pt_ptr = is_143 ? (h.main_base + 0x03ada218ULL) : 0ULL;
        u64 parr = 0;
        u32 pcnt = 0;
        const bool have_pt = is_143
            ? true
            : (ReadGuest(h, h.main_base + 0x4631a30ULL, pt_ptr) && pt_ptr >= 0x100000 && (pt_ptr & 7ULL) == 0);
        if (have_pt &&
            ReadGuest(h, pt_ptr + 0x00ULL, pcnt) &&
            ReadGuest(h, pt_ptr + 0x08ULL, parr) &&
            pcnt > 0 && pcnt <= 256U && parr >= 0x100000 && (parr & 7ULL) == 0) {
            for (u32 i = 0; i < pcnt; ++i) {
                u32 pval = 0;
                if (ReadGuest(h, parr + static_cast<u64>(i) * 4ULL, pval) && pval == 0x12cU) {
                    prio_idx = i;
                    break;
                }
            }
        }
    }

    u64 sub_vt = h.main_base + 0x42cd750ULL;
    {
        u64 got_vt = 0;
        const u64 sub_vt_got = is_143 ? 0x0395eb00ULL : 0x46209d8ULL;
        if (ReadGuest(h, h.main_base + sub_vt_got, got_vt) && got_vt >= 0x100000 && (got_vt & 7ULL) == 0) {
            sub_vt = got_vt + 0x10ULL;
        }
    }

    const u64 node = free_head;
    bool w_buf = false, w_pop = false, w_tail = false, w_prev = false, w_cnt = false, w_flg = false;
    if (list_valid) {
        std::array<u8, 0xec0> buf{};
        auto put = [&](size_t off, const auto& val) {
            std::memcpy(buf.data() + off, &val, sizeof(val));
        };
        auto put_cstr = [&](size_t off, const std::string& s, size_t max_bytes) {
            if (max_bytes == 0) return;
            const size_t n = std::min(s.size(), max_bytes - 1);
            if (n > 0) std::memcpy(buf.data() + off, s.data(), n);
            buf[off + n] = 0;
        };

        put(0x000, u64(h.main_base + (is_143 ? 0x0394d820ULL : 0x45f64d8ULL)));
        put(0x008, u64(node + 0x14ULL));
        put(0x010, int32_t(0x80));
        put_cstr(0x014, event_name, 0x80);
        put(0x098, sub_vt);
        put(0x0a8, int32_t(-1));
        put(0x0b0, u32(prio_idx));
        const std::array<float, 12> id_mtx = {
            1.0f, 0.0f, 0.0f, 0.0f,
            0.0f, 1.0f, 0.0f, 0.0f,
            0.0f, 0.0f, 1.0f, 0.0f
        };
        put(0x0b8, id_mtx);
        put(0x0e8, int32_t(-1));
        put(0x0f0, sub_vt);
        put(0x100, int32_t(-1));
        put(0x108, u64(node + 0x114ULL));
        put(0x110, int32_t(0x100));

        put(0x218, u32(16));
        put(0x220, u64(node + 0x230ULL));
        put(0x228, u32(4));

        for (size_t i = 0; i < 16; ++i) {
            const size_t e = 0x230 + i * 0xc8;
            put(e + 0x00, u32(0));
            put(e + 0x08, u64(node + e + 0x14ULL));
            put(e + 0x10, int32_t(0x80));
        }

        put(0x230 + 0x00, u32(5));
        put_cstr(0x230 + 0x14, "StartPos", 0x80);
        put(0x230 + 0x98, target_xyz);

        put(0x2f8 + 0x00, u32(5));
        put_cstr(0x2f8 + 0x14, "StartRot", 0x80);
        put(0x2f8 + 0x98, zero_rot);

        put_cstr(0x114ULL, "", 0x0c);
        put_cstr(0x120ULL, is_depths ? "MinusField" : "MainField", 0x20);

        put(0x3c0 + 0x00, u32(1));
        put_cstr(0x3c0 + 0x14, "StartPosName", 0x80);
        put(0x3c0 + 0x98, u64(node + 0x114ULL));

        put(0x488 + 0x00, u32(1));
        put_cstr(0x488 + 0x14, "NextBanc", 0x80);
        put(0x488 + 0x98, u64(node + 0x120ULL));

        put(0xeb0, u64(old_prev));
        put(0xeb8, u64(list));

        w_buf = true;
        for (size_t off = 0; off < buf.size();) {
            const size_t page_rem = static_cast<size_t>(0x1000ULL - ((node + off) & 0xfffULL));
            const size_t chunk = std::min<size_t>({64, buf.size() - off, page_rem});
            if (!WriteGuestBytes(h, node + off, buf.data() + off, chunk)) {
                w_buf = false;
                break;
            }
            off += chunk;
        }

        if (w_buf) {
            const u64 node_link = node + 0xeb0ULL;
            w_pop = WriteGuest(h, list + 0x18ULL, next_free);
            w_tail = WriteGuest(h, old_prev + 0x08ULL, node_link);
            w_prev = WriteGuest(h, list + 0x00ULL, node_link);
            w_cnt = WriteGuest(h, list + 0x10ULL, count + 1U);
            w_flg = WriteGuest(h, event_mgr + 0xa8ULL, em_flags | 0x4000U);
        }
    }

    return list_valid && w_buf && w_pop && w_tail && w_prev && w_cnt && w_flg;
}

inline void ApplyPlayerTeleportInRam(const EdenDsmodHostApi& h, u64 ds, u64 /*cached_mgr_addr*/,
                                     const std::array<float, 3>& old_xyz,
                                     const std::array<float, 3>& target_xyz,
                                     bool log_details = false) {
    if (!h.write_memory) return;
    bool w1 = false, w2 = false, w3 = false;
    if (ds >= 0x100000) {
        w1 = WriteVec3(h, ds, kHashCurrentPos, kHashCurrentPosAlt, target_xyz, log_details);
        w2 = WriteVec3(h, ds, kHashSavePos, kHashSavePosAlt, target_xyz, log_details);
        w3 = WriteVec3(h, ds, 0x8773f02dU, 0x6ac2686bU, target_xyz, log_details);
    }
    u64 player_actor = 0, tr = 0, pos_obj = 0, actor_pos_off = 0, cc_body = 0;
    u64 phys_obj = 0, phys_inner = 0, cc10 = 0, cc_in = 0, proxy = 0, rb_in = 0, rb_150 = 0;
    u64 rb_in_body = 0, warp_mgr = 0;
    [[maybe_unused]] u64 pinfo = 0;
    std::array<float, 3> pinfo_pre{};
    bool has_pinfo_pre = false, has_actor_pos_pre = false;
    int phys_hits = 0;

    [[maybe_unused]] auto vt_rva = [&](u64 obj) -> s64 {
        u64 vt = 0;
        if (obj >= 0x100000 && (obj & 7ULL) == 0 && ReadGuest(h, obj, vt) && vt >= h.main_base) {
            return static_cast<s64>(vt - h.main_base);
        }
        return -1;
    };

    auto is_near = [](const std::array<float, 3>& v, const std::array<float, 3>& ref, float tol) -> bool {
        if (!std::isfinite(v[0]) || !std::isfinite(v[1]) || !std::isfinite(v[2])) return false;
        if (std::abs(ref[0]) < 0.5f && std::abs(ref[1]) < 0.5f && std::abs(ref[2]) < 0.5f) return false;
        return std::abs(v[0] - ref[0]) <= tol &&
               std::abs(v[1] - ref[1]) <= tol &&
               std::abs(v[2] - ref[2]) <= tol;
    };

    auto is_finite_in_bounds = [](const std::array<float, 3>& v) -> bool {
        return std::isfinite(v[0]) && std::isfinite(v[1]) && std::isfinite(v[2]) &&
               std::abs(v[0]) <= 20000.0f && std::abs(v[1]) <= 20000.0f && std::abs(v[2]) <= 20000.0f &&
               (std::abs(v[0]) > 0.1f || std::abs(v[1]) > 0.1f || std::abs(v[2]) > 0.1f);
    };

    // Update PlayerInfoMgr live coordinate (+0x618 / +0x660 in 1.4.3) independently of actor resolution
    const bool is_143 = IsBuild143();
    if (h.main_base) {
        const u64 pi_coord_off = is_143 ? 0x660ULL : 0x618ULL;
        const std::array<u64, 2> pi_gots_legacy = {0x461fc90ULL, 0x4622c90ULL};
        const u64 pi_gots_143[1] = {0x0395ea40ULL};
        const u64* pi_ptr_begin = is_143 ? pi_gots_143 : pi_gots_legacy.data();
        const size_t pi_ptr_count = is_143 ? 1 : pi_gots_legacy.size();
        for (size_t i = 0; i < pi_ptr_count; ++i) {
            const u64 pi_got = pi_ptr_begin[i];
            u64 pi_ptr = 0, pi_inst = 0;
            if (ReadGuest(h, h.main_base + pi_got, pi_ptr) && pi_ptr >= 0x100000 && (pi_ptr & 7ULL) == 0 &&
                ReadGuest(h, pi_ptr, pi_inst) && pi_inst >= 0x100000 && (pi_inst & 7ULL) == 0) {
                std::array<float, 3> pcoords{};
                if (ReadGuest(h, pi_inst + pi_coord_off, pcoords) &&
                    std::isfinite(pcoords[0]) && std::isfinite(pcoords[1]) && std::isfinite(pcoords[2]) &&
                    std::abs(pcoords[0]) <= 20000.0f && std::abs(pcoords[1]) <= 20000.0f && std::abs(pcoords[2]) <= 20000.0f) {
                    pinfo = pi_inst;
                    pinfo_pre = pcoords;
                    has_pinfo_pre = true;
                    WriteGuest(h, pi_inst + pi_coord_off, target_xyz);
                    break;
                }
            }
        }
    }

    if (h.main_base && ResolvePlayerActor(h, old_xyz, player_actor, tr, pos_obj, actor_pos_off, cc_body, log_details, &warp_mgr)) {
        std::array<float, 3> live_xyz = old_xyz;
        const u64 live_off = (actor_pos_off == 0x2e8ULL) ? 0x2acULL : 0x2b4ULL;
        if (actor_pos_off) {
            std::array<float, 3> cur_pos_xyz{};
            const bool pos_read_ok = ReadGuest(h, player_actor + actor_pos_off, cur_pos_xyz);
            if (pos_read_ok) {
                has_actor_pos_pre = true;
            }
            std::array<float, 3> cur_live_xyz{};
            const bool live_read_ok = ReadGuest(h, player_actor + live_off, cur_live_xyz);
            if (pos_read_ok && is_finite_in_bounds(cur_pos_xyz)) {
                live_xyz = cur_pos_xyz;
            } else if (live_read_ok && is_finite_in_bounds(cur_live_xyz)) {
                live_xyz = cur_live_xyz;
            }
            WriteGuest(h, player_actor + actor_pos_off, target_xyz);
            if (live_read_ok && is_finite_in_bounds(cur_live_xyz) &&
                ((has_actor_pos_pre && is_near(cur_live_xyz, cur_pos_xyz, 50.0f)) ||
                 is_near(cur_live_xyz, old_xyz, 50.0f) ||
                 (has_pinfo_pre && is_near(cur_live_xyz, pinfo_pre, 50.0f)))) {
                WriteGuest(h, player_actor + live_off, target_xyz);
            }
        }
        // Clear pending world sync flag bit 15 on actor (+0x440)
        u32 act_flags = 0;
        if (ReadGuest(h, player_actor + 0x440ULL, act_flags)) {
            WriteGuest(h, player_actor + 0x440ULL, act_flags & ~0x8000U);
        }
        if (pos_obj >= 0x100000) {
            WriteGuest(h, pos_obj + 0x0ULL, target_xyz);
        }

        // Update PlayerComponent warp sync bit (+0x3a8 -> +0x1459 bit 1)
        if (tr >= 0x100000) {
            u64 player_comp = 0;
            if (ReadGuest(h, tr + 0x3a8ULL, player_comp) && player_comp >= 0x100000 && (player_comp & 7ULL) == 0) {
                u8 pc_flag = 0;
                if (ReadGuest(h, player_comp + 0x1459ULL, pc_flag)) {
                    WriteGuest(h, player_comp + 0x1459ULL, static_cast<u8>(pc_flag | 2U));
                }
            }
        }

        auto matches_origin = [&](const std::array<float, 3>& v, float tol) -> bool {
            return is_near(v, live_xyz, tol) || is_near(v, old_xyz, tol);
        };

        auto update_rb_wrapper = [&](u64 rb, const char* tag, bool force_known_cc) {
            (void)tag;
            if (rb < 0x100000 || (rb & 7ULL)) return;
            // Matrix translation columns in physics rigid body wrapper: +0xa4 (x), +0xb4 (y), +0xc4 (z)
            std::array<float, 3> mpos{};
            bool mtx_valid = ReadGuest(h, rb + 0xa4ULL, mpos[0]) &&
                             ReadGuest(h, rb + 0xb4ULL, mpos[1]) &&
                             ReadGuest(h, rb + 0xc4ULL, mpos[2]) &&
                             std::isfinite(mpos[0]) && std::isfinite(mpos[1]) && std::isfinite(mpos[2]);
            bool did_rb = false;
            if (mtx_valid && (matches_origin(mpos, 25.0f) || (force_known_cc && is_finite_in_bounds(mpos)))) {
                WriteGuest(h, rb + 0xa4ULL, target_xyz[0]);
                WriteGuest(h, rb + 0xb4ULL, target_xyz[1]);
                WriteGuest(h, rb + 0xc4ULL, target_xyz[2]);
                phys_hits++;
                did_rb = true;
            }
            for (u64 off = 0x70ULL; off <= 0x140ULL; off += 4) {
                std::array<float, 3> v{};
                if (ReadGuest(h, rb + off, v) && matches_origin(v, 3.0f)) {
                    WriteGuest(h, rb + off, target_xyz);
                    phys_hits++;
                    did_rb = true;
                }
            }
            if (did_rb || force_known_cc) {
                u64 rb_flags68 = 0;
                if (ReadGuest(h, rb + 0x68ULL, rb_flags68)) {
                    WriteGuest(h, rb + 0x68ULL, rb_flags68 & ~(1ULL << 23));
                }
            }
            u64 b = 0;
            if (ReadGuest(h, rb + 0x60ULL, b) && b >= 0x100000 && (b & 7ULL) == 0) {
                if (tag && std::strcmp(tag, "rb_in") == 0) {
                    rb_in_body = b;
                }
                std::array<float, 3> bpos{};
                bool bpos_valid = ReadGuest(h, b + 0x14ULL, bpos[0]) &&
                                  ReadGuest(h, b + 0x24ULL, bpos[1]) &&
                                  ReadGuest(h, b + 0x34ULL, bpos[2]) &&
                                  std::isfinite(bpos[0]) && std::isfinite(bpos[1]) && std::isfinite(bpos[2]);
                u32 body_flags = 0;
                const bool has_bf = ReadGuest(h, b + 0xd4ULL, body_flags);
                if (did_rb || (bpos_valid && matches_origin(bpos, 25.0f)) || (force_known_cc && has_bf)) {
                    if (has_bf && (body_flags & 0x40U) == 0) {
                        std::array<u8, 48> mtx48{};
                        if (ReadGuestBytes(h, rb + 0x98ULL, mtx48.data(), mtx48.size())) {
                            WriteGuestBytes(h, b + 0x08ULL, mtx48.data(), mtx48.size());
                        }
                    }
                    WriteGuest(h, b + 0x14ULL, target_xyz[0]);
                    WriteGuest(h, b + 0x24ULL, target_xyz[1]);
                    WriteGuest(h, b + 0x34ULL, target_xyz[2]);
                    std::array<float, 3> bpos2{};
                    if (ReadGuest(h, b + 0x44ULL, bpos2) && matches_origin(bpos2, 25.0f)) {
                        WriteGuest(h, b + 0x44ULL, target_xyz);
                    }
                    if (has_bf) {
                        WriteGuest(h, b + 0xd4ULL, body_flags | 0x40U);
                    }
                    phys_hits++;
                }
            }
        };

        auto update_proxy = [&](u64 prx, s64 owner_vt_rva, const char* tag, bool record_pre) {
            (void)owner_vt_rva;
            (void)tag;
            (void)record_pre;
            if (prx < 0x100000 || (prx & 7ULL)) return;
            std::array<float, 3> ppos{};
            const bool ppos_ok = ReadGuest(h, prx + 0x1a8ULL, ppos) &&
                                 std::isfinite(ppos[0]) && std::isfinite(ppos[1]) && std::isfinite(ppos[2]);
            bool proxy_dirty = false;
            if (ppos_ok && matches_origin(ppos, 25.0f)) {
                WriteGuest(h, prx + 0x1a8ULL, target_xyz);
                proxy_dirty = true;
                phys_hits++;
            }
            for (u64 off = 0x10ULL; off <= 0x2e0ULL; off += 4) {
                if (off == 0x18ULL || off == 0x1a8ULL) continue;
                std::array<float, 3> v{};
                if (ReadGuest(h, prx + off, v) && matches_origin(v, 3.0f)) {
                    WriteGuest(h, prx + off, target_xyz);
                    proxy_dirty = true;
                    phys_hits++;
                }
            }
            if (proxy_dirty) {
                u32 f18 = 0, f2f4 = 0;
                if (ReadGuest(h, prx + 0x18ULL, f18)) {
                    WriteGuest(h, prx + 0x18ULL, f18 | 2U);
                }
                if (ReadGuest(h, prx + 0x2f4ULL, f2f4)) {
                    WriteGuest(h, prx + 0x2f4ULL, f2f4 | 1U);
                }
            }
        };

        if (tr >= 0x100000) {
            if (ReadGuest(h, tr + 0x50ULL, phys_obj) && phys_obj >= 0x100000 && (phys_obj & 7ULL) == 0 &&
                ReadGuest(h, phys_obj + 0x20ULL, phys_inner) && phys_inner >= 0x100000 && (phys_inner & 7ULL) == 0) {

                u32 state188 = 0;
                if (ReadGuest(h, phys_inner + 0x188ULL, state188)) {
                    WriteGuest(h, phys_inner + 0x188ULL, state188 | 3U);
                }
                u64 sub158 = 0;
                if (ReadGuest(h, phys_inner + 0x158ULL, sub158) && sub158 >= 0x100000 && (sub158 & 7ULL) == 0) {
                    u8 f15d = 0;
                    if (ReadGuest(h, sub158 + 0x15dULL, f15d)) {
                        WriteGuest(h, sub158 + 0x15dULL, static_cast<u8>(f15d | 0x80U));
                    }
                    u64 sub130 = 0;
                    if (ReadGuest(h, sub158 + 0x130ULL, sub130) && sub130 >= 0x100000 && (sub130 & 7ULL) == 0) {
                        u32 f90 = 0;
                        if (ReadGuest(h, sub130 + 0x90ULL, f90)) {
                            WriteGuest(h, sub130 + 0x90ULL, f90 | 2U);
                        }
                    }
                } else {
                    u8 f18e = 0;
                    if (ReadGuest(h, phys_inner + 0x18eULL, f18e)) {
                        WriteGuest(h, phys_inner + 0x18eULL, static_cast<u8>(f18e | 0x80U));
                    }
                }

                // 1. CharacterController (+0x10)
                if (ReadGuest(h, phys_inner + 0x10ULL, cc10) && cc10 >= 0x100000 && (cc10 & 7ULL) == 0) {
                    if (ReadGuest(h, cc10 + 0x08ULL, cc_in) && cc_in >= 0x100000 && (cc_in & 7ULL) == 0) {
                        const s64 cc_in_vt = vt_rva(cc_in);
                        const bool is_cc_vtable = (cc_in_vt >= 0x45d0000 && cc_in_vt <= 0x45dc000);
                        ReadGuest(h, cc_in + 0x20ULL, proxy);
                        ReadGuest(h, cc_in + 0x18ULL, rb_in);
                        update_proxy(proxy, cc_in_vt, "proxy_in", true);
                        update_rb_wrapper(rb_in, "rb_in", is_cc_vtable);
                    }
                    u32 cc_cnt = 0;
                    u64 cc_arr = 0;
                    if (ReadGuest(h, cc10 + 0x10ULL, cc_cnt) && cc_cnt > 0 && cc_cnt <= 8 &&
                        ReadGuest(h, cc10 + 0x18ULL, cc_arr) && cc_arr >= 0x100000 && (cc_arr & 7ULL) == 0) {
                        for (u32 ci = 0; ci < cc_cnt; ++ci) {
                            u64 elem = 0;
                            if (ReadGuest(h, cc_arr + static_cast<u64>(ci) * 8ULL, elem) && elem >= 0x100000 && (elem & 7ULL) == 0 && elem != cc_in) {
                                const s64 ev = vt_rva(elem);
                                const bool e_cc = (ev >= 0x45d0000 && ev <= 0x45dc000);
                                u64 ep = 0, er = 0;
                                ReadGuest(h, elem + 0x20ULL, ep);
                                ReadGuest(h, elem + 0x18ULL, er);
                                update_proxy(ep, ev, "proxy_arr", false);
                                update_rb_wrapper(er, "rb_arr", e_cc);
                            }
                        }
                    }
                    // Clear velocity/delta buffers in cc10 (+0xd8 / +0xe0) matching 0x17117e0
                    u32 cc_d8 = 0;
                    u64 cc_e0 = 0;
                    if (ReadGuest(h, cc10 + 0xd8ULL, cc_d8) &&
                        ReadGuest(h, cc10 + 0xe0ULL, cc_e0) && cc_e0 >= 0x100000 && (cc_e0 & 7ULL) == 0) {
                        const u32 n_e0 = std::min<u32>(std::max<u32>(cc_d8, 1U), 8U);
                        for (u32 ei = 0; ei < n_e0; ++ei) {
                            u64 el = 0;
                            if (ReadGuest(h, cc_e0 + static_cast<u64>(ei) * 8ULL, el) &&
                                el >= 0x100000 && (el & 7ULL) == 0 && vt_rva(el) >= 0) {
                                const u64 z64 = 0;
                                const u32 z32 = 0;
                                const u8 z8 = 0;
                                WriteGuest(h, el + 0x4cULL, z64);
                                WriteGuest(h, el + 0x54ULL, z64);
                                WriteGuest(h, el + 0x5cULL, z8);
                                WriteGuest(h, el + 0x60ULL, z32);
                                WriteGuest(h, el + 0x70ULL, z64);
                            }
                        }
                    }
                }

                // 2. Main RigidBody (+0x150) & Body list (+0x18 / +0x20)
                if (ReadGuest(h, phys_inner + 0x150ULL, rb_150)) {
                    update_rb_wrapper(rb_150, "rb_150", false);
                }
                u32 rb_cnt = 0;
                u64 rb_list = 0;
                if (ReadGuest(h, phys_inner + 0x18ULL, rb_cnt) && rb_cnt > 0 && rb_cnt <= 16 &&
                    ReadGuest(h, phys_inner + 0x20ULL, rb_list) && rb_list >= 0x100000 && (rb_list & 7ULL) == 0) {
                    u64 ent = 0, grp = 0;
                    if (ReadGuest(h, rb_list, ent) && ent >= 0x100000 && (ent & 7ULL) == 0 &&
                        ReadGuest(h, ent + 0x08ULL, grp) && grp >= 0x100000 && (grp & 7ULL) == 0) {
                        u32 n = 0;
                        u64 arr = 0;
                        if (ReadGuest(h, grp + 0x10ULL, n) && n > 0 && n <= 16 &&
                            ReadGuest(h, grp + 0x18ULL, arr) && arr >= 0x100000 && (arr & 7ULL) == 0) {
                            for (u32 bi = 0; bi < n; ++bi) {
                                u64 rbe = 0;
                                if (ReadGuest(h, arr + 0x08ULL + static_cast<u64>(bi) * 0x18ULL, rbe)) {
                                    update_rb_wrapper(rbe, "rb_grp", false);
                                }
                            }
                        }
                    }
                }
            }
        }
    }
    (void)log_details;
    (void)phys_hits;
    (void)w1;
    (void)w2;
    (void)w3;
    (void)rb_in_body;
    (void)warp_mgr;
}

inline void WritePouchFixedString64(const EdenDsmodHostApi& h, u64 str_addr, const std::string& val) {
    const u64 buf_addr = str_addr + 0x0cULL;
    const s32 max_cap = 0x40;
    WriteGuest(h, str_addr + 0x00ULL, buf_addr);
    WriteGuest(h, str_addr + 0x08ULL, max_cap);
    std::array<char, 64> cbuf{};
    if (!val.empty()) {
        std::strncpy(cbuf.data(), val.c_str(), cbuf.size() - 1);
    }
    WriteGuestBytes(h, buf_addr, cbuf.data(), cbuf.size());
}

inline void TriggerEquipmentRefresh(const EdenDsmodHostApi& h, int category, int part_idx, s32 slot_idx,
                                    const std::string& actor, const std::string& fuse_actor, s32 cur_life) {
    if (!h.main_base || !h.write_memory || !h.read_memory) return;
    u64 pm = GetPouchMgrAddr(h);
    if (pm < 0x100000) return;

    u64 player_actor = 0, tr = 0, po = 0, apo = 0, cb = 0;
    std::array<float, 3> zero_xyz{0.0f, 0.0f, 0.0f};
    const bool has_pa = ResolvePlayerActor(h, zero_xyz, player_actor, tr, po, apo, cb) && player_actor >= 0x100000;

    u64 eq_updater = 0;
    const char* eq_src = "none";
    // 1. Known offsets in PouchMgr
    for (u64 eq_off : {0x480ULL, 0x478ULL, 0x488ULL, 0x470ULL, 0x490ULL, 0x4a0ULL}) {
        u64 cand = 0;
        if (ReadGuest(h, pm + eq_off, cand) && cand >= 0x100000 && (cand & 7ULL) == 0) {
            u64 act = 0;
            if (ReadGuest(h, cand + 0x18ULL, act) && act >= 0x100000 && (act & 7ULL) == 0 &&
                (!has_pa || act == player_actor)) {
                eq_updater = cand;
                eq_src = "pm_known";
                break;
            }
        }
    }
    // 1b. 1.4.3: scan for EquipmentUpdater by its exact vtable (0x03672c18 / 0x03672c50) in PouchMgr, PlayerActor, and ComponentList
    if (!eq_updater && h.main_base) {
        const u64 kEquipVtbl143a = h.main_base + 0x03672c18ULL;
        const u64 kEquipVtbl143b = h.main_base + 0x03672c50ULL;
        auto check_vtbl = [&](u64 cand) -> bool {
            if (cand < 0x100000 || (cand & 7ULL)) return false;
            u64 vtbl = 0;
            return ReadGuest(h, cand, vtbl) && (vtbl == kEquipVtbl143a || vtbl == kEquipVtbl143b);
        };
        for (u64 off = 0x10ULL; off < 0x600ULL && !eq_updater; off += 8) {
            u64 cand = 0;
            if (ReadGuest(h, pm + off, cand) && check_vtbl(cand)) { eq_updater = cand; eq_src = "pm_vtbl"; }
        }
        if (!eq_updater && has_pa) {
            for (u64 off = 0x20ULL; off < 0xc00ULL && !eq_updater; off += 8) {
                u64 cand = 0;
                if (ReadGuest(h, player_actor + off, cand) && check_vtbl(cand)) { eq_updater = cand; eq_src = "pa_vtbl"; }
            }
            u64 comp_list = 0;
            if (!eq_updater && ReadGuest(h, player_actor + 0x228ULL, comp_list) && comp_list >= 0x100000) {
                for (u64 off = 0x0ULL; off < 0x400ULL && !eq_updater; off += 8) {
                    u64 cand = 0;
                    if (ReadGuest(h, comp_list + off, cand) && check_vtbl(cand)) { eq_updater = cand; eq_src = "cl_vtbl"; }
                }
                u64 comp_arr = 0;
                if (!eq_updater && ReadGuest(h, comp_list + 0x50ULL, comp_arr) && comp_arr >= 0x100000) {
                    for (u64 off = 0x0ULL; off < 0x300ULL && !eq_updater; off += 8) {
                        u64 cand = 0;
                        if (ReadGuest(h, comp_arr + off, cand) && check_vtbl(cand)) { eq_updater = cand; eq_src = "carr_vtbl"; }
                    }
                }
            }
        }
    }
    // 2. Scan PouchMgr fields
    if (!eq_updater) {
        for (u64 off = 0x10ULL; off < 0x600ULL; off += 8) {
            u64 cand = 0;
            if (ReadGuest(h, pm + off, cand) && cand >= 0x100000 && (cand & 7ULL) == 0) {
                u64 act = 0;
                if (ReadGuest(h, cand + 0x18ULL, act) && act >= 0x100000 && (act & 7ULL) == 0 &&
                    (!has_pa || act == player_actor)) {
                    u64 tr_c = 0;
                    if (ReadGuest(h, act + 0x228ULL, tr_c) && tr_c >= 0x100000) {
                        eq_updater = cand;
                        eq_src = "pm_scan";
                        break;
                    }
                }
            }
        }
    }
    // 3. Circular reference from PlayerActor: (cand + 0x18 == player_actor)
    if (!eq_updater && has_pa) {
        for (u64 off = 0x20ULL; off < 0xa00ULL; off += 8) {
            u64 cand = 0;
            if (ReadGuest(h, player_actor + off, cand) && cand >= 0x100000 && (cand & 7ULL) == 0) {
                u64 back = 0;
                if (ReadGuest(h, cand + 0x18ULL, back) && back == player_actor) {
                    eq_updater = cand;
                    eq_src = "pa_circ";
                    break;
                }
            }
        }
    }
    // Map companion tab category (0=Weapon, 1=Bow, 2=Shield, 3=Armor) to engine PouchCategory:
    // 0 = Weapon, 1 = Bow, 3 = Shield (2 is Arrow), 4 = Armor
    const u32 pouch_cat = (category == 0) ? 0U : ((category == 1) ? 1U : ((category == 2) ? 3U : 4U));

    // Populate the 0x150-byte equipment payload struct at pm + 0x200 (used by PouchMgr::calc at 0xbef8f4)
    WritePouchFixedString64(h, pm + 0x200ULL, "");
    WritePouchFixedString64(h, pm + 0x250ULL, actor);
    WritePouchFixedString64(h, pm + 0x2a0ULL, (category == 0 || category == 2) ? fuse_actor : "");

    WriteGuest(h, pm + 0x2f0ULL, pouch_cat);
    WriteGuest(h, pm + 0x2f4ULL, slot_idx);

    const s32 life_val = (category <= 2) ? (cur_life > 0 ? cur_life * 100 : 3000) : -1;
    const s32 f2fc = (category == 0 || category == 2) ? 0 : -1;
    const s32 f300 = (category == 0) ? 0 : -1;
    const s32 fuse_life = ((category == 0 || category == 2) && !fuse_actor.empty()) ? 2500 : -1;
    const s32 dye_col = -1;

    WriteGuest(h, pm + 0x2f8ULL, life_val);
    WriteGuest(h, pm + 0x2fcULL, f2fc);
    WriteGuest(h, pm + 0x300ULL, f300);
    WriteGuest(h, pm + 0x304ULL, fuse_life);
    WriteGuest(h, pm + 0x308ULL, dye_col);

    const std::array<float, 4> row0{1.0f, 0.0f, 0.0f, 0.0f};
    const std::array<float, 4> row1{0.0f, 1.0f, 0.0f, 0.0f};
    const std::array<float, 4> row2{0.0f, 0.0f, 1.0f, 0.0f};
    WriteGuest(h, pm + 0x30cULL, row0);
    WriteGuest(h, pm + 0x31cULL, row1);
    WriteGuest(h, pm + 0x32cULL, row2);

    WriteGuest(h, pm + 0x33cULL, 0U);      // modifier type
    WriteGuest(h, pm + 0x340ULL, 0);       // modifier value
    WriteGuest(h, pm + 0x344ULL, -1);      // required -1 for 0x1241304 branch
    WriteGuest(h, pm + 0x348ULL, 0ULL);    // is_unequip=0, action_type=0

    WriteGuest(h, pm + 0x1fcb4ULL, 1U);
    WriteGuest(h, pm + 0x1fcbcULL, static_cast<u8>(1));

    if (category >= 0 && category <= 2) {
        u8 dirty = 0;
        if (ReadGuest(h, pm + 0x490ULL, dirty)) {
            WriteGuest(h, pm + 0x490ULL, static_cast<u8>(dirty & ~(1U << category)));
        }
        if (eq_updater >= 0x100000) {
            u64 eq_flags = 0;
            if (ReadGuest(h, eq_updater + 0x4600ULL, eq_flags)) {
                // Bit 20 (0x100000) triggers PouchMgr::calc (0xbef8f4 -> 0xdf5050) to send the Equip message!
                WriteGuest(h, eq_updater + 0x4600ULL, eq_flags | 0x100020ULL);
            }
        }
        if (h.log) {
            char msg[160];
            std::snprintf(msg, sizeof(msg), "[TOTK_EQUIP] Sent 3D equip msg cat=%u slot=%d actor=%s pm=0x%llx eq_up=0x%llx",
                          pouch_cat, slot_idx, actor.c_str(),
                          static_cast<unsigned long long>(pm),
                          static_cast<unsigned long long>(eq_updater));
            h.log(h.userdata, EDEN_DSMOD_LOG_INFO, msg);
        }
    } else if (category == 3) {
        // Armor (part_idx: 0=Head, 1=Upper, 2=Lower)
        u8 dirty = 0;
        if (ReadGuest(h, pm + 0x490ULL, dirty)) {
            u8 bit = static_cast<u8>(part_idx == 0 ? 0 : (part_idx == 2 ? 1 : 2));
            WriteGuest(h, pm + 0x490ULL, static_cast<u8>(dirty & ~(1U << bit)));
        }
        if (eq_updater >= 0x100000) {
            u64 eq_flags = 0;
            if (ReadGuest(h, eq_updater + 0x4600ULL, eq_flags)) {
                WriteGuest(h, eq_updater + 0x4600ULL, eq_flags | 0x100020ULL);
            }
            u64 armor_comp = 0;
            if (!ReadGuest(h, eq_updater + 0x1620ULL, armor_comp) || armor_comp < 0x100000 || (armor_comp & 7ULL)) {
                u64 p10 = 0;
                if (ReadGuest(h, eq_updater + 0x10ULL, p10) && p10 >= 0x100000 && (p10 & 7ULL) == 0) {
                    ReadGuest(h, p10 + 0x150ULL, armor_comp);
                }
            }
            if (armor_comp >= 0x100000) {
                WriteGuest(h, armor_comp + 0x2ccULL, static_cast<u8>(1));
                u64 part_off = (part_idx == 0 ? 0x2cfULL : (part_idx == 1 ? 0x2f7ULL : 0x323ULL));
                WriteGuest(h, armor_comp + part_off, static_cast<u8>(1));
            }
            if (h.log) {
                char msg[160];
                std::snprintf(msg, sizeof(msg), "[TOTK_EQUIP] Sent Armor 3D equip msg part=%d slot=%d actor=%s pm=0x%llx ac=0x%llx",
                              part_idx, slot_idx, actor.c_str(),
                              static_cast<unsigned long long>(pm),
                              static_cast<unsigned long long>(armor_comp));
                h.log(h.userdata, EDEN_DSMOD_LOG_INFO, msg);
            }
        }
    }
}

} // namespace totk_mem

// ============================================================================
// Companion State & UI Publishing
// ============================================================================
struct PouchEntry {
    s32 slot_idx{0};
    std::string actor;
    std::string name_fr;
    std::string desc_fr;
    std::string icon;
    std::string fuse_actor;
    std::string fuse_name;
    std::string fuse_icon;
    std::string bonus_icon;
    std::string bonus_key;
    std::string bonus_label;
    s32 value{0};
    s32 base_power{0};
    s32 fuse_power{0};
    s32 total_power{0};
    s32 max_life{30};
    s32 cur_life{30};
    s32 dur_pct{100};
    s32 recover{0};
    s32 price{0};
    s32 defense{0};
    s32 eff_level{0};
    s32 eff_time{0};
    u32 eff_hash{0};
    u16 set_id{0};
    u8 armor_part{0};
    u8 bow_multi{1};
    bool equipped{false};
    bool is_breaking{false};
    bool has_fuse{false};
    bool has_bonus{false};
    bool has_heart_rec{false};
};

struct PoiRender {
    float x{0.0f};
    float y{0.0f};
    float z{0.0f};
    uint8_t kind{0};
    bool can_warp{false};
    std::string name;
    std::string sub;
    std::string icon;
};

struct TotkState {
    u64 cached_mgr_addr{0};
    u64 rupee_val_addr{0};
    u64 life_val_addr{0};
    u64 max_life_val_addr{0};
    bool live_connected{false};
    bool player_spawned{false};
    float battery_energy_val{25000.0f};
    float battery_max_energy{25000.0f};
    s64 battery_total_cells{9};
    s64 battery_cur_segs{25};
    s64 battery_max_segs{25};
    bool battery_manual_override{false};

    // Player Vitals & Status
    s64 hearts{3};
    s64 hearts_q{12};
    s64 max_hearts{3};
    s64 extra_hearts{0};
    s64 gloom_hearts{0};
    s64 stamina_wheels{1};
    s64 stamina_pct{100};
    s64 battery_cells{1};
    s64 rupees{0};
    s64 zonaite{0};
    s64 poes{0};
    s64 arrows{0};

    // Position & Map
    double pos_x{0.0};
    double pos_y{0.0};
    double pos_z{0.0};
    double prev_x{0.0};
    double prev_z{0.0};
    double heading{0.0};
    s64 map_layer{0};
    bool manual_layer{false};
    s64 player_layer{0};

    // Map filters
    bool map_filters_open{false};
    bool map_sensor_open{false};
    s64 map_sensor_tab{0};   // 0=Sac, 1=Tous ingrédients, 2=Monstres/Boss, 3=Faune/Minerais, 4=Armes/Arcs
    s64 map_sensor_page{0};
    std::string map_sensor_feedback{};
    int map_sensor_feedback_ticks{0};
    bool prefs_loaded{false};
    s64 filter_shrines{1};
    s64 filter_towers{1};
    s64 filter_tears{1};
    s64 filter_places{1};
    s64 filter_koroks{0}; // 0 = OFF, 1 = NON TROUVÉS, 2 = TROUVÉS, 3 = TOUS
    s64 filter_bosses{0};
    s64 filter_todo{0};
    std::array<s64, 7> filter_boss_kind{1, 1, 1, 1, 1, 1, 1};

    std::vector<PoiRender> visible_pois;
    std::vector<PoiRender> minimap_pois;
    std::array<uint8_t, 900> korok_found{};
    s32 korok_total_live{-1};
    std::array<uint8_t, 512> marker_unlocked{};
    std::array<uint8_t, totk_boss::kBossCount> boss_defeated{};
    size_t marker_poll_cursor{0};
    size_t boss_poll_cursor{0};
    size_t korok_poll_cursor{0};
    s64 selected_marker_idx{-1};

    // Dashboard: Sages, Env, Sheikah Radar & Active Buff
    static constexpr int kSageCooldownMs = 1100;
    s64 radar_mode{0}; // 0=Sanctuaire, 1=Racine, 2=Korogu, 3=Grotte/Elusis, 4=Griotor, 5=Lithorok, 6=Hinox, 7=Golem/Gigatracien/Moldarquor, 8=Capteur Pru'ha
    double radar_target_x{0.0};
    double radar_target_y{0.0};
    double radar_target_z{0.0};
    s64 radar_target_layer{0};
    bool radar_has_target{false};
    totk_bridge::BridgeClient bridge{};
    s32 purah_sensor_mode_val{static_cast<s32>(0x0741f1b1U)}; // 0xb6eede09=None, 0x0741f1b1=Dungeon, 0x9610d708=Actor
    std::string purah_sensor_actor{};
    int purah_preset_idx{0};
    totk_recipes::RecipesState recipes_state{};
    std::array<bool, 5> sage_got{false, false, false, false, false};
    std::array<bool, 5> sage_summon{false, false, false, false, false};
    std::array<int, 5> sage_lock_ticks{0, 0, 0, 0, 0};
    std::array<float, 5> sage_skill_rem{0.0f, 0.0f, 0.0f, 0.0f, 0.0f};
    std::array<float, 5> sage_skill_max{0.0f, 0.0f, 0.0f, 0.0f, 0.0f};
    u64 cached_sage_cm{0};
    u64 cached_sage_slot0{0};
    u64 cached_sage_stride{0};
    std::array<int, 5> cached_sage_slots{-1, -1, -1, -1, -1};
    std::chrono::steady_clock::time_point sage_cd_until{};
    int sage_cd_target{-1};
    int SageCooldownRemMs() const {
        if (sage_cd_until.time_since_epoch().count() == 0) return 0;
        const auto now = std::chrono::steady_clock::now();
        if (now >= sage_cd_until) return 0;
        return static_cast<int>(std::chrono::duration_cast<std::chrono::milliseconds>(sage_cd_until - now).count());
    }
    float world_hour{12.0f};
    int world_weather{0};
    std::array<int, 4> world_forecast{0, 0, 0, 0};
    float world_temp{21.0f};
    bool world_sneak{false};
    double world_noise_pct{8.0};
    double prev_noise_x{0.0};
    double prev_noise_z{0.0};
    bool has_prev_noise{false};
    u32 active_buff_hash{0};
    s32 active_buff_lvl{0};
    s32 active_buff_time{0};

    s64 active_ability{0};
    u64 ability_val_addr{0};
    s32 ability_launch_ticks{0};
    s32 arrow_combo_ticks{0};

    // Equipped Gear
    std::string eq_weapon_actor;
    std::string eq_weapon_fuse_actor;
    std::string eq_weapon_fuse_icon;
    std::string eq_weapon_name{"Aucune arme"};
    std::string eq_weapon_icon;
    s64 eq_weapon_life{0};
    s64 eq_weapon_max_life{0};
    s64 eq_weapon_dur_pct{0};
    s64 eq_weapon_is_breaking{0};
    s64 eq_weapon_power{0};

    std::string eq_bow_actor;
    std::string eq_bow_name{"Aucun arc"};
    std::string eq_bow_icon;
    s64 eq_bow_life{0};
    s64 eq_bow_max_life{0};
    s64 eq_bow_dur_pct{0};
    s64 eq_bow_is_breaking{0};
    s64 eq_bow_power{0};

    std::string eq_shield_actor;
    std::string eq_shield_fuse_actor;
    std::string eq_shield_fuse_icon;
    std::string eq_shield_name{"Aucun bouclier"};
    std::string eq_shield_icon;
    s64 eq_shield_life{0};
    s64 eq_shield_max_life{0};
    s64 eq_shield_dur_pct{0};
    s64 eq_shield_is_breaking{0};
    s64 eq_shield_guard{0};

    // Equip Selection State
    std::string companion_equipped_weapon;
    std::string companion_equipped_bow;
    std::string companion_equipped_shield;
    std::array<std::string, 3> companion_equipped_armor;
    std::string prev_game_wpn;
    std::string prev_game_bow;
    std::string prev_game_shd;
    s32 equip_hold_ticks[4]{0, 0, 0, 0};
    s32 pending_equip_idx[3]{-1, -1, -1};
    s32 pending_armor_idx[3]{-1, -1, -1};
    std::string eq_armor_actor[3];
    s32 equip_seq_step{0};
    s32 equip_seq_tick{0};
    s32 equip_seq_tab{0};
    s32 warp_seq_step{0};
    s32 warp_seq_tick{0};

    // Map Teleport Hold Override
    s32 teleport_hold_ticks{0};
    std::array<float, 3> teleport_origin_xyz{0.0f, 0.0f, 0.0f};
    std::array<float, 3> teleport_target_xyz{0.0f, 0.0f, 0.0f};
    std::string teleport_status_text{};

    // Inventory UI state
    s64 inv_tab{0};
    s64 weapon_filter{0}; // 0=Toutes, 1=1 Main, 2=2 Mains, 3=Lance
    s64 gear_sort{0};     // 0=Sac jeu, 1=Puissance, 2=Durabilité
    s64 armor_sort{0};    // 0=Par Set, 1=Défense, 2=Sac jeu
    s64 mat_filter{0};    // 0=Tout, 1=Monstres, 2=Élém., 3=Gemmes, 4=Soin/Insectes
    s64 food_filter{0};   // 0=Tout, 1=Coeurs/Max, 2=Endurance/Vit, 3=Combat/Climat, 4=Remèdes
    s64 zonai_filter{0};  // 0=Tout, 1=Mobilité, 2=Combat, 3=Utilitaire
    s64 inv_scroll{0};

    static bool IsElementalMaterial(const std::string& a) {
        if (a.rfind("Item_Fruit_E", 0) == 0 || a.rfind("Item_Fruit_F", 0) == 0 ||
            a.rfind("Item_Fruit_G", 0) == 0 || a.rfind("Item_Fruit_H", 0) == 0 ||
            a.rfind("Item_Fruit_I", 0) == 0 || a.rfind("Item_Fruit_J", 0) == 0 ||
            a.rfind("Item_Fruit_K", 0) == 0 || a.rfind("Item_Fruit_L", 0) == 0 ||
            a.rfind("Item_Fruit_P", 0) == 0) return true;
        if (a.rfind("Item_Chuchu_", 0) == 0 || a.rfind("Item_Keese_", 0) == 0) return true;
        if (a == "Item_Plant_Q" || a == "Item_Plant_R" || a == "Item_Plant_S") return true;
        if (a == "Item_Ore_B" || a == "Item_Ore_C" || a == "Item_Ore_D" || a == "Item_Ore_E") return true;
        if (a.find("Fire") != std::string::npos || a.find("Ice") != std::string::npos ||
            a.find("Electric") != std::string::npos || a.find("Bomb") != std::string::npos) return true;
        return false;
    }

    static bool IsZonaiMobility(const std::string& a) {
        // Fan, Wing, Balloon, Cart, Sled, SteeringStick, WheelBig/Small, Rocket, FloatingSkiff, Tire
        for (const char* k : {"Fan", "Wing", "Balloon", "Cart", "Sled", "Handle", "Wheel", "Rocket", "Tire", "Glider", "Skiff"}) {
            if (a.find(k) != std::string::npos) return true;
        }
        return false;
    }

    static bool IsZonaiCombat(const std::string& a) {
        for (const char* k : {"Cannon", "Beam", "Flame", "Frost", "Shock", "Laser", "Spiky", "Hydrant", "Bomb", "TimeBomb", "Emitter", "Homing"}) {
            if (a.find(k) != std::string::npos) return true;
        }
        return false;
    }

    std::vector<size_t> GetFilteredInvIndices(int tab) const {
        std::vector<size_t> out;
        if (tab < 0 || tab > 7) return out;
        const auto& items = pouch[tab];
        out.reserve(items.size());
        for (size_t i = 0; i < items.size(); ++i) {
            const auto& it = items[i];
            const auto& a = it.actor;
            if (tab == 0 && weapon_filter != 0) {
                if (weapon_filter == 1 && a.rfind("Weapon_Sword_", 0) != 0) continue;
                if (weapon_filter == 2 && a.rfind("Weapon_Lsword_", 0) != 0) continue;
                if (weapon_filter == 3 && a.rfind("Weapon_Spear_", 0) != 0) continue;
            } else if (tab == 4 && mat_filter != 0) {
                if (mat_filter == 1) {
                    if (a.rfind("Item_Enemy_", 0) != 0 && totk_combat::GetAttachmentDamage(a.c_str()) < 6) continue;
                } else if (mat_filter == 2) {
                    if (!IsElementalMaterial(a)) continue;
                } else if (mat_filter == 3) {
                    if (a.rfind("Item_Ore_", 0) != 0) continue;
                } else if (mat_filter == 4) {
                    if (a.rfind("Item_Enemy_", 0) == 0 || a.rfind("Item_Ore_", 0) == 0 ||
                        a.rfind("Item_Zonau_", 0) == 0) continue;
                } else if (mat_filter == 5) {
                    if (std::find(fav_materials.begin(), fav_materials.end(), a) == fav_materials.end()) continue;
                }
            } else if (tab == 5 && food_filter != 0) {
                const bool is_elixir = (a.rfind("Item_Cook_C_", 0) == 0);
                const u32 eh = it.eff_hash;
                const bool is_heart = (it.recover > 0 && (eh == 0 || eh == 0xb6efd429U || eh == 0xaa30be1bU || eh == 0xe84e5be4U)); // Plain / LifeMaxUp / LifeRepair
                const bool is_stam  = (eh == 0xf7b9b057U || eh == 0xdf1bfae2U || eh == 0x26d5a3b0U || eh == 0xb87042f4U); // RecoverStamina / ExStamina / MoveSpeed / Glow
                const bool is_buff  = (eh != 0 && eh != 0xb6efd429U && !is_heart && !is_stam);
                if (food_filter == 1 && !(is_heart || eh == 0xaa30be1bU || eh == 0xe84e5be4U)) continue;
                if (food_filter == 2 && !is_stam) continue;
                if (food_filter == 3 && !is_buff) continue;
                if (food_filter == 4 && !is_elixir) continue;
                if (food_filter == 5 && std::find(fav_dishes.begin(), fav_dishes.end(), a) == fav_dishes.end()) continue;
            } else if (tab == 6 && zonai_filter != 0) {
                const bool mob = IsZonaiMobility(a);
                const bool cbt = IsZonaiCombat(a);
                if (zonai_filter == 1 && !mob) continue;
                if (zonai_filter == 2 && !cbt) continue;
                if (zonai_filter == 3 && (mob || cbt)) continue;
                if (zonai_filter == 4 && std::find(fav_materials.begin(), fav_materials.end(), a) == fav_materials.end()) continue;
            }
            out.push_back(i);
        }
        if (tab <= 2 && gear_sort != 0) {
            std::stable_sort(out.begin(), out.end(), [&](size_t ia, size_t ib) {
                const auto& a = items[ia];
                const auto& b = items[ib];
                if (gear_sort == 1) {
                    if (a.total_power != b.total_power) return a.total_power > b.total_power;
                    if (a.cur_life != b.cur_life) return a.cur_life > b.cur_life;
                } else if (gear_sort == 2) {
                    if (a.cur_life != b.cur_life) return a.cur_life > b.cur_life;
                    if (a.dur_pct != b.dur_pct) return a.dur_pct > b.dur_pct;
                }
                return ia < ib;
            });
        } else if (tab == 3 && armor_sort != 2) {
            std::stable_sort(out.begin(), out.end(), [&](size_t ia, size_t ib) {
                const auto& a = items[ia];
                const auto& b = items[ib];
                if (armor_sort == 0) {
                    if (a.set_id != b.set_id) return a.set_id < b.set_id;
                    if (a.armor_part != b.armor_part) return a.armor_part < b.armor_part;
                    if (a.defense != b.defense) return a.defense > b.defense;
                } else if (armor_sort == 1) {
                    if (a.defense != b.defense) return a.defense > b.defense;
                    if (a.set_id != b.set_id) return a.set_id < b.set_id;
                    if (a.armor_part != b.armor_part) return a.armor_part < b.armor_part;
                }
                return ia < ib;
            });
        }
        return out;
    }
    s64 inv_page{0};
    s64 inv_selected{0};
    s32 last_active_wi{-2};
    s32 last_active_bi{-2};
    std::vector<size_t> armor_set_queue;
    s32 armor_set_cooldown{0};
    bool armor_sets_open{false};
    bool armor_bio_mode{false};
    bool set_save_mode{false};
    std::array<std::string, 3> saved_armor_set{"", "", ""};
    std::array<std::array<std::string, 3>, 3> saved_armor_sets{};
    std::array<std::array<std::string, 3>, 8> preset_overrides{};
    std::vector<std::string> fav_recipes; // Up to 20 pinned favorite recipes
    std::vector<std::string> fav_materials; // Up to 40 favorite materials / zonai
    std::vector<std::string> fav_dishes; // Up to 20 favorite dishes (tab 5)
    struct CustomRecipe {
        std::string name;
        std::vector<std::string> actors;
    };
    std::vector<CustomRecipe> custom_recipes; // Up to 12 user-created recipes
    s64 custom_rec_selected{-1};
    bool custom_rec_builder_open{false};
    std::array<std::string, 5> custom_rec_draft{};
    int custom_rec_slot{0};
    bool recipes_open{false};
    bool fuse_menu_open{false};

    // Map Quest Pin & Custom POIs
    bool quest_pin_active{false};
    double quest_pin_x{0.0};
    double quest_pin_y{0.0};
    int quest_pin_layer{0};
    std::string quest_pin_name;
    struct CustomPin {
        double x{0.0};
        double y{0.0};
        int layer{0};
        int kind{0};
    };
    std::vector<CustomPin> custom_pins; // Up to 8 user-placed POIs
    bool pin_mode{false};
    bool map_focus_active{false};
    int map_focus_ticks{0};
    double map_focus_x{0.0};
    double map_focus_y{0.0};
    s64 map_reset_seq{0};

    // Hyrule Compendium (Encyclopédie d'Hyrule) live state
    s64 comp_cat{0};    // 0=Faune, 1=Monstres, 2=Matériaux, 3=Équipements, 4=Trésors
    s64 comp_filter{1}; // 0=Toutes, 1=À photographier, 2=Acquises
    s64 mini_zoom{2};   // Tablette mini-carte : index dans kMiniZoomSpan
    int ui_lang{totk_i18n::LANG_FR};
    bool lang_manual{false};
    int last_published_lang{-1};
    std::string build_id{};
    std::string game_version{"INCONNUE"};
    bool version_ok{false};
    bool gamedata_ready{false};
    int inworld_ticks{0};
    bool in_world{false};
    totk_msbt::LocaleTexts locale_texts{};
    // 4 New Companion Overlays:
    bool fairy_planner_open{false};
    s64 fairy_planner_filter{0}; // 0=Toutes tenues, 1=Équipées seul.
    std::vector<std::string> fairy_planner_actors;
    bool regions_open{false};
    bool fuse_sim_open{false};
    s64 fuse_sim_wpn_idx{0};
    s64 fuse_sim_mat_idx{0};
    std::vector<size_t> fuse_sim_wpn_list;
    std::vector<size_t> fuse_sim_mat_list;
    bool boss_tracker_open{false};
    s64 blood_moon_ms{0}; // Active play milliseconds fallback (10,080,000 ms = 2h48m)
    float game_bm_sec{-1.0f}; // Live GameDataStore Blood Moon timer (0..10080s)
    s64 last_map_tap_seq{0};
    s64 comp_selected{0};
    std::array<uint8_t, totk_extra::kCompendiumCount> comp_state{}; // 0=Unopened, 1=TakePhoto, 2=Buy
    size_t comp_poll_cursor{0};
    struct FuseTargetRef {
        int target_tab{0};
        size_t target_idx{0};
    };
    std::vector<FuseTargetRef> fuse_targets;
    std::string inv_feedback_text;
    s32 inv_feedback_ticks{0};
    std::string quest_feedback_text;
    s32 quest_feedback_ticks{0};
    s32 last_active_si{-2};
    std::array<std::vector<PouchEntry>, 8> pouch;

    // Quest Journal UI state
    s64 quest_tab{0};
    s64 quest_status_filter{0}; // 0=Toutes, 1=En cours, 2=À faire, 3=Terminées
    s64 quest_scroll{0};
    s64 quest_page{0};
    s64 quest_selected{0};

    struct CachedQuest {
        int priority{1}; // 0 = EN COURS, 1 = NON COMMENCÉE, 2 = TERMINÉE
        const char* status_label{"NON COMMENCÉE"};
        const char* status_col{"#FF9E8A60"};
        const char* name_col{"#FFD8D0BA"};
    };
    std::array<CachedQuest, totk_data::kQuestCount> quest_cache{};
    size_t quest_poll_cursor{0};
    uint32_t pouch_poll_tick{0};
    bool pouch_polled_once{false};
    std::array<bool, 6> ability_unlocked{false, false, false, false, false, false};

    bool IsInvTabUnlocked(int cat) const {
        return cat >= 0 && cat < 8 && !pouch[static_cast<size_t>(cat)].empty();
    }

    int FirstUnlockedInvTab() const {
        for (int c = 0; c < 8; ++c) {
            if (IsInvTabUnlocked(c)) return c;
        }
        return 0;
    }

    bool IsAbilityUnlocked(int a) const {
        if (a < 0 || a >= 6) return false;
        return ability_unlocked[static_cast<size_t>(a)];
    }

    TotkState() {
        for (size_t i = 0; i < totk_data::kQuestCount; ++i) {
            quest_cache[i].priority = 1;
            quest_cache[i].status_label = "[o] NON COMMENCEE";
            quest_cache[i].status_col = "#FF9E8A60";
            quest_cache[i].name_col = "#FFB8B09C";
        }
    }
};

const char* GetRegionNameLocalized(double x, double z, s64 layer, const totk_msbt::LocaleTexts& msbt, int lang) {
    auto pick = [&](const char* loc_key, const char* fr, const char* en) -> const char* {
        if (msbt.loaded && loc_key) {
            if (auto it = msbt.marker_names.find(loc_key); it != msbt.marker_names.end() && !it->second.empty()) {
                return it->second.c_str();
            }
        }
        return (lang == totk_i18n::LANG_FR) ? fr : en;
    };
    if (layer == 1) {
        if (x > -800 && x < 800 && z > 200 && z < 1800) return pick("BeginningIsland", "Île céleste du Prélude", "Great Sky Island");
        if (z < -1800 && x < -1500) return pick("MapRegion_Hebura_Sky", "Espace aérien d'Hébra", "Hebra Sky");
        if (z < -1500 && x > 1500) return pick("MapRegion_Eldin_Sky", "Espace aérien d'Ordinn", "Eldin Sky");
        if (z > 1500 && x < -1500) return pick("MapRegion_Gerudo_Sky", "Espace aérien Gerudo", "Gerudo Sky");
        return pick("HyruleSkyIsland", "Îles célestes d'Hyrule", "Hyrule Sky Islands");
    }
    if (layer == 2) {
        if (x > -900 && x < 700 && z > -1400 && z < 600) {
            return pick("MapRegion_HyrulePrairie_Underground", "Sous le centre d'Hyrule", "Central Hyrule Depths");
        }
        return pick("HyruleUnderground", "Profondeurs d'Hyrule", "The Depths");
    }
    if (x > -900 && x < 700 && z > -1400 && z < 600) return pick("MapRegion_HyrulePrairie", "Centre d'Hyrule", "Central Hyrule");
    if (x < -1600 && z < -1200) return pick("MapRegion_Hebura", "Hébra", "Hebra");
    if (x > 2200 && z < -1000) return pick("MapRegion_Tamul", "Akkala", "Akkala");
    if (x > 1200 && z < -1200) return pick("MapRegion_Eldin", "Ordinn", "Eldin");
    if (x > 2200 && z > -1200 && z < 1200) return pick("MapRegion_Lanayru", "Lanelle", "Lanayru");
    if (x < -1400 && z > 1200) return pick("MapRegion_Gerudo", "Contrées Gerudos", "Gerudo");
    if (x > 1200 && z > 1400) return pick("MapRegion_Hateru", "Necluda", "Necluda");
    if (z > 1600) return pick("MapRegion_Firone", "Firone", "Faron");
    return pick("HyruleGround", "Royaume d'Hyrule", "Hyrule Kingdom");
}

totk_assets::RomfsReader MakeRomfsReader(const EdenDsmodHostApi& h) {
    return [read_romfs = h.read_romfs, userdata = h.userdata](const std::string& path) -> std::optional<std::vector<u8>> {
        if (!read_romfs) return std::nullopt;
        const auto size = read_romfs(userdata, path.c_str(), 0, nullptr, 0);
        if (!size || size > 64 * 1024 * 1024) return std::nullopt;
        std::vector<u8> out(size);
        if (read_romfs(userdata, path.c_str(), 0, out.data(), size) != size) return std::nullopt;
        return out;
    };
}

class Module {
public:
    Module() = default;

    void SetBuildId(const char* config_json) {
        state_.build_id.clear();
        bool host_build_match = false;
        if (config_json && config_json[0]) {
            const std::string cfg(config_json);
            if (cfg.find("\"_build_match\":true") != std::string::npos ||
                cfg.find("\"_build_match\": true") != std::string::npos) {
                host_build_match = true;
            }
            const auto pos = cfg.find("\"_build_id\"");
            if (pos != std::string::npos) {
                const auto colon = cfg.find(':', pos + 11);
                const auto q1 = (colon != std::string::npos) ? cfg.find('"', colon + 1) : std::string::npos;
                const auto q2 = (q1 != std::string::npos) ? cfg.find('"', q1 + 1) : std::string::npos;
                if (q1 != std::string::npos && q2 != std::string::npos && q2 > q1 + 1) {
                    const std::string raw = cfg.substr(q1 + 1, q2 - q1 - 1);
                    for (size_t i = 0; i < raw.size() && state_.build_id.size() < 16; ++i) {
                        if (std::isxdigit(static_cast<unsigned char>(raw[i]))) {
                            state_.build_id.push_back(static_cast<char>(std::toupper(static_cast<unsigned char>(raw[i]))));
                        }
                    }
                }
            } else {
                for (int i = 0; i < 16 && config_json[i] != '\0'; ++i) {
                    if (std::isxdigit(static_cast<unsigned char>(config_json[i]))) {
                        state_.build_id.push_back(static_cast<char>(std::toupper(static_cast<unsigned char>(config_json[i]))));
                    }
                }
            }
        }
        struct KnownBuild { const char* id; const char* ver; };
        static constexpr KnownBuild kKnown[] = {
            {"6F32C68DD3BC7D77", "1.2.0"},
            {"277178B7DBA1B6D4", "1.4.3"},
        };
        state_.version_ok = host_build_match;
        state_.game_version = host_build_match ? "COMPATIBLE" : "INCONNUE";
        for (const auto& kb : kKnown) {
            if (state_.build_id == kb.id) {
                state_.version_ok = true;
                state_.game_version = kb.ver;
                break;
            }
        }
        totk_mem::IsBuild143Ref().store(state_.build_id == "277178B7DBA1B6D4", std::memory_order_relaxed);
    }

    void SetAstcDecoder(totk_assets::AstcDecoder decoder) {
        decoder_.SetAstcDecoder(decoder);
    }

    void SetExtensions(const EdenDsmodHostExtensions* ext) {
        host_ext_ = ext;
    }

    void SetHost(const EdenDsmodHostApi& host) {
        last_host_ = host;
        has_host_ = true;
    }

    EdenDsmodBool LoadImage(const EdenDsmodHostApi* host, const char* key, void* receiver, EdenDsmodImageSink sink) {
        if (!host || !host->read_romfs || !key || !sink) {
            return EDEN_DSMOD_FALSE;
        }
        auto img = decoder_.Load(MakeRomfsReader(*host), key);
        if (!img || img->rgba.empty()) {
            return EDEN_DSMOD_FALSE;
        }
        sink(receiver, img->width, img->height, img->rgba.data(), img->rgba.size());
        return EDEN_DSMOD_TRUE;
    }

    EdenDsmodBool DecodeFont(const uint8_t* bytes, size_t size, void* receiver, EdenDsmodFontSink sink) {
        if (!bytes || !sink || !has_host_ || !last_host_.read_romfs) {
            return EDEN_DSMOD_FALSE;
        }
        const auto spec = totk_assets::ParseFontSpec({bytes, size});
        if (!spec) return EDEN_DSMOD_FALSE;
        const auto font = totk_assets::BuildFontAtlas(MakeRomfsReader(last_host_), *spec);
        if (!font || font->glyphs.empty()) return EDEN_DSMOD_FALSE;
        sink(receiver, font->line_height, font->first_codepoint, font->glyphs.data(),
             static_cast<uint32_t>(font->glyphs.size()));
        return EDEN_DSMOD_TRUE;
    }

    void AutoDetectLanguage(const EdenDsmodHostApi& h) {
        if (state_.lang_manual || !h.get_i64) return;
        const s64 idx = h.get_i64(h.userdata, "__language_index", -1);
        if (idx < 0) return;
        // Switch Language enum: 0=JA, 1=EN-US, 2=FR, 3=DE, 4=IT, 5=ES, 6=ZH-CN,
        // 7=KO, 8=NL, 9=PT, 10=RU, 11=ZH-TW, 12=EN-GB, 13=FR-CA, 14=ES-LA
        int detected = totk_i18n::LANG_EN;
        switch (idx) {
            case 0: detected = totk_i18n::LANG_JA; break;
            case 2: case 13: detected = totk_i18n::LANG_FR; break;
            case 3: detected = totk_i18n::LANG_DE; break;
            case 4: detected = totk_i18n::LANG_IT; break;
            case 5: case 14: detected = totk_i18n::LANG_ES; break;
            case 6: detected = totk_i18n::LANG_ZH_CN; break;
            case 7: detected = totk_i18n::LANG_KO; break;
            case 8: detected = totk_i18n::LANG_NL; break;
            case 10: detected = totk_i18n::LANG_RU; break;
            case 11: detected = totk_i18n::LANG_ZH_TW; break;
            default: detected = totk_i18n::LANG_EN; break;
        }
        if (detected != state_.ui_lang) {
            state_.ui_lang = detected;
            state_.locale_texts.Clear();
            state_.last_published_lang = -1;
            state_.pouch_polled_once = false;
            state_.pouch_poll_tick = 0;
        }
    }

    void EnsureLocaleLoaded(const EdenDsmodHostApi& h) {
        AutoDetectLanguage(h);
        if (!h.read_romfs) return;
        const int li = std::clamp(state_.ui_lang, 0, totk_i18n::LANG_COUNT - 1);
        const auto& meta = totk_i18n::kLangs[static_cast<size_t>(li)];
        if (state_.locale_texts.loaded &&
            (state_.locale_texts.lang_code == meta.mals_code || state_.locale_texts.lang_code == meta.mals_alt)) {
            return;
        }
        const auto reader = MakeRomfsReader(h);
        if (!totk_msbt::LoadMalsLocale(reader, meta.mals_code, state_.locale_texts)) {
            totk_msbt::LoadMalsLocale(reader, meta.mals_alt, state_.locale_texts);
        }
    }

    std::string LocalizedItemName(const std::string& actor, const totk_data::ItemInfo* info) const {
        if (state_.locale_texts.loaded) {
            if (auto it = state_.locale_texts.item_names.find(actor); it != state_.locale_texts.item_names.end() && !it->second.empty()) {
                return it->second;
            }
            if (const auto pos = actor.find("Get_"); pos != std::string::npos) {
                std::string stripped = actor;
                stripped.erase(pos, 3);
                if (auto it = state_.locale_texts.item_names.find(stripped); it != state_.locale_texts.item_names.end() && !it->second.empty()) {
                    return it->second;
                }
            }
        }
        return GetFriendlyActorNameFr(actor, info);
    }

    std::string LocalizedItemDesc(const std::string& actor, const totk_data::ItemInfo* info) const {
        if (state_.locale_texts.loaded) {
            if (auto it = state_.locale_texts.item_descs.find(actor); it != state_.locale_texts.item_descs.end() && !it->second.empty()) {
                return it->second;
            }
        }
        return (info && info->desc_fr[0]) ? info->desc_fr : "";
    }

    const char* LocalizedPbName(const char* actor, const char* fallback) const {
        if (state_.locale_texts.loaded && actor) {
            if (auto it = state_.locale_texts.pb_names.find(actor); it != state_.locale_texts.pb_names.end() && !it->second.empty()) {
                return it->second.c_str();
            }
        }
        return (fallback && fallback[0]) ? fallback : (actor ? actor : "");
    }

    const char* LocalizedQuestName(const char* qid, const char* fallback) const {
        if (state_.locale_texts.loaded && qid) {
            if (auto it = state_.locale_texts.quest_names.find(qid); it != state_.locale_texts.quest_names.end() && !it->second.empty()) {
                return it->second.c_str();
            }
        }
        return (fallback && fallback[0]) ? fallback : (qid ? qid : "");
    }

    const char* LocalizedQuestDesc(const char* qid, const char* fallback) const {
        if (state_.locale_texts.loaded && qid) {
            if (auto it = state_.locale_texts.quest_descs.find(qid); it != state_.locale_texts.quest_descs.end() && !it->second.empty()) {
                return it->second.c_str();
            }
        }
        return (fallback && fallback[0]) ? fallback : "";
    }

    const char* LocalizedBuffLabel(const char* bonus_key, const char* fallback = nullptr) const {
        if (state_.locale_texts.loaded && bonus_key && bonus_key[0]) {
            const auto lookup = [&](const char* k) -> const char* {
                if (auto it = state_.locale_texts.buff_names.find(k); it != state_.locale_texts.buff_names.end() && !it->second.empty()) {
                    return it->second.c_str();
                }
                if (auto it = state_.locale_texts.cook_effect_names.find(k); it != state_.locale_texts.cook_effect_names.end() && !it->second.empty()) {
                    return it->second.c_str();
                }
                return nullptr;
            };
            if (const char* v = lookup(bonus_key)) return v;
            if (std::strcmp(bonus_key, "AttackUpDark") == 0 || std::strcmp(bonus_key, "AttackUpBone") == 0 ||
                std::strncmp(bonus_key, "Mask", 4) == 0) {
                if (const char* v = lookup("StalDisguise")) return v;
            } else if (std::strcmp(bonus_key, "NightGlow") == 0) {
                if (const char* v = lookup("LightEmission")) return v;
            } else if (std::strcmp(bonus_key, "EnableUseSwordBeam") == 0) {
                if (const char* v = lookup("SwordBeamUp")) return v;
            } else if (std::strcmp(bonus_key, "ClimbSpeedUpOnlyHorizontaly") == 0) {
                if (const char* v = lookup("ClimbSpeedUp")) return v;
            } else if (std::strcmp(bonus_key, "LifeRecover") == 0) {
                return Tr("Soin", "Heal", "Heilung", "Curación", "Cura", "Herstel");
            }
        }
        if (fallback && fallback[0]) return fallback;
        return (bonus_key && bonus_key[0]) ? bonus_key : "";
    }

    const char* LocalizedCookEffLabel(uint8_t id) const {
        static constexpr std::array<const char*, 21> kEffKeys = {{
            "", "LifeRecover", "LifeMaxUp", "LifeRepair", "MiasmaGuard",
            "StaminaRecover", "ExStaminaMaxUp", "ResistCold", "ResistHot",
            "ResistElectric", "ResistBurn", "AllSpeed", "AttackUp",
            "DefenseUp", "QuietnessUp", "NotSlippy", "SwimSpeedUp",
            "LightEmission", "ChargePowerUpCold", "ChargePowerUpHot",
            "ChargePowerUpThunderstorm"
        }};
        if (id >= kEffKeys.size()) id = 0;
        const char* fb = totk_recipes::effect_label_fr(id);
        return (id == 0) ? Tr("Aucun", "None", "Keine", "Ninguno", "Nessuno", "Geen")
                         : LocalizedBuffLabel(kEffKeys[id], fb);
    }

    const char* GetArmorBonusLabel(const std::string& actor, const totk_data::ItemInfo* info) const {
        const std::string n = ToLowerAsciiOrUtf8(info ? info->name_fr : "");
        const std::string d = ToLowerAsciiOrUtf8(info ? info->desc_fr : "");
        if (n.find("furtif") != std::string::npos || n.find("yiga") != std::string::npos || d.find("discrétion") != std::string::npos)
            return LocalizedBuffLabel("QuietnessUp", Tr("Discrétion +", "Stealth Up", "Schleichtempo +", "Sigilo +", "Furtività +", "Sluipen +"));
        if (n.find("duveteu") != std::string::npos || n.find("chausses doubl") != std::string::npos || n.find("rubis") != std::string::npos || d.find("résister au froid") != std::string::npos)
            return LocalizedBuffLabel("ResistCold", Tr("Froid +", "Cold Guard", "Kälteschutz", "Frío +", "Antigelo", "Koudewerend"));
        if (n.find("sablons") != std::string::npos || n.find("saphir") != std::string::npos || d.find("chaleur") != std::string::npos)
            return LocalizedBuffLabel("ResistHot", Tr("Chaleur +", "Heat Guard", "Hitzeschutz", "Calor +", "Anticaldo", "Hittewerend"));
        if (n.find("pierre") != std::string::npos || n.find("ignifug") != std::string::npos || d.find("flammes") != std::string::npos || d.find("brûlure") != std::string::npos)
            return LocalizedBuffLabel("ResistBurn", Tr("Anti-feu", "Flame Guard", "Brandschutz", "Ignífugo", "Antifuoco", "Vuurwerend"));
        if (n.find("isolant") != std::string::npos || n.find("topaze") != std::string::npos || n.find("tonnerre") != std::string::npos || d.find("électricité") != std::string::npos || d.find("foudre") != std::string::npos)
            return LocalizedBuffLabel("ResistElectric", Tr("Anti-foudre", "Shock Guard", "Elektroschutz", "Antieléctrico", "Antielettricità", "Schokwerend"));
        if (n.find("zora") != std::string::npos || n.find("opale") != std::string::npos || d.find("nager plus vite") != std::string::npos)
            return LocalizedBuffLabel("SwimSpeedUp", Tr("Nage +", "Swim Speed +", "Schwimmtempo +", "Nado +", "Nuoto +", "Zwemsnelheid +"));
        if (n.find("escalade") != std::string::npos || d.find("escalade") != std::string::npos)
            return LocalizedBuffLabel("ClimbSpeedUp", Tr("Escalade +", "Climb Speed +", "Klettertempo +", "Escalada +", "Scalata +", "Klimmen +"));
        if (n.find("barbare") != std::string::npos || n.find("dieu démon") != std::string::npos || n.find("spectral") != std::string::npos || d.find("puissance d'attaque") != std::string::npos)
            return LocalizedBuffLabel("AttackUp", Tr("Attaque +", "Attack Up", "Angriff +", "Ataque +", "Attacco +", "Aanval +"));
        if (n.find("batracien") != std::string::npos || d.find("glisser") != std::string::npos)
            return LocalizedBuffLabel("NotSlippy", Tr("Anti-glisse", "Slip Proof", "Rutschfest", "Antidesliz.", "Antiscivolo", "Antislip"));
        if (n.find("chute libre") != std::string::npos || d.find("chute libre") != std::string::npos)
            return LocalizedBuffLabel("DivingMobilityUp", Tr("Glisse +", "Glide +", "Gleitfähigkeit +", "Planeo +", "Planata +", "Zweven +"));
        if (n.find("mineur") != std::string::npos || d.find("illumin") != std::string::npos)
            return LocalizedBuffLabel("LightEmission", Tr("Lumière", "Glow", "Leuchten", "Luz", "Luce", "Licht"));
        if (n.find("profondeurs") != std::string::npos || d.find("miasmes") != std::string::npos)
            return LocalizedBuffLabel("MiasmaGuard", Tr("Anti-miasmes", "Gloom Resist", "Miasmaschutz", "Anti-aura", "Antimiasma", "Miasmawerend"));
        if (n.find("soneau") != std::string::npos || d.find("batterie") != std::string::npos || d.find("énergie soneau") != std::string::npos)
            return LocalizedBuffLabel("DecreaseZonauEnergy", Tr("Batterie +", "Energy Saver", "Batterie +", "Batería +", "Batteria +", "Batterij +"));
        if (n.find("nox") != std::string::npos)
            return Tr("Os / Lumière", "Bone / Glow", "Knochen / Licht", "Hueso / Luz", "Ossa / Luce", "Bot / Licht");
        if (n.find("soldat") != std::string::npos || n.find("prodige") != std::string::npos || n.find("chevalier") != std::string::npos)
            return LocalizedBuffLabel("DefenseUp", Tr("Défense +", "Defense Up", "Abwehr +", "Defensa +", "Difesa +", "Verdediging +"));
        if (n.find("ténèbres") != std::string::npos)
            return LocalizedBuffLabel("NightMoveSpeedUp", Tr("Vitesse nuit", "Night Speed +", "Nachttempo +", "Vel. nocturna", "Vel. notte", "Nachtsnelheid"));
        if (n.find("sables") != std::string::npos || n.find("neiges") != std::string::npos)
            return LocalizedBuffLabel("SandMoveUp", Tr("Vitesse sable/neige", "Sand/Snow Speed", "Sand/Schneetempo", "Vel. arena/nieve", "Vel. sabbia/neve", "Zand/Sneeuw +"));
        if (n.find("korogu") != std::string::npos)
            return Tr("Détect. Korogu", "Korok Detect", "Krog-Sensor", "Sensor Kolog", "Sensore Korogu", "Korok-detectie");
        if (actor.find("Armor_001_") != std::string::npos || actor.find("Armor_002_") != std::string::npos ||
            actor.find("Armor_003_") != std::string::npos || actor.find("Armor_004_") != std::string::npos ||
            actor.find("Armor_015_") != std::string::npos)
            return Tr("Classique", "Classic", "Klassisch", "Clásico", "Classico", "Klassiek");
        return Tr("Standard", "Standard", "Standard", "Estándar", "Standard", "Standaard");
    }

    const char* LocalizedBossLabel(const char* actor, const char* fallback = nullptr) const {
        if (state_.locale_texts.loaded && actor && actor[0]) {
            if (auto it = state_.locale_texts.item_names.find(actor); it != state_.locale_texts.item_names.end() && !it->second.empty()) {
                return it->second.c_str();
            }
            if (auto it = state_.locale_texts.pb_names.find(actor); it != state_.locale_texts.pb_names.end() && !it->second.empty()) {
                return it->second.c_str();
            }
        }
        return (fallback && fallback[0]) ? fallback : (actor ? actor : "");
    }

    const char* LocalizedBossKind(int kind, const totk_i18n::UiStrings& ui) const {
        static constexpr std::array<const char*, 7> kKindActors = {{
            "Enemy_Golem_Junior",            // BOSS_TALUS
            "Enemy_Giant_Junior",            // BOSS_HINOX
            "Enemy_Sandworm",                // BOSS_MOLDUGA
            "Enemy_Mogurudo_Junior",         // BOSS_FROX
            "Enemy_Zonau_BlockMaster_Junior",// BOSS_FLUX
            "Enemy_Drake_Fire",              // BOSS_GLEEOK
            "Enemy_PhantomGanon",            // BOSS_PHANTOM
        }};
        const int k = std::clamp(kind, 0, 6);
        const char* fb = ui.map_boss_short_names[k];
        if (state_.locale_texts.loaded) {
            return LocalizedBossLabel(kKindActors[static_cast<size_t>(k)], fb);
        }
        return fb;
    }

    const char* LocalizedRegionKey(const char* loc_key, const char* fallback) const {
        if (state_.locale_texts.loaded && loc_key && loc_key[0]) {
            if (auto it = state_.locale_texts.marker_names.find(loc_key); it != state_.locale_texts.marker_names.end() && !it->second.empty()) {
                return it->second.c_str();
            }
        }
        return fallback ? fallback : "";
    }

    bool ShouldShowQuest(const totk_data::QuestInfo& q) const {
        if (!q.id || q.id[0] == '\0') return false;
        if (state_.locale_texts.loaded) {
            return LocalizedQuestDesc(q.id, q.desc_fr)[0] != '\0';
        }
        return true;
    }

    const char* GetMarkerKindLabel(uint8_t kind) const {
        switch (kind) {
            case totk_data::KIND_SHRINE:    return Tr("Sanctuaire de lumière", "Shrine of Light", "Schrein des Lichts", "Santuario de la luz", "Sacrario della luce", "Tempel van het licht");
            case totk_data::KIND_LIGHTROOT: return Tr("Racine des Profondeurs", "Lightroot", "Wurzel", "Raíz", "Radice", "Lichtwortel");
            case totk_data::KIND_TOWER:     return Tr("Tour de reconnaissance", "Skyview Tower", "Kartografierturm", "Atalaya", "Torre topografica", "Uitkijktoren");
            case totk_data::KIND_TEAR:      return Tr("Larme du dragon (Géoglyphe)", "Dragon's Tear (Geoglyph)", "Drachenträne (Geoglyphe)", "Lágrima de dragón", "Lacrima di drago", "Drakentraan (Geoglief)");
            case totk_data::KIND_DUNGEON:   return Tr("Temple / Donjon majeur", "Temple / Main Dungeon", "Tempel / Hauptdungeon", "Templo / Mazmorra", "Tempio / Dungeon", "Tempel / Hoofdkerker");
            case totk_data::KIND_CITY:      return Tr("Village / Cité d'Hyrule", "Town / Settlement", "Dorf / Siedlung", "Poblado / Ciudad", "Villaggio / Città", "Dorp / Stad");
            case totk_data::KIND_STABLE:    return Tr("Relais d'Hyrule", "Stable", "Stall", "Posta", "Stallaggio", "Stal");
            case totk_data::KIND_CAVE:      return Tr("Entrée de grotte", "Cave Entrance", "Höhleneingang", "Entrada de cueva", "Ingresso grotta", "Grotingang");
            case totk_data::KIND_KOROK:     return Tr("Noix Korogu", "Korok Seed", "Krog-Samen", "Semilla de kolog", "Seme Korogu", "Korok-zaadje");
            case KIND_BOSS_MARKER:          return Tr("Boss majeur", "Field Boss", "Oberwelt-Boss", "Jefe de zona", "Boss di zona", "Eindbaas");
            default:                        return Tr("Point d'intérêt", "Point of Interest", "Ort von Interesse", "Punto de interés", "Punto d'interesse", "Bezienswaardigheid");
        }
    }

    const char* LocalizedMarkerName(const char* id, uint8_t kind) const {
        if (state_.locale_texts.loaded && id && id[0]) {
            if (auto it = state_.locale_texts.marker_names.find(id); it != state_.locale_texts.marker_names.end() && !it->second.empty()) {
                return it->second.c_str();
            }
        }
        return GetMarkerKindLabel(kind);
    }

    const char* LocalizedMarkerSub(const char* id, uint8_t kind) const {
        if (state_.locale_texts.loaded && id && id[0]) {
            if (auto it = state_.locale_texts.marker_subs.find(id); it != state_.locale_texts.marker_subs.end() && !it->second.empty()) {
                return it->second.c_str();
            }
        }
        return GetMarkerKindLabel(kind);
    }

    void PublishUiStrings(const EdenDsmodHostApi& h) {
        // Note: Eden Duo clears module_snapshot->texts on every tick, so UI strings must be
        // published every tick rather than cached across ticks.
        state_.last_published_lang = state_.ui_lang;
        const auto& ui = totk_i18n::GetUiStrings(state_.ui_lang);
        const int li = std::clamp(state_.ui_lang, 0, totk_i18n::LANG_COUNT - 1);
        h.publish_text(h.userdata, "totk.ui.lang_btn", totk_i18n::kLangs[static_cast<size_t>(li)].btn_label);
        h.publish_text(h.userdata, "totk.ui.nav.ready", ui.nav_ready);
        h.publish_text(h.userdata, "totk.ui.nav.map", ui.nav_map);
        h.publish_text(h.userdata, "totk.ui.nav.inv", ui.nav_inv);
        h.publish_text(h.userdata, "totk.ui.nav.comp", ui.nav_comp);
        h.publish_text(h.userdata, "totk.ui.nav.quests", ui.nav_quests);
        h.publish_text(h.userdata, "totk.ui.ready.sensor", ui.ready_sensor);
        h.publish_text(h.userdata, "totk.ui.ready.map", ui.ready_map);
        h.publish_text(h.userdata, "totk.ui.ready.abilities", ui.ready_abilities);
        h.publish_text(h.userdata, "totk.ui.ready.sages", ui.ready_sages);
        h.publish_text(h.userdata, "totk.ui.ready.sages_sub", ui.ready_sages_sub);
        h.publish_text(h.userdata, "totk.ui.ready.equip_title", ui.ready_equip_title);
        h.publish_text(h.userdata, "totk.ui.ready.weapon", ui.ready_weapon);
        h.publish_text(h.userdata, "totk.ui.ready.bow", ui.ready_bow);
        h.publish_text(h.userdata, "totk.ui.ready.shield", ui.ready_shield);
        h.publish_text(h.userdata, "totk.ui.map.layers", ui.map_layers);
        h.publish_text(h.userdata, "totk.ui.map.sky", ui.map_sky);
        h.publish_text(h.userdata, "totk.ui.map.surface", ui.map_surface);
        h.publish_text(h.userdata, "totk.ui.map.depths", ui.map_depths);
        h.publish_text(h.userdata, "totk.ui.map.filters_btn", ui.map_filters_btn);
        h.publish_text(h.userdata, "totk.ui.map.todo", ui.map_todo);
        h.publish_text(h.userdata, "totk.ui.map.bosses", ui.map_bosses);
        h.publish_text(h.userdata, "totk.ui.map.sel_point", ui.map_sel_point);
        h.publish_text(h.userdata, "totk.ui.map.teleport", ui.map_teleport);
        h.publish_text(h.userdata, "totk.ui.map.center_link", ui.map_center_link);
        h.publish_text(h.userdata, "totk.ui.map.clear", ui.map_clear);
        for (int i = 0; i < 7; ++i) {
            char k[32]; std::snprintf(k, sizeof(k), "totk.ui.inv.tab.%d", i);
            h.publish_text(h.userdata, k, ui.inv_tabs[i]);
        }
        for (int i = 0; i < 3; ++i) {
            char k[32]; std::snprintf(k, sizeof(k), "totk.ui.inv.gsort.%d", i);
            h.publish_text(h.userdata, k, ui.inv_gear_sorts[i]);
            std::snprintf(k, sizeof(k), "totk.ui.inv.asort.%d", i);
            h.publish_text(h.userdata, k, ui.inv_armor_sorts[i]);
        }
        static constexpr int kMatOrder[6] = {0, 5, 1, 2, 3, 4};
        for (int i = 0; i < 6; ++i) {
            char k[32];
            std::snprintf(k, sizeof(k), "totk.ui.inv.mfilter.%d", kMatOrder[i]);
            h.publish_text(h.userdata, k, ui.inv_mat_filters[i]);
            std::snprintf(k, sizeof(k), "totk.ui.inv.ffilter.%d", kMatOrder[i]);
            h.publish_text(h.userdata, k, ui.inv_food_filters[i]);
        }
        static constexpr int kZonOrder[5] = {0, 4, 1, 2, 3};
        for (int i = 0; i < 5; ++i) {
            char k[32];
            std::snprintf(k, sizeof(k), "totk.ui.inv.zfilter.%d", kZonOrder[i]);
            h.publish_text(h.userdata, k, ui.inv_zonai_filters[i]);
        }
        h.publish_text(h.userdata, "totk.ui.inv.grimoire", ui.inv_grimoire);
        h.publish_text(h.userdata, "totk.ui.inv.sets", ui.inv_sets);
        h.publish_text(h.userdata, "totk.ui.inv.close", ui.inv_close);
        h.publish_text(h.userdata, "totk.ui.inv.equipped", ui.inv_equipped);
        h.publish_text(h.userdata, "totk.ui.inv.hold", ui.inv_hold);
        h.publish_text(h.userdata, "totk.ui.inv.put_away", ui.inv_put_away);
        h.publish_text(h.userdata, "totk.ui.inv.fuse", ui.inv_fuse);
        h.publish_text(h.userdata, "totk.ui.inv.arrow", ui.inv_arrow);
        h.publish_text(h.userdata, "totk.ui.inv.sensor", ui.inv_sensor);
        h.publish_text(h.userdata, "totk.ui.inv.zonai_extract", ui.inv_zonai_extract);
        h.publish_text(h.userdata, "totk.ui.inv.zonai_fuse", ui.inv_zonai_fuse);
        for (int i = 0; i < 4; ++i) {
            char k[32]; std::snprintf(k, sizeof(k), "totk.ui.rec.filter.%d", i);
            h.publish_text(h.userdata, k, ui.rec_filters[i]);
        }
        for (int i = 0; i < 3; ++i) {
            char k[32]; std::snprintf(k, sizeof(k), "totk.ui.comp.filter.%d", i);
            h.publish_text(h.userdata, k, ui.comp_filters[i]);
        }
        h.publish_text(h.userdata, "totk.ui.comp.track", ui.comp_track);
        for (int i = 0; i < 4; ++i) {
            char k[32]; std::snprintf(k, sizeof(k), "totk.ui.quest.tab.%d", i);
            h.publish_text(h.userdata, k, ui.quest_tabs[i]);
            std::snprintf(k, sizeof(k), "totk.ui.quest.filter.%d", i);
            h.publish_text(h.userdata, k, ui.quest_filters[i]);
        }
        h.publish_text(h.userdata, "totk.ui.quest.done", ui.quest_done);
        h.publish_text(h.userdata, "totk.ui.quest.active", ui.quest_active);
        h.publish_text(h.userdata, "totk.ui.quest.ready", ui.quest_ready);
        h.publish_text(h.userdata, "totk.ui.quest.place_pin", ui.quest_place_pin);
        h.publish_text(h.userdata, "totk.ui.quest.open_map", ui.quest_open_map);
        h.publish_text(h.userdata, "totk.ui.quest.journal_hdr", ui.quest_journal_hdr);

        // Extended UI bindings
        h.publish_text(h.userdata, "totk.ui.ready.no_effect", ui.ready_no_effect);
        h.publish_text(h.userdata, "totk.ui.ready.endur", ui.ready_endur);
        h.publish_text(h.userdata, "totk.ui.ready.battery", ui.ready_battery);
        for (int i = 0; i < 6; ++i) {
            char k[32]; std::snprintf(k, sizeof(k), "totk.ui.ability.%d", i);
            h.publish_text(h.userdata, k, ui.abilities[i]);
        }
        h.publish_text(h.userdata, "totk.ui.map.regions_btn", ui.map_regions_btn);
        h.publish_text(h.userdata, "totk.ui.map.blood_moon_btn", ui.map_blood_moon_btn);
        h.publish_text(h.userdata, "totk.ui.map.filters_title", ui.map_filters_title);
        h.publish_text(h.userdata, "totk.ui.map.show_all", ui.map_show_all);
        h.publish_text(h.userdata, "totk.ui.map.hide_all", ui.map_hide_all);
        h.publish_text(h.userdata, "totk.ui.map.categories", ui.map_categories);
        h.publish_text(h.userdata, "totk.ui.map.boss_species", ui.map_boss_species);
        for (int i = 0; i < 6; ++i) {
            char k[32]; std::snprintf(k, sizeof(k), "totk.ui.map.cat.%d", i);
            h.publish_text(h.userdata, k, ui.map_cat_names[i]);
        }
        h.publish_text(h.userdata, "totk.ui.map.todo_mode_title", ui.map_todo_mode_title);
        h.publish_text(h.userdata, "totk.ui.map.todo_mode_sub", ui.map_todo_mode_sub);
        for (int i = 0; i < 7; ++i) {
            char k[32]; std::snprintf(k, sizeof(k), "totk.ui.map.boss_sp.%d", i);
            h.publish_text(h.userdata, k, LocalizedBossKind(i, ui));
        }
        for (int i = 0; i < 4; ++i) {
            char k[32]; std::snprintf(k, sizeof(k), "totk.ui.map.sensor_mode.%d", i);
            h.publish_text(h.userdata, k, ui.map_sensor_modes[i]);
        }
        for (int i = 0; i < 5; ++i) {
            char k[32]; std::snprintf(k, sizeof(k), "totk.ui.map.sensor_tab.%d", i);
            h.publish_text(h.userdata, k, ui.map_sensor_tabs[i]);
        }
        h.publish_text(h.userdata, "totk.ui.map.regions_title", ui.map_regions_title);
        h.publish_text(h.userdata, "totk.ui.map.btrk_title", ui.map_btrk_title);
        h.publish_text(h.userdata, "totk.ui.map.btrk_locate", ui.map_btrk_locate);

        for (int i = 0; i < 4; ++i) {
            char k[32]; std::snprintf(k, sizeof(k), "totk.ui.inv.wfilter.%d", i);
            h.publish_text(h.userdata, k, ui.inv_wpn_filters[i]);
        }
        h.publish_text(h.userdata, "totk.ui.inv.fsim_btn", ui.inv_fsim_btn);
        h.publish_text(h.userdata, "totk.ui.inv.fplan_btn", ui.inv_fplan_btn);
        h.publish_text(h.userdata, "totk.ui.inv.fplan_all", ui.inv_fplan_all);
        h.publish_text(h.userdata, "totk.ui.inv.fplan_eq", ui.inv_fplan_eq);
        h.publish_text(h.userdata, "totk.ui.inv.sets_quick", ui.inv_sets_quick);
        h.publish_text(h.userdata, "totk.ui.inv.sets_auto", ui.inv_sets_auto);
        h.publish_text(h.userdata, "totk.ui.inv.sets_equip", ui.inv_sets_equip);
        h.publish_text(h.userdata, "totk.ui.inv.sets_save", ui.inv_sets_save);
        h.publish_text(h.userdata, "totk.ui.inv.ok", ui.inv_ok);
    }

    const char* Tr(const char* fr, const char* en, const char* de,
                   const char* es, const char* it, const char* nl) const {
        const int l = state_.ui_lang;
        if (l == totk_i18n::LANG_FR) return fr;
        if (l == totk_i18n::LANG_DE) return de;
        if (l == totk_i18n::LANG_ES) return es;
        if (l == totk_i18n::LANG_IT) return it;
        if (l == totk_i18n::LANG_NL) return nl;
        return en;
    }

    void PublishBootState(const EdenDsmodHostApi& h) {
        h.publish_i64(h.userdata, "totk.boot.waiting", state_.in_world ? 0 : 1);
        h.publish_i64(h.userdata, "totk.boot.ready", state_.in_world ? 1 : 0);
        h.publish_i64(h.userdata, "totk.boot.ver_ok", (!state_.in_world && state_.version_ok) ? 1 : 0);
        h.publish_i64(h.userdata, "totk.boot.ver_bad", (!state_.in_world && !state_.version_ok) ? 1 : 0);

        const int l = state_.ui_lang;
        const bool is_en = (l == totk_i18n::LANG_EN || l >= totk_i18n::LANG_RU);
        const bool is_de = (l == totk_i18n::LANG_DE);
        const bool is_es = (l == totk_i18n::LANG_ES);
        const bool is_it = (l == totk_i18n::LANG_IT);
        const bool is_nl = (l == totk_i18n::LANG_NL);

        const char* title = "COMPAGNON PURAH PAD  ·  TOTK";
        if (is_en) title = "PURAH PAD COMPANION  ·  TOTK";
        else if (is_de) title = "PURAH-PAD BEGLEITER  ·  TOTK";
        else if (is_es) title = "COMPAÑERO TABLETA PRUNIA  ·  TOTK";
        else if (is_it) title = "COMPAGNO TAVOLETTA PRUNA  ·  TOTK";
        else if (is_nl) title = "PURAH-TABLET METGEZEL  ·  TOTK";
        h.publish_text(h.userdata, "totk.boot.title", title);

        char vbuf[160];
        const char* ver_pfx = "VERSION DU JEU";
        if (is_en) ver_pfx = "GAME VERSION";
        else if (is_de) ver_pfx = "SPIELVERSION";
        else if (is_es) ver_pfx = "VERSIÓN DEL JUEGO";
        else if (is_it) ver_pfx = "VERSIONE GIOCO";
        else if (is_nl) ver_pfx = "SPELVERSIE";
        std::snprintf(vbuf, sizeof(vbuf), "%s : %s   (BUILD %s)",
                      ver_pfx,
                      state_.game_version.c_str(),
                      state_.build_id.empty() ? "--------" : state_.build_id.c_str());
        h.publish_text(h.userdata, "totk.boot.ver_label", vbuf);

        const char* ver_status = "";
        const char* ver_sub = "";
        if (state_.version_ok) {
            ver_status = "[OK] VERSION COMPATIBLE AVEC LE COMPAGNON";
            ver_sub = "Versions supportées : 1.2.0 · 1.4.3";
            if (is_en) { ver_status = "[OK] GAME VERSION MATCHES COMPANION"; ver_sub = "Supported versions: 1.2.0 · 1.4.3"; }
            else if (is_de) { ver_status = "[OK] SPIELVERSION KOMPATIBEL"; ver_sub = "Unterstützte Versionen: 1.2.0 · 1.4.3"; }
            else if (is_es) { ver_status = "[OK] VERSIÓN COMPATIBLE CON EL COMPAÑERO"; ver_sub = "Versiones compatibles: 1.2.0 · 1.4.3"; }
            else if (is_it) { ver_status = "[OK] VERSIONE COMPATIBILE CON IL COMPAGNO"; ver_sub = "Versioni supportate: 1.2.0 · 1.4.3"; }
            else if (is_nl) { ver_status = "[OK] SPELVERSIE KOMT OVEREEN"; ver_sub = "Ondersteunde versies: 1.2.0 · 1.4.3"; }
        } else {
            ver_status = "[!] VERSION NON RECONNUE / INCOMPATIBLE";
            ver_sub = "Versions supportées : 1.2.0 · 1.4.3";
            if (is_en) { ver_status = "[!] UNSUPPORTED GAME VERSION"; ver_sub = "Supported: Tears of the Kingdom 1.2.0 or 1.4.3"; }
            else if (is_de) { ver_status = "[!] NICHT UNTERSTÜTZTE VERSION"; ver_sub = "Unterstützt: Tears of the Kingdom 1.2.0, 1.4.3"; }
            else if (is_es) { ver_status = "[!] VERSIÓN NO COMPATIBLE"; ver_sub = "Compatible con Tears of the Kingdom 1.2.0, 1.4.3"; }
            else if (is_it) { ver_status = "[!] VERSIONE NON SUPPORTATA"; ver_sub = "Supporta Tears of the Kingdom 1.2.0, 1.4.3"; }
            else if (is_nl) { ver_status = "[!] NIET ONDERSTEUNDE VERSIE"; ver_sub = "Ondersteunt Tears of the Kingdom 1.2.0, 1.4.3"; }
        }
        h.publish_text(h.userdata, "totk.boot.ver_status", ver_status);
        h.publish_text(h.userdata, "totk.boot.ver_sub", ver_sub);

        const char* wait_st = "EN ATTENTE DU CHARGEMENT DE LA PARTIE...";
        const char* wait_hi = "Lancez ou chargez votre sauvegarde en jeu.\nToutes les options du compagnon s'afficheront automatiquement une fois en jeu.";
        const char* mem_st = state_.gamedata_ready ? "Mémoire jeu : Connectée · En attente de la sauvegarde..." : "Mémoire jeu : Initialisation du moteur...";
        if (is_en) {
            wait_st = "WAITING FOR SAVE TO LOAD...";
            wait_hi = "Launch or load your save in-game.\nAll companion features will appear automatically once Link is in Hyrule.";
            mem_st = state_.gamedata_ready ? "Game memory: Connected · Waiting for save..." : "Game memory: Initializing...";
        } else if (is_de) {
            wait_st = "WARTE AUF SPIELSTAND...";
            wait_hi = "Lade deinen Spielstand im Spiel.\nAlle Funktionen erscheinen automatisch im Spiel.";
            mem_st = state_.gamedata_ready ? "Speicher: Verbunden · Warte auf Spielstand..." : "Speicher: Initialisierung...";
        } else if (is_es) {
            wait_st = "ESPERANDO CARGA DE PARTIDA...";
            wait_hi = "Carga tu partida en el juego.\nTodas las funciones aparecerán automáticamente al entrar en Hyrule.";
            mem_st = state_.gamedata_ready ? "Memoria: Conectada · Esperando partida..." : "Memoria: Inicializando...";
        } else if (is_it) {
            wait_st = "IN ATTESA DEL CARICAMENTO...";
            wait_hi = "Carica la tua partita nel gioco.\nTutte le funzioni appariranno automaticamente in gioco.";
            mem_st = state_.gamedata_ready ? "Memoria: Connessa · In attesa della partita..." : "Memoria: Inizializzazione...";
        } else if (is_nl) {
            wait_st = "WACHTEN OP LADEN VAN SPEL...";
            wait_hi = "Laad je spelstand.\nAlle functies verschijnen automatisch zodra je in het spel bent.";
            mem_st = state_.gamedata_ready ? "Geheugen: Verbonden · Wachten op spelstand..." : "Geheugen: Initialiseren...";
        }
        h.publish_text(h.userdata, "totk.boot.wait_status", wait_st);
        h.publish_text(h.userdata, "totk.boot.wait_hint", wait_hi);
        h.publish_text(h.userdata, "totk.boot.mem_status", mem_st);
    }

    void InitFallbackPouch() {
        // Keep pouch empty until real GameData RAM arrays are read.
    }

    static inline bool IsValidFuseActor(const std::string& s) {
        if (s.empty() || s == "None" || s == "Default" || s == "Invalid") {
            return false;
        }
        for (unsigned char c : s) {
            if (c < 33 || c > 126) {
                return false;
            }
        }
        if (FindItemInfo(s.c_str()) != nullptr) {
            return true;
        }
        static constexpr const char* kPrefixes[] = {
            "Item_", "SpObj_", "Weapon_", "Enemy_", "Obj_",
            "AsbObj_", "DgnObj_", "FldObj_", "TwnObj_", "SkyObj_",
            "MinusObj_", "Animal_", "Zonau_", "Barrel", "Pot",
            "Rock", "Stone", "Iron", "Ice", "Wood",
            "Kibako", "LikeLike", "Drake_", "DungeonBoss_", "BrokenSnow",
            "TimerBarrel", "BombFruit", "FireFruit", "IceFruit", "WaterFruit",
            "Electric", "LightFruit", "ConfusionFruit", "SmokeFruit", "BeeHome",
            "Cave_", "MiniGame_"
        };
        for (const char* p : kPrefixes) {
            if (s.rfind(p, 0) == 0) {
                return true;
            }
        }
        return false;
    }

    void PopulatePouchCategory(const EdenDsmodHostApi& h, u64 ds, int cat,
                               u32 name_hash, u32 name_alt, int name_schema_idx, const char* prefix,
                               u32 val_hash, u32 val_alt, int val_schema_idx,
                               u32 fuse_hash, u32 fuse_alt, int fuse_schema_idx,
                               const std::string& equipped_actor) {
        const u32 arr_max = (cat == 3 || cat == 4) ? 260U : 120U;
        std::vector<std::string> names;
        if (!totk_mem::ReadString64Array(h, ds, name_hash, name_alt, names, arr_max, name_schema_idx, prefix)) {
            state_.pouch[cat].clear();
            return;
        }
        std::vector<s32> vals;
        if (val_hash != 0 || val_schema_idx >= 0) {
            totk_mem::ReadIntArray(h, ds, val_hash, val_alt, vals, arr_max, val_schema_idx);
        }
        std::vector<std::string> fuses;
        if (fuse_hash != 0 || fuse_schema_idx >= 0) {
            totk_mem::ReadString64Array(h, ds, fuse_hash, fuse_alt, fuses, arr_max, fuse_schema_idx, nullptr);
        }
        std::vector<u32> bow_eff_types;
        std::vector<s32> bow_eff_vals;
        if (cat == 1) {
            totk_mem::ReadEnumArray(h, ds, totk_mem::kHashPouchBowEffType, bow_eff_types, 60);
            totk_mem::ReadIntArray(h, ds, totk_mem::kHashPouchBowEffVal, 0, bow_eff_vals, 60, -1);
        }
        std::vector<s32> food_recovers;
        std::vector<s32> food_eff_lvls;
        std::vector<s32> food_eff_times;
        std::vector<s32> food_sell_prices;
        std::vector<u32> food_eff_hashes;
        if (cat == 5) {
            totk_mem::ReadIntArray(h, ds, totk_mem::kHashPouchFoodRecover, 0, food_recovers, 120, 55);
            totk_mem::ReadIntArray(h, ds, totk_mem::kHashPouchFoodEffectLevel, 0, food_eff_lvls, 120, 53);
            totk_mem::ReadIntArray(h, ds, totk_mem::kHashPouchFoodEffectTime, 0, food_eff_times, 120, 54);
            if (!totk_mem::ReadIntArray(h, ds, totk_mem::kHashPouchFoodSellPrice, 0, food_sell_prices, 120, -1)) {
                totk_mem::ReadIntArray(h, ds, totk_mem::kHashPouchFoodPrice, 0, food_sell_prices, 120, -1);
            }
            totk_mem::ReadEnumArray(h, ds, totk_mem::kHashPouchFoodEffect, food_eff_hashes, 120);
        }

        std::vector<PouchEntry> entries;
        const size_t pflen = (prefix && prefix[0]) ? std::strlen(prefix) : 0;
        for (size_t i = 0; i < names.size(); ++i) {
            const std::string& actor = names[i];
            if (actor.empty() || actor == "None") {
                continue;
            }
            if (cat < 4 && pflen > 0 && std::strncmp(actor.c_str(), prefix, pflen) != 0) {
                continue;
            }
            const auto* info = FindItemInfo(actor.c_str());
            PouchEntry e;
            e.slot_idx = static_cast<s32>(i);
            e.actor = actor;
            e.name_fr = LocalizedItemName(actor, info);
            e.desc_fr = LocalizedItemDesc(actor, info);
            e.icon = GetItemIconPath(actor.c_str(), info, cat);
            e.value = (i < vals.size()) ? vals[i] : 1;
            if (cat >= 4 && e.value < 0) {
                continue;
            }
            if (cat <= 2 && e.value > 100) {
                e.value = e.value / 100;
            }
            if (i < fuses.size() && !fuses[i].empty() && IsValidFuseActor(fuses[i])) {
                e.fuse_actor = fuses[i];
                const auto* finfo = FindItemInfo(fuses[i].c_str());
                e.fuse_name = LocalizedItemName(fuses[i], finfo);
                e.fuse_power = totk_combat::GetAttachmentDamage(fuses[i].c_str());
            } else {
                e.fuse_actor.clear();
                e.fuse_name.clear();
                e.fuse_power = 0;
            }
            e.base_power = totk_combat::GetEquipBasePerformance(actor.c_str());
            if (cat == 1) {
                int bm = 1;
                if (actor == "Weapon_Bow_009" || actor == "Weapon_Bow_013" ||
                    actor == "Weapon_Bow_026" || actor == "Weapon_Bow_028" ||
                    actor == "Weapon_Bow_032") {
                    bm = 3;
                } else if (actor == "Weapon_Bow_040") {
                    bm = 2;
                }
                const u32 et = (i < bow_eff_types.size()) ? bow_eff_types[i] : 0U;
                const s32 ev = (i < bow_eff_vals.size()) ? bow_eff_vals[i] : 0;
                if (et == 0x934069cdU || (et == 0xbc79cc28U && ev >= 5)) {
                    bm = 5;
                } else if (et == 0xd865e40cU || (et == 0xbc79cc28U && ev >= 3)) {
                    bm = std::max(bm, 3);
                } else if (et == 0xbc79cc28U && ev == 2) {
                    bm = std::max(bm, 2);
                }
                e.bow_multi = static_cast<u8>(bm);
            }
            if (cat <= 2) {
                if (const auto* wt = totk_extra::FindWeaponTrait(actor.c_str())) {
                    if ((wt->traits & totk_extra::WT_FUSE_2X) && e.fuse_power > 0) {
                        e.fuse_power *= 2;
                    }
                    if ((wt->traits & totk_extra::WT_ZONAI) && wt->zonai_add > 0 && e.has_fuse) {
                        if (totk_extra::GetAttachSubFlags(e.fuse_actor.c_str()) & 1) {
                            e.fuse_power += wt->zonai_add;
                        }
                    }
                }
            }
            e.total_power = e.base_power + e.fuse_power;
            e.has_fuse = !e.fuse_actor.empty();
            if (e.has_fuse) {
                const auto* finfo = FindItemInfo(e.fuse_actor.c_str());
                e.fuse_icon = GetItemIconPath(e.fuse_actor.c_str(), finfo, 4);
            } else {
                e.fuse_icon = "";
            }
            s32 base_life = totk_combat::GetEquipBaseLife(actor.c_str());
            if (base_life <= 0) base_life = 30;
            e.max_life = base_life + (e.has_fuse ? 25 : 0);
            e.cur_life = (cat <= 2) ? e.value : 1;
            if (e.cur_life > e.max_life) e.max_life = e.cur_life;
            e.dur_pct = (e.max_life > 0) ? std::clamp<s32>((e.cur_life * 100) / e.max_life, 0, 100) : 100;
            e.is_breaking = (cat <= 2 && e.cur_life <= 3);
            e.recover = info ? info->recover : 0;
            if (cat == 5 && i < food_recovers.size() && food_recovers[i] > 0 && food_recovers[i] <= 240) {
                e.recover = food_recovers[i];
            }
            if (cat == 5 && i < food_sell_prices.size() && food_sell_prices[i] > 0 && food_sell_prices[i] < 100000) {
                e.price = food_sell_prices[i];
            } else {
                e.price = (cat == 5 && actor.rfind("Item_Cook_", 0) == 0) ? 0 : (info ? info->price : 0);
            }
            if (cat == 3) {
                if (const auto* am = totk_bonus::FindArmorMeta(actor.c_str())) {
                    e.defense = am->defense;
                    e.set_id = am->set_id;
                    e.armor_part = am->part;
                } else {
                    e.set_id = 9999;
                    e.armor_part = static_cast<u8>(GetArmorSlotKind(actor, info));
                }
                if (const auto* bmeta = totk_bonus::FindBonusByActor(actor.c_str())) {
                    e.has_bonus = true;
                    e.bonus_icon = std::string("module:totk:bonus/") + bmeta->key;
                    e.bonus_key = bmeta->key;
                    e.bonus_label = LocalizedBuffLabel(bmeta->key, bmeta->label_fr);
                }
            } else if (cat == 5) {
                const bool is_cooked = (actor.rfind("Item_Cook_", 0) == 0);
                const totk_bonus::BonusMeta* bmeta = nullptr;
                if (is_cooked && i < food_eff_hashes.size() && food_eff_hashes[i] != 0 &&
                    food_eff_hashes[i] != 0xb6efd429U && food_eff_hashes[i] != 0xb6eede09U) {
                    bmeta = totk_bonus::FindBonusByEnumHashOnly(food_eff_hashes[i]);
                    if (bmeta) e.eff_hash = food_eff_hashes[i];
                }
                if (is_cooked && i < food_eff_lvls.size() && food_eff_lvls[i] > 0 && food_eff_lvls[i] < 1000) {
                    e.eff_level = food_eff_lvls[i];
                }
                if (is_cooked && i < food_eff_times.size() && food_eff_times[i] > 0 && food_eff_times[i] < 100000) {
                    e.eff_time = food_eff_times[i];
                }
                if (!bmeta && is_cooked && e.recover >= 120 && e.eff_level > 0) {
                    bmeta = totk_bonus::FindBonusByKey("LifeMaxUp");
                    if (bmeta) e.eff_hash = totk_mem::MurmurHash3_32(bmeta->key);
                }
                if (!bmeta && is_cooked) {
                    bmeta = totk_bonus::FindBonusByActor(actor.c_str());
                    if (bmeta) e.eff_hash = totk_mem::MurmurHash3_32(bmeta->key);
                }
                if (bmeta) {
                    e.has_bonus = true;
                    e.bonus_icon = std::string("module:totk:bonus/") + bmeta->key;
                    e.bonus_key = bmeta->key;
                    e.bonus_label = LocalizedBuffLabel(bmeta->key, bmeta->label_fr);
                    if (actor == "Item_Cook_C_17") {
                        if (bmeta->elixir_suffix[0]) {
                            e.icon = std::string("module:totk:icon/Item_Cook_C_17_") + bmeta->elixir_suffix;
                        }
                        e.name_fr = LocalizedItemName(actor, info) + " · " + e.bonus_label;
                    }
                }
                e.has_heart_rec = (e.recover > 0);
            }
            e.equipped = (!equipped_actor.empty() && actor == equipped_actor);
            entries.push_back(std::move(e));
        }
        if (!entries.empty()) {
            state_.pouch[cat] = std::move(entries);
        }
    }

    void EquipPouchItem(const EdenDsmodHostApi& h, int tab, size_t item_idx) {
        if (tab < 0 || tab > 3) return;
        auto& items = state_.pouch[tab];
        if (item_idx >= items.size()) return;
        const auto& it = items[item_idx];
        if (it.actor.empty()) return;

        const s32 s32_idx = it.slot_idx;
        const u64 ds = totk_mem::FindDataStore(h, state_.cached_mgr_addr);

        if (tab == 0) {
            for (size_t k = 0; k < items.size(); ++k) items[k].equipped = (k == item_idx);
            state_.eq_weapon_actor = it.actor;
            state_.eq_weapon_name = it.name_fr;
            state_.eq_weapon_icon = it.icon;
            state_.eq_weapon_life = it.cur_life;
            state_.eq_weapon_fuse_actor = it.fuse_actor;
            state_.eq_weapon_fuse_icon = it.fuse_icon;
            state_.eq_weapon_max_life = it.max_life;
            state_.eq_weapon_dur_pct = it.dur_pct;
            state_.eq_weapon_is_breaking = it.is_breaking ? 1 : 0;
            state_.eq_weapon_power = it.total_power;
            if (ds >= 0x100000 && h.write_memory) {
                const u32 active_buf = static_cast<u32>(totk_mem::ResolveActiveEquipBuf(h));
                const bool queued = totk_mem::QueueIntArrayElement(h, ds, 0xb80e3dbbU, active_buf, s32_idx, 80);
                totk_mem::WriteIntArrayElement(h, ds, 0xb80e3dbbU, 0, active_buf, s32_idx, 80);
                totk_mem::WriteIntArrayElement(h, ds, 0xb80e3dbbU, 0, 1U - active_buf, s32_idx, 80);
                totk_mem::TriggerEquipmentRefresh(h, 0, 0, s32_idx, it.actor, it.fuse_actor, it.cur_life);
                state_.equip_seq_tab = 0;
                state_.equip_seq_step = 0;
                state_.equip_seq_tick = 0;
                TOTK_LOG("[TOTK_EQUIP] Weapon slot=%d buf=%u queued=%d actor=%s fuse=%s",
                         s32_idx, active_buf, queued ? 1 : 0, it.actor.c_str(), it.fuse_actor.c_str());
            }
        } else if (tab == 1) {
            for (size_t k = 0; k < items.size(); ++k) items[k].equipped = (k == item_idx);
            state_.eq_bow_actor = it.actor;
            state_.eq_bow_name = it.name_fr;
            state_.eq_bow_icon = it.icon;
            state_.eq_bow_life = it.cur_life;
            state_.eq_bow_max_life = it.max_life;
            state_.eq_bow_dur_pct = it.dur_pct;
            state_.eq_bow_is_breaking = it.is_breaking ? 1 : 0;
            state_.eq_bow_power = it.total_power;
            if (ds >= 0x100000 && h.write_memory) {
                const u32 active_buf = static_cast<u32>(totk_mem::ResolveActiveEquipBuf(h));
                const bool queued = totk_mem::QueueIntArrayElement(h, ds, 0x2cf18d2bU, active_buf, s32_idx, 51);
                totk_mem::WriteIntArrayElement(h, ds, 0x2cf18d2bU, 0, active_buf, s32_idx, 51);
                totk_mem::WriteIntArrayElement(h, ds, 0x2cf18d2bU, 0, 1U - active_buf, s32_idx, 51);
                totk_mem::TriggerEquipmentRefresh(h, 1, 0, s32_idx, it.actor, "", it.cur_life);
                state_.equip_seq_tab = 1;
                state_.equip_seq_step = 0;
                state_.equip_seq_tick = 0;
                TOTK_LOG("[TOTK_EQUIP] Bow slot=%d buf=%u queued=%d actor=%s",
                         s32_idx, active_buf, queued ? 1 : 0, it.actor.c_str());
            }
        } else if (tab == 2) {
            for (size_t k = 0; k < items.size(); ++k) items[k].equipped = (k == item_idx);
            state_.eq_shield_actor = it.actor;
            state_.eq_shield_name = it.name_fr;
            state_.eq_shield_icon = it.icon;
            state_.eq_shield_life = it.cur_life;
            state_.eq_shield_fuse_actor = it.fuse_actor;
            state_.eq_shield_fuse_icon = it.fuse_icon;
            state_.eq_shield_max_life = it.max_life;
            state_.eq_shield_dur_pct = it.dur_pct;
            state_.eq_shield_is_breaking = it.is_breaking ? 1 : 0;
            state_.eq_shield_guard = it.total_power;
            if (ds >= 0x100000 && h.write_memory) {
                const u32 active_buf = static_cast<u32>(totk_mem::ResolveActiveEquipBuf(h));
                const bool queued = totk_mem::QueueIntArrayElement(h, ds, 0x350ad90eU, active_buf, s32_idx, 68);
                totk_mem::WriteIntArrayElement(h, ds, 0x350ad90eU, 0, active_buf, s32_idx, 68);
                totk_mem::WriteIntArrayElement(h, ds, 0x350ad90eU, 0, 1U - active_buf, s32_idx, 68);
                totk_mem::TriggerEquipmentRefresh(h, 2, 0, s32_idx, it.actor, it.fuse_actor, it.cur_life);
                state_.equip_seq_tab = 2;
                state_.equip_seq_step = 0;
                state_.equip_seq_tick = 0;
                TOTK_LOG("[TOTK_EQUIP] Shield slot=%d buf=%u queued=%d actor=%s fuse=%s",
                         s32_idx, active_buf, queued ? 1 : 0, it.actor.c_str(), it.fuse_actor.c_str());
            }
        } else if (tab == 3) {
            const auto* info = FindItemInfo(it.actor.c_str());
            const int part = GetArmorSlotKind(it.actor, info);
            state_.eq_armor_actor[part] = it.actor;
            for (size_t k = 0; k < items.size(); ++k) {
                const auto* kinfo = FindItemInfo(items[k].actor.c_str());
                if (GetArmorSlotKind(items[k].actor, kinfo) == part) {
                    items[k].equipped = (k == item_idx);
                }
            }
            if (ds >= 0x100000 && h.write_memory) {
                // Head=44 (0xc88d0a1e), Upper=45 (0x632017b5), Lower=43 (0x94ce9bbf)
                static constexpr u32 kArmorIdxHashes[3] = {0xc88d0a1eU, 0x632017b5U, 0x94ce9bbfU};
                static constexpr int kArmorSchemas[3] = {44, 45, 43};
                const u32 active_buf = static_cast<u32>(totk_mem::ResolveActiveEquipBuf(h));
                const bool queued = totk_mem::QueueIntArrayElement(
                    h, ds, kArmorIdxHashes[part], active_buf, s32_idx, kArmorSchemas[part]);
                totk_mem::WriteIntArrayElement(h, ds, kArmorIdxHashes[part], 0, active_buf, s32_idx, kArmorSchemas[part]);
                totk_mem::WriteIntArrayElement(h, ds, kArmorIdxHashes[part], 0, 1U - active_buf, s32_idx, kArmorSchemas[part]);
                totk_mem::TriggerEquipmentRefresh(h, 3, part, s32_idx, it.actor, "", 1);
                state_.equip_seq_tab = 3;
                state_.equip_seq_step = 0;
                state_.equip_seq_tick = 0;
                TOTK_LOG("[TOTK_EQUIP] Armor part=%d slot=%d buf=%u queued=%d actor=%s",
                         part, s32_idx, active_buf, queued ? 1 : 0, it.actor.c_str());
            }
        }
    }

    struct PresetRecipeDef {
        const char* title;
        const char* effect_text;
        const char* req_text;
        const char* result_actor;
        const char* bonus_key;
        s32 result_recover;
        u32 eff_hash;
        s32 eff_lvl;
        s32 eff_time;
        const char* ing1_alts[3];
        s32 qty1;
        const char* ing2_prefix;
        s32 qty2;
    };

    static inline const PresetRecipeDef* GetPresetRecipes(size_t& out_count) {
        static constexpr PresetRecipeDef kRecipes[8] = {
            {"Plat / Remède Enduro",   "Restaure l'Endurance",          "1x Enduro / Insecte + Monstre", "Item_Cook_C_17", "StaminaRecover", 16, 0x909e0415U, 1, 0,   {"Item_Mushroom_N", "Animal_Insect_B", "Animal_Insect_A"}, 1, "Item_Enemy_", 1},
            {"Soin des Miasmes",       "Répare 3 à 6 Cœurs Brisés",     "2x Fleur radieuse + 1x Fruit",  "Item_Cook_A_07", "LifeRepair",     16, 0x3b672940U, 4, 0,   {"Item_PlantGet_U", nullptr, nullptr}, 2, "Item_Fruit_", 1},
            {"Velouté Cœurs Max",      "Soin Total + Cœurs Jaunes",     "1x Truffe / Radis Max + Pomme", "Item_Cook_F_04", "LifeMaxUp",     120, 0x26823a07U, 4, 0,   {"Item_Mushroom_N", "Item_Mushroom_F", "Item_PlantGet_B"}, 1, "Item_Fruit_A", 1},
            {"Plat Attaque Nv.3",      "Attaque + (Puissance x1.5)",    "3x Banane / Champi / Herbe lame","Item_Cook_B_01","AttackUp",       20, 0xd0d05995U, 3, 250, {"Item_Fruit_H", "Item_Mushroom_L", "Item_PlantGet_G"}, 3, nullptr, 0},
            {"Plat Défense Nv.3",      "Défense + (+24 Armure)",        "3x Citrouille / Champi / Herbe", "Item_Cook_A_01","DefenseUp",      20, 0x16ca8e87U, 3, 250, {"Item_Fruit_J", "Item_Mushroom_J", "Item_PlantGet_H"}, 3, nullptr, 0},
            {"Plat Vitesse Nv.3",      "Vitesse + (+30% Déplacement)",  "3x Lotus / Champi / Violette",   "Item_Cook_A_03","AllSpeed",       20, 0x059373f9U, 3, 240, {"Item_Fruit_E", "Item_Mushroom_D", "Item_PlantGet_M"}, 3, nullptr, 0},
            {"Piments Anti-Froid",     "Froid + (Protection 7m30)",     "3x Piment / Champi piment",     "Item_Cook_B_21", "ResistCold",     20, 0x9b6d98fbU, 2, 450, {"Item_Fruit_I", "Item_Mushroom_B", "Item_PlantGet_I"}, 3, nullptr, 0},
            {"Plat Furtivité Nv.3",    "Discrétion + (Silence total)",  "3x Princesse / Champi silencio", "Item_Cook_A_04","QuietnessUp",    20, 0x8d02581dU, 3, 360, {"Item_PlantGet_Q", "Item_Mushroom_H", "Item_PlantGet_J"}, 3, nullptr, 0},
        };
        out_count = 8;
        return kRecipes;
    }

    int FindMaterialForRecipe(const char* const alts[3], const char* prefix, s32 min_qty, s32* out_owned = nullptr, const char** out_icon_actor = nullptr) const {
        const auto& mats = state_.pouch[4];
        if (prefix && prefix[0]) {
            const size_t plen = std::strlen(prefix);
            int best_idx = -1;
            s32 best_qty = 0;
            for (size_t i = 0; i < mats.size(); ++i) {
                if (std::strncmp(mats[i].actor.c_str(), prefix, plen) == 0 && mats[i].value > best_qty) {
                    best_qty = mats[i].value;
                    best_idx = static_cast<int>(i);
                }
            }
            if (out_owned) *out_owned = best_qty;
            if (out_icon_actor) *out_icon_actor = (best_idx >= 0) ? mats[best_idx].actor.c_str() : "Item_Fruit_A";
            return (best_qty >= min_qty) ? best_idx : -1;
        }
        int best_idx = -1;
        s32 best_qty = 0;
        const char* best_actor = (alts && alts[0]) ? alts[0] : "Item_Fruit_A";
        for (int a = 0; a < 3 && alts[a]; ++a) {
            for (size_t i = 0; i < mats.size(); ++i) {
                if (mats[i].actor == alts[a] && mats[i].value > best_qty) {
                    best_qty = mats[i].value;
                    best_idx = static_cast<int>(i);
                    best_actor = mats[i].actor.c_str();
                }
            }
            if (best_qty >= min_qty) break;
        }
        if (out_owned) *out_owned = best_qty;
        if (out_icon_actor) *out_icon_actor = best_actor;
        return (best_qty >= min_qty) ? best_idx : -1;
    }

    void CookPresetRecipe(const EdenDsmodHostApi& h, int r_idx) {
        size_t rcount = 0;
        const auto* recs = GetPresetRecipes(rcount);
        if (r_idx < 0 || static_cast<size_t>(r_idx) >= rcount) return;
        const auto& rec = recs[r_idx];
        const int idx1 = FindMaterialForRecipe(rec.ing1_alts, nullptr, rec.qty1);
        const int idx2 = (rec.qty2 > 0) ? FindMaterialForRecipe(nullptr, rec.ing2_prefix, rec.qty2) : -2;
        if (idx1 < 0 || (rec.qty2 > 0 && idx2 < 0) || (idx1 == idx2 && state_.pouch[4][idx1].value < rec.qty1 + rec.qty2)) {
            state_.inv_feedback_text = std::string("Ingrédients manquants : ") + rec.req_text;
            state_.inv_feedback_ticks = 90;
            return;
        }

        const u64 ds = totk_mem::FindDataStore(h, state_.cached_mgr_addr);
        int target_slot = -1;
        if (ds >= 0x100000 && h.write_memory) {
            auto& m1 = state_.pouch[4][idx1];
            m1.value -= rec.qty1;
            totk_mem::WriteIntArrayElement(h, ds, totk_mem::kHashPouchMaterialStock, 0, static_cast<size_t>(m1.slot_idx), std::max<s32>(0, m1.value), 52);
            if (rec.qty2 > 0 && idx2 >= 0) {
                auto& m2 = state_.pouch[4][idx2];
                m2.value -= rec.qty2;
                totk_mem::WriteIntArrayElement(h, ds, totk_mem::kHashPouchMaterialStock, 0, static_cast<size_t>(m2.slot_idx), std::max<s32>(0, m2.value), 52);
            }
            // Find an empty slot in PouchFood (up to 60)
            std::vector<std::string> fnames;
            totk_mem::ReadString64Array(h, ds, totk_mem::kHashPouchFoodName, 0, fnames, 60, 14, nullptr);
            for (size_t s = 0; s < fnames.size(); ++s) {
                if (fnames[s].empty() || fnames[s] == "None") {
                    target_slot = static_cast<int>(s);
                    break;
                }
            }
            if (target_slot >= 0) {
                totk_mem::WriteString64ArrayElement(h, ds, totk_mem::kHashPouchFoodName, 0, static_cast<size_t>(target_slot), rec.result_actor, 14);
                totk_mem::WriteIntArrayElement(h, ds, totk_mem::kHashPouchFoodStock, 0, static_cast<size_t>(target_slot), 1, 57);
                totk_mem::WriteIntArrayElement(h, ds, totk_mem::kHashPouchFoodRecover, 0, static_cast<size_t>(target_slot), rec.result_recover, 55);
                totk_mem::WriteIntArrayElement(h, ds, totk_mem::kHashPouchFoodEffectLevel, 0, static_cast<size_t>(target_slot), rec.eff_lvl, 56);
                totk_mem::WriteIntArrayElement(h, ds, totk_mem::kHashPouchFoodEffectTime, 0, static_cast<size_t>(target_slot), rec.eff_time, 59);
            }
        }
        // Update UI entry immediately
        PouchEntry cooked;
        const auto* cinfo = FindItemInfo(rec.result_actor);
        cooked.actor = rec.result_actor;
        cooked.name_fr = LocalizedItemName(rec.result_actor, cinfo);
        cooked.desc_fr = LocalizedItemDesc(rec.result_actor, cinfo);
        cooked.icon = GetItemIconPath(rec.result_actor, cinfo, 5);
        cooked.value = 1;
        cooked.recover = rec.result_recover;
        cooked.eff_hash = rec.eff_hash;
        cooked.eff_level = rec.eff_lvl;
        cooked.eff_time = rec.eff_time;
        cooked.has_bonus = true;
        cooked.bonus_icon = std::string("module:totk:bonus/") + rec.bonus_key;
        cooked.bonus_key = rec.bonus_key;
        cooked.bonus_label = LocalizedBuffLabel(rec.bonus_key, rec.effect_text);
        cooked.slot_idx = target_slot;
        cooked.price = 0;
        state_.pouch[5].push_back(std::move(cooked));
        state_.inv_feedback_text = std::string(Tr("Cuisiné : ", "Cooked: ", "Gekocht: ", "Cocinado: ", "Cucinato: ", "Gekookt: ")) +
                                   LocalizedItemName(rec.result_actor, cinfo) + " (" + cooked.bonus_label + ") !";
        state_.inv_feedback_ticks = 110;
        state_.recipes_open = false;
    }

    bool FuseMatToEntry(const EdenDsmodHostApi& h, int src_tab, size_t item_idx, int target_tab, size_t target_idx) {
        if ((src_tab != 4 && src_tab != 6) || item_idx >= state_.pouch[src_tab].size()) return false;
        if ((target_tab != 0 && target_tab != 2) || target_idx >= state_.pouch[target_tab].size()) return false;
        auto& mat = state_.pouch[src_tab][item_idx];
        if (mat.actor.empty() || mat.value <= 0) return false;

        auto& target = state_.pouch[target_tab][target_idx];
        if (target.has_fuse || !target.fuse_actor.empty()) {
            state_.inv_feedback_text = std::string("Refusé : ") + target.name_fr + " déjà amalgamé !";
            state_.inv_feedback_ticks = 90;
            return false;
        }

        const std::string fuse_actor = ResolveFuseActorName(mat.actor);
        const auto* finfo = FindItemInfo(fuse_actor.c_str());
        const auto* minfo = FindItemInfo(mat.actor.c_str());

        target.fuse_actor = fuse_actor;
        target.has_fuse = true;
        target.fuse_name = LocalizedItemName(fuse_actor, finfo ? finfo : minfo);
        if (target.fuse_name == fuse_actor && !mat.name_fr.empty()) target.fuse_name = mat.name_fr;
        target.fuse_icon = GetItemIconPath(fuse_actor.c_str(), finfo ? finfo : minfo, 4);
        target.fuse_power = totk_combat::GetAttachmentDamage(fuse_actor.c_str());
        if (target.fuse_power <= 0) target.fuse_power = totk_combat::GetAttachmentDamage(mat.actor.c_str());
        target.total_power = target.base_power + target.fuse_power;

        mat.value = std::max<s32>(0, mat.value - 1);

        const u64 ds = totk_mem::FindDataStore(h, state_.cached_mgr_addr);
        if (ds >= 0x100000 && h.write_memory) {
            if (src_tab == 4) {
                totk_mem::WriteIntArrayElement(h, ds, totk_mem::kHashPouchMaterialStock, 0, static_cast<size_t>(mat.slot_idx), mat.value, 16);
            } else {
                totk_mem::WriteIntArrayElement(h, ds, totk_mem::kHashPouchZonaiStock, 0, static_cast<size_t>(mat.slot_idx), mat.value, 19);
            }
            if (target_tab == 0) {
                totk_mem::WriteString64ArrayElement(h, ds, totk_mem::kHashPouchWeaponFuse, totk_mem::kHashPouchWeaponFuseAlt, static_cast<size_t>(target.slot_idx), fuse_actor, 10);
                if (target.equipped) {
                    state_.eq_weapon_fuse_actor = fuse_actor;
                    state_.eq_weapon_fuse_icon = target.fuse_icon;
                    state_.eq_weapon_power = target.total_power;
                }
            } else {
                totk_mem::WriteString64ArrayElement(h, ds, totk_mem::kHashPouchShieldFuse, 0, static_cast<size_t>(target.slot_idx), fuse_actor, 13);
                if (target.equipped) {
                    state_.eq_shield_fuse_actor = fuse_actor;
                    state_.eq_shield_fuse_icon = target.fuse_icon;
                    state_.eq_shield_guard = target.total_power;
                }
            }
            if (target.equipped) {
                totk_mem::TriggerEquipmentRefresh(h, target_tab, 0, target.slot_idx, target.actor, fuse_actor, target.cur_life);
            }
        }
        state_.inv_feedback_text = std::string("Amalgamé : ") + target.name_fr + " + " + target.fuse_name;
        state_.inv_feedback_ticks = 90;
        return true;
    }

    void FuseToEquipped(const EdenDsmodHostApi& h, int target_tab, size_t item_idx) {
        const int src_tab = static_cast<int>(std::clamp<s64>(state_.inv_tab, 0, 6));
        if ((src_tab != 4 && src_tab != 6) || item_idx >= state_.pouch[src_tab].size()) return;

        auto& eq_list = state_.pouch[target_tab];
        size_t eq_idx = eq_list.size();
        for (size_t i = 0; i < eq_list.size(); ++i) {
            if (eq_list[i].equipped) {
                eq_idx = i;
                break;
            }
        }
        if (eq_idx >= eq_list.size() && !eq_list.empty()) eq_idx = 0;
        if (eq_idx >= eq_list.size()) {
            state_.inv_feedback_text = (target_tab == 0) ? "Aucune arme équipée !" : "Aucun bouclier équipé !";
            state_.inv_feedback_ticks = 90;
            return;
        }
        FuseMatToEntry(h, src_tab, item_idx, target_tab, eq_idx);
    }

    void FuseToMenuTarget(const EdenDsmodHostApi& h, size_t ui_target_idx) {
        if (ui_target_idx >= state_.fuse_targets.size()) return;
        const int src_tab = static_cast<int>(std::clamp<s64>(state_.inv_tab, 0, 6));
        const auto fidx = state_.GetFilteredInvIndices(src_tab);
        if (fidx.empty()) return;
        const size_t vis_sel = static_cast<size_t>(std::clamp<s64>(state_.inv_selected, 0, static_cast<s64>(fidx.size() - 1)));
        const auto& ref = state_.fuse_targets[ui_target_idx];
        if (FuseMatToEntry(h, src_tab, fidx[vis_sel], ref.target_tab, ref.target_idx)) {
            state_.fuse_menu_open = false;
        }
    }

    void EatSelectedFood(const EdenDsmodHostApi& h) {
        const auto fidx = state_.GetFilteredInvIndices(5);
        if (fidx.empty()) return;
        const size_t vis_sel = static_cast<size_t>(std::clamp<s64>(state_.inv_selected, 0,
            static_cast<s64>(fidx.size() - 1)));
        const size_t pouch_idx = fidx[vis_sel];
        auto& list = state_.pouch[5];
        if (pouch_idx >= list.size()) return;
        auto& item = list[pouch_idx];

        const bool is_elixir = (item.actor.rfind("Item_Cook_C_17", 0) == 0);
        const std::string item_name = item.name_fr;
        const s32 rec_q = item.recover;
        const s32 slot_idx = item.slot_idx;
        const u32 eff_hash = item.eff_hash;
        const s32 eff_lvl = item.eff_level;
        const s32 eff_time = item.eff_time;
        const auto* bmeta = (eff_hash != 0) ? totk_bonus::FindBonusByEnumHash(eff_hash) : nullptr;
        const bool is_max_up = (bmeta && std::strcmp(bmeta->key, "LifeMaxUp") == 0) ||
                               (rec_q >= 120 && eff_lvl > 0 && eff_hash == 0);
        const bool is_gloom_repair = (bmeta && std::strcmp(bmeta->key, "LifeRepair") == 0);

        const u64 ds = totk_mem::FindDataStore(h, state_.cached_mgr_addr);
        if (h.read_memory && h.write_memory) {
            s32 cur_q = static_cast<s32>(state_.hearts * 4);
            if (state_.life_val_addr >= 0x100000) ReadGuest(h, state_.life_val_addr, cur_q);
            const s32 max_q = static_cast<s32>(std::max<s64>(3, state_.max_hearts) * 4);
            s32 cur_extra_q = 0, cur_break_q = 0;
            if (ds >= 0x100000) {
                totk_mem::ReadInt(h, ds, totk_mem::kHashExtraLife, totk_mem::kHashExtraLifeAlt, cur_extra_q);
                totk_mem::ReadInt(h, ds, totk_mem::kHashBreakLife, totk_mem::kHashBreakLifeAlt, cur_break_q);
            }
            // TotK BreakLife stores gloom damage in quarter-hearts (0 = clean, >0 = broken) or cap; repair toward 0
            s32 new_break_q = -1;
            if (is_gloom_repair && cur_break_q > 0) {
                const s32 rep_q = std::max<s32>(4, (eff_lvl > 0) ? eff_lvl * 4 : std::max<s32>(rec_q, 12));
                new_break_q = std::max<s32>(0, cur_break_q - rep_q);
                state_.gloom_hearts = new_break_q / 4;
            }
            const s32 usable_max_q = std::max<s32>(4, max_q - ((new_break_q >= 0) ? new_break_q : std::max<s32>(0, cur_break_q)));
            s32 new_q = cur_q;
            if (is_max_up || rec_q >= 120) {
                new_q = usable_max_q;
            } else if (rec_q > 0) {
                new_q = std::min<s32>(usable_max_q, cur_q + rec_q);
            }
            s32 new_extra_q = -1;
            if (is_max_up) {
                const s32 yellow_q = std::clamp<s32>((eff_lvl > 0) ? eff_lvl * 4 : 16, 4, 80);
                new_extra_q = std::max<s32>(cur_extra_q, yellow_q);
                state_.extra_hearts = new_extra_q / 4;
            }
            const std::array<float, 3> xyz = {static_cast<float>(state_.pos_x), static_cast<float>(state_.pos_y), static_cast<float>(state_.pos_z)};
            u64 lc = 0;
            const bool wrote_life = totk_mem::UpdatePlayerGameLife(
                h, ds, xyz,
                (new_q != cur_q || rec_q > 0 || is_max_up) ? new_q : -1,
                new_extra_q, new_break_q, &lc);
            state_.hearts = std::clamp<s64>(new_q / 4, 0, state_.max_hearts);

            // Apply active food buff if timed buff (not LifeRecover / LifeMaxUp / LifeRepair / Stamina)
            if (bmeta && ds >= 0x100000 && !is_max_up && !is_gloom_repair &&
                std::strcmp(bmeta->key, "LifeRecover") != 0 &&
                std::strcmp(bmeta->key, "StaminaRecover") != 0 &&
                std::strcmp(bmeta->key, "ExStaminaMaxUp") != 0) {
                totk_mem::WriteEnum(h, ds, totk_mem::kHashBuffEffect, static_cast<s32>(eff_hash));
                totk_mem::WriteEnum(h, ds, totk_mem::kHashBuffEffectAlt, static_cast<s32>(eff_hash));
                if (eff_lvl > 0) totk_mem::QueueInt(h, ds, totk_mem::kHashBuffLevel, 0, eff_lvl);
                if (eff_time > 0) totk_mem::QueueInt(h, ds, totk_mem::kHashBuffTime, 0, eff_time);
            }

            TOTK_LOG("[TOTK_EAT] actor=%s slot=%d lc=0x%llx ok=%d life=%d->%d extra=%d->%d brk=%d->%d eff=0x%x lv=%d t=%d",
                     item.actor.c_str(), slot_idx, static_cast<unsigned long long>(lc), wrote_life ? 1 : 0,
                     cur_q, new_q, cur_extra_q, new_extra_q, cur_break_q, new_break_q, eff_hash, eff_lvl, eff_time);
        }

        if (item.value > 1) {
            item.value -= 1;
            if (ds >= 0x100000 && h.write_memory && slot_idx >= 0) {
                totk_mem::WriteIntArrayElement(h, ds, totk_mem::kHashPouchFoodStock, 0, static_cast<size_t>(slot_idx), item.value, 57);
            }
        } else {
            if (ds >= 0x100000 && h.write_memory && slot_idx >= 0) {
                totk_mem::WriteIntArrayElement(h, ds, totk_mem::kHashPouchFoodStock, 0, static_cast<size_t>(slot_idx), 0, 57);
                totk_mem::WriteString64ArrayElement(h, ds, totk_mem::kHashPouchFoodName, 0, static_cast<size_t>(slot_idx), "", 14);
                totk_mem::WriteIntArrayElement(h, ds, totk_mem::kHashPouchFoodRecover, 0, static_cast<size_t>(slot_idx), 0, 55);
            }
            list.erase(list.begin() + static_cast<std::ptrdiff_t>(pouch_idx));
            if (list.empty()) {
                state_.inv_selected = 0;
            } else if (state_.inv_selected >= static_cast<s64>(list.size())) {
                state_.inv_selected = static_cast<s64>(list.size() - 1);
            }
        }

        state_.inv_feedback_text = std::string(is_elixir ? "Bu : " : "Mangé : ") + item_name;
        state_.inv_feedback_ticks = 90;
    }

    void QueueArmorPiecesAndFeedback(const EdenDsmodHostApi& h, const std::array<int, 3>& best_idx, const char* set_label) {
        state_.armor_set_queue.clear();
        int found_cnt = 0;
        for (int p = 0; p < 3; ++p) {
            if (best_idx[p] >= 0) {
                state_.armor_set_queue.push_back(static_cast<size_t>(best_idx[p]));
                found_cnt++;
            }
        }
        if (state_.armor_set_queue.empty()) {
            state_.inv_feedback_text = "Aucune pièce disponible dans le sac";
            state_.inv_feedback_ticks = 90;
            return;
        }
        const size_t first = state_.armor_set_queue.front();
        state_.armor_set_queue.erase(state_.armor_set_queue.begin());
        EquipPouchItem(h, 3, first);
        state_.armor_set_cooldown = 4;
        char fbuf[96];
        if (found_cnt < 3) {
            std::snprintf(fbuf, sizeof(fbuf), "%s (%d/3 pièces — manquantes conservées)", set_label, found_cnt);
        } else {
            std::snprintf(fbuf, sizeof(fbuf), "%s (3/3) équipé !", set_label);
        }
        state_.inv_feedback_text = fbuf;
        state_.inv_feedback_ticks = 110;
    }

    static constexpr const char* kPrefsPaths[2] = {
        "/sdcard/Android/data/dev.igawa6.edenduo/files/totk_companion_prefs.cfg",
        "/data/data/dev.igawa6.edenduo/files/totk_companion_prefs.cfg",
    };

    void SavePrefs() const {
        std::FILE* fp = nullptr;
        for (const char* path : kPrefsPaths) {
            fp = std::fopen(path, "w");
            if (fp) break;
        }
        if (!fp) return;
        std::fprintf(fp, "filters=%lld,%lld,%lld,%lld,%lld,%lld,%lld\n",
                     static_cast<long long>(state_.filter_shrines),
                     static_cast<long long>(state_.filter_towers),
                     static_cast<long long>(state_.filter_tears),
                     static_cast<long long>(state_.filter_places),
                     static_cast<long long>(state_.filter_koroks),
                     static_cast<long long>(state_.filter_bosses),
                     static_cast<long long>(state_.filter_todo));
        std::fprintf(fp, "boss_kinds=%lld,%lld,%lld,%lld,%lld,%lld,%lld\n",
                     static_cast<long long>(state_.filter_boss_kind[0]),
                     static_cast<long long>(state_.filter_boss_kind[1]),
                     static_cast<long long>(state_.filter_boss_kind[2]),
                     static_cast<long long>(state_.filter_boss_kind[3]),
                     static_cast<long long>(state_.filter_boss_kind[4]),
                     static_cast<long long>(state_.filter_boss_kind[5]),
                     static_cast<long long>(state_.filter_boss_kind[6]));
        for (int cs = 0; cs < 3; ++cs) {
            std::fprintf(fp, "custom_set_%d=%s|%s|%s\n", cs,
                         state_.saved_armor_sets[cs][0].c_str(),
                         state_.saved_armor_sets[cs][1].c_str(),
                         state_.saved_armor_sets[cs][2].c_str());
        }
        for (int pk = 0; pk < 8; ++pk) {
            std::fprintf(fp, "preset_ov_%d=%s|%s|%s\n", pk,
                         state_.preset_overrides[pk][0].c_str(),
                         state_.preset_overrides[pk][1].c_str(),
                         state_.preset_overrides[pk][2].c_str());
        }
        std::fprintf(fp, "fav_recipes=");
        for (size_t i = 0; i < state_.fav_recipes.size() && i < 20; ++i) {
            if (i > 0) std::fprintf(fp, "|");
            std::fprintf(fp, "%s", state_.fav_recipes[i].c_str());
        }
        std::fprintf(fp, "\n");
        std::fprintf(fp, "fav_mats=");
        for (size_t i = 0; i < state_.fav_materials.size() && i < 40; ++i) {
            if (i > 0) std::fprintf(fp, "|");
            std::fprintf(fp, "%s", state_.fav_materials[i].c_str());
        }
        std::fprintf(fp, "\n");
        std::fprintf(fp, "fav_dishes=");
        for (size_t i = 0; i < state_.fav_dishes.size() && i < 20; ++i) {
            if (i > 0) std::fprintf(fp, "|");
            std::fprintf(fp, "%s", state_.fav_dishes[i].c_str());
        }
        std::fprintf(fp, "\n");
        for (size_t i = 0; i < state_.custom_recipes.size() && i < 12; ++i) {
            const auto& cr = state_.custom_recipes[i];
            std::fprintf(fp, "custom_rec=%s|", cr.name.c_str());
            for (size_t j = 0; j < cr.actors.size(); ++j) {
                if (j > 0) std::fprintf(fp, ",");
                std::fprintf(fp, "%s", cr.actors[j].c_str());
            }
            std::fprintf(fp, "\n");
        }
        std::fprintf(fp, "pins=");
        for (size_t i = 0; i < state_.custom_pins.size() && i < 8; ++i) {
            if (i > 0) std::fprintf(fp, ";");
            const auto& cp = state_.custom_pins[i];
            std::fprintf(fp, "%d,%d,%.1f,%.1f", cp.layer, cp.kind, cp.x, cp.y);
        }
        std::fprintf(fp, "\n");
        std::fprintf(fp, "mini_zoom=%lld\n", static_cast<long long>(state_.mini_zoom));
        const int li = std::clamp(state_.ui_lang, 0, totk_i18n::LANG_COUNT - 1);
        std::fprintf(fp, "lang=%s\n", state_.lang_manual ? totk_i18n::kLangs[static_cast<size_t>(li)].code : "AUTO");
        std::fclose(fp);
    }

    void LoadPrefs() {
        std::FILE* fp = nullptr;
        for (const char* path : kPrefsPaths) {
            fp = std::fopen(path, "r");
            if (fp) break;
        }
        if (!fp) return;
        char line[4096];
        auto parse_triple = [](const char* s, std::array<std::string, 3>& dst) {
            std::string cur;
            int idx = 0;
            for (const char* p = s; *p && *p != '\r' && *p != '\n'; ++p) {
                if (*p == '|') {
                    if (idx < 3) dst[idx] = cur;
                    cur.clear();
                    ++idx;
                } else {
                    cur.push_back(*p);
                }
            }
            if (idx < 3) dst[idx] = cur;
        };
        while (std::fgets(line, sizeof(line), fp)) {
            long long v0=0, v1=0, v2=0, v3=0, v4=0, v5=0, v6=0;
            if (std::sscanf(line, "filters=%lld,%lld,%lld,%lld,%lld,%lld,%lld", &v0, &v1, &v2, &v3, &v4, &v5, &v6) == 7) {
                state_.filter_shrines = v0 ? 1 : 0;
                state_.filter_towers  = v1 ? 1 : 0;
                state_.filter_tears   = v2 ? 1 : 0;
                state_.filter_places  = v3 ? 1 : 0;
                state_.filter_koroks  = std::clamp<s64>(v4, 0, 3);
                state_.filter_bosses  = v5 ? 1 : 0;
                state_.filter_todo    = v6 ? 1 : 0;
            } else if (std::sscanf(line, "boss_kinds=%lld,%lld,%lld,%lld,%lld,%lld,%lld", &v0, &v1, &v2, &v3, &v4, &v5, &v6) == 7) {
                state_.filter_boss_kind = {v0?1:0, v1?1:0, v2?1:0, v3?1:0, v4?1:0, v5?1:0, v6?1:0};
            } else if (std::strncmp(line, "custom_set_", 11) == 0 && line[11] >= '0' && line[11] <= '2' && line[12] == '=') {
                const int cs = line[11] - '0';
                parse_triple(line + 13, state_.saved_armor_sets[cs]);
            } else if (std::strncmp(line, "preset_ov_", 10) == 0 && line[10] >= '0' && line[10] <= '7' && line[11] == '=') {
                const int pk = line[10] - '0';
                parse_triple(line + 12, state_.preset_overrides[pk]);
            } else if (std::strncmp(line, "fav_recipes=", 12) == 0) {
                state_.fav_recipes.clear();
                std::string cur;
                for (const char* p = line + 12; *p && *p != '\r' && *p != '\n'; ++p) {
                    if (*p == '|') {
                        if (!cur.empty() && state_.fav_recipes.size() < 20) state_.fav_recipes.push_back(cur);
                        cur.clear();
                    } else {
                        cur.push_back(*p);
                    }
                }
                if (!cur.empty() && state_.fav_recipes.size() < 20) state_.fav_recipes.push_back(cur);
            } else if (std::strncmp(line, "fav_mats=", 9) == 0) {
                state_.fav_materials.clear();
                std::string cur;
                for (const char* p = line + 9; *p && *p != '\r' && *p != '\n'; ++p) {
                    if (*p == '|') {
                        if (!cur.empty() && state_.fav_materials.size() < 40) state_.fav_materials.push_back(cur);
                        cur.clear();
                    } else {
                        cur.push_back(*p);
                    }
                }
                if (!cur.empty() && state_.fav_materials.size() < 40) state_.fav_materials.push_back(cur);
            } else if (std::strncmp(line, "fav_dishes=", 11) == 0) {
                state_.fav_dishes.clear();
                std::string cur;
                for (const char* p = line + 11; *p && *p != '\r' && *p != '\n'; ++p) {
                    if (*p == '|') {
                        if (!cur.empty() && state_.fav_dishes.size() < 20) state_.fav_dishes.push_back(cur);
                        cur.clear();
                    } else {
                        cur.push_back(*p);
                    }
                }
                if (!cur.empty() && state_.fav_dishes.size() < 20) state_.fav_dishes.push_back(cur);
            } else if (std::strncmp(line, "custom_rec=", 11) == 0 && state_.custom_recipes.size() < 12) {
                const char* sep = std::strchr(line + 11, '|');
                if (sep) {
                    TotkState::CustomRecipe cr;
                    cr.name.assign(line + 11, static_cast<size_t>(sep - (line + 11)));
                    std::string cur;
                    for (const char* p = sep + 1; *p && *p != '\r' && *p != '\n'; ++p) {
                        if (*p == ',') {
                            if (!cur.empty() && cr.actors.size() < 5) cr.actors.push_back(cur);
                            cur.clear();
                        } else {
                            cur.push_back(*p);
                        }
                    }
                    if (!cur.empty() && cr.actors.size() < 5) cr.actors.push_back(cur);
                    if (!cr.actors.empty()) state_.custom_recipes.push_back(std::move(cr));
                }
            } else if (std::strncmp(line, "pins=", 5) == 0) {
                state_.custom_pins.clear();
                const char* p = line + 5;
                while (*p && *p != '\r' && *p != '\n' && state_.custom_pins.size() < 8) {
                    int ly = 0, kd = 0;
                    double px = 0.0, py = 0.0;
                    if (std::sscanf(p, "%d,%d,%lf,%lf", &ly, &kd, &px, &py) == 4) {
                        state_.custom_pins.push_back({px, py, std::clamp(ly, 0, 2), kd});
                    }
                    while (*p && *p != ';' && *p != '\r' && *p != '\n') ++p;
                    if (*p == ';') ++p;
                }
            } else if (std::strncmp(line, "lang=", 5) == 0) {
                std::string lc(line + 5);
                while (!lc.empty() && (lc.back() == '\r' || lc.back() == '\n' || lc.back() == ' ')) lc.pop_back();
                if (lc == "AUTO") {
                    state_.lang_manual = false;
                } else {
                    state_.lang_manual = true;
                    state_.ui_lang = totk_i18n::ParseLangCode(lc.c_str());
                }
                state_.last_published_lang = -1;
            } else if (std::sscanf(line, "mini_zoom=%lld", &v0) == 1) {
                state_.mini_zoom = std::clamp<s64>(v0, 0, 5);
            }
        }
        state_.saved_armor_set = state_.saved_armor_sets[0];
        std::fclose(fp);
    }

    struct PresetDef { const char* b1; const char* b2; const char* title; const char* bonus_icon; };
    static constexpr std::array<PresetDef, 8> kPresets = {{
        {"AttackUp", nullptr, "SET ATTAQUE", "module:totk:bonus/AttackUp"},
        {"QuietnessUp", nullptr, "SET FURTIF", "module:totk:bonus/QuietnessUp"},
        {"ResistCold", nullptr, "SET FROID", "module:totk:bonus/ResistCold"},
        {"ResistBurn", nullptr, "SET ANTI-FEU", "module:totk:bonus/ResistBurn"},
        {"ResistHot", nullptr, "SET CHALEUR", "module:totk:bonus/ResistHot"},
        {"SwimSpeedUp", nullptr, "SET NAGE (ZORA)", "module:totk:bonus/SwimSpeedUp"},
        {"DivingMobilityUp", "AllSpeed", "SET VOL (GLIDE)", "module:totk:bonus/AllSpeed"},
        {"ClimbSpeedUp", "ClimbSpeedUpOnlyHorizontaly", "SET GRIMPEUR", "module:totk:bonus/ClimbSpeedUp"},
    }};

    void ResolvePresetArmorIndices(int kind, std::array<int, 3>& best_idx, bool& has_override) const {
        best_idx = {-1, -1, -1};
        has_override = false;
        const int k = std::clamp(kind, 0, 7);
        const auto& armors = state_.pouch[3];
        if (armors.empty()) return;

        // 1. Check user manual overrides for this preset first
        for (int p = 0; p < 3; ++p) {
            const std::string& want = state_.preset_overrides[k][p];
            if (want.empty()) continue;
            has_override = true;
            for (size_t i = 0; i < armors.size(); ++i) {
                if (armors[i].actor == want) {
                    best_idx[p] = static_cast<int>(i);
                    break;
                }
            }
        }

        // 2. Prioritize coherent multi-piece armor sets (same set_id in 1..8999, e.g. 3/3 Set Piaf)
        //    so a standalone Divine Helm doesn't break the 3-piece Set Bonus!
        const auto& pr = kPresets[static_cast<size_t>(k)];
        struct SetCandidate {
            u16 set_id{0};
            std::array<int, 3> idx{-1, -1, -1};
            std::array<int, 3> def{-1, -1, -1};
        };
        std::vector<SetCandidate> cands;
        for (size_t i = 0; i < armors.size(); ++i) {
            const auto* info = FindItemInfo(armors[i].actor.c_str());
            const int part = GetArmorSlotKind(armors[i].actor, info);
            const char* bkey = armors[i].bonus_key.c_str();
            const bool match = (bkey[0] && ((std::strcmp(bkey, pr.b1) == 0) || (pr.b2 && std::strcmp(bkey, pr.b2) == 0)));
            if (!match) continue;
            const u16 sid = armors[i].set_id;
            if (sid > 0 && sid < 9000) {
                SetCandidate* sc = nullptr;
                for (auto& c : cands) if (c.set_id == sid) { sc = &c; break; }
                if (!sc) { cands.push_back(SetCandidate{sid}); sc = &cands.back(); }
                if (armors[i].defense > sc->def[part]) {
                    sc->def[part] = armors[i].defense;
                    sc->idx[part] = static_cast<int>(i);
                }
            }
        }
        int best_score = -1;
        const SetCandidate* best_sc = nullptr;
        for (const auto& c : cands) {
            int cnt = 0, dsum = 0;
            for (int p = 0; p < 3; ++p) {
                if (c.idx[p] >= 0) { ++cnt; dsum += c.def[p]; }
            }
            if (cnt >= 2) {
                const int score = cnt * 10000 + dsum;
                if (score > best_score) { best_score = score; best_sc = &c; }
            }
        }
        if (best_sc) {
            for (int p = 0; p < 3; ++p) {
                if (best_idx[p] < 0 && best_sc->idx[p] >= 0) {
                    best_idx[p] = best_sc->idx[p];
                }
            }
        }

        // 3. Fill any still-missing slot with the highest-defense standalone piece matching the bonus
        std::array<int, 3> fallback_def{-1, -1, -1};
        for (size_t i = 0; i < armors.size(); ++i) {
            const auto* info = FindItemInfo(armors[i].actor.c_str());
            const int part = GetArmorSlotKind(armors[i].actor, info);
            if (best_idx[part] >= 0 && fallback_def[part] < 0) continue;
            const char* bkey = armors[i].bonus_key.c_str();
            const bool match = (bkey[0] && ((std::strcmp(bkey, pr.b1) == 0) || (pr.b2 && std::strcmp(bkey, pr.b2) == 0)));
            if (match && armors[i].defense > fallback_def[part]) {
                best_idx[part] = static_cast<int>(i);
                fallback_def[part] = armors[i].defense;
            }
        }
    }

    void SaveCustomArmorSet(int slot) {
        if (slot < 0 || slot >= 3) return;
        const auto& armors = state_.pouch[3];
        for (int p = 0; p < 3; ++p) state_.saved_armor_sets[slot][p].clear();
        for (const auto& a : armors) {
            if (a.equipped) {
                const auto* info = FindItemInfo(a.actor.c_str());
                const int part = GetArmorSlotKind(a.actor, info);
                state_.saved_armor_sets[slot][part] = a.actor;
            }
        }
        if (slot == 0) state_.saved_armor_set = state_.saved_armor_sets[0];
        SavePrefs();
        char fbuf[64];
        std::snprintf(fbuf, sizeof(fbuf), "Set perso #%d mémorisé !", slot + 1);
        state_.inv_feedback_text = fbuf;
        state_.inv_feedback_ticks = 90;
    }

    void EquipCustomArmorSet(const EdenDsmodHostApi& h, int slot) {
        if (slot < 0 || slot >= 3) return;
        const auto& armors = state_.pouch[3];
        std::array<int, 3> best_idx{-1, -1, -1};
        for (int p = 0; p < 3; ++p) {
            const std::string& want = state_.saved_armor_sets[slot][p];
            if (want.empty()) continue;
            for (size_t i = 0; i < armors.size(); ++i) {
                if (armors[i].actor == want) {
                    best_idx[p] = static_cast<int>(i);
                    break;
                }
            }
        }
        if (best_idx[0] < 0 && best_idx[1] < 0 && best_idx[2] < 0) {
            char fbuf[80];
            std::snprintf(fbuf, sizeof(fbuf), "Set perso #%d vide (sauvez d'abord)", slot + 1);
            state_.inv_feedback_text = fbuf;
            state_.inv_feedback_ticks = 90;
            return;
        }
        char lbl[32];
        std::snprintf(lbl, sizeof(lbl), "Set perso #%d", slot + 1);
        QueueArmorPiecesAndFeedback(h, best_idx, lbl);
    }

    void EquipArmorSetByKind(const EdenDsmodHostApi& h, int kind) {
        const auto& armors = state_.pouch[3];
        if (armors.empty()) return;

        if (kind == 8) { SaveCustomArmorSet(0); return; }
        if (kind == 9) { EquipCustomArmorSet(h, 0); return; }

        const int k = std::clamp(kind, 0, 7);
        const auto& pr = kPresets[static_cast<size_t>(k)];
        if (state_.set_save_mode) {
            for (int p = 0; p < 3; ++p) state_.preset_overrides[k][p].clear();
            int saved_cnt = 0;
            for (const auto& a : armors) {
                if (a.equipped) {
                    const auto* info = FindItemInfo(a.actor.c_str());
                    const int part = GetArmorSlotKind(a.actor, info);
                    state_.preset_overrides[k][part] = a.actor;
                    ++saved_cnt;
                }
            }
            state_.set_save_mode = false;
            SavePrefs();
            char fbuf[96];
            const char* ptitle = LocalizedBuffLabel(pr.b1, pr.title);
            std::snprintf(fbuf, sizeof(fbuf), "%s %s (%d/3) !", ptitle,
                          Tr("mémorisé", "saved", "gespeichert", "guardado", "salvato", "opgeslagen"), saved_cnt);
            state_.inv_feedback_text = fbuf;
            state_.inv_feedback_ticks = 110;
            return;
        }

        std::array<int, 3> best_idx{-1, -1, -1};
        bool has_ov = false;
        ResolvePresetArmorIndices(k, best_idx, has_ov);
        state_.armor_sets_open = false;
        QueueArmorPiecesAndFeedback(h, best_idx, LocalizedBuffLabel(pr.b1, pr.title));
    }

    void TriggerMaterialOrZonaiAction(const EdenDsmodHostApi& h, int tab, const PouchEntry& item, s32 action_type) {
        if (!h.main_base || !h.write_memory || !h.read_memory || item.slot_idx < 0) return;
        const u64 pm = totk_mem::GetPouchMgrAddr(h);
        if (pm < 0x100000) return;

        u64 eq_updater = 0;
        for (u64 eq_off : {0x480ULL, 0x478ULL, 0x488ULL, 0x470ULL, 0x490ULL, 0x4a0ULL}) {
            u64 cand = 0;
            if (ReadGuest(h, pm + eq_off, cand) && cand >= 0x100000 && (cand & 7ULL) == 0) {
                u64 act = 0;
                if (ReadGuest(h, cand + 0x18ULL, act) && act >= 0x100000 && (act & 7ULL) == 0) {
                    eq_updater = cand;
                    break;
                }
            }
        }
        const u32 pouch_cat = (tab == 6) ? 7U : 5U; // 5=Material, 7=SpecialParts(Zonai)
        totk_mem::WritePouchFixedString64(h, pm + 0x200ULL, "");
        totk_mem::WritePouchFixedString64(h, pm + 0x250ULL, item.actor);
        totk_mem::WritePouchFixedString64(h, pm + 0x2a0ULL, "");
        WriteGuest(h, pm + 0x2f0ULL, pouch_cat);
        WriteGuest(h, pm + 0x2f4ULL, item.slot_idx);
        WriteGuest(h, pm + 0x2f8ULL, -1);
        WriteGuest(h, pm + 0x2fcULL, -1);
        WriteGuest(h, pm + 0x300ULL, -1);
        WriteGuest(h, pm + 0x304ULL, -1);
        WriteGuest(h, pm + 0x308ULL, -1);
        WriteGuest(h, pm + 0x33cULL, 0U);
        WriteGuest(h, pm + 0x340ULL, 0);
        WriteGuest(h, pm + 0x344ULL, -1);
        WriteGuest(h, pm + 0x348ULL, action_type);
        WriteGuest(h, pm + 0x1fcb4ULL, 1U);
        WriteGuest(h, pm + 0x1fcbcULL, static_cast<u8>(1));
        if (eq_updater >= 0x100000) {
            u64 eq_flags = 0;
            if (ReadGuest(h, eq_updater + 0x4600ULL, eq_flags)) {
                WriteGuest(h, eq_updater + 0x4600ULL, eq_flags | 0x100020ULL);
            }
        }
    }

    void ArrowFuseShortcut(const EdenDsmodHostApi& h) {
        const auto fidx = state_.GetFilteredInvIndices(4);
        if (fidx.empty()) return;
        const size_t vis_sel = static_cast<size_t>(std::clamp<s64>(state_.inv_selected, 0,
            static_cast<s64>(fidx.size() - 1)));
        const auto& mat = state_.pouch[4][fidx[vis_sel]];
        const u64 ds = totk_mem::FindDataStore(h, state_.cached_mgr_addr);
        if (ds >= 0x100000 && h.write_memory && mat.slot_idx >= 0) {
            totk_mem::WriteEnum(h, ds, totk_mem::kHashMatShortCutCat, totk_mem::kValMatShortCutMaterial);
            totk_mem::QueueInt(h, ds, totk_mem::kHashMatShortCutIdx, 0, mat.slot_idx);
        }
        state_.arrow_combo_ticks = 45;
        state_.inv_feedback_text = std::string("Arc + Flèche prête : ") + mat.name_fr;
        state_.inv_feedback_ticks = 110;
    }

    static constexpr u32 kHashPurahSensorMode  = 0x92d92e37U;
    static constexpr u32 kHashPurahSensorActor = 0x1b39e32fU;
    static constexpr u32 kValSensorNone        = 0xb6eede09U;
    static constexpr u32 kValSensorDungeon     = 0x0741f1b1U;
    static constexpr u32 kValSensorActor       = 0x9610d708U;

    struct SensorPreset {
        u32 mode;
        const char* actor;
        const char* label_fr;
        const char* icon;
    };
    static constexpr std::array<SensorPreset, 10> kSensorPresets = {{
        {kValSensorDungeon, "",                    "Sanctuaires (Jeu)",  "module:totk:ui/marker_shrine"},
        {kValSensorActor,   "TBox_Field_Iron",     "Coffre au trésor",   "module:totk:ui/marker_pin"},
        {kValSensorActor,   "Enemy_CaveMaster_000","Élusis (Grottes)",   "module:totk:ui/marker_cave"},
        {kValSensorActor,   "Animal_Insect_F",     "Fée",                "module:totk:icon/Animal_Insect_F"},
        {kValSensorActor,   "Obj_Mineral_B_01",    "Gisement précieux",  "module:totk:icon/Item_Ore_A"},
        {kValSensorActor,   "Item_Mushroom_N",     "Grosse truffe max",  "module:totk:icon/Item_Mushroom_N"},
        {kValSensorActor,   "Item_Fruit_E",        "Lotus tempo",        "module:totk:icon/Item_Fruit_E"},
        {kValSensorActor,   "Item_PlantGet_U",     "Fleur radieuse",     "module:totk:icon/Item_PlantGet_U"},
        {kValSensorActor,   "Enemy_Lynel_Dark",    "Lynel d'argent",     "module:totk:boss/6"},
        {kValSensorNone,    "",                    "Capteur désactivé",  "module:totk:ui/marker_pin"},
    }};

    std::string ResolvePurahTargetNameFr(const std::string& actor) const {
        if (actor.empty()) return Tr("Aucune cible", "No target", "Kein Ziel", "Sin objetivo", "Nessun bersaglio", "Geen doel");
        if (state_.locale_texts.loaded) {
            if (auto it = state_.locale_texts.pb_names.find(actor); it != state_.locale_texts.pb_names.end() && !it->second.empty()) {
                return it->second;
            }
            if (auto it = state_.locale_texts.item_names.find(actor); it != state_.locale_texts.item_names.end() && !it->second.empty()) {
                return it->second;
            }
        }
        if (state_.ui_lang == totk_i18n::LANG_FR) {
            for (const auto& sp : kSensorPresets) {
                if (sp.actor[0] && actor == sp.actor) return sp.label_fr;
            }
        }
        if (const auto* info = FindItemInfo(actor.c_str())) {
            const std::string loc = LocalizedItemName(actor, info);
            if (!loc.empty() && loc != actor) return loc;
        }
        for (size_t i = 0; i < totk_extra::kCompendiumCount; ++i) {
            if (actor == totk_extra::kCompendium[i].actor) {
                return LocalizedPbName(actor.c_str(), totk_extra::kCompendium[i].name_fr);
            }
        }
        if (actor.rfind("TBox_", 0) == 0) return Tr("Coffre au trésor", "Treasure Chest", "Schatztruhe", "Cofre del tesoro", "Forziere", "Schatkist");
        if (actor == "Enemy_CaveMaster_000") return Tr("Élusis (Grottes)", "Bubbulfrog (Caves)", "Mayoi (Höhlen)", "Fantasmo (Cuevas)", "Rospetto (Grotte)", "Grotkikker");
        if (actor == "Obj_Mineral_B_01") return Tr("Gisement précieux", "Rare Ore Deposit", "Seltenes Erz", "Veta rara", "Giacimento raro", "Zeldzaam erts");
        if (actor.rfind("Obj_Mineral_C", 0) == 0) return Tr("Gisement nox", "Luminous Ore", "Leuchterz", "Veta luminosa", "Giacimento lum.", "Lichterts");
        if (actor.rfind("Obj_Mineral_D", 0) == 0) return Tr("Gisement sonifère", "Zonaite Deposit", "Sonanium-Erz", "Veta de zonnanio", "Giacimento zonau", "Zonai-erts");
        if (actor.rfind("Obj_Mineral_A", 0) == 0) return Tr("Gisement de minerai", "Ore Deposit", "Erzvorkommen", "Veta mineral", "Giacimento", "Ertsader");
        if (actor == "Animal_Insect_F") return Tr("Fée", "Fairy", "Fee", "Hada", "Fata", "Fee");
        if (actor == "Enemy_Lynel_Dark") return Tr("Lynel d'argent", "Silver Lynel", "Silberner Leune", "Centaleón plateado", "Lynel d'argento", "Zilveren Lynel");
        if (actor == "Enemy_Lynel_Senior") return Tr("Lynel bleu", "Blue-Maned Lynel", "Blauer Leune", "Centaleón azul", "Lynel blu", "Blauwe Lynel");
        if (actor == "Enemy_Lynel_Middle") return Tr("Lynel blanc", "White-Maned Lynel", "Weißer Leune", "Centaleón blanco", "Lynel bianco", "Witte Lynel");
        if (actor == "Enemy_Lynel_Junior") return Tr("Lynel rouge", "Lynel", "Leune", "Centaleón", "Lynel", "Lynel");
        if (actor == "Enemy_Drake_Fire") return Tr("Griotor des flammes", "Flame Gleeok", "Flammen-Griock", "Gleeok de fuego", "Griock di fuoco", "Vuur-Gleeok");
        if (actor == "Enemy_Drake_Ice") return Tr("Griotor des glaces", "Frost Gleeok", "Eis-Griock", "Gleeok de hielo", "Griock di ghiaccio", "IJs-Gleeok");
        if (actor == "Enemy_Drake_Electric") return Tr("Griotor électrique", "Thunder Gleeok", "Donner-Griock", "Gleeok eléctrico", "Griock elettrico", "Donder-Gleeok");
        if (actor == "Enemy_Drake_Mix") return Tr("Roi Griotor", "King Gleeok", "Königs-Griock", "Rey Gleeok", "Re Griock", "Koning Gleeok");
        if (actor == "Enemy_Giant_Senior") return Tr("Hinox noir", "Black Hinox", "Schwarzer Hinox", "Hinox negro", "Hinox nero", "Zwarte Hinox");
        if (actor == "Enemy_Giant_Bone") return "Stalnox";
        if (actor == "Enemy_Golem_Senior") return Tr("Lithorok rare", "Rare Stone Talus", "Seltener Iwarok", "Petrarok raro", "Sassorok raro", "Zeldzame Steenkolos");
        if (actor == "Enemy_Golem_Fire") return Tr("Magrok", "Igneo Talus", "Magmarok", "Magmarok", "Magmarok", "Vuurkolos");
        if (actor == "Enemy_Golem_Ice") return Tr("Cryorok", "Frost Talus", "Glacirok", "Glaciarok", "Glaciarok", "IJskolos");
        if (actor == "Enemy_Sandworm") return Tr("Moldarquor", "Molduga", "Moldora", "Moldora", "Moldenottera", "Molduga");
        if (actor == "Enemy_Mogurudo_Senior") return Tr("Gigatracien obsydien", "Obsidian Frox", "Obsidian-Frox", "Anfibok obsidiana", "Grangranchio ossidiana", "Obsidiaan-Frox");
        if (actor == "Enemy_Zonau_BlockMaster_Senior") return Tr("Golemax ultime", "Flux Construct III", "Konstrukt-Golem III", "Gólem cúbico III", "Golem cubico III", "Flux-construct III");
        if (actor == "Enemy_PhantomGanon") return Tr("Fantôme de Ganon", "Phantom Ganon", "Phantom-Ganon", "Ganon fantasma", "Ganon fantasma", "Fantoom-Ganon");
        if (actor == "Enemy_Bokoblin_Dark") return Tr("Bokoblin d'argent", "Silver Bokoblin", "Silberner Bokblin", "Bokoblin plateado", "Boblin d'argento", "Zilveren Bokoblin");
        if (actor == "Enemy_Moriblin_Dark") return Tr("Moblin d'argent", "Silver Moblin", "Silberner Moblin", "Moblin plateado", "Grublin d'argento", "Zilveren Moblin");
        if (actor == "Enemy_Lizalfos_Dark") return Tr("Lizalfos d'argent", "Silver Lizalfos", "Silberner Echsalfos", "Lizalfos plateado", "Lizalfos d'argento", "Zilveren Lizalfos");
        if (actor == "Enemy_Horablin_Dark") return Tr("Troglodyte d'argent", "Silver Horriblin", "Silberner Horroblin", "Horroblin plateado", "Orroblin d'argento", "Zilveren Horriblin");
        if (actor == "Enemy_LikeLike_Tar") return "Like Like";
        if (actor == "Enemy_Assassin_Junior") return Tr("Sbire Yiga", "Yiga Footsoldier", "Yiga-Novize", "Esbirro Yiga", "Scagnozzo Yiga", "Yiga-soldaat");
        return actor;
    }

    std::string ResolvePurahTargetIcon(u32 smode, const std::string& sa) const {
        if (smode == kValSensorNone) return "module:totk:ui/marker_pin";
        if (smode == kValSensorDungeon) return "module:totk:ui/marker_shrine";
        if (sa.empty()) return "module:totk:icon/Obj_DRStone_Get";
        if (sa == "Enemy_CaveMaster_000") return "module:totk:ui/marker_cave";
        if (sa.rfind("TBox_", 0) == 0) return "module:totk:ui/marker_pin";
        if (sa == "Obj_Mineral_B_01") return "module:totk:icon/Item_Ore_A";
        if (sa == "Obj_Mineral_D_01") return "module:totk:icon/Item_Ore_L";
        if (sa == "Obj_Mineral_C_01") return "module:totk:icon/Item_Ore_I";
        if (sa == "Obj_Mineral_A_01") return "module:totk:icon/Item_Ore_F";
        if (sa.rfind("Enemy_Lynel_", 0) == 0 || sa == "Enemy_PhantomGanon") return "module:totk:boss/6";
        if (sa.rfind("Enemy_Drake_", 0) == 0) return "module:totk:boss/5";
        if (sa.rfind("Enemy_Giant_", 0) == 0) return "module:totk:boss/1";
        if (sa.rfind("Enemy_Golem_", 0) == 0) return "module:totk:boss/0";
        if (sa == "Enemy_Sandworm") return "module:totk:boss/2";
        if (sa.rfind("Enemy_Mogurudo_", 0) == 0) return "module:totk:boss/3";
        if (sa.rfind("Enemy_Zonau_BlockMaster_", 0) == 0) return "module:totk:boss/4";
        if (sa.rfind("Enemy_", 0) == 0) return "module:totk:ui/marker_boss";
        if (const auto* info = FindItemInfo(sa.c_str())) {
            return GetItemIconPath(sa.c_str(), info, 4);
        }
        return "module:totk:icon/Obj_DRStone_Get";
    }

    bool IsFavRecipe(const char* name_fr) const {
        if (!name_fr) return false;
        for (const auto& f : state_.fav_recipes) {
            if (f == name_fr) return true;
        }
        return false;
    }

    template <typename StockMap>
    std::vector<size_t> BuildVisibleRecipes(const StockMap& stock) const {
        auto vis = state_.recipes_state.visible_indices(stock);
        const auto& cat = totk_recipes::recipe_catalog();
        std::stable_partition(vis.begin(), vis.end(), [&](size_t idx) {
            if (idx >= cat.size()) return false;
            return IsFavRecipe(cat[idx].result) || IsFavRecipe(cat[idx].name_fr);
        });
        return vis;
    }

    std::vector<size_t> BuildCompendiumIndices() const {
        const int cat = static_cast<int>(std::clamp<s64>(state_.comp_cat, 0, 4));
        const int flt = static_cast<int>(std::clamp<s64>(state_.comp_filter, 0, 2));
        std::vector<size_t> out;
        out.reserve(180);
        for (size_t i = 0; i < totk_extra::kCompendiumCount; ++i) {
            if (totk_extra::kCompendium[i].cat != cat) continue;
            const uint8_t st = state_.comp_state[i];
            if (flt == 1 && st != 0) continue; // À photographier
            if (flt == 2 && st == 0) continue; // Acquises
            out.push_back(i);
        }
        return out;
    }

    struct MapSensorEntry {
        std::string actor;
        std::string name_fr;
        std::string sub_fr;
        std::string icon;
    };

    std::vector<MapSensorEntry> BuildMapSensorEntries(int tab) const {
        std::vector<MapSensorEntry> out;
        auto bag_count = [&](const std::string& act) -> s32 {
            s32 total = 0;
            for (const auto& m : state_.pouch[4]) {
                if (m.actor == act && m.value > 0) total += m.value;
            }
            return total;
        };
        auto seen_push = [&](const std::string& act, const std::string& nm, const std::string& sub, const std::string& ico) {
            for (const auto& e : out) {
                if (e.actor == act) return;
            }
            out.push_back({act, nm, sub, ico});
        };

        if (tab == 0) {
            // Ingrédients / matériaux actuellement dans le sac
            for (const auto& m : state_.pouch[4]) {
                if (m.actor.empty() || m.value <= 0) continue;
                char sub[64];
                std::snprintf(sub, sizeof(sub), "Dans le sac : x%d", static_cast<int>(m.value));
                seen_push(m.actor, m.name_fr, sub, m.icon);
            }
        } else if (tab == 1) {
            // Tous les ingrédients & matériaux (en stock d'abord, puis catalogue complet)
            for (const auto& m : state_.pouch[4]) {
                if (m.actor.empty() || m.value <= 0) continue;
                char sub[64];
                std::snprintf(sub, sizeof(sub), "En stock : x%d", static_cast<int>(m.value));
                seen_push(m.actor, m.name_fr, sub, m.icon);
            }
            for (const auto& mc : totk_recipes::material_cook_table()) {
                const std::string act(mc.actor);
                const auto* info = FindItemInfo(mc.actor);
                const std::string nm = GetFriendlyActorNameFr(act, info);
                const std::string ico = GetItemIconPath(mc.actor, info, 4);
                const s32 cnt = bag_count(act);
                char sub[64];
                if (cnt > 0) std::snprintf(sub, sizeof(sub), "En stock : x%d", static_cast<int>(cnt));
                else std::snprintf(sub, sizeof(sub), "%s", totk_recipes::effect_label_fr(mc.effect_id));
                seen_push(act, nm, sub, ico);
            }
            for (size_t i = 0; i < totk_data::kItemCount; ++i) {
                const auto& it = totk_data::kItems[i];
                if (!it.actor || !it.actor[0]) continue;
                if (std::strncmp(it.actor, "Item_", 5) != 0) continue;
                if (std::strncmp(it.actor, "Item_Cook_", 10) == 0) continue;
                const std::string act(it.actor);
                const std::string nm = GetFriendlyActorNameFr(act, &it);
                const std::string ico = GetItemIconPath(it.actor, &it, 4);
                const s32 cnt = bag_count(act);
                char sub[64];
                if (cnt > 0) std::snprintf(sub, sizeof(sub), "En stock : x%d", static_cast<int>(cnt));
                else std::snprintf(sub, sizeof(sub), "Matériau");
                seen_push(act, nm, sub, ico);
            }
        } else if (tab == 2) {
            static constexpr std::array<std::pair<const char*, const char*>, 22> kMonsters = {{
                {"Enemy_Lynel_Dark",            "Lynel d'argent"},
                {"Enemy_Lynel_Senior",          "Lynel bleu"},
                {"Enemy_Lynel_Middle",          "Lynel blanc"},
                {"Enemy_Lynel_Junior",          "Lynel rouge"},
                {"Enemy_Drake_Mix",             "Roi Griotor"},
                {"Enemy_Drake_Fire",            "Griotor des flammes"},
                {"Enemy_Drake_Ice",             "Griotor des glaces"},
                {"Enemy_Drake_Electric",        "Griotor électrique"},
                {"Enemy_Giant_Senior",          "Hinox noir"},
                {"Enemy_Giant_Bone",            "Stalnox"},
                {"Enemy_Golem_Senior",          "Lithorok rare"},
                {"Enemy_Golem_Fire",            "Magrok"},
                {"Enemy_Golem_Ice",             "Cryorok"},
                {"Enemy_Sandworm",              "Moldarquor"},
                {"Enemy_Mogurudo_Senior",       "Gigatracien obsydien"},
                {"Enemy_Zonau_BlockMaster_Senior", "Golemax ultime"},
                {"Enemy_PhantomGanon",          "Fantôme de Ganon"},
                {"Enemy_Bokoblin_Dark",         "Bokoblin d'argent"},
                {"Enemy_Moriblin_Dark",         "Moblin d'argent"},
                {"Enemy_Lizalfos_Dark",         "Lizalfos d'argent"},
                {"Enemy_Horablin_Dark",         "Troglodyte d'argent"},
                {"Enemy_LikeLike_Tar",          "Like Like"},
            }};
            for (const auto& [act, sub] : kMonsters) {
                seen_push(act, ResolvePurahTargetNameFr(act), "Monstre / Boss", ResolvePurahTargetIcon(kValSensorActor, act));
            }
        } else if (tab == 3) {
            static constexpr std::array<std::pair<const char*, const char*>, 24> kFaunaOre = {{
                {"Animal_Insect_F",    "Faune · Soin"},
                {"Animal_Insect_P",    "Faune · Tempo"},
                {"Animal_Insect_K",    "Faune · Attaque"},
                {"Animal_Insect_G",    "Faune · Défense"},
                {"Animal_Insect_AA",   "Faune · Enduro Max"},
                {"Animal_Insect_A",    "Faune · Vitesse"},
                {"Animal_Insect_B",    "Faune · Vitalis"},
                {"Animal_Insect_AG",   "Faune · Adhésio"},
                {"Animal_Insect_M",    "Faune · Max"},
                {"Animal_Insect_S",    "Faune · Tempo"},
                {"Animal_Insect_C",    "Faune · Glagla"},
                {"Animal_Insect_I",    "Faune · Électro"},
                {"Animal_Insect_T",    "Faune · Pikpik"},
                {"Animal_Fish_B",      "Poisson · Max"},
                {"Animal_Fish_Z",      "Poisson · Rare"},
                {"Animal_Fish_AC",     "Poisson · Lumos"},
                {"Animal_Fish_F",      "Poisson · Attaque"},
                {"Animal_Fish_G",      "Poisson · Défense"},
                {"Obj_Mineral_B_01",   "Minerai · Gemmes rares"},
                {"Obj_Mineral_D_01",   "Minerai · Sonium"},
                {"Obj_Mineral_C_01",   "Minerai · Gemme nox"},
                {"Obj_Mineral_A_01",   "Minerai · Ambre/Sel"},
                {"TBox_Field_Iron",    "Coffre métallique"},
                {"TBox_Field_Wood",    "Coffre en bois"},
            }};
            for (const auto& [act, sub] : kFaunaOre) {
                seen_push(act, ResolvePurahTargetNameFr(act), sub, ResolvePurahTargetIcon(kValSensorActor, act));
            }
        } else {
            for (int c = 0; c <= 2; ++c) {
                const char* cat_lbl = (c == 0) ? "Arme du sac" : (c == 1 ? "Arc du sac" : "Bouclier du sac");
                for (const auto& it : state_.pouch[c]) {
                    if (it.actor.empty()) continue;
                    seen_push(it.actor, it.name_fr, cat_lbl, it.icon);
                }
            }
        }
        return out;
    }

    void ApplyPurahSensorDirect(u32 mode, const char* actor, const char* label_fr) {
        const std::string act_str = (actor && actor[0]) ? actor : "";
        const u32 arg1 = (mode == kValSensorActor && !act_str.empty()) ? 1U : 0U;
        const bool ok = state_.bridge.send_cmd(host_ext_, totk_bridge::CMD_SET_PURAH_SENSOR,
                                              mode, arg1, nullptr, 0, act_str.c_str());
        if (ok) {
            state_.purah_sensor_mode_val = static_cast<s32>(mode);
            state_.purah_sensor_actor = act_str;
            if (mode == kValSensorDungeon) {
                state_.radar_mode = 0;
            } else if (mode == kValSensorActor) {
                if (act_str == "TBox_Field_Iron" || act_str == "TBox_Field_Wood" || act_str == "Enemy_CaveMaster_000") {
                    state_.radar_mode = 3;
                } else {
                    state_.radar_mode = 8;
                }
            }
            const std::string lbl = (label_fr && label_fr[0]) ? std::string(label_fr)
                                  : (mode == kValSensorNone ? std::string(Tr("Désactivé", "Off", "Aus", "Apagado", "Spento", "Uit"))
                                  : (mode == kValSensorDungeon ? std::string(Tr("Sanctuaires", "Shrines", "Schreine", "Santuarios", "Sacrari", "Tempels"))
                                  : ResolvePurahTargetNameFr(act_str)));
            state_.map_sensor_feedback = std::string(Tr("Capteur Pru'ha : ", "Purah Sensor: ", "Purah-Sensor: ", "Sensor Prunia: ", "Sensore Pruna: ", "Purah-sensor: ")) + lbl;
            state_.map_sensor_feedback_ticks = 120;
        } else {
            state_.map_sensor_feedback = Tr("Bridge inactif (vérifiez v1.2.0/v1.4.3 + load_plan)",
                                            "Bridge inactive (check v1.2.0/v1.4.3 + load_plan)",
                                            "Bridge inaktiv (v1.2.0/v1.4.3 + load_plan prüfen)",
                                            "Bridge inactivo (revisa v1.2.0/v1.4.3 + load_plan)",
                                            "Bridge inattivo (controlla v1.2.0/v1.4.3 + load_plan)",
                                            "Bridge inactief (controleer v1.2.0/v1.4.3 + load_plan)");
            state_.map_sensor_feedback_ticks = 120;
        }
    }

    void LogBridgeDiag(const EdenDsmodHostApi& /*h*/, const char* tag) const {
        const auto* ext = host_ext_;
        u32 magic = 0, ver = 0, ep = 0, ticks = 0, hep = 0, rseq = 0, aseq = 0, ru = 0;
        u32 pai = 0, pmh = 0, htr = 0;
        if (ext && ext->load_u32 && ext->mailbox_address) {
            ext->load_u32(ext->userdata, static_cast<u32>(offsetof(totk_bridge::Mailbox, magic)), &magic);
            ext->load_u32(ext->userdata, static_cast<u32>(offsetof(totk_bridge::Mailbox, version)), &ver);
            ext->load_u32(ext->userdata, static_cast<u32>(offsetof(totk_bridge::Mailbox, epoch)), &ep);
            ext->load_u32(ext->userdata, static_cast<u32>(offsetof(totk_bridge::Mailbox, tick_count)), &ticks);
            ext->load_u32(ext->userdata, static_cast<u32>(offsetof(totk_bridge::Mailbox, helper_epoch)), &hep);
            ext->load_u32(ext->userdata, static_cast<u32>(offsetof(totk_bridge::Mailbox, req_seq)), &rseq);
            ext->load_u32(ext->userdata, static_cast<u32>(offsetof(totk_bridge::Mailbox, ack_seq)), &aseq);
            ext->load_u32(ext->userdata, static_cast<u32>(offsetof(totk_bridge::Mailbox, ack_result)), &ru);
            ext->load_u32(ext->userdata, static_cast<u32>(offsetof(totk_bridge::Mailbox, diag_player_ai)), &pai);
            ext->load_u32(ext->userdata, static_cast<u32>(offsetof(totk_bridge::Mailbox, diag_pm_hold)), &pmh);
            ext->load_u32(ext->userdata, 0x90U, &htr);
        }
        TOTK_LOG("[TOTK_BRIDGE_DIAG] %s ext=%p mb=0x%llx sz=0x%llx cfg=%d ok=%d arm=%d magic=0x%08x ver=%u ep=%u hep=%u ticks=%u req=%u ack=%u res=%d pai=0x%x pmh=0x%x htr=0x%x",
                 tag, reinterpret_cast<const void*>(ext),
                 static_cast<unsigned long long>(ext ? ext->mailbox_address : 0ULL),
                 static_cast<unsigned long long>(ext ? ext->mailbox_size : 0ULL),
                 state_.bridge.configured ? 1 : 0,
                 state_.bridge.healthy ? 1 : 0,
                 state_.bridge.armed ? 1 : 0,
                 magic, ver, ep, hep, ticks, rseq, aseq, static_cast<s32>(ru),
                 pai, pmh, htr);
    }

    void LogBridgeDiagSample(const EdenDsmodHostApi& h) {
        static u32 s_cnt = 0;
        static u32 s_last_ep = 0xffffffffu;
        static u32 s_last_tick_nz = 0xffffffffu;
        static u32 s_last_ack = 0u;
        const u32 ep = state_.bridge.epoch;
        const u32 nz = state_.bridge.last_tick > 0 ? 1u : 0u;
        const u32 ack = state_.bridge.last_ack_seq;
        if (s_cnt == 0 || s_cnt == 60 || s_cnt == 300 || ep != s_last_ep || nz != s_last_tick_nz || ack != s_last_ack) {
            s_last_ep = ep;
            s_last_tick_nz = nz;
            s_last_ack = ack;
            LogBridgeDiag(h, "sample");
        }
        ++s_cnt;
    }

    void HoldSelectedMaterial(const EdenDsmodHostApi& h) {
        const auto fidx = state_.GetFilteredInvIndices(4);
        if (fidx.empty()) return;
        const size_t vis_sel = static_cast<size_t>(std::clamp<s64>(state_.inv_selected, 0, static_cast<s64>(fidx.size() - 1)));
        const auto& mat = state_.pouch[4][fidx[vis_sel]];
        if (mat.slot_idx < 0 || mat.value <= 0) return;
        if (!state_.bridge.send_cmd(host_ext_, totk_bridge::CMD_HOLD_MATERIALS, 1U, 0U, &mat.slot_idx, 1)) {
            LogBridgeDiag(h, "hold_fail");
            state_.inv_feedback_text = "Bridge inactif (redémarrez en v1.2.0/v1.4.3 + load_plan)";
            state_.inv_feedback_ticks = 110;
            return;
        }
        state_.pouch_poll_tick = 55;
        state_.inv_feedback_text = std::string("En main : ") + mat.name_fr;
        state_.inv_feedback_ticks = 90;
        TOTK_LOG("[TOTK_BRIDGE] HoldMat slot=%d actor=%s tick=%u", mat.slot_idx, mat.actor.c_str(), state_.bridge.last_tick);
        LogBridgeDiag(h, "hold_ok");
    }

    void PutAwayHeldItems(const EdenDsmodHostApi& h) {
        if (!state_.bridge.send_cmd(host_ext_, totk_bridge::CMD_PUT_AWAY_ALL, 0U, 0U)) {
            LogBridgeDiag(h, "putaway_fail");
            state_.inv_feedback_text = "Bridge inactif (redémarrez en v1.2.0/v1.4.3 + load_plan)";
            state_.inv_feedback_ticks = 110;
            return;
        }
        state_.pouch_poll_tick = 55;
        state_.inv_feedback_text = "Objets rangés dans la sacoche";
        state_.inv_feedback_ticks = 90;
        TOTK_LOG("[TOTK_BRIDGE] PutAwayAll tick=%u", state_.bridge.last_tick);
    }

    void ExtractSelectedZonai(const EdenDsmodHostApi& h) {
        const auto fidx = state_.GetFilteredInvIndices(6);
        if (fidx.empty()) return;
        const size_t vis_sel = static_cast<size_t>(std::clamp<s64>(state_.inv_selected, 0, static_cast<s64>(fidx.size() - 1)));
        const auto& z = state_.pouch[6][fidx[vis_sel]];
        if (z.slot_idx < 0 || z.value <= 0) return;
        if (!state_.bridge.send_cmd(host_ext_, totk_bridge::CMD_EXTRACT_ZONAI, static_cast<u32>(z.slot_idx), 1U)) {
            LogBridgeDiag(h, "zonai_fail");
            state_.inv_feedback_text = "Bridge inactif (redémarrez en v1.2.0/v1.4.3 + load_plan)";
            state_.inv_feedback_ticks = 110;
            return;
        }
        state_.pouch_poll_tick = 55;
        state_.inv_feedback_text = std::string("Capsule sortie : ") + z.name_fr;
        state_.inv_feedback_ticks = 90;
        TOTK_LOG("[TOTK_BRIDGE] ExtractZonai slot=%d actor=%s tick=%u", z.slot_idx, z.actor.c_str(), state_.bridge.last_tick);
    }

    void TrackSelectedMaterialSensor(const EdenDsmodHostApi& h) {
        const int tab = static_cast<int>(std::clamp<s64>(state_.inv_tab, 0, 6));
        const auto fidx = state_.GetFilteredInvIndices(tab);
        if (fidx.empty()) return;
        const size_t vis_sel = static_cast<size_t>(std::clamp<s64>(state_.inv_selected, 0, static_cast<s64>(fidx.size() - 1)));
        const auto& it = state_.pouch[tab][fidx[vis_sel]];
        if (it.actor.empty()) return;
        if (state_.bridge.send_cmd(host_ext_, totk_bridge::CMD_SET_PURAH_SENSOR, kValSensorActor, 1U, nullptr, 0, it.actor.c_str())) {
            state_.purah_sensor_mode_val = static_cast<s32>(kValSensorActor);
            state_.purah_sensor_actor = it.actor;
            state_.inv_feedback_text = std::string(Tr("Capteur Pru'ha réglé : ", "Purah Sensor set: ", "Purah-Sensor gesetzt: ", "Sensor Prunia: ", "Sensore Pruna: ", "Purah-sensor: ")) + it.name_fr;
            state_.inv_feedback_ticks = 110;
        } else {
            LogBridgeDiag(h, "sensor_fail");
            state_.inv_feedback_text = Tr("Bridge inactif (Capteur Pru'ha)", "Bridge inactive (Purah Sensor)", "Bridge inaktiv (Purah-Sensor)",
                                          "Bridge inactivo (Sensor Prunia)", "Bridge inattivo (Sensore Pruna)", "Bridge inactief (Purah-sensor)");
            state_.inv_feedback_ticks = 90;
        }
    }

    std::vector<s32> BuildHoldSlotsForActors(const std::vector<std::string>& actors) const {
        std::vector<s32> avail(state_.pouch[4].size(), 0);
        for (size_t i = 0; i < state_.pouch[4].size(); ++i) {
            avail[i] = std::max<s32>(0, state_.pouch[4][i].value);
        }
        std::vector<s32> slots;
        for (const auto& act : actors) {
            if (act.empty()) continue;
            bool found = false;
            for (size_t i = 0; i < state_.pouch[4].size(); ++i) {
                if (state_.pouch[4][i].actor == act && avail[i] > 0) {
                    slots.push_back(state_.pouch[4][i].slot_idx);
                    avail[i]--;
                    found = true;
                    break;
                }
            }
            if (!found) return {};
        }
        return slots;
    }

    void HoldSelectedRecipeIngredients(const EdenDsmodHostApi& /*h*/) {
        std::vector<s32> slots;
        if (state_.custom_rec_builder_open) {
            std::vector<std::string> draft_vec;
            for (const auto& a : state_.custom_rec_draft) {
                if (!a.empty()) draft_vec.push_back(a);
            }
            slots = BuildHoldSlotsForActors(draft_vec);
        } else if (state_.custom_rec_selected >= 0 &&
                   static_cast<size_t>(state_.custom_rec_selected) < state_.custom_recipes.size()) {
            slots = BuildHoldSlotsForActors(
                state_.custom_recipes[static_cast<size_t>(state_.custom_rec_selected)].actors);
        } else {
            const auto stock = totk_recipes::build_stock(state_.pouch[4]);
            slots = state_.recipes_state.hold_slots(stock);
        }
        if (slots.empty()) {
            state_.inv_feedback_text = "Ingrédients manquants dans le sac";
            state_.inv_feedback_ticks = 90;
            return;
        }
        if (!state_.bridge.send_cmd(host_ext_, totk_bridge::CMD_HOLD_MATERIALS, static_cast<u32>(slots.size()), 1U,
                                    slots.data(), static_cast<int>(slots.size()))) {
            state_.inv_feedback_text = "Bridge inactif (redémarrez en v1.2.0/v1.4.3 + load_plan)";
            state_.inv_feedback_ticks = 110;
            return;
        }
        state_.pouch_poll_tick = 55;
        char fbuf[96];
        std::snprintf(fbuf, sizeof(fbuf), "En main (%zu ingr.) ! Approchez d'une marmite", slots.size());
        state_.inv_feedback_text = fbuf;
        state_.inv_feedback_ticks = 120;
    }

    void ApplyPurahPreset(int idx) {
        const int n = static_cast<int>(kSensorPresets.size());
        state_.purah_preset_idx = ((idx % n) + n) % n;
        const auto& p = kSensorPresets[static_cast<size_t>(state_.purah_preset_idx)];
        if (state_.bridge.send_cmd(host_ext_, totk_bridge::CMD_SET_PURAH_SENSOR, p.mode, p.actor[0] ? 1U : 0U, nullptr, 0, p.actor)) {
            state_.purah_sensor_mode_val = static_cast<s32>(p.mode);
            if (p.actor[0]) state_.purah_sensor_actor = p.actor;
        }
    }

    void ToggleSageSummon(const EdenDsmodHostApi& h, int sage_idx) {
        if (sage_idx < 0 || sage_idx >= 5) return;
        if (!state_.sage_got[sage_idx]) return;
        const bool next_val = !state_.sage_summon[sage_idx];
        // Only enforce cooldown when ACTIVATING a sage (deactivation is instant!)
        if (next_val && state_.SageCooldownRemMs() > 0) return;
        state_.sage_summon[sage_idx] = next_val;
        state_.sage_lock_ticks[sage_idx] = 45;
        if (next_val) {
            state_.sage_cd_until = std::chrono::steady_clock::now() + std::chrono::milliseconds(state_.kSageCooldownMs);
            state_.sage_cd_target = sage_idx;
        } else if (state_.sage_cd_target == sage_idx) {
            state_.sage_cd_until = {};
            state_.sage_cd_target = -1;
        }
        const u64 ds = totk_mem::FindDataStore(h, state_.cached_mgr_addr);
        if (ds >= 0x100000 && h.write_memory) {
            // 1. Key Items menu summon bool (AvatarMgr::Update spawns when true)
            const bool q_ok = totk_mem::QueueBool(h, ds, totk_mem::kHashSageSummon[sage_idx], next_val);

            // 2. When dismissing, replicate AvatarMgr::DespawnSlot (0x0195880c -> 0x00ca9394(actor, 0)):
            //    Dereference ActorLink (+0x08 RefHolder -> +0x40 Actor*, checked against +0x10 handle per 0x00b984e8),
            //    then set [actor+0x1a8]+0x50 bits[23:16], [actor+0x444]|=1, [[actor+0x228]+0x10]+0xb8|=8,
            //    and [[actor+0x370]+0x20]|=2 (delete-request queue bit).
            //    On BOTH summon and dismiss, zero cooldown [am+0x164+aj*12] and sync [am+0x160] mask bit aj!
            const u64 am = totk_mem::FindAvatarMgr(h);
            int aj = -1;
            u64 ref_holder = 0, actor = 0, pend18 = 0;
            s32 handle = -1, holder_handle = -1;
            u32 s11c = 0, allow158 = 0;
            u8 mask_before = 0, mask_after = 0;
            u32 req_before = 0, req_after = 0, st24 = 0;
            u8 b8_before = 0;
            u64 f20_before = 0, f20_after = 0;
            if (am >= 0x100000) {
                aj = totk_mem::FindAvatarSlotForSage(h, am, sage_idx);
                const float cd_zero[3] = {0.0f, 0.0f, -1.0f};
                WriteGuestBytes(h, am + 0x164ULL + static_cast<u64>(aj) * 12ULL, cd_zero, sizeof(cd_zero));
                ReadGuest(h, am + 0x11cULL + static_cast<u64>(aj) * 4ULL, s11c);
                ReadGuest(h, am + 0x158ULL, allow158);
                ReadGuest(h, am + 0x18ULL + static_cast<u64>(aj) * 8ULL, pend18);
            }
            if (!next_val && am >= 0x100000) {
                const u64 link = am + 0x40ULL + static_cast<u64>(aj) * 0x18ULL;
                ReadGuest(h, link + 0x10ULL, handle);
                ReadGuest(h, link + 0x08ULL, ref_holder);
                if (handle != -1 && ref_holder >= 0x100000 && (ref_holder & 7ULL) == 0) {
                    ReadGuest(h, ref_holder + 0x48ULL, holder_handle);
                    if (holder_handle == handle) {
                        ReadGuest(h, ref_holder + 0x40ULL, actor);
                    }
                }
                if (actor >= 0x100000 && (actor & 7ULL) == 0) {
                    ReadGuest(h, actor + 0x24ULL, st24);
                    // Step A: [actor + 0x1a8] + 0x50 bitfield byte (shift 16 for w1=0 per 0x0386b270[0])
                    u64 f1a8 = 0, s50 = 0;
                    if (ReadGuest(h, actor + 0x1a8ULL, f1a8) && f1a8 >= 0x100000 && (f1a8 & 7ULL) == 0 &&
                        ReadGuest(h, f1a8 + 0x50ULL, s50)) {
                        const u64 mask16 = 0xffULL << 16;
                        if ((s50 & mask16) == 0) {
                            WriteGuest(h, f1a8 + 0x50ULL, s50 | mask16);
                        }
                    }
                    // Step B: [[actor + 0x228] + 0x10] + 0xb8 check & |8
                    u64 f228 = 0, f10 = 0;
                    if (st24 == 4 &&
                        ReadGuest(h, actor + 0x228ULL, f228) && f228 >= 0x100000 && (f228 & 7ULL) == 0 &&
                        ReadGuest(h, f228 + 0x10ULL, f10) && f10 >= 0x100000 && (f10 & 7ULL) == 0 &&
                        ReadGuest(h, f10 + 0xb8ULL, b8_before) && (b8_before & 4U)) {
                        if (ReadGuest(h, actor + 0x444ULL, req_before) && (req_before & 0x3fU) == 0) {
                            req_after = req_before | 1U;
                            WriteGuest(h, actor + 0x444ULL, req_after);
                            WriteGuest(h, f10 + 0xb8ULL, static_cast<u8>(b8_before | 8U));
                            u64 f370 = 0;
                            if (ReadGuest(h, actor + 0x370ULL, f370) && f370 >= 0x100000 && (f370 & 7ULL) == 0 &&
                                ReadGuest(h, f370 + 0x20ULL, f20_before)) {
                                if (f20_before != 0 && (f20_before & 2ULL) == 0) {
                                    f20_after = f20_before | 2ULL;
                                    WriteGuest(h, f370 + 0x20ULL, f20_after);
                                } else {
                                    f20_after = f20_before;
                                }
                            }
                        } else {
                            req_after = req_before;
                        }
                    } else {
                        if (ReadGuest(h, actor + 0x444ULL, req_before) && (req_before & 0x3fU) == 0) {
                            req_after = req_before | 1U;
                            WriteGuest(h, actor + 0x444ULL, req_after);
                        }
                    }
                }
            }
            if (am >= 0x100000 && aj >= 0 && aj < 5 && ReadGuest(h, am + 0x160ULL, mask_before)) {
                mask_after = next_val
                    ? static_cast<u8>(mask_before | static_cast<u8>(1U << aj))
                    : static_cast<u8>(mask_before & ~static_cast<u8>(1U << aj));
                WriteGuest(h, am + 0x160ULL, mask_after);
            }
            if (h.log) {
                char lb[340];
                std::snprintf(lb, sizeof(lb), "[TOTK_SAGE] idx=%d aj=%d next=%d q=%d am=0x%llx ref=0x%llx act=0x%llx h=%d/%d st24=%u b8=0x%x req=0x%x->0x%x f20=0x%llx->0x%llx m=0x%x->0x%x s11c=%u allow=0x%x p18=0x%llx",
                              sage_idx, aj, next_val ? 1 : 0, q_ok ? 1 : 0, static_cast<unsigned long long>(am),
                              static_cast<unsigned long long>(ref_holder),
                              static_cast<unsigned long long>(actor), handle, holder_handle, st24, b8_before,
                              req_before, req_after,
                              static_cast<unsigned long long>(f20_before), static_cast<unsigned long long>(f20_after),
                              mask_before, mask_after, s11c, allow158, static_cast<unsigned long long>(pend18));
                h.log(h.userdata, EDEN_DSMOD_LOG_INFO, lb);
            }
        }
    }

    void ReadLiveGameMemory(const EdenDsmodHostApi& h) {
        const u64 ds = totk_mem::FindDataStore(h, state_.cached_mgr_addr);
        if (!ds) {
            state_.live_connected = false;
            return;
        }
        state_.live_connected = true;

        // 0. Update GPS Beacon marker tick if active (re-apply teleport coordinates during hold)
        if (state_.teleport_hold_ticks > 0) {
            state_.teleport_hold_ticks--;
            if (h.write_memory) {
                totk_mem::ApplyPlayerTeleportInRam(h, ds, state_.cached_mgr_addr, state_.teleport_origin_xyz, state_.teleport_target_xyz, false);
            }
        }
        if (state_.inv_feedback_ticks > 0) {
            state_.inv_feedback_ticks--;
            if (state_.inv_feedback_ticks == 0) {
                state_.inv_feedback_text.clear();
            }
        }
        {
            static auto s_bm_prev = std::chrono::steady_clock::now();
            const auto bm_now = std::chrono::steady_clock::now();
            const s64 bm_dt = std::chrono::duration_cast<std::chrono::milliseconds>(bm_now - s_bm_prev).count();
            s_bm_prev = bm_now;
            if (state_.in_world && bm_dt > 0 && bm_dt < 1000) {
                state_.blood_moon_ms += bm_dt;
            }
            float bm_val = -1.0f;
            if (ds >= 0x100000) {
                s32 kv = -1;
                if ((totk_mem::ReadInt(h, ds, totk_mem::MurmurHash3_32("ClearKorokNum"), totk_mem::MurmurHash3_32("HiddenKorokNum"), kv) ||
                     totk_mem::ReadInt(h, ds, totk_mem::MurmurHash3_32("GetKorokNuts"), totk_mem::MurmurHash3_32("KorokNutsNum"), kv)) &&
                    kv >= 0 && kv <= 1000) {
                    state_.korok_total_live = kv;
                }
            }
            if (ds >= 0x100000 &&
                (totk_mem::ReadFloat(h, ds, totk_mem::MurmurHash3_32("WM_BloodyDayTime"), totk_mem::MurmurHash3_32("BloodyDayTime"), bm_val) ||
                 totk_mem::ReadFloat(h, ds, totk_mem::MurmurHash3_32("BloodyMoonTimer"), totk_mem::MurmurHash3_32("WM_BloodyMoonTimer"), bm_val)) &&
                std::isfinite(bm_val) && bm_val >= 0.0f && bm_val <= 10500.0f) {
                state_.game_bm_sec = bm_val;
            }
        }
        if (state_.quest_feedback_ticks > 0) {
            state_.quest_feedback_ticks--;
            if (state_.quest_feedback_ticks == 0) {
                state_.quest_feedback_text.clear();
            }
        }
        if (!state_.armor_set_queue.empty()) {
            if (state_.armor_set_cooldown > 0) {
                state_.armor_set_cooldown--;
            } else {
                const size_t next_idx = state_.armor_set_queue.front();
                state_.armor_set_queue.erase(state_.armor_set_queue.begin());
                EquipPouchItem(h, 3, next_idx);
                state_.armor_set_cooldown = 4;
            }
        }

        // 1. Position
        std::array<float, 3> xyz{};
        bool got_pos = (state_.teleport_hold_ticks > 0);
        if (got_pos) {
            xyz = state_.teleport_target_xyz;
        } else {
            got_pos = totk_mem::ReadVec3(h, ds, totk_mem::kHashCurrentPos, totk_mem::kHashCurrentPosAlt, xyz);
            if (!got_pos || (std::abs(xyz[0]) < 0.1f && std::abs(xyz[1]) < 0.1f && std::abs(xyz[2]) < 0.1f)) {
                got_pos = totk_mem::ReadVec3(h, ds, totk_mem::kHashSavePos, totk_mem::kHashSavePosAlt, xyz);
            }
            if (!got_pos || (std::abs(xyz[0]) < 0.1f && std::abs(xyz[1]) < 0.1f && std::abs(xyz[2]) < 0.1f)) {
                got_pos = totk_mem::ReadVec3(h, ds, 0x8773f02dU, 0x6ac2686bU, xyz);
            }
        }
        if (got_pos) {
            state_.player_spawned = true;
            state_.pos_x = xyz[0];
            state_.pos_y = xyz[1];
            state_.pos_z = xyz[2];
            if (xyz[1] > 420.0f) state_.player_layer = 1; // Sky
            else if (xyz[1] < -120.0f) state_.player_layer = 2; // Depths
            else state_.player_layer = 0; // Surface
            if (!state_.manual_layer) state_.map_layer = state_.player_layer;

            double dx = state_.pos_x - state_.prev_x;
            double dz = state_.pos_z - state_.prev_z;
            if (dx * dx + dz * dz > 0.04) {
                state_.heading = std::atan2(dx, -dz) * 180.0 / 3.14159265358979323846;
                state_.prev_x = state_.pos_x;
                state_.prev_z = state_.pos_z;
            }
        } else {
            state_.player_spawned = true;
        }

        // 2. Hearts (Life, MaxLife, ExtraLife, BreakLife)
        s32 life = 0, max_life = 0, extra_life = 0, break_life = 0;
        if (totk_mem::ReadInt(h, ds, totk_mem::kHashLife, totk_mem::kHashLifeAlt, life, &state_.life_val_addr)) {
            state_.hearts_q = std::max<s64>(0, life);
            state_.hearts = state_.hearts_q / 4;
        }
        if (totk_mem::ReadInt(h, ds, totk_mem::kHashMaxLife, totk_mem::kHashMaxLifeAlt, max_life, &state_.max_life_val_addr)) {
            state_.max_hearts = std::clamp<s64>(max_life / 4, 3, 40);
        }
        if (totk_mem::ReadInt(h, ds, totk_mem::kHashExtraLife, totk_mem::kHashExtraLifeAlt, extra_life)) {
            state_.extra_hearts = std::clamp<s64>(extra_life / 4, 0, 20);
        }
        if (totk_mem::ReadInt(h, ds, totk_mem::kHashBreakLife, totk_mem::kHashBreakLifeAlt, break_life)) {
            state_.gloom_hearts = std::clamp<s64>((break_life + 3) / 4, 0, 40);
        }

        // 3. Stamina & Energy (Battery)
        float stamina = 0.0f, max_stamina = 0.0f;
        if (totk_mem::ReadFloat(h, ds, totk_mem::kHashStamina, totk_mem::kHashStaminaAlt, stamina)) {
            totk_mem::ReadFloat(h, ds, totk_mem::kHashMaxStamina, totk_mem::kHashMaxStaminaAlt, max_stamina);
            if (max_stamina < 1000.0f) max_stamina = 1000.0f;
            state_.stamina_wheels = std::clamp<s64>(static_cast<s64>(std::round(max_stamina / 1000.0f)), 1, 3);
            state_.stamina_pct = std::clamp<s64>(static_cast<s64>((stamina / max_stamina) * 100.0f), 0, 100);
        }

        // 3. Zone / Zonai Battery
        float energy = 0.0f, max_energy = 0.0f, extra_energy = 0.0f;
        const bool has_energy = totk_mem::ReadFloat(h, ds, totk_mem::kHashEnergy, totk_mem::kHashEnergyAlt, energy);
        const bool has_max_energy = totk_mem::ReadFloat(h, ds, totk_mem::kHashMaxEnergy, totk_mem::kHashMaxEnergyAlt, max_energy);
        totk_mem::ReadFloat(h, ds, totk_mem::kHashExtraEnergy, 0x583c53baU, extra_energy);
        if (!std::isfinite(extra_energy) || extra_energy < 0.0f) extra_energy = 0.0f;

        // In TOTK:
        // Link starts with 1 battery = 3 energy wells = 3000.0f energy.
        // Each upgrade purchased at the Crystal Refinery gives 1 well (1/3 battery = 1000.0f energy).
        // MaxEnergy stores total energy in increments of 1000.0f (1 well).
        // 25000.0f = 25 wells = 8 full green batteries + 1 well into 9th battery (9/16).
        // 27000.0f = 27 wells = 9 full batteries (9/16).
        s64 total_wells = 25; // Good default matching user's save (25000.0f)
        if (has_max_energy && max_energy >= 1000.0f) {
            total_wells = static_cast<s64>(std::round(max_energy / 1000.0f));
        } else if (has_energy && energy >= 1000.0f) {
            total_wells = static_cast<s64>(std::round(energy / 1000.0f));
        }

        s32 battery_up_num = -1;
        const bool has_up_num = totk_mem::ReadInt(h, ds, totk_mem::kHashBatteryUpNum, 0, battery_up_num);
        if (has_up_num && battery_up_num > 0 && battery_up_num <= 45) {
            total_wells = std::max<s64>(total_wells, static_cast<s64>(3 + battery_up_num));
        }

        total_wells = std::clamp<s64>(total_wells, 3, 48);
        const s64 total_batteries = std::clamp<s64>((total_wells + 2) / 3, 1, 16);

        state_.battery_total_cells = total_batteries;
        state_.battery_cells = total_batteries;
        state_.battery_max_segs = total_wells;

        const float total_capacity = static_cast<float>(total_wells * 1000);
        state_.battery_max_energy = total_capacity;

        if (has_energy && energy > 0.01f) {
            state_.battery_energy_val = energy;
            state_.battery_cur_segs = std::clamp<s64>(
                static_cast<s64>(std::round(energy / 1000.0f)),
                0, state_.battery_max_segs
            );
        } else {
            state_.battery_energy_val = total_capacity;
            state_.battery_cur_segs = state_.battery_max_segs;
        }

        static u64 s_last_logged_ds = 0;
        if (ds != s_last_logged_ds) {
            s_last_logged_ds = ds;
            TOTK_LOG("[TOTK_LIVE] ds=0x%llx has_e=%d e=%.0f max_e=%.0f wells=%lld tot_cells=%lld segs=%lld/%lld",
                static_cast<unsigned long long>(ds),
                has_energy ? 1 : 0, energy, max_energy,
                static_cast<long long>(total_wells),
                static_cast<long long>(state_.battery_total_cells),
                static_cast<long long>(state_.battery_cur_segs),
                static_cast<long long>(state_.battery_max_segs));
        }

        // 4. Rupees
        s32 rupees = 0;
        if (totk_mem::ReadInt(h, ds, totk_mem::kHashCurrentRupee, totk_mem::kHashRupeeAlt, rupees, &state_.rupee_val_addr)) {
            state_.rupees = std::max<s64>(0, rupees);
        }

        // 5. Arrows count
        std::vector<s32> arrow_stocks;
        if (totk_mem::ReadIntArray(h, ds, totk_mem::kHashPouchArrowStock, 0, arrow_stocks, 8) && !arrow_stocks.empty()) {
            s64 total_arrows = 0;
            for (s32 st : arrow_stocks) {
                if (st > 0 && st < 9999) total_arrows += st;
            }
            state_.arrows = total_arrows;
        }

        // 6. Pouch Inventory Arrays (rate-limited to 1Hz, or immediate on first poll)
        if (!state_.pouch_polled_once || (state_.pouch_poll_tick++ % 60) == 0) {
            state_.pouch_polled_once = true;
            PopulatePouchCategory(h, ds, 0,
                                  totk_mem::kHashPouchWeaponName,   totk_mem::kHashPouchWeaponNameAlt, 22, "Weapon_",
                                  totk_mem::kHashPouchWeaponLife,   totk_mem::kHashPouchWeaponLifeAlt, 78,
                                  totk_mem::kHashPouchWeaponFuse,   totk_mem::kHashPouchWeaponFuseAlt, -1,
                                  "");
            PopulatePouchCategory(h, ds, 1,
                                  totk_mem::kHashPouchBowName,      totk_mem::kHashPouchBowNameAlt,    12, "Weapon_Bow",
                                  totk_mem::kHashPouchBowLife,      totk_mem::kHashPouchBowLifeAlt,    50,
                                  0, 0, -1,
                                  "");
            PopulatePouchCategory(h, ds, 2,
                                  totk_mem::kHashPouchShieldName,   totk_mem::kHashPouchShieldNameAlt, 18, "Weapon_Shield",
                                  totk_mem::kHashPouchShieldLife,   totk_mem::kHashPouchShieldLifeAlt, 67,
                                  totk_mem::kHashPouchShieldFuse,   0, -1,
                                  "");
            PopulatePouchCategory(h, ds, 3,
                                  totk_mem::kHashPouchArmorName,    0, 9, "Armor_",
                                  0, 0, -1,
                                  0, 0, -1,
                                  "");
            PopulatePouchCategory(h, ds, 4,
                                  totk_mem::kHashPouchMaterialName, 0, 16, "Item_",
                                  totk_mem::kHashPouchMaterialStock,0, 60,
                                  0, 0, -1,
                                  "");
            PopulatePouchCategory(h, ds, 5,
                                  totk_mem::kHashPouchFoodName,     0, 14, "Item_Cook",
                                  totk_mem::kHashPouchFoodStock,    0, 57,
                                  0, 0, -1,
                                  "");
            PopulatePouchCategory(h, ds, 6,
                                  totk_mem::kHashPouchZonaiName,    0, 19, "SpObj_",
                                  totk_mem::kHashPouchZonaiStock,   0, 70,
                                  0, 0, -1,
                                  "");
            // Read Obj_KorokNuts from Key Items + Hestu pouch expansions to compute total Korok Seeds
            {
                std::vector<std::string> ki_names;
                std::vector<s32> ki_stocks;
                if (totk_mem::ReadString64Array(h, ds, totk_mem::kHashPouchKeyItemName, 0, ki_names, 64, -1, nullptr)) {
                    totk_mem::ReadIntArray(h, ds, totk_mem::kHashPouchKeyItemStock, 0, ki_stocks, 64, -1);
                    state_.pouch[7].clear();
                    for (size_t i = 0; i < ki_names.size(); ++i) {
                        if (ki_names[i].empty()) continue;
                        PouchEntry ke{};
                        ke.actor = ki_names[i];
                        ke.value = (i < ki_stocks.size() && ki_stocks[i] > 0) ? ki_stocks[i] : 1;
                        const auto* info = FindItemInfo(ke.actor.c_str());
                        ke.name_fr = LocalizedItemName(ke.actor, info);
                        ke.desc_fr = LocalizedItemDesc(ke.actor, info);
                        ke.icon = std::string("module:totk:icon/") + ke.actor;
                        state_.pouch[7].push_back(std::move(ke));
                    }
                    s32 bag_seeds = -1;
                    for (size_t i = 0; i < ki_names.size(); ++i) {
                        if (ki_names[i] == "Obj_KorokNuts") {
                            bag_seeds = (i < ki_stocks.size() && ki_stocks[i] >= 0) ? ki_stocks[i] : 0;
                            break;
                        }
                    }
                    if (bag_seeds >= 0) {
                        s32 spent = 0;
                        s32 w_cap = 0, b_cap = 0, s_cap = 0;
                        static constexpr int kWepCost[10] = {1, 2, 3, 5, 8, 12, 17, 25, 35, 45};
                        static constexpr int kBowCost[9]  = {1, 2, 3, 5, 8, 12, 17, 25, 35};
                        static constexpr int kShdCost[16] = {1, 2, 3, 4, 5, 10, 10, 10, 10, 10, 15, 15, 15, 15, 15, 20};
                        if (!totk_mem::ReadInt(h, ds, totk_mem::MurmurHash3_32("Pouch.Weapon.Capacity"), totk_mem::MurmurHash3_32("WeaponPorchStockNum"), w_cap)) {
                            totk_mem::ReadInt(h, ds, totk_mem::MurmurHash3_32("Pouch.Weapon.StockNum"), 0, w_cap);
                        }
                        if (w_cap < static_cast<s32>(state_.pouch[0].size())) w_cap = static_cast<s32>(state_.pouch[0].size());
                        if (w_cap > 9) {
                            for (int u = 0; u < std::min<int>(w_cap - 9, 10); ++u) spent += kWepCost[u];
                        }
                        if (!totk_mem::ReadInt(h, ds, totk_mem::MurmurHash3_32("Pouch.Bow.Capacity"), totk_mem::MurmurHash3_32("BowPorchStockNum"), b_cap)) {
                            totk_mem::ReadInt(h, ds, totk_mem::MurmurHash3_32("Pouch.Bow.StockNum"), 0, b_cap);
                        }
                        if (b_cap < static_cast<s32>(state_.pouch[1].size())) b_cap = static_cast<s32>(state_.pouch[1].size());
                        if (b_cap > 5) {
                            for (int u = 0; u < std::min<int>(b_cap - 5, 9); ++u) spent += kBowCost[u];
                        }
                        if (!totk_mem::ReadInt(h, ds, totk_mem::MurmurHash3_32("Pouch.Shield.Capacity"), totk_mem::MurmurHash3_32("ShieldPorchStockNum"), s_cap)) {
                            totk_mem::ReadInt(h, ds, totk_mem::MurmurHash3_32("Pouch.Shield.StockNum"), 0, s_cap);
                        }
                        if (s_cap < static_cast<s32>(state_.pouch[2].size())) s_cap = static_cast<s32>(state_.pouch[2].size());
                        if (s_cap > 4) {
                            for (int u = 0; u < std::min<int>(s_cap - 4, 16); ++u) spent += kShdCost[u];
                        }
                        state_.korok_total_live = std::clamp<s32>(bag_seeds + spent, 0, 1000);
                    }
                } else {
                    state_.pouch[7].clear();
                }
            }
            // Right-arm ability & Camera unlock status via direct IsGet.<Actor> GameData Bool flags + KeyItem fallback
            static constexpr const char* kAbilityKeyActors[6] = {
                "Obj_UltraHand",
                "Obj_OneTouchBond",
                "Obj_Tooreroof",
                "Obj_ReverseRecorder",
                "Obj_AutoBuilder",
                "Obj_Camera",
            };
            static constexpr u32 kAbilityIsGetHashes[6] = {
                0x8816dc32U, // IsGet.Obj_UltraHand
                0xa2e3b2aaU, // IsGet.Obj_OneTouchBond
                0xfcd13c80U, // IsGet.Obj_Tooreroof
                0x21eededeU, // IsGet.Obj_ReverseRecorder
                0x51330f2bU, // IsGet.Obj_AutoBuilder
                0xb8a1847fU, // IsGet.Obj_Camera
            };
            static u32 s_last_abil_mask = 0xFFFFFFFFU;
            u32 abil_mask = 0;
            for (int a = 0; a < 6; ++a) {
                bool is_get = false;
                if (!totk_mem::ReadBool(h, ds, kAbilityIsGetHashes[a], is_get) || !is_get) {
                    const char* req = kAbilityKeyActors[a];
                    for (const auto& ke : state_.pouch[7]) {
                        if (ke.actor == req) {
                            is_get = true;
                            break;
                        }
                    }
                }
                state_.ability_unlocked[static_cast<size_t>(a)] = is_get;
                if (is_get) abil_mask |= (1U << a);
            }
            if (abil_mask != s_last_abil_mask) {
                s_last_abil_mask = abil_mask;
                TOTK_LOG("[TOTK_ABIL_UNLOCK] mask=0x%02x [%d,%d,%d,%d,%d,%d]", abil_mask,
                         state_.ability_unlocked[0] ? 1 : 0,
                         state_.ability_unlocked[1] ? 1 : 0,
                         state_.ability_unlocked[2] ? 1 : 0,
                         state_.ability_unlocked[3] ? 1 : 0,
                         state_.ability_unlocked[4] ? 1 : 0,
                         state_.ability_unlocked[5] ? 1 : 0);
            }
        }

        // 7. Real-Time Equipped Gear Synchronization (every single frame from game RAM)
        const size_t active_buf_idx = static_cast<size_t>(std::clamp<s32>(totk_mem::ResolveActiveEquipBuf(h), 0, 1));
        // Active Weapon (IntArray 80, hash 0xb80e3dbb)
        std::vector<s32> eq_wpn_arr;
        s32 active_wi = -1;
        if (totk_mem::ReadIntArray(h, ds, 0xb80e3dbbU, 0, eq_wpn_arr, 4, 80) && !eq_wpn_arr.empty()) {
            active_wi = (active_buf_idx < eq_wpn_arr.size()) ? eq_wpn_arr[active_buf_idx] : eq_wpn_arr[0];
        }
        std::string direct_wpn;
        totk_mem::ReadString64(h, ds, totk_mem::kHashEquipWeaponName, totk_mem::kHashEquipWeaponAlt, direct_wpn);

        const PouchEntry* active_wpn_entry = nullptr;
        for (auto& entry : state_.pouch[0]) {
            bool is_eq = false;
            if (active_wi >= 0 && entry.slot_idx == active_wi) {
                is_eq = true;
            } else if (!direct_wpn.empty() && entry.actor == direct_wpn) {
                is_eq = true;
            }
            entry.equipped = is_eq;
            if (is_eq && !active_wpn_entry) {
                active_wpn_entry = &entry;
            }
        }
        if (active_wpn_entry) {
            state_.eq_weapon_actor = active_wpn_entry->actor;
            state_.eq_weapon_name = active_wpn_entry->name_fr;
            state_.eq_weapon_icon = active_wpn_entry->icon;
            state_.eq_weapon_life = active_wpn_entry->cur_life;
            state_.eq_weapon_fuse_actor = active_wpn_entry->fuse_actor;
            state_.eq_weapon_fuse_icon = active_wpn_entry->fuse_icon;
            state_.eq_weapon_max_life = active_wpn_entry->max_life;
            state_.eq_weapon_dur_pct = active_wpn_entry->dur_pct;
            state_.eq_weapon_is_breaking = active_wpn_entry->is_breaking ? 1 : 0;
            state_.eq_weapon_power = active_wpn_entry->total_power;
        } else if (!direct_wpn.empty()) {
            state_.eq_weapon_actor = direct_wpn;
            const auto* info = FindItemInfo(direct_wpn.c_str());
            state_.eq_weapon_name = GetFriendlyActorNameFr(direct_wpn, info);
            state_.eq_weapon_icon = GetItemIconPath(direct_wpn.c_str(), info, 0);
            state_.eq_weapon_power = totk_combat::GetEquipBasePerformance(direct_wpn.c_str());
            state_.eq_weapon_max_life = 30;
            state_.eq_weapon_life = 30;
            state_.eq_weapon_dur_pct = 100;
            state_.eq_weapon_is_breaking = 0;
            state_.eq_weapon_fuse_actor.clear();
            state_.eq_weapon_fuse_icon.clear();
        } else if (active_wi < 0) {
            state_.eq_weapon_actor.clear();
            state_.eq_weapon_name = "Aucune arme";
            state_.eq_weapon_icon.clear();
            state_.eq_weapon_life = 0;
            state_.eq_weapon_max_life = 0;
            state_.eq_weapon_dur_pct = 0;
            state_.eq_weapon_is_breaking = 0;
            state_.eq_weapon_fuse_actor.clear();
            state_.eq_weapon_fuse_icon.clear();
            state_.eq_weapon_power = 0;
        }
        if (active_wi != state_.last_active_wi) {
            state_.last_active_wi = active_wi;
            if (state_.inv_tab == 0) {
                for (size_t k = 0; k < state_.pouch[0].size(); ++k) {
                    if (state_.pouch[0][k].equipped) {
                        state_.inv_selected = static_cast<s64>(k);
                        if (state_.inv_selected < state_.inv_scroll) {
                            state_.inv_scroll = state_.inv_selected;
                            state_.inv_page = state_.inv_scroll / 4;
                        } else if (state_.inv_selected >= state_.inv_scroll + 4) {
                            state_.inv_scroll = state_.inv_selected - 3;
                            state_.inv_page = state_.inv_scroll / 4;
                        }
                        break;
                    }
                }
            }
        }

        // Active Bow (IntArray 51, hash 0x2cf18d2b)
        std::vector<s32> eq_bow_arr;
        s32 active_bi = -1;
        if (totk_mem::ReadIntArray(h, ds, 0x2cf18d2bU, 0, eq_bow_arr, 4, 51) && !eq_bow_arr.empty()) {
            active_bi = (active_buf_idx < eq_bow_arr.size()) ? eq_bow_arr[active_buf_idx] : eq_bow_arr[0];
        }
        std::string direct_bow;
        totk_mem::ReadString64(h, ds, totk_mem::kHashEquipBowName, totk_mem::kHashEquipBowAlt, direct_bow);

        const PouchEntry* active_bow_entry = nullptr;
        for (auto& entry : state_.pouch[1]) {
            bool is_eq = false;
            if (active_bi >= 0 && entry.slot_idx == active_bi) {
                is_eq = true;
            } else if (!direct_bow.empty() && entry.actor == direct_bow) {
                is_eq = true;
            }
            entry.equipped = is_eq;
            if (is_eq && !active_bow_entry) {
                active_bow_entry = &entry;
            }
        }
        if (active_bow_entry) {
            state_.eq_bow_actor = active_bow_entry->actor;
            state_.eq_bow_name = active_bow_entry->name_fr;
            state_.eq_bow_icon = active_bow_entry->icon;
            state_.eq_bow_life = active_bow_entry->cur_life;
            state_.eq_bow_max_life = active_bow_entry->max_life;
            state_.eq_bow_dur_pct = active_bow_entry->dur_pct;
            state_.eq_bow_is_breaking = active_bow_entry->is_breaking ? 1 : 0;
            state_.eq_bow_power = active_bow_entry->total_power;
        } else if (!direct_bow.empty()) {
            state_.eq_bow_actor = direct_bow;
            const auto* info = FindItemInfo(direct_bow.c_str());
            state_.eq_bow_name = GetFriendlyActorNameFr(direct_bow, info);
            state_.eq_bow_icon = GetItemIconPath(direct_bow.c_str(), info, 1);
            state_.eq_bow_power = totk_combat::GetEquipBasePerformance(direct_bow.c_str());
            state_.eq_bow_max_life = 30;
            state_.eq_bow_life = 30;
            state_.eq_bow_dur_pct = 100;
            state_.eq_bow_is_breaking = 0;
        } else if (active_bi < 0) {
            state_.eq_bow_actor.clear();
            state_.eq_bow_name = "Aucun arc";
            state_.eq_bow_icon.clear();
            state_.eq_bow_life = 0;
            state_.eq_bow_max_life = 0;
            state_.eq_bow_dur_pct = 0;
            state_.eq_bow_is_breaking = 0;
            state_.eq_bow_power = 0;
        }
        if (active_bi != state_.last_active_bi) {
            state_.last_active_bi = active_bi;
            if (state_.inv_tab == 1) {
                for (size_t k = 0; k < state_.pouch[1].size(); ++k) {
                    if (state_.pouch[1][k].equipped) {
                        state_.inv_selected = static_cast<s64>(k);
                        if (state_.inv_selected < state_.inv_scroll) {
                            state_.inv_scroll = state_.inv_selected;
                            state_.inv_page = state_.inv_scroll / 4;
                        } else if (state_.inv_selected >= state_.inv_scroll + 4) {
                            state_.inv_scroll = state_.inv_selected - 3;
                            state_.inv_page = state_.inv_scroll / 4;
                        }
                        break;
                    }
                }
            }
        }

        // Active Shield (IntArray 68, hash 0x350ad90e)
        std::vector<s32> eq_shd_arr;
        s32 active_si = -1;
        if (totk_mem::ReadIntArray(h, ds, 0x350ad90eU, 0, eq_shd_arr, 4, 68) && !eq_shd_arr.empty()) {
            active_si = (active_buf_idx < eq_shd_arr.size()) ? eq_shd_arr[active_buf_idx] : eq_shd_arr[0];
        }
        std::string direct_shd;
        totk_mem::ReadString64(h, ds, totk_mem::kHashEquipShieldName, totk_mem::kHashEquipShieldAlt, direct_shd);

        const PouchEntry* active_shd_entry = nullptr;
        for (auto& entry : state_.pouch[2]) {
            bool is_eq = false;
            if (active_si >= 0 && entry.slot_idx == active_si) {
                is_eq = true;
            } else if (!direct_shd.empty() && entry.actor == direct_shd) {
                is_eq = true;
            }
            entry.equipped = is_eq;
            if (is_eq && !active_shd_entry) {
                active_shd_entry = &entry;
            }
        }
        if (active_shd_entry) {
            state_.eq_shield_actor = active_shd_entry->actor;
            state_.eq_shield_name = active_shd_entry->name_fr;
            state_.eq_shield_icon = active_shd_entry->icon;
            state_.eq_shield_life = active_shd_entry->cur_life;
            state_.eq_shield_fuse_actor = active_shd_entry->fuse_actor;
            state_.eq_shield_fuse_icon = active_shd_entry->fuse_icon;
            state_.eq_shield_max_life = active_shd_entry->max_life;
            state_.eq_shield_dur_pct = active_shd_entry->dur_pct;
            state_.eq_shield_is_breaking = active_shd_entry->is_breaking ? 1 : 0;
            state_.eq_shield_guard = active_shd_entry->total_power;
        } else if (!direct_shd.empty()) {
            state_.eq_shield_actor = direct_shd;
            const auto* info = FindItemInfo(direct_shd.c_str());
            state_.eq_shield_name = GetFriendlyActorNameFr(direct_shd, info);
            state_.eq_shield_icon = GetItemIconPath(direct_shd.c_str(), info, 2);
            state_.eq_shield_guard = totk_combat::GetEquipBasePerformance(direct_shd.c_str());
            state_.eq_shield_max_life = 30;
            state_.eq_shield_life = 30;
            state_.eq_shield_dur_pct = 100;
            state_.eq_shield_is_breaking = 0;
            state_.eq_shield_fuse_actor.clear();
            state_.eq_shield_fuse_icon.clear();
        } else if (active_si < 0) {
            state_.eq_shield_actor.clear();
            state_.eq_shield_name = "Aucun bouclier";
            state_.eq_shield_icon.clear();
            state_.eq_shield_life = 0;
            state_.eq_shield_max_life = 0;
            state_.eq_shield_dur_pct = 0;
            state_.eq_shield_is_breaking = 0;
            state_.eq_shield_fuse_actor.clear();
            state_.eq_shield_fuse_icon.clear();
            state_.eq_shield_guard = 0;
        }
        if (active_si != state_.last_active_si) {
            state_.last_active_si = active_si;
            if (state_.inv_tab == 2) {
                for (size_t k = 0; k < state_.pouch[2].size(); ++k) {
                    if (state_.pouch[2][k].equipped) {
                        state_.inv_selected = static_cast<s64>(k);
                        if (state_.inv_selected < state_.inv_scroll) {
                            state_.inv_scroll = state_.inv_selected;
                            state_.inv_page = state_.inv_scroll / 4;
                        } else if (state_.inv_selected >= state_.inv_scroll + 4) {
                            state_.inv_scroll = state_.inv_selected - 3;
                            state_.inv_page = state_.inv_scroll / 4;
                        }
                        break;
                    }
                }
            }
        }

        // Active Armor: Head=44 (0xc88d0a1e), Upper=45 (0x632017b5), Lower=43 (0x94ce9bbf)
        static constexpr u32 kArmorIdxHashes[3] = {0xc88d0a1eU, 0x632017b5U, 0x94ce9bbfU};
        static constexpr int kArmorSchemas[3] = {44, 45, 43};
        static constexpr u32 kHashEquipArmor[3] = {0xc10af0d8U, 0xecdef5f9U, 0x26a351cdU};
        for (int part = 0; part < 3; ++part) {
            std::vector<s32> eq_arm_arr;
            s32 ai = -1;
            if (totk_mem::ReadIntArray(h, ds, kArmorIdxHashes[part], 0, eq_arm_arr, 4, kArmorSchemas[part]) && !eq_arm_arr.empty()) {
                ai = (active_buf_idx < eq_arm_arr.size()) ? eq_arm_arr[active_buf_idx] : eq_arm_arr[0];
            }
            std::string direct_arm;
            totk_mem::ReadString64(h, ds, kHashEquipArmor[part], 0, direct_arm);

            std::string matched_actor;
            if (ai >= 0) {
                for (const auto& it : state_.pouch[3]) {
                    if (it.slot_idx == ai) {
                        matched_actor = it.actor;
                        break;
                    }
                }
            }
            if (matched_actor.empty() && !direct_arm.empty()) {
                matched_actor = direct_arm;
            }
            state_.eq_armor_actor[part] = matched_actor;
        }
        for (size_t k = 0; k < state_.pouch[3].size(); ++k) {
            auto& it = state_.pouch[3][k];
            const auto* info = FindItemInfo(it.actor.c_str());
            const int part = GetArmorSlotKind(it.actor, info);
            it.equipped = (!state_.eq_armor_actor[part].empty() && it.actor == state_.eq_armor_actor[part]);
        }

        // Zonaite count
        for (const auto& m : state_.pouch[4]) {
            if (m.actor == "Item_Ore_L") {
                state_.zonaite = m.value;
                break;
            }
        }

// Eliminated 1Hz log spam per zero-spam constraint

        // 8. Active ability & Purah Pad Sensor sync from game
        s32 cur_ability_val = 0;
        if (totk_mem::ReadEnum(h, ds, totk_mem::kHashAbility, cur_ability_val, &state_.ability_val_addr)) {
            for (size_t a = 0; a < totk_mem::kAbilityValues.size(); ++a) {
                if (totk_mem::kAbilityValues[a] == cur_ability_val) {
                    state_.active_ability = static_cast<s64>(a);
                    break;
                }
            }
        }
        s32 sensor_val = 0;
        if (totk_mem::ReadEnum(h, ds, kHashPurahSensorMode, sensor_val)) {
            state_.purah_sensor_mode_val = sensor_val;
        }
        std::string sensor_actor;
        if (totk_mem::ReadString64(h, ds, kHashPurahSensorActor, 0, sensor_actor) && !sensor_actor.empty()) {
            state_.purah_sensor_actor = sensor_actor;
        }

        // 9. Round-robin quest step poller (32 quests per tick for fast complete sync)
        for (int qstep = 0; qstep < 64; ++qstep) {
            const size_t qi = state_.quest_poll_cursor;
            state_.quest_poll_cursor = (state_.quest_poll_cursor + 1) % totk_data::kQuestCount;
            const auto& q = totk_data::kQuests[qi];
            if (!q.id || q.id[0] == '\0') continue;

            char step_key[80];
            std::snprintf(step_key, sizeof(step_key), "Step_%s", q.id);
            const u32 step_hash = totk_mem::MurmurHash3_32(step_key);
            s32 step_val = 0;
            const bool eok = totk_mem::ReadEnum(h, ds, step_hash, step_val);
            if (eok) {
                const bool is_done =
                    (step_val == 1275749364 || step_val == 787186999 ||
                     step_val == -1327294788 || step_val == -1716123005 ||
                     step_val == 1654019904 || step_val == -42152721 ||
                     step_val == 5 || step_val == 6);
                const bool is_undiscovered =
                    (step_val == 0 || step_val == -1919507771 ||
                     step_val == 1471695344 || step_val == 398436934 ||
                     step_val == -1225859575 || step_val == 2117934662 || step_val == -332718293);
                if (is_done) {
                    state_.quest_cache[qi].priority = 2; // TERMINÉE
                    state_.quest_cache[qi].status_label = "TERMINÉE";
                    state_.quest_cache[qi].status_col = "#FF3CE8B5";
                    state_.quest_cache[qi].name_col = "#FFA6D8C8";
                } else if (is_undiscovered) {
                    state_.quest_cache[qi].priority = 1; // NON DÉCOUVERTE
                    state_.quest_cache[qi].status_label = "NON DÉCOUVERTE";
                    state_.quest_cache[qi].status_col = "#FF8A98A4";
                    state_.quest_cache[qi].name_col = "#FFB6C0C8";
                } else {
                    state_.quest_cache[qi].priority = 0; // EN COURS
                    state_.quest_cache[qi].status_label = "EN COURS";
                    state_.quest_cache[qi].status_col = "#FFFFD43F";
                    state_.quest_cache[qi].name_col = "#FFF8F3E0";
                }
            } else {
                state_.quest_cache[qi].priority = 1; // NON DÉCOUVERTE
                state_.quest_cache[qi].status_label = "NON DÉCOUVERTE";
                state_.quest_cache[qi].status_col = "#FF8A98A4";
                state_.quest_cache[qi].name_col = "#FFB6C0C8";
            }
        }

        // 10. Round-robin warp marker unlock poller (128 markers per tick -> full sweep in 4 ticks)
        for (int mstep = 0; mstep < 128; ++mstep) {
            const size_t mi = state_.marker_poll_cursor;
            state_.marker_poll_cursor = (state_.marker_poll_cursor + 1) % totk_data::kMarkerCount;
            if (mi >= state_.marker_unlocked.size()) continue;
            const auto& m = totk_data::kMarkers[mi];
            bool unlocked = false;
            if (m.id && m.id[0] != '\0') {
                const u32 id_hash = totk_mem::MurmurHash3_32(m.id);
                if (const auto* wf = totk_data::FindWarpFlag(id_hash)) {
                    if (wf->flag_type == 1) { // Shrine (Struct[43] 0xee7517dc + Struct[378] 0x7b2631f0)
                        unlocked = totk_mem::IsShrineUnlocked(h, ds, wf);
                    } else if (wf->flag_type == 2) { // Lightroot (Enum)
                        s32 v = 0;
                        if (totk_mem::ReadEnum(h, ds, wf->gd_hash, v)) {
                            unlocked = (static_cast<u32>(v) == 0x1818ec02U); // Open
                        }
                    } else if (wf->flag_type == 3 || wf->flag_type == 4) { // Tower / LargeDungeon (Bool)
                        bool b = false;
                        if (totk_mem::ReadBool(h, ds, wf->gd_hash, b)) {
                            unlocked = b;
                        }
                    }
                }
            }
            state_.marker_unlocked[mi] = unlocked ? 1 : 0;
        }
        // 10b. Round-robin Hyrule Compendium PictureBookData.<Actor>.State poller (130 entries/tick -> full sweep in 4 ticks)
        for (int cstep = 0; cstep < 130; ++cstep) {
            const size_t ci = state_.comp_poll_cursor;
            state_.comp_poll_cursor = (state_.comp_poll_cursor + 1) % totk_extra::kCompendiumCount;
            s32 pval = 0;
            uint8_t pst = 0;
            if (totk_mem::ReadEnum(h, ds, totk_extra::kCompendium[ci].pb_state_hash, pval)) {
                // MurmurHash3 of PictureBookData state enum names:
                // Unopened=0x8d96a2c5, TakePhoto=0x9a1f74ec, Buy=0xbedf2a35
                const u32 uv = static_cast<u32>(pval);
                if (uv == 0x9a1f74ecU) pst = 1;       // TakePhoto (photo prise / objet obtenu)
                else if (uv == 0xbedf2a35U) pst = 2;  // Buy (photo achetée)
                else if (uv != 0U && uv != 0x8d96a2c5U) pst = 1;
            }
            state_.comp_state[ci] = pst;
        }
        {
            static int s_comp_dbg_ticks = 0;
            if (state_.hearts > 0 && ++s_comp_dbg_ticks == 120 && h.log) {
                int c0 = 0, c1 = 0, c2 = 0, rf = 0;
                u32 samp[4]{};
                int ns = 0;
                for (size_t ci = 0; ci < totk_extra::kCompendiumCount; ++ci) {
                    s32 pv = 0;
                    if (!totk_mem::ReadEnum(h, ds, totk_extra::kCompendium[ci].pb_state_hash, pv)) { ++rf; continue; }
                    const u32 u = static_cast<u32>(pv);
                    bool found = false;
                    for (int s = 0; s < ns; ++s) if (samp[s] == u) found = true;
                    if (!found && ns < 4) samp[ns++] = u;
                    if (state_.comp_state[ci] == 0) ++c0; else if (state_.comp_state[ci] == 1) ++c1; else ++c2;
                }
                char lb[200];
                std::snprintf(lb, sizeof(lb), "COMPENDIUM unopened=%d photo=%d buy=%d readfail=%d vals=%08x,%08x,%08x,%08x",
                              c0, c1, c2, rf, samp[0], samp[1], samp[2], samp[3]);
                h.log(h.userdata, EDEN_DSMOD_LOG_INFO, lb);
            }
        }
        static bool s_shrine_dbg = false;
        static int s_shrine_dbg_ticks = 0;
        if (state_.hearts > 0 && std::abs(state_.pos_x) > 0.5) ++s_shrine_dbg_ticks;
        if (!s_shrine_dbg && s_shrine_dbg_ticks >= 90 && h.log) {
            s_shrine_dbg = true;
            int open_cnt = 0, enter_cnt = 0, clear_cnt = 0, active_cnt = 0;
            int appear_cnt = 0, hid_cnt = 0, other_cnt = 0, miss_cnt = 0, unl_total = 0;
            std::string samp;
            for (size_t i = 0; i < totk_data::kMarkerCount; ++i) {
                const auto& m = totk_data::kMarkers[i];
                if (m.kind != totk_data::KIND_SHRINE || !m.id) continue;
                const auto* wf = totk_data::FindWarpFlag(totk_mem::MurmurHash3_32(m.id));
                u32 u1 = 0, u2 = 0;
                const bool is_unl = totk_mem::IsShrineUnlocked(h, ds, wf, &u1, &u2);
                if (is_unl) unl_total++;
                if (u1 == 0) miss_cnt++;
                else if (u1 == 0x1818ec02U) open_cnt++;
                else if (u1 == 0x7e731eeeU) enter_cnt++;
                else if (u1 == 0x62965740U) clear_cnt++;
                else if (u1 == 0x7698141cU) appear_cnt++;
                else if (u1 == 0x04a35d72U) hid_cnt++;
                else {
                    other_cnt++;
                    if (samp.size() < 90) {
                        char b[32];
                        std::snprintf(b, sizeof(b), "%s=0x%x ", m.id, u1);
                        samp += b;
                    }
                }
                if (u2 == 0x5d07718eU) active_cnt++;
            }
            char lbuf[256];
            std::snprintf(lbuf, sizeof(lbuf), "[TOTK_SHRINES] unl=%d/152 (open=%d enter=%d clear=%d act378=%d app=%d hid=%d oth=%d miss=%d) [%s]",
                          unl_total, open_cnt, enter_cnt, clear_cnt, active_cnt, appear_cnt, hid_cnt, other_cnt, miss_cnt, samp.c_str());
            h.log(h.userdata, EDEN_DSMOD_LOG_INFO, lbuf);
        }

        const bool ready_world = (state_.hearts > 0 &&
                                  (std::abs(state_.pos_x) > 0.5 || std::abs(state_.pos_z) > 0.5));
        state_.gamedata_ready = (ds != 0);
        static int s_outworld_ticks = 0;
        if (ready_world) {
            state_.inworld_ticks = std::min(state_.inworld_ticks + 1, 100);
            s_outworld_ticks = 0;
            if (state_.inworld_ticks >= 20) {
                state_.in_world = true;
            }
        } else if (!state_.in_world) {
            state_.inworld_ticks = 0;
        } else if (state_.hearts <= 0) {
            if (++s_outworld_ticks >= 180) {
                state_.in_world = false;
                state_.inworld_ticks = 0;
            }
        } else {
            s_outworld_ticks = 0;
        }
        const bool in_world = state_.in_world;

        // 11. Round-robin Major Boss defeated poller (64 bosses per tick)
        for (size_t bstep = 0; bstep < 64 && totk_boss::kBossCount > 0; ++bstep) {
            const size_t bi = state_.boss_poll_cursor;
            state_.boss_poll_cursor = (state_.boss_poll_cursor + 1) % totk_boss::kBossCount;
            bool defeated = false;
            if (totk_mem::ReadBool64Key(h, ds, totk_boss::kBosses[bi].hash_id, defeated, in_world && bstep == 0)) {
                state_.boss_defeated[bi] = defeated ? 1 : 0;
            }
        }
        // 11b. Round-robin Korok found poller (64 koroks per tick -> ~15 ticks for all 900)
        static int s_korok_dbg = 0;
        static u32 s_carry_809_eval = 0;
        static bool s_carry_809_ok = false;
        if (!in_world) s_korok_dbg = 0;
        for (size_t kstep = 0; kstep < 64 && totk_korok::kKorokHashCount > 0; ++kstep) {
            const size_t ki = state_.korok_poll_cursor;
            state_.korok_poll_cursor = (state_.korok_poll_cursor + 1) % totk_korok::kKorokHashCount;
            const auto& kf_entry = totk_korok::kKorokFlags[ki];
            bool found = false;
            bool read_ok = false;
            if (kf_entry.is_carry) {
                s32 eval = 0;
                if (totk_mem::ReadEnum(h, ds, kf_entry.hash, eval)) {
                    read_ok = true;
                    found = (static_cast<u32>(eval) == totk_korok::kCarryClearEnum);
                    if (ki == 808) {
                        s_carry_809_ok = true;
                        s_carry_809_eval = static_cast<u32>(eval);
                    }
                }
            } else {
                read_ok = totk_mem::ReadBool(h, ds, kf_entry.hash, found);
            }
            if (read_ok && ki < state_.korok_found.size()) {
                state_.korok_found[ki] = found ? 1 : 0;
            }
        }
        if (in_world && s_korok_dbg < 3 && (state_.korok_poll_cursor < 64)) {
            s_korok_dbg++;
            int kf = 0, cf = 0, bm = 0, seeds = 0;
            for (size_t k = 0; k < state_.korok_found.size(); ++k) {
                if (state_.korok_found[k]) {
                    kf++;
                    if (totk_korok::kKorokFlags[k].is_carry) cf++;
                    seeds += totk_korok::kKorokFlags[k].is_carry ? 2 : 1;
                }
            }
            for (size_t b = 0; b < state_.boss_defeated.size(); ++b) if (state_.boss_defeated[b]) bm++;
            TOTK_LOG("[TOTK_KOROK_DIAG] build=%s korok_found=%d (carry=%d) seeds=%d c809=%d:0x%08x boss_def=%d bag_tot=%d",
                     state_.game_version.c_str(), kf, cf, seeds, s_carry_809_ok ? 1 : 0, s_carry_809_eval, bm, state_.korok_total_live);
        }

        // 12. Sages, Weather/Time/Temp/Stealth & Active Food Buff
        const bool sage_cd_active = (state_.SageCooldownRemMs() > 0);
        for (int s = 0; s < 5; ++s) {
            bool b_get = false, b_sum = false;
            if (totk_mem::ReadBool(h, ds, totk_mem::kHashSageGet[s], b_get)) state_.sage_got[s] = b_get;
            if (state_.sage_lock_ticks[s] > 0) {
                --state_.sage_lock_ticks[s];
            } else if (!sage_cd_active && totk_mem::ReadBool(h, ds, totk_mem::kHashSageSummon[s], b_sum)) {
                state_.sage_summon[s] = b_sum;
            }
        }
        {
            // Poll live Sage skill recharge timers from CompanionMgr (arr[0x16]):
            // 1.0.0: slot0=0x150, stride=0x100, rem=+0xD4, max=+0xD8; 1.2.0/1.2.1: slot0=0x168, stride=0x120, rem=+0xE0, max=+0xE4
            u64 cm = 0, slot0 = 0, stride = 0;
            cm = totk_mem::FindCompanionMgr(h, &slot0, &stride);
            if (cm != state_.cached_sage_cm || slot0 != state_.cached_sage_slot0 || stride != state_.cached_sage_stride) {
                state_.cached_sage_cm = cm;
                state_.cached_sage_slot0 = slot0;
                state_.cached_sage_stride = stride;
                state_.cached_sage_slots.fill(-1);
                if (cm) {
                    for (int s = 0; s < 5; ++s) {
                        state_.cached_sage_slots[s] = totk_mem::FindCompanionSlotForSage(h, cm, slot0, stride, s);
                    }
                }
            }
            if (cm && stride > 0) {
                const u64 rem_off = (stride == 0x100ULL) ? 0xD4ULL : 0xE0ULL;
                // [entry + 0x10] holds the initial cooldown duration written once by OneShotSetSageSkillCoolTime
                // (entry + rem_off + 4 is only prev_frame_rem from stp s0,s1!).
                const u64 max_off = 0x10ULL;
                for (int s = 0; s < 5; ++s) {
                    const int slot = state_.cached_sage_slots[s];
                    float rem_f = 0.0f, max_f = 0.0f;
                    if (slot >= 0 && slot < 5 && state_.sage_got[s] && state_.sage_summon[s]) {
                        const u64 entry = cm + slot0 + static_cast<u64>(slot) * stride;
                        if (ReadGuest(h, entry + rem_off, rem_f) && std::isfinite(rem_f) &&
                            rem_f > 0.05f && rem_f <= 3600.0f) {
                            if (!ReadGuest(h, entry + max_off, max_f) || !std::isfinite(max_f) ||
                                max_f < rem_f || max_f > 3600.0f) {
                                max_f = rem_f;
                            }
                            const float prev_rem = state_.sage_skill_rem[s];
                            // New recharge cycle (or higher peak) -> reset/update latched max; never shrink max while counting down
                            if (prev_rem <= 0.05f || rem_f > prev_rem + 0.25f) {
                                state_.sage_skill_max[s] = std::max(rem_f, max_f);
                                TOTK_LOG("[TOTK_SAGE_CD] start s=%d slot=%d rem=%.2f max10=%.2f",
                                         s, slot, static_cast<double>(rem_f), static_cast<double>(state_.sage_skill_max[s]));
                            } else {
                                state_.sage_skill_max[s] = std::max({state_.sage_skill_max[s], rem_f, max_f});
                            }
                            state_.sage_skill_rem[s] = rem_f;
                        } else {
                            state_.sage_skill_rem[s] = 0.0f;
                            state_.sage_skill_max[s] = 0.0f;
                        }
                    } else {
                        state_.sage_skill_rem[s] = 0.0f;
                        state_.sage_skill_max[s] = 0.0f;
                    }
                }
            } else {
                // Fallback: read Sage UI recharge timers directly from GameDataMgr flags (works on 1.4.3+ even if CompanionMgr layout differs)
                static const char* const kSageFlagKeys[5] = {"Wind", "Fire", "Water", "Electric", "Soul"};
                for (int s = 0; s < 5; ++s) {
                    if (state_.sage_got[s] && state_.sage_summon[s]) {
                        char min_key[64], sec_key[64];
                        std::snprintf(min_key, sizeof(min_key), "PlayerStatus.Companion.%s.ForUI.RemainingMinute", kSageFlagKeys[s]);
                        std::snprintf(sec_key, sizeof(sec_key), "PlayerStatus.Companion.%s.ForUI.RemainingSecond", kSageFlagKeys[s]);
                        s32 mn = 0, sc = 0;
                        const bool ok_m = totk_mem::ReadInt(h, ds, totk_mem::MurmurHash3_32(min_key), 0, mn);
                        const bool ok_s = totk_mem::ReadInt(h, ds, totk_mem::MurmurHash3_32(sec_key), 0, sc);
                        const float rem_f = (ok_m && ok_s && mn >= 0 && sc >= 0) ? static_cast<float>(mn * 60 + sc) : 0.0f;
                        if (rem_f > 0.05f && rem_f <= 3600.0f) {
                            const float prev_rem = state_.sage_skill_rem[s];
                            if (prev_rem <= 0.05f || rem_f > prev_rem + 1.0f) {
                                state_.sage_skill_max[s] = rem_f;
                            } else {
                                state_.sage_skill_max[s] = std::max(state_.sage_skill_max[s], rem_f);
                            }
                            state_.sage_skill_rem[s] = rem_f;
                        } else {
                            state_.sage_skill_rem[s] = 0.0f;
                            state_.sage_skill_max[s] = 0.0f;
                        }
                    } else {
                        state_.sage_skill_rem[s] = 0.0f;
                        state_.sage_skill_max[s] = 0.0f;
                    }
                }
            }
        }
        {
            s32 eff = 0, lvl = 0, tsec = 0;
            if (!totk_mem::ReadEnum(h, ds, totk_mem::kHashBuffEffect, eff)) {
                totk_mem::ReadEnum(h, ds, totk_mem::kHashBuffEffectAlt, eff);
            }
            totk_mem::ReadInt(h, ds, totk_mem::kHashBuffLevel, 0, lvl);
            totk_mem::ReadInt(h, ds, totk_mem::kHashBuffTime, 0, tsec);
            state_.active_buff_hash = static_cast<u32>(eff);
            state_.active_buff_lvl = lvl;
            state_.active_buff_time = tsec;
        }
        {
            const std::array<float, 3> cur_xyz = {
                static_cast<float>(state_.pos_x), static_cast<float>(state_.pos_y), static_cast<float>(state_.pos_z)
            };
            bool sneak_bb = state_.world_sneak;
            totk_mem::ReadWorldEnv(h, ds, cur_xyz, state_.world_hour, state_.world_weather, state_.world_temp, sneak_bb, in_world, &state_.world_forecast);
            state_.world_sneak = sneak_bb;

            // Compute smooth Stealth / Noise gauge (0..100) from real movement speed (m/s) + crouch + Stealth gear/elixir
            static auto s_prev_tp = std::chrono::steady_clock::now();
            const auto now_tp = std::chrono::steady_clock::now();
            const double dt = std::chrono::duration<double>(now_tp - s_prev_tp).count();
            s_prev_tp = now_tp;

            double speed_mps = 0.0;
            if (state_.has_prev_noise && dt > 0.005 && dt < 1.5) {
                const double dx = state_.pos_x - state_.prev_noise_x;
                const double dz = state_.pos_z - state_.prev_noise_z;
                const double step_dist = std::sqrt(dx * dx + dz * dz);
                if (step_dist < 40.0) { // ignore teleports
                    speed_mps = step_dist / dt;
                }
            }
            state_.prev_noise_x = state_.pos_x;
            state_.prev_noise_z = state_.pos_z;
            state_.has_prev_noise = true;

            int stealth_lvl = 0;
            for (const auto& ar : state_.pouch[3]) {
                if (ar.equipped && ar.has_bonus && ar.bonus_icon.find("QuietnessUp") != std::string::npos) {
                    stealth_lvl++;
                }
            }
            if (state_.active_buff_hash == 0x74141898U && state_.active_buff_time > 0) {
                stealth_lvl += std::max(1, state_.active_buff_lvl);
            }
            // Calibrated to TotK world speed: ~0 m/s idle (6%), ~2.5 m/s walk (36%), ~5.5 m/s run (68%), ~8.5+ m/s sprint (98%)
            double raw_noise = (speed_mps > 0.20) ? std::min(100.0, 10.0 + speed_mps * 10.5) : 6.0;
            if (state_.world_sneak) raw_noise *= 0.48;
            if (stealth_lvl > 0) {
                raw_noise *= std::max(0.35, 1.0 - 0.18 * static_cast<double>(std::min(3, stealth_lvl)));
            }
            raw_noise = std::clamp(raw_noise, 4.0, 100.0);
            const double alpha = (raw_noise > state_.world_noise_pct) ? 0.60 : 0.25;
            state_.world_noise_pct = state_.world_noise_pct * (1.0 - alpha) + raw_noise * alpha;
        }
    }

    void PublishAll(const EdenDsmodHostApi& h) {
        if (!h.publish_i64 || !h.publish_f64 || !h.publish_text) {
            return;
        }
        EnsureLocaleLoaded(h);
        PublishUiStrings(h);
        PublishBootState(h);

        // Controller Pulse Simulation for Equipment & Fast Travel Warp
        s64 pulse_gate = 0;
        s64 pulse_menu = 0;
        s64 pulse_minus = 0;
        s64 pulse_a = 0;
        s64 pulse_b = 0;
        s64 pulse_dright = 0;
        s64 pulse_l = 0;
        s64 pulse_zr = 0;
        s64 pulse_dup = 0;
        if (state_.ability_launch_ticks > 0) {
            pulse_l = 1;
            pulse_gate = 1;
            --state_.ability_launch_ticks;
        }
        if (state_.arrow_combo_ticks > 0) {
            pulse_zr = 1;
            if (state_.arrow_combo_ticks <= 34 && state_.arrow_combo_ticks >= 24) {
                pulse_dup = 1;
            }
            pulse_gate = 1;
            --state_.arrow_combo_ticks;
        }
        state_.equip_seq_step = 0;
        state_.equip_seq_tick = 0;
        state_.warp_seq_step = 0;
        state_.warp_seq_tick = 0;

        h.publish_i64(h.userdata, "totk.pulse_gate", pulse_gate);
        h.publish_i64(h.userdata, "totk.pulse_menu", pulse_menu);
        h.publish_i64(h.userdata, "totk.pulse_minus", pulse_minus);
        h.publish_i64(h.userdata, "totk.pulse_a", pulse_a);
        h.publish_i64(h.userdata, "totk.pulse_b", pulse_b);
        h.publish_i64(h.userdata, "totk.pulse_dright", pulse_dright);
        h.publish_i64(h.userdata, "totk.pulse_l", pulse_l);
        h.publish_i64(h.userdata, "totk.pulse_zr", pulse_zr);
        h.publish_i64(h.userdata, "totk.pulse_dup", pulse_dup);

        h.publish_i64(h.userdata, "totk.live_connected", state_.live_connected ? 1 : 0);
        h.publish_i64(h.userdata, "totk.player_spawned", state_.player_spawned ? 1 : 0);

        // Map telemetry
        if (!state_.prefs_loaded) {
            LoadPrefs();
            state_.prefs_loaded = true;
        }
        char buf[256];
        state_.player_spawned = true;
        h.publish_f64(h.userdata, "totk.map.x", state_.pos_x);
        h.publish_f64(h.userdata, "totk.map.y", -state_.pos_z);
        h.publish_f64(h.userdata, "totk.map.z", state_.pos_y);
        h.publish_f64(h.userdata, "totk.map.heading", state_.heading);
        h.publish_i64(h.userdata, "totk.map.layer", state_.map_layer);
        h.publish_i64(h.userdata, "totk.map.player_layer", state_.player_layer);
        h.publish_i64(h.userdata, "totk.map.valid", 1);
  h.publish_i64(h.userdata, "totk.map.never", 0);
        h.publish_i64(h.userdata, "totk.map.filters_open", state_.map_filters_open ? 1 : 0);

        const double vr_half = 750.0;
        const double map_cx = state_.map_focus_active ? state_.map_focus_x : state_.pos_x;
        const double map_cy = state_.map_focus_active ? state_.map_focus_y : -state_.pos_z;
        if (state_.map_focus_active && ++state_.map_focus_ticks > 12) {
            state_.map_focus_active = false;
            state_.map_focus_ticks = 0;
        }
        h.publish_f64(h.userdata, "totk.map.view_x0", map_cx - vr_half);
        h.publish_f64(h.userdata, "totk.map.view_y0", map_cy - vr_half);
        h.publish_f64(h.userdata, "totk.map.view_x1", map_cx + vr_half);
        h.publish_f64(h.userdata, "totk.map.view_y1", map_cy + vr_half);
        h.publish_i64(h.userdata, "totk.map.reset_seq", state_.map_reset_seq);

        // Quest Pin & Custom User POIs
        const bool qpin_vis = state_.quest_pin_active && (state_.map_layer == state_.quest_pin_layer);
        h.publish_i64(h.userdata, "totk.map.quest_pin.vis", qpin_vis ? 1 : 0);
        h.publish_f64(h.userdata, "totk.map.quest_pin.x", state_.quest_pin_x);
        h.publish_f64(h.userdata, "totk.map.quest_pin.y", state_.quest_pin_y);
        h.publish_text(h.userdata, "totk.map.quest_pin.icon", qpin_vis ? "module:totk:ui/pin_quest" : "");
        for (size_t pi = 0; pi < 8; ++pi) {
            char kp_v[32], kp_x[32], kp_y[32], kp_i[32];
            std::snprintf(kp_v, sizeof(kp_v), "totk.map.pin.%zu.vis", pi);
            std::snprintf(kp_x, sizeof(kp_x), "totk.map.pin.%zu.x", pi);
            std::snprintf(kp_y, sizeof(kp_y), "totk.map.pin.%zu.y", pi);
            std::snprintf(kp_i, sizeof(kp_i), "totk.map.pin.%zu.icon", pi);
            if (pi < state_.custom_pins.size() && state_.custom_pins[pi].layer == state_.map_layer) {
                h.publish_i64(h.userdata, kp_v, 1);
                h.publish_f64(h.userdata, kp_x, state_.custom_pins[pi].x);
                h.publish_f64(h.userdata, kp_y, state_.custom_pins[pi].y);
                h.publish_text(h.userdata, kp_i, "module:totk:ui/pin_custom");
            } else {
                h.publish_i64(h.userdata, kp_v, 0);
                h.publish_f64(h.userdata, kp_x, 0.0);
                h.publish_f64(h.userdata, kp_y, 0.0);
                h.publish_text(h.userdata, kp_i, "");
            }
        }
        h.publish_i64(h.userdata, "totk.map.pin_mode", state_.pin_mode ? 1 : 0);
        const auto& ui_map = totk_i18n::GetUiStrings(state_.ui_lang);
        h.publish_text(h.userdata, "totk.map.pin_btn_text", state_.pin_mode ? ui_map.map_pin_on : ui_map.map_pin_off);
        const char* pin_hint = Tr(
            "MODE REPÈRE ACTIF : Touchez la carte pour poser / retirer",
            "PIN MODE ON: Tap map to place / remove a pin",
            "PIN-MODUS AN: Karte antippen zum Setzen / Entfernen",
            "MODO MARCA ON: Toca el mapa para poner / quitar",
            "MODO SEGNO ON: Tocca la mappa per mettere / togliere",
            "PINMODUS AAN: Tik op de kaart om te plaatsen / wissen");
        h.publish_text(h.userdata, "totk.map.pin_hint", pin_hint);
        std::snprintf(buf, sizeof(buf), "%s %zu/8",
                      Tr("Repères", "Pins", "Pins", "Marcas", "Segni", "Pins"),
                      state_.custom_pins.size());
        h.publish_text(h.userdata, "totk.map.pins_count_text", buf);
        h.publish_i64(h.userdata, "totk.map.has_any_pins", (state_.quest_pin_active || !state_.custom_pins.empty()) ? 1 : 0);

        // 1. Regions Completion Overlay (8 Hyrule Regions: Shrines, Roots, Caves, Koroks, Bosses)
        h.publish_i64(h.userdata, "totk.map.regions_open", state_.regions_open ? 1 : 0);
        if (state_.regions_open) {
            auto region_bucket = [](double x, double z) -> int {
                if (x > -900.0 && x < 800.0 && z > -1300.0 && z < 700.0) return 0; // Centre
                if (x < -1400.0 && z < -800.0) return 1; // Hébra
                if (x >= -1400.0 && x <= 2200.0 && z < -1200.0) return 2; // Ordinn
                if (x > 2200.0 && z < -800.0) return 3; // Akkala
                if (x > 1600.0 && z >= -800.0 && z <= 1200.0) return 4; // Lanelle
                if (x < -1200.0 && z >= 800.0) return 5; // Gerudo
                if (x >= 1100.0 && z > 1200.0) return 6; // Necluda
                return 7; // Firone / Sud
            };
            const char* reg_names[8] = {
                LocalizedRegionKey("MapRegion_HyrulePrairie", Tr("Centre d'Hyrule",  "Central Hyrule",    "Inneres Hyrule",     "Centro de Hyrule",  "Hyrule centrale",  "Centraal Hyrule")),
                LocalizedRegionKey("MapRegion_Hebura",        Tr("Hébra / Piaf",     "Hebra / Rito",      "Hebra / Orni",       "Hebra / Orni",      "Hebra / Rito",     "Hebra / Rito")),
                LocalizedRegionKey("MapRegion_Eldin",         Tr("Ordinn / Goron",   "Eldin / Goron",     "Eldin / Gorone",     "Eldin / Goron",     "Oldin / Goron",    "Eldin / Goron")),
                LocalizedRegionKey("MapRegion_Tamul",         "Akkala"),
                LocalizedRegionKey("MapRegion_Lanayru",       Tr("Lanelle / Zora",   "Lanayru / Zora",    "Ranelle / Zora",     "Lanayru / Zora",    "Ranel / Zora",     "Lanayru / Zora")),
                LocalizedRegionKey("MapRegion_Gerudo",        Tr("Gerudo / Désert",  "Gerudo / Desert",   "Gerudo / Wüste",     "Gerudo / Desierto", "Gerudo / Deserto", "Gerudo / Woestijn")),
                LocalizedRegionKey("MapRegion_Hateru",        "Necluda"),
                LocalizedRegionKey("MapRegion_Firone",        Tr("Firone / Hylia",   "Faron / Hylia",     "Phirone / Hylia",    "Farone / Hylia",    "Firone / Hylia",   "Faron / Hylia")),
            };
            int sh_t[8]{}, sh_d[8]{}, rt_t[8]{}, rt_d[8]{}, cv_t[8]{}, ko_t[8]{}, ko_d[8]{}, bs_t[8]{}, bs_d[8]{};
            for (size_t i = 0; i < totk_data::kMarkerCount; ++i) {
                const auto& m = totk_data::kMarkers[i];
                const int rb = region_bucket(m.x, m.z);
                const bool unl = (i < state_.marker_unlocked.size() && state_.marker_unlocked[i] != 0);
                if (m.kind == totk_data::KIND_SHRINE) { sh_t[rb]++; if (unl) sh_d[rb]++; }
                else if (m.kind == totk_data::KIND_LIGHTROOT) { rt_t[rb]++; if (unl) rt_d[rb]++; }
                else if (m.kind == totk_data::KIND_CAVE) { cv_t[rb]++; }
            }
            for (size_t k = 0; k < totk_data::kKorokCount; ++k) {
                const int rb = region_bucket(totk_data::kKoroks[k].x, totk_data::kKoroks[k].z);
                ko_t[rb]++;
                if (k < state_.korok_found.size() && state_.korok_found[k] != 0) ko_d[rb]++;
            }
            for (size_t b = 0; b < totk_boss::kBossCount; ++b) {
                const int rb = region_bucket(totk_boss::kBosses[b].x, totk_boss::kBosses[b].z);
                bs_t[rb]++;
                if (b < state_.boss_defeated.size() && state_.boss_defeated[b] != 0) bs_d[rb]++;
            }
            for (int r = 0; r < 8; ++r) {
                char kn[32], ks[32], kp[32], kv[32];
                std::snprintf(kn, sizeof(kn), "totk.map.reg.%d.name", r);
                std::snprintf(ks, sizeof(ks), "totk.map.reg.%d.stats", r);
                std::snprintf(kp, sizeof(kp), "totk.map.reg.%d.pct_txt", r);
                std::snprintf(kv, sizeof(kv), "totk.map.reg.%d.pct", r);
                const int tot = sh_t[r] + rt_t[r] + ko_t[r] + bs_t[r];
                const int don = sh_d[r] + rt_d[r] + ko_d[r] + bs_d[r];
                const int pct = tot > 0 ? std::clamp((don * 100) / tot, 0, 100) : 0;
                h.publish_text(h.userdata, kn, reg_names[r]);
                std::snprintf(buf, sizeof(buf), "%s %d/%d · %s %d/%d · %s %d/%d · %s %d · %s %d/%d",
                              Tr("Sanct.", "Shrines", "Schreine", "Sant.", "Sacrari", "Temp."),
                              sh_d[r], sh_t[r],
                              Tr("Rac.", "Roots", "Wurzeln", "Raíces", "Radici", "Wort."),
                              rt_d[r], rt_t[r],
                              Tr("Kor.", "Kor.", "Krog", "Kol.", "Kor.", "Kor."),
                              ko_d[r], ko_t[r],
                              Tr("Grottes", "Caves", "Höhlen", "Cuevas", "Grotte", "Grotten"),
                              cv_t[r],
                              Tr("Boss", "Boss", "Boss", "Jefes", "Boss", "Bazen"),
                              bs_d[r], bs_t[r]);
                h.publish_text(h.userdata, ks, buf);
                char pb[16]; std::snprintf(pb, sizeof(pb), "%d%%", pct);
                h.publish_text(h.userdata, kp, pb);
                h.publish_i64(h.userdata, kv, pct);
            }
        }

        // 2. Blood Moon Timer & Boss Medal Tracker Overlay
        h.publish_i64(h.userdata, "totk.map.btrk_open", state_.boss_tracker_open ? 1 : 0);
        {
            const int hr = static_cast<int>(state_.world_hour) % 24;
            const int mn = static_cast<int>((state_.world_hour - std::floor(state_.world_hour)) * 60.0f) % 60;
            const bool bm_window = (hr >= 21 || hr == 0);
            const s64 cycle_s = 10080; // 2h48m active play
            const bool from_game = (state_.game_bm_sec >= 0.0f);
            const s64 elapsed_s = from_game ? static_cast<s64>(state_.game_bm_sec) : (state_.blood_moon_ms / 1000);
            const s64 rem_s = std::max<s64>(0, cycle_s - (elapsed_s % cycle_s));
            std::snprintf(buf, sizeof(buf), "%02d:%02d  ·  %s (%s) : %02lld:%02lld:%02lld%s",
                          hr, mn,
                          Tr("Lune", "Moon", "Mond", "Luna", "Luna", "Maan"),
                          from_game ? Tr("jeu", "game", "Spiel", "juego", "gioco", "spel")
                                    : Tr("session", "session", "Sitzung", "sesión", "sessione", "sessie"),
                          static_cast<long long>(rem_s / 3600),
                          static_cast<long long>((rem_s % 3600) / 60),
                          static_cast<long long>(rem_s % 60),
                          bm_window ? Tr("  [FENÊTRE LUNE DE SANG]", "  [BLOOD MOON WINDOW]", "  [BLUTMOND-FENSTER]",
                                         "  [VENTANA LUNA CARMESÍ]", "  [FINESTRA LUNA ROSSA]", "  [BLOEDMAAN-VENSTER]")
                                    : "");
            h.publish_text(h.userdata, "totk.map.btrk.moon_line", buf);
        }
        if (state_.boss_tracker_open) {
            int bt[7]{}, bd[7]{};
            for (size_t b = 0; b < totk_boss::kBossCount; ++b) {
                const uint8_t k = totk_boss::kBosses[b].kind;
                if (k < 7) {
                    bt[k]++;
                    if (b < state_.boss_defeated.size() && state_.boss_defeated[b] != 0) bd[k]++;
                }
            }
            for (int k = 0; k < 7; ++k) {
                char kn[32], kc[32], kp[32];
                std::snprintf(kn, sizeof(kn), "totk.map.btrk.%d.name", k);
                std::snprintf(kc, sizeof(kc), "totk.map.btrk.%d.count", k);
                std::snprintf(kp, sizeof(kp), "totk.map.btrk.%d.pct", k);
                const int pct = bt[k] > 0 ? std::clamp((bd[k] * 100) / bt[k], 0, 100) : 0;
                h.publish_text(h.userdata, kn, LocalizedBossKind(k, ui_map));
                std::snprintf(buf, sizeof(buf), "%d / %d (%d%%)", bd[k], bt[k], pct);
                h.publish_text(h.userdata, kc, buf);
                h.publish_i64(h.userdata, kp, pct);
            }
        }
        {
            // Tablette : mini-carte avec réglage du zoom (vue centrée sur Link)
            static constexpr double kMiniZoomSpan[6] = {250.0, 500.0, 1000.0, 2000.0, 4000.0, 8000.0};
            const int mz = static_cast<int>(std::clamp<s64>(state_.mini_zoom, 0, 5));
            const double mh = kMiniZoomSpan[mz] * 0.5;
            h.publish_f64(h.userdata, "totk.mini.view_x0", state_.pos_x - mh);
            h.publish_f64(h.userdata, "totk.mini.view_y0", -state_.pos_z - mh);
            h.publish_f64(h.userdata, "totk.mini.view_x1", state_.pos_x + mh);
            h.publish_f64(h.userdata, "totk.mini.view_y1", -state_.pos_z + mh);
            h.publish_i64(h.userdata, "totk.mini.zoom", 6 - mz);
            for (int zi = 0; zi < 6; ++zi) {
                char zk[32];
                std::snprintf(zk, sizeof(zk), "totk.mini.zoom.%d.on", zi);
                // segment zi (0 = dézoom max à gauche) allumé si niveau atteint
                h.publish_i64(h.userdata, zk, (zi <= 5 - mz) ? 1 : 0);
            }
            char zt[24];
            std::snprintf(zt, sizeof(zt), "x%d", 1 << (5 - mz));
            h.publish_text(h.userdata, "totk.mini.zoom_text", zt);
        }

        static const char* const kLayerTex[3] = {
            "module:totk:map/surface",
            "module:totk:map/sky",
            "module:totk:map/depths",
        };
        const size_t clamped_layer = std::clamp<size_t>(static_cast<size_t>(state_.map_layer), 0, 2);
        const size_t clamped_player_layer = std::clamp<size_t>(static_cast<size_t>(state_.player_layer), 0, 2);
        h.publish_text(h.userdata, "totk.map.layer_tex", kLayerTex[clamped_layer]);
        h.publish_text(h.userdata, "totk.map.layer_name", ui_map.map_layer_names[clamped_layer]);
        h.publish_text(h.userdata, "totk.map.layer_short", ui_map.map_layer_short[clamped_layer]);
        h.publish_text(h.userdata, "totk.map.region_name", GetRegionNameLocalized(state_.pos_x, state_.pos_z, state_.map_layer, state_.locale_texts, state_.ui_lang));
        h.publish_text(h.userdata, "totk.map.player_layer_tex", kLayerTex[clamped_player_layer]);
        h.publish_text(h.userdata, "totk.map.player_layer_name", ui_map.map_layer_names[clamped_player_layer]);
        h.publish_text(h.userdata, "totk.map.player_layer_short", ui_map.map_layer_short[clamped_player_layer]);
        h.publish_text(h.userdata, "totk.map.player_region_name", GetRegionNameLocalized(state_.pos_x, state_.pos_z, state_.player_layer, state_.locale_texts, state_.ui_lang));
        std::snprintf(buf, sizeof(buf), "X: %.0f  ·  Y: %.0f  ·  Alt: %.0f", state_.pos_x, -state_.pos_z, state_.pos_y);
        h.publish_text(h.userdata, "totk.map.coords", buf);

        // Map Filter Status & Colors + Counters
        const s64 f_vals[4] = {state_.filter_shrines, state_.filter_towers, state_.filter_tears, state_.filter_places};
        for (int f = 0; f < 4; ++f) {
            char kstat[32], kcol[32];
            std::snprintf(kstat, sizeof(kstat), "totk.map.filter.%d.status", f);
            std::snprintf(kcol, sizeof(kcol), "totk.map.filter.%d.color", f);
            h.publish_text(h.userdata, kstat, f_vals[f] ? ui_map.status_active : ui_map.status_hidden);
            h.publish_text(h.userdata, kcol, f_vals[f] ? "#FF3CE8B5" : "#FF657078");
        }
        const size_t kf_idx = std::clamp<size_t>(static_cast<size_t>(state_.filter_koroks), 0, 3);
        h.publish_text(h.userdata, "totk.map.filter.4.status", ui_map.korok_status[kf_idx]);
        h.publish_text(h.userdata, "totk.map.filter.4.color", (kf_idx > 0) ? "#FF3CE8B5" : "#FF657078");
        h.publish_text(h.userdata, "totk.map.filter.5.status", state_.filter_bosses ? ui_map.status_active : ui_map.status_hidden);
        h.publish_text(h.userdata, "totk.map.filter.5.color", state_.filter_bosses ? "#FF3CE8B5" : "#FF657078");
        h.publish_text(h.userdata, "totk.map.filter.todo.status", state_.filter_todo ? ui_map.status_todo : ui_map.status_all);
        h.publish_text(h.userdata, "totk.map.filter.todo.color", state_.filter_todo ? "#FFFFD43F" : "#FF657078");
        h.publish_i64(h.userdata, "totk.map.filter.todo", state_.filter_todo ? 1 : 0);

        const auto& boss_kind_labels = ui_map.map_boss_species_names;
        int cnt_shrines_un = 0, cnt_roots_un = 0, cnt_towers_un = 0, cnt_koroks_un = 0, cnt_bosses_def = 0;
        std::array<int, 7> boss_kind_tot{0, 0, 0, 0, 0, 0, 0};
        std::array<int, 7> boss_kind_def{0, 0, 0, 0, 0, 0, 0};
        for (size_t i = 0; i < totk_data::kMarkerCount; ++i) {
            const bool unl = (i < state_.marker_unlocked.size() && state_.marker_unlocked[i] != 0);
            if (!unl) continue;
            const auto k = totk_data::kMarkers[i].kind;
            if (k == totk_data::KIND_SHRINE) cnt_shrines_un++;
            else if (k == totk_data::KIND_LIGHTROOT) cnt_roots_un++;
            else if (k == totk_data::KIND_TOWER) cnt_towers_un++;
        }
        for (size_t k = 0; k < totk_data::kKorokCount && k < state_.korok_found.size(); ++k) {
            if (state_.korok_found[k] != 0) cnt_koroks_un++;
        }
        const bool has_korok_live = (cnt_koroks_un == 0 && state_.korok_total_live >= 0);
        if (has_korok_live) cnt_koroks_un = state_.korok_total_live;
        for (size_t b = 0; b < totk_boss::kBossCount; ++b) {
            const uint8_t bk = totk_boss::kBosses[b].kind;
            if (bk < 7) boss_kind_tot[bk]++;
            if (state_.boss_defeated[b] != 0) {
                cnt_bosses_def++;
                if (bk < 7) boss_kind_def[bk]++;
            }
        }
        char korok_buf[24];
        if (!has_korok_live && cnt_koroks_un > 0) {
            std::snprintf(korok_buf, sizeof(korok_buf), "%d/900", cnt_koroks_un);
        } else if (has_korok_live) {
            std::snprintf(korok_buf, sizeof(korok_buf), "%d/1000", cnt_koroks_un);
        } else {
            std::snprintf(korok_buf, sizeof(korok_buf), "--/900");
        }
        std::snprintf(buf, sizeof(buf), "%s %d/152  ·  %s %d/120  ·  %s %d/15  ·  %s %s  ·  %s %d/%zu",
                      Tr("Sanctuaires", "Shrines", "Schreine", "Santuarios", "Sacrari", "Tempels"), cnt_shrines_un,
                      Tr("Racines", "Lightroots", "Wurzeln", "Raíces", "Radici", "Wortels"), cnt_roots_un,
                      Tr("Tours", "Towers", "Türme", "Torres", "Torri", "Torens"), cnt_towers_un,
                      Tr("Korogus", "Koroks", "Krogs", "Kologs", "Korogu", "Koroks"), korok_buf,
                      Tr("Boss", "Bosses", "Bosse", "Jefes", "Boss", "Bazen"), cnt_bosses_def, totk_boss::kBossCount);
        h.publish_text(h.userdata, "totk.map.counts_summary", buf);
        std::snprintf(buf, sizeof(buf), "%d/152", cnt_shrines_un);
        h.publish_text(h.userdata, "totk.map.count_shrine", buf);
        std::snprintf(buf, sizeof(buf), "%d/120", cnt_roots_un);
        h.publish_text(h.userdata, "totk.map.count_lightroot", buf);
        std::snprintf(buf, sizeof(buf), "%d/15", cnt_towers_un);
        h.publish_text(h.userdata, "totk.map.count_tower", buf);
        h.publish_text(h.userdata, "totk.map.count_korok", korok_buf);
        std::snprintf(buf, sizeof(buf), "%d/%zu", cnt_bosses_def, totk_boss::kBossCount);
        h.publish_text(h.userdata, "totk.map.count_boss", buf);

        std::snprintf(buf, sizeof(buf), "%s %d/152  ·  %s %d/120",
                      Tr("Sanctuaires", "Shrines", "Schreine", "Santuarios", "Sacrari", "Tempels"), cnt_shrines_un,
                      Tr("Racines", "Lightroots", "Wurzeln", "Raíces", "Radici", "Wortels"), cnt_roots_un);
        h.publish_text(h.userdata, "totk.map.fcount.0", buf);
        std::snprintf(buf, sizeof(buf), "%s : %d / 15",
                      Tr("Tours débloquées", "Towers unlocked", "Türme aktiviert", "Torres desbloqueadas", "Torri sbloccate", "Torens vrijgespeeld"),
                      cnt_towers_un);
        h.publish_text(h.userdata, "totk.map.fcount.1", buf);
        h.publish_text(h.userdata, "totk.map.fcount.2",
                       Tr("Larmes du Dragon & Temples", "Dragon's Tears & Temples", "Drachentränen & Tempel",
                          "Lágrimas y Templos", "Lacrime e Templi", "Drakentranen & Tempels"));
        h.publish_text(h.userdata, "totk.map.fcount.3",
                       Tr("Villes, Relais & Grottes", "Towns, Stables & Caves", "Orte, Ställe & Höhlen",
                          "Pueblos, Postas y Cuevas", "Città, Stallaggi e Grotte", "Dorpen, Stallen & Grotten"));
        std::snprintf(buf, sizeof(buf), "%s : %d / 900",
                      Tr("Noix trouvées", "Seeds found", "Samen gefunden", "Semillas halladas", "Semi trovati", "Zaden gevonden"),
                      cnt_koroks_un);
        h.publish_text(h.userdata, "totk.map.fcount.4", buf);
        std::snprintf(buf, sizeof(buf), "%s : %d / %zu",
                      Tr("Boss vaincus", "Bosses defeated", "Bosse besiegt", "Jefes vencidos", "Boss sconfitti", "Bazen verslagen"),
                      cnt_bosses_def, totk_boss::kBossCount);
        h.publish_text(h.userdata, "totk.map.fcount.5", buf);

        int active_boss_kinds = 0;
        for (int bk = 0; bk < 7; ++bk) {
            const bool bon = (state_.filter_boss_kind[bk] != 0);
            if (bon) ++active_boss_kinds;
            char kbs[32], kbc[32], kbn[32];
            std::snprintf(kbs, sizeof(kbs), "totk.map.bfilter.%d.status", bk);
            std::snprintf(kbc, sizeof(kbc), "totk.map.bfilter.%d.color", bk);
            std::snprintf(kbn, sizeof(kbn), "totk.map.bfilter.%d.count", bk);
            h.publish_text(h.userdata, kbs, (state_.filter_bosses && bon) ? ui_map.status_active : (bon ? ui_map.status_ready : ui_map.status_hidden));
            h.publish_text(h.userdata, kbc, (state_.filter_bosses && bon) ? "#FF3CE8B5" : (bon ? "#FFD4B872" : "#FF657078"));
            std::snprintf(buf, sizeof(buf), "%s : %d / %d",
                          Tr("Vaincus", "Defeated", "Besiegt", "Vencidos", "Sconfitti", "Verslagen"),
                          boss_kind_def[bk], boss_kind_tot[bk]);
            h.publish_text(h.userdata, kbn, buf);
        }
        {
            int act_cats = (state_.filter_shrines ? 1 : 0) + (state_.filter_towers ? 1 : 0) +
                           (state_.filter_tears ? 1 : 0) + (state_.filter_places ? 1 : 0) +
                           (state_.filter_koroks > 0 ? 1 : 0) + (state_.filter_bosses ? 1 : 0);
            std::snprintf(buf, sizeof(buf), "%d/6 %s · %s %d/7%s%s",
                          act_cats, Tr("couches", "layers", "Ebenen", "capas", "strati", "lagen"),
                          Tr("Boss", "Boss", "Boss", "Jefes", "Boss", "Bazen"),
                          state_.filter_bosses ? active_boss_kinds : 0,
                          state_.filter_todo ? " · " : "",
                          state_.filter_todo ? ui_map.status_todo : "");
            h.publish_text(h.userdata, "totk.map.active_filters_text", buf);
        }

        // Map Capteur Pru'ha Sidebar & Drawer
        {
            static const auto s_ms_keys = []() {
                struct MsKeys {
                    char vis[28];
                    char icon[28];
                    char name[28];
                    char sub[28];
                    char sel[28];
                    char border[28];
                };
                std::array<MsKeys, 200> arr{};
                for (size_t i = 0; i < arr.size(); ++i) {
                    std::snprintf(arr[i].vis,    sizeof(arr[i].vis),    "totk.map.ms.%zu.vis", i);
                    std::snprintf(arr[i].icon,   sizeof(arr[i].icon),   "totk.map.ms.%zu.icon", i);
                    std::snprintf(arr[i].name,   sizeof(arr[i].name),   "totk.map.ms.%zu.name", i);
                    std::snprintf(arr[i].sub,    sizeof(arr[i].sub),    "totk.map.ms.%zu.sub", i);
                    std::snprintf(arr[i].sel,    sizeof(arr[i].sel),    "totk.map.ms.%zu.sel", i);
                    std::snprintf(arr[i].border, sizeof(arr[i].border), "totk.map.ms.%zu.border", i);
                }
                return arr;
            }();

            if (state_.map_sensor_feedback_ticks > 0) --state_.map_sensor_feedback_ticks;
            const u32 smode = static_cast<u32>(state_.purah_sensor_mode_val);
            const std::string& sact = state_.purah_sensor_actor;
            std::string cur_lbl;
            if (smode == kValSensorNone) cur_lbl = Tr("Désactivé", "Off", "Aus", "Apagado", "Spento", "Uit");
            else if (smode == kValSensorDungeon) cur_lbl = Tr("Sanctuaires", "Shrines", "Schreine", "Santuarios", "Sacrari", "Tempels");
            else cur_lbl = sact.empty() ? Tr("Cible personnalisée", "Custom target", "Eigenes Ziel", "Objetivo propio", "Bersaglio pers.", "Aangepast doel")
                                        : ResolvePurahTargetNameFr(sact);

            h.publish_i64(h.userdata, "totk.map.sensor_open", state_.map_sensor_open ? 1 : 0);
            const bool any_map_modal = state_.map_sensor_open || state_.map_filters_open ||
                                       state_.regions_open || state_.boss_tracker_open;
            h.publish_i64(h.userdata, "totk.map.canvas_vis", any_map_modal ? 0 : 1);
            h.publish_i64(h.userdata, "totk.map.sensor_active", (smode == kValSensorNone) ? 0 : 1);
            h.publish_text(h.userdata, "totk.map.sensor_btn_sub", cur_lbl.c_str());
            h.publish_text(h.userdata, "totk.map.sensor_btn_icon", ResolvePurahTargetIcon(smode, sact).c_str());
            h.publish_text(h.userdata, "totk.map.sensor_btn_color", (smode == kValSensorNone) ? "#FF657078" : "#FF3CE8B5");
            std::snprintf(buf, sizeof(buf), "%s : %s", Tr("Cible", "Target", "Ziel", "Objetivo", "Bersaglio", "Doel"), cur_lbl.c_str());
            h.publish_text(h.userdata, "totk.map.sensor_current_text", buf);
            h.publish_text(h.userdata, "totk.map.sensor_feedback",
                           (state_.map_sensor_feedback_ticks > 0) ? state_.map_sensor_feedback.c_str()
                           : Tr("Glissez ou touchez une cible", "Scroll or tap a target", "Scrollen oder Ziel antippen",
                                "Desliza o toca un objetivo", "Scorri o tocca un bersaglio", "Veeg of tik op een doel"));

            h.publish_text(h.userdata, "totk.map.sensor_mode_off.color",    (smode == kValSensorNone) ? "#FFFF8A7A" : "#889A8450");
            h.publish_text(h.userdata, "totk.map.sensor_mode_shrine.color", (smode == kValSensorDungeon) ? "#FF3CE8B5" : "#889A8450");
            h.publish_text(h.userdata, "totk.map.sensor_mode_chest.color",  (smode == kValSensorActor && (sact == "TBox_Field_Iron" || sact == "TBox_Field_Wood")) ? "#FF3CE8B5" : "#889A8450");
            h.publish_text(h.userdata, "totk.map.sensor_mode_elusis.color", (smode == kValSensorActor && sact == "Enemy_CaveMaster_000") ? "#FF3CE8B5" : "#889A8450");

            const int mtab = static_cast<int>(std::clamp<s64>(state_.map_sensor_tab, 0, 4));
            h.publish_i64(h.userdata, "totk.map.sensor_tab", mtab);
            for (int t = 0; t < 5; ++t) {
                char kcol[40], kbg[40], ksel[40];
                std::snprintf(kcol, sizeof(kcol), "totk.map.sensor_tab.%d.color", t);
                std::snprintf(kbg,  sizeof(kbg),  "totk.map.sensor_tab.%d.bg", t);
                std::snprintf(ksel, sizeof(ksel), "totk.map.sensor_tab.%d.sel", t);
                h.publish_text(h.userdata, kcol, (t == mtab) ? "#FF3CE8B5" : "#889A8450");
                h.publish_text(h.userdata, kbg,  (t == mtab) ? "#FF1B3D37" : "#F416242A");
                h.publish_i64(h.userdata, ksel, (state_.map_sensor_open && t == mtab) ? 1 : 0);
            }

            if (state_.map_sensor_open) {
                const auto entries = BuildMapSensorEntries(mtab);
                const size_t total = std::min<size_t>(entries.size(), s_ms_keys.size());
                h.publish_i64(h.userdata, "totk.map.ms_count", static_cast<s64>(total));
                std::snprintf(buf, sizeof(buf), "%zu %s", entries.size(),
                              Tr("cibles · Faites défiler", "targets · Scroll", "Ziele · Scrollen",
                                 "objetivos · Desliza", "bersagli · Scorri", "doelen · Scroll"));
                h.publish_text(h.userdata, "totk.map.ms_page_text", buf);

                for (size_t i = 0; i < s_ms_keys.size(); ++i) {
                    const auto& mk = s_ms_keys[i];
                    if (i < total) {
                        const auto& e = entries[i];
                        const bool is_cur = (smode == kValSensorActor && !sact.empty() && sact == e.actor);
                        h.publish_i64(h.userdata, mk.vis, 1);
                        h.publish_i64(h.userdata, mk.sel, is_cur ? 1 : 0);
                        h.publish_text(h.userdata, mk.icon, e.icon.c_str());
                        h.publish_text(h.userdata, mk.name, e.name_fr.c_str());
                        h.publish_text(h.userdata, mk.sub, e.sub_fr.c_str());
                        h.publish_text(h.userdata, mk.border, is_cur ? "#FF3CE8B5" : "#889A8450");
                    } else {
                        h.publish_i64(h.userdata, mk.vis, 0);
                        h.publish_i64(h.userdata, mk.sel, 0);
                    }
                }
            } else {
                h.publish_i64(h.userdata, "totk.map.ms_count", 0);
                h.publish_text(h.userdata, "totk.map.ms_page_text", "");
                for (size_t i = 0; i < s_ms_keys.size(); ++i) {
                    h.publish_i64(h.userdata, s_ms_keys[i].vis, 0);
                    h.publish_i64(h.userdata, s_ms_keys[i].sel, 0);
                }
            }
        }

        // Rebuild and Publish Visible Map POIs (up to 320, prioritized by distance to current map view center)
        std::string prev_sel_name;
        float prev_sel_x = 0.0f, prev_sel_z = 0.0f;
        bool had_prev_sel = false;
        if (state_.selected_marker_idx >= 0 && static_cast<size_t>(state_.selected_marker_idx) < state_.visible_pois.size()) {
            const auto& prev = state_.visible_pois[static_cast<size_t>(state_.selected_marker_idx)];
            prev_sel_name = prev.name;
            prev_sel_x = prev.x;
            prev_sel_z = prev.z;
            had_prev_sel = true;
        }
        const double cam_x = h.get_f64 ? h.get_f64(h.userdata, "@map_view_cx:TotkWorld", state_.pos_x) : state_.pos_x;
        const double cam_z = h.get_f64 ? -h.get_f64(h.userdata, "@map_view_cy:TotkWorld", -state_.pos_z) : state_.pos_z;
        auto dist2_cam = [&](float px, float pz) -> double {
            const double dx = static_cast<double>(px) - cam_x;
            const double dz = static_cast<double>(pz) - cam_z;
            return dx * dx + dz * dz;
        };

        std::vector<PoiRender> main_pois;
        std::vector<PoiRender> place_pois;
        std::vector<PoiRender> korok_pois;
        main_pois.reserve(256);
        place_pois.reserve(256);
        korok_pois.reserve(900);

        for (size_t i = 0; i < totk_data::kMarkerCount; ++i) {
            const auto& m = totk_data::kMarkers[i];
            if (static_cast<s64>(m.layer) != state_.map_layer) continue;
            const bool is_place = (m.kind == totk_data::KIND_CITY || m.kind == totk_data::KIND_STABLE || m.kind == totk_data::KIND_CAVE);
            bool show = false;
            if ((m.kind == totk_data::KIND_SHRINE || m.kind == totk_data::KIND_LIGHTROOT) && state_.filter_shrines) show = true;
            else if (m.kind == totk_data::KIND_TOWER && state_.filter_towers) show = true;
            else if ((m.kind == totk_data::KIND_TEAR || m.kind == totk_data::KIND_DUNGEON) && state_.filter_tears) show = true;
            else if (is_place && state_.filter_places) show = true;
            if (!show) continue;
            const bool unlocked = (i < state_.marker_unlocked.size() && state_.marker_unlocked[i] != 0);
            if (state_.filter_todo && unlocked &&
                (m.kind == totk_data::KIND_SHRINE || m.kind == totk_data::KIND_LIGHTROOT || m.kind == totk_data::KIND_TOWER)) {
                continue;
            }
            PoiRender pr;
            pr.x = m.x;
            pr.y = m.y;
            pr.z = m.z;
            pr.kind = m.kind;
            pr.can_warp = unlocked;
            pr.name = LocalizedMarkerName(m.id, m.kind);
            pr.sub = LocalizedMarkerSub(m.id, m.kind);
            pr.icon = GetMarkerIconPath(m.kind);
            if (is_place) place_pois.push_back(std::move(pr));
            else main_pois.push_back(std::move(pr));
        }
        if (state_.filter_bosses) {
            for (size_t b = 0; b < totk_boss::kBossCount; ++b) {
                const auto& bs = totk_boss::kBosses[b];
                if (static_cast<s64>(bs.layer) != state_.map_layer) continue;
                if (bs.kind < 7 && !state_.filter_boss_kind[bs.kind]) continue;
                const bool def = (state_.boss_defeated[b] != 0);
                if (state_.filter_todo && def) continue;
                PoiRender pr;
                pr.x = bs.x;
                pr.y = bs.y;
                pr.z = bs.z;
                pr.kind = KIND_BOSS_MARKER;
                pr.can_warp = false;
                const char* fam = (bs.kind < 7) ? LocalizedBossKind(bs.kind, ui_map) : "Boss";
                pr.name = LocalizedBossLabel(bs.actor, fam);
                char bsub[96], bico[48];
                std::snprintf(bsub, sizeof(bsub), "[%s] · %s", fam,
                              def ? Tr("Boss déjà vaincu", "Boss already defeated", "Boss bereits besiegt", "Jefe ya vencido", "Boss già sconfitto", "Baas al verslagen")
                                  : Tr("Boss majeur à vaincre", "Major boss to defeat", "Hauptboss zu besiegen", "Jefe por vencer", "Boss da sconfiggere", "Grote baas te verslaan"));
                pr.sub = bsub;
                std::snprintf(bico, sizeof(bico), "module:totk:%s/%u", def ? "boss_done" : "boss", std::min<u32>(bs.kind, 6U));
                pr.icon = bico;
                main_pois.push_back(std::move(pr));
            }
        }
        if (state_.filter_koroks > 0 && state_.map_layer != 2) {
            for (size_t k = 0; k < totk_data::kKorokCount; ++k) {
                const auto& kr = totk_data::kKoroks[k];
                if (static_cast<s64>(kr.layer) != state_.map_layer) continue;
                const bool found = (k < state_.korok_found.size() && state_.korok_found[k] != 0);
                if (state_.filter_todo && found) continue;
                if (state_.filter_koroks == 1 && found) continue;
                if (state_.filter_koroks == 2 && !found) continue;
                PoiRender pr;
                pr.x = kr.x;
                pr.y = kr.y;
                pr.z = kr.z;
                pr.kind = totk_data::KIND_KOROK;
                char knm[64];
                const char* kseed = Tr("Noix Korogu", "Korok Seed", "Krog-Samen", "Semilla Kolog", "Seme Korogu", "Korok-zaad");
                std::snprintf(knm, sizeof(knm), (kr.type == 2) ? "%s (x2) #%zu" : "%s #%zu", kseed, k + 1);
                pr.name = knm;
                if (kr.type == 2) {
                    pr.sub = found ? Tr("Korogu x2 déjà trouvé", "Pair Korok already found", "Krog-Paar bereits gefunden", "Kolog x2 ya hallado", "Korogu x2 già trovato", "Korok x2 al gevonden")
                                   : Tr("Korogu x2 à escorter", "Pair Korok to escort", "Krog-Paar begleiten", "Kolog x2 por escoltar", "Korogu x2 da scortare", "Korok x2 begeleiden");
                } else {
                    pr.sub = found ? Tr("Korogu déjà trouvé", "Korok already found", "Krog bereits gefunden", "Kolog ya hallado", "Korogu già trovato", "Korok al gevonden")
                                   : Tr("Korogu caché à découvrir", "Hidden Korok to find", "Versteckter Krog", "Kolog oculto por hallar", "Korogu nascosto", "Verborgen Korok");
                }
                pr.icon = found ? "module:totk:ui/marker_korok_found" : "module:totk:ui/marker_korok";
                korok_pois.push_back(std::move(pr));
            }
        }
        auto sort_by_cam = [&](std::vector<PoiRender>& vec) {
            std::sort(vec.begin(), vec.end(), [&](const PoiRender& a, const PoiRender& b) {
                return dist2_cam(a.x, a.z) < dist2_cam(b.x, b.z);
            });
        };
        sort_by_cam(main_pois);
        sort_by_cam(place_pois);
        sort_by_cam(korok_pois);

        state_.visible_pois.clear();
        state_.visible_pois.reserve(320);
        // Reserve room for nearest Koroks when Korok filter is active so Shrines/Caves never starve the viewport
        const size_t korok_reserve = korok_pois.empty() ? 0 : std::min<size_t>(korok_pois.size(), 180);
        const size_t non_korok_cap = 320 - korok_reserve;
        size_t main_pushed = 0;
        for (; main_pushed < main_pois.size() && state_.visible_pois.size() < non_korok_cap; ++main_pushed) {
            state_.visible_pois.push_back(std::move(main_pois[main_pushed]));
        }
        const size_t place_target = korok_pois.empty() ? 320 : std::min<size_t>(non_korok_cap, state_.visible_pois.size() + 60);
        size_t places_pushed = 0;
        for (; places_pushed < place_pois.size() && state_.visible_pois.size() < place_target; ++places_pushed) {
            state_.visible_pois.push_back(std::move(place_pois[places_pushed]));
        }
        for (size_t i = 0; i < korok_pois.size() && state_.visible_pois.size() < 320; ++i) {
            state_.visible_pois.push_back(std::move(korok_pois[i]));
        }
        for (; main_pushed < main_pois.size() && state_.visible_pois.size() < 320; ++main_pushed) {
            state_.visible_pois.push_back(std::move(main_pois[main_pushed]));
        }
        for (; places_pushed < place_pois.size() && state_.visible_pois.size() < 320; ++places_pushed) {
            state_.visible_pois.push_back(std::move(place_pois[places_pushed]));
        }
        if (had_prev_sel) {
            state_.selected_marker_idx = -1;
            for (size_t i = 0; i < state_.visible_pois.size(); ++i) {
                if (state_.visible_pois[i].name == prev_sel_name &&
                    std::abs(state_.visible_pois[i].x - prev_sel_x) < 0.5f &&
                    std::abs(state_.visible_pois[i].z - prev_sel_z) < 0.5f) {
                    state_.selected_marker_idx = static_cast<s64>(i);
                    break;
                }
            }
        }

        // Independent Minimap POIs (always on state_.player_layer for TABLETTE minimap)
        state_.minimap_pois.clear();
        state_.minimap_pois.reserve(120);
        for (size_t i = 0; i < totk_data::kMarkerCount && state_.minimap_pois.size() < 120; ++i) {
            const auto& m = totk_data::kMarkers[i];
            if (static_cast<s64>(m.layer) != state_.player_layer) continue;
            const double dx = m.x - state_.pos_x;
            const double dz = m.z - state_.pos_z;
            if (dx * dx + dz * dz > 1800.0 * 1800.0) continue;
            PoiRender pr;
            pr.x = m.x;
            pr.y = m.y;
            pr.z = m.z;
            pr.kind = m.kind;
            pr.icon = GetMarkerIconPath(m.kind);
            state_.minimap_pois.push_back(std::move(pr));
        }

        static const auto s_mpoi_keys = []() {
            struct PoiKeys { char x[32]; char y[32]; char kind[32]; char icon[32]; };
            std::array<PoiKeys, 120> arr{};
            for (size_t i = 0; i < 120; ++i) {
                std::snprintf(arr[i].x,    sizeof(arr[i].x),    "totk.map.mpoi.%zu.x", i);
                std::snprintf(arr[i].y,    sizeof(arr[i].y),    "totk.map.mpoi.%zu.y", i);
                std::snprintf(arr[i].kind, sizeof(arr[i].kind), "totk.map.mpoi.%zu.kind", i);
                std::snprintf(arr[i].icon, sizeof(arr[i].icon), "totk.map.mpoi.%zu.icon", i);
            }
            return arr;
        }();
        for (size_t i = 0; i < 120; ++i) {
            const auto& pk = s_mpoi_keys[i];
            if (i < state_.minimap_pois.size()) {
                const auto& p = state_.minimap_pois[i];
                h.publish_f64(h.userdata, pk.x, p.x);
                h.publish_f64(h.userdata, pk.y, -p.z);
                h.publish_i64(h.userdata, pk.kind, p.kind);
                h.publish_text(h.userdata, pk.icon, p.icon.c_str());
            } else {
                h.publish_f64(h.userdata, pk.x, 0.0);
                h.publish_f64(h.userdata, pk.y, 0.0);
                h.publish_i64(h.userdata, pk.kind, -1);
                h.publish_text(h.userdata, pk.icon, "module:totk:ui/marker_pin");
            }
        }

        static const auto s_poi_keys = []() {
            struct PoiKeys {
                char x[32];
                char y[32];
                char kind[32];
                char icon[32];
            };
            std::array<PoiKeys, 320> arr{};
            for (size_t i = 0; i < 320; ++i) {
                std::snprintf(arr[i].x,    sizeof(arr[i].x),    "totk.map.poi.%zu.x", i);
                std::snprintf(arr[i].y,    sizeof(arr[i].y),    "totk.map.poi.%zu.y", i);
                std::snprintf(arr[i].kind, sizeof(arr[i].kind), "totk.map.poi.%zu.kind", i);
                std::snprintf(arr[i].icon, sizeof(arr[i].icon), "totk.map.poi.%zu.icon", i);
            }
            return arr;
        }();

        for (size_t i = 0; i < 320; ++i) {
            const auto& pk = s_poi_keys[i];
            if (i < state_.visible_pois.size()) {
                const auto& p = state_.visible_pois[i];
                h.publish_f64(h.userdata, pk.x, p.x);
                h.publish_f64(h.userdata, pk.y, -p.z);
                h.publish_i64(h.userdata, pk.kind, p.kind);
                h.publish_text(h.userdata, pk.icon, p.icon.c_str());
            } else {
                h.publish_f64(h.userdata, pk.x, 0.0);
                h.publish_f64(h.userdata, pk.y, 0.0);
                h.publish_i64(h.userdata, pk.kind, -1);
                h.publish_text(h.userdata, pk.icon, "module:totk:ui/marker_pin");
            }
        }

        // Selected Map Marker Details & Teleport Status
        if ((state_.selected_marker_idx < 0 || static_cast<size_t>(state_.selected_marker_idx) >= state_.visible_pois.size()) && !state_.visible_pois.empty()) {
            state_.selected_marker_idx = 0;
        }
        if (state_.selected_marker_idx >= 0 && static_cast<size_t>(state_.selected_marker_idx) < state_.visible_pois.size()) {
            const auto& sp = state_.visible_pois[static_cast<size_t>(state_.selected_marker_idx)];
            h.publish_text(h.userdata, "totk.map.sel.icon", sp.icon.c_str());
            h.publish_text(h.userdata, "totk.map.sel.name", sp.name.c_str());
            h.publish_text(h.userdata, "totk.map.sel.sub", sp.sub.c_str());
            std::snprintf(buf, sizeof(buf), "X: %.0f   Y: %.0f   Alt: %.0f", sp.x, -sp.z, sp.y);
            h.publish_text(h.userdata, "totk.map.sel.coords", buf);
            h.publish_i64(h.userdata, "totk.map.sel.has_target", 1);
            h.publish_i64(h.userdata, "totk.map.sel.can_warp", sp.can_warp ? 1 : 0);
        } else {
            h.publish_text(h.userdata, "totk.map.sel.icon", "module:totk:ui/marker_tower");
            h.publish_text(h.userdata, "totk.map.sel.name", Tr("Touchez un marqueur", "Tap a marker", "Marker antippen", "Toca un marcador", "Tocca un indicatore", "Tik op een markering"));
            h.publish_text(h.userdata, "totk.map.sel.sub", Tr("Sélectionnez un point sur la carte", "Select a point on the map", "Punkt auf der Karte wählen", "Selecciona un punto en el mapa", "Seleziona un punto sulla mappa", "Selecteer een punt op de kaart"));
            h.publish_text(h.userdata, "totk.map.sel.coords", "");
            h.publish_i64(h.userdata, "totk.map.sel.has_target", 0);
            h.publish_i64(h.userdata, "totk.map.sel.can_warp", 0);
        }
        h.publish_text(h.userdata, "totk.map.teleport_status",
                       state_.teleport_status_text.empty()
                           ? Tr("SÉLECTIONNEZ UN POINT", "SELECT A POINT", "PUNKT WÄHLEN", "SELECCIONE UN PUNTO", "SELEZIONA UN PUNTO", "SELECTEER EEN PUNT")
                           : state_.teleport_status_text.c_str());

        // Player Vitals
        h.publish_i64(h.userdata, "totk.hearts", state_.hearts);
        h.publish_i64(h.userdata, "totk.max_hearts", state_.max_hearts);
        h.publish_i64(h.userdata, "totk.extra_hearts", state_.extra_hearts);
        h.publish_i64(h.userdata, "totk.gloom_hearts", state_.gloom_hearts);
        h.publish_i64(h.userdata, "totk.stamina_wheels", state_.stamina_wheels);
        h.publish_i64(h.userdata, "totk.stamina_pct", state_.stamina_pct);
        h.publish_i64(h.userdata, "totk.battery_cells", state_.battery_total_cells);
        h.publish_i64(h.userdata, "totk.rupees", state_.rupees);
        h.publish_i64(h.userdata, "totk.zonaite", state_.zonaite);
        h.publish_i64(h.userdata, "totk.poes", state_.poes);
        h.publish_i64(h.userdata, "totk.arrows", state_.arrows);

        std::snprintf(buf, sizeof(buf), "%lld", static_cast<long long>(state_.rupees));
        h.publish_text(h.userdata, "totk.rupees_text", buf);
        std::snprintf(buf, sizeof(buf), "%lld", static_cast<long long>(state_.zonaite));
        h.publish_text(h.userdata, "totk.zonaite_text", buf);
        std::snprintf(buf, sizeof(buf), "%lld", static_cast<long long>(state_.arrows));
        h.publish_text(h.userdata, "totk.arrows_text", buf);

        std::snprintf(buf, sizeof(buf), "%lld / %lld", static_cast<long long>(state_.hearts), static_cast<long long>(state_.max_hearts));
        h.publish_text(h.userdata, "totk.hearts_text", buf);
        std::snprintf(buf, sizeof(buf), "%lld%%", static_cast<long long>(state_.stamina_pct));
        h.publish_text(h.userdata, "totk.stamina_pct_text", buf);
        std::snprintf(buf, sizeof(buf), "%lld%% (%lld roues)", static_cast<long long>(state_.stamina_pct), static_cast<long long>(state_.stamina_wheels));
        h.publish_text(h.userdata, "totk.stamina_text", buf);
        std::snprintf(buf, sizeof(buf), "%lld / 16", static_cast<long long>(state_.battery_total_cells));
        h.publish_text(h.userdata, "totk.battery_text", buf);

        // Stamina Wheel Texture & Battery Cells 0..7
        const int wheel_lvl = static_cast<int>(std::clamp<s64>((state_.stamina_pct * 20) / 100, 0, 20));
        std::snprintf(buf, sizeof(buf), "module:totk:ui/stamina_wheel_%d", wheel_lvl);
        h.publish_text(h.userdata, "totk.stamina.wheel_tex", buf);

        for (int b = 0; b < 8; ++b) {
            char ksrc[32], kvis[32];
            std::snprintf(ksrc, sizeof(ksrc), "totk.battery.cell.%d.src", b);
            std::snprintf(kvis, sizeof(kvis), "totk.battery.cell.%d.vis", b);

            const bool cell_visible = (state_.battery_total_cells > 8) || (b < state_.battery_total_cells);
            if (cell_visible) {
                h.publish_i64(h.userdata, kvis, 1);

                // Tier 2: Blue segments over container b.
                // Container b gets blue when total capacity > 24 + b * 3.
                const int container_blue_cap = static_cast<int>(std::clamp<s64>(state_.battery_max_segs - (24 + b * 3), 0, 3));
                const int cur_blue_segs = static_cast<int>(std::clamp<s64>(state_.battery_cur_segs - (24 + b * 3), 0, 3));

                if (container_blue_cap > 0 && cur_blue_segs > 0) {
                    std::snprintf(buf, sizeof(buf), "module:totk:ui/battery_cell_blue_%d", cur_blue_segs);
                } else if (state_.battery_cur_segs >= (b + 1) * 3) {
                    std::snprintf(buf, sizeof(buf), "module:totk:ui/battery_cell_3");
                } else if (state_.battery_cur_segs > b * 3) {
                    const int green_segs = static_cast<int>(std::clamp<s64>(state_.battery_cur_segs - b * 3, 0, 3));
                    std::snprintf(buf, sizeof(buf), "module:totk:ui/battery_cell_%d", green_segs);
                } else {
                    std::snprintf(buf, sizeof(buf), "module:totk:ui/battery_cell_0");
                }
                h.publish_text(h.userdata, ksrc, buf);
            } else {
                h.publish_i64(h.userdata, kvis, 0);
                h.publish_text(h.userdata, ksrc, "module:totk:ui/battery_cell_0");
            }
        }

        // Heart pips 0..39 (with quarter-heart precision & gloom-locked hearts)
        const s64 usable_hearts = std::max<s64>(0, state_.max_hearts - state_.gloom_hearts);
        const s64 full_hearts = state_.hearts_q / 4;
        const int rem_q = static_cast<int>(state_.hearts_q % 4);
        for (int i = 0; i < 40; ++i) {
            char key_src[32], key_vis[32];
            std::snprintf(key_src, sizeof(key_src), "totk.heart.%d.src", i);
            std::snprintf(key_vis, sizeof(key_vis), "totk.heart.%d.vis", i);
            const s64 total_shown = std::min<s64>(40, state_.max_hearts + state_.extra_hearts);
            if (i < total_shown) {
                h.publish_i64(h.userdata, key_vis, 1);
                if (i < full_hearts && i < usable_hearts) {
                    h.publish_text(h.userdata, key_src, "module:totk:ui/icon_heart");
                } else if (i == full_hearts && rem_q > 0 && i < usable_hearts) {
                    char qsrc[32];
                    std::snprintf(qsrc, sizeof(qsrc), "module:totk:ui/icon_heart_q%d", rem_q);
                    h.publish_text(h.userdata, key_src, qsrc);
                } else if (i < usable_hearts) {
                    h.publish_text(h.userdata, key_src, "module:totk:ui/icon_heart_empty");
                } else if (i < state_.max_hearts) {
                    h.publish_text(h.userdata, key_src, "module:totk:ui/icon_heart_gloom");
                } else if (i < state_.max_hearts + state_.extra_hearts) {
                    h.publish_text(h.userdata, key_src, "module:totk:ui/icon_heart_gold");
                } else {
                    h.publish_text(h.userdata, key_src, "module:totk:ui/icon_heart_empty");
                }
            } else {
                h.publish_i64(h.userdata, key_vis, 0);
                h.publish_text(h.userdata, key_src, "module:totk:ui/icon_heart_empty");
            }
        }

        // Page 1 Gear: Weapon with separate Name, Attack power, and Durability gauge
        if (!state_.eq_weapon_fuse_actor.empty()) {
            const auto* finfo = FindItemInfo(state_.eq_weapon_fuse_actor.c_str());
            const std::string fname = LocalizedItemName(state_.eq_weapon_fuse_actor, finfo);
            std::snprintf(buf, sizeof(buf), "%s [%s]", state_.eq_weapon_name.c_str(), fname.c_str());
            h.publish_text(h.userdata, "totk.eq.weapon.name", buf);
            std::snprintf(buf, sizeof(buf), "%s %lld (+%d)", ui_map.stat_atk,
                          static_cast<long long>(state_.eq_weapon_power),
                          totk_combat::GetAttachmentDamage(state_.eq_weapon_fuse_actor.c_str()));
        } else {
            h.publish_text(h.userdata, "totk.eq.weapon.name", state_.eq_weapon_name.c_str());
            std::snprintf(buf, sizeof(buf), "%s %lld", ui_map.stat_atk, static_cast<long long>(state_.eq_weapon_power));
        }
        h.publish_text(h.userdata, "totk.eq.weapon.stat", buf);
        h.publish_text(h.userdata, "totk.eq.weapon.icon", state_.eq_weapon_icon.c_str());
        h.publish_i64(h.userdata, "totk.eq.weapon.has_fuse", !state_.eq_weapon_fuse_actor.empty() ? 1 : 0);
        h.publish_text(h.userdata, "totk.eq.weapon.fuse_icon", state_.eq_weapon_fuse_icon.c_str());
        h.publish_i64(h.userdata, "totk.eq.weapon.dur_pct", state_.eq_weapon_dur_pct);
        h.publish_i64(h.userdata, "totk.eq.weapon.is_breaking", state_.eq_weapon_is_breaking);
        if (state_.eq_weapon_is_breaking) {
            std::snprintf(buf, sizeof(buf), "%s %lld/%lld", ui_map.stat_crit, static_cast<long long>(state_.eq_weapon_life), static_cast<long long>(state_.eq_weapon_max_life));
        } else {
            std::snprintf(buf, sizeof(buf), "%s %lld/%lld", ui_map.stat_dur, static_cast<long long>(state_.eq_weapon_life), static_cast<long long>(state_.eq_weapon_max_life));
        }
        h.publish_text(h.userdata, "totk.eq.weapon.dur_text", buf);

        // Page 1 Gear: Bow
        h.publish_text(h.userdata, "totk.eq.bow.name", state_.eq_bow_name.c_str());
        h.publish_text(h.userdata, "totk.eq.bow.icon", state_.eq_bow_icon.c_str());
        std::snprintf(buf, sizeof(buf), "%s %lld  ·  %lld %s", ui_map.stat_atk,
                      static_cast<long long>(state_.eq_bow_power), static_cast<long long>(state_.arrows), ui_map.stat_arrows_short);
        h.publish_text(h.userdata, "totk.eq.bow.stat", buf);
        h.publish_i64(h.userdata, "totk.eq.bow.dur_pct", state_.eq_bow_dur_pct);
        h.publish_i64(h.userdata, "totk.eq.bow.is_breaking", state_.eq_bow_is_breaking);
        if (state_.eq_bow_is_breaking) {
            std::snprintf(buf, sizeof(buf), "%s %lld/%lld", ui_map.stat_crit, static_cast<long long>(state_.eq_bow_life), static_cast<long long>(state_.eq_bow_max_life));
        } else {
            std::snprintf(buf, sizeof(buf), "%s %lld/%lld", ui_map.stat_dur, static_cast<long long>(state_.eq_bow_life), static_cast<long long>(state_.eq_bow_max_life));
        }
        h.publish_text(h.userdata, "totk.eq.bow.dur_text", buf);

        // Page 1 Gear: Shield
        if (!state_.eq_shield_fuse_actor.empty()) {
            const auto* finfo = FindItemInfo(state_.eq_shield_fuse_actor.c_str());
            const std::string fname = LocalizedItemName(state_.eq_shield_fuse_actor, finfo);
            std::snprintf(buf, sizeof(buf), "%s [%s]", state_.eq_shield_name.c_str(), fname.c_str());
            h.publish_text(h.userdata, "totk.eq.shield.name", buf);
            std::snprintf(buf, sizeof(buf), "%s %lld (+%d)", ui_map.stat_guard,
                          static_cast<long long>(state_.eq_shield_guard),
                          totk_combat::GetAttachmentDamage(state_.eq_shield_fuse_actor.c_str()));
        } else {
            h.publish_text(h.userdata, "totk.eq.shield.name", state_.eq_shield_name.c_str());
            std::snprintf(buf, sizeof(buf), "%s %lld", ui_map.stat_guard, static_cast<long long>(state_.eq_shield_guard));
        }
        h.publish_text(h.userdata, "totk.eq.shield.stat", buf);
        h.publish_text(h.userdata, "totk.eq.shield.icon", state_.eq_shield_icon.c_str());
        h.publish_i64(h.userdata, "totk.eq.shield.has_fuse", !state_.eq_shield_fuse_actor.empty() ? 1 : 0);
        h.publish_text(h.userdata, "totk.eq.shield.fuse_icon", state_.eq_shield_fuse_icon.c_str());
        h.publish_i64(h.userdata, "totk.eq.shield.dur_pct", state_.eq_shield_dur_pct);
        h.publish_i64(h.userdata, "totk.eq.shield.is_breaking", state_.eq_shield_is_breaking);
        if (state_.eq_shield_is_breaking) {
            std::snprintf(buf, sizeof(buf), "%s %lld/%lld", ui_map.stat_crit, static_cast<long long>(state_.eq_shield_life), static_cast<long long>(state_.eq_shield_max_life));
        } else {
            std::snprintf(buf, sizeof(buf), "%s %lld/%lld", ui_map.stat_dur, static_cast<long long>(state_.eq_shield_life), static_cast<long long>(state_.eq_shield_max_life));
        }
        h.publish_text(h.userdata, "totk.eq.shield.dur_text", buf);

        bool any_ability = false;
        for (int a = 0; a < 6; ++a) {
            const bool unl = state_.IsAbilityUnlocked(a);
            if (unl) any_ability = true;
            char kvis[32], ksel[32];
            std::snprintf(kvis, sizeof(kvis), "totk.ability.%d.vis", a);
            std::snprintf(ksel, sizeof(ksel), "totk.ability.%d.sel", a);
            h.publish_i64(h.userdata, kvis, unl ? 1 : 0);
            h.publish_i64(h.userdata, ksel, (unl && state_.active_ability == a) ? 1 : 0);
        }
        const bool cur_ability_unl = state_.IsAbilityUnlocked(static_cast<int>(state_.active_ability));
        h.publish_i64(h.userdata, "totk.ability", cur_ability_unl ? state_.active_ability : -1);
        h.publish_text(h.userdata, "totk.ability_name",
                       cur_ability_unl ? ui_map.abilities[std::clamp<size_t>(static_cast<size_t>(state_.active_ability), 0, 5)]
                                       : (any_ability ? "---" : ""));

        // Dashboard: Sages à la carte (0..4) + 1.8s activation/dismissal cooldown state
        const int sage_cd_rem = state_.SageCooldownRemMs();
        const bool sage_busy = (sage_cd_rem > 0);
        if (!sage_busy) state_.sage_cd_target = -1;
        const int sage_busy_pct = sage_busy
            ? std::clamp(100 - (sage_cd_rem * 100) / state_.kSageCooldownMs, 0, 100)
            : 0;
        h.publish_i64(h.userdata, "totk.sage.busy", sage_busy ? 1 : 0);
        h.publish_i64(h.userdata, "totk.sage.ready", sage_busy ? 0 : 1);
        h.publish_i64(h.userdata, "totk.sage.busy_pct", sage_busy_pct);
        if (sage_busy) {
            std::snprintf(buf, sizeof(buf), "%.1fs", static_cast<double>(sage_cd_rem) / 1000.0);
            h.publish_text(h.userdata, "totk.sage.busy_text", buf);
        } else {
            h.publish_text(h.userdata, "totk.sage.busy_text", "");
        }
        for (int s = 0; s < 5; ++s) {
            char kgot[32], kon[32], kdis[32], kico[32], klbl[32], kload[32];
            char krbar[32], kcdon[32], kcdpct[32], kcdtxt[32];
            std::snprintf(kgot,   sizeof(kgot),   "totk.sage.%d.got", s);
            std::snprintf(kon,    sizeof(kon),    "totk.sage.%d.on", s);
            std::snprintf(kdis,   sizeof(kdis),   "totk.sage.%d.off", s);
            std::snprintf(kico,   sizeof(kico),   "totk.sage.%d.icon", s);
            std::snprintf(klbl,   sizeof(klbl),   "totk.sage.%d.name", s);
            std::snprintf(kload,  sizeof(kload),  "totk.sage.%d.loading", s);
            std::snprintf(krbar,  sizeof(krbar),  "totk.sage.%d.ready_bar", s);
            std::snprintf(kcdon,  sizeof(kcdon),  "totk.sage.%d.cd_on", s);
            std::snprintf(kcdpct, sizeof(kcdpct), "totk.sage.%d.cd_pct", s);
            std::snprintf(kcdtxt, sizeof(kcdtxt), "totk.sage.%d.cd_text", s);
            const bool got = state_.sage_got[s];
            const bool on = got && state_.sage_summon[s];
            const float sk_rem = on ? state_.sage_skill_rem[s] : 0.0f;
            const float sk_max = on ? state_.sage_skill_max[s] : 0.0f;
            const bool recharging = (on && sk_rem > 0.05f && sk_max > 0.05f);
            const int cd_pct = recharging
                ? std::clamp(static_cast<int>(std::round(((sk_max - sk_rem) * 100.0f) / std::max(0.1f, sk_max))), 2, 99)
                : 0;
            h.publish_i64(h.userdata, kgot, got ? 1 : 0);
            h.publish_i64(h.userdata, kon, on ? 1 : 0);
            h.publish_i64(h.userdata, kdis, (got && !on) ? 1 : 0);
            h.publish_i64(h.userdata, kload, (sage_busy && state_.sage_cd_target == s) ? 1 : 0);
            h.publish_i64(h.userdata, krbar, (on && !recharging) ? 1 : 0);
            h.publish_i64(h.userdata, kcdon, recharging ? 1 : 0);
            h.publish_i64(h.userdata, kcdpct, cd_pct);
            if (recharging) {
                // TotK Sage cooldowns are ~10-15s; if stored in 30Hz frames (> 60), convert to seconds
                const float disp_sec = (sk_max > 60.0f) ? (sk_rem / 30.0f) : sk_rem;
                char cb[16];
                std::snprintf(cb, sizeof(cb), "%ds", std::max(1, static_cast<int>(std::ceil(disp_sec))));
                h.publish_text(h.userdata, kcdtxt, cb);
            } else {
                h.publish_text(h.userdata, kcdtxt, "");
            }
            h.publish_text(h.userdata, kico, totk_mem::kSageIcons[s]);
            h.publish_text(h.userdata, klbl, ui_map.sage_names[s]);
        }

        // Dashboard: Hyrule Time, Weather, Temperature Zones, Stealth/Noise & Active Buff
        {
            const float hr_f = std::fmod(std::max(0.0f, state_.world_hour), 24.0f);
            const int hh = static_cast<int>(hr_f);
            const int mm = static_cast<int>((hr_f - static_cast<float>(hh)) * 60.0f) % 60;
            std::snprintf(buf, sizeof(buf), "%02d:%02d", hh, mm);
            h.publish_text(h.userdata, "totk.env.time_text", buf);

            const float tc = state_.world_temp;

            // Compute active Cold / Heat / Burn protection from worn Armor + Food Buff + Elemental Gear
            int cold_lvl = 0;
            int heat_lvl = 0;
            int burn_lvl = 0;
            for (int part = 0; part < 3; ++part) {
                const std::string& aa = state_.eq_armor_actor[part];
                if (aa.empty()) continue;
                if (const auto* bm = totk_bonus::FindBonusByActor(aa.c_str())) {
                    if (std::strcmp(bm->key, "ResistCold") == 0) cold_lvl++;
                    else if (std::strcmp(bm->key, "ResistHot") == 0) heat_lvl++;
                    else if (std::strcmp(bm->key, "ResistBurn") == 0) burn_lvl++;
                }
            }
            if (state_.active_buff_time > 0) {
                if (state_.active_buff_hash == 0x9b6d98fbU) cold_lvl += std::max(1, state_.active_buff_lvl);
                else if (state_.active_buff_hash == 0x1df7a011U) heat_lvl += std::max(1, state_.active_buff_lvl);
                else if (state_.active_buff_hash == 0x11383afdU) burn_lvl += std::max(1, state_.active_buff_lvl);
            }
            auto has_substr_ci = [](const std::string& hay, const char* needle) -> bool {
                if (hay.empty() || !needle) return false;
                const size_t nlen = std::strlen(needle);
                if (hay.size() < nlen) return false;
                for (size_t i = 0; i + nlen <= hay.size(); ++i) {
                    bool ok = true;
                    for (size_t j = 0; j < nlen; ++j) {
                        if (std::tolower(static_cast<unsigned char>(hay[i + j])) !=
                            std::tolower(static_cast<unsigned char>(needle[j]))) { ok = false; break; }
                    }
                    if (ok) return true;
                }
                return false;
            };
            auto is_fire_gear = [&](const std::string& a, const std::string& f) {
                return has_substr_ci(a, "Fire") || has_substr_ci(a, "Flame") ||
                       has_substr_ci(f, "Fire") || has_substr_ci(f, "Ruby") || has_substr_ci(f, "Dinraal");
            };
            auto is_ice_gear = [&](const std::string& a, const std::string& f) {
                return has_substr_ci(a, "Ice") || has_substr_ci(a, "Frost") ||
                       has_substr_ci(f, "Ice") || has_substr_ci(f, "Sapphire") || has_substr_ci(f, "Naydra");
            };
            if (is_fire_gear(state_.eq_weapon_actor, state_.eq_weapon_fuse_actor) ||
                is_fire_gear(state_.eq_shield_actor, state_.eq_shield_fuse_actor)) {
                cold_lvl += 1;
            }
            if (is_ice_gear(state_.eq_weapon_actor, state_.eq_weapon_fuse_actor) ||
                is_ice_gear(state_.eq_shield_actor, state_.eq_shield_fuse_actor)) {
                heat_lvl += 1;
            }
            cold_lvl = std::clamp(cold_lvl, 0, 2);
            heat_lvl = std::clamp(heat_lvl, 0, 2);
            const int eff_heat_lvl = (tc >= 55.0f) ? std::clamp(burn_lvl, 0, 2) : std::max(heat_lvl, std::clamp(burn_lvl, 0, 2));

            // Dynamic blue (cold) and red (heat) thresholds on the -20..+60 C gauge
            const float cold_thresh = (cold_lvl >= 2) ? -25.0f : (cold_lvl == 1) ? -12.0f : 5.0f;
            const float heat_thresh = (eff_heat_lvl >= 2) ? 65.0f : (eff_heat_lvl == 1) ? 48.0f : 35.0f;
            const int cold_zone_pct = std::clamp(static_cast<int>(std::round(((cold_thresh + 20.0f) * 100.0f) / 80.0f)), 0, 45);
            const int hot_zone_pct  = std::clamp(static_cast<int>(std::round(((60.0f - heat_thresh) * 100.0f) / 80.0f)), 0, 45);

            const bool is_cold = (tc < cold_thresh);
            const bool is_hot  = (tc >= heat_thresh);
            const bool cold_protected = (!is_cold && tc < 5.0f);
            const bool hot_protected  = (!is_hot && tc >= 35.0f);
            const int t_pct = std::clamp(static_cast<int>(std::round(((tc + 20.0f) * 100.0f) / 80.0f)), 2, 98);
            const int t_bin = std::clamp(t_pct / 5, 0, 19);

            h.publish_i64(h.userdata, "totk.env.temp_pct", t_pct);
            h.publish_i64(h.userdata, "totk.env.cold_zone_pct", cold_zone_pct);
            h.publish_i64(h.userdata, "totk.env.hot_zone_pct", hot_zone_pct);
            h.publish_i64(h.userdata, "totk.env.temp_cold", is_cold ? 1 : 0);
            h.publish_i64(h.userdata, "totk.env.temp_hot", is_hot ? 1 : 0);
            h.publish_i64(h.userdata, "totk.env.temp_ok", (!is_cold && !is_hot) ? 1 : 0);
            for (int b = 0; b < 20; ++b) {
                char tb[24];
                std::snprintf(tb, sizeof(tb), "totk.env.tbin_%d", b);
                h.publish_i64(h.userdata, tb, (b == t_bin) ? 1 : 0);
            }
            if (is_cold) {
                std::snprintf(buf, sizeof(buf), "%.0f°C %s", tc, Tr("FROID !", "COLD!", "KALT!", "¡FRÍO!", "FREDDO!", "KOUD!"));
                h.publish_text(h.userdata, "totk.env.temp_color", "#FF63C5FF");
            } else if (is_hot) {
                std::snprintf(buf, sizeof(buf), "%.0f°C %s", tc, Tr("CHAUD !", "HOT!", "HEISS!", "¡CALOR!", "CALDO!", "HEET!"));
                h.publish_text(h.userdata, "totk.env.temp_color", "#FFFF6B4F");
            } else if (cold_protected || hot_protected) {
                std::snprintf(buf, sizeof(buf), "%.0f°C %s", tc, Tr("SÛR", "SAFE", "SICHER", "SEGURO", "SICURO", "VEILIG"));
                h.publish_text(h.userdata, "totk.env.temp_color", "#FF3CE8B5");
            } else {
                std::snprintf(buf, sizeof(buf), "%.0f°C", tc);
                h.publish_text(h.userdata, "totk.env.temp_color", "#FF3CE8B5");
            }
            h.publish_text(h.userdata, "totk.env.temp_text", buf);
            std::snprintf(buf, sizeof(buf), "module:totk:ui/weather/%d", std::clamp(state_.world_weather, 0, 4));
            h.publish_text(h.userdata, "totk.env.weather_icon", buf);
            for (int fk = 1; fk <= 3; ++fk) {
                char fkey[32];
                std::snprintf(fkey, sizeof(fkey), "totk.env.forecast_%d", fk);
                std::snprintf(buf, sizeof(buf), "module:totk:ui/weather/%d", std::clamp(state_.world_forecast[fk], 0, 4));
                h.publish_text(h.userdata, fkey, buf);
            }

            const int npct = std::clamp(static_cast<int>(std::round(state_.world_noise_pct)), 0, 100);
            h.publish_i64(h.userdata, "totk.env.noise_pct", npct);
            h.publish_i64(h.userdata, "totk.env.noise_low", (npct < 32) ? 1 : 0);
            h.publish_i64(h.userdata, "totk.env.noise_mid", (npct >= 32 && npct < 68) ? 1 : 0);
            h.publish_i64(h.userdata, "totk.env.noise_high", (npct >= 68) ? 1 : 0);
            if (npct < 32) {
                std::snprintf(buf, sizeof(buf), "%s · %d%%", ui_map.ready_stealth, npct);
                h.publish_text(h.userdata, "totk.env.noise_color", "#FF7AC5FF");
            } else if (npct < 68) {
                std::snprintf(buf, sizeof(buf), "%s · %d%%",
                              Tr("MODÉRÉ", "MODERATE", "MITTEL", "MODERADO", "MODERATO", "MATIG"), npct);
                h.publish_text(h.userdata, "totk.env.noise_color", "#FFC996FF");
            } else {
                std::snprintf(buf, sizeof(buf), "%s · %d%%",
                              Tr("BRUYANT", "LOUD", "LAUT", "RUIDOSO", "RUMOROSO", "LUID"), npct);
                h.publish_text(h.userdata, "totk.env.noise_color", "#FFFF6B6B");
            }
            h.publish_text(h.userdata, "totk.env.noise_text", buf);

            const auto* bmeta = (state_.active_buff_hash != 0 && state_.active_buff_hash != 0xb6efd429U)
                ? totk_bonus::FindBonusByEnumHash(state_.active_buff_hash)
                : nullptr;
            if (bmeta && state_.active_buff_time > 0) {
                h.publish_i64(h.userdata, "totk.env.has_buff", 1);
                std::snprintf(buf, sizeof(buf), "module:totk:bonus/%s", bmeta->key);
                h.publish_text(h.userdata, "totk.env.buff_icon", buf);
                const char* blbl = LocalizedBuffLabel(bmeta->key, bmeta->label_fr);
                const int b_min = state_.active_buff_time / 60;
                const int b_sec = state_.active_buff_time % 60;
                if (state_.active_buff_lvl > 0) {
                    std::snprintf(buf, sizeof(buf), "%s %s%d · %02d:%02d", blbl,
                                  Tr("Nv.", "Lv.", "St.", "Nv.", "Liv.", "Niv."), state_.active_buff_lvl, b_min, b_sec);
                } else {
                    std::snprintf(buf, sizeof(buf), "%s · %02d:%02d", blbl, b_min, b_sec);
                }
                h.publish_text(h.userdata, "totk.env.buff_text", buf);
            } else {
                h.publish_i64(h.userdata, "totk.env.has_buff", 0);
                h.publish_text(h.userdata, "totk.env.buff_icon", "module:totk:ui/icon_heart");
                h.publish_text(h.userdata, "totk.env.buff_text", ui_map.ready_no_effect);
            }
        }

        h.publish_i64(h.userdata, "totk.bridge.armed", state_.bridge.armed ? 1 : 0);
        h.publish_i64(h.userdata, "totk.bridge.tick", static_cast<s64>(state_.bridge.last_tick));
        state_.radar_has_target = false;

        if (state_.selected_marker_idx >= 0 && static_cast<size_t>(state_.selected_marker_idx) < state_.visible_pois.size()) {
            const auto& sp = state_.visible_pois[static_cast<size_t>(state_.selected_marker_idx)];
            const double dx = sp.x - state_.pos_x;
            const double dz = sp.z - state_.pos_z;
            const double dist = std::sqrt(dx * dx + dz * dz);
            const double ang = std::atan2(dx, -dz) * 180.0 / 3.14159265358979323846;
            const int oct = ((static_cast<int>(std::round(ang / 45.0)) % 8) + 8) % 8;
            static const char* const kDirs[8] = {"N", "NE", "E", "SE", "S", "SO", "O", "NO"};
            h.publish_i64(h.userdata, "totk.compass.has_target", 1);
            std::snprintf(buf, sizeof(buf), "%s", sp.name.c_str());
            h.publish_text(h.userdata, "totk.compass.target_name", buf);
            std::snprintf(buf, sizeof(buf), "%.0fm · %s", dist, kDirs[oct]);
            h.publish_text(h.userdata, "totk.compass.dist_text", buf);
        } else {
            h.publish_i64(h.userdata, "totk.compass.has_target", 0);
            h.publish_text(h.userdata, "totk.compass.target_name", "Aucune cible carte");
            h.publish_text(h.userdata, "totk.compass.dist_text", "-- m");
        }

        // Inventory UI State
        static const auto s_inv_keys = []() {
            struct InvKeys {
                char vis[32];
                char icon[32];
                char name[32];
                char val[32];
                char eq[32];
                char can_eq[32];
                char sel[32];
                char has_fuse[32];
                char fuse_icon[32];
                char dur_pct[32];
                char is_breaking[32];
                char dur_ok[32];
                char dur_crit[32];
                char dur_text[32];
                char has_bonus[32];
                char bonus_icon[32];
                char has_heart[32];
                char heart_icon[32];
                char qty_short[32];
                char sub_short[32];
                char gvis[32];
                char gsel[32];
                char geq[32];
                char gfuse[32];
                char gbonus[32];
                char bvis[32];
                char bsel[32];
                char bbonus[32];
                char bheart[32];
                char bnoheart[32];
                char price_short[36];
                char brupee[32];
                char bfav[32];
                char stars_vis[32];
                char star_src[4][36];
            };
            std::array<InvKeys, 200> arr{};
            for (size_t i = 0; i < 200; ++i) {
                std::snprintf(arr[i].price_short, sizeof(arr[i].price_short), "totk.inv.item.%zu.price_short", i);
                std::snprintf(arr[i].brupee,      sizeof(arr[i].brupee),      "totk.inv.item.%zu.brupee", i);
                std::snprintf(arr[i].bfav,        sizeof(arr[i].bfav),        "totk.inv.item.%zu.bfav", i);
                std::snprintf(arr[i].stars_vis,   sizeof(arr[i].stars_vis),   "totk.inv.item.%zu.stars_vis", i);
                for (int s = 0; s < 4; ++s) {
                    std::snprintf(arr[i].star_src[s], sizeof(arr[i].star_src[s]), "totk.inv.item.%zu.star.%d.src", i, s);
                }
                std::snprintf(arr[i].vis,         sizeof(arr[i].vis),         "totk.inv.item.%zu.vis", i);
                std::snprintf(arr[i].icon,        sizeof(arr[i].icon),        "totk.inv.item.%zu.icon", i);
                std::snprintf(arr[i].name,        sizeof(arr[i].name),        "totk.inv.item.%zu.name", i);
                std::snprintf(arr[i].val,         sizeof(arr[i].val),         "totk.inv.item.%zu.val", i);
                std::snprintf(arr[i].eq,          sizeof(arr[i].eq),          "totk.inv.item.%zu.eq", i);
                std::snprintf(arr[i].can_eq,      sizeof(arr[i].can_eq),      "totk.inv.item.%zu.can_eq", i);
                std::snprintf(arr[i].sel,         sizeof(arr[i].sel),         "totk.inv.item.%zu.sel", i);
                std::snprintf(arr[i].has_fuse,    sizeof(arr[i].has_fuse),    "totk.inv.item.%zu.has_fuse", i);
                std::snprintf(arr[i].fuse_icon,   sizeof(arr[i].fuse_icon),   "totk.inv.item.%zu.fuse_icon", i);
                std::snprintf(arr[i].dur_pct,     sizeof(arr[i].dur_pct),     "totk.inv.item.%zu.dur_pct", i);
                std::snprintf(arr[i].is_breaking, sizeof(arr[i].is_breaking), "totk.inv.item.%zu.is_breaking", i);
                std::snprintf(arr[i].dur_ok,      sizeof(arr[i].dur_ok),      "totk.inv.item.%zu.dur_ok", i);
                std::snprintf(arr[i].dur_crit,    sizeof(arr[i].dur_crit),    "totk.inv.item.%zu.dur_crit", i);
                std::snprintf(arr[i].dur_text,    sizeof(arr[i].dur_text),    "totk.inv.item.%zu.dur_text", i);
                std::snprintf(arr[i].has_bonus,   sizeof(arr[i].has_bonus),   "totk.inv.item.%zu.has_bonus", i);
                std::snprintf(arr[i].bonus_icon,  sizeof(arr[i].bonus_icon),  "totk.inv.item.%zu.bonus_icon", i);
                std::snprintf(arr[i].has_heart,   sizeof(arr[i].has_heart),   "totk.inv.item.%zu.has_heart", i);
                std::snprintf(arr[i].heart_icon,  sizeof(arr[i].heart_icon),  "totk.inv.item.%zu.heart_icon", i);
                std::snprintf(arr[i].qty_short,   sizeof(arr[i].qty_short),   "totk.inv.item.%zu.qty_short", i);
                std::snprintf(arr[i].sub_short,   sizeof(arr[i].sub_short),   "totk.inv.item.%zu.sub_short", i);
                std::snprintf(arr[i].gvis,        sizeof(arr[i].gvis),        "totk.inv.item.%zu.gvis", i);
                std::snprintf(arr[i].gsel,        sizeof(arr[i].gsel),        "totk.inv.item.%zu.gsel", i);
                std::snprintf(arr[i].geq,         sizeof(arr[i].geq),         "totk.inv.item.%zu.geq", i);
                std::snprintf(arr[i].gfuse,       sizeof(arr[i].gfuse),       "totk.inv.item.%zu.gfuse", i);
                std::snprintf(arr[i].gbonus,      sizeof(arr[i].gbonus),      "totk.inv.item.%zu.gbonus", i);
                std::snprintf(arr[i].bvis,        sizeof(arr[i].bvis),        "totk.inv.item.%zu.bvis", i);
                std::snprintf(arr[i].bsel,        sizeof(arr[i].bsel),        "totk.inv.item.%zu.bsel", i);
                std::snprintf(arr[i].bbonus,      sizeof(arr[i].bbonus),      "totk.inv.item.%zu.bbonus", i);
                std::snprintf(arr[i].bheart,      sizeof(arr[i].bheart),      "totk.inv.item.%zu.bheart", i);
                std::snprintf(arr[i].bnoheart,    sizeof(arr[i].bnoheart),    "totk.inv.item.%zu.bnoheart", i);
            }
            return arr;
        }();

        int tab = static_cast<int>(std::clamp<s64>(state_.inv_tab, 0, 7));
        if (!state_.IsInvTabUnlocked(tab)) {
            tab = state_.FirstUnlockedInvTab();
            state_.inv_tab = tab;
        }
        const auto& items = state_.pouch[tab];
        const auto filtered_idx = state_.GetFilteredInvIndices(tab);
        h.publish_i64(h.userdata, "totk.inv.tab", tab);
        for (int itab = 0; itab < 8; ++itab) {
            const bool tvis = state_.IsInvTabUnlocked(itab);
            char kt[32], kv[32];
            std::snprintf(kt, sizeof(kt), "totk.inv.tab.%d.sel", itab);
            std::snprintf(kv, sizeof(kv), "totk.inv.tab.%d.vis", itab);
            h.publish_i64(h.userdata, kv, tvis ? 1 : 0);
            h.publish_i64(h.userdata, kt, (tvis && tab == itab) ? 1 : 0);
        }
        h.publish_i64(h.userdata, "totk.inv.is_weapons", (tab == 0) ? 1 : 0);
        h.publish_i64(h.userdata, "totk.inv.is_gear", (tab <= 2) ? 1 : 0);
        h.publish_i64(h.userdata, "totk.inv.is_materials", (tab == 4) ? 1 : 0);
        for (int wf = 0; wf < 4; ++wf) {
            char kw[32];
            std::snprintf(kw, sizeof(kw), "totk.inv.wfilter.%d.sel", wf);
            h.publish_i64(h.userdata, kw, (tab == 0 && state_.weapon_filter == wf) ? 1 : 0);
        }
        for (int gs = 0; gs < 3; ++gs) {
            char kg[32];
            std::snprintf(kg, sizeof(kg), "totk.inv.gsort.%d.sel", gs);
            h.publish_i64(h.userdata, kg, (tab <= 2 && state_.gear_sort == gs) ? 1 : 0);
        }
        for (int mf = 0; mf < 6; ++mf) {
            char km[32];
            std::snprintf(km, sizeof(km), "totk.inv.mfilter.%d.sel", mf);
            h.publish_i64(h.userdata, km, (tab == 4 && !state_.fuse_menu_open && !state_.recipes_open && state_.mat_filter == mf) ? 1 : 0);
        }
        for (int ff = 0; ff < 6; ++ff) {
            char kf[32];
            std::snprintf(kf, sizeof(kf), "totk.inv.ffilter.%d.sel", ff);
            h.publish_i64(h.userdata, kf, (tab == 5 && !state_.recipes_open && state_.food_filter == ff) ? 1 : 0);
        }
        for (int zf = 0; zf < 5; ++zf) {
            char kz[32];
            std::snprintf(kz, sizeof(kz), "totk.inv.zfilter.%d.sel", zf);
            h.publish_i64(h.userdata, kz, (tab == 6 && !state_.fuse_menu_open && state_.zonai_filter == zf) ? 1 : 0);
        }
        h.publish_i64(h.userdata, "totk.inv.is_mat_or_zonai", (tab == 4 || tab == 5 || tab == 6) ? 1 : 0);
        h.publish_i64(h.userdata, "totk.inv.can_equip_tab", (tab <= 3) ? 1 : 0);
        h.publish_i64(h.userdata, "totk.inv.is_armor", (tab == 3) ? 1 : 0);
        for (int as = 0; as < 3; ++as) {
            char ka[32];
            std::snprintf(ka, sizeof(ka), "totk.inv.asort.%d.sel", as);
            h.publish_i64(h.userdata, ka, (tab == 3 && state_.armor_sort == as) ? 1 : 0);
        }
        {
            // Armor equipped defense sum & Set bonus alert
            int eq_def_sum = 0;
            int eq_cnt = 0;
            u16 set_ids[3]{0, 0, 0};
            uint8_t eq_ranks[3]{0, 0, 0};
            uint8_t eq_can_upg[3]{0, 0, 0};
            for (const auto& ar : state_.pouch[3]) {
                if (!ar.equipped) continue;
                eq_def_sum += ar.defense;
                if (eq_cnt < 3) {
                    set_ids[eq_cnt] = ar.set_id;
                    if (const auto* rk_eq = totk_extra::FindArmorRank(ar.actor.c_str())) {
                        eq_ranks[eq_cnt] = rk_eq->rank;
                        eq_can_upg[eq_cnt] = rk_eq->can_upgrade;
                    }
                    eq_cnt++;
                }
            }
            const bool full_set = (eq_cnt == 3 && set_ids[0] > 0 && set_ids[0] < 9000 &&
                                   set_ids[0] == set_ids[1] && set_ids[1] == set_ids[2]);
            const auto eq_sb = full_set ? GetArmorSetBonusMeta(set_ids[0]) : ArmorSetBonusMeta{nullptr, nullptr, false};
            const bool all_rank2_ok = (!eq_sb.needs_fairy_2star) ||
                ((eq_can_upg[0] == 0 || eq_ranks[0] >= 2) &&
                 (eq_can_upg[1] == 0 || eq_ranks[1] >= 2) &&
                 (eq_can_upg[2] == 0 || eq_ranks[2] >= 2));
            const char* eq_sb_lbl = eq_sb.bonus_fr ? LocalizedBuffLabel(eq_sb.buff_key, eq_sb.bonus_fr) : nullptr;
            const bool set_bonus_on = (full_set && eq_sb_lbl != nullptr && all_rank2_ok);
            h.publish_i64(h.userdata, "totk.inv.armor_set_bonus_active", (tab == 3 && set_bonus_on && !state_.armor_sets_open) ? 1 : 0);
            if (set_bonus_on) {
                std::snprintf(buf, sizeof(buf), "%s : %d  ·  SET : %s (3/3)",
                              Tr("DEF TOTALE", "TOTAL DEF", "GESAMT-ABW.", "DEF TOTAL", "DIF TOTALE", "TOTALE VERD."),
                              eq_def_sum, eq_sb_lbl);
            } else if (full_set && eq_sb_lbl != nullptr) {
                std::snprintf(buf, sizeof(buf), "%s : %d  ·  Set %s (%s)",
                              Tr("DEF TOTALE", "TOTAL DEF", "GESAMT-ABW.", "DEF TOTAL", "DIF TOTALE", "TOTALE VERD."),
                              eq_def_sum, eq_sb_lbl,
                              Tr("Fée 2* requis", "2* Fairy req.", "Fee 2* nötig", "Hada 2* req.", "Fata 2* ric.", "Fee 2* vereist"));
            } else {
                std::snprintf(buf, sizeof(buf), "%s : %d  (%d/3 %s)",
                              Tr("DEF TOTALE ÉQUIPÉE", "EQUIPPED DEF", "ANGELEGTER SCHUTZ", "DEF EQUIPADA", "DIF EQUIP.", "AANGELEGDE VERD."),
                              eq_def_sum, eq_cnt,
                              Tr("pièces", "pcs", "Teile", "piezas", "pezzi", "st."));
            }
            h.publish_text(h.userdata, "totk.inv.armor_def_total", buf);
            const bool armor_sets_vis_now = (tab == 3 && state_.armor_sets_open);
            h.publish_i64(h.userdata, "totk.inv.set_save_mode", state_.set_save_mode ? 1 : 0);
            h.publish_text(h.userdata, "totk.inv.set_save_mode_text",
                           state_.set_save_mode ? Tr("TOUCHER UN SET POUR Y SAUVER LA TENUE ACTUELLE", "TAP A SET TO SAVE CURRENT OUTFIT",
                                                     "SET TIPPEN ZUM SPEICHERN", "TOCA UN SET PARA GUARDAR",
                                                     "TOCCA UN SET PER SALVARE", "TIK EEN SET OM OP TE SLAAN")
                                                : Tr("MÉMORISER TENUE ACTUELLE SUR UN SET", "SAVE CURRENT OUTFIT TO A SET",
                                                     "AKTUELLES SET MERKEN", "GUARDAR CONJUNTO ACTUAL",
                                                     "MEMORIZZA COMPLETO ATTUALE", "HUIDIGE OUTFIT OPSLAAN"));
            h.publish_text(h.userdata, "totk.inv.set_save_mode_color",
                           state_.set_save_mode ? "#FFFFD43F" : "#FF3CE8B5");
            const auto& armors_p = state_.pouch[3];
            for (int pk = 0; pk < 8; ++pk) {
                std::array<int, 3> pidx{-1, -1, -1};
                bool has_ov = false;
                ResolvePresetArmorIndices(pk, pidx, has_ov);
                char kpt[40], kpb[40];
                std::snprintf(kpt, sizeof(kpt), "totk.inv.preset.%d.title", pk);
                std::snprintf(kpb, sizeof(kpb), "totk.inv.preset.%d.bicon", pk);
                const char* ptitle = LocalizedBuffLabel(kPresets[pk].b1, kPresets[pk].title);
                if (has_ov) {
                    std::snprintf(buf, sizeof(buf), "%s *", ptitle);
                    h.publish_text(h.userdata, kpt, buf);
                } else {
                    h.publish_text(h.userdata, kpt, ptitle);
                }
                h.publish_text(h.userdata, kpb, kPresets[pk].bonus_icon);
                for (int p = 0; p < 3; ++p) {
                    char kpi[48], kph[48];
                    std::snprintf(kpi, sizeof(kpi), "totk.inv.preset.%d.icon.%d", pk, p);
                    std::snprintf(kph, sizeof(kph), "totk.inv.preset.%d.has.%d", pk, p);
                    if (armor_sets_vis_now && pidx[p] >= 0 && static_cast<size_t>(pidx[p]) < armors_p.size()) {
                        h.publish_i64(h.userdata, kph, 1);
                        h.publish_text(h.userdata, kpi, armors_p[static_cast<size_t>(pidx[p])].icon.c_str());
                    } else {
                        h.publish_i64(h.userdata, kph, 0);
                        h.publish_text(h.userdata, kpi, "");
                    }
                }
            }
            for (int cs = 0; cs < 3; ++cs) {
                char kl[40];
                std::snprintf(kl, sizeof(kl), "totk.inv.custom_set.%d.label", cs);
                int ccnt = 0;
                for (int p = 0; p < 3; ++p) {
                    const std::string& act = state_.saved_armor_sets[cs][p];
                    if (!act.empty()) ccnt++;
                    char kci[48], kch[48];
                    std::snprintf(kci, sizeof(kci), "totk.inv.custom_set.%d.icon.%d", cs, p);
                    std::snprintf(kch, sizeof(kch), "totk.inv.custom_set.%d.has.%d", cs, p);
                    if (armor_sets_vis_now && !act.empty()) {
                        std::string ico = std::string("module:totk:icon/") + act;
                        h.publish_i64(h.userdata, kch, 1);
                        h.publish_text(h.userdata, kci, ico.c_str());
                    } else {
                        h.publish_i64(h.userdata, kch, 0);
                        h.publish_text(h.userdata, kci, "");
                    }
                }
                std::snprintf(buf, sizeof(buf), "%s %d (%d/3)",
                              Tr("SET PERSO", "CUSTOM SET", "EIGENES SET", "SET PROPIO", "SET PERS.", "EIGEN SET"),
                              cs + 1, ccnt);
                h.publish_text(h.userdata, kl, buf);
            }
        }
        h.publish_i64(h.userdata, "totk.inv.can_fuse", ((tab == 4 || tab == 6) && !filtered_idx.empty()) ? 1 : 0);
        h.publish_i64(h.userdata, "totk.inv.is_arrow_mat", (tab == 4 && !filtered_idx.empty()) ? 1 : 0);
        h.publish_i64(h.userdata, "totk.inv.is_zonai", (tab == 6 && !filtered_idx.empty()) ? 1 : 0);
        h.publish_i64(h.userdata, "totk.inv.is_food", (tab == 5 && !filtered_idx.empty()) ? 1 : 0);
        const bool recipes_visible = ((tab == 4 || tab == 5) && state_.recipes_open);
        const bool armor_sets_visible = (tab == 3 && state_.armor_sets_open);
        const bool fuse_visible = ((tab == 4 || tab == 6) && state_.fuse_menu_open && !filtered_idx.empty());
        h.publish_i64(h.userdata, "totk.inv.is_materials", (tab == 4 && !fuse_visible && !recipes_visible) ? 1 : 0);
        h.publish_i64(h.userdata, "totk.inv.is_food_tab", (tab == 5 && !recipes_visible) ? 1 : 0);
        h.publish_i64(h.userdata, "totk.inv.is_zonai_tab", (tab == 6 && !fuse_visible) ? 1 : 0);
        h.publish_i64(h.userdata, "totk.inv.is_key_tab", (tab == 7) ? 1 : 0);
        h.publish_text(h.userdata, "totk.ui.inv.tab.7",
                       Tr("Objets spéciaux", "Key Items", "Wichtige Items",
                          "Objetos clave", "Oggetti chiave", "Belangrijk"));
        h.publish_i64(h.userdata, "totk.inv.recipes_open", recipes_visible ? 1 : 0);
        h.publish_i64(h.userdata, "totk.inv.armor_sets_open", armor_sets_visible ? 1 : 0);
        h.publish_i64(h.userdata, "totk.inv.fuse_menu_open", fuse_visible ? 1 : 0);
        h.publish_i64(h.userdata, "totk.inv.grid_vis", (recipes_visible || fuse_visible || armor_sets_visible) ? 0 : 1);
        const bool gear_vis_now = (!recipes_visible && !fuse_visible && !armor_sets_visible && tab <= 3);
        const bool bulk_vis_now = (!recipes_visible && !fuse_visible && !armor_sets_visible && tab >= 4);
        h.publish_i64(h.userdata, "totk.inv.gear_vis", gear_vis_now ? 1 : 0);
        h.publish_i64(h.userdata, "totk.inv.bulk_vis", bulk_vis_now ? 1 : 0);
        h.publish_text(h.userdata, "totk.inv.feedback", state_.inv_feedback_text.c_str());
        // Planificateur Grandes Fées (Liste de courses globale)
        h.publish_i64(h.userdata, "totk.inv.fplan_open", state_.fairy_planner_open ? 1 : 0);
        h.publish_i64(h.userdata, "totk.inv.fplan.f0", (state_.fairy_planner_open && state_.fairy_planner_filter == 0) ? 1 : 0);
        h.publish_i64(h.userdata, "totk.inv.fplan.f1", (state_.fairy_planner_open && state_.fairy_planner_filter == 1) ? 1 : 0);
        if (state_.fairy_planner_open) {
            struct NeedAgg { std::string actor; s32 need; };
            std::vector<NeedAgg> needs;
            u32 total_rupees = 0;
            for (const auto& ar : state_.pouch[3]) {
                if (state_.fairy_planner_filter == 1 && !ar.equipped) continue;
                const auto* upg = totk_extra::FindArmorUpgrade(ar.actor.c_str());
                if (!upg) continue;
                total_rupees += upg->rupees;
                for (int m = 0; m < 3; ++m) {
                    if (!upg->mats[m].actor || !upg->mats[m].actor[0] || upg->mats[m].qty == 0) continue;
                    auto it = std::find_if(needs.begin(), needs.end(), [&](const NeedAgg& n) { return n.actor == upg->mats[m].actor; });
                    if (it != needs.end()) it->need += upg->mats[m].qty;
                    else needs.push_back({upg->mats[m].actor, static_cast<s32>(upg->mats[m].qty)});
                }
            }
            auto bag_qty = [&](const std::string& act) -> s32 {
                s32 q = 0;
                for (const auto& pe : state_.pouch[4]) if (pe.actor == act && pe.value > 0) q += pe.value;
                return q;
            };
            std::stable_sort(needs.begin(), needs.end(), [&](const NeedAgg& a, const NeedAgg& b) {
                const s32 ma = std::max<s32>(0, a.need - bag_qty(a.actor));
                const s32 mb = std::max<s32>(0, b.need - bag_qty(b.actor));
                return ma > mb;
            });
            state_.fairy_planner_actors.clear();
            for (const auto& n : needs) state_.fairy_planner_actors.push_back(n.actor);
            std::snprintf(buf, sizeof(buf), "%s : %zu %s  ·  %u %s",
                          ui_map.inv_fplan_btn, needs.size(),
                          Tr("matériaux", "materials", "Materialien", "materiales", "materiali", "materialen"),
                          total_rupees,
                          Tr("Rubis", "Rupees", "Rubine", "Rupias", "Rupie", "Rupees"));
            h.publish_text(h.userdata, "totk.inv.fplan.summary", buf);
            const size_t fcnt = std::min<size_t>(needs.size(), 24);
            h.publish_i64(h.userdata, "totk.inv.fplan.count", static_cast<s64>(fcnt));
            for (size_t i = 0; i < 24; ++i) {
                char kv[36], ki[36], kn[36], kc[36], ko[36], km[36];
                std::snprintf(kv, sizeof(kv), "totk.inv.fplan.%zu.vis", i);
                std::snprintf(ki, sizeof(ki), "totk.inv.fplan.%zu.icon", i);
                std::snprintf(kn, sizeof(kn), "totk.inv.fplan.%zu.name", i);
                std::snprintf(kc, sizeof(kc), "totk.inv.fplan.%zu.count", i);
                std::snprintf(ko, sizeof(ko), "totk.inv.fplan.%zu.ok", i);
                std::snprintf(km, sizeof(km), "totk.inv.fplan.%zu.miss", i);
                if (i < fcnt) {
                    const auto& n = needs[i];
                    const s32 own = bag_qty(n.actor);
                    const bool ok = (own >= n.need);
                    const auto* info = FindItemInfo(n.actor.c_str());
                    h.publish_i64(h.userdata, kv, 1);
                    h.publish_i64(h.userdata, ko, ok ? 1 : 0);
                    h.publish_i64(h.userdata, km, ok ? 0 : 1);
                    h.publish_text(h.userdata, ki, GetItemIconPath(n.actor.c_str(), info, 4).c_str());
                    h.publish_text(h.userdata, kn, LocalizedItemName(n.actor, info).c_str());
                    std::snprintf(buf, sizeof(buf), "%d / %d", own, n.need);
                    h.publish_text(h.userdata, kc, buf);
                } else {
                    h.publish_i64(h.userdata, kv, 0);
                    h.publish_i64(h.userdata, ko, 0);
                    h.publish_i64(h.userdata, km, 0);
                }
            }
        } else {
            for (size_t i = 0; i < 24; ++i) {
                char kv[36], ko[36], km[36];
                std::snprintf(kv, sizeof(kv), "totk.inv.fplan.%zu.vis", i);
                std::snprintf(ko, sizeof(ko), "totk.inv.fplan.%zu.ok", i);
                std::snprintf(km, sizeof(km), "totk.inv.fplan.%zu.miss", i);
                h.publish_i64(h.userdata, kv, 0);
                h.publish_i64(h.userdata, ko, 0);
                h.publish_i64(h.userdata, km, 0);
            }
        }

        // Comparateur & Simulateur d'amalgames d'armes
        h.publish_i64(h.userdata, "totk.inv.fsim_open", state_.fuse_sim_open ? 1 : 0);
        if (state_.fuse_sim_open) {
            state_.fuse_sim_wpn_list.clear();
            for (size_t wi = 0; wi < state_.pouch[0].size() && state_.fuse_sim_wpn_list.size() < 16; ++wi) {
                state_.fuse_sim_wpn_list.push_back(wi);
            }
            state_.fuse_sim_mat_list.clear();
            for (size_t mi = 0; mi < state_.pouch[4].size(); ++mi) {
                if (totk_combat::GetAttachmentDamage(state_.pouch[4][mi].actor.c_str()) > 0) {
                    state_.fuse_sim_mat_list.push_back(mi);
                }
            }
            std::stable_sort(state_.fuse_sim_mat_list.begin(), state_.fuse_sim_mat_list.end(), [&](size_t a, size_t b) {
                return totk_combat::GetAttachmentDamage(state_.pouch[4][a].actor.c_str()) >
                       totk_combat::GetAttachmentDamage(state_.pouch[4][b].actor.c_str());
            });
            if (state_.fuse_sim_mat_list.size() > 16) state_.fuse_sim_mat_list.resize(16);

            for (size_t i = 0; i < 16; ++i) {
                char kwv[32], kws[32], kwi[32], kwn[32], kmv[32], kms[32], kmi[32], kmn[32];
                std::snprintf(kwv, sizeof(kwv), "totk.inv.fsim.w.%zu.vis", i);
                std::snprintf(kws, sizeof(kws), "totk.inv.fsim.w.%zu.sel", i);
                std::snprintf(kwi, sizeof(kwi), "totk.inv.fsim.w.%zu.icon", i);
                std::snprintf(kwn, sizeof(kwn), "totk.inv.fsim.w.%zu.name", i);
                std::snprintf(kmv, sizeof(kmv), "totk.inv.fsim.m.%zu.vis", i);
                std::snprintf(kms, sizeof(kms), "totk.inv.fsim.m.%zu.sel", i);
                std::snprintf(kmi, sizeof(kmi), "totk.inv.fsim.m.%zu.icon", i);
                std::snprintf(kmn, sizeof(kmn), "totk.inv.fsim.m.%zu.name", i);
                if (i < state_.fuse_sim_wpn_list.size()) {
                    const auto& wp = state_.pouch[0][state_.fuse_sim_wpn_list[i]];
                    h.publish_i64(h.userdata, kwv, 1);
                    h.publish_i64(h.userdata, kws, (static_cast<s64>(i) == state_.fuse_sim_wpn_idx) ? 1 : 0);
                    h.publish_text(h.userdata, kwi, wp.icon.c_str());
                    std::snprintf(buf, sizeof(buf), "%s (%d)", wp.name_fr.c_str(), wp.base_power);
                    h.publish_text(h.userdata, kwn, buf);
                } else {
                    h.publish_i64(h.userdata, kwv, 0);
                    h.publish_i64(h.userdata, kws, 0);
                }
                if (i < state_.fuse_sim_mat_list.size()) {
                    const auto& mt = state_.pouch[4][state_.fuse_sim_mat_list[i]];
                    const int fd = totk_combat::GetAttachmentDamage(mt.actor.c_str());
                    h.publish_i64(h.userdata, kmv, 1);
                    h.publish_i64(h.userdata, kms, (static_cast<s64>(i) == state_.fuse_sim_mat_idx) ? 1 : 0);
                    h.publish_text(h.userdata, kmi, mt.icon.c_str());
                    std::snprintf(buf, sizeof(buf), "+%d · %s", fd, mt.name_fr.c_str());
                    h.publish_text(h.userdata, kmn, buf);
                } else {
                    h.publish_i64(h.userdata, kmv, 0);
                    h.publish_i64(h.userdata, kms, 0);
                }
            }
            if (!state_.fuse_sim_wpn_list.empty() && !state_.fuse_sim_mat_list.empty()) {
                const size_t wi = state_.fuse_sim_wpn_list[static_cast<size_t>(std::clamp<s64>(state_.fuse_sim_wpn_idx, 0, static_cast<s64>(state_.fuse_sim_wpn_list.size() - 1)))];
                const size_t mi = state_.fuse_sim_mat_list[static_cast<size_t>(std::clamp<s64>(state_.fuse_sim_mat_idx, 0, static_cast<s64>(state_.fuse_sim_mat_list.size() - 1)))];
                const auto& wp = state_.pouch[0][wi];
                const auto& mt = state_.pouch[4][mi];
                int fpow = totk_combat::GetAttachmentDamage(mt.actor.c_str());
                const auto* wt = totk_extra::FindWeaponTrait(wp.actor.c_str());
                const u32 wtr = wt ? wt->traits : 0u;
                const u8 af = totk_extra::GetAttachSubFlags(mt.actor.c_str());
                if ((wtr & totk_extra::WT_FUSE_2X) && fpow > 0) fpow *= 2;
                if ((wtr & totk_extra::WT_ZONAI) && wt && wt->zonai_add > 0 && (af & 1)) fpow += wt->zonai_add;
                const int sim_base = wp.base_power + fpow;
                double mult = 1.0;
                std::string tags;
                if (wtr & totk_extra::WT_WATER_2X) { mult *= 2.0; tags += "Zora x2 "; }
                if (wtr & totk_extra::WT_ROYAL_GUARD_2X) { mult *= 2.0; tags += "Garde x2 "; }
                if (wtr & totk_extra::WT_KNIGHT_2X) { mult *= 2.0; tags += "Chev. x2 "; }
                if ((wtr & totk_extra::WT_BONE) || (af & 2)) { mult *= 1.8; tags += "Os x1.8 "; }
                const long max_eff = std::lround(sim_base * mult);
                const s32 new_dur = totk_combat::GetEquipBaseLife(wp.actor.c_str()) + 25;
                std::snprintf(buf, sizeof(buf), "%s + %s", wp.name_fr.c_str(), mt.name_fr.c_str());
                h.publish_text(h.userdata, "totk.inv.fsim.title", buf);
                if (max_eff > sim_base) {
                    std::snprintf(buf, sizeof(buf), "%s %d -> %d (Max %ld · %s)  ·  %s +%d (%d)",
                                  ui_map.stat_atk, wp.total_power, sim_base, max_eff, tags.c_str(), ui_map.stat_dur, 25, new_dur);
                } else {
                    std::snprintf(buf, sizeof(buf), "%s %d -> %d  ·  %s +%d (%d)",
                                  ui_map.stat_atk, wp.total_power, sim_base, ui_map.stat_dur, 25, new_dur);
                }
                h.publish_text(h.userdata, "totk.inv.fsim.result", buf);
            } else {
                h.publish_text(h.userdata, "totk.inv.fsim.title",
                               Tr("Sélectionnez arme et matériau", "Select weapon and material",
                                  "Waffe und Material wählen", "Elige arma y material",
                                  "Scegli arma e materiale", "Kies wapen en materiaal"));
                h.publish_text(h.userdata, "totk.inv.fsim.result", "");
            }
        } else {
            for (size_t i = 0; i < 16; ++i) {
                char kwv[32], kws[32], kmv[32], kms[32];
                std::snprintf(kwv, sizeof(kwv), "totk.inv.fsim.w.%zu.vis", i);
                std::snprintf(kws, sizeof(kws), "totk.inv.fsim.w.%zu.sel", i);
                std::snprintf(kmv, sizeof(kmv), "totk.inv.fsim.m.%zu.vis", i);
                std::snprintf(kms, sizeof(kms), "totk.inv.fsim.m.%zu.sel", i);
                h.publish_i64(h.userdata, kwv, 0);
                h.publish_i64(h.userdata, kws, 0);
                h.publish_i64(h.userdata, kmv, 0);
                h.publish_i64(h.userdata, kms, 0);
            }
        }

        h.publish_i64(h.userdata, "totk.inv.has_feedback", state_.inv_feedback_text.empty() ? 0 : 1);
        h.publish_i64(h.userdata, "totk.inv.count", static_cast<s64>(filtered_idx.size()));

        {
            // Full Interactive RomFS Grimoire de Recettes (173 recettes officielles) -> Continuous native scroll
            static const auto s_rec_keys = []() {
                struct RecKeys {
                    char vis[28];
                    char ready[28];
                    char sel[28];
                    char title[28];
                    char kind[28];
                    char status[28];
                    char icon[28];
                    char ing1[28];
                    char eff_icon[32];
                    char has_eff[32];
                    char is_fav[32];
                };
                std::array<RecKeys, 360> arr{};
                for (size_t i = 0; i < arr.size(); ++i) {
                    std::snprintf(arr[i].vis,      sizeof(arr[i].vis),      "totk.inv.grec.%zu.vis", i);
                    std::snprintf(arr[i].ready,    sizeof(arr[i].ready),    "totk.inv.grec.%zu.ready", i);
                    std::snprintf(arr[i].sel,      sizeof(arr[i].sel),      "totk.inv.grec.%zu.sel", i);
                    std::snprintf(arr[i].title,    sizeof(arr[i].title),    "totk.inv.grec.%zu.title", i);
                    std::snprintf(arr[i].kind,     sizeof(arr[i].kind),     "totk.inv.grec.%zu.kind", i);
                    std::snprintf(arr[i].status,   sizeof(arr[i].status),   "totk.inv.grec.%zu.status", i);
                    std::snprintf(arr[i].icon,     sizeof(arr[i].icon),     "totk.inv.grec.%zu.icon", i);
                    std::snprintf(arr[i].ing1,     sizeof(arr[i].ing1),     "totk.inv.grec.%zu.ing1", i);
                    std::snprintf(arr[i].eff_icon, sizeof(arr[i].eff_icon), "totk.inv.grec.%zu.eff_icon", i);
                    std::snprintf(arr[i].has_eff,  sizeof(arr[i].has_eff),  "totk.inv.grec.%zu.has_eff", i);
                    std::snprintf(arr[i].is_fav,   sizeof(arr[i].is_fav),   "totk.inv.grec.%zu.is_fav", i);
                }
                return arr;
            }();

            auto effect_icon_for_id = [](uint8_t eid) -> const char* {
                switch (eid) {
                    case totk_recipes::EFF_LifeMaxUp:            return "module:totk:bonus/LifeMaxUp";
                    case totk_recipes::EFF_LifeRepair:           return "module:totk:bonus/LifeRepair";
                    case totk_recipes::EFF_MiasmaGuard:          return "module:totk:bonus/MiasmaGuard";
                    case totk_recipes::EFF_StaminaRecover:       return "module:totk:bonus/StaminaRecover";
                    case totk_recipes::EFF_ExStaminaMaxUp:       return "module:totk:bonus/ExStaminaMaxUp";
                    case totk_recipes::EFF_ResistCold:           return "module:totk:bonus/ResistCold";
                    case totk_recipes::EFF_ResistHot:            return "module:totk:bonus/ResistHot";
                    case totk_recipes::EFF_ResistElectric:       return "module:totk:bonus/ResistElectric";
                    case totk_recipes::EFF_ResistBurn:           return "module:totk:bonus/ResistBurn";
                    case totk_recipes::EFF_AllSpeed:             return "module:totk:bonus/AllSpeed";
                    case totk_recipes::EFF_AttackUp:             return "module:totk:bonus/AttackUp";
                    case totk_recipes::EFF_DefenseUp:            return "module:totk:bonus/DefenseUp";
                    case totk_recipes::EFF_QuietnessUp:          return "module:totk:bonus/QuietnessUp";
                    case totk_recipes::EFF_NotSlippy:            return "module:totk:bonus/NotSlippy";
                    case totk_recipes::EFF_SwimSpeedUp:          return "module:totk:bonus/SwimSpeedUp";
                    case totk_recipes::EFF_LightEmission:        return "module:totk:bonus/LightEmission";
                    case totk_recipes::EFF_AttackUpCold:         return "module:totk:bonus/AttackUpCold";
                    case totk_recipes::EFF_AttackUpHot:          return "module:totk:bonus/AttackUpHot";
                    case totk_recipes::EFF_AttackUpThunderstorm: return "module:totk:bonus/AttackUpThunderstorm";
                    default:                                     return "module:totk:ui/icon_heart";
                }
            };

            if (!recipes_visible) {
                h.publish_i64(h.userdata, "totk.inv.grec_count", 0);
                for (int kf = 0; kf < 4; ++kf) {
                    char kfs[36];
                    std::snprintf(kfs, sizeof(kfs), "totk.inv.rec_kfilter.%d.sel", kf);
                    h.publish_i64(h.userdata, kfs, 0);
                }
                for (size_t i = 0; i < s_rec_keys.size(); ++i) {
                    h.publish_i64(h.userdata, s_rec_keys[i].vis, 0);
                    h.publish_i64(h.userdata, s_rec_keys[i].ready, 0);
                    h.publish_i64(h.userdata, s_rec_keys[i].sel, 0);
                    h.publish_i64(h.userdata, s_rec_keys[i].has_eff, 0);
                    h.publish_i64(h.userdata, s_rec_keys[i].is_fav, 0);
                }
                h.publish_i64(h.userdata, "totk.inv.rsel.ready", 0);
                h.publish_i64(h.userdata, "totk.inv.rsel.is_fav", 0);
                h.publish_text(h.userdata, "totk.inv.rsel.fav_btn", "");
                h.publish_text(h.userdata, "totk.inv.rsel.eff_icon", "module:totk:ui/icon_heart");
                h.publish_text(h.userdata, "totk.inv.rsel.eff_label", "");
                h.publish_text(h.userdata, "totk.inv.rsel.sim_line", "");
                for (int gi = 0; gi < 5; ++gi) {
                    char kg_vis[40], kg_ok[40];
                    std::snprintf(kg_vis, sizeof(kg_vis), "totk.inv.rsel.ing.%d.vis", gi);
                    std::snprintf(kg_ok,  sizeof(kg_ok),  "totk.inv.rsel.ing.%d.ok", gi);
                    h.publish_i64(h.userdata, kg_vis, 0);
                    h.publish_i64(h.userdata, kg_ok, 0);
                }
            } else {
            const auto stock = totk_recipes::build_stock(state_.pouch[4]);
            const auto vis = BuildVisibleRecipes(stock);
            const auto& cat = totk_recipes::recipe_catalog();
            if (!vis.empty() && std::find(vis.begin(), vis.end(), state_.recipes_state.selected_idx) == vis.end()) {
                state_.recipes_state.select_recipe(vis.front(), stock);
            }
            h.publish_text(h.userdata, "totk.inv.custom_rec_btn",
                           state_.custom_rec_builder_open
                               ? Tr("RETOUR", "BACK", "ZURÜCK", "VOLVER", "INDIETRO", "TERUG")
                               : Tr("+ PERSO", "+ CUSTOM", "+ EIGEN", "+ PROPIA", "+ PERS.", "+ EIGEN"));

            for (int kf = 0; kf < 4; ++kf) {
                char kfs[36];
                std::snprintf(kfs, sizeof(kfs), "totk.inv.rec_kfilter.%d.sel", kf);
                h.publish_i64(h.userdata, kfs, (!state_.custom_rec_builder_open && state_.recipes_state.kind_filter == kf) ? 1 : 0);
            }
            const char* eff_lbl = nullptr;
            if (state_.custom_rec_builder_open) {
                eff_lbl = Tr("SAC MATÉRIAUX", "MATERIALS BAG", "MATERIAL-TASCHE", "MATERIALES", "MATERIALI", "MATERIALENTAS");
            } else if (state_.recipes_state.eff_filter == totk_recipes::EFF_None) {
                eff_lbl = Tr("EFFET : TOUS", "EFFECT: ALL", "EFFEKT: ALLE", "EFECTO: TODOS", "EFFETTO: TUTTI", "EFFECT: ALLE");
            } else {
                const uint8_t ef = state_.recipes_state.eff_filter;
                eff_lbl = LocalizedCookEffLabel(ef);
            }
            h.publish_text(h.userdata, "totk.inv.rec_eff_label", eff_lbl);

            auto sim_actors_summary = [&](const std::vector<std::string>& actors, uint8_t& out_eff,
                                          char* eff_txt, size_t eff_n, char* line_txt, size_t line_n) {
                int sim_hp_q = 0, sim_pot = 0, sim_dur_s = 0;
                uint8_t sim_eff = totk_recipes::EFF_None;
                for (const auto& act : actors) {
                    if (const auto* mc = totk_recipes::find_material_cook_info(act)) {
                        sim_hp_q += mc->hp_recover * 2;
                        if (mc->effect_id != totk_recipes::EFF_None && mc->effect_id != totk_recipes::EFF_LifeRecover) {
                            if (sim_eff == totk_recipes::EFF_None) sim_eff = mc->effect_id;
                        }
                    }
                }
                if (sim_eff == totk_recipes::EFF_None) sim_eff = totk_recipes::EFF_LifeRecover;
                const auto& rule = totk_extra::kCookEffectRules[sim_eff < 21 ? sim_eff : 0];
                for (const auto& act : actors) {
                    if (const auto* mc = totk_recipes::find_material_cook_info(act)) {
                        if (mc->effect_id == sim_eff) {
                            sim_pot += mc->effect_level;
                            sim_dur_s += rule.base_time;
                        }
                        if (mc->effect_time > 0) sim_dur_s += mc->effect_time / 30;
                    }
                }
                sim_hp_q = std::min(sim_hp_q, 160);
                out_eff = sim_eff;
                char sim_hp_txt[32]{};
                if (sim_hp_q >= 120) std::snprintf(sim_hp_txt, sizeof(sim_hp_txt), "MAX");
                else if (sim_hp_q <= 0) std::snprintf(sim_hp_txt, sizeof(sim_hp_txt), "0c");
                else if ((sim_hp_q % 4) == 0) std::snprintf(sim_hp_txt, sizeof(sim_hp_txt), "%dc", sim_hp_q / 4);
                else if ((sim_hp_q % 2) == 0) std::snprintf(sim_hp_txt, sizeof(sim_hp_txt), "%d.5c", sim_hp_q / 4);
                else std::snprintf(sim_hp_txt, sizeof(sim_hp_txt), "%d.%dc", sim_hp_q / 4, (sim_hp_q % 4) * 25);
                if (actors.empty()) {
                    std::snprintf(eff_txt, eff_n, "Choisissez jusqu'à 5 ingrédients");
                    std::snprintf(line_txt, line_n, "Touchez un ingrédient à gauche");
                } else if (sim_eff == totk_recipes::EFF_LifeRecover) {
                    std::snprintf(eff_txt, eff_n, "Soin · %s", sim_hp_q >= 120 ? "SOIN COMPLET" : sim_hp_txt);
                    std::snprintf(line_txt, line_n, "Soin: %s · %zu ingr. (Crit: +3c/+05:00)",
                                  sim_hp_q > 0 ? sim_hp_txt : "0c", actors.size());
                } else if (sim_eff == totk_recipes::EFF_LifeMaxUp) {
                    int yq = std::clamp<int>((sim_pot * static_cast<int>(rule.rate_x100)) / 100, rule.min_lv, rule.max_lv);
                    std::snprintf(eff_txt, eff_n, "Max +%d.%d Coeurs Jaunes", yq / 4, (yq % 4) * 25 / 10);
                    std::snprintf(line_txt, line_n, "Soin complet + bonus selon votre sac");
                } else if (sim_eff == totk_recipes::EFF_LifeRepair) {
                    int rq = std::clamp<int>((sim_pot * static_cast<int>(rule.rate_x100)) / 100, rule.min_lv, rule.max_lv);
                    std::snprintf(eff_txt, eff_n, "Soin Miasmes +%d Coeurs", std::max(1, rq / 4));
                    std::snprintf(line_txt, line_n, "Soin: %s · %zu ingr.", sim_hp_q > 0 ? sim_hp_txt : "0c", actors.size());
                } else if (sim_eff == totk_recipes::EFF_StaminaRecover || sim_eff == totk_recipes::EFF_ExStaminaMaxUp) {
                    int sv = std::clamp<int>((sim_pot * static_cast<int>(rule.rate_x100)) / 100, rule.min_lv, rule.max_lv);
                    std::snprintf(eff_txt, eff_n, "%s +%d.%d roue(s)", totk_recipes::effect_label_fr(sim_eff), sv / 5, (sv % 5) * 2);
                    std::snprintf(line_txt, line_n, "Soin: %s · %zu ingr.", sim_hp_q > 0 ? sim_hp_txt : "0c", actors.size());
                } else {
                    int lv = std::clamp<int>((sim_pot * static_cast<int>(rule.rate_x100)) / 100, rule.min_lv, rule.max_lv);
                    std::snprintf(eff_txt, eff_n, "%s Nv.%d · %02d:%02d",
                                  totk_recipes::effect_label_fr(sim_eff), lv, sim_dur_s / 60, sim_dur_s % 60);
                    std::snprintf(line_txt, line_n, "Soin: %s · %zu ingr. (Crit: +3c/+05:00)",
                                  sim_hp_q > 0 ? sim_hp_txt : "0c", actors.size());
                }
            };

            auto resolve_eff_id = [&](const totk_recipes::RecipeRule& rr, const std::vector<std::string>& wit) -> uint8_t {
                for (const auto& w_act : wit) {
                    if (const auto* mc = totk_recipes::find_material_cook_info(w_act)) {
                        if (mc->effect_id != 0) return mc->effect_id;
                    }
                }
                for (const auto& grp : rr.groups) {
                    if (grp.empty()) continue;
                    if (const auto* mc = totk_recipes::find_material_cook_info(grp[0])) {
                        if (mc->effect_id != 0) return mc->effect_id;
                    }
                }
                return totk_recipes::EFF_LifeRecover;
            };

            if (state_.custom_rec_builder_open) {
                const size_t n_mats = std::min<size_t>(state_.pouch[4].size(), s_rec_keys.size());
                h.publish_i64(h.userdata, "totk.inv.grec_count", static_cast<s64>(n_mats));
                char hd_buf[64], pgbuf[48];
                std::snprintf(hd_buf, sizeof(hd_buf), "ATELIER RECETTE (%zu/12)", state_.custom_recipes.size());
                std::snprintf(pgbuf, sizeof(pgbuf), "%zu ingrédients", n_mats);
                h.publish_text(h.userdata, "totk.inv.rec_header", hd_buf);
                h.publish_text(h.userdata, "totk.inv.rec_page_text", pgbuf);
                for (size_t i = 0; i < s_rec_keys.size(); ++i) {
                    const auto& rk = s_rec_keys[i];
                    if (i < n_mats) {
                        const auto& mp = state_.pouch[4][i];
                        const auto* mc = totk_recipes::find_material_cook_info(mp.actor);
                        const uint8_t eff = (mc && mc->effect_id != 0) ? mc->effect_id : totk_recipes::EFF_LifeRecover;
                        h.publish_i64(h.userdata, rk.vis, 1);
                        h.publish_i64(h.userdata, rk.ready, 1);
                        h.publish_i64(h.userdata, rk.sel, 0);
                        h.publish_i64(h.userdata, rk.is_fav, 0);
                        h.publish_text(h.userdata, rk.title, mp.name_fr.c_str());
                        char sub[48];
                        std::snprintf(sub, sizeof(sub), "%s · x%d", totk_recipes::effect_label_fr(eff), mp.value);
                        h.publish_text(h.userdata, rk.kind, sub);
                        h.publish_text(h.userdata, rk.status, "+ AJOUT");
                        h.publish_text(h.userdata, rk.icon, mp.icon.c_str());
                        h.publish_text(h.userdata, rk.ing1, mp.icon.c_str());
                        h.publish_i64(h.userdata, rk.has_eff, (mc && mc->effect_id > 1) ? 1 : 0);
                        h.publish_text(h.userdata, rk.eff_icon, effect_icon_for_id(eff));
                    } else {
                        h.publish_i64(h.userdata, rk.vis, 0);
                        h.publish_i64(h.userdata, rk.ready, 0);
                        h.publish_i64(h.userdata, rk.sel, 0);
                        h.publish_i64(h.userdata, rk.has_eff, 0);
                        h.publish_i64(h.userdata, rk.is_fav, 0);
                    }
                }
                std::vector<std::string> draft_actors;
                for (const auto& a : state_.custom_rec_draft) if (!a.empty()) draft_actors.push_back(a);
                uint8_t sim_eff = totk_recipes::EFF_LifeRecover;
                char sim_eff_txt[96]{}, sim_line_txt[96]{};
                sim_actors_summary(draft_actors, sim_eff, sim_eff_txt, sizeof(sim_eff_txt), sim_line_txt, sizeof(sim_line_txt));
                const std::string rico = draft_actors.empty() ? "module:totk:ui/icon_heart" : (std::string("module:totk:icon/") + draft_actors[0]);
                h.publish_text(h.userdata, "totk.inv.rsel.icon", rico.c_str());
                h.publish_text(h.userdata, "totk.inv.rsel.eff_icon", effect_icon_for_id(sim_eff));
                h.publish_text(h.userdata, "totk.inv.rsel.eff_label", sim_eff_txt);
                h.publish_text(h.userdata, "totk.inv.rsel.sim_line", sim_line_txt);
                h.publish_i64(h.userdata, "totk.inv.rsel.is_fav", !draft_actors.empty() ? 1 : 0);
                h.publish_text(h.userdata, "totk.inv.rsel.fav_btn", ui_map.inv_sets_save);
                h.publish_text(h.userdata, "totk.inv.rsel.title",
                               Tr("Recette personnalisée", "Custom recipe", "Eigenes Rezept",
                                  "Receta personalizada", "Ricetta personalizzata", "Eigen recept"));
                const auto hold_slots = BuildHoldSlotsForActors(draft_actors);
                const bool hold_ok = !hold_slots.empty();
                h.publish_i64(h.userdata, "totk.inv.rsel.ready", hold_ok ? 1 : 0);
                h.publish_text(h.userdata, "totk.inv.rsel.btn",
                               hold_ok ? (state_.bridge.armed ? Tr("PRENDRE EN MAIN", "HOLD ITEMS", "IN DIE HAND", "TOMAR EN MANO", "PRENDI IN MANO", "VASTHOUDEN")
                                                              : Tr("BRIDGE INACTIF", "BRIDGE INACTIVE", "BRIDGE INAKTIV", "BRIDGE INACTIVO", "BRIDGE INATTIVO", "BRIDGE INACTIEF"))
                                       : (draft_actors.empty() ? Tr("CHOISIR INGRÉDIENTS", "CHOOSE INGREDIENTS", "ZUTATEN WÄHLEN", "ELIGE INGREDIENTES", "SCEGLI INGREDIENTI", "KIES INGREDIËNTEN")
                                                               : Tr("INGRÉDIENTS INSUFFISANTS", "MISSING INGREDIENTS", "ZUTATEN FEHLEN", "FALTAN INGREDIENTES", "INGREDIENTI MANCANTI", "ONVOLDOENDE")));
                for (int gi = 0; gi < 5; ++gi) {
                    char kg_vis[40], kg_ico[40], kg_name[40], kg_qty[40], kg_opts[40], kg_ok[40];
                    std::snprintf(kg_vis,  sizeof(kg_vis),  "totk.inv.rsel.ing.%d.vis", gi);
                    std::snprintf(kg_ico,  sizeof(kg_ico),  "totk.inv.rsel.ing.%d.icon", gi);
                    std::snprintf(kg_name, sizeof(kg_name), "totk.inv.rsel.ing.%d.name", gi);
                    std::snprintf(kg_qty,  sizeof(kg_qty),  "totk.inv.rsel.ing.%d.qty", gi);
                    std::snprintf(kg_opts, sizeof(kg_opts), "totk.inv.rsel.ing.%d.opts", gi);
                    std::snprintf(kg_ok,   sizeof(kg_ok),   "totk.inv.rsel.ing.%d.ok", gi);
                    const std::string& act = state_.custom_rec_draft[static_cast<size_t>(gi)];
                    const bool is_cur_slot = (gi == state_.custom_rec_slot);
                    h.publish_i64(h.userdata, kg_vis, 1);
                    h.publish_i64(h.userdata, kg_ok, (!act.empty() || is_cur_slot) ? 1 : 0);
                    if (!act.empty()) {
                        const auto* info = FindItemInfo(act.c_str());
                        const std::string nm = LocalizedItemName(act, info);
                        const std::string ico = std::string("module:totk:icon/") + act;
                        const auto st_it = stock.find(act);
                        const int32_t qty = (st_it != stock.end()) ? st_it->second.total_qty : 0;
                        char qb[24]; std::snprintf(qb, sizeof(qb), "x%d", qty);
                        h.publish_text(h.userdata, kg_ico, ico.c_str());
                        h.publish_text(h.userdata, kg_name, nm.c_str());
                        h.publish_text(h.userdata, kg_qty, qb);
                        h.publish_text(h.userdata, kg_opts, is_cur_slot ? ui_map.map_clear : ui_map.status_active);
                    } else {
                        char sl[24]; std::snprintf(sl, sizeof(sl), "%s %d",
                                                   Tr("Emplacement", "Slot", "Platz", "Ranura", "Slot", "Vak"), gi + 1);
                        h.publish_text(h.userdata, kg_ico, "module:totk:ui/icon_heart");
                        h.publish_text(h.userdata, kg_name, sl);
                        h.publish_text(h.userdata, kg_qty, is_cur_slot ? ui_map.status_active : "");
                        h.publish_text(h.userdata, kg_opts, "");
                    }
                }
            } else {
            const size_t n_cust = state_.custom_recipes.size();
            const size_t grec_total = std::min<size_t>(n_cust + vis.size(), s_rec_keys.size());
            h.publish_i64(h.userdata, "totk.inv.grec_count", static_cast<s64>(grec_total));
            char pgbuf[48], hd_buf[64];
            std::snprintf(pgbuf, sizeof(pgbuf), "%zu %s", n_cust + vis.size(),
                          Tr("recettes", "recipes", "Rezepte", "recetas", "ricette", "recepten"));
            h.publish_text(h.userdata, "totk.inv.rec_page_text", pgbuf);
            std::snprintf(hd_buf, sizeof(hd_buf), "GRIMOIRE (%zu / %zu)", n_cust + vis.size(), n_cust + cat.size());
            h.publish_text(h.userdata, "totk.inv.rec_header", hd_buf);

            for (size_t i = 0; i < s_rec_keys.size(); ++i) {
                const auto& rk = s_rec_keys[i];
                if (i < n_cust) {
                    const auto& cr = state_.custom_recipes[i];
                    const bool is_rdy = !BuildHoldSlotsForActors(cr.actors).empty();
                    const bool is_sel = (static_cast<s64>(i) == state_.custom_rec_selected);
                    uint8_t ceff = totk_recipes::EFF_LifeRecover;
                    char et[96]{}, lt[96]{};
                    sim_actors_summary(cr.actors, ceff, et, sizeof(et), lt, sizeof(lt));
                    h.publish_i64(h.userdata, rk.vis, 1);
                    h.publish_i64(h.userdata, rk.ready, (is_rdy && !is_sel) ? 1 : 0);
                    h.publish_i64(h.userdata, rk.sel, is_sel ? 1 : 0);
                    h.publish_i64(h.userdata, rk.is_fav, 1);
                    h.publish_text(h.userdata, rk.title, cr.name.c_str());
                    char sub[64];
                    std::snprintf(sub, sizeof(sub), "%s · %zu ingr.",
                                  Tr("PERSO", "CUSTOM", "EIGEN", "PROPIA", "PERS.", "EIGEN"), cr.actors.size());
                    h.publish_text(h.userdata, rk.kind, sub);
                    h.publish_text(h.userdata, rk.status,
                                   is_rdy ? Tr("PRÊT", "READY", "BEREIT", "LISTO", "PRONTO", "KLAAR")
                                          : Tr("MANQUE", "MISSING", "FEHLT", "FALTA", "MANCA", "MIST"));
                    const std::string iico = std::string("module:totk:icon/") + cr.actors[0];
                    h.publish_text(h.userdata, rk.icon, iico.c_str());
                    h.publish_text(h.userdata, rk.ing1, iico.c_str());
                    h.publish_i64(h.userdata, rk.has_eff, 1);
                    h.publish_text(h.userdata, rk.eff_icon, effect_icon_for_id(ceff));
                } else if (i < grec_total) {
                    const size_t ridx = vis[i - n_cust];
                    const auto& rr = cat[ridx];
                    const auto wit = totk_recipes::recipe_witness(rr, stock);
                    const bool is_rdy = !wit.empty();
                    const bool is_sel = (state_.custom_rec_selected < 0 && ridx == state_.recipes_state.selected_idx);
                    const std::string rtitle = LocalizedItemName(rr.result, FindItemInfo(rr.result));
                    const bool is_fav = IsFavRecipe(rr.result) || IsFavRecipe(rtitle.c_str());
                    h.publish_i64(h.userdata, rk.vis, 1);
                    h.publish_i64(h.userdata, rk.ready, (is_rdy && !is_sel) ? 1 : 0);
                    h.publish_i64(h.userdata, rk.sel, is_sel ? 1 : 0);
                    h.publish_i64(h.userdata, rk.is_fav, is_fav ? 1 : 0);
                    h.publish_text(h.userdata, rk.title, rtitle.c_str());
                    const char* kstr = (rr.kind == 1)
                        ? Tr("Remède", "Elixir", "Medizin", "Elixir", "Pozione", "Elixer")
                        : ((rr.kind == 2) ? Tr("Spécial", "Special", "Spezial", "Especial", "Speciale", "Speciaal")
                                          : Tr("Plat", "Meal", "Gericht", "Plato", "Piatto", "Gerecht"));
                    char sub[64];
                    if (is_fav) {
                        std::snprintf(sub, sizeof(sub), "FAV · %s · %zu ingr.", kstr, rr.groups.size());
                    } else {
                        std::snprintf(sub, sizeof(sub), "%s · %zu ingr.", kstr, rr.groups.size());
                    }
                    h.publish_text(h.userdata, rk.kind, sub);
                    h.publish_text(h.userdata, rk.status,
                                   is_rdy ? Tr("PRÊT", "READY", "BEREIT", "LISTO", "PRONTO", "KLAAR")
                                          : Tr("MANQUE", "MISSING", "FEHLT", "FALTA", "MANCA", "MIST"));
                    const std::string rico = std::string("module:totk:icon/") + rr.result;
                    h.publish_text(h.userdata, rk.icon, rico.c_str());
                    const std::string& first_a = is_rdy ? wit[0] : rr.groups[0][0];
                    const std::string iico = std::string("module:totk:icon/") + first_a;
                    h.publish_text(h.userdata, rk.ing1, iico.c_str());
                    h.publish_i64(h.userdata, rk.has_eff, 1);
                    h.publish_text(h.userdata, rk.eff_icon, effect_icon_for_id(resolve_eff_id(rr, wit)));
                } else {
                    h.publish_i64(h.userdata, rk.vis, 0);
                    h.publish_i64(h.userdata, rk.ready, 0);
                    h.publish_i64(h.userdata, rk.sel, 0);
                    h.publish_i64(h.userdata, rk.has_eff, 0);
                    h.publish_i64(h.userdata, rk.is_fav, 0);
                }
            }

            if (state_.custom_rec_selected >= 0 &&
                static_cast<size_t>(state_.custom_rec_selected) < state_.custom_recipes.size()) {
                const auto& cr = state_.custom_recipes[static_cast<size_t>(state_.custom_rec_selected)];
                uint8_t sim_eff = totk_recipes::EFF_LifeRecover;
                char sim_eff_txt[96]{}, sim_line_txt[96]{};
                sim_actors_summary(cr.actors, sim_eff, sim_eff_txt, sizeof(sim_eff_txt), sim_line_txt, sizeof(sim_line_txt));
                const std::string rico = std::string("module:totk:icon/") + cr.actors[0];
                h.publish_text(h.userdata, "totk.inv.rsel.icon", rico.c_str());
                h.publish_text(h.userdata, "totk.inv.rsel.eff_icon", effect_icon_for_id(sim_eff));
                h.publish_text(h.userdata, "totk.inv.rsel.eff_label", sim_eff_txt);
                h.publish_text(h.userdata, "totk.inv.rsel.sim_line", sim_line_txt);
                h.publish_i64(h.userdata, "totk.inv.rsel.is_fav", 1);
                h.publish_text(h.userdata, "totk.inv.rsel.fav_btn", "SUPPR.");
                h.publish_text(h.userdata, "totk.inv.rsel.title", cr.name.c_str());
                const auto hold_slots = BuildHoldSlotsForActors(cr.actors);
                const bool hold_ok = !hold_slots.empty();
                h.publish_i64(h.userdata, "totk.inv.rsel.ready", hold_ok ? 1 : 0);
                h.publish_text(h.userdata, "totk.inv.rsel.btn",
                               hold_ok ? (state_.bridge.armed ? Tr("PRENDRE EN MAIN", "HOLD ITEMS", "IN DIE HAND", "TOMAR EN MANO", "PRENDI IN MANO", "VASTHOUDEN")
                                                              : Tr("BRIDGE INACTIF", "BRIDGE INACTIVE", "BRIDGE INAKTIV", "BRIDGE INACTIVO", "BRIDGE INATTIVO", "BRIDGE INACTIEF"))
                                       : Tr("INGRÉDIENTS INSUFFISANTS", "MISSING INGREDIENTS", "ZUTATEN FEHLEN", "FALTAN INGREDIENTES", "INGREDIENTI MANCANTI", "ONVOLDOENDE"));
                for (int gi = 0; gi < 5; ++gi) {
                    char kg_vis[40], kg_ico[40], kg_name[40], kg_qty[40], kg_opts[40], kg_ok[40];
                    std::snprintf(kg_vis,  sizeof(kg_vis),  "totk.inv.rsel.ing.%d.vis", gi);
                    std::snprintf(kg_ico,  sizeof(kg_ico),  "totk.inv.rsel.ing.%d.icon", gi);
                    std::snprintf(kg_name, sizeof(kg_name), "totk.inv.rsel.ing.%d.name", gi);
                    std::snprintf(kg_qty,  sizeof(kg_qty),  "totk.inv.rsel.ing.%d.qty", gi);
                    std::snprintf(kg_opts, sizeof(kg_opts), "totk.inv.rsel.ing.%d.opts", gi);
                    std::snprintf(kg_ok,   sizeof(kg_ok),   "totk.inv.rsel.ing.%d.ok", gi);
                    if (static_cast<size_t>(gi) < cr.actors.size()) {
                        const std::string& act = cr.actors[static_cast<size_t>(gi)];
                        const auto st_it = stock.find(act);
                        const int32_t qty = (st_it != stock.end()) ? st_it->second.total_qty : 0;
                        const auto* info = FindItemInfo(act.c_str());
                        const std::string nm = LocalizedItemName(act, info);
                        const std::string ico = std::string("module:totk:icon/") + act;
                        char qb[24]; std::snprintf(qb, sizeof(qb), "x%d", qty);
                        h.publish_i64(h.userdata, kg_vis, 1);
                        h.publish_i64(h.userdata, kg_ok, (qty > 0) ? 1 : 0);
                        h.publish_text(h.userdata, kg_ico, ico.c_str());
                        h.publish_text(h.userdata, kg_name, nm.c_str());
                        h.publish_text(h.userdata, kg_qty, qb);
                        h.publish_text(h.userdata, kg_opts, Tr("PERSO", "CUSTOM", "EIGEN", "PROPIA", "PERS.", "EIGEN"));
                    } else {
                        h.publish_i64(h.userdata, kg_vis, 0);
                        h.publish_i64(h.userdata, kg_ok, 0);
                    }
                }
            } else {

            // Selected Recipe Detail & Live Cooking Result Simulator
            const auto* sel_r = (!vis.empty() && state_.recipes_state.selected_idx < cat.size())
                              ? &cat[state_.recipes_state.selected_idx] : nullptr;
            if (sel_r) {
                const std::string rico = std::string("module:totk:icon/") + sel_r->result;
                std::vector<std::string> chosen_actors;
                int sim_hp_q = 0;
                int sim_pot = 0;
                int sim_dur_s = 0;
                int sim_ing_cnt = 0;
                uint8_t sim_eff = totk_recipes::EFF_None;
                for (size_t gi = 0; gi < sel_r->groups.size() && gi < 5; ++gi) {
                    const auto& grp = sel_r->groups[gi];
                    if (grp.empty()) continue;
                    const size_t aidx = state_.recipes_state.alt_indices[gi] % grp.size();
                    const std::string& act = grp[aidx];
                    chosen_actors.push_back(act);
                    if (const auto* mc = totk_recipes::find_material_cook_info(act)) {
                        sim_hp_q += mc->hp_recover * 2;
                        if (mc->effect_id != totk_recipes::EFF_None && mc->effect_id != totk_recipes::EFF_LifeRecover) {
                            if (sim_eff == totk_recipes::EFF_None) sim_eff = mc->effect_id;
                        }
                    }
                    sim_ing_cnt++;
                }
                if (sim_eff == totk_recipes::EFF_None) sim_eff = totk_recipes::EFF_LifeRecover;
                const auto& rule = totk_extra::kCookEffectRules[sim_eff < 21 ? sim_eff : 0];
                for (const auto& act : chosen_actors) {
                    if (const auto* mc = totk_recipes::find_material_cook_info(act)) {
                        if (mc->effect_id == sim_eff) {
                            sim_pot += mc->effect_level;
                            sim_dur_s += rule.base_time;
                        }
                        if (mc->effect_time > 0) {
                            sim_dur_s += mc->effect_time / 30;
                        }
                    }
                }
                sim_hp_q = std::min(sim_hp_q, 160);
                char sim_eff_txt[96]{};
                char sim_hp_txt[32]{};
                if (sim_hp_q >= 120) std::snprintf(sim_hp_txt, sizeof(sim_hp_txt), "MAX");
                else if (sim_hp_q <= 0) std::snprintf(sim_hp_txt, sizeof(sim_hp_txt), "0c");
                else if ((sim_hp_q % 4) == 0) std::snprintf(sim_hp_txt, sizeof(sim_hp_txt), "%dc", sim_hp_q / 4);
                else if ((sim_hp_q % 2) == 0) std::snprintf(sim_hp_txt, sizeof(sim_hp_txt), "%d.5c", sim_hp_q / 4);
                else std::snprintf(sim_hp_txt, sizeof(sim_hp_txt), "%d.%dc", sim_hp_q / 4, (sim_hp_q % 4) * 25);
                const char* se_lbl = LocalizedCookEffLabel(sim_eff);
                if (sim_eff == totk_recipes::EFF_LifeRecover) {
                    std::snprintf(sim_eff_txt, sizeof(sim_eff_txt), "%s · %s",
                                  Tr("Soin", "Heal", "Heilung", "Curación", "Cura", "Herstel"),
                                  sim_hp_q >= 120 ? Tr("SOIN COMPLET", "FULL HEAL", "VOLLHEILUNG", "CURA TOTAL", "CURA TOTALE", "VOLLEDIG HERSTEL") : sim_hp_txt);
                } else if (sim_eff == totk_recipes::EFF_LifeMaxUp) {
                    int yq = std::clamp<int>((sim_pot * static_cast<int>(rule.rate_x100)) / 100, rule.min_lv, rule.max_lv);
                    std::snprintf(sim_eff_txt, sizeof(sim_eff_txt), "Max +%d.%d %s", yq / 4, (yq % 4) * 25 / 10,
                                  Tr("Coeurs Jaunes", "Yellow Hearts", "Gelbe Herzen", "Cor. extra", "Cuori gialli", "Gele harten"));
                } else if (sim_eff == totk_recipes::EFF_LifeRepair) {
                    int rq = std::clamp<int>((sim_pot * static_cast<int>(rule.rate_x100)) / 100, rule.min_lv, rule.max_lv);
                    std::snprintf(sim_eff_txt, sizeof(sim_eff_txt), "%s +%d",
                                  LocalizedBuffLabel("LifeRepair", "Gloom"), std::max(1, rq / 4));
                } else if (sim_eff == totk_recipes::EFF_StaminaRecover || sim_eff == totk_recipes::EFF_ExStaminaMaxUp) {
                    int sv = std::clamp<int>((sim_pot * static_cast<int>(rule.rate_x100)) / 100, rule.min_lv, rule.max_lv);
                    std::snprintf(sim_eff_txt, sizeof(sim_eff_txt), "%s +%d.%d %s",
                                  se_lbl, sv / 5, (sv % 5) * 2,
                                  Tr("roue(s)", "wheel(s)", "Rad", "rueda(s)", "ruota", "wiel"));
                } else {
                    int lv = std::clamp<int>((sim_pot * static_cast<int>(rule.rate_x100)) / 100, rule.min_lv, rule.max_lv);
                    std::snprintf(sim_eff_txt, sizeof(sim_eff_txt), "%s %s%d · %02d:%02d",
                                  se_lbl, Tr("Nv.", "Lv.", "St.", "Nv.", "Liv.", "Niv."), lv, sim_dur_s / 60, sim_dur_s % 60);
                }
                char sim_line_txt[96]{};
                if (sim_eff == totk_recipes::EFF_LifeMaxUp) {
                    std::snprintf(sim_line_txt, sizeof(sim_line_txt), "%s",
                                  Tr("Soin complet + bonus selon votre sac", "Full heal + bonus from your bag", "Vollheilung + Tasche-Bonus", "Cura total + extra", "Cura totale + extra", "Volledig + bonus"));
                } else {
                    std::snprintf(sim_line_txt, sizeof(sim_line_txt), "%s: %s · %d ingr. (Crit: +3/+05:00)",
                                  Tr("Soin", "Heal", "Heilung", "Curación", "Cura", "Herstel"),
                                  sim_hp_q > 0 ? sim_hp_txt : "0", sim_ing_cnt);
                }

                const std::string sel_rname = LocalizedItemName(sel_r->result, FindItemInfo(sel_r->result));
                const std::string sel_rdesc = LocalizedItemDesc(sel_r->result, FindItemInfo(sel_r->result));
                const bool sel_fav = IsFavRecipe(sel_r->result) || IsFavRecipe(sel_rname.c_str());
                char fav_btn_buf[32]{};
                if (sel_fav) std::snprintf(fav_btn_buf, sizeof(fav_btn_buf), "FAV OK");
                else std::snprintf(fav_btn_buf, sizeof(fav_btn_buf), "FAV (%zu/20)", state_.fav_recipes.size());

                h.publish_text(h.userdata, "totk.inv.rsel.icon", rico.c_str());
                h.publish_text(h.userdata, "totk.inv.rsel.eff_icon", effect_icon_for_id(sim_eff));
                h.publish_text(h.userdata, "totk.inv.rsel.eff_label", sim_eff_txt);
                h.publish_text(h.userdata, "totk.inv.rsel.sim_line", sim_line_txt);
                h.publish_i64(h.userdata, "totk.inv.rsel.is_fav", sel_fav ? 1 : 0);
                h.publish_text(h.userdata, "totk.inv.rsel.fav_btn", fav_btn_buf);
                h.publish_text(h.userdata, "totk.inv.rsel.title", sel_rname.c_str());
                h.publish_text(h.userdata, "totk.inv.rsel.desc", sel_rdesc.c_str());
                const auto hold_slots = state_.recipes_state.hold_slots(stock);
                const bool hold_ok = !hold_slots.empty();
                h.publish_i64(h.userdata, "totk.inv.rsel.ready", hold_ok ? 1 : 0);
                h.publish_text(h.userdata, "totk.inv.rsel.btn",
                               hold_ok ? (state_.bridge.armed ? Tr("PRENDRE EN MAIN", "HOLD ITEMS", "IN DIE HAND", "TOMAR EN MANO", "PRENDI IN MANO", "VASTHOUDEN")
                                                              : Tr("BRIDGE INACTIF", "BRIDGE INACTIVE", "BRIDGE INAKTIV", "BRIDGE INACTIVO", "BRIDGE INATTIVO", "BRIDGE INACTIEF"))
                                       : Tr("INGRÉDIENTS INSUFFISANTS", "MISSING INGREDIENTS", "ZUTATEN FEHLEN", "FALTAN INGREDIENTES", "INGREDIENTI MANCANTI", "ONVOLDOENDE"));
                for (int gi = 0; gi < 5; ++gi) {
                    char kg_vis[40], kg_ico[40], kg_name[40], kg_qty[40], kg_opts[40], kg_ok[40];
                    std::snprintf(kg_vis,  sizeof(kg_vis),  "totk.inv.rsel.ing.%d.vis", gi);
                    std::snprintf(kg_ico,  sizeof(kg_ico),  "totk.inv.rsel.ing.%d.icon", gi);
                    std::snprintf(kg_name, sizeof(kg_name), "totk.inv.rsel.ing.%d.name", gi);
                    std::snprintf(kg_qty,  sizeof(kg_qty),  "totk.inv.rsel.ing.%d.qty", gi);
                    std::snprintf(kg_opts, sizeof(kg_opts), "totk.inv.rsel.ing.%d.opts", gi);
                    std::snprintf(kg_ok,   sizeof(kg_ok),   "totk.inv.rsel.ing.%d.ok", gi);
                    if (static_cast<size_t>(gi) < sel_r->groups.size()) {
                        const auto& grp = sel_r->groups[static_cast<size_t>(gi)];
                        const size_t aidx = state_.recipes_state.alt_indices[static_cast<size_t>(gi)] % grp.size();
                        const std::string& act = grp[aidx];
                        const auto st_it = stock.find(act);
                        const int32_t qty = (st_it != stock.end()) ? st_it->second.total_qty : 0;
                        const auto* info = FindItemInfo(act.c_str());
                        const std::string nm = LocalizedItemName(act, info);
                        const std::string ico = std::string("module:totk:icon/") + act;
                        h.publish_i64(h.userdata, kg_vis, 1);
                        h.publish_i64(h.userdata, kg_ok, (qty > 0) ? 1 : 0);
                        h.publish_text(h.userdata, kg_ico, ico.c_str());
                        h.publish_text(h.userdata, kg_name, nm.c_str());
                        char qb[24], ob[32];
                        std::snprintf(qb, sizeof(qb), "x%d", qty);
                        if (grp.size() > 1) std::snprintf(ob, sizeof(ob), "%zu opt.", grp.size());
                        else ob[0] = 0;
                        h.publish_text(h.userdata, kg_qty, qb);
                        h.publish_text(h.userdata, kg_opts, ob);
                    } else {
                        h.publish_i64(h.userdata, kg_vis, 0);
                        h.publish_i64(h.userdata, kg_ok, 0);
                        h.publish_text(h.userdata, kg_ico, "");
                        h.publish_text(h.userdata, kg_name, "");
                        h.publish_text(h.userdata, kg_qty, "");
                        h.publish_text(h.userdata, kg_opts, "");
                    }
                }
            } else {
                h.publish_text(h.userdata, "totk.inv.rsel.icon", "");
                h.publish_text(h.userdata, "totk.inv.rsel.eff_icon", "module:totk:ui/icon_heart");
                h.publish_text(h.userdata, "totk.inv.rsel.eff_label", "");
                h.publish_text(h.userdata, "totk.inv.rsel.title", "Aucune recette");
                h.publish_text(h.userdata, "totk.inv.rsel.desc", "Essayez un autre filtre.");
                h.publish_i64(h.userdata, "totk.inv.rsel.ready", 0);
                h.publish_text(h.userdata, "totk.inv.rsel.btn", "---");
                for (int gi = 0; gi < 5; ++gi) {
                    char kg_vis[40];
                    std::snprintf(kg_vis, sizeof(kg_vis), "totk.inv.rsel.ing.%d.vis", gi);
                    h.publish_i64(h.userdata, kg_vis, 0);
                }
            }
            }
            }
            }
        }

        {
            size_t rcount = 0;
            const auto* recs = GetPresetRecipes(rcount);
            for (size_t r = 0; r < rcount; ++r) {
                char rk_title[48], rk_eff[48], rk_req[48], rk_ready[48], rk_btn[48];
                char rk_ico[48], rk_bico[48], rk_i1[48], rk_i2[48], rk_h2[48], rk_cnt[48];
                std::snprintf(rk_title, sizeof(rk_title), "totk.inv.recipe.%zu.title", r);
                std::snprintf(rk_eff,   sizeof(rk_eff),   "totk.inv.recipe.%zu.eff", r);
                std::snprintf(rk_req,   sizeof(rk_req),   "totk.inv.recipe.%zu.req", r);
                std::snprintf(rk_ready, sizeof(rk_ready), "totk.inv.recipe.%zu.ready", r);
                std::snprintf(rk_btn,   sizeof(rk_btn),   "totk.inv.recipe.%zu.btn", r);
                std::snprintf(rk_ico,   sizeof(rk_ico),   "totk.inv.recipe.%zu.icon", r);
                std::snprintf(rk_bico,  sizeof(rk_bico),  "totk.inv.recipe.%zu.bicon", r);
                std::snprintf(rk_i1,    sizeof(rk_i1),    "totk.inv.recipe.%zu.ing1_icon", r);
                std::snprintf(rk_i2,    sizeof(rk_i2),    "totk.inv.recipe.%zu.ing2_icon", r);
                std::snprintf(rk_h2,    sizeof(rk_h2),    "totk.inv.recipe.%zu.has_ing2", r);
                std::snprintf(rk_cnt,   sizeof(rk_cnt),   "totk.inv.recipe.%zu.cnt_text", r);
                s32 own1 = 0, own2 = 0;
                const char* act1 = "Item_Fruit_A";
                const char* act2 = "Item_Fruit_A";
                const int idx1 = FindMaterialForRecipe(recs[r].ing1_alts, nullptr, recs[r].qty1, &own1, &act1);
                const int idx2 = (recs[r].qty2 > 0) ? FindMaterialForRecipe(nullptr, recs[r].ing2_prefix, recs[r].qty2, &own2, &act2) : -2;
                const bool ready = (idx1 >= 0) && (recs[r].qty2 == 0 || idx2 >= 0) &&
                                   (idx1 != idx2 || state_.pouch[4][idx1].value >= recs[r].qty1 + recs[r].qty2);
                h.publish_text(h.userdata, rk_title, recs[r].title);
                h.publish_text(h.userdata, rk_eff, recs[r].effect_text);
                h.publish_text(h.userdata, rk_req, recs[r].req_text);
                // Gate ready by recipes_visible so green ready card frames NEVER render when the grimoire is closed!
                h.publish_i64(h.userdata, rk_ready, (recipes_visible && ready) ? 1 : 0);
                h.publish_text(h.userdata, rk_btn, ready ? "CUISINER" : "MANQUE");
                std::string rico = std::string("module:totk:icon/") + recs[r].result_actor;
                std::string bico = std::string("module:totk:bonus/") + recs[r].bonus_key;
                std::string i1ico = std::string("module:totk:icon/") + (act1 ? act1 : "Item_Fruit_A");
                std::string i2ico = std::string("module:totk:icon/") + (act2 ? act2 : "Item_Fruit_A");
                h.publish_text(h.userdata, rk_ico, rico.c_str());
                h.publish_text(h.userdata, rk_bico, bico.c_str());
                h.publish_text(h.userdata, rk_i1, i1ico.c_str());
                h.publish_text(h.userdata, rk_i2, (recs[r].qty2 > 0) ? i2ico.c_str() : "");
                h.publish_i64(h.userdata, rk_h2, (recipes_visible && recs[r].qty2 > 0) ? 1 : 0);
                if (recs[r].qty2 > 0) {
                    std::snprintf(buf, sizeof(buf), "Sac : %d/%d + %d/%d", own1, recs[r].qty1, own2, recs[r].qty2);
                } else {
                    std::snprintf(buf, sizeof(buf), "Dans le sac : %d / %d", own1, recs[r].qty1);
                }
                h.publish_text(h.userdata, rk_cnt, buf);
            }
        }

        if (filtered_idx.empty()) {
            std::snprintf(buf, sizeof(buf), "Sac vide");
        } else {
            std::snprintf(buf, sizeof(buf), "%zu / %zu objets",
                          std::min<size_t>(filtered_idx.size(), static_cast<size_t>(state_.inv_selected + 1)),
                          filtered_idx.size());
        }
        h.publish_text(h.userdata, "totk.inv.page_text", buf);
        h.publish_text(h.userdata, "totk.inv.scroll_text", buf);

        auto format_sac_icon = [&](const PouchEntry& it) -> std::string {
            return it.icon;
        };
        auto format_hearts = [](s32 q, char* dst, size_t n) {
            if (q <= 0) { dst[0] = '\0'; return; }
            if (q >= 120) { std::snprintf(dst, n, "MAX"); return; }
            const int whole = q / 4;
            const int rem = q % 4;
            if (rem == 0) std::snprintf(dst, n, "%d", whole);
            else if (rem == 2) std::snprintf(dst, n, "%d.5", whole);
            else std::snprintf(dst, n, "%.2f", q / 4.0);
        };
        // Raw (uncooked) hearts restored by a material, in quarter hearts.
        auto material_hearts_q = [](const PouchEntry& pe) -> s32 {
            if (pe.recover > 0) return pe.recover;
            if (const auto* mc = totk_recipes::find_material_cook_info(pe.actor)) {
                return std::max<s32>(0, mc->hp_recover);
            }
            return 0;
        };

        // Fuse Menu Targets (max 12: equipped first, then unfused gear, then locked fused gear)
        state_.fuse_targets.clear();
        {
            std::vector<TotkState::FuseTargetRef> cands;
            auto append_tab = [&](int ttab, bool want_eq, bool want_fused) {
                for (size_t idx = 0; idx < state_.pouch[ttab].size(); ++idx) {
                    const auto& pe = state_.pouch[ttab][idx];
                    if (pe.equipped != want_eq || pe.has_fuse != want_fused) continue;
                    cands.push_back({ttab, idx});
                }
            };
            append_tab(0, true, false);
            append_tab(2, true, false);
            append_tab(0, false, false);
            append_tab(2, false, false);
            append_tab(0, true, true);
            append_tab(2, true, true);
            append_tab(0, false, true);
            append_tab(2, false, true);
            if (cands.size() > 12) cands.resize(12);
            state_.fuse_targets = std::move(cands);

            if (fuse_visible) {
                const size_t msel = static_cast<size_t>(std::clamp<s64>(state_.inv_selected, 0,
                    static_cast<s64>(filtered_idx.size() - 1)));
                const auto& mat = items[filtered_idx[msel]];
                const int m_atk = totk_combat::GetAttachmentDamage(mat.actor.c_str());
                if (m_atk > 0) {
                    std::snprintf(buf, sizeof(buf), "%s : %s (+%d %s)", ui_map.inv_fuse, mat.name_fr.c_str(), m_atk, ui_map.stat_atk);
                } else {
                    std::snprintf(buf, sizeof(buf), "%s : %s", ui_map.inv_fuse, mat.name_fr.c_str());
                }
                h.publish_text(h.userdata, "totk.inv.fuse_mat_title", buf);
            } else {
                h.publish_text(h.userdata, "totk.inv.fuse_mat_title", "");
            }

            for (size_t fi = 0; fi < 12; ++fi) {
                char fk_vis[48], fk_icon[48], fk_name[48], fk_stat[48], fk_fuse[48], fk_ficon[48], fk_ok[48], fk_blk[48], fk_eq[48];
                std::snprintf(fk_vis,   sizeof(fk_vis),   "totk.inv.fuse_target.%zu.vis", fi);
                std::snprintf(fk_icon,  sizeof(fk_icon),  "totk.inv.fuse_target.%zu.icon", fi);
                std::snprintf(fk_name,  sizeof(fk_name),  "totk.inv.fuse_target.%zu.name", fi);
                std::snprintf(fk_stat,  sizeof(fk_stat),  "totk.inv.fuse_target.%zu.stat", fi);
                std::snprintf(fk_fuse,  sizeof(fk_fuse),  "totk.inv.fuse_target.%zu.has_fuse", fi);
                std::snprintf(fk_ficon, sizeof(fk_ficon), "totk.inv.fuse_target.%zu.fuse_icon", fi);
                std::snprintf(fk_ok,    sizeof(fk_ok),    "totk.inv.fuse_target.%zu.can_fuse", fi);
                std::snprintf(fk_blk,   sizeof(fk_blk),   "totk.inv.fuse_target.%zu.blocked", fi);
                std::snprintf(fk_eq,    sizeof(fk_eq),    "totk.inv.fuse_target.%zu.eq", fi);
                if (fuse_visible && fi < state_.fuse_targets.size()) {
                    const auto& ref = state_.fuse_targets[fi];
                    const auto& tgt = state_.pouch[ref.target_tab][ref.target_idx];
                    h.publish_i64(h.userdata, fk_vis, 1);
                    h.publish_text(h.userdata, fk_icon, tgt.icon.c_str());
                    h.publish_text(h.userdata, fk_name, tgt.name_fr.c_str());
                    h.publish_i64(h.userdata, fk_fuse, tgt.has_fuse ? 1 : 0);
                    h.publish_text(h.userdata, fk_ficon, tgt.fuse_icon.c_str());
                    h.publish_i64(h.userdata, fk_ok, tgt.has_fuse ? 0 : 1);
                    h.publish_i64(h.userdata, fk_blk, tgt.has_fuse ? 1 : 0);
                    h.publish_i64(h.userdata, fk_eq, tgt.equipped ? 1 : 0);
                    if (tgt.has_fuse) {
                        std::snprintf(buf, sizeof(buf), "%s [%s]",
                                      Tr("DÉJÀ AMALGAMÉ", "ALREADY FUSED", "BEREITS SYNTH.", "YA COMBINADO", "GIÀ FUSO", "AL GEHECHT"),
                                      tgt.fuse_name.c_str());
                    } else {
                        std::snprintf(buf, sizeof(buf), "%s %d  ·  %s",
                                      (ref.target_tab == 0) ? ui_map.stat_atk : ui_map.stat_guard,
                                      tgt.total_power,
                                      tgt.equipped ? ui_map.inv_equipped : Tr("CHOISIR", "SELECT", "WÄHLEN", "ELEGIR", "SCEGLI", "KIES"));
                    }
                    h.publish_text(h.userdata, fk_stat, buf);
                } else {
                    h.publish_i64(h.userdata, fk_vis, 0);
                    h.publish_i64(h.userdata, fk_fuse, 0);
                    h.publish_i64(h.userdata, fk_ok, 0);
                    h.publish_i64(h.userdata, fk_blk, 0);
                    h.publish_i64(h.userdata, fk_eq, 0);
                    h.publish_text(h.userdata, fk_name, "");
                    h.publish_text(h.userdata, fk_stat, "");
                }
            }
        }

        // Continuous Scroll Array: publish up to 200 items (80 gear / 200 bulk)
        const bool grid_shown = (!recipes_visible && !fuse_visible && !armor_sets_visible);
        for (size_t i = 0; i < 200; ++i) {
            const auto& k = s_inv_keys[i];
            if (i < filtered_idx.size() && grid_shown) {
                const auto& it = items[filtered_idx[i]];
                const std::string sac_icon = format_sac_icon(it);
                h.publish_i64(h.userdata, k.vis, 1);
                h.publish_text(h.userdata, k.icon, sac_icon.c_str());
                h.publish_text(h.userdata, k.name, it.name_fr.c_str());
                char qbuf[24]{};
                char sbuf[32]{};
                if (tab >= 4) {
                    std::snprintf(qbuf, sizeof(qbuf), "x%d", it.value);
                }
                if (tab == 0) {
                    if (it.fuse_power > 0) {
                        std::snprintf(buf, sizeof(buf), "%s %d (+%d)", ui_map.stat_atk, it.total_power, it.fuse_power);
                    } else if (it.total_power > 0) {
                        std::snprintf(buf, sizeof(buf), "%s %d", ui_map.stat_atk, it.total_power);
                    } else {
                        buf[0] = '\0';
                    }
                } else if (tab == 1) {
                    if (it.total_power > 0 && it.bow_multi > 1) {
                        std::snprintf(buf, sizeof(buf), "%s %d x%d", ui_map.stat_atk, it.total_power, it.bow_multi);
                    } else if (it.total_power > 0) {
                        std::snprintf(buf, sizeof(buf), "%s %d", ui_map.stat_atk, it.total_power);
                    } else if (it.bow_multi > 1) {
                        std::snprintf(buf, sizeof(buf), "%s x%d", Tr("Tir", "Shot", "Schuss", "Tiro", "Colpo", "Schot"), it.bow_multi);
                    } else {
                        buf[0] = '\0';
                    }
                } else if (tab == 2) {
                    if (it.fuse_power > 0) {
                        std::snprintf(buf, sizeof(buf), "%s %d (+%d)", ui_map.stat_guard, it.total_power, it.fuse_power);
                    } else if (it.total_power > 0) {
                        std::snprintf(buf, sizeof(buf), "%s %d", ui_map.stat_guard, it.total_power);
                    } else {
                        buf[0] = '\0';
                    }
                } else if (tab == 3) {
                    if (it.defense > 0) {
                        std::snprintf(buf, sizeof(buf), "DEF %d", it.defense);
                    } else {
                        buf[0] = '\0';
                    }
                } else if (tab == 4) {
                    int mat_fuse = totk_combat::GetAttachmentDamage(it.actor.c_str());
                    const s32 mq = material_hearts_q(it);
                    if (mq > 0) {
                        char mhb[24]{};
                        format_hearts(mq, mhb, sizeof(mhb));
                        std::snprintf(sbuf, sizeof(sbuf), "%s", mhb);
                    }
                    if (mat_fuse > 0) {
                        std::snprintf(buf, sizeof(buf), "x%d · +%d %s", it.value, mat_fuse, ui_map.stat_atk);
                        if (mq <= 0) std::snprintf(sbuf, sizeof(sbuf), "+%d %s", mat_fuse, ui_map.stat_atk);
                    } else {
                        std::snprintf(buf, sizeof(buf), "x%d", it.value);
                    }
                } else {
                    char hbuf[24]{};
                    format_hearts(it.recover, hbuf, sizeof(hbuf));
                    if (it.recover > 0) {
                        std::snprintf(sbuf, sizeof(sbuf), "%s", hbuf);
                    } else if (tab == 5 && it.has_bonus) {
                        FormatFoodBonus(it.has_bonus, it.bonus_label, it.eff_hash, it.eff_level, it.eff_time, sbuf, sizeof(sbuf),
                                        Tr("Nv.", "Lv.", "St.", "Nv.", "Liv.", "Niv."),
                                        Tr("roue", "wheel", "Rad", "rueda", "ruota", "wiel"),
                                        Tr("Coeurs jaunes", "Yellow hearts", "Gelbe Herzen", "Cor. extra", "Cuori gialli", "Gele harten"));
                    }
                    if (it.recover > 0 && it.value > 1) {
                        std::snprintf(buf, sizeof(buf), "%s (x%d)", hbuf, it.value);
                    } else if (it.recover > 0) {
                        std::snprintf(buf, sizeof(buf), "%s", hbuf);
                    } else {
                        std::snprintf(buf, sizeof(buf), "x%d", it.value);
                    }
                }
                h.publish_text(h.userdata, k.val, buf);
                h.publish_text(h.userdata, k.qty_short, qbuf);
                h.publish_text(h.userdata, k.sub_short, sbuf);
                h.publish_i64(h.userdata, k.eq, it.equipped ? 1 : 0);
                h.publish_i64(h.userdata, k.can_eq, (tab <= 3 && !it.equipped) ? 1 : 0);
                h.publish_i64(h.userdata, k.sel, (static_cast<s64>(i) == state_.inv_selected) ? 1 : 0);
                h.publish_i64(h.userdata, k.has_fuse, it.has_fuse ? 1 : 0);
                h.publish_text(h.userdata, k.fuse_icon, it.fuse_icon.c_str());
                h.publish_i64(h.userdata, k.has_bonus, it.has_bonus ? 1 : 0);
                h.publish_text(h.userdata, k.bonus_icon, it.bonus_icon.c_str());
                const bool show_heart = (tab == 5 && it.recover > 0) || (tab == 4 && material_hearts_q(it) > 0);
                const bool item_sel = (static_cast<s64>(i) == state_.inv_selected);
                {
                    char pb[24]{};
                    const bool show_price = bulk_vis_now && it.price > 0;
                    if (show_price) std::snprintf(pb, sizeof(pb), "%d", static_cast<int>(it.price));
                    h.publish_text(h.userdata, k.price_short, pb);
                    h.publish_i64(h.userdata, k.brupee, show_price ? 1 : 0);
                    const bool is_fm = ((tab == 4 || tab == 6) &&
                        (std::find(state_.fav_materials.begin(), state_.fav_materials.end(), it.actor) != state_.fav_materials.end())) ||
                        (tab == 5 && (std::find(state_.fav_dishes.begin(), state_.fav_dishes.end(), it.actor) != state_.fav_dishes.end()));
                    h.publish_i64(h.userdata, k.bfav, (bulk_vis_now && is_fm) ? 1 : 0);
                }
                if (gear_vis_now && tab == 3 && i < 80) {
                    const auto* rk_card = totk_extra::FindArmorRank(it.actor.c_str());
                    h.publish_i64(h.userdata, k.stars_vis, rk_card ? 1 : 0);
                    for (int s = 0; s < 4; ++s) {
                        const bool lit = rk_card && (s < static_cast<int>(rk_card->rank));
                        h.publish_text(h.userdata, k.star_src[s], lit ? "module:totk:ui/icon_star_on" : "module:totk:ui/icon_star_off");
                    }
                } else {
                    h.publish_i64(h.userdata, k.stars_vis, 0);
                }
                h.publish_i64(h.userdata, k.has_heart, show_heart ? 1 : 0);
                h.publish_text(h.userdata, k.heart_icon, show_heart ? "module:totk:ui/icon_heart" : "");
                h.publish_i64(h.userdata, k.gvis, (gear_vis_now && i < 80) ? 1 : 0);
                h.publish_i64(h.userdata, k.gsel, (gear_vis_now && i < 80 && item_sel) ? 1 : 0);
                h.publish_i64(h.userdata, k.geq, (gear_vis_now && i < 80 && it.equipped) ? 1 : 0);
                h.publish_i64(h.userdata, k.gfuse, (gear_vis_now && i < 80 && it.has_fuse) ? 1 : 0);
                h.publish_i64(h.userdata, k.gbonus, (gear_vis_now && i < 80 && it.has_bonus) ? 1 : 0);
                h.publish_i64(h.userdata, k.bvis, bulk_vis_now ? 1 : 0);
                h.publish_i64(h.userdata, k.bsel, (bulk_vis_now && item_sel) ? 1 : 0);
                h.publish_i64(h.userdata, k.bbonus, (bulk_vis_now && it.has_bonus) ? 1 : 0);
                h.publish_i64(h.userdata, k.bheart, (bulk_vis_now && show_heart) ? 1 : 0);
                h.publish_i64(h.userdata, k.bnoheart, (bulk_vis_now && !show_heart) ? 1 : 0);
                h.publish_i64(h.userdata, k.dur_pct, it.dur_pct);
                h.publish_i64(h.userdata, k.is_breaking, it.is_breaking ? 1 : 0);
                h.publish_i64(h.userdata, k.dur_ok, (gear_vis_now && tab <= 2 && !it.is_breaking) ? 1 : 0);
                h.publish_i64(h.userdata, k.dur_crit, (gear_vis_now && tab <= 2 && it.is_breaking) ? 1 : 0);
                char dur_buf[64]{};
                if (tab <= 2) {
                    if (it.is_breaking) {
                        std::snprintf(dur_buf, sizeof(dur_buf), "DUR. %d/%d !", it.cur_life, it.max_life);
                    } else {
                        std::snprintf(dur_buf, sizeof(dur_buf), "DUR. %d/%d", it.cur_life, it.max_life);
                    }
                } else if (tab == 3) {
                    const auto* ainfo = FindItemInfo(it.actor.c_str());
                    const char* bonus = it.has_bonus ? it.bonus_label.c_str() : GetArmorBonusLabel(it.actor, ainfo);
                    std::snprintf(dur_buf, sizeof(dur_buf), "%s", bonus);
                } else if (tab == 5 && it.has_bonus) {
                    FormatFoodBonus(it.has_bonus, it.bonus_label, it.eff_hash, it.eff_level, it.eff_time, dur_buf, sizeof(dur_buf),
                                    Tr("Nv.", "Lv.", "St.", "Nv.", "Liv.", "Niv."),
                                    Tr("roue", "wheel", "Rad", "rueda", "ruota", "wiel"),
                                    Tr("Coeurs jaunes", "Yellow hearts", "Gelbe Herzen", "Cor. extra", "Cuori gialli", "Gele harten"));
                } else if (tab == 5 && it.value > 1) {
                    std::snprintf(dur_buf, sizeof(dur_buf), "%s : x%d", Tr("Qté", "Qty", "Anz.", "Cant.", "Qtà", "Aant."), it.value);
                }
                h.publish_text(h.userdata, k.dur_text, dur_buf);
            } else {
                h.publish_i64(h.userdata, k.vis, 0);
                h.publish_i64(h.userdata, k.eq, 0);
                h.publish_i64(h.userdata, k.can_eq, 0);
                h.publish_i64(h.userdata, k.sel, 0);
                h.publish_i64(h.userdata, k.has_fuse, 0);
                h.publish_i64(h.userdata, k.has_bonus, 0);
                h.publish_i64(h.userdata, k.has_heart, 0);
                h.publish_text(h.userdata, k.heart_icon, "");
                h.publish_i64(h.userdata, k.dur_pct, 0);
                h.publish_i64(h.userdata, k.is_breaking, 0);
                h.publish_i64(h.userdata, k.dur_ok, 0);
                h.publish_i64(h.userdata, k.dur_crit, 0);
                h.publish_text(h.userdata, k.dur_text, "");
                h.publish_text(h.userdata, k.qty_short, "");
                h.publish_text(h.userdata, k.sub_short, "");
                h.publish_i64(h.userdata, k.gvis, 0);
                h.publish_i64(h.userdata, k.gsel, 0);
                h.publish_i64(h.userdata, k.geq, 0);
                h.publish_i64(h.userdata, k.gfuse, 0);
                h.publish_i64(h.userdata, k.gbonus, 0);
                h.publish_i64(h.userdata, k.bvis, 0);
                h.publish_i64(h.userdata, k.bsel, 0);
                h.publish_i64(h.userdata, k.bbonus, 0);
                h.publish_i64(h.userdata, k.bheart, 0);
                h.publish_i64(h.userdata, k.bnoheart, 0);
                h.publish_text(h.userdata, k.price_short, "");
                h.publish_i64(h.userdata, k.brupee, 0);
                h.publish_i64(h.userdata, k.bfav, 0);
                h.publish_i64(h.userdata, k.stars_vis, 0);
            }
        }

        // Details Panel for Selected Item
        const size_t sel_vis_idx = static_cast<size_t>(std::clamp<s64>(state_.inv_selected, 0,
            static_cast<s64>(filtered_idx.size() > 0 ? filtered_idx.size() - 1 : 0)));
        if (sel_vis_idx < filtered_idx.size()) {
            const auto& it = items[filtered_idx[sel_vis_idx]];
            const std::string detail_icon = format_sac_icon(it);
            h.publish_i64(h.userdata, "totk.inv.detail.has_fuse", it.has_fuse ? 1 : 0);
            h.publish_text(h.userdata, "totk.inv.detail.fuse_icon", it.fuse_icon.c_str());
            h.publish_i64(h.userdata, "totk.inv.detail.has_bonus", it.has_bonus ? 1 : 0);
            h.publish_text(h.userdata, "totk.inv.detail.bonus_icon", it.bonus_icon.c_str());
            const bool detail_show_heart = (tab == 5 && it.recover > 0) || (tab == 4 && material_hearts_q(it) > 0);
            h.publish_i64(h.userdata, "totk.inv.detail.has_heart", detail_show_heart ? 1 : 0);
            s32 detail_price = 0;
            bool detail_heart = false;
            h.publish_i64(h.userdata, "totk.inv.detail.dur_pct", it.dur_pct);
            h.publish_i64(h.userdata, "totk.inv.detail.is_breaking", it.is_breaking ? 1 : 0);
            if (!it.fuse_name.empty()) {
                std::snprintf(buf, sizeof(buf), "%s [%s]", it.name_fr.c_str(), it.fuse_name.c_str());
            } else {
                std::snprintf(buf, sizeof(buf), "%s", it.name_fr.c_str());
            }
            h.publish_text(h.userdata, "totk.inv.detail.name", buf);
            h.publish_text(h.userdata, "totk.inv.detail.icon", detail_icon.c_str());

            const char* eq_tag_pre = it.equipped ? "  [" : "";
            const char* eq_tag_val = it.equipped ? ui_map.inv_equipped : "";
            const char* eq_tag_suf = it.equipped ? "]" : "";
            if (tab == 0) {
                if (it.fuse_power > 0) {
                    std::snprintf(buf, sizeof(buf), "%s %d (+%d)  ·  %s %d/%d%s%s%s",
                                  ui_map.stat_atk, it.total_power, it.fuse_power, ui_map.stat_dur, it.cur_life, it.max_life, eq_tag_pre, eq_tag_val, eq_tag_suf);
                } else {
                    std::snprintf(buf, sizeof(buf), "%s %d  ·  %s %d/%d%s%s%s",
                                  ui_map.stat_atk, it.total_power, ui_map.stat_dur, it.cur_life, it.max_life, eq_tag_pre, eq_tag_val, eq_tag_suf);
                }
            } else if (tab == 1) {
                if (it.bow_multi > 1) {
                    std::snprintf(buf, sizeof(buf), "%s %d (x%d = %d)  ·  %s %d/%d%s%s%s",
                                  ui_map.stat_atk, it.total_power, it.bow_multi, it.total_power * it.bow_multi,
                                  ui_map.stat_dur, it.cur_life, it.max_life, eq_tag_pre, eq_tag_val, eq_tag_suf);
                } else {
                    std::snprintf(buf, sizeof(buf), "%s %d  ·  %s %d/%d%s%s%s",
                                  ui_map.stat_atk, it.total_power, ui_map.stat_dur, it.cur_life, it.max_life, eq_tag_pre, eq_tag_val, eq_tag_suf);
                }
            } else if (tab == 2) {
                if (it.fuse_power > 0) {
                    std::snprintf(buf, sizeof(buf), "%s %d (+%d)  ·  %s %d/%d%s%s%s",
                                  ui_map.stat_guard, it.total_power, it.fuse_power, ui_map.stat_dur, it.cur_life, it.max_life, eq_tag_pre, eq_tag_val, eq_tag_suf);
                } else {
                    std::snprintf(buf, sizeof(buf), "%s %d  ·  %s %d/%d%s%s%s",
                                  ui_map.stat_guard, it.total_power, ui_map.stat_dur, it.cur_life, it.max_life, eq_tag_pre, eq_tag_val, eq_tag_suf);
                }
            } else if (tab == 3) {
                const auto* upg_st = totk_extra::FindArmorUpgrade(it.actor.c_str());
                const auto* rk_st = totk_extra::FindArmorRank(it.actor.c_str());
                const auto sb_sel = GetArmorSetBonusMeta(it.set_id);
                const char* sb_lbl = sb_sel.bonus_fr ? LocalizedBuffLabel(sb_sel.buff_key, sb_sel.bonus_fr) : nullptr;
                char sb_buf[96]{};
                if (sb_lbl) {
                    int same_eq = 0;
                    bool all_r2 = true;
                    for (const auto& ar : state_.pouch[3]) {
                        if (!ar.equipped || ar.set_id != it.set_id) continue;
                        ++same_eq;
                        if (sb_sel.needs_fairy_2star) {
                            const auto* rk_ar = totk_extra::FindArmorRank(ar.actor.c_str());
                            if (rk_ar && rk_ar->can_upgrade && rk_ar->rank < 2) all_r2 = false;
                        }
                    }
                    const bool is_on = (same_eq == 3 && all_r2);
                    const bool sel_needs_2 = (sb_sel.needs_fairy_2star && rk_st && rk_st->can_upgrade && rk_st->rank < 2);
                    if (is_on) {
                        std::snprintf(sb_buf, sizeof(sb_buf), " · Set: %s [%s]", sb_lbl,
                                      Tr("ACTIF", "ON", "AKTIV", "ACTIVO", "ATTIVO", "AAN"));
                    } else if (sel_needs_2) {
                        std::snprintf(sb_buf, sizeof(sb_buf), " · Set: %s (%s)", sb_lbl,
                                      Tr("Fée 2* requis", "2* Fairy req.", "Fee 2* nötig", "Hada 2* req.", "Fata 2* ric.", "Fee 2* vereist"));
                    } else {
                        std::snprintf(sb_buf, sizeof(sb_buf), " · Set: %s (%d/3)", sb_lbl, same_eq);
                    }
                }
                if (upg_st) {
                    std::snprintf(buf, sizeof(buf), "%s %u->%u · DEF %d->%u%s",
                                  Tr("Palier", "Tier", "Stufe", "Nivel", "Grado", "Niveau"),
                                  upg_st->cur_rank, upg_st->cur_rank + 1, it.defense, upg_st->next_def, sb_buf);
                    detail_price = static_cast<s32>(upg_st->rupees);
                } else {
                    const auto* ainfo = FindItemInfo(it.actor.c_str());
                    const char* bonus = it.has_bonus ? it.bonus_label.c_str() : GetArmorBonusLabel(it.actor, ainfo);
                    if (rk_st && rk_st->rank >= 4) {
                        std::snprintf(buf, sizeof(buf), "DEF %d · MAX 4/4 · %s%s", it.defense, bonus, sb_buf);
                    } else if (it.defense > 0) {
                        std::snprintf(buf, sizeof(buf), "DEF %d · %s%s", it.defense, bonus, sb_buf);
                    } else {
                        std::snprintf(buf, sizeof(buf), "%s%s", bonus, sb_buf);
                        detail_price = it.price;
                    }
                }
            } else if (tab == 4) {
                int mat_fuse = totk_combat::GetAttachmentDamage(it.actor.c_str());
                const s32 mat_q = material_hearts_q(it);
                char hbuf[24]{};
                format_hearts(mat_q, hbuf, sizeof(hbuf));
                detail_heart = (mat_q > 0);
                const char* heal_lbl = Tr("Soin", "Heal", "Heilung", "Curación", "Cura", "Herstel");
                const char* qty_lbl = Tr("Qté", "Qty", "Anz.", "Cant.", "Qtà", "Aant.");
                const char* fuse_lbl = Tr("Amalgame", "Fuse", "Synthese", "Combinar", "Compos.", "Hechten");
                if (mat_q > 0 && mat_fuse > 0) {
                    std::snprintf(buf, sizeof(buf), "%s %s  ·  %s x%d  ·  %s +%d", heal_lbl, hbuf, qty_lbl, it.value, fuse_lbl, mat_fuse);
                } else if (mat_q > 0) {
                    std::snprintf(buf, sizeof(buf), "%s %s  ·  %s x%d", heal_lbl, hbuf, qty_lbl, it.value);
                } else if (mat_fuse > 0) {
                    std::snprintf(buf, sizeof(buf), "%s x%d  ·  %s +%d", qty_lbl, it.value, fuse_lbl, mat_fuse);
                } else {
                    std::snprintf(buf, sizeof(buf), "%s x%d", qty_lbl, it.value);
                }
                detail_price = it.price;
            } else if (tab == 5) {
                char hbuf[24]{};
                format_hearts(it.recover, hbuf, sizeof(hbuf));
                char fbbuf[96]{};
                FormatFoodBonus(it.has_bonus, it.bonus_label, it.eff_hash, it.eff_level, it.eff_time, fbbuf, sizeof(fbbuf),
                                Tr("Nv.", "Lv.", "St.", "Nv.", "Liv.", "Niv."),
                                Tr("roue", "wheel", "Rad", "rueda", "ruota", "wiel"),
                                Tr("Coeurs jaunes", "Yellow hearts", "Gelbe Herzen", "Cor. extra", "Cuori gialli", "Gele harten"));
                const char* heal_lbl = Tr("Soin", "Heal", "Heilung", "Curación", "Cura", "Herstel");
                const char* qty_lbl = Tr("Qté", "Qty", "Anz.", "Cant.", "Qtà", "Aant.");
                if (it.has_bonus && it.recover > 0) {
                    std::snprintf(buf, sizeof(buf), "%s %s  ·  %s  ·  x%d",
                                  heal_lbl, hbuf, fbbuf, it.value);
                } else if (it.has_bonus) {
                    std::snprintf(buf, sizeof(buf), "%s  ·  x%d",
                                  fbbuf, it.value);
                } else if (it.recover > 0) {
                    std::snprintf(buf, sizeof(buf), "%s %s  ·  x%d",
                                  heal_lbl, hbuf, it.value);
                } else {
                    std::snprintf(buf, sizeof(buf), "%s x%d", qty_lbl, it.value);
                }
                detail_heart = (it.recover > 0);
                detail_price = it.price;
            } else {
                std::snprintf(buf, sizeof(buf), "%s x%d", Tr("Qté", "Qty", "Anz.", "Cant.", "Qtà", "Aant."), it.value);
                detail_price = it.price;
            }
            h.publish_text(h.userdata, "totk.inv.detail.stat", buf);
            if (tab == 4 || tab == 6) {
                const bool is_fm = (std::find(state_.fav_materials.begin(), state_.fav_materials.end(), it.actor) != state_.fav_materials.end());
                h.publish_i64(h.userdata, "totk.inv.detail.is_mat_fav", is_fm ? 1 : 0);
                char fb[24];
                if (is_fm) std::snprintf(fb, sizeof(fb), "FAV OK");
                else std::snprintf(fb, sizeof(fb), "FAV %zu/40", state_.fav_materials.size());
                h.publish_text(h.userdata, "totk.inv.detail.mat_fav_btn", fb);
            } else if (tab == 5) {
                const bool is_fd = (std::find(state_.fav_dishes.begin(), state_.fav_dishes.end(), it.actor) != state_.fav_dishes.end());
                h.publish_i64(h.userdata, "totk.inv.detail.is_mat_fav", is_fd ? 1 : 0);
                char fb[24];
                if (is_fd) std::snprintf(fb, sizeof(fb), "FAV OK");
                else std::snprintf(fb, sizeof(fb), "FAV %zu/20", state_.fav_dishes.size());
                h.publish_text(h.userdata, "totk.inv.detail.mat_fav_btn", fb);
            } else {
                h.publish_i64(h.userdata, "totk.inv.detail.is_mat_fav", 0);
                h.publish_text(h.userdata, "totk.inv.detail.mat_fav_btn", "");
            }
            {
                const bool has_price = detail_price > 0;
                const bool is_arm = (tab == 3);
                char pbuf[24]{};
                if (has_price) std::snprintf(pbuf, sizeof(pbuf), "%d", static_cast<int>(detail_price));
                h.publish_text(h.userdata, "totk.inv.detail.price_text", pbuf);
                h.publish_text(h.userdata, "totk.inv.detail.rupee_icon", has_price ? "module:totk:ui/icon_rupee" : "");
                h.publish_text(h.userdata, "totk.inv.detail.heart_icon", detail_heart ? "module:totk:ui/icon_heart" : "");
                h.publish_i64(h.userdata, "totk.inv.detail.sm_ph", (!is_arm && has_price && detail_heart) ? 1 : 0);
                h.publish_i64(h.userdata, "totk.inv.detail.sm_p", (!is_arm && has_price && !detail_heart) ? 1 : 0);
                h.publish_i64(h.userdata, "totk.inv.detail.sm_h", (!is_arm && !has_price && detail_heart) ? 1 : 0);
                h.publish_i64(h.userdata, "totk.inv.detail.sm_plain", (!is_arm && !has_price && !detail_heart) ? 1 : 0);
                h.publish_i64(h.userdata, "totk.inv.detail.sm_ap", (is_arm && has_price) ? 1 : 0);
                h.publish_i64(h.userdata, "totk.inv.detail.sm_a", (is_arm && !has_price) ? 1 : 0);
            }

            // Real-time Weapon / Bow Damage Calculator & Passive Traits
            const bool is_wpn_calc = (tab == 0 || tab == 1);
            if (is_wpn_calc) {
                int eq_atk_lv = 0;
                int bone_pieces = 0;
                for (const auto& ar : state_.pouch[3]) {
                    if (!ar.equipped) continue;
                    if (const auto* bm = totk_bonus::FindBonusByActor(ar.actor.c_str())) {
                        if (std::strcmp(bm->key, "AttackUp") == 0) ++eq_atk_lv;
                        if (std::strcmp(bm->key, "AttackUpBone") == 0 || std::strcmp(bm->key, "LightEmission") == 0) ++bone_pieces;
                    }
                    if (ar.actor.rfind("Armor_048_", 0) == 0 || ar.actor.rfind("Armor_177_", 0) == 0 ||
                        ar.actor.rfind("Armor_1044_", 0) == 0 || ar.actor.rfind("Armor_1151_", 0) == 0) {
                        ++bone_pieces;
                    }
                }
                if (state_.active_buff_hash == 0xa9384c6cU && state_.active_buff_lvl > 0) {
                    eq_atk_lv += state_.active_buff_lvl;
                }
                eq_atk_lv = std::clamp(eq_atk_lv, 0, 3);
                const double atk_mult = (eq_atk_lv == 1) ? 1.2 : ((eq_atk_lv == 2) ? 1.3 : ((eq_atk_lv >= 3) ? 1.5 : 1.0));
                const bool bone_set_active = (bone_pieces >= 3);
                const bool is_wet_now = (state_.world_weather == 2 || state_.world_weather == 3);
                const bool is_low_hp_now = (state_.hearts <= 1);
                const bool is_low_dur_now = (it.cur_life <= 3 && it.cur_life > 0);

                const auto* wt = totk_extra::FindWeaponTrait(it.actor.c_str());
                const u32 wtr = wt ? wt->traits : 0u;
                const u8 af = totk_extra::GetAttachSubFlags(it.fuse_actor.c_str());
                const bool has_bone = ((wtr & totk_extra::WT_BONE) != 0) || ((af & 2) != 0);

                double live_mult = atk_mult;
                bool live_boost = (eq_atk_lv > 0);
                std::string tags;
                auto append_tag = [&](const char* t) {
                    if (!tags.empty()) tags += " · ";
                    tags += t;
                };
                if (eq_atk_lv > 0) {
                    char ab[24];
                    std::snprintf(ab, sizeof(ab), "Att+%d (x%.1f)", eq_atk_lv, atk_mult);
                    append_tag(ab);
                }
                if (has_bone && bone_set_active) {
                    live_mult *= 1.8;
                    live_boost = true;
                    append_tag("Os x1.8 ACTIF");
                } else if (has_bone) {
                    append_tag("Os (x1.8 si ten.Os)");
                }
                if (wtr & totk_extra::WT_WATER_2X) {
                    if (is_wet_now) {
                        live_mult *= 2.0;
                        live_boost = true;
                        append_tag("Zora x2 PLUIE");
                    } else {
                        char zb[32];
                        std::snprintf(zb, sizeof(zb), "Zora x2 mouillé=%ld", static_cast<long>(std::lround(it.total_power * live_mult * 2.0)));
                        append_tag(zb);
                    }
                }
                if (wtr & totk_extra::WT_ROYAL_GUARD_2X) {
                    if (is_low_dur_now) {
                        live_mult *= 2.0;
                        live_boost = true;
                        append_tag("Garde x2 (x4 fin)");
                    } else {
                        char gb[32];
                        std::snprintf(gb, sizeof(gb), "Garde x2 Dur<=3=%ld", static_cast<long>(std::lround(it.total_power * live_mult * 2.0)));
                        append_tag(gb);
                    }
                }
                if (wtr & totk_extra::WT_KNIGHT_2X) {
                    if (is_low_hp_now) {
                        live_mult *= 2.0;
                        live_boost = true;
                        append_tag("Chev. x2 (<=1c)");
                    } else {
                        char kb[32];
                        std::snprintf(kb, sizeof(kb), "Chev. x2 si <=1c=%ld", static_cast<long>(std::lround(it.total_power * live_mult * 2.0)));
                        append_tag(kb);
                    }
                }
                if (wtr & totk_extra::WT_FUSE_2X) append_tag("Gerudo Amalg. x2");
                if ((wtr & totk_extra::WT_ZONAI) && wt && wt->zonai_add > 0) {
                    char zn[32];
                    if (af & 1) std::snprintf(zn, sizeof(zn), "Soneau +%d ACTIF", wt->zonai_add);
                    else std::snprintf(zn, sizeof(zn), Tr("+%d si mat.Soneau", "+%d w/ Zonai mat", "+%d mit Sonau", "+%d mat. Zonnan", "+%d con Zonau", "+%d Zonai-mat."), wt->zonai_add);
                    append_tag(zn);
                }
                if (wtr & totk_extra::WT_ROYAL_RUSH_2X) {
                    char rb[32];
                    std::snprintf(rb, sizeof(rb), Tr("Esquive x2=%ld", "Flurry x2=%ld", "Ausweich x2=%ld", "Esquiva x2=%ld", "Schivata x2=%ld", "Ontwijk x2=%ld"), static_cast<long>(std::lround(it.total_power * live_mult * 2.0)));
                    append_tag(rb);
                }
                if (wtr & totk_extra::WT_SNEAK_16X) {
                    char sb[32];
                    std::snprintf(sb, sizeof(sb), Tr("Surprise x16=%ld", "Sneak x16=%ld", "Schleich x16=%ld", "Sigilo x16=%ld", "Furtivo x16=%ld", "Sluip x16=%ld"), static_cast<long>(std::lround(it.total_power * live_mult * 16.0)));
                    append_tag(sb);
                }
                if (wtr & totk_extra::WT_MIASMA_BANE) append_tag(Tr("+15 vs Miasmes", "+15 vs Gloom", "+15 geg. Miasma", "+15 vs Aura", "+15 vs Miasma", "+15 vs Miasma"));
                if (wtr & totk_extra::WT_SHATTER) append_tag(Tr("Brise-roche", "Rock Crusher", "Felsbrecher", "Romperrocas", "Spaccaroccia", "Steenbreker"));
                if (wtr & totk_extra::WT_REUSE) append_tag(Tr("Réutilisable", "Reusable", "Wiederverwendb.", "Reutilizable", "Riutilizzabile", "Herbruikbaar"));
                if (wtr & totk_extra::WT_BOOMERANG) append_tag(Tr("Lancer x1.5", "Throw x1.5", "Wurf x1.5", "Lanzar x1.5", "Lancio x1.5", "Gooi x1.5"));
                if (wtr & totk_extra::WT_WIND) append_tag(Tr("Rafale", "Gust", "Windstoß", "Ráfaga", "Raffica", "Windvlaag"));
                if (wtr & totk_extra::WT_MIASMA) append_tag(Tr("Miasme", "Gloom", "Miasma", "Aura", "Miasma", "Miasma"));

                if (tab == 1 && it.bow_multi > 1) {
                    live_mult *= static_cast<double>(it.bow_multi);
                    live_boost = true;
                    char mb[24];
                    std::snprintf(mb, sizeof(mb), Tr("Tir x%d", "Shot x%d", "Schuss x%d", "Tiro x%d", "Tiro x%d", "Schot x%d"), it.bow_multi);
                    append_tag(mb);
                }
                const long real_dmg = std::lround(it.total_power * live_mult);
                char wbuf[160]{};
                if (!tags.empty()) {
                    std::snprintf(wbuf, sizeof(wbuf), "%s %ld %s  ·  %s",
                                  Tr("RÉEL", "REAL", "ECHT", "REAL", "REALE", "ECHT"), real_dmg, ui_map.stat_atk, tags.c_str());
                } else {
                    std::snprintf(wbuf, sizeof(wbuf), "%s %ld %s  ·  %s",
                                  Tr("RÉEL", "REAL", "ECHT", "REAL", "REALE", "ECHT"), real_dmg, ui_map.stat_atk,
                                  Tr("Aucun passif actif", "No active passive", "Kein Passiv aktiv", "Sin pasiva activa", "Nessun passivo attivo", "Geen passief actief"));
                }
                h.publish_i64(h.userdata, "totk.inv.wpn_calc.vis", 1);
                h.publish_i64(h.userdata, "totk.inv.wpn_calc.active", live_boost ? 1 : 0);
                h.publish_text(h.userdata, "totk.inv.wpn_calc.line", wbuf);
            } else {
                h.publish_i64(h.userdata, "totk.inv.wpn_calc.vis", 0);
                h.publish_i64(h.userdata, "totk.inv.wpn_calc.active", 0);
                h.publish_text(h.userdata, "totk.inv.wpn_calc.line", "");
            }

            // Great Fairy Armor Upgrade Panel (tab == 3)
            const bool is_armor_sel = (tab == 3);
            const bool is_key_sel = (tab == 7);
            const bool show_fairy = (is_armor_sel && !state_.armor_bio_mode);
            const bool show_desc_now = (!is_armor_sel || state_.armor_bio_mode);
            h.publish_i64(h.userdata, "totk.inv.show_desc", (show_desc_now && !is_key_sel) ? 1 : 0);
            h.publish_i64(h.userdata, "totk.inv.show_desc_std", (!is_armor_sel && !is_wpn_calc && !is_key_sel) ? 1 : 0);
            h.publish_i64(h.userdata, "totk.inv.show_desc_wpn", is_wpn_calc ? 1 : 0);
            h.publish_i64(h.userdata, "totk.inv.show_desc_bio", (is_armor_sel && state_.armor_bio_mode) ? 1 : 0);
            h.publish_i64(h.userdata, "totk.inv.show_desc_key", is_key_sel ? 1 : 0);
            h.publish_i64(h.userdata, "totk.inv.armor_up.is_armor", is_armor_sel ? 1 : 0);
            h.publish_i64(h.userdata, "totk.inv.armor_up.show_panel", show_fairy ? 1 : 0);
            h.publish_text(h.userdata, "totk.inv.armor_up.bio_btn",
                           state_.armor_bio_mode ? Tr("FÉE", "FAIRY", "FEE", "HADA", "FATA", "FEE") : "BIO");
            if (is_armor_sel) {
                const auto* upg = totk_extra::FindArmorUpgrade(it.actor.c_str());
                const auto* rk = totk_extra::FindArmorRank(it.actor.c_str());
                if (upg) {
                    std::snprintf(buf, sizeof(buf), "%s %u -> %u  ·  DEF %d -> %u  ·  %u %s",
                                  Tr("Palier", "Tier", "Stufe", "Nivel", "Grado", "Niveau"),
                                  upg->cur_rank, upg->cur_rank + 1, it.defense, upg->next_def, upg->rupees,
                                  Tr("Rubis", "Rupees", "Rubine", "Rupias", "Rupie", "Rupees"));
                    h.publish_text(h.userdata, "totk.inv.armor_up.summary", buf);
                    h.publish_i64(h.userdata, "totk.inv.armor_up.has_mats", show_fairy ? 1 : 0);
                    h.publish_i64(h.userdata, "totk.inv.armor_up.no_mats", 0);
                    h.publish_text(h.userdata, "totk.inv.armor_up.no_mats_msg", "");
                    for (int m = 0; m < 3; ++m) {
                        char km_v[44], km_i[44], km_n[44], km_c[44], km_ok[44], km_ms[44];
                        std::snprintf(km_v,  sizeof(km_v),  "totk.inv.armor_up.mat.%d.vis", m);
                        std::snprintf(km_i,  sizeof(km_i),  "totk.inv.armor_up.mat.%d.icon", m);
                        std::snprintf(km_n,  sizeof(km_n),  "totk.inv.armor_up.mat.%d.name", m);
                        std::snprintf(km_c,  sizeof(km_c),  "totk.inv.armor_up.mat.%d.count", m);
                        std::snprintf(km_ok, sizeof(km_ok), "totk.inv.armor_up.mat.%d.ok", m);
                        std::snprintf(km_ms, sizeof(km_ms), "totk.inv.armor_up.mat.%d.miss", m);
                        const auto& mr = upg->mats[m];
                        if (show_fairy && mr.qty > 0 && mr.actor[0]) {
                            s32 owned = 0;
                            for (const auto& mat : state_.pouch[4]) {
                                if (mat.actor == mr.actor && mat.value > 0) owned += mat.value;
                            }
                            const auto* minfo = FindItemInfo(mr.actor);
                            const std::string mname = LocalizedItemName(mr.actor, minfo);
                            const std::string micon = GetItemIconPath(mr.actor, minfo, 4);
                            char cbuf[32];
                            std::snprintf(cbuf, sizeof(cbuf), "%d / %u", owned, mr.qty);
                            const bool enough = (owned >= static_cast<s32>(mr.qty));
                            h.publish_i64(h.userdata, km_v, 1);
                            h.publish_text(h.userdata, km_i, micon.c_str());
                            h.publish_text(h.userdata, km_n, mname.c_str());
                            h.publish_text(h.userdata, km_c, cbuf);
                            h.publish_i64(h.userdata, km_ok, enough ? 1 : 0);
                            h.publish_i64(h.userdata, km_ms, enough ? 0 : 1);
                        } else {
                            h.publish_i64(h.userdata, km_v, 0);
                            h.publish_text(h.userdata, km_i, "");
                            h.publish_text(h.userdata, km_n, "");
                            h.publish_text(h.userdata, km_c, "");
                            h.publish_i64(h.userdata, km_ok, 0);
                            h.publish_i64(h.userdata, km_ms, 0);
                        }
                    }
                } else {
                    const bool is_maxed = (rk && rk->rank >= 4);
                    h.publish_text(h.userdata, "totk.inv.armor_up.summary",
                                   is_maxed ? Tr("Palier MAX (4/4)  ·  Défense maximale", "MAX Tier (4/4)  ·  Max Defense",
                                                 "MAX Stufe (4/4)  ·  Maximaler Schutz", "Nivel MAX (4/4)  ·  Defensa máxima",
                                                 "Grado MAX (4/4)  ·  Difesa massima", "MAX niveau (4/4)  ·  Max verdediging")
                                            : Tr("Armure spéciale non améliorable", "Special armor cannot be upgraded",
                                                 "Spezialrüstung nicht verbesserbar", "Armadura especial no mejorable",
                                                 "Armatura speciale non potenziabile", "Speciaal pantser niet te verbeteren"));
                    h.publish_i64(h.userdata, "totk.inv.armor_up.has_mats", 0);
                    h.publish_i64(h.userdata, "totk.inv.armor_up.no_mats", show_fairy ? 1 : 0);
                    h.publish_text(h.userdata, "totk.inv.armor_up.no_mats_msg",
                                   is_maxed ? Tr("AMÉLIORATION AU MAXIMUM (4/4)", "FULLY UPGRADED (4/4)",
                                                 "VOLL VERBESSERT (4/4)", "MEJORA AL MÁXIMO (4/4)",
                                                 "POTENZIAMENTO MASSIMO (4/4)", "VOLLEDIG VERBETERD (4/4)")
                                            : Tr("CETTE PIÈCE NE PEUT PAS ÊTRE AMÉLIORÉE", "THIS PIECE CANNOT BE UPGRADED",
                                                 "DIESES TEIL IST NICHT VERBESSERBAR", "ESTA PIEZA NO SE PUEDE MEJORAR",
                                                 "QUESTO PEZZO NON È POTENZIABILE", "DIT STUK KAN NIET WORDEN VERBETERD"));
                    for (int m = 0; m < 3; ++m) {
                        char km_v[44], km_ok[44], km_ms[44];
                        std::snprintf(km_v,  sizeof(km_v),  "totk.inv.armor_up.mat.%d.vis", m);
                        std::snprintf(km_ok, sizeof(km_ok), "totk.inv.armor_up.mat.%d.ok", m);
                        std::snprintf(km_ms, sizeof(km_ms), "totk.inv.armor_up.mat.%d.miss", m);
                        h.publish_i64(h.userdata, km_v, 0);
                        h.publish_i64(h.userdata, km_ok, 0);
                        h.publish_i64(h.userdata, km_ms, 0);
                    }
                }
            } else {
                h.publish_text(h.userdata, "totk.inv.armor_up.summary", "");
                h.publish_i64(h.userdata, "totk.inv.armor_up.has_mats", 0);
                h.publish_i64(h.userdata, "totk.inv.armor_up.no_mats", 0);
                for (int m = 0; m < 3; ++m) {
                    char km_v[44], km_ok[44], km_ms[44];
                    std::snprintf(km_v,  sizeof(km_v),  "totk.inv.armor_up.mat.%d.vis", m);
                    std::snprintf(km_ok, sizeof(km_ok), "totk.inv.armor_up.mat.%d.ok", m);
                    std::snprintf(km_ms, sizeof(km_ms), "totk.inv.armor_up.mat.%d.miss", m);
                    h.publish_i64(h.userdata, km_v, 0);
                    h.publish_i64(h.userdata, km_ok, 0);
                    h.publish_i64(h.userdata, km_ms, 0);
                }
            }

            h.publish_text(h.userdata, "totk.inv.detail.desc", it.desc_fr.c_str());
            const int chars_per_line = (tab == 7) ? 54 : 28;
            int desc_lines = 0;
            int cur_col = 0;
            for (size_t ci = 0; ci < it.desc_fr.size(); ++ci) {
                const unsigned char ch = static_cast<unsigned char>(it.desc_fr[ci]);
                if (ch == '\n') {
                    ++desc_lines;
                    cur_col = 0;
                } else if ((ch & 0xC0u) != 0x80u) {
                    ++cur_col;
                    if (cur_col >= chars_per_line) {
                        ++desc_lines;
                        cur_col = 0;
                    }
                }
            }
            if (cur_col > 0 || desc_lines == 0) ++desc_lines;
            h.publish_i64(h.userdata, "totk.inv.detail.desc_h", std::max(126, desc_lines * 34 + 32));
            h.publish_i64(h.userdata, "totk.inv.selected", state_.inv_selected);

            if (tab <= 3) {
                h.publish_i64(h.userdata, "totk.inv.detail.can_equip", it.equipped ? 0 : 1);
                h.publish_i64(h.userdata, "totk.inv.detail.is_equipped", it.equipped ? 1 : 0);
                h.publish_i64(h.userdata, "totk.inv.detail.non_equip", 0);
                h.publish_text(h.userdata, "totk.inv.detail.equip_label",
                               it.equipped
                                   ? Tr("ÉQUIPÉ EN JEU [OK]", "EQUIPPED IN GAME [OK]", "AUSGERÜSTET [OK]", "EQUIPADO [OK]", "EQUIPAGGIATO [OK]", "UITGERUST [OK]")
                                   : Tr("ÉQUIPER CET OBJET", "EQUIP THIS ITEM", "AUSRÜSTEN", "EQUIPAR OBJETO", "EQUIPAGGIA", "UITRUSTEN"));
            } else {
                h.publish_i64(h.userdata, "totk.inv.detail.can_equip", 0);
                h.publish_i64(h.userdata, "totk.inv.detail.is_equipped", 0);
                h.publish_i64(h.userdata, "totk.inv.detail.non_equip", 0);
                h.publish_text(h.userdata, "totk.inv.detail.equip_label", "");
            }
            if (tab == 5) {
                const bool is_elix = (it.actor.rfind("Item_Cook_C_17", 0) == 0);
                h.publish_text(h.userdata, "totk.inv.detail.eat_label",
                               is_elix ? Tr("BOIRE", "DRINK", "TRINKEN", "BEBER", "BEVI", "DRINKEN")
                                       : Tr("MANGER", "EAT", "ESSEN", "COMER", "MANGIA", "ETEN"));
            } else {
                h.publish_text(h.userdata, "totk.inv.detail.eat_label", "");
            }
        } else {
            h.publish_i64(h.userdata, "totk.inv.detail.has_fuse", 0);
            h.publish_text(h.userdata, "totk.inv.detail.fuse_icon", "");
            h.publish_i64(h.userdata, "totk.inv.detail.has_bonus", 0);
            h.publish_text(h.userdata, "totk.inv.detail.bonus_icon", "");
            h.publish_i64(h.userdata, "totk.inv.detail.can_equip", 0);
            h.publish_i64(h.userdata, "totk.inv.detail.is_equipped", 0);
            h.publish_i64(h.userdata, "totk.inv.detail.non_equip", 1);
            h.publish_text(h.userdata, "totk.inv.detail.name", Tr("Aucun objet", "No item", "Kein Objekt", "Sin objeto", "Nessun oggetto", "Geen item"));
            h.publish_text(h.userdata, "totk.inv.detail.stat", "");
            h.publish_text(h.userdata, "totk.inv.detail.desc", "");
            h.publish_i64(h.userdata, "totk.inv.detail.desc_h", 126);
            h.publish_i64(h.userdata, "totk.inv.wpn_calc.vis", 0);
            h.publish_i64(h.userdata, "totk.inv.wpn_calc.active", 0);
            h.publish_i64(h.userdata, "totk.inv.show_desc", 1);
            h.publish_i64(h.userdata, "totk.inv.show_desc_std", 1);
            h.publish_i64(h.userdata, "totk.inv.show_desc_wpn", 0);
            h.publish_i64(h.userdata, "totk.inv.show_desc_bio", 0);
            h.publish_i64(h.userdata, "totk.inv.show_desc_key", 0);
            h.publish_i64(h.userdata, "totk.inv.armor_up.is_armor", 0);
            h.publish_i64(h.userdata, "totk.inv.armor_up.show_panel", 0);
            h.publish_i64(h.userdata, "totk.inv.armor_up.has_mats", 0);
            h.publish_i64(h.userdata, "totk.inv.armor_up.no_mats", 0);
            for (int m = 0; m < 3; ++m) {
                char km_v[44], km_ok[44], km_ms[44];
                std::snprintf(km_v,  sizeof(km_v),  "totk.inv.armor_up.mat.%d.vis", m);
                std::snprintf(km_ok, sizeof(km_ok), "totk.inv.armor_up.mat.%d.ok", m);
                std::snprintf(km_ms, sizeof(km_ms), "totk.inv.armor_up.mat.%d.miss", m);
                h.publish_i64(h.userdata, km_v, 0);
                h.publish_i64(h.userdata, km_ok, 0);
                h.publish_i64(h.userdata, km_ms, 0);
            }
            h.publish_i64(h.userdata, "totk.inv.selected", 0);
            h.publish_text(h.userdata, "totk.inv.detail.icon", "");
            h.publish_text(h.userdata, "totk.inv.detail.equip_label", Tr("SAC VIDE", "EMPTY BAG", "TASCHE LEER", "ALFORJA VACÍA", "BORSA VUOTA", "TAS LEEG"));
        }

        const uint8_t qcat = static_cast<uint8_t>(std::clamp<s64>(state_.quest_tab, 0, 3));

        struct QuestSortEntry {
            size_t idx;
            int priority; // 0 = EN COURS, 1 = NON COMMENCÉE, 2 = TERMINÉE
            const char* status_label;
            const char* status_col;
            const char* name_col;
        };

        std::vector<QuestSortEntry> sorted_quests;
        sorted_quests.reserve(totk_data::kQuestCount);
        const s64 qsf = std::clamp<s64>(state_.quest_status_filter, 0, 3);
        for (int s = 0; s < 4; ++s) {
            char ks[32];
            std::snprintf(ks, sizeof(ks), "totk.quest.sfilter.%d.sel", s);
            h.publish_i64(h.userdata, ks, (qsf == s) ? 1 : 0);
        }
        for (size_t i = 0; i < totk_data::kQuestCount; ++i) {
            if (totk_data::kQuests[i].category != qcat) continue;
            const auto& q = totk_data::kQuests[i];
            if (!ShouldShowQuest(q)) continue;

            const auto& qc = state_.quest_cache[i];
            if (qsf == 1 && qc.priority != 0) continue; // En cours
            if (qsf == 2 && qc.priority != 1) continue; // À faire / Non découverte
            if (qsf == 3 && qc.priority != 2) continue; // Terminées
            sorted_quests.push_back({i, qc.priority, qc.status_label, qc.status_col, qc.name_col});
        }

        std::stable_sort(sorted_quests.begin(), sorted_quests.end(), [](const QuestSortEntry& a, const QuestSortEntry& b) {
            return a.priority < b.priority;
        });

        const s64 max_quest_scroll = (sorted_quests.size() > 6) ? static_cast<s64>(sorted_quests.size() - 6) : 0;
        state_.quest_scroll = std::clamp<s64>(state_.quest_scroll, 0, max_quest_scroll);
        state_.quest_page = state_.quest_scroll / 6;
        h.publish_i64(h.userdata, "totk.quest.tab", qcat);
        for (uint8_t qt = 0; qt < 4; ++qt) {
            char kq[32];
            std::snprintf(kq, sizeof(kq), "totk.quest.tab.%u.sel", qt);
            h.publish_i64(h.userdata, kq, (qcat == qt) ? 1 : 0);
        }
        h.publish_i64(h.userdata, "totk.quest.count", static_cast<s64>(sorted_quests.size()));

        const size_t qbase = static_cast<size_t>(state_.quest_scroll);
        const size_t qend = std::min(qbase + 6, sorted_quests.size());
        if (sorted_quests.empty()) {
            std::snprintf(buf, sizeof(buf), "Aucune quête disponible");
        } else {
            std::snprintf(buf, sizeof(buf), "Quêtes %zu-%zu sur %zu",
                          qbase + 1, qend, sorted_quests.size());
        }
        h.publish_text(h.userdata, "totk.quest.page_text", buf);
        h.publish_text(h.userdata, "totk.quest.scroll_text", buf);
        {
            size_t cnt_act = 0, cnt_undisc = 0, cnt_done = 0;
            for (const auto& se : sorted_quests) {
                if (se.priority == 0) cnt_act++;
                else if (se.priority == 1) cnt_undisc++;
                else cnt_done++;
            }
            std::snprintf(buf, sizeof(buf), "Act: %zu | ? : %zu | Fini: %zu",
                          cnt_act, cnt_undisc, cnt_done);
            h.publish_text(h.userdata, "totk.quest.summary", buf);
        }

        static const auto s_quest_keys = []() {
            struct QuestKeys {
                char vis[32];
                char name[32];
                char name_col[32];
                char sel[32];
                char status[32];
                char color[32];
                char icon[32];
                char done[32];
                char act[32];
                char rdy[32];
            };
            std::array<QuestKeys, 230> arr{};
            for (size_t i = 0; i < 230; ++i) {
                std::snprintf(arr[i].vis,      sizeof(arr[i].vis),      "totk.quest.item.%zu.vis", i);
                std::snprintf(arr[i].name,     sizeof(arr[i].name),     "totk.quest.item.%zu.name", i);
                std::snprintf(arr[i].name_col, sizeof(arr[i].name_col), "totk.quest.item.%zu.name_col", i);
                std::snprintf(arr[i].sel,      sizeof(arr[i].sel),      "totk.quest.item.%zu.sel", i);
                std::snprintf(arr[i].status,   sizeof(arr[i].status),   "totk.quest.item.%zu.status", i);
                std::snprintf(arr[i].color,    sizeof(arr[i].color),    "totk.quest.item.%zu.color", i);
                std::snprintf(arr[i].icon,     sizeof(arr[i].icon),     "totk.quest.item.%zu.icon", i);
                std::snprintf(arr[i].done,     sizeof(arr[i].done),     "totk.quest.item.%zu.is_done", i);
                std::snprintf(arr[i].act,      sizeof(arr[i].act),      "totk.quest.item.%zu.is_active", i);
                std::snprintf(arr[i].rdy,      sizeof(arr[i].rdy),      "totk.quest.item.%zu.is_ready", i);
            }
            return arr;
        }();

        // Publish all quests for continuous scroll list
        for (size_t qi = 0; qi < 230; ++qi) {
            const auto& k = s_quest_keys[qi];
            if (qi < sorted_quests.size()) {
                const auto& se = sorted_quests[qi];
                const auto& q = totk_data::kQuests[se.idx];
                h.publish_i64(h.userdata, k.vis, 1);
                h.publish_text(h.userdata, k.name, LocalizedQuestName(q.id, q.name_fr));
                h.publish_text(h.userdata, k.name_col, se.name_col);
                h.publish_text(h.userdata, k.status, se.status_label);
                h.publish_text(h.userdata, k.color, se.status_col);
                h.publish_i64(h.userdata, k.done, (se.priority == 2) ? 1 : 0);
                h.publish_i64(h.userdata, k.act,  (se.priority == 0) ? 1 : 0);
                h.publish_i64(h.userdata, k.rdy,  (se.priority == 1) ? 1 : 0);
                const char* icon_path = (se.priority == 2)
                                            ? "module:totk:ui/marker_korok_found"
                                            : ((se.priority == 0) ? "module:totk:ui/marker_tear" : "module:totk:ui/icon_heart_empty");
                h.publish_text(h.userdata, k.icon, icon_path);
                h.publish_i64(h.userdata, k.sel, (static_cast<s64>(qi) == state_.quest_selected) ? 1 : 0);
            } else {
                h.publish_i64(h.userdata, k.vis, 0);
                h.publish_i64(h.userdata, k.done, 0);
                h.publish_i64(h.userdata, k.act, 0);
                h.publish_i64(h.userdata, k.rdy, 0);
                h.publish_i64(h.userdata, k.sel, 0);
            }
        }

        for (size_t s = 0; s < 6; ++s) {
            char kvis[32], kname[32], kncol[32], ksel[32], kstat[32], kcol[32], kicon[32];
            char kdone[32], kact[32], krdy[32];
            std::snprintf(kvis, sizeof(kvis), "totk.quest.slot.%zu.vis", s);
            std::snprintf(kname, sizeof(kname), "totk.quest.slot.%zu.name", s);
            std::snprintf(kncol, sizeof(kncol), "totk.quest.slot.%zu.name_col", s);
            std::snprintf(ksel, sizeof(ksel), "totk.quest.slot.%zu.sel", s);
            std::snprintf(kstat, sizeof(kstat), "totk.quest.slot.%zu.status", s);
            std::snprintf(kcol, sizeof(kcol), "totk.quest.slot.%zu.color", s);
            std::snprintf(kicon, sizeof(kicon), "totk.quest.slot.%zu.icon", s);
            std::snprintf(kdone, sizeof(kdone), "totk.quest.slot.%zu.is_done", s);
            std::snprintf(kact, sizeof(kact), "totk.quest.slot.%zu.is_active", s);
            std::snprintf(krdy, sizeof(krdy), "totk.quest.slot.%zu.is_ready", s);
            const size_t qi = qbase + s;
            h.publish_i64(h.userdata, ksel, (static_cast<s64>(qi) == state_.quest_selected) ? 1 : 0);
            if (qi < sorted_quests.size()) {
                const auto& se = sorted_quests[qi];
                const auto& q = totk_data::kQuests[se.idx];
                h.publish_i64(h.userdata, kvis, 1);
                h.publish_text(h.userdata, kname, LocalizedQuestName(q.id, q.name_fr));
                h.publish_text(h.userdata, kncol, se.name_col);
                h.publish_text(h.userdata, kstat, se.status_label);
                h.publish_text(h.userdata, kcol, se.status_col);
                h.publish_i64(h.userdata, kdone, (se.priority == 2) ? 1 : 0);
                h.publish_i64(h.userdata, kact,  (se.priority == 0) ? 1 : 0);
                h.publish_i64(h.userdata, krdy,  (se.priority == 1) ? 1 : 0);
                const char* icon_path = (se.priority == 2)
                                            ? "module:totk:ui/marker_korok_found"
                                            : ((se.priority == 0) ? "module:totk:ui/marker_tear" : "module:totk:ui/icon_heart_empty");
                h.publish_text(h.userdata, kicon, icon_path);
            } else {
                h.publish_i64(h.userdata, kvis, 0);
                h.publish_text(h.userdata, kname, "");
                h.publish_text(h.userdata, kncol, "#FFFFF4CC");
                h.publish_text(h.userdata, kstat, "");
                h.publish_text(h.userdata, kcol, "#00000000");
                h.publish_i64(h.userdata, kdone, 0);
                h.publish_i64(h.userdata, kact, 0);
                h.publish_i64(h.userdata, krdy, 0);
                h.publish_text(h.userdata, kicon, "module:totk:ui/marker_tear");
            }
        }
        const size_t qsel_idx = static_cast<size_t>(std::clamp<s64>(state_.quest_selected, 0, static_cast<s64>(sorted_quests.size() > 0 ? sorted_quests.size() - 1 : 0)));
        if (qsel_idx < sorted_quests.size()) {
            const auto& se = sorted_quests[qsel_idx];
            const auto& q = totk_data::kQuests[se.idx];
            const char* q_desc = LocalizedQuestDesc(q.id, q.desc_fr);
            h.publish_text(h.userdata, "totk.quest.detail.name", LocalizedQuestName(q.id, q.name_fr));
            h.publish_text(h.userdata, "totk.quest.detail.desc", q_desc);
            int q_lines = 1;
            int cur_col = 0;
            for (const char* p = q_desc; *p; ++p) {
                if (*p == '\n') { ++q_lines; cur_col = 0; }
                else { ++cur_col; if (cur_col >= 28) { ++q_lines; cur_col = 0; } }
            }
            h.publish_i64(h.userdata, "totk.quest.detail.desc_h", std::max(160, q_lines * 28 + 32));
            const auto& ui_q = totk_i18n::GetUiStrings(state_.ui_lang);
            const char* detail_stat = (se.priority == 2) ? ui_q.quest_done : ((se.priority == 0) ? ui_q.quest_active : ui_q.quest_ready);
            h.publish_text(h.userdata, "totk.quest.detail.status", detail_stat);
            const auto* qc = totk_quest_coords::FindQuestCoord(q.id);
            h.publish_i64(h.userdata, "totk.quest.detail.has_coord", qc ? 1 : 0);
            if (qc) {
                static const char* const kQLayerTex[3] = {
                    "module:totk:map/surface",
                    "module:totk:map/sky",
                    "module:totk:map/depths",
                };
                h.publish_text(h.userdata, "totk.quest.map.tex", kQLayerTex[std::clamp(qc->layer, 0, 2)]);
                h.publish_f64(h.userdata, "totk.quest.map.px", qc->map_x);
                h.publish_f64(h.userdata, "totk.quest.map.py", qc->map_y);
                h.publish_f64(h.userdata, "totk.quest.map.x0", qc->map_x - 950.0);
                h.publish_f64(h.userdata, "totk.quest.map.y0", qc->map_y - 490.0);
                h.publish_f64(h.userdata, "totk.quest.map.x1", qc->map_x + 950.0);
                h.publish_f64(h.userdata, "totk.quest.map.y1", qc->map_y + 490.0);
            }
        } else if (!sorted_quests.empty()) {
            const auto& q = totk_data::kQuests[sorted_quests[0].idx];
            h.publish_text(h.userdata, "totk.quest.detail.name", LocalizedQuestName(q.id, q.name_fr));
            h.publish_text(h.userdata, "totk.quest.detail.desc", LocalizedQuestDesc(q.id, q.desc_fr));
            h.publish_i64(h.userdata, "totk.quest.detail.desc_h", 200);
            h.publish_text(h.userdata, "totk.quest.detail.status", "NON COMMENCÉE");
            const auto* qc = totk_quest_coords::FindQuestCoord(q.id);
            h.publish_i64(h.userdata, "totk.quest.detail.has_coord", qc ? 1 : 0);
            if (qc) {
                static const char* const kQLayerTex[3] = {
                    "module:totk:map/surface",
                    "module:totk:map/sky",
                    "module:totk:map/depths",
                };
                h.publish_text(h.userdata, "totk.quest.map.tex", kQLayerTex[std::clamp(qc->layer, 0, 2)]);
                h.publish_f64(h.userdata, "totk.quest.map.px", qc->map_x);
                h.publish_f64(h.userdata, "totk.quest.map.py", qc->map_y);
                h.publish_f64(h.userdata, "totk.quest.map.x0", qc->map_x - 950.0);
                h.publish_f64(h.userdata, "totk.quest.map.y0", qc->map_y - 490.0);
                h.publish_f64(h.userdata, "totk.quest.map.x1", qc->map_x + 950.0);
                h.publish_f64(h.userdata, "totk.quest.map.y1", qc->map_y + 490.0);
            }
        } else {
            h.publish_text(h.userdata, "totk.quest.detail.name", "Aucune quête");
            h.publish_text(h.userdata, "totk.quest.detail.desc", "");
            h.publish_i64(h.userdata, "totk.quest.detail.desc_h", 120);
            h.publish_text(h.userdata, "totk.quest.detail.status", "");
            h.publish_i64(h.userdata, "totk.quest.detail.has_coord", 0);
        }
        const bool q_has_fb = (state_.quest_feedback_ticks > 0 && !state_.quest_feedback_text.empty());
        h.publish_i64(h.userdata, "totk.quest.has_feedback", q_has_fb ? 1 : 0);
        h.publish_text(h.userdata, "totk.quest.feedback_text", q_has_fb ? state_.quest_feedback_text.c_str() : "");

        // Hyrule Compendium (Encyclopédie d'Hyrule)
        {
            static const auto s_comp_keys = []() {
                struct CompKeys {
                    char vis[28];
                    char sel[28];
                    char missing[28];
                    char done[28];
                    char icon[28];
                    char name[28];
                    char status[28];
                };
                std::array<CompKeys, 180> arr{};
                for (size_t i = 0; i < arr.size(); ++i) {
                    std::snprintf(arr[i].vis,     sizeof(arr[i].vis),     "totk.comp.item.%zu.vis", i);
                    std::snprintf(arr[i].sel,     sizeof(arr[i].sel),     "totk.comp.item.%zu.sel", i);
                    std::snprintf(arr[i].missing, sizeof(arr[i].missing), "totk.comp.item.%zu.missing", i);
                    std::snprintf(arr[i].done,    sizeof(arr[i].done),    "totk.comp.item.%zu.done", i);
                    std::snprintf(arr[i].icon,    sizeof(arr[i].icon),    "totk.comp.item.%zu.icon", i);
                    std::snprintf(arr[i].name,    sizeof(arr[i].name),    "totk.comp.item.%zu.name", i);
                    std::snprintf(arr[i].status,  sizeof(arr[i].status),  "totk.comp.item.%zu.status", i);
                }
                return arr;
            }();

            const int ccat = static_cast<int>(std::clamp<s64>(state_.comp_cat, 0, 4));
            const int cflt = static_cast<int>(std::clamp<s64>(state_.comp_filter, 0, 2));
            h.publish_i64(h.userdata, "totk.comp.cat", ccat);
            for (int c = 0; c < 5; ++c) {
                char kc[28];
                std::snprintf(kc, sizeof(kc), "totk.comp.cat.%d.sel", c);
                h.publish_i64(h.userdata, kc, (ccat == c) ? 1 : 0);
            }
            for (int f = 0; f < 3; ++f) {
                char kf[32];
                std::snprintf(kf, sizeof(kf), "totk.comp.filter.%d.sel", f);
                h.publish_i64(h.userdata, kf, (cflt == f) ? 1 : 0);
            }

            size_t tot_acq = 0;
            std::array<size_t, 5> cat_tot{}, cat_acq{};
            for (size_t i = 0; i < totk_extra::kCompendiumCount; ++i) {
                const uint8_t c = totk_extra::kCompendium[i].cat;
                if (c < 5) cat_tot[c]++;
                if (state_.comp_state[i] != 0) {
                    tot_acq++;
                    if (c < 5) cat_acq[c]++;
                }
            }
            const size_t tot_miss = totk_extra::kCompendiumCount - tot_acq;
            const auto& ui_c = totk_i18n::GetUiStrings(state_.ui_lang);
            for (int c = 0; c < 5; ++c) {
                char kcl[32], cb[40];
                std::snprintf(kcl, sizeof(kcl), "totk.comp.cat.%d.label", c);
                std::snprintf(cb, sizeof(cb), "%s %zu/%zu", ui_c.comp_cats[c], cat_acq[c], cat_tot[c]);
                h.publish_text(h.userdata, kcl, cb);
            }
            std::snprintf(buf, sizeof(buf),
                          Tr("Encyclopédie : %zu / %zu  (%zu manquantes)",
                             "Compendium: %zu / %zu  (%zu missing)",
                             "Handbuch: %zu / %zu  (%zu fehlen)",
                             "Enciclopedia: %zu / %zu  (%zu faltan)",
                             "Compendio: %zu / %zu  (%zu mancanti)",
                             "Encyclopedie: %zu / %zu  (%zu ontbr.)"),
                          tot_acq, totk_extra::kCompendiumCount, tot_miss);
            h.publish_text(h.userdata, "totk.comp.header", buf);

            const auto cvis = BuildCompendiumIndices();
            h.publish_i64(h.userdata, "totk.comp.count", static_cast<s64>(std::min<size_t>(cvis.size(), 180)));
            if (!cvis.empty()) {
                state_.comp_selected = std::clamp<s64>(state_.comp_selected, 0, static_cast<s64>(cvis.size() - 1));
            } else {
                state_.comp_selected = 0;
            }
            for (size_t i = 0; i < 180; ++i) {
                const auto& ck = s_comp_keys[i];
                if (i < cvis.size()) {
                    const size_t ci = cvis[i];
                    const auto& ce = totk_extra::kCompendium[ci];
                    const uint8_t st = state_.comp_state[ci];
                    const bool is_miss = (st == 0);
                    const bool is_sel = (static_cast<s64>(i) == state_.comp_selected);
                    const std::string picon = std::string("module:totk:pb/") + ce.actor;
                    h.publish_i64(h.userdata, ck.vis, 1);
                    h.publish_i64(h.userdata, ck.sel, is_sel ? 1 : 0);
                    h.publish_i64(h.userdata, ck.missing, is_miss ? 1 : 0);
                    h.publish_i64(h.userdata, ck.done, is_miss ? 0 : 1);
                    h.publish_text(h.userdata, ck.icon, picon.c_str());
                    h.publish_text(h.userdata, ck.name, LocalizedPbName(ce.actor, ce.name_fr));
                    h.publish_text(h.userdata, ck.status,
                                   is_miss ? ui_c.comp_missing : ((st == 1) ? ui_c.comp_photo : ui_c.comp_bought));
                } else {
                    h.publish_i64(h.userdata, ck.vis, 0);
                    h.publish_i64(h.userdata, ck.sel, 0);
                    h.publish_i64(h.userdata, ck.missing, 0);
                    h.publish_i64(h.userdata, ck.done, 0);
                }
            }

            if (static_cast<size_t>(state_.comp_selected) < cvis.size()) {
                const size_t ci = cvis[static_cast<size_t>(state_.comp_selected)];
                const auto& ce = totk_extra::kCompendium[ci];
                const uint8_t st = state_.comp_state[ci];
                const std::string picon = std::string("module:totk:pb/") + ce.actor;
                h.publish_text(h.userdata, "totk.comp.detail.icon", picon.c_str());
                h.publish_text(h.userdata, "totk.comp.detail.name", LocalizedPbName(ce.actor, ce.name_fr));
                h.publish_text(h.userdata, "totk.comp.detail.status",
                               (st == 0) ? ui_c.comp_missing
                                         : ((st == 1) ? ui_c.comp_photo : ui_c.comp_bought));
                std::snprintf(buf, sizeof(buf), "%s  ·  %s",
                              ui_c.comp_cats[ce.cat < 5 ? ce.cat : 0], ce.actor);
                h.publish_text(h.userdata, "totk.comp.detail.sub", buf);
                h.publish_i64(h.userdata, "totk.comp.detail.can_track", 1);
            } else {
                h.publish_text(h.userdata, "totk.comp.detail.icon", "module:totk:ability/camera");
                h.publish_text(h.userdata, "totk.comp.detail.name",
                               (cflt == 1) ? "Catégorie complète !" : "Aucune entrée");
                h.publish_text(h.userdata, "totk.comp.detail.status",
                               (cflt == 1) ? "Toutes les photos de cette catégorie sont acquises." : "");
                h.publish_text(h.userdata, "totk.comp.detail.sub", "");
                h.publish_i64(h.userdata, "totk.comp.detail.can_track", 0);
            }
        }
    }

    void Sample(const EdenDsmodHostApi& h) {
        if (!h.main_base || !h.publish_i64 || !h.publish_text || !h.publish_f64) {
            return;
        }
        last_host_ = h;
        has_host_ = true;
        state_.bridge.poll(host_ext_);
        ReadLiveGameMemory(h);
        if (h.get_i64 && h.get_f64) {
            const s64 seq = h.get_i64(h.userdata, "@map_tap_seq", 0);
            if (seq > 0 && seq != state_.last_map_tap_seq) {
                state_.last_map_tap_seq = seq;
                if (state_.pin_mode) {
                    const double tx = h.get_f64(h.userdata, "@map_tap_x", 0.0);
                    const double ty = h.get_f64(h.userdata, "@map_tap_y", 0.0);
                    const int cur_layer = static_cast<int>(std::clamp<s64>(state_.map_layer, 0, 2));
                    int hit_idx = -1;
                    double best_d2 = 220.0 * 220.0;
                    for (size_t i = 0; i < state_.custom_pins.size(); ++i) {
                        if (state_.custom_pins[i].layer != cur_layer) continue;
                        const double dx = state_.custom_pins[i].x - tx;
                        const double dy = state_.custom_pins[i].y - ty;
                        const double d2 = dx * dx + dy * dy;
                        if (d2 < best_d2) {
                            best_d2 = d2;
                            hit_idx = static_cast<int>(i);
                        }
                    }
                    if (hit_idx >= 0) {
                        state_.custom_pins.erase(state_.custom_pins.begin() + hit_idx);
                    } else if (state_.custom_pins.size() < 8) {
                        state_.custom_pins.push_back({tx, ty, cur_layer, 0});
                    }
                    SavePrefs();
                }
            }
        }
        if (h.begin_output) {
            h.begin_output(h.userdata);
        }
        PublishAll(h);
        if (h.end_output) {
            h.end_output(h.userdata);
        }
    }

    bool HandleAction(const char* action, s64 arg) {
        if (!action) {
            return false;
        }
        if (std::strcmp(action, "cycle_lang") == 0) {
            if (!state_.lang_manual) {
                state_.lang_manual = true;
                state_.ui_lang = 0;
            } else if (state_.ui_lang + 1 < 6) {
                state_.ui_lang++;
            } else {
                state_.lang_manual = false; // Back to AUTO
            }
            state_.locale_texts.Clear();
            state_.last_published_lang = -1;
            state_.pouch_polled_once = false;
            state_.pouch_poll_tick = 0;
            if (has_host_) {
                EnsureLocaleLoaded(last_host_);
                SavePrefs();
                PublishAll(last_host_);
            }
            return true;
        }
        if (!state_.in_world && std::strncmp(action, "nav_", 4) == 0 && std::strcmp(action, "nav_ready") != 0) {
            return true;
        }
        if (std::strcmp(action, "map_regions_open") == 0) {
            state_.regions_open = !state_.regions_open;
            state_.boss_tracker_open = false;
            if (has_host_) PublishAll(last_host_);
            return true;
        }
        if (std::strcmp(action, "map_regions_close") == 0) {
            state_.regions_open = false;
            if (has_host_) PublishAll(last_host_);
            return true;
        }
        if (std::strcmp(action, "map_btrk_open") == 0) {
            state_.boss_tracker_open = !state_.boss_tracker_open;
            state_.regions_open = false;
            if (has_host_) PublishAll(last_host_);
            return true;
        }
        if (std::strcmp(action, "map_btrk_close") == 0) {
            state_.boss_tracker_open = false;
            if (has_host_) PublishAll(last_host_);
            return true;
        }
        if (std::strcmp(action, "blood_moon_reset") == 0) {
            return true;
        }
        if (std::strncmp(action, "map_btrk_locate_", 16) == 0) {
            const int kind = std::clamp(std::atoi(action + 16), 0, 6);
            for (size_t b = 0; b < totk_boss::kBossCount; ++b) {
                const auto& bs = totk_boss::kBosses[b];
                if (bs.kind != kind) continue;
                if (b < state_.boss_defeated.size() && state_.boss_defeated[b] != 0) continue;
                state_.quest_pin_active = true;
                state_.quest_pin_x = bs.x;
                state_.quest_pin_y = -bs.z;
                state_.quest_pin_layer = bs.layer;
                state_.quest_pin_name = LocalizedPbName(bs.actor, bs.actor);
                state_.map_layer = bs.layer;
                state_.manual_layer = true;
                state_.map_focus_active = true;
                state_.map_focus_ticks = 0;
                state_.map_focus_x = bs.x;
                state_.map_focus_y = -bs.z;
                state_.boss_tracker_open = false;
                break;
            }
            if (has_host_) PublishAll(last_host_);
            return true;
        }
        if (std::strcmp(action, "inv_fplan_open") == 0) {
            state_.fairy_planner_open = !state_.fairy_planner_open;
            if (has_host_) PublishAll(last_host_);
            return true;
        }
        if (std::strcmp(action, "inv_fplan_close") == 0) {
            state_.fairy_planner_open = false;
            if (has_host_) PublishAll(last_host_);
            return true;
        }
        if (std::strcmp(action, "inv_fplan_filter") == 0) {
            state_.fairy_planner_filter = std::clamp<s64>(arg, 0, 1);
            if (has_host_) PublishAll(last_host_);
            return true;
        }
        if (std::strncmp(action, "inv_fplan_track_", 16) == 0) {
            const size_t idx = static_cast<size_t>(std::atoi(action + 16));
            if (idx < state_.fairy_planner_actors.size()) {
                const std::string& act = state_.fairy_planner_actors[idx];
                const auto* info = FindItemInfo(act.c_str());
                ApplyPurahSensorDirect(kValSensorActor, act.c_str(), LocalizedItemName(act, info).c_str());
            }
            if (has_host_) PublishAll(last_host_);
            return true;
        }
        if (std::strcmp(action, "inv_fsim_open") == 0) {
            state_.fuse_sim_open = !state_.fuse_sim_open;
            if (has_host_) PublishAll(last_host_);
            return true;
        }
        if (std::strcmp(action, "inv_fsim_close") == 0) {
            state_.fuse_sim_open = false;
            if (has_host_) PublishAll(last_host_);
            return true;
        }
        if (std::strncmp(action, "inv_fsim_wpn_", 13) == 0) {
            state_.fuse_sim_wpn_idx = std::atoll(action + 13);
            if (has_host_) PublishAll(last_host_);
            return true;
        }
        if (std::strncmp(action, "inv_fsim_mat_", 13) == 0) {
            state_.fuse_sim_mat_idx = std::atoll(action + 13);
            if (has_host_) PublishAll(last_host_);
            return true;
        }
        if (std::strcmp(action, "inv_fsim_apply") == 0) {
            if (!state_.fuse_sim_wpn_list.empty() && !state_.fuse_sim_mat_list.empty() && has_host_) {
                const size_t wi = state_.fuse_sim_wpn_list[static_cast<size_t>(std::clamp<s64>(state_.fuse_sim_wpn_idx, 0, static_cast<s64>(state_.fuse_sim_wpn_list.size() - 1)))];
                const size_t mi = state_.fuse_sim_mat_list[static_cast<size_t>(std::clamp<s64>(state_.fuse_sim_mat_idx, 0, static_cast<s64>(state_.fuse_sim_mat_list.size() - 1)))];
                FuseMatToEntry(last_host_, 4, mi, 0, wi);
                state_.fuse_sim_open = false;
                PublishAll(last_host_);
            }
            return true;
        }
        if (std::strcmp(action, "set_layer") == 0) {
            state_.map_layer = std::clamp<s64>(arg, 0, 2);
            state_.manual_layer = true;
            state_.map_focus_active = false;
            state_.selected_marker_idx = -1;
            if (has_host_) PublishAll(last_host_);
            return true;
        }
        if (std::strcmp(action, "map_toggle_pin_mode") == 0) {
            state_.pin_mode = !state_.pin_mode;
            if (has_host_) PublishAll(last_host_);
            return true;
        }
        if (std::strcmp(action, "map_clear_pins") == 0) {
            state_.custom_pins.clear();
            state_.quest_pin_active = false;
            state_.pin_mode = false;
            SavePrefs();
            if (has_host_) PublishAll(last_host_);
            return true;
        }
        if (std::strcmp(action, "map_tap_pin") == 0) {
            // Handled in Sample() where @map_tap_seq / @map_tap_x / @map_tap_y are populated in module_snapshot
            return true;
        }
        if (std::strcmp(action, "mini_zoom_in") == 0 || std::strcmp(action, "mini_zoom_out") == 0) {
            const s64 d = (std::strcmp(action, "mini_zoom_in") == 0) ? -1 : 1;
            state_.mini_zoom = std::clamp<s64>(state_.mini_zoom + d, 0, 5);
            SavePrefs();
            if (has_host_) PublishAll(last_host_);
            return true;
        }
        if (std::strncmp(action, "mini_zoom_set_", 14) == 0) {
            // segment 0 = dézoom max (index 5), segment 5 = zoom max (index 0)
            state_.mini_zoom = std::clamp<s64>(5 - std::atoll(action + 14), 0, 5);
            SavePrefs();
            if (has_host_) PublishAll(last_host_);
            return true;
        }
        if (std::strcmp(action, "layer_prev") == 0 || std::strcmp(action, "layer_next") == 0) {
            const s64 dir = (std::strcmp(action, "layer_next") == 0) ? 1 : 2;
            state_.map_layer = (std::clamp<s64>(state_.map_layer, 0, 2) + dir) % 3;
            state_.manual_layer = true;
            state_.selected_marker_idx = -1;
            if (has_host_) PublishAll(last_host_);
            return true;
        }
        if (std::strcmp(action, "map_center_link") == 0) {
            state_.map_focus_active = false;
            state_.manual_layer = false;
            state_.map_layer = state_.player_layer;
            ++state_.map_reset_seq;
            if (has_host_) PublishAll(last_host_);
            return true;
        }
        if (std::strcmp(action, "auto_layer") == 0) {
            state_.manual_layer = false;
            state_.map_layer = state_.player_layer;
            if (has_host_) PublishAll(last_host_);
            return true;
        }
        if (std::strcmp(action, "map_filters_open") == 0) {
            state_.map_filters_open = !state_.map_filters_open;
            if (has_host_) PublishAll(last_host_);
            return true;
        }
        if (std::strcmp(action, "map_filters_close") == 0) {
            state_.map_filters_open = false;
            if (has_host_) PublishAll(last_host_);
            return true;
        }
        if (std::strcmp(action, "map_sensor_open") == 0) {
            state_.map_filters_open = false;
            state_.map_sensor_open = !state_.map_sensor_open;
            if (has_host_) PublishAll(last_host_);
            return true;
        }
        if (std::strcmp(action, "map_sensor_close") == 0) {
            state_.map_sensor_open = false;
            if (has_host_) PublishAll(last_host_);
            return true;
        }
        if (std::strcmp(action, "map_sensor_off") == 0) {
            ApplyPurahSensorDirect(kValSensorNone, "", Tr("Désactivé", "Off", "Aus", "Apagado", "Spento", "Uit"));
            if (has_host_) PublishAll(last_host_);
            return true;
        }
        if (std::strcmp(action, "map_sensor_shrine") == 0) {
            ApplyPurahSensorDirect(kValSensorDungeon, "", Tr("Sanctuaires", "Shrines", "Schreine", "Santuarios", "Sacrari", "Tempels"));
            if (has_host_) PublishAll(last_host_);
            return true;
        }
        if (std::strcmp(action, "map_sensor_chest") == 0) {
            ApplyPurahSensorDirect(kValSensorActor, "TBox_Field_Iron", Tr("Coffre au trésor", "Treasure Chest", "Schatztruhe", "Cofre del tesoro", "Forziere", "Schatkist"));
            if (has_host_) PublishAll(last_host_);
            return true;
        }
        if (std::strcmp(action, "map_sensor_elusis") == 0) {
            ApplyPurahSensorDirect(kValSensorActor, "Enemy_CaveMaster_000", Tr("Élusis (Grottes)", "Bubbulfrog (Caves)", "Mayoi (Höhlen)", "Fantasmo (Cuevas)", "Rospetto (Grotte)", "Grotkikker"));
            if (has_host_) PublishAll(last_host_);
            return true;
        }
        if (std::strcmp(action, "map_sensor_tab") == 0) {
            state_.map_sensor_tab = std::clamp<s64>(arg, 0, 4);
            state_.map_sensor_page = 0;
            if (has_host_) PublishAll(last_host_);
            return true;
        }
        if (std::strcmp(action, "map_sensor_tab_prev") == 0 || std::strcmp(action, "map_sensor_tab_next") == 0) {
            const s64 dir = (std::strcmp(action, "map_sensor_tab_next") == 0) ? 1 : 4;
            state_.map_sensor_tab = (std::clamp<s64>(state_.map_sensor_tab, 0, 4) + dir) % 5;
            state_.map_sensor_page = 0;
            if (has_host_) PublishAll(last_host_);
            return true;
        }
        if (std::strcmp(action, "map_sensor_page_prev") == 0) {
            if (state_.map_sensor_page > 0) --state_.map_sensor_page;
            if (has_host_) PublishAll(last_host_);
            return true;
        }
        if (std::strcmp(action, "map_sensor_page_next") == 0) {
            ++state_.map_sensor_page;
            if (has_host_) PublishAll(last_host_);
            return true;
        }
        if (std::strcmp(action, "map_sensor_pick") == 0) {
            const int mtab = static_cast<int>(std::clamp<s64>(state_.map_sensor_tab, 0, 4));
            const auto entries = BuildMapSensorEntries(mtab);
            const size_t idx = static_cast<size_t>(std::max<s64>(0, arg));
            if (idx < entries.size()) {
                ApplyPurahSensorDirect(kValSensorActor, entries[idx].actor.c_str(), entries[idx].name_fr.c_str());
            }
            if (has_host_) PublishAll(last_host_);
            return true;
        }
        if (std::strcmp(action, "map_filter_all_on") == 0) {
            state_.filter_shrines = 1;
            state_.filter_towers  = 1;
            state_.filter_tears   = 1;
            state_.filter_places  = 1;
            state_.filter_bosses  = 1;
            state_.filter_boss_kind = {1, 1, 1, 1, 1, 1, 1};
            SavePrefs();
            if (has_host_) PublishAll(last_host_);
            return true;
        }
        if (std::strcmp(action, "map_filter_all_off") == 0) {
            state_.filter_shrines = 0;
            state_.filter_towers  = 0;
            state_.filter_tears   = 0;
            state_.filter_places  = 0;
            state_.filter_koroks  = 0;
            state_.filter_bosses  = 0;
            SavePrefs();
            if (has_host_) PublishAll(last_host_);
            return true;
        }
        if (std::strcmp(action, "toggle_boss_filter") == 0) {
            if (arg >= 0 && arg < 7) {
                state_.filter_boss_kind[static_cast<size_t>(arg)] = state_.filter_boss_kind[static_cast<size_t>(arg)] ? 0 : 1;
                if (state_.filter_boss_kind[static_cast<size_t>(arg)]) {
                    state_.filter_bosses = 1;
                }
                SavePrefs();
            }
            if (has_host_) PublishAll(last_host_);
            return true;
        }
        if (std::strcmp(action, "toggle_filter") == 0) {
            switch (arg) {
                case 0: state_.filter_shrines = !state_.filter_shrines; break;
                case 1: state_.filter_towers  = !state_.filter_towers;  break;
                case 2: state_.filter_tears   = !state_.filter_tears;   break;
                case 3: state_.filter_places  = !state_.filter_places;  break;
                case 4: state_.filter_koroks  = (state_.filter_koroks + 1) % 4; break;
                case 5: state_.filter_bosses  = !state_.filter_bosses;  break;
                case 6: state_.filter_todo    = !state_.filter_todo;    break;
                default: break;
            }
            SavePrefs();
            if (has_host_) PublishAll(last_host_);
            return true;
        }
        if (std::strcmp(action, "toggle_todo_filter") == 0) {
            state_.filter_todo = !state_.filter_todo;
            SavePrefs();
            if (has_host_) PublishAll(last_host_);
            return true;
        }
        if (std::strcmp(action, "sage_wait") == 0) {
            return true;
        }
        if (std::strcmp(action, "toggle_sage") == 0) {
            if (has_host_) {
                ToggleSageSummon(last_host_, static_cast<int>(arg));
                PublishAll(last_host_);
            }
            return true;
        }
        if (std::strncmp(action, "toggle_sage_", 12) == 0) {
            const int sidx = std::atoi(action + 12);
            if (has_host_) {
                ToggleSageSummon(last_host_, sidx);
                PublishAll(last_host_);
            }
            return true;
        }
        if (std::strcmp(action, "toggle_battery") == 0) {
            state_.battery_manual_override = false;
            if (has_host_) {
                ReadLiveGameMemory(last_host_);
                PublishAll(last_host_);
            }
            return true;
        }
        if (std::strcmp(action, "radar_prev") == 0) {
            state_.radar_mode = (state_.radar_mode + 8) % 9;
            if (has_host_) PublishAll(last_host_);
            return true;
        }
        if (std::strcmp(action, "radar_next") == 0) {
            state_.radar_mode = (state_.radar_mode + 1) % 9;
            if (has_host_) PublishAll(last_host_);
            return true;
        }
        if (std::strcmp(action, "radar_sensor_prev") == 0) {
            ApplyPurahPreset(state_.purah_preset_idx - 1);
            if (has_host_) PublishAll(last_host_);
            return true;
        }
        if (std::strcmp(action, "radar_sensor_next") == 0) {
            ApplyPurahPreset(state_.purah_preset_idx + 1);
            if (has_host_) PublishAll(last_host_);
            return true;
        }
        if (std::strcmp(action, "radar_focus_map") == 0) {
            if (state_.radar_has_target) {
                state_.map_layer = state_.radar_target_layer;
                state_.manual_layer = true;
            }
            if (has_host_) PublishAll(last_host_);
            return true;
        }
        if (std::strcmp(action, "map_marker") == 0) {
            if (arg >= 0 && static_cast<size_t>(arg) < state_.visible_pois.size()) {
                state_.selected_marker_idx = arg;
                auto& sp = state_.visible_pois[static_cast<size_t>(arg)];
                // Live re-verify unlock status directly from DataStore on marker tap so can_warp is never stale!
                if (has_host_ && (sp.kind == totk_data::KIND_SHRINE || sp.kind == totk_data::KIND_LIGHTROOT ||
                                  sp.kind == totk_data::KIND_TOWER || sp.kind == totk_data::KIND_DUNGEON)) {
                    const u64 ds = totk_mem::FindDataStore(last_host_, state_.cached_mgr_addr);
                    if (ds >= 0x100000) {
                        for (size_t i = 0; i < totk_data::kMarkerCount; ++i) {
                            const auto& m = totk_data::kMarkers[i];
                            if (m.kind == sp.kind && std::abs(m.x - sp.x) < 1.5f && std::abs(m.z - sp.z) < 1.5f && m.id && m.id[0]) {
                                if (const auto* wf = totk_data::FindWarpFlag(totk_mem::MurmurHash3_32(m.id))) {
                                    u32 u43 = 0, u378 = 0;
                                    bool live_unl = sp.can_warp;
                                    if (wf->flag_type == 1) {
                                        live_unl = totk_mem::IsShrineUnlocked(last_host_, ds, wf, &u43, &u378);
                                        TOTK_LOG("[TOTK_SHRINE_SEL] id=%s name=%s can_warp=%d st43=0x%08x st378=0x%08x",
                                                 m.id, sp.name.c_str(), live_unl ? 1 : 0, u43, u378);
                                    } else if (wf->flag_type == 2) {
                                        s32 v = 0;
                                        if (totk_mem::ReadEnum(last_host_, ds, wf->gd_hash, v)) {
                                            live_unl = (static_cast<u32>(v) == 0x1818ec02U);
                                        }
                                    } else if (wf->flag_type == 3 || wf->flag_type == 4) {
                                        bool b = false;
                                        if (totk_mem::ReadBool(last_host_, ds, wf->gd_hash, b)) live_unl = b;
                                    }
                                    sp.can_warp = live_unl;
                                    if (i < state_.marker_unlocked.size()) state_.marker_unlocked[i] = live_unl ? 1 : 0;
                                }
                                break;
                            }
                        }
                    }
                }
                const double dx = sp.x - state_.pos_x;
                const double dz = sp.z - state_.pos_z;
                const double dist = std::sqrt(dx * dx + dz * dz);
                char tbuf[96];
                if (sp.can_warp) {
                    std::snprintf(tbuf, sizeof(tbuf), "%s: %s (%.0f m)", Tr("CIBLE", "TARGET", "ZIEL", "OBJETIVO", "BERSAGLIO", "DOEL"), sp.name.c_str(), dist);
                    state_.teleport_status_text = tbuf;
                } else {
                    state_.teleport_status_text = Tr("POINT NON DÉBLOQUÉ", "POINT NOT UNLOCKED", "PUNKT GESPERRT", "PUNTO BLOQUEADO", "PUNTO BLOCCATO", "PUNT VERGRENDELD");
                }
            }
            if (has_host_) PublishAll(last_host_);
            return true;
        }
        if (std::strcmp(action, "map_teleport") == 0) {
            if (state_.selected_marker_idx >= 0 && static_cast<size_t>(state_.selected_marker_idx) < state_.visible_pois.size()) {
                const auto& sp = state_.visible_pois[static_cast<size_t>(state_.selected_marker_idx)];
                if (!sp.can_warp) {
                    state_.teleport_status_text = Tr("POINT NON DÉBLOQUÉ", "POINT NOT UNLOCKED", "PUNKT GESPERRT", "PUNTO BLOQUEADO", "PUNTO BLOCCATO", "PUNT VERGRENDELD");
                    if (has_host_) PublishAll(last_host_);
                    return true;
                }
                const double dx = sp.x - state_.pos_x;
                const double dz = sp.z - state_.pos_z;
                const double dist = std::sqrt(dx * dx + dz * dz);
                (void)dist;
                const std::array<float, 3> target_xyz = {static_cast<float>(sp.x), static_cast<float>(sp.y + 3.0f), static_cast<float>(sp.z)};
                const std::array<float, 3> old_xyz = {static_cast<float>(state_.pos_x), static_cast<float>(state_.pos_y), static_cast<float>(state_.pos_z)};
                const bool is_depths = (sp.kind == totk_data::KIND_LIGHTROOT || sp.y < -100.0f);

                bool native_ok = false;
                if (has_host_ && last_host_.write_memory) {
                    native_ok = totk_mem::TriggerNativeWarpEvent(last_host_, old_xyz, target_xyz, is_depths);
                }

                char tbuf[96];
                std::snprintf(tbuf, sizeof(tbuf), "%s: %s", Tr("TÉLÉPORTATION", "WARPING", "TELEPORT", "TELETRANSP.", "TELETRASP.", "TELEPORTEREN"), sp.name.c_str());
                state_.teleport_status_text = tbuf;
                state_.teleport_origin_xyz = old_xyz;
                state_.teleport_target_xyz = target_xyz;
                state_.teleport_hold_ticks = 0;

                state_.warp_seq_step = 0;
                state_.warp_seq_tick = 0;

                TOTK_LOG("[TOTK_ACTION] map_teleport to %s (%.1f, %.1f, %.1f) ok=%d", sp.name.c_str(), target_xyz[0], target_xyz[1], target_xyz[2], native_ok ? 1 : 0);
                if (has_host_) {
                    PublishAll(last_host_);
                }
            }
            return true;
        }
        if (std::strcmp(action, "set_ability") == 0) {
            const s64 next_ability = std::clamp<s64>(arg, 0, 5);
            if (!state_.IsAbilityUnlocked(static_cast<int>(next_ability))) {
                return true;
            }
            if (next_ability == state_.active_ability) {
                // 2nd tap on already-selected ability launches it in-game via L button pulse
                state_.ability_launch_ticks = 3;
                TOTK_LOG("[TOTK_ACTION] launch_ability idx=%lld", static_cast<long long>(next_ability));
            } else {
                state_.active_ability = next_ability;
                if (has_host_ && last_host_.write_memory) {
                    const s32 ability_val = totk_mem::kAbilityValues[static_cast<size_t>(state_.active_ability)];
                    if (state_.ability_val_addr >= 0x100000) {
                        WriteGuest(last_host_, state_.ability_val_addr, ability_val);
                    }
                    const u64 ds = totk_mem::FindDataStore(last_host_, state_.cached_mgr_addr);
                    if (ds) {
                        totk_mem::WriteEnum(last_host_, ds, totk_mem::kHashAbility, ability_val);
                    }
                }
            }
            if (has_host_) PublishAll(last_host_);
            return true;
        }
        if (std::strcmp(action, "inv_tab") == 0) {
            const int target_tab = static_cast<int>(std::clamp<s64>(arg, 0, 7));
            if (!state_.IsInvTabUnlocked(target_tab)) {
                return true;
            }
            state_.inv_tab = target_tab;
            state_.inv_scroll = 0;
            state_.inv_page = 0;
            state_.inv_selected = 0;
            state_.fuse_menu_open = false;
            state_.armor_sets_open = false;
            state_.recipes_open = false;
            if (has_host_) PublishAll(last_host_);
            return true;
        }
        if (std::strcmp(action, "inv_tab_prev") == 0 || std::strcmp(action, "inv_tab_next") == 0) {
            const s64 dir = (std::strcmp(action, "inv_tab_next") == 0) ? 1 : 7;
            s64 cur = std::clamp<s64>(state_.inv_tab, 0, 7);
            for (int step = 0; step < 8; ++step) {
                cur = (cur + dir) % 8;
                if (state_.IsInvTabUnlocked(static_cast<int>(cur))) {
                    state_.inv_tab = cur;
                    break;
                }
            }
            state_.inv_scroll = 0;
            state_.inv_page = 0;
            state_.inv_selected = 0;
            state_.fuse_menu_open = false;
            state_.armor_sets_open = false;
            state_.recipes_open = false;
            if (has_host_) PublishAll(last_host_);
            return true;
        }
        if (std::strcmp(action, "inv_weapon_filter") == 0) {
            state_.weapon_filter = std::clamp<s64>(arg, 0, 3);
            state_.inv_selected = 0;
            if (has_host_) PublishAll(last_host_);
            return true;
        }
        if (std::strcmp(action, "inv_gear_sort") == 0) {
            state_.gear_sort = std::clamp<s64>(arg, 0, 2);
            state_.inv_selected = 0;
            if (has_host_) PublishAll(last_host_);
            return true;
        }
        if (std::strcmp(action, "inv_mat_filter") == 0) {
            state_.mat_filter = std::clamp<s64>(arg, 0, 5);
            state_.inv_selected = 0;
            if (has_host_) PublishAll(last_host_);
            return true;
        }
        if (std::strcmp(action, "inv_food_filter") == 0) {
            state_.food_filter = std::clamp<s64>(arg, 0, 5);
            state_.inv_selected = 0;
            if (has_host_) PublishAll(last_host_);
            return true;
        }
        if (std::strcmp(action, "inv_zonai_filter") == 0) {
            state_.zonai_filter = std::clamp<s64>(arg, 0, 4);
            state_.inv_selected = 0;
            if (has_host_) PublishAll(last_host_);
            return true;
        }
        if (std::strcmp(action, "inv_toggle_mat_fav") == 0) {
            const int tab = static_cast<int>(std::clamp<s64>(state_.inv_tab, 0, 6));
            if (tab == 4 || tab == 6) {
                const auto fidx = state_.GetFilteredInvIndices(tab);
                if (!fidx.empty()) {
                    const size_t sel = static_cast<size_t>(std::clamp<s64>(state_.inv_selected, 0, static_cast<s64>(fidx.size() - 1)));
                    const auto& it = state_.pouch[tab][fidx[sel]];
                    auto pos = std::find(state_.fav_materials.begin(), state_.fav_materials.end(), it.actor);
                    if (pos != state_.fav_materials.end()) {
                        state_.fav_materials.erase(pos);
                        state_.inv_feedback_text = "Retiré des favoris.";
                        state_.inv_feedback_ticks = 90;
                    } else if (state_.fav_materials.size() < 40) {
                        state_.fav_materials.push_back(it.actor);
                        state_.inv_feedback_text = "Ajouté aux favoris !";
                        state_.inv_feedback_ticks = 90;
                    } else {
                        state_.inv_feedback_text = "Favoris pleins (40/40 max) !";
                        state_.inv_feedback_ticks = 90;
                    }
                    SavePrefs();
                }
            } else if (tab == 5) {
                const auto fidx = state_.GetFilteredInvIndices(5);
                if (!fidx.empty()) {
                    const size_t sel = static_cast<size_t>(std::clamp<s64>(state_.inv_selected, 0, static_cast<s64>(fidx.size() - 1)));
                    const auto& it = state_.pouch[5][fidx[sel]];
                    auto pos = std::find(state_.fav_dishes.begin(), state_.fav_dishes.end(), it.actor);
                    if (pos != state_.fav_dishes.end()) {
                        state_.fav_dishes.erase(pos);
                        state_.inv_feedback_text = "Plat retiré des favoris.";
                        state_.inv_feedback_ticks = 90;
                    } else if (state_.fav_dishes.size() < 20) {
                        state_.fav_dishes.push_back(it.actor);
                        state_.inv_feedback_text = "Plat ajouté aux favoris !";
                        state_.inv_feedback_ticks = 90;
                    } else {
                        state_.inv_feedback_text = "Favoris plats pleins (20/20 max) !";
                        state_.inv_feedback_ticks = 90;
                    }
                    SavePrefs();
                }
            }
            if (has_host_) PublishAll(last_host_);
            return true;
        }
        if (std::strcmp(action, "inv_arrow_shortcut") == 0) {
            if (has_host_) {
                ArrowFuseShortcut(last_host_);
                PublishAll(last_host_);
            }
            return true;
        }
        if (std::strcmp(action, "inv_hold_mat") == 0) {
            if (has_host_) {
                HoldSelectedMaterial(last_host_);
                PublishAll(last_host_);
            }
            return true;
        }
        if (std::strcmp(action, "inv_put_away") == 0) {
            if (has_host_) {
                PutAwayHeldItems(last_host_);
                PublishAll(last_host_);
            }
            return true;
        }
        if (std::strcmp(action, "inv_extract_zonai") == 0) {
            if (has_host_) {
                ExtractSelectedZonai(last_host_);
                PublishAll(last_host_);
            }
            return true;
        }
        if (std::strcmp(action, "inv_track_mat") == 0) {
            if (has_host_) {
                TrackSelectedMaterialSensor(last_host_);
                PublishAll(last_host_);
            }
            return true;
        }
        if (std::strcmp(action, "inv_hold_recipe") == 0) {
            if (has_host_) {
                HoldSelectedRecipeIngredients(last_host_);
                PublishAll(last_host_);
            }
            return true;
        }
        if (std::strcmp(action, "inv_toggle_armor_bio") == 0) {
            state_.armor_bio_mode = !state_.armor_bio_mode;
            if (has_host_) PublishAll(last_host_);
            return true;
        }
        if (std::strncmp(action, "inv_armor_track_", 16) == 0) {
            const int midx = std::atoi(action + 16);
            if (state_.inv_tab == 3 && midx >= 0 && midx < 3) {
                const auto fidx = state_.GetFilteredInvIndices(3);
                if (!fidx.empty()) {
                    const size_t vsel = static_cast<size_t>(std::clamp<s64>(state_.inv_selected, 0, static_cast<s64>(fidx.size() - 1)));
                    const auto& it = state_.pouch[3][fidx[vsel]];
                    if (const auto* upg = totk_extra::FindArmorUpgrade(it.actor.c_str())) {
                        const auto& mr = upg->mats[midx];
                        if (mr.qty > 0 && mr.actor[0]) {
                            const auto* minfo = FindItemInfo(mr.actor);
                            const std::string mname = LocalizedItemName(mr.actor, minfo);
                            ApplyPurahSensorDirect(kValSensorActor, mr.actor, mname.c_str());
                            state_.inv_feedback_text = std::string(Tr("Capteur Pru'ha -> ", "Purah Sensor -> ", "Purah-Sensor -> ",
                                                                      "Sensor Prunia -> ", "Sensore Pruna -> ", "Purah-sensor -> ")) + mname;
                            state_.inv_feedback_ticks = 90;
                        }
                    }
                }
            }
            if (has_host_) PublishAll(last_host_);
            return true;
        }
        if (std::strcmp(action, "inv_custom_rec_toggle") == 0) {
            state_.custom_rec_builder_open = !state_.custom_rec_builder_open;
            if (state_.custom_rec_builder_open) {
                state_.custom_rec_slot = 0;
            }
            if (has_host_) PublishAll(last_host_);
            return true;
        }
        if (std::strcmp(action, "inv_recipe_toggle_fav") == 0) {
            if (state_.custom_rec_builder_open) {
                std::vector<std::string> actors;
                for (const auto& a : state_.custom_rec_draft) {
                    if (!a.empty()) actors.push_back(a);
                }
                if (actors.empty()) {
                    state_.inv_feedback_text = "Ajoutez au moins 1 ingrédient !";
                } else if (state_.custom_recipes.size() >= 12) {
                    state_.inv_feedback_text = "Max 12 recettes personnalisées.";
                } else {
                    TotkState::CustomRecipe cr;
                    const auto* info0 = FindItemInfo(actors[0].c_str());
                    cr.name = GetFriendlyActorNameFr(actors[0], info0);
                    if (actors.size() > 1) {
                        char nb[32];
                        std::snprintf(nb, sizeof(nb), " (+%zu)", actors.size() - 1);
                        cr.name += nb;
                    }
                    cr.actors = std::move(actors);
                    state_.custom_recipes.push_back(std::move(cr));
                    state_.custom_rec_selected = static_cast<s64>(state_.custom_recipes.size() - 1);
                    state_.custom_rec_builder_open = false;
                    state_.custom_rec_draft.fill("");
                    state_.inv_feedback_text = "Recette personnalisée enregistrée !";
                    SavePrefs();
                }
                state_.inv_feedback_ticks = 90;
                if (has_host_) PublishAll(last_host_);
                return true;
            }
            if (state_.custom_rec_selected >= 0 &&
                static_cast<size_t>(state_.custom_rec_selected) < state_.custom_recipes.size()) {
                state_.custom_recipes.erase(state_.custom_recipes.begin() + state_.custom_rec_selected);
                state_.custom_rec_selected = -1;
                state_.inv_feedback_text = "Recette personnalisée supprimée.";
                state_.inv_feedback_ticks = 90;
                SavePrefs();
                if (has_host_) PublishAll(last_host_);
                return true;
            }
            const auto& cat = totk_recipes::recipe_catalog();
            if (state_.recipes_state.selected_idx < cat.size()) {
                const auto& sel_r = cat[state_.recipes_state.selected_idx];
                const char* rkey = sel_r.result;
                const std::string rlabel = LocalizedItemName(sel_r.result, FindItemInfo(sel_r.result));
                auto it_fav = std::find(state_.fav_recipes.begin(), state_.fav_recipes.end(), std::string(rkey));
                if (it_fav != state_.fav_recipes.end()) {
                    state_.fav_recipes.erase(it_fav);
                    state_.inv_feedback_text = std::string("Retiré des favoris : ") + rlabel;
                } else if (state_.fav_recipes.size() < 20) {
                    state_.fav_recipes.push_back(rkey);
                    state_.inv_feedback_text = std::string("Épinglé aux favoris : ") + rlabel;
                } else {
                    state_.inv_feedback_text = "Max 20 recettes épinglées (désépinglez-en une)";
                }
                state_.inv_feedback_ticks = 90;
                SavePrefs();
            }
            if (has_host_) PublishAll(last_host_);
            return true;
        }
        if (std::strcmp(action, "inv_recipe_sel") == 0) {
            if (state_.custom_rec_builder_open) {
                const size_t mi = static_cast<size_t>(std::max<s64>(0, arg));
                if (mi < state_.pouch[4].size()) {
                    const int s = std::clamp(state_.custom_rec_slot, 0, 4);
                    state_.custom_rec_draft[static_cast<size_t>(s)] = state_.pouch[4][mi].actor;
                    int next_s = (s + 1) % 5;
                    for (int k = 0; k < 5; ++k) {
                        const int cand = (s + 1 + k) % 5;
                        if (state_.custom_rec_draft[static_cast<size_t>(cand)].empty()) {
                            next_s = cand;
                            break;
                        }
                    }
                    state_.custom_rec_slot = next_s;
                }
                if (has_host_) PublishAll(last_host_);
                return true;
            }
            const size_t vi = static_cast<size_t>(std::max<s64>(0, arg));
            const size_t n_cust = state_.custom_recipes.size();
            if (vi < n_cust) {
                state_.custom_rec_selected = static_cast<s64>(vi);
            } else {
                state_.custom_rec_selected = -1;
                const auto stock = totk_recipes::build_stock(state_.pouch[4]);
                const auto vis = BuildVisibleRecipes(stock);
                const size_t rvi = vi - n_cust;
                if (rvi < vis.size()) {
                    state_.recipes_state.select_recipe(vis[rvi], stock);
                }
            }
            if (has_host_) PublishAll(last_host_);
            return true;
        }
        if (std::strcmp(action, "inv_recipe_filter") == 0) {
            state_.recipes_state.kind_filter = std::clamp<int>(static_cast<int>(arg), 0, 3);
            state_.recipes_state.page = 0;
            if (has_host_) PublishAll(last_host_);
            return true;
        }
        if (std::strcmp(action, "inv_recipe_eff_next") == 0) {
            state_.recipes_state.eff_filter = (state_.recipes_state.eff_filter + 1) % 7;
            state_.recipes_state.page = 0;
            if (has_host_) PublishAll(last_host_);
            return true;
        }
        if (std::strcmp(action, "inv_recipe_page") == 0) {
            const auto stock = totk_recipes::build_stock(state_.pouch[4]);
            const auto vis = BuildVisibleRecipes(stock);
            const int total_pages = std::max(1, static_cast<int>((vis.size() + 5) / 6));
            state_.recipes_state.page = std::clamp(state_.recipes_state.page + static_cast<int>(arg), 0, total_pages - 1);
            if (has_host_) PublishAll(last_host_);
            return true;
        }
        if (std::strcmp(action, "inv_recipe_alt") == 0) {
            if (arg >= 0 && arg < 5) {
                if (state_.custom_rec_builder_open) {
                    const size_t s = static_cast<size_t>(arg);
                    if (state_.custom_rec_slot == static_cast<int>(s) && !state_.custom_rec_draft[s].empty()) {
                        state_.custom_rec_draft[s].clear();
                    } else {
                        state_.custom_rec_slot = static_cast<int>(s);
                    }
                } else {
                    const auto stock = totk_recipes::build_stock(state_.pouch[4]);
                    state_.recipes_state.cycle_slot_alternative(static_cast<size_t>(arg), stock);
                }
            }
            if (has_host_) PublishAll(last_host_);
            return true;
        }
        if (std::strcmp(action, "inv_recipes_close") == 0) {
            state_.recipes_open = false;
            if (has_host_) PublishAll(last_host_);
            return true;
        }
        if (std::strncmp(action, "inv_cook_recipe_", 16) == 0) {
            const int ridx = std::atoi(action + 16);
            if (has_host_) {
                CookPresetRecipe(last_host_, ridx);
                PublishAll(last_host_);
            }
            return true;
        }
        if (std::strcmp(action, "inv_armor_sets_open") == 0) {
            state_.armor_sets_open = !state_.armor_sets_open;
            state_.set_save_mode = false;
            if (has_host_) PublishAll(last_host_);
            return true;
        }
        if (std::strcmp(action, "inv_armor_sets_close") == 0) {
            state_.armor_sets_open = false;
            state_.set_save_mode = false;
            if (has_host_) PublishAll(last_host_);
            return true;
        }
        if (std::strcmp(action, "inv_toggle_set_save_mode") == 0) {
            state_.set_save_mode = !state_.set_save_mode;
            if (has_host_) PublishAll(last_host_);
            return true;
        }
        if (std::strcmp(action, "inv_reset_set_overrides") == 0) {
            for (auto& ov : state_.preset_overrides) {
                ov = {"", "", ""};
            }
            state_.set_save_mode = false;
            SavePrefs();
            state_.inv_feedback_text = "Sets réinitialisés en détection 3/3 automatique !";
            state_.inv_feedback_ticks = 100;
            if (has_host_) PublishAll(last_host_);
            return true;
        }
        if (std::strcmp(action, "inv_save_custom_set") == 0) {
            SaveCustomArmorSet(static_cast<int>(arg));
            if (has_host_) PublishAll(last_host_);
            return true;
        }
        if (std::strcmp(action, "inv_load_custom_set") == 0) {
            if (has_host_) {
                EquipCustomArmorSet(last_host_, static_cast<int>(arg));
                state_.armor_sets_open = false;
                PublishAll(last_host_);
            }
            return true;
        }
        if (std::strcmp(action, "inv_page_delta") == 0 || std::strcmp(action, "inv_scroll_delta") == 0) {
            const int tab = static_cast<int>(std::clamp<s64>(state_.inv_tab, 0, 6));
            const size_t total_items = state_.pouch[tab].size();
            if (total_items > 0) {
                const s64 max_idx = static_cast<s64>(total_items - 1);
                const s64 jump = (arg > 0) ? 8 : ((arg < 0) ? -8 : 0);
                state_.inv_selected = std::clamp<s64>(state_.inv_selected + jump, 0, max_idx);
            }
            state_.inv_page = state_.inv_selected / 8;
            if (has_host_) PublishAll(last_host_);
            return true;
        }
        if (std::strcmp(action, "inv_equip_selected") == 0) {
            const int tab = static_cast<int>(std::clamp<s64>(state_.inv_tab, 0, 6));
            const auto fidx = state_.GetFilteredInvIndices(tab);
            if (!fidx.empty()) {
                const size_t vis_sel = static_cast<size_t>(std::clamp<s64>(state_.inv_selected, 0,
                    static_cast<s64>(fidx.size() - 1)));
                if (has_host_) {
                    EquipPouchItem(last_host_, tab, fidx[vis_sel]);
                    PublishAll(last_host_);
                }
            }
            return true;
        }
        if (std::strcmp(action, "inv_armor_set") == 0) {
            if (has_host_) {
                EquipArmorSetByKind(last_host_, static_cast<int>(arg));
                PublishAll(last_host_);
            }
            return true;
        }
        if (std::strcmp(action, "inv_armor_sort") == 0) {
            state_.armor_sort = std::clamp<s64>(arg, 0, 2);
            state_.inv_selected = 0;
            if (has_host_) PublishAll(last_host_);
            return true;
        }
        if (std::strcmp(action, "inv_eat_selected") == 0) {
            if (has_host_) {
                EatSelectedFood(last_host_);
                PublishAll(last_host_);
            }
            return true;
        }
        if (std::strcmp(action, "inv_open_fuse_menu") == 0) {
            const int tab = static_cast<int>(std::clamp<s64>(state_.inv_tab, 0, 6));
            if (tab == 4 || tab == 6) {
                state_.fuse_menu_open = !state_.fuse_menu_open;
                state_.recipes_open = false;
            }
            if (has_host_) PublishAll(last_host_);
            return true;
        }
        if (std::strcmp(action, "inv_close_fuse_menu") == 0) {
            state_.fuse_menu_open = false;
            if (has_host_) PublishAll(last_host_);
            return true;
        }
        if (std::strcmp(action, "inv_fuse_target") == 0) {
            if (has_host_ && arg >= 0) {
                FuseToMenuTarget(last_host_, static_cast<size_t>(arg));
                PublishAll(last_host_);
            }
            return true;
        }
        if (std::strncmp(action, "inv_fuse_target_", 16) == 0) {
            const s64 tidx = std::atoll(action + 16);
            if (has_host_ && tidx >= 0) {
                FuseToMenuTarget(last_host_, static_cast<size_t>(tidx));
                PublishAll(last_host_);
            }
            return true;
        }
        if (std::strcmp(action, "inv_fuse_weapon") == 0 || std::strcmp(action, "inv_fuse_shield") == 0) {
            const int tab = static_cast<int>(std::clamp<s64>(state_.inv_tab, 0, 6));
            if (!state_.pouch[tab].empty() && has_host_) {
                const size_t sel = static_cast<size_t>(std::clamp<s64>(state_.inv_selected, 0,
                    static_cast<s64>(state_.pouch[tab].size() - 1)));
                const int target_tab = (std::strcmp(action, "inv_fuse_weapon") == 0) ? 0 : 2;
                FuseToEquipped(last_host_, target_tab, sel);
                PublishAll(last_host_);
            }
            return true;
        }
        if (std::strcmp(action, "inv_toggle_recipes") == 0) {
            state_.recipes_open = !state_.recipes_open;
            if (has_host_) PublishAll(last_host_);
            return true;
        }
        if (std::strcmp(action, "inv_cook_recipe") == 0) {
            if (has_host_) {
                CookPresetRecipe(last_host_, static_cast<int>(arg));
                PublishAll(last_host_);
            }
            return true;
        }
        if (std::strcmp(action, "inv_equip") == 0) {
            const int tab = static_cast<int>(std::clamp<s64>(state_.inv_tab, 0, 6));
            const auto fidx = state_.GetFilteredInvIndices(tab);
            if (!fidx.empty()) {
                const size_t vis_idx = (arg >= 0 && static_cast<size_t>(arg) < fidx.size())
                    ? static_cast<size_t>(arg)
                    : static_cast<size_t>(std::clamp<s64>(state_.inv_selected, 0, static_cast<s64>(fidx.size() - 1)));
                state_.inv_selected = static_cast<s64>(vis_idx);
                if (has_host_) {
                    EquipPouchItem(last_host_, tab, fidx[vis_idx]);
                    PublishAll(last_host_);
                }
            }
            return true;
        }
        if (std::strncmp(action, "inv_equip_", 10) == 0) {
            const s64 target_idx = std::atoll(action + 10);
            const int tab = static_cast<int>(std::clamp<s64>(state_.inv_tab, 0, 6));
            if (target_idx >= 0 && static_cast<size_t>(target_idx) < state_.pouch[tab].size()) {
                state_.inv_selected = target_idx;
                if (has_host_) {
                    EquipPouchItem(last_host_, tab, static_cast<size_t>(target_idx));
                    PublishAll(last_host_);
                }
            }
            return true;
        }
        if (std::strcmp(action, "inv_select") == 0) {
            const int tab = static_cast<int>(std::clamp<s64>(state_.inv_tab, 0, 7));
            const auto fidx = state_.GetFilteredInvIndices(tab);
            if (arg >= 0 && static_cast<size_t>(arg) < fidx.size()) {
                state_.inv_selected = arg;
            }
            if (has_host_) PublishAll(last_host_);
            return true;
        }
        if (std::strncmp(action, "inv_sel_", 8) == 0) {
            const s64 target_idx = std::atoll(action + 8);
            const int tab = static_cast<int>(std::clamp<s64>(state_.inv_tab, 0, 7));
            const size_t total_items = state_.pouch[tab].size();
            if (target_idx >= 0 && static_cast<size_t>(target_idx) < total_items) {
                state_.inv_selected = target_idx;
            }
            if (has_host_) PublishAll(last_host_);
            return true;
        }
        if (std::strcmp(action, "quest_tab") == 0) {
            state_.quest_tab = std::clamp<s64>(arg, 0, 3);
            state_.quest_scroll = 0;
            state_.quest_page = 0;
            state_.quest_selected = 0;
            if (has_host_) PublishAll(last_host_);
            return true;
        }
        if (std::strcmp(action, "quest_tab_prev") == 0 || std::strcmp(action, "quest_tab_next") == 0) {
            const s64 dir = (std::strcmp(action, "quest_tab_next") == 0) ? 1 : 3;
            state_.quest_tab = (std::clamp<s64>(state_.quest_tab, 0, 3) + dir) % 4;
            state_.quest_scroll = 0;
            state_.quest_page = 0;
            state_.quest_selected = 0;
            if (has_host_) PublishAll(last_host_);
            return true;
        }
        if (std::strcmp(action, "quest_status_filter") == 0) {
            state_.quest_status_filter = std::clamp<s64>(arg, 0, 3);
            state_.quest_scroll = 0;
            state_.quest_page = 0;
            state_.quest_selected = 0;
            if (has_host_) PublishAll(last_host_);
            return true;
        }
        if (std::strncmp(action, "quest_sfilter_", 14) == 0) {
            state_.quest_status_filter = std::clamp<s64>(std::atoll(action + 14), 0, 3);
            state_.quest_scroll = 0;
            state_.quest_page = 0;
            state_.quest_selected = 0;
            if (has_host_) PublishAll(last_host_);
            return true;
        }
        if (std::strcmp(action, "quest_page_delta") == 0 || std::strcmp(action, "quest_scroll_delta") == 0) {
            const s64 jump = (arg > 0) ? 5 : ((arg < 0) ? -5 : 0);
            state_.quest_selected = std::clamp<s64>(state_.quest_selected + jump, 0, 79);
            state_.quest_scroll = state_.quest_selected;
            state_.quest_page = state_.quest_selected / 5;
            if (has_host_) PublishAll(last_host_);
            return true;
        }
        if (std::strcmp(action, "quest_select") == 0) {
            if (arg >= 0) {
                state_.quest_selected = arg;
            }
            if (has_host_) PublishAll(last_host_);
            return true;
        }
        if (std::strncmp(action, "quest_sel_", 10) == 0) {
            state_.quest_selected = std::atoll(action + 10);
            if (has_host_) PublishAll(last_host_);
            return true;
        }
        if (std::strcmp(action, "quest_show_on_map") == 0) {
            const int qcat = static_cast<int>(std::clamp<s64>(state_.quest_tab, 0, 3));
            const int qflt = static_cast<int>(std::clamp<s64>(state_.quest_status_filter, 0, 3));
            struct QItem { int prio; size_t idx; };
            std::vector<QItem> sq;
            for (size_t i = 0; i < totk_data::kQuestCount; ++i) {
                if (totk_data::kQuests[i].category != qcat) continue;
                if (!ShouldShowQuest(totk_data::kQuests[i])) continue;
                const int pr = state_.quest_cache[i].priority;
                if (qflt == 1 && pr != 0) continue;
                if (qflt == 2 && pr != 1) continue;
                if (qflt == 3 && pr != 2) continue;
                sq.push_back({pr, i});
            }
            std::stable_sort(sq.begin(), sq.end(), [](const QItem& a, const QItem& b) {
                return a.prio < b.prio;
            });
            if (!sq.empty()) {
                const size_t sidx = static_cast<size_t>(std::clamp<s64>(state_.quest_selected, 0, static_cast<s64>(sq.size() - 1)));
                const auto& q = totk_data::kQuests[sq[sidx].idx];
                if (const auto* qc = totk_quest_coords::FindQuestCoord(q.id)) {
                    state_.quest_pin_active = true;
                    state_.quest_pin_x = qc->map_x;
                    state_.quest_pin_y = qc->map_y;
                    state_.quest_pin_layer = qc->layer;
                    state_.quest_pin_name = LocalizedQuestName(q.id, q.name_fr);
                    state_.map_layer = qc->layer;
                    state_.manual_layer = true;
                    state_.map_focus_active = true;
                state_.map_focus_ticks = 0;
                    state_.map_focus_x = qc->map_x;
                    state_.map_focus_y = qc->map_y;
                    const auto& ui_q = totk_i18n::GetUiStrings(state_.ui_lang);
                    state_.quest_feedback_text = std::string(Tr("Repère placé sur la carte (", "Pin placed on map (", "Pin auf Karte gesetzt (",
                                                                "Marca puesta en mapa (", "Segno messo sulla mappa (", "Pin op kaart gezet (")) +
                        ui_q.map_layer_short[std::clamp(qc->layer, 0, 2)] + ") !";
                    state_.quest_feedback_ticks = 120;
                }
            }
            if (has_host_) PublishAll(last_host_);
            return true;
        }
        if (std::strcmp(action, "comp_cat_prev") == 0) {
            state_.comp_cat = (state_.comp_cat + 4) % 5;
            state_.comp_selected = 0;
            if (has_host_) PublishAll(last_host_);
            return true;
        }
        if (std::strcmp(action, "comp_cat_next") == 0) {
            state_.comp_cat = (state_.comp_cat + 1) % 5;
            state_.comp_selected = 0;
            if (has_host_) PublishAll(last_host_);
            return true;
        }
        if (std::strncmp(action, "comp_cat_", 9) == 0) {
            state_.comp_cat = std::clamp<s64>(std::atoll(action + 9), 0, 4);
            state_.comp_selected = 0;
            if (has_host_) PublishAll(last_host_);
            return true;
        }
        if (std::strncmp(action, "comp_filter_", 12) == 0) {
            state_.comp_filter = std::clamp<s64>(std::atoll(action + 12), 0, 2);
            state_.comp_selected = 0;
            if (has_host_) PublishAll(last_host_);
            return true;
        }
        if (std::strcmp(action, "comp_select") == 0) {
            if (arg >= 0) state_.comp_selected = arg;
            if (has_host_) PublishAll(last_host_);
            return true;
        }
        if (std::strcmp(action, "comp_track_sensor") == 0) {
            const auto cvis = BuildCompendiumIndices();
            if (static_cast<size_t>(state_.comp_selected) < cvis.size()) {
                const auto& ce = totk_extra::kCompendium[cvis[static_cast<size_t>(state_.comp_selected)]];
                ApplyPurahSensorDirect(kValSensorActor, ce.actor, LocalizedPbName(ce.actor, ce.name_fr));
            }
            if (has_host_) PublishAll(last_host_);
            return true;
        }
        if (std::strcmp(action, "heal_full") == 0) {
            state_.hearts = state_.max_hearts;
            state_.gloom_hearts = 0;
            if (has_host_) {
                const u64 ds = totk_mem::FindDataStore(last_host_, state_.cached_mgr_addr);
                const s32 full_q = static_cast<s32>(state_.max_hearts * 4);
                const std::array<float, 3> xyz = {static_cast<float>(state_.pos_x), static_cast<float>(state_.pos_y), static_cast<float>(state_.pos_z)};
                totk_mem::UpdatePlayerGameLife(last_host_, ds, xyz, full_q, -1, 0);
            }
            return true;
        }
        if (std::strcmp(action, "rupees_delta") == 0) {
            state_.rupees = std::clamp<s64>(state_.rupees + arg, 0, 999999);
            if (has_host_ && state_.rupee_val_addr) {
                const s32 new_rupees = static_cast<s32>(state_.rupees);
                WriteGuest(last_host_, state_.rupee_val_addr, new_rupees);
            }
            return true;
        }
        return false;
    }

private:
    TotkState state_{};
    EdenDsmodHostApi last_host_{};
    bool has_host_{false};
    const EdenDsmodHostExtensions* host_ext_{nullptr};
    totk_assets::Decoder decoder_;
};

void* Create(const EdenDsmodHostApi* host, const char* build_id) {
    try {
        if (!dsmod_sdk::HostAbiMatches(host) || host->title_id != TitleId) {
            return nullptr;
        }
        auto* mod = new Module{};
        mod->SetHost(*host);
        mod->SetBuildId(build_id);
        return mod;
    } catch (...) {
        return nullptr;
    }
}

void Destroy(void* p) {
    try {
        delete static_cast<Module*>(p);
    } catch (...) {
    }
}

void SampleCallback(void* p, const EdenDsmodHostApi* host) {
    static std::atomic_flag reported = ATOMIC_FLAG_INIT;
    try {
        if (p && host) {
            static_cast<Module*>(p)->Sample(*host);
            static_cast<Module*>(p)->LogBridgeDiagSample(*host);
        }
    } catch (...) {
        if (!reported.test_and_set() && host && host->log) {
            host->log(host->userdata, EDEN_DSMOD_LOG_ERROR, "TOTK DSMod sample callback failed");
        }
    }
}

void TickCallback(void*, const EdenDsmodHostApi*) {}

void ConfigureCallback(void* p, const EdenDsmodHostExtensions* ext) {
    if (p && ext && ext->version == EDEN_DSMOD_EXT_VERSION && ext->abi_hash == EDEN_DSMOD_EXT_HASH &&
        ext->struct_size >= sizeof(*ext)) {
        totk_assets::AstcDecoder astc{ext->userdata, ext->decode_astc};
        auto* mod = static_cast<Module*>(p);
        mod->SetAstcDecoder(astc);
        mod->SetExtensions(ext);
    }
}

EdenDsmodBool ActionCallback(void* p, const char* action, std::int64_t argument) {
    if (!p || !action) {
        return EDEN_DSMOD_FALSE;
    }
    return static_cast<Module*>(p)->HandleAction(action, argument) ? EDEN_DSMOD_TRUE
                                                                   : EDEN_DSMOD_FALSE;
}

EdenDsmodBool LoadImageCallback(void* p, const EdenDsmodHostApi* host, const char* key, void* receiver,
                                EdenDsmodImageSink sink) {
    if (!p) {
        return EDEN_DSMOD_FALSE;
    }
    return static_cast<Module*>(p)->LoadImage(host, key, receiver, sink);
}

EdenDsmodBool DecodeFontCallback(void* p, const uint8_t* bytes, size_t size, void* receiver,
                                 EdenDsmodFontSink sink) {
    try {
        if (p) {
            return static_cast<Module*>(p)->DecodeFont(bytes, size, receiver, sink);
        }
    } catch (...) {}
    return EDEN_DSMOD_FALSE;
}

const EdenDsmodModuleApi ModuleApi{
    EDEN_DSMOD_MODULE_ABI_VERSION,
    sizeof(EdenDsmodModuleApi),
    0,
    EDEN_DSMOD_MODULE_ABI_HASH,
    TitleId,
    "Tears of the Kingdom Companion DSMod",
    EDEN_DSMOD_CAP_EXTENSIONS | EDEN_DSMOD_CAP_WRITE_MEMORY | EDEN_DSMOD_CAP_ROMFS_READ,
    &SupportsBuild,
    &Create,
    &Destroy,
    &SampleCallback,
    &TickCallback
};

const EdenDsmodModuleExtensions ModuleExtensions{
    EDEN_DSMOD_EXT_VERSION,
    sizeof(EdenDsmodModuleExtensions),
    EDEN_DSMOD_EXT_HASH,
    &ConfigureCallback,
    &ActionCallback,
    &LoadImageCallback
};

const EdenDsmodFontExtensions FontExtensions{
    EDEN_DSMOD_FONT_EXT_VERSION,
    sizeof(EdenDsmodFontExtensions),
    EDEN_DSMOD_FONT_EXT_HASH,
    &DecodeFontCallback
};

} // namespace

DSMOD_SDK_EXPORT_MODULE(ModuleApi)
DSMOD_SDK_EXPORT_EXTENSIONS(ModuleExtensions)
DSMOD_SDK_EXPORT_FONT_EXTENSIONS(FontExtensions)
