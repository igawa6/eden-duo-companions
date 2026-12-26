// SPDX-License-Identifier: GPL-3.0-or-later
#include "ot1_pages.h"

#include <algorithm>
#include <bit>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <cstring>

namespace ot1 {

using ffr::Align;
using ffr::Canvas;
using ffr::Rgba;

namespace {
constexpr Rgba kCream{236, 226, 200, 255}, kDim{168, 158, 136, 255}, kGold{214, 180, 112, 255}, kTeal{112, 206, 190, 255}, kRed{226, 104, 84, 255};
constexpr Rgba kHpBar{206, 188, 140, 255}, kLowBar{214, 90, 70, 255}, kLine{190, 170, 125, 255}, kBright{255, 222, 150, 255};
constexpr float kLow = .35f;  // HP under this part of the maximum shows in red

// The character's code in the game's file names, by id
const char* const kCodes[9] = {"", "Rud", "Ali", "The", "Sha", "Mrg", "Gil", "Url", "Bal"};

Image Sharp(const Image& s, int w, int h) {  // pixel art scaled without smoothing
    Image o;
    if (!s.ok() || w <= 0 || h <= 0) return o;
    o.w = w, o.h = h, o.rgba.resize(size_t(w) * size_t(h) * 4);
    for (int y = 0; y < h; ++y)
        for (int x = 0; x < w; ++x)
            std::memcpy(&o.rgba[(size_t(y) * size_t(w) + size_t(x)) * 4], &s.rgba[(size_t(y * s.h / h) * size_t(s.w) + size_t(x * s.w / w)) * 4], 4);
    return o;
}
std::string Sentence(std::initializer_list<std::string> parts) {  // the parts that are not empty, with dots between
    std::string s;
    for (const std::string& p : parts)
        if (!p.empty()) s += (s.empty() ? "" : "  \xC2\xB7  ") + p;
    return s;
}
} // namespace

std::string Grouped(int n) {
    std::string s = std::to_string(n < 0 ? -int64_t(n) : int64_t(n));
    for (int i = int(s.size()) - 3; i > 0; i -= 3) s.insert(size_t(i), ",");
    return n < 0 ? "-" + s : s;
}
std::string Clock(int seconds) {
    char b[32];
    std::snprintf(b, sizeof b, "%d:%02d", seconds / 3600, seconds / 60 % 60);
    return b;
}

Painter::Painter(const GameFiles& files, const Data& data) : files_(files), data_(data) { face_.Load(files, "KS_Skech_B"); }

void Painter::Face::Load(const GameFiles& files, const std::string& name) {
    std::vector<uint8_t> b;
    if (!files.Read("UI/Font/" + name + ".ufont", b) || b.size() < 12) return;
    auto be16 = [&](size_t at) { return at + 2 <= b.size() ? int16_t(b[at] << 8 | b[at + 1]) : int16_t(0); };
    auto be32 = [&](size_t at) { return at + 4 <= b.size() ? uint32_t(b[at]) << 24 | uint32_t(b[at + 1]) << 16 | uint32_t(b[at + 2]) << 8 | b[at + 3] : 0u; };
    float em = 0, up = 0, down = 0;
    for (int i = 0, n = be16(4); i < n; ++i) {
        const size_t row = 12 + 16 * size_t(i), at = row + 16 <= b.size() ? be32(row + 8) : 0;
        if (!at) break;
        if (std::memcmp(&b[row], "head", 4) == 0) em = be16(at + 18);
        if (std::memcmp(&b[row], "hhea", 4) == 0) up = be16(at + 4), down = be16(at + 6);
    }
    if (em > 0 && up > down) scale = (up - down) / em, ascent = up / em;
    font.Load(std::move(b));
}

const Image& Painter::Art(const std::string& path) {
    auto it = art_.find(path);
    if (it != art_.end()) return it->second;
    Image& i = art_[path];
    if (!files_.ReadTexture("UI/" + path, i)) i = {};
    return i;
}
const Image& Painter::Tinted(const std::string& path, Rgba c) {
    char tint[16];
    std::snprintf(tint, sizeof tint, "#%02x%02x%02x", c.r, c.g, c.b);
    auto it = art_.find(path + tint);
    if (it != art_.end()) return it->second;
    Image i = Art(path);
    for (size_t k = 0; k + 3 < i.rgba.size(); k += 4) i.rgba[k] = c.r, i.rgba[k + 1] = c.g, i.rgba[k + 2] = c.b;
    return art_[path + tint] = std::move(i);
}

float Painter::Width(const std::string& s, float size) const { return face_.font.Measure(s, size * face_.scale); }
float Painter::Write(Canvas& c, float x, float top, const std::string& s, float size, Rgba color, Align a, float max_width) {
    return c.Text(face_.font, s, x, top + face_.ascent * size, size * face_.scale, color, a, max_width, {0, 0, 0, 190});
}
void Painter::Icon(Canvas& c, const Image& i, int x, int y, int w, int h, bool sharp, float alpha) {
    if (sharp) c.Blit(Sharp(i, w, h), x, y, w, h, alpha);
    else c.Blit(i, x, y, w, h, alpha);
}
void Painter::Rule(Canvas& c, int x, int y, int w, Rgba color) {  // a line that fades out at both ends
    for (int i = 0; i < w; ++i) {
        const float a = std::min(1.f, 4.f * float(std::min(i, w - i)) / float(w));
        c.Fill(x + i, y, 1, 1, {color.r, color.g, color.b, uint8_t(255 * a)});
        c.Fill(x + i, y + 1, 1, 1, {color.r, color.g, color.b, uint8_t(127 * a)});
    }
}
void Painter::Window(Canvas& c, int x, int y, int w, int h, float alpha) { c.NineSlice(Art("Common/Texture/UiTX_Common_window_00"), x, y, w, h, 16, 1, alpha); }
void Painter::Bar(Canvas& c, int x, int y, int w, float part, Rgba color) {
    c.Fill(x, y, w, 8, {0, 0, 0, 200});
    const int full = int(float(w) * std::clamp(part, 0.f, 1.f));
    if (part > 0) c.Fill(x, y, std::max(1, full), 6, color);
}

// The game's own record page background, darkened and out of focus, with dark corners.
void Painter::Background(Canvas& c) {
    if (black_) return c.Clear({0, 0, 0, 255});
    if (back_.empty()) {
        c.Clear({10, 9, 8, 255});
        const Image& s = Art("MainMenu/Texture/UiTX_MainMenu_RecordBackEff_Mult");
        if (s.ok()) {
            constexpr int sw = 62, sh = 54;  // averaged down to this, then drawn large: a soft blur
            Image small;
            small.w = sw, small.h = sh, small.rgba.assign(size_t(sw) * sh * 4, 255);
            for (int y = 0; y < sh; ++y)
                for (int x = 0; x < sw; ++x) {
                    const int x0 = x * s.w / sw, x1 = std::max(x0 + 1, (x + 1) * s.w / sw), y0 = y * s.h / sh, y1 = std::max(y0 + 1, (y + 1) * s.h / sh);
                    int64_t sum[3]{}, n = 0;
                    for (int j = y0; j < std::min(y1, s.h); ++j)
                        for (int i = x0; i < std::min(x1, s.w); ++i, ++n)
                            for (int k = 0; k < 3; ++k) sum[k] += s.rgba[(size_t(j) * size_t(s.w) + size_t(i)) * 4 + size_t(k)];
                    for (int k = 0; k < 3; ++k) small.rgba[(size_t(y) * sw + size_t(x)) * 4 + size_t(k)] = n ? uint8_t(sum[k] / n / 2) : 0;
                }
            c.Blit(small, 0, 0, kW, kH);
        }
        back_ = c.pixels();
        for (int y = 0; y < kH; ++y)
            for (int x = 0; x < kW; ++x) {
                const float dx = float(2 * x - kW) / kW, dy = float(2 * y - kH) / kH;
                const float keep = 1.f - .75f * std::min(1.f, std::sqrt(dx * dx + dy * dy));
                uint8_t* p = &back_[(size_t(y) * kW + size_t(x)) * 4];
                for (int k = 0; k < 3; ++k) p[k] = uint8_t(float(p[k]) * keep);
            }
    }
    c.CopyFrom(back_);
}

void Painter::Header(Canvas& c, const Place* p, int money) {
    c.GradientH(0, 0, 900, 104, {0, 0, 0, 210}, {0, 0, 0, 0});
    int x = 36;
    if (p && p->area >= 0) {
        const Image& e = Tinted("MainMenu/Texture/UiTX_MainMenu_AreaEmblem_" + std::string(kRegionFiles[p->area]), {226, 206, 160, 255});
        if (e.ok()) {
            const int w = e.w * 90 / e.h;
            c.Blit(e, 30 + (64 - w) / 2, 8, w, 90);
            x = 112;
        }
    }
    const char* kind = !p ? "" : p->kind == PlaceKind::Town ? "Town" : p->kind == PlaceKind::Field ? "Field" : p->kind == PlaceKind::Dungeon ? "Dungeon" : "";
    const std::string name = p && !p->name.empty() ? p->name : p && !p->region.empty() ? p->region : "OCTOPATH TRAVELER";
    Write(c, float(x), 10, name, 50, kCream, Align::Left, 800);
    Write(c, float(x + 2), 66, Sentence({p && p->region != name ? p->region : "", kind}), 25, kDim);
    Write(c, 1206, 22, Grouped(money), 36, kCream, Align::Right);
    Write(c, 1206, 64, "leaves", 22, kDim, Align::Right);
    Rule(c, 0, 106, kW, kLine);
}

void Painter::TabBar(Canvas& c, int selected) {
    static const struct { const char *name, *icon; } kTabList[kTabs] = {{"Journey", "Common/Texture/UiTX_Common_TitleIcon_s_Information"},
                                                                          {"Party", "Common/Texture/UiTX_Common_TitleIcon_s_HeadArmor"},
                                                                          {"Tales", "Common/Texture/UiTX_Common_TitleIcon_06"},
                                                                          {"Map", "MainMenu/Texture/UiTX_MainMenu_AreaEmblem_All"}};
    c.Fill(0, kTabY, kW, kH - kTabY, black_ ? Rgba{0, 0, 0, 255} : Rgba{6, 6, 9, 235});
    Rule(c, 0, kTabY - 2, kW, kLine);
    for (int i = 0; i < kTabs; ++i) {
        const int x = i * kW / kTabs, w = kW / kTabs;
        const bool on = i == selected;
        if (on) c.GradientH(x + 20, kTabY + 4, w - 40, 96, {120, 86, 36, 110}, {120, 86, 36, 40}), Rule(c, x + 20, kTabY, w - 40, kBright);
        const Rgba tint = on ? Rgba{255, 236, 190, 255} : kDim;
        c.Blit(Tinted(kTabList[i].icon, tint), x + w / 2 - 24, kTabY + 8, 48, 48);
        Write(c, float(x + w / 2), kTabY + 66, kTabList[i].name, 24, on ? kCream : kDim, Align::Center);
    }
}

void Painter::MemberCard(Canvas& c, int x, int y, const Member& m) {
    constexpr int w = 588, h = 246;
    Window(c, x, y, w, h, .9f);
    const Character* who = data_.CharacterOf(m.character);
    const Job *first = who ? data_.JobOf(who->job) : nullptr, *second = data_.JobOf(m.second_job);
    if (m.character > 0 && m.character < 9) Icon(c, Art(std::string("Common/Texture/UiTX_Common_ListCharacter_") + kCodes[m.character]), x + 22, y + 22, 104, 104, true);
    Write(c, float(x + 146), float(y + 14), who ? who->name : "", 38, kCream, Align::Left, 290);
    Write(c, float(x + w - 24), float(y + 20), "Lv " + std::to_string(m.level), 30, kGold, Align::Right);
    Write(c, float(x + 146), float(y + 62), Sentence({first ? first->name : "", second ? second->name : ""}), 24, kDim, Align::Left, 400);

    struct Row { const char* label; int now, max; } rows[2] = {{"HP", m.hp, data_.Maximum(m, 0)}, {"SP", m.sp, data_.Maximum(m, 1)}};
    for (int i = 0; i < 2; ++i) {
        const Row& r = rows[i];
        const int top = y + 100 + i * 46;
        const bool known = r.max > 0;  // (without it, only the number the game keeps)
        const float part = known ? float(r.now) / float(r.max) : 0;
        const bool low = i == 0 && known && part < kLow;
        Write(c, float(x + 146), float(top + 6), r.label, 22, kDim);
        Write(c, float(x + w - 24), float(top), Grouped(r.now) + (known ? " / " + Grouped(r.max) : ""), 28, low ? kRed : kCream, Align::Right);
        if (known) Bar(c, x + 146, top + 34, w - 170, part, low ? kLowBar : i ? kTeal : kHpBar);
    }
    float part = 0;
    const int left = data_.ToNextLevel(m, part);
    const bool more = data_.grow.count(m.level + 1) != 0;
    Write(c, float(x + 22), float(y + 204), more ? "Next level" : "Highest level", 22, kDim);
    if (more) Write(c, float(x + 146), float(y + 200), Grouped(left) + " EXP", 26, kCream);
    Write(c, float(x + w - 24), float(y + 200), Grouped(m.jp) + " JP", 26, kCream, Align::Right);
}

void Painter::ReserveCard(Canvas& c, int x, int y, int w, const Member& m) {
    c.Fill(x, y, w, 118, {0, 0, 0, 130});
    if (m.character > 0 && m.character < 9) Icon(c, Art(std::string("Common/Texture/UiTX_Common_ListCharacter_") + kCodes[m.character]), x + 10, y + 12, 72, 72, true);
    const Character* who = data_.CharacterOf(m.character);
    Write(c, float(x + 92), float(y + 8), who ? who->name : "", 27, kCream, Align::Left, float(w - 100));
    Write(c, float(x + 92), float(y + 44), "Lv " + std::to_string(m.level), 23, kDim);
    const int max = data_.Maximum(m, 0);
    const float part = max ? float(m.hp) / float(max) : 0;
    Write(c, float(x + w - 12), float(y + 44), Grouped(m.hp), 23, max && part < kLow ? kRed : kCream, Align::Right);
    if (max) Bar(c, x + 12, y + 96, w - 24, part, part < kLow ? kLowBar : kHpBar);
}

void Painter::JourneyKeys(Canvas& c, const GameState& s, bool area) {
    Key(c, 24, 114, 220, 50, "Party", !area, 27);
    Key(c, 252, 114, 220, 50, "This area", area, 27);
    Write(c, 1206, 126, "Play time  " + Clock(s.play_seconds), 24, kDim, Align::Right);
}
Canvas Painter::Journey(const GameState& s) {
    Canvas c(kW, kH);
    Background(c);
    Header(c, data_.PlaceAt(s.level, s.level_name), s.money);
    JourneyKeys(c, s, false);
    int n = 0;
    for (int index : s.party)
        if (const Member* m = s.Find(index)) MemberCard(c, 24 + n % 2 * 604, 172 + n / 2 * 260, *m), ++n;
    for (; n < 4; ++n) Window(c, 24 + n % 2 * 604, 172 + n / 2 * 260, 588, 246, .35f);
    std::vector<const Member*> rest;
    for (int index : s.reserve)
        if (const Member* m = s.Find(index)) rest.push_back(m);
    if (!rest.empty()) {
        Write(c, 36, 704, "At the tavern", 28, kCream);
        for (size_t i = 0; i < rest.size() && i < 4; ++i) ReserveCard(c, 24 + int(i) * 301, 746, 289, *rest[i]);
    }
    Write(c, 36, 902, "Background", 28, kCream);
    Key(c, 792, 890, 208, 60, "True black", black_);
    Key(c, 1016, 890, 208, 60, "Textured", !black_);
    TabBar(c, kJourney);
    return c;
}

// ---- this area -------------------------------------------------------------------------------

namespace {
constexpr int kAX = 536, kAW = 680, kAY = 352, kAH = 614;  // the right side
constexpr Rgba kHere{255, 226, 90, 255};
constexpr const char* kStoreIcons[int(Trade::Count)] = {"radarMap_icon_01", "radarMap_icon_02", "radarMap_icon_05", "radarMap_icon_04", "radarMap_icon_06"};
constexpr const char *kChestIcon = "radarMap_icon_12", *kLockedIcon = "radarMap_icon_13", *kOpenedIcon = "radarMap_icon_14";
std::string Percent(int low, int high) { return low == high ? std::to_string(low) + "%" : std::to_string(low) + " to " + std::to_string(high) + "%"; }
std::string Things(size_t n, const char* one, const char* more) { return std::to_string(n) + " " + (n == 1 ? one : more); }
// What an action comes to, in a few words.
std::string Outcome(const PathAction& a, const Person& p) {
    switch (a.result) {
    case PathAction::Down: return "Knocked out";
    case PathAction::Refused: return "Refuses to deal with you";
    case PathAction::Known: return "Already told you everything";
    case PathAction::Nothing: return a.act == Act::Steal ? "Nothing left to steal" : "Nothing left to buy";
    case PathAction::Level: return "Needs Lv " + std::to_string(a.need);
    case PathAction::Chance: return Percent(a.low, a.high) + " chance";
    case PathAction::Sure: break;
    }
    if (a.act == Act::Purchase) return Things(size_t(std::count_if(p.carries.begin(), p.carries.end(), [](const Carried& c) { return c.buy; })), "item for sale", "items for sale");
    return a.act == Act::Provoke ? "Can be fought" : "Level is enough";
}
} // namespace

void Painter::Portrait32(Canvas& c, int character, int x, int y, int size, float alpha) {
    if (character > 0 && character < 9) Icon(c, Art(std::string("Common/Texture/UiTX_Common_ListCharacter_") + kCodes[character]), x, y, size, size, true, alpha);
}
void Painter::Fact(Canvas& c, int x, int w, const std::string& label, const std::string& value, Rgba color) {
    Window(c, x, 266, w, 76, .94f);
    Write(c, float(x + 20), 273, label, 20, kDim);
    Fit(c, float(x + 20), 298, value, 28, color, float(w - 40));
}

std::string Painter::Inside(const Box& b) const {
    if (const Item* item = data_.ItemOf(b.item)) return item->name + (b.count > 1 ? " \xC3\x97" + std::to_string(b.count) : "");
    return b.item < 0 && b.count > 0 ? Grouped(b.count) + " leaves" : "";
}
void Painter::BoxesView(Canvas& c, const Area& a, bool contents) {
    const int step = BoxStep(int(a.boxes.size()));
    int y = kBoxY;
    if (a.boxes.empty()) Write(c, kAX + kAW / 2, 620, a.all ? "There are none here" : "None opened here yet", 25, kDim, Align::Center);
    for (const Box& b : a.boxes) {
        if (y + step > kBoxY + kBoxMost * 33 + 4) break;
        const float size = step < 40 ? 21.f : 24.f, text = float(y) + (float(step - 4) - size * 1.2f) / 2;
        Row(c, kAX + 12, y, kAW - 24, step - 4, false);
        const bool hidden = b.kind == Box::Hidden;
        const int px = std::min(32, step - 5);
        Icon(c, Art(data_.Icon(b.opened ? kOpenedIcon : b.kind == Box::Locked ? kLockedIcon : hidden ? "ITEM_ICON_TREASURE" : kChestIcon)), kAX + 24, y + (step - 4 - px) / 2, px, px, true, b.opened ? .6f : 1.f);
        std::string name = contents ? Inside(b) : "";
        if (name.empty()) name = hidden ? "Hidden item" : b.kind == Box::Locked ? "Locked chest" : "Chest";
        const std::string state = b.opened ? (hidden ? "Taken" : "Opened") : contents ? "" : "Not taken";  // (else its WayTold)
        Write(c, kAX + kAW - 26, text, state, size, b.opened ? kDim : kTeal, Align::Right);
        Fit(c, kAX + 68, text, name, size, b.opened ? kDim : kCream, float(kAW - 24 - 76) - (b.opened || !contents ? Width(state, size) : float(kWayW)));
        y += step;
    }
}
// An arrowhead like a compass needle's: its middle, how far it reaches, where it points.
void Painter::Arrow(Canvas& c, float x, float y, float r, int turn, Rgba color) {
    const float angle = float(turn) * 6.2831853f / kTurns, sine = std::sin(angle), cosine = std::cos(angle);
    const auto at = [&](float right, float up) { return std::pair{x + r * (right * cosine + up * sine), y + r * (right * sine - up * cosine)}; };
    const auto tip = at(0, 1), left = at(-.72f, -.8f), right = at(.72f, -.8f), a = at(.04f, -.36f), b = at(-.04f, -.36f);  // (the halves overlap: no seam)
    c.Triangle(tip.first, tip.second, left.first, left.second, a.first, a.second, color);
    c.Triangle(tip.first, tip.second, right.first, right.second, b.first, b.second, color);
}
// One chest: a radar with the player in the middle. What moves on it is not drawn here (see WayTold and Mark).
void Painter::RadarView(Canvas& c, const GameState& s, const Box& b) {
    const bool hidden = b.kind == Box::Hidden, locked = b.kind == Box::Locked;
    const std::string inside = Inside(b);
    Icon(c, Art(data_.Icon(b.opened ? kOpenedIcon : locked ? kLockedIcon : hidden ? "ITEM_ICON_TREASURE" : kChestIcon)), kAX + 22, 420, 36, 36, true);
    Fit(c, kAX + 68, 420, inside.empty() ? hidden ? "Hidden item" : "Chest" : inside, 28, kCream, float(kAW - 90));
    constexpr float x = kRadarX, y = kRadarY, r = kRadarR;
    c.Disc(x, y, r + 2, {30, 29, 27, 200});
    c.Disc(x, y, r, {10, 10, 10, 255});
    for (int i = 1; i <= 3; ++i) c.Ring(x, y, r * float(i) / 3 - 1.5f, r * float(i) / 3, i == 3 ? kGold : Rgba{98, 87, 67, 255});
    c.Disc(x, y, 9, {0, 0, 0, 255}), c.Disc(x, y, 7, kHere);
    constexpr float side = 980 + kFarW / 2.f;
    if (b.opened) {
        Write(c, side, 560, hidden ? "Taken" : "Opened", 30, kTeal, Align::Center);
    } else if (locked) {
        const Character* thief = data_.CharacterOf(6);
        const bool here = std::any_of(s.party.begin(), s.party.end(), [&](int i) { const Member* m = s.Find(i); return m && m->character == 6; });
        if (thief) Fit(c, side, 716, here ? thief->name + " can open it" : "Needs " + thief->name, 23, here ? kTeal : kRed, kFarW, Align::Center);
    }
    c.Disc(side - 28, 764, 7, kHere), Write(c, side - 12, 750, "You", 22, kDim);
    Write(c, side, 778, "Each ring: 10 steps", 20, kDim, Align::Center);
    Key(c, 992, 812, 206, 62, "All chests", false, 25, false);
}
std::string WayLook::Key() const {
    char b[64];
    std::snprintf(b, sizeof b, "%d:%d:%d:%d:%d", int(size), way.turn, way.turn < 0 ? 0 : way.steps, way.turn < 0 ? 0 : way.height, int(hidden) | int(indoors) << 1 | int(locked) << 2);
    return b;
}
bool WayLook::Parse(const std::string& key, WayLook& out) {
    int size, turn, steps, height, more;
    if (std::sscanf(key.c_str(), "%d:%d:%d:%d:%d", &size, &turn, &steps, &height, &more) != 5 || size < Low || size > Large || turn < -1 || turn >= kTurns) return false;
    out.size = Size(size), out.way.turn = turn, out.way.steps = std::clamp(steps, 0, 9999), out.way.height = std::clamp(height, -1, 1);
    out.hidden = more & 1, out.indoors = more & 2, out.locked = more & 4;
    return true;
}
Canvas Painter::WayTold(const WayLook& look) {
    const Way& w = look.way;
    const std::string far = w.turn < 0 ? look.hidden ? "Not taken" : "Not opened" : w.Here() ? "Right here" : Things(size_t(w.steps), "step", "steps");
    const char* height = w.height > 0 ? "higher" : w.height < 0 ? "lower" : "";
    if (look.size == WayLook::Large) {
        Canvas c(kFarW, kFarH);
        constexpr float mid = kFarW / 2.f;
        if (w.turn >= 0 && !w.Here()) Arrow(c, mid, 58, 50, w.turn, kGold);
        else c.Ring(mid, 58, 28, 34, w.turn < 0 ? kDim : kTeal);
        Fit(c, mid, 122, far, 34, w.Here() ? kTeal : kCream, kFarW, Align::Center);
        int y = 166;
        if (w.height) Write(c, mid, float(y), w.height > 0 ? "Higher up" : "Lower down", 24, kGold, Align::Center), y += 32;
        if (look.indoors) Write(c, mid, float(y), "Inside a building", 24, kGold, Align::Center);
        return c;
    }
    Canvas c(kWayW, kWayH);
    const float size = look.size == WayLook::Low ? 21.f : 24.f, y = (kWayH - size * 1.2f) / 2;
    const std::string more = w.Here() ? "" : look.locked ? "locked" : look.indoors ? "inside" : height;
    Fit(c, 38, y, far + (more.empty() || w.turn < 0 ? "" : ", " + more), size, w.Here() ? kTeal : kCream, kWayW - 38);
    if (w.turn >= 0 && !w.Here()) Arrow(c, 17, kWayH / 2.f, look.size == WayLook::Low ? 12.f : 15.f, w.turn, kGold);
    return c;
}
std::string MarkLook::Key() const {
    char b[48];
    std::snprintf(b, sizeof b, "%d:%d:%d:%d", int(kind), int(opened), int(picked), beyond);
    return b;
}
bool MarkLook::Parse(const std::string& key, MarkLook& out) {
    int v[4];
    if (std::sscanf(key.c_str(), "%d:%d:%d:%d", v, v + 1, v + 2, v + 3) != 4 || v[0] < Box::Chest || v[0] > Box::Hidden || v[3] < -1 || v[3] >= kTurns) return false;
    out.kind = Box::Kind(v[0]), out.opened = v[1] != 0, out.picked = v[2] != 0, out.beyond = v[3];
    return true;
}
Canvas Painter::Mark(const MarkLook& look) {
    Canvas c(kMark, kMark);
    constexpr float mid = kMark / 2.f;
    if (look.beyond >= 0) {
        Arrow(c, mid, mid, look.picked ? 19 : 12, look.beyond, {0, 0, 0, 255});
        Arrow(c, mid, mid, look.picked ? 16 : 9, look.beyond, look.picked ? kGold : look.opened ? Rgba{98, 87, 67, 255} : kDim);
        return c;
    }
    if (look.picked) c.Disc(mid, mid, 29, {60, 44, 20, 255}), c.Ring(mid, mid, 26, 30, kGold);
    const int size = look.picked ? 40 : 32;
    Icon(c, Art(data_.Icon(look.opened ? kOpenedIcon : look.kind == Box::Locked ? kLockedIcon : look.kind == Box::Hidden ? "ITEM_ICON_TREASURE" : kChestIcon)), int(mid) - size / 2, int(mid) - size / 2, size, size, true, look.opened ? .5f : 1.f);
    return c;
}
void Painter::StoreView(Canvas& c, const GameState& s, const Store& store) {
    if (store.goods.empty()) {
        Paragraph(c, kAX + 22, 430, kAW - 44, 200, store.trade == Trade::Inn ? "Rest here to recover everyone's HP and SP." : store.trade == Trade::Tavern ? "Change who travels with you here." : "Nothing for sale right now.", 25, kCream);
        return;
    }
    const bool wide = store.goods.size() <= 9;  // one column, or two
    const int rows = wide ? 9 : (int(store.goods.size()) + 1) / 2, step = std::min(50, 464 / rows), w = wide ? kAW - 24 : (kAW - 36) / 2;
    const float size = wide ? 24.f : 21.f;
    for (int i = 0; i < int(store.goods.size()); ++i) {
        const auto& [id, price] = store.goods[size_t(i)];
        const Item* item = data_.ItemOf(id);
        if (!item) continue;
        const int x = kAX + 12 + i / rows * (w + 12), y = 424 + i % rows * step;
        const float text = float(y) + (float(step - 4) - size * 1.2f) / 2;
        Row(c, x, y, w, step - 4, false);
        Icon(c, Art(data_.Icon(item->icon)), x + 6, y + (step - 4 - 32) / 2, 32, 32, true);
        const std::string cost = Grouped(price);
        Write(c, float(x + w - 10), text, cost, size, price > s.money ? kRed : kTeal, Align::Right);
        Fit(c, float(x + 44), text, item->name, size, kCream, float(w - 66) - Width(cost, size));
    }
}
void Painter::PersonView(Canvas& c, const Person& p, bool contents) {
    int y = 424;
    for (const PathAction& a : p.actions) {
        const bool can = a.Possible();
        Row(c, kAX + 12, y, kAW - 24, 48, false);
        Portrait32(c, a.character, kAX + 18, y + 4, 40, can ? 1.f : .5f);
        Icon(c, Art(data_.Icon(kActIcons[int(a.act)])), kAX + 68, y + 10, 28, 28, true, can ? 1.f : .5f);
        const Character* who = data_.CharacterOf(a.character);
        const std::string result = Outcome(a, p);
        Write(c, kAX + kAW - 26, float(y + 10), result, 23, a.result == PathAction::Level || a.result == PathAction::Refused ? kRed : can ? kTeal : kDim, Align::Right);
        Fit(c, kAX + 108, float(y + 9), data_.Text(kActLabels[int(a.act)]) + (who ? "  \xC2\xB7  " + who->name : ""), 25, can ? kCream : kDim, float(kAW - 24 - 130) - Width(result, 23));
        y += 52;
    }
    if (p.actions.empty()) Write(c, kAX + 22, float(y + 6), "No one in your party has a path action here.", 24, kDim), y += 48;
    y += 8;
    if (p.carries.empty()) return;
    Write(c, kAX + 22, float(y), "Carries " + Things(p.carries.size(), "item", "items"), 25, kGold);
    y += 38;
    if (!contents) {
        Paragraph(c, kAX + 22, y, kAW - 44, 60, "Turn on the button below to see what.", 22, kDim);
        return;
    }
    for (const Carried& k : p.carries) {
        const Item* item = data_.ItemOf(k.item);
        if (!item) continue;
        Row(c, kAX + 12, y, kAW - 24, 40, false);
        Icon(c, Art(data_.Icon(item->icon)), kAX + 20, y + 4, 32, 32, true);
        const std::string note = Sentence({k.buy ? Grouped(k.price) + " leaves" : "Not for sale", k.chance >= 0 ? "Steal " + std::to_string(k.chance) + "%" : ""});
        Write(c, kAX + kAW - 26, float(y + 7), note, 21, kTeal, Align::Right);
        Fit(c, kAX + 62, float(y + 6), item->name, 23, kCream, float(kAW - 24 - 80) - Width(note, 21));
        y += 44;
    }
}

Canvas Painter::AreaPage(const GameState& s, const Area& a, const AreaView& v) {
    Canvas c(kW, kH);
    Background(c);
    Header(c, data_.PlaceAt(s.level, s.level_name), s.money);
    JourneyKeys(c, s, true);
    TabBar(c, kJourney);
    if (!a.known) {
        Write(c, kW / 2, 500, "Looking around", 30, kDim, Align::Center);
        return c;
    }
    Window(c, 24, 174, 1192, 84, .94f);
    const std::string& title = data_.Text("eNOW_PLAYING_STORY_TEXT");
    Write(c, 44, 180, title.empty() ? "Objective" : title, 20, kGold);
    Fit(c, 44, 206, a.objective.empty() ? "No main story is under way." : a.objective, 29, a.objective.empty() ? kDim : kCream, 1150);

    const bool town = a.standing >= 0;
    const int w = town ? 390 : 590, gap = town ? 11 : 12;
    int best = 0;
    for (int index : s.party) if (const Member* m = s.Find(index)) best = std::max(best, m->level);
    Fact(c, 24, w, "Danger", a.danger > 0 ? "Level " + std::to_string(a.danger) : "No random battles", a.danger > best ? kRed : kCream);
    const int chests = a.Chests(false), opened = a.Chests(true), secret = int(std::count_if(a.boxes.begin(), a.boxes.end(), [](const Box& b) { return b.kind == Box::Hidden && !b.opened; }));
    Fact(c, 24 + w + gap, w, "Chests", Sentence({!a.all ? (opened ? std::to_string(opened) + " opened" : "None opened yet") : chests ? std::to_string(opened) + " of " + std::to_string(chests) + " opened" : "None here", secret ? Things(size_t(secret), "hidden item", "hidden items") : ""}),
         a.all && chests && opened == chests && !secret ? kTeal : kCream);
    if (town) Fact(c, 24 + 2 * (w + gap), w, "Your reputation", a.standing > 0 ? "Good" : "Lost: people refuse you", a.standing > 0 ? kCream : kRed);

    const auto rows = RowsOf(a);
    const int pages = std::max(1, (int(rows.size()) + kAreaRows - 1) / kAreaRows), page = std::clamp(v.page, 0, pages - 1);
    const int count = std::min(kAreaRows, int(rows.size()) - page * kAreaRows), picked = std::clamp(v.row, 0, std::max(0, count - 1));
    Window(c, 24, kAY, 500, kAH, .94f);
    Window(c, kAX, kAY, kAW, kAH, .94f);
    if (rows.empty()) {
        Write(c, 274, 620, "Nothing to list here", 25, kDim, Align::Center);
        return c;
    }
    for (int i = 0; i < count; ++i) {
        const AreaRow& row = rows[size_t(page * kAreaRows + i)];
        const int y = 364 + i * 58;
        Row(c, 36, y, 476, 52, i == picked);
        std::string name, note;
        const std::string* icon = nullptr;
        bool bright = true;
        int icons = 0;  // at the right, one for each traveler's action
        if (row.kind == AreaRow::Boxes) {
            icon = &data_.Icon(kChestIcon), name = "Chests";
            note = !a.all ? std::to_string(opened) + " opened" : std::to_string(opened) + " of " + std::to_string(chests);
        } else if (row.kind == AreaRow::Store) {
            const Store& store = a.stores[size_t(row.index)];
            icon = &data_.Icon(kStoreIcons[int(store.trade)]), name = store.name;
            if (!store.goods.empty()) note = Things(store.goods.size(), "item", "items");
        } else {
            const Person& p = a.people[size_t(row.index)];
            const auto can = std::find_if(p.actions.begin(), p.actions.end(), [](const PathAction& x) { return x.Possible(); });
            bright = can != p.actions.end();
            const PathAction* show = bright ? &*can : p.actions.empty() ? nullptr : &p.actions.front();
            name = p.name;
            if (p.actions.size() > 1 && !p.down) {
                for (auto x = p.actions.rbegin(); x != p.actions.rend(); ++x) Icon(c, Art(data_.Icon(kActIcons[int(x->act)])), 500 - 34 * ++icons, y + 11, 30, 30, true, x->Possible() ? 1.f : .3f);
            } else if (show) {
                icon = &data_.Icon(kActIcons[int(show->act)]);
            }
            if (icons) note.clear();
            else if (p.down) note = "Knocked out";
            else if (show) note = show->result == PathAction::Chance ? data_.Text(kActLabels[int(show->act)]) + " " + Percent(show->low, show->high) : show->result == PathAction::Level ? "Needs Lv " + std::to_string(show->need) : show->result == PathAction::Sure ? data_.Text(kActLabels[int(show->act)]) : show->result == PathAction::Refused ? "Refuses" : "Done";
        }
        if (icon && !icon->empty()) Icon(c, Art(*icon), 46, y + 10, 32, 32, true, bright ? 1.f : .5f);
        Write(c, 500, float(y + 14), note, 21, bright ? kTeal : kDim, Align::Right);
        const int left = icons ? 52 : 92;
        Fit(c, float(left), float(y + 11), name, 25, bright ? kCream : kDim, float(488 - left - 34 * icons) - Width(note, 21));
    }
    if (pages > 1) {
        Key(c, 36, 896, 140, 58, "Previous", false, 23, page == 0);
        Key(c, 372, 896, 140, 58, "Next", false, 23, page + 1 == pages);
        Write(c, 274, 910, "Page " + std::to_string(page + 1) + " of " + std::to_string(pages), 22, kCream, Align::Center);
    }
    const AreaRow& row = rows[size_t(page * kAreaRows + picked)];
    std::string name = "Chests", note;
    if (row.kind == AreaRow::Store) {
        const Store& store = a.stores[size_t(row.index)];
        name = store.name, note = store.goods.empty() ? "" : "Prices in leaves";
    } else if (row.kind == AreaRow::Person) {
        const Person& p = a.people[size_t(row.index)];
        name = p.name, note = p.down ? "Knocked out" : p.indoors ? "Indoors" : "Outdoors";
    } else if (v.contents && chests + secret > opened) {
        note = v.find ? "Up is up on the game's screen" : "Tap one to find it";
    }
    Write(c, kAX + kAW - 24, 368, note, 22, kDim, Align::Right);
    Fit(c, kAX + 22, 362, name, 31, kGold, float(kAW - 60) - Width(note, 22));
    Rule(c, kAX + 12, 410, kAW - 24, kLine);
    const Box* sought = row.kind == AreaRow::Boxes && v.contents && v.find ? a.BoxOf(v.find) : nullptr;
    if (sought) RadarView(c, s, *sought);
    else if (row.kind == AreaRow::Boxes) BoxesView(c, a, v.contents);
    else if (row.kind == AreaRow::Store) StoreView(c, s, a.stores[size_t(row.index)]);
    else PersonView(c, a.people[size_t(row.index)], v.contents);
    Key(c, kAX + 12, 896, kAW - 24, 58, v.contents ? "Hide unopened chests and what people hold" : "Show all chests and what people hold", v.contents, 24, false);
    return c;
}

// ---- the Party page ----------------------------------------------------------------------------

namespace {
constexpr int kPX = 416, kPW = 808;  // the right side
struct Attribute { int stat; const char *label, *icon; };
constexpr Attribute kAttributes[] = {  // in the order of the game's status menu
    {0, "ePC_STATUS_00", "param_icon_max_hp"},    {1, "ePC_STATUS_01", "param_icon_max_mp"},
    {4, "ePC_STATUS_02", "param_icon_pattack"},   {6, "ePC_STATUS_03", "param_icon_mattack"},
    {5, "ePC_STATUS_04", "param_icon_pdefense"},  {7, "ePC_STATUS_05", "param_icon_mdefense"},
    {8, "ePC_STATUS_06", "param_icon_accuracy"},  {11, "ePC_STATUS_08", "param_icon_speed"},
    {10, "ePC_STATUS_11", "param_icon_critical"}, {9, "ePC_STATUS_07", "param_icon_avoidance"},
};
constexpr const char* kSlotLabels[kSlots] = {"Sword", "Polearm", "Dagger", "Axe", "Bow", "Staff", "Shield", "Headgear", "Body armor", "Accessory", "Accessory"};
constexpr const char* kSlotIcons[kSlots] = {"eqp_part_icon_sword", "eqp_part_icon_lance", "eqp_part_icon_dagger", "eqp_part_icon_axe", "eqp_part_icon_bow", "eqp_part_icon_rod",
                                            "eqp_part_icon_shield", "eqp_part_icon_head", "eqp_part_icon_body", "eqp_part_icon_acce", "eqp_part_icon_acce"};
constexpr const char* kSkillIcons[6] = {"ability_icon_command", "COMMAND_ABILITY_ICON_PHYSICS", "COMMAND_ABILITY_ICON_MAGIC", "COMMAND_ABILITY_ICON_HEAL", "COMMAND_ABILITY_ICON_BUFF", "COMMAND_ABILITY_ICON_DEBUFF"};
constexpr const char* kPocketNames[kPockets] = {"Items", "Materials", "Valuables", "Gear", "Knowledge"};

std::vector<std::string> Split(const std::string& s) {
    std::vector<std::string> lines(1);
    for (char ch : s) ch == '\n' ? void(lines.emplace_back()) : void(lines.back() += ch);
    return lines;
}
// The lines of an item's text that only name a bonus ("Speed +22"), on one line.
std::string Bonuses(const std::string& detail) {
    std::string s;
    for (const std::string& line : Split(detail)) {
        const size_t sign = line.find_last_of("+-");
        if (sign == std::string::npos || sign + 1 >= line.size() || line.find_first_not_of("0123456789", sign + 1) != std::string::npos) continue;
        s += (s.empty() ? "" : "   ") + line;
    }
    return s;
}
} // namespace

const Member* Chosen(const GameState& s, const PartyView& v) {
    if (v.member >= 0)
        for (const Member* m : s.Roster())
            if (m->index == v.member) return m;
    const auto all = s.Roster();
    return all.empty() ? nullptr : all.front();
}

float Painter::Fit(Canvas& c, float x, float top, const std::string& s, float size, Rgba color, float max_width, Align a) {
    float now = size;
    while (now > 13 && Width(s, now) > max_width) now -= .5f;
    return Write(c, x, top + (size - now) * .5f, s, now, color, a);
}
std::vector<std::string> Painter::Wrap(const std::string& s, float size, float width) const {
    std::vector<std::string> lines;
    for (const std::string& part : Split(s)) {
        std::string line;
        for (size_t at = 0; at <= part.size();) {
            const size_t end = std::min(part.find(' ', at), part.size());
            const std::string word = part.substr(at, end - at), longer = line.empty() ? word : line + " " + word;
            if (!line.empty() && Width(longer, size) > width) lines.push_back(line), line = word;
            else line = longer;
            at = end + 1;
        }
        lines.push_back(line);
    }
    return lines;
}
void Painter::Paragraph(Canvas& c, int x, int y, int w, int h, const std::string& s, float size, Rgba color) {
    std::vector<std::string> lines = Wrap(s, size, float(w));
    while (size > 14 && float(lines.size()) * size * 1.22f > float(h)) size -= 1, lines = Wrap(s, size, float(w));
    for (size_t i = 0; i < lines.size(); ++i) Write(c, float(x), float(y) + float(i) * size * 1.22f, lines[i], size, color);
}
void Painter::Key(Canvas& c, int x, int y, int w, int h, const std::string& label, bool on, float size, bool dim) {
    c.GradientH(x, y, w, h, on ? Rgba{120, 86, 36, 235} : Rgba{34, 32, 29, 225}, on ? Rgba{74, 54, 27, 235} : Rgba{20, 19, 19, 225});
    c.Frame(x, y, w, h, on ? 2 : 1, on ? kBright : Rgba{98, 87, 67, 255});
    Fit(c, float(x) + float(w) / 2, float(y) + (float(h) - size * 1.15f) / 2, label, size, on || !dim ? kCream : kDim, float(w - 16), Align::Center);
}
void Painter::Row(Canvas& c, int x, int y, int w, int h, bool on) {
    c.Fill(x, y, w, h, {30, 29, 27, 170});
    if (!on) return;
    c.GradientH(x, y, w, h, {120, 86, 36, 190}, {120, 86, 36, 60});
    c.Frame(x, y, w, h, 1, kBright);
}
void Painter::Detail(Canvas& c, int y, int h, const std::string& icon, const std::string& name, const std::string& note, const std::string& text) {
    Window(c, kPX, y, kPW, h, .94f);
    if (name.empty()) return;
    int x = kPX + 22;
    if (!icon.empty()) Icon(c, Art(icon), x, y + 14, 40, 40, true), x += 52;
    const float used = note.empty() ? 0 : Width(note, 22) + 20;
    Fit(c, float(x), float(y + 17), name, 27, kGold, float(kPX + kPW - 22 - x) - used);
    if (!note.empty()) Write(c, float(kPX + kPW - 22), float(y + 21), note, 22, kCream, Align::Right);
    Paragraph(c, kPX + 22, y + 62, kPW - 44, h - 74, text, 22, kCream);
}

void Painter::RosterCard(Canvas& c, int y, const Member& m, bool large, bool on, bool tavern) {
    constexpr int x = 24, w = 376;
    const int h = large ? 204 : 98;
    c.GradientH(x, y, w, h, on ? Rgba{124, 88, 36, 235} : Rgba{0, 0, 0, 175}, on ? Rgba{70, 50, 24, 235} : Rgba{0, 0, 0, 120});
    if (on) Rule(c, x, y, w, kBright), Rule(c, x, y + h - 2, w, kBright);
    const Character* who = data_.CharacterOf(m.character);
    const int face = large ? 96 : 72;
    if (m.character > 0 && m.character < 9)
        Icon(c, Art(std::string("Common/Texture/UiTX_Common_ListCharacter_") + kCodes[m.character]), x + 12, y + (large ? 14 : 13), face, face, true, tavern && !on ? .7f : 1.f);
    const std::string level = "Lv " + std::to_string(m.level);
    const int left = x + face + (large ? 28 : 24), right = x + w - 14;
    Fit(c, float(left), float(y + (large ? 20 : 8)), who ? who->name : "", large ? 34.f : 27.f, kCream, float(right - left) - (large ? 0 : Width(level, 23) + 10));
    if (large) Write(c, float(left), float(y + 66), level, 28, on ? kBright : kGold);
    else Write(c, float(right), float(y + 12), level, 23, on ? kBright : kGold, Align::Right);
    for (int i = 0; i < 2; ++i) {
        const int now = i ? m.sp : m.hp, max = data_.Maximum(m, i);
        const float part = max > 0 ? float(now) / float(max) : 0;
        const bool low = !i && max > 0 && part < kLow;
        const Rgba bar = low ? kLowBar : i ? kTeal : kHpBar, text = low ? kRed : kCream;
        if (large) {
            const int top = y + 116 + i * 42;
            Write(c, float(x + 14), float(top + 1), i ? "SP" : "HP", 23, on ? kCream : kDim);
            Write(c, float(right), float(top - 1), Grouped(now) + (max > 0 ? " / " + Grouped(max) : ""), 26, text, Align::Right);
            if (max > 0) Bar(c, x + 14, top + 30, w - 28, part, bar);
        } else {  // both on one line; the maximum is on the right side of the page
            const int half = (right - left - 14) / 2, at = left + i * (half + 14);
            Write(c, float(at), float(y + 47), i ? "SP" : "HP", 20, on ? kCream : kDim);
            Write(c, float(at + half), float(y + 45), Grouped(now), 23, text, Align::Right);
            if (max > 0) Bar(c, at, y + 77, half, part, bar);
        }
    }
}

void Painter::GearView(Canvas& c, const GameState& s, const Member& m, const PartyView& v) {
    if (v.change) return PiecesView(c, s, m, v);
    int picked = v.gear;
    const std::vector<int> slots = data_.SlotsOf(m);
    const int step = int(slots.size()) <= kGearTall ? 78 : 51, tall = step > 60;
    picked = std::clamp(picked, 0, std::max(0, int(slots.size()) - 1));
    Window(c, kPX, 190, 500, 616, .94f);
    Write(c, kPX + 22, 201, "Equipment", 27, kGold);
    for (int i = 0; i < int(slots.size()); ++i) {
        const int slot = slots[size_t(i)], y = 238 + i * step, h = step - 5, icon = tall ? 46 : 36;
        const Item* item = data_.Worn(m, slot);
        Row(c, kPX + 12, y, 476, h, i == picked);
        Icon(c, Art(data_.Icon(kSlotIcons[slot])), kPX + 20, y + (h - icon) / 2, icon, icon, true, item ? 1.f : .5f);
        const float left = float(kPX + 32 + icon), right = kPX + 478, label = Width(kSlotLabels[slot], 18);
        Write(c, right, float(y + (tall ? 11 : 5)), kSlotLabels[slot], 18, kDim, Align::Right);
        if (!item) {
            Write(c, left, float(y) + (float(h) - 27) / 2, "Empty", 23, kDim);
            continue;
        }
        Fit(c, left, float(y + (tall ? 7 : 1)), item->name, tall ? 27.f : 23.f, kCream, right - left - label - 12);
        std::string line = Bonuses(item->detail);
        const float size = tall ? 20.f : 17.f;
        if (line.empty() && !item->detail.empty()) line = Width(Split(item->detail).front(), size) <= (right - left) * 1.15f ? Split(item->detail).front() : "Special effect";
        Fit(c, left, float(y + (tall ? 42 : 26)), line, size, kTeal, right - left);
    }
    // the attributes, as the game's status menu shows them
    constexpr int ax = kPX + 510, aw = kPW - 510;
    Window(c, ax, 190, aw, 616, .94f);
    const std::string& title = data_.Text("ePC_STATUS_12");
    Write(c, ax + 20, 201, title.empty() ? "Attributes" : title, 27, kGold);
    int y = 244;
    for (const Attribute& a : kAttributes) {
        Icon(c, Art(data_.Icon(a.icon)), ax + 16, y, 34, 34, true);
        const std::string value = Grouped(data_.Maximum(m, a.stat));
        Write(c, float(ax + aw - 18), float(y + 1), value, 26, kCream, Align::Right);
        Fit(c, float(ax + 60), float(y + 4), data_.Text(a.label), 22, kDim, float(aw - 84) - Width(value, 26));
        y += 43;
    }
    Write(c, ax + aw / 2, float(y), "Weapons not counted", 18, kDim, Align::Center);
    Rule(c, ax + 16, y + 30, aw - 32, kLine);
    float part = 0;
    const int left = data_.ToNextLevel(m, part);
    const bool more = data_.grow.count(m.level + 1) != 0;
    Write(c, ax + 20, float(y + 42), more ? "Next level" : "Highest level", 20, kDim);
    if (more) Write(c, float(ax + aw - 18), float(y + 39), Grouped(left) + " EXP", 23, kCream, Align::Right);
    Bar(c, ax + 20, y + 72, aw - 38, part, kHpBar);
    Write(c, ax + 20, float(y + 90), "Job points", 20, kDim);
    Write(c, float(ax + aw - 18), float(y + 87), Grouped(m.jp) + " JP", 23, kCream, Align::Right);

    if (slots.empty()) return;
    const int slot = slots[size_t(picked)];
    const Item* item = data_.Worn(m, slot);
    const std::string& icon = data_.Icon(kSlotIcons[slot]);
    const std::string name = item ? item->name : kSlotLabels[slot];
    std::string text = item ? item->detail : "Nothing equipped.";
    const auto party = Fighters(s);
    if (std::none_of(party.begin(), party.end(), [&](const Member* one) { return one->index == m.index; }))
        return Detail(c, 816, 150, icon, name, v.gear_touch ? "At the tavern: change it there" : item ? kSlotLabels[slot] : "", text);
    Window(c, kPX, 816, kPW, 150, .94f);
    Icon(c, Art(icon), kPX + 22, 828, 40, 40, true);
    Fit(c, kPX + 74, 831, name, 27, kGold, float(kGearKeyX - kPX - 94));
    Key(c, kGearKeyX, kGearKeyY, kGearKeyW, kUseKeyH, v.gear_touch ? "Change by touch: On" : "Change by touch: Off", v.gear_touch, 22, false);
    if (v.gear_touch)  // one after the other: the line below needs the room
        for (size_t at = 0; (at = text.find('\n', at)) != std::string::npos; at += 4) text.replace(at, 1, "    ");
    Paragraph(c, kPX + 22, 876, kPW - 44, v.gear_touch ? 54 : 80, text, 22, kCream);
    if (v.gear_touch) Fit(c, kPX + 22, 932, "Tap a place above to change what is worn there", 22, kDim, kPW - 44);
}

// ---- what could be worn instead ----

bool CanChange(const Data& data, const GameState& s, const Member& m, int slot) {
    const auto party = Fighters(s);
    return data.CanWear(m, slot) && std::any_of(party.begin(), party.end(), [&](const Member* one) { return one->index == m.index; });
}

PiecePick PickPiece(const Data& data, const GameState& s, const Member& m, const PartyView& v) {
    PiecePick p;
    const auto slots = data.SlotsOf(m);
    p.slot = slots.empty() ? 0 : slots[size_t(std::clamp(v.gear, 0, int(slots.size()) - 1))];
    p.all = data.PiecesFor(s, m, p.slot);
    for (size_t i = 0; i < p.all.size(); ++i) if (p.all[i].id == v.pick) p.index = int(i);
    for (size_t i = 0; p.index < 0 && i < p.all.size(); ++i) if (p.all[i].worn) p.index = int(i);
    p.pages = std::max(1, (int(p.all.size()) + kPieceRows - 1) / kPieceRows), p.page = std::max(0, p.index) / kPieceRows;
    p.count = std::min(kPieceRows, int(p.all.size()) - p.page * kPieceRows);
    return p;
}

int Shown(const Data& data, const Member& m, int slot, int stat) {
    const Item* weapon = slot < 6 ? data.Worn(m, slot) : nullptr;
    return data.Maximum(m, stat) + (weapon ? weapon->bonus[size_t(stat)] : 0);
}

void Painter::PiecesView(Canvas& c, const GameState& s, const Member& m, const PartyView& v) {
    const PiecePick p = PickPiece(data_, s, m, v);
    const Piece* picked = p.Picked();
    constexpr int w = 428, ax = kPX + w + 10, aw = kPW - w - 10;
    Window(c, kPX, 190, w, 616, .94f);
    Icon(c, Art(data_.Icon(kSlotIcons[p.slot])), kPX + 16, 199, 42, 42, true);
    Fit(c, kPX + 68, 204, kSlotLabels[p.slot], 28, kGold, w - 206);
    Key(c, kPX + w - 128, 199, 114, 44, "Back", false, 24, false);
    if (p.all.empty()) {
        Write(c, kPX + w / 2, 446, "Nothing in the bag for this", 24, kDim, Align::Center);
    }
    for (int i = 0; i < p.count; ++i) {
        const Piece& piece = p.all[size_t(p.page * kPieceRows + i)];
        const Item& item = *data_.ItemOf(piece.id);
        const int x = kPX + 12, y = 252 + i * 54, rw = w - 24;
        const bool free = piece.worn || piece.free > 0;
        Row(c, x, y, rw, 49, p.page * kPieceRows + i == p.index);
        const float right = float(x + rw - 12);
        float used = 0;
        if (piece.worn) {
            Write(c, right, float(y + 12), "Worn", 22, kGold, Align::Right), used = Width("Worn", 22);
        } else if (free) {
            const std::string number = "\xC3\x97" + std::to_string(piece.free);
            Write(c, right, float(y + 11), number, 23, kTeal, Align::Right), used = Width(number, 23);
        } else {
            Portrait32(c, piece.by, int(right) - 40, y + 4, 40), used = 40;
        }
        Fit(c, float(x + 14), float(y + 10), item.name, 25, free ? kCream : kDim, float(rw - 40) - used);
    }
    if (p.pages > 1) {
        Key(c, kPX + 12, 746, 130, 48, "Previous", false, 22, p.page == 0);
        Key(c, kPX + w - 142, 746, 130, 48, "Next", false, 22, p.page + 1 == p.pages);
        Write(c, kPX + w / 2, 757, "Page " + std::to_string(p.page + 1) + " of " + std::to_string(p.pages), 22, kCream, Align::Center);
    }

    // the attributes, now and with the change
    Member after = m;
    if (picked) after.gear[size_t(p.slot)] = picked->worn ? -1 : picked->id;
    Window(c, ax, 190, aw, 616, .94f);
    Write(c, ax + 18, 201, !picked ? "Attributes" : picked->worn ? "If you take it off" : "If you put it on", 27, kGold);
    int y = 246;
    for (const Attribute& a : kAttributes) {
        const int now = Shown(data_, m, p.slot, a.stat), then = Shown(data_, after, p.slot, a.stat);
        Icon(c, Art(data_.Icon(a.icon)), ax + 14, y, 32, 32, true);
        const std::string value = Grouped(then), was = now == then ? "" : Grouped(now) + "  >  ";
        const float right = float(ax + aw - 18), wide = Width(value, 26), before = Width(was, 23);
        Write(c, right, float(y), value, 26, now == then ? kCream : then > now ? kTeal : kRed, Align::Right);
        Write(c, right - wide, float(y + 2), was, 23, kDim, Align::Right);
        Fit(c, float(ax + 54), float(y + 3), data_.Text(a.label), 21, kDim, right - wide - before - float(ax + 64));
        y += 41;
    }
    Write(c, ax + aw / 2, float(y + 2), p.slot < 6 ? "With the weapon looked at" : "Weapons not counted", 18, kDim, Align::Center);
    const bool can = picked && (picked->worn || picked->free > 0);
    Key(c, ax + 16, kWearY, aw - 32, kWearH, picked && picked->worn ? "Take it off" : "Put it on", can, 28);
    const Character* by = picked && !can ? data_.CharacterOf(picked->by) : nullptr;
    const std::string hint = !v.said.empty() ? v.said : !picked ? (p.all.empty() ? "" : "Tap a piece to compare") : can ? "" : picked->by == m.character ? "Already worn in the other place" : by ? "Worn by " + by->name : "None are free";
    if (!hint.empty()) Fit(c, ax + aw / 2, 764, hint, 22, v.said.empty() ? kDim : kGold, aw - 32, Align::Center);

    const Item* item = picked ? data_.ItemOf(picked->id) : nullptr;
    Detail(c, 816, 150, item ? data_.Icon(item->icon) : "", item ? item->name : "", "", item ? (item->detail.empty() ? "The game has no description for this." : item->detail) : "");
}

void Painter::SkillView(Canvas& c, const Member& m, int picked) {
    const Character* who = data_.CharacterOf(m.character);
    const int first = m.first_job >= 0 ? m.first_job : who ? who->job : -1;
    std::string icon, name, note, text;
    for (int side = 0; side < 2; ++side) {
        const int x = kPX + side * 409, w = 399;
        const Job* job = data_.JobOf(side ? m.second_job : first);
        const uint16_t learned = side ? m.second_learned : m.learned;
        Window(c, x, 190, w, 452, .94f);
        if (!job) {
            Write(c, float(x + 22), 201, "Second job", 27, kDim);
            Write(c, float(x + w / 2), 396, "No second job yet", 24, kDim, Align::Center);
            continue;
        }
        const int price = job->NextPrice(learned), count = int(std::min<size_t>(8, job->skills.size()));
        const std::string next = price ? "Next: " + Grouped(price) + " JP" : "All learned";
        const bool enough = price && m.jp >= price;
        Write(c, float(x + w - 18), 206, next, 20, enough ? kTeal : kDim, Align::Right);
        Fit(c, float(x + 22), 201, job->name, 27, kGold, float(w - 52) - Width(next, 20));
        int known = 0;
        for (int i = 0; i < count; ++i) known += learned >> i & 1;
        for (int i = 0; i < count; ++i) {
            const Skill& skill = job->skills[size_t(i)];
            const bool has = learned >> i & 1, secret = skill.last && !has && known + 1 < count, on = picked == side * 8 + i;
            const int y = 240 + i * 49;
            Row(c, x + 12, y, w - 24, 44, on);
            const std::string& art = data_.Icon(kSkillIcons[std::clamp(skill.icon, 0, 5)]);
            Icon(c, Art(art), x + 20, y + 4, 36, 36, true, has ? 1.f : .35f);
            const std::string cost = skill.cost > 0 ? std::to_string(skill.cost) + " SP" : "";
            const std::string right = has ? cost : secret ? "" : "Not learned";
            Write(c, float(x + w - 22), float(y + (has ? 8 : 12)), right, has ? 22.f : 17.f, has ? kTeal : kDim, Align::Right);
            Fit(c, float(x + 66), float(y + 7), secret ? "???" : skill.name, 24, has ? kCream : kDim, float(w - 98) - Width(right, has ? 22.f : 17.f));
            if (!on) continue;
            icon = art, name = secret ? "???" : skill.name, note = secret ? "" : cost;
            text = secret ? "Learn this job's other skills first." : skill.detail;
        }
    }
    Window(c, kPX, 652, kPW, 148, .94f);
    Write(c, kPX + 22, 662, "Support skills", 27, kGold);
    Write(c, kPX + kPW - 22, 666, "You have " + Grouped(m.jp) + " JP", 22, kCream, Align::Right);
    for (int i = 0; i < 4; ++i) {
        const int x = kPX + 12 + i % 2 * 394, y = 698 + i / 2 * 48, w = 390;
        const int id = i < int(m.supports.size()) ? m.supports[size_t(i)] : 0;
        const auto row = id > 0 ? data_.ability_rows.find(id) : data_.ability_rows.end();
        const bool has = row != data_.ability_rows.end(), on = picked == 16 + i;
        Row(c, x, y, w, 44, on);
        const std::string& art = data_.Icon("ability_icon_support");
        Icon(c, Art(art), x + 8, y + 4, 36, 36, true, has ? 1.f : .35f);
        std::string label = "Empty";
        if (has)
            if (const auto it = data_.ability_names.find(row->second); it != data_.ability_names.end()) label = it->second;
        Fit(c, float(x + 54), float(y + 7), label, 24, has ? kCream : kDim, float(w - 66));
        if (!on) continue;
        icon = art, name = has ? label : "Empty support slot", note = "Support";
        text = "Learn more of a job's skills to get support skills, then equip them in the game's menu.";
        if (has)
            if (const auto it = data_.ability_details.find(row->second); it != data_.ability_details.end()) text = it->second;
    }
    if (name.empty()) text.clear();
    Detail(c, 810, 156, icon, name, note, text);
}

std::vector<const Member*> Fighters(const GameState& s) {
    std::vector<const Member*> all;
    for (int index : s.party)
        if (const Member* m = s.Find(index); m && std::find(all.begin(), all.end(), m) == all.end()) all.push_back(m);
    return all;
}

const Item* Settle(const Data& data, const GameState& s, PartyView& v) {
    const auto list = data.PocketOf(s, Pocket(v.pocket));
    const int count = int(list.size()), pages = std::max(1, (count + kItemRows - 1) / kItemRows);
    if (v.holds > 0) {
        const auto it = std::find_if(list.begin(), list.end(), [&](const auto& held) { return held.first == v.holds; });
        if (it == list.end()) v.holds = 0, v.item = -1;  // used up: nothing takes its place under the finger
        else v.page = int(it - list.begin()) / kItemRows, v.item = int(it - list.begin()) % kItemRows;
    }
    v.page = std::clamp(v.page, 0, pages - 1);
    if (v.item < 0 || !count) return nullptr;
    v.item = std::min(v.item, std::min(kItemRows, count - v.page * kItemRows) - 1);
    v.holds = list[size_t(v.page * kItemRows + v.item)].first;
    return data.ItemOf(v.holds);
}

void Painter::UseView(Canvas& c, int y, const Item& item, const GameState& s, const PartyView& v) {
    Window(c, kPX, y, kPW, 966 - y, .94f);
    Icon(c, Art(data_.Icon(item.icon)), kPX + 22, y + 12, 40, 40, true);
    Fit(c, kPX + 74, float(y + 15), item.name, 27, kGold, float(kUseKeyX - kPX - 94));
    Key(c, kUseKeyX, y + 8, kUseKeyW, kUseKeyH, v.touch ? "Use by touch: On" : "Use by touch: Off", v.touch, 22, false);
    const std::string detail = item.detail.empty() ? "The game has no description for this." : item.detail;
    if (!v.touch) {
        Paragraph(c, kPX + 22, y + 64, kPW - 44, 924 - y - 64, detail, 22, kCream);
        if (item.sells > 0) Write(c, kPX + 22, 930, "Sells for " + Grouped(item.sells) + " leaves", 20, kDim);
        return;
    }
    Paragraph(c, kPX + 22, y + 59, kPW - 44, 846 - y - 59, detail, 22, kCream);
    const auto party = Fighters(s);
    const bool any = std::any_of(party.begin(), party.end(), [&](const Member* m) { return data_.Helps(item, *m); });
    const std::string hint = !any ? "Nobody needs it right now" : item.everyone ? "Tap anyone: it helps the whole party" : "Tap who should get it";
    Fit(c, kPX + 22, 848, v.said.empty() ? hint : v.said, 23, v.said.empty() ? kDim : kGold, kPW - 44);
    for (size_t i = 0; i < party.size(); ++i) {
        const Member& m = *party[i];
        const int x = kPX + 12 + int(i) * kUseStep, w = kUseStep - 8;
        const bool needs = item.everyone ? any : data_.Helps(item, m);
        c.GradientH(x, kUseY, w, kUseH, needs ? Rgba{74, 60, 34, 235} : Rgba{24, 23, 22, 225}, needs ? Rgba{46, 38, 25, 235} : Rgba{16, 15, 15, 225});
        c.Frame(x, kUseY, w, kUseH, 1, needs ? kBright : Rgba{70, 63, 50, 255});
        Portrait32(c, m.character, x + 6, kUseY + 10, 56, needs ? 1.f : .4f);
        const Character* who = data_.CharacterOf(m.character);
        const float left = float(x + 68), room = float(w - 76);
        Fit(c, left, kUseY + 4, who ? who->name : "", 24, needs ? kCream : kDim, room);
        // what it would fill up
        const int hp = data_.Maximum(m, 0), sp = data_.Maximum(m, 1);
        const bool spirit = (item.heals & kHealsSp) && (!(item.heals & kHealsHp) || (m.hp >= hp && m.sp < sp));
        const int now = spirit ? m.sp : m.hp, max = spirit ? sp : hp;
        Fit(c, left, kUseY + 32, std::string(spirit ? "SP " : "HP ") + Grouped(now), 25, needs ? (spirit ? kTeal : kCream) : kDim, room);
        if (max > 0) Bar(c, int(left), kUseY + 65, int(room), float(now) / float(max), spirit ? kTeal : kHpBar);
    }
}

bool Notice::Changed() const {
    return std::any_of(who.begin(), who.end(), [](const Who& w) { return w.hp[0] != w.hp[1] || w.sp[0] != w.sp[1]; });
}
uint64_t Notice::Hash() const {
    if (!item) return 0;
    uint64_t h = 1469598103934665603ull;
    const auto add = [&](int v) { h = (h ^ uint32_t(v)) * 1099511628211ull; };
    add(item), add(left), add(did);
    for (const auto& [stat, by] : stats) add(stat), add(by);
    for (const Who& w : who) add(w.character), add(w.hp[0]), add(w.hp[1]), add(w.sp[0]), add(w.sp[1]);
    return h ? h : 1;
}

void Painter::Tell(Canvas& c, const Notice& n) {
    const Item* item = data_.ItemOf(n.item);
    if (!item || n.who.empty()) return;
    constexpr int x = 14, y = 4, w = kW - 28, h = 98, people = 452;
    c.Fill(0, 0, kW, 106, {0, 0, 0, 255});
    Window(c, x, y, w, h, 1);
    c.Frame(x, y, w, h, 2, kBright);
    Icon(c, Art(data_.Icon(item->icon)), x + 20, y + 21, 56, 56, true);
    static constexpr const char* kDid[] = {"Used ", "Put on ", "Took off "};
    Fit(c, x + 92, y + 14, kDid[n.did] + item->name, 30, kGold, people - x - 116);
    Write(c, x + 92, y + 54, n.did != Notice::kUsed ? (item->slot >= 0 ? kSlotLabels[item->slot] : "") : n.left > 0 ? Grouped(n.left) + " left" : "That was the last one", 24, kDim);
    c.Fill(people - 14, y + 16, 1, h - 32, kLine);
    // one gets the numbers before and after, more of them what each one got
    const bool one = n.who.size() == 1;
    const int step = (x + w - 12 - people) / int(one ? 1 : std::max<size_t>(3, n.who.size()));
    for (size_t i = 0; i < n.who.size(); ++i) {
        const Notice::Who& who = n.who[i];
        const int left = people + int(i) * step, face = one ? 72 : 58;
        const Character* is = data_.CharacterOf(who.character);
        Portrait32(c, who.character, left, y + (h - face) / 2, face);
        const float at = float(left + face + (one ? 18 : 8)), room = float(left + step - 8) - at;
        const bool back = !who.hp[0] && who.hp[1] > 0;
        Fit(c, at, y + 14, (is ? is->name : std::string()) + (one && back ? " is back on their feet" : ""), one ? 28 : 24, kCream, room);
        const auto part = [&](const char* what, const std::array<int, 2>& v) {
            if (v[0] == v[1]) return std::string();
            if (one) return std::string(what) + " " + Grouped(v[0]) + " > " + Grouped(v[1]);
            return std::string(what) + (v[1] > v[0] ? " +" : " -") + Grouped(std::abs(v[1] - v[0]));
        };
        if (n.did != Notice::kUsed) {
            std::string line;
            for (const Attribute& a : kAttributes)
                for (const auto& [stat, by] : n.stats)
                    if (stat == a.stat) line += (line.empty() ? "" : "     ") + data_.Text(a.label) + (by > 0 ? " +" : " -") + Grouped(std::abs(by));
            Fit(c, at, y + 51, line.empty() ? "No attribute changed" : line, 29, line.empty() ? kDim : kBright, room);
            continue;
        }
        const std::string hp = part("HP", who.hp), sp = part("SP", who.sp);
        const std::string got = hp + (hp.empty() || sp.empty() ? "" : one ? "     " : "  ") + sp;
        Fit(c, at, y + 50, got.empty() ? "No change" : got, one ? 32 : 26, got.empty() ? kDim : hp.empty() ? kTeal : kBright, room);
    }
}

void Painter::ItemView(Canvas& c, const GameState& s, const PartyView& v) {
    for (int i = 0; i < kPockets; ++i) Key(c, kPX + i * 163, 190, 156, 52, kPocketNames[i], i == v.pocket, 23);
    const auto list = data_.PocketOf(s, Pocket(v.pocket));
    const int pages = std::max(1, (int(list.size()) + kItemRows - 1) / kItemRows), page = std::clamp(v.page, 0, pages - 1);
    const int count = std::min(kItemRows, int(list.size()) - page * kItemRows), picked = std::min(v.item, count - 1);
    Window(c, kPX, 250, kPW, 440, .94f);
    if (list.empty()) Write(c, kPX + kPW / 2, 446, "Nothing here yet", 26, kDim, Align::Center);
    for (int i = 0; i < count; ++i) {
        const auto& [id, n] = list[size_t(page * kItemRows + i)];
        const Item& item = *data_.ItemOf(id);
        const int x = kPX + 12 + i / 8 * 394, y = 260 + i % 8 * 53, w = 390;
        Row(c, x, y, w, 48, i == picked);
        Icon(c, Art(data_.Icon(item.icon)), x + 8, y + 5, 38, 38, true);
        const std::string number = item.pocket == Pocket::Information ? "" : "\xC3\x97" + std::to_string(n);  // ×
        Write(c, float(x + w - 12), float(y + 10), number, 23, kTeal, Align::Right);
        Fit(c, float(x + 56), float(y + 9), item.name, 24, kCream, float(w - 80) - Width(number, 23));
    }
    if (pages > 1) {
        Key(c, kPX, 700, 220, 52, "Previous", false, 24, page == 0);
        Key(c, kPX + kPW - 220, 700, 220, 52, "Next", false, 24, page + 1 == pages);
        Write(c, kPX + kPW / 2, 711, "Page " + std::to_string(page + 1) + " of " + std::to_string(pages), 24, kCream, Align::Center);
    }
    const int y = kItemTop[pages > 1];
    if (list.empty()) return;
    if (picked < 0) {
        Window(c, kPX, y, kPW, 966 - y, .94f);
        if (!v.said.empty()) Write(c, kPX + kPW / 2, float(y + 50), v.said, 25, kGold, Align::Center);
        Write(c, kPX + kPW / 2, float(y + 94), "Tap an item to read about it", 24, kDim, Align::Center);
        return;
    }
    const auto& [id, n] = list[size_t(page * kItemRows + picked)];
    const Item& item = *data_.ItemOf(id);
    if (item.heals) return UseView(c, y, item, s, v);
    Detail(c, y, 966 - y, data_.Icon(item.icon), item.name, item.sells > 0 ? "Sells for " + Grouped(item.sells) + " leaves" : "",
           item.detail.empty() ? "The game has no description for this." : item.detail);
}

Canvas Painter::Party(const GameState& s, const PartyView& v) {
    const Member* m = Chosen(s, v);
    if (!m) return Journey(s);
    Canvas c(kW, kH);
    Background(c);
    const auto all = s.Roster();
    const auto tavern = [&](const Member& who) { return std::find(s.party.begin(), s.party.end(), who.index) == s.party.end(); };
    // the header: who this is
    const Character* who = data_.CharacterOf(m->character);
    const Job *first = data_.JobOf(m->first_job >= 0 ? m->first_job : who ? who->job : -1), *second = data_.JobOf(m->second_job);
    c.GradientH(0, 0, 900, 104, {0, 0, 0, 210}, {0, 0, 0, 0});
    const std::string& symbol = who ? data_.Icon(who->symbol) : data_.Icon("");
    if (!symbol.empty()) c.BlitFit(Tinted(symbol, {226, 206, 160, 255}), 26, 10, 76, 86);
    Write(c, 114, 10, who ? who->name : "", 50, kCream);
    Write(c, 116, 66, Sentence({first ? first->name : "", second ? second->name : "", tavern(*m) ? "At the tavern" : ""}), 25, kDim);
    Write(c, 1206, 22, Grouped(s.money), 36, kCream, Align::Right);
    Write(c, 1206, 64, "leaves", 22, kDim, Align::Right);
    Rule(c, 0, 106, kW, kLine);

    const bool large = all.size() <= 4;
    for (size_t i = 0; i < all.size() && i < size_t(kRosterSlots); ++i) RosterCard(c, 120 + int(i) * (large ? 212 : 106), *all[i], large, all[i] == m, tavern(*all[i]));
    static constexpr const char* kViewNames[kViews] = {"Gear", "Skills", "Items"};
    for (int i = 0; i < kViews; ++i) Key(c, kPX + i * 272, 120, 264, 58, kViewNames[i], i == v.view, 28);
    if (v.view == kSkills) SkillView(c, *m, v.skill);
    else if (v.view == kItems) ItemView(c, s, v);
    else GearView(c, s, *m, v);
    TabBar(c, kParty);
    return c;
}

// ---- the Tales page ----------------------------------------------------------------------------

TalePick Pick(const Story& story, const TalesView& v) {
    TalePick p;
    if (story.tales.empty()) return p;
    const auto by = [&](auto&& is) {
        const auto it = std::find_if(story.tales.begin(), story.tales.end(), is);
        return it == story.tales.end() ? 0 : int(it - story.tales.begin());
    };
    p.index = v.who > 0 ? by([&](const Tale& t) { return t.character == v.who; }) : by([](const Tale& t) { return !t.purpose.empty(); });
    p.tale = &story.tales[size_t(p.index)];
    const int reached = p.tale->Reached();
    p.chapter = v.chapter > 0 && v.chapter <= reached ? v.chapter : reached;
    if (!p.chapter) return p;
    const int all = int(p.tale->steps[p.chapter - 1].size());
    p.pages = std::max(1, (all + kStepRows - 1) / kStepRows);
    p.page = v.page < 0 ? p.pages - 1 : std::min(v.page, p.pages - 1);
    p.count = std::min(kStepRows, all - p.page * kStepRows);
    p.step = v.step < 0 ? p.count - 1 : std::clamp(v.step, 0, std::max(0, p.count - 1));
    return p;
}
SidePick PickSide(const Story& story, const TalesView& v) {
    SidePick p;
    const int all = int(story.sides.size());
    p.pages = std::max(1, (all + kSideRows - 1) / kSideRows), p.page = std::clamp(v.side_page, 0, p.pages - 1);
    p.count = std::min(kSideRows, all - p.page * kSideRows), p.row = std::clamp(v.side, 0, std::max(0, p.count - 1));
    return p;
}

void Painter::TaleCard(Canvas& c, int y, const Tale& t, bool on) {
    constexpr int x = 24, w = 376, h = 93;
    c.GradientH(x, y, w, h, on ? Rgba{124, 88, 36, 235} : Rgba{0, 0, 0, 175}, on ? Rgba{70, 50, 24, 235} : Rgba{0, 0, 0, 120});
    if (on) Rule(c, x, y, w, kBright), Rule(c, x, y + h - 2, w, kBright);
    const Character* who = data_.CharacterOf(t.character);
    Portrait32(c, t.character, x + 12, y + 10, 72, t.joined ? 1.f : .4f);
    const int left = x + 98, right = x + w - 14;
    const std::string part = t.joined ? std::to_string(t.percent) + "%" : "";
    Write(c, float(right), float(y + 10), part, 23, on ? kBright : kGold, Align::Right);
    Fit(c, float(left), float(y + 6), who ? who->name : "", 27, t.joined || on ? kCream : kDim, float(right - left - 10) - Width(part, 23));
    const bool done = t.chapter > kChapters;
    Fit(c, float(left), float(y + 41), !t.joined ? "Not met yet" : done ? "All chapters finished" : (t.under_way ? "Chapter " : "Next: chapter ") + std::to_string(t.chapter), 22,
        on ? kCream : done ? kTeal : kDim, float(right - left));
    if (t.joined) Bar(c, left, y + 74, right - left, float(t.percent) / 100, done ? kTeal : kHpBar);
}

void Painter::TaleView(Canvas& c, const GameState& s, const TalePick& p, bool meet) {
    const Tale& t = *p.tale;
    // what to do now, or where the next chapter begins
    Window(c, kPX, 174, kPW, 78, .94f);
    const auto strip = [&](const std::string& label, const std::string& text, const std::string& note, Rgba color) {
        Write(c, kPX + 22, 180, label, 20, kGold);
        if (!note.empty()) Write(c, kPX + kPW - 22, 206, note, 25, color, Align::Right);
        Fit(c, kPX + 22, 204, text, 28, kCream, float(kPW - 44) - (note.empty() ? 0 : Width(note, 25) + 20));
    };
    int best = 0;
    for (int index : s.party) if (const Member* m = s.Find(index)) best = std::max(best, m->level);
    const std::string chapter = "Chapter " + std::to_string(t.chapter);
    const std::string advised = t.advised > 0 ? "Recommended Lv " + std::to_string(t.advised) : "";
    const Rgba level = t.advised > best ? kRed : kTeal;
    if (t.chapter > kChapters) strip("Main story", "All four chapters are finished.", "", kCream);
    else if (!t.purpose.empty()) strip("Now playing", t.purpose, chapter, kGold);
    else if (t.under_way) strip("Under way", chapter + " has begun.", "", kCream);
    else if (!t.joined && !meet) strip("Not met yet", "Where to meet them is hidden.", "", kDim);
    else strip(t.joined ? "Next chapter" : "Where to meet them", t.town.empty() ? chapter : t.joined ? chapter + " begins in " + t.town + "." : t.town, advised, level);

    const int reached = t.Reached();
    for (int i = 0; i < kChapters; ++i) Key(c, kPX + 204 * i, 260, 196, 50, "Chapter " + std::to_string(i + 1), i + 1 == p.chapter, 25, i >= reached);
    Window(c, kPX, 318, kPW, 386, .94f);
    if (!p.chapter) {
        Write(c, kPX + kPW / 2, 480, t.joined ? "Nothing in this story yet" : "Their story starts when you meet them", 26, kDim, Align::Center);
        if (!t.joined) Key(c, kMeetX, kMeetY, kMeetW, kMeetH, meet ? "Hide where to meet travelers" : "Show where to meet travelers", meet, 25, false);
        Window(c, kPX, 712, kPW, 254, .94f);
        return;
    }
    const auto& steps = t.steps[p.chapter - 1];
    for (int i = 0; i < p.count; ++i) {
        const TaleStep& step = steps[size_t(p.page * kStepRows + i)];
        const int x = kPX + 12 + i / 9 * 394, y = 327 + i % 9 * 41;
        Row(c, x, y, 390, 38, i == p.step);
        Fit(c, float(x + 12), float(y + 6), step.title, 22, i == p.step ? kCream : Rgba{212, 202, 178, 255}, 366);
    }
    int y = 712;
    if (p.pages > 1) {
        Key(c, kPX, y, 220, 50, "Previous", false, 23, p.page == 0);
        Key(c, kPX + kPW - 220, y, 220, 50, "Next", false, 23, p.page + 1 == p.pages);
        Write(c, kPX + kPW / 2, float(y + 12), "Page " + std::to_string(p.page + 1) + " of " + std::to_string(p.pages), 22, kCream, Align::Center);
        y += 58;
    }
    const TaleStep& step = steps[size_t(p.page * kStepRows + p.step)];
    Detail(c, y, 966 - y, "", step.title, step.place, "");
    Paragraph(c, kPX + 22, y + 62, kPW - 44, 966 - y - 74, step.detail, 25, kCream);
}

void Painter::SidesView(Canvas& c, const Story& story, const SidePick& p) {
    constexpr int rx = 596, rw = 620;
    Window(c, 24, 174, 560, 792, .94f);
    Window(c, rx, 174, rw, 792, .94f);
    const int all = int(story.sides.size()), done = story.Done();
    if (!all) {
        Write(c, 304, 540, "No side stories yet", 28, kCream, Align::Center);
        Paragraph(c, rx + 30, 500, rw - 60, 200, "Side stories show here once you have taken them on.", 25, kDim);
        return;
    }
    Write(c, 44, 184, std::to_string(all - done) + " under way", 24, kGold);
    Write(c, 564, 184, std::to_string(done) + " finished", 24, kDim, Align::Right);
    for (int i = 0; i < p.count; ++i) {
        const SideStory& side = story.sides[size_t(p.page * kSideRows + i)];
        const int y = 222 + 60 * i;
        Row(c, 36, y, 536, 54, i == p.row);
        const std::string note = side.done ? "Finished" : "Under way";
        Write(c, 560, float(y + 15), note, 20, side.done ? kDim : kTeal, Align::Right);
        Fit(c, 50, float(y + 11), side.title, 25, side.done && i != p.row ? Rgba{200, 190, 166, 255} : kCream, 496 - Width(note, 20));
    }
    if (p.pages > 1) {
        Key(c, 36, 896, 150, 58, "Previous", false, 23, p.page == 0);
        Key(c, 422, 896, 150, 58, "Next", false, 23, p.page + 1 == p.pages);
        Write(c, 304, 910, "Page " + std::to_string(p.page + 1) + " of " + std::to_string(p.pages), 22, kCream, Align::Center);
    }
    const SideStory& side = story.sides[size_t(p.page * kSideRows + p.row)];
    constexpr int x = rx + 22, w = rw - 44;
    Fit(c, x, 186, side.title, 32, kGold, w);
    Fit(c, x, 228, Sentence({side.place, side.region != side.place ? side.region : ""}), 23, kDim, w);
    int y = 262;
    if (!side.client.empty()) {
        const std::string& label = data_.Text("eMAINMENU_SUBMISSION_ORDERER");
        Fit(c, x, float(y), (label.empty() ? "Client" : label) + ":  " + side.client, 23, kDim, w);
        y += 34;
    }
    Rule(c, rx + 12, y + 4, rw - 24, kLine);
    const int rows = int(side.items.size()) + (side.money > 0 ? 1 : 0), reward = rows ? 954 - 44 * rows : 954;
    const int bottom = rows ? reward - 46 : 954, middle = side.result.empty() ? bottom : y + 20 + (bottom - y - 20) / 2;
    Paragraph(c, x, y + 20, w, middle - y - 32, side.detail, 25, kCream);
    if (!side.result.empty()) {
        Write(c, x, float(middle), "How it ended", 24, kGold);
        Paragraph(c, x, middle + 36, w, bottom - middle - 48, side.result, 25, kCream);
    }
    if (!rows) return;
    Write(c, x, float(reward - 38), "Reward", 24, kGold);
    y = reward;
    const auto row = [&](const std::string& icon, const std::string& name, const std::string& count) {
        Row(c, rx + 12, y, rw - 24, 40, false);
        if (!icon.empty()) Icon(c, Art(icon), rx + 20, y + 4, 32, 32, true);
        Write(c, float(rx + rw - 26), float(y + 7), count, 23, kTeal, Align::Right);
        Fit(c, float(icon.empty() ? rx + 26 : rx + 62), float(y + 6), name, 24, kCream, float(rw - 110) - Width(count, 23));
        y += 44;
    };
    if (side.money > 0) row("", "Money", Grouped(side.money) + " leaves");
    for (const auto& [id, count] : side.items)
        if (const Item* item = data_.ItemOf(id)) row(data_.Icon(item->icon), item->name, "\xC3\x97" + std::to_string(count));
}

Canvas Painter::TalesPage(const GameState& s, const Story& story, const TalesView& v) {
    Canvas c(kW, kH);
    Background(c);
    Header(c, data_.PlaceAt(s.level, s.level_name), s.money);
    const auto name = [&](const char* label, const char* own) { const std::string& t = data_.Text(label); return t.empty() ? std::string(own) : t; };
    Key(c, 24, 114, 220, 50, name("eMAINMENU_INPUT_GUIDE_MAINMISSION", "Main Story"), !v.sides, 27);
    Key(c, 252, 114, 220, 50, name("eMAINMENU_INPUT_GUIDE_SUBMISSION", "Side Stories"), v.sides, 27);
    TabBar(c, kTales);
    if (!story.known) {
        Write(c, kW / 2, 500, "Opening the journal", 30, kDim, Align::Center);
        return c;
    }
    if (v.sides) {
        SidesView(c, story, PickSide(story, v));
        return c;
    }
    const TalePick p = Pick(story, v);
    for (int i = 0; i < int(story.tales.size()) && i < 8; ++i) TaleCard(c, 174 + 99 * i, story.tales[size_t(i)], i == p.index);
    if (p.tale) TaleView(c, s, p, v.meet);
    return c;
}

namespace {
std::string Effects(const BattleUnit& u) {
    std::string result;
    for (const auto& effect : u.ailments) {
        std::string label = effect.label;
        if (label.starts_with("SPAWN_EFFECT") || label == "BE_THE_FIRST") continue;
        for (size_t i = 0; i < label.size(); ++i) {
            if (label[i] == '_') label[i] = ' ';
            else if (i && label[i - 1] != ' ') label[i] = char(std::tolower(static_cast<unsigned char>(label[i])));
        }
        if (!result.empty()) result += "  ·  ";
        result += label;
        if (effect.turns > 0) result += " " + std::to_string(effect.turns);
    }
    return result;
}

// Enemy animation sheets use a four-column grid. The separate UI portraits use the full texture.
Image EnemyFrame(const Image& sheet) {
    const int side = sheet.w == sheet.h ? sheet.w : sheet.w / 4;
    int left = side, top = side, right = 0, bottom = 0;
    for (int y = 0; y < std::min(side, sheet.h); ++y)
        for (int x = 0; x < side; ++x) {
            if (!sheet.rgba[(size_t(y) * sheet.w + x) * 4 + 3]) continue;
            left = std::min(left, x), right = std::max(right, x + 1);
            top = std::min(top, y), bottom = std::max(bottom, y + 1);
        }
    if (right <= left || bottom <= top) return {};
    Image frame;
    frame.w = right - left, frame.h = bottom - top;
    frame.rgba.resize(size_t(frame.w) * frame.h * 4);
    for (int y = 0; y < frame.h; ++y)
        std::memcpy(&frame.rgba[size_t(y) * frame.w * 4], &sheet.rgba[(size_t(y + top) * sheet.w + left) * 4], frame.w * 4);
    return frame;
}
constexpr const char* kKindIcons[] = {"WeaponIcon_sword", "WeaponIcon_spear", "WeaponIcon_dagger", "WeaponIcon_ax", "WeaponIcon_arrow", "WeaponIcon_cane", "", "",
    "AttributeIcon_FIre", "AttributeIcon_Ice", "AttributeIcon_Thunder", "AttributeIcon_Wind", "AttributeIcon_Light", "AttributeIcon_Dark"};
std::string KindIcon(int kind) { return std::string("Battle/Texture/UiTX_Battle_") + kKindIcons[kind]; }
// What a card is while an action is aimed; kNoAim at any other time.
enum Aim { kNoAim, kCanAim, kAimedAt, kNotFor };
int AimOf(const BattleState& b, uint64_t actor) {
    if (!b.Aiming()) return kNoAim;
    if (std::find(b.targets.begin(), b.targets.end(), actor) == b.targets.end()) return kNotFor;
    return !b.single || actor == b.target ? kAimedAt : kCanAim;
}
} // namespace

const Image& Painter::Portrait(const BattleUnit& unit) {
    static const Image empty;
    if (!unit.enemy) {
        if (unit.id < 1 || unit.id > 8) return empty;
        return Art(std::string("Common/Texture/UiTX_Common_ListCharacter_") + kCodes[unit.id]);
    }
    if (auto it = enemy_art_.find(unit.id); it != enemy_art_.end()) return it->second;
    if (enemy_art_.size() >= 24) enemy_art_.clear();
    Image& frame = enemy_art_[unit.id];
    const Enemy* enemy = data_.EnemyOf(unit.id);
    Image sheet;
    if (enemy && !enemy->texture.empty() && files_.ReadTexture(enemy->texture, sheet) && sheet.ok())
        frame = EnemyFrame(sheet);
    return frame;
}

std::string Painter::UnitName(const BattleUnit& unit) const {
    if (!unit.enemy) {
        const auto* who = data_.CharacterOf(unit.id);
        return who ? who->name : "Traveler";
    }
    const auto& name = data_.Text(unit.name_label);
    if (!name.empty()) return name;
    const auto* enemy = data_.EnemyOf(unit.id);
    return enemy && !enemy->name.empty() ? enemy->name : "Enemy";
}

void Painter::TurnOrder(Canvas& c, const BattleState& battle, bool next) {
    const auto& order = next ? battle.next_order : battle.order;
    const int x = next ? 640 : 24;
    const auto label = next ? "Next turn" : battle.turn > 0 ? "Turn " + std::to_string(battle.turn) : "This turn";
    Write(c, x, 381, label, 23, kGold);
    if (order.empty()) return;
    const int count = std::min(10, int(order.size()));
    const int step = std::min(60, 462 / count), size = step + 6;
    for (int i = 0; i < count; ++i) {
        const BattleUnit* unit = battle.Find(order[i]);
        if (!unit) continue;
        const int left = x + 110 + step * i, top = 394 - size / 2;
        const bool active = !next && unit->actor == battle.active_actor;
        const std::string stem = active ? "Battle/Texture/UiTX_Battle_Oder_Select_" : "Battle/Texture/UiTX_Battle_Oder_";
        Icon(c, Art(stem + "Plate"), left, top, size, size);
        Icon(c, Tinted(stem + "Outline", active ? kBright : kDim), left, top, size, size);
        const auto& portrait = Portrait(*unit);
        const int inset = size / 5;
        if (portrait.ok()) c.BlitFit(portrait, left + inset, top + inset, size - 2 * inset, size - 2 * inset);
        else Write(c, left + size / 2, 381, "?", 24, kCream, Align::Center);
    }
    if (order.size() > size_t(count)) Write(c, x + 575, 383, "+" + std::to_string(order.size() - count), 17, kGold, Align::Right);
}

void Painter::EnemyCard(Canvas& c, const BattleUnit& u, int x, int width, bool active, bool reveal, int aimed) {
    Window(c, x, 66, width, 286, .94f);
    if (active) Rule(c, x + 10, 70, width - 20, kBright);
    const bool wide = width > 500;
    const int art = wide ? std::min(340, width / 3) : width * 2 / 5;
    const int left = x + art + 12, right = x + width - 20;
    const int start = wide ? left : x + 20;
    const int span = right - start;
    const auto& sprite = Portrait(u);
    if (sprite.ok()) {
        const float scale = std::min(float(art - 12) / sprite.w, (wide ? 218.f : 100.f) / sprite.h);
        const int w = int(sprite.w * scale), h = int(sprite.h * scale);
        Icon(c, sprite, x + 10 + (art - w) / 2, (wide ? 207 : 169) - h / 2, w, h, true);
    }
    const auto name = UnitName(u);
    const int room = span - (u.level > 0 ? 61 : 0);
    int font = wide ? 32 : 27;
    while (font > 19 && Width(name, font) > room) --font;
    Write(c, start, 79 + (27 - font) / 2, name, font, active ? kBright : kCream, Align::Left, room);
    if (u.level > 0) Write(c, right, 85, "Lv " + std::to_string(u.level), 19, kDim, Align::Right, 62);
    Icon(c, Art("Battle/Texture/UiTX_Battle_EnmBreake_Icon_001"), left, 121, 64, 64);
    Write(c, left + 32, 134, std::to_string(u.shield), 28, kCream, Align::Center);
    Write(c, left + 67, 126, u.broken ? "Broken" : "Shield", 22, u.broken ? kTeal : kCream, Align::Left, right - left - 67);
    if (u.max_shield > 0)
        Write(c, left + 67, 154, std::to_string(u.shield) + " / " + std::to_string(u.max_shield), 19, kDim);
    Write(c, left, 186, Effects(u), 18, kCream, Align::Left, right - left);
    const bool visible = (reveal || u.analysed) && u.hp >= 0;
    Write(c, start, 216, "HP", 21, kDim);
    const std::string hp = visible ? Grouped(u.hp) + (u.max_hp > 0 ? " / " + Grouped(u.max_hp) : "") : "? ? ?";
    Write(c, right, 212, hp, 24, visible ? kCream : kDim, Align::Right, span - 42);
    if (visible && u.max_hp > 0) Bar(c, start, 245, span, float(u.hp) / u.max_hp, kHpBar);
    else c.Fill(start, 245, span, 6, {77, 74, 68, 255});

    const int count = std::popcount(u.weaknesses);
    const int step = std::min(58, span / std::max(1, count)), size = step - 6;
    int slot = 0;
    for (int i = 0; i < int(std::size(kKindIcons)); ++i) {
        const int bit = 1 << i;
        if (!(u.weaknesses & bit)) continue;
        const int pos = start + slot++ * step;
        const bool known = reveal || (u.discovered & bit);
        const bool locked = known && (u.locked & bit);
        c.Fill(pos, 265, size, size, {0, 0, 0, 200});
        if (known) Icon(c, Art(KindIcon(i)), pos, 265, size, size, true, locked ? .45f : 1.f);
        else Write(c, pos + size / 2, 265 + size / 7, "?", size * .65f, kDim, Align::Center);
        c.Frame(pos, 265, size, size, 2, locked ? kRed : Rgba{75, 70, 62, 255});
        if (locked) Write(c, pos + size / 2, 318, "Locked", 15, kRed, Align::Center, size);
    }
    Aimed(c, x, 66, width, 286, aimed);
}

void Painter::Aimed(Canvas& c, int x, int y, int w, int h, int aimed) {
    if (aimed == kNotFor) c.Fill(x, y, w, h, {0, 0, 0, 150});
    if (aimed == kCanAim) c.Frame(x, y, w, h, 2, kGold);
    if (aimed == kAimedAt) c.Frame(x, y, w, h, 5, kBright);
}

void Painter::PlayerCard(Canvas& c, const BattleUnit& u, int x, int width, bool active, int aimed) {
    Window(c, x, 858, width, 208, .94f);
    if (active) {
        c.GradientH(x + 8, 866, width - 16, 192, {125, 87, 35, 67}, {125, 87, 35, 4});
        Rule(c, x + 10, 862, width - 20, kBright);
    }
    const bool wide = width > 500;
    const int size = wide ? 130 : 72;
    const int name = x + size + 28, right = x + width - 20;
    Icon(c, Portrait(u), x + 16, wide ? 896 : 872, size, size, true, u.dead ? .35f : 1.f);
    Write(c, name, wide ? 893 : 871, UnitName(u), 28, active ? kBright : kCream, Align::Left, right - name);
    Write(c, name, wide ? 941 : 913, "BP", 19, kGold);
    for (int i = 0; i < std::clamp(u.max_bp, 1, 5); ++i)
        Icon(c, Art(i < u.bp ? "Battle/Texture/UiTX_Battle_Dot_Boost003" : "Battle/Texture/UiTX_Battle_Dot_Base002"),
             name + 34 + i * 27, wide ? 939 : 911, 26, 26);
    const int left = wide ? x + width / 2 + 28 : x + 20;
    for (int i = 0; i < 2; ++i) {
        const int value = i ? u.sp : u.hp, maximum = i ? u.max_sp : u.max_hp;
        const int top = wide ? 900 + i * 60 : 948 + i * 43;
        const float ratio = maximum > 0 ? float(value) / maximum : 0;
        const bool low = !i && maximum > 0 && ratio < kLow;
        Write(c, left, top, i ? "SP" : "HP", 21, i ? kTeal : kDim);
        Write(c, right, top - 2, value < 0 ? "?" : Grouped(value) + (maximum > 0 ? " / " + Grouped(maximum) : ""),
              23, low ? kRed : kCream, Align::Right, right - left - 44);
        if (maximum > 0) Bar(c, left, top + 28, right - left, ratio, low ? kLowBar : i ? kTeal : kHpBar);
    }
    Write(c, wide ? name : x + 20, wide ? 982 : 1030, u.dead ? "Incapacitated" : Effects(u), 18,
          u.dead ? kRed : kCream, Align::Left, wide ? left - name - 12 : width - 40);
    Aimed(c, x, 858, width, 208, aimed);
}

std::string Painter::CommandName(const Command& choice) const {
    if (const auto& name = data_.Text(choice.label); !name.empty()) return name;
    if (const auto it = data_.ability_names.find(choice.ability); it != data_.ability_names.end()) return it->second;
    const auto row = data_.item_rows.find(choice.option);
    const Item* item = row == data_.item_rows.end() ? nullptr : data_.ItemOf(row->second);
    return item && !item->name.empty() ? item->name : "Action";
}
std::string Painter::CommandDetail(const Command& choice) const {
    std::string text;
    if (const auto it = data_.ability_details.find(choice.ability); it != data_.ability_details.end()) text = it->second;
    if (const auto row = data_.item_rows.find(choice.option); text.empty() && row != data_.item_rows.end())
        if (const Item* item = data_.ItemOf(row->second)) text = item->detail;
    if (text.empty()) text = data_.Text(choice.detail);
    return text.find_first_of("<{[") == std::string::npos ? text : "";  // (made up by the game as it shows it)
}

void Painter::Choices(Canvas& c, const GameState& s, const BattleView& v) {
    const auto& b = s.battle;
    const bool large = b.Large();
    const int h = large ? kActLargeH : kActH, middle = h / 2, size = large ? 33 : 28, picture = large ? 60 : 44;
    for (int i = 0; i < std::min(kCommandRows, int(b.choices.size())); ++i) {
        const Command& choice = b.choices[size_t(i)];
        const int x = kActX + kActStepX * (i % 3), y = kActY + (large ? kActLargeStepY : kActStepY) * (i / 3), entry = b.first + i;
        const bool armed = entry == v.armed, here = entry == b.cursor;
        c.GradientH(x, y, kActW, h, armed ? Rgba{150, 106, 40, 245} : choice.enabled ? Rgba{56, 50, 41, 235} : Rgba{24, 23, 22, 225},
                    armed ? Rgba{98, 70, 31, 245} : choice.enabled ? Rgba{31, 29, 26, 235} : Rgba{17, 17, 17, 225});
        c.Frame(x, y, kActW, h, armed ? 3 : here ? 2 : 1, armed ? kBright : here ? kGold : Rgba{98, 87, 67, 255});
        const Rgba color = !choice.enabled ? kDim : armed ? kBright : kCream;
        const auto row = data_.item_rows.find(choice.option);
        const Item* item = row == data_.item_rows.end() ? nullptr : data_.ItemOf(row->second);
        // An item's own picture, or the weapon an attack is made with.
        std::string icon = item ? data_.Icon(item->icon) : "";
        if (choice.attack && b.weapon >= 0 && b.weapons[size_t(b.weapon)] < kWeapons) icon = KindIcon(b.weapons[size_t(b.weapon)]);
        int left = x + (large ? 26 : 20);
        if (!icon.empty()) Icon(c, Art(icon), x + 12, y + middle - picture / 2, picture, picture, true, choice.enabled ? 1.f : .4f), left = x + picture + 26;
        std::string note;
        if (item) {
            const auto held = std::find_if(s.bag.begin(), s.bag.end(), [&](const auto& one) { return one.first == row->second; });
            if (held != s.bag.end()) note = "x " + std::to_string(held->second);
        } else if (const auto cost = data_.ability_costs.find(choice.ability); cost != data_.ability_costs.end() && cost->second > 0) {
            note = "SP " + std::to_string(cost->second);
        }
        int right = x + kActW - 16;
        if (!note.empty()) Write(c, right, y + middle - 13, note, 22, choice.enabled ? kTeal : kDim, Align::Right), right -= int(Width(note, 22)) + 14;
        Fit(c, float(left), float(y + middle - (armed ? size + 2 : size * 6 / 10)), CommandName(choice), float(size), color, float(right - left));
        if (armed) Write(c, left, y + middle + 6, "Tap again to confirm", large ? 23 : 19, kCream);
    }
    Write(c, 38, kStripY + 17, "Boost", 26, kGold);
    for (const bool up : {false, true}) {
        const int x = up ? kBoostUpX : kBoostX, cx = x + kBoostW / 2, cy = kStripY + kStripH / 2;
        const Rgba color = (up ? b.boost < b.most_boost : b.boost > 0) ? kCream : Rgba{84, 80, 74, 255};
        Key(c, x, kStripY, kBoostW, kStripH, "", false);
        c.Fill(cx - 14, cy - 2, 28, 5, color);
        if (up) c.Fill(cx - 2, cy - 14, 5, 28, color);
    }
    for (int i = 0; i < 3; ++i) {  // what is on, what there are points for, and the rest
        const bool on = i < b.boost, can = i < b.most_boost;
        Icon(c, Art(on || can ? "Battle/Texture/UiTX_Battle_Dot_Boost003" : "Battle/Texture/UiTX_Battle_Dot_Base002"), (kBoostX + kBoostW + kBoostUpX) / 2 - 18 + 46 * (i - 1), kStripY + 14, 36, 36,
             false, on ? 1.f : can ? .28f : .5f);
    }
    if (b.Pages() > 1) {
        const int page = b.first / kCommandRows;
        Key(c, 752, kStripY, 168, kStripH, "Previous", false, 25, page == 0);
        Write(c, 980, kStripY + 18, std::to_string(page + 1) + " / " + std::to_string(b.Pages()), 24, kCream, Align::Center);
        Key(c, 1040, kStripY, 168, kStripH, "Next", false, 25, page + 1 >= b.Pages());
    } else if (b.menu_step == 0 && b.weapons.size() > 1 && b.weapon >= 0 && b.attack >= 0) {
        Write(c, kWeaponX - 16, kStripY + 17, "Weapon", 26, kGold, Align::Right);
        for (int i = 0; i < int(b.weapons.size()); ++i) {
            Key(c, kWeaponX + kChipStep * i, kStripY, kChipW, kStripH, "", i == b.weapon, 23);
            if (b.weapons[size_t(i)] < kWeapons) Icon(c, Art(KindIcon(b.weapons[size_t(i)])), kWeaponX + kChipStep * i + 18, kStripY + 8, 48, 48, true);
        }
    }
}

void Painter::Aiming(Canvas& c, const BattleState& b) {
    const bool enemies = !b.targets.empty() && b.Find(b.targets.front()) && b.Find(b.targets.front())->enemy;
    Fit(c, 44, 522, CommandName(b.chosen), 36, kCream, 700);
    Paragraph(c, 44, 578, 700, 170, CommandDetail(b.chosen), 25, kCream);
    const std::string hint = !b.single ? "It reaches everyone who is lit." : b.targets.size() < 2 ? "Tap the lit card, or Confirm." : "Tap a card to aim. Tap it again, or Confirm.";
    Rule(c, 36, 768, 736, kLine);
    Fit(c, 44, 788, hint, 24, kGold, 720);
    c.Fill(780, 516, 1, 314, {98, 87, 67, 255});
    const BattleUnit* unit = b.Find(b.targets.size() == 1 ? b.targets.front() : b.target);
    if (unit) {
        const auto& portrait = Portrait(*unit);
        if (portrait.ok()) c.BlitFit(portrait, 904, 512, 200, 150);
        Fit(c, 1004, 676, UnitName(*unit), 32, kBright, 400, Align::Center);
    } else {
        Write(c, 1004, 600, enemies ? "All enemies" : "The whole party", 34, kBright, Align::Center);
    }
    Key(c, 800, 740, 408, 94, "Confirm", true, 34);
}

void Painter::Commands(Canvas& c, const GameState& s, const BattleView& v) {
    const auto& b = s.battle;
    const auto* actor = b.Find(b.active_actor);
    if (!b.CanCommand()) {
        Window(c, 16, 438, 1208, 408, .90f);
        if (actor) {
            const auto& portrait = Portrait(*actor);
            if (portrait.ok()) c.BlitFit(portrait, 530, 489, 180, 162);
            Write(c, 620, 676, UnitName(*actor), 36, kCream, Align::Center);
        }
        Write(c, 620, actor ? 738 : 618, b.flow == 6 ? "Enemy turn" : "Waiting for your turn", 26, kGold, Align::Center);
        return;
    }
    Window(c, 16, 438, 1208, 408, .96f);
    std::string title = b.menu_step == 0 ? "Choose an action" : b.menu_step == 4 ? "Confirm choice" : b.menu_step == 3 ? (b.single ? "Choose a target" : "Ready") : data_.Text(b.menu_name);
    if (title.empty()) title = "Choose an action";
    if (actor) title = Sentence({UnitName(*actor), title});
    const float end = Fit(c, 38, 456, title, 31, kGold, 560);
    if (b.menu_step >= 1 && b.menu_step <= 3) Key(c, 1024, 446, 184, 58, "Back", false, 27, false);
    if (!v.said.empty()) Fit(c, b.menu_step == 0 ? 1200 : 1004, 461, v.said, 25, kBright, (b.menu_step == 0 ? 1200.f : 1004.f) - 38 - std::max(end, 200.f) - 24, Align::Right);
    if (b.Choosing()) return Choices(c, s, v);
    if (b.Aiming()) return Aiming(c, b);
    Write(c, 620, 560, "Are you sure?", 34, kCream, Align::Center);
    Key(c, 232, 660, 376, 96, "Yes", b.answer == 0, 34, false);
    Key(c, 632, 660, 376, 96, "No", b.answer == 1, 34, false);
}

Canvas Painter::Battle(const GameState& s, const BattleView& v) {
    const auto& battle = s.battle;
    const int page = v.page;
    if (!battle.Active()) return Journey(s);
    Canvas c(kW, kH);
    Background(c);
    const int enemies = int(battle.enemies.size());
    const int pages = (enemies + kEnemyCols - 1) / kEnemyCols;
    Write(c, 26, 13, "Enemies  " + std::to_string(enemies), 30, kCream);
    if (pages > 1) {
        Write(c, 436, 18, "Previous", 23, page > 0 ? kGold : kDim, Align::Center);
        Write(c, 577, 18, std::to_string(page + 1) + " / " + std::to_string(pages), 22, kCream, Align::Center);
        Write(c, 710, 18, "Next", 23, page + 1 < pages ? kGold : kDim, Align::Center);
    }
    c.Frame(896, 6, 328, 52, 1, kLine);
    Write(c, 1060, 18, v.reveal ? "Hide spoilers" : "Reveal HP & weaknesses", 22, kGold, Align::Center);
    const uint64_t acting = battle.Aiming() ? 0 : battle.active_actor;
    const int count = std::min(kEnemyCols, enemies - page * kEnemyCols);
    for (int i = 0; i < count; ++i) {
        const auto& unit = battle.enemies[page * kEnemyCols + i];
        const int step = 1220 / count;
        EnemyCard(c, unit, 16 + i * step, step - 12, unit.actor == acting, v.reveal, AimOf(battle, unit.actor));
    }
    c.Fill(0, 360, kW, 68, {0, 0, 0, 180});
    TurnOrder(c, battle, false);
    TurnOrder(c, battle, true);
    Commands(c, s, v);
    const int players = int(battle.players.size());
    for (int i = 0; i < players; ++i) {
        const auto& unit = battle.players[i];
        const int step = 1220 / players;
        PlayerCard(c, unit, 16 + i * step, step - 12, unit.actor == acting, AimOf(battle, unit.actor));
    }
    return c;
}

// ---- the Map page ------------------------------------------------------------------------------

namespace {
constexpr Rgba kGoal{120, 232, 120, 255};
constexpr int kCardHead = 92, kCardRow = 45, kCardTitle = 36;
void SideMark(Canvas& c, float x, float y, float r) {  // a gold disc with an exclamation mark
    const auto box = [&](float dx, float dy, float w, float h) { c.Fill(int(std::lround(x + dx * r)), int(std::lround(y + dy * r)), std::max(2, int(std::lround(w * r))), std::max(2, int(std::lround(h * r))), {24, 18, 8, 255}); };
    c.Disc(x, y, r * 1.2f, {0, 0, 0, 220});
    c.Disc(x, y, r, kGold);
    box(-.16f, -.62f, .32f, .74f), box(-.16f, .3f, .32f, .32f);
}
}

std::string PinLook::Key() const {
    char b[64];
    std::snprintf(b, sizeof b, ":%d:%d:%d:%d:%d:%d:%d", int(kind), int(here), int(goal), int(picked), int(side), who[0], who[1]);
    return icon + b;
}
bool PinLook::Parse(const std::string& key, PinLook& out) {
    const size_t at = key.find(':');
    int v[7]{};
    if (at == std::string::npos || !at || std::sscanf(key.c_str() + at, ":%d:%d:%d:%d:%d:%d:%d", v, v + 1, v + 2, v + 3, v + 4, v + 5, v + 6) != 7) return false;
    out.icon = key.substr(0, at), out.kind = PlaceKind(std::clamp(v[0], 0, 3));
    out.here = v[1] != 0, out.goal = v[2] != 0, out.picked = v[3] != 0, out.side = v[4] != 0, out.who[0] = v[5], out.who[1] = v[6];
    return true;
}

Canvas Painter::MapPage(const GameState& s, bool ready) {
    Canvas c(kW, kH);
    Background(c);
    Header(c, data_.PlaceAt(s.level, s.level_name), s.money);
    Key(c, 24, 114, 220, 50, "Where I am", false, 27, false);
    Key(c, 252, 114, 220, 50, "Whole map", false, 27, false);
    TabBar(c, kMap);
    c.Fill(kMapX, kMapY, kMapW, kMapH, {0, 0, 0, 255});
    c.Frame(kMapX - 1, kMapY - 1, kMapW + 2, kMapH + 2, 1, {98, 87, 67, 255});
    if (!ready) Write(c, kW / 2, 540, "Unrolling the map", 30, kDim, Align::Center);
    // what the marks mean
    int x = 500;
    const auto mark = [&](int width, const char* text, const auto& draw) {
        draw(float(x + 17), 139.f);
        Fit(c, float(x + 40), 126, text, 22, kDim, float(width - 48));
        x += width;
    };
    mark(184, "You are here", [&](float cx, float cy) { c.Ring(cx, cy, 9, 14, kHere); });
    mark(160, "Story goal", [&](float cx, float cy) { c.Ring(cx, cy, 9, 14, kGoal); });
    mark(160, "Side story", [&](float cx, float cy) { SideMark(c, cx, cy, 13); });
    int who = 0;
    for (const Member* m : s.Roster()) if (!who) who = m->character;
    mark(212, "A chapter begins", [&](float cx, float cy) { Portrait32(c, who, int(cx) - 16, int(cy) - 16, 32); });
    return c;
}

// The game's own picture of the land, as dark as its menu shows it, with edges that fade into the black around it.
Canvas Painter::Land() {
    constexpr int w = kLandSpanX, h = kLandSpanY, edge = 52;
    static_assert(size_t(w) * h * 4 <= (16u << 20), "the runtime takes no larger picture from a module");
    Canvas c(w, h);
    c.Clear({0, 0, 0, 255});
    Image land;  // (large, and only needed this once)
    if (!files_.ReadTexture("UI/worldmap/Texture/UiTX_worldmap_map", land)) return c;
    const auto sx = [&](int x) { return (x + kLandW / 2) * land.w / kLandW; };
    const auto sy = [&](int y) { return (y + kLandH / 2) * land.h / kLandH; };
    c.Blit(land, 0, 0, w, h, 1.f, {190, 190, 190, 255}, sx(kLandX0), sy(kLandY0), sx(kLandX1) - sx(kLandX0), sy(kLandY1) - sy(kLandY0));
    c.GradientH(0, 0, edge, h, {0, 0, 0, 255}, {0, 0, 0, 0}), c.GradientH(w - edge, 0, edge, h, {0, 0, 0, 0}, {0, 0, 0, 255});
    c.GradientV(0, 0, w, edge, {0, 0, 0, 255}, {0, 0, 0, 0}), c.GradientV(0, h - edge, w, edge, {0, 0, 0, 0}, {0, 0, 0, 255});
    return c;
}

Canvas Painter::Pin(const PinLook& look) {
    Canvas c(kPin, kPin);
    constexpr float mid = kPin / 2.f;
    const int size = look.kind == PlaceKind::Town ? 88 : look.kind == PlaceKind::Dungeon ? 76 : 54;
    const float ring = float(size) / 2 + 8;
    if (look.here || look.goal || look.picked) {
        const Rgba color = look.here ? kHere : look.goal ? kGoal : kCream;
        c.Disc(mid, mid, ring, {0, 0, 0, 120});
        c.Ring(mid, mid, ring - 1, ring + 10, {0, 0, 0, 190});
        c.Ring(mid, mid, ring + 1, ring + 8, color);
        if (look.here && look.goal) c.Ring(mid, mid, ring + 9, ring + 14, kGoal);
        if (look.picked && (look.here || look.goal)) c.Ring(mid, mid, ring - 5, ring - 1, kCream);
    }
    else {  // a soft shade, so that a white icon stands out on pale land
        for (int i = 0; i < 6; ++i) c.Disc(mid, mid, float(size) * (.62f - .05f * float(i)), {0, 0, 0, 30});
    }
    Icon(c, Art(data_.Icon(look.icon)), int(mid) - size / 2, int(mid) - size / 2, size, size, true);
    for (int i = 0; i < 2; ++i) {
        if (!look.who[i]) continue;
        const int y = i ? 92 : 8;
        c.Disc(128, float(y + 29), 29, {0, 0, 0, 210});
        Portrait32(c, look.who[i], 102, y + 3, 52);
    }
    if (look.side) SideMark(c, 34, 40, 21);
    return c;
}

// A town's name, under its pin: the picture is square and has the place in its middle, like the pin's.
Canvas Painter::PlaceName(const std::string& name) {
    Canvas c(2 * kPin, 2 * kPin);
    const float size = 38, half = std::min(float(kPin) - 4, Width(name, size) / 2);
    for (const auto& [dx, dy] : {std::pair{-2, 0}, {2, 0}, {0, -2}, {0, 2}, {2, 2}, {-2, -2}, {2, -2}, {-2, 2}})
        Fit(c, float(kPin + dx), float(kPin + 46 + dy), name, size, {0, 0, 0, 220}, 2 * half, Align::Center);
    Fit(c, kPin, kPin + 46, name, size, {250, 242, 220, 255}, 2 * half, Align::Center);
    return c;
}

int CardHeight(const Spot& spot, const SpotFacts& facts) {
    const int marks = int(spot.here) + int(spot.goal), stores = std::min(kCardStores, int(facts.stores.size()));
    const int rows = marks + (!spot.visited ? 1 : facts.known ? 2 + stores : 1);
    const int starts = std::min(2, int(spot.starts.size())), sides = std::min(kCardSides, int(spot.sides.size()));
    return std::min(kCardH, kCardHead + rows * kCardRow + (starts ? kCardTitle + starts * (kCardRow + 4) : 0) + (sides ? kCardTitle + sides * kCardRow : 0) + 10);
}

Canvas Painter::Card(const GameState& s, const Site& site, const Spot& spot, const SpotFacts& facts) {
    Canvas c(kCardW, kCardH);
    const int h = CardHeight(spot, facts);
    c.Fill(0, 0, kCardW, h, {0, 0, 0, 255});
    Window(c, 0, 0, kCardW, h, .96f);
    c.Frame(0, 0, kCardW, h, 1, {98, 87, 67, 255});
    Fit(c, 20, 11, site.name, 33, kCream, float(kCardW - 100));
    const char* kind = site.kind == PlaceKind::Town ? "Town" : site.kind == PlaceKind::Field ? "Field" : "Dungeon";
    Fit(c, 21, 52, Sentence({site.region, kind}), 22, kDim, float(kCardW - 100));
    Key(c, kCardW - 66, 14, 52, 52, "X", false, 27, false);
    Rule(c, 10, 84, kCardW - 20, kLine);
    int y = kCardHead;
    const auto row = [&](const std::string* icon, const std::string& name, const std::string& value, Rgba left, Rgba right) {
        int x = 22;
        if (icon && !icon->empty()) Icon(c, Art(*icon), 20, y + 6, 32, 32, true), x = 64;
        const float used = value.empty() ? 0 : Width(value, 24) + 16;
        if (!value.empty()) Write(c, kCardW - 22, float(y + 7), value, 24, right, Align::Right);
        Fit(c, float(x), float(y + 7), name, 24, left, float(kCardW - 22 - x) - used);
        y += kCardRow;
    };
    const auto title = [&](const char* text) {
        Rule(c, 10, y + 1, kCardW - 20, {120, 106, 78, 255});
        Write(c, 22, float(y + 8), text, 20, kGold), y += kCardTitle;
    };
    int best = 0;
    for (int index : s.party) if (const Member* m = s.Find(index)) best = std::max(best, m->level);
    if (spot.here) row(nullptr, "You are here", "", kHere, kCream);
    if (spot.goal) row(nullptr, "Your story leads here", "", kGoal, kCream);
    if (!spot.visited) {
        row(nullptr, "Not visited yet", "", kDim, kDim);
    } else if (!facts.known) {
        row(nullptr, "Looking around", "", kDim, kDim);
    } else {
        row(nullptr, "Danger", facts.danger > 0 ? "Level " + std::to_string(facts.danger) : "None", kDim, facts.danger > best ? kRed : kCream);
        const bool all = facts.all && facts.chests && facts.opened == facts.chests;
        row(nullptr, "Chests", !facts.all ? (facts.opened ? std::to_string(facts.opened) + " opened" : "None opened yet") : facts.chests ? std::to_string(facts.opened) + " of " + std::to_string(facts.chests) + " opened" : "None", kDim, all ? kTeal : kCream);
        for (int i = 0; i < std::min(kCardStores, int(facts.stores.size())); ++i) {
            const auto& [trade, name] = facts.stores[size_t(i)];
            row(&data_.Icon(kStoreIcons[int(trade)]), name, "", kCream, kCream);
        }
    }
    if (!spot.starts.empty()) title("Chapters that begin here");
    for (size_t i = 0; i < spot.starts.size() && i < 2; ++i) {
        const Start& t = spot.starts[i];
        const Character* who = data_.CharacterOf(t.character);
        Portrait32(c, t.character, 18, y + 2, 40);
        const std::string level = t.advised > 0 ? "Lv " + std::to_string(t.advised) : "";
        Write(c, kCardW - 22, float(y + 8), level, 24, t.advised > best ? kRed : kTeal, Align::Right);
        Fit(c, 68, float(y + 8), t.joined ? (who ? who->name : "") + ", chapter " + std::to_string(t.chapter) : "Meet " + (who ? who->name : ""), 24, kCream, float(kCardW - 106) - Width(level, 24));
        y += kCardRow + 4;
    }
    if (!spot.sides.empty()) title("Side stories under way");
    for (size_t i = 0; i < spot.sides.size() && i < size_t(kCardSides); ++i) {
        const size_t more = spot.sides.size() - i;
        const bool last = i + 1 == size_t(kCardSides) && more > 1;
        row(nullptr, last ? "and " + std::to_string(more) + " more" : spot.sides[i], "", last ? kDim : kCream, kCream);
    }
    return c;
}

Canvas Painter::Waiting(const std::string& line) {
    Canvas c(kW, kH);
    Background(c);
    const Image& e = Tinted("MainMenu/Texture/UiTX_MainMenu_AreaEmblem_All", {150, 134, 98, 255});
    if (e.ok()) c.Blit(e, kW / 2 - e.w * 180 / e.h / 2, 330, e.w * 180 / e.h, 180);
    Rule(c, kW / 2 - 280, 556, 560, kLine);
    Write(c, kW / 2, 580, line, 34, kCream, Align::Center, kW - 120);
    return c;
}

} // namespace ot1
