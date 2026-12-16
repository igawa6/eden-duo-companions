// SPDX-FileCopyrightText: Copyright 2026 Fab
// SPDX-License-Identifier: GPL-3.0-or-later
// The Missions section's pictures: the list's frame with its picked tab, the tabs' names, the mission rows (their cloud
// or the clear stamp, name and "new" mark), the empty list's word, and the picked mission's info on the bar (its cloud
// and title over the dots, its outline, the hints with the destination, the rewards or the game's "???", the expiry pill
// and the clear stamp), laid out as the section's design (four rows of five).
#include <algorithm>
#include <charconv>
#include <cmath>

#include "mlb_assets.h"
#include "mlb_challenge_art.h"
#include "mlb_mission_art.h"

namespace MlbAssets {
namespace {

using MlbArt::Rgba;
using u32 = std::uint32_t;
namespace M = MlbMissionArt;

const std::string Icons = "Common/Textures/UiTX_Icon";
constexpr Rgba Cream{0xFA, 0xF9, 0xC8}, White{0xFF, 0xFF, 0xFF}, Dots{0xA8, 0x78, 0x68}, Ink{0x4F, 0x39, 0x26}, TabInk{0x5B, 0x1E, 0x0A},
               TabLight{0xFF, 0xFC, 0xDC}, Limited{0xE8, 0x3A, 0x4C};
// the info's columns on the bar's picture (InfoW x InfoH, at the manifest's MISSION_INFO): title and outline, hints, rewards
constexpr float LeftX = 20, LeftW = 532, HintsX = 572, HintsW = 380, RewardsX = 970, RewardsW = 210, CaptionY = 16, CaptionH = 37;
constexpr float TitleBase = 48, DotsY = 72, OutlineBase = 120, Pitch = 40, DestBase = 98, HintBase = 138;

std::string_view Next(std::string_view& rest) {
    const auto slash = rest.find('/');
    const std::string_view part = rest.substr(0, slash);
    rest = slash == std::string_view::npos ? std::string_view{} : rest.substr(slash + 1);
    return part;
}

int Number(std::string_view s) {
    int v = -1;
    std::from_chars(s.data(), s.data() + s.size(), v);
    return v;
}

std::vector<std::string> Lines(std::string_view s) {
    std::vector<std::string> out;
    for (std::size_t at = 0;;) {
        const std::size_t nl = s.find('\n', at);
        std::string_view line = s.substr(at, nl == std::string_view::npos ? std::string_view::npos : nl - at);
        if (line.ends_with('\r'))
            line.remove_suffix(1);
        out.emplace_back(line);
        if (nl == std::string_view::npos)
            return out;
        at = nl + 1;
    }
}

// the clear stamp with the game's word in a language (GraphicFontLocalize Clear_Stamp)
std::string StampSuffix(std::string_view culture) {
    for (const std::string_view c : {"de", "es", "fr", "it", "nl"})
        if (culture.starts_with(c))
            return "_" + std::string{c};
    return culture == "pt-BR" ? "_pt" : "";
}

Image Fit(const Image& img, float room) {
    return img.w > room ? MlbArt::Scale(img, static_cast<u32>(room), img.h) : img;
}

// an island's name (GetIslandTipsByLabel): Island_NNN by its number, the ship is Shipshape Island
std::string IslandNameKey(std::string_view island) {
    const std::string_view digits = island.starts_with("Island_") ? island.substr(7) : std::string_view{};
    if (digits == "ship")
        return "MES_COM_LAND_NAME_001";
    return digits.size() == 3 && std::all_of(digits.begin(), digits.end(), [](char c) { return c >= '0' && c <= '9'; })
               ? "MES_COM_LAND_NAME_" + std::string{digits}
               : std::string{};
}

} // namespace

std::shared_ptr<const SubQuestTable> Store::SubQuestData() {
    {
        std::scoped_lock lock{items_mutex};
        if (subquests)
            return subquests;
    }
    auto t = std::make_shared<SubQuestTable>();
    if (const auto p = Package("Vermillion/Content/BP/SubQuest/Data/SubQuestData.uasset"))
        t->rows = MlbTables::SubQuestRows(*p);
    for (std::size_t i = 0; i < t->rows.size(); ++i) {
        t->by_label.emplace(t->rows[i].label, i);
        t->by_category[t->rows[i].category].push_back(i);
    }
    std::scoped_lock lock{items_mutex};
    if (!t->rows.empty())
        subquests = t;
    return t;
}

std::optional<Image> Store::MakeMission(std::string_view key) {
    std::string_view rest = key;
    const std::string_view part = Next(rest);
    const auto px_for = [&](std::string_view face, float cap) { return cap * 100 / CapHeight(face, 100); };
    const auto cell = [&](int n) { return n > 0 ? UiRegion(Icons, static_cast<u32>(n % 16 * 72), static_cast<u32>(n / 16 * 72), 72, 72) : std::nullopt; };
    if (part == "frame") {
        // frame/<picked tab>
        const int tab = Number(rest);
        return tab >= 0 && tab < 3 ? std::optional<Image>{M::ListFrame(M::ListW, M::ListH, 3, tab)} : std::nullopt;
    }
    if (part == "tab") {
        // tab/<0 all, 1 started, 2 cleared>/<language>/<picked>: its name centred on the tab, cream ringed dark when picked
        static constexpr const char* Keys[3]{"MES_SYS_UI_REQUESTLIST_ALL", "MES_SYS_UI_REQUESTLIST_WORKING", "MES_SYS_UI_REQUESTLIST_COMPLETE"};
        const int k = Number(Next(rest));
        const Language* lang = FindLanguage(Next(rest));
        const bool sel = Number(rest) == 1;
        if (k < 0 || k > 2 || !lang)
            return std::nullopt;
        const std::string_view heading = HeadingFace(lang->culture);
        int b = 0;
        const auto name = FontText(heading, Plain(MenuText(lang->culture, Keys[k]).value_or("?")), px_for(heading, 32), sel ? Cream : TabInk,
                                   sel ? TabInk : TabLight, 3, &b);
        const float w = M::TabWidth(M::ListW, 3);
        if (!name)
            return std::nullopt;
        Image out = MlbArt::Blank(static_cast<u32>(w), static_cast<u32>(M::BodyY));
        const Image fit = Fit(*name, w - 24);
        const float mid = sel ? M::BodyY / 2 : (M::IdleTabTop + M::BodyY) / 2;
        MlbArt::Blit(out, fit, static_cast<int>(std::lround((w - fit.w) / 2)), static_cast<int>(std::lround(mid + CapHeight(heading, px_for(heading, 32)) / 2)) - b);
        return out;
    }
    if (part == "empty") {
        // empty/<language>: the game's "Nothing to display." in the middle of the list
        const Language* lang = FindLanguage(rest);
        if (!lang)
            return std::nullopt;
        const std::string_view body = BodyFace(lang->culture);
        const auto text = FontText(body, Plain(MenuText(lang->culture, "MES_SYS_UI_REQUESTLIST_NOTHAVE").value_or("")), px_for(body, 24), Ink);
        if (!text)
            return std::nullopt;
        Image out = MlbArt::Blank(M::EmptyW, M::EmptyH);
        const Image fit = Fit(*text, M::EmptyW);
        MlbArt::Blit(out, fit, static_cast<int>(M::EmptyW - fit.w) / 2, static_cast<int>(M::EmptyH - fit.h) / 2);
        return out;
    }
    const auto table = SubQuestData();
    if (part == "row") {
        // row/<category>/<language>/<0 normal, 1 picked>/<status icon, 0: cleared>/<new: 0|1>
        const auto category = table->by_category.find(std::string{Next(rest)});
        const Language* lang = FindLanguage(Next(rest));
        const int look = Number(Next(rest)), icon = Number(Next(rest)), fresh = Number(rest);
        if (category == table->by_category.end() || category->second.empty() || !lang || look < 0 || look > 1 || icon < 0)
            return std::nullopt;
        const MlbTables::SubQuestRow& row = table->rows[category->second.front()];
        const std::string_view body = BodyFace(lang->culture);
        Image out = MlbArt::Blank(M::RowW, M::RowPicH);
        const auto mask = UiTexture("RequestList/Textures/UiTX_Request_ListBtn_Mask");
        MlbArt::Blit(out, M::Row(M::RowW, M::RowH, look == 1 ? M::Look::Picked : M::Look::Normal, mask ? *mask : Image{}), 0, M::RowTop);
        const float mid = M::RowTop + (M::RowH - M::RowShadow) / 2.0f;
        // the cloud by its state, or the clear stamp
        const auto pic = icon > 0 ? cell(icon) : UiTexture("RequestList/Textures/UiTX_Request_ClearStamp");
        if (pic) {
            const u32 side = icon > 0 ? 64 : 70;
            const Image s = MlbArt::Scale(*pic, side, side);
            MlbArt::Blit(out, s, static_cast<int>(54 - side / 2.0f), static_cast<int>(std::lround(mid - side / 2.0f)));
        }
        int b = 0;
        const float px = px_for(body, 22);
        if (const auto name = FontText(body, Plain(MenuText(lang->culture, row.title).value_or(row.category)), px, Ink, {}, 0, &b))
            MlbArt::Blit(out, Fit(*name, M::RowW - 100 - 44), 98, static_cast<int>(std::lround(mid + CapHeight(body, px) / 2)) - b);
        if (fresh == 1)
            if (const auto mark = UiTexture("Shop/Textures/UiTX_Shop_NewIcon"))
                MlbArt::Blit(out, MlbArt::Scale(*mark, 46, 46), static_cast<int>(M::RowW - 34 - 23), M::RowTop + 6 - 23);
        return out;
    }
    if (part == "info") {
        // info/<step>/<language>/<status icon, 0: cleared>/<flags: 1 cleared, 2 rewards known, 4 expiring, 8 expired>
        const auto step = table->by_label.find(std::string{Next(rest)});
        const Language* lang = FindLanguage(Next(rest));
        const int icon = Number(Next(rest)), flags = Number(rest);
        if (step == table->by_label.end() || !lang || icon < 0 || flags < 0)
            return std::nullopt;
        const MlbTables::SubQuestRow& row = table->rows[step->second];
        const std::string_view culture = lang->culture, body = BodyFace(culture), heading = HeadingFace(culture);
        const bool cleared = flags & 1;
        const float text_px = px_for(body, 20), caption_px = px_for(body, 18);
        Image out = MlbArt::Blank(M::InfoW, M::InfoH);
        int b = 0;
        const auto at_baseline = [&](const std::optional<Image>& img, int base, float x, float baseline) {
            if (img)
                MlbArt::Blit(out, *img, static_cast<int>(std::lround(x)), static_cast<int>(std::lround(baseline)) - base);
        };
        // the cloud and the title, the expiry pill at the column's end, the dots, the outline (the game's own line breaks)
        if (const auto c = cell(icon))
            MlbArt::Blit(out, MlbArt::Scale(*c, 52, 52), static_cast<int>(LeftX + 4), static_cast<int>(TitleBase - 38));
        float title_room = LeftW - 68;
        if ((flags & 12) && !cleared) {
            const auto word = FontText(body, Plain(MenuText(culture, flags & 8 ? "MES_SYS_UI_REQUESTLIST_STRATEGY_04" : "MES_SYS_UI_REQUESTLIST_STRATEGY_03").value_or("")),
                                       px_for(body, 15), White, {}, 0, &b);
            const auto pill = UiTexture("MainMenu/Textures/UiTX_SubMenu_Limited");
            if (word && pill) {
                const u32 h = 34, w = std::min<u32>(word->w + 28, static_cast<u32>(LeftW / 2));
                const Image shape = MlbArt::SliceH(MlbArt::Scale(*pill, pill->w * h / pill->h, h), static_cast<int>(h / 2), static_cast<int>(h / 2), w);
                const float x = LeftX + LeftW - static_cast<float>(w);
                MlbArt::Blit(out, shape, static_cast<int>(x), static_cast<int>(TitleBase - 14 - h / 2.0f));
                at_baseline(Fit(*word, w - 20.0f), b, x + (w - std::min<float>(word->w, w - 20.0f)) / 2, TitleBase - 14 + CapHeight(body, px_for(body, 15)) / 2);
                title_room -= static_cast<float>(w) + 10;
            }
        }
        if (const auto t = FontText(heading, Plain(MenuText(culture, row.title).value_or("")), px_for(heading, 28), Cream, {}, 0, &b))
            at_baseline(Fit(*t, title_room), b, LeftX + 68, TitleBase);
        if (const auto dot = UiTexture("Common/Textures/UiTX_Common_DotLine"))
            MlbArt::Blit(out, MlbChallengeArt::DotLine(*dot, static_cast<u32>(LeftW - 12), 6, 11.5f, Dots), static_cast<int>(LeftX + 12), static_cast<int>(DotsY));
        const std::string& outline = cleared && !row.clear_explain.empty() ? row.clear_explain : row.outline;
        float y = OutlineBase;
        for (const auto& line : Lines(MenuText(culture, outline).value_or(""))) {
            const auto img = RichText(body, line, text_px, Cream, {}, 0, &b);
            at_baseline(img ? std::optional<Image>{Fit(*img, LeftW - 20)} : std::nullopt, b, LeftX + 20, y);
            y += Pitch;
        }
        // the hints: "Destination: " and the island's name, then the step's hint wrapped to the column
        const auto caption = [&](float x, float w, const char* key) {
            MlbArt::Blit(out, MlbChallengeArt::Caption(static_cast<u32>(w), static_cast<u32>(CaptionH)), static_cast<int>(x), static_cast<int>(CaptionY));
            const auto img = FontText(body, Plain(MenuText(culture, key).value_or("")), caption_px, White, {}, 0, &b);
            at_baseline(img, b, x + 12, CaptionY + 25);
        };
        caption(HintsX, HintsW, "MES_SYS_UI_REQUESTLIST_STRATEGY_01");
        {
            int nb = 0;
            const auto label = FontText(body, Plain(MenuText(culture, "MES_SYS_UI_REQUESTLIST_STRATEGY_02").value_or("")), text_px, Cream, {}, 0, &b);
            const std::string island = IslandNameKey(row.island);
            const auto name = island.empty() ? std::nullopt : FontText(heading, Plain(MenuText(culture, island).value_or("")), px_for(heading, 20), Cream, {}, 0, &nb);
            if (label && name) {
                const float gap = TextWidth(body, " ", text_px), room = HintsW - 28;
                const float k = std::min(1.0f, room / (label->w + gap + name->w));
                const Image l = k < 1 ? MlbArt::Scale(*label, static_cast<u32>(label->w * k), label->h) : *label;
                const Image n = k < 1 ? MlbArt::Scale(*name, static_cast<u32>(name->w * k), name->h) : *name;
                at_baseline(l, b, HintsX + 14, DestBase);
                at_baseline(n, nb, HintsX + 14 + l.w + gap * k, DestBase);
            }
        }
        {
            // the hint's words wrapped to the column (CJK texts have no spaces: they are squeezed instead)
            const float room = HintsW - 28;
            std::vector<std::string> lines;
            for (const auto& para : Lines(MenuText(culture, row.explain).value_or(""))) {
                std::string line;
                for (std::size_t at = 0; at <= para.size();) {
                    std::size_t sp = para.find(' ', at);
                    if (sp == std::string::npos)
                        sp = para.size();
                    const std::string word = para.substr(at, sp - at), next = line.empty() ? word : line + " " + word;
                    if (!line.empty() && TextWidth(body, next, text_px) > room)
                        lines.push_back(line), line = word;
                    else
                        line = next;
                    at = sp + 1;
                }
                lines.push_back(line);
            }
            y = HintBase;
            for (const auto& line : lines) {
                if (y > M::InfoH - 10)
                    break;
                const auto img = RichText(body, line, text_px, Cream, {}, 0, &b);
                at_baseline(img ? std::optional<Image>{Fit(*img, room)} : std::nullopt, b, HintsX + 14, y);
                y += Pitch;
            }
        }
        // the rewards: the game's "???" until known, else each item with its icon and count; a cleared one's stamp
        caption(RewardsX, RewardsW, "MES_SYS_UI_MENU_PRIZE");
        const float top = CaptionY + CaptionH;
        if (!(flags & 2)) {
            if (const auto q = UiTexture("MainMenu/Textures/UiTX_SubMenu_Question")) {
                const Image s = MlbArt::Scale(*q, 189, 63);
                MlbArt::Blit(out, s, static_cast<int>(RewardsX + (RewardsW - s.w) / 2), static_cast<int>(top + (M::InfoH - top - s.h) / 2));
            }
        } else {
            // the rewards of the quest's step that has them
            const MlbTables::SubQuestRow* with = nullptr;
            if (const auto steps = table->by_category.find(row.category); steps != table->by_category.end())
                for (const std::size_t i : steps->second)
                    if (!table->rows[i].rewards.empty() && !with)
                        with = &table->rows[i];
            const auto items = ChallengeData();
            const auto plugs = PlugData();
            float ry = top + 32;
            for (const auto& r : with ? with->rewards : std::vector<MlbTables::SubQuestReward>{}) {
                std::string name;
                int icon_cell = -1;
                if (const auto it = items->items.find(r.label); it != items->items.end())
                    name = it->second.name, icon_cell = it->second.icon;
                else if (const auto p = std::find_if(plugs->begin(), plugs->end(), [&](const MlbTables::PlugRow& x) { return x.label == r.label; }); p != plugs->end())
                    name = p->name, icon_cell = p->icon;
                if (name.empty())
                    continue;
                if (const auto c = cell(icon_cell))
                    MlbArt::Blit(out, MlbArt::Scale(*c, 40, 40), static_cast<int>(RewardsX + 2), static_cast<int>(ry - 20));
                const auto n = FontText(body, Plain(MenuText(culture, name).value_or(r.label)), px_for(body, 18), Cream, {}, 0, &b);
                int cb = 0;
                const auto count = FontText(heading, "×" + std::to_string(std::max(1, r.count)), px_for(heading, 18), Cream, {}, 0, &cb);
                const float count_w = count ? static_cast<float>(count->w) + 8 : 0;
                if (n)
                    at_baseline(Fit(*n, RewardsW - 48 - count_w), b, RewardsX + 48, ry + 8);
                if (count)
                    at_baseline(count, cb, RewardsX + RewardsW - count->w, ry + 8);
                ry += 46;
            }
            if (cleared)
                if (const auto stamp = UiTexture("RequestList/Textures/UiTX_Request_ClearStamp_02" + StampSuffix(culture))) {
                    const Image s = MlbArt::Rotate(MlbArt::Scale(*stamp, 118, 118), -12);
                    MlbArt::Blit(out, s, static_cast<int>(RewardsX + RewardsW - s.w + 6), static_cast<int>(M::InfoH - s.h + 4));
                }
        }
        return out;
    }
    return std::nullopt;
}

} // namespace MlbAssets
