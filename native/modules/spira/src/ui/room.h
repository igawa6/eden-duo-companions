#pragma once
#include "art.h"
#include "atlas/scene.h"
#include "atlas/floor.h"

namespace spira::ui {
// Positions are projected only in the image worker. The small hit table
// returned to the input thread always belongs to the delivered frame.
class RoomArt {
    atlas::FloorPlan plan;
    std::vector<std::uint32_t> ground;
    int cached=-1;
    float zoom=1,offset_x=0,offset_y=0;
    void build(Canvas&,bool);
    atlas::Point project(atlas::FloorPoint p)const;
public:
    bool draw(Canvas&,const atlas::Chart&,const atlas::Scene&,
              const EdenDsmodHostApi*,atlas::Markers&);
};
} // namespace spira::ui
