#include "scene.h"

namespace spira::atlas {
namespace {
int priority(Sign s){
    switch(s){
    case Sign::Player:return 0;
    case Sign::Shop:case Sign::Save:case Sign::Inn:case Sign::Travel:return 1;
    case Sign::Talk:return 2;
    case Sign::Door:case Sign::Exit:return 3;
    case Sign::Person:return 4;
    }
    return 4;
}
int radius(const Marker& p){
    switch(priority(p.sign)){
    case 0:return 27;
    case 1:return p.services&&(p.services&(p.services-1))?29:21;
    case 2:return 18;
    case 3:return 15;
    default:return 13;
    }
}
} // namespace
void Markers::arrange(){
    // Keep the arrow on the actor. Labels for services hover above their
    // anchors. For dense groups use short leaders rather than covering a
    // neighbour. Preserve table order so the arrows can always cycle them.
    if(count<1||count>int(items.size()))return;
    int order[Scene::capacity+1],n=0;
    for(int group=0;group<=4;++group)for(int i=0;i<count;++i){
        Marker& item=items[i];
        if(priority(item.sign)!=group)continue;
        if(item.origin.x<0)item.origin=item.center;
        const auto base=item.origin;
        item.center=base;
        const int r=radius(item);
        int best=-100000;
        auto try_at=[&](int dx,int dy){
            const Point at{base.x+dx,base.y+dy};
            if(at.x<29||at.y<29||at.x>width-29||at.y>height-29||
               (at.x<293+r&&at.y<52+r))return false;
            int room=100000;
            for(int j=0;j<n;++j){
                const auto& prev=items[order[j]];
                const int u=at.x-prev.center.x,v=at.y-prev.center.y;
                const int gap=r+radius(prev)+4;
                room=std::min(room,u*u+v*v-gap*gap);
            }
            if(room>best){item.center=at;best=room;}
            return room>=0;
        };
        if(group!=0){
            bool ok=group!=1&&try_at(0,0);
            // Favour vertically aligned callouts. No animation or random
            // placement, even if several exits occupy exactly the same spot.
            for(int d:{group==1?34:30,54,78,100}){
                if(ok)break;
                int e=(d*71+50)/100;
                ok=try_at(0,-d)||try_at(e,-e)||try_at(-e,-e)||
                   try_at(d,0)||try_at(-d,0)||try_at(e,e)||try_at(-e,e)||try_at(0,d);
            }
        }
        order[n++]=i;
    }
}

bool Markers::matches(const Chart& c)const{
    return c.inside()&&c.x2()==sequel&&c.raw_room()==location;
}
int Markers::index(int id)const{
    for(int i=0;i<count;++i)if(items[i].id==id)return i;
    return -1;
}
int Markers::pick(std::int64_t payload,const Camera& camera)const{
    Point at;
    if(!camera.project(payload,at))return -1;
    const int radius=std::max(15,int(40/camera.zoom));
    int key=-1,best=radius*radius+1;
    for(int i=0;i<count;++i){
        auto point=items[i].center;
        const int dx=point.x-at.x,dy=point.y-at.y,d=dx*dx+dy*dy;
        if(d<best){key=items[i].id;best=d;}
    }
    return key;
}
int Markers::step(int current,int direction)const{
    if(count<=1||(direction!=1&&direction!=-1))return -1;
    const auto chosen=std::max(0,index(current));
    return items[(chosen+direction+count)%count].id;
}
} // namespace spira::atlas
