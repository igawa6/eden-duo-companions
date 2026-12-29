// SPDX-FileCopyrightText: Copyright 2026 Sickops
// SPDX-License-Identifier: GPL-3.0-or-later

#include "hades1_sjson.h"

#include <algorithm>
#include <cctype>
#include <cstdint>
#include <vector>

namespace Hades1 {
namespace {

std::string ReadRomfsAll(const EdenDsmodHostApi& host, const char* path,
                         std::size_t max_bytes = 4 * 1024 * 1024) {
    if (!host.read_romfs || !path)
        return {};
    std::string out;
    std::vector<char> chunk(65536);
    std::uint64_t offset = 0;
    while (out.size() < max_bytes) {
        const std::size_t got =
            host.read_romfs(host.userdata, path, offset, chunk.data(), chunk.size());
        if (got == 0)
            break;
        out.append(chunk.data(), got);
        offset += got;
        if (got < chunk.size())
            break;
    }
    return out;
}

void SkipWsAndComments(std::string_view s, std::size_t& i) {
    while (i < s.size()) {
        if (std::isspace(static_cast<unsigned char>(s[i]))) {
            ++i;
        } else if (i + 1 < s.size() && s[i] == '/' && s[i + 1] == '/') {
            i += 2;
            while (i < s.size() && s[i] != '\n')
                ++i;
        } else if (i + 1 < s.size() && s[i] == '/' && s[i + 1] == '*') {
            i += 2;
            while (i + 1 < s.size() && !(s[i] == '*' && s[i + 1] == '/'))
                ++i;
            i = std::min(s.size(), i + 2);
        } else {
            break;
        }
    }
}

std::string ParseQuotedString(std::string_view s, std::size_t& i) {
    if (i >= s.size() || s[i] != '"')
        return {};
    if (i + 2 < s.size() && s[i + 1] == '"' && s[i + 2] == '"') {
        i += 3;
        std::size_t end = s.find("\"\"\"", i);
        // A text that itself ends with a quote closes with """" (or more): the delimiter is the
        // last three, else the extra quote starts a bogus string and shifts the rest of the file.
        while (end != std::string_view::npos && end + 3 < s.size() && s[end + 3] == '"')
            ++end;
        std::string out;
        if (end == std::string_view::npos) {
            out.assign(s.substr(i));
            i = s.size();
        } else {
            out.assign(s.substr(i, end - i));
            i = end + 3;
        }
        return out;
    }
    ++i;
    std::string out;
    while (i < s.size() && s[i] != '"') {
        if (s[i] == '\\' && i + 1 < s.size()) {
            const char esc = s[i + 1];
            if (esc == 'n')
                out.push_back('\n');
            else if (esc == 'r')
                ;
            else if (esc == 't')
                out.push_back(' ');
            else
                out.push_back(esc);
            i += 2;
        } else {
            out.push_back(s[i]);
            ++i;
        }
    }
    if (i < s.size() && s[i] == '"')
        ++i;
    return out;
}

} // namespace

namespace {
std::string CleanTextInternal(
    std::string_view raw,
    const std::unordered_map<std::string, TextEntry>* entries,
    int depth,
    bool is_fr) {
    static constexpr std::pair<std::string_view, std::string_view> kKeywordsFr[]{
        {"AttackSet", "Attaques"},
        {"SpecialSet", "Techniques"},
        {"CastSet", "Glyphes"},
        {"AttackEX", "Attaque Omega"},
        {"SpecialEX", "Technique Omega"},
        {"CastEX", "Glyphe Omega"},
        {"Attack", "Attaque"},
        {"Special", "Technique"},
        {"Cast", "Glyphe"},
        {"DashStrike", "Assaut"},
        {"Dash", "Elan"},
        {"Sprint", "Ruee"},
        {"Echo", "Charge"},
        {"Spell", "Malefice"},
        {"Hold", "Canalisation"},
        {"Mana", "Magie"},
        {"Health", "Vie"},
        {"Crit", "Critique"},
        {"Armor", "Armure"},
        {"Root", "Entrave"},
        {"Chill", "Gel"},
        {"Burn", "Brulure"},
        {"Bolt", "Foudre"},
        {"Knockback", "Projection"},
        {"Weak", "Affaibli"},
        {"Slip", "Glissade"},
        {"Status", "Malus"},
        {"Omega", "Omega"},
        {"EncounterPlural", "Combats"},
        {"Encounter", "Combat"},
        {"InvulnerableAlt", "Invulnerable"},
        {"GodBoonPlural", "Bienfaits"},
        {"KeepsakeAlt", "Souvenir"},
    };
    static constexpr std::pair<std::string_view, std::string_view> kKeywordsEn[]{
        {"AttackSet", "Attacks"},
        {"SpecialSet", "Specials"},
        {"CastSet", "Casts"},
        {"AttackEX", "Omega Attack"},
        {"SpecialEX", "Omega Special"},
        {"CastEX", "Omega Cast"},
        {"Attack", "Attack"},
        {"Special", "Special"},
        {"Cast", "Cast"},
        {"DashStrike", "Dash-Strike"},
        {"Dash", "Dash"},
        {"Sprint", "Sprint"},
        {"Echo", "Hex"},
        {"Spell", "Hex"},
        {"Hold", "Hold"},
        {"Mana", "Magick"},
        {"Health", "Health"},
        {"Crit", "Crit"},
        {"Armor", "Armor"},
        {"Root", "Root"},
        {"Chill", "Freeze"},
        {"Burn", "Scorch"},
        {"Bolt", "Blitz"},
        {"Knockback", "Knockback"},
        {"Weak", "Weak"},
        {"Slip", "Slip"},
        {"Status", "Curse"},
        {"Omega", "Omega"},
        {"EncounterPlural", "Encounters"},
        {"Encounter", "Encounter"},
        {"InvulnerableAlt", "Impervious"},
        {"GodBoonPlural", "Boons"},
        {"KeepsakeAlt", "Keepsake"},
    };
    auto append_clean = [](std::string& out, bool& last_space, std::string_view piece) {
        for (char c : piece) {
            if (c == '\n' || c == '\r' || c == '\t' || c == ' ') {
                if (!last_space) {
                    out.push_back(' ');
                    last_space = true;
                }
            } else {
                out.push_back(c);
                last_space = false;
            }
        }
    };

    std::string out;
    out.reserve(raw.size());
    bool last_space = true;
    bool after_bracket = false;
    for (std::size_t i = 0; i < raw.size(); ++i) {
        if (raw[i] == '[') {
            after_bracket = false;
            continue;
        }
        if (raw[i] == ']') {
            after_bracket = true;
            continue;
        }
        if (raw[i] == '{') {
            const std::size_t close = raw.find('}', i + 1);
            if (close != std::string_view::npos) {
                const std::string_view tag = raw.substr(i + 1, close - i - 1);
                if (tag.starts_with("$Keywords.")) {
                    const bool skip_tooltip = after_bracket;
                    after_bracket = false;
                    if (!skip_tooltip) {
                        const std::string_view kw = tag.substr(10);
                        std::string resolved;
                        if (entries && depth < 2) {
                            std::string cur(kw);
                            for (int inh = 0; inh < 4; ++inh) {
                                auto it = entries->find(cur);
                                if (it == entries->end())
                                    break;
                                if (!it->second.display_name.empty()) {
                                    resolved = CleanTextInternal(it->second.display_name, entries,
                                                                 depth + 1, is_fr);
                                    break;
                                }
                                if (it->second.inherit.empty())
                                    break;
                                cur = it->second.inherit;
                            }
                        }
                        if (!resolved.empty()) {
                            append_clean(out, last_space, resolved);
                        } else if (is_fr) {
                            for (const auto& [k, v] : kKeywordsFr) {
                                if (kw == k) {
                                    append_clean(out, last_space, v);
                                    break;
                                }
                            }
                        } else {
                            for (const auto& [k, v] : kKeywordsEn) {
                                if (kw == k) {
                                    append_clean(out, last_space, v);
                                    break;
                                }
                            }
                        }
                    }
                } else if (tag.starts_with("!Icons.")) {
                    after_bracket = false;
                    auto append_icon_word = [&](std::string_view word) {
                        if (!out.empty() && !last_space &&
                            (std::isdigit(static_cast<unsigned char>(out.back())) || out.back() == '%')) {
                            out.push_back(' ');
                            last_space = true;
                        }
                        append_clean(out, last_space, word);
                    };
                    if (tag.find("Omega") != std::string_view::npos) {
                        append_icon_word("Omega");
                    } else if (tag.find("Health") != std::string_view::npos) {
                        append_icon_word(is_fr ? "Vie" : "Health");
                    } else if (tag.find("Mana") != std::string_view::npos) {
                        append_icon_word(is_fr ? "Magie" : "Magick");
                    } else if (tag.find("Currency") != std::string_view::npos) {
                        append_icon_word(is_fr ? "Oboles" : "Gold");
                    } else if (tag.find("ShrinePoint") != std::string_view::npos) {
                        append_icon_word(is_fr ? "Terreur" : "Fear");
                    } else if (tag.find("ObjectiveSeparator") != std::string_view::npos) {
                        append_clean(out, last_space, " : ");
                    }
                }
                i = close;
                continue;
            }
        }
        const char c = raw[i];
        if (c == '\n' || c == '\r' || c == '\t' || c == ' ') {
            if (!last_space) {
                out.push_back(' ');
                last_space = true;
            }
        } else {
            after_bracket = false;
            out.push_back(c);
            last_space = false;
        }
    }
    if (!out.empty() && out.back() == ' ')
        out.pop_back();
    return out;
}
} // namespace

std::string SjsonCatalog::CleanText(std::string_view raw) {
    return CleanTextInternal(raw, nullptr, 0, false);
}

std::string SjsonCatalog::Clean(std::string_view raw) const {
    return CleanTextInternal(raw, &entries_, 0, loaded_lang_.starts_with("fr"));
}

bool SjsonCatalog::LoadFile(const EdenDsmodHostApi& host, const char* path) {
    const std::string data = ReadRomfsAll(host, path);
    if (data.empty())
        return false;
    ParseSjson(data);
    return true;
}

void SjsonCatalog::ParseSjson(std::string_view s) {
    // Parse flat array of { Id = "..." DisplayName = "..." Description = "..." } objects.
    std::size_t i = 0;
    int depth = 0;
    std::string cur_id;
    TextEntry cur_entry;
    bool in_item = false;

    auto flush = [&]() {
        if (!cur_id.empty() && (!cur_entry.display_name.empty() || !cur_entry.description.empty() ||
                                !cur_entry.inherit.empty())) {
            auto& slot = entries_[cur_id];
            if (!cur_entry.display_name.empty())
                slot.display_name = std::move(cur_entry.display_name);
            if (!cur_entry.description.empty())
                slot.description = std::move(cur_entry.description);
            if (!cur_entry.inherit.empty())
                slot.inherit = std::move(cur_entry.inherit);
        }
        cur_id.clear();
        cur_entry = {};
    };

    while (i < s.size()) {
        SkipWsAndComments(s, i);
        if (i >= s.size())
            break;

        const char c = s[i];
        if (c == '{') {
            ++depth;
            if (depth == 2) {
                in_item = true;
                cur_id.clear();
                cur_entry = {};
            }
            ++i;
            continue;
        }
        if (c == '}') {
            if (depth == 2 && in_item) {
                flush();
                in_item = false;
            }
            if (depth > 0)
                --depth;
            ++i;
            continue;
        }
        if (c == '"') {
            ParseQuotedString(s, i);
            continue;
        }
        if (in_item && depth == 2 && (std::isalpha(static_cast<unsigned char>(c)) || c == '_')) {
            const std::size_t kstart = i;
            while (i < s.size() &&
                   (std::isalnum(static_cast<unsigned char>(s[i])) || s[i] == '_')) {
                ++i;
            }
            const std::string_view key = s.substr(kstart, i - kstart);
            SkipWsAndComments(s, i);
            if (i < s.size() && s[i] == '=') {
                ++i;
                SkipWsAndComments(s, i);
                if (i < s.size() && s[i] == '"') {
                    std::string val = ParseQuotedString(s, i);
                    if (key == "Id")
                        cur_id = std::move(val);
                    else if (key == "DisplayName")
                        cur_entry.display_name = std::move(val);
                    else if (key == "Description")
                        cur_entry.description = std::move(val);
                    else if (key == "InheritFrom")
                        cur_entry.inherit = std::move(val);
                }
            }
            continue;
        }
        ++i;
    }
}

void SjsonCatalog::LoadFromRomfs(const EdenDsmodHostApi& host, std::string_view lang,
                                 std::string_view root) {
    if (!host.read_romfs)
        return;
    const std::string target_lang = lang.empty() ? std::string("en") : std::string(lang);
    if (loaded_ && loaded_lang_ == target_lang)
        return;

    entries_.clear();
    loaded_ = false;

    static constexpr const char* kBases[5]{
        "TraitText",
        "CodexText",
        "HelpText",
        "ScreenText",
        "_BountyData",
    };

    bool any = false;
    // Load English first as base fallback, then overlay the active game language so every
    // localized entry wins while missing keys still resolve cleanly.
    for (int i = 0; i < 5; ++i) {
        std::string en_path = std::string(root) + "Game/Text/en/" + std::string(kBases[i]) + ".en.sjson";
        if (LoadFile(host, en_path.c_str()))
            any = true;
    }
    if (target_lang != "en") {
        for (int i = 0; i < 5; ++i) {
            std::string l_path = std::string(root) + "Game/Text/" + target_lang + "/" + std::string(kBases[i]) + "." +
                                 target_lang + ".sjson";
            if (LoadFile(host, l_path.c_str()))
                any = true;
        }
    }
    if (any) {
        loaded_ = true;
        loaded_lang_ = target_lang;
        ResolveEntries();
    } else {
        loaded_ = false;
    }
}

void SjsonCatalog::ResolveEntries() {
    const bool is_fr = loaded_lang_.starts_with("fr");
    for (auto& [id, e] : entries_) {
        if (!e.display_name.empty())
            e.display_name = CleanTextInternal(e.display_name, &entries_, 0, is_fr);
        if (!e.description.empty()) {
            e.raw_description = e.description;
            e.description = CleanTextInternal(e.description, &entries_, 0, is_fr);
        }
    }
}

const TextEntry* SjsonCatalog::Find(std::string_view id) const {
    auto it = entries_.find(std::string(id));
    return it == entries_.end() ? nullptr : &it->second;
}

std::string SjsonCatalog::NameOr(std::string_view id) const {
    // Text entries can be nameless and declare `InheritFrom = "<ParentId>"` (the Arcana cards in
    // TraitText.fr.sjson are exactly that): follow the chain, and return the raw id when nothing
    // in it carries a DisplayName.
    std::string cur(id);
    for (int depth = 0; depth < 6; ++depth) {
        const auto* e = Find(cur);
        if (e == nullptr)
            break;
        if (!e->display_name.empty())
            return e->display_name;
        if (e->inherit.empty())
            break;
        cur = e->inherit;
    }
    return std::string(id);
}

std::string SjsonCatalog::DescOr(std::string_view id) const {
    std::string cur(id);
    for (int depth = 0; depth < 6; ++depth) {
        const auto* e = Find(cur);
        if (e == nullptr)
            break;
        if (!e->description.empty())
            return e->description;
        if (e->inherit.empty())
            break;
        cur = e->inherit;
    }
    return {};
}

std::string SjsonCatalog::FormatDescription(
    std::string_view id,
    const std::function<std::string(std::string_view key)>& lookup) const {
    std::string cur(id);
    std::string raw;
    for (int depth = 0; depth < 6; ++depth) {
        const auto* e = Find(cur);
        if (e == nullptr)
            break;
        if (!e->raw_description.empty()) {
            raw = e->raw_description;
            break;
        }
        if (!e->description.empty())
            return e->description;
        if (e->inherit.empty())
            break;
        cur = e->inherit;
    }
    if (raw.empty())
        return {};
    if (!lookup)
        return CleanTextInternal(raw, &entries_, 0, loaded_lang_.starts_with("fr"));

    std::string expanded;
    expanded.reserve(raw.size());
    for (std::size_t i = 0; i < raw.size(); ++i) {
        if (raw[i] == '{') {
            const auto close = raw.find('}', i + 1);
            if (close != std::string::npos) {
                const std::string_view tag(raw.data() + i + 1, close - (i + 1));
                if (tag.starts_with("$TooltipData.")) {
                    std::string_view k = tag.substr(13);
                    if (k.starts_with("ExtractData."))
                        k = k.substr(12);
                    std::string rep = lookup(k);
                    if (!rep.empty()) {
                        expanded += rep;
                        i = close;
                        continue;
                    }
                } else if (tag.starts_with("$")) {
                    std::string rep = lookup(tag);
                    if (!rep.empty()) {
                        expanded += rep;
                        i = close;
                        continue;
                    }
                }
            }
        }
        expanded.push_back(raw[i]);
    }
    return CleanTextInternal(expanded, &entries_, 0, loaded_lang_.starts_with("fr"));
}

} // namespace Hades1
