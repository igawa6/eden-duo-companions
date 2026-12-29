// SPDX-License-Identifier: GPL-3.0-or-later
// FINAL FANTASY RESONANCE: the map's search. It finds only what the map can show now (the places the game shows, the others
// with Places on, and pickups that match the current map filters).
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
// buttons on its right. Made for a finger: every key, row and button about 6 mm or more, no dead gaps between the keys (a tap
// between two is the nearer one's), and the key under the finger shown large above it (SearchKeyPop).
constexpr int kSearchW = 944, kSearchH = 808, kSearchRows = 4;
constexpr size_t kSearchQueryMax = 32;
struct SearchRect {
    int x, y, w, h;
    constexpr bool Hit(int px, int py) const { return x <= px && px < x + w && y <= py && py < y + h; }
};
constexpr SearchRect kSearchField{12, 12, 736, 76}, kSearchClose{760, 12, 172, 76};
constexpr SearchRect kSearchPrev{836, 98, 96, 158}, kSearchNext{836, 266, 96, 158};  // (the pages, beside the rows)
constexpr SearchRect kSearchDigits{12, 716, 132, 80}, kSearchClear{152, 716, 148, 80}, kSearchSpace{308, 716, 404, 80}, kSearchErase{720, 716, 212, 80};
// The keys: the letters, the digits in their first row's place while 123 is on
inline constexpr std::string_view kSearchLetters[] = {"QWERTYUIOP", "ASDFGHJKL", "ZXCVBNM-'."};
inline constexpr std::string_view kSearchNumbers = "1234567890";
constexpr int kSearchKeyRows = 3, kSearchKeyY = 436, kSearchKeyW = 92, kSearchKeyH = 92;  // (a key's cell: 6 px of it its gap)
constexpr std::string_view SearchKeys(int row, bool digits) { return row == 0 && digits ? kSearchNumbers : kSearchLetters[row]; }
constexpr SearchRect SearchRow(int row) { return {12, 98 + row * 82, 812, 80}; }
constexpr SearchRect SearchKey(int row, int column) {
    return {(kSearchW - int(kSearchLetters[row].size()) * kSearchKeyW) / 2 + column * kSearchKeyW + 3, kSearchKeyY + row * kSearchKeyH + 3, kSearchKeyW - 6, kSearchKeyH - 6};
}

// What a point of the panel is on: its nearest key or button (nothing over the field)
struct SearchTap {
    enum Kind { kNone, kClose, kRow, kPrev, kNext, kKey, kDigits, kClear, kSpace, kErase } kind = kNone;
    int row = 0, column = 0;  // kRow: the row; kKey: the key's place
};
inline SearchTap SearchAt(int x, int y) {
    SearchTap t;
    if (x < 0 || y < 0 || x >= kSearchW || y >= kSearchH) return t;
    if (y < kSearchField.y + kSearchField.h + 5) {
        if (x >= kSearchClose.x - 6) t.kind = SearchTap::kClose;
    } else if (y < kSearchKeyY - 4) {
        if (x >= kSearchPrev.x - 6) return t.kind = y < (kSearchPrev.y + kSearchPrev.h + kSearchNext.y) / 2 ? SearchTap::kPrev : SearchTap::kNext, t;
        t.kind = SearchTap::kRow, t.row = std::clamp((y - SearchRow(0).y) / 82, 0, kSearchRows - 1);
    } else if (y < kSearchDigits.y - 2) {
        t.kind = SearchTap::kKey, t.row = std::clamp((y - kSearchKeyY) / kSearchKeyH, 0, kSearchKeyRows - 1);
        const int n = int(kSearchLetters[t.row].size()), x0 = (kSearchW - n * kSearchKeyW) / 2;
        t.column = std::clamp((x - x0) / kSearchKeyW, 0, n - 1);  // (the row's ends: its first and last key)
    } else {
        t.kind = x < kSearchClear.x - 4 ? SearchTap::kDigits : x < kSearchSpace.x - 4 ? SearchTap::kClear : x < kSearchErase.x - 4 ? SearchTap::kSpace : SearchTap::kErase;
    }
    return t;
}

// The key under the finger, large, over it (the manifest's skey image): where its picture goes, relative to the panel
constexpr int kSearchPopW = 140, kSearchPopH = 156;
inline SearchRect SearchKeyPop(int row, int column) {
    const SearchRect k = SearchKey(row, column);
    return {std::clamp(k.x + k.w / 2 - kSearchPopW / 2, 2, kSearchW - kSearchPopW - 2), k.y - kSearchPopH + 4, kSearchPopW, kSearchPopH};
}

}  // namespace ffr
