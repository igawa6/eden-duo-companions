// 0.0.21: the map tab (second screen). READS the game, writes nothing (it makes no memory write anywhere). Build 13f573e3 only.
// What it does, rates and costs: map-research/MAP.md. Layout facts: map-research/CORRECTIONS.md and the device run 17 notes.
//
//   View      the data side: the level's terrain (coarse type + height rows, read once per level in slices), the fog (coarse reveal rows near the hero
//             every second and the whole layer every 15 s), the hero, the objectives and rewards, the other players, the chest and secret counters.
//   Render    the picture side: pure functions from a Window (the cells around the hero) and a Scene (markers) to an RGBA image. No game access.
// The sampling thread (Step) fills the data; the asset worker (RenderKey, from the host's load_image) renders. They meet in one mutex that is held for a copy only.
#pragma once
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
// 0.0.24: the zoom levels, the one place that defines them. The page's flag `mcd.map_zoom` (0 to 3, persisted) picks one; 2 is the default. Screen pixels per coarse cell (a cell is 2 m):
// 0 whole level 1 px = 2 m, 1 far 1 px = 1 m, 2 normal 1 px = 50 cm, 3 close 1 px = 25 cm. Powers of two: a cell index is a shift of the pixel.
inline constexpr int kZoomLevels = 4, kZoomDefault = 2;
inline constexpr char kZoomFlagKey[] = "@flag:mcd.map_zoom"; // the page's persisted level (manifest flags / persist_flags), read like the hide switch's
inline constexpr int kZoomPx[kZoomLevels] = {1, 2, 4, 8};
inline constexpr const char* kZoomName[kZoomLevels] = {"whole level", "far", "normal", "close"};
inline constexpr int ClampZoom(long long z) { return z < 0 ? 0 : z >= kZoomLevels ? kZoomLevels - 1 : static_cast<int>(z); }
inline constexpr float ZoomCmPerPx(int level) { return 200.0f / static_cast<float>(kZoomPx[ClampZoom(level)]); }
inline constexpr int kImgW = 1240, kImgH = 900;      // the image (the page draws it 1:1 below a 64 px title strip and above the tab bar)
// 0.0.22: the picture is turned like the game's map (the game turns its map to match its camera: grid (+1,+1) points up the screen, grid (+1,0) up and left). One pure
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
// 0.0.24: the window's half size in cells for a zoom (the picture's half diagonal in pixels over the pixels a cell takes); View::ExtractWindow clips it to the level. kWinW/kWinH is the normal zoom's.
inline constexpr int WinHalfCells(int px_per_cell) { return static_cast<int>(((kImgW + kImgH) / 2 * 0.7071068 + px_per_cell + 2) / px_per_cell) + 2; }
inline constexpr int kWinW = 384, kWinH = 384;
static_assert(kWinW / 2 * kPx >= (kImgW + kImgH) / 2 * 0.7071068 + kPx + 2 && WinHalfCells(kPx) * 2 <= kWinW + 8, "the window must cover the turned picture");
// The one place that says what a reveal value looks like (0 = never seen, 1 = seen, more = in view). "Reveal 0 terrain" is a constant: does the game draw
// terrain in cells it has not revealed? Unknown until the device run (NEXT-RUN.md); default hidden.
inline constexpr bool kRevealZeroShown = false;
// percent of full brightness for a reveal value (0 = not drawn)
inline int FogPercent(u32 reveal) { return reveal == 0 ? (kRevealZeroShown ? 25 : 0) : reveal == 1 ? 55 : 100; }
inline constexpr int kCampDisc = 16;                 // no reveal rows yet (a mission just started): terrain within this many cells of the hero, dimmed

// ---- limits and rates (ticks: 60 a second; see mcd_rates.h for the periods) ----
inline constexpr int kSliceReads = 4;                // terrain and fog slices: game reads a tick, at most
inline constexpr std::size_t kMaxRead = 16384;       // one read, bytes (the Reflection limit)
inline constexpr int kMaxRowCells = 8192;            // a row longer than this (cells of 2 bytes) is refused
inline constexpr s32 kMaxRows = 600;
inline constexpr int kStatSweepObjects = 32;         // objects looked at in one step of the stat actor search (after a world change only)
inline constexpr int kStatSweepBudgetUs = 400;
inline constexpr int kStatSweepEvery = 2;            // ticks between two steps
inline constexpr s32 kStatSeedAbove = 512, kStatSeedBelow = 60000; // the window around the GameBP's slot searched first (0.0.23)
inline constexpr s32 kStatSweepSpan = 300000;        // the newest this many array slots

struct Layout { // CORRECTIONS.md; V = seen on the device
    static constexpr u64 Grid = 0x4d8, LoadState = 0x63c, ObjList = 0x648, RewList = 0x6a0, GridEnd = 0x6b0; // GameBP
    static constexpr u64 Registry = 0x8506680;
    static constexpr u64 PawnRoot = 0x158, RootQuat = 0x190, RootPos = 0x1a0;
    static constexpr u64 StatTracked = 0x390;
    static constexpr u64 WorldPlayers = 0x1a0;
    static constexpr std::size_t GridBlock = 0x108;
    static constexpr int kType = 5, kHeight = 3, kReveal = 7; // layer indices of the coarse layers
};

enum Marker : int { kMarkHero, kMarkObjective, kMarkReward, kMarkPlayer, kMarkCount };

struct Pt { // a world position in cm and what to draw there
    float x{}, y{}, z{};
    int kind{};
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
    int zoom{kZoomDefault};        // the zoom level (kZoomPx), 0.0.24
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
};

// ---- the pure renderer ----
// hx, hy in cm. The window must cover the picture (View::ExtractWindow does). out is kImgW * kImgH * 4 bytes, RGBA.
void Render(const Window& win, const Scene& sc, const Art* art, std::vector<u8>& out);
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
    const std::string& counts() const { return counts_; }   // "CHESTS 1/6  SECRETS 0/3"
    const std::string& world_name() const { return world_name_; }
    const std::string& diag() const { return diag_; }
    void SetPeriod(std::uint64_t ticks) { period_ = ticks ? ticks : 1; }
    bool shown() const { return shown_; }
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
    bool page_known_{};
    std::uint64_t period_{20};

    // identity
    u64 gp_{}, grid_{}, last_pawn_{}, world_ptr_{};
    bool camp_{};
    u8 state63c_{}, obj_use_{};
    bool state_seen_{};
    int quiet_{};
    s32 radius_[2]{70, 16};
    bool stat_active_{};
    bool stat_seed_{true}, stat_in_seed_{}; // the search starts at the GameBP's slot (0.0.23)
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
    // the picture
    std::string key_, status_, counts_, diag_, last_diag_;
    std::uint64_t rev_{}, last_pub_tick_{};
    struct Pub {
        std::uint64_t rev{};
        Scene sc;
    };
    Pub ring_[4];
    bool dirty_{true};
    Art art_;
    // marker art: 0 untried, 1 in use, 2 failed (retried every few seconds, at most 20 times); asset worker only, under art_mu_
    std::uint64_t shown_ticks_{}; // ticks the tab was shown: the reads counter only moves in these (0.0.22)
    int art_state_[3]{};
    int art_fails_[3]{};
    long long art_next_ms_[3]{};
    std::string art_why_[3];
    std::mutex art_mu_;
    std::atomic<std::uint64_t> rs_n_{0}, rs_sum_{0}, rs_win_{0}, rs_max_{0}; // pictures, their time, the window part, the worst (microseconds) since the last log line
    std::string art_line_;   // for the diagnostics, under mu_
    std::string art_logged_; // sampling thread only
    std::unordered_map<std::string, Fail> failed_;

    bool Rd(u64 at, void* out, std::size_t n);
    bool RdPtr(u64 at, u64& out);
    static bool Addr(u64 p) { return p >= 0x10000 && (p >> 48) == 0; }
    void Log(const std::string& s);
    void Expect(const std::string& key, bool ok, const std::string& text);
    void DropLevel(const std::string& why);
    bool FindGameBp(u64& gp);
    void Identity(std::uint64_t tick, u64 pawn, const std::function<u64()>& world_of);
    bool ReadLayers();
    void StartLevel();
    void TerrainStep(int& budget);
    void VerifyStep(int& budget);
    void FogStep(int& budget);
    void FogStart(bool full);
    void ReadHero(u64 pawn);
    void ReadLists();
    void ResetStat();
    void StatFind();
    void ReadStat();
    void ReadPlayers(u64 world);
    void Publish();
    void Status();
    bool ReadRowHeaders(int layer, std::vector<Row>& out, s32 lo, s32 hi);
    bool LoadRow(int layer, s32 r, bool whole, s32 c0, s32 c1);
    Scene MakeScene();
    bool FetchArt();
};
} // namespace McdMapView
