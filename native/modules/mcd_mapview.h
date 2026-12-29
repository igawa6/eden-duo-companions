// the map tab (second screen). READS the game, writes nothing (it makes no memory write anywhere). Build 13f573e3 only.
// Rates and costs are in mcd_rates.h.
//
//   View      the data side: the level's terrain (coarse type + height rows, read once per level in slices), the fog (coarse reveal rows near the hero
//             every second and the whole layer every 15 s), the hero, the objectives and rewards, the other players, the chest and secret counters.
//   Render    the picture side: pure functions from a Window (the cells around the hero) and a Scene (markers) to an RGBA image. No game access.
// The sampling thread (Step) fills the data; the asset worker (RenderKey, from the host's load_image) renders. They meet in one mutex that is held for a copy only.
#pragma once
#include <string_view>
#include <atomic>
#include <cstdint>
#include <functional>
#include <memory>
#include <mutex>
#include <string>
#include <unordered_map>
#include <vector>

#include "core/mods/dsmod_module_abi.h"
#include "mcd_ue.h"

namespace McdMapView {
using McdUe::s32;
using McdUe::u32;
using McdUe::u64;
using McdUe::u8;

// ---- the picture ----
inline constexpr int kPx = 4;                        // screen pixels per coarse cell (2 m) at the normal zoom: full data resolution, nearest neighbour
// the zoom levels, the one place that defines them. The page's flag `mcd.map_zoom` (0 to 3, persisted) picks one; 2 is the default. Screen pixels per coarse cell (a cell is 2 m):
// 0 whole level 1 px = 2 m, 1 far 1 px = 1 m, 2 normal 1 px = 50 cm, 3 close 1 px = 25 cm. Powers of two: a cell index is a shift of the pixel.
inline constexpr int kZoomLevels = 4, kZoomDefault = 2;
inline constexpr char kZoomFlagKey[] = "@flag:mcd.map_zoom"; // the page's persisted level (manifest flags / persist_flags), read like the hide switch's
inline constexpr int kZoomPx[kZoomLevels] = {1, 2, 4, 8};
inline constexpr const char* kZoomName[kZoomLevels] = {"whole level", "far", "normal", "close"};
inline constexpr int ClampZoom(long long z) { return z < 0 ? 0 : z >= kZoomLevels ? kZoomLevels - 1 : static_cast<int>(z); }
inline constexpr float ZoomCmPerPx(int level) { return 200.0f / static_cast<float>(kZoomPx[ClampZoom(level)]); }
inline constexpr int kImgW = 1144, kImgH = 764;      // the image
// the picture is turned like the game's map (the game turns its map to match its camera: grid (+1,+1) points up the screen, grid (+1,0) up and left). One pure
// rotation, no mirror, in screen coordinates (x right, y down): x' = (-x + y) * A, y' = (-x - y) * A. This is the only place the turn is defined; the cells, the markers,
// the edge arrows and the hero's facing all go through these two functions.
inline constexpr double kGridTurnA = 0.70710678118654752;
inline void GridToScreen(double gx, double gy, double& sx, double& sy) {
    sx = (-gx + gy) * kGridTurnA;
    sy = (-gx - gy) * kGridTurnA;
}
inline void ScreenToGrid(double sx, double sy, double& gx, double& gy) { // the inverse (a rotation: its transpose)
    gx = (-sx - sy) * kGridTurnA;
    gy = (sx - sy) * kGridTurnA;
}
inline void GridToScreen(float& x, float& y) {
    double sx, sy;
    GridToScreen(static_cast<double>(x), static_cast<double>(y), sx, sy);
    x = static_cast<float>(sx);
    y = static_cast<float>(sy);
}
// cells in a Window: the turned picture's corners reach (kImgW + kImgH) / 2 * A pixels from the hero along each grid axis, plus the sub-cell offset
// the window's half size in cells for a zoom (the picture's half diagonal in pixels over the pixels a cell takes); View::ExtractWindow clips it to the level. kWinW/kWinH is the normal zoom's.
inline constexpr int WinHalfCells(int px_per_cell) { return static_cast<int>(((kImgW + kImgH) / 2 * 0.7071068 + px_per_cell + 2) / px_per_cell) + 2; }
inline constexpr int kWinW = 384, kWinH = 384;
static_assert(kWinW / 2 * kPx >= (kImgW + kImgH) / 2 * 0.7071068 + kPx + 2 && WinHalfCells(kPx) * 2 <= kWinW + 8, "the window must cover the turned picture");
// The one place that says what a reveal value looks like (0 = never seen, 1 = seen, more = in view). "Reveal 0 terrain" is a constant: does the game draw
// terrain in cells it has not revealed? Unknown until the device run; default hidden.
inline constexpr bool kRevealZeroShown = false;
// percent of full brightness for a reveal value (0 = not drawn)
inline int FogPercent(u32 reveal) { return reveal == 0 ? (kRevealZeroShown ? 25 : 0) : reveal == 1 ? 55 : 100; }
inline constexpr int kCampDisc = 16;                 // no reveal rows yet (a mission just started): terrain within this many cells of the hero, dimmed

// ---- limits and rates (ticks: 60 a second; see mcd_rates.h for the periods) ----
inline constexpr int kSliceReads = 4;                // terrain and fog slices: game reads a tick, at most
inline constexpr std::size_t kMaxRead = 16384;       // one read, bytes (the Reflection limit)
inline constexpr int kMaxRowCells = 8192;            // a row longer than this (cells of 2 bytes) is refused
// the most rows a coarse layer may have (the level's extent in 2 m cells in grid y). Evidence from the device: Creeper Woods 236, camp 93, Dingy Jungle 543, Treetop Tangle 1226 (the old limit of 600
// turned that level into "no terrain rows"). The bound is 4096 (3.3 times the largest seen): the header table is 96 KB, read in pieces of at most kMaxRead; the cells are read per row (kMaxRowCells below), and a level
// of 4096 x 4096 cells would take 4096 * 4096 * 3 B = 50 MB for terrain, so a larger count is refused with its own line and status, never taken for an empty level.
inline constexpr s32 kMaxRows = 4096;
inline constexpr std::uint64_t kNoMapAfterTicks = 1200; // a grid with no terrain rows is "loading" for 20 s (the camp clears after 300 ticks), then "no map here"
inline constexpr int kStatSweepObjects = 32;         // objects looked at in one step of the stat actor search (after a world change only)
inline constexpr int kStatSweepBudgetUs = 400;
inline constexpr int kStatSweepEvery = 2;            // ticks between two steps
inline constexpr s32 kStatSeedAbove = 512, kStatSeedBelow = 60000; // the window around the GameBP's slot searched first
inline constexpr s32 kStatSweepSpan = 300000;        // the newest this many array slots
// the objective marker. The game's HUD marker (ObjectiveIndicators, 0x100a3e0) takes its target from the GameBP's location list or, when GameBP+0x3c8 is set and the list is not in the
// hero's own region, from the next passage on the region graph (0xc54920). Both are read here, without calling the game: kPathEvery ticks, bounded reads, every pointer checked.
inline constexpr std::uint64_t kPathEvery = 30;          // ticks between two reads of the target (it also re-reads when the hero's cell changes)
inline constexpr std::uint64_t kPathStatusEvery = 600;   // a status line at most this often (10 s)
inline constexpr int kDumpLinesPerTick = 2;               // lines of a region dump logged per tick
inline constexpr std::uint64_t kDumpMinGap = 600;         // ticks between two dumps
inline constexpr int kDumpMaxPerLevel = 6;

struct Layout { // V = seen on the device
    static constexpr u64 Grid = 0x4d8, LoadState = 0x63c, ObjList = 0x648, RewList = 0x6a0, GridEnd = 0x6b0; // GameBP
    static constexpr u64 Registry = 0x8506680;
    // the game's own pin registry: main + 0x8503628, a TMap<UWorld*, TArray<TWeakObjectPtr<MapPinComponent>>> shaped like the GameBP registry above (32-byte elements:
    // key +0, array data +8, num +16). H from disassembly: MapPinComponent's register (0xaa4594) and unregister (0xaa4600) functions add and remove `this` under the component's
    // world, and MapTexture2D::updateAndGetAllMapPinActors (0xe84590) reads that list to make the map's pins; never seen on a device.
    static constexpr u64 PinRegistry = 0x8503628;
    static constexpr u64 ActorRoot = 0x158; // AActor::RootComponent, the same offset the hero read uses
    static constexpr u64 MapPinClassesFallback = 0xf8; // MapPinComponent.mapPinClasses (a TMap), used only if the by-name lookup fails (props table of the build)
    static constexpr u64 PawnRoot = 0x158, RootQuat = 0x190, RootPos = 0x1a0;
    static constexpr u64 StatTracked = 0x390;
    static constexpr u64 WorldPlayers = 0x1a0;
    static constexpr std::size_t GridBlock = 0x108;
    static constexpr int kType = 5, kHeight = 3, kReveal = 7; // layer indices of the coarse layers
};

enum Marker : int { kMarkHero, kMarkObjective, kMarkReward, kMarkPlayer, kMarkChest, kMarkDoor, kMarkLoot, kMarkOther, kMarkCount };
inline bool IsPinKind(int k) { return k >= kMarkChest && k < kMarkCount; }
// what the game's pin class (the widget class named in the pin component's mapPinClasses, e.g. UMG_LootChestMapPin_Fancy_C) means for the picture.
enum class PinClass { Unknown, Skip, Chest, Door, Loot, Other };
// which of the other pins (the `tier` ClassifyPin gives for PinClass::Other): each has its own picture and its own drawn shape
enum OtherKind : int { kOtherNone, kOtherMystery, kOtherCaptain, kOtherDifficulty, kOtherMerchant, kOtherPodium, kOtherOxygen, kOtherPoi, kOtherCount };
// `tier` (chests): 1 plain, 2 fancy, 3 finest, the game's three chest icons. Skip = a pin that the picture already draws from its own lists (objective, challenge reward, players).
PinClass ClassifyPin(std::string_view pin_class, int& tier);
// a pin shows only on a cell the game has revealed to this level (0xaa4a80: reveal of the cell > 1; H)
inline constexpr unsigned kPinMinReveal = 2;
inline constexpr int kMaxPins = 1024;       // entries of the registry's list taken per pass (more are counted and left)
inline constexpr int kPinsPerTick = 8;      // components looked at in one tick (a few reads each)
// the pins that move (the raid captain walks, dropped loot falls and rolls) are read again between the full passes, kPinMoversPerTick of them a tick, only while no full pass runs
inline constexpr int kPinMoversPerTick = 2;

struct Pt { // a world position in cm and what to draw there
    float x{}, y{}, z{};
    int kind{};
    int tier{};   // chests 1..3
};

// The cells of the picture's window. type 0xff = not read yet or outside, reveal is the raw value clipped to 255.
struct Window {
    s32 x0{}, y0{}; // coarse cell of the window's first column / row
    int w{}, h{};
    std::vector<u8> type, reveal;
    std::vector<std::uint16_t> height;
    bool any_reveal_rows{}; // the level's reveal layer has rows (the hero has moved)
    bool camp{};            // draw without fog
};

struct Scene {
    float hx{}, hy{}, hz{}, yaw{}; // hero cm, yaw degrees
    int zoom{kZoomDefault};        // the zoom level (kZoomPx)
    int step{6};                   // height class step (the game's MapTexture2D +0x70)
    bool hero_ok{};
    bool no_fog{};                 // camp
    std::vector<Pt> marks;         // objectives, rewards, other players (not the hero)
    int chests_open{}, chests{}, secrets_found{}, secrets{};
};

// An image decoded from the player's paks (the module's art layer): RGBA8, tightly packed. Empty = the drawn fallback shape is used.
struct Sprite {
    int w{}, h{};
    std::vector<u8> rgba;
    bool Valid() const { return w > 0 && h > 0 && rgba.size() == static_cast<std::size_t>(w) * static_cast<std::size_t>(h) * 4; }
};
struct Art {
    Sprite hero, objective, reward, player, arrow;
    Sprite chest1, chest2, chest3, door; // the game's own chest icons (three tiers) and the door
    Sprite secrets;                      // the legend's secrets icon (Map/mini-icon_secrets_found): fetched so the page knows it is there; the page draws it itself
    Sprite other[7];                     // the other pins' own icons, by OtherKind - 1 (mystery token, raid captain, difficulty token, merchant, podium, oxygen, point of interest)
};

// ---- the pure renderer ----
// hx, hy in cm. The window must cover the picture (View::ExtractWindow does). out is kImgW * kImgH * 4 bytes, RGBA.
void Render(const Window& win, const Scene& sc, const Art* art, std::vector<u8>& out);
// the top left cw x ch of a picture, scaled to ow x oh (area average, premultiplied alpha); false when the picture is smaller than the crop
bool CropScale(const Sprite& src, int cw, int ch, int ow, int oh, Sprite& out);
// the height class of a cell as the game's own rule B gives it (1 lower, 2 level, 3 higher); 0 when the type is not drawn (the types 0 and 3 are)
int HeightClass(u8 type, std::uint16_t height, int fz, int step);
// the edge arrow geometry: where a marker at (dx, dy) cm from the hero (positive y down on the screen) is drawn. inside = it is within the picture.
struct EdgePos {
    float x{}, y{}, ang{}; // pixel position (the arrow's tip when !inside), angle in degrees (0 = right, 90 = down)
    bool inside{};
    float metres{};
};
EdgePos EdgeFor(float dx_cm, float dy_cm, float cm_per_px = 50.0f);

class View {
public:
    using LogFn = std::function<void(const std::string&)>;
    // art_loader: asks the art layer for a picture by its pak path and size (called on the asset worker only); null = drawn shapes.
    using ArtFn = std::function<bool(const std::string& texture, int w, int h, Sprite& out, std::string* why)>;
    View(McdUe::Reflection& ue, const EdenDsmodHostApi* host, LogFn log, ArtFn art);

    // Once a tick. `pawn` is the verified pawn (0 = none). world_of gives the world object (read through the HUD; called at the base period only).
    void Step(std::uint64_t tick, std::uint64_t pawn, const std::function<u64()>& world_of);
    // The host's load_image for "module:mcd:map:<rev>" (asset worker). False when rev is unknown.
    bool RenderKey(const std::string& key, int& w, int& h, std::vector<u8>& rgba);
    // texts and numbers for the page
    const std::string& image_key() const { return key_; }
    const std::string& status() const { return status_; }   // a line for the tab ("No map here", "Loading the map 40%", "")
    const std::string& counts() const { return counts_; }   // "Chests 1/6  Secrets 0/3"
    const std::string& chests() const { return chests_; }   // "1/6" (empty while the counters are not read)
    const std::string& secrets() const { return secrets_; } // "0/3"
    // WHOLE early in a level resolves to the same scale as NORMAL, so the picture looks like the button did nothing: the page says which scale it fitted ("AS NORMAL"; empty otherwise)
    std::string whole_fit() const {
        static const char* const names[kZoomLevels] = {"", "As far", "As normal", "As close"};
        const int e = eff_pub_.load();
        return e >= 1 && e < kZoomLevels ? names[e] : "";
    }
    long long objective_m() const { return objective_m_; }   // the same in metres, -1 with none
    const std::string& objective() const { return objective_; } // "175 M" (straight-line distance to the nearest objective, empty with none)
    const std::string& world_name() const { return world_name_; }
    const std::string& diag() const { return diag_; }
    void SetPeriod(std::uint64_t ticks) { period_ = ticks ? ticks : 1; }
    // the map probe variant: every pin component met is logged once (its actor class, its pin class, where it is); the other variants log the classes and the counts only
    void SetProbe(bool on) { pin_probe_ = on; }
    struct PinCounts {
        int chests{}, doors{}, loot{}, other{}, skipped{}, unknown{}, components{}, hidden{}; // shown / not shown by the reveal rule is decided at render; hidden = not yet placed
    };
    // what the last pass saw of the registry and why weak pointers were refused (a pass that lists pointers and keeps none says so in the log)
    struct PinPass {
        int elements{}, matched{}, listed{}, walked{}, kept{}, rej_ptr{}, rej_item{}, rej_dead{}, rej_header{}, rej_notpin{}, rej_actor{}, rej_root{};
        bool key_fallback{};
    };
    PinPass pin_pass() const { return pin_pass_info_; }
    // the game's chest and door icons are in the module's hands (the page draws the same pictures only then, else its drawn shape)
    bool chest_art() const { return art_state_[3] == 1; }
    bool door_art() const { return art_state_[6] == 1; }
    bool objective_art() const { return art_state_[0] == 1; } // the gold hexagon
    bool secrets_art() const { return art_state_[14] == 1; }
    PinCounts pin_counts() const { return pin_counts_; }
    std::uint64_t pin_passes() const { return pin_passes_; }
    bool shown() const { return shown_; }
    // back to the state before any level (what the page shows at boot): the level's data, its identity, its picture and texts, its pins. For the title menu: nothing of the
    // last level stays on the page. The revision counter is NOT reset (a repeated picture name would meet the host's cached picture of an older level).
    void Clear(const std::string& why);
    std::uint64_t WorldChanges() const { return world_changes_; } // how often the world object changed (a new level), for the loading screen's blip rule
    std::uint64_t reads_max_load() const { return reads_max_load_; }
    std::uint64_t reads_max_steady() const { return reads_max_steady_; }
    std::uint64_t reads_last_tick() const { return reads_tick_; }
    std::uint64_t reads_total() const { return reads_total_; }
    std::uint64_t shown_ticks() const { return shown_ticks_; }
    std::uint64_t renders() const { return renders_; }
    int rows_done() const { return rows_done_; }
    int rows_total() const { return rows_total_; }
    bool level_complete() const { return complete_; }
    bool using_fallback() const { return fallback_gp_; }
    std::uint64_t bad_rows() const { return bad_rows_; }
    // for the tests
    Window ExtractWindow(double hx_cm, double hy_cm, int zoom);
    void LogRender();
    int zoom_{kZoomDefault}; // the page's zoom flag, read while the tab is shown
    std::uint64_t gameBp() const { return gp_; }
    std::uint64_t grid() const { return grid_; }

private:
    struct Row {
        u64 b{}, e{};          // the row's header as read
        bool known{};          // header read
        bool done{};           // cells read
        bool bad{};            // the header was malformed (storage that cannot be a row): treated as empty
    };
    struct Lay {
        u64 def{}, begin{}, end{};
        s32 rows{};
        bool ok{};
        bool over{};         // a well formed layer with more rows than kMaxRows (refused, and said so: never an empty level)
        std::uint64_t raw{}; // its row count as the game gave it
    };
    struct Fail {
        std::uint64_t tick{};
        std::string text;
    };

    McdUe::Reflection& ue_;
    const EdenDsmodHostApi* host_;
    LogFn log_;
    ArtFn art_fn_;
    std::uint64_t reads_max_load_{}, reads_max_steady_{};
    std::uint64_t tick_{}, reads_tick_{}, reads_total_{}, renders_{}, bad_rows_{};
    bool shown_{};
    bool hero_deferred_{}; // a hero read waiting for the tick after the identity pass
    bool page_known_{};
    std::uint64_t period_{20};

    // identity
    u64 gp_{}, grid_{}, last_pawn_{}, world_ptr_{};
    std::uint64_t world_changes_{};
    bool camp_{};
    u8 state63c_{}, obj_use_{};
    bool state_seen_{};
    int quiet_{};
    s32 radius_[2]{70, 16};
    bool stat_active_{};
    bool stat_seed_{true}, stat_in_seed_{}; // the search starts at the GameBP's slot
    s32 stat_floor_{};
    bool fallback_gp_{};
    std::string world_name_;
    // level data (under mu_)
    mutable std::mutex mu_;
    Lay lay_[8];
    u8 def_type_{1};
    std::uint16_t def_height_{};
    std::vector<Row> rh_, rt_, rr_;                            // headers per row: height, type, reveal
    std::vector<std::vector<std::uint16_t>> h_;
    std::vector<std::vector<u8>> t_;
    std::vector<std::vector<u32>> v_;
    std::vector<u8> v_known_;                                  // reveal row read at least once
    bool complete_{}, loading_{};
    int rows_done_{}, rows_total_{}, passes_{};
    std::uint64_t level_tick_{}, complete_tick_{}, verify_tick_{};
    // fog
    std::uint64_t fog_near_tick_{}, fog_full_tick_{};
    s32 fog_cx_{-1000000}, fog_cy_{-1000000};
    struct FogJob {
        bool active{}, full{};
        s32 lo{}, hi{}, next{}, c0{}, c1{};
        std::vector<u64> hdr;
        bool hdr_ok{};
    } fog_;
    // hero, markers
    struct Hero {
        float x{}, y{}, z{}, yaw{};
        bool ok{};
    } hero_;
    std::vector<Pt> objectives_, rewards_, players_;
    int stats_[4]{};
    bool stat_have_[4]{};
    u64 obj_data_{}, rew_data_{};
    s32 obj_num_{}, rew_num_{};
    int step_{6};
    // the stat actor search
    u64 stat_actor_{};
    bool stat_sweep_{};
    s32 stat_cursor_{};
    std::uint64_t stat_sweep_done_{};
    std::unordered_map<u64, int> stat_cls_;
    // the game's marker target (see ObjPath)
    struct PathResult {
        bool ok{};                // a target was computed
        float x{}, y{}, z{};      // its place, cm
        std::string text;         // what was read, for the log (or why not)
        std::vector<std::string> lines; // the same, one message per line
        int region_id{};          // the hero's region (1-based id in the grid, 0 none)
        bool list_here{};         // 0xc5b880: a list location is in the hero's region
        bool tables_ok{};         // the three tables could be read (a dump can be made)
    } path_;
    // the region dump, built once per level when the tables are ready and again when the hero's region changes; its numbered lines are logged a few per tick
    std::vector<std::string> dump_lines_;
    std::size_t dump_next_{};
    int dump_seq_{}, dump_region_{-1}, dump_count_{};
    std::uint64_t dump_tick_{}, path_first_tick_{};
    std::uint64_t path_tick_{}, obj_status_tick_{};
    long long path_key_{-1};      // hero cell of the last read
    bool lobby_{}, lobby_known_{};
    u64 lobby_cls_{};                    // the class the LobbyBP answer belongs to
    // identities of the objects the level state hangs on: an address alone can belong to a new object (the allocator reuses freed addresses)
    McdUe::ObjectIdent gp_ident_, world_ident_, pawn_ident_;
    bool gp_ident_ok_{}, world_ident_ok_{}, pawn_ident_ok_{};
    std::uint64_t gp_epoch_{}, dump_epoch_{~0ull};
    std::uint64_t obj_first_tick_{};
    bool obj_first_{true};        // the first source line of a level is logged even if nothing changed
    std::string obj_logged_, obj_source_;
    // the picture
    long long objective_m_{-1};
    bool fog_over_logged_{};
    bool too_large_{}; // a coarse layer is over kMaxRows
    std::string key_, status_, counts_, chests_, secrets_, objective_, diag_, last_diag_;
    std::uint64_t rev_{}, last_pub_tick_{};
    struct Pub {
        std::uint64_t rev{};
        Scene sc;
    };
    Pub ring_[4];
    bool dirty_{true};
    Art art_;
    // marker art: 0 untried, 1 in use, 2 failed (retried every few seconds, at most 20 times); asset worker only, under art_mu_
    std::uint64_t shown_ticks_{}; // ticks the tab was shown: the reads counter only moves in these
    static constexpr int kArtCount = 15;
    int art_state_[kArtCount]{};
    int art_fails_[kArtCount]{};
    long long art_next_ms_[kArtCount]{};
    std::string art_why_[kArtCount];
    std::mutex art_mu_;
    std::atomic<std::uint64_t> rs_n_{0}, rs_sum_{0}, rs_win_{0}, rs_max_{0}; // pictures, their time, the window part, the worst (microseconds) since the last log line
    std::string art_line_;   // for the diagnostics, under mu_
    std::string art_logged_; // sampling thread only
    std::unordered_map<std::string, Fail> failed_;

    bool Rd(u64 at, void* out, std::size_t n);
    bool RdBig(u64 at, void* out, std::size_t n); // any size, in pieces of at most kMaxRead (a row header table of 1226 rows is 29 KB)
    bool RdPtr(u64 at, u64& out);
    static bool Addr(u64 p) { return p >= 0x10000 && (p >> 48) == 0; }
    void Log(const std::string& s);
    void Expect(const std::string& key, bool ok, const std::string& text);
    void DropLevel(const std::string& why);
    bool FindGameBp(u64& gp);
    void Identity(std::uint64_t tick, u64 pawn, const std::function<u64()>& world_of);
    bool ReadLayers();
    void StartLevel(bool retry = false);
    void ProbeGrid(const char* why); // log-only dump of the grid header, GameBP and registry
    bool no_rows_{};
    std::uint64_t retry_tick_{};
    int retries_{}, probes_{};
    void TerrainStep(int& budget);
    void VerifyStep(int& budget);
    void FogStep(int& budget);
    void FogStart(bool full);
    void ReadHero(u64 pawn);
    void ReadLists();
    void ResetStat();
    void StatFind();
    void ObjStep();
    bool ObjPath(PathResult& out, const std::vector<Pt>& list);
    void DumpStep();
    void ObjReset();
    void ReadStat();
    void ReadPlayers(u64 world);
    void Publish();
    void Status();
    bool ReadRowHeaders(int layer, std::vector<Row>& out, s32 lo, s32 hi);
    bool LoadRow(int layer, s32 r, bool whole, s32 c0, s32 c1);
    Scene MakeScene();
    int EffectiveZoom();                                                    // the zoom level the picture is drawn at (WHOLE fits the known area)
    int ZoomNow() const { return zoom_ == 0 && eff_last_ >= 0 ? eff_last_ : zoom_; }
    std::uint64_t v_rev_{}, fit_rev_{~0ull};
    bool fit_terrain_{}, fit_ok_{};
    int eff_last_{-1}, scene_zoom_{-1};
    std::atomic<int> eff_pub_{-1}; // the scale WHOLE resolved to (1..3), or -1 (not WHOLE, nothing known, or the smallest scale): for the page's "AS NORMAL" note
    s32 fit_[4]{};
    bool FetchArt();

    // the game's map pins (chests, doors, dropped loot, merchants ...): the registry of MapPinComponents, read about every 2 s while the tab is shown
    struct PinRec {
        u64 comp{}, actor{};
        s32 index{};
        u64 obj_cls{};              // the class pointer when it was verified: a freed slot reused by another object shows a different one
        PinClass cls{PinClass::Unknown};
        int tier{};
        std::string pin_class;      // the widget class named in mapPinClasses (e.g. UMG_LootChestMapPin_C)
        float x{}, y{}, z{};
        bool placed{};
        std::uint64_t pass{};       // the pass that last saw it live
    };
    std::unordered_map<u64, PinRec> pins_;                    // by component address
    std::vector<u64> pin_list_;                               // the registry's entries of this pass: raw object pointers (UMapPinComponent*)
    std::size_t pin_next_{};
    std::size_t mover_next_{};
    bool pin_active_{};
    std::uint64_t pin_passes_{};
    std::uint64_t pin_pass_id_{};
    PinCounts pin_counts_;
    PinPass pin_pass_info_, pin_pass_cur_;
    int pin_raw_logged_{};
    int pin_entry_logged_{}, pin_elem_logged_{};
    std::string pin_elem_last_;
    std::vector<std::string> pin_entry_buf_; // the pass's first entries, written with the counts line when that line changes; // the raw entries and registry elements named in the log, whatever their outcome (bounded)
    int pin_owner_logged_{};
    std::string pin_note_;                                          // class and flags of the entry just read (only while its line is wanted)
    const char* pin_reason_{};                                      // the outcome of the last PinRead, for that line
    std::vector<Pt> pin_marks_;
    std::unordered_map<std::string, int> pin_seen_;          // pin class name -> components met (logged once per name)
    u64 pin_classes_off_{};
    bool pin_off_logged_{}, pin_reg_logged_{}, pin_probe_{};
    int pin_probe_lines_{};
    std::string pin_counts_logged_;
    void PinStart(u64 world);
    void PinStep();
    void PinFinish();
    void PinMarks();   // the marks and counts from the pins kept (the end of a pass, and after a mover moved)
    void PinMovers();
    bool PinRead(u64 object, PinRec& rec);
};
} // namespace McdMapView
