// SPDX-FileCopyrightText: Copyright 2026 Eden DSMod fork
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

// Module side of the XC3 guest helper mailbox (native/helper/xc3_guest_helper.S). The offsets
// and codes here are the ones the assembly encodes as literals: change both together.
//
// Protocol: the module writes every request field, then req_seq last (store_u32 releases);
// the helper acquire-reads req_seq once per frame, answers with result_code / result_value
// and publishes result_seq = req_seq last (stlr). A request is stamped with the epoch word,
// which the host bumps when it pauses or invalidates the guest, so a stale request is refused.

#include <array>
#include <cstddef>
#include <cstdint>
#include <utility>

namespace xc3::helper {

inline constexpr std::uint32_t MailboxSize = 4096;
inline constexpr std::uint32_t EpochOffset = 4092;
inline constexpr std::uint32_t MagicValue = 0x48334358; // 'XC3H'

inline constexpr std::uint32_t OffsetMagic = 0x00;
inline constexpr std::uint32_t OffsetHeartbeat = 0x04;
inline constexpr std::uint32_t OffsetReqSeq = 0x08;
inline constexpr std::uint32_t OffsetReqOp = 0x0C;
inline constexpr std::uint32_t OffsetReqEpoch = 0x10;
inline constexpr std::uint32_t OffsetReqArgs = 0x18; // Args x u64
inline constexpr std::uint32_t Args = 6;
inline constexpr std::uint32_t OffsetResultSeq = 0x60;
inline constexpr std::uint32_t OffsetResultCode = 0x64;
inline constexpr std::uint32_t OffsetResultValue = 0x68;
inline constexpr std::uint32_t OffsetContext = 0x70; // ContextSlots x u64, refreshed by the module
inline constexpr std::uint32_t ContextSlots = 16;

enum class Op : std::uint32_t {
    None = 0,
    Ping = 1,
    Save = 2, ///< the game's autosave request (slot 0), see xc3_layout.h AutosaveVtable
    /// args[0] a quest id, args[1] 1 to activate it or 0 to deactivate it (the quest menu's Y)
    SetTracked = 3,
    /// args[0] a character id, args[1] the accessory slot (0..2), args[2] the accessory's index
    /// in the accessory inventory or NoAccessory to take the slot's off. Runs the accessory
    /// menu's own equip routine; GameRefused carries an EquipRefusal in the result value.
    EquipAccessory = 4,
    /// args[0] the region index, args[1] the floor's place in its region's list (xc3_layout.h
    /// MarkerRegions), args[2] / args[3] the world x / z as whole numbers (two's complement).
    /// Runs the area map's own marker store: the floor's one marker moves there.
    PlaceMarker = 5,
    /// args[0] the region index, args[1] the floor's place in its region's list. Runs the area
    /// map's own marker remove: the floor's marker goes.
    RemoveMarker = 6,
    /// args[0] the location's row id, args[1] its map point's map id, args[2] that point's
    /// gimmick id, args[3] the location's condition id or 0. Asks the game whether the location
    /// is discovered and its condition holds, then runs the routine behind the area map's
    /// "travel here?" Yes.
    SkipTravel = 7,
    /// args[0] a character id (1..6), args[1] the gem slot (0..2), args[2] the gem's kind
    /// (0..19) or NoGem to take the slot's gem out. Stores through the gem list's own setter,
    /// as the gem menu's confirm does; a locked slot answers GameRefused with SlotLocked.
    EquipGem = 8,
    /// args[0] a character id (1..6), args[1] the class id. Runs the steps of the class menu's
    /// confirm: the class, the stats, the accessories the class remembers through the equip
    /// routine, and the game's Auto-Build for a class used for the first time. GameRefused
    /// carries ClassLocked or ClassHeld.
    ChangeClass = 9,
    /// args[0] a character id (1..6), args[1] the art slot of the current class (1..6),
    /// args[2] the art id or 0 to empty the slot, args[3] the art's level. Stores what the arts
    /// menu's confirm stores, then asks the game's own counts of the limited kinds of art;
    /// GameRefused carries SlotLocked or ArtLimit.
    SetArt = 10,
    /// args[0] a character id (1..6), args[1] the master skill slot (4..6), args[2] the skill
    /// id or 0 to empty the slot, args[3] its level. Stores what the skills menu stores, then
    /// runs the kit check that menu runs after a change.
    SetSkill = 11,
    /// args[0] the Ouroboros form (1..6), args[1] the Soul Tree node, args[2] its cost in SP.
    /// Runs the data half of the Soul Tree menu's acquire; GameRefused carries NotEnoughSp.
    TreeAcquire = 12,
};

inline constexpr std::uint64_t NoAccessory = ~std::uint64_t(0);
inline constexpr std::uint64_t NoGem = ~std::uint64_t(0);

/// Why a change was refused: the game's equip routine's reason word (2 .. 7), or one of the
/// helper's own for the checks it makes as the menus do (8 and up).
enum class EquipRefusal : std::uint32_t {
    SameKindWorn = 2, ///< another slot holds an accessory of the same kind
    NoneFree = 3,     ///< every copy is on someone
    SlotLocked = 4,
    OnlyOne = 7,      ///< a second one-per-character accessory
    ArtLimit = 8,     ///< the kit would hold more arts of a limited kind than the class may
    NotEnoughSp = 9,
    ClassLocked = 10, ///< the character has not unlocked the class
    ClassHeld = 11,   ///< the story has swapped the character's class for now
};

constexpr const char* EquipRefusalText(std::uint64_t reason) {
    switch (EquipRefusal(reason)) {
    case EquipRefusal::SameKindWorn: return "Already wearing one of that kind";
    case EquipRefusal::NoneFree: return "Every copy is in use";
    case EquipRefusal::SlotLocked: return "That slot is still locked";
    case EquipRefusal::OnlyOne: return "Only one of those can be worn";
    case EquipRefusal::ArtLimit: return "The class can't carry another art of that kind";
    case EquipRefusal::NotEnoughSp: return "Not enough SP";
    case EquipRefusal::ClassLocked: return "That class isn't unlocked yet";
    case EquipRefusal::ClassHeld: return "The class can't be changed right now";
    }
    return "The game didn't accept that";
}

/// Context slots, refreshed by the module every sample (0 = not found).
inline constexpr std::uint32_t ContextAutosave = 0;

enum class Result : std::uint32_t {
    Ok = 0,
    NotConfigured = 1,
    BadOp = 2,
    StaleEpoch = 3,
    NotInField = 4,  // the game is loading, in a menu, a cutscene or a battle
    NullContext = 5,
    BadArgument = 6,
    GameRefused = 7, // the game's own check said no
};

constexpr const char* ResultName(Result r) {
    switch (r) {
    case Result::Ok: return "ok";
    case Result::NotConfigured: return "not_configured";
    case Result::BadOp: return "bad_op";
    case Result::StaleEpoch: return "stale_epoch";
    case Result::NotInField: return "not_in_field";
    case Result::NullContext: return "null_context";
    case Result::BadArgument: return "bad_argument";
    case Result::GameRefused: return "game_refused";
    }
    return "unknown";
}

struct Request {
    Op op = Op::None;
    std::array<std::uint64_t, Args> args{};
};

struct Outcome {
    bool answered = false;
    Result code = Result::NotConfigured;
    std::uint64_t value = 0;
};

/// Load32/Load64: bool(u32 offset, T* out); Store32/Store64: bool(u32 offset, T value).
template <class Load32, class Load64, class Store32, class Store64>
class Client {
public:
    Client(Load32 l32, Load64 l64, Store32 s32, Store64 s64)
        : load32_(std::move(l32)), load64_(std::move(l64)), store32_(std::move(s32)),
          store64_(std::move(s64)) {}

    /// Seeds the sequence words and a non-zero epoch, then the magic that arms the helper.
    bool Initialize() {
        std::uint32_t epoch = Epoch();
        bool ok = store32_(OffsetResultSeq, 0);
        ok = store32_(OffsetReqSeq, 0) && ok;
        if (!epoch)
            ok = store32_(EpochOffset, 1) && ok;
        return store32_(OffsetMagic, MagicValue) && ok;
    }

    std::uint32_t Epoch() {
        std::uint32_t v = 0;
        return load32_(EpochOffset, &v) ? v : 0;
    }

    std::uint32_t Heartbeat() {
        std::uint32_t v = 0;
        return load32_(OffsetHeartbeat, &v) ? v : 0;
    }

    bool SetContext(std::uint32_t slot, std::uint64_t value) {
        return slot < ContextSlots && store64_(OffsetContext + slot * 8, value);
    }

    bool Busy() const { return pending_; }

    /// Stages one request; refused while another is in flight or the epoch is unset.
    bool TryStage(const Request& request) {
        if (pending_ || request.op == Op::None)
            return false;
        const std::uint32_t epoch = Epoch();
        if (!epoch)
            return false;
        if (++seq_ == 0)
            seq_ = 1;
        bool ok = true;
        for (std::uint32_t i = 0; i < Args; ++i)
            ok = store64_(OffsetReqArgs + i * 8, request.args[i]) && ok;
        ok = store32_(OffsetReqEpoch, epoch) && ok;
        ok = store32_(OffsetReqOp, static_cast<std::uint32_t>(request.op)) && ok;
        ok = ok && store32_(OffsetReqSeq, seq_);
        pending_ = ok;
        return ok;
    }

    /// Non-blocking; answered is false while the staged request is still in flight.
    Outcome Poll() {
        std::uint32_t seq = 0;
        if (!pending_ || !load32_(OffsetResultSeq, &seq) || seq != seq_)
            return {};
        std::uint32_t code = 0;
        std::uint64_t value = 0;
        load32_(OffsetResultCode, &code);
        load64_(OffsetResultValue, &value);
        pending_ = false;
        return {true, static_cast<Result>(code), value};
    }

    /// Bumps the epoch so that the in-flight request, if not yet taken, is refused as stale.
    bool Cancel() {
        std::uint32_t epoch = Epoch() + 1;
        return store32_(EpochOffset, epoch ? epoch : 1);
    }

    /// Gives up on the in-flight request (after a timeout; the helper is retired with it).
    void Abandon() { pending_ = false; }

private:
    Load32 load32_;
    Load64 load64_;
    Store32 store32_;
    Store64 store64_;
    std::uint32_t seq_ = 0;
    bool pending_ = false;
};

namespace layout_check {
#pragma pack(push, 1)
struct Mailbox {
    std::uint32_t magic, heartbeat, req_seq, req_op, req_epoch, reserved0;
    std::uint64_t args[Args];
    std::uint64_t reserved1[3];
    std::uint32_t result_seq, result_code;
    std::uint64_t result_value;
    std::uint64_t context[ContextSlots];
    std::uint8_t reserved2[MailboxSize - 0xF0 - 4];
    std::uint32_t epoch;
};
#pragma pack(pop)
static_assert(offsetof(Mailbox, heartbeat) == OffsetHeartbeat);
static_assert(offsetof(Mailbox, req_seq) == OffsetReqSeq);
static_assert(offsetof(Mailbox, req_op) == OffsetReqOp);
static_assert(offsetof(Mailbox, req_epoch) == OffsetReqEpoch);
static_assert(offsetof(Mailbox, args) == OffsetReqArgs);
static_assert(offsetof(Mailbox, result_seq) == OffsetResultSeq);
static_assert(offsetof(Mailbox, result_code) == OffsetResultCode);
static_assert(offsetof(Mailbox, result_value) == OffsetResultValue);
static_assert(offsetof(Mailbox, context) == OffsetContext);
static_assert(offsetof(Mailbox, epoch) == EpochOffset);
static_assert(sizeof(Mailbox) == MailboxSize);
} // namespace layout_check

} // namespace xc3::helper
