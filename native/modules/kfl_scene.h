// SPDX-FileCopyrightText: Copyright 2026 Eden DSMod fork
// SPDX-License-Identifier: GPL-3.0-or-later

// Finds the scene's Scn.Step.SceneChangeCtrl script object. Every Step scene has one in its
// Data heap; its first field is the scene's Scn.Step.Modules, where the live stage values are
// read (kfl_live.h). Read only: nothing is written to the game.
//
// Layout (Basil field records of 1.1.0, docs/recon.md): object size 0x1680, 20 fields. The
// object is found by its class descriptor (8 bytes before the object): a descriptor in the
// scene VM's System heap with +8 -> the class name, +0x18 size, +0x20 field count.
#pragma once

#include <cstddef>
#include <cstdint>
#include <functional>
#include <unordered_set>

namespace KflScene {

using u64 = std::uint64_t;
/// read(address, out, size) -> true when all bytes were read
using ReadFn = std::function<bool(u64, void*, std::size_t)>;
/// check(object) -> false when an object of the class is not the wanted one (a stale copy)
using Check = std::function<bool(u64)>;

inline constexpr char ClassName[] = "Scn.Step.SceneChangeCtrl";
inline constexpr u64 ClassAt = 0x08;        ///< the class descriptor, 8 bytes before an object
inline constexpr u64 ClassNameAt = 0x08;    ///< descriptor: pointer to the class name
inline constexpr u64 ClassSizeAt = 0x18;    ///< descriptor: object size
inline constexpr u64 ClassFieldsAt = 0x20;  ///< descriptor: field count
inline constexpr u64 ObjectSize = 0x1680;
inline constexpr u64 FieldCount = 0x14;

struct Heaps {
    u64 sys_lo, sys_hi;   ///< the scene VM's System heap (class descriptors)
    u64 data_lo, data_hi; ///< its Data heap (the object)
};

class Finder {
public:
    /// One sample: returns the object (its first field) or 0 while it is not known. Searches the
    /// Data heap Budget bytes per sample; keeps a found object while its class word stays.
    /// With `check`, an object it turns down is passed over during the search (device 0.14.5).
    u64 Sample(const ReadFn& read, const Heaps& h, const Check& check = {});
    u64 Class() const { return class_; }
    /// The last whole pass that found nothing: objects of the class seen, and turned down by the check.
    int Seen() const { return seen_; }
    int TurnedDown() const { return turned_down_; }
    int BadPages() const { return bad_pages_; } ///< pages the host would not read in that pass
    /// The object at `obj` is not the scene's own (a freed one from the scene before, still carrying
    /// the class word - device 0.14.3): search on past it, and never return it again until Rescan
    /// or a pass that finds nothing else.
    void Skip(u64 obj);
    /// A new place: search the heap from the start again, with nothing skipped.
    void Rescan();

    static constexpr std::size_t Budget = 0x100000;

private:
    static bool Matches(const ReadFn& read, u64 desc); ///< size, field count and name
    bool IsClass(const ReadFn& read, u64 desc);        ///< Matches, remembering rejections
    void Forget();
    bool Holds(const ReadFn& read, u64 obj, const Heaps& h) const;

    u64 class_{};    ///< the learned class descriptor (0 = not yet)
    u64 obj_{};
    u64 scan_at_{};  ///< where the search continues (0 = start over)
    u64 data_lo_{};  ///< the heap the search runs over
    std::unordered_set<u64> not_class_; ///< descriptors already checked and rejected
    std::unordered_set<u64> is_class_;  ///< descriptors that checked out (several: stale copies)
    std::unordered_set<u64> skipped_;   ///< objects that are not the scene's own (Skip)
    int pass_seen_{}, pass_turned_down_{}; ///< counted in the running pass
    int seen_{}, turned_down_{};
    int pass_bad_{}, bad_pages_{};
};

} // namespace KflScene
