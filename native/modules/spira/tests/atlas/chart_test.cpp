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
    assert(!v.project(-1,p)&&!v.project(tap(0,height),p)&&!v.project(tap(width,0),p));
    v.x=HUGE_VAL;assert(!v.project(0,p));
    v.x=0;v.zoom=NAN;assert(!v.project(0,p));
    v.zoom=1;v.x=1000;assert(v.project(tap(345,110),p)&&p.x==345&&p.y==110);
    v.zoom=4;v.x=100000;v.y=100000;
    assert(v.project(tap(width-1,height-1),p)&&p.x==width-1&&p.y==height-1);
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
    const auto selected=a.focus();
    const auto reset=a.reset;
    assert(a.act(5)&&a.focus()!=selected&&a.here()==selected&&a.reset!=reset);
    assert(a.act(4)&&a.focus()==selected);
    assert(a.act(0)&&a.area()<0&&a.count()==1);
    int index=a.focus();
    assert(a.visited(index));
    auto world=a.position(index);
    assert(!a.pick(tap(1,height-1),{}));
    assert(a.pick(tap(world.x,world.y),{})&&a.area()==r&&a.here()==selected);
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
    assert(a.reset!=before_recall);
    assert(a.act(0)&&a.count()==2);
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
            if(a.area()<0)assert(b.area()==i);else assert(b.focus()==i);
        };
        check(p.x,p.y);
        for(double zoom:{1.5,2.,4.}){
            Camera camera{zoom,std::clamp(p.x-width*.5/zoom,0.,width-width/zoom),
                               std::clamp(p.y-height*.5/zoom,0.,height-height/zoom)};
            Chart b=a;
            assert(b.pick(tap(int((p.x-camera.x)*zoom),int((p.y-camera.y)*zoom)),camera));
            if(a.area()<0)assert(b.area()==i);else assert(b.focus()==i);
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
    different_save(false);different_save(true);
    complete(false);complete(true);
    std::cout<<"Both charts, spoiler cover, persisted visits, taps and camera transforms passed\n";
}
