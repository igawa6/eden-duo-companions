// SPDX-License-Identifier: GPL-3.0-or-later
//
// Plants vs. Zombies: Replanted, second screen in the manner of the Nintendo DS version's top screen.
// It reads the running game and never writes to it. In a level: every zombie that comes onto the lawn also strolls
// past the fence here, over the level's progress bar. Between levels: the ground beneath the main menu, nothing else.
// Freestanding: no libc, so a plain clang + lld builds it.
//
// Way to the level, game version 1.5.1 (main FD16CF39105B2A7A):
//   AppCore's class (slot main+0x6CB3120) -> statics -> s_appContainer, the game's service container; a search over
//   object references from there finds the GameplayActivity objects (m_board is the level) and the player's profile.
// A read costs the host three system calls, so the search may only do ReadsPerTick of them a tick.

#include "core/mods/dsmod_module_abi.h"

using u8 = uint8_t;
using u32 = uint32_t;
using u64 = uint64_t;
using i32 = int32_t;
using i64 = int64_t;

extern "C" {
void* memset(void* d, int c, size_t n) {
    u8* p = static_cast<u8*>(d);
    while (n--) *p++ = u8(c);
    return d;
}
void* memcpy(void* d, const void* s, size_t n) {
    u8* p = static_cast<u8*>(d);
    const u8* q = static_cast<const u8*>(s);
    while (n--) *p++ = *q++;
    return d;
}
}

#include "pvz_boss.h"

namespace {

constexpr u64 TitleId = 0x01008C50239BE000;
constexpr char Build[] = "FD16CF39105B2A7A";

constexpr u64 AppCoreSlot = 0x6CB3120, SelectableSlot = 0x6CB9A10;
// Selectable's list of all live buttons; a button's click names its target; the achievements page and its scroll view
constexpr u64 ButtonClick = 0x100, EventPersistent = 0x18, GroupCalls = 0x10, CallTarget = 0x10, NativeObject = 0x10, PageScroll = 0x20, PageOpen = 0x59, ScrollAt = 0xC8;
constexpr u64 KlassName = 0x10, KlassStatics = 0xB8;   // Il2CppClass
constexpr u64 ArrayLength = 0x18, ArrayData = 0x20;
constexpr u64 ActivityScene = 0xE0, ActivityBoard = 0x100;             // GameplayActivity
constexpr u64 ActivityState = 0x40, ActivityService = 0x88;            // its TreeState; the GameplayService
constexpr u64 StateManager = 0x48, StateName = 0x50;                   // TreeState
constexpr u64 ManagerActive = 0x20, ManagerTarget = 0x48, ManagerPending = 0x58;        // TreeStateManager
constexpr u64 ServiceLevel = 0x48;                                     // GameplayService.m_currentLevelData
constexpr u64 EntryNumber = 0x38, EntryArea = 0x3C;                    // LevelEntryData: 1..50, GameArea (1 day .. 6 Zomboss)
constexpr u64 ProfileEarned = 0x38;                                    // UserProfile, a bool for each AchievementType
constexpr u64 AchData = 0x68, AchEarned = 0x70, AchIndex = 0x74, AchType = 0x44;       // AchievementEntryModel; AchievementEntryData
constexpr u64 PlayersActive = 0x10, PlayersList = 0x18, NetListItems = 0x10;   // ProfileDataContainer; List<T>._items
constexpr u64 ListItems = 0x20;                                        // DataArray<T>.m_list
constexpr u64 ZombieKind = 0x70, ZombieX = 0x78, ZombieWave = 0xC4, ZombieDead = 0x144, ZombiePhase = 0x74, ZombieIced = 0x10C, ZombieHealth = 0x120, ZombieMaxHealth = 0x124, BossBall = 0x198, BossBallIsFire = 0x1B4;
constexpr int Zomboss = 25;                            // ZombieType
enum { PhaseDying = 1, HeadEnter = 86, HeadIdleBefore, HeadIdleAfter, HeadSpit, HeadLeave };           // ZombiePhase
namespace board {
constexpr u64 Zombies = 0x70, Paused = 0x118, FogOffset = 0x14C, FogBlown = 0x150, Background = 0x1B4, Level = 0x1B8, Entry = 0x1C0, NumWaves = 0x1E8,
              MainCounter = 0x1EC, CurrentWave = 0x200, ShowProgress = 0x237, LevelComplete = 0x248, MeterWidth = 0x258, End = 0x260;
}
constexpr u64 EntryMode = 0x30;                        // LevelEntryData.m_gameMode, 0 = Adventure
enum { LevelIntro = 2, Playing = 3, ZombiesWon = 4 };  // GameScenes

// The page (the manifest uses the same numbers; pvz_page_gen.inc holds Outfits, WalkTicks, Sway)
#include "pvz_page_gen.inc"
constexpr int Height = 1080, SoilHeight = 920, PageTicks = 60;      // the way down to the achievements takes a second
constexpr int Width = 1240, Slots = 8, MaxFlags = 6, Crows = 2;
constexpr int BarLeft = 34, BarRight = 1206;
constexpr float Speed = 1.35f;                         // canvas px a tick
const char* const Scenes[] = {"day", "night", "pool", "fog", "roof", "roofnight"};   // BackgroundType
const char* const Skies[] = {"sky_day", "sky_night", "sky_day", "sky_fog", "sky_day", "sky_roof"};

// ZombieType -> outfit; a kind without its own art walks as a plain zombie
int OutfitOf(int kind) {
    switch (kind) {                                    // Invalid is -1, Normal 0
    case 1: return Flag;
    case 2: return Cone;
    case 3: return Pole;
    case 4: return Bucket;
    case 5: return Paper;
    case 6: return Door;
    case 7: return Football;
    case 10: return Shades;                            // the pool's own zombies
    case 8: return Disco;
    case 9: return Backup;
    case 11: return Snorkel;
    case 12: return Zamboni;
    case 13: return Bobsled;
    case 14: return Dolphin;
    case 15: return Jack;
    case 16: return Balloon;
    case 17: return Digger;
    case 18: return Pogo;
    case 19: return Yeti;
    case 20: return Bungee;
    case 21: return Ladder;
    case 22: return Catapult;
    case 23: return Garg;
    case 24: return Imp;
    case 32: return Redeye;
    default: return Plain;
    }
}

float PaceOf(int outfit) {
    return outfit == Football || outfit == Pole ? 1.8f : outfit == Pogo || outfit == Imp || outfit == Dolphin ? 1.35f : 1.0f;
}

bool Same(const char* a, const char* b) {
    while (*a && *a == *b) ++a, ++b;
    return *a == *b;
}

struct Text {
    char s[96];
    int n = 0;
    Text& operator<<(const char* t) {
        while (*t && n < 95) s[n++] = *t++;
        s[n] = 0;
        return *this;
    }
    Text& operator<<(i64 v) {
        char d[24];
        int k = 0;
        const bool neg = v < 0;
        u64 u = neg ? u64(-v) : u64(v);
        do d[k++] = char('0' + u % 10); while (u /= 10);
        if (neg) d[k++] = '-';
        while (k && n < 95) s[n++] = d[--k];
        s[n] = 0;
        return *this;
    }
};

struct Walker {
    bool on;
    int outfit;
    float phase, x, t;                                 // t: how long it has been on
    float lag;                                         // how far behind his kind's clock he walks
};

struct Crow {
    enum { Away, FlyIn, Land, Perch, TakeOff, FlyOut } state;
    int t, wait, act, act_t;
    float x, y;
};

constexpr u32 QueueSize = 131072, SeenSize = 262144, KlassCache = 8192;
constexpr int ReadsPerTick = 350, MaxHolders = 16, MaxKnown = 256, MaxPending = 48, MaxFresh = 32, Settle = 12;
constexpr int Gap = 105;                                // ticks between two walkers of a crowd
constexpr float BungeeStay = 330;                       // ticks
constexpr float LawnEdge = 750;                         // mPosX at which a zombie steps out of the bush
constexpr float FogDelay = 480;                         // and this much longer where fog hides it on the lawn (8 s at normal speed)
constexpr float Delay = 90, Entry = 160;                // then it waits this long, and starts this far off the right edge
enum : u8 { Unknown, Skip, Object, Array, Achievement, Activity, Players };

struct Instance {
    bool used;
    // search
    u64 queue[QueueSize], seen[SeenSize];
    struct { u64 klass; u8 kind; } cache[KlassCache];
    u32 head, tail;
    int passes;
    i64 retry_at;
    struct { u64 object, klass; int next, wait; bool open; i64 way; float scroll; u64 profile; int check; bool told; } page;      // the achievements
    struct { u64 object, klass; int type; bool earned; } ach[AchCount];                   // in the page's order
    struct { u64 object, klass; u8 kind; } holder[MaxHolders];
    int holders;
    // level
    u64 board, board_klass, zombie_klass;
    int level, wave, scene, logged_meter;
    u64 known[MaxKnown];
    int known_count, check;
    struct { u64 object; int kind, wave, ticks; } fresh[MaxFresh];   // new ones, until the game has finished setting them up
    int fresh_count, told;
    bool told_list;
    // stage
    u64 rng;
    i64 last_tick, clock;
    Walker w[Slots];
    struct { u64 zombie; int outfit; float due; } pending[MaxPending];
    int pending_count;
    float walked, next_send;                           // the parade's own clock: runs faster when the game does
    float pace;
    int counter, still;
    // Zomboss: what he does on the lawn, and what the page shows of it
    struct {
        u64 zombie;
        int phase, clip, no_ball;
        float t, sink, phase_t;
        bool spat, ball, ball_seen, fire, lost;
        float ball_t;
        float hurt;                                    // 0..1
        int hurt_log;
    } boss;
    bool crows_there;
    int boss_last, ball_last;                // his pictures on the page
    u8 wanted[OutfitCount + 1], warmed[OutfitCount + 1];       // zombies whose pictures are to be decoded, and those that are
    int warm, warm_at;
    Crow crow[Crows];
    float blown;                                       // how far the fog is off the picture, 0..1
    int blown_log;
    float shown;                                       // progress as drawn, 0..1
    int stage;
    u64 state;                                         // the game's state, or the one it is going to
    bool played, ahead;
};
Instance g_inst;

struct Guest {
    const EdenDsmodHostApi* h;
    mutable int reads = 0;
    explicit Guest(const EdenDsmodHostApi* host) : h(host) {}
    bool read(u64 at, void* out, size_t n) const {
        if (at < 0x10000 || at >= (u64(1) << 40)) return false;
        ++reads;
        return h->read_memory(h->userdata, at, out, n);
    }
    template <class T> T get(u64 at, T miss = T{}) const {
        T v{};
        return read(at, &v, sizeof v) ? v : miss;
    }
    // An object's class. At every change of scene Unity clears out unused assets, and meanwhile marks the objects it
    // has visited in the lowest bit of this very pointer: they are not gone.
    u64 klass(u64 object) const { return get<u64>(object) & ~u64(1); }
    static bool pointer(u64 p) { return p >= 0x10000 && !(p & 7) && p < (u64(1) << 40); }
    u64 ptr(u64 at) const {
        const u64 p = get<u64>(at);
        return pointer(p) ? p : 0;
    }
    bool klass_name(u64 k, char (&c)[41]) const {
        const u64 s = pointer(k) ? get<u64>(k + KlassName) : 0;
        c[0] = c[40] = 0;
        if (!s) return false;
        if (!read(s, c, 40))                           // near the end of a mapping: a piece at a time
            for (int i = 0; i < 40; i += 4)
                if (!read(s + i, c + i, 4)) {
                    for (int j = i; j < 40; ++j) c[j] = 0;
                    break;
                }
        c[40] = 0;
        return (c[0] >= 'A' && c[0] <= 'Z') || (c[0] >= 'a' && c[0] <= 'z') || c[0] == '<' || c[0] == '_';
    }
};

void Log(const EdenDsmodHostApi* h, const Text& t) { h->log(h->userdata, EDEN_DSMOD_LOG_INFO, t.s); }

u32 Random(Instance& in, u32 n) {
    in.rng ^= in.rng << 13;
    in.rng ^= in.rng >> 7;
    in.rng ^= in.rng << 17;
    return u32((in.rng >> 16) % n);
}

void Push(Instance& in, u64 p) {
    if (!p || in.tail == QueueSize) return;
    u32 i = u32((p >> 4) * 0x9E3779B1u) % SeenSize;
    for (int probe = 0; probe < 16; ++probe, i = (i + 1) % SeenSize) {
        if (in.seen[i] == p) return;
        if (!in.seen[i]) {
            in.seen[i] = p;
            in.queue[in.tail++] = p;
            return;
        }
    }
}

u8 KindOf(Instance& in, const Guest& g, u64 klass) {
    u32 i = u32((klass >> 4) * 0x9E3779B1u) % KlassCache;
    for (int probe = 0; probe < 32; ++probe, i = (i + 1) % KlassCache) {
        if (in.cache[i].klass == klass) return in.cache[i].kind;
        if (!in.cache[i].klass) break;
    }
    char c[41];
    u8 kind = Skip;
    if (g.klass_name(klass, c)) {
        int n = 0;
        while (n < 40 && c[n]) ++n;
        kind = Same(c, "GameplayActivity") ? Activity : Same(c, "ProfileDataContainer") ? Players : Same(c, "AchievementEntryModel") ? Achievement : Same(c, "String") ? Skip
             : n > 2 && c[n - 1] == ']' ? Array : Object;
    }
    if (!in.cache[i].klass) in.cache[i] = {klass, kind};
    return kind;
}

// Breadth first from the service container, a few reads a tick.
void Search(Instance& in, const Guest& g, i64 now) {
    bool activity = false;
    for (int i = 0; i < in.holders; ++i) activity |= in.holder[i].kind == Activity;
    if (in.head == in.tail) {
        if (now < in.retry_at) return;
        if (in.tail && in.passes++ < 8) Log(g.h, Text{} << "pvz: searched " << i64(in.tail) << " objects, kept " << i64(in.holders));
        const bool first = !in.tail;
        in.retry_at = now + (activity ? 600 : 30);
        in.head = in.tail = 0;
        if (!first) return;                            // rest, then start over
        memset(in.seen, 0, sizeof in.seen);
        const u64 klass = g.ptr(g.h->main_base + AppCoreSlot);
        const u64 statics = klass ? g.ptr(klass + KlassStatics) : 0;
        for (int i = 0; statics && i < 3; ++i) Push(in, g.ptr(statics + 8 * i));
        return;
    }
    while (g.reads < ReadsPerTick && in.head < in.tail) {
        const u64 o = in.queue[in.head++];
        u64 body[64];                                  // the first 0x200 bytes hold the references that matter
        size_t n = sizeof body;
        while (n >= 32 && !g.read(o, body, n)) n /= 2;
        body[0] &= ~u64(1);                            // see Guest::klass
        if (n < 32 || !Guest::pointer(body[0])) continue;
        const u8 kind = KindOf(in, g, body[0]);
        if (kind == Skip) continue;
        if (kind == Achievement) {
            const int at = g.get<i32>(o + AchIndex, -1), type = g.get<i32>(g.ptr(o + AchData) + AchType, -1);
            if (at >= 0 && at < AchCount && type >= 0 && type < AchCount && g.ptr(o + AchData)) in.ach[at] = {o, body[0], type, g.get<u8>(o + AchEarned) == 1};
        }
        if (kind >= Activity) {
            bool known = false;
            for (int i = 0; i < in.holders; ++i) known |= in.holder[i].object == o;
            if (!known && in.holders < MaxHolders) {
                in.holder[in.holders++] = {o, body[0], kind};
                Log(g.h, Text{} << (kind == Activity ? "pvz: activity" : "pvz: players") << " at object " << i64(in.head) << ", "
                                << (kind == Activity ? "scene " : "active ")
                                << i64(g.get<i32>(o + (kind == Activity ? ActivityScene : PlayersActive), -1)));
            }
        }
        size_t from = 2;
        if (kind == Array) {
            const u64 count = body[ArrayLength / 8];
            const u64 words = count > 4096 ? 4096 : count * 3;       // entries of up to three words (dictionaries)
            for (u64 at = 60; at < words; at += 64) {
                u64 more[64];
                if (!g.read(o + ArrayData + at * 8, more, sizeof more)) break;
                for (u64 p : more)
                    if (Guest::pointer(p)) Push(in, p);
            }
            from = ArrayData / 8;
        }
        for (size_t i = from; i < n / 8; ++i)
            if (Guest::pointer(body[i])) Push(in, body[i]);
    }
}

// This zombie, and whom it brings along, will need their pictures.
void Want(Instance& in, int outfit) {
    in.wanted[outfit] = in.wanted[Body[outfit]] = 1;
    if (outfit == Disco) in.wanted[Backup] = 1;
    if (Body[outfit] == Garg) in.wanted[Imp] = 1;
}

// Zombies that are new on the lawn since the last look.
void Watch(Instance& in, const Guest& g, u64 b, bool fog);

// The achievements page lies one screen below the main menu, and the bottom screen one below that: how far down are we?
void Descend(Instance& in, const Guest& g, i64 step) {
    auto& p = in.page;
    if (p.object && (g.klass(p.object) != p.klass || !g.get<u64>(p.object + NativeObject))) p.object = 0;       // the menu has been left
    if (!p.object && --p.wait <= 0 && g.reads < 150) {
        // Look at a few buttons a tick: the menu's own achievements button leads to the page
        const u64 klass = g.ptr(g.h->main_base + SelectableSlot), statics = klass ? g.ptr(klass + KlassStatics) : 0, list = statics ? g.ptr(statics) : 0;
        int count = list ? g.get<i32>(statics + 8) : 0;
        count = count < 0 ? 0 : count > 256 ? 256 : count;
        for (int n = 0; n < 6 && !p.object; ++n) {
            if (p.next >= count) { p.next = 0; p.wait = 60; break; }
            const u64 button = g.ptr(list + ArrayData + 8 * p.next++), click = button ? g.ptr(button + ButtonClick) : 0;
            const u64 group = click ? g.ptr(click + EventPersistent) : 0, calls = group ? g.ptr(group + GroupCalls) : 0, items = calls ? g.ptr(calls + NetListItems) : 0;
            for (int i = 0; items && i < 3; ++i) {
                const u64 call = g.ptr(items + ArrayData + 8 * i), target = call ? g.ptr(call + CallTarget) : 0, k = target ? g.klass(target) : 0;
                char c[41];
                if (!k || !g.klass_name(k, c) || !Same(c, "AchievementsUI") || !g.get<u64>(target + NativeObject)) continue;
                p.object = target; p.klass = k; p.next = 0;
                Log(g.h, Text{} << "pvz: the achievements page found");
                break;
            }
        }
    }
    bool open = false;
    if (p.object) {
        open = g.get<u8>(p.object + PageOpen) == 1;
        const u64 view = g.ptr(p.object + PageScroll);
        const float y = view ? g.get<float>(view + ScrollAt) : 0;
        if (open) p.scroll = y > 0 && y < 100000 ? y : 0;
    }
    if (open != p.open) Log(g.h, Text{} << "pvz: achievements " << (open ? "open" : "closed") << ", scrolled " << i64(p.scroll));
    p.open = open;
    p.way += open ? step : -step;
    p.way = p.way < 0 ? 0 : p.way > PageTicks ? PageTicks : p.way;
    if (!p.way) p.scroll = 0;
}

void Watch(Instance& in, const Guest& g, u64 b, bool fog) {
    const u64 data = g.ptr(b + board::Zombies);
    const u64 list = data ? g.ptr(data + ListItems) : 0;
    if (!list) return;
    u64 count = g.get<u64>(list + ArrayLength);
    count = count > MaxKnown ? MaxKnown : count;
    static u64 item[MaxKnown];
    for (u64 at = 0; at < count; at += 64) {
        const u64 n = count - at < 64 ? count - at : 64;
        if (!g.read(list + ArrayData + at * 8, item + at, n * 8)) return;
    }
    // forget what has left the list, and now and then look whether one that stays has died (its object is used again)
    for (int i = 0; i < in.known_count;) {
        bool there = false;
        for (u64 k = 0; k < count && !there; ++k) there = item[k] == in.known[i];
        if (there) ++i;
        else in.known[i] = in.known[--in.known_count];
    }
    for (int i = 0; i < in.fresh_count;) {
        bool there = false;
        for (u64 k = 0; k < count && !there; ++k) there = item[k] == in.fresh[i].object;
        if (there) ++i;
        else in.fresh[i] = in.fresh[--in.fresh_count];
    }
    if (in.known_count) {
        const int i = in.check++ % in.known_count;
        if (g.get<u8>(in.known[i] + ZombieDead)) in.known[i] = in.known[--in.known_count];
    }
    for (u64 k = 0; k < count && g.reads < ReadsPerTick; ++k) {
        const u64 z = item[k];
        if (!Guest::pointer(z)) continue;
        bool known = false;
        for (int i = 0; i < in.known_count && !known; ++i) known = in.known[i] == z;
        if (known || in.known_count == MaxKnown) continue;
        const u64 klass = g.klass(z);
        if (klass != in.zombie_klass) {
            char c[41];
            const bool named = g.klass_name(klass, c);
            if (!in.told_list) Log(g.h, Text{} << "pvz: the lawn's list holds " << (named ? c : "something else"));
            in.told_list = true;
            if (!named || !Same(c, "Zombie")) return;
            in.zombie_klass = klass;
        }
        int f = 0;
        while (f < in.fresh_count && in.fresh[f].object != z) ++f;
        const int kind = g.get<i32>(z + ZombieKind), wave = g.get<i32>(z + ZombieWave, -9);
        if (g.get<u8>(z + ZombieDead, 1)) {
            if (f < in.fresh_count) in.fresh[f] = in.fresh[--in.fresh_count];
            continue;
        }
        if (f == in.fresh_count) {
            if (f < MaxFresh) in.fresh[in.fresh_count++] = {z, kind, wave, 0};
            continue;
        }
        auto& n = in.fresh[f];
        if (n.kind != kind || n.wave != wave) n = {z, kind, wave, 0};
        const float x = g.get<float>(z + ZombieX, 9999);
        if (++n.ticks < Settle || (wave >= 0 && !(x < LawnEdge))) continue;
        in.fresh[f] = in.fresh[--in.fresh_count];
        in.known[in.known_count++] = z;
        if (in.told++ < 120) Log(g.h, Text{} << "pvz: zombie kind " << i64(kind) << " of wave " << i64(wave) << " at " << i64(x));
        if (kind == Zomboss) {                         // the level's intro and the fight each list him: there is one all the same
            in.boss.zombie = z;
            in.wanted[OutfitCount] = 1;
            continue;
        }
        Want(in, OutfitOf(kind));
        if (wave < 0) continue;                        // only for show: the street before a level, and the like
        if (in.pending_count == MaxPending) continue;
        // fast ones are through the fog sooner; the bungee zombie comes from above. The first due stays in front
        const int outfit = OutfitOf(kind);
        const float due = in.walked + Delay + (fog && outfit != Bungee ? FogDelay / PaceOf(outfit) : 0);
        int at = in.pending_count++;
        for (; at > 0 && in.pending[at - 1].due > due; --at) in.pending[at] = in.pending[at - 1];
        in.pending[at] = {z, outfit, due};
    }
}

Text Module(int code) { return Text{} << "module:" << i64(code / 1000) << "/" << i64(code % 1000); }
// What he shows next: two pictures ahead, into whatever comes after this move
int BossNeeds(const Instance& in, float walk, live_zombies::Need* out) {
    const int pace = live_zombies::pace_of(walk);
    constexpr int P = live_zombies::PartCount;
    const auto& s = in.boss;
    int n = 0;
    if (in.boss_last >= 0) out[n++] = {in.boss_last / 1000, in.boss_last % 1000, true};
    if (s.clip != -1) for (int i = 0; i < 3; ++i) {
        int c = s.clip, f = (int(s.t / 5) / pace + i) * pace;
        if (f >= BossFrames[c]) { if (c == 4) break; f = (f - BossFrames[c]) % BossFrames[1]; c = 1; }
        out[n++] = {P + c, f, false};
    }
    const bool soon = (s.clip == 2 || s.clip == 3) && !s.lost && s.t > 125;
    const int k = s.ball ? !s.fire : s.clip == 3;
    if (in.ball_last >= 0) out[n++] = {in.ball_last / 1000, in.ball_last % 1000, true};
    if (s.ball || soon) for (int i = 0; i < 2; ++i) out[n++] = {P + 5 + k, ((s.ball ? int(s.ball_t / 6) / pace : 0) + i) * pace % BallTurn[k], false};
    return n;
}

// Zomboss bends down, waits, spits and rises when he does so on the lawn. Times are in ticks at normal speed.
enum { NoClip = -1, ClipEnter, ClipIdle, ClipFire, ClipIce, ClipLeave };
constexpr float EnterFrom = 150;                       // his head comes into the picture 2.5 s after he starts to bend
constexpr float BallOut = 150;                         // the ball grows in his mouth, part of his own pictures; this long into the spit it is out and rolls
void Follow(Instance& in, const Guest& g, float walk, bool over) {
    auto& s = in.boss;
    int phase = 0;
    if (s.zombie) {
        if (g.klass(s.zombie) != in.zombie_klass || g.get<i32>(s.zombie + ZombieKind) != Zomboss) s.zombie = 0;
        else {
            phase = g.get<i32>(s.zombie + ZombiePhase);
            const int health = g.get<i32>(s.zombie + ZombieHealth), most = g.get<i32>(s.zombie + ZombieMaxHealth);
            if (most > 0) s.hurt = health <= 0 ? 1 : health >= most ? 0 : 1 - float(health) / float(most);
            if (int(s.hurt * 10) != s.hurt_log) s.hurt_log = int(s.hurt * 10), Log(g.h, Text{} << "pvz: Zomboss has " << i64(health) << " of " << i64(most) << ", the game's meter " << i64(g.get<i32>(in.board + board::MeterWidth)));
            if (g.get<i32>(s.zombie + ZombieIced) > 0) walk = 0;                               // frozen by an Ice-shroom
        }
    }
    s.phase_t += walk;
    if (phase != s.phase) {
        if (in.told < 400 && (phase >= HeadEnter || s.phase >= HeadEnter)) ++in.told, Log(g.h, Text{} << "pvz: Zomboss " << i64(s.phase) << " for " << i64(s.phase_t) << " ticks, now " << i64(phase));
        if (phase == HeadSpit) s.spat = false;
        s.phase = phase;
        s.phase_t = 0;
    }
    const bool down = phase >= HeadIdleBefore && phase <= HeadSpit;
    // beaten: he sinks out of the picture
    if (s.clip != NoClip && s.clip != ClipLeave && (over || phase == PhaseDying)) s.sink += walk;
    if (s.sink > 0) {
        if (0.12f * s.sink * s.sink > 1080) s.clip = NoClip, s.sink = 0;
    } else {
        const float length = s.clip == NoClip ? 0 : float(BossFrames[s.clip]) * 5;             // 12 pictures a second
        s.t += walk;
        if (s.clip == NoClip) {
            if (!over && phase == HeadEnter && s.phase_t >= EnterFrom) s.clip = ClipEnter, s.t = s.phase_t - EnterFrom;
            else if (!over && down) s.clip = ClipEnter, s.t = 0;                               // found him bent down already
        } else if (s.clip == ClipEnter) {
            if (down || phase == HeadLeave) s.t += walk * 2;                                   // the game is ahead: catch up
            if (s.t >= length) s.clip = ClipIdle, s.t = 0;
        } else if (s.clip == ClipIdle) {
            if (phase == HeadSpit && !s.spat) s.clip = g.get<u8>(s.zombie + BossBallIsFire) ? ClipFire : ClipIce, s.t = 0, s.spat = true, s.lost = false;
            else if (!down && phase != HeadEnter) s.clip = ClipLeave, s.t = 0;
            while (s.t >= length) s.t -= length;
        } else if (s.clip == ClipFire || s.clip == ClipIce) {
            if (phase != HeadSpit && !(phase >= HeadIdleBefore && phase <= HeadIdleAfter)) s.t += walk * 2;      // he is off already
            if (s.t >= length) s.clip = ClipIdle, s.t = 0;
        } else if (s.t >= length) s.clip = NoClip;
    }
    // The ball rolls on from where his pictures leave it; gone when an Ice-shroom or a Jalapeno has dealt with the game's own
    const bool there = s.zombie && g.get<u64>(s.zombie + BossBall) != 0;
    if ((s.clip == ClipFire || s.clip == ClipIce) && !s.lost && s.t >= BallOut) s.ball = s.lost = true, s.ball_t = s.t - BallOut, s.fire = s.clip == ClipFire, s.no_ball = 0;      // once a spit
    else if (s.ball) s.ball_t += walk;
    if (there != s.ball_seen) {
        if (in.told < 400) ++in.told, Log(g.h, Text{} << "pvz: Zomboss' ball " << (there ? "made, " : "gone, ") << i64(s.phase_t) << " ticks into " << i64(phase));
        if (!there && s.ball) s.no_ball = 1;
        if (!there && (s.clip == ClipFire || s.clip == ClipIce)) s.lost = true;
        s.ball_seen = there;
    }
    if (s.no_ball && !there && ++s.no_ball > 10) s.ball = false, s.no_ball = 0;
    if (there) s.no_ball = 0;
}

// Swings between -1 and 1, slower towards the ends.
float Swing(i64 t, int period) {
    float u = float(t % period) / float(period) * 2;   // 0..2: there and back
    u = u > 1 ? 2 - u : u;
    return u * u * (3 - 2 * u) * 2 - 1;
}

void Clear(Instance& in) {
    for (Walker& w : in.w) w.on = false;
    in.pending_count = in.known_count = in.fresh_count = 0;
    in.wave = 0;
    in.shown = 0;
    in.next_send = in.walked = 0;
}

// Where a crow's feet stand: two places on the fence.
constexpr float PerchX[][Crows] = {{725, 300}, {683, 400}, {1040, 190}}, PerchY[][Crows] = {{332, 368}, {324, 350}, {322, 322}};

const char* CrowFrame(Instance& in, Crow& c, int step, float px, float py, bool scare) {
    static const char* const fly[] = {"crow_fly1", "crow_fly2", "crow_fly3", "crow_fly4"};
    c.t += step;
    switch (c.state) {
    case Crow::Away:
        if (c.t >= c.wait && !scare) c = {Crow::FlyIn, 0, 0, 0, 0, float(Width + 160), py - 150};
        return nullptr;
    case Crow::FlyIn: {
        c.x -= 4.5f * float(step);
        const float far = (c.x - px) / 300;
        c.y = py - (far > 1 ? 150 : far > 0 ? 150 * far : 0);
        if (c.x <= px) c = {Crow::Land, 0, 0, 0, 0, px, py};
        return fly[c.t / 6 % 4];
    }
    case Crow::Land:
        if (c.t >= 24) c = {Crow::Perch, 0, 500 + int(Random(in, 1400)), 0, 0, px, py};
        return c.t < 8 ? "crow_land1" : c.t < 16 ? "crow_land2" : "crow_land3";
    case Crow::Perch: {
        if (c.t >= c.wait || scare) c = {Crow::TakeOff, 0, 0, 0, 0, px, py};
        c.act_t -= step;
        if (c.act_t <= 0) {                            // stand, blink, caw or peck, in turn
            c.act = c.act ? 0 : 1 + int(Random(in, 4));
            c.act_t = c.act == 0 ? 50 + int(Random(in, 110)) : c.act <= 2 ? 14 : c.act == 3 ? 36 : 60;
        }
        const int left = c.act_t;
        switch (c.act) {
        case 1: case 2: return left > 9 || left < 5 ? "crow_blink1" : "crow_blink2";
        case 3: return "crow_caw1";
        case 4: return left > 48 || left < 12 ? "crow_peck1" : left / 9 % 2 ? "crow_peck2" : "crow_peck3";
        default: return "crow_idle1";
        }
    }
    case Crow::TakeOff:
        if (c.t >= 16) c = {Crow::FlyOut, 0, 0, 0, 0, px, py};
        return c.t < 8 ? "crow_off1" : "crow_off2";
    case Crow::FlyOut:
        c.x -= 5.5f * float(step);
        c.y -= 1.6f * float(step);
        if (c.x < -300 || c.y < -60) c = {Crow::Away, 0, 500 + int(Random(in, 1300)), 0, 0, 0, 0};
        return fly[c.t / 5 % 4];
    }
    return nullptr;
}

} // namespace

static EdenDsmodBool Supports(const char* id) {
    for (int i = 0; i < 16; ++i)
        if (!id || (id[i] & ~0x20) != (Build[i] & ~0x20)) return EDEN_DSMOD_FALSE;
    return EDEN_DSMOD_TRUE;
}

static void* Create(const EdenDsmodHostApi* h, const char*) {
    if (!h || h->abi_version != EDEN_DSMOD_MODULE_ABI_VERSION || h->abi_hash != EDEN_DSMOD_MODULE_ABI_HASH ||
        h->title_id != TitleId || !h->read_memory || !h->publish_i64 || !h->publish_text || !h->log || g_inst.used)
        return nullptr;
    memset(&g_inst, 0, sizeof g_inst);
    g_inst.used = true;
    live_zombies::reset();
    g_inst.rng = 0x2545F4914F6CDD1Dull ^ (h->get_tick(h->userdata) * 0x9E3779B97F4A7C15ull);
    g_inst.boss.clip = NoClip; g_inst.boss_last = g_inst.ball_last = -1;
    for (int i = 0; i < Crows; ++i) g_inst.crow[i].wait = 120 + 500 * i;
    return &g_inst;
}

static void Destroy(void* p) { static_cast<Instance*>(p)->used = false; }

// The state the game is in or going to, and the level chosen last.
struct Coming { u64 state; char name[81]; bool level_state; int area, number, mode; };
static Coming Ahead(const Guest& g, u64 activity) {
    Coming c{};
    const u64 own = g.ptr(activity + ActivityState), manager = own ? g.ptr(own + StateManager) : 0;
    if (!manager) return c;
    constexpr u64 Places[] = {ManagerPending, ManagerTarget, ManagerActive};
    for (const u64 at : Places)
        if (!c.state) c.state = g.ptr(manager + at);
    const u64 name = c.state ? g.ptr(c.state + StateName) : 0;
    int n = name ? g.get<i32>(name + 0x10) : 0;
    unsigned short wide[80];
    if (n < 1 || n > 512) return Coming{};
    const int skip = n > 80 ? n - 80 : 0;              // its end tells
    n -= skip;
    if (!g.read(name + 0x14 + 2 * u64(skip), wide, 2 * size_t(n))) return Coming{};
    for (int i = 0; i < n; ++i) c.name[i] = wide[i] < 127 && wide[i] >= 32 ? char(wide[i]) : '?';
    const auto has = [&](const char* w) {
        for (int i = 0; i < n; ++i) {
            int k = 0;
            while (w[k] && c.name[i + k] == w[k]) ++k;
            if (!w[k]) return true;
        }
        return false;
    };
    c.level_state = has("Gameplay") && !has("Store") && !has("Award") && !has("Garden");
    const u64 service = g.ptr(activity + ActivityService), entry = service ? g.ptr(service + ServiceLevel) : 0;
    c.area = entry ? g.get<i32>(entry + EntryArea) : 0;
    c.number = entry ? g.get<i32>(entry + EntryNumber) : 0;
    c.mode = entry ? g.get<i32>(entry + EntryMode, -1) : -1;
    return c;
}

static void Sample(void* p, const EdenDsmodHostApi* h) {
    Instance& in = *static_cast<Instance*>(p);
    const Guest g{h};
    const i64 now = i64(h->get_tick(h->userdata));
    const auto num = [&](const char* n, i64 v) { h->publish_i64(h->userdata, n, v); };
    const auto str = [&](const char* n, const char* v) { h->publish_text(h->userdata, n, v); };

    // What the kept objects say: the level being played, or about to be
    u64 b = 0;
    int scene = 0;
    Coming coming{};
    bool orphan = false;
    for (int i = 0; i < in.holders;) {
        const auto& o = in.holder[i];
        if (g.klass(o.object) != o.klass) {         // freed since
            in.holder[i] = in.holder[--in.holders];
            continue;
        }
        if (o.kind == Players) {
            const u64 list = g.ptr(o.object + PlayersList), items = list ? g.ptr(list + NetListItems) : 0;
            const i32 at = g.get<i32>(o.object + PlayersActive, -1);
            const u64 who = items && at >= 0 && at < 64 && u64(at) < g.get<u64>(items + ArrayLength) ? g.ptr(items + ArrayData + 8 * u64(at)) : 0;
            in.page.profile = who;
        } else {
            const int s = g.get<i32>(o.object + ActivityScene);
            const u64 c = g.ptr(o.object + ActivityBoard);
            if (!coming.state) coming = Ahead(g, o.object);
            if (s >= LevelIntro && s <= ZombiesWon) {
                orphan |= !c;
                if (c && !b) {
                    const u64 k = g.klass(c);
                    char name[41];
                    if (k != in.board_klass && g.klass_name(k, name) && Same(name, "Board")) in.board_klass = k;
                    if (k && k == in.board_klass) b = c, scene = s;
                }
            }
        }
        ++i;
    }
    // The game may make a new activity at any time: while no level is found, keep looking (at once if one is being played)
    if (orphan && !b && in.retry_at > now + 60) in.retry_at = now + 60;
    if (!b || !in.page.profile || in.head != in.tail) Search(in, g, now);

    static u8 raw[board::End];
    if (b && !g.read(b, raw, sizeof raw)) b = 0;
    const auto field = [&](u64 at) { i32 v; memcpy(&v, raw + at, 4); return v; };
    const int level = b ? field(board::Level) : 0, back = b ? field(board::Background) : 0;
    const int waves = b ? field(board::NumWaves) : 0, wave = b ? field(board::CurrentWave) : 0;
    const int meter = b ? field(board::MeterWidth) : 0;
    const bool paused = b && raw[board::Paused];
    const bool bar = b && scene == Playing && waves > 0 && waves < 1000 && wave >= 0 && wave <= waves && raw[board::ShowProgress];
    u64 entry = 0;
    if (b) memcpy(&entry, raw + board::Entry, 8);
    const int mode = b ? g.get<i32>(entry + EntryMode, -1) : -1;

    if (b != in.board || level != in.level) {
        Clear(in);
        in.board = b;
        in.boss = {};
        in.boss.clip = NoClip;
        in.boss_last = in.ball_last = -1;
        in.level = level;
        in.wave = wave;
        if (b) Log(h, Text{} << "pvz: level " << i64(level) << ", background " << i64(back) << ", waves " << i64(waves) << ", mode " << i64(mode));
        else Log(h, Text{} << "pvz: between levels");
    }
    if (scene == Playing && in.scene == LevelIntro) in.known_count = in.fresh_count = 0;     // the street's zombies made way
    if (b && scene != in.scene) Log(h, Text{} << "pvz: scene " << i64(scene));
    in.scene = scene;

    // A level that is still loading has its scene ready. Once it has been played, the same stay in the game's
    // level state says nothing more: the lawn is being cleared away.
    if (coming.state != in.state) {
        in.state = coming.state;
        Log(h, Text{} << "pvz: state " << coming.name << (coming.level_state ? ", area " : ", no level, area ") << i64(coming.area) << ", level " << i64(coming.number) << ", mode " << i64(coming.mode));
    }
    if (!coming.level_state) in.played = false;
    if (b) in.played = true;
    const bool ahead = !b && !in.played && coming.level_state && coming.area >= 1 && coming.area <= 6;
    const bool on_stage = b || ahead;
    if (ahead != in.ahead) {
        in.ahead = ahead;
        if (ahead) Log(h, Text{} << "pvz: a level is loading");
    }

    // Time stands still while the game is paused.
    i64 step = in.last_tick ? now - in.last_tick : 1;
    in.last_tick = now;
    step = step < 0 || step > 6 ? 1 : step;
    const i64 wall = step;
    // The game's counter stands still in its menus and pop-ups, whatever the pause flag says
    const int count = b ? field(board::MainCounter) : 0;
    in.still = b && scene == Playing && count == in.counter ? in.still + 1 : 0;
    if (paused || (in.still > 15 && !raw[board::LevelComplete])) step = 0;
    in.clock += step;
    const i64 t = in.clock;

    num("pvz.level", on_stage);
    num("pvz.menu", !on_stage);
    const int back_now = ahead ? coming.area - 1 : back;
    const int look = back_now == 1 ? 1 : back_now == 2 ? 2 : back_now == 3 ? 3 : back_now == 4 ? 4 : back_now == 5 ? 5 : 0;
    const bool dark = look == 1 || look == 3 || look == 5;
    str("pvz.bg", on_stage ? Scenes[look] : "under");
    str("pvz.sky", Skies[look]);
    for (int i = 0; i < CloudCount; ++i) {             // drift to the left as in the game, round and round
        const i64 way = Width + CloudWidth[i] + 60;
        num((Text{} << "pvz.cloud" << i64(i)).s, Width - (CloudStart[i] + now * CloudSpeed[i] / 60) % way);
        str((Text{} << "pvz.cloud" << i64(i) << ".src").s, (Text{} << (dark ? "ncloud" : "cloud") << i64(i)).s);
    }
    // The pool's sheen slides to and fro; so do the two sheets of fog, against each other
    num("pvz.pool", look == 2 || look == 3);
    str("pvz.water.src", dark ? "water_night" : "water_day");
    num("pvz.water", i64(90 * Swing(now, 1100)));
    // No fog in the storm of 4-10. A Blover blows it away; it creeps back over the last 2000 of the game's countdown
    const int blow = b ? field(board::FogBlown) : 0;
    const bool gone = blow > 0 && blow < 100000;
    const float want = !gone ? 0 : blow >= 2000 ? 1 : float(blow) / 2000;
    in.blown += (want - in.blown) * 0.05f;
    if (gone != (in.blown_log != 0) && look == 3) {
        in.blown_log = gone;
        Log(h, Text{} << "pvz: fog " << (gone ? "blown away, " : "back, ") << i64(blow) << ", offset " << i64(g.get<float>(b + board::FogOffset)));
    }
    num("pvz.fog", look == 3 && !(mode == 0 && level == 40) && in.blown < 0.99f);
    for (int i = 0; i < 2; ++i)
        num((Text{} << "pvz.fog" << i64(i)).s, i64((i ? -26 : 26) * Swing(now, 1500 + 400 * i) + in.blown * 760));
    num("pvz.beat", now / 264 % 2);                    // keeps the page's unseen animation, and so 60 redraws a second, going

    // Progress, as the game's own meter shows it
    const int per = waves < 10 ? waves : 10;
    // Zomboss's level has no flags: its bar fills with the damage done to him
    const bool boss_level = b && ((mode == 0 && level == 50) || in.boss.zombie || in.boss.hurt > 0);
    int flags = waves >= 10 && !boss_level ? waves / per : 0;
    flags = flags > MaxFlags ? MaxFlags : flags;
    if (bar) {
        float part = meter > 0 ? (meter < 150 ? float(meter) / 150.0f : 1) : 0;
        if (boss_level && (in.boss.zombie || in.boss.hurt > 0)) part = in.boss.hurt;
        in.shown += (part - in.shown) * 0.08f;
        if (wave != in.wave || meter / 30 != in.logged_meter) {
            in.logged_meter = meter / 30;
            Log(h, Text{} << "pvz: wave " << i64(wave) << " of " << i64(waves) << ", meter " << i64(meter) << ", zombies " << i64(in.known_count) << ", counter " << i64(field(board::MainCounter)) << ", clock " << i64(in.clock));
        }
    }
    const int span = BarRight - BarLeft, fill = int(float(span) * in.shown + 0.5f), tip = BarRight - fill;
    num("pvz.bar", bar);
    num("pvz.fill", fill);
    num("pvz.head_x", tip - 52 < 12 ? 12 : tip - 52 > Width - 112 ? Width - 112 : tip - 52);
    for (int i = 0; i < MaxFlags; ++i) {
        const Text n = Text{} << "pvz.flag" << i64(i);
        const bool on = bar && i < flags;
        num((Text{} << n.s << ".on").s, on);
        num((Text{} << n.s << ".x").s, on ? BarRight - span * (i + 1) / flags + (i + 1 == flags ? 6 : -20) : 0);
        num((Text{} << n.s << ".y").s, on && wave >= (i + 1) * per ? -34 : 0);              // raised once its wave has come
    }
    const int number = ahead ? coming.number : level;
    const bool adventure = (ahead ? coming.mode : mode) == 0 && number >= 1 && number <= 50;
    str("pvz.label", (Text{} << "lv" << i64(adventure ? number : 1)).s);
    num("pvz.label_on", on_stage && adventure);
    // The ground under the menu, and further down under the achievements: 460 pixels are 806 of the page's units, a screen 2160
    if (on_stage) in.page.way = 0, in.page.open = false, in.page.scroll = 0;
    else Descend(in, g, wall);
    const float way = float(in.page.way) / float(PageTicks);
    const i64 deep = i64(way * way * (3 - 2 * way) * (2160 + in.page.scroll) * 460.0f / 806.0f + 0.5f);
    const bool under = !on_stage && deep < Height;
    num("pvz.under", under);
    num("pvz.under.y", -deep);
    for (int i = 0; i < 3; ++i) {
        num((Text{} << "pvz.soil" << i64(i) << ".y").s, i * SoilHeight - deep % SoilHeight);
        str((Text{} << "pvz.soil" << i64(i) << ".src").s, deep / SoilHeight + i ? "soil1" : "soil0");
    }
    // What lies there, in its place on the page. Of the achievements only those that never were in sight above
    for (int i = 0; i < DeepCount; ++i) {
        const i64 y = DeepY[i] - deep;
        num((Text{} << "pvz.deep" << i64(i)).s, !on_stage && y < Height && y + DeepH[i] > 0);
        num((Text{} << "pvz.deep" << i64(i) << ".y").s, y);
    }
    int live = 0;
    if (!on_stage) {                                   // the game's own list, one look a tick; until it is found: by name, and what the profile says
        auto& a = in.ach[in.page.check = (in.page.check + 1) % AchCount];
        if (a.object && g.klass(a.object) != a.klass) a.object = 0;
        if (a.object) a.earned = g.get<u8>(a.object + AchEarned) == 1;
        for (const auto& q : in.ach) live += q.object != 0;
        if (live == AchCount && !in.page.told) in.page.told = true, Log(h, Text{} << "pvz: all " << i64(live) << " achievements found, the first is " << i64(in.ach[0].type));
    }
    u8 earned[AchCount] = {};
    if (!on_stage && live < AchCount && in.page.profile) {
        const u64 list = g.ptr(in.page.profile + ProfileEarned);
        if (list && g.get<u64>(list + ArrayLength) >= u64(AchCount)) (void)g.read(list + ArrayData, earned, sizeof earned);
    }
    constexpr int Rows = 10, First = 5;                 // 260 units a row, from 1000 - 220 on
    for (int r = 0; r < Rows; ++r) {
        const i64 from = (deep * 806 / 460 - 780 - 245) / 260;          // the first row not yet all gone
        i64 row = from < First ? First : from;
        row += ((r - row) % Rows + Rows) % Rows;       // a row keeps its widgets
        const i64 y = (780 + 260 * row) * 460 / 806 - 1 - deep;
        num((Text{} << "pvz.ach" << i64(r) << ".y").s, y);
        for (int c = 0; c < 2; ++c) {
            const i64 k = 2 * row + c;
            const bool on = !on_stage && k < AchCount && y < Height && y > -138;
            const int type = !on ? 0 : live == AchCount ? in.ach[k].type : AchOrder[k];
            const bool lit = on && (live == AchCount ? in.ach[k].earned : earned[type] == 1);
            num((Text{} << "pvz.ach" << i64(2 * r + c)).s, on);
            str((Text{} << "pvz.ach" << i64(2 * r + c) << ".icon").s, (Text{} << (lit ? "achon" : "achoff") << i64(type)).s);
            str((Text{} << "pvz.ach" << i64(2 * r + c) << ".text").s, (Text{} << "achtx" << i64(type)).s);
        }
    }

    // The game's counter goes up by two a tick, by more when the player speeds the game up
    const float rate = step ? float(count - in.counter) / (2.0f * float(step)) : 0;
    in.counter = count;
    if (rate > 0.2f && rate < 6) in.pace += (rate - in.pace) * 0.15f;
    in.pace = in.pace < 0.4f ? (in.pace > 0 ? 0.4f : 1) : in.pace > 3 ? 3 : in.pace;
    const float walk = float(step) * in.pace;
    in.walked += walk;

    // Zombies: the lawn's own
    const bool big_wave = bar && wave > in.wave && flags && wave % per == 0;
    in.wave = wave;
    if (b && raw[board::LevelComplete]) in.pending_count = 0;                                // won: the rest stay home
    else if (b && (scene == Playing || scene == LevelIntro)) Watch(in, g, b, look == 3);              // the intro's street shows who will come
    while (in.pending_count && in.walked >= in.next_send && in.walked >= in.pending[0].due) {
        const auto first = in.pending[0];
        Walker* w = nullptr;
        for (Walker& k : in.w)
            if (!k.on && (!w || (k.outfit == first.outfit && w->outfit != first.outfit))) w = &k;       // where one like him walked: the app holds on to a widget's last picture
        // one that was beaten while a crowd held it up doesn't come any more
        const bool alive = in.walked < first.due + 240 || !g.get<u8>(first.zombie + ZombieDead, 1);
        if (alive && !w) break;
        bool out_there[live_zombies::PicCount] = {};
        for (const Walker& k : in.w) if (k.on) out_there[k.outfit] = true;
        const live::i64 his = in.boss.clip == NoClip ? 0 : i64(Width) * 985 * 4 * 4 + (in.boss.ball || in.boss.clip == ClipFire || in.boss.clip == ClipIce ? 1100 * 1095 * 4 * 3 : 0);
        if (alive && live_zombies::crowded(out_there, first.outfit, his)) break;         // he waits until there is room
        --in.pending_count;
        for (int i = 0; i < in.pending_count; ++i) in.pending[i] = in.pending[i + 1];
        if (!alive) continue;
        *w = {true, first.outfit, float(Random(in, u32(WalkTicks[first.outfit]))), float(Width) + Entry - float(FrameLeft[first.outfit]), 0, 0};
        int pics[Slots], lags[Slots], others = 0;
        for (const Walker& k : in.w) if (&k != w && k.on) pics[others] = k.outfit, lags[others++] = int(k.lag);
        w->lag = live_zombies::lag_for(w->outfit == Backup, w->outfit, pics, lags, WalkTicks, others, Random(in, u32(WalkTicks[w->outfit])));
        if (first.outfit == Bungee) w->x = float(int(Random(in, 700))) + 270;
        if (first.outfit == Digger) w->x = -Entry - float(FrameRight[Digger]);       // he comes up behind the plants and walks back, to the right
        in.next_send = in.walked + float(Gap);
    }
    live_zombies::begin(now);
    for (int k = 0; k < OutfitCount; ++k)
        for (live_zombies::clock[k] += walk; live_zombies::clock[k] >= float(WalkTicks[k]);) live_zombies::clock[k] -= float(WalkTicks[k]);
    live_zombies::Walk walkers[Slots];
    int outs = 0;
    for (int i = 0; i < Slots; ++i) {
        Walker& w = in.w[i];
        if (w.on) {
            w.t += walk;
            if (w.outfit != Bungee) w.x -= Speed * walk * PaceOf(w.outfit) * (w.outfit == Digger ? -1.0f : 1.0f);
            w.phase += walk;
            while (w.phase >= float(WalkTicks[w.outfit])) w.phase -= float(WalkTicks[w.outfit]);
            if (w.outfit == Bungee ? w.t > BungeeStay : w.outfit == Digger ? w.x + float(FrameLeft[Digger]) > float(Width) : w.x + float(FrameRight[w.outfit]) < 0) w.on = false;
        }
        const Text n = Text{} << "pvz.z" << i64(i);
        const int body = Body[w.outfit];
        for (w.phase = live_zombies::clock[w.outfit] - w.lag; w.phase < 0;) w.phase += float(WalkTicks[w.outfit]);
        int frame = int(w.phase) * WalkFrames[w.outfit] / WalkTicks[w.outfit];
        if (w.on) {
            walkers[outs] = {w.outfit, w.phase, WalkTicks[w.outfit], w.x};
            frame = live_zombies::show(walkers[outs++], now);
        }
        for (int k = 0; k < OutfitCount; ++k) {
            num((Text{} << n.s << ".o" << i64(k)).s, w.on && w.outfit == k);
            num((Text{} << n.s << ".b" << i64(k)).s, w.on && body == k);
        }
        num((Text{} << n.s << ".x").s, w.on ? i64(w.x) : 2 * Width);        // idle ones wait out of sight
        // the bungee zombie: down from above, a look around, and up again
        const float in_ = w.t / 45, out = (BungeeStay - w.t) / 45, far = 1 - (in_ < out ? in_ : out);
        num((Text{} << n.s << ".y").s, w.on && w.outfit == Bungee ? -30 - (far > 0 ? i64(far * far * 1100) : 0) : 0);
        const bool over = body != w.outfit || w.outfit == Pole;
        (void)over;
        (void)body;
        if (w.on && frame >= 0) {
            namespace Z = live_zombies;
            for (int k = Z::PiecesOf.from[w.outfit]; k < Z::PiecesOf.from[w.outfit + 1]; ++k) {
                if (!Z::piece_on_page(walkers[outs - 1], k, frame, 0)) continue;
                const Text piece = Text{} << n.s << "." << i64(k);
                num(piece.s, 1);
                num((Text{} << piece.s << ".x").s, Z::left(walkers[outs - 1], k, frame));
                num((Text{} << piece.s << ".y").s, Z::top(k, frame) + (w.outfit == Bungee ? -30 - (far > 0 ? i64(far * far * 1100) : 0) : 0));
                str((Text{} << piece.s << ".src").s, (Text{} << "module:" << i64(Z::Of.from[w.outfit]) << "/" << i64(frame)).s);
            }
        }
    }


    // Zomboss and his balls of fire and ice
    if (scene == Playing || scene == ZombiesWon) Follow(in, g, b ? walk : 0, !b || raw[board::LevelComplete]);
    {
        auto& s = in.boss;
        const bool on = b && s.clip != NoClip;
        const int clip = on ? s.clip : ClipIdle, frame = on ? int(s.t / 5) : 0;
        num("pvz.boss", on);
        num("pvz.boss.y", on ? i64(0.12f * s.sink * s.sink) : 0);
        {
            namespace Z = live_zombies;
            const int at = frame < BossFrames[clip] ? frame : BossFrames[clip] - 1, now_at = at / Z::pace_of(walk) * Z::pace_of(walk);
            const int code = on ? Z::show_boss(Z::PartCount + clip, now_at, in.boss_last, now) : in.boss_last = -1;
            num("pvz.boss", on && code >= 0);
            str("pvz.boss.src", Module(code >= 0 ? code : 0).s);
        }
        // off to the left: 540 px a second, behind him
        const int k = s.fire ? 0 : 1;
        const float x = 260 - s.ball_t * 9;
        if (x < -550) s.ball = false;
        const bool ball = b && s.ball;
        num("pvz.ball", ball);
        num("pvz.ball.x", ball ? i64(x) : 2 * Width);
        num("pvz.ball.y", 0);
        {
            namespace Z = live_zombies;
            const int code = ball ? Z::show_boss(Z::PartCount + 5 + k, int(s.ball_t / 6) / Z::pace_of(walk) * Z::pace_of(walk) % BallTurn[k], in.ball_last, now) : in.ball_last = -1;
            num("pvz.ball", ball && code >= 0);
            str("pvz.ball.src", Module(code >= 0 ? code : 0).s);
        }
    }

    {   // Paint ahead
        namespace Z = live_zombies;
        bool wanted[Z::PicCount] = {};
        for (int k = 0; k < OutfitCount; ++k) wanted[k] = in.wanted[k];
        int next[Z::Asks];
        Z::Need needs[12];
        const int need = b ? BossNeeds(in, walk, needs) : 0;
        const int asks = Z::plan(walkers, outs, walk, now, wanted, next, needs, need);
        for (int k = 0; k < Z::Asks; ++k) {
            num((Text{} << "pvz.next" << i64(k) << ".on").s, k < asks);
            str((Text{} << "pvz.next" << i64(k)).s, (Text{} << "module:" << i64(k < asks ? next[k] / 1000 : 0) << "/" << i64(k < asks ? next[k] % 1000 : 0)).s);
        }
        if (now - Z::logged >= 600 && Z::shown) {
            Z::logged = now;
            Log(h, Text{} << "pvz: live: " << i64(Z::painted) << " painted, worst us " << i64(Z::worst) << "; " << i64(Z::shown) << " shown, " << i64(Z::late) << " late");
            Log(h, Text{} << "pvz: live: " << i64(outs) << " out, steps " << i64(Z::step) << " (coarsest " << i64(Z::coarsest) << ", " << i64(Z::coarse_ticks) << " ticks), ahead " << i64(Z::ahead));
        }
    }

    // Decode the pictures of whoever is coming, one more a tick
    constexpr int Prebuilt = OutfitCount;              // only Zomboss still comes as pictures
    if (!in.warm)
        for (int k = Prebuilt; k <= OutfitCount && !in.warm; ++k)
            if (in.wanted[k] && !in.warmed[k]) in.warm = k, in.warm_at = 0;
    num("pvz.warm", in.warm != 0);
    if (in.warm) {                                     // Zomboss: his picture is read bit by bit
        const int at = live_boss::steps();
        num("pvz.warm", at >= 0 && at < live_boss::Steps);
        for (int i = 0; i < 2; ++i) str((Text{} << "pvz.warm" << i64(i)).s, (Text{} << "module:warm/" << i64(at < 0 ? 0 : at)).s);
        if (at < 0 || at >= live_boss::Steps) in.warmed[in.warm] = 1, in.warm = 0, Log(h, Text{} << "pvz: live: Zomboss read, steps " << i64(at));
    }

    // Crows
    if (in.stage != (on_stage ? 1 : 2)) {
        in.stage = on_stage ? 1 : 2;
        {
            u8 some[8];
            bool there = false;                        // in the player's folder, or added to the package
            const char* const places[] = {"user:crow/CrowIdleFrames1.png", "file:art/crow/CrowIdleFrames1.png"};
            for (const char* at : places) there |= h->read_romfs && h->read_romfs(h->userdata, at, 0, some, sizeof some) == sizeof some;
            if (there != in.crows_there) Log(h, Text{} << (there ? "pvz: the player's own crows are here" : "pvz: no crows"));
            in.crows_there = there;
        }
        for (int i = 0; i < Crows; ++i) in.crow[i] = {Crow::Away, 0, 90 + 500 * i, 0, 0, 0, 0};
    }
    for (int i = 0; i < Crows; ++i) {
        const Text n = Text{} << "pvz.crow" << i64(i);
        const bool on_stage_too = on_stage && in.crows_there;        // only if the player has pictures of them
        const char* f = on_stage_too ? CrowFrame(in, in.crow[i], int(step), PerchX[look / 2][i], PerchY[look / 2][i], big_wave || (in.boss.clip == ClipEnter && b)) : nullptr;
        num((Text{} << n.s << ".on").s, f != nullptr);
        num((Text{} << n.s << ".x").s, i64(in.crow[i].x));
        num((Text{} << n.s << ".y").s, i64(in.crow[i].y));
        str((Text{} << n.s << ".src").s, f ? f : "crow_idle1");
    }

    // Under the menu: its plants sway
    for (int i = 0; i < SwayCount; ++i)
        for (int k = 0; k < 2; ++k) {
            const int n = SwayFrames[i];
            str((Text{} << "pvz.sway" << i64(i) << "." << i64(k)).s, (Text{} << "sway" << i64(SwayKind[i]) << "_" << i64((t / 6 + k * n / 2) % n)).s);
        }
}

static void Tick(void*, const EdenDsmodHostApi*) {}

static void Configure(void*, const EdenDsmodHostExtensions* host) { live_zombies::decode = host->decode_astc; }
static EdenDsmodBool OnAction(void*, const char*, int64_t) { return false; }
static EdenDsmodBool LoadImage(void*, const EdenDsmodHostApi* host, const char* key, void* receiver, EdenDsmodImageSink sink) {
    if (live_static::paint(host, key, receiver, sink) || live_boss::load(host, key, receiver, sink)) return true;
    return live_zombies::paint(host, key, receiver, sink, [&](const char* who, const char* what, i64 v) { Log(host, Text{} << "pvz: live: " << who << " " << what << " " << v); });
}
static const EdenDsmodModuleExtensions g_ext = {EDEN_DSMOD_EXT_VERSION, sizeof(EdenDsmodModuleExtensions), EDEN_DSMOD_EXT_HASH, Configure, OnAction, LoadImage};
extern "C" __attribute__((visibility("default"))) const EdenDsmodModuleExtensions* eden_dsmod_get_extensions(uint32_t v, uint64_t hash) {
    return v == EDEN_DSMOD_EXT_VERSION && hash == EDEN_DSMOD_EXT_HASH ? &g_ext : nullptr;
}
constexpr u64 Capabilities = EDEN_DSMOD_CAP_EXTENSIONS;

static const EdenDsmodModuleApi g_api = {
    EDEN_DSMOD_MODULE_ABI_VERSION, sizeof(EdenDsmodModuleApi), 0, EDEN_DSMOD_MODULE_ABI_HASH, TitleId,
    "Plants vs. Zombies: Replanted parade", Capabilities, Supports, Create, Destroy, Sample, Tick};

extern "C" __attribute__((visibility("default"))) const EdenDsmodModuleApi* eden_dsmod_get_module(uint32_t v, uint64_t hash) {
    return v == EDEN_DSMOD_MODULE_ABI_VERSION && hash == EDEN_DSMOD_MODULE_ABI_HASH ? &g_api : nullptr;
}
