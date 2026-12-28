// SPDX-License-Identifier: GPL-3.0-or-later
#include "ot1_data.h"

#include <algorithm>
#include <cstdlib>

namespace ot1 {

const char* const kRegionFiles[8] = {"Snow", "Plain", "Sea", "Mountain", "Desert", "River", "Cliff", "Forest"};

namespace {
Stats ReadStats(const Value& v) {
    Stats s{};
    for (size_t i = 0; i < kStats; ++i) s[i] = v[kStatNames[i]].Int();
    return s;
}
// "EFOO::NewEnumerator12" -> 12. Only for the enums whose constants are in their original order.
int Constant(const Value& v) {
    const size_t at = v.s.rfind("NewEnumerator");
    return at == std::string::npos ? v.Int(-1) : std::atoi(v.s.c_str() + at + 13);
}
std::string Lines(std::string s) {  // the tables hold a line break as two characters
    for (size_t at; (at = s.find("\\n")) != std::string::npos;) s.replace(at, 2, "\n");
    return s;
}
bool SameName(const std::string& a, const std::string& b) { return !NoCase()(a, b) && !NoCase()(b, a); }
// The game draws its money as a picture, which stands in the texts as a character the font does not have.
void SpellMoney(std::string& s) {
    static const std::string sign = "\xE2\x91\xB3", aside = " (" + sign + ")";
    for (size_t at; (at = s.find(aside)) != std::string::npos;) s.erase(at, aside.size());
    for (size_t at; (at = s.find(sign)) != std::string::npos;) s.replace(at, sign.size(), "leaves");
}
int Trailing(const std::string& s) {
    size_t i = s.size();
    while (i > 0 && s[i - 1] >= '0' && s[i - 1] <= '9') --i;
    return i < s.size() ? std::atoi(s.c_str() + i) : 0;
}
template <class M> auto Lookup(const M& m, int id) -> decltype(&m.begin()->second) {
    auto it = m.find(id);
    return it == m.end() ? nullptr : &it->second;
}
// The support skills that raise an attribute for good (LibCharacter.GetSelectSupportAbilityCorrectionParam): the skill's effect in
// AbilityData, the stat it raises and the parameter that holds the amount.
constexpr struct { int effect; int stat; const char* param; } kSupports[] = {
    {30, 0, "SUPPORT_PARAM_ALCHEMIST_003"},       // HP
    {17, 1, "SUPPORT_PARAM_PRIEST_003"},          // SP
    {10, 4, "SUPPORT_PARAM_FENCER_003"},          // physical attack
    {33, 5, "SUPPORT_PARAM_WEAPON_MASTER_002"},   // physical defence
    {25, 6, "SUPPORT_PARAM_PROFESSOR_003"},       // elemental attack
    {14, 10, "SUPPORT_PARAM_HUNTER_003"},         // critical
    {6, 11, "SUPPORT_PARAM_THIEF_003"},           // speed
};
constexpr int kSwapEffect = 47, kAttack = 4, kElemental = 6;
// ItemDB's categories by the number in their constant, which is not their value.
Pocket PocketFor(int constant) {
    switch (constant) {
    case 0: return Pocket::Items;
    case 1: case 9: return Pocket::Materials;
    case 4: return Pocket::Valuables;
    case 7: return Pocket::Gear;
    case 8: return Pocket::Information;
    default: return Pocket::None;
    }
}
int SlotOf(int constant) {
    static constexpr int kSlot[] = {0, 1, 2, 3, -1, 4, 5, 6, 7, 8, 7, 8, 7, 8, 9};
    return constant >= 0 && constant < int(std::size(kSlot)) ? kSlot[constant] : -1;
}
const char* GearIcon(int constant) {
    switch (constant) {
    case 0: return "eqp_part_icon_sword";
    case 1: return "eqp_part_icon_lance";
    case 2: return "eqp_part_icon_dagger";
    case 3: return "eqp_part_icon_axe";
    case 5: return "eqp_part_icon_bow";
    case 6: return "eqp_part_icon_rod";
    case 7: return "eqp_part_icon_shield";
    case 8: case 10: case 12: return "eqp_part_icon_head";
    case 9: case 11: case 13: return "eqp_part_icon_body";
    default: return "eqp_part_icon_acce";
    }
}
} // namespace

const std::string& Data::Text(const std::string& label) const {
    static const std::string none;
    auto it = texts_.find(label);
    return it == texts_.end() ? none : it->second;
}
const Place* Data::PlaceOf(int level) const { return Lookup(places, level); }
const Place* Data::PlaceAt(int level, const std::string& level_name) const {
    if (const Place* p = PlaceOf(level); p && SameName(p->level_name, level_name)) return p;
    if (level_name.empty() || level_name == "None") return nullptr;
    for (const auto& [id, p] : places)
        if (SameName(p.level_name, level_name)) return &p;
    return nullptr;
}
const Character* Data::CharacterOf(int id) const { return Lookup(characters, id); }
const Job* Data::JobOf(int id) const { return Lookup(jobs, id); }
const Item* Data::ItemOf(int id) const { return Lookup(items, id); }
const Enemy* Data::EnemyOf(int id) const { return Lookup(enemies, id); }

bool Data::Load(const GameFiles& files, const std::string& language, std::string& err) {
    Table t;
    auto read = [&](const char* path) {
        if (files.ReadTable(path, t)) return true;
        err = std::string(path) + ": not readable";
        return false;
    };
    if (!files.ReadTexts("GameText/Database/GameText" + language, texts_)) { err = "texts not readable"; return false; }
    for (auto& [label, text] : texts_) SpellMoney(text);

    if (!read("Level/Database/AreaInfoTable")) return false;
    std::map<std::string, std::string> regions;
    for (auto& [name, row] : t) regions[name] = Text(row["AreaNameID"].s);
    static const char* const kAreas[8] = {"SNOW", "PLAIN", "SEA", "MOUNTAIN", "DESERT", "RIVER", "CLIFF", "FOREST"};
    if (!read("Level/Database/LevelTable")) return false;
    for (auto& [name, row] : t) {
        Place p;
        p.area = row["AreaID"].Int(-1);
        if (p.area >= 0 && p.area < 8) p.region = regions[kAreas[p.area]];
        else p.area = -1;
        const int kind = row["LevelKind"].Int(-1);
        p.kind = kind == 0 ? PlaceKind::Town : kind == 1 ? PlaceKind::Field : kind == 2 ? PlaceKind::Dungeon : PlaceKind::Other;
        p.level_name = row["LevelName"].s;
        places[std::atoi(name.c_str())] = std::move(p);
    }
    if (!read("Level/Database/WorldMapTable")) return false;
    for (auto& [name, row] : t)
        for (const Value& level : row["RefLevelName"].list)
            if (level.Named())
                if (auto it = places.find(std::atoi(level.s.c_str())); it != places.end() && it->second.name.empty()) it->second.name = Text(row["MapName"].s);

    if (!read("UI/Database/UIResourceDB")) return false;
    for (auto& [name, row] : t)
        if (const std::string& path = row["ResList"].at(0).s; path.starts_with("/Game/UI/")) icons.emplace(name, path.substr(9, path.find('.') - 9));

    // A skill of a job names a set; the set has a row for each boost, and says which one the menus describe.
    struct SetInfo { std::string row; int icon; };
    std::unordered_map<std::string, SetInfo> sets;
    if (!read("Ability/Database/AbilitySetData")) return false;
    for (auto& [name, row] : t) {
        static constexpr const char* kLevels[] = {"NoBoost", "BoostLv1", "BoostLv2", "BoostLv3"};
        sets[name] = {row[kLevels[std::clamp(row["MenuInfoLv"].Int(), 0, 3)]].s, Constant(row["MenuIconType"])};
    }
    if (!read("Character/Database/JobData")) return false;
    std::unordered_map<std::string, std::pair<int, size_t>> skill_rows;  // ability row -> job, place
    for (auto& [name, row] : t) {
        Job job;
        const int id = row["JobID"].Int(-1);
        job.name = Text(row["DisplayName"].s), job.rate = ReadStats(row["ParameterRevision"]), job.icon = Trailing(row["MenuJobIcon"].s);
        for (const Value& v : row["JPCost"].list) job.price.push_back(v.Int());
        for (size_t i = 0; i < job.weapons.size(); ++i) job.weapons[i] = row["ProperEquipment"].at(i).Int() != 0;
        for (const Value& v : row["JobCommandAbility"].list) {
            Skill skill;
            skill.last = v["GetParam"].Int() == 2;
            if (const auto it = sets.find(v["AbilityName"].s); it != sets.end()) skill.icon = it->second.icon, skill_rows[it->second.row] = {id, job.skills.size()};
            job.skills.push_back(std::move(skill));
        }
        jobs[id] = std::move(job);
    }
    if (!read("Character/Database/PlayableCharacterDB")) return false;
    for (auto& [name, row] : t) characters[row["ID"].Int(-1)] = {Text(row["DisplayName"].s), ReadStats(row["ParameterRevision"]), Constant(row["FirstJob"]), row["SymbolLabel"].s};
    if (!read("Character/Database/CharacterGrowData")) return false;
    for (auto& [name, row] : t) grow[std::atoi(name.c_str())] = {row["NextExp"].Int(), row["TotalExp"].Int(), ReadStats(row["Parameter"]),
                                                                    row["FCParameter"]["LureRate"].Real(), row["FCParameter"]["SearchRate"].Real()};
    std::map<std::string, uint8_t> effects;
    if (!read("Ability/Database/AilmentData")) return false;
    for (auto& [name, row] : t) {
        const int type = Constant(row["AilmentType"]);
        effects[name] = type == 4 ? kHealsHp : type == 5 ? kHealsSp : type == 21 ? kRevives : 0;
    }
    if (!read("Item/Database/ItemDB")) return false;
    for (auto& [name, row] : t) {
        Item item;
        item.name = Text(row["ItemNameID"].s), item.detail = Lines(Text(row["DetailTextID"].s)), item.bonus = ReadStats(row["EquipmentRevision"]);
        item.pocket = PocketFor(Constant(row["ItemCategory"]));
        item.icon = item.pocket == Pocket::Gear ? GearIcon(Constant(row["EquipmentCategory"])) : row["IconLabel"].s;
        item.sort = row["SortCategory"].Int(), item.sells = row["SellPrice"].Int(), item.costs = row["BuyPrice"].Int();
        // (the others of the menu's items are the nuts, which change a traveler for good: they are left to the game's menu)
        if (const int target = Constant(row["TargetType"]); item.pocket == Pocket::Items && Constant(row["UseType"]) == 1 && (target == 1 || target == 2)) {
            for (const Value& v : row["Ailment"].list)
                if (const auto it = effects.find(v["AilmentName"].s); it != effects.end()) item.heals |= it->second;
            item.everyone = target == 2;
        }
        if (item.pocket == Pocket::Gear) item.slot = SlotOf(Constant(row["EquipmentCategory"]));
        item.row = name;
        item_rows[name] = row["ItemID"].Int(-1);
        items[row["ItemID"].Int(-1)] = std::move(item);
    }

    if (files.ReadTable("GameParam/GameParamDefineTable", t))
        for (const auto& [name, row] : t)
            if (name.starts_with("FIRST_EQUIPMENTID_"))
                if (const auto it = item_rows.find(row["Param"].s); it != item_rows.end()) items[it->second].nothing = true;

    // The live actor also carries its name label, so a missing portrait table need not block Journey.
    if (files.ReadTable("Character/Database/EnemyDB", t)) {
        for (const auto& [name, row] : t) {
            const auto& path = row["ActionOrderTexture"].s;
            Enemy enemy;
            enemy.name = Text(row["DisplayNameID"].s);
            if (path.starts_with("/Game/")) enemy.texture = path.substr(6, path.find('.') - 6);
            enemies.emplace(row["EnemyID"].Int(), std::move(enemy));
        }
    }

    if (!read("GameParam/BattleParamDefineTable")) return false;
    std::map<std::string, int> params;
    for (auto& [name, row] : t) params[name] = std::atoi(row["Param"].s.c_str());
    if (!read("Ability/Database/AbilityData")) return false;
    for (auto& [name, row] : t) {
        const auto& label = Text(row["DisplayName"].s);
        if (!label.empty()) ability_names.emplace(name, label);
        const auto& detail = Text(row["Detail"].s);
        if (!detail.empty()) ability_details.emplace(name, Lines(detail));
        if (Constant(row["CostType"]) == 1) ability_costs.emplace(name, row["CostValue"].Int());
        if (const auto it = skill_rows.find(name); it != skill_rows.end()) {
            Skill& skill = jobs[it->second.first].skills[it->second.second];
            skill.name = label, skill.detail = Lines(detail);
            if (Constant(row["CostType"]) == 1) skill.cost = row["CostValue"].Int();
        }
        const int id = row["AbilityID"].Int(-1);
        if (Constant(row["AbilityUseType"]) != 3) continue;  // not a support skill
        ability_rows.emplace(id, name);
        const int effect = Constant(row["SupportAilment"]);
        if (effect == kSwapEffect) swap_skill = id;
        for (const auto& s : kSupports)
            if (effect == s.effect) support_bonus[id] = {s.stat, params[s.param]};
    }
    return true;
}

int Data::Maximum(const Member& m, int stat) const {
    const Grow* g = Lookup(grow, m.level);
    const Character* c = CharacterOf(m.character);
    if (!g || !c || stat < 0 || stat >= kStats) return 0;
    const size_t s = size_t(stat);
    const bool swap = swap_skill >= 0 && std::find(m.supports.begin(), m.supports.end(), swap_skill) != m.supports.end();
    const size_t from = !swap ? s : stat == kAttack ? size_t(kElemental) : stat == kElemental ? size_t(kAttack) : s;
    int v = (g->base[from] + m.raised[from]) * c->rate[from] / 100;
    if (const Job* j = JobOf(m.second_job)) v = v * j->rate[s] / 100;
    for (int id : m.supports)
        if (auto it = support_bonus.find(id); it != support_bonus.end() && it->second.first == stat) v += it->second.second;
    for (size_t slot = 6; slot < kSlots; ++slot)  // shield, head, body, the two accessories
        if (const Item* i = ItemOf(m.gear[slot])) v += i->bonus[s];
    return v;
}

bool Data::Helps(const Item& item, const Member& m) const {
    if (m.hp <= 0) return item.heals & kRevives;
    if (item.heals & kRevives) return false;
    return ((item.heals & kHealsHp) && m.hp < Maximum(m, 0)) || ((item.heals & kHealsSp) && m.sp < Maximum(m, 1));
}

int Job::NextPrice(uint16_t learned) const {
    size_t n = 0;
    for (size_t i = 0; i < skills.size(); ++i) n += learned >> i & 1;
    return n < skills.size() && n < price.size() ? price[n] : 0;
}

const std::string& Data::Icon(const std::string& label) const {
    static const std::string none;
    const auto it = icons.find(label);
    return it == icons.end() ? none : it->second;
}

std::vector<int> Data::SlotsOf(const Member& m) const {
    std::vector<int> slots;
    const Character* c = CharacterOf(m.character);
    const Job *first = JobOf(m.first_job >= 0 ? m.first_job : c ? c->job : -1), *second = JobOf(m.second_job);
    for (size_t i = 0; i < kSlots; ++i)
        if (i >= 6 || Worn(m, int(i)) || (first && first->weapons[i]) || (second && second->weapons[i])) slots.push_back(int(i));
    return slots;
}

const Item* Data::Worn(const Member& m, int slot) const {
    const Item* i = slot >= 0 && slot < kSlots ? ItemOf(m.gear[size_t(slot)]) : nullptr;
    return i && !i->nothing ? i : nullptr;
}

bool Data::CanWear(const Member& m, int slot) const {
    if (slot < 0 || slot >= kSlots) return false;
    const Character* c = CharacterOf(m.character);
    const Job *first = JobOf(m.first_job >= 0 ? m.first_job : c ? c->job : -1), *second = JobOf(m.second_job);
    return slot >= 6 || (first && first->weapons[size_t(slot)]) || (second && second->weapons[size_t(slot)]);
}

std::vector<Piece> Data::PiecesFor(const GameState& s, const Member& m, int slot) const {
    std::vector<Piece> all;
    if (slot < 0 || slot >= kSlots) return all;
    const auto roster = s.Roster();
    for (const auto& [id, count] : PocketOf(s, Pocket::Gear)) {
        const Item& item = *ItemOf(id);
        if (item.nothing || item.slot != std::min(slot, 9)) continue;
        Piece p{id, count, m.gear[size_t(slot)] == id, 0};
        for (const Member* who : roster)
            for (int worn : who->gear)
                if (worn == id) p.free -= 1, p.by = p.by && p.by != m.character ? p.by : who->character;
        p.free = std::max(0, p.free);
        all.push_back(p);
    }
    return all;
}

std::vector<std::pair<int, int>> Data::PocketOf(const GameState& s, Pocket pocket) const {
    std::vector<std::pair<int, int>> list;
    for (const auto& entry : s.bag)
        if (const Item* i = ItemOf(entry.first); i && i->pocket == pocket) list.push_back(entry);
    std::stable_sort(list.begin(), list.end(), [&](const auto& a, const auto& b) {
        const auto place = [&](int id) {  // things that are only there to be sold go last
            const int sort = ItemOf(id)->sort;
            return sort ? sort : 1000;
        };
        const int x = place(a.first), y = place(b.first);
        return x != y ? x < y : a.first < b.first;
    });
    return list;
}

int Data::ToNextLevel(const Member& m, float& part) const {
    const Grow *g = Lookup(grow, m.level), *n = Lookup(grow, m.level + 1);
    part = 1;
    if (!g || !n || n->total <= g->total) return 0;
    const int left = std::max(0, n->total - m.exp);
    part = std::clamp(1.f - float(left) / float(n->total - g->total), 0.f, 1.f);
    return left;
}

} // namespace ot1
