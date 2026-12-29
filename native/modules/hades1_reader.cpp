// SPDX-License-Identifier: GPL-3.0-or-later

#include "hades1_reader.h"

#include <algorithm>
#include <chrono>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <iterator>
#include <optional>

namespace Hades1 {
namespace {

using Hades1::LuaReader;
using TV = LuaReader::TValue;

#include "hades1_ui.inc" // kUiLangs, kUi: generated with the manifest
constexpr const char* kRomfsRoot = "Content/";
constexpr int kMaxRows = 40;
constexpr const char* kTex = "module:hades:tex:"; // Hades1::ArtProvider serves the game's art

constexpr const char* kMeleeWeapons[]{"SwordWeapon", "SpearWeapon", "ShieldWeapon",
                                      "BowWeapon",   "FistWeapon",  "GunWeapon"};

constexpr std::pair<const char*, const char*> kResources[]{
    {"MetaPoints", "res.darkness"},  {"Gems", "res.gems"},           {"LockKeys", "res.keys"},
    {"GiftPoints", "res.nectar"},    {"SuperLockKeys", "res.titan"}, {"SuperGems", "res.diamonds"},
    {"SuperGiftPoints", "res.ambrosia"}};

// Door rewards (Room.ChosenRewardType) the game has no text for: their UI string. The others use
// the game's own text, whose id is the reward type; the icon is its "<type>Preview" animation.
constexpr std::pair<const char*, const char*> kRewardUi[]{
    {"Shop", "shop"}, {"Devotion", "devotion"}, {"RoomRewardHealDrop", "heal"}};

// Start page: Codex characters (CodexData.lua: entry = name/epithet id, its first text, portrait).
// Persephone is left out: her entry spoils the story.
struct CodexEntry {
    const char* name_id;
    const char* text_id;
    const char* portrait;
};
constexpr CodexEntry kCodex[]{
    {"PlayerUnit", "CodexData_0000", "Codex_Portrait_Zagreus"},
    {"NPC_Hades_01", "CodexData_Hades_01", "Codex_Portrait_Hades"},
    {"NPC_Nyx_01", "CodexData_0011", "Codex_Portrait_Nyx"},
    {"NPC_Charon_01", "CodexData_0029", "Codex_Portrait_Charon"},
    {"NPC_Hypnos_01", "CodexData_0014", "Codex_Portrait_Hypnos"},
    {"NPC_Thanatos_01", "CodexData_Thanatos_01", "Codex_Portrait_Thanatos"},
    {"NPC_FurySister_01", "CodexData_Megaera_01", "Codex_Portrait_Megaera"},
    {"Harpy2", "CodexData_0023", "Codex_Portrait_Alecto"},
    {"Harpy3", "CodexData_Tisiphone_01", "Codex_Portrait_Tisiphone"},
    {"TrialUpgrade", "CodexData_0032", "Codex_Portrait_Chaos"},
    {"ZeusUpgrade", "CodexData_0128", "Codex_Portrait_Zeus"},
    {"PoseidonUpgrade", "CodexData_0131", "Codex_Portrait_Poseidon"},
    {"AthenaUpgrade", "CodexData_0134", "Codex_Portrait_Athena"},
    {"AphroditeUpgrade", "CodexData_0140", "Codex_Portrait_Aphrodite"},
    {"ArtemisUpgrade", "CodexData_0143", "Codex_Portrait_Artemis"},
    {"AresUpgrade", "CodexData_0137", "Codex_Portrait_Ares"},
    {"DionysusUpgrade", "CodexData_0146", "Codex_Portrait_Dionysus"},
    {"HermesUpgrade", "CodexData_0149", "Codex_Portrait_Hermes"},
    {"DemeterUpgrade", "CodexData_Demeter_01", "Codex_Portrait_Demeter"},
    {"NPC_Achilles_01", "CodexData_0038", "Codex_Portrait_Achilles"},
    {"NPC_Orpheus_01", "CodexData_0047", "Codex_Portrait_Orpheus"},
    {"NPC_Sisyphus_01", "CodexData_Sisyphus_01", "Codex_Portrait_Sisyphus"},
    {"NPC_Eurydice_01", "CodexData_Eurydice_01", "Codex_Portrait_Eurydice"},
    {"NPC_Patroclus_01", "CodexData_0059", "Codex_Portrait_Patroclus"},
    {"Theseus", "CodexData_0050", "Codex_Portrait_Theseus"},
    {"Minotaur", "CodexData_0053", "Codex_Portrait_Minotaur"},
    {"NPC_Cerberus_01", "CodexData_0035", "Codex_Portrait_Cerberus"},
    {"NPC_Dusa_01", "CodexData_Dusa_01", "Codex_Portrait_Medusa"},
    {"NPC_Skelly_01", "CodexData_Skelly_01", "Codex_Portrait_Skelly"},
};
constexpr std::uint32_t kCodexTicks = 1200; // ~20 s at 60 ticks/s

// Pact of Punishment conditions, in the game's order (MetaUpgradeData.lua ShrineUpgradeOrder).
constexpr const char* kShrineOrder[]{
    "EnemyDamageShrineUpgrade",  "HealingReductionShrineUpgrade", "ShopPricesShrineUpgrade",
    "EnemyCountShrineUpgrade",   "BossDifficultyShrineUpgrade",   "EnemyHealthShrineUpgrade",
    "EnemyEliteShrineUpgrade",   "MinibossCountShrineUpgrade",    "ForceSellShrineUpgrade",
    "EnemySpeedShrineUpgrade",   "TrapDamageShrineUpgrade",       "MetaUpgradeStrikeThroughShrineUpgrade",
    "EnemyShieldShrineUpgrade",  "ReducedLootChoicesShrineUpgrade", "BiomeSpeedShrineUpgrade",
    "NoInvulnerabilityShrineUpgrade"};

// Rewards and resources: their Codex text (CodexData.lua Items).
constexpr std::pair<const char*, const char*> kItemCodex[]{
    {"RoomRewardMetaPointDrop", "CodexData_0167"}, {"RoomRewardMoneyDrop", "CodexData_0182"},
    {"GemDrop", "CodexData_GemDrop_01"},           {"SuperGemDrop", "CodexData_SuperGemDrop_01"},
    {"LockKeyDrop", "CodexData_LockKeyDrop_01"},   {"SuperLockKeyDrop", "CodexData_SuperLockKeyDrop_01"},
    {"GiftDrop", "CodexData_0177"},                {"SuperGiftDrop", "CodexData_SuperGiftDrop_01"},
    {"RoomRewardMaxHealthDrop", "CodexData_0180"}, {"StackUpgrade", "CodexData_0172"},
    {"WeaponUpgrade", "CodexData_0170"},           {"ChaosWeaponUpgrade", "CodexData_ChaosWeaponUpgrade_01"},
    {"ChallengeSwitch", "CodexData_ChallengeSwitch_01"}, {"CharonStoreDiscount", "CodexData_CharonStoreDiscount_01"}};

// The House page's resource rows, in order: item, UI string, icon.
struct ResourceRow {
    const char* item;
    const char* ui;
    const char* icon;
};
constexpr ResourceRow kResourceRows[]{
    {"RoomRewardMetaPointDrop", "res_darkness", "GUI\\Icons\\Darkness"}, {"GemDrop", "res_gems", "GUI\\Icons\\Gems"},
    {"LockKeyDrop", "res_keys", "GUI\\Icons\\LockKey"},       {"GiftDrop", "res_nectar", "GUI\\Icons\\Gift"},
    {"SuperGemDrop", "res_diamonds", "GUI\\Icons\\SuperGems"}, {"SuperGiftDrop", "res_ambrosia", "GUI\\Icons\\SuperGift"},
    {"SuperLockKeyDrop", "res_titan", "GUI\\Icons\\Blood"},     {"RoomRewardMoneyDrop", "res_obols", "GUI\\Icons\\Currency"}};

const char* ItemCodex(std::string_view item) {
    for (const auto& [id, text] : kItemCodex)
        if (item == id)
            return text;
    return nullptr;
}

// "TotalPercentIncrease2" -> base "TotalPercentIncrease", n 2 (n 0 if no trailing digits).
std::pair<std::string_view, int> SplitIndex(std::string_view k) {
    std::size_t d = k.size();
    while (d > 0 && std::isdigit(static_cast<unsigned char>(k[d - 1])))
        --d;
    return {k.substr(0, d), d < k.size() ? std::atoi(std::string(k.substr(d)).c_str()) : 0};
}

// Reads a libc++ std::string (alternate layout: byte 23 holds the short size, its top bit = long).
std::string ReadStdString(const EdenDsmodHostApi& h, std::uint64_t addr) {
    std::uint8_t raw[24]{};
    if (!addr || h.read_memory(h.userdata, addr, raw, sizeof(raw)) != EDEN_DSMOD_TRUE)
        return {};
    // Cut at the first NUL: the short-size byte may hold 2*size depending on the libc++ build
    // (seen on device: "fr" followed by NULs failed the language match).
    if (!(raw[23] & 0x80)) {
        const char* p = reinterpret_cast<const char*>(raw);
        return std::string(p, strnlen(p, std::min<std::size_t>(raw[23], 22)));
    }
    std::uint64_t data = 0, size = 0;
    std::memcpy(&data, raw, 8);
    std::memcpy(&size, raw + 8, 8);
    std::string out(std::min<std::uint64_t>(size, 32), '\0');
    if (out.empty() || h.read_memory(h.userdata, data, out.data(), out.size()) != EDEN_DSMOD_TRUE)
        return {};
    out.resize(strnlen(out.c_str(), out.size()));
    return out;
}

std::uint64_t Tbl(const std::optional<TV>& v) { return v && v->IsTable() ? v->val_u64 : 0; }

std::int64_t Int(const std::optional<TV>& v) {
    return v && v->IsNumber() ? static_cast<std::int64_t>(std::llround(v->AsNumber())) : 0;
}

std::string Str(const EdenDsmodHostApi& h, const std::optional<TV>& v) {
    if (!v || !v->IsString())
        return {};
    return LuaReader::ReadString(h, v->val_u64).value_or("");
}

std::vector<std::string> StrArray(const EdenDsmodHostApi& h, std::uint64_t table) {
    std::vector<std::string> out;
    for (const auto& v : LuaReader::ReadArray(h, table))
        if (auto s = Str(h, v); !s.empty())
            out.push_back(std::move(s));
    return out;
}

// Non-nil entries in both parts: CountTableEntries only sees the hash part, and lists filled with
// table.insert (Hero.LastStands) live in the array part.
int CountAll(const EdenDsmodHostApi& h, std::uint64_t table) {
    int n = LuaReader::CountTableEntries(h, table);
    for (const auto& v : LuaReader::ReadArray(h, table, 64))
        n += v.IsNil() ? 0 : 1;
    return n;
}

std::string Tex(std::string_view alias) {
    return alias.empty() ? std::string() : kTex + std::string(alias);
}

// "ZeusUpgrade" -> "Zeus"; Chaos' loot is "TrialUpgrade".
std::string GodOf(std::string_view loot) {
    if (loot == "TrialUpgrade")
        return "Chaos";
    if (loot.ends_with("Upgrade"))
        loot.remove_suffix(7);
    return std::string(loot);
}

std::string GodSymbol(const std::string& god, bool small) {
    return god.empty() ? std::string()
                       : Tex("GUI\\Screens\\BoonSelectSymbols\\" + god + (small ? "2" : ""));
}

std::string RarityFrame(std::string rarity) {
    if (rarity.empty())
        rarity = "common";
    std::transform(rarity.begin(), rarity.end(), rarity.begin(),
                   [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    return Tex("GUI\\Screens\\BoonIconFrames\\" + rarity);
}

struct Biome {
    const char* text_id; // the game's text id for the biome
    const char* codex;   // Portraits\Codex\CodexPortrait_Biome<codex>
};

Biome BiomeOf(const std::string& room) {
    if (room.size() > 2 && room[1] == '_') {
        switch (room[0]) {
        case 'A': return {"Tartarus", "Tartarus"};
        case 'B': return {"Asphodel", "Asphodel"};
        case 'C': return {"Elysium", "Elysium"};
        case 'D': return {"Styx", "Styx"};
        case 'E': return {"Surface", "Surface"};
        }
    }
    return {"", ""};
}

// UI string key of a House room.
const char* HouseRoom(const std::string& room) {
    if (room == "DeathArea") return "hall";
    if (room == "DeathAreaBedroom") return "bedroom";
    if (room == "DeathAreaBedroomHades") return "hades_room";
    if (room == "RoomPreRun") return "courtyard";
    return "title_house";
}

// Colour index for the manifest: 0 common, 1 rare, 2 epic, 3 heroic, 4 legendary, 5 duo.
std::int64_t RarityTier(const std::string& r) {
    constexpr const char* order[]{"Common", "Rare", "Epic", "Heroic", "Legendary", "Duo"};
    for (int i = 0; i < 6; ++i)
        if (r == order[i])
            return i;
    return 0;
}

// Lua 5.2 luaS_hash (seed = global_State::seed from 5.2.1 on, 0 in 5.2.0).
std::uint32_t LuaHash(std::string_view s, std::uint32_t seed) {
    std::uint32_t h = seed ^ static_cast<std::uint32_t>(s.size());
    const std::size_t step = (s.size() >> 5) + 1;
    for (std::size_t l1 = s.size(); l1 >= step; l1 -= step)
        h ^= (h << 5) + (h >> 2) + static_cast<std::uint8_t>(s[l1 - 1]);
    return h;
}

struct RawNode { // Lua 5.2 Node: i_val (TValue), i_key (TValue + Node* next)
    std::uint64_t val;
    std::int32_t val_tt;
    std::uint32_t pad0;
    std::uint64_t key;
    std::int32_t key_tt;
    std::uint32_t pad1;
    std::uint64_t next;
};
static_assert(sizeof(RawNode) == 0x28);

} // namespace

std::optional<TV> Reader::Get(const EdenDsmodHostApi& host, std::uint64_t table,
                              std::string_view key) {
    std::uint8_t lsizenode = 0;
    std::uint64_t node = 0;
    if (!table || !LuaReader::Read(host, table + 0x0B, lsizenode) ||
        !LuaReader::Read(host, table + 0x20, node) || !node || lsizenode > 26)
        return std::nullopt;
    if (lsizenode <= 10) // small table: one bulk read of every node (LuaReader::GetField)
        return LuaReader::GetField(host, table, key);

    // Big table (_G, TraitData): go to the key's main position and walk its collision chain, a
    // few reads instead of a scan of every node. The full key compare also proves the seed.
    std::uint32_t seeds[2]{0, 0};
    int n_seeds = 1;
    if (seed_state_ == 0) {
        std::uint64_t l_G = 0;
        if (LuaReader::Read(host, L_ + 0x18, l_G) && l_G &&
            LuaReader::Read(host, l_G + 0x50, seeds[0]) && seeds[0] != 0)
            n_seeds = 2; // try global_State::seed, then 0
    } else {
        seeds[0] = seed_;
    }
    const std::uint64_t mask = (std::uint64_t{1} << lsizenode) - 1;
    for (int si = 0; si < n_seeds; ++si) {
        const std::uint32_t h = LuaHash(key, seeds[si]);
        std::uint64_t addr = node + (h & mask) * sizeof(RawNode);
        for (int hop = 0; hop < 64 && addr; ++hop) {
            RawNode n{};
            if (!LuaReader::Read(host, addr, n))
                break;
            std::uint32_t kh = 0;
            std::uint64_t klen = 0;
            if ((n.key_tt & 0x0F) == 4 && n.key && (n.val_tt & 0x0F) != 0 &&
                LuaReader::Read(host, n.key + 0x0C, kh) && kh == h &&
                LuaReader::Read(host, n.key + 0x10, klen) && klen == key.size()) {
                std::string buf(key.size(), '\0');
                if (host.read_memory(host.userdata, n.key + 0x18, buf.data(), buf.size()) ==
                        EDEN_DSMOD_TRUE &&
                    buf == key) {
                    seed_ = seeds[si];
                    seed_state_ = 1;
                    TV v;
                    v.val_u64 = n.val;
                    v.tt = n.val_tt;
                    return v;
                }
            }
            addr = n.next;
        }
    }
    return std::nullopt;
}

std::optional<TV> Reader::Path(const EdenDsmodHostApi& host, std::uint64_t table,
                               std::initializer_list<std::string_view> keys) {
    std::optional<TV> v;
    for (auto k : keys) {
        v = Get(host, table, k);
        if (!v)
            return std::nullopt;
        table = v->IsTable() ? v->val_u64 : 0;
    }
    return v;
}

int Reader::SetsMet(const LinkedUpgrade& u, const std::unordered_set<std::string>& owned) {
    return static_cast<int>(std::count_if(u.sets.begin(), u.sets.end(), [&](const auto& set) {
        return std::any_of(set.begin(), set.end(), [&](const auto& t) { return owned.contains(t); });
    }));
}

const LinkedUpgrade* Reader::Unlocks(const std::vector<LinkedUpgrade>& linked,
                                     const std::unordered_set<std::string>& owned,
                                     const std::string& pick) {
    if (owned.contains(pick))
        return nullptr;
    auto with = owned;
    with.insert(pick);
    for (const auto& u : linked) {
        const int n = static_cast<int>(u.sets.size());
        if (!owned.contains(u.trait) && SetsMet(u, owned) < n && SetsMet(u, with) == n)
            return &u;
    }
    return nullptr;
}

std::string Reader::Name(const std::string& id) const {
    return id.empty() ? std::string("—") : catalog_.NameOr(id);
}

std::string Reader::U(const char* key) const {
    const auto it = ui_.find(key);
    return it != ui_.end() ? it->second : std::string(key);
}

void Reader::DetectLanguage(const EdenDsmodHostApi& host, Snapshot& s) {
    // The engine's "Language" config option (what GetLanguage returns), a std::string in main.
    const std::string code = lang_offset_ && host.main_base
                                 ? ReadStdString(host, host.main_base + lang_offset_) : std::string();
    if (!code.empty()) {
        // Languages outside Latin-1 fall back to English: the companion font draws Latin-1 only.
        lang_idx_ = 0;
        for (int i = 0; i < static_cast<int>(std::size(kUiLangs)); ++i)
            if (code == kUiLangs[i])
                lang_idx_ = i;
    }
    lang_code_ = code.empty() ? "?" : code;
    s.T("boot.lang", lang_code_);
    const char* want = kUiLangs[lang_idx_];
    if (catalog_.IsLoaded() ? catalog_.LoadedLang() != want : tick_ % 600 == 1)
        catalog_.LoadFromRomfs(host, want, kRomfsRoot); // heavy: on start and on a language change

    ui_.clear();
    for (const auto& u : kUi) {
        const Hades1::TextEntry* e = u.game_id ? catalog_.Find(u.game_id) : nullptr;
        std::string text = e && !e->display_name.empty() ? e->display_name : u.text[lang_idx_];
        s.T(std::string("ui.") + u.key, text);
        ui_.emplace(u.key, std::move(text));
    }
}

const Reader::TraitInfo& Reader::Trait(const EdenDsmodHostApi& host, const std::string& name) {
    auto [it, fresh] = traits_.try_emplace(name);
    if (fresh && !name.empty()) {
        const std::uint64_t entry = Tbl(Path(host, globals_, {"TraitData", name}));
        it->second.icon = Str(host, Get(host, entry, "Icon"));
        it->second.god = Str(host, Get(host, entry, "God"));
        // Hero.Traits also holds the keepsake (GiftTrait), the companion (AssistTrait) and the
        // weapon aspect (WeaponEnchantmentTrait); the Boons pages list the rest.
        for (const auto& base : StrArray(host, Tbl(Get(host, entry, "InheritFrom"))))
            it->second.not_boon |= base == "GiftTrait" || base == "AssistTrait" || base == "WeaponEnchantmentTrait";
    }
    return it->second;
}

void Reader::Sample(const EdenDsmodHostApi& host) {
    // Lua walks cost a few hundred µs: rebuild at 10 Hz and replay the snapshot every tick,
    // because the runtime clears published values each tick.
    if (tick_++ % 6 == 0) {
        Snapshot s;
        Rebuild(host, s);
        cache_ = std::move(s);
    }
    if (host.publish_i64)
        for (const auto& [k, v] : cache_.ints)
            host.publish_i64(host.userdata, k.c_str(), v);
    if (host.publish_text)
        for (const auto& [k, v] : cache_.texts)
            host.publish_text(host.userdata, k.c_str(), v.c_str());
}

void Reader::Rebuild(const EdenDsmodHostApi& host, Snapshot& s) {

    std::uint64_t L = 0;
    if (!host.main_base || !LuaReader::Read(host, host.main_base + lua_state_offset_, L))
        L = 0;
    if (L != L_ || !globals_) {
        L_ = L;
        globals_ = L ? LuaReader::ResolveGlobalsTable(host, host.main_base + lua_state_offset_) : 0;
        linked_.clear();
        traits_.clear();
        seed_state_ = 0;
    }
    run_ = globals_ ? Tbl(Get(host, globals_, "CurrentRun")) : 0;
    game_state_ = globals_ ? Tbl(Get(host, globals_, "GameState")) : 0;

    // registry[LUA_RIDX_GLOBALS] is not the table Hades' scripts write to (found on device):
    // the standard library's own copy, registry._LOADED._G, is.
    if (globals_ && !game_state_ && L) {
        std::uint64_t l_G = 0, reg = 0;
        if (LuaReader::Read(host, L + 0x18, l_G) && l_G && LuaReader::Read(host, l_G + 0x40, reg)) {
            const std::uint64_t alt = Tbl(Path(host, reg, {"_LOADED", "_G"}));
            if (alt && alt != globals_ && Get(host, alt, "GameState")) {
                globals_ = alt;
                traits_.clear();
                run_ = Tbl(Get(host, globals_, "CurrentRun"));
                game_state_ = Tbl(Get(host, globals_, "GameState"));
            }
        }
    }
    hero_ = run_ ? Tbl(Get(host, run_, "Hero")) : 0;

    DetectLanguage(host, s);

    const bool ready = hero_ && game_state_;
    if (!ready) {
        s.I("mode", 0);
        detail_.store(0);
        SampleStart(host, s, L != 0);
        return;
    }

    if (linked_.empty())
        LoadLinkedUpgrades(host);

    // What the game shows: the House between runs (DeathLoop.lua sets CurrentDeathAreaRoom on
    // entering and clears it in StartOver), a run otherwise; the boon menu on top of either.
    const std::uint64_t house_room = Tbl(Get(host, globals_, "CurrentDeathAreaRoom"));
    const bool in_house = house_room != 0;
    const std::uint64_t screens = Tbl(Get(host, globals_, "ActiveScreens"));
    const bool choosing = screens && Get(host, screens, "BoonMenu").has_value();
    const std::int64_t mode = choosing ? 3 : in_house ? 1 : 2;
    s.I("mode", mode);
    if (mode != last_mode_) { // the game changed screen: a detail opened before is stale
        last_mode_ = mode;
        detail_.store(0);
    }
    s.I("in_house", in_house ? 1 : 0);
    s.I("in_run", in_house ? 0 : 1);
    if (in_house)
        s.T("house.room", U(HouseRoom(Str(host, Get(host, house_room, "Name")))));

    SampleRun(host, s, in_house);
    SampleBoons(host, s);
    SampleLinked(s, "duos", "");
    if (!in_house)
        SampleDoors(host, s);
    s.I("choice.on", choosing ? 1 : 0);
    offer_src_.clear();
    choice_src_.clear();
    if (choosing)
        SampleChoice(host, s);
    if (in_house)
        door_src_.clear();
    SampleDetail(host, s);
}

bool Reader::HandleAction(std::string_view action, std::int64_t arg) {
    if (action == "detail") {
        detail_.store(static_cast<int>(std::clamp<std::int64_t>(arg, 0, 100000)));
        return true;
    }
    if (action == "detail_close") {
        detail_.store(0);
        return true;
    }
    return false;
}

std::string Reader::Num(double v) const {
    char buf[32];
    if (std::abs(v - std::llround(v)) < 1e-4)
        std::snprintf(buf, sizeof(buf), "%lld", static_cast<long long>(std::llround(v)));
    else
        std::snprintf(buf, sizeof(buf), "%.1f", v);
    std::string out(buf);
    if (lang_idx_ != 0) // every supported language but English writes 1,5
        std::replace(out.begin(), out.end(), '.', ',');
    return out;
}

std::uint64_t Reader::HeroTrait(const EdenDsmodHostApi& host, const std::string& name) {
    if (name.empty())
        return 0;
    for (const auto& v : LuaReader::ReadArray(host, Tbl(Get(host, hero_, "Traits")), 256))
        if (v.IsTable() && Str(host, Get(host, v.val_u64, "Name")) == name)
            return v.val_u64;
    return 0;
}

// TooltipData keys (TraitScripts.lua SetTraitTextData): DisplayDelta1 holds the name of a text
// template ("Increase1", "Total1"...), the templates read the OldTotal / NewTotal / Additional /
// PercentIncrease arrays; ":P" adds a percent sign. Without them (a trait the UI never showed),
// the n-th ExtractValues entry's value is used.
std::string Reader::Resolve(const EdenDsmodHostApi& host, std::uint64_t table, std::uint64_t def,
                            std::string_view key, int depth, bool held) {
    if (depth > 4)
        return {};
    if (held) { // a held trait: its own current value, not the last boon menu's before/after
        const auto [base, n] = SplitIndex(key);
        if (base == "DisplayDelta" && n > 0)
            if (std::string v = ExtractValue(host, table, def, n); !v.empty())
                return v;
    }
    bool pct = false;
    if (key.ends_with(":P")) {
        pct = true;
        key.remove_suffix(2);
    }
    int idx = 0;
    if (const auto b = key.find('['); b != std::string_view::npos) {
        idx = std::atoi(std::string(key.substr(b + 1)).c_str());
        key = key.substr(0, b);
    }
    std::optional<TV> v = table ? Get(host, table, key) : std::nullopt;
    if (v && idx > 0) {
        const auto arr = v->IsTable() ? LuaReader::ReadArray(host, v->val_u64, 8) : std::vector<TV>{};
        v = idx <= static_cast<int>(arr.size()) ? std::optional<TV>(arr[idx - 1]) : std::nullopt;
    }
    if (v && v->IsNumber())
        return Num(v->AsNumber()) + (pct ? "%" : "");
    if (v && v->IsString()) {
        const std::string t = Str(host, v);
        const auto [base, n] = SplitIndex(t);
        const std::string ns = std::to_string(n);
        if (n > 0) {
            if (base == "Increase") {
                const std::string a = Resolve(host, table, def, "OldTotal" + ns, depth + 1, false);
                const std::string b = Resolve(host, table, def, "NewTotal" + ns, depth + 1, false);
                // A new boon has no old value (0): the game shows the new one alone.
                return a.empty() || a == "0" || a == b ? b : b.empty() ? a : a + " \xC2\xBB " + b;
            }
            if (base == "PercentIncrease")
                return Resolve(host, table, def, "Additional[" + ns + "]:P", depth + 1, false);
            if (base == "TotalPercentIncrease")
                return Resolve(host, table, def, "PercentIncrease[" + ns + "]:P", depth + 1, false);
            if (base == "NewTotal" || base == "PercentNewTotal")
                return Resolve(host, table, def, "NewTotal[" + ns + "]" + (base[0] == 'P' ? ":P" : ""), depth + 1, false);
            if (base == "OldTotal" || base == "Total" || base == "PercentOldTotal" || base == "PercentTotal")
                return Resolve(host, table, def, "OldTotal[" + ns + "]" + (base[0] == 'P' ? ":P" : ""), depth + 1, false);
        }
        if (t == "NewTraitPrefix")
            return U("new");
        return catalog_.Find(t) ? Name(t) : t; // an already formatted value ("50%") or a text id
    }
    // Not filled by the UI: the n-th auto-extracted value (DisplayDelta1 -> ExtractValues[1]).
    const auto [base, n] = SplitIndex(key);
    if (n <= 0 || idx > 0 || !(base == "DisplayDelta" || base == "OldTotal" || base == "NewTotal" ||
                               base == "Total" || base == "Increase"))
        return {};
    return ExtractValue(host, table, def, n);
}

std::string Reader::ExtractValue(const EdenDsmodHostApi& host, std::uint64_t table, std::uint64_t def,
                                 int n) {
    std::uint64_t ev = Tbl(Get(host, table, "ExtractValues"));
    if (!ev)
        ev = Tbl(Get(host, def, "ExtractValues"));
    int seen = 0;
    for (const auto& e : LuaReader::ReadArray(host, ev, 8)) {
        if (!e.IsTable() || Get(host, e.val_u64, "SkipAutoExtract"))
            continue;
        if (++seen != n)
            continue;
        const std::string as = Str(host, Get(host, e.val_u64, "ExtractAs"));
        const std::string fmt = Str(host, Get(host, e.val_u64, "Format"));
        auto val = Get(host, table, as + "Total");
        if (!val)
            val = Get(host, table, as);
        const bool percent = fmt == "Percent" || fmt == "PercentDelta" ||
                             fmt == "NegativePercentDelta" || fmt == "PercentOfBase";
        if (val && val->IsNumber())
            return Num(val->AsNumber()) + (percent ? "%" : "");
        if (val && val->IsString())
            return Str(host, val);
        break;
    }
    return {};
}

std::string Reader::Describe(const EdenDsmodHostApi& host, const std::string& name,
                             std::uint64_t table, std::uint64_t def, bool held) {
    std::string raw, cur = name;
    for (int depth = 0; depth < 6 && raw.empty(); ++depth) {
        const auto* e = catalog_.Find(cur);
        if (!e)
            break;
        raw = e->raw_description;
        cur = e->inherit;
        if (cur.empty())
            break;
    }
    if (raw.empty())
        return catalog_.DescOr(name);

    // One paragraph per "\n"; a stat line whose value cannot be read is left out.
    std::string out;
    std::size_t start = 0;
    for (int seg = 0; start <= raw.size(); ++seg) {
        const std::size_t nl = raw.find('\n', start);
        std::string_view line(raw.data() + start, (nl == std::string::npos ? raw.size() : nl) - start);
        start = nl == std::string::npos ? raw.size() + 1 : nl + 1;
        std::string expanded;
        bool missing = false;
        for (std::size_t i = 0; i < line.size(); ++i) {
            if (line.compare(i, 7, "Column ") == 0) { // "\Column 380": a tab stop
                i += 7;
                while (i < line.size() && std::isdigit(static_cast<unsigned char>(line[i])))
                    ++i;
                expanded += ' ';
                --i;
                continue;
            }
            if (line[i] == '{') {
                const auto close = line.find('}', i);
                if (close != std::string_view::npos) {
                    const std::string_view tag = line.substr(i + 1, close - i - 1);
                    if (tag == "!Icons.Bullet") {
                        expanded += "\xC2\xB7 ";
                        i = close;
                        continue;
                    }
                    if (tag.starts_with("$TooltipData.")) {
                        const std::string v = Resolve(host, table, def, tag.substr(13), 0, held);
                        missing |= v.empty();
                        expanded += v;
                        i = close;
                        continue;
                    }
                    if (tag.starts_with("$") && !tag.starts_with("$Keywords."))
                        missing = true;
                }
            }
            expanded += line[i];
        }
        if (missing && seg > 0)
            continue;
        std::string clean = catalog_.Clean(expanded);
        if (!clean.empty())
            out += (out.empty() ? "" : "\n") + clean;
    }
    return out;
}

void Reader::LinkedDetail(Snapshot& s, const LinkedUpgrade& u) {
    s.T("detail.title", Name(u.trait));
    std::string kind = U(u.duo ? "duo" : "legendary") + "  \xC2\xB7  ";
    for (std::size_t g = 0; g < u.gods.size(); ++g)
        kind += (g ? " / " : "") + Name(u.gods[g]);
    s.T("detail.sub", kind);
    const auto it = traits_.find(u.trait);
    if (it != traits_.end() && !it->second.icon.empty())
        s.T("detail.icon", Tex(it->second.icon + "_Large"));
    s.T("detail.frame", Tex("GUI\\Screens\\BoonIconFrames\\duo"));
    s.T("detail.extra", owned_.contains(u.trait) ? U("owned") : std::string());
    // One row per prerequisite set: its boons, ticked when one of them is owned.
    int n = 0;
    for (const auto& set : u.sets) {
        if (n == 4)
            break;
        std::string names;
        bool ok = false;
        std::string icon;
        for (std::size_t i = 0; i < set.size(); ++i) {
            names += (i ? U("or") : std::string()) + Name(set[i]);
            const bool has = owned_.contains(set[i]);
            const auto t = traits_.find(set[i]);
            if ((has || icon.empty()) && t != traits_.end() && !t->second.icon.empty())
                icon = Tex(t->second.icon + "_Large");
            ok |= has;
        }
        const std::string p = "detail.req." + std::to_string(n++);
        s.T(p + ".name", names);
        s.T(p + ".icon", icon);
        s.I(p + ".ok", ok);
        s.I(p + ".no", !ok);
    }
    s.I("detail.req.count", n);
}

void Reader::SampleDetail(const EdenDsmodHostApi& host, Snapshot& s) {
    const int d = detail_.load();
    const int kind = d / 100;
    const std::size_t row = static_cast<std::size_t>(d % 100);
    const auto item = [&](const ItemSrc& it) {
        s.T("detail.title", it.title);
        s.T("detail.sub", it.sub);
        s.T("detail.icon", it.icon);
        s.T("detail.frame", it.frame);
        s.T("detail.god_icon", it.god_icon);
        s.T("detail.extra", it.extra);
    };
    const auto def = [&](const std::string& name) { return Tbl(Path(host, globals_, {"TraitData", name})); };
    bool on = true;
    switch (kind) {
    case kBoon:
    case kOffer: {
        const auto& src = kind == kBoon ? boon_src_ : offer_src_;
        if (row >= src.size()) {
            on = false;
            break;
        }
        item(src[row]);
        s.T("detail.text", Describe(host, src[row].name, src[row].table, def(src[row].name), kind == kBoon));
        break;
    }
    case kDuo:
    case kChoiceLink: {
        const auto& src = kind == kDuo ? duo_src_ : choice_src_;
        if (row >= src.size()) {
            on = false;
            break;
        }
        LinkedDetail(s, *src[row]);
        s.T("detail.text", Describe(host, src[row]->trait, HeroTrait(host, src[row]->trait), def(src[row]->trait), true));
        break;
    }
    case kWeapon:
    case kKeepsake:
    case kCompanion: {
        const ItemSrc& it = kind == kWeapon ? weapon_src_ : kind == kKeepsake ? keepsake_src_ : companion_src_;
        if (it.name.empty()) {
            on = false;
            break;
        }
        item(it);
        if (kind == kWeapon) { // the aspect's art is a tall portrait, not a square icon
            s.T("detail.icon", "");
            s.T("detail.portrait", it.icon);
        }
        const std::uint64_t t = HeroTrait(host, it.name);
        if (kind != kWeapon)
            if (const std::string r = Str(host, Get(host, t, "Rarity")); !r.empty())
                s.T("detail.sub", Name(r));
        s.T("detail.text", Describe(host, it.name, t, def(it.name), true));
        break;
    }
    case kDoor: {
        if (row >= door_src_.size()) {
            on = false;
            break;
        }
        const ItemSrc& it = door_src_[row];
        item(it);
        std::string text;
        if (const char* c = ItemCodex(it.name))
            text = catalog_.NameOr(c);
        for (const auto& c : kCodex) // a god's door: the god's Codex entry
            if (it.name == c.name_id)
                text = catalog_.NameOr(c.text_id);
        if (text.empty())
            text = catalog_.DescOr(it.name);
        if (text.size() > 1 && text.front() == '\'' && text.back() == '\'')
            text = text.substr(1, text.size() - 2);
        s.T("detail.text", text);
        break;
    }
    case kResource: {
        if (row >= std::size(kResourceRows)) {
            on = false;
            break;
        }
        const ResourceRow& r = kResourceRows[row];
        s.T("detail.title", U(r.ui));
        s.T("detail.icon", Tex(r.icon));
        std::string text = catalog_.NameOr(ItemCodex(r.item));
        if (text.size() > 1 && text.front() == '\'' && text.back() == '\'')
            text = text.substr(1, text.size() - 2);
        s.T("detail.text", text);
        break;
    }
    case kPact: {
        s.T("detail.title", U("pact"));
        s.T("detail.icon", Tex("GUI\\Icons\\ShrinePoint"));
        const std::uint64_t levels = Tbl(Get(host, game_state_, "MetaUpgrades"));
        const std::uint64_t data = Tbl(Get(host, globals_, "MetaUpgradeData"));
        int n = 0;
        std::int64_t total = 0;
        for (const char* name : kShrineOrder) {
            const std::int64_t lv = Int(Get(host, levels, name));
            if (lv <= 0)
                continue;
            const std::uint64_t md = Tbl(Get(host, data, name));
            // MetaUpgrades.lua GetMetaUpgradePrice: CostTable, else Cost + interval increases.
            std::int64_t pts = 0;
            const auto costs = LuaReader::ReadArray(host, Tbl(Get(host, md, "CostTable")), 16);
            for (std::int64_t i = 0; i < lv; ++i) {
                if (!costs.empty()) {
                    if (i < static_cast<std::int64_t>(costs.size()) && costs[i].IsNumber())
                        pts += std::llround(costs[i].AsNumber());
                } else {
                    const std::int64_t every = Int(Get(host, md, "CostIncreaseInterval"));
                    pts += Int(Get(host, md, "Cost")) + (every > 0 ? i / every * Int(Get(host, md, "CostIncrease")) : 0);
                }
            }
            total += pts;
            const std::int64_t max = Int(Get(host, md, "MaxInvestment"));
            const std::string p = "detail.pact." + std::to_string(n++);
            s.T(p + ".name", Name(name));
            s.T(p + ".value", U("lvl") + " " + std::to_string(lv) + (max > 0 ? "/" + std::to_string(max) : "") +
                                  "   +" + std::to_string(pts));
            s.T(p + ".icon", Tex(Str(host, Get(host, md, "Icon"))));
        }
        s.I("detail.pact.count", n);
        s.T("detail.sub", U("heat") + (lang_idx_ == 1 ? " : " : ": ") + std::to_string(total)); // French spaces its colon
        if (n == 0)
            s.T("detail.text", U("pact_none"));
        break;
    }
    default:
        on = false;
    }
    // A field never published shows "-": publish the unused ones empty.
    for (const char* k : {"detail.title", "detail.sub", "detail.extra", "detail.icon", "detail.frame",
                          "detail.god_icon", "detail.portrait", "detail.text"})
        if (std::none_of(s.texts.begin(), s.texts.end(), [&](const auto& t) { return t.first == k; }))
            s.T(k, "");
    s.I("detail.on", on);
    if (!on && d != 0)
        detail_.store(0); // the row went away (new room, run over): close
}

void Reader::SampleStart(const EdenDsmodHostApi& host, Snapshot& s, bool lua_found) {
    // Status with animated dots, padded so the centred line does not jump.
    static constexpr const char* kDots[]{".  ", ".. ", "..."};
    s.T("boot.status", U(lua_found ? "st_wait_save" : "st_wait_game") + kDots[tick_ / 30 % 3]);

    // One-line diagnostics; a red line only when something is actually broken.
    std::string version = build_label_;
    if (const auto at = version.find(" - "); at != std::string::npos)
        version.erase(0, at + 3);
    s.T("boot.footer", "Hades " + version + "  \xC2\xB7  " + lang_code_);
    const char* err = lua_found && !globals_                    ? "st_no_g"
                      : !catalog_.IsLoaded() && tick_ > 600 ? "err_texts"
                                                            : nullptr;
    s.I("boot.has_err", err != nullptr);
    s.I("boot.no_err", err == nullptr);
    if (err)
        s.T("boot.err", U(err));

    // A Codex character, changed every ~20 s from a random start.
    if (codex_start_ < 0)
        codex_start_ = static_cast<int>(
            std::chrono::steady_clock::now().time_since_epoch().count() % std::size(kCodex));
    const auto& c = kCodex[(codex_start_ + tick_ / kCodexTicks) % std::size(kCodex)];
    s.T("codex.name", Name(c.name_id));
    const Hades1::TextEntry* e = catalog_.Find(c.name_id);
    s.T("codex.title", e ? e->description : std::string());
    std::string text = catalog_.NameOr(c.text_id);
    if (text == c.text_id) // texts not loaded yet
        text.clear();
    if (text.size() > 1 && text.front() == '\'' && text.back() == '\'') // '...quote...'
        text = text.substr(1, text.size() - 2);
    s.T("codex.text", text);
    s.T("codex.portrait", Tex(c.portrait));

    // The save's records, when GameState is already there (shown only then).
    s.I("save.on", game_state_ != 0);
    s.I("save.off", game_state_ == 0);
    if (!game_state_)
        return;
    s.I("save.runs", Int(Get(host, game_state_, "CompletedRunsCache")));
    s.I("save.clears", Int(Get(host, game_state_, "TimesCleared")));
    std::int64_t heat = 0;
    LuaReader::ForEachHash(host, Tbl(Get(host, game_state_, "WeaponRecordsShrinePoints")),
                           [&](std::string_view, const TV& v) {
                               if (v.IsNumber())
                                   heat = std::max(heat, static_cast<std::int64_t>(v.AsNumber()));
                           });
    s.I("save.heat", heat);
    const std::uint64_t kills = Tbl(Get(host, game_state_, "WeaponKills"));
    const char* fav = nullptr;
    std::int64_t best = 0;
    for (const char* w : kMeleeWeapons)
        if (const auto k = Int(Get(host, kills, w)); k > best)
            best = k, fav = w;
    s.T("save.weapon", fav ? Name(fav) : std::string("\xE2\x80\x94"));
    if (fav) {
        const auto aspects =
            LuaReader::ReadArray(host, Tbl(Path(host, globals_, {"WeaponUpgradeData", fav})), 1);
        if (!aspects.empty() && aspects[0].IsTable())
            s.T("save.weapon_icon", Tex(Str(host, Get(host, aspects[0].val_u64, "Image"))));
    }
}

void Reader::SampleRun(const EdenDsmodHostApi& host, Snapshot& s, bool in_house) {
    s.I("run.hp", Int(Get(host, hero_, "Health")));
    s.I("run.hp_max", Int(Get(host, hero_, "MaxHealth")));
    const int dd = CountAll(host, Tbl(Get(host, hero_, "LastStands")));
    s.I("run.dd", dd);
    s.I("run.dd_none", dd == 0);
    s.I("run.obols", Int(Get(host, run_, "Money")));
    s.I("run.depth", Int(Get(host, run_, "RunDepthCache")));
    s.I("run.heat", Int(Get(host, game_state_, "SpentShrinePointsCache")));

    if (in_house) {
        const std::string room = Str(host, Path(host, globals_, {"CurrentDeathAreaRoom", "Name"}));
        s.T("run.biome", Name("DeathArea"));
        s.T("run.biome_icon", Tex("Portraits\\Codex\\CodexPortrait_BiomeDeathArea"));
        s.T("run.room_label", U(HouseRoom(room)));
    } else {
        const std::string room = Str(host, Path(host, run_, {"CurrentRoom", "Name"}));
        const Biome b = BiomeOf(room);
        s.T("run.biome", *b.text_id ? Name(b.text_id) : U("tab_run"));
        s.T("run.biome_icon", *b.codex ? Tex(std::string("Portraits\\Codex\\CodexPortrait_Biome") + b.codex)
                                       : std::string());
        std::string room_label = U("room");
        if (const auto at = room_label.find("%d"); at != std::string::npos)
            room_label.replace(at, 2, std::to_string(Int(Get(host, run_, "RunDepthCache"))));
        s.T("run.room_label", room_label);
    }

    // Weapon and its aspect (WeaponUpgradeScripts.lua GetWeaponAspectImage).
    std::string weapon;
    const std::uint64_t weapons = Tbl(Get(host, hero_, "Weapons"));
    for (const char* w : kMeleeWeapons) {
        if (Get(host, weapons, w)) {
            weapon = w;
            break;
        }
    }
    s.T("run.weapon", Name(weapon));
    weapon_src_ = {};
    if (!weapon.empty()) {
        std::int64_t idx = Int(Path(host, game_state_, {"LastWeaponUpgradeData", weapon, "Index"}));
        if (idx < 1)
            idx = 1;
        const auto aspects =
            LuaReader::ReadArray(host, Tbl(Path(host, globals_, {"WeaponUpgradeData", weapon})), 8);
        if (static_cast<std::size_t>(idx) <= aspects.size() && aspects[idx - 1].IsTable()) {
            const std::uint64_t a = aspects[idx - 1].val_u64;
            std::string aspect = Str(host, Get(host, a, "TraitName"));
            if (aspect.empty()) // the base aspect only names its investment trait
                aspect = Str(host, Get(host, a, "RequiredInvestmentTraitName"));
            s.T("run.aspect", Name(aspect));
            s.T("run.weapon_icon", Tex(Str(host, Get(host, a, "Image"))));
            weapon_src_.name = aspect;
            weapon_src_.title = Name(aspect);
            weapon_src_.sub = Name(weapon);
            weapon_src_.icon = Tex(Str(host, Get(host, a, "Image")));
        }
    }

    const std::string keepsake = Str(host, Get(host, game_state_, "LastAwardTrait"));
    s.T("run.keepsake", keepsake.empty() ? U("none") : Name(keepsake));
    s.T("run.keepsake_icon", Tex(Trait(host, keepsake).icon));
    const std::string assist = Str(host, Get(host, game_state_, "LastAssistTrait"));
    s.T("run.companion", assist.empty() ? U("none") : Name(assist));
    s.T("run.companion_icon", Tex(Trait(host, assist).icon));
    keepsake_src_ = {keepsake, 0, Name(keepsake), U("keepsake"), Tex(Trait(host, keepsake).icon), "", "", ""};
    companion_src_ = {assist, 0, Name(assist), U("companion"), Tex(Trait(host, assist).icon), "", "", ""};
    if (keepsake.empty())
        keepsake_src_.name.clear();
    if (assist.empty())
        companion_src_.name.clear();

    const std::uint64_t res = Tbl(Get(host, game_state_, "Resources"));
    for (const auto& [lua_key, pub] : kResources)
        s.I(pub, Int(Get(host, res, lua_key)));
}

void Reader::SampleDoors(const EdenDsmodHostApi& host, Snapshot& s) {
    // OfferedExitDoors: ObjectId -> door, filled when the room's exits open (RoomManager.lua).
    int n = 0;
    door_src_.clear();
    LuaReader::ForEachHashValues(
        host, Tbl(Get(host, globals_, "OfferedExitDoors")), [&](const TV& door) {
            if (n == 4 || !door.IsTable())
                return;
            const std::uint64_t room = Tbl(Get(host, door.val_u64, "Room"));
            std::string type = Str(host, Get(host, room, "ChosenRewardType"));
            if (type.ends_with("RunProgress")) // the Fated List variant of a resource reward
                type.resize(type.size() - 11);
            const std::string loot = Str(host, Get(host, room, "ForceLootName"));
            std::string icon, label;
            if (type == "Boon" && !loot.empty()) {
                icon = GodSymbol(GodOf(loot), false);
                label = Name(loot);
            } else if (type.empty()) {
                icon = Tex("StoryPreview");
                label = U("mystery");
            } else {
                icon = Tex(type + "Preview");
                label = catalog_.Find(type) ? Name(type) : type;
                for (const auto& [t, key] : kRewardUi)
                    if (type == t)
                        label = U(key);
                for (const auto& r : kResourceRows) // resources: the House page's name and icon
                    if (type == r.item) {
                        label = U(r.ui);
                        icon = Tex(r.icon);
                    }
            }
            const std::string p = "doors." + std::to_string(n++);
            s.T(p + ".icon", icon);
            s.T(p + ".label", label);
            ItemSrc src;
            src.name = type == "Boon" ? loot : type;
            src.title = label;
            src.sub = U("doors");
            src.icon = icon;
            door_src_.push_back(std::move(src));
        });
    s.I("doors.count", n);
    s.I("doors.none", n == 0);
}

void Reader::SampleBoons(const EdenDsmodHostApi& host, Snapshot& s) {
    const std::uint64_t traits = Tbl(Get(host, hero_, "Traits"));

    // Hades 1 stacks a Pom as another copy of the trait, so the level is the copy count.
    owned_.clear();
    std::vector<std::pair<std::string, std::string>> order; // name, rarity
    std::unordered_map<std::string, int> level;
    std::unordered_map<std::string, std::uint64_t> table;
    for (const auto& v : LuaReader::ReadArray(host, traits, 256)) {
        if (!v.IsTable())
            continue;
        std::string name = Str(host, Get(host, v.val_u64, "Name"));
        if (name.empty())
            continue;
        owned_.insert(name);
        table.try_emplace(name, v.val_u64);
        if (level[name]++ == 0)
            order.emplace_back(name, Str(host, Get(host, v.val_u64, "Rarity")));
    }

    int n = 0;
    boon_src_.clear();
    for (const auto& [name, rarity] : order) {
        const auto* e = catalog_.Find(name); // internal traits have no player-facing text
        if (!e || e->display_name.empty())
            continue;
        const TraitInfo& t = Trait(host, name);
        if (t.icon.empty() || t.not_boon) // internal traits have no icon
            continue;
        const std::string p = "boons." + std::to_string(n);
        s.T(p + ".name", e->display_name);
        std::string info = rarity.empty() ? std::string() : Name(rarity);
        info += (info.empty() ? "" : "  ·  ") + U("lvl") + " " + std::to_string(level[name]);
        if (!t.god.empty())
            info = Name(t.god + "Upgrade") + "  ·  " + info; // "ZeusUpgrade" is the god's name
        s.T(p + ".info", info);
        s.T(p + ".icon", Tex(t.icon + "_Large"));
        s.T(p + ".frame", RarityFrame(rarity));
        s.T(p + ".god_icon", GodSymbol(t.god, true));
        s.I(p + ".tier", RarityTier(rarity));
        boon_src_.push_back({name, table[name], e->display_name, info, Tex(t.icon + "_Large"),
                             RarityFrame(rarity), GodSymbol(t.god, true), ""});
        if (++n == kMaxRows)
            break;
    }
    s.I("boons.count", n);
    s.I("boons.none", n == 0);
}

void Reader::SampleChoice(const EdenDsmodHostApi& host, Snapshot& s) {
    const std::uint64_t screen = Tbl(Path(host, globals_, {"ScreenAnchors", "ChoiceScreen"}));
    const std::string loot = Str(host, Get(host, screen, "SubjectName"));
    const std::string god = GodOf(loot);
    s.T("choice.god", Name(loot));
    s.T("choice.god_icon", GodSymbol(god, false));
    s.T("choice.god_portrait", Tex("Portraits\\Codex\\CodexPortrait_" + god));

    // The offered boons: UpgradeChoice.lua sets PurchaseButtonN.Data = the processed trait data.
    const std::uint64_t comps = Tbl(Get(host, screen, "Components"));
    int n = 0;
    for (int i = 1; i <= 4; ++i) {
        const std::uint64_t btn = Tbl(Get(host, comps, "PurchaseButton" + std::to_string(i)));
        const std::uint64_t data = Tbl(Get(host, btn, "Data"));
        const std::string name = Str(host, Get(host, data, "Name"));
        if (name.empty())
            continue;
        const std::string rarity = Str(host, Get(host, data, "Rarity"));
        std::string icon = Str(host, Get(host, data, "Icon"));
        const std::string p = "offers." + std::to_string(n++);
        s.T(p + ".name", Name(name));
        s.T(p + ".info", rarity.empty() ? std::string() : Name(rarity));
        s.T(p + ".icon", icon.empty() ? std::string() : Tex(icon + "_Large"));
        s.T(p + ".frame", RarityFrame(rarity));

        std::string tag;
        int hot = 0;
        const auto linked = std::find_if(linked_.begin(), linked_.end(),
                                         [&](const LinkedUpgrade& u) { return u.trait == name; });
        if (linked != linked_.end()) {
            tag = U(linked->duo ? "duo_tag" : "legend_tag");
            hot = 1;
        } else if (const LinkedUpgrade* u = Unlocks(linked_, owned_, name)) {
            tag = U("unlocks") + Name(u->trait);
            hot = 1;
        } else if (owned_.contains(name)) {
            tag = U("upgrade");
        } else if (Str(host, Get(host, btn, "Type")) == "TransformingTrait") {
            tag = U("exchange");
        } else {
            tag = U("new");
        }
        s.T(p + ".tag", tag);
        offer_src_.push_back({name, data, Name(name), rarity.empty() ? std::string() : Name(rarity),
                              icon.empty() ? std::string() : Tex(icon + "_Large"), RarityFrame(rarity),
                              GodSymbol(god, true), tag});
        s.I(p + ".hot", hot);
        s.I(p + ".cold", 1 - hot); // gates only test non-zero: one flag per look
    }
    s.I("offers.count", n);
    SampleLinked(s, "choice", loot);
}

void Reader::LoadLinkedUpgrades(const EdenDsmodHostApi& host) {
    const std::uint64_t loot = Tbl(Get(host, globals_, "LootData"));
    std::unordered_map<std::string, std::size_t> index;
    LuaReader::ForEachHash(host, loot, [&](std::string_view god, const TV& gv) {
        const std::uint64_t links =
            gv.IsTable() ? Tbl(Get(host, gv.val_u64, "LinkedUpgrades")) : 0;
        LuaReader::ForEachHash(host, links, [&](std::string_view trait, const TV& req) {
            if (!req.IsTable())
                return;
            std::vector<std::vector<std::string>> sets;
            if (auto one = Tbl(Get(host, req.val_u64, "OneOf")))
                sets.push_back(StrArray(host, one));
            if (auto each = Tbl(Get(host, req.val_u64, "OneFromEachSet")))
                for (const auto& set : LuaReader::ReadArray(host, each))
                    if (set.IsTable())
                        sets.push_back(StrArray(host, set.val_u64));
            std::erase_if(sets, [](const auto& set) { return set.empty(); });
            if (sets.empty())
                return;
            auto [it, fresh] = index.try_emplace(std::string(trait), linked_.size());
            if (fresh)
                linked_.push_back({std::string(trait), {}, std::move(sets)});
            linked_[it->second].gods.emplace_back(god);
        });
    });
    // LinkedUpgrades also lists a god's second-tier boons (one prerequisite of the same god): keep
    // only Duos (InheritFrom SynergyTrait) and Legendaries (ShopTier3Trait).
    std::erase_if(linked_, [&](LinkedUpgrade& u) {
        const std::uint64_t entry = Tbl(Path(host, globals_, {"TraitData", u.trait}));
        const auto inherit = StrArray(host, Tbl(Get(host, entry, "InheritFrom")));
        const auto has = [&](const char* t) { return std::find(inherit.begin(), inherit.end(), t) != inherit.end(); };
        if (inherit.empty()) { // TraitData not readable: two gods is a Duo, one is not shown
            u.duo = u.gods.size() > 1;
            return !u.duo;
        }
        u.duo = has("SynergyTrait");
        return !u.duo && !has("ShopTier3Trait");
    });
    // Cache the icons now: SampleLinked runs without the host.
    for (const auto& u : linked_) {
        Trait(host, u.trait);
        for (const auto& set : u.sets) // the detail panel shows each prerequisite's icon
            for (const auto& t : set)
                Trait(host, t);
    }
}

void Reader::SampleLinked(Snapshot& s, const char* prefix, const std::string& only_god) {
    struct Row {
        const LinkedUpgrade* u;
        int met;
        int state; // 0 partial, 1 available now, 2 owned
    };
    std::vector<Row> rows;
    for (const auto& u : linked_) {
        if (!only_god.empty() && std::find(u.gods.begin(), u.gods.end(), only_god) == u.gods.end())
            continue;
        const int met = SetsMet(u, owned_);
        const bool owned = owned_.contains(u.trait);
        if (met == 0 && !owned)
            continue;
        rows.push_back({&u, met, owned ? 2 : met == static_cast<int>(u.sets.size()) ? 1 : 0});
    }
    // Available first, then closest to unlocking, owned last.
    std::stable_sort(rows.begin(), rows.end(), [](const Row& a, const Row& b) {
        const int ra = a.state == 1 ? 0 : a.state == 0 ? 1 : 2;
        const int rb = b.state == 1 ? 0 : b.state == 0 ? 1 : 2;
        return ra != rb ? ra < rb : a.met > b.met;
    });

    int n = 0;
    auto& src = std::string_view(prefix) == "duos" ? duo_src_ : choice_src_;
    src.clear();
    for (const auto& r : rows) {
        if (n == kMaxRows)
            break;
        src.push_back(r.u);
        const std::string p = std::string(prefix) + "." + std::to_string(n++);
        s.T(p + ".name", Name(r.u->trait));

        std::string kind = U(r.u->duo ? "duo" : "legendary") + "  ·  ";
        for (std::size_t g = 0; g < r.u->gods.size(); ++g)
            kind += (g ? " / " : "") + Name(r.u->gods[g]);
        s.T(p + ".kind", kind);

        std::string need;
        for (const auto& set : r.u->sets) {
            if (std::any_of(set.begin(), set.end(), [&](const auto& t) { return owned_.contains(t); }))
                continue;
            need += need.empty() ? U("missing") : std::string("  +  ");
            for (std::size_t i = 0; i < set.size(); ++i)
                need += (i ? U("or") : std::string()) + Name(set[i]);
        }
        s.T(p + ".need", r.state == 2 ? U("owned") : r.state == 1 ? U("avail") : need);
        s.T(p + ".progress", std::to_string(r.met) + "/" + std::to_string(r.u->sets.size()));
        const auto it = traits_.find(r.u->trait);
        s.T(p + ".icon", it != traits_.end() && !it->second.icon.empty()
                             ? Tex(it->second.icon + "_Large") : std::string());
        s.T(p + ".g1", GodSymbol(GodOf(r.u->gods[0]), true));
        s.T(p + ".g2", r.u->gods.size() > 1 ? GodSymbol(GodOf(r.u->gods[1]), true) : std::string());
        s.I(p + ".avail", r.state == 1 ? 1 : 0); // row highlight gates (gates are non-zero tests)
        s.I(p + ".owned", r.state == 2 ? 1 : 0);
        s.I(p + ".wait", r.state == 0 ? 1 : 0);
    }
    s.I(std::string(prefix) + ".count", n);
    s.I(std::string(prefix) + ".none", n == 0);
}

} // namespace Hades1
