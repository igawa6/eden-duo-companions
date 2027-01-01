// SPDX-FileCopyrightText: Copyright 2026 Eden DSMod fork
// SPDX-License-Identifier: GPL-3.0-or-later

// The Adventure hub: the rules that open each warp pad, the totals, the live reader on a
// synthetic guest, and the pages' published state.

#include "ctr_reader.h"

#include <cassert>
#include <cmath>
#include <cstring>
#include <map>
#include <string>
#include <utility>

using namespace CtrHub;

namespace {

const Zone& Find(int track, Kind kind) {
    for (const Zone& z : Zones)
        if (z.track == track && z.kind == kind)
            return z;
    assert(false);
    return Zones[0];
}

void Totals() {
    Progress all;
    all.trophies = TrophyTotal, all.keys = KeyTotal, all.oxide_first = all.oxide_final = true;
    all.rewarded.fill(~0u);
    int have = 0, total = 0, races = 0, pads = 0;
    std::array<int, ColourCount> tokens{};
    for (int a = 1; a <= AreaCount; ++a) {
        const Tally t = AreaTally(all, a);
        assert(t.have == t.total && AreaTally({}, a).have == 0 && AreaTally({}, a).total == t.total);
        have += t.have, total += t.total;
        bool contiguous = true, seen = false, left = false;
        for (const Zone& z : Zones) {
            if (z.area == a)
                contiguous = contiguous && !left, seen = true, ++pads;
            else
                left = seen;
        }
        assert(contiguous && seen);
    }
    for (const Zone& z : Zones) {
        races += z.kind == Kind::Race;
        if (z.kind == Kind::Race || z.kind == Kind::Arena)
            ++tokens[z.colour];
        assert(ZoneState(all, z) == State::Complete);
    }
    assert(pads == ZoneCount && races == TrophyTotal);
    for (const int n : tokens)
        assert(n == 4); // each gem cup takes the four tokens of its colour
    // trophies, tokens, relics, keys, gems and the two wins over Oxide
    assert(total == TrophyTotal + TokenTotal + RelicTotal + KeyTotal + GemTotal + 2 && have == total);
}

void Rules() {
    Progress p; // a new adventure
    assert(ZoneState(p, Find(0, Kind::Race)) == State::Open && ZoneState(p, Find(1, Kind::Race)) == State::Open);
    assert(ZoneState(p, Find(2, Kind::Race)) == State::Locked && ZoneState(p, Find(18, Kind::Arena)) == State::Locked);
    assert(ZoneState(p, Find(1, Kind::Boss)) == State::Locked);
    p.trophies = 4;
    for (int t = 0; t < 4; ++t)
        p.rewarded[t] = Trophy;
    assert(ZoneState(p, Find(1, Kind::Boss)) == State::Open);
    assert(ZoneState(p, Find(0, Kind::Race)) == State::Won && !ChallengeOpen(p, Find(0, Kind::Race)));
    p.keys = 1;
    p.rewarded[1] |= BossKey;
    assert(ZoneState(p, Find(1, Kind::Boss)) == State::Complete);
    assert(ZoneState(p, Find(18, Kind::Arena)) == State::Open && ChallengeOpen(p, Find(0, Kind::Race)));
    // a token and any relic complete a race
    p.rewarded[0] |= TokenRed;
    assert(ZoneState(p, Find(0, Kind::Race)) == State::Won);
    p.rewarded[0] |= RelicGold;
    assert(ZoneState(p, Find(0, Kind::Race)) == State::Complete);
    assert(HasRelic(p.rewarded[0], RelicSapphire) && HasRelic(p.rewarded[0], RelicGold) &&
           !HasRelic(p.rewarded[0], RelicPlatinum));
    assert(p.Relics() == 1 && p.RelicTier(RelicPlatinum) == 0);
    // four red tokens open the red cup, whose gem is recorded on Crash Cove
    for (const int t : {2, 8, 10})
        p.rewarded[t] |= TokenRed;
    assert(p.Tokens(Red) == 4 && ZoneState(p, Find(0, Kind::Cup)) == State::Open);
    p.rewarded[0] |= GemRed;
    assert(p.Gems() == 1 && ZoneState(p, Find(0, Kind::Cup)) == State::Complete);
    assert(ZoneState(p, Find(0, Kind::Race)) == State::Complete);
    // Slide Coliseum: ten relics; Turbo Track: the five gems
    assert(ZoneState(p, Find(4, Kind::Relic)) == State::Locked);
    for (const int t : {0, 1, 2, 3, 6, 7, 8, 9, 10, 11})
        p.rewarded[t] |= RelicSapphire;
    assert(ZoneState(p, Find(4, Kind::Relic)) == State::Open && ZoneState(p, Find(5, Kind::Relic)) == State::Locked);
    // Oxide: four keys, and a rematch for everything
    const Zone& oxide = Find(17, Kind::Boss);
    assert(ZoneState(p, oxide) == State::Locked);
    p.keys = 4;
    assert(ZoneState(p, oxide) == State::Open);
    p.oxide_first = true;
    assert(ZoneState(p, oxide) == State::Won);
    p.oxide_final = true;
    assert(ZoneState(p, oxide) == State::Complete);
}

void Maps() {
    // every pad and door stands on its own area's map, and inside the world page's map
    for (const Zone& z : Zones) {
        float u, v, x, y;
        ProjectToArea(Areas[z.area], z.x, z.y, u, v);
        assert(u > 0.02f && u < 0.98f && v > 0.02f && v < 0.98f);
        CtrArt::HubWorldPoint(z.x, z.y, x, y);
        assert(x > CtrArt::HubWorldX && x < CtrArt::HubWorldX + CtrArt::HubWorldW && y > CtrArt::HubWorldY &&
               y < CtrArt::HubWorldY + CtrArt::HubWorldH);
    }
    for (const Exit& e : Exits) {
        float u, v;
        ProjectToArea(Areas[e.area], e.x, e.y, u, v);
        assert(u > 0 && u < 1 && v > 0 && v < 1);
        bool back = false;
        for (const Exit& o : Exits)
            back = back || (o.area == e.to && o.to == e.area && o.keys == e.keys);
        assert(back);
    }
}

} // namespace

namespace CtrReader {
struct ReaderTestAccess {
    /// A guest with the hub loaded and a save of 8 trophies and 2 keys.
    struct Guest {
        static constexpr std::uint64_t Main = 0x100000, Manager = 0x8000000, Slot = 0x8010000, System = 0x8020000,
                                       List = 0x8020100, Items = 0x8020200, Info = 0x8100000, Client = 0x8030000,
                                       Level = 0x8040000, Racers = 0x8050000;
        std::map<std::uint64_t, std::uint8_t> bytes;
        std::map<std::string, std::int64_t> ints;
        std::map<std::string, double> floats;
        std::map<std::string, std::string> text;
        EdenDsmodHostApi host{};
        template <class T>
        void Put(std::uint64_t at, T value) {
            const auto* p = reinterpret_cast<const std::uint8_t*>(&value);
            for (std::size_t i = 0; i < sizeof value; ++i)
                bytes[at + i] = p[i];
        }
        void Text(std::uint64_t at, const std::string& s) {
            for (std::size_t i = 0; i < 64; ++i)
                bytes[at + i] = i < s.size() ? static_cast<std::uint8_t>(s[i]) : 0;
        }
        static std::uint64_t InfoOf(int track) { return Info + 0x1000ull * (track + 1); }
        static std::uint64_t SessionOf(int track) { return InfoOf(track) + 0x800; }
        void SetLevel(const std::string& s) { Text(Level, s); }
        explicit Guest(std::uint64_t delta = 0) {
            host.userdata = this;
            host.main_base = Main;
            host.is_mapped = [](void* p, std::uint64_t at, std::uint64_t size) -> EdenDsmodBool {
                auto& g = *static_cast<Guest*>(p);
                for (std::uint64_t i = 0; i < size; ++i)
                    if (!g.bytes.contains(at + i))
                        return EDEN_DSMOD_FALSE;
                return EDEN_DSMOD_TRUE;
            };
            host.read_memory = [](void* p, std::uint64_t at, void* out, std::size_t size) -> EdenDsmodBool {
                auto& g = *static_cast<Guest*>(p);
                for (std::uint64_t i = 0; i < size; ++i) {
                    const auto it = g.bytes.find(at + i);
                    if (it == g.bytes.end())
                        return EDEN_DSMOD_FALSE;
                    static_cast<std::uint8_t*>(out)[i] = it->second;
                }
                return EDEN_DSMOD_TRUE;
            };
            host.publish_i64 = [](void* p, const char* n, std::int64_t v) { static_cast<Guest*>(p)->ints[n] = v; };
            host.publish_f64 = [](void* p, const char* n, double v) { static_cast<Guest*>(p)->floats[n] = v; };
            host.publish_text = [](void* p, const char* n, const char* v) { static_cast<Guest*>(p)->text[n] = v; };
            if (delta) {
                static std::uint64_t shift;
                shift = delta;
                host.get_i64 = [](void*, const char*, std::int64_t) { return static_cast<std::int64_t>(shift); };
            }
            const std::uint64_t statics = Main + delta;
            Put<std::uint64_t>(statics + 0x4D44710, Client);
            Put<std::uint64_t>(Client + 0xC0, Level);
            Put<std::uint64_t>(Client + 0x88, 0);
            Put<std::int32_t>(Client + 0x144, 1);
            SetLevel("octane/h100_hub/h100_hub");
            Put<std::uint64_t>(statics + 0x4D5D7F8, Manager);
            Put<std::int32_t>(Manager + 0xD60, 3);
            Put<std::uint64_t>(Manager + 0xDC0, Slot);
            for (std::uint64_t at = 0; at < 0x60; ++at)
                bytes[Slot + at] = 0;
            Put<std::int32_t>(Slot + 0x0C, 8);
            Put<std::int32_t>(Slot + 0x10, 2);
            Put<std::uint64_t>(statics + 0x4D74030, System);
            Put<std::uint64_t>(System + 0x28, List);
            Put<std::uint32_t>(List + 0x0C, TrackCount + 1);
            Put<std::uint64_t>(List + 0x20, Items);
            Put<std::uint64_t>(Items, Info); // a level that is no track
            Put<std::uint64_t>(Info + 0x10, Info + 0x400);
            Text(Info + 0x400, "octane/octane_credits/octane_credits");
            Put<std::uint64_t>(Info + 0x160, 0);
            for (int t = 0; t < TrackCount; ++t) {
                const std::uint64_t info = InfoOf(t), save = info + 0x600;
                Put<std::uint64_t>(Items + 8ull * (t + 1), info);
                Put<std::uint64_t>(info + 0x10, info + 0x400);
                Text(info + 0x400, "octane/" + std::string(Tracks[t].id) + "/" + std::string(Tracks[t].id));
                Put<std::uint64_t>(info + 0xA0, info + 0x440);
                Text(info + 0x440, std::string(Tracks[t].name));
                Put<std::uint64_t>(info + 0xB0, 0);
                Put<std::uint64_t>(info + 0x160, save);
                Put<std::uint64_t>(save + 0x20, SessionOf(t));
                Put<std::uint32_t>(SessionOf(t) + 0x50, t < 4 || (t >= 6 && t < 10) ? Trophy : 0u);
            }
            Put<std::uint32_t>(SessionOf(1) + 0x50, Trophy | BossKey);
            Put<std::uint32_t>(SessionOf(8) + 0x50, Trophy | BossKey);
            // the hub's only racer: no race position yet
            const std::uint64_t list = Racers + 0x100, items = Racers + 0x200, racer = Racers + 0x1000,
                                kart = Racers + 0x2000, entity = Racers + 0x3000, drv = Racers + 0x4000;
            Put<std::uint64_t>(statics + 0x4D64F10, Racers);
            Put<std::uint64_t>(Racers + 0x10, list);
            Put<std::uint32_t>(list + 0x0C, 1);
            Put<std::uint64_t>(list + 0x20, items);
            Put<std::uint64_t>(items, racer);
            for (std::uint64_t at = 0; at < 0x100; ++at)
                bytes[racer + at] = 0;
            Put<std::uint64_t>(racer + 0x20, kart);
            Put<std::uint64_t>(racer + 0x30, drv);
            Put<std::uint64_t>(kart + 0x28, entity);
            Put<float>(entity + 0x20, 9259);
            Put<float>(entity + 0x24, -12019);
            Put<std::uint64_t>(drv + 0x28, drv + 0x100);
            Put<std::uint64_t>(drv + 0x158, drv + 0x200);
            Put<std::uint64_t>(drv + 0x160, drv + 0x240);
            Text(drv + 0x200, "DriverCrash");
            Text(drv + 0x240, "Crash");
        }
    };

    static void Live(std::uint64_t delta) {
        Guest g{delta};
        CtrArt::Library art;
        Reader r{art};
        r.Sample(g.host);
        assert(g.ints["hub.on"] == 1 && g.ints["ctr.race"] == 0 && g.ints["ctr.wait"] == 0);
        assert(r.hub_progress.trophies == 8 && r.hub_progress.keys == 2 && r.hub_progress.rewarded[8] == (Trophy | BossKey));
        assert(r.hub_progress.names[0] == "Crash Cove");
        // the page opens on the player's area, without a marker before its map is composed
        assert(g.ints["hub.v0"] == 1 && g.text["hub.pic"].starts_with("module:ctr:hub:area:3:") && g.ints["hub.m0"] == 0);
        // the world page shows the player at once
        r.SetHubView(1);
        r.Sample(g.host);
        assert(g.ints["hub.v1"] == 1 && g.ints["hub.v0"] == 0 && g.ints["hub.m1"] == 1 && g.ints["hub.m0"] == 0);
        assert(g.text["hub.h"] == "module:ctr:headp:DriverCrash");
        float x, y;
        CtrArt::HubWorldPoint(9259, -12019, x, y);
        assert(std::abs(g.floats["hub.x"] + CtrArt::HubWorldMarkerPx / 2.0 - x) < 0.01 &&
               std::abs(g.floats["hub.y"] + CtrArt::HubWorldMarkerPx / 2.0 - y) < 0.01);
        // a tapped area opens and stays while the player does not change area; arrows wrap around
        r.ShowHubArea(5);
        r.Sample(g.host);
        assert(g.text["hub.pic"].starts_with("module:ctr:hub:area:5:"));
        r.StepHubArea(1);
        r.Sample(g.host);
        assert(g.text["hub.pic"].starts_with("module:ctr:hub:area:1:"));
        r.StepHubArea(-1);
        r.ShowHubArea(9);
        r.SetHubView(7);
        r.Sample(g.host);
        assert(g.text["hub.pic"].starts_with("module:ctr:hub:area:5:"));
        g.Put<std::int32_t>(Guest::Manager + 0xD60, 4);
        r.Sample(g.host);
        assert(g.text["hub.pic"].starts_with("module:ctr:hub:area:4:"));
        // a new token changes the pictures' key within a second
        const std::string before = g.text["hub.bar"];
        g.Put<std::uint32_t>(Guest::SessionOf(0) + 0x50, Trophy | TokenRed);
        for (int i = 0; i < 60; ++i)
            r.Sample(g.host);
        assert(g.text["hub.bar"] != before && r.hub_progress.Tokens() == 1);
        // an unreadable record keeps the last good state
        const auto saved = g.bytes;
        g.Put<std::uint64_t>(Guest::InfoOf(3) + 0x160, 0xDEAD0000);
        for (int i = 0; i < 60; ++i)
            r.Sample(g.host);
        assert(g.ints["hub.on"] == 1 && r.hub_progress.Tokens() == 1);
        g.bytes = saved;
        // on the way to a race the pages stay; the title screen ends them and forgets the save
        g.SetLevel("octane/t111_crash_cove/t111_crash_cove");
        r.Sample(g.host);
        assert(g.ints["hub.on"] == 1 && g.ints["hub.m0"] == 0);
        g.SetLevel("octane/octane_startscreen/octane_startscreen");
        g.Put<std::int32_t>(Guest::Client + 0x144, 0);
        r.Sample(g.host);
        assert(g.ints["hub.on"] == 0 && g.ints["ctr.wait"] == 1 && !r.hub_known);
        // another save, loaded into the hub, is read at once
        g.Put<std::int32_t>(Guest::Client + 0x144, 1);
        g.Put<std::int32_t>(Guest::Slot + 0x0C, 1);
        g.Put<std::int32_t>(Guest::Slot + 0x10, 0);
        g.SetLevel("octane/h100_hub/h100_hub");
        r.Sample(g.host);
        assert(g.ints["hub.on"] == 1 && r.hub_progress.trophies == 1);
        // counts out of range are refused
        g.Put<std::int32_t>(Guest::Slot + 0x0C, 400);
        for (int i = 0; i < 60; ++i)
            r.Sample(g.host);
        assert(r.hub_progress.trophies == 1);
    }

    /// The switches for the hub's own minimap and counters on the top screen.
    static void HubHud(std::uint64_t delta) {
        Guest g{delta};
        constexpr std::uint64_t Base = 0xA000000, Options = 0xB000000, Screen = 0xB001000;
        const std::uint64_t Wanted = Guest::Main + 0x4D4E5A0 + delta;
        for (std::uint64_t at = 0; at < 0x10000; ++at)
            g.bytes[Base + at] = 0;
        for (std::uint64_t at = 0; at < 0x40; ++at)
            g.bytes[Options + at] = 0;
        std::uint64_t next = Base;
        const auto make = [&](std::uint64_t size) { return std::exchange(next, next + size); };
        const auto list = [&](std::initializer_list<std::uint64_t> items) {
            const std::uint64_t at = make(0x28), data = make(8 * items.size() + 8);
            g.Put<std::uint32_t>(at + 0x0C, static_cast<std::uint32_t>(items.size()));
            g.Put<std::uint64_t>(at + 0x20, data);
            std::uint64_t i = 0;
            for (const auto item : items)
                g.Put<std::uint64_t>(data + 8 * i++, item);
            return at;
        };
        const auto placeable = [&](float x, std::uint64_t kids = 0, std::uint64_t behaviours = 0) {
            const std::uint64_t at = make(0x110);
            g.Put<std::uint64_t>(at, Guest::Main + 0x47EFF68 + delta);
            g.Put<float>(at + 0x60, x);
            g.Put<std::uint64_t>(at + 0x48, kids), g.Put<std::uint64_t>(at + 0xE8, behaviours);
            return at;
        };
        const auto project = [&](std::uint64_t top) {
            const std::uint64_t at = make(0x20), comp = make(0x28), handle = make(0x30), root = placeable(0);
            g.Put<std::uint64_t>(at + 0x10, root), g.Put<std::uint64_t>(root + 0x38, handle);
            g.Put<std::uint64_t>(handle + 0x28, comp), g.Put<std::uint64_t>(comp + 0x20, top);
            return at;
        };
        const std::uint64_t behaviour = make(0x60);
        g.Put<std::uint64_t>(behaviour, Guest::Main + 0x49089B8 + delta);
        const std::uint64_t map = placeable(1757, 0, list({behaviour}));
        const std::uint64_t totals = placeable(961, list({placeable(-769), placeable(-1), placeable(751)}));
        const std::uint64_t title = placeable(960), boost = placeable(1703, list({placeable(1), placeable(2), placeable(3)}));
        const std::uint64_t map_ui = project(placeable(0, list({map})));
        const std::uint64_t hud_ui = project(placeable(0, list({totals, title, boost})));
        const std::uint64_t manager = make(0x60), context = make(0x60), empty = make(0x60);
        g.Put<std::uint64_t>(manager + 0x30, empty), g.Put<std::uint64_t>(manager + 0x40, context);
        const std::uint64_t open = list({0, hud_ui, map_ui});
        g.Put<std::uint64_t>(context + 0x58, open);
        g.Put<std::uint64_t>(Guest::Main + 0x4D517A8 + delta, manager);
        g.Put<std::int32_t>(Wanted, 1);
        g.Put<std::uint64_t>(Guest::Manager + 0xDB0, Options - 0x1000);
        g.Put<std::uint64_t>(Options - 0x1000 + 0x78, Options);
        g.Put<std::uint8_t>(Options + 0x21, 1);
        g.Put<std::uint64_t>(Guest::Client + 0x88, Screen), g.Put<std::int32_t>(Screen + 0x0C, 0);
        g.host.write_memory = [](void* p, std::uint64_t at, const void* in, std::size_t size) -> EdenDsmodBool {
            for (std::size_t i = 0; i < size; ++i)
                static_cast<Guest*>(p)->bytes.at(at + i) = static_cast<const std::uint8_t*>(in)[i];
            return EDEN_DSMOD_TRUE;
        };
        const auto hidden = [&](std::uint64_t at) { return (g.bytes.at(at + 0x0D) & 0x04) != 0; };
        const auto set_hidden = [&](std::uint64_t at, bool on) { g.bytes[at + 0x0D] = on ? 0x04 : 0; };
        const auto option = [&] { return g.bytes.at(Options + 0x21); };
        CtrArt::Library art;
        {
            Reader r{art};
            r.Sample(g.host); // both hidden at once; nothing else, and the game's option is left alone
            assert(hidden(map) && hidden(totals) && !hidden(title) && !hidden(boost) && option() == 1);
            set_hidden(map, false), set_hidden(totals, false); // another area, a new trophy
            r.Sample(g.host);
            assert(hidden(map) && hidden(totals));
            r.SetHudHidden(HudMap, false); // each switch on its own, both ways
            r.Sample(g.host);
            assert(!hidden(map) && hidden(totals));
            r.SetHudHidden(HudTotals, false);
            r.Sample(g.host);
            assert(!hidden(map) && !hidden(totals));
            r.SetHudHidden(HudMap, true), r.SetHudHidden(HudTotals, true);
            r.Sample(g.host);
            assert(hidden(map) && hidden(totals));
            // back from a race the game builds its map hidden (the option was held off): SHOW shows it
            r.SetHudHidden(HudMap, false), r.SetHudHidden(HudTotals, false);
            r.Sample(g.host);
            set_hidden(map, true), g.Put<std::uint8_t>(Options + 0x21, 0);
            r.Sample(g.host);
            assert(!hidden(map));
            // what the game hides for a cutscene stays hidden
            g.Put<std::int32_t>(Wanted, 0), set_hidden(map, true), set_hidden(totals, true);
            r.Sample(g.host);
            assert(hidden(map) && hidden(totals));
            g.Put<std::int32_t>(Wanted, 1), g.Put<std::uint8_t>(Options + 0x21, 1);
            set_hidden(map, false), set_hidden(totals, false);
            r.SetHudHidden(HudMap, true), r.SetHudHidden(HudTotals, true);
            r.Sample(g.host);
            assert(hidden(map) && hidden(totals));
            // leaving for a race: the option is held off while it loads, and given back in the hub
            g.Put<std::int32_t>(Screen + 0x0C, 1), g.SetLevel("octane/t111_crash_cove/t111_crash_cove");
            r.Sample(g.host);
            assert(option() == 0);
            g.Put<std::int32_t>(Screen + 0x0C, 0), g.SetLevel("octane/h100_hub/h100_hub");
            r.Sample(g.host);
            assert(option() == 1 && hidden(map) && hidden(totals));
            // the UI closed (menus): nothing is written
            g.Put<std::uint32_t>(open + 0x0C, 0), set_hidden(map, false);
            r.Sample(g.host);
            assert(!hidden(map));
            g.Put<std::uint32_t>(open + 0x0C, 3);
            r.Sample(g.host);
            assert(hidden(map) && hidden(totals));
        }
        assert(!hidden(map) && !hidden(totals)); // the companion stops: both given back
    }

    /// No save data (yet): the waiting page, never a half-read map.
    static void Missing() {
        for (const std::uint64_t gone : {Guest::Manager + 0xDC0, Guest::System + 0x28, Guest::SessionOf(7) + 0x50}) {
            Guest g;
            for (int i = 0; i < 8; ++i)
                g.bytes.erase(gone + i);
            CtrArt::Library art;
            Reader r{art};
            for (int i = 0; i < 90; ++i)
                r.Sample(g.host);
            assert(g.ints["hub.on"] == 0 && g.ints["ctr.wait"] == 1);
        }
    }
};
} // namespace CtrReader

int main() {
    Totals();
    Rules();
    Maps();
    CtrReader::ReaderTestAccess::Live(0);
    CtrReader::ReaderTestAccess::Live(0x40000000);
    CtrReader::ReaderTestAccess::HubHud(0);
    CtrReader::ReaderTestAccess::HubHud(0x40000000);
    CtrReader::ReaderTestAccess::Missing();
}
