// SPDX-License-Identifier: GPL-3.0-or-later
// Runs the module against a made-up game: g++ -std=c++20 -O1 -I <mods> fake_game.cpp && ./a
#include <cstdio>
#include <cstring>
#include <map>
#include <set>
#include <string>
#include <vector>
#define memset mod_memset
#define memcpy mod_memcpy
#include "01008C50239BE000.cpp"
#undef memset
#undef memcpy
static const u64 A = 0x2100000000, M = 0x7100000000; static std::vector<u8> mem(24 << 20); static u64 top = 0x100, slotv, slots;
static u64 tick_ = 1; static long reads, worst; static std::map<std::string, i64> I; static std::map<std::string, std::string> T;
static std::vector<std::string> logs; static bool nul;
template <class V> void put(u64 at, V v) { std::memcpy(&mem[at - A], &v, sizeof v); }
static u64 alloc(size_t n) { u64 r = A + top; top += (n + 15) & ~15; return r; }
static std::map<std::string, u64> K;
static u64 klass(const std::string& n) { if (K.count(n)) return K[n]; u64 s = alloc(64), k = alloc(0x140); std::memcpy(&mem[s - A], n.c_str(), n.size() + 1); put(k, k + 8); put(k + 0x10, s); return K[n] = k; }
static u64 obj(const char* n, size_t size = 0x300) { u64 o = alloc(size); put(o, klass(n)); return o; }
static u64 array(const char* n, u64 count) { u64 o = alloc(0x20 + count * 8 + 0x200); put(o, klass(n)); put(o + 0x18, count); return o; }
static int bad; static void expect(bool ok, const char* what) { std::printf("%s %s (tick %llu)\n", ok ? "ok  " : "FAIL", what, (unsigned long long)tick_); bad += !ok; }
constexpr bool Live = true;
int main(int, char** v) {
    EdenDsmodHostApi h{}; h.abi_version = EDEN_DSMOD_MODULE_ABI_VERSION; h.abi_hash = EDEN_DSMOD_MODULE_ABI_HASH; h.title_id = TitleId; h.main_base = M;
    h.get_tick = [](void*) -> decltype(h.get_tick(nullptr)) { return tick_; };
    h.is_mapped = [](void*, u64, u64) -> EdenDsmodBool { return EDEN_DSMOD_TRUE; };
    h.read_memory = [](void*, u64 a, void* o, size_t n) -> EdenDsmodBool { ++reads; if (a == M + AppCoreSlot && n == 8) { std::memcpy(o, &slotv, 8); return EDEN_DSMOD_TRUE; } if (a == M + SelectableSlot && n == 8) { std::memcpy(o, &slots, 8); return EDEN_DSMOD_TRUE; }
        if (a < A || a + n > A + mem.size()) return EDEN_DSMOD_FALSE; std::memcpy(o, &mem[a - A], n); return EDEN_DSMOD_TRUE; };
    h.log = [](void*, u32, const char* m) { logs.push_back(m); std::printf("     [%llu] %s\n", (unsigned long long)tick_, m); };
    h.publish_i64 = [](void*, const char* n, i64 x) { I[n] = x; }; h.publish_text = [](void*, const char* n, const char* x) { if (!x) nul = true; else T[n] = x; };
    // the game: a container with 30,000 other objects, two activities (one never used) and a profile deep inside
    u64 core = klass("AppCore"), st = alloc(64); slotv = core; put(core + 0xB8, st); u64 box = obj("InjectorContainer"); put(st, box);
    u64 dict = obj("Dictionary`2", 0x60), ent = array("Entry[]", 900); put(ent + 0x18, u64(300)); put(box + 0x10, dict); put(dict + 0x18, ent);
    std::vector<u64> all{box}; u64 rnd = 7; auto R = [&](u64 n) { rnd = rnd * 6364136223846793005ull + 1442695040888963407ull; return (rnd >> 33) % n; };
    for (int i = 0; i < 300; ++i) { u64 o = obj("Service", 0x80); put(ent + 0x20 + u64(i) * 24 + 16, o); all.push_back(o); }
    for (int i = 0; i < 30000; ++i) { u64 o = obj(i % 3 ? "Thing" : "Other", 0x80); put(all[1 + R(all.size() - 1)] + 0x10 + 8 * R(13), o); all.push_back(o); }
    u64 a1 = obj("GameplayActivity"), a2 = obj("GameplayActivity"), pr = obj("UserProfile"); put(all[40] + 0x78, a1); put(all[80] + 0x78, a2); put(all[120] + 0x78, pr);
    put(a1 + ActivityScene, 1); put(a2 + ActivityScene, 1);
    const EdenDsmodModuleApi* api = eden_dsmod_get_module(EDEN_DSMOD_MODULE_ABI_VERSION, EDEN_DSMOD_MODULE_ABI_HASH); void* in = api->create(&h, "");
    FILE* f = std::fopen(v[1], "w");
    auto snap = [&](const char* n) { std::fprintf(f, "# %s\n", n); for (auto& [k, x] : I) std::fprintf(f, "%s=%lld\n", k.c_str(), (long long)x); for (auto& [k, x] : T) std::fprintf(f, "%s=%s\n", k.c_str(), x.c_str()); };
    // every tick: a walker starts out of sight, waits out of sight, and never jumps
    std::set<std::string> ready, used; long cold = 0; std::string coldest; i64 lastx[Slots]; int lasto[Slots]; long pops = 0, jumps = 0; for (int i = 0; i < Slots; ++i) lasto[i] = -1;
    auto look = [&] { if (I["pvz.warm"]) for (auto k : {"pvz.warm0", "pvz.warm1"}) ready.insert(T[k]), used.insert(T[k]);
        for (auto& [k, x] : T) if (k.find(".src") != std::string::npos || k == "pvz.bg" || k == "pvz.sky") used.insert(x);
        for (int i = 0; i < Slots; ++i) { std::string n = "pvz.z" + std::to_string(i); i64 x = I[n + ".x"]; int o = -1; for (int k = 0; k < OutfitCount; ++k) if (I[n + ".o" + std::to_string(k)]) o = k;
        if (o >= 0 && x + FrameLeft[o] < Width) for (int q = 0; q < 2; ++q) { std::string t = T[n + (q ? ".src2" : ".src")]; if (q && Body[o] == o && o != Pole) continue; if (!Live && t.rfind("z_plain_", 0) && !ready.count(t)) ++cold, coldest = t; }
        if (o == Bungee) { if (lasto[i] < 0 && I[n + ".y"] > -971) ++pops; if (lasto[i] == o && x != lastx[i]) ++jumps; lasto[i] = o; lastx[i] = x; continue; }
        if (o == Digger) { if (lasto[i] < 0 && x + FrameRight[o] > -100) ++pops; if (lasto[i] == o && (x < lastx[i] || x - lastx[i] > 9)) ++jumps; lasto[i] = o; lastx[i] = x; continue; }
        if (o < 0 ? x < Width + 1020 : lasto[i] < 0 && x + FrameLeft[o] < Width + 100) ++pops; if (o >= 0 && lasto[i] == o && (x > lastx[i] || lastx[i] - x > 9)) ++jumps; lasto[i] = o; lastx[i] = x; } };
    // the app's worker: what is asked for is there two ticks later; who is on the page has every piece of him in one frame
    std::map<std::string, u64> asked; long bare = 0, mixed = 0, painted = 0, giants = 0, early = 0;
    auto app = [&] { namespace Z = live_zombies; for (auto it = asked.begin(); it != asked.end();) if (it->second + 2 <= tick_) { int k = std::stoi(it->first.substr(7)), f = std::stoi(it->first.substr(it->first.find('/') + 1)); Z::landed[Z::first_of(k) + f] = i64(tick_); if (k < Z::PartCount) Z::rig_state[Z::Parts[k].pic] = 1; else { ++giants; if (live_boss::ready < live_boss::Steps && !early++) std::printf("     first %s at %llu, %d read\n", it->first.c_str(), (unsigned long long)tick_, live_boss::ready); } ++painted; it = asked.erase(it); } else ++it;
        for (int i = 0; i < Z::Asks; ++i) { std::string n = "pvz.next" + std::to_string(i); if (I[n + ".on"]) { int k = std::stoi(T[n].substr(7)), f = std::stoi(T[n].substr(T[n].find('/') + 1)); if (!Z::have(Z::first_of(k) + f, i64(tick_) + 1)) asked.emplace(T[n], tick_); } }
        if (I["pvz.warm"] && tick_ % 3 == 0) { int n = std::stoi(T["pvz.warm0"].substr(12)); if (n == live_boss::ready) ++live_boss::ready; }
        for (auto n : {"pvz.boss.src", "pvz.ball.src"}) if (std::string t = T[n]; t.rfind("module:", 0) == 0) { static const char* of[] = {"boss_enter_", "boss_idle_", "boss_fire_", "boss_ice_", "boss_leave_", "ballfire_", "ballice_"}; int k = std::stoi(t.substr(7)); if (k >= Z::PartCount) T[n] = of[k - Z::PartCount] + t.substr(t.find('/') + 1); }
        for (int i = 0; i < Slots; ++i) { std::string n = "pvz.z" + std::to_string(i); int o = -1; for (int k = 0; k < OutfitCount; ++k) if (I[n + ".o" + std::to_string(k)]) o = k; std::set<std::string> fr; int pieces = 0; for (int k = 0; k < Z::PieceCount; ++k) { std::string q = n + "." + std::to_string(k); if (I.count(q) && I[q]) { ++pieces; std::string t = T[q + ".src"]; fr.insert(t.substr(t.find('/'))); if (o != Z::Pieces[k].pic) ++mixed; } } if (fr.size() > 1) ++mixed; if (o >= 0 && !pieces && o != Bungee && I[n + ".x"] + FrameLeft[o] < Width - 420 && I[n + ".x"] + FrameRight[o] > 420) { if (bare++ < 10) std::printf("     unseen: %s at %lld, slot %d, tick %llu, step %d waiting %d\n", Outfits[o], (long long)I[n + ".x"], i, (unsigned long long)tick_, live_zombies::step, live_zombies::waiting); } } };
    auto seen = [&] { for (int i = 0; i < Slots; ++i) for (int o = 0; o < OutfitCount; ++o) { std::string n = "pvz.z" + std::to_string(i); if (I[n + ".o" + std::to_string(o)] && I[n + ".x"] + FrameLeft[o] < Width) return true; } return false; };
    float cnt = 0, speed = 1; u64 bb = 0;
    auto run = [&](int n) { while (n--) { ++tick_; if (bb) { u8 ps = mem[bb + board::Paused - A]; if (!ps) cnt += 2 * speed; put(bb + board::MainCounter, int(cnt)); } long r = reads; I.clear(); T.clear(); api->sample(in, &h); look();
        app();
        worst = std::max(worst, reads - r); } };
    auto walking = [&](int o) { for (int i = 0; i < Slots; ++i) if (I["pvz.z" + std::to_string(i) + ".o" + std::to_string(o)]) return true; return false; };
    auto any = [&] { for (int o = 0; o < OutfitCount; ++o) if (walking(o)) return true; return false; };
    run(1500); expect(I["pvz.menu"] && !I["pvz.level"] && T["pvz.bg"] == "under", "menu shows the ground beneath"); expect(!I.count("pvz.next_on") && !T.count("pvz.card"), "and no card"); expect(!any(), "no zombies at the menu"); snap("under");
    {   // the achievements page: found through the menu's own button, opened, scrolled, closed, and gone with the menu
        expect(I["pvz.under"] && !I["pvz.under.y"] && !I["pvz.soil0.y"] && T["pvz.soil0.src"] == "soil0", "at rest under the lawn");
        u64 page = obj("AchievementsUI"), view = obj("ScrollRect"); put(page + NativeObject, u64(0x5000)); put(page + PageScroll, view);
        u64 sk = klass("Selectable"), sst = alloc(64), arr = array("Selectable[]", 40); slots = sk; put(sk + 0xB8, sst); put(sst, arr); put(sst + 8, 20);
        for (int i = 0; i < 20; ++i) { u64 bt = obj(i % 2 ? "Button" : "Slider"); put(arr + 0x20 + 8 * i, bt); if (i % 2 == 0) { put(bt + 0x100, u64(0x3f800000)); continue; }
            u64 ev = obj("ButtonClickedEvent"), gr = obj("PersistentCallGroup"), li = obj("List`1"), it = array("PersistentCall[]", 4), ca = obj("PersistentCall"); put(bt + 0x100, ev); put(ev + 0x18, gr); put(gr + 0x10, li); put(li + 0x10, it); put(it + 0x20, ca); put(ca + 0x10, i == 17 ? page : obj("OtherUI")); }
        run(700); bool found = false; for (auto& l : logs) found |= l.find("achievements page found") != std::string::npos; expect(found, "the achievements page is found"); expect(!I["pvz.under.y"], "nothing moves while it is closed");
        auto deep = [&] { return -I["pvz.under.y"]; }; auto whole = [&] { bool ok = I["pvz.soil0.y"] <= 0 && I["pvz.soil2.y"] + SoilHeight >= Height; for (int i = 0; i < 3; ++i) ok &= I["pvz.soil" + std::to_string(i) + ".y"] == i * SoilHeight - deep() % SoilHeight && T["pvz.soil" + std::to_string(i) + ".src"] == (deep() / SoilHeight + i ? "soil1" : "soil0"); return ok; };
        put(page + PageOpen, u8(1)); bool down = true, ok = true; i64 was = 0, most = 0; for (int i = 0; i < 90; ++i) { run(1); down &= deep() >= was; most = std::max(most, deep() - was); was = deep(); ok &= whole(); if (i == 27) snap("achopening"); }
        expect(down && most < 45, "slides down smoothly"); expect(deep() == 1233 && !I["pvz.under"], "one screen down: the lawn is gone");
        for (float y = 0; y < 41000; y += 37) { put(view + ScrollAt, y); run(1); ok &= whole() && deep() == i64((2160 + y) * 460 / 806 + 0.5f); } expect(ok, "the soil follows the page without a gap"); snap("achdeep");
        // the achievements: each where the page has it, first by name and the profile, then as the game lists them
        auto shown = [&](int k) { for (int i = 0; i < 20; ++i) if (I["pvz.ach" + std::to_string(i)] && T["pvz.ach" + std::to_string(i) + ".text"] == "achtx" + std::to_string(k)) return i; return -1; };
        put(view + ScrollAt, 0.0f); run(1); int s8 = shown(AchOrder[10]), s9 = shown(AchOrder[11]); expect(s8 >= 0 && s8 % 2 == 0 && s9 == s8 + 1 && shown(AchOrder[9]) < 0, "the sixth row goes across both screens");
        expect(s8 >= 0 && std::abs(I["pvz.ach" + std::to_string(s8 / 2) + ".y"] - i64((2300 - 2380) * 460 / 806)) <= 2, "at the page's own height"); snap("achtop");
        bool each = true; std::set<int> all_seen; for (float y = 0; y < 5000; y += 40) { put(view + ScrollAt, y); run(1); for (int k = 10; k < AchCount; ++k) { i64 at = i64((1000 + 260 * (k / 2) - 2380 - y) * 460 / 806); int w = shown(AchOrder[k]); if (at > -110 && at < Height - 3) { each &= w >= 0 && w % 2 == k % 2 && std::abs(I["pvz.ach" + std::to_string(w / 2) + ".y"] - at) <= 3; all_seen.insert(k); } } }
        expect(each && all_seen.size() == AchCount - 10, "every other achievement comes by, in its place");
        u64 er = array("Boolean[]", 64); put(pr + ProfileEarned, er); put(er + 0x20 + AchOrder[12], u8(1)); u64 pc0 = obj("ProfileDataContainer"), pl0 = obj("List`1"), pa0 = array("UserProfile[]", 4); put(all[150] + 0x70, pc0); put(pc0 + 0x18, pl0); put(pl0 + 0x10, pa0); put(pa0 + 0x20, pr);
        put(view + ScrollAt, 100.0f); run(1500); int e = shown(AchOrder[12]), n = shown(AchOrder[13]); expect(e >= 0 && T["pvz.ach" + std::to_string(e) + ".icon"].rfind("achon", 0) == 0 && T["pvz.ach" + std::to_string(n) + ".icon"].rfind("achoff", 0) == 0, "an earned one is lit, the next is not"); snap("achlist");
        for (int i = 0; i < AchCount; ++i) { u64 en = obj("AchievementEntryModel"), da = obj("AchievementEntryData"); put(en + AchData, da); put(da + AchType, (i + 5) % AchCount); put(en + AchIndex, i); put(en + AchEarned, u8(i == 13)); put(all[200 + i] + 0x70, en); }
        run(1500); e = shown((13 + 5) % AchCount); n = shown((12 + 5) % AchCount); expect(e % 2 == 1 && n == e - 1 && T["pvz.ach" + std::to_string(e) + ".icon"].rfind("achon", 0) == 0 && T["pvz.ach" + std::to_string(n) + ".icon"].rfind("achoff", 0) == 0, "then as the game itself lists them");
        for (auto [y, nm] : {std::pair{4700.f, "deep8"}, {20500.f, "deep29"}, {27000.f, "deep38"}, {41782.f, "deepchina"}}) { put(view + ScrollAt, y); run(1); int c = 0; for (int i = 0; i < DeepCount; ++i) c += I["pvz.deep" + std::to_string(i)] != 0; expect(c == 1, "one find in sight"); snap(nm); }
        put(view + ScrollAt, -80.0f); run(1); expect(deep() == 1233, "pulled past its top, the page stays put"); put(view + ScrollAt, 0.0f);
        put(page + PageOpen, u8(0)); run(90); expect(!deep() && I["pvz.under"], "closed: back under the lawn");
        put(page + PageOpen, u8(1)); run(90); put(page + NativeObject, u64(0)); run(90); expect(!deep() && I["pvz.under"], "gone with the menu"); put(sst + 8, 0); }
    u64 b = obj("Board", 0x400), da = obj("DataArray`1", 0x60), li = array("Zombie[]", 64), le = obj("LevelEntryData"); bb = b; put(b + board::Zombies, da); put(da + ListItems, li); put(b + board::Entry, le);
    put(b + board::Level, 6); put(b + board::NumWaves, 10); put(a2 + ActivityBoard, b); put(a2 + ActivityScene, 2);
    int zn = 0; std::vector<u64> zs; auto zombie = [&](int kind, int wave) { u64 z = obj("Zombie", 0x300); put(z + ZombieX, 740.0f); put(z + ZombieKind, kind); put(z + ZombieWave, wave); put(li + 0x20 + 8 * zn++, z); zs.push_back(z); };
    zombie(2, -2); run(5); expect(I["pvz.level"] && T["pvz.bg"] == "day" && T["pvz.label"] == "lv6" && I["pvz.label_on"], "level found at once, says 1-6"); run(200); expect(!any() && !I["pvz.bar"], "street zombies of the intro don't walk"); snap("intro");
    put(a2 + ActivityScene, 3); put(b + board::ShowProgress, u8(1)); run(300); expect(!any(), "quiet before the first zombie"); expect(I["pvz.bar"] && I["pvz.fill"] < 5, "empty bar");
    zombie(2, 0); put(b + board::CurrentWave, 1); put(b + board::MeterWidth, 30); run(200); expect(walking(Cone), "a cone zombie on the lawn walks past"); expect(I["pvz.fill"] > 220 && I["pvz.fill"] < 250, "bar at a fifth"); run(120); snap("cone");
    put(b + board::Paused, u8(1)); run(3); auto x = I["pvz.z0.x"]; run(200); expect(I["pvz.z0.x"] == x, "pause freezes it"); put(b + board::Paused, u8(0));
    zombie(3, 3); run(330); expect(walking(Pole), "a pole vaulter follows"); snap("pole"); run(170);
    put(zs[1] + ZombieDead, u8(1)); run(30); put(zs[1] + ZombieDead, u8(0)); put(zs[1] + ZombieKind, 4); run(400); expect(walking(Bucket), "a reused zombie object counts as a new one");
    run(1500); zombie(1, 5); run(3); put(zs.back() + ZombieKind, 0); { bool flag = false; for (int i = 0; i < 900; ++i) { run(1); flag |= walking(Flag); } expect(!flag, "a zombie seen half set up walks as what it becomes"); }
    { const int want[] = {Plain, Flag, Cone, Pole, Bucket, Paper, Door, Football, Disco, Backup, Shades, Snorkel, Zamboni, Bobsled, Dolphin, Jack, Balloon, Digger, Pogo, Yeti, Bungee, Ladder, Catapult, Garg, Imp, Redeye}; const int kinds[] = {0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15, 16, 17, 18, 19, 20, 21, 22, 23, 24, 32}; const char* nm[] = {"normal", "flag", "cone", "pole", "bucket", "paper", "door", "football", "disco", "backup dancer", "pool", "snorkel", "Zomboni", "bobsled", "dolphin rider", "jack-in-the-box", "balloon", "digger", "pogo", "yeti", "bungee", "ladder", "catapult", "Gargantuar", "Imp", "red-eyed Gargantuar"};
      for (int k = 0; k < 26; ++k) { if (zn > 50) zn = 0; speed = k % 2 ? 2 : 1; run(1900); zombie(kinds[k], 6); put(zs.back() + ZombieX, 871.0f); run(60); bool early = any();  put(zs.back() + ZombieX, 745.0f); run(130);
        bool ok = walking(want[k]); for (int o = 0; o < OutfitCount; ++o) if (o != want[k] && walking(o)) ok = false; expect(ok && !early, nm[k]); if (kinds[k] == 23) { run(speed > 1 ? 150 : 300); snap("garg"); } if (kinds[k] == 20) { run(40); snap("bungee"); } } speed = 1; run(1900); }
    auto cross = [&](float v) { speed = v; run(300); zombie(0, 6); run(150); int n = 0; while (any() && n < 4000) { run(1); ++n; } return n; };
    { int slow = cross(1), fast = cross(2); speed = 1; run(300); std::printf("     crossing: %d ticks, %d at 2x\n", slow, fast); expect(fast > slow * 2 / 5 && fast < slow * 3 / 5, "keeps up at 2x speed"); }
    auto wait = [&](float v) { speed = v; run(1900); zombie(0, 6); int n = 0; while (!seen() && n < 2000) { run(1); ++n; } return n; };
    { int s1 = wait(1), s15 = wait(1.5f), s2 = wait(2); std::printf("     out of the bush to on screen: %.1f s, %.1f s at 1.5x, %.1f s at 2x\n", s1 / 60.0, s15 / 60.0, s2 / 60.0); expect(s1 > 150 && s1 < 270 && s2 > s1 * 2 / 5 && s2 < s1 * 3 / 5 + 10, "a few seconds behind the top screen"); }
    { bool all = true; for (int i = 0; i < 400; ++i) { const float v[] = {1, 1.5f, 2, 0.5f}; speed = v[R(4)]; if (R(6) == 0) zombie(R(12) ? int(R(25)) : 32, 7); if (zn > 60) zn = 0; run(int(R(120))); } speed = 1; run(6000); all = !any(); expect(all, "400 random speed changes: everyone still leaves"); expect(!jumps, "nobody ever jumps"); }
    { zombie(0, 7); run(400); expect(any(), "one is walking"); const float c = speed; speed = 0; run(40); auto p0 = I["pvz.z0.x"], f0 = I["pvz.z1.x"]; run(300); expect(I["pvz.z0.x"] == p0 && I["pvz.z1.x"] == f0 && any(), "a stopped game stops the parade"); speed = c; run(2200); expect(!any(), "and it goes on again"); }
    put(b + board::CurrentWave, 10); put(b + board::MeterWidth, 150); zombie(1, 9); zombie(0, 9); zombie(0, 9); run(400); expect(I["pvz.flag0.y"] == -34, "flag goes up"); run(300); bool fl = walking(Flag); expect(fl, "the flag zombie comes"); snap("wave");
    run(6000); expect(!any(), "all gone once they have passed");
    zn = 0; for (int i = 0; i < 40; ++i) zombie(i % 25, 9); run(3000); expect(any(), "a crowd"); put(b + board::LevelComplete, u8(1)); run(2200); expect(!any(), "nobody new once the level is won"); put(b + board::LevelComplete, u8(0));
    { for (int i = 0; i < 64; ++i) put(li + 0x20 + 8 * i, u64(0)); zn = 0; put(b + board::Background, 4); run(700); expect(T["pvz.bg"] == "roof" && T["pvz.sky"] == "sky_day" && T["pvz.cloud0.src"] == "cloud0", "the roof"); zombie(22, 3); run(650); snap("roof"); run(1800);
      put(b + board::Background, 5); run(5); expect(T["pvz.bg"] == "roofnight" && T["pvz.sky"] == "sky_roof" && T["pvz.cloud0.src"] == "ncloud0", "the roof at night"); { auto c = I["pvz.cloud0"]; run(60); expect(I["pvz.cloud0"] < c || c < -500, "clouds drift to the left"); }
      run(2000); expect(!any(), "the roof is empty again"); for (int i = 0; i < 64; ++i) put(li + 0x20 + 8 * i, u64(0)); zn = 0; put(a2 + ActivityScene, 2); zombie(25, 0); u64 z = zs.back(); put(z + ZombieX, 0.0f); put(z + ZombiePhase, 78); run(60); put(a2 + ActivityScene, 3); run(3); zombie(25, 0); z = zs.back(); put(z + ZombieX, 0.0f); put(z + ZombiePhase, 79); run(900);
      auto clip = [&] { return I["pvz.boss"] ? T["pvz.boss.src"].substr(5, T["pvz.boss.src"].rfind('_') - 5) : std::string("-"); }; auto phase = [&](int p, int n) { put(z + ZombiePhase, p); run(n); };
      expect(!any() && clip() == "-", "Zomboss doesn't stroll about, and isn't there while he stands");
      { put(z + ZombieMaxHealth, 40000); put(z + ZombieHealth, 40000); put(b + board::MeterWidth, 0); run(300); bool flag = false; for (int i = 0; i < MaxFlags; ++i) flag |= I["pvz.flag" + std::to_string(i) + ".on"] != 0; expect(I["pvz.bar"] && !flag, "no flags on his bar"); expect(I["pvz.fill"] < 10, "his bar starts empty");
        i64 f0 = I["pvz.fill"]; bool up = true; for (int hp = 40000; hp >= 20000; hp -= 500) { put(z + ZombieHealth, hp); run(5); up &= I["pvz.fill"] >= f0; f0 = I["pvz.fill"]; } run(200); expect(up && I["pvz.fill"] > 575 && I["pvz.fill"] < 597, "half his health, half the bar"); snap("bosshurt"); }
      bool smooth = true; std::string was; int wasn = 0; auto step = [&](int n) { while (n--) { run(1); std::string c = clip(); int f = I["pvz.boss"] ? std::stoi(T["pvz.boss.src"].substr(T["pvz.boss.src"].rfind('_') + 1)) : 0; if (c == was && c != "idle" && c != "-" && (f < wasn || f > wasn + 4)) smooth = false; was = c; wasn = f; } };
      for (int fire = 1; fire >= 0; --fire) { put(z + BossBallIsFire, u8(fire)); std::string n = fire ? "fire: " : "ice: ";
        put(z + ZombiePhase, 86); step(60); expect(clip() == "-", (n + "he only starts to bend").c_str()); step(100); expect(clip() == "enter", (n + "his head comes in").c_str()); step(120); put(z + ZombiePhase, 87); step(60); expect(clip() == "idle", (n + "waits, bent down").c_str()); if (fire) snap("bossidle");
        put(z + ZombiePhase, 89); step(20); expect(clip() == (fire ? "fire" : "ice"), (n + "spits").c_str()); step(60); expect(!I["pvz.ball"], (n + "not yet").c_str()); put(z + BossBall, b); step(60); expect(!I["pvz.ball"] && clip() == (fire ? "fire" : "ice"), (n + "it grows in his mouth").c_str()); snap(fire ? "growfire" : "growice"); step(12); expect(I["pvz.ball.x"] > 200, (n + "it leaves where it grew").c_str()); step(8); expect(I["pvz.ball"] && T["pvz.ball.src"].rfind(fire ? "ballfire_" : "ballice_", 0) == 0, (n + "a ball").c_str()); step(40); snap(fire ? "bossfire" : "bossice");
        i64 x = I["pvz.ball.x"]; bool left = true; for (int i = 0; i < 30; ++i) { step(1); left &= I["pvz.ball"] && I["pvz.ball.x"] <= x; x = I["pvz.ball.x"]; } expect(left && x < 200, (n + "rolls to the left").c_str()); put(z + ZombiePhase, 88); step(180); expect(clip() == "idle" && !I["pvz.ball"], (n + "off the picture, he waits").c_str()); put(z + BossBall, u64(0));
        put(z + ZombiePhase, 90); step(30); expect(clip() == "leave", (n + "he rises").c_str()); step(60); expect(clip() == "-", (n + "and is gone").c_str()); put(z + ZombiePhase, 79); step(300); }
      expect(smooth, "his pictures come in order");
      { put(z + ZombiePhase, 86); step(200); put(z + ZombieIced, 300); auto p0 = T["pvz.boss.src"]; step(100); expect(T["pvz.boss.src"] == p0 && clip() == "enter", "frozen, he holds still"); put(z + ZombieIced, 0); step(120); put(z + ZombiePhase, 87); step(30); put(z + ZombiePhase, 89); step(70); put(z + BossBall, b); step(100); expect(I["pvz.ball"], "a ball again"); put(z + BossBall, u64(0)); step(15); expect(!I["pvz.ball"], "a ball dealt with is gone"); put(z + ZombiePhase, 88); step(150); put(z + ZombiePhase, 89); step(80); put(z + BossBall, b); step(30); put(z + BossBall, u64(0)); step(80); expect(!I["pvz.ball"], "one dealt with in his mouth never comes out"); put(z + ZombiePhase, 90); step(200); expect(clip() == "-", "he still rises"); }
      { speed = 2; run(60); put(z + ZombiePhase, 86); int n = 0; while (clip() == "-" && n < 400) step(1), ++n; expect(n > 65 && n < 90, "twice as fast at 2x"); speed = 1; put(z + ZombiePhase, 90); run(400); expect(clip() == "-", "bends and rises at once: no trouble"); }
      { put(z + ZombiePhase, 86); run(300); put(z + ZombiePhase, 87); run(60); put(z + ZombiePhase, 89); run(170); expect(I["pvz.ball"], "a ball comes even if the game's own goes unseen"); put(z + ZombiePhase, 88); run(300); zombie(8, 0); run(560); snap("bossmore"); expect(any() && clip() == "idle", "others come out while he is down"); }
      put(z + ZombiePhase, 1); run(10); i64 y0 = I["pvz.boss.y"]; run(40); expect(I["pvz.boss.y"] > y0 + 50, "beaten, he goes down"); put(z + ZombieHealth, 0); run(300); expect(I["pvz.fill"] > 1160, "beaten, the bar is full"); put(z + ZombieKind, 0); run(60); expect(I["pvz.fill"] > 1160, "and stays full"); put(b + board::LevelComplete, u8(1)); run(2500); expect(!any() && clip() == "-", "and all is quiet"); put(b + board::LevelComplete, u8(0)); }
    { for (int i = 0; i < 64; ++i) put(li + 0x20 + 8 * i, u64(0)); zn = 0; put(b + board::Background, 2); run(5); expect(T["pvz.bg"] == "pool" && I["pvz.pool"] && T["pvz.water.src"] == "water_day" && !I["pvz.fog"], "the pool, no fog"); zombie(11, 3); run(600); snap("pool");
      put(b + board::Background, 3); run(5); expect(T["pvz.bg"] == "fog" && I["pvz.fog"] && T["pvz.water.src"] == "water_night", "fog over the pool"); expect(I["pvz.fog0"] < 60 && I["pvz.fog1"] < 60, "both sheets in place"); run(1800); zombie(16, 3); zombie(0, 3); run(1240); snap("fog"); run(1500);
      { auto until = [&](int kind) { run(2500); if (zn > 50) zn = 0; zombie(kind, 3); int n = 0; while (!seen() && n < 3000) { run(1); ++n; } return n; };
        int slow = until(0), ball = until(7); put(b + board::Background, 2); int clear = until(0), clearball = until(7); put(b + board::Background, 3);
        std::printf("     fog adds %.1f s, %.1f s for a football zombie\n", (slow - clear) / 60.0, (ball - clearball) / 60.0);
        expect(slow - clear > 470 && slow - clear < 490, "in the fog they come eight seconds later"); expect(ball - clearball > 255 && ball - clearball < 280, "fast ones a little sooner");
        run(2500); zombie(0, 3); run(60); zombie(7, 3); int first = -1; for (int i = 0; i < 1500 && first < 0; ++i) { run(1); if (walking(Football)) first = Football; else if (walking(Plain)) first = Plain; } expect(first == Football, "a fast one overtakes in the fog"); run(700); expect(walking(Plain), "and the other still comes"); run(1500);
        auto where = [&](int o) { for (int i = 0; i < Slots; ++i) if (I["pvz.z" + std::to_string(i) + ".o" + std::to_string(o)]) return I["pvz.z" + std::to_string(i) + ".x"]; return i64(-9999); };
        run(2500); zombie(17, 3); zombie(0, 3); int k = 0; while (!walking(Digger) && k++ < 2000) run(1); const i64 from = where(Digger); run(500); const i64 mid = where(Digger); snap("digger"); expect(from + FrameRight[Digger] < 0 && mid > from + 300, "the digger comes in from the left"); expect(walking(Plain), "while others walk against him");
        run(150); i64 end = mid; k = 0; while (walking(Digger) && k++ < 4000) { end = where(Digger); run(1); } expect(k < 4000 && end + FrameLeft[Digger] > Width - 10, "and leaves on the right"); run(2000); expect(!any(), "both gone"); }
      put(b + board::FogBlown, 4000); run(200); expect(!I["pvz.fog"], "a Blover clears it"); i64 last = 9999; bool back = true; for (int c = 2000; c >= 0; c -= 20) { put(b + board::FogBlown, c); run(10); if (I["pvz.fog"]) { back &= I["pvz.fog0"] < last + 60; last = I["pvz.fog0"]; } } run(120); expect(I["pvz.fog"] && back && I["pvz.fog0"] < 60, "and it creeps back");
      int lv = 40; put(b + board::Level, lv); run(5); expect(!I["pvz.fog"], "no fog in the storm of 4-10"); put(b + board::Level, 21); run(5); expect(I["pvz.fog"], "but in the others"); }
    put(b + board::Background, 2); put(a2 + ActivityBoard, u64(0)); put(a2 + ActivityScene, 1); run(10); expect(I["pvz.menu"] && I["pvz.under"] && !any(), "back at the menu: under");
    {   // the way into a level: the game turns to its level state, loads (Unity marks every object meanwhile), and only then makes the board
        auto text = [&](const char* t) { u64 o = obj("String", 0x120); int n = int(std::strlen(t)); put(o + 0x10, n); for (int i = 0; i < n; ++i) put(o + 0x14 + 2 * i, (unsigned short)t[i]); return o; };
        u64 own = obj("TreeState"), front = obj("TreeState"), store = obj("TreeState"), mgr = obj("TreeStateManager"), svc = obj("GameplayService"), lv = obj("LevelEntryData");
        put(own + 0x50, text("StateRoot.GameBoot.MainGamePreloadWait.MainGame.Gameplay.GameplayActivity")); put(front + 0x50, text("StateRoot.GameBoot.MainGamePreloadWait.MainGame.Frontend")); put(store + 0x50, text("StateRoot.GameBoot.MainGamePreloadWait.MainGame.Gameplay.Store"));
        put(own + 0x48, mgr); put(a2 + 0x40, own); put(a2 + 0x88, svc); put(svc + 0x48, lv); put(mgr + 0x20, front); put(mgr + 0x48, front); put(lv + 0x38, 34); put(lv + 0x3c, 4);
        auto mark = [&](bool on) { for (u64 o : {a1, a2, b, own, front, mgr, svc, lv, core}) if (o != core) { u64 k; std::memcpy(&k, &mem[o - A], 8); put(o, on ? k | 1 : k & ~u64(1)); } for (u64 o : all) { u64 k; std::memcpy(&k, &mem[o - A], 8); put(o, on ? k | 1 : k & ~u64(1)); } };
        run(1500); expect(I["pvz.menu"] && I["pvz.under"], "a level chosen last changes nothing at the menu");
        mark(true); run(20); mark(false); size_t told = logs.size(); put(b + board::Level, 6); put(a2 + ActivityScene, 2); put(a2 + ActivityBoard, b); run(1); expect(I["pvz.level"] && T["pvz.label"] == "lv6", "after the game's clear-out the level shows in the same tick");
        mark(true); run(20); expect(I["pvz.level"], "and stays through a clear-out"); mark(false); bool again = false; for (size_t i = told; i < logs.size(); ++i) again |= logs[i].find("activity at") != std::string::npos; expect(!again, "nothing had to be found again");
        put(a2 + ActivityBoard, u64(0)); put(a2 + ActivityScene, 1); run(5); expect(I["pvz.menu"], "and back");
        put(mgr + 0x48, own); run(1); expect(I["pvz.level"] && !I["pvz.menu"] && T["pvz.bg"] == "fog" && T["pvz.label"] == "lv34" && I["pvz.label_on"] && !I["pvz.bar"] && !any(), "a level that is loading has its scene at once"); snap("loading");
        mark(true); run(200); expect(I["pvz.level"] && T["pvz.bg"] == "fog", "all the while"); mark(false);
        put(b + board::Level, 34); put(b + board::Background, 3); put(a2 + ActivityScene, 2); put(a2 + ActivityBoard, b); put(mgr + 0x20, own); bool same = true; for (int i = 0; i < 50; ++i) { run(1); same &= I["pvz.level"] && T["pvz.bg"] == "fog" && T["pvz.label"] == "lv34"; } expect(same, "and goes over into the level without a flicker");
        put(a2 + ActivityBoard, u64(0)); run(5); expect(I["pvz.menu"], "played: the cleared lawn is no new level"); put(mgr + 0x48, front); run(5); expect(I["pvz.menu"], "on the way out");
        put(mgr + 0x48, own); put(lv + 0x3c, 7); run(5); expect(I["pvz.menu"], "the Zen Garden is no level"); put(lv + 0x3c, 4); put(mgr + 0x48, store); run(5); expect(I["pvz.menu"], "nor is the shop"); put(mgr + 0x48, front); put(mgr + 0x20, front); run(5); put(b + board::Background, 2); put(a2 + ActivityScene, 1); }
    put(a2, u64(0)); run(3000); u64 a3 = obj("GameplayActivity"); put(all[80] + 0x78, a3); put(a3 + ActivityScene, 3); put(b + board::Level, 21); put(a3 + ActivityBoard, b); run(6000); expect(I["pvz.level"] && T["pvz.bg"] == "pool" && T["pvz.label"] == "lv21", "a replaced activity is found again");
    std::printf("most reads in one tick: %ld\n", worst); expect(worst < 520, "reads stay bounded"); if (cold) std::printf("     %ld, such as %s\n", cold, coldest.c_str()); expect(!cold, "every picture is decoded before its zombie shows"); { FILE* u = std::fopen(v[2], "w"); for (auto& x : used) std::fprintf(u, "%s\n", x.c_str()); std::fclose(u); }
    std::printf("     %ld pieces painted, unseen %ld, mixed %ld\n", painted, bare, mixed); expect(painted > 500, "zombies were painted"); std::printf("     %ld of Zomboss\n", giants); expect(giants > 200, "Zomboss was painted"); expect(!early, "and only once all of him was read"); expect(!bare, "nobody crosses the page unseen"); expect(!mixed, "all pieces of one zombie show the same moment");
    expect(!pops, "nobody pops up inside the picture"); expect(!nul, "no empty text"); std::fclose(f); std::printf("%d failed\n", bad); return bad;
}
