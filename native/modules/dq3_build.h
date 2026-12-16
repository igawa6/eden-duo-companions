// SPDX-FileCopyrightText: Copyright 2026 Eden DSMod fork
// SPDX-License-Identifier: GPL-3.0-or-later

// Dragon Quest III HD-2D Remake (01003E601E324000): the supported game builds and the build profile in
// use. Every build-pinned value (code pins, guest offsets, the pak path, size and member table) exists
// once per build; the module selects the profile at Create() from the running build id, and every
// accessor of a pinned value reads it from the active profile.
//
//   GameBuild::V110  game 1.1.0.0, build 4F41309B39EEBE5E1B8F2729B8105C35 (the merged Nicola-Switch.pak)
//   GameBuild::V112  game 1.1.2,   build A6BD61CFB142E663F59F4D92B4ED0474 (Nicola-Switch_0_P.pak;
//                addresses found by mikikanez, eden-duo-companions #62)
#pragma once

#include <atomic>
#include <cstdint>
#include <optional>
#include <string_view>

namespace dq3 {

enum class GameBuild : std::uint8_t { V110 = 0, V112 = 1 };
inline constexpr int BuildCount = 2;

/// Full 64-digit build ids as the host reports them (upper-case hex, zero padded).
inline constexpr std::string_view BuildIds[BuildCount] = {
    "4F41309B39EEBE5E1B8F2729B8105C3500000000000000000000000000000000",
    "A6BD61CFB142E663F59F4D92B4ED047400000000000000000000000000000000",
};

inline std::optional<GameBuild> BuildFromId(std::string_view id) {
    for (int i = 0; i < BuildCount; ++i)
        if (id == BuildIds[i])
            return static_cast<GameBuild>(i);
    return std::nullopt;
}

namespace detail {
inline std::atomic<std::uint8_t> active_build{0};
}

/// The profile in use (V110 until a Create() for another build).
inline GameBuild ActiveBuild() noexcept {
    return static_cast<GameBuild>(detail::active_build.load(std::memory_order_acquire));
}
inline void SetActiveBuild(GameBuild b) noexcept {
    detail::active_build.store(static_cast<std::uint8_t>(b), std::memory_order_release);
}
inline bool IsV112() noexcept {
    return ActiveBuild() == GameBuild::V112;
}

/// The active profile's value of a per-build pair.
template <class T>
const T& ByBuild(const T& v110, const T& v112) noexcept {
    return IsV112() ? v112 : v110;
}
template <class T>
const T& ByBuild(const T&&, const T&&) = delete; // a reference to a temporary would dangle

/// The active profile's entry of a pins table pair (`v110::name` / `v112::name`, the two copies of one
/// generated dq3_*_pins.inc / _112.inc in the including file).
#define DQ3_BY_BUILD(name) ::dq3::ByBuild(v110::name, v112::name)

/// The process-wide caches of data read from the archive (tables, text, art), one function next to each
/// cache. The fonts are the same in both builds and stay.
void ResetBattleArtCaches();
void ResetElementArtCaches();
void ResetSpriteCaches();
void ResetBattleDataCache();
void ResetMapCaches();
void ResetInfoCaches();
void ResetSystemCaches();
inline void ResetArchiveCaches() {
    ResetBattleArtCaches();
    ResetElementArtCaches();
    ResetSpriteCaches();
    ResetBattleDataCache();
    ResetMapCaches();
    ResetInfoCaches();
    ResetSystemCaches();
}

/// Selects the profile for a new game session; a change of build (the same process running the other
/// game version) also drops the archive caches filled from the other build's archive.
inline void SelectBuild(GameBuild b) {
    if (b == ActiveBuild())
        return;
    SetActiveBuild(b);
    ResetArchiveCaches(); // after the switch, so nothing refills them from the old profile
}

} // namespace dq3
