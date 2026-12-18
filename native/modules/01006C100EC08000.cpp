// SPDX-License-Identifier: GPL-3.0-or-later
//
// Minecraft Dungeons companion module, title 01006C100EC08000, game 1.17.0.0 (main build ID 13F573E3017996E41E3018A128EA6944).
//
// What it does: reads the game's HUD (the three artifact slots with ready / in use / cooldown, special arrows, health, potion, arrows,
// emeralds, level and XP), the level's map with its pins and the objective marker, and draws a loading screen while a level loads. The
// art and the font come from the player's own game files at run time. Everything is read only EXCEPT the optional dock hider
// (mcd_hide.h): three fields of the game's own bottom HUD, written only while the page's switch is on and always restored. All of it,
// and the only call of the host's write function, is in mcd_hide.cpp.
//
//  1. Build gate: supports_build() and create() accept only this build (mcd_ue.h, BuildIdMatches).
//  2. Waits for the engine's name table, sweeps the object array once for classes, then runs the self-check (the checks that the
//     class index and the engine chain are right) and publishes its result as text.
//  3. Walks GEngine -> GameViewport -> GameInstance -> LocalPlayers[0] -> PlayerController -> Pawn, by property name when the
//     class index has the names and by the verified fixed offset otherwise, and cross-checks the two.
//  4. Discovery mode: logs and publishes the property list (name, type, offset) of a list of class names, so the right
//     names can be picked on the first device run. The list comes from "mcd_discover" in the manifest or the default below.
//  5. HUD values:
//       health, max health, souls, max souls   plain floats on the attribute sets of the pawn's ability system component
//       xp, level, xp_pm                       PlayerExperienceComponent.mXp (int32) and the game's level curve
//       arrows                                 ItemSlot.Count of the ArrowItemSlot component
//       art1..art3 / potion cooldown, present  the active gameplay effect whose tag is the slot's cooldown tag
//       emeralds                               the save-data vector, through a key the first device run confirmed
//       art1..art3 usable                      the game's own hotbar widget: its greyed-out byte
//       art1..art3 / potion name               the item's internal id (ItemInstance.ItemIdName), made readable by rule
//     Every property is resolved by name (mcd_ue.h Hud, kCandidates below); the static offset is a cross-check that shows up in
//     the diagnostics. A value that cannot be read is published as kAbsent (-2000000000) once it has been published before, so
//     the host never keeps showing an old number. mcd.<k>.unconfirmed = 1 is published only for a value whose source is still
//     unconfirmed; since the first device run that is none (arrows and emeralds matched the game's HUD).
#include <algorithm>
#include <atomic>
#include <cctype>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <exception>
#include <memory>
#include <mutex>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

#include "core/mods/dsmod_module_abi.h"
#include "core/mods/modules/dsmod_module_sdk.h"
#include "mcd_art.h"
#include "mcd_hide.h"
#include "mcd_loading_art.h"
#include "mcd_loadwatch.h"
#include "mcd_map.h"
#include "mcd_mapview.h"
#include "mcd_rates.h"
#include "mcd_ue.h"

namespace {

// the page face has lower case: the module's short sentences (state, hide reason) start with a capital
std::string Sentence(std::string s) {
    if (!s.empty() && s[0] >= 'a' && s[0] <= 'z')
        s[0] = static_cast<char>(s[0] - 32);
    return s;
}

using u32 = std::uint32_t;
using u64 = std::uint64_t;

constexpr u64 kTitleId = UINT64_C(0x01006C100EC08000);

// The value the manifest reads as "absent": its presence expressions are `value > -1000000000`.
constexpr std::int64_t kAbsent = -2000000000;

// ---- scalar candidates (class, property) ---------------------------------------------------------------------------------
// Source: the game's generated property tables and its disassembly. Status D = verified
// statically, not on a live process. The previous guesses are gone: level, emeralds and arrows have no property at all
// (level comes from mXp, emeralds from the save data, arrows from the ArrowItemSlot; see mcd_ue.h Hud).
//   AttrSet     the instance is the attribute set of class `holder_name` among ASC.SpawnedAttributes (picked by class name)
//   PawnMember  the instance is the component the pawn's property `holder_name` points at
// `fixed` is the offset the static analysis gives; the property is found by name, and a different offset is reported (and the by-name
// value used).
enum class Holder { AttrSet, PawnMember };
enum class Kind { None, F32, S32 };
struct Candidate {
    const char* key;
    Holder holder;
    const char* holder_name;
    const char* cls;
    const char* prop;
    Kind kind;
    u32 fixed;
    char status;
};
constexpr Candidate kCandidates[] = {
    // GAS attribute sets: plain floats (not FGameplayAttributeData).
    {"health", Holder::AttrSet, "HealthAttributeSet", "HealthAttributeSet", "Health", Kind::F32, 0x30, 'D'},
    {"max_health", Holder::AttrSet, "HealthAttributeSet", "HealthAttributeSet", "MaxHealth", Kind::F32, 0x34, 'D'},
    {"souls", Holder::AttrSet, "ItemAttributeSet", "ItemAttributeSet", "Souls", Kind::F32, 0x4c, 'D'},
    {"max_souls", Holder::AttrSet, "ItemAttributeSet", "ItemAttributeSet", "MaxSouls", Kind::F32, 0x50, 'D'},
    // The only stored XP value; level and progress are computed from it (mcd_ue.h LevelFromXp).
    {"xp", Holder::PawnMember, "PlayerExperienceComponent", "PlayerExperienceComponent", "mXp", Kind::S32, 0x160, 'D'},
};

// Classes dumped by the discovery mode when the manifest does not name its own list ("mcd_discover": ["A", "B"]).
const char* const kDefaultDiscover[] = {
    "Engine",
    "GameViewportClient",
    "GameInstance",
    "DungeonsGameInstance",
    "LocalPlayer",
    "Controller",
    "PlayerController",
    "PlayerControllerBase",
    "BasePlayerState",
    "Pawn",
    "Character",
    "BaseCharacter",
    "PlayerCharacter",
    "HealthAttributeSet",
    "ItemAttributeSet",
    "StatusAttributeSet",
    "HealthComponent",
    "PlayerExperienceComponent",
    "SoulComponent",
    "WalletComponent",
    "EquipmentComponent",
    "ItemStashComponent",
    "DungeonsAbilitySystemComponent",
    "GameplayAttributeData",
    // the live-run items of the static analysis
    "AbilitySystemComponent",
    "ItemSlot",
    "ArrowItemSlot",
    "EffectBasedCooldownProvider",
    "CharacterSerializeComponent",
    "CharacterLazySaveComponent",
    "CharacterSaveData",
    "World",
};

constexpr int kKeyCount = 5;
enum Key { K_HEALTH, K_MAX_HEALTH, K_SOULS, K_MAX_SOULS, K_XP };
const char* const kKeys[kKeyCount] = {"health", "max_health", "souls", "max_souls", "xp"};

// Published channels that must turn into kAbsent when their data goes away.
enum Ch {
    C_HEALTH, C_MAX_HEALTH, C_SOULS, C_MAX_SOULS,            // f64
    C_XP, C_LEVEL, C_XP_PM, C_ARROWS, C_EMERALDS,            // i64
    C_ART1_CD, C_ART2_CD, C_ART3_CD, C_POTION_CD,            // i64
    C_ART1_PRESENT, C_ART2_PRESENT, C_ART3_PRESENT,          // i64
    C_ART1_USABLE, C_ART2_USABLE, C_ART3_USABLE,             // i64, 1 usable, 0 greyed by the game
    C_ART1_ACTIVE, C_ART2_ACTIVE, C_ART3_ACTIVE,             // i64, 1 while the game's own busy (active) frame is shown on the slot
    C_ARROWS_N, C_ARROW_SP, C_ARROW_KIND, C_ARROW_ICON,                // i64: the normal arrows' count; 1 while a quiver's special arrows are the game's counter; their kind (AmmoKind)
    C_N
};
struct ChanDef {
    const char* key;
    bool is_float;
};
constexpr ChanDef kChan[C_N] = {
    {"mcd.health", true}, {"mcd.max_health", true}, {"mcd.souls", true}, {"mcd.max_souls", true},
    {"mcd.xp", false}, {"mcd.level", false}, {"mcd.xp_pm", false}, {"mcd.arrows", false}, {"mcd.emeralds", false},
    {"mcd.art1.cd", false}, {"mcd.art2.cd", false}, {"mcd.art3.cd", false}, {"mcd.potion.cd", false},
    {"mcd.art1.present", false}, {"mcd.art2.present", false}, {"mcd.art3.present", false},
    {"mcd.art1.usable", false}, {"mcd.art2.usable", false}, {"mcd.art3.usable", false},
    {"mcd.art1.active", false}, {"mcd.art2.active", false}, {"mcd.art3.active", false},
    {"mcd.arrows_n", false}, {"mcd.arrow.sp", false}, {"mcd.arrow.kind", false}, {"mcd.arrow.icon", false},
};

struct Slot {
    bool resolved{};
    int row{-1};
    u64 instance{};
    u64 address{};
    Kind kind{Kind::None};
    std::string src;
    double value{};
    u64 until{}; // sample until which `value` is valid (0 = never read)
};

// Pulls the quoted strings of `"key": [ ... ]` out of the manifest JSON. Bounded; no escapes accepted.
void ExtractStringArray(const char* json, const char* key, std::vector<std::string>& out) {
    if (!json)
        return;
    const std::string text(json, strnlen(json, 1u << 20));
    const std::string needle = std::string("\"") + key + "\"";
    std::size_t p = text.find(needle);
    if (p == std::string::npos)
        return;
    p = text.find('[', p + needle.size());
    if (p == std::string::npos)
        return;
    const std::size_t end = text.find(']', p);
    if (end == std::string::npos)
        return;
    while (out.size() < 64) {
        const std::size_t a = text.find('"', p + 1);
        if (a == std::string::npos || a > end)
            break;
        const std::size_t b = text.find('"', a + 1);
        if (b == std::string::npos || b > end)
            break;
        const std::string s = text.substr(a + 1, b - a - 1);
        bool ok = !s.empty() && s.size() <= 64;
        for (const char c : s)
            ok = ok && (std::isalnum(static_cast<unsigned char>(c)) || c == '_');
        if (ok)
            out.push_back(s);
        p = b;
    }
}

bool BoolFromJson(const char* json, const char* key, bool fallback) {
    if (!json)
        return fallback;
    const std::string text(json, strnlen(json, 1u << 20));
    const std::string needle = std::string("\"") + key + "\"";
    std::size_t p = text.find(needle);
    if (p == std::string::npos)
        return fallback;
    p = text.find(':', p);
    if (p == std::string::npos)
        return fallback;
    while (++p < text.size() && (text[p] == ' ' || text[p] == '\t'))
        ;
    if (text.compare(p, 4, "true") == 0)
        return true;
    if (text.compare(p, 5, "false") == 0)
        return false;
    return fallback;
}

enum class Phase { WaitNames, Indexing, Check, Run, Refused };

// What read_romfs needs, kept from any host pointer seen (the callbacks that run off the sampling thread get a worker copy; the
// font decode gets none). The function pointer and userdata are stable for the life of the instance; the lock only guards the
// two stores, never the read itself (the host serialises reads on its own).
struct RomfsRef {
    std::mutex mu;
    void* userdata{};
    std::size_t (*read)(void*, const char*, std::uint64_t, void*, std::size_t){};
    void Set(const EdenDsmodHostApi& h) {
        std::lock_guard<std::mutex> lk(mu);
        userdata = h.userdata;
        read = h.read_romfs;
    }
    std::size_t Read(const std::string& path, std::uint64_t off, void* out, std::size_t n) {
        void* u;
        std::size_t (*r)(void*, const char*, std::uint64_t, void*, std::size_t);
        {
            std::lock_guard<std::mutex> lk(mu);
            u = userdata;
            r = read;
        }
        return r ? r(u, path.c_str(), off, out, n) : 0;
    }
};

constexpr std::uint32_t kIconPxDefault = 74; // the item icon's size on the page, in canvas pixels (the manifest's "mcd_icon_px" overrides it)
constexpr std::uint32_t kGreyPercent = 55;   // brightness of the greyed icon (cooling or unusable slot), percent of its luma


struct Instance {
    EdenDsmodHostApi host{}; // a copy: the Reflection points into it, and the callback's host pointer is borrowed
    McdUe::Roots roots{};
    McdUe::Reflection ue;
    McdUe::Hud hud{ue};
    Phase phase{Phase::WaitNames};
    std::shared_ptr<RomfsRef> romfs{std::make_shared<RomfsRef>()};
    std::unique_ptr<McdArt::Art> art;
    std::unique_ptr<McdHide::HudHider> hider;
    bool hud_ok_{}, drawing_{};
    u64 tick_n{};
    bool build_ok{};
    bool core_ok{};
    bool publish_candidates{true};
    u64 samples{};
    double sample_us_avg{};
    // where a sample's time goes. The longest samples of a 30 s window name their sections (log and Diagnostics), so a spike in the
    // host's 30 s line can be told apart from the host's own work (a /proc/self/maps parse, the page redraw) on the next run.
    // every section has a budget of its own time and two counters. `over`: the section's own time (its time minus the reads that each took 1 ms
    // or more: those are the host's, see Reflection::Read) was above the budget, which is a bug in the module. `stall`: the section was above the budget only
    // because of such slow reads: a host or kernel stall the module cannot bound without a host change.
    enum Sec { S_INDEX, S_CHAIN, S_HUD, S_SLOTS, S_CHECK, S_HIDE_SCAN, S_DIAG, S_DISC, S_PUBLISH, S_HIDE_TICK, S_N };
    static constexpr const char* kSecName[S_N] = {"index", "chain", "hud", "slots", "check", "hide scan", "diag", "discover", "publish", "hide tick"};
    static constexpr const char* kSecKey[S_N] = {"index", "chain", "hud", "slots", "check", "hscan", "diag", "disc", "pub", "htick"};
    static constexpr double kSecBudgetUs[S_N] = {1200, 1000, 1500, 600, 1000, 1500, 600, 600, 800, 500};
    double sec_us[S_N]{}, sec_slow_us[S_N]{}, sec_max[S_N]{}, sec_max_pub[S_N]{};
    u64 sec_over[S_N]{}, sec_stall[S_N]{};
    // where the reads go. Each module read is three reads on the Peanuts host,
    // so reads are the cost of a tick. Per section: the reads and the microseconds of this sample, and their sums over the 30 s window (the window line prints the averages).
    u64 sec_reads[S_N]{}, sec_reads_sum[S_N]{}, sec_reads_max[S_N]{}, win_reads_total{}, win_reads_worst{}, win_calls{};
    double sec_us_sum[S_N]{};
    u64 ReadsNow() const { return ue.stats().ok + ue.stats().bad; }
    struct SecTimer {
        Instance& in;
        Sec s;
        McdUe::s64 t0{McdUe::NowUs()};
        u64 slow0, reads0;
        SecTimer(Instance& i, Sec sec) : in(i), s(sec), slow0(i.ue.SlowReadUs()), reads0(i.ReadsNow()) {}
        ~SecTimer() {
            in.sec_us[s] += static_cast<double>(McdUe::NowUs() - t0);
            in.sec_slow_us[s] += static_cast<double>(in.ue.SlowReadUs() - slow0);
            in.sec_reads[s] += in.ReadsNow() - reads0;
        }
    };
    // The one heavy slot per sample: the sections that read many uncached objects (the chain / index / check / discovery group, the HUD reader's
    // structure and widget pass and effect walk, the dock hider's selection) share it, so no sample runs two of them. The start of the rotation
    // moves every sample, so none starves; a section that was due and not granted counts in heavy_deferred.
    enum Lane { L_CORE, L_HUD, L_HIDE, L_N };
    u64 heavy_deferred[L_N]{};
    bool index_pending{}, chain_pending{}, check_pending{}, disc_pending{};
    double max_cur_us{}, max_pub_us{};
    std::string max_cur_what, max_pub_what;
    int slow_logged{};
    static constexpr double kSlowSampleUs = 4000;   // a sample over this is logged with its sections (at most 40 lines a run)
    static constexpr u64 kMaxWindow = 1800;          // samples (30 s) per longest-sample window
    void EndSample(double us, const char* kind, bool counts, u64 reads_total = 0) {
        std::string what;
        ++win_calls;
        win_reads_total += reads_total;
        win_reads_worst = std::max(win_reads_worst, reads_total);
        for (int i = 0; i < S_N; ++i) {
            sec_reads_sum[i] += sec_reads[i];
            sec_reads_max[i] = std::max(sec_reads_max[i], sec_reads[i]);
            sec_us_sum[i] += sec_us[i];
            if (sec_us[i] > sec_max[i])
                sec_max[i] = sec_us[i];
            if (sec_us[i] > kSecBudgetUs[i]) {
                if (sec_us[i] - sec_slow_us[i] > kSecBudgetUs[i])
                    ++sec_over[i];
                else
                    ++sec_stall[i];
            }
            if (sec_us[i] >= 500)
                what += std::string(what.empty() ? "" : " ") + kSecName[i] + " " + std::to_string(static_cast<double>(static_cast<long long>(sec_us[i] / 100 + 0.5)) / 10.0).substr(0, 5) + " ms" +
                        (sec_slow_us[i] >= 1000 ? " (" + std::to_string(static_cast<long long>(sec_slow_us[i] / 1000)) + " ms in slow reads)" : std::string{});
        }
        if (us > max_cur_us) {
            max_cur_us = us;
            max_cur_what = std::string(kind) + " " + (what.empty() ? "no section over half a ms" : what);
        }
        if (us > kSlowSampleUs && slow_logged < 40) {
            ++slow_logged;
            Logf(std::string("slow ") + kind + " " + std::to_string(static_cast<long long>(us)) + " us: " + (what.empty() ? "no section over half a ms" : what));
        }
        for (int i = 0; i < S_N; ++i) {
            sec_us[i] = sec_slow_us[i] = 0;
            sec_reads[i] = 0;
        }
        if (counts)
            TrackAges();
        if (counts && ++window_n >= kMaxWindow) {
            window_n = 0;
            {
                std::string ages;
                for (int i = 0; i < A_N; ++i) {
                    ages += std::string(ages.empty() ? "" : ", ") + kAgeName[i] + " " + std::to_string(static_cast<long long>(age_max[i])) + " ms";
                    age_max[i] = 0;
                }
                Logf("value age (the longest since the last read, 30 s window): " + ages);
                Logf("hud " + hud.DiagRebuild()); // silence of the rebuild lines can be told from "did not run"
            }
            max_pub_us = max_cur_us;
            max_pub_what = max_cur_what;
            max_cur_us = 0;
            max_cur_what.clear();
            std::string line;
            for (int i = 0; i < S_N; ++i) {
                sec_max_pub[i] = sec_max[i];
                if (sec_max[i] > 0)
                    line += std::string(line.empty() ? "" : "; ") + kSecName[i] + " max " + std::to_string(static_cast<long long>(sec_max[i])) + "/" + std::to_string(static_cast<long long>(kSecBudgetUs[i])) +
                            " us over " + std::to_string(sec_over[i]) + " stall " + std::to_string(sec_stall[i]);
                sec_max[i] = 0;
            }
            {   // the text is built here once per window, over and stall counts included
                int order[S_N];
                for (int i = 0; i < S_N; ++i)
                    order[i] = i;
                std::sort(order, order + S_N, [&](int a, int b) { return sec_max_pub[a] > sec_max_pub[b]; });
                std::string worst;
                for (int k = 0; k < 3; ++k) {
                    const int i = order[k];
                    if (sec_max_pub[i] <= 0)
                        break;
                    worst += std::string(worst.empty() ? "" : " ") + kSecKey[i] + " " + std::to_string(static_cast<long long>(sec_max_pub[i])) + " of " +
                             std::to_string(static_cast<long long>(kSecBudgetUs[i])) + " over " + std::to_string(sec_over[i]) + " stall " + std::to_string(sec_stall[i]);
                }
                sec_text = McdUe::DiagSafe(worst, 120);
            }
            {   // the average cost of a call, section by section: module reads and microseconds (the max is in the line below)
                std::string avg;
                u64 in_sections = 0;
                const double n = win_calls ? static_cast<double>(win_calls) : 1.0;
                char buf[96];
                for (int i = 0; i < S_N; ++i) {
                    in_sections += sec_reads_sum[i];
                    if (sec_reads_sum[i] == 0 && sec_us_sum[i] < 1)
                        continue;
                    std::snprintf(buf, sizeof buf, "%s%s %.1f r %.0f us (worst %llu r)", avg.empty() ? "" : "; ", kSecKey[i], static_cast<double>(sec_reads_sum[i]) / n, sec_us_sum[i] / n,
                                  static_cast<unsigned long long>(sec_reads_max[i]));
                    avg += buf;
                }
                std::snprintf(buf, sizeof buf, "%.1f reads a call (worst %llu), %.1f outside the sections", static_cast<double>(win_reads_total) / n, static_cast<unsigned long long>(win_reads_worst),
                              static_cast<double>(win_reads_total > in_sections ? win_reads_total - in_sections : 0) / n);
                Logf(std::string("reads per call over ") + std::to_string(win_calls) + " calls: " + buf + "; by section: " + avg);
                for (int i = 0; i < S_N; ++i)
                    sec_reads_sum[i] = sec_reads_max[i] = 0, sec_us_sum[i] = 0;
                win_reads_total = win_reads_worst = win_calls = 0;
            }
            const McdUe::ReadStats& rs = ue.stats();
            Logf("sections (30 s window, max / budget, counts since start): " + line + "; reads slow(>=0.25 ms) " + std::to_string(rs.slow_reads) + " (" + std::to_string(rs.slow_us / 1000) +
                 " ms), longest read " + std::to_string(rs.max_read_us) + " us; heavy slot deferred core " + std::to_string(heavy_deferred[L_CORE]) + " hud " +
                 std::to_string(heavy_deferred[L_HUD]) + " hide " + std::to_string(heavy_deferred[L_HIDE]));
        }
    }
    // the age of each value when the page could take it: time since the last successful read, the largest seen in the window (logged with the sections line)
    enum { A_HEALTH, A_SOULS, A_WALK, A_USABLE, A_ARROWS, A_N };
    static constexpr const char* kAgeName[A_N] = {"health", "souls", "cooldown walk", "usable", "arrows"};
    McdUe::s64 stamp[A_N]{};
    McdUe::s32 last_arrows{-2};
    int arrow_logs{};
    double age_max[A_N]{};
    void TrackAges() {
        const McdUe::s64 now = McdUe::NowUs();
        for (int i = 0; i < A_N; ++i)
            if (stamp[i] > 0 && chain.pawn != 0)
                age_max[i] = std::max(age_max[i], static_cast<double>(now - stamp[i]) / 1000.0);
    }
    u64 age_usable_reads{}, age_walks{}; // what the unpaced path last counted, for the value age stamps
    u64 window_n{};
    std::string sec_text{"first 30 s window running"}; // the window's worst three sections, fixed at the window's end

    std::string state{"starting"}, check_summary, index_text;
    McdUe::SelfCheckResult check;
    McdUe::ChainOffsets offsets;
    McdUe::PlayerChain chain;
    std::string last_failed_at{"?"}, pawn_class;
    u64 last_pawn{};
    McdUe::ObjectIdent last_pawn_id;
    bool last_pawn_id_ok{};
    // the loading screen (mcd_loadwatch.h decides when, mcd_loading_art.h draws). Off with the manifest's "mcd_load_screen": 0.
    bool load_enabled{true};
    McdLoad::Watch load_watch;
    std::uint64_t pawn_change_seq{}, pawn_change_seen{}; // bumped by ChainStep when the pawn is a different object (an identity change, or another address while one was there)
    std::int64_t load_poll_at{}, load_start_ms{-1}, load_shown_ms{-1};
    bool load_hero_ok{};
    std::int32_t load_hx{}, load_hy{};
    bool load_prev_show{};
    McdLoad::Kind load_prev_kind{McdLoad::Kind::None};
    bool load_ready_logged{};
    static constexpr std::int64_t kArrowZeroHoldMs = 6000; // an arrow count of 0 is not shown for this long after a load or a new hero
    std::int64_t arrow_zero_until{};
    // the game's loading state, read every sample (ReadLoadingState)
    std::int64_t ls_now{-1};                  // -1 not readable, else 0 Idle, 1 Loading, 2 TearingDown
    std::int64_t ls_changed_ms{-1};           // clock of the last change (or of the first read)
    u64 ls_obj{};                             // the LoadingScreenInitializer last seen (identity checked once, when it changes)
    bool ls_obj_ok{};
    std::optional<std::size_t> ls_off_gi, ls_off_state;
    std::int64_t ls_find_at{}, ls_poll_at{};
    std::uint64_t load_world_base{};
    int ls_log_lines{};
    std::int64_t pawn_ctl_change_ms{-1};      // clock of the last change of the pawn or controller (for the log line of a state change)
    bool pawn_ctl_prev_pawn{}, pawn_ctl_prev_ctl{};
    bool arrow_wait_ls{};                     // after a load: the arrow hold counts from the state going to 0
    std::int64_t arrow_wait_until{};
    // the log-only probe of the game's own loading state, see ProbeLoading
    std::int64_t probe_until_ms{}, probe_next_ms{};
    int probe_lines{};
    std::string probe_last;
    // the logo: the asset worker thread sets these when it serves McdLoad::kLogoKey; Sample reads them
    std::atomic<int> logo_state{0};              // 0 not read yet, 1 ready, 2 unavailable (the player's files have no such texture, or it does not decode)
    std::atomic<int> logo_fails{0};
    std::atomic<std::int64_t> logo_ready_at{-1}; // clock ms of the first successful read
    std::atomic<std::int64_t> logo_us{0};        // how long the read and decode took
    int logo_logged{0};

    Slot slots[kKeyCount];
    u64 retry_at[kKeyCount]{};
    // the pacing (mcd_rates.h). `period` ticks between two passes; a section whose pass is not due makes no game read and its last values are published again.
    u64 period{McdRates::PeriodFor(McdRates::kDefaultSampleHz)};
    u64 health_every{McdRates::kHealthEvery};
    unsigned hud_parts{};   // the parts of the HUD pass that are due (bit k = part k, see Hud::TickPart)
    bool slots_due{}, health_due{};
    std::unique_ptr<McdMapView::View> mapview; // the map tab (reads only; no read at all while the page is not "map")
    std::unique_ptr<McdMap::Probe> probe; // the log-only map probe (manifest "mcd_map_probe": 1; never written to the game)
    bool index_behind_known{};
    std::int64_t index_behind{};
    u64 slot_pass{};
    u64 paced_ticks{}, unpaced_ticks{};
    int resolve_cursor{};
    std::string cand_mismatch; // "Class Prop" of scalar rows whose by-name offset differs from the static analysis
    bool ever[C_N]{};          // published at least once: from then on an unreadable value is published as kAbsent

    // texts for the *.diag keys: letters, digits and spaces only (the host's built-in font drops other characters)
    std::string diag_state, diag_check, diag_chain_offsets, diag_disc, diag_hud, diag_cd, diag_offsets, diag_hud_check, last_hud_check;
    std::string diag_state_src;
    std::string diag_usable, diag_events;
    std::string name_text[McdUe::kSlotCount]; // the last published readable name per slot ("" = none)
    bool name_published[McdUe::kSlotCount]{};
    // item icons: the raw item id each slot last had, the key published for it ("" = none), and a counter that moves with the key
    struct IconState {
        std::string raw, key, diag;
        bool resolved{}, published{};
        std::int64_t gen{};
    };
    IconState icon[McdUe::kSlotCount];
    std::uint32_t icon_px{kIconPxDefault};
    std::string art_index_text, art_font_text;
    bool art_hud_decided{}, art_hud_ok{};
    std::chrono::steady_clock::time_point t_create{std::chrono::steady_clock::now()};
    std::int64_t art_ready_at_ms{}, art_font_at_ms{};
    bool art_font_logged{};
    std::int64_t MsSinceCreate() const { return std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - t_create).count(); }
    u64 events_logged{};

    std::vector<std::string> discover;
    std::size_t disc_next{};
    struct Dump {
        std::string cls, props;
    };
    std::vector<Dump> dumps;

    void Log(const char* msg) {
        if (host.log)
            host.log(host.userdata, EDEN_DSMOD_LOG_INFO, msg);
    }
    void Logf(const std::string& s) { Log(("[mcd] " + s).c_str()); }

    void Init(const EdenDsmodHostApi& h, const char* config_json) {
        host = h;
        romfs->Set(h);
        art = std::make_unique<McdArt::Art>([r = romfs](const std::string& path, std::uint64_t off, void* out, std::size_t n) { return r->Read(path, off, out, n); });
        build_ok = dsmod_sdk::HostAbiMatches(&h) && McdUe::FixedRoots(h, roots);
        publish_candidates = BoolFromJson(config_json, "mcd_candidates", true);
        load_enabled = McdArt::UintFromJson(config_json, "mcd_load_screen", 0, 1, 1) == 1; // default on; the generator's --no-loading-screen writes 0 and leaves the widgets out
        ExtractStringArray(config_json, "mcd_discover", discover);
        icon_px = McdArt::UintFromJson(config_json, "mcd_icon_px", 16, 256, kIconPxDefault);
        // how often the game is read (1..60 a second; a value outside is clamped; none = 3)
        period = McdRates::PeriodFor(McdArt::UintFromJson(config_json, "mcd_sample_hz", McdRates::kMinSampleHz, McdRates::kMaxSampleHz, McdRates::kDefaultSampleHz));
        health_every = std::min<u64>(McdRates::kHealthEvery, period);
        hud.SetPeriod(std::max(period, health_every));
        if (build_ok && McdArt::UintFromJson(config_json, "mcd_map_probe", 0, 1, 0) == 1)
            probe = std::make_unique<McdMap::Probe>(ue, &host, [this](const std::string& s) { Logf(s); });
        if (build_ok && McdArt::UintFromJson(config_json, "mcd_map", 0, 1, 1) == 1) {
            mapview = std::make_unique<McdMapView::View>(
                ue, &host, [this](const std::string& s) { Logf(s); },
                [this](const std::string& tex, int w, int hh, McdMapView::Sprite& out, std::string* why) {
                    McdArt::Image img;
                    if (!art || !art->LoadTexture(tex, -1, static_cast<std::uint32_t>(w), static_cast<std::uint32_t>(hh), img, why) || !img.Valid()) {
                        if (why && why->empty())
                            *why = art ? "no picture" : "no art layer";
                        return false;
                    }
                    out.w = static_cast<int>(img.w);
                    out.h = static_cast<int>(img.h);
                    out.rgba.assign(img.rgba.begin(), img.rgba.end());
                    return out.Valid();
                });
            mapview->SetPeriod(period);
            mapview->SetProbe(probe != nullptr); // the map probe variant logs every pin component met
        }
        ue.SetChainRecheck(period > 1 ? 4 : 1);
        Logf("read rates: the game is read every " + std::to_string(period) + " ticks (" + std::to_string(McdRates::kTickHz / period) + " a second), health every " + std::to_string(health_every) + " ticks; no read on the ticks in between");
        {
            McdHide::Config hc = McdHide::ParseConfig(config_json);
            if (!build_ok)
                hc.stage = 0; // another build: the hider never runs (the module is refused anyway)
            hider = std::make_unique<McdHide::HudHider>(ue, host, std::move(hc));
            hider->SetSoloEvery(period);
            hud.SetPathProbe(hider->stage() == 0); // the log-only and probe variants run the pass over the object array beside the path, to compare them
            Logf("dock hider: stage " + std::to_string(hider->stage()) + (hider->stage() == 0 ? " (log only, writes nothing)" : hider->stage() == 1 ? " (root widget visibility, with the page's switch on)" : " (root widget visibility and the plate byte, with the page's switch on)") +
                 (hider->config().problem.empty() ? std::string{} : "; " + hider->config().problem));
        }
        if (discover.empty())
            for (const char* c : kDefaultDiscover)
                discover.push_back(c);
        if (!build_ok) {
            phase = Phase::Refused;
            state = "refused: not build 13F573E3017996E41E3018A128EA6944";
            Logf(state);
        }
    }

    // ---- scalar resolution ---------------------------------------------------------------------------------------
    bool ResolveSlot(int key) {
        Slot& s = slots[key];
        for (std::size_t row = 0; row < sizeof kCandidates / sizeof kCandidates[0]; ++row) {
            const Candidate& c = kCandidates[row];
            if (std::string(c.key) != kKeys[key])
                continue;
            const auto info = ue.FindPropertyInfo(c.cls, c.prop); // by name
            if (!info)
                continue;
            Kind kind = Kind::None;
            if (info->type == "FloatProperty")
                kind = Kind::F32;
            else if (info->type == "IntProperty")
                kind = Kind::S32;
            if (kind != c.kind) { // not the type the static analysis says: fail closed
                Logf(std::string("candidate ") + c.cls + "." + c.prop + " is " + info->type + ", not what the reader expects: not used");
                continue;
            }
            const u64 inst = c.holder == Holder::AttrSet ? hud.HolderAttrSet(c.holder_name) : hud.HolderPawnMember(c.holder_name);
            if (!inst)
                continue;
            if (info->offset != c.fixed) {
                Logf(std::string("MISMATCH ") + c.cls + "." + c.prop + " by name " + std::to_string(info->offset) + ", FINDINGS " + std::to_string(c.fixed) +
                     " (by-name value used)");
                if (cand_mismatch.find(c.prop) == std::string::npos)
                    cand_mismatch += std::string(cand_mismatch.empty() ? "" : " ") + c.cls + " " + c.prop;
            }
            s = {};
            s.resolved = true;
            s.row = static_cast<int>(row);
            s.instance = inst;
            s.address = inst + info->offset;
            s.kind = kind;
            s.src = std::string(c.cls) + "." + c.prop;
            Logf(std::string(kKeys[key]) + " <- " + s.src + " (" + info->type + ", FINDINGS status " + c.status + ") at " + std::to_string(info->offset));
            return true;
        }
        return false;
    }

    // ticks a scalar stays valid after its last good read: at least the old six, and two reads of its own rate and a little more
    u64 HoldFor(int key) const {
        const u64 every = (key == K_HEALTH || key == K_MAX_HEALTH) ? health_every : period;
        return std::max<u64>(McdUe::Hud::kHoldScalar, 2 * every + 2);
    }
    // health and its maximum (and souls and its maximum) sit next to each other in their attribute set: one read of both floats (checked twice, as every scalar is)
    bool ReadPair(int ka, int kb) {
        Slot &a = slots[ka], &b = slots[kb];
        if (!a.resolved || !b.resolved || a.kind != Kind::F32 || b.kind != Kind::F32 || b.address != a.address + 4)
            return false;
        struct Two {
            float a, b;
        } v{};
        if (ue.Stable(a.address, v) && std::isfinite(v.a) && std::fabs(v.a) < 1e9f && std::isfinite(v.b) && std::fabs(v.b) < 1e9f) {
            a.value = v.a;
            a.until = samples + HoldFor(ka);
            b.value = v.b;
            b.until = samples + HoldFor(kb);
        }
        return true;
    }
    void ReadSlot(Slot& s) {
        const int key = static_cast<int>(&s - slots);
        switch (s.kind) {
        case Kind::F32: {
            float v = 0;
            if (ue.Stable(s.address, v) && std::isfinite(v) && std::fabs(v) < 1e9f) {
                s.value = v;
                s.until = samples + HoldFor(key);
            }
            break;
        }
        case Kind::S32: {
            McdUe::s32 v = 0;
            if (ue.Stable(s.address, v)) {
                s.value = v;
                s.until = samples + HoldFor(key);
            }
            break;
        }
        case Kind::None:
            break;
        }
    }
    bool SlotValid(int k) const { return slots[k].resolved && slots[k].until != 0 && samples <= slots[k].until; }

    // ---- discovery -----------------------------------------------------------------------------------------------
    void DiscoverOne() {
        const std::string name = discover[disc_next++];
        const u64 cls = ue.FindClass(name);
        if (!cls) {
            Logf("disc " + name + ": class not found (not loaded, or another name)");
            dumps.push_back({name, "(class not found)"});
            return;
        }
        std::vector<McdUe::PropInfo> props;
        const bool complete = ue.WalkProperties(cls, false, [&](const McdUe::PropInfo& p) {
            if (props.size() >= 512)
                return false;
            props.push_back(p);
            return true;
        });
        const u64 super = ue.Super(cls);
        u32 size = 0;
        ue.Get(cls + McdUe::Off::StructSize, size);
        Logf("disc " + name + " super " + ue.ObjectName(super) + " size " + std::to_string(size) + " own properties " + std::to_string(props.size()) +
             (complete ? "" : " (INCOMPLETE chain)"));
        std::string compact;
        for (const McdUe::PropInfo& p : props) {
            std::string extra = ue.DescribeExtra(p);
            if (p.type == "BoolProperty")
                extra = "byte+" + std::to_string(p.bool_byte_offset) + " mask 0x" + std::to_string(p.bool_field_mask);
            char line[256];
            std::snprintf(line, sizeof line, "disc %s.%s %s off=0x%X size=%u dim=%u %s", name.c_str(), p.name.c_str(), p.type.c_str(), p.offset,
                          p.element_size, p.array_dim, extra.c_str());
            Logf(line);
            if (compact.size() < 900) {
                char item[96];
                std::snprintf(item, sizeof item, "%s:%s@%X;", p.name.c_str(), p.type.substr(0, p.type.size() - 8).c_str(), p.offset);
                compact += item;
            }
        }
        dumps.push_back({name, compact.empty() ? std::string("(no own properties)") : compact});
    }

    // ---- the sample ----------------------------------------------------------------------------------------------
    // A value that is valid is published; one that is not is published as kAbsent once it has been published before.
    void PutI(Ch c, bool valid, std::int64_t v) {
        if (!valid && !ever[c])
            return;
        ever[c] = true;
        host.publish_i64(host.userdata, kChan[c].key, valid ? v : kAbsent);
    }
    // the special arrow's picture at the three sizes of the hexagon's five arrows, read at run time from the player's own files (crop keys of the art layer). Published only for a kind whose texture the
    // index holds and the art layer decodes (checked against this install); for any other kind nothing is published and the page keeps the normal arrow with the right number, never a wrong type.
    struct AmmoArt {
        const char* tex;
        int w, h; // the part of the texture that holds the picture
    };
    static const AmmoArt* AmmoArtOf(int kind) {
        static const AmmoArt fire{"Actors/Items/BurningArrow/T_BurningArrow_AmmoIcon", 80, 165};
        static const AmmoArt thunder{"Content_DLC4/Actors/Items/ThunderingArrow/T_ThunderingArrow_AmmoIcon", 80, 165};
        static const AmmoArt voidarrow{"Content_DLC6/Actors/Items/VoidArrow/T_VoidArrow_AmmoIcon", 80, 165};
        static const AmmoArt poison{"Content_DLC6/Actors/Items/PoisonArrow/T_PoisonArrow_AmmoIcon", 80, 165};
        static const AmmoArt torment{"Actors/Items/TormentQuiver/T_TormentArrowCounter", 128, 256};
        switch (kind) {
        case McdUe::AK_Fire: return &fire;
        case McdUe::AK_Lightning: return &thunder;
        case McdUe::AK_Void: return &voidarrow;
        case McdUe::AK_Poison: return &poison;
        case McdUe::AK_Torment: return &torment;
        default: return nullptr;
        }
    }
    int ammo_icon_state[McdUe::AK_N]{}; // 0 not decided, 1 published, 2 no picture
    bool PutAmmoIcons(int kind) {
        if (kind < 0 || kind >= McdUe::AK_N || !art || !art->IndexReady())
            return false;
        const AmmoArt* a = AmmoArtOf(kind);
        if (ammo_icon_state[kind] == 0) {
            ammo_icon_state[kind] = a && art->HasTexture(a->tex) ? 1 : 2;
            if (ammo_logs_m < 20) {
                ++ammo_logs_m;
                Logf(std::string("ammo picture for ") + McdUe::AmmoKindName(kind) + ": " + (ammo_icon_state[kind] == 1 ? "texture found, shown on the page" : "none, the page keeps the normal arrow with this number"));
            }
        }
        if (ammo_icon_state[kind] != 1)
            return false;
        static const int sz[3][2] = {{14, 30}, {23, 48}, {32, 68}};
        static const char* const keys[3] = {"mcd.arrow.sp_s", "mcd.arrow.sp_m", "mcd.arrow.sp_l"};
        for (int i = 0; i < 3; ++i) {
            const std::string key = std::string("module:mcd:crop:") + a->tex + ":0:0:" + std::to_string(a->w) + ":" + std::to_string(a->h) + ":" + std::to_string(sz[i][0] * 2) + ":" + std::to_string(sz[i][1] * 2);
            host.publish_text(host.userdata, keys[i], key.c_str());
        }
        return true;
    }
    int ammo_logs_m{};
    void PutF(Ch c, bool valid, double v) {
        if (!valid && !ever[c])
            return;
        ever[c] = true;
        host.publish_f64(host.userdata, kChan[c].key, valid ? v : static_cast<double>(kAbsent));
    }
    void PutSrc(const char* base, const char* src, bool unconfirmed) {
        host.publish_text(host.userdata, (std::string(base) + ".src").c_str(), src);
        if (unconfirmed)
            host.publish_i64(host.userdata, (std::string(base) + ".unconfirmed").c_str(), 1);
    }

    void RefreshDiag() {
        if (phase != Phase::Indexing && phase != Phase::WaitNames && phase != Phase::Refused && !index_text.empty()) {
            // the class index keeps up with the object array after its first pass; the text says how far behind it is (thousands; no host log line: not a .diag key)
            const long long behind = std::max<long long>(0, static_cast<long long>(ue.ObjectCount()) - ue.IndexCursor());
            index_text = std::to_string(ue.IndexCursor()) + "/" + std::to_string(ue.ObjectCount()) + " objects, " + std::to_string(ue.IndexedClasses()) + " classes, " +
                         (ue.IndexCaughtUp() ? std::string("caught up") : "behind " + std::to_string(behind / 1000) + " thousand");
        }
        diag_chain_offsets = McdUe::DiagSafe(offsets.Describe());
        diag_hud = hud.DiagStructure();
        diag_cd = hud.DiagCooldown();
        diag_usable = hud.DiagUsable();
        diag_events = hud.DiagEvents();
        const std::string off = "hud " + hud.offsets().Describe() + " candidates " + (cand_mismatch.empty() ? std::string("equal to the static offsets") : cand_mismatch);
        const std::string safe = McdUe::DiagSafe(off);
        if (safe != diag_offsets) {
            diag_offsets = safe;
            Logf("offsets " + off);
        }
        if (!dumps.empty())
            diag_disc = McdUe::DiagSafe(dumps[(samples / 180) % dumps.size()].props);
    }

    void CheckHud() {
        const McdUe::HudCheck hc = hud.Check();
        diag_hud_check = hc.Summary();
        if (diag_hud_check != last_hud_check) {
            last_hud_check = diag_hud_check;
            Logf("hud check " + diag_hud_check);
            const std::string d = hc.Details();
            for (std::size_t p = 0; p < d.size();) {
                const std::size_t e = d.find('\n', p);
                Logf("hud check " + d.substr(p, e == std::string::npos ? std::string::npos : e - p));
                if (e == std::string::npos)
                    break;
                p = e + 1;
            }
            Logf("hud " + hud.DiagStructure());
            Logf("hud cooldown " + hud.DiagCooldown());
        }
    }

    // Every cooldown event and item id the HUD reader saw since the last call goes to the log, oldest first (one line each).
    void DrainEvents() {
        for (const std::string& e : hud.TakeEvents()) {
            if (e.rfind("ammo ", 0) == 0 || e.find(" rebuilt (") != std::string::npos || e.find("REBUILD DISAGREES") != std::string::npos || e.find("rebuild ") != std::string::npos || e.rfind("rebuild:", 0) == 0)
                Logf(e); // the ammo lines have their own limit (120 in the reader), outside the cooldown lines' 400
            else if (++events_logged <= 400)
                Logf(e.rfind("hide: ", 0) == 0 || e.rfind("hudpath: ", 0) == 0 ? e : "cd " + e);
            else if (events_logged == 401)
                Logf("cd event log capped at 400 lines");
        }
    }

    // The item's icon key, published on EVERY sample. The host clears its snapshot of published values before each tick (mod_runtime.cpp:
    // snapshot.texts.clear() ...), so a value published only when it changed is there for one tick and then gone: that is why the an earlier version
    // icons, names and art diagnostics never reached the page although the log said they matched. What changes only when the item
    // changes is the decision (the match is made once per raw id, never on this thread's critical path: the icon index is built by the
    // asset worker, the first image or font request) and the log line; the publication repeats the decision each sample.
    void PutIcon(int slot, const std::string& raw) {
        IconState& s = icon[slot];
        const std::string base = std::string("mcd.") + McdUe::kSlotRows[slot].key;
        if (raw != s.raw) {
            s.raw = raw;
            s.resolved = false;
        }
        if (!s.resolved) {
            std::string key, diag;
            if (raw.empty()) {
                diag = "no item";
            } else {
                const McdArt::IconMatch m = art && art->IndexReady() ? art->MatchIcon(raw, false) : McdArt::IconMatch{"", "wait"};
                if (m.how == "busy" || m.how == "wait") {
                    // not decided yet: say so, on this sample and every one until it is (the page shows the words, not a dash)
                    host.publish_text(host.userdata, (base + ".icon.diag").c_str(), m.how == "wait" ? "waiting for the art index" : "the art index is busy");
                    return;
                }
                if (!m.key.empty())
                    key = McdArt::IconKey(m.key, icon_px);
                // The potion slot never shows an item icon: the page draws the game's own HUD bottle there for every potion (see McdArt::IconDiagText).
                diag = McdArt::IconDiagText(McdUe::kSlotRows[slot].key, McdUe::DiagSafe(raw, 60), m.key, m.how);
                Logf(std::string(McdUe::kSlotRows[slot].key) + " item id '" + McdUe::DiagSafe(raw, 60) + "' -> " + (m.key.empty() ? std::string(std::strcmp(McdUe::kSlotRows[slot].key, "potion") == 0 ? "no item icon (the page draws the game HUD bottle)" : "no icon") : m.key + " (" + m.how + ")"));
            }
            s.resolved = true;
            if (s.published && key != s.key)
                ++s.gen;
            s.key = key;
            s.diag = diag;
            s.published = true;
        }
        if (!s.published)
            return;
        host.publish_text(host.userdata, (base + ".icon").c_str(), s.key.c_str());
        // the same icon greyed and dimmed (what the game draws while the slot cools or cannot be used)
        host.publish_text(host.userdata, (base + ".icon_g").c_str(), McdArt::GreyKey(s.key, kGreyPercent).c_str());
        host.publish_i64(host.userdata, (base + ".icon_gen").c_str(), s.gen);
        host.publish_i64(host.userdata, (base + ".icon_ok").c_str(), s.key.empty() ? 0 : 1);
        host.publish_text(host.userdata, (base + ".icon.diag").c_str(), s.diag.c_str());
    }

    // The asset layer's own numbers (lock free reads only: the sampling thread never waits for the asset worker). Published on every
    // sample (see PutIcon), as text, as numbers and as ".diag" twins: the host logs only the ".diag" texts, and only when they change,
    // so the paks, the entries, the time to ready and the font are in the log of a run.
    void PutArtDiag() {
        if (!art)
            return;
        const bool ready = art->IndexReady();
        if (ready && art_ready_at_ms == 0)
            art_ready_at_ms = std::max<std::int64_t>(1, MsSinceCreate());
        std::string idx = "index not built yet";
        if (ready) {
            idx = "paks " + std::to_string(art->n_paks_ok.load()) + " ok " + std::to_string(art->n_paks_failed.load()) + " failed entries " + std::to_string(art->n_entries.load()) +
                  " icons " + std::to_string(art->n_icons.load()) + " built in " + std::to_string(art->index_ms.load()) + " ms";
            if (art->base_ms.load())
                idx += " base " + std::to_string(art->base_ms.load()) + " ms";
            idx += " ready at " + std::to_string(art_ready_at_ms) + " ms";
        }
        host.publish_text(host.userdata, "mcd.art.index", idx.c_str());
        host.publish_text(host.userdata, "mcd.art.index.diag", idx.c_str());
        std::string font = "not decoded yet";
        if (art->FontReady()) {
            if (art_font_at_ms == 0)
                art_font_at_ms = std::max<std::int64_t>(1, MsSinceCreate());
            const std::string face = art->FontFace();
            // the page's row is short (it sits beside other numbers): the face's name, a note when it is a fallback, the time; the log line has the whole text
            font = face.substr(0, face.find(" (")) + (face.find("fallback after") != std::string::npos ? " (fallback)" : "") + " " + std::to_string(art->font_ms.load()) + " ms";
            if (!art_font_logged) {
                art_font_logged = true;
                Logf("font: page face " + face + ", ready in " + std::to_string(art->font_ms.load()) + " ms at " + std::to_string(art_font_at_ms) + " ms"); // names the face in use and why a fallback
            }
        } else if (const std::string err = McdUe::DiagSafe(art->last_error(), 60); !err.empty()) {
            font += " " + err;
        }
        host.publish_text(host.userdata, "mcd.art.font", font.c_str());
        host.publish_text(host.userdata, "mcd.art.font.diag", font.c_str());
        host.publish_i64(host.userdata, "mcd.art.ready", ready ? 1 : 0);
        // the page titles are module images in MinecraftTen; the page shows a plain label instead when the face is not in the paks
        host.publish_i64(host.userdata, "mcd.art.title", ready && art->TitleFontPresent() ? 1 : 0);
        host.publish_i64(host.userdata, "mcd.art.index_ms", art->index_ms.load());
        host.publish_i64(host.userdata, "mcd.art.font_ms", art->font_ms.load());
        host.publish_i64(host.userdata, "mcd.art.paks_ok", art->n_paks_ok.load());
        host.publish_i64(host.userdata, "mcd.art.paks_failed", art->n_paks_failed.load());
        host.publish_i64(host.userdata, "mcd.art.entries", art->n_entries.load());
        host.publish_i64(host.userdata, "mcd.art.icons", art->n_icons.load());
        if (idx != art_index_text) {
            art_index_text = idx;
            Logf("art index: " + idx);
        }
        if (font != art_font_text) {
            art_font_text = font;
            Logf("art font: " + font);
        }
        // "the HUD art exists in this install": decided once, by the asset layer, when the index is built
        if (ready && !art_hud_decided) {
            art_hud_ok = art->HudArtPresent();
            art_hud_decided = true;
            Logf(std::string("HUD art ") + (art_hud_ok ? "present" : "missing") + " in the paks");
        }
        if (art_hud_decided) {
            host.publish_i64(host.userdata, "mcd.art.hud", art_hud_ok ? 1 : 0);
            host.publish_text(host.userdata, "mcd.art.hud.diag", art_hud_ok ? "HUD art present" : "HUD art missing");
        }
        host.publish_i64(host.userdata, "mcd.art.served", static_cast<std::int64_t>(art->images_served.load()));
        host.publish_i64(host.userdata, "mcd.art.failed", static_cast<std::int64_t>(art->images_failed.load()));
        // served and failed by kind of key, in one log line when they change (at most every 5 s): which kind of picture was asked for
        const std::string kinds = "served " + std::to_string(art->images_served.load()) + " failed " + std::to_string(art->images_failed.load()) + " icon " +
                                  std::to_string(art->served_icons.load()) + " failed " + std::to_string(art->failed_icons.load()) + " font pages " +
                                  std::to_string(art->served_fontpages.load());
        host.publish_text(host.userdata, "mcd.art.served.diag", kinds.c_str());
    }

    // Per section: the longest time in the last full 30 s window (or so far), the budget overruns of the module's own time and the stalls (see Sec).
    void PutSections() {
        std::string worst;
        for (int i = 0; i < S_N; ++i) {
            const double mx = sec_max_pub[i] > 0 ? std::max(sec_max_pub[i], sec_max[i]) : sec_max[i];
            const std::string base = std::string("mcd.sec.") + kSecKey[i];
            host.publish_i64(host.userdata, (base + ".max_us").c_str(), static_cast<std::int64_t>(mx));
            host.publish_i64(host.userdata, (base + ".over").c_str(), static_cast<std::int64_t>(sec_over[i]));
            host.publish_i64(host.userdata, (base + ".stall").c_str(), static_cast<std::int64_t>(sec_stall[i]));
        }
        // not a ".diag" key: the host writes a log line for every change of those (see sec_text)
        host.publish_text(host.userdata, "mcd.sec.text", sec_text.c_str());
    }

    // The hider's numbers and texts (all letters, digits and spaces where the host font draws them).
    void PutHide() {
        if (!hider)
            return;
        const McdHide::Stats& st = hider->stats();
        host.publish_i64(host.userdata, "mcd.hide.state", static_cast<std::int64_t>(hider->state()));
        host.publish_i64(host.userdata, "mcd.hide.stage", hider->stage());
        host.publish_text(host.userdata, "mcd.hide.reason", Sentence(McdUe::DiagSafe(hider->reason(), 120)).c_str()); // sentence case for the mixed-case page face
        host.publish_text(host.userdata, "mcd.hide.diag", hider->diag().c_str());
        host.publish_text(host.userdata, "mcd.hide.root", hider->root_text().c_str());
        host.publish_i64(host.userdata, "mcd.hide.targets", hider->targets());
        host.publish_i64(host.userdata, "mcd.hide.writes", static_cast<std::int64_t>(st.writes));
        host.publish_i64(host.userdata, "mcd.hide.restores", static_cast<std::int64_t>(st.restores));
        host.publish_i64(host.userdata, "mcd.hide.reasserts", static_cast<std::int64_t>(st.reasserts));
        host.publish_i64(host.userdata, "mcd.hide.validation_failures", static_cast<std::int64_t>(st.validation_failures));
        // the log-only mode (stage 0): the switch can be flipped, nothing is written; `would` is 1 while every condition of a hide holds
        host.publish_i64(host.userdata, "mcd.hide.would", hider->would_hide() ? 1 : 0);
        host.publish_i64(host.userdata, "mcd.hide.live", hider->live_dock());
        host.publish_i64(host.userdata, "mcd.hide.groups", hider->dock_groups());
        host.publish_text(host.userdata, "mcd.hide.scan", McdUe::DiagSafe(hider->ScanText(), 40).c_str());
        host.publish_i64(host.userdata, "mcd.hide.props_waits", static_cast<std::int64_t>(st.props_waits));
        host.publish_i64(host.userdata, "mcd.hide.seed.steps", static_cast<std::int64_t>(st.seed_steps));
        host.publish_i64(host.userdata, "mcd.hide.seed.over", static_cast<std::int64_t>(st.seed_over));
        host.publish_i64(host.userdata, "mcd.hide.census.live", static_cast<std::int64_t>(st.census_live));
        host.publish_i64(host.userdata, "mcd.hide.census.strays", static_cast<std::int64_t>(st.census_strays));
    }
    void DrainHideLog() {
        if (!hider)
            return;
        for (const std::string& line : hider->TakeLog())
            Logf(line);
    }
    McdHide::Inputs HideInputs(const EdenDsmodHostApi& h) {
        McdHide::Inputs in;
        in.toggle = h.get_i64 && h.get_i64(h.userdata, McdHide::kFlagKey, 0) != 0;
        const std::int64_t aux = h.get_i64 ? h.get_i64(h.userdata, "__aux_present", -1) : -1;
        in.aux_known = aux >= 0;
        in.aux_present = aux == 1;
        const char* page = h.get_text ? h.get_text(h.userdata, "__page") : nullptr;
        in.page_known = page != nullptr;
        in.page_dock = page && std::strcmp(page, McdHide::kDockPage) == 0;
        in.hud_ok = hud_ok_;
        in.drawing = drawing_;
        return in;
    }
    // The tick: with the second screen shown it follows the sample; with it hidden only the tick runs (the host skips sample), so the
    // hider's restore logic lives here and walks the chain on its own (a private walk: the sample's state is not touched).
    void TickStep(const EdenDsmodHostApi& h) {
        host = h;
        if (!hider)
            return;
        const McdUe::s64 t0 = McdUe::NowUs();
        const u64 r0 = ReadsNow();
        ++tick_n;
        if (phase == Phase::Run && core_ok && ue.Attached() && h.get_i64 && h.get_i64(h.userdata, "__aux_present", -1) != 1 && tick_n % period == McdRates::kPhaseChain % period)
            hider->ObserveChain(ue.WalkPlayerChain(offsets));
        {
            SecTimer t(*this, S_HIDE_TICK);
            hider->Tick(HideInputs(h));
        }
        DrainHideLog();
        EndSample(static_cast<double>(McdUe::NowUs() - t0), "tick", false, ReadsNow() - r0);
    }

    void PutName(int slot, bool live) {
        const auto id = live ? hud.ItemId(slot) : std::nullopt;
        PutIcon(slot, id ? *id : std::string{});
        const std::string text = id ? McdUe::PrettyIdentifier(*id) : std::string{};
        if (!name_published[slot] && text.empty())
            return; // never had a name: nothing to say (the page treats a missing name as none)
        const bool changed = !name_published[slot] || name_text[slot] != text;
        name_published[slot] = true;
        name_text[slot] = text;
        // every sample, not on change: the host's published values live for one tick (see PutIcon)
        host.publish_text(host.userdata, (std::string("mcd.") + McdUe::kSlotRows[slot].key + ".name").c_str(), text.c_str());
        if (changed && id)
            Logf(std::string(McdUe::kSlotRows[slot].key) + " name '" + text + "' from item id '" + McdUe::DiagSafe(*id, 60) + "'");
    }

    // the hero's x and y (cm) from the pawn's root component: the same two reads as the map view's ReadHero (pawn+0x158 -> root, root+0x1a0). Only called while a load is being watched.
    bool ReadHeroXY(u64 pawn, std::int32_t& x, std::int32_t& y) {
        u64 root = 0;
        float p[3];
        if (!pawn || !ue.ReadPtr(pawn + 0x158, root) || !root || !ue.Read(root + 0x1a0, p, sizeof p))
            return false;
        for (const float f : p)
            if (!(f > -3.0e6f && f < 3.0e6f))
                return false;
        x = static_cast<std::int32_t>(p[0]);
        y = static_cast<std::int32_t>(p[1]);
        return true;
    }

    static std::int64_t LoadClockMs() { return McdLoad::test_clock_ms ? McdLoad::test_clock_ms() : McdUe::NowUs() / 1000; }

    // the asset worker's side: the logo's key was asked for and the art layer answered (ok), or could not. An unreadable romfs is not an answer (the caller never gets here).
    void LogoResult(bool ok, std::int64_t us) {
        if (ok) {
            logo_us.store(us);
            if (logo_state.load() != 1)
                logo_ready_at.store(LoadClockMs());
            logo_state.store(1);
        } else if (art && (art->IndexReady() || logo_fails.fetch_add(1) + 1 >= 3)) {
            logo_state.store(2); // the index is built and has no such texture (or it does not decode), or three requests failed: use the title lettering
        }
    }

    // the game's LoadingState (DungeonsGameInstance.LSInitializer -> LoadingScreenInitializer.LoadingState), two reads per sample: the pointer and the byte. The object is
    // checked as a LoadingScreenInitializer once, when its address is a new one. -1 when anything is missing.
    std::int64_t ReadLoadingState() {
        if (phase != Phase::Run || !ue.Attached() || !chain.game_instance)
            return -1;
        if (!ls_off_gi || !ls_off_state) {
            const std::int64_t t = LoadClockMs();
            if (t < ls_find_at)
                return -1;
            ls_find_at = t + 1000;
            ls_off_gi = ue.FindPropertyOffset("DungeonsGameInstance", "LSInitializer");
            ls_off_state = ue.FindPropertyOffset("LoadingScreenInitializer", "LoadingState");
            if (!ls_off_gi || !ls_off_state)
                return -1;
        }
        u64 lsp = 0;
        if (!ue.ReadPtr(chain.game_instance + *ls_off_gi, lsp) || !lsp)
            return -1;
        if (lsp != ls_obj) {
            const bool ok = ue.InstanceIsA(lsp, "LoadingScreenInitializer");
            char b[160];
            std::snprintf(b, sizeof b, "loading: state object 0x%llx -> 0x%llx (%s)", static_cast<unsigned long long>(ls_obj), static_cast<unsigned long long>(lsp), ok ? "a LoadingScreenInitializer" : "not a LoadingScreenInitializer: not used");
            Logf(b);
            ls_obj = lsp;
            ls_obj_ok = ok;
        }
        if (!ls_obj_ok)
            return -1;
        std::uint8_t v = 0;
        if (!ue.Get(lsp + *ls_off_state, v) || v > 2)
            return -1;
        return v;
    }

    void PublishLoading() {
        if (!load_enabled)
            return;
        const std::int64_t now = LoadClockMs();
        // the loading state, every sample; every change is logged (also outside a load) with how long ago the pawn or controller last changed, so the log shows whether the state
        // rises before the pawn goes
        if ((chain.pawn != 0) != pawn_ctl_prev_pawn || (chain.controller != 0) != pawn_ctl_prev_ctl) {
            pawn_ctl_prev_pawn = chain.pawn != 0;
            pawn_ctl_prev_ctl = chain.controller != 0;
            pawn_ctl_change_ms = now;
        }
        if (now >= ls_poll_at || (load_watch.kind() != McdLoad::Kind::None && !load_watch.ending()) || ls_now > 0) { // 10 Hz while nothing happens (two reads), every sample while a load is on or the state is not 0
            ls_poll_at = now + 100;
            const std::int64_t s = ReadLoadingState();
            if (s != ls_now) {
                if (ls_log_lines < 400) {
                    ++ls_log_lines;
                    Logf("loading: state " + (ls_now < 0 ? std::string("unreadable") : std::to_string(ls_now)) + " -> " + (s < 0 ? std::string("unreadable") : std::to_string(s)) + " (after " +
                         (ls_changed_ms >= 0 ? std::to_string(now - ls_changed_ms) : std::string("-")) + " ms; pawn " + (chain.pawn != 0 ? "1" : "0") + ", controller " + (chain.controller != 0 ? "1" : "0") +
                         ", they last changed " + (pawn_ctl_change_ms >= 0 ? std::to_string(now - pawn_ctl_change_ms) + " ms ago" : std::string("never")) + "; load " +
                         (load_watch.kind() == McdLoad::Kind::None ? "off" : load_watch.kind() == McdLoad::Kind::Boot ? "boot" : "on") + ")");
                }
                ls_now = s;
                ls_changed_ms = now;
            }
        }
        const bool usable = phase != Phase::Refused && !(phase == Phase::Run && !core_ok); // a build the module does not support, or a failed self-check: no screen
        McdLoad::Observation o;
        o.now_ms = now;
        o.running = phase == Phase::Run;
        o.controller = chain.controller != 0;
        o.pawn_alive = chain.pawn != 0;
        o.pawn_changed = pawn_change_seq != pawn_change_seen;
        pawn_change_seen = pawn_change_seq;
        const McdLoad::Kind before = load_watch.kind();
        if (before != McdLoad::Kind::None && o.pawn_alive && now >= load_poll_at) { // 10 Hz, and only while a load is being watched: normal play reads nothing here
            load_poll_at = now + McdLoad::kHeroPollMs;
            load_hero_ok = ReadHeroXY(chain.pawn, load_hx, load_hy);
        }
        if (before == McdLoad::Kind::None || !o.pawn_alive)
            load_hero_ok = false;
        o.hero_valid = load_hero_ok;
        o.hero_x_cm = load_hx;
        o.hero_y_cm = load_hy;
        // the readiness inputs
        o.ready_known = phase == Phase::Run && core_ok;
        o.health_ok = chain.pawn != 0 && SlotValid(K_HEALTH) && SlotValid(K_MAX_HEALTH);
        o.slots_known = hud.Present(0).has_value() && hud.Present(1).has_value() && hud.Present(2).has_value();
        o.potion_item = hud.ItemId(3).has_value();
        o.ls_state = static_cast<int>(ls_now);
        {   // the world seen by the map view: a changed one since the load began means a real level load (the blip rule of mcd_loadwatch.h)
            const std::uint64_t wc = mapview ? mapview->WorldChanges() : 0;
            if (before == McdLoad::Kind::None)
                load_world_base = wc;
            o.world_changed = wc != load_world_base;
        }
        hud_potion_now = o.potion_item;
        McdLoad::Output out;
        if (usable)
            out = load_watch.Step(o);
        else
            load_watch = McdLoad::Watch();
        // the three log lines of a load: start, shown, end (with the reason and the times)
        const McdLoad::Kind kind = load_watch.kind();
        if (before == McdLoad::Kind::None && kind != McdLoad::Kind::None) {
            load_start_ms = now;
            load_shown_ms = -1;
            Logf(std::string("loading: start (") + (kind == McdLoad::Kind::Boot ? "boot" : "level") + ", " + McdLoad::CauseName(load_watch.cause()) + "), state " + (ls_now < 0 ? std::string("unreadable") : std::to_string(ls_now)) +
                 (ls_changed_ms >= 0 ? " for " + std::to_string(now - ls_changed_ms) + " ms" : std::string()));
        }
        if (out.show && !load_prev_show) {
            load_shown_ms = now;
            Logf(std::string("loading: shown (") + (kind == McdLoad::Kind::Boot ? "boot" : "level") + ") " + std::to_string(now - load_start_ms) + " ms after the start, logo " +
                 (logo_state.load() == 1 ? "ready" : logo_state.load() == 2 ? "unavailable (title lettering)" : "not read yet"));
        }
        if (logo_state.load() != logo_logged && logo_state.load() != 0) {
            logo_logged = logo_state.load();
            Logf(logo_logged == 1 ? "loading: logo ready (read and decode " + std::to_string(logo_us.load() / 1000) + " ms on the asset worker thread)"
                                  : std::string("loading: logo unavailable: the title lettering is used"));
        }
        if (load_prev_kind != McdLoad::Kind::None && kind == McdLoad::Kind::None) {
            McdLoad::EndReason why = load_watch.end_reason();
            if (why == McdLoad::EndReason::None)
                why = McdLoad::EndReason::Gap;
            const char* shown_txt = load_shown_ms >= 0 ? " ms" : " (never shown)";
            Logf(std::string("loading: end (") + McdLoad::EndName(why) + ") after " + std::to_string(now - load_start_ms) + " ms, on screen " +
                 std::to_string(load_shown_ms >= 0 ? now - load_shown_ms : 0) + shown_txt +
                 (why == McdLoad::EndReason::Boot || why == McdLoad::EndReason::Gap || why == McdLoad::EndReason::Title ? std::string() : load_ready_logged ? "; inventory was in" : "; inventory not seen"));
            if (why == McdLoad::EndReason::Title && mapview)
                mapview->Clear("the title menu: no level"); // the last level's map does not stay on the page at the title menu
        }
        if (kind == McdLoad::Kind::Level && o.pawn_alive && !load_ready_logged && o.health_ok && o.slots_known && o.potion_item) {
            load_ready_logged = true;
            Logf("loading: inventory in (health, slots, potion item; hotbar widgets " + std::string(hud.PathHeld() ? "found by path" : "not found") + ") " + std::to_string(now - load_start_ms) + " ms after the start" +
                 (hud.Arrows().has_value() ? ", arrows " + std::to_string(*hud.Arrows()) : std::string(", arrows not known")));
        }
        if (kind == McdLoad::Kind::Level && before == McdLoad::Kind::None)
            load_ready_logged = false;
        ProbeLoading(now, kind);
        if (load_prev_kind != McdLoad::Kind::None && kind == McdLoad::Kind::None) {
            arrow_zero_until = now + kArrowZeroHoldMs; // after a load the count 0 is not shown for a few seconds (see Hud::SetArrowZeroHold)
            // the 6 s count from the game's own end of the load (state 0), not from our end, which may come earlier
            hud_snaps.clear(); // the ring holds only samples taken after this load: a load that follows soon does not hold a page from before this one
            arrow_wait_ls = ls_now > 0;
            arrow_wait_until = now + 20000;
        }
        if (arrow_wait_ls) {
            if (ls_now <= 0 || now >= arrow_wait_until)
                arrow_wait_ls = false;
            arrow_zero_until = std::max(arrow_zero_until, now + kArrowZeroHoldMs);
        }
        if (o.pawn_changed)
            arrow_zero_until = std::max(arrow_zero_until, now + kArrowZeroHoldMs); // a new hero object (a respawn too): the inventory is filled in again
        hud.SetArrowZeroHold(kind != McdLoad::Kind::None || now < arrow_zero_until);
        load_prev_show = out.show;
        load_prev_kind = kind;
        load_hold = kind == McdLoad::Kind::Level; // held for the whole load, not only until the screen is shown
        host.publish_i64(host.userdata, "mcd.load.show", out.show ? 1 : 0);
        host.publish_i64(host.userdata, "mcd.load.dots", out.show ? McdLoad::DotsAt(static_cast<std::uint64_t>(out.on_ms)) : 0);
        // the logo: drawn only once it is read (a screen without it looks complete: the scene and LOADING), or the title lettering when the file is not there. It fades in over
        // kLogoFadeMs through kLogoSteps opacity steps from the later of "screen shown" and "logo ready", so a logo that arrives late does not pop.
        const int ls = logo_state.load();
        int step = 0;
        if (out.show && ls != 0) {
            const std::int64_t from = ls == 1 ? std::max(load_shown_ms, logo_ready_at.load()) : load_shown_ms;
            step = static_cast<int>(std::clamp<std::int64_t>((now - from) * McdLoad::kLogoSteps / McdLoad::kLogoFadeMs, 0, McdLoad::kLogoSteps - 1));
        }
        host.publish_i64(host.userdata, "mcd.load.logo_on", out.show && ls == 1 ? 1 : 0);
        host.publish_i64(host.userdata, "mcd.load.logo_fb", out.show && ls == 2 ? 1 : 0);
        host.publish_i64(host.userdata, "mcd.load.logo_a", step);
        if (out.show) {
            const std::uint64_t ms = static_cast<std::uint64_t>(out.on_ms);
            host.publish_text(host.userdata, "mcd.load.frame", ("module:mcd:load:scene:" + std::to_string(McdLoad::FrameAt(ms))).c_str());
        }
    }

    // LOG-ONLY probe of the game's own loading state, for the next device run. Candidates, read about 10 times a second from the start of a level load to 10 s after its end:
    //   ls     DungeonsGameInstance.LSInitializer -> LoadingScreenInitializer.LoadingState (ELoadingState: Idle / Loading / TearingDown; the game's own screen controller, which also has
    //          the delegates LoadingScreenStarted / LoadingScreenTornDown), raw 32 bits beside the byte because the enum's width is not known;
    //   cin    World.GameState -> DungeonsGameState.mLoadingCinematic set (1) or not (0);
    //   trav   World.AuthorityGameMode -> GameMode.NumTravellingPlayers.
    // One line per change: "loading: probe +<ms after the start> ls ... cin ... trav ...". Nothing here decides anything yet: the end follows the inventory (mcd_loadwatch.h), and the next run
    // says whether ls (or one of the others) ends the screen closer to the game's own end, and whether it comes up before the pawn goes.
    void ProbeLoading(std::int64_t now, McdLoad::Kind kind) {
        if (kind == McdLoad::Kind::Level && load_prev_kind == McdLoad::Kind::None) {
            probe_until_ms = now + 70000;
            probe_lines = 0;
            probe_last.clear();
        } else if (kind == McdLoad::Kind::None && load_prev_kind != McdLoad::Kind::None) {
            probe_until_ms = std::min(probe_until_ms, now + 10000);
        }
        if (now > probe_until_ms || now < probe_next_ms || phase != Phase::Run || !ue.Attached() || probe_lines >= 160)
            return;
        probe_next_ms = now + 100;
        std::string cur;
        u64 gi = chain.game_instance, lsp = 0;
        std::int64_t ls = -1;
        std::uint32_t raw32 = 0;
        if (gi) {
            const auto o = ue.FindPropertyOffset("DungeonsGameInstance", "LSInitializer");
            if (o && ue.ReadPtr(gi + *o, lsp) && lsp && ue.InstanceIsA(lsp, "LoadingScreenInitializer")) {
                const auto so = ue.FindPropertyOffset("LoadingScreenInitializer", "LoadingState");
                std::uint8_t b = 0;
                if (so && ue.Get(lsp + *so, b)) {
                    ls = b;
                    ue.Get(lsp + *so, raw32);
                }
            }
        }
        int cin = -1;
        std::int64_t trav = -1;
        const u64 world = hud.World();
        if (world) {
            u64 gs = 0, gm = 0;
            const auto go = ue.FindPropertyOffset("World", "GameState");
            if (go && ue.ReadPtr(world + *go, gs) && gs && ue.InstanceIsA(gs, "DungeonsGameState")) {
                const auto co = ue.FindPropertyOffset("DungeonsGameState", "mLoadingCinematic");
                u64 c = 0;
                if (co && ue.ReadPtr(gs + *co, c))
                    cin = c != 0 ? 1 : 0;
            }
            const auto mo = ue.FindPropertyOffset("World", "AuthorityGameMode");
            if (mo && ue.ReadPtr(world + *mo, gm) && gm && ue.InstanceIsA(gm, "GameMode")) {
                const auto to = ue.FindPropertyOffset("GameMode", "NumTravellingPlayers");
                std::int32_t n = 0;
                if (to && ue.Get(gm + *to, n))
                    trav = n;
            }
        }
        char buf[200];
        std::snprintf(buf, sizeof buf, "ls %lld (raw %08x, object %llx) cin %d trav %lld pawn %d ctl %d", static_cast<long long>(ls), raw32, static_cast<unsigned long long>(lsp), cin, static_cast<long long>(trav),
                      chain.pawn != 0 ? 1 : 0, chain.controller != 0 ? 1 : 0);
        cur = buf;
        if (cur != probe_last) {
            probe_last = cur;
            ++probe_lines;
            Logf("loading: probe +" + std::to_string(now - load_start_ms) + " ms " + cur + (load_watch.kind() == McdLoad::Kind::None ? " (load over)" : ""));
        }
    }

    void Publish() {
        PublishLoading(); // first: the screen also covers the start (no controller yet) and every sample publishes it (values live one tick)
        if (diag_state_src != state) {
            diag_state_src = state;
            diag_state = McdUe::DiagSafe(state);
        }
        host.publish_text(host.userdata, "mcd.state", Sentence(state).c_str());
        host.publish_text(host.userdata, "mcd.state.diag", diag_state.c_str());
        if (mapview) { // the map tab's texts (the picture is named by revision: "module:mcd:map:<n>")
            BeginHudRecord(); // the map's texts are held like the HUD values during a level load
            host.publish_text(host.userdata, "mcd.map.img", mapview->image_key().c_str());
            host.publish_text(host.userdata, "mcd.map.status", mapview->status().c_str());
            host.publish_text(host.userdata, "mcd.map.counts", mapview->counts().c_str());
            host.publish_text(host.userdata, "mcd.map.world", mapview->world_name().c_str());
            host.publish_text(host.userdata, "mcd.map.whole_fit", mapview->whole_fit().c_str()); // 
            host.publish_i64(host.userdata, "mcd.map.art_chest", mapview->chest_art() ? 1 : 0); // the legend draws the game's icon only when it was found
            host.publish_i64(host.userdata, "mcd.map.art_door", mapview->door_art() ? 1 : 0);
            host.publish_i64(host.userdata, "mcd.map.art_objective", mapview->objective_art() ? 1 : 0); // the legend's objective and secrets icons
            host.publish_i64(host.userdata, "mcd.map.art_secrets", mapview->secrets_art() ? 1 : 0);
            host.publish_text(host.userdata, "mcd.map.chests", mapview->chests().c_str()); // the legend card
            host.publish_text(host.userdata, "mcd.map.secrets", mapview->secrets().c_str());
            host.publish_text(host.userdata, "mcd.map.objective", mapview->objective().c_str());
            host.publish_i64(host.userdata, "mcd.map.objective_m", mapview->objective_m());
            host.publish_text(host.userdata, "mcd.map.info", mapview->diag().c_str());
            host.publish_i64(host.userdata, "mcd.map.shown", mapview->shown() ? 1 : 0);
            PauseHudRecord();
        }
        host.publish_i64(host.userdata, "mcd.build_ok", build_ok ? 1 : 0);
        host.publish_f64(host.userdata, "mcd.sample_us", sample_us_avg);
        host.publish_i64(host.userdata, "mcd.sample.max_us", static_cast<std::int64_t>(max_pub_us > 0 ? max_pub_us : max_cur_us));
        {
            const std::string worst = McdUe::DiagSafe(max_pub_us > 0 ? max_pub_what : max_cur_what, 120);
            host.publish_text(host.userdata, "mcd.sample.max.diag", worst.c_str());
        }
        const McdUe::ReadStats& st = ue.stats();
        host.publish_i64(host.userdata, "mcd.read.slow", static_cast<std::int64_t>(st.slow_reads));
        host.publish_i64(host.userdata, "mcd.read.slow_ms", static_cast<std::int64_t>(st.slow_us / 1000));
        host.publish_i64(host.userdata, "mcd.read.max_us", static_cast<std::int64_t>(st.max_read_us));
        // how far the class index is behind the object array
        // refreshed with the diagnostics (every 30 ticks): ObjectCount() reads the game, and this line read it on every tick
        if (samples % 30 == 0 || !index_behind_known) {
            index_behind_known = true;
            index_behind = ue.Attached() ? std::max<std::int64_t>(0, static_cast<std::int64_t>(ue.ObjectCount()) - ue.IndexCursor()) : 0;
        }
        host.publish_i64(host.userdata, "mcd.index.behind", index_behind);
        host.publish_i64(host.userdata, "mcd.index.done", ue.IndexDone() ? 1 : 0);
        host.publish_i64(host.userdata, "mcd.hud.cands", static_cast<std::int64_t>(hud.stats().widget_cands));
        host.publish_i64(host.userdata, "mcd.hud.rematched", static_cast<std::int64_t>(hud.stats().widget_rematched));
        host.publish_i64(host.userdata, "mcd.hud.visits", static_cast<std::int64_t>(hud.stats().widget_visits));
        host.publish_i64(host.userdata, "mcd.classes.learned", static_cast<std::int64_t>(st.classes_learned));
        host.publish_i64(host.userdata, "mcd.heavy.deferred.core", static_cast<std::int64_t>(heavy_deferred[L_CORE]));
        host.publish_i64(host.userdata, "mcd.heavy.deferred.hud", static_cast<std::int64_t>(heavy_deferred[L_HUD]));
        host.publish_i64(host.userdata, "mcd.heavy.deferred.hide", static_cast<std::int64_t>(heavy_deferred[L_HIDE]));
        PutSections();
        host.publish_i64(host.userdata, "mcd.reads_ok", static_cast<std::int64_t>(st.ok));
        host.publish_i64(host.userdata, "mcd.reads_bad", static_cast<std::int64_t>(st.bad));
        host.publish_i64(host.userdata, "mcd.torn", static_cast<std::int64_t>(st.torn));
        host.publish_i64(host.userdata, "mcd.name_index_mismatch", static_cast<std::int64_t>(st.name_index_mismatch));
        host.publish_i64(host.userdata, "mcd.cycles", static_cast<std::int64_t>(st.cycles));
        if (!index_text.empty())
            host.publish_text(host.userdata, "mcd.index", index_text.c_str());
        if (!check_summary.empty()) {
            host.publish_text(host.userdata, "mcd.check", check_summary.c_str());
            host.publish_text(host.userdata, "mcd.check.diag", diag_check.c_str());
        }
        PutArtDiag();
        PutHide();
        if (phase != Phase::Run) {
            if (hud_paused)
                EndHudRecord();
            return;
        }
        host.publish_i64(host.userdata, "mcd.chain.ok", chain.ok() ? 1 : 0);
        host.publish_text(host.userdata, "mcd.chain.failed_at", chain.failed_at.c_str());
        host.publish_text(host.userdata, "mcd.chain.offsets", offsets.Describe().c_str());
        host.publish_text(host.userdata, "mcd.chain.offsets.diag", diag_chain_offsets.c_str());
        if (chain.pawn) {
            host.publish_address(host.userdata, "mcd.pawn", chain.pawn);
            host.publish_text(host.userdata, "mcd.pawn.class", pawn_class.c_str());
        }

        // the HUD values go through a recorder. While a level load has started but the loading screen is not up yet (the first 0.5 s), the page would show
        // "No hero in the world yet" and empty slots behind it: the values of the last live sample are published again instead, until the screen is shown
        // or the load turns out to be none. The HUD pass itself (its state, its logs, hud_ok_, drawing_) runs as before; only what it publishes is replaced.
        if (hud_paused)
            ResumeHudRecord();
        else
            BeginHudRecord();
        PublishHud();
        EndHudRecord();
    }

    // ---- the recorder ----
    struct HudRec {
        int kind; // 0 i64, 1 f64, 2 text, 3 address
        std::string key, s;
        std::int64_t i;
        double f;
    };
    // A snapshot every 100 ms, the last twenty (the game starts tearing the level down up to about 60 ms before the watcher sees the pawn go, the arrow count read
    // 53 then 0 within 16 to 61 ms before every start; an earlier version held the sample 250 ms back, which one device run showed too late).
    // that was not enough (the page was already empty 100 ms before the start; the game clears the hero's data before the pawn goes, and the load now begins from
    // the loading state, which may come earlier or later than that). The ring now keeps 2 s of samples with a score each, and a load holds the newest sample with the highest score:
    // the last one before anything was cleared. A sample taken during a load is never added.
    static constexpr std::int64_t kSnapEveryMs = 100;
    static constexpr std::size_t kSnapCount = 20;
    struct HudSnap {
        std::int64_t ms;
        std::vector<HudRec> rec;
        int score = 0;        // potion item 8, arrows above 0 2, each artifact slot with an item 4
        bool complete = false; // health, max health and the three artifact slots were known
    };
    int hud_score_now = 0;    // set by PublishHud for this sample (from the values it publishes: no extra reads)
    bool hud_complete_now = false, hud_potion_now = false;
    std::vector<HudSnap> hud_snaps;
    std::vector<HudRec> hud_rec_now;
    EdenDsmodHostApi hud_real{};
    bool hud_recording = false, hud_swallow = false;
    const HudSnap* hud_pick = nullptr;               // the snapshot being held (points into hud_snaps, which is not touched while holding)
    std::unordered_set<std::string> hud_pick_keys;   // its keys
    bool HeldKey(const std::string& k) const { return hud_swallow && hud_pick_keys.count(k) != 0; } // true: this publish is replaced by the snapshot's value
    bool load_hold = false; // set by PublishLoading: a level load is pending (started, screen not shown)
    static inline Instance* g_rec_self = nullptr; // the recorder's instance (only set inside Publish, on the sampling thread; host.userdata stays the real host's)
    static Instance* RecSelf(void*) { return g_rec_self; }
    static void RecI64(void* ud, const char* k, std::int64_t v) {
        Instance* s = RecSelf(ud);
        s->hud_rec_now.push_back({0, k, {}, v, 0});
        if (!s->HeldKey(k))
            s->hud_real.publish_i64(s->hud_real.userdata, k, v);
    }
    static void RecF64(void* ud, const char* k, double v) {
        Instance* s = RecSelf(ud);
        s->hud_rec_now.push_back({1, k, {}, 0, v});
        if (!s->HeldKey(k))
            s->hud_real.publish_f64(s->hud_real.userdata, k, v);
    }
    static void RecText(void* ud, const char* k, const char* v) {
        Instance* s = RecSelf(ud);
        s->hud_rec_now.push_back({2, k, v ? v : "", 0, 0});
        if (!s->HeldKey(k))
            s->hud_real.publish_text(s->hud_real.userdata, k, v);
    }
    static void RecAddr(void* ud, const char* k, std::uint64_t v) {
        Instance* s = RecSelf(ud);
        s->hud_rec_now.push_back({3, k, {}, static_cast<std::int64_t>(v), 0});
        if (!s->HeldKey(k))
            s->hud_real.publish_address(s->hud_real.userdata, k, v);
    }
    bool hud_paused = false; // the map texts were recorded; the HUD values follow in the same record
    void InstallRec() {
        host.publish_i64 = RecI64;
        host.publish_f64 = RecF64;
        host.publish_text = RecText;
        host.publish_address = RecAddr;
        g_rec_self = this;
        hud_recording = true;
    }
    void BeginHudRecord() {
        hud_rec_now.clear();
        hud_real = host;
        hud_pick = nullptr;
        hud_pick_keys.clear();
        hud_swallow = false;
        if (load_hold && !hud_snaps.empty()) {
            // the snapshot to hold: of the complete ones with the hero live (mcd.hud.ok 1) the newest with the highest score. A key the snapshot does not have is published live.
            const HudSnap* pick = nullptr;
            for (const HudSnap& sn : hud_snaps) {
                if (!sn.complete)
                    continue;
                bool live = false;
                for (const HudRec& r : sn.rec)
                    live = live || (r.kind == 0 && r.key == "mcd.hud.ok" && r.i == 1);
                if (live && (!pick || sn.score >= pick->score))
                    pick = &sn;
            }
            if (pick) {
                hud_pick = pick;
                for (const HudRec& r : pick->rec)
                    hud_pick_keys.insert(r.key);
                hud_swallow = true;
            }
        }
        InstallRec();
    }
    void PauseHudRecord() {
        host = hud_real;
        g_rec_self = nullptr;
        hud_recording = false;
        hud_paused = true;
    }
    void ResumeHudRecord() {
        hud_paused = false;
        InstallRec();
    }
    void EndHudRecord() {
        hud_paused = false;
        host = hud_real;
        g_rec_self = nullptr;
        hud_recording = false;
        if (hud_swallow && hud_pick) { // the values of a sample from before the teardown stand in
            for (const HudRec& r : hud_pick->rec) {
                if (r.kind == 0)
                    host.publish_i64(host.userdata, r.key.c_str(), r.i);
                else if (r.kind == 1)
                    host.publish_f64(host.userdata, r.key.c_str(), r.f);
                else if (r.kind == 2)
                    host.publish_text(host.userdata, r.key.c_str(), r.s.c_str());
                else
                    host.publish_address(host.userdata, r.key.c_str(), static_cast<std::uint64_t>(r.i));
            }
        } else if (!load_hold) { // a sample taken while a level load is on is never added: its values may be cleared ones
            const std::int64_t now = LoadClockMs();
            if (hud_snaps.empty() || now - hud_snaps.back().ms >= kSnapEveryMs) {
                if (hud_snaps.size() >= kSnapCount)
                    hud_snaps.erase(hud_snaps.begin());
                hud_snaps.push_back({now, {}, hud_score_now, hud_complete_now});
                hud_snaps.back().rec.swap(hud_rec_now);
            }
        }
        hud_swallow = false;
        hud_pick = nullptr;
    }

    void PublishHud() {
        // ---- the HUD values (a dead pawn, or candidates switched off: everything is absent) ----
        const bool live = core_ok && publish_candidates && chain.pawn != 0;
        const bool health_ok = live && SlotValid(K_HEALTH), max_health_ok = live && SlotValid(K_MAX_HEALTH);
        const bool souls_ok = live && SlotValid(K_SOULS), max_souls_ok = live && SlotValid(K_MAX_SOULS);
        PutF(C_HEALTH, health_ok, slots[K_HEALTH].value);
        PutF(C_MAX_HEALTH, max_health_ok, slots[K_MAX_HEALTH].value);
        PutF(C_SOULS, souls_ok, slots[K_SOULS].value);
        PutF(C_MAX_SOULS, max_souls_ok, slots[K_MAX_SOULS].value);
        const int scalar_keys[] = {K_HEALTH, K_MAX_HEALTH, K_SOULS, K_MAX_SOULS};
        const bool scalar_ok[] = {health_ok, max_health_ok, souls_ok, max_souls_ok};
        const Ch scalar_ch[] = {C_HEALTH, C_MAX_HEALTH, C_SOULS, C_MAX_SOULS};
        for (int i = 0; i < 4; ++i)
            if (scalar_ok[i])
                PutSrc(kChan[scalar_ch[i]].key, slots[scalar_keys[i]].src.c_str(), false);

        const bool xp_ok = live && SlotValid(K_XP);
        const McdUe::XpLevel lv = xp_ok ? McdUe::LevelFromXp(static_cast<McdUe::s64>(slots[K_XP].value)) : McdUe::XpLevel{};
        PutI(C_XP, lv.valid, static_cast<std::int64_t>(slots[K_XP].value));
        PutI(C_LEVEL, lv.valid, lv.level);
        PutI(C_XP_PM, lv.valid, lv.progress_pm);
        if (lv.valid) {
            PutSrc("mcd.xp", slots[K_XP].src.c_str(), false);
            PutSrc("mcd.level", "level curve of PlayerExperienceComponent.mXp", false);
        }

        // the game's counter is its current ammo slot: while a quiver's special arrows are loaded the page shows their number and type (mcd.arrows is that number then; the normal count is mcd.arrows_n)
        const auto normal_arrows = live ? hud.Arrows() : std::nullopt;
        const McdUe::Hud::AmmoInfo ammo = live ? hud.Ammo() : McdUe::Hud::AmmoInfo{};
        const bool special = ammo.special && ammo.count > 0;
        const auto arrows = special ? std::optional<McdUe::s32>(ammo.count) : normal_arrows;
        PutI(C_ARROWS_N, normal_arrows.has_value(), normal_arrows.value_or(0));
        PutI(C_ARROW_SP, live && ammo.valid, special ? 1 : 0);
        PutI(C_ARROW_KIND, special, ammo.kind);
        PutI(C_ARROW_ICON, special, special && PutAmmoIcons(ammo.kind) ? 1 : 0); // 1 only while the three picture keys are published this sample
        PutI(C_ARROWS, arrows.has_value(), arrows.value_or(0));
        if (arrows.value_or(-1) != last_arrows && arrow_logs < 200) { // every change of the count the page shows, with the age of the last read
            ++arrow_logs;
            Logf("arrows " + (last_arrows < 0 ? std::string("none") : std::to_string(last_arrows)) + " -> " + (arrows ? std::to_string(*arrows) : std::string("none")) + " (ArrowItemSlot.Count, read " +
                 std::to_string(stamp[A_ARROWS] > 0 ? static_cast<long long>((McdUe::NowUs() - stamp[A_ARROWS]) / 1000) : -1LL) + " ms ago)" + (special ? std::string(", ") + McdUe::AmmoKindName(ammo.kind) + " arrows, slot " + ammo.name : std::string()));
            last_arrows = arrows.value_or(-1);
        }
        if (arrows)
            PutSrc("mcd.arrows", special ? "ArrowItemSlot.Count of RangedAttackComponent.AmmoSlot" : "ArrowItemSlot.Count", false); // matched the game's HUD on the first device run
        const auto emeralds = live ? hud.Emeralds() : std::nullopt;
        PutI(C_EMERALDS, emeralds.has_value(), emeralds.value_or(0));
        if (emeralds)
            PutSrc("mcd.emeralds", "CharacterSaveData vector, key from the game's getter", false); // matched the game's HUD on the first device run

        for (int i = 0; i < McdUe::kSlotCount; ++i) {
            const auto cd = live ? hud.Cooldown(i) : std::nullopt;
            PutI(static_cast<Ch>(C_ART1_CD + i), cd.has_value(), cd.value_or(0));
        }
        int present_n = 0, known_n = 0;
        for (int i = 0; i < 3; ++i) {
            const auto pr = live ? hud.Present(i) : std::nullopt;
            PutI(static_cast<Ch>(C_ART1_PRESENT + i), pr.has_value(), pr.value_or(false) ? 1 : 0);
            known_n += pr.has_value() ? 1 : 0;
            present_n += pr.value_or(false) ? 1 : 0;
        }
        // what this sample is worth as a page to hold (see HudSnap)
        hud_complete_now = health_ok && max_health_ok && known_n == 3;
        hud_score_now = (hud_potion_now ? 8 : 0) + (arrows.value_or(0) > 0 ? 2 : 0) + 4 * present_n;
        // usable: the game's own greyed-out state of the hotbar widget (absent while no widget was found for the slot)
        for (int i = 0; i < 3; ++i) {
            ever[C_ART1_USABLE + i] = true; // always published from the first sample on (absent until a widget is found): the dock's state expression reads it
            const auto us = live ? hud.SlotUsable(i) : std::nullopt;
            PutI(static_cast<Ch>(C_ART1_USABLE + i), us.has_value(), us.value_or(false) ? 1 : 0);
        }
        // active: the game's busy frame on the hotbar widget (the gold border while a toggled or running item is on): the widget's busy byte, absent until read
        for (int i = 0; i < 3; ++i) {
            ever[C_ART1_ACTIVE + i] = true;
            const auto ac = live ? hud.SlotActive(i) : std::nullopt;
            PutI(static_cast<Ch>(C_ART1_ACTIVE + i), ac.has_value(), ac.value_or(false) ? 1 : 0);
        }
        // names: the internal item id made readable by rule (PrettyIdentifier); "" once an id is gone
        for (int i = 0; i < McdUe::kSlotCount; ++i)
            PutName(i, live);

        // 1 only while the pawn is valid and this sample read the HUD values (health and its maximum are the core of the dock)
        hud_ok_ = chain.ok() && health_ok && max_health_ok;
        drawing_ = hud_ok_ && chain.ok(); // the page draws its dock (game art or its own fallback, never "no hero") exactly while the chain is ok
        host.publish_i64(host.userdata, "mcd.hud.ok", hud_ok_ ? 1 : 0);

        // diagnostics
        host.publish_text(host.userdata, "mcd.hud.diag", diag_hud.c_str());
        host.publish_text(host.userdata, "mcd.cd.diag", diag_cd.c_str());
        host.publish_text(host.userdata, "mcd.usable.diag", diag_usable.c_str());
        host.publish_text(host.userdata, "mcd.cd.events.diag", diag_events.c_str());
        host.publish_text(host.userdata, "mcd.hud.offsets.diag", diag_offsets.c_str());
        host.publish_text(host.userdata, "mcd.hud.check.diag", diag_hud_check.c_str());
        const McdUe::HudStats& hs = hud.stats();
        host.publish_i64(host.userdata, "mcd.cd.walks", static_cast<std::int64_t>(hs.walks));
        host.publish_i64(host.userdata, "mcd.cd.walk_fail", static_cast<std::int64_t>(hs.walk_fail));
        host.publish_i64(host.userdata, "mcd.cd.disagree", static_cast<std::int64_t>(hs.disagree));
        host.publish_i64(host.userdata, "mcd.cd.disagree_persist", static_cast<std::int64_t>(hs.disagree_persist));
        host.publish_i64(host.userdata, "mcd.cd.lag", static_cast<std::int64_t>(hs.count_lag));
        host.publish_i64(host.userdata, "mcd.cd.skipped_match", static_cast<std::int64_t>(hs.skipped_match));
        host.publish_i64(host.userdata, "mcd.cd.fallback", static_cast<std::int64_t>(hs.fallback_hits));
        host.publish_i64(host.userdata, "mcd.cd.early_ends", static_cast<std::int64_t>(hs.early_ends));
        host.publish_i64(host.userdata, "mcd.cd.starts", static_cast<std::int64_t>(hs.cd_starts));
        if (!dumps.empty()) {
            const Dump& d = dumps[(samples / 180) % dumps.size()];
            host.publish_text(host.userdata, "mcd.disc.class", d.cls.c_str());
            host.publish_text(host.userdata, "mcd.disc.props", d.props.c_str());
            host.publish_text(host.userdata, "mcd.disc.props.diag", diag_disc.c_str());
            host.publish_text(host.userdata, "mcd.disc.progress", (std::to_string(disc_next) + "/" + std::to_string(discover.size())).c_str());
        }
    }

    void Step() {
        switch (phase) {
        case Phase::Refused:
            return;
        case Phase::WaitNames:
            state = "waiting for the engine's name table";
            if (samples % 30 == 0 && ue.Attached() && ue.NamesReady() && ue.Name(0) == "None") {
                phase = Phase::Indexing;
                Logf("name table up, count " + std::to_string(ue.NameCount()) + ", objects " + std::to_string(ue.ObjectCount()));
            }
            return;
        case Phase::Indexing: {
            SecTimer t(*this, S_INDEX);
            const bool done = ue.IndexStep(4096, 1000);
            const std::string full = std::to_string(ue.IndexCursor()) + "/" + std::to_string(ue.ObjectCount()) + " objects, " + std::to_string(ue.IndexedClasses()) + " classes";
            // the published text moves in tens of percent (the host logs every change of a published text), the log line says it all
            index_text = done ? full : "indexing " + std::to_string(ue.ObjectCount() > 0 ? static_cast<long long>(ue.IndexCursor()) * 10 / ue.ObjectCount() * 10 : 0) + " percent";
            state = "indexing classes";
            if (done) {
                Logf("class index done: " + full);
                phase = Phase::Check;
            }
            return;
        }
        case Phase::Check: {
            SecTimer t(*this, S_CHECK);
            for (std::size_t i = 0; i < McdUe::kOffsetRowCount; ++i) {
                char line[96];
                std::snprintf(line, sizeof line, "layout %s=0x%llX [%c]", McdUe::kOffsetRows[i].name,
                              static_cast<unsigned long long>(McdUe::kOffsetRows[i].value), McdUe::kOffsetRows[i].evidence);
                Logf(line);
            }
            check = ue.SelfCheck();
            check_summary = check.Summary();
            diag_check = McdUe::DiagSafe(check_summary);
            core_ok = check.CoreOk();
            Logf("self-check " + check_summary);
            std::string d = check.Details();
            for (std::size_t p = 0; p < d.size();) {
                const std::size_t e = d.find('\n', p);
                Logf("check " + d.substr(p, e == std::string::npos ? std::string::npos : e - p));
                if (e == std::string::npos)
                    break;
                p = e + 1;
            }
            if (!core_ok)
                chain.failed_at = "self-check failed";
            offsets = ue.ResolveChainOffsets();
            Logf("chain offsets " + offsets.Describe());
            state = core_ok ? "running" : "self-check FAILED: discovery only, no values published";
            phase = Phase::Run;
            return;
        }
        case Phase::Run:
            RunStep();
            return;
        }
    }

    // One chain walk (about 10 Hz, every sample while the pawn is missing).
    void ChainStep() {
        SecTimer t(*this, S_CHAIN);
        McdUe::PlayerChain c = ue.WalkPlayerChain(offsets);
        if (c.failed_at != last_failed_at) {
            Logf("chain: " + (c.failed_at.empty() ? std::string("reached the pawn") : "stopped at " + c.failed_at));
            last_failed_at = c.failed_at;
        }
        // a pawn at the same address can be a new object (the allocator reuses freed addresses): the identity (slot, serial, class, name) decides, not the address alone
        McdUe::ObjectIdent pawn_id;
        const bool pawn_id_ok = c.pawn && ue.ObjectIdentity(c.pawn, pawn_id);
        const bool pawn_reborn = c.pawn && c.pawn == last_pawn && pawn_id_ok && last_pawn_id_ok && pawn_id != last_pawn_id;
        if (pawn_reborn || (c.pawn && last_pawn && c.pawn != last_pawn))
            ++pawn_change_seq; // the loading watcher's "new pawn" (a pawn that never read as 0 in between is still a new one)
        if (pawn_id_ok) {
            last_pawn_id = pawn_id;
            last_pawn_id_ok = true;
        } else if (!c.pawn) {
            last_pawn_id_ok = false;
        }
        if (pawn_reborn) {
            Logf("pawn " + std::to_string(c.pawn) + " is a new object at the same address");
            hud.SetPawn(0, 0); // forgets everything cached for the old pawn
            last_pawn = 0;
        }
        if (c.pawn != last_pawn) {
            pawn_class = c.pawn ? ue.ClassName(c.pawn) : std::string{};
            Logf("pawn " + std::to_string(c.pawn) + " class '" + pawn_class + "' outer path '" + (c.pawn ? ue.OuterPath(c.pawn) : std::string{}) + "'");
            last_pawn = c.pawn;
            for (Slot& s : slots)
                s = {};
            for (u64& r : retry_at)
                r = 0;
        }
        hud.SetPawn(c.pawn, c.controller); // drops everything cached for another pawn
        chain = c;
        if (hider)
            hider->ObserveChain(chain);
    }

    void RunStep() {
        const bool pawn_ok = core_ok && publish_candidates && chain.pawn != 0;
        // What is due now. A section the heavy slot is not granted to stays due (a flag, not the sample number) and runs in a later sample.
        // pick up classes loaded after the first sweep (cheap: only new objects); every 120 samples, and every 4th sample while the array is still ahead of the index
        if (samples % 120 == 0 || (samples % 4 == 0 && !ue.IndexCaughtUp()))
            index_pending = true;
        if (samples % 120 == 60)
            check_pending = true;
        if (samples % 8 == 4 && disc_next < discover.size())
            disc_pending = true; // discovery: one class per 8 samples
        // once the HUD reader has settled the game is read in passes (see mcd_rates.h): the chain check, the HUD pass, the scalar reads and the health read each on their own tick
        const bool paced = period > 1 && pawn_ok && hud.Settled();
        if (paced) {
            ++paced_ticks;
            // the four parts of the HUD pass on their own ticks, kHudGap apart
            for (int k = 0; k < McdUe::Hud::kPassParts; ++k) {
                const u64 ph = (McdRates::kPhaseHud + static_cast<u64>(k) * std::max<u64>(1, period / 5)) % period;
                if (samples % period == ph)
                    hud_parts |= 1u << k;
                // the usable flags and busy byte (part 1) and the effect walk (part 2: cooldowns, potion) run twice a period (6 Hz at the default 3 Hz pass): a cooldown starts to show within about 170 ms
                if ((k == 1 || k == 2) && period >= 4 && samples % period == (ph + period / 2) % period)
                    hud_parts |= 1u << k;
            }
            if (samples % period == McdRates::kPhaseSlots % period)
                slots_due = true;
            if (samples % health_every == McdRates::kPhaseHealth % health_every)
                health_due = true;
        } else {
            ++unpaced_ticks;
            hud_parts = 0;
            slots_due = health_due = true;
        }
        if (core_ok && ((paced ? samples % period == McdRates::kPhaseChain % period : samples % 6 == 0) || !chain.pawn))
            chain_pending = true;
        // the HUD reader looks for lost hotbar widgets only while the page shows the dock; an unknown page counts as the dock (an older host)
        const char* page = host.get_text ? host.get_text(host.userdata, "__page") : nullptr;
        hud.SetWantWidgets(page == nullptr || std::strcmp(page, McdHide::kDockPage) == 0);
        hud.SetDockHidden(hider && hider->state() == McdHide::HideState::Active); // the widgets do not tick while the dock is hidden: usable and active are rebuilt from game state
        hud.SetSouls(core_ok && SlotValid(K_SOULS), slots[K_SOULS].value);
        hud.SetHealth(core_ok && SlotValid(K_HEALTH), slots[K_HEALTH].value); // the dead hero greys the slots
        hud.SetRebuildPause(load_watch.kind() == McdLoad::Kind::Level || ls_now == 1 || ls_now == 2, load_watch.kind() == McdLoad::Kind::Level && load_shown_ms < 0); // a level is loading: the old slots are empty
        const bool due[L_N] = {index_pending || chain_pending || (check_pending && pawn_ok) || disc_pending, pawn_ok && (paced ? (hud_parts & 0xdu) != 0 : hud.HeavyDue(samples)),
                               hider && core_ok && hider->HeavyDue(samples)};
        int lane = -1;
        // while the HUD's widget pass runs (the dock page is shown and a hotbar widget is missing) it gets the heavy slot on three ticks of four (it had one in three and
        // needed 14 s; the dock hider waits for its result). Each step keeps its own time budget, so no tick gets longer; the other lanes keep one tick in four.
        if (pawn_ok && due[L_HUD] && hud.SweepUrgent() && (samples & 3) != 3)
            lane = L_HUD;
        for (u64 k = 0; k < L_N && lane < 0; ++k) {
            const int l = static_cast<int>((samples + k) % L_N);
            if (due[l])
                lane = l;
        }
        for (int l = 0; l < L_N; ++l)
            if (due[l] && l != lane)
                ++heavy_deferred[l];

        if (lane == L_CORE) { // one of them per sample, the chain first
            // the chain walk is due every sample while there is no pawn and used to win every time, so the index never caught up on a growing array; they alternate now
            const bool index_first = index_pending && chain_pending && (samples & 1) != 0;
            if (chain_pending && !index_first) {
                chain_pending = false;
                ChainStep();
            } else if (index_pending) {
                index_pending = false;
                SecTimer t(*this, S_INDEX);
                ue.IndexStep(2048, 800);
            } else if (check_pending && pawn_ok) {
                check_pending = false;
                SecTimer tc(*this, S_CHECK);
                CheckHud();
            } else if (disc_pending) {
                disc_pending = false;
                SecTimer t(*this, S_DISC);
                DiscoverOne();
            }
        }
        if (pawn_ok) {
            // structure, arrows, and (at most 10 Hz) the effect walk, presence and emeralds; the light reads every sample, the heavy ones in the HUD lane
            if (!paced) {
                SecTimer t(*this, S_HUD);
                hud.Tick(samples, lane == L_HUD);
                // the value age line counted only the paced reads, so every pass over the object array (the HUD reads unpaced then) showed up as a 16 s gap on the device although the values were read
                const McdUe::HudStats& hs0 = hud.stats();
                const McdUe::s64 tnow = McdUe::NowUs();
                stamp[A_ARROWS] = tnow;
                if (hs0.usable_reads != age_usable_reads) {
                    age_usable_reads = hs0.usable_reads;
                    stamp[A_USABLE] = tnow;
                }
                if (hs0.walks != age_walks) {
                    age_walks = hs0.walks;
                    stamp[A_WALK] = tnow;
                }
            } else if (hud_parts != 0) {
                SecTimer t(*this, S_HUD);
                if ((hud_parts & 2u) && hud.TickPart(samples, true, 1)) {
                    hud_parts &= ~2u;
                    stamp[A_USABLE] = McdUe::NowUs();
                }
                if (lane == L_HUD) { // one heavy part per tick, the earliest due
                    for (int k : {0, 2, 3})
                        if ((hud_parts & (1u << k)) != 0) {
                            if (hud.TickPart(samples, true, k)) {
                                hud_parts &= ~(1u << k);
                                if (k == 2)
                                    stamp[A_WALK] = McdUe::NowUs();
                                if (k == 3)
                                    stamp[A_ARROWS] = McdUe::NowUs();
                            }
                            break;
                        }
                }
                hud.Touch(samples);
            } else {
                hud.Touch(samples); // no game read: the tick number moves on, the cooldowns advance on the module's clock
            }
            if (hider)
                hider->ObserveAnchors(hud.Anchors()); // the player's own hotbar widgets: they seed the dock hider's selection
            DrainEvents();
            SecTimer t(*this, S_SLOTS);
            // one scalar resolution per sample, round robin; a failed one is not retried for a second
            if (slots_due || !paced) {
                const int k = resolve_cursor++ % kKeyCount;
                if (!slots[k].resolved) {
                    if (samples >= retry_at[k] && !ResolveSlot(k))
                        retry_at[k] = samples + 60;
                } else if (paced ? (++slot_pass % 2 == 0) : (samples % 120 == static_cast<u64>(k))) {
                    if (!ue.VerifyObject(slots[k].instance))
                        slots[k] = {}; // an instance that stopped being the object it was (checked about every 2 s, one slot at a time)
                }
            }
            if (!paced) {
                for (Slot& s : slots)
                    if (s.resolved)
                        ReadSlot(s);
                stamp[A_HEALTH] = stamp[A_SOULS] = McdUe::NowUs();
            } else {
                if (health_due) {
                    if (!ReadPair(K_HEALTH, K_MAX_HEALTH)) {
                        for (const int k : {static_cast<int>(K_HEALTH), static_cast<int>(K_MAX_HEALTH)})
                            if (slots[k].resolved)
                                ReadSlot(slots[k]);
                    }
                    stamp[A_HEALTH] = McdUe::NowUs();
                    // souls with health (10 Hz): they gate which artifacts are usable and move with every kill
                    if (!ReadPair(K_SOULS, K_MAX_SOULS)) {
                        for (const int k : {static_cast<int>(K_SOULS), static_cast<int>(K_MAX_SOULS)})
                            if (slots[k].resolved)
                                ReadSlot(slots[k]);
                    }
                    stamp[A_SOULS] = McdUe::NowUs();
                }
                if (slots_due) {
                    if (slots[K_XP].resolved)
                        ReadSlot(slots[K_XP]);
                }
            }
            health_due = false;
            slots_due = false;
        }
        if (probe && core_ok && chain.pawn != 0)
            probe->Step(samples, chain.pawn, chain.controller, [this]() { return hud.World(); });
        if (mapview && core_ok && chain.pawn != 0)
            mapview->Step(samples, chain.pawn, [this]() { return hud.World(); });
        if (hider) {
            {
                SecTimer t(*this, S_HIDE_SCAN);
                hider->Scan(samples, core_ok && ue.IndexDone(), lane == L_HIDE || lane < 0, lane < 0); // the log-only report, the AROUND report and the census only when no other section is due // nothing else due: the background census may use the slot
            }
            DrainHideLog();
        }
        if (samples % 30 == 0) {
            SecTimer t(*this, S_DIAG);
            RefreshDiag();
        }
    }

    void Sample(const EdenDsmodHostApi& h) {
        const McdUe::s64 t0 = McdUe::NowUs();
        const u64 r0 = ReadsNow();
        host = h; // refresh the copy (the Reflection points at it)
        romfs->Set(h);
        if (!ue.Attached() && build_ok)
            ue.Attach(host, roots);
        Step();
        {
            SecTimer t(*this, S_PUBLISH);
            Publish();
        }
        ++samples;
        const double us = static_cast<double>(McdUe::NowUs() - t0);
        sample_us_avg += (us - sample_us_avg) / 64.0;
        EndSample(us, "sample", true, ReadsNow() - r0);
    }
};

EdenDsmodBool SupportsBuild(const char* build_id) { return McdUe::BuildHexMatches(build_id) ? EDEN_DSMOD_TRUE : EDEN_DSMOD_FALSE; }

void* Create(const EdenDsmodHostApi* host, const char* config_json) {
    try {
        if (!host)
            return nullptr;
        auto* in = new Instance;
        in->Init(*host, config_json);
        if (host->log)
            host->log(host->userdata, EDEN_DSMOD_LOG_INFO, "[mcd] Minecraft Dungeons companion module draft 0.0.55 (HUD values, usable, item names, run-time art layer, optional dock hider seeded from the hotbar widgets, one heavy section per sample, section budgets, a pass from both ends, a hider that waits, a class index that catches up, a hider that knows what it walked, a look at new objects every 3 s)");
        return in;
    } catch (...) {
        return nullptr;
    }
}

void Destroy(void* p) {
    try {
        auto* in = static_cast<Instance*>(p);
        if (in && in->hider) { // the only unload hook: put back whatever the hider changed (only where the field still holds our value)
            in->hider->Shutdown();
            in->DrainHideLog();
        }
        delete in;
    } catch (...) {
    }
}

// Callbacks never let an exception reach the C ABI.
void SampleEntry(void* instance, const EdenDsmodHostApi* host) {
    try {
        if (instance && host && host->read_memory && host->is_mapped && host->publish_i64 && host->publish_f64 && host->publish_text &&
            host->publish_address && host->log)
            static_cast<Instance*>(instance)->Sample(*host);
    } catch (...) {
    }
}

void Tick(void* instance, const EdenDsmodHostApi* host) {
    try {
        if (instance && host && host->read_memory && host->is_mapped && host->log)
            static_cast<Instance*>(instance)->TickStep(*host);
    } catch (...) {
    }
}

// ---- extensions: the asset layer's callbacks (any of them may run off the sampling thread; every throw is caught) ----------------------
constexpr char kFontTag[] = "MCDFONT1"; // what load_data("module:mcd:font") returns; the font itself comes through decode_font

EdenDsmodBool LoadImage(void* instance, const EdenDsmodHostApi* host, const char* key, void* receiver, EdenDsmodImageSink sink) {
    try {
        if (!instance || !host || !key || !sink)
            return EDEN_DSMOD_FALSE;
        auto* in = static_cast<Instance*>(instance);
        // the loading screen's frames are drawn from code (mcd_loading_art.cpp): no game state, no file, so a request at any time succeeds (the preload runs at the package's second tick)
        if (std::strncmp(key, "module:mcd:load:scene:", 22) == 0) {
            const char* d = key + 22;
            int k = 0, n = 0;
            for (; d[n] >= '0' && d[n] <= '9' && n < 4; ++n)
                k = k * 10 + (d[n] - '0');
            if (n == 0 || d[n] != 0 || k >= McdLoad::kFrames)
                return EDEN_DSMOD_FALSE;
            std::vector<std::uint8_t> frame(static_cast<std::size_t>(McdLoad::kSceneW) * McdLoad::kSceneH * 4);
            McdLoad::RenderScene(k, frame.data());
            sink(receiver, McdLoad::kSceneW, McdLoad::kSceneH, frame.data(), frame.size());
            return EDEN_DSMOD_TRUE;
        }
        if (in->mapview && std::strncmp(key, "module:mcd:map:", 15) == 0) { // the map's picture needs no file: it is drawn from the module's own data
            int w = 0, hh = 0;
            std::vector<std::uint8_t> rgba;
            if (!in->mapview->RenderKey(key, w, hh, rgba))
                return EDEN_DSMOD_FALSE;
            sink(receiver, static_cast<std::uint32_t>(w), static_cast<std::uint32_t>(hh), rgba.data(), rgba.size());
            return EDEN_DSMOD_TRUE;
        }
        if (!host->read_romfs)
            return EDEN_DSMOD_FALSE;
        in->romfs->Set(*host);
        McdArt::Image img;
        const bool is_logo = std::strcmp(key, McdLoad::kLogoKey) == 0;
        const McdUe::s64 t0 = is_logo ? McdUe::NowUs() : 0;
        if (!in->art || !in->art->LoadKey(key, img) || !img.Valid()) {
            if (is_logo)
                in->LogoResult(false, 0);
            return EDEN_DSMOD_FALSE;
        }
        if (is_logo)
            in->LogoResult(true, McdUe::NowUs() - t0);
        sink(receiver, img.w, img.h, img.rgba.data(), img.rgba.size());
        return EDEN_DSMOD_TRUE;
    } catch (...) {
        return EDEN_DSMOD_FALSE;
    }
}

EdenDsmodBool LoadData(void* instance, const EdenDsmodHostApi* host, const char* key, void* receiver, EdenDsmodDataSink sink) {
    try {
        if (!instance || !host || !key || !sink || std::strcmp(key, "module:mcd:font") != 0)
            return EDEN_DSMOD_FALSE;
        static_cast<Instance*>(instance)->romfs->Set(*host);
        sink(receiver, reinterpret_cast<const std::uint8_t*>(kFontTag), sizeof kFontTag - 1);
        return EDEN_DSMOD_TRUE;
    } catch (...) {
        return EDEN_DSMOD_FALSE;
    }
}

static_assert(sizeof(McdArt::AtlasGlyph) == sizeof(EdenDsmodFontGlyph), "glyph layout");

EdenDsmodBool DecodeFont(void* instance, const std::uint8_t* bytes, std::size_t size, void* receiver, EdenDsmodFontSink sink) {
    try {
        if (!instance || !bytes || !sink || size != sizeof kFontTag - 1 || std::memcmp(bytes, kFontTag, size) != 0)
            return EDEN_DSMOD_FALSE;
        auto* in = static_cast<Instance*>(instance);
        const std::shared_ptr<const McdArt::FontAtlas> atlas = in->art ? in->art->Font() : nullptr;
        if (!atlas || atlas->glyphs.empty())
            return EDEN_DSMOD_FALSE;
        std::vector<EdenDsmodFontGlyph> glyphs(atlas->glyphs.size());
        for (std::size_t i = 0; i < glyphs.size(); ++i) {
            const McdArt::AtlasGlyph& g = atlas->glyphs[i];
            glyphs[i] = {g.x, g.y, g.w, g.h, g.bearing_x, g.bearing_y, g.advance};
        }
        sink(receiver, atlas->line_height, atlas->first_codepoint, glyphs.data(), static_cast<std::uint32_t>(glyphs.size()));
        return EDEN_DSMOD_TRUE;
    } catch (...) {
        return EDEN_DSMOD_FALSE;
    }
}

void ConfigureExt(void*, const EdenDsmodHostExtensions*) {}
EdenDsmodBool OnAction(void*, const char*, std::int64_t) { return EDEN_DSMOD_FALSE; }

const EdenDsmodModuleExtensions kExt = {EDEN_DSMOD_EXT_VERSION, sizeof(EdenDsmodModuleExtensions), EDEN_DSMOD_EXT_HASH, ConfigureExt, OnAction, LoadImage};
const EdenDsmodFontExtensions kFontExt = {EDEN_DSMOD_FONT_EXT_VERSION, sizeof(EdenDsmodFontExtensions), EDEN_DSMOD_FONT_EXT_HASH, DecodeFont};
const EdenDsmodModuleDataExtensions kDataExt = {EDEN_DSMOD_DATA_EXT_VERSION, sizeof(EdenDsmodModuleDataExtensions), EDEN_DSMOD_DATA_EXT_HASH, LoadData};

const EdenDsmodModuleApi kApi = {
    EDEN_DSMOD_MODULE_ABI_VERSION,
    sizeof(EdenDsmodModuleApi),
    0,
    EDEN_DSMOD_MODULE_ABI_HASH,
    kTitleId,
    "Minecraft Dungeons companion (draft)",
    // WRITE_MEMORY: the dock hider's three fields (mcd_hide.cpp); TICK_WHEN_HIDDEN: its restore logic must run with the screen hidden
    EDEN_DSMOD_CAP_EXTENSIONS | EDEN_DSMOD_CAP_ROMFS_READ | EDEN_DSMOD_CAP_WRITE_MEMORY | EDEN_DSMOD_CAP_TICK_WHEN_HIDDEN,
    SupportsBuild,
    Create,
    Destroy,
    SampleEntry,
    Tick,
};

} // namespace

DSMOD_SDK_EXPORT_MODULE(kApi)
DSMOD_SDK_EXPORT_EXTENSIONS(kExt)
DSMOD_SDK_EXPORT_FONT_EXTENSIONS(kFontExt)
DSMOD_SDK_EXPORT_DATA_EXTENSIONS(kDataExt)
