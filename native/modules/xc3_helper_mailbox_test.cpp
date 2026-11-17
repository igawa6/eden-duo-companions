// SPDX-FileCopyrightText: Copyright 2026 Eden DSMod fork
// SPDX-License-Identifier: GPL-3.0-or-later

#include "xc3_helper_mailbox.h"

#include <cassert>
#include <cstdio>
#include <cstring>
#include <vector>

namespace {

using namespace xc3::helper;

struct Fake {
    std::vector<unsigned char> mem = std::vector<unsigned char>(MailboxSize);
    std::vector<std::uint32_t> store_order;
    template <class T> T Get(std::uint32_t o) const {
        T v;
        std::memcpy(&v, &mem[o], sizeof v);
        return v;
    }
    template <class T> void Put(std::uint32_t o, T v) { std::memcpy(&mem[o], &v, sizeof v); }

    /// One guest tick, as xc3_guest_helper.S does it.
    void Tick() {
        Put<std::uint32_t>(OffsetHeartbeat, Get<std::uint32_t>(OffsetHeartbeat) + 1);
        if (Get<std::uint32_t>(OffsetMagic) != MagicValue)
            return;
        const auto seq = Get<std::uint32_t>(OffsetReqSeq);
        if (seq == Get<std::uint32_t>(OffsetResultSeq))
            return;
        Result code = Result::Ok;
        std::uint64_t value = 0;
        const auto epoch = Get<std::uint32_t>(EpochOffset);
        if (!epoch || Get<std::uint32_t>(OffsetReqEpoch) != epoch)
            code = Result::StaleEpoch;
        else if (Get<std::uint32_t>(OffsetReqOp) == std::uint32_t(Op::Ping))
            value = Get<std::uint32_t>(OffsetHeartbeat);
        else
            code = Result::BadOp;
        Put(OffsetResultValue, value);
        Put(OffsetResultCode, std::uint32_t(code));
        Put(OffsetResultSeq, seq);
    }
};

auto MakeFor(Fake& f) {
    return Client(
        [&f](std::uint32_t o, std::uint32_t* v) { return (*v = f.Get<std::uint32_t>(o)), true; },
        [&f](std::uint32_t o, std::uint64_t* v) { return (*v = f.Get<std::uint64_t>(o)), true; },
        [&f](std::uint32_t o, std::uint32_t v) { return f.store_order.push_back(o), f.Put(o, v), true; },
        [&f](std::uint32_t o, std::uint64_t v) { return f.store_order.push_back(o), f.Put(o, v), true; });
}

} // namespace

int main() {
    Fake f;
    auto c = MakeFor(f);

    // Unarmed: the guest only beats.
    f.Tick();
    assert(f.Get<std::uint32_t>(OffsetHeartbeat) == 1);
    assert(c.Initialize());
    assert(f.Get<std::uint32_t>(OffsetMagic) == MagicValue && c.Epoch() == 1);
    assert(f.store_order.back() == OffsetMagic);

    // Ping round trip; req_seq is the last store.
    f.store_order.clear();
    assert(c.TryStage({Op::Ping, {}}));
    assert(f.store_order.back() == OffsetReqSeq);
    assert(c.Busy() && !c.TryStage({Op::Ping, {}}));
    assert(!c.Poll().answered);
    f.Tick();
    auto out = c.Poll();
    assert(out.answered && out.code == Result::Ok && out.value == 2 && !c.Busy());

    // A bumped epoch between staging and the guest's tick is refused.
    assert(c.TryStage({Op::Ping, {}}));
    f.Put<std::uint32_t>(EpochOffset, 7);
    f.Tick();
    out = c.Poll();
    assert(out.answered && out.code == Result::StaleEpoch);

    // Arguments land in order; an unknown op is refused.
    assert(c.TryStage({Op(99), {1, 2, 3, 4, 5, 6}}));
    for (std::uint32_t i = 0; i < Args; ++i)
        assert(f.Get<std::uint64_t>(OffsetReqArgs + i * 8) == i + 1);
    f.Tick();
    out = c.Poll();
    assert(out.answered && out.code == Result::BadOp);

    // Cancelling bumps the epoch, so the guest refuses the request when it next ticks.
    assert(c.TryStage({Op::Ping, {}}));
    assert(c.Cancel() && c.Epoch() == 8);
    f.Tick();
    out = c.Poll();
    assert(out.answered && out.code == Result::StaleEpoch);

    // Abandoning frees the client for the next request.
    assert(c.TryStage({Op::Ping, {}}));
    c.Abandon();
    assert(!c.Busy() && c.TryStage({Op::Ping, {}}));

    assert(c.SetContext(3, 0x1234) && f.Get<std::uint64_t>(OffsetContext + 24) == 0x1234);
    assert(!c.SetContext(ContextSlots, 1));
    std::puts("xc3 helper mailbox: ok");
}
