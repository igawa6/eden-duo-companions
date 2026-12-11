// SPDX-License-Identifier: GPL-3.0-or-later
//
// The dock hider: the module's ONLY code that writes game memory (since 0.0.6). Optional, staged, fully reversible.
// Design, facts and evidence tags (D = disassembly, I = inferred): ../hide-hud/FINDINGS.md and ../hide-hud/IMPLEMENTATION.md.
//
// Three fields, nothing else, ever:
//   W3  hotbar background plate   1 byte   [[HUD + 0x448] + 0x28]     = 0       (stage 1 and 2)
//   W2  UObject visibility        1 byte   [widget + 0xb7]            = 2 (ESlateVisibility::Hidden)   (stage 1, on each root widget)
//   W1  Slate  visibility         2 bytes  [slate widget + 0xa0]      = 04 01 (EVisibility::Hidden, IsSet)   (stage 1, on each root widget)
// 0.0.14: NO opacity is written, ever (run 10: opacity on the root poisoned the InvalidationBox caches below it).
// Stage 0 (the default) writes nothing: it finds, validates and LOGS what stages 1 and 2 would write.
//
// Every write goes through HudHider::Store (mcd_hide.cpp), the only caller of the host's write_memory in the whole module.
// Threading: the host's tick thread, like the rest of the module (sample and tick run on one thread). Scan() belongs to
// sample (it needs the visible screen), Tick() to tick (it also runs while the second screen is hidden: restoring must
// not depend on the screen being shown).
#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <map>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <vector>

#include "mcd_rates.h"
#include "mcd_ue.h"

namespace McdHide {

using u8 = std::uint8_t;
using u32 = std::uint32_t;
using s32 = std::int32_t;
using u64 = std::uint64_t;
using s64 = std::int64_t;

inline constexpr char kFlagKey[] = "@flag:mcd.hide_dock"; // the page's persisted toggle (manifest flags / persist_flags)
inline constexpr char kDockPage[] = "dock";               // the page id whose widgets mirror the game's dock

// ---- layout, main build 13F573E3017996E41E3018A128EA6944 only (FINDINGS: D = disassembly) ----------------------------------
namespace Lay {
inline constexpr u64 WidgetOpacity = 0xb8;      // D  UWidget::RenderOpacity float, and the same offset in the SWidget (UWidget::SetRenderOpacity 0x26f4970)
inline constexpr u64 WidgetVisibility = 0xb7;   // D  UWidget visibility byte (logged only, never written)
inline constexpr u64 WidgetSlot = 0x28;         // I  UWidget::Slot (found by name when the class index has it)
inline constexpr u64 PanelSlotParent = 0x28;    // I  UPanelSlot::Parent
inline constexpr u64 WidgetMy = 0xd8;           // D  UWidget::MyWidget (TWeakPtr<SWidget>): object pointer, controller at +0xe0
inline constexpr u64 WidgetMyCtl = 0xe0;
inline constexpr u64 WidgetMyGc = 0xe8;         // D  UWidget::MyGCWidget (TSharedPtr<SWidget>): object pointer, controller at +0xf0
inline constexpr u64 WidgetMyGcCtl = 0xf0;
inline constexpr u64 CtlStrong = 8;             // D  shared reference controller: int32 strong count
inline constexpr u64 WidgetMinClassSize = 0xb8; // the widget class must hold the visibility byte (0.0.14: the field written is +0xb7)
// 0.0.14: the Slate side. SWidget::Visibility is a TAttribute<EVisibility> in this build: value byte +0xa0, bIsSet +0xa1, getter delegate pointer +0xa8, its size +0xb0
// (SWidget ctor 0x1b0a110.., SWidget::SetVisibility 0x1b0a6d0 = vtable slot 0x1d0, which then calls SWidget::Invalidate 0x1b067d0 with flags 7).
inline constexpr u64 SlateVis = 0xa0;           // D  EVisibility value byte
inline constexpr u64 SlateVisSet = 0xa1;        // D  bIsSet
inline constexpr u64 SlateVisGetter = 0xa8;     // D  getter delegate object pointer (0 = unbound)
inline constexpr u64 SlateVisGetterSize = 0xb0; // D  getter delegate size (0 = unbound)
inline constexpr u64 SlateCache = 0x160;        // D  layout cache pointer (+0x168 its shared controller): non-zero on a widget that sits in an InvalidationBox cache
inline constexpr u8 EvVisible = 0x19, EvCollapsed = 2, EvHidden = 4, EvHitTestInvisible = 1, EvSelfHitTestInvisible = 0x11; // D  constants set at 0x1a930c8..0x1a93118
inline constexpr u8 UvHidden = 2;               // D  ESlateVisibility::Hidden (UWidget::SetVisibility maps 1,2,3,4 to Collapsed, Hidden, HitTestInvisible, SelfHitTestInvisible via 0x8081e20)
// EVisibility byte of an ESlateVisibility byte (0 = Visible); 0 when the byte is not 0..4
inline constexpr u8 EvOf(u8 u) { return u == 0 ? EvVisible : u == 1 ? EvCollapsed : u == 2 ? EvHidden : u == 3 ? EvHitTestInvisible : u == 4 ? EvSelfHitTestInvisible : u8{0}; }
inline constexpr bool EvKnown(u8 e) { return e == EvVisible || e == EvCollapsed || e == EvHidden || e == EvHitTestInvisible || e == EvSelfHitTestInvisible; }
inline constexpr u64 ControllerMyHud = 0x3c0;   // D  APlayerController::MyHUD (found by name when possible)
inline constexpr u64 ControllerHudFlag = 0x87c; // D  logged only (FINDINGS: "!= 4" means the HUD exists)
inline constexpr u64 HudBackground = 0x448;     // D  DungeonHUD: HotBarBackground* (a UObject made by NewObject, outer = the HUD; code 0x1008490)
inline constexpr u64 HudVisible = 0x420;        // D  DungeonHUD::bIsVisible: NEVER written (it also hides world health bars and objectives)
inline constexpr u64 BgVisible = 0x28;          // D  HotBarBackground: first member after the 0x28 byte UObject; Draw returns when it is 0 (0x1009090)
inline constexpr u64 BgMinClassSize = 0x29;
} // namespace Lay

// The dock's own widget classes (FINDINGS "Targets"). A widget whose class derives from one of these is a dock widget.
inline constexpr const char* kDockClasses[] = {"DungeonsHotbarSlotItemSlotLite", "DungeonsSoulBarLite", "DungeonsHotbarCurrencyIconBase",
                                               "CurrencyCounterWidgetBase", "LevelCounterWidget", "HotbarConnectionStatusWidget"};
inline constexpr std::size_t kDockClassCount = sizeof kDockClasses / sizeof kDockClasses[0];

// ---- settings (read from the package manifest the host hands to create()) ---------------------------------------------------
// "mcd_hide_stage": 0 log only (default), 1 plate only, 2 plate and the root widget(s). Anything else means 0.
// "mcd_hide_bg_class": the expected class name of the plate object (default HotBarBackground, from the code at 0x1538cf0).
// "mcd_hide_neutral": ["ClassName", ...] widget classes the root's soundness rule ignores (a Blueprint helper seen in the log).
struct Config {
    int stage{0};
    std::string bg_class{"HotBarBackground"};
    std::vector<std::string> neutral;
    std::string problem; // non-empty when a setting was invalid (the stage is then 0)
    bool plate_only{};   // tests only (never set by ParseConfig): stage 2 writes the plate byte and no widget, the behaviour of stage 1 up to 0.0.11
};
Config ParseConfig(const char* json);

// ---- what the module tells the hider on every tick -----------------------------------------------------------------------------
struct Inputs {
    bool toggle{};       // the user's persisted switch (@flag:mcd.hide_dock)
    bool aux_known{};    // the host answered __aux_present
    bool aux_present{};  // the second screen exists
    bool page_known{};   // the host answered __page
    bool page_dock{};    // the page shown is the dock page
    bool hud_ok{};       // mcd.hud.ok is 1 (the dock page shows data, not "no hero")
    bool drawing{};      // the companion's own dock (game art or the package-drawn fallback) is drawing
};

enum class HideState : int { Off = 0, Active = 1, Unavailable = 2, Killed = 3, LogOnly = 4 }; // LogOnly: stage 0, the switch works, nothing is written

struct Stats {
    u64 writes{};               // stores of the hiding value that succeeded (first hide and re-asserts)
    u64 restores{};             // stores of a remembered original that succeeded
    u64 reasserts{};            // writes that put our value back after the game had restored the original (subset of writes)
    u64 validation_failures{};  // stores refused because a pre-write validation failed (two end the feature)
    u64 refused{};              // stores refused by a static gate (stage, build, conditions, killed)
    u64 deferred{};             // stores postponed (a value is not settled yet): not a failure
    u64 foreign{};              // fields found holding neither the original nor our value: left alone
    u64 gc_marks{};             // 0.0.13: validations that saw a garbage-collector mark and waited instead of failing
    u64 kept{};                 // 0.0.13: remembered fields carried over to the same root by a re-plan (no write, no new original)
    u64 plate_reasserts{};      // 0.0.16: the game set the plate byte to 1 again while hiding and it was put back to 0 (a normal event)
    u64 ended{};                // 0.0.14: roots whose widget was destroyed (level change): a normal end of the plan, not a failure
    u64 cheap_checks{};         // 0.0.14: hide-tick samples that read only the field (no full validation)
    u64 forgotten{};            // remembered fields dropped without a write (world change, restore not safe)
    u64 restore_skipped{};      // restores not done because the field no longer held our value
    u64 rebinds{};              // a Slate widget replaced under a root: bound again without a write to the old one
    u64 scans{}, scan_widgets{}, link_ticks{};
    u64 seed_steps{};           // sample steps spent on the seeded selection (up walk, down walk, links, report)
    u64 seed_over{};            // steps that ended on the time budget with work left (resumed in a later sample)
    u64 props_waits{};          // 0.0.9: selections that waited because a class or property of the seed walk was not known yet
    u64 deferred_scans{};       // samples the module gave the heavy slot to another section while this one was due
    u64 census_objects{}, census_dock{}, census_live{}, census_strays{}; // the background census of the whole object array (report only)
    bool census_done{};
};

// ---- pure root selection (no memory): testable on its own -----------------------------------------------------------------------
struct Obj {
    u64 addr{}, cls{}, outer{};
    u32 index{}, serial{}, name_index{}, name_number{};
    u64 parent{};      // Slot.Parent (the panel this widget was added to), 0 = none read; a dynamic child's real parent, its outer is not (the player controller or the world)
    bool live{true};   // a Slate widget with a strong count exists, and the widget belongs to the player's screen (set by the link phase; tests leave it true)
    bool mine{};       // the outer chain reaches the local player controller
    bool keep_{};      // scratch of the link phase
};
struct ClassFacts {
    std::string name;
    bool widget{}, tree{}, user{}, dock{}, neutral{}, inval{}, panel{};
};
using ClassTable = std::unordered_map<u64, ClassFacts>;

struct Candidate {
    u64 addr{};
    std::string cls;
    int covers{}, total{};
    int subtree{}, under_dock{};
    std::vector<std::pair<std::string, int>> foreign; // class name and count of foreign UserWidgets below
    std::vector<u64> direct;                           // widgets below that are not under a dock widget (capped), what the root also holds
    bool sound{};
    std::string verdict;
};
struct Selection {
    std::vector<u64> dock;      // every live dock widget
    int dock_all{};             // dock widgets found by class, live or not
    int groups{};               // distinct top-level roots (the highest widget of each up-chain) holding a live dock widget
    std::vector<u64> tops;      // those tops
    std::vector<u64> uncovered; // dock widgets no chosen root covers
    int mode{0};                // 0 none, 1 one root, 2 per-group fallback
    std::vector<u64> roots;
    std::vector<Candidate> candidates;
    std::string reason;
    bool by_container{};        // 0.0.12: the root is the hotbar container of the anchors' chain
};
inline constexpr int kMaxChain = 64;   // depth cap of the logged outer / parent chains
inline constexpr int kMaxUp = 256;     // depth cap of the selection's up and down walks (a cycle ends them earlier: every walk keeps a visited set)
// 0.0.12: `anchors` are the player's own hotbar slot widgets (the module's matched ones). With them the root is chosen by STRUCTURE: the highest UserWidget on the
// anchors' own up-chain whose class name starts with kContainerPrefix ("UMG_Hotbar_": run 7 logged UMG_Hotbar_Solo_C and UMG_Hotbar_XCloud_C), below the first
// HUD-level widget (IsVetoClass). Everything under it is the dock, so the "foreign UserWidget" rule does not apply to it; a widget under it whose class
// IsVetoClass names (damage pops, navigation bar, adventure hub, armor notifications, the whole-HUD widgets) refuses the container (no plan).
Selection SelectRoots(const std::vector<Obj>& objs, const ClassTable& classes, const std::vector<u64>& anchors = {});
inline constexpr const char* kContainerPrefix = "UMG_Hotbar_";
bool IsContainerClass(const std::string& name);
bool IsVetoClass(const std::string& name);
inline u64 UpOf(const Obj& o) { return o.parent ? o.parent : o.outer; } // the one parent relation: Slot.Parent when read, else the outer

// ---- the hider ---------------------------------------------------------------------------------------------------------------------
class HudHider {
public:
    // `host` is the instance's own copy of the host table (refreshed by the module on every callback); it must outlive the hider.
    HudHider(McdUe::Reflection& ue, const EdenDsmodHostApi& host, Config cfg);
    ~HudHider() = default;
    HudHider(const HudHider&) = delete;
    HudHider& operator=(const HudHider&) = delete;

    int stage() const { return cfg_.stage; }
    void SetSoloEvery(u64 n) { solo_every_ = n ? n : 1; } // 0.0.18: the sample rate, in ticks (mcd_rates.h)
    // 0.0.12: stage 1 writes the root widget's opacity (W2 on the UObject, W1 on its Slate widget); stage 2 adds the plate byte (W3), and only where it reads 1.
#ifdef MCD_PRE_012
    // 0.0.11 (kept only so the tests can show the new cases failing on that behaviour): stage 1 = the plate alone, stage 2 = the plate and the roots
    bool RootsStage() const { return cfg_.stage >= 2 && !cfg_.plate_only; }
    bool PlateStage() const { return cfg_.stage >= 1; }
#else
    bool RootsStage() const { return cfg_.stage >= 1 && !cfg_.plate_only; }
    bool PlateStage() const { return cfg_.stage >= 2; }
#endif
    const Config& config() const { return cfg_; }

    // The engine chain (sample: after its own walk; hidden tick: a private walk). A change of controller, HUD or plate is a world
    // change: everything remembered is forgotten WITHOUT a write.
    void ObserveChain(const McdUe::PlayerChain& chain);
    // The hotbar slot widgets the module's own pass matched to the player's three artifact slots (0 = none): the player's live dock. Since 0.0.8
    // they are the SEED of the selection: the hider walks up from them to the top of their tree, then down that tree, and never sweeps the object array
    // to find widgets (0.0.7 did, kept the first 60000 widgets of 612587 objects, and so never saw the live ones at high indices).
    void ObserveAnchors(const std::array<u64, 3>& a) { anchors_ = a; }

    // sample side: the seeded selection and its report, in steps that each end on a clock check. `core_ready` is true once the class index exists;
    // `heavy_ok` false means the module gave this sample's one heavy slot to another section (the scan waits, nothing is lost). It runs only while the
    // dock page is shown (the HUD reader finds the anchors only then).
    void Scan(u64 sample, bool core_ready, bool heavy_ok = true);
    // True when Scan would do selection work now (a seed or a report in progress, or one due and settled): it wants the heavy slot.
    bool HeavyDue(u64 sample) const;
    bool around_busy() const { return around_active_ || around_demand_; }
    // True when only the background census is left to do: it takes the slot when no other section wants it.
    bool IdleDue() const;
    // A short state for the diagnostics.
    std::string ScanText() const;

    // tick side: the conditions, the restores and (stage 1, 2 and the toggle on) the stores. Runs with the screen hidden too.
    void Tick(const Inputs& in);

    // destroy(): put every remembered original back (only where the field still holds our value).
    void Shutdown();

    // What the module publishes.
    HideState state() const { return state_; }
    const std::string& reason() const { return reason_; }
    const std::string& root_text() const { return root_text_; }
    const std::string& diag() const { return diag_; }
    int targets() const;
    bool would_hide() const { return would_; }              // stage 0: the switch is on and every condition holds; nothing was written
    int would_targets() const;                              // fields a stage 2 run would store now (plate + 2 per root)
    int live_dock() const { return static_cast<int>(sel_.dock.size()); }
    int dock_groups() const { return sel_.groups; }
    const Stats& stats() const { return stats_; }
    bool killed() const { return killed_; }
    const std::string& kill_reason() const { return kill_reason_; }
    std::vector<std::string> TakeLog();

    // Test and report access.
    const Selection& selection() const { return sel_; }
    bool plan_ready() const { return plan_ready_; }
    bool AnyApplied() const;

private:
    enum class Kind : u8 { Plate, UObj, Slate };
    enum class Op : u8 { Hide, Unhide };
    enum class Res : u8 { Written, NoChange, Refused, Failed, Deferred, Skipped };

    // One remembered field.
    struct Cell {
        Kind kind{Kind::Plate};
        u64 addr{};          // the field's address (0 = not bound yet)
        u64 owner{};         // the widget (UObj, Slate) or the HUD (Plate)
        u64 aux{};           // the plate object (Plate)
        u32 owner_index{}, owner_serial{}, aux_index{}, aux_serial{};
        std::string cls;     // expected class name of the owner
        u8 size{4};
        u8 orig[4]{}, ours[4]{};
        bool have{};         // `orig` is remembered
        bool applied{};      // our value has been stored and not yet restored
        bool at_ours{};      // the field held our value at the last store attempt (by us, or the game's own value)
        bool stored_once{};  // a store of ours happened since the last restore: the next one is a re-assert
        bool inherit{};      // a rebuilt Slate widget: its original is the UObject side's (`inh`)
        u8 inh[4]{};
        u64 full_tick{};     // 0.0.14: the tick of the last full validation; between full ones a hide tick only reads the field
    };
    struct RootT {
        u64 uw{};
        u32 index{}, serial{};
        std::string cls;
        Cell uobj, slate;
        bool dead{};
    };
    struct Ledger { // what was changed in an object that was forgotten (kept until the object is seen again or the entry is old)
        u64 addr{};
        u32 serial{};
        u8 size{};
        u8 orig[4]{}, ours[4]{};
    };
    struct Live {
        u32 index{}, serial{}, flags{}, item_flags{};
        u64 cls{}, outer{};
        std::string cls_name;
        bool gc_mark{}; // 0.0.13: only the Unreachable item flag is set (and not PendingKill): what the garbage collector's mark phase leaves on a live object for a moment
    };
    struct Facts { // read just before a store
        u8 uvis{0xff}, svis{0xff}, sset{0xff}; // 0.0.14: ESlateVisibility on the UObject, EVisibility value and bIsSet on the Slate widget
        u64 getter{};                          // the Slate widget's visibility getter delegate pointer and size (non-zero: bound, refused)
        u32 gsize{};
        u8 plate{};
        u64 addr{};
    };
    struct VisRead { // 0.0.14: both visibility fields of a root, for the report and for the checks
        bool ok_u{}, ok_s{};
        u8 uvis{0xff}, svis{0xff}, sset{0xff};
        u64 getter{}, cache{}, cache_ctl{};
        u32 gsize{};
        bool bound() const { return getter != 0 || gsize != 0; }
    };
    bool ReadVis(u64 uw, u64 sw, VisRead& out); // sw 0: no Slate widget
    struct SlateRef {
        u64 sw{}, ctl{};
        int which{}; // 1 MyGCWidget, 2 MyWidget
        s32 strong{};
    };

    // ---- reads (every one fresh) ----
    bool InMain(u64 p) const;
    bool InRange(u64 p, std::size_t n) const;
    bool Grant(u64 addr, u8 size);
    bool ReadLive(u64 object, Live& out, std::string& why);
    // 0.0.13: ReadLive for a store's validation: a garbage-collector mark seen for less than kGcPersistTicks ticks is not a fault: `defer` is set and nothing is stored.
    bool ReadLiveR(u64 object, Live& out, std::string& why, bool& defer);
    bool ItemInfo(s32 index, u64 object, u32& flags, u32& serial);
    bool ResolveSlate(u64 uw, SlateRef& out, std::string& why);
    int ResolveSlateCode(u64 uw, SlateRef& out, std::string& why);
    bool ReadVisSlate(u64 sw, Facts& f, std::string& why);
    bool ReadWorld(u64 controller, u64& hud, u64& bg);
    bool LayoutOk();
    u64 ParentOf(u64 widget);
    bool rescan_pending() const;

    // ---- the one write path ----
    static u64 CheapPeriod(const Cell& c);
    Res Store(Op op, Cell& cell);                    // the ONLY function that calls the host's write_memory
    bool Revalidate(Cell& cell, std::string& why, bool& defer, Facts& f);
    bool StaticGate(Op op, Kind kind, std::string& why) const;
    void Fail(const std::string& why, const char* what);
    void KillSwitch(const std::string& why);

    // ---- enforcement ----
    void RefreshWorld();
    void Forget(const char* why);
    void HideAll();
    void RestoreAll(const char* why);
    void HideRoot(RootT& r);
    void UpdateState(const Inputs& in);
    void RememberLedger(const Cell& c);
    const Ledger* FindLedger(u64 addr, u32 serial) const;
    void DropLedger(u64 addr);
    void Log(const std::string& line);

    // ---- scan and report ----
    struct Chain { // the up walk from one anchor
        u64 anchor{};
        std::vector<u64> nodes;  // anchor first, the top last
        std::string links;       // links[i]: how nodes[i] reached nodes[i+1]: 'S' slot parent, 'O' outer
        std::string end;         // why the walk ended
        bool done{};
    };
    struct WalkProps {
        bool ok{};
        u64 user_tree{}, tree_root{}, panel_slots{}, slot_content{};
        std::string missing, logged, source;
        bool described{}; // the long walk description was logged for the current reason
        bool detail_logged[4]{}; // 0.0.12: the live-versus-static detail of property k was logged
    };
    bool StaticSane(int k, u64 off, std::string& detail);
    void RestrictToContainer();
    std::string AnchorsNotLive();
    std::array<u64, 3> plan_anchors_{}; // the anchors the current plan was made from: another set means the plan is dropped (and restored)
    std::string dead_logged_;
    bool seed_retry_{}; // the last selection ended in WaitProps: the next start is a retry, its start line is not logged again
    bool no_anchor_logged_{};
    std::string wait_text_;   // 0.0.9: why there is no plan yet, in plain words ("waiting for the hotbar widgets"); shown while the plan is not ready
    void WaitProps(u64 sample);
    bool WantScan() const { return in_.page_known && in_.page_dock; }
    void NoteAnchors(u64 sample);
    void BeginSeed(u64 sample);
    bool WalkPropsOk();
    const ClassFacts& FactsOf(u64 cls);
    int AddNode(u64 addr, u64 parent);
    bool UpStep(s64 deadline);
    bool DownStep(s64 deadline);
    bool LinkStep(s64 deadline);
    void CensusStep(s64 deadline);
    bool ReportStep();
    std::string DescribeWidget(u64 w);     // 0.0.15: one line: class, name, visibility on both sides, opacity, slot
    // 0.0.16: the AROUND report as steps (a few lines per call), also started on demand when the switch is turned on
    struct AroundTask { int kind{}; u64 a{}; int n{}; };
    void AroundBegin(u64 root);
    bool AroundStep(int max_tasks);   // true when done
    u64 FindPlayerHud(bool force = false); // the ancestor UMG_PlayerHUD_C (cached per plan), 0 if none; force: a walk now (a restore decides with it)
    bool IsPlayerHud(u64 widget);     // 0.0.17: class UMG_PlayerHUD_C (the device names the object UMG_PlayerHUD_C_0), or an object named PlayerHUD
    void RefreshTimeline();           // 0.0.17: the reads for the diag line (HUD bIsVisible, PlayerHUD), only when the diag is rebuilt
    bool CheapEligible(const Cell& c) const; // 0.0.17: a hidden field inside its full-validation period (read only)
    bool DockDrawn(std::string& why); // 0.0.16: the rule that decides what the plate byte is restored to
    void ReportPlate();                    // 0.0.15: the HUD plate object's bytes around +0x28
    std::string WouldText();
    void Analyze(u64 sample);
    void BuildPlan();
    std::string ChainText(const Chain& c);
    bool FillClass(u64 cls, ClassFacts& out);

    McdUe::Reflection& ue_;
    const EdenDsmodHostApi& host_;
    std::array<u64, 3> anchors_{};
    u64 link_ticks_{};
    bool would_{};
    Config cfg_;
    Stats stats_;
    HideState state_{HideState::Off};
    std::string reason_{"starting"}, root_text_, diag_, kill_reason_;
    bool killed_{};
    bool gate_open_{};
    bool layout_checked_{}, layout_ok_{true};
    std::string layout_note_, wait_note_, last_fail_, gate_why_;
    u64 grant_addr_{};  // the one field Revalidate has just proven reachable (Store writes nothing else)
    u8 grant_size_{};
    bool replaced_{}; // set by Revalidate when an object's serial changed; consumed by Store
    u64 myhud_off_{}, slot_off_{}, parent_off_{};
    u64 chain_controller_{}, chain_pawn_{};
    std::vector<std::string> log_;
    u64 log_lines_{};

    // world
    struct World {
        u64 controller{}, hud{}, bg{}, pawn{};
        bool valid{};
    } world_;
    u64 ticks_{};
    u64 gc_obj_{}, gc_first_{};  // 0.0.13: the object whose Unreachable mark is being waited out, and the tick it was first seen
    int gc_repeats_{};
    bool destroyed_{};           // 0.0.14: the last ReadLive refused an object that is being destroyed (BeginDestroyed or FinishDestroyed): a level change, not a fault
    bool plan_end_{};            // 0.0.14: a root widget was destroyed: the plan ends normally after this pass
    static constexpr u64 kCheapTicks = 90;  // 0.0.14: full validation of a hidden field every this many ticks; the ticks between read only the field
    std::vector<AroundTask> around_q_;
    std::size_t around_i_{};
    bool around_active_{}, around_demand_{}, prev_toggle_{};
    u64 around_root_{};
    std::vector<u64> around_panels_;
    u64 hud_panel_{};            // 0.0.16: the widget named PlayerHUD above the root (cached per plan)
    int hud_find_tries_{};
    u64 hud_find_tick_{};
    u64 solo_every_{1};            // 0.0.18: ticks between two reads of the two Solo visibility fields (the sample rate), set through SetSoloEvery
    u8 plate_seen_{0xff};        // 0.0.17: the plate byte as the last cheap or full read saw it (no extra read for the diag)
    u64 world_tick_{};           // 0.0.17: the tick of the last world read; while hiding steadily it runs every 4th tick
    bool world_stale_{};         // a plate store was due on a tick without a fresh world read: read it, then try again
    u64 diag_tick_{};
    std::string timeline_, diag_reason_;
    struct DiagSig { int state{-1}; u64 writes{}, restores{}, fails{}, reasserts{}; u8 plate{0xff}; bool valid{}, plan{}; std::size_t roots{}; } diag_sig_;
    bool plate_want_{};          // 0.0.16: what the plate byte is restored to: 1 only when the dock is being drawn
    std::string plate_why_;
    bool gc_hit_{};              // 0.0.13: the walk met an Unreachable mark: it is repeated, a report from it would miss the marked nodes
    std::string replan_note_;    // 0.0.13: "kept N field(s)": the last re-plan carried existing remembered fields over to the same root
    Inputs in_{};

    // scan
    // 0 idle, 1 up walk from the anchors, 2 down walk of the tops' trees, 3 Slate liveness of the dock and UserWidget nodes, 4 the staged report
    int scan_phase_{0};
    u64 next_scan_{};
    bool rescan_{true};
    u64 last_sample_{};
    std::array<u64, 3> seen_anchors_{}, seeded_anchors_{};
    u64 anchor_change_{};
    std::array<Chain, 3> chains_;
    int up_i_{};
    std::vector<u64> tops_;
    std::size_t down_head_{};
    u64 panel_{}, panel_data_{};
    s32 panel_k_{}, panel_num_{};
    s32 link_cursor_{};
    int report_step_{};
    std::string root_hist_, seed_note_;
    WalkProps wp_;
    static constexpr std::size_t kMaxNodes = 4096;
    std::unordered_map<u64, u32> node_idx_;
    std::vector<Obj> objs_;
    // census: the whole object array once per world, a few dozen objects per idle sample, only counts and a few strays
    struct Census {
        bool active{}, done{};
        s32 cursor{}, total{};
        s32 live_lo{-1}, live_hi{-1};
        u64 objects{}, dock_all{}, dock_live{}, strays{};
        struct Stray { u64 addr{}; s32 index{}; std::string cls; };
        std::vector<Stray> stray_list;
    } census_;
    ClassTable classes_;
    Selection sel_;
    bool plan_ready_{};
    u64 report_count_{};

    // plan and remembered state
    Cell plate_;
    std::vector<RootT> roots_;
    std::vector<Ledger> ledger_;
};

} // namespace McdHide
