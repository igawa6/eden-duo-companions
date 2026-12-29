// SPDX-License-Identifier: GPL-3.0-or-later
// the game's quest-marker target, computed from the game's data without calling the game. Header only: the module (View::ObjPath), the PC tests and a replay
// run this same code, the replay on memory blocks that a mapprobe run logged ("objdump" lines, mcd_path_dump.h).
//
// What the game does:
//   cell constants   sc = *(float*)*(u64*)(main + 0x8499788) and S = *(float*)*(u64*)(main + 0x84995b0): data-segment slots filled by R_AARCH64_RELATIVE relocations (addends 0x649dfd8 and
//                    0x649dfd4, in the read-only data: 0.01 and 100.0). The S slot's target is 4-byte aligned, not 8: an earlier version refused it as a pointer. (0xb245ac / 0xb244c0, 35 loads, no store)
//   hero cell        {floor(sc * X), floor(sc * Z), floor(sc * Y)} of the actor's root component (actor+0x158, location +0x1a0 X, +0x1a4 Y, +0x1a8 Z)   (0xb24560)
//   region of a cell the grid at O+0x608 (O = GameBP+0x488; the table T = O+0x428): rows of 24 bytes (begin, end, cap of a vector of u16) at [O+0x608], row = key[2] (Y cell), column = key[0] (X cell);
//                    a cell outside the grid reads the u16 at T+0x1d8 (O+0x600); 0 = no region, else regions[id-1] with the regions' vector at [O+0x5d0, O+0x5d8)   (0xe58ae0)
//   edges            the vector [O+0x488, O+0x490) of 0x110 bytes: s64 A at +0, payload A (0x80 bytes) at +8, s64 B at +0x88, payload B at +0x90. A payload: an optional at +0, three std::string
//                    at +0x18, +0x30, +0x48 (the third is the tag), the passage's cell (three s32: x, height, y) at +0x60.   (0x10b0f80, 0x10b20d0, 0x10b23d0, 0xc99100, 0x1094ed0, 0x1094a10)
//   the rule         (0xe67390) for the hero's region index i: the edges with A == i, then the edges with B == i; the near payload is A's for the first group, B's for the second (A's for a loop).
//                    Pass 1: the first whose tag contains "path". Pass 2: the first whose tag does not contain "fake" and whose far region has a smaller metric than the hero's:
//                    metric(r) = [[r+0x260]+0x188] - s32[r+0x250] + s32[r+0x258]. The target is ((c0 + 0.5) * S, (c2 + 0.5) * S, c1 * S).   (0xb244c0)
//   list in region   (0xc5b880) as described at ListInRegion.
#pragma once
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <functional>
#include <string>
#include <vector>

namespace McdPath {

using u8 = std::uint8_t;
using u16 = std::uint16_t;
using u32 = std::uint32_t;
using u64 = std::uint64_t;
using s32 = std::int32_t;
using s64 = std::int64_t;

inline constexpr u64 kSlotScale = 0x8499788, kSlotSize = 0x84995b0;
inline constexpr int kMaxRegions = 4096, kMaxEdges = 2048, kMaxGridRows = 8192;
inline constexpr std::size_t kChunk = 0x110 * 58; // 15776 bytes: under the read limit of the module (16384)
inline constexpr float kScaleMin = 1e-4f, kScaleMax = 0.1f, kSizeMin = 10.0f, kSizeMax = 5000.0f;

using Reader = std::function<bool(u64 at, void* out, std::size_t n)>;

struct Place {
    float x{}, y{}, z{};
};

struct In {
    u64 main_base{}, gp{};
    bool hero_ok{};
    float hx{}, hy{}, hz{};
    bool use_locations{};     // GameBP+0x658
    std::vector<Place> list;  // the GameBP's location list
    Reader rd;
};

struct Out {
    bool ok{};                // a passage target was chosen
    float x{}, y{}, z{};
    bool list_here{};         // 0xc5b880 says a list place is in the hero's region
    int region_id{};          // the hero's region (1-based id in the grid, 0 none)
    float sc{}, S{};
    bool consts_ok{}, tables_ok{}, hero_region_ok{};
    u64 O{};
    u64 nreg{}, nedge{}, grows{};
    int ctype{-1}, flagF{-1};
    std::vector<std::string> lines; // what was read and why a stage failed (each with the raw value and the address)
    std::string Text() const {
        std::string t;
        for (const std::string& l : lines)
            t += (t.empty() ? "" : " | ") + l;
        return t;
    }
};

inline std::string Hx(u64 v) {
    char b[32];
    std::snprintf(b, sizeof b, "0x%llx", static_cast<unsigned long long>(v));
    return b;
}
inline std::string Nm(long long v) { return std::to_string(v); }
inline std::string Fl(double v) {
    char b[48];
    std::snprintf(b, sizeof b, "%.6g", v);
    return b;
}
inline bool PlausibleAddr(u64 p) { return p >= 0x10000 && (p >> 48) == 0; }
template <class T>
inline T Get(const void* b, std::size_t off) {
    T v;
    std::memcpy(&v, static_cast<const u8*>(b) + off, sizeof v);
    return v;
}

// The region fields the rules read. ok = the 0x70 bytes at +0x250 were read; mok = the metric's pointer and its +0x188 word were read.
struct Region {
    u64 ptr{};
    s32 f250{}, f258{}, f288{}, f290{}, f298{}, f2a0{}, f2b8{}, m188{};
    u64 p260{};
    bool ok{}, mok{};
    long long Metric() const { return static_cast<long long>(m188) - f250 + f258; }
};

struct Tables {
    u64 O{};
    u64 reg_b{}, reg_e{}, grid_b{}, grid_e{}, edge_b{}, edge_e{};
    u16 dflt{};
    bool reg_ok{}, grid_ok{}, edge_ok{}, dflt_ok{};
    u64 nreg{}, nrows{}, nedge{};
};

// Reads one region's fields (0xe64230 +0x2b0, 0xe65d30 +0x280, 0xe6d250 +0x20, 0xe6d260 +8/+0x10; the metric 0xe675c8..). A message on failure, nothing on success.
inline Region ReadRegion(const Reader& rd, u64 r, const std::string& what, std::vector<std::string>* msg) {
    Region g;
    g.ptr = r;
    u8 b[0x70] = {};
    if (!rd(r + 0x250, b, sizeof b)) {
        if (msg)
            msg->push_back(what + ": the fields at " + Hx(r + 0x250) + " (0x70 bytes) are not readable");
        return g;
    }
    g.f250 = Get<s32>(b, 0);
    g.f258 = Get<s32>(b, 0x08);
    g.f288 = Get<s32>(b, 0x38);
    g.f290 = Get<s32>(b, 0x40);
    g.f298 = Get<s32>(b, 0x48);
    g.f2a0 = Get<s32>(b, 0x50);
    g.f2b8 = Get<s32>(b, 0x68);
    g.p260 = Get<u64>(b, 0x10);
    g.ok = true;
    if (!PlausibleAddr(g.p260) || (g.p260 & 3) != 0) {
        if (msg)
            msg->push_back(what + ": region " + Hx(r) + " +0x260 holds " + Hx(g.p260) + " (not a pointer)");
        return g;
    }
    if (!rd(g.p260 + 0x188, &g.m188, 4)) {
        if (msg)
            msg->push_back(what + ": the metric word at " + Hx(g.p260 + 0x188) + " (region " + Hx(r) + " +0x260 -> +0x188) is not readable");
        return g;
    }
    g.mok = true;
    return g;
}

// The three vectors and the default value of the table at O (0xe58ae0, 0xe673bc, 0x10b0f80). Every check has its own message.
inline Tables ReadTables(const Reader& rd, u64 O, std::vector<std::string>& L) {
    Tables t;
    t.O = O;
    u64 v[2] = {};
    if (!rd(O + 0x5d0, v, 16))
        L.push_back("regions vector at O+0x5d0 = " + Hx(O + 0x5d0) + " is not readable");
    else if (v[1] < v[0])
        L.push_back("regions vector at " + Hx(O + 0x5d0) + ": end " + Hx(v[1]) + " is before begin " + Hx(v[0]));
    else if ((v[1] - v[0]) % 8 != 0)
        L.push_back("regions vector at " + Hx(O + 0x5d0) + ": begin " + Hx(v[0]) + " end " + Hx(v[1]) + " size is not a multiple of 8");
    else if ((v[1] - v[0]) / 8 > static_cast<u64>(kMaxRegions))
        L.push_back("regions vector at " + Hx(O + 0x5d0) + ": " + Nm(static_cast<long long>((v[1] - v[0]) / 8)) + " regions is more than " + Nm(kMaxRegions));
    else if (v[1] != v[0] && !PlausibleAddr(v[0]))
        L.push_back("regions vector at " + Hx(O + 0x5d0) + ": begin " + Hx(v[0]) + " is not an address");
    else {
        t.reg_b = v[0];
        t.reg_e = v[1];
        t.nreg = (v[1] - v[0]) / 8;
        t.reg_ok = true;
    }
    if (!rd(O + 0x608, v, 16))
        L.push_back("grid vector at O+0x608 = " + Hx(O + 0x608) + " is not readable");
    else if (v[1] < v[0])
        L.push_back("grid vector at " + Hx(O + 0x608) + ": end " + Hx(v[1]) + " is before begin " + Hx(v[0]));
    else if ((v[1] - v[0]) % 24 != 0)
        L.push_back("grid vector at " + Hx(O + 0x608) + ": begin " + Hx(v[0]) + " end " + Hx(v[1]) + " size is not a multiple of 24");
    else if ((v[1] - v[0]) / 24 > static_cast<u64>(kMaxGridRows))
        L.push_back("grid vector at " + Hx(O + 0x608) + ": " + Nm(static_cast<long long>((v[1] - v[0]) / 24)) + " rows is more than " + Nm(kMaxGridRows));
    else if (v[1] != v[0] && !PlausibleAddr(v[0]))
        L.push_back("grid vector at " + Hx(O + 0x608) + ": begin " + Hx(v[0]) + " is not an address");
    else {
        t.grid_b = v[0];
        t.grid_e = v[1];
        t.nrows = (v[1] - v[0]) / 24;
        t.grid_ok = true;
    }
    if (!rd(O + 0x488, v, 16))
        L.push_back("edge vector at O+0x488 = " + Hx(O + 0x488) + " is not readable");
    else if (v[1] < v[0])
        L.push_back("edge vector at " + Hx(O + 0x488) + ": end " + Hx(v[1]) + " is before begin " + Hx(v[0]));
    else if ((v[1] - v[0]) % 0x110 != 0)
        L.push_back("edge vector at " + Hx(O + 0x488) + ": begin " + Hx(v[0]) + " end " + Hx(v[1]) + " size is not a multiple of 0x110");
    else if ((v[1] - v[0]) / 0x110 > static_cast<u64>(kMaxEdges))
        L.push_back("edge vector at " + Hx(O + 0x488) + ": " + Nm(static_cast<long long>((v[1] - v[0]) / 0x110)) + " edges is more than " + Nm(kMaxEdges));
    else if (v[1] != v[0] && !PlausibleAddr(v[0]))
        L.push_back("edge vector at " + Hx(O + 0x488) + ": begin " + Hx(v[0]) + " is not an address");
    else {
        t.edge_b = v[0];
        t.edge_e = v[1];
        t.nedge = (v[1] - v[0]) / 0x110;
        t.edge_ok = true;
    }
    if (!rd(O + 0x600, &t.dflt, 2))
        L.push_back("default region value at O+0x600 = " + Hx(O + 0x600) + " is not readable (taken as 0)");
    else
        t.dflt_ok = true;
    return t;
}

// 0xe58ae0: the region of a cell. id 0 = none. A message says which check failed; `quiet` keeps an ordinary "no region here" out of the messages.
inline bool RegionOfCell(const Reader& rd, const Tables& t, long long cx, long long cy, int& id, u64& region, std::string* why) {
    id = 0;
    region = 0;
    u16 v = t.dflt;
    if (cx >= 0 && cy >= 0 && static_cast<u64>(cy) < t.nrows) {
        u64 row[2] = {};
        if (!rd(t.grid_b + 24 * static_cast<u64>(cy), row, 16)) {
            if (why)
                *why = "grid row " + Nm(cy) + " header at " + Hx(t.grid_b + 24 * static_cast<u64>(cy)) + " is not readable";
            return false;
        }
        if (row[1] < row[0] || (row[1] - row[0]) % 2 != 0) {
            if (why)
                *why = "grid row " + Nm(cy) + " has begin " + Hx(row[0]) + " end " + Hx(row[1]) + " (not a u16 vector)";
            return false;
        }
        if (static_cast<u64>(cx) < (row[1] - row[0]) / 2) {
            if (!rd(row[0] + 2 * static_cast<u64>(cx), &v, 2)) {
                if (why)
                    *why = "grid value at " + Hx(row[0] + 2 * static_cast<u64>(cx)) + " (row " + Nm(cy) + " column " + Nm(cx) + ") is not readable";
                return false;
            }
        }
    }
    // a cell outside the grid (also a negative one, 0xe58af0) reads the default value at T+0x1d8
    if (v == 0)
        return true;
    if (v > t.nreg) {
        if (why)
            *why = "region id " + Nm(v) + " at cell [" + Nm(cx) + "," + Nm(cy) + "] is more than the " + Nm(static_cast<long long>(t.nreg)) + " regions";
        return false;
    }
    u64 p = 0;
    if (!rd(t.reg_b + 8 * static_cast<u64>(v - 1), &p, 8)) {
        if (why)
            *why = "region pointer " + Nm(v - 1) + " at " + Hx(t.reg_b + 8 * static_cast<u64>(v - 1)) + " is not readable";
        return false;
    }
    if (!PlausibleAddr(p) || (p & 7) != 0) {
        if (why)
            *why = "region pointer " + Nm(v - 1) + " at " + Hx(t.reg_b + 8 * static_cast<u64>(v - 1)) + " holds " + Hx(p) + " (not an object pointer)";
        return false;
    }
    id = v;
    region = p;
    return true;
}

// A std::string of libc++ (the layout of 0xe674a4..: byte 0 bit 0 clear = short, length byte0 >> 1, data at +1; set = long, size at +8, data pointer at +0x10).
inline bool ReadStdString(const Reader& rd, u64 at, std::string& out, std::string& why) {
    out.clear();
    u8 raw[24] = {};
    if (!rd(at, raw, 24)) {
        why = "string at " + Hx(at) + " is not readable";
        return false;
    }
    if ((raw[0] & 1) == 0) {
        const std::size_t n = raw[0] >> 1;
        if (n > 22) {
            why = "short string at " + Hx(at) + " has length " + Nm(static_cast<long long>(n));
            return false;
        }
        out.assign(reinterpret_cast<const char*>(raw + 1), n);
    } else {
        const u64 n = Get<u64>(raw, 8), ptr = Get<u64>(raw, 16);
        if (n > 64 || !PlausibleAddr(ptr)) {
            why = "long string at " + Hx(at) + " has size " + Nm(static_cast<long long>(n)) + " data " + Hx(ptr);
            return false;
        }
        char buf[65] = {};
        if (!rd(ptr, buf, static_cast<std::size_t>(n))) {
            why = "long string data at " + Hx(ptr) + " (" + Nm(static_cast<long long>(n)) + " bytes) is not readable";
            return false;
        }
        out.assign(buf, static_cast<std::size_t>(n));
    }
    for (char& c : out)
        if (static_cast<unsigned char>(c) < 32 || static_cast<unsigned char>(c) > 126)
            c = '?';
    return true;
}

inline void Cell(float sc, float x, float y, float z, long long& cx, long long& cz, long long& cy) {
    cx = static_cast<long long>(std::floor(sc * x));
    cz = static_cast<long long>(std::floor(sc * z));
    cy = static_cast<long long>(std::floor(sc * y));
}

// The whole computation. Stages go on after a failed one where the later ones do not need it, so one run names every failure.
inline void Compute(const In& in, Out& out) {
    out = Out{};
    std::vector<std::string>& L = out.lines;
    const Reader& rd = in.rd;
    // --- the constants (0xb245ac: adrp 0x8499000, ldr x8,[x8,#0x788], ldr s3,[x8]; 0xb244c0: #0x5b0)
    const auto constant = [&](const char* name, u64 slot_off, float lo, float hi, float& value) {
        value = 0;
        const u64 slot = in.main_base + slot_off;
        if (in.main_base == 0) {
            L.push_back(std::string("const ") + name + ": main_base is 0");
            return false;
        }
        u64 p = 0;
        if (!rd(slot, &p, 8)) {
            L.push_back(std::string("const ") + name + ": the slot main+" + Hx(slot_off) + " = " + Hx(slot) + " is not readable");
            return false;
        }
        if (!PlausibleAddr(p) || (p & 3) != 0) {
            L.push_back(std::string("const ") + name + ": the slot " + Hx(slot) + " holds " + Hx(p) + ", which is not a float pointer (needs >= 0x10000, below 2^48, 4-byte aligned)");
            return false;
        }
        float f = 0;
        if (!rd(p, &f, 4)) {
            L.push_back(std::string("const ") + name + ": the float at " + Hx(p) + " (slot " + Hx(slot) + ") is not readable");
            return false;
        }
        u32 bits = 0;
        std::memcpy(&bits, &f, 4);
        if (!(f >= lo && f <= hi)) {
            L.push_back(std::string("const ") + name + ": the float at " + Hx(p) + " is " + Fl(f) + " (bits " + Hx(bits) + "), outside " + Fl(lo) + ".." + Fl(hi));
            return false;
        }
        value = f;
        L.push_back(std::string("const ") + name + " = " + Fl(f) + " (slot " + Hx(slot) + " -> " + Hx(p) + ")");
        return true;
    };
    const bool sc_ok = constant("sc", kSlotScale, kScaleMin, kScaleMax, out.sc);
    const bool sz_ok = constant("S", kSlotSize, kSizeMin, kSizeMax, out.S);
    out.consts_ok = sc_ok && sz_ok;
    if (out.consts_ok && !(out.sc * out.S > 0.5f && out.sc * out.S < 2.0f)) {
        L.push_back("const sc " + Fl(out.sc) + " times S " + Fl(out.S) + " is not about 1 (cell size and scale disagree)");
        out.consts_ok = false;
    }
    // --- O = GameBP+0x488
    if (in.gp == 0) {
        L.push_back("no GameBP");
        return;
    }
    u64 O = 0;
    if (!rd(in.gp + 0x488, &O, 8)) {
        L.push_back("GameBP+0x488 = " + Hx(in.gp + 0x488) + " is not readable");
        return;
    }
    if (!PlausibleAddr(O) || (O & 7) != 0) {
        L.push_back("GameBP+0x488 holds " + Hx(O) + " (not an object pointer)");
        return;
    }
    out.O = O;
    const Tables t = ReadTables(rd, O, L);
    out.tables_ok = t.reg_ok && t.grid_ok && t.edge_ok;
    out.nreg = t.nreg;
    out.nedge = t.nedge;
    out.grows = t.nrows;
    L.push_back("tables O " + Hx(O) + ": regions " + Nm(static_cast<long long>(t.nreg)) + " (" + Hx(t.reg_b) + "), grid rows " + Nm(static_cast<long long>(t.nrows)) + " (" + Hx(t.grid_b) + "), edges " +
                Nm(static_cast<long long>(t.nedge)) + " (" + Hx(t.edge_b) + "), default region value " + Nm(t.dflt));
    // --- the hero's cell and region
    long long cx = 0, cz = 0, cy = 0;
    int hid = 0;
    u64 hreg = 0;
    Region R;
    if (!in.hero_ok)
        L.push_back("hero: no position");
    else if (!out.consts_ok)
        L.push_back("hero cell not computed: the constants failed");
    else {
        Cell(out.sc, in.hx, in.hy, in.hz, cx, cz, cy);
        L.push_back("hero [" + Nm(std::llround(in.hx)) + "," + Nm(std::llround(in.hy)) + "," + Nm(std::llround(in.hz)) + "] cell [" + Nm(cx) + "," + Nm(cz) + "," + Nm(cy) + "]");
        if (!t.grid_ok || !t.reg_ok)
            L.push_back("hero region not looked up: the grid or the regions vector failed");
        else {
            std::string why;
            if (!RegionOfCell(rd, t, cx, cy, hid, hreg, &why)) {
                L.push_back("hero region: " + why);
            } else if (hid == 0) {
                L.push_back("hero region: none at cell [" + Nm(cx) + "," + Nm(cy) + "]" + (why.empty() ? "" : " (" + why + ")"));
            } else {
                out.region_id = hid;
                out.hero_region_ok = true;
                R = ReadRegion(rd, hreg, "hero region", &L);
                L.push_back("hero region id " + Nm(hid) + " object " + Hx(hreg) + (R.ok ? " +0x250 " + Nm(R.f250) + " +0x258 " + Nm(R.f258) + " +0x288 " + Nm(R.f288) + " +0x290 " + Nm(R.f290) + " +0x2a0 " + Nm(R.f2a0) + " +0x2b8 " + Nm(R.f2b8) +
                                                                      (R.mok ? " metric " + Nm(R.Metric()) : std::string(" metric ?"))
                                                                : std::string(" fields ?")));
            }
        }
    }
    // --- 0xc5b880: is a list place in the hero's region?
    u8 ctype = 0, flagF = 0;
    {
        if (!rd(in.gp + 0x660, &ctype, 1))
            L.push_back("GameBP+0x660 (calculation type) is not readable");
        out.ctype = ctype;
        u64 P = 0, arr = 0, obj = 0;
        s32 pidx = 0, pnum = 0;
        u8 pflag = 0;
        // 0xc5b8e0..0xc5b900: P = [O+0x778]; 0xf9e260: flag byte P+0xc == 0, index s32 P+8 >= 0, s32 P+0x20 > index, obj = [[P+0x18] + 8 * index]; F = byte at obj + 0x20 + 0xcd (0xf7f7d0)
        if (rd(O + 0x778, &P, 8) && PlausibleAddr(P) && rd(P + 0xc, &pflag, 1) && pflag == 0 && rd(P + 8, &pidx, 4) && rd(P + 0x20, &pnum, 4) && pidx >= 0 && pnum > pidx && rd(P + 0x18, &arr, 8) && PlausibleAddr(arr) &&
            rd(arr + 8 * static_cast<u64>(pidx), &obj, 8) && PlausibleAddr(obj))
            rd(obj + 0x20 + 0xcd, &flagF, 1);
        out.flagF = flagF;
        if (in.use_locations && !in.list.empty() && out.consts_ok && t.grid_ok && t.reg_ok && R.ok) {
            int shown = 0;
            for (std::size_t i = 0; i < in.list.size() && !out.list_here; ++i) {
                const Place& lp = in.list[i];
                long long lx = 0, lz = 0, ly = 0;
                Cell(out.sc, lp.x, lp.y, lp.z, lx, lz, ly);
                int lid = 0;
                u64 lreg = 0;
                std::string why;
                const bool read_ok = RegionOfCell(rd, t, lx, ly, lid, lreg, &why);
                if (!read_ok || lid == 0) {
                    if (shown++ < 4)
                        L.push_back("list place " + Nm(static_cast<long long>(i)) + " [" + Nm(std::llround(lp.x)) + "," + Nm(std::llround(lp.y)) + "," + Nm(std::llround(lp.z)) + "] cell [" + Nm(lx) + "," + Nm(lz) + "," + Nm(ly) + "]: " +
                                    (read_ok ? "no region" : why));
                    continue;
                }
                const Region Q = ReadRegion(rd, lreg, "list place " + Nm(static_cast<long long>(i)) + " region", &L);
                if (!Q.ok)
                    continue;
                bool same = false;
                if (flagF != 0 && Q.f2b8 == R.f2b8)
                    same = true;
                else if (ctype == 2)
                    same = true;
                else if (ctype == 1 && Q.f2a0 == R.f2a0)
                    same = true;
                else if (ctype == 0 && Q.f288 == R.f288 && Q.f290 == R.f290)
                    same = true;
                if (shown++ < 4)
                    L.push_back("list place " + Nm(static_cast<long long>(i)) + " [" + Nm(std::llround(lp.x)) + "," + Nm(std::llround(lp.y)) + "," + Nm(std::llround(lp.z)) + "] region id " + Nm(lid) + " +0x288 " + Nm(Q.f288) + " +0x290 " + Nm(Q.f290) +
                                " +0x2a0 " + Nm(Q.f2a0) + " +0x2b8 " + Nm(Q.f2b8) + (same ? " = the hero's region by type " + Nm(ctype) : " differs from the hero's region"));
                out.list_here = same;
            }
        }
        L.push_back(std::string("list in the hero's region: ") + (out.list_here ? "yes" : "no") + " (calculation type " + Nm(ctype) + ", F " + Nm(flagF) + ", use " + Nm(in.use_locations ? 1 : 0) + ", places " +
                    Nm(static_cast<long long>(in.list.size())) + ")");
    }
    // --- the edges and the rule
    if (!t.edge_ok || t.nedge == 0) {
        L.push_back(t.edge_ok ? "no edges" : "edges not read: the edge vector failed");
        return;
    }
    std::vector<u8> eb(static_cast<std::size_t>(t.nedge) * 0x110);
    for (std::size_t at = 0; at < eb.size();) {
        const std::size_t n = std::min<std::size_t>(eb.size() - at, kChunk);
        if (!rd(t.edge_b + at, &eb[at], n)) {
            L.push_back("edges: the read at " + Hx(t.edge_b + at) + " (" + Nm(static_cast<long long>(n)) + " bytes) failed; " + Nm(static_cast<long long>(at / 0x110)) + " edges were read");
            eb.resize(at);
            break;
        }
        at += n;
    }
    const u64 nedge_read = eb.size() / 0x110;
    if (!out.hero_region_ok) {
        L.push_back("edges of the hero's region not listed: no hero region");
        return;
    }
    struct Adj {
        s64 other;
        u64 payload;
        u64 edge;
    };
    std::vector<Adj> adj;
    const s64 idx = out.region_id - 1;
    for (u64 e = 0; e < nedge_read; ++e)
        if (Get<s64>(&eb[e * 0x110], 0) == idx)
            adj.push_back(Adj{Get<s64>(&eb[e * 0x110], 0x88), t.edge_b + e * 0x110 + 8, e});
    for (u64 e = 0; e < nedge_read; ++e)
        if (Get<s64>(&eb[e * 0x110], 0x88) == idx) {
            const s64 a = Get<s64>(&eb[e * 0x110], 0), b = Get<s64>(&eb[e * 0x110], 0x88);
            adj.push_back(Adj{a, a == b ? t.edge_b + e * 0x110 + 8 : t.edge_b + e * 0x110 + 0x90, e});
        }
    std::vector<std::string> tags;
    std::string desc = std::to_string(adj.size()) + " adjacent (other:tag";
    for (std::size_t i = 0; i < adj.size(); ++i) {
        std::string tg, why;
        if (!ReadStdString(rd, adj[i].payload + 0x48, tg, why)) {
            L.push_back("edge " + Nm(static_cast<long long>(adj[i].edge)) + " tag: " + why);
            tg.clear();
        }
        tags.push_back(tg);
        if (i < 10)
            desc += " " + Nm(adj[i].other + 1) + ":'" + tg + "'";
    }
    desc += ")";
    L.push_back("hero region " + Nm(out.region_id) + ": " + desc);
    int pick = -1, pass = 0;
    for (std::size_t i = 0; i < adj.size() && pick < 0; ++i)
        if (tags[i].find("path") != std::string::npos) {
            pick = static_cast<int>(i);
            pass = 1;
        }
    if (pick < 0 && !R.mok)
        L.push_back("pass 2 not run: the hero region's metric is not readable");
    for (std::size_t i = 0; i < adj.size() && pick < 0 && R.mok; ++i) {
        if (tags[i].find("fake") != std::string::npos)
            continue;
        if (adj[i].other < 0 || static_cast<u64>(adj[i].other) >= t.nreg) {
            L.push_back("pass 2: adjacent #" + Nm(static_cast<long long>(i)) + " leads to region index " + Nm(adj[i].other) + " (of " + Nm(static_cast<long long>(t.nreg)) + ")");
            continue;
        }
        u64 rp = 0;
        if (!rd(t.reg_b + 8 * static_cast<u64>(adj[i].other), &rp, 8) || !PlausibleAddr(rp)) {
            L.push_back("pass 2: region pointer " + Nm(adj[i].other) + " at " + Hx(t.reg_b + 8 * static_cast<u64>(adj[i].other)) + " holds " + Hx(rp));
            continue;
        }
        const Region Q = ReadRegion(rd, rp, "pass 2 region " + Nm(adj[i].other + 1), &L);
        if (Q.mok && Q.Metric() < R.Metric()) {
            pick = static_cast<int>(i);
            pass = 2;
        }
    }
    if (pick < 0) {
        L.push_back("no edge chosen");
        return;
    }
    s32 c[3] = {};
    if (!rd(adj[static_cast<std::size_t>(pick)].payload + 0x60, c, 12)) {
        L.push_back("the cell of the chosen edge at " + Hx(adj[static_cast<std::size_t>(pick)].payload + 0x60) + " is not readable");
        return;
    }
    if (!out.consts_ok) {
        L.push_back("chose pass " + Nm(pass) + " adjacent #" + Nm(pick) + " (edge " + Nm(static_cast<long long>(adj[static_cast<std::size_t>(pick)].edge)) + ", tag '" + tags[static_cast<std::size_t>(pick)] + "') cell [" + Nm(c[0]) + "," +
                    Nm(c[1]) + "," + Nm(c[2]) + "] but the constants failed: no position");
        return;
    }
    out.ok = true;
    out.x = (static_cast<float>(c[0]) + 0.5f) * out.S;
    out.y = (static_cast<float>(c[2]) + 0.5f) * out.S;
    out.z = static_cast<float>(c[1]) * out.S;
    L.push_back("chose pass " + Nm(pass) + " adjacent #" + Nm(pick) + " (edge " + Nm(static_cast<long long>(adj[static_cast<std::size_t>(pick)].edge)) + ", to region " + Nm(adj[static_cast<std::size_t>(pick)].other + 1) + ", tag '" +
                tags[static_cast<std::size_t>(pick)] + "') cell [" + Nm(c[0]) + "," + Nm(c[1]) + "," + Nm(c[2]) + "] -> [" + Nm(std::llround(out.x)) + "," + Nm(std::llround(out.y)) + "," + Nm(std::llround(out.z)) + "] cm");
}

// The arrow the game's marker shows for a target: degrees left of the screen's up for a camera at `pitch` degrees (looking down, 0 = horizontal) whose ground direction is `yaw` degrees from +X towards +Y
// (UE is left handed: +Y is to the right when facing +X). A flat ground vector (equal heights) is foreshortened by sin(pitch) along the screen's up. one device run fitted yaw 45 and pitch 44 (the five
// expected angles 22 24 27 19 22 come out as 22.3 23.8 27.4 18.6 22.0). A target outside the screen is clamped to the margins by the game (0x1011de0), which changes the angle (q5).
inline double ArrowAngle(double hx, double hy, double tx, double ty, double pitch_deg, double yaw_deg) {
    const double kPi = 3.14159265358979323846;
    const double p = pitch_deg * kPi / 180.0, y = yaw_deg * kPi / 180.0;
    const double dx = tx - hx, dy = ty - hy;
    const double f = dx * std::cos(y) + dy * std::sin(y);
    const double r = -dx * std::sin(y) + dy * std::cos(y);
    return std::atan2(-r, f * std::sin(p)) * 180.0 / kPi;
}
// The same with heights: the target's height above the hero adds dz * cos(pitch) to the screen's up. hero [10219,8774] z 7312 to the passage [11650,7150] z 7800: the game
// showed 85; the flat form gives 92.5 and this one 83.2.
inline double ArrowAngle3(double hx, double hy, double hz, double tx, double ty, double tz, double pitch_deg, double yaw_deg) {
    const double kPi = 3.14159265358979323846;
    const double p = pitch_deg * kPi / 180.0, y = yaw_deg * kPi / 180.0;
    const double dx = tx - hx, dy = ty - hy, dz = tz - hz;
    const double f = dx * std::cos(y) + dy * std::sin(y);
    const double r = -dx * std::sin(y) + dy * std::cos(y);
    return std::atan2(-r, f * std::sin(p) + dz * std::cos(p)) * 180.0 / kPi;
}

} // namespace McdPath
