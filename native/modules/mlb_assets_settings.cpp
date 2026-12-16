// SPDX-FileCopyrightText: Copyright 2026 Fab
// SPDX-License-Identifier: GPL-3.0-or-later
// The Settings section's pictures: each switch's panel with its name (the game's for the rumble, the module's own words for
// Luigi's button, which the game has no text for), and OFF / ON in the bar's style, laid out as the section's
// design; Hard Mode's panel (the module's words around the game's own BP letters) and its
// values in red.
#include <algorithm>
#include <charconv>
#include <cmath>
#include <cstdlib>

#include "mlb_assets.h"
#include "mlb_field_art.h"

namespace MlbAssets {
namespace {

using u32 = std::uint32_t;
constexpr MlbArt::Rgba Cream{0xFA, 0xF9, 0xC8}, PanelTop{0x2E, 0x68, 0xCC}, PanelBottom{0x24, 0x58, 0xB8};
// a panel (the manifest's SETTINGS_PANELS) and its buttons (SETTINGS_BTNS): the name from NameX, up to the first button
constexpr u32 PanelW = 570, PanelH = 108, BtnW = 136, BtnH = 70;
constexpr int NameX = 28, FirstBtn = static_cast<int>(PanelW) - 24 - 2 * static_cast<int>(BtnW) - 14, NameRoom = FirstBtn - NameX - 18;

// "Luigi uses B" in the game's languages
struct LuigiLine {
    std::string_view culture, text;
};
constexpr LuigiLine LuigiTexts[]{
    {"it", "Luigi usa B"},          {"en-GB", "Luigi uses B"},     {"en-US", "Luigi uses B"},  {"de", "Luigi mit B"},
    {"fr", "Luigi utilise B"},      {"fr-CA", "Luigi utilise B"},  {"es", "Luigi usa B"},      {"es-419", "Luigi usa B"},
    {"pt-BR", "Luigi usa B"},       {"nl", "Luigi gebruikt B"},    {"ja", "ルイージはBボタン"}, {"ko", "루이지는 B 버튼"},
    {"zh-Hans", "路易吉用B键"},      {"zh-Hant", "路易吉用B鍵"},
};
std::string_view LuigiText(std::string_view culture) {
    for (const LuigiLine& l : LuigiTexts)
        if (l.culture == culture)
            return l.text;
    return LuigiTexts[1].text;
}

// Hard Mode's panel (the manifest's SETTINGS_HARD) and its values (SETTINGS_HARD_BTNS): the title's and the columns' names
// (two lines, split at '|'; {BP} is the game's own letters for BP), the values' labels
constexpr u32 HardW = 1160, HardH = 760, ValW = 320, ValH = 72;
constexpr int ColW = 340, ColGap = 30;
struct HardLine {
    std::string_view culture, title, cols[3];
};
constexpr HardLine HardTexts[]{
    {"it", "Impostazioni modalità difficile", {"Moltiplicatore|danni nemici", "Moltiplicatore|difesa nemici", "{BP} extra|per uso"}},
    {"en-GB", "Hard Mode Settings", {"Enemy Damage|Multiplier", "Enemy Defence|Multiplier", "{BP} Consume|per use"}},
    {"en-US", "Hard Mode Settings", {"Enemy Damage|Multiplier", "Enemy Defense|Multiplier", "{BP} Consume|per use"}},
    {"de", "Schwerer Modus", {"Schadensfaktor|der Gegner", "Abwehrfaktor|der Gegner", "Zusätzliche {BP}|pro Einsatz"}},
    {"fr", "Mode difficile", {"Multiplicateur de|dégâts ennemis", "Multiplicateur de|défense ennemie", "{BP} en plus|par utilisation"}},
    {"fr-CA", "Mode difficile", {"Multiplicateur de|dégâts ennemis", "Multiplicateur de|défense ennemie", "{BP} en plus|par utilisation"}},
    {"es", "Modo difícil", {"Multiplicador de|daño enemigo", "Multiplicador de|defensa enemiga", "{BP} extra|por uso"}},
    {"es-419", "Modo difícil", {"Multiplicador de|daño enemigo", "Multiplicador de|defensa enemiga", "{BP} extra|por uso"}},
    {"pt-BR", "Modo difícil", {"Multiplicador de|dano inimigo", "Multiplicador de|defesa inimiga", "{BP} extras|por uso"}},
    {"nl", "Moeilijke modus", {"Schadefactor|vijanden", "Verdedigingsfactor|vijanden", "Extra {BP}|per gebruik"}},
    {"ja", "ハードモード設定", {"敵のダメージ|倍率", "敵の防御|倍率", "追加{BP}|（1回ごと）"}},
    {"ko", "하드 모드 설정", {"적 대미지|배율", "적 방어|배율", "추가 {BP}|(1회당)"}},
    {"zh-Hans", "困难模式设置", {"敌人伤害|倍率", "敌人防御|倍率", "额外{BP}|（每次）"}},
    {"zh-Hant", "困難模式設定", {"敵人傷害|倍率", "敵人防禦|倍率", "額外{BP}|（每次）"}},
};
const HardLine& HardText(std::string_view culture) {
    for (const HardLine& l : HardTexts)
        if (l.culture == culture)
            return l;
    return HardTexts[1];
}
constexpr const char* HardLabels[2][6]{{"x1.0", "x1.2", "x1.5", "x2.0", "x2.5", "x3.0"}, {"+0", "+1", "+2", "+3", "+4", "+5"}};

int Number(std::string_view s) {
    int v = -1;
    std::from_chars(s.data(), s.data() + s.size(), v);
    return v;
}

} // namespace

std::optional<Image> Store::MakeSettings(std::string_view key) {
    const auto px_for = [&](std::string_view face, float cap) { return cap * 100 / CapHeight(face, 100); };
    if (key.starts_with("panel/") && key.size() > 8) {
        // panel/<0 rumble, 1 Luigi's button>/<language>: the panel with the switch's name, on two lines when one does not fit
        const int which = key[6] - '0';
        const Language* lang = FindLanguage(key.substr(8));
        if ((which != 0 && which != 1) || !lang)
            return std::nullopt;
        const std::string_view heading = HeadingFace(lang->culture);
        const std::string name = which == 0 ? Plain(GameText(lang->culture, "MES_SYS_UI_MENU_VIBRATION").value_or("")) : std::string{LuigiText(lang->culture)};
        MlbArt::Canvas c{PanelW, PanelH};
        c.Fill(MlbArt::RoundRect(0, 0, PanelW, PanelH, 18), PanelTop, PanelBottom);
        Image out = c.Finish();
        int b = 0;
        const auto put = [&](const std::optional<Image>& t, float baseline) {
            if (t)
                MlbArt::Blit(out, t->w > NameRoom ? MlbArt::Scale(*t, NameRoom, t->h) : *t, NameX, static_cast<int>(std::lround(baseline)) - b);
        };
        const float px = px_for(heading, 32);
        if (TextWidth(heading, name, px) <= NameRoom || name.find(' ') == std::string::npos) {
            put(FontText(heading, name, px, Cream, {}, 0, &b), PanelH / 2.0f + CapHeight(heading, px) / 2);
        } else {
            // split at the space nearest the middle
            std::size_t cut = name.find(' ');
            for (std::size_t at = cut; at != std::string::npos; at = name.find(' ', at + 1))
                if (std::abs(static_cast<int>(at) * 2 - static_cast<int>(name.size())) < std::abs(static_cast<int>(cut) * 2 - static_cast<int>(name.size())))
                    cut = at;
            const float px2 = px_for(heading, 26), cap2 = CapHeight(heading, px2);
            put(FontText(heading, name.substr(0, cut), px2, Cream, {}, 0, &b), PanelH / 2.0f + cap2 / 2 - 19);
            put(FontText(heading, name.substr(cut + 1), px2, Cream, {}, 0, &b), PanelH / 2.0f + cap2 / 2 + 19);
        }
        return out;
    }
    if (key.starts_with("hard/")) {
        // hard/<language>: the panel, its title and the columns' names
        const Language* lang = FindLanguage(key.substr(5));
        if (!lang)
            return std::nullopt;
        const std::string_view heading = HeadingFace(lang->culture);
        const HardLine& words = HardText(lang->culture);
        const std::string bp = Plain(GameText(lang->culture, "MES_SYS_UI_MENU_STATUS_BP").value_or("BP"));
        MlbArt::Canvas c{HardW, HardH};
        c.Fill(MlbArt::RoundRect(0, 0, HardW, HardH, 22), PanelTop, PanelBottom);
        Image out = c.Finish();
        int b = 0;
        const auto centred = [&](const std::string& text, float cap, float cx, float baseline, int room) {
            if (const auto t = FontText(heading, text, px_for(heading, cap), Cream, {}, 0, &b))
                MlbArt::Blit(out, t->w > room ? MlbArt::Scale(*t, static_cast<u32>(room), t->h) : *t,
                             static_cast<int>(std::lround(cx)) - std::min(static_cast<int>(t->w), room) / 2, static_cast<int>(std::lround(baseline)) - b);
        };
        centred(std::string{words.title}, 34, HardW / 2.0f, 64, static_cast<int>(HardW) - 60);
        for (int col = 0; col < 3; ++col) {
            const float cx = (HardW - 3 * ColW - 2 * ColGap) / 2.0f + col * (ColW + ColGap) + ColW / 2.0f;
            std::string name{words.cols[col]};
            for (std::size_t at; (at = name.find("{BP}")) != std::string::npos;)
                name.replace(at, 4, bp);
            const std::size_t bar = name.find('|');
            centred(name.substr(0, bar), 25, cx, 120, ColW - 10);
            if (bar != std::string::npos)
                centred(name.substr(bar + 1), 25, cx, 158, ColW - 10);
        }
        return out;
    }
    if (key.starts_with("hbtn/")) {
        // hbtn/<column>/<value>/<language>/<1: in force>
        const std::size_t lang_at = 9, lit_at = key.rfind('/');
        const int col = key.size() > lang_at ? key[5] - '0' : -1, k = key.size() > lang_at ? key[7] - '0' : -1;
        const int lit = Number(key.substr(lit_at + 1));
        const Language* lang = lit_at > lang_at ? FindLanguage(key.substr(lang_at, lit_at - lang_at)) : nullptr;
        if (col < 0 || col > 2 || k < 0 || k > 5 || !lang || (lit != 0 && lit != 1))
            return std::nullopt;
        const std::string_view heading = HeadingFace(lang->culture);
        const auto label = FontText(heading, HardLabels[col == 2][k], px_for(heading, 28), lit ? MlbFieldArt::RedToggleOn : MlbFieldArt::RedToggleOff,
                                    MlbFieldArt::RedToggleRing, lit ? 3.5f : 0);
        return label ? std::optional<Image>{MlbFieldArt::Toggle(*label, ValW, ValH, lit == 1, MlbFieldArt::Tone::Red)} : std::nullopt;
    }
    if (key.starts_with("btn/") && key.size() > 8) {
        // btn/<0 OFF, 1 ON>/<language>/<1: in force>
        const int k = key[4] - '0', lit = Number(key.substr(key.rfind('/') + 1));
        const Language* lang = FindLanguage(key.substr(6, key.rfind('/') - 6));
        if ((k != 0 && k != 1) || !lang || (lit != 0 && lit != 1))
            return std::nullopt;
        const std::string_view heading = HeadingFace(lang->culture);
        const auto label = FontText(heading, Plain(GameText(lang->culture, k ? "MES_SYS_UI_MENU_CONFIG_ON" : "MES_SYS_UI_MENU_CONFIG_OFF").value_or(k ? "ON" : "OFF")),
                                    px_for(heading, 26), lit ? MlbFieldArt::ToggleOn : MlbFieldArt::ToggleOff, MlbFieldArt::ToggleRing, lit ? 3.5f : 0);
        return label ? std::optional<Image>{MlbFieldArt::Toggle(*label, BtnW, BtnH, lit == 1)} : std::nullopt;
    }
    return std::nullopt;
}

} // namespace MlbAssets
