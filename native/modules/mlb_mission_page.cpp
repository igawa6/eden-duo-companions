// SPDX-FileCopyrightText: Copyright 2026 Fab
// SPDX-License-Identifier: GPL-3.0-or-later
#include "mlb_mission_page.h"

#include <algorithm>
#include <cmath>
#include <map>
#include <utility>

#include "mlb_field_art.h"
#include "mlb_mission_art.h"

namespace MlbMissionPage {
namespace {

// the manifest's list (tools/gen_manifest.py MISSION_*): the page from PageTop to PageBottom, two columns of rows Pitch
// apart (a sixth row's "new" mark stays under the page's foot), the first row's picture at the page's top (its pill RowTop
// lower), a margin under the last; the slider's track
constexpr int Cols = 2, PageTop = 109, PageBottom = 677, Pitch = 114, Gap = Pitch - static_cast<int>(MlbMissionArt::RowH), Margin = 2, TrackH = 540,
              MinThumb = 48;
// ESubQuestState: accepted, cleared, closed
constexpr std::uint8_t Accepted = 2, Cleared = 4, Closed = 9;
// the game's status icons (UiTX_Icon cells): not started, under way, waiting to report; red while expiring
constexpr int NotStarted = 188, NotStartedSoon = 189, UnderWay = 161, UnderWaySoon = 186, Report = 162, ReportSoon = 187;

void Int(const EdenDsmodHostApi& host, const std::string& name, std::int64_t v) {
    host.publish_i64(host.userdata, name.c_str(), v);
}
void Text(const EdenDsmodHostApi& host, const std::string& name, const std::string& v) {
    host.publish_text(host.userdata, name.c_str(), v.c_str());
}

} // namespace

void Page::Open() {
    std::scoped_lock lock{mutex};
    tab = 0, shown_tab = -1, picked.clear(), offset = 0;
}

bool Page::Tab(int k) {
    std::scoped_lock lock{mutex};
    if (k < 0 || k > 2)
        return false;
    if (k != tab)
        tab = k, picked.clear(), offset = 0;
    return true;
}

bool Page::Row(int row) {
    std::scoped_lock lock{mutex};
    if (row < 0 || static_cast<std::size_t>(row) >= shown.size() || row >= Slots)
        return false;
    const Shown& s = shown[static_cast<std::size_t>(row)];
    picked = s.category, pushed[row] = tick;
    // a new quest is seen once picked, as the game's own list marks it when its cursor lands on it
    if (s.fresh && seen_here.insert(s.category).second)
        seen_order = s.category;
    return true;
}

bool Page::Pan(std::int64_t moved) {
    std::scoped_lock lock{mutex};
    if (max_offset <= 0 || slide <= 0)
        return false;
    const auto dy = static_cast<std::int32_t>(static_cast<std::uint32_t>(moved & 0xFFFFFFFF));
    offset = std::clamp(offset + static_cast<float>(dy) * max_offset / slide, 0.0f, max_offset);
    return true;
}

std::optional<std::string> Page::TakeSeen() {
    std::scoped_lock lock{mutex};
    return std::exchange(seen_order, std::nullopt);
}

void Page::Sample(const EdenDsmodHostApi& host, const MlbGame::Missions& state, bool on, const std::string& lang, MlbAssets::Store& store) {
    std::scoped_lock lock{mutex};
    ++tick;
    Int(host, "mission.on", on);
    if (!on) {
        // no rows: the templates keyed on them stay empty while another section is up
        Int(host, "mission.n", 0);
        shown.clear();
        return;
    }
    const auto table = store.SubQuestData();
    // the quests in the save's order, each with its entries (one per step reached)
    std::vector<std::string> order;
    std::map<std::string, std::vector<const MlbGame::MissionEntry*>> steps;
    for (const MlbGame::MissionEntry& e : state.entries) {
        auto& list = steps[e.category];
        if (list.empty())
            order.push_back(e.category);
        list.push_back(&e);
    }
    // the game's groups: 0 not started (accepted, its first accepted step at 0), 1 under way, 2 cleared, 3 expired; the
    // crafting requests have a list of their own
    struct Entry {
        Shown s;
        int group{}, order{};
        bool report{};
    };
    std::vector<Entry> all;
    for (const std::string& category : order) {
        const auto& list = steps[category];
        const MlbGame::MissionEntry& last = *list.back();
        const MlbGame::MissionEntry* at = &last;
        int group;
        if (last.state == Accepted) {
            at = *std::find_if(list.begin(), list.end(), [](const auto* e) { return e->state == Accepted; });
            group = at->index > 0 ? 1 : 0;
        } else if (last.state == Cleared) {
            group = 2;
        } else if (last.state == Closed) {
            group = 3;
        } else {
            continue;
        }
        const auto row = table->by_label.find(at->step);
        const auto quest = table->by_category.find(category);
        if (row == table->by_label.end() || quest == table->by_category.end())
            continue;
        const MlbTables::SubQuestRow& r = table->rows[row->second];
        if (r.diy)
            continue;
        bool hidden_rewards = false;
        for (const std::size_t i : quest->second)
            hidden_rewards = hidden_rewards || table->rows[i].reward_hide;
        Entry e;
        e.s.category = category, e.s.step = at->step;
        e.s.expiring = at->expiring, e.s.expired = group == 3;
        e.s.cleared = group == 2;
        e.s.known = group == 1 || group == 2 ? group == 2 || !hidden_rewards : false;
        e.s.fresh = group == 0 && std::none_of(list.begin(), list.end(), [](const auto* x) { return x->seen; }) && !seen_here.count(category);
        // the game's Get Status Index: the step's own icon, else none once cleared, else by the step's state, red while expiring
        const bool soon = at->expiring;
        e.s.icon = r.icon != 0 ? r.icon
                   : group == 2 ? 0
                   : group == 0 ? (soon ? NotStartedSoon : NotStarted)
                   : r.next.empty() ? (soon ? ReportSoon : Report)
                                    : (soon ? UnderWaySoon : UnderWay);
        e.report = e.s.icon == Report;
        e.group = group, e.order = r.order;
        all.push_back(std::move(e));
    }
    // each group in the menu's order; a started quest waiting to be reported first
    std::stable_sort(all.begin(), all.end(), [](const Entry& a, const Entry& b) {
        if (a.group != b.group)
            return a.group < b.group;
        if (a.report != b.report)
            return a.report;
        return a.order < b.order;
    });
    shown.clear();
    for (Entry& e : all)
        if (tab == 0 || (tab == 1 && e.group == 1) || (tab == 2 && e.group == 2))
            if (shown.size() < static_cast<std::size_t>(Slots))
                shown.push_back(std::move(e.s));
    // the picked quest: kept while listed, else the first
    if (std::none_of(shown.begin(), shown.end(), [&](const Shown& s) { return s.category == picked; }))
        picked = shown.empty() ? std::string{} : shown.front().category;
    if (tab != shown_tab)
        shown_tab = tab;

    // the frame with its picked tab, the tabs' names
    Text(host, "mission.frame", "module:mlb:mission/frame/" + std::to_string(tab));
    for (int k = 0; k < 3; ++k)
        Text(host, "mission.tab.src." + std::to_string(k), "module:mlb:mission/tab/" + std::to_string(k) + "/" + lang + "/" + (k == tab ? "1" : "0"));
    // the rows, scrolled by the module; a tapped one presses in
    const int count = static_cast<int>(shown.size()), rows = (count + Cols - 1) / Cols;
    const int view = PageBottom - PageTop, content = static_cast<int>(MlbMissionArt::RowTop) + rows * Pitch - Gap + Margin;
    max_offset = static_cast<float>(std::max(0, content - view));
    offset = std::clamp(offset, 0.0f, max_offset);
    Int(host, "mission.n", count);
    Int(host, "mission.scroll", -std::lround(offset));
    Int(host, "mission.empty", count == 0);
    Text(host, "mission.empty.src", "module:mlb:mission/empty/" + lang);
    for (int i = 0; i < count; ++i) {
        const Shown& s = shown[static_cast<std::size_t>(i)];
        const std::string k = std::to_string(i);
        Text(host, "mission.row" + k, "module:mlb:mission/row/" + s.category + "/" + lang + "/" + (s.category == picked ? "1" : "0") + "/" +
                                          std::to_string(s.icon) + "/" + (s.fresh ? "1" : "0"));
        if (const double scale = MlbFieldArt::PushScale(tick, pushed[i]); scale != 1)
            Int(host, "mission.scale" + k, std::lround(scale * 1000));
    }
    const bool slider = max_offset > 0;
    const int thumb = slider ? std::clamp(static_cast<int>(std::lround(static_cast<float>(TrackH) * view / content)), MinThumb, TrackH) : TrackH;
    slide = static_cast<float>(TrackH - thumb);
    Int(host, "mission.slider", slider);
    if (slider) {
        Int(host, "mission.thumb.h", thumb);
        Int(host, "mission.thumb.y", std::lround(slide * offset / max_offset));
    }
    // the bar: the picked quest's info
    const auto it = std::find_if(shown.begin(), shown.end(), [&](const Shown& s) { return s.category == picked; });
    const int flags = it == shown.end() ? 0 : (it->cleared ? 1 : 0) | (it->known ? 2 : 0) | (it->expiring ? 4 : 0) | (it->expired ? 8 : 0);
    Text(host, "mission.info", it == shown.end() ? std::string{}
                                                 : "module:mlb:mission/info/" + it->step + "/" + lang + "/" + std::to_string(it->icon) + "/" + std::to_string(flags));
    Int(host, "mission.info.on", it != shown.end());
}

} // namespace MlbMissionPage
