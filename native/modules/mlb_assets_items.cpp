// SPDX-FileCopyrightText: Copyright 2026 Fab
// SPDX-License-Identifier: GPL-3.0-or-later
// The Items section's pictures: the item box with its category tabs, the item cells and their counts, the brothers'
// panels with their stats' values and gauges, the slider, the selected item's effect and the guide line on the bar.
#include <algorithm>
#include <charconv>
#include <cmath>

#include "mlb_assets.h"
#include "mlb_item_art.h"

namespace MlbAssets {
namespace {

using MlbArt::Rgba;
using u32 = std::uint32_t;

const std::string Icons = "Common/Textures/UiTX_Icon";
// the icon atlas' cells (72 px, 16 to a row): the tabs' (mushroom, bean, bag, star) and the stats' (heart, shell, fire,
// shield, wing, stache), with the stats' labels
constexpr int TabIcons[4]{80, 88, 93, 89}, StatIcons[6]{3, 5, 6, 9, 10, 11};
constexpr const char* StatLabels[6]{"HP", "BP", "POW", "DEF", "SPEED", "HIGE"};
constexpr Rgba Cream{0xFA, 0xF9, 0xC8}, White{0xFF, 0xFF, 0xFF}, Ink{0x4A, 0x24, 0x10}, ValueInk{0x73, 0x24, 0x03}, Edge{0x55, 0x03, 0x00},
               CountInk{0x3D, 0x15, 0x27};
const std::string Numbers = "FOT-YurukaStd-UB";
// the manifest's sizes (tools/gen_manifest.py ITEM_*): a cell and its count's foot right corner, the bar's text box and
// its lines' baselines, the stats over a panel's rows
constexpr u32 CellW = 114, CellH = 128, InfoW = 1160, InfoH = 132;
constexpr int CountRight = 98, CountFoot = 82;
constexpr float InfoBase = 34, InfoPitch = 40;

// the line the bar shows while no item is picked (the module's own, in the game's languages)
struct Hint {
    std::string_view culture, text;
};
constexpr Hint Hints[]{
    {"it", "Tocca un oggetto per vederne l'effetto."},
    {"en-GB", "Tap an item to see its effect."},
    {"en-US", "Tap an item to see its effect."},
    {"de", "Tippe auf einen Gegenstand, um seine Wirkung zu sehen."},
    {"fr", "Touchez un objet pour voir son effet."},
    {"fr-CA", "Touche un objet pour voir son effet."},
    {"es", "Toca un objeto para ver su efecto."},
    {"es-419", "Toca un objeto para ver su efecto."},
    {"pt-BR", "Toque em um item para ver o efeito dele."},
    {"nl", "Tik op een voorwerp om het effect te zien."},
    {"ja", "アイテムをタッチして、効果を見てみよう！"},
    {"ko", "아이템을 터치해서 효과를 확인해 보세요."},
    {"zh-Hans", "点击道具，看看它的效果吧。"},
    {"zh-Hant", "點擊道具，看看它的效果吧。"},
};

// the Gear section's own lines: the guide while nothing is picked, a gear the other brother wears ({0}: his name), the
// removal's "tap again"
struct GearLines {
    std::string_view culture, hint, worn, remove;
};
constexpr GearLines GearTexts[]{
    {"it", "Tocca un equipaggiamento per vederne l'effetto.", "Lo indossa {0}.", "Tocca di nuovo per toglierlo, tocca altrove per annullare."},
    {"en-GB", "Tap a piece of gear to see its effect.", "{0} is wearing it.", "Tap again to remove it, or elsewhere to cancel."},
    {"en-US", "Tap a piece of gear to see its effect.", "{0} is wearing it.", "Tap again to remove it, or elsewhere to cancel."},
    {"de", "Tippe auf eine Ausrüstung, um ihre Wirkung zu sehen.", "{0} trägt es gerade.", "Tippe erneut zum Ablegen oder woanders zum Abbrechen."},
    {"fr", "Touchez un équipement pour voir son effet.", "{0} le porte déjà.", "Touchez à nouveau pour le retirer, ailleurs pour annuler."},
    {"fr-CA", "Touche un équipement pour voir son effet.", "{0} le porte déjà.", "Touche à nouveau pour le retirer, ailleurs pour annuler."},
    {"es", "Toca un equipo para ver su efecto.", "Lo lleva {0}.", "Toca de nuevo para quitarlo o en otro sitio para cancelar."},
    {"es-419", "Toca un equipo para ver su efecto.", "Lo está usando {0}.", "Toca de nuevo para quitarlo o en otro lugar para cancelar."},
    {"pt-BR", "Toque em um equipamento para ver o efeito dele.", "{0} está usando isso.", "Toque de novo para remover ou em outro lugar para cancelar."},
    {"nl", "Tik op een uitrusting om het effect te zien.", "{0} draagt het al.", "Tik nogmaals om het af te doen, of ergens anders om te annuleren."},
    {"ja", "装備をタッチして、効果を見てみよう！", "{0}が装備しています。", "もう一度タッチではずす、ほかの場所でキャンセル。"},
    {"ko", "장비를 터치해서 효과를 확인해 보세요.", "{0}이(가) 장착하고 있어요.", "다시 터치하면 해제, 다른 곳을 터치하면 취소돼요."},
    {"zh-Hans", "点击装备，看看它的效果吧。", "{0}正在装备。", "再次点击即可卸下，点击其他位置取消。"},
    {"zh-Hant", "點擊裝備，看看它的效果吧。", "{0}正在裝備。", "再次點擊即可卸下，點擊其他位置取消。"},
};
const GearLines& GearText(std::string_view culture) {
    for (const GearLines& g : GearTexts)
        if (g.culture == culture)
            return g;
    return GearTexts[1];
}
// the gear box's tabs (boots, hammer, wear, gloves & accessories) and each slot's type icon (UiTX_Icon cells), the
// padlock, the M and L marks of who wears a gear, the badges' stats (max HP, max BP, JUMP, HAMMER, DEF, SPEED, STACHE)
constexpr int GearTabIcons[4]{38, 39, 40, 43}, SlotIcons[5]{38, 39, 40, 43, 43}, Padlock = 95, BadgeIcons[7]{3, 5, 7, 8, 9, 10, 11};
// the badges' places round a brother's head, from the panel's top left (their middles), in the stats' turn
constexpr float BadgeAt[7][2]{{58, 104}, {186, 104}, {52, 160}, {192, 160}, {58, 216}, {186, 216}, {122, 34}};
constexpr u32 BadgesH = 270, GearToastW = 640, GearToastH = 64;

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

} // namespace

std::shared_ptr<const std::vector<Store::ItemEntry>> Store::ItemData() {
    {
        std::scoped_lock lock{items_mutex};
        if (items)
            return items;
    }
    auto t = std::make_shared<std::vector<ItemEntry>>();
    const auto table = [&](std::string_view name) { return Package("Vermillion/Content/Database/Table/Item/" + std::string{name} + ".uasset"); };
    if (const auto p = table("ItemDataConsumableDB"))
        for (auto& row : MlbTables::ItemRows(*p, MlbTables::ItemTable::Consumable)) {
            // the game's GetItemMenuCategory by ConsumableType: beans, DIY resources (materials, coin fish), none (coins and
            // the like), the rest consumables
            const int k = row.kind;
            t->push_back({std::move(row), k == 7 ? 1 : k == 10 || k == 12 ? 2 : k == 0 || k == 8 ? -1 : 0});
        }
    if (const auto p = table("ItemDataValuableDB"))
        for (auto& row : MlbTables::ItemRows(*p, MlbTables::ItemTable::Valuable))
            t->push_back({std::move(row), 3});
    std::scoped_lock lock{items_mutex};
    if (!t->empty())
        items = t;
    return t;
}

std::shared_ptr<const std::unordered_map<std::string, MlbTables::Avail>> Store::AvailData() {
    {
        std::scoped_lock lock{items_mutex};
        if (avails)
            return avails;
    }
    auto t = std::make_shared<std::unordered_map<std::string, MlbTables::Avail>>();
    if (const auto p = Package("Vermillion/Content/Database/Table/AvailDB.uasset"))
        *t = MlbTables::Avails(*p);
    std::scoped_lock lock{items_mutex};
    if (!t->empty())
        avails = t;
    return t;
}

std::shared_ptr<const std::vector<MlbTables::EquipRow>> Store::GearData() {
    {
        std::scoped_lock lock{items_mutex};
        if (gear)
            return gear;
    }
    auto t = std::make_shared<std::vector<MlbTables::EquipRow>>();
    if (const auto p = Package("Vermillion/Content/Database/Table/Item/ItemDataEquipmentDB.uasset"))
        *t = MlbTables::EquipRows(*p);
    std::scoped_lock lock{items_mutex};
    if (!t->empty())
        gear = t;
    return t;
}

std::optional<Image> Store::MakeItem(std::string_view key) {
    namespace A = MlbItemArt;
    std::string_view rest = key;
    const std::string_view part = Next(rest);
    const auto cell = [&](int n) { return n >= 0 ? UiRegion(Icons, n % 16 * 72, n / 16 * 72, 72, 72) : std::nullopt; };
    const auto px_for = [&](std::string_view face, float cap) { return cap * 100 / CapHeight(face, 100); };
    // a name on one line, or on two split at the space nearest its middle when it does not fit `room`, centred or flush left
    const auto wrapped = [&](std::string_view body, const std::string& name, float cap, float room, Rgba ink, Rgba rim, float rim_px,
                             bool centred) -> std::optional<Image> {
        const float px = px_for(body, cap);
        std::vector<std::string> parts{name};
        if (TextWidth(body, name, px) > room) {
            std::size_t best = std::string::npos;
            for (std::size_t at = name.find(' '); at != std::string::npos; at = name.find(' ', at + 1))
                if (best == std::string::npos || std::abs(static_cast<long>(at) - static_cast<long>(name.size() / 2)) <
                                                      std::abs(static_cast<long>(best) - static_cast<long>(name.size() / 2)))
                    best = at;
            if (best != std::string::npos)
                parts = {name.substr(0, best), name.substr(best + 1)};
        }
        struct Line {
            Image img;
            int base;
        };
        std::vector<Line> lines;
        u32 w = 0;
        int above = 0, below = 0, b = 0;
        for (const std::string& part : parts)
            if (auto img = FontText(body, part, px, ink, rim, rim_px, &b)) {
                w = std::max(w, img->w), above = std::max(above, b), below = std::max(below, static_cast<int>(img->h) - b);
                lines.push_back({std::move(*img), b});
            }
        if (lines.empty())
            return std::nullopt;
        const int pitch = static_cast<int>(std::lround(px * 1.15f));
        Image text = MlbArt::Blank(w, static_cast<u32>(above + below + pitch * static_cast<int>(lines.size() - 1)));
        for (std::size_t k = 0; k < lines.size(); ++k)
            MlbArt::Blit(text, lines[k].img, centred ? static_cast<int>(text.w - lines[k].img.w) / 2 : 0,
                         above + pitch * static_cast<int>(k) - lines[k].base);
        return text;
    };
    const auto cell_name = [&](std::string_view body, const std::string& name) { return wrapped(body, name, 12.5f, CellW - 12.0f, Ink, {}, 0, true); };
    if (part == "box") {
        // box/<the picked tab>
        Image icons[4];
        for (int k = 0; k < 4; ++k) {
            const auto c = cell(TabIcons[k]);
            if (!c)
                return std::nullopt;
            icons[k] = MlbArt::Trim(*c);
        }
        return A::Box(icons, Number(rest));
    }
    if (part == "count")
        // count/<n>: dark digits ringed white, at the icon's foot
        return FontText(Numbers, std::string{rest}, px_for(Numbers, 17), CountInk, White, 3);
    if (part == "value") {
        // value/<n>[/<of>]: a stat's value, "n / of" for HP and BP
        const std::string a{Next(rest)};
        return FontText(Numbers, rest.empty() ? a : a + " / " + std::string{rest}, px_for(Numbers, 16), ValueInk);
    }
    if (part == "gauge") {
        // gauge/<0 HP, 1 BP>/<filled, per mille>
        const bool bp = Number(Next(rest)) == 1;
        return A::Gauge(bp, std::clamp(Number(rest), 0, 1000) / 1000.0f, static_cast<u32>(A::PanelGaugeW), static_cast<u32>(A::PanelGaugeH));
    }
    if (part == "track" || part == "thumb") {
        const int h = Number(rest);
        if (h < 8 || h > 1080)
            return std::nullopt;
        return part == "track" ? A::Track(10, static_cast<u32>(h)) : A::Thumb(16, static_cast<u32>(h));
    }
    if (part == "gearbox") {
        // gearbox/<the picked tab>
        Image icons[4];
        for (int k = 0; k < 4; ++k) {
            const auto c = cell(GearTabIcons[k]);
            if (!c)
                return std::nullopt;
            icons[k] = MlbArt::Trim(*c);
        }
        return A::Box(icons, Number(rest));
    }
    if (part == "puff")
        return A::Puff(std::clamp(Number(rest), 0, A::PuffFrames - 1));
    if (part == "badges") {
        // badges/<max HP>,<max BP>,<JUMP>,<HAMMER>,<DEF>,<SPEED>,<STACHE>: the changes round a brother's head, in turn
        Image out = MlbArt::Blank(A::PanelW, BadgesH);
        int at = 0;
        for (int k = 0; k < 7 && !rest.empty(); ++k) {
            const auto comma = rest.find(',');
            const int v = static_cast<int>(std::strtol(std::string{rest.substr(0, comma)}.c_str(), nullptr, 10));
            rest = comma == std::string_view::npos ? std::string_view{} : rest.substr(comma + 1);
            const auto icon = v ? cell(BadgeIcons[k]) : std::nullopt;
            const auto number = v ? FontText(Numbers, std::to_string(std::abs(v)), px_for(Numbers, 15), v > 0 ? A::BadgeUp : A::BadgeDown, White, 2.5f)
                                  : std::nullopt;
            if (!icon || !number || at >= 7)
                continue;
            const Image badge = A::Badge(MlbArt::Trim(*icon), *number, v > 0);
            MlbArt::Blit(out, badge, static_cast<int>(std::lround(BadgeAt[at][0] - badge.w / 2.0f)), static_cast<int>(std::lround(BadgeAt[at][1] - badge.h / 2.0f)));
            ++at;
        }
        return out;
    }
    if (part == "stats") {
        // stats/<0 Mario, 1 Luigi>/<HP>/<max HP>/<BP>/<max BP>/<POW>/<DEF>/<SPEED>/<STACHE>: the values and gauges over a
        // panel's rows (from its PanelRowsY)
        Next(rest);
        int v[8];
        for (int& n : v)
            n = Number(Next(rest));
        Image out = MlbArt::Blank(A::PanelW, static_cast<u32>(6 * A::PanelRowH));
        const float px = px_for(Numbers, 16);
        for (int k = 0; k < 6; ++k) {
            const float mid = A::PanelRowH * (k + 0.5f);
            if (k < 2) {
                const int now = std::max(v[2 * k], 0), of = std::max(v[2 * k + 1], 0);
                if (const auto val = FontText(Numbers, std::to_string(now) + " / " + std::to_string(of), px, ValueInk))
                    MlbArt::Blit(out, *val, static_cast<int>(A::PanelGaugeX + A::PanelGaugeW) - static_cast<int>(val->w), static_cast<int>(mid) - 4 - static_cast<int>(val->h));
                MlbArt::Blit(out, A::Gauge(k == 1, of ? static_cast<float>(now) / static_cast<float>(of) : 0, static_cast<u32>(A::PanelGaugeW), static_cast<u32>(A::PanelGaugeH)),
                             static_cast<int>(A::PanelGaugeX), static_cast<int>(mid) + 4);
            } else if (const auto val = FontText(Numbers, std::to_string(std::max(v[k + 2], 0)), px, ValueInk)) {
                MlbArt::Blit(out, *val, static_cast<int>(A::PanelValueX), static_cast<int>(std::lround(mid - val->h / 2.0f)));
            }
        }
        return out;
    }
    if (part == "fx" || part == "spark") {
        // fx/<photo|bar|icon>/<hp|bp|up>: an effect's glows; spark/<hp|bp|up>/<photo|stat>: its sparkles over the photo or
        // the stats
        const std::string_view what = part == "fx" ? Next(rest) : "spark";
        const std::string_view kind = Next(rest);
        const auto fx = kind == "hp" ? A::Fx::Hp : kind == "bp" ? A::Fx::Bp : A::Fx::Up;
        if (kind != "hp" && kind != "bp" && kind != "up")
            return std::nullopt;
        if (what == "photo")
            return A::PhotoGlow(fx);
        if (what == "bar")
            return A::BarGlow(fx);
        if (what == "icon")
            return A::IconGlow(fx);
        if (what == "spark" && (rest == "photo" || rest == "stat"))
            return A::Spark(fx, rest == "photo");
        return std::nullopt;
    }
    if (part == "lit")
        return A::Lit(A::PanelW, A::PanelH);
    if (part == "shade")
        return A::Shade(A::PanelW, A::PanelH);
    if (part == "hint") {
        const Language* lang = FindLanguage(rest);
        if (!lang)
            return std::nullopt;
        std::string_view text = Hints[1].text;
        for (const Hint& h : Hints)
            if (h.culture == lang->culture)
                text = h.text;
        const std::string_view body = BodyFace(lang->culture);
        int b = 0;
        const auto line = FontText(body, text, px_for(body, 20), Cream, {}, 0, &b);
        if (!line)
            return std::nullopt;
        Image out = MlbArt::Blank(InfoW, InfoH);
        MlbArt::Blit(out, line->w > InfoW ? MlbArt::Scale(*line, InfoW, line->h) : *line, 0, static_cast<int>(InfoBase) - b);
        return out;
    }
    if (part == "gearpanel") {
        // gearpanel/<0 Mario, 1 Luigi>/<language>
        const bool luigi = Number(Next(rest)) == 1;
        const Language* lang = FindLanguage(rest);
        const auto picture = UiTexture(std::string{"MainMenu/Textures/UiTX_MainMenu_Chara_"} + (luigi ? "Luigi" : "Mario"));
        const auto names = UiTexture("Common/Textures/UiTX_Common_ChName_RGB");
        if (!lang || !picture || !names)
            return std::nullopt;
        const std::string_view heading = HeadingFace(lang->culture);
        const auto title = [&](std::string_view k, float cap) {
            return FontText(heading, Plain(MenuText(lang->culture, k).value_or("")), px_for(heading, cap), White, Edge, 3.5f);
        };
        const auto gear_title = title("MES_SYS_UI_MENU_STATUS_EQUIPMENT", 20), accessories = title("MES_SYS_UI_MENU_STATUS_ACCESSORY", 13);
        if (!gear_title || !accessories)
            return std::nullopt;
        const Image half = MlbArt::Crop(*names, 0, luigi ? static_cast<int>(names->h / 2) : 0, static_cast<int>(names->w), static_cast<int>(names->h / 2));
        return A::GearPanel(luigi, *picture, half, *gear_title, *accessories);
    }
    if (part == "gearslot") {
        // gearslot/<slot 0..4>/<0 worn, 1 empty, 2 locked, 3 armed>/<gear>/<language>
        const int slot = Number(Next(rest)), look = Number(Next(rest));
        const std::string_view label = Next(rest);
        const Language* lang = FindLanguage(rest);
        if (!lang || slot < 0 || slot > 4 || look < 0 || look > 3)
            return std::nullopt;
        const std::string_view body = BodyFace(lang->culture);
        if (look == 2) {
            const auto lock = cell(Padlock);
            return lock ? std::optional<Image>{A::GearSlot(A::SlotLook::Locked, MlbArt::Trim(*lock), {})} : std::nullopt;
        }
        const auto slot_name = [&](const std::string& name) {
            return look == 3 ? wrapped(body, name, 13, A::GearTextW, White, Edge, 3, false) : wrapped(body, name, 13, A::GearTextW, Ink, {}, 0, false);
        };
        if (look == 1) {
            const auto icon = cell(SlotIcons[slot]);
            const auto name = slot_name(Plain(MenuText(lang->culture, "MES_SYS_UI_EQUIP_NOT").value_or("")));
            return icon && name ? std::optional<Image>{A::GearSlot(A::SlotLook::Worn, MlbArt::Trim(*icon), *name)} : std::nullopt;
        }
        const auto rows = GearData();
        const auto row = std::find_if(rows->begin(), rows->end(), [&](const MlbTables::EquipRow& r) { return r.label == label; });
        if (row == rows->end())
            return std::nullopt;
        const auto icon = cell(row->icon >= 0 ? row->icon : SlotIcons[slot]);
        const auto name = slot_name(Plain(MenuText(lang->culture, row->name).value_or(row->label)));
        return icon && name ? std::optional<Image>{A::GearSlot(look == 3 ? A::SlotLook::Armed : A::SlotLook::Worn, MlbArt::Trim(*icon), *name)} : std::nullopt;
    }
    if (part == "gearhint" || part == "gearmsg") {
        // gearhint/<language>: the guide on the bar; gearmsg/<worn|remove|current|gloves|accessory|away>/<language>[/<0 Mario,
        // 1 Luigi: the brother it names>]: a toast's line in its dark pill
        const std::string_view kind = part == "gearhint" ? "" : Next(rest);
        const Language* lang = FindLanguage(Next(rest));
        if (!lang)
            return std::nullopt;
        const GearLines& g = GearText(lang->culture);
        const std::string_view body = BodyFace(lang->culture);
        if (part == "gearhint") {
            int b = 0;
            const auto line = FontText(body, g.hint, px_for(body, 20), Cream, {}, 0, &b);
            if (!line)
                return std::nullopt;
            Image out = MlbArt::Blank(InfoW, InfoH);
            MlbArt::Blit(out, line->w > InfoW ? MlbArt::Scale(*line, InfoW, line->h) : *line, 0, static_cast<int>(InfoBase) - b);
            return out;
        }
        const std::string who = Plain(GameText(lang->culture, Number(rest) == 1 ? "MES_COM_CHARA_LUIGI" : "MES_COM_CHARA_MARIO").value_or(""));
        std::string text = kind == "worn"      ? Replace(std::string{g.worn}, "{0}", who)
                           : kind == "remove"  ? std::string{g.remove}
                           : kind == "current" ? Plain(GameText(lang->culture, "MES_SYS_UI_TOAST_MENU_EQUIP_02").value_or(""))
                           : kind == "gloves"  ? Plain(GameText(lang->culture, "MES_SYS_UI_TOAST_MENU_EQUIP_04").value_or(""))
                           : kind == "accessory" ? Plain(GameText(lang->culture, "MES_SYS_UI_TOAST_MENU_EQUIP_05").value_or(""))
                                                 : Replace(Plain(GameText(lang->culture, "MES_SYS_UI_TOAST_SOLOPARTY01").value_or("")), "{0}", who);
        const auto line = FontText(body, text, 30, White);
        if (!line)
            return std::nullopt;
        const float w = std::min<float>(line->w + 48.0f, GearToastW), h = static_cast<float>(GearToastH);
        Image out = MlbArt::Blank(GearToastW, GearToastH);
        MlbArt::FillRound(out, (GearToastW - w) / 2, 0, (GearToastW + w) / 2, h, h / 2, {0x07, 0x12, 0x30, 0xE0}, {0x07, 0x12, 0x30, 0xE0});
        const Image fitted = line->w > GearToastW - 48 ? MlbArt::Scale(*line, GearToastW - 48, line->h * (GearToastW - 48) / line->w) : *line;
        MlbArt::Blit(out, fitted, static_cast<int>(GearToastW - fitted.w) / 2, static_cast<int>(GearToastH - fitted.h) / 2);
        return out;
    }
    if (part == "gearghost") {
        // gearghost/<gear>: its icon as a finger drags it
        const auto rows = GearData();
        const auto row = std::find_if(rows->begin(), rows->end(), [&](const MlbTables::EquipRow& r) { return r.label == rest; });
        const auto icon = row == rows->end() ? std::nullopt : cell(row->icon >= 0 ? row->icon : 38);
        return icon ? std::optional<Image>{A::Ghost(MlbArt::Trim(*icon))} : std::nullopt;
    }
    if (part == "gearcell" || part == "gearinfo") {
        // gearcell/<gear>/<0 normal, 1 picked, 2 greyed>/<language>/<count>/<who wears it: 1 Mario, 2 Luigi, 3 both>,
        // gearinfo/<gear>/<language>
        const std::string_view label = Next(rest);
        const int look = part == "gearcell" ? Number(Next(rest)) : 0;
        const Language* lang = FindLanguage(Next(rest));
        const int count = part == "gearcell" ? Number(Next(rest)) : 0, marks = part == "gearcell" ? Number(rest) : 0;
        const auto rows = GearData();
        const auto row = std::find_if(rows->begin(), rows->end(), [&](const MlbTables::EquipRow& r) { return r.label == label; });
        if (!lang || row == rows->end() || look < 0 || look > 2)
            return std::nullopt;
        const std::string_view culture = lang->culture, body = BodyFace(culture);
        int b = 0;
        if (part == "gearinfo") {
            std::string text = MenuText(culture, row->explain).value_or("");
            for (std::size_t k = 0; k < row->bonus_values.size(); ++k)
                text = Replace(text, "{EquipmentEffectVal" + std::to_string(k) + "}", std::to_string(row->bonus_values[k]));
            Image out = MlbArt::Blank(InfoW, InfoH);
            float y = InfoBase;
            for (const std::string& line : Lines(text)) {
                if (const auto img = RichText(body, line, px_for(body, 20), Cream, {}, 0, &b))
                    MlbArt::Blit(out, img->w > InfoW ? MlbArt::Scale(*img, InfoW, img->h) : *img, 0, static_cast<int>(y) - b);
                y += InfoPitch;
            }
            return out;
        }
        const std::string name = Plain(MenuText(culture, row->name).value_or(row->label));
        const auto text = cell_name(body, name);
        const auto icon = cell(row->icon >= 0 ? row->icon : 38);
        if (!text || !icon)
            return std::nullopt;
        Image out = A::Cell(MlbArt::Trim(*icon), *text, static_cast<A::Look>(look), CellW, CellH);
        if (count > 0)
            if (const auto n = FontText(Numbers, std::to_string(count), px_for(Numbers, 17), CountInk, White, 3))
                MlbArt::Blit(out, *n, CountRight - static_cast<int>(n->w), CountFoot - static_cast<int>(n->h));
        // who wears it: the game's M and L marks down the top left corner
        int y = 6;
        for (const int who : {1, 2})
            if (marks & who)
                if (const auto mark = UiTexture(std::string{"Shop/Textures/UiTX_Shop_EquipIcon_"} + (who == 1 ? "M" : "L"))) {
                    MlbArt::Blit(out, MlbArt::Scale(*mark, 24, 24), 6, y);
                    y += 26;
                }
        return out;
    }
    if (part == "panel") {
        // panel/<0 Mario, 1 Luigi>/<language>
        const bool luigi = Number(Next(rest)) == 1;
        const Language* lang = FindLanguage(rest);
        const auto picture = UiTexture(std::string{"MainMenu/Textures/UiTX_MainMenu_Chara_"} + (luigi ? "Luigi" : "Mario"));
        const auto names = UiTexture("Common/Textures/UiTX_Common_ChName_RGB");
        const auto dot = UiTexture("Common/Textures/UiTX_Common_DotLine");
        if (!lang || !picture || !names || !dot)
            return std::nullopt;
        const std::string_view heading = HeadingFace(lang->culture);
        std::vector<A::Row> rows;
        for (int k = 0; k < 6; ++k) {
            const auto icon = cell(StatIcons[k]);
            const auto label = FontText(heading, Plain(MenuText(lang->culture, std::string{"MES_SYS_UI_MENU_STATUS_"} + StatLabels[k]).value_or(StatLabels[k])),
                                        px_for(heading, 15), White, Edge, 3.5f);
            if (!icon || !label)
                return std::nullopt;
            rows.push_back({MlbArt::Trim(*icon), *label});
        }
        const Image half = MlbArt::Crop(*names, 0, luigi ? static_cast<int>(names->h / 2) : 0, static_cast<int>(names->w), static_cast<int>(names->h / 2));
        return A::Panel(luigi, *picture, half, rows, *dot);
    }
    const auto data = ItemData();
    if (part == "ghost") {
        // ghost/<item>: its icon as a finger drags it
        const auto item = std::find_if(data->begin(), data->end(), [&](const ItemEntry& e) { return e.row.label == rest; });
        const auto icon = item == data->end() ? std::nullopt : cell(item->row.icon > 0 ? item->row.icon : TabIcons[std::clamp(item->tab, 0, 3)]);
        return icon ? std::optional<Image>{A::Ghost(MlbArt::Trim(*icon))} : std::nullopt;
    }
    if (part == "cell" || part == "info") {
        // cell/<item>/<0 normal, 1 picked, 2 greyed>/<language>[/<count>], info/<item>/<language>
        const std::string_view label = Next(rest);
        const int look = part == "cell" ? Number(Next(rest)) : 0;
        const Language* lang = FindLanguage(Next(rest));
        const int count = rest.empty() ? 0 : Number(rest);
        const auto item = std::find_if(data->begin(), data->end(), [&](const ItemEntry& e) { return e.row.label == label; });
        if (!lang || item == data->end() || look < 0 || look > 2)
            return std::nullopt;
        const std::string_view culture = lang->culture, body = BodyFace(culture);
        int b = 0;
        if (part == "info") {
            // the explanation with its value in, a line at each of its own breaks
            std::string text = MenuText(culture, item->row.explain).value_or("");
            for (std::size_t k = 0; k < item->row.values.size(); ++k)
                text = Replace(text, "{ItemEffectVal" + std::to_string(k) + "}", std::to_string(item->row.values[k]));
            Image out = MlbArt::Blank(InfoW, InfoH);
            float y = InfoBase;
            for (const std::string& line : Lines(text)) {
                if (const auto img = RichText(body, line, px_for(body, 20), Cream, {}, 0, &b))
                    MlbArt::Blit(out, img->w > InfoW ? MlbArt::Scale(*img, InfoW, img->h) : *img, 0, static_cast<int>(y) - b);
                y += InfoPitch;
            }
            return out;
        }
        const auto text = cell_name(body, Plain(MenuText(culture, item->row.name).value_or(std::string{label})));
        if (!text)
            return std::nullopt;
        // a valuable has no icon of its own (cell 0): its tab's star
        const auto icon = cell(item->row.icon > 0 ? item->row.icon : TabIcons[std::clamp(item->tab, 0, 3)]);
        if (!icon)
            return std::nullopt;
        Image out = A::Cell(MlbArt::Trim(*icon), *text, static_cast<A::Look>(look), CellW, CellH);
        // the count at the icon's foot right
        if (count > 0)
            if (const auto n = FontText(Numbers, std::to_string(count), px_for(Numbers, 17), CountInk, White, 3))
                MlbArt::Blit(out, *n, CountRight - static_cast<int>(n->w), CountFoot - static_cast<int>(n->h));
        return out;
    }
    return std::nullopt;
}

} // namespace MlbAssets
