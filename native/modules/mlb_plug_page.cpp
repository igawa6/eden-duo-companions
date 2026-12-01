// SPDX-FileCopyrightText: Copyright 2026 Fab
// SPDX-License-Identifier: GPL-3.0-or-later
#include "mlb_plug_page.h"

#include <algorithm>
#include <cmath>
#include <utility>

#include "mlb_field_art.h"
#include "mlb_plug_art.h"

namespace MlbPlugPage {
namespace {

namespace P = MlbPlugArt;
// the manifest's grid (tools/gen_manifest.py PLUG_*): rows RowPitch apart, inside the box's page from PageTop to PageBottom
// with a margin; the slider's track TrackH long
constexpr int Cols = 5, RowPitch = 161, PageTop = 38, PageBottom = 764, Margin = 13, TrackH = 699, MinThumb = 48;
// the strip, beside the box and centred on its middle; a plug's picture left of its outlet's seat, its prongs left of it
constexpr float StripX = 975, StripMid = 401;
constexpr float PlugX = StripX + P::PlugSeat - P::PlugBase, ProngsX = PlugX + P::PlugBase - P::ProngsW;
// the see-through steps of the manifest's tint palette (PLUG_ALPHAS)
constexpr int Alphas = 10;
// a refusal's word stays ToastMs, then fades over the manifest's PLUG_TOAST_MS
constexpr float ToastMs = 1800, ToastFadeMs = 300;
// an order the game never answered stops waiting
constexpr float SentMs = 3000;
// a plug comes in: it shows ShowMs a little right of its outlet (From px), slides in over SlideMs, lands with a white flash
// (FlashMs), the game's burst (BurstMs) and its bolts (BoltMs); it goes out to the right (OutTo px) over OutMs, fading
constexpr float ShowMs = 80, SlideMs = 110, From = 56, FlashMs = 160, BurstMs = 260, BoltMs = 300, OutMs = 260, OutTo = 72;
constexpr float Bolts[4]{-140, -30, 35, 150};
constexpr std::uint32_t BurstPx = 140, BoltW = 25, BoltH = 42;
// the game's sounds: NotDecide, a plug going in and out (MiraclePlug_PlugChange)
constexpr const char* Refused = "Play_SE_UI_DECISION_VOID";
constexpr const char* PlugIn = "Play_SE_UI_MENU_TAP_PLUG_IN";
constexpr const char* PlugOut = "Play_SE_UI_MENU_TAP_PLUG_OUT";

void Int(const EdenDsmodHostApi& host, const std::string& name, std::int64_t v) {
    host.publish_i64(host.userdata, name.c_str(), v);
}
void Text(const EdenDsmodHostApi& host, const std::string& name, const std::string& v) {
    host.publish_text(host.userdata, name.c_str(), v.c_str());
}
float Since(std::chrono::steady_clock::time_point t) {
    return std::chrono::duration<float, std::milli>(std::chrono::steady_clock::now() - t).count();
}
int Alpha(float a) {
    return static_cast<int>(std::lround(std::clamp(a, 0.0f, 1.0f) * Alphas));
}
float EaseIn(float t) {
    t = std::clamp(t, 0.0f, 1.0f);
    return t * t;
}
float EaseOut(float t) {
    t = std::clamp(t, 0.0f, 1.0f);
    return 1 - (1 - t) * (1 - t);
}
// the strip's top with `n` outlets, and an outlet's socket middle on the page
float StripTop(int n) {
    return StripMid - std::round(n * P::OutletPitch / 2);
}
float OutletY(int n, int k) {
    return StripTop(n) + std::round(P::OutletMid(n, k));
}

} // namespace

void Page::Open() {
    std::scoped_lock lock{mutex};
    picked.clear(), offset = 0;
    Disarm();
}

int Page::Picked() const {
    for (std::size_t i = 0; i < shown.size(); ++i)
        if (shown[i].row->label == picked && shown[i].copy == picked_copy)
            return static_cast<int>(i);
    return -1;
}

bool Page::Cell(int cell) {
    std::scoped_lock lock{mutex};
    if (cell < 0 || static_cast<std::size_t>(cell) >= shown.size() || cell >= Slots)
        return false;
    Disarm();
    const Shown& s = shown[static_cast<std::size_t>(cell)];
    if (Picked() == cell)
        picked.clear();
    else
        picked = s.row->label, picked_copy = s.copy;
    pushed[cell] = tick;
    return true;
}

void Page::Toast(const std::string& kind) {
    toast = kind, toast_since = Clock::now();
}

void Page::Disarm() {
    if (armed >= 0 && toast == "remove")
        toast_since = Clock::now() - std::chrono::milliseconds(static_cast<int>(ToastMs));
    armed = -1;
}

bool Page::SetIn(int outlet, std::size_t at) {
    const Shown& s = shown[at];
    // the game's menu: a plug already set (anywhere) stays where it is, one recharging cannot be set
    if (s.outlet >= 0 || s.recharging) {
        sounds.emplace_back(Refused);
        Toast(s.outlet >= 0 ? "set" : "charge");
        return false;
    }
    order = MlbGame::PlugOrder{outlet, s.row->label, s.copy, false};
    return true;
}

bool Page::Outlet(int k) {
    std::scoped_lock lock{mutex};
    if (k < 0 || k >= plugs.outlets || k > 4)
        return false;
    const int at = Picked();
    if (at >= 0) {
        Disarm();
        return SetIn(k, static_cast<std::size_t>(at));
    }
    const std::string& in = plugs.set[static_cast<std::size_t>(k)];
    if (in.empty() || in_outlet == k) {
        Disarm();
        return false;
    }
    if (armed == k) {
        // the second tap: out it comes, as the game's own Remove does
        Disarm();
        order = MlbGame::PlugOrder{k, in, plugs.copy[static_cast<std::size_t>(k)], true};
        return true;
    }
    Disarm();
    armed = k;
    Toast("remove");
    return true;
}

bool Page::Drop(int k, int cell) {
    std::scoped_lock lock{mutex};
    if (k < 0 || k >= plugs.outlets || k > 4 || cell < 0 || static_cast<std::size_t>(cell) >= shown.size())
        return false;
    Disarm();
    // the dragged plug is picked as well, set or not
    const Shown& s = shown[static_cast<std::size_t>(cell)];
    picked = s.row->label, picked_copy = s.copy;
    return SetIn(k, static_cast<std::size_t>(cell));
}

bool Page::Pan(std::int64_t moved) {
    std::scoped_lock lock{mutex};
    Disarm();
    if (max_offset <= 0 || slide <= 0)
        return false;
    const auto dy = static_cast<std::int32_t>(static_cast<std::uint32_t>(moved & 0xFFFFFFFF));
    offset = std::clamp(offset + static_cast<float>(dy) * max_offset / slide, 0.0f, max_offset);
    return true;
}

bool Page::Cancel() {
    std::scoped_lock lock{mutex};
    Disarm();
    picked.clear();
    return true;
}

std::optional<MlbGame::PlugOrder> Page::TakeOrder() {
    std::scoped_lock lock{mutex};
    if (order)
        sent = order, sent_taken = plugs.taken, sent_refused = plugs.refused, sent_at = Clock::now();
    return std::exchange(order, std::nullopt);
}

std::vector<std::string> Page::TakeSounds() {
    std::scoped_lock lock{mutex};
    return std::exchange(sounds, {});
}

void Page::Sample(const EdenDsmodHostApi& host, const MlbGame::Items& items, const MlbGame::Plugs& state, bool on, const std::string& lang,
                  MlbAssets::Store& store) {
    std::scoped_lock lock{mutex};
    ++tick;
    // the order sent: once the game took it, the plug it replaces goes out and the new one comes in (no longer picked: a tap
    // on an outlet then arms it), or the removed one goes out
    if (sent && state.taken != sent_taken) {
        const std::string was = plugs.set[static_cast<std::size_t>(sent->outlet)];
        if (!was.empty())
            out_outlet = sent->outlet, out_label = was, out_since = Clock::now(), sounds.emplace_back(PlugOut);
        if (!sent->remove) {
            in_outlet = sent->outlet, in_label = sent->label, landed = false;
            in_since = Clock::now() + std::chrono::milliseconds(was.empty() ? 0 : static_cast<int>(OutMs));
            if (picked == sent->label && picked_copy == sent->copy)
                picked.clear();
        }
        sent.reset();
    } else if (sent && (state.refused != sent_refused || Since(sent_at) > SentMs)) {
        sent.reset();
    }
    plugs = state;
    Int(host, "plug.on", on);
    if (!on) {
        // no cells: the drag templates keyed on them stay empty while another section drags
        Int(host, "plug.n", 0);
        for (int n = 1; n <= 5; ++n)
            Int(host, "plug.strip." + std::to_string(n), 0);
        shown.clear(), armed = -1, toast.clear();
        in_outlet = out_outlet = -1;
        return;
    }
    if (const auto t = store.PlugData(); t != table)
        table = t;
    // the owned plugs in the menu's order, a cell per copy: where it is set, its charges, whether it recharges
    shown.clear();
    for (const MlbTables::PlugRow& r : *table) {
        const auto it = std::find_if(items.owned.begin(), items.owned.end(), [&](const MlbGame::OwnedItem& o) { return o.label == r.label; });
        if (it == items.owned.end())
            continue;
        const auto charges = state.charges.find(r.label);
        const bool recharging = std::find(state.recharging.begin(), state.recharging.end(), r.label) != state.recharging.end();
        for (int c = 0; c < it->count && shown.size() < static_cast<std::size_t>(Slots); ++c) {
            Shown s{&r, c, -1, r.charges, r.recharge, recharging};
            if (charges != state.charges.end()) {
                if (static_cast<std::size_t>(c) < charges->second.remains.size())
                    s.remain = charges->second.remains[static_cast<std::size_t>(c)];
                if (static_cast<std::size_t>(c) < charges->second.turns.size())
                    s.turns = charges->second.turns[static_cast<std::size_t>(c)];
            }
            for (int k = 0; k < state.outlets && k < 5; ++k)
                if (state.set[static_cast<std::size_t>(k)] == r.label && state.copy[static_cast<std::size_t>(k)] == c)
                    s.outlet = k;
            shown.push_back(s);
        }
    }
    const int sel = Picked();
    if (sel < 0)
        picked.clear();
    if (armed >= state.outlets || (armed >= 0 && state.set[static_cast<std::size_t>(armed)].empty()))
        Disarm();
    const Shown* lit = sel >= 0 ? &shown[static_cast<std::size_t>(sel)] : nullptr;

    // the strip with the open outlets, the plugs set in them (the picked one lit, an armed one fading to its red copy), a plug
    // coming in or going out with its prongs, the landing's flash, burst and bolts
    const int n = std::clamp(state.outlets, 0, 5);
    for (int s = 1; s <= 5; ++s)
        Int(host, "plug.strip." + std::to_string(s), s == n);
    const float in_ms = in_outlet >= 0 ? Since(in_since) : 0, out_ms = out_outlet >= 0 ? Since(out_since) : 0;
    const float land = ShowMs + SlideMs, after = in_ms - land;
    if (in_outlet >= 0 && in_ms >= 0 && !landed && after >= 0)
        landed = true, sounds.emplace_back(PlugIn);
    if (in_outlet >= 0 && after > std::max({FlashMs, BurstMs, BoltMs}))
        in_outlet = -1;
    if (out_outlet >= 0 && out_ms > OutMs)
        out_outlet = -1;
    for (int k = 0; k < 5; ++k) {
        const std::string i = std::to_string(k);
        const float y = k < n ? OutletY(n, k) - P::PlugH / 2.0f : 0;
        std::string label = k < n ? state.set[static_cast<std::size_t>(k)] : std::string{};
        float dx = 0, alpha = 1, prongs = 0;
        if (k == in_outlet) {
            // coming in: nothing until the one it replaces is out, then shown, sliding in, plugged
            label = in_label;
            if (in_ms < 0)
                alpha = 0;
            else
                alpha = std::clamp(in_ms / ShowMs, 0.0f, 1.0f), dx = in_ms < ShowMs ? From : From * (1 - EaseIn((in_ms - ShowMs) / SlideMs));
        } else if (k == out_outlet && label.empty()) {
            label = out_label;
        }
        if (k == out_outlet && (k != in_outlet || in_ms < 0)) {
            const float t = out_ms / OutMs;
            label = out_label, dx = OutTo * EaseOut(t), alpha = 1 - std::clamp((t - 0.35f) / 0.65f, 0.0f, 1.0f);
        }
        prongs = std::min(dx, P::ProngsLen);
        const bool show = !label.empty() && alpha > 0;
        // lit only while the picked plug is the one in the picture (not the one it replaces going out)
        const int look = k == armed ? 2 : lit && lit->outlet == k && lit->row->label == label ? 1 : 0;
        Int(host, "plug.p." + i, show);
        if (show) {
            Text(host, "plug.p.src." + i, "module:mlb:plug/in/" + label + "/" + std::to_string(k == armed ? 0 : look));
            Int(host, "plug.p.x." + i, std::lround(PlugX + dx));
            Int(host, "plug.p.y." + i, std::lround(y));
            Int(host, "plug.p.a." + i, Alpha(alpha));
        }
        // the armed copy over it (the manifest has one per outlet count and outlet)
        for (int c = 1; c <= 5; ++c)
            if (k < c)
                Int(host, "plug.arm." + std::to_string(c) + "." + i, c == n && k == armed && show);
        if (k < n && !state.set[static_cast<std::size_t>(k)].empty())
            Text(host, "plug.arm.src." + i, "module:mlb:plug/in/" + state.set[static_cast<std::size_t>(k)] + "/2");
        const bool pr = show && prongs >= 1;
        Int(host, "plug.pr." + i, pr);
        if (pr) {
            Text(host, "plug.pr.src." + i, "module:mlb:plug/prongs/" + std::to_string(static_cast<int>(prongs) / 4 * 4));
            Int(host, "plug.pr.x." + i, std::lround(ProngsX + dx));
            Int(host, "plug.pr.y." + i, std::lround(y));
            Int(host, "plug.pr.a." + i, Alpha(alpha));
        }
    }
    const bool fx = in_outlet >= 0 && in_outlet < n && in_ms >= land;
    const float cx = PlugX + P::PlugW / 2.0f, cy = fx ? OutletY(n, in_outlet) : 0;
    const bool flash = fx && after < FlashMs, burst = fx && after < BurstMs;
    Int(host, "plug.fl", flash);
    if (flash) {
        Int(host, "plug.fl.y", std::lround(cy - P::PlugH / 2.0f));
        Int(host, "plug.fl.a", Alpha(0.9f * (1 - after / FlashMs)));
    }
    Int(host, "plug.bu", burst);
    if (burst) {
        const float t = after / BurstMs;
        Int(host, "plug.bu.y", std::lround(cy - BurstPx / 2.0f));
        Int(host, "plug.bu.k", std::lround((0.35f + 0.65f * EaseOut(t / 0.6f)) * 1000));
        Int(host, "plug.bu.a", Alpha(1 - std::clamp((t - 0.45f) / 0.55f, 0.0f, 1.0f)));
    }
    for (int j = 0; j < 4; ++j) {
        const std::string i = std::to_string(j);
        const bool bolt = fx && after < BoltMs;
        Int(host, "plug.bo." + i, bolt);
        if (!bolt)
            continue;
        const float t = after / BoltMs, reach = 46 + 46 * EaseOut(t), r = Bolts[j] * 3.14159265f / 180;
        Int(host, "plug.bo.x." + i, std::lround(cx + reach * std::cos(r) - BoltW / 2.0f));
        Int(host, "plug.bo.y." + i, std::lround(cy + reach * std::sin(r) - BoltH / 2.0f));
        Int(host, "plug.bo.r." + i, std::lround(Bolts[j] + 90));
        Int(host, "plug.bo.a." + i, Alpha(1 - std::clamp((t - 0.6f) / 0.4f, 0.0f, 1.0f)));
    }

    // the cells, scrolled by the module; a tapped one presses in
    const int count = static_cast<int>(shown.size()), rows = (count + Cols - 1) / Cols;
    const int view = PageBottom - PageTop, content = rows * RowPitch - (RowPitch - static_cast<int>(P::CellH)) + 2 * Margin;
    max_offset = static_cast<float>(std::max(0, content - view));
    offset = std::clamp(offset, 0.0f, max_offset);
    Int(host, "plug.n", count);
    Int(host, "plug.scroll", -std::lround(offset));
    for (int i = 0; i < count; ++i) {
        const Shown& s = shown[static_cast<std::size_t>(i)];
        const std::string k = std::to_string(i);
        const int look = i == sel ? 1 : s.recharging ? 2 : 0;
        Text(host, "plug.cell" + k, "module:mlb:plug/cell/" + s.row->label + "/" + std::to_string(look) + "/" + lang + "/" + std::to_string(s.recharging ? -1 : s.remain) +
                                        "/" + std::to_string(s.row->charges) + "/" + (s.outlet >= 0 ? "1" : "0"));
        Text(host, "plug.drag" + k, "module:mlb:plug/drag/" + s.row->label);
        if (const double scale = MlbFieldArt::PushScale(tick, pushed[i]); scale != 1)
            Int(host, "plug.scale" + k, std::lround(scale * 1000));
    }
    const bool slider = max_offset > 0;
    const int thumb = slider ? std::clamp(static_cast<int>(std::lround(static_cast<float>(TrackH) * view / content)), MinThumb, TrackH) : TrackH;
    slide = static_cast<float>(TrackH - thumb);
    Int(host, "plug.slider", slider);
    if (slider) {
        Int(host, "plug.thumb.h", thumb);
        Int(host, "plug.thumb.y", std::lround(slide * offset / max_offset));
    }
    // the bar: the picked plug, else the armed one, else the guide line
    const Shown* told = lit;
    if (!told && armed >= 0)
        for (const Shown& s : shown)
            if (s.outlet == armed)
                told = &s;
    Text(host, "plug.info", told ? "module:mlb:plug/info/" + told->row->label + "/" + lang + "/" + std::to_string(told->remain) + "/" +
                                       std::to_string(told->row->charges) + "/" + (told->outlet >= 0 ? "1" : "0") + "/" +
                                       std::to_string(told->recharging ? told->turns : -1)
                                 : "module:mlb:plug/hint/" + lang);
    // a word over the box: the removal's while an outlet is armed, a refusal's for a while; its picture kept while it fades
    const float said = toast.empty() ? 0 : Since(toast_since);
    const bool word = !toast.empty() && (toast == "remove" ? armed >= 0 : said < ToastMs);
    if (!toast.empty() && !word && said >= ToastMs + ToastFadeMs && !(toast == "remove" && armed >= 0))
        toast.clear();
    Int(host, "plug.toast", word);
    if (!toast.empty())
        Text(host, "plug.toast.src", "module:mlb:plug/msg/" + toast + "/" + lang);
}

} // namespace MlbPlugPage
