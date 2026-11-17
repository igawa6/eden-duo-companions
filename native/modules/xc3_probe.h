// SPDX-FileCopyrightText: Copyright 2026 Eden DSMod fork
// SPDX-License-Identifier: GPL-3.0-or-later

// Xenoblade Chronicles 3 development probe (XC3_PROBE builds only, never packaged for release).
// Polls <dir>/cmd once a second; each line is one command, results go to <dir>/out:
//   movers                 every movement component (xc3_layout.h): position, owners
//   ptr <addr> [span]      heap/main u64 slots holding a value in [addr - span, addr]
//   str <text>             heap addresses of an ASCII string (first 64)
//   hex <addr> <len>       hex dump (len <= 0x1000)
//   near <min> <max>       remember every float triple that far from the picked component
//   refine <min> <max>     keep the remembered triples still that far
//   cands [n]              list the remembered triples
//   objs [kind]            map points: count per kind, and the points of that kind (hex)
//   pick <addr>            publish that component's position as the map marker (overrides
//                          the locator)
//   goal <addr>            publish the float triple at addr as the goal marker (overrides)
//   area <floor>           publish that floor as the map area
//   find <width> <value>   addresses holding that 1/2/4/8-byte value (hex; first 200)
//   scan <width> <value>   remember every address holding that value (hex)
//   fscan <min> <max>      remember every float in that range
//   keep <value>           keep the remembered addresses now holding that value (hex)
//   kchg / ksame           keep those that changed / did not change since the last step
//   fkeep inc|dec|same|chg keep the floats that rose / fell / held / changed
//   slist [n]              list the remembered addresses and their values
//   rfile <path>           write that bf3.arh file (as the game sees it) to <dir>/rfile/
//   dumpall                write every mapped range (main too) to <dir>/dump/<begin>.bin, 32 MiB
//                          per tick; <dir>/dump/index lists "begin end" lines, "done" last
#pragma once

#include <cstdint>
#include <cstdio>
#include <functional>
#include <optional>
#include <string>
#include <vector>

#include "core/mods/dsmod_module_abi.h"

namespace xc3 {

class Probe {
public:
    explicit Probe(std::string dir) : dir_(std::move(dir)) {}
    ~Probe();
    void Tick(const EdenDsmodHostApi& host);
    /// The picked component (0 = none) and the forced floor ("" = none).
    std::uint64_t picked() const { return picked_; }
    std::uint64_t goal() const { return goal_; }
    const std::string& area() const { return area_; }
    /// rfile's reader: a bf3.arh path's bytes, or nothing.
    std::function<std::optional<std::vector<std::uint8_t>>(const std::string&)> read_file;

private:
    std::string Run(const EdenDsmodHostApi& host, const std::string& line);
    void DumpStep(const EdenDsmodHostApi& host);

    std::string dir_;
    std::uint64_t picked_ = 0, goal_ = 0, last_poll_ = 0;
    std::string area_;
    /// dumpall: ranges still to write, the current file and its position.
    struct DumpRange {
        std::uint64_t begin, end;
    };
    std::vector<DumpRange> dump_;
    std::size_t dump_index_ = 0;
    std::uint64_t dump_cursor_ = 0;
    std::FILE* dump_file_ = nullptr;
};

} // namespace xc3
