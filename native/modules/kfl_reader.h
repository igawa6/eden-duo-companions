// SPDX-FileCopyrightText: Copyright 2026 Eden DSMod fork
// SPDX-License-Identifier: GPL-3.0-or-later

// Kirby and the Forgotten Land 1.1.0: finds the save file objects (Storage.File.Root) and reads them.
//
// The game logic runs in HAL's Basil script VMs. The App object hangs off one main global:
//   app = [[main + AppGlobal] + 8];  VmSeq = app + VmSeqOffset ([app + VmSeqSlot] == VmSeq)
// Each VM has a System heap (base VmSeq + 0x38, size + 0x30; it also holds the coroutine stacks)
// and a Data heap (base VmSeq + 0x208, size + 0x200). Storage.File.Root is a plain struct in the
// Data heap, the save's fields in their order, 8 bytes each; references point at the referenced
// object's first field. There can be several Roots at once (the saved file, working copies,
// garbage). Nothing static points at them; the running scripts hold them in their stacks.
//
// The live numbers come from the current scene VM's one Root (found by its class descriptor, a
// heap slice per sample). VmSeq's Roots are hand-over copies written on scene changes: the most
// referenced one is the fallback between scenes. Struct copies in the System heap carry Star Coins
// at +0 and Rare Stones at +0x28 ("B" copies); they are listed for diagnostics only.
#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <functional>

namespace KflReader {

using u64 = std::uint64_t;

inline constexpr u64 AppGlobal = 0xA65F58;  // main offset of the App root's holder
inline constexpr u64 VmSeqOffset = 0xB3B50; // VmSeq inside the App object
inline constexpr u64 VmSeqSlot = 0xB3B48;   // the App's own pointer to VmSeq
inline constexpr u64 VmScnSlot = 0xC7468;   // the App's pointer to the current scene's VmScn (0 between scenes)
inline constexpr u64 SysSize = 0x30;        // VmSeq: size of its System heap
inline constexpr u64 SysBase = 0x38;        // VmSeq: base of its System heap
inline constexpr u64 DataSize = 0x200;      // VmSeq: size of its Data heap
inline constexpr u64 DataBase = 0x208;      // VmSeq: base of its Data heap
inline constexpr u64 RootSize = 0x168;      // Storage.File.Root: 45 fields x 8 bytes
inline constexpr u64 RootHeader = 0x30;     // allocation header before the first field (size first)
inline constexpr u64 ClassAt = 0x08;        // every Basil object: its class descriptor 8 bytes before it

// Storage.File.Root fields (offsets from its first field)
inline constexpr u64 RootIsEmpty = 0x08, RootPosixTime = 0x10, RootPrologue = 0x18, RootDifficulty = 0x20,
                     RootPlayer = 0x28;
// Storage.File.Player fields
inline constexpr u64 PlayerStarCoins = 0x00, PlayerRareStones = 0x08;
// "B" copy: Star Coins at +0, 0xFFFFFFFF at +0x10, Rare Stones at +0x28, zeros between
inline constexpr u64 BSize = 0x30, BMinusOne = 0x10, BRareStones = 0x28;

/// read(address, out, size) -> true when all bytes were read
using ReadFn = std::function<bool(u64, void*, std::size_t)>;

inline constexpr int MaxRoots = 6, MaxCopies = 4;

struct Candidate {
    u64 at{};            ///< guest address (0 = unused slot)
    std::int64_t coins{};
    std::int64_t stones{};
    std::int64_t refs{}; ///< references from VmSeq's heaps (Roots only)
};

struct State {
    bool ready{}; ///< a Root was found; coins/stones are the chosen one's
    std::int64_t star_coins{};
    std::int64_t rare_stones{};
    int chosen{-1}; ///< index into roots
    u64 live{};     ///< the scene's live Root (0 = none; then the numbers come from roots[chosen])
    u64 scene_lo{}, scene_hi{}; ///< the scene VM's Data heap (0 when there is no scene)
    u64 scene_sys_lo{}, scene_sys_hi{}; ///< the scene VM's System heap (its class descriptors)
    std::array<Candidate, MaxRoots> roots{};
    std::array<Candidate, MaxCopies> copies{};
};

/// The live Root's numbers, kept while it is gone for a moment (a loading screen, leaving a stage):
/// the saved Roots still hold older numbers then. Kept until a live Root is back or the saved
/// numbers change (the game wrote them).
struct Kept {
    bool on{}, armed{};
    std::int64_t coins{}, stones{};        ///< the last live numbers
    std::int64_t base_coins{}, base_stones{}; ///< the saved numbers when the live Root went
};
void Keep(Kept& k, State& s);

class Reader {
public:
    /// One snapshot. `main_base` is the game's main module address.
    State Sample(const ReadFn& read, u64 main_base);

    static constexpr int RescanInterval = 30;     ///< samples between scans of VmSeq's heaps
    static constexpr int SeqRecheckWithScene = 600; ///< the same while the scene's Root is known
    static constexpr std::size_t SceneBudget = 0x100000; ///< scene heap bytes searched per sample

private:
    struct Heaps {
        u64 sys_lo, sys_hi, data_lo, data_hi;
        u64 scn_lo{}, scn_hi{}; ///< the scene VM's Data heap, 0 when there is no scene
        u64 scn_sys_lo{}, scn_sys_hi{}; ///< the scene VM's System heap
    };
    bool FindHeaps(const ReadFn& read, u64 main_base, Heaps& h) const;
    bool IsRoot(const ReadFn& read, u64 at, const Heaps& h) const;
    bool IsCopy(const ReadFn& read, u64 at) const;
    void Scan(const ReadFn& read, const Heaps& h);
    bool IsLiveRoot(const ReadFn& read, u64 at, const Heaps& h) const;
    u64 ScanScene(const ReadFn& read, const Heaps& h, u64 lo, u64 hi) const;

    std::array<Candidate, MaxRoots> roots_{};
    std::array<Candidate, MaxCopies> copies_{};
    int wait_{}; ///< samples left until the next scan
    u64 root_class_{}; ///< Storage.File.Root's class descriptor, learned from VmSeq's Roots
    u64 live_{};       ///< the scene's live Root
    int scene_wait_{}; ///< samples left until the scene heap may be searched again
    u64 scan_at_{};    ///< where the scene search continues (0 = start over)
};

} // namespace KflReader
