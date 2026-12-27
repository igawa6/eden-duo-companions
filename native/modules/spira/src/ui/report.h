#pragma once
#include "live.h"
#include <array>
#include <cstdint>
#include <string>

namespace spira::ui {

// Deltas describe two visible readings. A decrease doesn't tell us who
// acted, and the samples can't recover changes that cancel each other out.
struct Changes {
    uint64_t lost=0, gained=0;
    bool measured=false;
    void add(uint32_t before,uint32_t after) {
        measured=true;
        if(before>after)lost+=before-after;
        else gained+=after-before;
    }
    void include(const Changes& other) {
        measured|=other.measured;
        lost+=other.lost;
        gained+=other.gained;
    }
};

struct BattleMember {
    std::string name,status;
    Changes hp,mp;
    uint32_t last_hp=0,last_mp=0;
    bool saw_ko=false,saw_defend=false;
    const Member* portrait(const Frame&) const;
};

struct BattleReport {
    std::array<BattleMember,10> members{};
    int count=0,seconds=0;
    bool timed=false,partial=false;
    uint64_t revision=0;
};

struct BattleReports {
    BattleReport current,latest;
    // Returns true at a boundary, when a pinned page no longer identifies
    // the same report. Keep only the current and most recent encounters.
    bool observe(const Frame& before,const Frame& after,bool gap);
private:
    uint64_t next_revision=0;
};
} // namespace spira::ui
