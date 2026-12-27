#pragma once
#include "chart.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>

namespace spira::atlas {

// Entries in this transient view are copied by value. No pointers, positions
// or actor identifiers are saved to DSMod flags or a player's game.
enum class Sign : unsigned {
    Player, Door, Save, Shop, Inn, Travel, Person, Talk, Exit
};
struct Actor {
    int id=-1;
    float x=0,z=0;
    Sign sign=Sign::Person;
    bool stationary=false;
    bool operator==(Actor b) const {
        return id==b.id&&x==b.x&&z==b.z&&sign==b.sign&&stationary==b.stationary;
    }
};
struct Scene {
    static constexpr int capacity=48;
    Actor player{};
    float yaw=0;
    std::array<Actor,capacity> points{};
    int count=0, location=-1;
    bool sequel=false;
    bool valid(int raw,bool x2)const {
        return count>=0&&count<=capacity&&raw>0&&location==raw&&sequel==x2&&player.id>=0&&
               std::isfinite(player.x)&&std::isfinite(player.z)&&std::isfinite(yaw);
    }
    bool insert(Actor value){
        if(count<0||count>capacity||value.id<0||value.id==player.id||!std::isfinite(value.x)||!std::isfinite(value.z))
            return false;
        for(int i=0;i<count;i++)if(points[i].id==value.id){
            // A service is more useful than its generic doorway or a dot.
            if(points[i].sign==Sign::Person||points[i].sign==Sign::Door||
               (value.sign!=Sign::Person&&value.sign!=Sign::Talk))
                points[i]=value;
            return true;
        }
        if(count>=capacity)return false;
        points[count++]=value;
        return true;
    }
    bool operator==(const Scene& b) const {
        return count>=0&&count<=capacity&&location==b.location&&sequel==b.sequel&&count==b.count&&player==b.player&&
            yaw==b.yaw&&std::equal(points.begin(),points.begin()+count,b.points.begin());
    }
};

struct Marker {
    Point center;
    int id;
    Sign sign;
    unsigned services=0; // Known public facilities behind a visible door
    Point origin{-1,-1};
    bool lifted()const{
        return origin.x>=0&&(origin.x!=center.x||origin.y!=center.y);
    }
};
struct Markers {
    int location=-1, count=0;
    bool sequel=false;
    std::array<Marker,Scene::capacity+1> items{};
    // Only the current mounted layout can nominate stationary interaction
    // zones. This is a request to check live eligibility, never a position.
    int trigger_count=0;
    std::array<int,16> triggers{};
    void arrange();
    bool matches(const Chart& chart)const;
    int pick(std::int64_t payload,const Camera& camera)const;
    int step(int current,int direction)const;
    int index(int id)const;
};
} // namespace spira::atlas
