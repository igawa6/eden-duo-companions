// SPDX-FileCopyrightText: Copyright 2026 Fab
// SPDX-License-Identifier: GPL-3.0-or-later
#include "mlb_gear_page.h"

#include <cmath>
#include <utility>

#include "mlb_field_art.h"
#include "mlb_item_art.h"

namespace MlbGearPage {
namespace {

// the manifest's grid (tools/gen_manifest.py GEAR_*, as the Items'): rows RowPitch apart from GridTop, inside the box's page
// from PageTop to PageBottom with a margin; the slider's track TrackH long; the panels' places
constexpr int Cols = 5, RowPitch = 136, PageTop = 104, PageBottom = 768, Margin = 14, TrackH = 636, MinThumb = 48;
constexpr int PanelX[2]{14, 982}, PanelY = 18;
// a refusal's word stays ToastMs, then fades over the manifest's GEAR_TOAST_MS
constexpr float ToastMs = 1800, ToastFadeMs = 300;
// an order the game never answered stops waiting for its hop
constexpr float SentMs = 3000;
// the game's NotDecide sound
constexpr const char* Refused = "Play_SE_UI_DECISION_VOID";

void Int(const EdenDsmodHostApi& host, const std::string& name, std::int64_t v) {
    host.publish_i64(host.userdata, name.c_str(), v);
}
void Text(const EdenDsmodHostApi& host, const std::string& name, const std::string& v) {
    host.publish_text(host.userdata, name.c_str(), v.c_str());
}

// the box's tabs: boots, hammers, wear, gloves and accessories (EquipmentType 1..5)
bool InTab(int tab, int type) {
    return tab < 3 ? type == tab + 1 : type == 4 || type == 5;
}
// a gear of a type in a slot: boots, hammer, wear, then gloves and accessories in either of the last two
bool Fits(int type, int slot) {
    return type >= 1 && type <= 3 ? slot == type - 1 : (type == 4 || type == 5) && (slot == 3 || slot == 4);
}
float Since(std::chrono::steady_clock::time_point t) {
    return std::chrono::duration<float, std::milli>(std::chrono::steady_clock::now() - t).count();
}

} // namespace

void Page::Open() {
    std::scoped_lock lock{mutex};
    tab = 0, picked.clear(), offset = 0;
    Disarm();
}

bool Page::Tab(int k) {
    if (k < 0 || k > 3)
        return false;
    std::scoped_lock lock{mutex};
    Disarm();
    if (k != tab)
        tab = k, picked.clear(), offset = 0;
    return true;
}

bool Page::Cell(int cell) {
    std::scoped_lock lock{mutex};
    if (cell < 0 || static_cast<std::size_t>(cell) >= shown.size() || cell >= Slots)
        return false;
    Disarm();
    const std::string& label = shown[static_cast<std::size_t>(cell)].row->label;
    picked = picked == label ? std::string{} : label;
    pushed[cell] = tick;
    return true;
}

int Page::TypeOf(const std::string& label) const {
    const auto it = label.empty() ? by_label.end() : by_label.find(label);
    return it == by_label.end() ? 0 : it->second->type;
}

int Page::Target(int b, const MlbTables::EquipRow& row) const {
    if (row.type >= 1 && row.type <= 3)
        return row.type - 1;
    // gloves and accessories: the slot holding the same kind (never two), else the first free open one, else the first
    const auto& worn = gear.worn[static_cast<std::size_t>(b)];
    for (const int k : {3, 4})
        if (TypeOf(worn[static_cast<std::size_t>(k)]) == row.type)
            return k;
    for (const int k : {3, 4})
        if (gear.open[static_cast<std::size_t>(b)][static_cast<std::size_t>(k)] && worn[static_cast<std::size_t>(k)].empty())
            return k;
    return 3;
}

// the game's IsEquippableItem_Optimize for one brother and slot, with the other brother's only copies refused
Page::Refusal Page::Check(int b, const Shown& s, int slot) const {
    const MlbTables::EquipRow& row = *s.row;
    if (!gear.party[static_cast<std::size_t>(b)])
        return Refusal::Away;
    if (!Fits(row.type, slot))
        return Refusal::Misfit;
    if (!gear.open[static_cast<std::size_t>(b)][static_cast<std::size_t>(slot)])
        return Refusal::Locked;
    if (s.marks >> b & 1)
        return Refusal::Current;
    int worn = 0;
    for (const auto& slots : gear.worn)
        worn += static_cast<int>(std::count(slots.begin(), slots.end(), row.label));
    if (s.count - worn <= 0)
        return Refusal::Partner;
    if (slot >= 3 && TypeOf(gear.worn[static_cast<std::size_t>(b)][static_cast<std::size_t>(7 - slot)]) == row.type)
        return row.type == 4 ? Refusal::Gloves : Refusal::Accessory;
    return Refusal::None;
}

void Page::Toast(const std::string& kind, int brother) {
    toast = kind, toast_bro = brother, toast_since = Clock::now();
}

void Page::Disarm() {
    if (armed_bro >= 0 && toast == "remove")
        toast_since = Clock::now() - std::chrono::milliseconds(static_cast<int>(ToastMs));
    armed_bro = armed_slot = -1;
}

bool Page::PutOn(int b, std::size_t at, int slot) {
    const Shown& s = shown[at];
    const Refusal why = Check(b, s, slot);
    if (why == Refusal::None) {
        order = MlbGame::GearOrder{b, slot, s.row->label, s.row->type, false};
        return true;
    }
    sounds.emplace_back(Refused);
    switch (why) {
    case Refusal::Away: Toast("away", b); break;
    case Refusal::Current: Toast("current"); break;
    case Refusal::Partner: Toast("worn", 1 - b); break;
    case Refusal::Gloves: Toast("gloves"); break;
    case Refusal::Accessory: Toast("accessory"); break;
    default: break;
    }
    return false;
}

bool Page::Brother(int b) {
    std::scoped_lock lock{mutex};
    Disarm();
    if (b < 0 || b > 1 || picked.empty())
        return false;
    const auto it = std::find_if(shown.begin(), shown.end(), [&](const Shown& s) { return s.row->label == picked; });
    return it != shown.end() && PutOn(b, static_cast<std::size_t>(it - shown.begin()), it->target[b]);
}

bool Page::Slot(int b, int k) {
    std::scoped_lock lock{mutex};
    if (b < 0 || b > 1 || k < 0 || k > 4)
        return false;
    const auto it = picked.empty() ? shown.end() : std::find_if(shown.begin(), shown.end(), [&](const Shown& s) { return s.row->label == picked; });
    const std::size_t at = static_cast<std::size_t>(it - shown.begin());
    // the picked gear into this slot when it fits there
    if (it != shown.end() && Fits(it->row->type, k)) {
        Disarm();
        return PutOn(b, at, k);
    }
    const std::string worn = gear.worn[static_cast<std::size_t>(b)][static_cast<std::size_t>(k)];
    if (worn.empty() || !gear.open[static_cast<std::size_t>(b)][static_cast<std::size_t>(k)]) {
        // nothing to take off here: the picked gear as for a tap on him
        Disarm();
        return it != shown.end() && PutOn(b, at, it->target[b]);
    }
    if (armed_bro == b && armed_slot == k) {
        // the second tap: off it comes, as the game's own Remove does (not while he is away)
        Disarm();
        if (!gear.party[static_cast<std::size_t>(b)]) {
            sounds.emplace_back(Refused);
            Toast("away", b);
            return false;
        }
        order = MlbGame::GearOrder{b, k, worn, TypeOf(worn), true};
        return true;
    }
    Disarm();
    armed_bro = b, armed_slot = k;
    Toast("remove");
    return true;
}

bool Page::Drop(int b, int slot, int cell) {
    std::scoped_lock lock{mutex};
    if (b < 0 || b > 1 || cell < 0 || static_cast<std::size_t>(cell) >= shown.size())
        return false;
    Disarm();
    // the dragged gear is picked as well, put on or not; on one of his slots it goes there when it fits
    const Shown& s = shown[static_cast<std::size_t>(cell)];
    picked = s.row->label;
    return PutOn(b, static_cast<std::size_t>(cell), slot >= 0 && Fits(s.row->type, slot) ? slot : s.target[b]);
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

std::optional<MlbGame::GearOrder> Page::TakeOrder() {
    std::scoped_lock lock{mutex};
    if (order)
        sent = order, sent_taken = gear.taken, sent_refused = gear.refused, sent_at = Clock::now();
    return std::exchange(order, std::nullopt);
}

std::vector<std::string> Page::TakeSounds() {
    std::scoped_lock lock{mutex};
    return std::exchange(sounds, {});
}

std::vector<MlbGame::GearAsk> Page::Asks() {
    std::scoped_lock lock{mutex};
    return asks;
}

void Page::Sample(const EdenDsmodHostApi& host, const MlbGame::Items& items, const MlbGame::Gear& state, bool on, const std::string& lang,
                  MlbAssets::Store& store) {
    namespace A = MlbItemArt;
    std::scoped_lock lock{mutex};
    ++tick;
    gear = state;
    // the order sent: once the game took it its slot hops, and gear put on is no longer picked (a tap on a slot then arms it)
    if (sent && state.taken != sent_taken) {
        if (!sent->remove) {
            hop_bro = sent->brother, hop_slot = sent->slot, hop_since = Clock::now();
            if (picked == sent->label)
                picked.clear();
        }
        sent.reset();
    } else if (sent && (state.refused != sent_refused || Since(sent_at) > SentMs)) {
        sent.reset();
    }
    Int(host, "gear.on", on);
    if (!on) {
        // no cells: the drag templates keyed on them stay empty while another section drags
        Int(host, "gear.n", 0), Int(host, "gear.slots", 0);
        shown.clear(), asks.clear();
        armed_bro = armed_slot = -1, toast.clear();
        return;
    }
    if (const auto t = store.GearData(); t != table) {
        table = t, by_label.clear();
        for (const MlbTables::EquipRow& r : *table)
            by_label.emplace(r.label, &r);
    }
    // the picked tab's owned gear in the menu's order, who wears it, where a tap on each brother puts it and whether he can
    std::unordered_map<std::string_view, std::int32_t> owned;
    for (const MlbGame::OwnedItem& o : items.owned)
        owned.emplace(o.label, o.count);
    shown.clear();
    for (const MlbTables::EquipRow& r : *table) {
        const auto it = InTab(tab, r.type) ? owned.find(r.label) : owned.end();
        if (it == owned.end() || shown.size() >= static_cast<std::size_t>(Slots))
            continue;
        Shown s{&r, it->second};
        for (int b = 0; b < 2; ++b)
            for (const std::string& w : state.worn[static_cast<std::size_t>(b)])
                if (w == r.label)
                    s.marks |= 1 << b;
        for (int b = 0; b < 2; ++b)
            s.target[b] = Target(b, r), s.refusal[b] = Check(b, s, s.target[b]);
        shown.push_back(s);
    }
    std::stable_sort(shown.begin(), shown.end(), [](const Shown& a, const Shown& b) { return a.row->order < b.row->order; });
    const auto at = std::find_if(shown.begin(), shown.end(), [&](const Shown& s) { return s.row->label == picked; });
    if (at == shown.end())
        picked.clear();
    const Shown* sel = at == shown.end() ? nullptr : &*at;
    // the badges of a gear on a brother: its changes once the game gave them, none when it changes nothing
    const auto badges = [&](const Shown& s, int b) -> std::string {
        if (s.refusal[b] != Refusal::None || !state.diffs)
            return {};
        const auto d = state.diffs->find(MlbGame::GearAsk{b, s.target[b], s.row->label}.Key());
        if (d == state.diffs->end() || std::all_of(d->second.begin(), d->second.end(), [](std::int32_t v) { return v == 0; }))
            return {};
        std::string key = "module:mlb:item/badges/";
        for (std::size_t k = 0; k < d->second.size(); ++k)
            key += (k ? "," : "") + std::to_string(d->second[k]);
        return key;
    };
    // the comparisons to make, the picked gear's first
    asks.clear();
    const auto ask = [&](const Shown& s) {
        for (int b = 0; b < 2; ++b)
            if (s.refusal[b] == Refusal::None)
                asks.push_back({b, s.target[b], s.row->label, s.row->type});
    };
    if (sel)
        ask(*sel);
    for (const Shown& s : shown)
        if (&s != sel)
            ask(s);

    // the brothers: their panels and slots, the one hopping (and its puffs), lit or shaded while a gear is picked (the one
    // that took it keeps his light until it has landed), the picked gear's badges
    const float hop_ms = hop_bro >= 0 ? Since(hop_since) : 0, landed = A::HopUpMs + A::HopDownMs, held = landed + A::PuffMs;
    if (hop_bro >= 0 && hop_ms >= held)
        hop_bro = hop_slot = -1;
    for (int b = 0; b < 2; ++b) {
        const std::string n = std::to_string(b);
        Text(host, "gear.panel." + n, "module:mlb:item/gearpanel/" + n + "/" + lang);
        for (int k = 0; k < 5; ++k) {
            const std::string& w = state.worn[static_cast<std::size_t>(b)][static_cast<std::size_t>(k)];
            const bool open = state.open[static_cast<std::size_t>(b)][static_cast<std::size_t>(k)];
            // the manifest's list of slots: Mario's five, then Luigi's, each placed here and lifted while it hops; a worn one armed
            // for removal fades to its red copy over it
            const std::string i = std::to_string(b * 5 + k), s = n + "." + std::to_string(k), slot = "module:mlb:item/gearslot/" + std::to_string(k) + "/";
            Text(host, "gear.slot" + i, slot + (!open ? "2/-/" : w.empty() ? "1/-/" : "0/" + w + "/") + lang);
            Int(host, "gear.arm." + s, b == armed_bro && k == armed_slot && open && !w.empty());
            if (open && !w.empty())
                Text(host, "gear.arm.src." + s, slot + "3/" + w + "/" + lang);
            Int(host, "gear.sx" + i, PanelX[b] + std::lround(A::GearSlotX));
            Int(host, "gear.sy" + i, std::lround(PanelY + A::GearSlotY[k] - (b == hop_bro && k == hop_slot ? A::HopLift(hop_ms) : 0)));
        }
        const bool keep = b == hop_bro, takes = sel && sel->refusal[b] == Refusal::None;
        Int(host, "gear.lit." + n, keep || takes);
        Int(host, "gear.shade." + n, sel && !takes && !keep);
        const std::string badge = sel ? badges(*sel, b) : std::string{};
        Int(host, "gear.badge." + n, !badge.empty());
        if (!badge.empty())
            Text(host, "gear.badge.src." + n, badge);
        const bool puff = b == hop_bro && hop_ms >= landed;
        Int(host, "gear.puff." + n, puff);
        if (puff) {
            const int frame = std::clamp(static_cast<int>((hop_ms - landed) / A::PuffMs * A::PuffFrames), 0, A::PuffFrames - 1);
            Text(host, "gear.puff.src." + n, "module:mlb:item/puff/" + std::to_string(frame));
            Int(host, "gear.puff.y." + n, std::lround(PanelY + A::GearSlotY[hop_slot] + A::GearSlotH - A::PuffFoot));
        }
    }
    Int(host, "gear.slots", 10);
    Text(host, "gear.box", "module:mlb:item/gearbox/" + std::to_string(tab));
    // the slot pictures a touch may show next, made ahead (the manifest's GEAR_PREFETCH): each worn slot armed, each slot
    // empty, the picked gear in each brother's slot for it
    int pre = 0;
    const auto prefetch = [&](const std::string& key) { Text(host, "gear.pre." + std::to_string(pre++), key); };
    for (int b = 0; b < 2; ++b)
        for (int k = 0; k < 5; ++k) {
            const std::string& w = state.worn[static_cast<std::size_t>(b)][static_cast<std::size_t>(k)];
            prefetch("module:mlb:item/gearslot/" + std::to_string(k) + (w.empty() ? "/1/-/" : "/3/" + w + "/") + lang);
        }
    for (int k = 0; k < 5; ++k)
        prefetch("module:mlb:item/gearslot/" + std::to_string(k) + "/1/-/" + lang);
    for (int b = 0; b < 2; ++b)
        prefetch(sel ? "module:mlb:item/gearslot/" + std::to_string(sel->target[b]) + "/0/" + sel->row->label + "/" + lang : std::string{});

    // the cells, scrolled by the module; a tapped one presses in
    const int n = static_cast<int>(shown.size()), rows = (n + Cols - 1) / Cols;
    const int view = PageBottom - PageTop, content = rows * RowPitch - (RowPitch - 128) + 2 * Margin;
    max_offset = static_cast<float>(std::max(0, content - view));
    offset = std::clamp(offset, 0.0f, max_offset);
    Int(host, "gear.n", n);
    Int(host, "gear.scroll", -std::lround(offset));
    for (int i = 0; i < n; ++i) {
        const Shown& s = shown[static_cast<std::size_t>(i)];
        const std::string k = std::to_string(i);
        const bool greyed = s.refusal[0] != Refusal::None && s.refusal[1] != Refusal::None;
        const int look = &s == sel ? 1 : greyed ? 2 : 0;
        Text(host, "gear.cell" + k, "module:mlb:item/gearcell/" + s.row->label + "/" + std::to_string(look) + "/" + lang + "/" + std::to_string(s.count) + "/" +
                                        std::to_string(s.marks));
        Text(host, "gear.ghost" + k, "module:mlb:item/gearghost/" + s.row->label);
        // whom it lights while it is dragged, and the badges round their heads
        for (int b = 0; b < 2; ++b) {
            const std::string who = (b ? "l" : "m") + k;
            const bool takes = s.refusal[b] == Refusal::None;
            Int(host, "gear.c" + who, takes), Int(host, "gear.x" + who, !takes);
            const std::string badge = badges(s, b);
            Int(host, "gear.h" + who, !badge.empty());
            if (!badge.empty())
                Text(host, "gear.b" + who, badge);
        }
        if (const double scale = MlbFieldArt::PushScale(tick, pushed[i]); scale != 1)
            Int(host, "gear.scale" + k, std::lround(scale * 1000));
    }
    const bool slider = max_offset > 0;
    const int thumb = slider ? std::clamp(static_cast<int>(std::lround(static_cast<float>(TrackH) * view / content)), MinThumb, TrackH) : TrackH;
    slide = static_cast<float>(TrackH - thumb);
    Int(host, "gear.slider", slider);
    if (slider) {
        Int(host, "gear.thumb.h", thumb);
        Int(host, "gear.thumb.y", std::lround(slide * offset / max_offset));
    }
    Text(host, "gear.info", sel ? "module:mlb:item/gearinfo/" + sel->row->label + "/" + lang : "module:mlb:item/gearhint/" + lang);
    // a word over the box: the removal's while a slot is armed, a refusal's for a while; its picture kept while it fades
    const float said = toast.empty() ? 0 : Since(toast_since);
    const bool word = !toast.empty() && (toast == "remove" ? armed_bro >= 0 : said < ToastMs);
    if (!toast.empty() && !word && said >= ToastMs + ToastFadeMs && !(toast == "remove" && armed_bro >= 0))
        toast.clear();
    Int(host, "gear.toast", word);
    if (!toast.empty())
        Text(host, "gear.toast.src", "module:mlb:item/gearmsg/" + toast + "/" + lang + (toast_bro >= 0 ? "/" + std::to_string(toast_bro) : ""));
}

} // namespace MlbGearPage
