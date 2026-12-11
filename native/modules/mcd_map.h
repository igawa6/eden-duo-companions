// 0.0.20: the map probe, second version (map-research/CORRECTIONS.md has the device facts of run 16b it is built on). A log-only look at the places in the
// game's memory that an always-on map on the second screen could be built from. It READS and LOGS; it writes nothing to the game, in every package.
// Off unless the manifest says "mcd_map_probe": 1. Build 13f573e3 only (the module's build gate; the probe is never created otherwise).
// Every log line starts with "map probe: " and a short fixed tag (inst, hero, world, reg, tex, buf, level, cmp, gbp, stat, players, tim, grid, rgrid); formats in map-research/PROBE.md.
#pragma once
#include <cstdint>
#include <deque>
#include <functional>
#include <string>
#include <unordered_map>
#include <vector>

#include "core/mods/dsmod_module_abi.h"
#include "mcd_ue.h"

namespace McdMap {
using McdUe::s32;
using McdUe::s64;
using McdUe::u32;
using McdUe::u64;
using McdUe::u8;

// ---- native layout (CORRECTIONS.md; V = verified in the disassembly or on the device) ----
namespace L {
inline constexpr u64 TexWidth = 0x38, TexHeight = 0x3c, TexBpp = 0x40, TexMode = 0x44, TexScale = 0x48, TexBuf = 0x58, TexBufSize = 0x60, TexRunning = 0x68, TexStart = 0x6c, TexStep = 0x70;
inline constexpr std::size_t TexBlock = 0x80;
inline constexpr u64 BufSize = 131072;
inline constexpr u64 BpGrid = 0x4d8;            // GameBP: pointer to the 0x108-byte grid object (replaced at every level build)
inline constexpr u64 BpRaw[4] = {0x490, 0x498, 0x4a0, 0x4e0}; // raw words logged next to the grid
inline constexpr u64 BpLoadState = 0x63c;       // mServerLoadingState (enum byte)
inline constexpr std::size_t GridBlock = 0x108;
inline constexpr int kLayers = 8;               // 0x20 bytes each: default at +0, rows vector begin +8, end +0x10; rows are {begin, end, cap}
inline constexpr u64 LayerEs[kLayers] = {1, 1, 2, 2, 1, 1, 4, 4}; // other, other, height fine, height coarse, type fine, type coarse, reveal fine, reveal coarse
inline constexpr u64 GridRadius = 0x100, GridDirty = 0x102;
inline constexpr u64 BpObjData = 0x648, BpObjUse = 0x658, BpRewData = 0x6a0; // Data u64, Num s32 at +8, Max s32 at +12 (objectives: bool at 0x658); elements 12 bytes
inline constexpr u64 StatTracked = 0x390;       // TArray of 8-byte elements {u8 type, i32 count at +4}
inline constexpr u64 Registry = 0x8506680;      // main+: TMap-like {elements +0 (32 bytes each), count s32 +8}; element: key +0, value TArray<GameBP*> Data +8, Num +0x10
inline constexpr u64 WorldPlayers = 0x1a0;      // TArray of weak pointers {index, serial}: data +0x1a0, num +0x1a8
inline constexpr u64 PawnRoot = 0x158, RootPos = 0x1a0, RootQuat = 0x190;
} // namespace L

// ---- limits and rates (ticks: the module's tick is 60 a second) ----
inline constexpr int kSweepObjectsPerStep = 64;     // a normal pass: objects looked at in one step (about 1 read each), every second tick
inline constexpr int kSweepEvery = 2;
inline constexpr int kFastObjectsPerStep = 128;     // after a world change: the whole array once, every tick, bounded to about 1 ms a tick (kFastBudgetUs)
inline constexpr int kFastBudgetUs = 1000;
inline constexpr int kSweepBudgetUs = 1500;
inline constexpr s32 kSweepSpan = 150000;           // a normal pass looks at the newest this many array slots
inline constexpr u64 kPassEvery = 1800;             // ticks between normal passes (30 s)
inline constexpr int kMaxPerClass = 4;
inline constexpr u64 kRound = 120;                  // every task runs once in 120 ticks (2 s), each on its own tick
inline constexpr u64 kHeartbeat = 3600;             // a line that did not change is logged again after this many ticks (60 s); a failed check is retried at the latest then
inline constexpr u64 kRebuildEvery = 600;           // the window job (rebuilt picture): at most every 10 s
inline constexpr u64 kPicEvery = 1200;              // a picture (game or rebuilt) is dumped at most every 20 s and only when its hash changed
inline constexpr int kRowsPerTick = 6;              // window job: reads a tick (each a row slice of at most 1040 bytes, or a header slice of at most 6240)
inline constexpr int kCensusReadsPerTick = 2;       // level census: reads a tick, each at most kChunk bytes
inline constexpr std::size_t kChunk = 8192;
inline constexpr std::size_t kMaxRows = 20000;      // a layer with more rows than this is refused
inline constexpr int kLinesPerTick = 4;
inline constexpr int kGridCells = 64;
inline constexpr int kWin = 260, kHalf = 130;       // the window of coarse cells the rebuild reads: 256 plus 2 either side for the offset search
inline constexpr int kOffsets = 25;                 // offsets -2..+2 in x and y

struct PixelStats {
    u64 hash{};
    u64 nonzero{};
    u64 b0[5]{};   // byte 0 = 0, 1, 2, 3, other
    u64 b1[4]{};   // byte 1 = 0, 1, 99, other
    u64 mix[2][3]{}; // [byte 0 non-zero][byte 1 = 0, 1, other]: what the game draws where its reveal is 0 (0.0.21)
    int x0{-1}, y0{-1}, x1{-1}, y1{-1};
};
// Pure functions (tested on their own)
PixelStats Analyze(const u8* buf, std::size_t n);
std::string Downsample(const u8* buf, int byte, int row);  // one row (0..63) of 64 characters of a 64x64 picture of byte 0 or byte 1
// Rule B (CORRECTIONS.md B): one pixel from a coarse cell's type, height (u16) and reveal, the hero's fine z cell and the texture's step.
void RuleB(u8 type, std::uint16_t height, u32 reveal, int fz, int step, u8& b0, u8& b1);

struct Cell {
    s32 x{}, y{}, fz{};
    float z{}, yaw{};
    long long cm[3]{};
    bool ok{};
};

class Probe {
public:
    using LogFn = std::function<void(const std::string&)>;
    Probe(McdUe::Reflection& ue, const EdenDsmodHostApi* host, LogFn log);
    // Once a tick. pawn/controller: the verified chain; `world_of` gives the world object (called on two ticks in 120 only)
    void Step(u64 tick, u64 pawn, u64 controller, const std::function<u64()>& world_of);
    u64 reads() const { return reads_; }
    u64 sweep_passes() const { return passes_; }
    int count(int cat) const { return cat >= 0 && cat < kCats ? static_cast<int>(found_[cat].size()) : 0; }
    static constexpr int kCats = 5; // MapTexture2D, LovikaLevelActor, GameBP, MapStatActor, UMG_MapCanvas_C

private:
    struct Layer {
        u64 def{}, begin{}, end{}, rows{};
        bool ok{};
    };
    struct Grid {
        u64 ptr{};
        Layer l[L::kLayers];
        bool valid{}; // layers 3, 5 and 7 (the coarse ones the rebuild reads) are lists of rows
        u8 raw[L::GridBlock]{};
    };
    struct Job { // the window job: coarse height (3), type (5) and reveal (7) rows around the hero, in slices over ticks
        bool active{}, for_cmp{};
        s32 cx{}, cy{}, fz{};
        int step{6};
        u64 grid{}, started{}, reads{};
        int k{}, r{}, lo{}, hi{}, bad_rows{};
        int empty_rows[3]{}, full_rows[3]{}; // 0.0.21: rows with begin == end (the layer default) and rows with cells, per layer of the job
        bool hdr_ok{};
        std::vector<u64> hdr;
        u64 beg[3]{}, end[3]{};
        Cell hero{};
    };
    struct Cmp {
        bool active{};
        int idx{};
        u64 m0[kOffsets]{}, m1[kOffsets]{};
        Cell buf_cell{}, job_cell{};
        int step{}, fz{};
        s32 cx{}, cy{};
        u64 tex{}, hash{};
    };
    struct Census {
        bool active{};
        int layer{}, first{}, stage{}; // stage 0: the rows vector in slices, 1: the rows
        u64 row{}, slice{}, off{}, bytes{}, min_len{~0ull}, max_len{};
        std::vector<u64> hdr;
        u64 counts[256]{};
        std::vector<std::pair<u32, u64>> reveal;
        u64 other{};
        u64 grid{}, started{};
        Cell hero{};
    };
    struct Tm {
        u64 n{}, sum{}, mx{};
        u64 mn{~0ull};
        void Add(u64 us) { ++n; sum += us; mx = us > mx ? us : mx; mn = us < mn ? us : mn; }
    };
    struct Fail {
        u64 tick{};
        std::string text;
    };

    McdUe::Reflection& ue_;
    const EdenDsmodHostApi* host_;
    LogFn log_;
    u64 reads_{}, tick_{};
    std::unordered_map<std::string, Fail> failed_;
    std::deque<std::string> pending_;
    // sweep
    s32 cursor_{-1}, floor_{0}, checkpoint_{-1};
    bool active_{}, fast_{}, fast_next_{true}, partial_done_{};
    u64 next_pass_{}, passes_{}, inst_tick_{};
    std::vector<u64> found_[kCats], fresh_[kCats];
    u64 reg_gp_{}, swept_gp_{}, reset_tick_{};
    std::unordered_map<u64, int> cls_cat_;
    std::string counts_text_;
    // world
    std::string last_world_;
    u64 last_pawn_{};
    // hero
    Cell hero_{};
    // texture and the game's picture
    std::size_t tex_rr_{};
    std::unordered_map<u64, u64> tex_hash_, zero_logged_, nz_logged_;
    std::unordered_map<u64, Cell> tex_cell_;
    int tex_step_{6};
    u64 last_dump_{}, dump_id_{};
    std::vector<u8> snap_, game_;
    bool snap_pending_{};
    Cell snap_cell_{};
    int snap_step_{6};
    u64 snap_hash_{}, snap_tex_{};
    // the grid and the rebuild
    Grid grid_;
    u64 level_tick_{};
    std::string last_level_;
    Job job_;
    Cmp cmp_;
    std::vector<u8> wt_;
    std::vector<u32> wr_;
    std::vector<std::uint16_t> wh_;
    std::vector<u8> mine_, pic_;
    u64 last_job_tick_{}, last_rdump_{}, rdump_id_{}, last_rhash_{};
    s32 last_job_cx_{}, last_job_cy_{};
    bool have_job_{};
    Census cen_;
    u64 cen_done_tick_{};
    Cell cen_hero_{};
    bool cen_done_{};
    Tm t_buf_, t_small_, t_row_, t_hdr_;
    std::string last_tex_line_, last_gamebp_, last_stat_, last_players_, last_reg_;
    u64 reg_tick_{}, gbp_tick_{}, stat_tick_{};

    bool Rd(u64 at, void* out, std::size_t n);
    bool RdPtr(u64 at, u64& out);
    static bool Addr(u64 p) { return p >= 0x10000 && (p >> 48) == 0; } // a data pointer: no alignment rule (rows of bytes start anywhere)
    bool Expect(const std::string& key, bool ok, const std::string& text);
    void Log(const std::string& s) { log_("map probe: " + s); }
    u64 dropped_{};
    std::vector<u8> pix_, tmp_;
    void Queue(const std::string& s);
    int Category(u64 cls);
    void SweepStep(u64 tick);
    void Publish(bool final_pass);
    void ResetWorld(const std::string& why);
    void ReadHero(u64 pawn);
    void LogWorld(u64 world, u64 pawn);
    void Registry();
    void Texture(u64 tick);
    void RoundGrid(u64 tick);
    bool ReadGridBlock();
    void LevelDetail(u64 gp);
    void AbortWork();
    void JobMaybeStart(u64 tick);
    void JobStep(u64 tick);
    void JobFinish(u64 tick);
    void BuildPicture(int dx, int dy, std::vector<u8>& out) const;
    bool TileBox(const Cell& hero, int box[6], std::string& raw);
    std::string last_tile_;
    void CmpStep(u64 tick);
    void CmpFinish();
    void CensusStart(u64 tick, int first);
    void CensusStep(u64 tick);
    void CensusLayerDone();
    void GameBp(u64 tick);
    void Stat(u64 tick);
    void Players(u64 world);
    void Timing(u64 tick);
    void DumpPicture(const char* tag, const std::vector<u8>& pic, u64& id, const std::string& hash, const std::string& extra);
};
} // namespace McdMap
