// SPDX-FileCopyrightText: Copyright 2026 dhjohn0
// SPDX-License-Identifier: GPL-3.0-or-later
//
// Metroid Prime Remastered v1.0.0 companion for Eden Duo.
// This module embeds no game assets. It reads only the player's own RomFS and live guest memory.

#include <algorithm>
#include <array>
#include <atomic>
#include <chrono>
#include <cctype>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <functional>
#include <map>
#include <mutex>
#include <memory>
#include <numeric>
#include <span>
#include <string>
#include <string_view>
#include <thread>
#include <unordered_map>
#include <unordered_set>
#include <vector>

#include "bc_decoder.h"
#include "core/mods/modules/dsmod_module_sdk.h"

namespace {
using namespace dsmod_sdk::int_types;

constexpr u64 kTitleId = 0x010012101468C000ULL;
constexpr char kBuildId[] = "67C9CA1428222752F951021464A7B3597EB98FEC000000000000000000000000";
constexpr u32 kEnergyTankItem = 24;
constexpr u32 kChargeBeamItem = 10;

constexpr bool IsMajorPickup(u32 item) {
    // MP1 item kinds. Morph Ball uses its existing ownership and marker path.
    return (item >= 1 && item <= 3) ||    // Ice, Wave, and Plasma Beams
           item == 6 ||                   // Morph Ball Bombs
           (item >= 8 && item <= 15) ||   // Combos, visors, Charge, Grapple, Space Jump
           item == 18 || item == 19 ||   // Boost Ball and Spider Ball
           (item >= 21 && item <= 23) ||  // Suit upgrades
           item == 28 ||                 // Wavebuster
           (item >= 29 && item <= 40);   // Chozo artifacts
}
constexpr u64 kGameStateGlobal = 0x459cc70;
constexpr u64 kScanCatalogGlobal = 0x459cc78;
constexpr std::size_t kMissingLogEntry = static_cast<std::size_t>(-1);
// Exact-build symbols independently recovered from the v1.0.0 main NSO.
// CGameArchitectureSupport owns the live CIOWinManager. Gameplay-derived
// CStateManagerIOWin objects retain the active CStateManager at +0x20.
constexpr u64 kGameArchitectureSupport = 0x45787d0;
constexpr u64 kIoWinManager = 0x40;
constexpr u64 kStateManagerGameLogic = 0x4e0150;
// The game-logic identity below is the hardware-proven value used by the stable
// player scanner. IOWin vtables use a distinct runtime-relative symbol mapping;
// do not generalize that mapping across sections.
constexpr u64 kGameLogicVtable = 0x20e7380; // hardware-proven _ZTV25CStateManagerGameLogicMP1 + 0x10
constexpr u64 kGamePreloadIoWinVtable = 0x20a0128;
constexpr u64 kGameIoWinVtable = 0x20f6298; // _ZTV13CGameIOWinMP1 + 0x10
constexpr u64 kStateManagerContainer = 0x459de10; // fixed CCameraManagerMP1 storage
constexpr u64 kBallCameraVtable = 0x20e9b98;
constexpr std::size_t kPakReadLimit = 8 * 1024 * 1024;
constexpr std::size_t kAssetReadLimit = 64 * 1024 * 1024;
constexpr std::size_t kScanChunk = 1024 * 1024;
constexpr u64 kPlayerPriorityBegin = 0xB2000000;
constexpr u64 kPlayerPriorityEnd = 0xB9000000;
constexpr u32 kPriorityScanRetries = 1;
constexpr u32 kFullScanRetries = 2;
constexpr std::size_t kPage = 4096;

const char* const kPakPaths[] = {
#include "mpr_pak_paths.inc"
};

using Id = std::array<u8, 16>;

constexpr char kSelectorIconPrefix[] = "module:mpr:selector-icon/";
constexpr u32 kSelectorIconSize = 64;
struct SelectorIconCrop {
    std::string_view key;
    u32 left, top, right, bottom;
    bool beam;
};
// The pixel bounds come from FRME_BaseHud's eight icon quads on the DPAD_Menus atlas.
constexpr std::array kSelectorIconCrops{
    SelectorIconCrop{"visor-combat", 429, 64, 492, 128, false},
    SelectorIconCrop{"visor-scan", 428, 192, 491, 256, false},
    SelectorIconCrop{"visor-thermal", 429, 1, 492, 64, false},
    SelectorIconCrop{"visor-xray", 428, 129, 492, 193, false},
    SelectorIconCrop{"beam-power", 328, 129, 410, 192, true},
    SelectorIconCrop{"beam-wave", 328, 193, 410, 256, true},
    SelectorIconCrop{"beam-ice", 331, 0, 412, 63, true},
    SelectorIconCrop{"beam-plasma", 328, 64, 412, 127, true},
};

constexpr char kAmmoIconPrefix[] = "module:mpr:ammo-icon/";
struct AmmoIconCrop {
    std::string_view key;
    Id atlas;
    u32 atlas_width, atlas_height;
    u32 x, y, width, height;
};
// CombatVisor and Morphball texture regions traced from the HUD models.
// The missile crop isolates the projectile from its surrounding gauge and arrow.
constexpr std::array kAmmoIconCrops{
    AmmoIconCrop{"missile", {0xfe, 0xd7, 0xe2, 0xf3, 0x15, 0x84, 0x34, 0x45,
                             0x9d, 0x6a, 0x21, 0xcc, 0x4d, 0xab, 0x4b, 0xf7},
                 2048, 2048, 1816, 1360, 128, 172},
    AmmoIconCrop{"power-bomb", {0x66, 0xae, 0xe5, 0xe6, 0x2a, 0x08, 0x06, 0x46,
                                0x84, 0x92, 0x13, 0x23, 0x7b, 0x6f, 0x6f, 0x17},
                 1024, 256, 60, 60, 140, 140},
};

struct IdHash {
    std::size_t operator()(const Id& id) const noexcept {
        return static_cast<std::size_t>(dsmod_sdk::Fnv1a64(id.data(), id.size()));
    }
};

struct Room {
    Id id{};
    std::string path;
    std::string name;
    u32 reader_version{};
    u32 writer_version{};
    u64 offset{};
    u64 decompressed_size{};
    u64 stored_size{};
};

struct PlayerRoute {
    u64 logic{};
    u64 player{};
    std::array<float, 12> matrix{};
    u32 changes{};
    u32 navigation_changes{};
    u32 failures{};
    u32 stable_samples{};
    u32 control_flags{};
    u32 morph_state{};
    bool changed_now{};
    bool has_matrix{};
};

struct CmapAsset {
    Id id{};
    std::string path;
    u32 reader_version{};
    u32 writer_version{};
    u64 offset{};
    u64 decompressed_size{};
    u64 stored_size{};
};

struct LogEntry {
    Id scan_id{};
    std::string title;
    std::string body;
    u32 category{};
};

struct InventoryItem {
    u32 id;
    const char* name;
};

// CPlayerStateMP1 item IDs from PrimeRecomp's play log.
constexpr InventoryItem kArmCannon[] = {
    {0, "Power Beam"}, {1, "Ice Beam"}, {2, "Wave Beam"}, {3, "Plasma Beam"},
    {10, "Charge Beam"}, {4, "Missiles"}, {11, "Super Missile"},
    {14, "Ice Spreader"}, {28, "Wavebuster"}, {8, "Flamethrower"}};
constexpr InventoryItem kMorphBall[] = {
    {16, "Morph Ball"}, {18, "Boost Ball"}, {19, "Spider Ball"},
    {6, "Morph Ball Bombs"}, {7, "Power Bombs"}};
constexpr InventoryItem kSuits[] = {
    {20, "Power Suit"}, {22, "Varia Suit"}, {21, "Gravity Suit"},
    {23, "Phazon Suit"}, {24, "Energy Tanks"}};
constexpr InventoryItem kVisors[] = {
    {17, "Combat Visor"}, {5, "Scan Visor"}, {13, "X-Ray Visor"}, {9, "Thermal Visor"}};
constexpr InventoryItem kMovement[] = {{15, "Space Jump Boots"}, {12, "Grapple Beam"}};
constexpr InventoryItem kArtifacts[] = {
    {29, "Artifact of Truth"}, {30, "Artifact of Strength"}, {31, "Artifact of Elder"},
    {32, "Artifact of Wild"}, {33, "Artifact of Lifegiver"}, {34, "Artifact of Warrior"},
    {35, "Artifact of Chozo"}, {36, "Artifact of Nature"}, {37, "Artifact of Sun"},
    {38, "Artifact of World"}, {39, "Artifact of Spirit"}, {40, "Artifact of Newborn"}};
constexpr std::array<std::span<const InventoryItem>, 6> kInventoryCategories{
    kArmCannon, kMorphBall, kSuits, kVisors, kMovement, kArtifacts};
// Named CStringTableMPT labels used by the v1.0.0 Inventory screen.
constexpr std::array<std::string_view, 29> kInventoryDescriptionNames{
    "PowerBeam", "IceBeam", "WaveBeam", "PlasmaBeam", "MissileLauncher",
    "ScanVisor", "Bomb", "PowerBomb", "PlasmaBeamCombo", "ThermoVisor",
    "ChargeBeam", "PowerBeamCombo", "GrappleBeam", "XRayVisor", "IceBeamCombo",
    "SpaceJumpBoots", "MorphBall", "CombatVisor", "BoostBall", "SpiderBall",
    "PowerSuit", "GravitySuit", "VariaSuit", "PhazonSuit", "EnergyTank",
    "", "", "", "WaveBeamCombo"};
constexpr std::string_view kInventoryTextPrefix = "[500EC6A0]_";
constexpr std::string_view kReaderPunctuation = "'\"!?();&[]";
constexpr std::array<std::array<u8, 5>, kReaderPunctuation.size()> kReaderGlyphs{{
    {2,2,0,0,0}, {5,5,0,0,0}, {2,2,2,0,2}, {7,1,2,0,2},
    {1,2,2,2,1}, {4,2,2,2,4}, {0,2,0,2,4}, {2,5,2,5,3},
    {3,2,2,2,3}, {6,2,2,2,6}}};
constexpr std::string_view kReaderPunctuationSource = "module:mpr:reader/punctuation/";

std::string_view InventoryPrompt(u16 glyph) {
    switch (glyph) {
    case 0xcd05: return "(L/B)";
    case 0xcd06: return "(R)";
    case 0xcd07: return "(X) + (Up)";
    case 0xcd08: return "(X) + (Down)";
    case 0xcd09: return "(X) + (Right)";
    case 0xcd0a: return "(X) + (Left)";
    case 0xcd0b: return "(ZL)";
    case 0xcd0c: return "(L/ZL)";
    case 0xcd0e: return "(Left)";
    case 0xcd0f: return "(Down)";
    case 0xcd10: return "(Right)";
    case 0xcd11: return "(Up)";
    case 0xcd12: return "(ZL)";
    case 0xcd13:
    case 0xcd14: return "(Y)";
    case 0xcd17: return "(Start)";
    case 0xcd2d: return "(SCAN)";
    case 0xcd30: return "(ZR/A)";
    case 0xcd31: return "(L/B)";
    case 0xcd37:
    case 0xcd38: return {}; // Door types, not controller inputs.
    case 0xcd3a: return "(Scan Target)";
    case 0xcd3b: return "(Critical Scan Target)";
    default: return "(Button)";
    }
}

struct Vec3 { float x{}, y{}, z{}; };

struct MapIconAsset {
    u32 type;
    Id id;
};
constexpr MapIconAsset kMapIcons[] = {
    {27, {0x99, 0xa9, 0xf3, 0x8d, 0x94, 0x57, 0x86, 0x42,
          0xb2, 0x8c, 0x1a, 0x9a, 0xff, 0x61, 0x87, 0xa8}}, // TXTR_MapArrowDown3
    {28, {0x8f, 0xd8, 0x5c, 0xa1, 0x2d, 0xad, 0x11, 0x4c,
          0x83, 0xd8, 0x84, 0xec, 0x66, 0x0a, 0xe5, 0x99}}, // TXTR_MapArrowUp3
    {29, {0xb2, 0x51, 0x48, 0xc2, 0x8f, 0xc6, 0x74, 0x4c,
          0x81, 0xa3, 0x60, 0x29, 0x8b, 0xda, 0xb7, 0x8d}}, // TXTR_MapArrowDown1
    {30, {0xf7, 0xe4, 0x3b, 0x0b, 0xdd, 0x07, 0x12, 0x48,
          0xa6, 0x53, 0x9a, 0xcc, 0xb4, 0x94, 0x9a, 0x35}}, // TXTR_MapArrowUp1
    {31, {0x3c, 0x2d, 0x92, 0x95, 0x55, 0x13, 0x4c, 0x4f,
          0x83, 0x1d, 0x5c, 0x01, 0x70, 0x1f, 0xf0, 0x63}}, // TXTR_MapArrowDown2
    {32, {0x8d, 0x65, 0x6d, 0x00, 0xbf, 0xcd, 0x59, 0x48,
          0xbd, 0xc0, 0x08, 0xad, 0xe6, 0xb1, 0x12, 0xbd}}, // TXTR_MapArrowUp2
    {33, {0xd1, 0x7b, 0x44, 0x95, 0xe9, 0x96, 0x99, 0x4d,
          0xb9, 0xc2, 0x37, 0xcf, 0x6a, 0xb8, 0x9d, 0x62}}, // TXTR_IconE
    {34, {0x1a, 0x53, 0x37, 0x77, 0x3a, 0x40, 0xd8, 0x49,
          0xbf, 0x18, 0x1b, 0x91, 0x09, 0x36, 0x9d, 0x3d}}, // TXTR_IconS
    {37, {0x7c, 0x3a, 0xd2, 0xd5, 0xf2, 0x34, 0xed, 0x4c,
          0xa3, 0x77, 0x2e, 0xc2, 0x1a, 0x2c, 0xd0, 0xaf}}, // TXTR_IconM
};
constexpr u32 kMapIconSize = 36;
constexpr u32 kMapIconScale = 2;
constexpr u32 kMapIconDrawSize = kMapIconSize * kMapIconScale;
struct MapIconMarker {
    Vec3 position;
    std::size_t icon;
    u32 visibility;
};
using MapIconPixels = std::array<std::vector<u8>, std::size(kMapIcons)>;

struct Tri { u32 a{}, b{}, c{}; };
constexpr u32 kMapWidth = 800, kMapHeight = 838;
constexpr s64 kDefaultMapFps = 15;
constexpr float kMapQuarterTurn = 1.57079632679f;
constexpr float kMapForwardScale = .58f, kMapVerticalScale = .90f;
struct Mesh {
    std::vector<Vec3> vertices;
    std::vector<Tri> triangles;
    std::vector<int8_t> wall_inward;
    std::vector<bool> supported_floor;
    std::array<float, 12> transform{1,0,0,0, 0,1,0,0, 0,0,1,0};
    Vec3 offset{};
    Vec3 map_center{};
    float map_scale{1.f};
};

void PrepareMapView(Mesh& mesh) {
    if (mesh.vertices.empty()) return;
    Vec3 low{1e30f, 1e30f, 1e30f}, high{-1e30f, -1e30f, -1e30f};
    for (const auto& v : mesh.vertices) {
        low = {std::min(low.x, v.x), std::min(low.y, v.y), std::min(low.z, v.z)};
        high = {std::max(high.x, v.x), std::max(high.y, v.y), std::max(high.z, v.z)};
    }
    mesh.map_center = {(low.x + high.x) * .5f, (low.y + high.y) * .5f,
                       (low.z + high.z) * .5f};
    float radius = 1.f;
    for (const auto& v : mesh.vertices) {
        radius = std::max(radius,
            std::hypot(v.x - mesh.map_center.x, v.z - mesh.map_center.z));
    }
    // Rotation-invariant extents keep the zoom steady while turning.
    const float half_height = kMapForwardScale * radius + .45f * (high.y - low.y);
    mesh.map_scale = std::min((kMapWidth - 80.f) / (2.f * radius),
        (kMapHeight - 60.f) / (2.f * std::max(1.f, half_height)));
}

bool MapMovedOnePixel(const Vec3& position, const Vec3& previous, float heading, float scale) {
    const float dx = position.x - previous.x;
    const float dy = position.y - previous.y;
    const float dz = position.z - previous.z;
    if (dx == 0.f && dy == 0.f && dz == 0.f) return false;
    const float yaw = kMapQuarterTurn - heading;
    const float c = std::cos(yaw), s = std::sin(yaw);
    const float x = (-s * dx + c * dz) * scale;
    const float y = (-(c * dx + s * dz) * kMapForwardScale - dy * kMapVerticalScale) * scale;
    return x * x + y * y >= 1.f;
}

float LiveToMapYOffset(std::string_view world) {
    // The Mines connector and Save Station A anchors are 200 units above their
    // live heights. Checking that translation against the elevator, connector,
    // Main Plaza and save-station frame bounds brings all four into the viewport.
    return world == "Phazon Mines" ? 200.f : 0.f;
}

bool HasSurfaceBelow(const Mesh& room, float x, float y, float z) {
    for (const auto& t : room.triangles) {
        if (t.a >= room.vertices.size() || t.b >= room.vertices.size() ||
            t.c >= room.vertices.size()) continue;
        const auto& a = room.vertices[t.a];
        const auto& b = room.vertices[t.b];
        const auto& c = room.vertices[t.c];
        const float bx = b.x - a.x, bz = b.z - a.z;
        const float cx = c.x - a.x, cz = c.z - a.z;
        const float determinant = bx * cz - bz * cx;
        if (std::abs(determinant) < .001f) continue;
        const float u = ((x - a.x) * cz - (z - a.z) * cx) / determinant;
        const float v = (bx * (z - a.z) - bz * (x - a.x)) / determinant;
        if (u < 0.f || v < 0.f || u + v > 1.f) continue;
        const float height = a.y + u * (b.y - a.y) + v * (c.y - a.y);
        if (height < y - .05f) return true;
    }
    return false;
}

struct AreaMesh {
    Id id{};
    std::string name;
    std::string world;
    std::shared_ptr<Mesh> mesh;
    std::optional<float> catalog_map_y_offset;
};

float RoomMapYOffset(const AreaMesh& area, float player_y) {
    if (area.catalog_map_y_offset) return *area.catalog_map_y_offset;
    const float offset = LiveToMapYOffset(area.world);
    if (offset == 0.f || !area.mesh) return 0.f;
    // The Mines automap uses different height origins on different levels.
    // Select the closer known origin against this room's authored anchor.
    const float delta = area.mesh->transform[7] - player_y;
    return std::abs(delta - offset) < std::abs(delta) ? offset : 0.f;
}

struct DoorMarker {
    std::size_t area_a{};
    std::size_t area_b{};
    Vec3 position{};
    Vec3 tangent{};
    u32 samples{};
    bool exact{};
    std::array<Vec3, 4> corners{};
    Vec3 local_position{};
    u32 map_type{};
    u32 map_visibility{};
    bool visited{};
    Id live_id{};
    bool authoritative{};
    bool visible{true};
};

struct LinkedDoorRect {
    std::string room;
    std::array<Vec3, 4> corners{};
    u32 door_instance{};
    Id map_id{};
    u32 map_type{3};
    u32 map_visibility{3};
    bool map_info_valid{};
};

struct DockLink {
    u16 entry{};
    std::string world;
    Vec3 area_a{};
    Vec3 area_b{};
};

struct DockStats {
    u32 rooms_read{};
    u32 dock_chunks{};
    u32 entries{};
    u32 entity_positions{};
    std::array<u32, 4> room_id_matches{};
};

using OutlineSegments = std::vector<std::pair<Vec3, Vec3>>;
struct AuthoredSurface {
    std::vector<Vec3> vertices;
    std::array<std::vector<Tri>, 2> triangles;
    std::array<std::vector<Vec3>, 2> normals;
};
using RoomSurfaces = std::unordered_map<u32, std::shared_ptr<const AuthoredSurface>>;
using RoomOutlines = std::unordered_map<u32, std::shared_ptr<const OutlineSegments>>;

struct CmapResult {
    std::unordered_map<Id, RoomOutlines, IdHash> outlines;
    std::unordered_map<Id, RoomSurfaces, IdHash> surfaces;
    std::string state{"No CMAP asset was found."};
    std::string location;
    std::string name;
    std::string areas;
    u32 area_count{};
    u64 plain_size{};
    u64 parsed_size{};
    u64 trailing_size{};
    std::string trailing_hex;
    u32 room_matches{};
    u32 collision_records{};
    u64 vertex_count{};
    u64 triangle_count{};
    std::string matched_rooms;
    std::shared_ptr<Mesh> landing_mesh;
    std::vector<AreaMesh> meshes;
    bool valid{};
};

struct CollisionStats {
    u64 vertices{};
    u64 triangles{};
};

std::string WorldName(const std::string& folder) {
    static const std::unordered_map<std::string, std::string> names{
        {"!Intro_Master", "Frigate Orpheon"}, {"!Over_Master", "Tallon Overworld"},
        {"!RuinsWorld", "Chozo Ruins"}, {"!IceWorld", "Phendrana Drifts"},
        {"!Mines_Master", "Phazon Mines"}, {"!Lava_Master", "Magmoor Caverns"},
        {"!Crater_Master", "Impact Crater"}, {"end_cinema", "Ending"},
    };
    const auto it = names.find(folder);
    return it == names.end() ? folder : it->second;
}

std::string WorldFromRoomName(const std::string& name) {
    const auto separator = name.find(" / ");
    return separator == std::string::npos ? std::string{} : name.substr(0, separator);
}

std::string ElevatorDestinationWorld(const std::string& name,
                                     const std::string& current_world) {
    // Remastered's decoded elevator room stems encode both endpoints, but their
    // order is not uniform: `over_elev_ruins`, `elev_over`, and the exceptional
    // `crater_over_elev` all occur. Parse exact underscore-delimited world tokens
    // and choose the one that is not the current world instead of depending on a
    // particular side of `elev`. Ambiguous or unlabelled rooms produce no hint.
    const auto separator = name.find(" / ");
    std::string stem = separator == std::string::npos
        ? name : name.substr(separator + 3);
    std::transform(stem.begin(), stem.end(), stem.begin(),
                   [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    const std::string padded = "_" + stem + "_";
    if (padded.find("_elev_") == std::string::npos)
        return {};
    struct WorldToken { const char* token; const char* world; };
    static constexpr std::array<WorldToken, 6> tokens{{
        {"over", "Tallon Overworld"}, {"ruins", "Chozo Ruins"},
        {"lava", "Magmoor Caverns"}, {"ice", "Phendrana Drifts"},
        {"mines", "Phazon Mines"}, {"crater", "Impact Crater"},
    }};
    std::string destination;
    for (const auto& candidate : tokens) {
        const std::string needle = "_" + std::string(candidate.token) + "_";
        if (padded.find(needle) == std::string::npos ||
            current_world == candidate.world)
            continue;
        if (!destination.empty() && destination != candidate.world)
            return {};
        destination = candidate.world;
    }
    return destination;
}

std::string RoomName(const std::string& path) {
    const auto slash = path.find_last_of('/');
    const auto file = slash == std::string::npos ? path : path.substr(slash + 1);
    const auto stem = file.size() > 4 ? file.substr(0, file.size() - 4) : file;
    if (slash == std::string::npos)
        return stem;
    const auto parent_slash = path.find_last_of('/', slash - 1);
    const auto folder = path.substr(parent_slash == std::string::npos ? 0 : parent_slash + 1,
                                    slash - (parent_slash == std::string::npos ? 0 : parent_slash + 1));
    return folder == "MP1" ? stem : WorldName(folder) + " / " + stem;
}

std::string HexId(const Id& id) {
    char out[33]{};
    for (std::size_t i = 0; i < id.size(); ++i)
        std::snprintf(out + i * 2, 3, "%02x", id[i]);
    return out;
}

bool IsZero(const Id& id) {
    static constexpr Id zero{};
    return id == zero;
}

float LeF32(const u8* data) {
    const u32 bits = dsmod_sdk::Le32(data);
    float value = 0.f;
    std::memcpy(&value, &bits, sizeof(value));
    return value;
}

class Companion {
public:
    explicit Companion(const EdenDsmodHostApi& host) : host_(host), scan_buffer_(kScanChunk) {
        TryLoadSelectorIcons();
        worker_ = std::thread([this] { BuildCatalog(); });
    }

    ~Companion() {
        stop_.store(true, std::memory_order_relaxed);
        if (worker_.joinable())
            worker_.join();
    }

    void Sample(const EdenDsmodHostApi& host) {
        const auto menu_clock = std::chrono::duration_cast<std::chrono::milliseconds>(
            std::chrono::steady_clock::now().time_since_epoch());
        host.publish_i64(host.userdata, "menu.clock_ms", menu_clock.count());
        u64 gs = 0, state = 0;
        float energy = 0.f;
        u32 tanks = 0;
        const bool ready = host.main_base &&
            GuestRead(host, host.main_base + kGameStateGlobal, &gs, sizeof(gs)) && gs &&
            GuestRead(host, gs + 0x20, &state, sizeof(state)) && state &&
            GuestRead(host, state + 0x0c, &energy, sizeof(energy)) &&
            GuestRead(host, state + 0xf0, &tanks, sizeof(tanks)) && tanks <= 14 &&
            std::isfinite(energy) && energy >= 0.f && energy <= tanks * 100 + 99;
        const bool catalog_ready = catalog_state_.load(std::memory_order_acquire) == 2;
        if (catalog_ready)
            ScanHeap(host, ready ? gs : 0, ready ? state : 0);
        u32 beam = 0;
        if (ready)
            GuestRead(host, state + 0x08, &beam, sizeof(beam));
        selector_slide_.Publish(host, menu_clock, beam);
        // CSamusHudMP1::UpdateEnergy rounds up before splitting energy into tanks.
        const u32 whole_energy = ready ? static_cast<u32>(std::ceil(energy)) : 0;
        host.publish_i64(host.userdata, "energy_current_tank", whole_energy % 100);
        host.publish_i64(host.userdata, "energy_tank_max", 99);
        for (u32 i = 1; i <= 14; ++i) {
            char owned[32]{}, filled[32]{};
            std::snprintf(owned, sizeof owned, "tank_owned_%u", i);
            std::snprintf(filled, sizeof filled, "tank_full_%u", i);
            host.publish_i64(host.userdata, owned, ready && tanks >= i);
            host.publish_i64(host.userdata, filled, ready && whole_energy / 100 >= i);
        }
        if (catalog_ready) {
            UpdateNativeLogOrder(host);
            UpdateLogBookCollection(host);
            UpdateTargetLog(host);
        }
        Publish(host, ready ? state : 0);
    }

    bool OnAction(std::string_view action, s64 argument) {
        std::lock_guard lock(mutex_);
        if (action == "inventory_category") {
            if (argument < 1 || static_cast<u64>(argument) > kInventoryCategories.size())
                return false;
            inventory_category_ = static_cast<std::size_t>(argument - 1);
            inventory_selection_ = 0;
            ++inventory_revision_;
            return true;
        }
        if (action == "inventory_select") {
            if (argument < 0 ||
                static_cast<u64>(argument) >= kInventoryCategories[inventory_category_].size())
                return false;
            inventory_selection_ = static_cast<std::size_t>(argument);
            ++inventory_revision_;
            return true;
        }
        if (action == "log_category") {
            if (argument < 1 || argument > 5) return false;
            log_category_ = static_cast<u32>(argument);
            log_selection_ = 0;
            ++log_article_revision_;
            FilterLogCategory();
            return true;
        }
        if (action == "log_select") {
            if (argument < 0 || static_cast<u64>(argument) >= log_category_indices_.size())
                return false;
            log_selection_ = static_cast<std::size_t>(argument);
            ++log_article_revision_;
            return true;
        }
        return false;
    }

    bool LoadImage(const char* key, void* receiver, EdenDsmodImageSink sink) const {
        if (!key || !sink) return false;
        const std::string_view source{key};
        if (source.starts_with(kAmmoIconPrefix)) {
            const auto name = source.substr(sizeof(kAmmoIconPrefix) - 1);
            const auto crop = std::ranges::find(kAmmoIconCrops, name, &AmmoIconCrop::key);
            if (crop == kAmmoIconCrops.end())
                return false;
            std::scoped_lock lock{selector_icon_mutex_};
            auto& pixels = ammo_icons_[crop - kAmmoIconCrops.begin()];
            if (pixels.empty()) {
                std::vector<u8> tiled;
                if (!ReadHudAtlasMip(crop->atlas, crop->atlas_width, crop->atlas_height, tiled))
                    return false;
                pixels = DecodeHudRegion(tiled, crop->atlas_width, crop->atlas_height,
                                         crop->x, crop->y, crop->width, crop->height);
                const bool missile = name == "missile";
                const auto coverage = [](int value, int low, int high) {
                    const int span = high - low;
                    return ((std::clamp(value, low, high) - low) * 255 + span / 2) / span;
                };
                for (std::size_t i = 0; i < pixels.size(); i += 4) {
                    int alpha = missile ? coverage(pixels[i + 3], 65, 175)
                                        : coverage(pixels[i + 3], 55, 185);
                    if (!missile) {
                        // The Power Bomb atlas puts the seams in RGB, with nearly opaque alpha.
                        const int luma = (54 * pixels[i] + 183 * pixels[i + 1] +
                                          19 * pixels[i + 2] + 128) / 256;
                        alpha = (alpha * coverage(luma, 120, 188) + 127) / 255;
                    }
                    pixels[i] = pixels[i + 1] = pixels[i + 2] = 255;
                    pixels[i + 3] = static_cast<u8>(alpha);
                }
            }
            sink(receiver, crop->width, crop->height, pixels.data(), pixels.size());
            return true;
        }
        if (source.starts_with(kSelectorIconPrefix)) {
            const auto name = source.substr(sizeof(kSelectorIconPrefix) - 1);
            const auto crop = std::ranges::find(kSelectorIconCrops, name, &SelectorIconCrop::key);
            if (crop == kSelectorIconCrops.end())
                return false;
            std::scoped_lock lock{selector_icon_mutex_};
            if (!TryLoadSelectorIcons())
                return false;
            const auto& pixels = selector_icons_[crop - kSelectorIconCrops.begin()];
            sink(receiver, kSelectorIconSize, kSelectorIconSize, pixels.data(), pixels.size());
            return true;
        }
        constexpr std::string_view seam_prefix = "module:mpr:selector-seam/";
        if (source.starts_with(seam_prefix)) {
            const auto variant = source.substr(seam_prefix.size());
            if (variant.size() != 3 || variant[0] < '1' || variant[0] > '3' ||
                variant[1] < '1' || variant[1] > '9' ||
                (variant[2] != 'l' && variant[2] != 'r'))
                return false;
            constexpr u32 width = 80, height = 1080;
            constexpr std::array<std::array<u8, 3>, 3> colors{{
                {255, 255, 255}, {212, 148, 255}, {255, 132, 107},
            }};
            const bool left = variant[2] == 'l';
            const auto& color = colors[variant[0] - '1'];
            const int gap = variant[1] - '0';
            // The inner edge stays with the center housing. The outer edge follows its panel.
            const int first = left ? -gap : 0;
            const int last = first + gap - 1;
            std::vector<u8> pixels(std::size_t(width) * height * 4);
            for (int y = 0; y < int(height); ++y) {
                // Match the different diagonal heights of the closed visor and beam seams.
                const int center = left ? 17 + std::clamp(y - 515, 0, 48)
                                        : 65 - std::clamp(y - 304, 0, 48);
                for (int dx = first; dx <= last; ++dx) {
                    const auto pixel = (std::size_t(y) * width + center + dx) * 4;
                    for (std::size_t channel = 0; channel < color.size(); ++channel) {
                        pixels[pixel + channel] = static_cast<u8>(
                            color[channel] *
                            (100 - std::abs(2 * dx - first - last) * 5) / 100);
                    }
                    pixels[pixel + 3] = 255;
                }
            }
            sink(receiver, width, height, pixels.data(), pixels.size());
            return true;
        }
        if (source.starts_with(kReaderPunctuationSource)) {
            const auto encoded = source.substr(kReaderPunctuationSource.size());
            constexpr u32 width = 448, height = 20, scale = 4;
            if (encoded.size() > width / 16) return false;
            std::array<u8, width * height * 4> pixels{};
            for (std::size_t column = 0; column < encoded.size(); ++column) {
                const auto glyph = static_cast<unsigned>(encoded[column] - 'a');
                if (glyph >= kReaderGlyphs.size()) continue;
                for (u32 y = 0; y < height; ++y) {
                    for (u32 x = 0; x < 3 * scale; ++x) {
                        if (!(kReaderGlyphs[glyph][y / scale] & (4u >> (x / scale)))) continue;
                        const auto offset = (y * width + column * 16 + x) * 4;
                        std::fill_n(pixels.data() + offset, 4, u8{255});
                    }
                }
            }
            sink(receiver, width, height, pixels.data(), pixels.size());
            return true;
        }
        if (source == "module:mpr:log/unknown" || source == "module:mpr:log/unknown-selected") {
            // The runtime's built-in font has no question-mark glyph.
            constexpr u32 width = 92, height = 20, scale = 4;
            constexpr std::array<u8, 5> glyph{7, 1, 2, 0, 2};
            std::array<u8, width * height * 4> pixels{};
            const bool selected = source.ends_with("-selected");
            for (u32 y = 0; y < height; ++y) {
                for (u32 x = 0; x < width; ++x) {
                    const u32 column = (x / scale) % 4;
                    if (column >= 3 || !(glyph[y / scale] & (4 >> column))) continue;
                    const auto offset = (y * width + x) * 4;
                    pixels[offset] = 255;
                    pixels[offset + 1] = selected ? 196 : 255;
                    pixels[offset + 2] = selected ? 119 : 255;
                    pixels[offset + 3] = 255;
                }
            }
            sink(receiver, width, height, pixels.data(), pixels.size());
            return true;
        }
        constexpr std::string_view prefix = "module:mpr:minimap/";
        if (!source.starts_with(prefix)) return false;
        const std::string_view image_key{key};
        const bool hide_pickups = image_key.ends_with("/pickups-none");
        const bool collected_only = image_key.ends_with("/pickups-collected");
        constexpr u32 width = kMapWidth, height = kMapHeight;
        if (std::string_view(key) == "module:mpr:minimap/empty") {
            std::vector<u8> pixels(std::size_t(width) * height * 4, 0);
            for (std::size_t i = 3; i < pixels.size(); i += 4)
                pixels[i] = 255;
            // Make unresolved discovery visibly different from a missing image widget.
            // This is original UI chrome; no game-owned image is embedded.
            for (u32 y = 0; y < height; ++y) {
                for (u32 x = 0; x < width; ++x) {
                    if (x >= 3 && x + 4 < width && y >= 3 && y + 4 < height)
                        continue;
                    const std::size_t at = (std::size_t(y) * width + x) * 4;
                    pixels[at] = 18;
                    pixels[at + 1] = 118;
                    pixels[at + 2] = 146;
                }
            }
            sink(receiver, width, height, pixels.data(), pixels.size());
            return true;
        }
        const auto render_started = std::chrono::steady_clock::now();
        std::shared_ptr<Mesh> mesh;
        std::shared_ptr<const OutlineSegments> authored;
        std::shared_ptr<const AuthoredSurface> authored_faces;
        struct NeighborDraw {
            std::shared_ptr<Mesh> mesh;
            std::shared_ptr<const OutlineSegments> lines;
            std::shared_ptr<const AuthoredSurface> faces;
            bool visited{};
        };
        std::vector<NeighborDraw> neighbors;
        bool have_pickup = false;
        bool pickup_collected = false;
        Vec3 pickup{};
        std::vector<std::pair<Vec3, bool>> upgrade_positions;
        std::shared_ptr<Mesh> previous_mesh;
        std::array<float, 12> player{};
        float player_yaw = 0.f;
        float live_to_map_y = 0.f;
        bool player_valid = false;
        std::vector<DoorMarker> door_markers;
        std::vector<MapIconMarker> map_icons;
        {
            std::lock_guard lock(mutex_);
            mesh = active_area_index_ < cmap_.meshes.size()
                ? cmap_.meshes[active_area_index_].mesh : nullptr;
            live_to_map_y = active_map_y_offset_;
            const auto surface_for = [&](std::size_t index) {
                const auto surface = live_surfaces_.find(index);
                return surface == live_surfaces_.end()
                    ? std::shared_ptr<const AuthoredSurface>{} : surface->second;
            };
            const auto collect_icons = [&](std::size_t index, bool visited_or_revealed) {
                if (index >= cmap_.meshes.size()) return;
                const auto room = room_map_icons_.find(cmap_.meshes[index].id);
                if (room == room_map_icons_.end()) return;
                for (const auto& marker : room->second) {
                    if (marker.visibility == 0 ||
                        (marker.visibility == 2 && visited_or_revealed) ||
                        ((marker.visibility == 1 || marker.visibility == 4) &&
                         (visited_or_revealed || neighbor_world_mapped_)))
                        map_icons.push_back(marker);
                }
            };
            collect_icons(active_area_index_, true);
            authored_faces = surface_for(active_area_index_);
            const auto outline = live_outlines_.find(active_area_index_);
            if (outline != live_outlines_.end()) authored = outline->second;
            if (neighbor_probe_area_ == active_area_index_) {
                for (const auto& [index, visited, visited_or_revealed] : neighbor_rooms_) {
                    if (index >= cmap_.meshes.size()) continue;
                    const auto lines = live_outlines_.find(index);
                    if (lines == live_outlines_.end()) continue;
                    neighbors.push_back({cmap_.meshes[index].mesh, lines->second,
                                         surface_for(index), visited});
                    collect_icons(index, visited_or_revealed);
                }
            }
            player = player_matrix_;
            player_yaw = player_heading_;
            player_valid = player_valid_;
            if (active_area_index_ == pickup_probe_room_) {
                for (const auto& marker : upgrade_positions_)
                    upgrade_positions.emplace_back(marker.position, marker.collected);
            }
            if (active_area_index_ == pickup_map_room_) {
                have_pickup = true;
                pickup = pickup_map_position_;
                pickup_collected = pickup_map_collected_;
            }
            if (previous_map_room_ < cmap_.meshes.size()) {
                previous_mesh = cmap_.meshes[previous_map_room_].mesh;
            }
            if (previous_mesh && std::none_of(neighbors.begin(), neighbors.end(),
                    [&](const NeighborDraw& n) { return n.mesh == previous_mesh; })) {
                const auto lines = live_outlines_.find(previous_map_room_);
                if (lines != live_outlines_.end()) {
                    neighbors.push_back({previous_mesh, lines->second,
                                         surface_for(previous_map_room_), true});
                    collect_icons(previous_map_room_, true);
                }
            }
            // Catalog and learned portals describe adjacency, including open drops.
            // The live automap must confirm a door before we draw its rectangle.
            for (const auto& marker : door_markers_)
                if (marker.exact && marker.authoritative && marker.visible &&
                    marker.area_a == active_area_index_)
                    door_markers.push_back(marker);
        }
        if (!mesh || mesh->vertices.empty() || mesh->triangles.empty()) return false;
        // Match the center panel above the lower navigation row on the Thor's measured
        // 1240x1080 display. Identical generation/widget dimensions avoid a second
        // scaling pass in the runtime.
        std::vector<u8> pixels(std::size_t(width) * height * 4, 0);
        // CMAP collision vertices already share the authored map coordinate frame.
        // The area transform is map metadata, not another transform to apply to
        // these vertices. Applying its translation here moved
        // Landing Site by (-348, -31, -354) a second time; the measured displacement
        // exactly accounted for the previously off-screen player marker.
        const std::vector<Vec3>& vertices = mesh->vertices;
        std::vector<float> px(vertices.size()), py(vertices.size());
        std::size_t projected_vertex_count = vertices.size();
        if (authored_faces) projected_vertex_count += authored_faces->vertices.size();
        for (const auto& neighbor : neighbors) {
            if (neighbor.faces)
                projected_vertex_count += neighbor.faces->vertices.size();
            else if (neighbor.mesh)
                projected_vertex_count += neighbor.mesh->vertices.size();
        }
        px.reserve(projected_vertex_count);
        py.reserve(projected_vertex_count);
        const float player_x = player_valid ? player[3] : 0.f;
        const float live_player_y = player_valid ? player[7] : 0.f;
        const float player_y = player_valid ? live_player_y + live_to_map_y : 0.f;
        const float player_z = player_valid ? player[11] : 0.f;
        // The game's HUD/map camera is a quarter-turn clockwise from the actor-facing
        // basis. Hardware comparison against the same live Landing Site view established
        // this fixed camera convention; it is not a guessed room transform.
        // The map camera counter-rotates the room as Samus turns. At the validated
        // ~180-degree load heading, both signs happen to produce the same image; a
        // subsequent 90-degree hardware turn exposed the incorrect direction as a
        // 180-degree disagreement with the game's map.
        const float map_yaw = kMapQuarterTurn - player_yaw;
        const float cos_yaw = std::cos(map_yaw), sin_yaw = std::sin(map_yaw);
        float min_x = 1e30f, min_y = 1e30f, max_x = -1e30f, max_y = -1e30f;
        for (std::size_t i = 0; i < vertices.size(); ++i) {
            const auto& v = vertices[i];
            // Prime's player transform and CMAP both use Y-up coordinates. Rotate the
            // horizontal X/Z plane into Samus-relative right/forward axes so Samus faces
            // the top of the lower-screen map, matching the in-game map camera.
            const float dx = v.x - player_x;
            const float dy = v.y - player_y;
            const float dz = v.z - player_z;
            px[i] = -sin_yaw * dx + cos_yaw * dz;
            const float forward = cos_yaw * dx + sin_yaw * dz;
            py[i] = -forward * kMapForwardScale - dy * kMapVerticalScale;
            min_x = std::min(min_x, px[i]); max_x = std::max(max_x, px[i]);
            min_y = std::min(min_y, py[i]); max_y = std::max(max_y, py[i]);
        }
        const Vec3 room_center = mesh->map_center;
        const float scale = mesh->map_scale;
        const float center_dx = room_center.x - player_x;
        const float center_dy = room_center.y - player_y;
        const float center_dz = room_center.z - player_z;
        const float projected_center_x = -sin_yaw * center_dx + cos_yaw * center_dz;
        const float projected_center_y =
            -(cos_yaw * center_dx + sin_yaw * center_dz) * .58f - center_dy * .90f;
        // Once the live transform is known, use Samus as the camera origin like the
        // in-game minimap. Before that, center the room so the static fallback remains
        // visible while discovery runs.
        const float camera_x = player_valid ? 0.f : projected_center_x;
        const float camera_y = player_valid ? 0.f : projected_center_y;
        auto screen = [&](u32 i) { return std::pair<int,int>{
            int((px[i] - camera_x) * scale + width * .5f),
            int((py[i] - camera_y) * scale + height * .5f)}; };
        auto world_screen = [&](const Vec3& v) {
            const float dx = v.x - player_x;
            const float dy = v.y - player_y;
            const float dz = v.z - player_z;
            const float x = -sin_yaw * dx + cos_yaw * dz;
            const float y = -(cos_yaw * dx + sin_yaw * dz) * .58f - dy * .90f;
            return std::pair<int, int>{int((x - camera_x) * scale + width * .5f),
                                       int((y - camera_y) * scale + height * .5f)};
        };
        auto dot = [&](int x, int y, u8 r, u8 g, u8 b, u8 a) {
            if (x < 0 || y < 0 || x >= int(width) || y >= int(height)) return;
            u8* p = pixels.data() + (std::size_t(y) * width + x) * 4;
            if (a >= p[3]) { p[0]=r; p[1]=g; p[2]=b; p[3]=a; }
        };
        std::vector<float> depth(std::size_t(width) * height, -1e30f);
        auto line = [&](int x0, int y0, int x1, int y1, float z0, float z1,
                        bool blue = false) {
            // The entire four-pixel stroke can miss the viewport, especially for neighbors.
            if (std::max(x0, x1) < -2 || std::min(x0, x1) > int(width) ||
                std::max(y0, y1) < -2 || std::min(y0, y1) > int(height)) return;
            const int dx=std::abs(x1-x0), sx=x0<x1?1:-1, dy=-std::abs(y1-y0), sy=y0<y1?1:-1;
            const int steps = std::max(dx, -dy);
            const float dz = steps ? (z1 - z0) / steps : 0.f;
            // Give a surface's own outline room for pixel rounding.
            const float depth_bias = 2.f / scale;
            const std::array<u8, 4> color = blue ? std::array<u8, 4>{120, 170, 199, 255}
                                                : std::array<u8, 4>{235, 169, 12, 255};
            int err=dx+dy;
            for (int step = 0;; ++step) {
                const float z = z0 + step * dz;
                const auto outline_pixel = [&](int x, int y) {
                    if (x < 0 || y < 0 || x >= int(width) || y >= int(height)) return;
                    const auto index = std::size_t(y) * width + x;
                    if (z + depth_bias >= depth[index])
                        std::memcpy(pixels.data() + index * 4, color.data(), color.size());
                };
                // Four pixels across the minor axis, centered on the existing stroke.
                for (int offset = -1; offset <= 2; ++offset) {
                    if (dx >= -dy)
                        outline_pixel(x0, y0 + offset);
                    else
                        outline_pixel(x0 + offset, y0);
                }
                if (x0==x1 && y0==y1) break;
                const int e2=2*err; if (e2>=dy) { err+=dy; x0+=sx; } if (e2<=dx) { err+=dx; y0+=sy; }
            }
        };
        // The projection looks down and forward. Keep the nearest filled surface
        // at each pixel so overlapping floors and walls draw in depth order.
        std::vector<float> vertex_depth(vertices.size());
        vertex_depth.reserve(projected_vertex_count);
        for (std::size_t i = 0; i < vertices.size(); ++i) {
            const auto& v = vertices[i];
            const float forward = cos_yaw * (v.x - player_x) +
                                  sin_yaw * (v.z - player_z);
            vertex_depth[i] = .58f * (v.y - player_y) - .90f * forward;
        }
        // Follow map yaw with a steeper light angle than the viewing angle.
        // This keeps level floors brighter than vertical walls at every heading.
        const Vec3 light_direction{-.415f * cos_yaw, .91f, -.415f * sin_yaw};
        auto fill_face = [&](const Tri& t, const Vec3& normal, bool blue) {
            const auto [ax, ay] = screen(t.a);
            const auto [bx, by] = screen(t.b);
            const auto [cx, cy] = screen(t.c);
            const float determinant = float(bx - ax) * (cy - ay) -
                                      float(by - ay) * (cx - ax);
            if (determinant == 0.f) return;
            const int left = std::max(0, std::min({ax, bx, cx}));
            const int right = std::min(int(width) - 1, std::max({ax, bx, cx}));
            const int top = std::max(0, std::min({ay, by, cy}));
            const int bottom = std::min(int(height) - 1, std::max({ay, by, cy}));
            if (left > right || top > bottom) return;
            const float du = (cy - ay) / determinant;
            const float dv = (ay - by) / determinant;
            constexpr float edge_slop = .0001f;
            const int row_span = right - left;
            const bool clip_spans = row_span >= 24;
            // Each barycentric coordinate is affine in x. Its zero crossing bounds
            // the covered interval on a row. Precompute the reciprocals per triangle.
            const std::array<double, 3> edge_steps{du, dv, -double(du) - dv};
            std::array<double, 3> inverse_steps{};
            if (clip_spans) {
                for (std::size_t i = 0; i < edge_steps.size(); ++i) {
                    if (edge_steps[i] != 0.0) inverse_steps[i] = 1.0 / edge_steps[i];
                }
            }
            const float za = vertex_depth[t.a];
            const float zb = vertex_depth[t.b] - za;
            const float zc = vertex_depth[t.c] - za;
            // Use a more saturated HUD-style orange for visited room faces.
            constexpr std::array<std::array<u8, 4>, 2> palette{{
                {205, 106, 8, 255}, {57, 98, 121, 255},
            }};
            const float facing = normal.x * light_direction.x +
                                 normal.y * light_direction.y +
                                 normal.z * light_direction.z;
            // Orient the normal toward the viewer for two-sided map faces.
            const float brightness = .56f + .44f * std::min(std::abs(facing), 1.f);
            auto color = palette[unsigned(blue)];
            for (std::size_t channel = 0; channel < 3; ++channel)
                color[channel] = static_cast<u8>(color[channel] * brightness + .5f);
            for (int y = top; y <= bottom; ++y) {
                float u = du * (left - ax) - (cx - ax) * (y - ay) / determinant;
                float v = dv * (left - ax) + (bx - ax) * (y - ay) / determinant;
                int first = 0;
                int last = row_span;
                if (clip_spans) {
                    const std::array<double, 3> edge_values{u, v, 1.0 - double(u) - v};
                    double lower = 0.0;
                    double upper = row_span;
                    bool outside = false;
                    for (std::size_t i = 0; i < edge_steps.size(); ++i) {
                        const double biased_value = edge_values[i] + edge_slop;
                        if (edge_steps[i] > 0.0) {
                            lower = std::max(lower, -biased_value * inverse_steps[i]);
                        } else if (edge_steps[i] < 0.0) {
                            upper = std::min(upper, -biased_value * inverse_steps[i]);
                        } else if (biased_value < 0.0) {
                            outside = true;
                            break;
                        }
                    }
                    if (outside || upper < -1.0 || lower > row_span + 1.0) continue;
                    // Round outwards and retain the per-pixel coverage test at the edges.
                    first = static_cast<int>(lower);
                    last = std::min(row_span, static_cast<int>(upper + 1.0));
                    if (first > last) continue;
                    u += first * du;
                    v += first * dv;
                }
                const auto row_offset = std::size_t(y) * width;
                auto* row_depth = depth.data() + row_offset;
                auto* row_pixels = pixels.data() + row_offset * 4;
                for (int x = left + first; x <= left + last; ++x, u += du, v += dv) {
                    if (u < -edge_slop || v < -edge_slop || u + v > 1.f + edge_slop)
                        continue;
                    const float z = za + u * zb + v * zc;
                    float& nearest = row_depth[x];
                    if (z <= nearest) continue;
                    nearest = z;
                    std::memcpy(row_pixels + x * 4, color.data(), color.size());
                }
            }
        };
        struct Edge { u32 a{}, b{}, count{}; Vec3 normal{}; bool crease{}; };
        std::unordered_map<u64, Edge> edges;
        struct WeldKey {
            int x{}, y{}, z{};
            bool operator==(const WeldKey&) const = default;
        };
        struct WeldHash {
            std::size_t operator()(const WeldKey& k) const noexcept {
                std::size_t h = std::hash<int>{}(k.x);
                h ^= std::hash<int>{}(k.y) + 0x9e3779b9 + (h << 6) + (h >> 2);
                h ^= std::hash<int>{}(k.z) + 0x9e3779b9 + (h << 6) + (h >> 2);
                return h;
            }
        };
        std::unordered_map<WeldKey, u32, WeldHash> welded;
        std::vector<u32> canonical;
        const bool log_components =
            !component_log_done_.exchange(true, std::memory_order_relaxed) && host_.log;
        // Authored CMAP surfaces already supply their own outline. Welding the collision
        // mesh and rebuilding its edge topology on every image was therefore pure work on
        // the normal render path; retain it only for the collision fallback and the one-time
        // component diagnostic.
        if (!authored || log_components) {
            welded.reserve(vertices.size());
            canonical.resize(vertices.size());
            for (u32 i = 0; i < vertices.size(); ++i) {
                const auto& v = vertices[i];
                const WeldKey key{int(std::lround(v.x * 1000.f)), int(std::lround(v.y * 1000.f)),
                                  int(std::lround(v.z * 1000.f))};
                canonical[i] = welded.try_emplace(key, i).first->second;
            }
        }
        // Record disconnected CMAP component dimensions once. Door symbols will only
        // be colored after a hardware comparison identifies which real components
        // correspond to the game's blue door markers.
        if (log_components) {
            std::vector<u32> parent(vertices.size());
            for (u32 i = 0; i < parent.size(); ++i) parent[i] = i;
            auto root = [&](u32 x) {
                while (parent[x] != x) {
                    parent[x] = parent[parent[x]];
                    x = parent[x];
                }
                return x;
            };
            auto unite = [&](u32 a, u32 b) {
                a = root(a); b = root(b);
                if (a != b) parent[b] = a;
            };
            for (const auto& t : mesh->triangles) {
                if (t.a >= vertices.size() || t.b >= vertices.size() || t.c >= vertices.size()) continue;
                unite(canonical[t.a], canonical[t.b]);
                unite(canonical[t.b], canonical[t.c]);
            }
            struct Component {
                u32 root{}, vertices{}, triangles{};
                Vec3 min{1e30f,1e30f,1e30f}, max{-1e30f,-1e30f,-1e30f};
            };
            std::unordered_map<u32, Component> by_root;
            for (const auto& [weld_key, vertex] : welded) {
                const u32 r = root(vertex);
                auto [it, inserted] = by_root.try_emplace(r);
                auto& c = it->second;
                if (inserted) c.root = r;
                ++c.vertices;
                const auto& v = vertices[vertex];
                c.min.x=std::min(c.min.x,v.x); c.max.x=std::max(c.max.x,v.x);
                c.min.y=std::min(c.min.y,v.y); c.max.y=std::max(c.max.y,v.y);
                c.min.z=std::min(c.min.z,v.z); c.max.z=std::max(c.max.z,v.z);
            }
            for (const auto& t : mesh->triangles) {
                if (t.a < vertices.size()) ++by_root[root(canonical[t.a])].triangles;
            }
            std::vector<Component> components;
            components.reserve(by_root.size());
            for (const auto& [r,c] : by_root) if (c.triangles >= 4) components.push_back(c);
            std::sort(components.begin(), components.end(), [](const Component& a, const Component& b) {
                if (a.triangles != b.triangles) return a.triangles < b.triangles;
                return a.vertices < b.vertices;
            });
            char summary[128]{};
            std::snprintf(summary, sizeof summary,
                          "MPR_MAP_COMPONENTS|total=%zu|reported=%zu",
                          by_root.size(), std::min<std::size_t>(components.size(), 64));
            host_.log(host_.userdata, EDEN_DSMOD_LOG_INFO, summary);
            for (std::size_t i = 0; i < components.size() && i < 64; ++i) {
                const auto& c = components[i];
                char record[256]{};
                std::snprintf(record, sizeof record,
                    "MPR_MAP_COMPONENT|i=%zu|verts=%u|tris=%u|min=%.2f,%.2f,%.2f|max=%.2f,%.2f,%.2f|span=%.2f,%.2f,%.2f",
                    i, c.vertices, c.triangles, c.min.x,c.min.y,c.min.z,c.max.x,c.max.y,c.max.z,
                    c.max.x-c.min.x,c.max.y-c.min.y,c.max.z-c.min.z);
                host_.log(host_.userdata, EDEN_DSMOD_LOG_INFO, record);
            }
        }
        auto add_edge = [&](u32 a, u32 b, const Vec3& n) {
            a = canonical[a]; b = canonical[b];
            if (a == b) return;
            const u32 lo=std::min(a,b), hi=std::max(a,b); const u64 key=(u64(lo)<<32)|hi;
            auto [it,inserted]=edges.try_emplace(key,Edge{lo,hi,1,n,false});
            if (!inserted) {
                ++it->second.count;
                const float dot=it->second.normal.x*n.x+it->second.normal.y*n.y+it->second.normal.z*n.z;
                // Keep boundaries and hard corners while suppressing mesh
                // tessellation along shallow curves and ramp transitions.
                constexpr float crease_cosine = .95106f; // 18 degrees
                if (std::abs(dot) < crease_cosine) it->second.crease=true;
            }
        };
        if (!authored) edges.reserve(mesh->triangles.size() * 3);
        // Sample the floor footprint on either side of a wall. This also
        // handles doorway recesses where the room center lies outside that wall.
        auto draw_room_faces = [&](const Mesh& room, const Vec3& center, u32 base,
                                   bool active, bool blue) {
          for (const auto& t : room.triangles) {
            if (t.a >= room.vertices.size() || t.b >= room.vertices.size() ||
                t.c >= room.vertices.size()) continue;
            const auto& a = room.vertices[t.a];
            const auto& b = room.vertices[t.b];
            const auto& c = room.vertices[t.c];
            const float ux=b.x-a.x, uy=b.y-a.y, uz=b.z-a.z, vx=c.x-a.x, vy=c.y-a.y, vz=c.z-a.z;
            Vec3 n{uy*vz-uz*vy,uz*vx-ux*vz,ux*vy-uy*vx};
            const float len=std::sqrt(n.x*n.x+n.y*n.y+n.z*n.z);
            if (len <= 1e-6f || !std::isfinite(len)) continue;
            n.x /= len; n.y /= len; n.z /= len;
            const Vec3 face_center{(a.x + b.x + c.x) / 3.f,
                                   (a.y + b.y + c.y) / 3.f,
                                   (a.z + b.z + c.z) / 3.f};
            // Collision triangles need not share a winding, even on one plane.
            // Classify horizontal faces by elevation and orient the wall normal
            // toward the room interior before deciding whether to fill it.
            // Classify the lower surface at this point rather than comparing
            // with a single room-wide height. A rising corridor can have floor
            // triangles above the midpoint of the room's bounds.
            const auto face_index = &t - room.triangles.data();
            const bool supported_floor = !room.supported_floor.empty() &&
                                         room.supported_floor[face_index];
            const bool floor = std::abs(n.y) > .55f &&
                (supported_floor || (room.triangles.size() <= 256
                    ? !HasSurfaceBelow(room, face_center.x, face_center.y, face_center.z)
                    : face_center.y <= center.y));
            // A bevel over the floor still belongs to the wall. Reserve the
            // ceiling cutout for faces within about 26 degrees of horizontal.
            const bool wall = !floor && std::abs(n.y) < .90f;
            const float facing = cos_yaw * n.x + sin_yaw * n.z;
            float inward = n.x * (center.x - face_center.x) +
                           n.z * (center.z - face_center.z);
            // On an inward-sloping upper wall, the face rises toward the
            // interior. Use that local slope on bends where the room-wide
            // center can sit on the wrong side of the corridor.
            if (wall && std::abs(n.y) > .55f)
                inward = -n.y;
            if (wall && std::abs(n.y) <= .55f && !room.wall_inward.empty()) {
                const auto side = room.wall_inward[face_index];
                if (side) inward = float(side);
            }
            // Use the same tilted viewing direction as the depth buffer.
            // A yaw-only test disagrees with the projection on slanted faces.
            const float view_facing = .58f * n.y - .90f * facing;
            if (floor || (wall && view_facing * inward >= 0.f))
                fill_face({base + t.a, base + t.b, base + t.c}, n, blue);
            if (active && !authored) {
                add_edge(t.a,t.b,n); add_edge(t.b,t.c,n); add_edge(t.c,t.a,n);
            }
          }
        };

        const auto point_depth = [&](const Vec3& p) {
            return .58f * (p.y - player_y) -
                .90f * (cos_yaw * (p.x - player_x) + sin_yaw * (p.z - player_z));
        };
        const auto draw_authored_faces = [&](const AuthoredSurface& faces, bool blue) {
            const auto base = static_cast<u32>(px.size());
            for (const auto& p : faces.vertices) {
                const float dx = p.x - player_x, dz = p.z - player_z;
                px.push_back(-sin_yaw * dx + cos_yaw * dz);
                py.push_back(-.58f * (cos_yaw * dx + sin_yaw * dz) - .90f * (p.y - player_y));
                vertex_depth.push_back(point_depth(p));
            }
            for (std::size_t type = 0; type < faces.triangles.size(); ++type) {
                for (std::size_t index = 0; index < faces.triangles[type].size(); ++index) {
                    const auto& t = faces.triangles[type][index];
                    const u32 a = base + t.a, b = base + t.b, c = base + t.c;
                    const float winding = (px[b] - px[a]) * (py[c] - py[a]) -
                                          (py[b] - py[a]) * (px[c] - px[a]);
                    if (type == 0 && winding >= 0.f) continue;
                    fill_face({a, b, c}, faces.normals[type][index], blue);
                }
            }
        };
        const auto faces_started = std::chrono::steady_clock::now();
        if (authored_faces) {
            draw_authored_faces(*authored_faces, false);
        } else {
            draw_room_faces(*mesh, room_center, 0, true, false);
        }
        for (const auto& neighbor : neighbors) {
            if (neighbor.faces) {
                draw_authored_faces(*neighbor.faces, !neighbor.visited);
                continue;
            }
            if (!neighbor.mesh || neighbor.mesh->vertices.empty()) continue;
            const auto& points = neighbor.mesh->vertices;
            const auto base = static_cast<u32>(px.size());
            Vec3 low = points.front(), high = low;
            for (const auto& p : points) {
                low = {std::min(low.x,p.x),std::min(low.y,p.y),std::min(low.z,p.z)};
                high = {std::max(high.x,p.x),std::max(high.y,p.y),std::max(high.z,p.z)};
                const float dx = p.x - player_x, dz = p.z - player_z;
                px.push_back(-sin_yaw * dx + cos_yaw * dz);
                py.push_back(-.58f * (cos_yaw * dx + sin_yaw * dz) - .90f * (p.y - player_y));
                vertex_depth.push_back(point_depth(p));
            }
            const Vec3 center{(low.x + high.x) * .5f, (low.y + high.y) * .5f,
                              (low.z + high.z) * .5f};
            draw_room_faces(*neighbor.mesh, center, base, false, !neighbor.visited);
        }
        const auto outlines_started = std::chrono::steady_clock::now();
        for (const auto& neighbor : neighbors) {
            for (const auto& [p, q] : *neighbor.lines) {
                const auto a = world_screen(p), b = world_screen(q);
                line(a.first, a.second, b.first, b.second, point_depth(p), point_depth(q),
                     !neighbor.visited);
            }
        }
        if (authored) {
            for (const auto& [p, q] : *authored) {
                const auto a = world_screen(p), b = world_screen(q);
                line(a.first, a.second, b.first, b.second, point_depth(p), point_depth(q));
            }
        } else {
            for (const auto& [key,e] : edges) {
                if (e.count!=1 && !e.crease) continue;
                const auto a = screen(e.a), b = screen(e.b);
                line(a.first, a.second, b.first, b.second, vertex_depth[e.a], vertex_depth[e.b]);
            }
        }
        const auto outlines_finished = std::chrono::steady_clock::now();
        for (const auto& marker : door_markers) {
            u8 door_r = 25, door_g = 205, door_b = 255;
            switch (marker.map_type) {
            case 1: // A visited/destroyed shield is rendered as a normal blue door.
                if (!marker.visited) {
                    door_r = 150; door_g = 158; door_b = 168;
                }
                break;
            case 2: case 7: case 8: case 13: // Ice variants
                door_r = 255; door_g = 255; door_b = 255;
                break;
            case 3: case 9: case 10: case 14: // Wave variants
                door_r = 174; door_g = 82; door_b = 255;
                break;
            case 4: case 11: case 12: case 15: // Plasma variants
                door_r = 255; door_g = 72; door_b = 42;
                break;
            default: // Blue and big-door variants use the normal door color.
                break;
            }
            // DoorMP1-linked dock corners are stored in perimeter order.
            const auto top_left = world_screen(marker.corners[0]);
            const auto top_right = world_screen(marker.corners[1]);
            const auto bottom_right = world_screen(marker.corners[2]);
            const auto bottom_left = world_screen(marker.corners[3]);
            auto door_line = [&](int x0, int y0, int x1, int y1, bool bright) {
                const int dx = std::abs(x1 - x0), sx = x0 < x1 ? 1 : -1;
                const int dy = -std::abs(y1 - y0), sy = y0 < y1 ? 1 : -1;
                int err = dx + dy;
                for (;;) {
                    dot(x0, y0, bright ? door_r : u8(door_r * .8f),
                        bright ? door_g : u8(door_g * .8f),
                        bright ? door_b : u8(door_b * .8f), 255);
                    if (x0 == x1 && y0 == y1) break;
                    const int e2 = 2 * err;
                    if (e2 >= dy) { err += dy; x0 += sx; }
                    if (e2 <= dx) { err += dx; y0 += sy; }
                }
            };
            // A door is a vertical face: interpolate between its two projected side
            // edges, then outline the world-space quadrilateral. Unlike a screen-space
            // rectangle, this shears with the same X/Z + world-up projection as the wall.
            const auto side_steps = [](const auto& a, const auto& b) {
                return std::max(std::abs(a.first - b.first), std::abs(a.second - b.second));
            };
            const int fill_steps = std::clamp(
                2 * std::max(side_steps(bottom_left, top_left),
                             side_steps(bottom_right, top_right)),
                1, 2 * int(std::max(width, height)));
            for (int i = 0; i <= fill_steps; ++i) {
                const float t = float(i) / fill_steps;
                const int lx = int(std::lround(bottom_left.first * (1.f - t) + top_left.first * t));
                const int ly = int(std::lround(bottom_left.second * (1.f - t) + top_left.second * t));
                const int rx = int(std::lround(bottom_right.first * (1.f - t) + top_right.first * t));
                const int ry = int(std::lround(bottom_right.second * (1.f - t) + top_right.second * t));
                door_line(lx, ly, rx, ry, false);
            }
            door_line(bottom_left.first, bottom_left.second,
                      bottom_right.first, bottom_right.second, true);
            door_line(bottom_right.first, bottom_right.second,
                      top_right.first, top_right.second, true);
            door_line(top_right.first, top_right.second,
                      top_left.first, top_left.second, true);
            door_line(top_left.first, top_left.second,
                      bottom_left.first, bottom_left.second, true);
        }
        int marker_x = -1, marker_y = -1;
        auto draw_pickup = [&](const Vec3& position, bool collected) {
            if (hide_pickups || (collected_only && !collected)) return;
            const auto [x, y] = world_screen({position.x, position.y + live_to_map_y, position.z});
            constexpr int radius = 9;
            for (int dy = -radius; dy <= radius; ++dy) {
                for (int dx = -radius; dx <= radius; ++dx) {
                    const int distance = dx * dx + dy * dy;
                    if (distance <= radius * radius && (collected || distance >= 6 * 6))
                        dot(x + dx, y + dy, 255, 241, 133, 255);
                }
            }
        };
        for (const auto& [position, collected] : upgrade_positions)
            draw_pickup(position, collected);
        if (have_pickup) draw_pickup(pickup, pickup_collected);
        for (const auto& marker : map_icons) {
            const auto& sprite = map_icon_pixels_[marker.icon];
            if (sprite.empty()) continue;
            const auto [cx, cy] = world_screen(marker.position);
            constexpr int size = kMapIconDrawSize;
            for (int y = std::max(0, cy - size / 2); y < std::min(int(height), cy + size / 2); ++y) {
                for (int x = std::max(0, cx - size / 2); x < std::min(int(width), cx + size / 2); ++x) {
                    const auto src = ((y - cy + size / 2) * size + x - cx + size / 2) * 4;
                    const u32 alpha = sprite[src + 3];
                    if (!alpha) continue;
                    auto* dst = pixels.data() + (std::size_t(y) * width + x) * 4;
                    const u32 under = (u32(dst[3]) * (255 - alpha) + 127) / 255;
                    const u32 out_alpha = alpha + under;
                    for (u32 c = 0; c < 3; ++c)
                        dst[c] = (u32(sprite[src + c]) * alpha + u32(dst[c]) * under + out_alpha / 2) /
                                 out_alpha;
                    dst[3] = out_alpha;
                }
            }
        }
        if (player_valid) {
            marker_x = int(width * .5f);
            marker_y = int(height * .5f);
            // The upward-pointing marker stays centered as the room rotates around the live player yaw,
            // so the marker direction remains screen-up like the HUD minimap.
            constexpr int marker_scale = 2;
            for (int row = 0; row <= 20; ++row) {
                const int half = row / 2;
                for (int x = -half; x <= half; ++x) {
                    const bool border = row == 20 || std::abs(x) == half;
                    for (int dy = 0; dy < marker_scale; ++dy)
                        for (int dx = 0; dx < marker_scale; ++dx)
                            dot(marker_x + x * marker_scale + dx,
                                marker_y + (row - 12) * marker_scale + dy,
                                border ? 10 : 81, border ? 74 : 231, border ? 47 : 123, 255);
                }
            }
        }
        const auto render_finished = std::chrono::steady_clock::now();
        sink(receiver,width,height,pixels.data(),pixels.size());
        if (host_.log) {
            const auto sink_finished = std::chrono::steady_clock::now();
            const auto micros = [](auto duration) {
                return static_cast<long long>(
                    std::chrono::duration_cast<std::chrono::microseconds>(duration).count());
            };
            char record[464]{};
            std::snprintf(record, sizeof record,
                          "MPR_MAP_FRAME|key=%s|player=%.2f,%.2f,%.2f|yaw=%.1f|projected_bounds=%.2f,%.2f,%.2f,%.2f|center=%.2f,%.2f|scale=%.3f|marker=%d,%d|render_us=%lld|sink_us=%lld|faces_us=%lld|outlines_us=%lld|map_y_offset=%.0f",
                          key, player_x, live_player_y, player_z, player_yaw * 57.2957795f,
                          min_x, min_y, max_x, max_y, projected_center_x,
                          projected_center_y, scale, marker_x, marker_y,
                          micros(render_finished - render_started),
                          micros(sink_finished - render_finished),
                          micros(outlines_started - faces_started),
                          micros(outlines_finished - outlines_started), live_to_map_y);
            host_.log(host_.userdata, EDEN_DSMOD_LOG_INFO, record);
        }
        return true;
    }

private:
    struct SelectorSlide {
        static constexpr int open_gap = 9;
        int start = 0;
        int target = 0;
        u32 color = 0;
        std::chrono::milliseconds started{};

        void Publish(const EdenDsmodHostApi& host, std::chrono::milliseconds now,
                     u32 selection) {
            constexpr auto duration = std::chrono::milliseconds(135);
            const auto elapsed = std::min(now - started, duration);
            const int gap = start +
                static_cast<int>((target - start) * elapsed.count() / duration.count());
            const u32 requested_color = selection <= 3 ? selection : 0;
            // Retain the old color until the seams have fully closed.
            if (gap == 0)
                color = requested_color;
            const bool closing = target == 0 && gap > 0;
            const bool should_open = !closing && requested_color != 0 && color == requested_color;
            const int next_target = should_open ? open_gap : 0;
            if (next_target != target) {
                start = gap;
                target = next_target;
                started = now;
            }
            host.publish_i64(host.userdata, "visor.seam_x", -gap);
            host.publish_i64(host.userdata, "beam.seam_x", gap);
            if (gap && host.publish_text) {
                std::string source = "module:mpr:selector-seam/";
                source += static_cast<char>('0' + color);
                source += static_cast<char>('0' + gap);
                source += 'l';
                host.publish_text(host.userdata, "visor.seam_image", source.c_str());
                source.back() = 'r';
                host.publish_text(host.userdata, "beam.seam_image", source.c_str());
            }
        }
    };
    SelectorSlide selector_slide_;

    void FilterLogCategory() {
        log_category_indices_ = log_native_categories_[log_category_ - 1];
    }

    void UpdateNativeLogOrder(const EdenDsmodHostApi& host) {
        // InitializeScanIdVectors takes category ordinals from the live scan
        // catalog and sorts them using these v1.0.0 display ranks.
        static constexpr u8 pirate[] = {
            15,14,9,7,24,22,1,20,11,18,5,4,25,19,12,6,21,23,17,3,13,2,10,8,16};
        static constexpr u8 lore[] = {15,11,7,8,4,1,2,9,14,3,5,6,10,16,12,17};
        static constexpr u8 creatures[] = {
            54,28,2,22,37,36,66,7,51,31,30,55,1,42,8,17,48,25,10,5,40,20,52,58,4,
            41,57,45,29,15,12,67,38,46,0,50,19,48,65,26,14,64,23,71,59,53,43,6,9,
            44,21,62,18,61,73,39,68,60,70,33,27,69,16,63,32,13,72,47,11,35,3,34,24,56};
        static constexpr u8 research[] = {7,15,8,11,3,1,0,5,17,9,12,6,13,18,2,10,19,16,14,4};
        static constexpr u8 artifacts[] = {7,5,10,0,3,2,4,1,11,8,6,9};
        static constexpr std::array<std::span<const u8>, 5> ranks{
            pirate, lore, creatures, research, artifacts};
        u64 catalog = 0;
        std::array<u8, 16> header{};
        if (!host.main_base ||
            !GuestRead(host, host.main_base + kScanCatalogGlobal, &catalog, sizeof(catalog)) ||
            !catalog || !GuestRead(host, catalog + 0x490, header.data(), header.size()))
            return;
        const u32 count = dsmod_sdk::Le32(header.data());
        const u32 capacity = dsmod_sdk::Le32(header.data() + 4);
        const u64 records = dsmod_sdk::Le64(header.data() + 8);
        if (!count || count > capacity || count > 2048 || !records ||
            (records == log_native_records_ && count == log_native_count_))
            return;
        std::vector<u8> data(std::size_t(count) * 20);
        if (!GuestRead(host, records, data.data(), data.size())) return;
        std::array<std::vector<std::size_t>, 5> categories;
        std::size_t matched = 0;
        for (u32 row = 0; row < count; ++row) {
            const auto* record = data.data() + std::size_t(row) * 20;
            const u32 category = dsmod_sdk::Le32(record + 16);
            if (!category) continue;
            if (category > categories.size()) return;
            Id id{};
            std::memcpy(id.data(), record, id.size());
            const auto found = log_index_by_id_.find(id);
            if (found != log_index_by_id_.end()) ++matched;
            categories[category - 1].push_back(
                found == log_index_by_id_.end() ? kMissingLogEntry : found->second);
        }
        if (!matched) return;
        for (std::size_t category = 0; category < categories.size(); ++category) {
            auto& rows = categories[category];
            const auto order = ranks[category];
            std::vector<std::size_t> ordinals(rows.size());
            std::iota(ordinals.begin(), ordinals.end(), 0);
            std::stable_sort(ordinals.begin(), ordinals.end(), [&](auto a, auto b) {
                if (a >= order.size() || b >= order.size()) return a < b && b >= order.size();
                return order[a] < order[b];
            });
            std::vector<std::size_t> sorted;
            sorted.reserve(rows.size());
            for (auto ordinal : ordinals) sorted.push_back(rows[ordinal]);
            rows = std::move(sorted);
        }
        std::lock_guard lock(mutex_);
        log_native_categories_ = std::move(categories);
        log_native_records_ = records;
        log_native_count_ = count;
        FilterLogCategory();
        log_selection_ = 0;
        ++log_article_revision_;
        if (host.log) {
            const auto message = "MPR_LOGBOOK_ORDER|records=" + std::to_string(count) +
                "|matched=" + std::to_string(matched);
            host.log(host.userdata, EDEN_DSMOD_LOG_INFO, message.c_str());
        }
    }

    bool LogEntryCollected(std::size_t index) const {
        return std::binary_search(log_all_collected_indices_.begin(),
                                  log_all_collected_indices_.end(), index);
    }

    static std::vector<std::string> WrapLogArticle(const std::string& text) {
        // Eden's built-in font advances 4 px per scale unit. The scroll region
        // is 460 px wide with 6 px reserved for the scrollbar.
        constexpr std::size_t columns = (460 - 6) / (4 * 4);
        std::vector<std::string> lines;
        for (std::size_t begin = 0; begin < text.size();) {
            std::size_t end = begin;
            for (std::size_t column = 0; column < columns &&
                 end < text.size() && text[end] != '\n'; ++column) {
                ++end;
                while (end < text.size() &&
                       (static_cast<unsigned char>(text[end]) & 0xc0) == 0x80)
                    ++end;
            }
            if (end < text.size() && text[end] != '\n' && text[end] != ' ') {
                const auto space = text.rfind(' ', end);
                if (space != std::string::npos && space > begin) end = space;
            }
            lines.emplace_back(text.substr(begin, end - begin));
            begin = end;
            while (begin < text.size() && text[begin] == ' ') ++begin;
            if (begin < text.size() && text[begin] == '\n') ++begin;
        }
        return lines;
    }

    void UpdateLogBookCollection(const EdenDsmodHostApi& host) {
        u64 game_state = 0, player_state = 0;
        if (!host.main_base ||
            !GuestRead(host, host.main_base + kGameStateGlobal,
                       &game_state, sizeof(game_state)) || !game_state ||
            !GuestRead(host, game_state + 0x20, &player_state, sizeof(player_state)) ||
            !player_state)
            return;
        s32 count = 0, capacity = 0;
        u64 entries = 0;
        if (!GuestRead(host, player_state + 0x178, &count, sizeof(count)) ||
            !GuestRead(host, player_state + 0x17c, &capacity, sizeof(capacity)) ||
            !GuestRead(host, player_state + 0x180, &entries, sizeof(entries)) ||
            count < 0 || capacity < count || capacity > 2048 ||
            (count && (!entries || (entries & 3))))
            return;
        std::vector<u8> records(static_cast<std::size_t>(count) * 20);
        if (!records.empty() && !GuestRead(host, entries, records.data(), records.size()))
            return;
        std::vector<bool> complete(log_entries_.size(), false);
        std::size_t full_scans = 0;
        for (s32 i = 0; i < count; ++i) {
            const u8* record = records.data() + std::size_t(i) * 20;
            const float fraction = LeF32(record + 16);
            if (fraction == 1.f) ++full_scans;
            if (!std::isfinite(fraction) || fraction < .5f || fraction > 1.001f)
                continue;
            Id id{};
            std::memcpy(id.data(), record, id.size());
            const auto found = log_index_by_id_.find(id);
            if (found != log_index_by_id_.end() &&
                fraction >= (log_entries_[found->second].category == 5 ? .5f : 1.f))
                complete[found->second] = true;
        }
        std::vector<std::size_t> collected;
        for (std::size_t i = 0; i < complete.size(); ++i)
            if (complete[i]) collected.push_back(i);
        std::lock_guard lock(mutex_);
        if (host.log && (last_log_scan_count_ != count || last_log_full_count_ != full_scans ||
                        log_all_collected_indices_ != collected)) {
            const std::string detail = "MPR_LOGBOOK_PROGRESS|records=" + std::to_string(count) +
                "|complete=" + std::to_string(full_scans) +
                "|matched=" + std::to_string(collected.size());
            host.log(host.userdata, EDEN_DSMOD_LOG_INFO, detail.c_str());
        }
        last_log_scan_count_ = count;
        last_log_full_count_ = full_scans;
        if (log_all_collected_indices_ != collected) {
            log_all_collected_indices_ = std::move(collected);
            ++log_article_revision_;
        }
    }

    bool ReadRomfs(const char* path, u64 offset, void* out, std::size_t size) const {
        return host_.read_romfs && host_.read_romfs(host_.userdata, path, offset, out, size) == size;
    }

    static bool DecompressLzss(const u8* input, std::size_t input_size,
                               std::vector<u8>& output, u32 mode) {
        if (mode < 1 || mode > 3)
            return false;
        const std::size_t group_len = std::size_t{1} << (mode - 1);
        std::size_t in = 0, out = 0;
        u8 header = 0, groups = 0;
        while (in < input_size) {
            if (!groups) {
                header = input[in++];
                groups = 8;
            }
            if (!(header & 0x80)) {
                if (input_size - in < group_len || output.size() - out < group_len)
                    return false;
                std::memcpy(output.data() + out, input + in, group_len);
                in += group_len;
                out += group_len;
            } else {
                if (input_size - in < 2)
                    return false;
                const std::size_t count = (input[in] >> 4) + (4 - mode);
                const std::size_t distance =
                    ((((std::size_t(input[in]) & 0xf) << 8) | input[in + 1]) << (mode - 1));
                in += 2;
                const std::size_t bytes = count * group_len;
                if (!distance || distance > out || bytes > output.size() - out)
                    return false;
                const std::size_t source = out - distance;
                for (std::size_t n = 0; n < bytes; ++n)
                    output[out + n] = output[source + n];
                out += bytes;
            }
            header <<= 1;
            --groups;
        }
        return out == output.size();
    }

    static std::string CleanText(const u8* data, std::size_t size) {
        std::string value;
        value.reserve(std::min<std::size_t>(size, 160));
        for (std::size_t i = 0; i < size && value.size() < 160; ++i) {
            const u8 ch = data[i];
            if (!ch)
                break;
            value.push_back(ch >= 0x20 && ch < 0x7f ? char(ch) : '?');
        }
        return value;
    }

    template <typename Asset>
    const char* ReadPackedAsset(const Asset& asset, std::vector<u8>& plain) const {
        if (!asset.stored_size || !asset.decompressed_size ||
            asset.stored_size > kAssetReadLimit || asset.decompressed_size > kAssetReadLimit)
            return "sizes exceed the companion's 64 MiB safety limit.";
        std::vector<u8> stored(static_cast<std::size_t>(asset.stored_size));
        if (!ReadRomfs(asset.path.c_str(), asset.offset, stored.data(), stored.size()))
            return "archive range could not be read.";
        if (asset.stored_size == asset.decompressed_size) {
            plain = std::move(stored);
            return nullptr;
        }
        if (stored.size() < 4)
            return "compressed stream has no mode header.";
        const u32 mode = dsmod_sdk::Le32(stored.data());
        plain.resize(static_cast<std::size_t>(asset.decompressed_size));
        if (mode == 0) {
            if (stored.size() - 4 != plain.size())
                return "raw stream size does not match its directory entry.";
            std::memcpy(plain.data(), stored.data() + 4, plain.size());
        } else if (!DecompressLzss(stored.data() + 4, stored.size() - 4, plain, mode)) {
            return "LZSS decompression failed bounds validation.";
        }
        return nullptr;
    }

    bool ReadAsset(const CmapAsset& asset, std::vector<u8>& plain) const {
        return !ReadPackedAsset(asset, plain) && plain.size() >= 32 &&
            !std::memcmp(plain.data(), "RFRM", 4) &&
            dsmod_sdk::Le64(plain.data() + 4) <= plain.size() - 32;
    }

    static std::vector<MapIconMarker> DecodeRoomMapIcons(std::span<const u8> meta,
                                                        const std::array<float, 12>& transform) {
        using dsmod_sdk::Le32;
        if (meta.size() < 29 || meta[0] != 0x19 || meta[1] != 0 ||
            std::memcmp(meta.data() + 4, "MPR1", 4))
            return {};
        meta = meta.subspan(29);
        const auto skip = [&](std::size_t bytes) {
            if (bytes > meta.size()) return false;
            meta = meta.subspan(bytes);
            return true;
        };
        const auto take_u32 = [&](u32& value) {
            if (meta.size() < 4) return false;
            value = Le32(meta.data());
            return skip(4);
        };
        const auto skip_blob = [&]() {
            u32 size = 0;
            return take_u32(size) && skip(size);
        };
        u32 count = 0;
        if (!take_u32(count)) return {};
        // Persistence states and their named environment variables.
        for (u32 i = 0; i < count; ++i) {
            u32 variables = 0;
            if (!skip(16) || !skip_blob() || !skip(34) || !take_u32(variables)) return {};
            for (u32 j = 0; j < variables; ++j)
                if (!skip_blob() || !skip(4)) return {};
        }
        // Room bounds, load units, and environment variables.
        if (!skip(24) || !take_u32(count)) return {};
        for (u32 i = 0; i < count; ++i)
            if (!skip(34) || !skip_blob()) return {};
        if (meta.size() < 2) return {};
        count = u32(meta[0]) | (u32(meta[1]) << 8);
        skip(2);
        for (u32 i = 0; i < count; ++i) {
            u32 flags = 0;
            if (!skip(16) || !skip_blob() || !skip_blob() || !skip(4) || !take_u32(flags) ||
                !skip(4 * ((flags & 1) + ((flags >> 1) & 1))))
                return {};
        }
        if (!take_u32(count)) return {};
        for (u32 i = 0; i < count; ++i)
            if (!skip(20) || !skip_blob()) return {};

        // The MP1 metadata blob holds area GUID/flag pairs followed by map objects.
        u32 length = 0;
        if (!take_u32(length) || length > meta.size()) return {};
        meta = meta.first(length);
        constexpr std::size_t pair_size = 20, marker_size = 72;
        if (!take_u32(count) || count > meta.size() / pair_size ||
            !skip(std::size_t(count) * pair_size) || !take_u32(count) ||
            u64(count) * marker_size != meta.size())
            return {};
        std::vector<MapIconMarker> markers;
        for (u32 i = 0; i < count; ++i) {
            const u8* record = meta.data() + std::size_t(i) * marker_size;
            const u32 type = Le32(record + 16);
            const u32 visibility = Le32(record + 20);
            const auto icon = std::find_if(std::begin(kMapIcons), std::end(kMapIcons),
                                           [type](const auto& asset) { return asset.type == type; });
            if (icon == std::end(kMapIcons) || visibility > 4) continue;
            const float x = LeF32(record + 36);
            const float y = LeF32(record + 52);
            const float z = LeF32(record + 68);
            if (!std::isfinite(x) || !std::isfinite(y) || !std::isfinite(z) ||
                std::max({std::abs(x), std::abs(y), std::abs(z)}) > 100000.f)
                continue;
            const Vec3 position{
                transform[0] * x + transform[1] * y + transform[2] * z + transform[3],
                transform[4] * x + transform[5] * y + transform[6] * z + transform[7],
                transform[8] * x + transform[9] * y + transform[10] * z + transform[11]};
            markers.push_back({position, static_cast<std::size_t>(icon - std::begin(kMapIcons)),
                               visibility});
        }
        return markers;
    }

    std::vector<MapIconMarker> ReadRoomMapIcons(const Room& room,
                                                const std::array<float, 12>& transform) const {
        using dsmod_sdk::Le32;
        using dsmod_sdk::Le64;
        constexpr u64 header_size = 64;
        std::array<u8, header_size> header{};
        const auto file_size = host_.read_romfs(host_.userdata, room.path.c_str(), 0, nullptr, 0);
        if (file_size < header_size || !ReadRomfs(room.path.c_str(), 0, header.data(), header.size()) ||
            std::memcmp(header.data() + 52, "TOCC", 4))
            return {};
        const u64 table_size = Le64(header.data() + 36);
        if (table_size > kPakReadLimit || table_size > file_size - header_size) return {};
        const u64 end = header_size + table_size;
        std::array<u8, 24> chunk{};
        for (u64 pos = header_size; end - pos >= chunk.size();) {
            if (!ReadRomfs(room.path.c_str(), pos, chunk.data(), chunk.size())) return {};
            pos += chunk.size();
            const u64 size = Le64(chunk.data() + 4);
            const u64 skip = Le64(chunk.data() + 16);
            if (skip > end - pos || size > end - pos - skip) return {};
            pos += skip;
            if (!std::memcmp(chunk.data(), "META", 4)) {
                if (size < 4) return {};
                std::vector<u8> meta(size);
                if (!ReadRomfs(room.path.c_str(), pos, meta.data(), meta.size())) return {};
                const u32 count = Le32(meta.data());
                if (count > (size - 4) / 20) return {};
                for (u32 i = 0; i < count; ++i) {
                    const u8* entry = meta.data() + 4 + std::size_t(i) * 20;
                    if (std::memcmp(entry, room.id.data(), room.id.size())) continue;
                    const u32 offset = Le32(entry + 16);
                    if (offset > size - 4) return {};
                    const u32 length = Le32(meta.data() + offset);
                    if (length > size - offset - 4) return {};
                    return DecodeRoomMapIcons(std::span(meta).subspan(offset + 4, length), transform);
                }
                return {};
            }
            pos += size;
        }
        return {};
    }

    bool ReadHudAtlasMip(const Id& atlas_id, u32 width, u32 height, std::vector<u8>& tiled) const {
        constexpr char path[] = "Preload/MPR1/GuiSysMP1.pak";
        using dsmod_sdk::Le32;
        using dsmod_sdk::Le64;
        const auto file_size = host_.read_romfs(host_.userdata, path, 0, nullptr, 0);
        std::array<u8, 64> header{};
        if (file_size < header.size() || !ReadRomfs(path, 0, header.data(), header.size()) ||
            std::memcmp(header.data(), "RFRM", 4) || std::memcmp(header.data() + 20, "PACK", 4) ||
            std::memcmp(header.data() + 32, "RFRM", 4) || std::memcmp(header.data() + 52, "TOCC", 4))
            return false;
        const u64 table_size = Le64(header.data() + 36);
        if (!table_size || table_size > kPakReadLimit || table_size > file_size - header.size())
            return false;
        std::vector<u8> table(static_cast<std::size_t>(table_size));
        if (!ReadRomfs(path, header.size(), table.data(), table.size()))
            return false;

        CmapAsset asset{};
        std::span<const u8> metadata;
        for (std::size_t pos = 0; table.size() - pos >= 24;) {
            const u8* chunk = table.data() + pos;
            const u64 size = Le64(chunk + 4);
            const u64 skip = Le64(chunk + 16);
            pos += 24;
            if (skip > table.size() - pos || size > table.size() - pos - skip || size < 4)
                return false;
            const u8* data = table.data() + pos + skip;
            const u32 count = Le32(data);
            pos += static_cast<std::size_t>(skip + size);
            if (!std::memcmp(chunk, "ADIR", 4) && count <= (size - 4) / 52) {
                for (u32 i = 0; i < count; ++i) {
                    const u8* entry = data + 4 + std::size_t(i) * 52;
                    if (std::memcmp(entry, "TXTR", 4) ||
                        std::memcmp(entry + 4, atlas_id.data(), atlas_id.size()))
                        continue;
                    asset.path = path;
                    asset.offset = Le64(entry + 28);
                    asset.decompressed_size = Le64(entry + 36);
                    asset.stored_size = Le64(entry + 44);
                    break;
                }
            } else if (!std::memcmp(chunk, "META", 4) && count <= (size - 4) / 20) {
                for (u32 i = 0; i < count; ++i) {
                    const u8* entry = data + 4 + std::size_t(i) * 20;
                    if (std::memcmp(entry, atlas_id.data(), atlas_id.size()))
                        continue;
                    const u32 offset = Le32(entry + 16);
                    if (offset > size - 4 || Le32(data + offset) > size - offset - 4)
                        return false;
                    metadata = {data + offset + 4, Le32(data + offset)};
                    break;
                }
            }
        }

        const u32 gobs_wide = (width + 15) / 16;
        const u32 block_height = std::clamp(height / 32, 1u, 16u);
        const u32 block_rows = (height + 32 * block_height - 1) / (32 * block_height);
        const std::size_t mip_bytes = std::size_t(gobs_wide) * block_rows * block_height * 512;
        constexpr std::size_t asset_limit = 2 * 1024 * 1024;
        std::vector<u8> texture;
        if (metadata.size() < 61 || asset.stored_size > asset_limit ||
            asset.decompressed_size > asset_limit ||
            asset.offset > file_size || asset.stored_size > file_size - asset.offset ||
            !ReadAsset(asset, texture) || texture.size() < 72 ||
            std::memcmp(texture.data() + 20, "TXTR", 4) ||
            std::memcmp(texture.data() + 32, "HEAD", 4) ||
            Le32(texture.data() + 56) != 1 || Le32(texture.data() + 60) != 84 ||
            Le32(texture.data() + 64) != width || Le32(texture.data() + 68) != height)
            return false;

        // TXTR metadata lists nine-byte file reads followed by twenty-byte GPU buffers.
        const u32 read_count = Le32(metadata.data() + 24);
        if (!read_count || read_count > (metadata.size() - 32) / 9)
            return false;
        const auto buffers = metadata.subspan(28 + std::size_t(read_count) * 9);
        const u32 buffer_count = Le32(buffers.data());
        if (!buffer_count || buffer_count > (buffers.size() - 4) / 20)
            return false;
        const u8* mip = nullptr;
        for (u32 i = 0; i < buffer_count; ++i) {
            const u8* entry = buffers.data() + 4 + std::size_t(i) * 20;
            if (Le32(entry + 12) == 0 && Le32(entry + 16) == mip_bytes) {
                mip = entry;
                break;
            }
        }
        if (!mip)
            return false;
        const u32 read_index = Le32(mip);
        if (read_index >= read_count)
            return false;
        const u8* read = metadata.data() + 28 + std::size_t(read_index) * 9;
        if (read[0] != read_index)
            return false;
        const u64 read_offset = Le32(read + 1);
        const u64 read_size = Le32(read + 5);
        const u64 mip_offset = Le32(mip + 4);
        const u64 packed_size = Le32(mip + 8);
        if (read_offset > texture.size() || read_size > texture.size() - read_offset ||
            mip_offset > read_size || packed_size < 4 || packed_size > read_size - mip_offset)
            return false;
        const u8* packed = texture.data() + read_offset + mip_offset;
        const u32 mode = Le32(packed);
        tiled.resize(mip_bytes);
        if (mode == 0 && packed_size == mip_bytes + 4) {
            std::memcpy(tiled.data(), packed + 4, mip_bytes);
        } else if (!DecompressLzss(packed + 4, packed_size - 4, tiled, mode)) {
            return false;
        }

        return true;
    }

    // Bounds are aligned to BC7 blocks. Decode only the part of the atlas we need.
    static std::vector<u8> DecodeHudRegion(std::span<const u8> tiled, u32 atlas_width, u32 atlas_height,
                                           u32 left, u32 top, u32 width, u32 height) {
        std::vector<u8> pixels(std::size_t(width) * height * 4);
        constexpr u32 gob_height = 8, bytes_per_gob = 512, block_bytes = 16;
        const u32 block_height = std::clamp(atlas_height / 32, 1u, 16u);
        const u32 gobs_wide = (atlas_width + 15) / 16;
        for (u32 py = 0; py < height; py += 4) {
            const u32 y = (top + py) / 4;
            for (u32 px = 0; px < width; px += 4) {
                const u32 byte_x = (left + px) / 4 * block_bytes;
                const auto at = (y / (gob_height * block_height) * gobs_wide + byte_x / 64) *
                                    block_height * bytes_per_gob +
                                (y / gob_height % block_height) * bytes_per_gob +
                                (byte_x % 64 / 32) * 256 + (y % 8 / 2) * 64 +
                                (byte_x % 32 / 16) * 32 + (y % 2) * 16;
                bcn::DecodeBc7(tiled.data() + at, pixels.data() + (py * width + px) * 4,
                               px, py, width, height);
            }
        }
        return pixels;
    }

    bool TryLoadSelectorIcons() const {
        if (!selector_icons_[0].empty())
            return true;
        // DPAD_Menus diffuse texture (99ec19e5-8fd3-4493-95ac-db64161b269a), in PAK byte order.
        constexpr Id atlas_id{0xe5, 0x19, 0xec, 0x99, 0xd3, 0x8f, 0x93, 0x44,
                              0x95, 0xac, 0xdb, 0x64, 0x16, 0x1b, 0x26, 0x9a};
        constexpr u32 width = 512, height = 256;
        std::vector<u8> tiled;
        if (!ReadHudAtlasMip(atlas_id, width, height, tiled))
            return false;
        const auto atlas = DecodeHudRegion(tiled, width, height, 0, 0, width, height);

        decltype(selector_icons_) icons;
        for (std::size_t i = 0; i < icons.size(); ++i) {
            const auto& crop = kSelectorIconCrops[i];
            auto& pixels = icons[i];
            pixels.resize(kSelectorIconSize * kSelectorIconSize * 4);
            const int first_x = (int(crop.left + crop.right) - int(kSelectorIconSize)) / 2;
            // Visor strokes are dimmer than beam strokes. Include more of their antialiased edges.
            const u32 low = crop.beam ? 160 : 96;
            const u32 high = crop.beam ? 208 : 146;
            u8 max_alpha = 0;
            for (u32 y = 0; y < crop.bottom - crop.top; ++y) {
                const u32 sy = crop.bottom - 1 - y;
                for (u32 x = 0; x < kSelectorIconSize; ++x) {
                    const u32 sx = static_cast<u32>(first_x + int(x));
                    if (sx < crop.left || sx >= crop.right)
                        continue;
                    const u8* src = atlas.data() + (sy * width + sx) * 4;
                    u8* dst = pixels.data() + (y * kSelectorIconSize + x) * 4;
                    // Isolate the bright core, then let the manifest apply its normal state tint.
                    const u32 core = std::min({src[0], src[1], src[2]});
                    const u32 coverage = (std::clamp(core, low, high) - low) * src[3];
                    dst[0] = dst[1] = dst[2] = 255;
                    dst[3] = static_cast<u8>((coverage + (high - low) / 2) / (high - low));
                    max_alpha = std::max(max_alpha, dst[3]);
                }
            }
            if (!max_alpha)
                return false;
        }
        selector_icons_ = std::move(icons);
        if (host_.log)
            host_.log(host_.userdata, EDEN_DSMOD_LOG_INFO, "MPR_SELECTOR_ICONS|loaded=8|source=GuiSysMP1.pak");
        return true;
    }

    static void AppendUtf8(std::string& out, u32 cp) {
        if (cp <= 0x7f) {
            out.push_back(static_cast<char>(cp));
        } else if (cp <= 0x7ff) {
            out.push_back(static_cast<char>(0xc0 | (cp >> 6)));
            out.push_back(static_cast<char>(0x80 | (cp & 0x3f)));
        } else if (cp <= 0xffff) {
            out.push_back(static_cast<char>(0xe0 | (cp >> 12)));
            out.push_back(static_cast<char>(0x80 | ((cp >> 6) & 0x3f)));
            out.push_back(static_cast<char>(0x80 | (cp & 0x3f)));
        } else {
            out.push_back(static_cast<char>(0xf0 | (cp >> 18)));
            out.push_back(static_cast<char>(0x80 | ((cp >> 12) & 0x3f)));
            out.push_back(static_cast<char>(0x80 | ((cp >> 6) & 0x3f)));
            out.push_back(static_cast<char>(0x80 | (cp & 0x3f)));
        }
    }

    static std::string DecodeMessage(const u8* data, std::size_t bytes,
                                     std::vector<u16>* prompt_codes = nullptr) {
        std::string out;
        out.reserve(std::min<std::size_t>(bytes, 4096));
        for (std::size_t at = 0; at + 2 <= bytes;) {
            const u16 unit = static_cast<u16>(data[at] | (u16(data[at + 1]) << 8));
            at += 2;
            if (!unit)
                continue;
            if (unit == 0x0e) {
                if (at + 6 > bytes)
                    break;
                const u16 payload_bytes = static_cast<u16>(data[at + 4] |
                    (u16(data[at + 5]) << 8));
                at += 6;
                const std::size_t padded_bytes = payload_bytes + (payload_bytes & 1);
                if (padded_bytes > bytes - at)
                    break;
                if (prompt_codes && data[at - 6] == 1 && data[at - 5] == 0 &&
                    data[at - 4] == 0 && data[at - 3] == 0 && payload_bytes >= 2) {
                    const u16 glyph = static_cast<u16>(data[at] | (u16(data[at + 1]) << 8));
                    prompt_codes->push_back(glyph);
                    out += InventoryPrompt(glyph);
                }
                at += padded_bytes;
                continue;
            }
            if (unit == 0x0f) {
                if (bytes - at < 4)
                    break;
                at += 4;
                continue;
            }
            if (unit == '\r')
                continue;
            if (unit == '\n') {
                while (!out.empty() && out.back() == ' ')
                    out.pop_back();
                if (!out.empty() && !out.ends_with("\n\n"))
                    out.push_back('\n');
                continue;
            }
            // Formatting and zero-width controls must not alter word spacing.
            if (unit < 0x20 || (unit >= 0x200b && unit <= 0x200f) ||
                (unit >= 0x202a && unit <= 0x202e) || (unit >= 0x2060 && unit <= 0x206f) ||
                unit == 0xfeff)
                continue;
            u32 cp = unit;
            if (cp == 0xa0 || cp == 0x202f) cp = ' ';
            if (cp == ' ' && (out.empty() || out.back() == ' ' || out.back() == '\n'))
                continue;
            if (cp == 0x2018 || cp == 0x2019) cp = '\'';
            if (cp == 0x201c || cp == 0x201d) cp = '"';
            if (cp == 0x2013 || cp == 0x2014) cp = '-';
            if (cp == 0x2026) {
                out += "...";
                continue;
            }
            if (unit >= 0xd800 && unit <= 0xdbff && at + 2 <= bytes) {
                const u16 low = static_cast<u16>(data[at] | (u16(data[at + 1]) << 8));
                if (low >= 0xdc00 && low <= 0xdfff) {
                    at += 2;
                    cp = 0x10000 + ((u32(unit) - 0xd800) << 10) + (low - 0xdc00);
                }
            }
            AppendUtf8(out, cp);
        }
        while (!out.empty() && (out.back() == ' ' || out.back() == '\n'))
            out.pop_back();
        // The source wraps to the game's own text box. Reflow single line
        // breaks to this reader's width while keeping paragraph breaks.
        for (std::size_t i = 0; i < out.size(); ++i) {
            if (out[i] == '\n' &&
                (i == 0 || out[i - 1] != '\n') &&
                (i + 1 == out.size() || out[i + 1] != '\n'))
                out[i] = ' ';
        }
        return out;
    }

    static bool ParseEnglishMsbt(const std::vector<u8>& plain,
                                 std::vector<std::string>& strings,
                                 std::vector<std::string>& names,
                                 std::vector<std::vector<u16>>& prompts) {
        if (plain.size() < 32 || std::memcmp(plain.data() + 0x14, "MSBT", 4))
            return false;
        const std::size_t end = static_cast<std::size_t>(
            std::min<u64>(plain.size(), dsmod_sdk::Le64(plain.data() + 4) + 32));
        const u8* message = nullptr;
        std::size_t message_size = 0;
        for (std::size_t at = 32; at + 24 <= end;) {
            const u64 length = dsmod_sdk::Le64(plain.data() + at + 4);
            const u64 skip = dsmod_sdk::Le64(plain.data() + at + 16);
            if (skip > end - at - 24 || length > end - at - 24 - skip)
                return false;
            if (!std::memcmp(plain.data() + at, "USEN", 4)) {
                message = plain.data() + at + 24 + static_cast<std::size_t>(skip);
                message_size = static_cast<std::size_t>(length);
                break;
            }
            at += 24 + static_cast<std::size_t>(skip + length);
        }
        if (!message || message_size < 32 ||
            std::memcmp(message, "MsgStdBn", 8) || message[8] != 0xff ||
            message[9] != 0xfe || message[12] != 1)
            return false;
        const u8* texts = nullptr;
        const u8* labels = nullptr;
        std::size_t labels_size = 0;
        std::size_t texts_size = 0;
        for (std::size_t at = 32; at + 16 <= message_size;) {
            const u32 length = dsmod_sdk::Le32(message + at + 4);
            if (length > message_size - at - 16)
                return false;
            if (!std::memcmp(message + at, "TXT2", 4)) {
                texts = message + at + 16;
                texts_size = length;
            } else if (!std::memcmp(message + at, "LBL1", 4)) {
                labels = message + at + 16;
                labels_size = length;
            }
            at = (at + 16 + length + 15) & ~std::size_t(15);
        }
        if (!texts || texts_size < 4)
            return false;
        const u32 count = dsmod_sdk::Le32(texts);
        if (!count || count > 32768 || u64(count) * 4 > texts_size - 4 ||
            !labels || labels_size < 4)
            return false;
        strings.resize(count);
        names.assign(count, {});
        const u32 groups = dsmod_sdk::Le32(labels);
        if (u64(groups) * 8 > labels_size - 4)
            return false;
        for (u32 i = 0; i < groups; ++i) {
            const u8* group = labels + 4 + std::size_t(i) * 8;
            const u32 entries = dsmod_sdk::Le32(group);
            std::size_t pos = dsmod_sdk::Le32(group + 4);
            for (u32 j = 0; j < entries; ++j) {
                if (pos >= labels_size || labels[pos] + 5u > labels_size - pos)
                    return false;
                const u8 size = labels[pos++];
                const u32 index = dsmod_sdk::Le32(labels + pos + size);
                if (index >= count) return false;
                names[index].assign(reinterpret_cast<const char*>(labels + pos), size);
                pos += size + 4;
            }
        }
        prompts.resize(count);
        for (u32 i = 0; i < count; ++i) {
            const u32 begin = dsmod_sdk::Le32(texts + 4 + std::size_t(i) * 4);
            const u32 finish = i + 1 < count ? dsmod_sdk::Le32(texts + 8 + std::size_t(i) * 4)
                                            : static_cast<u32>(texts_size);
            if (begin < 4 + count * 4 || begin > finish || finish > texts_size)
                return false;
            strings[i] = DecodeMessage(texts + begin, finish - begin,
                names[i].starts_with(kInventoryTextPrefix) ? &prompts[i] : nullptr);
        }
        return true;
    }

    static std::string HexPreview(const u8* data, std::size_t size,
                                  std::size_t limit = 32) {
        constexpr char digits[] = "0123456789abcdef";
        std::string out;
        const std::size_t count = std::min(size, limit);
        out.reserve(count * 2);
        for (std::size_t i = 0; i < count; ++i) {
            out.push_back(digits[data[i] >> 4]);
            out.push_back(digits[data[i] & 0xf]);
        }
        return out;
    }

    static bool ParseCollision(const u8* data, std::size_t size, CollisionStats& stats, Mesh* mesh = nullptr) {
        std::size_t at = 0;
        while (at < size) {
            if (size - at < 24)
                return false;
            const u8* header = data + at;
            const u64 payload_size = dsmod_sdk::Le64(header + 4);
            const u64 skip = dsmod_sdk::Le64(header + 16);
            if (skip > size - at - 24)
                return false;
            const std::size_t payload_at = at + 24 + static_cast<std::size_t>(skip);
            if (payload_size > size - payload_at)
                return false;
            const u8* payload = data + payload_at;
            const std::size_t bytes = static_cast<std::size_t>(payload_size);
            if (!std::memcmp(header, "VERT", 4)) {
                if (bytes < 4)
                    return false;
                const u32 count = dsmod_sdk::Le32(payload);
                if (u64(count) * 12 + 4 != bytes)
                    return false;
                stats.vertices += count;
                if (mesh) {
                    mesh->vertices.resize(count);
                    for (u32 i=0;i<count;++i) {
                        const u8* v=payload+4+std::size_t(i)*12;
                        u32 bits=dsmod_sdk::Le32(v); std::memcpy(&mesh->vertices[i].x,&bits,4);
                        bits=dsmod_sdk::Le32(v+4); std::memcpy(&mesh->vertices[i].y,&bits,4);
                        bits=dsmod_sdk::Le32(v+8); std::memcpy(&mesh->vertices[i].z,&bits,4);
                    }
                }
            } else if (!std::memcmp(header, "TRIS", 4)) {
                if (bytes < 4)
                    return false;
                const u32 count = dsmod_sdk::Le32(payload);
                const u64 body = bytes - 4;
                if (count ? (body != u64(count) * 12 && body != u64(count) * 16) : body != 0)
                    return false;
                stats.triangles += count;
                if (mesh) {
                    const std::size_t stride=count?static_cast<std::size_t>(body/count):12;
                    mesh->triangles.resize(count);
                    for (u32 i=0;i<count;++i) {
                        const u8* t=payload+4+std::size_t(i)*stride;
                        mesh->triangles[i]={dsmod_sdk::Le32(t),dsmod_sdk::Le32(t+4),dsmod_sdk::Le32(t+8)};
                    }
                }
            }
            at = payload_at + bytes;
        }
        return at == size;
    }

    CmapResult ReadCmap(const CmapAsset& asset,
                        const std::unordered_map<Id, std::string, IdHash>& room_labels) const {
        CmapResult result;
        result.location = asset.path + " / " + HexId(asset.id);
        std::vector<u8> plain;
        if (const char* error = ReadPackedAsset(asset, plain)) {
            result.state = std::string("CMAP ") + error;
            return result;
        }
        if (plain.size() < 40 || std::memcmp(plain.data(), "RFRM", 4) ||
            std::memcmp(plain.data() + 0x14, "CMAP", 4) ||
            dsmod_sdk::Le64(plain.data() + 4) + 32 != plain.size() ||
            dsmod_sdk::Le32(plain.data() + 0x18) != asset.reader_version ||
            dsmod_sdk::Le32(plain.data() + 0x1c) != asset.writer_version) {
            result.state = "CMAP RFRM header failed type, size, or version validation.";
            return result;
        }
        result.plain_size = plain.size();
        std::size_t at = 32;
        auto take_u32 = [&](u32& value) {
            if (at > plain.size() || plain.size() - at < 4)
                return false;
            value = dsmod_sdk::Le32(plain.data() + at);
            at += 4;
            return true;
        };
        auto take_string = [&](std::string& value) {
            u32 length = 0;
            if (!take_u32(length) || length > (1u << 20) || length > plain.size() - at)
                return false;
            value = CleanText(plain.data() + at, length);
            at += length;
            return true;
        };
        u32 count = 0;
        if (!take_string(result.name) || !take_u32(count) || count > 10000) {
            result.state = "CMAP map name or area count failed bounds validation.";
            return result;
        }
        result.area_count = count;
        Id main_plaza_id{};
        bool have_main_plaza_id = false;
        for (u32 i = 0; i < count; ++i) {
            if (stop_.load(std::memory_order_relaxed)) return result;
            if (plain.size() - at < 16) {
                result.state = "CMAP area GUID is truncated.";
                return result;
            }
            Id area_id{};
            std::memcpy(area_id.data(), plain.data() + at, area_id.size());
            at += 16;
            std::string area_name;
            if (!take_string(area_name) || plain.size() - at < 8 + 48 + 12 + 8) {
                result.state = "CMAP area record is truncated.";
                return result;
            }
            const u32 area_index = dsmod_sdk::Le32(plain.data() + at);
            const u8* transform_data = plain.data() + at + 8;
            std::array<float, 12> area_transform{};
            for (std::size_t n = 0; n < area_transform.size(); ++n) {
                const u32 bits = dsmod_sdk::Le32(transform_data + n * 4);
                std::memcpy(&area_transform[n], &bits, sizeof(bits));
            }
            Vec3 area_offset{};
            for (int n = 0; n < 3; ++n) {
                const u32 bits = dsmod_sdk::Le32(transform_data + 48 + n * 4);
                std::memcpy((&area_offset.x) + n, &bits, sizeof(bits));
            }
            at += 8 + 48 + 12;
            const u64 collision_size = dsmod_sdk::Le64(plain.data() + at);
            at += 8;
            if (collision_size > plain.size() - at) {
                result.state = "CMAP collision blob exceeds the validated form bounds.";
                return result;
            }
            const auto room = room_labels.find(area_id);
            const bool labeled = room != room_labels.end();
            if (labeled && room->second == "Chozo Ruins / 1_mainplaza") {
                main_plaza_id = area_id;
                have_main_plaza_id = true;
            }
            const bool landing = labeled &&
                room->second == "Tallon Overworld / 01_Over_mainplaza";
            // Every decoded world uses the same bounded CMAP collision format. Keep
            // all labeled room meshes so elevators can hand the minimap to a new
            // world's local coordinate space without reading copyrighted assets.
            std::shared_ptr<Mesh> area_mesh = labeled ? std::make_shared<Mesh>() : nullptr;
            CollisionStats collision{};
            if (!ParseCollision(plain.data() + at, static_cast<std::size_t>(collision_size), collision,
                                area_mesh.get())) {
                result.state = "CMAP collision chunks failed structural validation.";
                return result;
            }
            ++result.collision_records;
            result.vertex_count += collision.vertices;
            result.triangle_count += collision.triangles;
            if (area_mesh) {
                area_mesh->transform = area_transform;
                area_mesh->offset = area_offset;
                PrepareMapView(*area_mesh);
                // Cache the local wall orientation on catalog load. This keeps the
                // footprint probes out of each rendered frame in larger rooms.
                if (area_mesh->triangles.size() <= 1024) {
                    area_mesh->wall_inward.resize(area_mesh->triangles.size());
                    std::vector<Vec3> wall_normals(area_mesh->triangles.size());
                    std::vector<float> normal_y(area_mesh->triangles.size());
                    std::vector<float> wall_heights(area_mesh->triangles.size());
                    for (std::size_t i = 0; i < area_mesh->triangles.size(); ++i) {
                        const auto& t = area_mesh->triangles[i];
                        if (t.a >= area_mesh->vertices.size() || t.b >= area_mesh->vertices.size() ||
                            t.c >= area_mesh->vertices.size()) continue;
                        const auto& a = area_mesh->vertices[t.a];
                        const auto& b = area_mesh->vertices[t.b];
                        const auto& c = area_mesh->vertices[t.c];
                        const Vec3 u{b.x-a.x, b.y-a.y, b.z-a.z};
                        const Vec3 v{c.x-a.x, c.y-a.y, c.z-a.z};
                        const Vec3 normal{u.y*v.z-u.z*v.y, u.z*v.x-u.x*v.z, u.x*v.y-u.y*v.x};
                        const float length = std::hypot(normal.x, normal.y, normal.z);
                        if (length <= 1e-6f) continue;
                        normal_y[i] = normal.y / length;
                        if (std::abs(normal_y[i]) > .55f) continue;
                        const Vec3 center{(a.x+b.x+c.x)/3.f, (a.y+b.y+c.y)/3.f,
                                          (a.z+b.z+c.z)/3.f};
                        wall_normals[i] = {normal.x / length, normal.y / length, normal.z / length};
                        wall_heights[i] = center.y;
                        const float dx = .2f * normal.x / length;
                        const float dz = .2f * normal.z / length;
                        const bool plus = HasSurfaceBelow(*area_mesh, center.x + dx,
                                                          center.y, center.z + dz);
                        const bool minus = HasSurfaceBelow(*area_mesh, center.x - dx,
                                                           center.y, center.z - dz);
                        if (plus != minus) area_mesh->wall_inward[i] = plus ? 1 : -1;
                    }
                    // A lintel can have floor on both sides of its sample point.
                    // Use the lowest supported triangle alongside the same seam.
                    // Duplicate vertices can have separate indices on either face.
                    std::map<std::array<int, 3>, u32> welded;
                    std::vector<u32> canonical(area_mesh->vertices.size());
                    for (u32 i = 0; i < canonical.size(); ++i) {
                        const auto& v = area_mesh->vertices[i];
                        const std::array<int, 3> point{int(std::lround(v.x * 1000.f)),
                            int(std::lround(v.y * 1000.f)), int(std::lround(v.z * 1000.f))};
                        canonical[i] = welded.try_emplace(point, i).first->second;
                    }
                    // Join walkable surfaces along welded edges. Wall faces
                    // extending above those edges support a floor, even when
                    // another level lies below the same X/Z footprint.
                    struct SurfaceEdge {
                        std::size_t face;
                        float opposite_height;
                    };
                    std::unordered_map<u64, std::vector<SurfaceEdge>> surface_edges;
                    const auto count = area_mesh->triangles.size();
                    for (std::size_t i = 0; i < count; ++i) {
                        const auto& t = area_mesh->triangles[i];
                        const std::array<u32, 3> corners{t.a, t.b, t.c};
                        if (std::any_of(corners.begin(), corners.end(),
                                        [&](u32 v) { return v >= canonical.size(); })) continue;
                        for (std::size_t j = 0; j < corners.size(); ++j) {
                            const auto u = canonical[corners[j]];
                            const auto v = canonical[corners[(j + 1) % 3]];
                            if (u == v) continue;
                            const u64 key = (u64(std::min(u, v)) << 32) | std::max(u, v);
                            surface_edges[key].push_back(
                                {i, area_mesh->vertices[corners[(j + 2) % 3]].y});
                        }
                    }
                    std::vector<std::vector<std::size_t>> surface_links(count);
                    std::vector<int> floor_votes(count);
                    for (const auto& entry : surface_edges) {
                        for (const auto& face : entry.second) {
                            if (std::abs(normal_y[face.face]) <= .85f) continue;
                            for (const auto& other : entry.second) {
                                if (other.face == face.face) continue;
                                const float vertical = std::abs(normal_y[other.face]);
                                if (vertical > .85f) {
                                    surface_links[face.face].push_back(other.face);
                                } else if (vertical <= .55f) {
                                    const float delta = other.opposite_height - face.opposite_height;
                                    if (std::abs(delta) > .1f)
                                        floor_votes[face.face] += delta > 0.f ? 1 : -1;
                                }
                            }
                        }
                    }
                    area_mesh->supported_floor.resize(count);
                    std::vector<bool> classified(count);
                    for (std::size_t i = 0; i < count; ++i) {
                        if (classified[i] || std::abs(normal_y[i]) <= .85f) continue;
                        std::vector<std::size_t> surface{i};
                        classified[i] = true;
                        int votes = 0;
                        for (std::size_t j = 0; j < surface.size(); ++j) {
                            const auto face = surface[j];
                            votes += floor_votes[face];
                            for (const auto next : surface_links[face]) {
                                if (classified[next]) continue;
                                classified[next] = true;
                                surface.push_back(next);
                            }
                        }
                        if (votes > 0) {
                            for (const auto face : surface) area_mesh->supported_floor[face] = true;
                        }
                    }
                    const auto local_inward = area_mesh->wall_inward;
                    for (std::size_t i = 0; i < wall_normals.size(); ++i) {
                        const auto& n = wall_normals[i];
                        if (n.x == 0.f && n.z == 0.f) continue;
                        const auto& t = area_mesh->triangles[i];
                        const std::array<u32, 3> indices{
                            canonical[t.a], canonical[t.b], canonical[t.c]};
                        float lowest = local_inward[i] ? wall_heights[i]
                                                      : std::numeric_limits<float>::infinity();
                        for (std::size_t j = 0; j < wall_normals.size(); ++j) {
                            if (!local_inward[j] || wall_heights[j] >= lowest) continue;
                            const auto& m = wall_normals[j];
                            const float alignment = n.x*m.x + n.y*m.y + n.z*m.z;
                            // When the face has no reliable local side, allow an
                            // adjoining wall to resolve a shallow bend in the lintel.
                            constexpr float cos_five_degrees = .99619f;
                            constexpr float cos_eight_degrees = .99027f;
                            if (std::abs(alignment) <
                                (local_inward[i] ? cos_five_degrees : cos_eight_degrees))
                                continue;
                            const auto& other = area_mesh->triangles[j];
                            const auto shared = std::count_if(indices.begin(), indices.end(),
                                [&](u32 vertex) {
                                    return vertex == canonical[other.a] ||
                                           vertex == canonical[other.b] ||
                                           vertex == canonical[other.c];
                                });
                            if (shared < 2) continue;
                            lowest = wall_heights[j];
                            area_mesh->wall_inward[i] = alignment > 0.f
                                ? local_inward[j] : -local_inward[j];
                        }
                    }
                }
                if (landing && host_.log) {
                    char record[512]{};
                    std::snprintf(record, sizeof record,
                        "MPR_LANDING_TRANSFORM|m=%.6g,%.6g,%.6g,%.6g,%.6g,%.6g,%.6g,%.6g,%.6g,%.6g,%.6g,%.6g|offset=%.6g,%.6g,%.6g",
                        area_transform[0], area_transform[1], area_transform[2], area_transform[3],
                        area_transform[4], area_transform[5], area_transform[6], area_transform[7],
                        area_transform[8], area_transform[9], area_transform[10], area_transform[11],
                        area_offset.x, area_offset.y, area_offset.z);
                    host_.log(host_.userdata, EDEN_DSMOD_LOG_INFO, record);
                }
                if (landing) result.landing_mesh = area_mesh;
                result.meshes.push_back({area_id, room->second,
                                         WorldFromRoomName(room->second),
                                         std::move(area_mesh), std::nullopt});
            }
            at += static_cast<std::size_t>(collision_size);
            if (room != room_labels.end()) {
                ++result.room_matches;
                if (result.room_matches <= 6) {
                    if (!result.matched_rooms.empty()) result.matched_rooms += " | ";
                    result.matched_rooms += room->second;
                }
            }
            if (i < 8) {
                if (!result.areas.empty()) result.areas += " | ";
                result.areas += std::to_string(area_index) + ": " +
                    (area_name.empty() ? "<unnamed>" : area_name);
            }
        }
        result.parsed_size = at;
        result.trailing_size = plain.size() - at;
        if (result.trailing_size >= 44) {
            // CGuiMapResourceData stream order: GUID, six floats, area table,
            // float3 vertices, then the typed u16 outline index buffers.
            std::size_t cursor = at + 40;
            u32 last_count = 0;
            auto take = [&](std::size_t bytes) {
                if (bytes > plain.size() - cursor) return false;
                cursor += bytes;
                return true;
            };
            auto count = [&](u32& value) {
                if (!take(4)) return false;
                value = dsmod_sdk::Le32(plain.data() + cursor - 4);
                last_count = value;
                return true;
            };
            auto array = [&](std::size_t stride, u32 limit) {
                u32 size = 0;
                return count(size) && size <= limit && take(std::size_t(size) * stride);
            };
            const char* stage = "area-count";
            u32 areas = 0, vertices = 0, buffers = 0;
            struct OutlineAreaProbe {
                u32 index{};
                u32 base_vertex{};
                std::array<std::pair<u16, u16>, 2> ranges{};
                std::array<std::array<std::pair<u16, u16>, 2>, 4> surface_ranges{};
            };
            std::vector<OutlineAreaProbe> area_ranges;
            std::array<std::size_t, 2> index_offsets{};
            std::array<u32, 2> index_counts{};
            std::size_t vertex_offset = 0;
            std::string sizes;
            bool valid = count(areas) && areas == result.area_count;
            u32 table_entries = 0;
            for (u32 i = 0; valid && i < areas; ++i) {
                u32 groups = 0;
                stage = "surface-group-count";
                const std::size_t area_start = cursor;
                valid = take(32) && count(groups) && groups <= 4;
                if (!valid) break;
                OutlineAreaProbe area{};
                area.index = dsmod_sdk::Le32(plain.data() + area_start);
                area.base_vertex = dsmod_sdk::Le32(plain.data() + area_start + 28);
                stage = "surface-ranges";
                for (u32 group = 0; valid && group < groups; ++group) {
                    u32 range_count = 0;
                    valid = count(range_count) && range_count <= area.surface_ranges[group].size();
                    for (u32 type = 0; valid && type < range_count; ++type) {
                        valid = take(4);
                        if (valid) area.surface_ranges[group][type] = {
                            dsmod_sdk::Le16(plain.data() + cursor - 4),
                            dsmod_sdk::Le16(plain.data() + cursor - 2)};
                    }
                }
                if (!valid) break;
                stage = "outline-ranges";
                u32 range_count = 0;
                valid = count(range_count) && range_count <= area.ranges.size();
                for (u32 j = 0; valid && j < range_count; ++j) {
                    valid = take(4);
                    if (valid) area.ranges[j] = {
                        dsmod_sdk::Le16(plain.data() + cursor - 4),
                        dsmod_sdk::Le16(plain.data() + cursor - 2)};
                }
                if (!valid) break;
                stage = "area-float-table";
                valid = array(4, 4);
                if (valid) {
                    area_ranges.push_back(area);
                    ++table_entries;
                }
            }
            if (valid) {
                stage = "vertices";
                valid = count(vertices);
                vertex_offset = cursor;
                valid = valid && vertices > 0 &&
                    vertices <= (plain.size() - cursor) / 12 &&
                    take(std::size_t(vertices) * 12);
            }
            if (valid) {
                stage = "outline-buffers";
                valid = count(buffers) && buffers > 0 && buffers <= 2;
                for (u32 i = 0; valid && i < buffers; ++i) {
                    u32 indices = 0;
                    valid = count(indices) && indices <= (plain.size() - cursor) / 2;
                    if (!valid) break;
                    index_offsets[i] = cursor;
                    index_counts[i] = indices;
                    valid = take(std::size_t(indices) * 2);
                    if (valid) sizes += (i ? "," : "") + std::to_string(indices);
                }
            }
            if (valid) {
                Id render_world{};
                std::memcpy(render_world.data(), plain.data() + at, render_world.size());
                auto& outlines = result.outlines[render_world];
                for (const auto& area : area_ranges) {
                    auto segments = std::make_shared<OutlineSegments>();
                    bool room_valid = area.base_vertex < vertices;
                    for (u32 i = 0; i < buffers; ++i) {
                        const auto [first, length] = area.ranges[i];
                        const bool bounded = u32(first) + length <= index_counts[i];
                        room_valid = room_valid && bounded && !(length & 1);
                        for (u32 j = 0; room_valid && j < length; j += 2) {
                            Vec3 points[2]{};
                            for (u32 k = 0; k < 2; ++k) {
                                const u32 index = dsmod_sdk::Le16(plain.data() +
                                    index_offsets[i] + 2 * (u32(first) + j + k));
                                if (index >= vertices - area.base_vertex) {
                                    room_valid = false;
                                    break;
                                }
                                const auto* p = plain.data() + vertex_offset +
                                    12 * (area.base_vertex + index);
                                points[k] = {LeF32(p), LeF32(p + 4), LeF32(p + 8)};
                                room_valid = room_valid && std::isfinite(points[k].x) &&
                                    std::isfinite(points[k].y) && std::isfinite(points[k].z);
                            }
                            if (room_valid) segments->emplace_back(points[0], points[1]);
                        }
                    }
                    if (room_valid && !segments->empty())
                        outlines.try_emplace(area.index, std::move(segments));
                }
            }
            const std::string summary = "MPR_OUTLINE_LAYOUT|stage=" +
                std::string(valid ? "framed" : stage) + "|areas=" + std::to_string(areas) +
                "|vertices=" + std::to_string(vertices) + "|buffers=" +
                std::to_string(buffers) + "|indices=" + sizes + "|cursor=" +
                std::to_string(cursor - at) + "|area_records=" +
                std::to_string(table_entries) + "|last_count=" + std::to_string(last_count);
            if (host_.log) host_.log(host_.userdata, EDEN_DSMOD_LOG_INFO, summary.c_str());
            if (valid) {
                // CGuiMapResourceData reads the surface buffers after the outlines.
                const auto start = cursor;
                u32 directions = 0;
                std::array<std::array<std::pair<std::size_t, u32>, 2>, 4> surfaces{};
                bool framed = count(directions) && directions > 0 && directions <= surfaces.size();
                std::string counts;
                for (u32 direction = 0; framed && direction < directions; ++direction) {
                    u32 types = 0;
                    framed = count(types) && types <= surfaces[direction].size();
                    for (u32 type = 0; framed && type < types; ++type) {
                        u32 indices = 0;
                        framed = count(indices) && indices <= (plain.size() - cursor) / 2;
                        if (!framed) break;
                        surfaces[direction][type] = {cursor, indices};
                        framed = take(std::size_t(indices) * 2);
                        counts += "/" + std::to_string(indices);
                    }
                }
                u32 nonempty = 0, out_of_bounds = 0, non_triangular = 0, bad_vertex = 0;
                if (framed) {
                    for (const auto& area : area_ranges) {
                        for (u32 direction = 0; direction < directions; ++direction) {
                            for (u32 type = 0; type < surfaces[direction].size(); ++type) {
                                const auto [first, length] = area.surface_ranges[direction][type];
                                if (!length) continue;
                                ++nonempty;
                                const auto [offset, indices] = surfaces[direction][type];
                                if (u32(first) + length > indices) {
                                    ++out_of_bounds;
                                    continue;
                                }
                                if (length % 3) ++non_triangular;
                                for (u32 i = 0; i < length; ++i) {
                                    const u32 vertex = dsmod_sdk::Le16(
                                        plain.data() + offset + 2 * (u32(first) + i));
                                    if (area.base_vertex >= vertices ||
                                        vertex >= vertices - area.base_vertex) {
                                        ++bad_vertex;
                                        break;
                                    }
                                }
                            }
                        }
                    }
                }
                u32 authored_rooms = 0;
                if (framed && !out_of_bounds && !non_triangular && !bad_vertex) {
                    Id render_world{};
                    std::memcpy(render_world.data(), plain.data() + at, render_world.size());
                    auto& rooms = result.surfaces[render_world];
                    using WoundTriangle = std::array<u16, 3>;
                    for (const auto& area : area_ranges) {
                        std::array<std::vector<WoundTriangle>, 2> reference;
                        bool equivalent = true;
                        for (u32 direction = 0; equivalent && direction < directions; ++direction) {
                            for (u32 type = 0; type < 2; ++type) {
                                const auto [offset, indices] = surfaces[direction][type];
                                const auto [first, length] = area.surface_ranges[direction][type];
                                std::vector<WoundTriangle> triangles;
                                triangles.reserve(length / 3);
                                for (u32 j = 0; j < length; j += 3) {
                                    const auto* triangle = plain.data() + offset + 2 * (u32(first) + j);
                                    WoundTriangle t{dsmod_sdk::Le16(triangle),
                                        dsmod_sdk::Le16(triangle + 2), dsmod_sdk::Le16(triangle + 4)};
                                    // Rotate the indices to compare order-independent
                                    // triangle sets while preserving orientation.
                                    std::rotate(t.begin(), std::min_element(t.begin(), t.end()), t.end());
                                    triangles.push_back(t);
                                }
                                std::sort(triangles.begin(), triangles.end());
                                if (direction == 0) reference[type] = std::move(triangles);
                                else if (triangles != reference[type]) equivalent = false;
                            }
                        }
                        if (!equivalent || reference[0].empty()) continue;
                        auto faces = std::make_shared<AuthoredSurface>();
                        std::unordered_map<u16, u32> remap;
                        bool finite = true;
                        const auto vertex = [&](u16 index) {
                            const auto [it, added] = remap.try_emplace(
                                index, static_cast<u32>(faces->vertices.size()));
                            if (added) {
                                const auto* p = plain.data() + vertex_offset + 12 * (area.base_vertex + index);
                                const Vec3 v{LeF32(p), LeF32(p + 4), LeF32(p + 8)};
                                finite = finite && std::isfinite(v.x) &&
                                    std::isfinite(v.y) && std::isfinite(v.z);
                                faces->vertices.push_back(v);
                            }
                            return it->second;
                        };
                        for (u32 type = 0; type < 2; ++type) {
                            for (const auto& t : reference[type])
                                faces->triangles[type].push_back({vertex(t[0]), vertex(t[1]), vertex(t[2])});
                        }
                        for (u32 type = 0; type < 2; ++type) {
                            faces->normals[type].reserve(faces->triangles[type].size());
                            for (const auto& t : faces->triangles[type]) {
                                const auto& a = faces->vertices[t.a];
                                const auto& b = faces->vertices[t.b];
                                const auto& c = faces->vertices[t.c];
                                const Vec3 u{b.x-a.x, b.y-a.y, b.z-a.z};
                                const Vec3 v{c.x-a.x, c.y-a.y, c.z-a.z};
                                const Vec3 n{u.y*v.z-u.z*v.y, u.z*v.x-u.x*v.z,
                                             u.x*v.y-u.y*v.x};
                                const float length = std::hypot(n.x, n.y, n.z);
                                faces->normals[type].push_back(
                                    length > 0.f && std::isfinite(length)
                                        ? Vec3{n.x / length, n.y / length, n.z / length}
                                        : Vec3{});
                            }
                        }
                        if (finite && rooms.try_emplace(area.index, std::move(faces)).second)
                            ++authored_rooms;
                    }
                }
                const auto record = "MPR_SURFACE_LAYOUT|asset=" + asset.path +
                    "|framed=" + std::to_string(framed) +
                    "|directions=" + std::to_string(directions) + "|indices=" + counts +
                    "|ranges=" + std::to_string(nonempty) +
                    "|out_of_bounds=" + std::to_string(out_of_bounds) +
                    "|non_triangular=" + std::to_string(non_triangular) +
                    "|bad_vertex=" + std::to_string(bad_vertex) +
                    "|consumed=" + std::to_string(cursor - start) +
                    "|equivalent_rooms=" + std::to_string(authored_rooms);
                if (host_.log) host_.log(host_.userdata, EDEN_DSMOD_LOG_INFO, record.c_str());
            }
        }
        if (host_.log && result.trailing_size >= 32) {
            // Record the start of the render resource following the area array.
            // Keep the probe bounded independently of the size of the resource.
            const std::string record = "MPR_OUTLINE_RESOURCE|offset=" +
                std::to_string(at) + "|bytes=" + std::to_string(result.trailing_size) +
                "|header=" + HexPreview(plain.data() + at, result.trailing_size, 96);
            host_.log(host_.userdata, EDEN_DSMOD_LOG_INFO, record.c_str());
        }
        if (host_.log && have_main_plaza_id && result.trailing_size) {
            std::string occurrences;
            auto search_at = plain.cbegin() + static_cast<std::ptrdiff_t>(at);
            const auto search_end = plain.cend();
            std::size_t first_offset = plain.size();
            u32 occurrence_count = 0;
            while (search_at != search_end) {
                const auto found = std::search(search_at, search_end,
                                               main_plaza_id.cbegin(), main_plaza_id.cend());
                if (found == search_end) break;
                const std::size_t offset = static_cast<std::size_t>(
                    std::distance(plain.cbegin(), found));
                if (first_offset == plain.size()) first_offset = offset;
                if (occurrence_count < 16) {
                    if (!occurrences.empty()) occurrences += ",";
                    occurrences += std::to_string(offset);
                }
                ++occurrence_count;
                search_at = found + 1;
            }
            const std::size_t preview_at = first_offset != plain.size()
                ? (first_offset >= 64 ? first_offset - 64 : at) : at;
            const std::size_t preview_size = std::min<std::size_t>(
                640, plain.size() - preview_at);
            const std::string record =
                "MPR_CMAP_MAPPABLE_PROBE|area_guid=" + HexId(main_plaza_id) +
                "|trailing_at=" + std::to_string(at) +
                "|occurrence_count=" + std::to_string(occurrence_count) +
                "|occurrences=" + (occurrences.empty() ? "none" : occurrences) +
                "|preview_at=" + std::to_string(preview_at) +
                "|preview=" + HexPreview(plain.data() + preview_at, preview_size, preview_size);
            host_.log(host_.userdata, EDEN_DSMOD_LOG_INFO, record.c_str());
        }
        if (result.trailing_size) {
            result.trailing_hex = HexPreview(plain.data() + at, result.trailing_size);
            result.valid = true;
            result.state = "CMAP area array validated; trailing resource metadata remains opaque.";
            return result;
        }
        if (result.areas.empty()) result.areas = "No area records";
        result.valid = true;
        result.state = "CMAP decoded and every area record passed bounds validation.";
        return result;
    }

    bool ReadRoomDocks(const Room& room,
                       const std::unordered_map<Id, std::string, IdHash>& room_labels,
                       DockStats& stats, std::vector<DockLink>& dock_links,
                       std::vector<LinkedDoorRect>& linked_doors,
                       std::unordered_map<Id, u32, IdHash>& upgrades,
                       std::unordered_map<Id, Id, IdHash>& collection_relays) const {
        std::vector<u8> plain;
        if (ReadPackedAsset(room, plain)) return false;
        if (plain.size() < 32 || std::memcmp(plain.data(), "RFRM", 4) ||
            std::memcmp(plain.data() + 0x14, "ROOM", 4) ||
            dsmod_sdk::Le32(plain.data() + 0x18) != room.reader_version ||
            dsmod_sdk::Le32(plain.data() + 0x1c) != room.writer_version)
            return false;

        struct ChunkRange {
            std::array<char, 5> id{};
            std::size_t begin{};
            std::size_t end{};
        };
        struct DockRef {
            u16 entry{};
            std::array<Id, 4> ids{};
        };
        struct HeaderRef {
            u32 property{};
            u32 instance{};
        };
        struct ComponentRef {
            u32 type{};
            u32 property{};
            u32 instance{};
        };
        struct ObjectGroup {
            Id id{};
            std::vector<ComponentRef> components;
        };
        std::vector<ChunkRange> chunks;
        std::vector<ChunkRange> sden_chunks;
        std::vector<ChunkRange> idta_chunks;
        std::vector<DockRef> dock_refs;
        std::unordered_map<Id, HeaderRef, IdHash> header_refs;
        std::vector<ComponentRef> component_refs;
        std::vector<std::vector<ComponentRef>> component_groups;
        std::vector<ObjectGroup> object_groups;
        u32 property_count = 0;
        std::function<bool(std::size_t, std::size_t)> walk;
        walk = [&](std::size_t begin, std::size_t end) -> bool {
            std::size_t at = begin;
            while (at < end) {
                if (stop_.load(std::memory_order_relaxed)) return false;
                if (end - at < 4) return false;
                if (!std::memcmp(plain.data() + at, "RFRM", 4)) {
                    if (end - at < 32) return false;
                    const u64 nested_size = dsmod_sdk::Le64(plain.data() + at + 4);
                    if (nested_size > end - at - 32) return false;
                    if (!walk(at + 32, at + 32 + static_cast<std::size_t>(nested_size)))
                        return false;
                    at += 32 + static_cast<std::size_t>(nested_size);
                    continue;
                }
                // Remastered chunk descriptor: FourCC, payload size, unknown u32,
                // prefix/skip size, prefix bytes, then the payload.
                if (end - at < 24) return false;
                const u64 payload_size = dsmod_sdk::Le64(plain.data() + at + 4);
                const u64 skip = dsmod_sdk::Le64(plain.data() + at + 16);
                if (skip > end - at - 24) return false;
                const std::size_t payload_at = at + 24 + static_cast<std::size_t>(skip);
                if (payload_size > end - payload_at) return false;
                ChunkRange range{};
                std::memcpy(range.id.data(), plain.data() + at, 4);
                range.begin = payload_at;
                range.end = payload_at + static_cast<std::size_t>(payload_size);
                chunks.push_back(range);
                if (!std::memcmp(plain.data() + at, "SDHR", 4)) {
                    if (payload_size < 12) return false;
                    property_count = dsmod_sdk::Le32(plain.data() + payload_at);
                    const u32 data_len = dsmod_sdk::Le32(plain.data() + payload_at + 8);
                    const u64 required = 12 + u64(data_len) * 24;
                    if (required > payload_size) return false;
                    const std::size_t guid_at = payload_at + 12;
                    const std::size_t property_at = guid_at + std::size_t(data_len) * 16;
                    const std::size_t instance_at = property_at + std::size_t(data_len) * 4;
                    for (u32 i = 0; i < data_len; ++i) {
                        Id id{};
                        std::memcpy(id.data(), plain.data() + guid_at + std::size_t(i) * 16, 16);
                        header_refs[id] = {
                            dsmod_sdk::Le32(plain.data() + property_at + std::size_t(i) * 4),
                            dsmod_sdk::Le32(plain.data() + instance_at + std::size_t(i) * 4)};
                    }
                } else if (!std::memcmp(plain.data() + at, "SDEN", 4)) {
                    sden_chunks.push_back(range);
                } else if (!std::memcmp(plain.data() + at, "IDTA", 4)) {
                    idta_chunks.push_back(range);
                } else if (!std::memcmp(plain.data() + at, "COMP", 4)) {
                    if (payload_size % 12) return false;
                    std::vector<ComponentRef> group;
                    group.reserve(static_cast<std::size_t>(payload_size / 12));
                    for (std::size_t i = 0; i < payload_size; i += 12) {
                        const u8* component = plain.data() + payload_at + i;
                        const ComponentRef ref{dsmod_sdk::Le32(component),
                                               dsmod_sdk::Le32(component + 4),
                                               dsmod_sdk::Le32(component + 8)};
                        component_refs.push_back(ref);
                        group.push_back(ref);
                    }
                    component_groups.push_back(std::move(group));
                } else if (!std::memcmp(plain.data() + at, "GGOB", 4)) {
                    if (payload_size < 18) return false;
                    ObjectGroup group{};
                    std::memcpy(group.id.data(), plain.data() + payload_at,
                                group.id.size());
                    const u16 count = dsmod_sdk::Le16(plain.data() + payload_at + 16);
                    if (u64(count) * 12 + 18 > payload_size) return false;
                    group.components.reserve(count);
                    for (u16 i = 0; i < count; ++i) {
                        const u8* component = plain.data() + payload_at + 18 +
                                              std::size_t(i) * 12;
                        group.components.push_back({dsmod_sdk::Le32(component),
                                                    dsmod_sdk::Le32(component + 4),
                                                    dsmod_sdk::Le32(component + 8)});
                    }
                    object_groups.push_back(std::move(group));
                }
                if (!std::memcmp(plain.data() + at, "DOCK", 4)) {
                    if (payload_size < 2) return false;
                    const u16 count = dsmod_sdk::Le16(plain.data() + payload_at);
                    if (u64(count) * 68 + 2 > payload_size) return false;
                    ++stats.dock_chunks;
                    stats.entries += count;
                    for (u16 i = 0; i < count; ++i) {
                        const u8* entry = plain.data() + payload_at + 2 + std::size_t(i) * 68;
                        DockRef ref{};
                        ref.entry = i;
                        std::string matches;
                        for (std::size_t field = 0; field < ref.ids.size(); ++field) {
                            std::memcpy(ref.ids[field].data(), entry + field * 16, 16);
                            const auto found = room_labels.find(ref.ids[field]);
                            if (found != room_labels.end()) {
                                ++stats.room_id_matches[field];
                                if (!matches.empty()) matches += ",";
                                matches += char('A' + field);
                                matches += "=" + found->second;
                            }
                        }
                        if (host_.log && !matches.empty()) {
                            const std::string record = "MPR_ROOM_DOCK|room=" + room.name +
                                "|entry=" + std::to_string(i) + "|matches=" + matches +
                                "|types=" + std::to_string(dsmod_sdk::Le16(entry + 64)) + "," +
                                std::to_string(dsmod_sdk::Le16(entry + 66));
                            host_.log(host_.userdata, EDEN_DSMOD_LOG_INFO, record.c_str());
                        }
                        dock_refs.push_back(ref);
                    }
                }
                at = payload_at + static_cast<std::size_t>(payload_size);
            }
            return at == end;
        };

        const u64 form_size = dsmod_sdk::Le64(plain.data() + 4);
        if (form_size > plain.size() - 32 || !walk(32, 32 + static_cast<std::size_t>(form_size)))
            return false;
        const bool log_room_details = room.name == "Chozo Ruins / 1_mainplaza" ||
                                      room.name == "Chozo Ruins / generic_x04";
        if (host_.log && log_room_details) {
            std::unordered_map<std::string, std::size_t> chunk_counts;
            for (const auto& chunk : chunks)
                ++chunk_counts[std::string(chunk.id.data(), 4)];
            std::string census;
            for (const auto& [id, count] : chunk_counts) {
                if (!census.empty()) census += ",";
                census += id + ":" + std::to_string(count);
            }
            const std::string record = "MPR_ROOM_CHUNK_CENSUS|room=" + room.name +
                "|chunks=" + std::to_string(chunks.size()) +
                "|comp_groups=" + std::to_string(component_groups.size()) +
                "|ggob_groups=" + std::to_string(object_groups.size()) +
                "|types=" + census;
            host_.log(host_.userdata, EDEN_DSMOD_LOG_INFO, record.c_str());
        }
        // DOCK is only an area-adjacency graph. Probe actual DoorMP1/DockDoor entity
        // component groups separately so doorless transitions are not promoted to map
        // doors. This diagnostic emits transforms, component identities, bounded sizes,
        // and a short scalar prefix; it never retains or packages a ROOM resource.
        constexpr u32 kEntityProperties = 0x749749f1;
        constexpr u32 kPickupMp1 = 0x36386a69;
        // Read IDTA SConnection targets. The fixed prefix is event, action,
        // target GUID, and two flag bytes, followed by the two payloads.
        const auto connection_targets = [&](const ChunkRange& range, u32 event, u32 action) {
            std::vector<Id> targets;
            const u8* data = plain.data() + range.begin;
            const std::size_t size = range.end - range.begin;
            if (size < 26) return targets;
            std::size_t at = 24;
            if (dsmod_sdk::Le32(data + 16) == UINT32_MAX) {
                const u32 length = dsmod_sdk::Le32(data + 20);
                if (length > size - at - 2) return targets;
                at += length;
            }
            const auto count = dsmod_sdk::Le16(data + at);
            at += 2;
            const auto skip_payload = [&]() {
                if (size - at < 4) return false;
                const u32 present = dsmod_sdk::Le32(data + at);
                at += 4;
                if (!present) return true;
                if (size - at < 2) return false;
                const u16 allocation_count = dsmod_sdk::Le16(data + at);
                at += 2;
                if (allocation_count > size - at) return false;
                at += allocation_count;
                if (size - at < 4) return false;
                const u32 payload_size = dsmod_sdk::Le32(data + at);
                at += 4;
                if (payload_size > size - at) return false;
                at += payload_size;
                return true;
            };
            for (u16 i = 0; i < count; ++i) {
                if (size - at < 26) return std::vector<Id>{};
                if (dsmod_sdk::Le32(data + at) == event &&
                    dsmod_sdk::Le32(data + at + 4) == action) {
                    Id target{};
                    std::memcpy(target.data(), data + at + 8, target.size());
                    targets.push_back(target);
                }
                at += 26;
                if (!skip_payload() || !skip_payload() || size - at < 19)
                    return std::vector<Id>{};
                at += 19;
            }
            return targets;
        };
        constexpr u32 kMemoryRelayMp1 = 0x1205609a;
        std::unordered_map<Id, std::vector<Id>, IdHash> relay_disable_targets;
        for (const auto& component : component_refs) {
            if (component.type != kMemoryRelayMp1 || component.instance >= idta_chunks.size())
                continue;
            const auto& range = idta_chunks[component.instance];
            auto targets = connection_targets(range, 0xe425a59e, 0x723fa66f);
            if (targets.empty()) continue;
            Id relay{};
            std::memcpy(relay.data(), plain.data() + range.begin, relay.size());
            relay_disable_targets.emplace(relay, std::move(targets));
        }
        {
            // Layer pickups live in COMP even when there is no GGOB record.
            // Read their own IDTA identity before trying to pair a transform.
            std::unordered_set<u32> seen_pickups;
            for (const auto& pickup : component_refs) {
                if (pickup.type != kPickupMp1 || pickup.property >= sden_chunks.size() ||
                    pickup.instance >= idta_chunks.size() ||
                    !seen_pickups.insert(pickup.instance).second) continue;
                const auto& data = sden_chunks[pickup.property];
                const auto& instance = idta_chunks[pickup.instance];
                const auto* p = plain.data() + data.begin;
                const auto size = data.end - data.begin;
                if (size < 6 || instance.end - instance.begin < 16 ||
                    dsmod_sdk::Le32(p) != kPickupMp1) continue;
                u32 item = 0, capacity = 0;
                bool have_item = false, have_capacity = false, valid = true;
                std::size_t cursor = 6;
                for (u16 i = 0, fields = dsmod_sdk::Le16(p + 4); i < fields; ++i) {
                    if (size - cursor < 6) { valid = false; break; }
                    const u32 field = dsmod_sdk::Le32(p + cursor);
                    const u16 length = dsmod_sdk::Le16(p + cursor + 4);
                    cursor += 6;
                    if (length > size - cursor) { valid = false; break; }
                    if (field == 0xc79794ee && length == 4) {
                        item = dsmod_sdk::Le32(p + cursor);
                        have_item = true;
                    }
                    if (field == 0x76be91d5 && length == 4) {
                        capacity = dsmod_sdk::Le32(p + cursor);
                        have_capacity = true;
                    }
                    cursor += length;
                }
                const bool shrine = room.name == "Chozo Ruins / 1a_morphball_shrine";
                const bool reference_room = shrine || room.name == "Chozo Ruins / 19_hivetotem";
                const bool upgrade_by_type = have_item &&
                    (item == kEnergyTankItem || IsMajorPickup(item));
                if (!valid || cursor != size || (!reference_room && !capacity && !upgrade_by_type))
                    continue;
                Id id{};
                std::memcpy(id.data(), plain.data() + instance.begin, id.size());
                if (have_item && item != 16 && !IsZero(id) &&
                    (upgrade_by_type || (have_capacity && capacity)))
                    upgrades.emplace(id, item);
                if (upgrades.contains(id)) {
                    Id verified_relay{};
                    for (const auto& relay : connection_targets(instance, 0x3d534bc3, 0x326ddb0d)) {
                        const auto reverse = relay_disable_targets.find(relay);
                        if (reverse == relay_disable_targets.end() ||
                            std::find(reverse->second.begin(), reverse->second.end(), id) ==
                                reverse->second.end()) continue;
                        if (!IsZero(verified_relay) && verified_relay != relay) {
                            verified_relay = {};
                            break;
                        }
                        verified_relay = relay;
                    }
                    if (!IsZero(verified_relay)) collection_relays.emplace(id, verified_relay);
                }
                if (!host_.log) continue;
                char record[448]{};
                std::snprintf(record, sizeof record,
                    "MPR_PICKUP_LAYER|room=%s|instance=%u|id=%s|item=%u|item_present=%d|capacity=%u|capacity_present=%d",
                    room.name.c_str(), pickup.instance, HexId(id).c_str(), item,
                    int(have_item), capacity, int(have_capacity));
                host_.log(host_.userdata, EDEN_DSMOD_LOG_INFO, record);
                if (!reference_room) continue;
                if (have_item && ((shrine && item == 16) || (!shrine && capacity))) {
                    for (const auto& layer : component_groups) {
                        const auto it = std::find_if(layer.begin(), layer.end(),
                            [&](const ComponentRef& ref) {
                                return ref.type == kPickupMp1 && ref.instance == pickup.instance;
                            });
                        if (it == layer.end()) continue;
                        const auto center = std::distance(layer.begin(), it);
                        // The pickup constructor receives its owner transform.
                        // Print the nearest entity on either side of this component
                        // in the layer to test the serialized ownership boundary.
                        std::array<std::ptrdiff_t, 2> nearest{-1, -1};
                        for (std::ptrdiff_t i = 0; i < std::ssize(layer); ++i) {
                            if (layer[i].type != kEntityProperties) continue;
                            if (i < center) nearest[0] = i;
                            if (i > center) { nearest[1] = i; break; }
                        }
                        for (const auto i : nearest) {
                            if (i < 0) continue;
                            const auto& ref = layer[i];
                            if (ref.type != kEntityProperties || ref.property >= sden_chunks.size())
                                continue;
                            const auto& entity = sden_chunks[ref.property];
                            const auto* e = plain.data() + entity.begin;
                            if (entity.end - entity.begin < 18 ||
                                dsmod_sdk::Le32(e) != kEntityProperties) continue;
                            const Vec3 local{LeF32(e + 6), LeF32(e + 10), LeF32(e + 14)};
                            if (!std::isfinite(local.x) || !std::isfinite(local.y) ||
                                !std::isfinite(local.z)) continue;
                            std::snprintf(record, sizeof record,
                                "MPR_PICKUP_OWNER_CANDIDATE|room=%s|pickup=%u|entity=%u|delta=%lld|local=%.3f,%.3f,%.3f",
                                room.name.c_str(), pickup.instance, ref.instance,
                                static_cast<long long>(i - center), local.x, local.y, local.z);
                            host_.log(host_.userdata, EDEN_DSMOD_LOG_INFO, record);
                        }
                    }
                }
                // Only report placements reached through an explicit instance
                // reference. Component ordering does not establish ownership.
                std::unordered_set<u32> placements;
                for (std::size_t pos = instance.begin + 16;
                     instance.end - pos >= 16; ++pos) {
                    Id reference{};
                    std::memcpy(reference.data(), plain.data() + pos, reference.size());
                    const auto found = header_refs.find(reference);
                    if (found == header_refs.end() ||
                        found->second.property >= sden_chunks.size()) continue;
                    const auto& entity = sden_chunks[found->second.property];
                    const auto* e = plain.data() + entity.begin;
                    if (entity.end - entity.begin < 18 ||
                        dsmod_sdk::Le32(e) != kEntityProperties ||
                        !placements.insert(found->second.instance).second) continue;
                    const Vec3 local{LeF32(e + 6), LeF32(e + 10), LeF32(e + 14)};
                    if (!std::isfinite(local.x) || !std::isfinite(local.y) ||
                        !std::isfinite(local.z)) continue;
                    std::snprintf(record, sizeof record,
                        "MPR_PICKUP_PLACEMENT|room=%s|pickup=%u|entity=%u|local=%.3f,%.3f,%.3f",
                        room.name.c_str(), pickup.instance, found->second.instance,
                        local.x, local.y, local.z);
                    host_.log(host_.userdata, EDEN_DSMOD_LOG_INFO, record);
                }
            }
            for (const auto& group : object_groups) {
                const ComponentRef* entity = nullptr;
                const ComponentRef* pickup = nullptr;
                for (const auto& component : group.components) {
                    if (component.type == kEntityProperties) entity = &component;
                    if (component.type == kPickupMp1) pickup = &component;
                }
                if (!entity || !pickup || entity->property >= sden_chunks.size() ||
                    pickup->property >= sden_chunks.size()) continue;
                const auto& placement = sden_chunks[entity->property];
                const auto& properties = sden_chunks[pickup->property];
                const auto* e = plain.data() + placement.begin;
                const auto* p = plain.data() + properties.begin;
                const auto size = properties.end - properties.begin;
                if (placement.end - placement.begin < 18 || size < 6 ||
                    dsmod_sdk::Le32(e) != kEntityProperties || dsmod_sdk::Le32(p) != kPickupMp1)
                    continue;
                std::size_t cursor = 6;
                u32 item = 0, capacity = 0;
                bool have_item = false;
                for (u16 i = 0, count = dsmod_sdk::Le16(p + 4); i < count; ++i) {
                    if (size - cursor < 6) break;
                    const u32 field = dsmod_sdk::Le32(p + cursor);
                    const u16 length = dsmod_sdk::Le16(p + cursor + 4);
                    cursor += 6;
                    if (length > size - cursor) break;
                    if (length == 4 && field == 0xc79794ee) {
                        item = dsmod_sdk::Le32(p + cursor);
                        have_item = true;
                    }
                    if (length == 4 && field == 0x76be91d5)
                        capacity = dsmod_sdk::Le32(p + cursor);
                    cursor += length;
                }
                const Vec3 position{LeF32(e + 6), LeF32(e + 10), LeF32(e + 14)};
                if (!have_item || cursor != size || !std::isfinite(position.x) ||
                    !std::isfinite(position.y) || !std::isfinite(position.z)) continue;
                char record[384]{};
                std::snprintf(record, sizeof record,
                    "MPR_PICKUP_CANDIDATE|room=%s|group=%s|item=%u|capacity=%u|local=%.3f,%.3f,%.3f",
                    room.name.c_str(), HexId(group.id).c_str(), item, capacity,
                    position.x, position.y, position.z);
                host_.log(host_.userdata, EDEN_DSMOD_LOG_INFO, record);
            }
        }
        constexpr u32 kDockDoor = 0xae371a20;
        constexpr u32 kDoorMp1 = 0x564a1641;
        constexpr u32 kDamageableTriggerMp1 = 0xdcb49607;
        constexpr u32 kNotStdDockMp1 = 0x03168fe6;
        // COMP is an ordered layer component stream. Report a bounded neighborhood
        // around each actual door and the nearest transform components on either side.
        // This tests object-boundary ordering without assigning either transform yet.
        for (std::size_t group_index = 0; group_index < component_groups.size();
             ++group_index) {
          const auto& group = component_groups[group_index];
          for (std::size_t door_index = 0; door_index < group.size(); ++door_index) {
            const auto& door = group[door_index];
            if (door.type != kDoorMp1 && door.type != kDockDoor) continue;
            std::string window;
            const std::size_t first = door_index > 8 ? door_index - 8 : 0;
            const std::size_t last = std::min(group.size(), door_index + 9);
            for (std::size_t i = first; i < last; ++i) {
                char value[80]{};
                std::snprintf(value, sizeof value, "%s%+d=%08x:p%u:i%u",
                              window.empty() ? "" : ",",
                              static_cast<int>(i) - static_cast<int>(door_index),
                              group[i].type, group[i].property, group[i].instance);
                window += value;
            }
            auto describe_entity = [&](std::size_t index) {
                std::string result = "none";
                const auto& entity = group[index];
                if (entity.property >= sden_chunks.size()) return result;
                const auto& sden = sden_chunks[entity.property];
                if (sden.end - sden.begin < 42 ||
                    dsmod_sdk::Le32(plain.data() + sden.begin) != kEntityProperties)
                    return result;
                const Vec3 position{LeF32(plain.data() + sden.begin + 6),
                                    LeF32(plain.data() + sden.begin + 10),
                                    LeF32(plain.data() + sden.begin + 14)};
                const Vec3 rotation{LeF32(plain.data() + sden.begin + 18),
                                    LeF32(plain.data() + sden.begin + 22),
                                    LeF32(plain.data() + sden.begin + 26)};
                char value[256]{};
                std::snprintf(value, sizeof value,
                              "d%+d:p%u:i%u:pos%.3f,%.3f,%.3f:rot%.3f,%.3f,%.3f",
                              static_cast<int>(index) - static_cast<int>(door_index),
                              entity.property, entity.instance,
                              position.x, position.y, position.z,
                              rotation.x, rotation.y, rotation.z);
                return std::string(value);
            };
            std::string previous = "none";
            for (std::size_t i = door_index; i-- > 0;) {
                if (group[i].type == kEntityProperties) {
                    previous = describe_entity(i);
                    break;
                }
            }
            std::string next = "none";
            for (std::size_t i = door_index + 1; i < group.size(); ++i) {
                if (group[i].type == kEntityProperties) {
                    next = describe_entity(i);
                    break;
                }
            }
            if (host_.log && log_room_details) {
                char record[1800]{};
                std::snprintf(record, sizeof record,
                              "MPR_ROOM_DOOR_ORDER|room=%s|group=%u|door_index=%u|door_instance=%u|previous=%s|next=%s|window=%s",
                              room.name.c_str(), static_cast<unsigned>(group_index),
                              static_cast<unsigned>(door_index), door.instance,
                              previous.c_str(), next.c_str(), window.c_str());
                host_.log(host_.userdata, EDEN_DSMOD_LOG_INFO, record);
            }
            // In Nursery Access the paired door objects share every property record
            // except DamageableTriggerMP1. Decode that differing record's top-level
            // property framing so position/orientation and shield class can be located
            // by comparison without dumping the ROOM resource.
            if (host_.log && room.name == "Chozo Ruins / generic_x04" &&
                door_index + 1 < group.size() &&
                group[door_index + 1].type == kDamageableTriggerMp1) {
                const auto& damageable = group[door_index + 1];
                if (damageable.property < sden_chunks.size()) {
                    const auto& sden = sden_chunks[damageable.property];
                    const std::size_t payload_size = sden.end - sden.begin;
                    std::string properties;
                    bool valid = payload_size >= 6 &&
                        dsmod_sdk::Le32(plain.data() + sden.begin) == kDamageableTriggerMp1;
                    u16 count = valid ? dsmod_sdk::Le16(plain.data() + sden.begin + 4) : 0;
                    std::size_t cursor = sden.begin + 6;
                    for (u16 property_index = 0; valid && property_index < count;
                         ++property_index) {
                        if (cursor + 6 > sden.end) {
                            valid = false;
                            break;
                        }
                        const u32 id = dsmod_sdk::Le32(plain.data() + cursor);
                        const u16 size = dsmod_sdk::Le16(plain.data() + cursor + 4);
                        cursor += 6;
                        if (cursor + size > sden.end) {
                            valid = false;
                            break;
                        }
                        char header[72]{};
                        std::snprintf(header, sizeof header, "%s%u:%08x:%u:",
                                      properties.empty() ? "" : ";",
                                      property_index, id, size);
                        properties += header;
                        properties += HexPreview(plain.data() + cursor, size, 48);
                        cursor += size;
                    }
                    char record[1900]{};
                    std::snprintf(record, sizeof record,
                                  "MPR_ROOM_DAMAGEABLE_PROPERTIES|room=%s|door_instance=%u|instance=%u|property=%u|size=%u|count=%u|valid=%s|consumed=%u|properties=%s",
                                  room.name.c_str(), door.instance, damageable.instance,
                                  damageable.property, static_cast<unsigned>(payload_size),
                                  count, valid && cursor == sden.end ? "yes" : "no",
                                  static_cast<unsigned>(cursor - sden.begin),
                                  properties.c_str());
                    host_.log(host_.userdata, EDEN_DSMOD_LOG_INFO, record);
                }
            }
          }
        }
        for (const auto& object : object_groups) {
          const ComponentRef* entity = nullptr;
          for (const auto& component : object.components)
              if (component.type == kEntityProperties) entity = &component;
          for (const auto& door : object.components) {
            if (door.type != kDoorMp1 && door.type != kDockDoor) continue;
            Vec3 position{}, rotation{};
            bool have_transform = false;
            if (entity && entity->property < sden_chunks.size()) {
                const auto& sden = sden_chunks[entity->property];
                if (sden.end - sden.begin >= 42 &&
                    dsmod_sdk::Le32(plain.data() + sden.begin) == kEntityProperties) {
                    position = {LeF32(plain.data() + sden.begin + 6),
                                LeF32(plain.data() + sden.begin + 10),
                                LeF32(plain.data() + sden.begin + 14)};
                    rotation = {LeF32(plain.data() + sden.begin + 18),
                                LeF32(plain.data() + sden.begin + 22),
                                LeF32(plain.data() + sden.begin + 26)};
                    have_transform = std::isfinite(position.x) &&
                        std::isfinite(position.y) && std::isfinite(position.z);
                }
            }
            std::string components;
            for (const auto& component : object.components) {
                char value[64]{};
                std::snprintf(value, sizeof value, "%s%08x:p%u:i%u",
                              components.empty() ? "" : ",", component.type,
                              component.property, component.instance);
                components += value;
            }
            if (host_.log && log_room_details) {
                char record[1400]{};
                std::snprintf(record, sizeof record,
                              "MPR_ROOM_DOOR_OBJECT|room=%s|id=%s|door_instance=%u|entity_instance=%u|transform=%s|position=%.6f,%.6f,%.6f|rotation=%.6f,%.6f,%.6f|components=%s",
                              room.name.c_str(), HexId(object.id).c_str(), door.instance,
                              entity ? entity->instance : 0,
                              have_transform ? "valid" : "missing",
                              position.x, position.y, position.z,
                              rotation.x, rotation.y, rotation.z,
                              components.c_str());
                host_.log(host_.userdata, EDEN_DSMOD_LOG_INFO, record);
            }
          }
        }
        // Original MP1 Dock data owns doorway position/scale and the connected area
        // indices. Decode the Remastered NotSTD_DockMP1 framing for the two comparison
        // rooms before using it for rendering or pairing it with DoorMP1 objects.
        if (host_.log && log_room_details) {
          struct DockGuidRef {
              u32 instance{};
              Id property_guid{};
              Id object_guid{};
              bool have_object_guid{};
          };
          std::vector<DockGuidRef> dock_guids;
          for (std::size_t group_index = 0; group_index < component_groups.size();
               ++group_index) {
            const auto& group = component_groups[group_index];
            for (const auto& dock : group) {
              if (dock.type != kNotStdDockMp1 || dock.property >= sden_chunks.size())
                  continue;
              const auto& sden = sden_chunks[dock.property];
              const std::size_t payload_size = sden.end - sden.begin;
              std::string properties;
              bool valid = payload_size >= 6 &&
                  dsmod_sdk::Le32(plain.data() + sden.begin) == kNotStdDockMp1;
              const u16 count = valid ? dsmod_sdk::Le16(plain.data() + sden.begin + 4) : 0;
              std::size_t cursor = sden.begin + 6;
              Id dock_guid{};
              bool have_dock_guid = false;
              for (u16 property_index = 0; valid && property_index < count;
                   ++property_index) {
                  if (cursor + 6 > sden.end) {
                      valid = false;
                      break;
                  }
                  const u32 id = dsmod_sdk::Le32(plain.data() + cursor);
                  const u16 size = dsmod_sdk::Le16(plain.data() + cursor + 4);
                  cursor += 6;
                  if (cursor + size > sden.end) {
                      valid = false;
                      break;
                  }
                  char header[72]{};
                  std::snprintf(header, sizeof header, "%s%u:%08x:%u:",
                                properties.empty() ? "" : ";",
                                property_index, id, size);
                  properties += header;
                  properties += HexPreview(plain.data() + cursor, size, 48);
                  if (id == 0xb0042d72 && size == dock_guid.size()) {
                      std::memcpy(dock_guid.data(), plain.data() + cursor,
                                  dock_guid.size());
                      have_dock_guid = true;
                  }
                  cursor += size;
              }
              char record[1900]{};
              std::snprintf(record, sizeof record,
                            "MPR_ROOM_DOCK_PROPERTIES|room=%s|group=%u|instance=%u|property=%u|size=%u|count=%u|valid=%s|consumed=%u|properties=%s",
                            room.name.c_str(), static_cast<unsigned>(group_index),
                            dock.instance, dock.property,
                            static_cast<unsigned>(payload_size), count,
                            valid && cursor == sden.end ? "yes" : "no",
                            static_cast<unsigned>(cursor - sden.begin),
                            properties.c_str());
              host_.log(host_.userdata, EDEN_DSMOD_LOG_INFO, record);
              if (have_dock_guid) {
                  DockGuidRef ref{};
                  ref.instance = dock.instance;
                  ref.property_guid = dock_guid;
                  if (dock.instance < idta_chunks.size()) {
                      const auto& idta = idta_chunks[dock.instance];
                      if (idta.end - idta.begin >= ref.object_guid.size()) {
                          std::memcpy(ref.object_guid.data(), plain.data() + idta.begin,
                                      ref.object_guid.size());
                          ref.have_object_guid = !IsZero(ref.object_guid);
                      }
                  }
                  dock_guids.push_back(ref);
              }
            }
          }
          // A real DoorMP1 should reference its Dock's unique GUID through component
          // instance/link data. Report every bounded recurrence with the component
          // types that own that property/instance index; do not infer a link from order.
          for (const auto& dock : dock_guids) {
              std::string occurrences;
              auto note = [&](const char* kind, std::size_t index,
                              const ChunkRange& chunk, bool by_instance) {
                  auto cursor = plain.cbegin() + static_cast<std::ptrdiff_t>(chunk.begin);
                  const auto finish = plain.cbegin() + static_cast<std::ptrdiff_t>(chunk.end);
                  while (cursor != finish) {
                      const auto found = std::search(cursor, finish,
                                                     dock.object_guid.cbegin(),
                                                     dock.object_guid.cend());
                      if (found == finish) break;
                      std::string types;
                      for (const auto& component : component_refs) {
                          if ((by_instance ? component.instance : component.property) != index)
                              continue;
                          char value[24]{};
                          std::snprintf(value, sizeof value, "%s%08x",
                                        types.empty() ? "" : ",", component.type);
                          types += value;
                      }
                      char value[160]{};
                      std::snprintf(value, sizeof value, "%s%s%u+%u[%s]",
                                    occurrences.empty() ? "" : ";", kind,
                                    static_cast<unsigned>(index),
                                    static_cast<unsigned>(found -
                                        (plain.cbegin() +
                                         static_cast<std::ptrdiff_t>(chunk.begin))),
                                    types.empty() ? "none" : types.c_str());
                      occurrences += value;
                      cursor = found + 1;
                  }
              };
              if (dock.have_object_guid) {
                  for (std::size_t i = 0; i < idta_chunks.size(); ++i)
                      note("I", i, idta_chunks[i], true);
                  for (std::size_t i = 0; i < sden_chunks.size(); ++i)
                      note("S", i, sden_chunks[i], false);
              }
              const std::string record = "MPR_ROOM_DOCK_GUID_XREF|room=" + room.name +
                  "|dock_instance=" + std::to_string(dock.instance) +
                  "|property_guid=" + HexId(dock.property_guid) +
                  "|object_guid=" + (dock.have_object_guid
                      ? HexId(dock.object_guid) : "none") + "|occurrences=" +
                  (occurrences.empty() ? "none" : occurrences);
              host_.log(host_.userdata, EDEN_DSMOD_LOG_INFO, record.c_str());
          }
        }
        // Resolve actual map doors from explicit script-object references. Each
        // NotSTD_DockMP1 owns a four-corner local doorway rectangle; DoorMP1's IDTA
        // record references the dock's IDTA object GUID. Only those linked rectangles
        // are promoted, so an unlinked open room transition is not drawn as a door.
        struct LocalDockRect {
            Id object_guid{};
            std::array<Vec3, 4> corners{};
            u32 instance{};
        };
        std::vector<LocalDockRect> local_docks;
        std::vector<ComponentRef> room_doors;
        for (const auto& group : component_groups) {
            for (const auto& component : group) {
                if (component.type == kDoorMp1)
                    room_doors.push_back(component);
                if (component.type != kNotStdDockMp1 ||
                    component.property >= sden_chunks.size() ||
                    component.instance >= idta_chunks.size())
                    continue;
                const auto& sden = sden_chunks[component.property];
                const auto& idta = idta_chunks[component.instance];
                if (sden.end - sden.begin < 6 || idta.end - idta.begin < 16 ||
                    dsmod_sdk::Le32(plain.data() + sden.begin) != kNotStdDockMp1)
                    continue;
                LocalDockRect dock{};
                dock.instance = component.instance;
                std::memcpy(dock.object_guid.data(), plain.data() + idta.begin,
                            dock.object_guid.size());
                const u16 count = dsmod_sdk::Le16(plain.data() + sden.begin + 4);
                std::size_t cursor = sden.begin + 6;
                bool valid = !IsZero(dock.object_guid);
                bool have_rectangle = false;
                for (u16 property_index = 0; valid && property_index < count;
                     ++property_index) {
                    if (cursor + 6 > sden.end) {
                        valid = false;
                        break;
                    }
                    const u32 id = dsmod_sdk::Le32(plain.data() + cursor);
                    const u16 size = dsmod_sdk::Le16(plain.data() + cursor + 4);
                    cursor += 6;
                    if (cursor + size > sden.end) {
                        valid = false;
                        break;
                    }
                    if (id == 0x0b1b5e21 && size == 52 &&
                        dsmod_sdk::Le32(plain.data() + cursor) == 4) {
                        for (std::size_t i = 0; i < dock.corners.size(); ++i) {
                            dock.corners[i] = {
                                LeF32(plain.data() + cursor + 4 + i * 12),
                                LeF32(plain.data() + cursor + 8 + i * 12),
                                LeF32(plain.data() + cursor + 12 + i * 12)};
                            valid = valid && std::isfinite(dock.corners[i].x) &&
                                std::isfinite(dock.corners[i].y) &&
                                std::isfinite(dock.corners[i].z);
                        }
                        have_rectangle = valid;
                    }
                    cursor += size;
                }
                if (valid && cursor == sden.end && have_rectangle)
                    local_docks.push_back(dock);
            }
        }
        struct DoorMapInfo {
            Id id{};
            u32 type{3};
            u32 visibility{3};
            u32 fields{};
            bool valid{};
        };
        auto read_door_map_info = [&](const ComponentRef& door) {
            DoorMapInfo result{};
            if (door.property >= sden_chunks.size()) return result;
            const auto& sden = sden_chunks[door.property];
            if (sden.end - sden.begin < 6 ||
                dsmod_sdk::Le32(plain.data() + sden.begin) != kDoorMp1)
                return result;
            const u16 count = dsmod_sdk::Le16(plain.data() + sden.begin + 4);
            std::size_t cursor = sden.begin + 6;
            bool framing_valid = true;
            bool found_map_info = false;
            for (u16 property_index = 0; framing_valid && property_index < count;
                 ++property_index) {
                if (cursor + 6 > sden.end) {
                    framing_valid = false;
                    break;
                }
                const u32 property = dsmod_sdk::Le32(plain.data() + cursor);
                const u16 size = dsmod_sdk::Le16(plain.data() + cursor + 4);
                cursor += 6;
                if (cursor + size > sden.end) {
                    framing_valid = false;
                    break;
                }
                if (property == 0x6b1526e4) {
                    found_map_info = true;
                    const std::size_t nested_end = cursor + size;
                    if (size < 2) {
                        framing_valid = false;
                        break;
                    }
                    const u16 nested_count = dsmod_sdk::Le16(plain.data() + cursor);
                    std::size_t nested = cursor + 2;
                    u32 seen = 0;
                    for (u16 nested_index = 0;
                         framing_valid && nested_index < nested_count; ++nested_index) {
                        if (nested + 6 > nested_end) {
                            framing_valid = false;
                            break;
                        }
                        const u32 nested_property = dsmod_sdk::Le32(plain.data() + nested);
                        const u16 nested_size = dsmod_sdk::Le16(plain.data() + nested + 4);
                        nested += 6;
                        if (nested + nested_size > nested_end) {
                            framing_valid = false;
                            break;
                        }
                        if (nested_property == 0x91a53221 && nested_size == 16) {
                            std::memcpy(result.id.data(), plain.data() + nested,
                                        result.id.size());
                            seen |= 1;
                        } else if (nested_property == 0x70f8474b && nested_size == 4) {
                            result.type = dsmod_sdk::Le32(plain.data() + nested);
                            seen |= 2;
                        } else if (nested_property == 0x9caf8d12 && nested_size == 4) {
                            result.visibility = dsmod_sdk::Le32(plain.data() + nested);
                            seen |= 4;
                        }
                        nested += nested_size;
                    }
                    if (!framing_valid || nested != nested_end) {
                        framing_valid = false;
                        break;
                    }
                    result.fields = seen;
                    result.valid = result.type <= 0x25 && result.visibility <= 4;
                }
                cursor += size;
            }
            if (!framing_valid || cursor != sden.end)
                result.valid = false;
            else
                result.valid = found_map_info && result.valid;
            return result;
        };
        std::unordered_map<u32, DoorMapInfo> door_map_info;
        door_map_info.reserve(room_doors.size());
        for (const auto& door : room_doors) {
            const auto info = read_door_map_info(door);
            door_map_info[door.instance] = info;
            if (host_.log && log_room_details) {
                char record[640]{};
                std::snprintf(record, sizeof record,
                              "MPR_ROOM_DOOR_MAPINFO|room=%s|instance=%u|door_property=%u|valid=%s|fields=%u|map_id=%s|map_type=%u|visibility=%u",
                              room.name.c_str(), door.instance, door.property,
                              info.valid ? "yes" : "no", info.fields,
                              IsZero(info.id) ? "none" : HexId(info.id).c_str(),
                              info.type, info.visibility);
                host_.log(host_.userdata, EDEN_DSMOD_LOG_INFO, record);
            }
        }
        u32 linked_count = 0;
        for (const auto& door : room_doors) {
            if (door.instance >= idta_chunks.size()) continue;
            const auto& idta = idta_chunks[door.instance];
            for (const auto& dock : local_docks) {
                const auto found = std::search(plain.cbegin() +
                                                   static_cast<std::ptrdiff_t>(idta.begin),
                                               plain.cbegin() +
                                                   static_cast<std::ptrdiff_t>(idta.end),
                                               dock.object_guid.cbegin(),
                                               dock.object_guid.cend());
                if (found == plain.cbegin() + static_cast<std::ptrdiff_t>(idta.end))
                    continue;
                LinkedDoorRect linked{};
                linked.room = room.name;
                linked.corners = dock.corners;
                linked.door_instance = door.instance;
                const auto info = door_map_info.find(door.instance);
                if (info != door_map_info.end()) {
                    linked.map_id = info->second.id;
                    linked.map_type = info->second.type;
                    linked.map_visibility = info->second.visibility;
                    linked.map_info_valid = info->second.valid;
                }
                linked_doors.push_back(linked);
                if (host_.log && log_room_details) {
                    Vec3 center{};
                    for (const auto& corner : dock.corners) {
                        center.x += corner.x;
                        center.y += corner.y;
                        center.z += corner.z;
                    }
                    center.x *= .25f;
                    center.y *= .25f;
                    center.z *= .25f;
                    char record[768]{};
                    std::snprintf(record, sizeof record,
                                  "MPR_ROOM_LINKED_DOOR_INFO|room=%s|door_instance=%u|dock_instance=%u|center=%.6f,%.6f,%.6f|map_valid=%s|map_type=%u|visibility=%u|map_id=%s",
                                  room.name.c_str(), door.instance, dock.instance,
                                  center.x, center.y, center.z,
                                  linked.map_info_valid ? "yes" : "no",
                                  linked.map_type, linked.map_visibility,
                                  IsZero(linked.map_id) ? "none" :
                                      HexId(linked.map_id).c_str());
                    host_.log(host_.userdata, EDEN_DSMOD_LOG_INFO, record);
                }
                ++linked_count;
                break;
            }
        }
        if (host_.log && (linked_count || !local_docks.empty() || !room_doors.empty())) {
            const std::string record = "MPR_ROOM_LINKED_DOORS|room=" + room.name +
                "|docks=" + std::to_string(local_docks.size()) +
                "|doors=" + std::to_string(room_doors.size()) +
                "|linked=" + std::to_string(linked_count);
            host_.log(host_.userdata, EDEN_DSMOD_LOG_INFO, record.c_str());
        }
        for (const auto& group : component_groups)
          for (const auto& door : group) {
            if (door.type != kDoorMp1 && door.type != kDockDoor) continue;
            if (door.property >= sden_chunks.size()) continue;
            const auto& door_sden = sden_chunks[door.property];
            const std::size_t door_size = door_sden.end - door_sden.begin;
            Vec3 position{}, rotation{};
            bool have_transform = false;
            u32 entity_instance = 0;
            std::string references;
            for (std::size_t offset = 4; offset + 16 <= door_size; ++offset) {
                Id id{};
                std::memcpy(id.data(), plain.data() + door_sden.begin + offset, 16);
                const auto header = header_refs.find(id);
                if (header == header_refs.end()) continue;
                std::string types;
                bool entity_reference = false;
                for (const auto& component : component_refs) {
                    if (component.property != header->second.property ||
                        component.instance != header->second.instance)
                        continue;
                    char type[24]{};
                    std::snprintf(type, sizeof type, "%s%08x",
                                  types.empty() ? "" : ",", component.type);
                    types += type;
                    entity_reference |= component.type == kEntityProperties;
                }
                char reference[160]{};
                std::snprintf(reference, sizeof reference, "%so%u:p%u:i%u:t%s",
                              references.empty() ? "" : ";",
                              static_cast<unsigned>(offset), header->second.property,
                              header->second.instance,
                              types.empty() ? "none" : types.c_str());
                references += reference;
                if (entity_reference && header->second.property < sden_chunks.size()) {
                    const auto& entity_sden = sden_chunks[header->second.property];
                    if (entity_sden.end - entity_sden.begin >= 42 &&
                        dsmod_sdk::Le32(plain.data() + entity_sden.begin) ==
                            kEntityProperties) {
                        position = {LeF32(plain.data() + entity_sden.begin + 6),
                                    LeF32(plain.data() + entity_sden.begin + 10),
                                    LeF32(plain.data() + entity_sden.begin + 14)};
                        rotation = {LeF32(plain.data() + entity_sden.begin + 18),
                                    LeF32(plain.data() + entity_sden.begin + 22),
                                    LeF32(plain.data() + entity_sden.begin + 26)};
                        have_transform = std::isfinite(position.x) &&
                            std::isfinite(position.y) && std::isfinite(position.z);
                        entity_instance = header->second.instance;
                    }
                }
            }
            if (host_.log && log_room_details) {
                char record[1600]{};
                std::snprintf(record, sizeof record,
                              "MPR_ROOM_DOOR_ENTITY|room=%s|instance=%u|entity_instance=%u|transform=%s|position=%.6f,%.6f,%.6f|rotation=%.6f,%.6f,%.6f|door_type=%08x|door_property=%u|door_size=%u|property_count=%u|references=%s|door_prefix=%s",
                              room.name.c_str(), door.instance, entity_instance,
                              have_transform ? "valid" : "missing",
                              position.x, position.y, position.z,
                              rotation.x, rotation.y, rotation.z,
                              door.type, door.property,
                              static_cast<unsigned>(door_size),
                              door_size >= 6
                                  ? static_cast<unsigned>(dsmod_sdk::Le16(
                                        plain.data() + door_sden.begin + 4))
                                  : 0,
                              references.empty() ? "none" : references.c_str(),
                              HexPreview(plain.data() + door_sden.begin,
                                         door_size, 160).c_str());
                host_.log(host_.userdata, EDEN_DSMOD_LOG_INFO, record);
            }
          }
        // Cross-reference each dock GUID against the same validated ROOM resource. A
        // recurrence in an IDTA/GGOB/LGEN/etc. chunk identifies the exact record family
        // to decode next; offsets are diagnostic only and are never used as game data.
        for (const auto& ref : dock_refs) {
            for (std::size_t field = 0; field < ref.ids.size(); ++field) {
                if (IsZero(ref.ids[field]))
                    continue;
                std::string occurrences;
                std::size_t count = 0;
                auto cursor = plain.cbegin();
                while (cursor != plain.cend()) {
                    const auto found = std::search(cursor, plain.cend(),
                                                   ref.ids[field].cbegin(), ref.ids[field].cend());
                    if (found == plain.cend()) break;
                    const std::size_t offset = static_cast<std::size_t>(found - plain.cbegin());
                    const ChunkRange* best = nullptr;
                    for (const auto& chunk : chunks) {
                        if (offset < chunk.begin || offset + 16 > chunk.end) continue;
                        if (!best || chunk.end - chunk.begin < best->end - best->begin)
                            best = &chunk;
                    }
                    if (!best || std::memcmp(best->id.data(), "DOCK", 4)) {
                        if (!occurrences.empty()) occurrences += ",";
                        occurrences += best ? std::string(best->id.data(), 4) : "FORM";
                        occurrences += "+" + std::to_string(best ? offset - best->begin : offset);
                    }
                    ++count;
                    cursor = found + 1;
                }
                if (host_.log && log_room_details) {
                    const std::string record = "MPR_ROOM_DOCK_XREF|room=" + room.name +
                        "|entry=" + std::to_string(ref.entry) + "|field=" + char('A' + field) +
                        "|id=" + HexId(ref.ids[field]) + "|occurrences=" +
                        std::to_string(count) + "|outside=" +
                        (occurrences.empty() ? "none" : occurrences);
                    host_.log(host_.userdata, EDEN_DSMOD_LOG_INFO, record.c_str());
                }
            }
            DockLink link{};
            link.entry = ref.entry;
            link.world = WorldFromRoomName(room.name);
            bool have_a = false, have_b = false;
            for (const std::size_t field : {std::size_t{1}, std::size_t{3}}) {
                const auto header = header_refs.find(ref.ids[field]);
                if (header == header_refs.end()) continue;
                std::string types;
                bool entity_component = false;
                for (const auto& component : component_refs) {
                    if (component.instance != header->second.instance ||
                        component.property != header->second.property)
                        continue;
                    entity_component |= component.type == 0x749749f1;
                    char value[96]{};
                    std::snprintf(value, sizeof value, "%s0x%08x(p%u,i%u)",
                                  types.empty() ? "" : ",", component.type,
                                  component.property, component.instance);
                    types += value;
                }
                if (host_.log && log_room_details) {
                    const std::string record = "MPR_ROOM_DOCK_COMPONENT|room=" + room.name +
                        "|entry=" + std::to_string(ref.entry) + "|field=" + char('A' + field) +
                        "|property=" + std::to_string(header->second.property) +
                        "|instance=" + std::to_string(header->second.instance) +
                        "|components=" + (types.empty() ? "none" : types);
                    host_.log(host_.userdata, EDEN_DSMOD_LOG_INFO, record.c_str());
                }
                // PrimeDecomp retrotool's MP1R EntityProperties template is two u8
                // booleans followed by Position, Rotation, and Scale CVector3f values.
                // ComponentProperties prepends the u32 component type, so Position is
                // exactly six bytes into the SDEN payload. Property indices are the
                // documented SDHR/COMP indices and select SDEN records in encounter order.
                const u32 property = header->second.property;
                if (!entity_component || property >= sden_chunks.size()) continue;
                const auto& sden = sden_chunks[property];
                if (sden.end - sden.begin < 42 ||
                    dsmod_sdk::Le32(plain.data() + sden.begin) != 0x749749f1)
                    continue;
                const Vec3 position{LeF32(plain.data() + sden.begin + 6),
                                    LeF32(plain.data() + sden.begin + 10),
                                    LeF32(plain.data() + sden.begin + 14)};
                const Vec3 rotation{LeF32(plain.data() + sden.begin + 18),
                                    LeF32(plain.data() + sden.begin + 22),
                                    LeF32(plain.data() + sden.begin + 26)};
                if (!std::isfinite(position.x) || !std::isfinite(position.y) ||
                    !std::isfinite(position.z) || std::abs(position.x) > 100000.f ||
                    std::abs(position.y) > 100000.f || std::abs(position.z) > 100000.f)
                    continue;
                ++stats.entity_positions;
                if (field == 1) {
                    link.area_a = position;
                    have_a = true;
                } else {
                    link.area_b = position;
                    have_b = true;
                }
                if (host_.log && log_room_details) {
                    char record[512]{};
                    std::snprintf(record, sizeof record,
                                  "MPR_ROOM_DOCK_POSITION|room=%s|entry=%u|field=%c|property=%u|position=%.6f,%.6f,%.6f|rotation=%.6f,%.6f,%.6f|sden=%u/%u",
                                  room.name.c_str(), ref.entry, char('A' + field), property,
                                  position.x, position.y, position.z,
                                  rotation.x, rotation.y, rotation.z,
                                  static_cast<unsigned>(sden_chunks.size()), property_count);
                    host_.log(host_.userdata, EDEN_DSMOD_LOG_INFO, record);
                }
            }
            if (have_a && have_b)
                dock_links.push_back(link);
        }
        ++stats.rooms_read;
        return true;
    }

    void LogPlayerCallSites() const {
        if (!host_.log || !host_.main_base || !host_.main_size)
            return;
        constexpr std::array<u64, 3> target_offsets{0xc753ac, 0xb02d4c, 0xc5c094};
        constexpr std::size_t block_size = 64 * 1024;
        std::vector<u8> block(block_size);
        for (const u64 target_offset : target_offsets) {
          u32 found = 0;
          for (u64 off = 0; off < host_.main_size && found < 16; off += block_size) {
            const std::size_t bytes = static_cast<std::size_t>(
                std::min<u64>(block_size, host_.main_size - off));
            if (!GuestRead(host_, host_.main_base + off, block.data(), bytes))
                continue;
            for (std::size_t at = 0; at + 4 <= bytes; at += 4) {
                const u32 instruction = dsmod_sdk::Le32(block.data() + at);
                if ((instruction & 0xfc000000u) != 0x94000000u)
                    continue;
                s64 immediate = instruction & 0x03ffffffu;
                if (immediate & (s64{1} << 25)) immediate -= s64{1} << 26;
                const u64 pc = host_.main_base + off + at;
                const u64 target = static_cast<u64>(static_cast<s64>(pc) + immediate * 4);
                if (target != host_.main_base + target_offset)
                    continue;
                const u64 call_offset = off + at;
                static constexpr char hex[] = "0123456789abcdef";
                for (u32 segment = 0; segment < 6; ++segment) {
                    const u64 before = 96 + u64(5 - segment) * 224;
                    const u64 dump_offset = call_offset > before ? call_offset - before : 0;
                    std::array<u8, 224> dump{};
                    if (!GuestRead(host_, host_.main_base + dump_offset, dump.data(), dump.size()))
                        continue;
                    std::string bytes_hex(dump.size() * 2, '0');
                    for (std::size_t n = 0; n < dump.size(); ++n) {
                        bytes_hex[n * 2] = hex[dump[n] >> 4];
                        bytes_hex[n * 2 + 1] = hex[dump[n] & 15];
                    }
                    char number[32]{};
                    std::snprintf(number, sizeof number, "%llx",
                                  static_cast<unsigned long long>(call_offset));
                    char target_number[32]{};
                    std::snprintf(target_number, sizeof target_number, "%llx",
                                  static_cast<unsigned long long>(target_offset));
                    std::string record = "MPR_CODE_CALLSITE|target=0x" +
                                         std::string(target_number) + "|call=0x" +
                                         std::string(number);
                    std::snprintf(number, sizeof number, "%llx",
                                  static_cast<unsigned long long>(dump_offset));
                    record += "|segment=" + std::to_string(segment) + "|dump=0x" +
                              std::string(number) + "|bytes=" + bytes_hex;
                    host_.log(host_.userdata, EDEN_DSMOD_LOG_INFO, record.c_str());
                }
                ++found;
            }
          }
          char target_number[32]{};
          std::snprintf(target_number, sizeof target_number, "%llx",
                        static_cast<unsigned long long>(target_offset));
          const std::string summary = "MPR_CODE_CALLSITE_RESULT|target=0x" +
              std::string(target_number) + "|count=" + std::to_string(found);
          host_.log(host_.userdata, EDEN_DSMOD_LOG_INFO, summary.c_str());
        }
    }

    void BuildCatalog() {
        try {
            LogPlayerCallSites();
            std::vector<Room> rooms;
            std::unordered_set<Id, IdHash> seen;
            u32 cmaps = 0;
            u32 paks = 0;
            std::vector<CmapAsset> cmap_assets;
            std::vector<CmapAsset> scan_assets;
            std::unordered_map<Id, CmapAsset, IdHash> strg_assets;
            std::unordered_set<Id, IdHash> seen_scans;
            for (const char* path : kPakPaths) {
                if (stop_.load(std::memory_order_relaxed))
                    return;
                std::array<u8, 0x5c> head{};
                const auto file_size = host_.read_romfs ? host_.read_romfs(host_.userdata, path, 0, nullptr, 0) : 0;
                if (file_size < head.size() || !ReadRomfs(path, 0, head.data(), head.size()))
                    continue;
                ++paks;
                if (std::memcmp(head.data(), "RFRM", 4) || std::memcmp(head.data() + 0x14, "PACK", 4) ||
                    std::memcmp(head.data() + 0x34, "TOCC", 4) || std::memcmp(head.data() + 0x40, "ADIR", 4))
                    continue;
                const u32 count = dsmod_sdk::Le32(head.data() + 0x58);
                const u64 bytes64 = u64(count) * 52;
                if (!count || count > 100000 || bytes64 > kPakReadLimit || 0x5c + bytes64 > file_size)
                    continue;
                std::vector<u8> entries(static_cast<std::size_t>(bytes64));
                if (!ReadRomfs(path, 0x5c, entries.data(), entries.size()))
                    continue;
                for (u32 i = 0; i < count; ++i) {
                    const u8* entry = entries.data() + std::size_t(i) * 52;
                    auto packed_asset = [&]() {
                        CmapAsset asset{};
                        std::memcpy(asset.id.data(), entry + 4, asset.id.size());
                        asset.path = path;
                        asset.reader_version = dsmod_sdk::Le32(entry + 20);
                        asset.writer_version = dsmod_sdk::Le32(entry + 24);
                        asset.offset = dsmod_sdk::Le64(entry + 28);
                        asset.decompressed_size = dsmod_sdk::Le64(entry + 36);
                        asset.stored_size = dsmod_sdk::Le64(entry + 44);
                        return asset;
                    };
                    // CLogBookScreenMP1::InitializeRightMenu requests LSCN.
                    if (!std::memcmp(entry, "LSCN", 4)) {
                        CmapAsset asset = packed_asset();
                        if (!IsZero(asset.id) &&
                            asset.offset <= file_size &&
                            asset.stored_size <= file_size - asset.offset &&
                            seen_scans.insert(asset.id).second)
                            scan_assets.push_back(std::move(asset));
                    } else if (!std::memcmp(entry, "MSBT", 4) ||
                               !std::memcmp(entry, "STRG", 4)) {
                        CmapAsset asset = packed_asset();
                        if (!IsZero(asset.id) &&
                            asset.offset <= file_size &&
                            asset.stored_size <= file_size - asset.offset)
                            strg_assets.try_emplace(asset.id, std::move(asset));
                    }
                    if (!std::memcmp(entry, "CMAP", 4)) {
                        ++cmaps;
                        CmapAsset asset = packed_asset();
                        if (asset.offset <= file_size && asset.stored_size <= file_size - asset.offset)
                            cmap_assets.push_back(std::move(asset));
                    }
                    if (std::memcmp(entry, "ROOM", 4))
                        continue;
                    Id id{};
                    std::memcpy(id.data(), entry + 4, id.size());
                    if (!IsZero(id) && seen.insert(id).second) {
                        Room room{};
                        room.id = id;
                        room.path = path;
                        room.name = RoomName(path);
                        room.reader_version = dsmod_sdk::Le32(entry + 20);
                        room.writer_version = dsmod_sdk::Le32(entry + 24);
                        room.offset = dsmod_sdk::Le64(entry + 28);
                        room.decompressed_size = dsmod_sdk::Le64(entry + 36);
                        room.stored_size = dsmod_sdk::Le64(entry + 44);
                        if (room.offset <= file_size && room.stored_size <= file_size - room.offset)
                            rooms.push_back(std::move(room));
                    }
                }
            }
            MapIconPixels map_icon_pixels;
            for (std::size_t i = 0; i < std::size(kMapIcons); ++i) {
                std::vector<u8> tiled;
                if (!ReadHudAtlasMip(kMapIcons[i].id, kMapIconSize, kMapIconSize, tiled))
                    continue;
                const auto decoded = DecodeHudRegion(tiled, kMapIconSize, kMapIconSize,
                                                     0, 0, kMapIconSize, kMapIconSize);
                auto& sprite = map_icon_pixels[i];
                sprite.resize(kMapIconDrawSize * kMapIconDrawSize * 4);
                // The arrow textures already point in their named screen direction.
                // The lettered elevator and station textures need a vertical flip.
                const bool flip_vertical = kMapIcons[i].type >= 33;
                for (u32 y = 0; y < kMapIconDrawSize; ++y) {
                    const u32 row = y / kMapIconScale;
                    const u32 source_y = flip_vertical ? kMapIconSize - 1 - row : row;
                    for (u32 x = 0; x < kMapIconDrawSize; ++x) {
                        const u32 source = (source_y * kMapIconSize + x / kMapIconScale) * 4;
                        const u32 destination = (y * kMapIconDrawSize + x) * 4;
                        std::memcpy(sprite.data() + destination, decoded.data() + source, 4);
                    }
                }
            }
            std::vector<LogEntry> log_entries;
            log_entries.reserve(scan_assets.size());
            std::size_t decoded_text_tables = 0;
            std::size_t decoded_scans = 0;
            std::unordered_map<u32, std::array<std::string, 3>> articles;
            std::array<std::string, kInventoryDescriptionNames.size()> inventory_descriptions;
            for (const auto& [id, asset] : strg_assets) {
                if (stop_.load(std::memory_order_relaxed)) return;
                std::vector<u8> plain;
                std::vector<std::string> strings, names;
                std::vector<std::vector<u16>> prompts;
                if (!ReadAsset(asset, plain) || !ParseEnglishMsbt(plain, strings, names, prompts))
                    continue;
                ++decoded_text_tables;
                for (std::size_t i = 0; i < names.size(); ++i) {
                    const auto& name = names[i];
                    if (name.starts_with(kInventoryTextPrefix) && name.ends_with("Description")) {
                        const auto stem = std::string_view(name).substr(kInventoryTextPrefix.size(),
                            name.size() - kInventoryTextPrefix.size() - std::string_view("Description").size());
                        const auto item = std::find(kInventoryDescriptionNames.begin(),
                                                    kInventoryDescriptionNames.end(), stem);
                        if (item != kInventoryDescriptionNames.end() && !stem.empty()) {
                            auto& description = inventory_descriptions[item - kInventoryDescriptionNames.begin()];
                            if (description.empty() && !strings[i].empty()) {
                                description = std::move(strings[i]);
                                if (host_.log && !prompts[i].empty()) {
                                    std::string trace = "MPR_INVENTORY_PROMPTS|" + std::string(stem);
                                    for (const auto glyph : prompts[i]) {
                                        char code[8]{};
                                        std::snprintf(code, sizeof code, "|%04x", glyph);
                                        trace += code;
                                    }
                                    host_.log(host_.userdata, EDEN_DSMOD_LOG_INFO, trace.c_str());
                                }
                            }
                        }
                    }
                    // CStringTableMPT's legacy labels are [XXXXXXXX]_N.
                    if (name.size() < 12 || name.size() > 14 || name[0] != '[' ||
                        name[9] != ']' || name[10] != '_' ||
                        name.find_first_not_of('0', 11) < name.size() - 1 ||
                        name.back() < '0' || name.back() > '2' ||
                        name.find_first_not_of("0123456789abcdefABCDEF", 1) != 9 ||
                        strings[i].empty())
                        continue;
                    const auto legacy = static_cast<u32>(std::stoul(name.substr(1, 8), nullptr, 16));
                    auto& slot = articles[legacy][name.back() - '0'];
                    if (slot.empty()) slot = std::move(strings[i]);
                }
            }
            for (const auto& scan : scan_assets) {
                if (stop_.load(std::memory_order_relaxed)) return;
                std::vector<u8> scan_plain;
                if (!ReadAsset(scan, scan_plain) || scan_plain.size() < 56 ||
                    std::memcmp(scan_plain.data() + 0x14, "LSCN", 4))
                    continue;
                ++decoded_scans;
                // LoadVersionGreaterThan0 reads the legacy string ID and category
                // from payload words 3 and 5. Accept either stream byte order.
                const u32 category_word = dsmod_sdk::Le32(scan_plain.data() + 52);
                const bool big_endian = category_word > 5;
                const u32 category = big_endian ? __builtin_bswap32(category_word) : category_word;
                if (!category || category > 5) continue;
                const u32 id = dsmod_sdk::Le32(scan_plain.data() + 44);
                const auto article = articles.find(big_endian ? __builtin_bswap32(id) : id);
                if (article == articles.end() || article->second[1].empty())
                    continue;
                const auto& strings = article->second;
                LogEntry item{};
                item.scan_id = scan.id;
                item.category = category;
                item.title = strings[1];
                item.body = strings[0];
                if (!strings[2].empty()) {
                    if (!item.body.empty()) item.body += "\n\n";
                    item.body += strings[2];
                }
                log_entries.push_back(std::move(item));
            }
            if (host_.log) {
                const std::string record = "MPR_LOGBOOK_CATALOG|scans=" +
                    std::to_string(scan_assets.size()) + "|texts=" +
                    std::to_string(strg_assets.size()) + "|entries=" +
                    std::to_string(log_entries.size()) + "|legacy_ids=" +
                    std::to_string(articles.size()) + "|decoded_scans=" +
                    std::to_string(decoded_scans) + "|decoded_text_tables=" +
                    std::to_string(decoded_text_tables);
                host_.log(host_.userdata, EDEN_DSMOD_LOG_INFO, record.c_str());
            }
            std::unordered_map<Id, std::string, IdHash> room_labels;
            room_labels.reserve(rooms.size());
            for (const auto& room : rooms)
                room_labels.emplace(room.id, room.name);
            DockStats dock_stats{};
            std::vector<DockLink> dock_links;
            std::vector<LinkedDoorRect> linked_doors;
            std::unordered_map<Id, std::unordered_map<Id, u32, IdHash>, IdHash> room_upgrades;
            std::unordered_map<Id, Id, IdHash> collection_relays;
            for (const auto& room : rooms) {
                if (stop_.load(std::memory_order_relaxed)) return;
                std::unordered_map<Id, u32, IdHash> upgrades;
                ReadRoomDocks(room, room_labels, dock_stats, dock_links, linked_doors, upgrades, collection_relays);
                if (!upgrades.empty()) room_upgrades.emplace(room.id, std::move(upgrades));
            }
            if (host_.log) {
                const std::string record = "MPR_ROOM_DOCK_RESULT|rooms_read=" +
                    std::to_string(dock_stats.rooms_read) + "|chunks=" +
                    std::to_string(dock_stats.dock_chunks) + "|entries=" +
                    std::to_string(dock_stats.entries) + "|entity_positions=" +
                    std::to_string(dock_stats.entity_positions) + "|field_matches=" +
                    std::to_string(dock_stats.room_id_matches[0]) + "," +
                    std::to_string(dock_stats.room_id_matches[1]) + "," +
                    std::to_string(dock_stats.room_id_matches[2]) + "," +
                    std::to_string(dock_stats.room_id_matches[3]);
                host_.log(host_.userdata, EDEN_DSMOD_LOG_INFO, record.c_str());
            }
            CmapResult cmap;
            std::vector<CmapResult> cmap_results;
            cmap_results.reserve(cmap_assets.size());
            for (const auto& asset : cmap_assets) {
                if (stop_.load(std::memory_order_relaxed)) return;
                cmap_results.push_back(ReadCmap(asset, room_labels));
            }
            u32 valid_cmaps = 0;
            for (std::size_t i = 0; i < cmap_results.size(); ++i) {
                const auto& item = cmap_results[i];
                if (item.landing_mesh) cmap.landing_mesh = item.landing_mesh;
                cmap.meshes.insert(cmap.meshes.end(),
                                   item.meshes.begin(), item.meshes.end());
                cmap.outlines.insert(item.outlines.begin(), item.outlines.end());
                cmap.surfaces.insert(item.surfaces.begin(), item.surfaces.end());
                if (item.valid) {
                    ++valid_cmaps;
                    cmap.area_count += item.area_count;
                    if (!cmap.name.empty()) cmap.name += " | ";
                    cmap.name += item.name.empty() ? "<unnamed>" : item.name;
                    if (cmap.areas.empty()) cmap.areas = item.areas;
                }
                if (!cmap.location.empty()) cmap.location += " | ";
                cmap.location += item.location;
                if (host_.log) {
                    std::string asset_record = "MPR_CMAP_ASSET|index=" + std::to_string(i);
                    asset_record += "|valid=";
                    asset_record += item.valid ? "1" : "0";
                    asset_record += "|area_count=" + std::to_string(item.area_count);
                    asset_record += "|plain_size=" + std::to_string(item.plain_size);
                    asset_record += "|parsed_size=" + std::to_string(item.parsed_size);
                    asset_record += "|trailing_size=" + std::to_string(item.trailing_size);
                    asset_record += "|trailing_hex=" + item.trailing_hex;
                    asset_record += "|room_matches=" + std::to_string(item.room_matches);
                    asset_record += "|collision_records=" + std::to_string(item.collision_records);
                    asset_record += "|vertices=" + std::to_string(item.vertex_count);
                    asset_record += "|triangles=" + std::to_string(item.triangle_count);
                    asset_record += "|matched_rooms=" + item.matched_rooms;
                    asset_record += "|location=" + item.location;
                    asset_record += "|name=" + item.name;
                    asset_record += "|state=" + item.state;
                    asset_record += "|areas=" + item.areas;
                    host_.log(host_.userdata, EDEN_DSMOD_LOG_INFO, asset_record.c_str());
                }
            }
            cmap.valid = !cmap_results.empty() && valid_cmaps == cmap_results.size();
            if (cmap_results.empty()) {
                cmap.state = "No bounded CMAP asset was found.";
            } else {
                cmap.state = std::to_string(valid_cmaps) + " / " +
                    std::to_string(cmap_results.size()) + " CMAP assets decoded completely.";
            }
            if (cmap.areas.empty()) cmap.areas = "No validated area records yet";
            // DOCK's B/D EntityProperties positions exactly match CMAP area-transform
            // translations. Resolve the static adjacency graph by those independently
            // decoded anchors, then measure the nearest open mesh boundaries. Placement
            // remains diagnostic until the known Landing Site crossing agrees.
            struct BoundaryTopology {
                std::unordered_set<u32> vertices;
                std::vector<std::pair<u32, u32>> edges;
            };
            auto boundary_topology = [](const Mesh& mesh) {
                struct EdgeHash {
                    std::size_t operator()(const u64 value) const noexcept {
                        return static_cast<std::size_t>(value ^ (value >> 32));
                    }
                };
                std::unordered_map<u64, u32, EdgeHash> edge_counts;
                auto note = [&](u32 a, u32 b) {
                    if (a > b) std::swap(a, b);
                    ++edge_counts[(u64(a) << 32) | b];
                };
                for (const auto& tri : mesh.triangles) {
                    note(tri.a, tri.b); note(tri.b, tri.c); note(tri.c, tri.a);
                }
                BoundaryTopology boundary;
                for (const auto& [edge, count] : edge_counts) {
                    if (count != 1) continue;
                    const u32 a = static_cast<u32>(edge >> 32);
                    const u32 b = static_cast<u32>(edge);
                    boundary.vertices.insert(a);
                    boundary.vertices.insert(b);
                    boundary.edges.emplace_back(a, b);
                }
                return boundary;
            };
            auto area_for_anchor = [&](const Vec3& anchor,
                                       const std::string& world) {
                std::size_t best = static_cast<std::size_t>(-1);
                double best_distance = 1.0e300;
                std::size_t translated = static_cast<std::size_t>(-1);
                double translated_distance = 1.0e300;
                const float map_y_offset = LiveToMapYOffset(world);
                std::size_t horizontal_match = static_cast<std::size_t>(-1);
                unsigned horizontal_matches = 0;
                float observed_offset = 0.f;
                for (std::size_t i = 0; i < cmap.meshes.size(); ++i) {
                    const auto& area = cmap.meshes[i];
                    if (!area.mesh || area.world != world) continue;
                    const Vec3 actual{area.mesh->transform[3], area.mesh->transform[7],
                                      area.mesh->transform[11]};
                    const double dx = double(anchor.x) - actual.x;
                    const double dy = double(anchor.y) - actual.y;
                    const double dz = double(anchor.z) - actual.z;
                    const double distance = dx * dx + dy * dy + dz * dz;
                    if (distance < best_distance) {
                        best_distance = distance;
                        best = i;
                    }
                    if (map_y_offset == 0.f) continue;
                    if (dx * dx + dz * dz < .01) {
                        ++horizontal_matches;
                        horizontal_match = i;
                        observed_offset = static_cast<float>(-dy);
                    }
                    // Mines ROOM dock anchors can use the live height while CMAP
                    // uses an elevated origin. Prefer an exact unshifted match for
                    // records that already agree, including deeper Mines rooms.
                    const double adjusted_y = dy + map_y_offset;
                    const double adjusted_distance = dx * dx + adjusted_y * adjusted_y + dz * dz;
                    if (adjusted_distance < translated_distance) {
                        translated_distance = adjusted_distance;
                        translated = i;
                    }
                }
                // A unique horizontal anchor can identify the room without assuming
                // its height origin. Stacked rooms still need the known 3D match.
                if (horizontal_matches == 1 && std::isfinite(observed_offset)) {
                    const float rounded = std::round(observed_offset);
                    if (std::abs(observed_offset - rounded) < .1f)
                        return std::pair{horizontal_match, std::optional<float>{rounded}};
                }
                if (best_distance < .01) return std::pair{best, std::optional<float>{}};
                return std::pair{translated_distance < .01 ? translated : static_cast<std::size_t>(-1),
                                 std::optional<float>{}};
            };
            std::vector<bool> conflicting_map_offsets(cmap.meshes.size());
            const auto record_map_offset = [&](std::size_t index, std::optional<float> offset) {
                if (!offset || conflicting_map_offsets[index]) return;
                auto& current = cmap.meshes[index].catalog_map_y_offset;
                if (current && *current != *offset) {
                    current.reset();
                    conflicting_map_offsets[index] = true;
                } else {
                    current = offset;
                }
            };
            u32 resolved_docks = 0;
            std::vector<DoorMarker> static_door_markers;
            u32 exact_door_markers = 0;
            for (const auto& linked : linked_doors) {
                const auto area_it = std::find_if(
                    cmap.meshes.cbegin(), cmap.meshes.cend(), [&](const AreaMesh& area) {
                        return area.mesh && area.name == linked.room;
                    });
                if (area_it == cmap.meshes.cend()) continue;
                const std::size_t area = static_cast<std::size_t>(
                    std::distance(cmap.meshes.cbegin(), area_it));
                const auto& transform = area_it->mesh->transform;
                DoorMarker marker{};
                marker.area_a = area;
                marker.area_b = area;
                marker.exact = true;
                for (std::size_t i = 0; i < marker.corners.size(); ++i) {
                    const auto& local = linked.corners[i];
                    marker.local_position.x += local.x;
                    marker.local_position.y += local.y;
                    marker.local_position.z += local.z;
                    marker.corners[i] = {
                        transform[0] * local.x + transform[1] * local.y +
                            transform[2] * local.z + transform[3],
                        transform[4] * local.x + transform[5] * local.y +
                            transform[6] * local.z + transform[7],
                        transform[8] * local.x + transform[9] * local.y +
                            transform[10] * local.z + transform[11]};
                    marker.position.x += marker.corners[i].x;
                    marker.position.y += marker.corners[i].y;
                    marker.position.z += marker.corners[i].z;
                }
                marker.position.x *= .25f;
                marker.position.y *= .25f;
                marker.position.z *= .25f;
                marker.local_position.x *= .25f;
                marker.local_position.y *= .25f;
                marker.local_position.z *= .25f;
                const float tx = marker.corners[1].x - marker.corners[0].x;
                const float tz = marker.corners[1].z - marker.corners[0].z;
                const float tangent_length = std::hypot(tx, tz);
                marker.tangent = tangent_length > .001f
                    ? Vec3{tx / tangent_length, 0.f, tz / tangent_length}
                    : Vec3{1.f, 0.f, 0.f};
                static_door_markers.push_back(marker);
                ++exact_door_markers;
            }
            if (host_.log) {
                const std::string record = "MPR_EXACT_DOOR_RESULT|decoded=" +
                    std::to_string(linked_doors.size()) + "|matched=" +
                    std::to_string(exact_door_markers);
                host_.log(host_.userdata, EDEN_DSMOD_LOG_INFO, record.c_str());
            }
            for (const auto& link : dock_links) {
                const auto [a, offset_a] = area_for_anchor(link.area_a, link.world);
                const auto [b, offset_b] = area_for_anchor(link.area_b, link.world);
                if (a == static_cast<std::size_t>(-1) ||
                    b == static_cast<std::size_t>(-1) || a == b)
                    continue;
                record_map_offset(a, offset_a);
                record_map_offset(b, offset_b);
                const auto& mesh_a = *cmap.meshes[a].mesh;
                const auto& mesh_b = *cmap.meshes[b].mesh;
                const auto boundary_a = boundary_topology(mesh_a);
                const auto boundary_b = boundary_topology(mesh_b);
                double best_distance = 1.0e300;
                Vec3 closest{};
                for (const u32 ia : boundary_a.vertices) {
                    if (ia >= mesh_a.vertices.size()) continue;
                    const auto& va = mesh_a.vertices[ia];
                    for (const u32 ib : boundary_b.vertices) {
                        if (ib >= mesh_b.vertices.size()) continue;
                        const auto& vb = mesh_b.vertices[ib];
                        const double dx = double(va.x) - vb.x;
                        const double dy = double(va.y) - vb.y;
                        const double dz = double(va.z) - vb.z;
                        const double distance = dx * dx + dy * dy + dz * dz;
                        if (distance < best_distance) {
                            best_distance = distance;
                            closest = {(va.x + vb.x) * .5f, (va.y + vb.y) * .5f,
                                       (va.z + vb.z) * .5f};
                        }
                    }
                }
                if (boundary_a.vertices.empty() || boundary_b.vertices.empty() ||
                    !std::isfinite(best_distance))
                    continue;
                // The single closest pair is normally one corner of the portal. Gather
                // the nearby shared-boundary cluster so its centroid represents the door
                // center rather than that corner, then fit the horizontal wall tangent.
                struct PortalPair {
                    Vec3 midpoint{};
                    Vec3 separation{};
                };
                std::vector<PortalPair> portal_cluster;
                const double pair_limit = std::sqrt(best_distance) + .35;
                const double pair_limit_sq = pair_limit * pair_limit;
                for (const u32 ia : boundary_a.vertices) {
                    if (ia >= mesh_a.vertices.size()) continue;
                    const auto& va = mesh_a.vertices[ia];
                    for (const u32 ib : boundary_b.vertices) {
                        if (ib >= mesh_b.vertices.size()) continue;
                        const auto& vb = mesh_b.vertices[ib];
                        const double dx = double(va.x) - vb.x;
                        const double dy = double(va.y) - vb.y;
                        const double dz = double(va.z) - vb.z;
                        if (dx * dx + dy * dy + dz * dz > pair_limit_sq)
                            continue;
                        const Vec3 midpoint{(va.x + vb.x) * .5f, (va.y + vb.y) * .5f,
                                            (va.z + vb.z) * .5f};
                        const double sx = double(midpoint.x) - closest.x;
                        const double sy = double(midpoint.y) - closest.y;
                        const double sz = double(midpoint.z) - closest.z;
                        if (sx * sx + sy * sy + sz * sz <= 100.0)
                            portal_cluster.push_back({midpoint,
                                {va.x - vb.x, va.y - vb.y, va.z - vb.z}});
                    }
                }
                Vec3 center = closest;
                if (!portal_cluster.empty()) {
                    center = {};
                    for (const auto& pair : portal_cluster) {
                        const auto& p = pair.midpoint;
                        center.x += p.x; center.y += p.y; center.z += p.z;
                    }
                    const float count = static_cast<float>(portal_cluster.size());
                    center.x /= count; center.y /= count; center.z /= count;
                }
                double xx = 0.0, zz = 0.0, xz = 0.0;
                double separation_x = 0.0, separation_z = 0.0;
                for (const auto& pair : portal_cluster) {
                    const auto& p = pair.midpoint;
                    const double x = double(p.x) - center.x;
                    const double z = double(p.z) - center.z;
                    xx += x * x; zz += z * z; xz += x * z;
                    separation_x += pair.separation.x;
                    separation_z += pair.separation.z;
                }
                Vec3 tangent{};
                const double separation_length =
                    std::hypot(separation_x, separation_z);
                const bool use_separation_normal = std::sqrt(best_distance) > .25 &&
                    separation_length > .01;
                Vec3 boundary_tangent{};
                double best_edge_score = 1.0e300;
                auto horizontal_edge = [](const Mesh& mesh,
                                          const std::pair<u32, u32>& edge,
                                          Vec3& midpoint, Vec3& direction) {
                    if (edge.first >= mesh.vertices.size() ||
                        edge.second >= mesh.vertices.size())
                        return false;
                    const auto& p = mesh.vertices[edge.first];
                    const auto& q = mesh.vertices[edge.second];
                    const float dx = q.x - p.x, dz = q.z - p.z;
                    const float length = std::hypot(dx, dz);
                    if (length <= .25f) return false;
                    midpoint = {(p.x + q.x) * .5f, (p.y + q.y) * .5f,
                                (p.z + q.z) * .5f};
                    direction = {dx / length, 0.f, dz / length};
                    return true;
                };
                // The matching open-boundary edges on the two adjacent room meshes are
                // the door face itself. Prefer a pair that is parallel, near the inferred
                // portal center, and spatially close across the room boundary.
                for (const auto& edge_a : boundary_a.edges) {
                    Vec3 midpoint_a{}, direction_a{};
                    if (!horizontal_edge(mesh_a, edge_a, midpoint_a, direction_a))
                        continue;
                    const double acx = double(midpoint_a.x) - center.x;
                    const double acz = double(midpoint_a.z) - center.z;
                    if (acx * acx + acz * acz > 100.0) continue;
                    for (const auto& edge_b : boundary_b.edges) {
                        Vec3 midpoint_b{}, direction_b{};
                        if (!horizontal_edge(mesh_b, edge_b, midpoint_b, direction_b))
                            continue;
                        const double alignment = std::abs(
                            double(direction_a.x) * direction_b.x +
                            double(direction_a.z) * direction_b.z);
                        if (alignment < .85) continue;
                        const double bcx = double(midpoint_b.x) - center.x;
                        const double bcz = double(midpoint_b.z) - center.z;
                        if (bcx * bcx + bcz * bcz > 100.0) continue;
                        const double cross_x = double(midpoint_a.x) - midpoint_b.x;
                        const double cross_z = double(midpoint_a.z) - midpoint_b.z;
                        const double score = acx * acx + acz * acz +
                            bcx * bcx + bcz * bcz +
                            4.0 * (cross_x * cross_x + cross_z * cross_z) +
                            25.0 * (1.0 - alignment);
                        if (score < best_edge_score) {
                            best_edge_score = score;
                            boundary_tangent = direction_a;
                        }
                    }
                }
                const bool use_boundary_edge = best_edge_score < 1.0e299;
                if (use_boundary_edge) {
                    tangent = boundary_tangent;
                } else if (use_separation_normal) {
                    // A measurable gap supplies the portal normal directly. Using the
                    // perpendicular avoids PCA selecting the gap axis on short or
                    // unevenly tessellated door boundaries and rotating a slab 90°.
                    tangent = {static_cast<float>(-separation_z / separation_length),
                               0.f,
                               static_cast<float>(separation_x / separation_length)};
                } else if (xx + zz > .01) {
                    const double angle = .5 * std::atan2(2.0 * xz, xx - zz);
                    tangent = {static_cast<float>(std::cos(angle)), 0.f,
                               static_cast<float>(std::sin(angle))};
                } else {
                    const float normal_x = link.area_b.x - link.area_a.x;
                    const float normal_z = link.area_b.z - link.area_a.z;
                    const float normal_length = std::hypot(normal_x, normal_z);
                    tangent = normal_length > .001f
                        ? Vec3{-normal_z / normal_length, 0.f, normal_x / normal_length}
                        : Vec3{1.f, 0.f, 0.f};
                }
                ++resolved_docks;
                bool duplicate = false;
                for (const auto& marker : static_door_markers)
                    if ((marker.area_a == a && marker.area_b == b) ||
                        (marker.area_a == b && marker.area_b == a)) {
                        duplicate = true;
                        break;
                    }
                if (!duplicate)
                    static_door_markers.push_back({a, b, center, tangent, 0});
                if (host_.log) {
                    char record[896]{};
                    std::snprintf(record, sizeof record,
                                  "MPR_STATIC_DOCK_LINK|world=%s|entry=%u|a=%llu:%s|b=%llu:%s|boundary=%u,%u|gap=%.6f|pairs=%u|portal=%.6f,%.6f,%.6f|tangent=%.6f,%.6f|tangent_source=%s|separation=%.6f,%.6f",
                                  link.world.c_str(), link.entry,
                                  static_cast<unsigned long long>(a),
                                  cmap.meshes[a].name.c_str(),
                                  static_cast<unsigned long long>(b),
                                  cmap.meshes[b].name.c_str(),
                                  static_cast<unsigned>(boundary_a.vertices.size()),
                                  static_cast<unsigned>(boundary_b.vertices.size()),
                                  std::sqrt(best_distance),
                                  static_cast<unsigned>(portal_cluster.size()),
                                  center.x, center.y, center.z, tangent.x, tangent.z,
                                  use_boundary_edge ? "boundary_edge" :
                                      (use_separation_normal ? "separation" :
                                       (xx + zz > .01 ? "pca" : "anchors")),
                                  separation_x, separation_z);
                    host_.log(host_.userdata, EDEN_DSMOD_LOG_INFO, record);
                }
            }
            if (host_.log) {
                const std::string record = "MPR_STATIC_DOCK_RESULT|decoded=" +
                    std::to_string(dock_links.size()) + "|resolved=" +
                    std::to_string(resolved_docks) + "|markers=" +
                    std::to_string(static_door_markers.size());
                host_.log(host_.userdata, EDEN_DSMOD_LOG_INFO, record.c_str());
            }
            if (host_.log) {
                for (std::size_t i = 0; i < cmap.meshes.size(); ++i) {
                    const auto& area = cmap.meshes[i];
                    if (area.world != "Phazon Mines") continue;
                    const std::string offset = area.catalog_map_y_offset
                        ? std::to_string(*area.catalog_map_y_offset)
                        : conflicting_map_offsets[i] ? "conflict" : "unresolved";
                    const auto message = "MPR_MAP_ROOM_OFFSET|room=" + area.name + "|y=" + offset;
                    host_.log(host_.userdata, EDEN_DSMOD_LOG_INFO, message.c_str());
                }
            }
            std::unordered_map<Id, std::vector<MapIconMarker>, IdHash> room_map_icons;
            std::unordered_map<Id, const Room*, IdHash> rooms_by_id;
            for (const auto& room : rooms)
                rooms_by_id.emplace(room.id, &room);
            std::size_t map_icon_count = 0;
            for (const auto& area : cmap.meshes) {
                if (stop_.load(std::memory_order_relaxed)) return;
                const auto room = rooms_by_id.find(area.id);
                if (!area.mesh || room == rooms_by_id.end()) continue;
                auto markers = ReadRoomMapIcons(*room->second, area.mesh->transform);
                if (markers.empty()) continue;
                map_icon_count += markers.size();
                room_map_icons.emplace(area.id, std::move(markers));
            }
            if (host_.log) {
                const auto sprite_count = std::count_if(map_icon_pixels.begin(), map_icon_pixels.end(),
                                                        [](const auto& sprite) { return !sprite.empty(); });
                const std::string message = "MPR_MAP_ICONS|textures=" + std::to_string(sprite_count) +
                    "|rooms=" + std::to_string(room_map_icons.size()) +
                    "|markers=" + std::to_string(map_icon_count);
                host_.log(host_.userdata, EDEN_DSMOD_LOG_INFO, message.c_str());
                std::string record = "MPR_CMAP_RESULT|valid=";
                record += cmap.valid ? "1" : "0";
                record += "|paks=" + std::to_string(paks);
                record += "|rooms=" + std::to_string(rooms.size());
                record += "|cmaps=" + std::to_string(cmaps);
                record += "|bounded_cmaps=" + std::to_string(cmap_assets.size());
                record += "|valid_cmaps=" + std::to_string(valid_cmaps);
                record += "|area_count=" + std::to_string(cmap.area_count);
                record += "|location=" + cmap.location;
                record += "|name=" + cmap.name;
                record += "|state=" + cmap.state;
                record += "|areas=" + cmap.areas;
                host_.log(host_.userdata, EDEN_DSMOD_LOG_INFO, record.c_str());
            }
            {
                std::lock_guard lock(mutex_);
                rooms_ = std::move(rooms);
                room_upgrades_ = std::move(room_upgrades);
                collection_relays_ = std::move(collection_relays);
                paks_seen_ = paks;
                cmaps_found_ = cmaps;
                cmap_ = std::move(cmap);
                room_map_icons_ = std::move(room_map_icons);
                map_icon_pixels_ = std::move(map_icon_pixels);
                active_area_index_ = static_cast<std::size_t>(-1);
                active_area_observed_ = false;
                door_markers_ = std::move(static_door_markers);
                portal_generation_ = static_cast<u32>(door_markers_.size());
                log_entries_ = std::move(log_entries);
                inventory_descriptions_ = std::move(inventory_descriptions);
                log_index_by_id_.clear();
                for (std::size_t i = 0; i < log_entries_.size(); ++i)
                    log_index_by_id_[log_entries_[i].scan_id] = i;
            }
            catalog_state_.store(2, std::memory_order_release);
        } catch (...) {
            catalog_state_.store(-1, std::memory_order_release);
        }
    }

    bool GuestRead(const EdenDsmodHostApi& host, u64 at, void* out, std::size_t size) const {
        return dsmod_sdk::ReadGuest<dsmod_sdk::MissingIsMapped::Reject>(host, at, out, size);
    }

    bool ReadActorMatrix(const EdenDsmodHostApi& host, u64 actor, std::array<float, 12>& matrix,
                         const char** reason = nullptr) const {
        const auto fail = [&](const char* why) {
            if (reason) *reason = why;
            return false;
        };
        if (!actor || (actor & 7))
            return fail("actor-pointer");
        u64 entity = 0, transform = 0, matrix_at = 0;
        if (!GuestRead(host, actor + 0x08, &entity, sizeof(entity)) || !entity)
            return fail("entity-chain");
        if (!GuestRead(host, entity + 0x20, &transform, sizeof(transform)) || !transform)
            return fail("transform-chain");
        if (!GuestRead(host, transform + 0x40, &matrix_at, sizeof(matrix_at)) || !matrix_at)
            return fail("matrix-pointer");
        if (!GuestRead(host, matrix_at, matrix.data(), sizeof(float) * matrix.size()))
            return fail("matrix-read");
        for (float value : matrix)
            if (!std::isfinite(value) || std::abs(value) > 1000000.f)
                return fail("matrix-finite");
        auto norm = [&](int row) {
            const float* v = matrix.data() + row * 4;
            return v[0] * v[0] + v[1] * v[1] + v[2] * v[2];
        };
        auto dot = [&](int a, int b) {
            const float* x = matrix.data() + a * 4;
            const float* y = matrix.data() + b * 4;
            return x[0] * y[0] + x[1] * y[1] + x[2] * y[2];
        };
        for (int row = 0; row < 3; ++row)
            if (norm(row) < .75f || norm(row) > 1.25f)
                return fail("matrix-norm");
        if (std::abs(dot(0, 1)) > .15f || std::abs(dot(0, 2)) > .15f ||
            std::abs(dot(1, 2)) > .15f)
            return fail("matrix-orthogonal");
        return true;
    }

    bool ReadBallCameraHeading(const EdenDsmodHostApi& host, float& heading) const {
        // CCameraManagerMP1::IsInBallCamera reads the dedicated CBallCameraMP1 at +0x88.
        const u64 manager = host.main_base + kStateManagerContainer;
        u64 camera = 0, vtable = 0;
        std::array<float, 12> matrix{};
        if (!GuestRead(host, manager + 0x88, &camera, sizeof(camera)) ||
            !camera || (camera & 7) ||
            !GuestRead(host, camera, &vtable, sizeof(vtable)) ||
            vtable != host.main_base + kBallCameraVtable ||
            !ReadActorMatrix(host, camera, matrix))
            return false;
        // CTransform4f::LookAt puts forward in column Z. Project onto XZ
        // before extracting yaw so camera pitch and roll do not drive the map.
        if (std::hypot(matrix[2], matrix[10]) < .05f)
            return false;
        heading = std::atan2(matrix[2], matrix[10]);
        return true;
    }

    bool ValidatePlayer(const EdenDsmodHostApi& host, u64 player, std::array<float, 12>& matrix,
                        const char** reason = nullptr, u32* morph_state = nullptr) const {
        const auto fail = [&](const char* why) {
            if (reason) *reason = why;
            return false;
        };
        if (!ReadActorMatrix(host, player, matrix, reason))
            return false;
        u32 morph = 0, orbit = 0;
        if (!GuestRead(host, player + 0x4d4, &morph, sizeof(morph)) ||
            !GuestRead(host, player + 0x4e0, &orbit, sizeof(orbit)))
            return fail("state-read");
        if (morph > 8 || orbit > 16)
            return fail("state-range");
        if (morph_state) *morph_state = morph;
        return true;
    }

    bool GameplayReady(const EdenDsmodHostApi& host) const {
        // Use the same exact-build CGameStateMP1 -> CPlayerStateMP1 chain as the
        // declarative energy/inventory telemetry. Discovery before this chain is
        // populated races save loading and can exhaust every fast pass before the
        // live simulation objects exist.
        if (!host.main_base || host.main_size <= kGameStateGlobal + sizeof(u64))
            return false;
        u64 game_state = 0, player_state = 0;
        if (!GuestRead(host, host.main_base + kGameStateGlobal,
                       &game_state, sizeof(game_state)) || !game_state ||
            !GuestRead(host, game_state + 0x20,
                       &player_state, sizeof(player_state)) || !player_state)
            return false;
        float energy = 0.f;
        u32 missiles = 0, missile_max = 0, tanks = 0, beam = 0, visor = 0;
        if (!GuestRead(host, player_state + 0x0c, &energy, sizeof(energy)) ||
            !GuestRead(host, player_state + 0x4c, &missiles, sizeof(missiles)) ||
            !GuestRead(host, player_state + 0x50, &missile_max, sizeof(missile_max)) ||
            !GuestRead(host, player_state + 0xf0, &tanks, sizeof(tanks)) ||
            !GuestRead(host, player_state + 0x08, &beam, sizeof(beam)) ||
            !GuestRead(host, player_state + 0x18, &visor, sizeof(visor)))
            return false;
        const float energy_max = static_cast<float>(tanks * 100 + 99);
        return std::isfinite(energy) && tanks <= 14 && energy >= 0.f &&
               energy <= energy_max && missile_max <= 250 && missiles <= missile_max &&
               beam <= 3 && visor <= 3;
    }

    void SelectActiveArea(const EdenDsmodHostApi& host, bool player_route_changed) {
        if (!player_valid_ || cmap_.meshes.empty())
            return;
        const Vec3 player{player_matrix_[3], player_matrix_[7], player_matrix_[11]};
        // The structurally valid inactive player object repeatedly observed before a
        // save loads has this exact identity transform. Do not let it select a world.
        if (active_area_index_ >= cmap_.meshes.size() &&
            std::abs(player.x) < .01f && std::abs(player.y - 2.5f) < .01f &&
            std::abs(player.z) < .01f)
            return;
        const auto contains_player = [&](const AreaMesh& area, float margin) {
            if (!area.mesh || area.mesh->vertices.empty()) return false;
            float min_x = 1e30f, min_z = 1e30f, max_x = -1e30f, max_z = -1e30f;
            for (const auto& v : area.mesh->vertices) {
                min_x = std::min(min_x, v.x); max_x = std::max(max_x, v.x);
                min_z = std::min(min_z, v.z); max_z = std::max(max_z, v.z);
            }
            return player.x >= min_x - margin && player.x <= max_x + margin &&
                   player.z >= min_z - margin && player.z <= max_z + margin;
        };
        // GetCurrentAreaAssetId follows logic +8 to CStateManager, then its
        // +0x4e0140 area manager. The manager returns the ID at [manager]+4.
        u64 state_manager = 0, area_manager = 0, current_area = 0;
        Id current_area_id{};
        std::size_t game_area_index = cmap_.meshes.size();
        if (GuestRead(host, game_logic_ + 8, &state_manager, sizeof(state_manager)) &&
            state_manager &&
            GuestRead(host, state_manager + 0x4e0140, &area_manager, sizeof(area_manager)) &&
            area_manager && GuestRead(host, area_manager, &current_area, sizeof(current_area)) &&
            current_area &&
            GuestRead(host, current_area + 4, current_area_id.data(), current_area_id.size()) &&
            !IsZero(current_area_id)) {
            const auto area = std::find_if(cmap_.meshes.begin(), cmap_.meshes.end(),
                [&](const AreaMesh& candidate) { return candidate.id == current_area_id; });
            // Mesh bounds can omit ledges or extend into adjacent rooms. Keep
            // the live area ID authoritative within the current world. Retain
            // the spatial check for initial selection and elevator handoffs.
            const bool same_world = area != cmap_.meshes.end() &&
                active_area_index_ < cmap_.meshes.size() &&
                area->world == cmap_.meshes[active_area_index_].world;
            if (area != cmap_.meshes.end() && (same_world || contains_player(*area, 2.f)))
                game_area_index = static_cast<std::size_t>(area - cmap_.meshes.begin());
        }
        const bool game_area_resolved = game_area_index < cmap_.meshes.size();
        // Anchor proximity moved into this hallway early and was asymmetric on the
        // return trip. Retain a room only while Samus remains inside its actual X/Z
        // collision bounds; use anchors only to break ties or as a fallback.
        std::string preferred_world;
        const std::string current_world = active_area_index_ < cmap_.meshes.size()
            ? cmap_.meshes[active_area_index_].world : std::string{};
        if (active_area_index_ < cmap_.meshes.size()) {
            const auto& previous = cmap_.meshes[active_area_index_];
            const Vec3 anchor{previous.mesh->transform[3], previous.mesh->transform[7],
                              previous.mesh->transform[11]};
            const double jump_x = double(player.x) - anchor.x;
            const double jump_y = double(player.y) + active_map_y_offset_ - anchor.y;
            const double jump_z = double(player.z) - anchor.z;
            const bool coordinate_jump = jump_x * jump_x + jump_y * jump_y +
                                         jump_z * jump_z > 10000.0;
            // Elevator room names decoded from the game's ROOM catalog identify the
            // destination world. This is only a selection hint at a player-route reset;
            // normal door crossings remain driven by live collision containment.
            if (player_route_changed || coordinate_jump)
                preferred_world = ElevatorDestinationWorld(previous.name, current_world);
            if (!preferred_world.empty() && host.log && pending_area_samples_ == 0) {
                const std::string record = "MPR_MAP_WORLD_HINT|from=" + previous.name +
                    "|to=" + preferred_world + "|player=" +
                    std::to_string(player.x) + "," + std::to_string(player.y) + "," +
                    std::to_string(player.z);
                host.log(host.userdata, EDEN_DSMOD_LOG_INFO, record.c_str());
            }
        }
        if (!game_area_resolved && preferred_world.empty() && active_area_index_ < cmap_.meshes.size() &&
            contains_player(cmap_.meshes[active_area_index_], .75f)) {
            active_area_observed_ = true;
            pending_area_index_ = static_cast<std::size_t>(-1);
            pending_area_samples_ = 0;
            return;
        }
        std::size_t nearest = game_area_resolved ? game_area_index : 0;
        double nearest_distance = 1.0e300;
        bool found_containing = false;
        const std::string& selection_world = preferred_world.empty()
            ? current_world : preferred_world;
        for (std::size_t i = 0; !game_area_resolved && i < cmap_.meshes.size(); ++i) {
            const auto& area = cmap_.meshes[i];
            if (!area.mesh) continue;
            if (!selection_world.empty() && area.world != selection_world) continue;
            const bool containing = contains_player(area, .75f);
            if (found_containing && !containing) continue;
            if (containing && !found_containing) {
                found_containing = true;
                nearest_distance = 1.0e300;
            }
            // The separately stored CMAP offset is zero for these MP1 records. The
            // room's world anchor is the translation column of its validated 3x4
            // area transform (Landing Site: -348.011, -31.3927, -354.407).
            const Vec3 anchor{area.mesh->transform[3], area.mesh->transform[7],
                              area.mesh->transform[11]};
            const double dx = double(player.x) - anchor.x;
            const double dy = double(player.y) + RoomMapYOffset(area, player.y) - anchor.y;
            const double dz = double(player.z) - anchor.z;
            const double distance = dx * dx + dy * dy + dz * dz;
            if (distance < nearest_distance) {
                nearest_distance = distance;
                nearest = i;
            }
        }
        if (nearest == active_area_index_) {
            pending_area_index_ = static_cast<std::size_t>(-1);
            pending_area_samples_ = 0;
            return;
        }
        if (nearest != pending_area_index_) {
            pending_area_index_ = nearest;
            pending_area_samples_ = 1;
            return;
        }
        // Require several consecutive live samples so standing at a doorway cannot
        // make the two adjacent room maps flicker back and forth.
        if (++pending_area_samples_ < 3)
            return;
        const std::size_t previous = active_area_index_;
        const bool learn_transition = active_area_observed_ &&
            previous < cmap_.meshes.size() && nearest < cmap_.meshes.size() &&
            cmap_.meshes[previous].world == cmap_.meshes[nearest].world;
        previous_map_room_ = learn_transition ? previous : static_cast<std::size_t>(-1);
        if (previous >= cmap_.meshes.size())
            next_door_refresh_ = {};
        active_area_index_ = nearest;
        active_map_y_offset_ = RoomMapYOffset(cmap_.meshes[nearest], player.y);
        active_area_observed_ = true;
        pending_area_index_ = static_cast<std::size_t>(-1);
        pending_area_samples_ = 0;
        if (learn_transition) {
            DoorMarker* marker = nullptr;
            for (auto& candidate : door_markers_)
                if ((candidate.area_a == previous && candidate.area_b == nearest) ||
                    (candidate.area_a == nearest && candidate.area_b == previous)) {
                    marker = &candidate;
                    break;
                }
            bool marker_changed = false;
            const bool catalog_marker = marker && marker->samples == 0;
            if (!marker) {
                const Vec3 from{cmap_.meshes[previous].mesh->transform[3], 0.f,
                                cmap_.meshes[previous].mesh->transform[11]};
                const Vec3 to{cmap_.meshes[nearest].mesh->transform[3], 0.f,
                              cmap_.meshes[nearest].mesh->transform[11]};
                const float nx = to.x - from.x, nz = to.z - from.z;
                const float length = std::hypot(nx, nz);
                const Vec3 tangent = length > .001f
                    ? Vec3{-nz / length, 0.f, nx / length} : Vec3{1.f, 0.f, 0.f};
                door_markers_.push_back({previous, nearest, player, tangent, 1});
                marker = &door_markers_.back();
                marker_changed = true;
            } else if (!catalog_marker) {
                const float n = static_cast<float>(marker->samples);
                marker->position.x = (marker->position.x * n + player.x) / (n + 1.f);
                marker->position.y = (marker->position.y * n + player.y) / (n + 1.f);
                marker->position.z = (marker->position.z * n + player.z) / (n + 1.f);
                ++marker->samples;
                marker_changed = true;
            }
            if (marker_changed)
                ++portal_generation_;
            if (host.log) {
                // Catalog/DOCK portals already identify the actual shared boundary.
                // A room transition is observed only after the containment debounce;
                // cutscenes can additionally relocate Samus well inside the destination.
                // Never replace a catalog portal with that delayed player position.
                // Preserve the observation in the log so vertical calibration can use
                // normal crossings while explicitly identifying cinematic outliers.
                const std::string record = std::string(catalog_marker
                    ? "MPR_MAP_PORTAL_OBSERVED|source=catalog"
                    : "MPR_MAP_PORTAL_LEARNED|source=transition") + "|from=" +
                    cmap_.meshes[previous].name + "|to=" +
                    cmap_.meshes[nearest].name + "|samples=" +
                    std::to_string(marker->samples) + "|position=" +
                    std::to_string(marker->position.x) + "," +
                    std::to_string(marker->position.y) + "," +
                    std::to_string(marker->position.z) + "|player=" +
                    std::to_string(player.x) + "," +
                    std::to_string(player.y) + "," +
                    std::to_string(player.z);
                host.log(host.userdata, EDEN_DSMOD_LOG_INFO, record.c_str());
            }
        }
        if (previous < cmap_.meshes.size())
            next_room_image_ = std::chrono::steady_clock::now() + std::chrono::milliseconds(750);
        if (host.log) {
            const auto& area = cmap_.meshes[active_area_index_];
            const Vec3 anchor{area.mesh->transform[3], area.mesh->transform[7],
                              area.mesh->transform[11]};
            char record[512]{};
            std::snprintf(record, sizeof record,
                          "MPR_MAP_AREA_SELECTED|index=%llu|name=%s|player=%.2f,%.2f,%.2f|anchor=%.2f,%.2f,%.2f|distance=%.2f|source=%s",
                          static_cast<unsigned long long>(active_area_index_), area.name.c_str(),
                          player.x, player.y, player.z, anchor.x, anchor.y, anchor.z,
                          std::hypot(player.x - anchor.x, player.y - anchor.y, player.z - anchor.z),
                          game_area_resolved ? "game-area" : "geometry");
            host.log(host.userdata, EDEN_DSMOD_LOG_INFO, record);
        }
    }

    void RefreshPlayer(const EdenDsmodHostApi& host) {
        player_valid_ = false;
        PlayerRoute* best = nullptr;
        double best_score = -1.0;
        for (auto& [address, route] : player_routes_) {
            u64 vtable = 0, player = 0, camera = 0;
            u32 control_flags = 0;
            std::array<float, 12> matrix{};
            const char* reason = "logic-player-read";
            // The player-at-logic+0xd8 relationship observed in several sessions is an
            // allocation detail, not a class invariant. Identify the exact MP1 game-logic
            // class by its executable vtable, then follow the independently documented
            // +0x18 player and +0x30 camera-manager fields. This continues to reject the
            // transient broad lookalike from 0.4.1 without assuming object co-allocation.
            const bool pointer_ok = game_logic_vtable_ && host.main_base &&
                                    GuestRead(host, route.logic, &vtable, sizeof(vtable)) &&
                                    vtable == game_logic_vtable_ &&
                                    GuestRead(host, route.logic + 0x18, &player, sizeof(player)) &&
                                    GuestRead(host, route.logic + 0x30, &camera, sizeof(camera)) &&
                                    GuestRead(host, player + 0x1610,
                                              &control_flags, sizeof(control_flags)) &&
                                    camera == host.main_base + kStateManagerContainer;
            if (!pointer_ok || !ValidatePlayer(host, player, matrix, &reason, &route.morph_state)) {
                ++route.failures;
                if (host.log && (route.failures == 1 || route.failures == 30)) {
                    char record[384]{};
                    std::snprintf(record, sizeof record,
                                  "MPR_PLAYER_ROUTE_FAIL|count=%u|reason=%s|logic=0x%llx|player=0x%llx",
                                  route.failures, pointer_ok ? reason : "logic-player-pointer",
                                  static_cast<unsigned long long>(route.logic),
                                  static_cast<unsigned long long>(player));
                    host.log(host.userdata, EDEN_DSMOD_LOG_WARNING, record);
                }
                continue;
            }
            route.failures = 0;
            route.player = player;
            route.control_flags = control_flags;
            route.changed_now = false;
            if (route.has_matrix) {
                float delta = 0.f;
                for (std::size_t i = 0; i < matrix.size(); ++i)
                    delta = std::max(delta, std::abs(matrix[i] - route.matrix[i]));
                if (delta > .001f) {
                    ++route.changes;
                    // Elevator/loading objects can move only on Y while retaining an
                    // identity heading. That is not proof that the route follows Samus.
                    // Require horizontal translation or heading-basis motion before a
                    // recovered route is allowed to end discovery.
                    const float horizontal = std::hypot(matrix[3] - route.matrix[3],
                                                        matrix[11] - route.matrix[11]);
                    const float heading = std::hypot(matrix[0] - route.matrix[0],
                                                     matrix[2] - route.matrix[2]);
                    if (horizontal > .001f || heading > .001f)
                        ++route.navigation_changes;
                    route.stable_samples = 0;
                    route.changed_now = true;
                } else if (route.stable_samples != UINT32_MAX) {
                    ++route.stable_samples;
                }
            }
            route.matrix = matrix;
            route.has_matrix = true;
            const double position = double(matrix[3]) * matrix[3] +
                                    double(matrix[7]) * matrix[7] +
                                    double(matrix[11]) * matrix[11];
            // Any route whose transform demonstrably changes outranks a static lookalike.
            // Before input supplies that proof, prefer the coherent world-space transform
            // over the inactive identity object repeatedly observed at (0, 2.5, 0).
            const float route_yaw = std::atan2(matrix[2], matrix[0]) * 57.2957795f;
            const bool loading_identity =
                std::abs(matrix[3]) < .01f &&
                std::abs(matrix[7] - 2.5f) < .01f &&
                std::abs(matrix[11]) < .01f &&
                std::abs(route_yaw) < .1f;
            const bool initializing_origin =
                std::abs(matrix[3]) < .01f &&
                std::abs(matrix[7]) < .01f &&
                std::abs(matrix[11]) < .01f &&
                route.navigation_changes == 0;
            // This transform is repeatedly present before a save is active and during
            // world loading. Track it for diagnostics, but never publish or pin it as
            // Samus; doing so leaves the map intentionally unresolved at the origin.
            // The deterministic architecture route also exposes its real CPlayer while
            // that object is still initialized at (0, 0, 0). Publishing that coherent
            // matrix selected an arbitrary overlapping world before player control;
            // the subsequent real Landing Site coordinates then inherited the wrong
            // elevator-world hint and placed all geometry outside the centered view.
            // Retain the route so its first navigation update can qualify it, but do
            // not let either initialization transform choose a room or draw an arrow.
            if (loading_identity || initializing_origin)
                continue;
            // CPlayerMP1::TurnInput tests bit 0 at +0x1610. Do not initially
            // select a loading or cinematic object for which the game itself is
            // refusing turn input. A proven route is retained through pauses and
            // the full map, where this bit may be set temporarily.
            if (!selected_game_logic_ && (control_flags & 1u))
                continue;
            const bool known_inactive_landing =
                std::abs(matrix[3] + 326.52f) < .05f &&
                std::abs(matrix[7] + 18.49f) < .05f &&
                std::abs(matrix[11] + 322.71f) < .05f &&
                std::abs(std::abs(route_yaw) - 179.5f) < .25f;
            // This exact transform has repeatedly appeared as a frozen duplicate while
            // live Samus moved elsewhere in Landing Site. Retain it as a provisional
            // fallback, but make any other validated route outrank it. The signature is
            // game-state evidence, not a guest address.
            const double score = double(route.navigation_changes) * 1.0e15 +
                                 double(route.changes) * 1.0e12 + position -
                                 (known_inactive_landing ? 1.0e18 : 0.0);
            if (!best || score > best_score) {
                best = &route;
                best_score = score;
            }
        }
        // Once a route has been selected, keep it while it remains valid. The
        // heap contains multiple structurally identical game-logic/player snapshots;
        // their cumulative change counts can tie, and the former position tie-breaker
        // briefly selected a distant inactive world copy on hardware. Only hand off a
        // quiet selected route to a currently moving candidate near Samus's last known
        // position. This still recovers from the stale-route case observed after a GPU
        // mode change without allowing a far-away lookalike to flash another room.
        const auto selected_it = player_routes_.find(selected_game_logic_);
        if (selected_it != player_routes_.end() && selected_it->second.failures == 0) {
            PlayerRoute* selected = &selected_it->second;
            best = selected;
            const float selected_yaw =
                std::atan2(selected->matrix[2], selected->matrix[0]) * 57.2957795f;
            const bool selected_known_inactive =
                std::abs(selected->matrix[3] + 326.52f) < .05f &&
                std::abs(selected->matrix[7] + 18.49f) < .05f &&
                std::abs(selected->matrix[11] + 322.71f) < .05f &&
                std::abs(std::abs(selected_yaw) - 179.5f) < .25f;
            if (selected_known_inactive) {
                double nearest_distance = 2500.0;
                for (auto& [address, route] : player_routes_) {
                    if (&route == selected || route.failures != 0)
                        continue;
                    const float yaw = std::atan2(route.matrix[2], route.matrix[0]) * 57.2957795f;
                    const bool also_known_inactive =
                        std::abs(route.matrix[3] + 326.52f) < .05f &&
                        std::abs(route.matrix[7] + 18.49f) < .05f &&
                        std::abs(route.matrix[11] + 322.71f) < .05f &&
                        std::abs(std::abs(yaw) - 179.5f) < .25f;
                    if (also_known_inactive)
                        continue;
                    const double dx = double(route.matrix[3]) - selected->matrix[3];
                    const double dy = double(route.matrix[7]) - selected->matrix[7];
                    const double dz = double(route.matrix[11]) - selected->matrix[11];
                    const double distance = dx * dx + dy * dy + dz * dz;
                    if (distance < nearest_distance) {
                        nearest_distance = distance;
                        best = &route;
                    }
                }
            } else if (!selected->changed_now && selected->stable_samples >= 30) {
                double nearest_distance = 1.0e300;
                PlayerRoute* replacement = nullptr;
                for (auto& [address, route] : player_routes_) {
                    if (&route == selected || route.failures != 0)
                        continue;
                    const bool initial_motion_proof = selected->navigation_changes == 0 &&
                                                      route.navigation_changes > 0;
                    if (!route.changed_now && !initial_motion_proof)
                        continue;
                    const double dx = double(route.matrix[3]) - selected->matrix[3];
                    const double dy = double(route.matrix[7]) - selected->matrix[7];
                    const double dz = double(route.matrix[11]) - selected->matrix[11];
                    const double distance = dx * dx + dy * dy + dz * dz;
                    // A previously moving route may hand off only continuously. If the
                    // initially selected object has never moved, a different route must
                    // demonstrate motion during this module session before distance is
                    // waived. The cumulative proof remains usable if input stops before
                    // this selection pass catches up.
                    const bool continuous = distance <= 2500.0;
                    if ((continuous || initial_motion_proof) &&
                        distance < nearest_distance) {
                        nearest_distance = distance;
                        replacement = &route;
                    }
                }
                if (replacement)
                    best = replacement;
            }
        }
        if (!best)
            return;
        game_logic_ = best->logic;
        player_ = best->player;
        player_matrix_ = best->matrix;
        // During Morph Ball, a missing or nearly vertical camera keeps the last heading.
        if (best->morph_state == 0)
            player_heading_ = std::atan2(player_matrix_[2], player_matrix_[0]);
        else
            ReadBallCameraHeading(host, player_heading_);
        player_valid_ = true;
        const bool player_route_changed = selected_game_logic_ != best->logic;
        SelectActiveArea(host, player_route_changed);
        if (selected_game_logic_ != game_logic_) {
            selected_game_logic_ = game_logic_;
            if (host.log) {
                char record[256]{};
                std::snprintf(record, sizeof record,
                              "MPR_LIVE_PLAYER_SELECTED|logic=0x%llx|player=0x%llx|changes=%u|navigation=%u|position=%.2f,%.2f,%.2f",
                              static_cast<unsigned long long>(game_logic_),
                              static_cast<unsigned long long>(player_), best->changes,
                              best->navigation_changes,
                              player_matrix_[3], player_matrix_[7], player_matrix_[11]);
                host.log(host.userdata, EDEN_DSMOD_LOG_INFO, record);
            }
        }
    }

    void NoteGameLogic(const EdenDsmodHostApi& host, u64 logic, u64 player) {
        u64 vtable = 0;
        if (!GuestRead(host, logic, &vtable, sizeof(vtable)) || !host.main_base ||
            vtable < host.main_base || vtable - host.main_base >= host.main_size)
            return;
        std::array<float, 12> matrix{};
        if (!ValidatePlayer(host, player, matrix))
            return;
        u32 control_flags = 0;
        if (!GuestRead(host, player + 0x1610, &control_flags, sizeof(control_flags)))
            return;
        if (!game_logic_vtable_) {
            game_logic_vtable_ = vtable;
            if (host.log) {
                char record[192]{};
                std::snprintf(record, sizeof record,
                              "MPR_GAME_LOGIC_VTABLE|address=0x%llx|main_offset=0x%llx",
                              static_cast<unsigned long long>(vtable),
                              static_cast<unsigned long long>(vtable - host.main_base));
                host.log(host.userdata, EDEN_DSMOD_LOG_INFO, record);
            }
        } else if (vtable != game_logic_vtable_) {
            return;
        }
        auto [it, inserted] = player_routes_.try_emplace(logic);
        if (!inserted)
            return;
        it->second.logic = logic;
        it->second.player = player;
        it->second.matrix = matrix;
        it->second.control_flags = control_flags;
        it->second.has_matrix = true;
        if (host.log) {
            char record[256]{};
            const float yaw = std::atan2(matrix[2], matrix[0]) * 57.2957795f;
            std::snprintf(record, sizeof record,
                          "MPR_PLAYER_ROUTE_CANDIDATE|logic=0x%llx|player=0x%llx|position=%.2f,%.2f,%.2f|yaw=%.1f|control=0x%x",
                          static_cast<unsigned long long>(logic),
                          static_cast<unsigned long long>(player),
                          matrix[3], matrix[7], matrix[11], yaw, control_flags);
            host.log(host.userdata, EDEN_DSMOD_LOG_INFO, record);
        }
    }

    bool DiscoverPlayerFromArchitecture(const EdenDsmodHostApi& host) {
        game_io_window_ = 0;
        game_preload_io_present_ = false;
        if (!host.main_base ||
            host.main_size <= kStateManagerContainer + sizeof(u64) ||
            !heap_begin_ || heap_end_ <= heap_begin_)
            return false;

        const u64 architecture = host.main_base + kGameArchitectureSupport;
        const u64 expected_vtable = host.main_base + kGameLogicVtable;
        const u64 expected_camera = host.main_base + kStateManagerContainer;
        game_logic_vtable_ = expected_vtable;
        std::unordered_set<u64> visited;
        u32 nodes = 0, state_candidates = 0, routes = 0;
        const bool trace_windows = !architecture_windows_traced_ && GameplayReady(host);

        // CIOWinManager has independent message/draw lists at +0 and +8. Each
        // 0x20-byte node stores its IOWin pointer at +0 and its next node at +0x18.
        for (const u64 head_offset : {u64{0}, u64{8}}) {
            u64 node = 0;
            if (!GuestRead(host, architecture + kIoWinManager + head_offset,
                           &node, sizeof(node)))
                continue;
            for (u32 depth = 0; node && depth < 64; ++depth) {
                if ((node & 7) || node < heap_begin_ || node >= heap_end_ ||
                    !visited.insert(node).second)
                    break;
                std::array<u64, 4> record{};
                if (!GuestRead(host, node, record.data(), sizeof(record)))
                    break;
                ++nodes;
                const u64 window = record[0];
                node = record[3];
                if (!window || (window & 7) || window < heap_begin_ || window >= heap_end_)
                    continue;

                // CGameIOWinMP1 owns its concrete CInGameGuiManagerMP1 at +0x48.
                // The latter stores CAutoMapperMP1 at +0xa8 after load completion.
                // All three offsets and the concrete IOWin vtable are exact-build
                // relationships recovered from their direct call sites.
                u64 window_vtable = 0;
                const bool has_window_vtable =
                    GuestRead(host, window, &window_vtable, sizeof(window_vtable));
                const bool is_game_io = has_window_vtable &&
                                        window_vtable == host.main_base + kGameIoWinVtable;
                const bool is_preload_io = has_window_vtable &&
                    window_vtable == host.main_base + kGamePreloadIoWinVtable;
                if (is_game_io) game_io_window_ = window;
                if (is_preload_io) game_preload_io_present_ = true;
                if (trace_windows && host.log) {
                    u64 pointer48 = 0, pointer48_vtable = 0, pointer_a8 = 0;
                    GuestRead(host, window + 0x48, &pointer48, sizeof(pointer48));
                    if (pointer48 >= heap_begin_ && pointer48 < heap_end_) {
                        GuestRead(host, pointer48, &pointer48_vtable,
                                  sizeof(pointer48_vtable));
                        GuestRead(host, pointer48 + 0xa8, &pointer_a8,
                                  sizeof(pointer_a8));
                    }
                    char record_text[256]{};
                    std::snprintf(record_text, sizeof record_text,
                                  "MPR_ARCH_WINDOW|head=%llu|depth=%u|window=0x%llx|vtable=0x%llx|offset=0x%llx|p48=0x%llx|p48vt=0x%llx|p48a8=0x%llx",
                                  static_cast<unsigned long long>(head_offset), depth,
                                  static_cast<unsigned long long>(window),
                                  static_cast<unsigned long long>(window_vtable),
                                  static_cast<unsigned long long>(
                                      has_window_vtable && window_vtable >= host.main_base
                                          ? window_vtable - host.main_base : 0),
                                  static_cast<unsigned long long>(pointer48),
                                  static_cast<unsigned long long>(pointer48_vtable),
                                  static_cast<unsigned long long>(pointer_a8));
                    host.log(host.userdata, EDEN_DSMOD_LOG_INFO, record_text);
                }
                if (trace_windows && is_game_io && host.log) {
                    u64 state = 0, logic = 0, logic_vtable = 0;
                    u64 gui_interface = 0, gui_candidate = 0;
                    u64 gui_candidate_vtable = 0, gui_candidate_a8 = 0;
                    GuestRead(host, window + 0x38, &state, sizeof(state));
                    if (state >= heap_begin_ && state < heap_end_) {
                        GuestRead(host, state + kStateManagerGameLogic,
                                  &logic, sizeof(logic));
                        if (logic >= heap_begin_ && logic < heap_end_)
                            GuestRead(host, logic, &logic_vtable,
                                      sizeof(logic_vtable));
                    }
                    GuestRead(host, window + 0x48, &gui_interface,
                              sizeof(gui_interface));
                    if (gui_interface >= heap_begin_ && gui_interface < heap_end_) {
                        GuestRead(host, gui_interface, &gui_candidate,
                                  sizeof(gui_candidate));
                        if (gui_candidate >= heap_begin_ && gui_candidate < heap_end_) {
                            GuestRead(host, gui_candidate, &gui_candidate_vtable,
                                      sizeof(gui_candidate_vtable));
                            GuestRead(host, gui_candidate + 0xa8, &gui_candidate_a8,
                                      sizeof(gui_candidate_a8));
                        }
                    }
                    char chain_text[384]{};
                    std::snprintf(chain_text, sizeof chain_text,
                                  "MPR_GAME_IO_CHAIN|window=0x%llx|state=0x%llx|logic=0x%llx|logic_vtable=0x%llx|logic_offset=0x%llx|gui_interface=0x%llx|gui_candidate=0x%llx|gui_vtable=0x%llx|gui_offset=0x%llx|gui_a8=0x%llx",
                                  static_cast<unsigned long long>(window),
                                  static_cast<unsigned long long>(state),
                                  static_cast<unsigned long long>(logic),
                                  static_cast<unsigned long long>(logic_vtable),
                                  static_cast<unsigned long long>(
                                      logic_vtable >= host.main_base
                                          ? logic_vtable - host.main_base : 0),
                                  static_cast<unsigned long long>(gui_interface),
                                  static_cast<unsigned long long>(gui_candidate),
                                  static_cast<unsigned long long>(gui_candidate_vtable),
                                  static_cast<unsigned long long>(
                                      gui_candidate_vtable >= host.main_base
                                          ? gui_candidate_vtable - host.main_base : 0),
                                  static_cast<unsigned long long>(gui_candidate_a8));
                    host.log(host.userdata, EDEN_DSMOD_LOG_INFO, chain_text);
                }

                // Generic CStateManagerIOWin derivatives copy the strong pointer's
                // object to +0x20. CGameIOWinMP1 retains it at +0x38; TimerTick's
                // direct load independently confirms that class-specific offset.
                u64 state_manager = 0;
                if (!GuestRead(host, window + ((is_game_io || is_preload_io) ? 0x38 : 0x20), &state_manager,
                               sizeof(state_manager)) ||
                    !state_manager || (state_manager & 7) ||
                    state_manager < heap_begin_ || state_manager >= heap_end_ ||
                    state_manager > heap_end_ - kStateManagerGameLogic - sizeof(u64))
                    continue;
                ++state_candidates;

                u64 logic = 0, vtable = 0, player = 0, camera = 0;
                if (!GuestRead(host, state_manager + kStateManagerGameLogic,
                               &logic, sizeof(logic)) ||
                    !logic || (logic & 7) || logic < heap_begin_ || logic >= heap_end_ ||
                    !GuestRead(host, logic, &vtable, sizeof(vtable)) ||
                    vtable != expected_vtable ||
                    !GuestRead(host, logic + 0x18, &player, sizeof(player)) ||
                    !GuestRead(host, logic + 0x30, &camera, sizeof(camera)) ||
                    camera != expected_camera)
                    continue;
                NoteGameLogic(host, logic, player);
                ++routes;
            }
        }

        if (!routes && !selected_game_logic_ && GameplayReady(host) && host.log &&
            (++architecture_miss_samples_ == 1 || architecture_miss_samples_ % 1800 == 0)) {
            char record[160]{};
            std::snprintf(record, sizeof record,
                          "MPR_ARCH_ROUTE_MISS|sample=%u|nodes=%u|state_candidates=%u",
                          architecture_miss_samples_, nodes, state_candidates);
            host.log(host.userdata, EDEN_DSMOD_LOG_WARNING, record);
        } else if (routes) {
            architecture_miss_samples_ = 0;
        }
        if (trace_windows)
            architecture_windows_traced_ = true;
        return routes != 0;
    }

    void ProbeMapRuntime(const EdenDsmodHostApi& host) {
        if (!selected_game_logic_ || !host.main_base)
            return;
        // PrimeRecomp establishes that CAutoMapController is constructed from the
        // state manager. Exact Remastered constructor disassembly loads the active
        // CStateManagerGameLogicMP1 at state +0x4e0150, then copies logic +0x20 to
        // controller +0x30. The already-selected live logic therefore provides the
        // same IWorldMP1 directly, without discovering CAutoMapper's owner.
        u64 world = 0, map_world = 0;
        if (!map_route_traced_) {
            u64 player = 0, logic_world = 0, logic_state = 0, camera = 0;
            u64 world_vtable = 0, virtual_world_id = 0, virtual_map_world = 0;
            u64 raw_world_08 = 0, raw_world_10 = 0, raw_world_18 = 0,
                raw_world_20 = 0, raw_world_28 = 0, raw_world_30 = 0;
            GuestRead(host, selected_game_logic_ + 0x18, &player, sizeof(player));
            GuestRead(host, selected_game_logic_ + 0x20, &logic_world,
                      sizeof(logic_world));
            GuestRead(host, selected_game_logic_ + 0x28, &logic_state,
                      sizeof(logic_state));
            GuestRead(host, selected_game_logic_ + 0x30, &camera, sizeof(camera));
            if (logic_world && !(logic_world & 7) && logic_world >= heap_begin_ &&
                logic_world < heap_end_) {
                GuestRead(host, logic_world, &world_vtable, sizeof(world_vtable));
                GuestRead(host, logic_world + 0x08, &raw_world_08,
                          sizeof(raw_world_08));
                GuestRead(host, logic_world + 0x10, &raw_world_10,
                          sizeof(raw_world_10));
                GuestRead(host, logic_world + 0x18, &raw_world_18,
                          sizeof(raw_world_18));
                GuestRead(host, logic_world + 0x20, &raw_world_20,
                          sizeof(raw_world_20));
                GuestRead(host, logic_world + 0x28, &raw_world_28,
                          sizeof(raw_world_28));
                GuestRead(host, logic_world + 0x30, &raw_world_30,
                          sizeof(raw_world_30));
                if (world_vtable >= host.main_base) {
                    GuestRead(host, world_vtable + 0x10, &virtual_world_id,
                              sizeof(virtual_world_id));
                    GuestRead(host, world_vtable + 0x28, &virtual_map_world,
                              sizeof(virtual_map_world));
                }
            }
            if (host.log) {
                char record[1024]{};
                std::snprintf(
                    record, sizeof record,
                    "MPR_MAP_ROUTE_STAGE|logic=0x%llx|player=0x%llx|world=0x%llx|state=0x%llx|camera=0x%llx|world_vtable=0x%llx|vtable_offset=0x%llx|virtual_world_id_offset=0x%llx|virtual_map_world_offset=0x%llx|world_qwords=0x%llx,0x%llx,0x%llx,0x%llx,0x%llx,0x%llx",
                    static_cast<unsigned long long>(selected_game_logic_),
                    static_cast<unsigned long long>(player),
                    static_cast<unsigned long long>(logic_world),
                    static_cast<unsigned long long>(logic_state),
                    static_cast<unsigned long long>(camera),
                    static_cast<unsigned long long>(world_vtable),
                    static_cast<unsigned long long>(
                        world_vtable >= host.main_base
                            ? world_vtable - host.main_base : 0),
                    static_cast<unsigned long long>(
                        virtual_world_id >= host.main_base
                            ? virtual_world_id - host.main_base : 0),
                    static_cast<unsigned long long>(
                        virtual_map_world >= host.main_base
                            ? virtual_map_world - host.main_base : 0),
                    static_cast<unsigned long long>(raw_world_08),
                    static_cast<unsigned long long>(raw_world_10),
                    static_cast<unsigned long long>(raw_world_18),
                    static_cast<unsigned long long>(raw_world_20),
                    static_cast<unsigned long long>(raw_world_28),
                    static_cast<unsigned long long>(raw_world_30));
                host.log(host.userdata, EDEN_DSMOD_LOG_INFO, record);
            }
            map_route_traced_ = true;
        }
        Id world_id{};
        if (!GuestRead(host, selected_game_logic_ + 0x20, &world, sizeof(world)) ||
            !world || (world & 7) || world < heap_begin_ || world >= heap_end_ ||
            !GuestRead(host, world + 0x0c, world_id.data(), world_id.size()) ||
            IsZero(world_id) ||
            !GuestRead(host, world + 0x28, &map_world, sizeof(map_world)) ||
            !map_world || (map_world & 7) || map_world < heap_begin_ ||
            map_world >= heap_end_)
            return;
        const bool refresh = map_world == map_runtime_signature_;
        const auto now = std::chrono::steady_clock::now();
        if (refresh && now < next_door_refresh_)
            return;
        next_door_refresh_ = now + std::chrono::seconds(1);

        if (!map_world_traced_) {
            std::array<u64, 8> qwords{};
            GuestRead(host, map_world, qwords.data(), sizeof(qwords));
            if (host.log) {
                char record[768]{};
                std::snprintf(
                    record, sizeof record,
                    "MPR_MAP_WORLD_STAGE|world=0x%llx|world_id=%s|map_world=0x%llx|qwords=0x%llx,0x%llx,0x%llx,0x%llx,0x%llx,0x%llx,0x%llx,0x%llx",
                    static_cast<unsigned long long>(world),
                    HexId(world_id).c_str(),
                    static_cast<unsigned long long>(map_world),
                    static_cast<unsigned long long>(qwords[0]),
                    static_cast<unsigned long long>(qwords[1]),
                    static_cast<unsigned long long>(qwords[2]),
                    static_cast<unsigned long long>(qwords[3]),
                    static_cast<unsigned long long>(qwords[4]),
                    static_cast<unsigned long long>(qwords[5]),
                    static_cast<unsigned long long>(qwords[6]),
                    static_cast<unsigned long long>(qwords[7]));
                host.log(host.userdata, EDEN_DSMOD_LOG_INFO, record);
            }
            map_world_traced_ = true;
        }

        s32 area_count = 0;
        u64 area_ids = 0, area_values = 0;
        if (!GuestRead(host, map_world + 0x18, &area_count, sizeof(area_count)) ||
            !GuestRead(host, map_world + 0x20, &area_ids, sizeof(area_ids)) ||
            !GuestRead(host, map_world + 0x30, &area_values, sizeof(area_values)) ||
            area_count <= 0 || area_count > 512 || !area_ids || !area_values)
            return;

        u64 current_game_state = 0;
        if (GuestRead(host, host.main_base + kGameStateGlobal, &current_game_state,
                      sizeof(current_game_state)) &&
            current_game_state >= heap_begin_ && current_game_state < heap_end_)
            game_state_ = current_game_state;
        else
            game_state_ = 0;

        // CGameStateMP1::StateForWorld uses a 0x50-byte world-state array at
        // +0x10/+0x18. Each entry owns CMapWorldInfoMP1 at +0x30.
        u64 map_world_info = 0;
        s32 state_count = 0;
        u64 state_entries = 0;
        if (GuestRead(host, game_state_ + 0x10, &state_count, sizeof(state_count)) &&
            GuestRead(host, game_state_ + 0x18, &state_entries, sizeof(state_entries)) &&
            state_count > 0 && state_count <= 64 && state_entries) {
            std::array<u8, 0x50> state{};
            for (s32 i = 0; i < state_count; ++i) {
                if (!GuestRead(host, state_entries + u64(i) * state.size(),
                               state.data(), state.size()))
                    break;
                Id id{};
                std::memcpy(id.data(), state.data(), id.size());
                if (id == world_id) {
                    map_world_info = dsmod_sdk::Le64(state.data() + 0x30);
                    break;
                }
            }
        }

        s32 visited_count = 0;
        u64 visited_ids = 0, visited_values = 0;
        if (map_world_info) {
            if (!GuestRead(host, map_world_info + 0x50, &visited_count,
                           sizeof(visited_count)) ||
                !GuestRead(host, map_world_info + 0x58, &visited_ids,
                           sizeof(visited_ids)) ||
                !GuestRead(host, map_world_info + 0x68, &visited_values,
                           sizeof(visited_values)) ||
                visited_count < 0 || visited_count > 4096) {
                visited_count = 0;
                visited_ids = 0;
                visited_values = 0;
            }
        }
        auto door_visited = [&](const Id& id) {
            if (!visited_ids || !visited_values) return false;
            Id candidate{};
            for (s32 i = 0; i < visited_count; ++i) {
                if (!GuestRead(host, visited_ids + u64(i) * candidate.size(),
                               candidate.data(), candidate.size()))
                    return false;
                if (candidate != id) continue;
                u8 value = 0;
                return GuestRead(host, visited_values + u64(i), &value, sizeof(value)) &&
                    value != 0;
            }
            return false;
        };

        if (refresh) {
            if (!map_world_info || active_area_index_ >= cmap_.meshes.size())
                return;
            // IsWorldOrAreaMapped checks the world flag before its per-area table.
            u8 world_map_flag = 0;
            const bool world_mapped = GuestRead(host, map_world_info + 0x78,
                &world_map_flag, sizeof(world_map_flag)) && world_map_flag != 0;
            if (neighbor_probe_area_ != active_area_index_ ||
                neighbor_world_mapped_ != world_mapped) {
                neighbor_probe_area_ = active_area_index_;
                neighbor_world_mapped_ = world_mapped;
                // Map image keys already carry the active room index. Let the
                // normal room and movement updates refresh this view.
                neighbor_rooms_.clear();
                const auto lookup = [&](const Id& id, u64 offset) -> int {
                    s32 size = 0;
                    u64 ids = 0, values = 0;
                    if (!GuestRead(host, map_world_info + offset, &size, sizeof(size)) ||
                        size < 0 || size > 512 ||
                        !GuestRead(host, map_world_info + offset + 8, &ids, sizeof(ids)) ||
                        !GuestRead(host, map_world_info + offset + 24, &values, sizeof(values)))
                        return -1;
                    for (s32 i = 0; i < size; ++i) {
                        Id entry{};
                        if (!GuestRead(host, ids + u64(i) * entry.size(), entry.data(), entry.size()))
                            return -1;
                        if (entry != id) continue;
                        u8 value = 0;
                        return GuestRead(host, values + u64(i), &value, sizeof(value))
                            ? int(value != 0) : -1;
                    }
                    return 0;
                };
                {
                    std::unordered_set<std::size_t> seen;
                    for (const auto& link : door_markers_) {
                        if (link.exact || link.samples || link.area_a == link.area_b) continue;
                        const auto neighbor = link.area_a == active_area_index_ ? link.area_b :
                            link.area_b == active_area_index_ ? link.area_a : cmap_.meshes.size();
                        if (neighbor >= cmap_.meshes.size() || !seen.insert(neighbor).second) continue;
                        const auto& area = cmap_.meshes[neighbor];
                        const int visited = lookup(area.id, 0);
                        const int area_mapped = lookup(area.id, 0x28);
                        // GetIsVisibleToAutoMapper applies the area's authored
                        // mode to the mapped and visited-or-revealed flags.
                        const int mode = neighbor < room_visibility_.size()
                            ? room_visibility_[neighbor] : -1;
                        const bool visited_or_revealed = visited == 1 || area_mapped == 1;
                        const bool visible = mode == 0 ||
                            (mode == 1 && (world_mapped || visited_or_revealed)) ||
                            (mode == 2 && visited_or_revealed) ||
                            (mode < 0 && visited == 1);
                        if (visible)
                            neighbor_rooms_.push_back({neighbor, visited == 1, visited_or_revealed});
                        if (!host.log) continue;
                        char record[512]{};
                        std::snprintf(record, sizeof record,
                            "MPR_NEIGHBOR_CANDIDATE|room=%s|neighbor=%s|visited=%d|rhs_visible=%d|world_mapped=%d|mode=%d|visible=%d",
                            cmap_.meshes[active_area_index_].name.c_str(), area.name.c_str(),
                            visited, area_mapped, int(world_mapped), mode, int(visible));
                        host.log(host.userdata, EDEN_DSMOD_LOG_INFO, record);
                    }
                }
                ++portal_generation_;
            }
            for (auto& marker : door_markers_) {
                if (marker.area_a != active_area_index_ || !marker.authoritative ||
                    !marker.visible || marker.map_type != 1 || IsZero(marker.live_id))
                    continue;
                if (!marker.visited && door_visited(marker.live_id)) {
                    marker.visited = true;
                    ++portal_generation_;
                    if (host.log)
                        host.log(host.userdata, EDEN_DSMOD_LOG_INFO,
                                 "MPR_MAP_SHIELD_VISITED");
                }
            }
            return;
        }

        Id active_id{};
        if (active_area_index_ < cmap_.meshes.size())
            active_id = cmap_.meshes[active_area_index_].id;
        u32 target_areas = 0, door_objects = 0, matched_markers = 0,
            hidden_markers = 0;
        room_visibility_.resize(cmap_.meshes.size(), -1);
        for (s32 area_index = 0; area_index < area_count; ++area_index) {
            Id area_id{};
            if (!GuestRead(host, area_ids + u64(area_index) * area_id.size(),
                           area_id.data(), area_id.size()))
                break;
            const auto mesh_it = std::find_if(
                cmap_.meshes.cbegin(), cmap_.meshes.cend(),
                [&](const AreaMesh& area) { return area.id == area_id; });
            if (mesh_it == cmap_.meshes.cend())
                continue;
            const std::size_t mesh_index = static_cast<std::size_t>(
                std::distance(cmap_.meshes.cbegin(), mesh_it));
            const std::string& name = mesh_it->name;
            const bool log_area = name == "Chozo Ruins / 1_mainplaza" ||
                area_id == active_id;
            u64 area_object = 0;
            if (!GuestRead(host, area_values + u64(area_index) * 16,
                           &area_object, sizeof(area_object)) ||
                !area_object || (area_object & 7) || area_object < heap_begin_ ||
                area_object >= heap_end_)
                continue;
            u32 visibility_mode = 0;
            if (GuestRead(host, area_object + 0x2c, &visibility_mode,
                          sizeof(visibility_mode)) && visibility_mode <= 3)
                room_visibility_[mesh_index] = static_cast<int>(visibility_mode);
            s32 object_count = 0;
            u64 objects = 0;
            u32 render_index = 0;
            if (!GuestRead(host, area_object + 0x28, &render_index,
                           sizeof(render_index)) ||
                !GuestRead(host, area_object + 0x80, &object_count,
                           sizeof(object_count)) ||
                !GuestRead(host, area_object + 0x88, &objects, sizeof(objects)) ||
                object_count < 0 || object_count > 2048 ||
                (object_count && !objects))
                continue;
            ++target_areas;
            const auto world_outlines = cmap_.outlines.find(world_id);
            if (world_outlines != cmap_.outlines.end() && mesh_it->mesh &&
                !mesh_it->mesh->vertices.empty()) {
                const auto room_outline = world_outlines->second.find(render_index);
                if (room_outline != world_outlines->second.end()) {
                    Vec3 lo = mesh_it->mesh->vertices.front(), hi = lo;
                    for (const auto& p : mesh_it->mesh->vertices) {
                        lo = {std::min(lo.x, p.x), std::min(lo.y, p.y), std::min(lo.z, p.z)};
                        hi = {std::max(hi.x, p.x), std::max(hi.y, p.y), std::max(hi.z, p.z)};
                    }
                    const auto inside = [&](const Vec3& p) {
                        constexpr float margin = 2.f;
                        return p.x >= lo.x - margin && p.x <= hi.x + margin &&
                            p.y >= lo.y - margin && p.y <= hi.y + margin &&
                            p.z >= lo.z - margin && p.z <= hi.z + margin;
                    };
                    const auto& segments = *room_outline->second;
                    const bool fits = std::all_of(segments.begin(), segments.end(),
                        [&](const auto& edge) {
                            return inside(edge.first) && inside(edge.second);
                        });
                    if (fits) {
                        live_outlines_[mesh_index] = room_outline->second;
                        const auto world_surfaces = cmap_.surfaces.find(world_id);
                        if (world_surfaces != cmap_.surfaces.end()) {
                            const auto faces = world_surfaces->second.find(render_index);
                            if (faces != world_surfaces->second.end() &&
                                std::all_of(faces->second->vertices.begin(),
                                            faces->second->vertices.end(), inside)) {
                                live_surfaces_[mesh_index] = faces->second;
                                if (host.log && name == "Tallon Overworld / 07_Over_Stonehenge")
                                    host.log(host.userdata, EDEN_DSMOD_LOG_INFO,
                                             "MPR_SURFACE_ACTIVE|room=Artifact Temple");
                            }
                        }
                    }
                    if (host.log && (render_index == 43 || log_area)) {
                        const std::string record = "MPR_OUTLINE_RENDER|room=" + name +
                            "|segments=" + std::to_string(segments.size()) +
                            "|fits=" + std::to_string(fits);
                        host.log(host.userdata, EDEN_DSMOD_LOG_INFO, record.c_str());
                    }
                }
            }
            if (host.log) {
                char record[384]{};
                std::snprintf(record, sizeof record,
                              "MPR_OUTLINE_ROOM_INDEX|room=%s|area_id=%s|render_index=%u",
                              name.c_str(), HexId(area_id).c_str(), render_index);
                host.log(host.userdata, EDEN_DSMOD_LOG_INFO, record);
            }
            if (host.log && log_area) {
                char record[512]{};
                std::snprintf(record, sizeof record,
                              "MPR_MAP_RUNTIME_AREA|room=%s|area_id=%s|area_object=0x%llx|render_index=%u|objects=%d|world_info=0x%llx|visited_records=%d",
                              name.c_str(), HexId(area_id).c_str(),
                              static_cast<unsigned long long>(area_object), render_index,
                              object_count,
                              static_cast<unsigned long long>(map_world_info),
                              visited_count);
                host.log(host.userdata, EDEN_DSMOD_LOG_INFO, record);
            }
            struct RuntimeDoor {
                Id id{};
                Vec3 position{};
                u32 type{};
                u32 visibility{};
            };
            std::vector<RuntimeDoor> runtime_doors;
            std::array<u8, 0xf8> object{};
            for (s32 object_index = 0; object_index < object_count; ++object_index) {
                if (!GuestRead(host, objects + u64(object_index) * object.size(),
                               object.data(), object.size()))
                    break;
                const u32 type = dsmod_sdk::Le32(object.data() + 0x10);
                if (host.log && type > 15 &&
                    (name == "Chozo Ruins / 1a_morphball_shrine" ||
                     name == "Chozo Ruins / 19_hivetotem")) {
                    Id map_id{};
                    std::memcpy(map_id.data(), object.data(), map_id.size());
                    char record[448]{};
                    std::snprintf(record, sizeof record,
                        "MPR_PICKUP_MAP_OBJECT|room=%s|guid=%s|type=%u|local=%.3f,%.3f,%.3f",
                        name.c_str(), HexId(map_id).c_str(), type,
                        LeF32(object.data() + 0x24), LeF32(object.data() + 0x34),
                        LeF32(object.data() + 0x44));
                    host.log(host.userdata, EDEN_DSMOD_LOG_INFO, record);
                }
                if (type > 15) continue;
                const u32 visibility = dsmod_sdk::Le32(object.data() + 0x14);
                Id id{};
                std::memcpy(id.data(), object.data(), id.size());
                const Vec3 position{LeF32(object.data() + 0x24),
                                    LeF32(object.data() + 0x34),
                                    LeF32(object.data() + 0x44)};
                const u32 door_index = dsmod_sdk::Le32(object.data() + 0xd4);
                const bool visited = door_visited(id);
                runtime_doors.push_back({id, position, type, visibility});
                ++door_objects;
                if (host.log && log_area) {
                    char record[768]{};
                    std::snprintf(record, sizeof record,
                                  "MPR_MAP_RUNTIME_DOOR|room=%s|object=%d|guid=%s|type=%u|visibility=%u|visited=%s|door_index=%u|position=%.6f,%.6f,%.6f",
                                  name.c_str(), object_index, HexId(id).c_str(), type,
                                  visibility, visited ? "yes" : "no", door_index,
                                  position.x, position.y, position.z);
                    host.log(host.userdata, EDEN_DSMOD_LOG_INFO, record);
                }
            }

            std::vector<std::size_t> marker_indices;
            for (std::size_t i = 0; i < door_markers_.size(); ++i) {
                auto& marker = door_markers_[i];
                if (!marker.exact || marker.area_a != mesh_index)
                    continue;
                marker.authoritative = true;
                marker.visible = false;
                marker.map_type = 0;
                marker.map_visibility = 0;
                marker_indices.push_back(i);
            }
            struct Match {
                float distance_squared{};
                std::size_t marker{};
                std::size_t door{};
            };
            std::vector<Match> matches;
            for (std::size_t marker : marker_indices) {
                const auto& local = door_markers_[marker].local_position;
                for (std::size_t door = 0; door < runtime_doors.size(); ++door) {
                    const auto& live = runtime_doors[door].position;
                    const float dx = local.x - live.x;
                    const float dy = local.y - live.y;
                    const float dz = local.z - live.z;
                    matches.push_back({dx * dx + dy * dy + dz * dz, marker, door});
                }
            }
            std::sort(matches.begin(), matches.end(),
                      [](const Match& a, const Match& b) {
                          return a.distance_squared < b.distance_squared;
                      });
            std::vector<bool> used_doors(runtime_doors.size(), false);
            std::unordered_set<std::size_t> used_markers;
            // Main Plaza hardware measured all five true pairs at 1.02 units or less.
            // A two-unit radius preserves that validated center convention while
            // excluding the sixth, doorless transition by a wide margin.
            constexpr float kDoorMatchDistanceSquared = 4.f;
            for (const auto& match : matches) {
                if (match.distance_squared > kDoorMatchDistanceSquared)
                    break;
                if (used_doors[match.door] || used_markers.contains(match.marker))
                    continue;
                auto& marker = door_markers_[match.marker];
                const auto& live = runtime_doors[match.door];
                marker.visible = true;
                marker.map_type = live.type;
                marker.map_visibility = live.visibility;
                marker.live_id = live.id;
                marker.visited = live.type == 1 && door_visited(live.id);
                used_doors[match.door] = true;
                used_markers.insert(match.marker);
                ++matched_markers;
            }
            hidden_markers += static_cast<u32>(marker_indices.size() -
                                               used_markers.size());
            if (host.log && log_area) {
                char record[512]{};
                std::snprintf(record, sizeof record,
                              "MPR_MAP_RUNTIME_MATCH|room=%s|markers=%zu|objects=%zu|matched=%zu|hidden=%zu",
                              name.c_str(), marker_indices.size(), runtime_doors.size(),
                              used_markers.size(),
                              marker_indices.size() - used_markers.size());
                host.log(host.userdata, EDEN_DSMOD_LOG_INFO, record);
            }
        }
        if (target_areas) {
            map_runtime_signature_ = map_world;
            ++portal_generation_;
            if (host.log) {
                char record[512]{};
                std::snprintf(record, sizeof record,
                              "MPR_MAP_RUNTIME_RESULT|logic=0x%llx|world=0x%llx|world_id=%s|map_world=0x%llx|areas=%d|targets=%u|doors=%u|matched=%u|hidden=%u",
                              static_cast<unsigned long long>(selected_game_logic_),
                              static_cast<unsigned long long>(world),
                              HexId(world_id).c_str(),
                              static_cast<unsigned long long>(map_world), area_count,
                              target_areas, door_objects, matched_markers,
                              hidden_markers);
                host.log(host.userdata, EDEN_DSMOD_LOG_INFO, record);
            }
        }
    }

    void StartPriorityScan() {
        // Cover both observed allocation bands before falling back to the full heap.
        scan_at_ = heap_begin_ + std::min(heap_end_ - heap_begin_, kPlayerPriorityBegin);
        scan_range_end_ = heap_begin_ + std::min(heap_end_ - heap_begin_, kPlayerPriorityEnd);
        priority_scan_ = scan_at_ < scan_range_end_;
        if (!priority_scan_) {
            scan_at_ = heap_begin_;
            scan_range_end_ = heap_end_;
        }
        scan_wrap_end_ = 0;
        scan_complete_ = false;
    }

    void ResetScan(const EdenDsmodHostApi& host, u64 begin, u64 end) {
        heap_begin_ = begin;
        heap_end_ = end;
        StartPriorityScan();
        priority_retry_until_ = {};
        game_logic_ = 0;
        player_ = 0;
        player_valid_ = false;
        player_heading_ = 0.f;
        selected_game_logic_ = 0;
        recovery_scan_source_ = 0;
        provisional_scan_source_ = 0;
        player_routes_.clear();
        game_logic_vtable_ = host.main_base ? host.main_base + kGameLogicVtable : 0;
        architecture_miss_samples_ = 0;
        game_io_window_ = 0;
        game_preload_io_present_ = false;
        route_missing_since_ = {};
        swap_game_state_ = 0;
        swap_player_state_ = 0;
        swap_pause_seen_ = false;
        selectors_screen_blocked_ = true;
        swap_inputs_ = false;
        swap_refresh_pending_ = true;
        session_game_state_ = 0;
        session_player_state_ = 0;
        architecture_windows_traced_ = false;
        map_route_traced_ = false;
        map_world_traced_ = false;
        gameplay_seen_ = false;
        player_scan_passes_ = 0;
        full_scan_retries_ = 0;
        last_image_key_ = "module:mpr:minimap/empty";
        map_startup_ready_ = false;
        map_startup_deadline_ = {};
        next_map_image_update_ = {};
        next_room_image_ = {};
        selector_slide_ = {};
        last_player_sample_key_.clear();
        last_player_sample_update_ = {};
        map_runtime_signature_ = 0;
        live_outlines_.clear();
        live_surfaces_.clear();
        neighbor_probe_area_ = static_cast<std::size_t>(-1);
        neighbor_world_mapped_ = false;
        neighbor_rooms_.clear();
        room_visibility_.clear();
        previous_map_room_ = static_cast<std::size_t>(-1);
        active_area_index_ = static_cast<std::size_t>(-1);
        active_map_y_offset_ = 0.f;
        pending_area_index_ = static_cast<std::size_t>(-1);
        pending_area_samples_ = 0;
        active_area_observed_ = false;
        std::erase_if(door_markers_, [](const DoorMarker& marker) {
            return marker.samples != 0;
        });
        ++portal_generation_;
        pickup_probe_attempts_ = 0;
        pickup_probe_room_ = static_cast<std::size_t>(-1);
        upgrade_positions_.clear();
        session_collected_pickups_.clear();
        pickup_session_state_ = 0;
        mailbox_collected_pickups_.clear();
        pickup_mailbox_read_ = false;
        pickup_mailbox_attempts_ = 0;
        next_pickup_mailbox_read_ = {};
        pickup_map_room_ = static_cast<std::size_t>(-1);
        pickup_map_collected_ = false;
        next_pickup_probe_ = {};
        pickup_state_manager_ = 0;
        pickup_capacity_.fill(kUnknownPickupCapacity);
        pickup_capacity_gain_.fill(0);
        pickup_gain_until_.fill({});
        target_log_pending_ = kMissingLogEntry;
        target_log_visible_ = kMissingLogEntry;
        target_log_since_ = {};
        target_collision_manager_ = 0;
        target_collision_owner_ = 0;
        target_collision_ids_.clear();
        target_collision_pending_ids_.clear();
        target_collision_scan_slot_ = 0;
        next_target_collision_probe_ = {};
        last_log_scan_count_ = -1;
        last_log_full_count_ = 0;
        log_all_collected_indices_.clear();
        game_state_ = 0;
        if (host.main_base && host.main_size > kGameStateGlobal + sizeof(u64)) {
            GuestRead(host, host.main_base + kGameStateGlobal, &game_state_, sizeof(game_state_));
        }
    }

    bool ReadPickupMailboxes(const EdenDsmodHostApi& host, u64 game_state) {
        s32 count = 0;
        u64 entries = 0;
        if (!game_state ||
            !GuestRead(host, game_state + 0x10, &count, sizeof(count)) ||
            !GuestRead(host, game_state + 0x18, &entries, sizeof(entries)) ||
            count <= 0 || count > 64 || !entries)
            return false;

        // CWorldStateMP1::Mailbox returns the rc_ptr at +0x20.
        // CScriptMailboxMP1::RemoveMemoryRelayMessage iterates 0x38-byte records.
        constexpr std::size_t record_size = 0x38;
        bool complete = true;
        for (s32 i = 0; i < count; ++i) {
            std::array<u8, 0x28> world{};
            if (!GuestRead(host, entries + u64(i) * 0x50, world.data(), world.size())) {
                complete = false;
                continue;
            }
            const u64 mailbox = dsmod_sdk::Le64(world.data() + 0x20);
            std::array<u8, 16> header{};
            if (!mailbox) continue;
            if (!GuestRead(host, mailbox, header.data(), header.size())) {
                complete = false;
                continue;
            }
            const u32 messages = dsmod_sdk::Le32(header.data());
            const u64 data = dsmod_sdk::Le64(header.data() + 8);
            if (messages > 512 || (messages && !data)) {
                complete = false;
                continue;
            }
            std::vector<u8> records(messages * record_size);
            if (messages && !GuestRead(host, data, records.data(), records.size())) {
                complete = false;
                continue;
            }
            for (u32 j = 0; j < messages; ++j) {
                const auto* record = records.data() + j * record_size;
                if (dsmod_sdk::Le32(record + 0x30) != 0x723fa66f) continue;
                Id relay{}, pickup{};
                std::memcpy(relay.data(), record, relay.size());
                std::memcpy(pickup.data(), record + 0x10, pickup.size());
                const auto expected = collection_relays_.find(pickup);
                if (expected != collection_relays_.end() && expected->second == relay &&
                    mailbox_collected_pickups_.insert(pickup).second && host.log) {
                    const auto message = "MPR_PICKUP_SAVED|pickup=" + HexId(pickup) +
                        "|relay=" + HexId(relay);
                    host.log(host.userdata, EDEN_DSMOD_LOG_INFO, message.c_str());
                }
            }
        }
        return complete;
    }

    struct PickupMarker {
        Vec3 position;
        bool collected{};
        u64 component{};
        u32 unique_id{};
        u32 item{};
        u32 capacity{};
        bool was_active{};
        Id instance_id{};
    };

    void UpdatePickupCollection(const EdenDsmodHostApi& host, u64 game_state) {
        if (std::none_of(upgrade_positions_.begin(), upgrade_positions_.end(),
                         [](const PickupMarker& marker) {
                             return marker.was_active && !marker.collected &&
                                    (marker.item == 4 || marker.item == kEnergyTankItem);
                         })) return;
        u64 state = 0, manager = 0;
        std::array<u32, 2> capacity{};
        if (!game_state ||
            !GuestRead(host, game_state + 0x20, &state, sizeof(state)) || !state ||
            !GuestRead(host, state + 0x50, &capacity[0], sizeof(u32)) || capacity[0] > 250 ||
            !GuestRead(host, state + 0xf0, &capacity[1], sizeof(u32)) || capacity[1] > 14 ||
            !GuestRead(host, selected_game_logic_ + 8, &manager, sizeof(manager)) ||
            !manager || manager != pickup_state_manager_) return;

        const auto now = std::chrono::steady_clock::now();
        for (std::size_t i = 0; i < capacity.size(); ++i) {
            auto& previous = pickup_capacity_[i];
            auto& pending = pickup_capacity_gain_[i];
            if (previous != kUnknownPickupCapacity && capacity[i] > previous) {
                pending = capacity[i] - previous;
                pickup_gain_until_[i] = now + std::chrono::milliseconds(500);
            } else if (capacity[i] < previous || now >= pickup_gain_until_[i]) {
                pending = 0;
            }
            previous = capacity[i];
            if (!pending) continue;
            PickupMarker* match = nullptr;
            for (auto& marker : upgrade_positions_) {
                if (!marker.was_active || marker.collected || marker.capacity != pending ||
                    marker.item != (i == 0 ? 4u : kEnergyTankItem)) continue;
                u64 component = 0;
                const u64 slot = manager + 0x3e0060 + u64(marker.unique_id & 0xffff) * 16;
                if (!GuestRead(host, slot, &component, sizeof(component))) continue;
                if (component == marker.component) {
                    u32 unique_id = 0;
                    u8 flags = 0;
                    if (!GuestRead(host, component + 0x18, &unique_id, sizeof(unique_id)) ||
                        unique_id != marker.unique_id ||
                        !GuestRead(host, component + 0x118, &flags, sizeof(flags)) ||
                        (flags & 3) == 1) continue;
                }
                if (match) {
                    match = nullptr;
                    break;
                }
                match = &marker;
            }
            if (!match) continue;
            match->collected = true;
            session_collected_pickups_.insert_or_assign(match->instance_id, match->position);
            if (host.log) {
                const auto record = "MPR_PICKUP_COLLECTED|item=" + std::to_string(match->item) +
                    "|capacity_gain=" + std::to_string(pending);
                host.log(host.userdata, EDEN_DSMOD_LOG_INFO, record.c_str());
            }
            pending = 0;
        }
    }

    void ProbeRoomPickups(const EdenDsmodHostApi& host) {
        if (!player_valid_ || !selected_game_logic_ ||
            active_area_index_ >= cmap_.meshes.size())
            return;
        const auto& area = cmap_.meshes[active_area_index_];
        const auto& room = area.name;
        const bool shrine = room == "Chozo Ruins / 1a_morphball_shrine";
        const bool nursery = room == "Chozo Ruins / 2_mainhall";
        const auto upgrades = room_upgrades_.find(area.id);
        const auto now = std::chrono::steady_clock::now();
        if (pickup_probe_room_ != active_area_index_) {
            pickup_probe_room_ = active_area_index_;
            pickup_probe_attempts_ = 0;
            upgrade_positions_.clear();
            pickup_capacity_.fill(kUnknownPickupCapacity);
            pickup_capacity_gain_.fill(0);
            pickup_state_manager_ = 0;
            // Let the room handoff settle before reading the component table.
            next_pickup_probe_ = now + std::chrono::seconds(1);
        }
        const bool room_settled = pending_area_samples_ == 0 && now >= next_room_image_;
        u64 gs = 0, state = 0;
        GuestRead(host, host.main_base + kGameStateGlobal, &gs, sizeof(gs));
        if (gs && gs != pickup_session_state_) {
            session_collected_pickups_.clear();
            mailbox_collected_pickups_.clear();
            pickup_mailbox_read_ = false;
            pickup_mailbox_attempts_ = 0;
            next_pickup_mailbox_read_ = {};
            pickup_session_state_ = gs;
        }
        if (room_settled && !pickup_mailbox_read_ && gs && pickup_mailbox_attempts_ < 5 &&
            now >= (pickup_mailbox_attempts_ ? next_pickup_mailbox_read_ : next_pickup_probe_)) {
            ++pickup_mailbox_attempts_;
            next_pickup_mailbox_read_ = now + std::chrono::seconds(2);
            pickup_mailbox_read_ = ReadPickupMailboxes(host, gs);
        }
        if (!shrine && upgrades == room_upgrades_.end()) return;
        u32 morph_capacity = 0;
        UpdatePickupCollection(host, gs);
        if (gs)
            GuestRead(host, gs + 0x20, &state, sizeof(state));
        if (state) {
            for (auto& marker : upgrade_positions_) {
                if (marker.collected || !IsMajorPickup(marker.item)) continue;
                u32 owned = 0;
                // CPlayerStateMP1::HasPowerUp tests the signed capacity at +0x30.
                if (GuestRead(host, state + 0x30 + marker.item * 8, &owned, sizeof(owned)) &&
                    owned == 1)
                    marker.collected = true;
            }
            // The collected Charge Beam actor may be unloaded on save reload.
            // Preserve its exact-build position measured before collection on Thor.
            if (room == "Chozo Ruins / 11_wateryhall" && pickup_probe_attempts_ &&
                std::none_of(upgrade_positions_.begin(), upgrade_positions_.end(),
                             [](const PickupMarker& marker) {
                                 return marker.item == kChargeBeamItem;
                             })) {
                u32 owned = 0;
                if (GuestRead(host, state + 0x30 + kChargeBeamItem * 8, &owned, sizeof(owned)) &&
                    owned == 1)
                    upgrade_positions_.push_back({{-290.412f, 26.650f, 315.519f},
                                                  true, 0, 0, kChargeBeamItem});
            }
        }
        // The unique Morph Ball is item 16 in the validated power-up table.
        // Capacity is the second word of each 8-byte entry.
        if (shrine && state &&
            GuestRead(host, state + 0x30 + 16 * 8, &morph_capacity, sizeof(morph_capacity)) &&
            morph_capacity <= 1) {
            pickup_map_collected_ = morph_capacity == 1;
            if (pickup_map_collected_ && pickup_map_room_ != active_area_index_) {
                // The actor is absent after save reload. Use its Thor-verified
                // world position from 0.6.85/0.6.86 on this exact game build.
                pickup_map_position_ = {270.367f, 7.497f, 310.257f};
                pickup_map_room_ = active_area_index_;
            }
            if (pickup_map_collected_ && upgrades == room_upgrades_.end()) return;
        }
        constexpr u32 max_attempts = 3;
        if (!room_settled || pickup_probe_attempts_ >= max_attempts || now < next_pickup_probe_)
            return;
        ++pickup_probe_attempts_;
        next_pickup_probe_ = now + std::chrono::seconds(2);

        // GetObjectById follows logic + 8 to the state manager, then adds
        // 0x30 and 0x3e0030 to reach the inline 16-byte component slots.
        u64 state_manager = 0;
        if (!GuestRead(host, selected_game_logic_ + 8, &state_manager, sizeof(state_manager)) ||
            !state_manager) {
            if (host.log) host.log(host.userdata, EDEN_DSMOD_LOG_INFO, "MPR_PICKUP_TABLE|stage=missing-state");
            return;
        }
        const u64 table = state_manager + 0x3e0060;
        constexpr std::size_t slot_stride = 16;
        constexpr std::size_t slot_count = 0xf000; // Stop before list metadata at +0xf0000.
        scan_buffer_.resize(slot_count * slot_stride);
        if (!GuestRead(host, table, scan_buffer_.data(), scan_buffer_.size())) {
            if (host.log) host.log(host.userdata, EDEN_DSMOD_LOG_INFO, "MPR_PICKUP_TABLE|stage=unreadable");
            return;
        }
        u64 vtable = 0;
        if (!GuestRead(host, host.main_base + 0x2125960, &vtable, sizeof(vtable)) ||
            !vtable) {
            if (host.log) host.log(host.userdata, EDEN_DSMOD_LOG_INFO, "MPR_PICKUP_TABLE|stage=missing-vtable");
            return;
        }
        vtable += 0x10;
        u32 matching_types = 0, matches = 0, occupied = 0;
        Vec3 candidate{};
        std::vector<PickupMarker> positions;
        std::unordered_set<Id, IdHash> seen_upgrades;
        for (std::size_t slot = 0; slot < slot_count; ++slot) {
            if (!shrine && positions.size() == upgrades->second.size()) break;
            const u64 component = dsmod_sdk::Le64(scan_buffer_.data() + slot * slot_stride);
            if (component < heap_begin_ || component >= heap_end_ || (component & 7)) continue;
            ++occupied;
            u64 actual_vtable = 0;
            u32 unique_id = 0;
            if (!GuestRead(host, component, &actual_vtable, sizeof(actual_vtable)) ||
                actual_vtable != vtable ||
                !GuestRead(host, component + 0x18, &unique_id, sizeof(unique_id)) ||
                (unique_id & 0xffff) != slot) continue;
            ++matching_types;
            u32 item = 0;
            u8 constructed = 0;
            u64 owner = 0, transform = 0;
            std::array<float, 12> matrix{};
            if (!GuestRead(host, component + 0x380, &constructed, sizeof(constructed)) ||
                constructed != 1 ||
                !GuestRead(host, component + 0x100 + 0x1e8, &item, sizeof(item)) ||
                !GuestRead(host, component + 0x20, &owner, sizeof(owner)) ||
                owner < heap_begin_ || owner >= heap_end_ ||
                !GuestRead(host, owner + 0x40, &transform, sizeof(transform)) ||
                !transform || !GuestRead(host, transform, matrix.data(), sizeof(matrix)))
                continue;
            if (!std::all_of(matrix.begin(), matrix.end(), [](float value) {
                    return std::isfinite(value) && std::abs(value) < 100000.f;
                })) continue;
            Id instance_id{};
            u64 instance = 0;
            const bool has_instance =
                GuestRead(host, component + 0x10, &instance, sizeof(instance)) && instance &&
                GuestRead(host, instance + 0x10, instance_id.data(), instance_id.size());
            const Vec3 position{matrix[3], matrix[7], matrix[11]};
            // CScriptPickupMP1::Touch checks bit 0 at actor +0x18.
            u8 actor_flags = 0;
            const bool have_flags = GuestRead(host, component + 0x100 + 0x18,
                                               &actor_flags, sizeof(actor_flags));
            if (upgrades != room_upgrades_.end() && has_instance) {
                const auto authored = upgrades->second.find(instance_id);
                if (authored != upgrades->second.end() && authored->second == item &&
                    seen_upgrades.insert(instance_id).second) {
                    const bool collected = session_collected_pickups_.contains(instance_id) ||
                        mailbox_collected_pickups_.contains(instance_id);
                    u32 capacity = 0;
                    // Touch passes actor +0x1f0 to the inventory capacity increment.
                    GuestRead(host, component + 0x100 + 0x1f0, &capacity, sizeof(capacity));
                    positions.push_back({position, collected, component, unique_id, item,
                                         capacity, have_flags && (actor_flags & 3) == 1,
                                         instance_id});
                }
            }
            char record[448]{};
            std::snprintf(record, sizeof record,
                "MPR_PICKUP_LIVE|room=%s|item=%u|instance=%s|component=0x%llx|actor_flags=%d|world=%.3f,%.3f,%.3f|player=%.3f,%.3f,%.3f",
                room.c_str(), item, has_instance ? HexId(instance_id).c_str() : "unreadable",
                static_cast<unsigned long long>(component),
                have_flags ? int(actor_flags) : -1,
                matrix[3], matrix[7], matrix[11],
                player_matrix_[3], player_matrix_[7], player_matrix_[11]);
            if (host.log && ((shrine && item == 16) || item == kEnergyTankItem ||
                             seen_upgrades.contains(instance_id)))
                host.log(host.userdata, EDEN_DSMOD_LOG_INFO, record);
            if (shrine && item == 16) {
                candidate = position;
                ++matches;
            }
        }
        const std::string summary = "MPR_PICKUP_TABLE|stage=complete|occupied=" +
            std::to_string(occupied) + "|pickup_components=" + std::to_string(matching_types) +
            "|morph_matches=" + std::to_string(matches);
        if (host.log) host.log(host.userdata, EDEN_DSMOD_LOG_INFO, summary.c_str());
        if (upgrades != room_upgrades_.end()) {
            for (const auto& [id, item] : upgrades->second) {
                const auto collected = session_collected_pickups_.find(id);
                if (!seen_upgrades.contains(id) && collected != session_collected_pickups_.end())
                    positions.push_back({collected->second, true, 0, 0, item, 0, false, id});
            }
        }
        if (nursery && positions.empty() && upgrades != room_upgrades_.end() &&
            upgrades->second.size() == 1) {
            const auto& [id, item] = *upgrades->second.begin();
            // Keep the measured position as a fallback when the actor is absent.
            positions.push_back({{201.807f, 16.906f, 417.197f},
                mailbox_collected_pickups_.contains(id), 0, 0, item, 0, false, id});
        }
        upgrade_positions_ = std::move(positions);
        pickup_state_manager_ = state_manager;
        UpdatePickupCollection(host, gs);
        if (shrine && matches == 1 && !pickup_map_collected_) {
            pickup_map_position_ = candidate;
            pickup_map_room_ = active_area_index_;
        }
        if ((!shrine || matches == 1 || pickup_map_collected_) &&
            (upgrades == room_upgrades_.end() || upgrade_positions_.size() == upgrades->second.size()))
            pickup_probe_attempts_ = 3;
    }

    void UpdateSwapInputs(const EdenDsmodHostApi& host, u64 game_state, u64 player_state) {
        selectors_screen_blocked_ = true;
        if (!game_io_window_) {
            swap_refresh_pending_ = true;
            swap_pause_seen_ = false;
            return;
        }
        // primerecomp game.c: CGameIOWinMP1 owns the GUI at +0x48.
        // The GUI stores the previous and destination screens at +0x2e0 and +0x2e4.
        u64 gui = 0;
        std::array<u32, 2> screens{};
        if (!game_state || !player_state ||
            !GuestRead(host, game_io_window_ + 0x48, &gui, sizeof(gui)) ||
            !gui || !GuestRead(host, gui + 0x2e0, screens.data(), sizeof(screens)))
            return;

        constexpr u32 in_game = 1, pause_game = 3, pause_log_book = 4;
        const auto [current, destination] = screens;
        // Either side of a GUI transition can still consume controller input.
        selectors_screen_blocked_ = current != in_game || destination != in_game;
        if (current == pause_game || current == pause_log_book ||
            destination == pause_game || destination == pause_log_book)
            swap_pause_seen_ = true;
        if (destination == 0 || swap_pause_seen_ ||
            game_state != swap_game_state_ || player_state != swap_player_state_)
            swap_refresh_pending_ = true;
        // TryCompleteStateTransition copies the destination into the current
        // state. Wait until both report gameplay so option changes are applied.
        if (!swap_refresh_pending_ || current != in_game || destination != in_game)
            return;

        // primerecomp playlog.c: CGameOptionsMP1 is embedded at +0x40.
        // GetIsSwitchVisorBeamControls selects one bit per control scheme.
        const u64 options = game_state + 0x40;
        u32 scheme = 0, word = 0;
        u64 bits = 0;
        if (!GuestRead(host, options + 0x11c, &scheme, sizeof(scheme)) || scheme >= 64 ||
            !GuestRead(host, options + 0x130, &bits, sizeof(bits)) || !bits || (bits & 3) ||
            !GuestRead(host, bits + sizeof(word) * (scheme / 32), &word, sizeof(word)))
            return;
        swap_inputs_ = ((word >> (scheme % 32)) & 1u) != 0;
        swap_game_state_ = game_state;
        swap_player_state_ = player_state;
        swap_refresh_pending_ = false;
        if (host.log) {
            char message[96]{};
            std::snprintf(message, sizeof(message), "MPR_SWAP_INPUTS|refresh=%s|scheme=%u|swapped=%u",
                          swap_pause_seen_ ? "pause-dismissed" : "load", scheme,
                          static_cast<unsigned>(swap_inputs_));
            host.log(host.userdata, EDEN_DSMOD_LOG_INFO, message);
        }
        swap_pause_seen_ = false;
    }

    void ScanHeap(const EdenDsmodHostApi& host, u64 game_state, u64 player_state) {
        if (!host.get_heap_begin || !host.get_heap_end)
            return;
        const u64 begin = host.get_heap_begin(host.userdata);
        const u64 end = host.get_heap_end(host.userdata);
        if (!begin || end <= begin)
            return;
        std::lock_guard lock(mutex_);
        if (begin != heap_begin_ || end != heap_end_)
            ResetScan(host, begin, end);

        const auto reset_session = [&](const char* reason) {
            if (host.log) {
                const std::string message = std::string("MPR_GAMEPLAY_SESSION_RESET|reason=") + reason;
                host.log(host.userdata, EDEN_DSMOD_LOG_INFO, message.c_str());
            }
            ResetScan(host, begin, end);
        };
        // The concrete IOWin can remain listed after Exit Game. The saved player
        // state outlives ordinary room and elevator loads, so use its identity
        // to discard the previous file before selecting a room for the next one.
        if (session_player_state_ && player_state &&
            (session_game_state_ != game_state || session_player_state_ != player_state))
            reset_session("save-state-changed");

        // Resolve the active simulation through the game's fixed architecture
        // singleton before doing any allocation search. This chain appears only once
        // gameplay IOWins exist, so it also serves as the requested player-control/
        // loaded-game gate and cannot select title-screen telemetry snapshots.
        DiscoverPlayerFromArchitecture(host);
        UpdateSwapInputs(host, game_state, player_state);
        const bool direct_had_player = player_valid_;
        if ((game_io_window_ || game_preload_io_present_) && player_state)
            RefreshPlayer(host);
        else
            player_valid_ = false;
        if (player_valid_) {
            session_game_state_ = game_state;
            session_player_state_ = player_state;
            route_missing_since_ = {};
            ProbeMapRuntime(host);
            ProbeRoomPickups(host);
        }
        if (!player_valid_ && session_player_state_) {
            // Also handle a reload that reuses both save-state addresses. Allow
            // transient player loss during world handoffs before clearing the session.
            const auto now = std::chrono::steady_clock::now();
            if (route_missing_since_ == std::chrono::steady_clock::time_point{})
                route_missing_since_ = now;
            if (now - route_missing_since_ >= std::chrono::seconds(15)) {
                reset_session("live-player-absent");
                return;
            }
        }
        if ((!game_io_window_ && !game_preload_io_present_) || !player_state)
            return;

        // Do not spend the bounded fast passes while the title screen or save loader
        // still has no valid player state. Hardware measured a roughly one-minute load,
        // while all six former passes completed in about eleven seconds. Begin at the
        // priority band on the first telemetry-valid gameplay sample instead.
        if (!gameplay_seen_) {
            if (!GameplayReady(host))
                return;
            gameplay_seen_ = true;
            StartPriorityScan();
            priority_retry_until_ = std::chrono::steady_clock::now() + std::chrono::seconds(8);
            player_scan_passes_ = 0;
            if (host.log)
                host.log(host.userdata, EDEN_DSMOD_LOG_INFO,
                         "MPR_GAMEPLAY_READY|player-discovery=priority-band");
        }

        const bool had_player = direct_had_player;
        const u64 lost_route = selected_game_logic_;
        if (had_player && !player_valid_ && lost_route && recovery_scan_source_ != lost_route) {
            // Elevator loads destroyed the proven Tallon allocation and placed the
            // Chozo route about 176 MiB below it. Search a bounded neighborhood around
            // the last hardware-proven allocation before resuming a multi-GiB pass.
            constexpr u64 recovery_radius = 0x10000000;
            scan_at_ = std::max(heap_begin_, lost_route > recovery_radius
                ? lost_route - recovery_radius : heap_begin_);
            scan_range_end_ = std::min(heap_end_, lost_route + recovery_radius);
            scan_wrap_end_ = 0;
            priority_scan_ = scan_at_ < scan_range_end_;
            scan_complete_ = false;
            recovery_scan_source_ = lost_route;
            if (host.log) {
                char record[224]{};
                std::snprintf(record, sizeof record,
                              "MPR_PLAYER_RECOVERY_SCAN|source=0x%llx|begin=0x%llx|end=0x%llx",
                              static_cast<unsigned long long>(lost_route),
                              static_cast<unsigned long long>(scan_at_),
                              static_cast<unsigned long long>(scan_range_end_));
                host.log(host.userdata, EDEN_DSMOD_LOG_INFO, record);
            }
        }
        // A valid matrix is insufficient proof that this is the active game-logic
        // instance: hardware has repeatedly exposed coherent, inactive snapshots.
        // Keep discovery running until the selected transform has demonstrated motion.
        // Once it has, stop streaming guest memory behind the live renderer.
        const auto selected = player_routes_.find(game_logic_);
        if (player_valid_ && selected != player_routes_.end() &&
            selected->second.navigation_changes > 0)
            return;
        if (player_valid_ && selected != player_routes_.end() &&
            selected->second.navigation_changes == 0 && !recovery_scan_source_ &&
            provisional_scan_source_ != selected_game_logic_) {
            // The repeatedly observed inactive Landing Site snapshot is typically
            // close in memory to the live game-logic allocation. Search a bounded
            // ±128 MiB neighborhood immediately instead of waiting for a complete
            // 1.75 GiB priority pass to finish before retrying.
            constexpr u64 provisional_radius = 0x08000000;
            const u64 source = selected_game_logic_;
            scan_at_ = std::max(heap_begin_, source > provisional_radius
                ? source - provisional_radius : heap_begin_);
            scan_range_end_ = std::min(heap_end_, source + provisional_radius);
            scan_wrap_end_ = 0;
            priority_scan_ = scan_at_ < scan_range_end_;
            scan_complete_ = false;
            provisional_scan_source_ = source;
            if (host.log) {
                char record[224]{};
                std::snprintf(record, sizeof record,
                              "MPR_PLAYER_PROVISIONAL_SCAN|source=0x%llx|begin=0x%llx|end=0x%llx",
                              static_cast<unsigned long long>(source),
                              static_cast<unsigned long long>(scan_at_),
                              static_cast<unsigned long long>(scan_range_end_));
                host.log(host.userdata, EDEN_DSMOD_LOG_INFO, record);
            }
        }

        if (scan_complete_) {
            // The first pass can outrun gameplay initialization and cross the future
            // player allocation before it exists. A dead transient and an inactive snapshot
            // must not count as sufficient candidates: only observed transform motion proves
            // discovery succeeded. Repeat a bounded number of passes until that proof exists.
            bool has_moving_route = false;
            u32 live_routes = 0;
            for (const auto& [address, route] : player_routes_) {
                if (route.failures == 0) {
                    ++live_routes;
                    has_moving_route |= route.navigation_changes > 0;
                }
            }
            // The live allocation may appear after an earlier pass crossed it.
            if (!has_moving_route && full_scan_retries_ < kFullScanRetries) {
                ++full_scan_retries_;
                scan_at_ = heap_begin_;
                scan_range_end_ = heap_end_;
                priority_scan_ = false;
                scan_complete_ = false;
                if (host.log) {
                    char record[128]{};
                    std::snprintf(record, sizeof record,
                                  "MPR_PLAYER_RESCAN|pass=%u|live=%u|known=%u|moving=0",
                                  full_scan_retries_ + 1, live_routes,
                                  static_cast<unsigned>(player_routes_.size()));
                    host.log(host.userdata, EDEN_DSMOD_LOG_INFO, record);
                }
            } else {
                return;
            }
        }
        // A coherent zero-motion snapshot is enough to render a provisional map but
        // not enough to stop discovery. Reduce memory-search work per frame in that
        // state so finding the temporal proof does not starve emulation rendering.
        std::size_t budget = player_valid_ ? kScanChunk / 2 : kScanChunk;
        while (budget && scan_at_ < scan_range_end_) {
            const u64 left = scan_range_end_ - scan_at_;
            std::size_t chunk = static_cast<std::size_t>(std::min<u64>(left, budget));
            scan_buffer_.resize(chunk);
            if (!GuestRead(host, scan_at_, scan_buffer_.data(), scan_buffer_.size())) {
                chunk = static_cast<std::size_t>(std::min<u64>(left, kPage));
                scan_buffer_.resize(chunk);
                if (!GuestRead(host, scan_at_, scan_buffer_.data(), scan_buffer_.size())) {
                    const u64 next = std::min(
                        scan_range_end_, (scan_at_ + kPage + kPage - 1) & ~(u64(kPage) - 1));
                    const u64 advanced = next - scan_at_;
                    scan_at_ = next;
                    budget = advanced >= budget ? 0 : budget - static_cast<std::size_t>(advanced);
                    continue;
                }
            }
            for (std::size_t off = 0; off + 16 <= scan_buffer_.size(); off += 8) {
                // CStateManagerGameLogicMP1::GameMainLoop at main+0xC5C518 loads the live
                // CPlayerMP1 pointer from game-logic +0x18 before calling the independently
                // identified player routine. +0x30 is its camera-manager pointer. Require both
                // to be heap objects and validate Samus's complete transform/state layout.
                if (off + 0x38 <= scan_buffer_.size()) {
                    const u64 vtable = dsmod_sdk::Le64(scan_buffer_.data() + off);
                    const u64 player = dsmod_sdk::Le64(scan_buffer_.data() + off + 0x18);
                    const u64 camera = dsmod_sdk::Le64(scan_buffer_.data() + off + 0x30);
                    // Three independent hardware sessions resolved the genuine embedded
                    // CPlayerMP1 at game-logic +0xd8. A transient lookalike passed the broad
                    // matrix/state checks once but used an unrelated allocation and vanished
                    // on the next sample. Require the repeated object-layout invariant before
                    // accepting the route; the pointer at +0x18 must name that embedded player.
                    if (player == scan_at_ + off + 0xd8 && host.main_base &&
                        camera == host.main_base + kStateManagerContainer)
                        NoteGameLogic(host, scan_at_ + off, player);
                    // Once any structurally validated MP1 game-logic object establishes
                    // the class vtable, find every other instance by that exact executable
                    // identity. The active instance is allowed to point at a separately
                    // allocated CPlayerMP1; live transform motion selects it from snapshots.
                    if (game_logic_vtable_ && vtable == game_logic_vtable_ &&
                        !(player & 7) && player >= heap_begin_ && player < heap_end_ &&
                        host.main_base && camera == host.main_base + kStateManagerContainer)
                        NoteGameLogic(host, scan_at_ + off, player);
                }
            }
            scan_at_ += chunk;
            budget -= chunk;
        }
        if (scan_at_ >= scan_range_end_ && priority_scan_) {
            // A repeated save load can allocate the live route outside the usual
            // band. Give that nearby space a turn after two passes through the band.
            if (!player_valid_ && !recovery_scan_source_ && !provisional_scan_source_ &&
                player_scan_passes_ < kPriorityScanRetries &&
                std::chrono::steady_clock::now() < priority_retry_until_) {
                ++player_scan_passes_;
                StartPriorityScan();
                if (host.log) {
                    char record[128]{};
                    std::snprintf(record, sizeof record,
                                  "MPR_PLAYER_PRIORITY_RETRY|pass=%u",
                                  player_scan_passes_ + 1);
                    host.log(host.userdata, EDEN_DSMOD_LOG_INFO, record);
                }
            } else {
                priority_scan_ = false;
                // Start immediately above the band, then wrap to the remaining
                // lower addresses. Recovery scans still fall back to a full sweep.
                const bool normal_priority = !recovery_scan_source_ && !provisional_scan_source_;
                scan_at_ = normal_priority && scan_range_end_ < heap_end_
                    ? scan_range_end_ : heap_begin_;
                scan_wrap_end_ = scan_at_ != heap_begin_ ? scan_at_ : 0;
                scan_range_end_ = heap_end_;
                if (host.log)
                    host.log(host.userdata, EDEN_DSMOD_LOG_INFO,
                             "MPR_PLAYER_PRIORITY_SCAN_COMPLETE|continuing=full-heap-fallback");
            }
        } else if (scan_at_ >= scan_range_end_) {
            if (scan_wrap_end_) {
                scan_at_ = heap_begin_;
                scan_range_end_ = scan_wrap_end_;
                scan_wrap_end_ = 0;
            } else {
                scan_complete_ = true;
            }
        }
    }

    void PublishInventory(const EdenDsmodHostApi& host, u64 player_state) {
        constexpr std::size_t item_offset = 0x2c - 0x08;
        std::array<u8, item_offset + 41 * 8> data{};
        const bool ready = player_state &&
            GuestRead(host, player_state + 0x08, data.data(), data.size());
        const auto items = kInventoryCategories[inventory_category_];
        char missile_count[8]{};
        if (ready) {
            const u8* missiles = data.data() + item_offset + 4 * 8;
            const u32 amount = dsmod_sdk::Le32(missiles);
            const u32 capacity = dsmod_sdk::Le32(missiles + 4);
            if (capacity > 0 && capacity <= 250 && amount <= capacity) {
                const int digits = capacity >= 100 ? 3 : capacity >= 10 ? 2 : 1;
                std::snprintf(missile_count, sizeof missile_count, "%0*u/%u", digits, amount, capacity);
            }
        }
        host.publish_text(host.userdata, "ammo.missile_count", missile_count);
        host.publish_i64(host.userdata, "inv.category", inventory_category_ + 1);
        host.publish_i64(host.userdata, "inv.selection", inventory_selection_);
        host.publish_i64(host.userdata, "inv.revision", inventory_revision_);
        host.publish_i64(host.userdata, "inv.count", ready ? items.size() : 0);
        host.publish_text(host.userdata, "inv.status", "Waiting for live inventory.");
        std::string detail;
        if (ready) {
            const u32 beam = dsmod_sdk::Le32(data.data());
            const u32 visor = dsmod_sdk::Le32(data.data() + 0x18 - 0x08);
            const u32 suit = dsmod_sdk::Le32(data.data() + 0x24 - 0x08);
            constexpr std::array<u32, 4> visor_ids{17, 13, 5, 9};
            constexpr std::array<u32, 4> suit_ids{20, 21, 22, 23};
            for (std::size_t row = 0; row < items.size(); ++row) {
                const auto& item = items[row];
                const u8* record = data.data() + item_offset + item.id * 8;
                const u32 amount = dsmod_sdk::Le32(record);
                const u32 capacity = dsmod_sdk::Le32(record + 4);
                const bool owned = item.id == 0 || item.id == 17 || item.id == 20 ||
                    (capacity > 0 && capacity <= 250);
                const auto suffix = std::to_string(row);
                host.publish_text(host.userdata, ("inv.row" + suffix).c_str(), owned ? item.name : "");
                host.publish_i64(host.userdata, ("inv.locked" + suffix).c_str(), !owned);
                if (!owned)
                    host.publish_text(host.userdata, ("inv.unknown" + suffix).c_str(),
                        row == inventory_selection_ ? "module:mpr:log/unknown-selected" :
                                                      "module:mpr:log/unknown");
                if (row != inventory_selection_ || !owned) continue;
                detail = std::string(item.name) + "\n\n";
                const bool equipped = (item.id < 4 && item.id == beam) ||
                    (visor < visor_ids.size() && item.id == visor_ids[visor]) ||
                    (suit < suit_ids.size() && item.id == suit_ids[suit]);
                detail += equipped ? "Equipped" : "Acquired";
                if ((item.id == 4 || item.id == 7) && amount <= capacity)
                    detail += "\n\nAmmo: " + std::to_string(amount) + " / " + std::to_string(capacity);
                if (item.id == 24)
                    detail += "\n\nTanks: " + std::to_string(capacity) + " / 14";
                if (item.id < inventory_descriptions_.size() && !inventory_descriptions_[item.id].empty())
                    detail += "\n\n" + inventory_descriptions_[item.id];
            }
        }
        PublishReaderLines(host, "inv", "inv.lines", detail, inventory_reader_);
    }

    struct ReaderCache {
        struct Line {
            std::string text;
            std::string text_key;
            std::string punctuation_key;
            std::string punctuation_flag;
            std::string punctuation_source;
        };
        std::string article;
        std::vector<Line> lines;
    };

    static void PublishReaderLines(const EdenDsmodHostApi& host, std::string_view panel,
                                   const char* count_key, std::string_view article,
                                   ReaderCache& cache) {
        if (cache.article != article) {
            ReaderCache updated;
            updated.article = article;
            auto lines = article.empty() ? std::vector<std::string>{} : WrapLogArticle(updated.article);
            const auto prefix = std::string(panel);
            for (std::size_t i = 0; i < lines.size(); ++i) {
                const auto suffix = std::to_string(i);
                std::string encoded;
                bool any = false;
                for (unsigned char ch : lines[i]) {
                    if ((ch & 0xc0) == 0x80) continue;
                    const auto index = kReaderPunctuation.find(static_cast<char>(ch));
                    any |= index != std::string_view::npos;
                    encoded += index == std::string_view::npos ? '-' : static_cast<char>('a' + index);
                }
                updated.lines.push_back({
                    std::move(lines[i]), prefix + ".line" + suffix, prefix + ".punct" + suffix,
                    prefix + ".punct_on" + suffix,
                    any ? std::string(kReaderPunctuationSource) + encoded : std::string{},
                });
            }
            cache = std::move(updated);
        }
        host.publish_i64(host.userdata, count_key, cache.lines.size());
        for (const auto& line : cache.lines) {
            host.publish_text(host.userdata, line.text_key.c_str(), line.text.c_str());
            host.publish_i64(host.userdata, line.punctuation_flag.c_str(), !line.punctuation_source.empty());
            if (!line.punctuation_source.empty())
                host.publish_text(host.userdata, line.punctuation_key.c_str(), line.punctuation_source.c_str());
        }
    }

    std::size_t ReadTargetLog(const EdenDsmodHostApi& host, u32& target,
                              const char*& stage) {
        // SetOrbitState and SetOrbitTargetId. State 1 is object lock-on.
        std::array<u8, 16> orbit{};
        if (!player_valid_ || !player_ || !selected_game_logic_ ||
            !GuestRead(host, player_ + 0x4e0, orbit.data(), orbit.size()) ||
            dsmod_sdk::Le32(orbit.data()) != 1)
            return kMissingLogEntry;
        target = dsmod_sdk::Le32(orbit.data() + 12);
        stage = "slot";
        u64 manager = 0;
        if (!GuestRead(host, selected_game_logic_ + 8, &manager, sizeof(manager)) || !manager)
            return kMissingLogEntry;
        constexpr u32 slot_count = 0xf000;
        constexpr u64 slot_stride = 16;
        const u64 table = manager + 0x3e0060;
        const auto component_for = [&](u32 id) -> u64 {
            const u32 slot = id & 0xffff;
            if (slot >= slot_count) return 0;
            u64 component = 0;
            std::array<u8, 17> identity{};
            if (!GuestRead(host, table + u64(slot) * slot_stride,
                           &component, sizeof(component)) || !component ||
                !GuestRead(host, component + 0x18, identity.data(), identity.size()) ||
                dsmod_sdk::Le32(identity.data()) != id || (identity[16] & 6u) != 2)
                return 0;
            return component;
        };
        const auto actor_from_component = [&](u64 component) -> u64 {
            u64 actor = 0;
            if (!component) return 0;
            if (GuestRead(host, component + 0x40, &actor, sizeof(actor)) && actor) {
                u64 actor_component = 0;
                u8 flags = 0;
                if (GuestRead(host, actor + 8, &actor_component, sizeof(actor_component)) &&
                    actor_component == component &&
                    GuestRead(host, actor + 0x18, &flags, sizeof(flags)) && !(flags & 2u))
                    return actor;
            }
            return 0;
        };
        const auto scan_from_actor = [&](u64 actor) -> std::size_t {
            u64 token = 0, scan = 0;
            if (!actor ||
                !GuestRead(host, actor + 0xa0, &token, sizeof(token)) || !token)
                return kMissingLogEntry;
            stage = "scan";
            // GetScannableObjectInfo uses the cached scan, or the loaded object
            // returned through CToken. Both paths are read-only here.
            GuestRead(host, token + 0x10, &scan, sizeof(scan));
            if (!scan) {
                u64 reference = 0, wrapper = 0, object = 0;
                u8 locked = 0;
                if (!GuestRead(host, token + 8, &locked, sizeof(locked)) || !locked ||
                    !GuestRead(host, token, &reference, sizeof(reference)) || !reference ||
                    !GuestRead(host, reference + 0x38, &wrapper, sizeof(wrapper)) || !wrapper ||
                    !GuestRead(host, wrapper, &object, sizeof(object)) || !object ||
                    !GuestRead(host, object + 8, &scan, sizeof(scan)) || !scan)
                    return kMissingLogEntry;
            }
            Id scan_id{};
            if (!GuestRead(host, scan, scan_id.data(), scan_id.size())) return kMissingLogEntry;
            const auto found = log_index_by_id_.find(scan_id);
            if (found == log_index_by_id_.end()) return kMissingLogEntry;
            stage = "uncollected-or-noncreature";
            if (log_entries_[found->second].category != 3 || !LogEntryCollected(found->second))
                return kMissingLogEntry;
            stage = "matched";
            return found->second;
        };
        // A lock can reference the root entity or one of its components.
        // Resolve the root's IMP1EntityBaseGOC via its parallel type and ID arrays.
        const auto actor_from_root = [&](u64 component) -> u64 {
            u64 root = 0, root_self = 0, types = 0, ids = 0;
            u32 root_id = 0, count = 0;
            if (!component ||
                !GuestRead(host, component + 0x20, &root, sizeof(root)) || !root ||
                !GuestRead(host, root + 0x20, &root_self, sizeof(root_self)) || root_self != root ||
                !GuestRead(host, root + 0x18, &root_id, sizeof(root_id)) || component_for(root_id) != root ||
                !GuestRead(host, root + 0xd8, &count, sizeof(count)) || count > 256 ||
                !GuestRead(host, root + 0xe0, &types, sizeof(types)) || !types ||
                !GuestRead(host, root + 0xb8, &ids, sizeof(ids)) || !ids)
                return 0;
            for (u32 i = 0; i < count; ++i) {
                u32 type = 0, child_id = 0;
                if (!GuestRead(host, types + u64(i) * 4, &type, sizeof(type))) break;
                if (type != 0x9461a096u ||
                    !GuestRead(host, ids + u64(i) * 4, &child_id, sizeof(child_id))) continue;
                const u64 child = component_for(child_id);
                if (child && child != component) {
                    if (const auto actor = actor_from_component(child)) return actor;
                }
            }
            return 0;
        };
        const u64 component = component_for(target);
        if (!component) return kMissingLogEntry;
        stage = "actor";
        const u64 direct_actor = actor_from_component(component);
        auto entry = scan_from_actor(direct_actor);
        if (entry != kMissingLogEntry) return entry;
        const u64 root_actor = actor_from_root(component);
        entry = scan_from_actor(root_actor);
        if (entry != kMissingLogEntry) {
            stage = "matched-root";
            return entry;
        }

        // CCollisionActorMP1 forwards messages to its owning entity ID at +0x3b8.
        // Verify its GetOrbitPosition vtable slot before treating the field as an ID.
        const auto collision_owner = [&](u64 actor, u32& owner_id) {
            u64 vtable = 0, orbit_position = 0;
            return actor && GuestRead(host, actor, &vtable, sizeof(vtable)) && vtable &&
                GuestRead(host, vtable + 0xa8, &orbit_position, sizeof(orbit_position)) &&
                orbit_position == host.main_base + 0xd0363c &&
                GuestRead(host, actor + 0x3b8, &owner_id, sizeof(owner_id));
        };
        for (u64 actor : {direct_actor, root_actor}) {
            u32 owner_id = 0;
            if (!collision_owner(actor, owner_id) || owner_id == target) continue;
            stage = "collision-owner";
            const auto owner = component_for(owner_id);
            auto owner_actor = actor_from_component(owner);
            if (!owner_actor) owner_actor = actor_from_root(owner);
            if (!owner_actor) continue;
            entry = scan_from_actor(owner_actor);
            if (entry != kMissingLogEntry) {
                stage = "matched-owner";
                return entry;
            }

            // MoveScannableObjectInfoToActor can leave the owner without a token.
            // Index its live collision GOCs by owner ID, independently of the visor.
            const auto now = std::chrono::steady_clock::now();
            if (manager != target_collision_manager_ || owner_id != target_collision_owner_) {
                target_collision_manager_ = manager;
                target_collision_owner_ = owner_id;
                next_target_collision_probe_ = {};
                target_collision_ids_.clear();
                target_collision_scan_slot_ = 0;
                target_collision_pending_ids_.clear();
            }
            if (now >= next_target_collision_probe_) {
                u64 goc_vtable = 0;
                constexpr u32 slots_per_sample = 4096;
                const u32 first = target_collision_scan_slot_;
                const u32 end = std::min(first + slots_per_sample, static_cast<u32>(slot_count));
                scan_buffer_.resize((end - first) * slot_stride);
                if (GuestRead(host, host.main_base + 0x21233c8, &goc_vtable, sizeof(goc_vtable)) &&
                    goc_vtable && GuestRead(host, table + first * slot_stride,
                                           scan_buffer_.data(), scan_buffer_.size())) {
                    goc_vtable += 0x10;
                    for (u32 slot = first; slot < end; ++slot) {
                        const u64 candidate =
                            dsmod_sdk::Le64(scan_buffer_.data() + (slot - first) * slot_stride);
                        if (candidate < heap_begin_ || candidate >= heap_end_ || (candidate & 7))
                            continue;
                        u64 vtable = 0;
                        u32 id = 0, candidate_owner = 0;
                        if (GuestRead(host, candidate, &vtable, sizeof(vtable)) && vtable == goc_vtable &&
                            GuestRead(host, candidate + 0x18, &id, sizeof(id)) &&
                            (id & 0xffff) == slot && component_for(id) == candidate &&
                            collision_owner(actor_from_component(candidate), candidate_owner) &&
                            candidate_owner == owner_id)
                            target_collision_pending_ids_.push_back(id);
                    }
                    target_collision_scan_slot_ = end;
                    if (end == slot_count) {
                        target_collision_ids_.swap(target_collision_pending_ids_);
                        target_collision_pending_ids_.clear();
                        target_collision_scan_slot_ = 0;
                        next_target_collision_probe_ = now + std::chrono::seconds(2);
                    }
                } else {
                    next_target_collision_probe_ = now + std::chrono::seconds(2);
                }
            }
            for (u32 id : target_collision_ids_) {
                if (id == target) continue;
                const auto sibling = actor_from_component(component_for(id));
                u32 sibling_owner = 0;
                if (!collision_owner(sibling, sibling_owner) || sibling_owner != owner_id) continue;
                const auto sibling_entry = scan_from_actor(sibling);
                if (sibling_entry == kMissingLogEntry) continue;
                if (entry != kMissingLogEntry && entry != sibling_entry) {
                    stage = "ambiguous-collision-scan";
                    return kMissingLogEntry;
                }
                entry = sibling_entry;
            }
            stage = entry == kMissingLogEntry ? "collision-owner-no-scan" : "matched-owner-collider";
            return entry;
        }
        return kMissingLogEntry;
    }

    void UpdateTargetLog(const EdenDsmodHostApi& host) {
        u32 target = 0;
        const char* stage = "unlocked";
        const auto entry = ReadTargetLog(host, target, stage);
        if (host.log && (target != target_log_id_ || target_log_stage_ != stage)) {
            auto message = "MPR_TARGET_LOG|id=" + std::to_string(target) + "|stage=" + stage;
            if (entry < log_entries_.size()) message += "|entry=" + log_entries_[entry].title;
            host.log(host.userdata, EDEN_DSMOD_LOG_INFO, message.c_str());
        }
        target_log_id_ = target;
        target_log_stage_ = stage;
        const auto now = std::chrono::steady_clock::now();
        if (entry != target_log_pending_) {
            target_log_pending_ = entry;
            target_log_since_ = now;
        }
        const auto visible = now - target_log_since_ >= std::chrono::milliseconds(250)
            ? entry : kMissingLogEntry;
        if (visible != target_log_visible_) {
            target_log_visible_ = visible;
            ++target_log_revision_;
            if (host.log && visible < log_entries_.size()) {
                const auto message = "MPR_TARGET_CARD|id=" + std::to_string(target) +
                    "|entry=" + log_entries_[visible].title;
                host.log(host.userdata, EDEN_DSMOD_LOG_INFO, message.c_str());
            }
        }
    }

    void Publish(const EdenDsmodHostApi& host, u64 player_state) {
        if (!host.publish_i64 || !host.publish_text)
            return;
        const int state = catalog_state_.load(std::memory_order_acquire);
        host.publish_i64(host.userdata, "map.catalog_state", state);
        std::lock_guard lock(mutex_);
        const auto route = player_routes_.find(game_logic_);
        const bool morphed = player_state && player_valid_ && route != player_routes_.end() &&
                             route->second.morph_state != 0;
        host.publish_i64(host.userdata, "player.morphed", morphed);
        host.publish_i64(host.userdata, "controls.screen_blocked", selectors_screen_blocked_);
        host.publish_i64(host.userdata, "controls.swap_beam_visor", swap_inputs_);
        PublishInventory(host, player_state);
        const bool target_visible = target_log_visible_ < log_entries_.size();
        host.publish_i64(host.userdata, "target.visible", target_visible);
        host.publish_i64(host.userdata, "target.revision", target_log_revision_);
        std::string_view target_article;
        if (target_visible) {
            const auto& entry = log_entries_[target_log_visible_];
            host.publish_text(host.userdata, "target.title", entry.title.c_str());
            target_article = entry.body.empty() ? std::string_view("No article text available.") : entry.body;
        }
        PublishReaderLines(host, "target", "target.lines", target_article, target_reader_);
        host.publish_i64(host.userdata, "map.paks_seen", paks_seen_);
        host.publish_i64(host.userdata, "log.ready", !log_entries_.empty());
        host.publish_i64(host.userdata, "log.category", log_category_);
        host.publish_i64(host.userdata, "log.count",
                         static_cast<s64>(log_category_indices_.size()));
        host.publish_i64(host.userdata, "log.article_revision", log_article_revision_);
        const char* log_status = log_entries_.empty() ? "Log Book resources unavailable."
            : !log_native_count_ ? "Waiting for the game's Log Book catalog."
            : last_log_scan_count_ < 0 ? "Waiting for live scan progress."
            : "No entries available in this category.";
        host.publish_text(host.userdata, "log.status", log_status);
        std::string_view log_article;
        if (log_selection_ < log_category_indices_.size()) {
            const auto index = log_category_indices_[log_selection_];
            if (LogEntryCollected(index)) {
                const auto& entry = log_entries_[index];
                log_article = entry.body.empty() ? std::string_view("No article text is available.") : entry.body;
            }
        }
        PublishReaderLines(host, "log", "log.article_lines", log_article, log_reader_);
        host.publish_i64(host.userdata, "log.selection", static_cast<s64>(log_selection_));
        for (std::size_t row = 0; row < log_category_indices_.size(); ++row) {
            char key[24]{};
            std::snprintf(key, sizeof key, "log.row%u", static_cast<unsigned>(row));
            const auto index = log_category_indices_[row];
            const bool collected = LogEntryCollected(index);
            host.publish_text(host.userdata, key,
                              collected ? log_entries_[index].title.c_str() : "");
            std::snprintf(key, sizeof key, "log.locked%u", static_cast<unsigned>(row));
            host.publish_i64(host.userdata, key, !collected);
            if (!collected) {
                std::snprintf(key, sizeof key, "log.unknown%u", static_cast<unsigned>(row));
                host.publish_text(host.userdata, key, row == log_selection_
                    ? "module:mpr:log/unknown-selected" : "module:mpr:log/unknown");
            }
        }
        host.publish_i64(host.userdata, "map.rooms_found", static_cast<s64>(rooms_.size()));
        host.publish_i64(host.userdata, "map.cmaps_found", cmaps_found_);
        host.publish_i64(host.userdata, "map.cmap_valid", cmap_.valid ? 1 : 0);
        host.publish_i64(host.userdata, "map.cmap_area_count", cmap_.area_count);
        host.publish_text(host.userdata, "map.cmap_state", cmap_.state.c_str());
        host.publish_text(host.userdata, "map.cmap_location", cmap_.location.c_str());
        host.publish_text(host.userdata, "map.cmap_name", cmap_.name.c_str());
        host.publish_text(host.userdata, "map.cmap_areas", cmap_.areas.c_str());
        host.publish_i64(host.userdata, "map.scan_complete", scan_complete_ ? 1 : 0);
        host.publish_i64(host.userdata, "map.player_resolved", player_valid_ ? 1 : 0);
        const std::string active_room = active_area_index_ < cmap_.meshes.size()
            ? cmap_.meshes[active_area_index_].name : "No room selected";
        host.publish_text(host.userdata, "map.active_room", active_room.c_str());
        std::string player_status = "Live player transform not resolved yet.";
        std::string image_key = "module:mpr:minimap/empty";
        bool map_key_changed = false;
        const bool room_ready = player_state && player_valid_ &&
            active_area_index_ < cmap_.meshes.size() && pending_area_samples_ == 0 &&
            route != player_routes_.end() && !(route->second.control_flags & 1u);
        const auto startup_now = std::chrono::steady_clock::now();
        if (!map_startup_ready_ && !room_ready)
            map_startup_deadline_ = {};
        if (!map_startup_ready_ && room_ready &&
            map_startup_deadline_ == std::chrono::steady_clock::time_point{})
            map_startup_deadline_ = startup_now + std::chrono::seconds(1);
        if (!map_startup_ready_ && room_ready &&
            (neighbor_probe_area_ == active_area_index_ || startup_now >= map_startup_deadline_)) {
            map_startup_ready_ = true;
            if (host.log) {
                const auto message = "MPR_MAP_STARTUP_READY|room=" + active_room +
                    "|neighbors=" + std::to_string(neighbor_rooms_.size());
                host.log(host.userdata, EDEN_DSMOD_LOG_INFO, message.c_str());
            }
        }
        if (player_valid_) {
            char text[192]{};
            const float yaw = player_heading_ * 57.2957795f;
            std::snprintf(text, sizeof text, "PLAYER %.2f, %.2f, %.2f // YAW %.1f deg",
                          player_matrix_[3], player_matrix_[7], player_matrix_[11], yaw);
            player_status = text;
            char key[160]{};
            std::snprintf(key, sizeof key, "module:mpr:minimap/area/%llu/%u/q%d",
                          static_cast<unsigned long long>(active_area_index_), portal_generation_,
                          int(std::lround(yaw * 4.f)));
            const auto now = std::chrono::steady_clock::now();
            std::string requested_key = key;
            if (active_area_index_ == pickup_map_room_)
                requested_key += pickup_map_collected_ ? "/morph-full" : "/morph-empty";
            if (active_area_index_ == pickup_probe_room_ && !upgrade_positions_.empty())
                requested_key += "/items-" + std::to_string(upgrade_positions_.size());
            if (active_area_index_ == pickup_probe_room_ &&
                !upgrade_positions_.empty())
                requested_key += "/filled-" + std::to_string(std::count_if(
                    upgrade_positions_.begin(), upgrade_positions_.end(),
                    [](const PickupMarker& marker) { return marker.collected; }));
            const Vec3 position{player_matrix_[3], player_matrix_[7], player_matrix_[11]};
            const Mesh* room_mesh = active_area_index_ < cmap_.meshes.size()
                ? cmap_.meshes[active_area_index_].mesh.get() : nullptr;
            const bool moved = room_mesh && MapMovedOnePixel(
                position, last_map_image_position_, player_heading_, room_mesh->map_scale);
            // Keep this independent of image loading. If the UI stops requesting new
            // module images, the hardware log still tells us whether the validated
            // player transform and the published source key continue to advance.
            if (host.log && (moved || requested_key != last_player_sample_key_) &&
                (last_player_sample_update_ == std::chrono::steady_clock::time_point{} ||
                 now - last_player_sample_update_ >= std::chrono::seconds(1))) {
                char record[256]{};
                std::snprintf(record, sizeof record,
                              "MPR_PLAYER_SAMPLE|key=%s|player=%.2f,%.2f,%.2f",
                              requested_key.c_str(), position.x, position.y, position.z);
                host.log(host.userdata, EDEN_DSMOD_LOG_INFO, record);
                last_player_sample_key_ = requested_key;
                last_player_sample_update_ = now;
            }
            s64 fps = host.get_i64
                ? host.get_i64(host.userdata, "@flag:bottom_screen_max_fps", kDefaultMapFps)
                : kDefaultMapFps;
            if (fps != 5 && fps != 10 && fps != 15 && fps != 20) fps = kDefaultMapFps;
            const auto map_image_interval = std::chrono::microseconds((1'000'000 + fps - 1) / fps);
            if (map_image_interval != last_map_image_interval_) {
                if (next_map_image_update_ != std::chrono::steady_clock::time_point{})
                    next_map_image_update_ += map_image_interval - last_map_image_interval_;
                last_map_image_interval_ = map_image_interval;
                if (host.log) {
                    const auto record = "MPR_MAP_FPS_LIMIT|fps=" + std::to_string(fps);
                    host.log(host.userdata, EDEN_DSMOD_LOG_INFO, record.c_str());
                }
            }
            // Carry a small tick delay into the next deadline to limit timing drift.
            const bool first_image = last_image_key_.empty() ||
                                     last_image_key_ == "module:mpr:minimap/empty";
            if (room_mesh && map_startup_ready_ && now >= next_room_image_ &&
                (first_image || (now >= next_map_image_update_ &&
                    (moved || requested_key != last_map_view_key_)))) {
                // Each published pose gets a fresh cache key, including on a return
                // to a previously visited position or heading.
                last_map_view_key_ = requested_key;
                last_map_image_position_ = position;
                last_image_key_ = requested_key + "/frame-" + std::to_string(++map_image_revision_);
                map_key_changed = true;
                const bool resume_cadence = !first_image &&
                    now - next_map_image_update_ <= map_image_interval / 2;
                next_map_image_update_ = (resume_cadence ? next_map_image_update_ : now) +
                                         map_image_interval;
            }
            image_key = last_image_key_;
        } else if (scan_complete_) {
            char text[192]{};
            std::snprintf(text, sizeof text, "VERIFIED GAME-LOGIC PLAYER ROUTE NOT RESOLVED");
            player_status = text;
        } else {
            last_image_key_ = image_key;
        }
        if (!player_valid_ || active_area_index_ >= cmap_.meshes.size())
            image_key = "module:mpr:minimap/empty";
        host.publish_text(host.userdata, "map.player_status", player_status.c_str());
        host.publish_text(host.userdata, "map.image_key", image_key.c_str());
        const bool empty_map = image_key == "module:mpr:minimap/empty";
        const std::string map_none = empty_map ? image_key : image_key + "/pickups-none";
        const std::string map_collected = empty_map ? image_key : image_key + "/pickups-collected";
        host.publish_text(host.userdata, "map.image_key_none", map_none.c_str());
        host.publish_text(host.userdata, "map.image_key_collected", map_collected.c_str());
        if (map_key_changed && !empty_map && host.log) {
            const std::string record = "MPR_MAP_PUBLISH|key=" + image_key;
            host.log(host.userdata, EDEN_DSMOD_LOG_INFO, record.c_str());
        }
        const double progress = heap_end_ > heap_begin_
            ? 100.0 * double(scan_at_ - heap_begin_) / double(heap_end_ - heap_begin_) : 0.0;
        host.publish_i64(host.userdata, "map.scan_pct", static_cast<s64>(std::clamp(progress, 0.0, 100.0)));

    }

    ReaderCache inventory_reader_, target_reader_, log_reader_;
    EdenDsmodHostApi host_{};
    mutable std::mutex selector_icon_mutex_;
    mutable std::array<std::vector<u8>, kSelectorIconCrops.size()> selector_icons_;
    mutable std::array<std::vector<u8>, kAmmoIconCrops.size()> ammo_icons_;
    std::thread worker_;
    std::atomic<bool> stop_{false};
    std::atomic<int> catalog_state_{1};
    mutable std::atomic<bool> component_log_done_{false};
    mutable std::mutex mutex_;
    std::vector<Room> rooms_;
    std::vector<LogEntry> log_entries_;
    std::unordered_map<Id, std::size_t, IdHash> log_index_by_id_;
    std::vector<std::size_t> log_category_indices_;
    std::array<std::vector<std::size_t>, 5> log_native_categories_;
    u64 log_native_records_{};
    u32 log_native_count_{};
    std::vector<std::size_t> log_all_collected_indices_;
    u32 log_category_{1};
    std::size_t log_selection_{};
    std::size_t target_log_pending_{kMissingLogEntry};
    std::size_t target_log_visible_{kMissingLogEntry};
    std::chrono::steady_clock::time_point target_log_since_{};
    u32 target_log_revision_{};
    u32 target_log_id_{};
    std::string_view target_log_stage_{"unlocked"};
    u64 target_collision_manager_{};
    u32 target_collision_owner_{};
    std::vector<u32> target_collision_ids_;
    std::vector<u32> target_collision_pending_ids_;
    u32 target_collision_scan_slot_{};
    std::chrono::steady_clock::time_point next_target_collision_probe_{};
    std::size_t inventory_category_{};
    std::array<std::string, kInventoryDescriptionNames.size()> inventory_descriptions_;
    std::size_t inventory_selection_{};
    u32 inventory_revision_{};
    u32 log_article_revision_{};
    s32 last_log_scan_count_{-1};
    std::size_t last_log_full_count_{};
    std::vector<u8> scan_buffer_;
    u32 pickup_probe_attempts_{};
    std::size_t pickup_probe_room_{static_cast<std::size_t>(-1)};
    std::unordered_map<Id, std::unordered_map<Id, u32, IdHash>, IdHash> room_upgrades_;
    std::vector<PickupMarker> upgrade_positions_;
    std::unordered_map<Id, Vec3, IdHash> session_collected_pickups_;
    u64 pickup_session_state_{};
    bool pickup_mailbox_read_{};
    u32 pickup_mailbox_attempts_{};
    std::chrono::steady_clock::time_point next_pickup_mailbox_read_{};
    std::unordered_map<Id, Id, IdHash> collection_relays_;
    std::unordered_set<Id, IdHash> mailbox_collected_pickups_;
    static constexpr u32 kUnknownPickupCapacity = ~u32{0};
    std::array<u32, 2> pickup_capacity_{kUnknownPickupCapacity, kUnknownPickupCapacity};
    std::array<u32, 2> pickup_capacity_gain_{};
    std::array<std::chrono::steady_clock::time_point, 2> pickup_gain_until_{};
    u64 pickup_state_manager_{};
    std::size_t pickup_map_room_{static_cast<std::size_t>(-1)};
    Vec3 pickup_map_position_{};
    bool pickup_map_collected_{};
    std::chrono::steady_clock::time_point next_pickup_probe_{};
    u32 paks_seen_{};
    u32 cmaps_found_{};
    CmapResult cmap_{};
    std::size_t neighbor_probe_area_{static_cast<std::size_t>(-1)};
    bool neighbor_world_mapped_{};
    struct MapNeighbor {
        std::size_t index;
        bool visited;
        bool visited_or_revealed;
    };
    std::vector<MapNeighbor> neighbor_rooms_;
    std::vector<int> room_visibility_;
    std::size_t previous_map_room_{static_cast<std::size_t>(-1)};
    std::unordered_map<std::size_t, std::shared_ptr<const OutlineSegments>> live_outlines_;
    std::unordered_map<std::size_t, std::shared_ptr<const AuthoredSurface>> live_surfaces_;
    u64 heap_begin_{};
    u64 heap_end_{};
    u64 scan_at_{};
    u64 scan_range_end_{};
    u64 scan_wrap_end_{};
    bool priority_scan_{};
    std::chrono::steady_clock::time_point priority_retry_until_{};
    u64 game_state_{};
    u64 map_runtime_signature_{};
    std::chrono::steady_clock::time_point next_door_refresh_{};
    u64 game_logic_{};
    u64 player_{};
    u64 selected_game_logic_{};
    u64 recovery_scan_source_{};
    u64 provisional_scan_source_{};
    u64 game_logic_vtable_{};
    u32 architecture_miss_samples_{};
    u64 game_io_window_{};
    u64 swap_game_state_{};
    u64 swap_player_state_{};
    bool game_preload_io_present_{};
    bool swap_pause_seen_{};
    bool selectors_screen_blocked_{true};
    bool swap_inputs_{};
    bool swap_refresh_pending_{true};
    u64 session_game_state_{};
    u64 session_player_state_{};
    std::chrono::steady_clock::time_point route_missing_since_{};
    bool architecture_windows_traced_{};
    bool map_route_traced_{};
    bool map_world_traced_{};
    bool gameplay_seen_{};
    std::unordered_map<u64, PlayerRoute> player_routes_;
    std::array<float, 12> player_matrix_{};
    float player_heading_{};
    bool player_valid_{};
    bool scan_complete_{};
    u32 player_scan_passes_{};
    u32 full_scan_retries_{};
    std::size_t active_area_index_{static_cast<std::size_t>(-1)};
    float active_map_y_offset_{};
    std::size_t pending_area_index_{static_cast<std::size_t>(-1)};
    u32 pending_area_samples_{};
    bool active_area_observed_{};
    std::vector<DoorMarker> door_markers_;
    std::unordered_map<Id, std::vector<MapIconMarker>, IdHash> room_map_icons_;
    MapIconPixels map_icon_pixels_;
    u32 portal_generation_{};
    std::string last_image_key_{"module:mpr:minimap/empty"};
    std::string last_map_view_key_;
    Vec3 last_map_image_position_{};
    u64 map_image_revision_{};
    bool map_startup_ready_{};
    std::chrono::steady_clock::time_point map_startup_deadline_{};
    std::chrono::microseconds last_map_image_interval_{};
    std::chrono::steady_clock::time_point next_map_image_update_{};
    std::chrono::steady_clock::time_point next_room_image_{};
    std::string last_player_sample_key_;
    std::chrono::steady_clock::time_point last_player_sample_update_{};
};

EdenDsmodBool SupportsBuild(const char* id) {
    return id && std::strcmp(id, kBuildId) == 0 ? EDEN_DSMOD_TRUE : EDEN_DSMOD_FALSE;
}

void* Create(const EdenDsmodHostApi* host, const char*) {
    if (!dsmod_sdk::HostAbiMatches(host) || host->title_id != kTitleId || !host->read_romfs ||
        !host->read_memory || !host->is_mapped || !host->get_heap_begin || !host->get_heap_end ||
        !host->publish_i64 || !host->publish_text)
        return nullptr;
    try {
        return new Companion(*host);
    } catch (...) {
        return nullptr;
    }
}

void Destroy(void* p) {
    try { delete static_cast<Companion*>(p); } catch (...) {}
}

void Sample(void* p, const EdenDsmodHostApi* host) {
    try { if (p && host) static_cast<Companion*>(p)->Sample(*host); } catch (...) {}
}

void Tick(void*, const EdenDsmodHostApi*) {}

void Configure(void*, const EdenDsmodHostExtensions*) {}
EdenDsmodBool OnAction(void* p, const char* action, s64 argument) {
    try {
        return p && action && static_cast<Companion*>(p)->OnAction(action, argument)
            ? EDEN_DSMOD_TRUE : EDEN_DSMOD_FALSE;
    } catch (...) {
        return EDEN_DSMOD_FALSE;
    }
}
EdenDsmodBool LoadImage(void* p, const EdenDsmodHostApi*, const char* key, void* receiver,
                        EdenDsmodImageSink sink) {
    try { return p && static_cast<Companion*>(p)->LoadImage(key, receiver, sink) ? EDEN_DSMOD_TRUE : EDEN_DSMOD_FALSE; }
    catch (...) { return EDEN_DSMOD_FALSE; }
}

const EdenDsmodModuleExtensions kExtensions{
    EDEN_DSMOD_EXT_VERSION, sizeof(EdenDsmodModuleExtensions), EDEN_DSMOD_EXT_HASH,
    Configure, OnAction, LoadImage,
};

const EdenDsmodModuleApi kModule{
    EDEN_DSMOD_MODULE_ABI_VERSION,
    sizeof(EdenDsmodModuleApi),
    0,
    EDEN_DSMOD_MODULE_ABI_HASH,
    kTitleId,
    "Metroid Prime Remastered companion",
    EDEN_DSMOD_CAP_ROMFS_READ | EDEN_DSMOD_CAP_NO_TICK_WHEN_HIDDEN | EDEN_DSMOD_CAP_EXTENSIONS,
    SupportsBuild,
    Create,
    Destroy,
    Sample,
    Tick,
};
} // namespace

DSMOD_SDK_EXPORT_MODULE(kModule)
DSMOD_SDK_EXPORT_EXTENSIONS(kExtensions)
