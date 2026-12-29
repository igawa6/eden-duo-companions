// SPDX-FileCopyrightText: Copyright 2026 Daniel Vergara
// SPDX-License-Identifier: GPL-3.0-or-later
#include "ffr_pages.h"
#include "ffr_rich.h"

#include <algorithm>
#include <cmath>
#include <cstdio>

namespace ffr {
namespace {

// Palette sampled from the game's menu art (T_BtlWindow_*, T_CharaListBG*, T_CommonListSelect, list labels).
constexpr Rgba kInk = C(0xFFF2F5F7), kInkDim = C(0xFFA7B8C4), kInkFaint = C(0xFF6E8392);
constexpr Rgba kNavy = C(0xFF0A131B), kPanel = C(0xD0213E4F);
constexpr Rgba kLine = C(0xFF5EC4E6), kLineDim = C(0x805EC4E6), kGold = C(0xFFE6C36B);
constexpr Rgba kHp = C(0xFF7ED957), kHpBack = C(0xFF22362A), kMp = C(0xFF58B7F5), kMpBack = C(0xFF1C2D3C);
constexpr Rgba kShadow = C(0xA0000000);
constexpr Rgba kFoe = C(0xFFE8704F), kFoeBack = C(0xFF3A2220), kFoeInk = C(0xFFF5B4A4);  // enemy side

const char* kUi = "FFRS/Content/UI/Textures/";
std::string Ui(const std::string& rel) { return std::string(kUi) + rel + ".uasset"; }

std::string Num(long long v) {
    std::string s = std::to_string(v < 0 ? -v : v), o;
    for (size_t i = 0; i < s.size(); ++i) {
        if (i && (s.size() - i) % 3 == 0) o += ',';
        o += s[i];
    }
    return v < 0 ? "-" + o : o;
}

std::string ItemName(const Art& a, int id) {
    const std::string s = GameItemName(a, id);
    return s.empty() ? "#" + std::to_string(id) : s;
}
}  // namespace

std::string GameItemName(const Art& a, int id) {
    std::string s;
    if (id < 10000) s = a.text("ST_ConsumablesName", "ConsumablesName" + std::to_string(id));
    else if (id < 13000) s = a.text("ST_EquipmentName", "EquipmentName" + std::to_string(id));
    else if (id < 14000) s = a.text("ST_VisionName", "VisionName" + std::to_string(id));
    else if (id < 30000) s = a.text("ST_ValuableName", "ValuableName" + std::to_string(id));
    else s = a.text("ST_ArtifactName", "ArtifactName" + std::to_string(id));
    return PlainText(s);
}

namespace {
// A token's value: EffectNParamM the effect's parameter, EffectNTurn its turns, anything else (or what the data lacks) the mark
std::string TokenValue(const std::string& token, const EffectParams* effects) {
    int n = 0, m = 0, used = 0;
    const bool param = std::sscanf(token.c_str(), "Effect%dParam%d%n", &n, &m, &used) == 2 && size_t(used) == token.size();
    if (!param) used = 0;
    const bool rate = !param && std::sscanf(token.c_str(), "Effect%dParam%dRate%n", &n, &m, &used) == 2 && used > 0 && size_t(used) == token.size();
    if (!rate && !param) used = 0;
    const bool turn = !param && !rate && std::sscanf(token.c_str(), "Effect%dTurn%n", &n, &used) == 1 && used > 0 && size_t(used) == token.size();
    if (!effects || (!param && !rate && !turn) || n < kTokenBase || size_t(n - kTokenBase) >= effects->size()) return kTokenUnknown;
    const Effect& e = (*effects)[size_t(n - kTokenBase)];

    if (param && m >= kTokenBase && size_t(m - kTokenBase) < e.params.size()) return std::to_string(e.params[size_t(m - kTokenBase)]);
    if (rate && m >= kTokenBase && size_t(m - kTokenBase) < e.params.size() && e.params[size_t(m - kTokenBase)] >= 100)
        return std::to_string(e.params[size_t(m - kTokenBase)] - 100);  // (a factor: 130, 30% more)
    if (turn && e.turn >= 0) return std::to_string(e.turn);
    return kTokenUnknown;
}
}  // namespace

namespace {
bool Letter(char c) { return (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z'); }

// A modifier after a token, at `at`: |name(args). args run to the matching ')' (quotes, a backtick's character and nested
// parentheses or braces do not close it) or to the end of the text. `at` moves past it. False, and nothing moves, without one.
bool ModifierAt(const std::string& t, size_t& at, std::string& name, std::string& args) {
    size_t i = at + 1;
    while (i < t.size() && Letter(t[i])) ++i;
    if (at >= t.size() || t[at] != '|' || i == at + 1 || i >= t.size() || t[i] != '(') return false;
    name = t.substr(at + 1, i - at - 1);
    int depth = 0;
    bool quoted = false;
    size_t j = i + 1;
    for (; j < t.size(); ++j) {
        const char c = t[j];
        if (c == '`') { ++j; continue; }
        if (c == '"') quoted = !quoted;
        if (quoted) continue;
        if (c == '(' || c == '{') ++depth;
        if ((c == ')' || c == '}') && depth > 0) { --depth; continue; }
        if (c == ')') break;
    }
    args = t.substr(i + 1, std::min(j, t.size()) - i - 1);
    at = std::min(j + 1, t.size());

    return true;
}

// The form a plural modifier's value picks, among its "category=form" pairs (English: one for 1, zero for 0 and two for 2 when
// given, other else; other when the value is not a number). A quoted form loses its quotes; "" when no form fits.
std::string PluralForm(const std::string& args, const std::string& value) {
    // the pairs, split at the commas outside quotes, parentheses and braces
    std::map<std::string, std::string> forms;
    int depth = 0;
    bool quoted = false;
    size_t start = 0;
    for (size_t i = 0; i <= args.size(); ++i) {
        const char c = i < args.size() ? args[i] : ',';
        if (c == '`' && i + 1 < args.size()) { ++i; continue; }
        if (c == '"') quoted = !quoted;
        if (quoted || (c != ',' && c != '(' && c != ')' && c != '{' && c != '}')) continue;
        if (c == '(' || c == '{') { ++depth; continue; }
        if (c == ')' || c == '}') { depth = std::max(0, depth - 1); continue; }
        if (depth > 0 && i < args.size()) continue;
        const std::string pair = args.substr(start, i - start);
        start = i + 1;
        const size_t eq = pair.find('=');
        if (eq == std::string::npos) continue;
        auto trim = [](std::string x) {
            x.erase(0, x.find_first_not_of(' '));
            x.erase(x.find_last_not_of(' ') + 1);
            return x;
        };
        std::string form = trim(pair.substr(eq + 1));
        if (form.size() >= 2 && form.front() == '"' && form.back() == '"') form = form.substr(1, form.size() - 2);
        forms[trim(pair.substr(0, eq))] = form;
    }

    // the category of the value
    int n = -1, used = 0;
    const bool number = std::sscanf(value.c_str(), "%d%n", &n, &used) == 1 && size_t(used) == value.size();
    std::string category = "other";
    if (number && n == 1) category = "one";
    if (number && n == 0 && forms.count("zero")) category = "zero";
    if (number && n == 2 && forms.count("two")) category = "two";
    const auto it = forms.find(category);

    return it == forms.end() ? std::string() : it->second;
}
}  // namespace

std::string ResolveTokens(const std::string& text, const EffectParams* effects) {
    std::string out;
    size_t at = 0;
    while (at < text.size()) {
        const char c = text[at];

        // a backtick: the character after it as it is (the game's own text)
        if (c == '`') {
            if (at + 1 < text.size()) out += text[at + 1];
            at += 2;
            continue;
        }

        // (a rich text tag stays as it is: ffr_rich.h draws it once the tokens are filled)
        if (c != '{') {
            out += c;
            ++at;
            continue;
        }

        // {{token}} or {token}: its value, never the braces (an unclosed one runs to the end)
        const bool twice = text.compare(at, 2, "{{") == 0;
        const size_t start = at + (twice ? 2 : 1);
        const size_t close = text.find(twice ? "}}" : "}", start);
        const std::string token = text.substr(start, close == std::string::npos ? std::string::npos : close - start);
        at = close == std::string::npos ? text.size() : close + (twice ? 2 : 1);
        const std::string value = TokenValue(token, effects);

        // a modifier after it: |plural(...) shows the form the value picks (its own tokens resolved), another goes and the value stays
        std::string name, args;
        if (!ModifierAt(text, at, name, args)) out += value;
        else if (name == "plural") out += ResolveTokens(PluralForm(args, value), effects);
        else out += value;
    }

    return out;
}

namespace {
// The effects a description's tokens name: a skill's, or the passives of a piece of gear, one after the other
const EffectParams* Effects(const std::unordered_map<int, EffectParams>& table, int id) {
    auto it = table.find(id);
    return it == table.end() ? nullptr : &it->second;
}
}  // namespace

std::string ItemDesc(const Art& a, const GameState& state, int id) {
    // the item's effects: a consumable's skill, a piece of gear's passives
    const EffectParams* effects = nullptr;
    EffectParams gear;
    if (state.effects && id < 10000) {
        auto it = state.consumables.find(id);
        if (it != state.consumables.end()) effects = Effects(state.effects->skills, it->second.skill);
    } else if (state.effects && id < 13000) {
        auto it = state.equipment.find(id);
        if (it != state.equipment.end())
            for (int p : it->second.passives)
                if (const EffectParams* e = Effects(state.effects->passives, p)) gear.insert(gear.end(), e->begin(), e->end());
        effects = &gear;
    }

    std::string s;
    if (id < 10000) s = a.text("ST_ConsumablesDescription", "ConsumablesDescription" + std::to_string(id));
    else if (id < 13000) s = a.text("ST_EquipmentDescription", "EquipmentDescription" + std::to_string(id));
    else if (id < 14000) s = a.text("ST_VisionDescription", "VisionDescription" + std::to_string(id));
    else if (id < 30000) s = a.text("ST_ValuableDescription", "ValuableDescription" + std::to_string(id));
    else s = a.text("ST_ArtifactDescription", "ArtifactDescription" + std::to_string(id));

    return s == "None" ? "" : ResolveTokens(s, effects);
}

namespace {
int Category(int id) {
    if (id < 10000) return 0;
    if (id < 14000) return 1;
    if (id < 30000) return 2;
    return 3;
}
const GameState* g_icon_state = nullptr;  // the state ComposePage draws (equipment detail types)
// (a piece of gear by its detail type in `state`: the page's, g_icon_state, when none is given)
std::string ItemIcon(int id, const GameState* state = nullptr) {
    if (!state) state = g_icon_state;
    if (state && id >= 10000 && id < 13000) {
        auto it = state->equipment.find(id);
        if (it != state->equipment.end()) {
            static const char* kDetail[12] = {nullptr, "ICON_Item_Brade", "ICON_Item_Katana", "ICON_Item_Bow", "ICON_Item_Hummer", "ICON_Item_Book",
                                              "ICON_Item_Gun", "ICON_Item_Rod", "ICON_Item_Whip", "ICON_Item_HeavyArmor", "ICON_Item_LightArmor", "ICON_Item_Dress"};
            const int d = it->second.detail;
            if (d > 0 && d < 12) return Ui(std::string("Icon/Menu/") + kDetail[d]);
            if (it->second.type == 3) return Ui("Icon/Menu/ICON_Item_Ling");
        }
    }
    if (id < 10000) return Ui("Icon/Menu/ICON_Battle_Item");
    if (id < 11000) return Ui("Icon/Menu/ICON_Item_Brade");
    if (id < 12000) return Ui("Icon/Menu/ICON_Item_LightArmor");
    if (id < 13000) return Ui("Icon/Menu/ICON_Item_Ling");
    if (id < 14000) return Ui("Icon/Menu/ICON_Item_Crystal");
    if (id < 30000) return Ui("Icon/Menu/ICON_Item_Key");
    return Ui("Icon/Menu/ICON_Item_Kira");
}
// A vision's face (Icon/Vision_Face, named by the vision's id), as the game's vision menus show it
const Image* VisionFace(const Art& a, int id) { return id >= 13000 && id < 14000 ? a.image(Ui("Icon/Vision_Face/ICON_UnitFace_summon" + std::to_string(id))) : nullptr; }
// The vision as a round face in a gold ring (falls back to the crystal icon)
void VisionBadge(Canvas& c, const Art& a, int id, int x, int y, int d) {
    const float r = d * .5f;
    c.Disc(x + r, y + r, r, kGold);
    c.Disc(x + r, y + r, r - 2, C(0xFF101E28));
    if (const Image* f = VisionFace(a, id)) c.BlitFit(*f, x + 3, y + 3, d - 6, d - 6);
    else if (const Image* ic = a.image(Ui("Icon/Menu/ICON_Item_Crystal"))) c.Blit(*ic, x + 3, y + 3, d - 6, d - 6);
}
std::string UnitName(const Art& a, int id) {
    std::string s = a.text("ST_UnitName", "UnitName" + std::to_string(id));
    return s.empty() ? "Unit " + std::to_string(id) : s;
}

// Words of s that fit maxw at px, line by line (explicit newlines kept)
std::vector<std::string> Wrap(const Font& f, const std::string& s, float px, float maxw) {
    std::vector<std::string> out;
    size_t start = 0;
    while (start <= s.size()) {
        size_t nl = s.find('\n', start);
        const std::string para = s.substr(start, nl == std::string::npos ? std::string::npos : nl - start);
        std::string line, word;
        auto flush_word = [&] {
            if (word.empty()) return;
            const std::string tryl = line.empty() ? word : line + " " + word;
            if (!line.empty() && f.Measure(tryl, px) > maxw) out.push_back(line), line = word;
            else line = tryl;
            word.clear();
        };
        for (char ch : para) {
            if (ch == ' ') flush_word();
            else if (ch != '\r') word += ch;
        }
        flush_word();
        out.push_back(line);
        if (nl == std::string::npos) break;
        start = nl + 1;
    }
    return out;
}

// ---- The game's rich text (ffr_rich.h): a line is runs of one look each ----
using RichLine = std::vector<RichRun>;
constexpr float kSlant = 0.2f;  // the lean of an italic run (the game's fonts have no italic face)

const Font& RunFont(const Font& base, const Art& a, uint8_t style) { return (style & kRichBold) && a.bold ? *a.bold : base; }

float RichWidth(const Font& base, const Art& a, const RichLine& l, float px) {
    float w = 0;
    for (auto& r : l) w += RunFont(base, a, r.style).Measure(r.text, px);
    return w;
}

// The marked-up text s in lines that fit maxw at px (explicit newlines kept). A word may change its look part-way ("told</>,").
std::vector<RichLine> RichWrap(const Font& base, const Art& a, const std::string& s, float px, float maxw) {
    std::vector<RichLine> out;
    RichLine line, word;
    float line_w = 0;
    auto add = [](RichLine& l, const RichRun& r) {
        if (r.text.empty()) return;
        if (!l.empty() && l.back().style == r.style && l.back().argb == r.argb) l.back().text += r.text;
        else l.push_back(r);
    };
    auto flush_word = [&] {
        if (word.empty()) return;
        const float ww = RichWidth(base, a, word, px);
        const RichRun space{" ", line.empty() ? uint8_t(0) : line.back().style, line.empty() ? 0u : line.back().argb};
        const float sw = line.empty() ? 0 : RunFont(base, a, space.style).Measure(" ", px);
        if (!line.empty() && line_w + sw + ww > maxw) {
            out.push_back(std::move(line)), line.clear(), line_w = 0;
        } else if (!line.empty()) {
            add(line, space), line_w += sw;
        }
        for (auto& r : word) add(line, r);
        line_w += ww;
        word.clear();
    };
    for (const RichRun& r : ParseRich(s)) {
        RichRun piece{"", r.style, r.argb};
        for (char ch : r.text) {
            if (ch == ' ' || ch == '\n') {
                add(word, piece), piece.text.clear();
                flush_word();
                if (ch == '\n') out.push_back(std::move(line)), line.clear(), line_w = 0;
            } else if (ch != '\r') {
                piece.text += ch;
            }
        }
        add(word, piece);
    }
    flush_word();
    out.push_back(std::move(line));
    return out;
}

// A rich line with its baseline at y, each run in its look (ink unless the markup tints it)
void RichText(Canvas& c, const Font& base, const Art& a, const RichLine& l, float x, float y, float px, Rgba ink, Align al = Align::Left,
              Rgba shadow = {0, 0, 0, 0}) {
    float pen = x;
    if (al != Align::Left) {
        const float w = RichWidth(base, a, l, px);
        pen -= al == Align::Center ? w / 2 : w;
    }
    for (auto& r : l) {
        Rgba col = ink;
        if (r.argb) col = {uint8_t(r.argb >> 16), uint8_t(r.argb >> 8), uint8_t(r.argb), uint8_t((r.argb >> 24) * ink.a / 255)};
        const Font& f = RunFont(base, a, r.style);
        pen += c.Text(f, r.text, pen, y, px, col, Align::Left, 0, shadow, (r.style & kRichItalic) ? kSlant : 0.f);
    }
}
// The same line with " ..." after it (a text cut short)
RichLine WithEllipsis(RichLine l) {
    l.push_back({" ...", l.empty() ? uint8_t(0) : l.back().style, l.empty() ? 0u : l.back().argb});
    return l;
}

void GlowLine(Canvas& c, int x, int y, int w, Rgba col) {
    c.GradientH(x, y, w / 2, 2, C(0x005EC4E6), col);
    c.GradientH(x + w / 2, y, w - w / 2, 2, col, C(0x005EC4E6));
}

void Panel(Canvas& c, const Art& a, int x, int y, int w, int h, bool lit = false) {
    c.Fill(x, y, w, h, lit ? C(0xE02A5568) : kPanel);
    c.GradientV(x, y, w, h / 3, C(0x30FFFFFF), C(0x00FFFFFF));
    c.Frame(x, y, w, h, 2, lit ? kLine : kLineDim);
    (void)a;
}

void Header(Canvas& c, const GameState& s, const Art& a, const HeaderSpec& h) {
    c.GradientV(0, 0, kW, kHeaderH, C(0xF0101E28), C(0xA0101E28));
    if (const Image* star = a.image(Ui("Menu/T_HeaderStarIcon"))) c.Blit(*star, 34, 34, 44, 44);
    c.Text(*a.title, h.title, 92, 74, 54, kInk, Align::Left, float(h.title_w), kShadow);
    GlowLine(c, 0, kHeaderH - 2, kW, kLine);

    // the gil, left of the separator
    if (h.gil) {
        const std::string gil = Num(s.money);
        const float gw = a.bold->Measure(gil, 38);
        if (const Image* gi = a.image(Ui("Icon/Menu/ICON_Menu_GILL"))) c.Blit(*gi, int(950 - gw - 54), 34, 44, 44);
        c.Text(*a.bold, gil, 950, 72, 38, kInk, Align::Right, 0, kShadow);
        c.Text(*a.regular, "Gil", 958, 72, 24, kGold);
    }
    c.Fill(kHeaderSepX, 18, 2, 76, kLineDim);

    // the device block
    c.Text(*a.bold, h.device[0], kDeviceRight, 50, 32, kInk, Align::Right, kDeviceW, kShadow);
    c.Text(*a.regular, h.device[1], kDeviceRight, 86, 23, kInkDim, Align::Right, kDeviceW, kShadow);
}

}  // namespace

std::vector<std::string> DeviceLines(const GameState& s) {
    char buf[48];
    std::string device;
    if (s.clock_minute >= 0) {
        std::snprintf(buf, sizeof buf, "%02d:%02d", s.clock_minute / 60, s.clock_minute % 60);
        device = buf;
    }
    if (s.battery_pct >= 0) {
        if (!device.empty()) device += "   ";
        device += (s.charging ? "+" : "") + std::to_string(s.battery_pct) + "%";
    }
    const int minutes = int(s.play_time / 60);
    std::snprintf(buf, sizeof buf, "Playtime %d:%02d", minutes / 60, minutes % 60);

    return {device, buf};
}

HeaderSpec HeaderOf(const GameState& s, const View& v) {
    static const char* kTitles[kTabCount] = {"Map", "Party", "Loadout", "Quests", "Bestiary", "Logs"};
    HeaderSpec h;
    h.device = DeviceLines(s);
    if (v.tab == kTabBattle && s.in_battle) {  // (the battle's switch on the right of the title)
        h.title = s.result.showing ? "Victory" : "Battle";
        h.title_w = (s.result.showing ? kViewSwitchX : kViewSwitch3X) - 92 - 16;
    } else if (v.tab == kTabDialog) {
        h.title = DialogHeading(s).front();
    } else {
        h.title = v.tab == kTabMap && !s.map.name.empty() ? s.map.name : v.tab >= 0 && v.tab < kTabCount ? kTitles[v.tab] : "Battle";
        h.gil = true;
    }

    return h;
}

ExpLine ExpProgress(const UnitState& u, const std::vector<int>& table) {
    const std::string now = "EXP " + Num(u.xp);
    if (table.empty() || u.level < 1) return {now};
    if (size_t(u.level) >= table.size()) return {now + " · MAX", 1, 1};

    // between this level's threshold and the next (full once the EXP is past it, before the level is read again)
    const int floor = table[size_t(u.level) - 1], next = table[size_t(u.level)];
    const int span = std::max(1, next - floor);

    return {Num(std::max(0, next - u.xp)) + " EXP remaining", std::clamp(u.xp - floor, 0, span), span};
}

ExpLine SynchroProgress(const UnitState& u) {
    if (u.vision <= 0) return {"No vision equipped"};
    if (u.sync_points < 0) return {"Mastery unknown"};
    if (u.sync_rank < 0) return {Num(u.sync_points) + " MRP"};  // the mastery table is not read
    if (u.sync_next <= u.sync_floor) return {"Master", 1, 1};  // (the game's word for the highest rank)

    return {"MR " + std::to_string(u.sync_rank) + " · Next Rank: " + Num(u.sync_next - u.sync_points) + " MRP", u.sync_points - u.sync_floor, u.sync_next - u.sync_floor};
}

const UnitState* EquipMember(const GameState& s, const View& v) {
    const auto roster = Roster(s);
    const int n = std::min<int>(int(roster.size()), 8);  // (as many as there are chips)

    return n ? roster[size_t(std::clamp(v.eq_member, 0, n - 1))] : nullptr;
}

int VisionShown(const GameState& s, const View& v) {
    if (VisionOwned(s, v.vis_sel)) return v.vis_sel;
    const UnitState* u = EquipMember(s, v);
    if (u && VisionOwned(s, u->vision)) return u->vision;

    return s.visions.empty() ? -1 : s.visions.front().id;
}

MasterySpot MasteryOf(const GameState& s, int vision, int unit) {
    MasterySpot m;
    const OwnedVision* w = VisionOwned(s, vision);
    if (!w) return m;
    if (const auto p = w->points.find(unit); p != w->points.end()) m.points = p->second;
    if (!s.vision_table) return m;
    const auto info = s.vision_table->find(vision);
    if (info == s.vision_table->end() || info->second.mastery.empty()) return m;
    const LadderSpot at = LadderAt(info->second.mastery, m.points);
    m.rank = at.level, m.floor = at.floor, m.next = at.next;

    return m;
}

std::string MasteryLabel(const MasterySpot& m) { return m.rank < 0 ? "" : m.next < 0 ? "Master" : "MR " + std::to_string(m.rank); }

RewardBar RewardBarOf(const BattleResult::Unit& u, const std::vector<int>& curve) {
    const bool sits = Brackets(curve, u.level_before, u.exp_before) && Brackets(curve, u.level_after, u.exp_after);
    if (!sits || u.level_after < u.level_before) return {};
    const size_t l = size_t(u.level_after);
    if (l >= curve.size()) return {0, 1, 1, "MAX"};

    // the final level's bar: what was held of it before the battle (none after a level up), then what the battle brought
    const int floor = curve[l - 1], next = curve[l];
    const int before = u.level_before == u.level_after ? u.exp_before - floor : 0;

    return {before, u.exp_after - floor - before, next - floor, Num(next - u.exp_after) + " EXP remaining"};
}

ExpLine VisionRankBar(const GameState& s, const BattleResult::Vision& w) {
    for (const UnitState& u : s.units)
        if (u.id == w.unit && u.vision == w.id && u.sync_rank == w.rank_after) return SynchroProgress(u);

    return {};
}

std::string LevelUpGains(const LevelGains& g, int from, int to, const Art& a) {
    static const char* const kLabels[kGainStats] = {"HP", "MP", "ATK", "DEF", "MAG", "SPR", "AGI", "Skill Cost"};
    if (from < 1 || to <= from || size_t(to) > g.stats.size()) return {};

    // the stats: each column summed over the levels gained (-1: a column not read)
    std::string text;
    for (int k = 0; k < kGainStats; ++k) {
        int sum = 0;
        for (int level = from + 1; level <= to && sum >= 0; ++level) sum = g.stats[size_t(level) - 1][size_t(k)] < 0 ? -1 : sum + g.stats[size_t(level) - 1][size_t(k)];
        if (sum > 0) text += (text.empty() ? "" : " · ") + std::string(kLabels[k]) + " +" + Num(sum);
    }

    // the skills learnt: by name, those without one counted
    int unnamed = 0;
    for (int level = from + 1; level <= to && g.skills_ok && size_t(level) <= g.skills.size(); ++level)
        for (int id : g.skills[size_t(level) - 1]) {
            const std::string name = a.text("ST_SkillName", "SkillName" + std::to_string(id));
            if (name.empty()) ++unnamed;
            else text += (text.empty() ? "" : " · ") + name;
        }
    if (unnamed) text += (text.empty() ? "+" : " · +") + std::to_string(unnamed) + (unnamed == 1 ? " skill" : " skills");

    return text;
}

std::vector<ReportFoe> ReportFoes(const GameState& s) {
    std::vector<int> ids = s.result.enemies;
    if (!s.result.enemies_ok) {
        ids.clear();
        for (const BattleUnit& b : s.battle)
            if (b.enemy && !(b.id >= 10000 && b.id < 14000)) ids.push_back(b.id);  // (an enemy's Vision is not a monster)
    }

    // one row per id, in the order listed
    std::vector<ReportFoe> foes;
    for (int id : ids) {
        auto it = std::find_if(foes.begin(), foes.end(), [&](const ReportFoe& f) { return f.id == id; });
        if (it == foes.end()) it = foes.insert(foes.end(), ReportFoe{id});
        ++it->count;
    }

    // what is known of each: the Bestiary's, else the unit table's; NEW from the save's wins as the battle started
    for (ReportFoe& f : foes) {
        const BestiaryEntry* e = nullptr;
        for (const BestiaryEntry& b : s.bestiary) if (b.id == f.id) e = &b;
        const auto t = s.table_enemies.find(f.id);
        if (!e && t != s.table_enemies.end()) e = &t->second;
        if (e) f.face = e->face, f.boss = e->boss, f.exp = e->exp, f.gil = e->gil;
        const auto won = s.stats.wins_before.find(f.id);
        f.fresh = s.stats.records_ok && (won == s.stats.wins_before.end() || won->second <= 0);
    }

    return foes;
}

std::pair<int, int> BaseTotals(const std::vector<ReportFoe>& foes) {
    int exp = 0, gil = 0;
    for (const ReportFoe& f : foes) {
        exp = exp < 0 || f.exp < 0 ? -1 : exp + f.exp * f.count;
        gil = gil < 0 || f.gil < 0 ? -1 : gil + f.gil * f.count;
    }

    return {exp, gil};
}

RewardsGeom RewardsLayout(const BattleResult& r) {
    RewardsGeom g;
    g.party_y = kHeaderH + 16 + 100 + 16 + 52;  // (under the totals' tiles and the Party title)
    g.card_h = r.units.size() > 3 ? 100 : 108;
    g.visions_y = g.party_y + int(r.units.size()) * (g.card_h + 8) + 4 + 52;
    const int vision_rows = (int(std::min<size_t>(r.visions.size(), 6)) + 2) / 3;
    g.items_y = (r.visions.empty() ? g.visions_y - 52 : g.visions_y + vision_rows * 78 + 4) + 52;

    return g;
}

static constexpr uint16_t kAllElements = 0x1fe;

static uint16_t SeenElements(const GameState& s, int id) {
    if (!s.records_ok) return 0;
    const auto r = s.records.find(id);

    const bool scanned_now = std::any_of(s.enemies.begin(), s.enemies.end(), [&](const EnemyInfo& e) { return e.id == id && e.analyzed; });
    if (scanned_now) return kAllElements;  // (Libra in this battle: the save takes it only when the battle ends)

    return r == s.records.end() ? 0 : r->second.analyzed ? kAllElements : r->second.revealed & kAllElements;
}

std::string AffinityLine(const Affinities& a, const GameState& s, int id) {
    static const char* const kShort[6] = {"", "Weak", "Res", "Null", "Abs", "Refl"};  // kReactions, as the card has room for
    if (!a.ok || !s.records_ok) return "Affinities n/a";

    // the reactions the game can reveal: those that are not neutral (none: nothing to reveal)
    uint16_t reacts = 0;
    for (int e = 1; e < 9; ++e)
        if (a.of[e]) reacts |= uint16_t(1u << e);
    if (!reacts) return "No weakness";
    const uint16_t seen = SeenElements(s, id);
    if (!seen) return "Not analyzed";

    // one group per reaction (weaknesses first), its elements in the game's order; "?" while one of them is not revealed
    std::string text;
    for (int k = 1; k < 6; ++k) {
        std::string group;
        for (int e = 1; e < 9; ++e)
            if (seen >> e & 1 && a.of[e] == k) group += std::string(" ") + kElements[e];
        if (!group.empty()) text += (text.empty() ? "" : " · ") + std::string(kShort[k]) + group;
    }
    if (reacts & ~seen) text += text.empty() ? "Weak ?" : " · ?";

    return text;
}

std::vector<std::string> StatusPills(const std::vector<UnitStatus>& st, int room) {
    std::vector<std::string> out;
    const size_t fit = std::min(st.size(), size_t(kMaxStatusPills));
    const size_t shown = st.size() <= size_t(std::max(room, 0)) && st.size() == fit ? fit : std::min(fit, size_t(std::max(room - 1, 0)));
    for (size_t i = 0; i < shown; ++i)
        out.push_back(st[i].name);
    if (shown < st.size() && room > 0) out.push_back("+" + std::to_string(st.size() - shown));

    return out;
}

namespace {
// A status pill's colour by its kind: a bonus blue, an ailment purple, a debuff red, unknown grey
Rgba PillColor(int kind) {
    return kind == kStatusBonus ? C(0xD0285A78) : kind == kStatusBad ? C(0xD05A3070) : kind == kStatusDebuff ? C(0xD0782C30) : C(0xD0404A54);
}

// whether an AffinityLine reveals anything
bool Revealed(const std::string& affinities) { return affinities != "Not analyzed" && affinities != "Affinities n/a"; }
} // namespace

std::string MapHint(const MapState& m) {
    return !m.valid || (m.texture.empty() && !m.world) ? "No map for this place." : "";
}

std::vector<std::string> DialogHeading(const GameState& s) {
    return {s.map.name.empty() ? std::string("Dialog Log") : s.map.name};
}

std::string TabIcon(int tab) {
    static const std::string kIcons[kTabCount] = {Ui("Icon/MAP/ICON_MAP_L_Town"), Ui("Icon/Menu/ICON_Battle_Fight"),
                                                  Ui("Icon/Menu/ICON_Battle_Guard"), Ui("Icon/MAP/ICON_MAP_L_Check"),
                                                  Ui("Icon/MAP/ICON_MAP_L_Beast"), Ui("Icon/HUD/ICON_HUD_Talk")};  // Logs: the field's talk bubble
    return tab >= 0 && tab < kTabCount ? kIcons[tab] : "";
}

int TabIconSize(int tab) { return tab == kTabDialog ? 104 : 52; }

namespace {
// A tab's own pictogram in its icon's 52 px square, for a tab without a game icon or while its picture is missing
void TabGlyph(Canvas& c, int tab, int x, int y, float alpha) {
    const Rgba ink{kInk.r, kInk.g, kInk.b, uint8_t(255 * alpha)}, cut{0x10, 0x1E, 0x28, uint8_t(255 * alpha)};
    const float cx = x + 26.f;
    switch (tab) {
    case kTabMap:  // a pin
        c.Disc(cx, y + 18.f, 14, ink), c.Triangle(cx - 12, y + 25.f, cx + 12, y + 25.f, cx, y + 48.f, ink), c.Disc(cx, y + 18.f, 5, cut);
        break;
    case kTabParty:  // a figure
        c.Disc(cx, y + 15.f, 10, ink), c.Fill(x + 10, y + 30, 32, 18, ink);
        break;
    case kTabItems:  // a shield
        c.Fill(x + 8, y + 6, 36, 20, ink), c.Triangle(x + 8.f, y + 26.f, x + 44.f, y + 26.f, cx, y + 48.f, ink), c.Fill(x + 25, y + 11, 2, 28, cut);
        break;
    case kTabQuests:  // a page with lines
        c.Frame(x + 10, y + 4, 32, 44, 3, ink);
        for (int k = 0; k < 3; ++k) c.Fill(x + 16, y + 14 + 10 * k, 20, 3, ink);
        break;
    case kTabBestiary:  // a paw
        c.Disc(cx, y + 34.f, 11, ink), c.Disc(cx - 14, y + 20.f, 5, ink), c.Disc(cx, y + 14.f, 5, ink), c.Disc(cx + 14, y + 20.f, 5, ink);
        break;
    default:  // the log: a speech bubble with its lines
        c.Fill(x + 4, y + 8, 44, 28, ink), c.Triangle(x + 12.f, y + 35.f, x + 24.f, y + 35.f, x + 10.f, y + 46.f, ink);
        c.Fill(x + 10, y + 15, 32, 3, cut), c.Fill(x + 10, y + 25, 22, 3, cut);
    }
}

void TabBar(Canvas& c, const Art& a, int tab, bool map_ok) {
    c.GradientV(0, kTabBarY, kW, kH - kTabBarY, C(0xC0101E28), C(0xF8081118));
    GlowLine(c, 0, kTabBarY, kW, kLineDim);
    const char* names[kTabCount] = {"Map", "Party", "Loadout", "Quests", "Bestiary", "Logs"};
    for (int i = 0; i < kTabCount; ++i) {
        const int x = i * kW / kTabCount;
        const int tw = (i + 1) * kW / kTabCount - x;
        if (i == tab) {
            if (const Image* sel = a.image(Ui("Menu/T_CommonListSelect"))) c.Blit(*sel, x + 8, kTabBarY + 10, tw - 16, kH - kTabBarY - 20, 0.9f);
            else c.Fill(x + 8, kTabBarY + 10, tw - 16, kH - kTabBarY - 20, C(0x605EC4E6));
            GlowLine(c, x + 20, kH - 14, tw - 40, kLine);
        }
        const bool off = i == kTabMap && !map_ok;  // no map picture for this area: shown dimmed, its tap is off (the manifest's ffr.map_tab)
        const float alpha = i == tab ? 1.f : off ? 0.22f : 0.6f;
        // the picture in its square (the Logs bubble's, twice as large, fills the bar's height), else the pictogram; the name after it
        const std::string icon = TabIcon(i);
        const Image* ic = icon.empty() ? nullptr : a.image(icon);
        const int side = ic ? TabIconSize(i) : 52;
        const int ix = side > 52 ? x + 6 : x + 16, iy = side > 52 ? kTabBarY + 4 : kTabBarY + 26;
        if (ic) c.Blit(*ic, ix, iy, side, side, alpha);
        else TabGlyph(c, i, x + 16, kTabBarY + 26, alpha);
        const int name_x = ix + side;
        c.Text(*a.bold, names[i], name_x, kTabBarY + 70, 28, i == tab ? kInk : off ? kInkFaint : kInkDim, Align::Left, tw - (name_x - x) - 4, kShadow);
    }
}

void Bar(Canvas& c, int x, int y, int w, int h, int v, int mx, Rgba fill, Rgba back) {
    c.Fill(x, y, w, h, back);
    if (mx > 0 && v > 0) {
        const int fw = int(std::lround(w * std::min(1.0, double(v) / mx)));
        c.GradientV(x, y, fw, h, fill, Rgba{uint8_t(fill.r * 3 / 4), uint8_t(fill.g * 3 / 4), uint8_t(fill.b * 3 / 4), 255});
    }
    c.Frame(x, y, w, h, 1, C(0x60FFFFFF));
}

void Stat(Canvas& c, const Art& a, int x, int y, const char* label, int hp, int mx, Rgba fill, Rgba back, int w) {
    c.Text(*a.bold, label, x, y + 4, 26, kInkDim);
    std::string val = Num(hp);
    if (mx > 0) val += " / " + Num(mx);
    c.Text(*a.bold, val, x + w, y + 4, 30, kInk, Align::Right, 0, kShadow);
    Bar(c, x, y + 14, w, 10, hp, mx > 0 ? mx : hp, fill, back);
}

// ---- Party ----
void PartyList(Canvas& c, const GameState& s, const View& v, const Art& a) {
    auto roster = Roster(s);
    int y = kPartyCardY;
    const size_t first = size_t(v.party_page) * kPartyCards;
    for (size_t i = first; i < roster.size() && i < first + kPartyCards; ++i, y += kPartyCardH + kPartyCardGap) {
        const UnitState& u = *roster[i];
        const bool in_party = std::find(s.party.begin(), s.party.end(), u.id) != s.party.end();
        Panel(c, a, 30, y, kW - 60, kPartyCardH, in_party);
        if (const Image* art = a.image(Ui("Picture/Char/T_Chara_Button_" + std::to_string(u.id)))) {
            c.SetFadeH(330, 600);
            c.BlitFit(*art, 32, y + 2, 600, kPartyCardH - 4, 1.f, true);
            c.SetFadeH(0, 0);
        }
        if (in_party) {
            const int n = int(std::find(s.party.begin(), s.party.end(), u.id) - s.party.begin()) + 1;
            if (const Image* num = a.image(Ui("Icon/Menu/T_menu_party_num_0" + std::to_string(std::min(n, 4))))) c.Blit(*num, 44, y + 14, 52, 52);
        }
        c.Text(*a.bold, UnitName(a, u.id), 520, y + 62, 46, kInk, Align::Left, 300, kShadow);
        if (u.level > 0) {
            c.Text(*a.regular, "Lv", 860, y + 62, 26, kInkDim);
            c.Text(*a.bold, std::to_string(u.level), 940, y + 62, 40, kInk, Align::Right);
        }
        Stat(c, a, 520, y + 96, "HP", u.hp, u.max_hp, kHp, kHpBack, 330);
        Stat(c, a, 520, y + 146, "MP", u.mp, u.max_mp, kMp, kMpBack, 330);
        // Two progression rows over the lower part of the party art.
        c.Fill(44, y + 88, 444, 94, C(0xDC101E28));
        const ExpLine exp = ExpProgress(u, u.exp_curve);
        c.Text(*a.bold, exp.text, 56, y + 113, 23, kInk, Align::Left, 418);
        if (exp.span > 0) Bar(c, 56, y + 120, 418, 6, exp.fill, exp.span, kInk, kMpBack);
        else c.Frame(56, y + 120, 418, 6, 1, kLineDim);
        const ExpLine sync = SynchroProgress(u);
        c.Text(*a.bold, sync.text, 56, y + 154, 23, kGold, Align::Left, 418);
        if (sync.span > 0) Bar(c, 56, y + 163, 418, 8, sync.fill, sync.span, kGold, kMpBack);
        else c.Frame(56, y + 163, 418, 8, 1, kLineDim);
        // equipment: weapon, armor, and the vision equipped to this member (a face in a gold ring, its name in gold)
        const int ex = 900;
        int ey = y + 70;
        auto eq = [&](int id) {
            if (id <= 0) return;
            if (const Image* ic = a.image(ItemIcon(id))) c.Blit(*ic, ex, ey, 34, 34);
            c.Text(*a.regular, ItemName(a, id), ex + 44, ey + 26, 22, kInkDim, Align::Left, 230);
            ey += 40;
        };
        eq(u.weapon);
        eq(u.armor);
        if (u.vision > 0) {
            VisionBadge(c, a, u.vision, ex - 2, ey - 2, 38);
            c.Text(*a.bold, ItemName(a, u.vision), ex + 44, ey + 26, 22, kGold, Align::Left, 230);
        }
    }
    if (roster.empty()) c.Text(*a.regular, "No party data yet.", kW / 2, 500, 36, kInkDim, Align::Center);
    else if (roster.size() <= kPartyCards) {
        if (roster.size() < kPartyCards)
            c.Text(*a.regular, "Tap a member for details", kW / 2, kTabBarY - 18, 24, kInkFaint, Align::Center);
    } else {
        // Previous and Next: buttons as wide as a thumb is happy with, dim at either end
        const int by = kPartyPagerY + 7, bh = kTabBarY - 8 - by, baseline = by + bh / 2 + 10;
        for (int side = 0; side < 2; ++side) {
            const bool on = side ? first + kPartyCards < roster.size() : v.party_page > 0;
            const int bx = side ? kW - 30 - kPartyPagerW : 30;
            c.Fill(bx, by, kPartyPagerW, bh, on ? C(0xF0182C3A) : C(0x80142836));
            c.Frame(bx, by, kPartyPagerW, bh, 2, on ? kGold : kLineDim);
            const float ax = side ? bx + kPartyPagerW - 40.f : bx + 40.f, ay = by + bh / 2.f, d = side ? 12.f : -12.f;
            c.Triangle(ax - d / 2, ay - 13, ax - d / 2, ay + 13, ax + d, ay, on ? kGold : kLineDim);
            c.Text(*a.bold, side ? "Next" : "Previous", bx + kPartyPagerW / 2, baseline, 28, on ? kInk : kInkFaint, Align::Center);
        }
        const size_t pages = (roster.size() + kPartyCards - 1) / kPartyCards;
        const std::string pager = std::to_string(v.party_page + 1) + " / " + std::to_string(pages);
        c.Text(*a.regular, pager, kW / 2, baseline, 26, kInkDim, Align::Center);
    }
}

void PartyDetail(Canvas& c, const GameState& s, const Art& a, const UnitState& u) {
    if (const Image* p = a.image(Ui("Picture/Char/Long/T_Chara_Menu_long_" + std::to_string(u.id)))) {
        c.BlitFit(*p, 0, kHeaderH - 40, 520, kTabBarY - kHeaderH + 40, 1.f);
        c.GradientH(330, kHeaderH, 190, kTabBarY - kHeaderH, C(0x000A131B), C(0x000A131B));
    }
    const int x = 500, w = kW - x - 30;
    Panel(c, a, x, 132, w, 240);
    c.Text(*a.bold, UnitName(a, u.id), x + 28, 196, 54, kInk, Align::Left, w - 200, kShadow);
    if (u.level > 0) {
        c.Text(*a.regular, "Lv", x + w - 150, 196, 28, kInkDim);
        c.Text(*a.bold, std::to_string(u.level), x + w - 24, 196, 48, kInk, Align::Right);
    }
    Stat(c, a, x + 28, 248, "HP", u.hp, u.max_hp, kHp, kHpBack, w - 56);
    Stat(c, a, x + 28, 308, "MP", u.mp, u.max_mp, kMp, kMpBack, w - 56);
    c.Text(*a.regular, "EXP", x + 28, 356, 24, kInkDim);
    c.Text(*a.bold, Num(u.xp), x + w - 28, 356, 28, kInk, Align::Right);

    // Stats (shown when the live parameters are known)
    static const char* kStatNames[6] = {"Attack", "Defense", "Magic", "Spirit", "Divine", "Agility"};
    static const char* kStatIcons[6] = {"ICON_Status_attack", "ICON_Status_defense", "ICON_Status_magic", "ICON_Status_mental", "ICON_Status_divine", "ICON_Status_speed"};
    int y = 392;
    if (u.stats[0] >= 0) {
        Panel(c, a, x, y, w, 196);
        for (int i = 0; i < 6; ++i) {
            const int cx = x + 28 + (i % 2) * (w / 2), cy = y + 26 + (i / 2) * 56;
            if (const Image* ic = a.image(Ui(std::string("Icon/Menu/") + kStatIcons[i]))) c.Blit(*ic, cx, cy, 40, 40);
            c.Text(*a.regular, kStatNames[i], cx + 52, cy + 30, 26, kInkDim);
            c.Text(*a.bold, std::to_string(u.stats[i]), cx + w / 2 - 60, cy + 30, 32, kInk, Align::Right);
        }
        y += 212;
    }
    Panel(c, a, x, y, w, kTabBarY - 24 - y);
    c.Text(*a.title, "Equipment", x + 28, y + 52, 36, kGold);
    GlowLine(c, x + 20, y + 66, w - 40, kLineDim);
    int ey = y + 84;
    const int nacc = int(std::max<size_t>(1, u.accessories.size()));
    const int rh = std::clamp((kTabBarY - 30 - ey) / (3 + nacc), 44, 60);  // every row fits, the vision's too
    auto row = [&](const char* label, int id, bool vision = false) {
        if (ey + rh > kTabBarY - 30) return;
        const int mid = ey + rh / 2;
        c.Text(*a.regular, label, x + 28, mid + 8, 22, vision ? kGold : kInkFaint);
        if (id > 0) {
            if (vision) VisionBadge(c, a, id, x + 168, mid - 24, 48);
            else if (const Image* ic = a.image(ItemIcon(id))) c.Blit(*ic, x + 170, mid - 22, 44, 44);
            c.Text(*a.bold, ItemName(a, id), x + 226, mid + 12, 30, vision ? kGold : kInk, Align::Left, w - 250);
        } else {
            c.Text(*a.regular, "-", x + 226, mid + 12, 30, kInkFaint);
        }
        ey += rh;
    };
    row("Vision", u.vision, true);
    row("Weapon", u.weapon);
    row("Armor", u.armor);
    for (int i = 0; i < nacc; ++i) row("Accessory", i < int(u.accessories.size()) ? u.accessories[size_t(i)] : -1);
    (void)s;
    c.Text(*a.regular, "Tap anywhere to go back", 260, kTabBarY - 18, 22, kInkFaint, Align::Center);
}

// ---- Items ----
const char* kCatNames[kItemTabCount] = {"Items", "Equipment", "Key Items", "Artifacts", "Visions"};  // (by category)

void CategoryBar(Canvas& c, const View& v, const Art& a) {
    const std::string icons[kItemTabCount] = {Ui("Icon/Menu/ICON_Battle_Item"), Ui("Icon/Menu/ICON_Item_Brade"), Ui("Icon/Menu/ICON_Item_Key"), Ui("Icon/Menu/ICON_Item_Kira"), Ui("Icon/Menu/ICON_Item_Crystal")};
    const int tw = (kW - 60) / kItemTabCount;
    for (int i = 0; i < kItemTabCount; ++i) {
        const int x = 30 + i * tw, cat = kItemTabs[i];
        const bool on = cat == v.item_cat;
        Panel(c, a, x + 4, 128, tw - 8, 76, on);
        if (const Image* ic = a.image(icons[cat])) c.Blit(*ic, x + 14, 142, 48, 48, on ? 1.f : .55f);
        c.Text(*a.bold, kCatNames[cat], x + 70, 177, 26, on ? kInk : kInkDim, Align::Left, tw - 80);
    }
}

void RowBack(Canvas& c, const Art& a, int x, int y, int w, int h, bool sel, int r) {
    if (sel) {
        if (const Image* hl = a.image(Ui("Menu/T_CommonListSelect"))) c.Blit(*hl, x, y, w, h);
        else c.Fill(x, y, w, h, C(0x605EC4E6));
    } else {
        c.Fill(x, y, w, h, r % 2 ? C(0x60142632) : C(0x80142632));
    }
}

void ScrollBar(Canvas& c, int x, int top, int rows, int row_h, int first, int count) {
    if (count <= rows) return;
    const int track = rows * row_h;
    const int th = std::max(40, track * rows / count);
    const int ty = top + (track - th) * first / std::max(1, count - rows);
    c.Fill(x, top, 6, track, C(0x40FFFFFF));
    c.Fill(x, ty, 6, th, kLine);
}

void Description(Canvas& c, const Art& a, int x, int y, int w, int h, const std::string& text, const std::string& hint) {
    Panel(c, a, x, y, w, h);
    c.SetClip(x, y, w, h);  // nothing spills onto what is below
    if (!text.empty()) {
        const auto lines = RichWrap(*a.regular, a, text, 27, float(w - 44));
        const int max_lines = std::max(1, (h - 16) / 34);
        for (int i = 0; i < int(lines.size()) && i < max_lines; ++i) {
            const bool last = i == max_lines - 1 && int(lines.size()) > max_lines;
            RichText(c, *a.regular, a, last ? WithEllipsis(lines[size_t(i)]) : lines[size_t(i)], float(x + 22), float(y + 38 + 34 * i), 27, kInk);
        }
    } else {
        c.Text(*a.regular, hint, x + 22, y + h / 2 + 10, 26, kInkFaint, Align::Left, float(w - 44));
    }
    c.ResetClip();
}

const View::Fx* FxFor(const View& v, int unit, int slot) {
    for (auto& f : v.fx)
        if (f.unit == unit && f.slot == slot) return &f;
    return nullptr;
}

// Why the game does not take a change now (View::act), for the line above the cards or the choices
const char* ActWhy(int act, bool equip) {
    switch (act) {
    case View::kActBattle: return equip ? "Equipment can be changed after the battle" : "In a battle, use items from the battle page";
    case View::kActBusy: return equip ? "Wait for the scene to end to change equipment" : "Wait for the scene to end to use items";
    case View::kActNoHelper: return "The companion's game helper is not running";
    default: return "";
    }
}

// Key Items and Artifacts: the game's list, with descriptions
void ItemList(Canvas& c, const GameState& s, const View& v, const Art& a) {
    auto items = ItemsOf(s, v.item_cat);
    const int top = kItemListY;  // (the rows: the host's scroll region over the page, ItemRowPicture)
    if (items.empty()) c.Text(*a.regular, "Nothing here yet.", kW / 2, 480, 34, kInkDim, Align::Center);
    const int dy = top + kItemRows * kItemRowH + 6;
    Description(c, a, 30, dy, kW - 60, kTabBarY - dy - 14,
                v.item_sel >= 0 && v.item_sel < int(items.size()) ? ItemDesc(a, s, items[size_t(v.item_sel)].id) : "",
                "Tap an item to read its description. Swipe to scroll.");
}

ConsumableInfo InfoOf(const GameState& s, int id) {
    auto it = s.consumables.find(id);
    return it == s.consumables.end() ? ConsumableInfo{} : it->second;
}

// The tag a recovery item shows: what it restores, in the colour of that bar (gold: a revive), "Battle" when it is not for the map
void ItemTag(Canvas& c, const Art& a, const ConsumableInfo& ci, float right, int y) {
    std::string t;
    Rgba col = kInkFaint, back = C(0x40FFFFFF);
    if (!ci.field) t = "Battle";
    else if (ci.kind == ConsumableInfo::kHp) t = ci.party ? "Party HP" : "HP", col = kHp, back = C(0x5022362A);
    else if (ci.kind == ConsumableInfo::kMp) t = ci.party ? "Party MP" : "MP", col = kMp, back = C(0x501C2D3C);
    else if (ci.kind == ConsumableInfo::kRevive) t = "Revive", col = kGold, back = C(0x50302A18);
    else t = "Field";
    const float w = a.bold->Measure(t, 22) + 28;
    c.Fill(int(right - w), y - 22, int(w), 32, back);
    c.Frame(int(right - w), y - 22, int(w), 32, 1, col);
    c.Text(*a.bold, t, right - w / 2, y + 2, 22, col, Align::Center);
}

struct CardBox { int x, y, w, h; };
std::vector<CardBox> UseCards(size_t n) {
    std::vector<CardBox> out;
    if (!n) return out;
    const int gap = 14, w = std::min(420, int((kW - 60 - gap * int(n - 1)) / int(n)));
    const int total = w * int(n) + gap * int(n - 1), x0 = (kW - total) / 2;
    for (size_t i = 0; i < n; ++i) out.push_back({x0 + int(i) * (w + gap), kUseCardY, w, kUseCardH});
    return out;
}

// Items: the recovery items with what each restores; below, the party as cards to tap. An item, then a member: the game uses it.
void ItemsUse(Canvas& c, const GameState& s, const View& v, const Art& a) {
    auto items = ItemsOf(s, 0);
    const int top = kItemListY;
    const bool has_sel = v.item_sel >= 0 && v.item_sel < int(items.size());
    const ConsumableInfo sel = has_sel ? InfoOf(s, items[size_t(v.item_sel)].id) : ConsumableInfo{};
    // (the rows: the host's scroll region over the page, ItemRowPicture)
    if (items.empty()) c.Text(*a.regular, "No items yet.", kW / 2, 420, 34, kInkDim, Align::Center);
    // The item's description, or what to do (and why not now)
    const int dy = top + kUseRows * kItemRowH + 4, dh = kUseCardY - dy - 10;
    std::string hint = "Tap a recovery item, then tap who gets it.";
    if (has_sel && !sel.field) hint = "This item can only be used in a battle.";
    const std::string why = ActWhy(v.act, false);
    if (!why.empty() && (!has_sel || sel.field)) hint = why;
    const bool show_desc = has_sel && sel.field && v.act == View::kActNow;
    Description(c, a, 30, dy, kW - 60, dh, show_desc ? ItemDesc(a, s, items[size_t(v.item_sel)].id) : "", hint);
    // The party: each member's HP and MP, lit when the selected item can be used on them
    const auto members = UseTargets(s);
    const auto boxes = UseCards(members.size());
    const bool armed = has_sel && sel.field && v.act == View::kActNow;
    for (size_t i = 0; i < members.size(); ++i) {
        const UnitState& u = *members[i];
        const CardBox& b = boxes[i];
        const char* why_not = nullptr;
        const bool ok = armed && UseTargetOk(u, sel, &why_not);
        const View::Fx* fx = FxFor(v, u.id, -1);
        Panel(c, a, b.x, b.y, b.w, b.h, ok);
        if (ok) GlowLine(c, b.x + 10, b.y + b.h - 4, b.w - 20, kGold);
        if (fx) c.Frame(b.x, b.y, b.w, b.h, 3, fx->good ? kGold : kFoe);
        const bool ko = u.hp <= 0;
        const float dim = armed && !ok ? .45f : 1.f;
        const int face = std::min(88, b.w / 4);
        c.Disc(float(b.x + 18 + face / 2), float(b.y + 16 + face / 2), face / 2.f + 2, ko ? kFoe : (ok ? kGold : kLineDim));
        if (const Image* f = a.image(Ui("Icon/Unit_Face_Timeline/ICON_UnitFace_unit" + std::to_string(u.id)))) c.BlitFit(*f, b.x + 18, b.y + 16, face, face, dim);
        const int tx = b.x + 30 + face, tw = b.x + b.w - 16 - tx;
        c.Text(*a.bold, UnitName(a, u.id), float(tx), float(b.y + 52), 30, dim < 1 ? kInkDim : kInk, Align::Left, float(tw), kShadow);
        if (ko) c.Text(*a.bold, "KO", float(tx), float(b.y + 86), 24, kFoe);
        else if (u.level > 0) c.Text(*a.regular, "Lv " + std::to_string(u.level), float(tx), float(b.y + 86), 24, kInkDim);
        const int sw = b.w - 36;
        Stat(c, a, b.x + 18, b.y + 116, "HP", u.hp, u.max_hp, kHp, kHpBack, sw);
        Stat(c, a, b.x + 18, b.y + 162, "MP", u.mp, u.max_mp, kMp, kMpBack, sw);
        if (fx) {  // what the item did, over the card
            c.Fill(b.x + 3, b.y + 3, b.w - 6, 62, C(0xC0101E28));
            c.Text(*a.bold, fx->text, float(b.x + b.w / 2), float(b.y + 48), 40, fx->good ? (fx->text.find("MP") != std::string::npos ? kMp : kHp) : kFoeInk, Align::Center, float(b.w - 20), kShadow);
        } else if (v.busy_unit == u.id) {
            c.Fill(b.x + 3, b.y + 3, b.w - 6, 62, C(0xC0101E28));
            c.Text(*a.bold, "\xE2\x80\xA6", float(b.x + b.w / 2), float(b.y + 48), 40, kGold, Align::Center);
        } else if (armed) {
            const char* label = ok ? (sel.party ? "Tap: the whole party" : "Tap to use") : (why_not ? why_not : "");
            c.Text(*a.bold, label, float(b.x + b.w - 16), float(b.y + 86), 22, ok ? kGold : kInkFaint, Align::Right, float(b.w / 2));
        }
    }
}

const char* kSlotNames[4] = {"Weapon", "Armor", "Accessory", "Accessory"};

// The equipment's stat changes against what is worn: Attack, Defense, Magic, Spirit, Divine, Agility, HP, MP
void Lines(const GameState& s, int id, int out[8]) {
    for (int i = 0; i < 8; ++i) out[i] = 0;
    auto it = s.equipment.find(id);
    if (it == s.equipment.end()) return;
    const int* p = it->second.params;
    const int v[8] = {p[5] + p[12], p[6] + p[13], p[7] + p[14], p[8] + p[15], p[16], p[9], p[1], p[2]};
    for (int i = 0; i < 8; ++i) out[i] = v[i];
}
const char* kStatIconNames[6] = {"ICON_Status_attack", "ICON_Status_defense", "ICON_Status_magic", "ICON_Status_mental", "ICON_Status_divine", "ICON_Status_speed"};

// Up to max changes as the game's stat icons with + (green) / - (red) numbers; returns how many were drawn
int Deltas(Canvas& c, const GameState& s, const Art& a, int now_id, int new_id, int x, int y, int max) {
    int was[8], will[8], n = 0;
    Lines(s, now_id, was), Lines(s, new_id, will);
    for (int i = 0; i < 8 && n < max; ++i) {
        const int d = will[i] - was[i];
        if (!d) continue;
        const std::string t = (d > 0 ? "+" : "") + std::to_string(d);
        if (i < 6) {
            if (const Image* ic = a.image(Ui(std::string("Icon/Menu/") + kStatIconNames[i]))) c.Blit(*ic, x, y - 24, 30, 30);
            x += 32;
        } else {
            x += int(c.Text(*a.bold, i == 6 ? "HP" : "MP", float(x), float(y), 20, kInkDim)) + 4;
        }
        x += int(c.Text(*a.bold, t, float(x), float(y), 24, d > 0 ? kHp : kFoe)) + 18;
        ++n;
    }
    return n;
}

int SlotTypeOf(int slot) { return slot == 0 ? 1 : slot == 1 ? 2 : 3; }

// Equipment: a member (the chips), their slots and stats on the left, the pieces for the chosen slot on the right
// The slot's rows: Remove first on a worn accessory (-1), then the pieces the member can wear (the game's word once it answers)
std::vector<int> EquipRows(const GameState& s, const View& v, const UnitState& u) {
    std::vector<int> rows;
    if (SlotTypeOf(v.eq_slot) == 3 && SlotItem(u, v.eq_slot) > 0) rows.push_back(-1);
    for (int id : v.wearable_known ? v.wearable : EquipChoices(s, v)) rows.push_back(id);

    return rows;
}

void Equip(Canvas& c, const GameState& s, const View& v, const Art& a) {
    const auto roster = Roster(s);
    if (roster.empty()) { c.Text(*a.regular, "No party data yet.", kW / 2, 480, 34, kInkDim, Align::Center); return; }
    const int n = std::min<int>(int(roster.size()), 8);
    const int gap = 10, cw = std::min(300, (kW - 60 - gap * (n - 1)) / n);
    for (int i = 0; i < n; ++i) {
        const UnitState& u = *roster[size_t(i)];
        const int x = 30 + i * (cw + gap);
        const bool on = i == v.eq_member;
        Panel(c, a, x, kEqChipY, cw, kEqChipH, on);
        if (on) GlowLine(c, x + 10, kEqChipY + kEqChipH - 4, cw - 20, kGold);
        if (const Image* f = a.image(Ui("Icon/Unit_Face_Timeline/ICON_UnitFace_unit" + std::to_string(u.id)))) c.BlitFit(*f, x + 10, kEqChipY + 12, 60, 60, on ? 1.f : .6f);
        if (cw > 120) c.Text(*a.bold, UnitName(a, u.id), float(x + 78), float(kEqChipY + 54), 26, on ? kInk : kInkDim, Align::Left, float(cw - 86));
    }
    const int mi = std::clamp(v.eq_member, 0, n - 1);
    const UnitState& u = *roster[size_t(mi)];
    // The slots
    for (int sl = 0; sl < 4; ++sl) {
        const int y = kEqSlotY + sl * kEqSlotH;
        const bool on = sl == v.eq_slot;
        Panel(c, a, 30, y, kEqSlotW, kEqSlotH - 8, on);
        const int id = SlotItem(u, sl);
        c.Text(*a.regular, kSlotNames[sl], 48, float(y + 28), 20, on ? kGold : kInkFaint);
        if (id > 0) {
            if (const Image* ic = a.image(ItemIcon(id))) c.Blit(*ic, 46, y + 30, 44, 44);
            c.Text(*a.bold, ItemName(a, id), 102, float(y + 64), 30, kInk, Align::Left, kEqSlotW - 90, kShadow);
        } else {
            c.Text(*a.regular, "Empty", 102, float(y + 64), 28, kInkFaint);
        }
        if (const View::Fx* fx = FxFor(v, u.id, sl)) {
            c.Frame(30, y, kEqSlotW, kEqSlotH - 8, 3, fx->good ? kGold : kFoe);
            c.Text(*a.bold, fx->text, float(30 + kEqSlotW - 16), float(y + 28), 22, fx->good ? kGold : kFoeInk, Align::Right);
        } else if (v.busy_unit == u.id && v.busy_slot == sl) {
            c.Text(*a.bold, "\xE2\x80\xA6", float(30 + kEqSlotW - 20), float(y + 30), 30, kGold, Align::Right);
        }
    }
    // What the piece in the chosen slot does, in the game's words (EquipmentDescription: a passive such as more EXP shows only here)
    const int dy = kEqSlotY + 4 * kEqSlotH + 4, dh = 110;
    {
        Panel(c, a, 30, dy, kEqSlotW, dh);
        c.SetClip(30, dy, kEqSlotW, dh);
        const int worn = SlotItem(u, v.eq_slot);
        const std::string d = worn > 0 ? ItemDesc(a, s, worn) : "";
        if (!d.empty()) {
            const auto lines = RichWrap(*a.regular, a, d, 23, float(kEqSlotW - 40));
            for (int i = 0; i < int(lines.size()) && i < 3; ++i) {
                const bool last = i == 2 && lines.size() > 3;
                RichText(c, *a.regular, a, last ? WithEllipsis(lines[size_t(i)]) : lines[size_t(i)], 50, float(dy + 32 + 29 * i), 23, kInk);
            }
        } else {
            c.Text(*a.regular, worn > 0 ? "" : std::string("Nothing in the ") + kSlotNames[v.eq_slot] + " slot", 50, float(dy + dh / 2 + 9), 23, kInkFaint, Align::Left, float(kEqSlotW - 40));
        }
        c.ResetClip();
    }
    // The member's stats (as the Party page counts them)
    const int py = dy + dh + 8, ph = kTabBarY - 14 - py;
    Panel(c, a, 30, py, kEqSlotW, ph);
    if (u.stats[0] >= 0) {
        const int rows = 4, rh = (ph - 16) / rows;
        for (int i = 0; i < 8; ++i) {
            const int col = i / rows, row = i % rows;
            const int x = 48 + col * (kEqSlotW / 2), y = py + 8 + row * rh;
            const int k = col == 0 ? (row == 0 ? 6 : row == 1 ? 0 : row == 2 ? 2 : 4) : (row == 0 ? 7 : row == 1 ? 1 : row == 2 ? 3 : 5);
            if (k >= 6) {
                c.Text(*a.bold, k == 6 ? "HP" : "MP", float(x), float(y + rh / 2 + 9), 22, kInkDim);
                c.Text(*a.bold, Num(k == 6 ? u.max_hp : u.max_mp), float(x + kEqSlotW / 2 - 40), float(y + rh / 2 + 10), 28, kInk, Align::Right);
            } else {
                if (const Image* ic = a.image(Ui(std::string("Icon/Menu/") + kStatIconNames[k]))) c.Blit(*ic, x - 4, y + rh / 2 - 18, 34, 34);
                c.Text(*a.bold, std::to_string(u.stats[k]), float(x + kEqSlotW / 2 - 40), float(y + rh / 2 + 10), 28, kInk, Align::Right);
            }
        }
    }
    // The choices for the slot
    const int lx = kEqListX, lw = kW - 30 - lx;
    Panel(c, a, lx, kEqSlotY, lw, kTabBarY - 14 - kEqSlotY);
    c.Text(*a.title, kSlotNames[v.eq_slot], float(lx + 22), float(kEqSlotY + 48), 34, kGold);
    const std::string why = ActWhy(v.act, true);
    c.Text(*a.regular, !why.empty() ? why : v.wearable_known ? "Tap to equip" : "Asking the game\xE2\x80\xA6", float(lx + lw - 22), float(kEqSlotY + 46), 22,
           !why.empty() ? kGold : kInkFaint, Align::Right, float(lw - 200));
    GlowLine(c, lx + 16, kEqSlotY + 60, lw - 32, kLineDim);
    const auto rows = EquipRows(s, v, u);  // (the rows: the host's scroll region over the panel, ItemRowPicture)
    if (rows.empty()) c.Text(*a.regular, v.wearable_known ? "Nothing this member can wear here" : "", float(lx + lw / 2), float(kEqListY + 120), 26, kInkDim, Align::Center);
}

// ---- Visions ----
// The game's own words (and the player's language), the English ones while its texts are not read
std::string Word(const Art& a, const char* ns, const char* key, const char* english) {
    const std::string t = PlainText(a.text(ns, key));
    return t.empty() || t == "None" ? english : t;
}

std::string RoleName(const Art& a, int role) {  // eUnitRole
    static const char* const kRoles[7][2] = {{"", ""}, {"UI_UnitRoleAttacker", "Commando"}, {"UI_UnitRoleBreaker", "Breaker"}, {"UI_UnitRoleDefender", "Sentinel"},
                                             {"UI_UnitRoleHealer", "Medic"}, {"UI_UnitRoleEnhancer", "Synergist"}, {"UI_UnitRoleJammer", "Saboteur"}};
    return role >= 1 && role <= 6 ? Word(a, "ST_UI_Unit", kRoles[role][0], kRoles[role][1]) : "";
}

std::string ParamName(const Art& a, int type) {  // eUnitParameterType, those the visions raise
    switch (type) {
    case 1: return "HP";
    case 2: return "MP";
    case 5: return Word(a, "ST_UI_Unit", "UI_UnitParameterAttack", "Strength");
    case 6: return Word(a, "ST_UI_Unit", "UI_UnitParameterDefence", "Stamina");
    case 7: return Word(a, "ST_UI_Unit", "UI_UnitParameterIntelligence", "Magic");
    case 8: return Word(a, "ST_UI_Unit", "UI_UnitParameterMind", "Spirit");
    case 9: return Word(a, "ST_UI_Unit", "UI_UnitParameterAgility", "Speed");
    case 11: return "AP";
    case 16: return Word(a, "ST_UI_Unit", "UI_UnitParameterDivine", "Sanctity");
    default: return "";
    }
}

const VisionInfo* InfoOfVision(const GameState& s, int id) {
    if (!s.vision_table) return nullptr;
    const auto it = s.vision_table->find(id);
    return it == s.vision_table->end() ? nullptr : &it->second;
}

int AwakeningLevel(const GameState& s, int id) {
    const OwnedVision* w = VisionOwned(s, id);
    const VisionInfo* info = InfoOfVision(s, id);
    return w ? (info ? LadderAt(info->awakening, w->awakening).level : w->awakening) : 0;
}

const UnitState* WearerOf(const GameState& s, int vision) {
    for (const UnitState& u : s.units)
        if (u.vision == vision && u.join == 0) return &u;

    return nullptr;
}

// The Awakening Level as the game draws it: three stars, the levels reached lit
void Stars(Canvas& c, const Art& a, int level, int x, int y, int d, float alpha = 1.f) {
    const Image *on = a.image(Ui("Menu/ICON_Vision_Rank")), *off = a.image(Ui("Menu/ICON_Vision_RankBG"));
    for (int i = 0; i < 3; ++i) {
        const int sx = x + i * (d + 2);
        if (off) c.Blit(*off, sx, y, d, d, alpha);
        if (i < level && on) c.Blit(*on, sx, y, d, d, alpha);
        if (!on || !off) c.Disc(float(sx) + d * .5f, float(y) + d * .5f, d * .3f, i < level ? kGold : C(0x50FFFFFF));
    }
}

void MasteryBar(Canvas& c, const MasterySpot& m, int x, int y, int w, int h) {
    if (m.rank < 0) return;
    const bool top = m.next < 0;
    Bar(c, x, y, w, h, top ? 1 : m.points - m.floor, top ? 1 : std::max(1, m.next - m.floor), kGold, C(0xFF2A2210));
}

// The chips: All Visions, then the members (the Equipment's, whose choice it shares)
struct VisChips { int n = 0, w = 0; int x(int i) const { return 30 + kVisAllW + kVisChipGap + i * (w + kVisChipGap); } };
VisChips ChipsOf(const GameState& s) {
    VisChips g;
    g.n = std::min<int>(int(Roster(s).size()), 8);
    if (g.n) g.w = std::min(214, (kW - 60 - kVisAllW - kVisChipGap * g.n) / g.n);
    return g;
}

// The chosen vision: what it is, where the member stands with it, their stats with it on, and Equip or Remove
void VisionPanel(Canvas& c, const GameState& s, const View& v, const UnitState& u, int id, const Art& a) {
    const int x = kVisPanelX, w = kVisPanelW, y = kVisY, right = x + w - 18;
    Panel(c, a, x, y, w, kVisPanelH);
    VisionBadge(c, a, id, x + 14, y + 12, 88);
    const int tx = x + 116, tw = kVisButtonX - 12 - tx;
    c.Text(*a.title, ItemName(a, id), float(tx), float(y + 46), 34, kGold, Align::Left, float(tw), kShadow);
    const VisionInfo* info = InfoOfVision(s, id);
    std::string roles;
    if (info)
        for (int r : info->roles) roles += (roles.empty() ? "" : " · ") + RoleName(a, r);
    c.Text(*a.regular, roles, float(tx), float(y + 74), 22, kInkDim, Align::Left, float(tw));
    const bool worn = u.vision == id;
    const UnitState* other = worn ? nullptr : WearerOf(s, id);
    const bool now = v.act == View::kActNow;
    c.Text(*a.regular, worn ? "Equipped by " + UnitName(a, u.id) : other ? "Equipped by " + UnitName(a, other->id) + (now ? ", who gives it up" : "") : Word(a, "ST_UI_Unit", "UI_VisionEmpty", "Not equipped"),
           float(tx), float(y + 101), 20, worn || other ? kGold : kInkFaint, Align::Left, float(tw));

    // Equip, or Remove when it is on: what just happened or why not now, in the button's place
    const View::Fx* fx = FxFor(v, u.id, kVisionSlot);
    const bool busy = v.busy_unit == u.id && v.busy_slot == kVisionSlot;
    const int bx = kVisButtonX, by = kVisButtonY, bw = kVisButtonW, bh = kVisButtonH;
    c.Fill(bx, by, bw, bh, fx ? C(0xE0182C3A) : !now ? C(0x60142632) : worn ? C(0xE0182C3A) : kGold);
    c.Frame(bx, by, bw, bh, 2, fx ? (fx->good ? kGold : kFoe) : now ? kGold : kLineDim);
    const std::string label = fx ? fx->text : busy ? "\xE2\x80\xA6" : worn ? Word(a, "ST_UI_Word", "Unequip", "Remove") : "Equip";
    c.Text(*a.bold, label, float(bx + bw / 2), float(by + 45), 30, fx ? (fx->good ? kGold : kFoeInk) : !now ? kInkFaint : worn || busy ? kGold : kNavy, Align::Center, float(bw - 12));
    if (!now) c.Text(*a.regular, ActWhy(v.act, true), float(right + 4), float(y + 102), 18, kGold, Align::Right, 330);
    GlowLine(c, x + 12, y + 114, w - 24, kLineDim);

    // its Awakening Level (everyone's), and the member's Mastery Rank
    const int ly = y + 146;
    const std::string awake = Word(a, "ST_UI_EquipMenu", "VisionDetailTabLeft", "Awakening Level");
    const float aw = c.Text(*a.regular, awake, float(x + 18), float(ly), 22, kInkDim, Align::Left, 190);
    Stars(c, a, AwakeningLevel(s, id), x + 18 + int(aw) + 10, ly - 24, 30);
    const MasterySpot m = MasteryOf(s, id, u.id);
    const int mx = x + 344;
    const float mw = c.Text(*a.bold, MasteryLabel(m), float(mx), float(ly), 28, kGold);
    if (m.next >= 0) c.Text(*a.regular, "Next Rank: " + Num(m.next - m.points) + " MRP", float(right), float(ly), 22, kInkDim, Align::Right, float(right - mx) - mw - 12);
    MasteryBar(c, m, mx, ly + 10, right - mx, 8);

    // their stats with it on; green or red: the change from now
    const StatLine will = StatsWith(s, u, id);
    const int order[8] = {6, 0, 2, 4, 7, 1, 3, 5}, cw = (w - 36) / 4;
    for (int i = 0; i < 8; ++i) {
        const int k = order[i], sx = x + 18 + (i % 4) * cw, sy = y + 196 + (i / 4) * 40;
        const int was = k == 6 ? u.max_hp : k == 7 ? u.max_mp : u.stats[k], is = k == 6 ? will.max_hp : k == 7 ? will.max_mp : will.stats[k];
        if (k >= 6) c.Text(*a.bold, k == 6 ? "HP" : "MP", float(sx), float(sy), 22, kInkDim);
        else if (const Image* ic = a.image(Ui(std::string("Icon/Menu/") + kStatIconNames[k]))) c.Blit(*ic, sx - 2, sy - 25, 32, 32);
        if (!will.ok) { c.Text(*a.bold, "-", float(sx + 38), float(sy), 26, kInkFaint); continue; }
        const int d = was >= 0 ? is - was : 0;
        const float nw = c.Text(*a.bold, Num(is), float(sx + 38), float(sy), 26, d > 0 ? kHp : d < 0 ? kFoe : kInk);
        if (d) c.Text(*a.bold, (d > 0 ? "+" : "") + Num(d), float(sx + 38) + nw + 8, float(sy), 20, d > 0 ? kHp : kFoe);
    }
    // the two tabs, in the game's words (the abilities under them: the host's scroll region, VisionDoc)
    const std::string tabs[2] = {awake, Word(a, "ST_UI_EquipMenu", "VisionDetailTabRight", "Mastery Bonuses")};
    for (int i = 0; i < 2; ++i) {
        const int bx2 = kVisTabX + i * kVisTabW;
        const bool on = i == v.vis_tab;
        Panel(c, a, bx2 + 2, kVisTabY, kVisTabW - 4, kVisTabH, on);
        if (on) GlowLine(c, bx2 + 12, kVisTabY + kVisTabH - 4, kVisTabW - 24, kGold);
        c.Text(*a.bold, tabs[i], float(bx2 + kVisTabW / 2), float(kVisTabY + 41), 25, on ? kInk : kInkDim, Align::Center, float(kVisTabW - 24));
    }
}

void Visions(Canvas& c, const GameState& s, const View& v, const Art& a) {
    const auto roster = Roster(s);
    const VisChips g = ChipsOf(s);
    if (!g.n) { c.Text(*a.regular, "No party data yet.", kW / 2, 480, 34, kInkDim, Align::Center); return; }
    Panel(c, a, 30, kEqChipY, kVisAllW, kEqChipH, v.vis_all);
    if (v.vis_all) GlowLine(c, 40, kEqChipY + kEqChipH - 4, kVisAllW - 20, kGold);
    if (const Image* ic = a.image(Ui("Icon/Menu/ICON_Item_Crystal"))) c.Blit(*ic, 44, kEqChipY + 16, 52, 52, v.vis_all ? 1.f : .6f);
    c.Text(*a.bold, "All Visions", 106, float(kEqChipY + 53), 28, v.vis_all ? kInk : kInkDim, Align::Left, kVisAllW - 90);
    const UnitState* u = EquipMember(s, v);
    for (int i = 0; i < g.n; ++i) {
        const UnitState& m = *roster[size_t(i)];
        const bool on = !v.vis_all && &m == u;
        Panel(c, a, g.x(i), kEqChipY, g.w, kEqChipH, on);
        if (on) GlowLine(c, g.x(i) + 10, kEqChipY + kEqChipH - 4, g.w - 20, kGold);
        const bool named = g.w > 150;
        if (const Image* f = a.image(Ui("Icon/Unit_Face_Timeline/ICON_UnitFace_unit" + std::to_string(m.id)))) c.BlitFit(*f, named ? g.x(i) + 8 : g.x(i) + g.w / 2 - 31, kEqChipY + 11, 62, 62, on || v.vis_all ? 1.f : .6f);
        if (named) c.Text(*a.bold, UnitName(a, m.id), float(g.x(i) + 76), float(kEqChipY + 52), 24, on || v.vis_all ? kInk : kInkDim, Align::Left, float(g.w - 82));
    }
    const int id = VisionShown(s, v);
    if (id < 0) { c.Text(*a.regular, "No visions yet.", kW / 2, 600, 34, kInkDim, Align::Center); return; }
    if (!v.vis_all && u) VisionPanel(c, s, v, *u, id, a);  // (the rows, in both views: ItemRowPicture)
}

// The vision's abilities under a tab, laid out from the top of their picture; draws only when c is given. Returns the height.
int LayVisionDoc(Canvas* c, const GameState& s, int unit, int vision, int tab, const Art& a) {
    const int w = kVisDocW, left = 18, right = w - 22;
    const VisionInfo* info = InfoOfVision(s, vision);
    if (!info) return 1;
    int y = 0;
    const SkillEffects none;
    const SkillEffects& fx = s.effects ? *s.effects : none;

    auto heading = [&](const std::string& t) {
        y += 40;
        if (c) c->Text(*a.title, t, left, float(y), 28, kGold, Align::Left, float(w - 40), kShadow), GlowLine(*c, 12, y + 10, w - 24, kGold);
        y += 16;
    };
    // an ability: its name, its kind and cost, what it does in the game's words
    enum Kind { kSkill, kPassive, kCommand, kMastery };
    auto ability = [&](Kind kind, int id, bool lit, bool mastery) {
        static const char* const kNs[4] = {"Skill", "PassiveSkill", "CommandSkill", "MasterSkill"};
        static const char* const kTags[4] = {"Skill", "Passive", "Command", "Mastery Ability"};
        const std::string ns = kNs[kind], n = std::to_string(id);
        std::string name = PlainText(a.text("ST_" + ns + "Name", ns + "Name" + n)), desc = a.text("ST_" + ns + "Description", ns + "Description" + n);
        if (name.empty()) name = "#" + n;
        desc = desc == "None" ? "" : ResolveTokens(desc, kind == kSkill ? Effects(fx.skills, id) : kind == kPassive ? Effects(fx.passives, id) : nullptr);
        std::string tag = kTags[kind];
        if (kind == kSkill && s.skill_details)
            if (const auto d = s.skill_details->find(id); d != s.skill_details->end() && d->second.cost > 0) tag += " · " + std::to_string(d->second.cost) + " MP";
        if (mastery && s.abilities)  // (kept once unlocked, with any vision on, for this AP)
            if (const auto ap = s.abilities->cost.find(id); ap != s.abilities->cost.end() && ap->second > 0) tag += " · " + std::to_string(ap->second) + " AP";
        y += 34;
        if (c) {
            const float t = a.regular->Measure(tag, 19);
            c->Text(*a.regular, tag, float(right), float(y), 19, lit ? C(0xFF8CC4F5) : kInkFaint, Align::Right);
            c->Text(*a.bold, name, float(left + 8), float(y), 25, lit ? kInk : kInkFaint, Align::Left, float(right - left - 24) - t);
        }
        for (auto& l : RichWrap(*a.regular, a, desc, 21, float(right - left - 8))) {
            y += 27;
            if (c) RichText(*c, *a.regular, a, l, float(left + 8), float(y), 21, lit ? kInkDim : kInkFaint);
        }
        y += 6;
    };
    auto unlocks = [&](const VisionLevel& l, bool lit, bool mastery) {
        for (int id : l.skills) ability(kSkill, id, lit, mastery);
        for (int id : l.commands) ability(kCommand, id, lit, mastery);
        for (int id : l.passives) ability(kPassive, id, lit, mastery);
        for (int id : l.masters) ability(kMastery, id, lit, mastery);
        std::string sum;
        for (auto [type, v] : l.flats)
            if (const std::string p = ParamName(a, type); !p.empty()) sum += (sum.empty() ? "" : " · ") + p + (v < 0 ? " " : " +") + std::to_string(v);
        if (sum.empty()) return;
        y += 34;
        if (c) c->Text(*a.bold, sum, float(left + 8), float(y), 25, lit ? kHp : kInkFaint, Align::Left, float(right - left - 8));
        y += 6;
    };
    auto holds = [](const VisionLevel& l) { return !l.skills.empty() || !l.commands.empty() || !l.passives.empty() || !l.masters.empty() || !l.flats.empty(); };

    // the mastery's bonuses: the character's own, kept once reached
    if (tab == 1) {
        const MasterySpot m = MasteryOf(s, vision, unit);
        for (const VisionLevel& l : info->mastery) {
            if (l.level <= 0 || !holds(l)) continue;
            const bool lit = l.pts <= m.points;
            y += 34;
            if (c) {
                c->Fill(left, y - 24, right - left, 32, lit ? C(0x50302A18) : C(0x30FFFFFF));
                c->Text(*a.bold, "MR " + std::to_string(l.level), float(left + 8), float(y), 24, lit ? kGold : kInkFaint);
                c->Text(*a.regular, lit ? "Unlocked" : Num(l.pts - m.points) + " MRP to go", float(right - 8), float(y), 20, lit ? kGold : kInkFaint, Align::Right);
            }
            y += 6;
            unlocks(l, lit, true);
        }
        return y + 22;
    }

    if (info->resonance > 0) {
        heading(Word(a, "ST_UI_EquipMenu", "VisionDetailFinishBlow", "RESONANCE"));
        ability(kSkill, info->resonance, true, false);
        y += 4;
    }

    // the awakening's abilities, with the vision on (the levels to come only once the game's own Vision Details shows them)
    const OwnedVision* own = VisionOwned(s, vision);
    const int awake = own ? own->awakening : 0;
    bool more = false;
    for (const VisionLevel& l : info->awakening) {
        const bool lit = l.pts <= awake;
        if (!holds(l)) continue;
        if (!lit && !s.awakening_preview) { more = true; continue; }
        if (c) {
            Stars(*c, a, l.level, left + 6, y + 8, 26, lit ? 1.f : .5f);
            if (!lit) c->Text(*a.regular, "Locked", float(right), float(y + 30), 19, kInkFaint, Align::Right);
        }
        y += 34;
        unlocks(l, lit, false);
    }
    if (more) {
        y += 34;
        if (c) c->Text(*a.regular, "A higher Awakening Level unlocks more", float(left + 8), float(y), 21, kInkFaint, Align::Left, float(right - left));
        y += 6;
    }

    return y + 22;
}

void Items(Canvas& c, const GameState& s, const View& v, const Art& a) {
    CategoryBar(c, v, a);
    if (v.item_cat == kVisionsCat) return Visions(c, s, v, a);
    if (v.item_cat == 0) ItemsUse(c, s, v, a);
    else if (v.item_cat == 1) Equip(c, s, v, a);
    else ItemList(c, s, v, a);
}

// ---- Quests ----
// The quest's state as the journal marks it: the tracked one in gold, a completed one dim
void QuestMark(Canvas& c, const Art& a, int cx, int cy, int r, bool main, bool tracked, bool done) {
    const Rgba ring = done ? kInkFaint : main ? kGold : C(0xFF5AA8F0);
    c.Disc(float(cx), float(cy), float(r), tracked ? ring : C(0xA0101E28));
    c.Disc(float(cx), float(cy), float(r - 3), C(0xF0182C3A));
    if (const Image* ic = a.image(Ui("Icon/MAP/ICON_MAP_L_Check"))) c.Blit(*ic, cx - r + 4, cy - r + 4, 2 * r - 8, 2 * r - 8, done ? .4f : 1.f);
}

void Quests(Canvas& c, const GameState& s, const View& v, const Art& a) {
    // Main, Side: the journal's tabs
    const int tw = (kW - 60) / 2;
    for (int i = 0; i < 2; ++i) {
        const int x = 30 + i * tw;
        const bool on = i == v.quest_cat;
        Panel(c, a, x + 4, kQuestCatY, tw - 8, 76, on);
        if (on) GlowLine(c, x + 20, kQuestCatY + 72, tw - 40, i == 0 ? kGold : C(0xFF5AA8F0));
        QuestMark(c, a, x + 50, kQuestCatY + 38, 26, i == 0, true, false);
        const auto list = QuestsOf(s, i);
        int open = 0;
        for (auto* q : list) open += q->prog != 3;
        c.Text(*a.bold, i == 0 ? "Main" : "Side", float(x + 92), float(kQuestCatY + 50), 32, on ? kInk : kInkDim);
        c.Text(*a.regular, std::to_string(open) + " in progress", float(x + tw - 30), float(kQuestCatY + 48), 24, on ? kInkDim : kInkFaint, Align::Right);
    }
    const auto list = QuestsOf(s, v.quest_cat);
    const int lx = 30, lw = kQuestListW;
    for (int r = 0; r < kQuestRows; ++r) {
        const int idx = v.quest_scroll + r;
        if (idx >= int(list.size())) break;
        const Quest& q = *list[size_t(idx)];
        const int y = kQuestListY + r * kQuestRowH;
        RowBack(c, a, lx, y, lw, kQuestRowH - 6, idx == v.quest_sel, r);
        const bool done = q.prog == 3;
        QuestMark(c, a, lx + 38, y + 41, 24, q.cat == 1, q.tracked, done);
        c.Text(*a.bold, q.name.empty() ? "Quest " + std::to_string(q.id) : q.name, float(lx + 76), float(y + 38), 27, done ? kInkDim : kInk, Align::Left, float(lw - 92), kShadow);
        std::string sub = done ? "Complete" : q.tracked ? "Tracked" : !q.place.empty() ? q.place : q.subtitle;
        c.Text(*a.regular, sub, float(lx + 76), float(y + 70), 22, done ? kInkFaint : q.tracked ? kGold : kInkDim, Align::Left, float(lw - 92));
    }
    if (list.empty()) c.Text(*a.regular, v.quest_cat == 0 ? "No story quests yet." : "No side quests yet.", float(lx + lw / 2), 440, 30, kInkDim, Align::Center);
    ScrollBar(c, lx + lw + 4, kQuestListY, kQuestRows, kQuestRowH, v.quest_scroll, int(list.size()));
    // The quest: its name, where, and its story so far (the newest first), with Track at the foot
    const int dx = lx + lw + 20, dw = kW - 30 - dx, dy = kQuestListY, dh = kTabBarY - 14 - dy;
    Panel(c, a, dx, dy, dw, dh);
    if (v.quest_sel < 0 || v.quest_sel >= int(list.size())) {
        c.Text(*a.regular, "Tap a quest to read it and track it.", float(dx + dw / 2), float(dy + dh / 2), 26, kInkFaint, Align::Center, float(dw - 40));
        return;
    }
    const Quest& q = *list[size_t(v.quest_sel)];  // (its name, place and story: QuestDoc, scrolled by the host over the panel)
    const bool track_row = q.prog != 3;
    if (!track_row) return;
    // Track, as the journal's own action: the game's rule says whether this quest can be tracked
    const int bx = dx + 20, bw = dw - 40, by = kQuestTrackY;
    const View::Fx* fx = FxFor(v, -2, q.id);
    if (!q.can_track) {
        c.Text(*a.regular, q.cat == 1 ? "The story quest is always followed" : "This quest can't be tracked", float(dx + dw / 2), float(by + 46), 24, kInkFaint, Align::Center);
    } else if (q.tracked) {
        c.Fill(bx, by, bw, kQuestTrackH, C(0xE0182C3A));
        c.Frame(bx, by, bw, kQuestTrackH, 2, kGold);
        QuestMark(c, a, bx + 44, by + kQuestTrackH / 2, 24, q.cat == 1, true, false);
        c.Text(*a.bold, "Tracked", float(bx + 84), float(by + 50), 30, kGold);
        c.Text(*a.regular, "Tap to stop tracking", float(bx + bw - 24), float(by + 48), 22, kInkDim, Align::Right);
    } else {
        c.Fill(bx, by, bw, kQuestTrackH, C(0xFF8A6A1E));
        c.Fill(bx + 3, by + 3, bw - 6, kQuestTrackH - 6, kGold);
        c.Text(*a.bold, "Track this quest", float(bx + bw / 2), float(by + 50), 30, kNavy, Align::Center);
    }
    if (fx) c.Text(*a.bold, fx->text, float(bx + bw / 2), float(by - 14), 22, fx->good ? kGold : kFoeInk, Align::Center);
    else if (v.busy_unit == -2) c.Text(*a.bold, "\xE2\x80\xA6", float(bx + bw / 2), float(by - 14), 26, kGold, Align::Center);
    else if (v.quest_act != View::kActNow && q.can_track) c.Text(*a.regular, v.quest_act == View::kActNoHelper ? "The companion's game helper is not running" : "Close the game's menu to change the tracked quest",
                                                       float(bx + bw / 2), float(by - 14), 22, kGold, Align::Center);
}

// The quest's detail, laid out from the top of its picture; draws only when c is given. Returns the text's height.
int LayQuestDoc(Canvas* c, const Quest& q, const Art& a) {
    const int w = kQuestDocW;
    int y = 44;
    const std::string name = q.name.empty() ? "Quest " + std::to_string(q.id) : PlainText(q.name);
    for (const auto& line : Wrap(*a.title, name, 34, float(w - 48))) {
        if (c) c->Text(*a.title, line, 24, float(y), 34, q.cat == 1 ? kGold : C(0xFF8CC4F5), Align::Left, float(w - 48), kShadow);
        y += 42;
        if (y > 132) break;
    }
    if (!q.subtitle.empty()) {
        if (c) c->Text(*a.bold, PlainText(q.subtitle), 24, float(y + 4), 26, kInk, Align::Left, float(w - 48));
        y += 38;
    }
    if (!q.place.empty()) {
        if (c) {
            if (const Image* ic = a.image(Ui("Icon/MAP/ICON_MAP_L_Town"))) c->Blit(*ic, 22, y - 18, 30, 30);
            c->Text(*a.regular, PlainText(q.place), 60, float(y + 4), 24, kInkDim, Align::Left, float(w - 84));
        }
        y += 36;
    }
    if (c) GlowLine(*c, 16, y, w - 32, kLineDim);
    y += 16;
    // The story so far (one entry once the journal is folded: ffr::StoryEntries), the newest first
    std::vector<std::string> paras(q.log.rbegin(), q.log.rend());
    if (paras.empty() && !q.desc.empty()) paras.push_back(q.desc);
    for (auto& para : paras) para = ResolveTokens(para, nullptr);  // (the tokens first, the tags then: RichWrap)
    for (size_t i = 0; i < paras.size(); ++i) {
        bool head = true;
        for (auto& l : RichWrap(*a.regular, a, paras[i], 25, float(w - 48))) {
            y += (head && i > 0 ? 14 : 0) + 32;
            if (c) RichText(*c, *a.regular, a, l, 24, float(y), 25, i == 0 ? kInk : kInkDim);
            head = false;
        }
    }
    return y + 20;
}


// ---- Map ----
// The live map is the manifest's map widget, drawn over this frame: the page only gives it a frame and a hint.
void Map(Canvas& c, const GameState& s, const Art& a) {
    c.Frame(kMapX - 4, kMapY - 4, kMapW + 8, kMapH + 8, 2, kLineDim);
    c.Text(*a.regular, MapHint(s.map), kW / 2, kMapY + kMapH / 2, 36, kInkDim, Align::Center);
    if (!s.map.valid) return;

    // the header is above the host's map widget (the monsters met here: the left drawer)
    if (s.map.danger >= 0) c.Text(*a.regular, "Danger " + std::to_string(s.map.danger), 92, 102, 22, kInkDim, Align::Left, kW - 122);
}

} // namespace

// ---- The map's drawers ----
std::vector<const BestiaryEntry*> DrawerMonsters(const GameState& s, int map_id) {
    std::vector<const BestiaryEntry*> out;
    for (const BestiaryEntry& e : s.bestiary)
        if (e.locations.count(map_id)) out.push_back(&e);

    return out;
}

std::vector<LootRow> DrawerLoot(const GameState& s, int map_id) {
    std::vector<LootRow> rows;
    for (const BestiaryEntry* e : DrawerMonsters(s, map_id)) {
        if (!Scanned(s, e->id)) continue;  // (a monster's items show once it is scanned, as in the game's Libra)
        for (int k = 0; k < 2; ++k) {
            const int item = e->drops.item[k];
            if (item <= 0) continue;
            auto it = std::find_if(rows.begin(), rows.end(), [&](const LootRow& r) { return r.item == item; });
            if (it == rows.end()) it = rows.insert(rows.end(), LootRow{item});
            it->from.push_back({e->id, k == 1, e->drops.rate[k]});
        }
    }

    return rows;
}

namespace {
const char* LootRarity(int slot) { return slot == 1 ? "Rare" : "Normal"; }

std::string LootDetail(int slot, int rate, const char* unknown_rate) {
    const std::string value = rate >= 0 ? "rate " + std::to_string(rate) : unknown_rate;
    return std::string(LootRarity(slot)) + " · " + value;
}

void LootItem(Canvas& c, const Art& a, const GameState& s, int item, int x, int y, int w) {
    if (const Image* ic = a.image(ItemIcon(item, &s))) c.Blit(*ic, x, y, 48, 48);
    c.Text(*a.bold, ItemName(a, item), x + 60, y + 22, 26, kInk, Align::Left, w - 60);
}
} // namespace

std::string LootLine(const LootDrop& d, const Art& a) {
    return UnitName(a, d.monster) + " · " + LootDetail(int(d.rare), d.rate, "rate ?");
}

namespace {
const Image* TimelineFace(const Art& a, const BattleUnit& b);  // (the turn order's, below)

// A drawer's panel: its frame, title and count (its rows are pictures of their own over it, in the host's scroll region)
Canvas DrawerPanel(const Art& a, const std::string& title, int n) {
    Canvas c(kDrawerW, kDrawerH);
    c.Fill(0, 0, kDrawerW, kDrawerH, C(0xF00E1A23));
    c.GradientV(0, 0, kDrawerW, kDrawerHeadH, C(0xFF1B2C38), C(0xFF0E1A23));
    c.Frame(0, 0, kDrawerW, kDrawerH, 2, kLine);
    c.Text(*a.title, title, 20, 38, 30, kGold, Align::Left, kDrawerW - 120);
    c.Text(*a.regular, std::to_string(n), kDrawerW - 20, 38, 24, kInkDim, Align::Right);
    GlowLine(c, 10, kDrawerHeadH - 4, kDrawerW - 20, kLineDim);
    return c;
}
} // namespace

Canvas MonsterDrawer(const GameState& s, int map_id, const Art& a) { return DrawerPanel(a, kDrawerMonstersTitle, int(DrawerMonsters(s, map_id).size())); }

Canvas LootDrawer(const GameState& s, int map_id, const Art& a) { return DrawerPanel(a, "Their loot", int(DrawerLoot(s, map_id).size())); }

Canvas MonsterDrawerRow(const BestiaryEntry& e, const GameState& s, const Art& a) {
    Canvas c(kDrawerRowW, kDrawerRowH);

    // its face, name, level, boss and wins, the weaknesses revealed
    BattleUnit face;
    face.enemy = true, face.id = e.id, face.face = e.face;
    c.Fill(6, 6, 72, 72, kFoeBack);
    if (const Image* f = TimelineFace(a, face)) c.BlitFit(*f, 6, 6, 72, 72);
    c.Text(*a.bold, UnitName(a, e.id), 92, 32, 26, kInk, Align::Left, kDrawerW - 110);
    std::string about = e.level > 0 ? "Lv " + std::to_string(e.level) : "";
    if (e.boss) about += (about.empty() ? "" : " · ") + std::string("Boss");
    if (e.defeats > 0) about += (about.empty() ? "" : " · ") + std::string("Won x") + std::to_string(e.defeats);
    c.Text(*a.regular, about, 92, 58, 20, kInkDim, Align::Left, kDrawerW - 110);
    c.Text(*a.regular, AffinityLine(e.aff, s, e.id), 92, 82, 18, kGold, Align::Left, kDrawerW - 110);
    GlowLine(c, 8, kDrawerRowH - 2, kDrawerW - 20, kLineDim);

    return c;
}

Canvas LootDrawerRow(const LootRow& r, const GameState& s, const Art& a) {
    Canvas c(kDrawerRowW, kDrawerRowH);

    // its icon and name, then who drops it (two at most)
    LootItem(c, a, s, r.item, 10, 10, kDrawerW - 30);
    for (size_t k = 0; k < r.from.size() && k < 2; ++k) {
        const std::string more = k == 1 && r.from.size() > 2 ? "  +" + std::to_string(r.from.size() - 2) : "";
        c.Text(*a.regular, LootLine(r.from[k], a) + more, 70, 58 + 24 * int(k), 19, r.from[k].rare ? kGold : kInkDim, Align::Left, kDrawerW - 90);
    }
    GlowLine(c, 8, kDrawerRowH - 2, kDrawerW - 20, kLineDim);

    return c;
}

// The Logs' Latest (with the lines after the window, when some are): the host shows it only while the log is scrolled up
Canvas LatestButton(int newer, const Font& f) {
    Canvas c(kDialogLatestW, kDialogLatestH - 12);
    const std::string label = newer > 0 ? "Latest  (" + std::to_string(newer) + " newer)" : "Latest";
    c.Fill(0, 0, c.w(), c.h(), C(0xF0182C3A));
    c.Frame(0, 0, c.w(), c.h(), 2, kGold);
    c.Triangle(38.f, 33.f, 66.f, 33.f, 52.f, 55.f, kGold);
    c.Text(f, label, c.w() / 2 + 16, 54, 30, kInk, Align::Center);
    return c;
}

Canvas MapToggle(const Image* icon, const char* name, bool on, const Font& f) {
    Canvas c(kToggleSide, kToggleSide);
    c.Fill(0, 0, kToggleSide, kToggleSide, on ? C(0xE02A5568) : C(0xC0142836));
    c.Frame(0, 0, kToggleSide, kToggleSide, on ? 3 : 2, on ? kGold : kLineDim);
    if (icon) c.Blit(*icon, 20, 6, 48, 48, on ? 1.f : .55f);
    c.Text(f, name, kToggleSide / 2, 76, 17, on ? kInk : kInkDim, Align::Center, kToggleSide - 8);

    return c;
}

Canvas SpoilerPanel(unsigned on, const Art& a) {
    Canvas c(kSpoilW, kSpoilH);
    c.Fill(0, 0, kSpoilW, kSpoilH, C(0xFF0E1A23));
    c.Frame(0, 0, kSpoilW, kSpoilH, 2, kLine);
    if (!a.bold || !a.regular) return c;
    c.Text(*a.bold, "Spoilers", 24, 44, 30, kGold, Align::Left, kSpoilW - 48);
    c.Text(*a.regular, "Off: only what the game has shown you", 24, 74, 19, kInkDim, Align::Left, kSpoilW - 48);
    for (int i = 0; i < kSpoilRows; ++i) {
        const SpoilerRow& r = kSpoilerRows[i];
        const int y = kSpoilHeadH + i * kSpoilRowH;
        const bool lit = (on & r.bit) != 0;
        c.Fill(16, y, kSpoilW - 32, 1, kLineDim);
        c.Text(*a.bold, r.name, 24, y + 42, 26, lit ? kInk : kInkDim, Align::Left, kSpoilW - 184);
        c.Text(*a.regular, r.what, 24, y + 74, 19, kInkDim, Align::Left, kSpoilW - 184);
        // its switch: a track with a knob, gold and to the right when on
        const float sw = 112, sh = 56, sx = kSpoilW - 24 - sw, sy = y + (kSpoilRowH - sh) / 2, rr = sh / 2;
        const Rgba track = lit ? kGold : C(0xFF2A3A46);
        c.Disc(sx + rr, sy + rr, rr, track), c.Disc(sx + sw - rr, sy + rr, rr, track);
        c.Fill(int(sx + rr), int(sy), int(sw - 2 * rr), int(sh), track);
        c.Disc(lit ? sx + sw - rr : sx + rr, sy + rr, rr - 5, lit ? kNavy : kInkDim);
    }
    return c;
}

Canvas DrawerHandle(const Image* icon, bool left, bool open) {
    Canvas c(kHandleW, kHandleH);
    c.Fill(0, 0, kHandleW, kHandleH, C(0xF00E1A23));
    c.Frame(0, 0, kHandleW, kHandleH, 2, open ? kGold : kLine);
    if (icon) c.BlitFit(*icon, (kHandleW - 52) / 2, 14, 52, 52);
    else TabGlyph(c, left ? kTabBestiary : kTabItems, (kHandleW - 52) / 2, 14, 1.f);

    // the arrow: out of the map's edge to open, back to it to close
    const bool right = left != open;
    const float cx = kHandleW / 2.f, cy = kHandleH - 32.f;
    if (right) c.Triangle(cx - 9, cy - 14, cx - 9, cy + 14, cx + 11, cy, open ? kGold : kInk);
    else c.Triangle(cx + 9, cy - 14, cx + 9, cy + 14, cx - 11, cy, open ? kGold : kInk);

    return c;
}

namespace {

// ---- Battle ----
// The top half is the battlefield as the game lays it out (enemies left, the party right); the bottom half is the game's
// command window, always in the same place: lit on the player's turn, dimmed while the battle plays out. One layout serves
// drawing and taps (BattleHit).
constexpr int kFieldY = kHeaderH + 10, kWinY = 600, kWinB = kH - 108;  // the whole screen below the header
struct Geom {
    struct Card { int x, y, w, h, unit; bool foe; };
    std::vector<Card> cards;
    int colw = 0, xr = 0;
    int lx = 0, ly = 0, lw = 0;           // the list area
    int row_h = 54, rows = 0, cols = 1, colw_list = 0, first = 0;
    int bx = 0, by = 0, bw = 0, bh = 0;   // Back
    struct Slot { int x, y, w, h; };
    std::vector<Slot> finish;             // the resonance wheel's choices (menu.finish order)
};

// An equipped Vision belongs to an ally.
bool IsVision(const GameState& s, const BattleUnit& b) {
    if (b.enemy || !b.owner) return false;
    for (auto& o : s.battle)
        if (o.unit == b.owner && !o.enemy && !o.owner) return true;
    return false;
}

Geom Layout(const GameState& s) {
    Geom g;
    g.colw = (kW - 72) / 2, g.xr = 24 + g.colw + 24;
    constexpr int y0 = kFieldY + 46, gap = 8;
    constexpr int height = (kWinY - 14 - y0 - 3 * gap) / 4;

    // enemies on the left; allies on the right, one row each, its vision (by its owner) beside it on that row
    std::vector<int> enemies, allies;
    std::unordered_map<uint64_t, int> vision_of;
    for (int i = 0; i < int(s.battle.size()); ++i) {
        const auto& unit = s.battle[size_t(i)];
        if (IsVision(s, unit) && !vision_of.count(unit.owner)) vision_of[unit.owner] = i;
        else (unit.enemy ? enemies : allies).push_back(i);  // (a vision without its owner here: a row of its own)
    }

    // the enemies: four aligned rows, then another subcolumn
    const int columns = std::max(1, (int(enemies.size()) + 3) / 4);
    const int width = (g.colw - gap * (columns - 1)) / columns;
    for (size_t i = 0; i < enemies.size(); ++i) {
        const int x = 24 + int(i / 4) * (width + gap), y = y0 + int(i % 4) * (height + gap);
        g.cards.push_back({x, y, width, height, enemies[i], true});
    }

    // the allies: the same four rows (more when more fight), each vision a narrower card on its owner's row
    const int rows = std::max(4, int(allies.size()));
    const int row_h = (kWinY - 14 - y0 - (rows - 1) * gap) / rows;
    const int vision_w = g.colw * 3 / 8, ally_w = g.colw - gap - vision_w;
    for (size_t i = 0; i < allies.size(); ++i) {
        const int y = y0 + int(i) * (row_h + gap);
        g.cards.push_back({g.xr, y, ally_w, row_h, allies[i], false});
        const auto v = vision_of.find(s.battle[size_t(allies[i])].unit);
        if (v != vision_of.end()) g.cards.push_back({g.xr + ally_w + gap, y, vision_w, row_h, v->second, false});
    }

    g.lx = 404, g.ly = kWinY + 74, g.lw = kW - 24 - 20 - g.lx;
    g.rows = (kWinB - 14 - g.ly) / g.row_h;
    const int n = int(s.menu.entries.size());
    g.cols = n > g.rows ? 2 : 1;
    g.colw_list = (g.lw - (g.cols - 1) * 16) / g.cols;
    const int page = g.rows * g.cols;
    g.first = std::clamp(s.menu.cursor - (s.menu.cursor % g.rows) - (g.cols - 1) * g.rows, 0, std::max(0, n - page));
    g.first -= g.first % g.rows;
    g.bw = 150, g.bh = 50, g.bx = kW - 24 - 20 - g.bw, g.by = kWinY + 14;
    // The resonance wheel: up on top, down at the bottom, left and right beside the middle, as the game's diamond
    const auto& fin = s.menu.finish;
    if (s.menu.state == 2 && !fin.empty()) {
        const int top = g.ly - 4, bot = kWinB - 16, sw = std::min(330, g.lw / 2 - 12), sh = std::min(84, (bot - top - 16) / 3);
        const int cx = g.lx + g.lw / 2, cy = (top + bot) / 2;
        int spare = 0;  // a choice without a direction takes the next free place
        bool used[4] = {};
        for (auto& f : fin) if (f.dir >= 0) used[f.dir] = true;
        for (auto& f : fin) {
            int d = f.dir;
            if (d < 0) { while (spare < 4 && used[spare]) ++spare; d = spare < 4 ? spare : 3; if (spare < 4) used[spare] = true; }
            Geom::Slot sl{0, 0, sw, sh};
            if (d == 2) sl.x = cx - sw / 2, sl.y = top;
            else if (d == 3) sl.x = cx - sw / 2, sl.y = bot - sh;
            else if (d == 0) sl.x = g.lx, sl.y = cy - sh / 2;
            else sl.x = g.lx + g.lw - sw, sl.y = cy - sh / 2;
            g.finish.push_back(sl);
        }
    }
    return g;
}

bool In(int x, int y, int rx, int ry, int rw, int rh) { return x >= rx && y >= ry && x < rx + rw && y < ry + rh; }

// The game's icon for a command (its battle menu icons), else the item's own
std::string ActionIcon(const ActionRef& r) {
    if (r.cat == 2) return ItemIcon(r.id);
    const int id = r.id;
    if (r.cat == 1 && id < 1000) {  // a command list
        if (id == 7) return Ui("Icon/Menu/ICON_Battle_Item");
        if (id == 10) return Ui("Icon/Menu/ICON_Battle_Limit");
        if (id == 5 || id == 6) return Ui("Icon/Menu/ICON_Battle_summon");
        return Ui("Icon/Menu/ICON_Battle_Skill");
    }
    if (id == 400010 || id == 400640) return Ui("Icon/Menu/ICON_Battle_Guard");
    if (id == 400020) return Ui("Icon/Menu/ICON_Battle_Escape");
    if (id >= 401000 && id < 500000 && id % 1000 == 10) return Ui("Icon/Menu/ICON_Battle_Attack");
    if (id >= 100000 && id < 200000) return Ui("Icon/Menu/ICON_Battle_Item");  // an item used as a skill
    return Ui("Icon/Menu/ICON_Battle_Fight");
}

std::string TargetReaction(const GameState& s, int index) {
    if (!s.skill_details || s.menu.path.empty() || TargetedEnemy(s) != index || index < 0) return {};
    const ActionRef& action = s.menu.path.back();
    if (action.cat != 1) return {};
    const auto skill = s.skill_details->find(action.id);
    if (skill == s.skill_details->end()) return {};

    // the same revealed-element mask as the affinity line
    const int element = skill->second.element;
    const BattleUnit& target = s.battle[size_t(index)];
    if (element < 1 || element >= 9 || !(SeenElements(s, target.id) & (1u << element))) return {};
    const Affinities affinity = EnemyAffinities(target.aff, s, target.id);
    const char* labels[] = {"", "Weak", "Resist", "Null", "Absorb"};
    const unsigned reaction = affinity.of[element];

    return affinity.ok && reaction < std::size(labels) ? labels[reaction] : "";
}

std::string BattleHp(const BattleUnit& unit, int prediction, const Font* font) {
    const std::string hp = "HP " + Num(unit.hp);
    if (prediction >= 0) {
        const char* arrow = font && font->Has(0x2192) ? " → " : " > ";
        return hp + arrow + Num(prediction);
    }

    return hp + (unit.max_hp > 0 ? " / " + Num(unit.max_hp) : "");
}

// An enemy's HP as the game shows it: its numbers (and the hit's prediction) once Libra has scanned it, "HP ?" before (its bar shows)
std::string FoeHp(const GameState& s, const BattleUnit& unit, int prediction, const Font* font) {
    return unit.enemy && !Scanned(s, unit.id) ? "HP ?" : BattleHp(unit, prediction, font);
}

void UnitCard(Canvas& c, const GameState& s, const Art& a, const Geom::Card& cd, const std::string& name) {
    const BattleUnit& b = s.battle[size_t(cd.unit)];
    const int x = cd.x, y = cd.y, w = cd.w, h = cd.h;
    const bool foe = cd.foe, down = b.hp == 0;
    auto has = [&](const std::vector<uint64_t>& v) { return std::find(v.begin(), v.end(), b.unit) != v.end(); };
    const bool choosing = s.menu.valid && s.menu.state == 1 && b.unit;
    const bool targeted = choosing && has(s.menu.targets);   // under the game's target pointer
    const bool reached = choosing && !targeted && has(s.menu.sub);  // also hit (an area action)
    const bool acting = !foe && s.menu.open && b.id == s.menu.actor;
    const Rgba accent = foe ? kFoe : kLine;
    c.Fill(x, y, w, h, targeted ? (foe ? C(0xE0503040) : C(0xE0305868)) : reached ? C(0xD0382E3C) : acting ? C(0xE02A5568) : C(0xC0182C3A));
    c.GradientV(x, y, w, h / 2, C(0x22FFFFFF), C(0x00FFFFFF));
    if (!foe && w > 350) {  // the character's art, fading in from the right
        if (const Image* art = a.image(Ui("Picture/Char/T_Chara_Button_" + std::to_string(b.id)))) {
            c.SetClip(x + 1, y + 1, w - 2, h - 2);
            c.SetFadeH(x + w - 60, x + w - 300);
            c.BlitFit(*art, x + w - 300, y + 1, 298, h - 2, down ? 0.3f : 0.85f, true);
            c.SetFadeH(0, 0);
            c.ResetClip();
        }
    }
    c.Fill(x, y, 4, h, down ? kInkFaint : acting ? kGold : accent);
    if (targeted) c.Frame(x - 3, y - 3, w + 6, h + 6, 2, C(0x80FFFFFF));  // the pointer's glow
    c.Frame(x, y, w, h, targeted || acting ? 3 : reached ? 2 : 1, targeted ? kInk : reached ? (foe ? kFoe : kLine) : acting ? kGold : C(0x405EC4E6));
    // Keep the state beside the name and both gauges within the same hit rectangle.
    const int tx = x + 8, tw = w - 16;
    const std::string status = down ? "KO" : b.staggered ? "Staggered" : "";
    const int sw = status.empty() ? 0 : std::min(tw / 2, int(a.bold->Measure(status, 20)) + 10);
    // the ailments and stat changes: a row of pills at the top right, left of the state, in half the line at most ("+n" for the rest)
    std::vector<std::string> pills;
    std::vector<int> pill_w;
    int pills_w = 0;
    if (b.status_ok)
        for (int room = int(b.status.size()); room > 0 && pills.empty(); --room) {
            auto row = StatusPills(b.status, room);
            std::vector<int> widths;
            int total = 0;
            for (auto& p : row) widths.push_back(int(a.regular->Measure(p, 15)) + 12), total += widths.back() + 4;
            if (total <= (tw - sw) / 2) pills = std::move(row), pill_w = std::move(widths), pills_w = total;
        }
    const int nw = std::max(1, tw - sw - pills_w);
    c.Text(*a.bold, name, tx, y + 25, w < 250 ? 20 : 28, foe ? kFoeInk : kInk, Align::Left, nw);
    if (sw) c.Text(*a.bold, status, x + w - 8, y + 25, 20, kGold, Align::Right, sw);
    int px = x + w - 8 - sw - (sw ? 4 : 0);
    for (size_t i = pills.size(); i-- > 0;) {
        const bool more = pills[i][0] == '+';
        px -= pill_w[i];
        c.Fill(px, y + 7, pill_w[i], 20, more || i >= b.status.size() ? C(0xA0303A44) : PillColor(b.status[i].kind));
        c.Frame(px, y + 7, pill_w[i], 20, 1, C(0x60FFFFFF));
        c.Text(*a.regular, pills[i], px + pill_w[i] / 2, y + 22, 15, kInk, Align::Center, pill_w[i] - 4);
        px -= 4;
    }
    const std::string hp = FoeHp(s, b, targeted ? b.predicted_hp : -1, a.regular);
    c.Text(*a.regular, hp, tx, y + 47, 20, kInkDim, Align::Left, foe && (w >= 245 || targeted) ? tw * 0.55f : tw);
    Bar(c, tx, y + 51, tw, 8, b.hp, b.max_hp, foe ? kFoe : kHp, foe ? kFoeBack : kHpBack);
    const int value = foe ? b.bp : b.mp, max = foe ? b.max_bp : b.max_mp;
    if (value >= 0 && max > 0 && h >= 90) {  // (a fifth row is too short for it)
        const std::string gauge = std::string(foe ? "BP " : "MP ") + Num(value) + " / " + Num(max);
        c.Text(*a.regular, gauge, tx, y + 79, 19, kInkDim, Align::Left, tw);
        Bar(c, tx, y + 83, tw, 6, value, max, foe ? C(0xFFED963E) : kMp, foe ? kFoeBack : kMpBack);
    }
    if (!foe && b.lb.max > 0 && h >= 96) {  // the Limit Burst gauge: a thin bar under the MP, gold once full
        const bool full = b.lb.Full();
        c.Text(*a.regular, "LB", x + w - 8, y + 79, 16, full ? kGold : kInkDim, Align::Right);
        Bar(c, tx, y + 91, tw, 4, full ? b.lb.max : b.lb.cur, b.lb.max, full ? kGold : C(0xFFB8D8E8), kMpBack);
    }
    if (foe) {
        const std::string reaction = targeted ? TargetReaction(s, cd.unit) : "";
        if (!reaction.empty()) {
            c.Text(*a.bold, reaction, x + w - 8, y + 47, 18, kGold, Align::Right, tw * 0.42f);
        } else if (w >= 245) {
            const std::string affinities = AffinityLine(EnemyAffinities(b.aff, s, b.id), s, b.id);
            c.Text(*a.regular, affinities, x + w - 8, y + 47, 18, Revealed(affinities) ? kInkDim : kInkFaint, Align::Right, tw * 0.48f);
        }
    }
}

void Button(Canvas& c, const Art& a, int x, int y, int w, int h, const std::string& label, bool lit, int px = 28) {
    c.Fill(x, y, w, h, lit ? C(0xE0244A5C) : C(0xC0101E28));
    c.GradientV(x, y, w, h / 2, C(0x26FFFFFF), C(0x00FFFFFF));
    c.Frame(x, y, w, h, 2, lit ? kLine : kLineDim);
    c.Text(*a.bold, label, x + w / 2, y + h / 2 + px * 0.36f, float(px), lit ? kInk : kInkDim, Align::Center, float(w - 12), kShadow);
}

// Two of the same enemy: "Goblin A", "Goblin B", as the game tells them apart
std::string BattleName(const GameState& s, const Art& a, int i) {
    const BattleUnit& b = s.battle[size_t(i)];
    std::string name = UnitName(a, b.id);
    int same = 0, nth = 0;
    for (int j = 0; j < int(s.battle.size()); ++j)
        if (s.battle[size_t(j)].id == b.id && s.battle[size_t(j)].enemy == b.enemy) ++same, nth += j < i;
    if (same > 1 && nth < 26) name += std::string(" ") + char('A' + nth);
    return name;
}

void CommandWindow(Canvas& c, const GameState& s, const Art& a, const Geom& g) {
    const BattleMenu& mn = s.menu;
    const bool live = mn.valid;
    // The game's battle window
    const int wx = 24, ww = kW - 48, wh = kWinB - kWinY;
    if (const Image* win = a.image(Ui(live ? "Menu/T_BtlWindow_Active" : "Menu/T_BtlWindow_Inactive"))) c.NineSlice(*win, wx, kWinY, ww, wh, 16, 1.f, 0.96f);
    else Panel(c, a, wx, kWinY, ww, wh, live);
    c.Frame(wx, kWinY, ww, wh, 2, live ? kLine : kLineDim);
    // Left: whose turn, with their portrait and HP / MP
    const BattleUnit* actor = nullptr;
    for (auto& b : s.battle)
        if (!b.enemy && b.id == mn.actor) actor = &b;
    const int px = wx + 16, pw = g.lx - 20 - px;
    const int target = TargetedEnemy(s);
    if (target >= 0) {  // choosing a target: the enemy under the pointer, as the game's Libra shows it
        const TargetSheet t = TargetOf(a, s, target);
        const BattleUnit& b = s.battle[size_t(target)];
        const int pic = t.picture ? 112 : 0, tx = px + 10 + (pic ? pic + 14 : 0), y0 = kWinY + 18;
        if (t.picture) {
            c.Fill(px + 10, y0, pic, pic, C(0xC0101E28));
            c.BlitFit(*t.picture, px + 10, y0, pic, pic, 1.f);
            c.Frame(px + 10, y0, pic, pic, 2, b.boss ? kGold : kFoe);
        }
        c.Text(*a.title, t.name, tx, y0 + 40, 34, kFoeInk, Align::Left, px + pw - 10 - tx, kShadow);
        if (!t.level.empty()) c.Text(*a.bold, t.level, tx, y0 + 76, 24, b.boss ? kGold : kInkDim, Align::Left, px + pw - 10 - tx);
        if (!t.others.empty()) c.Text(*a.regular, t.others, tx, y0 + 106, 22, kInkDim, Align::Left, px + pw - 10 - tx);
        if (!t.reaction.empty()) c.Text(*a.bold, t.reaction, px + pw - 10, y0 + 106, 22, kGold, Align::Right, pw / 3);
        const int y1 = y0 + std::max(pic, 112) + 34;
        c.Text(*a.regular, t.hp, px + 10, y1, 22, kInkDim, Align::Left, pw - 24);
        Bar(c, px + 10, y1 + 6, pw - 24, 10, b.hp, b.max_hp, kFoe, kFoeBack);
        if (!t.gauge.empty()) {
            c.Text(*a.regular, t.gauge, px + 10, y1 + 44, 22, b.staggered ? kGold : kInkDim, Align::Left, pw - 24);
            if (!b.staggered) Bar(c, px + 10, y1 + 50, pw - 24, 8, b.bp, b.max_bp, C(0xFFED963E), kFoeBack);
        }
        c.Text(*a.regular, t.affinities, px + 10, y1 + 92, 22, Revealed(t.affinities) ? kInk : kInkFaint, Align::Left, pw - 24);
        int sx = px + 10;
        for (size_t k = 0; k < t.status.size(); ++k) {  // the statuses, as on its card (those that fit)
            const std::string& p = t.status[k];
            const int w = int(a.regular->Measure(p, 18)) + 14;
            if (sx + w > px + pw - 10) break;
            c.Fill(sx, y1 + 112, w, 26, k < t.kinds.size() ? PillColor(t.kinds[k]) : C(0xA0303A44));
            c.Frame(sx, y1 + 112, w, 26, 1, C(0x60FFFFFF));
            c.Text(*a.regular, p, sx + w / 2, y1 + 131, 18, kInk, Align::Center, w - 4);
            sx += w + 6;
        }
    } else if (actor && mn.open) {
        if (const Image* art = a.image(Ui("Picture/Char/T_Chara_Button_" + std::to_string(actor->id)))) {
            c.SetClip(px, kWinY + 10, pw, wh - 20);
            c.SetFadeH(px + pw - 40, px + pw);
            c.BlitFit(*art, px - 40, kWinY + 10, pw + 80, 230, 0.95f, true);
            c.SetFadeH(0, 0);
            c.ResetClip();
        }
        c.GradientV(px, kWinY + 150, pw, 90, C(0x00101E28), C(0xE0101E28));
        c.Text(*a.title, UnitName(a, actor->id), px + 10, kWinY + 228, 40, kInk, Align::Left, pw - 20, kShadow);
        Stat(c, a, px + 10, kWinY + 262, "HP", actor->hp, actor->max_hp, kHp, kHpBack, pw - 24);
        Stat(c, a, px + 10, kWinY + 318, "MP", actor->mp, actor->max_mp, kMp, kMpBack, pw - 24);
    } else {
        c.Text(*a.title, live ? "Command" : "Battle", px + 10, kWinY + 70, 40, live ? kInk : kInkFaint, Align::Left, pw - 20, kShadow);
    }
    c.GradientV(g.lx - 12, kWinY + 16, 2, wh - 32, C(0x805EC4E6), C(0x105EC4E6));
    if (!live) {  // the battle is playing out: the window waits, as the game's does
        c.Text(*a.regular, "Waiting for your turn...", g.lx + g.lw / 2, kWinY + wh / 2 + 10, 32, kInkFaint, Align::Center);
        return;
    }
    // Title: the path to this list, or the target choice; Back on the right
    std::string title;
    std::string icon = Ui("Icon/Menu/ICON_Battle_Fight");
    for (auto& p : mn.path) title += (title.empty() ? "" : "  \xE2\x80\xBA  ") + ActionName(a, p), icon = ActionIcon(p);
    if (mn.state == 1) {  // the target choice, made on the controller as in the game: the action, then who the pointer is on
        title = ActionName(a, mn.path.back()) + "  \xE2\x80\xBA  ";
        std::string who;
        for (int i = 0; i < int(s.battle.size()); ++i)
            if (std::find(mn.targets.begin(), mn.targets.end(), s.battle[size_t(i)].unit) != mn.targets.end())
                who += (who.empty() ? "" : ", ") + BattleName(s, a, i);
        if (!who.empty() && !mn.sub.empty()) who += " +" + std::to_string(mn.sub.size());
        title += who.empty() ? "Choose a target" : who;
        icon = Ui("Menu/T_Btl_Libra_Targeting");
    }
    if (mn.state == 2) title = "Resonance", icon = Ui("Icon/Menu/ICON_Battle_Limit");
    if (title.empty()) title = "Command";
    if (const Image* ic = a.image(icon)) c.Blit(*ic, g.lx, kWinY + 18, 44, 44);
    c.Text(*a.bold, title, g.lx + 56, kWinY + 52, 32, mn.state == 1 ? kGold : kInk, Align::Left, g.bx - g.lx - 70, kShadow);
    Button(c, a, g.bx, g.by, g.bw, g.bh, "Back", false, 26);
    GlowLine(c, g.lx, kWinY + 68, g.lw, kLineDim);
    if (mn.state == 2) {  // the resonance wheel: each choice by its d-pad direction
        for (size_t i = 0; i < mn.finish.size() && i < g.finish.size(); ++i) {
            const auto& f = mn.finish[i];
            const auto& sl = g.finish[i];
            c.Fill(sl.x, sl.y, sl.w, sl.h, f.enable ? C(0xE0183848) : C(0xA0101820));
            c.GradientV(sl.x, sl.y, sl.w, sl.h / 2, C(0x22FFFFFF), C(0x00FFFFFF));
            c.Frame(sl.x, sl.y, sl.w, sl.h, 2, f.enable ? kLine : kLineDim);
            // the game's round d-pad badge
            const float r = std::min(26, sl.h / 2 - 6), bx = sl.x + 12 + r, by = sl.y + sl.h / 2.f;
            c.Disc(bx, by, r, f.enable ? C(0xFF0E2A3C) : C(0xFF1A2228));
            c.Disc(bx, by, r - 3, f.enable ? C(0xFFE6F4FA) : C(0xFF5A6670));
            c.Disc(bx, by, r - 6, f.enable ? C(0xFF0E2A3C) : C(0xFF1A2228));
            const float t = r * 0.42f;
            const Rgba tc = f.enable ? kInk : kInkFaint;
            if (f.dir == 2) c.Triangle(bx, by - t, bx - t, by + t * 0.7f, bx + t, by + t * 0.7f, tc);
            else if (f.dir == 3) c.Triangle(bx, by + t, bx - t, by - t * 0.7f, bx + t, by - t * 0.7f, tc);
            else if (f.dir == 0) c.Triangle(bx - t, by, bx + t * 0.7f, by - t, bx + t * 0.7f, by + t, tc);
            else if (f.dir == 1) c.Triangle(bx + t, by, bx - t * 0.7f, by - t, bx - t * 0.7f, by + t, tc);
            const int tx = int(bx + r + 12), tw = sl.x + sl.w - 10 - tx;
            std::string who;
            for (int k = 0; k < int(s.battle.size()); ++k)
                if (f.unit && s.battle[size_t(k)].unit == f.unit) who = BattleName(s, a, k);
            const ActionRef sk{1, f.skill};
            c.Text(*a.bold, ActionName(a, sk), tx, sl.y + sl.h / 2 + (who.empty() ? 10 : -2), 28, f.enable ? kInk : kInkFaint, Align::Left, tw, kShadow);
            if (!who.empty()) c.Text(*a.regular, who, tx, sl.y + sl.h / 2 + 26, 22, f.enable ? kGold : kInkFaint, Align::Left, tw);
        }
        return;
    }
    // The list, as the game's: its icon per command, the cursor bar on the focused one
    const int n = int(mn.entries.size());
    for (int k = 0; k < g.rows * g.cols && g.first + k < n; ++k) {
        const int i = g.first + k, col = k / g.rows, row = k % g.rows;
        const int x = g.lx + col * (g.colw_list + 16), y = g.ly + row * g.row_h;
        const ActionRef& e = mn.entries[size_t(i)];
        const bool cur = i == mn.cursor;
        if (cur) {
            if (const Image* hl = a.image(Ui("Menu/T_Btl_CommandListSelect"))) c.Blit(*hl, x, y + 2, g.colw_list, g.row_h - 4);
            else c.Fill(x, y + 2, g.colw_list, g.row_h - 4, C(0x80B04AA0));
            if (const Image* st = a.image(Ui("Menu/T_SymbolArrow00"))) c.Blit(*st, x - 14, y + g.row_h / 2 - 18, 36, 36);
        }
        if (const Image* ic = a.image(ActionIcon(e))) c.Blit(*ic, x + 22, y + 6, g.row_h - 12, g.row_h - 12);
        std::string right;
        if (e.cat == 2) {
            for (auto& it : s.inventory)
                if (it.id == e.id) right = "x" + std::to_string(it.num);
        } else if (e.cat == 1 && e.id < 1000) {
            right = "\xE2\x80\xBA";
        }
        const float rw = right.empty() ? 0 : a.bold->Measure(right, 26) + 10;
        const int tx = x + 22 + g.row_h;
        c.Text(*a.bold, ActionName(a, e), tx, y + g.row_h / 2 + 11, 30, kInk, Align::Left, x + g.colw_list - 16 - rw - tx, kShadow);
        if (!right.empty()) c.Text(*a.bold, right, x + g.colw_list - 14, y + g.row_h / 2 + 10, 26, kInkDim, Align::Right);
    }
    if (mn.state == 1) c.Fill(g.lx - 4, g.ly, g.lw + 8, g.rows * g.row_h, C(0x70081018));  // the choice moved to the field above
    if (n > g.rows * g.cols) {  // more below or above
        const int page = g.rows * g.cols, track = g.rows * g.row_h, th = std::max(30, track * page / n);
        const int ty = g.ly + (track - th) * g.first / std::max(1, n - page);
        c.Fill(kW - 24 - 12, g.ly, 4, track, C(0x40FFFFFF));
        c.Fill(kW - 24 - 12, ty, 4, th, kLine);
    }
}

void Battle(Canvas& c, const GameState& s, const Art& a) {
    if (!s.in_battle) {
        c.Text(*a.title, "No battle in progress", kW / 2, 300, 48, kInkDim, Align::Center);
        int y = 380;
        for (int id : s.party) {
            const UnitState* u = nullptr;
            for (auto& x : s.units)
                if (x.id == id) u = &x;
            if (!u) continue;
            Panel(c, a, 200, y, kW - 400, 120);
            c.Text(*a.bold, UnitName(a, u->id), 230, y + 50, 36, kInk, Align::Left, 300, kShadow);
            Stat(c, a, 560, y + 26, "HP", u->hp, u->max_hp, kHp, kHpBack, 440);
            Stat(c, a, 560, y + 76, "MP", u->mp, u->max_mp, kMp, kMpBack, 440);
            y += 136;
        }
        return;
    }
    const Geom g = Layout(s);
    int count[2] = {};
    for (auto& b : s.battle) count[b.enemy ? 0 : 1] += !IsVision(s, b);  // the fighters (the visions are beside them)
    for (int k = 0; k < 2; ++k) {
        const int x = k == 0 ? 24 : g.xr;
        const Rgba accent = k == 0 ? kFoe : kLine;
        c.Text(*a.title, k == 0 ? "Enemies" : "Party", x + 6, kFieldY + 30, 32, kInk, Align::Left, 0, kShadow);
        c.Text(*a.bold, std::to_string(count[k]), x + g.colw - 6, kFieldY + 30, 26, kInkDim, Align::Right);
        c.GradientH(x, kFieldY + 40, g.colw, 2, accent, Rgba{accent.r, accent.g, accent.b, 0});
    }
    for (auto& cd : g.cards) UnitCard(c, s, a, cd, BattleName(s, a, cd.unit));
    CommandWindow(c, s, a, g);
    const std::string description = ActionDescription(a, s);
    const std::string details = ActionDetails(s);
    if (!description.empty() || !details.empty()) {
        Panel(c, a, 24, kWinB + 8, kW - 48, kH - kWinB - 22);
        const auto lines = RichWrap(*a.regular, a, description, 26, kW - 96);
        const int baseline = details.empty() ? 43 : 32;
        const int line_step = details.empty() ? 31 : 25;
        for (size_t i = 0; i < std::min<size_t>(2, lines.size()); ++i)
            RichText(c, *a.regular, a, lines[i], 48, float(kWinB + baseline + line_step * int(i)), 26, kInk);
        if (!details.empty())
            c.Text(*a.regular, details, 48, kWinB + 82, 22, kInkDim, Align::Left, kW - 96);
    }
}

// ---- The conversation ----
// A speaker's colour in the log: the same for a name every time
Rgba SpeakerColor(const std::string& name) {
    static const Rgba kHues[] = {C(0xFF7FD3F0), C(0xFFF2A9C4), C(0xFFA8E07A), C(0xFFF5BE73), C(0xFFB9A6F7), C(0xFF7ED9C8), C(0xFFF09A86)};
    uint32_t h = 2166136261u;
    for (char ch : name) h = (h ^ uint8_t(ch)) * 16777619u;
    return kHues[h % (sizeof kHues / sizeof kHues[0])];
}

// The Logs window's lines: their size and step, the narration's width and the speaker's text, under the name
constexpr int kTalkPx = 29, kTalkLineH = 38, kTalkW = kW - 24, kTalkTextX = 48, kTalkTextW = kW - 40 - kTalkTextX;

std::vector<RichLine> TalkLines(const DialogLine& d, const Art& a) {
    return RichWrap(*a.regular, a, ResolveTokens(d.text, nullptr), kTalkPx, float(d.speaker.empty() ? kTalkW - 60 : kTalkTextW));
}

// A line of the log at y, h tall; behind: how many lines of the log come after it (0 the newest, framed; the older, the fainter)
void TalkEntry(Canvas& c, const DialogLine& d, int y, int h, int behind, const Art& a) {
    const bool latest = behind == 0, narration = d.speaker.empty();
    const auto lines = TalkLines(d, a);
    const float age = std::min(1.f, float(behind) / 7.f);
    const Rgba ink = latest ? kInk : Rgba{uint8_t(kInkDim.r - age * 50), uint8_t(kInkDim.g - age * 50), uint8_t(kInkDim.b - age * 50), 255};

    // its frame, or a rule under it
    if (latest) {
        c.Fill(8, y + 4, kTalkW - 8, h - 8, C(0xD0182C3A));
        c.GradientV(8, y + 4, kTalkW - 8, (h - 8) / 2, C(0x22FFFFFF), C(0x00FFFFFF));
        c.Frame(8, y + 4, kTalkW - 8, h - 8, 2, kGold);
        c.Fill(8, y + 4, 5, h - 8, kGold);
    } else {
        c.GradientH(20, y + h - 2, kTalkW - 40, 1, C(0x605EC4E6), C(0x005EC4E6));
    }

    // the narration centred, else the speaker's name over the words
    if (narration) {
        int ly = y + 20;
        const Rgba gold = latest ? kGold : Rgba{230, 205, 140, uint8_t(255 - age * 120)};
        for (auto& l : lines) RichText(c, *a.regular, a, l, float(kTalkW / 2 + 4), float(ly += kTalkLineH) - 8, kTalkPx, gold, Align::Center, kShadow);
        return;
    }
    const Rgba col = SpeakerColor(d.speaker);
    c.Text(*a.bold, d.speaker, kTalkTextX, y + 48, 27, latest ? col : Rgba{col.r, col.g, col.b, uint8_t(255 - age * 90)}, Align::Left, float(kTalkTextW), kShadow);
    int ly = y + 56;
    for (auto& l : lines) RichText(c, *a.regular, a, l, float(kTalkTextX), float(ly += kTalkLineH) - 6, kTalkPx, ink, Align::Left, kShadow);
}

} // namespace

DialogLayout DialogDoc(const GameState& s, const Art& a) {
    DialogLayout d;
    d.first = s.dialog_first, d.total = s.dialog_total, d.lines = s.dialog;

    // each line's height (its wrapped lines, under the speaker's name)
    std::vector<int> h;
    int sum = 0;
    for (const auto& l : d.lines) {
        h.push_back(20 + (l.speaker.empty() ? 0 : 36) + int(TalkLines(l, a).size()) * kTalkLineH + 16);
        sum += h.back();
    }

    // past the strips, the lines farthest from the newest are left out: the oldest while the window ends at the newest line
    const bool to_newest = d.first + int(d.lines.size()) == d.total;
    while (sum > kDialogStripMax * kDialogStripH - kDialogEarlierH - 16) {
        if (to_newest) sum -= h.front(), h.erase(h.begin()), d.lines.erase(d.lines.begin()), ++d.first;
        else sum -= h.back(), h.pop_back(), d.lines.pop_back();
    }

    // Earlier on top while lines come before; a short log at the region's foot
    const int top = d.first > 0 ? kDialogEarlierH : 0, used = top + sum + 16;
    int y = top + std::max(0, kDialogDocH - used);
    for (int x : h) d.y.push_back(y), y += x;
    d.y.push_back(y);
    d.h = std::max(used, kDialogDocH);

    return d;
}

Canvas DialogStrip(const DialogLayout& d, int strip, const Art& a) {
    Canvas c(kW, kDialogStripH);
    const int top = strip * kDialogStripH;

    // Earlier, while lines come before the window
    if (d.first > 0 && top < kDialogEarlierH) {
        const int bw = 420, bx = (kW - bw) / 2, by = 32 - top;
        c.Fill(bx, by, bw, 64, C(0xF0182C3A));
        c.Frame(bx, by, bw, 64, 2, kGold);
        c.Triangle(float(bx + 40), float(by + 42), float(bx + 64), float(by + 42), float(bx + 52), float(by + 24), kGold);
        c.Text(*a.bold, "Earlier  (" + std::to_string(d.first) + " lines)", bx + bw / 2 + 16, by + 42, 26, kInk, Align::Center);
    }

    // the lines across the strip, each drawn whole (the canvas keeps its part)
    for (size_t i = 0; i < d.lines.size(); ++i) {
        if (d.y[i + 1] > top && d.y[i] < top + kDialogStripH) TalkEntry(c, d.lines[i], d.y[i] - top, d.y[i + 1] - d.y[i], d.total - 1 - d.first - int(i), a);
    }

    return c;
}

namespace {

// The Logs page under the host's strips: the log's backdrop (Latest is its own picture, LatestButton, shown only while scrolled up)
void Dialog(Canvas& c, const GameState& s, const Art& a) {
    c.Fill(0, kHeaderH, kW, kTabBarY - kHeaderH, C(0x900A131B));
    if (!s.dialog_total) c.Text(*a.regular, "The conversation will appear here as it is spoken.", kTalkW / 2, 560, 28, kInkDim, Align::Center, float(kTalkW - 40), kShadow);
}

// ---- The turn order ----
// A unit's face as the game's own timeline shows it (Icon/Unit_Face_Timeline): the party's by unit id, a vision's by its id, an
// enemy's by its table's FaceIconId
const Image* TimelineFace(const Art& a, const BattleUnit& b) {
    const std::string dir = "Icon/Unit_Face_Timeline/ICON_UnitFace_";
    if (!b.enemy && b.id >= 1000 && b.id < 2000) return a.image(Ui(dir + "unit" + std::to_string(b.id)));
    if (b.id >= 10000 && b.id < 14000) return a.image(Ui(dir + "summon" + std::to_string(b.id)));
    if (b.face > 0) {
        char buf[16];
        std::snprintf(buf, sizeof buf, "mons%04d", b.face);
        if (const Image* f = a.image(Ui(dir + buf))) return f;
    }
    return nullptr;
}

} // namespace

int TargetedEnemy(const GameState& s) {
    const BattleMenu& mn = s.menu;
    if (!mn.valid || !mn.open || mn.state != 1 || mn.targets.empty()) return -1;
    for (int i = 0; i < int(s.battle.size()); ++i)
        if (s.battle[size_t(i)].unit == mn.targets.front()) return s.battle[size_t(i)].enemy ? i : -1;

    return -1;
}

TargetSheet TargetOf(const Art& a, const GameState& s, int i) {
    const BattleUnit& b = s.battle[size_t(i)];
    TargetSheet t;
    t.picture = TimelineFace(a, b);
    t.name = BattleName(s, a, i);
    t.level = (b.level > 0 ? "Lv " + std::to_string(b.level) : "") + (b.boss ? (b.level > 0 ? " · Boss" : "Boss") : "");
    t.hp = FoeHp(s, b, TargetedEnemy(s) == i ? b.predicted_hp : -1, a.regular);
    t.gauge = b.staggered ? "Staggered" : b.bp >= 0 && b.max_bp > 0 ? "BP " + Num(b.bp) + " / " + Num(b.max_bp) : "";
    t.affinities = AffinityLine(EnemyAffinities(b.aff, s, b.id), s, b.id);
    t.reaction = TargetReaction(s, i);
    if (b.status_ok) t.status = StatusPills(b.status, int(b.status.size()));
    for (size_t k = 0; k < t.status.size() && t.status[k][0] != '+'; ++k) t.kinds.push_back(b.status[k].kind);
    const size_t more = s.menu.sub.size();
    if (more) t.others = "+" + std::to_string(more) + (more == 1 ? " other target" : " other targets");

    return t;
}

namespace {
// The header's switch (the battle's Commands / Turn Order / Enemies, the victory's Rewards / Report): each part with its icon
template <int N>
void ViewSwitch(Canvas& c, const Art& a, const char* const (&names)[N], const char* const (&icons)[N], int view) {
    const int x0 = N == 3 ? kViewSwitch3X : kViewSwitchX, w = N == 3 ? kViewSwitch3W : kViewSwitchW;
    for (int i = 0; i < N; ++i) {
        const int x = x0 + i * (w + 8), y = kViewSwitchY;
        const bool on = i == view;
        c.Fill(x, y, w, kViewSwitchH, on ? C(0xE02A5568) : C(0xA0101C26));
        if (on) c.GradientV(x, y, w, kViewSwitchH / 2, C(0x30FFFFFF), C(0x00FFFFFF));
        c.Frame(x, y, w, kViewSwitchH, 2, on ? kGold : kLineDim);
        if (on) c.Fill(x + 16, y + kViewSwitchH - 6, w - 32, 3, kGold);
        int tx = x + w / 2;
        if (const Image* ic = a.image(Ui(icons[i]))) { c.BlitFit(*ic, x + 16, y + 14, 44, 44, on ? 1.f : 0.5f); tx += 22; }
        c.Text(*a.bold, names[i], tx, y + 47, N == 3 ? 26 : 28, on ? kInk : kInkDim, Align::Center, float(w - 70), kShadow);
    }
}
constexpr const char* kBattleViews[3] = {"Commands", "Turn Order", "Enemies"};
constexpr const char* kBattleIcons[3] = {"Icon/Menu/ICON_Battle_Fight", "Menu/T_Btl_TimelineMoreIcon", "Menu/T_Btl_SkillResistIcon_00"};
constexpr const char* kVictoryViews[2] = {"Rewards", "Report"};
constexpr const char* kVictoryIcons[2] = {"Icon/Menu/ICON_Menu_GILL", "Icon/Menu/ICON_Battle_Fight"};

// The party's visions (their timeline faces): the resonance finish is theirs
std::vector<const Image*> VisionFaces(const GameState& s, const Art& a) {
    std::vector<const Image*> out;
    for (auto& b : s.battle)
        if (IsVision(s, b))
            if (const Image* f = TimelineFace(a, b)) out.push_back(f);
    return out;
}

// The resonance finish in the turn order: the visions' faces side by side (d each, overlapping), then its name
void ResonanceRow(Canvas& c, const GameState& s, const Art& a, int x, int y, int w, int h, int number, bool next_turn) {
    c.Fill(x, y, w, h, next_turn ? C(0x900F1A22) : C(0xC0302410));
    c.GradientH(x, y, w, h, C(0x50E6C36B), C(0x00E6C36B));
    c.Fill(x, y, 4, h, kGold);
    c.Text(*a.bold, std::to_string(number), x + 30, y + h / 2 + 10, 28, next_turn ? kInkFaint : kGold, Align::Center);
    const auto faces = VisionFaces(s, a);
    const int fd = h - 14;
    int fx = x + 56;
    for (const Image* f : faces) {
        c.Fill(fx, y + 7, fd, fd, C(0xFF2A2210));
        c.BlitFit(*f, fx, y + 7, fd, fd, next_turn ? 0.5f : 1.f);
        c.Frame(fx, y + 7, fd, fd, 2, kGold);
        fx += fd * 2 / 3;
    }
    if (faces.empty()) fx += fd;
    else fx += fd / 3;
    c.Text(*a.bold, "Resonance", fx + 14, y + h / 2 - 2, 27, next_turn ? kInkDim : kGold, Align::Left, float(x + w - fx - 30), kShadow);
    c.Text(*a.regular, "Vision finish", fx + 14, y + h / 2 + 24, 20, kInkDim, Align::Left, float(x + w - fx - 30));
}

// One unit in the turn order: its face, name and HP in a row (h tall)
void TurnRow(Canvas& c, const GameState& s, const Art& a, int x, int y, int w, int h, int unit, int number, bool next_turn, bool extra) {
    const BattleUnit* b = unit >= 0 && unit < int(s.battle.size()) ? &s.battle[size_t(unit)] : nullptr;
    const bool foe = b ? b->enemy : true, down = b && b->hp == 0;
    const Rgba side = foe ? kFoe : kLine;
    c.Fill(x, y, w, h, next_turn ? C(0x900F1A22) : foe ? C(0xC02A1A1C) : C(0xC0182C3A));
    c.Fill(x, y, 4, h, down ? kInkFaint : side);
    c.Text(*a.bold, std::to_string(number), x + 30, y + h / 2 + 10, 28, next_turn ? kInkFaint : kInkDim, Align::Center);
    const int fd = h - 14, fx = x + 56, fy = y + 7;
    c.Fill(fx, fy, fd, fd, foe ? kFoeBack : C(0xFF1C2D3C));
    if (const Image* face = b ? TimelineFace(a, *b) : nullptr) c.BlitFit(*face, fx, fy, fd, fd, down || next_turn ? 0.5f : 1.f);
    c.Frame(fx, fy, fd, fd, 2, b && b->boss ? kGold : Rgba{side.r, side.g, side.b, uint8_t(next_turn ? 120 : 255)});
    const int nx = fx + fd + 14, nw = x + w - 16 - nx;
    const std::string name = b ? BattleName(s, a, unit) : "?";
    c.Text(*a.bold, name, nx, y + h / 2 + (b ? 0 : 10), 27, down ? kInkFaint : next_turn ? kInkDim : kInk, Align::Left, float(nw - 50), kShadow);
    if (b) {
        Bar(c, nx, y + h / 2 + 10, nw, 6, b->hp, b->max_hp > 0 ? b->max_hp : b->hp, foe ? kFoe : kHp, foe ? kFoeBack : kHpBack);
        if (down) c.Text(*a.bold, "KO", nx + nw, y + h / 2, 20, kInkFaint, Align::Right);
        else if (b->staggered) c.Text(*a.bold, "BREAK", nx + nw, y + h / 2, 18, kGold, Align::Right);
        else if (extra) c.Text(*a.bold, "EXTRA", nx + nw, y + h / 2, 18, kGold, Align::Right);
    }
}

void TurnOrder(Canvas& c, const GameState& s, const Art& a) {
    const int bottom = s.changes.empty() ? kH - 16 : kH - 184;
    if (!s.changes.empty()) {
        Panel(c, a, 30, bottom + 6, kW - 60, kH - bottom - 22);
        c.Text(*a.title, "Damage log", 48, bottom + 32, 25, kInk);
        int y = bottom + 58;
        for (const BattleChange& change : s.changes) {
            auto delta = [&](int value, const char* stat) {
                return std::string(value > 0 ? "+" : "-") + Num(std::abs(value)) + stat;
            };
            const char* arrow = a.regular->Has(0x2192) ? " → " : " > ";
            std::string line = (change.actor_id > 0 ? UnitName(a, change.actor_id) : "?") + arrow +
                               UnitName(a, change.target_id) + "  ";
            if (change.hp) line += delta(change.hp, " HP");
            if (change.mp) line += (change.hp ? " · " : "") + delta(change.mp, " MP");
            if (change.ko) line += " · KO";
            c.Text(*a.regular, line, 48, y, 21, kInkDim, Align::Left, kW - 96);
            y += 22;
        }
    }
    if (!s.turns_valid || s.turns.empty()) {
        Panel(c, a, 200, 420, kW - 400, 160);
        c.Text(*a.title, "Reading the turn order...", kW / 2, 494, 40, kInk, Align::Center, 0, kShadow);
        c.Text(*a.regular, "It shows once the game's timeline is up.", kW / 2, 544, 26, kInkDim, Align::Center);
        return;
    }
    // Now: the one whose command is being chosen, or the one acting (the game's list has already let it go)
    int now = s.acting;
    bool choosing = false;
    // the resonance: the wheel is up (the player picks a vision), or the finish is under way (unless a command is being chosen:
    // the next turn has begun)
    const bool wheel = s.menu.valid && s.menu.state == 2;
    if (s.menu.open && s.menu.actor && !wheel)
        for (size_t i = 0; i < s.battle.size(); ++i)
            if (!s.battle[i].enemy && s.battle[i].id == s.menu.actor && !s.battle[i].owner) now = int(i), choosing = true;
    const bool resonance = wheel || (!choosing && now < 0 && s.acting_phase == 2);
    const int top = kHeaderH + 22, ch = 190;
    if (resonance) {
        c.Fill(30, top, kW - 60, ch, C(0xE0302410));
        c.GradientH(30, top, kW - 60, ch, C(0x70E6C36B), C(0x00E6C36B));
        c.Frame(30, top, kW - 60, ch, 3, kGold);
        c.Fill(30, top, 8, ch, kGold);
        const auto faces = VisionFaces(s, a);
        const int fd = ch - 36;
        int fx = 62;
        for (const Image* f : faces) {
            c.Fill(fx, top + 18, fd, fd, C(0xFF2A2210));
            c.BlitFit(*f, fx, top + 18, fd, fd);
            c.Frame(fx, top + 18, fd, fd, 3, kGold);
            fx += fd * 3 / 5;
        }
        fx += faces.empty() ? 0 : fd * 2 / 5;
        c.Text(*a.bold, wheel ? "YOUR TURN  -  CHOOSE A VISION" : "VISION FINISH", fx + 30, top + 52, 24, kGold);
        c.Text(*a.title, "Resonance", fx + 30, top + 112, 56, kInk, Align::Left, float(kW - 60 - fx - 40), kShadow);
    } else {
        const BattleUnit* b = now >= 0 ? &s.battle[size_t(now)] : nullptr;
        const bool foe = b && b->enemy;
        const Rgba side = !b ? kInkFaint : foe ? kFoe : kLine;
        c.Fill(30, top, kW - 60, ch, foe ? C(0xE0331E20) : C(0xE01A3442));
        c.GradientH(30, top, kW - 60, ch, Rgba{side.r, side.g, side.b, 80}, Rgba{side.r, side.g, side.b, 0});
        c.Frame(30, top, kW - 60, ch, 3, kGold);
        c.Fill(30, top, 8, ch, kGold);
        const int fd = ch - 36, fx = 62, fy = top + 18;
        c.Fill(fx, fy, fd, fd, foe ? kFoeBack : C(0xFF1C2D3C));
        if (const Image* face = b ? TimelineFace(a, *b) : nullptr) c.BlitFit(*face, fx, fy, fd, fd);
        c.Frame(fx, fy, fd, fd, 3, kGold);
        const int nx = fx + fd + 30, nw = kW - 60 - nx;
        const bool extra = s.acting_phase == 1 && s.acting == now;
        const char* what = !b ? "Waiting for the next turn" : choosing ? (extra ? "EXTRA ACTION  -  CHOOSE A COMMAND" : "YOUR TURN  -  CHOOSE A COMMAND")
                         : extra ? (foe ? "ENEMY EXTRA ACTION" : "EXTRA ACTION") : foe ? "ENEMY TURN" : "ALLY TURN";
        c.Text(*a.bold, what, nx, top + 52, 24, !b ? kInkDim : choosing ? kGold : side);
        if (b) {
            c.Text(*a.title, BattleName(s, a, now), nx, top + 112, 56, kInk, Align::Left, float(nw), kShadow);
            Bar(c, nx, top + 136, std::min(nw, 520), 12, b->hp, b->max_hp > 0 ? b->max_hp : b->hp, foe ? kFoe : kHp, foe ? kFoeBack : kHpBack);
            if (!foe || b->max_hp > 0) c.Text(*a.bold, Num(b->hp) + (b->max_hp > 0 ? " / " + Num(b->max_hp) : ""), nx + std::min(nw, 520) + 16, top + 150, 24, kInkDim);
        }
    }
    // Up next: the rest of this turn in order, then the next turn's order after a divider; two columns, top to bottom
    const int rows_per_col = std::max(1, (bottom - (top + ch + 26 + 66)) / 80);
    struct Item { int unit, phase; bool divider, next; };
    std::vector<Item> items;
    bool skipped = false;  // (the one acting now, if the game still lists it: shown above, once)
    for (auto& t : s.turns) {
        if (t.line != 0) continue;
        // (only the entry for this action: a unit acting now may also hold an extra action later in the turn)
        const int now_phase = s.acting == now ? s.acting_phase : 0;
        if (!skipped && now >= 0 && t.unit == now && t.phase == now_phase && !resonance) { skipped = true; continue; }
        if (resonance && t.phase == 2 && t.unit < 0) continue;
        items.push_back({t.unit, t.phase, false, false});
    }
    bool divided = false;
    for (auto& t : s.turns)
        if (t.line != 0) {
            if (!divided) {
                if (int(items.size()) % rows_per_col == rows_per_col - 1) items.push_back({-2, 0, false, false});  // (not alone at a column's foot)
                items.push_back({-1, 0, true, true}), divided = true;
            }
            items.push_back({t.unit, t.phase, false, t.line != 0});
        }
    const int ly = top + ch + 26;
    c.Text(*a.title, "Up Next", 34, ly + 34, 36, kInk, Align::Left, 0, kShadow);
    GlowLine(c, 30, ly + 50, kW - 60, kLine);
    const int y0 = ly + 66, rh = 80, rows = std::max(1, (bottom - y0) / rh), colw = (kW - 60 - 20) / 2;
    int number = 0;
    for (size_t i = 0; i < items.size() && int(i) < rows * 2; ++i) {
        const int col = int(i) / rows, row = int(i) % rows;
        const int x = 30 + col * (colw + 20), y = y0 + row * rh;
        if (items[i].divider) {
            c.GradientH(x, y + rh / 2, colw, 2, C(0xC0E6C36B), C(0x00E6C36B));
            const float tw = a.bold->Measure("NEXT TURN", 20) + 24;
            c.Fill(x, y + rh / 2 - 16, int(tw), 32, C(0xF0101C26));
            c.Frame(x, y + rh / 2 - 16, int(tw), 32, 1, kGold);
            c.Text(*a.bold, "NEXT TURN", x + tw / 2, y + rh / 2 + 7, 20, kGold, Align::Center);
            number = 0;
            continue;
        }
        if (items[i].unit == -2) continue;  // a gap
        if (items[i].phase == 2 && items[i].unit < 0) ResonanceRow(c, s, a, x, y, colw, rh - 8, ++number, items[i].next);
        else TurnRow(c, s, a, x, y, colw, rh - 8, items[i].unit, ++number, items[i].next, items[i].phase == 1);
    }
}

// ---- The enemies (what the game's Libra shows) ----
// One page per kind of enemy in the battle, chosen on a row of chips. Only what the player has found out shows: an entry the game's
// DA_BtlLibra marks as needing analysis shows the game's own "no data" mark until Libra was used on that kind; an element affinity
// shows once Libra was used, or once the party hit that kind with the element (the save's analyzedElments, as the game does).
std::string LibraLabel(const GameState& s, const std::string& key, const char* fallback) {
    const auto it = s.libra_text.find(key);
    return it == s.libra_text.end() || it->second.text.empty() ? std::string(fallback) : PlainText(it->second.text);
}
std::string Txt(const TextRef& t) { return PlainText(t.text); }

const Image* EnemyFace(const Art& a, const EnemyInfo& e) {
    if (e.face <= 0) return nullptr;
    char buf[16];
    std::snprintf(buf, sizeof buf, "mons%04d", e.face);
    return a.image(Ui(std::string("Icon/Unit_Face_Timeline/ICON_UnitFace_") + buf));
}

std::string EnemyName(const Art& a, const EnemyInfo& e) {
    const std::string n = Txt(e.name);
    return n.empty() ? UnitName(a, e.id) : n;
}

// Not found out yet: a "?" in a grey disc (d across) at (x, y), as the game's own Libra window marks it
int NoData(Canvas& c, const Art& a, int x, int y, int d) {
    const float r = d * .5f, cx = x + r, cy = y + r;
    c.Disc(cx, cy, r, C(0xFF56646E));
    c.Disc(cx, cy, r - 2, C(0xFF2B353D));
    c.Text(*a.bold, "?", cx, cy + d * 0.25f, d * 0.72f, kInkDim, Align::Center);
    return d;
}

// n icons in a box (w, h), on one row or two, whichever draws them larger (one when equal): each is size across and takes wide x high
// times that, with the gaps between them
struct IconGrid { int size, cols, rows; };
IconGrid FitIcons(int n, int w, int h, int max_size, float wide, float high, int gap_x, int gap_y) {
    IconGrid best{0, n, 1};
    for (int rows = 1; rows <= std::min(n, 2); ++rows) {
        const int cols = (n + rows - 1) / rows;
        const float by_w = float(w - gap_x * (cols - 1)) / (cols * wide), by_h = float(h - gap_y * (rows - 1)) / (rows * high);
        const int size = std::max(1, std::min(max_size, int(std::min(by_w, by_h))));
        if (size > best.size) best = {size, cols, rows};
    }
    return best;
}

// The game's resistance icon for an eResistance (Menu/T_Btl_SkillResistIcon_<n>)
const Image* ResistIcon(const Art& a, int res) {
    static const char* kIcon[6] = {nullptr, "00", "03", "01", "02", "01"};  // weak, halved, null, absorb, (reflect)
    return res > 0 && res < 6 ? a.image(Ui(std::string("Menu/T_Btl_SkillResistIcon_") + kIcon[res])) : nullptr;
}
const Image* ElementIcon(const Art& a, int el) {
    static const char* kElem[9] = {"", "Fire", "Ice", "Wind", "Ground", "Thunder", "Water", "Light", "Dark"};
    return el > 0 && el < 9 ? a.image(Ui(std::string("Icon/Menu/ICON_Menu_") + kElem[el])) : nullptr;
}

// One line of the Libra table: its label on the left, a faint band behind and a rule under it (as the game's window draws them)
void LibraRow(Canvas& c, const Art& a, const std::string& label, int x, int y, int w, int h, bool band, int label_w = 0, float px = 28) {
    if (band) c.Fill(x, y, w, h, C(0x30FFFFFF));
    c.Fill(x, y + h - 1, w, 1, C(0x40FFFFFF));
    c.Text(*a.regular, label, x + 14, y + h / 2 + px * 0.36f, px, kInk, Align::Left, float((label_w ? label_w : w / 2) - 14), kShadow);
}
// The affinity icons left to right in the box (x, y, w, h): each at most max_sz across with the element's badge in its corner, smaller
// or on two rows when a kind has many (up to all eight elements), so they never leave the box; "-" when it has none
void AffinityIcons(Canvas& c, const Art& a, const EnemyInfo& e, int x, int y, int w, int h, int max_sz, float px) {
    if (e.affinities.empty()) { c.Text(*a.bold, "-", x + 4, y + h / 2 + px * 0.36f, px, kInkDim); return; }
    const int n = int(e.affinities.size());
    const IconGrid g = FitIcons(n, w, h, max_sz, 1.f + 9 / 32.f, 1.f + 1 / 16.f, 8, 6);
    const int sz = g.size, b = sz * 9 / 16, high = sz + sz / 16, y0 = y + (h - g.rows * high - (g.rows - 1) * 6) / 2;
    for (int i = 0; i < n; ++i) {
        const auto& f = e.affinities[size_t(i)];
        const int ix = x + (i % g.cols) * (sz + b / 2 + 8), iy = y0 + (i / g.cols) * (high + 6);
        if (const Image* ri = ResistIcon(a, f.resistance)) c.BlitFit(*ri, ix, iy, sz, sz);
        const int bx = ix + sz - b / 2 - 2, by = iy + sz - b + sz / 16;
        if (!f.known) NoData(c, a, bx, by, b);
        else if (const Image* ei = ElementIcon(a, f.element)) c.BlitFit(*ei, bx, by, b, b);
    }
}

// The conditions it cannot be given, right-aligned at xr in a line h high around cy (at most max_sz across, smaller or on two rows when
// there are many), a rule when none
void ImmuneIcons(Canvas& c, const Art& a, const EnemyInfo& e, int xr, int xmin, int cy, int h, int max_sz) {
    if (e.immune.empty()) { c.Fill(xr - std::min(170, xr - xmin), cy, std::min(170, xr - xmin), 2, C(0xC0FFFFFF)); return; }
    static const char* kStatus[19] = {"", "Poison", "Darkness", "Sleep", "Silence", "Paralysis", "Confusion", "Stone", "Charm", "Stop",
                                      "Berserk", "DeathSentence", "Slow", "", "", "ATKDOWN", "DEFDOWN", "MAGDOWN", "MENDOWN"};
    std::vector<const Image*> icons;
    for (int st : e.immune)
        if (const Image* ic = st > 0 && st < 19 && kStatus[st][0] ? a.image(Ui(std::string("Icon/Menu/ICON_BST_") + kStatus[st])) : nullptr) icons.push_back(ic);
    if (icons.empty()) return;
    const int n = int(icons.size());
    const IconGrid g = FitIcons(n, xr - xmin, h, max_sz, 1.f, 1.f, 4, 2);
    const int y0 = cy - (g.rows * g.size + (g.rows - 1) * 2) / 2;
    for (int i = 0; i < n; ++i) {
        const int row = i / g.cols, in_row = std::min(g.cols, n - row * g.cols);
        c.BlitFit(*icons[size_t(i)], xr - (in_row - i % g.cols) * (g.size + 4) + 4, y0 + row * (g.size + 2), g.size, g.size);
    }
}

// A kind's name bar: face, name, level, and under the name how many stand and whether Libra was used
void CardHeader(Canvas& c, const GameState& s, const Art& a, const EnemyInfo& e, int x, int y, int w, int h) {
    c.GradientH(x, y, w, h, C(0xF0000000), C(0x50000000));
    const int fd = h - 8;
    c.Fill(x + 4, y + 4, fd, fd, kFoeBack);
    if (const Image* f = EnemyFace(a, e)) c.BlitFit(*f, x + 4, y + 4, fd, fd);
    c.Frame(x + 4, y + 4, fd, fd, 2, e.boss ? kGold : kFoe);
    const float np = std::clamp(h * 0.42f, 22.f, 32.f), sp = std::clamp(h * 0.3f, 17.f, 22.f);
    const std::string lv = LibraLabel(s, "Level", "Lv.") + std::to_string(e.level);
    const float lvw = a.regular->Measure(lv, np);
    const int nx = x + fd + 16;
    c.Text(*a.bold, EnemyName(a, e), nx, y + h * 0.5f, np, kInk, Align::Left, float(x + w - 24 - lvw - nx), kShadow);
    c.Text(*a.regular, lv, x + w - 12, y + h * 0.5f, np, kInk, Align::Right, 0, kShadow);
    std::string sub = e.alive == 0 ? "Defeated" : e.count > 1 ? (e.alive == e.count ? "x" + std::to_string(e.count) : std::to_string(e.alive) + " of " + std::to_string(e.count) + " standing") : "";
    if (e.boss) sub = sub.empty() ? "Boss" : "Boss  -  " + sub;
    if (!e.analyzed) sub = sub.empty() ? "Not analyzed" : sub + "  -  Not analyzed";
    c.Text(*a.regular, sub, nx, y + h * 0.5f + sp + 6, sp, e.analyzed ? kFoeInk : kInkDim, Align::Left, float(w - fd - 28));
}

// Each of the kind's HP in the area (x, y, w, h): its letter when there are more (A, B, .. as the game names them), a bar, and the numbers
// once Libra was used (before it the game shows only the battlefield's bars). The down ones dimmed, with KO.
void HpUnits(Canvas& c, const Art& a, const EnemyInfo& e, int x, int y, int w, int h, bool numbers) {
    const int n = int(e.units.size());
    if (n == 0) return;
    int cols = 1;
    while (cols < n && h / ((n + cols - 1) / cols) < 26) ++cols;
    const int rows = (n + cols - 1) / cols, cw = w / cols, lh = h / rows;
    const float px = std::clamp(lh * 0.62f, 16.f, 28.f);
    int widest = 0;
    for (const auto& u : e.units) widest = std::max(widest, u.max_hp);
    const int tw = numbers ? int(a.bold->Measure(Num(widest) + "/" + Num(widest), px)) + 12 : int(a.bold->Measure("KO", px)) + 12;
    for (int i = 0; i < n; ++i) {
        const EnemyInfo::Unit& u = e.units[size_t(i)];
        const int cx = x + (i % cols) * cw, mid = y + (i / cols) * lh + lh / 2;
        const bool down = u.hp <= 0;
        int bx = cx;
        if (n > 1) {
            const int d = std::min(lh - 6, 26);
            c.Disc(cx + d / 2.f, float(mid), d / 2.f, down ? C(0xFF4A3434) : C(0xFFB0302C));
            c.Text(*a.bold, std::string(1, char('A' + std::min(i, 25))), cx + d / 2.f, mid + d * 0.3f, d * 0.8f, down ? kInkFaint : kInk, Align::Center);
            bx += d + 8;
        }
        const int bw = cx + cw - 10 - tw - bx, bh = std::clamp(lh / 5, 6, 12);
        if (bw > 16) Bar(c, bx, mid - bh / 2, bw, bh, u.hp, u.max_hp, down ? kInkFaint : kFoe, kFoeBack);
        const std::string t = down ? "KO" : numbers ? Num(u.hp) + "/" + Num(u.max_hp) : "";
        if (!t.empty()) c.Text(*a.bold, t, cx + cw - 10, mid + px * 0.36f, px, down ? kInkFaint : kInk, Align::Right, 0, kShadow);
    }
}

// One kind of enemy as a card at (x, y, w, h). Wide: the Libra table on the left (affinities, HP, type, resistances), traits and items on
// the right. Narrow: all of it in one column, HP and type sharing a line. Rows grow with the card, the game's Libra entries in its order.
void LibraCard(Canvas& c, const GameState& s, const Art& a, const EnemyInfo& e, int x, int y, int w, int h, bool wide) {
    Panel(c, a, x, y, w, h);
    const bool an = e.analyzed;
    const int pad = 10;
    const int inner = h - 2 * pad;
    // the row unit: wide = header 1.2 + affinities 1.3 + 3 rows on the left, 8 rows of 0.85 (+ a rule) on the right; narrow = all in one column
    const int u = wide ? std::clamp(int((inner - 8) / 7.0), 28, 76) : std::clamp(int((inner - 16) / 11.4), 26, 64);
    const float lp = std::clamp(u * 0.5f, 18.f, 28.f), vp = lp;
    const int hh = u * 6 / 5;
    int ah = u * 13 / 10;
    auto value_right = [&](const std::string& t, int xr, int yy, int rh, int maxw) {
        c.Text(*a.regular, t, xr, yy + rh / 2 + vp * 0.36f, vp, kInk, Align::Right, float(maxw), kShadow);
    };
    auto unknown_right = [&](int xr, int yy, int rh) { const int d = std::min(rh - 8, 40); NoData(c, a, xr - d, yy + (rh - d) / 2, d); };
    const int lx = x + pad;
    const int lw = wide ? (w - 2 * pad) * 46 / 100 : w - 2 * pad;
    int yy = y + pad;
    CardHeader(c, s, a, e, lx, yy, lw, hh);
    yy += hh + 4;
    const int aw = std::min(int(a.regular->Measure(LibraLabel(s, "Resistance", "Affinities"), lp)) + 30, lw / 2);
    const int as = std::min(ah - 12, 64), an_w = int(e.affinities.size()) * (as + as * 9 / 32 + 8) - 8;
    // (a wide card has room under its left side: affinities that do not fit on one row take it, as a second one)
    if (wide && an_w > lw - aw - 8) ah = u * 23 / 10;
    LibraRow(c, a, LibraLabel(s, "Resistance", "Affinities"), lx, yy, lw, ah, true, aw, lp);
    AffinityIcons(c, a, e, lx + aw, yy + 4, lw - aw - 8, ah - 8, as, vp);
    yy += ah;
    const int xr = lx + lw - 12;
    {
        const int hl = std::max(int(a.regular->Measure(LibraLabel(s, "HP", "HP"), lp)) + 34, lw / 5);
        LibraRow(c, a, LibraLabel(s, "HP", "HP"), lx, yy, lw, u, false, hl, lp);
        HpUnits(c, a, e, lx + hl, yy + 3, xr + 10 - lx - hl, u - 6, an);
        yy += u;
        LibraRow(c, a, LibraLabel(s, "Race", "Type"), lx, yy, lw, u, true, lw / 3, lp);
        if (an) value_right(e.race > 0 ? LibraLabel(s, "race" + std::to_string(e.race), "-") : "-", xr, yy, u, lw / 2); else unknown_right(xr, yy, u);
        yy += u;
    }
    const std::string rl = LibraLabel(s, "Condition.Invalid", "Resistances");
    const int rlw = int(a.regular->Measure(rl, lp)) + 30;
    LibraRow(c, a, rl, lx, yy, lw, u, !wide, rlw, lp);
    if (an) ImmuneIcons(c, a, e, xr, lx + rlw, yy + u / 2, u - 6, std::min(u - 10, 44)); else unknown_right(xr, yy, u);
    yy += u;
    // Traits, then the items: on the right of a wide card, below in a narrow one
    int rx = lx, rw = lw;
    if (wide) rx = lx + lw + 16, rw = x + w - pad - rx, yy = y + pad;
    else yy += 6;
    const int rh = wide ? (y + h - pad - yy - 8) / 8 : (y + h - pad - yy - 8) / 8;
    const int labw = std::min(int(rw * 0.34f), 200), vx = rx + labw;
    static const char* kTraitKey[4] = {"Characteristic.1", "Characteristic.2", "Characteristic.3", "Characteristic.4"};
    static const char* kTraitName[4] = {"Trait 1", "Trait 2", "Trait 3", "Trait 4"};
    const float rp = std::clamp(rh * 0.5f, 17.f, 26.f);
    const int nd = std::min(rh - 8, 34);
    for (int i = 0; i < 4; ++i, yy += rh) {
        LibraRow(c, a, LibraLabel(s, kTraitKey[i], kTraitName[i]), rx, yy, rw, rh, i % 2 == 0, labw - 8, rp);
        const std::string t = size_t(i) < e.traits.size() ? Txt(e.traits[size_t(i)]) : "";
        if (i > 0 && !an) NoData(c, a, vx, yy + (rh - nd) / 2, nd);
        else c.Text(*a.regular, t.empty() ? "-" : t, vx, yy + rh / 2 + rp * 0.36f, rp, kInk, Align::Left, float(rx + rw - vx - 8), kShadow);
    }
    c.Fill(rx, yy + 3, rw, 2, C(0x50FFFFFF));
    yy += 8;
    struct ItemRow { const char* key; const char* fallback; int id; };
    const ItemRow items[4] = {{"NormalDrop", "Items Dropped", e.drop}, {"RareDrop", "Rare Drop", e.rare_drop},
                              {"NormalSteal", "Stealable Items", e.steal}, {"RareSteal", "Rare Stealable", e.rare_steal}};
    for (int i = 0; i < 4; ++i, yy += rh) {
        LibraRow(c, a, LibraLabel(s, items[i].key, items[i].fallback), rx, yy, rw, rh, i % 2 == 0, labw - 8, rp);
        if (!an) NoData(c, a, vx, yy + (rh - nd) / 2, nd);
        else if (items[i].id < 0) c.Text(*a.regular, "-", vx, yy + rh / 2 + rp * 0.36f, rp, kInk);
        else {
            int tx = vx;
            if (const Image* ic = a.image(ItemIcon(items[i].id))) c.BlitFit(*ic, vx, yy + (rh - nd) / 2, nd, nd), tx += nd + 8;
            c.Text(*a.regular, ItemName(a, items[i].id), tx, yy + rh / 2 + rp * 0.36f, rp, kInk, Align::Left, float(rx + rw - tx - 8), kShadow);
        }
    }
    if (e.alive == 0) c.Fill(x, y, w, h, C(0x90000000));  // all of that kind are down
}

// Two or more kinds: every one at once. Two or three as wide cards one above the other; four or more in two columns
void LibraCards(Canvas& c, const GameState& s, const Art& a) {
    const int n = std::min<int>(int(s.enemies.size()), 8), top = kHeaderH + 14, bottom = kH - 12, gap = 10;
    if (n <= 3) {
        const int h = (bottom - top - gap * (n - 1)) / n;
        for (int i = 0; i < n; ++i) LibraCard(c, s, a, s.enemies[size_t(i)], 20, top + i * (h + gap), kW - 40, h, true);
        return;
    }
    const int rows = (n + 1) / 2, w = (kW - 40 - gap) / 2, h = (bottom - top - gap * (rows - 1)) / rows;
    for (int i = 0; i < n; ++i) LibraCard(c, s, a, s.enemies[size_t(i)], 20 + (i % 2) * (w + gap), top + (i / 2) * (h + gap), w, h, false);
}



void Libra(Canvas& c, const GameState& s, const View& v, const Art& a) {
    if (s.enemies.empty()) {
        Panel(c, a, 200, 420, kW - 400, 160);
        c.Text(*a.title, "No enemies", kW / 2, 494, 40, kInk, Align::Center, 0, kShadow);
        c.Text(*a.regular, "They show here once the battle's units are read.", kW / 2, 544, 26, kInkDim, Align::Center);
        return;
    }
    (void)v;
    if (s.enemies.size() > 1) { LibraCards(c, s, a); return; }
    // One kind: the game's Libra window as it is, with the room to spare
    const EnemyInfo& e = s.enemies[0];
    const bool an = e.analyzed;
    const int top = kHeaderH + 18;
    Panel(c, a, 30, top, kW - 60, kH - 14 - top);
    const int x0 = 50, x1 = kW - 50, lw = 720;  // the table's left block, and the whole width below it
    const int rr = 60, ah = 118, rh = 54;
    const float k = 1.f;                        // the reticle's scale
    int y = top + 18;
    // The name bar: name, then the level on the right
    c.GradientH(x0, y, lw, 54, C(0xF0000000), C(0x60000000));
    c.Text(*a.bold, EnemyName(a, e), x0 + 12, y + 39, 32, kInk, Align::Left, float(lw - 160), kShadow);
    c.Text(*a.regular, LibraLabel(s, "Level", "Lv.") + std::to_string(e.level), x0 + lw - 12, y + 39, 30, kInk, Align::Right, 0, kShadow);
    y += 60;
    // Affinities: each element the kind does not take normally, its resistance icon with the element in the corner ("?" until found out)
    LibraRow(c, a, LibraLabel(s, "Resistance", "Affinities"), x0, y, lw, ah, true);
    if (e.affinities.empty()) c.Text(*a.bold, "-", x0 + lw - 20, y + ah - 26, 30, kInkDim, Align::Right);
    else {
        const int lab = int(a.regular->Measure(LibraLabel(s, "Resistance", "Affinities"), 28)) + 34, n = int(e.affinities.size());
        const int step = std::min(84, (lw - 14 - lab) / n), sz = step * 64 / 84, badge = step * 38 / 84;  // (smaller when there are many)
        int ix = x0 + lw - 6 - n * step;
        for (const auto& f : e.affinities) {
            const int iy = y + ah - 10 - sz;
            if (const Image* ri = ResistIcon(a, f.resistance)) c.BlitFit(*ri, ix, iy, sz, sz);
            const int bx = ix + sz * 40 / 64, by = iy + sz / 2;
            if (!f.known) NoData(c, a, bx, by, badge);
            else if (const Image* ei = ElementIcon(a, f.element)) c.BlitFit(*ei, bx, by, badge, badge);
            ix += step;
        }
    }
    y += ah;
    // HP, type, the conditions it cannot be given
    LibraRow(c, a, LibraLabel(s, "HP", "HP"), x0, y, lw, rr, false);
    HpUnits(c, a, e, x0 + 160, y + 4, lw - 166, rr - 8, an);
    y += rr;
    LibraRow(c, a, LibraLabel(s, "Race", "Type"), x0, y, lw, rr, true);
    if (an) c.Text(*a.regular, e.race > 0 ? LibraLabel(s, "race" + std::to_string(e.race), "-") : "-", x0 + lw - 16, y + rr / 2 + 11, 30, kInk, Align::Right, float(lw / 2), kShadow);
    else NoData(c, a, x0 + lw - 16 - 40, y + rr / 2 - 20, 40);
    y += rr;
    LibraRow(c, a, LibraLabel(s, "Condition.Invalid", "Resistances"), x0, y, lw, rr, false);
    if (!an) NoData(c, a, x0 + lw - 16 - 40, y + rr / 2 - 20, 40);
    else ImmuneIcons(c, a, e, x0 + lw - 16, x0 + 240, y + rr / 2, rr - 4, 46);
    // The face in the Libra's reticle, beside the table
    {
        const float cx = (x0 + lw + x1) / 2.f, cy = top + 18 + (y + rr - top - 18) / 2.f - (an ? 0 : 14);
        const Rgba line = C(0xC0FFFFFF);
        c.Ring(cx, cy, 120 * k, 123 * k, line);
        c.Ring(cx, cy, 104 * k, 106 * k, C(0x90FFFFFF));
        const int t0 = int(110 * k), tl = int(40 * k);
        c.Fill(int(cx) - 1, int(cy) - t0 - tl, 2, tl, line), c.Fill(int(cx) - 1, int(cy) + t0, 2, tl, line);
        c.Fill(int(cx) - t0 - tl, int(cy) - 1, tl, 2, line), c.Fill(int(cx) + t0, int(cy) - 1, tl, 2, line);
        const int fd = int(160 * k);
        if (const Image* f = EnemyFace(a, e)) c.BlitFit(*f, int(cx) - fd / 2, int(cy) - fd / 2, fd, fd);
        if (!an) c.Text(*a.regular, "Not analyzed", cx, cy + t0 + tl + 26, 22, kInkDim, Align::Center);
    }
    y += rr + 14;
    c.Fill(x0, y, x1 - x0, 2, C(0x60FFFFFF));
    y += 6;
    // Traits: the first shows from the start, the others once Libra was used; "-" where the kind has none
    static const char* kTraitKey[4] = {"Characteristic.1", "Characteristic.2", "Characteristic.3", "Characteristic.4"};
    static const char* kTraitName[4] = {"Trait 1", "Trait 2", "Trait 3", "Trait 4"};
    const int vx = x0 + 210;
    for (int i = 0; i < 4; ++i, y += rh) {
        LibraRow(c, a, LibraLabel(s, kTraitKey[i], kTraitName[i]), x0, y, x1 - x0, rh, i % 2 == 0, 190);
        const std::string t = size_t(i) < e.traits.size() ? Txt(e.traits[size_t(i)]) : "";
        if (i > 0 && !an) NoData(c, a, vx, y + rh / 2 - 18, 36);
        else c.Text(*a.regular, t.empty() ? "-" : t, vx, y + rh / 2 + 10, 28, kInk, Align::Left, float(x1 - vx - 16), kShadow);
    }
    y += 10;
    c.Fill(x0, y, x1 - x0, 2, C(0x60FFFFFF));
    y += 6;
    struct ItemRow { const char* key; const char* fallback; int id; };
    const ItemRow items[4] = {{"NormalDrop", "Items Dropped", e.drop}, {"RareDrop", "Rare Drop", e.rare_drop},
                              {"NormalSteal", "Stealable Items", e.steal}, {"RareSteal", "Rare Stealable", e.rare_steal}};
    for (int i = 0; i < 4 && y + rh <= kH - 20; ++i, y += rh) {
        LibraRow(c, a, LibraLabel(s, items[i].key, items[i].fallback), x0, y, x1 - x0, rh, i % 2 == 0, 190);
        if (!an) NoData(c, a, vx, y + rh / 2 - 18, 36);
        else if (items[i].id < 0) c.Text(*a.regular, "-", vx, y + rh / 2 + 10, 28, kInk);
        else {
            int tx = vx;
            if (const Image* ic = a.image(ItemIcon(items[i].id))) c.BlitFit(*ic, vx, y + rh / 2 - 18, 36, 36), tx += 44;
            c.Text(*a.regular, ItemName(a, items[i].id), tx, y + rh / 2 + 10, 28, kInk, Align::Left, float(x1 - tx - 16), kShadow);
        }
    }
}

// The victory's Rewards: what the party gained (EXP, gil, AP); each member's EXP on its own curve (the part held before, the part the
// battle brought, the rest), its level and what the level up added; the Visions' AP and rank; the items found
void Rewards(Canvas& c, const GameState& s, const Art& a) {
    const BattleResult& r = s.result;
    const RewardsGeom geo = RewardsLayout(r);

    // the totals: three tiles
    const int ty = kHeaderH + 16, th = 100, tw = (kW - 60 - 2 * 16) / 3;
    struct Tile { const char* label; int value, bonus; std::string sub; };
    const Tile tiles[3] = {{"EXP", r.exp, r.bonus_exp, ""},
                           {"GIL", r.gil, r.bonus_gil, "Now " + Num(r.gil_before + r.gil)},
                           {"MRP", r.ap, r.bonus_ap, ""}};
    for (int i = 0; i < 3; ++i) {
        const int x = 30 + i * (tw + 16);
        c.Fill(x, ty, tw, th, C(0xE0142632));
        c.GradientV(x, ty, tw, th, C(0x50E6C36B), C(0x00E6C36B));
        c.Frame(x, ty, tw, th, 2, kGold);
        c.Text(*a.bold, tiles[i].label, x + 20, ty + 32, 24, kGold);
        if (tiles[i].bonus > 0) c.Text(*a.bold, "+" + Num(tiles[i].bonus) + " BONUS", x + tw - 16, ty + 32, 18, kGold, Align::Right);
        c.Text(*a.title, "+" + Num(tiles[i].value), x + tw / 2, ty + 76, 46, kInk, Align::Center, float(tw - 20), kShadow);
        if (!tiles[i].sub.empty()) c.Text(*a.regular, tiles[i].sub, x + tw / 2, ty + 96, 18, kInkDim, Align::Center);
    }

    // the party: a card each
    c.Text(*a.title, "Party", 34, geo.party_y - 22, 34, kInk, Align::Left, 0, kShadow);
    GlowLine(c, 30, geo.party_y - 8, kW - 60, kLine);
    int y = geo.party_y;
    const int ch = geo.card_h;
    for (const auto& u : r.units) {
        const bool up = u.level_after > u.level_before;
        Panel(c, a, 30, y, kW - 60, ch, up);
        if (const Image* art = a.image(Ui("Picture/Char/T_Chara_Button_" + std::to_string(u.id)))) {
            c.SetFadeH(250, 480);
            c.BlitFit(*art, 32, y + 2, 480, ch - 4, u.dead ? 0.45f : 1.f, true);
            c.SetFadeH(0, 0);
        }
        // the name, the level, what the level up added
        const int nx = 400;
        c.Text(*a.bold, UnitName(a, u.id), nx, y + 38, 34, u.dead ? kInkDim : kInk, Align::Left, 300, kShadow);
        if (u.dead) c.Text(*a.bold, "KO", nx + std::min(300.f, a.bold->Measure(UnitName(a, u.id), 34)) + 14, y + 36, 22, kFoe);
        const std::string lv = up ? "Lv " + std::to_string(u.level_before) + "  >  " + std::to_string(u.level_after) : "Lv " + std::to_string(u.level_after);
        c.Text(*a.regular, lv, nx, y + 68, 24, up ? kGold : kInkDim);
        if (up) {
            const int bx = nx + int(a.regular->Measure(lv, 24)) + 16, bw = int(a.bold->Measure("LEVEL UP", 18)) + 20;
            c.Fill(bx, y + 48, bw, 26, C(0xFFE6C36B));
            c.Text(*a.bold, "LEVEL UP", bx + bw / 2, y + 67, 18, C(0xFF14202A), Align::Center);
            const auto g = s.level_gains.find(u.id);
            if (g != s.level_gains.end()) c.Text(*a.regular, LevelUpGains(g->second, u.level_before, u.level_after, a), nx, y + 93, 20, kGold, Align::Left, 590);  // (to the rest's text)
        }
        // the EXP gained and its bar on the member's own curve (none without one)
        const int rx = 820, rw = kW - 60 - rx;
        c.Text(*a.title, "+" + Num(u.exp_after - u.exp_before) + " EXP", kW - 60, y + 38, 34, kInk, Align::Right, 0, kShadow);
        c.Text(*a.bold, "+" + Num(u.ap) + " MRP", rx, y + 38, 22, kInkDim);
        const auto curve = s.exp_curves.find(u.id);
        const RewardBar bar = RewardBarOf(u, curve == s.exp_curves.end() ? std::vector<int>{} : curve->second);
        if (bar.span > 0) {
            c.Fill(rx, y + 52, rw, 12, kMpBack);
            const int held = rw * bar.before / bar.span, got = rw * (bar.before + bar.gained) / bar.span - held;
            c.Fill(rx, y + 52, held, 12, kLine);
            c.Fill(rx + held, y + 52, got, 12, kGold);
            c.Frame(rx, y + 52, rw, 12, 1, C(0x60FFFFFF));
            c.Text(*a.regular, bar.text, kW - 60, y + 88, 20, kInkDim, Align::Right);
        }
        y += ch + 8;
    }

    // the visions: rows of three
    if (!r.visions.empty()) {
        c.Text(*a.title, "Visions", 34, geo.visions_y - 22, 34, kInk, Align::Left, 0, kShadow);
        GlowLine(c, 30, geo.visions_y - 8, kW - 60, kGold);
        const int cols = std::min<int>(3, int(r.visions.size())), vw = (kW - 60 - (cols - 1) * 16) / std::max(1, cols), vh = 70;
        for (size_t i = 0; i < r.visions.size() && i < 6; ++i) {
            const auto& w = r.visions[i];
            const int x = 30 + int(i % 3) * (vw + 16), vy = geo.visions_y + int(i / 3) * (vh + 8);
            const bool rank_up = w.rank_after > w.rank_before;
            c.Fill(x, vy, vw, vh, C(0xD0182430));
            c.Frame(x, vy, vw, vh, rank_up ? 2 : 1, rank_up ? kGold : C(0x80E6C36B));
            VisionBadge(c, a, w.id, x + 10, vy + 10, vh - 20);
            const int tx = x + vh + 2, tw2 = x + vw - 14 - tx;
            c.Text(*a.bold, ItemName(a, w.id), tx, vy + 30, 22, kGold, Align::Left, float(tw2 - 90));
            c.Text(*a.bold, "+" + Num(w.ap) + " MRP", x + vw - 14, vy + 30, 20, kInk, Align::Right);
            const std::string sub = rank_up ? "MR " + std::to_string(w.rank_before) + "  >  MR " + std::to_string(w.rank_after) + "  -  RANK UP"
                                            : UnitName(a, w.unit);
            c.Text(*a.regular, sub, tx, vy + 54, 18, rank_up ? kGold : kInkDim, Align::Left, float(tw2));
            const ExpLine rank = VisionRankBar(s, w);  // (its mastery, only when it agrees with the results)
            if (rank.span > 0) Bar(c, tx, vy + vh - 10, tw2, 5, rank.fill, rank.span, kGold, C(0xFF2A2210));
        }
    }

    // the items found: icon, name and count, flowing in rows
    y = geo.items_y;
    c.Text(*a.title, "Items", 34, y - 22, 34, kInk, Align::Left, 0, kShadow);
    GlowLine(c, 30, y - 8, kW - 60, kLine);
    if (r.items.empty()) {
        c.Text(*a.regular, "Nothing found this time", 34, y + 30, 24, kInkFaint);
        return;
    }
    int x = 30;
    for (size_t i = 0; i < r.items.size(); ++i) {
        const std::string name = ItemName(a, r.items[i].id), count = "x" + std::to_string(r.items[i].num);
        const int w = 52 + int(a.regular->Measure(name, 24)) + 12 + int(a.bold->Measure(count, 22)) + 18;
        if (x + w > kW - 30 && x > 30) x = 30, y += kRewardsItemH + 6;
        if (y + kRewardsItemH > kH - 6) {
            c.Text(*a.regular, "+" + std::to_string(r.items.size() - i) + " more", kW - 34, y - 18, 22, kInkDim, Align::Right);
            break;
        }
        c.Fill(x, y, w, kRewardsItemH, C(0xC0182430));
        if (const Image* ic = a.image(ItemIcon(r.items[i].id))) c.Blit(*ic, x + 6, y + 4, 36, 36);
        c.Text(*a.regular, name, x + 52, y + 31, 24, kInk);
        c.Text(*a.bold, count, x + w - 12, y + 31, 22, kGold, Align::Right);
        x += w + 10;
    }
}

// The victory's Report: the enemies defeated (face, name, count, NEW, base gil and EXP) with their sum beside the victory's totals, then
// the battle's own record per member (damage dealt and KOs approximate) and its time
void Report(Canvas& c, const GameState& s, const Art& a) {
    const BattleResult& r = s.result;
    const auto foes = ReportFoes(s);
    int y = kHeaderH + 16;
    c.Text(*a.title, "Enemies defeated", 34, y + 30, 34, kInk, Align::Left, 0, kShadow);
    if (!r.enemies_ok) c.Text(*a.regular, "(the battle's enemies)", kW - 34, y + 30, 20, kInkFaint, Align::Right);
    GlowLine(c, 30, y + 44, kW - 60, kFoe);
    y += 56;
    const int rh = 64, shown = std::min<int>(int(foes.size()), 6);
    for (int i = 0; i < shown; ++i) {
        const ReportFoe& f = foes[size_t(i)];
        c.Fill(30, y, kW - 60, rh - 6, C(0xC02A1A1C));
        BattleUnit face;
        face.enemy = true, face.id = f.id, face.face = f.face;
        if (const Image* im = TimelineFace(a, face)) c.BlitFit(*im, 38, y + 3, 52, 52);
        const std::string name = UnitName(a, f.id);
        c.Text(*a.bold, name, 104, y + 38, 28, kInk, Align::Left, 420, kShadow);
        float nx = 104 + std::min(420.f, a.bold->Measure(name, 28)) + 14;
        c.Text(*a.bold, "x" + std::to_string(f.count), nx, y + 38, 24, kGold);
        nx += a.bold->Measure("x" + std::to_string(f.count), 24) + 14;
        if (f.boss) nx += c.Text(*a.bold, "Boss", nx, y + 38, 20, kGold) + 12;
        if (f.fresh) {
            const int bw = int(a.bold->Measure("NEW", 18)) + 18;
            c.Fill(int(nx), y + 18, bw, 26, kGold);
            c.Text(*a.bold, "NEW", nx + bw / 2.f, y + 37, 18, C(0xFF14202A), Align::Center);
        }
        const std::string base = "Gil " + (f.gil >= 0 ? Num(f.gil) : "?") + "  ·  EXP " + (f.exp >= 0 ? Num(f.exp) : "?") + "  (base)";
        c.Text(*a.regular, base, kW - 48, y + 38, 22, kInkDim, Align::Right);
        y += rh;
    }
    if (int(foes.size()) > shown) c.Text(*a.regular, "+" + std::to_string(foes.size() - size_t(shown)) + " more", kW - 48, y + 22, 20, kInkDim, Align::Right), y += 30;
    if (foes.empty()) c.Text(*a.regular, "No enemy read", 34, y + 30, 24, kInkFaint), y += 44;

    // the base values against the victory's totals
    const auto [exp, gil] = BaseTotals(foes);
    auto sum = [](int v) { return v >= 0 ? Num(v) : std::string("?"); };
    c.Text(*a.bold, "Base  Gil " + sum(gil) + "  ·  EXP " + sum(exp), 34, y + 34, 24, kInk);
    c.Text(*a.bold, "Victory  Gil " + Num(r.gil) + "  ·  EXP " + Num(r.exp), kW - 48, y + 34, 24, kGold, Align::Right);
    y += 64;

    // the battle's own record
    const BattleStats& st = s.stats;
    c.Text(*a.title, "This battle", 34, y + 30, 34, kInk, Align::Left, 0, kShadow);
    std::string when;
    if (st.end_ms > st.start_ms) {
        const uint64_t secs = (st.end_ms - st.start_ms) / 1000;
        char buf[32];
        std::snprintf(buf, sizeof buf, "%d:%02d", int(secs / 60), int(secs % 60));
        when = std::string("Time ") + buf;
    }
    if (st.partial) when += (when.empty() ? "" : "  ·  ") + std::string("partial (joined under way)");
    c.Text(*a.regular, when, kW - 34, y + 30, 22, kInkDim, Align::Right);
    GlowLine(c, 30, y + 44, kW - 60, kLine);
    y += 60;
    static const char* const kCols[4] = {"Dealt (approx.)", "KOs (approx.)", "Taken", "Healed"};
    const int cx[4] = {520, 730, 920, 1100};
    for (int k = 0; k < 4; ++k) c.Text(*a.regular, kCols[k], cx[k], y + 20, 18, kInkFaint, Align::Right);
    y += 28;
    for (const auto& m : st.members) {
        if (y + 50 > kH - 8) break;
        c.Fill(30, y, kW - 60, 46, C(0xC0182C3A));
        c.Text(*a.bold, UnitName(a, m.id), 48, y + 32, 26, kInk, Align::Left, 300, kShadow);
        const int v[4] = {m.dealt, m.kos, m.taken, m.healed};
        for (int k = 0; k < 4; ++k) c.Text(*a.bold, Num(v[k]), cx[k], y + 32, 26, k < 2 ? kGold : kInk, Align::Right);
        y += 52;
    }
    if (st.members.empty()) c.Text(*a.regular, "Nothing was recorded for this battle", 34, y + 30, 24, kInkFaint);
}

} // namespace

std::vector<ItemStack> ItemsOf(const GameState& s, int cat) {
    std::vector<ItemStack> out;
    for (auto& i : s.inventory)
        if (i.num > 0 && Category(i.id) == cat) out.push_back(i);
    std::stable_sort(out.begin(), out.end(), [](const ItemStack& a, const ItemStack& b) { return a.id < b.id; });
    return out;
}

std::string ActionName(const Art& a, const ActionRef& r) {
    std::string n;
    const std::string id = std::to_string(r.id);
    if (r.cat == 2) return ItemName(a, r.id);
    if (r.cat == 1) n = a.text("ST_SkillName", "SkillName" + id);
    if (n.empty()) n = a.text("ST_CommandSkillName", "CommandSkillName" + id);
    if (n.empty() && r.cat == 0) n = a.text("ST_SkillName", "SkillName" + id);
    return n.empty() ? "#" + id : n;
}

static ActionRef DescribedAction(const BattleMenu& menu) {
    if (!menu.valid || !menu.open) return {};
    ActionRef selected;
    if (menu.state == 1 && !menu.path.empty()) selected = menu.path.back();
    else if (menu.state == 0 && menu.cursor >= 0 && menu.cursor < int(menu.entries.size())) {
        selected = menu.entries[size_t(menu.cursor)];
        if (!(selected == menu.focus)) return {};
    } else return {};
    return selected;
}

std::string ActionDescription(const Art& a, const GameState& s) {
    const ActionRef selected = DescribedAction(s.menu);
    if (selected.id <= 0) return {};
    if (selected.cat == 2) return ItemDesc(a, s, selected.id);
    if (selected.cat != 1 || selected.id < 1000) return {};
    const auto desc = a.text("ST_SkillDescription", "SkillDescription" + std::to_string(selected.id));
    const EffectParams* effects = s.effects ? Effects(s.effects->skills, selected.id) : nullptr;

    return desc == "None" ? "" : ResolveTokens(desc, effects);
}

std::string ActionDetails(const GameState& s) {
    const ActionRef selected = DescribedAction(s.menu);
    if (!s.skill_details || selected.cat != 1 || selected.id < 1000) return {};
    const auto it = s.skill_details->find(selected.id);
    if (it == s.skill_details->end()) return {};
    const SkillDetail& skill = it->second;

    // only values read from the table
    std::string line;
    auto append = [&](const std::string& part) {
        if (!line.empty()) line += " · ";
        line += part;
    };
    if (skill.cost >= 0) append("MP " + std::to_string(skill.cost));
    if (skill.power > 0) append("Power " + std::to_string(skill.power));
    if (skill.hits > 0) append("Hits " + std::to_string(skill.hits));
    if (skill.accuracy >= 0) append("Acc " + std::to_string(skill.accuracy));
    if (skill.critical >= 0) append("Crit " + std::to_string(skill.critical));
    if (skill.element > 0 && skill.element < 9) append(kElements[skill.element]);
    if (!skill.status.empty()) append(skill.status);

    return line;
}

BattleTap BattleHit(const GameState& s, int x, int y) {
    BattleTap t;
    if (!s.in_battle) return t;
    const Geom g = Layout(s);
    const BattleMenu& mn = s.menu;
    if (mn.valid) {
        if (In(x, y, g.bx - 8, g.by - 8, g.bw + 16, g.bh + 16)) return t.kind = BattleTap::kBack, t;
        if (mn.state == 2)
            for (size_t i = 0; i < mn.finish.size() && i < g.finish.size(); ++i) {
                const auto& sl = g.finish[i];
                if (mn.finish[i].enable && mn.finish[i].dir >= 0 && In(x, y, sl.x, sl.y, sl.w, sl.h)) return t.kind = BattleTap::kFinish, t.index = int(i), t;
            }
        if (mn.state == 0)
            for (int k = 0; k < g.rows * g.cols && g.first + k < int(mn.entries.size()); ++k) {
                const int col = k / g.rows, row = k % g.rows;
                if (In(x, y, g.lx + col * (g.colw_list + 16), g.ly + row * g.row_h, g.colw_list, g.row_h)) return t.kind = BattleTap::kEntry, t.index = g.first + k, t;
            }
    }
    for (auto& cd : g.cards) {
        if (mn.state != 1 && IsVision(s, s.battle[size_t(cd.unit)])) continue;  // a vision is only ever a target
        if (In(x, y, cd.x, cd.y - 4, cd.w, cd.h + 8)) return t.kind = BattleTap::kUnit, t.index = cd.unit, t;
    }
    return t;
}

int SlotType(int slot) { return SlotTypeOf(slot); }
int SlotItem(const UnitState& u, int slot) {
    if (slot == 0) return u.weapon;
    if (slot == 1) return u.armor;
    const size_t i = size_t(slot - 2);
    return i < u.accessories.size() ? u.accessories[i] : -1;
}

std::vector<int> EquipChoices(const GameState& s, const View& v) {
    std::vector<int> out;
    const int type = SlotTypeOf(v.eq_slot);
    for (auto& i : s.inventory) {
        if (i.num <= 0) continue;
        auto e = s.equipment.find(i.id);
        if (e != s.equipment.end() && e->second.type == type) out.push_back(i.id);
    }
    std::sort(out.begin(), out.end());
    out.erase(std::unique(out.begin(), out.end()), out.end());
    if (out.size() > 256) out.resize(256);
    return out;
}

std::vector<const UnitState*> UseTargets(const GameState& s) {
    std::vector<const UnitState*> out;
    for (int id : s.party)
        for (auto& u : s.units)
            if (u.id == id && out.size() < 4) out.push_back(&u);
    return out;
}

bool UseTargetOk(const UnitState& u, const ConsumableInfo& c, const char** why) {
    auto no = [&](const char* w) { if (why) *why = w; return false; };
    if (!c.field) return no("Battle only");
    const bool ko = u.hp <= 0;
    if (c.kind == ConsumableInfo::kRevive) return ko ? true : no("Not KO");
    if (ko) return no("KO");
    if (c.kind == ConsumableInfo::kHp && u.max_hp > 0 && u.hp >= u.max_hp) return no("HP is full");
    if (c.kind == ConsumableInfo::kMp && u.max_mp > 0 && u.mp >= u.max_mp) return no("MP is full");
    return true;
}

ItemsTap ItemsHit(const GameState& s, const View& v, int x, int y) {
    ItemsTap t;
    if (v.item_cat == 0) {
        const auto members = UseTargets(s);
        const auto boxes = UseCards(members.size());
        for (size_t i = 0; i < boxes.size(); ++i)
            if (In(x, y, boxes[i].x, boxes[i].y, boxes[i].w, boxes[i].h)) return t.kind = ItemsTap::kTarget, t.id = members[i]->id, t;
        return t;
    }
    if (v.item_cat == kVisionsCat) {
        const VisChips g = ChipsOf(s);
        if (!g.n) return t;
        if (In(x, y, 30, kEqChipY, kVisAllW, kEqChipH)) return t.kind = ItemsTap::kAllVisions, t;
        for (int i = 0; i < g.n; ++i)
            if (In(x, y, g.x(i), kEqChipY, g.w, kEqChipH)) return t.kind = ItemsTap::kMember, t.index = i, t;
        const int id = VisionShown(s, v);
        if (!v.vis_all && id > 0 && In(x, y, kVisButtonX - 14, kVisButtonY - 14, kVisButtonW + 28, kVisButtonH + 28)) t.kind = ItemsTap::kWearVision, t.id = id;
        if (!v.vis_all && id > 0 && In(x, y, kVisTabX, kVisTabY - 16, 2 * kVisTabW, kVisTabH + 22)) t.kind = ItemsTap::kVisionTab, t.index = (x - kVisTabX) / kVisTabW;
        return t;
    }
    if (v.item_cat == 1) {
        const auto roster = Roster(s);
        const int n = std::min<int>(int(roster.size()), 8);
        if (!n) return t;
        const int gap = 10, cw = std::min(300, (kW - 60 - gap * (n - 1)) / n);
        if (y >= kEqChipY && y < kEqChipY + kEqChipH) {
            for (int i = 0; i < n; ++i)
                if (x >= 30 + i * (cw + gap) && x < 30 + i * (cw + gap) + cw) return t.kind = ItemsTap::kMember, t.index = i, t;
            return t;
        }
        if (x >= 30 && x < 30 + kEqSlotW && y >= kEqSlotY && y < kEqSlotY + 4 * kEqSlotH) return t.kind = ItemsTap::kSlot, t.index = (y - kEqSlotY) / kEqSlotH, t;
    }
    return t;
}

ItemsTap ItemRowTap(const GameState& s, const View& v, int row) {
    ItemsTap t;
    if (v.tab != kTabItems || row < 0) return t;
    if (v.item_cat == kVisionsCat) {
        if (row < int(s.visions.size())) t.kind = ItemsTap::kVision, t.id = s.visions[size_t(row)].id;
        return t;
    }
    if (v.item_cat != 1) {
        if (row < int(ItemsOf(s, v.item_cat).size())) t.kind = ItemsTap::kRow, t.index = row;
        return t;
    }
    const UnitState* u = EquipMember(s, v);
    const auto rows = u ? EquipRows(s, v, *u) : std::vector<int>();
    if (row >= int(rows.size())) return t;
    if (rows[size_t(row)] < 0) t.kind = ItemsTap::kRemove;
    else t.kind = ItemsTap::kChoice, t.id = rows[size_t(row)];

    return t;
}

std::vector<std::string> ItemRowKeys(const GameState& s, const View& v) {
    std::vector<std::string> keys;

    // the visions the player has: the member's rank on each, and who wears it; All Visions: every member's rank
    if (v.item_cat == kVisionsCat) {
        const UnitState* u = EquipMember(s, v);
        if (!u) return keys;
        const int shown = VisionShown(s, v);
        const std::string ready = std::to_string(bool(s.vision_table));
        const auto roster = Roster(s);
        for (const OwnedVision& w : s.visions) {
            const UnitState* by = WearerOf(s, w.id);
            std::string key = std::string(v.vis_all ? "ir:a:" : "ir:v:") + std::to_string(w.id == shown) + ":" + ready + ":" + std::to_string(w.id) + ":" +
                              std::to_string(w.awakening) + ":" + std::to_string(by ? by->id : 0);
            for (int i = 0; i < std::min<int>(int(roster.size()), 8); ++i)
                if (const UnitState& m = *roster[size_t(i)]; v.vis_all || &m == u)
                    key += ":" + std::to_string(m.id) + ":" + std::to_string(MasteryOf(s, w.id, m.id).points);
            keys.push_back(key);
        }
        return keys;
    }

    // Items, Key Items, Artifacts: an item each (Items: what it restores, for its tag), its stripe, chosen or not
    if (v.item_cat != 1) {
        const auto items = ItemsOf(s, v.item_cat);
        for (size_t i = 0; i < items.size(); ++i) {
            const ItemStack& it = items[i];
            std::string key = std::string("ir:") + (v.item_cat == 0 ? "u:" : "l:") + std::to_string(i % 2) + ":" + std::to_string(int(i) == v.item_sel) + ":";
            if (v.item_cat == 0) {
                const ConsumableInfo ci = InfoOf(s, it.id);
                key += std::to_string(ci.field) + ":" + std::to_string(ci.kind) + ":" + std::to_string(ci.party) + ":";
            }
            keys.push_back(key + std::to_string(it.num) + ":" + std::to_string(it.id));
        }
        return keys;
    }

    // the Equipment's choices: dim until the game answers (or while it takes no change), the worn piece, who else wears it
    const UnitState* u = EquipMember(s, v);
    if (!u) return keys;
    const int now_id = SlotItem(*u, v.eq_slot);
    const bool dim = v.act != View::kActNow || !v.wearable_known, known = !s.equipment.empty() && s.effects;
    for (int id : EquipRows(s, v, *u)) {
        int other = 0;
        for (auto& m : s.units) {
            if (m.id == u->id || m.join != 0 || id < 0) continue;
            bool on = m.weapon == id || m.armor == id;
            for (int x : m.accessories) on = on || x == id;
            if (on) { other = m.id; break; }
        }
        keys.push_back("ir:e:" + std::to_string(dim) + ":" + std::to_string(known) + ":" + std::to_string(now_id) + ":" + std::to_string(other) + ":" + std::to_string(id));
    }

    return keys;
}

Canvas ItemRowPicture(const std::string& key, const GameState& s, const Art& a) {
    int n[7] = {};

    // a vision: its face, name and stars, then the member's rank, or in All Visions every member's under their chip
    const bool all = key.rfind("ir:a:", 0) == 0;
    if (all || key.rfind("ir:v:", 0) == 0) {
        Canvas c(all ? kItemListW : kVisRowW, all ? kVisAllRowH : kVisRowH);
        std::vector<int> f;
        for (size_t at = 5; at < key.size();) {
            f.push_back(std::atoi(key.c_str() + at));
            const size_t next = key.find(':', at);
            at = next == std::string::npos ? key.size() : next + 1;
        }
        if (f.size() < 7) return c;
        const int id = f[2], by = f[4], h = c.h() - 6;
        RowBack(c, a, 0, 0, c.w(), h, f[0] != 0 && !all, 0);
        VisionBadge(c, a, id, 10, (h - 64) / 2, 64);
        const int tx = 86;
        auto face = [&](int unit, int x, int y, int d) {
            if (const Image* im = a.image(Ui("Icon/Unit_Face_Timeline/ICON_UnitFace_unit" + std::to_string(unit)))) {
                c.Disc(x + d * .5f, y + d * .5f, d * .5f + 2, kGold);
                c.BlitFit(*im, x, y, d, d);
            }
        };
        if (!all) {
            const MasterySpot m = MasteryOf(s, id, f[5]);
            const bool mine = by == f[5];
            if (by) face(by, kVisRowW - 62, 10, 44);
            c.Text(*a.bold, ItemName(a, id), float(tx), 36, 27, mine ? kGold : kInk, Align::Left, float(kVisRowW - 72 - tx - (by ? 8 : -56)), kShadow);
            Stars(c, a, AwakeningLevel(s, id), tx, 48, 24);
            const int mx = tx + 94;
            c.Text(*a.bold, MasteryLabel(m), float(mx), 70, 23, m.points > 0 ? kGold : f[0] ? kInkDim : kInkFaint);
            MasteryBar(c, m, mx + 84, 58, kVisRowW - 18 - (mx + 84) - (by ? 60 : 0), 8);
            return c;
        }
        c.Text(*a.bold, ItemName(a, id), float(tx), 32, 25, kInk, Align::Left, float(kVisAllW - tx - 4), kShadow);
        Stars(c, a, AwakeningLevel(s, id), tx, 42, 22);
        const VisChips g = ChipsOf(s);
        for (int i = 0; i < g.n && size_t(6 + 2 * i) < f.size(); ++i) {
            const int x = g.x(i) - 30, unit = f[size_t(5 + 2 * i)];
            const MasterySpot m = MasteryOf(s, id, unit);
            if (unit == by) c.Fill(x, 4, g.w, h - 8, C(0x60302A18)), c.Frame(x, 4, g.w, h - 8, 2, kGold);
            const bool top = m.rank >= 0 && m.next < 0;
            c.Text(*a.bold, MasteryLabel(m), float(x + g.w / 2), 40, 24, top ? kGold : m.points > 0 ? kInk : kInkFaint, Align::Center, float(g.w - 6));
            if (m.points > 0) MasteryBar(c, m, x + 12, 52, g.w - 24, 7);
        }
        return c;
    }

    // Items, Key Items, Artifacts: the row as the list drew it, its icon, name, count (Items: dim when not for the map, its tag)
    const bool use = key.rfind("ir:u:", 0) == 0;
    if (use || key.rfind("ir:l:", 0) == 0) {
        Canvas c(kItemListW, kItemRowH);
        const int got = use ? std::sscanf(key.c_str() + 5, "%d:%d:%d:%d:%d:%d:%d", &n[0], &n[1], &n[2], &n[3], &n[4], &n[5], &n[6])
                            : std::sscanf(key.c_str() + 5, "%d:%d:%d:%d", &n[0], &n[1], &n[5], &n[6]);
        if (got != (use ? 7 : 4)) return c;
        ConsumableInfo ci;
        ci.field = use ? n[2] != 0 : true, ci.kind = n[3], ci.party = n[4] != 0;
        const int id = n[6], right = kItemListW - 20;
        RowBack(c, a, 0, 0, kItemListW, kItemRowH - 6, n[1] != 0, n[0]);
        if (const Image* ic = a.image(ItemIcon(id, &s))) c.Blit(*ic, 16, 8, 62, 62, ci.field ? 1.f : .45f);
        const std::string qty = std::to_string(n[5]);
        const float qty_w = a.bold->Measure(qty, 38) + a.regular->Measure("x", 28) + 10;
        c.Text(*a.regular, "x", right - qty_w + 4, 52, 28, kInkDim);
        c.Text(*a.bold, qty, float(right), 54, 38, ci.field ? kInk : kInkDim, Align::Right);
        if (use) ItemTag(c, a, ci, right - qty_w - 18, 46);
        c.Text(*a.bold, ItemName(a, id), 98, 52, 36, ci.field ? kInk : kInkDim, Align::Left, float(right - qty_w - (use ? 160 : 24) - 98), kShadow);
        return c;
    }

    // the Equipment's choices: Remove, or a piece, who wears it, its stat changes against the worn one and what it does
    Canvas c(kEqRowW, kEqRowH);
    if (key.rfind("ir:e:", 0) != 0 || std::sscanf(key.c_str() + 5, "%d:%d:%d:%d:%d", &n[0], &n[1], &n[2], &n[3], &n[4]) != 5) return c;
    const float alpha = n[0] ? .5f : 1.f;
    const int now_id = n[2], other = n[3], id = n[4], x = 82;
    const bool worn = id == now_id;
    RowBack(c, a, 0, 0, kEqRowW, kEqRowH - 6, worn, 0);
    if (id < 0) {
        c.Text(*a.bold, "Remove", float(x), 62, 30, alpha < 1 ? kInkDim : kInk);
        c.Text(*a.regular, "Take off " + ItemName(a, now_id), float(kEqRowW - 20), 60, 22, kInkFaint, Align::Right, float(kEqRowW - 280));
        return c;
    }
    if (const Image* ic = a.image(ItemIcon(id, &s))) c.Blit(*ic, 14, 12, 54, 54, alpha);
    float right = float(kEqRowW - 20);
    if (worn) {
        right -= c.Text(*a.bold, "Equipped", right, 34, 22, kGold, Align::Right) + 10;
    } else if (other) {
        if (const Image* f = a.image(Ui("Icon/Unit_Face_Timeline/ICON_UnitFace_unit" + std::to_string(other)))) {
            c.Disc(right - 22, 37, 24, C(0xC0101E28));
            c.BlitFit(*f, int(right - 44), 15, 44, 44, alpha);
        }
        right -= 56;
    }
    c.Text(*a.bold, ItemName(a, id), float(x), 34, 28, alpha < 1 ? kInkDim : kInk, Align::Left, right - x - 8, kShadow);
    // its stat changes against what is worn (none for the worn piece, or a piece that changes nothing), then what it does in
    // the game's words: on the line below the changes, or on both lines when there are none
    const int changes = worn ? 0 : Deltas(c, s, a, now_id, id, x, 66, 4);
    const std::string d = ItemDesc(a, s, id);
    const float dw = float(kEqRowW - x - 20);
    if (changes) {
        c.Text(*a.regular, PlainText(d), float(x), 94, 20, kInkFaint, Align::Left, dw);
    } else {
        const auto lines = RichWrap(*a.regular, a, d.empty() ? (worn ? "" : "No stat change") : d, 20, dw);
        for (int i = 0; i < int(lines.size()) && i < 2; ++i)
            RichText(c, *a.regular, a, i == 1 && lines.size() > 2 ? WithEllipsis(lines[1]) : lines[size_t(i)], float(x), float(66 + 26 * i), 20, kInkFaint);
    }

    return c;
}

std::vector<const Quest*> QuestsOf(const GameState& s, int cat) {
    std::vector<const Quest*> out;
    for (auto& q : s.quests)
        if (q.prog >= 1 && (cat == 0 ? q.cat == 1 : q.cat >= 2)) out.push_back(&q);
    std::stable_sort(out.begin(), out.end(), [](const Quest* a, const Quest* b) {
        const bool da = a->prog == 3, db = b->prog == 3;
        if (da != db) return !da;                       // in progress first
        if (a->tracked != b->tracked) return a->tracked;  // the tracked one on top
        return da ? a->id > b->id : a->id < b->id;      // the newest completed first
    });
    return out;
}

QuestsTap QuestsHit(const GameState& s, const View& v, int x, int y) {
    QuestsTap t;
    if (y >= kQuestCatY - kTapPad && y < kQuestCatY + 76 + kTapPad) return t.kind = QuestsTap::kCat, t.index = x < kW / 2 ? 0 : 1, t;
    const auto list = QuestsOf(s, v.quest_cat);
    if (x >= 30 && x < 30 + kQuestListW && y >= kQuestListY && y < kQuestListY + kQuestRows * kQuestRowH) {
        const int idx = v.quest_scroll + (y - kQuestListY) / kQuestRowH;
        if (idx < int(list.size())) t.kind = QuestsTap::kRow, t.index = idx;
        return t;
    }
    if (x >= 30 + kQuestListW + 20 && y >= kQuestTrackY - kTapPad && y < kQuestTrackY + kQuestTrackH + kTapPad && v.quest_sel >= 0 && v.quest_sel < int(list.size())) {
        const Quest& q = *list[size_t(v.quest_sel)];
        if (q.can_track && q.prog != 3) t.kind = QuestsTap::kTrack;
    }
    return t;
}

std::vector<const UnitState*> Roster(const GameState& s) {
    std::vector<const UnitState*> out;
    for (int id : s.party)
        for (auto& u : s.units)
            if (u.id == id) out.push_back(&u);
    for (auto& u : s.units)
        if (u.join == 0 && std::find(s.party.begin(), s.party.end(), u.id) == s.party.end()) out.push_back(&u);
    return out;
}

Canvas VisionDoc(const GameState& s, int unit, int vision, int tab, const Art& a, int* text_h) {
    const int h = std::min(LayVisionDoc(nullptr, s, unit, vision, tab, a), kQuestStripMax * kQuestStripH);
    if (text_h) *text_h = h;
    Canvas c(kVisDocW, (h + kQuestStripH - 1) / kQuestStripH * kQuestStripH);
    LayVisionDoc(&c, s, unit, vision, tab, a);

    return c;
}

Canvas QuestDoc(const Quest& q, const Art& a, int* text_h) {
    const int h = std::min(LayQuestDoc(nullptr, q, a), kQuestStripMax * kQuestStripH);
    if (text_h) *text_h = h;
    Canvas c(kQuestDocW, (h + kQuestStripH - 1) / kQuestStripH * kQuestStripH);
    LayQuestDoc(&c, q, a);
    return c;
}

// ---- The Bestiary ----
constexpr const char* kNotRead = "Not readable yet";
namespace {
constexpr int kCardStatY = kDexY + 176, kCardStatStep = 42, kCardLootStep = 118;
constexpr int kCardPlaceStep = 26, kCardPlaceLines = 2;
constexpr int kCardDescriptionPx = 23, kCardDescriptionStep = 28, kCardDescriptionLines = 4, kCardDescriptionTop = 26;
constexpr int kCardLocationY = kCardStatY + 5 * kCardStatStep + 2 * kCardLootStep;
static_assert(kCardLocationY + kCardPlaceLines * kCardPlaceStep + kCardDescriptionTop +
              (kCardDescriptionLines - 1) * kCardDescriptionStep + 8 <= kTabBarY - 16);

void BestiaryLoot(Canvas& c, const Art& a, const GameState& s, const Drops& loot, const char* label, int x, int y, int w, bool known) {
    c.Text(*a.bold, label, x, y + 26, 24, kInkDim, Align::Left, 124, kShadow);
    for (int slot = 0; slot < 2; ++slot) {
        const int item = loot.item[slot];
        const int top = y + 54 * slot;
        const int left = x + 132;
        if (!known) {  // (Libra shows the items: until then, a "?" as the game's own window)
            c.Text(*a.regular, std::string(LootRarity(slot)) + " · ?", left, top + 32, 23, kInkFaint, Align::Left, w - 132);
        } else if (item > 0) {
            LootItem(c, a, s, item, left, top + 2, w - 132);
            const std::string detail = LootDetail(slot, loot.rate[slot], kNotRead);
            c.Text(*a.regular, detail, left + 60, top + 48, 23, slot == 1 ? kGold : kInkDim, Align::Left, w - 192);
        } else {
            const std::string detail = std::string(LootRarity(slot)) + " · " + (item == 0 ? "None" : kNotRead);
            c.Text(*a.regular, detail, left, top + 32, 23, kInkFaint, Align::Left, w - 132);
        }
    }
    GlowLine(c, x - 4, y + 110, w + 8, kLineDim);
}

void BestiaryTab(Canvas& c, const GameState& s, const View& v, const Art& a) {
    const auto& dex = s.bestiary;
    const int n = int(dex.size()), listh = kTabBarY - 16 - kDexY;
    Panel(c, a, kDexX, kDexListY - 8, kDexW, kDexListH + 16);  // (the host draws the rows over it, in its scroll region)
    if (!n) {
        c.Text(*a.bold, "No enemy met yet", kW / 2, 430, 40, kInkDim, Align::Center, kW - 120, kShadow);
        c.Text(*a.regular, "Enemies you fight are listed here.", kW / 2, 490, 28, kInkFaint, Align::Center, kW - 120, kShadow);
        return;
    }
    // a tab per sort, the one applied lit; under them the count
    for (int i = 0; i < kDexSortCount; ++i) {
        const int x = kDexX + i * kDexTabW;
        const bool on = i == v.dex_sort;
        c.Fill(x + 2, kDexTabY, kDexTabW - 4, kDexTabH, on ? C(0xE02A5568) : C(0xA0142836));
        c.Frame(x + 2, kDexTabY, kDexTabW - 4, kDexTabH, 2, on ? kGold : kLineDim);
        if (on) c.Fill(x + 14, kDexTabY + kDexTabH - 6, kDexTabW - 28, 3, kGold);
        if (!on) {
            c.Text(*a.bold, kDexSortNames[i], x + kDexTabW / 2, kDexTabY + 47, 25, kInkDim, Align::Center, float(kDexTabW - 12), kShadow);
            continue;
        }

        // the applied one: its name, then an arrow for the key's way (up: A to Z, the lowest level first; Recent and Wins start down)
        c.Text(*a.bold, kDexSortNames[i], x + (kDexTabW - 20) / 2, kDexTabY + 47, 25, kInk, Align::Center, float(kDexTabW - 34), kShadow);
        const bool up = (i == kDexByName || i == kDexByLevel) != v.dex_reverse;
        const float ax = float(x + kDexTabW - 20), top = float(kDexTabY + 26), bottom = float(kDexTabY + 50);
        c.Fill(int(ax) - 1, int(top) + (up ? 8 : 0), 3, 16, kGold);
        if (up) c.Triangle(ax - 7, top + 9, ax + 8, top + 9, ax + 0.5f, top, kGold);
        else c.Triangle(ax - 7, bottom - 9, ax + 8, bottom - 9, ax + 0.5f, bottom, kGold);
    }
    // "Toggles :", then Races, Boss and Here, lit when on (Here dim while the map is not known)
    c.Text(*a.bold, "Toggles :", kDexX + 4, kDexInfoY + 47, 22, kInkDim, Align::Left, float(kDexToggleX[0] - kDexX - 8));
    for (int i = 0; i < 3; ++i) {
        const bool on = i ? v.dex_filters >> (i - 1) & 1 : v.dex_races, off = i == 2 && !DexHereKnown(s);
        const int x = kDexToggleX[i], w = kDexToggleW;
        c.Fill(x, kDexInfoY, w - 4, kDexInfoH, on && !off ? C(0xE02A5568) : C(0xA0142836));
        c.Frame(x, kDexInfoY, w - 4, kDexInfoH, 2, on && !off ? kGold : kLineDim);
        c.Text(*a.bold, kDexToggleNames[i], x + (w - 4) / 2, kDexInfoY + 47, 24, off ? kInkFaint : on ? kInk : kInkDim, Align::Center, float(w - 12));
    }
    const bool shown = std::any_of(dex.begin(), dex.end(), [&](const BestiaryEntry& e) { return !DexHiding(e, s, v.dex_filters); });
    if (!shown) c.Text(*a.regular, "No monster matches", kDexX + kDexW / 2, kDexListY + 80, 26, kInkFaint, Align::Center, kDexW - 40);

    // the card
    const int cx = kDexX + kDexW + 20, cw = kW - 30 - cx;
    Panel(c, a, cx, kDexY, cw, listh);
    const BestiaryEntry* sel = nullptr;
    for (auto& e : dex) if (e.id == v.dex_sel) sel = &e;
    if (!sel) {
        c.Text(*a.regular, "Tap an enemy for its card", cx + cw / 2, kDexY + listh / 2, 28, kInkFaint, Align::Center, float(cw - 40), kShadow);
        return;
    }
    BattleUnit face;
    face.enemy = true, face.id = sel->id, face.face = sel->face;
    if (const Image* f = TimelineFace(a, face)) c.BlitFit(*f, cx + 24, kDexY + 24, 120, 120, 1.f);
    c.Text(*a.title, UnitName(a, sel->id), cx + 164, kDexY + 84, 44, kInk, Align::Left, float(cw - 190), kShadow);
    if (sel->boss) c.Text(*a.bold, "Boss", cx + 164, kDexY + 124, 26, kGold);
    // pairing short stats leaves room for item rows without reducing the type size
    const int left = cx + 28, width = cw - 56, half = width / 2;
    const auto stats = BestiaryCard(*sel, s);
    const bool scanned = Scanned(s, sel->id);
    int y = kCardStatY;
    auto stat = [&](int index, int x, int w) {
        const auto& [label, value] = stats[size_t(index)];
        const Rgba ink = value != "-" && value != "?" && value != kNotRead && Revealed(value) ? kInk : kInkFaint;
        const int label_w = index >= 6 ? 123 : 148;
        c.Text(*a.bold, label, x, y, 24, kInkDim, Align::Left, label_w, kShadow);
        c.Text(*a.regular, value, x + label_w + 4, y, 24, ink, Align::Left, w - label_w - 12, kShadow);
    };
    for (int i = 0; i < 8;) {
        const bool pair = i == 0 || i == 2 || i == 6;
        stat(i++, left, pair ? half : width);
        if (pair) stat(i++, left + half, half);
        GlowLine(c, left - 4, y + 12, width + 8, kLineDim);
        y += kCardStatStep;
    }

    BestiaryLoot(c, a, s, sel->drops, "Drops", left, y - 20, width, scanned);
    y += kCardLootStep;
    BestiaryLoot(c, a, s, sel->steal, "Steal", left, y - 20, width, scanned);
    y += kCardLootStep;
    if (stats.size() > 8) {
        const auto& [label, value] = stats.back();
        c.Text(*a.bold, label, left, y, 24, kInkDim, Align::Left, 120);
        const auto lines = Wrap(*a.regular, value, 23, width - 132);
        const int shown = std::min<int>(kCardPlaceLines, int(lines.size()));
        for (int i = 0; i < shown; ++i)
            c.Text(*a.regular, lines[size_t(i)], left + 132, y + kCardPlaceStep * i, 23, kInk, Align::Left, width - 132);
        y += kCardPlaceStep * shown;
    }

    const auto description = BestiaryDescription(*sel, a, width);
    if (!description.empty()) {
        GlowLine(c, left - 4, y + 2, width + 8, kLineDim);
        for (size_t i = 0; i < description.size(); ++i) {
            const int baseline = y + kCardDescriptionTop + kCardDescriptionStep * int(i);
            const RichLine& line = description[i];
            const bool long_word = RichWidth(*a.regular, a, line, kCardDescriptionPx) > width;
            if (long_word) {
                const int mark = int(std::ceil(a.regular->Measure(" ...", kCardDescriptionPx)));
                c.SetClip(left, y + 4, width - mark, kTabBarY - 16 - y - 4);
            }
            RichText(c, *a.regular, a, line, left, baseline, kCardDescriptionPx, kInk);
            if (long_word) {
                c.ResetClip();
                c.Text(*a.regular, "...", left + width, baseline, kCardDescriptionPx, kInk, Align::Right);
            }
        }
    }
}
} // namespace

std::vector<std::vector<RichRun>> BestiaryDescription(const BestiaryEntry& e, const Art& a, int width) {
    std::string description = e.description;
    if (description.empty() && !e.description_src.empty() && a.source_text)
        description = a.source_text(e.description_ns, e.description_src);
    if (description.empty()) return {};

    description = ResolveTokens(description, nullptr);
    if (PlainText(description).find_first_not_of(" \t\r\n") == std::string::npos) return {};
    const float max_width = width - a.regular->Measure(" ...", kCardDescriptionPx);
    auto lines = RichWrap(*a.regular, a, description, kCardDescriptionPx, max_width);
    if (lines.size() > kCardDescriptionLines) {
        lines.resize(kCardDescriptionLines);
        lines.back() = WithEllipsis(std::move(lines.back()));
    }

    return lines;
}

std::vector<std::pair<std::string, std::string>> BestiaryCard(const BestiaryEntry& e, const GameState& s) {
    const bool scanned = Scanned(s, e.id);
    auto num = [](int x) { return x > 0 ? std::to_string(x) : std::string("-"); };
    // the exact value (the battle's, or the table's on Normal), else the table's base value under its own label (0 a value for
    // MP and break; the labels fit the card's 148 px label column)
    auto point = [](const char* label, const char* base_label, int exact, int base, int least) {
        return exact >= least ? std::make_pair(std::string(label), std::to_string(exact))
             : base >= least ? std::make_pair(std::string(base_label), std::to_string(base)) : std::make_pair(std::string(label), std::string("-"));
    };

    std::vector<std::pair<std::string, std::string>> rows{{"Level", num(e.level)},
            point("HP", "HP (base)", e.max_hp, e.base_hp, 1),
            point("MP", "MP (base)", e.max_mp, e.base_mp, 0),
            point("Break gauge", "Break (base)", e.max_bp, e.base_bp, 0),
            {"Defeated", e.defeats >= 0 ? std::to_string(e.defeats) : "-"},
            {"Affinities", AffinityLine(e.aff, s, e.id)},
            {"Gil (base)", e.gil >= 0 ? Num(e.gil) : kNotRead},  // (the unit table's: the difficulty's and bonuses' effect not known)
            {"EXP (base)", e.exp >= 0 ? Num(e.exp) : kNotRead}};
    // what the game's Libra shows, once the monster is scanned (the break gauge shows in any battle)
    if (!scanned) rows[1].second = rows[2].second = "?";
    std::string places;
    for (const auto& [id, name] : e.locations) {
        if (!places.empty()) places += " · ";
        places += name.empty() ? "#" + std::to_string(id) : name;
    }
    if (!places.empty()) rows.emplace_back("Seen in", std::move(places));

    return rows;
}

std::vector<BestiaryEntry> GroupBestiary(std::vector<BestiaryEntry> list) {
    auto group = [](const BestiaryEntry& e) { return e.race.value > 0 ? e.race.value : 256; };  // ("Other" last: eRace is one byte)
    std::stable_sort(list.begin(), list.end(), [&](const BestiaryEntry& a, const BestiaryEntry& b) { return group(a) < group(b); });

    return list;
}

std::vector<BestiaryEntry> SortBestiary(std::vector<BestiaryEntry> list, const View& v, const Art& a) {
    // each entry's key in its first way (the last battle, A to Z, the lowest level, the most wins), and whether it is known
    const int sort = v.dex_sort;
    std::map<int, std::string> names;
    if (sort == kDexByName)
        for (const BestiaryEntry& e : list) names[e.id] = a.text("ST_UnitName", "UnitName" + std::to_string(e.id));
    auto known = [&](const BestiaryEntry& e) {
        return sort == kDexByName ? !names[e.id].empty() : sort == kDexByLevel ? e.level > 0 : sort == kDexByWins ? e.defeats >= 0 : e.recent > 0;
    };
    auto before = [&](const BestiaryEntry& x, const BestiaryEntry& y) {
        if (sort == kDexByName) return names[x.id] < names[y.id];
        if (sort == kDexByLevel) return x.level < y.level;
        if (sort == kDexByWins) return x.defeats > y.defeats;
        return x.recent > y.recent;
    };

    // known first, in the view's way; equal keys and unknown values keep their order (the order met, or the save's)
    if (sort < 0 || sort >= kDexSortCount) return list;
    std::stable_sort(list.begin(), list.end(), [&](const BestiaryEntry& x, const BestiaryEntry& y) {
        if (known(x) != known(y)) return known(x);
        if (!known(x)) return false;
        return v.dex_reverse ? before(y, x) : before(x, y);
    });

    return list;
}

std::vector<BestiaryEntry> DexOrder(std::vector<BestiaryEntry> list, const View& v, const Art& a) {
    list = SortBestiary(std::move(list), v, a);
    if (!v.dex_races) return list;

    // the bosses first, then the groups by race (the order within each kept)
    std::stable_sort(list.begin(), list.end(), [](const BestiaryEntry& x, const BestiaryEntry& y) { return x.boss && !y.boss; });

    return GroupBestiary(std::move(list));
}

std::vector<DexRow> DexRows(const std::vector<BestiaryEntry>& dex) {
    std::vector<DexRow> rows;
    for (size_t i = 0; i < dex.size(); ++i) {
        if (i == 0 || dex[i].race.value != dex[i - 1].race.value) rows.push_back({int(i), true});
        rows.push_back({int(i), false});
    }

    return rows;
}

std::string RaceLabel(const Art& a, const Race& r) {
    if (r.name.empty()) return "Other";
    const std::string text = a.text("ST_UI_Libra", "UI_Libra_Race_" + r.name);

    return text.empty() || text == "None" ? r.name : text;
}

bool DexHereKnown(const GameState& s) { return s.map.valid && s.map.map_id > 0; }

int DexHiding(const BestiaryEntry& e, const GameState& s, int filters) {
    int hiding = 0;
    if (filters & kDexBoss && !e.boss) hiding |= kDexBoss;
    if (filters & kDexHere && DexHereKnown(s) && !e.locations.count(s.map.map_id)) hiding |= kDexHere;

    return hiding;
}

std::vector<DexRow> DexList(const GameState& s, const View& v) {
    std::vector<DexRow> rows;
    const BestiaryEntry* last = nullptr;
    for (size_t i = 0; i < s.bestiary.size(); ++i) {
        const BestiaryEntry& e = s.bestiary[i];
        if (DexHiding(e, s, v.dex_filters)) continue;
        if (!v.dex_races) {  // (one list: no header, nothing folded)
            rows.push_back({int(i), false});
            continue;
        }
        if (!last || e.race.value != last->race.value) rows.push_back({int(i), true});
        if (std::find(v.dex_folded.begin(), v.dex_folded.end(), e.race.value) == v.dex_folded.end()) rows.push_back({int(i), false});
        last = &e;
    }

    return rows;
}

std::vector<Race> DexRaces(const GameState& s, const View& v) {
    std::vector<Race> races;
    for (const DexRow& r : DexList(s, v))
        if (r.header) races.push_back(s.bestiary[size_t(r.entry)].race);

    return races;
}

std::string RailKey(const Race& r, const View& v) {
    return "rl:" + std::to_string(r.value == v.dex_rail) + ":" + std::to_string(r.value) + ":" + r.name;
}

std::string RailLabel(const Art& a, const Race& r) {
    const std::string label = RaceLabel(a, r);
    if (label.size() <= 7 || r.name.empty()) return label;

    return r.name.substr(0, 4) + ".";
}

Canvas RailPicture(const std::string& key, const Art& a) {
    Canvas c(kDexRailW, kDexRailH);
    int lit = 0, value = 0;
    char name[64] = {};
    if (key.rfind("rl:", 0) != 0 || std::sscanf(key.c_str() + 3, "%d:%d:%63[^\n]", &lit, &value, name) < 2) return c;
    c.Fill(2, 2, kDexRailW - 4, kDexRailH - 6, lit ? C(0xE02A5568) : C(0xA0142836));
    c.Frame(2, 2, kDexRailW - 4, kDexRailH - 6, 2, lit ? kGold : kLineDim);
    c.Text(*a.bold, RailLabel(a, {value, name}), kDexRailW / 2, 48, 19, lit ? kInk : kGold, Align::Center, kDexRailW - 10);

    return c;
}

int DexEntryAt(const GameState& s, const View& v, int row) {
    const auto rows = DexList(s, v);
    const bool entry = row >= 0 && row < int(rows.size()) && !rows[size_t(row)].header;

    return entry ? rows[size_t(row)].entry : -1;
}

std::string DexRowKey(const GameState& s, const View& v, const DexRow& r) {
    const BestiaryEntry& e = s.bestiary[size_t(r.entry)];
    if (r.header) {
        const int members = int(std::count_if(s.bestiary.begin(), s.bestiary.end(), [&](const BestiaryEntry& o) {
            return o.race.value == e.race.value && !DexHiding(o, s, v.dex_filters);
        }));
        const bool folded = std::find(v.dex_folded.begin(), v.dex_folded.end(), e.race.value) != v.dex_folded.end();
        return "dx:h:" + std::to_string(folded) + ":" + std::to_string(members) + ":" + std::to_string(e.race.value) + ":" + e.race.name;
    }

    return "dx:e:" + std::to_string(!v.dex_races) + ":" + std::to_string(e.id == v.dex_sel) + ":" + std::to_string(e.boss) + ":" + std::to_string(e.level) + ":" +
           std::to_string(e.face) + ":" + std::to_string(e.id);
}

Canvas DexRowPicture(const std::string& key, const Art& a) {
    int n[5] = {}, wide = 0;
    char name[64] = {};
    const bool entry = key.rfind("dx:e:", 0) == 0 && std::sscanf(key.c_str() + 5, "%d:%d:%d:%d:%d:%d", &wide, &n[0], &n[1], &n[2], &n[3], &n[4]) == 6;
    Canvas c(wide ? kDexW : kDexListW, kDexRowH);
    const int x = 4, w = c.w() - 8;
    if (key.rfind("dx:h:", 0) == 0 && std::sscanf(key.c_str() + 5, "%d:%d:%d:%63[^\n]", &n[0], &n[1], &n[2], name) >= 3) {  // a header
        // ▼ open, ▶ folded; the group's name and how many it shows
        if (n[0]) c.Triangle(x + 8, 30, x + 8, 50, x + 24, 40, kGold);
        else c.Triangle(x + 6, 32, x + 26, 32, x + 16, 48, kGold);
        c.Text(*a.bold, RaceLabel(a, {n[2], name}), x + 36, 52, 30, kGold, Align::Left, float(w - 100), kShadow);
        c.Text(*a.regular, std::to_string(n[1]), x + w - 14, 52, 24, kInkFaint, Align::Right, 0, kShadow);
        GlowLine(c, x + 4, kDexRowH - 14, w - 8, kLineDim);
        return c;
    }
    if (!entry) return c;

    // an entry: chosen, boss, level, face, id
    const bool sel = n[0];
    if (sel) {
        c.Fill(x, 0, w, kDexRowH - 6, C(0xE02A5568));
        c.Frame(x, 0, w, kDexRowH - 6, 2, kLine);
    }
    BattleUnit face;
    face.enemy = true, face.id = n[4], face.face = n[3];
    if (const Image* f = TimelineFace(a, face)) c.BlitFit(*f, x + 8, 6, 60, 60, 1.f);
    c.Text(*a.bold, UnitName(a, n[4]), x + 80, 38, 28, sel ? kInk : kInkDim, Align::Left, float(w - 170), kShadow);
    if (n[2] > 0) c.Text(*a.regular, "Lv " + std::to_string(n[2]), x + w - 14, 38, 26, kInkFaint, Align::Right, 0, kShadow);
    if (n[1]) c.Text(*a.bold, "Boss", x + 80, 66, 20, kGold);

    return c;
}

int DexJumpTarget(const std::vector<DexRow>& rows, int row) {
    if (row < 0 || row >= int(rows.size())) return -1;
    int header = row;
    while (header > 0 && !rows[size_t(header)].header) --header;

    // the header too when the row fits below it in one view; then the view's last pixel, from the top (the list's end at most)
    const int top = (row - header + 1) * kDexRowH <= kDexListH ? header * kDexRowH : row * kDexRowH;

    return std::min(top + kDexListH - 1, int(rows.size()) * kDexRowH - 1);
}

void Background(Canvas& c) { c.Clear(kNavy); }

void ComposePage(Canvas& c, const GameState& s, const View& v, const Art& a) {
    g_icon_state = &s;
    Background(c);
    if (!s.in_game || !s.save_ok) {  // title screen, boot or loading: the game's logo until a game is loaded
        c.GradientV(0, 0, kW, kH, C(0x600A131B), C(0xB00A131B));
        const Image* emblem = a.image(Ui("Title/T_TitleLogoImageRGB"));
        const Image* text = a.image(Ui("Title/T_TitleLogoTextAdd"));
        const Image* line = a.image(Ui("Title/T_TitleLogoLineAdd"));
        if (emblem) c.BlitFit(*emblem, 170, 120, 900, 450);
        if (text) c.BlitFit(*text, 120, 560, 1000, 250);
        if (line) c.BlitFit(*line, 220, 790, 800, 26, 0.8f);
        if (!emblem && !text) c.Text(*a.title, "FINAL FANTASY RESONANCE", kW / 2, 520, 64, kInk, Align::Center);
        const std::string msg = s.status == "Unsupported game version" ? s.status : "Load a game to see your party";
        c.Text(*a.regular, msg, kW / 2, 900, 30, kInkDim, Align::Center, 0, kShadow);
        return;
    }
    Header(c, s, a, HeaderOf(s, v));
    if (v.tab == kTabDialog) { Dialog(c, s, a); TabBar(c, a, v.tab, v.map_ok); return; }
    if (v.tab == kTabBattle && s.in_battle && s.result.showing) {  // the battle is won: what it brought, or how it went
        ViewSwitch(c, a, kVictoryViews, kVictoryIcons, v.victory_view);
        if (v.victory_view == 1) Report(c, s, a);
        else Rewards(c, s, a);
        return;
    }
    if (v.tab == kTabBattle && s.in_battle && v.battle_view == 1) {
        ViewSwitch(c, a, kBattleViews, kBattleIcons, 1);
        TurnOrder(c, s, a);
        return;
    }
    if (v.tab == kTabBattle && s.in_battle && v.battle_view == 2) {
        ViewSwitch(c, a, kBattleViews, kBattleIcons, 2);
        Libra(c, s, v, a);
        return;
    }
    if (v.tab == kTabBattle && s.in_battle) ViewSwitch(c, a, kBattleViews, kBattleIcons, 0);
    switch (v.tab) {
    case kTabMap: Map(c, s, a); break;
    case kTabParty: {
        auto roster = Roster(s);
        if (v.member >= 0 && v.member < int(roster.size())) PartyDetail(c, s, a, *roster[size_t(v.member)]);
        else PartyList(c, s, v, a);
        break;
    }
    case kTabItems: Items(c, s, v, a); break;
    case kTabQuests: Quests(c, s, v, a); break;
    case kTabBestiary: BestiaryTab(c, s, v, a); break;
    default: Battle(c, s, a); return;  // a battle has the whole screen
    }
    TabBar(c, a, v.tab, v.map_ok);
}

} // namespace ffr
