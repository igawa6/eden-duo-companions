// SPDX-FileCopyrightText: Copyright 2026 Eden DSMod fork
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "totk_assets.h"

#include <cstdint>
#include <cstring>
#include <span>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

namespace totk_msbt {

struct LocaleTexts {
    std::string lang_code;
    bool loaded{false};
    std::unordered_map<std::string, std::string> item_names;
    std::unordered_map<std::string, std::string> item_descs;
    std::unordered_map<std::string, std::string> pb_names;
    std::unordered_map<std::string, std::string> quest_names;
    std::unordered_map<std::string, std::string> quest_descs;
    std::unordered_map<std::string, std::string> marker_names;
    std::unordered_map<std::string, std::string> marker_subs;
    std::unordered_map<std::string, std::string> buff_names;
    std::unordered_map<std::string, std::string> cook_effect_names;

    void Clear() {
        lang_code.clear();
        loaded = false;
        item_names.clear();
        item_descs.clear();
        pb_names.clear();
        quest_names.clear();
        quest_descs.clear();
        marker_names.clear();
        marker_subs.clear();
        buff_names.clear();
        cook_effect_names.clear();
    }
};

inline void AppendUtf8(std::string& out, uint32_t cp) {
    if (cp < 0x80) {
        out.push_back(static_cast<char>(cp));
    } else if (cp < 0x800) {
        out.push_back(static_cast<char>(0xC0 | (cp >> 6)));
        out.push_back(static_cast<char>(0x80 | (cp & 0x3F)));
    } else if (cp < 0x10000) {
        out.push_back(static_cast<char>(0xE0 | (cp >> 12)));
        out.push_back(static_cast<char>(0x80 | ((cp >> 6) & 0x3F)));
        out.push_back(static_cast<char>(0x80 | (cp & 0x3F)));
    } else {
        out.push_back(static_cast<char>(0xF0 | (cp >> 18)));
        out.push_back(static_cast<char>(0x80 | ((cp >> 12) & 0x3F)));
        out.push_back(static_cast<char>(0x80 | ((cp >> 6) & 0x3F)));
        out.push_back(static_cast<char>(0x80 | (cp & 0x3F)));
    }
}

template <typename Fn>
inline void ParseMsbt(std::span<const uint8_t> data, Fn&& on_entry) {
    if (data.size() < 0x20 || std::memcmp(data.data(), "MsgStdBn", 8) != 0) return;
    const bool le = (data[8] == 0xFF && data[9] == 0xFE);
    auto r16 = [&](size_t off) -> uint16_t {
        if (off + 2 > data.size()) return 0;
        return le ? static_cast<uint16_t>(data[off] | (data[off + 1] << 8))
                  : static_cast<uint16_t>((data[off] << 8) | data[off + 1]);
    };
    auto r32 = [&](size_t off) -> uint32_t {
        if (off + 4 > data.size()) return 0;
        return le ? (static_cast<uint32_t>(data[off]) | (static_cast<uint32_t>(data[off + 1]) << 8) |
                     (static_cast<uint32_t>(data[off + 2]) << 16) | (static_cast<uint32_t>(data[off + 3]) << 24))
                  : ((static_cast<uint32_t>(data[off]) << 24) | (static_cast<uint32_t>(data[off + 1]) << 16) |
                     (static_cast<uint32_t>(data[off + 2]) << 8) | static_cast<uint32_t>(data[off + 3]));
    };

    size_t lbl_off = 0, lbl_sz = 0;
    size_t txt_off = 0, txt_sz = 0;
    size_t pos = 0x20;
    while (pos + 16 <= data.size()) {
        const uint32_t sz = r32(pos + 4);
        const size_t body = pos + 16;
        if (body + sz > data.size()) break;
        if (std::memcmp(data.data() + pos, "LBL1", 4) == 0) {
            lbl_off = body;
            lbl_sz = sz;
        } else if (std::memcmp(data.data() + pos, "TXT2", 4) == 0) {
            txt_off = body;
            txt_sz = sz;
        }
        pos = body + ((static_cast<size_t>(sz) + 15) & ~size_t(15));
    }
    if (!lbl_off || !txt_off || txt_sz < 4 || lbl_sz < 4) return;

    const uint32_t txt_cnt = r32(txt_off);
    if (txt_cnt == 0 || txt_cnt > 100000 || txt_off + 4 + txt_cnt * 4 > data.size()) return;
    std::vector<std::string> strings(txt_cnt);
    for (uint32_t i = 0; i < txt_cnt; ++i) {
        const uint32_t s_rel = r32(txt_off + 4 + i * 4);
        const uint32_t e_rel = (i + 1 < txt_cnt) ? r32(txt_off + 4 + (i + 1) * 4) : static_cast<uint32_t>(txt_sz);
        if (s_rel >= e_rel || txt_off + e_rel > data.size()) continue;
        std::string out;
        size_t p = txt_off + s_rel;
        const size_t end = txt_off + e_rel;
        while (p + 2 <= end) {
            const uint16_t ch = r16(p);
            p += 2;
            if (ch == 0) break;
            if (ch == 0x000E) {
                if (p + 6 <= end) {
                    const uint16_t psz = r16(p + 4);
                    p += 6 + psz;
                } else {
                    break;
                }
            } else if (ch == 0x000F) {
                p += 4;
            } else if (ch >= 0xD800 && ch <= 0xDBFF && p + 2 <= end) {
                const uint16_t ch2 = r16(p);
                if (ch2 >= 0xDC00 && ch2 <= 0xDFFF) {
                    p += 2;
                    const uint32_t cp = 0x10000 + (((ch - 0xD800) << 10) | (ch2 - 0xDC00));
                    AppendUtf8(out, cp);
                }
            } else {
                AppendUtf8(out, ch);
            }
        }
        while (!out.empty() && (out.back() == ' ' || out.back() == '\n' || out.back() == '\r')) out.pop_back();
        strings[i] = std::move(out);
    }

    const uint32_t buckets = r32(lbl_off);
    if (buckets > 4096 || lbl_off + 4 + buckets * 8 > data.size()) return;
    for (uint32_t b = 0; b < buckets; ++b) {
        const uint32_t cnt = r32(lbl_off + 4 + b * 8);
        const uint32_t rel = r32(lbl_off + 8 + b * 8);
        size_t cur = lbl_off + rel;
        for (uint32_t e = 0; e < cnt; ++e) {
            if (cur >= lbl_off + lbl_sz) break;
            const uint8_t nlen = data[cur];
            if (cur + 1 + nlen + 4 > lbl_off + lbl_sz) break;
            const std::string_view label(reinterpret_cast<const char*>(data.data() + cur + 1), nlen);
            const uint32_t idx = r32(cur + 1 + nlen);
            cur += 5 + nlen;
            if (idx < strings.size() && !strings[idx].empty()) {
                on_entry(label, strings[idx]);
            }
        }
    }
}

inline bool LoadMalsLocale(const totk_assets::RomfsReader& read, const char* lang_code, LocaleTexts& out) {
    if (!read || !lang_code || !lang_code[0]) return false;
    if (out.loaded && out.lang_code == lang_code) return true;
    out.Clear();

    static constexpr const char* kVers[] = {"143", "142", "141", "140", "130", "121", "120", "112", "111", "110", "100"};
    bool ok = false;
    for (const char* ver : kVers) {
        const std::string path = std::string("Mals/") + lang_code + ".Product." + ver + ".sarc.zs";
        ok = totk_assets::WalkSarcArchive(read, path, [&](std::string_view name, std::span<const uint8_t> bytes) {
            const bool is_pb = (name == "ActorMsg/PictureBook.msbt");
            const bool is_actor = (!is_pb && name.starts_with("ActorMsg/") && name.ends_with(".msbt"));
            const bool is_ch = (name.starts_with("ChallengeMsg/Info_") && name.ends_with(".msbt") && name.size() > 23);
            const bool is_loc = (name == "StaticMsg/LocationMarker.msbt" || name == "StaticMsg/Dungeon.msbt" ||
                                 name == "LocationMsg/Location.msbt" || name == "LocationMsg/Dungeon.msbt");
            const bool is_buff = (name == "StaticMsg/Buff.msbt");
            const bool is_cook_eff = (name == "StaticMsg/CookEffect.msbt");
            if (!is_actor && !is_pb && !is_ch && !is_loc && !is_buff && !is_cook_eff) return;

            std::string ch_qid;
            std::string ch_order, ch_step, ch_complete;
            if (is_ch) {
                ch_qid = std::string(name.substr(18, name.size() - 23));
            }

            ParseMsbt(bytes, [&](std::string_view label, const std::string& val) {
                if (is_actor) {
                    if (label.ends_with("_Name")) {
                        out.item_names.emplace(std::string(label.substr(0, label.size() - 5)), val);
                    } else if (label.ends_with("_Caption") || label.ends_with("_Desc")) {
                        const size_t suf = label.ends_with("_Caption") ? 8 : 5;
                        out.item_descs.emplace(std::string(label.substr(0, label.size() - suf)), val);
                    }
                } else if (is_pb) {
                    if (label.ends_with("_Name")) {
                        out.pb_names.emplace(std::string(label.substr(0, label.size() - 5)), val);
                    }
                } else if (is_ch) {
                    if (label == "Name") {
                        out.quest_names.emplace(ch_qid, val);
                    } else if (label == "Order") {
                        if (ch_order.empty()) ch_order = val;
                    } else if (label == "Complete") {
                        if (ch_complete.empty()) ch_complete = val;
                    } else if (ch_step.empty()) {
                        ch_step = val;
                    }
                } else if (is_loc) {
                    if (label.ends_with("_sub") || label.ends_with("_Sub")) {
                        out.marker_subs.emplace(std::string(label.substr(0, label.size() - 4)), val);
                    } else if (label.ends_with("_Desc")) {
                        out.marker_subs.emplace(std::string(label.substr(0, label.size() - 5)), val);
                    } else {
                        std::string k(label);
                        if (label.ends_with("_Name")) k = std::string(label.substr(0, label.size() - 5));
                        out.marker_names.emplace(std::move(k), val);
                    }
                } else if (is_buff) {
                    out.buff_names.emplace(std::string(label), val);
                } else if (is_cook_eff) {
                    if (label.ends_with("_Name")) {
                        out.cook_effect_names.emplace(std::string(label.substr(0, label.size() - 5)), val);
                    }
                }
            });

            if (is_ch) {
                if (!ch_order.empty()) {
                    out.quest_descs.emplace(ch_qid, std::move(ch_order));
                } else if (!ch_step.empty()) {
                    out.quest_descs.emplace(ch_qid, std::move(ch_step));
                } else if (!ch_complete.empty()) {
                    out.quest_descs.emplace(ch_qid, std::move(ch_complete));
                }
            }
        });
        if (ok) break;
    }
    if (ok) {
        out.lang_code = lang_code;
        out.loaded = true;
    }
    return ok;
}

} // namespace totk_msbt
