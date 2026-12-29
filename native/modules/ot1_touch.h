// SPDX-License-Identifier: GPL-3.0-or-later
// OCTOPATH TRAVELER companion: what is done by touch, asked of the helper inside the game (native/helper/ot1_guest_helper.S).
//
// The helper runs a short list of the game's own script functions, one after another on the game's thread, and stops at the first
// answer that is not the wanted one. A list is made here, from the objects the reader found: first the questions the game's menu
// asks before it opens, then the calls that menu makes. The game's rules decide; nothing of its data is changed from here.
//
// The mailbox is there only when the package's patches matched the game and its helper was hooked in. A list is written first and
// its number last; the helper answers at the next frame, the number last again. A list that is not answered in time is given up for
// good (a new epoch: the helper refuses it should it read it later), so nothing happens long after a tap.
#pragma once

#include <cstdint>
#include <functional>
#include <string>
#include <vector>

#include "ot1_reader.h"

namespace ot1 {

// The helper's code and mailbox are in the game's own main (tools/octopath-traveler/build_helper_patch.py says where and why).
constexpr uint64_t kHookAt = 0x16B650C, kHelperAt = 0x143A22C, kMailboxAt = 0x48227C0;
constexpr uint32_t kHookWord = 0x14000000u | (uint32_t(int64_t(kHelperAt - kHookAt) / 4) & 0x3FFFFFFu);
constexpr uint32_t kMailboxSize = 0x800, kMailboxMagic = 0x3131544F;  // 'OT11'
struct Mailbox {
    std::function<bool(uint32_t offset, uint32_t* value)> load;
    std::function<bool(uint32_t offset, uint32_t value)> store;
};

// One call: an object, its function, the function's parameters and what its answer must be.
struct Step {
    Object object, function;
    std::vector<uint8_t> params;  // whole; with `keeps` only their start, what follows stays as the last list left it
    bool keeps = false;           // the function fills arrays: its parameters have a place of their own, so the game can use them again
    uint32_t whole = 0;           // with `keeps`: the size of all of them, which the game writes
    uint32_t look = 0, mask = 0, want = 0;  // where the answer is in the parameters; mask 0: there is none to look at
    bool unless = false;                    // the answer must not be `want`
    uint32_t from = 0, to = 0, words = 0;   // before the call: copy this much of the step's that keeps into these parameters
    const char* no = "";                    // what another answer means, for the player
};
using Steps = std::vector<Step>;

// The talk with the helper: one list at a time.
class Helper {
public:
    struct Answer {
        bool done = false;  // to the end
        size_t step = 0;    // else: where it ended,
        bool said_no = false;  // and whether by an answer
    };
    enum class State { kWaiting, kAnswered, kLost };
    bool Bind(Mailbox box);
    bool Bound() const { return bound_; }
    bool Alive();  // it has run since it was bound: it counts the game's frames
    bool Busy() const { return waiting_ != 0; }
    bool Send(const Steps& steps, uint64_t now_ms);
    State Poll(uint64_t now_ms, Answer& out);  // kLost: given up
    void Close();  // the module goes away: what still waits for the game is not done any more

private:
    Mailbox box_;
    bool bound_ = false, alive_ = false;
    uint32_t last_ = 0, waiting_ = 0, beat_ = 0;
    uint64_t at_ = 0;
};

// The mailbox in the running game; without functions while the helper is not hooked in.
Mailbox MailboxOf(const EdenDsmodHostApi* host);

// One item out of the bag for a traveler, the way the game's item menu does it.
struct ItemUse {
    std::string row;       // the item's row in ItemDB
    int item = 0;          // and its number: both must agree with the running game
    int character = 0;     // whom it is for; with `everyone` one who needs it
    bool everyone = false;
};
// False when the running game does not have everything the list needs.
bool BuildItemUse(Reader& reader, const ItemUse& use, Steps& out);

// One piece of equipment put on a traveler or taken off, the way the game's equipment menu does it. A piece that is worn stays in the
// bag; how many of it are free is for the caller to know.
struct GearChange {
    std::string row;    // the piece's row in ItemDB; "" takes off what is worn
    int item = 0;       // and its number
    int character = 0;
    int slot = 0;       // by kSlotNames, the game's order too
};
bool BuildGearChange(Reader& reader, const GearChange& change, Steps& out);

// One thing done in the game's own battle menu. The cursor goes there in one go; what it then does is the menu's.
struct BattleAct {
    enum Kind {
        kChoose,   // the entry `to` of the menu that is open
        kBoost,    // to the level `to`
        kWeapon,   // attack with the weapon `to`, by BattleState::weapons
        kAim,      // at the target `to`, by BattleState::targets
        kConfirm,  // the target, `to` as it is aimed: -1 for all
        kBack,
        kAnswer    // 0 yes, 1 no
    } kind = kChoose;
    int to = 0;
};
// `now` is the battle as it was just read.
bool BuildBattleAct(Reader& reader, const BattleState& now, const BattleAct& act, Steps& out);

} // namespace ot1
