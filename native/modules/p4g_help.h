// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
// The game's own descriptions, read from the player's romfs. data_e.cpk -> init.bin ->
// init/datMsg.pak holds one Atlus MSG1 message table per item page plus skills and requests;
// event/cmm.bin holds the Social Link lines. Message n describes entry n of its page.
// MSG1: "MSG1" at +8, dialog count at +0x18, {u32 kind, u32 offset} per dialog from +0x20 (offsets
// from +0x20). A message: name[24], u16 pages, u16 speaker, u32 page offsets, text ended by 0.
#include "core/mods/modules/dsmod_module_sdk.h"
#include "p4g_text.h"
#include "p5r_romfs_assets.h"
#include <array>
#include <cstring>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace p4g_help {

inline bool ParseMsg(std::span<const uint8_t> b, bool russian, std::vector<std::string>& out) {
    auto u32 = [&](size_t at) { return uint32_t(b[at] | b[at + 1] << 8 | b[at + 2] << 16 | uint32_t(b[at + 3]) << 24); };
    out.clear();
    if (b.size() < 0x20 || std::memcmp(&b[8], "MSG1", 4)) return false;
    const uint32_t count = u32(0x18);
    if (count > 4096 || b.size() < 0x20 + size_t(count) * 8) return false;
    for (uint32_t i = 0; i < count; ++i) {
        std::string text;
        const uint32_t kind = u32(0x20 + 8 * i);
        const size_t at = size_t(u32(0x24 + 8 * i)) + 0x20;
        if (kind == 0 && at <= b.size() && b.size() - at >= 32 && (b[at + 24] | b[at + 25] << 8) >= 1) {
            const size_t from = size_t(u32(at + 28)) + 0x20;
            if (from < b.size()) text = p4g_text::Decode(b.subspan(from), russian, true);
        }
        while (text.ends_with(' ')) text.pop_back();
        if (p4g_text::Placeholder(text)) text.clear();
        out.push_back(std::move(text));
    }
    return true;
}

struct Tables {
    std::array<std::vector<std::string>, 10> items; // by item page (ID / 256)
    std::vector<std::string> skills, quests, links;
    std::vector<uint16_t> link_lines;               // 12 per link: ranks 1..10, reversed, broken

    static std::string Pick(const std::vector<std::string>& t, int n) { return n >= 0 && size_t(n) < t.size() ? t[size_t(n)] : std::string{}; }
    std::string Item(int id) const { return id >= 0 && id < 2560 ? Pick(items[size_t(id) / 256], id % 256) : std::string{}; }
    std::string Skill(int id) const { return Pick(skills, id); }
    std::string Quest(int id) const { return Pick(quests, id); }
    std::string Link(int id, int rank, int status) const {
        const int column = status == 3 ? 11 : status == 2 ? 10 : rank - 1;
        const size_t at = size_t(id) * 12 + size_t(column);
        return id < 0 || column < 0 || column > 11 || at >= link_lines.size() ? std::string{} : Pick(links, link_lines[at]);
    }
};

inline bool Read(const EdenDsmodHostApi& host, bool russian, Tables& out) {
    if (!host.read_romfs) return false;
    p5r_assets::Cpk cpk;
    p5r_assets::Cpk::Entry entry;
    std::vector<uint8_t> init;
    std::vector<p5r_assets::PakEntry> members, messages, cmm;
    if (!cpk.Open(p5r_assets::HostReader(host), "data_e.cpk") || !cpk.Find("init.bin", entry) ||
        entry.extract > (size_t(64) << 20) || !cpk.ReadEntry(entry, init) || !p5r_assets::ParsePak(init, members))
        return false;
    if (const auto pak = p5r_assets::PakFind(members, "init/datMsg.pak"); !pak.empty() && p5r_assets::ParsePak(pak, messages)) {
        static constexpr const char* pages[]{"datWeaponHelp.bmd", "datArmorHelp.bmd", "datAccessoryHelp.bmd", "datItemHelp.bmd",
            "datEventItemHelp.bmd", "datMaterialHelp.bmd", "datSkillCardHelp.bmd", "datDressHelp.bmd", "datItem2Help.bmd", "datWeapon2Help.bmd"};
        for (size_t i = 0; i < 10; ++i) ParseMsg(p5r_assets::PakFind(messages, pages[i]), russian, out.items[i]);
        ParseMsg(p5r_assets::PakFind(messages, "datSkillHelp.bmd"), russian, out.skills);
        ParseMsg(p5r_assets::PakFind(messages, "datQuestHelp.bmd"), russian, out.quests);
    }
    if (const auto pak = p5r_assets::PakFind(members, "event/cmm.bin"); !pak.empty() && p5r_assets::ParsePak(pak, cmm)) {
        const auto lines = p5r_assets::PakFind(cmm, "cmmHelp.dat");
        if (lines.size() >= 8 + 35 * 24 && ParseMsg(p5r_assets::PakFind(cmm, "cmmHelp.bmd"), russian, out.links))
            for (size_t i = 0; i < 35 * 12; ++i) out.link_lines.push_back(uint16_t(lines[8 + i * 2] | lines[9 + i * 2] << 8));
    }
    return true;
}

} // namespace p4g_help
