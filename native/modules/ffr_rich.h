// SPDX-FileCopyrightText: Copyright 2026 Daniel Vergara
// SPDX-License-Identifier: GPL-3.0-or-later
// FINAL FANTASY RESONANCE companion: the markup in the game's texts (Unreal rich text).
//
// The game's lines carry rich text tags, e.g. I <text style="italic">told</> you. A tag is <name attr="value" ...>, it closes
// with </> or </name>, tags nest, <name .../> stands alone, and &lt; &gt; &amp; &quot; &apos; are escapes. What a tag does is
// read from its name and attribute values: italic / em / emphasis slant the text, bold / strong make it bold, a color (or
// colour) attribute "#RRGGBB" / "#RRGGBBAA" tints it, <br/> breaks the line, <IA tag="Unit_Ride"/> (a button's icon) reads
// [Ride]. Any other tag only drops out, leaving its text. The game's English texts use <text style="italic"> (462 times),
// <text style="bold"> (56) and <IA tag=.../> (11, tutorials only): the module logs the list at load ("text markup").
#pragma once

#include <cctype>
#include <cstdint>
#include <map>
#include <string>
#include <vector>

namespace ffr {

enum : uint8_t { kRichBold = 1, kRichItalic = 2 };

struct RichRun {
    std::string text;
    uint8_t style = 0;     // kRichBold | kRichItalic
    uint32_t argb = 0;     // a tint (0: the text's own colour)
    bool operator==(const RichRun& o) const { return text == o.text && style == o.style && argb == o.argb; }
};

namespace rich_detail {
inline std::string Lower(std::string s) {
    for (char& ch : s) ch = char(std::tolower(uint8_t(ch)));
    return s;
}
inline bool Word(const std::string& v, const char* w) {  // w is v, or one of its parts split at _ - space or a case change
    const std::string lv = Lower(v), lw = w;
    if (lv == lw) return true;
    for (size_t p = lv.find(lw); p != std::string::npos; p = lv.find(lw, p + 1)) {
        const bool l = p == 0 || !std::isalpha(uint8_t(lv[p - 1])) || (std::isupper(uint8_t(v[p])) && std::islower(uint8_t(v[p - 1])));
        const size_t e = p + lw.size();
        const bool r = e == lv.size() || !std::isalpha(uint8_t(lv[e])) || (std::isupper(uint8_t(v[e])) && std::islower(uint8_t(v[e - 1])));
        if (l && r) return true;
    }
    return false;
}
inline uint32_t Hex(const std::string& v) {  // "#RRGGBB" / "#RRGGBBAA" (or without the #) as ARGB; 0 when it is not one
    std::string h = v[0] == '#' ? v.substr(1) : v;
    if (h.size() != 6 && h.size() != 8) return 0;
    for (char ch : h) if (!std::isxdigit(uint8_t(ch))) return 0;
    const uint32_t x = uint32_t(std::stoul(h, nullptr, 16));
    return h.size() == 6 ? 0xFF000000u | x : (x >> 8) | (x & 0xFF) << 24;
}
inline std::string Unescape(const std::string& s) {
    static const std::pair<const char*, char> kEsc[] = {{"&lt;", '<'}, {"&gt;", '>'}, {"&amp;", '&'}, {"&quot;", '"'}, {"&apos;", '\''}};
    std::string out;
    for (size_t i = 0; i < s.size();) {
        bool hit = false;
        if (s[i] == '&')
            for (auto& [e, ch] : kEsc)
                if (s.compare(i, std::char_traits<char>::length(e), e) == 0) { out += ch, i += std::char_traits<char>::length(e), hit = true; break; }
        if (!hit) out += s[i++];
    }
    return out;
}
// An input action's tag as words: the part after its group ("UI_MainMenu" -> "Main Menu")
inline std::string ActionName(const std::string& tag) {
    const size_t u = tag.rfind('_');
    const std::string a = u == std::string::npos ? tag : tag.substr(u + 1);
    std::string out;
    for (size_t i = 0; i < a.size(); ++i) {
        if (i && std::isupper(uint8_t(a[i])) && std::islower(uint8_t(a[i - 1]))) out += ' ';
        out += a[i];
    }
    return out.empty() ? tag : out;
}
// A tag at s[i] ('<'): its name, attributes, closing / alone flags and the index past it. False when it is not a tag (a lone '<').
struct Tag {
    std::string name;
    std::map<std::string, std::string> attrs;
    bool close = false, alone = false;
    size_t end = 0;
};
inline bool ParseTag(const std::string& s, size_t i, Tag& t) {
    size_t p = i + 1;
    if (p < s.size() && s[p] == '/') t.close = true, ++p;
    while (p < s.size() && (std::isalnum(uint8_t(s[p])) || s[p] == '_' || s[p] == '-' || s[p] == '.')) t.name += s[p++];
    if (!t.close && t.name.empty()) return false;
    for (;;) {
        while (p < s.size() && s[p] == ' ') ++p;
        if (p >= s.size()) return false;
        if (s[p] == '>') { t.end = p + 1; return true; }
        if (s[p] == '/' && p + 1 < s.size() && s[p + 1] == '>' && !t.close) { t.alone = true, t.end = p + 2; return true; }
        if (t.close) return false;
        std::string k, v;
        while (p < s.size() && (std::isalnum(uint8_t(s[p])) || s[p] == '_' || s[p] == '-')) k += s[p++];
        if (k.empty() || p >= s.size() || s[p] != '=') return false;
        ++p;
        if (p < s.size() && (s[p] == '"' || s[p] == '\'')) {
            const char q = s[p++];
            const size_t e = s.find(q, p);
            if (e == std::string::npos) return false;
            v = s.substr(p, e - p), p = e + 1;
        } else {
            while (p < s.size() && s[p] != ' ' && s[p] != '>' && s[p] != '/') v += s[p++];
        }
        t.attrs[Lower(k)] = Unescape(v);
    }
}
} // namespace rich_detail

// What a tag does to the text inside it (on top of the text around it)
inline void ApplyTag(const rich_detail::Tag& t, uint8_t& style, uint32_t& argb) {
    using rich_detail::Word;
    std::vector<std::string> words{t.name};
    for (auto& [k, v] : t.attrs) {
        if (k == "color" || k == "colour") {
            if (const uint32_t c = rich_detail::Hex(v)) argb = c;
        } else if (k != "id" && k != "src" && k != "path" && k != "image" && k != "key") {  // (names of things, not looks)
            words.push_back(v);
        }
    }
    for (auto& w : words) {
        if (Word(w, "italic") || Word(w, "italics") || Word(w, "em") || Word(w, "emphasis") || Word(w, "i") || Word(w, "oblique"))
            style |= kRichItalic;
        if (Word(w, "bold") || Word(w, "strong") || Word(w, "b")) style |= kRichBold;
    }
}

// The text as runs of one look each (adjacent runs differ). Text without tags is one plain run.
inline std::vector<RichRun> ParseRich(const std::string& s) {
    struct Level { uint8_t style; uint32_t argb; };
    std::vector<Level> stack{{0, 0}};
    std::vector<RichRun> out;
    std::string raw;
    auto flush = [&] {
        if (raw.empty()) return;
        std::string t = rich_detail::Unescape(raw);
        raw.clear();
        const Level& l = stack.back();
        if (!out.empty() && out.back().style == l.style && out.back().argb == l.argb) out.back().text += t;
        else out.push_back({std::move(t), l.style, l.argb});
    };
    for (size_t i = 0; i < s.size();) {
        rich_detail::Tag t;
        if (s[i] != '<' || !rich_detail::ParseTag(s, i, t)) { raw += s[i++]; continue; }
        flush();
        i = t.end;
        if (t.close) {
            if (stack.size() > 1) stack.pop_back();
        } else if (t.alone) {
            const std::string n = rich_detail::Lower(t.name);
            if (n == "br") raw += '\n';
            // an input action's button icon (<IA tag="Unit_Ride"/>, in the game's tutorials): its action's name, [Ride]
            if (n == "ia" && t.attrs.count("tag")) raw += "[" + rich_detail::ActionName(t.attrs.at("tag")) + "]";
        } else {
            Level l = stack.back();
            ApplyTag(t, l.style, l.argb);
            stack.push_back(l);
        }
    }
    flush();
    return out;
}

// The text without its markup
inline std::string PlainText(const std::string& s) {
    if (s.find('<') == std::string::npos && s.find('&') == std::string::npos) return s;
    std::string out;
    for (auto& r : ParseRich(s)) out += r.text;
    return out;
}

// The tags a text uses, as "name" or "name attr=value" (attributes sorted), added to seen with a count
inline void CollectTags(const std::string& s, std::map<std::string, int>& seen) {
    for (size_t i = s.find('<'); i != std::string::npos; i = s.find('<', i + 1)) {
        rich_detail::Tag t;
        if (!rich_detail::ParseTag(s, i, t) || t.close) continue;
        std::string k = t.name + (t.alone ? "/" : "");
        for (auto& [a, v] : t.attrs) k += " " + a + "=" + v;
        ++seen[k];
    }
}

} // namespace ffr
