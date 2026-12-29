#pragma once

#include "dsmod_module_abi.h"
#include "x/progress.h"
#include <cstddef>

namespace spira::ui {
// Owned by View on the asset worker. Keep just seven numeric curves, no
// strings or pointers into the player's archive.
class GrowthTable {
    std::array<x::ApCurve, x::Progress::heroes> curves{};
    bool checked = false;
public:
    static x::ApCurve decode(const uint8_t*, size_t, unsigned);
    uint32_t target(const EdenDsmodHostApi*, const x::Progress&);
};
const char* drive_name(const x::Progress&);
} // namespace spira::ui
