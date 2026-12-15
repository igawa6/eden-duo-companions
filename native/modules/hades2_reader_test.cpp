// SPDX-FileCopyrightText: Copyright 2026 Sickops
// SPDX-License-Identifier: GPL-3.0-or-later

#include "hades2_lua.h"
#include "hades2_reader.h"

#include <cassert>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <string>
#include <unordered_map>
#include <vector>

namespace {

// Simulated 64-bit guest memory space mapped at kGuestBase.
constexpr std::uint64_t kGuestBase = 0x100000000ULL;
constexpr std::uint64_t kMainBase = kGuestBase;
constexpr std::uint64_t kLuaStateOffset = 0x54FDB20ULL; // update build offset
constexpr std::uint64_t kLangIdOffset = 0x4827CA0ULL;
constexpr std::uint64_t kStringPoolOffset = 0x3927900ULL;

struct MockGuest {
    std::vector<std::uint8_t> mem;
    std::uint64_t cursor = 0x6000000ULL; // heap area above 0x54FDB20

    MockGuest() : mem(0x7000000ULL, 0) {}

    std::uint64_t Alloc(std::size_t bytes) {
        bytes = (bytes + 15) & ~std::size_t(15);
        std::uint64_t addr = kGuestBase + cursor;
        cursor += bytes;
        assert(cursor < mem.size());
        return addr;
    }

    template <typename T>
    void Write(std::uint64_t guest_addr, const T& v) {
        std::size_t off = static_cast<std::size_t>(guest_addr - kGuestBase);
        assert(off + sizeof(T) <= mem.size());
        std::memcpy(mem.data() + off, &v, sizeof(T));
    }

    void WriteBytes(std::uint64_t guest_addr, const void* p, std::size_t n) {
        std::size_t off = static_cast<std::size_t>(guest_addr - kGuestBase);
        assert(off + n <= mem.size());
        std::memcpy(mem.data() + off, p, n);
    }

    std::uint64_t MakeTString(std::string_view s) {
        std::uint64_t addr = Alloc(0x18 + s.size() + 1);
        std::uint64_t len = s.size();
        Write(addr + 0x10, len);
        WriteBytes(addr + 0x18, s.data(), s.size());
        return addr;
    }

    struct TVal {
        std::uint64_t val = 0;
        std::int32_t tt = 0;
    };

    static TVal Nil() { return {0, 0}; }
    static TVal Bool(bool b) { return {b ? 1ULL : 0ULL, 1}; }
    static TVal Num(double d) {
        std::uint64_t u = 0;
        std::memcpy(&u, &d, sizeof(u));
        return {u, 3};
    }
    TVal Str(std::string_view s) { return {MakeTString(s), 0x44}; }
    static TVal Tbl(std::uint64_t t) { return {t, 0x45}; }

    std::uint64_t MakeTable(const std::vector<TVal>& arr,
                            const std::vector<std::pair<std::string_view, TVal>>& hash) {
        std::uint64_t tbl = Alloc(0x40);
        std::uint8_t lsize = 0;
        while ((1ULL << lsize) < std::max<std::size_t>(1, hash.size()))
            ++lsize;
        Write(tbl + 0x0B, lsize);

        if (!arr.empty()) {
            std::uint64_t arr_ptr = Alloc(arr.size() * 16);
            for (std::size_t i = 0; i < arr.size(); ++i) {
                Write(arr_ptr + i * 16, arr[i].val);
                Write(arr_ptr + i * 16 + 8, arr[i].tt);
            }
            Write(tbl + 0x18, arr_ptr);
            Write(tbl + 0x38, static_cast<std::int32_t>(arr.size()));
        }

        std::size_t ncount = std::size_t{1} << lsize;
        std::uint64_t node_ptr = Alloc(ncount * 0x28);
        for (std::size_t i = 0; i < hash.size(); ++i) {
            std::uint64_t n = node_ptr + i * 0x28;
            Write(n + 0x00, hash[i].second.val);
            Write(n + 0x08, hash[i].second.tt);
            Write(n + 0x10, MakeTString(hash[i].first));
            Write(n + 0x18, static_cast<std::int32_t>(0x44));
        }
        Write(tbl + 0x20, node_ptr);
        return tbl;
    }

    std::uint64_t MakeEntryTable(const std::vector<TVal>& arr,
                                 const std::vector<std::pair<TVal, TVal>>& hash) {
        std::uint64_t tbl = Alloc(0x40);
        std::uint8_t lsize = 0;
        while ((1ULL << lsize) < std::max<std::size_t>(1, hash.size()))
            ++lsize;
        Write(tbl + 0x0B, lsize);

        if (!arr.empty()) {
            std::uint64_t arr_ptr = Alloc(arr.size() * 16);
            for (std::size_t i = 0; i < arr.size(); ++i) {
                Write(arr_ptr + i * 16, arr[i].val);
                Write(arr_ptr + i * 16 + 8, arr[i].tt);
            }
            Write(tbl + 0x18, arr_ptr);
            Write(tbl + 0x38, static_cast<std::int32_t>(arr.size()));
        }

        std::size_t ncount = std::size_t{1} << lsize;
        std::uint64_t node_ptr = Alloc(ncount * 0x28);
        for (std::size_t i = 0; i < hash.size(); ++i) {
            std::uint64_t n = node_ptr + i * 0x28;
            Write(n + 0x00, hash[i].second.val);
            Write(n + 0x08, hash[i].second.tt);
            Write(n + 0x10, hash[i].first.val);
            Write(n + 0x18, hash[i].first.tt);
        }
        Write(tbl + 0x20, node_ptr);
        return tbl;
    }
};

struct HostState {
    MockGuest guest;
    std::unordered_map<std::string, std::int64_t> i64s;
    std::unordered_map<std::string, std::string> texts;
};

EdenDsmodBool MockIsMapped(void*, uint64_t, uint64_t) { return EDEN_DSMOD_TRUE; }

EdenDsmodBool MockReadMem(void* ud, uint64_t addr, void* out, size_t size) {
    auto* st = static_cast<HostState*>(ud);
    if (addr < kGuestBase)
        return EDEN_DSMOD_FALSE;
    std::size_t off = static_cast<std::size_t>(addr - kGuestBase);
    if (off + size > st->guest.mem.size())
        return EDEN_DSMOD_FALSE;
    std::memcpy(out, st->guest.mem.data() + off, size);
    return EDEN_DSMOD_TRUE;
}

void MockPubI64(void* ud, const char* name, int64_t val) {
    static_cast<HostState*>(ud)->i64s[name] = val;
}
void MockPubText(void* ud, const char* name, const char* val) {
    static_cast<HostState*>(ud)->texts[name] = val ? val : "";
}

size_t MockRomfs(void*, const char* path, uint64_t offset, void* out, size_t size) {
    static constexpr std::string_view kTraits = R"({
      lang = "fr"
      Texts = [
        { Id = "ZeusWeaponBoon" DisplayName = "Frappe Foudroyante" Description = "Votre Attaque inflige des degats supplementaires." }
        { Id = "AphroditeSpecialBoon" DisplayName = "Technique Envoutante" }
        { Id = "DaggerBlinkAoETrait" DisplayName = "Frappe Mortelle" Description = "Votre Assaut inflige +400% de degats en zone." }
        { Id = "RomanticSparkBoon" DisplayName = "Etincelle Romantique" Description = "Sprint declenche Eclair." }
        { Id = "EchoBurnBoon" DisplayName = "Echo Brulant" }
        { Id = "HestiaWeaponBoon" DisplayName = "Frappe Incandescente" }
        { Id = "ToolPickaxe" DisplayName = "Pioche" }
        { Id = "StrainDamageStatDisplay1" DisplayName = "Degats de Charge :" }
        { Id = "SpellTimeSlowTrait" DisplayName = "Phase Lunaire" }
        { Id = "SpellLaserTrait" DisplayName = "Rayon Lunaire" }
        { Id = "MetaCurrency" DisplayName = "Ossements" }
        { Id = "PlantFNightshadeSeed" DisplayName = "Graine de Morelle" }
        { Id = "PlantFNightshade" DisplayName = "Morelle" }
        { Id = "DaggerBackstabAspect" DisplayName = "Aspect de Melinoe" }
        { Id = "DaggerBlockAspect" DisplayName = "Aspect d'Artemis" }
        { Id = "StaffSelfHitAspect" DisplayName = "Aspect de Momos" Description = "Frappe {$TooltipData.ExtractData.StrikeCount} fois." }
        { Id = "FrogFamiliar" DisplayName = "Frinos" }
        { Id = "FrogHealthBonus" DisplayName = "Vitalite" Description = "Vous avez +{$TooltipData.ExtractData.HealthBonus} Vie." }
      ]
    })";
    static constexpr std::string_view kCodex = R"({
      lang = "fr"
      Texts = [
        { Id = "CodexData_Zeus_01" DisplayName = "Roi de l'Olympe." }
        { Id = "CodexData_Melinoe_01" DisplayName = "Princesse des Enfers." }
      ]
    })";
    static constexpr std::string_view kHelp = R"({
      lang = "fr"
      Texts = [
        { Id = "QuestDarkSorceries" DisplayName = "Cadeaux de la Lune" Description = "Recevez chacun des Sorts de Selene." }
      ]
    })";
    std::string_view src;
    if (std::string_view(path).find("TraitText.fr.sjson") != std::string_view::npos)
        src = kTraits;
    else if (std::string_view(path).find("CodexText.fr.sjson") != std::string_view::npos)
        src = kCodex;
    else if (std::string_view(path).find("HelpText.fr.sjson") != std::string_view::npos)
        src = kHelp;
    else
        return 0;
    if (offset >= src.size())
        return 0;
    size_t n = std::min(size, src.size() - static_cast<size_t>(offset));
    std::memcpy(out, src.data() + offset, n);
    return n;
}

} // namespace

int main() {
    HostState st;
    auto& g = st.guest;

    // Build Traits (including an Arcana MetaUpgrade trait that must be excluded from boons)
    auto zeus_stat_lines = g.MakeTable({g.Str("StrainDamageStatDisplay1")}, {});
    auto zeus_ev0 = g.MakeTable({}, {{"Key", g.Str("ReportedMultiplier")},
                                     {"ExtractAs", g.Str("Damage")},
                                     {"Format", g.Str("MultiplyByBase")}});
    auto zeus_evs = g.MakeTable({MockGuest::Tbl(zeus_ev0)}, {});
    auto zeus_ed = g.MakeTable({}, {{"Damage", MockGuest::Num(120.0)}});
    auto t_zeus = g.MakeTable({}, {{"Name", g.Str("ZeusWeaponBoon")},
                                   {"Rarity", g.Str("Rare")},
                                   {"Icon", g.Str("Boon_Zeus_27")},
                                   {"StackNum", MockGuest::Num(2.0)},
                                   {"ReportedMultiplier", MockGuest::Num(1.2)},
                                   {"StatLines", MockGuest::Tbl(zeus_stat_lines)},
                                   {"ExtractValues", MockGuest::Tbl(zeus_evs)},
                                   {"ExtractData", MockGuest::Tbl(zeus_ed)}});
    auto t_aphro = g.MakeTable({}, {{"Name", g.Str("AphroditeSpecialBoon")},
                                    {"Rarity", g.Str("Epic")},
                                    {"StackNum", MockGuest::Num(1.0)}});
    auto t_hammer = g.MakeTable({}, {{"Name", g.Str("DaggerBlinkAoETrait")},
                                     {"Icon", g.Str("Hammer_Daggers_29")},
                                     {"Frame", g.Str("Hammer")},
                                     {"IsHammerTrait", MockGuest::Bool(true)}});
    auto t_arcana = g.MakeTable({}, {{"Name", g.Str("ChannelSlowMetaUpgrade")},
                                     {"Rarity", g.Str("Rare")},
                                     {"Icon", g.Str("Membership_Card")},
                                     {"Hidden", MockGuest::Bool(true)},
                                     {"MetaUpgrade", MockGuest::Bool(true)}});
    auto traits_arr = g.MakeTable(
        {MockGuest::Tbl(t_zeus), MockGuest::Tbl(t_aphro), MockGuest::Tbl(t_hammer), MockGuest::Tbl(t_arcana)},
        {});

    // Hero.Weapons always includes movement/blink skills before WeaponDagger in Lua tables;
    // primary weapon resolution must ignore WeaponBlink and pick WeaponDagger.
    auto weapons = g.MakeTable({}, {{"WeaponBlink", MockGuest::Bool(true)},
                                    {"WeaponDagger", MockGuest::Bool(true)}});
    auto hero = g.MakeTable({}, {
        {"Health", MockGuest::Num(84.0)},
        {"MaxHealth", MockGuest::Num(120.0)},
        {"Mana", MockGuest::Num(45.0)},
        {"MaxMana", MockGuest::Num(80.0)},
        {"Weapons", MockGuest::Tbl(weapons)},
        {"Traits", MockGuest::Tbl(traits_arr)},
    });

    auto well_shop = g.MakeTable({}, {{"ObjectId", MockGuest::Num(501.0)}});
    auto cur_room = g.MakeTable({}, {
        {"Name", g.Str("F_Combat04")},
        {"RoomSetName", g.Str("F")},
        {"ForceLootName", g.Str("ZeusUpgrade")},
        {"WellShop", MockGuest::Tbl(well_shop)},
    });
    auto r1 = g.MakeTable({}, {{"Name", g.Str("F_Combat04")}, {"ChosenRewardType", g.Str("Boon")}});
    auto r2 = g.MakeTable({}, {{"Name", g.Str("F_Shop")}, {"ChosenRewardType", g.Str("Money")}});
    auto room_hist = g.MakeTable({MockGuest::Tbl(r1), MockGuest::Tbl(r2)}, {});

    auto cur_run = g.MakeTable({}, {
        {"Hero", MockGuest::Tbl(hero)},
        {"GameplayTime", MockGuest::Num(425.7)},
        {"CurrentRoom", MockGuest::Tbl(cur_room)},
        {"RoomHistory", MockGuest::Tbl(room_hist)},
        {"ActiveBounty", g.Str("BountyChaos01")},
    });

    // TraitRequirements
    auto req_rom = g.MakeTable({}, {
        {"OneFromEachSet", MockGuest::Tbl(g.MakeTable({
            MockGuest::Tbl(g.MakeTable({g.Str("ZeusWeaponBoon")}, {})),
            MockGuest::Tbl(g.MakeTable({g.Str("AphroditeSpecialBoon")}, {})),
        }, {}))},
    });
    auto req_echo = g.MakeTable({}, {
        {"OneFromEachSet", MockGuest::Tbl(g.MakeTable({
            MockGuest::Tbl(g.MakeTable({g.Str("ZeusWeaponBoon")}, {})),
            MockGuest::Tbl(g.MakeTable({g.Str("HestiaWeaponBoon")}, {})),
        }, {}))},
    });
    auto trait_reqs = g.MakeTable({}, {
        {"RomanticSparkBoon", MockGuest::Tbl(req_rom)},
        {"EchoBurnBoon", MockGuest::Tbl(req_echo)},
    });

    auto active_enemies = g.MakeTable({}, {
        {"e1", MockGuest::Bool(true)},
        {"e2", MockGuest::Bool(true)},
        {"e3", MockGuest::Bool(true)},
    });

    auto resources = g.MakeTable({}, {
        {"Money", MockGuest::Num(240.0)},
        {"MetaCurrency", MockGuest::Num(55.0)},
        {"Gems", MockGuest::Num(18.0)},
        {"OreFSilver", MockGuest::Num(7.0)},
        {"PlantFNightshadeSeed", MockGuest::Num(4.0)},
    });
    auto arc1 = g.MakeTable({}, {{"Equipped", MockGuest::Bool(true)}, {"Level", MockGuest::Num(2.0)}});
    auto meta_state = g.MakeTable({}, {{"ChannelSlowMetaUpgrade", MockGuest::Tbl(arc1)}});
    auto quests = g.MakeTable({}, {
        {"QuestFirstClear", g.Str("Complete")},
        {"QuestDarkSorceries", g.Str("Unlocked")},
    });
    auto traits_taken = g.MakeTable({}, {{"SpellTimeSlowTrait", MockGuest::Bool(true)}});
    // GiftRecord stores BOTH hash counter Nectar=2 AND 2 array entries (must NOT double-count to 4!).
    auto gr_hecate = g.MakeTable({g.Str("GiftPoints"), g.Str("GiftPoints")},
                                 {{"GiftPoints", MockGuest::Num(2.0)}});
    auto gift_rec = g.MakeTable({}, {{"NPC_Hecate_01", MockGuest::Tbl(gr_hecate)}});
    auto gtl_hecate = g.MakeTable({g.Str("HecateGift01"), g.Str("HecateGift02")}, {});
    auto gift_lines_rec = g.MakeTable({}, {{"NPC_Hecate_01", MockGuest::Tbl(gtl_hecate)}});
    auto text_lines_rec = g.MakeTable({}, {
        {"HecateGift01", MockGuest::Bool(true)},
        {"HecateGift02", MockGuest::Bool(true)},
        {"HecateExtra", MockGuest::Bool(true)},
    });
    auto world_upgrades = g.MakeTable({}, {{"WorldUpgradeRelationshipBar", MockGuest::Bool(true)}});
    auto plot_planted = g.MakeTable({}, {
        {"SeedName", g.Str("PlantFNightshadeSeed")},
        {"GrowTimeRemaining", MockGuest::Num(3.0)},
        {"OutcomeKey", MockGuest::Num(1.0)},
    });
    auto plot_empty = g.MakeTable({}, {});
    auto garden_plots = g.MakeEntryTable({}, {
        {MockGuest::Num(583641.0), MockGuest::Tbl(plot_empty)},
        {MockGuest::Num(583640.0), MockGuest::Tbl(plot_planted)},
    });
    auto weapons_unlocked = g.MakeTable({}, {
        {"WeaponDagger", MockGuest::Bool(true)},
        {"DaggerBlockAspect", MockGuest::Bool(true)},
        {"DaggerBlockAspect2", MockGuest::Bool(true)},
    });
    auto fam_unlocked = g.MakeTable({}, {{"FrogFamiliar", MockGuest::Bool(true)}});
    auto fam_upgs = g.MakeTable({}, {
        {"FrogHealthBonus", MockGuest::Bool(true)},
        {"FrogHealthBonus2", MockGuest::Bool(true)},
    });
    auto game_state = g.MakeTable({}, {
        {"SpentShrinePointsCache", MockGuest::Num(12.0)},
        {"Resources", MockGuest::Tbl(resources)},
        {"LastAwardTrait", g.Str("ZeusKeepsake")},
        {"EquippedFamiliar", g.Str("FrogFamiliar")},
        {"LastWeapon", g.Str("WeaponDagger")},
        {"MetaUpgradeState", MockGuest::Tbl(meta_state)},
        {"QuestStatus", MockGuest::Tbl(quests)},
        {"TraitsTaken", MockGuest::Tbl(traits_taken)},
        {"GiftRecord", MockGuest::Tbl(gift_rec)},
        {"GiftTextLinesOrderRecord", MockGuest::Tbl(gift_lines_rec)},
        {"TextLinesRecord", MockGuest::Tbl(text_lines_rec)},
        {"WorldUpgradesAdded", MockGuest::Tbl(world_upgrades)},
        {"GardenPlots", MockGuest::Tbl(garden_plots)},
        {"WeaponsUnlocked", MockGuest::Tbl(weapons_unlocked)},
        {"FamiliarsUnlocked", MockGuest::Tbl(fam_unlocked)},
        {"FamiliarUpgrades", MockGuest::Tbl(fam_upgs)},
    });

    // NarrativeData + EnemyData for exact OnGiftTrack heart tracking (7 on-track, 1 off-track).
    auto hec_prio = g.MakeTable(
        {g.Str("HecateGift01"), g.Str("HecateGift02"), g.Str("HecateExtra"),
         g.Str("HecateGift03"), g.Str("HecateGift04"), g.Str("HecateGift05"),
         g.Str("HecateGift06"), g.Str("HecateGift07")},
        {});
    auto narr_data = g.MakeTable(
        {}, {{"NPC_Hecate_01", MockGuest::Tbl(g.MakeTable({}, {{"GiftTextLinePriorities", MockGuest::Tbl(hec_prio)}}))}});
    auto on_track = MockGuest::Tbl(g.MakeTable({}, {{"OnGiftTrack", MockGuest::Bool(true)}}));
    auto off_track = MockGuest::Tbl(g.MakeTable({}, {}));
    auto hec_sets = g.MakeTable({}, {
        {"HecateGift01", on_track},
        {"HecateGift02", on_track},
        {"HecateExtra", off_track},
        {"HecateGift03", on_track},
        {"HecateGift04", on_track},
        {"HecateGift05", on_track},
        {"HecateGift06", on_track},
        {"HecateGift07", on_track},
    });
    auto enemy_data = g.MakeTable(
        {}, {{"NPC_Hecate_01", MockGuest::Tbl(g.MakeTable({}, {{"GiftTextLineSets", MockGuest::Tbl(hec_sets)}}))}});

    // QuestData for QuestDarkSorceries
    auto qd_req0 = g.MakeTable({}, {
        {"Path", MockGuest::Tbl(g.MakeTable({g.Str("GameState"), g.Str("TraitsTaken")}, {}))},
        {"HasAll", MockGuest::Tbl(g.MakeTable({g.Str("SpellTimeSlowTrait"), g.Str("SpellLaserTrait")}, {}))},
    });
    auto qd_dark = g.MakeTable({}, {
        {"RewardResourceName", g.Str("MetaCurrency")},
        {"RewardResourceAmount", MockGuest::Num(300.0)},
        {"CompleteGameStateRequirements", MockGuest::Tbl(g.MakeTable({MockGuest::Tbl(qd_req0)}, {}))},
    });
    auto quest_data = g.MakeTable({}, {{"QuestDarkSorceries", MockGuest::Tbl(qd_dark)}});

    // The game has no GameState.EquippedTool: a tool is a familiar property
    // (RoomLogic: FamiliarData[GameState.EquippedFamiliar].LinkedTool == toolName).
    auto fam_frog = g.MakeTable({}, {{"LinkedTool", g.Str("ToolPickaxe")}});
    auto familiar_data = g.MakeTable({}, {{"FrogFamiliar", MockGuest::Tbl(fam_frog)}});

    // The god medallion + the level ladder come from the id prefix and TraitData.
    auto mult = [&](double v) { return MockGuest::Tbl(g.MakeTable({}, {{"Multiplier", MockGuest::Num(v)}})); };
    auto abs_stack = g.MakeTable({MockGuest::Num(0.20), MockGuest::Num(0.15)}, {});
    auto mod_tbl = g.MakeTable({}, {{"AbsoluteStackValues", MockGuest::Tbl(abs_stack)}});
    auto rep_vals = g.MakeTable({}, {{"ReportedMultiplier", g.Str("Modifier")}});
    auto args_tbl = g.MakeTable({}, {{"Modifier", MockGuest::Tbl(mod_tbl)},
                                     {"ReportValues", MockGuest::Tbl(rep_vals)}});
    auto on_dmg_tbl = g.MakeTable({}, {{"Args", MockGuest::Tbl(args_tbl)}});
    auto td_zeus = g.MakeTable({}, {
        {"Icon", g.Str("Boon_Zeus_27")},
        {"OnEnemyDamagedAction", MockGuest::Tbl(on_dmg_tbl)},
        {"RarityLevels", MockGuest::Tbl(g.MakeTable({}, {
                             {"Common", mult(0.8)},
                             {"Rare", mult(1.2)},
                             {"Epic", mult(1.6)},
                             {"Heroic", mult(2.0)},
                         }))},
    });
    auto td_keepsake = g.MakeTable({}, {{"Icon", g.Str("Keepsake_32")}});
    auto td_momos_fn = g.MakeTable({}, {
        {"Repeats", MockGuest::Num(3.0)},
        {"ReportValues", MockGuest::Tbl(g.MakeTable({}, {{"ReportedStrikeCount", g.Str("Repeats")}}))},
    });
    auto td_momos_ext = g.MakeTable({MockGuest::Tbl(g.MakeTable({}, {
        {"Key", g.Str("ReportedStrikeCount")},
        {"ExtractAs", g.Str("StrikeCount")},
    }))}, {});
    auto td_momos = g.MakeTable({}, {
        {"OnWeaponFiredFunctions", MockGuest::Tbl(g.MakeTable({}, {{"FunctionArgs", MockGuest::Tbl(td_momos_fn)}}))},
        {"ExtractValues", MockGuest::Tbl(td_momos_ext)},
    });
    auto td_hp_prop = g.MakeTable({}, {
        {"BaseValue", MockGuest::Num(10.0)},
        {"ReportValues", MockGuest::Tbl(g.MakeTable({}, {{"ReportedHealthBonus", g.Str("ChangeValue")}}))},
    });
    auto td_hp_fam = g.MakeTable({}, {
        {"RarityLevels", MockGuest::Tbl(g.MakeTable({}, {{"Common", mult(1.0)}, {"Rare", mult(2.0)}, {"Epic", mult(3.0)}}))},
        {"PropertyChanges", MockGuest::Tbl(g.MakeTable({MockGuest::Tbl(td_hp_prop)}, {}))},
        {"ExtractValues", MockGuest::Tbl(g.MakeTable({MockGuest::Tbl(g.MakeTable({}, {
            {"Key", g.Str("ReportedHealthBonus")},
            {"ExtractAs", g.Str("HealthBonus")},
        }))}, {}))},
    });
    auto trait_data = g.MakeTable({}, {
        {"ZeusWeaponBoon", MockGuest::Tbl(td_zeus)},
        {"ZeusKeepsake", MockGuest::Tbl(td_keepsake)},
        {"StaffSelfHitAspect", MockGuest::Tbl(td_momos)},
        {"HealthFamiliar", MockGuest::Tbl(td_hp_fam)},
    });

    auto door_hp_room = g.MakeTable({}, {{"Name", g.Str("F_Combat07")},
                                         {"ChosenRewardType", g.Str("MaxHealthDrop")}});
    auto door_hp = g.MakeTable({}, {{"Room", MockGuest::Tbl(door_hp_room)}});
    auto offered_doors = g.MakeTable({}, {{"d1", MockGuest::Tbl(door_hp)}});
    auto obs_pick = g.MakeTable({}, {{"Name", g.Str("PickaxePoint")}});
    auto obs_used = g.MakeTable({}, {{"Name", g.Str("ShovelPoint")}, {"UseableOff", MockGuest::Bool(true)}});
    auto active_obs = g.MakeTable({}, {{"o1", MockGuest::Tbl(obs_pick)}, {"o2", MockGuest::Tbl(obs_used)}});
    auto map_state = g.MakeTable({}, {
        {"OfferedExitDoors", MockGuest::Tbl(offered_doors)},
        {"ActiveObstacles", MockGuest::Tbl(active_obs)},
    });

    auto garden_plot_order = g.MakeTable({MockGuest::Num(583640.0), MockGuest::Num(583641.0)}, {});
    auto nightshade_ro = g.MakeTable({MockGuest::Tbl(g.MakeTable(
        {}, {{"AddResources", MockGuest::Tbl(g.MakeTable({}, {{"PlantFNightshade", MockGuest::Num(1.0)}}))}}))}, {});
    auto nightshade_seed = g.MakeTable({}, {
        {"GrowTimeMin", MockGuest::Num(5.0)},
        {"RandomOutcomes", MockGuest::Tbl(nightshade_ro)},
    });
    auto garden_data = g.MakeTable({}, {
        {"PlotOrder", MockGuest::Tbl(garden_plot_order)},
        {"Seeds", MockGuest::Tbl(g.MakeTable({}, {{"PlantFNightshadeSeed", MockGuest::Tbl(nightshade_seed)}}))},
    });
    auto wshop_dag2 = g.MakeTable({}, {{"TraitUpgrade", g.Str("DaggerBlockAspect")}});
    auto weapon_shop_data = g.MakeTable({}, {{"DaggerBlockAspect2", MockGuest::Tbl(wshop_dag2)}});
    auto fam_shop_data = g.MakeTable({}, {
        {"FrogHealthBonus", MockGuest::Tbl(g.MakeTable({}, {{"IncreaseTraitLevel", g.Str("HealthFamiliar")}}))},
    });

    auto globals_tbl = g.MakeTable({}, {
        {"CurrentRun", MockGuest::Tbl(cur_run)},
        {"GameState", MockGuest::Tbl(game_state)},
        {"ActiveEnemies", MockGuest::Tbl(active_enemies)},
        {"TraitRequirements", MockGuest::Tbl(trait_reqs)},
        {"FamiliarData", MockGuest::Tbl(familiar_data)},
        {"TraitData", MockGuest::Tbl(trait_data)},
        {"MapState", MockGuest::Tbl(map_state)},
        {"NarrativeData", MockGuest::Tbl(narr_data)},
        {"EnemyData", MockGuest::Tbl(enemy_data)},
        {"QuestData", MockGuest::Tbl(quest_data)},
        {"GardenData", MockGuest::Tbl(garden_data)},
        {"WeaponShopItemData", MockGuest::Tbl(weapon_shop_data)},
        {"FamiliarShopItemData", MockGuest::Tbl(fam_shop_data)},
    });

    auto registry_tbl = g.MakeTable({MockGuest::Nil(), MockGuest::Tbl(globals_tbl)}, {});
    auto l_G = g.Alloc(0x60);
    g.Write(l_G + 0x40, registry_tbl);
    g.Write(l_G + 0x48, static_cast<std::int32_t>(0x45));
    auto L = g.Alloc(0x40);
    g.Write(L + 0x18, l_G);
    g.Write(kMainBase + kLuaStateOffset, L);

    // Populate native localization globals: "\0en\0fr\0" (0=empty, 1="en", 4="fr").
    static constexpr char kMockPool[] = "\0en\0fr";
    auto pool_addr = g.Alloc(sizeof(kMockPool));
    g.WriteBytes(pool_addr, kMockPool, sizeof(kMockPool));
    g.Write(kMainBase + kStringPoolOffset, pool_addr);
    g.Write(kMainBase + kLangIdOffset, static_cast<std::uint32_t>(4)); // "fr"

    EdenDsmodHostApi host{};
    host.abi_version = EDEN_DSMOD_MODULE_ABI_VERSION;
    host.abi_hash = EDEN_DSMOD_MODULE_ABI_HASH;
    host.main_base = kMainBase;
    host.is_mapped = &MockIsMapped;
    host.userdata = &st;
    host.read_memory = &MockReadMem;
    host.publish_i64 = &MockPubI64;
    host.publish_text = &MockPubText;
    host.read_romfs = &MockRomfs;

    Hades2::Reader reader(kLuaStateOffset, kLangIdOffset, kStringPoolOffset);
    reader.Sample(host);

    assert(reader.ActiveLanguage() == "fr");
    assert(st.texts["ui.lang"] == "fr");
    assert(st.texts["ui.dock_run"] == "Nuit");
    // Boot / version verification page must stay 100% English even when the game is in French.
    assert(st.texts["ui.boot_subtitle"] == "Companion version and compatibility check");
    assert(st.texts["ui.boot_build_lbl"] == "Game Version (Build ID)");
    assert(st.texts["ui.boot_mod_lbl"] == "Companion Module & ABI");
    assert(st.texts["ui.boot_romfs_lbl"] == "RomFS Extraction (Assets, Font & Text)");
    assert(st.texts["ui.boot_compat"] == "COMPATIBLE");
    assert(st.texts["ui.boot_open_btn"] == "Open Companion >");
    assert(st.texts["boot.lua_status"] == "Lua VM connected");
    assert(st.texts["boot.lang_status"].rfind("Language fr", 0) == 0);
    assert(st.texts["boot.save_status"] == "Save loaded - Launching...");

    // Phase 1: Run
    assert(st.i64s["run.health"] == 84);
    assert(st.i64s["run.health_max"] == 120);
    assert(st.i64s["run.magic"] == 45);
    assert(st.i64s["run.magic_max"] == 80);
    assert(st.i64s["run.warmth"] == 12);
    assert(st.i64s["run.enemies_left"] == 3);
    assert(st.i64s["run.time_seconds"] == 426);
    assert(st.texts["run.time_text"] == "07:06");
    assert(st.texts["run.biome"] == "Erebe");
    assert(st.texts["run.weapon"] == "Lames Soeurs");
    assert(st.i64s["run.obols"] == 240);
    assert(st.i64s["run.bones"] == 55);
    assert(st.i64s["run.gems"] == 18);

    // Phase 2: Boons, Hammers & Duos
    assert(st.i64s["boons.count"] == 3);
    assert(st.texts["boons.0.name"] == "Frappe Foudroyante");
    assert(st.texts["boons.0.rarity"] == "Rare");
    assert(st.i64s["boons.0.level"] == 2);
    assert(st.texts["boons.2.name"] == "Frappe Mortelle");
    assert(st.texts["boons.2.rarity"] == "Marteau");
    assert(st.texts["boons.2.god"] == "Dedale");
    assert(st.texts["boons.2.slot"] == "Marteau de Dedale");
    assert(st.texts["boons.2.icon"] == "module:hades2:tex:Hammer_Daggers_29");
    assert(st.texts["boons.2.frame"] == "module:hades2:tex:GUI\\Screens\\BoonIconFrames\\special_hammer");
    assert(st.i64s["duos.ready_count"] == 1);
    assert(st.texts["duos.ready.0.name"] == "Etincelle Romantique");
    assert(st.i64s["duos.near_count"] == 1);
    assert(st.texts["duos.near.0.name"] == "Echo Brulant");
    assert(st.texts["duos.near.0.missing"] == "Frappe Incandescente");

    // Phase 3: Stuff & Relations
    assert(st.texts["stuff.keepsake"] == "ZeusKeepsake");
    assert(st.texts["stuff.keepsake_icon"] == "module:hades2:tex:GUI\\Screens\\AwardMenu\\Keepsake_32");
    assert(st.texts["stuff.keepsake_rank"] == "Rang 1 (Commun)");
    assert(st.i64s["stuff.keepsake_prog"] == 0);
    assert(st.i64s["stuff.keepsake_prog_max"] == 25);
    assert(st.texts.count("stuff.keepsake_next") &&
           st.texts["stuff.keepsake_next"].find("Rang 2") != std::string::npos);
    assert(st.texts["stuff.familiar"] == "Frinos");
    assert(st.texts["stuff.tool"] == "Pioche"); // ToolPickaxe via FamiliarData.LinkedTool
    assert(st.i64s["stuff.reagents.4.count"] == 7); // OreFSilver
    assert(st.i64s["relations.empathy_unlocked"] == 1);
    assert(st.i64s["relations.0.gifts"] == 2); // Must NOT double-count hash+array GiftRecord entries!
    assert(st.i64s["relations.0.hearts"] == 2);
    assert(st.i64s["relations.0.hearts_max"] == 7);
    assert(st.i64s["relations.0.s7"] == 1);
    assert(st.i64s["relations.0.s8"] == 0);
    assert(st.i64s["relations.0.h2"] == 1);
    assert(st.i64s["relations.0.h3"] == 0);
    assert(st.texts["relations.0.ratio"] == "2 / 7");

    // Phase 4: Codex + action filter
    assert(st.i64s["codex.count"] == 2);
    assert(reader.HandleAction("codex_cat", 1)); // Dieux
    for (int i = 0; i < 6; ++i)
        reader.Sample(host);
    assert(st.texts["codex.category"] == "Olympiens");
    assert(st.i64s["codex.count"] == 1);
    assert(st.texts["codex.0.name"] == "Zeus");

    // Phase 5: Arcana, Fates, Path
    assert(st.i64s["arcana.count"] == 1);
    assert(st.i64s["arcana.0.rank"] == 2);
    assert(st.i64s["fates.count"] == 2);
    assert(st.texts["fates.0.status"] == "Prete");
    assert(st.i64s.count("path.depth") == 0);
    assert(st.texts["path.room"] == "Chambre de Combat");
    assert(st.texts["path.actor_name"] == "Zeus");
    assert(st.texts["path.bonus_name"] == "Puits de Charon");
    assert(st.texts["path.bonus_sub"].find("Minerai (Pioche)") != std::string::npos);
    assert(st.i64s["path.bonuses.count"] >= 3);
    assert(st.i64s["path.bonuses.0.done"] == 0);
    {
        bool found_collected_graine = false;
        for (int bi = 0; bi < st.i64s["path.bonuses.count"]; ++bi) {
            std::string p = "path.bonuses." + std::to_string(bi);
            if (st.texts[p + ".name"].find("Graine") != std::string::npos) {
                assert(st.i64s[p + ".done"] == 1);
                assert(st.i64s[p + ".avail"] == 0);
                found_collected_graine = true;
            }
        }
        assert(found_collected_graine);
    }
    assert(st.texts["path.trail"] == "Combat (Bienfait) > Boutique (Obolles d'Or)");
    assert(st.i64s["path.doors.count"] == 1);
    assert(st.texts["path.doors.0.name"] == "Vie Max");
    assert(st.texts["path.doors.0.room"] == "Chambre de Combat");
    assert(st.texts["path.doors.0.icon"] == "module:hades2:tex:Items\\Loot\\MaxHealthDrop_Preview");

    // The runtime clears the publish snapshot every tick, and page widgets hide when their
    // need_bind key is absent: every bound key must be republished at 60 Hz, not only on the
    // 10 Hz recompute ticks. This is the live bug the Boons page showed (empty page: the keys
    // existed 1 frame out of 6).
    st.i64s.clear();
    st.texts.clear();
    reader.Sample(host); // tick 6 recomputes, tick 7..11 publish from the caches
    for (int i = 7; i <= 11; ++i)
        reader.Sample(host);
    assert(st.i64s.count("boons.count") && st.i64s["boons.count"] == 3);
    assert(st.texts["boons.0.name"] == "Frappe Foudroyante");
    assert(st.texts["boons.0.rarity"] == "Rare");
    assert(st.texts["boons.2.name"] == "Frappe Mortelle");
    assert(st.i64s.count("duos.near_count") && st.i64s["duos.near_count"] == 1);
    assert(st.texts.count("stuff.tool") && st.texts["stuff.tool"] == "Pioche");
    assert(st.i64s.count("stuff.reagents.4.count") && st.i64s["stuff.reagents.4.count"] == 7);
    assert(st.i64s.count("codex.count") && st.i64s["codex.count"] == 1);
    assert(st.i64s.count("arcana.count") && st.i64s["arcana.count"] == 1);
    assert(st.i64s.count("fates.count") && st.i64s["fates.count"] == 2);
    assert(st.texts["path.actor_name"] == "Zeus");
    assert(st.texts["path.bonus_name"] == "Puits de Charon");

    // Boon icon (from TraitData.Icon -> module:hades2:tex:...) and description.
    assert(st.texts["boons.0.icon"] == "module:hades2:tex:Boon_Zeus_27");
    assert(st.texts["boons.0.god"] == "Zeus");
    assert(st.texts["boons.0.stat"] == "Degats de Charge : 120");
    assert(st.texts["boons.0.next"] == "Niv. 3 : 135 (+15)");
    assert(st.texts.count("boons.0.desc") && st.texts["boons.0.desc"].find("degats") != std::string::npos);

    // Selecting a boon publishes boons.sel.* for the boons_detail sub-page.
    assert(reader.HandleAction("boons_select", 0));
    st.i64s.clear();
    st.texts.clear();
    for (int i = 0; i < 30; ++i)
        reader.Sample(host);
    assert(st.texts["boons.sel.name"] == "Frappe Foudroyante");
    assert(st.texts["boons.sel.rarity"] == "Rare");
    assert(st.texts["boons.sel.icon"] == "module:hades2:tex:Boon_Zeus_27");
    assert(st.texts.count("boons.sel.desc") && st.texts["boons.sel.desc"].find("degats") != std::string::npos);

    // Selecting a prophecy publishes fates.sel.* and checklist requirements.
    assert(reader.HandleAction("fates_select", 1));
    st.i64s.clear();
    st.texts.clear();
    for (int i = 0; i < 6; ++i)
        reader.Sample(host);
    assert(st.i64s["fates.sel.on"] == 1);
    assert(st.texts["fates.sel.name"] == "Cadeaux de la Lune");
    assert(st.texts["fates.sel.reward"] == "300 Ossements");
    assert(st.texts["fates.sel.progress"] == "1 / 2");
    assert(st.i64s["fates.sel.req_count"] == 2);
    assert(st.texts["fates.sel.req.0.text"] == "Phase Lunaire");
    assert(st.i64s["fates.sel.req.0.done"] == 1);
    assert(st.texts["fates.sel.req.1.text"] == "Rayon Lunaire");
    assert(st.i64s["fates.sel.req.1.done"] == 0);
    assert(st.i64s["fates.sel.req.1.pending"] == 1);

    // The trail is built from translated chamber types, never raw F_Combat04 placeholders.
    assert(st.texts["path.trail"] == "Combat (Bienfait) > Boutique (Obolles d'Or)");

    // Garden plots (integer ObjectId keys) sorted by PlotOrder + available inventory seeds
    assert(st.i64s["garden.count"] == 2);
    assert(st.i64s["garden.planted_count"] == 1);
    assert(st.i64s["garden.ready_count"] == 0);
    assert(st.texts["garden.0.name"] == "Graine de Morelle");
    assert(st.texts["garden.0.status"] == "Fin dans 3 combats");
    assert(st.texts["garden.0.yield"] == "Donne : Morelle");
    assert(st.texts["garden.1.name"] == "Parcelle vide");
    assert(st.i64s["seeds.count"] == 1);
    assert(st.texts["seeds.0.name"] == "Graine de Morelle");
    assert(st.i64s["seeds.0.count"] == 4);

    // Weapons & Aspects selection (WeaponDagger at index 1)
    assert(reader.HandleAction("weapons_select", 1));
    reader.Sample(host);
    assert(st.i64s["weapons.count"] == 6);
    assert(st.texts["weapons.sel.name"] == "Lames Soeurs");
    assert(st.texts["weapons.sel.aspects.1.name"] == "Aspect d'Artemis");
    assert(st.i64s["weapons.sel.aspects.1.unlocked"] == 1);
    assert(st.i64s["weapons.sel.aspects.1.rank"] == 2);

    // Familiars & Upgrades (FrogFamiliar at index 0)
    assert(reader.HandleAction("familiars_select", 0));
    reader.Sample(host);
    assert(st.i64s["familiars.count"] == 5);
    assert(st.texts["familiars.sel.name"] == "Frinos");
    assert(st.texts["familiars.sel.upgs.0.name"] == "Vitalite");
    assert(st.i64s["familiars.sel.upgs.0.rank"] == 2);
    assert(st.texts["familiars.sel.upgs.0.desc"] == "Vous avez +20 Vie.");

    // Staff Momos constant Repeats=3 in aspect description
    assert(reader.HandleAction("weapons_select", 0));
    reader.Sample(host);
    assert(st.texts["weapons.sel.aspects.2.desc"] == "Frappe 3 fois.");

    // Live native language switch to English ("en" at string-pool offset 1)
    g.Write(kMainBase + kLangIdOffset, static_cast<std::uint32_t>(1));
    st.i64s.clear();
    st.texts.clear();
    reader.Sample(host);
    assert(reader.ActiveLanguage() == "en");
    assert(st.texts["ui.lang"] == "en");
    assert(st.texts["ui.dock_run"] == "Night");
    assert(st.texts["ui.boot_subtitle"] == "Companion version and compatibility check");

    std::printf("hades2_reader_test passed\n");
    return 0;
}
