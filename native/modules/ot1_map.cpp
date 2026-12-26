// SPDX-License-Identifier: GPL-3.0-or-later
#include "ot1_map.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>

namespace ot1 {

void SpotFacts::Add(const Area& a) {
    if (!a.known) return;
    known = true;
    danger = std::max(danger, a.danger), chests += a.Chests(false), opened += a.Chests(true);
    for (const Store& s : a.stores) stores.emplace_back(s.trade, s.name);
}

bool Atlas::Load(const GameFiles& files, const Data& data, std::string& err) {
    sites_.clear();
    Table table;
    std::vector<PackageObject> objects;
    if (!files.ReadTable("Level/Database/WorldMapTable", table)) { err = "Level/Database/WorldMapTable: not readable"; return false; }
    if (!files.ReadObjects("UI/MainMenu/BP/WorldMap", {"WorldMapIcon_C", "OverlaySlot"}, objects)) { err = "UI/MainMenu/BP/WorldMap: not readable"; return false; }
    // An icon is named after its row and points to the slot that places it. (The package has every icon twice, in the same place.)
    std::unordered_map<int, const Value*> slots;
    std::unordered_map<std::string, const Value*> at;
    for (const PackageObject& o : objects) if (o.cls == "OverlaySlot") slots.emplace(o.index, &o.fields);
    for (const PackageObject& o : objects) {
        const auto slot = o.cls == "WorldMapIcon_C" ? slots.find(o.fields["Slot"].Int()) : slots.end();
        if (slot != slots.end()) at.emplace(o.name, &(*slot->second)["Padding"]);
    }
    for (const auto& [name, row] : table) {
        const auto place = at.find(name);
        if (place == at.end()) continue;
        Site s;
        s.row = name, s.name = data.Text(row["MapName"].s), s.region = data.Text(row["RegionName"].s);
        s.x = int(std::lround((*place->second)["Left"].Real())) - kLandX0, s.y = kLandY1 - int(std::lround((*place->second)["Top"].Real()));
        const int type = row["IconType"].Int(), look = row["ResourceType"].Int();
        s.kind = type == 0 ? PlaceKind::Town : type == 1 ? PlaceKind::Field : PlaceKind::Dungeon;
        if (type == 2) {
            char label[32];
            std::snprintf(label, sizeof label, "map_icon_dungeon_%02d", std::clamp(look, 0, 6) + 1);
            s.icon = label;
        } else {
            s.icon = type == 0 && look == 0 ? "map_icon_town_01" : "map_icon_field_01";
        }
        for (const Value& level : row["RefLevelName"].list)
            if (const int id = level.Named() ? std::atoi(level.s.c_str()) : 0; id > 0) s.levels.push_back(id);
        const Value &from = row["DestinationStart"], &to = row["DestinationFinish"];
        for (size_t i = 0; i < from.list.size(); ++i) {
            const std::pair<int, int> flags{from.at(i).Int(), to.at(i).Int()};
            if (flags.first > 0 && std::find(s.goal.begin(), s.goal.end(), flags) == s.goal.end()) s.goal.push_back(flags);
        }
        s.town = row["TownDBID"].Int(-1);
        if (s.name.empty() || s.x < 0 || s.y < 0 || s.x > kLandSpanX || s.y > kLandSpanY) continue;
        sites_.push_back(std::move(s));
    }
    if (sites_.empty()) err = "the world map has no places";
    return !sites_.empty();
}

int Atlas::SiteOf(int level) const {
    for (size_t i = 0; i < sites_.size(); ++i)
        if (std::find(sites_[i].levels.begin(), sites_[i].levels.end(), level) != sites_[i].levels.end()) return int(i);
    return -1;
}

std::vector<Spot> Atlas::At(int level, const Journal& j, const Story& story) const {
    std::vector<Spot> spots;
    const int here = level > 0 ? SiteOf(level) : -1;
    for (size_t i = 0; i < sites_.size(); ++i) {
        const Site& site = sites_[i];
        Spot s;
        s.site = int(i), s.here = int(i) == here;
        s.visited = s.here || std::any_of(site.levels.begin(), site.levels.end(), [&](int l) { return j.Visited(l); });
        s.goal = std::any_of(site.goal.begin(), site.goal.end(), [&](const auto& g) { return j.Flag(g.first) && !j.Flag(g.second); });
        if (!s.visited && !s.goal) continue;
        for (const Tale& t : story.tales)
            if (site.town >= 0 && t.town_id == site.town) s.starts.push_back({t.character, t.chapter, t.advised, t.joined});
        for (const SideStory& x : story.sides)
            if (!x.done && x.spot == site.row) s.sides.push_back(x.title);
        spots.push_back(std::move(s));
    }
    const auto rank = [&](const Spot& s) {
        const PlaceKind kind = sites_[size_t(s.site)].kind;
        return s.here ? 4 : s.goal ? 3 : kind == PlaceKind::Town ? 2 : kind == PlaceKind::Dungeon ? 1 : 0;
    };
    std::stable_sort(spots.begin(), spots.end(), [&](const Spot& a, const Spot& b) { return rank(a) < rank(b); });
    return spots;
}

} // namespace ot1
