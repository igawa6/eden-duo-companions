// See dq11_browse.h.
#include "dq11_browse.h"

#include <algorithm>
#include <cstring>

namespace dq11 {
namespace {

std::span<const std::uint16_t> RowsOf(int area) {
    return std::span(kAreaRows).subspan(kAreas[area].first, kAreas[area].count);
}

/// The first characters of a flag's text.
std::u32string TextOf(const MemRead& read, const SaveFlag& f, int most) {
    std::u32string s(static_cast<std::size_t>(std::clamp(f.length, 0, most)), U'\0');
    if (s.empty() || !f.text || !read(f.text, s.data(), s.size() * 4)) return {};
    return s.substr(0, s.find(U'\0'));
}

bool Up(const MemRead& read, const SaveFlag& f) {
    const auto s = TextOf(read, f, 2);
    return !s.empty() && s[0] != U'0' && s[0] != U'f';
}

} // namespace

std::optional<Story> ParseStory(std::u32string_view t) {
    const auto number = [&](std::size_t at) {
        int v = 0;
        for (std::size_t i = at; i < at + 3; ++i) {
            if (i >= t.size() || t[i] < U'0' || t[i] > U'9') return -1;
            v = v * 10 + int(t[i] - U'0');
        }
        return v;
    };
    if (t.size() < 9 || t[0] != U'/' || t[5] != U'/') return std::nullopt;
    const std::size_t act = std::u32string_view(U"ASBC").find(t[1]);
    const int chapter = number(2);
    std::size_t at = 6;
    while (at < t.size() && at < 9 && number(at) < 0) ++at;
    if (act == std::u32string_view::npos || chapter < 0 || number(at) < 0) return std::nullopt;
    return Story{int(act), chapter, number(at)};
}

std::optional<Progress> ReadProgress(const MemRead& read, u64 main_base, std::map<std::uint32_t, std::string>& names, ProgressIndex& index) {
    const auto rows = ReadFlags(read, main_base, 13), zooms = ReadFlags(read, main_base, 4), story = ReadFlags(read, main_base, 3);
    if (!rows || !zooms || !story) return std::nullopt;
    const auto places = [&](const FlagList& list) {
        std::map<std::string, int> by;
        for (std::size_t i = 0; i < list.flags.size(); ++i) by.emplace(FlagName(read, main_base, names, list.flags[i]), int(i));
        return by;
    };
    if (index.rows_data != rows->data || index.rows_count != int(rows->flags.size()) || index.rows.size() != std::size(kRows)) {
        const auto by = places(*rows);
        index.rows.assign(std::size(kRows), -1);
        for (std::size_t i = 0; i < std::size(kRows); ++i)
            if (const auto it = by.find(kRows[i].row); it != by.end()) index.rows[i] = it->second;
        index.rows_data = rows->data, index.rows_count = int(rows->flags.size());
    }
    if (index.zooms_data != zooms->data || index.zooms_count != int(zooms->flags.size()) || index.zooms.size() != std::size(kZooms)) {
        const auto by = places(*zooms);
        index.zooms.assign(std::size(kZooms), {});
        for (std::size_t i = 0; i < std::size(kZooms); ++i)
            for (const char* f : kZooms[i].flags)
                if (const auto it = f ? by.find(f) : by.end(); it != by.end()) index.zooms[i].push_back(it->second);
        index.zooms_data = zooms->data, index.zooms_count = int(zooms->flags.size());
    }
    Progress p;
    p.rows.assign(std::size(kRows), false), p.zooms.assign(std::size(kZooms), false), p.zoom_flags.assign(std::size(kZooms), 0);
    for (std::size_t i = 0; i < std::size(kRows); ++i) p.rows[i] = index.rows[i] >= 0 && Up(read, rows->flags[index.rows[i]]);
    for (std::size_t i = 0; i < std::size(kZooms); ++i)
        for (const int at : index.zooms[i]) {
            const auto& f = zooms->flags[static_cast<std::size_t>(at)];
            const auto value = TextOf(read, f, 2);
            if (!Up(read, f) || (p.zooms[i] && value != U"1")) continue; // ("1": open now; another copy of the place may be up but closed)
            p.zooms[i] = true, p.zoom_flags[i] = f.name | u64{static_cast<u32>(f.number)} << 32;
        }
    for (const auto& f : story->flags)
        if ((p.story = ParseStory(TextOf(read, f, 16)))) break;
    return p;
}

std::vector<int> AreaMaps(int area, const Progress& progress, bool all) {
    std::vector<int> out;
    std::vector<u32> seen;
    for (const int r : RowsOf(area)) {
        const bool world = kAreas[area].group == 0;
        if (!all && !world && !progress.rows[r]) continue;
        if (std::strstr(kPictures[kRows[r].picture].name, "NoMap")) continue;
        if (std::find(seen.begin(), seen.end(), kRows[r].picture) != seen.end()) continue;
        seen.push_back(kRows[r].picture), out.push_back(r);
    }
    return out;
}

int PresentCopy(int area, const Progress& progress, bool all) {
    const int base = kAreas[area].base < 0 ? area : kAreas[area].base;
    const int act = progress.story ? progress.story->Bit() : kActA;
    int best = -1, best_rank = 99;
    for (int i = 0; i < int(std::size(kAreas)); ++i) {
        if (i != base && kAreas[i].base != base) continue;
        if (AreaMaps(i, progress, all).empty()) continue;
        // the ruins ("_S1") once seen in act 1; in act 2 its own copy ("_H", "_S", "_Z"); in act 3 the first again
        const char* end = i == base ? "" : kAreas[i].id + std::strlen(kAreas[base].id);
        const bool ruins = std::strcmp(end, "_S1") == 0, own = i != base && !ruins;
        const bool seen = !AreaMaps(i, progress, false).empty();
        int rank = act == kActB ? (own ? 0 : ruins ? 1 : 2) : act == kActA ? (ruins ? 0 : own ? 2 : 1) : (i == base ? 0 : own ? 1 : 2);
        if (!seen) rank += 10; // (only listed because everything is)
        if (rank < best_rank) best = i, best_rank = rank;
    }
    return best;
}

int AreaOfRow(int row) {
    for (int i = 0; i < int(std::size(kAreas)); ++i)
        for (const int r : RowsOf(i))
            if (r == row) return i;
    return -1;
}

std::string TitleOf(std::span<const u8> titles, int row) {
    return row >= 0 ? TitleAt(titles, kRowTitleAt[row]) : std::string();
}

std::string TitleAt(std::span<const u8> titles, int at) {
    std::string s = ItemName(titles, at);
    if (const auto open = s.find('('); !s.empty() && s[0] == '<' && open != std::string::npos) // <Macro(a,b)>
        s = s.substr(open + 1, s.find_first_of(",)", open) - open - 1);
    return s;
}

std::string AreaName(std::span<const u8> titles, int area) {
    std::string s = TitleOf(titles, kAreas[area].title_row);
    std::size_t at = 0;
    for (int n = 0; n < kAreas[area].parts; ++n) {
        at = s.find(" - ", n ? at + 3 : 0);
        if (at == std::string::npos) return s;
    }
    return s.substr(0, at);
}

std::vector<AreaEntry> AreaList(std::span<const u8> titles, const Progress& progress, bool all) {
    std::vector<AreaEntry> out;
    for (int g = 0; g < int(std::size(kAreaGroups)); ++g) {
        std::vector<AreaEntry> group;
        for (int i = 0; i < int(std::size(kAreas)); ++i) {
            if (kAreas[i].group != g || kAreas[i].base >= 0) continue;
            const int copy = PresentCopy(i, progress, all);
            if (copy >= 0) group.push_back({copy, AreaName(titles, copy)});
        }
        const auto key = [](const std::string& s) { return s.compare(0, 4, "The ") == 0 ? s.substr(4) : s; };
        std::stable_sort(group.begin(), group.end(), [&](const AreaEntry& a, const AreaEntry& b) { return key(a.text) < key(b.text); });
        if (!group.empty() && *kAreaGroups[g]) out.push_back({-1, kAreaGroups[g]});
        out.insert(out.end(), group.begin(), group.end());
    }
    return out;
}

std::vector<Mark> MarksElsewhere(int area, const std::optional<Story>& story, const std::vector<bool>& flagged) {
    std::vector<Mark> out(std::size(kPickups), Mark::kNone);
    const std::string world = std::string("PL_") + kAreas[area].id;
    const int key = story ? story->Key() : 0;
    std::vector<bool> loaded(std::size(kLevels), false);
    for (std::size_t l = 0; l < std::size(kLevels); ++l) {
        for (const char* w : kLevels[l].worlds) loaded[l] = loaded[l] || (w && world == w);
        const auto& when = kLevelWhen[l].spans;
        if (!loaded[l] || when[0].to == 0) continue;
        loaded[l] = std::any_of(std::begin(when), std::end(when), [&](const StorySpan& s) { return s.from <= key && key < s.to; });
    }
    const int act = world == "PL_M01_S1" ? kRuins : story ? story->Bit() : kActA;
    std::vector<int> acts(std::size(kPickups), ~0);
    for (const auto& s : kStoryPins) acts[s.pickup] = s.acts;
    for (std::size_t i = 0; i < std::size(kPickups); ++i) {
        const auto& p = kPickups[i];
        if (!(acts[i] & act) || std::none_of(std::begin(p.level), std::end(p.level), [&](int l) { return l >= 0 && loaded[l]; })) continue;
        out[i] = i < flagged.size() && flagged[i] ? Mark::kTaken : Mark::kHere;
    }
    return out;
}

} // namespace dq11
