// SPDX-FileCopyrightText: Copyright 2026 Fab
// SPDX-License-Identifier: GPL-3.0-or-later
#include <algorithm>
#include <cctype>
#include "fli_text.h"

#include <cstdio>
#include <cstring>
#include <vector>
#include <string>

namespace FliText {
namespace {
using u8 = std::uint8_t;
using u32 = std::uint32_t;

u32 Le32(const u8* p) {
    u32 v;
    std::memcpy(&v, p, 4);
    return v;
}

// the zen package's name map (UE 4.27: count at 0x34, blob size at 0x38, hash algorithm id at 0x3C, then the hashes, the
// big-endian u16 length headers and the characters); false when the package does not look like one
bool NameMap(const std::vector<u8>& b, std::vector<std::string>& out, u32& header) {
    if (b.size() < 0x50)
        return false;
    header = Le32(&b[4]);
    const u32 count = Le32(&b[0x34]), blob = Le32(&b[0x38]);
    if (header > b.size() || count == 0 || count > 200000)
        return false;
    const std::size_t hdr = 0x44 + std::size_t{8} * count;
    std::size_t at = hdr + std::size_t{2} * count;
    if (at + blob > header)
        return false;
    out.reserve(count);
    for (u32 i = 0; i < count; ++i) {
        const u32 len = (u32{b[hdr + 2 * i]} << 8 | b[hdr + 2 * i + 1]) & 0x7FFF;
        const bool wide = b[hdr + 2 * i] & 0x80;
        const std::size_t n = std::size_t{len} * (wide ? 2 : 1);
        if (at + n > header)
            return false;
        std::string s;
        for (u32 k = 0; k < len; ++k)
            s += wide ? (b[at + 2 * k + 1] ? '?' : static_cast<char>(b[at + 2 * k])) : static_cast<char>(b[at + k]);
        out.push_back(std::move(s));
        at += n;
    }
    return true;
}

// the first printable-ASCII FString (int32 length >= 2, NUL-terminated) in [from, to)
bool FirstAscii(const std::vector<u8>& b, std::size_t from, std::size_t to, std::string& out) {
    for (std::size_t i = from; i + 6 <= to; ++i) {
        const u32 n = Le32(&b[i]);
        if (n < 2 || n > 300 || i + 4 + n > to || b[i + 4 + n - 1] != 0)
            continue;
        bool ok = true;
        for (u32 k = 0; k < n - 1 && ok; ++k)
            ok = b[i + 4 + k] >= 32 && b[i + 4 + k] < 127;
        if (ok) {
            out.assign(reinterpret_cast<const char*>(&b[i + 4]), n - 1);
            return true;
        }
    }
    return false;
}

bool ReadPackage(const FliIo::Container& c, std::string_view path, std::vector<u8>& out) {
    const auto e = c.Find(path);
    return e && c.Read(*e, out);
}

// every printable-ASCII FString in [from, to), in order
std::vector<std::string> AsciiStrings(const std::vector<u8>& b, std::size_t from, std::size_t to) {
    std::vector<std::string> out;
    for (std::size_t i = from; i + 6 <= to;) {
        const u32 n = Le32(&b[i]);
        bool ok = n >= 2 && n <= 300 && i + 4 + n <= to && b[i + 4 + n - 1] == 0;
        for (u32 k = 0; ok && k < n - 1; ++k)
            ok = b[i + 4 + k] >= 32 && b[i + 4 + k] < 127;
        if (ok) {
            out.emplace_back(reinterpret_cast<const char*>(&b[i + 4]), n - 1);
            i += 4 + n;
        } else {
            ++i;
        }
    }
    return out;
}

// Item rows carry grammar tags ("<TC>the", "<TC>a <TC>pair of", "the", "a", "some") before the name in every language: the
// English name is the first string that is neither a tag nor an article.
bool ItemEnglish(const std::vector<u8>& b, std::size_t from, std::size_t to, std::string& out) {
    for (std::string& s : AsciiStrings(b, from, to)) {
        if (s.size() < 2 || s[0] == '<' || s == "the" || s == "a" || s == "an" || s == "some")
            continue;
        out = std::move(s);
        return true;
    }
    return false;
}

enum class Pick { First, ItemName };

// Rows start with   <key> 00 00 00 00 00 05 <key>   (key = index into the name map); the row's text follows. Keeps the rows
// whose key starts with `prefix` (all rows when `all`).
void LoadTexts(const std::vector<u8>& b, std::unordered_map<std::string, std::string>& names, bool all = false, std::string_view prefix = "name_",
               Pick pick = Pick::First) {
    std::vector<std::string> nm;
    u32 header = 0;
    if (!NameMap(b, nm, header))
        return;
    struct Row {
        std::size_t at;
        u32 key;
    };
    std::vector<Row> rows;
    static const u8 zeros[5]{};
    for (std::size_t i = header; i + 14 <= b.size(); ++i) {
        const u32 k = Le32(&b[i]);
        if (k >= nm.size() || b[i + 9] != 5 || Le32(&b[i + 10]) != k || std::memcmp(&b[i + 4], zeros, 5) != 0)
            continue;
        // a zero key can match a few bytes early inside the zero padding before the real row
        if (!rows.empty() && i - rows.back().at < 14)
            rows.pop_back();
        rows.push_back({i, k});
    }
    for (std::size_t r = 0; r < rows.size(); ++r) {
        const std::string& key = nm[rows[r].key];
        if ((!all && !key.starts_with(prefix)) || key.empty() || key == "None" || names.count(key))
            continue;
        std::string en;
        const std::size_t end = r + 1 < rows.size() ? rows[r + 1].at : b.size();
        if (pick == Pick::ItemName ? ItemEnglish(b, rows[r].at + 14, end, en) : FirstAscii(b, rows[r].at + 14, end, en))
            names.emplace(key, std::move(en));
    }
}

// GDSCharaParameter: a row starts with its key ("para_chr002500"); its default Life id (name map entry "life0011") is a few
// words later (checked: para_avt000000_life14 -> life0014, para_chr002500 -> life0011, para_chr000a00 -> life0005).
void LoadCharaLife(const std::vector<u8>& b, std::unordered_map<std::string, std::string>& out) {
    std::vector<std::string> nm;
    u32 header = 0;
    if (!NameMap(b, nm, header))
        return;
    auto is_life = [&](u32 k) {
        const std::string& n = nm[k];
        return n.size() == 8 && n.starts_with("life") && std::isdigit(static_cast<unsigned char>(n[4]));
    };
    for (std::size_t i = header; i + 4 <= b.size(); ++i) {
        const u32 k = Le32(&b[i]);
        if (k >= nm.size() || !nm[k].starts_with("para_") || out.count(nm[k]))
            continue;
        for (std::size_t w = 1; w <= 16 && i + 4 * (w + 1) <= b.size(); ++w) {
            const u32 v = Le32(&b[i + 4 * w]);
            if (v < nm.size() && is_life(v)) {
                out.emplace(nm[k], nm[v]);
                break;
            }
        }
    }
}

// cells: <L> 00 00 09 <L> 00 <u32 cumulative EXP> <f32>   for L = 2..100 (level 1 has no cell: 0)
bool LoadExp(const std::vector<u8>& b, std::uint32_t (&exp)[101]) {
    if (b.size() < 0x40)
        return false;
    const u32 header = Le32(&b[4]);
    int found = 0;
    for (std::size_t i = header; i + 14 <= b.size(); ++i) {
        const u32 l = b[i];
        if (l < 2 || l > 100 || b[i + 1] || b[i + 2] || b[i + 3] != 9 || b[i + 4] != l || b[i + 5] || exp[l])
            continue;
        exp[l] = Le32(&b[i + 6]);
        ++found;
    }
    if (found != 99)
        return false;
    for (int l = 2; l <= 100; ++l)
        if (exp[l] <= exp[l - 1])
            return false;
    return true;
}

// UE 4.27 unversioned property header at b[p]: the fragments (u16: skip 7 bits, any-zero bit, last bit, value count 7 bits),
// then the zero mask (u8 / u16 / u32 words). Fills the indices of the serialized properties in order; returns the data offset.
bool Unversioned(const std::vector<u8>& b, std::size_t& p, std::vector<int>& present) {
    struct Frag {
        int skip, num;
        bool zeros;
    };
    std::vector<Frag> frags;
    for (int guard = 0; guard < 64; ++guard) {
        if (p + 2 > b.size())
            return false;
        const unsigned f = b[p] | unsigned{b[p + 1]} << 8;
        p += 2;
        frags.push_back({static_cast<int>(f & 0x7F), static_cast<int>(f >> 9), (f & 0x80) != 0});
        if (f & 0x100)
            break;
        if (guard == 63)
            return false;
    }
    int nz = 0;
    for (const Frag& f : frags)
        nz += f.zeros ? f.num : 0;
    std::vector<u8> mask;
    if (nz) {
        const std::size_t bytes = nz <= 8 ? 1 : nz <= 16 ? 2 : std::size_t{4} * ((nz + 31) / 32);
        if (p + bytes > b.size())
            return false;
        mask.assign(b.begin() + static_cast<std::ptrdiff_t>(p), b.begin() + static_cast<std::ptrdiff_t>(p + bytes));
        p += bytes;
    }
    present.clear();
    int idx = 0, bit = 0;
    for (const Frag& f : frags) {
        idx += f.skip;
        for (int k = 0; k < f.num; ++k, ++idx) {
            bool zero = false;
            if (f.zeros) {
                zero = (mask[static_cast<std::size_t>(bit >> 3)] >> (bit & 7)) & 1;
                ++bit;
            }
            if (!zero)
                present.push_back(idx);
        }
    }
    return true;
}

// A GDSMapMinimap sheet: TMap<FName, GDMapMinimap>. A row is its key FName, the struct's unversioned header, then the fields in
// order: ID (FName, the key again), areaNo (int), ? , texture (FString), minX, maxX, minY, maxY (int), Scale (float), ? ,
// scrollMinX..scrollMaxY (4 int), scaleTypeInfo (struct of 3 floats), mapIconScale (float), mapTextureSizeX/Y (int), ?, ?.
// Fields marked ? have only ever been zero (not serialized); a row that has one is skipped.
template <class Row>
void LoadMinimapRows(const std::vector<u8>& b, std::vector<Row>& out) {
    std::vector<std::string> nm;
    u32 header = 0;
    if (!NameMap(b, nm, header))
        return;
    static constexpr char kKinds[] = "ni?siiiif?iiiitfii??";
    std::vector<int> present, inner;
    for (std::size_t i = header; i + 24 <= b.size(); ++i) {
        const u32 k = Le32(&b[i]), num = Le32(&b[i + 4]);
        if (k >= nm.size() || num > 10000000)
            continue;
        std::string low = nm[k];
        for (char& ch : low)
            ch = static_cast<char>(std::tolower(static_cast<unsigned char>(ch)));
        if (low.find("minimap") == std::string::npos)
            continue;
        std::size_t p = i + 8;
        if (!Unversioned(b, p, present) || present.empty() || present[0] != 0 || p + 8 > b.size() || std::memcmp(&b[p], &b[i], 8) != 0)
            continue;
        Row r;
        r.key = nm[k] + (num ? "_" + std::to_string(num - 1) : std::string{});
        bool ok = true;
        int have = 0;
        for (const int fi : present) {
            if (fi >= 20 || !ok)
                break;
            switch (kKinds[fi]) {
            case 'n':
                p += 8;
                break;
            case 'i':
            case 'f':
                if (p + 4 > b.size()) {
                    ok = false;
                    break;
                }
                if (fi >= 4 && fi <= 7) {
                    std::int32_t v;
                    std::memcpy(&v, &b[p], 4);
                    r.b[fi - 4] = v;
                    ++have;
                }
                p += 4;
                break;
            case 's': {
                if (p + 4 > b.size()) {
                    ok = false;
                    break;
                }
                std::int32_t n;
                std::memcpy(&n, &b[p], 4);
                const std::int64_t len = n >= 0 ? n : -2LL * n;
                if (len > 4096) {
                    ok = false;
                    break;
                }
                p += 4 + static_cast<std::size_t>(len);
                break;
            }
            case 't':
                if (!Unversioned(b, p, inner) || inner.size() > 3)
                    ok = false;
                p += 4 * inner.size();
                break;
            default:
                ok = false;
            }
        }
        // a zero bound is not serialized: it stays 0, which is right
        (void)have;
        if (!ok || p > b.size() || !(r.b[1] > r.b[0]) || !(r.b[3] > r.b[2]))
            continue;
        bool dup = false;
        for (const Row& o : out)
            dup |= o.key == r.key;
        if (!dup)
            out.push_back(std::move(r));
        i = p - 1;
    }
}

} // namespace

bool Texts::MinimapBounds(std::string_view area, int (&out)[4]) const {
    const auto it = minimap_sheets.find(std::string{area});
    if (it == minimap_sheets.end() || it->second.empty())
        return false;
    for (const MinimapRow& r : it->second)
        if (r.key.find("_parts") != std::string::npos) // a tiled open-world map (Ginormosia)
            return false;
    const std::string a{area};
    const MinimapRow* pick = nullptr;
    for (const MinimapRow& r : it->second)
        if (r.key == "minimap_" + a || r.key == a + "_minimap")
            pick = &r;
    if (!pick && it->second.size() == 1)
        pick = &it->second[0];
    if (!pick)
        return false;
    std::copy(std::begin(pick->b), std::end(pick->b), std::begin(out));
    return true;
}

std::string Texts::MinimapSample(std::size_t n) const {
    std::string s;
    for (const auto& [a, rows] : minimap_sheets) {
        if (n-- == 0)
            break;
        s += a + ":";
        for (const MinimapRow& r : rows)
            s += " " + r.key + "[" + std::to_string(r.b[0]) + "," + std::to_string(r.b[1]) + "," + std::to_string(r.b[2]) + "," + std::to_string(r.b[3]) + "]";
        s += " | ";
    }
    return s;
}

bool Texts::Load(FliIo::FileReader read, const std::string& chunk0) {
    FliIo::Container c;
    if (!c.Open(std::move(read), chunk0))
        return false;
    std::vector<u8> b;
    if (ReadPackage(c, "Game/Content/GameData/Life/GDSLifeText_Noun.uasset", b))
        LoadTexts(b, names);
    if (ReadPackage(c, "Game/Content/GameData/Chara/GDSCharaText_Noun.uasset", b))
        LoadTexts(b, names);
    if (ReadPackage(c, "Game/Content/GameData/Map/GDSMapText_Noun.uasset", b))
        LoadTexts(b, map_names, true);
    if (ReadPackage(c, "Game/Content/GameData/Chara/GDSCharaParameter.uasset", b))
        LoadCharaLife(b, chara_life);
    if (ReadPackage(c, "Game/Content/GameData/Item/GDSItemText_Noun.uasset", b))
        LoadTexts(b, item_names, false, "name_", Pick::ItemName);
    if (ReadPackage(c, "Game/Content/GameData/Quest/GDSQuestTitleText.uasset", b))
        LoadTexts(b, quest_names, false, "title_");
    if (ReadPackage(c, "Game/Content/GameData/Phase/GDSPhaseTitleText.uasset", b))
        LoadTexts(b, chapter_titles, false, "title_");
    if (ReadPackage(c, "Game/Content/GameData/menu/GDSMenuText.uasset", b))
        LoadTexts(b, status_names, false, "add_st_");
    // every area's GDSMapMinimap sheet ("Game/Content/GameData/Map/<area>/<area>_GDSMapMinimap.uasset")
    {
        std::vector<std::pair<std::string, std::uint32_t>> sheets;
        c.Walk([&](const std::string& path, std::uint32_t entry) {
            static const std::string dir = "/GameData/Map/", tail = "_GDSMapMinimap.uasset";
            const auto d = path.find(dir);
            if (d == std::string::npos || path.size() < tail.size() || path.compare(path.size() - tail.size(), tail.size(), tail) != 0)
                return;
            const auto s0 = d + dir.size(), s1 = path.find('/', s0);
            if (s1 != std::string::npos)
                sheets.push_back({path.substr(s0, s1 - s0), entry});
        });
        for (const auto& [area, entry] : sheets) {
            std::vector<MinimapRow> rows;
            if (c.Read(entry, b))
                LoadMinimapRows(b, rows);
            if (!rows.empty())
                minimap_sheets[area] = std::move(rows);
        }
    }
    std::memset(exp, 0, sizeof exp);
    if (ReadPackage(c, "Game/Content/GameData/Chara/GDSCharaLevelConfig.uasset", b))
        have_exp = LoadExp(b, exp);
    return !names.empty() || have_exp;
}

std::string Texts::LifeName(std::string_view id) const {
    const std::string key = id.starts_with("name_") ? std::string{id} : "name_" + std::string{id};
    const auto it = names.find(key);
    return it == names.end() ? std::string{} : it->second;
}

std::string Texts::CharaName(std::string_view id) const {
    if (id.starts_with("para_"))
        id.remove_prefix(5);
    if (id.starts_with("name_"))
        id.remove_prefix(5);
    const auto it = names.find("name_" + std::string{id});
    return it == names.end() ? std::string{} : it->second;
}

std::string Texts::CharaLife(std::string_view id) const {
    std::string key{id};
    if (!key.starts_with("para_"))
        key = "para_" + key;
    const auto it = chara_life.find(key);
    return it == chara_life.end() ? std::string{} : it->second;
}

std::string Texts::MapName(std::string_view id) const {
    if (map_names.empty())
        return {};
    std::string digits;
    for (char ch : id)
        if (ch >= '0' && ch <= '9')
            digits += ch;
    const std::string sid{id};
    std::string low = sid;
    for (char& ch : low)
        ch = static_cast<char>(std::tolower(static_cast<unsigned char>(ch)));
    std::string flat = low;
    flat.erase(std::remove(flat.begin(), flat.end(), '_'), flat.end());
    // area IDs carry six digits (Map_200000); a shorter run ("Untitled_0") would match unrelated rows such as "name_0"
    if (digits.size() < 6)
        digits.clear();
    std::vector<std::string> keys{"name_" + sid + "_000", "name_" + sid + "_001", "name_" + sid, "name_" + low, "name_" + flat};
    if (!digits.empty())
        keys.insert(keys.end(), {"name_" + digits, "name_map_" + digits});
    keys.insert(keys.end(), {"area_" + sid, "area_" + low, "mapname_" + sid});
    if (!digits.empty())
        keys.push_back("mapname_" + digits);
    keys.insert(keys.end(), {sid, low});
    for (const std::string& k : keys) {
        const auto it = map_names.find(k);
        if (it != map_names.end() && !it->second.empty())
            return it->second;
    }
    // any row whose key carries the area's digits ("..._000100") and reads like a name: the shortest key wins
    const std::string* best = nullptr;
    std::string out;
    if (!digits.empty())
        for (const auto& [k, v] : map_names)
            if (k.rfind("name_Map_" + digits, 0) == 0 && !v.empty() && (!best || k.size() < best->size()))
                best = &k, out = v;
    return out;
}

// rank r (GDSLicenseRankData row r) reads GDSLifeText_Noun name_life_rank_<r+1>
std::string Texts::LifeRankName(int rank) const {
    if (rank < 0 || rank > 98)
        return {};
    char key[32];
    std::snprintf(key, sizeof key, "name_life_rank_%04d", rank + 1);
    const auto it = names.find(key);
    return it == names.end() ? std::string{} : it->second;
}

std::string Texts::ItemName(std::string_view id) const {
    const std::string key = id.starts_with("name_") ? std::string{id} : "name_" + std::string{id};
    const auto it = item_names.find(key);
    return it == item_names.end() ? std::string{} : it->second;
}

std::string Texts::ChapterTitle(int chapter_no) const {
    if (chapter_no < 0 || chapter_no > 99)
        return {};
    char key[32];
    std::snprintf(key, sizeof key, "title_c%02d_0010", chapter_no);
    const auto it = chapter_titles.find(key);
    return it == chapter_titles.end() ? std::string{} : it->second;
}

std::string Texts::StatusEffectName(std::string_view id) const {
    const std::string key = id.starts_with("add_st_") ? std::string{id} : "add_st_" + std::string{id};
    const auto it = status_names.find(key);
    return it == status_names.end() ? std::string{} : it->second;
}

std::string Texts::QuestName(std::string_view id) const {
    if (id.starts_with("title_"))
        id.remove_prefix(6);
    for (const std::string& k : {"title_" + std::string{id}, "title_" + std::string{id} + "_01"}) {
        const auto it = quest_names.find(k);
        if (it != quest_names.end())
            return it->second;
    }
    return {};
}

std::string Texts::TableSample(std::string_view table, std::size_t n) const {
    const auto* m = table == "item" ? &item_names : table == "quest" ? &quest_names : table == "chapter" ? &chapter_titles : table == "status" ? &status_names : &names;
    std::string s;
    std::size_t i = 0;
    for (const auto& [k, v] : *m) {
        if (table == "rank" && !k.starts_with("name_life_rank_"))
            continue;
        if (i++ >= n)
            break;
        s += k + "=" + v + " | ";
    }
    return s;
}

std::string Texts::MapKeysSample(std::size_t n) const {
    std::string s;
    std::size_t i = 0;
    for (const auto& [k, v] : map_names) {
        if (i++ >= n)
            break;
        s += k + "=" + v + " | ";
    }
    return s;
}

std::uint64_t Texts::ExpForLevel(ExpKind, int level) const {
    return have_exp && level >= 1 && level <= 100 ? exp[level] : 0;
}

std::uint64_t Texts::ExpToNext(ExpKind kind, int level) const {
    return have_exp && level >= 1 && level < 100 ? ExpForLevel(kind, level + 1) - ExpForLevel(kind, level) : 0;
}

} // namespace FliText
