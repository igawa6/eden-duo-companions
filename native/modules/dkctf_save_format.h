// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "dkctf_indices.h"

#include <array>
#include <cstdint>

namespace dktf {

enum class BuddyKong : uint8_t {
    SoloDK = 0,
    Diddy = 1,
    Dixie = 2,
    Cranky = 3,
};

enum class ShopItem : uint8_t {
    None = 0,
    BananaJuice = 1,      // Temporary invincibility
    HeartBoost = 2,       // +1 extra heart
    Squawks = 3,          // Puzzle piece radar bird
    CrashGuard = 4,       // Minecart / Rocket Barrel shield
    ExtraBalloon = 5,     // Green / Blue balloon
};

enum class TimeMedal : uint8_t {
    None = 0,
    Bronze = 1,
    Silver = 2,
    Gold = 3,
    ShinyGold = 4,
};

enum class SaveModeLayer : uint8_t {
    NormalMode = 0,
    HardMode = 1,
};

enum class UiTab : uint8_t {
    Stage = 0,
    WorldMap = 1,
};

enum class ModalTab : uint8_t {
    Settings = 0,
    Cheats = 1,
};

enum class TrackerViewMode : uint8_t {
    Fit = 0,
    Follow = 1,
};

// Verified Big-Endian binary offsets in save.bin (262,144 bytes, RUDE engine)
struct SaveBinOffsets {
    static constexpr size_t kFileSize          = 0x40000; // 262,144 bytes
    static constexpr size_t kCrc32InvBe        = 0x0000;  // ~crc32(data[4:]) & 0xFFFFFFFF (BE)
    static constexpr size_t kMagic             = 0x0004;  // "USE\x06"
    static constexpr size_t kSavhTag           = 0x0013;  // "SAVH"
    static constexpr size_t kGmstTag           = 0x0860;  // "GMST" (SLOT_0 start)
    static constexpr size_t kBananaCoinsBe     = 0x086C;  // GMST + 0x0C (u32 BE, 0..999)
    static constexpr size_t kRedBalloonsBe     = 0x0870;  // GMST + 0x10 (u32 BE, 0..99)
    static constexpr size_t kCompletionBaseBe  = 0x0874;  // GMST + 0x14 (u32 BE, 0..100)
    static constexpr size_t kShopInventoryBe   = 0x0894;  // GMST + 0x34 (9 x u32 BE)
    static constexpr size_t kOptnTag           = 0x097F;  // "OPTN"
    static constexpr size_t kStageRecordsStart = 0x0B30;  // 63 variable-length stage records
    static constexpr size_t kGmndTag           = 0x2A32;  // "GMND" (SLOT_0 end)

    // Per-stage record header (30 bytes after record 0, Big-Endian):
    static constexpr size_t kRecBestTimeSecBe  = 0x00;    // f32 BE
    static constexpr size_t kRecHasBestTime    = 0x04;    // u8 (0 or 1)
    static constexpr size_t kRecTag            = 0x05;    // u8 (0x03)
    static constexpr size_t kRecFlags3B        = 0x0B;    // 3 bytes: KONG / Hard KONG / Clear / Medal
    static constexpr size_t kRecStageUuid      = 0x0E;    // 16 bytes
    static constexpr size_t kRecSubCountBe     = 0x1E;    // u32 BE
    static constexpr size_t kRecPuzzleCountBe  = 0x22;    // u32 BE (0, 5, 7, or 9)
    static constexpr size_t kRecPuzzleUuids    = 0x26;    // 16 * puzzle_count bytes
};

// Persistent stage record stored per save slot (Normal & Hard mode layers).
struct StageSaveRecord {
    bool unlocked = false;
    bool cleared = false;
    bool secret_exit_found = false;
    uint8_t kong_mask = 0;            // bits 0..3 = K, O, N, G (Normal or Hard)
    uint16_t puzzle_mask = 0;         // bits 0..8 = Puzzle Pieces #1..#9
    uint8_t bonus_cleared = 0;
    TimeMedal medal = TimeMedal::None;
    uint32_t best_time_cs = 0;        // centiseconds (0 = none)
};

// Clean struct stub representing the binary save slot layout (SLOT_0 .. SLOT_2).
struct SaveSlotData {
    uint8_t slot_index = 0;           // 0..2
    bool populated = false;
    bool hard_mode_unlocked = false;
    bool hard_mode_active = false;    // currently playing Hard Mode
    uint16_t game_progress = 0;       // 0..200 (official mGameProgress from CGameState + 0xA0)
    uint16_t banana_coins = 0;        // 0..999
    uint8_t red_balloons = 0;         // 0..99
    uint16_t toy_capsules = 0;        // 0..108
    std::array<StageSaveRecord, kStageCount> normal_stages{};
    std::array<StageSaveRecord, kStageCount> hard_stages{};
};

// Live runtime state inside an active stage or on the World Map.
struct DktfLiveState {
    bool in_save_slot = false;        // Gate: false on Title / File Select
    bool on_world_map = false;        // True when on Island Select rather than in a stage
    int active_stage_idx = -1;        // Index into kStages
    uint8_t selected_world = 1;       // 1..7 for World Map tab

    // Live-run collectibles (not yet banked until stage clear)
    uint8_t live_kong_mask = 0;       // bits 0..3 = K, O, N, G grabbed in current run
    uint16_t live_puzzle_mask = 0;    // bits 0..8 = Puzzle Pieces grabbed in current run
    uint8_t live_bonus_cleared = 0;
    uint8_t live_bonus_mask = 0;      // bits 0..2 = B1..B3 cleared in current run
    bool live_secret_exit_triggered = false;
    float dk_world_coord = 0.0f;      // Live DK X (or Y on vertical stages) world coordinate
    bool has_live_dk_coord = false;   // True when live/mock DK position is active
    bool in_bonus_room = false;       // True when DK is inside an off-map Bonus Room
    int8_t active_bonus_idx = -1;     // 0..2 when snapped to B1..B3 entrance, -1 otherwise

    // Player & Buddy Kong loadout
    BuddyKong buddy = BuddyKong::SoloDK;
    uint8_t bananas = 0;              // 0..99 live in-stage banana count
    uint8_t hearts = 2;               // 0..4 (or 5 with Heart Boost)
    uint8_t max_hearts = 2;           // 2 solo, 4 with buddy
    ShopItem equipped_item = ShopItem::None;
    uint8_t item_charges = 0;

    // Active save slot snapshot
    SaveSlotData slot{};
};

struct DktfSettings {
    bool show_ta_targets_in_stage = false;        // default Off (controls Time Attack Progress in World & Level)
    bool show_tracker_percentages = false;        // default Off (controls percentages on Live Progress Tracker)
    bool direct_tracker_lines = true;             // default DIRECT (direct straight lines vs dogleg orthogonal)
    SaveModeLayer view_layer = SaveModeLayer::NormalMode;
    bool show_all_levels_in_world = true;         // default SHOW
};

struct DktfCheats {
    bool infinite_hearts = false;
    bool infinite_balloons = false;      // locks at 99
    bool infinite_banana_coins = false;  // locks at 999
    bool infinite_banana_juice = false;
    bool infinite_underwater_air = false;
    bool infinite_vehicle_shield = false;
};

struct DktfUiState {
    UiTab active_tab = UiTab::Stage;
    bool modal_open = false;
    bool show_live_tracker_overlay = false;
    TrackerViewMode tracker_view_mode = TrackerViewMode::Fit;
    ModalTab modal_tab = ModalTab::Settings;
    int world_map_scroll = 0;
    float tracker_cam_t = 0.0f;
    bool has_tracker_cam_t = false;
    DktfSettings settings{};
    DktfCheats cheats{};
};

} // namespace dktf
