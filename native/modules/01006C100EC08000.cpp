// SPDX-License-Identifier: GPL-3.0-or-later
//
// Minecraft Dungeons companion module, title 01006C100EC08000, game 1.17.0.0 (main build ID 13F573E3017996E41E3018A128EA6944).
//
// Draft 0.0.24 (the map tab with zoom controls; the notes on the earlier versions follow). 0.0.3 ran once on a device. Everything is read only EXCEPT the optional dock hider
// (mcd_hide.h), which is the module's first write to game memory: three fields, staged by the manifest's "mcd_hide_stage" (default 0 =
// log only, writes nothing), only with the page's switch on, always restored. All of it, and the only call of the host's write
// function, is in mcd_hide.cpp.
// 0.0.9: the HUD reader's pass runs from both ends of the object array and keeps the hotbar widgets it meets; the hider waits for its anchors and for
// the classes of its walk (learned from live widgets) instead of giving up; published texts change rarely (the host logs every change); reads of 250 us or more are the host's.
// 0.0.8: the dock hider selects from the three live hotbar widgets (no sweep of the object array), one heavy section per sample, per-section budgets and counters, no is_mapped probe before a read, a descending early-stopping widget pass.
// 0.0.7: every published value is published on every sample (the host clears its snapshot each tick), art diagnostics, dock hider range check and
// root finding, log-only switch, slow-sample profile. 0.0.6: the dock hider. 0.0.5: every image is served at its exact page size (box filter), a greyed icon key, the icon size from the manifest. 0.0.4 added the asset layer (mcd_art.h): the page's art, item icons and UI font are read from the player's own paks at run time.
//
//  1. Build gate: supports_build() and create() accept only this build (mcd_ue.h, BuildIdMatches).
//  2. Waits for the engine's name table, sweeps the object array once for classes, then runs the self-check (the live-run
//     checklist of VERIFY.md) and publishes its result as text.
//  3. Walks GEngine -> GameViewport -> GameInstance -> LocalPlayers[0] -> PlayerController -> Pawn, by property name when the
//     class index has the names and by the verified fixed offset otherwise, and cross-checks the two.
//  4. Discovery mode: logs and publishes the property list (name, type, offset) of a list of class names, so the right
//     names can be picked on the first device run. The list comes from "mcd_discover" in the manifest or the default below.
//  5. HUD values (cooldown-xp/FINDINGS.md, all static analysis, none seen on a live process):
//       health, max health, souls, max souls   plain floats on the attribute sets of the pawn's ability system component
//       xp, level, xp_pm                       PlayerExperienceComponent.mXp (int32) and the game's level curve
//       arrows                                 ItemSlot.Count of the ArrowItemSlot component
//       art1..art3 / potion cooldown, present  the active gameplay effect whose tag is the slot's cooldown tag
//       emeralds                               the save-data vector, through a key the first device run confirmed
//       art1..art3 usable                      the game's own hotbar widget: its greyed-out byte (0.0.3; not enough souls, busy, ...)
//       art1..art3 / potion name               the item's internal id (ItemInstance.ItemIdName), made readable by rule
//     Every property is resolved by name (mcd_ue.h Hud, kCandidates below); the static offset is a cross-check that shows up in
//     the diagnostics. A value that cannot be read is published as kAbsent (-2000000000) once it has been published before, so
//     the host never keeps showing an old number. mcd.<k>.unconfirmed = 1 is published only for a value whose source is still
//     unconfirmed; since the first device run that is none (arrows and emeralds matched the game's HUD).
#include <algorithm>
#include <cctype>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <exception>
#include <memory>
#include <mutex>
#include <string>
#include <unordered_map>
#include <vector>

#include "core/mods/dsmod_module_abi.h"
#include "core/mods/modules/dsmod_module_sdk.h"
#include "mcd_art.h"
#include "mcd_hide.h"
#include "mcd_map.h"
#include "mcd_mapview.h"
#include "mcd_rates.h"
#include "mcd_ue.h"

namespace {

using u32 = std::uint32_t;
using u64 = std::uint64_t;

constexpr u64 kTitleId = UINT64_C(0x01006C100EC08000);

// The value the manifest reads as "absent": its presence expressions are `value > -1000000000`.
constexpr std::int64_t kAbsent = -2000000000;

// ---- scalar candidates (class, property) ---------------------------------------------------------------------------------
// Source: cooldown-xp/FINDINGS.md and props.tsv (decoded from the game's generated property tables). Status D = verified
// statically, not on a live process. The previous guesses are gone: level, emeralds and arrows have no property at all
// (level comes from mXp, emeralds from the save data, arrows from the ArrowItemSlot; see mcd_ue.h Hud).
//   AttrSet     the instance is the attribute set of class `holder_name` among ASC.SpawnedAttributes (picked by class name)
//   PawnMember  the instance is the component the pawn's property `holder_name` points at
// `fixed` is the offset FINDINGS gives; the property is found by name, and a different offset is reported (and the by-name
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
    // the live-run items of FINDINGS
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
    // 0.0.7: where a sample's time goes. The longest samples of a 30 s window name their sections (log and Diagnostics), so a spike in the
    // host's 30 s line can be told apart from the host's own work (a /proc/self/maps parse, the page redraw) on the next run.
    // 0.0.8: every section has a budget of its own time and two counters. `over`: the section's own time (its time minus the reads that each took 1 ms
    // or more: those are the host's, see Reflection::Read) was above the budget, which is a bug in the module. `stall`: the section was above the budget only
    // because of such slow reads: a host or kernel stall the module cannot bound without a host change (HOST.md).
    enum Sec { S_INDEX, S_CHAIN, S_HUD, S_SLOTS, S_CHECK, S_HIDE_SCAN, S_DIAG, S_DISC, S_PUBLISH, S_HIDE_TICK, S_N };
    static constexpr const char* kSecName[S_N] = {"index", "chain", "hud", "slots", "check", "hide scan", "diag", "discover", "publish", "hide tick"};
    static constexpr const char* kSecKey[S_N] = {"index", "chain", "hud", "slots", "check", "hscan", "diag", "disc", "pub", "htick"};
    static constexpr double kSecBudgetUs[S_N] = {1200, 1000, 1500, 600, 1000, 1500, 600, 600, 800, 500};
    double sec_us[S_N]{}, sec_slow_us[S_N]{}, sec_max[S_N]{}, sec_max_pub[S_N]{};
    u64 sec_over[S_N]{}, sec_stall[S_N]{};
    // 0.0.18: where the reads go. Each module read is three reads on the Peanuts host (two range probes and the copy; run 15: 237 kernel reads a tick were about 80 module reads),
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
        if (counts && ++window_n >= kMaxWindow) {
            window_n = 0;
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
            {   // 0.0.10: the text is built here once per window, over and stall counts included (0.0.9 built them live: they moved, the text changed 1899 times in run 5b, a host log line each)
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
            {   // 0.0.18: the average cost of a call, section by section: module reads and microseconds (the max is in the line below)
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
    u64 window_n{};
    std::string sec_text{"first 30 s window running"}; // 0.0.10: the window's worst three sections, fixed at the window's end

    std::string state{"starting"}, check_summary, index_text;
    McdUe::SelfCheckResult check;
    McdUe::ChainOffsets offsets;
    McdUe::PlayerChain chain;
    std::string last_failed_at{"?"}, pawn_class;
    u64 last_pawn{};

    Slot slots[kKeyCount];
    u64 retry_at[kKeyCount]{};
    // 0.0.18: the pacing (mcd_rates.h). `period` ticks between two passes; a section whose pass is not due makes no game read and its last values are published again.
    u64 period{McdRates::PeriodFor(McdRates::kDefaultSampleHz)};
    u64 health_every{McdRates::kHealthEvery};
    unsigned hud_parts{};   // the parts of the HUD pass that are due (bit k = part k, see Hud::TickPart)
    bool slots_due{}, health_due{};
    std::unique_ptr<McdMapView::View> mapview; // 0.0.21: the map tab (reads only; no read at all while the page is not "map")
    std::unique_ptr<McdMap::Probe> probe; // 0.0.19: the log-only map probe (manifest "mcd_map_probe": 1; never written to the game)
    bool index_behind_known{};
    std::int64_t index_behind{};
    u64 slot_pass{};
    u64 paced_ticks{}, unpaced_ticks{};
    int resolve_cursor{};
    std::string cand_mismatch; // "Class Prop" of scalar rows whose by-name offset differs from FINDINGS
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
        ExtractStringArray(config_json, "mcd_discover", discover);
        icon_px = McdArt::UintFromJson(config_json, "mcd_icon_px", 16, 256, kIconPxDefault);
        // 0.0.18: how often the game is read (1..60 a second; a value outside is clamped; none = 3)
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
        }
        ue.SetChainRecheck(period > 1 ? 4 : 1);
        Logf("read rates: the game is read every " + std::to_string(period) + " ticks (" + std::to_string(McdRates::kTickHz / period) + " a second), health every " + std::to_string(health_every) + " ticks; no read on the ticks in between");
        {
            McdHide::Config hc = McdHide::ParseConfig(config_json);
            if (!build_ok)
                hc.stage = 0; // another build: the hider never runs (the module is refused anyway)
            hider = std::make_unique<McdHide::HudHider>(ue, host, std::move(hc));
            hider->SetSoloEvery(period);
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
            if (kind != c.kind) { // not the type FINDINGS says: fail closed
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
            // 0.0.11: the class index keeps up with the object array after its first pass; the text says how far behind it is (thousands; no host log line: not a .diag key)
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
            if (++events_logged <= 400)
                Logf("cd " + e);
            else if (events_logged == 401)
                Logf("cd event log capped at 400 lines");
        }
    }

    // The item's icon key, published on EVERY sample. The host clears its snapshot of published values before each tick (mod_runtime.cpp:
    // snapshot.texts.clear() ...), so a value published only when it changed is there for one tick and then gone: that is why the 0.0.6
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
            font = "ready in " + std::to_string(art->font_ms.load()) + " ms at " + std::to_string(art_font_at_ms) + " ms";
        } else if (const std::string err = McdUe::DiagSafe(art->last_error(), 60); !err.empty()) {
            font += " " + err;
        }
        host.publish_text(host.userdata, "mcd.art.font", font.c_str());
        host.publish_text(host.userdata, "mcd.art.font.diag", font.c_str());
        host.publish_i64(host.userdata, "mcd.art.ready", ready ? 1 : 0);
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
        // 0.0.10: not a ".diag" key: the host writes a log line for every change of those (see sec_text)
        host.publish_text(host.userdata, "mcd.sec.text", sec_text.c_str());
    }

    // The hider's numbers and texts (all letters, digits and spaces where the host font draws them).
    void PutHide() {
        if (!hider)
            return;
        const McdHide::Stats& st = hider->stats();
        host.publish_i64(host.userdata, "mcd.hide.state", static_cast<std::int64_t>(hider->state()));
        host.publish_i64(host.userdata, "mcd.hide.stage", hider->stage());
        host.publish_text(host.userdata, "mcd.hide.reason", McdUe::DiagSafe(hider->reason(), 120).c_str());
        host.publish_text(host.userdata, "mcd.hide.diag", hider->diag().c_str());
        host.publish_text(host.userdata, "mcd.hide.root", hider->root_text().c_str());
        host.publish_i64(host.userdata, "mcd.hide.targets", hider->targets());
        host.publish_i64(host.userdata, "mcd.hide.writes", static_cast<std::int64_t>(st.writes));
        host.publish_i64(host.userdata, "mcd.hide.restores", static_cast<std::int64_t>(st.restores));
        host.publish_i64(host.userdata, "mcd.hide.reasserts", static_cast<std::int64_t>(st.reasserts));
        host.publish_i64(host.userdata, "mcd.hide.validation_failures", static_cast<std::int64_t>(st.validation_failures));
        // 0.0.7: the log-only mode (stage 0): the switch can be flipped, nothing is written; `would` is 1 while every condition of a hide holds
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

    void Publish() {
        if (diag_state_src != state) {
            diag_state_src = state;
            diag_state = McdUe::DiagSafe(state);
        }
        host.publish_text(host.userdata, "mcd.state", state.c_str());
        host.publish_text(host.userdata, "mcd.state.diag", diag_state.c_str());
        if (mapview) { // 0.0.21: the map tab's texts (the picture is named by revision: "module:mcd:map:<n>")
            host.publish_text(host.userdata, "mcd.map.img", mapview->image_key().c_str());
            host.publish_text(host.userdata, "mcd.map.status", mapview->status().c_str());
            host.publish_text(host.userdata, "mcd.map.counts", mapview->counts().c_str());
            host.publish_text(host.userdata, "mcd.map.world", mapview->world_name().c_str());
            host.publish_text(host.userdata, "mcd.map.info", mapview->diag().c_str());
            host.publish_i64(host.userdata, "mcd.map.shown", mapview->shown() ? 1 : 0);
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
        // 0.0.10: how far the class index is behind the object array (the gate of the HUD pass and the hider was "caught up" until 0.0.9)
        // 0.0.18: refreshed with the diagnostics (every 30 ticks): ObjectCount() reads the game, and this line read it on every tick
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
        if (phase != Phase::Run)
            return;
        host.publish_i64(host.userdata, "mcd.chain.ok", chain.ok() ? 1 : 0);
        host.publish_text(host.userdata, "mcd.chain.failed_at", chain.failed_at.c_str());
        host.publish_text(host.userdata, "mcd.chain.offsets", offsets.Describe().c_str());
        host.publish_text(host.userdata, "mcd.chain.offsets.diag", diag_chain_offsets.c_str());
        if (chain.pawn) {
            host.publish_address(host.userdata, "mcd.pawn", chain.pawn);
            host.publish_text(host.userdata, "mcd.pawn.class", pawn_class.c_str());
        }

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

        const auto arrows = live ? hud.Arrows() : std::nullopt;
        PutI(C_ARROWS, arrows.has_value(), arrows.value_or(0));
        if (arrows)
            PutSrc("mcd.arrows", "ArrowItemSlot.Count", false); // matched the game's HUD on the first device run
        const auto emeralds = live ? hud.Emeralds() : std::nullopt;
        PutI(C_EMERALDS, emeralds.has_value(), emeralds.value_or(0));
        if (emeralds)
            PutSrc("mcd.emeralds", "CharacterSaveData vector, key from the game's getter", false); // matched the game's HUD on the first device run

        for (int i = 0; i < McdUe::kSlotCount; ++i) {
            const auto cd = live ? hud.Cooldown(i) : std::nullopt;
            PutI(static_cast<Ch>(C_ART1_CD + i), cd.has_value(), cd.value_or(0));
        }
        for (int i = 0; i < 3; ++i) {
            const auto pr = live ? hud.Present(i) : std::nullopt;
            PutI(static_cast<Ch>(C_ART1_PRESENT + i), pr.has_value(), pr.value_or(false) ? 1 : 0);
        }
        // usable: the game's own greyed-out state of the hotbar widget (absent while no widget was found for the slot)
        for (int i = 0; i < 3; ++i) {
            ever[C_ART1_USABLE + i] = true; // always published from the first sample on (absent until a widget is found): the dock's state expression reads it
            const auto us = live ? hud.SlotUsable(i) : std::nullopt;
            PutI(static_cast<Ch>(C_ART1_USABLE + i), us.has_value(), us.value_or(false) ? 1 : 0);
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
            // 0.0.9: the published text moves in tens of percent (the host logs every change of a published text), the log line says it all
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
        // 0.0.10: pick up classes loaded after the first sweep (cheap: only new objects); every 120 samples, and every 4th sample while the array is still ahead of the index
        if (samples % 120 == 0 || (samples % 4 == 0 && !ue.IndexCaughtUp()))
            index_pending = true;
        if (samples % 120 == 60)
            check_pending = true;
        if (samples % 8 == 4 && disc_next < discover.size())
            disc_pending = true; // discovery: one class per 8 samples
        // 0.0.18: once the HUD reader has settled the game is read in passes (see mcd_rates.h): the chain check, the HUD pass, the scalar reads and the health read each on their own tick
        const bool paced = period > 1 && pawn_ok && hud.Settled();
        if (paced) {
            ++paced_ticks;
            // the four parts of the HUD pass on their own ticks, kHudGap apart
            for (int k = 0; k < McdUe::Hud::kPassParts; ++k)
                if (samples % period == (McdRates::kPhaseHud + static_cast<u64>(k) * std::max<u64>(1, period / 5)) % period)
                    hud_parts |= 1u << k;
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
        const bool due[L_N] = {index_pending || chain_pending || (check_pending && pawn_ok) || disc_pending, pawn_ok && (paced ? (hud_parts & 0xdu) != 0 : hud.HeavyDue(samples)),
                               hider && core_ok && hider->HeavyDue(samples)};
        int lane = -1;
        for (u64 k = 0; k < L_N && lane < 0; ++k) {
            const int l = static_cast<int>((samples + k) % L_N);
            if (due[l])
                lane = l;
        }
        for (int l = 0; l < L_N; ++l)
            if (due[l] && l != lane)
                ++heavy_deferred[l];

        if (lane == L_CORE) { // one of them per sample, the chain first
            // 0.0.10: the chain walk is due every sample while there is no pawn and used to win every time, so the index never caught up on a growing array (run 5b); they alternate now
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
            } else if (hud_parts != 0) {
                SecTimer t(*this, S_HUD);
                if ((hud_parts & 2u) && hud.TickPart(samples, true, 1))
                    hud_parts &= ~2u;
                if (lane == L_HUD) { // one heavy part per tick, the earliest due
                    for (int k : {0, 2, 3})
                        if ((hud_parts & (1u << k)) != 0) {
                            if (hud.TickPart(samples, true, k))
                                hud_parts &= ~(1u << k);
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
            } else {
                if (health_due) {
                    if (!ReadPair(K_HEALTH, K_MAX_HEALTH)) {
                        for (const int k : {static_cast<int>(K_HEALTH), static_cast<int>(K_MAX_HEALTH)})
                            if (slots[k].resolved)
                                ReadSlot(slots[k]);
                    }
                }
                if (slots_due) {
                    if (!ReadPair(K_SOULS, K_MAX_SOULS)) {
                        for (const int k : {static_cast<int>(K_SOULS), static_cast<int>(K_MAX_SOULS)})
                            if (slots[k].resolved)
                                ReadSlot(slots[k]);
                    }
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
                hider->Scan(samples, core_ok && ue.IndexDone(), lane == L_HIDE || lane < 0); // nothing else due: the background census may use the slot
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
            host->log(host->userdata, EDEN_DSMOD_LOG_INFO, "[mcd] Minecraft Dungeons companion module draft 0.0.24 (HUD values, usable, item names, run-time art layer, optional dock hider seeded from the hotbar widgets, one heavy section per sample, section budgets, a pass from both ends, a hider that waits, a class index that catches up, a hider that knows what it walked, a look at new objects every 3 s)");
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
        if (!in->art || !in->art->LoadKey(key, img) || !img.Valid())
            return EDEN_DSMOD_FALSE;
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
