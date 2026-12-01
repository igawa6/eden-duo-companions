// SPDX-FileCopyrightText: Copyright 2026 Fab
// SPDX-License-Identifier: GPL-3.0-or-later
// The battle page's pictures: each brother's logbook with his battle stats, a sticky note over a
// stat a battle change has moved (the game's arrow) and his ailment, its name, a few words and the lifebuoy filled to the
// chance it ends at his next turn; the bar with the words of the buttons that work now; the game's buttons; the Battle
// Plugs button made of the plug command block's own face, grey when it does nothing.
#include <algorithm>
#include <array>
#include <charconv>
#include <cmath>
#include <string>
#include <vector>

#include "mlb_assets.h"
#include "mlb_battle_art.h"
#include "mlb_battle_layout.h"
#include "mlb_field_art.h"

namespace MlbAssets {
namespace {

using u32 = std::uint32_t;
using MlbArt::Rgba;
namespace A = MlbBattleArt;
namespace B = MlbBattle;
constexpr Rgba Cream{0xFA, 0xF9, 0xC8};

struct Look {
    int id;
    std::string_view name_key;
    u32 icon_x, icon_y; // UiTX_Icon cell
    Rgba tint, ink;
    int words; // index in Words::what
};
constexpr Look Looks[]{
    {B::Tumble, "GLO_1_MES_MENU_HELP_BTL_610_DESC_030", 144, 216, {0xB8, 0x86, 0x48}, {0x9A, 0x62, 0x28}, 0},
    {B::Vertigo, "GLO_2_MES_MENU_HELP_BTL_610_DESC_030", 288, 864, {0xFF, 0xD2, 0x28}, {0xC8, 0x8A, 0x00}, 1},
    {B::Burn, "GLO_3_MES_MENU_HELP_BTL_610_DESC_030", 360, 864, {0xFF, 0x4E, 0x1E}, {0xD8, 0x3A, 0x0C}, 2},
    {B::Freeze, "GLO_4_MES_MENU_HELP_BTL_610_DESC_030", 432, 864, {0x3C, 0xA0, 0xFF}, {0x1C, 0x72, 0xD6}, 3},
    {B::Isolated, "GLO_MES_MENU_HELP_BTL_615_TITLE", 936, 864, {0x86, 0x2E, 0xC0}, {0x66, 0x1C, 0x96}, 4},
};
const Look* LookOf(int id) {
    for (const Look& l : Looks)
        if (l.id == id)
            return &l;
    return nullptr;
}

// the module's own words (the game has none for these), with the game's names for its moves, items and stats in each
// language; the percent sign as each language's texts write it
struct Words {
    std::string_view culture, recovery, next_turn, if_hit, next_loss, none, pct;
    std::string_view what[5]; // Tumble, Vertigo, Burn, Freeze, Isolated
};
constexpr Words AllWords[]{
    {"en-GB", "Recovery", "at his next turn", "If hit: ", "Next turn: -", "No status ailment", "%",
     {"Knocked down: no dodging or countering. Back up at his turn or at the first hit.",
      "Skips his turn. May come round at the start of each turn and when hit.",
      "Loses 15% of his max HP at each of his turns, for 3 turns. It never KOs him.",
      "Skips his next turn. The first hit he takes breaks the ice.",
      "No Bros. Attacks, attack combos or Luigi Logic. It does not wear off: use an Ampberry."}},
    {"en-US", "Recovery", "at his next turn", "If hit: ", "Next turn: -", "No status ailment", "%",
     {"Knocked down: no dodging or countering. Back up at his turn or at the first hit.",
      "Skips his turn. May come around at the start of each turn and when hit.",
      "Loses 15% of his max HP at each of his turns, for 3 turns. It never KOs him.",
      "Skips his next turn. The first hit he takes breaks the ice.",
      "No Bros. Attacks, attack combos, or Luigi Logic. It does not wear off: use an Ampberry."}},
    {"it", "Ripresa", "al prossimo turno", "Se colpito: ", "Prossimo turno: -", "Nessuna alterazione di stato", "%",
     {"A terra: non può schivare né contrattaccare. Si rialza al suo turno o al primo colpo.",
      "Salta il turno. Può riprendersi all'inizio di ogni suo turno e quando viene colpito.",
      "Perde il 15% dei PV massimi a ogni suo turno, per 3 turni. Non va KO per questo.",
      "Salta il prossimo turno. Il primo colpo che riceve rompe il ghiaccio.",
      "Niente attacchi fratelli, combinati né intuizione di Luigi. Non passa da solo: serve un Confruttore."}},
    {"de", "Erholung", "beim nächsten Zug", "Bei Treffer: ", "Nächster Zug: -", "Kein Statuseffekt", " %",
     {"Am Boden: kein Ausweichen, kein Kontern. Steht bei seinem Zug oder beim ersten Treffer auf.",
      "Setzt seinen Zug aus. Kann sich zu Beginn jedes seiner Züge und bei einem Treffer erholen.",
      "Verliert bei jedem seiner Züge 15 % seiner max. KP, 3 Züge lang. Davon fällt er nie in Ohnmacht.",
      "Setzt seinen nächsten Zug aus. Der erste Treffer, den er einsteckt, bricht das Eis.",
      "Keine Paar- und Kombi-Attacken, keine Luigideen. Vergeht nicht von selbst: Fruchtiode einsetzen."}},
    {"fr", "Guérison", "au prochain tour", "Si touché : ", "Prochain tour : -", "Aucune altération de statut", " %",
     {"À terre : il ne peut ni esquiver ni riposter. Il se relève à son tour ou au premier coup reçu.",
      "Passe son tour. Peut s'en remettre au début de chacun de ses tours et quand il est touché.",
      "Perd 15 % de ses PV max à chacun de ses tours, pendant 3 tours. Cela ne le met jamais au tapis.",
      "Passe son prochain tour. Le premier coup qu'il reçoit brise la glace.",
      "Pas d'attaques frères, d'attaques combo ni de Génie de Luigi. Ne passe pas : utilisez un Délistatik."}},
    {"fr-CA", "Guérison", "au prochain tour", "Si touché : ", "Prochain tour : -", "Aucune altération de statut", " %",
     {"À terre : il ne peut ni esquiver ni riposter. Il se relève à son tour ou au premier coup reçu.",
      "Passe son tour. Peut s'en remettre au début de chacun de ses tours et quand il est touché.",
      "Perd 15 % de ses PV max à chacun de ses tours, pendant 3 tours. Cela ne le met jamais au tapis.",
      "Passe son prochain tour. Le premier coup qu'il reçoit brise la glace.",
      "Pas d'attaques combo, d'Attaques frères ni de Génie de Luigi. Ne passe pas : utilise une Frampère."}},
    {"es", "Recuperación", "en el próximo turno", "Si le golpean: ", "Próximo turno: -", "Sin estados alterados", " %",
     {"Derribado: no puede esquivar ni contraatacar. Se levanta en su turno o al primer golpe.",
      "Pierde su turno. Puede recuperarse al inicio de cada uno de sus turnos y al recibir un golpe.",
      "Pierde el 15 % de sus PV máximos en cada turno suyo, durante 3 turnos. No lo deja inconsciente.",
      "Pierde su próximo turno. El primer golpe que recibe rompe el hielo.",
      "Sin ataques tándem, coordinados ni ideas de Luigi. No se pasa solo: usa un Melohmio."}},
    {"es-419", "Recuperación", "en el próximo turno", "Si lo golpean: ", "Próximo turno: -", "Sin estados alterados", " %",
     {"Derribado: no puede evadir ni contraatacar. Se levanta en su turno o al primer golpe.",
      "Pierde su turno. Puede recuperarse al inicio de cada uno de sus turnos y al recibir un golpe.",
      "Pierde el 15 % de su total de VIT. en cada turno suyo, durante 3 turnos. No lo deja inconsciente.",
      "Pierde su próximo turno. El primer golpe que recibe rompe el hielo.",
      "Sin ataques tándem, combinados ni Luigideas. No se pasa solo: usa un Melohmio."}},
    {"pt-BR", "Recuperação", "na próxima rodada", "Se atingido: ", "Próxima rodada: -", "Nenhuma alteração de estado", "%",
     {"No chão: não esquiva nem contra-ataca. Levanta na rodada dele ou ao ser atingido.",
      "Perde a rodada. Pode se recuperar no início de cada rodada dele e ao ser atingido.",
      "Perde 15% dos PV máximos a cada rodada dele, por 3 rodadas. Nunca causa nocaute.",
      "Perde a próxima rodada. O primeiro golpe que receber quebra o gelo.",
      "Sem ataques Bros., combinados nem Luigideia. Não passa sozinho: use uma Amperola."}},
    {"nl", "Herstel", "bij de volgende beurt", "Bij een treffer: ", "Volgende beurt: -", "Geen statuseffect", "%",
     {"Ligt neer: niet ontwijken of counteren. Staat op bij zijn beurt of bij de eerste treffer.",
      "Slaat zijn beurt over. Kan bijkomen aan het begin van elke beurt en bij een treffer.",
      "Verliest elke beurt 15% van zijn maximale HP, 3 beurten lang. Wordt er nooit door uitgeschakeld.",
      "Slaat zijn volgende beurt over. De eerste treffer breekt het ijs.",
      "Geen duo- of combi-aanvallen, geen Luigi's invallen. Gaat niet vanzelf over: gebruik een Circuitvrucht."}},
    {"ja", "回復", "次の順番で", "攻撃を受けたら：", "次の順番：-", "状態異常なし", "％",
     {"たおれていて、よけることもカウンターもできない。自分の順番か、最初に攻撃を受けたときに起き上がる。",
      "順番を休む。自分の順番のはじめと、攻撃を受けたときに治ることがある。",
      "自分の順番のたびに最大HPの15％を失う（3回まで）。これでダウンすることはない。",
      "次の順番を休む。最初に受けた攻撃で氷がくだける。",
      "ブラザーアタック、コンビネーションアタック、ルイージセンスが使えない。自然には治らないので「ハンドータイ」を使おう。"}},
    {"ko", "회복", "다음 순서에", "공격받으면: ", "다음 순서: -", "상태 이상 없음", "%",
     {"넘어진 상태: 피하거나 카운터할 수 없다. 자기 순서가 오거나 처음 공격받으면 일어난다.",
      "순서를 쉰다. 자기 순서가 시작될 때와 공격받을 때 회복할 수 있다.",
      "자기 순서마다 최대 HP의 15%를 잃는다(3번까지). 이것으로 다운되지는 않는다.",
      "다음 순서를 쉰다. 처음 받는 공격에 얼음이 깨진다.",
      "브라더 어택, 콤비네이션 어택, 루이지 센스를 쓸 수 없다. 저절로 낫지 않으니 「반도체」를 사용하자."}},
    {"zh-Hans", "恢复", "下次行动时", "受到攻击时：", "下次行动：-", "无异常状态", "％",
     {"摔倒在地：无法闪避或反击。轮到自己行动时或第一次受到攻击时会站起来。",
      "无法行动。每次轮到自己行动时和受到攻击时都有可能恢复。",
      "每次轮到自己行动时失去最大HP的15％，持续3次。不会因此倒下。",
      "无法进行下一次行动。第一次受到攻击时冰会碎裂。",
      "无法使用兄弟攻击、组合攻击和路易吉灵感。不会自然解除，请使用“半导果”。"}},
    {"zh-Hant", "恢復", "下次行動時", "受到攻擊時：", "下次行動：-", "無異常狀態", "％",
     {"摔倒在地：無法閃避或反擊。輪到自己行動時或第一次受到攻擊時會站起來。",
      "無法行動。每次輪到自己行動時和受到攻擊時都有可能恢復。",
      "每次輪到自己行動時失去最大HP的15％，持續3次。不會因此倒下。",
      "無法進行下一次行動。第一次受到攻擊時冰會碎裂。",
      "無法使用兄弟攻擊、搭檔攻擊和路易吉靈感。不會自然解除，請使用「半導果」。"}},
};
const Words& WordsOf(std::string_view culture) {
    for (const Words& w : AllWords)
        if (w.culture == culture)
            return w;
    return AllWords[0];
}

// the first letter upper case (ASCII and Latin-1 letters): the game's glossary keeps the ailments' names in lower case
std::string Capital(std::string s) {
    if (!s.empty() && s[0] >= 'a' && s[0] <= 'z')
        s[0] = static_cast<char>(s[0] - 'a' + 'A');
    else if (s.size() > 1 && static_cast<unsigned char>(s[0]) == 0xC3 && static_cast<unsigned char>(s[1]) >= 0xA0 &&
             static_cast<unsigned char>(s[1]) <= 0xBE && static_cast<unsigned char>(s[1]) != 0xB7)
        s[1] = static_cast<char>(static_cast<unsigned char>(s[1]) - 0x20);
    return s;
}

std::vector<std::string_view> Split(std::string_view s, char by) {
    std::vector<std::string_view> out;
    for (std::size_t at = 0;;) {
        const std::size_t next = s.find(by, at);
        out.push_back(s.substr(at, next == std::string_view::npos ? std::string_view::npos : next - at));
        if (next == std::string_view::npos)
            return out;
        at = next + 1;
    }
}

int Int(std::string_view s) {
    int v = 0;
    std::from_chars(s.data(), s.data() + s.size(), v);
    return v;
}

} // namespace

std::optional<BarPlaces> Store::BarButtons(std::string_view bar_key) {
    std::scoped_lock lock{tabs_mutex};
    const auto it = bar_buttons.find(bar_key);
    return it != bar_buttons.end() ? std::optional{it->second} : std::nullopt;
}

std::optional<Image> Store::MakeBattle(std::string_view key) {
    const auto px_for = [&](std::string_view face, float cap) { return cap * 100 / CapHeight(face, 100); };
    const auto parts = Split(key, '/');
    if (parts[0] == "btn" && parts.size() == 2) {
        // btn/<row>: one of the game's cream buttons
        const int row = Int(parts[1]);
        const auto b = row >= 0 && row < 16 ? UiRegion("Common/Textures/UiTX_Common_InputGuideBtn", 128, 64 * static_cast<u32>(row), 64, 64) : std::nullopt;
        return b ? std::optional{MlbArt::Scale(*b, B::Btn, B::Btn)} : std::nullopt;
    }
    if (parts[0] == "bar" && parts.size() == 3) {
        // bar/<language>/<prompts>: the bar and the buttons' words (B::Prompts), the buttons' places kept for the page
        // (which draws the buttons pressing themselves)
        const Language* lang = FindLanguage(parts[1]);
        if (!lang)
            return std::nullopt;
        Image bar = MlbFieldArt::Bar(B::BarW, B::BarH);
        const std::string_view heading = HeadingFace(lang->culture);
        const float px = px_for(heading, 32);
        std::vector<std::pair<Image, int>> laid;
        int total = 0;
        for (const auto prompt : parts[2].empty() ? std::vector<std::string_view>{} : Split(parts[2], '.')) {
            const char word = prompt.empty() ? 'd' : prompt.back();
            const std::string_view text = word == 'b'   ? "MES_SYS_BACK"
                                          : word == 'c' ? "MES_SYS_CLOSE"
                                          : word == 'u' ? "MES_SYS_UI_MENU_TAPEDIT_CHOICE"
                                          : word == 's' ? "MES_SYS_UI_MENU_TAPEDIT_SET"
                                          : word == 'e' ? "MES_SYS_UI_MENU_TAPEDIT_EXCHANGE"
                                          : word == 'i' ? "MES_SYS_UI_MENU_TAPEDIT_MOVIE"
                                          : word == 'r' ? "MES_SYS_UI_MENU_TAPEDIT_REMOVE"
                                                        : "MES_SYS_DECIDE";
            int b = 0;
            const auto label = FontText(heading, Plain(GameText(lang->culture, text).value_or("")), px, Cream, {}, 0, &b);
            if (!label)
                continue;
            total += B::Btn + B::BtnGap + static_cast<int>(label->w);
            laid.emplace_back(*label, b);
        }
        total += B::PromptGap * static_cast<int>(laid.empty() ? 0 : laid.size() - 1);
        BarPlaces buttons;
        buttons.fill(-1);
        int x = (B::BarW - total) / 2;
        for (std::size_t i = 0; i < laid.size() && i < buttons.size(); ++i) {
            buttons[i] = x;
            x += B::Btn + B::BtnGap;
            MlbArt::Blit(bar, laid[i].first, x, B::BarH / 2 + 16 - laid[i].second);
            x += static_cast<int>(laid[i].first.w) + B::PromptGap;
        }
        std::scoped_lock lock{tabs_mutex};
        bar_buttons[std::string{"battle/"} + std::string{key}] = buttons;
        return bar;
    }
    if (parts[0] == "plug" && parts.size() == 3) {
        // plug/<1 live, 0 grey>/<language>: the plug block's front face stretched with its corner holes kept, its lit top
        // edge, the game's plug icon and the block's name
        const bool live = parts[1] == "1";
        const Language* lang = FindLanguage(parts[2]);
        if (!lang)
            return std::nullopt;
        constexpr float W = B::PlugW, Top = B::PlugTop, FH = B::PlugH + B::PlugTop;
        MlbArt::Canvas c{B::PlugPicW, B::PlugPicH};
        c.Fill(MlbArt::RoundRect(8, 12, W + 10, FH + 12, 18), {0, 0, 0, 0x55}, {0, 0, 0, 0x55});
        const std::vector<MlbArt::Point> lid{{14, 2}, {W - 14, 2}, {W - 2, Top + 4}, {2, Top + 4}};
        c.Fill(lid, live ? Rgba{0xFF, 0xB0, 0xD8} : Rgba{0xC8, 0xC8, 0xC8}, live ? Rgba{0xF4, 0x88, 0xB8} : Rgba{0xA8, 0xA8, 0xA8});
        c.Stroke(lid, 4, A::Outline, true);
        Image out = c.Finish();
        // the face: 205 x 204 at (211, 248) in the block's texture (the grey twin _02 for a block that does nothing)
        if (const auto tex = ResourceTexture(live ? "Field/_Common/Block/Textures/BgTX_block_plug_01_cl" : "Field/_Common/Block/Textures/BgTX_block_plug_02_cl")) {
            const Image face = MlbArt::Scale(MlbArt::Crop(*tex, 211, 248, 205, 204), static_cast<u32>(std::lround(205.0f * B::PlugH / 204)), B::PlugH);
            MlbArt::Blit(out, MlbArt::SliceH(face, 56, 56, B::PlugW), 0, B::PlugTop);
        }
        {
            MlbArt::Canvas edge{B::PlugPicW, B::PlugPicH};
            edge.Stroke(MlbArt::RoundRect(2, Top + 2, W - 2, FH - 2, 10), 5, A::Outline, true);
            MlbArt::Blit(out, edge.Finish(), 0, 0);
        }
        if (const auto icon = UiRegion("Common/Textures/UiTX_Icon", 648, 1008, 72, 72)) {
            const Image big = MlbArt::Scale(*icon, 116, 116);
            MlbArt::Blit(out, live ? big : A::Grey(big, 0.95f), 46, B::PlugTop + (B::PlugH - 116) / 2);
        }
        const std::string_view heading = HeadingFace(lang->culture);
        const float px = px_for(heading, 40);
        int b = 0;
        if (const auto t = FontText(heading, Plain(GameText(lang->culture, "MES_BTL_CMDTIPS_PLUG").value_or("")), px, live ? Rgba{0xFF, 0xFF, 0xFF} : Rgba{0xE4, 0xE4, 0xE4},
                                    live ? A::Outline : Rgba{0x40, 0x40, 0x40}, 5, &b)) {
            constexpr int Room = B::PlugW - 190 - 36;
            const Image fit = t->w > static_cast<u32>(Room) ? MlbArt::Scale(*t, Room, t->h) : *t;
            MlbArt::Blit(out, fit, 180 + (Room - static_cast<int>(fit.w)) / 2, B::PlugTop + B::PlugH / 2 + static_cast<int>(CapHeight(heading, px) / 2) - b);
        }
        return out;
    }
    if (parts[0] != "card" || parts.size() != 10)
        return std::nullopt;
    // card/<0 Mario, 1 Luigi>/<language>/<level>/<max HP>/<the four stats as shown, '.' between>/<the same with the battle's
    // changes>/<ailment>/<its turn starts so far>/<hits taken with it>
    const bool luigi = parts[1] == "1";
    const Language* lang = FindLanguage(parts[2]);
    const auto shown = Split(parts[5], '.'), changed = Split(parts[6], '.');
    if (!lang || shown.size() != 4 || changed.size() != 4)
        return std::nullopt;
    const std::string_view heading = HeadingFace(lang->culture), body = BodyFace(lang->culture);
    const Words& words = WordsOf(lang->culture);
    const int level = Int(parts[3]), max_hp = Int(parts[4]), ailment = Int(parts[7]), ticks = Int(parts[8]), hits = Int(parts[9]);
    constexpr int W = B::CardW, H = B::CardH;
    Image page = luigi ? A::Logbook(W, H, {0x3C, 0xB4, 0x5A}, {0x14, 0x7A, 0x34}, B::RowsTop, B::RowH)
                       : A::Logbook(W, H, {0xF0, 0x46, 0x46}, {0xA8, 0x16, 0x1E}, B::RowsTop, B::RowH);
    const Look* look = LookOf(ailment);
    int b = 0;
    // the face (washed in the ailment's colour), the name, the level
    if (const auto face = UiRegion("Common/Textures/UiTX_Icon_Face_SizeL", luigi ? 128 : 0, 0, 128, 128)) {
        Image f = MlbArt::Scale(*face, 96, 96);
        if (look)
            f = A::Tinted(f, look->tint, 0.62f);
        MlbArt::Blit(page, f, 52, 38);
    }
    // the level flush right, the name narrowed when the two would meet
    std::string lv = Plain(GameText(lang->culture, "MES_COM_STATUS_LV").value_or("LV"));
    if (!lv.empty() && lv.back() != ' ')
        lv += ' ';
    int name_room = W - 64 - 156 - 16;
    if (const auto t = FontText(heading, lv + std::to_string(level), px_for(heading, 28), A::Ink, {}, 0, &b)) {
        MlbArt::Blit(page, *t, W - 64 - static_cast<int>(t->w), 104 - b);
        name_room -= static_cast<int>(t->w);
    }
    if (const auto t = FontText(heading, Plain(GameText(lang->culture, luigi ? "MES_COM_CHARA_LUIGI" : "MES_COM_CHARA_MARIO").value_or("")), px_for(heading, 40),
                                luigi ? Rgba{0x00, 0xA2, 0x5B} : Rgba{0xE3, 0x1E, 0x3D}, A::Outline, 4, &b))
        MlbArt::Blit(page, t->w > static_cast<u32>(name_room) ? MlbArt::Scale(*t, static_cast<u32>(name_room), t->h) : *t, 156, 108 - b);
    // the stats: the game's battle icons, names and values; a note over a value a change has moved
    constexpr std::string_view Keys[4]{"MES_SYS_UI_MENU_STATUS_POW", "MES_SYS_UI_MENU_STATUS_DEF", "MES_SYS_UI_MENU_STATUS_SPEED", "MES_SYS_UI_MENU_STATUS_HIGE"};
    for (u32 k = 0; k < 4; ++k) {
        const int mid = B::RowsTop + B::RowH * static_cast<int>(k) + B::RowH / 2;
        if (const auto icon = UiRegion("Battle/Textures/UiTX_Battle_Icon", 46 * k, 46, 46, 46))
            MlbArt::Blit(page, MlbArt::Scale(*icon, 50, 50), 58, mid - 25);
        int label_end = 122;
        if (const auto label = FontText(heading, Plain(GameText(lang->culture, Keys[k]).value_or("")), px_for(heading, 25), A::Ink, {}, 0, &b)) {
            MlbArt::Blit(page, *label, 122, mid + 12 - b);
            label_end += static_cast<int>(label->w);
        }
        const int value = Int(shown[k]), now = Int(changed[k]), right = W - 70;
        const auto v = FontText(heading, std::to_string(value), px_for(heading, 30), A::Ink, {}, 0, &b);
        if (v)
            MlbArt::Blit(page, *v, right - static_cast<int>(v->w), mid + 14 - b);
        {
            MlbArt::Canvas dots{W, 8};
            const float from = static_cast<float>(label_end + 14), to = static_cast<float>(right - (v ? static_cast<int>(v->w) : 0) - 14);
            if (to > from) {
                const std::vector<MlbArt::Point> line{{from, 4}, {to, 4}};
                dots.Stroke(line, 3, {0x9C, 0x7A, 0x58, 0xB0}, false, 3);
                MlbArt::Blit(page, dots.Finish(), 0, mid + 8);
            }
        }
        if (now != value) {
            Image note = A::Note();
            const bool up = now > value;
            if (const auto arrow = UiRegion("Battle/Textures/UiTX_Battle_ConditionDiff", up ? 64 : 0, 0, 64, 64))
                MlbArt::Blit(note, MlbArt::Scale(*arrow, 50, 50), 10, 17);
            if (const auto t = FontText(heading, std::to_string(now), px_for(heading, 34), up ? Rgba{0x0C, 0x6A, 0x8C} : Rgba{0xC0, 0x14, 0x14}, {}, 0, &b)) {
                constexpr int Room = 186 - 62 - 22;
                const Image fit = t->w > static_cast<u32>(Room) ? MlbArt::Scale(*t, Room, t->h) : *t;
                MlbArt::Blit(note, fit, 62 + (Room - static_cast<int>(fit.w)) / 2, 44 + 17 - b);
            }
            const Image turned = MlbArt::Rotate(note, -4);
            MlbArt::Blit(page, turned, right - 52 - static_cast<int>(turned.w) / 2, mid + 2 - static_cast<int>(turned.h) / 2);
        }
    }
    // the ailment: its icon and name, a few words, the lifebuoy with the chance it ends at the next turn
    const int top = B::RowsTop + B::RowH * 4 + 6;
    // the lifebuoy's column, right of the words
    constexpr int Column = W - 192;
    {
        MlbArt::Canvas rope{W, 10};
        const std::vector<MlbArt::Point> line{{56, 5}, {W - 52.0f, 5}};
        rope.Stroke(line, 4, {0xA8, 0x7C, 0x48, 0xE0}, false, 9);
        MlbArt::Blit(page, rope.Finish(), 0, top);
    }
    if (!look) {
        if (const auto t = FontText(body, words.none, px_for(body, 22), A::Faded, {}, 0, &b))
            MlbArt::Blit(page, *t, 18 + (W - static_cast<int>(t->w)) / 2, top + 120 - b);
        return page;
    }
    if (const auto icon = UiRegion("Common/Textures/UiTX_Icon", look->icon_x, look->icon_y, 72, 72))
        MlbArt::Blit(page, MlbArt::Scale(*icon, 62, 62), 56, top + 16);
    if (const auto t = FontText(heading, Capital(Plain(GameText(lang->culture, look->name_key).value_or(""))), px_for(heading, 30), look->ink, A::Outline, 3.5f, &b)) {
        constexpr u32 Room = Column - 24 - 128;
        MlbArt::Blit(page, t->w > Room ? MlbArt::Scale(*t, Room, t->h) : *t, 128, top + 60 - b);
    }
    // the words beside the lifebuoy, at the places a line may break (Japanese and Chinese between their characters), none
    // before a colon or a percent sign (French and German put a space before them); four lines at most, the type a little
    // smaller when they need more
    constexpr int Room = Column - 6 - 58, MaxLines = 4;
    const std::string_view text = words.what[look->words];
    std::vector<Break> breaks;
    for (const Break& br : Breaks(text))
        if (br.next >= text.size() || std::string_view{":;!?%"}.find(text[br.next]) == std::string_view::npos)
            breaks.push_back(br);
    const auto wrap = [&](float px) {
        std::vector<std::string> lines;
        for (std::size_t start = 0, k = 0; start < text.size();) {
            if (TextWidth(body, text.substr(start), px) <= Room) {
                lines.emplace_back(text.substr(start));
                break;
            }
            while (k < breaks.size() && breaks[k].end <= start)
                ++k;
            std::size_t j = k;
            while (j < breaks.size() && TextWidth(body, text.substr(start, breaks[j].end - start), px) <= Room)
                ++j;
            // the last break that fits, else the first one (a word wider than the room keeps a line of its own)
            const std::size_t at = j > k ? j - 1 : j;
            if (at >= breaks.size()) {
                lines.emplace_back(text.substr(start));
                break;
            }
            lines.emplace_back(text.substr(start, breaks[at].end - start));
            start = breaks[at].next;
        }
        return lines;
    };
    float text_scale = 1;
    std::vector<std::string> lines = wrap(px_for(body, 18.5f));
    while (lines.size() > MaxLines && text_scale > 0.8f)
        text_scale -= 0.04f, lines = wrap(px_for(body, 18.5f * text_scale));
    int ly = top + 118;
    for (const auto& l : lines) {
        if (const auto t = FontText(body, l, px_for(body, 18.5f * text_scale), A::Ink, {}, 0, &b))
            MlbArt::Blit(page, *t, 58, ly - b);
        ly += static_cast<int>(std::lround(29 * text_scale));
    }
    const auto [next, hit] = B::Recovery(ailment, ticks, hits);
    const Image buoy = A::Lifebuoy(next);
    const int bx = W - 62 - static_cast<int>(buoy.w), by = top + 76, cx = bx + static_cast<int>(buoy.w) / 2;
    MlbArt::Blit(page, buoy, bx, by);
    if (const auto t = FontText(heading, std::to_string(next) + std::string{words.pct}, px_for(heading, 16), A::Ink, {}, 0, &b)) {
        const Image fit = t->w > 58 ? MlbArt::Scale(*t, 58, t->h) : *t;
        MlbArt::Blit(page, fit, cx - static_cast<int>(fit.w) / 2, by + static_cast<int>(buoy.h) / 2 + 8 - b);
    }
    // the words over and under it, in its column (narrowed to it when wider)
    const auto beside = [&](const Image& t, int y) {
        constexpr int Right = W - 42;
        const Image fit = t.w > static_cast<u32>(Right - Column) ? MlbArt::Scale(t, static_cast<u32>(Right - Column), t.h) : t;
        MlbArt::Blit(page, fit, std::clamp(cx - static_cast<int>(fit.w) / 2, Column, Right - static_cast<int>(fit.w)), y - b);
    };
    if (const auto t = FontText(heading, words.recovery, px_for(heading, 15), A::Faded, {}, 0, &b))
        beside(*t, by - 6);
    if (const auto t = FontText(body, words.next_turn, px_for(body, 14), A::Faded, {}, 0, &b))
        beside(*t, by + static_cast<int>(buoy.h) + 14);
    std::string extra;
    if (ailment == B::Burn)
        extra = std::string{words.next_loss} + std::to_string(max_hp * B::BurnPercent / 100) + " " + Plain(GameText(lang->culture, "MES_SYS_UI_MENU_STATUS_HP").value_or("HP"));
    else if (hit >= 0)
        extra = std::string{words.if_hit} + std::to_string(hit) + std::string{words.pct};
    if (!extra.empty())
        if (const auto t = FontText(heading, extra, px_for(heading, 17), look->ink, {}, 0, &b))
            MlbArt::Blit(page, *t, std::min(cx - static_cast<int>(t->w) / 2, W - 54 - static_cast<int>(t->w)), by + static_cast<int>(buoy.h) + 40 - b);
    return page;
}

} // namespace MlbAssets
