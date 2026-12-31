// SPDX-FileCopyrightText: Copyright 2026 Eden DSMod fork
// SPDX-License-Identifier: GPL-3.0-or-later

// Published names (all prefixed "kfl."):
//   now.ok, now.mode ("PLAYING NOW" / "LAST PLAYED"), now.world, now.world_name, now.world_pic, now.stage_name, now.best, now.hidden,
//   now.h0..4 (0 none, 1 hidden, 2 rescued), now.m0..4 (0 secret, 1 open, 2 done) and
//   now.m0..4.text, now.dees, now.dees_max: the stage last picked on the world map;
//   sd.*: the same for the stage picked on the STAGES page;
//   sel.world, sel.stage, sel.world_name, sel.world_pic, w1..6.dees ("x/y"), w1..6.open (reached);
//   row0..5.show, .name, .state (0 locked, 1 open, 2 cleared), .dees, .missions, .sel;
//   col.ab0..11 (0/1), col.abilities, col.evo0..23 (0 none, 1 blueprint, 2 evolved), col.evolved,
//   col.blueprints, col.figures, col.figures_total, col.fig_pct, col.roads, col.roads_total;
//   town.dees, town.dees_max, town.level, town.f0..7 (0/1) and town.f0..7.name, town.live, town.cafe.
#include "kfl_view.h"

#include <algorithm>
#include <cmath>
#include <cstdio>

#include "kfl_enums.h"

namespace KflView {
namespace {
constexpr int StoryCategory = 1; // Storage.File.StageCategory
constexpr int Unlocked = 1;      // TownUnlockPhase: Unlocked and WatchedUnlockEvent (3) are open
constexpr int LiveStage = 4;   // Progress::place: in a story stage

std::string WorldPic(int world) {
    return world <= 1 ? "module:kfl:lyt/Wmap/Main/Parts/AreaNameBrushShow^u"
                      : "module:kfl:lyt/Wmap/Main/Parts/AreaNameBrush" + std::to_string(world) + "Show^u";
}

int Goal(const KflData::Data& d, int i) {
    const auto& s = d.stages[i];
    if (s.missions[0].empty())
        return 0; // Level0 and Level7: no Waddle Dees
    return 3; // the goal cage (ComebackedWaddleDeeCount, headless 2026-12-06)
}

bool spanish = false; // the few words of our own (the rest is the game's text)

std::string Frac(int a, int b) {
    return std::to_string(a) + "/" + std::to_string(b);
}

void PublishStage(const KflProgress::Progress& p, const KflData::Data* d, int i, const std::string& at,
                  const Sink& out) {
    const auto& s = p.stages[i];
    const KflData::StageInfo* info = d ? &d->stages[i] : nullptr;
    const int world = KflData::StageWorld(i);
    out.number(at + "world", world);
    out.text(at + "world_name", d && world >= 0 ? d->worlds[world] : "");
    out.text(at + "world_pic", WorldPic(world));
    out.text(at + "stage_name", info ? info->name : "");
    out.number(at + "best", s.best);
    const int hidden = info ? info->hidden : 0;
    out.number(at + "hidden", hidden);
    for (int k = 0; k < KflProgress::RescueSlots; ++k)
        out.number(at + "h" + std::to_string(k), k >= hidden ? 0 : s.rescued[k] ? 2 : 1);
    out.number(at + "m0", s.cleared ? 2 : 1);
    out.text(at + "m0.text", spanish ? "Supera el nivel" : "Clear the stage");
    for (int k = 0; k < KflProgress::MissionSlots; ++k) {
        const std::string m = at + "m" + std::to_string(k + 1);
        const int phase = s.phase[k];
        const bool has = info && !info->missions[k].empty();
        out.number(m, has ? phase : -1);
        out.text(m + ".text", !has ? "" : phase == KflProgress::Secret ? "???" : info->missions[k]);
    }
    const auto [dees, max] = d ? StageDees(p, *d, i) : std::pair{0, 0};
    out.number(at + "dees", dees);
    out.number(at + "dees_max", max);
}
} // namespace

void PublishCollection(const KflProgress::Progress& p, const KflData::Data* d, const Selection& sel,
                       const Sink& out) {
    // abilities: state per CopyAbilitySubKind (0 not found, 1 blueprint, 2 yours)
    const auto state = [&](int i) {
        const auto kind = KflEnums::SubKinds[static_cast<std::size_t>(i)];
        for (std::size_t k = 1; k < KflEnums::CopyAbilityKinds.size(); ++k)
            if (KflEnums::CopyAbilityKinds[k] == kind) // a base ability
                return k < p.ability_gotten.size() && p.ability_gotten[k] ? 2 : 0;
        return p.evolved[static_cast<std::size_t>(i)] ? 2 : p.blueprint[static_cast<std::size_t>(i)] ? 1 : 0;
    };
    for (int i = 1; i < KflProgress::SubKindCount; ++i)
        out.number("kfl.ab.s" + std::to_string(i), state(i));
    const int a = sel.ability > 0 && sel.ability < KflProgress::SubKindCount ? sel.ability : 0;
    const bool known = a > 0 && state(a) > 0;
    const KflData::Ability* info = d && known ? &d->abilities[static_cast<std::size_t>(a)] : nullptr;
    out.number("kfl.ab.sel", a);
    out.number("kfl.ab.known", known);
    out.text("kfl.ab.name", a == 0 ? "" : info ? info->name : "???");
    out.text("kfl.ab.detail", info ? info->detail : "");
    out.text("kfl.ab.icon", a == 0 ? "" : "module:kfl:lyt/AbilityList/Parts/AbilityList" + std::string(KflEnums::SubKinds[static_cast<std::size_t>(a)]) + "^u");
    for (int k = 0; k < 5; ++k) { // 5 stars: 2 full, 1 half, 0 empty
        const auto star = [k](int half) { return half >= 2 * k + 2 ? 2 : half == 2 * k + 1 ? 1 : 0; };
        out.number("kfl.ab.atk" + std::to_string(k), info ? star(info->attack2) : 0);
        out.number("kfl.ab.rap" + std::to_string(k), info ? star(info->rapid2) : 0);
    }
    // figures: element i = FigureKind i + 1
    out.number("kfl.fig.count", KflProgress::FigureCount - 1);
    for (int i = 1; i < KflProgress::FigureCount; ++i) {
        const std::string f = "kfl.fig" + std::to_string(i - 1) + ".";
        const bool got = p.figure_got[static_cast<std::size_t>(i)];
        // not found yet: only a question mark (short keys: they are republished every sample)
        out.text(f + "img", got ? "module:kfl:f" + std::to_string(i) : "module:kfl:q");
        out.text(f + "name", !got ? "???" : d ? d->figures[static_cast<std::size_t>(i)] : "");
    }
    // Treasure Roads: rows of the worlds reached (kind 0 = world, 1 = road), the rest not shown
    int row = 0;
    const auto put = [&](int kind, const std::string& text, const std::string& sub, int st, const std::string& time) {
        const std::string r = "kfl.road" + std::to_string(row++) + ".";
        out.number(r + "kind", kind);
        out.text(r + "text", text);
        out.text(r + "sub", sub);
        out.number(r + "state", st);
        out.text(r + "time", time);
    };
    for (int w = 1; d && w <= Worlds; ++w) {
        bool open = false;
        for (int s = 1; s <= KflData::StagesInWorld(w); ++s) {
            const int i = KflData::StageIndex(w, s);
            open |= p.stages[i].unlocked || p.stages[i].cleared;
        }
        if (!open || d->world_roads[static_cast<std::size_t>(w)].empty())
            continue;
        put(0, d->worlds[static_cast<std::size_t>(w)], "", 0, "");
        for (const int c : d->world_roads[static_cast<std::size_t>(w)]) {
            const auto& st = p.cstages[static_cast<std::size_t>(c)];
            const auto& road = d->roads[static_cast<std::size_t>(c)];
            std::string time;
            if (st.cleared && st.best_ms) {
                char buf[24];
                std::snprintf(buf, sizeof buf, "%u:%02u.%02u", st.best_ms / 60000, st.best_ms / 1000 % 60, st.best_ms % 1000 / 10);
                time = buf;
            }
            if (st.unlocked || st.cleared)
                put(1, road.name.empty() ? road.title : road.name, road.name.empty() ? "" : road.title, st.cleared ? 2 : 1, time);
            else
                put(1, "???", "", 0, "");
        }
    }
    out.number("kfl.road.count", row);
}

int NowStage(const KflProgress::Progress& p) {
    if (p.place == LiveStage)
        if (const int i = KflData::StageIndex(p.live_level, p.live_stage); i > 0)
            return i;
    if (p.place != LiveStage)
        if (const int i = KflData::StageIndex(p.recent_level, p.recent_stage); i > 0)
            return i;
    if (p.last_category != StoryCategory || p.last_level < 1)
        return 0;
    const int i = KflData::StageIndex(static_cast<int>(p.last_level) - 1, static_cast<int>(p.last_index) + 1);
    return i < 0 ? 0 : i;
}

void Track(Recent& r, KflProgress::Progress& p) {
    const bool same_entry =
        r.category == p.last_category && r.map_level == p.last_level && r.map_index == p.last_index;
    if (p.place == LiveStage && KflData::StageIndex(p.live_level, p.live_stage) > 0) {
        r = {p.live_level, p.live_stage, p.last_category, p.last_level, p.last_index};
    } else if (r.level >= 0 && !same_entry) {
        r = {}; // the game wrote the map entry: it is the truth again
    }
    p.recent_level = p.place == LiveStage ? -1 : r.level;
    p.recent_stage = p.place == LiveStage ? -1 : r.stage;
}

void Hold(Held& h, KflProgress::Progress& p) {
    if (p.place == LiveStage && p.live_ok) {
        h = {true, p.live_level, p.live_stage, p.live_phase, p.live_rescued, p.live_count};
        return;
    }
    const bool same = p.place == LiveStage && p.live_level == h.level && p.live_stage == h.stage;
    if (!h.on || !(p.place == 0 || same)) {
        h.on = false;
        return;
    }
    p.place = LiveStage, p.live_level = h.level, p.live_stage = h.stage, p.live_ok = true;
    p.live_phase = h.phase, p.live_rescued = h.rescued, p.live_count = h.count;
}

std::pair<int, int> StageDees(const KflProgress::Progress& p, const KflData::Data& d, int i) {
    const auto& s = p.stages[i];
    const auto& info = d.stages[i];
    int got = 0, max = 0;
    for (int k = 0; k < info.hidden && k < KflProgress::RescueSlots; ++k)
        got += s.rescued[k];
    max += info.hidden;
    for (int k = 0; k < KflProgress::MissionSlots; ++k)
        if (!info.missions[k].empty() && k != info.rescue) { // its Dees are the cages
            ++max;
            got += s.phase[k] == KflProgress::Successed;
        }
    const int goal = Goal(d, i);
    max += goal;
    if (s.cleared)
        got += goal;
    return {got, max};
}

void SetSpanish(bool on) {
    spanish = on;
}

void Publish(const KflProgress::Progress& p, const KflData::Data* d, const Selection& sel, const Sink& out) {
    // in a stage: what was done there since it started counts at once (the save follows at its end)
    if (const int live = KflData::StageIndex(p.live_level, p.live_stage); p.live_ok && p.place == LiveStage && live > 0) {
        auto merged = p;
        merged.live_ok = false;
        auto& s = merged.stages[live];
        for (int k = 0; k < KflProgress::MissionSlots; ++k) {
            s.phase[k] = std::max(s.phase[k], p.live_phase[k]);
            // the goal reached in this run ("5 tulips"): done now, before the game's result
            if (d && d->stages[live].target[k] > 0 && p.live_count[k] >= d->stages[live].target[k])
                s.phase[k] = KflProgress::Successed;
        }
        for (int k = 0; k < KflProgress::RescueSlots; ++k)
            s.rescued[k] = s.rescued[k] || p.live_rescued[k];
        Publish(merged, d, sel, out);
        // how far an open mission is in this run ("2/5"): only live, only with a goal of 2 or more,
        // not for the rescue mission (its cages show as Waddle Dees)
        const auto* info = d ? &d->stages[live] : nullptr;
        for (int k = 0; k < KflProgress::MissionSlots; ++k) {
            const bool show = info && k != info->rescue && info->target[k] >= 2 &&
                              s.phase[k] == KflProgress::Disclosed && NowStage(p) == live;
            out.text("kfl.now.m" + std::to_string(k + 1) + ".count",
                     show ? Frac(std::min(p.live_count[k], info->target[k]), info->target[k]) : "");
        }
        return;
    }
    // NOW
    for (int k = 1; k <= KflProgress::MissionSlots; ++k)
        out.text("kfl.now.m" + std::to_string(k) + ".count", "");
    const int now = NowStage(p);
    out.number("kfl.now.ok", now > 0);
    out.text("kfl.now.mode", p.place == LiveStage && now == KflData::StageIndex(p.live_level, p.live_stage)
                                 ? (spanish ? "EN PARTIDA" : "PLAYING NOW")
                                 : (spanish ? "LO ÚLTIMO" : "LAST PLAYED"));
    if (now > 0)
        PublishStage(p, d, now, "kfl.now.", out);
    // STAGES: the world and stage picked
    const int now_world = now > 0 ? KflData::StageWorld(now) : 0;
    int world = sel.world >= 1 && sel.world <= Worlds ? sel.world : now_world >= 1 && now_world <= Worlds ? now_world : 1;
    const int count = KflData::StagesInWorld(world);
    int stage = sel.stage >= 1 && sel.stage <= count ? sel.stage
                : now > 0 && now_world == world        ? KflData::StageNumber(now)
                                                       : 1;
    out.number("kfl.sel.world", world);
    out.number("kfl.sel.stage", stage);
    out.text("kfl.sel.world_name", d ? d->worlds[world] : "");
    out.text("kfl.sel.world_pic", WorldPic(world));
    for (int r = 0; r < MaxRows; ++r) {
        const std::string row = "kfl.row" + std::to_string(r) + ".";
        const int i = KflData::StageIndex(world, r + 1);
        out.number(row + "show", i > 0);
        if (i <= 0)
            continue;
        const auto& s = p.stages[i];
        const int state = s.cleared ? 2 : s.unlocked ? 1 : 0;
        out.number(row + "state", state);
        out.number(row + "sel", r + 1 == stage);
        out.text(row + "name", state == 0 || !d ? "???" : d->stages[i].name);
        int done = s.cleared;
        for (const auto ph : s.phase)
            done += ph == KflProgress::Successed;
        out.text(row + "missions", Frac(done, Missions));
        const auto [dees, max] = d ? StageDees(p, *d, i) : std::pair{0, 0};
        out.text(row + "dees", Frac(dees, max));
    }
    if (const int i = KflData::StageIndex(world, stage); i > 0) {
        out.number("kfl.sd.locked", p.stages[i].unlocked || p.stages[i].cleared ? 0 : 1);
        PublishStage(p, d, i, "kfl.sd.", out);
    }
    int total = 0, total_max = 0;
    for (int w = 1; w <= Worlds; ++w) {
        int got = 0, max = 0;
        bool open = false; // reached: any stage unlocked (no spoilers for the others)
        for (int s = 1; s <= KflData::StagesInWorld(w); ++s) {
            const int i = KflData::StageIndex(w, s);
            open |= p.stages[i].unlocked || p.stages[i].cleared;
            if (d) {
                const auto [a, b] = StageDees(p, *d, i);
                got += a, max += b;
            }
        }
        out.text("kfl.w" + std::to_string(w) + ".dees", Frac(got, max));
        out.number("kfl.w" + std::to_string(w) + ".open", open);
        total += got, total_max += max;
    }
    // COLLECTION
    int abilities = 0;
    for (std::size_t k = 0; k < AbilityKinds.size(); ++k) {
        const bool got = p.ability_gotten[AbilityKinds[k]];
        abilities += got;
        out.number("kfl.col.ab" + std::to_string(k), got);
    }
    out.number("kfl.col.abilities", abilities);
    int evolved = 0, blueprints = 0;
    for (std::size_t k = 0; k < Evolutions.size(); ++k) {
        const int i = Evolutions[k];
        evolved += p.evolved[i];
        blueprints += p.blueprint[i];
        out.number("kfl.col.evo" + std::to_string(k), p.evolved[i] ? 2 : p.blueprint[i] ? 1 : 0);
    }
    out.number("kfl.col.evolved", evolved);
    out.number("kfl.col.blueprints", blueprints);
    out.number("kfl.col.figures", p.figures_got);
    out.number("kfl.col.figures_total", p.figures_total);
    out.number("kfl.col.fig_pct", p.figures_total ? p.figures_got * 100 / p.figures_total : 0);
    out.number("kfl.col.roads", p.cstage_cleared);
    out.number("kfl.col.roads_total", p.cstage_total);
    // TOWN
    // the worlds' sum is the game's own total (99 = 46 + 44 + 9 in the pause menu, 2026-12-07); the old
    // +1 for Point of Arrival double-counted once d7c6895 matched every stage to the game
    out.number("kfl.town.dees", total);
    out.number("kfl.town.dees_max", total_max ? total_max : 300);
    out.number("kfl.town.level", p.town_level + 1);
    for (std::size_t k = 0; k < Places.size(); ++k) {
        const bool open = p.unlock[Places[k].unlock] >= Unlocked;
        const std::string f = "kfl.town.f" + std::to_string(k);
        out.number(f, open);
        std::string name = "???";
        if (open && d)
            if (const auto it = d->town.find(Places[k].label); it != d->town.end())
                name = it->second;
        out.text(f + ".name", name);
    }
    out.number("kfl.town.live", p.street_live);
    out.number("kfl.town.cafe", p.food_spend);
    PublishCollection(p, d, sel, out);
}

} // namespace KflView

namespace KflView {
namespace {
std::optional<std::uint32_t> Number(std::string_view& rest) {
    const auto slash = rest.find('/');
    const auto part = rest.substr(0, slash);
    rest = slash == std::string_view::npos ? std::string_view{} : rest.substr(slash + 1);
    std::uint32_t v = 0;
    if (part.empty() || part.size() > 5)
        return std::nullopt;
    for (const char c : part) {
        if (c < '0' || c > '9')
            return std::nullopt;
        v = v * 10 + static_cast<std::uint32_t>(c - '0');
    }
    return v;
}
} // namespace

std::optional<KirbyAssets::Image> Generate(std::string_view key) {
    const bool round = key.starts_with("round/"), sky = key.starts_with("sky/");
    if (!round && !sky)
        return std::nullopt;
    std::string_view rest = key.substr(round ? 6 : 4);
    const auto w = Number(rest), h = Number(rest);
    const auto r = round ? Number(rest) : std::optional<std::uint32_t>{0};
    if (!w || !h || !r || !rest.empty() || *w == 0 || *h == 0 || *w > 2048 || *h > 2048)
        return std::nullopt;
    KirbyAssets::Image img{*w, *h, std::vector<std::uint8_t>(std::size_t{*w} * *h * 4)};
    const float rad = std::min<float>(static_cast<float>(*r), std::min(*w, *h) / 2.0f);
    for (std::uint32_t y = 0; y < *h; ++y)
        for (std::uint32_t x = 0; x < *w; ++x) {
            auto* px = &img.rgba[(std::size_t{y} * *w + x) * 4];
            if (sky) { // #7FCDF2 at the top to #E6F7FF at the bottom
                const float t = static_cast<float>(y) / static_cast<float>(*h);
                px[0] = static_cast<std::uint8_t>(0x7F + (0xE6 - 0x7F) * t);
                px[1] = static_cast<std::uint8_t>(0xCD + (0xF7 - 0xCD) * t);
                px[2] = static_cast<std::uint8_t>(0xF2 + (0xFF - 0xF2) * t);
                px[3] = 255;
                continue;
            }
            // distance outside the rounded box, measured at the pixel centre: 1 px of soft edge
            const float cx = static_cast<float>(x) + 0.5f, cy = static_cast<float>(y) + 0.5f;
            const float qx = std::max(std::abs(cx - *w / 2.0f) - (*w / 2.0f - rad), 0.0f);
            const float qy = std::max(std::abs(cy - *h / 2.0f) - (*h / 2.0f - rad), 0.0f);
            const float d = std::sqrt(qx * qx + qy * qy) - rad;
            const float a = std::clamp(0.5f - d, 0.0f, 1.0f);
            px[0] = px[1] = px[2] = 255;
            px[3] = static_cast<std::uint8_t>(a * 255.0f + 0.5f);
        }
    return img;
}

} // namespace KflView

namespace KflView {

std::string FigureImage(std::string_view key) {
    if (key == "q")
        return "lyt/Figure/List/Parts/FigureListQuestionmark^t";
    if (key.size() < 2 || key.size() > 4 || key[0] != 'f')
        return {};
    int i = 0;
    for (const char c : key.substr(1)) {
        if (c < '0' || c > '9')
            return {};
        i = i * 10 + (c - '0');
    }
    if (i < 1 || i >= static_cast<int>(KflEnums::FigureKinds.size()))
        return {};
    return "lyt/Figure/List/Parts/FigImg_" + std::string(KflEnums::FigureKinds[static_cast<std::size_t>(i)]) + "^u";
}

std::optional<StarFill> StarKey(std::string_view key) {
    if (key == "gen/star/full")
        return StarFill::Full;
    if (key == "gen/star/half")
        return StarFill::Half;
    if (key == "gen/star/empty")
        return StarFill::Empty;
    return std::nullopt;
}

KirbyAssets::Image Recolour(const KirbyAssets::Image& star, StarFill fill) {
    KirbyAssets::Image out = star;
    for (std::uint32_t y = 0; y < out.height; ++y)
        for (std::uint32_t x = 0; x < out.width; ++x) {
            const bool gold = fill == StarFill::Full || (fill == StarFill::Half && x < out.width / 2);
            const auto* c = gold ? StarGold : StarEmpty;
            auto* px = &out.rgba[(std::size_t{y} * out.width + x) * 4];
            px[0] = c[0], px[1] = c[1], px[2] = c[2]; // the shape's alpha stays
        }
    return out;
}

} // namespace KflView
