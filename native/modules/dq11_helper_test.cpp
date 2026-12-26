// Host test for dq11_helper: the talk with the helper inside the game, played here by a made-up one.
#include "dq11_helper.h"

#include <cassert>
#include <cstdio>
#include <cstring>
#include <map>
#include <string>

using namespace dq11;

namespace {
struct Game {
    std::map<u32, u32> words;
    u64 flag = 0;
    bool broken = false;
    int checks = 0, travels = 0, stale = 0;
    u32 code = 0, why = 0;
    Mailbox Box() {
        return {[this](u32 at, u32* v) { *v = words[at]; return !broken; }, [this](u32 at, u32 v) { words[at] = v; return !broken; },
                [this](u32 at, u64 v) { assert(at == 0x18); flag = v; return !broken; }};
    }
    /// One tick of the game, as the helper sees it.
    void Tick() {
        if (words[0] != kMailboxMagic || words[8] == words[0x60]) return;
        if (words[0x10] != words[0xFFC]) {
            ++stale, words[0x64] = 3, words[0x68] = 0;
        } else {
            words[0x64] = code, words[0x68] = why;
            ++(words[0xC] == 2 ? travels : checks);
        }
        words[0x60] = words[8];
    }
};

void Talk() {
    Game g;
    FastTravel t;
    t.Open(5), t.Step(1);
    assert(!t.Bound() && t.Why() == TravelWhy::kNoHelper && !t.Go());
    assert(!FastTravel{}.Bind({}));
    g.words[0x60] = 41; // answers of an earlier session
    assert(t.Bind(g.Box()) && t.Bound() && g.words[0xFFC] == 1);
    t.Step(1), g.Tick();
    assert(g.checks == 0); // nothing chosen: nothing asked
    t.Open(0x700000005), t.Step(1000);
    assert(t.Why() == TravelWhy::kAsking && !t.Go() && g.words[8] == 42 && g.flag == 0x700000005);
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
        FastTravel t;
        assert(t.Bind(g.Box()));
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
    FastTravel t;
    assert(t.Bind(g.Box()));
    g.code = 5, g.why = 77;
    t.Open(5), t.Step(1000), g.Tick(), t.Step(1010);
    assert(t.Why() == TravelWhy::kNoAnswer);
}

void Silence() {
    Game g;
    FastTravel t;
    assert(t.Bind(g.Box()));
    t.Open(5), t.Step(1000), g.Tick(), t.Step(1010);
    assert(t.Go());
    for (u64 at = 1020; at < 2700; at += 20) t.Step(at); // the game is paused
    assert(t.Why() == TravelWhy::kNoAnswer && !t.Go());
    g.Tick();
    assert(g.travels == 0); // it goes on much later: the old tap does nothing
    // a place closed or changed while its travel is in flight
    for (const bool other : {false, true}) {
        Game h;
        FastTravel s;
        assert(s.Bind(h.Box()));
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
    assert(!t.Bind(none.Box()) && !t.Bound());
    Game fresh;
    assert(t.Bind(fresh.Box()));
    t.Open(0), t.Step(1000), fresh.Tick();
    assert(t.Why() == TravelWhy::kNotFound && fresh.checks == 0);
}
} // namespace

int main() {
    Talk();
    Refusals();
    Silence();
    std::puts("ok");
}
