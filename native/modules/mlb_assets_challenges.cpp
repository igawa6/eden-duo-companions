// SPDX-FileCopyrightText: Copyright 2026 Fab
// SPDX-License-Identifier: GPL-3.0-or-later
// The Challenges section's pictures: the red board, each challenge's cell (padlock, medal's recess, medal), the
// selected one's focus, and the selected challenge's info on the taller bar as the game's info panel lays it out.
#include <algorithm>
#include <charconv>
#include <cmath>

#include "mlb_assets.h"
#include "mlb_challenge_art.h"

namespace MlbAssets {
namespace {

using MlbArt::Rgba;
using u32 = std::uint32_t;

const std::string Menu = "MainMenu/Textures/", Badges = "MainMenu/Textures/UiTX_Menu_Challenge_Badge";
constexpr Rgba Cream{0xFA, 0xF9, 0xC8}, White{0xFF, 0xFF, 0xFF}, Dots{0xA8, 0x78, 0x68};
// the manifest's sizes (tools/gen_manifest.py BOARD, CELL_PX, FOCUS_PX, CHAL_INFO); the badge atlas' rows; the info
// picture covers the taller bar's inside, and its drawing below is in page coordinates
constexpr u32 BoardW = 1192, BoardH = 606, CellPx = 134, LockPx = 85, FocusPx = 126, BadgeRow = 200;
constexpr int InfoX = 44, InfoY = 752;
constexpr u32 InfoW = 1180, InfoH = 322;
// the widest a title, a line of the description and a reward's row may run before they are squeezed
constexpr u32 TitleRoom = 644, LineRoom = 610, RewardRoom = 385;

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

// `n` with the culture's digit grouping, as the game's Convert Int to Text (Use Grouping) writes it
std::string Grouped(std::string_view culture, std::int64_t n) {
    const std::string digits = std::to_string(n);
    const std::string_view sep = culture.starts_with("en") || culture == "ja" || culture == "ko" || culture.starts_with("zh") ? ","
                                 : culture.starts_with("fr")                                                                   ? " "
                                                                                                                               : ".";
    std::string out;
    for (std::size_t k = 0; k < digits.size(); ++k) {
        if (k && digits[k - 1] != '-' && (digits.size() - k) % 3 == 0)
            out += sep;
        out += digits[k];
    }
    return out;
}

std::string Replace(std::string s, std::string_view what, const std::string& with) {
    for (std::size_t at = s.find(what); at != std::string::npos; at = s.find(what, at + with.size()))
        s.replace(at, what.size(), with);
    return s;
}

// a text's lines, at its own line breaks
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

// `img` no wider than `room`, squeezed across
Image Fit(Image img, u32 room) {
    return img.w > room ? MlbArt::Scale(img, room, img.h) : img;
}

} // namespace

std::optional<Image> Store::MakeChallenge(std::string_view key) {
    namespace C = MlbChallengeArt;
    std::string_view rest = key;
    const std::string_view part = Next(rest);
    if (part == "board") {
        const auto color = UiTexture(Menu + "UiTX_Menu_Challenge_BadgeBase_Color"), gold = UiTexture(Menu + "UiTX_Menu_Challenge_BadgeBase_Gr"),
                   pattern = UiTexture(Menu + "UiTX_Menu_Challenge_BadgeBase_Pattern"),
                   mark = UiTexture(Menu + "UiTX_Menu_Challenge_BadgeBase_IconMask");
        if (!color || !gold || !pattern || !mark)
            return std::nullopt;
        return C::Board(*color, *gold, *pattern, *mark, BoardW, BoardH);
    }
    if (part == "focus") {
        const auto focus = UiTexture(Menu + "UiTX_Menu_Challenge_Badge_Focus");
        return focus ? std::optional{MlbArt::Scale(*focus, FocusPx, FocusPx)} : std::nullopt;
    }
    const auto table = ChallengeData();
    const int index = Number(Next(rest));
    if (index < 0 || static_cast<std::size_t>(index) >= table->list.size())
        return std::nullopt;
    const MlbTables::Challenge& c = table->list[static_cast<std::size_t>(index)];
    if (part == "cell") {
        // cell/<index>/<0 locked, 1 open (the medal's recess), 2 cleared (the medal in it)>
        const int look = Number(rest);
        Image cell = MlbArt::Blank(CellPx, CellPx);
        if (look == 0) {
            const auto base = UiTexture(Menu + "UiTX_Menu_Challenge_LockBase"), lock = UiTexture(Menu + "UiTX_Menu_Challenge_Lock");
            if (!base || !lock)
                return std::nullopt;
            MlbArt::Blit(cell, C::LockCell(*base, *lock, LockPx), (CellPx - LockPx) / 2, (CellPx - LockPx) / 2);
            return cell;
        }
        const u32 row = static_cast<u32>(c.icon) * BadgeRow;
        const auto hole = UiRegion(Badges, 0, row, BadgeRow, BadgeRow);
        const auto medal = look == 2 ? UiRegion(Badges, BadgeRow, row, BadgeRow, BadgeRow) : std::nullopt;
        if (!hole || (look == 2 && !medal))
            return std::nullopt;
        MlbArt::Blit(cell, MlbArt::Scale(*hole, CellPx, CellPx), 0, 0);
        if (medal)
            MlbArt::Blit(cell, MlbArt::Scale(*medal, CellPx, CellPx), 0, 0);
        return cell;
    }
    if (part != "info")
        return std::nullopt;

    // info/<index>/<language>/<look>/<counter>/<the challenge to clear first, -1 none>: the title over the dotted line,
    // the description (how to open it while locked), the progress while open, the rewards on the right ("???" while
    // locked) over a cleared one's stamp
    const Language* lang = FindLanguage(Next(rest));
    const int look = Number(Next(rest)), count = Number(Next(rest)), before = Number(rest);
    if (!lang || look < 0 || look > 2)
        return std::nullopt;
    const std::string_view culture = lang->culture, heading = HeadingFace(culture), body = BodyFace(culture);
    const auto px_for = [&](std::string_view face, float cap) { return cap * 100 / CapHeight(face, 100); };
    const float title_px = px_for(heading, 30), body_px = px_for(body, 20), caption_px = px_for(body, 18), count_px = px_for(heading, 20);
    Image out = MlbArt::Blank(InfoW, InfoH);
    const auto put = [&](const Image& img, float x, float y) {
        MlbArt::Blit(out, img, static_cast<int>(std::lround(x)) - InfoX, static_cast<int>(std::lround(y)) - InfoY);
    };
    const auto centred = [&](const Image& img, float cx, float cy) { put(img, cx - img.w / 2.0f, cy - img.h / 2.0f); };
    const auto markup = [&](std::string_view k) { return MenuText(culture, k).value_or(""); };
    const auto name_of = [&](const MlbTables::Challenge& x) { return Plain(markup(x.title)); };
    int b = 0;
    const std::string title = look == 0 ? Plain(MenuText(culture, "MES_SYS_UI_MENU_CHALLENGE_ITEMLOCK").value_or("???")) : name_of(c);
    if (const auto t = FontText(heading, title, title_px, Cream, {}, 0, &b)) {
        const Image fit = Fit(*t, TitleRoom);
        put(fit, 378 - fit.w / 2.0f, 808.0f - b);
    }
    if (const auto dot = UiTexture("Common/Textures/UiTX_Common_DotLine"))
        put(C::DotLine(*dot, 644, 6, 11.5f, Dots), 56, 825);
    std::string explain;
    if (look != 0)
        explain = Replace(markup(c.explain), "{ChallengeVal0}", Grouped(culture, c.target));
    else if (before >= 0 && static_cast<std::size_t>(before) < table->list.size())
        explain = Replace(markup("MES_BTL_CHALLENGE_001_DESC_LOCK"), "{0}", name_of(table->list[static_cast<std::size_t>(before)]));
    else
        explain = markup("MES_BTL_CHALLENGE_000_DESC_LOCK");
    float y = 875;
    for (const std::string& line : Lines(explain)) {
        if (const auto img = RichText(body, line, body_px, Cream, {}, 0, &b))
            put(Fit(*img, LineRoom), 137, y - b);
        y += 40;
    }
    // the progress: what is left to do, or the best hit so far (PROGRESS_040, "{0} damage max.")
    if (look == 1) {
        const std::int64_t shown = c.progress.ends_with("_040") ? count : std::max(0, c.target - count);
        const std::string line = Replace(markup(c.progress), "{0}", Grouped(culture, shown));
        if (const auto img = RichText(body, line, body_px, Cream, {}, 0, &b))
            put(Fit(*img, LineRoom), 137, 1034.0f - b);
    }
    put(C::Caption(446, 37), 758, 773);
    if (const auto cap = FontText(body, Plain(MenuText(culture, "MES_SYS_UI_MENU_PRIZE").value_or("Rewards")), caption_px, White, {}, 0, &b))
        put(*cap, 768, 798.0f - b);
    if (look == 0) {
        // the game's "???" in the rewards' place, as large as the game draws it, centred under the caption on the middle
        // reward row
        if (const auto q = UiTexture(Menu + "UiTX_SubMenu_Question"))
            centred(MlbArt::Scale(*q, 216, 72), 981, 888);
        return out;
    }
    // a cleared one's stamp, under the rewards as the game lays it (their text stays readable over it)
    if (look == 2)
        if (const auto stamp = UiTexture("RequestList/Textures/UiTX_Request_ClearStamp"))
            centred(MlbArt::Rotate(MlbArt::Scale(*stamp, 136, 136), -12), 1138, 990);
    float row_y = 842;
    for (const auto& [label, number] : c.rewards) {
        const auto item = table->items.find(label);
        if (item == table->items.end())
            continue;
        const int icon = item->second.icon;
        if (const auto pic = icon >= 0 ? UiRegion("Common/Textures/UiTX_Icon", icon % 16 * 72, icon / 16 * 72, 72, 72) : std::nullopt)
            centred(MlbArt::Scale(*pic, 42, 42), 790, row_y);
        // the item's name, "x" and the count on one baseline, squeezed together when too long
        int nb = 0, xb = 0, cb = 0;
        const auto name = FontText(body, Plain(MenuText(culture, item->second.name).value_or(label)), body_px, Cream, {}, 0, &nb);
        const auto times = FontText(body, "×", body_px, Cream, {}, 0, &xb);
        const auto digits = FontText(heading, std::to_string(number), count_px, Cream, {}, 0, &cb);
        if (name && times && digits) {
            const int above = std::max({nb, xb, cb});
            const int below = std::max({static_cast<int>(name->h) - nb, static_cast<int>(times->h) - xb, static_cast<int>(digits->h) - cb});
            Image row = MlbArt::Blank(name->w + 12 + times->w + 1 + digits->w, static_cast<u32>(above + below));
            MlbArt::Blit(row, *name, 0, above - nb);
            MlbArt::Blit(row, *times, static_cast<int>(name->w) + 12, above - xb);
            MlbArt::Blit(row, *digits, static_cast<int>(name->w + 12 + times->w + 1), above - cb);
            put(Fit(row, RewardRoom), 830, row_y + 9 - above);
        }
        row_y += 46;
    }
    return out;
}

} // namespace MlbAssets
