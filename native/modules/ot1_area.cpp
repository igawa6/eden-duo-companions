// SPDX-License-Identifier: GPL-3.0-or-later
#include "ot1_area.h"

#include <algorithm>
#include <cmath>
#include <cstdlib>

namespace ot1 {

const char* const kActLabels[int(Act::Count)] = {"eFC_NAME_PURCHASE", "eFC_NAME_STEAL", "eFC_NAME_BATTLE", "eFC_NAME_MONSTER",
                                                 "eFC_NAME_BLESSING", "eFC_NAME_LURE", "eFC_NAME_EXAMINATION", "eFC_NAME_SEARCH"};
const char* const kActIcons[int(Act::Count)] = {"field_command_icon_04", "field_command_icon_06", "field_command_icon_03", "field_command_icon_05",
                                                "field_command_icon_08", "field_command_icon_02", "field_command_icon_07", "field_command_icon_01"};

namespace {
constexpr Act kActOf[9] = {Act::Count, Act::Challenge, Act::Purchase, Act::Scrutinize, Act::Allure, Act::Provoke, Act::Steal, Act::Guide, Act::Inquire};

int Constant(const Value& v) {
    const size_t at = v.s.rfind("NewEnumerator");
    return at == std::string::npos ? v.Int(-1) : std::atoi(v.s.c_str() + at + 13);
}
std::string Lower(std::string s) {
    for (char& ch : s) if (ch >= 'A' && ch <= 'Z') ch = char(ch + 32);
    return s;
}
using Rows = std::unordered_map<std::string, const Value*>;
Rows Index(const Table& t) {
    Rows r;
    for (const auto& [name, row] : t) r.emplace(name, &row);
    return r;
}
const Value* RowOf(const Rows& r, const Value& name) {
    if (!name.Named()) return nullptr;
    const auto it = r.find(name.s);
    return it == r.end() ? nullptr : it->second;
}
} // namespace

bool Person::Possible() const {
    return std::any_of(actions.begin(), actions.end(), [](const PathAction& a) { return a.Possible(); });
}
void Area::HideUnopened() {
    std::erase_if(boxes, [](const Box& b) { return !b.opened && b.kind != Box::Hidden; });
    all = false;
}
const Box* Area::BoxOf(int number) const {
    const auto it = std::find_if(boxes.begin(), boxes.end(), [&](const Box& b) { return b.number == number; });
    return it == boxes.end() ? nullptr : &*it;
}
// The game's camera looks along +X: up on the screen is +X, right is +Y (its own radar says so). A tile is 100 units.
Way WayTo(const Standing& me, const Box& to) {
    Way w;
    if (!me.known) return w;
    constexpr float tile = 100, storey = 150;
    w.right = (to.y - me.y) / tile, w.down = (me.x - to.x) / tile;
    const float far = std::hypot(w.right, w.down), up = to.z - me.z;
    w.steps = int(std::lround(far));
    if (w.steps > 50) w.steps = (w.steps + 2) / 5 * 5;
    w.height = up > storey ? 1 : up < -storey ? -1 : 0;
    const float angle = std::atan2(w.right, -w.down);  // from straight up, clockwise
    w.turn = (int(std::lround(angle * kTurns / 6.2831853f)) + kTurns) % kTurns;
    return w;
}
int Area::Chests(bool only_opened) const {
    return int(std::count_if(boxes.begin(), boxes.end(), [&](const Box& b) { return b.kind != Box::Hidden && (!only_opened || b.opened); }));
}
uint64_t Area::Hash() const {
    uint64_t h = 1469598103934665603ull;
    const auto mix = [&](int64_t v) { for (int i = 0; i < 8; ++i) h = (h ^ uint8_t(v >> (8 * i))) * 1099511628211ull; };
    const auto text = [&](const std::string& s) { mix(int64_t(s.size())); for (char ch : s) h = (h ^ uint8_t(ch)) * 1099511628211ull; };
    mix(known), text(objective), mix(danger), mix(standing), mix(all);
    mix(int64_t(boxes.size()));
    for (const Box& b : boxes) mix(b.kind), mix(b.item), mix(b.count), mix(b.opened), mix(b.indoors), mix(b.number);
    mix(int64_t(stores.size()));
    for (const Store& s : stores) {
        text(s.name), mix(int64_t(s.trade)), mix(int64_t(s.goods.size()));
        for (const auto& [item, price] : s.goods) mix(item), mix(price);
    }
    mix(int64_t(people.size()));
    for (const Person& p : people) {
        text(p.name), mix(p.indoors), mix(p.down), mix(int64_t(p.actions.size())), mix(int64_t(p.carries.size()));
        for (const PathAction& a : p.actions) mix(a.character), mix(int64_t(a.act)), mix(a.result), mix(a.need), mix(a.low), mix(a.high);
        for (const Carried& c : p.carries) mix(c.item), mix(c.price), mix(c.chance), mix(c.buy), mix(c.steal);
    }
    return h;
}
std::vector<AreaRow> RowsOf(const Area& a) {
    std::vector<AreaRow> rows;
    if (a.known) rows.push_back({AreaRow::Boxes, 0});
    for (int i = 0; i < int(a.stores.size()); ++i) rows.push_back({AreaRow::Store, i});
    for (int i = 0; i < int(a.people.size()); ++i) rows.push_back({AreaRow::Person, i});
    return rows;
}

bool Areas::Load(const GameFiles& files, const Data& data, std::string& err) {
    const auto read = [&](const char* path, Table& t) {
        if (files.ReadTable(path, t)) return true;
        err = std::string(path) + ": not readable";
        return false;
    };
    Table list, info, trade, lead, fight, hear, objects, shop_list, goods, shops, levels, t;
    if (!read("Character/Database/PlacementInfoList", list) || !read("Character/Database/PlacementInfoData", info) ||
        !read("Character/Database/NPCPurchaseData", trade) || !read("Character/Database/NPCLeadData", lead) ||
        !read("Character/Database/NPCBattleData", fight) || !read("Character/Database/NPCHearData", hear) ||
        !read("Object/Database/ObjectData", objects) || !read("Shop/Database/ShopList", shop_list) ||
        !read("Shop/Database/PurchaseItemTable", goods) || !read("Shop/Database/ShopInfo", shops) || !read("Level/Database/LevelTable", levels)) return false;
    const Rows infos = Index(info), trades = Index(trade), leads = Index(lead), fights = Index(fight), hears = Index(hear), object = Index(objects),
               lists = Index(shop_list), good = Index(goods);
    const auto item_of = [&](const Value& v) {
        const auto it = v.Named() ? data.item_rows.find(v.s) : data.item_rows.end();
        return it == data.item_rows.end() ? -1 : it->second;
    };
    // The places of a list matter: the save counts what was taken by them. An entry without an item stays, to be skipped later.
    const auto goods_of = [&](const std::string& row, bool store) {
        std::vector<Goods> out;
        const auto it = lists.find(row);
        if (it == lists.end()) return out;
        for (const Value& label : (*it->second)["LabelList"].list) {
            Goods g{-1, 0, 0, -1, 0, false, false};
            if (const Value* v = RowOf(good, label)) {
                g.item = item_of((*v)["ItemLabel"]);
                const Item* item = data.ItemOf(g.item);
                g.price = store ? (item ? item->costs : 0) : (*v)["FCPrice"].Int();
                g.need_flag = (*v)["PossibleFlag"].Int(), g.need_item = item_of((*v)["PossibleItemLabel"]), g.steal_level = (*v)["ProperSteal"].Int();
                const int how = (*v)["ObtainFlag"].Int();
                g.buy = how & 1, g.steal = how & 2;
            }
            out.push_back(g);
        }
        return out;
    };
    const auto store_of = [&](const std::string& row, const Value& v) {
        Shop shop;
        const int kind = Constant(v["ShopType"]);
        shop.trade = kind >= 0 && kind < int(Trade::Count) ? Trade(kind) : Trade::General;
        shop.name = data.Text("eSHOP_NAME_TEMP_0" + std::to_string(int(shop.trade)));
        shop.goods = goods_of(row, true);
        return shop;
    };
    std::unordered_map<std::string, const Value*> peddlers;
    std::vector<std::pair<std::string, const std::pair<std::string, Value>*>> town_shops;  // "t_<map>" -> row
    for (const auto& row : shops) {
        const size_t at = row.first.find("_SHOP_");
        if (at == std::string::npos) peddlers.emplace(row.first, &row.second);
        else town_shops.emplace_back(Lower("T_" + row.first.substr(0, at)), &row);
    }

    for (const auto& [level, row] : list) {
        Map& map = maps_[Lower(level)];
        int number = 0;
        for (const Value& label : row["LabelList"].list) {
            const Value* v = RowOf(infos, label);
            if (!v) continue;
            const Value& p = *v;
            const int kind = p["PlacementType"].Int(), scenario = p["MainScenarioType"].Int(), start = p["SpawnStartFlag"].Int(), end = p["SpawnEndFlag"].Int();
            if (kind == 2) {
                Thing thing{++number, scenario, start, end, {}};
                const Value* o = RowOf(object, p["ActionID"]);
                const int type = o ? (*o)["ObjectType"].Int() : 0;
                if (type < 1 || type > 4) continue;
                thing.box.kind = type == 3 ? Box::Locked : type == 4 ? Box::Hidden : Box::Chest;
                thing.box.indoors = p["HouseInFlag"].Int() != 0, thing.box.number = number;
                thing.box.x = float(p["SpawnPosX"].Real()), thing.box.y = float(p["SpawnPosY"].Real()), thing.box.z = float(p["SpawnPosZ"].Real());
                thing.box.item = (*o)["IsMoney"].Int() ? -1 : item_of((*o)["HaveItemLabel"]);
                thing.box.count = (*o)["HaveItemCnt"].Int();
                map.things.push_back(thing);
                continue;
            }
            if (kind != 1) continue;
            if (const auto it = peddlers.find(label.s); it != peddlers.end()) {
                Shop shop = store_of(label.s, *it->second);
                if (const std::string& name = data.Text((*it->second)["ShopName"].s); !name.empty()) shop.name = name;
                shop.scenario = scenario, shop.start = start, shop.end = end;
                map.shops.push_back(std::move(shop));
            }
            if (p["Permission_FCmd"].Int() != 0) continue;
            Folk f;
            f.id = p["NPC_UnqIndex"].Int(), f.scenario = scenario, f.start = start, f.end = end;
            f.name = data.Text(p["TextLabel"].s);
            f.indoors = p["HouseInFlag"].Int() != 0, f.trusting = p["IgnoreConnection_Flag"].Int() != 0;
            const auto offer = [&](const Rows& rows, const char* id, const char* level_name, const char* base, const char* lock) {
                Offer o;
                const Value* r = RowOf(rows, p[id]);
                if (!r) return o;
                const int how = (*r)["CommandEnable"].Int();
                o.sure = how & 1, o.chance = how & 2, o.there = how != 0;
                if (level_name) o.level = (*r)[level_name].Int();
                if (base) o.base = (*r)[base].Real();
                if (lock) o.lock = (*r)[lock].Int();
                return o;
            };
            f.trade = offer(trades, "FCmd_Purchase_ID", nullptr, nullptr, nullptr);
            f.lead = offer(leads, "FCmd_Lure_ID", "LeadNeedLevel", "LureBaseProbability", nullptr);
            f.fight = offer(fights, "FCmd_Battle_ID", "BattleNeedLevel", nullptr, nullptr);
            f.hear = offer(hears, "FCmd_Search_ID", "HearNeedLevel", "SearchBaseProbability", "SearchLockLevel");
            if (f.trade.there)
                if (const Value* r = RowOf(trades, p["FCmd_Purchase_ID"])) f.carries = goods_of((*r)["ShopID"].s, false);
            if (f.trade.there || f.lead.there || f.fight.there || f.hear.there) map.people.push_back(std::move(f));
        }
    }
    if (!read("Battle/Database/EncountVolumeData", t)) return false;
    std::unordered_map<std::string, Zone> zones;
    for (const auto& [name, row] : t) {
        Zone z;
        z.start = row["StartFlag"].Int(), z.end = row["EndFlag"].Int();
        for (const Value& e : row["EncounterList"].list)
            if (e["EncounterName"].Named()) z.danger.emplace_back(e["ProgressBorder"].Int(), e["DangerLevel"].Int());
        zones.emplace(name, std::move(z));
    }
    for (const auto& [id, row] : levels) {
        const std::string name = Lower(row["LevelName"].s);
        Map& map = maps_[name];
        map.town = row["TownLabel"].Int();
        map.zones.clear();
        for (const Value& v : row["EncountVolumeNameList"].list)
            if (const auto it = v.Named() ? zones.find(v.s) : zones.end(); it != zones.end()) map.zones.push_back(it->second);
        const bool fixed = std::any_of(map.shops.begin(), map.shops.end(), [](const Shop& s) { return s.scenario == 0 && s.start == -1; });
        for (const auto& [town, shop] : town_shops) {
            if (fixed || name.rfind(town, 0) != 0 || (name.size() > town.size() && name[town.size()] != '_')) continue;
            Shop s = store_of(shop->first, shop->second);
            if (s.trade < Trade::Inn && s.goods.empty()) continue;
            s.start = -1;  // always there
            map.shops.push_back(std::move(s));
        }
    }
    if (!read("Mission/Database/NextPurposeData", t)) return false;
    {
        Table order;
        const Rows rows = Index(t);
        if (!read("Mission/Database/NextPurposeDataList", order)) return false;
        for (const auto& [who, row] : order)
            for (const Value& label : row["LabelList"].list)
                if (const Value* v = RowOf(rows, label)) hints_[std::atoi(who.c_str())].push_back({(*v)["ShowStartFlag"].Int(), (*v)["ShowEndFlag"].Int(), data.Text((*v)["TextLabel"].s)});
    }
    if (!read("Character/Database/PlayableCharacterDB", t)) return false;
    for (const auto& [name, row] : t) playing_[row["ID"].Int(-1)] = row["MainMissionPlayingFlag"].Int();
    if (!read("Level/Database/TownTable", t)) return false;
    for (const auto& [name, row] : t) {
        Town town;
        for (size_t i = 0; i < 6; ++i) town.item[i] = item_of(row["FieldCommandItemLabel"].at(i)), town.bonus[i] = row["FieldCommandItemValue"].at(i).Int();
        towns_[row["ID"].Int()] = town;
    }
    if (!read("GameParam/GameParamDefineTable", t)) return false;
    const Rows params = Index(t);
    const auto param = [&](const char* row, const char* field) {
        const auto it = params.find(row);
        return it == params.end() ? 0. : std::atof((*it->second)[field].s.c_str());
    };
    static constexpr const char* kOver[] = {"Init", "Max", "Min"};   // from the largest difference
    static constexpr const char* kUnder[] = {"Min", "Max", "Init"};
    for (int i = 0; i < 3; ++i) {
        steal_.over[i] = param("STEAL_PROBABILITY_OVER", kOver[i]), steal_.over_by[i] = int(param("STEAL_PROBABILITY_LEVEL_OVER", kOver[i]));
        steal_.under[i] = param("STEAL_PROBABILITY_LESS_THAN", kUnder[i]), steal_.under_by[i] = int(param("STEAL_PROBABILITY_LEVEL_LESS_THAN", kUnder[i]));
    }
    steal_.even = param("STEAL_PROBABILITY_LESS_THAN", "Param");
    return true;
}

std::vector<int> Areas::PeopleOf(const std::string& level_name) const {
    std::vector<int> ids;
    if (const auto it = maps_.find(Lower(level_name)); it != maps_.end())
        for (const Folk& f : it->second.people) ids.push_back(f.id);
    std::sort(ids.begin(), ids.end());
    ids.erase(std::unique(ids.begin(), ids.end()), ids.end());
    return ids;
}

bool Areas::Here(const World& w, int id, int scenario, int start, int end) const {
    if (start == -1) return true;
    if (id > 0 && (id == w.following[0] || id == w.following[1])) return false;
    if (!w.Between(start, end)) return false;
    if (scenario == 0) return true;
    if (scenario > 0) {
        const auto it = playing_.find(scenario);
        return it != playing_.end() && w.Flag(it->second);
    }
    return std::none_of(playing_.begin(), playing_.end(), [&](const auto& p) { return w.Flag(p.second); });
}

int Areas::StealChance(int by) const {
    for (int i = 0; i < 3 && by > 0; ++i)
        if (by >= steal_.over_by[i]) return int(steal_.over[i]);
    for (int i = 0; i < 3 && by < 0; ++i)
        if (by <= steal_.under_by[i]) return int(steal_.under[i]);
    return int(steal_.even);
}

std::pair<int, std::string> Areas::Purpose(const World& w) const {
    for (const auto& [who, flag] : playing_) {
        if (!w.Flag(flag)) continue;
        if (const auto it = hints_.find(who); it != hints_.end())
            for (const Hint& h : it->second)
                if (w.Between(h.start, h.end)) return {who, h.text};
        return {who, ""};
    }
    return {0, ""};
}

Area Areas::At(const Data& data, const GameState& s, const World& w) const {
    Area a;
    const auto found = maps_.find(Lower(s.level_name));
    if (w.flags.empty() || w.level != s.level) return a;
    a.known = true;
    a.objective = Purpose(w).second;
    if (found == maps_.end()) return a;
    const Map& map = found->second;
    const auto owned = [&](int item) { return std::any_of(s.bag.begin(), s.bag.end(), [&](const auto& b) { return b.first == item; }); };
    const auto offered = [&](const Goods& g) { return g.item >= 0 && (!g.need_flag || w.Flag(g.need_flag)) && (g.need_item < 0 || owned(g.need_item)); };
    // LevelFunction.CalcEncounterLevel: the last zone that is on, then its last row the story has come to
    for (auto z = map.zones.rbegin(); z != map.zones.rend(); ++z) {
        if (!w.Between(z->start, z->end)) continue;
        for (auto d = z->danger.rbegin(); d != z->danger.rend(); ++d)
            if (d->first <= w.progress) { a.danger = d->second; break; }
        break;
    }
    if (map.town > 0 && size_t(map.town) < w.standing.size()) a.standing = std::max(0, w.standing[size_t(map.town)]);
    for (const Thing& t : map.things) {
        if (!Here(w, 0, t.scenario, t.start, t.end)) continue;
        Box b = t.box;
        b.opened = size_t(t.number) < w.boxes.size() && w.boxes[size_t(t.number)] != 0;
        if (b.kind == Box::Hidden && !t.start) continue;  // (nobody has told the party)
        a.boxes.push_back(b);
    }
    for (const Shop& shop : map.shops) {
        if (!Here(w, 0, shop.scenario, shop.start, shop.end)) continue;
        Store store{shop.name, shop.trade, {}};
        for (const Goods& g : shop.goods)
            if (offered(g)) store.goods.emplace_back(g.item, g.price);
        a.stores.push_back(std::move(store));
    }
    const auto town = towns_.find(map.town);
    for (const Folk& f : map.people) {
        if (!Here(w, f.id, f.scenario, f.start, f.end)) continue;
        Person p;
        p.name = f.name, p.indoors = f.indoors;
        const auto state = w.people.find(f.id);
        const PersonState* known = state == w.people.end() ? nullptr : &state->second;
        p.down = known && known->down;
        const bool refused = a.standing == 0 && !f.trusting;
        std::vector<int> steal_level;  // of what is left
        for (size_t i = 0; i < f.carries.size(); ++i) {
            const Goods& g = f.carries[i];
            if (!offered(g) || (known && i < known->taken.size() && known->taken[i])) continue;
            p.carries.push_back({g.item, g.price, -1, g.buy && f.trade.sure, g.steal && f.trade.chance});
            steal_level.push_back(g.steal_level);
        }
        for (int index : s.party) {
            const Member* m = s.Find(index);
            if (!m || m->character < 1 || m->character > 8) continue;
            PathAction act;
            act.character = m->character, act.act = kActOf[m->character];
            int level = m->level;
            // What the party knows about the town (an item in the bag) helps with the first six.
            if (const int i = int(act.act); i < 6 && i != int(Act::Provoke) && town != towns_.end() && town->second.item[i] >= 0 && owned(town->second.item[i])) level += town->second.bonus[i];
            level = std::clamp(level, 1, std::max(1, int(data.grow.size())));
            const auto grow = data.grow.find(level);
            const auto percent = [&](double rate, double base) { return int(std::min(100., rate * base)); };
            const auto by_level = [&](const Offer& o, int need) {
                act.need = need, act.result = level >= need ? PathAction::Sure : PathAction::Level;
                return o.sure;
            };
            bool there = false;
            switch (act.act) {
            case Act::Purchase:
                there = f.trade.sure;
                act.result = std::any_of(p.carries.begin(), p.carries.end(), [](const Carried& c) { return c.buy; }) ? PathAction::Sure : PathAction::Nothing;
                break;
            case Act::Steal:
                there = f.trade.chance, act.result = PathAction::Nothing;
                for (size_t i = 0; i < p.carries.size(); ++i) {
                    Carried& c = p.carries[i];
                    if (!c.steal) continue;
                    c.chance = StealChance(level - steal_level[i]);
                    act.low = act.result == PathAction::Nothing ? c.chance : std::min(act.low, c.chance), act.high = std::max(act.high, c.chance);
                    act.result = PathAction::Chance;
                }
                break;
            case Act::Challenge: there = by_level(f.fight, f.fight.level); break;
            case Act::Provoke: there = f.fight.sure; break;
            case Act::Guide: there = by_level(f.lead, f.lead.level); break;
            case Act::Allure:
                there = f.lead.chance, act.result = PathAction::Chance;
                act.low = act.high = grow == data.grow.end() ? 0 : percent(grow->second.lure, f.lead.base);
                break;
            case Act::Inquire:
                there = by_level(f.hear, f.hear.level);
                if (known && known->heard) act.result = PathAction::Known;
                break;
            case Act::Scrutinize:
                there = f.hear.chance, act.result = f.hear.lock <= level ? PathAction::Chance : PathAction::Level, act.need = f.hear.lock;
                act.low = act.high = grow == data.grow.end() || act.result == PathAction::Level ? 0 : percent(grow->second.search, f.hear.base);
                if (known && known->heard) act.result = PathAction::Known;
                break;
            default: break;
            }
            if (!there) continue;
            if (p.down) act.result = PathAction::Down;
            else if (refused && act.Possible()) act.result = PathAction::Refused;
            p.actions.push_back(act);
        }
        a.people.push_back(std::move(p));
    }
    // whoever a traveler can do something with first, else in the game's order
    std::stable_partition(a.people.begin(), a.people.end(), [](const Person& p) { return p.Possible(); });
    return a;
}

} // namespace ot1
