// All facts here come from the companion's authored index, with generated
// play clocks and memory. There is no device, save or game file access.
#include "atlas/memory.h"
#include <algorithm>
#include <cassert>
#include <cmath>
#include <cstdlib>
#include <cstring>
#include <iostream>
#include <map>
#include <string>

using namespace spira;
using namespace spira::atlas;

namespace {
int64_t tap(int x,int y){return (int64_t(x)<<32)|unsigned(y);}
Frame sample(bool sequel,int id,int seconds=12){
    Frame f;
    f.game=sequel?Game::X2:Game::X;
    f.count=1;f.location=id;f.play_seconds=seconds;
    return f;
}
void arrive(Chart& m,int room,int seconds=12){
    const auto f=sample(m.x2(),room,seconds);
    m.observe(f);m.observe(f);
    assert(m.live()&&m.here()>=0);
}
void camera(){
    Point p{};
    Camera v{2,35,100};
    assert(v.project(tap(200,130),p)&&p.x==135&&p.y==165);
    assert(v.shows(p)&&!v.shows({62,165})&&v.shows({63,165}));
    assert(!v.shows({135,127})&&v.shows({135,128}));
    assert(v.shows({583,354})&&!v.shows({584,354})&&!v.shows({583,355}));
    assert(v.shows({35,100},0)&&v.shows({610,381},0));
    assert(!v.shows({611,381},0)&&!v.shows({610,382},0));
    assert(!v.shows(p,-1));
    assert(!v.project(-1,p)&&!v.project(tap(0,height),p)&&!v.project(tap(width,0),p));
    v.x=HUGE_VAL;assert(!v.project(0,p)&&!v.shows(p));
    v.x=0;v.zoom=NAN;assert(!v.project(0,p)&&!v.shows(p));
    v.zoom=1;v.x=1000;assert(v.project(tap(345,110),p)&&p.x==345&&p.y==110);
    v.zoom=4;v.x=100000;v.y=100000;
    assert(v.project(tap(width-1,height-1),p)&&p.x==width-1&&p.y==height-1);
    assert(v.shows({width-28,height-28})&&!v.shows({width-27,height-28}));
}
void safety(bool sequel){
    Chart a(sequel);
    const int start=sequel?311:368,next=sequel?184:376;
    a.observe(sample(!sequel,start));
    a.observe(sample(!sequel,start));
    assert(!a.live()&&a.empty());
    a.observe(sample(sequel,next));
    a.observe(sample(sequel,start));
    assert(a.empty()&&!a.live());
    a.observe(sample(sequel,start),true);
    assert(a.empty());
    a.observe(sample(sequel,start));
    assert(a.live()&&a.count()==1&&a.area()>=0&&a.focus()==a.here());
    assert(!a.act(3)&&!a.act(4)&&!a.act(6)&&!a.act(7));
    auto point=a.position(a.here());
    assert(point.x==width/2&&point.y==height/2);
    const int r=a.area();
    for(int i=0;i<a.size();++i)if(i!=a.here()){
        assert(!a.shown(i)&&!*a.name(i)&&!a.facilities(r,i));
        assert(a.position(i).x==-1&&a.labels()[i].w==0);
    }
    const auto previous_layout=a.reset;
    arrive(a,next,13);
    assert(a.reset!=previous_layout);
    assert(a.count()==2&&a.area()==r&&a.here()==a.focus());
    assert(a.act(1)); // Keep both the origin and target on the same regional map.
    const auto selected=a.focus();
    const auto reset=a.reset;
    assert(a.act(5)&&a.focus()!=selected&&a.here()==selected&&a.reset==reset);
    // A step to a point outside the current crop should make it visible.
    auto target=a.position(selected);
    Camera away{4,target.x<width/2?double(width):0.,0.};
    assert(!away.shows(target));
    assert(a.act(4,away)&&a.focus()==selected&&a.reset!=reset);
    assert(a.act(0)&&a.area()<0&&a.count()==1);
    int index=a.focus();
    assert(a.visited(index));
    auto world=a.position(index);
    assert(!a.pick(tap(1,height-1),{}));
    assert(a.pick(tap(world.x,world.y),{})&&a.area()==r&&a.here()==selected);
    assert(a.act(2)); // Here resumes automatic following.
    // A single frame of a valid future area must not count.
    const int another=sequel?182:19;
    a.observe(sample(sequel,another,14));
    a.observe(sample(sequel,9999,14));
    assert(!a.live()&&a.saved.count()==2);
    arrive(a,another,15);
    assert(a.area()!=r&&a.saved.count()==3);
    arrive(a,start,3); // reload the earlier clock
    assert(a.count()==1&&!a.recalled&&a.has_memory()&&a.saved.count()==3);
    assert(a.act(3)&&a.confirm&&!a.act(0)&&!a.pick(tap(100,50),{}));
    assert(a.act(6)&&!a.recalled&&!a.confirm&&a.count()==1);
    const auto before_recall=a.reset;
    assert(a.act(3)&&a.act(7)&&a.recalled&&a.count()==2);
    assert(!a.past(a.here())&&a.past(selected));
    assert(a.reset!=before_recall);
    assert(a.act(0)&&a.count()==2);
    assert(!a.past(a.here())&&a.act(5)&&a.past(a.focus()));
    assert(a.act(3)&&!a.recalled&&a.count()==1&&a.area()==r);
    if(sequel){
        arrive(a,156,4);
        int total=a.saved.count();
        arrive(a,184,5);
        assert(a.saved.count()==total);
    }else{
        auto f=sample(false,389,4);
        f.story=15;a.observe(f);a.observe(f);
        assert(!(a.facilities(a.area(),a.here())&Save));
        f.story=16;a.observe(f);assert(a.facilities(a.area(),a.here())&Save);
    }
}
void floors(bool sequel){
    Chart a(sequel);
    const int village=sequel?127:17, store=sequel?133:144;
    assert(!a.can_enter()&&!a.inside()&&!a.act(8));
    arrive(a,village);
    assert(a.inside()&&a.can_enter()&&a.raw_room()==village);
    assert(a.doorway(store)==Shop&&a.doorway(village)==0&&a.doorway(999)==0);
    assert(a.saved.count()==1); // No visit from a door label.
    assert(a.act(1)&&!a.inside()&&a.area()>=0&&a.doorway(store)==0);
    assert(a.act(8)&&a.inside());
    assert(a.act(0)&&!a.inside()&&a.area()==-1);
    assert(a.act(2)&&a.inside()&&a.here()==a.focus());
    a.observe(sample(sequel,store,13));
    assert(!a.live()&&!a.inside()&&!a.can_enter());
    a.observe(sample(sequel,store,13));
    assert(a.inside()&&a.raw_room()==store&&a.saved.count()==2);
    if(sequel){
        arrive(a,156,14);
        const int total=a.saved.count();
        arrive(a,184,15);
        assert(a.raw_room()==184&&a.inside()&&a.saved.count()==total);
    }
    a.detach();
    assert(a.raw_room()==-1&&!a.can_enter()&&!a.inside()&&!a.act(8));
}
void routes(bool sequel){
    Chart m(sequel);
    const int village=sequel?127:17,shop=sequel?133:144;
    const int slope=sequel?126:69,house=sequel?131:142;
    assert(m.route().links()<0&&!m.act(9));
    arrive(m,shop);arrive(m,house);
    assert(m.act(1)&&m.act(9)&&m.focus()==9);
    // The village between the two is still hidden. Never use it as
    // a shortcut, even when it is the only known link in the index.
    assert(m.route().links()<0&&!m.can_cycle_service()&&!m.act(9));
    assert(m.act(2));
    arrive(m,village);arrive(m,house);
    assert(m.act(1)&&m.act(9));
    auto route=m.route();
    assert(route.links()==2&&route.stops[0]==10&&route.stops[1]==7&&route.stops[2]==9);
    assert(m.act(2));
    if(!sequel)arrive(m,60);
    arrive(m,slope);
    arrive(m,house);
    assert(m.act(1)&&m.act(9)&&m.focus()==(sequel?6:8));
    const auto shop_pos=m.position(9);
    Camera close{4.,shop_pos.x-width/8.,shop_pos.y-height/8.};
    auto unchanged=m.reset;
    assert(close.shows(shop_pos)&&m.act(9,close)&&m.focus()==9&&m.reset==unchanged);
    const auto other=m.position(sequel?6:8);
    Camera away{4,other.x<width/2?double(width):0.,0.};
    assert(!away.shows(other)&&m.act(9,away)&&m.focus()==(sequel?6:8)&&m.reset!=unchanged);
    m.detach();
    assert(!m.live()&&m.route().links()<0);
    arrive(m,house,1);
    assert(m.act(1)&&m.route().links()==0&&!m.can_cycle_service());
    assert(m.act(3)&&m.confirm&&!m.act(9)&&!m.past(9));
    assert(m.act(7)&&m.act(9)&&m.route().links()==2);
    assert(m.past(m.focus())&&m.past(m.route().stops[1])&&!m.past(m.here()));
    assert(m.act(3)&&!m.can_cycle_service()&&m.route().links()==0);
    assert(!m.past(9)&&!m.past(m.focus()));
    assert(m.act(0)&&!m.act(9)&&m.route().links()<0);
}
void shortcuts(){
    Chart m(false);
    for(int room:{19,20,22,21,67})arrive(m,room);
    assert(m.act(1)&&m.act(9)&&m.route().links()==4);
    assert(m.act(2));
    arrive(m,41);arrive(m,67);
    assert(m.act(1)&&m.act(9)&&m.route().links()==3&&m.route().stops[1]==2);
    assert(m.act(2));
    // Conditional service appears and disappears with story evidence.
    arrive(m,389);arrive(m,367);
    assert(m.act(1)&&!m.act(9));
    auto f=sample(false,367);f.story=16;m.observe(f);
    assert(m.can_cycle_service()&&m.act(9)&&m.route().links()==1);
    assert(m.act(5));
    f.story=15;m.observe(f);
    assert(!m.can_cycle_service()&&!m.act(9));
}
void inspect(bool sequel){
    Chart m(sequel);
    const int village=sequel?127:17,shop=sequel?133:144,house=sequel?131:142;
    const int other=sequel?311:368;
    for(int room:{shop,village,house})arrive(m,room);
    // A mount can be missing even if this room is known to have a floor.
    // Tapping a visible marker in the fallback Region view keeps its crop.
    assert(m.act(2)&&m.inside());
    auto reset=m.reset;
    const auto centre=m.anchor();
    assert(m.pick(tap(centre.x,centre.y),{})&&!m.inside()&&m.reset==reset);
    assert(m.act(1));
    const int area=m.area();
    const auto target=m.position(9);
    reset=m.reset;
    assert(m.pick(tap(target.x,target.y),{}));
    assert(m.focus()==9&&m.route().links()==2&&m.reset==reset);
    assert(m.act(1)&&m.reset==reset);
    arrive(m,village,13);
    assert(m.focus()==9&&m.here()==7&&m.reset==reset&&m.route().links()==1);
    arrive(m,shop,14);
    assert(m.focus()==m.here()&&m.route().links()==0&&m.reset==reset&&!m.inside());
    // Visiting a different region clears the local origin and route, but
    // keeps the inspected area, zoom and destination until Here is pressed.
    auto away=sample(sequel,other,15);
    m.observe(away);m.observe(away);
    assert(m.focus()==9&&m.area()==area&&m.live()&&m.here()==-1&&m.route().links()<0);
    assert(m.reset==reset&&m.act(2)&&m.area()!=area);
    assert(m.act(0));
    const auto world=m.focus();
    reset=m.reset;
    assert(m.act(0)&&m.reset==reset);
    arrive(m,village,16);
    assert(m.area()<0&&m.focus()==world&&m.here()==area&&m.reset==reset);
    // A rewind must cover old journeys even while the user is inspecting.
    arrive(m,village,1);
    assert(m.count()==1&&m.here()==m.focus()&&m.has_memory()&&m.area()==area);
    assert(m.act(1));
    reset=m.reset;
    assert(m.act(3)&&m.confirm&&!m.act(1)&&!m.act(8)&&!m.act(9));
    assert(m.act(6)&&!m.recalled&&m.reset==reset&&m.count()==1);
}
void different_save(bool sequel){
    Chart a(sequel);
    auto f=sample(sequel,sequel?311:368,4200);
    auto visit=[&](int story,int chapter){
        f.story=story; f.chapter=chapter;
        a.observe(f,true);a.observe(f);
        assert(a.live());
    };
    visit(610,4);
    f.location=sequel?184:376;
    visit(610,4);
    assert(a.count()==2);
    // A brief read gap or a reconnect with the same stage must not
    // remove confirmed stops.
    a.detach();
    f.play_seconds+=5;
    visit(610,4);
    assert(a.count()==2);
    f.location=sequel?311:368;
    ++f.play_seconds;
    visit(609,4);
    assert(a.count()==2);
    // A confirmed reattachment with an earlier chapter or story covers
    // old places even when both clocks are going forward.
    a.detach(); f.play_seconds+=180;
    visit(sequel?610:207,sequel?2:4);
    assert(a.count()==1&&a.has_memory()&&!a.recalled);
    assert(a.act(3)&&a.act(7)&&a.count()==2);
    a.detach(); f.play_seconds+=100;
    visit(sequel?610:32,1);
    assert(a.count()==1&&!a.recalled&&a.has_memory());
}
void targets(Chart& a){
    auto labels=a.labels();
    for(int i=0;i<a.size();++i){
        assert(a.shown(i));
        auto p=a.position(i);
        assert(p.x>=32&&p.y>=32&&p.x<=width-32&&p.y<=height-32);
        auto check=[&](int x,int y){
            Chart b=a;
            assert(b.pick(tap(x,y),{}));
            if(a.area()<0)assert(b.area()==i);else assert(b.focus()==i&&b.reset==a.reset);
        };
        check(p.x,p.y);
        for(double zoom:{1.5,2.,4.}){
            Camera camera{zoom,std::clamp(p.x-width*.5/zoom,0.,width-width/zoom),
                               std::clamp(p.y-height*.5/zoom,0.,height-height/zoom)};
            Chart b=a;
            assert(b.pick(tap(int((p.x-camera.x)*zoom),int((p.y-camera.y)*zoom)),camera));
            if(a.area()<0)assert(b.area()==i);else assert(b.focus()==i&&b.reset==a.reset);
        }
        if(labels[i].w){
            const auto b=labels[i];
            assert(b.x>=0&&b.y>=0&&b.x+b.w<=width&&b.y+b.h<=height);
            check(b.x+b.w/2,b.y+b.h/2);
            for(int j=0;j<i;++j)assert(!labels[j].intersects(b));
        }
    }
}
void complete(bool sequel){
    Chart a(sequel);
    for(int i=0;i<region_count(sequel);++i){
        const auto* r=region(sequel,i);
        for(int k=0;k<r->count;++k)arrive(a,r->places[k].room);
        assert(a.area()==i&&a.count()==r->count);
        targets(a);
    }
    assert(a.act(0)&&a.count()==region_count(sequel));
    targets(a);
}
void persistence(){
    using Values=std::map<std::string,int64_t>;
    Values state;
    EdenDsmodHostApi h{};
    h.userdata=&state;
    h.get_i64=[](void* p,const char* k,int64_t fallback){
        const auto& map=*static_cast<Values*>(p);
        const auto i=map.find(k);
        return i==map.end()?fallback:i->second;
    };
    h.publish_i64=[](void* p,const char* k,int64_t word){
        (*static_cast<Values*>(p))[k]=word;
    };
    Chart live[2]{Chart(false),Chart(true)};
    Memory mem;
    mem.restore(h,live);
    mem.publish(h,live);
    assert(!state.at("spira.atlas.sync"));
    arrive(live[0],368);arrive(live[1],311);
    mem.publish(h,live);assert(state.at("spira.atlas.sync"));
    for(const auto& k:Values(state))if(k.first!="spira.atlas.sync")state["@flag:"+k.first]=k.second;
    mem.publish(h,live);assert(!state.at("spira.atlas.sync"));
    state["@flag:spira.atlas.1.0"]=1;
    state["@flag:spira.atlas.2.0"]=INT64_MAX;
    Chart next[2]{Chart(false),Chart(true)};
    mem.attach();mem.restore(h,next);
    for(int t=0;t<2;t++){
        auto& m=next[t];
        assert(m.empty()&&!m.live()&&m.has_memory()&&!m.recalled);
        assert(m.saved.count()==1);
        assert(m.saved.has(t?311:368)&&!m.saved.has(t?368:311));
        assert(m.act(3)&&m.confirm&&m.act(7)&&!m.empty()&&m.count()==1);
        assert(m.act(3)&&m.empty());
    }
    mem.publish(h,next);assert(!state.at("spira.atlas.sync"));
}
} // namespace
int main(){
    camera();safety(false);safety(true);floors(false);floors(true);persistence();
    routes(false);routes(true);shortcuts();inspect(false);inspect(true);
    different_save(false);different_save(true);
    complete(false);complete(true);
    std::cout<<"Both charts, spoiler cover, persisted visits, taps and camera transforms passed\n";
}
