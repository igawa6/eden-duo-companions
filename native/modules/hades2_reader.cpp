// SPDX-FileCopyrightText: Copyright 2026 Eden DSMod fork
// SPDX-License-Identifier: GPL-3.0-or-later

#include "hades2_reader.h"
#include "hades2_i18n.h"
#include "hades2_lua.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <string>
#include <string_view>
#include <unordered_set>

namespace Hades2 {
namespace {

std::string TranslateBiomeForLang(std::string_view code, std::string_view lang, const SjsonCatalog& cat) {
    if (!lang.starts_with("fr")) {
        if (code == "Hub") return GetUiStrings(lang).at_crossroads;
        std::string key = "Biome";
        key.append(code);
        if (const auto* e = cat.Find(key); e && !e->display_name.empty())
            return e->display_name;
        if (code == "F") return "Erebus";
        if (code == "G") return "Oceanus";
        if (code == "H") return "Fields of Mourning";
        if (code == "I") return "Tartarus";
        if (code == "N") return "City of Ephyra";
        if (code == "O") return "Rift of Thessaly";
        if (code == "P") return "Mount Olympus";
        if (code == "Q") return "The Summit";
        return std::string(code);
    }
    if (code == "F") return "Erebe";
    if (code == "G") return "Oceanos";
    if (code == "H") return "Champs des Pleurs";
    if (code == "I") return "Tartare";
    if (code == "N") return "Ephyre";
    if (code == "O") return "Thessalie";
    if (code == "P") return "Olympe";
    if (code == "Q") return "Sommet";
    if (code == "Hub") return "Croisee des Chemins";
    return std::string(code);
}

std::string TranslateWeaponForLang(std::string_view name, std::string_view lang, const SjsonCatalog& cat) {
    if (!lang.starts_with("fr")) {
        if (const auto* e = cat.Find(name); e && !e->display_name.empty())
            return e->display_name;
    }
    if (name == "WeaponStaffSwing") return "Baton de Sorciere";
    if (name == "WeaponDagger") return "Lames Soeurs";
    if (name == "WeaponTorch") return "Torches d'Ombre";
    if (name == "WeaponAxe") return "Hache Lunaire";
    if (name == "WeaponLob") return "Crane d'Argent";
    if (name == "WeaponSuit") return "Manteau Noir";
    return cat.NameOr(name);
}

std::string TranslateRoomType(std::string_view raw, bool concise, std::string_view lang = "en") {
    const bool is_fr = lang.starts_with("fr");
    if (!is_fr) {
        if (raw.empty() || raw.starts_with("Hub")) return GetUiStrings(lang).at_crossroads;
        if (raw == "N_Hub") return "Ephyra Plaza";
        if (raw.find("PreHub") != std::string_view::npos) return concise ? "Outskirts" : "Ephyra Outskirts";
        if (raw.find("Opening") != std::string_view::npos || raw.find("Intro") != std::string_view::npos)
            return concise ? "Entrance" : "Realm Entrance";
        if (raw.find("PreBoss") != std::string_view::npos) return concise ? "Pre-Boss" : "Guardian Antechamber";
        if (raw.find("PostBoss") != std::string_view::npos || raw.find("Reprieve") != std::string_view::npos)
            return concise ? "Fountain" : "Reprieve Fountain";
        if (raw.find("MiniBoss") != std::string_view::npos) return "Mini-Boss";
        if (raw.find("Boss") != std::string_view::npos) return "Guardian";
        if (raw.find("Shop") != std::string_view::npos) return concise ? "Shop" : "Charon's Shop";
        if (raw.find("Story") != std::string_view::npos) return "Encounter";
        if (raw.find("Bridge") != std::string_view::npos) return concise ? "Bridge" : "Fields Bridge";
        if (raw.find("Anomaly") != std::string_view::npos) return concise ? "Rift" : "Time Rift";
        if (raw.find("DeathAreaRestored") != std::string_view::npos) return concise ? "Sanctum" : "Time Chamber";
        if (raw.find("TwoExits") != std::string_view::npos) return concise ? "Fork" : "Tartarus Crossroads";
        if (raw.find("Devotion") != std::string_view::npos) return "God Trial";
        if (raw.find("Challenge") != std::string_view::npos) return "Trial";
        if (raw.find("Minigame") != std::string_view::npos || raw.find("MiniGame") != std::string_view::npos)
            return "Challenge";
        if (raw.find("_Sub") != std::string_view::npos) return concise ? "Side" : "Side Chamber";
        if (raw.find("Combat") != std::string_view::npos) return concise ? "Combat" : "Combat Chamber";
    } else {
    if (raw.empty())
        return concise ? "Croisee" : "Croisee des Chemins";
    if (raw == "N_Hub")
        return concise ? "Place d'Ephyre" : "Place Centrale d'Ephyre";
    if (raw.starts_with("Hub"))
        return concise ? "Croisee" : "Croisee des Chemins";
    if (raw.find("PreHub") != std::string_view::npos)
        return concise ? "Entree" : "Abords d'Ephyre";
    if (raw.find("Opening") != std::string_view::npos || raw.find("Intro") != std::string_view::npos)
        return concise ? "Entree" : "Entree du Royaume";
    if (raw.find("PreBoss") != std::string_view::npos)
        return concise ? "Antichambre" : "Antichambre du Gardien";
    if (raw.find("PostBoss") != std::string_view::npos || raw.find("Reprieve") != std::string_view::npos)
        return concise ? "Fontaine" : "Fontaine de Repos";
    if (raw.find("MiniBoss") != std::string_view::npos)
        return "Mini-Boss";
    if (raw.find("Boss") != std::string_view::npos)
        return "Gardien";
    if (raw.find("Shop") != std::string_view::npos)
        return concise ? "Boutique" : "Boutique de Charon";
    if (raw.find("Story") != std::string_view::npos)
        return "Rencontre";
    if (raw.find("Bridge") != std::string_view::npos)
        return concise ? "Pont" : "Pont des Champs";
    if (raw.find("Anomaly") != std::string_view::npos)
        return concise ? "Faille" : "Faille Temporelle";
    if (raw.find("DeathAreaRestored") != std::string_view::npos)
        return concise ? "Sanctuaire" : "Chambre du Temps";
    if (raw.find("TwoExits") != std::string_view::npos)
        return concise ? "Croisement" : "Croisement du Tartare";
    if (raw.find("Devotion") != std::string_view::npos)
        return "Epreuve Divine";
    if (raw.find("Challenge") != std::string_view::npos)
        return "Epreuve";
    if (raw.find("Minigame") != std::string_view::npos || raw.find("MiniGame") != std::string_view::npos)
        return "Defi";
    if (raw.find("_Sub") != std::string_view::npos)
        return concise ? "Annexe" : "Salle Annexe";
    if (raw.find("Combat") != std::string_view::npos)
        return concise ? "Combat" : "Chambre de Combat";
    }
    // Strip region prefix + trailing digits (e.g. N_Hub -> Hub) for any unexpected room code.
    std::string out(raw);
    if (out.size() > 2 && out[1] == '_' && std::isupper(static_cast<unsigned char>(out[0])))
        out.erase(0, 2);
    while (!out.empty() && std::isdigit(static_cast<unsigned char>(out.back())))
        out.pop_back();
    return out.empty() ? std::string(GetUiStrings(lang).room_word) : out;
}

std::string TranslateRewardName(std::string_view r, std::string_view lang = "en", const SjsonCatalog* cat = nullptr) {
    if (!lang.starts_with("fr")) {
        if (cat) {
            if (r.starts_with("MetaCurrency")) return cat->NameOr("MetaCurrency");
            if (r.starts_with("MetaCardPoints")) return cat->NameOr("MetaCardPointsCommon");
            if (r.starts_with("MemPoints")) return cat->NameOr("MemPointsCommon");
            if (r.starts_with("MetaFabric")) return cat->NameOr("MetaFabric");
            if (r.starts_with("CardUpgradePoints")) return cat->NameOr("CardUpgradePoints");
            if (r.starts_with("WeaponPoints")) return cat->NameOr("WeaponPointsRare");
            if (const auto* e = cat->Find(r); e && !e->display_name.empty())
                return e->display_name;
        }
        if (r.empty()) return "Reward";
        if (r == "Boon") return "Boon";
        if (r == "Devotion") return "Trial of the Gods";
        if (r == "Money" || r.starts_with("RoomMoney")) return "Gold Crowns";
        if (r == "MaxHealth" || r.starts_with("MaxHealthDrop") || r.starts_with("EmptyMaxHealth")) return "Centaur Heart";
        if (r == "RoomRewardHealDrop" || r == "HealDrop" || r == "HealBigDrop") return "Heal";
        if (r == "MaxMana" || r.starts_with("MaxManaDrop")) return "Soul Tonic";
        if (r.starts_with("StackUpgrade") || r == "StoreRewardRandomStack") return "Pom of Power";
        if (r == "WeaponUpgrade" || r == "WeaponUpgradeDrop" || r == "ChaosWeaponUpgrade") return "Daedalus Hammer";
        if (r == "HermesUpgrade") return "Hermes";
        if (r == "TrialUpgrade" || r == "Chaos") return "Chaos Gate";
        if (r == "SpellDrop") return "Selene";
        if (r.find("Talent") != std::string_view::npos) return "Path of Stars";
        if (r == "BlindBoxLoot" || r == "RandomLoot" || r == "BoostedRandomLoot") return "Mystery Boon";
        if (r.starts_with("GiftDrop") || r.starts_with("GiftPoints")) return "Nectar";
        if (r.starts_with("ArmorBoost") || r.starts_with("ArmorBigBoost")) return "Armor";
        if (r == "ElementalBoost" || r == "FireBoost" || r == "WaterBoost" || r == "AirBoost" || r == "EarthBoost") return "Element";
        if (r == "Shop") return "Charon's Shop";
        if (r == "Story") return "Encounter";
        if (r == "ClockworkGoal") return "Tartarus";
        if (r == "Empty") return "Passage";
        if (r.ends_with("Upgrade")) return std::string(r.substr(0, r.size() - 7));
        return std::string(r);
    }
    if (r.empty()) return "Recompense";
    if (r == "Boon") return "Bienfait";
    if (r == "Devotion") return "Epreuve des Dieux";
    if (r == "Money" || r.starts_with("RoomMoney")) return "Obolles d'Or";
    if (r == "MaxHealth" || r.starts_with("MaxHealthDrop") || r.starts_with("EmptyMaxHealth"))
        return "Vie Max";
    if (r == "RoomRewardHealDrop" || r == "HealDrop" || r == "HealBigDrop")
        return "Soin";
    if (r == "MaxMana" || r.starts_with("MaxManaDrop")) return "Magie Max";
    if (r.starts_with("StackUpgrade") || r == "StoreRewardRandomStack") return "Pomme de Puissance";
    if (r == "WeaponUpgrade" || r == "WeaponUpgradeDrop" || r == "ChaosWeaponUpgrade")
        return "Marteau de Dedale";
    if (r == "HermesUpgrade") return "Hermes";
    if (r == "TrialUpgrade" || r == "Chaos") return "Porte du Chaos";
    if (r == "SpellDrop") return "Selene";
    if (r.find("Talent") != std::string_view::npos) return "Chemin des Etoiles";
    if (r == "BlindBoxLoot" || r == "RandomLoot" || r == "BoostedRandomLoot")
        return "Bienfait Mystere";
    if (r.starts_with("MetaCurrency")) return "Ossements";
    if (r.starts_with("MetaCardPoints")) return "Cendres d'Arcane";
    if (r.starts_with("MemPoints")) return "Psyche";
    if (r.starts_with("GiftDrop") || r.starts_with("GiftPoints")) return "Nectar";
    if (r.starts_with("ArmorBoost") || r.starts_with("ArmorBigBoost")) return "Armure";
    if (r == "ElementalBoost" || r == "FireBoost" || r == "WaterBoost" ||
        r == "AirBoost" || r == "EarthBoost")
        return "Essence Elementaire";
    if (r == "MetaFabricDrop" || r == "MetaFabric") return "Etoffe du Destin";
    if (r.starts_with("CardUpgradePoints")) return "Poussiere de Lune";
    if (r.starts_with("WeaponPoints")) return "Cauchemar";
    if (r == "Shop") return "Boutique de Charon";
    if (r == "Story") return "Rencontre";
    if (r == "ClockworkGoal") return "Tartare";
    if (r == "Empty") return "Passage";
    if (r == "RunProgress" || r == "MinorRunProgress") return "Butin de Nuit";
    if (r == "MetaProgress") return "Ressource";
    if (r.ends_with("Upgrade")) {
        return std::string(r.substr(0, r.size() - 7));
    }
    return std::string(r);
}

const char* TranslateRarity(std::string_view r, std::string_view lang = "en") {
    const auto& u = GetUiStrings(lang);
    if (r == "Common") return u.rar_common;
    if (r == "Rare") return u.rar_rare;
    if (r == "Epic") return u.rar_epic;
    if (r == "Heroic") return u.rar_heroic;
    if (r == "Duo") return u.rar_duo;
    if (r == "Legendary") return u.rar_legendary;
    return nullptr;
}

const char* TranslateSlot(std::string_view s, std::string_view lang = "en") {
    const auto& u = GetUiStrings(lang);
    if (s == "Melee") return u.slot_attack;
    if (s == "Secondary") return u.slot_special;
    if (s == "Ranged") return u.slot_cast;
    if (s == "Rush") return u.slot_sprint;
    if (s == "Mana") return u.slot_magick;
    if (s == "Spell") return u.slot_hex;
    if (s == "Keepsake") return u.slot_keepsake;
    return nullptr;
}

std::int64_t RoundI64(double v) {
    return static_cast<std::int64_t>(std::llround(v));
}

void PublishIndexedText(const EdenDsmodHostApi& host, const char* prefix, int idx,
                      const char* field, const std::string& val) {
    if (!host.publish_text)
        return;
    char key[64];
    std::snprintf(key, sizeof(key), "%s.%d.%s", prefix, idx, field);
    host.publish_text(host.userdata, key, val.c_str());
}

void PublishIndexedI64(const EdenDsmodHostApi& host, const char* prefix, int idx,
                     const char* field, std::int64_t val) {
    if (!host.publish_i64)
        return;
    char key[64];
    std::snprintf(key, sizeof(key), "%s.%d.%s", prefix, idx, field);
    host.publish_i64(host.userdata, key, val);
}

std::string TruncateUtf8(std::string s, std::size_t max_chars) {
    if (s.size() <= max_chars)
        return s;
    s.resize(max_chars > 3 ? max_chars - 3 : max_chars);
    while (!s.empty() && (static_cast<unsigned char>(s.back()) & 0xC0) == 0x80)
        s.pop_back();
    if (!s.empty() && (static_cast<unsigned char>(s.back()) & 0x80) != 0)
        s.pop_back();
    s += "...";
    return s;
}

std::string CleanSjsonText(std::string_view src) {
    std::string out;
    out.reserve(src.size());
    bool last_space = false;
    for (std::size_t i = 0; i < src.size(); ++i) {
        const char c = src[i];
        if (c == '{') {
            const auto close = src.find('}', i + 1);
            if (close != std::string_view::npos) {
                i = close;
                if (!last_space && !out.empty()) {
                    out.push_back(' ');
                    last_space = true;
                }
                continue;
            }
        }
        if (c == '[' || c == ']')
            continue;
        if (c == '\r' || c == '\n' || c == '\t') {
            if (!last_space && !out.empty()) {
                out.push_back(' ');
                last_space = true;
            }
            continue;
        }
        if (c == ' ') {
            if (!last_space && !out.empty()) {
                out.push_back(' ');
                last_space = true;
            }
            continue;
        }
        last_space = false;
        out.push_back(c);
    }
    while (!out.empty() && out.back() == ' ')
        out.pop_back();
    return out;
}

struct GodInfo {
    const char* name;
    const char* symbol; // GUI\Screens\BoonSelectSymbols\<symbol>
};

GodInfo InferGod(std::string_view raw_name, std::string_view icon_name, std::string_view lang = "en") {
    const bool is_fr = lang.starts_with("fr");
    auto has = [&](std::string_view pat) {
        return raw_name.find(pat) != std::string_view::npos ||
               icon_name.find(pat) != std::string_view::npos;
    };
    if (has("Zeus")) return {"Zeus", "Zeus"};
    if (has("Poseidon")) return {"Poseidon", "Poseidon"};
    if (has("Aphrodite")) return {"Aphrodite", "Aphrodite"};
    if (has("Apollo")) return {is_fr ? "Apollon" : "Apollo", "Apollo"};
    if (has("Ares")) return {"Ares", "Ares"};
    if (has("Artemis")) return {"Artemis", "Artemis"};
    if (has("Athena")) return {"Athena", "Athena"};
    if (has("Demeter")) return {"Demeter", "Demeter"};
    if (has("Dionysus")) return {is_fr ? "Dionysos" : "Dionysus", "Dionysus"};
    if (has("Hephaestus")) return {is_fr ? "Hephaistos" : "Hephaestus", "Hephaestus"};
    if (has("Hera")) return {"Hera", "Hera"};
    if (has("Hermes")) return {"Hermes", "Hermes"};
    if (has("Hestia")) return {"Hestia", "Hestia"};
    if (has("Chaos")) return {"Chaos", "Chaos"};
    if (has("Hades")) return {"Hades", "Hades"};
    if (has("WeaponUpgrade") || has("Hammer") || has("Dagger") || has("Staff") ||
        has("Axe") || has("Torch") || has("Lob") || has("Suit"))
        return {is_fr ? "Dedale" : "Daedalus", "Hammer"};
    if (has("Spell") || has("Selene")) return {"Selene", "Pom"};
    if (has("Keepsake")) return {GetUiStrings(lang).slot_keepsake, "Pom"};
    return {is_fr ? "Olympe" : "Olympus", "Pom"};
}

std::string CleanNpcPortraitId(std::string_view raw) {
    // e.g. "NPC_Zeus_01" -> "Zeus", "ZeusUpgrade" -> "Zeus", "NPC_Hecate_01" -> "Hecate"
    std::string s(raw);
    if (s.starts_with("NPC_"))
        s = s.substr(4);
    const auto us = s.find('_');
    if (us != std::string::npos)
        s.resize(us);
    if (s.ends_with("Upgrade"))
        s.resize(s.size() - 7);
    return s;
}

bool IsTruthyValue(const LuaReader::TValue& v) {
    return !v.IsNil() && !(v.IsBool() && v.val_u64 == 0);
}

std::string LookupResourceIcon(const EdenDsmodHostApi& host, std::uint64_t globals_tbl,
                               std::string_view rid) {
    if (globals_tbl) {
        if (auto rd = LuaReader::GetField(host, globals_tbl, "ResourceData");
            rd && rd->IsTable()) {
            if (auto re = LuaReader::GetField(host, rd->val_u64, rid); re && re->IsTable()) {
                if (auto ip = LuaReader::GetField(host, re->val_u64, "IconPath");
                    ip && ip->IsString()) {
                    if (auto s = LuaReader::ReadString(host, ip->val_u64, 96))
                        return "module:hades2:tex:" + *s;
                }
            }
        }
    }
    if (rid == "MetaCurrency") return "module:hades2:tex:Items\\Resources\\Common\\MetaCurrency";
    if (rid == "Gems") return "module:hades2:tex:GUI\\Icons\\ManaCrystal";
    if (rid == "Money") return "module:hades2:tex:GUI\\Icons\\Currency_Big";
    if (rid == "WeaponPointsRare") return "module:hades2:tex:Items\\Resources\\Common\\WeaponPointsRare";
    if (rid == "MetaCardPointsCommon") return "module:hades2:tex:Items\\Resources\\Common\\MetaCardPointsCommon";
    if (rid == "MemPointsCommon") return "module:hades2:tex:Items\\Resources\\Common\\MemPointsCommon";
    return "module:hades2:tex:GUI\\Icons\\ManaCrystal";
}

} // namespace

bool Reader::HandleAction(const char* action, std::int64_t argument) {
    if (!action)
        return false;
    std::string_view act(action);
    if (act == "codex_cat") {
        codex_cat_ = static_cast<int>(argument) % 4;
        if (codex_cat_ < 0)
            codex_cat_ += 4;
        codex_page_ = 0;
        force_resample_ = true;
        return true;
    }
    if (act == "codex_prev") {
        if (codex_page_ > 0)
            --codex_page_;
        force_resample_ = true;
        return true;
    }
    if (act == "codex_next") {
        ++codex_page_;
        force_resample_ = true;
        return true;
    }
    if (act == "boons_prev") {
        if (boons_page_ > 0)
            --boons_page_;
        force_resample_ = true;
        return true;
    }
    if (act == "boons_next") {
        ++boons_page_;
        force_resample_ = true;
        return true;
    }
    if (act == "boons_select") {
        boons_sel_ = static_cast<int>(std::max<std::int64_t>(0, argument));
        force_resample_ = true;
        return true;
    }
    if (act == "rel_prev") {
        if (rel_page_ > 0)
            --rel_page_;
        force_resample_ = true;
        return true;
    }
    if (act == "rel_next") {
        ++rel_page_;
        force_resample_ = true;
        return true;
    }
    if (act == "inv_cat") {
        inv_cat_ = static_cast<int>(argument) % 4;
        if (inv_cat_ < 0)
            inv_cat_ += 4;
        inv_page_ = 0;
        force_resample_ = true;
        return true;
    }
    if (act == "inv_prev") {
        if (inv_page_ > 0)
            --inv_page_;
        force_resample_ = true;
        return true;
    }
    if (act == "inv_next") {
        ++inv_page_;
        force_resample_ = true;
        return true;
    }
    if (act == "arcana_prev") {
        if (arcana_page_ > 0)
            --arcana_page_;
        arcana_sel_ = 0;
        force_resample_ = true;
        return true;
    }
    if (act == "arcana_next") {
        ++arcana_page_;
        arcana_sel_ = 0;
        force_resample_ = true;
        return true;
    }
    if (act == "arcana_select") {
        arcana_sel_ = static_cast<int>(std::max<std::int64_t>(0, argument));
        force_resample_ = true;
        return true;
    }
    if (act == "fates_select") {
        fates_sel_ = static_cast<int>(std::max<std::int64_t>(0, argument));
        force_resample_ = true;
        return true;
    }
    if (act == "weapons_select") {
        weapons_sel_ = static_cast<int>(std::max<std::int64_t>(0, argument));
        weapon_aspect_sel_ = 0;
        force_resample_ = true;
        return true;
    }
    if (act == "weapon_aspect_select") {
        weapon_aspect_sel_ = std::clamp<int>(static_cast<int>(argument), 0, 3);
        force_resample_ = true;
        return true;
    }
    if (act == "familiars_select") {
        familiars_sel_ = static_cast<int>(std::max<std::int64_t>(0, argument));
        familiar_upg_sel_ = 0;
        force_resample_ = true;
        return true;
    }
    if (act == "familiar_upg_select") {
        familiar_upg_sel_ = std::clamp<int>(static_cast<int>(argument), 0, 2);
        force_resample_ = true;
        return true;
    }
    if (act == "codex_select") {
        codex_sel_ = static_cast<int>(std::max<std::int64_t>(0, argument));
        force_resample_ = true;
        return true;
    }
    if (act == "duos_select_ready") {
        duo_sel_near_ = 0;
        duo_sel_ = static_cast<int>(std::max<std::int64_t>(0, argument));
        force_resample_ = true;
        return true;
    }
    if (act == "duos_select_near") {
        duo_sel_near_ = 1;
        duo_sel_ = static_cast<int>(std::max<std::int64_t>(0, argument));
        force_resample_ = true;
        return true;
    }
    if (act == "bridge_harvest") {
        pending_bridge_cmd_ = 1;
        pending_bridge_arg1_ = 0;
        pending_bridge_arg2_ = 0;
        force_resample_ = true;
        return true;
    }
    if (act == "bridge_plant") {
        const int slot = static_cast<int>(argument);
        if (slot >= 0 && slot < 10 && visible_seed_ids_[slot] > 0) {
            pending_bridge_cmd_ = 2;
            pending_bridge_arg1_ = 0;
            pending_bridge_arg2_ = visible_seed_ids_[slot];
            force_resample_ = true;
        }
        return true;
    }
    if (act == "bridge_claim_fates") {
        pending_bridge_cmd_ = 3;
        pending_bridge_arg1_ = 0;
        pending_bridge_arg2_ = 0;
        force_resample_ = true;
        return true;
    }
    if (act == "bridge_equip_weapon") {
        pending_bridge_cmd_ = 4;
        pending_bridge_arg1_ = weapons_sel_ + 1;
        pending_bridge_arg2_ = weapon_aspect_sel_ + 1;
        force_resample_ = true;
        return true;
    }
    if (act == "bridge_equip_familiar") {
        pending_bridge_cmd_ = 5;
        pending_bridge_arg1_ = familiars_sel_ + 1;
        pending_bridge_arg2_ = 0;
        force_resample_ = true;
        return true;
    }
    if (act == "keepsake_select") {
        keepsake_sel_ = static_cast<int>(std::max<std::int64_t>(0, argument));
        force_resample_ = true;
        return true;
    }
    if (act == "bridge_equip_keepsake") {
        if (keepsake_sel_ >= 0 && keepsake_sel_ < 33 && visible_keepsake_ids_[keepsake_sel_] > 0) {
            pending_bridge_cmd_ = 6;
            pending_bridge_arg1_ = visible_keepsake_ids_[keepsake_sel_];
            pending_bridge_arg2_ = 0;
            force_resample_ = true;
        }
        return true;
    }
    if (act == "bridge_toggle_arcana") {
        if (selected_arcana_id_ > 0) {
            pending_bridge_cmd_ = 7;
            pending_bridge_arg1_ = selected_arcana_id_;
            pending_bridge_arg2_ = 0;
            force_resample_ = true;
        }
        return true;
    }
    if (act == "incant_select") {
        incant_sel_ = static_cast<int>(std::max<std::int64_t>(0, argument));
        force_resample_ = true;
        return true;
    }
    if (act == "broker_cat") {
        broker_cat_ = std::clamp<int>(static_cast<int>(argument), 0, 3);
        broker_sel_ = 0;
        force_resample_ = true;
        return true;
    }
    if (act == "broker_select") {
        broker_sel_ = static_cast<int>(std::max<std::int64_t>(0, argument));
        force_resample_ = true;
        return true;
    }
    if (act == "mailbox_select") {
        mailbox_sel_ = static_cast<int>(std::max<std::int64_t>(0, argument));
        force_resample_ = true;
        return true;
    }
    if (act == "bridge_buy_incant") {
        if (incant_sel_ >= 0 && incant_sel_ < 40 && visible_incant_ids_[incant_sel_] > 0) {
            pending_bridge_cmd_ = 8;
            pending_bridge_arg1_ = visible_incant_ids_[incant_sel_];
            pending_bridge_arg2_ = 0;
            force_resample_ = true;
        }
        return true;
    }
    if (act == "bridge_buy_broker") {
        if (broker_sel_ >= 0 && broker_sel_ < 20 && visible_broker_ids_[broker_sel_] > 0) {
            pending_bridge_cmd_ = 9;
            pending_bridge_arg1_ = visible_broker_ids_[broker_sel_];
            pending_bridge_arg2_ = broker_cat_ + 1;
            force_resample_ = true;
        }
        return true;
    }
    if (act == "bridge_order_mailbox") {
        if (mailbox_sel_ >= 0 && mailbox_sel_ < 10 && visible_mailbox_ids_[mailbox_sel_] > 0) {
            pending_bridge_cmd_ = 10;
            pending_bridge_arg1_ = visible_mailbox_ids_[mailbox_sel_];
            pending_bridge_arg2_ = 0;
            force_resample_ = true;
        }
        return true;
    }
    if (act == "bridge_claim_mailbox") {
        pending_bridge_cmd_ = 11;
        pending_bridge_arg1_ = 0;
        pending_bridge_arg2_ = 0;
        force_resample_ = true;
        return true;
    }
    return false;
}

void Reader::DetectLanguage(const EdenDsmodHostApi& host) {
    if (!cached_globals_)
        return;
    std::string detected;
    // 1. Exact live language from Hades II's GetLanguage({}) via optional RomFS bridge mailbox
    if (auto mb = LuaReader::GetField(host, cached_globals_, "DSModMailbox");
        mb && mb->IsTable() && mb->val_u64) {
        if (auto lv = LuaReader::GetField(host, mb->val_u64, "lang"); lv && lv->IsNumber()) {
            const int idx = static_cast<int>(RoundI64(lv->AsNumber()));
            if (idx >= 1 && idx <= 15)
                detected = LangCodeFromIndex(idx);
        }
    }
    // 2. Fallback: probe ConfigOptionCache.Language / SessionState.Language if present
    if (detected.empty()) {
        for (const char* tbl_name : {"ConfigOptionCache", "SessionState"}) {
            if (auto t = LuaReader::GetField(host, cached_globals_, tbl_name);
                t && t->IsTable() && t->val_u64) {
                if (auto lv = LuaReader::GetField(host, t->val_u64, "Language");
                    lv && lv->IsString()) {
                    if (auto s = LuaReader::ReadString(host, lv->val_u64, 16); s && !s->empty()) {
                        detected = LangCodeFromIndex(LangIndexFromCode(*s));
                        break;
                    }
                }
            }
        }
    }
    if (!detected.empty() && detected != active_lang_) {
        active_lang_ = detected;
        codex_index_built_ = false;
        codex_items_.clear();
        force_resample_ = true;
    }
}

void Reader::PublishUiStrings(const EdenDsmodHostApi& host) {
    if (!host.publish_text)
        return;
    const auto& u = GetUiStrings(active_lang_);
    host.publish_text(host.userdata, "ui.lang", active_lang_.c_str());
    host.publish_text(host.userdata, "ui.dock_run", u.dock_run);
    host.publish_text(host.userdata, "ui.dock_boons", u.dock_boons);
    host.publish_text(host.userdata, "ui.dock_altar", u.dock_altar);
    host.publish_text(host.userdata, "ui.dock_grimoire", u.dock_grimoire);
    host.publish_text(host.userdata, "ui.tab_boons", u.tab_boons);
    host.publish_text(host.userdata, "ui.tab_duos", u.tab_duos);
    host.publish_text(host.userdata, "ui.tab_vows", u.tab_vows);
    host.publish_text(host.userdata, "ui.tab_pins", u.tab_pins);
    host.publish_text(host.userdata, "ui.tab_records", u.tab_records);
    host.publish_text(host.userdata, "ui.tab_arcana", u.tab_arcana);
    host.publish_text(host.userdata, "ui.tab_weapons", u.tab_weapons);
    host.publish_text(host.userdata, "ui.tab_familiars", u.tab_familiars);
    host.publish_text(host.userdata, "ui.tab_cauldron", u.tab_cauldron);
    host.publish_text(host.userdata, "ui.tab_market", u.tab_market);
    host.publish_text(host.userdata, "ui.tab_garden", u.tab_garden);
    host.publish_text(host.userdata, "ui.tab_codex", u.tab_codex);
    host.publish_text(host.userdata, "ui.tab_relations", u.tab_relations);
    host.publish_text(host.userdata, "ui.tab_fates", u.tab_fates);
    host.publish_text(host.userdata, "ui.tab_inv", u.tab_inv);
    host.publish_text(host.userdata, "ui.title_run", u.title_run);
    host.publish_text(host.userdata, "ui.title_boons", u.title_boons);
    host.publish_text(host.userdata, "ui.title_duos", u.title_duos);
    host.publish_text(host.userdata, "ui.title_vows", u.title_vows);
    host.publish_text(host.userdata, "ui.title_pins", u.title_pins);
    host.publish_text(host.userdata, "ui.title_records", u.title_records);
    host.publish_text(host.userdata, "ui.title_choice", u.title_choice);
    host.publish_text(host.userdata, "ui.title_hex", u.title_hex);
    host.publish_text(host.userdata, "ui.title_boon_detail", u.title_boon_detail);
    host.publish_text(host.userdata, "ui.title_duo_detail", u.title_duo_detail);
    host.publish_text(host.userdata, "ui.title_arcana", u.title_arcana);
    host.publish_text(host.userdata, "ui.title_weapons", u.title_weapons);
    host.publish_text(host.userdata, "ui.title_weapon_detail", u.title_weapon_detail);
    host.publish_text(host.userdata, "ui.title_familiars", u.title_familiars);
    host.publish_text(host.userdata, "ui.title_familiar_detail", u.title_familiar_detail);
    host.publish_text(host.userdata, "ui.title_cauldron", u.title_cauldron);
    host.publish_text(host.userdata, "ui.title_market", u.title_market);
    host.publish_text(host.userdata, "ui.title_garden", u.title_garden);
    host.publish_text(host.userdata, "ui.title_codex", u.title_codex);
    host.publish_text(host.userdata, "ui.title_codex_detail", u.title_codex_detail);
    host.publish_text(host.userdata, "ui.title_relations", u.title_relations);
    host.publish_text(host.userdata, "ui.title_fates", u.title_fates);
    host.publish_text(host.userdata, "ui.title_fates_detail", u.title_fates_detail);
    host.publish_text(host.userdata, "ui.title_inv", u.title_inv);
    host.publish_text(host.userdata, "ui.title_keepsake", u.title_keepsake);
    host.publish_text(host.userdata, "ui.boot_subtitle", u.boot_subtitle);
    host.publish_text(host.userdata, "ui.boot_build_lbl", u.boot_build_lbl);
    host.publish_text(host.userdata, "ui.boot_mod_lbl", u.boot_mod_lbl);
    host.publish_text(host.userdata, "ui.boot_romfs_lbl", u.boot_romfs_lbl);
    host.publish_text(host.userdata, "ui.boot_bridge_lbl", u.boot_bridge_lbl);
    host.publish_text(host.userdata, "ui.boot_compat", u.boot_compat);
    host.publish_text(host.userdata, "ui.boot_active", u.boot_active);
    host.publish_text(host.userdata, "ui.boot_open_btn", u.boot_open_btn);
    host.publish_text(host.userdata, "ui.life", u.life);
    host.publish_text(host.userdata, "ui.magic", u.magic);
    host.publish_text(host.userdata, "ui.weapon_lbl", u.weapon_lbl);
    host.publish_text(host.userdata, "ui.hex_lbl", u.hex_lbl);
    host.publish_text(host.userdata, "ui.keepsake_lbl", u.keepsake_lbl);
    host.publish_text(host.userdata, "ui.familiar_lbl", u.familiar_lbl);
    host.publish_text(host.userdata, "ui.doors_lbl", u.doors_lbl);
    host.publish_text(host.userdata, "ui.no_doors", u.no_doors);
    host.publish_text(host.userdata, "ui.back", u.back);
    host.publish_text(host.userdata, "ui.detail", u.detail);
    host.publish_text(host.userdata, "ui.in_room", u.in_room);
    host.publish_text(host.userdata, "ui.room_bonuses", u.room_bonuses);
    host.publish_text(host.userdata, "ui.no_bonuses", u.no_bonuses);
    host.publish_text(host.userdata, "ui.avail", u.avail);
    host.publish_text(host.userdata, "ui.collected", u.collected);
    host.publish_text(host.userdata, "ui.at_crossroads", u.at_crossroads);
    host.publish_text(host.userdata, "ui.selene_talents", u.selene_talents);
    host.publish_text(host.userdata, "ui.hex_talents_lbl", u.hex_talents_lbl);
    host.publish_text(host.userdata, "ui.no_hex_talents", u.no_hex_talents);
    host.publish_text(host.userdata, "ui.choice_lbl", u.choice_lbl);
    host.publish_text(host.userdata, "ui.no_choice", u.no_choice);
    host.publish_text(host.userdata, "ui.back_run", u.back_run);
    host.publish_text(host.userdata, "ui.boons_lbl", u.boons_lbl);
    host.publish_text(host.userdata, "ui.inspect_large", u.inspect_large);
    host.publish_text(host.userdata, "ui.back_boons", u.back_boons);
    host.publish_text(host.userdata, "ui.duos_ready", u.duos_ready);
    host.publish_text(host.userdata, "ui.duos_near", u.duos_near);
    host.publish_text(host.userdata, "ui.duos_tap_hint", u.duos_tap_hint);
    host.publish_text(host.userdata, "ui.duos_all_ready", u.duos_all_ready);
    host.publish_text(host.userdata, "ui.duos_prereqs_btn", u.duos_prereqs_btn);
    host.publish_text(host.userdata, "ui.duos_prereqs_lbl", u.duos_prereqs_lbl);
    host.publish_text(host.userdata, "ui.back_duos", u.back_duos);
    host.publish_text(host.userdata, "ui.total_fear", u.total_fear);
    host.publish_text(host.userdata, "ui.active_vows", u.active_vows);
    host.publish_text(host.userdata, "ui.no_vows", u.no_vows);
    host.publish_text(host.userdata, "ui.active_pins", u.active_pins);
    host.publish_text(host.userdata, "ui.ready_to_craft", u.ready_to_craft);
    host.publish_text(host.userdata, "ui.no_pins", u.no_pins);
    host.publish_text(host.userdata, "ui.nights_lbl", u.nights_lbl);
    host.publish_text(host.userdata, "ui.clears_lbl", u.clears_lbl);
    host.publish_text(host.userdata, "ui.best_time_lbl", u.best_time_lbl);
    host.publish_text(host.userdata, "ui.max_fear_lbl", u.max_fear_lbl);
    host.publish_text(host.userdata, "ui.weapon_records", u.weapon_records);
    host.publish_text(host.userdata, "ui.recent_nights", u.recent_nights);
    host.publish_text(host.userdata, "ui.no_nights", u.no_nights);
    host.publish_text(host.userdata, "ui.grasp_lbl", u.grasp_lbl);
    host.publish_text(host.userdata, "ui.equipped_lbl", u.equipped_lbl);
    host.publish_text(host.userdata, "ui.rank_lbl", u.rank_lbl);
    host.publish_text(host.userdata, "ui.rank_colon", u.rank_colon);
    host.publish_text(host.userdata, "ui.detail_levels", u.detail_levels);
    host.publish_text(host.userdata, "ui.equip_hub", u.equip_hub);
    host.publish_text(host.userdata, "ui.back_weapons", u.back_weapons);
    host.publish_text(host.userdata, "ui.weapon_tiers_lbl", u.weapon_tiers_lbl);
    host.publish_text(host.userdata, "ui.back_familiars", u.back_familiars);
    host.publish_text(host.userdata, "ui.familiar_tiers_lbl", u.familiar_tiers_lbl);
    host.publish_text(host.userdata, "ui.unlocked_keepsakes", u.unlocked_keepsakes);
    host.publish_text(host.userdata, "ui.no_keepsakes", u.no_keepsakes);
    host.publish_text(host.userdata, "ui.selected_keepsake", u.selected_keepsake);
    host.publish_text(host.userdata, "ui.currently_equipped", u.currently_equipped);
    host.publish_text(host.userdata, "ui.next_tier_equipped", u.next_tier_equipped);
    host.publish_text(host.userdata, "ui.equip_keepsake_hub", u.equip_keepsake_hub);
    host.publish_text(host.userdata, "ui.garden_plots", u.garden_plots);
    host.publish_text(host.userdata, "ui.no_plots", u.no_plots);
    host.publish_text(host.userdata, "ui.seeds_avail", u.seeds_avail);
    host.publish_text(host.userdata, "ui.no_seeds", u.no_seeds);
    host.publish_text(host.userdata, "ui.harvest_ready", u.harvest_ready);
    host.publish_text(host.userdata, "ui.tap_seed_plant", u.tap_seed_plant);
    host.publish_text(host.userdata, "ui.incant_avail", u.incant_avail);
    host.publish_text(host.userdata, "ui.no_incant", u.no_incant);
    host.publish_text(host.userdata, "ui.resources_req", u.resources_req);
    host.publish_text(host.userdata, "ui.cast_incant_hub", u.cast_incant_hub);
    host.publish_text(host.userdata, "ui.ready_short", u.ready_short);
    host.publish_text(host.userdata, "ui.broker_title", u.broker_title);
    host.publish_text(host.userdata, "ui.charon_orders", u.charon_orders);
    host.publish_text(host.userdata, "ui.no_broker_items", u.no_broker_items);
    host.publish_text(host.userdata, "ui.order_hub", u.order_hub);
    host.publish_text(host.userdata, "ui.claim_btn", u.claim_btn);
    host.publish_text(host.userdata, "ui.cat_resources", u.cat_resources);
    host.publish_text(host.userdata, "ui.cat_offerings", u.cat_offerings);
    host.publish_text(host.userdata, "ui.cat_sell", u.cat_sell);
    host.publish_text(host.userdata, "ui.cat_exchange", u.cat_exchange);
    host.publish_text(host.userdata, "ui.all_lbl", u.all_lbl);
    host.publish_text(host.userdata, "ui.olympians", u.olympians);
    host.publish_text(host.userdata, "ui.characters", u.characters);
    host.publish_text(host.userdata, "ui.enemies", u.enemies);
    host.publish_text(host.userdata, "ui.total_lbl", u.total_lbl);
    host.publish_text(host.userdata, "ui.read_large", u.read_large);
    host.publish_text(host.userdata, "ui.back_codex", u.back_codex);
    host.publish_text(host.userdata, "ui.bonds_lbl", u.bonds_lbl);
    host.publish_text(host.userdata, "ui.gifts_lbl", u.gifts_lbl);
    host.publish_text(host.userdata, "ui.empathy_req", u.empathy_req);
    host.publish_text(host.userdata, "ui.active_fates", u.active_fates);
    host.publish_text(host.userdata, "ui.chaos_trial", u.chaos_trial);
    host.publish_text(host.userdata, "ui.no_bounty", u.no_bounty);
    host.publish_text(host.userdata, "ui.claim_fates", u.claim_fates);
    host.publish_text(host.userdata, "ui.detail_conds", u.detail_conds);
    host.publish_text(host.userdata, "ui.back_fates", u.back_fates);
    host.publish_text(host.userdata, "ui.conds_lbl", u.conds_lbl);
    host.publish_text(host.userdata, "ui.items_lbl", u.items_lbl);
    host.publish_text(host.userdata, "ui.cat_currencies", u.cat_currencies);
    host.publish_text(host.userdata, "ui.cat_mining", u.cat_mining);
    host.publish_text(host.userdata, "ui.cat_farming", u.cat_farming);
}

void Reader::EnsureStaticData(const EdenDsmodHostApi& host) {
    DetectLanguage(host);
    if (!catalog_.IsLoaded() || catalog_.LoadedLang() != active_lang_) {
        catalog_.LoadFromRomfs(host, active_lang_);
    }
    if (!codex_index_built_ && catalog_.IsLoaded()) {
        codex_index_built_ = true;
        for (const auto& [id, entry] : catalog_.Entries()) {
            if (!id.starts_with("CodexData_") || !id.ends_with("_01"))
                continue;
            std::string base_id = id.substr(10, id.size() - 13);
            std::string title = catalog_.NameOr(base_id);
            if (title == base_id)
                title = base_id;
            std::string cat = "Personnages";
            if (base_id.find("Zeus") != std::string::npos ||
                base_id.find("Poseidon") != std::string::npos ||
                base_id.find("Athena") != std::string::npos ||
                base_id.find("Aphrodite") != std::string::npos ||
                base_id.find("Apollo") != std::string::npos ||
                base_id.find("Demeter") != std::string::npos ||
                base_id.find("Hephaestus") != std::string::npos ||
                base_id.find("Hestia") != std::string::npos ||
                base_id.find("Hera") != std::string::npos ||
                base_id.find("Hermes") != std::string::npos ||
                base_id.find("Artemis") != std::string::npos ||
                base_id.find("Ares") != std::string::npos ||
                base_id.find("Dionysus") != std::string::npos ||
                base_id.find("Selene") != std::string::npos ||
                base_id.find("Chaos") != std::string::npos) {
                cat = "Dieux";
            } else if (base_id.find("Boss") != std::string::npos ||
                       base_id.find("Guard") != std::string::npos ||
                       base_id.find("Mage") != std::string::npos ||
                       base_id.find("Wisp") != std::string::npos ||
                       base_id.find("Satyr") != std::string::npos ||
                       base_id.find("Automaton") != std::string::npos) {
                cat = "Ennemis";
            }
            std::string desc = CleanSjsonText(entry.display_name);
            std::string icon = "module:hades2:tex:Portraits\\Codex\\CodexPortrait_" + base_id;
            codex_items_.push_back(
                CodexItem{base_id, std::move(title), TruncateUtf8(std::move(desc), 640), cat,
                          std::move(icon)});
        }
        std::sort(codex_items_.begin(), codex_items_.end(),
                  [](const CodexItem& a, const CodexItem& b) { return a.title < b.title; });
    }
    if (!codex_portraits_loaded_ && cached_globals_) {
        if (auto cd = LuaReader::GetField(host, cached_globals_, "CodexData");
            cd && cd->IsTable()) {
            codex_portraits_loaded_ = true;
            LuaReader::ForEachHash(host, cd->val_u64, [&](std::string_view, const LuaReader::TValue& cat_tv) {
                if (!cat_tv.IsTable())
                    return;
                auto entries_tv = LuaReader::GetField(host, cat_tv.val_u64, "Entries");
                if (!entries_tv || !entries_tv->IsTable())
                    return;
                LuaReader::ForEachHash(host, entries_tv->val_u64, [&](std::string_view, const LuaReader::TValue& ent_tv) {
                    if (!ent_tv.IsTable())
                        return;
                    auto img_tv = LuaReader::GetField(host, ent_tv.val_u64, "Image");
                    if (!img_tv || !img_tv->IsString())
                        return;
                    auto img_name = LuaReader::ReadString(host, img_tv->val_u64, 96);
                    if (!img_name || img_name->empty())
                        return;
                    if (auto lines = LuaReader::GetField(host, ent_tv.val_u64, "Entries");
                        lines && lines->IsTable()) {
                        for (const auto& lv : LuaReader::ReadArray(host, lines->val_u64, 4)) {
                            if (!lv.IsTable())
                                continue;
                            if (auto tx = LuaReader::GetField(host, lv.val_u64, "Text");
                                tx && tx->IsString()) {
                                if (auto s = LuaReader::ReadString(host, tx->val_u64, 64)) {
                                    if (s->starts_with("CodexData_") && s->ends_with("_01")) {
                                        std::string bid = s->substr(10, s->size() - 13);
                                        codex_portraits_[bid] = "module:hades2:tex:" + *img_name;
                                    }
                                }
                            }
                        }
                    }
                });
            });
            for (auto& item : codex_items_) {
                if (auto it = codex_portraits_.find(item.id); it != codex_portraits_.end())
                    item.icon = it->second;
            }
        }
    }
    if (!duo_reqs_loaded_ && cached_globals_) {
        if (auto tr = LuaReader::GetField(host, cached_globals_, "TraitRequirements");
            tr && tr->IsTable()) {
            duo_reqs_loaded_ = true;
            LuaReader::ForEachHash(host, tr->val_u64, [&](std::string_view trait_id,
                                                          const LuaReader::TValue& val) {
                if (!val.IsTable() || !val.val_u64)
                    return;
                auto sets_tv = LuaReader::GetField(host, val.val_u64, "OneFromEachSet");
                if (!sets_tv || !sets_tv->IsTable())
                    return;
                DuoRequirement req;
                req.id = std::string(trait_id);
                for (const auto& set_tv : LuaReader::ReadArray(host, sets_tv->val_u64, 8)) {
                    if (!set_tv.IsTable())
                        continue;
                    std::vector<std::string> group;
                    for (const auto& item_tv : LuaReader::ReadArray(host, set_tv.val_u64, 32)) {
                        if (item_tv.IsString()) {
                            if (auto s = LuaReader::ReadString(host, item_tv.val_u64, 64)) {
                                if (*s != "OneFromEachSet" && *s != "OneOf" && !s->empty())
                                    group.push_back(std::move(*s));
                            }
                        }
                    }
                    if (!group.empty())
                        req.sets.push_back(std::move(group));
                }
                if (req.sets.size() >= 2)
                    duo_reqs_.push_back(std::move(req));
            });
        }
    }
}

void Reader::PublishAnimState(const EdenDsmodHostApi& host) {
    if (!host.publish_i64)
        return;
    const double t = static_cast<double>(tick_counter_);
    host.publish_i64(host.userdata, "anim.sel_fx", static_cast<std::int64_t>((tick_counter_ / 4) % 10));
    host.publish_i64(host.userdata, "anim.slot_fx", static_cast<std::int64_t>((tick_counter_ / 4) % 10));
    host.publish_i64(host.userdata, "anim.mel_fx", static_cast<std::int64_t>((tick_counter_ / 5) % 10));
    host.publish_i64(host.userdata, "anim.hex_fx", static_cast<std::int64_t>((tick_counter_ / 4) % 10));
    host.publish_i64(host.userdata, "anim.moon_idx", static_cast<std::int64_t>((tick_counter_ / 120) % 8));
    host.publish_i64(host.userdata, "anim.bob_y",
                     static_cast<std::int64_t>(std::llround(std::sin(t * 0.055) * 400.0)));
    host.publish_i64(host.userdata, "anim.bob_alt",
                     static_cast<std::int64_t>(std::llround(std::cos(t * 0.048) * 350.0)));
    host.publish_i64(host.userdata, "anim.pulse",
                     1000 + static_cast<std::int64_t>(std::llround(std::sin(t * 0.07) * 30.0)));
}

void Reader::Sample(const EdenDsmodHostApi& host) {
    PublishAnimState(host);
    const std::uint32_t cur_tick = tick_counter_++;

    // Publish live pre-game Version & Compatibility Verification status from frame 1
    auto publish_boot = [&](bool lua_ok, bool save_ok, bool bridge_ok) {
        PublishUiStrings(host);
        if (host.publish_i64) {
            host.publish_i64(host.userdata, "boot.game_ready", save_ok ? 1 : 0);
            host.publish_i64(host.userdata, "boot.lua_ok", lua_ok ? 1 : 0);
            host.publish_i64(host.userdata, "boot.romfs_ok", catalog_.IsLoaded() ? 1 : 0);
            host.publish_i64(host.userdata, "boot.bridge_ok", bridge_ok ? 1 : 0);
        }
        if (host.publish_text) {
            char bid_hex[20];
            std::snprintf(bid_hex, sizeof(bid_hex),
                          "%02X%02X%02X%02X%02X%02X%02X%02X",
                          host.build_id[0], host.build_id[1], host.build_id[2], host.build_id[3],
                          host.build_id[4], host.build_id[5], host.build_id[6], host.build_id[7]);
            const char* ver_name =
                (lua_state_offset_ == 0x54FDB20) ? "v1.0.141667 (Update)"
                : (lua_state_offset_ == 0x5505290) ? "v1.0.131248 (Base)"
                                                   : Tr("Version inconnue", "Unknown version");
            char build_buf[80];
            std::snprintf(build_buf, sizeof(build_buf), "%s  -  %s", bid_hex, ver_name);
            host.publish_text(host.userdata, "boot.build_label", build_buf);
            host.publish_text(host.userdata, "boot.mod_version", "v1.0.0  (ABI v1  -  Runtime 25)");
            host.publish_text(host.userdata, "boot.lua_status",
                              lua_ok ? Tr("VM Lua connectee", "Lua VM connected")
                                     : Tr("Initialisation de la VM Lua...", "Initializing Lua VM..."));
            char lang_buf[80];
            if (catalog_.IsLoaded()) {
                std::snprintf(lang_buf, sizeof(lang_buf),
                              Tr("Langue %s  (%zu textes RomFS)", "Language %s  (%zu RomFS texts)"),
                              active_lang_.c_str(), catalog_.Entries().size());
            } else {
                std::snprintf(lang_buf, sizeof(lang_buf), "%s",
                              Tr("Chargement des textes RomFS...", "Loading RomFS texts..."));
            }
            host.publish_text(host.userdata, "boot.lang_status", lang_buf);
            host.publish_text(host.userdata, "boot.bridge_status",
                              bridge_ok ? Tr("Actif (Actions directes Croisee)", "Active (Crossroads direct actions)")
                                        : Tr("Mode Lecture Seule (Pont optionnel)", "Read-Only Mode (Optional bridge)"));
            host.publish_text(host.userdata, "boot.save_status",
                              save_ok ? Tr("Sauvegarde chargee - Lancement...", "Save loaded - Launching...")
                                      : Tr("En attente du chargement de votre partie...", "Waiting for save file to load..."));
        }
    };

    if (!host.main_base || !host.read_memory || !lua_state_offset_) {
        publish_boot(false, false, false);
        return;
    }

    std::uint64_t L = 0;
    if (!LuaReader::Read(host, host.main_base + lua_state_offset_, L) || !L) {
        publish_boot(false, false, false);
        return;
    }

    if (L != cached_lua_state_ || !cached_globals_) {
        cached_lua_state_ = L;
        cached_globals_ = LuaReader::ResolveGlobalsTable(host, host.main_base + lua_state_offset_);
        cached_current_run_ = 0;
        cached_game_state_ = 0;
        duo_reqs_loaded_ = false;
        duo_reqs_.clear();
    }
    if (!cached_globals_) {
        publish_boot(false, false, false);
        return;
    }

    // Refresh CurrentRun and GameState every 30 ticks (~0.5s) because StartNewRun / Load replace them.
    if (!cached_current_run_ || !cached_game_state_ || (cur_tick % 30) == 0) {
        if (auto cr = LuaReader::GetField(host, cached_globals_, "CurrentRun");
            cr && cr->IsTable()) {
            cached_current_run_ = cr->val_u64;
        } else {
            cached_current_run_ = 0;
        }
        if (auto gs = LuaReader::GetField(host, cached_globals_, "GameState");
            gs && gs->IsTable()) {
            cached_game_state_ = gs->val_u64;
        } else {
            cached_game_state_ = 0;
        }
    }

    EnsureStaticData(host);

    bool bridge_present = false;
    if (host.write_memory) {
        if (auto mb = LuaReader::GetField(host, cached_globals_, "DSModMailbox");
            mb && mb->IsTable() && mb->val_u64) {
            bridge_present = true;
        }
    }
    const bool save_loaded = (cached_game_state_ != 0 && cached_current_run_ != 0);
    publish_boot(true, save_loaded, bridge_present);

    if (!logged_once_ && host.log) {
        logged_once_ = true;
        char buf[192];
        std::snprintf(buf, sizeof(buf),
                      "Hades2 DSMod: L=0x%llx _G=0x%llx CurrentRun=0x%llx duos=%zu codex=%zu",
                      static_cast<unsigned long long>(L),
                      static_cast<unsigned long long>(cached_globals_),
                      static_cast<unsigned long long>(cached_current_run_), duo_reqs_.size(),
                      codex_items_.size());
        host.log(host.userdata, EDEN_DSMOD_LOG_INFO, buf);
    }
    if ((cached_current_run_ || cached_game_state_) && !logged_live_ && host.log) {
        logged_live_ = true;
        char buf[192];
        std::snprintf(buf, sizeof(buf),
                      "Hades2 DSMod LIVE: CR=0x%llx GS=0x%llx duos=%zu codex=%zu",
                      static_cast<unsigned long long>(cached_current_run_),
                      static_cast<unsigned long long>(cached_game_state_), duo_reqs_.size(),
                      codex_items_.size());
        host.log(host.userdata, EDEN_DSMOD_LOG_INFO, buf);
    }

    SampleRun(host);
    if ((cur_tick % 6) == 0 || force_resample_) {
        force_resample_ = false;
        cached_i64s_.clear();
        cached_texts_.clear();

        static thread_local Reader* tl_reader = nullptr;
        static thread_local const EdenDsmodHostApi* tl_host = nullptr;
        tl_reader = this;
        tl_host = &host;

        EdenDsmodHostApi cap = host;
        if (host.publish_i64) {
            cap.publish_i64 = [](void* ud, const char* name, std::int64_t val) {
                if (tl_reader && name)
                    tl_reader->cached_i64s_.emplace_back(name, val);
                if (tl_host && tl_host->publish_i64)
                    tl_host->publish_i64(ud, name, val);
            };
        }
        if (host.publish_text) {
            cap.publish_text = [](void* ud, const char* name, const char* val) {
                if (tl_reader && name)
                    tl_reader->cached_texts_.emplace_back(name, val ? val : "");
                if (tl_host && tl_host->publish_text)
                    tl_host->publish_text(ud, name, val);
            };
        }

        PublishUiStrings(cap);
        SampleBoonsAndDuos(cap);
        SampleStuff(cap);
        SampleRelations(cap);
        SampleCodex(cap);
        SampleArcana(cap);
        SampleArmory(cap);
        SampleFates(cap);
        SamplePath(cap);
        SampleCauldronAndMarket(cap);
        SampleVowsPinsRecords(cap);
        SampleUpgradeChoice(cap);
        SampleBridge(cap);
        tl_reader = nullptr;
        tl_host = nullptr;
    } else {
        if (host.publish_i64) {
            for (const auto& [k, v] : cached_i64s_)
                host.publish_i64(host.userdata, k.c_str(), v);
        }
        if (host.publish_text) {
            for (const auto& [k, v] : cached_texts_)
                host.publish_text(host.userdata, k.c_str(), v.c_str());
        }
    }
}

void Reader::SampleRun(const EdenDsmodHostApi& host) {
    if (host.publish_i64)
        host.publish_i64(host.userdata, "run.active", cached_current_run_ ? 1 : 0);
    std::string weapon_raw;
    if (cached_current_run_) {
        if (auto hero = LuaReader::GetField(host, cached_current_run_, "Hero");
            hero && hero->IsTable()) {
            if (auto hp = LuaReader::GetField(host, hero->val_u64, "Health");
                hp && hp->IsNumber() && host.publish_i64) {
                host.publish_i64(host.userdata, "run.health", RoundI64(hp->AsNumber()));
            }
            if (auto hp_max = LuaReader::GetField(host, hero->val_u64, "MaxHealth");
                hp_max && hp_max->IsNumber() && host.publish_i64) {
                host.publish_i64(host.userdata, "run.health_max", RoundI64(hp_max->AsNumber()));
            }
            if (auto mana = LuaReader::GetField(host, hero->val_u64, "Mana");
                mana && mana->IsNumber() && host.publish_i64) {
                host.publish_i64(host.userdata, "run.magic", RoundI64(mana->AsNumber()));
            }
            std::int64_t mana_max_val = 0;
            if (auto mana_max = LuaReader::GetField(host, hero->val_u64, "MaxMana");
                mana_max && mana_max->IsNumber()) {
                mana_max_val = RoundI64(mana_max->AsNumber());
                if (host.publish_i64)
                    host.publish_i64(host.userdata, "run.magic_max", mana_max_val);
            }
            // Primed / Reserved Mana (CurrentRun.Hero.ReserveManaSources)
            double reserved_d = 0.0;
            if (auto rms = LuaReader::GetField(host, hero->val_u64, "ReserveManaSources");
                rms && rms->IsTable()) {
                LuaReader::ForEachHash(host, rms->val_u64,
                                       [&](std::string_view, const LuaReader::TValue& rv) {
                    if (rv.IsNumber() && rv.AsNumber() > 0.0)
                        reserved_d += rv.AsNumber();
                });
            }
            const std::int64_t primed_mana = RoundI64(reserved_d);
            const std::int64_t avail_max = std::max<std::int64_t>(0, mana_max_val - primed_mana);
            if (host.publish_i64) {
                host.publish_i64(host.userdata, "run.magic_primed", primed_mana);
                host.publish_i64(host.userdata, "run.magic_avail_max", avail_max);
            }
            if (host.publish_text) {
                if (primed_mana > 0) {
                    char pbuf[48];
                    if (avail_max <= 0)
                        std::snprintf(pbuf, sizeof(pbuf), "Bloquee (%lld)",
                                      static_cast<long long>(primed_mana));
                    else
                        std::snprintf(pbuf, sizeof(pbuf), "Concentree -%lld (Dispo %lld)",
                                      static_cast<long long>(primed_mana),
                                      static_cast<long long>(avail_max));
                    host.publish_text(host.userdata, "run.magic_primed_txt", pbuf);
                } else {
                    host.publish_text(host.userdata, "run.magic_primed_txt", "");
                }
            }

            // Active Chaos Curse (malus for N encounters -> transforms into Chaos Blessing)
            bool chaos_on = false;
            std::string chaos_name, chaos_rem, chaos_desc, chaos_reward, chaos_icon;
            if (auto traits = LuaReader::GetField(host, hero->val_u64, "Traits");
                traits && traits->IsTable()) {
                for (const auto& tv : LuaReader::ReadArray(host, traits->val_u64, 96)) {
                    if (!tv.IsTable())
                        continue;
                    auto nm = LuaReader::GetField(host, tv.val_u64, "Name");
                    if (!nm || !nm->IsString())
                        continue;
                    auto raw = LuaReader::ReadString(host, nm->val_u64, 64);
                    if (!raw || raw->find("Chaos") == std::string::npos ||
                        raw->find("Curse") == std::string::npos) {
                        continue;
                    }
                    std::int64_t rem_uses = 0;
                    if (auto ru = LuaReader::GetField(host, tv.val_u64, "RemainingUses");
                        ru && ru->IsNumber()) {
                        rem_uses = RoundI64(ru->AsNumber());
                    }
                    if (rem_uses <= 0)
                        continue;
                    chaos_on = true;
                    chaos_name = catalog_.NameOr(*raw);
                    char rbuf[40];
                    std::snprintf(rbuf, sizeof(rbuf),
                                  Tr("%lld combat%s", "%lld encounter%s"),
                                  static_cast<long long>(rem_uses), (rem_uses > 1) ? "s" : "");
                    chaos_rem = rbuf;
                    chaos_icon = "module:hades2:tex:GUI\\Screens\\BoonSelectSymbols\\Chaos";
                    if (auto ic = LuaReader::GetField(host, tv.val_u64, "Icon");
                        ic && ic->IsString()) {
                        if (auto s = LuaReader::ReadString(host, ic->val_u64, 64); s && !s->empty())
                            chaos_icon = "module:hades2:tex:" + *s;
                    }
                    // Extract formatted Curse description using live ExtractData
                    std::uint64_t ed_tbl = 0;
                    if (auto ed = LuaReader::GetField(host, tv.val_u64, "ExtractData");
                        ed && ed->IsTable()) {
                        ed_tbl = ed->val_u64;
                    }
                    std::string cdesc = catalog_.FormatDescription(*raw, [&](std::string_view k) -> std::string {
                        if (k == "ReportedUses")
                            return std::to_string(rem_uses);
                        if (!ed_tbl)
                            return {};
                        if (auto dv = LuaReader::GetField(host, ed_tbl, k)) {
                            if (dv->IsNumber())
                                return std::to_string(RoundI64(dv->AsNumber()));
                            if (dv->IsString()) {
                                if (auto s = LuaReader::ReadString(host, dv->val_u64, 32))
                                    return *s;
                            }
                        }
                        return {};
                    });
                    chaos_desc = TruncateUtf8(CleanSjsonText(cdesc), 120);
                    if (chaos_desc.empty())
                        chaos_desc = Tr("Malus de Chaos actif jusqu'a expiration.", "Chaos Curse active until expiration.");

                    // Upcoming Chaos Blessing from OnExpire.TraitData.Name
                    if (auto oe = LuaReader::GetField(host, tv.val_u64, "OnExpire");
                        oe && oe->IsTable()) {
                        if (auto td = LuaReader::GetField(host, oe->val_u64, "TraitData");
                            td && td->IsTable()) {
                            if (auto tn = LuaReader::GetField(host, td->val_u64, "Name");
                                tn && tn->IsString()) {
                                if (auto s = LuaReader::ReadString(host, tn->val_u64, 64); s && !s->empty())
                                    chaos_reward = std::string(Tr("Bonus ensuite : ", "Next blessing: ")) + catalog_.NameOr(*s);
                            }
                        }
                    }
                    if (chaos_reward.empty())
                        chaos_reward = Tr("Se transforme en Bienfait de Chaos", "Transforms into a Chaos Blessing");
                    break;
                }
            }
            if (host.publish_i64)
                host.publish_i64(host.userdata, "run.chaos_on", chaos_on ? 1 : 0);
            if (host.publish_text && chaos_on) {
                host.publish_text(host.userdata, "run.chaos_name", chaos_name.c_str());
                host.publish_text(host.userdata, "run.chaos_rem", chaos_rem.c_str());
                host.publish_text(host.userdata, "run.chaos_desc", chaos_desc.c_str());
                host.publish_text(host.userdata, "run.chaos_reward", chaos_reward.c_str());
                host.publish_text(host.userdata, "run.chaos_icon", chaos_icon.c_str());
            }

            // Live Elemental Affinities (Earth, Water, Air, Fire, Aether)
            std::int64_t el_earth = 0, el_water = 0, el_air = 0, el_fire = 0, el_aether = 0;
            if (auto elems = LuaReader::GetField(host, hero->val_u64, "Elements");
                elems && elems->IsTable()) {
                auto rd_el = [&](const char* k) -> std::int64_t {
                    if (auto v = LuaReader::GetField(host, elems->val_u64, k); v && v->IsNumber())
                        return std::max<std::int64_t>(0, RoundI64(v->AsNumber()));
                    return 0;
                };
                el_earth = rd_el("Earth");
                el_water = rd_el("Water");
                el_air = rd_el("Air");
                el_fire = rd_el("Fire");
                el_aether = rd_el("Aether");
            }
            if (host.publish_i64) {
                host.publish_i64(host.userdata, "elem.earth", el_earth);
                host.publish_i64(host.userdata, "elem.water", el_water);
                host.publish_i64(host.userdata, "elem.air", el_air);
                host.publish_i64(host.userdata, "elem.fire", el_fire);
                host.publish_i64(host.userdata, "elem.aether", el_aether);
            }

            // Death Defiances (CurrentRun.Hero.LastStands array length)
            std::int64_t last_stands = 0;
            if (auto ls = LuaReader::GetField(host, hero->val_u64, "LastStands");
                ls && ls->IsTable()) {
                for (const auto& lv : LuaReader::ReadArray(host, ls->val_u64, 16)) {
                    if (lv.IsTable())
                        ++last_stands;
                }
            }
            if (host.publish_i64)
                host.publish_i64(host.userdata, "run.last_stands", last_stands);

            // Live Selene Hex & Unlocked Talents (CurrentRun.Hero.SlottedSpell.Talents)
            bool hex_on = false;
            std::string hex_name, hex_desc;
            struct HexTalentRow {
                std::string name;
                std::string desc;
                std::string icon;
            };
            std::vector<HexTalentRow> hex_talents;
            if (auto sp = LuaReader::GetField(host, hero->val_u64, "SlottedSpell");
                sp && sp->IsTable()) {
                std::string sp_id;
                if (auto tn = LuaReader::GetField(host, sp->val_u64, "TraitName"); tn && tn->IsString()) {
                    if (auto s = LuaReader::ReadString(host, tn->val_u64, 64))
                        sp_id = *s;
                }
                if (sp_id.empty()) {
                    if (auto nm = LuaReader::GetField(host, sp->val_u64, "Name"); nm && nm->IsString()) {
                        if (auto s = LuaReader::ReadString(host, nm->val_u64, 64))
                            sp_id = *s;
                    }
                }
                if (!sp_id.empty()) {
                    hex_on = true;
                    hex_name = catalog_.NameOr(sp_id);
                    hex_desc = TruncateUtf8(CleanSjsonText(catalog_.DescOr(sp_id)), 260);
                    if (hex_desc.empty())
                        hex_desc = Tr("Malefice de Selene actif pendant cette traversee.", "Selene Hex active for this night.");
                }
                std::uint64_t td_tbl = 0;
                if (cached_globals_) {
                    if (auto td = LuaReader::GetField(host, cached_globals_, "TraitData");
                        td && td->IsTable())
                        td_tbl = td->val_u64;
                }
                if (auto tals = LuaReader::GetField(host, sp->val_u64, "Talents");
                    tals && tals->IsTable()) {
                    for (const auto& depth_tv : LuaReader::ReadArray(host, tals->val_u64, 16)) {
                        if (!depth_tv.IsTable())
                            continue;
                        LuaReader::ForEachHashValues(host, depth_tv.val_u64, [&](const LuaReader::TValue& nv) {
                            if (!nv.IsTable())
                                return;
                            auto inv = LuaReader::GetField(host, nv.val_u64, "Invested");
                            if (!inv || !inv->IsBool() || inv->val_u64 == 0)
                                return;
                            auto tnm = LuaReader::GetField(host, nv.val_u64, "Name");
                            if (!tnm || !tnm->IsString())
                                return;
                            auto tid = LuaReader::ReadString(host, tnm->val_u64, 64);
                            if (!tid || tid->empty())
                                return;
                            HexTalentRow tr;
                            tr.name = catalog_.NameOr(*tid);
                            tr.desc = TruncateUtf8(CleanSjsonText(catalog_.DescOr(*tid)), 140);
                            tr.icon = "module:hades2:tex:GUI\\Screens\\BoonIcons\\Selene_27";
                            if (td_tbl) {
                                if (auto te = LuaReader::GetField(host, td_tbl, *tid); te && te->IsTable()) {
                                    if (auto iv = LuaReader::GetField(host, te->val_u64, "Icon");
                                        iv && iv->IsString()) {
                                        if (auto s = LuaReader::ReadString(host, iv->val_u64, 64);
                                            s && !s->empty())
                                            tr.icon = "module:hades2:tex:" + *s;
                                    }
                                }
                            }
                            hex_talents.push_back(std::move(tr));
                        });
                    }
                }
            }
            const int ht_emit = std::min<int>(16, static_cast<int>(hex_talents.size()));
            if (host.publish_i64) {
                host.publish_i64(host.userdata, "hex.on", hex_on ? 1 : 0);
                host.publish_i64(host.userdata, "hex.talents.count", static_cast<std::int64_t>(ht_emit));
            }
            if (host.publish_text && hex_on) {
                host.publish_text(host.userdata, "hex.name", hex_name.c_str());
                host.publish_text(host.userdata, "hex.desc", hex_desc.c_str());
            }
            for (int i = 0; i < ht_emit; ++i) {
                PublishIndexedI64(host, "hex.talents", i, "on", 1);
                PublishIndexedText(host, "hex.talents", i, "name", hex_talents[i].name);
                PublishIndexedText(host, "hex.talents", i, "desc", hex_talents[i].desc);
                PublishIndexedText(host, "hex.talents", i, "icon", hex_talents[i].icon);
            }

            // Live Boss HP / Armor / Phase tracker (from _G.ActiveEnemies)
            bool boss_on = false;
            std::string boss_name, boss_phase;
            std::int64_t boss_hp = 0, boss_hp_max = 0, boss_armor = 0;
            if (cached_globals_) {
                if (auto ae = LuaReader::GetField(host, cached_globals_, "ActiveEnemies");
                    ae && ae->IsTable()) {
                    LuaReader::ForEachHashValues(host, ae->val_u64, [&](const LuaReader::TValue& ev) {
                        if (boss_on || !ev.IsTable())
                            return;
                        auto is_b = [&](const char* k) {
                            auto v = LuaReader::GetField(host, ev.val_u64, k);
                            return v && v->IsBool() && v->val_u64 != 0;
                        };
                        if (!is_b("IsBoss"))
                            return;
                        if (is_b("IsDead"))
                            return;
                        auto hpv = LuaReader::GetField(host, ev.val_u64, "Health");
                        auto mhpv = LuaReader::GetField(host, ev.val_u64, "MaxHealth");
                        if (!hpv || !hpv->IsNumber() || !mhpv || !mhpv->IsNumber())
                            return;
                        const std::int64_t hp = RoundI64(hpv->AsNumber());
                        const std::int64_t mhp = RoundI64(mhpv->AsNumber());
                        if (hp <= 0 || mhp <= 0)
                            return;
                        boss_on = true;
                        boss_hp = hp;
                        boss_hp_max = mhp;
                        if (auto hb = LuaReader::GetField(host, ev.val_u64, "HealthBuffer");
                            hb && hb->IsNumber()) {
                            boss_armor = std::max<std::int64_t>(0, RoundI64(hb->AsNumber()));
                        }
                        if (auto nm = LuaReader::GetField(host, ev.val_u64, "Name");
                            nm && nm->IsString()) {
                            if (auto s = LuaReader::ReadString(host, nm->val_u64, 64))
                                boss_name = catalog_.NameOr(*s);
                        }
                        if (boss_name.empty())
                            boss_name = Tr("Gardien", "Guardian");
                        if (auto ph = LuaReader::GetField(host, ev.val_u64, "CurrentPhase");
                            ph && ph->IsNumber()) {
                            boss_phase = "Phase " + std::to_string(RoundI64(ph->AsNumber()));
                        } else if (boss_armor > 0) {
                            boss_phase = std::string(Tr("Armure : ", "Armor: ")) + std::to_string(boss_armor);
                        }
                    });
                }
            }
            if (host.publish_i64) {
                host.publish_i64(host.userdata, "run.boss_on", boss_on ? 1 : 0);
                host.publish_i64(host.userdata, "run.boss_hp", boss_hp);
                host.publish_i64(host.userdata, "run.boss_hp_max", boss_hp_max);
                host.publish_i64(host.userdata, "run.boss_armor", boss_armor);
            }
            if (host.publish_text && boss_on) {
                host.publish_text(host.userdata, "run.boss_name", boss_name.c_str());
                host.publish_text(host.userdata, "run.boss_phase", boss_phase.c_str());
            }
            if (auto weapons = LuaReader::GetField(host, hero->val_u64, "Weapons");
                weapons && weapons->IsTable() && host.publish_text) {
                static constexpr const char* kPrimaryWeapons[]{
                    "WeaponStaffSwing",
                    "WeaponDagger",
                    "WeaponTorch",
                    "WeaponAxe",
                    "WeaponLob",
                    "WeaponSuit",
                };
                for (const char* pw : kPrimaryWeapons) {
                    if (auto wv = LuaReader::GetField(host, weapons->val_u64, pw);
                        wv && !(wv->IsNil() || (wv->IsBool() && wv->val_u64 == 0))) {
                        weapon_raw = pw;
                        break;
                    }
                }
            }
            if (weapon_raw.empty() && cached_game_state_) {
                if (auto lw = LuaReader::GetField(host, cached_game_state_, "LastWeapon");
                    lw && lw->IsString()) {
                    if (auto s = LuaReader::ReadString(host, lw->val_u64, 48))
                        weapon_raw = *s;
                }
            }
            if (host.publish_text) {
                if (!weapon_raw.empty()) {
                    std::string tr = TranslateWeaponForLang(weapon_raw, active_lang_, catalog_);
                    host.publish_text(host.userdata, "run.weapon", tr.c_str());
                    const char* wicon = "module:hades2:tex:GUI\\Screens\\CosmeticIcons\\cosmetic_deckWeapons";
                    if (weapon_raw == "WeaponStaffSwing") wicon = "module:hades2:tex:Portraits\\Codex\\CodexPortrait_WeaponStaff";
                    else if (weapon_raw == "WeaponDagger") wicon = "module:hades2:tex:Portraits\\Codex\\CodexPortrait_WeaponDagger";
                    else if (weapon_raw == "WeaponTorch") wicon = "module:hades2:tex:Portraits\\Codex\\CodexPortrait_WeaponTorch";
                    else if (weapon_raw == "WeaponAxe") wicon = "module:hades2:tex:Portraits\\Codex\\CodexPortrait_WeaponAxe";
                    else if (weapon_raw == "WeaponLob") wicon = "module:hades2:tex:Portraits\\Codex\\CodexPortrait_WeaponLob";
                    else if (weapon_raw == "WeaponSuit") wicon = "module:hades2:tex:Portraits\\Codex\\CodexPortrait_WeaponSuit";
                    host.publish_text(host.userdata, "run.weapon_icon", wicon);
                } else {
                    host.publish_text(host.userdata, "run.weapon", Tr("Aucune arme", "No arm"));
                }
            }
            // Selene Hex (SlottedSpell)
            if (auto sp = LuaReader::GetField(host, hero->val_u64, "SlottedSpell");
                sp && sp->IsTable() && host.publish_text) {
                if (auto nm = LuaReader::GetField(host, sp->val_u64, "Name");
                    nm && nm->IsString()) {
                    if (auto s = LuaReader::ReadString(host, nm->val_u64, 64)) {
                        host.publish_text(host.userdata, "run.spell", catalog_.NameOr(*s).c_str());
                    }
                }
            } else if (host.publish_text) {
                host.publish_text(host.userdata, "run.spell", Tr("Aucun malefice", "No hex"));
            }
        }

        if (auto sc = LuaReader::GetField(host, cached_current_run_, "SpellCharge");
            sc && sc->IsNumber() && host.publish_i64) {
            host.publish_i64(host.userdata, "run.spell_charge", RoundI64(sc->AsNumber()));
        }

        if (auto gt = LuaReader::GetField(host, cached_current_run_, "GameplayTime");
            gt && gt->IsNumber()) {
            const std::int64_t secs = RoundI64(gt->AsNumber());
            if (host.publish_i64)
                host.publish_i64(host.userdata, "run.time_seconds", secs);
            if (host.publish_text) {
                char tbuf[24];
                std::snprintf(tbuf, sizeof(tbuf), "%02lld:%02lld",
                              static_cast<long long>(secs / 60),
                              static_cast<long long>(secs % 60));
                host.publish_text(host.userdata, "run.time_text", tbuf);
            }
        }

        if (auto rs = LuaReader::GetPath(host, cached_current_run_, {"CurrentRoom", "RoomSetName"});
            rs && rs->IsString() && host.publish_text) {
            if (auto code = LuaReader::ReadString(host, rs->val_u64, 32)) {
                std::string tr = TranslateBiomeForLang(*code, active_lang_, catalog_);
                host.publish_text(host.userdata, "run.biome", tr.c_str());
            }
        }
    } else if (host.publish_text) {
        host.publish_text(host.userdata, "run.biome", GetUiStrings(active_lang_).at_crossroads);
        host.publish_text(host.userdata, "run.weapon", GetUiStrings(active_lang_).at_crossroads);
        host.publish_text(host.userdata, "run.spell", "-");
    }

    if (auto enemies = LuaReader::GetField(host, cached_globals_, "ActiveEnemies");
        enemies && enemies->IsTable() && host.publish_i64) {
        host.publish_i64(host.userdata, "run.enemies_left",
                         LuaReader::CountTableEntries(host, enemies->val_u64));
    }

    if (cached_game_state_) {
        if (!weapon_raw.empty() && host.publish_text) {
            if (auto lwu = LuaReader::GetPath(host, cached_game_state_,
                                              {"LastWeaponUpgradeName", weapon_raw});
                lwu && lwu->IsString()) {
                if (auto asp = LuaReader::ReadString(host, lwu->val_u64, 64))
                    host.publish_text(host.userdata, "run.aspect", catalog_.NameOr(*asp).c_str());
            }
        }
        if (auto fear = LuaReader::GetField(host, cached_game_state_, "SpentShrinePointsCache");
            fear && fear->IsNumber() && host.publish_i64) {
            host.publish_i64(host.userdata, "run.warmth", RoundI64(fear->AsNumber()));
        }
        if (auto res = LuaReader::GetField(host, cached_game_state_, "Resources");
            res && res->IsTable() && host.publish_i64) {
            if (auto v = LuaReader::GetField(host, res->val_u64, "Money"); v && v->IsNumber())
                host.publish_i64(host.userdata, "run.obols", RoundI64(v->AsNumber()));
            if (auto v = LuaReader::GetField(host, res->val_u64, "MetaCurrency");
                v && v->IsNumber())
                host.publish_i64(host.userdata, "run.bones", RoundI64(v->AsNumber()));
            if (auto v = LuaReader::GetField(host, res->val_u64, "Gems"); v && v->IsNumber())
                host.publish_i64(host.userdata, "run.gems", RoundI64(v->AsNumber()));
            if (auto v = LuaReader::GetField(host, res->val_u64, "MetaCardPointsCommon"); v && v->IsNumber())
                host.publish_i64(host.userdata, "run.ashes", RoundI64(v->AsNumber()));
            if (auto v = LuaReader::GetField(host, res->val_u64, "MemPointsCommon"); v && v->IsNumber())
                host.publish_i64(host.userdata, "run.psyche", RoundI64(v->AsNumber()));
        }
    }
}

const char* RaritySlotPlaque(std::string_view r) {
    if (r == "Rare") return "module:hades2:tex:GUI\\Screens\\BoonSelect\\BoonSlot_Rare";
    if (r == "Epic") return "module:hades2:tex:GUI\\Screens\\BoonSelect\\BoonSlot_Epic";
    if (r == "Heroic") return "module:hades2:tex:GUI\\Screens\\BoonSelect\\BoonSlot_Heroic";
    if (r == "Duo") return "module:hades2:tex:GUI\\Screens\\BoonSelect\\BoonSlot_Duo";
    if (r == "Legendary") return "module:hades2:tex:GUI\\Screens\\BoonSelect\\BoonSlot_Legendary";
    return "module:hades2:tex:GUI\\Screens\\BoonSelect\\BoonSlot_Common";
}

const char* RarityFrameSlug(std::string_view r, std::string_view god_symbol) {
    if (god_symbol == "Hammer") return "special_hammer";
    if (r == "Rare") return "rare";
    if (r == "Epic") return "epic";
    if (r == "Heroic") return "heroic";
    if (r == "Duo") return "duo";
    if (r == "Legendary") return "legendary";
    return "common";
}

bool IsTrueBoolField(const EdenDsmodHostApi& host, std::uint64_t tbl, const char* key) {
    auto v = LuaReader::GetField(host, tbl, key);
    return v && v->IsBool() && v->val_u64 != 0;
}

std::uint64_t FindReportSourceTable(const EdenDsmodHostApi& host, std::uint64_t tbl,
                                    std::string_view report_key, int depth = 0,
                                    double* out_const = nullptr) {
    if (!tbl || depth > 4)
        return 0;
    if (depth == 0) {
        if (auto direct = LuaReader::GetField(host, tbl, report_key); direct && direct->IsTable())
            return direct->val_u64;
    }
    if (auto rv = LuaReader::GetField(host, tbl, "ReportValues"); rv && rv->IsTable()) {
        if (auto field_tv = LuaReader::GetField(host, rv->val_u64, report_key);
            field_tv && field_tv->IsString()) {
            if (auto field_name = LuaReader::ReadString(host, field_tv->val_u64, 48)) {
                if (auto sub = LuaReader::GetField(host, tbl, *field_name)) {
                    if (sub->IsTable())
                        return sub->val_u64;
                    if (sub->IsNumber()) {
                        if (out_const)
                            *out_const = sub->AsNumber();
                        return tbl;
                    }
                }
                if (auto bv = LuaReader::GetField(host, tbl, "BaseValue"); bv && bv->IsNumber())
                    return tbl;
            }
        }
    }
    std::uint64_t found = 0;
    LuaReader::ForEachHash(host, tbl, [&](std::string_view k, const LuaReader::TValue& val) {
        if (found || !val.IsTable() || k == "ReportValues" || k == "ExtractValues" ||
            k == "ExtractData" || k == "RarityLevels")
            return;
        found = FindReportSourceTable(host, val.val_u64, report_key, depth + 1, out_const);
    });
    if (!found) {
        for (const auto& av : LuaReader::ReadArray(host, tbl, 8)) {
            if (!av.IsTable())
                continue;
            found = FindReportSourceTable(host, av.val_u64, report_key, depth + 1, out_const);
            if (found)
                break;
        }
    }
    return found;
}

std::string FormatStatNumber(double val, std::string_view fmt) {
    char buf[48];
    const long long iv = static_cast<long long>(std::llround(val));
    if (fmt == "PercentDelta") {
        std::snprintf(buf, sizeof(buf), "%+lld%%", iv);
    } else if (fmt == "Percent" || fmt == "PercentOfBase" ||
               fmt == "TotalHeroTraitValuePercent" || fmt == "NegativePercentDelta") {
        std::snprintf(buf, sizeof(buf), "%lld%%", iv);
    } else if (std::abs(val - static_cast<double>(iv)) > 0.05 && std::abs(val) < 20.0) {
        std::snprintf(buf, sizeof(buf), "%.1f", val);
    } else {
        std::snprintf(buf, sizeof(buf), "%lld", iv);
    }
    return buf;
}

double ReadTraitRankMultiplier(const EdenDsmodHostApi& host, std::uint64_t td_ent, int rank) {
    static constexpr const char* kRankRarityKeys[5]{"Common", "Rare", "Epic", "Heroic", "Legendary"};
    double mult = 1.0;
    if (td_ent && rank >= 1) {
        if (auto rl = LuaReader::GetField(host, td_ent, "RarityLevels"); rl && rl->IsTable()) {
            const char* rk = kRankRarityKeys[std::clamp(rank - 1, 0, 4)];
            if (auto re = LuaReader::GetField(host, rl->val_u64, rk); re && re->IsTable()) {
                if (auto mv = LuaReader::GetField(host, re->val_u64, "Multiplier");
                    mv && mv->IsNumber()) {
                    mult = mv->AsNumber();
                } else if (auto mmv = LuaReader::GetField(host, re->val_u64, "MinMultiplier");
                           mmv && mmv->IsNumber()) {
                    mult = mmv->AsNumber();
                }
            }
        }
    }
    return mult;
}

std::string EvaluateExtractEntry(const EdenDsmodHostApi& host, std::uint64_t td_ent,
                                 std::uint64_t ev_tbl, int rank, double mult) {
    auto key_tv = LuaReader::GetField(host, ev_tbl, "Key");
    if (!key_tv || !key_tv->IsString())
        return {};
    auto key_s = LuaReader::ReadString(host, key_tv->val_u64, 48);
    if (!key_s)
        return {};
    std::string fmt;
    if (auto fv = LuaReader::GetField(host, ev_tbl, "Format"); fv && fv->IsString()) {
        if (auto fs = LuaReader::ReadString(host, fv->val_u64, 32))
            fmt = *fs;
    }
    double const_val = std::numeric_limits<double>::quiet_NaN();
    std::uint64_t src_tbl = FindReportSourceTable(host, td_ent, *key_s, 0, &const_val);
    if (!std::isnan(const_val))
        return FormatStatNumber(const_val, fmt);
    if (!src_tbl)
        src_tbl = td_ent;
    if (auto bv = LuaReader::GetField(host, src_tbl, "BaseValue"); bv && bv->IsNumber()) {
        const bool is_mult = IsTrueBoolField(host, src_tbl, "SourceIsMultiplier");
        double raw_v = is_mult
            ? (1.0 + (bv->AsNumber() - 1.0) * mult)
            : (bv->AsNumber() * mult);
        if (auto asv = LuaReader::GetField(host, src_tbl, "AbsoluteStackValues");
            asv && asv->IsTable()) {
            auto stacks = LuaReader::ReadArray(host, asv->val_u64, 4);
            if (!stacks.empty() && stacks[0].IsNumber()) {
                const int extra = (bv->AsNumber() == 0.0)
                    ? std::max(1, rank)
                    : std::max(0, rank - 1);
                raw_v = bv->AsNumber() + stacks[0].AsNumber() * extra;
            }
        }
        double disp_v = raw_v;
        if (fmt == "PercentDelta") disp_v = (raw_v - 1.0) * 100.0;
        else if (fmt == "NegativePercentDelta") disp_v = (1.0 - raw_v) * 100.0;
        else if (fmt == "Percent" || fmt == "PercentOfBase" ||
                 fmt == "PercentHeal" || fmt == "PercentPlayer") disp_v = raw_v * 100.0;
        std::string res = FormatStatNumber(disp_v, fmt);
        if (IsTrueBoolField(host, ev_tbl, "IncludeSigns") && !res.empty() &&
            res[0] != '+' && res[0] != '-' && disp_v > 0.0) {
            res.insert(res.begin(), '+');
        }
        return res;
    }
    return {};
}

std::string FormatTraitDescAtRank(const EdenDsmodHostApi& host, const SjsonCatalog& catalog,
                                  std::uint64_t td_ent, const std::string& text_id, int rank) {
    const double mult = ReadTraitRankMultiplier(host, td_ent, rank);
    return catalog.FormatDescription(text_id, [&](std::string_view k) -> std::string {
        if (!td_ent)
            return {};
        if (auto evs = LuaReader::GetField(host, td_ent, "ExtractValues");
            evs && evs->IsTable()) {
            auto arr = LuaReader::ReadArray(host, evs->val_u64, 10);
            if (k == "StatDisplay1" || k == "StatDisplay2" || k == "StatDisplay3") {
                const std::size_t idx = static_cast<std::size_t>(k.back() - '1');
                if (idx < arr.size() && arr[idx].IsTable()) {
                    std::string res = EvaluateExtractEntry(host, td_ent, arr[idx].val_u64, rank, mult);
                    if (!res.empty())
                        return res;
                }
            }
            for (const auto& ev : arr) {
                if (!ev.IsTable())
                    continue;
                auto ex = LuaReader::GetField(host, ev.val_u64, "ExtractAs");
                if (!ex || !ex->IsString())
                    continue;
                auto ex_s = LuaReader::ReadString(host, ex->val_u64, 48);
                if (!ex_s || *ex_s != k)
                    continue;
                std::string res = EvaluateExtractEntry(host, td_ent, ev.val_u64, rank, mult);
                if (!res.empty())
                    return res;
            }
        }
        return {};
    });
}

std::string ExtractTraitPrimaryStatAtRank(const EdenDsmodHostApi& host, std::uint64_t td_ent,
                                          int rank) {
    if (!td_ent)
        return {};
    const double mult = ReadTraitRankMultiplier(host, td_ent, rank);
    if (auto evs = LuaReader::GetField(host, td_ent, "ExtractValues"); evs && evs->IsTable()) {
        for (const auto& ev : LuaReader::ReadArray(host, evs->val_u64, 6)) {
            if (!ev.IsTable())
                continue;
            if (IsTrueBoolField(host, ev.val_u64, "SkipAutoExtract"))
                continue;
            std::string val = EvaluateExtractEntry(host, td_ent, ev.val_u64, rank, mult);
            if (!val.empty())
                return val;
        }
    }
    return {};
}

void ExtractBoonStats(const EdenDsmodHostApi& host, const SjsonCatalog& catalog,
                      std::uint64_t tv_addr, std::uint64_t td_addr, std::int64_t level,
                      std::string& stat_out, std::string& next_out) {
    // 1. Resolve StatLines[1] localized label (e.g. "Dégâts vs. ennemis proches")
    std::string stat_label;
    auto read_stat_line = [&](std::uint64_t src_tbl) {
        if (!src_tbl || !stat_label.empty())
            return;
        if (auto sl = LuaReader::GetField(host, src_tbl, "StatLines"); sl && sl->IsTable()) {
            auto arr = LuaReader::ReadArray(host, sl->val_u64, 4);
            if (!arr.empty() && arr[0].IsString()) {
                if (auto sid = LuaReader::ReadString(host, arr[0].val_u64, 64)) {
                    std::string s = CleanSjsonText(catalog.NameOr(*sid));
                    while (!s.empty() && (s.back() == ':' || s.back() == ' '))
                        s.pop_back();
                    stat_label = std::move(s);
                }
            }
        }
    };
    read_stat_line(tv_addr);
    read_stat_line(td_addr);

    // 2. Read ExtractValues[1] { Key, ExtractAs, Format }
    std::string report_key, extract_as, fmt;
    auto read_ev = [&](std::uint64_t src_tbl) {
        if (!src_tbl || !extract_as.empty())
            return;
        if (auto ev = LuaReader::GetField(host, src_tbl, "ExtractValues"); ev && ev->IsTable()) {
            auto arr = LuaReader::ReadArray(host, ev->val_u64, 4);
            if (!arr.empty() && arr[0].IsTable()) {
                if (auto k = LuaReader::GetField(host, arr[0].val_u64, "Key"); k && k->IsString())
                    if (auto s = LuaReader::ReadString(host, k->val_u64, 48)) report_key = *s;
                if (auto ea = LuaReader::GetField(host, arr[0].val_u64, "ExtractAs"); ea && ea->IsString())
                    if (auto s = LuaReader::ReadString(host, ea->val_u64, 48)) extract_as = *s;
                if (auto f = LuaReader::GetField(host, arr[0].val_u64, "Format"); f && f->IsString())
                    if (auto s = LuaReader::ReadString(host, f->val_u64, 48)) fmt = *s;
            }
        }
    };
    read_ev(tv_addr);
    read_ev(td_addr);

    // 3. Read pre-computed current value from tv.ExtractData[ExtractAs]
    bool has_disp = false;
    double cur_disp = 0.0;
    std::string cur_disp_str;
    if (!extract_as.empty()) {
        if (auto ed = LuaReader::GetField(host, tv_addr, "ExtractData"); ed && ed->IsTable()) {
            if (auto dv = LuaReader::GetField(host, ed->val_u64, extract_as)) {
                if (dv->IsNumber()) {
                    has_disp = true;
                    cur_disp = dv->AsNumber();
                    cur_disp_str = FormatStatNumber(cur_disp, fmt);
                } else if (dv->IsString()) {
                    if (auto s = LuaReader::ReadString(host, dv->val_u64, 32))
                        cur_disp_str = *s;
                }
            }
        }
    }

    // Fallback: direct multiplier on tv when ExtractData wasn't cached
    double cur_raw = 0.0;
    bool has_raw = false;
    if (!report_key.empty()) {
        if (auto rv = LuaReader::GetField(host, tv_addr, report_key); rv && rv->IsNumber()) {
            cur_raw = rv->AsNumber();
            has_raw = true;
        }
    }
    if (cur_disp_str.empty() && has_raw) {
        if (fmt == "PercentDelta") {
            has_disp = true;
            cur_disp = (cur_raw - 1.0) * 100.0;
            cur_disp_str = FormatStatNumber(cur_disp, fmt);
        } else if (fmt == "Percent") {
            has_disp = true;
            cur_disp = cur_raw * 100.0;
            cur_disp_str = FormatStatNumber(cur_disp, fmt);
        } else if (fmt.empty() || fmt == "Integer") {
            has_disp = true;
            cur_disp = cur_raw;
            cur_disp_str = FormatStatNumber(cur_disp, fmt);
        }
    }

    if (!cur_disp_str.empty()) {
        stat_out = stat_label.empty() ? cur_disp_str : (stat_label + " : " + cur_disp_str);
    } else if (!stat_label.empty()) {
        stat_out = stat_label;
    }

    // 4. Predict next Pom level (StackNum + 1)
    if (has_disp && has_raw && !report_key.empty()) {
        std::uint64_t ramp_tbl = FindReportSourceTable(host, td_addr, report_key);
        if (!ramp_tbl)
            ramp_tbl = FindReportSourceTable(host, tv_addr, report_key);
        if (ramp_tbl) {
            bool found_next = false;
            double next_raw = cur_raw;
            const bool is_mult = IsTrueBoolField(host, ramp_tbl, "SourceIsMultiplier");
            const bool is_neg_mult = IsTrueBoolField(host, ramp_tbl, "SourceIsNegativeMultiplier");

            if (auto asv = LuaReader::GetField(host, ramp_tbl, "AbsoluteStackValues");
                asv && asv->IsTable()) {
                auto arr = LuaReader::ReadArray(host, asv->val_u64, 16);
                if (!arr.empty()) {
                    const std::size_t step_idx =
                        std::min<std::size_t>(static_cast<std::size_t>(std::max<std::int64_t>(0, level - 1)),
                                              arr.size() - 1);
                    if (arr[step_idx].IsNumber()) {
                        const double step_val = arr[step_idx].AsNumber();
                        next_raw = is_mult ? (cur_raw + (step_val - 1.0))
                                   : is_neg_mult ? (cur_raw + (1.0 - step_val))
                                                 : (cur_raw + step_val);
                        found_next = true;
                    }
                }
            }
            if (!found_next) {
                if (auto bv = LuaReader::GetField(host, ramp_tbl, "BaseValue");
                    bv && bv->IsNumber()) {
                    const double base_v = bv->AsNumber();
                    double id_mult = 0.70; // standard Hades II diminishing returns per Pom
                    if (auto im = LuaReader::GetField(host, ramp_tbl, "IdenticalMultiplier");
                        im && im->IsTable()) {
                        if (auto dv = LuaReader::GetField(host, im->val_u64, "Value");
                            dv && dv->IsNumber()) {
                            // e.g. -0.3 -> remaining scaling factor ~ 0.7 / 1 + Value
                            const double v = dv->AsNumber();
                            id_mult = (v < 0.0) ? std::max(0.15, 1.0 + v) : std::max(0.15, v);
                        }
                    }
                    const double base_delta = is_mult ? (base_v - 1.0)
                                              : is_neg_mult ? (1.0 - base_v)
                                                            : base_v;
                    const double step_scale = std::pow(id_mult, static_cast<double>(std::max<std::int64_t>(1, level)));
                    next_raw = cur_raw + base_delta * step_scale;
                    found_next = std::abs(next_raw - cur_raw) > 1e-4;
                }
            }
            if (found_next) {
                double next_disp = cur_disp;
                if (fmt == "PercentDelta") {
                    next_disp = (next_raw - 1.0) * 100.0;
                } else if (fmt == "Percent") {
                    next_disp = next_raw * 100.0;
                } else if (fmt == "MultiplyByBase" && std::abs(cur_raw) > 1e-6) {
                    next_disp = cur_disp * (next_raw / cur_raw);
                } else {
                    next_disp = cur_disp + (next_raw - cur_raw);
                }
                const long long delta_i =
                    static_cast<long long>(std::llround(next_disp)) -
                    static_cast<long long>(std::llround(cur_disp));
                if (delta_i != 0) {
                    const std::string next_s = FormatStatNumber(next_disp, fmt);
                    const bool is_pct = (fmt == "PercentDelta" || fmt == "Percent" ||
                                         fmt == "PercentOfBase");
                    char buf[80];
                    std::snprintf(buf, sizeof(buf), "Niv. %lld : %s (%+lld%s)",
                                  static_cast<long long>(level + 1), next_s.c_str(), delta_i,
                                  is_pct ? "%" : "");
                    next_out = buf;
                }
            }
        }
    }
}

void Reader::SampleBoonsAndDuos(const EdenDsmodHostApi& host) {
    if (!cached_current_run_)
        return;
    auto hero = LuaReader::GetField(host, cached_current_run_, "Hero");
    if (!hero || !hero->IsTable())
        return;

    std::unordered_set<std::string> owned_traits;
    std::vector<std::string> active_infusions;
    std::vector<std::string> pending_infusions;
    struct BoonRow {
        std::string name;
        std::string rarity;
        std::int64_t level = 1;
        std::string slot;
        std::string slot_icon;
        std::string slot_bg;
        std::string icon;
        std::string frame;
        std::string god;
        std::string god_icon;
        std::string stat;
        std::string next;
        std::string desc;
    };
    std::vector<BoonRow> boons;

    std::uint64_t trait_data_tbl = 0;
    if (cached_globals_) {
        if (auto td = LuaReader::GetField(host, cached_globals_, "TraitData");
            td && td->IsTable()) {
            trait_data_tbl = td->val_u64;
        }
    }

    if (auto traits = LuaReader::GetField(host, hero->val_u64, "Traits");
        traits && traits->IsTable()) {
        for (const auto& tv : LuaReader::ReadArray(host, traits->val_u64, 96)) {
            if (!tv.IsTable())
                continue;
            auto name_tv = LuaReader::GetField(host, tv.val_u64, "Name");
            if (!name_tv || !name_tv->IsString())
                continue;
            auto raw_name = LuaReader::ReadString(host, name_tv->val_u64, 64);
            if (!raw_name || raw_name->empty())
                continue;
            owned_traits.insert(*raw_name);

            std::uint64_t td_entry = 0;
            if (trait_data_tbl) {
                if (auto te = LuaReader::GetField(host, trait_data_tbl, *raw_name);
                    te && te->IsTable()) {
                    td_entry = te->val_u64;
                }
            }

            // Exclude Arcana cards (MetaUpgrade) and internal Hidden traits from active Boons.
            if (IsTrueBoolField(host, tv.val_u64, "Hidden") ||
                IsTrueBoolField(host, tv.val_u64, "MetaUpgrade") ||
                (td_entry && (IsTrueBoolField(host, td_entry, "Hidden") ||
                              IsTrueBoolField(host, td_entry, "MetaUpgrade"))) ||
                raw_name->ends_with("MetaUpgrade")) {
                continue;
            }

            auto rarity_tv = LuaReader::GetField(host, tv.val_u64, "Rarity");
            std::string rarity_str;
            if (rarity_tv && rarity_tv->IsString()) {
                if (auto r = LuaReader::ReadString(host, rarity_tv->val_u64, 32))
                    rarity_str = *r;
            }
            std::string frame_str;
            if (auto fr = LuaReader::GetField(host, tv.val_u64, "Frame"); fr && fr->IsString()) {
                if (auto s = LuaReader::ReadString(host, fr->val_u64, 32))
                    frame_str = *s;
            } else if (td_entry) {
                if (auto fr = LuaReader::GetField(host, td_entry, "Frame"); fr && fr->IsString()) {
                    if (auto s = LuaReader::ReadString(host, fr->val_u64, 32))
                        frame_str = *s;
                }
            }
            const bool is_costume =
                IsTrueBoolField(host, tv.val_u64, "CostumeTrait") ||
                (td_entry && IsTrueBoolField(host, td_entry, "CostumeTrait"));
            const bool is_hammer =
                IsTrueBoolField(host, tv.val_u64, "IsHammerTrait") ||
                (td_entry && IsTrueBoolField(host, td_entry, "IsHammerTrait")) ||
                (!is_costume && frame_str == "Hammer");
            const bool is_elemental =
                IsTrueBoolField(host, tv.val_u64, "IsElementalTrait") ||
                (td_entry && IsTrueBoolField(host, td_entry, "IsElementalTrait")) ||
                raw_name->starts_with("Elemental");
            if (is_elemental) {
                const bool has_act_req =
                    (td_entry && LuaReader::GetField(host, td_entry, "ActivationRequirements").has_value()) ||
                    LuaReader::GetField(host, tv.val_u64, "ActivationRequirements").has_value();
                const bool activated =
                    IsTrueBoolField(host, tv.val_u64, "Activated") || !has_act_req;
                std::string iname = catalog_.NameOr(*raw_name);
                if (activated)
                    active_infusions.push_back(std::move(iname));
                else
                    pending_infusions.push_back(std::move(iname));
            }
            if (rarity_str.empty() && !is_hammer)
                continue;

            std::string raw_icon;
            if (auto ic = LuaReader::GetField(host, tv.val_u64, "Icon"); ic && ic->IsString()) {
                if (auto s = LuaReader::ReadString(host, ic->val_u64, 64))
                    raw_icon = *s;
            }
            if (raw_icon.empty() && td_entry) {
                if (auto ic = LuaReader::GetField(host, td_entry, "Icon"); ic && ic->IsString()) {
                    if (auto s = LuaReader::ReadString(host, ic->val_u64, 64))
                        raw_icon = *s;
                }
            }
            if (raw_icon == "Membership_Card")
                continue;

            BoonRow row;
            row.name = catalog_.NameOr(*raw_name);
            row.desc = catalog_.FormatDescription(*raw_name, [&](std::string_view k) -> std::string {
                if (auto ed = LuaReader::GetField(host, tv.val_u64, "ExtractData"); ed && ed->IsTable()) {
                    if (auto dv = LuaReader::GetField(host, ed->val_u64, k)) {
                        if (dv->IsNumber()) {
                            char nbuf[32];
                            const double val = dv->AsNumber();
                            if (std::abs(val - std::llround(val)) < 1e-4)
                                std::snprintf(nbuf, sizeof(nbuf), "%lld", static_cast<long long>(std::llround(val)));
                            else
                                std::snprintf(nbuf, sizeof(nbuf), "%.1f", val);
                            return nbuf;
                        }
                        if (dv->IsString()) {
                            if (auto s = LuaReader::ReadString(host, dv->val_u64, 48))
                                return *s;
                        }
                    }
                }
                return {};
            });
            row.desc = TruncateUtf8(CleanSjsonText(row.desc), 220);
            const char* tr_r = TranslateRarity(rarity_str, active_lang_);
            row.rarity = tr_r ? tr_r : (is_hammer && rarity_str.empty() ? Tr("Marteau", "Hammer") : rarity_str);
            if (auto st = LuaReader::GetField(host, tv.val_u64, "StackNum"); st && st->IsNumber())
                row.level = std::max<std::int64_t>(1, RoundI64(st->AsNumber()));
            std::string raw_slot;
            if (auto sl = LuaReader::GetField(host, tv.val_u64, "Slot"); sl && sl->IsString()) {
                if (auto s = LuaReader::ReadString(host, sl->val_u64, 32))
                    raw_slot = *s;
            } else if (td_entry) {
                if (auto sl = LuaReader::GetField(host, td_entry, "Slot"); sl && sl->IsString()) {
                    if (auto s = LuaReader::ReadString(host, sl->val_u64, 32))
                        raw_slot = *s;
                }
            }
            auto has_kw = [&](std::string_view p) {
                return row.desc.find(p) != std::string::npos ||
                       raw_name->find(p) != std::string_view::npos;
            };
            if (is_hammer && raw_slot.empty()) {
                row.slot = Tr("Marteau de Dedale", "Daedalus Hammer");
                row.slot_icon = "module:hades2:tex:GUI\\Screens\\BoonSelectSymbols\\Hammer";
            } else if (raw_slot == "Melee") {
                row.slot = has_kw("Omega") ? Tr("Attaque & Chargee (Omega)", "Attack & Omega") : Tr("Attaque normale", "Attack");
                row.slot_icon = "module:hades2:tex:GUI\\HUD\\PrimaryBoons\\SlotIcon_Attack";
            } else if (raw_slot == "Secondary") {
                row.slot = has_kw("Omega") ? Tr("Technique & Chargee (Omega)", "Special & Omega") : Tr("Technique", "Special");
                row.slot_icon = "module:hades2:tex:GUI\\HUD\\PrimaryBoons\\SlotIcon_Secondary";
            } else if (raw_slot == "Ranged") {
                row.slot = has_kw("Omega") ? Tr("Glyphe & Concentration (Omega)", "Cast & Omega") : Tr("Glyphe / Lancer", "Cast");
                row.slot_icon = "module:hades2:tex:GUI\\HUD\\PrimaryBoons\\SlotIcon_Ranged";
            } else if (raw_slot == "Rush") {
                row.slot = Tr("Sprint / Ruee", "Sprint / Dash");
                row.slot_icon = "module:hades2:tex:GUI\\HUD\\PrimaryBoons\\SlotIcon_Dash";
            } else if (raw_slot == "Mana") {
                row.slot = Tr("Concentration / Regen. Magie", "Magick / Regen");
                row.slot_icon = "module:hades2:tex:GUI\\HUD\\PrimaryBoons\\SlotIcon_Wrath";
            } else if (raw_slot == "Spell") {
                row.slot = Tr("Malefice (Selene)", "Hex (Selene)");
                row.slot_icon = "module:hades2:tex:GUI\\Screens\\BoonIcons\\Selene_27";
            } else if (has_kw("Attaque Omega") || has_kw("Omega Attack")) {
                row.slot = Tr("Attaque chargee (Omega)", "Omega Attack");
                row.slot_icon = "module:hades2:tex:GUI\\HUD\\PrimaryBoons\\SlotIcon_Attack";
            } else if (has_kw("Technique Omega") || has_kw("Omega Special")) {
                row.slot = Tr("Technique chargee (Omega)", "Omega Special");
                row.slot_icon = "module:hades2:tex:GUI\\HUD\\PrimaryBoons\\SlotIcon_Secondary";
            } else if (has_kw("Glyphe Omega") || has_kw("Omega Cast")) {
                row.slot = Tr("Glyphe / Concentration (Omega)", "Omega Cast");
                row.slot_icon = "module:hades2:tex:GUI\\HUD\\PrimaryBoons\\SlotIcon_Ranged";
            } else if (has_kw("Attaque") || has_kw("Attack")) {
                row.slot = Tr("Sur Attaque", "On Attack");
                row.slot_icon = "module:hades2:tex:GUI\\HUD\\PrimaryBoons\\SlotIcon_Attack";
            } else if (has_kw("Technique") || has_kw("Special")) {
                row.slot = Tr("Sur Technique", "On Special");
                row.slot_icon = "module:hades2:tex:GUI\\HUD\\PrimaryBoons\\SlotIcon_Secondary";
            } else if (has_kw("Glyphe") || has_kw("Cast")) {
                row.slot = Tr("Sur Glyphe / Lancer", "On Cast");
                row.slot_icon = "module:hades2:tex:GUI\\HUD\\PrimaryBoons\\SlotIcon_Ranged";
            } else if (has_kw("Ruee") || has_kw("Elan") || has_kw("Dash") || has_kw("Sprint")) {
                row.slot = Tr("Sur Sprint / Ruee", "On Sprint / Dash");
                row.slot_icon = "module:hades2:tex:GUI\\HUD\\PrimaryBoons\\SlotIcon_Dash";
            } else if (has_kw("Magie") || has_kw("Magick")) {
                row.slot = Tr("Concentration / Magie", "Magick / Channel");
                row.slot_icon = "module:hades2:tex:GUI\\HUD\\PrimaryBoons\\SlotIcon_Wrath";
            } else {
                row.slot = Tr("Passif / Declenchement", "Passive / Trigger");
                row.slot_icon = "module:hades2:tex:GUI\\Icons\\Omega";
            }
            const GodInfo gi = is_hammer ? GodInfo{Tr("Dedale", "Daedalus"), "Hammer"}
                                         : InferGod(*raw_name, raw_icon, active_lang_);
            row.god = gi.name;
            row.god_icon = std::string("module:hades2:tex:GUI\\Screens\\BoonSelectSymbols\\") + gi.symbol;
            row.slot_bg = RaritySlotPlaque(rarity_str);
            row.frame = std::string("module:hades2:tex:GUI\\Screens\\BoonIconFrames\\") +
                        RarityFrameSlug(rarity_str, gi.symbol);
            if (!raw_icon.empty())
                row.icon = "module:hades2:tex:" + raw_icon;
            else
                row.icon = row.god_icon;

            ExtractBoonStats(host, catalog_, tv.val_u64, td_entry, row.level, row.stat, row.next);
            boons.push_back(std::move(row));
        }
    }

    if (host.publish_i64)
        host.publish_i64(host.userdata, "boons.count", static_cast<std::int64_t>(boons.size()));
    constexpr int kMaxBoons = 24; // Continuous native scroll list (no paging)
    boons_page_ = 0;
    if (!boons.empty() && static_cast<std::size_t>(boons_sel_) >= boons.size())
        boons_sel_ = 0;
    const int boon_emit = std::min<int>(kMaxBoons, static_cast<int>(boons.size()));
    if (host.publish_i64) {
        host.publish_i64(host.userdata, "boons.page", 1);
        host.publish_i64(host.userdata, "boons.pages", 1);
    }
    for (int i = 0; i < boon_emit; ++i) {
        const std::size_t idx = static_cast<std::size_t>(i);
        PublishIndexedI64(host, "boons", i, "on", 1);
        PublishIndexedI64(host, "boons", i, "sel", (i == boons_sel_) ? 1 : 0);
        PublishIndexedText(host, "boons", i, "name", boons[idx].name);
        PublishIndexedText(host, "boons", i, "rarity", boons[idx].rarity);
        PublishIndexedText(host, "boons", i, "slot", boons[idx].slot);
        PublishIndexedText(host, "boons", i, "slot_icon", boons[idx].slot_icon);
        PublishIndexedText(host, "boons", i, "slot_bg", boons[idx].slot_bg);
        PublishIndexedText(host, "boons", i, "icon", boons[idx].icon);
        PublishIndexedText(host, "boons", i, "frame", boons[idx].frame);
        PublishIndexedText(host, "boons", i, "god", boons[idx].god);
        PublishIndexedText(host, "boons", i, "god_icon", boons[idx].god_icon);
        PublishIndexedText(host, "boons", i, "stat", boons[idx].stat);
        PublishIndexedText(host, "boons", i, "next", boons[idx].next);
        PublishIndexedText(host, "boons", i, "desc", boons[idx].desc);
        PublishIndexedI64(host, "boons", i, "level", boons[idx].level);
    }

    // Selected boon detail sub-page
    const std::size_t sel_idx = static_cast<std::size_t>(boons_sel_);
    if (sel_idx < boons.size()) {
        if (host.publish_i64)
            host.publish_i64(host.userdata, "boons.sel.on", 1);
        if (host.publish_text) {
            host.publish_text(host.userdata, "boons.sel.name", boons[sel_idx].name.c_str());
            host.publish_text(host.userdata, "boons.sel.rarity", boons[sel_idx].rarity.c_str());
            host.publish_text(host.userdata, "boons.sel.slot", boons[sel_idx].slot.c_str());
            host.publish_text(host.userdata, "boons.sel.slot_icon", boons[sel_idx].slot_icon.c_str());
            host.publish_text(host.userdata, "boons.sel.slot_bg", boons[sel_idx].slot_bg.c_str());
            host.publish_text(host.userdata, "boons.sel.icon", boons[sel_idx].icon.c_str());
            host.publish_text(host.userdata, "boons.sel.frame", boons[sel_idx].frame.c_str());
            host.publish_text(host.userdata, "boons.sel.god", boons[sel_idx].god.c_str());
            host.publish_text(host.userdata, "boons.sel.god_icon", boons[sel_idx].god_icon.c_str());
            host.publish_text(host.userdata, "boons.sel.stat", boons[sel_idx].stat.c_str());
            host.publish_text(host.userdata, "boons.sel.next", boons[sel_idx].next.c_str());
            host.publish_text(host.userdata, "boons.sel.desc", boons[sel_idx].desc.c_str());
        }
        if (host.publish_i64)
            host.publish_i64(host.userdata, "boons.sel.level", boons[sel_idx].level);
    } else if (host.publish_i64) {
        host.publish_i64(host.userdata, "boons.sel.on", 0);
    }

    // Publish live Elemental Infusion status (Option 2)
    {
        const auto& u = GetUiStrings(active_lang_);
        std::string inf_txt;
        std::int64_t inf_on = 0, inf_active = 0;
        if (!active_infusions.empty()) {
            inf_on = 1;
            inf_active = 1;
            inf_txt = std::string(u.infusion_active) + " ";
            for (std::size_t k = 0; k < active_infusions.size() && k < 2; ++k) {
                if (k > 0) inf_txt += ", ";
                inf_txt += active_infusions[k];
            }
            if (active_infusions.size() > 2)
                inf_txt += " (+" + std::to_string(active_infusions.size() - 2) + ")";
        } else if (!pending_infusions.empty()) {
            inf_on = 1;
            inf_active = 0;
            inf_txt = std::string(u.infusion_pending) + " " + pending_infusions[0];
        }
        if (host.publish_i64) {
            host.publish_i64(host.userdata, "elem.infusion_on", inf_on);
            host.publish_i64(host.userdata, "elem.infusion_active", inf_active);
        }
        if (host.publish_text)
            host.publish_text(host.userdata, "elem.infusion_status", TruncateUtf8(inf_txt, 56).c_str());
    }

    owned_traits_cache_ = owned_traits;
    duo_ready_gods_.clear();

    // Compute Duo Boon eligibility
    struct DuoEntry {
        const DuoRequirement* req = nullptr;
        std::string name;
        std::string missing;
        bool ready = false;
    };
    std::vector<DuoEntry> ready_duos;
    std::vector<DuoEntry> near_duos;
    int owned_cnt = 0;
    for (const auto& req : duo_reqs_) {
        if (owned_traits.contains(req.id)) {
            if (owned_cnt < 4)
                PublishIndexedText(host, "duos.owned", owned_cnt, "name", catalog_.NameOr(req.id));
            ++owned_cnt;
            continue;
        }
        int missing_sets = 0;
        std::string missing_hint;
        for (const auto& set : req.sets) {
            bool has_one = false;
            for (const auto& cand : set) {
                if (owned_traits.contains(cand)) {
                    has_one = true;
                    break;
                }
            }
            if (!has_one) {
                ++missing_sets;
                if (missing_hint.empty() && !set.empty())
                    missing_hint = catalog_.NameOr(set[0]);
            }
        }
        if (missing_sets == 0) {
            ready_duos.push_back(DuoEntry{&req, catalog_.NameOr(req.id), "", true});
            // Record offering gods for Exit Door DUO! badges (Option 4)
            for (const auto& set : req.sets) {
                if (!set.empty()) {
                    const GodInfo gi = InferGod(set[0], "", active_lang_);
                    if (std::string_view(gi.name) != "Olympe" &&
                        std::string_view(gi.name) != "Olympus")
                        duo_ready_gods_.insert(gi.name);
                }
            }
        } else if (missing_sets == 1) {
            near_duos.push_back(DuoEntry{&req, catalog_.NameOr(req.id), std::move(missing_hint), false});
        }
    }
    const int ready_cnt = static_cast<int>(ready_duos.size());
    const int near_cnt = static_cast<int>(near_duos.size());
    const int ready_emit = std::min(12, ready_cnt);
    const int near_emit = std::min(12, near_cnt);
    if (duo_sel_near_ == 0 && ready_emit == 0 && near_emit > 0) {
        duo_sel_near_ = 1;
        duo_sel_ = 0;
    } else if (duo_sel_near_ == 1 && near_emit == 0 && ready_emit > 0) {
        duo_sel_near_ = 0;
        duo_sel_ = 0;
    }
    if (duo_sel_near_ == 0 && ready_emit > 0 && duo_sel_ >= ready_emit)
        duo_sel_ = 0;
    if (duo_sel_near_ == 1 && near_emit > 0 && duo_sel_ >= near_emit)
        duo_sel_ = 0;

    if (host.publish_i64) {
        host.publish_i64(host.userdata, "duos.owned_count", owned_cnt);
        host.publish_i64(host.userdata, "duos.ready_count", ready_cnt);
        host.publish_i64(host.userdata, "duos.near_count", near_cnt);
    }
    for (int i = 0; i < 12; ++i) {
        if (i < ready_emit) {
            const auto& de = ready_duos[static_cast<std::size_t>(i)];
            PublishIndexedI64(host, "duos.ready", i, "on", 1);
            PublishIndexedI64(host, "duos.ready", i, "sel", (duo_sel_near_ == 0 && i == duo_sel_) ? 1 : 0);
            PublishIndexedText(host, "duos.ready", i, "name", de.name);
            const auto* te = catalog_.Find(de.req->id);
            PublishIndexedText(host, "duos.ready", i, "desc",
                               te ? TruncateUtf8(te->description, 68) : "");
        } else {
            PublishIndexedI64(host, "duos.ready", i, "on", 0);
            PublishIndexedI64(host, "duos.ready", i, "sel", 0);
        }
    }
    for (int i = 0; i < 12; ++i) {
        if (i < near_emit) {
            const auto& de = near_duos[static_cast<std::size_t>(i)];
            PublishIndexedI64(host, "duos.near", i, "on", 1);
            PublishIndexedI64(host, "duos.near", i, "sel", (duo_sel_near_ == 1 && i == duo_sel_) ? 1 : 0);
            PublishIndexedText(host, "duos.near", i, "name", de.name);
            PublishIndexedText(host, "duos.near", i, "missing", de.missing);
        } else {
            PublishIndexedI64(host, "duos.near", i, "on", 0);
            PublishIndexedI64(host, "duos.near", i, "sel", 0);
        }
    }

    const DuoEntry* sel_duo = nullptr;
    if (duo_sel_near_ == 0 && duo_sel_ < ready_emit)
        sel_duo = &ready_duos[static_cast<std::size_t>(duo_sel_)];
    else if (duo_sel_near_ == 1 && duo_sel_ < near_emit)
        sel_duo = &near_duos[static_cast<std::size_t>(duo_sel_)];
    if (sel_duo && sel_duo->req) {
        std::uint64_t td_duo = 0;
        if (cached_globals_) {
            if (auto td = LuaReader::GetField(host, cached_globals_, "TraitData"); td && td->IsTable()) {
                if (auto te = LuaReader::GetField(host, td->val_u64, sel_duo->req->id); te && te->IsTable())
                    td_duo = te->val_u64;
            }
        }
        std::string ddesc = td_duo
            ? FormatTraitDescAtRank(host, catalog_, td_duo, sel_duo->req->id, 1)
            : catalog_.DescOr(sel_duo->req->id);
        ddesc = TruncateUtf8(CleanSjsonText(ddesc), 320);
        std::string dicon = "module:hades2:tex:GUI\\Icons\\TraitExchange";
        if (td_duo) {
            if (auto iv = LuaReader::GetField(host, td_duo, "Icon"); iv && iv->IsString()) {
                if (auto s = LuaReader::ReadString(host, iv->val_u64, 64))
                    dicon = "module:hades2:tex:" + *s;
            }
        }
        std::string duo_gods;
        for (const auto& grp : sel_duo->req->sets) {
            if (!grp.empty()) {
                const GodInfo gi = InferGod(grp[0], "", active_lang_);
                if (std::string_view(gi.name) != "Olympe" &&
                    std::string_view(gi.name) != "Olympus" &&
                    duo_gods.find(gi.name) == std::string::npos) {
                    if (!duo_gods.empty()) duo_gods += " + ";
                    duo_gods += gi.name;
                }
            }
        }
        if (host.publish_i64)
            host.publish_i64(host.userdata, "duos.sel.on", 1);
        if (host.publish_text) {
            const auto& u = GetUiStrings(active_lang_);
            host.publish_text(host.userdata, "duos.sel.name", sel_duo->name.c_str());
            host.publish_text(host.userdata, "duos.sel.gods", duo_gods.c_str());
            host.publish_text(host.userdata, "duos.sel.status",
                              sel_duo->ready ? u.duo_ready_status : u.duo_missing_status);
            host.publish_text(host.userdata, "duos.sel.desc", ddesc.c_str());
            host.publish_text(host.userdata, "duos.sel.icon", dicon.c_str());
        }
        const int rcnt = std::min<int>(6, static_cast<int>(sel_duo->req->sets.size()));
        if (host.publish_i64)
            host.publish_i64(host.userdata, "duos.sel.req_count", rcnt);
        for (int r = 0; r < 6; ++r) {
            if (r < rcnt) {
                const auto& grp = sel_duo->req->sets[static_cast<std::size_t>(r)];
                bool ok = false;
                std::string matched;
                std::string options;
                for (const auto& cid : grp) {
                    if (owned_traits.contains(cid)) {
                        ok = true;
                        matched = catalog_.NameOr(cid);
                        break;
                    }
                }
                if (ok) {
                    options = std::string(Tr("Acquis : ", "Owned: ")) + matched;
                } else {
                    for (std::size_t j = 0; j < std::min<std::size_t>(2, grp.size()); ++j) {
                        if (!options.empty())
                            options += " / ";
                        options += catalog_.NameOr(grp[j]);
                    }
                    if (grp.size() > 2)
                        options += " (+" + std::to_string(grp.size() - 2) + ")";
                }
                options = TruncateUtf8(options, 74);
                PublishIndexedI64(host, "duos.sel.req", r, "on", 1);
                PublishIndexedI64(host, "duos.sel.req", r, "done", ok ? 1 : 0);
                PublishIndexedI64(host, "duos.sel.req", r, "pending", ok ? 0 : 1);
                PublishIndexedText(host, "duos.sel.req", r, "text", options);
            } else {
                PublishIndexedI64(host, "duos.sel.req", r, "on", 0);
            }
        }
    } else if (host.publish_i64) {
        host.publish_i64(host.userdata, "duos.sel.on", 0);
    }
}

void Reader::SampleStuff(const EdenDsmodHostApi& host) {
    if (!cached_game_state_)
        return;
    if (host.publish_text) {
        std::string ks_id;
        if (auto ks = LuaReader::GetField(host, cached_game_state_, "LastAwardTrait");
            ks && ks->IsString()) {
            if (auto s = LuaReader::ReadString(host, ks->val_u64, 64))
                ks_id = *s;
        }
        if (!ks_id.empty()) {
            host.publish_text(host.userdata, "stuff.keepsake", catalog_.NameOr(ks_id).c_str());

            std::uint64_t ks_trait_addr = 0;
            std::uint64_t td_entry = 0;
            std::string ks_icon;
            std::string ks_rarity;
            std::string ks_stat;
            std::string ks_next;

            // 1) Look for live keepsake instance in CurrentRun.Hero.Traits
            if (cached_current_run_) {
                if (auto hero = LuaReader::GetField(host, cached_current_run_, "Hero");
                    hero && hero->IsTable()) {
                    if (auto traits = LuaReader::GetField(host, hero->val_u64, "Traits");
                        traits && traits->IsTable()) {
                        for (const auto& tv : LuaReader::ReadArray(host, traits->val_u64, 128)) {
                            if (!tv.IsTable())
                                continue;
                            auto nm = LuaReader::GetField(host, tv.val_u64, "Name");
                            if (!nm || !nm->IsString())
                                continue;
                            auto s = LuaReader::ReadString(host, nm->val_u64, 64);
                            if (s && *s == ks_id) {
                                ks_trait_addr = tv.val_u64;
                                break;
                            }
                        }
                    }
                }
            }
            if (cached_globals_) {
                if (auto td = LuaReader::GetField(host, cached_globals_, "TraitData");
                    td && td->IsTable()) {
                    if (auto te = LuaReader::GetField(host, td->val_u64, ks_id); te && te->IsTable())
                        td_entry = te->val_u64;
                }
            }
            auto read_str_field = [&](std::uint64_t tbl, const char* key, std::string& dst) {
                if (!tbl || !dst.empty())
                    return;
                if (auto fv = LuaReader::GetField(host, tbl, key); fv && fv->IsString()) {
                    if (auto s = LuaReader::ReadString(host, fv->val_u64, 64))
                        dst = *s;
                }
            };
            read_str_field(ks_trait_addr, "Icon", ks_icon);
            read_str_field(td_entry, "Icon", ks_icon);
            read_str_field(ks_trait_addr, "Rarity", ks_rarity);

            if (!ks_icon.empty()) {
                if (ks_icon.find('\\') == std::string::npos && ks_icon.find('/') == std::string::npos)
                    ks_icon = "module:hades2:tex:GUI\\Screens\\AwardMenu\\" + ks_icon;
                else
                    ks_icon = "module:hades2:tex:" + ks_icon;
            } else {
                ks_icon = "module:hades2:tex:GUI\\Screens\\BoonSelectSymbols\\Pom";
            }
            host.publish_text(host.userdata, "stuff.keepsake_icon", ks_icon.c_str());

            // Rank & Cumulative Chamber progress toward next rank (KeepsakeLogic.lua)
            std::int64_t chambers = 0;
            if (auto kc = LuaReader::GetField(host, cached_game_state_, "KeepsakeChambers");
                kc && kc->IsTable()) {
                if (auto cv = LuaReader::GetField(host, kc->val_u64, ks_id); cv && cv->IsNumber())
                    chambers = RoundI64(cv->AsNumber());
            }
            bool double_adv = false;
            if (auto wu = LuaReader::GetField(host, cached_game_state_, "WorldUpgrades");
                wu && wu->IsTable()) {
                double_adv = IsTrueBoolField(host, wu->val_u64, "WorldUpgradeDoubleAdvanceKeepsakes");
            }
            std::int64_t t1 = 25, t2_step = 50;
            if (td_entry) {
                if (auto ct = LuaReader::GetField(host, td_entry, "ChamberThresholds");
                    ct && ct->IsTable()) {
                    auto arr = LuaReader::ReadArray(host, ct->val_u64, 4);
                    if (arr.size() >= 1 && arr[0].IsNumber()) t1 = RoundI64(arr[0].AsNumber());
                    if (arr.size() >= 2 && arr[1].IsNumber()) t2_step = RoundI64(arr[1].AsNumber());
                }
            }
            const std::int64_t t2_cumul = t1 + t2_step;
            int rank = 1;
            if (ks_rarity == "Heroic") rank = 4;
            else if (ks_rarity == "Epic") rank = 3;
            else if (ks_rarity == "Rare") rank = 2;
            else if (ks_rarity == "Common") rank = 1;
            else if (chambers >= t2_cumul) rank = 3;
            else if (chambers >= t1) rank = 2;

            const auto& u_ks = GetUiStrings(active_lang_);
            const char* cur_rarity_name =
                (rank == 4) ? u_ks.rar_heroic : (rank == 3) ? u_ks.rar_epic : (rank == 2) ? u_ks.rar_rare : u_ks.rar_common;
            char rbuf[48];
            std::snprintf(rbuf, sizeof(rbuf), "%s %d (%s)", u_ks.rank_lbl, rank, cur_rarity_name);
            host.publish_text(host.userdata, "stuff.keepsake_rank", rbuf);

            std::int64_t prog = 1, prog_max = 1;
            char cbuf[80];
            if (rank == 1) {
                prog = std::clamp<std::int64_t>(chambers, 0, t1);
                prog_max = std::max<std::int64_t>(1, t1);
                const std::int64_t left = std::max<std::int64_t>(0, t1 - chambers);
                const std::int64_t fights = double_adv ? (left + 1) / 2 : left;
                std::snprintf(cbuf, sizeof(cbuf),
                              Tr("%lld / %lld (%lld restantes -> Rang 2)", "%lld / %lld (%lld left -> Rank 2)"),
                              static_cast<long long>(prog), static_cast<long long>(prog_max),
                              static_cast<long long>(fights));
            } else if (rank == 2) {
                prog = std::clamp<std::int64_t>(chambers - t1, 0, t2_step);
                prog_max = std::max<std::int64_t>(1, t2_step);
                const std::int64_t left = std::max<std::int64_t>(0, t2_cumul - chambers);
                const std::int64_t fights = double_adv ? (left + 1) / 2 : left;
                std::snprintf(cbuf, sizeof(cbuf),
                              Tr("%lld / %lld (%lld restantes -> Rang 3)", "%lld / %lld (%lld left -> Rank 3)"),
                              static_cast<long long>(prog), static_cast<long long>(prog_max),
                              static_cast<long long>(fights));
            } else {
                std::snprintf(cbuf, sizeof(cbuf),
                              Tr("%lld salles — Evolution Max !", "%lld encounters — Max Rank!"),
                              static_cast<long long>(chambers));
            }
            if (host.publish_i64) {
                host.publish_i64(host.userdata, "stuff.keepsake_prog", prog);
                host.publish_i64(host.userdata, "stuff.keepsake_prog_max", prog_max);
            }
            host.publish_text(host.userdata, "stuff.keepsake_chambers", cbuf);

            if (ks_trait_addr || td_entry) {
                ExtractBoonStats(host, catalog_, ks_trait_addr ? ks_trait_addr : td_entry,
                                 td_entry, rank, ks_stat, ks_next);
            }
            if (ks_stat.empty() && ks_trait_addr) {
                if (auto arm = LuaReader::GetField(host, ks_trait_addr, "CurrentArmor"); arm && arm->IsNumber()) {
                    ks_stat = std::string(Tr("Armure actuelle : +", "Current Armor: +")) + std::to_string(RoundI64(arm->AsNumber()));
                } else if (auto ru = LuaReader::GetField(host, ks_trait_addr, "RemainingUses"); ru && ru->IsNumber()) {
                    ks_stat = std::string(Tr("Utilisations restantes : ", "Remaining uses: ")) + std::to_string(RoundI64(ru->AsNumber()));
                } else if (auto dmg = LuaReader::GetField(host, ks_trait_addr, "CurrentKeepsakeDamageBonus");
                           dmg && dmg->IsNumber()) {
                    ks_stat = std::string(Tr("Bonus degats : +", "Damage bonus: +")) + std::to_string(RoundI64((dmg->AsNumber() - 1.0) * 100.0)) + "%";
                }
            }
            host.publish_text(host.userdata, "stuff.keepsake_stat",
                              ks_stat.empty() ? Tr("Effet passif actif", "Active passive effect") : ks_stat.c_str());

            auto read_rarity_mult = [&](const char* rkey, double def) -> double {
                const std::uint64_t src = td_entry ? td_entry : ks_trait_addr;
                if (!src)
                    return def;
                if (auto rl = LuaReader::GetField(host, src, "RarityLevels"); rl && rl->IsTable()) {
                    if (auto re = LuaReader::GetField(host, rl->val_u64, rkey); re && re->IsTable()) {
                        if (auto mv = LuaReader::GetField(host, re->val_u64, "Multiplier");
                            mv && mv->IsNumber() && mv->AsNumber() > 0.0) {
                            return mv->AsNumber();
                        }
                    }
                }
                return def;
            };
            auto format_extract = [&](std::string_view k, double ratio) -> std::string {
                if (!ks_trait_addr)
                    return {};
                if (auto ed = LuaReader::GetField(host, ks_trait_addr, "ExtractData");
                    ed && ed->IsTable()) {
                    if (auto dv = LuaReader::GetField(host, ed->val_u64, k)) {
                        if (dv->IsNumber()) {
                            char nbuf[32];
                            const double val = dv->AsNumber() * ratio;
                            if (std::abs(val - std::llround(val)) < 1e-4)
                                std::snprintf(nbuf, sizeof(nbuf), "%lld", static_cast<long long>(std::llround(val)));
                            else
                                std::snprintf(nbuf, sizeof(nbuf), "%.1f", val);
                            return nbuf;
                        }
                        if (dv->IsString()) {
                            if (auto s = LuaReader::ReadString(host, dv->val_u64, 48)) {
                                if (ratio > 1.01 && k.find("Rarity") != std::string_view::npos) {
                                    if (*s == "Commun" || *s == "Common") return TranslateRarity("Rare", active_lang_);
                                    if (*s == "Rare") return TranslateRarity("Epic", active_lang_);
                                    if (*s == "Epique" || *s == "Epic") return TranslateRarity("Heroic", active_lang_);
                                }
                                return *s;
                            }
                        }
                    }
                }
                return {};
            };

            std::string kdesc = catalog_.FormatDescription(ks_id, [&](std::string_view k) {
                return format_extract(k, 1.0);
            });
            if (kdesc.empty())
                kdesc = Tr("Effet du souvenir actif pendant votre traversee.", "Keepsake effect active during your night.");
            host.publish_text(host.userdata, "stuff.keepsake_desc",
                              TruncateUtf8(CleanSjsonText(kdesc), 280).c_str());

            std::string next_desc;
            if (rank < 3) {
                const char* cur_k = (rank == 1) ? "Common" : "Rare";
                const char* nxt_k = (rank == 1) ? "Rare" : "Epic";
                const std::string nxt_lbl = (rank == 1)
                    ? (std::string(u_ks.rank_lbl) + " 2 (" + u_ks.rar_rare + ")")
                    : (std::string(u_ks.rank_lbl) + " 3 (" + u_ks.rar_epic + ")");
                const double cur_m = read_rarity_mult(cur_k, rank == 1 ? 1.0 : 1.5);
                const double nxt_m = read_rarity_mult(nxt_k, rank == 1 ? 1.5 : 2.0);
                const double ratio = (cur_m > 0.0) ? (nxt_m / cur_m) : 1.5;
                std::string nd = catalog_.FormatDescription(ks_id, [&](std::string_view k) {
                    return format_extract(k, ratio);
                });
                if (!nd.empty() && nd != kdesc)
                    next_desc = nxt_lbl + " : " + CleanSjsonText(nd);
                else if (!ks_next.empty())
                    next_desc = nxt_lbl + " : " + ks_next;
                else
                    next_desc = std::string(Tr("Prochain palier : ", "Next tier: ")) + nxt_lbl + " (x" +
                                std::to_string(static_cast<int>(std::llround(nxt_m * 100.0))) + "% base)";
            } else {
                next_desc = Tr("Rang maximum atteint : tous les bonus de ce Souvenir sont debloques.",
                               "Max rank reached: all bonuses of this Keepsake are unlocked.");
            }
            host.publish_text(host.userdata, "stuff.keepsake_next",
                              TruncateUtf8(next_desc, 260).c_str());
        } else {
            host.publish_text(host.userdata, "stuff.keepsake", Tr("Aucun souvenir", "No Keepsake"));
            host.publish_text(host.userdata, "stuff.keepsake_icon",
                              "module:hades2:tex:GUI\\Screens\\BoonSelectSymbols\\Pom");
            host.publish_text(host.userdata, "stuff.keepsake_rank", "-");
            host.publish_text(host.userdata, "stuff.keepsake_chambers", Tr("0 / 25 salles", "0 / 25 encounters"));
            if (host.publish_i64) {
                host.publish_i64(host.userdata, "stuff.keepsake_prog", 0);
                host.publish_i64(host.userdata, "stuff.keepsake_prog_max", 25);
            }
            host.publish_text(host.userdata, "stuff.keepsake_stat", Tr("Aucun souvenir equipe", "No Keepsake equipped"));
            host.publish_text(host.userdata, "stuff.keepsake_desc",
                              Tr("Selectionnez un Souvenir dans l'armoire de la Croisee.",
                                 "Select a Keepsake at the display case in the Crossroads."));
            host.publish_text(host.userdata, "stuff.keepsake_next",
                              Tr("Prochain palier disponible apres equipement.",
                                 "Next tier available after equipping."));
        }

        // Unlocked Keepsakes list (for direct switching via Lua bridge in Crossroads)
        struct KsDef {
            const char* id;
            const char* npc;
        };
        static constexpr KsDef kKeepsakes[33]{
            {"ManaOverTimeRefundKeepsake", "NPC_Hecate_01"},
            {"BossPreDamageKeepsake",      "NPC_Odysseus_01"},
            {"ReincarnationKeepsake",      "NPC_Skelly_01"},
            {"DoorHealReserveKeepsake",    "NPC_Dora_01"},
            {"DeathVengeanceKeepsake",     "NPC_Nemesis_01"},
            {"BonusMoneyKeepsake",         "NPC_Charon_01"},
            {"BlockDeathKeepsake",         "NPC_Moros_01"},
            {"EscalatingKeepsake",         "NPC_Eris_01"},
            {"TimedBuffKeepsake",          "HermesUpgrade"},
            {"LowHealthCritKeepsake",      "NPC_Artemis_Field_01"},
            {"SpellTalentKeepsake",        "NPC_Selene_01"},
            {"ForceZeusBoonKeepsake",      "ZeusUpgrade"},
            {"ForceHeraBoonKeepsake",      "HeraUpgrade"},
            {"ForcePoseidonBoonKeepsake",  "PoseidonUpgrade"},
            {"ForceDemeterBoonKeepsake",   "DemeterUpgrade"},
            {"ForceApolloBoonKeepsake",    "ApolloUpgrade"},
            {"ForceAphroditeBoonKeepsake", "AphroditeUpgrade"},
            {"ForceHephaestusBoonKeepsake","HephaestusUpgrade"},
            {"ForceHestiaBoonKeepsake",    "HestiaUpgrade"},
            {"ForceAresBoonKeepsake",      "AresUpgrade"},
            {"AthenaEncounterKeepsake",    "NPC_Athena_01"},
            {"SkipEncounterKeepsake",      "NPC_Dionysus_01"},
            {"ArmorGainKeepsake",          "NPC_Arachne_01"},
            {"FountainRarityKeepsake",     "NPC_Narcissus_01"},
            {"UnpickedBoonKeepsake",       "NPC_Echo_01"},
            {"DecayingBoostKeepsake",      "NPC_Heracles_01"},
            {"DamagedDamageBoostKeepsake", "NPC_Medea_01"},
            {"BossMetaUpgradeKeepsake",    "NPC_Circe_01"},
            {"TempHammerKeepsake",         "NPC_Icarus_01"},
            {"HadesAndPersephoneKeepsake", "NPC_Hades_Field_01"},
            {"RarifyKeepsake",             "NPC_Zagreus_01"},
            {"GoldifyKeepsake",            "NPC_Chronos_01"},
            {"RandomBlessingKeepsake",     "TrialUpgrade"},
        };
        std::uint64_t ks_chambers_tbl = 0;
        if (auto kc = LuaReader::GetField(host, cached_game_state_, "KeepsakeChambers");
            kc && kc->IsTable()) {
            ks_chambers_tbl = kc->val_u64;
        }
        std::uint64_t gift_rec_tbl = 0;
        if (auto gr = LuaReader::GetField(host, cached_game_state_, "GiftRecord");
            gr && gr->IsTable()) {
            gift_rec_tbl = gr->val_u64;
        }
        std::uint64_t td_all = 0;
        if (cached_globals_) {
            if (auto td = LuaReader::GetField(host, cached_globals_, "TraitData");
                td && td->IsTable()) {
                td_all = td->val_u64;
            }
        }
        struct KsRow {
            int canonical_id = 0;
            bool equipped = false;
            int rank = 1;
            std::string name;
            std::string rank_lbl;
            std::string icon;
            std::string desc;
        };
        std::vector<KsRow> unlocked_ks;
        for (int ki = 0; ki < 33; ++ki) {
            const auto& kd = kKeepsakes[ki];
            bool is_eq = (!ks_id.empty() && ks_id == kd.id);
            std::int64_t ch = -1;
            if (ks_chambers_tbl) {
                if (auto cv = LuaReader::GetField(host, ks_chambers_tbl, kd.id);
                    cv && cv->IsNumber()) {
                    ch = RoundI64(cv->AsNumber());
                }
            }
            bool gifted = false;
            if (gift_rec_tbl) {
                if (auto gn = LuaReader::GetField(host, gift_rec_tbl, kd.npc);
                    gn && gn->IsTable()) {
                    LuaReader::ForEachHash(host, gn->val_u64, [&](std::string_view, const LuaReader::TValue& gv) {
                        if (gv.IsNumber() && gv.AsNumber() >= 1.0)
                            gifted = true;
                    });
                }
            }
            if (!is_eq && ch < 0 && !gifted)
                continue;
            const std::int64_t eff_ch = std::max<std::int64_t>(0, ch);
            std::string kicon = "module:hades2:tex:GUI\\Screens\\BoonSelectSymbols\\Pom";
            std::uint64_t td_ent = 0;
            int r = 1;
            if (td_all) {
                if (auto te = LuaReader::GetField(host, td_all, kd.id); te && te->IsTable()) {
                    td_ent = te->val_u64;
                    if (auto iv = LuaReader::GetField(host, td_ent, "Icon"); iv && iv->IsString()) {
                        if (auto s = LuaReader::ReadString(host, iv->val_u64, 64))
                            kicon = "module:hades2:tex:" + *s;
                    }
                    if (auto ct = LuaReader::GetField(host, td_ent, "ChamberThresholds");
                        ct && ct->IsTable()) {
                        std::int64_t acc = 0;
                        for (const auto& tv : LuaReader::ReadArray(host, ct->val_u64, 4)) {
                            if (!tv.IsNumber())
                                continue;
                            acc += RoundI64(tv.AsNumber());
                            if (eff_ch < acc)
                                break;
                            ++r;
                        }
                    } else {
                        r = (eff_ch >= 75) ? 3 : (eff_ch >= 25) ? 2 : 1;
                    }
                } else {
                    r = (eff_ch >= 75) ? 3 : (eff_ch >= 25) ? 2 : 1;
                }
            } else {
                r = (eff_ch >= 75) ? 3 : (eff_ch >= 25) ? 2 : 1;
            }
            r = std::clamp(r, 1, 3);
            std::string kdesc = td_ent
                ? FormatTraitDescAtRank(host, catalog_, td_ent, kd.id, r)
                : catalog_.DescOr(kd.id);
            kdesc = TruncateUtf8(CleanSjsonText(kdesc), 220);
            if (kdesc.empty())
                kdesc = Tr("Souvenir equipable a la Croisee des Chemins.", "Equippable Keepsake at the Crossroads.");
            const auto& u_krow = GetUiStrings(active_lang_);
            KsRow row;
            row.canonical_id = ki + 1;
            row.equipped = is_eq;
            row.rank = r;
            row.name = catalog_.NameOr(kd.id);
            row.rank_lbl = std::string(u_krow.rank_lbl) + " " + std::to_string(r) + " (" +
                           ((r == 3) ? u_krow.rar_epic : (r == 2) ? u_krow.rar_rare : u_krow.rar_common) + ")";
            row.icon = std::move(kicon);
            row.desc = std::move(kdesc);
            unlocked_ks.push_back(std::move(row));
        }
        for (int i = 0; i < 33; ++i)
            visible_keepsake_ids_[i] = 0;
        const int ks_emit = std::min<int>(33, static_cast<int>(unlocked_ks.size()));
        if (ks_emit > 0 && keepsake_sel_ >= ks_emit)
            keepsake_sel_ = 0;
        if (host.publish_i64)
            host.publish_i64(host.userdata, "ks.count", static_cast<std::int64_t>(ks_emit));
        for (int i = 0; i < ks_emit; ++i) {
            visible_keepsake_ids_[i] = unlocked_ks[i].canonical_id;
            PublishIndexedI64(host, "ks", i, "on", 1);
            PublishIndexedI64(host, "ks", i, "sel", (i == keepsake_sel_) ? 1 : 0);
            PublishIndexedI64(host, "ks", i, "equipped", unlocked_ks[i].equipped ? 1 : 0);
            PublishIndexedText(host, "ks", i, "name", unlocked_ks[i].name);
            PublishIndexedText(host, "ks", i, "rank", unlocked_ks[i].rank_lbl);
            PublishIndexedText(host, "ks", i, "icon", unlocked_ks[i].icon);
        }
        if (ks_emit > 0 && keepsake_sel_ < ks_emit) {
            const auto& sk = unlocked_ks[static_cast<std::size_t>(keepsake_sel_)];
            if (host.publish_i64)
                host.publish_i64(host.userdata, "ks.sel.on", 1);
            if (host.publish_text) {
                host.publish_text(host.userdata, "ks.sel.name", sk.name.c_str());
                host.publish_text(host.userdata, "ks.sel.rank", sk.rank_lbl.c_str());
                host.publish_text(host.userdata, "ks.sel.icon", sk.icon.c_str());
                host.publish_text(host.userdata, "ks.sel.desc", sk.desc.c_str());
            }
        } else if (host.publish_i64) {
            host.publish_i64(host.userdata, "ks.sel.on", 0);
        }
        std::string fam_id;
        if (auto fam = LuaReader::GetField(host, cached_game_state_, "EquippedFamiliar");
            fam && fam->IsString()) {
            if (auto s = LuaReader::ReadString(host, fam->val_u64, 64)) {
                fam_id = *s;
                host.publish_text(host.userdata, "stuff.familiar", catalog_.NameOr(fam_id).c_str());
                const char* ficon = nullptr;
                if (fam_id == "FrogFamiliar") ficon = "module:hades2:tex:GUI\\Screens\\FamiliarIcons\\familiars_frog_01";
                else if (fam_id == "CatFamiliar") ficon = "module:hades2:tex:GUI\\Screens\\FamiliarIcons\\familiars_cat_01";
                else if (fam_id == "HoundFamiliar") ficon = "module:hades2:tex:GUI\\Screens\\FamiliarIcons\\familiars_hound_01";
                else if (fam_id == "PolecatFamiliar") ficon = "module:hades2:tex:GUI\\Screens\\FamiliarIcons\\familiars_polecat_01";
                else if (fam_id == "RavenFamiliar") ficon = "module:hades2:tex:GUI\\Screens\\FamiliarIcons\\familiars_raven_01";
                if (ficon)
                    host.publish_text(host.userdata, "stuff.familiar_icon", ficon);
            }
        }
        std::string tool_id;
        if (!fam_id.empty() && cached_globals_) {
            if (auto fd = LuaReader::GetField(host, cached_globals_, "FamiliarData");
                fd && fd->IsTable()) {
                if (auto fe = LuaReader::GetField(host, fd->val_u64, fam_id);
                    fe && fe->IsTable()) {
                    if (auto lt = LuaReader::GetField(host, fe->val_u64, "LinkedTool");
                        lt && lt->IsString()) {
                        if (auto s = LuaReader::ReadString(host, lt->val_u64, 64))
                            tool_id = *s;
                    }
                }
            }
        }
        if (tool_id.empty()) {
            if (auto tool = LuaReader::GetField(host, cached_game_state_, "EquippedTool");
                tool && tool->IsString()) {
                if (auto s = LuaReader::ReadString(host, tool->val_u64, 64))
                    tool_id = *s;
            }
        }
        if (!tool_id.empty()) {
            host.publish_text(host.userdata, "stuff.tool", catalog_.NameOr(tool_id).c_str());
            const char* ticon = "module:hades2:tex:GUI\\Icons\\Gather";
            if (tool_id.find("Pickaxe") != std::string::npos) ticon = "module:hades2:tex:GUI\\Icons\\Pickaxe";
            else if (tool_id.find("Shovel") != std::string::npos) ticon = "module:hades2:tex:GUI\\Icons\\Shovel";
            else if (tool_id.find("Fishing") != std::string::npos) ticon = "module:hades2:tex:GUI\\Icons\\FishingRod";
            else if (tool_id.find("Exorcism") != std::string::npos) ticon = "module:hades2:tex:GUI\\Icons\\ExorcismBook";
            host.publish_text(host.userdata, "stuff.tool_icon", ticon);
        }
    }

    auto lookup_res_icon = [&](std::string_view rid) -> std::string {
        return LookupResourceIcon(host, cached_globals_, rid);
    };

    struct ReagentDef {
        const char* key;
        const char* fr_fb;
        const char* en_fb;
    };
    static constexpr ReagentDef kReagents[]{
        {"MetaCardPointsCommon", "Cendres", "Ash"},
        {"MemPointsCommon", "Psyche", "Psyche"},
        {"CardUpgradePoints", "Poussiere de Lune", "Moon Dust"},
        {"WeaponPointsRare", "Cauchemar", "Nightmare"},
        {"OreFSilver", "Argent", "Silver"},
        {"OreGLime", "Calcaire", "Limestone"},
        {"OreNBronze", "Bronze", "Bronze"},
        {"PlantFMoly", "Moly", "Moly"},
    };
    std::uint64_t res_tbl = 0;
    if (auto res = LuaReader::GetField(host, cached_game_state_, "Resources");
        res && res->IsTable()) {
        res_tbl = res->val_u64;
        int idx = 0;
        for (const auto& rd : kReagents) {
            std::int64_t count = 0;
            if (auto v = LuaReader::GetField(host, res_tbl, rd.key); v && v->IsNumber())
                count = RoundI64(v->AsNumber());
            std::string rname = catalog_.NameOr(rd.key);
            if (rname == rd.key)
                rname = Tr(rd.fr_fb, rd.en_fb);
            PublishIndexedText(host, "stuff.reagents", idx, "name", rname);
            PublishIndexedText(host, "stuff.reagents", idx, "icon", lookup_res_icon(rd.key));
            PublishIndexedI64(host, "stuff.reagents", idx, "count", count);
            ++idx;
        }
    }

    // Full paginated Inventory (all owned Resources: currencies, mining ores, plants, seeds, boss drops)
    const auto& u_inv = GetUiStrings(active_lang_);
    struct InvItem {
        std::string id;
        std::string name;
        std::string cat;
        int cat_code = 0; // 0=currencies, 1=mining, 2=farming, 3=boss
        std::string icon;
        std::int64_t count = 0;
    };
    std::vector<InvItem> inv_all;
    if (res_tbl) {
        LuaReader::ForEachHash(host, res_tbl, [&](std::string_view key, const LuaReader::TValue& val) {
            if (!val.IsNumber() || key == "Money")
                return;
            const std::int64_t cnt = RoundI64(val.AsNumber());
            if (cnt <= 0)
                return;
            int cat_code = 0;
            std::string cat = u_inv.cat_currencies;
            if (key.starts_with("Ore")) {
                cat_code = 1;
                cat = u_inv.cat_mining;
            } else if (key.starts_with("Plant") || key.find("Seed") != std::string_view::npos) {
                cat_code = 2;
                cat = u_inv.cat_farming;
            } else if (key.starts_with("Mixer")) {
                cat_code = 3;
                cat = Tr("Boss", "Guardian");
            }
            inv_all.push_back(InvItem{std::string(key), catalog_.NameOr(key), cat, cat_code,
                                      lookup_res_icon(key), cnt});
        });
    }
    std::sort(inv_all.begin(), inv_all.end(), [](const InvItem& a, const InvItem& b) {
        if (a.count != b.count)
            return a.count > b.count;
        return a.name < b.name;
    });

    const char* kInvCats[4]{u_inv.all_lbl, u_inv.cat_mining, u_inv.cat_farming, u_inv.cat_currencies};
    if (host.publish_text)
        host.publish_text(host.userdata, "inv.category", kInvCats[inv_cat_ % 4]);
    if (host.publish_i64) {
        for (int c = 0; c < 4; ++c) {
            char key[16];
            std::snprintf(key, sizeof(key), "inv.cat_%d", c);
            host.publish_i64(host.userdata, key, (inv_cat_ % 4) == c ? 1 : 0);
        }
    }
    std::vector<const InvItem*> inv_filt;
    for (const auto& it : inv_all) {
        if (inv_cat_ == 0 ||
            (inv_cat_ == 1 && it.cat_code == 1) ||
            (inv_cat_ == 2 && it.cat_code == 2) ||
            (inv_cat_ == 3 && (it.cat_code == 0 || it.cat_code == 3))) {
            inv_filt.push_back(&it);
        }
    }
    constexpr int kMaxInv = 48; // Continuous native 2-col scroll list
    inv_page_ = 0;
    const int inv_emit = std::min<int>(kMaxInv, static_cast<int>(inv_filt.size()));
    if (host.publish_i64) {
        host.publish_i64(host.userdata, "inv.count", static_cast<std::int64_t>(inv_emit));
        host.publish_i64(host.userdata, "inv.page", 1);
        host.publish_i64(host.userdata, "inv.pages", 1);
    }
    for (int i = 0; i < inv_emit; ++i) {
        PublishIndexedI64(host, "inv", i, "on", 1);
        PublishIndexedText(host, "inv", i, "name", inv_filt[i]->name);
        PublishIndexedText(host, "inv", i, "cat", inv_filt[i]->cat);
        PublishIndexedText(host, "inv", i, "icon", inv_filt[i]->icon);
        PublishIndexedI64(host, "inv", i, "count", inv_filt[i]->count);
    }

    // Crossroads Garden Plots (GardenPlots is keyed by integer ObjectId, so use ForEachHashEntries)
    struct PlotRow {
        std::int64_t id = 0;
        std::string name;
        std::string icon;
        std::string status;
        std::string yield;
        std::int64_t ready = 0;
        bool is_empty = false;
    };
    std::uint64_t garden_seeds_tbl = 0;
    std::vector<std::int64_t> plot_order;
    if (cached_globals_) {
        if (auto gd = LuaReader::GetField(host, cached_globals_, "GardenData"); gd && gd->IsTable()) {
            if (auto st = LuaReader::GetField(host, gd->val_u64, "Seeds"); st && st->IsTable())
                garden_seeds_tbl = st->val_u64;
            if (auto po = LuaReader::GetField(host, gd->val_u64, "PlotOrder"); po && po->IsTable()) {
                for (const auto& pv : LuaReader::ReadArray(host, po->val_u64, 16)) {
                    if (pv.IsNumber())
                        plot_order.push_back(RoundI64(pv.AsNumber()));
                }
            }
        }
    }
    std::vector<PlotRow> plots;
    if (auto gp = LuaReader::GetField(host, cached_game_state_, "GardenPlots");
        gp && gp->IsTable()) {
        LuaReader::ForEachHashEntries(host, gp->val_u64, [&](const LuaReader::TValue& pk,
                                                             const LuaReader::TValue& pv) {
            if (!pv.IsTable())
                return;
            PlotRow pr;
            if (pk.IsNumber())
                pr.id = RoundI64(pk.AsNumber());
            std::string seed_id;
            if (auto sn = LuaReader::GetField(host, pv.val_u64, "SeedName"); sn && sn->IsString()) {
                if (auto s = LuaReader::ReadString(host, sn->val_u64, 64))
                    seed_id = *s;
            }
            if (seed_id.empty()) {
                pr.is_empty = true;
                pr.name = Tr("Parcelle vide", "Empty Plot");
                pr.icon = "module:hades2:tex:GUI\\Screens\\CriticalItemShop\\Icons\\cauldron_soil";
                pr.status = Tr("Prete a planter", "Ready to plant");
                pr.yield = Tr("Planter a la Croisee", "Plant at Crossroads");
                plots.push_back(std::move(pr));
                return;
            }
            pr.name = catalog_.NameOr(seed_id);
            pr.icon = lookup_res_icon(seed_id);

            // Resolve target plant from OutcomeKey in GardenData.Seeds[seed_id].RandomOutcomes
            if (garden_seeds_tbl) {
                if (auto sd = LuaReader::GetField(host, garden_seeds_tbl, seed_id);
                    sd && sd->IsTable()) {
                    std::size_t out_idx = 0;
                    if (auto ok = LuaReader::GetField(host, pv.val_u64, "OutcomeKey");
                        ok && ok->IsNumber()) {
                        const auto iv = RoundI64(ok->AsNumber());
                        if (iv >= 1)
                            out_idx = static_cast<std::size_t>(iv - 1);
                    }
                    if (auto ros = LuaReader::GetField(host, sd->val_u64, "RandomOutcomes");
                        ros && ros->IsTable()) {
                        auto ro_arr = LuaReader::ReadArray(host, ros->val_u64, 16);
                        if (out_idx < ro_arr.size() && ro_arr[out_idx].IsTable()) {
                            if (auto ar = LuaReader::GetField(host, ro_arr[out_idx].val_u64, "AddResources");
                                ar && ar->IsTable()) {
                                if (auto pid = LuaReader::FirstStringKey(host, ar->val_u64)) {
                                    pr.yield = std::string(Tr("Donne : ", "Yields: ")) + catalog_.NameOr(*pid);
                                }
                            }
                        }
                    }
                }
            }
            if (pr.yield.empty())
                pr.yield = (seed_id == "SeedMystery")
                               ? Tr("Plante aleatoire", "Mystery plant")
                               : Tr("Culture en pousse", "Growing crop");

            auto rem_tv = LuaReader::GetField(host, pv.val_u64, "GrowTimeRemaining");
            const bool has_rem = (rem_tv && rem_tv->IsNumber());
            const std::int64_t rem_val = has_rem ? RoundI64(rem_tv->AsNumber()) : -1;
            if (has_rem && rem_val > 0) {
                char buf[48];
                std::snprintf(buf, sizeof(buf),
                              Tr("Fin dans %lld combat%s", "%lld encounter%s left"),
                              static_cast<long long>(rem_val), (rem_val > 1) ? "s" : "");
                pr.status = buf;
            } else if ((has_rem && rem_val <= 0) ||
                       IsTrueBoolField(host, pv.val_u64, "ReadyForHarvest")) {
                pr.ready = 1;
                pr.status = Tr("Prete a recolter !", "Ready to harvest!");
            } else {
                pr.status = Tr("En pousse", "Growing");
            }
            plots.push_back(std::move(pr));
        });
    }
    if (!plot_order.empty() && plots.size() > 1) {
        auto rank_of = [&](std::int64_t id) {
            for (std::size_t k = 0; k < plot_order.size(); ++k) {
                if (plot_order[k] == id)
                    return k;
            }
            return plot_order.size();
        };
        std::sort(plots.begin(), plots.end(), [&](const PlotRow& a, const PlotRow& b) {
            return rank_of(a.id) < rank_of(b.id);
        });
    }
    int ready_cnt = 0;
    int planted_cnt = 0;
    for (const auto& p : plots) {
        if (p.ready)
            ++ready_cnt;
        if (!p.is_empty)
            ++planted_cnt;
    }
    if (host.publish_i64) {
        host.publish_i64(host.userdata, "garden.count", static_cast<std::int64_t>(plots.size()));
        host.publish_i64(host.userdata, "garden.ready_count", static_cast<std::int64_t>(ready_cnt));
        host.publish_i64(host.userdata, "garden.planted_count", static_cast<std::int64_t>(planted_cnt));
    }
    for (int i = 0; i < 6; ++i) {
        if (static_cast<std::size_t>(i) < plots.size()) {
            PublishIndexedI64(host, "garden", i, "on", 1);
            PublishIndexedText(host, "garden", i, "name", plots[i].name);
            PublishIndexedText(host, "garden", i, "icon", plots[i].icon);
            PublishIndexedText(host, "garden", i, "status", plots[i].status);
            PublishIndexedText(host, "garden", i, "yield", plots[i].yield);
            PublishIndexedI64(host, "garden", i, "ready", plots[i].ready);
        } else {
            PublishIndexedI64(host, "garden", i, "on", 0);
            PublishIndexedText(host, "garden", i, "name", "");
            PublishIndexedText(host, "garden", i, "icon", "");
            PublishIndexedText(host, "garden", i, "status", "");
            PublishIndexedText(host, "garden", i, "yield", "");
        }
    }

    // Available seeds in inventory (ready to plant in the Garden)
    struct SeedDef {
        const char* id;
        int grow_combats;
        const char* plant_id;
    };
    static constexpr SeedDef kKnownSeeds[]{
        {"SeedMystery",            11, nullptr},
        {"PlantFNightshadeSeed",    5, "PlantFNightshade"},
        {"PlantGCattailSeed",       9, "PlantGCattail"},
        {"PlantHWheatSeed",        13, "PlantHWheat"},
        {"PlantIPoppySeed",        41, "PlantIPoppy"},
        {"PlantNGarlicSeed",        5, "PlantNGarlic"},
        {"PlantOMandrakeSeed",     19, "PlantOMandrake"},
        {"PlantPOliveSeed",        53, "PlantPOlive"},
        {"PlantQSnakereedSeed",    77, "PlantQSnakereed"},
        {"PlantChaosThalamusSeed",  7, "PlantChaosThalamus"},
    };
    struct SeedRow {
        std::string name;
        std::string icon;
        std::string time;
        std::int64_t count = 0;
        int seed_idx = 0; // 1-based index into kKnownSeeds for Lua bridge
    };
    std::vector<SeedRow> avail_seeds;
    if (res_tbl) {
        int sd_idx = 0;
        for (const auto& sd : kKnownSeeds) {
            ++sd_idx;
            std::int64_t cnt = 0;
            if (auto sv = LuaReader::GetField(host, res_tbl, sd.id); sv && sv->IsNumber())
                cnt = RoundI64(sv->AsNumber());
            if (cnt <= 0)
                continue;
            int gtime = sd.grow_combats;
            if (garden_seeds_tbl) {
                if (auto se = LuaReader::GetField(host, garden_seeds_tbl, sd.id); se && se->IsTable()) {
                    if (auto gm = LuaReader::GetField(host, se->val_u64, "GrowTimeMin");
                        gm && gm->IsNumber()) {
                        gtime = static_cast<int>(std::max<std::int64_t>(1, RoundI64(gm->AsNumber())));
                    }
                }
            }
            std::string plant_lbl = sd.plant_id ? catalog_.NameOr(sd.plant_id)
                                              : Tr("Plante mystere", "Mystery plant");
            char tbuf[56];
            std::snprintf(tbuf, sizeof(tbuf),
                          Tr("%d combat%s (%s)", "%d encounter%s (%s)"),
                          gtime, (gtime > 1) ? "s" : "", plant_lbl.c_str());
            avail_seeds.push_back(SeedRow{
                catalog_.NameOr(sd.id),
                lookup_res_icon(sd.id),
                tbuf,
                cnt,
                sd_idx,
            });
        }
    }
    for (int i = 0; i < 10; ++i)
        visible_seed_ids_[i] = 0;
    const int seed_emit = std::min<int>(10, static_cast<int>(avail_seeds.size()));
    if (host.publish_i64)
        host.publish_i64(host.userdata, "seeds.count", static_cast<std::int64_t>(seed_emit));
    for (int i = 0; i < seed_emit; ++i) {
        visible_seed_ids_[i] = avail_seeds[i].seed_idx;
        PublishIndexedI64(host, "seeds", i, "on", 1);
        PublishIndexedText(host, "seeds", i, "name", avail_seeds[i].name);
        PublishIndexedText(host, "seeds", i, "icon", avail_seeds[i].icon);
        PublishIndexedText(host, "seeds", i, "time", avail_seeds[i].time);
        PublishIndexedI64(host, "seeds", i, "count", avail_seeds[i].count);
    }
}

void Reader::SampleRelations(const EdenDsmodHostApi& host) {
    if (!cached_game_state_)
        return;
    auto gr = LuaReader::GetField(host, cached_game_state_, "GiftRecord");
    if (!gr || !gr->IsTable())
        return;

    bool empathy_unlocked = true;
    if (auto wua = LuaReader::GetField(host, cached_game_state_, "WorldUpgradesAdded");
        wua && wua->IsTable()) {
        empathy_unlocked = IsTrueBoolField(host, wua->val_u64, "WorldUpgradeRelationshipBar");
    }

    std::uint64_t gtl_tbl = 0;
    if (auto gtl = LuaReader::GetField(host, cached_game_state_, "GiftTextLinesOrderRecord");
        gtl && gtl->IsTable()) {
        gtl_tbl = gtl->val_u64;
    }
    std::uint64_t tlr_tbl = 0;
    if (auto tlr = LuaReader::GetField(host, cached_game_state_, "TextLinesRecord");
        tlr && tlr->IsTable()) {
        tlr_tbl = tlr->val_u64;
    }

    auto get_global_tbl = [&](const char* key) -> std::uint64_t {
        if (!cached_globals_)
            return 0;
        if (auto tv = LuaReader::GetField(host, cached_globals_, key); tv && tv->IsTable())
            return tv->val_u64;
        return 0;
    };
    const std::uint64_t narr_tbl = get_global_tbl("NarrativeData");
    const std::uint64_t enemy_tbl = get_global_tbl("EnemyData");
    const std::uint64_t loot_tbl = get_global_tbl("LootData");
    const std::uint64_t cons_tbl = get_global_tbl("ConsumableData");
    const std::uint64_t fam_tbl = get_global_tbl("FamiliarData");

    auto find_gift_sets = [&](std::string_view npc) -> std::uint64_t {
        for (std::uint64_t src_tbl : {enemy_tbl, loot_tbl, cons_tbl, fam_tbl}) {
            if (!src_tbl)
                continue;
            if (auto ent = LuaReader::GetField(host, src_tbl, npc); ent && ent->IsTable()) {
                if (auto gs = LuaReader::GetField(host, ent->val_u64, "GiftTextLineSets");
                    gs && gs->IsTable()) {
                    return gs->val_u64;
                }
            }
        }
        return 0;
    };

    struct RelRow {
        std::string name;
        std::int64_t gifts = 0;
        int hearts = 0;
        int hearts_max = 0;
        std::string ratio;
        std::string portrait;
    };
    std::vector<RelRow> list;
    LuaReader::ForEachHash(host, gr->val_u64, [&](std::string_view npc,
                                                  const LuaReader::TValue& val) {
        if (!val.IsTable())
            return;
        // GiftLogic.lua writes BOTH `GiftRecord[name][res] += n` AND `table.insert(..., res)`.
        // Sum numeric hash keys ONLY so offerings are never double-counted.
        std::int64_t total = 0;
        LuaReader::ForEachHash(host, val.val_u64, [&](std::string_view, const LuaReader::TValue& gv) {
            if (gv.IsNumber())
                total += RoundI64(gv.AsNumber());
        });
        if (total <= 0) {
            total = static_cast<std::int64_t>(LuaReader::ReadArray(host, val.val_u64, 32).size());
        }
        if (total <= 0)
            return;

        int track_done = 0;
        int track_total = 0;
        if (narr_tbl) {
            if (auto ne = LuaReader::GetField(host, narr_tbl, npc); ne && ne->IsTable()) {
                if (auto prio = LuaReader::GetField(host, ne->val_u64, "GiftTextLinePriorities");
                    prio && prio->IsTable()) {
                    const std::uint64_t gift_sets = find_gift_sets(npc);
                    for (const auto& ev_tv : LuaReader::ReadArray(host, prio->val_u64, 32)) {
                        if (!ev_tv.IsString())
                            continue;
                        auto ev_name = LuaReader::ReadString(host, ev_tv.val_u64, 64);
                        if (!ev_name || ev_name->empty())
                            continue;
                        bool on_track = true;
                        if (gift_sets) {
                            auto gd = LuaReader::GetField(host, gift_sets, *ev_name);
                            if (!gd || !gd->IsTable() ||
                                !IsTrueBoolField(host, gd->val_u64, "OnGiftTrack")) {
                                on_track = false;
                            }
                        }
                        if (!on_track)
                            continue;
                        ++track_total;
                        if (tlr_tbl) {
                            if (auto rec = LuaReader::GetField(host, tlr_tbl, *ev_name);
                                rec && IsTruthyValue(*rec)) {
                                ++track_done;
                            }
                        }
                    }
                }
            }
        }

        int hearts = 0;
        int hearts_max = 0;
        if (empathy_unlocked) {
            if (track_total > 0) {
                hearts = std::clamp(track_done, 0, 14);
                hearts_max = std::clamp(track_total, hearts, 14);
            } else {
                std::int64_t est = total;
                if (gtl_tbl) {
                    if (auto ge = LuaReader::GetField(host, gtl_tbl, npc); ge && ge->IsTable()) {
                        est = static_cast<std::int64_t>(
                            LuaReader::ReadArray(host, ge->val_u64, 16).size());
                    }
                }
                hearts = static_cast<int>(std::clamp<std::int64_t>(est, 0, 14));
                hearts_max = std::max(hearts, 5);
            }
        }

        std::string ratio;
        if (empathy_unlocked) {
            char buf[32];
            std::snprintf(buf, sizeof(buf), "%d / %d", hearts, hearts_max);
            ratio = buf;
        } else {
            ratio.clear();
        }

        const std::string clean = CleanNpcPortraitId(npc);
        std::string disp = catalog_.NameOr(npc);
        if (disp == npc || disp.starts_with("NPC_")) {
            std::string alt = catalog_.NameOr(clean);
            disp = (alt != clean) ? alt : clean;
        }
        list.push_back(RelRow{std::move(disp), total, hearts, hearts_max, std::move(ratio),
                              "module:hades2:tex:Portraits\\Codex\\CodexPortrait_" + clean});
    });
    std::sort(list.begin(), list.end(),
              [](const RelRow& a, const RelRow& b) {
        if (a.hearts != b.hearts)
            return a.hearts > b.hearts;
        if (a.gifts != b.gifts)
            return a.gifts > b.gifts;
        return a.name < b.name;
    });

    constexpr int kMaxRel = 32;
    rel_page_ = 0;
    const int rel_emit = std::min<int>(kMaxRel, static_cast<int>(list.size()));
    if (host.publish_i64) {
        host.publish_i64(host.userdata, "relations.empathy_unlocked", empathy_unlocked ? 1 : 0);
        host.publish_i64(host.userdata, "relations.count", static_cast<std::int64_t>(rel_emit));
        host.publish_i64(host.userdata, "relations.page", 1);
        host.publish_i64(host.userdata, "relations.pages", 1);
    }
    for (int i = 0; i < rel_emit; ++i) {
        PublishIndexedI64(host, "relations", i, "on", 1);
        PublishIndexedI64(host, "relations", i, "locked", empathy_unlocked ? 0 : 1);
        PublishIndexedI64(host, "relations", i, "hearts", list[i].hearts);
        PublishIndexedI64(host, "relations", i, "hearts_max", list[i].hearts_max);
        PublishIndexedText(host, "relations", i, "name", list[i].name);
        PublishIndexedI64(host, "relations", i, "gifts", list[i].gifts);
        PublishIndexedText(host, "relations", i, "ratio", list[i].ratio);
        PublishIndexedText(host, "relations", i, "portrait", list[i].portrait);
        for (int h = 1; h <= 14; ++h) {
            char sk[8];
            char hk[8];
            std::snprintf(sk, sizeof(sk), "s%d", h);
            std::snprintf(hk, sizeof(hk), "h%d", h);
            PublishIndexedI64(host, "relations", i, sk,
                              (empathy_unlocked && list[i].hearts_max >= h) ? 1 : 0);
            PublishIndexedI64(host, "relations", i, hk,
                              (empathy_unlocked && list[i].hearts >= h) ? 1 : 0);
        }
    }
}

void Reader::SampleCodex(const EdenDsmodHostApi& host) {
    const auto& u_cdx = GetUiStrings(active_lang_);
    static constexpr const char* kCatKeys[]{"Tout", "Dieux", "Personnages", "Ennemis"};
    const char* kCatLabels[4]{u_cdx.all_lbl, u_cdx.olympians, u_cdx.characters, u_cdx.enemies};
    auto translate_cat = [&](std::string_view key) -> const char* {
        if (key == "Dieux") return u_cdx.olympians;
        if (key == "Ennemis") return u_cdx.enemies;
        return u_cdx.characters;
    };
    if (host.publish_text)
        host.publish_text(host.userdata, "codex.category", kCatLabels[codex_cat_ % 4]);
    if (host.publish_i64) {
        for (int c = 0; c < 4; ++c) {
            char key[16];
            std::snprintf(key, sizeof(key), "codex.cat_%d", c);
            host.publish_i64(host.userdata, key, (codex_cat_ % 4) == c ? 1 : 0);
        }
    }

    std::vector<const CodexItem*> filtered;
    const char* want_cat = kCatKeys[codex_cat_ % 4];
    for (const auto& item : codex_items_) {
        if (codex_cat_ == 0 || item.category == want_cat)
            filtered.push_back(&item);
    }

    constexpr int kMaxCodex = 160;
    codex_page_ = 0;
    const int codex_emit = std::min<int>(kMaxCodex, static_cast<int>(filtered.size()));
    if (codex_emit > 0 && codex_sel_ >= codex_emit)
        codex_sel_ = 0;
    if (host.publish_i64) {
        host.publish_i64(host.userdata, "codex.count", static_cast<std::int64_t>(codex_emit));
        host.publish_i64(host.userdata, "codex.page", 1);
        host.publish_i64(host.userdata, "codex.pages", 1);
    }
    for (int i = 0; i < codex_emit; ++i) {
        PublishIndexedI64(host, "codex", i, "on", 1);
        PublishIndexedI64(host, "codex", i, "sel", (i == codex_sel_) ? 1 : 0);
        PublishIndexedText(host, "codex", i, "name", filtered[i]->title);
        PublishIndexedText(host, "codex", i, "desc", TruncateUtf8(filtered[i]->desc, 140));
        PublishIndexedText(host, "codex", i, "icon", filtered[i]->icon);
    }
    if (codex_emit > 0) {
        const auto* csel = filtered[static_cast<std::size_t>(codex_sel_)];
        if (host.publish_i64)
            host.publish_i64(host.userdata, "codex.sel.on", 1);
        if (host.publish_text) {
            host.publish_text(host.userdata, "codex.sel.name", csel->title.c_str());
            host.publish_text(host.userdata, "codex.sel.cat", translate_cat(csel->category));
            host.publish_text(host.userdata, "codex.sel.icon", csel->icon.c_str());
            host.publish_text(host.userdata, "codex.sel.desc", csel->desc.c_str());
        }
    } else if (host.publish_i64) {
        host.publish_i64(host.userdata, "codex.sel.on", 0);
    }
}

void Reader::SampleArcana(const EdenDsmodHostApi& host) {
    if (!cached_game_state_)
        return;
    auto mus = LuaReader::GetField(host, cached_game_state_, "MetaUpgradeState");
    if (!mus || !mus->IsTable())
        return;

    std::uint64_t card_data_tbl = 0;
    std::uint64_t trait_data_tbl = 0;
    if (cached_globals_) {
        if (auto mcd = LuaReader::GetField(host, cached_globals_, "MetaUpgradeCardData");
            mcd && mcd->IsTable()) {
            card_data_tbl = mcd->val_u64;
        }
        if (auto td = LuaReader::GetField(host, cached_globals_, "TraitData");
            td && td->IsTable()) {
            trait_data_tbl = td->val_u64;
        }
    }

    struct CardRow {
        std::string id;
        std::string name;
        std::string desc;
        std::string art;
        std::string status;
        std::string upgrade_info;
        std::string next_bonus;
        std::int64_t cost = 0;
        std::int64_t rank = 1;
        std::int64_t max_rank = 3;
        bool equipped = false;
        bool unlocked = false;
    };
    std::vector<CardRow> cards;
    std::int64_t equipped_cnt = 0;
    std::int64_t unlocked_cnt = 0;
    std::int64_t grasp_used = 0;

    auto process_card = [&](std::string_view card_id, std::uint64_t st_tbl) {
        const bool eq = st_tbl && IsTrueBoolField(host, st_tbl, "Equipped");
        const bool unl = st_tbl && (eq || IsTrueBoolField(host, st_tbl, "Unlocked"));
        std::int64_t lvl = 1;
        if (st_tbl) {
            if (auto lv = LuaReader::GetField(host, st_tbl, "Level"); lv && lv->IsNumber())
                lvl = std::max<std::int64_t>(1, RoundI64(lv->AsNumber()));
        }

        CardRow cr;
        cr.id = std::string(card_id);
        cr.equipped = eq;
        cr.unlocked = unl;
        cr.rank = lvl;
        cr.name = catalog_.NameOr(card_id);
        std::string trait_name;

        if (card_data_tbl) {
            if (auto cd = LuaReader::GetField(host, card_data_tbl, card_id); cd && cd->IsTable()) {
                if (auto c = LuaReader::GetField(host, cd->val_u64, "Cost"); c && c->IsNumber())
                    cr.cost = RoundI64(c->AsNumber());
                if (auto im = LuaReader::GetField(host, cd->val_u64, "Image");
                    im && im->IsString()) {
                    if (auto s = LuaReader::ReadString(host, im->val_u64, 64))
                        cr.art = "module:hades2:tex:" + *s;
                }
                if (auto tn = LuaReader::GetField(host, cd->val_u64, "TraitName");
                    tn && tn->IsString()) {
                    if (auto s = LuaReader::ReadString(host, tn->val_u64, 64))
                        trait_name = *s;
                }
                if (auto urc = LuaReader::GetField(host, cd->val_u64, "UpgradeResourceCost");
                    urc && urc->IsTable()) {
                    auto tiers = LuaReader::ReadArray(host, urc->val_u64, 8);
                    cr.max_rank = static_cast<std::int64_t>(tiers.size()) + 1;
                    const std::size_t next_idx = static_cast<std::size_t>(std::max<std::int64_t>(0, lvl - 1));
                    if (next_idx < tiers.size() && tiers[next_idx].IsTable()) {
                        std::string cost_parts;
                        LuaReader::ForEachHash(host, tiers[next_idx].val_u64,
                                               [&](std::string_view rname, const LuaReader::TValue& rv) {
                            if (!rv.IsNumber())
                                return;
                            const auto q = RoundI64(rv.AsNumber());
                            if (!cost_parts.empty())
                                cost_parts += ", ";
                            cost_parts += std::to_string(q) + " " + catalog_.NameOr(rname);
                        });
                        if (!cost_parts.empty())
                            cr.upgrade_info = std::string(Tr("Ameliorer : ", "Upgrade: ")) + cost_parts;
                    } else if (lvl >= cr.max_rank) {
                        cr.upgrade_info = Tr("Rang maximum", "Max Rank");
                    }
                }
            }
        }
        if (cr.art.empty())
            cr.art = "module:hades2:tex:CardArt_01";
        std::uint64_t td_ent = 0;
        const std::string tkey = !trait_name.empty() ? trait_name : std::string(card_id);
        if (trait_data_tbl) {
            if (auto te = LuaReader::GetField(host, trait_data_tbl, tkey); te && te->IsTable())
                td_ent = te->val_u64;
        }
        std::string desc_id = std::string(card_id);
        if (catalog_.DescOr(desc_id).empty() && !trait_name.empty())
            desc_id = trait_name;
        std::string desc_str = td_ent
            ? FormatTraitDescAtRank(host, catalog_, td_ent, desc_id, static_cast<int>(lvl))
            : catalog_.DescOr(desc_id);
        if (!desc_str.empty())
            cr.desc = TruncateUtf8(CleanSjsonText(desc_str), 220);
        if (lvl >= cr.max_rank) {
            cr.next_bonus = Tr("Bonus au maximum", "Bonus maxed");
        } else if (td_ent) {
            const std::string cur_v = ExtractTraitPrimaryStatAtRank(host, td_ent, static_cast<int>(lvl));
            const std::string nxt_v = ExtractTraitPrimaryStatAtRank(host, td_ent, static_cast<int>(lvl + 1));
            const char* r_word = GetUiStrings(active_lang_).rank_lbl;
            if (!nxt_v.empty() && nxt_v != cur_v) {
                cr.next_bonus = std::string(r_word) + " " + std::to_string(lvl + 1) + " : " + nxt_v +
                                (cur_v.empty() ? "" : (std::string(Tr(" (actuel : ", " (current: ")) + cur_v + ")"));
            } else if (!nxt_v.empty()) {
                cr.next_bonus = std::string(r_word) + " " + std::to_string(lvl + 1) + " : " + nxt_v;
            }
        }
        if (eq) {
            cr.status = Tr("Equipee", "Equipped");
            ++equipped_cnt;
            ++unlocked_cnt;
            grasp_used += cr.cost;
        } else if (unl) {
            cr.status = Tr("Debloquee", "Unlocked");
            ++unlocked_cnt;
        } else {
            cr.status = Tr("Verrouillee", "Locked");
        }
        cards.push_back(std::move(cr));
    };

    LuaReader::ForEachHash(host, mus->val_u64, [&](std::string_view card_id,
                                                   const LuaReader::TValue& val) {
        if (!val.IsTable())
            return;
        auto eq = LuaReader::GetField(host, val.val_u64, "Equipped");
        auto unl = LuaReader::GetField(host, val.val_u64, "Unlocked");
        const bool is_eq = eq && eq->IsBool() && eq->val_u64 != 0;
        const bool is_unl = unl && unl->IsBool() && unl->val_u64 != 0;
        if (!is_eq && !is_unl)
            return;
        process_card(card_id, val.val_u64);
    });

    // Sort: Equipped first, then Unlocked, then Cost desc / Name
    std::sort(cards.begin(), cards.end(), [](const CardRow& a, const CardRow& b) {
        if (a.equipped != b.equipped)
            return a.equipped > b.equipped;
        if (a.rank != b.rank)
            return a.rank > b.rank;
        return a.name < b.name;
    });

    constexpr int kMaxArc = 26; // Continuous 3-col smooth scroll grid
    arcana_page_ = 0;
    const int arc_emit = std::min<int>(kMaxArc, static_cast<int>(cards.size()));
    if (!cards.empty() && arcana_sel_ >= arc_emit)
        arcana_sel_ = 0;

    if (host.publish_i64) {
        host.publish_i64(host.userdata, "arcana.count", equipped_cnt);
        host.publish_i64(host.userdata, "arcana.unlocked", static_cast<std::int64_t>(arc_emit));
        host.publish_i64(host.userdata, "arcana.grasp_used", grasp_used);
        host.publish_i64(host.userdata, "arcana.page", 1);
        host.publish_i64(host.userdata, "arcana.pages", 1);
    }
    for (int i = 0; i < arc_emit; ++i) {
        PublishIndexedI64(host, "arcana", i, "on", 1);
        PublishIndexedI64(host, "arcana", i, "sel", (i == arcana_sel_) ? 1 : 0);
        PublishIndexedI64(host, "arcana", i, "equipped", cards[i].equipped ? 1 : 0);
        PublishIndexedI64(host, "arcana", i, "rank", cards[i].rank);
        PublishIndexedI64(host, "arcana", i, "cost", cards[i].cost);
        PublishIndexedText(host, "arcana", i, "name", cards[i].name);
        PublishIndexedText(host, "arcana", i, "art", cards[i].art);
        PublishIndexedText(host, "arcana", i, "status", cards[i].status);
        PublishIndexedText(host, "arcana", i, "desc", cards[i].desc);
        PublishIndexedText(host, "arcana", i, "next_cost", cards[i].upgrade_info);
    }

    const std::size_t sel = static_cast<std::size_t>(arcana_sel_);
    selected_arcana_id_ = 0;
    static constexpr const char* kArcanaOrder[25]{
        "ChanneledCast", "HealthRegen", "LowManaDamageBonus", "CastCount", "SorceryRegenUpgrade",
        "CastBuff", "BonusHealth", "BonusDodge", "ManaOverTime", "MagicCrit",
        "SprintShield", "LastStand", "MaxHealthPerRoom", "StatusVulnerability", "ChanneledBlock",
        "DoorReroll", "StartingGold", "MetaToRunUpgrade", "RarityBoost", "BonusRarity",
        "TradeOff", "ScreenReroll", "LowHealthBonus", "EpicRarityBoost", "CardDraw",
    };
    if (sel < cards.size()) {
        for (int ai = 0; ai < 25; ++ai) {
            if (cards[sel].id == kArcanaOrder[ai]) {
                selected_arcana_id_ = ai + 1;
                break;
            }
        }
        if (host.publish_i64) {
            host.publish_i64(host.userdata, "arcana.sel.on", 1);
            host.publish_i64(host.userdata, "arcana.sel.rank", cards[sel].rank);
            host.publish_i64(host.userdata, "arcana.sel.max_rank", cards[sel].max_rank);
            host.publish_i64(host.userdata, "arcana.sel.cost", cards[sel].cost);
            host.publish_i64(host.userdata, "arcana.sel.can_toggle",
                             (cards[sel].unlocked && selected_arcana_id_ > 0) ? 1 : 0);
        }
        if (host.publish_text) {
            host.publish_text(host.userdata, "arcana.sel.name", cards[sel].name.c_str());
            host.publish_text(host.userdata, "arcana.sel.art", cards[sel].art.c_str());
            host.publish_text(host.userdata, "arcana.sel.status", cards[sel].status.c_str());
            host.publish_text(host.userdata, "arcana.sel.desc", cards[sel].desc.c_str());
            host.publish_text(host.userdata, "arcana.sel.next_cost", cards[sel].upgrade_info.c_str());
            host.publish_text(host.userdata, "arcana.sel.next_bonus", cards[sel].next_bonus.c_str());
            host.publish_text(host.userdata, "arcana.sel.btn_label",
                              cards[sel].equipped ? Tr("Desactiver (Croisee)", "Unequip (Hub)")
                                                  : Tr("Activer (Croisee)", "Equip (Hub)"));
        }
    } else if (host.publish_i64) {
        host.publish_i64(host.userdata, "arcana.sel.on", 0);
        host.publish_i64(host.userdata, "arcana.sel.can_toggle", 0);
    }
}

void Reader::SampleArmory(const EdenDsmodHostApi& host) {
    if (!cached_game_state_)
        return;

    std::uint64_t weapons_unlocked_tbl = 0;
    if (auto wu = LuaReader::GetField(host, cached_game_state_, "WeaponsUnlocked");
        wu && wu->IsTable()) {
        weapons_unlocked_tbl = wu->val_u64;
    }
    std::uint64_t lwu_tbl = 0;
    if (auto lwu = LuaReader::GetField(host, cached_game_state_, "LastWeaponUpgradeName");
        lwu && lwu->IsTable()) {
        lwu_tbl = lwu->val_u64;
    }
    std::string eq_weapon;
    if (cached_current_run_) {
        if (auto hw = LuaReader::GetPath(host, cached_current_run_, {"Hero", "Weapons"});
            hw && hw->IsTable()) {
            for (const char* pw : {"WeaponStaffSwing", "WeaponDagger", "WeaponTorch",
                                   "WeaponAxe", "WeaponLob", "WeaponSuit"}) {
                if (auto v = LuaReader::GetField(host, hw->val_u64, pw); v && IsTruthyValue(*v)) {
                    eq_weapon = pw;
                    break;
                }
            }
        }
    }
    if (eq_weapon.empty()) {
        if (auto lw = LuaReader::GetField(host, cached_game_state_, "LastWeapon");
            lw && lw->IsString()) {
            if (auto s = LuaReader::ReadString(host, lw->val_u64, 48))
                eq_weapon = *s;
        }
    }

    std::uint64_t trait_data_tbl = 0;
    std::uint64_t shop_data_tbl = 0;
    if (cached_globals_) {
        if (auto td = LuaReader::GetField(host, cached_globals_, "TraitData"); td && td->IsTable())
            trait_data_tbl = td->val_u64;
        if (auto ws = LuaReader::GetField(host, cached_globals_, "WeaponShopItemData");
            ws && ws->IsTable())
            shop_data_tbl = ws->val_u64;
    }

    // Count ranks unlocked per aspect via WeaponShopItemData[unlock].TraitUpgrade == aspect_id
    std::unordered_map<std::string, int> aspect_extra_ranks;
    if (weapons_unlocked_tbl && shop_data_tbl) {
        LuaReader::ForEachHash(host, weapons_unlocked_tbl,
                               [&](std::string_view uname, const LuaReader::TValue& uv) {
            if (!IsTruthyValue(uv))
                return;
            if (auto se = LuaReader::GetField(host, shop_data_tbl, uname); se && se->IsTable()) {
                if (auto tu = LuaReader::GetField(host, se->val_u64, "TraitUpgrade");
                    tu && tu->IsString()) {
                    if (auto aid = LuaReader::ReadString(host, tu->val_u64, 64))
                        aspect_extra_ranks[*aid] += 1;
                }
            }
        });
    }

    struct AspectDef {
        const char* id;
        const char* def_icon;
    };
    struct WeaponDef {
        const char* id;
        const char* portrait;
        AspectDef aspects[4];
    };
    static constexpr WeaponDef kWeapons[6]{
        {"WeaponStaffSwing", "module:hades2:tex:Portraits\\Codex\\CodexPortrait_WeaponStaff",
         {{"BaseStaffAspect", "Hammer_Staff_39"},
          {"StaffClearCastAspect", "Hammer_Staff_40"},
          {"StaffSelfHitAspect", "Hammer_Staff_41"},
          {"StaffRaiseDeadAspect", "Hammer_Staff_42"}}},
        {"WeaponDagger", "module:hades2:tex:Portraits\\Codex\\CodexPortrait_WeaponDagger",
         {{"DaggerBackstabAspect", "Hammer_Daggers_38"},
          {"DaggerBlockAspect", "Hammer_Daggers_39"},
          {"DaggerHomingThrowAspect", "Hammer_Daggers_40"},
          {"DaggerTripleAspect", "Hammer_Daggers_42"}}},
        {"WeaponTorch", "module:hades2:tex:Portraits\\Codex\\CodexPortrait_WeaponTorch",
         {{"TorchSpecialDurationAspect", "Hammer_Torch_39"},
          {"TorchDetonateAspect", "Hammer_Torch_40"},
          {"TorchSprintRecallAspect", "Hammer_Torch_41"},
          {"TorchAutofireAspect", "Hammer_Torch_42"}}},
        {"WeaponAxe", "module:hades2:tex:Portraits\\Codex\\CodexPortrait_WeaponAxe",
         {{"AxeRecoveryAspect", "Hammer_Axe_40"},
          {"AxeArmCastAspect", "Hammer_Axe_41"},
          {"AxePerfectCriticalAspect", "Hammer_Axe_42"},
          {"AxeRallyAspect", "Hammer_Axe_43"}}},
        {"WeaponLob", "module:hades2:tex:Portraits\\Codex\\CodexPortrait_WeaponLob",
         {{"LobAmmoBoostAspect", "Hammer_Lob_13"},
          {"LobCloseAttackAspect", "Hammer_Lob_14"},
          {"LobImpulseAspect", "Hammer_Lob_15"},
          {"LobGunAspect", "Hammer_Lob_16"}}},
        {"WeaponSuit", "module:hades2:tex:Portraits\\Codex\\CodexPortrait_WeaponSuit",
         {{"BaseSuitAspect", "Hammer_Suit_01"},
          {"SuitHexAspect", "Hammer_Suit_02"},
          {"SuitMarkCritAspect", "Hammer_Suit_03"},
          {"SuitComboAspect", "Hammer_Suit_16"}}},
    };

    struct AspectRow {
        std::string name;
        std::string status;
        std::string icon;
        std::string desc;
        std::string full_desc;
        std::string tiers[5];
        bool unlocked = false;
        bool equipped = false;
        int rank = 0;
    };
    struct WeaponRow {
        std::string name;
        std::string status;
        std::string active_aspect;
        std::string icon;
        bool unlocked = false;
        bool equipped = false;
        std::vector<AspectRow> aspects;
    };

    const auto& ui_arm = GetUiStrings(active_lang_);
    const char* kRankLabels[5]{ui_arm.rar_common, ui_arm.rar_rare, ui_arm.rar_epic,
                               ui_arm.rar_heroic, ui_arm.rar_legendary};
    std::vector<WeaponRow> weapons;
    for (const auto& wd : kWeapons) {
        WeaponRow wr;
        wr.name = TranslateWeaponForLang(wd.id, active_lang_, catalog_);
        wr.icon = wd.portrait;
        wr.equipped = (eq_weapon == wd.id);

        bool unlocked = wr.equipped;
        if (!unlocked && weapons_unlocked_tbl) {
            if (auto uv = LuaReader::GetField(host, weapons_unlocked_tbl, wd.id);
                uv && IsTruthyValue(*uv)) {
                unlocked = true;
            }
        }
        std::string active_asp;
        if (lwu_tbl) {
            if (auto av = LuaReader::GetField(host, lwu_tbl, wd.id); av && av->IsString()) {
                if (auto s = LuaReader::ReadString(host, av->val_u64, 64))
                    active_asp = *s;
            }
        }
        if (!active_asp.empty())
            unlocked = true;
        if (unlocked && active_asp.empty())
            active_asp = wd.aspects[0].id;
        wr.unlocked = unlocked;

        int unlocked_asps = 0;
        for (int a = 0; a < 4; ++a) {
            const auto& ad = wd.aspects[a];
            AspectRow ar;
            ar.name = catalog_.NameOr(ad.id);
            ar.equipped = (unlocked && active_asp == ad.id);
            bool asp_ok = (a == 0 && unlocked) || ar.equipped;
            if (!asp_ok && weapons_unlocked_tbl) {
                if (auto uv = LuaReader::GetField(host, weapons_unlocked_tbl, ad.id);
                    uv && IsTruthyValue(*uv)) {
                    asp_ok = true;
                }
            }
            ar.unlocked = asp_ok;
            if (asp_ok) {
                ++unlocked_asps;
                const int extra = aspect_extra_ranks.count(ad.id) ? aspect_extra_ranks[ad.id] : 0;
                ar.rank = std::clamp(1 + extra, 1, 5);
                char sbuf[40];
                std::snprintf(sbuf, sizeof(sbuf), "%s%s %d / 5",
                              ar.equipped ? Tr("Equipe - ", "Equipped - ") : "",
                              ui_arm.rank_lbl, ar.rank);
                ar.status = sbuf;
            } else {
                ar.rank = 0;
                ar.status = Tr("Verrouille", "Locked");
            }

            std::string raw_ic = ad.def_icon;
            std::uint64_t td_ent = 0;
            if (trait_data_tbl) {
                if (auto te = LuaReader::GetField(host, trait_data_tbl, ad.id);
                    te && te->IsTable()) {
                    td_ent = te->val_u64;
                    if (auto iv = LuaReader::GetField(host, td_ent, "Icon"); iv && iv->IsString()) {
                        if (auto s = LuaReader::ReadString(host, iv->val_u64, 64))
                            raw_ic = *s;
                    }
                }
            }
            ar.icon = "module:hades2:tex:" + raw_ic;

            std::string raw_desc = CleanSjsonText(
                FormatTraitDescAtRank(host, catalog_, td_ent, ad.id, std::max(1, ar.rank)));
            if (raw_desc.empty())
                raw_desc = Tr("Aspect nocturne ameliorable a la Croisee.", "Nocturnal Aspect upgradable at the Crossroads.");
            ar.full_desc = TruncateUtf8(raw_desc, 320);
            ar.desc = TruncateUtf8(raw_desc, 140);
            for (int r = 1; r <= 5; ++r) {
                std::string sv = ExtractTraitPrimaryStatAtRank(host, td_ent, r);
                char tbuf[96];
                if (!sv.empty()) {
                    std::snprintf(tbuf, sizeof(tbuf), "%s %d (%s) : %s%s", ui_arm.rank_lbl, r,
                                  kRankLabels[r - 1], sv.c_str(),
                                  (ar.rank == r) ? Tr("  [Actuel]", "  [Current]") : "");
                } else {
                    std::snprintf(tbuf, sizeof(tbuf), "%s %d (%s)%s", ui_arm.rank_lbl, r,
                                  kRankLabels[r - 1],
                                  (ar.rank == r) ? Tr("  [Actuel]", "  [Current]") : "");
                }
                ar.tiers[r - 1] = tbuf;
            }
            wr.aspects.push_back(std::move(ar));
        }

        if (!unlocked) {
            wr.status = Tr("Verrouillee", "Locked");
            wr.active_aspect = Tr("A forger", "Unforged");
        } else {
            wr.active_aspect = catalog_.NameOr(active_asp);
            char buf[40];
            std::snprintf(buf, sizeof(buf), "%s%d / 4 Aspects",
                          wr.equipped ? Tr("Equipee - ", "Equipped - ") : "", unlocked_asps);
            wr.status = buf;
        }
        weapons.push_back(std::move(wr));
    }

    if (weapons_sel_ >= static_cast<int>(weapons.size()))
        weapons_sel_ = 0;
    if (host.publish_i64)
        host.publish_i64(host.userdata, "weapons.count", static_cast<std::int64_t>(weapons.size()));
    for (int i = 0; i < static_cast<int>(weapons.size()); ++i) {
        const auto& w = weapons[static_cast<std::size_t>(i)];
        PublishIndexedI64(host, "weapons", i, "on", 1);
        PublishIndexedI64(host, "weapons", i, "sel", (i == weapons_sel_) ? 1 : 0);
        PublishIndexedI64(host, "weapons", i, "unlocked", w.unlocked ? 1 : 0);
        PublishIndexedI64(host, "weapons", i, "equipped", w.equipped ? 1 : 0);
        PublishIndexedText(host, "weapons", i, "name", w.name);
        PublishIndexedText(host, "weapons", i, "status", w.status);
        PublishIndexedText(host, "weapons", i, "aspect", w.active_aspect);
        PublishIndexedText(host, "weapons", i, "icon", w.icon);
    }
    const auto& wsel = weapons[static_cast<std::size_t>(weapons_sel_)];
    if (host.publish_i64) {
        host.publish_i64(host.userdata, "weapons.sel.on", 1);
        host.publish_i64(host.userdata, "weapons.sel.aspect_count",
                         static_cast<std::int64_t>(wsel.aspects.size()));
    }
    if (host.publish_text) {
        host.publish_text(host.userdata, "weapons.sel.name", wsel.name.c_str());
        host.publish_text(host.userdata, "weapons.sel.status", wsel.status.c_str());
        host.publish_text(host.userdata, "weapons.sel.icon", wsel.icon.c_str());
    }
    if (weapon_aspect_sel_ < 0 || weapon_aspect_sel_ >= 4)
        weapon_aspect_sel_ = 0;
    for (int k = 0; k < 4; ++k) {
        const auto& ar = wsel.aspects[static_cast<std::size_t>(k)];
        PublishIndexedI64(host, "weapons.sel.aspects", k, "on", 1);
        PublishIndexedI64(host, "weapons.sel.aspects", k, "sel", (k == weapon_aspect_sel_) ? 1 : 0);
        PublishIndexedI64(host, "weapons.sel.aspects", k, "unlocked", ar.unlocked ? 1 : 0);
        PublishIndexedI64(host, "weapons.sel.aspects", k, "equipped", ar.equipped ? 1 : 0);
        PublishIndexedI64(host, "weapons.sel.aspects", k, "rank", ar.rank);
        PublishIndexedText(host, "weapons.sel.aspects", k, "name", ar.name);
        PublishIndexedText(host, "weapons.sel.aspects", k, "status", ar.status);
        PublishIndexedText(host, "weapons.sel.aspects", k, "icon", ar.icon);
        PublishIndexedText(host, "weapons.sel.aspects", k, "desc", ar.desc);
    }
    const auto& asel = wsel.aspects[static_cast<std::size_t>(weapon_aspect_sel_)];
    if (host.publish_i64)
        host.publish_i64(host.userdata, "weapons.asp.on", 1);
    if (host.publish_text) {
        host.publish_text(host.userdata, "weapons.asp.weapon", wsel.name.c_str());
        host.publish_text(host.userdata, "weapons.asp.name", asel.name.c_str());
        host.publish_text(host.userdata, "weapons.asp.status", asel.status.c_str());
        host.publish_text(host.userdata, "weapons.asp.icon", asel.icon.c_str());
        host.publish_text(host.userdata, "weapons.asp.desc", asel.full_desc.c_str());
    }
    for (int r = 0; r < 5; ++r) {
        PublishIndexedI64(host, "weapons.asp.tiers", r, "cur", (asel.rank == r + 1) ? 1 : 0);
        PublishIndexedText(host, "weapons.asp.tiers", r, "text", asel.tiers[r]);
    }

    // 2. Companions / Familiars & their 3 upgrades each
    std::string eq_fam;
    if (auto ef = LuaReader::GetField(host, cached_game_state_, "EquippedFamiliar");
        ef && ef->IsString()) {
        if (auto s = LuaReader::ReadString(host, ef->val_u64, 64))
            eq_fam = *s;
    }
    std::uint64_t fam_unlocked_tbl = 0;
    if (auto fu = LuaReader::GetField(host, cached_game_state_, "FamiliarsUnlocked");
        fu && fu->IsTable()) {
        fam_unlocked_tbl = fu->val_u64;
    }
    std::uint64_t fam_upgs_tbl = 0;
    if (auto fup = LuaReader::GetField(host, cached_game_state_, "FamiliarUpgrades");
        fup && fup->IsTable()) {
        fam_upgs_tbl = fup->val_u64;
    }
    std::uint64_t fam_data_tbl = 0;
    std::uint64_t fam_shop_tbl = 0;
    if (cached_globals_) {
        if (auto fd = LuaReader::GetField(host, cached_globals_, "FamiliarData"); fd && fd->IsTable())
            fam_data_tbl = fd->val_u64;
        if (auto fs = LuaReader::GetField(host, cached_globals_, "FamiliarShopItemData");
            fs && fs->IsTable())
            fam_shop_tbl = fs->val_u64;
    }

    struct FamDef {
        const char* id;
        const char* icon;
        const char* def_tool_fr;
        const char* def_tool_en;
        const char* tool_icon;
        const char* upgs[3];
        const char* upg_icons[3];
    };
    static constexpr FamDef kFamiliars[5]{
        {"FrogFamiliar", "module:hades2:tex:GUI\\Screens\\FamiliarIcons\\familiars_frog_01",
         "Tablette d'Exorcisme", "Tablet of Peace", "module:hades2:tex:GUI\\Icons\\ExorcismBook",
         {"FrogHealthBonus", "FrogUses", "FrogDamage"},
         {"module:hades2:tex:GUI\\Screens\\FamiliarIcons\\frog_healthbonus",
          "module:hades2:tex:GUI\\Screens\\FamiliarIcons\\frog_uses",
          "module:hades2:tex:GUI\\Screens\\FamiliarIcons\\frog_damage"}},
        {"CatFamiliar", "module:hades2:tex:GUI\\Screens\\FamiliarIcons\\familiars_cat_01",
         "Canne a Peche", "Rod of Fishing", "module:hades2:tex:GUI\\Icons\\FishingRod",
         {"CatLastStandHeal", "CatUses", "CatAttack"},
         {"module:hades2:tex:GUI\\Screens\\FamiliarIcons\\cat_laststandheal",
          "module:hades2:tex:GUI\\Screens\\FamiliarIcons\\cat_uses",
          "module:hades2:tex:GUI\\Screens\\FamiliarIcons\\cat_attack"}},
        {"RavenFamiliar", "module:hades2:tex:GUI\\Screens\\FamiliarIcons\\familiars_raven_01",
         "Pioche", "Crescent Pick", "module:hades2:tex:GUI\\Icons\\Pickaxe",
         {"RavenCritChanceBonus", "RavenUses", "RavenAttack"},
         {"module:hades2:tex:GUI\\Screens\\FamiliarIcons\\raven_critchancebonus",
          "module:hades2:tex:GUI\\Screens\\FamiliarIcons\\raven_uses",
          "module:hades2:tex:GUI\\Screens\\FamiliarIcons\\raven_attack"}},
        {"HoundFamiliar", "module:hades2:tex:GUI\\Screens\\FamiliarIcons\\familiars_hound_01",
         "Pelle", "Silver Spade", "module:hades2:tex:GUI\\Icons\\Shovel",
         {"HoundManaBonus", "HoundUses", "HoundAttack"},
         {"module:hades2:tex:GUI\\Screens\\FamiliarIcons\\hound_manabonus",
          "module:hades2:tex:GUI\\Screens\\FamiliarIcons\\hound_uses",
          "module:hades2:tex:GUI\\Screens\\FamiliarIcons\\hound_attack"}},
        {"PolecatFamiliar", "module:hades2:tex:GUI\\Screens\\FamiliarIcons\\familiars_polecat_01",
         "Recolte Rapide", "Quick Gather", "module:hades2:tex:GUI\\Icons\\Gather",
         {"PolecatDodgeBonus", "PolecatUses", "PolecatDamage"},
         {"module:hades2:tex:GUI\\Screens\\FamiliarIcons\\polecat_dodgebonus",
          "module:hades2:tex:GUI\\Screens\\FamiliarIcons\\polecat_uses",
          "module:hades2:tex:GUI\\Screens\\FamiliarIcons\\polecat_damage"}},
    };

    struct FamUpgRow {
        std::string name;
        std::string status;
        std::string icon;
        std::string desc;
        std::string full_desc;
        std::string tiers[3];
        int rank = 0;
    };
    struct FamRow {
        std::string name;
        std::string status;
        std::string tool;
        std::string tool_icon;
        std::string icon;
        bool unlocked = false;
        bool equipped = false;
        int total_rank = 0;
        std::vector<FamUpgRow> upgs;
    };

    std::vector<FamRow> familiars;
    for (const auto& fd : kFamiliars) {
        FamRow fr;
        fr.name = catalog_.NameOr(fd.id);
        fr.icon = fd.icon;
        fr.tool = Tr(fd.def_tool_fr, fd.def_tool_en);
        fr.tool_icon = fd.tool_icon;
        if (fam_data_tbl) {
            if (auto fe = LuaReader::GetField(host, fam_data_tbl, fd.id); fe && fe->IsTable()) {
                if (auto lt = LuaReader::GetField(host, fe->val_u64, "LinkedTool");
                    lt && lt->IsString()) {
                    if (auto ts = LuaReader::ReadString(host, lt->val_u64, 48)) {
                        std::string tn = catalog_.NameOr(*ts);
                        if (tn != *ts)
                            fr.tool = std::move(tn);
                    }
                }
            }
        }
        fr.equipped = (eq_fam == fd.id);
        fr.unlocked = fr.equipped;
        if (!fr.unlocked && fam_unlocked_tbl) {
            if (auto uv = LuaReader::GetField(host, fam_unlocked_tbl, fd.id);
                uv && IsTruthyValue(*uv)) {
                fr.unlocked = true;
            }
        }

        for (int u = 0; u < 3; ++u) {
            FamUpgRow ur;
            const std::string base_id = fd.upgs[u];
            ur.name = catalog_.NameOr(base_id);
            ur.icon = fd.upg_icons[u];
            int rank = 0;
            if (fam_upgs_tbl) {
                for (const std::string& k : {base_id, base_id + "2", base_id + "3"}) {
                    if (auto uv = LuaReader::GetField(host, fam_upgs_tbl, k);
                        uv && IsTruthyValue(*uv)) {
                        ++rank;
                    }
                }
            }
            ur.rank = rank;
            fr.total_rank += rank;
            if (rank > 0) {
                char ubuf[32];
                std::snprintf(ubuf, sizeof(ubuf), "%s %d / 3", ui_arm.rank_lbl, rank);
                ur.status = ubuf;
            } else {
                ur.status = fr.unlocked ? Tr("Non ameliore", "Not upgraded") : Tr("Verrouille", "Locked");
            }
            std::uint64_t fam_td_ent = 0;
            if (fam_shop_tbl && trait_data_tbl) {
                if (auto se = LuaReader::GetField(host, fam_shop_tbl, base_id); se && se->IsTable()) {
                    if (auto it = LuaReader::GetField(host, se->val_u64, "IncreaseTraitLevel");
                        it && it->IsString()) {
                        if (auto tn = LuaReader::ReadString(host, it->val_u64, 64)) {
                            if (auto te = LuaReader::GetField(host, trait_data_tbl, *tn);
                                te && te->IsTable()) {
                                fam_td_ent = te->val_u64;
                            }
                        }
                    }
                }
            }
            std::string udesc = fam_td_ent
                ? FormatTraitDescAtRank(host, catalog_, fam_td_ent, base_id, std::max(1, rank))
                : catalog_.DescOr(base_id);
            udesc = CleanSjsonText(udesc);
            if (udesc.empty())
                udesc = Tr("Amelioration du familier achetable au Chaudron.", "Familiar upgrade unlocked at the Crossroads.");
            ur.full_desc = TruncateUtf8(udesc, 320);
            ur.desc = TruncateUtf8(udesc, 140);
            for (int r = 1; r <= 3; ++r) {
                std::string sv = ExtractTraitPrimaryStatAtRank(host, fam_td_ent, r);
                char tbuf[96];
                if (!sv.empty()) {
                    std::snprintf(tbuf, sizeof(tbuf), "%s %d / 3 : %s%s", ui_arm.rank_lbl, r, sv.c_str(),
                                  (rank == r) ? Tr("  [Actuel]", "  [Current]") : "");
                } else {
                    std::snprintf(tbuf, sizeof(tbuf), "%s %d / 3%s", ui_arm.rank_lbl, r,
                                  (rank == r) ? Tr("  [Actuel]", "  [Current]") : "");
                }
                ur.tiers[r - 1] = tbuf;
            }
            fr.upgs.push_back(std::move(ur));
        }

        if (!fr.unlocked) {
            fr.status = Tr("Non lie", "Unbonded");
        } else {
            char sbuf[40];
            std::snprintf(sbuf, sizeof(sbuf), "%s%s %d / 9",
                          fr.equipped ? Tr("Equipe - ", "Equipped - ") : "",
                          Tr("Niv.", "Lv."), fr.total_rank);
            fr.status = sbuf;
        }
        familiars.push_back(std::move(fr));
    }

    if (familiars_sel_ >= static_cast<int>(familiars.size()))
        familiars_sel_ = 0;
    if (host.publish_i64)
        host.publish_i64(host.userdata, "familiars.count",
                         static_cast<std::int64_t>(familiars.size()));
    for (int i = 0; i < static_cast<int>(familiars.size()); ++i) {
        const auto& f = familiars[static_cast<std::size_t>(i)];
        PublishIndexedI64(host, "familiars", i, "on", 1);
        PublishIndexedI64(host, "familiars", i, "sel", (i == familiars_sel_) ? 1 : 0);
        PublishIndexedI64(host, "familiars", i, "unlocked", f.unlocked ? 1 : 0);
        PublishIndexedI64(host, "familiars", i, "equipped", f.equipped ? 1 : 0);
        PublishIndexedText(host, "familiars", i, "name", f.name);
        PublishIndexedText(host, "familiars", i, "status", f.status);
        PublishIndexedText(host, "familiars", i, "tool", f.tool);
        PublishIndexedText(host, "familiars", i, "icon", f.icon);
    }
    const auto& fsel = familiars[static_cast<std::size_t>(familiars_sel_)];
    if (host.publish_i64) {
        host.publish_i64(host.userdata, "familiars.sel.on", 1);
        host.publish_i64(host.userdata, "familiars.sel.upg_count",
                         static_cast<std::int64_t>(fsel.upgs.size()));
    }
    if (host.publish_text) {
        host.publish_text(host.userdata, "familiars.sel.name", fsel.name.c_str());
        host.publish_text(host.userdata, "familiars.sel.status", fsel.status.c_str());
        host.publish_text(host.userdata, "familiars.sel.tool", fsel.tool.c_str());
        host.publish_text(host.userdata, "familiars.sel.tool_icon", fsel.tool_icon.c_str());
        host.publish_text(host.userdata, "familiars.sel.icon", fsel.icon.c_str());
    }
    if (familiar_upg_sel_ < 0 || familiar_upg_sel_ >= 3)
        familiar_upg_sel_ = 0;
    for (int k = 0; k < 3; ++k) {
        const auto& ur = fsel.upgs[static_cast<std::size_t>(k)];
        PublishIndexedI64(host, "familiars.sel.upgs", k, "on", 1);
        PublishIndexedI64(host, "familiars.sel.upgs", k, "sel", (k == familiar_upg_sel_) ? 1 : 0);
        PublishIndexedI64(host, "familiars.sel.upgs", k, "rank", ur.rank);
        PublishIndexedText(host, "familiars.sel.upgs", k, "name", ur.name);
        PublishIndexedText(host, "familiars.sel.upgs", k, "status", ur.status);
        PublishIndexedText(host, "familiars.sel.upgs", k, "icon", ur.icon);
        PublishIndexedText(host, "familiars.sel.upgs", k, "desc", ur.desc);
    }
    const auto& usel = fsel.upgs[static_cast<std::size_t>(familiar_upg_sel_)];
    if (host.publish_i64)
        host.publish_i64(host.userdata, "familiars.upg.on", 1);
    if (host.publish_text) {
        host.publish_text(host.userdata, "familiars.upg.familiar", fsel.name.c_str());
        host.publish_text(host.userdata, "familiars.upg.tool", fsel.tool.c_str());
        host.publish_text(host.userdata, "familiars.upg.name", usel.name.c_str());
        host.publish_text(host.userdata, "familiars.upg.status", usel.status.c_str());
        host.publish_text(host.userdata, "familiars.upg.icon", usel.icon.c_str());
        host.publish_text(host.userdata, "familiars.upg.desc", usel.full_desc.c_str());
    }
    for (int r = 0; r < 3; ++r) {
        PublishIndexedI64(host, "familiars.upg.tiers", r, "cur", (usel.rank == r + 1) ? 1 : 0);
        PublishIndexedText(host, "familiars.upg.tiers", r, "text", usel.tiers[r]);
    }
}

void Reader::SampleFates(const EdenDsmodHostApi& host) {
    if (cached_current_run_ && host.publish_text) {
        if (auto b = LuaReader::GetField(host, cached_current_run_, "ActiveBounty");
            b && b->IsString()) {
            if (auto s = LuaReader::ReadString(host, b->val_u64, 64))
                host.publish_text(host.userdata, "fates.bounty", catalog_.NameOr(*s).c_str());
        } else {
            host.publish_text(host.userdata, "fates.bounty", Tr("Aucun defi de Chaos", "No Chaos Trial"));
        }
    }
    if (!cached_game_state_)
        return;
    auto qs = LuaReader::GetField(host, cached_game_state_, "QuestStatus");
    if (!qs || !qs->IsTable())
        return;

    struct FateReq {
        std::string text;
        bool done = false;
    };
    struct FateRow {
        std::string id;
        std::string name;
        std::string status;
        std::string progress;
        std::string reward;
        std::string reward_icon;
        std::string desc;
        std::vector<FateReq> reqs;
        bool is_complete = false;
    };
    std::uint64_t quest_data_tbl = 0;
    if (cached_globals_) {
        if (auto qd = LuaReader::GetField(host, cached_globals_, "QuestData");
            qd && qd->IsTable()) {
            quest_data_tbl = qd->val_u64;
        }
    }

    auto resolve_path = [&](std::uint64_t path_tbl) -> std::optional<LuaReader::TValue> {
        auto keys = LuaReader::ReadArray(host, path_tbl, 12);
        if (keys.empty())
            return std::nullopt;
        std::uint64_t cur_tbl = cached_globals_;
        std::size_t idx = 0;
        if (keys[0].IsString()) {
            if (auto root = LuaReader::ReadString(host, keys[0].val_u64, 32)) {
                if (*root == "GameState") {
                    cur_tbl = cached_game_state_;
                    idx = 1;
                } else if (*root == "CurrentRun") {
                    cur_tbl = cached_current_run_;
                    idx = 1;
                }
            }
        }
        std::optional<LuaReader::TValue> cur;
        for (; idx < keys.size(); ++idx) {
            if (!cur_tbl || !keys[idx].IsString())
                return std::nullopt;
            auto k = LuaReader::ReadString(host, keys[idx].val_u64, 64);
            if (!k)
                return std::nullopt;
            cur = LuaReader::GetField(host, cur_tbl, *k);
            if (!cur)
                return std::nullopt;
            if (idx + 1 < keys.size()) {
                if (!cur->IsTable())
                    return std::nullopt;
                cur_tbl = cur->val_u64;
            }
        }
        return cur;
    };

    std::vector<FateRow> active;
    LuaReader::ForEachHash(host, qs->val_u64, [&](std::string_view qid,
                                                  const LuaReader::TValue& val) {
        if (!val.IsString())
            return;
        auto st = LuaReader::ReadString(host, val.val_u64, 24);
        if (!st || *st == "CashedOut")
            return;
        const bool is_complete = (*st == "Complete");
        FateRow row;
        row.id = std::string(qid);
        row.name = catalog_.NameOr(qid);
        row.is_complete = is_complete;
        row.status = is_complete ? Tr("Prete", "Ready") : Tr("Active", "Active");

        std::string first_goal_str;
        std::uint64_t qd_entry = 0;
        if (quest_data_tbl) {
            if (auto qe = LuaReader::GetField(host, quest_data_tbl, qid); qe && qe->IsTable())
                qd_entry = qe->val_u64;
        }

        if (qd_entry) {
            std::string res_name = "Gems";
            std::int64_t res_amt = 10;
            if (auto rn = LuaReader::GetField(host, qd_entry, "RewardResourceName");
                rn && rn->IsString()) {
                if (auto s = LuaReader::ReadString(host, rn->val_u64, 48))
                    res_name = *s;
            }
            if (auto ra = LuaReader::GetField(host, qd_entry, "RewardResourceAmount");
                ra && ra->IsNumber()) {
                res_amt = RoundI64(ra->AsNumber());
            }
            row.reward = std::to_string(res_amt) + " " + catalog_.NameOr(res_name);
            row.reward_icon = LookupResourceIcon(host, cached_globals_, res_name);

            std::string custom_key;
            if (!is_complete) {
                if (auto cs = LuaReader::GetField(host, qd_entry, "CustomIncompleteString");
                    cs && cs->IsString()) {
                    if (auto s = LuaReader::ReadString(host, cs->val_u64, 64))
                        custom_key = *s;
                }
            } else {
                if (auto cs = LuaReader::GetField(host, qd_entry, "CustomCompleteString");
                    cs && cs->IsString()) {
                    if (auto s = LuaReader::ReadString(host, cs->val_u64, 64))
                        custom_key = *s;
                }
            }

            std::string incomplete_name;
            if (auto inc = LuaReader::GetField(host, qd_entry, "IncompleteName");
                inc && inc->IsString()) {
                if (auto s = LuaReader::ReadString(host, inc->val_u64, 64))
                    incomplete_name = *s;
            }
            const bool semi_final = IsTrueBoolField(host, qd_entry, "DisplaySemiFinalRequirementKey");

            int req_done = 0;
            int req_total = 0;
            if (!custom_key.empty()) {
                std::string label = catalog_.NameOr(custom_key);
                if (label == custom_key) {
                    std::string d = catalog_.DescOr(custom_key);
                    if (!d.empty())
                        label = d;
                }
                row.reqs.push_back(FateReq{std::move(label), is_complete});
                req_done = is_complete ? 1 : 0;
                req_total = 1;
            } else if (auto reqs_tv =
                           LuaReader::GetField(host, qd_entry, "CompleteGameStateRequirements");
                       reqs_tv && reqs_tv->IsTable()) {
                for (const auto& req_tv : LuaReader::ReadArray(host, reqs_tv->val_u64, 16)) {
                    if (!req_tv.IsTable())
                        continue;
                    std::optional<LuaReader::TValue> path_val;
                    std::uint64_t used_path_tbl = 0;
                    for (const char* pk : {"Path", "PathTrue", "PathFalse"}) {
                        if (auto pv = LuaReader::GetField(host, req_tv.val_u64, pk);
                            pv && pv->IsTable()) {
                            used_path_tbl = pv->val_u64;
                            path_val = resolve_path(pv->val_u64);
                            break;
                        }
                    }

                    std::int64_t count_val = 0;
                    bool has_count = false;
                    if (IsTrueBoolField(host, req_tv.val_u64, "UseLength") && path_val &&
                        path_val->IsTable()) {
                        count_val = static_cast<std::int64_t>(
                            LuaReader::CountTableEntries(host, path_val->val_u64));
                        has_count = true;
                    } else if (auto co = LuaReader::GetField(host, req_tv.val_u64, "CountOf");
                               co && co->IsTable()) {
                        if (path_val && path_val->IsTable()) {
                            for (const auto& kv : LuaReader::ReadArray(host, co->val_u64, 64)) {
                                if (!kv.IsString())
                                    continue;
                                if (auto ks = LuaReader::ReadString(host, kv.val_u64, 64)) {
                                    if (auto fv = LuaReader::GetField(host, path_val->val_u64, *ks);
                                        fv && IsTruthyValue(*fv)) {
                                        ++count_val;
                                    }
                                }
                            }
                        }
                        has_count = true;
                    } else if (path_val && path_val->IsNumber()) {
                        count_val = RoundI64(path_val->AsNumber());
                        has_count = true;
                    }

                    if (auto goal_tv = LuaReader::GetField(host, req_tv.val_u64, "Value");
                        goal_tv && goal_tv->IsNumber()) {
                        const std::int64_t goal = std::max<std::int64_t>(1, RoundI64(goal_tv->AsNumber()));
                        if (first_goal_str.empty())
                            first_goal_str = std::to_string(goal);
                        const std::int64_t cur = has_count ? std::max<std::int64_t>(0, count_val) : 0;
                        const bool ok = cur >= goal;
                        char buf[64];
                        std::snprintf(buf, sizeof(buf),
                                      Tr("Progression : %lld / %lld", "Progress: %lld / %lld"),
                                      static_cast<long long>(std::min(cur, goal)),
                                      static_cast<long long>(goal));
                        row.reqs.push_back(FateReq{buf, ok});
                        req_total += static_cast<int>(goal);
                        req_done += static_cast<int>(std::min(cur, goal));
                    } else if (auto pt = LuaReader::GetField(host, req_tv.val_u64, "PathTrue");
                               pt && pt->IsTable()) {
                        const bool ok = path_val && IsTruthyValue(*path_val);
                        std::string disp_key;
                        auto ks = LuaReader::ReadArray(host, used_path_tbl, 12);
                        if (!ks.empty()) {
                            const std::size_t kidx =
                                (semi_final && ks.size() >= 2) ? (ks.size() - 2) : (ks.size() - 1);
                            if (ks[kidx].IsString()) {
                                if (auto s = LuaReader::ReadString(host, ks[kidx].val_u64, 64))
                                    disp_key = *s;
                            }
                        }
                        std::string label = (!ok && !incomplete_name.empty())
                                                ? catalog_.NameOr(incomplete_name)
                                                : catalog_.NameOr(disp_key);
                        if (label.empty())
                            label = disp_key;
                        row.reqs.push_back(FateReq{std::move(label), ok});
                        ++req_total;
                        if (ok)
                            ++req_done;
                    } else {
                        for (const char* lk : {"HasAll", "HasAny"}) {
                            auto list_tv = LuaReader::GetField(host, req_tv.val_u64, lk);
                            if (!list_tv || !list_tv->IsTable())
                                continue;
                            for (const auto& kv :
                                 LuaReader::ReadArray(host, list_tv->val_u64, 48)) {
                                if (!kv.IsString())
                                    continue;
                                auto ks = LuaReader::ReadString(host, kv.val_u64, 64);
                                if (!ks || ks->empty())
                                    continue;
                                bool ok = false;
                                if (path_val && path_val->IsTable()) {
                                    if (auto fv = LuaReader::GetField(host, path_val->val_u64, *ks);
                                        fv && IsTruthyValue(*fv)) {
                                        ok = true;
                                    }
                                }
                                std::string label = (!ok && !incomplete_name.empty())
                                                        ? catalog_.NameOr(incomplete_name)
                                                        : catalog_.NameOr(*ks);
                                row.reqs.push_back(FateReq{std::move(label), ok});
                                ++req_total;
                                if (ok)
                                    ++req_done;
                            }
                        }
                    }
                }
            }

            if (is_complete) {
                row.progress = Tr("Prete", "Ready");
            } else if (req_total > 0) {
                row.progress = std::to_string(req_done) + " / " + std::to_string(req_total);
            } else {
                row.progress = Tr("Active", "Active");
            }
        } else {
            row.reward = Tr("Recompense des Moires", "Fates Reward");
            row.reward_icon = "module:hades2:tex:GUI\\Screens\\CriticalItemShop\\Icons\\cauldron_fatescroll";
            row.progress = row.status;
        }

        std::string desc = catalog_.FormatDescription(qid, [&](std::string_view tag) -> std::string {
            if (!first_goal_str.empty() && tag.find("Value") != std::string_view::npos)
                return first_goal_str;
            return {};
        });
        if (desc.empty())
            desc = Tr("Accomplissez les conditions de cette prophetie pour obtenir sa recompense.",
                      "Fulfill the conditions of this prophecy to claim its reward.");
        row.desc = TruncateUtf8(CleanSjsonText(desc), 260);
        active.push_back(std::move(row));
    });
    std::sort(active.begin(), active.end(), [](const FateRow& a, const FateRow& b) {
        if (a.is_complete != b.is_complete)
            return a.is_complete > b.is_complete;
        return a.name < b.name;
    });

    const int fates_emit = std::min<int>(24, static_cast<int>(active.size()));
    if (fates_emit > 0 && fates_sel_ >= fates_emit)
        fates_sel_ = 0;
    if (host.publish_i64)
        host.publish_i64(host.userdata, "fates.count", static_cast<std::int64_t>(fates_emit));
    for (int i = 0; i < fates_emit; ++i) {
        PublishIndexedI64(host, "fates", i, "on", 1);
        PublishIndexedI64(host, "fates", i, "sel", (i == fates_sel_) ? 1 : 0);
        PublishIndexedText(host, "fates", i, "name", active[i].name);
        PublishIndexedText(host, "fates", i, "status", active[i].status);
        PublishIndexedText(host, "fates", i, "progress", active[i].progress);
        PublishIndexedText(host, "fates", i, "reward", active[i].reward);
    }

    const std::size_t fsel = static_cast<std::size_t>(fates_sel_);
    if (fsel < static_cast<std::size_t>(fates_emit)) {
        const auto& sel = active[fsel];
        if (host.publish_i64)
            host.publish_i64(host.userdata, "fates.sel.on", 1);
        if (host.publish_text) {
            host.publish_text(host.userdata, "fates.sel.name", sel.name.c_str());
            host.publish_text(host.userdata, "fates.sel.status", sel.status.c_str());
            host.publish_text(host.userdata, "fates.sel.progress", sel.progress.c_str());
            host.publish_text(host.userdata, "fates.sel.reward", sel.reward.c_str());
            host.publish_text(host.userdata, "fates.sel.reward_icon", sel.reward_icon.c_str());
            host.publish_text(host.userdata, "fates.sel.desc", sel.desc.c_str());
        }
        constexpr int kMaxFateReqs = 24;
        const int req_emit = std::min<int>(kMaxFateReqs, static_cast<int>(sel.reqs.size()));
        if (host.publish_i64)
            host.publish_i64(host.userdata, "fates.sel.req_count", static_cast<std::int64_t>(req_emit));
        for (int k = 0; k < req_emit; ++k) {
            const bool is_overflow = (k == kMaxFateReqs - 1 && static_cast<int>(sel.reqs.size()) > kMaxFateReqs);
            std::string txt = is_overflow
                                  ? ("+ " + std::to_string(sel.reqs.size() - (kMaxFateReqs - 1)) +
                                     " autre(s) condition(s)")
                                  : sel.reqs[static_cast<std::size_t>(k)].text;
            const std::int64_t done = (!is_overflow && sel.reqs[static_cast<std::size_t>(k)].done) ? 1 : 0;
            PublishIndexedI64(host, "fates.sel.req", k, "on", 1);
            PublishIndexedI64(host, "fates.sel.req", k, "done", done);
            PublishIndexedI64(host, "fates.sel.req", k, "pending", done ? 0 : 1);
            PublishIndexedText(host, "fates.sel.req", k, "text", txt);
        }
    } else if (host.publish_i64) {
        host.publish_i64(host.userdata, "fates.sel.on", 0);
        host.publish_i64(host.userdata, "fates.sel.req_count", 0);
    }
}

void Reader::SamplePath(const EdenDsmodHostApi& host) {
    const auto& u_p0 = GetUiStrings(active_lang_);
    if (!cached_current_run_) {
        if (host.publish_i64) {
            host.publish_i64(host.userdata, "path.actor_on", 1);
            host.publish_i64(host.userdata, "path.bonus_on", 1);
            host.publish_i64(host.userdata, "path.bonus_count", 0);
        }
        if (host.publish_text) {
            host.publish_text(host.userdata, "path.room", u_p0.at_crossroads);
            host.publish_text(host.userdata, "path.actor_name", Tr("Hecate & Allies", "Hecate & Allies"));
            host.publish_text(host.userdata, "path.actor_sub", u_p0.at_crossroads);
            host.publish_text(host.userdata, "path.actor_icon",
                              "module:hades2:tex:Portraits\\Codex\\CodexPortrait_Hecate");
            host.publish_text(host.userdata, "path.bonus_name", Tr("Aucun bonus", "No bonus"));
            host.publish_text(host.userdata, "path.bonus_sub", Tr("Sanctuaire hors traversee", "Sanctum (outside night)"));
            host.publish_text(host.userdata, "path.bonus_icon",
                              "module:hades2:tex:GUI\\Screens\\Codex\\Icon-Places");
        }
        return;
    }

    auto read_str_field = [&](std::uint64_t tbl, const char* key, std::size_t max_len = 48) -> std::string {
        if (!tbl)
            return {};
        if (auto tv = LuaReader::GetField(host, tbl, key); tv && tv->IsString()) {
            if (auto s = LuaReader::ReadString(host, tv->val_u64, max_len))
                return *s;
        }
        return {};
    };
    auto lookup_door_icon = [&](std::uint64_t tbl, std::string_view key) -> std::string {
        if (!tbl || key.empty())
            return {};
        if (auto e = LuaReader::GetField(host, tbl, key); e && e->IsTable()) {
            for (const char* fk : {"DoorIcon", "Icon"}) {
                if (auto iv = LuaReader::GetField(host, e->val_u64, fk); iv && iv->IsString()) {
                    if (auto s = LuaReader::ReadString(host, iv->val_u64, 64))
                        return *s;
                }
            }
        }
        return {};
    };
    std::uint64_t cons_data_tbl = 0;
    std::uint64_t loot_data_tbl = 0;
    std::uint64_t enemy_data_tbl = 0;
    if (cached_globals_) {
        if (auto cd = LuaReader::GetField(host, cached_globals_, "ConsumableData"); cd && cd->IsTable())
            cons_data_tbl = cd->val_u64;
        if (auto ld = LuaReader::GetField(host, cached_globals_, "LootData"); ld && ld->IsTable())
            loot_data_tbl = ld->val_u64;
        if (auto ed = LuaReader::GetField(host, cached_globals_, "EnemyData"); ed && ed->IsTable())
            enemy_data_tbl = ed->val_u64;
    }

    auto resolve_reward = [&](std::string_view rw_type, std::string_view loot_name,
                              std::string_view rname, std::string_view anim_preview,
                              std::uint64_t enc_tbl,
                              std::string& out_label, std::string& out_icon) {
        const bool is_boss_room =
            (rname.find("_Boss") != std::string_view::npos &&
             rname.find("PreBoss") == std::string_view::npos);
        const bool is_preboss_room = (rname.find("PreBoss") != std::string_view::npos);
        const bool is_miniboss_room = (rname.find("MiniBoss") != std::string_view::npos);

        if (is_boss_room) {
            out_label = Tr("Gardien (Boss)", "Guardian (Boss)");
            out_icon = "module:hades2:tex:GUI\\Icons\\RoomReward\\SubIcon_Boss";
        } else if (is_preboss_room && loot_name.empty() && (rw_type.empty() || rw_type == "Shop")) {
            out_label = Tr("Boutique de Charon", "Charon's Shop");
            out_icon = "module:hades2:tex:Items\\Loot\\PreviewOnly\\Shop";
        } else if (!loot_name.empty()) {
            const GodInfo gi = InferGod(loot_name, "", active_lang_);
            if (loot_name == "TrialUpgrade") {
                out_label = Tr("Porte du Chaos", "Chaos Gate");
                out_icon = "module:hades2:tex:Items\\Loot\\PreviewOnly\\Mystery_Chaos";
            } else if (loot_name == "WeaponUpgrade") {
                out_label = Tr("Marteau de Dedale", "Daedalus Hammer");
                out_icon = "module:hades2:tex:Items\\Loot\\WeaponUpgrade_Preview";
            } else if (loot_name == "SpellDrop") {
                out_label = Tr("Malefice de Selene", "Selene Hex");
                out_icon = "module:hades2:tex:GUI\\Screens\\BoonIcons\\Selene_27";
            } else {
                out_label = std::string(Tr("Bienfait : ", "Boon: ")) + gi.name;
                out_icon = std::string("module:hades2:tex:GUI\\Screens\\BoonSelectSymbols\\") + gi.symbol;
            }
        } else if (rw_type == "Devotion") {
            std::string godA, godB;
            if (enc_tbl) {
                if (auto la = LuaReader::GetField(host, enc_tbl, "LootAName"); la && la->IsString()) {
                    if (auto s = LuaReader::ReadString(host, la->val_u64, 32)) godA = InferGod(*s, "", active_lang_).name;
                }
                if (auto lb = LuaReader::GetField(host, enc_tbl, "LootBName"); lb && lb->IsString()) {
                    if (auto s = LuaReader::ReadString(host, lb->val_u64, 32)) godB = InferGod(*s, "", active_lang_).name;
                }
            }
            out_label = (!godA.empty() && !godB.empty())
                            ? (std::string(Tr("Epreuve : ", "Trial: ")) + godA + " / " + godB)
                            : Tr("Epreuve des Dieux", "Trial of the Gods");
            out_icon = "module:hades2:tex:GUI\\Icons\\TraitExchange";
        } else if (rw_type == "Boon") {
            out_label = Tr("Bienfait", "Boon");
            out_icon = "module:hades2:tex:GUI\\Icons\\RandomLoot";
        } else if (rw_type.starts_with("StackUpgrade") || rw_type == "StoreRewardRandomStack") {
            out_label = Tr("Pomme de Puissance", "Pom of Power");
            out_icon = "module:hades2:tex:GUI\\Screens\\BoonSelectSymbols\\Pom";
        } else if (rw_type == "WeaponUpgrade" || rw_type == "WeaponUpgradeDrop" || rw_type == "ChaosWeaponUpgrade") {
            out_label = Tr("Marteau de Dedale", "Daedalus Hammer");
            out_icon = "module:hades2:tex:Items\\Loot\\WeaponUpgrade_Preview";
        } else if (rw_type == "HermesUpgrade") {
            out_label = Tr("Bienfait : Hermes", "Boon: Hermes");
            out_icon = "module:hades2:tex:GUI\\Screens\\BoonSelectSymbols\\Hermes";
        } else if (rw_type == "TrialUpgrade") {
            out_label = Tr("Porte du Chaos", "Chaos Gate");
            out_icon = "module:hades2:tex:Items\\Loot\\PreviewOnly\\Mystery_Chaos";
        } else if (rw_type == "SpellDrop") {
            out_label = Tr("Malefice de Selene", "Selene Hex");
            out_icon = "module:hades2:tex:GUI\\Screens\\BoonIcons\\Selene_27";
        } else if (rw_type.find("Talent") != std::string_view::npos) {
            out_label = Tr("Chemin des Etoiles", "Path of Stars");
            out_icon = "module:hades2:tex:Items\\Loot\\TalentDrop\\TalentDrop0055";
        } else if (rw_type == "BlindBoxLoot" || rw_type == "RandomLoot" || rw_type == "BoostedRandomLoot") {
            out_label = Tr("Bienfait Mystere", "Mystery Boon");
            out_icon = "module:hades2:tex:Items\\Loot\\WrappedBoon";
        } else if (rw_type == "MaxHealth" || rw_type.starts_with("MaxHealthDrop") || rw_type.starts_with("EmptyMaxHealth")) {
            out_label = Tr("Vie Max", "Centaur Heart");
            out_icon = "module:hades2:tex:Items\\Loot\\MaxHealthDrop_Preview";
        } else if (rw_type == "RoomRewardHealDrop" || rw_type == "HealDrop" || rw_type == "HealBigDrop") {
            out_label = Tr("Soin", "Heal");
            out_icon = "module:hades2:tex:GUI\\Icons\\Life";
        } else if (rw_type == "MaxMana" || rw_type.starts_with("MaxManaDrop")) {
            out_label = Tr("Magie Max", "Soul Tonic");
            out_icon = "module:hades2:tex:Items\\Loot\\MaxManaDrop_Preview";
        } else if (rw_type == "Money" || rw_type.starts_with("RoomMoney")) {
            out_label = Tr("Obolles d'Or", "Gold Crowns");
            out_icon = "module:hades2:tex:GUI\\Icons\\Currency_Big";
        } else if (rw_type == "Shop" || rname.find("Shop") != std::string_view::npos) {
            out_label = Tr("Boutique de Charon", "Charon's Shop");
            out_icon = "module:hades2:tex:Items\\Loot\\PreviewOnly\\Shop";
        } else if (rw_type == "Story" || rname.find("Story") != std::string_view::npos) {
            out_label = Tr("Rencontre", "Encounter");
            out_icon = "module:hades2:tex:Items\\Loot\\PreviewOnly\\Story";
        } else if (rw_type.starts_with("MetaCurrency")) {
            out_label = Tr("Ossements", "Bones");
            out_icon = "module:hades2:tex:Items\\Resources\\Common\\MetaCurrency";
        } else if (rw_type.starts_with("MetaCardPoints")) {
            out_label = Tr("Cendres d'Arcane", "Ash");
            out_icon = "module:hades2:tex:Items\\Resources\\Common\\MetaCardPointsCommon";
        } else if (rw_type.starts_with("MemPoints")) {
            out_label = "Psyche";
            out_icon = "module:hades2:tex:Items\\Resources\\Common\\MemPointsCommon";
        } else if (rw_type.starts_with("GiftDrop") || rw_type.starts_with("GiftPoints")) {
            out_label = "Nectar";
            out_icon = "module:hades2:tex:GUI\\Icons\\Gift";
        } else if (rw_type.starts_with("ArmorBoost") || rw_type.starts_with("ArmorBigBoost")) {
            out_label = Tr("Armure", "Armor");
            out_icon = "module:hades2:tex:GUI\\Screens\\ShopIcons\\Shop_51";
        } else if (rw_type == "ElementalBoost" || rw_type == "FireBoost" || rw_type == "WaterBoost" ||
                   rw_type == "AirBoost" || rw_type == "EarthBoost") {
            out_label = Tr("Essence Elementaire", "Element");
            out_icon = "module:hades2:tex:GUI\\Icons\\ManaCrystal";
        } else if (rw_type == "ClockworkGoal") {
            out_label = Tr("Chambre du Tartare", "Tartarus Chamber");
            out_icon = "module:hades2:tex:GUI\\Icons\\RoomReward\\SubIcon_Boss";
        } else {
            out_label = TranslateRewardName(rw_type, active_lang_, &catalog_);
            if (is_miniboss_room && rw_type.empty()) {
                out_label = "Mini-Boss";
                out_icon = "module:hades2:tex:GUI\\Icons\\RoomReward\\SubIcon_Miniboss";
                return;
            }
            std::string live_icon(anim_preview);
            if (live_icon.empty())
                live_icon = lookup_door_icon(cons_data_tbl, rw_type);
            if (live_icon.empty())
                live_icon = lookup_door_icon(loot_data_tbl, rw_type);
            if (!live_icon.empty())
                out_icon = "module:hades2:tex:" + live_icon;
            else if (is_miniboss_room)
                out_icon = "module:hades2:tex:GUI\\Icons\\RoomReward\\SubIcon_Miniboss";
            else
                out_icon = "module:hades2:tex:GUI\\Icons\\RoomReward\\SubIcon_Boss";
        }
    };

    std::uint64_t cr_tbl = 0;
    std::string cur_rname, cur_rw_type, cur_force_loot, cur_enc_name;
    std::uint64_t cur_enc_tbl = 0;
    std::unordered_set<std::int64_t> used_obj_ids;
    if (auto cr = LuaReader::GetField(host, cached_current_run_, "CurrentRoom");
        cr && cr->IsTable()) {
        cr_tbl = cr->val_u64;
        cur_rname = read_str_field(cr_tbl, "Name", 48);
        cur_rw_type = read_str_field(cr_tbl, "ChosenRewardType", 48);
        cur_force_loot = read_str_field(cr_tbl, "ForceLootName", 48);
        if (auto enc = LuaReader::GetField(host, cr_tbl, "Encounter"); enc && enc->IsTable()) {
            cur_enc_tbl = enc->val_u64;
            cur_enc_name = read_str_field(cur_enc_tbl, "Name", 48);
        }
        auto collect_used_states = [&](std::uint64_t states_tbl) {
            if (!states_tbl)
                return;
            LuaReader::ForEachHashEntries(host, states_tbl, [&](const LuaReader::TValue& k,
                                                                const LuaReader::TValue& v) {
                if (k.IsNumber() && v.IsTable() &&
                    (IsTrueBoolField(host, v.val_u64, "UseableOff") ||
                     IsTrueBoolField(host, v.val_u64, "Destroyed") ||
                     IsTrueBoolField(host, v.val_u64, "Used"))) {
                    used_obj_ids.insert(RoundI64(k.AsNumber()));
                }
            });
        };
        if (auto os = LuaReader::GetField(host, cr_tbl, "ObjectStates"); os && os->IsTable())
            collect_used_states(os->val_u64);
        if (!cur_rname.empty()) {
            if (auto ms_all = LuaReader::GetField(host, cached_current_run_, "MapStates");
                ms_all && ms_all->IsTable()) {
                if (auto ms_room = LuaReader::GetField(host, ms_all->val_u64, cur_rname);
                    ms_room && ms_room->IsTable()) {
                    collect_used_states(ms_room->val_u64);
                }
            }
        }
        if (host.publish_text)
            host.publish_text(host.userdata, "path.room", TranslateRoomType(cur_rname, false, active_lang_).c_str());
    }

    auto resolve_npc_portrait = [&](std::string_view raw_id) -> std::string {
        const std::string clean = CleanNpcPortraitId(raw_id);
        if (auto it = codex_portraits_.find(clean); it != codex_portraits_.end())
            return it->second;
        if (auto it = codex_portraits_.find(std::string(raw_id)); it != codex_portraits_.end())
            return it->second;
        return "module:hades2:tex:Portraits\\Codex\\CodexPortrait_" + clean;
    };

    auto is_object_used = [&](std::uint64_t obj_tbl) -> bool {
        if (!obj_tbl)
            return true;
        if (IsTrueBoolField(host, obj_tbl, "Used") ||
            IsTrueBoolField(host, obj_tbl, "UseableOff") ||
            IsTrueBoolField(host, obj_tbl, "PickedUp") ||
            IsTrueBoolField(host, obj_tbl, "Destroyed") ||
            IsTrueBoolField(host, obj_tbl, "Consumed") ||
            IsTrueBoolField(host, obj_tbl, "Harvested") ||
            IsTrueBoolField(host, obj_tbl, "RewardPickedUp")) {
            return true;
        }
        if (auto ru = LuaReader::GetField(host, obj_tbl, "RemainingUses");
            ru && ru->IsNumber() && RoundI64(ru->AsNumber()) <= 0) {
            return true;
        }
        if (auto uo = LuaReader::GetField(host, obj_tbl, "UseableOn");
            uo && uo->IsBool() && (uo->val_u64 & 0xFFFFFFFFu) == 0) {
            return true;
        }
        if (auto oid = LuaReader::GetField(host, obj_tbl, "ObjectId"); oid && oid->IsNumber()) {
            if (used_obj_ids.contains(RoundI64(oid->AsNumber())))
                return true;
        }
        return false;
    };

    // 1. Identify current God / Character / Guardian in the room
    std::string actor_name, actor_sub, actor_icon;
    const bool is_hub = cur_rname.starts_with("Hub") || cur_rname.starts_with("DeathArea");
    if (is_hub) {
        actor_name = Tr("Hecate & Allies", "Hecate & Allies");
        actor_sub = u_p0.at_crossroads;
        actor_icon = resolve_npc_portrait("Hecate");
    } else {
        // Check active NPCs / Bosses in ActiveEnemies
        std::string found_boss_name, found_boss_clean;
        std::string found_npc_name, found_npc_raw, found_npc_clean;
        if (cached_globals_) {
            if (auto ae = LuaReader::GetField(host, cached_globals_, "ActiveEnemies");
                ae && ae->IsTable()) {
                LuaReader::ForEachHashValues(host, ae->val_u64, [&](const LuaReader::TValue& uv) {
                    if (!uv.IsTable())
                        return;
                    if (IsTrueBoolField(host, uv.val_u64, "IsDead") ||
                        IsTrueBoolField(host, uv.val_u64, "Exiting")) {
                        return;
                    }
                    const std::string ename = read_str_field(uv.val_u64, "Name", 64);
                    if (ename.empty())
                        return;
                    if (ename.starts_with("NPC_")) {
                        if (found_npc_raw.empty()) {
                            found_npc_raw = ename;
                            found_npc_clean = CleanNpcPortraitId(ename);
                            std::string disp = catalog_.NameOr(ename);
                            if (disp == ename || disp.starts_with("NPC_")) {
                                std::string alt = catalog_.NameOr(found_npc_clean);
                                disp = (alt != found_npc_clean) ? alt : found_npc_clean;
                            }
                            found_npc_name = std::move(disp);
                        }
                        return;
                    }
                    bool is_boss = IsTrueBoolField(host, uv.val_u64, "IsBoss");
                    if (!is_boss && enemy_data_tbl) {
                        if (auto ee = LuaReader::GetField(host, enemy_data_tbl, ename);
                            ee && ee->IsTable() && IsTrueBoolField(host, ee->val_u64, "IsBoss")) {
                            is_boss = true;
                        }
                    }
                    if (!is_boss && (ename == "Hecate" || ename == "Scylla" ||
                                     ename == "InfestedCerberus" || ename == "Chronos" ||
                                     ename == "Polyphemus" || ename == "Eris" ||
                                     ename == "Prometheus" || ename == "TyphonHead" ||
                                     ename == "Zagreus")) {
                        is_boss = true;
                    }
                    if (is_boss && found_boss_name.empty()) {
                        found_boss_clean = CleanNpcPortraitId(ename);
                        std::string disp = catalog_.NameOr(ename);
                        if (disp == ename) {
                            std::string alt = catalog_.NameOr("NPC_" + found_boss_clean + "_01");
                            disp = (!alt.starts_with("NPC_")) ? alt : found_boss_clean;
                        }
                        found_boss_name = std::move(disp);
                    }
                });
            }
        }

        if (!found_npc_name.empty()) {
            actor_name = found_npc_name;
            if (found_npc_clean == "Charon")
                actor_sub = Tr("Boutique de Charon", "Charon's Shop");
            else if (cur_enc_name.find("Combat") != std::string::npos)
                actor_sub = Tr("Allie de Combat", "Combat Ally");
            else
                actor_sub = Tr("Personnage en Rencontre", "Encounter Character");
            actor_icon = resolve_npc_portrait(found_npc_raw);
        } else if (!found_boss_name.empty()) {
            actor_name = found_boss_name;
            actor_sub = Tr("Gardien de la Chambre", "Region Guardian");
            actor_icon = resolve_npc_portrait(found_boss_clean);
        } else if (cur_enc_name.starts_with("Devotion") || cur_rw_type == "Devotion") {
            std::string godA, godB, symA = "Pom";
            if (cur_enc_tbl) {
                std::string la = read_str_field(cur_enc_tbl, "LootAName", 32);
                std::string lb = read_str_field(cur_enc_tbl, "LootBName", 32);
                if (!la.empty()) {
                    const GodInfo gi = InferGod(la, "", active_lang_);
                    godA = gi.name;
                    symA = gi.symbol;
                }
                if (!lb.empty())
                    godB = InferGod(lb, "", active_lang_).name;
            }
            actor_name = (!godA.empty() && !godB.empty()) ? (godA + " & " + godB) : Tr("Dieux de l'Olympe", "Olympian Gods");
            actor_sub = Tr("Epreuve des Dieux", "Trial of the Gods");
            actor_icon = "module:hades2:tex:GUI\\Screens\\BoonSelectSymbols\\" + symA;
        } else if (cur_enc_name.starts_with("Shop") || cur_enc_name == "BridgeShop" ||
                   cur_enc_name == "TyphonShop" || cur_rw_type == "Shop") {
            actor_name = "Charon";
            actor_sub = Tr("Boutique de Charon", "Charon's Shop");
            actor_icon = resolve_npc_portrait("Charon");
        } else {
            // Check encounter allies by encounter name (ArtemisCombat, NemesisCombat, HeraclesCombat, IcarusCombat, AthenaCombat, Story_*)
            static constexpr std::pair<const char*, const char*> kEncActors[]{
                {"ArtemisCombat", "Artemis"},
                {"NemesisCombat", "Nemesis"},
                {"NemesisRandomEvent", "Nemesis"},
                {"HeraclesCombat", "Heracles"},
                {"IcarusCombat", "Icarus"},
                {"AthenaCombat", "Athena"},
                {"Story_Arachne", "Arachne"},
                {"Story_Narcissus", "Narcissus"},
                {"Story_Echo", "Echo"},
                {"Story_Medea", "Medea"},
                {"Story_Circe", "Circe"},
                {"Story_Dionysus", "Dionysus"},
                {"Story_Heracles", "Heracles"},
                {"Story_Hades", "Hades"},
                {"Story_Chronos", "Chronos"},
            };
            for (const auto& [pat, npc_key] : kEncActors) {
                if (cur_enc_name.find(pat) != std::string::npos) {
                    std::string disp = catalog_.NameOr(std::string("NPC_") + npc_key + "_01");
                    if (disp.starts_with("NPC_"))
                        disp = catalog_.NameOr(npc_key);
                    actor_name = disp;
                    actor_sub = (std::string_view(pat).starts_with("Story_"))
                                    ? Tr("Rencontre", "Encounter")
                                    : Tr("Allie en Salle", "Chamber Ally");
                    actor_icon = resolve_npc_portrait(npc_key);
                    break;
                }
            }
        }

        // Check active unpicked LootObjects or room's ForceLootName / ChosenRewardType
        std::string active_loot_name;
        if (cached_globals_) {
            if (auto lo = LuaReader::GetField(host, cached_globals_, "LootObjects");
                lo && lo->IsTable()) {
                LuaReader::ForEachHashValues(host, lo->val_u64, [&](const LuaReader::TValue& lv) {
                    if (!lv.IsTable() || !active_loot_name.empty() || is_object_used(lv.val_u64))
                        return;
                    std::string ln = read_str_field(lv.val_u64, "Name", 48);
                    if (!ln.empty())
                        active_loot_name = std::move(ln);
                });
            }
        }
        const std::string god_loot = !active_loot_name.empty() ? active_loot_name : cur_force_loot;
        if (actor_name.empty() && !god_loot.empty()) {
            const GodInfo gi = InferGod(god_loot, "", active_lang_);
            if (god_loot == "TrialUpgrade") {
                actor_name = "Chaos";
                actor_sub = active_loot_name.empty() ? Tr("Bienfait du Chaos", "Chaos Blessing")
                                                     : Tr("Chaos (A recuperer)", "Chaos (Pick up)");
                actor_icon = "module:hades2:tex:GUI\\Screens\\BoonSelectSymbols\\Chaos";
            } else if (god_loot == "SpellDrop") {
                actor_name = "Selene";
                actor_sub = active_loot_name.empty() ? Tr("Malefice en salle", "Hex in room")
                                                     : Tr("Selene (A recuperer)", "Selene (Pick up)");
                actor_icon = "module:hades2:tex:GUI\\Screens\\BoonIcons\\Selene_27";
            } else if (god_loot == "WeaponUpgrade") {
                actor_name = Tr("Dedale", "Daedalus");
                actor_sub = active_loot_name.empty() ? Tr("Marteau en salle", "Hammer in room")
                                                     : Tr("Marteau (A recuperer)", "Hammer (Pick up)");
                actor_icon = "module:hades2:tex:GUI\\Screens\\BoonSelectSymbols\\Hammer";
            } else if (std::string_view(gi.name) != "Olympe" &&
                       std::string_view(gi.name) != "Olympus") {
                actor_name = gi.name;
                actor_sub = active_loot_name.empty() ? Tr("Dieu en salle (Combat)", "God in room (Combat)")
                                                     : Tr("Bienfait a recuperer", "Boon to claim");
                actor_icon = std::string("module:hades2:tex:GUI\\Screens\\BoonSelectSymbols\\") + gi.symbol;
            }
        }
        if (actor_name.empty()) {
            if (cur_rw_type == "HermesUpgrade") {
                actor_name = "Hermes";
                actor_sub = Tr("Dieu de la Vitesse", "God of Swiftness");
                actor_icon = "module:hades2:tex:GUI\\Screens\\BoonSelectSymbols\\Hermes";
            } else if (cur_rw_type == "TrialUpgrade") {
                actor_name = "Chaos";
                actor_sub = Tr("Porte du Chaos", "Chaos Gate");
                actor_icon = "module:hades2:tex:GUI\\Screens\\BoonSelectSymbols\\Chaos";
            } else if (cur_rw_type == "SpellDrop") {
                actor_name = "Selene";
                actor_sub = Tr("Malefice de Selene", "Selene Hex");
                actor_icon = "module:hades2:tex:GUI\\Screens\\BoonIcons\\Selene_27";
            } else if (cur_rw_type == "WeaponUpgrade" || cur_rw_type == "WeaponUpgradeDrop") {
                actor_name = Tr("Dedale", "Daedalus");
                actor_sub = Tr("Marteau d'Amelioration", "Upgrade Hammer");
                actor_icon = "module:hades2:tex:GUI\\Screens\\BoonSelectSymbols\\Hammer";
            } else {
                actor_name = Tr("Aucun Dieu / PNJ", "No God / NPC");
                actor_sub = (cur_rname.find("Combat") != std::string::npos)
                                ? Tr("Chambre de combat", "Combat chamber")
                                : Tr("Salle tranquille", "Quiet chamber");
                actor_icon = "module:hades2:tex:GUI\\Screens\\Codex\\Icon-Unseen";
            }
        }
    }

    // 2. Identify ALL Bonuses in the current room (available AND collected!)
    struct BonusItem {
        std::string name;
        std::string icon;
        bool done = false;
    };
    std::vector<BonusItem> bonuses;
    auto push_bonus = [&](std::string n, std::string ic, bool done = false) {
        if (n.empty())
            return;
        for (auto& b : bonuses) {
            if (b.name == n) {
                if (!done)
                    b.done = false; // if another uncollected copy exists, keep available
                return;
            }
        }
        bonuses.push_back(BonusItem{std::move(n), std::move(ic), done});
    };

    if (cr_tbl && !is_hub) {
        if (IsTrueBoolField(host, cr_tbl, "ForceSecretDoor"))
            push_bonus(Tr("Porte du Chaos", "Chaos Gate"), "module:hades2:tex:Items\\Loot\\PreviewOnly\\Mystery_Chaos", false);

        auto check_room_obj = [&](const char* key, const char* label, const char* icon) {
            if (auto ov = LuaReader::GetField(host, cr_tbl, key); ov && ov->IsTable()) {
                push_bonus(label, icon, is_object_used(ov->val_u64));
            }
        };
        check_room_obj("WellShop", Tr("Puits de Charon", "Well of Charon"), "module:hades2:tex:Items\\Loot\\PreviewOnly\\Shop");
        check_room_obj("SurfaceShop", Tr("Autel d'Hermes", "Shrine of Hermes"), "module:hades2:tex:GUI\\Screens\\BoonSelectSymbols\\Hermes");
        check_room_obj("SellTraitShop", Tr("Bassin de Purification", "Pool of Purging"), "module:hades2:tex:GUI\\Icons\\ReRoll");
        check_room_obj("MetaRewardStand", Tr("Autel d'Offrande", "Offering Altar"), "module:hades2:tex:Items\\Resources\\Common\\MetaCurrency");
        check_room_obj("ChallengeSwitch", Tr("Coffre Infernal", "Infernal Trove"), "module:hades2:tex:GUI\\Icons\\Currency_Big");
    }

    std::unordered_set<std::int64_t> req_obj_ids;
    const bool exits_unlocked = cr_tbl && IsTrueBoolField(host, cr_tbl, "ExitsUnlocked");
    if (cached_globals_ && !is_hub) {
        if (auto ms = LuaReader::GetField(host, cached_globals_, "MapState"); ms && ms->IsTable()) {
            if (auto rro = LuaReader::GetField(host, ms->val_u64, "RoomRequiredObjects");
                rro && rro->IsTable()) {
                LuaReader::ForEachHashEntries(host, rro->val_u64, [&](const LuaReader::TValue& k,
                                                                     const LuaReader::TValue& v) {
                    if (k.IsNumber() && !v.IsNil())
                        req_obj_ids.insert(RoundI64(k.AsNumber()));
                });
            }
            if (auto ao = LuaReader::GetField(host, ms->val_u64, "ActiveObstacles");
                ao && ao->IsTable()) {
                LuaReader::ForEachHashEntries(host, ao->val_u64, [&](const LuaReader::TValue& k,
                                                                     const LuaReader::TValue& ov) {
                    if (!ov.IsTable())
                        return;
                    const bool used = (k.IsNumber() && used_obj_ids.contains(RoundI64(k.AsNumber()))) ||
                                      is_object_used(ov.val_u64);
                    const std::string oname = read_str_field(ov.val_u64, "Name", 48);
                    if (oname.empty())
                        return;
                    if (oname == "SecretDoor")
                        push_bonus(Tr("Porte du Chaos", "Chaos Gate"), "module:hades2:tex:Items\\Loot\\PreviewOnly\\Mystery_Chaos", used);
                    else if (oname == "HealthFountain" || oname == "ManaFountain")
                        push_bonus(Tr("Fontaine de Soin", "Healing Fountain"), "module:hades2:tex:GUI\\Icons\\Life", used);
                    else if (oname == "PickaxePoint")
                        push_bonus(Tr("Minerai (Pioche)", "Ore Outcrop (Pick)"), "module:hades2:tex:GUI\\Icons\\Pickaxe", used);
                    else if (oname == "ShovelPoint")
                        push_bonus(Tr("Graine (Pelle)", "Dig Spot (Spade)"), "module:hades2:tex:GUI\\Icons\\Shovel", used);
                    else if (oname == "ExorcismPoint")
                        push_bonus(Tr("Ombre (Tablette)", "Lost Shade (Tablet)"), "module:hades2:tex:GUI\\Icons\\ExorcismBook",
                                   used || (cr_tbl && IsTrueBoolField(host, cr_tbl, "ExorcismPointUsed")));
                    else if (oname == "FishingPoint")
                        push_bonus(Tr("Point de Peche", "Fishing Point"), "module:hades2:tex:GUI\\Icons\\FishingRod",
                                   used || (cr_tbl && IsTrueBoolField(host, cr_tbl, "FishingPointUsed")));
                    else if (oname == "HarvestPoint")
                        push_bonus(Tr("Plante a Recolter", "Plant to Harvest"), "module:hades2:tex:GUI\\Icons\\Gather",
                                   used || (cr_tbl && IsTrueBoolField(host, cr_tbl, "HarvestPointUsed")));
                    else if (oname == "ShrinePointDoor")
                        push_bonus(Tr("Porte du Serment", "Oath Gate"), "module:hades2:tex:GUI\\Icons\\ShrinePoint_HUD", used);
                });
            }
            if (auto opt = LuaReader::GetField(host, ms->val_u64, "OptionalRewards");
                opt && opt->IsTable()) {
                LuaReader::ForEachHashValues(host, opt->val_u64, [&](const LuaReader::TValue& rv) {
                    if (!rv.IsTable())
                        return;
                    const std::string rn = read_str_field(rv.val_u64, "Name", 48);
                    if (rn.empty())
                        return;
                    std::string rl, ri;
                    resolve_reward(rn, "", "", "", 0, rl, ri);
                    push_bonus(std::move(rl), std::move(ri), is_object_used(rv.val_u64));
                });
            }
        }
        // LootObjects in the room (unpicked vs already picked up)
        if (auto lo = LuaReader::GetField(host, cached_globals_, "LootObjects");
            lo && lo->IsTable()) {
            LuaReader::ForEachHashEntries(host, lo->val_u64, [&](const LuaReader::TValue& k,
                                                                 const LuaReader::TValue& lv) {
                if (!lv.IsTable())
                    return;
                const std::string ln = read_str_field(lv.val_u64, "Name", 48);
                if (ln.empty())
                    return;
                const std::int64_t oid = k.IsNumber() ? RoundI64(k.AsNumber()) : 0;
                const bool loot_done = is_object_used(lv.val_u64) ||
                                       (exits_unlocked && (oid == 0 || !req_obj_ids.contains(oid)));
                std::string rl, ri;
                resolve_reward("", ln, "", "", 0, rl, ri);
                push_bonus(std::move(rl), std::move(ri), loot_done);
            });
        }
    }

    // Room main reward (if not Shop/Story/Empty/ClockworkGoal; marked collected once ExitsUnlocked)
    if (!is_hub && (!cur_force_loot.empty() ||
                    (!cur_rw_type.empty() && cur_rw_type != "Shop" && cur_rw_type != "Story" &&
                     cur_rw_type != "Empty" && cur_rw_type != "ClockworkGoal"))) {
        std::string rl, ri;
        resolve_reward(cur_rw_type, cur_force_loot, cur_rname, "", cur_enc_tbl, rl, ri);
        push_bonus(std::move(rl), std::move(ri), exits_unlocked);
    }

    std::stable_sort(bonuses.begin(), bonuses.end(), [](const BonusItem& a, const BonusItem& b) {
        return !a.done && b.done; // uncollected bonuses first
    });
    const auto& u_path = GetUiStrings(active_lang_);
    const int bonus_emit = std::min<int>(6, static_cast<int>(bonuses.size()));
    if (host.publish_i64)
        host.publish_i64(host.userdata, "path.bonuses.count", static_cast<std::int64_t>(bonus_emit));
    for (int i = 0; i < bonus_emit; ++i) {
        PublishIndexedI64(host, "path.bonuses", i, "on", 1);
        PublishIndexedI64(host, "path.bonuses", i, "done", bonuses[i].done ? 1 : 0);
        PublishIndexedI64(host, "path.bonuses", i, "avail", bonuses[i].done ? 0 : 1);
        PublishIndexedText(host, "path.bonuses", i, "name", bonuses[i].name);
        PublishIndexedText(host, "path.bonuses", i, "icon", bonuses[i].icon);
        PublishIndexedText(host, "path.bonuses", i, "status",
                           bonuses[i].done ? u_path.collected : u_path.avail);
    }

    std::string bonus_name = Tr("Aucun bonus", "No bonus");
    std::string bonus_sub = is_hub ? Tr("Sanctuaire hors traversee", "Sanctum (outside night)")
                                   : Tr("Pas de recolte, puits ou coffre", "No harvest, well or trove");
    std::string bonus_icon = "module:hades2:tex:GUI\\Icons\\ManaCrystal";
    if (!bonuses.empty()) {
        bonus_name = bonuses[0].name;
        bonus_icon = bonuses[0].icon;
        if (bonuses.size() == 1) {
            bonus_sub = Tr("Disponible dans cette salle", "Available in this chamber");
        } else {
            bonus_sub.clear();
            for (std::size_t i = 0; i < bonuses.size(); ++i) {
                if (i > 0)
                    bonus_sub += " - ";
                bonus_sub += bonuses[i].name;
            }
        }
    }

    if (host.publish_i64) {
        host.publish_i64(host.userdata, "path.actor_on", 1);
        host.publish_i64(host.userdata, "path.bonus_on", 1);
        host.publish_i64(host.userdata, "path.bonus_count", static_cast<std::int64_t>(bonuses.size()));
    }
    if (host.publish_text) {
        host.publish_text(host.userdata, "path.actor_name", actor_name.c_str());
        host.publish_text(host.userdata, "path.actor_sub", actor_sub.c_str());
        host.publish_text(host.userdata, "path.actor_icon", actor_icon.c_str());
        host.publish_text(host.userdata, "path.bonus_name", bonus_name.c_str());
        host.publish_text(host.userdata, "path.bonus_sub", TruncateUtf8(bonus_sub, 72).c_str());
        host.publish_text(host.userdata, "path.bonus_icon", bonus_icon.c_str());
    }

    // Option 3: Biome Progression Map (depth, expected biome length, boss hint, last 6 room reward icons)
    std::vector<std::string> hist_icons;
    std::int64_t biome_cur = 0;
    std::int64_t biome_max = 10;
    {
        if (auto bd = LuaReader::GetField(host, cached_current_run_, "BiomeDepthCache");
            bd && bd->IsNumber()) {
            biome_cur = std::max<std::int64_t>(0, RoundI64(bd->AsNumber()));
        }
        std::string rset;
        if (auto cr = LuaReader::GetField(host, cached_current_run_, "CurrentRoom");
            cr && cr->IsTable()) {
            rset = read_str_field(cr->val_u64, "RoomSetName", 16);
        }
        if (rset == "F") biome_max = 11;      // Erebe
        else if (rset == "G") biome_max = 10; // Oceanos
        else if (rset == "H") biome_max = 6;  // Champs des Pleurs
        else if (rset == "I") biome_max = 8;  // Tartare
        else if (rset == "N") biome_max = 9;  // Ephyre
        else if (rset == "O") biome_max = 10; // Thessalie
        else if (rset == "P") biome_max = 11; // Olympe
        else if (rset == "Q") biome_max = 8;  // Sommet
    }

    if (auto rh = LuaReader::GetField(host, cached_current_run_, "RoomHistory");
        rh && rh->IsTable()) {
        auto rooms = LuaReader::ReadArray(host, rh->val_u64, 64);
        std::string trail;
        const std::size_t start = rooms.size() > 6 ? rooms.size() - 6 : 0;
        for (std::size_t i = start; i < rooms.size(); ++i) {
            if (!rooms[i].IsTable())
                continue;
            std::string raw_rname = read_str_field(rooms[i].val_u64, "Name", 32);
            std::string rw_str = read_str_field(rooms[i].val_u64, "ChosenRewardType", 48);
            std::string fl_str = read_str_field(rooms[i].val_u64, "ForceLootName", 48);
            {
                std::string hl, hi;
                resolve_reward(rw_str, fl_str, raw_rname, "", 0, hl, hi);
                if (!hi.empty())
                    hist_icons.push_back(std::move(hi));
            }
            std::string rname = raw_rname;
            if (!rname.empty())
                rname = TranslateRoomType(rname, true, active_lang_);
            std::string tag;
            if (!fl_str.empty()) {
                const GodInfo gi = InferGod(fl_str, "", active_lang_);
                if (std::string_view(gi.name) != "Olympe" &&
                    std::string_view(gi.name) != "Olympus")
                    tag = gi.name;
            }
            if (tag.empty() && !rw_str.empty())
                tag = TranslateRewardName(rw_str, active_lang_, &catalog_);
            if (!trail.empty())
                trail += " > ";
            if (!rname.empty() && !tag.empty())
                trail += rname + " (" + tag + ")";
            else if (!rname.empty())
                trail += rname;
            else
                trail += tag;
        }
        if (host.publish_text)
            host.publish_text(host.userdata, "path.trail", trail.c_str());
    }
    {
        const std::int64_t b_on = biome_cur > 0 ? 1 : 0;
        const std::int64_t b_clamped = std::min(biome_cur, biome_max);
        std::string b_prog = std::string(u_path.room_word) + " " + std::to_string(biome_cur) +
                             " / " + std::to_string(biome_max);
        std::string b_hint = u_path.in_progress;
        if (biome_cur >= biome_max - 1)
            b_hint = u_path.boss_imminent;
        else if (biome_cur >= biome_max - 2)
            b_hint = u_path.boss_near;
        else if (biome_cur >= biome_max / 2 && biome_cur <= biome_max / 2 + 1)
            b_hint = u_path.mid_biome;
        if (host.publish_i64) {
            host.publish_i64(host.userdata, "path.biome_on", b_on);
            host.publish_i64(host.userdata, "path.biome_cur", b_clamped);
            host.publish_i64(host.userdata, "path.biome_max", biome_max);
        }
        if (host.publish_text) {
            host.publish_text(host.userdata, "path.biome_progress", b_prog.c_str());
            host.publish_text(host.userdata, "path.boss_hint", b_hint.c_str());
        }
        for (int hi = 0; hi < 6; ++hi) {
            if (hi < static_cast<int>(hist_icons.size())) {
                PublishIndexedI64(host, "path.hist", hi, "on", 1);
                PublishIndexedText(host, "path.hist", hi, "icon", hist_icons[static_cast<std::size_t>(hi)]);
            } else {
                PublishIndexedI64(host, "path.hist", hi, "on", 0);
            }
        }
    }

    // Live exit doors in current chamber (MapState.OfferedExitDoors)
    struct DoorRow {
        std::string name;
        std::string room;
        std::string icon;
        std::string duo_badge;
    };
    std::vector<DoorRow> doors;
    if (cached_globals_) {
        if (auto ms = LuaReader::GetField(host, cached_globals_, "MapState");
            ms && ms->IsTable()) {
            if (auto oed = LuaReader::GetField(host, ms->val_u64, "OfferedExitDoors");
                oed && oed->IsTable()) {
                LuaReader::ForEachHashValues(host, oed->val_u64, [&](const LuaReader::TValue& dv) {
                    if (!dv.IsTable())
                        return;
                    auto rm = LuaReader::GetField(host, dv.val_u64, "Room");
                    if (!rm || !rm->IsTable())
                        return;
                    std::string rname = read_str_field(rm->val_u64, "Name", 32);
                    std::string rw_type = read_str_field(rm->val_u64, "ChosenRewardType", 48);
                    std::string loot_name = read_str_field(rm->val_u64, "ForceLootName", 48);
                    std::string anim_preview = read_str_field(dv.val_u64, "RewardPreviewAnimName", 64);
                    std::uint64_t enc_tbl = 0;
                    if (auto enc = LuaReader::GetField(host, rm->val_u64, "Encounter");
                        enc && enc->IsTable()) {
                        enc_tbl = enc->val_u64;
                    }
                    if (rname.empty() && rw_type.empty())
                        return;

                    DoorRow dr;
                    dr.room = TranslateRoomType(rname, false, active_lang_);
                    std::string label, icon;
                    resolve_reward(rw_type, loot_name, rname, anim_preview, enc_tbl, label, icon);
                    dr.name = label.empty() ? TranslateRoomType(rname, false, active_lang_) : label;
                    dr.icon = std::move(icon);
                    // Option 4: Tag God exit doors with DUO! when a Duo is currently ready with this God
                    if (!loot_name.empty()) {
                        const GodInfo gi = InferGod(loot_name, "", active_lang_);
                        if (duo_ready_gods_.contains(gi.name))
                            dr.duo_badge = "DUO!";
                    } else if (rw_type == "HermesUpgrade" && duo_ready_gods_.contains("Hermes")) {
                        dr.duo_badge = "DUO!";
                    }
                    doors.push_back(std::move(dr));
                });
            }
        }
    }
    const int door_emit = std::min<int>(8, static_cast<int>(doors.size()));
    if (host.publish_i64)
        host.publish_i64(host.userdata, "path.doors.count", static_cast<std::int64_t>(door_emit));
    for (int i = 0; i < door_emit; ++i) {
        PublishIndexedI64(host, "path.doors", i, "on", 1);
        PublishIndexedI64(host, "path.doors", i, "duo_on", doors[i].duo_badge.empty() ? 0 : 1);
        PublishIndexedText(host, "path.doors", i, "name", doors[i].name);
        PublishIndexedText(host, "path.doors", i, "room", doors[i].room);
        PublishIndexedText(host, "path.doors", i, "icon", doors[i].icon);
        PublishIndexedText(host, "path.doors", i, "duo_badge", doors[i].duo_badge);
    }
}

void Reader::SampleUpgradeChoice(const EdenDsmodHostApi& host) {
    // Option 1 (Upgraded): Live Boon Choice Helper with Rarity slots, Elements, Replacement warning,
    // Duo unlocks (1/2 and 2/2), Legendary, Infusion, and New/Prophecy detection.
    std::int64_t active = 0;
    std::string god_name = GetUiStrings(active_lang_).tab_boons;
    std::string god_icon = "module:hades2:tex:GUI\\Icons\\RandomLoot";
    struct ChoiceRow {
        std::string name;
        std::string rarity;
        std::string slot_bg;
        std::string slot;
        std::string icon;
        std::string desc;
        std::string badge;
        std::string replace_txt;
        std::string elem_icon;
        std::string elem_txt;
    };
    std::vector<ChoiceRow> choices;

    if (cached_globals_) {
        std::uint64_t trait_data_tbl = 0;
        if (auto td = LuaReader::GetField(host, cached_globals_, "TraitData"); td && td->IsTable())
            trait_data_tbl = td->val_u64;
        std::uint64_t traits_taken_tbl = 0;
        if (cached_game_state_) {
            if (auto tt = LuaReader::GetField(host, cached_game_state_, "TraitsTaken"); tt && tt->IsTable())
                traits_taken_tbl = tt->val_u64;
        }

        if (auto screens = LuaReader::GetField(host, cached_globals_, "ActiveScreens");
            screens && screens->IsTable()) {
            if (auto uc = LuaReader::GetField(host, screens->val_u64, "UpgradeChoice");
                uc && uc->IsTable()) {
                if (auto src = LuaReader::GetField(host, uc->val_u64, "Source");
                    src && src->IsTable()) {
                    if (auto sn = LuaReader::GetField(host, src->val_u64, "Name");
                        sn && sn->IsString()) {
                        if (auto s = LuaReader::ReadString(host, sn->val_u64, 48)) {
                            const GodInfo gi = InferGod(*s, "", active_lang_);
                            god_name = gi.name;
                            if (std::string_view(gi.symbol) != "Boon")
                                god_icon = std::string("module:hades2:tex:GUI\\Screens\\BoonSelectSymbols\\") + gi.symbol;
                        }
                    }
                    // Also read UpgradeButtons if available for processed tooltip/rarity data
                    std::vector<LuaReader::TValue> ubtns;
                    if (auto ub = LuaReader::GetField(host, uc->val_u64, "UpgradeButtons");
                        ub && ub->IsTable()) {
                        ubtns = LuaReader::ReadArray(host, ub->val_u64, 4);
                    }
                    if (auto opts = LuaReader::GetField(host, src->val_u64, "UpgradeOptions");
                        opts && opts->IsTable()) {
                        auto opt_arr = LuaReader::ReadArray(host, opts->val_u64, 4);
                        for (std::size_t oi = 0; oi < opt_arr.size(); ++oi) {
                            const auto& ov = opt_arr[oi];
                            if (!ov.IsTable())
                                continue;
                            std::string item_name;
                            if (auto iv = LuaReader::GetField(host, ov.val_u64, "ItemName");
                                iv && iv->IsString()) {
                                if (auto s = LuaReader::ReadString(host, iv->val_u64, 64))
                                    item_name = *s;
                            }
                            if (item_name.empty())
                                continue;
                            std::string rar = "Common";
                            if (auto rv = LuaReader::GetField(host, ov.val_u64, "Rarity");
                                rv && rv->IsString()) {
                                if (auto s = LuaReader::ReadString(host, rv->val_u64, 32))
                                    rar = *s;
                            }
                            std::string replace_id;
                            if (auto tr = LuaReader::GetField(host, ov.val_u64, "TraitToReplace");
                                tr && tr->IsString()) {
                                if (auto s = LuaReader::ReadString(host, tr->val_u64, 64))
                                    replace_id = *s;
                            }
                            std::uint64_t td_e = 0;
                            if (trait_data_tbl) {
                                if (auto te = LuaReader::GetField(host, trait_data_tbl, item_name);
                                    te && te->IsTable()) {
                                    td_e = te->val_u64;
                                }
                            }
                            // Check if UpgradeButtons[oi].Data has processed rarity/tooltip data
                            std::uint64_t btn_data = 0;
                            if (oi < ubtns.size() && ubtns[oi].IsTable()) {
                                if (auto bd = LuaReader::GetField(host, ubtns[oi].val_u64, "Data");
                                    bd && bd->IsTable()) {
                                    btn_data = bd->val_u64;
                                }
                            }
                            ChoiceRow cr;
                            const auto& u_ch = GetUiStrings(active_lang_);
                            cr.name = catalog_.NameOr(item_name);
                            const char* tr_r = TranslateRarity(rar, active_lang_);
                            cr.rarity = tr_r ? tr_r : rar;
                            if (rar == "Duo")
                                cr.slot_bg = "module:hades2:tex:GUI\\Screens\\BoonSelect\\BoonSlot_Duo";
                            else if (rar == "Legendary")
                                cr.slot_bg = "module:hades2:tex:GUI\\Screens\\BoonSelect\\BoonSlot_Legendary";
                            else if (rar == "Heroic")
                                cr.slot_bg = "module:hades2:tex:GUI\\Screens\\BoonSelect\\BoonSlot_Heroic";
                            else if (rar == "Epic")
                                cr.slot_bg = "module:hades2:tex:GUI\\Screens\\BoonSelect\\BoonSlot_Epic";
                            else if (rar == "Rare")
                                cr.slot_bg = "module:hades2:tex:GUI\\Screens\\BoonSelect\\BoonSlot_Rare";
                            else
                                cr.slot_bg = "module:hades2:tex:GUI\\Screens\\BoonSelect\\BoonSlot_Common";

                            cr.icon = god_icon;
                            if (td_e) {
                                if (auto ic = LuaReader::GetField(host, td_e, "Icon");
                                    ic && ic->IsString()) {
                                    if (auto s = LuaReader::ReadString(host, ic->val_u64, 64))
                                        cr.icon = "module:hades2:tex:" + *s;
                                }
                                if (auto sl = LuaReader::GetField(host, td_e, "Slot");
                                    sl && sl->IsString()) {
                                    if (auto s = LuaReader::ReadString(host, sl->val_u64, 32)) {
                                        if (const char* tr_s = TranslateSlot(*s, active_lang_))
                                            cr.slot = tr_s;
                                    }
                                }
                                // Element granted by this boon
                                if (auto els = LuaReader::GetField(host, td_e, "Elements");
                                    els && els->IsTable()) {
                                    for (const auto& ev : LuaReader::ReadArray(host, els->val_u64, 2)) {
                                        if (ev.IsString()) {
                                            if (auto es = LuaReader::ReadString(host, ev.val_u64, 16)) {
                                                if (*es == "Fire" || *es == "Water" || *es == "Air" || *es == "Earth" || *es == "Aether") {
                                                    cr.elem_icon = "module:hades2:tex:GUI\\Icons\\Element_" + *es;
                                                    cr.elem_txt = "+1";
                                                }
                                                break;
                                            }
                                        }
                                    }
                                }
                            }
                            if (!replace_id.empty()) {
                                cr.replace_txt = std::string(u_ch.choice_replaces) + " " + catalog_.NameOr(replace_id);
                            }

                            std::uint64_t fmt_tbl = btn_data ? btn_data : td_e;
                            std::string ddesc = fmt_tbl
                                ? FormatTraitDescAtRank(host, catalog_, fmt_tbl, item_name, 1)
                                : catalog_.DescOr(item_name);
                            cr.desc = TruncateUtf8(CleanSjsonText(ddesc), 185);

                            // Priority Synergy Engine: Duo > Legendary > Unlocks Duo > 1/2 Duo > Infusion > New
                            if (rar == "Duo") {
                                cr.badge = u_ch.choice_duo;
                            } else if (rar == "Legendary") {
                                cr.badge = u_ch.choice_leg;
                            } else {
                                std::string partial_duo;
                                for (const auto& req : duo_reqs_) {
                                    if (owned_traits_cache_.contains(req.id))
                                        continue;
                                    int miss_before = 0;
                                    int miss_after = 0;
                                    for (const auto& set : req.sets) {
                                        bool has_b = false, has_a = false;
                                        for (const auto& cand : set) {
                                            if (owned_traits_cache_.contains(cand)) has_b = true;
                                            if (cand == item_name) has_a = true;
                                        }
                                        if (!has_b) ++miss_before;
                                        if (!has_b && !has_a) ++miss_after;
                                    }
                                    if (miss_before == 1 && miss_after == 0) {
                                        cr.badge = std::string(u_ch.choice_unlocks_duo) + " " + catalog_.NameOr(req.id);
                                        break;
                                    }
                                    if (partial_duo.empty() && miss_before == 2 && miss_after == 1) {
                                        partial_duo = std::string(u_ch.choice_duo_lead) + " " + catalog_.NameOr(req.id);
                                    }
                                }
                                if (cr.badge.empty() && td_e &&
                                    IsTrueBoolField(host, td_e, "IsElementalTrait")) {
                                    cr.badge = u_ch.choice_infusion;
                                }
                                if (cr.badge.empty() && !partial_duo.empty()) {
                                    cr.badge = std::move(partial_duo);
                                }
                                if (cr.badge.empty() && traits_taken_tbl &&
                                    !LuaReader::GetField(host, traits_taken_tbl, item_name).has_value()) {
                                    cr.badge = u_ch.choice_new;
                                }
                            }
                            choices.push_back(std::move(cr));
                        }
                    }
                }
            }
        }
    }

    active = choices.empty() ? 0 : 1;
    const int emit = std::min<int>(3, static_cast<int>(choices.size()));
    std::string banner = std::string(GetUiStrings(active_lang_).choice_lbl) + " " + god_name + " >";
    if (host.publish_i64) {
        host.publish_i64(host.userdata, "choice.on", active);
        host.publish_i64(host.userdata, "choice.count", static_cast<std::int64_t>(emit));
    }
    if (host.publish_text) {
        host.publish_text(host.userdata, "choice.god", god_name.c_str());
        host.publish_text(host.userdata, "choice.god_icon", god_icon.c_str());
        host.publish_text(host.userdata, "choice.banner", banner.c_str());
    }
    for (int i = 0; i < 3; ++i) {
        if (i < emit) {
            PublishIndexedI64(host, "choice", i, "on", 1);
            PublishIndexedI64(host, "choice", i, "badge_on", choices[i].badge.empty() ? 0 : 1);
            PublishIndexedI64(host, "choice", i, "replace_on", choices[i].replace_txt.empty() ? 0 : 1);
            PublishIndexedI64(host, "choice", i, "elem_on", choices[i].elem_icon.empty() ? 0 : 1);
            PublishIndexedText(host, "choice", i, "name", choices[i].name);
            PublishIndexedText(host, "choice", i, "rarity", choices[i].rarity);
            PublishIndexedText(host, "choice", i, "slot_bg", choices[i].slot_bg);
            PublishIndexedText(host, "choice", i, "slot", choices[i].slot);
            PublishIndexedText(host, "choice", i, "icon", choices[i].icon);
            PublishIndexedText(host, "choice", i, "desc", choices[i].desc);
            PublishIndexedText(host, "choice", i, "badge", choices[i].badge);
            PublishIndexedText(host, "choice", i, "replace_txt", choices[i].replace_txt);
            PublishIndexedText(host, "choice", i, "elem_icon", choices[i].elem_icon);
            PublishIndexedText(host, "choice", i, "elem_txt", choices[i].elem_txt);
        } else {
            PublishIndexedI64(host, "choice", i, "on", 0);
            PublishIndexedI64(host, "choice", i, "badge_on", 0);
            PublishIndexedI64(host, "choice", i, "replace_on", 0);
            PublishIndexedI64(host, "choice", i, "elem_on", 0);
        }
    }
}

void Reader::SampleCauldronAndMarket(const EdenDsmodHostApi& host) {
    if (!cached_game_state_ || !cached_globals_)
        return;

    std::uint64_t res_tbl = 0;
    if (auto rv = LuaReader::GetField(host, cached_game_state_, "Resources"); rv && rv->IsTable())
        res_tbl = rv->val_u64;
    std::uint64_t res_data_tbl = 0;
    if (auto rd = LuaReader::GetField(host, cached_globals_, "ResourceData"); rd && rd->IsTable())
        res_data_tbl = rd->val_u64;

    auto res_owned = [&](std::string_view rid) -> std::int64_t {
        if (!res_tbl)
            return 0;
        if (auto v = LuaReader::GetField(host, res_tbl, rid); v && v->IsNumber())
            return RoundI64(v->AsNumber());
        return 0;
    };
    auto res_icon = [&](std::string_view rid) -> std::string {
        if (res_data_tbl) {
            if (auto re = LuaReader::GetField(host, res_data_tbl, rid); re && re->IsTable()) {
                if (auto ip = LuaReader::GetField(host, re->val_u64, "IconPath");
                    ip && ip->IsString()) {
                    if (auto s = LuaReader::ReadString(host, ip->val_u64, 96); s && !s->empty())
                        return "module:hades2:tex:" + *s;
                }
            }
        }
        return "module:hades2:tex:Items\\Resources\\Common\\MetaCurrency";
    };

    // -------------------------------------------------------------------------
    // 1. INCANTATIONS (CHAUDRON / ScreenData.GhostAdmin.ItemCategories[1])
    // -------------------------------------------------------------------------
    std::uint64_t wu_data_tbl = 0;
    if (auto wd = LuaReader::GetField(host, cached_globals_, "WorldUpgradeData");
        wd && wd->IsTable()) {
        wu_data_tbl = wd->val_u64;
    }
    std::uint64_t wu_added_tbl = 0;
    if (auto wa = LuaReader::GetField(host, cached_game_state_, "WorldUpgradesAdded");
        wa && wa->IsTable()) {
        wu_added_tbl = wa->val_u64;
    }
    std::uint64_t wu_rev_tbl = 0;
    if (auto wr = LuaReader::GetField(host, cached_game_state_, "WorldUpgradesRevealed");
        wr && wr->IsTable()) {
        wu_rev_tbl = wr->val_u64;
    }
    std::uint64_t screen_data_tbl = 0;
    if (auto sd = LuaReader::GetField(host, cached_globals_, "ScreenData"); sd && sd->IsTable())
        screen_data_tbl = sd->val_u64;

    struct IncantRow {
        int cat_idx = 0; // 1-based index in GhostAdmin.ItemCategories[1]
        bool can_buy = false;
        std::string name;
        std::string status;
        std::string cost;
        std::string desc;
        std::string icon;
    };
    std::vector<IncantRow> incants;
    if (screen_data_tbl && wu_data_tbl) {
        if (auto cats = LuaReader::GetPath(host, screen_data_tbl, {"GhostAdmin", "ItemCategories"});
            cats && cats->IsTable()) {
            auto cat_arr = LuaReader::ReadArray(host, cats->val_u64, 4);
            if (!cat_arr.empty() && cat_arr[0].IsTable()) {
                auto items = LuaReader::ReadArray(host, cat_arr[0].val_u64, 160);
                for (std::size_t idx = 0; idx < items.size(); ++idx) {
                    if (!items[idx].IsString())
                        continue;
                    auto id = LuaReader::ReadString(host, items[idx].val_u64, 64);
                    if (!id || id->empty())
                        continue;
                    if (wu_added_tbl && IsTrueBoolField(host, wu_added_tbl, id->c_str()))
                        continue; // already completed
                    if (wu_rev_tbl && !IsTrueBoolField(host, wu_rev_tbl, id->c_str()))
                        continue; // not yet revealed in game
                    auto wd_ent = LuaReader::GetField(host, wu_data_tbl, *id);
                    if (!wd_ent || !wd_ent->IsTable())
                        continue;

                    IncantRow row;
                    row.cat_idx = static_cast<int>(idx) + 1;
                    row.name = catalog_.NameOr(*id);
                    row.icon = "module:hades2:tex:GUI\\Screens\\CriticalItemShop\\Icon-Incantations";
                    if (auto iv = LuaReader::GetField(host, wd_ent->val_u64, "Icon");
                        iv && iv->IsString()) {
                        if (auto s = LuaReader::ReadString(host, iv->val_u64, 96); s && !s->empty())
                            row.icon = "module:hades2:tex:" + *s;
                    }
                    bool afford = true;
                    std::string cost_s;
                    if (auto ct = LuaReader::GetField(host, wd_ent->val_u64, "Cost");
                        ct && ct->IsTable()) {
                        LuaReader::ForEachHash(host, ct->val_u64,
                                               [&](std::string_view rname, const LuaReader::TValue& rv) {
                            if (!rv.IsNumber())
                                return;
                            const std::int64_t need = RoundI64(rv.AsNumber());
                            const std::int64_t have = res_owned(rname);
                            if (have < need)
                                afford = false;
                            if (!cost_s.empty())
                                cost_s += "  |  ";
                            cost_s += std::to_string(need) + " " + catalog_.NameOr(rname) +
                                      " (" + std::to_string(have) + "/" + std::to_string(need) + ")";
                        });
                    }
                    row.can_buy = afford;
                    row.status = afford ? Tr("Deblocable !", "Available!") : Tr("Ressources manquantes", "Missing reagents");
                    row.cost = cost_s.empty() ? Tr("Gratuit", "Free") : std::move(cost_s);
                    std::string desc = CleanSjsonText(catalog_.DescOr(*id));
                    if (desc.empty())
                        desc = Tr("Incantation du Chaudron de la Croisee des Chemins.",
                                  "Crossroads Cauldron Incantation.");
                    row.desc = TruncateUtf8(std::move(desc), 260);
                    incants.push_back(std::move(row));
                }
            }
        }
    }
    std::stable_sort(incants.begin(), incants.end(), [](const IncantRow& a, const IncantRow& b) {
        return a.can_buy && !b.can_buy;
    });
    for (int i = 0; i < 40; ++i)
        visible_incant_ids_[i] = 0;
    const int inc_emit = std::min<int>(40, static_cast<int>(incants.size()));
    if (inc_emit > 0 && incant_sel_ >= inc_emit)
        incant_sel_ = 0;
    if (host.publish_i64)
        host.publish_i64(host.userdata, "incant.count", static_cast<std::int64_t>(inc_emit));
    for (int i = 0; i < inc_emit; ++i) {
        visible_incant_ids_[i] = incants[i].cat_idx;
        PublishIndexedI64(host, "incant", i, "on", 1);
        PublishIndexedI64(host, "incant", i, "sel", (i == incant_sel_) ? 1 : 0);
        PublishIndexedI64(host, "incant", i, "can_buy", incants[i].can_buy ? 1 : 0);
        PublishIndexedText(host, "incant", i, "name", incants[i].name);
        PublishIndexedText(host, "incant", i, "status", incants[i].status);
        PublishIndexedText(host, "incant", i, "cost", incants[i].cost);
        PublishIndexedText(host, "incant", i, "icon", incants[i].icon);
    }
    if (inc_emit > 0 && incant_sel_ < inc_emit) {
        const auto& si = incants[static_cast<std::size_t>(incant_sel_)];
        if (host.publish_i64) {
            host.publish_i64(host.userdata, "incant.sel.on", 1);
            host.publish_i64(host.userdata, "incant.sel.can_buy", si.can_buy ? 1 : 0);
        }
        if (host.publish_text) {
            host.publish_text(host.userdata, "incant.sel.name", si.name.c_str());
            host.publish_text(host.userdata, "incant.sel.status", si.status.c_str());
            host.publish_text(host.userdata, "incant.sel.cost", si.cost.c_str());
            host.publish_text(host.userdata, "incant.sel.desc", si.desc.c_str());
            host.publish_text(host.userdata, "incant.sel.icon", si.icon.c_str());
        }
    } else if (host.publish_i64) {
        host.publish_i64(host.userdata, "incant.sel.on", 0);
        host.publish_i64(host.userdata, "incant.sel.can_buy", 0);
    }

    // -------------------------------------------------------------------------
    // 2. MARCHAND (COURTIER MISERABLE — 4 CATEGORIES : RESSOURCES, OFFRANDES, VENDRE, ECHANGES)
    // -------------------------------------------------------------------------
    const int bcat = std::clamp(broker_cat_, 0, 3);
    const bool flip_sides = (bcat == 2 || bcat == 3); // Vendre & Echanges
    if (host.publish_i64) {
        host.publish_i64(host.userdata, "broker.category", bcat);
        for (int c = 0; c < 4; ++c) {
            char ck[24];
            std::snprintf(ck, sizeof(ck), "broker.cat_%d", c);
            host.publish_i64(host.userdata, ck, (c == bcat) ? 1 : 0);
        }
    }
    if (host.publish_text) {
        host.publish_text(host.userdata, "broker.btn_label",
                          flip_sides ? Tr("Vendre / Echanger (Croisee)", "Recycle / Exchange (Hub)")
                                     : Tr("Acheter au Courtier (Croisee)", "Buy from Broker (Hub)"));
    }

    struct BrokerRow {
        int item_idx = 0; // 1-based index in MarketItems[bcat + 1]
        bool can_buy = false;
        std::string name;
        std::string cost;
        std::string icon;
    };
    std::vector<BrokerRow> broker_items;
    std::uint64_t mkt_list = 0;
    if (cached_current_run_) {
        if (auto mi = LuaReader::GetField(host, cached_current_run_, "MarketItems");
            mi && mi->IsTable()) {
            auto arr = LuaReader::ReadArray(host, mi->val_u64, 6);
            if (static_cast<std::size_t>(bcat) < arr.size() && arr[bcat].IsTable())
                mkt_list = arr[bcat].val_u64;
        }
    }
    if (!mkt_list && screen_data_tbl) {
        if (auto cats = LuaReader::GetPath(host, screen_data_tbl, {"MarketScreen", "ItemCategories"});
            cats && cats->IsTable()) {
            auto arr = LuaReader::ReadArray(host, cats->val_u64, 6);
            if (static_cast<std::size_t>(bcat) < arr.size() && arr[bcat].IsTable())
                mkt_list = arr[bcat].val_u64;
        }
    }
    if (mkt_list) {
        auto arr = LuaReader::ReadArray(host, mkt_list, 48);
        for (std::size_t idx = 0; idx < arr.size(); ++idx) {
            if (!arr[idx].IsTable())
                continue;
            const std::uint64_t it = arr[idx].val_u64;
            if (IsTrueBoolField(host, it, "SoldOut"))
                continue;
            auto bn = LuaReader::GetField(host, it, "BuyName");
            if (!bn || !bn->IsString())
                continue;
            auto buy_name = LuaReader::ReadString(host, bn->val_u64, 64);
            if (!buy_name || buy_name->empty())
                continue;
            std::int64_t buy_amt = 1;
            if (auto ba = LuaReader::GetField(host, it, "BuyAmount"); ba && ba->IsNumber())
                buy_amt = std::max<std::int64_t>(1, RoundI64(ba->AsNumber()));
            bool afford = true;
            std::string cost_s;
            std::string first_cost_id;
            std::int64_t first_cost_amt = 0;
            std::int64_t first_cost_have = 0;
            if (auto ct = LuaReader::GetField(host, it, "Cost"); ct && ct->IsTable()) {
                LuaReader::ForEachHash(host, ct->val_u64,
                                       [&](std::string_view rname, const LuaReader::TValue& rv) {
                    if (!rv.IsNumber())
                        return;
                    const std::int64_t need = RoundI64(rv.AsNumber());
                    const std::int64_t have = res_owned(rname);
                    if (first_cost_id.empty()) {
                        first_cost_id = std::string(rname);
                        first_cost_amt = need;
                        first_cost_have = have;
                    }
                    if (have < need)
                        afford = false;
                    if (!cost_s.empty())
                        cost_s += ", ";
                    cost_s += std::to_string(need) + " " + catalog_.NameOr(rname);
                });
            }
            if (flip_sides && !afford)
                continue; // only list items the player actually owns to sell/exchange
            BrokerRow br;
            br.item_idx = static_cast<int>(idx) + 1;
            br.can_buy = afford;
            if (flip_sides && !first_cost_id.empty()) {
                br.name = std::to_string(first_cost_amt) + "x " + catalog_.NameOr(first_cost_id) +
                          " (" + std::to_string(first_cost_have) + ")";
                br.cost = "-> +" + std::to_string(buy_amt) + " " + catalog_.NameOr(*buy_name);
                br.icon = res_icon(first_cost_id);
            } else {
                br.name = std::to_string(buy_amt) + "x " + catalog_.NameOr(*buy_name);
                br.cost = cost_s.empty() ? "-" : std::move(cost_s);
                br.icon = res_icon(*buy_name);
            }
            broker_items.push_back(std::move(br));
        }
    }
    for (int i = 0; i < 20; ++i)
        visible_broker_ids_[i] = 0;
    const int br_emit = std::min<int>(20, static_cast<int>(broker_items.size()));
    if (br_emit > 0 && broker_sel_ >= br_emit)
        broker_sel_ = 0;
    if (host.publish_i64)
        host.publish_i64(host.userdata, "broker.count", static_cast<std::int64_t>(br_emit));
    for (int i = 0; i < br_emit; ++i) {
        visible_broker_ids_[i] = broker_items[i].item_idx;
        PublishIndexedI64(host, "broker", i, "on", 1);
        PublishIndexedI64(host, "broker", i, "sel", (i == broker_sel_) ? 1 : 0);
        PublishIndexedI64(host, "broker", i, "can_buy", broker_items[i].can_buy ? 1 : 0);
        PublishIndexedText(host, "broker", i, "name", broker_items[i].name);
        PublishIndexedText(host, "broker", i, "cost", broker_items[i].cost);
        PublishIndexedText(host, "broker", i, "icon", broker_items[i].icon);
    }

    // -------------------------------------------------------------------------
    // 3. COMMANDES DE CHARON (MAILBOX / CharonPoints + GameState.MailboxStatus)
    // -------------------------------------------------------------------------
    const std::int64_t charon_pts = res_owned("CharonPoints");
    if (host.publish_i64)
        host.publish_i64(host.userdata, "mailbox.points", charon_pts);

    bool mb_active = false;
    bool mb_ready = false;
    std::string mb_act_name = Tr("Aucune commande en cours", "No active order");
    std::string mb_act_status = Tr("Commandez ci-dessous avec vos Cartes de Charon",
                                   "Order below using your Obol Points");
    std::string mb_act_icon = "module:hades2:tex:Items\\Resources\\Common\\CharonPoints";
    if (auto ms = LuaReader::GetField(host, cached_game_state_, "MailboxStatus");
        ms && ms->IsTable()) {
        LuaReader::ForEachHashValues(host, ms->val_u64, [&](const LuaReader::TValue& mv) {
            if (mb_active || !mv.IsTable())
                return;
            auto bn = LuaReader::GetField(host, mv.val_u64, "BuyName");
            if (!bn || !bn->IsString())
                return;
            auto buy_name = LuaReader::ReadString(host, bn->val_u64, 64);
            if (!buy_name || buy_name->empty())
                return;
            mb_active = true;
            std::int64_t amt = 1;
            if (auto ba = LuaReader::GetField(host, mv.val_u64, "BuyAmount"); ba && ba->IsNumber())
                amt = std::max<std::int64_t>(1, RoundI64(ba->AsNumber()));
            std::int64_t rem = 0;
            if (auto tr = LuaReader::GetField(host, mv.val_u64, "TimeRemaining");
                tr && tr->IsNumber()) {
                rem = RoundI64(tr->AsNumber());
            }
            mb_ready = (rem <= 0);
            mb_act_name = std::to_string(amt) + "x " + catalog_.NameOr(*buy_name);
            mb_act_icon = res_icon(*buy_name);
            if (mb_ready) {
                mb_act_status = Tr("Livraison prete a recuperer !", "Delivery ready to claim!");
            } else {
                mb_act_status = std::string(Tr("Arrivee dans ", "Arrives in ")) + std::to_string(rem) +
                                Tr(rem > 1 ? " combats" : " combat", rem > 1 ? " encounters" : " encounter");
            }
        });
    }
    if (host.publish_i64) {
        host.publish_i64(host.userdata, "mailbox.active_on", mb_active ? 1 : 0);
        host.publish_i64(host.userdata, "mailbox.active_ready", mb_ready ? 1 : 0);
    }
    if (host.publish_text) {
        host.publish_text(host.userdata, "mailbox.active_name", mb_act_name.c_str());
        host.publish_text(host.userdata, "mailbox.active_status", mb_act_status.c_str());
        host.publish_text(host.userdata, "mailbox.active_icon", mb_act_icon.c_str());
    }

    struct MailboxRow {
        int item_idx = 0;
        bool can_buy = false;
        std::string name;
        std::string cost;
        std::string time;
        std::string icon;
    };
    std::vector<MailboxRow> mb_items;
    if (screen_data_tbl) {
        if (auto cats = LuaReader::GetPath(host, screen_data_tbl, {"MailboxScreen", "ItemCategories"});
            cats && cats->IsTable()) {
            auto carr = LuaReader::ReadArray(host, cats->val_u64, 4);
            if (!carr.empty() && carr[0].IsTable()) {
                auto items = LuaReader::ReadArray(host, carr[0].val_u64, 12);
                for (std::size_t idx = 0; idx < items.size(); ++idx) {
                    if (!items[idx].IsTable())
                        continue;
                    const std::uint64_t it = items[idx].val_u64;
                    auto bn = LuaReader::GetField(host, it, "BuyName");
                    if (!bn || !bn->IsString())
                        continue;
                    auto buy_name = LuaReader::ReadString(host, bn->val_u64, 64);
                    if (!buy_name || buy_name->empty())
                        continue;
                    std::int64_t buy_amt = 1;
                    if (auto ba = LuaReader::GetField(host, it, "BuyAmount"); ba && ba->IsNumber())
                        buy_amt = std::max<std::int64_t>(1, RoundI64(ba->AsNumber()));
                    std::int64_t deliv = 20;
                    if (auto dt = LuaReader::GetField(host, it, "DeliveryTimeMin");
                        dt && dt->IsNumber()) {
                        deliv = std::max<std::int64_t>(1, RoundI64(dt->AsNumber()));
                    }
                    std::int64_t pts_cost = 1;
                    if (auto ct = LuaReader::GetField(host, it, "Cost"); ct && ct->IsTable()) {
                        if (auto cp = LuaReader::GetField(host, ct->val_u64, "CharonPoints");
                            cp && cp->IsNumber()) {
                            pts_cost = std::max<std::int64_t>(1, RoundI64(cp->AsNumber()));
                        }
                    }
                    MailboxRow mr;
                    mr.item_idx = static_cast<int>(idx) + 1;
                    mr.can_buy = (!mb_active && charon_pts >= pts_cost);
                    mr.name = std::to_string(buy_amt) + "x " + catalog_.NameOr(*buy_name);
                    mr.cost = std::to_string(pts_cost) +
                              Tr(pts_cost > 1 ? " Cartes" : " Carte", pts_cost > 1 ? " Cards" : " Card");
                    mr.time = std::to_string(deliv) +
                              Tr(deliv > 1 ? " combats" : " combat", deliv > 1 ? " encounters" : " encounter");
                    mr.icon = res_icon(*buy_name);
                    mb_items.push_back(std::move(mr));
                }
            }
        }
    }
    for (int i = 0; i < 10; ++i)
        visible_mailbox_ids_[i] = 0;
    const int mb_emit = std::min<int>(10, static_cast<int>(mb_items.size()));
    if (mb_emit > 0 && mailbox_sel_ >= mb_emit)
        mailbox_sel_ = 0;
    if (host.publish_i64)
        host.publish_i64(host.userdata, "mailbox.count", static_cast<std::int64_t>(mb_emit));
    for (int i = 0; i < mb_emit; ++i) {
        visible_mailbox_ids_[i] = mb_items[i].item_idx;
        PublishIndexedI64(host, "mailbox", i, "on", 1);
        PublishIndexedI64(host, "mailbox", i, "sel", (i == mailbox_sel_) ? 1 : 0);
        PublishIndexedI64(host, "mailbox", i, "can_buy", mb_items[i].can_buy ? 1 : 0);
        PublishIndexedText(host, "mailbox", i, "name", mb_items[i].name);
        PublishIndexedText(host, "mailbox", i, "cost", mb_items[i].cost);
        PublishIndexedText(host, "mailbox", i, "time", mb_items[i].time);
        PublishIndexedText(host, "mailbox", i, "icon", mb_items[i].icon);
    }
}

void Reader::SampleVowsPinsRecords(const EdenDsmodHostApi& host) {
    if (!cached_game_state_ || !cached_globals_)
        return;

    std::uint64_t res_tbl = 0;
    if (auto rv = LuaReader::GetField(host, cached_game_state_, "Resources"); rv && rv->IsTable())
        res_tbl = rv->val_u64;
    auto res_owned = [&](std::string_view rid) -> std::int64_t {
        if (!res_tbl)
            return 0;
        if (auto v = LuaReader::GetField(host, res_tbl, rid); v && v->IsNumber())
            return RoundI64(v->AsNumber());
        return 0;
    };

    // -------------------------------------------------------------------------
    // 1. EPINGLES (GameState.StoreItemPins)
    // -------------------------------------------------------------------------
    struct PinRow {
        bool ready = false;
        std::string name;
        std::string cost;
        std::string status;
        std::string icon;
    };
    std::vector<PinRow> pins;
    int pins_ready = 0;
    if (auto sp = LuaReader::GetField(host, cached_game_state_, "StoreItemPins");
        sp && sp->IsTable()) {
        for (const auto& pv : LuaReader::ReadArray(host, sp->val_u64, 24)) {
            if (!pv.IsTable())
                continue;
            auto nm = LuaReader::GetField(host, pv.val_u64, "Name");
            auto sn = LuaReader::GetField(host, pv.val_u64, "StoreName");
            if (!nm || !nm->IsString())
                continue;
            auto item_name = LuaReader::ReadString(host, nm->val_u64, 64);
            if (!item_name || item_name->empty())
                continue;
            std::string store_name = "WorldUpgradeData";
            if (sn && sn->IsString()) {
                if (auto s = LuaReader::ReadString(host, sn->val_u64, 48); s && !s->empty())
                    store_name = *s;
            }
            if (store_name == "TraitData")
                continue;

            std::uint64_t item_tbl = 0;
            if (auto st = LuaReader::GetField(host, cached_globals_, store_name);
                st && st->IsTable()) {
                if (auto it = LuaReader::GetField(host, st->val_u64, *item_name);
                    it && it->IsTable()) {
                    item_tbl = it->val_u64;
                }
            }
            PinRow pr;
            pr.name = catalog_.NameOr(*item_name);
            pr.icon = "module:hades2:tex:GUI\\Screens\\CriticalItemShop\\Icon-Incantations";
            if (item_tbl) {
                if (auto iv = LuaReader::GetField(host, item_tbl, "Icon"); iv && iv->IsString()) {
                    if (auto s = LuaReader::ReadString(host, iv->val_u64, 96); s && !s->empty())
                        pr.icon = "module:hades2:tex:" + *s;
                }
            }
            bool afford = true;
            std::string cost_s;
            std::uint64_t cost_tbl = 0;
            if (item_tbl) {
                if (auto ct = LuaReader::GetField(host, item_tbl, "Cost"); ct && ct->IsTable())
                    cost_tbl = ct->val_u64;
                else if (auto rc = LuaReader::GetField(host, item_tbl, "ResourceCost");
                         rc && rc->IsTable())
                    cost_tbl = rc->val_u64;
            }
            if (cost_tbl) {
                LuaReader::ForEachHash(host, cost_tbl,
                                       [&](std::string_view rname, const LuaReader::TValue& rv) {
                    if (!rv.IsNumber())
                        return;
                    const std::int64_t need = RoundI64(rv.AsNumber());
                    const std::int64_t have = res_owned(rname);
                    if (have < need)
                        afford = false;
                    if (!cost_s.empty())
                        cost_s += " | ";
                    cost_s += catalog_.NameOr(rname) + " " + std::to_string(have) + "/" +
                              std::to_string(need);
                });
            }
            pr.ready = afford;
            if (afford)
                ++pins_ready;
            pr.status = afford ? GetUiStrings(active_lang_).ready_short : Tr("En cours", "In progress");
            pr.cost = cost_s.empty() ? "-" : std::move(cost_s);
            pins.push_back(std::move(pr));
        }
    }
    const int pin_emit = std::min<int>(16, static_cast<int>(pins.size()));
    if (host.publish_i64) {
        host.publish_i64(host.userdata, "pins.count", static_cast<std::int64_t>(pin_emit));
        host.publish_i64(host.userdata, "pins.ready_count", static_cast<std::int64_t>(pins_ready));
    }
    if (host.publish_text) {
        char rbuf[48];
        if (pins_ready > 0)
            std::snprintf(rbuf, sizeof(rbuf),
                          Tr("%d epingle%s prete%s !", "%d pin%s ready!"),
                          pins_ready, (pins_ready > 1) ? "s" : "", (pins_ready > 1) ? "s" : "");
        else
            rbuf[0] = '\0';
        host.publish_text(host.userdata, "pins.ready_txt", rbuf);
    }
    for (int i = 0; i < pin_emit; ++i) {
        PublishIndexedI64(host, "pins", i, "on", 1);
        PublishIndexedI64(host, "pins", i, "ready", pins[i].ready ? 1 : 0);
        PublishIndexedText(host, "pins", i, "name", pins[i].name);
        PublishIndexedText(host, "pins", i, "cost", pins[i].cost);
        PublishIndexedText(host, "pins", i, "status", pins[i].status);
        PublishIndexedText(host, "pins", i, "icon", pins[i].icon);
    }

    // -------------------------------------------------------------------------
    // 2. SERMENT DES INVISIBLES (GameState.ShrineUpgrades)
    // -------------------------------------------------------------------------
    struct VowRow {
        std::string name;
        std::string rank;
        std::string desc;
        std::string icon;
        std::int64_t points = 0;
    };
    std::vector<VowRow> vows;
    std::int64_t total_fear = 0;
    std::uint64_t su_tbl = 0;
    if (auto su = LuaReader::GetField(host, cached_game_state_, "ShrineUpgrades");
        su && su->IsTable()) {
        su_tbl = su->val_u64;
    }
    std::uint64_t mud_tbl = 0;
    if (auto mud = LuaReader::GetField(host, cached_globals_, "MetaUpgradeData");
        mud && mud->IsTable()) {
        mud_tbl = mud->val_u64;
    }
    if (su_tbl) {
        std::vector<std::string> order;
        if (auto so = LuaReader::GetField(host, cached_globals_, "ShrineUpgradeOrder");
            so && so->IsTable()) {
            for (const auto& ov : LuaReader::ReadArray(host, so->val_u64, 24)) {
                if (ov.IsString()) {
                    if (auto s = LuaReader::ReadString(host, ov.val_u64, 64); s && !s->empty())
                        order.push_back(std::move(*s));
                }
            }
        }
        auto handle_vow = [&](const std::string& vid) {
            auto rv = LuaReader::GetField(host, su_tbl, vid);
            if (!rv || !rv->IsNumber())
                return;
            const std::int64_t rank = RoundI64(rv->AsNumber());
            if (rank <= 0)
                return;
            VowRow vr;
            vr.name = catalog_.NameOr(vid);
            vr.icon = "module:hades2:tex:GUI\\Icons\\ShrinePoint_HUD";
            std::int64_t pts = rank;
            std::int64_t max_r = rank;
            if (mud_tbl) {
                if (auto me = LuaReader::GetField(host, mud_tbl, vid); me && me->IsTable()) {
                    if (auto iv = LuaReader::GetField(host, me->val_u64, "Icon");
                        iv && iv->IsString()) {
                        if (auto s = LuaReader::ReadString(host, iv->val_u64, 96); s && !s->empty())
                            vr.icon = "module:hades2:tex:" + *s;
                    }
                    if (auto rks = LuaReader::GetField(host, me->val_u64, "Ranks");
                        rks && rks->IsTable()) {
                        auto rarr = LuaReader::ReadArray(host, rks->val_u64, 8);
                        max_r = static_cast<std::int64_t>(rarr.size());
                        pts = 0;
                        for (std::size_t k = 0; k < static_cast<std::size_t>(rank) && k < rarr.size(); ++k) {
                            if (rarr[k].IsTable()) {
                                if (auto pv = LuaReader::GetField(host, rarr[k].val_u64, "Points");
                                    pv && pv->IsNumber()) {
                                    pts += RoundI64(pv->AsNumber());
                                }
                            }
                        }
                    }
                }
            }
            total_fear += pts;
            vr.points = pts;
            vr.rank = std::string(GetUiStrings(active_lang_).rank_lbl) + " " + std::to_string(rank) +
                      " / " + std::to_string(std::max(rank, max_r)) +
                      "  (+" + std::to_string(pts) + Tr(" Terreur)", " Fear)");
            std::string desc = CleanSjsonText(catalog_.DescOr(vid));
            vr.desc = TruncateUtf8(
                desc.empty() ? Tr("Serment actif pour cette traversee.", "Vow active for this night.") : desc,
                130);
            vows.push_back(std::move(vr));
        };
        for (const auto& vid : order)
            handle_vow(vid);
    }
    const int vow_emit = std::min<int>(17, static_cast<int>(vows.size()));
    if (host.publish_i64) {
        host.publish_i64(host.userdata, "vows.count", static_cast<std::int64_t>(vow_emit));
        host.publish_i64(host.userdata, "vows.total_fear", total_fear);
    }
    for (int i = 0; i < vow_emit; ++i) {
        PublishIndexedI64(host, "vows", i, "on", 1);
        PublishIndexedText(host, "vows", i, "name", vows[i].name);
        PublishIndexedText(host, "vows", i, "rank", vows[i].rank);
        PublishIndexedText(host, "vows", i, "desc", vows[i].desc);
        PublishIndexedText(host, "vows", i, "icon", vows[i].icon);
    }

    // -------------------------------------------------------------------------
    // 3. HISTORIQUE DES NUITS & RECORDS PAR ARME (GameState.RunHistory)
    // -------------------------------------------------------------------------
    struct WeaponRec {
        const char* id;
        const char* icon;
        int clears = 0;
        double best_sec = 0.0;
        std::int64_t max_fear = 0;
    };
    WeaponRec wrecs[6]{
        {"WeaponStaffSwing", "module:hades2:tex:Portraits\\Codex\\CodexPortrait_WeaponStaff", 0, 0.0, 0},
        {"WeaponDagger",     "module:hades2:tex:Portraits\\Codex\\CodexPortrait_WeaponDagger", 0, 0.0, 0},
        {"WeaponTorch",      "module:hades2:tex:Portraits\\Codex\\CodexPortrait_WeaponTorch", 0, 0.0, 0},
        {"WeaponAxe",        "module:hades2:tex:Portraits\\Codex\\CodexPortrait_WeaponAxe", 0, 0.0, 0},
        {"WeaponLob",        "module:hades2:tex:Portraits\\Codex\\CodexPortrait_WeaponLob", 0, 0.0, 0},
        {"WeaponSuit",       "module:hades2:tex:Portraits\\Codex\\CodexPortrait_WeaponSuit", 0, 0.0, 0},
    };
    auto fmt_time = [](double sec) -> std::string {
        if (sec <= 0.5)
            return "--:--";
        const long long s = static_cast<long long>(std::llround(sec));
        char tb[24];
        std::snprintf(tb, sizeof(tb), "%lld:%02lld", s / 60, s % 60);
        return tb;
    };
    struct HistRow {
        bool cleared = false;
        std::string weapon;
        std::string weapon_icon;
        std::string result;
        std::string time;
        std::string fear;
    };
    std::vector<HistRow> recent;
    int total_runs = 0, total_clears = 0;
    double global_best = 0.0;
    std::int64_t global_fear = 0;

    if (auto rh = LuaReader::GetField(host, cached_game_state_, "RunHistory");
        rh && rh->IsTable()) {
        auto arr = LuaReader::ReadArray(host, rh->val_u64, 128);
        total_runs = static_cast<int>(arr.size());
        for (int idx = static_cast<int>(arr.size()) - 1; idx >= 0; --idx) {
            if (!arr[idx].IsTable())
                continue;
            const std::uint64_t rt = arr[idx].val_u64;
            const bool cleared = IsTrueBoolField(host, rt, "Cleared");
            double gtime = 0.0;
            if (auto gt = LuaReader::GetField(host, rt, "GameplayTime"); gt && gt->IsNumber())
                gtime = gt->AsNumber();
            std::int64_t fear = 0;
            if (auto sp = LuaReader::GetField(host, rt, "ShrinePointsCache"); sp && sp->IsNumber())
                fear = RoundI64(sp->AsNumber());
            int widx = -1;
            if (auto wc = LuaReader::GetField(host, rt, "WeaponsCache"); wc && wc->IsTable()) {
                for (int w = 0; w < 6; ++w) {
                    if (IsTrueBoolField(host, wc->val_u64, wrecs[w].id)) {
                        widx = w;
                        break;
                    }
                }
            }
            if (cleared) {
                ++total_clears;
                if (gtime > 0.5 && (global_best <= 0.5 || gtime < global_best))
                    global_best = gtime;
                if (fear > global_fear)
                    global_fear = fear;
                if (widx >= 0) {
                    ++wrecs[widx].clears;
                    if (gtime > 0.5 && (wrecs[widx].best_sec <= 0.5 || gtime < wrecs[widx].best_sec))
                        wrecs[widx].best_sec = gtime;
                    if (fear > wrecs[widx].max_fear)
                        wrecs[widx].max_fear = fear;
                }
            }
            if (recent.size() < 12) {
                HistRow hr;
                hr.cleared = cleared;
                hr.weapon = (widx >= 0) ? catalog_.NameOr(wrecs[widx].id) : std::string(GetUiStrings(active_lang_).weapon_lbl);
                hr.weapon_icon = (widx >= 0) ? wrecs[widx].icon
                                             : "module:hades2:tex:GUI\\Screens\\Codex\\Icon-Weapons";
                hr.result = cleared ? (std::string(Tr("Victoire #", "Clear #")) + std::to_string(idx + 1))
                                    : (std::string(Tr("Nuit #", "Night #")) + std::to_string(idx + 1));
                hr.time = fmt_time(gtime);
                hr.fear = std::string(Tr("Terreur ", "Fear ")) + std::to_string(fear);
                recent.push_back(std::move(hr));
            }
        }
    }
    if (host.publish_i64) {
        host.publish_i64(host.userdata, "rec.total_runs", total_runs);
        host.publish_i64(host.userdata, "rec.total_clears", total_clears);
        host.publish_i64(host.userdata, "rec.max_fear", global_fear);
        host.publish_i64(host.userdata, "rec.runs.count", static_cast<std::int64_t>(recent.size()));
    }
    if (host.publish_text) {
        host.publish_text(host.userdata, "rec.best_time", fmt_time(global_best).c_str());
    }
    for (int w = 0; w < 6; ++w) {
        PublishIndexedI64(host, "rec.w", w, "on", 1);
        PublishIndexedI64(host, "rec.w", w, "clears", wrecs[w].clears);
        PublishIndexedText(host, "rec.w", w, "name", catalog_.NameOr(wrecs[w].id));
        PublishIndexedText(host, "rec.w", w, "icon", wrecs[w].icon);
        char sbuf[64];
        std::snprintf(sbuf, sizeof(sbuf),
                      Tr("%d vic. | %s | T.%lld", "%d cl. | %s | F.%lld"),
                      wrecs[w].clears, fmt_time(wrecs[w].best_sec).c_str(),
                      static_cast<long long>(wrecs[w].max_fear));
        PublishIndexedText(host, "rec.w", w, "stats", sbuf);
    }
    for (std::size_t i = 0; i < recent.size(); ++i) {
        const int ii = static_cast<int>(i);
        PublishIndexedI64(host, "rec.runs", ii, "on", 1);
        PublishIndexedI64(host, "rec.runs", ii, "cleared", recent[i].cleared ? 1 : 0);
        PublishIndexedText(host, "rec.runs", ii, "weapon", recent[i].weapon);
        PublishIndexedText(host, "rec.runs", ii, "icon", recent[i].weapon_icon);
        PublishIndexedText(host, "rec.runs", ii, "result", recent[i].result);
        PublishIndexedText(host, "rec.runs", ii, "time", recent[i].time);
        PublishIndexedText(host, "rec.runs", ii, "fear", recent[i].fear);
    }
}

void Reader::SampleBridge(const EdenDsmodHostApi& host) {
    bool ready = false;
    bool in_hub = false;
    std::uint64_t mb_tbl = 0;
    if (cached_globals_ && host.write_memory) {
        if (auto mb = LuaReader::GetField(host, cached_globals_, "DSModMailbox");
            mb && mb->IsTable() && mb->val_u64) {
            mb_tbl = mb->val_u64;
            ready = true;
            if (auto hub = LuaReader::GetField(host, cached_globals_, "CurrentHubRoom");
                hub && hub->IsTable() && hub->val_u64) {
                in_hub = true;
            }
        }
    }

    if (ready && mb_tbl) {
        double cur_ack = 0.0;
        if (auto av = LuaReader::GetField(host, mb_tbl, "ack"); av && av->IsNumber())
            cur_ack = av->AsNumber();
        if (auto sv = LuaReader::GetField(host, mb_tbl, "status"); sv && sv->IsNumber()) {
            const int st = static_cast<int>(RoundI64(sv->AsNumber()));
            if (cur_ack != last_bridge_ack_ && st != 0) {
                last_bridge_ack_ = cur_ack;
                last_bridge_status_ = st;
            }
        }

        if (pending_bridge_cmd_ != 0) {
            const double next_seq = cur_ack + 1.0;
            bool ok = true;
            ok = ok && LuaReader::WriteNumberField(host, mb_tbl, "cmd",
                                                   static_cast<double>(pending_bridge_cmd_));
            ok = ok && LuaReader::WriteNumberField(host, mb_tbl, "arg1",
                                                   static_cast<double>(pending_bridge_arg1_));
            ok = ok && LuaReader::WriteNumberField(host, mb_tbl, "arg2",
                                                   static_cast<double>(pending_bridge_arg2_));
            ok = ok && LuaReader::WriteNumberField(host, mb_tbl, "status", 0.0);
            ok = ok && LuaReader::WriteNumberField(host, mb_tbl, "seq", next_seq);
            if (host.log) {
                char buf[128];
                std::snprintf(buf, sizeof(buf),
                              "Hades2 DSMod Bridge: cmd=%d a1=%d a2=%d seq=%.0f ok=%d",
                              pending_bridge_cmd_, pending_bridge_arg1_, pending_bridge_arg2_,
                              next_seq, ok ? 1 : 0);
                host.log(host.userdata, EDEN_DSMOD_LOG_INFO, buf);
            }
            pending_bridge_cmd_ = 0;
            pending_bridge_arg1_ = 0;
            pending_bridge_arg2_ = 0;
            force_resample_ = true;
        }
    } else {
        pending_bridge_cmd_ = 0;
    }

    const char* status_txt = "";
    if (ready) {
        if (last_bridge_status_ == 1)
            status_txt = Tr("Action appliquee !", "Action applied!");
        else if (last_bridge_status_ == 2)
            status_txt = Tr("Rien a recolter / libre", "Nothing ready / free");
        else if (last_bridge_status_ == 3)
            status_txt = Tr("Reserve a la Croisee", "Crossroads only");
        else if (last_bridge_status_ == 4)
            status_txt = Tr("Element verrouille", "Item locked");
        else if (last_bridge_status_ == 5)
            status_txt = Tr("Activation automatique", "Automatic effect");
        else if (last_bridge_status_ == 6)
            status_txt = Tr("Emprise insuffisante", "Not enough Grasp");
        else if (last_bridge_status_ == 7)
            status_txt = Tr("Ressources insuffisantes", "Not enough reagents");
        else if (last_bridge_status_ == 8)
            status_txt = Tr("Livraison deja en cours", "Delivery already in progress");
    }

    if (host.publish_i64) {
        host.publish_i64(host.userdata, "bridge.ready", ready ? 1 : 0);
        host.publish_i64(host.userdata, "bridge.in_hub", in_hub ? 1 : 0);
    }
    if (host.publish_text) {
        host.publish_text(host.userdata, "bridge.status", status_txt);
    }
}

} // namespace Hades2
