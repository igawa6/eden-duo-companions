// SPDX-FileCopyrightText: Copyright 2026 Eden DSMod fork
// SPDX-License-Identifier: GPL-3.0-or-later

// The Adventure pages' pictures (keys hub:*, see ctr_art.h), composed from the hub's own art.

#include "ctr_art.h"
#include "ctr_draw.h"
#include "ctr_hub.h"

#include <cstdlib>

namespace CtrArt {
using namespace Draw;
using namespace CtrHub;

namespace {

constexpr const char* HubPak = "archives/juicedomain_hub.pak";
constexpr const char* PermPak = "archives/juicedomain_permanent.pak";
constexpr const char* RacePak = "archives/juicedomain_race.pak";
constexpr const char* LevelPak = "archives/h100_hub.pak";

// the world page's scale: the five areas span 62960 x 76560 world units
constexpr float WorldLeft = -40400, WorldTop = 40260, WorldScale = 842.0f / 76560;

constexpr Rgb Orange{255, 150, 20}, Sky{70, 196, 255}, Lime{96, 214, 62}, Slate{128, 140, 166};
constexpr Rgb Deep{9, 28, 66}, Mist{178, 200, 228};
constexpr Rgb StateColour(State s) {
    return s == State::Open ? Orange : s == State::Won ? Sky : s == State::Complete ? Lime : Slate;
}
/// The tokens' and gems' colours, for the shape of a missing one.
constexpr Rgb GiftColour[ColourCount]{{255, 96, 96}, {90, 180, 255}, {224, 110, 255}, {96, 236, 96}, {255, 214, 64}};
constexpr Rgb AreaColour[AreaCount + 1]{{}, {238, 206, 120}, {128, 216, 130}, {232, 158, 96}, {158, 218, 250}, {206, 156, 240}};

Image Fit(const Image& src, int w, int h) {
    const Image t = Trim(src);
    const float s = std::min(static_cast<float>(w) / t.width, static_cast<float>(h) / t.height);
    return Pad(Resize(t, std::max(1, static_cast<int>(t.width * s)), std::max(1, static_cast<int>(t.height * s))), w, h, 1, 1);
}

/// A leaning box (the menus' parallelogram): edges lean by `lean` px, rim of `rim` px.
Image Slab(int w, int h, Rgb fill, float alpha, float lean, float rim = 0, Rgb rim_colour = White) {
    Image p = Blank(w, h);
    for (int y = 0; y < h; ++y) {
        const float t = static_cast<float>(y) / std::max(1, h - 1);
        const float l = lean * (1 - t), r = w - 1 - lean * t;
        for (int x = 0; x < w; ++x) {
            const float in = std::min({x - l, r - x, static_cast<float>(y), static_cast<float>(h - 1 - y)}) + 0.5f;
            if (in <= 0)
                continue;
            const bool edge = in < rim;
            const Rgb c = edge ? rim_colour : fill;
            u8* d = &p.rgba[(static_cast<std::size_t>(y) * w + x) * 4];
            d[0] = static_cast<u8>(c.r), d[1] = static_cast<u8>(c.g), d[2] = static_cast<u8>(c.b);
            d[3] = static_cast<u8>(255 * std::min(1.0f, in) * (edge ? 1.0f : alpha));
        }
    }
    return p;
}

/// A white-to-grey picture multiplied by a colour (the hub icons' fills).
Image Colour(Image i, Rgb c) {
    for (std::size_t k = 0; k + 3 < i.rgba.size(); k += 4) {
        i.rgba[k] = static_cast<u8>(i.rgba[k] * c.r / 255);
        i.rgba[k + 1] = static_cast<u8>(i.rgba[k + 1] * c.g / 255);
        i.rgba[k + 2] = static_cast<u8>(i.rgba[k + 2] * c.b / 255);
    }
    return i;
}

void OverMid(Image& dst, const Image& src, float cx, float cy, float opacity = 1) {
    Over(dst, src, static_cast<int>(std::lround(cx - src.width / 2.0f)),
         static_cast<int>(std::lround(cy - src.height / 2.0f)), opacity);
}

std::string UpperAscii(std::string s) {
    for (char& c : s)
        if (static_cast<unsigned char>(c) < 0x80)
            c = static_cast<char>(std::toupper(static_cast<unsigned char>(c)));
    return s;
}

/// Text in `f`, narrowed to `max_w` when longer.
Image Line(const CtrAlchemy::Font& f, std::string_view text, int px, Rgb fill, int max_w, Rgb outline = Deep) {
    Image t = Text(f, text, px, fill, outline, nullptr, 0.06f);
    if (static_cast<int>(t.width) > max_w)
        t = Resize(t, max_w, static_cast<int>(t.height));
    return t;
}

/// The game's name when the font can draw all of it, else ours.
std::string NameOf(const CtrAlchemy::Font& f, const std::string& game, std::string_view ours) {
    const std::string s = UpperAscii(game);
    bool ok = !s.empty() && s.size() <= 40;
    for (const auto cp : Utf8(s))
        ok = ok && (cp == ' ' || f.glyphs.contains(cp));
    return ok ? s : UpperAscii(std::string{ours});
}

std::string ZoneName(const CtrAlchemy::Font& f, const Progress& p, const Zone& z) {
    if (z.kind == Kind::Boss)
        return NameOf(f, p.bosses[z.track], z.name);
    if (z.kind == Kind::Cup)
        return UpperAscii(std::string{z.name});
    return NameOf(f, p.names[z.track], Tracks[z.track].name);
}

} // namespace

void HubWorldPoint(float x, float y, float& px, float& py) {
    px = HubWorldX + (x - WorldLeft) * WorldScale;
    py = HubWorldY + (WorldTop - y) * WorldScale;
}

struct Library::HubIcons {
    Image trophy, key, check, lock, star;
    Image relic[3]; ///< sapphire, gold, platinum
    Image token[ColourCount], gem[ColourCount];
    Image pad, pad_bg, boss, boss_bg, arena, exit, exit_bg;
    bool complete{};
};

std::optional<Image> Library::HubSprite(const EdenDsmodHostApi& host, std::string_view name) {
    const auto sheet = Texture(host, HubPak, {name});
    if (!sheet || sheet->width < 64 || sheet->height < 64)
        return std::nullopt;
    const std::uint32_t cell = std::max(1u, sheet->width / 8);
    Image c = Blank(static_cast<int>(cell), static_cast<int>(cell));
    for (std::uint32_t y = 0; y < cell; ++y)
        std::memcpy(&c.rgba[static_cast<std::size_t>(y) * cell * 4],
                    &sheet->rgba[static_cast<std::size_t>(y) * sheet->width * 4], cell * 4);
    return c;
}

std::shared_ptr<const Library::HubIcons> Library::Icons(const EdenDsmodHostApi& host) {
    {
        std::lock_guard lock{mutex};
        if (hub_icons)
            return hub_icons;
    }
    auto i = std::make_shared<HubIcons>();
    i->complete = true;
    const auto take = [&](Image& to, const char* pak, std::string_view name) {
        if (auto t = Texture(host, pak, {name}))
            to = std::move(*t);
        else
            to = Blank(8, 8), i->complete = false;
    };
    take(i->trophy, HubPak, "octane_ui_hub_ico_trophy`");
    take(i->key, HubPak, "octane_ui_hud_ico_key`");
    take(i->star, HubPak, "octane_ui_hud_ico_star`");
    take(i->check, HubPak, "minimaps_hub_icon_check`");
    take(i->pad, HubPak, "minimaps_hub_icon_pad`");
    take(i->pad_bg, HubPak, "minimaps_hub_icon_pad_bg`");
    take(i->boss, HubPak, "minimaps_hub_icon_boss`");
    take(i->boss_bg, HubPak, "minimaps_hub_icon_boss_bg`");
    take(i->arena, HubPak, "minimaps_hub_icon_arena`");
    take(i->exit, HubPak, "minimaps_hub_icon_exit`");
    take(i->exit_bg, HubPak, "minimaps_hub_icon_exit_bg`");
    take(i->lock, PermPak, "octane_ui_ico_lock`");
    take(i->relic[0], RacePak, "octane_ui_hud_ico_relic_sapphire`");
    take(i->relic[1], RacePak, "octane_ui_hud_ico_relic_gold`");
    take(i->relic[2], RacePak, "octane_ui_hud_ico_relic_platinum`");
    static constexpr const char* Names[ColourCount]{"red", "blue", "purple", "green", "yellow"};
    for (int c = 0; c < ColourCount; ++c)
        for (const bool gem : {false, true}) {
            Image& to = gem ? i->gem[c] : i->token[c];
            if (auto s = HubSprite(host, std::string(gem ? "spritesheet_gem_" : "spritesheet_ctr_token_") + Names[c] + "`"))
                to = std::move(*s);
            else
                to = Blank(8, 8), i->complete = false;
        }
    std::lock_guard lock{mutex};
    if (i->complete) // otherwise tried again with the next picture
        hub_icons = i;
    return i;
}

void Library::SetHub(std::shared_ptr<const Progress> p) {
    const std::uint64_t h = p->Hash();
    std::lock_guard lock{mutex};
    std::erase_if(hub_progress, [h](const auto& e) { return e.first == h; });
    hub_progress.emplace_back(h, std::move(p));
    if (hub_progress.size() > 4) // pictures still being loaded for the previous state
        hub_progress.erase(hub_progress.begin());
}

bool Library::HubAreaPoint(int area, float x, float y, float& px, float& py) {
    if (area < 1 || area > AreaCount)
        return false;
    std::lock_guard lock{mutex};
    const HubView& v = hub_views[area];
    if (v.scale <= 0)
        return false;
    float tu, tv;
    ProjectToArea(Areas[area], x, y, tu, tv);
    px = v.x + tu * v.scale;
    py = v.y + tv * v.scale;
    return tu > -0.1f && tu < 1.1f && tv > -0.1f && tv < 1.1f;
}

std::shared_ptr<const Image> Library::LoadHub(const EdenDsmodHostApi& host, const std::string& what) {
    const auto out = [](Image&& i) { return std::make_shared<const Image>(std::move(i)); };
    const auto parts = Split(what, ':', 3);
    const std::string& kind = parts[0];
    const auto* xl = FontFor(host, "ZoinksXL_Outline");
    const auto* zo = FontFor(host, "Zoinks_Outline");
    if (!xl || !zo)
        return nullptr;

    if (kind == "bg" && parts.size() == 1)
        return out(PatternBackdrop(host, PermPak, {"raceselect_bg_pattern_adventure"}, true));
    if (kind == "tabs" && parts.size() == 2) {
        const int sel = std::atoi(parts[1].c_str());
        Image img = Blank(CanvasW, HubTabsH);
        static constexpr const char* Labels[]{"AREA", "WORLD", "COLLECTION"};
        constexpr int W = CanvasW / 3;
        for (int i = 0; i < 3; ++i) {
            const bool on = i == sel;
            Over(img, Slab(W - 12, HubTabsH - 20, on ? White : Navy, on ? 1.0f : 0.82f, 22, on ? 0 : 4, Mist), i * W + 8, 8);
            OverMid(img, Text(*xl, Labels[i], 50, on ? Navy : White, on ? White : Ink, nullptr, 0.1f, on ? 0 : -1),
                    i * W + W / 2.0f, 8 + (HubTabsH - 20) / 2.0f);
        }
        return out(std::move(img));
    }

    // the rest shows a progress: area:<n>:<hash>, others <kind>:<hash>
    const bool is_area = kind == "area" && parts.size() == 3;
    if (!is_area && parts.size() != 2)
        return nullptr;
    const std::uint64_t hash = std::strtoull(parts.back().c_str(), nullptr, 16);
    std::shared_ptr<const Progress> progress;
    {
        std::lock_guard lock{mutex};
        for (const auto& [h, p] : hub_progress)
            if (h == hash)
                progress = p;
    }
    const auto icons = Icons(host);
    if (!progress || !icons)
        return nullptr;
    const Progress& p = *progress;
    const HubIcons& ic = *icons;

    // one collectible: in colour when collected, else its dark shape (with a lock while closed)
    const auto item = [&](Image& dst, const Image& icon, int cx, int cy, int size, bool have, bool open = true,
                          Rgb shape = Mist) {
        const Image i = Fit(icon, size, size);
        if (have) {
            OverMid(dst, i, static_cast<float>(cx), static_cast<float>(cy));
            return;
        }
        OverMid(dst, Tint(i, shape), static_cast<float>(cx), static_cast<float>(cy), 0.32f);
        if (!open)
            OverMid(dst, Fit(ic.lock, size / 2, size / 2), cx + size * 0.18f, cy + size * 0.2f, 0.95f);
    };
    const auto relics = [&](Image& dst, std::uint32_t have, int cx, int cy, int size, int dx, bool open) {
        constexpr std::uint32_t Tier[]{RelicSapphire, RelicGold, RelicPlatinum};
        for (int t = 0; t < 3; ++t)
            item(dst, ic.relic[t], cx + t * dx, cy, size, HasRelic(have, Tier[t]), open);
    };
    // a warp pad as the hub map draws it: circle, star (boss) or diamond (arena), by state
    const auto pad = [&](Image& dst, const Zone& z, int number, float cx, float cy, int size) {
        const State s = ZoneState(p, z);
        const Rgb c = StateColour(s);
        if (z.kind == Kind::Arena) {
            OverMid(dst, Resize(Colour(ic.arena, c), size * 2, size * 2), cx, cy);
        } else if (z.kind == Kind::Boss) {
            OverMid(dst, Resize(Colour(ic.boss_bg, c), size * 2, size * 2), cx, cy);
            OverMid(dst, Resize(ic.boss, size * 2, size * 2), cx, cy);
        } else {
            OverMid(dst, Resize(Colour(ic.pad_bg, c), size * 2, size * 2), cx, cy);
            OverMid(dst, Resize(ic.pad, size * 2, size * 2), cx, cy);
        }
        if (number > 0)
            OverMid(dst, Text(*xl, std::to_string(number), size * 5 / 8, White, Ink, nullptr, 0, 2.5f), cx, cy + 1);
    };
    const auto count = [&](const Image& icon, int have, int total, int h) {
        const Image i = Fit(icon, h, h);
        const Image t = Text(*xl, std::to_string(have) + "/" + std::to_string(total), h * 7 / 10,
                             have >= total ? Lime : White, Ink, nullptr, 0.08f);
        Image r = Blank(h + 6 + static_cast<int>(t.width), h);
        Over(r, i, 0, 0);
        Over(r, t, h + 6, (h - static_cast<int>(t.height)) / 2);
        return r;
    };

    if (kind == "bar") {
        Image img = Blank(CanvasW, HubBarH);
        Over(img, Slab(CanvasW + 40, HubBarH - 8, Navy, 0.85f, 0), -20, 0);
        const Image* icon[]{&ic.trophy, &ic.token[Red], &ic.relic[0], &ic.key, &ic.gem[Blue]};
        const int have[]{p.trophies, p.Tokens(), p.Relics(), p.keys, p.Gems()};
        constexpr int Total[]{TrophyTotal, TokenTotal, RelicTotal, KeyTotal, GemTotal};
        constexpr int X[]{24, 262, 502, 742, 938};
        for (int i = 0; i < 5; ++i)
            Over(img, count(*icon[i], have[i], Total[i], 72), X[i], 10);
        return out(std::move(img));
    }

    // an area's map in its colour over a soft shadow, scaled by `s`
    const auto ribbon = [&](int area, int w, int h, float shade) -> std::optional<std::pair<Image, Image>> {
        auto tex = Texture(host, LevelPak, {std::string(Areas[area].texture) + "`"});
        if (!tex)
            return std::nullopt;
        Image shape = Resize(*tex, w, h);
        for (std::size_t k = 3; k < shape.rgba.size(); k += 4)
            shape.rgba[k] = static_cast<u8>(std::min(255.0f, shape.rgba[k] * 1.6f));
        const Rgb c = AreaColour[area];
        return std::pair{Tint(shape, {c.r * shade, c.g * shade, c.b * shade}), Tint(shape, Deep)};
    };

    if (is_area) {
        const int area = std::atoi(parts[1].c_str());
        if (area < 1 || area > AreaCount)
            return nullptr;
        Image img = Blank(CanvasW, HubPicH);
        // title: < AREA NAME > and its tally
        const Tally t = AreaTally(p, area);
        Over(img, Slab(CanvasW - 40, HubTitleH - 10, Navy, 0.72f, 14), 20, 2);
        if (auto l = Texture(host, PermPak, {"octane_ui_ico_arrow_left"}))
            OverMid(img, Fit(*l, 52, 52), 20 + HubArrowW / 2.0f, 39);
        if (auto r = Texture(host, PermPak, {"octane_ui_ico_arrow_right"}))
            OverMid(img, Fit(*r, 52, 52), CanvasW - 20 - HubArrowW / 2.0f, 39);
        OverMid(img, Text(*xl, Areas[area].name, 60, AreaColour[area], Ink, nullptr, 0.1f), 560, 40);
        OverMid(img, Text(*xl, std::to_string(t.have) + "/" + std::to_string(t.total), 54,
                          t.have == t.total ? Lime : White, Ink, nullptr, 0.1f), 1010, 40);

        // the map, its drawn part fitted to the box
        auto tex = Texture(host, LevelPak, {std::string(Areas[area].texture) + "`"});
        if (!tex)
            return nullptr;
        int x0 = static_cast<int>(tex->width), y0 = static_cast<int>(tex->height), x1 = -1, y1 = -1;
        for (int y = 0; y < static_cast<int>(tex->height); ++y)
            for (int x = 0; x < static_cast<int>(tex->width); ++x)
                if (tex->rgba[(static_cast<std::size_t>(y) * tex->width + x) * 4 + 3] > 40)
                    x0 = std::min(x0, x), y0 = std::min(y0, y), x1 = std::max(x1, x), y1 = std::max(y1, y);
        if (x1 < 0)
            return nullptr;
        constexpr int Inset = 30; // pads at the ends of the paths stay inside
        const float s = std::min((HubMapW - 2.0f * Inset) / (x1 - x0 + 1), (HubMapH - 2.0f * Inset) / (y1 - y0 + 1));
        const float ox = HubMapX + (HubMapW - (x1 - x0 + 1) * s) / 2 - x0 * s;
        const float oy = HubMapY - HubPicY + (HubMapH - (y1 - y0 + 1) * s) / 2 - y0 * s;
        const int tw = static_cast<int>(std::lround(tex->width * s)), th = static_cast<int>(std::lround(tex->height * s));
        const auto shapes = ribbon(area, tw, th, 0.86f);
        if (!shapes)
            return nullptr;
        const int ix = static_cast<int>(std::lround(ox)), iy = static_cast<int>(std::lround(oy));
        Over(img, shapes->second, ix + 5, iy + 8, 0.55f);
        Over(img, shapes->first, ix, iy);
        const HubView view{static_cast<float>(ix), static_cast<float>(iy + HubPicY), static_cast<float>(tw)};
        const auto place = [&](float x, float y, float& px, float& py) {
            float u, v;
            ProjectToArea(Areas[area], x, y, u, v);
            px = view.x + u * view.scale;
            py = view.y + v * view.scale - HubPicY;
        };
        for (const Exit& e : Exits)
            if (e.area == area) {
                float px, py;
                place(e.x, e.y, px, py);
                px = std::clamp(px, HubMapX + 34.0f, HubMapX + HubMapW - 34.0f);
                const bool open = p.keys >= e.keys;
                OverMid(img, Resize(Colour(ic.exit_bg, open ? AreaColour[e.to] : Slate), 84, 84), px, py);
                OverMid(img, Resize(ic.exit, 84, 84), px, py);
                if (!open) {
                    OverMid(img, Fit(ic.key, 38, 38), px - 16, py + 44);
                    OverMid(img, Text(*xl, std::to_string(e.keys), 34, White, Ink), px + 16, py + 46);
                }
            }
        // pads, numbered as in the list
        int rows = 0;
        for (const Zone& z : Zones)
            rows += z.area == area;
        int n = 0;
        const int dy = HubListH / rows, rh = dy - 8;
        for (const Zone& z : Zones) {
            if (z.area != area)
                continue;
            float px, py;
            place(z.x, z.y, px, py);
            if (z.track == 15 && z.kind == Kind::Race)
                py += 46; // Cortex Castle is right below Hot Air Skyway: both stay visible
            pad(img, z, ++n, px, py, 58);

            // its list row
            const int ry = HubListY - HubPicY + (n - 1) * dy;
            const State st = ZoneState(p, z);
            Over(img, Slab(HubListW, rh, Navy, st == State::Locked ? 0.55f : 0.80f, 8), HubListX, ry);
            pad(img, z, n, HubListX + 48.0f, ry + rh / 2.0f, 60);
            const int big = rh >= 100 ? 54 : 46, name_y = rh >= 100 ? 30 : 23, row_y = rh - big / 2 - (rh >= 100 ? 7 : 3);
            const Image name = Line(*zo, ZoneName(*zo, p, z), rh >= 100 ? 42 : 36, st == State::Locked ? Mist : White, HubListW - (st == State::Locked ? 222 : 160));
            Over(img, name, HubListX + 92, ry + name_y - static_cast<int>(name.height) / 2);
            const std::uint32_t have = p.rewarded[z.track];
            const int x = HubListX + 92 + big / 2, y = ry + row_y;
            const int step = big + 8;
            const bool open = ZoneOpen(p, z);
            // what still has to be earned to open it, in the row's top right corner
            const auto need = [&](const Image& icon, int got, int of) {
                const Image tx = Text(*xl, std::to_string(got) + "/" + std::to_string(of), 32, White, Ink);
                const int at = HubListX + HubListW - 18 - static_cast<int>(tx.width);
                Over(img, tx, at, ry + name_y - static_cast<int>(tx.height) / 2);
                OverMid(img, Fit(icon, 40, 40), at - 22.0f, static_cast<float>(ry + name_y));
            };
            switch (z.kind) {
            case Kind::Race: {
                const bool challenge = ChallengeOpen(p, z);
                item(img, ic.trophy, x, y, big, have & Trophy, open);
                item(img, ic.token[z.colour], x + step, y, big, have & TokenBit(z.colour), challenge, GiftColour[z.colour]);
                relics(img, have, x + 2 * step, y, big, step - 14, challenge);
                if (!(have & Trophy) && !open)
                    need(ic.trophy, p.trophies, z.trophies);
                break;
            }
            case Kind::Arena:
                item(img, ic.token[z.colour], x, y, big, have & TokenBit(z.colour), open, GiftColour[z.colour]);
                if (!open)
                    need(ic.key, p.keys, z.keys);
                break;
            case Kind::Cup:
                item(img, ic.gem[z.colour], x, y, big, have & GemBit(z.colour), open, GiftColour[z.colour]);
                if (!open)
                    need(ic.token[z.colour], p.Tokens(z.colour), 4);
                break;
            case Kind::Relic:
                relics(img, have, x, y, big, step - 14, open);
                if (!open)
                    z.track == 4 ? need(ic.relic[0], p.Relics(), 10) : need(ic.gem[Red], p.Gems(), GemTotal);
                break;
            case Kind::Boss:
                if (area == 2) {
                    item(img, ic.star, x, y, big, p.oxide_first || p.oxide_final, open);
                    item(img, ic.star, x + step, y, big, p.oxide_final, p.oxide_first);
                } else {
                    item(img, ic.key, x, y, big, have & BossKey, open);
                }
                if (!open)
                    z.keys ? need(ic.key, p.keys, z.keys) : need(ic.trophy, p.trophies, z.trophies);
                break;
            }
            if (st == State::Complete)
                OverMid(img, Fit(ic.check, 56, 56), HubListX + HubListW - 44.0f, ry + rh / 2.0f);
        }
        // what the colours mean
        static constexpr std::pair<State, const char*> Legend[]{
            {State::Open, "AVAILABLE"}, {State::Won, "TROPHY WON"}, {State::Complete, "COMPLETE"}, {State::Locked, "LOCKED"}};
        int lx = HubMapX + 8;
        for (const auto& [st, label] : Legend) {
            OverMid(img, Resize(Colour(ic.pad_bg, StateColour(st)), 68, 68), lx + 17.0f, HubPicH - 42.0f);
            OverMid(img, Resize(ic.pad, 68, 68), lx + 17.0f, HubPicH - 42.0f);
            const Image tx = Text(*zo, label, 30, White, Deep);
            Over(img, tx, lx + 42, HubPicH - 42 - static_cast<int>(tx.height) / 2);
            lx += 42 + static_cast<int>(tx.width) + 14;
        }
        std::lock_guard lock{mutex};
        hub_views[area] = view;
        return out(std::move(img));
    }

    if (kind == "world") {
        Image img = Blank(CanvasW, HubPicH);
        std::array<std::pair<Image, Image>, AreaCount + 1> shapes;
        std::array<std::pair<int, int>, AreaCount + 1> at;
        for (int a = 1; a <= AreaCount; ++a) {
            const Area& ar = Areas[a];
            const float w = (ar.right - ar.left), h = (ar.top - ar.bottom);
            auto r = ribbon(a, static_cast<int>(std::lround(w * WorldScale)), static_cast<int>(std::lround(h * WorldScale)), 0.86f);
            if (!r)
                return nullptr;
            shapes[a] = std::move(*r);
            float px, py;
            HubWorldPoint(ar.left - w * 106 / 400, ar.top + h * 16 / 400, px, py);
            at[a] = {static_cast<int>(std::lround(px)), static_cast<int>(std::lround(py)) - HubPicY};
        }
        for (int a = 1; a <= AreaCount; ++a)
            Over(img, shapes[a].second, at[a].first + 4, at[a].second + 7, 0.55f);
        for (int a = 1; a <= AreaCount; ++a) // the tunnels between areas are in both textures
            Over(img, shapes[a].first, at[a].first, at[a].second);
        for (const Exit& e : Exits)
            if (p.keys < e.keys && e.area < e.to) { // closed doors
                float px, py;
                HubWorldPoint(e.x, e.y, px, py);
                py -= HubPicY;
                OverMid(img, Fit(ic.key, 34, 34), px - 15, py);
                OverMid(img, Text(*xl, std::to_string(e.keys), 32, White, Ink), px + 13, py);
            }
        for (const Zone& z : Zones) {
            float px, py;
            HubWorldPoint(z.x, z.y, px, py);
            py -= HubPicY;
            if (z.track == 15 && z.kind == Kind::Race)
                py += 26;
            pad(img, z, 0, px, py, z.kind == Kind::Cup || z.kind == Kind::Relic ? 24 : 34);
        }
        for (int a = 1; a <= AreaCount; ++a) {
            const int y = HubCardY - HubPicY + (a - 1) * HubCardDy, x = HubCardX;
            const Tally t = AreaTally(p, a);
            const bool all = t.have == t.total;
            Over(img, Slab(HubCardW, HubCardH, Navy, 0.82f, 16, 4, AreaColour[a]), x, y);
            const Image name = Line(*xl, Areas[a].name, 42, AreaColour[a], 330, Ink);
            Over(img, name, x + 30, y + 16);
            const Image tally = Text(*xl, std::to_string(t.have) + "/" + std::to_string(t.total), 44, all ? Lime : White, Ink, nullptr, 0.08f);
            Over(img, tally, x + HubCardW - 28 - static_cast<int>(tally.width), y + 15);
            // progress bar
            constexpr int BarW = HubCardW - 62, BarH = 16;
            Over(img, Slab(BarW, BarH, Deep, 0.95f, 5), x + 28, y + 66);
            if (t.have)
                Over(img, Slab(std::max(BarH, BarW * t.have / t.total), BarH, all ? Lime : Orange, 1, 5), x + 28, y + 66);
            // its parts
            int trophies = 0, n_trophies = 0, tokens = 0, n_tokens = 0, relic = 0, n_relics = 0, gems = 0;
            bool key = false;
            for (const Zone& z : Zones) {
                if (z.area != a)
                    continue;
                const auto h = p.rewarded[z.track];
                if (z.kind == Kind::Race)
                    ++n_trophies, trophies += (h & Trophy) != 0;
                if (z.kind == Kind::Race || z.kind == Kind::Arena)
                    ++n_tokens, tokens += (h & TokenBit(z.colour)) != 0;
                if (z.kind == Kind::Race || z.kind == Kind::Relic)
                    ++n_relics, relic += (h & AnyRelic) != 0;
                if (z.kind == Kind::Cup)
                    gems += (h & GemBit(z.colour)) != 0;
                if (z.kind == Kind::Boss)
                    key = h & BossKey;
            }
            const int cy = y + 92;
            if (a == 2) {
                Over(img, count(ic.gem[Blue], gems, GemTotal, 54), x + 28, cy);
                Over(img, count(ic.relic[0], relic, n_relics, 54), x + 190, cy);
                Over(img, count(ic.star, p.oxide_first + p.oxide_final, 2, 54), x + 340, cy);
            } else {
                Over(img, count(ic.trophy, trophies, n_trophies, 50), x + 26, cy + 2);
                Over(img, count(ic.token[Red], tokens, n_tokens, 50), x + 160, cy + 2);
                Over(img, count(ic.relic[0], relic, n_relics, 50), x + 294, cy + 2);
                item(img, ic.key, x + 444, cy + 27, 54, key);
            }
        }
        return out(std::move(img));
    }

    if (kind == "list") {
        Image img = Blank(CanvasW, HubPicH);
        constexpr int Slot[]{1, 3, 4, 5}; // panels in reading order
        constexpr int Icon = 40;
        for (int i = 0; i < 4; ++i) {
            const int a = Slot[i], x = HubPanelX + (i % 2) * HubPanelDx, y = HubPanelY - HubPicY + (i / 2) * HubPanelDy;
            const Tally t = AreaTally(p, a);
            Over(img, Slab(HubPanelW, HubPanelH, Navy, 0.82f, 0, 3, AreaColour[a]), x, y);
            Over(img, Line(*xl, Areas[a].name, 38, AreaColour[a], 400, Ink), x + 18, y + 12);
            const Image tally = Text(*xl, std::to_string(t.have) + "/" + std::to_string(t.total), 38,
                                     t.have == t.total ? Lime : White, Ink, nullptr, 0.08f);
            Over(img, tally, x + HubPanelW - 20 - static_cast<int>(tally.width), y + 12);
            int row = 0;
            for (const Zone& z : Zones) {
                if (z.area != a)
                    continue;
                const int ry = y + 56 + row * 43, cy = ry + 21;
                if (row++ % 2 == 0)
                    Over(img, Slab(HubPanelW - 16, 43, White, 0.07f, 0), x + 8, ry);
                const State st = ZoneState(p, z);
                const Image name = Line(*zo, ZoneName(*zo, p, z), 33, st == State::Complete ? Lime : st == State::Locked ? Mist : White, 296);
                Over(img, name, x + 20, cy - static_cast<int>(name.height) / 2);
                const std::uint32_t have = p.rewarded[z.track];
                const bool open = ZoneOpen(p, z), challenge = ChallengeOpen(p, z);
                const int cx = x + 346;
                if (z.kind == Kind::Race) {
                    item(img, ic.trophy, cx, cy, Icon, have & Trophy, open);
                    item(img, ic.token[z.colour], cx + 54, cy, Icon, have & TokenBit(z.colour), challenge, GiftColour[z.colour]);
                    relics(img, have, cx + 114, cy, Icon, 42, challenge);
                } else if (z.kind == Kind::Arena) {
                    item(img, ic.token[z.colour], cx + 54, cy, Icon, have & TokenBit(z.colour), open, GiftColour[z.colour]);
                } else {
                    item(img, ic.key, cx, cy, Icon, have & BossKey, open);
                }
            }
        }
        // Gemstone Valley, the whole width
        const int x = HubPanelX, y = HubWideY - HubPicY, w = HubPanelDx + HubPanelW;
        const Tally t = AreaTally(p, 2);
        Over(img, Slab(w, HubWideH, Navy, 0.82f, 0, 3, AreaColour[2]), x, y);
        Over(img, Line(*xl, Areas[2].name, 38, AreaColour[2], 400, Ink), x + 18, y + 12);
        const Image tally = Text(*xl, std::to_string(t.have) + "/" + std::to_string(t.total), 38,
                                 t.have == t.total ? Lime : White, Ink, nullptr, 0.08f);
        Over(img, tally, x + w - 20 - static_cast<int>(tally.width), y + 12);
        int g = 0;
        for (const Zone& z : Zones) { // the gems, each over its token count
            if (z.kind != Kind::Cup)
                continue;
            const int cx = x + 66 + g++ * 112;
            item(img, ic.gem[z.colour], cx, y + 92, 76, p.rewarded[z.track] & GemBit(z.colour), ZoneOpen(p, z), GiftColour[z.colour]);
            const Image c = count(ic.token[z.colour], p.Tokens(z.colour), 4, 40);
            OverMid(img, c, static_cast<float>(cx), y + 156.0f);
        }
        int row = 0;
        for (const Zone& z : Zones) {
            if (z.area != 2 || z.kind == Kind::Cup)
                continue;
            const int cy = y + 78 + row * 43;
            if (row++ % 2 == 0)
                Over(img, Slab(HubPanelW - 16, 43, White, 0.07f, 0), x + HubPanelDx + 8, cy - 21);
            const State st = ZoneState(p, z);
            const Image name = Line(*zo, ZoneName(*zo, p, z), 33, st == State::Complete ? Lime : st == State::Locked ? Mist : White, 296);
            Over(img, name, x + HubPanelDx + 20, cy - static_cast<int>(name.height) / 2);
            const int cx = x + HubPanelDx + 346;
            if (z.kind == Kind::Relic) {
                relics(img, p.rewarded[z.track], cx + 114, cy, Icon, 42, ZoneOpen(p, z));
            } else {
                item(img, ic.star, cx + 156, cy, Icon, p.oxide_first || p.oxide_final, ZoneOpen(p, z));
                item(img, ic.star, cx + 198, cy, Icon, p.oxide_final, p.oxide_first);
            }
        }
        return out(std::move(img));
    }
    return nullptr;
}

} // namespace CtrArt
