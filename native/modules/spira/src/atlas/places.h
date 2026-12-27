#pragma once

namespace spira::atlas {

// A marker identifies a facility in the room. It does not guarantee that
// its attendant is present, a route is open, or an event has finished.
enum Poi : unsigned {
    Save = 1, Shop = 2, Inn = 4, Transport = 8, Landmark = 16
};

struct Place {
    int room;          // canonical room, shared by variants of the same place
    int x, y;          // local schematic, 0..1000, top left origin
    const char* name;
    unsigned poi;      // use services() to account for conditional markers
};
struct Link { int a, b; }; // indexes into this region's places
struct Region {
    const char* name;
    int x, y;          // world schematic, or -1,-1 for an inset
    const Place* places;
    int count;
    const Link* links;
    int link_count;
};

int region_count(bool x2);
const Region* region(bool x2, int index);

// ID spaces overlap. Never fall through to the other game's table.
// Unrecognized rooms return false with both indexes reset to -1.
bool locate(bool x2, int room, int& region_index, int& place_index);
unsigned services(bool x2, int room, int story, int chapter);

}  // namespace spira::atlas
