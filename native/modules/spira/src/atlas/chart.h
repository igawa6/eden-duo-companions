#pragma once
#include "live.h"
#include "places.h"
#include <array>
#include <cstdint>

namespace spira::atlas {
// Only the picture moves. The menu, legend and buttons never leave the screen.
inline constexpr int left=44, top=258, width=1152, height=564;
struct Point { int x, y; }; // picture-relative pixels, before pan and zoom
struct Box {
    int x=0,y=0,w=0,h=0;
    bool intersects(Box b) const {
        return w>0&&b.w>0&&x<b.x+b.w&&x+w>b.x&&y<b.y+b.h&&y+h>b.y;
    }
    bool includes(Point p) const {
        return x<=p.x&&p.x<x+w&&y<=p.y&&p.y<y+h;
    }
};
using Labels=std::array<Box,64>;
// Stops run from the current place to the selection, inclusive. An
// empty trace means that no link chain is known from the current place.
struct Route {
    std::array<int,64> stops{};
    int count=0;
    int links()const{return count-1;}
};
struct Camera {
    double zoom=1, x=0, y=0;
    bool project(std::int64_t payload, Point& out) const;
    bool shows(Point at,int margin=28) const;
};

// Integers below 2^48 survive both the JSON and numeric paths of runtime 25.
// A bit is keyed by a canonical room ID, never by a row in a changing list.
struct Visits {
    static constexpr int bits=48, words=10, capacity=bits*words;
    std::array<std::uint64_t,words> data{};
    bool has(int room) const;
    bool record(int room);
    int count() const;
    bool beyond(const Visits&) const;
};

class Chart {
    bool sequel;
    int current=-1, at=-1, selected=-1, node=-1;
    int candidate=-1, last_time=-1, story=-1, chapter=-1;
    bool local=false, detached=false, interior=false, inspecting=false;
    int raw=-1;
    Visits journey;
    int first(int area) const;
    int next_service() const;
    void choose(int r, int i, bool detail);
    void start_over();
public:
    explicit Chart(bool x2) : sequel(x2) {}
    Visits saved;
    bool confirm=false, recalled=false;
    std::uint64_t revision=0;
    unsigned reset=0;
    bool x2() const {return sequel;}
    void observe(const Frame&,bool gap=false);
    void detach();
    void open();
    bool act(int command,const Camera& camera={});
    bool pick(std::int64_t payload, const Camera&);
    bool known(int r,int i) const;
    bool visited(int r) const {return first(r)>=0;}
    bool empty() const {return !(recalled?saved:journey).count();}
    bool has_memory() const {return saved.beyond(journey);}
    bool live() const {return current>=0;}
    int raw_room() const {return live()?raw:-1;}
    bool can_enter() const;
    bool inside() const {return interior&&live()&&local&&selected==current&&at==node;}
    int area() const {return local?selected:-1;}
    int focus() const {return local?node:selected;}
    int here() const {return local?(current==selected?at:-1):current;}
    int selection() const {return selected;}
    int room() const {return node;}
    int count() const;
    bool shown(int index) const;
    bool past(int index) const;
    int size() const;
    unsigned facilities(int r,int i) const;
    Route route() const;
    bool can_cycle_service()const{return next_service()>=0;}
    unsigned doorway(int raw_destination)const;
    const char* name(int index) const;
    Point position(int index) const;
    Point anchor() const;
    Labels labels() const;
};
} // namespace spira::atlas
