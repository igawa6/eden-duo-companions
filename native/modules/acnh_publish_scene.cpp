// SPDX-FileCopyrightText: Copyright 2026 Eden DSMod fork
// SPDX-License-Identifier: GPL-3.0-or-later

// T10 overlay sheet (G/t10-spec.md): the selector scene.sheet (0 none, 1 Conversation, 2-9 the
// event screens of acnh_publish_events.cpp) and the Conversation v4 binds (conv.*).
//
// Read-only: everything comes from the live snapshot (state names, money, clock). Friendship and
// Redd are not shown (owner, Nov 30). The sheet rises only when TalkPartner() names the speaker
// (owner, 10:51 PM); the player's talk state is cDemoTalk (LIVE Dec 1).
// No filler (owner, 10:51 PM): no tab-repeat pills, no wallet / savings / Nook Miles / clock tiles,
// so conv.tl / conv.fl / conv.bl are 0 and the card is the nameplate plus two lines.
// Open / close is debounced by conv_gate (acnh_sheet_gate.h): one epoch per talk.
#include "acnh_publish.h"
#include "acnh_publish_detail.h"

#include <chrono>
#include <cstdio>
#include <string>
#include <vector>

namespace acnh {

namespace {
struct Row {
    std::string label, value, sub, icon; ///< icon: a route ending in its size key ("...&d=")
    int on = -1; ///< tile badge: 1 check, 0 empty ring, -1 none
};
struct Pill {
    std::string label, icon;
    int page = 0; ///< ui_open argument
};
constexpr int NameBuckets[] = {240, 300, 360, 420, 480, 540, 600, 660};
} // namespace

void Publisher::BuildScene(const live::LiveSnapshot& s, bool ready, Out& o) {
    // ---- what is happening; conv_gate opens on 2 on samples, closes after 600 ms of off, and
    // keeps one epoch per talk (an off-on blip inside a talk never re-raises a closed sheet)
    const uint64_t now_ms = static_cast<uint64_t>(
        std::chrono::duration_cast<std::chrono::milliseconds>(
            std::chrono::steady_clock::now().time_since_epoch())
            .count());
    int raw = 0;
    if (ready) {
        const std::string& ps = s.player_ok ? s.player.name : std::string{};
        if (s.loading)
            raw = 2;
        else if (s.phone_open && !PhoneDriveBusy())
            raw = 3;
        // the player's state while talking is cDemoTalk (LIVE Dec 1; door prompts use it too,
        // which TalkPartner leaves empty)
        else if (ps.find("Talk") != std::string::npos)
            raw = 1;
    }
    if (raw != conv_raw) {
        conv_raw = raw;
        conv_hold = 1;
    } else if (conv_hold < 2) {
        ++conv_hold;
    }
    conv_gate.Step(raw != 0, now_ms);
    if (!conv_gate.open)
        conv_kind = 0;
    else if (raw != 0 && (conv_hold >= 2 || conv_kind == 0))
        conv_kind = raw; // a stable kind; held through the close so the fade keeps its content
    BuildEvents(s);
    // speaker gate (owner, 10:51 PM): no sheet while the speaker is unknown (TalkPartner empty).
    // A talk to an event's NPC is that event's sheet only: Chatting never rises for it, also not in
    // the samples before ev_gate opens (it did, and the sheet fade crossfaded the two, t4) or after
    // a dismiss.
    const bool conv = conv_gate.Shown() && conv_kind != 0 && !TalkPartner(s).empty() && !ev_talk;
    const int ev = EventSheet(s);
    conv_sheet = ev ? ev : conv ? 1 : 0; // a talk to an event's NPC shows that event's sheet
    o.I("scene.sheet", conv_sheet);
    // the sheet widgets' hide_bind: the runtime never applies a hide on the group's own gate
    // point, so they read this copy, which keeps the closing sheet's id through its fade
    if (conv_sheet != 0)
        sheet_held = conv_sheet;
    o.I("scene.sheet_held", sheet_held);
    o.I("ui.sheet.dismissed", conv_gate.dismissed);
    o.I("conv.epoch", conv_gate.epoch);
    if (!conv || ev) {
        o.I("conv.kind", 0);
        o.I("conv.tl", 0);
        o.I("conv.fl", 0);
        o.I("conv.bl", 0);
        o.I("conv.name.wb", -1);
        conv_pill = {};
        return;
    }

    // ---- text (EN, German for EUde; other languages use the English words for now)
    const bool de = lang == static_cast<int>(Lang::EUde);
    auto L = [de](const char* en, const char* ger) { return std::string{de ? ger : en}; };
    std::string name, kicker, lead, sub, stamp, load;
    std::vector<Row> tiles, facts; // no filler: nothing goes here (stats are not about the talk)
    std::vector<Pill> pills;       // no pills: the tabs sit right below the sheet
    switch (conv_kind) {
    case 1: { // uchat: the speaker's name (a special NPC such as "owl", else a villager label)
        const std::string who = TalkPartner(s);
        name = Msg("String/Npc/STR_SNpcName", who);
        if (name.empty() && services.catalog)
            name = services.catalog->VillagerName(static_cast<Lang>(std::max(lang, 0)), who);
        if (name.empty())
            name = L("Chatting", "Im Gespräch");
        else
            kicker = L("CHATTING", "IM GESPRÄCH");
        break; // no lead or sub: nothing else on this sheet is about the talk (card 1 is 146 high)
    }
    case 2: // uload
        name = L("On the way", "Unterwegs");
        load = name;
        lead = L("On the way", "Unterwegs");
        sub = L("where shows when known", "wohin, steht hier, sobald bekannt");
        break;
    default: // 3: NookPhone in use
        name = "NookPhone";
        kicker = L("IN USE", "IN BENUTZUNG");
        lead = L("NookPhone open", "NookPhone offen");
        sub = L("this comes back when it closes", "kommt zurück, sobald es zu ist");
        stamp = L("IN USE", "AKTIV");
        break;
    }
    // hidden-slot close-up: a slot without a value is dropped, the rest pack in order
    auto pack = [](std::vector<Row>& v) {
        std::erase_if(v, [](const Row& r) { return r.value.empty(); });
    };
    pack(tiles);
    pack(facts);
    if (tiles.size() > 4)
        tiles.resize(4);
    if (facts.size() > 2)
        facts.resize(2);
    if (pills.size() > 2)
        pills.resize(2);

    o.I("conv.kind", conv_kind);
    o.T("conv.name", name);
    // nameplate: text at scale 10 with 24 px each side (>= 12 px rule) on the narrowest bucket plate
    const int name_w = widths.Measure(name) + 48;
    int wb = static_cast<int>(std::size(NameBuckets)) - 1;
    for (int k = 0; k < static_cast<int>(std::size(NameBuckets)); ++k)
        if (name_w <= NameBuckets[k]) {
            wb = k;
            break;
        }
    o.I("conv.name.wb", wb);
    o.T("conv.kicker", kicker);
    o.T("conv.lead", lead);
    o.T("conv.sub", sub);
    o.T("conv.stamp", stamp);
    o.I("conv.stamp.on", !stamp.empty());
    o.T("conv.load.text", load);
    o.I("conv.load.short", load.size() <= 10);
    o.I("conv.tl", static_cast<int>(tiles.size()));
    for (size_t k = 0; k < 4; ++k) {
        const Row r = k < tiles.size() ? tiles[k] : Row{};
        const std::string p = "conv.t" + std::to_string(k) + ".";
        o.T(p + "label", r.label);
        o.T(p + "value", r.value);
        o.T(p + "icon", r.icon.empty() ? "" : std::string{pub::Key} + r.icon + "72");
        o.I(p + "on", r.on);
    }
    o.I("conv.fl", static_cast<int>(facts.size()));
    for (size_t k = 0; k < 2; ++k) {
        const Row r = k < facts.size() ? facts[k] : Row{};
        const std::string p = "conv.f" + std::to_string(k) + ".";
        o.T(p + "label", r.label);
        o.T(p + "value", r.value);
        o.T(p + "sub", r.sub);
        o.I(p + "hs", !r.sub.empty());
        o.T(p + "icon", r.icon.empty() ? "" : std::string{pub::Key} + r.icon + "76");
    }
    o.I("conv.bl", static_cast<int>(pills.size()));
    for (size_t k = 0; k < 2; ++k) {
        const Pill b = k < pills.size() ? pills[k] : Pill{};
        const std::string p = "conv.b" + std::to_string(k) + ".";
        o.T(p + "label", b.label);
        o.T(p + "icon", b.icon.empty() ? "" : std::string{pub::Key} + b.icon + "60");
        conv_pill[k] = b.page;
    }
}

// Talk partner (owner, 10:30 PM): the NPC the player is talking to, as its label ("dod" Orville,
// "owl" Blathers, a villager label such as "cat07"), or empty for none / unknown. The reader fills
// it while the player's state is a talk: the nearest visible NpcActor within reach
// (live::Reader::FindTalkPartner, LIVE Dec 1).
std::string Publisher::TalkPartner(const live::LiveSnapshot& s) const {
    return s.talk_label;
}

} // namespace acnh
