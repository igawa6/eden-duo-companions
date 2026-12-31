// SPDX-FileCopyrightText: Copyright 2026 Eden DSMod fork
// SPDX-License-Identifier: GPL-3.0-or-later

// Kirby and the Forgotten Land module: ABI glue.
//   kfl_reader.{h,cpp}    finds the live save file (the scene VM's Storage.File.Root)
//   kfl_progress.{h,cpp}  reads stages, missions, town and collection from it
//   kfl_data.{h,cpp}      names and mission texts from the player's romfs
//   kfl_view.{h,cpp}      the values the four pages bind
// Pictures (module:kfl:lyt/<dir>/<archive>/<texture>) and the font (module:kfl:font/<spec>,
// package file kfl_font.txt) are decoded from the player's romfs by the upstream Kirby's Return
// to Dream Land decoders (kirby_assets, kirby_font); nothing of the game is shipped.
// Supported build: 1.1.0, main A6CE40DC3AEDB1BECACD2F1FF4515307C7F2E630. Other builds are refused.
// Actions: "world" (1..6) and "stage" (1..6) pick what the STAGES page shows, "ability" the Copy
// Ability whose details show, "go" the page. Nothing is written to the game.

#include "core/mods/dsmod_module_abi.h"
#include "core/mods/dsmod_module_extensions.h"
#include "core/mods/modules/dsmod_module_sdk.h"
#include "kfl_anim.h"
#include "kfl_data.h"
#include "kfl_live.h"
#include "kfl_place.h"
#include "kfl_progress.h"
#include "kfl_reader.h"
#include "kfl_scene.h"
#include "kfl_view.h"
#include "kirby_assets.h"
#include "kirby_font.h"

#include <atomic>
#include <cctype>
#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <map>
#include <memory>
#include <optional>
#include <string>
#include <string_view>

namespace {
using namespace dsmod_sdk::int_types;

constexpr u64 TitleId = UINT64_C(0x01004D300C5AE000);
constexpr u8 BuildId[20]{0xA6, 0xCE, 0x40, 0xDC, 0x3A, 0xED, 0xB1, 0xBE, 0xCA, 0xCD,
                         0x2F, 0x1F, 0xF4, 0x51, 0x53, 0x07, 0xC7, 0xF2, 0xE6, 0x30};
constexpr std::string_view KeyPrefix{"module:kfl:"};
constexpr int ProgressInterval = 10; // samples between two reads of the save tree
// The game's language: set flag and id (main+0x775cb0 picks its message folder with them). Only the
// languages the companion font draws are listed.
constexpr u64 LanguageSet = 0xA65F70, LanguageId = 0xA48B60;
constexpr std::array<const char*, 11> LanguageNames{"",           "JP_English", "US_English", "US_French",
                                                    "US_Spanish", "EU_English", "EU_German",  "EU_French",
                                                    "EU_Spanish", "EU_Italian", "EU_Dutch"};
constexpr int LanguageWait = 1800; // samples; then the companion stays in English
constexpr int DataRetry = 300;       // samples between two tries to read the romfs names

EdenDsmodBool SupportsBuild(const char* build_id) {
    if (!build_id || std::strlen(build_id) < 16)
        return EDEN_DSMOD_FALSE;
    for (int i = 0; i < 16; ++i) {
        const int c = std::toupper(static_cast<unsigned char>(build_id[i]));
        const int v = c >= '0' && c <= '9' ? c - '0' : c >= 'A' && c <= 'F' ? c - 'A' + 10 : -1;
        if (v < 0 || v != ((BuildId[i / 2] >> (i % 2 ? 0 : 4)) & 0xF))
            return EDEN_DSMOD_FALSE;
    }
    return EDEN_DSMOD_TRUE;
}

KirbyAssets::RomfsReader MakeRomfsReader(const EdenDsmodHostApi& h) {
    return [read_romfs = h.read_romfs, userdata = h.userdata](const std::string& path) -> std::optional<KirbyAssets::Bytes> {
        if (!read_romfs)
            return std::nullopt;
        const auto size = read_romfs(userdata, path.c_str(), 0, nullptr, 0);
        if (size == 0 || size > 64 * 1024 * 1024)
            return std::nullopt;
        KirbyAssets::Bytes out(size);
        if (read_romfs(userdata, path.c_str(), 0, out.data(), size) != size)
            return std::nullopt;
        return out;
    };
}

struct Module {
    explicit Module(const EdenDsmodHostApi& host) : romfs{MakeRomfsReader(host)} {
        if (const char* v = std::getenv("KFL_NOW_STAGE"))
            now_override = std::atoi(v);
        // headless test hooks: KFL_LIVE_DIRECT=1 the second way only, =2 neither (shows the device report)
        if (const char* v = std::getenv("KFL_LIVE_DIRECT"))
            direct_only = true, no_live = std::atoi(v) == 2;
    }
    int now_override{};
    bool direct_only{}, no_live{};

    KflReader::Reader reader;
    KflPlace::Finder place_finder;
    KflPlace::Place place;
    KflView::Recent recent;
    int where{}; // the last known place kind (kept through loading screens), for the automatic tab switch
    // what the cached page values were built from
    bool view_built{}, built_data{};
    KflProgress::Progress built_progress;
    KflView::Selection built_sel;
    std::string built_path;
    // read_romfs and its userdata outlive the instance, so this reader is safe on the asset worker.
    KirbyAssets::RomfsReader romfs;
    KirbyAssets::Decoder assets;
    std::optional<KflData::Data> data;
    int data_wait{};
    std::string language; ///< romfs message folder, empty until the game has set it
    int language_wait{};
    KflProgress::Progress progress;
    bool progress_ok{};
    bool have_progress{}; // kept through loading screens, where no Root is readable for a moment
    int progress_wait{};
    std::atomic<int> sel_world{0}, sel_stage{0}, sel_ability{0};
    KflScene::Finder scene_finder;
    u64 scene_ctrl{};                  ///< the scene's SceneChangeCtrl (0 = not found yet)
    std::string scene_path;            ///< the place the finder searched for (a new one: Rescan)
    int no_manager_ticks{};
    u64 turned_down_mods{};            ///< the Modules of the last control the stage check turned down
    KflLive::ManagerFinder manager_finder; ///< the second way to the live missions
    KflLive::Reader direct_reader;
    bool live_direct{};
    static constexpr int NoManagerTicks = 30;
    KflLive::Reader live_reader;
    KflLive::Missions live{};          ///< the missions of the stage being played
    KflReader::Kept kept;              ///< the live coins and stones, kept through loading screens
    KflView::Held held;                ///< the stage and its missions, kept through loading screens
    bool live_ok{};
    std::map<std::string, long long> numbers;
    std::map<std::string, std::string> texts;
    // motions (kfl_anim): the shown page, the wave clock and the counting numbers
    static constexpr int PageTown = 1, PageNow = 2, PageCollection = 4, PageLast = 7; ///< tools/gen_manifest.py PAGES order
    static constexpr int SlideGroups = 8;
    static constexpr int MotionWrap = 2 * 3 * 5 * 7 * 11 * 150; ///< a multiple of every wave period
    std::atomic<int> ui_page{PageTown};
    int shown_page{}, page_ticks{}, motion_where{}, motion_tick{};
    struct Counted {
        KflAnim::Counter counter;
        std::string hop; ///< the value widget's y offset while counting
    };
    std::map<std::string, Counted> counters = [] {
        std::map<std::string, Counted> m;
        for (const char* k : {"kfl.coins", "kfl.stones", "kfl.town.dees", "kfl.col.figures",
                              "kfl.col.abilities", "kfl.col.evolved", "kfl.col.roads", "kfl.col.blueprints"})
            m[k] = Counted{{}, std::string("kfl.hop.") + (k + 4)};
        return m;
    }();

    void Sample(const EdenDsmodHostApi& host) {
        const auto read = [&host](u64 at, void* out, std::size_t n) {
            return dsmod_sdk::ReadGuest<dsmod_sdk::MissingIsMapped::Reject>(host, at, out, n);
        };
        auto s = reader.Sample(read, host.main_base);
        KflReader::Keep(kept, s); // device 0.14.12: no dip to the save's coins on a loading screen
        host.publish_i64(host.userdata, "kfl.ready", s.ready ? 1 : 0);
        if (s.ready) { // kept through loading screens; published (counting) with the page values below
            numbers["kfl.coins"] = s.star_coins;
            numbers["kfl.stones"] = s.rare_stones;
        }
        if (language.empty()) {
            std::uint8_t set = 0;
            std::uint32_t id = 0;
            const bool known = read(host.main_base + LanguageSet, &set, sizeof set) && set == 1 &&
                               read(host.main_base + LanguageId, &id, sizeof id);
            if (known && id < LanguageNames.size())
                language = LanguageNames[id];
            if (language.empty() && (known || ++language_wait >= LanguageWait))
                language = "US_English";
        }
        if (!data && !language.empty() && --data_wait <= 0) {
            data = KflData::Load(romfs, language);
            if (!data && language != "US_English")
                data = KflData::Load(romfs, language = "US_English");
            KflView::SetSpanish(language.ends_with("Spanish"));
            data_wait = DataRetry;
        }
        host.publish_i64(host.userdata, "kfl.data", data ? 1 : 0);
        const u64 root = s.live ? s.live : s.chosen >= 0 ? s.roots[static_cast<std::size_t>(s.chosen)].at : 0;
        if (--progress_wait <= 0) {
            KflProgress::Progress p;
            progress_ok = root && KflProgress::Read(read, root, p);
            if (progress_ok)
                progress = p, have_progress = true;
            progress_wait = ProgressInterval;
        }
        place = place_finder.Sample(read, s.scene_lo, s.scene_hi, s.live);
        if (place.kind != KflPlace::Kind::None)
            where = static_cast<int>(place.kind);
        if (where > 0) // unpublished until known: the page binds stay unarmed until then
            host.publish_i64(host.userdata, "kfl.where", where);
        // in a stage only a control whose Modules holds a Mission.Manager will do: a stale one from the
        // scene before comes first in the heap on the device (0.14.3-0.14.5) and is passed over
        const KflScene::Check stage_ctrl = [&read, this](u64 obj) {
            u64 mods = 0;
            if (read(obj, &mods, sizeof mods) && KflLive::HasManager(read, mods))
                return true;
            if (mods)
                turned_down_mods = mods; // for the device report
            return false;
        };
        // while the second way reads the stage, the control search rests (each costs a heap slice per sample)
        const bool stage = place.kind == KflPlace::Kind::Stage;
        // a stage without missions (Point of Arrival, the last stage) has no Mission.Manager: no search
        const int stage_index = stage ? KflData::StageIndex(place.level, place.stage) : -1;
        const bool no_missions = stage && data && stage_index > 0 &&
                                 std::all_of(data->stages[stage_index].missions.begin(),
                                             data->stages[stage_index].missions.end(),
                                             [](const std::string& m) { return m.empty(); });
        scene_ctrl = no_missions ? 0
                     : stage && live_direct
                         ? 0
                         : scene_finder.Sample(read, {s.scene_sys_lo, s.scene_sys_hi, s.scene_lo, s.scene_hi},
                                               stage ? stage_ctrl : KflScene::Check{});
        u64 modules = 0; // the scene's Scn.Step.Modules (the control's first field)
        if (!scene_ctrl || !read(scene_ctrl, &modules, sizeof modules))
            modules = 0;
        live_ok = place.kind == KflPlace::Kind::Stage && !no_missions && modules && !direct_only &&
                  live_reader.Read(read, modules, live);
        // second way (device 0.14.6, "Live check: 1 (1/1)"): the Mission.Manager straight from the heap
        live_direct = false;
        // not while a loading screen holds the stage (the heap sweep costs 1 MiB a sample, and the
        // first way comes back after the load)
        if (place.kind == KflPlace::Kind::Stage && !no_missions && !live_ok && !no_live && !held.on) {
            const u64 manager = manager_finder.Sample(read, s.scene_sys_lo, s.scene_sys_hi, s.scene_lo, s.scene_hi);
            live_ok = live_direct = manager && direct_reader.ReadManager(read, manager, live);
        }
        // device 0.14.3 ("Live check: 3.1"): in a stage the finder can hold the scene before's freed
        // control, whose Modules has no Mission.Manager. Search again on every new place, and skip
        // an object that still has none after half a second.
        if (!place.path.empty() && place.path != scene_path) // not while the place search runs (no path)
            scene_finder.Rescan(), manager_finder.Rescan(), scene_path = place.path, no_manager_ticks = 0,
            turned_down_mods = 0;
        if (place.kind == KflPlace::Kind::Stage && scene_ctrl && modules && !live_ok && live_reader.Failure() == 1) {
            if (++no_manager_ticks > NoManagerTicks)
                scene_finder.Skip(scene_ctrl), no_manager_ticks = 0;
        } else {
            no_manager_ticks = 0;
        }
        host.publish_i64(host.userdata, "kfl.live", live_ok ? 1 : 0); // diagnostics: live missions read
        host.publish_i64(host.userdata, "kfl.live.direct", live_direct ? 1 : 0);
        // which step fails in a stage (shown small on NOW, for a device report): 0 fine or not in a stage
        const int step = place.kind != KflPlace::Kind::Stage || no_missions || live_ok || held.on ? 0
                         : !scene_ctrl                                  ? 1
                         : !modules                                     ? 2
                                                                        : 30 + live_reader.Failure();
        host.publish_i64(host.userdata, "kfl.live.step", step);
        // device report (two small lines on NOW while step != 0, also kfl.live.diag for the console):
        // the finders' last whole passes (controls seen / turned down, managers seen / read well), the
        // place, the scene heaps, and the Modules looked at (class, size, the class at +0x210, managers)
        const auto class_name = [&read](u64 obj) {
            u64 desc, text;
            char name[41]{};
            if (!obj || !read(obj - 8, &desc, 8) || !read(desc + 8, &text, 8) || !read(text, name, 40))
                return std::string("-");
            for (char& ch : name)
                if (ch && (ch < 32 || ch > 126))
                    ch = '?';
            return std::string(name);
        };
        const auto hex = [](u64 v) {
            char t[24];
            std::snprintf(t, sizeof t, "%llX", static_cast<unsigned long long>(v));
            return std::string(t);
        };
        const std::string why =
            step == 0 ? std::string()
                      : "Live check: " + (step >= 30 ? "3." + std::to_string(step - 30) : std::to_string(step)) +
                            "  (" + std::to_string(scene_finder.Seen()) + "/" + std::to_string(scene_finder.TurnedDown()) +
                            ")  M " + std::to_string(manager_finder.Seen()) + "/" + std::to_string(manager_finder.Valid()) +
                            "  bad " + std::to_string(scene_finder.BadPages()) + "/" +
                            std::to_string(manager_finder.BadPages()) +
                            "  " + (place.path.empty() ? "-" : place.path) + "  D " + hex(s.scene_lo) + "+" +
                            hex(s.scene_hi - s.scene_lo) + "  S " + hex(s.scene_sys_lo) + "+" +
                            hex(s.scene_sys_hi - s.scene_sys_lo);
        // where an object's class descriptor and name live (device 0.14.10: the manager reads, its name not)
        const auto desc_at = [&read, &hex](u64 obj) {
            u64 desc = 0, text = 0;
            if (!obj || !read(obj - 8, &desc, 8))
                return std::string(" d-");
            return " d" + hex(desc) + (read(desc + 8, &text, 8) ? " t" + hex(text) : std::string(" t-"));
        };
        std::string mods_line;
        // built only while it is shown (a stage without live missions): it costs ~0x200 reads
        if (const u64 mods = step == 0 ? 0 : turned_down_mods ? turned_down_mods : modules) {
            u64 desc = 0, size = 0, at210 = 0;
            read(mods - 8, &desc, 8), read(desc + 0x18, &size, 8), read(mods + 0x210, &at210, 8);
            int managers = 0, outside = 0, unreadable = 0;
            std::string names;
            for (u64 at = 0; at + 8 <= std::min<u64>(size, 0x1000); at += 8) {
                u64 p, probe;
                if (!read(mods + at, &p, 8) || !p || (p & 7))
                    continue;
                if (p < s.scene_lo || p >= s.scene_hi) { // Peanuts Native: is it there, and readable?
                    ++outside;
                    unreadable += !read(p - 8, &probe, 8);
                    continue;
                }
                const std::string n = class_name(p);
                if (n.find("Mission") != std::string::npos)
                    names += " " + hex(at) + "=" + n;
                managers += n.ends_with("Manager");
            }
            u64 probe;
            u64 ctrl = 0;
            if (at210)
                read(at210 + 8, &ctrl, 8);
            mods_line = "Mods " + hex(mods) + " " + class_name(mods) + desc_at(mods) + " " + hex(size) + "  @210 " +
                        hex(at210) + (at210 && read(at210 - 8, &probe, 8) ? " r " : " x ") + class_name(at210) +
                        desc_at(at210) + " c" + hex(ctrl) + desc_at(ctrl) + "  mgrs " +
                        std::to_string(managers) + "  out " + std::to_string(outside) + "/" +
                        std::to_string(unreadable) + names;
        }
        if (host.publish_text)
            host.publish_text(host.userdata, "kfl.live.mods", mods_line.c_str());
        if (host.publish_text)
            host.publish_text(host.userdata, "kfl.live.diag", mods_line.c_str());
        if (host.publish_text)
            host.publish_text(host.userdata, "kfl.live.why", why.c_str());
        host.publish_i64(host.userdata, "kfl.progress", have_progress ? 1 : 0);
        if (have_progress) {
            const KflView::Sink sink{[this](const std::string& k, long long v) { numbers[k] = v; },
                                     [this](const std::string& k, const std::string& v) { texts[k] = v; }};
            KflProgress::Progress shown = progress;
            shown.place = static_cast<int>(place.kind); // the same order: none, town, world map, other, stage
            shown.live_level = place.level, shown.live_stage = place.stage;
            shown.live_ok = live_ok, shown.live_phase = live.phase, shown.live_rescued = live.rescued;
            shown.live_count = live.count;
            if (now_override > 0) { // headless test hook (KFL_NOW_STAGE=<world><stage>, e.g. 21)
                shown.last_category = 1;
                shown.last_level = static_cast<u32>(now_override / 10 + 1);
                shown.last_index = static_cast<u32>(now_override % 10 - 1);
            }
            KflView::Hold(held, shown); // device 0.14.11: a loading screen in a stage dropped NOW
            KflView::Track(recent, shown);
            const KflView::Selection sel{sel_world.load(), sel_stage.load(), sel_ability.load()};
            // the page values only change with the progress, the place, a pick or the names: build them
            // again only then (they are republished every sample from the caches below)
            if (!view_built || !(shown == built_progress) || !(sel == built_sel) || data.has_value() != built_data ||
                place.path != built_path) {
                KflView::Publish(shown, data ? &*data : nullptr, sel, sink);
                view_built = true, built_progress = shown, built_sel = sel, built_data = data.has_value();
                built_path = place.path;
            }
        }
        for (const auto& [k, v] : numbers) {
            if (const auto c = counters.find(k); c != counters.end()) { // counts to a new value with a hop
                host.publish_i64(host.userdata, k.c_str(), c->second.counter.Step(v));
                PublishF(host, c->second.hop, -c->second.counter.Hop());
            } else {
                host.publish_i64(host.userdata, k.c_str(), v);
            }
        }
        if (host.publish_text)
            for (const auto& [k, v] : texts)
                host.publish_text(host.userdata, k.c_str(), v.c_str());
        Motion(host);
    }

    static void PublishF(const EdenDsmodHostApi& host, const std::string& key, double v) {
        if (host.publish_f64)
            host.publish_f64(host.userdata, key.c_str(), v);
        else
            host.publish_i64(host.userdata, key.c_str(), static_cast<long long>(v));
    }

    /// Page switching (the pages follow kfl.ui.page through page_binds, so the module knows which
    /// page is shown and since when) and the motions: kfl.anim.in<k> slide the page's cards in one
    /// after another, sway / breathe / tw are the icon and star waves (4 phases each).
    void Motion(const EdenDsmodHostApi& host) {
        // into a stage: NOW; into the town: TOWN; onto the world map: COLLECTION (as the game moves on)
        if (where != motion_where) {
            if (where == static_cast<int>(KflPlace::Kind::Stage))
                ui_page = PageNow;
            else if (where == static_cast<int>(KflPlace::Kind::Town))
                ui_page = PageTown;
            else if (where == static_cast<int>(KflPlace::Kind::Wmap))
                ui_page = PageCollection;
            motion_where = where;
        }
        const int page = ui_page.load();
        if (page != shown_page)
            shown_page = page, page_ticks = 0;
        else if (page_ticks < 100000)
            ++page_ticks;
        host.publish_i64(host.userdata, "kfl.ui.page", page);
        char key[32];
        for (int k = 0; k < SlideGroups; ++k) {
            std::snprintf(key, sizeof key, "kfl.anim.in%d", k);
            host.publish_i64(host.userdata, key, KflAnim::SlideIn(page_ticks, k) ? 1 : 0);
        }
        motion_tick = (motion_tick + 1) % MotionWrap;
        for (int p = 0; p < 4; ++p) {
            std::snprintf(key, sizeof key, "kfl.anim.sway%d", p);
            PublishF(host, key, KflAnim::Sway(motion_tick, p));
            std::snprintf(key, sizeof key, "kfl.anim.breathe%d", p);
            host.publish_i64(host.userdata, key, KflAnim::Breathe(motion_tick, p));
            std::snprintf(key, sizeof key, "kfl.anim.tw%d", p);
            host.publish_i64(host.userdata, key, KflAnim::Twinkle(motion_tick, p));
        }
    }

    bool OnAction(std::string_view action, s64 argument) {
        if (action == "world" && argument >= 1 && argument <= KflView::Worlds) {
            sel_world = static_cast<int>(argument);
            sel_stage = 0;
            return true;
        }
        if (action == "ability" && argument >= 1 && argument < KflProgress::SubKindCount) {
            sel_ability = static_cast<int>(argument);
            return true;
        }
        if (action == "stage" && argument >= 1 && argument <= KflView::MaxRows) {
            sel_stage = static_cast<int>(argument);
            return true;
        }
        if (action == "go" && argument >= 1 && argument <= PageLast) { // a tab, a swipe, a detail page
            ui_page = static_cast<int>(argument);
            return true;
        }
        return false;
    }

    EdenDsmodBool LoadImage(const char* key, void* receiver, EdenDsmodImageSink sink) {
        const std::string_view k{key ? key : ""};
        if (!sink || !k.starts_with(KeyPrefix))
            return EDEN_DSMOD_FALSE;
        const auto logical = k.substr(KeyPrefix.size());
        if (logical.starts_with("font/")) {
            const auto font = KirbyFont::BuildFontAtlas(romfs, logical.substr(5), true);
            if (!font)
                return EDEN_DSMOD_FALSE;
            sink(receiver, font->atlas.width, font->atlas.height, font->atlas.rgba.data(), font->atlas.rgba.size());
            return EDEN_DSMOD_TRUE;
        }
        if (const auto fill = KflView::StarKey(logical)) { // the shop's stars, coloured
            const auto star = assets.Load(romfs, std::string(KflView::StarSource));
            if (!star)
                return EDEN_DSMOD_FALSE;
            const auto img = KflView::Recolour(*star, *fill);
            sink(receiver, img.width, img.height, img.rgba.data(), img.rgba.size());
            return EDEN_DSMOD_TRUE;
        }
        if (const auto figure = KflView::FigureImage(logical); !figure.empty()) { // "f<kind>", "q"
            const auto img = assets.Load(romfs, figure);
            if (!img)
                return EDEN_DSMOD_FALSE;
            sink(receiver, img->width, img->height, img->rgba.data(), img->rgba.size());
            return EDEN_DSMOD_TRUE;
        }
        if (logical.starts_with("gen/")) {
            const auto img = KflView::Generate(logical.substr(4));
            if (!img)
                return EDEN_DSMOD_FALSE;
            sink(receiver, img->width, img->height, img->rgba.data(), img->rgba.size());
            return EDEN_DSMOD_TRUE;
        }
        const auto img = assets.Load(romfs, logical);
        if (!img)
            return EDEN_DSMOD_FALSE;
        sink(receiver, img->width, img->height, img->rgba.data(), img->rgba.size());
        return EDEN_DSMOD_TRUE;
    }

    // decode_font: the package's font file holds "<font>[:<cap px>]".
    EdenDsmodBool DecodeFont(const u8* bytes, std::size_t size, void* receiver, EdenDsmodFontSink sink) {
        if (!bytes || !sink)
            return EDEN_DSMOD_FALSE;
        const auto spec = KirbyFont::ParseFontSpec({bytes, size});
        const auto font = spec ? KirbyFont::BuildFontAtlas(romfs, *spec, true) : nullptr;
        if (!font)
            return EDEN_DSMOD_FALSE;
        sink(receiver, font->line_height, font->first_codepoint, font->glyphs.data(),
             static_cast<std::uint32_t>(font->glyphs.size()));
        return EDEN_DSMOD_TRUE;
    }
};

void* Create(const EdenDsmodHostApi* host, const char*) {
    try {
        if (!dsmod_sdk::HostAbiMatches(host) || host->title_id != TitleId || !host->is_mapped ||
            !host->read_memory || !host->publish_i64 || !host->read_romfs ||
            std::memcmp(host->build_id, BuildId, sizeof BuildId) != 0)
            return nullptr;
        return new Module{*host};
    } catch (...) {
        return nullptr;
    }
}

void Destroy(void* p) {
    delete static_cast<Module*>(p);
}

void SampleCallback(void* p, const EdenDsmodHostApi* host) {
    static std::atomic_flag reported = ATOMIC_FLAG_INIT;
    try {
        if (p && host)
            static_cast<Module*>(p)->Sample(*host);
    } catch (...) {
        if (!reported.test_and_set() && host && host->log)
            host->log(host->userdata, EDEN_DSMOD_LOG_ERROR, "Kirby FL DSMod sample callback failed");
    }
}

void TickCallback(void*, const EdenDsmodHostApi*) {}

void Configure(void*, const EdenDsmodHostExtensions*) {}

EdenDsmodBool OnAction(void* p, const char* action, int64_t argument) {
    try {
        return p && action && static_cast<Module*>(p)->OnAction(action, argument) ? EDEN_DSMOD_TRUE : EDEN_DSMOD_FALSE;
    } catch (...) {
        return EDEN_DSMOD_FALSE;
    }
}

EdenDsmodBool LoadImageCallback(void* p, const EdenDsmodHostApi*, const char* key, void* receiver,
                                EdenDsmodImageSink sink) {
    try {
        if (p)
            return static_cast<Module*>(p)->LoadImage(key, receiver, sink);
    } catch (...) {
    }
    return EDEN_DSMOD_FALSE;
}

EdenDsmodBool DecodeFontCallback(void* p, const std::uint8_t* bytes, std::size_t size, void* receiver,
                                 EdenDsmodFontSink sink) {
    try {
        if (p)
            return static_cast<Module*>(p)->DecodeFont(bytes, size, receiver, sink);
    } catch (...) {
    }
    return EDEN_DSMOD_FALSE;
}

const EdenDsmodModuleApi ModuleApi{EDEN_DSMOD_MODULE_ABI_VERSION,
                                   sizeof(EdenDsmodModuleApi),
                                   0,
                                   EDEN_DSMOD_MODULE_ABI_HASH,
                                   TitleId,
                                   "Kirby and the Forgotten Land DSMod",
                                   EDEN_DSMOD_CAP_EXTENSIONS | EDEN_DSMOD_CAP_ROMFS_READ,
                                   &SupportsBuild,
                                   &Create,
                                   &Destroy,
                                   &SampleCallback,
                                   &TickCallback};
const EdenDsmodModuleExtensions ModuleExtensions{
    EDEN_DSMOD_EXT_VERSION, sizeof(EdenDsmodModuleExtensions), EDEN_DSMOD_EXT_HASH,
    &Configure,             &OnAction,                         &LoadImageCallback};
const EdenDsmodFontExtensions FontExtensions{EDEN_DSMOD_FONT_EXT_VERSION, sizeof(EdenDsmodFontExtensions),
                                             EDEN_DSMOD_FONT_EXT_HASH, &DecodeFontCallback};
} // namespace

DSMOD_SDK_EXPORT_MODULE(ModuleApi)
DSMOD_SDK_EXPORT_EXTENSIONS(ModuleExtensions)
DSMOD_SDK_EXPORT_FONT_EXTENSIONS(FontExtensions)
