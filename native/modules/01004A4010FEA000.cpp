// SPDX-License-Identifier: GPL-3.0-or-later
// Bayonetta 3 1.2.0 second-screen companion module. Read-only: it never writes to the game.
#include <chrono>
#include <cstdarg>
#include <cstdio>
#include <cstdlib>
#include <mutex>

#include "b3_draw.h"
#include "b3_state.h"
#include "core/mods/dsmod_module_abi.h"
#include "core/mods/dsmod_module_extensions.h"

namespace {
using namespace b3;
constexpr u64 kTitle = 0x01004A4010FEA000ull;
constexpr const char* kBuild = "B47CC79B88B7091EA514B2B725C50AE01C6F00DF";
constexpr int W = 1240, H = 1080;
constexpr Rgba kLilac(0xFFBFA3F0u), kGold(0xFFF0CF8Au);

std::string S(const char* f, ...) {
    char b[256]; va_list a; va_start(a, f); std::vsnprintf(b, sizeof b, f, a); va_end(a); return b;
}
std::string Commas(long long v) {
    std::string s = S("%lld", v);
    for (int i = int(s.size()) - 3; i > (v < 0 ? 1 : 0); i -= 3) s.insert(std::size_t(i), ",");
    return s;
}
std::string Clock(float t) {
    const int c = int(t * 100 + .5f);
    return S("%d:%02d.%02d", c / 6000, c / 100 % 60, c % 100);
}

// ---- static tables (ids as the game numbers them) --------------------------------------------
struct Weapon { int icon; const char* label; };
constexpr Weapon kWeapon[17] = {{2,"WP_B_002"},{3,"WP_B_003"},{4,"WP_B_004"},{8,"WP_B_008"},{6,"WP_B_006"},{7,"WP_B_007"},{5,"WP_B_005"},
    {11,"WP_B_011"},{10,"WP_B_010"},{1,"WP_B_001"},{9,"WP_B_009"},{12,"WP_B_012"},{14,"WP_B_014"},{15,"WP_B_015"},{13,"WP_B_013"},
    {51,"WP_V_051"},{71,"WP_J_071"}};
constexpr int kDemon[13] = {2, 3, 4, 8, 6, 7, 5, 11, 10, 1, 9, 12, 14};
constexpr int kCharm[17] = {0, 16, 1, 2, 3, 4, 5, 6, 7, 8, 11, 9, 10, 12, 13, 14, 15}; // id 1..16 -> icon
constexpr int kWeaponOrder[15] = {9, 0, 1, 2, 6, 4, 5, 3, 10, 8, 7, 11, 12, 13, 14};
constexpr int kDemonOrder[12] = {9, 0, 1, 2, 6, 4, 5, 3, 10, 8, 7, 11};

struct ChapterName { int slot; const char *kind, *shorty, *name; };
constexpr ChapterName kChapter[] = {
    {1,"Prologue","P","A Chaotic Encounter"},{2,"Chapter 1","1","Scrambling for Answers"},{3,"Chapter 2","2","City on Fire"},
    {4,"Chapter 3","3","A Sinking Feeling"},{5,"Side Chapter 1","S1","The Crimson Shadow"},{6,"Chapter 4","4","Worlds Apart"},
    {7,"Chapter 5","5","Hot Pursuit"},{8,"Chapter 6","6","Off the Rails"},{9,"Side Chapter 2","S2","The Lynx Strikes"},
    {10,"Chapter 7","7","Burning Sands"},{11,"Chapter 8","8","A Croaking Chorus"},{12,"Chapter 9","9","Learning to Fly"},
    {13,"Side Chapter 3","S3","High Stakes"},{14,"Chapter 10","10","Cover of Night"},{15,"Chapter 11","11","A Familiar Dance"},
    {16,"Chapter 12","12","The Edge of Madness"},{17,"Side Chapter 4","S4","The Doctor is Out"},{18,"Chapter 13","13","Kingdom of One"},
    {19,"Chapter 14","14","The Single Truth"}};
constexpr int kListed = 19;
/// Order the tears appear in, per chapter slot 2..18 (main+0x183D4D0): 0 cat, 1 crow, 2 toad.
constexpr signed char kTear[17][3] = {{0,2,1},{1,0,2},{2,1,0},{-1,-1,-1},{1,0,2},{0,2,1},{0,1,2},{-1,-1,-1},{1,2,0},{2,1,0},{2,1,0},
    {-1,-1,-1},{1,0,2},{1,2,0},{1,2,0},{-1,-1,-1},{0,2,1}};
constexpr const char* kAnimal[3] = {"Shadow Cat", "Midnight Crow", "Ichor Toad"};
constexpr const char* kDifficulty[4] = {"Casual", "Standard", "Expert", "Infinite Climax"};
constexpr const char* kMedalName[7] = {"Clear", "Stone", "Bronze", "Silver", "Gold", "Platinum", "Pure Platinum"};
constexpr const char* kWho[3] = {"Bayonetta", "Viola", "Jeanne"};
constexpr const char* kPortrait[3] = {"core_char_05", "core_char_07", "core_char_06"};

std::string MedalKey(int m, int who, int px) {
    static constexpr const char* n[5] = {"07", "06", "05", "04", "03"};
    if (m < 0 || m > 6) return "";
    if (m < 5) return S("module:z:%d:%d:core_result_medal_%s", px, px, n[m]);
    return S("module:z:%d:%d:core_result_medal_0%d%c", px, px, m == 6 ? 1 : 2, "bvj"[who]);
}

using Clk = std::chrono::steady_clock;

struct Module {
    EdenDsmodHostApi host{};
    EdenDsmodHostExtensions ext{};
    bool has_ext = false;

    std::mutex art_mutex; // guards assets, type and font layout
    std::unique_ptr<Assets> assets;
    std::unique_ptr<Type> type;
    Image atlas;
    std::string note; // why the art is missing, shown on every page
    std::vector<EdenDsmodFontGlyph> glyphs;
    Clk::time_point art_used{};
    std::map<std::string, std::string> names; // label cache for the tick thread (own copy)

    std::unique_ptr<Reader> reader;
    Vitals vit; Verse verse; Book book; Chapter here;
    int pick = -1, diff = -1, sel = 0, leaf = 0; // chapter slot being browsed, records difficulty, arsenal selection
    bool seen = false, saved = false;
    int jump = 0;                      // ticks left of the 'open the chapter page' pulse
    unsigned tick = 0;
    std::string shown;
    struct Row { int award = -1, verses = 0, pure = 0, tears = 0, have = 0; bool known = false; } rows[kListed];

    // ---- art ----------------------------------------------------------------------------------
    void Heading(Canvas& c, const char* t, int x, int y, int px, Rgba top = 0xFFFFFFFFu, Rgba low = 0xFFB98CFFu, int align = 0) {
        type->Draw(c, 4, Wide(t), x + 2, y + 3, px, Rgba(0xC0080214u), align);
        type->Draw(c, 4, Wide(t), x, y, px, top, align, low);
    }
    void Panel(Canvas& c, int x, int y, int w, int h, int cut = 34) {
        c.Plate(x, y, w, h, cut, 0xD0180B30u, 0xE00C0618u, 0xFF8F63E0u);
        c.Diamond(float(x + w - cut / 2), float(y + cut / 2), 0, kGold);
    }
    Image Font() {
        if (atlas) return atlas;
        constexpr float k = 56 / 74.f;
        Image a(1024, 1024);
        std::vector<EdenDsmodFontGlyph> g(0x100 - 32);
        int x = 2, y = 2, good = 0;
        for (int i = 0; i < int(g.size()); ++i) {
            const char32_t ch = 32 + i;
            if (ch == ' ' || ch == 0xA0) { g[i].advance = 14; continue; }
            if (ch >= 0x7F && ch < 0xA1) continue;
            const Type::Cell cell = type->Get(10, ch);
            if (!cell.im) continue;
            const Image r = Resize(cell.im, std::max(1, int(cell.im.w * k + .5f)), 56);
            if (x + r.w + 2 > 1024) { x = 2; y += 58; }
            if (y + 58 > 1024) break;
            for (int b = 0; b < 56; ++b) for (int q = 0; q < r.w; ++q) {
                u8* p = a.at(x + q, y + b); p[0] = p[1] = p[2] = 255; p[3] = r.at(q, b)[3];
            }
            g[i] = {u16(x), u16(y), u16(r.w), 56, 0, 56, u16(std::max(1, int(cell.advance * k + .5f) - 5))};
            x += r.w + 2; ++good;
        }
        if (good < 60) return {};
        glyphs = std::move(g);
        return atlas = std::move(a);
    }
    void Backdrop(Canvas& c) {
        for (int y = 0; y < H; ++y) for (int x = 0; x < W; ++x) {
            const float t = float(y) / H;
            Rgba q = t < .55f ? Mix(0xFF0B0719u, 0xFF1D0E3Au, t / .55f) : Mix(0xFF1D0E3Au, 0xFF0A0516u, (t - .55f) / .45f);
            u8* p = c.im.at(x, y); p[0] = u8(q.r); p[1] = u8(q.g); p[2] = u8(q.b); p[3] = 255;
        }
        c.Glow(880, 330, 760, 560, 0x705A1E9Cu);
        c.Glow(260, 820, 620, 460, 0x58A01668u);
        c.Draw(assets->Sprite("menu_background_04"), 0, 0, W, H, 0x22A070FFu, true);
        c.Draw(assets->Sprite("menu_background_03"), 430, -60, 900, 900, 0x8C05020Cu);
        c.Draw(assets->Sprite("menu_background_02"), 360, -130, 1040, 1040, 0x2EC9A6FFu);
        c.Draw(assets->Sprite("core_bg_effect_01"), -190, 560, 660, 660, 0x66000000u);
        for (int y = 0; y < H; ++y) for (int x = 0; x < W; ++x) { // vignette
            const float dx = (x - W / 2.f) / (W / 2.f), dy = (y - H / 2.f) / (H / 2.f), v = std::max(0.f, (dx * dx + dy * dy - .8f) * .45f);
            if (v > 0) c.Blend(x, y, 0xFF040208u, std::min(v, .7f));
        }
    }
    void Frame(Canvas& c, int active) {
        Backdrop(c);
        c.Draw(assets->Sprite("core_line_parts_01"), 24, 88, 560, 24, 0xC0E6D2FFu);
        c.Line(584, 100, 632, kLilac.fade(.55f));
        static constexpr const char* money[3] = {"core_money_icon_03", "core_money_icon_01", "core_money_icon_02"};
        static constexpr u32 tint[3] = {0xFFF6D27Au, 0xFFF3ECFFu, 0xFFFF86D4u};
        for (int i = 0; i < 3; ++i) c.Draw(assets->Sprite(money[i]), 712 + 176 * i, 34, 40, 40, tint[i]);
        static constexpr const char* tab[4] = {"Battle", "Chapter", "Arsenal", "Records"};
        static constexpr const char* icon[4] = {"menu_chaptermenu_icon_02", "menu_chaptermenu_icon_04", "menu_category_02", "menu_chaptermenu_icon_03"};
        for (int i = 0; i < 4; ++i) {
            const int x = 24 + 300 * i;
            if (i == active) {
                c.Glow(x + 146, 1030, 210, 70, 0xB0E0208Cu);
                c.Plate(x, 988, 292, 78, 26, 0xFF7C1F8Cu, 0xFF3A0C4Cu, 0xFFFF9BE0u, 2.4f);
            } else c.Plate(x, 988, 292, 78, 26, 0xD0180B30u, 0xE00C0618u, 0xB08F63E0u);
            c.Draw(assets->Sprite(icon[i]), x + 26, 1006, 44, 44, i == active ? 0xFFFFFFFFu : 0xFFA58CD0u);
            Heading(c, tab[i], x + 84, 1000, 54, i == active ? Rgba(0xFFFFFFFFu) : Rgba(0xFFB9A6DCu), i == active ? Rgba(0xFFFFB6E8u) : Rgba(0xFF8A74B8u));
        }
    }
    void Track(Canvas& c, int x, int y, int w, int h) {
        c.Plate(x - 3, y - 3, w + 6, h + 6, h / 2, 0xFF05020Cu, 0xFF12081Fu, 0xFF6F55A8u, 1.4f);
    }
    Image Page(std::string_view id) {
        Canvas c(W, H);
        if (id == "wait") {
            Backdrop(c);
            c.Glow(620, 430, 560, 330, 0x90D0208Cu);
            c.Draw(assets->Sprite("b3_titlelogo"), 170, 140, 900, 541);
            c.Draw(assets->Sprite("hud_gameover_rose_e_01"), 30, 690, 300, 268, 0xB0FFFFFFu);
            c.Draw(assets->Sprite("hud_gameover_rose_f_01"), 900, 700, 320, 260, 0xB0FFFFFFu);
            return std::move(c.im);
        }
        if (id == "battle") {
            Frame(c, 0);
            Panel(c, 24, 118, 452, 852);
            c.Glow(250, 380, 250, 300, 0x70B040D0u);
            c.Draw(assets->Sprite("menu_gear_04"), 60, 150, 380, 380, 0x24E0C0FFu);
            Track(c, 52, 722, 396, 24); Track(c, 52, 806, 396, 24);
            c.Line(52, 854, 396, kLilac.fade(.4f), true);
            Panel(c, 492, 118, 724, 508);
            c.Line(516, 196, 676, kLilac.fade(.5f));
            for (int i = 0; i < 3; ++i) {
                Track(c, 624, 290 + 138 * i, 564, 16);
                if (i) c.Line(516, 206 + 138 * i, 676, kLilac.fade(.22f), true);
            }
            Panel(c, 492, 640, 724, 192);
            Heading(c, "Demons", 516, 646, 42, kGold, 0xFFD89A5Cu);
            Heading(c, "Weapons", 950, 646, 42, kGold, 0xFFD89A5Cu);
            for (int i = 0; i < 3; ++i) c.Draw(assets->Sprite("menu_main_slot_04"), 512 + 138 * i, 692, 132, 132, 0x80B48CFFu);
            for (int i = 0; i < 2; ++i) c.Draw(assets->Sprite("menu_main_slot_04"), 944 + 134 * i, 692, 132, 132, 0x80FF8CD0u);
            Panel(c, 492, 846, 724, 124);
            return std::move(c.im);
        }
        if (id == "chapter") {
            Frame(c, 1);
            Panel(c, 24, 118, 380, 852);
            Heading(c, "Umbran Tears", 48, 130, 50, kGold, 0xFFD89A5Cu);
            c.Line(48, 716, 332, kLilac.fade(.4f), true);
            Heading(c, "Best award", 48, 726, 46, kGold, 0xFFD89A5Cu);
            Panel(c, 420, 118, 796, 852);
            Heading(c, "Verses", 446, 130, 56);
            c.Line(446, 204, 744, kLilac.fade(.5f));
            for (int k = 0; k < 2; ++k) c.Plate(k ? 1124 : 1036, 134, 72, 60, 16, 0xFF4A1A68u, 0xFF200B34u, 0xFFD79BFFu);
            c.Draw(assets->Sprite("menu_pause_icon_05"), 1058, 148, 28, 32, 0xFFFFFFFFu, false, true);
            c.Draw(assets->Sprite("menu_pause_icon_05"), 1146, 148, 28, 32);
            return std::move(c.im);
        }
        if (id == "arsenal") {
            Frame(c, 2);
            Panel(c, 24, 118, 1192, 536);
            static constexpr const char* t[4] = {"Weapons", "Infernal Demons", "Accessories", "Lollipops"};
            static constexpr const char* ic[4] = {"menu_category_02", "menu_category_01", "core_category_icon_02", "menu_category_03"};
            for (int i = 0; i < 4; ++i) {
                c.Draw(assets->Sprite(ic[i]), 46, 128 + 132 * i, 32, 32, kGold);
                Heading(c, t[i], 88, 122 + 132 * i, 40, kGold, 0xFFD89A5Cu);
                if (i) c.Line(46, 120 + 132 * i, 1148, kLilac.fade(.28f), true);
            }
            Panel(c, 24, 668, 1192, 302);
            c.Glow(172, 820, 170, 150, 0x80B030C0u);
            c.Draw(assets->Sprite("menu_main_slot_01"), 44, 690, 256, 256, 0x50C9A6FFu);
            return std::move(c.im);
        }
        Frame(c, 3);
        for (int i = 0; i < kListed; ++i) {
            const int x = i < 10 ? 24 : 624, y = 196 + 78 * (i % 10);
            c.Plate(x, y, 592, 70, 18, 0xC81C0D38u, 0xD80E0720u, 0x908F63E0u, 1.3f);
        }
        return std::move(c.im);
    }
    static Image Fit(const Image& s, int w, int h) {
        if (!s) return {};
        const float k = std::min(float(w) / s.w, float(h) / s.h);
        const Image r = Resize(s, std::max(1, int(s.w * k + .5f)), std::max(1, int(s.h * k + .5f)));
        Image o(w, h);
        const int dx = (w - r.w) / 2, dy = (h - r.h) / 2;
        for (int y = 0; y < r.h; ++y) std::copy_n(r.at(0, y), std::size_t(r.w) * 4, o.at(dx, dy + y));
        return o;
    }
    /// Reads "12:34:" style numbers off the front of a key (no sscanf: its glibc alias is missing on Android).
    static bool Take(std::string_view& k, int& out) {
        std::size_t i = 0; int v = 0;
        for (; i < k.size() && i < 5 && k[i] >= '0' && k[i] <= '9'; ++i) v = v * 10 + (k[i] - '0');
        if (!i || (i < k.size() && k[i] != ':')) return false;
        k.remove_prefix(std::min(k.size(), i + 1)); out = v;
        return true;
    }
    Image Make(std::string_view k) {
        if (k.starts_with("module:")) k.remove_prefix(7);
        if (k == "font") {
            Image f = Font();
            note = f ? "" : "Game art could not be read: " + assets->error();
            return f;
        }
        if (k.starts_with("page:")) return Page(k.substr(5));
        if (k.starts_with("s:")) return assets->Sprite(k.substr(2));
        if (k.starts_with("z:")) { int w = 0, h = 0; k.remove_prefix(2); // z:<w>:<h>:<sprite>, fitted and centred
            if (!Take(k, w) || !Take(k, h) || w < 4 || h < 4 || w > 512 || h > 512) return {};
            return Fit(assets->Sprite(k), w, h);
        }
        if (k.starts_with("t:")) { // t:<w>:<h>:<found>:<animal>: the game's black silhouettes, lit up once found
            int w = 0, h = 0, on = 0, a = 0; k.remove_prefix(2);
            if (!Take(k, w) || !Take(k, h) || !Take(k, on) || !Take(k, a) || w < 4 || h < 4 || w > 512 || h > 512) return {};
            Image m = Fit(assets->Sprite(S("menu_pause_keturuiicon_%02d", a)), w, h);
            for (int y = 0; y < m.h; ++y) for (int x = 0; x < m.w; ++x) {
                u8* p = m.at(x, y);
                const float red = std::clamp((p[0] - std::max(p[1], p[2])) / 110.f, 0.f, 1.f);
                const Rgba q = on ? Mix(Mix(0xFFFFF6FFu, 0xFFC79BFFu, float(y) / m.h), 0xFFFF2050u, red) : Rgba(0xFF4B3874u);
                p[0] = u8(q.r); p[1] = u8(q.g); p[2] = u8(q.b);
                if (!p[3]) p[0] = p[1] = p[2] = 0;
            }
            return m;
        }
        if (k.starts_with("p:")) { // portrait, dissolving where the artwork is cut off
            Image m = Fit(assets->Sprite(k.substr(2)), 396, 452);
            for (int y = 0; y < m.h; ++y) for (int x = 0; x < m.w; ++x) {
                const float f = std::clamp((m.h - y) / 120.f, 0.f, 1.f) * std::clamp(x / 36.f, 0.f, 1.f) * std::clamp((m.w - x) / 24.f, 0.f, 1.f);
                m.at(x, y)[3] = u8(m.at(x, y)[3] * f);
            }
            return m;
        }
        if (k.starts_with("bar:")) { // glossy slanted gauge fill
            static constexpr u32 col[5][2] = {{0xFF38E07Au,0xFF0E7A4Cu},{0xFFC77BFFu,0xFF5A1FC0u},{0xFFFF5FC4u,0xFF8C1590u},{0xFFFFD98Au,0xFFB8651Eu},{0xFFFF5A6Cu,0xFF9A0F30u}};
            const int i = std::clamp(k.size() > 4 ? k[4] - '0' : 0, 0, 4);
            Image m(564, 24);
            for (int y = 0; y < m.h; ++y) for (int x = 0; x < m.w; ++x) {
                Rgba q = Mix(col[i][0], col[i][1], float(y) / m.h);
                q = Mix(q, 0xFFFFFFFFu, (y < 7 ? .32f : 0) + ((x + y) % 46 < 20 ? .08f : 0));
                u8* p = m.at(x, y); p[0] = u8(q.r); p[1] = u8(q.g); p[2] = u8(q.b); p[3] = 255;
            }
            return m;
        }
        if (k.starts_with("h:")) { // h:<width>:<px>:<align>:<style>:<text>
            k.remove_prefix(2);
            int v[4] = {};
            for (int& q : v) { const auto p = k.find(':'); if (p == k.npos) return {}; q = std::atoi(std::string(k.substr(0, p)).c_str()); k.remove_prefix(p + 1); }
            if (v[0] < 8 || v[0] > 1240 || v[1] < 8 || v[1] > 160) return {};
            Canvas c(v[0], v[1] + 6);
            int px = v[1];
            const int w = type->Measure(4, Wide(k), px / 76.f);
            if (w > v[0] - 4) px = px * (v[0] - 4) / w;
            static constexpr u32 st[3][2] = {{0xFFFFFFFFu, 0xFFB98CFFu}, {0xFFFFE9B8u, 0xFFD89A5Cu}, {0xFFFFFFFFu, 0xFFFF8AD8u}};
            const int s = std::clamp(v[3], 0, 2);
            Heading(c, std::string(k).c_str(), v[2] == 1 ? v[0] / 2 : v[2] == 2 ? v[0] - 3 : 0, (v[1] - px) / 2, px, st[s][0], st[s][1], v[2]);
            return std::move(c.im);
        }
        return {};
    }

    // ---- live data ----------------------------------------------------------------------------
    const std::string& Name(const std::string& label) { // never waits for the art worker
        static const std::string none;
        if (const auto it = names.find(label); it != names.end()) return it->second;
        std::unique_lock lock(art_mutex, std::try_to_lock);
        if (!lock || !assets) return none;
        std::string t = assets->Text(label);
        for (const char* q : {"\xE2\x80\x9C", "\xE2\x80\x9D"}) for (std::size_t p; (p = t.find(q)) != t.npos;) t.replace(p, 3, "\"");
        for (const char* q : {"\xE2\x80\x98", "\xE2\x80\x99"}) for (std::size_t p; (p = t.find(q)) != t.npos;) t.replace(p, 3, "'");
        if (t.empty()) return none;
        return names[label] = t;
    }
    void Num(const std::string& k, long long v) { host.publish_i64(host.userdata, k.c_str(), v); }
    void Txt(const std::string& k, const std::string& v) { host.publish_text(host.userdata, k.c_str(), v.c_str()); }

    static const ChapterName* Listed(int slot) { for (const auto& c : kChapter) if (c.slot == slot) return &c; return nullptr; }

    void Sample(const EdenDsmodHostApi& h) {
        host = h;
        if (!reader) return;
        vit = reader->SampleVitals();
        verse = reader->SampleVerse();
        seen |= vit.present;
        if (tick % 10 == 0) {
            book = reader->SampleBook(vit.who);
            saved = book.weapons != 0; // the save block is blank until a file is loaded
            here = reader->SampleChapter();
            if (here.index > 0 && Listed(here.index) && pick < 0) pick = here.index;
        }
        if (tick % 30 == 5) ScanRecords();
        ++tick;
        PublishHead(); PublishBattle(); PublishChapter(); PublishArsenal(); PublishRecords();
        Num("b3.seen", seen && tick > 12); // page_binds need to see the 0 first
        Num("b3.live", vit.present);
        if (std::unique_lock lock(art_mutex, std::try_to_lock); lock) shown = note;
        Num("b3.bad", !shown.empty()); Txt("b3.note", shown);
        Num("ch.jump", jump > 0); jump -= jump > 0;
        if (tick % 120 == 0) if (std::unique_lock lock(art_mutex, std::try_to_lock); lock && assets && Clk::now() - art_used > std::chrono::seconds(15)) assets->Trim();
    }
    /// A chapter's award, or -1: a blank save reads as 0 (Clear), so at least one finished verse is required.
    int Award(int d, const Chapter& c) const {
        const int a = reader->Award(d, c.index);
        for (int v = 0; a >= 0 && v < c.verses; ++v) if (reader->Best(d, c.index, v).any) return a;
        return -1;
    }
    void ScanRecords() {
        const int d = diff < 0 ? book.difficulty : diff;
        for (int i = 0; i < kListed; ++i) {
            Row r;
            const Chapter c = reader->At_(kChapter[i].slot);
            r.award = Award(d, c); r.verses = c.verses; r.tears = c.tears; r.have = c.have;
            for (int v = 0; v < c.verses; ++v) r.pure += reader->Best(d, c.index, v).medal == 6;
            for (int k = 0; k < 4; ++k) r.known |= Award(k, c) >= 0 || reader->Best(k, c.index, 0).any;
            r.known |= c.index == here.index;
            rows[i] = r;
        }
    }
    void PublishHead() {
        std::string kind, name;
        if (const ChapterName* c = Listed(here.index)) { kind = c->kind; name = c->name; }
        else if (here.index >= 0x14) { kind = "Phenomenal Remnant"; name = S("Remnant %d", here.index - 0x13); }
        else { kind = "Umbra Witch"; name = reader->Phase() == 0x9B0 ? "Witch Trials" : "The Gates of Hell"; }
        if (here.index < 0 && reader->Phase() != 0x9B0) name = "Between chapters";
        Txt("hd.kind", "module:h:420:52:0:0:" + kind);
        Txt("hd.name", name);
        Txt("hd.m0", Commas(book.halos)); Txt("hd.m1", Commas(book.seeds)); Txt("hd.m2", Commas(book.orbs));
    }
    void PublishBattle() {
        const int w = vit.who;
        Txt("bt.face", S("module:p:%s", kPortrait[w]));
        Txt("bt.name", S("module:h:404:72:1:2:%s", kWho[w]));
        Txt("bt.alias", Name(S("CORE_CHARA_ALIAS_%02d", w + 1)));
        Num("bt.hp", vit.hp); Num("bt.hpmax", std::max(1, vit.hp_max));
        Num("bt.low", vit.present && vit.hp * 4 <= vit.hp_max);
        Txt("bt.hpt", vit.present ? Commas(vit.hp) + " / " + Commas(vit.hp_max) : "-");
        Num("bt.mp", int(vit.mp * 10)); Num("bt.mpmax", std::max(1, int(vit.mp_max * 10)));
        Txt("bt.mpt", vit.present ? S("%d / %d", int(vit.mp + .5f), int(vit.mp_max + .5f)) : "-");
        const bool red = vit.present && vit.red > 0, yel = vit.present && vit.yellow > 0;
        Num("bt.red", red); Num("bt.yel", yel); Num("bt.calm", !red && !yel);
        Txt("bt.redt", S("%ds", int(vit.red / 60) + 1)); Txt("bt.yelt", S("%ds", int(vit.yellow / 60) + 1));
        Txt("bt.hearts", S("%d / 12", book.hearts)); Txt("bt.pearls", S("%d / 10", book.pearls));

        const Verse& v = verse;
        const bool fight = v.active && vit.present;
        const bool rated = fight && (v.need[3].combo > 0 || v.need[3].time > 0); // Casual has no thresholds
        Num("vs.on", fight); Num("vs.off", !fight);
        Txt("vs.title", fight ? S("module:h:300:64:0:0:Verse %d", v.index + 1) : "module:h:300:64:0:0:Verse");
        int tier[3] = {1, 1, 1}; // 1 stone .. 5 platinum
        for (int i = 0; i < 4; ++i) {
            if (v.combo >= v.need[i].combo) tier[0] = i + 2;
            if (v.time <= v.need[i].time) tier[1] = i + 2;
            if (v.damage <= v.need[i].damage) tier[2] = i + 2;
        }
        const Need& top = v.need[3];
        const int live = v.combo + v.chain;
        Txt("vs.v0", fight ? Commas(v.combo) : "-"); Txt("vs.v1", fight ? Clock(v.time) : "-"); Txt("vs.v2", fight ? Commas(v.damage) : "-");
        for (int i = 0; i < 3; ++i) { Txt(S("vs.m%d", i), rated ? MedalKey(tier[i], w, 92) : ""); Num(S("vs.r%d", i), rated); }
        auto frac = [](double a, double b) { return b > 0 ? int(std::clamp(a / b, 0., 1.) * 1000) : 0; };
        Num("vs.b0", rated ? frac(v.combo, top.combo) : 0);
        Num("vs.b1", rated ? frac(v.time, top.time) : 0);
        Num("vs.b2", rated ? frac(v.damage, std::max(1, v.need[0].damage)) : 0);
        Num("vs.b0p", rated ? frac(live, top.combo) : 0);
        Num("vs.late", rated && tier[1] < 5);
        std::string n0, n1, n2, msg;
        if (rated) {
            n0 = v.combo >= top.combo ? "Platinum reached" : Commas(top.combo - v.combo) + " more for Platinum";
            if (v.chain > 0) n0 += S("   Chain %s", Commas(v.chain).c_str());
            n1 = v.time <= top.time ? Clock(top.time - v.time) + " left for Platinum"
                : tier[1] > 1 ? S("%s until %s", kMedalName[tier[1]], Clock(v.need[tier[1] - 2].time).c_str()) : "All time medals missed";
            n2 = v.damage <= top.damage ? "Untouched" : tier[2] > 1 ? S("%s up to %s", kMedalName[tier[2]], Commas(v.need[tier[2] - 2].damage).c_str()) : "Stone";
            if (v.damage <= top.damage && top.damage > 0) n2 = S("Platinum up to %d", top.damage);
            const bool clean = tier[1] == 5 && tier[2] == 5;
            msg = clean && tier[0] == 5 ? "Pure Platinum pace" : clean ? "Pure Platinum possible" : S("%s / %s / %s", kMedalName[tier[0]], kMedalName[tier[1]], kMedalName[tier[2]]);
            Num("vs.pure", clean);
        } else {
            msg = fight ? "No medal targets here" : "Waiting for a fight";
            if (!fight) { n0 = "Combo points"; n1 = "Verse time"; n2 = "Damage taken"; }
            Num("vs.pure", 0);
        }
        Txt("vs.n0", n0); Txt("vs.n1", n1); Txt("vs.n2", n2); Txt("vs.msg", msg);

        for (int i = 0; i < 3; ++i) {
            const int d = book.demon[i]; const bool ok = saved && (w == 0 ? d >= 0 && d < 13 : w == 1 && i == 0);
            Num(S("ld.d%d", i), ok); Txt(S("ld.di%d", i), ok ? S("module:z:118:118:core_beast_icon_small_%02d_01", w == 1 ? 13 : kDemon[d]) : "");
        }
        for (int i = 0; i < 2; ++i) {
            const int d = book.weapon[i]; const bool ok = saved && d >= 0 && d < 17 && (i == 0 || d != book.weapon[0]);
            Num(S("ld.w%d", i), ok); Txt(S("ld.wi%d", i), ok ? S("module:z:116:116:core_weapon_icon_%03d", kWeapon[d].icon) : "");
        }
        int any = 0;
        for (int i = 0; i < kVerses; ++i) {
            const Run r = here.index > 0 && i < std::max(1, here.verses) ? reader->ThisRun(i) : Run{};
            Num(S("rn.%d", i), r.any && r.medal >= 0); Txt(S("rn.i%d", i), r.any ? MedalKey(r.medal, w, 42) : ""); any += r.any;
        }
        Num("rn.none", !any);
    }
    void PublishChapter() {
        const int slot = pick > 0 ? pick : 1;
        const ChapterName* n = Listed(slot);
        const Chapter c = reader->At_(slot);
        const int d = diff < 0 ? book.difficulty : diff;
        const bool tears = slot >= 2 && slot <= 18 && kTear[slot - 2][0] >= 0;
        Txt("ch.title", S("%s   %s", n ? n->kind : "", n ? n->name : ""));
        Txt("ch.diff", kDifficulty[d]);
        Num("ch.now", slot == here.index);
        Num("ch.tears", tears); Num("ch.notears", !tears);
        for (int i = 0; i < 3; ++i) {
            const int a = tears ? kTear[slot - 2][i] : -1;
            const bool got = c.have >> i & 1;
            Txt(S("tr.i%d", i), a < 0 ? "" : S("module:t:104:96:%d:%d", got, a + 1));
            Txt(S("tr.n%d", i), a < 0 ? "" : kAnimal[a]);
            Txt(S("tr.s%d", i), a < 0 ? "" : got ? "Found" : std::string("Not found yet"));
            Num(S("tr.g%d", i), got);
        }
        const int award = Award(d, c);
        Txt("ch.award", award >= 0 ? MedalKey(award, 0, 136) : ""); Num("ch.hasaward", award >= 0);
        Txt("ch.awardt", award >= 0 ? kMedalName[award] : "Not cleared yet");
        int pure = 0, fresh = 0;
        const bool live = slot == here.index && d == book.difficulty;
        for (int i = 0; i < kVerses; ++i) {
            const bool on = i < c.verses;
            const Run best = on ? reader->Best(d, slot, i) : Run{};
            const Run now = on && live ? reader->ThisRun(i) : Run{}; // not in the saved bests until the chapter ends
            const Run& r = now.any ? now : best;
            Num(S("vr.r%d", i), now.any); fresh += now.any;
            Num(S("vr.%d", i), on); Num(S("vr.h%d", i), r.any); Num(S("vr.e%d", i), on && !r.any);
            Txt(S("vr.i%d", i), r.any ? MedalKey(r.medal, 0, 66) : "");
            Txt(S("vr.t%d", i), r.any ? Clock(r.time) : ""); Txt(S("vr.c%d", i), r.any ? Commas(r.combo) + " pts" : "");
            Txt(S("vr.d%d", i), r.any ? (r.damage ? Commas(r.damage) + " dmg" : std::string("No damage")) : "");
            pure += r.medal == 6 || best.medal == 6;
        }
        Num("ch.fresh", fresh > 0);
        Txt("ch.pure", c.verses ? S("%d of %d Pure Platinum", pure, c.verses) : "");
    }
    static bool Equipped(const Book& b, int cat, int id) {
        if (!b.weapons) return false;
        if (cat == 0) return b.weapon[0] == id || b.weapon[1] == id;
        if (cat == 1) return b.demon[0] == id || b.demon[1] == id || b.demon[2] == id;
        return cat == 2 && (b.charm[0] == id || b.charm[1] == id || b.charm[2] == id);
    }
    void PublishArsenal() {
        auto own = [&](int cat, int id) { return cat == 0 ? book.weapons >> id & 1 : cat == 1 ? book.demons >> id & 1 : book.charms >> id & 1; };
        int n[3] = {};
        for (int i = 0; i < 15; ++i) { const int id = kWeaponOrder[i]; const bool o = own(0, id); n[0] += o; Num(S("aw.%d", i), o); Num(S("aw.e%d", i), Equipped(book, 0, id)); }
        for (int i = 0; i < 12; ++i) { const int id = kDemonOrder[i]; const bool o = own(1, id); n[1] += o; Num(S("ad.%d", i), o); Num(S("ad.e%d", i), Equipped(book, 1, id)); }
        for (int i = 0; i < 16; ++i) { const bool o = own(2, i + 1); n[2] += o; Num(S("aa.%d", i), o); Num(S("aa.e%d", i), Equipped(book, 2, i + 1)); }
        for (int i = 0; i < 10; ++i) { Num(S("ai.%d", i), book.items[i] > 0); Txt(S("ai.n%d", i), S("x%d", book.items[i])); }
        Txt("ar.n0", S("%d / 15", n[0])); Txt("ar.n1", S("%d / 12", n[1])); Txt("ar.n2", S("%d / 16", n[2]));
        const int cat = sel / 100, k = sel % 100;
        std::string icon, name, kind, text; bool have = true;
        if (cat == 0) {
            const int id = kWeaponOrder[std::min(k, 14)]; have = own(0, id);
            icon = S("module:z:220:220:core_weapon_icon_%03d", kWeapon[id].icon); kind = "Weapon";
            name = Name(S("COP_NAME_%s", kWeapon[id].label)); text = Name(S("COP_DETAIL_%s", kWeapon[id].label));
        } else if (cat == 1) {
            const int id = kDemonOrder[std::min(k, 11)]; have = own(1, id);
            icon = S("module:z:220:220:core_beast_icon_small_%02d_01", kDemon[id]); kind = "Infernal Demon";
            name = Name(S("CORE_BEAST_NAME_%02d", kDemon[id])); text = Name(S("CORE_BEAST_DETAIL_%02d", kDemon[id]));
        } else if (cat == 2) {
            const int id = std::min(k, 15) + 1, ic = kCharm[id]; have = own(2, id);
            const std::string l = ic == 16 ? "AC_A_001" : S("AC_B_%03d", ic);
            icon = S("module:z:220:220:accessory_icon_%02d", ic); kind = "Accessory"; name = Name("COP_NAME_" + l); text = Name("COP_SHOP_" + l);
        } else {
            const int i = std::min(k, 9);
            icon = S("module:z:220:220:item_icon_use_%02d", i + 4); kind = S("Lollipop   You have %d", book.items[i]);
            name = Name(S("COP_NAME_IT_O_%03d", i + 4)); text = Name(S("COP_SHOP_IT_O_%03d", i + 4));
        }
        if (cat < 2 && !have) { name = "Not yet obtained"; text = "Keep playing and this page fills itself in."; }
        else if (cat == 2 && !have) kind += "   Not owned";
        else if (cat < 3 && Equipped(book, cat, cat == 0 ? kWeaponOrder[std::min(k, 14)] : cat == 1 ? kDemonOrder[std::min(k, 11)] : k + 1)) kind += "   Equipped";
        // Long entries turn like pages; each page ends at a word, at a sentence when one is near.
        std::vector<std::string> pages;
        for (std::string rest = text; !rest.empty();) {
            std::size_t cut = rest.size();
            if (cut > 270) {
                cut = rest.rfind(' ', 270);
                if (cut == rest.npos) cut = 270;
                if (const auto dot = rest.rfind(". ", 270); dot != rest.npos && dot > 150) cut = dot + 1;
            }
            pages.push_back(rest.substr(0, cut));
            rest.erase(0, std::min(rest.size(), cut + 1));
        }
        const int leaves = int(pages.size());
        if (leaves) { leaf %= leaves; text = pages[std::size_t(leaf)]; }
        Num("dt.more", leaves > 1); Txt("dt.leaf", S("Tap for more   %d / %d", leaf + 1, leaves));
        Txt("dt.icon", icon); Num("dt.have", have || cat >= 2); Txt("dt.name", name); Txt("dt.kind", kind); Txt("dt.text", text);
        Num("dt.cx", cat == 0 ? k * 76 : cat == 1 ? k * 76 : cat == 2 ? k * 71 : k * 112); Num("dt.cy", cat * 132);
    }
    void PublishRecords() {
        const int d = diff < 0 ? book.difficulty : diff;
        for (int i = 0; i < 4; ++i) Num(S("rc.d%d", i), i == d);
        for (int i = 0; i < kListed; ++i) {
            const Row& r = rows[i];
            Txt(S("rc.n%d", i), r.known ? kChapter[i].name : "- - -"); Num(S("rc.k%d", i), r.known);
            Num(S("rc.a%d", i), r.award >= 0); Txt(S("rc.ai%d", i), MedalKey(r.award, 0, 56));
            Txt(S("rc.p%d", i), r.verses ? S("%d/%d", r.pure, r.verses) : "-");
            const bool t = kChapter[i].slot >= 2 && kChapter[i].slot <= 18 && kTear[kChapter[i].slot - 2][0] >= 0;
            for (int k = 0; k < 3; ++k) { (void)t; Num(S("rc.g%d_%d", i, k), r.have >> k & 1); }
            Num(S("rc.h%d", i), kChapter[i].slot == here.index);
        }
    }
    bool Act(std::string_view a, std::int64_t v) {
        if (a == "pick" && v >= 0 && v < kListed) { pick = kChapter[v].slot; jump = 20; return true; }
        if (a == "step") { pick = std::clamp((pick > 0 ? pick : 1) + int(v), 1, kListed); return true; }
        if (a == "here") { if (!Listed(here.index)) return false; pick = here.index; diff = -1; return true; }
        if (a == "diff" && v >= 0 && v < 4) { diff = int(v); if (reader) ScanRecords(); return true; }
        if (a == "sel" && v >= 0 && v < 400) { sel = int(v); leaf = 0; return true; }
        if (a == "more") { ++leaf; return true; }
        return false;
    }
};

Module* M(void* p) { return static_cast<Module*>(p); }
EdenDsmodBool Supports(const char* b) { return b && std::string_view(b).starts_with(kBuild); }
void* Create(const EdenDsmodHostApi* h, const char*) try {
    if (!h || h->abi_version != EDEN_DSMOD_MODULE_ABI_VERSION || h->abi_hash != EDEN_DSMOD_MODULE_ABI_HASH || h->title_id != kTitle || !h->read_memory || !h->read_romfs) return nullptr;
    auto m = std::make_unique<Module>();
    m->host = *h;
    Module* self = m.get();
    m->reader = std::make_unique<Reader>([self](u64 a, void* o, std::size_t n) { return self->host.read_memory(self->host.userdata, a, o, n) != 0; }, h->main_base);
    return m.release();
} catch (...) { return nullptr; }
void Destroy(void* p) { delete M(p); }
void SampleCb(void* p, const EdenDsmodHostApi* h) { try { if (p && h) M(p)->Sample(*h); } catch (...) {} }
void TickCb(void*, const EdenDsmodHostApi*) {}

void Configure(void* p, const EdenDsmodHostExtensions* e) { try {
    if (!p) return;
    Module& m = *M(p);
    std::lock_guard lock(m.art_mutex);
    m.has_ext = e && e->version == EDEN_DSMOD_EXT_VERSION && e->struct_size == sizeof *e && e->abi_hash == EDEN_DSMOD_EXT_HASH;
    if (m.has_ext) m.ext = *e;
    const EdenDsmodHostApi io = m.host; // copied: read_romfs is usable from the art worker
    const EdenDsmodHostExtensions x = m.ext;
    AstcDecode astc;
    if (m.has_ext && x.decode_astc) astc = [x](u32 w, u32 h, u32 bw, u32 bh, const u8* i, std::size_t n, u8* o, std::size_t z) { return x.decode_astc(x.userdata, w, h, bw, bh, i, n, o, z) != 0; };
    m.assets = std::make_unique<Assets>([io](const char* f, u64 at, void* o, std::size_t n) { return io.read_romfs(io.userdata, f, at, o, n); }, std::move(astc));
    m.type = std::make_unique<Type>(*m.assets);
} catch (...) {} }
EdenDsmodBool OnAction(void* p, const char* a, std::int64_t v) { try { return p && a && M(p)->Act(a, v); } catch (...) { return 0; } }
EdenDsmodBool LoadImageCb(void* p, const EdenDsmodHostApi* h, const char* key, void* to, EdenDsmodImageSink sink) { try {
    if (!p || !key || !sink) return 0;
    Module& m = *M(p);
    Image im;
    {
        std::lock_guard lock(m.art_mutex);
        if (!m.assets) return 0;
        im = m.Make(key);
        m.art_used = Clk::now();
        if (!im && h && h->log) h->log(h->userdata, EDEN_DSMOD_LOG_WARNING, S("b3: no picture for %s (%s)", key, m.assets->error().c_str()).c_str());
    }
    if (!im) return 0;
    sink(to, u32(im.w), u32(im.h), im.px.data(), im.px.size());
    return 1;
} catch (...) { return 0; } }
EdenDsmodBool DecodeFont(void* p, const u8* b, std::size_t n, void* to, EdenDsmodFontSink sink) { try {
    if (!p || !b || !sink || n < 6 || std::memcmp(b, "B3FONT", 6)) return 0;
    Module& m = *M(p);
    std::lock_guard lock(m.art_mutex);
    if (!m.assets) return 0;
    if (!m.Font()) { m.note = "Game art could not be read: " + m.assets->error(); return 0; }
    m.note.clear();
    m.art_used = Clk::now();
    sink(to, 56, 32, m.glyphs.data(), u32(m.glyphs.size()));
    return 1;
} catch (...) { return 0; } }

constexpr EdenDsmodModuleApi kApi{EDEN_DSMOD_MODULE_ABI_VERSION, sizeof(EdenDsmodModuleApi), 0, EDEN_DSMOD_MODULE_ABI_HASH, kTitle, "Bayonetta 3 companion",
    EDEN_DSMOD_CAP_ROMFS_READ | EDEN_DSMOD_CAP_EXTENSIONS, Supports, Create, Destroy, SampleCb, TickCb};
constexpr EdenDsmodModuleExtensions kExt{EDEN_DSMOD_EXT_VERSION, sizeof(EdenDsmodModuleExtensions), EDEN_DSMOD_EXT_HASH, Configure, OnAction, LoadImageCb};
constexpr EdenDsmodFontExtensions kFont{EDEN_DSMOD_FONT_EXT_VERSION, sizeof(EdenDsmodFontExtensions), EDEN_DSMOD_FONT_EXT_HASH, DecodeFont};
} // namespace

#define B3_EXPORT extern "C" __attribute__((visibility("default")))
B3_EXPORT const EdenDsmodModuleApi* eden_dsmod_get_module(u32 v, u64 h) { return v == EDEN_DSMOD_MODULE_ABI_VERSION && h == EDEN_DSMOD_MODULE_ABI_HASH ? &kApi : nullptr; }
B3_EXPORT const EdenDsmodModuleExtensions* eden_dsmod_get_extensions(u32 v, u64 h) { return v == EDEN_DSMOD_EXT_VERSION && h == EDEN_DSMOD_EXT_HASH ? &kExt : nullptr; }
B3_EXPORT const EdenDsmodFontExtensions* eden_dsmod_get_font_extensions(u32 v, u64 h) { return v == EDEN_DSMOD_FONT_EXT_VERSION && h == EDEN_DSMOD_FONT_EXT_HASH ? &kFont : nullptr; }
