// See dq11_goal.h.
#include "dq11_goal.h"

#include <algorithm>
#include <cmath>

namespace dq11 {
namespace {
int BaseOf(int area) {
    return area >= 0 && kAreas[area].base >= 0 ? kAreas[area].base : area;
}
/// A flag's text; "" for none.
std::u32string TextOf(const MemRead& read, const SaveFlag& f) {
    std::u32string s(static_cast<std::size_t>(std::clamp(f.length, 0, 200)), U'\0');
    if (s.empty() || !f.text || !read(f.text, s.data(), s.size() * 4)) return {};
    return s.substr(0, s.find(U'\0'));
}
/// A flag's name, in whichever width the game keeps it; "" for one that cannot be read.
std::u32string AnyName(const MemRead& read, u64 main_base, const SaveFlag& f) {
    u64 names = 0, chunk = 0, entry = 0;
    std::int32_t head = 0;
    if (!read(main_base + kGNames, &names, 8) || !names || !read(names + 8 * (f.name / 16384), &chunk, 8) || !chunk ||
        !read(chunk + 8 * (f.name % 16384), &entry, 8) || !entry || !read(entry, &head, 4) || u32(head >> 1) != f.name)
        return {};
    std::u32string s;
    for (int w = 0; w < 64; ++w) { // 8 bytes at a time: never past the entry's last word
        unsigned char b[8];
        if (!read(entry + 0x10 + 8 * w, b, 8)) return {};
        for (int i = 0; i < 8; i += (head & 1) ? 4 : 1) {
            const char32_t c = (head & 1) ? char32_t(b[i] | b[i + 1] << 8 | b[i + 2] << 16 | b[i + 3] << 24) : char32_t(b[i]);
            if (c) { s += c; continue; }
            if (f.number)
                for (const char d : "_" + std::to_string(f.number - 1)) s += char32_t(d);
            return s;
        }
    }
    return {};
}
} // namespace

u32 FlagKey(std::u32string_view name) {
    u32 h = 0x811C9DC5;
    for (const char32_t c : name) h = (h ^ u32(c >= U'A' && c <= U'Z' ? c + 32 : c)) * 0x01000193;
    return h;
}
u32 FlagKey(std::string_view name) {
    return FlagKey(std::u32string(name.begin(), name.end()));
}

std::optional<int> ReadGoal(const MemRead& read, u64 main_base, GoalIndex& index, GoalPlace place, const std::function<bool(std::string_view)>& carries) {
    constexpr int kKinds[4] = {3, 5, 7, 14};
    std::array<FlagList, 4> lists;
    bool same = !index.at.empty();
    for (int i = 0; i < 4; ++i) {
        auto l = ReadFlags(read, main_base, kKinds[i]);
        if (!l) return std::nullopt;
        lists[i] = std::move(*l);
        same = same && index.lists[i] == std::pair(lists[i].data, int(lists[i].flags.size()));
    }
    if (!same) {
        index.at.clear();
        for (int i = 0; i < 4; ++i) {
            for (std::size_t f = 0; f < lists[i].flags.size(); ++f)
                if (const auto name = AnyName(read, main_base, lists[i].flags[f]); !name.empty()) index.at.emplace(std::pair(kKinds[i], FlagKey(name)), int(f));
            index.lists[i] = {lists[i].data, int(lists[i].flags.size())};
        }
    }
    const auto text = [&](int kind, u32 key) {
        const auto it = index.at.find({kind, key});
        return it == index.at.end() ? std::u32string() : TextOf(read, lists[std::find(kKinds, kKinds + 4, kind) - kKinds].flags[static_cast<std::size_t>(it->second)]);
    };
    const auto up = [&](int kind, u32 key) {
        const auto s = text(kind, key);
        return !s.empty() && s[0] != U'0' && s[0] != U'f';
    };
    for (const auto& f : kGoalsFirst) {
        const bool stands = up(f.kind, f.flag);
        if (stands && f.goal < 0) break;
        if (stands && !up(14, FlagKey(kGoals[f.goal].id))) return f.goal;
    }

    const u32 now = FlagKey(text(3, kGoalStep));
    int step = int(std::size(kGoalSteps)) - 1;
    while (step >= 0 && kGoalSteps[step].flag != now) --step;
    const auto fits = [&](const GoalPin& g) {
        bool places = false, there = false;
        for (int i = g.need; i < g.need + g.needs; ++i) {
            const auto& n = kGoalNeeds[i];
            if (n.kind == 1 || n.kind == 2)
                places = true, there = there || FlagKey(n.kind == 1 ? place.area : place.row) == FlagKey(n.id);
            else if (n.kind == 9 ? !carries(n.id) : !up(n.kind, n.flag))
                return false;
        }
        return !places || there;
    };
    for (int s = step; s >= 0 && kGoalSteps[s].chapter == kGoalSteps[step].chapter; --s) {
        if (!up(5, kGoalSteps[s].flag)) continue;
        for (int i = int(std::size(kGoals)) - 1; i >= 0; --i)
            if (kGoals[i].step == s && fits(kGoals[i])) return i;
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
