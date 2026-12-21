// SPDX-License-Identifier: GPL-3.0-or-later
// The Witcher 3 companion: where Geralt is, read from the running game. Read-only: nothing in
// the game is ever written.
//
// Build B151A224A429F9A7 (update 4.04b, v262144) only: offsets in the game program and objects.
//   - The game object: the game's code reads it in a thousand places through one GOT slot. The
//     reader decodes one such place (adrp x8, <page>; ldr x8, [x8, #slot]; ldr x8, [x8]), checks
//     those exact instructions, and follows the slot to the global, so no data address is
//     hard-coded.
//   - game +0xF0: the world's handle (+8 = the CGameWorld). world +0x58: the world's file record
//     (+0x10 back to the world, +0x18 its file name, e.g. "novigrad.w2w"). world +0x70: the
//     dynamic layer the player is spawned into. Engine objects keep their parent at +0x30 and
//     siblings at +0x38 / +0x40, a parent its first child at +0x48.
//   - The player: the CR4Player whose parent is the dynamic layer. The reader looks in the world's
//     entity array first (world +0x198 begin, +0x190 end), then in the layer's child list, which
//     does not always hold him. Found once per load, then checked every tick (vtable and
//     parent); after a search that finds nothing, the next waits a second.
//   - The player's world matrix at +0x70, row-major: right, forward, up, position. North is +y;
//     the heading is the forward row's angle clockwise from north.
#pragma once
#include "core/mods/dsmod_module_abi.h"
#include <cstdint>
#include <functional>
#include <string>

namespace w3 {
namespace off {
constexpr std::uint64_t GameSite = 0x1627fc;      // main + this: code that loads the game object
constexpr std::uint64_t WorldVtable = 0x3b66788;  // CGameWorld
constexpr std::uint64_t LayerVtable = 0x39be300;  // CDynamicLayer
constexpr std::uint64_t PlayerVtable = 0x3c2b0f0; // CR4Player
constexpr std::uint64_t GameWorld = 0xF0, HandleObject = 0x8;
constexpr std::uint64_t WorldFile = 0x58, FileWorld = 0x10, FileName = 0x18;
constexpr std::uint64_t WorldLayer = 0x70;
constexpr std::uint64_t EntitiesEnd = 0x190, EntitiesBegin = 0x198;
constexpr std::uint64_t Parent = 0x30, NextSibling = 0x40, FirstChild = 0x48;
constexpr std::uint64_t Matrix = 0x70;
} // namespace off

struct Pose {
    std::string world; // the world's file name
    double x{}, y{}, z{};
    double yaw{}; // degrees clockwise from north, [0, 360)
};

class Reader {
public:
    using Clock = std::function<std::uint64_t()>; // milliseconds
    explicit Reader(Clock clock = {});
    /// False when any link is missing (menus, loading screens); Why() names the first.
    bool Read(const EdenDsmodHostApi& h, Pose& pose);
    const char* Why() const {
        return why_;
    }
    std::uint64_t Searches() const {
        return searches_;
    }
    std::uint64_t Now() const { // the clock given, else a steady one; ms
        return clock_();
    }

private:
    std::uint64_t FindPlayer(const EdenDsmodHostApi& h, std::uint64_t world, std::uint64_t layer);
    Clock clock_;
    std::uint64_t global_{};        // address of the game-object global, once decoded
    std::uint64_t player_{};
    std::uint64_t failed_at_{};     // when the last search found nothing
    bool failed_{};
    std::uint64_t searches_{};
    const char* why_{"start"};
};

} // namespace w3
