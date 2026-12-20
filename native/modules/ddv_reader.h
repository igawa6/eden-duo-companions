// SPDX-License-Identifier: GPL-3.0-or-later
// Disney Dreamlight Valley (0100D39012C1A000) companion: reads where the player stands and publishes
// it for the bottom-screen map. Read-only: nothing in the game is ever written.
#pragma once
#include "core/mods/dsmod_module_abi.h"
#include "ddv_art.h"
#include <chrono>
#include <cstdint>

namespace ddv {
using u64 = std::uint64_t;

// Build 9A239D3DB569756D (1.25.3) only: offsets in the game program and its IL2CPP classes.
namespace off {
constexpr u64 SystemRootClassVar = 0xB14B0F8;   // main + this: Il2CppClass* of SystemRoot
constexpr u64 TypeInfoTableVar = 0xB7BC8B8;     // main + this: the class list, by type index
constexpr u64 SystemRootTypeIndex = 20393;
constexpr u64 ClassName = 0x10, ClassStatics = 0xB8;
constexpr u64 RootAvatar = 0x30;                 // SystemRoot._avatar (PlayerAvatar)
constexpr u64 RootSceneStack = 0x58;             // SystemRoot._sceneStack (SceneStack)
constexpr u64 SceneStackList = 0x40;             // SceneStack._sceneStack (List<>): 1 outdoors, 2+ in a house or realm
constexpr u64 ListSize = 0x18;
constexpr u64 AvatarTransform = 0x70;            // PlayerAvatar.<transform>k__BackingField
constexpr u64 AvatarArea = 0x240;                // PlayerAvatar.currentVillageAreaType (Nullable)
constexpr u64 ObjectNative = 0x10;               // UnityEngine.Object.m_CachedPtr
constexpr u64 TransformHierarchy = 0x28, TransformIndex = 0x30;
constexpr u64 HierarchyLocal = 0x18, HierarchyParents = 0x20;
constexpr u64 LocalStride = 48;                  // float4 position, float4 rotation (x, y, z, w), float4 scale
} // namespace off

// World (x, z) to map units, measured against the menu's own marker at three places.
constexpr double MapScale = 1350.0 / 98.0, MapOffX = 36.50, MapOffY = -101.53;

struct Pose {
    bool found = false;   // the player exists (a save is loaded)
    bool has_area = false;
    int scenes = 0;       // scenes on the game's stack: 1 out in the valley, more indoors or in a realm
    int area = -1;
    double x = 0, y = 0, z = 0;
    double heading = 0;   // clockwise degrees from map-up (+z)
};

// Reads the player through the host. False when any link is missing (title screen, loading).
bool ReadPose(const EdenDsmodHostApi& h, Pose& out, const char** why = nullptr);

class Reader {
public:
    // `art` (may be null) gives the area names and the area under a map position; it must
    // outlive the reader.
    explicit Reader(const Art* art = nullptr) : art_{art} {}
    void Sample(const EdenDsmodHostApi& h);

private:
    const Art* art_;
    // The host clears what was published every tick: the last reading is sent again each time,
    // while the game's memory is read at most ten times a second.
    std::chrono::steady_clock::time_point next_{};
    const char* last_why_ = nullptr;
    bool ready_ = false, on_ = false;
    double mx_ = 0, my_ = 0, heading_ = 0;
    // The arrow follows the direction of travel: the avatar's own rotation does not track where the
    // character faces once it has moved. Until the first step it uses that rotation (right on load).
    bool have_anchor_ = false, moved_ = false;
    double ax_ = 0, az_ = 0;
    const char* area_ = "Dreamlight Valley";
    const char* why_ = "class";
};
} // namespace ddv
