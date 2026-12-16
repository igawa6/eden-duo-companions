// SPDX-License-Identifier: GPL-3.0-or-later
// FINAL FANTASY RESONANCE: the map's search. It finds only what the map can show now (the places the game shows, the others
// with Places on; the pickups a spoiler shows or the save says are collected), so it never tells more than the spoilers do.
// The panel is one module picture over the map, its keyboard drawn by the module and hit-tested here (the host has no text input).
#pragma once

#include <algorithm>
#include <cstddef>
#include <string>
#include <string_view>
#include <vector>

namespace ffr {

// Lower case letters and digits, words split by one space; apostrophes (the game's typographic one too) dropped, so "Y'shtola",
// "Y’shtola" and "yshtola" match
inline std::string SearchText(std::string_view text) {
    std::string out;
    for (size_t i = 0; i < text.size(); ++i) {
        char ch = text[i];
        if (ch == '\'') continue;
        if (text.substr(i, 3) == "\xE2\x80\x99") {
            i += 2;
            continue;
        }
        if (ch >= 'A' && ch <= 'Z') ch = char(ch + ('a' - 'A'));
        if ((ch >= 'a' && ch <= 'z') || (ch >= '0' && ch <= '9')) out += ch;
        else if (!out.empty() && out.back() != ' ') out += ' ';
    }
    if (!out.empty() && out.back() == ' ') out.pop_back();
    return out;
}

// What a search can find: its name, and the words it also answers to (where it is, what kind it is)
struct SearchEntry {
    std::string name, words;
};

// The entries every word of the query is in (name or words), best first: the name itself, then names starting with the query,
// then names holding it, then the rest; otherwise in their order. Indices into entries.
inline std::vector<size_t> SearchMatches(const std::vector<SearchEntry>& entries, std::string_view query) {
    const std::string q = SearchText(query);
    if (q.empty()) return {};
    std::vector<std::string> words;
    for (size_t at = 0; at < q.size();) {
        size_t end = q.find(' ', at);
        if (end == std::string::npos) end = q.size();
        words.push_back(q.substr(at, end - at));
        at = end + 1;
    }
    std::vector<std::pair<int, size_t>> hits;
    for (size_t i = 0; i < entries.size(); ++i) {
        const std::string name = SearchText(entries[i].name), all = name + " " + SearchText(entries[i].words);
        if (!std::all_of(words.begin(), words.end(), [&](const std::string& w) { return all.find(w) != std::string::npos; })) continue;
        const int rank = name == q ? 0 : name.rfind(q, 0) == 0 ? 1 : name.find(q) != std::string::npos ? 2 : 3;
        hits.push_back({rank, i});
    }
    std::stable_sort(hits.begin(), hits.end(), [](const auto& a, const auto& b) { return a.first < b.first; });
    std::vector<size_t> out;
    for (const auto& h : hits) out.push_back(h.second);
    return out;
}

// The panel (the manifest's search image and its one tap area, the tap point relative to it), over the map's left, clear of the
// buttons on its right
constexpr int kSearchW = 944, kSearchH = 792, kSearchRows = 5;
constexpr size_t kSearchQueryMax = 32;
struct SearchRect {
    int x, y, w, h;
    constexpr bool Hit(int px, int py) const { return x <= px && px < x + w && y <= py && py < y + h; }
};
constexpr SearchRect kSearchField{20, 16, 744, 56}, kSearchClose{784, 16, 140, 56};
constexpr SearchRect kSearchPrev{20, 442, 150, 46}, kSearchNext{774, 442, 150, 46};
constexpr SearchRect kSearchClear{32, 728, 168, 52}, kSearchSpace{210, 728, 524, 52}, kSearchErase{744, 728, 168, 52};
inline constexpr std::string_view kSearchKeys[] = {"1234567890", "QWERTYUIOP", "ASDFGHJKL", "ZXCVBNM-'."};
constexpr SearchRect SearchRow(int row) { return {20, 104 + row * 66, kSearchW - 40, 62}; }
constexpr SearchRect SearchKey(int row, int column) {
    return {(kSearchW - int(kSearchKeys[row].size()) * 88) / 2 + column * 88, 500 + row * 56, 82, 50};
}

}  // namespace ffr
