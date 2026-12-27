#pragma once
#include "art.h"
#include "atlas/chart.h"

namespace spira::ui {
// Owned by the asset worker. The relief and the cloud cover stay still while
// a player inspects another marker or Peanuts zooms into the chart.
class MapArt {
    std::vector<uint32_t> paper;
    int key=-1;
    uint64_t discovered=0;
public:
    void draw(Canvas&,const atlas::Chart&);
};
} // namespace spira::ui
