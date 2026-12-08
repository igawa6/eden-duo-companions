// SPDX-FileCopyrightText: Copyright 2026 Eden DSMod fork
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "core/mods/dsmod_module_abi.h"
#include "hades2_sjson.h"

#include <cstdint>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <vector>

namespace Hades2 {

struct DuoRequirement {
    std::string id;
    std::vector<std::vector<std::string>> sets;
};

struct CodexItem {
    std::string id;
    std::string title;
    std::string desc;
    std::string category;
    std::string icon;
};

class Reader {
public:
    explicit Reader(std::uint64_t lua_state_offset) : lua_state_offset_(lua_state_offset) {}

    void Sample(const EdenDsmodHostApi& host);
    bool HandleAction(const char* action, std::int64_t argument);
    const std::string& ActiveLanguage() const { return active_lang_; }

private:
    void PublishAnimState(const EdenDsmodHostApi& host);
    void PublishUiStrings(const EdenDsmodHostApi& host);
    const char* Tr(const char* fr, const char* en) const {
        return active_lang_.starts_with("fr") ? fr : en;
    }
    void DetectLanguage(const EdenDsmodHostApi& host);
    void EnsureStaticData(const EdenDsmodHostApi& host);
    void SampleRun(const EdenDsmodHostApi& host);
    void SampleBoonsAndDuos(const EdenDsmodHostApi& host);
    void SampleStuff(const EdenDsmodHostApi& host);
    void SampleRelations(const EdenDsmodHostApi& host);
    void SampleCodex(const EdenDsmodHostApi& host);
    void SampleArcana(const EdenDsmodHostApi& host);
    void SampleArmory(const EdenDsmodHostApi& host);
    void SampleFates(const EdenDsmodHostApi& host);
    void SamplePath(const EdenDsmodHostApi& host);
    void SampleCauldronAndMarket(const EdenDsmodHostApi& host);
    void SampleVowsPinsRecords(const EdenDsmodHostApi& host);
    void SampleUpgradeChoice(const EdenDsmodHostApi& host);
    void SampleBridge(const EdenDsmodHostApi& host);

    std::uint64_t lua_state_offset_ = 0;
    std::uint64_t cached_lua_state_ = 0;
    std::uint64_t cached_globals_ = 0;
    std::uint64_t cached_current_run_ = 0;
    std::uint64_t cached_game_state_ = 0;
    bool logged_once_ = false;
    bool logged_live_ = false;

    SjsonCatalog catalog_;
    std::string active_lang_ = "en";
    bool duo_reqs_loaded_ = false;
    std::vector<DuoRequirement> duo_reqs_;
    std::unordered_set<std::string> duo_ready_gods_;
    std::unordered_set<std::string> owned_traits_cache_;
    bool codex_index_built_ = false;
    bool codex_portraits_loaded_ = false;
    std::vector<CodexItem> codex_items_;
    std::unordered_map<std::string, std::string> codex_portraits_;

    // Interactive UI state (controlled via on_action)
    int codex_cat_ = 0;
    int codex_page_ = 0;
    int codex_sel_ = 0;
    int boons_page_ = 0;
    int boons_sel_ = 0;
    int duo_sel_ = 0;
    int duo_sel_near_ = 0;
    int rel_page_ = 0;
    int inv_cat_ = 0;
    int inv_page_ = 0;
    int arcana_page_ = 0;
    int arcana_sel_ = 0;
    int weapons_sel_ = 0;
    int weapon_aspect_sel_ = 0;
    int familiars_sel_ = 0;
    int familiar_upg_sel_ = 0;
    int keepsake_sel_ = 0;
    int incant_sel_ = 0;
    int broker_cat_ = 0;
    int broker_sel_ = 0;
    int mailbox_sel_ = 0;
    int fates_sel_ = 0;
    std::uint32_t tick_counter_ = 0;
    bool force_resample_ = false;

    // Safe RomFS Lua Bridge mailbox state (HadesII-DSMod-Bridge)
    int visible_seed_ids_[10]{};
    int visible_keepsake_ids_[33]{};
    int visible_incant_ids_[40]{};
    int visible_broker_ids_[20]{};
    int visible_mailbox_ids_[10]{};
    int selected_arcana_id_ = 0;
    int pending_bridge_cmd_ = 0;
    int pending_bridge_arg1_ = 0;
    int pending_bridge_arg2_ = 0;
    double last_bridge_ack_ = 0.0;
    int last_bridge_status_ = 0;

    // Cached snapshot of slow-sampled pages (replayed at 60 Hz because the runtime clears
    // the publish snapshot every tick).
    std::vector<std::pair<std::string, std::int64_t>> cached_i64s_;
    std::vector<std::pair<std::string, std::string>> cached_texts_;
};

} // namespace Hades2
