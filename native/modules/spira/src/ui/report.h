#pragma once
#include "live.h"
#include <array>
#include <cstdint>
#include <memory>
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
    static constexpr int capacity=5;
    BattleReport current,latest;
    int completed() const;
    const BattleReport* past(int age) const;
    // A boundary resets the report selection and the party page.
    bool observe(const Frame& before,const Frame& after,bool gap);
private:
    // The renderer copies the journal each time it queues a frame. Share
    // immutable older fights instead of copying every member's two strings.
    std::array<std::shared_ptr<const BattleReport>,capacity-1> older{};
    uint64_t next_revision=0;
};
} // namespace spira::ui
