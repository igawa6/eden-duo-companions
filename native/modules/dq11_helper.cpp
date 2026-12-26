// See dq11_helper.h.
#include "dq11_helper.h"

namespace dq11 {
namespace {
// Offsets in the mailbox: the .equ table of dq11_guest_helper.S
constexpr u32 kMagicAt = 0x000, kNumberAt = 0x008, kOpAt = 0x00C, kRequestEpochAt = 0x010, kFlagAt = 0x018, kItemAt = 0x020, kBagAt = 0x028, kIndexAt = 0x02C,
              kCountAt = 0x030, kTargetAt = 0x034, kSlotAt = 0x038, kAnsweredAt = 0x060, kCodeAt = 0x064, kWhyAt = 0x068, kWhoAt = 0x06C, kReachAt = 0x070, kValuesAt = 0x080, kEpochAt = 0xFFC;
constexpr u32 kCheck = 1, kTravel = 2, kItemCheck = 3, kItemUse = 4; // the helper's ops
constexpr u32 kOk = 0, kRefused = 5;
constexpr u64 kPatience = 1500, kEvery = 500, kLeavingFor = 15000, kItemEvery = 1000, kSettle = 1200; // ms

constexpr u32 Low(u64 v) { return static_cast<u32>(v); }
constexpr u32 High(u64 v) { return static_cast<u32>(v >> 32); }
} // namespace

bool Helper::Bind(Mailbox box) {
    *this = Helper{};
    box_ = std::move(box);
    u32 epoch = 0;
    if (!box_.load || !box_.store || !box_.load(kEpochAt, &epoch) || !box_.load(kAnsweredAt, &last_)) return false;
    if (!epoch && !box_.store(kEpochAt, 1)) return false;
    return bound_ = box_.store(kMagicAt, kMailboxMagic);
}

u32 Helper::Ask(u32 op, std::span<const std::pair<u32, u32>> fields, u64 now) {
    u32 epoch = 0;
    if (!bound_ || waiting_ || !box_.load(kEpochAt, &epoch) || !epoch || !box_.store(kOpAt, op) || !box_.store(kRequestEpochAt, epoch)) return kFailed;
    for (const auto& [at, value] : fields)
        if (!box_.store(at, value)) return kFailed;
    const u32 number = last_ + 1 ? last_ + 1 : 1;
    if (!box_.store(kNumberAt, number)) return kFailed;
    at_ = now;
    return last_ = waiting_ = number;
}

Helper::State Helper::Poll(u32 number, u64 now, Answer* out) {
    if (!number || number != waiting_) return State::kLost;
    u32 answered = 0;
    Answer a;
    if (box_.load(kAnsweredAt, &answered) && answered == number && box_.load(kCodeAt, &a.code) && box_.load(kWhyAt, &a.why) && box_.load(kWhoAt, &a.who) &&
        box_.load(kReachAt, &a.reach)) {
        for (std::size_t i = 0; a.code == kOk && i < a.values.size(); ++i) {
            u32 v = 0;
            box_.load(kValuesAt + 4 * static_cast<u32>(i), &v);
            a.values[i] = static_cast<std::int32_t>(v);
        }
        waiting_ = 0;
        *out = a;
        return State::kAnswered;
    }
    if (now - at_ <= kPatience) return State::kWaiting;
    Abandon(number);
    return State::kLost;
}

void Helper::Abandon(u32 number) {
    if (!number || number != waiting_) return;
    waiting_ = 0;
    u32 epoch = 0;
    if (box_.load(kEpochAt, &epoch)) box_.store(kEpochAt, epoch + 1 ? epoch + 1 : 1);
}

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

void FastTravel::Open(u64 flag) {
    if (open_ && flag == flag_) return;
    Close();
    open_ = true, flag_ = flag, at_ = 0;
    why_ = !helper_.Bound() ? TravelWhy::kNoHelper : flag ? TravelWhy::kAsking : TravelWhy::kNotFound;
}

void FastTravel::Close() {
    helper_.Abandon(asked_);
    asked_ = 0;
    open_ = go_ = false;
}

bool FastTravel::Go() {
    if (!open_ || go_ || why_ != TravelWhy::kReady) return false;
    return go_ = true;
}

void FastTravel::Step(u64 now) {
    if (!helper_.Bound() || !open_ || !flag_) return;
    if (asked_) {
        Helper::Answer a;
        const auto state = helper_.Poll(asked_, now, &a);
        if (state == Helper::State::kWaiting) return;
        asked_ = 0;
        why_ = state == Helper::State::kLost ? TravelWhy::kNoAnswer
               : a.code == kOk               ? (travel_ ? TravelWhy::kLeaving : TravelWhy::kReady)
               : a.code == kRefused && a.why > u32(TravelWhy::kReady) && a.why <= u32(TravelWhy::kClosed) ? TravelWhy(a.why)
                                                                                                           : TravelWhy::kNoAnswer;
        if (travel_ || why_ != TravelWhy::kReady) go_ = false;
    }
    if (why_ == TravelWhy::kLeaving && now - at_ < kLeavingFor) return;
    if (helper_.Busy() || !(go_ || at_ == 0 || now - at_ >= kEvery)) return;
    const std::pair<u32, u32> fields[]{{kFlagAt, Low(flag_)}, {kFlagAt + 4, High(flag_)}};
    at_ = now, travel_ = go_;
    asked_ = helper_.Ask(go_ ? kTravel : kCheck, fields, now);
    if (!asked_) why_ = TravelWhy::kNoAnswer, go_ = false;
}

const char* ItemSays(ItemWhy why) {
    switch (why) {
    case ItemWhy::kReady: return "Choose who to use it on";
    case ItemWhy::kBattle: return "Not during a battle";
    case ItemWhy::kMenu: return "Close the game's menu first";
    case ItemWhy::kNotByTouch: return "Use it from the game's own menu";
    case ItemWhy::kNoNeed: return "Nobody needs it right now";
    case ItemWhy::kNoEffect: return "It would have no effect";
    case ItemWhy::kNotHere: return "It cannot be used here";
    case ItemWhy::kGone:
    case ItemWhy::kAsking: return "";
    case ItemWhy::kUsed: return "Used";
    case ItemWhy::kNoHelper: return "Restart with frame generation off";
    default: return "Not possible right now";
    }
}

void ItemUse::Open(const ItemPlace& item) {
    if (open_ && item == item_) return;
    if (open_ && item.name == item_.name && item.bag == item_.bag) {
        if (using_ && asked_) return; // the bag may show the use before its answer is read
        helper_.Abandon(asked_);
        asked_ = 0, target_ = -1, item_ = item;
        if (why_ != ItemWhy::kUsed) at_ = 0;
        return;
    }
    Close();
    open_ = true, item_ = item, at_ = 0, who_ = 0, reach_ = 1;
    why_ = helper_.Bound() ? ItemWhy::kAsking : ItemWhy::kNoHelper;
}

void ItemUse::Close() {
    helper_.Abandon(asked_);
    asked_ = 0, target_ = -1;
    open_ = using_ = false;
}

bool ItemUse::Use(int who) {
    if (!open_ || target_ >= 0 || why_ != ItemWhy::kReady || who < 0 || who > 7 || !(Who() >> who & 1)) return false;
    target_ = who;
    return true;
}

void ItemUse::Step(u64 now) {
    if (!helper_.Bound() || !open_) return;
    if (asked_) {
        Helper::Answer a;
        const auto state = helper_.Poll(asked_, now, &a);
        if (state == Helper::State::kWaiting) return;
        asked_ = 0;
        const bool yes = state == Helper::State::kAnswered && a.code == kOk;
        why_ = yes ? (using_ ? ItemWhy::kUsed : ItemWhy::kReady)
               : state == Helper::State::kAnswered && a.code == kRefused && ((a.why >= 1 && a.why <= 4) || (a.why >= u32(ItemWhy::kGone) && a.why <= u32(ItemWhy::kNotHere)))
                   ? ItemWhy(a.why)
                   : ItemWhy::kNoAnswer;
        if (yes) who_ = a.who, reach_ = a.reach;
        if (yes && using_) ++used_;
        if (using_ || !yes) target_ = -1;
        if (using_) at_ = now; // its effect takes a moment to show
        using_ = false;
    }
    if (why_ == ItemWhy::kUsed && now - at_ < kSettle) return;
    if (helper_.Busy() || !(target_ >= 0 || at_ == 0 || now - at_ >= kItemEvery)) return;
    const std::pair<u32, u32> fields[]{{kItemAt, Low(item_.name)}, {kItemAt + 4, High(item_.name)}, {kBagAt, item_.bag}, {kIndexAt, item_.index},
                                       {kCountAt, item_.count},    {kTargetAt, static_cast<u32>(target_)}};
    at_ = now, using_ = target_ >= 0;
    asked_ = helper_.Ask(using_ ? kItemUse : kItemCheck, fields, now);
    if (!asked_) why_ = ItemWhy::kNoAnswer, target_ = -1, using_ = false;
}

Fields GearFields(int who, int slot, u64 name, int bag, int index) {
    return {{kItemAt, Low(name)}, {kItemAt + 4, High(name)}, {kBagAt, static_cast<u32>(bag)}, {kIndexAt, static_cast<u32>(index)},
            {kTargetAt, static_cast<u32>(who)}, {kSlotAt, static_cast<u32>(slot)}};
}

const char* ChoreSays(ChoreWhy why) {
    switch (why) {
    case ChoreWhy::kReady:
    case ChoreWhy::kGone:
    case ChoreWhy::kAsking:
    case ChoreWhy::kDone: return "";
    case ChoreWhy::kBattle: return "Not during a battle";
    case ChoreWhy::kMenu: return "Close the game's menu first";
    case ChoreWhy::kNoEffect: return "The game did not allow it";
    case ChoreWhy::kAway: return "Not with you right now";
    case ChoreWhy::kCannotWear: return "This cannot be worn here";
    case ChoreWhy::kBagFull: return "Their own bag is full";
    case ChoreWhy::kNoArmour: return "Not in a game without armour";
    case ChoreWhy::kNoPoints: return "No skill points to use";
    case ChoreWhy::kNoHelper: return "Needs frame generation off";
    default: return "Not possible right now";
    }
}

void Chore::Open(const Fields& fields, u32 act) {
    if (open_ && ((act == act_ && fields == fields_) || go_ || (doing_ && asked_))) return;
    Close();
    open_ = true, fields_ = fields, act_ = act, at_ = 0;
    why_ = helper_.Bound() ? ChoreWhy::kAsking : ChoreWhy::kNoHelper;
}

void Chore::Close() {
    helper_.Abandon(asked_);
    asked_ = 0;
    open_ = go_ = doing_ = false;
    yes_.reset();
}

bool Chore::Go() {
    if (!open_ || go_ || doing_ || why_ != ChoreWhy::kReady) return false;
    return go_ = true;
}

void Chore::Step(u64 now) {
    if (!helper_.Bound() || !open_) return;
    if (asked_) {
        Helper::Answer a;
        const auto state = helper_.Poll(asked_, now, &a);
        if (state == Helper::State::kWaiting) return;
        asked_ = 0;
        const bool yes = state == Helper::State::kAnswered && a.code == kOk;
        const auto known = [](u32 w) { return (w >= 1 && w <= 4) || w == u32(ChoreWhy::kGone) || w == u32(ChoreWhy::kNoEffect) || (w >= u32(ChoreWhy::kAway) && w <= u32(ChoreWhy::kNoPoints)); };
        why_ = yes ? (doing_ ? ChoreWhy::kDone : ChoreWhy::kReady)
               : state == Helper::State::kAnswered && a.code == kRefused && known(a.why) ? ChoreWhy(a.why)
                                                                                        : ChoreWhy::kNoAnswer;
        if (yes && !doing_) yes_ = a;
        if (!yes) yes_.reset();
        if (yes && doing_) ++done_;
        if (doing_ || !yes) go_ = false;
        if (doing_) at_ = now; // it takes a moment to show
        doing_ = false;
    }
    if (why_ == ChoreWhy::kDone && now - at_ < kSettle) return;
    if (helper_.Busy() || !(go_ || at_ == 0 || now - at_ >= kItemEvery)) return;
    at_ = now, doing_ = go_;
    asked_ = helper_.Ask(go_ ? act_ : check_, fields_, now);
    if (!asked_) why_ = ChoreWhy::kNoAnswer, go_ = doing_ = false, yes_.reset();
}

} // namespace dq11
