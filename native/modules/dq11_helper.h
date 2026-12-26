// DRAGON QUEST XI S: what is done by touch (fast travel, items, gear, the skill screen), asked of the helper inside the game (native/helper/dq11_guest_helper.S)
// through its mailbox.
//
// The mailbox is there only when the package's load plan matched the game and its helper was installed. A request's fields are
// written first and its number last; the helper answers on the game's own thread, at the field controller's next tick, the
// number last again. While the game is paused or loading there is no such tick: a request not answered in time is given up for
// good (a new epoch: the helper refuses it should it read it later), so nothing happens long after a tap.
#pragma once

#include <array>
#include <functional>
#include <optional>
#include <span>
#include <utility>
#include <vector>

#include "dq11_world.h"

namespace dq11 {

inline constexpr u32 kMailboxSize = 8192, kMailboxMagic = 0x31315144; // 'DQ11'
struct Mailbox {
    std::function<bool(u32 offset, u32* value)> load;
    std::function<bool(u32 offset, u32 value)> store;
};

/// The talk with the helper: one request at a time, whoever asks.
class Helper {
public:
    struct Answer {
        u32 code = 0, why = 0, who = 0, reach = 0;
        std::array<std::int32_t, 11> values{}; ///< with a yes
    };
    enum class State { kWaiting, kAnswered, kLost };
    static constexpr u32 kFailed = 0; ///< no number: nothing was sent

    bool Bind(Mailbox box);
    bool Bound() const { return bound_; }
    bool Busy() const { return waiting_ != 0; }
    /// Sends a request: the number to poll for, or kFailed.
    u32 Ask(u32 op, std::span<const std::pair<u32, u32>> fields, u64 now_ms);
    /// kLost: given up, now or before.
    State Poll(u32 number, u64 now_ms, Answer* answer);
    /// Gives a request up; nothing if it is not the one in flight.
    void Abandon(u32 number);

private:
    Mailbox box_;
    bool bound_ = false;
    u32 last_ = 0, waiting_ = 0;
    u64 at_ = 0;
};

/// Why the hero cannot travel; up to kClosed the helper's own numbers.
enum class TravelWhy : u32 { kReady, kNotLoaded, kBattle, kMenu, kBusy, kForbidden, kNotLearned, kNotFound, kClosed, kAsking, kLeaving, kNoAnswer, kNoHelper };
/// The line for the player.
const char* TravelSays(TravelWhy why);

class FastTravel {
public:
    explicit FastTravel(Helper& helper) : helper_(helper) {}
    /// A place was chosen (the FName of its open flag): it is asked about twice a second until closed.
    void Open(u64 flag);
    void Close();
    /// Travel there; only while the last answer was yes. The game decides once more.
    bool Go();
    void Step(u64 now_ms);
    TravelWhy Why() const { return why_; }

private:
    Helper& helper_;
    bool open_ = false, go_ = false, travel_ = false; ///< travel_: the request in flight is the travel itself
    u32 asked_ = 0;                                   ///< that request's number
    u64 flag_ = 0, at_ = 0;
    TravelWhy why_ = TravelWhy::kAsking;
};

/// Why an item cannot be used; up to kNotHere the helper's own numbers.
enum class ItemWhy : u32 { kReady, kNotLoaded, kBattle, kMenu, kBusy, kGone = 9, kNotByTouch, kNoNeed, kNoEffect, kNotHere, kAsking, kUsed, kNoAnswer, kNoHelper };
const char* ItemSays(ItemWhy why);

/// Where an item is: which bag (0 to 7 a companion's own, 8 the common one), its place there and how many there are.
struct ItemPlace {
    u64 name = 0; ///< its FName
    u32 bag = 0, index = 0, count = 0;
    bool operator==(const ItemPlace&) const = default;
};

class ItemUse {
public:
    explicit ItemUse(Helper& helper) : helper_(helper) {}
    /// An item was chosen: it is asked about once a second until closed. The same one with another count or place goes on as it was.
    void Open(const ItemPlace& item);
    void Close();
    /// Use one on `who` (0 to 7); only while the last answer allows it. The game decides once more.
    bool Use(int who);
    void Step(u64 now_ms);
    ItemWhy Why() const { return why_; }
    /// A bit for each companion it may be used on, by the last yes: kept for the moment after a use.
    u32 Who() const { return why_ == ItemWhy::kReady || why_ == ItemWhy::kUsed ? who_ : 0; }
    bool Everyone() const { return reach_ != 1; }
    /// A use was tapped, and its answer is not read yet: the bags may show it already.
    bool Using() const { return open_ && target_ >= 0; }
    /// Counts the items used.
    int Used() const { return used_; }

private:
    Helper& helper_;
    bool open_ = false, using_ = false; ///< using_: the request in flight is the use itself
    u32 asked_ = 0, who_ = 0, reach_ = 1;
    int target_ = -1, used_ = 0;
    ItemPlace item_;
    u64 at_ = 0;
    ItemWhy why_ = ItemWhy::kAsking;
};

/// The helper's ops for a Chore: what asks, and what does it. The fields of a request for gear are those of GearFields.
inline constexpr u32 kGearCheck = 5, kGearOn = 6, kGearOff = 7, kSkillsCheck = 8, kSkillsOpen = 9;
using Fields = std::vector<std::pair<u32, u32>>;
/// A piece at its place in a bag for `slot` (1 to 6) of the companion `who`; bag -1: none there, `name` is the piece worn now (0: none).
Fields GearFields(int who, int slot, u64 name, int bag, int index);

/// Why it cannot be done; up to kNoPoints the helper's own numbers.
enum class ChoreWhy : u32 {
    kReady, kNotLoaded, kBattle, kMenu, kBusy, kGone = 9, kNoEffect = 12, kAway = 14, kCannotWear, kBagFull, kNoArmour, kNoPoints, kAsking, kDone, kNoAnswer, kNoHelper
};
const char* ChoreSays(ChoreWhy why);

/// Something the player may have done with one tap: whether the game allows it is asked about once a second while it is open.
class Chore {
public:
    Chore(Helper& helper, u32 check) : helper_(helper), check_(check) {}
    /// `act`: the op that does it. The same again goes on as it was; while it is being done, so does anything else.
    void Open(const Fields& fields, u32 act);
    void Close();
    /// Do it; only while the last answer was yes. The game decides once more.
    bool Go();
    void Step(u64 now_ms);
    /// It was tapped, and its answer is not read yet.
    bool Going() const { return go_ || doing_; }
    ChoreWhy Why() const { return why_; }
    /// The last yes, of the check; nothing after a no.
    const std::optional<Helper::Answer>& Yes() const { return yes_; }
    int Done() const { return done_; }

private:
    Helper& helper_;
    u32 check_, act_ = 0, asked_ = 0;
    bool open_ = false, go_ = false, doing_ = false; ///< doing_: the request in flight is the thing itself
    int done_ = 0;
    Fields fields_;
    std::optional<Helper::Answer> yes_;
    u64 at_ = 0;
    ChoreWhy why_ = ChoreWhy::kAsking;
};

} // namespace dq11
