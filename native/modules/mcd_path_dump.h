// SPDX-License-Identifier: GPL-3.0-or-later
// the region dump of the mapprobe package and its replay. Header only; the module writes the lines to its log (nothing else is written anywhere), and the PC tests read them.
//
// A dump is a list of numbered log lines "objdump <seq> <i>/<n> <kind> <fields>":
//   hdr   the inputs of McdPath::Compute: main base, GameBP, the hero, bUseLocations, the list's places
//   blk   <address> <length> <hex>: a block of game memory that Compute read (every read is recorded, so the replay gets the same bytes), plus the region pointer array, the fields of up to 128 regions
//   gridhdr / grid   the grid's dimensions and contents in compressed form (per row, the runs of non-zero values: "<x0>+<count>=<value>")
//   res / resl   what Compute answered: ok, the place, the region id, then each message line
//   end   the number of lines and the CRC-32 of every earlier line's "<kind> <fields>" text joined with newlines
#pragma once
#include "mcd_path.h"

#include <map>
#include <sstream>

namespace McdPath {

inline u32 Crc32(const std::string& s, u32 crc = 0xffffffffu) {
    static u32 table[256];
    static bool made = false;
    if (!made) {
        for (u32 i = 0; i < 256; ++i) {
            u32 c = i;
            for (int k = 0; k < 8; ++k)
                c = (c & 1) ? 0xedb88320u ^ (c >> 1) : c >> 1;
            table[i] = c;
        }
        made = true;
    }
    for (unsigned char ch : s)
        crc = table[(crc ^ ch) & 0xff] ^ (crc >> 8);
    return crc;
}

inline std::string F9(float v) {
    char b[48];
    std::snprintf(b, sizeof b, "%.9g", static_cast<double>(v));
    return b;
}

inline constexpr std::size_t kDumpMaxBlockBytes = 160 * 1024; // the recorded memory of one dump (the edges are the bulk: 0x110 bytes each)
inline constexpr std::size_t kDumpLineBytes = 448;            // bytes of memory per "blk" line (896 hex characters)
inline constexpr std::size_t kDumpMaxGridLines = 400;
inline constexpr std::size_t kDumpMaxRegions = 128;

// Records every successful read.
struct Recorder {
    Reader inner;
    std::map<u64, std::vector<u8>> blocks;
    std::size_t bytes{};
    Reader Wrap() {
        return [this](u64 at, void* out, std::size_t n) {
            if (!inner(at, out, n))
                return false;
            auto it = blocks.find(at);
            if (it == blocks.end() || it->second.size() < n) {
                bytes += n - (it == blocks.end() ? 0 : it->second.size());
                blocks[at].assign(static_cast<const u8*>(out), static_cast<const u8*>(out) + n);
            }
            return true;
        };
    }
};

inline std::string HexBytes(const u8* p, std::size_t n) {
    static const char* d = "0123456789abcdef";
    std::string s;
    s.reserve(n * 2);
    for (std::size_t i = 0; i < n; ++i) {
        s += d[p[i] >> 4];
        s += d[p[i] & 15];
    }
    return s;
}

// The bodies ("<kind> <fields>") of one dump, the end line included. `refused` gets the reason when the dump is too big (then the vector has one "refused" line).
inline std::vector<std::string> BuildDump(const In& in, Out* result_out = nullptr) {
    Recorder rec;
    rec.inner = in.rd;
    In rin = in;
    rin.rd = rec.Wrap();
    Out out;
    Compute(rin, out);
    // the pointer array, the region objects, and the grid (compressed)
    std::vector<std::string> grid_lines;
    std::string gridhdr;
    if (out.tables_ok && out.O) {
        u64 v[2] = {};
        if (in.rd(out.O + 0x5d0, v, 16) && v[1] >= v[0] && (v[1] - v[0]) / 8 <= static_cast<u64>(kMaxRegions)) {
            const u64 n = (v[1] - v[0]) / 8;
            std::vector<u64> ptrs(static_cast<std::size_t>(n));
            bool got = true;
            for (u64 at = 0; at < n * 8 && got;) {
                const std::size_t k = static_cast<std::size_t>(std::min<u64>(n * 8 - at, 8192));
                got = rin.rd(v[0] + at, reinterpret_cast<u8*>(ptrs.data()) + at, k);
                at += k;
            }
            for (std::size_t i = 0; got && i < ptrs.size() && i < kDumpMaxRegions; ++i)
                if (PlausibleAddr(ptrs[i]))
                    ReadRegion(rin.rd, ptrs[i], "dump region", nullptr);
        }
        u64 g[2] = {};
        if (in.rd(out.O + 0x608, g, 16) && g[1] >= g[0] && (g[1] - g[0]) / 24 <= static_cast<u64>(kMaxGridRows)) {
            const u64 rows = (g[1] - g[0]) / 24;
            u64 widest = 0, cells = 0;
            for (u64 y = 0; y < rows && grid_lines.size() < kDumpMaxGridLines; ++y) {
                u64 row[2] = {};
                if (!in.rd(g[0] + 24 * y, row, 16) || row[1] < row[0])
                    continue;
                const u64 w = (row[1] - row[0]) / 2;
                widest = std::max(widest, w);
                if (w == 0 || w > 16384)
                    continue;
                std::vector<u16> vals(static_cast<std::size_t>(w));
                bool rowok = true;
                for (std::size_t at = 0; at < vals.size() && rowok; at += 8192)
                    rowok = in.rd(row[0] + 2 * at, vals.data() + at, std::min<std::size_t>(vals.size() - at, 8192) * 2);
                if (!rowok)
                    continue;
                std::string line;
                for (std::size_t x = 0; x < vals.size();) {
                    if (vals[x] == 0) {
                        ++x;
                        continue;
                    }
                    std::size_t e = x;
                    while (e < vals.size() && vals[e] == vals[x])
                        ++e;
                    cells += e - x;
                    line += " " + std::to_string(x) + "+" + std::to_string(e - x) + "=" + std::to_string(vals[x]);
                    if (line.size() > 800) {
                        grid_lines.push_back("grid " + std::to_string(y) + " " + std::to_string(w) + line);
                        line.clear();
                    }
                    x = e;
                }
                if (!line.empty())
                    grid_lines.push_back("grid " + std::to_string(y) + " " + std::to_string(w) + line);
            }
            gridhdr = "gridhdr rows " + std::to_string(rows) + " widest " + std::to_string(widest) + " cells " + std::to_string(cells) + " default " + std::to_string(out.tables_ok ? 1 : 0) +
                      (grid_lines.size() >= kDumpMaxGridLines ? " truncated 1" : " truncated 0");
        }
    }
    std::vector<std::string> body;
    if (rec.bytes > kDumpMaxBlockBytes) {
        body.push_back("refused recorded " + std::to_string(rec.bytes) + " bytes, more than " + std::to_string(kDumpMaxBlockBytes));
    } else {
        std::string h = "hdr v1 main " + Hx(in.main_base) + " gp " + Hx(in.gp) + " hero " + (in.hero_ok ? "1 " : "0 ") + F9(in.hx) + " " + F9(in.hy) + " " + F9(in.hz) + " use " + (in.use_locations ? "1" : "0") + " places " +
                        std::to_string(in.list.size());
        for (const Place& p : in.list)
            h += " " + F9(p.x) + "," + F9(p.y) + "," + F9(p.z);
        body.push_back(h);
        for (const auto& kv : rec.blocks)
            for (std::size_t at = 0; at < kv.second.size(); at += kDumpLineBytes) {
                const std::size_t n = std::min(kDumpLineBytes, kv.second.size() - at);
                body.push_back("blk " + Hx(kv.first + at) + " " + std::to_string(n) + " " + HexBytes(kv.second.data() + at, n));
            }
        if (!gridhdr.empty())
            body.push_back(gridhdr);
        for (const std::string& g : grid_lines)
            body.push_back(g);
        body.push_back(std::string("res ok ") + (out.ok ? "1" : "0") + " " + F9(out.x) + " " + F9(out.y) + " " + F9(out.z) + " list_here " + (out.list_here ? "1" : "0") + " region " + std::to_string(out.region_id) + " lines " +
                       std::to_string(out.lines.size()));
        for (const std::string& l : out.lines)
            body.push_back("resl " + l);
    }
    std::string all;
    for (const std::string& b : body)
        all += b + "\n";
    char crc[32];
    std::snprintf(crc, sizeof crc, "%08x", static_cast<unsigned>(~Crc32(all)));
    body.push_back(std::string("end crc ") + crc + " lines " + std::to_string(body.size()));
    if (result_out)
        *result_out = out;
    return body;
}

// "objdump <seq> <i>/<n> " in front of each body
inline std::string DumpLine(int seq, std::size_t i, std::size_t n, const std::string& body) { return "objdump " + std::to_string(seq) + " " + std::to_string(i) + "/" + std::to_string(n) + " " + body; }

// ---- the replay ----------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------
struct Memory {
    std::map<u64, u8> bytes;
    void Write(u64 at, const void* p, std::size_t n) {
        for (std::size_t i = 0; i < n; ++i)
            bytes[at + i] = static_cast<const u8*>(p)[i];
    }
    template <class T>
    void Put(u64 at, T v) {
        Write(at, &v, sizeof v);
    }
    bool Read(u64 at, void* out, std::size_t n) const {
        for (std::size_t i = 0; i < n; ++i) {
            const auto it = bytes.find(at + i);
            if (it == bytes.end())
                return false;
            static_cast<u8*>(out)[i] = it->second;
        }
        return true;
    }
};

struct Dump {
    int seq{};
    In in;
    Memory mem;
    bool res_ok{};
    float rx{}, ry{}, rz{};
    bool res_list_here{};
    int res_region{};
    std::vector<std::string> res_lines;
    long long grid_rows{};
    std::map<long long, std::vector<std::pair<std::pair<long long, long long>, int>>> grid; // row -> (x0, count) = value
    std::map<long long, long long> grid_w;
    std::size_t blocks{}, block_bytes{};
};

inline bool HexVal(const std::string& s, std::vector<u8>& out) {
    if (s.size() % 2)
        return false;
    out.clear();
    for (std::size_t i = 0; i < s.size(); i += 2) {
        auto d = [](char c) { return c >= '0' && c <= '9' ? c - '0' : c >= 'a' && c <= 'f' ? c - 'a' + 10 : c >= 'A' && c <= 'F' ? c - 'A' + 10 : -1; };
        const int a = d(s[i]), b = d(s[i + 1]);
        if (a < 0 || b < 0)
            return false;
        out.push_back(static_cast<u8>(a * 16 + b));
    }
    return true;
}

// Loads the dump `seq` (-1 = the last complete one) from a log text. Checks the numbering, the line count and the CRC.
inline bool LoadDump(const std::string& text, int seq, Dump& d, std::string& err) {
    std::map<int, std::map<std::size_t, std::string>> by_seq;
    std::map<int, std::size_t> total;
    std::istringstream is(text);
    std::string line;
    while (std::getline(is, line)) {
        const std::size_t at = line.find("objdump ");
        if (at == std::string::npos)
            continue;
        int s = 0;
        unsigned long i = 0, n = 0;
        int used = 0;
        if (std::sscanf(line.c_str() + at, "objdump %d %lu/%lu %n", &s, &i, &n, &used) < 3 || used == 0)
            continue;
        std::string body = line.substr(at + static_cast<std::size_t>(used));
        while (!body.empty() && (body.back() == '\r' || body.back() == '\n'))
            body.pop_back();
        by_seq[s][i] = body;
        total[s] = n;
    }
    int pick = seq;
    if (pick < 0)
        for (const auto& kv : by_seq)
            if (kv.second.size() == total[kv.first])
                pick = kv.first;
    if (pick < 0 || !by_seq.count(pick)) {
        err = "no complete dump found";
        return false;
    }
    const auto& m = by_seq[pick];
    if (m.size() != total[pick]) {
        err = "dump " + std::to_string(pick) + ": " + std::to_string(m.size()) + " of " + std::to_string(total[pick]) + " lines";
        return false;
    }
    std::string all;
    std::size_t k = 0;
    for (const auto& kv : m) {
        if (kv.first != k++) {
            err = "dump " + std::to_string(pick) + ": line " + std::to_string(k - 1) + " is missing";
            return false;
        }
    }
    d = Dump{};
    d.seq = pick;
    for (std::size_t i = 0; i + 1 < m.size(); ++i)
        all += m.at(i) + "\n";
    char crc[32];
    std::snprintf(crc, sizeof crc, "%08x", static_cast<unsigned>(~Crc32(all)));
    const std::string& last = m.at(m.size() - 1);
    if (last.rfind("end crc ", 0) != 0 || last.substr(8, 8) != crc) {
        err = "dump " + std::to_string(pick) + ": checksum " + crc + " does not match the end line '" + last + "'";
        return false;
    }
    for (std::size_t i = 0; i + 1 < m.size(); ++i) {
        const std::string& b = m.at(i);
        std::istringstream ls(b);
        std::string kind;
        ls >> kind;
        if (kind == "hdr") {
            std::string t, main, gp;
            int hero = 0, use = 0;
            unsigned long places = 0;
            ls >> t >> t >> main >> t >> gp >> t >> hero >> d.in.hx >> d.in.hy >> d.in.hz >> t >> use >> t >> places;
            d.in.main_base = std::stoull(main, nullptr, 16);
            d.in.gp = std::stoull(gp, nullptr, 16);
            d.in.hero_ok = hero != 0;
            d.in.use_locations = use != 0;
            for (unsigned long p = 0; p < places; ++p) {
                std::string xyz;
                ls >> xyz;
                Place pl;
                if (std::sscanf(xyz.c_str(), "%f,%f,%f", &pl.x, &pl.y, &pl.z) == 3)
                    d.in.list.push_back(pl);
            }
        } else if (kind == "blk") {
            std::string addr, hex;
            std::size_t n = 0;
            ls >> addr >> n >> hex;
            std::vector<u8> bytes;
            if (!HexVal(hex, bytes) || bytes.size() != n) {
                err = "dump " + std::to_string(pick) + ": block " + addr + " has bad hex";
                return false;
            }
            d.mem.Write(std::stoull(addr, nullptr, 16), bytes.data(), bytes.size());
            ++d.blocks;
            d.block_bytes += n;
        } else if (kind == "gridhdr") {
            std::string t;
            ls >> t >> d.grid_rows;
        } else if (kind == "grid") {
            long long y = 0, w = 0;
            ls >> y >> w;
            d.grid_w[y] = w;
            std::string run;
            while (ls >> run) {
                long long x0 = 0, n = 0;
                int v = 0;
                if (std::sscanf(run.c_str(), "%lld+%lld=%d", &x0, &n, &v) == 3)
                    d.grid[y].push_back({{x0, n}, v});
            }
        } else if (kind == "res") {
            std::string t;
            int ok = 0, lh = 0;
            ls >> t >> ok >> d.rx >> d.ry >> d.rz >> t >> lh >> t >> d.res_region;
            d.res_ok = ok != 0;
            d.res_list_here = lh != 0;
        } else if (kind == "resl") {
            d.res_lines.push_back(b.substr(5));
        } else if (kind == "refused") {
            err = "dump " + std::to_string(pick) + " was refused: " + b;
            return false;
        }
    }
    d.in.rd = [&d](u64 at, void* out, std::size_t n) { return d.mem.Read(at, out, n); };
    return true;
}

// Rebuilds the grid from its compressed lines into fresh memory and points O+0x608 at it (so the hero can be moved to a cell the dump's run did not look at).
inline bool RebuildGrid(Dump& d, std::string& err) {
    if (d.grid_rows <= 0) {
        err = "the dump has no grid lines";
        return false;
    }
    u64 O = 0;
    if (!d.mem.Read(d.in.gp + 0x488, &O, 8)) {
        err = "GameBP+0x488 is not in the dump";
        return false;
    }
    long long widest = 0;
    for (const auto& kv : d.grid_w)
        widest = std::max(widest, kv.second);
    u64 next = 0x600000000000ull;
    const u64 rows_at = next;
    next += static_cast<u64>(d.grid_rows) * 24;
    for (long long y = 0; y < d.grid_rows; ++y) {
        const long long w = d.grid_w.count(y) ? d.grid_w[y] : widest;
        std::vector<u16> vals(static_cast<std::size_t>(w), 0);
        if (d.grid.count(y))
            for (const auto& r : d.grid[y])
                for (long long x = r.first.first; x < r.first.first + r.first.second && x < w; ++x)
                    vals[static_cast<std::size_t>(x)] = static_cast<u16>(r.second);
        const u64 data = next;
        next += static_cast<u64>(w) * 2 + 16;
        if (w > 0)
            d.mem.Write(data, vals.data(), vals.size() * 2);
        d.mem.Put<u64>(rows_at + 24 * static_cast<u64>(y), data);
        d.mem.Put<u64>(rows_at + 24 * static_cast<u64>(y) + 8, data + static_cast<u64>(w) * 2);
        d.mem.Put<u64>(rows_at + 24 * static_cast<u64>(y) + 16, data + static_cast<u64>(w) * 2);
    }
    d.mem.Put<u64>(O + 0x608, rows_at);
    d.mem.Put<u64>(O + 0x610, rows_at + static_cast<u64>(d.grid_rows) * 24);
    d.mem.Put<u64>(O + 0x618, rows_at + static_cast<u64>(d.grid_rows) * 24);
    return true;
}

// True when Compute on the dump's memory gives what the run logged.
inline bool SameResult(const Dump& d, const Out& o) {
    if (o.ok != d.res_ok || o.list_here != d.res_list_here || o.region_id != d.res_region || o.lines != d.res_lines)
        return false;
    return !o.ok || (F9(o.x) == F9(d.rx) && F9(o.y) == F9(d.ry) && F9(o.z) == F9(d.rz));
}

} // namespace McdPath
