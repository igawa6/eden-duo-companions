// SPDX-FileCopyrightText: Copyright 2026 Eden DSMod fork
// SPDX-License-Identifier: GPL-3.0-or-later

// Where the player is right now. The scene's Data heap holds the current map path as a plain
// string ("Town/Town/Step", "Wmap/Wmap/Step", "Level2/Stage1/Step" - the step number is kept
// apart). Player.LastStageInStoryWmap only changes when a stage is left, so this is the live
// source for "the stage being played".
#pragma once

#include <cstdint>
#include <functional>
#include <string>
#include <string_view>

namespace KflPlace {

using u64 = std::uint64_t;
/// read(address, out, size) -> true when all bytes were read
using ReadFn = std::function<bool(u64, void*, std::size_t)>;

enum class Kind { None, Town, Wmap, Other, Stage }; ///< later kinds win when a heap holds several

struct Place {
    Kind kind{Kind::None};
    int level{-1}, stage{-1}; ///< Stage only: "Level<level>/Stage<stage>/Step"
    std::string path;
};

/// One map path, or Kind::None when the text is not "<a>/<b>/Step".
Place Parse(std::string_view text);

class Finder {
public:
    /// One sample. [lo, hi) is the scene's Data heap; `scene` changes when the scene does (a new
    /// pass starts then). Kind::None until a full pass over the heap is done.
    Place Sample(const ReadFn& read, u64 lo, u64 hi, u64 scene);

    static constexpr std::size_t Budget = 0x100000; ///< heap bytes searched per sample
    static constexpr std::size_t MaxText = 40;

private:
    std::string ReadText(const ReadFn& read, u64 at) const;
    void Restart(u64 lo, u64 hi, u64 scene);

    u64 lo_{}, hi_{}, scene_{};
    u64 scan_at_{};   ///< where the pass continues; 0 = no pass running
    u64 best_at_{};   ///< the best path seen in this pass
    Place best_{};
    u64 found_at_{};  ///< the result of the last full pass (0 = none)
    Place found_{};
    bool done_{};     ///< a full pass finished for this scene
};

} // namespace KflPlace
