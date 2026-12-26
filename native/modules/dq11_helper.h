// DRAGON QUEST XI S: fast travel, asked of the helper inside the game (native/helper/dq11_guest_helper.S) through its mailbox.
//
// The mailbox is there only when the package's load plan matched the game and its helper was installed. A request's fields are
// written first and its number last; the helper answers on the game's own thread, at the field controller's next tick, the
// number last again. While the game is paused or loading there is no such tick: a request not answered in time is given up for
// good (a new epoch: the helper refuses it should it read it later), so nothing happens long after a tap.
#pragma once

#include <functional>

#include "dq11_world.h"

namespace dq11 {

inline constexpr u32 kMailboxSize = 8192, kMailboxMagic = 0x31315144; // 'DQ11'
struct Mailbox {
    std::function<bool(u32 offset, u32* value)> load;
    std::function<bool(u32 offset, u32 value)> store;
    std::function<bool(u32 offset, u64 value)> store_wide;
};

/// Why the hero cannot travel; up to kClosed the helper's own numbers.
enum class TravelWhy : u32 { kReady, kNotLoaded, kBattle, kMenu, kBusy, kForbidden, kNotLearned, kNotFound, kClosed, kAsking, kLeaving, kNoAnswer, kNoHelper };
/// The line for the player.
const char* TravelSays(TravelWhy why);

class FastTravel {
public:
    bool Bind(Mailbox box);
    bool Bound() const { return bound_; }
    /// A place was chosen (the FName of its open flag): it is asked about twice a second until closed.
    void Open(u64 flag);
    void Close();
    /// Travel there; only while the last answer was yes. The game decides once more.
    bool Go();
    void Step(u64 now_ms);
    TravelWhy Why() const { return why_; }

private:
    enum Op : u32 { kNone, kCheck, kTravel };
    bool Ask(Op op, u64 now);
    void Abandon();
    Mailbox box_;
    bool bound_ = false, open_ = false, go_ = false;
    Op asked_ = kNone;          ///< the request in flight
    u32 number_ = 0;
    u64 flag_ = 0, at_ = 0;
    TravelWhy why_ = TravelWhy::kAsking;
};

} // namespace dq11
