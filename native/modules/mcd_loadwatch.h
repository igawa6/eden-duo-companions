// SPDX-License-Identifier: GPL-3.0-or-later
//
// Minecraft Dungeons companion, loading screen: when to show it. Header only, no dependencies, so the module and the PC replay test
// (tools/loadwatch_test.cpp) run the same code. The module feeds one Observation per sample and publishes the Output.
//
// Rules:
//   start  a level load begins when the controller goes away, or the pawn goes from alive to 0, or the pawn's identity changes (an address
//          alone is never enough: an object can come back at an older address);
//   boot   the module itself starts in Boot (no engine names yet, or no controller yet) and stays until the controller is reached;
//   end    a level load ends when the pawn is alive and the hero position is a real one for kRealMs in a row (a placeholder is x and y both
//          exactly 0 or both exactly 1000 cm, or no read) AND, when the module supplies the readiness inputs (ready_known), the hero's data is
//          settled, or the pawn stays 0 with the controller present for kFrontEndMs (title menu);
//   ready  a real position does not mean the level is loaded (the hero stood at a real place 7.5 s before the game's own
//          "Traveling to" screen went away). What did follow the game's screen in all four loads on the device is the hero's inventory arriving: the
//          potion slot's item (and, a moment later or in the same sample, the arrow count 53). So the end waits for the hotbar widgets found by
//          health read, the three artifact slots known and the potion slot's item present, all of it for kReadySettleMs. Two limits keep
//          a missing piece from holding the screen: the hero moved more than kMovedCm from where it first read real (the player is playing), and
//          kPostRealMaxMs after the first real position. The cap below still ends everything;
//   the game's own state decides when it can be read (Observation::ls_state, DungeonsGameInstance.LSInitializer -> LoadingScreenInitializer.LoadingState; 
//          1 for the whole load, 2 for about 1 s, then 0): it rising to 1 starts a load (the old signals, a lost pawn or controller, are a second start); the screen shows at once
//          when a pawn or controller was lost, else after kLsOnlyShowMs of state 1; while the state reads 1 only the cap ends the load (no position, walk or blip rule); once it
//          left 1 the load ends when the inventory is in and settled, or with a controller and no pawn (title), or kLsIdleMs after state 0 with no inventory, or kLsLeftMaxMs after it
//          left 1. A load whose state never read 1 (a respawn) never shows. Unreadable (-1): the earlier rules below, with the blip rule only for a load that kept its world.
//   show   the overlay shows kShowDelayMs after the start (never for a very short load), stays at least kMinOnMs once shown, and is
//          dropped after kCapMs whatever happens, then stays off until the next start event;
//   gap    a gap between two samples longer than kGapMs (second screen hidden) cancels everything and goes back to Idle.
#pragma once

#include <cstdint>

namespace McdLoad {

// a test can replace the module's clock (milliseconds, monotonic); null in the module.
inline std::int64_t (*test_clock_ms)() = nullptr;

constexpr std::int64_t kShowDelayMs = 500;   // load shorter than this never shows the screen
constexpr std::int64_t kMinOnMs = 1300;      // once shown, at least this long (the host fades 300 ms in and about 300 ms out)
constexpr std::int64_t kRealMs = 500;        // the hero's position must be real this long (5 reads at 10 Hz)
constexpr std::int64_t kFrontEndMs = 3000;   // pawn 0 with a controller for this long means title menu or character selection
constexpr std::int64_t kReadySettleMs = 300; // the readiness inputs all true this long
constexpr std::int64_t kReadyStaleMs = 300;  // after a loss event the readiness inputs are not believed for this long (they may still be the old level's)
constexpr std::int64_t kSlotsOnlyMs = 10000;  // a hero whose potion slot never fills: the other inputs true this long end the wait too (no potion item in the hotbar)
constexpr std::int64_t kPostRealMaxMs = 15000; // the longest the screen stays after the hero's position first reads real
constexpr std::int64_t kLsLagMs = 500;      // a load that began from a lost pawn while the game's loading state reads 0: the state may still rise; the end waits this long
constexpr std::int64_t kLsOnlyShowMs = 400; // the loading state rose with no pawn or controller loss: the screen shows after this long (a one-tick blip never does)
constexpr std::int64_t kLsTitleMs = 800;    // the game's screen is over (state not 1), a controller and no pawn this long: the title menu
constexpr std::int64_t kLsIdleMs = 2000;    // state 0 this long with no inventory: the load is over (a hero with nothing to wait for)
constexpr std::int64_t kLsLeftMaxMs = 15000; // the longest the screen stays after the state left 1 (state stuck at 2, or an inventory that never settles)
constexpr std::int64_t kLsStaleMs = 3000;   // an unreadable state is taken as the last one read for this long (the object may be swapped), then the earlier rules take over
constexpr std::int64_t kBlipMs = 700;        // a hero that reads real this soon after the start is a blip (a respawn that swaps the pawn), not a level load: it ends 0.5 s later as before. Real loads in runs 42-45 read real 1.3 s or later after the start (their pawn comes back on a placeholder)
constexpr std::int32_t kMovedCm = 200;       // the hero moved this far from its first real position: the player has control, the screen goes
constexpr std::int64_t kCapMs = 45000;       // the screen never stays longer than this
constexpr std::int64_t kGapMs = 2000;
constexpr std::int64_t kHeroPollMs = 100;    // the module's own hero poll while a load is in progress

struct Observation {
    std::int64_t now_ms = 0;        // monotonic
    bool running = false;           // Phase::Run reached (the name table is indexed)
    bool controller = false;        // the player controller was reached by the chain
    bool pawn_alive = false;        // the pawn pointer is non-null and valid
    bool pawn_changed = false;      // the pawn's identity (slot, serial, class, name) differs from the one seen before
    bool hero_valid = false;        // a hero position was read this sample
    std::int32_t hero_x_cm = 0, hero_y_cm = 0;
    // the readiness inputs. ready_known false: the end follows the real position alone, in earlier versions.
    bool ready_known = false;
    bool health_ok = false;         // health and max health are read
    bool slots_known = false;       // the three artifact slots are known (a slot may be empty)
    bool potion_item = false;       // the potion slot's item is known: the inventory has arrived
    // the game's own loading state (DungeonsGameInstance.LSInitializer -> LoadingScreenInitializer.LoadingState): -1 not readable, 0 Idle, 1 Loading, 2 TearingDown.
    // it was 1 for the whole load (6.4 to 9.7 s after our start), 2 for about 1 s, then 0; the same object every time.
    int ls_state = -1;
    // the world object changed since the load began (the map view saw a new world): a real level load, never a respawn in the same world
    bool world_changed = false;
};

enum class Kind : int { None = 0, Boot = 1, Level = 2 };
// What started the load and what ended it, for the log lines (module: "loading: start ...", "shown", "end").
enum class Cause : int { None = 0, Boot, ControllerLost, PawnGone, NewPawn, LoadingState };
enum class EndReason : int { None = 0, Boot = 1, Level = 2, Cap = 3, Title = 4, Gap = 5, Moved = 6, Limit = 7, LsInventory = 8, LsIdle = 9 };
inline const char* CauseName(Cause c) {
    switch (c) {
    case Cause::Boot: return "boot";
    case Cause::ControllerLost: return "controller lost";
    case Cause::PawnGone: return "pawn gone";
    case Cause::NewPawn: return "new pawn";
    case Cause::LoadingState: return "loading state";
    default: return "none";
    }
}
inline const char* EndName(EndReason r) {
    switch (r) {
    case EndReason::Boot: return "boot: controller reached";
    case EndReason::Level: return "level: real hero";   // with the readiness inputs: real hero and the inventory arrived
    case EndReason::Moved: return "level: hero moved";
    case EndReason::LsInventory: return "level: loading state ended, inventory in";
    case EndReason::LsIdle: return "level: loading state idle, no inventory";
    case EndReason::Limit: return "level: limit after the first real hero";
    case EndReason::Cap: return "cap";
    case EndReason::Title: return "title";
    case EndReason::Gap: return "gap";
    default: return "none";
    }
}

struct Output {
    bool show = false;              // publish mcd.load.show
    Kind kind = Kind::None;
    std::int64_t on_ms = 0;         // time since the overlay was shown, for the frame, the dots and the line
};

class Watch {
public:
    Output Step(const Observation& o) {
        if (started_ && o.now_ms - last_ms_ > kGapMs) {
            Reset();
        }
        last_ms_ = o.now_ms;
        // the game's loading state; an unreadable one counts as the last one read for kLsStaleMs (the object may be swapped), then it is -1
        if (o.ls_state >= 0) {
            ls_last_ = o.ls_state;
            ls_last_ms_ = o.now_ms;
        }
        const int ls = o.ls_state >= 0 ? o.ls_state : (ls_last_ms_ >= 0 && o.now_ms - ls_last_ms_ < kLsStaleMs ? ls_last_ : -1);
        if (!started_) {
            started_ = true;
            if (!(o.running && o.controller)) {
                Begin(Kind::Boot, o.now_ms, Cause::Boot);   // the module's first sample: the engine is still starting (not when it started in a running game)
            }
            prev_controller_ = o.controller;
            prev_alive_ = o.pawn_alive;
            prev_ls_ = ls;
        }
        const bool ls_rise = ls == 1 && prev_ls_ >= 0 && prev_ls_ != 1;
        const bool real = o.pawn_alive && o.hero_valid && !Placeholder(o.hero_x_cm, o.hero_y_cm);
        if (o.pawn_alive && !prev_alive_) {
            alive_since_ = o.now_ms;
        }
        if (!o.pawn_alive) {
            dead_ms_ = dead_ms_ < 0 ? o.now_ms : dead_ms_;
        } else {
            dead_ms_ = -1;
        }
        if (o.controller && !o.pawn_alive && controller_since_ < 0) {
            controller_since_ = o.now_ms;
        }
        if (!o.controller || o.pawn_alive) {
            controller_since_ = -1;
        }
        const bool prev_controller_before = prev_controller_, prev_alive_before = prev_alive_;
        const bool lost = (prev_controller_ && !o.controller) || (prev_alive_ && !o.pawn_alive) || o.pawn_changed;
        prev_controller_ = o.controller;
        prev_alive_ = o.pawn_alive;

        if (kind_ == Kind::None) {
            if ((lost || ls_rise) && o.running) {
                // the loading state rising is the start when it comes first; a lost pawn or controller starts it as before
                Begin(Kind::Level, o.now_ms, !lost ? Cause::LoadingState : (prev_controller_before && !o.controller) ? Cause::ControllerLost : (prev_alive_before && !o.pawn_alive) ? Cause::PawnGone : Cause::NewPawn);
                loss_seen_ = lost;
                real_since_ = -1;
                ResetReady(o.now_ms);
            }
        } else if (kind_ == Kind::Level && lost) {
            real_since_ = -1;   // another loss inside the load: stay in it, wait for a real hero again
            loss_seen_ = true;
            ResetReady(o.now_ms);
        }
        if (kind_ == Kind::Level) {
            world_changed_ = world_changed_ || o.world_changed;
            ls_mode_ = ls >= 0;
            if (ls == 1) {
                ls_seen1_ = true;
                if (ls_one_ms_ < 0)
                    ls_one_ms_ = o.now_ms;   // since when it reads 1 without a break
                ls_left_ms_ = -1;
            } else if (ls >= 0) {
                ls_one_ms_ = -1;
                if (ls_seen1_ && ls_left_ms_ < 0)
                    ls_left_ms_ = o.now_ms;
            }
            if (ls == 0) {
                if (ls_idle_since_ < 0)
                    ls_idle_since_ = o.now_ms;
            } else {
                ls_idle_since_ = -1;
            }
        }
        if (ls >= 0)
            prev_ls_ = ls;
        if (kind_ == Kind::Boot) {
            if (o.running && o.controller) {
                End(o.now_ms, EndReason::Boot);
            }
        } else if (kind_ == Kind::Level && ls_mode_) {
            // the game's own state decides. While it reads 1 only the cap ends the load (no position, walk or blip rule). After it left 1 the load ends when the inventory is in
            // and settled, when there is a controller and no pawn (the title menu), when the state has been 0 for kLsIdleMs without an inventory, or kLsLeftMaxMs after it left 1.
            if (real && first_real_ms_ < 0)
                first_real_ms_ = o.now_ms;
            StepReady(o, false);
            if (ls != 1) {
                const std::int64_t gate = ls_seen1_ ? ls_left_ms_ : start_ms_ + kLsLagMs;
                if (gate >= 0 && o.now_ms >= gate && !ending_) {
                    if (o.controller && !o.pawn_alive && controller_since_ >= 0 && o.now_ms - (controller_since_ > gate ? controller_since_ : gate) >= kLsTitleMs) {
                        End(o.now_ms, EndReason::Title);
                    } else if (o.pawn_alive && ready_since_ >= 0 && o.now_ms - ready_since_ >= kReadySettleMs) {
                        End(o.now_ms, EndReason::LsInventory);
                    } else if (ls == 0 && ls_idle_since_ >= 0 && o.now_ms - (ls_idle_since_ > gate ? ls_idle_since_ : gate) >= kLsIdleMs) {
                        End(o.now_ms, EndReason::LsIdle);
                    } else if (o.now_ms - gate >= kLsLeftMaxMs) {
                        End(o.now_ms, EndReason::Limit);
                    }
                }
            }
        } else if (kind_ == Kind::Level) {
            if (real) {
                if (real_since_ < 0) {
                    real_since_ = o.now_ms;
                }
                if (first_real_ms_ < 0) {
                    first_real_ms_ = o.now_ms;
                    base_x_ = o.hero_x_cm;
                    base_y_ = o.hero_y_cm;
                }
                StepReady(o, true);
                if (o.now_ms - real_since_ >= kRealMs) {
                    if (!o.ready_known) {
                        End(o.now_ms, EndReason::Level);
                    } else if (ready_since_ >= 0 && o.now_ms - ready_since_ >= kReadySettleMs) {
                        End(o.now_ms, EndReason::Level);
                    } else if (slots_since_ >= 0 && o.now_ms - slots_since_ >= kSlotsOnlyMs) {
                        End(o.now_ms, EndReason::Level);
                    } else if (moved_since_ >= 0 && o.now_ms - moved_since_ >= kRealMs) {
                        End(o.now_ms, EndReason::Moved);
                    } else if (o.now_ms - first_real_ms_ >= kPostRealMaxMs) {
                        End(o.now_ms, EndReason::Limit);
                    }
                }
            } else {
                real_since_ = -1;
                ready_since_ = slots_since_ = moved_since_ = -1;
                if (o.controller && !o.pawn_alive && controller_since_ >= 0 && o.now_ms - controller_since_ >= kFrontEndMs) {
                    End(o.now_ms, EndReason::Title);   // the front end: a controller and no pawn for good
                }
            }
        }
        if (kind_ != Kind::None && o.now_ms - start_ms_ >= kCapMs) {
            End(o.now_ms, EndReason::Cap);
            capped_ = true;
        }
        return Out(o.now_ms);
    }

    Kind kind() const { return kind_; }
    Cause cause() const { return cause_; }
    EndReason end_reason() const { return end_reason_; }   // valid when kind() has just gone back to None (and until the next Begin)
    bool ending() const { return ending_; }
    bool capped() const { return capped_; }

    static bool Placeholder(std::int32_t x, std::int32_t y) { return (x == 0 && y == 0) || (x == 1000 && y == 1000) || (x == 4000 && y == 4000); }   // (4000, 4000) too

private:
    void Reset() { *this = Watch(); }
    void ResetReady(std::int64_t now) {
        first_real_ms_ = ready_since_ = slots_since_ = moved_since_ = -1;
        stale_until_ = now + kReadyStaleMs;
    }
    // the readiness inputs of one sample with a real hero
    void StepReady(const Observation& o, bool hero_rules) {
        const bool trusted = o.now_ms >= stale_until_;
        const bool base = o.ready_known && trusted && o.health_ok && o.slots_known;
        // the blip (a respawn that swaps the pawn) only counts while the world is the same one: the loads on the device brought a new pawn 0.5 and 0.6 s after the start with the new level's
        // world, which the earlier rule took for a respawn and ended 7 s before the game's screen did
        const bool blip = hero_rules && !world_changed_ && real_since_ >= 0 && real_since_ - start_ms_ < kBlipMs;
        const bool all = (base && o.potion_item) || (blip && o.ready_known);
        ready_since_ = all ? (ready_since_ < 0 ? o.now_ms : ready_since_) : -1;
        slots_since_ = base || blip ? (slots_since_ < 0 ? o.now_ms : slots_since_) : -1;
        if (!hero_rules) {
            ready_now_ = !o.ready_known || all;
            return;
        }
        std::int32_t dx = o.hero_x_cm - base_x_, dy = o.hero_y_cm - base_y_;
        dx = dx < 0 ? -dx : dx;
        dy = dy < 0 ? -dy : dy;
        const std::int32_t d = dx > dy ? dx : dy;
        if (d >= 1000) { // a jump (the level placed the hero): the baseline is the new place, not a walk
            base_x_ = o.hero_x_cm;
            base_y_ = o.hero_y_cm;
            moved_since_ = -1;
        } else if (d >= kMovedCm) {
            if (moved_since_ < 0)
                moved_since_ = o.now_ms;
        } else {
            moved_since_ = -1;
        }
        ready_now_ = !o.ready_known || all;
    }
    void Begin(Kind k, std::int64_t now, Cause why) {
        kind_ = k;
        cause_ = why;
        end_reason_ = EndReason::None;
        start_ms_ = now;
        shown_ms_ = -1;
        ending_ = false;
        capped_ = false;
        ready_now_ = false;
        ls_seen1_ = false;
        ls_one_ms_ = ls_left_ms_ = ls_idle_since_ = -1;
        ls_mode_ = false;
        loss_seen_ = false;
        world_changed_ = false;
    }
    void End(std::int64_t now, EndReason why) {
        if (!ending_)
            end_reason_ = why;
        // the load is over: the overlay goes away as soon as its minimum time on screen is up (or at once when it never showed)
        ending_ = true;
        end_ms_ = now;
    }
    Output Out(std::int64_t now) {
        Output r;
        if (kind_ == Kind::None) {
            return r;
        }
        if (shown_ms_ < 0) {
            bool can;
            if (kind_ == Kind::Boot) {
                can = now >= start_ms_;
            } else if (ls_mode_) {
                // with the game's state readable the screen shows as soon as the state has read 1 and a pawn or controller was lost (a load with no loss: after kLsOnlyShowMs of it).
                // A load that never saw the state at 1 (a respawn, a return to a checkpoint) never shows.
                can = ls_seen1_ && !ending_ && (loss_seen_ || (ls_one_ms_ >= 0 && now - ls_one_ms_ >= kLsOnlyShowMs));
            } else {
                const std::int64_t show_at = start_ms_ + kShowDelayMs;
                can = now >= show_at && !(ending_ && end_ms_ < show_at) && !(kind_ == Kind::Level && real_since_ >= 0 && ready_now_);   // a hero that already reads real and whose data is in: about to end, do not flash
            }
            if (can)
                shown_ms_ = now;
        }
        if (ending_) {
            if (shown_ms_ < 0 || now - shown_ms_ >= kMinOnMs) {
                kind_ = Kind::None;
                shown_ms_ = -1;
                return r;
            }
        }
        if (shown_ms_ >= 0) {
            r.show = true;
            r.kind = kind_;
            r.on_ms = now - shown_ms_;
        }
        return r;
    }

    bool started_ = false, ending_ = false, capped_ = false, prev_controller_ = false, prev_alive_ = false;
    Kind kind_ = Kind::None;
    Cause cause_ = Cause::None;
    EndReason end_reason_ = EndReason::None;
    std::int64_t last_ms_ = 0, start_ms_ = 0, shown_ms_ = -1, end_ms_ = 0, real_since_ = -1, dead_ms_ = -1, alive_since_ = -1, controller_since_ = -1;
    std::int64_t first_real_ms_ = -1, ready_since_ = -1, slots_since_ = -1, moved_since_ = -1, stale_until_ = 0;
    std::int32_t base_x_ = 0, base_y_ = 0;
    bool ready_now_ = false;
    // 
    int ls_last_ = -1, prev_ls_ = -1;
    std::int64_t ls_last_ms_ = -1, ls_one_ms_ = -1, ls_left_ms_ = -1, ls_idle_since_ = -1;
    bool ls_seen1_ = false, ls_mode_ = false, loss_seen_ = false, world_changed_ = false;
};

} // namespace McdLoad
