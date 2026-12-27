#pragma once
#include "live.h"
#include <cstddef>
#include <cstring>

namespace spira::dialogue {
namespace detail {

// The Western text formats in both games share these numeric ranges.
// Map their punctuation and Latin accents to the panel's ASCII glyphs.
inline char letter(uint8_t c) {
    if (c < 0x30) return 0;
    if (c <= 0x39) return char(c);
    if (c <= 0x49) return char(c - 0x1a);
    if (c <= 0x4f) return char(c - 0x10);
    if (c == 0x6f) return '\'';
    if (c <= 0x8d) return char(c - 0x0f);
    if (c == 0x8e) return '.';
    if (c == 0x94) return '"';
    if (c == 0x96) return '-';
    if (c == 0x93 || c == 0x97 || c == 0xa0) return ' ';
    if (c == 0xa7 || c == 0xbe) return 'c';
    if (c == 0xb0 || c == 0xc7) return c == 0xb0 ? 'N' : 'n';
    if (c >= 0xa3 && c <= 0xa6) return 'A';
    if (c >= 0xa8 && c <= 0xaf) return c < 0xac ? 'E' : 'I';
    if (c >= 0xb1 && c <= 0xb8) return c < 0xb5 ? 'O' : 'U';
    if (c >= 0xba && c <= 0xbd) return 'a';
    if (c >= 0xbf && c <= 0xc6) return c < 0xc3 ? 'e' : 'i';
    if (c >= 0xc8 && c <= 0xcf) return c < 0xcc ? 'o' : 'u';
    return 0;
}

inline bool alpha(char c) {
    return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z');
}

// Only an explicit, short name prefix can identify a speaker. A time,
// a colon in a sentence or a wrapped line is not sufficient.
inline bool speaker(const char* start, const char* colon) {
    if (colon == start || !colon[1] || (colon[1] == ' ' && !colon[2])) return false;
    if ((*start < 'A' || *start > 'Z') && *start != '?') return false;
    if (colon[1] != ' ' && colon[1] != '"' && colon[1] != '\'') return false;
    unsigned words = 1;
    for (auto p = start; p < colon; ++p) {
        if (*p == ' ') {
            if (++words > 5) return false;
        } else if (!alpha(*p) && !(*p >= '0' && *p <= '9') &&
                   *p != '?' && *p != '-' && *p != '.' && *p != '\'') {
            return false;
        }
    }
    return true;
}
struct Heading {
    std::size_t body = 0;
    unsigned slot = 0;
};

// A dialogue window can put a single name token on its own first row.
// A missing name can be omitted without guessing it or discarding the
// independently visible sentence. Never guess at a macro within the text.
inline Heading heading(const uint8_t* data, std::size_t size) {
    bool found = false;
    unsigned slot = 0;
    for (std::size_t i = 0; i < size && i < 48;) {
        const auto op = data[i++];
        if (op == 3 && found) return {i, slot};
        if (op == 0x3a) continue;
        if (i >= size) break;
        const unsigned arg = data[i++];
        if (op == 7 || op == 9 || op == 10) continue;
        if (op != 0x13 || found || arg < 0x30) break;
        slot = arg - 0x30;
        found = true;
    }
    return {};
}
} // namespace detail

// The caller supplies a visible Western-language page copied by DSMod. Decode
// a single terminated page. Leave later pages, choices, unresolved dictionary
// references and unsupported language variants out of the conversation.
inline bool decode(const uint8_t* data, std::size_t length, Utterance& out,
                   const char* const* names = nullptr, std::size_t name_count = 0) {
    out = {};
    if (!data || !length) return false;
    char line[sizeof(out.text) + sizeof(out.speaker) + 2]{};
    std::size_t used = 0;
    bool space = false;
    bool finished = false;
    const auto put = [&](char c) {
        if (c < ' ' || c > '~') return false;
        if (c == ' ') { space = used != 0; return true; }
        if (used + std::size_t(space) + 1 >= sizeof line) return false;
        if (space) line[used++] = ' ';
        space = false;
        line[used++] = c;
        return true;
    };
    // Bound even an input consisting entirely of invisible timing tokens.
    if (length > 4096) length = 4096;
    const auto title = detail::heading(data, length);
    for (std::size_t i = title.body; i < length;) {
        const auto c = data[i++];
        if (c <= 2) { finished = true; break; }
        if (c == 3) { space = used != 0; continue; }
        if (c >= 0x30) {
            if (c == 0xd3) {
                if (!put('.') || !put('.') || !put('.')) return false;
            } else if (c == 0xb9) {
                if (!put('s') || !put('s')) return false;
            } else if (!put(detail::letter(c))) return false;
            continue;
        }
        if (i >= length) return false;
        const unsigned arg = data[i++];
        if (c == 7) { space = used != 0; continue; }
        if (c == 9 || c == 10) continue; // Timing or text color.
        if (c == 0x2b) {
            if (!put(detail::letter(uint8_t(arg)))) return false;
            continue;
        }
        if (c != 0x13 || arg < 0x30 || !names || arg - 0x30 >= name_count) return false;
        const char* name = names[arg - 0x30];
        if (!name || !*name) return false;
        for (std::size_t j = 0; name[j]; ++j) {
            if (j >= sizeof out.speaker - 1 || !put(name[j])) return false;
        }
    }
    if (!finished || !used) return false;
    const auto* colon = std::strchr(line, ':');
    const auto* text = line;
    std::size_t prefix = 0;
    if (!title.body && colon && std::size_t(colon - line) < sizeof out.speaker &&
        detail::speaker(line, colon)) {
        prefix = std::size_t(colon - line);
        while (prefix && line[prefix - 1] == ' ') --prefix;
        text = colon + 1;
        if (*text == ' ') ++text;
    }
    const auto count = used - std::size_t(text - line);
    if (!count || count >= sizeof out.text) return false;
    if (prefix) std::memcpy(out.speaker, line, prefix);
    if (title.body && names && title.slot < name_count && names[title.slot]) {
        const char* name = names[title.slot];
        std::size_t n = 0;
        while (n < sizeof out.speaker && name[n] >= ' ' && name[n] <= '~') ++n;
        if (n < sizeof out.speaker && !name[n]) std::memcpy(out.speaker, name, n);
    }
    std::memcpy(out.text, text, count);
    return true;
}
} // namespace spira::dialogue
