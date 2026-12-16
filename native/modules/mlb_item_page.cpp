// SPDX-FileCopyrightText: Copyright 2026 Fab
// SPDX-License-Identifier: GPL-3.0-or-later
#include "mlb_item_page.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <unordered_map>
#include <utility>

#include "mlb_field_art.h"

namespace MlbItemPage {
namespace {

// the manifest's grid (tools/gen_manifest.py ITEM_*): rows ItemPitch apart from GridTop, inside the box's page from
// PageTop to PageBottom with a margin; the slider's track from GridTop, TrackH long
constexpr int Cols = 5, RowPitch = 136, GridTop = 118, PageTop = 104, PageBottom = 768, Margin = 14, TrackH = 636, MinThumb = 48;
// the tabs whose items are used (consumables, beans); the others' items keep the normal look
constexpr int UsedTabs = 2;
// the panels' places (tools/gen_manifest.py ITEM_PANELS); a raised stat (E_AVAIL_TYPE - 1: max HP, max BP, POW, DEF, SPEED,
// STACHE) and its row on the panel; the manifest's sparkle slots per brother (ITEM_SPARKS): the photo's, each gauge's and
// the icon's
constexpr int PanelX[2]{14, 982}, PanelY = 18;
constexpr int RaisedStat[6]{1, 3, 4, 5, 6, 7}, RaisedRow[6]{0, 1, 2, 3, 4, 5};
constexpr int PhotoSlots = 10, BarSlots = 5, IconSlots = 5;
const char* const FxNames[3]{"hp", "bp", "up"};

void Int(const EdenDsmodHostApi& host, const std::string& name, std::int64_t v) {
    host.publish_i64(host.userdata, name.c_str(), v);
}
void Text(const EdenDsmodHostApi& host, const std::string& name, const std::string& v) {
    host.publish_text(host.userdata, name.c_str(), v.c_str());
}

// the game's IsItemEfficacy for one brother: any of the item's effects does something for him (FriendRevive1 never in the
// field; HP and BP only below their maximum; the lasting ones always)
bool Helps(const MlbTables::ItemRow& row, const std::unordered_map<std::string, MlbTables::Avail>& avails, const std::array<std::int32_t, 8>& s) {
    for (const std::string& a : row.avails) {
        if (a == "FriendRevive1")
            continue;
        const auto it = avails.find(a);
        if (it == avails.end())
            continue;
        switch (it->second.type) {
        case 1:
            if (s[0] < s[1])
                return true;
            break;
        case 3:
            if (s[2] < s[3])
                return true;
            break;
        case 2: case 4: case 5: case 6: case 7: case 8: case 10: case 13:
            return true;
        default:
            break;
        }
    }
    return false;
}

} // namespace

void Page::Open() {
    std::scoped_lock lock{mutex};
    tab = 0, picked.clear(), offset = 0;
}

bool Page::Tab(int k) {
    if (k < 0 || k > 3)
        return false;
    std::scoped_lock lock{mutex};
    if (k != tab)
        tab = k, picked.clear(), offset = 0;
    return true;
}

bool Page::Cell(int cell) {
    std::scoped_lock lock{mutex};
    if (cell < 0 || static_cast<std::size_t>(cell) >= shown.size() || cell >= Slots)
        return false;
    picked = shown[static_cast<std::size_t>(cell)].item->row.label;
    pushed[cell] = tick;
    return true;
}

bool Page::UseOn(int brother, std::size_t at) {
    const Shown& s = shown[at];
    if (!s.takes[brother])
        return false;
    use = Use{s.item->row.label, s.item->row.sound, brother};
    return true;
}

bool Page::Brother(int brother) {
    std::scoped_lock lock{mutex};
    if (brother < 0 || brother > 1 || picked.empty())
        return false;
    const auto it = std::find_if(shown.begin(), shown.end(), [&](const Shown& s) { return s.item->row.label == picked; });
    return it != shown.end() && UseOn(brother, static_cast<std::size_t>(it - shown.begin()));
}

bool Page::Drop(int brother, int cell) {
    std::scoped_lock lock{mutex};
    if (brother < 0 || brother > 1 || cell < 0 || static_cast<std::size_t>(cell) >= shown.size())
        return false;
    // the dragged item is picked as well, used or not
    picked = shown[static_cast<std::size_t>(cell)].item->row.label;
    return UseOn(brother, static_cast<std::size_t>(cell));
}

bool Page::Pan(std::int64_t moved) {
    std::scoped_lock lock{mutex};
    if (max_offset <= 0 || slide <= 0)
        return false;
    // the thumb follows the finger
    const auto dy = static_cast<std::int32_t>(static_cast<std::uint32_t>(moved & 0xFFFFFFFF));
    offset = std::clamp(offset + static_cast<float>(dy) * max_offset / slide, 0.0f, max_offset);
    return true;
}

bool Page::Cancel() {
    std::scoped_lock lock{mutex};
    picked.clear();
    return true;
}

std::optional<Use> Page::TakeUse() {
    std::scoped_lock lock{mutex};
    return std::exchange(use, std::nullopt);
}

void Page::Light(const EdenDsmodHostApi& host, int b) {
    namespace A = MlbItemArt;
    Effect& e = effects[b];
    const float ms = std::chrono::duration<float, std::milli>(std::chrono::steady_clock::now() - e.start).count();
    if (ms > A::FxHoldMs + A::FxFadeMs + A::SparkLifeMs)
        e.on = false;
    if (!e.on)
        return;
    const std::string n = std::to_string(b);
    // the glows: held, then left to the runtime's fade
    const bool held = ms < A::FxHoldMs;
    for (int k = 0; k < 3; ++k)
        Int(host, "item.fx.p." + n + "." + FxNames[k], held && static_cast<int>(e.photo) == k);
    Int(host, "item.fx.b." + n + ".0", held && e.hp);
    Int(host, "item.fx.b." + n + ".1", held && e.bp);
    if (e.up_row >= 0)
        Int(host, "item.fx.i." + n + "." + std::to_string(e.up_row), held);
    // the sparkles: each slot's picture, place (its top left, the picture SparkPx across), size and turn while it lives
    const auto spark = [&](int slot, const A::SparkKey& key, float cx, float cy, A::Fx fx, bool photo) {
        const float life = ms - key.start, size = A::SparkScale(life) * key.size;
        if (size < 0.02f)
            return;
        const std::string k = n + "." + std::to_string(slot);
        const float px = static_cast<float>(photo ? A::PhotoSparkPx : A::StatSparkPx), rise = A::SparkRise * std::clamp(life / A::SparkLifeMs, 0.0f, 1.0f);
        Int(host, "item.sp." + k, 1);
        Text(host, "item.sp.src." + k, std::string{"module:mlb:item/spark/"} + FxNames[static_cast<int>(fx)] + (photo ? "/photo" : "/stat"));
        Int(host, "item.sp.x." + k, std::lround(cx + key.dx - px / 2));
        Int(host, "item.sp.y." + k, std::lround(cy + key.dy - rise - px / 2));
        Int(host, "item.sp.k." + k, std::lround(size * 1000));
        host.publish_f64(host.userdata, ("item.sp.r." + k).c_str(), A::SparkTurn(life));
    };
    const float x = static_cast<float>(PanelX[b]), y = static_cast<float>(PanelY);
    for (int j = 0; j < PhotoSlots; ++j)
        spark(j, A::PhotoSparks[j], x + A::PhotoX + A::PhotoW / 2.0f, y + A::PhotoY + A::PhotoH / 2.0f,
              e.hp && e.bp && j % 2 ? A::Fx::Bp : e.photo, true);
    for (int g = 0; g < 2; ++g)
        if (g == 0 ? e.hp : e.bp)
            for (int j = 0; j < BarSlots; ++j)
                spark(PhotoSlots + g * BarSlots + j, A::BarSparks[j], x + A::PanelGaugeX + A::PanelGaugeW / 2,
                      y + A::PanelRowsY + static_cast<int>(A::PanelRowH * (g + 0.5f)) + 4 + A::PanelGaugeH / 2, g == 0 ? A::Fx::Hp : A::Fx::Bp, false);
    if (e.up_row >= 0)
        for (int j = 0; j < IconSlots; ++j)
            spark(PhotoSlots + 2 * BarSlots + j, A::IconSparks[j], x + A::PanelIconX, y + A::PanelRowsY + A::PanelRowH * (e.up_row + 0.5f),
                  A::Fx::Up, false);
}

void Page::Sample(const EdenDsmodHostApi& host, const MlbGame::Items& state, bool on, const std::string& lang, MlbAssets::Store& store) {
    std::scoped_lock lock{mutex};
    ++tick;
    // a use the game took: what it changed on each brother lights him (a raised stat as a bean's, else the HP or BP healed)
    if (state.stats) {
        if (state.used != last_used && stats_known)
            for (int b = 0; b < 2; ++b) {
                const auto& now = state.brothers[static_cast<std::size_t>(b)];
                const auto& was = last_stats[static_cast<std::size_t>(b)];
                Effect e{true, std::chrono::steady_clock::now()};
                for (int k = 0; k < 6 && e.up_row < 0; ++k)
                    if (now[static_cast<std::size_t>(RaisedStat[k])] > was[static_cast<std::size_t>(RaisedStat[k])])
                        e.up_row = RaisedRow[k];
                if (e.up_row >= 0)
                    e.photo = MlbItemArt::Fx::Up;
                else {
                    e.hp = now[0] > was[0], e.bp = now[2] > was[2];
                    e.photo = e.hp ? MlbItemArt::Fx::Hp : MlbItemArt::Fx::Bp;
                }
                if (e.up_row >= 0 || e.hp || e.bp)
                    effects[b] = e;
            }
        last_stats = state.brothers, stats_known = true;
    }
    last_used = state.used;
    Int(host, "item.on", on);
    if (!on) {
        // no cells: the drag templates keyed on them stay empty while another section drags
        Int(host, "item.n", 0);
        shown.clear();
        return;
    }
    for (int b = 0; b < 2; ++b)
        Light(host, b);
    const auto data = store.ItemData();
    const auto avails = store.AvailData();
    // the picked tab's owned items in the menu's order, and whom each can help now
    std::unordered_map<std::string_view, std::int32_t> owned;
    for (const MlbGame::OwnedItem& o : state.owned)
        owned.emplace(o.label, o.count);
    shown.clear();
    for (const auto& e : *data) {
        const auto it = e.tab == tab ? owned.find(e.row.label) : owned.end();
        if (it == owned.end() || shown.size() >= static_cast<std::size_t>(Slots))
            continue;
        Shown s{&e, it->second};
        for (int b = 0; b < 2; ++b)
            s.takes[b] = tab < UsedTabs && e.row.field && (b == 0 || state.luigi) &&
                         (!state.stats || Helps(e.row, *avails, state.brothers[static_cast<std::size_t>(b)]));
        shown.push_back(s);
    }
    const auto at = std::find_if(shown.begin(), shown.end(), [&](const Shown& s) { return s.item->row.label == picked; });
    if (at == shown.end())
        picked.clear();
    const Shown* sel = at == shown.end() ? nullptr : &*at;

    // the brothers: their panels, their stats once the game gave them, lit or shaded while an item is picked
    for (int b = 0; b < 2; ++b) {
        const std::string n = std::to_string(b);
        Text(host, "item.panel." + n, "module:mlb:item/panel/" + n + "/" + lang);
        if (state.stats) {
            std::string key = "module:mlb:item/stats/" + n;
            for (const std::int32_t v : state.brothers[static_cast<std::size_t>(b)])
                key += "/" + std::to_string(v);
            Text(host, "item.stats." + n, key);
        }
        Int(host, "item.lit." + n, sel && sel->takes[b]);
        Int(host, "item.shade." + n, sel && !sel->takes[b]);
    }
    Text(host, "item.box", "module:mlb:item/box/" + std::to_string(tab));

    // the cells, scrolled by the module (the region itself never scrolls); a tapped one presses in
    const int n = static_cast<int>(shown.size()), rows = (n + Cols - 1) / Cols;
    const int view = PageBottom - PageTop, content = rows * RowPitch - (RowPitch - 128) + 2 * Margin;
    max_offset = static_cast<float>(std::max(0, content - view));
    offset = std::clamp(offset, 0.0f, max_offset);
    Int(host, "item.n", n);
    Int(host, "item.scroll", -std::lround(offset));
    for (int i = 0; i < n; ++i) {
        const Shown& s = shown[static_cast<std::size_t>(i)];
        const std::string k = std::to_string(i);
        const bool greyed = s.item->tab < UsedTabs && !s.takes[0] && !s.takes[1];
        const int look = &s == sel ? 1 : greyed ? 2 : 0;
        Text(host, "item.cell" + k, "module:mlb:item/cell/" + s.item->row.label + "/" + std::to_string(look) + "/" + lang + "/" + std::to_string(s.count));
        Text(host, "item.ghost" + k, "module:mlb:item/ghost/" + s.item->row.label);
        // whom it lights while it is dragged
        Int(host, "item.cm" + k, s.takes[0]), Int(host, "item.xm" + k, !s.takes[0]);
        Int(host, "item.cl" + k, s.takes[1]), Int(host, "item.xl" + k, !s.takes[1]);
        if (const double scale = MlbFieldArt::PushScale(tick, pushed[i]); scale != 1)
            Int(host, "item.scale" + k, std::lround(scale * 1000));
    }
    // the slider only when the items do not all fit
    const bool slider = max_offset > 0;
    const int thumb = slider ? std::clamp(static_cast<int>(std::lround(static_cast<float>(TrackH) * view / content)), MinThumb, TrackH) : TrackH;
    slide = static_cast<float>(TrackH - thumb);
    Int(host, "item.slider", slider);
    if (slider) {
        Int(host, "item.thumb.h", thumb);
        Int(host, "item.thumb.y", std::lround(slide * offset / max_offset));
    }
    Text(host, "item.info", sel ? "module:mlb:item/info/" + sel->item->row.label + "/" + lang : "module:mlb:item/hint/" + lang);
}

} // namespace MlbItemPage
