#pragma once

#include "dsmod_module_abi.h"
#include <array>
#include <cstddef>
#include <cstdint>
#include <vector>

namespace spira::atlas {

struct FloorPoint { int x, y; };

struct FloorTriangle {
    FloorPoint a, b, c;
    unsigned edges; // perimeter bits AB = 1, BC = 2, CA = 4
};

// An on-demand, single-room schematic. Fit its square to the panel with one
// scale for both axes. Points are in [0,1000], origin top left. A neutral
// field view points +X right and +Z up. No camera or compass is implied.
struct FloorPlan {
    // Large road surfaces are only materialized on demand. The bound
    // applies to the source before any filtering or allocation.
    static constexpr int capacity = 4608;
    std::vector<FloorTriangle> triangles;
    int count = 0;
    bool authored = false; // false for a sole verified walk layer

    // Give the actual event room, never its display alias. Only request the
    // current, confirmed visit. A failed load clears the previous result.
    static bool can_load(bool x2, int raw_room);
    bool load(const EdenDsmodHostApi* host, bool x2, int raw_room);
    // Coordinates in the original actor's field units. Ignore vertical Y.
    // An out-of-bounds or non-finite point is omitted, never pinned to an edge.
    bool project(float field_x, float field_z, FloorPoint& out) const;
    // Call only for a currently visible door worker. -1 includes dynamic
    // or ambiguous transitions. Gate destination labels on visited state.
    int destination(int active_worker) const;
    // Roles are potential services. Only show a live, enabled worker.
    // A stationary service trigger needs the same active check as an NPC.
    bool shop_worker(int id) const;
    bool inn_worker(int id) const;
    int service_trigger_count() const;
    int service_trigger(int index) const;
    void reset();

private:
    struct Field {
        char stem[7], file[17], event[9];
        unsigned slot, script;
    };
    struct Door { int worker, room; };
    Door doors_[64]{};
    int door_count_ = 0;
    struct Service { int worker; bool fixed, shop, rest; };
    Service services_[16]{};
    int service_count_ = 0;
    void read_event(const std::uint8_t* file, std::size_t length);
    // Only the active game's short scene keys, no file contents retained.
    std::array<Field, 400> keys_{};
    decltype(EdenDsmodHostApi::read_romfs) reader_ = nullptr;
    void* owner_ = nullptr;
    bool sequel_ = false, indexed_ = false;
    int cached_ = -1;
    double center_x_ = 0, center_z_ = 0, scale_ = 0;
};

} // namespace spira::atlas
