// SPDX-License-Identifier: GPL-3.0-or-later
#include "ot1_touch.h"

#include <algorithm>
#include <atomic>
#include <cstdlib>
#include <cstring>

namespace ot1 {
namespace {

// Offsets in the mailbox and in a step: the .equ table of ot1_guest_helper.S.
constexpr uint32_t kMagicAt = 0x000, kBeatAt = 0x004, kNumberAt = 0x008, kCountAt = 0x00C, kRequestEpochAt = 0x010, kEpochAt = 0x014, kAnsweredAt = 0x020, kCodeAt = 0x024, kStepAt = 0x028;
constexpr uint32_t kStepsAt = 0x040, kStepSize = 0x40, kMaxSteps = 16, kMaxWords = 64;
constexpr uint32_t kParamsAt = 0x440, kKeptAt = 0x7C0;  // the parameters, one step's after another; those that are kept
constexpr uint32_t kOk = 0, kRefused = 5;
constexpr uint64_t kPatience = 1500;  // ms

// What a step is made from: finds the function by name and puts the parameters where its own description says they are.
class Call {
public:
    Call(Reader& r, Known who, const char* function) : Call(r, r.Of(who), function) {
        ok_ = ok_ && !s_.params.empty();
        const Object level = r.Of(kLevelManager);  // any object of the world will do: the functions only ask it for the world
        if (Has("WorldContextObject")) Put("WorldContextObject", level.addr);
        else if (Has("__WorldContext")) Put("__WorldContext", level.addr);
        ok_ &= bool(level);
    }
    Call(Reader& r, const Object& who, const char* function) {
        s_.object = who;
        s_.function = r.engine().Function(s_.object.cls, function);
        layout_ = s_.function ? &r.engine().Of(s_.function.addr) : nullptr;
        const uint32_t size = s_.function ? r.engine().ParamsSize(s_.function) : 0;
        ok_ = s_.object && layout_ && size <= 0x100;
        if (ok_) s_.params.assign((size + 3) & ~3u, 0);
    }
    bool Has(const char* name) const { return Find(name) != nullptr; }
    template <class T> Call& Put(const char* name, T v, uint32_t inside = 0) {
        Bytes(name, &v, sizeof v, inside);
        return *this;
    }
    Call& Bytes(const char* name, const void* data, size_t size, uint32_t inside = 0) {
        const Field* f = Find(name);
        ok_ = ok_ && f && inside + size <= f->size && f->offset + inside + size <= s_.params.size();
        if (ok_) std::memcpy(&s_.params[f->offset + inside], data, size);
        return *this;
    }
    Call& Want(const char* name, uint32_t value, const char* no, bool unless = false) {
        const Field* f = Find(name);
        ok_ = ok_ && f && f->offset + f->size <= s_.params.size() && (f->size == 1 || (f->size == 4 && f->offset % 4 == 0));
        if (!ok_) return *this;
        // (the helper looks at whole words)
        const uint32_t shift = f->offset % 4 * 8;
        s_.look = f->offset & ~3u, s_.mask = (f->size == 1 ? 0xffu : 0xffffffffu) << shift, s_.want = value << shift;
        s_.no = no, s_.unless = unless;
        return *this;
    }
    // Everything before this parameter is written, it and what follows is the game's.
    Call& Keeps(const char* name) {
        const Field* f = Find(name);
        ok_ = ok_ && f && f->offset > 0 && f->offset % 4 == 0 && f->offset < s_.params.size();
        if (ok_) kept_ = f->offset, kept_size_ = f->size, s_.whole = uint32_t(s_.params.size()), s_.params.resize(f->offset), s_.keeps = true;
        return *this;
    }
    Call& Hand(const Call& earlier, const char* to) {
        const Field* f = Find(to);
        ok_ = ok_ && earlier.ok_ && earlier.s_.keeps && f && f->size == earlier.kept_size_ && f->size % 4 == 0 && f->offset % 4 == 0 && f->size / 4 <= kMaxWords;
        if (ok_) s_.from = earlier.kept_, s_.to = f->offset, s_.words = f->size / 4;
        return *this;
    }
    bool Add(Steps& out) const {
        if (ok_) out.push_back(s_);
        return ok_;
    }

private:
    const Field* Find(const char* name) const {
        if (!layout_) return nullptr;
        const auto it = layout_->find(name);
        return it == layout_->end() ? nullptr : &it->second;
    }
    Step s_;
    const Layout* layout_ = nullptr;
    uint32_t kept_ = 0, kept_size_ = 0;
    bool ok_ = false;
};

// The game's own rule for its menu button (ActionController_Impl): whatever is done by touch, the menu could be opened now.
bool MayAct(Reader& r, Steps& out) {
    static constexpr const char *kMenu = "Close the game's menu first", *kFight = "Not during a battle", *kEvent = "Not while the story plays", *kNow = "Not possible right now";
    return Call(r, kStatics, "GetBattleMode").Want("ReturnValue", 0, kFight).Add(out) && Call(r, kStatics, "IsMainMenuOpen").Want("ReturnValue", 0, kMenu).Add(out) &&
           Call(r, kEvents, "IsEventPlaying").Want("ReturnValue", 0, kEvent).Add(out) && Call(r, kStatics, "GetMainMenuEnable").Want("ReturnValue", 1, kNow).Add(out) &&
           Call(r, kCharacters, "GetKSInputMode").Want("ReturnValue", 0, kNow).Add(out) && Call(r, kMenus, "CanMainMenuOpen").Want("ReturnValue", 1, kNow).Add(out);
}

} // namespace

bool BuildItemUse(Reader& r, const ItemUse& use, Steps& out) {
    out.clear();
    Engine& e = r.engine();
    const Row item = r.RowOf(kItemTable, use.row);
    const View view = item.view(e);
    if (!view || view.Int("ItemID") != use.item || !MayAct(r, out)) return false;
    if (!Call(r, kBag, "GetBackpackItemNum").Put("ItemLabel", item.name).Want("ItemNum", 0, "There are none left", true).Add(out)) return false;
    // what would help them, and whether this item does any of it
    const Call needs = Call(r, kHealing, "Menu_GetEffectiveAilmentList").Put("CharacterID", int32_t(use.character)).Keeps("EffectiveAilment");
    if (!needs.Add(out)) return false;
    struct { uint64_t data; int32_t num, max; } effects{};
    if (!e.g.Read(view.At("Ailment"), &effects, sizeof effects) || !effects.data || effects.num <= 0 || effects.num > 16) return false;
    if (!Call(r, kHealing, "Menu_CheckUseAilmentType").Put("CheckAilmentList", effects).Hand(needs, "TargetAilment").Want("CanUse", 1, "It would have no effect").Add(out)) return false;
    int does = 0;
    for (int i = 0; i < effects.num; ++i) {
        const View effect = view.Item("Ailment", i);
        const Row row = r.RowOf(kEffectTable, effect.Name("AilmentName"));
        if (!row) continue;  // an unused place
        std::vector<uint8_t> data(e.StructSize(row.type));
        if (data.empty() || data.size() > 0x80 || !e.g.Read(row.addr, data.data(), data.size())) return false;
        // (a MenuAilmentHandler: the effect's row, then how much)
        if (!Call(r, kHealing, "Menu_ExecAilment").Bytes("Ailment", data.data(), data.size()).Put("Ailment", int32_t(effect.Int("InvocationValue")), uint32_t(data.size()))
                 .Put("EnforceerID", int32_t(use.character)).Put("TargetID", int32_t(use.everyone ? -1 : use.character)).Put("AbilityRatio", int32_t(100)).Add(out)) return false;
        ++does;
    }
    return does && Call(r, kBag, "SubBackpackItem").Put("itemId", item.name).Put("SubNum", int32_t(1)).Add(out);
}

bool BuildGearChange(Reader& r, const GearChange& change, Steps& out) {
    out.clear();
    if (change.character <= 0 || change.slot < 0 || change.slot >= kSlots || !MayAct(r, out)) return false;
    const auto part = uint8_t(change.slot);
    const int32_t who = change.character;
    if (!Call(r, kGearing, "CanCharacterEquipToPart").Put("CharacterID", who).Put("EquipmentPart", part).Want("Result", 1, "They cannot wear this").Add(out)) return false;
    if (change.row.empty())  // (a weapon gives way to the game's own "nothing" of its kind)
        return Call(r, kGearingToo, "RemoveEquipmentItemAndSetDefault").Put("CharacterID", who).Put("EquipmentPart", part).Add(out) &&
               Call(r, kGearingToo, "SetPlayerRoundingHPAndMP").Put("CharacterID", who).Add(out) && Call(r, kGearing, "RefreshEquipRevision").Add(out);
    const Row item = r.RowOf(kItemTable, change.row);
    const View view = item.view(r.engine());
    if (!view || view.Int("ItemID") != change.item) return false;
    return Call(r, kBag, "GetBackpackItemNum").Put("ItemLabel", item.name).Want("ItemNum", 0, "There are none left", true).Add(out) &&
           Call(r, kGearing, "EquipItem").Put("CharacterID", who).Put("EquipPart", part).Put("ItemLabel", item.name).Add(out);
}

// BattleCommandMenuActor's own scripts, as its buttons run them. Every list first asks whether the menu is still open and as it was
// read; the deciding call is the button's event, which does nothing when a real button was pressed in the same frame.
bool BuildBattleAct(Reader& r, const BattleState& b, const BattleAct& act, Steps& out) {
    static constexpr const char *kTurn = "It is not your turn", *kNow = "Not possible right now";
    out.clear();
    Engine& e = r.engine();
    const Object fight = r.Of(kBattleManager);
    if (!b.CanCommand() || !fight || fight.addr != b.manager) return false;
    const View menu = View(e, fight.addr, fight.cls).Object("CommandMenuActor");
    const Object actor = e.At(menu.addr());
    const auto on = [&](const View& who, const char* function) { return Call(r, e.At(who.addr()), function); };
    const auto own = [&](const char* function) { return Call(r, actor, function); };
    if (!own("IsClose").Want("Close", 0, kTurn).Add(out)) return false;
    // The open menu's cursor to one of its entries.
    const auto walk = [&](int to) {
        const View list = menu.Object(kBattleMenus[b.menu_step]);
        if (!b.Choosing() || list.addr() != b.menu_list || to < 0 || to >= b.menu_count || !on(list, "GetMenuIndex").Want("Index", uint32_t(b.cursor), kNow).Add(out)) return false;
        if (to == b.cursor) return true;
        return Call(r, e.At(list.ObjectAt("MenuItemList", list.Int("CursorIndex"))), "CommandOutFocus").Add(out) && on(list, "MoveMenuCursor").Put("Value", int32_t(to - b.cursor)).Add(out) &&
               on(list, "UpdateMenuCursor").Add(out) && own("UpdateHelpWindow").Add(out) && own("UpdateActionOrderAnnounce").Add(out) &&
               on(list, "GetMenuIndex").Want("Index", uint32_t(to), kNow).Add(out);
    };
    // The short way round a list that begins again after its end.
    const auto turns = [](int from, int to, int size) { const int up = (to - from + size) % size; return up * 2 <= size ? up : up - size; };
    switch (act.kind) {
    case BattleAct::kChoose:
        return walk(act.to) && own("OnMenuDecide").Add(out);
    case BattleAct::kBoost: {
        if (!b.Choosing() || act.to < 0 || act.to > 3 || act.to == b.boost || !own("GetBoostLevel").Want("BoostLevel", uint32_t(b.boost), kNow).Add(out)) return false;
        for (int i = b.boost; i != act.to; i += act.to > b.boost ? 1 : -1)
            if (!own("OnBoostChange").Put("add", uint8_t(act.to > b.boost)).Add(out)) return false;
        return own("GetBoostLevel").Want("BoostLevel", uint32_t(act.to), "They cannot boost now").Add(out);
    }
    case BattleAct::kWeapon: {
        const int size = int(b.weapons.size());
        if (b.menu_step != 0 || b.weapon < 0 || act.to < 0 || act.to >= size || act.to == b.weapon || !walk(b.attack)) return false;
        const int turn = turns(b.weapon, act.to, size);
        const View player = menu.Object("PlayerHandle");
        for (int i = 1; i <= std::abs(turn); ++i) {
            Call change = on(player, "ChangeMainWeapon");
            change.Put("Add", uint8_t(turn > 0));
            if (i == std::abs(turn)) change.Want("WeaponIndex", uint32_t(act.to), kNow);
            if (!change.Add(out)) return false;
        }
        for (const char* name : kBattleMenus)
            if (!on(menu.Object(name), "ChangeAttributeIcon").Put("Index", int32_t(act.to)).Put("Instant", uint8_t(0)).Put("DirNext", uint8_t(turn > 0)).Add(out)) return false;
        return true;
    }
    case BattleAct::kAim: case BattleAct::kConfirm: {
        const View select = menu.Object("TargetSelect");
        if (!b.Aiming() || !on(select, "GetSelectedIndex").Want("Index", uint32_t(b.single ? b.aim : -1), kNow).Add(out)) return false;
        if (act.kind == BattleAct::kConfirm) return act.to == (b.single ? b.aim : -1) && own("OnMenuDecide").Add(out);
        if (!b.single || b.aim < 0 || act.to < 0 || act.to >= int(b.targets.size()) || act.to == b.aim) return false;
        const int turn = turns(b.aim, act.to, int(b.targets.size()));
        for (int i = 0; i < std::abs(turn); ++i)
            if (!on(select, turn > 0 ? "SelectNext" : "SelectPrev").Add(out)) return false;
        return own("UpdateActionOrderAnnounce").Add(out) && on(select, "GetSelectedIndex").Want("Index", uint32_t(act.to), kNow).Add(out);
    }
    case BattleAct::kBack:
        return b.menu_step >= 1 && b.menu_step <= 3 && own("OnMenuCancel").Add(out);
    case BattleAct::kAnswer: {
        const View dialog = menu.Object("CommonDialog");
        if (b.menu_step != 4 || (act.to != 0 && act.to != 1) || !on(dialog, "GetSelectData").Want("IsSelected", 0, kNow).Add(out)) return false;
        if (act.to != b.answer && !on(dialog, "CursorUp").Add(out)) return false;
        return on(dialog, "GetSelectData").Want("FocusIndex", uint32_t(act.to), kNow).Add(out) && on(dialog, "DialogDecide").Add(out);
    }
    }
    return false;
}

// ---- Helper ---------------------------------------------------------------------------------

bool Helper::Bind(Mailbox box) {
    *this = Helper{};
    box_ = std::move(box);
    uint32_t epoch = 0, number = 0;
    if (!box_.load || !box_.store || !box_.load(kEpochAt, &epoch) || !box_.load(kAnsweredAt, &last_) || !box_.load(kNumberAt, &number) || !box_.load(kBeatAt, &beat_)) return false;
    if (number) last_ = number;  // never the number of a request still waiting
    // A request left by an earlier session of the module may still wait for the paused game: a new epoch refuses it.
    if (!box_.store(kEpochAt, epoch + 1 ? epoch + 1 : 1)) return false;
    return bound_ = box_.store(kMagicAt, kMailboxMagic);
}

bool Helper::Alive() {
    uint32_t beat = 0;
    if (bound_ && !alive_ && box_.load(kBeatAt, &beat)) alive_ = beat != beat_;
    return alive_;
}

Mailbox MailboxOf(const EdenDsmodHostApi* host) {
    uint32_t hook = 0;
    if (!host || !host->read_memory || !host->write_memory || host->read_memory(host->userdata, host->main_base + kHookAt, &hook, 4) != EDEN_DSMOD_TRUE || hook != kHookWord) return {};
    const EdenDsmodHostApi h = *host;
    const auto inside = [](uint32_t at) { return at % 4 == 0 && at < kMailboxSize; };
    Mailbox box;
    box.load = [h, inside](uint32_t at, uint32_t* v) {
        const bool ok = inside(at) && h.read_memory(h.userdata, h.main_base + kMailboxAt + at, v, 4) == EDEN_DSMOD_TRUE;
        std::atomic_thread_fence(std::memory_order_acquire);  // (an answer's number is read before the rest of it)
        return ok;
    };
    box.store = [h, inside](uint32_t at, uint32_t v) {
        std::atomic_thread_fence(std::memory_order_release);  // (a list's number is written after the list)
        return inside(at) && h.write_memory(h.userdata, h.main_base + kMailboxAt + at, &v, 4) == EDEN_DSMOD_TRUE;
    };
    return box;
}

bool Helper::Send(const Steps& steps, uint64_t now) {
    uint32_t epoch = 0;
    if (!bound_ || waiting_ || steps.empty() || steps.size() > kMaxSteps || !box_.load(kEpochAt, &epoch) || !epoch) return false;
    const auto write = [&](uint32_t at, const std::vector<uint8_t>& bytes) {
        for (size_t i = 0; i < bytes.size(); i += 4) {
            uint32_t v = 0;
            std::memcpy(&v, &bytes[i], std::min<size_t>(4, bytes.size() - i));
            if (!box_.store(at + uint32_t(i), v)) return false;
        }
        return true;
    };
    uint32_t params = kParamsAt, step = kStepsAt;
    bool kept = false;
    for (const Step& s : steps) {
        const uint32_t size = uint32_t(s.params.size() + 15) & ~15u, at = s.keeps ? kKeptAt : params;
        if ((s.keeps && kept) || (s.keeps && (s.whole < s.params.size() || s.whole > kMailboxSize - kKeptAt)) || (!s.keeps && params + size > kKeptAt) || !write(at, s.params)) return false;
        if (s.keeps) kept = true;
        else params += size;
        const uint32_t words[kStepSize / 4] = {uint32_t(s.object.addr), uint32_t(s.object.addr >> 32), uint32_t(s.function.addr), uint32_t(s.function.addr >> 32),
                                               s.object.index, s.function.index, at, at + s.look, s.mask, s.want, s.unless, kKeptAt + s.from, at + s.to, s.words};
        for (uint32_t i = 0; i < kStepSize / 4; ++i)
            if (!box_.store(step + 4 * i, words[i])) return false;
        step += kStepSize;
    }
    const uint32_t number = last_ + 1 ? last_ + 1 : 1;
    if (!box_.store(kCountAt, uint32_t(steps.size())) || !box_.store(kRequestEpochAt, epoch) || !box_.store(kNumberAt, number)) return false;
    at_ = now, last_ = waiting_ = number;
    return true;
}

Helper::State Helper::Poll(uint64_t now, Answer& out) {
    if (!waiting_) return State::kLost;
    uint32_t answered = 0, code = 0, step = 0;
    if (box_.load(kAnsweredAt, &answered) && answered == waiting_ && box_.load(kCodeAt, &code) && box_.load(kStepAt, &step)) {
        waiting_ = 0;
        out = {code == kOk, step, code == kRefused};
        return State::kAnswered;
    }
    if (now - at_ <= kPatience) return State::kWaiting;
    Close();
    return State::kLost;
}
void Helper::Close() {
    if (!waiting_) return;
    waiting_ = 0;
    uint32_t epoch = 0;
    if (box_.load(kEpochAt, &epoch)) box_.store(kEpochAt, epoch + 1 ? epoch + 1 : 1);
}

} // namespace ot1
