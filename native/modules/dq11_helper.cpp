// See dq11_helper.h.
#include "dq11_helper.h"

namespace dq11 {
namespace {
// Offsets in the mailbox: the .equ table of dq11_guest_helper.S
constexpr u32 kMagicAt = 0x000, kNumberAt = 0x008, kOpAt = 0x00C, kRequestEpochAt = 0x010, kFlagAt = 0x018, kAnsweredAt = 0x060, kCodeAt = 0x064,
              kWhyAt = 0x068, kEpochAt = 0xFFC;
constexpr u32 kOk = 0, kRefused = 5;
constexpr u64 kEvery = 500, kPatience = 1500, kLeavingFor = 15000; // ms
} // namespace

const char* TravelSays(TravelWhy why) {
    switch (why) {
    case TravelWhy::kReady: return "Ready to travel";
    case TravelWhy::kBattle: return "Not during a battle";
    case TravelWhy::kMenu: return "Close the game's menu first";
    case TravelWhy::kForbidden: return "Zoom cannot be used here";
    case TravelWhy::kNotLearned: return "You have not learned Zoom yet";
    case TravelWhy::kNotFound: return "You have not been there yet";
    case TravelWhy::kClosed: return "You cannot go there for now";
    case TravelWhy::kAsking: return "";
    case TravelWhy::kLeaving: return "On the way";
    case TravelWhy::kNoHelper: return "Restart the game with frame generation off";
    default: return "Not possible right now";
    }
}

bool FastTravel::Bind(Mailbox box) {
    *this = FastTravel{};
    box_ = std::move(box);
    u32 epoch = 0;
    if (!box_.load || !box_.store || !box_.store_wide || !box_.load(kEpochAt, &epoch) || !box_.load(kAnsweredAt, &number_)) return false;
    if (!epoch && !box_.store(kEpochAt, 1)) return false;
    return bound_ = box_.store(kMagicAt, kMailboxMagic);
}

void FastTravel::Open(u64 flag) {
    if (open_ && flag == flag_) return;
    Abandon();
    open_ = true, go_ = false, flag_ = flag, at_ = 0;
    why_ = !bound_ ? TravelWhy::kNoHelper : flag ? TravelWhy::kAsking : TravelWhy::kNotFound;
}

void FastTravel::Close() {
    Abandon();
    open_ = go_ = false;
}

bool FastTravel::Go() {
    if (!open_ || go_ || why_ != TravelWhy::kReady) return false;
    return go_ = true;
}

bool FastTravel::Ask(Op op, u64 now) {
    u32 epoch = 0;
    at_ = now;
    if (!box_.load(kEpochAt, &epoch) || !epoch || !box_.store(kOpAt, op) || !box_.store(kRequestEpochAt, epoch) || !box_.store_wide(kFlagAt, flag_) ||
        !box_.store(kNumberAt, number_ + 1))
        return false;
    ++number_;
    asked_ = op;
    return true;
}

void FastTravel::Abandon() {
    if (asked_ == kNone) return;
    asked_ = kNone;
    u32 epoch = 0;
    if (box_.load(kEpochAt, &epoch)) box_.store(kEpochAt, epoch + 1 ? epoch + 1 : 1);
}

void FastTravel::Step(u64 now) {
    if (!bound_ || !open_ || !flag_) return;
    if (asked_ != kNone) {
        u32 answered = 0, code = 0, why = 0;
        if (box_.load(kAnsweredAt, &answered) && answered == number_ && box_.load(kCodeAt, &code) && box_.load(kWhyAt, &why)) {
            const bool travel = asked_ == kTravel;
            asked_ = kNone;
            why_ = code == kOk ? (travel ? TravelWhy::kLeaving : TravelWhy::kReady)
                   : code == kRefused && why > u32(TravelWhy::kReady) && why <= u32(TravelWhy::kClosed) ? TravelWhy(why) : TravelWhy::kNoAnswer;
            if (travel || why_ != TravelWhy::kReady) go_ = false;
        } else if (now - at_ > kPatience) {
            Abandon();
            why_ = TravelWhy::kNoAnswer, go_ = false;
        } else {
            return;
        }
    }
    if (why_ == TravelWhy::kLeaving && now - at_ < kLeavingFor) return;
    if ((go_ || at_ == 0 || now - at_ >= kEvery) && !Ask(go_ ? kTravel : kCheck, now)) why_ = TravelWhy::kNoAnswer, go_ = false;
}

} // namespace dq11
