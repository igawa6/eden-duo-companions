// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "core/mods/dsmod_module_abi.h"
#include "hades1_lua.h"
#include "hades1_sjson.h"

#include <atomic>
#include <cstdint>
#include <initializer_list>
#include <optional>
#include <string>
#include <string_view>
#include <unordered_map>
#include <unordered_set>
#include <utility>
#include <vector>

namespace Hades1 {

/// A Duo or Legendary boon from LootData[god].LinkedUpgrades: each set needs one owned trait.
struct LinkedUpgrade {
    std::string trait;
    std::vector<std::string> gods;                // e.g. "ZeusUpgrade"; two gods = Duo
    std::vector<std::vector<std::string>> sets;   // OneOf = one set, OneFromEachSet = several
    bool duo = false;                             // TraitData InheritFrom SynergyTrait; else Legendary
};

/// Snapshot of the values published to the manifest (the runtime clears them every tick).
struct Snapshot {
    std::vector<std::pair<std::string, std::int64_t>> ints;
    std::vector<std::pair<std::string, std::string>> texts;
    void I(std::string k, std::int64_t v) { ints.emplace_back(std::move(k), v); }
    void T(std::string k, std::string v) { texts.emplace_back(std::move(k), std::move(v)); }
};

/// Read-only Hades (2020) state reader over the game's Lua 5.2 globals.
class Reader {
public:
    Reader(std::uint64_t lua_state_offset, std::uint64_t lang_offset, const char* build_label)
        : lua_state_offset_(lua_state_offset), lang_offset_(lang_offset), build_label_(build_label) {}

    void Sample(const EdenDsmodHostApi& host);

    /// Tap actions (any thread): "detail" opens the detail of item `arg` (kind * 100 + row, see
    /// Detail), "detail_close" closes it.
    bool HandleAction(std::string_view action, std::int64_t arg);

    /// A trait's description with its live values (from `table`, a trait table holding the
    /// TooltipData fields, then `def` = TraitData[name]); stat lines left unresolved are dropped.
    /// Needs the texts loaded (one Sample). Public for the test.
    /// `held`: a trait the hero has, whose current value beats what a boon menu left behind.
    std::string Describe(const EdenDsmodHostApi& host, const std::string& name, std::uint64_t table,
                         std::uint64_t def, bool held = false);

    /// Detail kinds (the action argument's hundreds).
    enum Detail : int {
        kNone = 0, kBoon = 1, kOffer = 2, kDuo = 3, kChoiceLink = 4, kWeapon = 5, kKeepsake = 6,
        kCompanion = 7, kDoor = 8, kResource = 9, kPact = 10,
    };

    /// Pure logic, exposed for the test: owned-set progress of one linked upgrade.
    static int SetsMet(const LinkedUpgrade& u, const std::unordered_set<std::string>& owned);
    /// The linked upgrade that taking `pick` would complete, or nullptr.
    static const LinkedUpgrade* Unlocks(const std::vector<LinkedUpgrade>& linked,
                                        const std::unordered_set<std::string>& owned,
                                        const std::string& pick);

private:
    struct TraitInfo {
        std::string icon; // TraitData[name].Icon, an animation name in GUIAnimations.sjson
        std::string god;  // TraitData[name].God, e.g. "Zeus"
        bool not_boon = false; // keepsake, companion or weapon aspect: shown elsewhere
    };

    void Rebuild(const EdenDsmodHostApi& host, Snapshot& s);
    void SampleStart(const EdenDsmodHostApi& host, Snapshot& s, bool lua_found);
    void SampleRun(const EdenDsmodHostApi& host, Snapshot& s, bool in_house);
    void SampleDoors(const EdenDsmodHostApi& host, Snapshot& s);
    void SampleBoons(const EdenDsmodHostApi& host, Snapshot& s);
    void SampleChoice(const EdenDsmodHostApi& host, Snapshot& s);
    void SampleLinked(Snapshot& s, const char* prefix, const std::string& only_god);
    void SampleDetail(const EdenDsmodHostApi& host, Snapshot& s);
    void LinkedDetail(Snapshot& s, const LinkedUpgrade& u);
    std::string Resolve(const EdenDsmodHostApi& host, std::uint64_t table, std::uint64_t def,
                        std::string_view key, int depth, bool held);
    std::string ExtractValue(const EdenDsmodHostApi& host, std::uint64_t table, std::uint64_t def, int n);
    std::string Num(double v) const;
    std::uint64_t HeroTrait(const EdenDsmodHostApi& host, const std::string& name);
    void LoadLinkedUpgrades(const EdenDsmodHostApi& host);
    const TraitInfo& Trait(const EdenDsmodHostApi& host, const std::string& name);
    std::string Name(const std::string& id) const;
    std::string U(const char* key) const; // UI string in the game's language
    void DetectLanguage(const EdenDsmodHostApi& host, Snapshot& s);
    // Lua table lookups by string key; big tables use the Lua 5.2 hash (see Get).
    std::optional<Hades1::LuaReader::TValue> Get(const EdenDsmodHostApi& host, std::uint64_t table,
                                                 std::string_view key);
    std::optional<Hades1::LuaReader::TValue> Path(const EdenDsmodHostApi& host, std::uint64_t table,
                                                  std::initializer_list<std::string_view> keys);

    std::uint64_t lua_state_offset_;
    std::uint64_t lang_offset_; // engine "Language" config option, a std::string
    int lang_idx_ = 0;          // index in kUiLangs (0 = en)
    std::string lang_code_ = "?";
    int codex_start_ = -1;      // start page: first Codex entry shown
    std::unordered_map<std::string, std::string> ui_;
    const char* build_label_;
    std::uint64_t L_ = 0, globals_ = 0, run_ = 0, game_state_ = 0, hero_ = 0;
    std::uint32_t tick_ = 0;
    std::uint32_t seed_ = 0;
    int seed_state_ = 0; // 1 once a lookup in a big table proved the string hash seed

    Hades1::SjsonCatalog catalog_;
    std::vector<LinkedUpgrade> linked_;
    std::unordered_map<std::string, TraitInfo> traits_; // per Lua state
    std::unordered_set<std::string> owned_;
    Snapshot cache_;

    // What the published rows came from, so a tap on row i can be detailed.
    struct ItemSrc {
        std::string name;        // trait / reward / text id
        std::uint64_t table = 0; // its live Lua table, if any
        std::string title, sub, icon, frame, god_icon, extra;
    };
    std::vector<ItemSrc> boon_src_, offer_src_, door_src_;
    std::vector<const LinkedUpgrade*> duo_src_, choice_src_;
    ItemSrc weapon_src_, keepsake_src_, companion_src_;
    std::atomic<int> detail_{0};
    std::int64_t last_mode_ = -1;
};

} // namespace Hades1
