// SPDX-FileCopyrightText: Copyright 2026 Fab
// SPDX-License-Identifier: GPL-3.0-or-later
// The Battle Plugs section's pictures: the plug box, the plug cells with their charges and the game's E, the Snoutlet's
// strip, the plugs in their outlets and the set effect, the picked plug's name, charges and effect on the bar, the guide
// line and the words over the box.
#include <algorithm>
#include <charconv>
#include <cmath>

#include "mlb_assets.h"
#include "mlb_item_art.h"
#include "mlb_plug_art.h"

namespace MlbAssets {
namespace {

using MlbArt::Rgba;
using u32 = std::uint32_t;

const std::string Icons = "Common/Textures/UiTX_Icon", Sheet = "Plug/Textures/UiTX_Plug_PlugIcon";
constexpr Rgba Cream{0xFA, 0xF9, 0xC8}, White{0xFF, 0xFF, 0xFF}, Ink{0x4A, 0x24, 0x10}, Edge{0x55, 0x03, 0x00}, CountInk{0x3D, 0x15, 0x27};
const std::string Numbers = "FOT-YurukaStd-UB";
// the bar's text box (as the Items section's) and its parts: the icon, name and E; the charges pill under them; the
// effect's lines right of them
constexpr u32 InfoW = 1160, InfoH = 132, ToastW = 640, ToastH = 64;
constexpr float InfoIconPx = 46, NameX = 58, NameBase = 38, PillX = 4, PillY = 74, ExplainX = 402, ExplainBase = 46, ExplainPitch = 44;
// a cell's charges: the count's right edge and baseline, the "/max" under it
constexpr float CountRight = 132, CountBase = 82, MaxBase = 102;
// an outlet's row from the strip's left to the page's edge (the manifest's outlet targets)
constexpr u32 GhostW = 265;

// the section's own lines: the guide while nothing is picked, the removal's "tap again"
struct PlugLines {
    std::string_view culture, hint, remove;
};
constexpr PlugLines PlugTexts[]{
    {"it", "Tocca una spina per vederne l'effetto, poi una presa per inserirla.", "Tocca di nuovo per toglierla, tocca altrove per annullare."},
    {"en-GB", "Tap a plug to see its effect, then an outlet to set it.", "Tap again to remove it, or elsewhere to cancel."},
    {"en-US", "Tap a plug to see its effect, then an outlet to set it.", "Tap again to remove it, or elsewhere to cancel."},
    {"de", "Tippe auf einen Stecker, um seine Wirkung zu sehen, dann auf eine Buchse.", "Tippe erneut zum Herausziehen oder woanders zum Abbrechen."},
    {"fr", "Touchez une prise pour voir son effet, puis une borne pour l'activer.", "Touchez à nouveau pour la retirer, ailleurs pour annuler."},
    {"fr-CA", "Touche une prise pour voir son effet, puis une borne pour l'activer.", "Touche à nouveau pour la retirer, ailleurs pour annuler."},
    {"es", "Toca una clavija para ver su efecto y luego un enchufe para conectarla.", "Toca de nuevo para quitarla o en otro sitio para cancelar."},
    {"es-419", "Toca una clavija para ver su efecto y luego un enchufe para conectarla.", "Toca de nuevo para quitarla o en otro lugar para cancelar."},
    {"pt-BR", "Toque em um plugue para ver o efeito dele e depois em uma tomada.", "Toque de novo para removê-lo ou em outro lugar para cancelar."},
    {"nl", "Tik op een stekker om het effect te zien, dan op een stopcontact.", "Tik nogmaals om hem eruit te halen, of ergens anders om te annuleren."},
    {"ja", "プラグをタッチして効果を見て、差し込み口をタッチしてセット！", "もう一度タッチではずす、ほかの場所でキャンセル。"},
    {"ko", "플러그를 터치해서 효과를 보고, 탭을 터치해서 장착하세요.", "다시 터치하면 해제, 다른 곳을 터치하면 취소돼요."},
    {"zh-Hans", "点击插头查看效果，再点击插座即可设置。", "再次点击即可拔下，点击其他位置取消。"},
    {"zh-Hant", "點擊插頭查看效果，再點擊插座即可設置。", "再次點擊即可拔下，點擊其他位置取消。"},
};
const PlugLines& PlugText(std::string_view culture) {
    for (const PlugLines& p : PlugTexts)
        if (p.culture == culture)
            return p;
    return PlugTexts[1];
}

// the set mark per language, as the game's GraphicFontLocalizeDB row Plug_Equip_001 picks it: a tick in most European
// languages, É in Canadian French, E elsewhere
std::string_view EquipMark(std::string_view culture) {
    for (const std::string_view c : {"de", "es", "fr", "it", "pt", "pt-BR", "nl"})
        if (culture == c)
            return "_check";
    return culture == "fr-CA" ? "_frus" : "";
}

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

std::string Replace(std::string s, std::string_view what, const std::string& with) {
    for (std::size_t at = s.find(what); at != std::string::npos; at = s.find(what, at + with.size()))
        s.replace(at, what.size(), with);
    return s;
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

// the values a plug's description shows ({PlugEffectVal0}, {PlugEffectVal1}), as the game's GetUIComvertValue turns them
std::vector<int> ShownValues(const MlbTables::PlugRow& row) {
    std::vector<int> out;
    for (const int v : row.values)
        out.push_back(row.ui_val == "SUB100" ? v - 100 : row.ui_val == "DIV100" ? v / 100 : row.ui_val == "SUB_ABS_100" ? std::abs(v - 100) : v);
    return out;
}

} // namespace

std::shared_ptr<const std::vector<MlbTables::PlugRow>> Store::PlugData() {
    {
        std::scoped_lock lock{items_mutex};
        if (plugs)
            return plugs;
    }
    auto t = std::make_shared<std::vector<MlbTables::PlugRow>>();
    if (const auto p = Package("Vermillion/Content/Database/Table/Item/ItemDataBattlePlugDB.uasset"))
        *t = MlbTables::PlugRows(*p);
    std::scoped_lock lock{items_mutex};
    if (!t->empty())
        plugs = t;
    return t;
}

std::optional<Image> Store::MakePlug(std::string_view key) {
    namespace P = MlbPlugArt;
    std::string_view rest = key;
    const std::string_view part = Next(rest);
    const auto cell = [&](int n) { return n >= 0 ? UiRegion(Icons, n % 16 * 72, n / 16 * 72, 72, 72) : std::nullopt; };
    const auto px_for = [&](std::string_view face, float cap) { return cap * 100 / CapHeight(face, 100); };
    const auto find = [&](std::string_view label) -> const MlbTables::PlugRow* {
        const auto rows = PlugData();
        const auto it = std::find_if(rows->begin(), rows->end(), [&](const MlbTables::PlugRow& r) { return r.label == label; });
        return it == rows->end() ? nullptr : &*it;
    };
    // keeps the table alive while a row is used
    const auto table = PlugData();
    const auto icon_of = [&](const MlbTables::PlugRow& r) -> std::optional<Image> {
        const auto c = cell(r.icon);
        return c ? std::optional<Image>{MlbArt::Trim(*c)} : std::nullopt;
    };
    if (part == "box")
        return P::Box();
    if (part == "strip") {
        const auto blocks = UiTexture("Plug/Textures/UiTX_Plug_PowerStrip");
        return blocks ? std::optional<Image>{P::Strip(*blocks, Number(rest))} : std::nullopt;
    }
    if (part == "in" || part == "ghost") {
        // in/<plug>/<0 normal, 1 lit, 2 armed>: the plug in its outlet; ghost[/<top>]: the hatched shape where one is going
        // in, alone or at `top` in an outlet's row (GhostW x OutletPitch: what a drop target shows while a plug hovers it)
        const auto sheet = UiTexture(Sheet);
        if (!sheet)
            return std::nullopt;
        if (part == "ghost") {
            const Image ghost = P::Plug(*sheet, {}, P::PlugLook::Ghost);
            if (rest.empty())
                return ghost;
            Image row = MlbArt::Blank(GhostW, static_cast<u32>(P::OutletPitch));
            MlbArt::Blit(row, ghost, static_cast<int>(P::PlugSeat - P::PlugBase), Number(rest));
            return row;
        }
        const auto* row = find(Next(rest));
        const int look = Number(rest);
        const auto icon = row ? icon_of(*row) : std::nullopt;
        if (!icon || look < 0 || look > 2)
            return std::nullopt;
        return P::Plug(*sheet, *icon, static_cast<P::PlugLook>(look));
    }
    if (part == "prongs") {
        const auto pins = UiTexture("Plug/Textures/UiTX_Plug_PlugIcon02");
        return pins ? std::optional<Image>{P::Prongs(*pins, static_cast<float>(Number(rest)))} : std::nullopt;
    }
    if (part == "flash") {
        const auto sheet = UiTexture(Sheet);
        return sheet ? std::optional<Image>{P::Flash(*sheet)} : std::nullopt;
    }
    if (part == "burst") {
        const auto burst = UiTexture("Plug/Textures/UiTX_Plug_TapInEF");
        return burst ? std::optional<Image>{P::Burst(*burst)} : std::nullopt;
    }
    if (part == "bolt") {
        const auto bolt = UiTexture("Plug/Textures/UiTX_Plug_EF");
        return bolt ? std::optional<Image>{P::Bolt(*bolt)} : std::nullopt;
    }
    if (part == "drag") {
        // drag/<plug>: its icon as a finger drags it
        const auto* row = find(rest);
        const auto icon = row ? icon_of(*row) : std::nullopt;
        return icon ? std::optional<Image>{MlbItemArt::Ghost(*icon)} : std::nullopt;
    }
    if (part == "hint" || part == "msg") {
        // hint/<language>: the guide on the bar; msg/<set|charge|stolen|remove>/<language>: a word in its dark pill
        const std::string_view kind = part == "msg" ? Next(rest) : "";
        const Language* lang = FindLanguage(rest);
        if (!lang)
            return std::nullopt;
        const PlugLines& t = PlugText(lang->culture);
        const std::string_view body = BodyFace(lang->culture);
        if (part == "hint") {
            int b = 0;
            const auto line = FontText(body, t.hint, px_for(body, 20), Cream, {}, 0, &b);
            if (!line)
                return std::nullopt;
            Image out = MlbArt::Blank(InfoW, InfoH);
            MlbArt::Blit(out, line->w > InfoW ? MlbArt::Scale(*line, InfoW, line->h) : *line, 0, 34 - b);
            return out;
        }
        const std::string text = kind == "set"      ? Plain(GameText(lang->culture, "MES_SYS_UI_TOAST_MENU_PLUG_SET_01").value_or(""))
                                 : kind == "charge" ? Plain(GameText(lang->culture, "MES_SYS_UI_TOAST_MENU_PLUG_SET_02").value_or(""))
                                 : kind == "stolen" ? Plain(GameText(lang->culture, "MES_SYS_UI_MENU_TAP_LIST_TOAST_01").value_or(""))
                                                    : std::string{t.remove};
        const auto line = FontText(body, text, 30, White);
        if (!line)
            return std::nullopt;
        const float w = std::min<float>(line->w + 48.0f, ToastW), h = static_cast<float>(ToastH);
        Image out = MlbArt::Blank(ToastW, ToastH);
        MlbArt::FillRound(out, (ToastW - w) / 2, 0, (ToastW + w) / 2, h, h / 2, {0x07, 0x12, 0x30, 0xE0}, {0x07, 0x12, 0x30, 0xE0});
        const Image fitted = line->w > ToastW - 48 ? MlbArt::Scale(*line, ToastW - 48, line->h * (ToastW - 48) / line->w) : *line;
        MlbArt::Blit(out, fitted, static_cast<int>(ToastW - fitted.w) / 2, static_cast<int>(ToastH - fitted.h) / 2);
        return out;
    }
    if (part == "cell" || part == "info") {
        // cell/<plug>/<0 normal, 1 picked, 2 greyed>/<language>/<charges, -1 recharging>/<of>/<set: 0|1>,
        // info/<plug>/<language>/<charges>/<of>/<set>/<recharge turns left, -1 not recharging>
        const std::string_view label = Next(rest);
        const int look = part == "cell" ? Number(Next(rest)) : 0;
        const Language* lang = FindLanguage(Next(rest));
        const int charges = Number(Next(rest)), of = Number(Next(rest)), set = Number(Next(rest)), turns = rest.empty() ? -1 : Number(rest);
        const auto* row = find(label);
        if (!lang || !row || look < 0 || look > 2)
            return std::nullopt;
        const auto icon = icon_of(*row);
        const auto equip = set == 1 ? UiTexture("Plug/Textures/UiTX_Plug_Equip" + std::string{EquipMark(lang->culture)}) : std::nullopt;
        const std::string_view culture = lang->culture, body = BodyFace(culture), heading = HeadingFace(culture);
        const std::string name = Plain(MenuText(culture, row->name).value_or(row->label));
        if (!icon)
            return std::nullopt;
        if (part == "cell") {
            // the name on one line, smaller when it is too wide
            const float room = P::CellW - 14.0f;
            float px = px_for(body, 12.5f);
            if (const float w = TextWidth(body, name, px); w > room)
                px *= std::max(0.85f, room / w);
            auto text = FontText(body, name, px, Ink);
            if (text && text->w > room)
                text = MlbArt::Scale(*text, static_cast<u32>(room), text->h);
            if (!text)
                return std::nullopt;
            Image out = P::Cell(*icon, *text, static_cast<P::Look>(look));
            // the charges: the count over "/of", dark digits ringed white at the icon's foot right; recharging, the game's word
            int b = 0;
            if (charges < 0)
                if (const auto word = FontText(body, Plain(GameText(culture, "MES_SYS_UI_MENU_TAP_LIST_CHARGING").value_or("")), px_for(body, 11), {0x8A, 0x24, 0x10},
                                               White, 2.5f, &b)) {
                    const Image fit = word->w > P::CellW - 12 ? MlbArt::Scale(*word, P::CellW - 12, word->h) : *word;
                    MlbArt::Blit(out, fit, static_cast<int>(std::lround(CountRight - fit.w)), static_cast<int>(std::lround(MaxBase - b)));
                }
            if (charges >= 0)
                if (const auto n = FontText(Numbers, std::to_string(charges), px_for(Numbers, 25), CountInk, White, 3.5f, &b))
                    MlbArt::Blit(out, *n, static_cast<int>(std::lround(CountRight - n->w)), static_cast<int>(std::lround(CountBase - b)));
            if (of > 0 && charges >= 0)
                if (const auto n = FontText(Numbers, "/" + std::to_string(of), px_for(Numbers, 13), CountInk, White, 3, &b))
                    MlbArt::Blit(out, *n, static_cast<int>(std::lround(CountRight - n->w)), static_cast<int>(std::lround(MaxBase - b)));
            if (equip)
                MlbArt::Blit(out, MlbArt::Scale(*equip, P::EPx, P::EPx), static_cast<int>(P::CellW - 8 - P::EPx), 8);
            return out;
        }
        Image out = MlbArt::Blank(InfoW, InfoH);
        // the icon, the name and the E on one line
        const float k = InfoIconPx / std::max(icon->w, icon->h);
        const Image small = MlbArt::Scale(*icon, static_cast<u32>(std::lround(icon->w * k)), static_cast<u32>(std::lround(icon->h * k)));
        int b = 0;
        const auto title = FontText(heading, name, px_for(heading, 21), White, Edge, 3.5f, &b);
        MlbArt::Blit(out, small, static_cast<int>(std::lround(InfoIconPx - small.w) / 2), static_cast<int>(std::lround(NameBase - 14 - small.h / 2.0f)));
        float x = NameX;
        if (title) {
            const Image t = title->w > ExplainX - NameX - 50 ? MlbArt::Scale(*title, static_cast<u32>(ExplainX - NameX - 50), title->h) : *title;
            MlbArt::Blit(out, t, static_cast<int>(x), static_cast<int>(NameBase) - b);
            x += static_cast<float>(t.w) + 8;
        }
        if (equip)
            MlbArt::Blit(out, MlbArt::Scale(*equip, P::EPx, P::EPx), static_cast<int>(x), static_cast<int>(std::lround(NameBase - 14 - P::EPx / 2.0f)));
        // the charges pill: the game's label (a countdown plug counts down instead) and "n / of"; recharging, the turns left
        const bool countdown = row->type >= 60 && row->type <= 62;
        const std::string label_text = Plain(GameText(culture, turns >= 0       ? "MES_SYS_UI_MENU_TAP_INFO_RECOVERYCOUNT"
                                                               : countdown ? "MES_SYS_UI_MENU_TAP_INFO_USECOUNTZERO"
                                                                           : "MES_SYS_UI_MENU_TAP_INFO_USECOUNT")
                                                       .value_or(""));
        int lb = 0, nb = 0;
        const auto lab = FontText(body, label_text, px_for(body, 14), White, {}, 0, &lb);
        const auto num = FontText(Numbers, turns >= 0 ? std::to_string(turns) : std::to_string(std::max(charges, 0)) + " / " + std::to_string(std::max(of, 0)),
                                  px_for(Numbers, 16), White, {}, 0, &nb);
        if (lab && num) {
            const int base = std::max(lb, nb);
            Image line = MlbArt::Blank(lab->w + 8 + num->w, static_cast<u32>(base + std::max(static_cast<int>(lab->h) - lb, static_cast<int>(num->h) - nb)));
            MlbArt::Blit(line, *lab, 0, base - lb);
            MlbArt::Blit(line, *num, static_cast<int>(lab->w) + 8, base - nb);
            MlbArt::Blit(out, P::Pill(line), static_cast<int>(PillX), static_cast<int>(PillY));
        }
        // the effect, its values in, a line at each of its own breaks
        std::string text = MenuText(culture, row->explain).value_or("");
        const auto values = ShownValues(*row);
        for (std::size_t v = 0; v < values.size() && v < 2; ++v)
            text = Replace(text, "{PlugEffectVal" + std::to_string(v) + "}", std::to_string(values[v]));
        // two lines fill the bar's height; three come smaller and closer
        const auto lines = Lines(text);
        const bool three = lines.size() > 2;
        float y = three ? ExplainBase - 14 : ExplainBase;
        for (const std::string& line : lines) {
            if (const auto img = RichText(body, line, px_for(body, three ? 18.0f : 20.0f), Cream, {}, 0, &b))
                MlbArt::Blit(out, img->w > InfoW - ExplainX ? MlbArt::Scale(*img, static_cast<u32>(InfoW - ExplainX), img->h) : *img, static_cast<int>(ExplainX),
                             static_cast<int>(y) - b);
            y += three ? ExplainPitch - 6 : ExplainPitch;
        }
        return out;
    }
    return std::nullopt;
}

} // namespace MlbAssets
