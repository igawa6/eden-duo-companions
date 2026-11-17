// SPDX-FileCopyrightText: Copyright 2026 Eden DSMod fork
// SPDX-License-Identifier: GPL-3.0-or-later

#include "xc3_probe.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <functional>
#include <map>
#include <sstream>
#include <vector>

#include <sys/stat.h>

#include <fmt/format.h>

#include "core/mods/modules/dsmod_module_sdk.h"
#include "xc3_layout.h"

namespace xc3 {
namespace {
using namespace dsmod_sdk::int_types;

constexpr u64 Page = 0x1000;
constexpr u64 Block = 0x200000;
constexpr u64 SpaceEnd = u64(1) << 39;

struct Range {
    u64 begin, end;
};
std::vector<Range> g_ranges;

/// Mapped guest memory outside the main image, in 2 MiB blocks (the game's allocations are
/// not all inside get_heap_begin..end under NCE).
const std::vector<Range>& Ranges(const EdenDsmodHostApi& host) {
    if (!g_ranges.empty())
        return g_ranges;
    for (u64 a = Block; a < SpaceEnd; a += Block) {
        if (dsmod_sdk::InMain(host.main_base, host.main_size, a, 1) ||
            !host.is_mapped(host.userdata, a, Page))
            continue;
        if (!g_ranges.empty() && g_ranges.back().end == a)
            g_ranges.back().end = a + Block;
        else
            g_ranges.push_back({a, a + Block});
    }
    return g_ranges;
}

/// Calls `fn(address, bytes)` for every readable 4 KiB page of mapped memory (and the main
/// image when asked).
void ForEachPage(const EdenDsmodHostApi& host, bool include_main,
                 const std::function<void(u64, const u8*)>& fn) {
    const auto walk = [&](u64 begin, u64 end) {
        for (u64 a = begin & ~(Page - 1); a < end; a += Page)
            if (const u8* p = host.get_read_pointer(host.userdata, a, Page))
                fn(a, p);
    };
    for (const Range& r : Ranges(host))
        walk(r.begin, r.end);
    if (include_main)
        walk(host.main_base, host.main_base + host.main_size);
}

std::string Where(const EdenDsmodHostApi& host, u64 a) {
    if (dsmod_sdk::InMain(host.main_base, host.main_size, a, 1))
        return fmt::format("main+{:X}", a - host.main_base);
    return fmt::format("{:X}", a);
}

u64 Read64(const EdenDsmodHostApi& host, u64 a) {
    u64 v = 0;
    return dsmod_sdk::ReadGuest<dsmod_sdk::MissingIsMapped::Reject>(host, a, &v, 8) ? v : 0;
}

std::string VtableName(const EdenDsmodHostApi& host, u64 obj) {
    const u64 vt = obj ? Read64(host, obj) : 0;
    return vt ? Where(host, vt) : "-";
}

std::string Movers(const EdenDsmodHostApi& host) {
    const u64 vt = host.main_base + layout::MoverVtable;
    std::string out;
    int n = 0;
    ForEachPage(host, false, [&](u64 a, const u8* p) {
        for (u64 o = 0; o < Page; o += 8) {
            u64 v;
            std::memcpy(&v, p + o, 8);
            if (v != vt)
                continue;
            const u64 c = a + o;
            float pos[4]{};
            if (!dsmod_sdk::ReadGuest<dsmod_sdk::MissingIsMapped::Reject>(
                    host, c + layout::MoverPosition, pos, sizeof pos))
                continue;
            const u64 o1 = Read64(host, c + layout::MoverOwner);
            const u64 o2 = o1 ? Read64(host, o1 + 0x10) : 0;
            out += fmt::format("{:X} pos {:.2f} {:.2f} {:.2f} {:.2f} owner {:X} [{}] owner2 {:X} [{}]\n",
                               c, pos[0], pos[1], pos[2], pos[3], o1, VtableName(host, o1), o2,
                               VtableName(host, o2));
            if (++n >= 400)
                return;
        }
    });
    return fmt::format("{} movers\n", n) + out;
}

std::string Pointers(const EdenDsmodHostApi& host, u64 target, u64 span) {
    std::string out;
    int n = 0;
    ForEachPage(host, true, [&](u64 a, const u8* p) {
        for (u64 o = 0; o < Page && n < 256; o += 8) {
            u64 v;
            std::memcpy(&v, p + o, 8);
            if (v <= target && target - v <= span) {
                out += fmt::format("{} -> {:X} (+{:X})\n", Where(host, a + o), v, target - v);
                ++n;
            }
        }
    });
    return fmt::format("{} slots\n", n) + out;
}

std::string Strings(const EdenDsmodHostApi& host, const std::string& text) {
    std::string out;
    int n = 0;
    ForEachPage(host, true, [&](u64 a, const u8* p) {
        for (u64 o = 0; o + text.size() <= Page && n < 64; ++o)
            if (std::memcmp(p + o, text.data(), text.size()) == 0) {
                char s[48]{};
                host.read_memory(host.userdata, a + o, s, sizeof s - 1);
                for (char& ch : s)
                    if (ch && (ch < 32 || ch > 126))
                        ch = '.';
                out += fmt::format("{} \"{}\"\n", Where(host, a + o), s);
                ++n;
            }
    });
    return fmt::format("{} hits\n", n) + out;
}

bool Plausible(const float* v) {
    for (int i = 0; i < 3; ++i)
        if (!std::isfinite(v[i]) || std::fabs(v[i]) > 20000.0f)
            return false;
    return v[0] != 0.0f || v[2] != 0.0f;
}

float Distance(const float* a, const float* b) {
    const float dx = a[0] - b[0], dy = a[1] - b[1], dz = a[2] - b[2];
    return std::sqrt(dx * dx + dy * dy + dz * dz);
}

std::vector<u64> g_candidates;

std::string Near(const EdenDsmodHostApi& host, const float* from, float lo, float hi) {
    g_candidates.clear();
    ForEachPage(host, true, [&](u64 a, const u8* p) {
        for (u64 o = 0; o + 12 <= Page; o += 4) {
            float v[3];
            std::memcpy(v, p + o, 12);
            if (!Plausible(v))
                continue;
            const float d = Distance(v, from);
            if (d >= lo && d <= hi && g_candidates.size() < (4u << 20))
                g_candidates.push_back(a + o);
        }
    });
    return fmt::format("{} candidates\n", g_candidates.size());
}

std::string Refine(const EdenDsmodHostApi& host, const float* from, float lo, float hi) {
    std::vector<u64> kept;
    for (const u64 a : g_candidates) {
        float v[3];
        if (dsmod_sdk::ReadGuest<dsmod_sdk::MissingIsMapped::Reject>(host, a, v, 12) &&
            Plausible(v)) {
            const float d = Distance(v, from);
            if (d >= lo && d <= hi)
                kept.push_back(a);
        }
    }
    g_candidates = std::move(kept);
    return fmt::format("{} candidates\n", g_candidates.size());
}

std::string Candidates(const EdenDsmodHostApi& host, const float* from, size_t n) {
    std::string out;
    for (size_t i = 0; i < g_candidates.size() && i < n; ++i) {
        float v[3]{};
        dsmod_sdk::ReadGuest<dsmod_sdk::MissingIsMapped::Reject>(host, g_candidates[i], v, 12);
        out += fmt::format("{} {:.2f} {:.2f} {:.2f} d {:.1f}\n", Where(host, g_candidates[i]), v[0],
                           v[1], v[2], Distance(v, from));
    }
    return out;
}

/// Map points (xc3_layout.h): a count per kind, and the points of `kind` (all when 0).
std::string Points(const EdenDsmodHostApi& host, u32 kind) {
    const u64 vt = host.main_base + layout::PointVtable;
    std::map<u32, int> kinds;
    std::string out;
    int listed = 0;
    ForEachPage(host, false, [&](u64 a, const u8* p) {
        for (u64 o = 0; o + 0x20 <= Page; o += 8) {
            u64 v;
            std::memcpy(&v, p + o, 8);
            if (v != vt)
                continue;
            float pos[4];
            u32 k, extra[2];
            std::memcpy(pos, p + o + layout::PointPosition, 16);
            std::memcpy(&k, p + o + layout::PointKind, 4);
            if (!Plausible(pos) || pos[3] != 0.0f)
                continue;
            ++kinds[k];
            if ((kind == 0 || k == kind) && listed < 200 && o + 0x30 <= Page) {
                std::memcpy(extra, p + o + 0x28, 8);
                out += fmt::format("{:X} kind {:X} pos {:.1f} {:.1f} {:.1f} +28 {:X} {:X}\n",
                                   a + o, k, pos[0], pos[1], pos[2], extra[0], extra[1]);
                ++listed;
            }
        }
    });
    std::string head;
    for (const auto& [k, n] : kinds)
        head += fmt::format("kind {:X}: {}\n", k, n);
    return head + out;
}

/// scan / keep / fscan / fkeep: a value search narrowed over several game states.
struct ScanHit {
    u64 address;
    u64 value; ///< the bits last seen (a float's in the low 32 for fscan)
};
std::vector<ScanHit> g_scan;
u64 g_scan_width = 4;
bool g_scan_float = false;
constexpr size_t ScanCap = 6u << 20;

std::string ScanStart(const EdenDsmodHostApi& host, u64 width, bool is_float, u64 value, float lo,
                      float hi) {
    g_scan.clear();
    g_scan_width = width;
    g_scan_float = is_float;
    ForEachPage(host, true, [&](u64 a, const u8* p) {
        for (u64 o = 0; o + width <= Page && g_scan.size() < ScanCap; o += width) {
            u64 v = 0;
            std::memcpy(&v, p + o, width);
            if (is_float) {
                float f;
                std::memcpy(&f, p + o, 4);
                if (!(f >= lo && f <= hi))
                    continue;
            } else if (v != value)
                continue;
            g_scan.push_back({a + o, v});
        }
    });
    return fmt::format("{} hits{}\n", g_scan.size(), g_scan.size() >= ScanCap ? " (capped)" : "");
}

/// Keeps the hits whose value now passes `keep(old, now)`, remembering the new values.
template <typename F>
std::string ScanKeep(const EdenDsmodHostApi& host, F&& keep) {
    std::vector<ScanHit> kept;
    for (const ScanHit& h : g_scan) {
        u64 v = 0;
        if (!dsmod_sdk::ReadGuest<dsmod_sdk::MissingIsMapped::Reject>(host, h.address, &v,
                                                                      g_scan_width))
            continue;
        if (keep(h.value, v))
            kept.push_back({h.address, v});
    }
    g_scan = std::move(kept);
    return fmt::format("{} hits\n", g_scan.size());
}

std::string ScanList(const EdenDsmodHostApi& host, size_t n) {
    std::string out;
    for (size_t i = 0; i < g_scan.size() && i < n; ++i) {
        const ScanHit& h = g_scan[i];
        if (g_scan_float) {
            float f;
            const u32 bits = u32(h.value);
            std::memcpy(&f, &bits, 4);
            out += fmt::format("{} {:.4g}\n", Where(host, h.address), f);
        } else
            out += fmt::format("{} {:X}\n", Where(host, h.address), h.value);
    }
    return fmt::format("{} hits\n", g_scan.size()) + out;
}

std::string Hex(const EdenDsmodHostApi& host, u64 a, u64 len) {
    len = std::min<u64>(len, 0x1000);
    std::string out;
    for (u64 o = 0; o < len; o += 16) {
        u8 b[16]{};
        if (!dsmod_sdk::ReadGuest<dsmod_sdk::MissingIsMapped::Reject>(host, a + o, b, 16)) {
            out += fmt::format("{:X}: unmapped\n", a + o);
            break;
        }
        float f[4];
        u64 q[2];
        std::memcpy(f, b, 16);
        std::memcpy(q, b, 16);
        out += fmt::format("{:X}:", a + o);
        for (u8 c : b)
            out += fmt::format(" {:02X}", c);
        out += fmt::format("  {:.3g} {:.3g} {:.3g} {:.3g}  {} {}\n", f[0], f[1], f[2], f[3],
                           Where(host, q[0]), Where(host, q[1]));
    }
    return out;
}
} // namespace

std::string Probe::Run(const EdenDsmodHostApi& host, const std::string& line) {
    std::istringstream in(line);
    std::string cmd, arg;
    in >> cmd;
    const auto hex = [&](u64 fallback) {
        std::string s;
        if (!(in >> s))
            return fallback;
        return u64(std::strtoull(s.c_str(), nullptr, 16));
    };
    if (cmd == "movers")
        return Movers(host);
    if (cmd == "ptr") {
        const u64 a = hex(0);
        return Pointers(host, a, hex(0x400));
    }
    if (cmd == "str") {
        std::getline(in >> std::ws, arg);
        return arg.empty() ? "str needs text\n" : Strings(host, arg);
    }
    if (cmd == "hex") {
        const u64 a = hex(0);
        return Hex(host, a, hex(0x100));
    }
    if (cmd == "near" || cmd == "refine" || cmd == "cands") {
        float from[4]{};
        if (!picked_ || !dsmod_sdk::ReadGuest<dsmod_sdk::MissingIsMapped::Reject>(
                            host, picked_ + layout::MoverPosition, from, sizeof from))
            return "pick a component first\n";
        float lo = 0, hi = 0;
        if (cmd == "cands") {
            size_t n = 40;
            in >> n;
            return fmt::format("from {:.2f} {:.2f} {:.2f}\n", from[0], from[1], from[2]) +
                   Candidates(host, from, n);
        }
        if (!(in >> lo >> hi))
            return cmd + " needs <min> <max>\n";
        return cmd == "near" ? Near(host, from, lo, hi) : Refine(host, from, lo, hi);
    }
    if (cmd == "auto") {
        const u64 vt = host.main_base + layout::MoverVtable;
        const u64 player_vt = host.main_base + layout::PlayerOwnerVtable;
        std::string out;
        ForEachPage(host, false, [&](u64 a, const u8* p) {
            for (u64 o = 0; o < Page; o += 8) {
                u64 v;
                std::memcpy(&v, p + o, 8);
                if (v != vt)
                    continue;
                const u64 o1 = Read64(host, a + o + layout::MoverOwner);
                const u64 o2 = o1 ? Read64(host, o1 + 0x10) : 0;
                if (o2 && Read64(host, o2) == player_vt) {
                    picked_ = a + o;
                    out += fmt::format("picked {:X}\n", picked_);
                }
            }
        });
        return out.empty() ? "no player component\n" : out;
    }
    if (cmd == "objs")
        return Points(host, u32(hex(0)));
    if (cmd == "find") {
        const u64 width = hex(4), value = hex(0);
        if (width != 1 && width != 2 && width != 4 && width != 8)
            return "find needs width 1, 2, 4 or 8\n";
        std::string out;
        int n = 0;
        ForEachPage(host, true, [&](u64 a, const u8* p) {
            for (u64 o = 0; o + width <= Page && n < 200; o += width) {
                u64 v = 0;
                std::memcpy(&v, p + o, width);
                if (v == value) {
                    out += Where(host, a + o) + "\n";
                    ++n;
                }
            }
        });
        return fmt::format("{} hits\n", n) + out;
    }
    if (cmd == "scan") {
        const u64 width = hex(4), value = hex(0);
        if (width != 1 && width != 2 && width != 4 && width != 8)
            return "scan needs width 1, 2, 4 or 8\n";
        return ScanStart(host, width, false, value, 0, 0);
    }
    if (cmd == "fscan") {
        float lo = 0, hi = 0;
        if (!(in >> lo >> hi))
            return "fscan needs <min> <max>\n";
        return ScanStart(host, 4, true, 0, lo, hi);
    }
    if (cmd == "keep") {
        const u64 value = hex(0);
        return ScanKeep(host, [&](u64, u64 now) { return now == value; });
    }
    if (cmd == "kchg" || cmd == "ksame")
        return ScanKeep(host, [&](u64 old, u64 now) { return (old != now) == (cmd == "kchg"); });
    if (cmd == "fkeep") {
        // fkeep inc | dec | same | chg
        in >> arg;
        const auto f = [](u64 bits) {
            float v;
            const u32 b = u32(bits);
            std::memcpy(&v, &b, 4);
            return v;
        };
        return ScanKeep(host, [&](u64 old, u64 now) {
            const float a = f(old), b = f(now);
            return arg == "inc" ? b > a : arg == "dec" ? b < a : arg == "same" ? a == b : a != b;
        });
    }
    if (cmd == "slist") {
        size_t n = 60;
        in >> n;
        return ScanList(host, n);
    }
    if (cmd == "rfile") {
        in >> arg;
        const auto bytes = read_file ? read_file(arg) : std::nullopt;
        if (!bytes)
            return "rfile: not found\n";
        std::string name = arg;
        std::replace(name.begin(), name.end(), '/', '_');
        ::mkdir((dir_ + "/rfile").c_str(), 0775);
        std::FILE* f = std::fopen((dir_ + "/rfile/" + name).c_str(), "wb");
        if (!f)
            return "rfile: cannot write\n";
        std::fwrite(bytes->data(), 1, bytes->size(), f);
        std::fclose(f);
        return fmt::format("rfile {} bytes\n", bytes->size());
    }
    if (cmd == "rescan") {
        g_ranges.clear();
        return fmt::format("{} ranges\n", Ranges(host).size());
    }
    if (cmd == "bytes") {
        std::string pat_hex;
        in >> pat_hex;
        const u64 align = std::max<u64>(hex(1), 1);
        std::vector<u8> pat;
        for (size_t i = 0; i + 1 < pat_hex.size(); i += 2)
            pat.push_back(u8(std::strtoul(pat_hex.substr(i, 2).c_str(), nullptr, 16)));
        if (pat.empty() || pat.size() > Page)
            return "bytes needs a hex pattern\n";
        std::string out;
        int n = 0;
        ForEachPage(host, true, [&](u64 a, const u8* p) {
            for (u64 o = 0; o + pat.size() <= Page && n < 200; o += align)
                if (std::memcmp(p + o, pat.data(), pat.size()) == 0) {
                    out += Where(host, a + o) + "\n";
                    ++n;
                }
        });
        return fmt::format("{} hits\n", n) + out;
    }
    if (cmd == "dumpall" || cmd == "dumpr") {
        if (!dump_.empty())
            return "dump already running\n";
        if (cmd == "dumpr") {
            const u64 b = hex(0) & ~(Page - 1), e = hex(0);
            if (e <= b)
                return "dumpr needs <begin> <end>\n";
            dump_.push_back({b, e});
        } else {
            for (const Range& r : Ranges(host))
                dump_.push_back({r.begin, r.end});
            dump_.push_back({host.main_base, host.main_base + host.main_size});
        }
        dump_index_ = 0;
        dump_cursor_ = dump_[0].begin;
        mkdir((dir_ + "/dump").c_str(), 0775);
        std::remove((dir_ + "/dump/index").c_str());
        u64 total = 0;
        for (const DumpRange& r : dump_)
            total += r.end - r.begin;
        return fmt::format("dumping {} ranges, {} MiB\n", dump_.size(), total >> 20);
    }
    if (cmd == "pick") {
        picked_ = hex(0);
        return fmt::format("picked {:X}\n", picked_);
    }
    if (cmd == "goal") {
        goal_ = hex(0);
        return fmt::format("goal {:X}\n", goal_);
    }
    if (cmd == "area") {
        in >> area_;
        return fmt::format("area {}\n", area_);
    }
    if (cmd == "info") {
        g_ranges.clear();
        std::string out = fmt::format("main {:X} size {:X} heap {:X}..{:X}\n", host.main_base,
                                      host.main_size, host.get_heap_begin(host.userdata),
                                      host.get_heap_end(host.userdata));
        u64 total = 0;
        for (const Range& r : Ranges(host)) {
            out += fmt::format("  mapped {:X}..{:X} ({} MiB)\n", r.begin, r.end,
                               (r.end - r.begin) >> 20);
            total += r.end - r.begin;
        }
        return out + fmt::format("  total {} MiB\n", total >> 20);
    }
    return fmt::format("unknown command '{}'\n", cmd);
}

Probe::~Probe() {
    if (dump_file_)
        std::fclose(dump_file_);
}

void Probe::DumpStep(const EdenDsmodHostApi& host) {
    static const std::vector<u8> zeros(Page);
    for (u64 written = 0; written < (32u << 20) && dump_index_ < dump_.size();) {
        const DumpRange& r = dump_[dump_index_];
        if (!dump_file_) {
            dump_file_ = std::fopen(fmt::format("{}/dump/{:X}.bin", dir_, r.begin).c_str(), "wb");
            if (!dump_file_) {
                dump_.clear();
                return;
            }
        }
        const u8* p = host.get_read_pointer(host.userdata, dump_cursor_, Page);
        std::fwrite(p ? p : zeros.data(), 1, Page, dump_file_);
        written += Page;
        dump_cursor_ += Page;
        if (dump_cursor_ < r.end)
            continue;
        std::fclose(dump_file_);
        dump_file_ = nullptr;
        if (std::FILE* index = std::fopen((dir_ + "/dump/index").c_str(), "ab")) {
            std::fputs(fmt::format("{:X} {:X}\n", r.begin, r.end).c_str(), index);
            std::fclose(index);
        }
        if (++dump_index_ < dump_.size())
            dump_cursor_ = dump_[dump_index_].begin;
    }
    if (dump_index_ >= dump_.size()) {
        if (std::FILE* index = std::fopen((dir_ + "/dump/index").c_str(), "ab")) {
            std::fputs("done\n", index);
            std::fclose(index);
        }
        dump_.clear();
    }
}

void Probe::Tick(const EdenDsmodHostApi& host) {
    if (!dump_.empty())
        DumpStep(host);
    const u64 now = host.get_tick(host.userdata);
    if (now - last_poll_ < 60)
        return;
    last_poll_ = now;
    const std::string cmd_path = dir_ + "/cmd";
    std::FILE* f = std::fopen(cmd_path.c_str(), "rb");
    if (!f)
        return;
    std::string text;
    char buf[512];
    for (size_t n; (n = std::fread(buf, 1, sizeof buf, f)) > 0;)
        text.append(buf, n);
    std::fclose(f);
    std::remove(cmd_path.c_str());
    std::string out;
    std::istringstream lines(text);
    for (std::string line; std::getline(lines, line);)
        if (!line.empty() && line[0] != '#')
            out += "> " + line + "\n" + Run(host, line);
    out += "done\n";
    const std::string tmp = dir_ + "/out.tmp", final_path = dir_ + "/out";
    if (std::FILE* o = std::fopen(tmp.c_str(), "wb")) {
        std::fwrite(out.data(), 1, out.size(), o);
        std::fclose(o);
        std::rename(tmp.c_str(), final_path.c_str());
    }
}

} // namespace xc3
