// SPDX-License-Identifier: GPL-3.0-or-later
#include "dkctf_memory_reader.h"
#include "dkctf_stage_coords.h"
#include "dkctf_stage_guids.h"
#include "core/mods/modules/dsmod_module_sdk.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <vector>

namespace dktf {

void MemoryReader::set_mock_profile(MockProfile profile) {
    mock_profile_ = profile;
    mock_initialized_ = false;
    if (profile != MockProfile::None) {
        init_mock_state(profile);
        mock_initialized_ = true;
    }
}

void MemoryReader::set_mock_non_playable_node(bool non_playable) {
    if (mock_profile_ == MockProfile::None)
        return;
    if (!mock_initialized_) {
        init_mock_state(mock_profile_);
        mock_initialized_ = true;
    }
    if (non_playable) {
        mock_state_.on_world_map = true;
        mock_state_.active_stage_idx = -1;
    } else {
        mock_initialized_ = false;
    }
}

bool MemoryReader::load_save_file(const char* path) {
    if (!path || !*path)
        return false;
    std::ifstream in(path, std::ios::binary | std::ios::ate);
    if (!in)
        return false;
    const auto sz = static_cast<size_t>(in.tellg());
    if (sz < SaveBinOffsets::kGmndTag + 4 || sz > SaveBinOffsets::kFileSize * 2)
        return false;
    in.seekg(0, std::ios::beg);
    std::vector<uint8_t> buf(sz);
    if (!in.read(reinterpret_cast<char*>(buf.data()), static_cast<std::streamsize>(sz)))
        return false;

    if (std::memcmp(buf.data() + SaveBinOffsets::kMagic, "USE\x06", 4) != 0 ||
        std::memcmp(buf.data() + SaveBinOffsets::kGmstTag, "GMST", 4) != 0) {
        return false;
    }

    mock_state_ = DktfLiveState{};
    mock_state_.in_save_slot = true;
    mock_state_.on_world_map = false;
    mock_state_.active_stage_idx = find_stage_index("1-1");
    mock_state_.selected_world = 1;
    mock_state_.buddy = BuddyKong::Dixie;
    mock_state_.hearts = 4;
    mock_state_.max_hearts = 4;
    mock_state_.equipped_item = ShopItem::Squawks;
    mock_state_.item_charges = 3;
    {
        const auto& sc = kStageCoords[0];
        mock_state_.dk_world_coord = sc.start_coord + (sc.goal_coord - sc.start_coord) * 0.85f;
        mock_state_.has_live_dk_coord = true;
    }

    auto& slot = mock_state_.slot;
    slot.slot_index = 0;
    slot.populated = true;
    slot.banana_coins = static_cast<uint16_t>(
        std::min<uint32_t>(999u, dsmod_sdk::Be32(buf.data() + SaveBinOffsets::kBananaCoinsBe)));
    slot.red_balloons = static_cast<uint8_t>(
        std::min<uint32_t>(99u, dsmod_sdk::Be32(buf.data() + SaveBinOffsets::kRedBalloonsBe)));
    const uint32_t comp_base = dsmod_sdk::Be32(buf.data() + SaveBinOffsets::kCompletionBaseBe);
    slot.hard_mode_unlocked = (comp_base >= 100u);
    slot.hard_mode_active = (comp_base >= 100u);
    slot.game_progress = static_cast<uint16_t>(comp_base >= 100u ? 200u : std::min<uint32_t>(comp_base, 200u));
    slot.toy_capsules = (comp_base >= 100u) ? 108 : 0;

    // Walk the 63 variable-length stage records between 0x0B30 and 0x2A32
    size_t pos = 0x0B4C;
    size_t rec_idx = 0;
    while (pos + 8 <= SaveBinOffsets::kGmndTag && rec_idx < kStageCount) {
        const uint32_t puz_count = dsmod_sdk::Be32(buf.data() + pos + 4);
        if (puz_count > 9)
            break;

        const size_t hdr_off = pos - (rec_idx == 0 ? 28u : 30u);
        float best_time = 0.0f;
        bool has_time = false;
        if (rec_idx > 0 && buf[hdr_off + SaveBinOffsets::kRecHasBestTime] == 1) {
            const uint32_t fbits = dsmod_sdk::Be32(buf.data() + hdr_off + SaveBinOffsets::kRecBestTimeSecBe);
            std::memcpy(&best_time, &fbits, sizeof(best_time));
            has_time = (best_time > 0.0f && best_time < 3600.0f);
        }

        const size_t st_idx = (rec_idx < kSaveRecToStageIdx.size())
                                  ? static_cast<size_t>(kSaveRecToStageIdx[rec_idx])
                                  : rec_idx;
        const auto& meta = kStages[st_idx];
        const uint16_t full_puz = meta.puzzle_pieces > 0
                                      ? static_cast<uint16_t>((1u << meta.puzzle_pieces) - 1u)
                                      : 0;
        const uint8_t full_kong = meta.has_kong_letters ? 0x0F : 0x00;

        auto fill_rec = [&](StageSaveRecord& r) {
            r.unlocked = true;
            r.cleared = (comp_base >= 100u) || (puz_count > 0);
            r.secret_exit_found = meta.has_secret_exit && (comp_base >= 100u);
            r.kong_mask = (comp_base >= 100u) ? full_kong : 0;
            r.puzzle_mask = (puz_count >= meta.puzzle_pieces)
                                ? full_puz
                                : static_cast<uint16_t>((1u << puz_count) - 1u);
            r.bonus_cleared = meta.bonus_rooms;
            r.medal = has_time ? TimeMedal::Gold : (comp_base >= 100u ? TimeMedal::Gold : TimeMedal::None);
            r.best_time_cs = has_time ? static_cast<uint32_t>(best_time * 100.0f) : 0u;
        };

        fill_rec(slot.normal_stages[st_idx]);
        if (slot.hard_mode_unlocked) {
            fill_rec(slot.hard_stages[st_idx]);
        }

        pos = pos + 8u + static_cast<size_t>(puz_count) * 16u + 30u;
        ++rec_idx;
    }

    mock_profile_ = MockProfile::SaveFile;
    mock_initialized_ = true;
    return true;
}

void MemoryReader::init_mock_state(MockProfile profile) {
    mock_state_ = DktfLiveState{};

    if (profile == MockProfile::Title) {
        mock_state_.in_save_slot = false;
        mock_state_.on_world_map = false;
        mock_state_.active_stage_idx = -1;
        mock_state_.selected_world = 1;
        return;
    }

    if (profile == MockProfile::SaveA) {
        mock_state_.in_save_slot = true;
        mock_state_.on_world_map = false;
        mock_state_.active_stage_idx = find_stage_index("2-2"); // Mountain Mania (7 puzzle pieces, 2 bonus)
        mock_state_.selected_world = 2;

        // Live-run collectibles in 2-2:
        // K banked in Normal Mode, O grabbed in current run, N & G missing
        mock_state_.live_kong_mask = 0x02; // 'O' grabbed live
        // Puzzle Pieces: #1, #3 banked; #4, #6 newly collected live; #2, #5, #7 missing
        mock_state_.live_puzzle_mask = (1u << 3) | (1u << 5); // bits 3 (#4) and 5 (#6)
        mock_state_.live_bonus_cleared = 1;
        mock_state_.live_bonus_mask = 0x01;
        mock_state_.live_secret_exit_triggered = false;
        {
            const int sidx = mock_state_.active_stage_idx;
            const auto& sc = kStageCoords[sidx];
            mock_state_.dk_world_coord = sc.start_coord + (sc.goal_coord - sc.start_coord) * 0.48f;
            mock_state_.has_live_dk_coord = true;
        }

        // Loadout: Dixie Kong buddy (4/4 hearts), Banana Juice x2
        mock_state_.buddy = BuddyKong::Dixie;
        mock_state_.bananas = 47;
        mock_state_.hearts = 4;
        mock_state_.max_hearts = 4;
        mock_state_.equipped_item = ShopItem::BananaJuice;
        mock_state_.item_charges = 2;

        auto& slot = mock_state_.slot;
        slot.slot_index = 0;
        slot.populated = true;
        slot.hard_mode_unlocked = false;
        slot.hard_mode_active = false;
        slot.game_progress = 14; // 8 stages cleared in W1/W2 out of 63 (~14%)
        slot.banana_coins = 142;
        slot.red_balloons = 27;
        slot.toy_capsules = 38;

        // Populate W1 Lost Mangroves (mostly cleared, 1-A unlocked via 1-1 secret exit)
        auto set_rec = [&](const char* code, bool cleared, uint8_t kong, uint16_t puz,
                           uint8_t bonus, TimeMedal medal, uint32_t cs, bool secret = false) {
            int idx = find_stage_index(code);
            if (idx < 0)
                return;
            auto& r = slot.normal_stages[idx];
            r.unlocked = true;
            r.cleared = cleared;
            r.kong_mask = kong;
            r.puzzle_mask = puz;
            r.bonus_cleared = bonus;
            r.medal = medal;
            r.best_time_cs = cs;
            r.secret_exit_found = secret;
        };

        set_rec("1-1",    true,  0x0F, 0x01FF, 2, TimeMedal::Gold,      8642, true);
        set_rec("1-2",    true,  0x0F, 0x007F, 2, TimeMedal::Silver,   10915);
        set_rec("1-3",    true,  0x0B, 0x005D, 1, TimeMedal::Bronze,   13840);
        set_rec("1-A",    true,  0x0F, 0x001F, 1, TimeMedal::ShinyGold, 5980);
        set_rec("1-4",    true,  0x07, 0x003B, 1, TimeMedal::None,         0, false);
        set_rec("1-B",    false, 0x00, 0x0000, 0, TimeMedal::None,         0);
        set_rec("1-K",    true,  0x00, 0x001F, 0, TimeMedal::Gold,      6520);
        set_rec("1-Boss", true,  0x00, 0x0000, 0, TimeMedal::Silver,   12890);

        // Populate W2 Autumn Heights (up to 2-2 active)
        set_rec("2-1",    true,  0x0F, 0x0157, 2, TimeMedal::Silver,   13210);
        set_rec("2-2",    false, 0x01, 0x0005, 0, TimeMedal::None,         0); // K banked, #1 & #3 banked
        return;
    }

    if (profile == MockProfile::SaveB) {
        mock_state_.in_save_slot = true;
        mock_state_.on_world_map = false;
        mock_state_.active_stage_idx = find_stage_index("7-3"); // Golden Temple (Hard Mode 200%)
        mock_state_.selected_world = 7;

        mock_state_.live_kong_mask = 0x00;
        mock_state_.live_puzzle_mask = 0x0000;
        mock_state_.live_bonus_cleared = 0;
        mock_state_.live_secret_exit_triggered = false;
        {
            const int sidx = mock_state_.active_stage_idx;
            const auto& sc = kStageCoords[sidx];
            mock_state_.dk_world_coord = sc.start_coord + (sc.goal_coord - sc.start_coord) * 0.92f;
            mock_state_.has_live_dk_coord = true;
        }

        mock_state_.buddy = BuddyKong::Cranky;
        mock_state_.bananas = 88;
        mock_state_.hearts = 4;
        mock_state_.max_hearts = 4;
        mock_state_.equipped_item = ShopItem::Squawks;
        mock_state_.item_charges = 5;

        auto& slot = mock_state_.slot;
        slot.slot_index = 1;
        slot.populated = true;
        slot.hard_mode_unlocked = true;
        slot.hard_mode_active = true;
        slot.game_progress = 200;
        slot.banana_coins = 999;
        slot.red_balloons = 99;
        slot.toy_capsules = 108;

        for (size_t i = 0; i < kStageCount; ++i) {
            const auto& meta = kStages[i];
            uint16_t full_puz = meta.puzzle_pieces > 0
                                    ? static_cast<uint16_t>((1u << meta.puzzle_pieces) - 1u)
                                    : 0;
            uint8_t full_kong = meta.has_kong_letters ? 0x0F : 0x00;

            auto& nr = slot.normal_stages[i];
            nr.unlocked = true;
            nr.cleared = true;
            nr.secret_exit_found = meta.has_secret_exit;
            nr.kong_mask = full_kong;
            nr.puzzle_mask = full_puz;
            nr.bonus_cleared = meta.bonus_rooms;
            nr.medal = (i % 3 == 0) ? TimeMedal::ShinyGold : TimeMedal::Gold;
            nr.best_time_cs = static_cast<uint32_t>(meta.ta.gold_sec) * 100u - 245u;

            auto& hr = slot.hard_stages[i];
            hr.unlocked = true;
            hr.cleared = true;
            hr.secret_exit_found = meta.has_secret_exit;
            hr.kong_mask = full_kong;
            hr.puzzle_mask = full_puz;
            hr.bonus_cleared = meta.bonus_rooms;
            hr.medal = nr.medal;
            hr.best_time_cs = nr.best_time_cs;
        }
    }
}

bool MemoryReader::poll(const EdenDsmodHostApi* host, DktfLiveState& out_state) {
    if (mock_profile_ != MockProfile::None) {
        if (!mock_initialized_) {
            init_mock_state(mock_profile_);
            mock_initialized_ = true;
        }
        out_state = mock_state_;
        return true;
    }
    return poll_live_memory(host, out_state);
}

namespace {

bool is_valid_guest_ptr(uint64_t addr) {
    return addr >= 0x10000000ULL && addr < 0x0001000000000000ULL && (addr & 0x3ULL) == 0;
}

template <typename T>
bool read_pod(const EdenDsmodHostApi& host, uint64_t addr, T& out) {
    return dsmod_sdk::ReadGuest<dsmod_sdk::MissingIsMapped::AssumeMapped>(host, addr, &out, sizeof(T));
}

template <typename T>
bool write_pod(const EdenDsmodHostApi& host, uint64_t addr, const T& val) {
    if (!host.write_memory)
        return false;
    if (host.is_mapped && !host.is_mapped(host.userdata, addr, sizeof(T)))
        return false;
    return host.write_memory(host.userdata, addr, &val, sizeof(T)) == EDEN_DSMOD_TRUE;
}

uint64_t abs_diff_u64(uint64_t a, uint64_t b) {
    return a >= b ? (a - b) : (b - a);
}

enum class GameModeKind : uint8_t {
    Unknown = 0,
    FrontEnd = 1,
    WorldMap = 2,
    PrimaryStage = 3,
    HardModeStage = 4,
    TimeAttackStage = 5,
};

struct BuildOffsets {
    const char* name;
    uint64_t graphical_transition_ptr;
    uint64_t audio_listener_pos_off;
    uint64_t player_transform_ptr;
    uint64_t gm_vtable_min;
    uint64_t gm_vtable_max;
    uint64_t vtable_bonus;
    uint64_t vtable_frontend;
    uint64_t vtable_frontend_alt;
    uint64_t vtable_map;
    uint64_t vtable_primary;
    uint64_t vtable_time_attack;
};

static constexpr BuildOffsets kBuildUpdate131072{
    "v131072",
    RudeEngineOffsets::kGraphicalTransitionPtrMainOffset,
    RudeEngineOffsets::kAudioListenerPosMainOffset,
    RudeEngineOffsets::kPlayerTransformPtrMainOffset,
    RudeEngineOffsets::kGameModeVtableMin,
    RudeEngineOffsets::kGameModeVtableMax,
    RudeEngineOffsets::kVtableBonusGameMode,
    RudeEngineOffsets::kVtableFrontEndGameMode,
    RudeEngineOffsets::kVtableFrontEndGameModeAlt,
    RudeEngineOffsets::kVtableMapGameMode,
    RudeEngineOffsets::kVtablePrimaryGameMode,
    RudeEngineOffsets::kVtableTimeAttackGameMode,
};

static constexpr BuildOffsets kBuildBaseV0{
    "v0",
    0x5E52F08ULL,
    RudeEngineOffsets::kAudioListenerPosMainOffsetV0,
    0x5E3F9A0ULL,
    0x019746C0ULL,
    0x01974D00ULL,
    0x01974708ULL,
    0x019747A8ULL,
    0x019747A8ULL,
    0x01974A60ULL,
    0x01974AF8ULL,
    0x01974C60ULL,
};

bool is_base_v0_build_id(const uint8_t build_id[0x20]) {
    return build_id[0] == 0x0Eu && build_id[1] == 0x7Au && build_id[2] == 0x48u && build_id[3] == 0x0Au;
}

GameModeKind classify_game_mode_vptr(const BuildOffsets& bo, uint64_t vptr_off) {
    if (vptr_off < bo.gm_vtable_min || vptr_off > bo.gm_vtable_max) {
        return GameModeKind::Unknown;
    }

    struct Anchor {
        uint64_t off;
        GameModeKind kind;
    };
    const Anchor anchors[] = {
        {bo.vtable_bonus, GameModeKind::HardModeStage},
        {bo.vtable_frontend, GameModeKind::FrontEnd},
        {bo.vtable_frontend_alt, GameModeKind::FrontEnd},
        {bo.vtable_map, GameModeKind::WorldMap},
        {bo.vtable_primary, GameModeKind::PrimaryStage},
        {bo.vtable_time_attack, GameModeKind::TimeAttackStage},
    };

    GameModeKind best_kind = GameModeKind::PrimaryStage;
    uint64_t best_dist = RudeEngineOffsets::kGameModeVtableTolerance + 1;
    for (const auto& a : anchors) {
        const uint64_t d = abs_diff_u64(vptr_off, a.off);
        if (d < best_dist) {
            best_dist = d;
            best_kind = a.kind;
        }
    }
    return best_kind;
}

BuddyKong map_character_to_buddy(int32_t char_type) {
    switch (char_type) {
    case 2:
        return BuddyKong::Diddy;
    case 6:
        return BuddyKong::Dixie;
    case 7:
        return BuddyKong::Cranky;
    default:
        return BuddyKong::SoloDK;
    }
}

ShopItem map_item_type_to_shop_item(int32_t item_type) {
    switch (item_type) {
    case 25:
    case 34:
        return ShopItem::Squawks;
    case 26:
    case 35:
        return ShopItem::CrashGuard;
    case 27:
    case 36:
        return ShopItem::HeartBoost;
    case 28:
    case 29:
    case 37:
    case 38:
        return ShopItem::ExtraBalloon;
    case 30:
    case 39:
        return ShopItem::BananaJuice;
    default:
        return ShopItem::None;
    }
}

TimeMedal compute_medal(const StageMeta& meta, float best_sec) {
    if (best_sec <= 0.0f)
        return TimeMedal::None;
    if (best_sec <= static_cast<float>(meta.ta.shiny_gold_sec))
        return TimeMedal::ShinyGold;
    if (best_sec <= static_cast<float>(meta.ta.gold_sec))
        return TimeMedal::Gold;
    if (best_sec <= static_cast<float>(meta.ta.silver_sec))
        return TimeMedal::Silver;
    if (best_sec <= static_cast<float>(meta.ta.bronze_sec))
        return TimeMedal::Bronze;
    return TimeMedal::None;
}

uint16_t popcount_u32(uint32_t x) {
    uint16_t c = 0;
    while (x) {
        x &= (x - 1u);
        ++c;
    }
    return c;
}

bool is_orthonormal_listener_frame(const float f[12]) {
    for (int i = 0; i < 12; ++i) {
        if (!std::isfinite(f[i]))
            return false;
    }
    if (std::abs(f[0]) > 50000.0f || std::abs(f[1]) > 50000.0f || std::abs(f[2]) > 50000.0f)
        return false;
    auto norm2 = [](const float* v) { return v[0] * v[0] + v[1] * v[1] + v[2] * v[2]; };
    auto dot = [](const float* a, const float* b) { return a[0] * b[0] + a[1] * b[1] + a[2] * b[2]; };
    const float* u = f + 3;
    const float* fwd = f + 6;
    const float* r = f + 9;
    return std::abs(norm2(u) - 1.0f) < 0.05f &&
           std::abs(norm2(fwd) - 1.0f) < 0.05f &&
           std::abs(norm2(r) - 1.0f) < 0.05f &&
           std::abs(dot(u, fwd)) < 0.05f &&
           std::abs(dot(u, r)) < 0.05f &&
           std::abs(dot(fwd, r)) < 0.05f;
}

bool read_audio_listener_xy(const EdenDsmodHostApi& host, uint64_t expected_off,
                            uint64_t& cached_off, float& out_x, float& out_y) {
    // Fast path: verify cached offset
    if (cached_off != 0) {
        float frame[12]{};
        if (dsmod_sdk::ReadGuest<dsmod_sdk::MissingIsMapped::AssumeMapped>(
                host, host.main_base + cached_off, frame, sizeof(frame)) &&
            is_orthonormal_listener_frame(frame)) {
            out_x = frame[0];
            out_y = frame[1];
            return true;
        }
        cached_off = 0;
    }

    // One-time self-calibration: scan +-0x80 bytes around expected_off for the 3 orthonormal basis vectors
    constexpr uint64_t kRadius = 0x80ULL;
    const uint64_t scan_base = (expected_off > kRadius) ? (expected_off - kRadius) : 0ULL;
    constexpr size_t kBufBytes = static_cast<size_t>(kRadius * 2ULL) + 48u;
    uint8_t buf[kBufBytes]{};
    if (!dsmod_sdk::ReadGuest<dsmod_sdk::MissingIsMapped::AssumeMapped>(
            host, host.main_base + scan_base, buf, sizeof(buf))) {
        return false;
    }

    for (size_t off = 0; off + 48u <= sizeof(buf); off += 4u) {
        float frame[12]{};
        std::memcpy(frame, buf + off, sizeof(frame));
        if (is_orthonormal_listener_frame(frame)) {
            cached_off = scan_base + static_cast<uint64_t>(off);
            out_x = frame[0];
            out_y = frame[1];
            return true;
        }
    }
    return false;
}

} // namespace

bool MemoryReader::poll_live_memory(const EdenDsmodHostApi* host, DktfLiveState& out_state) {
    out_state = DktfLiveState{};
    cached_player_state_ptr_ = 0;
    cached_buddy_present_ = false;
    cached_is_funky_mode_ = false;

    auto log_diag = [&](int code, const char* msg) {
        if (last_diag_code_ != code) {
            last_diag_code_ = code;
            if (host && host->log) {
                host->log(host->userdata, EDEN_DSMOD_LOG_INFO, msg);
            }
        }
    };

    if (!host || !host->read_memory || host->main_base == 0) {
        log_diag(1, "DKTF: waiting for host memory/main_base");
        return false;
    }

    // 1. Resolve CGraphicalTransition::spInstance -> CGameStateManager* -> CGameState* -> IGameMode*
    //    Select primary build profile from host->build_id, with automatic fallback between v131072 and Base v0.
    const BuildOffsets* candidates[2] = {&kBuildUpdate131072, &kBuildBaseV0};
    if (is_base_v0_build_id(host->build_id)) {
        candidates[0] = &kBuildBaseV0;
        candidates[1] = &kBuildUpdate131072;
    }

    const BuildOffsets* active_bo = nullptr;
    uint64_t gs_ptr = 0;
    uint64_t gm_vptr_off = 0;
    GameModeKind mode_kind = GameModeKind::Unknown;

    for (const BuildOffsets* bo : candidates) {
        uint64_t gt_ptr = 0;
        if (!read_pod(*host, host->main_base + bo->graphical_transition_ptr, gt_ptr) ||
            !is_valid_guest_ptr(gt_ptr)) {
            continue;
        }
        uint64_t gsm_ptr = 0;
        if (!read_pod(*host, gt_ptr + RudeEngineOffsets::kGameStateManagerOffset, gsm_ptr) ||
            !is_valid_guest_ptr(gsm_ptr)) {
            continue;
        }
        uint64_t cand_gs = 0;
        if (!read_pod(*host, gsm_ptr + RudeEngineOffsets::kGameStateOffset, cand_gs) ||
            !is_valid_guest_ptr(cand_gs)) {
            continue;
        }
        uint64_t gm_ptr = 0;
        if (!read_pod(*host, cand_gs + RudeEngineOffsets::kGameModePtrOffset, gm_ptr) ||
            !is_valid_guest_ptr(gm_ptr)) {
            continue;
        }
        uint64_t gm_vptr = 0;
        if (!read_pod(*host, gm_ptr, gm_vptr) || gm_vptr < host->main_base) {
            continue;
        }
        const uint64_t voff = gm_vptr - host->main_base;
        const GameModeKind mk = classify_game_mode_vptr(*bo, voff);
        if (mk != GameModeKind::Unknown) {
            active_bo = bo;
            gs_ptr = cand_gs;
            gm_vptr_off = voff;
            mode_kind = mk;
            break;
        }
    }

    if (!active_bo) {
        log_diag(2, "DKTF: waiting for CGraphicalTransition/IGameMode chain");
        return false;
    }

    if (mode_kind == GameModeKind::FrontEnd) {
        log_diag(3, "DKTF: on FrontEnd (title/file select); waiting for active save slot");
        out_state.in_save_slot = false;
        was_on_world_map_ = true;
        tracked_stage_idx_ = -1;
        in_bonus_room_ = false;
        bonus_dwell_frames_ = 0;
        live_bonus_cleared_ = 0;
        live_bonus_mask_ = 0;
        active_bonus_idx_ = -1;
        stage_entry_puzzle_mask_ = 0;
        last_inbounds_t_ = 0.0f;
        last_selected_world_ = 1;
        return false;
    }

    // 3. Read CGameState header (0x00..0xC0), active slot (+0x10A4), and Kong/Funky fields (+0x2698..+0x26BD)
    uint8_t gs_hdr[0xC0]{};
    if (!dsmod_sdk::ReadGuest<dsmod_sdk::MissingIsMapped::AssumeMapped>(*host, gs_ptr, gs_hdr, sizeof(gs_hdr))) {
        log_diag(4, "DKTF: failed to read CGameState header");
        return false;
    }

    uint64_t ps_ptr = 0;
    std::memcpy(&ps_ptr, gs_hdr + RudeEngineOffsets::kPlayerStatePtrOffset, sizeof(ps_ptr));
    if (!is_valid_guest_ptr(ps_ptr)) {
        log_diag(5, "DKTF: invalid CPlayerState pointer");
        return false;
    }

    int32_t current_slot = 0;
    read_pod(*host, gs_ptr + RudeEngineOffsets::kCurrentSaveSlotOffset, current_slot);
    if (current_slot < 0 || current_slot > 2) {
        // Slot 3 indicates no active save slot selected yet
        log_diag(6, "DKTF: save slot unselected (slot != 0..2)");
        out_state.in_save_slot = false;
        return false;
    }

    if (last_diag_code_ != 100) {
        char buf[160];
        std::snprintf(buf, sizeof(buf),
                      "DKTF: active save slot %d detected (%s, mode=%u, vptr=+0x%llX)",
                      current_slot, active_bo->name, static_cast<unsigned>(mode_kind),
                      static_cast<unsigned long long>(gm_vptr_off));
        log_diag(100, buf);
    }

    out_state.in_save_slot = true;
    out_state.on_world_map = (mode_kind == GameModeKind::WorldMap);

    auto& slot = out_state.slot;
    slot.slot_index = static_cast<uint8_t>(current_slot);
    slot.populated = true;
    slot.hard_mode_active = (mode_kind == GameModeKind::HardModeStage);

    uint32_t game_progress = 0;
    std::memcpy(&game_progress, gs_hdr + RudeEngineOffsets::kGameProgressOffset, sizeof(game_progress));
    slot.game_progress = static_cast<uint16_t>(std::min<uint32_t>(game_progress, 200u));
    slot.hard_mode_unlocked = (game_progress >= 100u);

    // Active stage UUID -> active_stage_idx & selected_world
    // On the world map, CGameState + 0x04 is the map level itself while +0x34 holds the
    // stage UUID of the map node DK is currently standing on (set by CMapNodeGOC::SetPlayerPresent).
    int stage_idx = -1;
    if (out_state.on_world_map) {
        stage_idx = find_stage_by_guid(gs_hdr + RudeEngineOffsets::kCurrentMapNodeWorldIdOffset);
        if (stage_idx < 0) {
            stage_idx = find_stage_by_guid(gs_hdr + RudeEngineOffsets::kCurrentWorldIdOffset);
        }
    } else {
        stage_idx = find_stage_by_guid(gs_hdr + RudeEngineOffsets::kCurrentWorldIdOffset);
        if (stage_idx < 0) {
            stage_idx = find_stage_by_guid(gs_hdr + RudeEngineOffsets::kCurrentMapNodeWorldIdOffset);
        }
    }
    if (stage_idx >= 0 && stage_idx < static_cast<int>(kStageCount)) {
        out_state.active_stage_idx = stage_idx;
        out_state.selected_world = kStages[stage_idx].world;
        last_selected_world_ = out_state.selected_world;
    } else {
        // Non-playable map node (e.g. Funky's Fly 'n' Buy 1_S..5_S, 6-SHOP, or overhead island view)
        out_state.active_stage_idx = -1;
        out_state.selected_world = last_selected_world_;
    }

    // P1/P2 Kong & Funky Mode
    int32_t p2_kong = 0;
    uint8_t present_mask = 0;
    uint8_t is_funky = 0;
    read_pod(*host, gs_ptr + RudeEngineOffsets::kP2KongOffset, p2_kong);
    read_pod(*host, gs_ptr + RudeEngineOffsets::kPlayerPresentMaskOffset, present_mask);
    read_pod(*host, gs_ptr + RudeEngineOffsets::kIsFunkyModeOffset, is_funky);
    const bool buddy_present = (present_mask & 0x02u) != 0;
    out_state.buddy = buddy_present ? map_character_to_buddy(p2_kong) : BuddyKong::SoloDK;

    cached_player_state_ptr_ = ps_ptr;
    cached_buddy_present_ = buddy_present;
    cached_is_funky_mode_ = (is_funky != 0);

    // 4. Walk CAreaStateVec* (CGameState + 0x0078) to populate all 63 stage records
    uint64_t area_vec_ptr = 0;
    std::memcpy(&area_vec_ptr, gs_hdr + RudeEngineOffsets::kAreaStateVecPtrOffset, sizeof(area_vec_ptr));
    if (is_valid_guest_ptr(area_vec_ptr)) {
        int32_t area_count = 0;
        if (read_pod(*host, area_vec_ptr, area_count) && area_count > 0) {
            const int32_t clamped = std::min<int32_t>(area_count, 128);
            uint8_t rec_buf[RudeEngineOffsets::kAreaStateStride]{};
            for (int32_t i = 0; i < clamped; ++i) {
                const uint64_t elem_addr = area_vec_ptr + 4ULL + static_cast<uint64_t>(i) * RudeEngineOffsets::kAreaStateStride;
                if (!dsmod_sdk::ReadGuest<dsmod_sdk::MissingIsMapped::AssumeMapped>(
                        *host, elem_addr, rec_buf, sizeof(rec_buf))) {
                    break;
                }
                const int st_idx = find_stage_by_guid(rec_buf + RudeEngineOffsets::kAreaStateGuidOffset);
                if (st_idx < 0 || st_idx >= static_cast<int>(kStageCount)) {
                    continue;
                }

                const auto& meta = kStages[st_idx];
                int32_t puz_count = 0;
                float best_time_sec = 0.0f;
                int32_t completion_state = 0;
                uint32_t normal_kong = 0;
                uint32_t hard_kong = 0;
                uint16_t flags = 0;
                std::memcpy(&puz_count, rec_buf + RudeEngineOffsets::kAreaStatePuzzleCountOffset, sizeof(puz_count));
                std::memcpy(&best_time_sec, rec_buf + RudeEngineOffsets::kAreaStateBestTimeOffset, sizeof(best_time_sec));
                std::memcpy(&completion_state, rec_buf + RudeEngineOffsets::kAreaStateCompletionStateOffset, sizeof(completion_state));
                std::memcpy(&normal_kong, rec_buf + RudeEngineOffsets::kAreaStateNormalKongOffset, sizeof(normal_kong));
                std::memcpy(&hard_kong, rec_buf + RudeEngineOffsets::kAreaStateHardKongOffset, sizeof(hard_kong));
                std::memcpy(&flags, rec_buf + RudeEngineOffsets::kAreaStateFlagsOffset, sizeof(flags));
                const uint8_t hard_comp = rec_buf[RudeEngineOffsets::kAreaStateHardKongCompOffset];

                const uint8_t clamped_puz = static_cast<uint8_t>(
                    std::clamp<int32_t>(puz_count, 0, static_cast<int32_t>(meta.puzzle_pieces)));
                uint16_t puz_mask = 0u;
                for (uint8_t pi = 0; pi < clamped_puz; ++pi) {
                    const uint8_t* pguid =
                        rec_buf + RudeEngineOffsets::kAreaStatePuzzleUuidsOffset + static_cast<size_t>(pi) * 16u;
                    const int bit_idx = find_puzzle_piece_index(st_idx, meta.puzzle_pieces, pguid);
                    if (bit_idx >= 0 && bit_idx < 9) {
                        puz_mask |= static_cast<uint16_t>(1u << bit_idx);
                    }
                }
                if (clamped_puz > 0 && puz_mask == 0u) {
                    puz_mask = static_cast<uint16_t>((1u << clamped_puz) - 1u);
                }
                const bool has_time = std::isfinite(best_time_sec) && best_time_sec > 0.0f && best_time_sec < 3600.0f;
                const uint32_t best_cs = has_time ? static_cast<uint32_t>(best_time_sec * 100.0f) : 0u;
                const TimeMedal medal = has_time ? compute_medal(meta, best_time_sec) : TimeMedal::None;

                // Verified from CMapNodeGOC::IsUnlocked (>0), Played (>1), IsCompleted (>2), IsHardCompleted (>=3 && +0xD2 != 0).
                // Note: CAreaState + 0xD0 has bit 13 (0x2000) set by default in the constructor, so it must NOT be used as a cleared flag.
                const bool is_unlocked = (completion_state >= 1);
                const bool is_cleared = (completion_state >= 3);
                const bool is_hard_cleared = (completion_state >= 3 && hard_comp != 0);

                // CAreaState + 0xD0 bit 1 (0x0002) = Normal KONG medal (all 4 letters banked on stage clear),
                // bit 2 (0x0004) = Hard KONG medal (verified from CMenuIOWin::GetIslandSummaryEntry).
                const uint8_t banked_normal_kong = !meta.has_kong_letters
                    ? 0x00u
                    : (((flags & 0x0002u) != 0u) ? 0x0Fu : static_cast<uint8_t>(normal_kong & 0x0Fu));
                const uint8_t banked_hard_kong = !meta.has_kong_letters
                    ? 0x00u
                    : (((flags & 0x0004u) != 0u) ? 0x0Fu : static_cast<uint8_t>(hard_kong & 0x0Fu));

                auto& nr = slot.normal_stages[st_idx];
                nr.unlocked = is_unlocked;
                nr.cleared = is_cleared;
                nr.kong_mask = banked_normal_kong;
                nr.puzzle_mask = puz_mask;
                nr.medal = medal;
                nr.best_time_cs = best_cs;

                auto& hr = slot.hard_stages[st_idx];
                hr.unlocked = slot.hard_mode_unlocked && is_unlocked;
                hr.cleared = is_hard_cleared;
                hr.kong_mask = banked_hard_kong;
                hr.puzzle_mask = puz_mask;
                hr.medal = medal;
                hr.best_time_cs = best_cs;
            }

            // Derive secret_exit_found for each branching stage by checking whether its
            // target secret stage(s) (e.g. "1-A" or "3-A, 3-B") are unlocked/cleared in CAreaStateVec.
            for (size_t i = 0; i < kStageCount; ++i) {
                const auto& meta = kStages[i];
                if (meta.has_secret_exit && meta.secret_unlocks && meta.secret_unlocks[0] != '\0') {
                    bool found = false;
                    const char* p = meta.secret_unlocks;
                    while (*p) {
                        while (*p == ' ' || *p == ',')
                            ++p;
                        if (!*p)
                            break;
                        char tok[16]{};
                        size_t tlen = 0;
                        while (*p && *p != ',' && *p != ' ' && tlen + 1 < sizeof(tok)) {
                            tok[tlen++] = *p++;
                        }
                        const int target_idx = find_stage_index(tok);
                        if (target_idx >= 0 && target_idx < static_cast<int>(kStageCount)) {
                            if (slot.normal_stages[target_idx].unlocked ||
                                slot.normal_stages[target_idx].cleared) {
                                found = true;
                            }
                        }
                    }
                    if (found) {
                        slot.normal_stages[i].secret_exit_found = true;
                        slot.hard_stages[i].secret_exit_found = true;
                    }
                }
            }
        }
    }

    // 5. Read CPlayerState live SInventory, capacities, figurines, and P1 equipped inventory
    uint8_t ps_live[0xB4]{};
    if (dsmod_sdk::ReadGuest<dsmod_sdk::MissingIsMapped::AssumeMapped>(*host, ps_ptr, ps_live, sizeof(ps_live))) {
        auto rd_i32 = [&](uint64_t off) -> int32_t {
            int32_t v = 0;
            std::memcpy(&v, ps_live + off, sizeof(v));
            return v;
        };

        out_state.bananas = out_state.on_world_map
                                ? 0
                                : static_cast<uint8_t>(std::clamp<int32_t>(rd_i32(RudeEngineOffsets::kBananasOffset), 0, 99));
        slot.banana_coins = static_cast<uint16_t>(std::clamp<int32_t>(rd_i32(RudeEngineOffsets::kBananaCoinsOffset), 0, 999));
        slot.red_balloons = static_cast<uint8_t>(std::clamp<int32_t>(rd_i32(RudeEngineOffsets::kRedBalloonsOffset), 0, 99));

        const int32_t hp_p1 = std::clamp<int32_t>(rd_i32(RudeEngineOffsets::kHitPointP1Offset), 0, 5);
        const int32_t hp_p2 = buddy_present ? std::clamp<int32_t>(rd_i32(RudeEngineOffsets::kHitPointP2Offset), 0, 5) : 0;
        const int32_t sh_p1 = std::clamp<int32_t>(rd_i32(RudeEngineOffsets::kShieldHpP1Offset), 0, 2);
        out_state.hearts = static_cast<uint8_t>(std::clamp<int32_t>(hp_p1 + hp_p2 + sh_p1, 0, 6));

        int32_t cap_p1 = 2;
        int32_t cap_p2 = 0;
        int32_t puz_total = 0;
        read_pod(*host, ps_ptr + RudeEngineOffsets::kCapHitPointP1Offset, cap_p1);
        if (buddy_present) {
            read_pod(*host, ps_ptr + RudeEngineOffsets::kCapHitPointP2Offset, cap_p2);
        }
        read_pod(*host, ps_ptr + RudeEngineOffsets::kCapPuzzleOffset, puz_total);
        out_state.max_hearts = static_cast<uint8_t>(
            std::clamp<int32_t>(std::max<int32_t>(1, cap_p1) + std::max<int32_t>(0, cap_p2), 1, 6));

        // Live K-O-N-G in current run (in-stage only; on the world map, show banked stage state)
        if (!out_state.on_world_map) {
            uint8_t live_kong = 0;
            if (rd_i32(RudeEngineOffsets::kLiveKongKOffset) > 0) live_kong |= 0x01u;
            if (rd_i32(RudeEngineOffsets::kLiveKongOOffset) > 0) live_kong |= 0x02u;
            if (rd_i32(RudeEngineOffsets::kLiveKongNOffset) > 0) live_kong |= 0x04u;
            if (rd_i32(RudeEngineOffsets::kLiveKongGOffset) > 0) live_kong |= 0x08u;
            out_state.live_kong_mask = live_kong;
        } else {
            out_state.live_kong_mask = 0;
        }
        (void)puz_total;

        // P1 Equipped Level Inventory (reserved_vector<EItemType, 5> at +0x328)
        int32_t eq_buf[6]{};
        if (dsmod_sdk::ReadGuest<dsmod_sdk::MissingIsMapped::AssumeMapped>(
                *host, ps_ptr + RudeEngineOffsets::kP1SelectedInvOffset, eq_buf, sizeof(eq_buf))) {
            const int32_t eq_cnt = std::clamp<int32_t>(eq_buf[0], 0, 5);
            for (int32_t i = 0; i < eq_cnt; ++i) {
                const int32_t item_type = eq_buf[1 + i];
                const ShopItem mapped = map_item_type_to_shop_item(item_type);
                if (mapped != ShopItem::None) {
                    out_state.equipped_item = mapped;
                    int32_t charges = 0;
                    if (item_type >= 25 && item_type <= 33) {
                        charges = rd_i32(RudeEngineOffsets::kShopStartOffset + static_cast<uint64_t>(item_type - 25) * 4ULL);
                    } else if (item_type >= 34 && item_type <= 42) {
                        charges = rd_i32(RudeEngineOffsets::kFunkyShopStartOffset + static_cast<uint64_t>(item_type - 34) * 4ULL);
                    }
                    out_state.item_charges = static_cast<uint8_t>(std::clamp<int32_t>(charges, 0, 99));
                    break;
                }
            }
        }
    }

    // Figurine (Toy Capsule) bitset popcount (+0x310 count, +0x320 u32* bits)
    uint32_t fig_bits_cnt = 0;
    uint64_t fig_bits_ptr = 0;
    if (read_pod(*host, ps_ptr + RudeEngineOffsets::kFigurineCountOffset, fig_bits_cnt) &&
        read_pod(*host, ps_ptr + RudeEngineOffsets::kFigurineBitsPtrOffset, fig_bits_ptr) &&
        fig_bits_cnt > 0 && fig_bits_cnt <= 256 && is_valid_guest_ptr(fig_bits_ptr)) {
        const uint32_t word_cnt = (fig_bits_cnt + 31u) / 32u;
        uint32_t words[8]{};
        if (dsmod_sdk::ReadGuest<dsmod_sdk::MissingIsMapped::AssumeMapped>(
                *host, fig_bits_ptr, words, static_cast<size_t>(word_cnt) * sizeof(uint32_t))) {
            uint16_t total = 0;
            for (uint32_t w = 0; w < word_cnt; ++w) {
                total = static_cast<uint16_t>(total + popcount_u32(words[w]));
            }
            slot.toy_capsules = std::min<uint16_t>(108u, total);
        }
    }

    // 6. Exact per-piece Banked (Gold) vs Live-Run (Green) Puzzle Piece split via CAreaState CGuids
    if (out_state.on_world_map || out_state.active_stage_idx < 0 ||
        out_state.active_stage_idx >= static_cast<int>(kStageCount)) {
        was_on_world_map_ = true;
        tracked_stage_idx_ = -1;
        in_bonus_room_ = false;
        bonus_dwell_frames_ = 0;
        live_bonus_cleared_ = 0;
        live_bonus_mask_ = 0;
        active_bonus_idx_ = -1;
        stage_entry_puzzle_mask_ = 0;
        out_state.live_puzzle_mask = 0;
    } else {
        const int st_idx = out_state.active_stage_idx;
        const auto& meta = kStages[st_idx];
        uint16_t active_puz_mask = slot.normal_stages[st_idx].puzzle_mask;

        // Read active CAreaState* ([CGameState + 0x90]) directly so newly collected pieces appear immediately
        uint64_t cur_area_ptr = 0;
        std::memcpy(&cur_area_ptr, gs_hdr + RudeEngineOffsets::kActiveAreaStatePtrOffset, sizeof(cur_area_ptr));
        if (is_valid_guest_ptr(cur_area_ptr)) {
            uint8_t active_rec[RudeEngineOffsets::kAreaStateStride]{};
            if (dsmod_sdk::ReadGuest<dsmod_sdk::MissingIsMapped::AssumeMapped>(
                    *host, cur_area_ptr, active_rec, sizeof(active_rec))) {
                int32_t puz_cnt = 0;
                std::memcpy(&puz_cnt, active_rec + RudeEngineOffsets::kAreaStatePuzzleCountOffset, sizeof(puz_cnt));
                const uint8_t clamped_puz = static_cast<uint8_t>(
                    std::clamp<int32_t>(puz_cnt, 0, static_cast<int32_t>(meta.puzzle_pieces)));
                uint16_t mask = 0u;
                for (uint8_t pi = 0; pi < clamped_puz; ++pi) {
                    const uint8_t* pguid =
                        active_rec + RudeEngineOffsets::kAreaStatePuzzleUuidsOffset + static_cast<size_t>(pi) * 16u;
                    const int bit_idx = find_puzzle_piece_index(st_idx, meta.puzzle_pieces, pguid);
                    if (bit_idx >= 0 && bit_idx < 9) {
                        mask |= static_cast<uint16_t>(1u << bit_idx);
                    }
                }
                if (mask != 0u || clamped_puz == 0) {
                    active_puz_mask = mask;
                }
            }
        }

        if (was_on_world_map_ || tracked_stage_idx_ != st_idx) {
            // Snapshot banked pieces on stage entry so only newly grabbed pieces turn green
            stage_entry_puzzle_mask_ = active_puz_mask;
            tracked_stage_idx_ = st_idx;
            was_on_world_map_ = false;
            in_bonus_room_ = false;
            bonus_dwell_frames_ = 0;
            live_bonus_cleared_ = 0;
            live_bonus_mask_ = 0;
            active_bonus_idx_ = -1;
            last_inbounds_t_ = 0.0f;
        }
        const uint16_t banked_mask = static_cast<uint16_t>(active_puz_mask & stage_entry_puzzle_mask_);
        const uint16_t live_new_mask = static_cast<uint16_t>(active_puz_mask & ~stage_entry_puzzle_mask_);
        slot.normal_stages[st_idx].puzzle_mask = banked_mask;
        slot.hard_stages[st_idx].puzzle_mask = banked_mask;
        out_state.live_puzzle_mask = live_new_mask;
    }

    // 7. Read live DK world X/Y when in-stage:
    //    Primary: static .bss CAudioManager::mListenerPosition (zero heap pointers, updated every frame by CCameraManager::UpdateAudioListener)
    //    Fallback: legacy CMemoryPooled slab [main + player_transform_ptr] -> +0xFCC / +0xFDC
    if (!out_state.on_world_map) {
        float dk_x = 0.0f;
        float dk_y = 0.0f;
        bool got_xy = read_audio_listener_xy(*host, active_bo->audio_listener_pos_off,
                                             cached_listener_pos_off_, dk_x, dk_y);
        if (!got_xy) {
            uint64_t xform_ptr = 0;
            if (read_pod(*host, host->main_base + active_bo->player_transform_ptr, xform_ptr) &&
                is_valid_guest_ptr(xform_ptr)) {
                const bool gx = read_pod(*host, xform_ptr + RudeEngineOffsets::kDkWorldXOffset, dk_x);
                const bool gy = read_pod(*host, xform_ptr + RudeEngineOffsets::kDkWorldYOffset, dk_y);
                got_xy = gx && std::isfinite(dk_x) && (!gy || std::isfinite(dk_y));
            }
        }
        if (got_xy && std::isfinite(dk_x)) {
            const int st_idx = out_state.active_stage_idx;
            const bool vert = (st_idx >= 0 && st_idx < static_cast<int>(kStageCount))
                                  ? kStageCoords[st_idx].vertical_axis
                                  : false;
            out_state.dk_world_coord = (vert && std::isfinite(dk_y)) ? dk_y : dk_x;
            out_state.has_live_dk_coord = true;

            // Track Bonus Room entry/exit using the dedicated off-map Bonus Room box
            // (X in [-150,-50], Y in [-250,-70]). Require >= 8 consecutive polls inside
            // the box so loading-screen/intro camera transitions never false-trigger 1/2 or 2/2.
            if (st_idx >= 0 && st_idx < static_cast<int>(kStageCount)) {
                const auto& sc = kStageCoords[st_idx];
                const float span = sc.goal_coord - sc.start_coord;
                if (std::abs(span) > 1.0f) {
                    const float raw_t = (out_state.dk_world_coord - sc.start_coord) / span;
                    const bool in_bonus_box =
                        (kStages[st_idx].bonus_rooms > 0) &&
                        (dk_x >= -150.0f && dk_x <= -50.0f && dk_y >= -250.0f && dk_y <= -70.0f);
                    if (in_bonus_box) {
                        if (bonus_dwell_frames_ < 255)
                            ++bonus_dwell_frames_;
                        if (bonus_dwell_frames_ >= 8)
                            in_bonus_room_ = true;
                    } else {
                        if (in_bonus_room_) {
                            if (active_bonus_idx_ >= 0 && active_bonus_idx_ < 3) {
                                live_bonus_mask_ |= static_cast<uint8_t>(1u << active_bonus_idx_);
                                live_bonus_cleared_ = static_cast<uint8_t>(
                                    std::min<int>(popcount_u32(live_bonus_mask_), kStages[st_idx].bonus_rooms));
                            } else if (live_bonus_cleared_ < kStages[st_idx].bonus_rooms) {
                                ++live_bonus_cleared_;
                            }
                        }
                        in_bonus_room_ = false;
                        bonus_dwell_frames_ = 0;
                        active_bonus_idx_ = -1;
                    }
                    out_state.in_bonus_room = in_bonus_room_;
                    if (!in_bonus_box && !in_bonus_room_) {
                        last_inbounds_t_ = std::clamp(raw_t, 0.0f, 1.0f);
                        out_state.active_bonus_idx = -1;
                    } else if (in_bonus_room_) {
                        float snap_t = last_inbounds_t_;
                        int8_t best_bi = -1;
                        if (sc.bonus_count > 0) {
                            float best_dist = 1e9f;
                            for (uint8_t bi = 0; bi < sc.bonus_count && bi < 3; ++bi) {
                                const float d = std::abs(sc.bonus_t[bi] - last_inbounds_t_);
                                if (d < best_dist) {
                                    best_dist = d;
                                    best_bi = static_cast<int8_t>(bi);
                                }
                            }
                            if (best_bi >= 0) {
                                snap_t = sc.bonus_t[best_bi];
                            }
                        }
                        active_bonus_idx_ = best_bi;
                        out_state.active_bonus_idx = best_bi;
                        out_state.dk_world_coord = sc.start_coord + snap_t * span;
                    }
                }
                out_state.live_bonus_cleared = live_bonus_cleared_;
                out_state.live_bonus_mask = live_bonus_mask_;
            }
        }
    }

    return true;
}

void MemoryReader::apply_cheats(const EdenDsmodHostApi* host, const DktfCheats& cheats, DktfLiveState& state) {
    if (!state.in_save_slot)
        return;

    if (mock_profile_ != MockProfile::None) {
        if (cheats.infinite_hearts) {
            state.hearts = state.max_hearts;
        }
        if (cheats.infinite_balloons) {
            state.slot.red_balloons = 99;
        }
        if (cheats.infinite_banana_coins) {
            state.slot.banana_coins = 999;
        }
        if (cheats.infinite_banana_juice && state.equipped_item == ShopItem::BananaJuice) {
            state.item_charges = 9;
        }
        return;
    }

    // Live write hooks (RUDE engine) — strictly gated on in_save_slot and valid CPlayerState*
    if (!host || !host->write_memory || !is_valid_guest_ptr(cached_player_state_ptr_)) {
        return;
    }
    const uint64_t ps_ptr = cached_player_state_ptr_;

    if (cheats.infinite_hearts) {
        // Never overwrite HitPoint when DK is already dead (cur_hp_p1 <= 0 from pit/crush);
        // writing > 0 mid-death-state prevents CPlayerModuleHealth/CPlayerRespawnGOC from respawning.
        int32_t cur_hp_p1 = 0;
        if (read_pod(*host, ps_ptr + RudeEngineOffsets::kHitPointP1Offset, cur_hp_p1) && cur_hp_p1 > 0) {
            int32_t cap_p1 = 2;
            if (read_pod(*host, ps_ptr + RudeEngineOffsets::kCapHitPointP1Offset, cap_p1) &&
                cap_p1 > 0 && cap_p1 <= 5 && cur_hp_p1 < cap_p1) {
                write_pod(*host, ps_ptr + RudeEngineOffsets::kHitPointP1Offset, cap_p1);
            }
            if (cached_buddy_present_) {
                int32_t cur_hp_p2 = 0;
                int32_t cap_p2 = 2;
                if (read_pod(*host, ps_ptr + RudeEngineOffsets::kHitPointP2Offset, cur_hp_p2) &&
                    read_pod(*host, ps_ptr + RudeEngineOffsets::kCapHitPointP2Offset, cap_p2) &&
                    cap_p2 > 0 && cap_p2 <= 5 && cur_hp_p2 < cap_p2) {
                    write_pod(*host, ps_ptr + RudeEngineOffsets::kHitPointP2Offset, cap_p2);
                }
            }
            state.hearts = state.max_hearts;
        }
    }

    if (cheats.infinite_balloons) {
        const int32_t max_balloons = 99;
        write_pod(*host, ps_ptr + RudeEngineOffsets::kRedBalloonsOffset, max_balloons);
        state.slot.red_balloons = 99;
    }

    if (cheats.infinite_banana_coins) {
        const int32_t max_coins = 999;
        write_pod(*host, ps_ptr + RudeEngineOffsets::kBananaCoinsOffset, max_coins);
        state.slot.banana_coins = 999;
    }

    if (cheats.infinite_banana_juice) {
        const int32_t full_sca = 100;
        write_pod(*host, ps_ptr + RudeEngineOffsets::kScaMeterOffset, full_sca);
        if (state.equipped_item == ShopItem::BananaJuice) {
            // Item 30 = Shop_BananaJuice (+0x07C), Item 39 = FunkyModeShop_BananaJuice (+0x0A0)
            const uint64_t bj_off = cached_is_funky_mode_
                                        ? (RudeEngineOffsets::kFunkyShopStartOffset + 5ULL * 4ULL)
                                        : (RudeEngineOffsets::kShopStartOffset + 5ULL * 4ULL);
            const int32_t bj_charges = 9;
            write_pod(*host, ps_ptr + bj_off, bj_charges);
            state.item_charges = 9;
        }
    }

    if (cheats.infinite_vehicle_shield) {
        int32_t veh_hp = 0;
        if (read_pod(*host, ps_ptr + RudeEngineOffsets::kVehicleHealthOffset, veh_hp) && veh_hp > 0 && veh_hp < 2) {
            const int32_t max_veh = 2;
            write_pod(*host, ps_ptr + RudeEngineOffsets::kVehicleHealthOffset, max_veh);
        }
        int32_t cg_hp = 0;
        if (read_pod(*host, ps_ptr + RudeEngineOffsets::kCrashGuardHpOffset, cg_hp) && cg_hp > 0 && cg_hp < 2) {
            const int32_t max_cg = 2;
            write_pod(*host, ps_ptr + RudeEngineOffsets::kCrashGuardHpOffset, max_cg);
        }
    }
}

} // namespace dktf
