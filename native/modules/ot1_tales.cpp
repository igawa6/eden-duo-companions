// SPDX-License-Identifier: GPL-3.0-or-later
#include "ot1_tales.h"

#include <algorithm>
#include <cmath>
#include <cstdlib>

namespace ot1 {

namespace {
// A journal text without its style marks.
std::string Plain(const std::string& s) {
    std::string o;
    for (size_t i = 0; i < s.size(); ++i) {
        const size_t end = s[i] == '<' ? s.find('>', i) : std::string::npos;
        if (end != std::string::npos) i = end;
        else if (s[i] == '\\' && i + 1 < s.size() && s[i + 1] == 'n') o += '\n', ++i;
        else if (s[i] != '\r') o += s[i];
    }
    return o;
}
} // namespace

int Tale::Reached() const {
    for (int i = kChapters; i > 0; --i) if (!steps[i - 1].empty()) return i;
    return 0;
}
int Story::Done() const {
    return int(std::count_if(sides.begin(), sides.end(), [](const SideStory& s) { return s.done; }));
}
uint64_t Story::Hash() const {
    uint64_t h = 1469598103934665603ull;
    const auto mix = [&](int64_t v) { for (int i = 0; i < 8; ++i) h = (h ^ uint8_t(v >> (8 * i))) * 1099511628211ull; };
    const auto text = [&](const std::string& s) { mix(int64_t(s.size())); for (char ch : s) h = (h ^ uint8_t(ch)) * 1099511628211ull; };
    mix(known), mix(int64_t(tales.size()));
    for (const Tale& t : tales) {
        mix(t.character), mix(t.joined), mix(t.percent), mix(t.chapter), mix(t.under_way), mix(t.advised), text(t.town), text(t.purpose);
        for (const auto& chapter : t.steps) {
            mix(int64_t(chapter.size()));
            for (const TaleStep& s : chapter) text(s.title);
        }
    }
    mix(int64_t(sides.size()));
    for (const SideStory& s : sides) text(s.title), mix(s.done), text(s.result);
    return h;
}

bool Tales::Load(const GameFiles& files, const Data& data, std::string& err) {
    const auto read = [&](const char* path, Table& t) {
        if (files.ReadTable(path, t)) return true;
        err = std::string(path) + ": not readable";
        return false;
    };
    Table steps, step_list, sides, side_list, map, towns;
    if (!read("Mission/Database/Main_MissionRecord", steps) || !read("Mission/Database/Main_MissionRecordList", step_list) ||
        !read("Mission/Database/Sub_MissionRecord", sides) || !read("Mission/Database/Sub_MissionRecordList", side_list) ||
        !read("Level/Database/WorldMapTable", map) || !read("Level/Database/TownTable", towns)) return false;
    using Rows = std::unordered_map<std::string, const Value*>;
    const auto index = [](const Table& t) {
        Rows r;
        for (const auto& [name, row] : t) r.emplace(name, &row);
        return r;
    };
    const Rows step = index(steps), side = index(sides), icon = index(map);
    const auto place = [&](const Value& row, const char* field) -> std::string {
        const auto it = icon.find(row["WorldMapIcon"].s);
        return it == icon.end() ? "" : data.Text((*it->second)[field].s);
    };
    for (const auto& [who, row] : step_list) {
        const int id = std::atoi(who.c_str());
        if (id < 1 || id > 8) continue;
        steps_[id].clear();
        for (const Value& label : row["LabelArray"].list) {
            const auto it = step.find(label.s);
            if (it == step.end()) continue;
            const Value& v = *it->second;
            Step s{v["ProcessType"].Int(), v["ViewEventFlag"].Int(), v["ProgressValue"].Int(), v["AddAchive"].Real(), v["IsMissionList"].Int() != 0, {}};
            if (s.chapter < 1 || s.chapter > kChapters) continue;
            if (s.listed) s.text = {Plain(data.Text(v["TitleTextLabel"].s)), Plain(data.Text(v["DetailTextLabel"].s)), place(v, "MapName")};
            steps_[id].push_back(std::move(s));
        }
    }
    sides_.assign(8, {});
    for (const auto& [region, row] : side_list) {
        const int r = std::atoi(region.c_str());
        if (r < 0 || r >= int(sides_.size())) continue;
        for (const Value& label : row["LabelArray"].list) {
            Side& s = sides_[size_t(r)].emplace_back();  // (its place in the list is its place in the save)
            const auto it = side.find(label.s);
            if (it == side.end()) continue;
            const Value& v = *it->second;
            s.number = v["MissionIndex"].Int();
            s.story.title = Plain(data.Text(v["TitleTextLabel"].s)), s.story.detail = Plain(data.Text(v["DetailTextLabel"].s));
            s.story.client = Plain(data.Text(v["NPCName"].s)), s.story.place = place(v, "MapName"), s.story.region = place(v, "RegionName"), s.story.spot = v["WorldMapIcon"].s;
            for (const Value& result : v["ClearTextLabel"].list) s.results.push_back(Plain(data.Text(result.s)));
            s.story.money = v["RewardMoney"].Int();
            const Value& reward = v["RewardParam"];
            for (size_t i = 0; i + 1 < reward.list.size(); i += 2) {
                const auto item = data.item_rows.find(reward.at(i).s);
                const int count = std::atoi(reward.at(i + 1).s.c_str());
                if (item != data.item_rows.end() && count > 0) s.story.items.emplace_back(item->second, count);
            }
        }
    }
    for (const auto& [name, row] : towns)
        for (const char* event : {"MainEvent1", "MainEvent2"}) {
            const std::string e = event;
            const int who = row[(e + "CharacterID").c_str()].Int(), chapter = row[(e + "Capter").c_str()].Int();
            if (who < 1 || who > 8 || chapter < 1 || chapter > kChapters) continue;
            Next& n = next_[who][chapter];
            n = {data.Text(row["TownName"].s), std::atoi(name.c_str()), {}};
            const Value& list = row[(e + "Recommendation").c_str()];
            for (size_t i = 0; i + 1 < list.list.size(); i += 2)
                if (list.at(i + 1).Int() > 0) n.advised.emplace_back(list.at(i).Int(), list.at(i + 1).Int());
        }
    return true;
}

Story Tales::At(const GameState& s, const Journal& j, const std::pair<int, std::string>& playing) const {
    Story story;
    if (j.events.empty()) return story;
    story.known = true;
    const auto add = [&](int who, const Member* m) {
        Tale t;
        t.character = who, t.joined = m != nullptr;
        const int progress = m ? m->story : 0;
        double gauge = 0;
        if (progress > 0)
            for (const Step& step : steps_[who]) {
                if ((step.flag >= 0 && !j.Event(step.flag)) || step.progress > progress) continue;
                gauge += step.gauge;
                if (step.listed) t.steps[step.chapter - 1].push_back(step.text);
            }
        t.percent = std::clamp(int(std::lround(gauge)), 0, 100);
        // The journal counts a chapter's steps up to its thousand: 1000 is the end of the first, 1010 the start of the second.
        t.chapter = std::clamp(progress / 1000 + 1, 1, kChapters + 1), t.under_way = progress % 1000 != 0 && t.chapter <= kChapters;
        if (m && playing.first == who) t.purpose = playing.second;
        if (t.chapter <= kChapters && !t.under_way) {
            const Next& n = next_[who][t.chapter];
            t.town = n.town, t.town_id = n.id;
            for (const auto& [from, level] : n.advised) if (from <= j.progress) t.advised = level;
        }
        story.tales.push_back(std::move(t));
    };
    bool here[9]{};
    for (const Member* m : s.Roster())
        if (m->character >= 1 && m->character <= 8 && !here[m->character]) here[m->character] = true, add(m->character, m);
    for (int who = 1; who <= 8; ++who) if (!here[who]) add(who, nullptr);

    struct Found { size_t age; SideStory story; };
    std::vector<Found> found;
    for (size_t r = 0; r < sides_.size() && r < j.sides.size(); ++r)
        for (size_t i = 0; i < sides_[r].size() && i < j.sides[r].size(); ++i) {
            const auto [state, ending] = j.sides[r][i];
            const Side& side = sides_[r][i];
            if (state <= 0 || side.story.title.empty()) continue;
            Found f{size_t(std::find(j.order.begin(), j.order.end(), side.number) - j.order.begin()), side.story};
            f.story.done = state >= 2;
            if (!f.story.done) f.story.money = 0, f.story.items.clear();
            else if (!side.results.empty()) {
                f.story.result = side.results[size_t(std::clamp(ending - 1, 0, int(side.results.size()) - 1))];
                if (f.story.result.empty()) f.story.result = side.results.front();
            }
            found.push_back(std::move(f));
        }
    std::stable_sort(found.begin(), found.end(), [](const Found& a, const Found& b) { return a.story.done != b.story.done ? !a.story.done : a.age < b.age; });
    for (Found& f : found) story.sides.push_back(std::move(f.story));
    return story;
}

} // namespace ot1
