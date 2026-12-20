// SPDX-License-Identifier: GPL-3.0-or-later
// The Witcher 3 companion: the live reader on a made-up game in memory. No game data.
#include "w3_reader.h"
#include <cassert>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <map>
#include <vector>

namespace {
using u64 = std::uint64_t;
std::map<u64, std::vector<std::uint8_t>> mem;

std::vector<std::uint8_t>* Block(u64 at, std::size_t n, u64& off) {
    auto it = mem.upper_bound(at);
    if (it == mem.begin())
        return nullptr;
    --it;
    off = at - it->first;
    return off + n <= it->second.size() ? &it->second : nullptr;
}
EdenDsmodBool Mapped(void*, u64 at, u64 n) {
    u64 off;
    return Block(at, n, off) ? EDEN_DSMOD_TRUE : EDEN_DSMOD_FALSE;
}
EdenDsmodBool ReadM(void*, u64 at, void* out, std::size_t n) {
    u64 off;
    auto* b = Block(at, n, off);
    if (!b)
        return EDEN_DSMOD_FALSE;
    std::memcpy(out, b->data() + off, n);
    return EDEN_DSMOD_TRUE;
}
template <typename T>
void Put(u64 at, T v) {
    u64 off;
    auto* b = Block(at, sizeof v, off);
    assert(b);
    std::memcpy(b->data() + off, &v, sizeof v);
}
bool Near(double a, double b) {
    return std::fabs(a - b) < 1e-3;
}

constexpr u64 Main = 0x7a00000000, Game = 0x4200000000, Handle = 0x4200001000,
              World = 0x4200002000, File = 0x4200003000, Name = 0x4200004000,
              Layer = 0x4200005000, Other = 0x4200006000, Player = 0x4200007000,
              Array = 0x4200008000;

void MakeGame() {
    mem.clear();
    mem[Main + w3::off::GameSite] = std::vector<std::uint8_t>(16);
    mem[Main + 0x3e12fe0] = std::vector<std::uint8_t>(8);  // the GOT slot the site names
    mem[Main + 0x4119c90] = std::vector<std::uint8_t>(8);  // the global it points at
    for (u64 b : {Game, Handle, World, File, Name, Layer, Other, Player, Array})
        mem[b] = std::vector<std::uint8_t>(0x1000);
    // adrp x8, <GOT page>; ldr x8, [x8, #0xfe0]; ldr x8, [x8] -- as in the game's code
    Put(Main + w3::off::GameSite, std::uint32_t{0x9001e588});
    Put(Main + w3::off::GameSite + 4, std::uint32_t{0xf947f108});
    Put(Main + w3::off::GameSite + 8, std::uint32_t{0xf9400108});
    Put(Main + 0x3e12fe0, Main + 0x4119c90);
    Put(Main + 0x4119c90, Game);
    Put(Game + w3::off::GameWorld, Handle);
    Put(Handle + w3::off::HandleObject, World);
    Put(World, Main + w3::off::WorldVtable);
    Put(World + w3::off::WorldFile, File);
    Put(File + w3::off::FileWorld, World);
    Put(File + w3::off::FileName, Name);
    std::memcpy(mem[Name].data(), "novigrad.w2w", 13);
    Put(World + w3::off::WorldLayer, Layer);
    Put(Layer, Main + w3::off::LayerVtable);
    // the layer's children: Other, then the player
    Put(Layer + w3::off::FirstChild, Other);
    Put(Other, Main + 0x1234560);
    Put(Other + w3::off::Parent, Layer);
    Put(Other + w3::off::NextSibling, Player);
    Put(Player, Main + w3::off::PlayerVtable);
    Put(Player + w3::off::Parent, Layer);
    // facing east (+x): forward row (1, 0, 0); standing at (100.5, -42.25, 3)
    const float m[16]{0, -1, 0, 0, 1, 0, 0, 0, 0, 0, 1, 0, 100.5f, -42.25f, 3, 1};
    std::memcpy(mem[Player].data() + w3::off::Matrix, m, sizeof m);
    // the world's entity array (begin, end): Other and the player
    Put(World + w3::off::EntitiesBegin, Array);
    Put(World + w3::off::EntitiesEnd, Array + 0x20);
    Put(Array, Other);
    Put(Array + 8, Player);
}

EdenDsmodHostApi Host() {
    EdenDsmodHostApi h{};
    h.main_base = Main;
    h.is_mapped = Mapped;
    h.read_memory = ReadM;
    return h;
}

void ReadsWorldAndPose() {
    MakeGame();
    u64 now = 0;
    w3::Reader r([&] { return now; });
    w3::Pose p;
    assert(r.Read(Host(), p));
    assert(p.world == "novigrad.w2w" && Near(p.x, 100.5) && Near(p.y, -42.25) && Near(p.z, 3));
    assert(Near(p.yaw, 90));
    // facing north-west: forward (-1, 1)/sqrt2 -> 315 degrees
    const float s = std::sqrt(0.5f);
    Put(Player + w3::off::Matrix + 16, -s);
    Put(Player + w3::off::Matrix + 20, s);
    assert(r.Read(Host(), p) && Near(p.yaw, 315));
}

void RefusesOtherCode() {
    MakeGame();
    Put(Main + w3::off::GameSite + 8, std::uint32_t{0xf9400000});
    w3::Reader r([] { return u64{0}; });
    w3::Pose p;
    assert(!r.Read(Host(), p) && std::string(r.Why()) == "code");
}

void LoadingScreensAndTheSearchLimit() {
    MakeGame();
    u64 now = 5000;
    w3::Reader r([&] { return now; });
    w3::Pose p;
    assert(r.Read(Host(), p) && r.Searches() == 1);
    assert(r.Read(Host(), p) && r.Searches() == 1); // cached
    Put(Player, Main + 0x999990);                    // the player object is gone
    assert(!r.Read(Host(), p) && r.Searches() == 2);
    now += 500;
    assert(!r.Read(Host(), p) && r.Searches() == 2); // at most one search a second
    now += 600;
    assert(!r.Read(Host(), p) && r.Searches() == 3);
    Put(Game + w3::off::GameWorld, u64{0});           // no world: loading screen
    now += 2000;
    assert(!r.Read(Host(), p) && std::string(r.Why()) == "world");
}

void FindsThePlayerInTheEntityArray() {
    MakeGame();
    Put(Other + w3::off::NextSibling, u64{0}); // not in the layer's list
    w3::Reader r([] { return u64{0}; });
    w3::Pose p;
    assert(r.Read(Host(), p) && Near(p.x, 100.5));
}
void FindsThePlayerInTheLayerList() {
    MakeGame();
    Put(Array + 8, u64{0}); // not in the entity array
    w3::Reader r([] { return u64{0}; });
    w3::Pose p;
    assert(r.Read(Host(), p) && Near(p.y, -42.25));
}
} // namespace

int main() {
    ReadsWorldAndPose();
    RefusesOtherCode();
    LoadingScreensAndTheSearchLimit();
    FindsThePlayerInTheEntityArray();
    FindsThePlayerInTheLayerList();
    std::puts("w3_reader: all passed");
    return 0;
}
