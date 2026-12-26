// See dq11_goal.h.
#include "dq11_goal.h"

#include <algorithm>
#include <cmath>

namespace dq11 {
namespace {
int BaseOf(int area) {
    return area >= 0 && kAreas[area].base >= 0 ? kAreas[area].base : area;
}
} // namespace

std::optional<int> ReadGoal(const MemRead& read, u64 main_base, std::map<std::uint32_t, std::string>& names, GoalIndex& index) {
    const auto list = ReadFlags(read, main_base, 14);
    if (!list) return std::nullopt;
    const auto& flags = list->flags;
    if (index.data != list->data || index.count != int(flags.size()) || index.at.size() != std::size(kGoals)) {
        std::map<std::string, int> by;
        for (std::size_t i = 0; i < flags.size(); ++i) by.emplace(FlagName(read, main_base, names, flags[i]), int(i));
        index.at.clear();
        for (const auto& g : kGoals) {
            const auto it = by.find(g.id);
            index.at.push_back(it == by.end() ? -1 : it->second);
        }
        index.data = list->data, index.count = int(flags.size());
    }
    for (int i = int(std::size(kGoals)) - 1; i >= 0; --i) {
        if (index.at[i] < 0) continue;
        const SaveFlag& f = flags[static_cast<std::size_t>(index.at[i])];
        std::uint32_t t[2]{};
        if (f.length == 2 && f.text && read(f.text, t, sizeof t) && t[0] >= '1' && t[0] <= '9' && t[1] == 0) return i;
    }
    return -1;
}

std::vector<std::string> GoalTexts(std::span<const u8> text) {
    std::vector<std::string> out;
    for (const auto& g : kGoals) {
        std::string s = ItemName(text, g.text_at);
        for (std::size_t at; (at = s.find("<pc>")) != std::string::npos;) s.replace(at, 4, "the hero");
        out.push_back(s.find('<') == std::string::npos ? std::move(s) : std::string());
    }
    return out;
}

int NextArea(int from, int goal) {
    from = BaseOf(from);
    if (from < 0 || goal < 0 || kGoals[goal].area < 0) return -1;
    const int to = BaseOf(kGoals[goal].area);
    // breadth first from the goal, against the ways, so that every area on the way knows its next one
    std::vector<int> next(std::size(kAreas), -1), queue{to};
    for (std::size_t q = 0; q < queue.size() && queue[q] != from; ++q)
        for (const auto& w : kWays) {
            const bool gate = kGoals[goal].gate_shut && ((w.from == kGate[0] && w.to == kGate[1]) || (w.from == kGate[1] && w.to == kGate[0]));
            if (w.to != queue[q] || gate || next[w.from] >= 0 || w.from == to) continue;
            next[w.from] = w.to, queue.push_back(w.from);
        }
    return from == to ? -1 : next[from];
}

std::optional<GoalSpot> SpotFor(int goal, int area, int picture, int camera, const double* hero_xy) {
    if (goal < 0 || area < 0 || kGoals[goal].area < 0) return std::nullopt;
    if (kAreas[area].group == 0) { // the world map
        for (const auto& z : kZooms)
            if (BaseOf(z.area) == BaseOf(kGoals[goal].area)) return GoalSpot{z.x, z.y};
        return std::nullopt;
    }
    if (camera < 0 || camera >= int(std::size(kCameras))) return std::nullopt;
    const int from = BaseOf(area), to = NextArea(area, goal);
    if (to < 0) return std::nullopt;
    const auto& c = kCameras[camera];
    std::optional<GoalSpot> best;
    double best_far = 0;
    for (const auto& w : kWays) {
        if (w.from != from || w.to != to || std::find(std::begin(w.pictures), std::end(w.pictures), picture) == std::end(w.pictures)) continue;
        const double u = (w.x - double{c.cx}) / c.width + 0.5, v = (w.y - double{c.cy}) / c.width + 0.5;
        if (u < 0 || u > 1 || v < 0 || v > 1) continue;
        const GoalSpot spot{u * 1000.0, (1.0 - v) * 1000.0};
        const double far = hero_xy ? std::hypot(spot.x - hero_xy[0], spot.y - hero_xy[1]) : 0;
        if (!best || far < best_far) best = spot, best_far = far;
    }
    return best;
}

int OpenQuests(const std::vector<Mark>& marks) {
    int n = 0;
    for (std::size_t i = 0; i < marks.size() && i < std::size(kPickups); ++i) n += kPickups[i].kind == kQuest && marks[i] == Mark::kHere;
    return n;
}

} // namespace dq11
