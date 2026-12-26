// Host test for dq11_helper: the talk with the helper inside the game, played here by a made-up one.
#include "dq11_helper.h"

#include <cassert>
#include <cstdio>
#include <cstring>
#include <map>
#include <string>
#include <vector>

using namespace dq11;

namespace {
struct Game {
    std::map<u32, u32> words;
    bool broken = false;
    int checks = 0, travels = 0, item_checks = 0, stale = 0;
    std::vector<u32> uses; ///< whom an item was used on
    std::vector<u32> chores; ///< the ops asked for a Chore
    u32 code = 0, why = 0, who = 0b1001, reach = 1;
    u64 flag() { return static_cast<u64>(words[0x1C]) << 32 | words[0x18]; }
    Mailbox Box() {
        return {[this](u32 at, u32* v) { *v = words[at]; return !broken; }, [this](u32 at, u32 v) { words[at] = v; return !broken; }};
    }
    /// One tick of the game, as the helper sees it.
    void Tick() {
        if (words[0] != kMailboxMagic || words[8] == words[0x60]) return;
        if (words[0x10] != words[0xFFC]) {
            ++stale, words[0x64] = 3, words[0x68] = 0;
        } else {
            words[0x64] = code, words[0x68] = why, words[0x6C] = code ? 0 : who, words[0x70] = reach;
            for (u32 i = 0; i < 11; ++i) words[0x80 + 4 * i] = 100 + i;
            words[0x84] = u32(-3);
            if (words[0xC] >= 5) chores.push_back(words[0xC]);
            else if (words[0xC] == 4) uses.push_back(words[0x34]);
            else ++(words[0xC] == 2 ? travels : words[0xC] == 3 ? item_checks : checks);
        }
        words[0x60] = words[8];
    }
};

void Talk() {
    Game g;
    Helper h;
    FastTravel t{h};
    t.Open(5), t.Step(1);
    assert(!h.Bound() && t.Why() == TravelWhy::kNoHelper && !t.Go());
    t.Close();
    assert(!Helper{}.Bind({}));
    g.words[0x60] = 41; // answers of an earlier session
    assert(h.Bind(g.Box()) && h.Bound() && g.words[0xFFC] == 1);
    t.Step(1), g.Tick();
    assert(g.checks == 0); // nothing chosen: nothing asked
    t.Open(0x700000005), t.Step(1000);
    assert(t.Why() == TravelWhy::kAsking && !t.Go() && g.words[8] == 42 && g.flag() == 0x700000005);
    g.Tick(), t.Step(1010);
    assert(g.checks == 1 && g.travels == 0 && t.Why() == TravelWhy::kReady);
    t.Step(1200), g.Tick();
    assert(g.checks == 1); // twice a second
    t.Step(1500), g.Tick(), t.Step(1510);
    assert(g.checks == 2);
    assert(t.Go() && !t.Go());
    t.Step(1520), g.Tick(), t.Step(1530);
    assert(g.travels == 1 && t.Why() == TravelWhy::kLeaving && !t.Go());
    for (u64 at = 1540; at < 9000; at += 100) t.Step(at), g.Tick();
    assert(g.travels == 1 && g.checks == 2); // once, and no more questions on the way
}

void Refusals() {
    for (u32 why = 1; why <= u32(TravelWhy::kClosed); ++why) {
        Game g;
        Helper h;
        FastTravel t{h};
        assert(h.Bind(g.Box()));
        t.Open(5), t.Step(1000), g.Tick(), t.Step(1010);
        assert(t.Go()); // yes when asked, no by the time of the tap
        g.code = 5, g.why = why;
        t.Step(1020), g.Tick(), t.Step(1030);
        assert(t.Why() == TravelWhy(why) && !t.Go() && std::strlen(TravelSays(t.Why())) > 0);
        g.code = g.why = 0;
        for (u64 at = 1040; at < 3000; at += 50) t.Step(at), g.Tick();
        assert(t.Why() == TravelWhy::kReady && g.travels == 1); // (the refused one: a tap counts once)
    }
    Game g;
    Helper h;
    FastTravel t{h};
    assert(h.Bind(g.Box()));
    g.code = 5, g.why = 77;
    t.Open(5), t.Step(1000), g.Tick(), t.Step(1010);
    assert(t.Why() == TravelWhy::kNoAnswer);
}

void Silence() {
    Game g;
    Helper talk;
    FastTravel t{talk};
    assert(talk.Bind(g.Box()));
    t.Open(5), t.Step(1000), g.Tick(), t.Step(1010);
    assert(t.Go());
    for (u64 at = 1020; at < 2700; at += 20) t.Step(at); // the game is paused
    assert(t.Why() == TravelWhy::kNoAnswer && !t.Go());
    g.Tick();
    assert(g.travels == 0); // it goes on much later: the old tap does nothing
    // a place closed or changed while its travel is in flight
    for (const bool other : {false, true}) {
        Game h;
        Helper other_talk;
        FastTravel s{other_talk};
        assert(other_talk.Bind(h.Box()));
        s.Open(5), s.Step(1000), h.Tick(), s.Step(1010);
        assert(s.Go());
        s.Step(1020);
        other ? s.Open(6) : s.Close();
        h.Tick();
        assert(h.travels == 0 && h.stale == 1);
        s.Step(1030), h.Tick(), s.Step(1040);
        assert(h.checks == (other ? 2 : 1) && s.Why() == TravelWhy::kReady);
    }
    g.broken = true;
    t.Step(9000);
    assert(t.Why() == TravelWhy::kNoAnswer && !t.Go());
    Game none;
    none.broken = true;
    assert(!talk.Bind(none.Box()) && !talk.Bound());
    Game fresh;
    assert(talk.Bind(fresh.Box()));
    t.Open(0), t.Step(1000), fresh.Tick();
    assert(t.Why() == TravelWhy::kNotFound && fresh.checks == 0);
}

constexpr ItemPlace Herbs{0x300000007, 8, 2, 33};

void Items() {
    Game g;
    Helper h;
    ItemUse u{h};
    u.Open(Herbs), u.Step(1);
    assert(u.Why() == ItemWhy::kNoHelper && !u.Use(0));
    u.Close();
    assert(h.Bind(g.Box()));
    u.Step(5), g.Tick();
    assert(g.item_checks == 0);
    u.Open(Herbs), u.Step(1000);
    assert(u.Why() == ItemWhy::kAsking && !u.Use(0) && g.words[0x20] == 7 && g.words[0x24] == 3 && g.words[0x28] == 8 && g.words[0x2C] == 2 && g.words[0x30] == 33);
    g.Tick(), u.Step(1010);
    assert(u.Why() == ItemWhy::kReady && u.Who() == 0b1001 && !u.Everyone());
    for (const int nobody : {-1, 1, 7, 8}) assert(!u.Use(nobody));
    for (u64 at = 1020; at < 1990; at += 10) u.Step(at), g.Tick();
    assert(g.item_checks == 1); // once a second
    assert(!u.Using() && u.Use(3) && u.Using() && !u.Use(0) && !u.Use(3));
    u.Step(1995), g.Tick();
    u.Open({Herbs.name, 8, 2, 32}); // the bag is read before the answer: the use still counts
    u.Step(2000);
    assert(!u.Using() && g.uses == std::vector<u32>{3} && u.Used() == 1 && u.Why() == ItemWhy::kUsed && u.Who() == 0b1001 && !u.Use(3)); // (one at a time)
    u.Open({Herbs.name, 8, 2, 32});
    for (u64 at = 2010; at < 3190; at += 10) u.Step(at), g.Tick();
    assert(g.item_checks == 1 && u.Why() == ItemWhy::kUsed);
    u.Step(3210), g.Tick(), u.Step(3220);
    assert(g.item_checks == 2 && g.words[0x30] == 32 && u.Why() == ItemWhy::kReady && g.uses.size() == 1);
    // the count changes otherwise: asked again at once, and what is shown stays
    u.Open({Herbs.name, 8, 1, 30});
    assert(u.Who() == 0b1001);
    u.Step(3230), g.Tick(), u.Step(3240);
    assert(g.item_checks == 3 && g.words[0x2C] == 1 && u.Why() == ItemWhy::kReady);
    // another one is chosen after the tap: nothing is used
    assert(u.Use(0));
    u.Open({9, 8, 5, 1});
    assert(u.Who() == 0 && !u.Use(0));
    u.Step(3250), g.Tick(), u.Step(3260);
    assert(g.uses.size() == 1 && g.item_checks == 4);
    assert(u.Use(0));
    u.Step(3270), u.Open(Herbs), g.Tick(); // and while the use is on its way
    assert(g.uses.size() == 1 && g.stale == 1);
    u.Step(3280), g.Tick(), u.Step(3290);
    // no by the time of the tap: said, once
    assert(u.Use(0));
    g.code = 5, g.why = u32(ItemWhy::kNoEffect);
    u.Step(3300), g.Tick(), u.Step(3310);
    assert(u.Why() == ItemWhy::kNoEffect && u.Used() == 1 && u.Who() == 0 && g.uses.size() == 2);
    for (u64 at = 3320; at < 6000; at += 20) u.Step(at), g.Tick();
    assert(g.uses.size() == 2);
    // each reason, and one that is none
    for (u32 why = 1; why < 20; ++why) {
        g.why = why;
        for (u64 at = 0; at <= 1100; at += 100) u.Step(6000 + why * 2000 + at), g.Tick();
        const bool known = why <= 4 || (why >= 9 && why <= 13);
        assert(u.Why() == (known ? ItemWhy(why) : ItemWhy::kNoAnswer) && ItemSays(u.Why()));
    }
    // paused: given up, and the old tap does nothing later
    g.code = g.why = 0;
    u.Close(), u.Open(Herbs), u.Step(90000), g.Tick(), u.Step(90010);
    assert(u.Use(0));
    for (u64 at = 90020; at < 91600; at += 20) u.Step(at);
    assert(u.Why() == ItemWhy::kNoAnswer && !u.Use(0));
    g.Tick();
    assert(g.uses.size() == 2);
}

void Chores() {
    Game g;
    Helper h;
    Chore c{h, kGearCheck};
    const auto sword = GearFields(3, 2, 0x700000005, 9, 4), none = GearFields(3, 2, 0x5, -1, 0);
    c.Open(sword, kGearOn), c.Step(1);
    assert(c.Why() == ChoreWhy::kNoHelper && !c.Go() && !c.Yes());
    c.Close();
    assert(h.Bind(g.Box()));
    c.Step(1), g.Tick();
    assert(g.chores.empty());
    c.Open(sword, kGearOn), c.Step(1000);
    assert(c.Why() == ChoreWhy::kAsking && !c.Go());
    assert(g.words[0x20] == 5 && g.words[0x24] == 7 && g.words[0x28] == 9 && g.words[0x2C] == 4 && g.words[0x34] == 3 && g.words[0x38] == 2);
    g.Tick(), c.Step(1010);
    assert(c.Why() == ChoreWhy::kReady && c.Yes() && c.Yes()->who == 0b1001 && c.Yes()->values[0] == 100 && c.Yes()->values[1] == -3 && c.Yes()->values[10] == 110);
    c.Open(sword, kGearOn), c.Step(1500), g.Tick();
    assert(g.chores == std::vector<u32>{5});
    c.Step(2000), g.Tick(), c.Step(2010);
    assert(g.chores.size() == 2 && c.Why() == ChoreWhy::kReady);
    // done once, whatever is tapped or chosen meanwhile
    assert(c.Go() && !c.Go() && c.Going());
    c.Open(none, kGearOff), c.Step(2020);
    c.Open(none, kGearOff);
    assert(!c.Go());
    g.Tick();
    c.Open(none, kGearOff), c.Step(2030);
    assert((g.chores == std::vector<u32>{5, 5, 6}) && c.Why() == ChoreWhy::kDone && c.Done() == 1 && !c.Go() && !c.Going());
    c.Open(none, kGearOff);
    assert(c.Why() == ChoreWhy::kAsking && !c.Yes());
    c.Step(2040), g.Tick(), c.Step(2050);
    assert(g.chores.size() == 4 && g.words[0x28] == 0xFFFFFFFF && c.Go());
    c.Step(2060), g.Tick(), c.Step(2070);
    assert(g.chores.back() == 7 && c.Done() == 2);
    for (u64 at = 2080; at < 3200; at += 20) c.Step(at), g.Tick();
    assert(g.chores.size() == 5); // left alone for a moment
    c.Step(3300), g.Tick(), c.Step(3310);
    assert(c.Why() == ChoreWhy::kReady && g.chores.size() == 6);
    // no by the time of the tap
    assert(c.Go());
    g.code = 5, g.why = u32(ChoreWhy::kBagFull);
    c.Step(3320), g.Tick(), c.Step(3330);
    assert(c.Why() == ChoreWhy::kBagFull && !c.Yes() && c.Done() == 2 && !c.Go());
    for (u32 why = 1; why < 25; ++why) {
        g.why = why;
        for (u64 at = 0; at <= 1100; at += 100) c.Step(6000 + why * 2000 + at), g.Tick();
        const bool known = why <= 4 || why == 9 || why == 12 || (why >= 14 && why <= 18);
        assert(c.Why() == (known ? ChoreWhy(why) : ChoreWhy::kNoAnswer) && ChoreSays(c.Why()));
    }
    // the game stands still: given up, and nothing happens later
    g.code = g.why = 0;
    c.Close(), c.Open(sword, kGearOn), c.Step(90000), g.Tick(), c.Step(90010);
    const auto asked = g.chores.size();
    assert(c.Go());
    for (u64 at = 90020; at < 91600; at += 20) c.Step(at);
    assert(c.Why() == ChoreWhy::kNoAnswer && !c.Go());
    g.Tick();
    assert(g.chores.size() == asked);
}

/// Both at once: each waits its turn, and neither gives up or takes the other's.
void Together() {
    Game g;
    Helper h;
    FastTravel t{h};
    ItemUse u{h};
    assert(h.Bind(g.Box()));
    g.reach = 0;
    t.Open(5), u.Open(Herbs);
    t.Step(1000), u.Step(1000);
    assert(u.Why() == ItemWhy::kAsking);
    u.Close(); // not its request
    g.Tick(), t.Step(1010);
    assert(t.Why() == TravelWhy::kReady && g.stale == 0);
    u.Open(Herbs), u.Step(1010), g.Tick(), t.Step(1015), u.Step(1020);
    assert(u.Why() == ItemWhy::kReady && u.Everyone() && g.checks == 1 && g.item_checks == 1);
    // bound anew with a request in flight: it is lost, and the old mailbox is left alone
    u.Step(2100);
    Game later;
    assert(h.Bind(later.Box()));
    g.broken = true;
    u.Step(2110);
    assert(u.Why() == ItemWhy::kNoAnswer);
    u.Step(3110), later.Tick(), u.Step(3120);
    assert(later.item_checks == 1 && u.Why() == ItemWhy::kReady);
}
} // namespace

int main() {
    Items();
    Chores();
    Together();
    Talk();
    Refusals();
    Silence();
    std::puts("ok");
}
