// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "dkctf_save_format.h"
#include "core/mods/dsmod_module_abi.h"

#include <cstdint>

namespace dktf {

enum class MockProfile : uint8_t {
    None = 0,     // Live Eden memory polling
    Title = 1,    // Pre-save splash / file select
    SaveA = 2,    // Mid-game 2-2 Mountain Mania (Normal Mode, Dixie Kong)
    SaveB = 3,    // 200% Hard Mode active save (Snowmad Frost styling)
    SaveFile = 4, // Loaded directly from binary save.bin
};

// Live-verified RUDE engine (Retro Studios) pointer chains & struct offsets
// for DKTF Switch v131072 (Build ID F48BD40D89B529C114F17C7909FE6AA4).
struct RudeEngineOffsets {
    // Primary always-alive root: CGraphicalTransition::spInstance (inherits CFlashIOWin)
    // Chain: *(u64*)(main + 0x5E1AEF8) -> +0x20 (CGameStateManager*) -> +0x08 (CGameState*) -> +0xB8 (CPlayerState*)
    static constexpr uint64_t kGraphicalTransitionPtrMainOffset = 0x5E1AEF8ULL;
    static constexpr uint64_t kGameStateManagerOffset           = 0x20ULL;
    static constexpr uint64_t kGameStateOffset                  = 0x08ULL;

    // CGameState fields
    static constexpr uint64_t kCurrentWorldIdOffset             = 0x0004ULL; // 16B LE CGuid (active level/map)
    static constexpr uint64_t kCurrentMapNodeWorldIdOffset      = 0x0034ULL; // 16B LE CGuid (overworld node DK stands on, set by CMapNodeGOC::SetPlayerPresent)
    static constexpr uint64_t kAreaStateVecPtrOffset            = 0x0078ULL; // reserved_vector<CAreaState>*
    static constexpr uint64_t kActiveAreaStatePtrOffset         = 0x0090ULL; // cached active CAreaState*
    static constexpr uint64_t kGameProgressOffset               = 0x00A0ULL; // u32 (0..200; >= 100 unlocks Hard Mode)
    static constexpr uint64_t kHighestAreaCompletedOffset       = 0x00B3ULL; // u8
    static constexpr uint64_t kPlayerStatePtrOffset             = 0x00B8ULL; // CPlayerState*
    static constexpr uint64_t kCurrentSaveSlotOffset            = 0x10A4ULL; // i32 (0..2, or 3 = none)
    static constexpr uint64_t kGameModePtrOffset                = 0x25F0ULL; // IGameMode*
    static constexpr uint64_t kP1KongOffset                     = 0x2698ULL; // i32 dkcPas::ECharacterType (1=DK, 8=Funky)
    static constexpr uint64_t kP2KongOffset                     = 0x269CULL; // i32 (2=Diddy, 6=Dixie, 7=Cranky)
    static constexpr uint64_t kPlayerPresentMaskOffset          = 0x26A0ULL; // u8 (bit 0=P1, bit 1=Buddy/P2)
    static constexpr uint64_t kIsFunkyModeOffset                = 0x26BCULL; // u8 bool

    // IGameMode vtable offsets (vptr - main_base) in v131072
    static constexpr uint64_t kGameModeVtableMin                = 0x0193C700ULL;
    static constexpr uint64_t kGameModeVtableMax                = 0x0193CD00ULL;
    static constexpr uint64_t kGameModeVtableTolerance          = 0x40ULL;
    static constexpr uint64_t kVtableBonusGameMode              = 0x0193C728ULL; // Hard Mode ('BONS')
    static constexpr uint64_t kVtableFrontEndGameMode           = 0x0193C788ULL; // Title / File Select (v0 - 0x38020)
    static constexpr uint64_t kVtableFrontEndGameModeAlt        = 0x0193C7C8ULL; // Title / File Select (v0 - 0x37FE0)
    static constexpr uint64_t kVtableMapGameMode                = 0x0193CA80ULL; // World Map
    static constexpr uint64_t kVtablePrimaryGameMode            = 0x0193CB18ULL; // In-Stage Normal (live-verified)
    static constexpr uint64_t kVtableTimeAttackGameMode         = 0x0193CC80ULL; // In-Stage Time Attack

    // CPlayerState (SInventory: live at +0x04+4i, committed at +0xB8+4i, capacity at +0x16C+4i)
    static constexpr uint64_t kBananasOffset                    = 0x004ULL;
    static constexpr uint64_t kBananaCoinsOffset                = 0x008ULL;
    static constexpr uint64_t kHitPointP1Offset                 = 0x00CULL;
    static constexpr uint64_t kHitPointP2Offset                 = 0x010ULL;
    static constexpr uint64_t kShieldHpP1Offset                 = 0x014ULL;
    static constexpr uint64_t kVehicleHealthOffset              = 0x01CULL;
    static constexpr uint64_t kCrashGuardHpOffset               = 0x020ULL;
    static constexpr uint64_t kRedBalloonsOffset                = 0x024ULL;
    static constexpr uint64_t kLivePuzzleOffset                 = 0x028ULL;
    static constexpr uint64_t kLiveKongKOffset                  = 0x02CULL;
    static constexpr uint64_t kLiveKongOOffset                  = 0x030ULL;
    static constexpr uint64_t kLiveKongNOffset                  = 0x034ULL;
    static constexpr uint64_t kLiveKongGOffset                  = 0x038ULL;
    static constexpr uint64_t kScaMeterOffset                   = 0x040ULL;
    static constexpr uint64_t kDixieHeartP1Offset               = 0x044ULL;
    static constexpr uint64_t kShopStartOffset                  = 0x068ULL; // items 25..33 (9 x i32)
    static constexpr uint64_t kFunkyShopStartOffset             = 0x08CULL; // items 34..42 (9 x i32)
    static constexpr uint64_t kCapHitPointP1Offset              = 0x174ULL;
    static constexpr uint64_t kCapHitPointP2Offset              = 0x178ULL;
    static constexpr uint64_t kCapPuzzleOffset                  = 0x190ULL;
    static constexpr uint64_t kFigurineCountOffset              = 0x310ULL; // u32 bit count
    static constexpr uint64_t kFigurineBitsPtrOffset            = 0x320ULL; // u32* bitset
    static constexpr uint64_t kP1SelectedInvOffset              = 0x328ULL; // reserved_vector<EItemType, 5>

    // CAreaState (stride 0xD4 inside CAreaStateVec at vec + 0x04 + i * 0xD4)
    static constexpr uint64_t kAreaStateStride                  = 0xD4ULL;
    static constexpr uint64_t kAreaStateGuidOffset              = 0x00ULL;
    static constexpr uint64_t kAreaStatePuzzleCountOffset       = 0x14ULL;
    static constexpr uint64_t kAreaStatePuzzleUuidsOffset       = 0x18ULL;
    static constexpr uint64_t kAreaStateBestTimeOffset          = 0xB8ULL;
    static constexpr uint64_t kAreaStateCompletionStateOffset   = 0xC0ULL; // i32: 0=Locked, 1=Unlocked, 2=Played, 3=Completed
    static constexpr uint64_t kAreaStateNormalKongOffset        = 0xC4ULL;
    static constexpr uint64_t kAreaStateHardKongOffset          = 0xC8ULL;
    static constexpr uint64_t kAreaStateFlagsOffset             = 0xD0ULL;
    static constexpr uint64_t kAreaStateHardKongCompOffset      = 0xD2ULL;

    // Static .bss CAudioManager::mListenerPosition (updated every frame by CCameraManager::UpdateAudioListener)
    // Layout: CVector3f pos (+0x00), CVector3f up (+0x0C), CVector3f forward (+0x18), CVector3f right (+0x24)
    // Zero heap pointers or slab drift; v0 = 0x5E48418, v131072 ≈ 0x5E10418 (self-verified via unit basis vectors)
    static constexpr uint64_t kAudioListenerPosMainOffset       = 0x5E10418ULL;
    static constexpr uint64_t kAudioListenerPosMainOffsetV0     = 0x5E48418ULL;

    // Legacy fallback: DK world X/Y (camera scene node transform in CMemoryPooled slab)
    static constexpr uint64_t kPlayerTransformPtrMainOffset     = 0x5E079A0ULL;
    static constexpr uint64_t kDkWorldXOffset                   = 0xFCCULL;
    static constexpr uint64_t kDkWorldYOffset                   = 0xFDCULL;
};

class MemoryReader {
public:
    void set_mock_profile(MockProfile profile);
    void set_mock_non_playable_node(bool non_playable);
    MockProfile mock_profile() const { return mock_profile_; }
    bool load_save_file(const char* path);

    // Poll live Eden memory (when mock_profile_ == MockProfile::None) or return
    // deterministic mock state for Visual QA.
    // Live memory reads are strictly gated until an active save slot is detected.
    bool poll(const EdenDsmodHostApi* host, DktfLiveState& out_state);

    // Apply cheat write hooks (live RUDE engine writes when mock_profile_ == None).
    void apply_cheats(const EdenDsmodHostApi* host, const DktfCheats& cheats, DktfLiveState& state);

private:
    MockProfile mock_profile_ = MockProfile::None;
    DktfLiveState mock_state_{};
    bool mock_initialized_ = false;

    // Cached from the most recent valid poll_live_memory() call for cheat writes & live puzzle delta
    uint64_t cached_player_state_ptr_ = 0;
    uint64_t cached_listener_pos_off_ = 0;
    bool cached_buddy_present_ = false;
    bool cached_is_funky_mode_ = false;
    int tracked_stage_idx_ = -1;
    bool was_on_world_map_ = true;
    bool in_bonus_room_ = false;
    uint8_t bonus_dwell_frames_ = 0;
    uint8_t live_bonus_cleared_ = 0;
    uint8_t live_bonus_mask_ = 0;
    int8_t active_bonus_idx_ = -1;
    uint16_t stage_entry_puzzle_mask_ = 0;
    float last_inbounds_t_ = 0.0f;
    uint8_t last_selected_world_ = 1;
    int last_diag_code_ = -1;

    void init_mock_state(MockProfile profile);
    bool poll_live_memory(const EdenDsmodHostApi* host, DktfLiveState& out_state);
};

} // namespace dktf
