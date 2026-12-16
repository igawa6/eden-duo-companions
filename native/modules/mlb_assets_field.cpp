// SPDX-FileCopyrightText: Copyright 2026 Fab
// SPDX-License-Identifier: GPL-3.0-or-later
// The field page's pictures: the guide map, its icons, the brothers' markers, the header (sea, island, objective),
// the section tabs, the bar and its buttons, the hint. Texts follow the game's language; "Map" and the hint are the
// module's own (the game has no such texts).
#include <algorithm>
#include <charconv>
#include <cmath>
#include <cstring>

#include "mlb_assets.h"
#include "mlb_field_art.h"

namespace MlbAssets {
namespace {

using MlbArt::Rgba;
using u32 = std::uint32_t;

const std::string Ui = "Vermillion/Content/Resources/UI/";

constexpr Rgba Cream{0xFB, 0xFA, 0xC9}, Rim{0x73, 0x23, 0x00}, Goal{0xFA, 0xF9, 0xC8}, White{0xFF, 0xFF, 0xFF},
               Night{0x07, 0x12, 0x30};

// The game's two UI faces per language: headings, labels and numbers (FOT-YurukaStd-UB_Font) and guide texts
// (FOT-RodinNTLGPro typeface B), with their Korean and Chinese faces.
struct Faces {
    std::string_view culture, heading, body;
};
constexpr Faces CjkFaces[]{{"ko", "KOYU003_AsiaKPKS-R", "KOSB004_AsiaKSDNR-M"},
                           {"zh-Hans", "CKYU003_DFP_GBHBC", "CKSB003_DFP_GB_Y7"},
                           {"zh-Hant", "CHYU003_DFPT_HB9", "CHSB004_DFPT_R5"},
                           {"ja", "FOT-YurukaStd-UB", "FOT-SeuratProN-B"}};

Faces FacesOf(std::string_view culture) {
    for (const Faces& f : CjkFaces)
        if (f.culture == culture)
            return f;
    return {culture, "FOT-YurukaStd-UB", "nintendoP_Seurat-B_003"};
}

// "Map" (the tab) and the bar's hint in each of the game's languages, the Ocean Map's three-line hint, the warp's
// "select a current first" and the "trip confirmed" of a second tap (the companion's own texts, in each language's own word for a
// current and the game's address)
struct Own {
    std::string_view culture, map, hint;
    std::array<std::string_view, 3> ocean;
    std::string_view pick, trip;
};
constexpr Own OwnTexts[]{
    {"it", "Mappa", "Scorri la mappa per vedere di più!",
     {"Scorri la mappa per vedere di più.", "Tocca una corrente per selezionarla.", "Toccala di nuovo per confermare."},
     "Seleziona una corrente prima.", "Viaggio confermato!"},
    {"en-GB", "Map", "Scroll the map to inspect more!",
     {"Scroll the Map to Inspect More.", "Tap a current to select it.", "Tap the current again to confirm."},
     "Select a current first.", "Trip confirmed!"},
    {"en-US", "Map", "Scroll the map to inspect more!",
     {"Scroll the Map to Inspect More.", "Tap a current to select it.", "Tap the current again to confirm."},
     "Select a current first.", "Trip confirmed!"},
    {"de", "Karte", "Verschiebe die Karte, um mehr zu sehen!",
     {"Verschiebe die Karte, um mehr zu sehen.", "Tippe auf eine Strömung, um sie zu wählen.", "Tippe sie erneut an, um zu bestätigen."},
     "Wähle zuerst eine Strömung.", "Reise bestätigt!"},
    {"fr", "Carte", "Faites glisser la carte pour en voir plus !",
     {"Faites glisser la carte pour en voir plus.", "Touchez un courant pour le choisir.", "Touchez-le à nouveau pour confirmer."},
     "Choisissez d'abord un courant.", "Voyage confirmé !"},
    {"fr-CA", "Carte", "Fais glisser la carte pour en voir plus!",
     {"Fais glisser la carte pour en voir plus.", "Touche un courant pour le choisir.", "Touche-le à nouveau pour confirmer."},
     "Choisis d'abord un courant.", "Voyage confirmé!"},
    {"es", "Mapa", "¡Desliza el mapa para ver más!",
     {"Desliza el mapa para ver más.", "Toca una corriente para seleccionarla.", "Tócala de nuevo para confirmar."},
     "Selecciona una corriente primero.", "¡Viaje confirmado!"},
    {"es-419", "Mapa", "¡Desliza el mapa para ver más!",
     {"Desliza el mapa para ver más.", "Toca una corriente para seleccionarla.", "Tócala de nuevo para confirmar."},
     "Selecciona una corriente primero.", "¡Viaje confirmado!"},
    {"pt-BR", "Mapa", "Deslize o mapa para ver mais!",
     {"Deslize o mapa para ver mais.", "Toque em uma corrente para selecioná-la.", "Toque nela de novo para confirmar."},
     "Selecione uma corrente primeiro.", "Viagem confirmada!"},
    {"nl", "Kaart", "Schuif de kaart om meer te zien!",
     {"Schuif de kaart om meer te zien.", "Tik op een stroming om die te kiezen.", "Tik er nog eens op om te bevestigen."},
     "Kies eerst een stroming.", "Reis bevestigd!"},
    {"ja", "マップ", "マップを動かして、くわしく見てみよう！",
     {"マップを動かして、くわしく見てみよう。", "海流をタッチして選ぼう。", "もう一度タッチして決定しよう。"}, "先に海流を選ぼう。", "航路を決定しました！"},
    {"ko", "지도", "지도를 움직여서 자세히 살펴보세요!",
     {"지도를 움직여서 자세히 살펴보세요.", "해류를 터치해서 선택하세요.", "한 번 더 터치해서 결정하세요."}, "먼저 해류를 선택하세요.", "항로를 결정했어요!"},
    {"zh-Hans", "地图", "拖动地图，查看更多地方吧！",
     {"拖动地图，查看更多地方吧。", "点击洋流进行选择。", "再次点击即可确定。"}, "请先选择一条洋流。", "航线已确定！"},
    {"zh-Hant", "地圖", "拖動地圖，查看更多地方吧！",
     {"拖動地圖，查看更多地方吧。", "點擊海流進行選擇。", "再次點擊即可確定。"}, "請先選擇一條海流。", "航線已確定！"},
};

const Own& OwnOf(std::string_view culture) {
    for (const Own& o : OwnTexts)
        if (o.culture == culture)
            return o;
    return OwnTexts[1];
}

// the guide map icon types' pictures, as the map widget's IconImageSettings gives them (UiWD_GuideMapIcon): GuideMapIconType
// value and UiTX_Icon cell number (72 px cells, 16 to a row)
struct IconTex {
    int type, cell;
};
constexpr IconTex IconCells[]{{4, 164},  {5, 162},  {6, 161},  {7, 160},  {8, 229},  {9, 163},  {10, 224}, {11, 175},
                              {12, 190}, {13, 165}, {14, 166}, {15, 167}, {16, 225}, {17, 168}, {18, 169}, {19, 170},
                              {20, 171}, {21, 228}, {22, 172}, {23, 226}, {24, 227}, {25, 174}};

// the section tabs' icons and the names the selected one shows (gametext keys; the map's is the module's own)
struct TabArt {
    std::string_view path;
    u32 x, y, size;
    std::string_view name;
};
constexpr TabArt Tabs[]{{"", 0, 0, 0, ""},
                        {"", 0, 0, 0, "MES_SYS_UI_CANNON_GUIDE_04"},
                        {"MainMenu/Textures/UiTX_Menu_Challenge_Badge", 200, 3600, 200, "MES_SYS_UI_MENU_CHALLENGE"},
                        {"Shop/Textures/UiTX_Shop_TopIcon", 0, 200, 200, "MES_SYS_UI_MENU_ITEM"},
                        {"Shop/Textures/UiTX_Shop_TopIcon", 0, 400, 200, "MES_SYS_UI_MENU_EQUIP"},
                        {"Common/Textures/UiTX_Icon", 648, 1008, 72, "MES_BTL_CMDTIPS_PLUG"},
                        {"3D_mesh/Textures/UiTX_3DMesh_Icon_Sprite", 0, 0, 128, "MES_SYS_UI_MENU_SUBSTORY"},
                        {"Common/Textures/UiTX_Icon", 0, 216, 72, ""},
                        {"", 0, 0, 0, "MES_SYS_UI_MENU_CONFIG"}};

// fixed boxes for texts, so the page's rects never stretch them: the picture is laid in at `align` (0 left, 1 right).
// The island's name and the objective share the header's width without meeting.
constexpr u32 SeaW = 560, SeaH = 46, IslandW = 500, IslandH = 64, GoalW = 600, GoalH = 87, HintW = 700, HintH = 66;
// pins: the planted one's picture (the picked one's is half as large again), the dragged ghost's
constexpr u32 PinPx = 96, DraggedPinW = 120, DraggedPinH = 230;
// the pin count's digits, each centred in a box of its own (native MlbMapPins lays them DigitPitch apart)
constexpr u32 PinDigitW = 40, PinDigitH = 56;
// the objective: Seurat B 25 px, lines 1.18 em apart, on a pill one row (57 px) taller per line, at least 521 wide
constexpr float GoalPx = 25, GoalLeading = 1.18f;
constexpr u32 GoalRow = 57, GoalMinW = 521;

Image Boxed(const Image& img, u32 w, u32 h, float align) {
    Image out = MlbArt::Blank(w, h);
    const Image fit = img.w > w || img.h > h
                          ? MlbArt::Scale(img, std::min(w, img.w * h / std::max(img.h, 1u)), std::min(h, img.h * w / std::max(img.w, 1u)))
                          : img;
    MlbArt::Blit(out, fit, static_cast<int>(std::lround((w - fit.w) * align)), static_cast<int>(h - fit.h) / 2);
    return out;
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

// the code point at byte `i` of UTF-8 `s`, and its length
char32_t CodeAt(std::string_view s, std::size_t i, std::size_t& n) {
    const auto c = static_cast<unsigned char>(s[i]);
    n = c < 0x80 ? 1 : c < 0xE0 ? 2 : c < 0xF0 ? 3 : 4;
    if (i + n > s.size()) {
        n = 1;
        return 0xFFFD;
    }
    char32_t cp = n == 1 ? c : c & (0x7F >> n);
    for (std::size_t k = 1; k < n; ++k)
        cp = cp << 6 | (static_cast<unsigned char>(s[i + k]) & 0x3F);
    return cp;
}

// kana, CJK ideographs and full-width forms: Japanese and Chinese lines break between any two of them
bool Ideographic(char32_t c) {
    return (c >= 0x3000 && c <= 0x30FF) || (c >= 0x3400 && c <= 0x9FFF) || (c >= 0xFF00 && c <= 0xFFEF);
}

} // namespace

std::vector<Break> Breaks(std::string_view text) {
    constexpr std::u32string_view Closing{U"、。，．・：；？！ー）」』】〉》…ぁぃぅぇぉっゃゅょァィゥェォッャュョ"}, Opening{U"（「『【〈《"},
        Stops{U"。、，．！？：；」』）!?.,;:"};
    std::vector<Break> out;
    char32_t prev = U' ';
    for (std::size_t i = 0, n = 0; i < text.size(); i += n) {
        const char32_t c = CodeAt(text, i, n);
        const bool space = c == U' ' || c == U'　', stop = Stops.find(prev) != std::u32string_view::npos;
        if (space && i > 0 && i + n < text.size())
            out.push_back({i, i + n, stop});
        else if (!space && prev != U'　' && Ideographic(prev) && Ideographic(c) && Closing.find(c) == std::u32string_view::npos &&
                 Opening.find(prev) == std::u32string_view::npos)
            out.push_back({i, i, stop});
        prev = c;
    }
    return out;
}

namespace {

// `text` on one line when it fits `room` px, else on two that do (the font shrinks when no break allows that): the
// break as late as the first line fits `fill` px (or the most even split, if wider), so a short second line keeps
// to the left like a paragraph's and the pill does not turn into a narrow column; a break after a phrase's end
// instead, when its first line is about as long
struct Lines {
    std::vector<std::string> text;
    float px;
};
Lines Wrap(Store& store, std::string_view font, std::string_view text, float px, float room, float fill) {
    const float whole = store.TextWidth(font, text, px);
    const auto breaks = Breaks(text);
    if (whole <= room || breaks.empty())
        return {{std::string{text}}, whole <= room ? px : px * room / whole};
    std::vector<std::pair<float, float>> widths;
    float even = whole;
    for (const Break& b : breaks) {
        widths.emplace_back(store.TextWidth(font, text.substr(0, b.end), px), store.TextWidth(font, text.substr(b.next), px));
        even = std::min(even, std::max(widths.back().first, widths.back().second));
    }
    const float scale = std::min(1.0f, room / even), fit = room / scale, limit = std::min(room, std::max(even * scale, fill)) / scale;
    std::size_t at = 0;
    for (std::size_t k = 0; k < breaks.size(); ++k)
        if (widths[k].first <= limit && widths[k].second <= fit)
            at = k;
    float nearest = fit / 4;
    for (std::size_t k = 0, greedy = at; k < breaks.size(); ++k)
        if (const float d = std::abs(widths[k].first - widths[greedy].first);
            breaks[k].stop && widths[k].first <= fit && widths[k].second <= fit && d <= nearest)
            nearest = d, at = k;
    return {{std::string{text.substr(0, breaks[at].end)}, std::string{text.substr(breaks[at].next)}}, px * scale};
}

} // namespace

void Store::ListGuideMaps() {
    std::vector<std::string> maps;
    {
        std::scoped_lock lock{mutex};
        if (!Open())
            return;
        container.Walk([&](const std::string& path, std::uint32_t) {
            if (path.find("/GuideMap/MapData/") != std::string::npos && path.find("/GuideMapData_") != std::string::npos &&
                path.ends_with(".uasset"))
                maps.push_back(path);
        });
    }
    std::sort(maps.begin(), maps.end());
    std::scoped_lock lock{maps_mutex};
    guide_maps = std::move(maps);
}

int Store::MapNumber(std::string_view data_path) {
    std::scoped_lock lock{maps_mutex};
    const auto it = std::lower_bound(guide_maps.begin(), guide_maps.end(), data_path);
    return it != guide_maps.end() && *it == data_path ? static_cast<int>(it - guide_maps.begin()) + 1 : 0;
}

std::optional<std::array<float, 4>> Store::MapBox(const std::string& path) {
    std::scoped_lock lock{boxes_mutex};
    const auto it = map_boxes.find(path);
    return it != map_boxes.end() ? std::optional{it->second} : std::nullopt;
}

std::optional<Image> Store::MakeHeader(std::string_view key) {
    std::string_view rest = key;
    const std::string_view part = Next(rest);
    if (part == "icon") {
        // the island's picture: hdr/icon/<cell> of UiTX_Icon_Island_Large (280 px cells, 4 to a row, 11 rows)
        const int i = Number(rest);
        const auto cell = i >= 0 && i < 44 ? UiRegion("Common/Textures/UiTX_Icon_Island_Large", i % 4 * 280, i / 4 * 280, 280, 280)
                                           : std::nullopt;
        if (!cell)
            return std::nullopt;
        const Image ink = MlbArt::Trim(*cell);
        return Boxed(MlbArt::Scale(ink, 86, 86 * ink.h / ink.w), 96, 80, 0.5f);
    }
    const Language* lang = FindLanguage(Next(rest));
    if (!lang)
        return std::nullopt;
    const Faces faces = FacesOf(lang->culture);
    if (part == "sea") {
        const int sea = Number(rest);
        const auto text = sea >= 1 && sea <= 5 ? GameText(lang->culture, "MES_COM_SEA_NAME_00" + std::to_string(sea)) : std::nullopt;
        const auto img = text ? Heading(*text, 26, 3, 1.5f, SeaW, faces.heading) : std::nullopt;
        return img ? std::optional{Boxed(*img, SeaW, SeaH, 0)} : std::nullopt;
    }
    if (part == "island") {
        // the area's name: the gametext key its GuideMapData holds (MES_COM_LAND_NAME_*)
        std::vector<std::uint8_t> pkg;
        {
            std::scoped_lock lock{mutex};
            const auto e = Open() ? container.Find(rest) : std::nullopt;
            if (!e || !container.Read(*e, pkg))
                return std::nullopt;
        }
        constexpr std::string_view Prefix{"MES_COM_LAND_NAME_"};
        const auto at = std::search(pkg.begin(), pkg.end(), Prefix.begin(), Prefix.end());
        if (at == pkg.end())
            return std::nullopt;
        const std::string name_key(at, std::find(at, pkg.end(), 0));
        const auto text = GameText(lang->culture, name_key);
        const auto img = text ? Heading(*text, 39, 4, 2, IslandW, faces.heading) : std::nullopt;
        return img ? std::optional{Boxed(*img, IslandW, IslandH, 0)} : std::nullopt;
    }
    if (part == "goal") {
        namespace F = MlbFieldArt;
        const auto text = GameText(lang->culture, rest);
        const auto pin = UiRegion("Common/Textures/UiTX_Icon", 288, 720, 72, 72);
        if (!text || !pin)
            return std::nullopt;
        constexpr float Frame = GoalRow * (F::GoalPad + F::GoalPin + F::GoalGap + F::GoalEnd);
        const Lines lines = Wrap(*this, faces.body, *text, GoalPx, GoalW - Frame, GoalMinW - Frame);
        // the lines' baselines one pitch apart
        const float pitch = lines.px * GoalLeading;
        std::vector<Image> rows;
        std::vector<int> ys;
        u32 w = 0, h = 0;
        int first = 0;
        for (const std::string& line : lines.text) {
            int base = 0;
            auto row = FontText(faces.body, line, lines.px, Goal, {}, 0, &base);
            if (!row)
                return std::nullopt;
            if (rows.empty())
                first = base;
            ys.push_back(std::max(0, first + static_cast<int>(std::lround(rows.size() * pitch)) - base));
            w = std::max(w, row->w), h = std::max(h, ys.back() + row->h);
            rows.push_back(std::move(*row));
        }
        Image block = MlbArt::Blank(w, h);
        for (std::size_t i = 0; i < rows.size(); ++i)
            MlbArt::Blit(block, rows[i], 0, ys[i]);
        const auto pill_h = static_cast<u32>(std::lround(GoalRow + (rows.size() - 1) * pitch));
        const Image pill = F::GoalPill(MlbArt::Trim(*pin), block, GoalRow, std::min(pill_h, GoalH), GoalMinW);
        // along the box's top, so a one-line pill stays where the sketch has it
        Image out = MlbArt::Blank(GoalW, GoalH);
        MlbArt::Blit(out, pill, static_cast<int>(GoalW) - static_cast<int>(pill.w), 0);
        return out;
    }
    return std::nullopt;
}

std::string_view BodyFace(std::string_view culture) {
    return FacesOf(culture).body;
}

std::string_view HeadingFace(std::string_view culture) {
    return FacesOf(culture).heading;
}

std::optional<std::uint32_t> Store::TabWidth(std::string_view name_key) {
    std::scoped_lock lock{tabs_mutex};
    const auto it = tab_widths.find(name_key);
    return it != tab_widths.end() ? std::optional{it->second} : std::nullopt;
}

std::string_view PickFirst(std::string_view culture) {
    return OwnOf(culture).pick;
}

std::string_view TapAgain(std::string_view culture) {
    return OwnOf(culture).ocean[2];
}

std::string_view TripConfirmed(std::string_view culture) {
    return OwnOf(culture).trip;
}

std::optional<Image> Store::MakeField(std::string_view key) {
    std::string_view rest = key;
    const std::string_view part = Next(rest);
    if (part == "map") {
        // the area's map picture in the pause map's colours, and the island's box in it for the page's whole view
        const auto mask = [&] {
            std::scoped_lock lock{mutex};
            return Open() ? Texture(std::string{rest}) : std::nullopt;
        }();
        if (!mask)
            return std::nullopt;
        const MlbFieldArt::Box box = MlbFieldArt::IslandBox(*mask, 0);
        {
            std::scoped_lock lock{boxes_mutex};
            map_boxes[std::string{rest}] = {static_cast<float>(box.x) / mask->w, static_cast<float>(box.y) / mask->h,
                                            static_cast<float>(box.x + box.w) / mask->w, static_cast<float>(box.y + box.h) / mask->h};
        }
        return MlbFieldArt::GuideMap(*mask, mask->w, mask->h);
    }
    if (part == "mapicon") {
        // mapicon/<type>[/<language>]: the save block reads "G" in Spanish and "O" in Dutch
        // (UiWD_GuideMapIcon.SpanishSaveBlockIndex, DutchSaveBlockIndex)
        const int type = Number(Next(rest));
        const Language* lang = rest.empty() ? nullptr : FindLanguage(rest);
        int cell = -1;
        for (const IconTex& t : IconCells)
            if (t.type == type)
                cell = t.cell;
        if (type == SaveBlockIcon && lang)
            cell = lang->culture.starts_with("es") ? 177 : lang->culture == "nl" ? 176 : cell;
        const auto icon = cell >= 0 ? UiRegion("Common/Textures/UiTX_Icon", cell % 16 * 72, cell / 16 * 72, 72, 72) : std::nullopt;
        // Connie's nest glows on the game's map (Emphasis_Glowing): a still frame of it
        return icon && type == ConnieNestIcon ? std::optional{MlbFieldArt::Glowing(MlbArt::Trim(*icon), 72)} : icon;
    }
    if (part == "bro") {
        // Mario or Luigi (UiTX_Icon_Face_SizeL, 128 px cells) with his arrow, in 32 directions
        const bool luigi = Next(rest) == "l";
        const int dir = Number(rest);
        const auto face = dir >= 0 && dir < 32 ? UiRegion("Common/Textures/UiTX_Icon_Face_SizeL", luigi ? 128 : 0, 0, 128, 128) : std::nullopt;
        return face ? std::optional{MlbFieldArt::BroMarker(*face, luigi, dir * 11.25f, 64)} : std::nullopt;
    }
    if (part == "hdr")
        return MakeHeader(rest);
    if (part == "tab") {
        // tab/body/<0 idle, 1 selected>/<width>, tab/icon/<index>, tab/name/<index>/<language>/<the row's room for the
        // picked tab>
        const std::string_view what = Next(rest);
        if (what == "body") {
            const bool selected = Next(rest) == "1";
            const int w = Number(rest);
            return w >= static_cast<int>(MlbFieldArt::TabW) && w <= static_cast<int>(MlbFieldArt::TabMaxW)
                       ? std::optional{MlbFieldArt::TabBody(static_cast<u32>(w), selected)}
                       : std::nullopt;
        }
        const int index = Number(Next(rest));
        if (index < 0 || index >= static_cast<int>(std::size(Tabs)))
            return std::nullopt;
        const TabArt& art = Tabs[static_cast<std::size_t>(index)];
        if (what == "icon") {
            std::optional<Image> icon = index == 0 ? Make("icon/map") : index == 1 ? Chart() : index == 8 ? Make("icon/gear")
                                                                                                        : UiRegion(art.path, art.x, art.y, art.size, art.size);
            // the medal, tall, kept under the tab's light rim
            return icon ? std::optional{MlbFieldArt::TabIcon(index >= 2 && index != 8 ? MlbArt::Trim(*icon) : *icon, index == 2 ? 72.0f : 84.0f)}
                        : std::nullopt;
        }
        const Language* lang = FindLanguage(Next(rest));
        const int room = Number(rest);
        const auto icon = what == "name" && lang && room > 0 ? Make("tab/icon/" + std::to_string(index)) : std::nullopt;
        if (!icon)
            return std::nullopt;
        // the name over the tab, and the tab's width for the page
        const auto laid = [&](const Image& name, bool two_lines) {
            u32 width = 0;
            Image out = MlbFieldArt::TabName(name, *icon, static_cast<float>(room), two_lines, width);
            std::scoped_lock lock{tabs_mutex};
            tab_widths[std::string{key}] = width;
            return out;
        };
        const auto text = index == 0 ? std::optional{std::string{OwnOf(lang->culture).map}} : GameText(lang->culture, art.name);
        if (!text)
            return std::nullopt;
        const std::string_view face = FacesOf(lang->culture).heading;
        // a second word goes on a second line, both centred
        const std::size_t space = text->find(' ');
        if (space == std::string::npos) {
            const auto name = FontText(face, *text, 44, Cream, Rim, 4.5f);
            return name ? std::optional{laid(*name, false)} : std::nullopt;
        }
        constexpr float Px = 38, Step = 39;
        int b1{}, b2{};
        const auto first = FontText(face, text->substr(0, space), Px, Cream, Rim, 4.5f, &b1);
        const auto second = FontText(face, text->substr(space + 1), Px, Cream, Rim, 4.5f, &b2);
        if (!first || !second)
            return std::nullopt;
        const int y2 = b1 + static_cast<int>(Step) - b2;
        Image both = MlbArt::Blank(std::max(first->w, second->w), static_cast<u32>(std::max<int>(first->h, y2 + static_cast<int>(second->h))));
        MlbArt::Blit(both, *first, static_cast<int>(both.w - first->w) / 2, 0);
        MlbArt::Blit(both, *second, static_cast<int>(both.w - second->w) / 2, y2);
        return laid(both, true);
    }
    if (part == "zr") {
        // the gold pipe's button: the game's cream ZR (UiTX_Common_InputGuideBtn: 64 px cells, third column, row 7)
        const auto zr = UiRegion("Common/Textures/UiTX_Common_InputGuideBtn", 128, 448, 64, 64);
        return zr ? std::optional{MlbArt::Trim(*zr)} : std::nullopt;
    }
    if (part == "bar")
        return MlbFieldArt::Bar(1214, 164);
    if (part == "clear")
        return MlbArt::Blank(1, 1);
    if (part == "btn") {
        // btn/<zoom_in|zoom_out|fast_on|fast_off|warp>[/off], btn/pin/<pins left>[/lit]
        namespace F = MlbFieldArt;
        const std::string_view name = Next(rest);
        const auto icon = name == "zoom_in" || name == "zoom_out" || name == "pin" ? DrawIcon(name)
                          : name == "fast_on" || name == "fast_off"             ? FastIcon(name == "fast_on")
                          : name == "warp"                                      ? WarpIcon()
                                                                                : std::nullopt;
        if (!icon)
            return std::nullopt;
        if (name != "pin")
            return F::SquareButton(*icon, nullptr, 134, 128, rest == "off" ? F::Look::Off : F::Look::Normal);
        // btn/pin/base[/lit|/off]: the pin above room for the count, whose digits are pictures of their own
        if (Next(rest) != "base")
            return std::nullopt;
        const Image room = MlbArt::Blank(1, PinDigitH);
        return F::SquareButton(*icon, &room, 134, 128, rest == "lit" ? F::Look::Lit : rest == "off" ? F::Look::Off : F::Look::Normal);
    }
    if (part == "pin") {
        // the map's pins: planted, picked (first tap), dragged (the ghost over the finger); the count's digits
        namespace F = MlbFieldArt;
        const std::string_view kind = Next(rest);
        if (kind == "digit") {
            const int d = Number(rest);
            const auto digit = d >= 0 && d <= 9 ? FontText("FOT-YurukaStd-UB", std::to_string(d), 40, White, Night, 5) : std::nullopt;
            return digit ? std::optional{Boxed(*digit, PinDigitW, PinDigitH, 0.5f)} : std::nullopt;
        }
        const auto pin = DrawIcon("pin", 2);
        if (!pin)
            return std::nullopt;
        if (kind == "planted")
            return F::PlantedPin(*pin, PinPx);
        if (kind == "picked")
            return F::PickedPin(*pin, PinPx * 3 / 2);
        if (kind == "dragged")
            return F::DraggedPin(*pin, DraggedPinW, DraggedPinH);
        return std::nullopt;
    }
    if (part == "hint" && rest.starts_with("ocean/")) {
        // the Ocean Map's hint: three lines, as the sketch lays them
        const Language* lang = FindLanguage(rest.substr(6));
        if (!lang)
            return std::nullopt;
        constexpr std::uint32_t Room = 560, Pitch = 40;
        std::optional<Image> lines[3];
        std::uint32_t widest = 0;
        for (int i = 0; i < 3; ++i)
            if ((lines[i] = FontText(FacesOf(lang->culture).body, OwnOf(lang->culture).ocean[static_cast<std::size_t>(i)], 31, White, Night, 4)))
                widest = std::max(widest, lines[i]->w);
        // a line too long shrinks all three alike
        const float k = widest > Room ? static_cast<float>(Room) / widest : 1;
        Image out = MlbArt::Blank(Room, Pitch * 3 + 10);
        for (int i = 0; i < 3; ++i)
            if (lines[i]) {
                const Image line = k < 1 ? MlbArt::Scale(*lines[i], std::max(1u, static_cast<std::uint32_t>(lines[i]->w * k)),
                                                          std::max(1u, static_cast<std::uint32_t>(lines[i]->h * k)))
                                         : *lines[i];
                MlbArt::Blit(out, line, 0, static_cast<int>(Pitch * i + Pitch / 2 + 5) - static_cast<int>(line.h / 2));
            }
        return out;
    }
    if (part == "hint") {
        const Language* lang = FindLanguage(rest);
        if (!lang)
            return std::nullopt;
        const auto text = FontText(FacesOf(lang->culture).body, OwnOf(lang->culture).hint, 42, White, Night, 5);
        return text ? std::optional{Boxed(*text, HintW, HintH, 0)} : std::nullopt;
    }
    return std::nullopt;
}

} // namespace MlbAssets
