// SPDX-License-Identifier: GPL-3.0-or-later
#include "dqb2_names.h"
#include <algorithm>
#include <array>
#include <cstdio>
#include <cstring>
#include <iterator>
#include <string_view>

namespace dqb2 {
namespace {
using dsmod_sdk::Le32;

constexpr u32 Rows = 3001, RowSize = 52, NameAt = 48; // in game 1.7.3
constexpr u32 NumbersAt = 0x40, RowsAt = NumbersAt + Rows * 4, TextAt = RowsAt + Rows * RowSize;
constexpr u32 MaxTable = 0x200000; // the real one is 510 KB
constexpr std::size_t LongestName = 96;
static_assert(*std::max_element(std::begin(ItemText), std::end(ItemText)) < Rows);

constexpr u64 Page = 0x1000, Below = 0x8000000, Above = 0x2000000;
constexpr int PagesPerSample = 32, RestSamples = 600;

bool Read(const EdenDsmodHostApi& h, u64 at, void* out, std::size_t n) {
    return dsmod_sdk::ReadGuest<dsmod_sdk::MissingIsMapped::Reject>(h, at, out, n);
}

// Drops the game's <...> marks. Empty if the text uses characters this companion's font lacks.
std::string Clean(std::string_view text) {
    std::string out;
    for (std::size_t i = 0; i < text.size(); ++i) {
        const u8 c = static_cast<u8>(text[i]);
        if (c == '<') {
            const auto end = text.find('>', i);
            if (end == text.npos)
                return {};
            if (text.substr(i, end - i) == "<pname")
                out += "the Builder";
            i = end;
        } else if (c >= 0x20 && c < 0x7F) {
            out += text[i];
        } else if ((c == 0xC2 || c == 0xC3) && i + 1 < text.size() && (text[i + 1] & 0xC0) == 0x80) {
            out += text[i];
            out += text[++i];
        } else {
            return {};
        }
    }
    while (!out.empty() && out.back() == ' ')
        out.pop_back();
    return out;
}
} // namespace

std::string Names::Of(u16 id) const {
    if (id < names.size() && !names[id].empty())
        return names[id];
    return "Item " + std::to_string(id);
}

bool Names::Load(const EdenDsmodHostApi& h, u64 table) {
    std::array<u8, NumbersAt> head;
    if (!Read(h, table, head.data(), head.size()) || Le32(head.data()) != Rows ||
        std::any_of(head.begin() + 4, head.end(), [](u8 b) { return b != 0; }))
        return false;
    std::vector<u8> bytes(TextAt);
    if (!Read(h, table, bytes.data(), bytes.size()))
        return false;
    u32 end = TextAt;
    std::vector<u32> text(Rows);
    for (u32 i = 0; i < Rows; ++i) {
        const u32 field = RowsAt + i * RowSize + NameAt, offset = Le32(&bytes[field]);
        if (Le32(&bytes[NumbersAt + i * 4]) != i || offset >= MaxTable - field || field + offset < TextAt)
            return false;
        text[i] = field + offset;
        end = std::max(end, text[i] + 1);
    }
    // The text after the last name's first letter, as far as it can be read.
    bytes.resize(end);
    if (!Read(h, table + TextAt, &bytes[TextAt], end - TextAt))
        return false;
    for (u8 c = 1; c && bytes.size() < end + LongestName && Read(h, table + bytes.size(), &c, 1);)
        bytes.push_back(c);

    std::vector<std::string> found(std::size(ItemText));
    for (std::size_t id = 0; id < found.size(); ++id) {
        if (!ItemText[id])
            continue;
        const u32 at = text[ItemText[id]];
        const char* s = reinterpret_cast<const char*>(&bytes[at]);
        const std::size_t room = std::min<std::size_t>(bytes.size() - at, LongestName + 1);
        if (const std::size_t n = strnlen(s, room); n < room)
            found[id] = Clean({s, n});
    }
    if (std::all_of(found.begin(), found.end(), [](const std::string& s) { return s.empty(); }))
        return false;
    names = std::move(found);
    return true;
}

bool Names::Step(const EdenDsmodHostApi& h, u64 player_data) {
    if (Found() || !player_data || (rest > 0 && --rest > 0))
        return false;
    if (near != player_data) { // the search starts where the player's data is, and moves with it
        near = player_data;
        cursor = 0;
    }
    const u64 start = player_data & ~(Page - 1);
    std::array<u8, Page> page;
    for (int n = 0; n < PagesPerSample; ++n, cursor += Page) {
        if (cursor >= Below + Above) {
            cursor = 0;
            rest = RestSamples * std::min(++passes, 10);
            if (passes == 1 && h.log)
                h.log(h.userdata, EDEN_DSMOD_LOG_WARNING, "DQB2 companion: item names not found, showing numbers");
            return false;
        }
        const u64 at = cursor < Below ? start - cursor - Page : start + (cursor - Below);
        if (!Read(h, at, page.data(), Page))
            continue;
        for (u64 i = 0; i < Page; i += 8) {
            if (Le32(&page[i]) != Rows || Le32(&page[i + 4]) != 0 || !Load(h, at + i))
                continue;
            if (h.log) {
                char line[96];
                const bool under = at + i < player_data;
                std::snprintf(line, sizeof line, "DQB2 companion: item names found at player data %c0x%llX",
                              under ? '-' : '+',
                              static_cast<unsigned long long>(under ? player_data - at - i : at + i - player_data));
                h.log(h.userdata, EDEN_DSMOD_LOG_INFO, line);
            }
            return true;
        }
    }
    return false;
}
} // namespace dqb2
