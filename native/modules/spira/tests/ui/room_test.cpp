// Exercise the entire map surface without a game, save, device or network.
#include "../atlas/synthetic_floor.h"
#include "ui/view.h"
#include <algorithm>
#include <cassert>
#include <cmath>
#include <cstdint>
#include <iostream>

namespace {
using namespace spira;
using namespace spira::atlas;
using namespace spira::ui;
using namespace synthetic_floor;

Journal entered(bool sequel, int room){
    Frame f;
    f.game=sequel?Game::X2:Game::X;
    f.count=1;f.location=room;f.mode=Mode::Field;
    Journal j;
    j.observe(f);j.observe(f);
    j.tab=Tab::Map;
    j.chart().open();
    assert(j.active()&&j.chart().inside());
    j.scene.location=room;
    j.scene.sequel=sequel;
    j.scene.player={0,40,0,Sign::Player};
    return j;
}
int hit(const Markers& pins, int id){
    const auto k=pins.index(id);
    assert(k>=0);
    const auto p=pins.items[k].center;
    return pins.pick((std::int64_t(p.x)<<32)|p.y,{});
}
void village(bool sequel){
    const int room=sequel?127:17;
    auto script=event_file();
    put(script,16+232,sequel?133:144);
    Disk disk(sequel,room,geometry(false),false,false,script,room);
    View view;
    auto j=entered(sequel,room);
    assert(j.scene.insert({2,-12,16,Sign::Door}));
    assert(j.scene.insert({3,84,16,Sign::Save}));
    assert(j.scene.insert({4,84,-16,Sign::Person}));
    assert(j.scene.insert({5,-12,-16,Sign::Talk}));
    assert(!j.scene.insert({0,0,0,Sign::Door}));
    assert(!j.scene.insert({8,0,NAN,Sign::Door}));
    assert(j.scene.insert({6,4000,0,Sign::Door}));
    assert(j.scene.insert({7,38,38,Sign::Person,true})); // invalid service
    assert(j.chart().saved.record(sequel?162:41));
    auto pixels=view.paint(j,&disk.host).pixels;
    auto pins=view.markers();
    assert(view.paint(j,&disk.host).pixels==pixels);
    assert(pins.matches(j.chart())&&pins.count==5&&pins.index(0)==0&&pins.index(6)==-1);
    auto center=pins.items[0].center;
    assert(center.x==width/2&&center.y==height/2+5);
    assert(pins.items[pins.index(2)].sign==Sign::Shop);
    assert(pins.items[pins.index(2)].services==Shop);
    for(int id:{0,2,3,4,5})assert(hit(pins,id)==id);
    // Cancel must return to the same picture with every earlier room covered.
    j.marker=4;
    const auto selected=view.paint(j,&disk.host).pixels;
    const auto reset=j.chart().reset;
    assert(j.act("chart",3)&&j.chart().confirm);
    assert(view.paint(j,&disk.host).pixels!=selected);
    assert(!j.act("chart",0)&&!j.act("chart",1));
    assert(j.act("chart",6)&&!j.chart().confirm&&!j.chart().recalled);
    assert(j.marker==4&&j.chart().reset==reset&&view.paint(j,&disk.host).pixels==selected);
    j.marker=-1;
    // Changing only yaw must move the arrow inside its own bounds. No
    // second read of geometry, no shifted background or displaced marker.
    auto reads=disk.reads;
    j.scene.yaw=1.57079633f;
    const auto& next=view.paint(j,&disk.host).pixels;
    assert(disk.reads==reads);
    int diff=0;
    for(int y=top;y<top+height;y++)for(int x=left;x<left+width;x++){
        if(next[y*W+x]==pixels[y*W+x])continue;
        assert(std::abs(x-left-center.x)<31&&std::abs(y-top-center.y)<31);
        ++diff;
    }
    assert(diff>300);
    pixels=next;
    j.scene.player.x+=10;
    j.scene.player.z+=10;
    const auto& shifted=view.paint(j,&disk.host).pixels;
    // Neither rail moves with the live position.
    assert(std::equal(pixels.begin(),pixels.begin()+top*W,shifted.begin()));
    const int footer=(top+height)*W;
    assert(std::equal(pixels.begin()+footer,pixels.end(),shifted.begin()+footer));
    const auto moved=view.markers().items[0].center;
    assert(moved.x>center.x&&moved.y<center.y&&moved.x-center.x==center.y-moved.y);
    assert(hit(view.markers(),4)==4);
    j.marker=4;
    j.scene.yaw=NAN;
    const auto blank=view.paint(j,&disk.host).pixels;
    assert(!view.markers().count);
    j.scene.yaw=0;
    j.scene.location=room+1;
    assert(view.paint(j,&disk.host).pixels==blank);
    assert(view.markers().matches(j.chart())&&!view.markers().count);
    j.scene.location=room;
    j.scene.player.z=NAN;
    assert(view.paint(j,&disk.host).pixels==blank);
    assert(!view.markers().count);
    j.scene.player.z=0;
    assert(j.act("chart",1));
    view.paint(j,&disk.host);
    assert(!view.markers().matches(j.chart())&&!view.markers().count);
    assert(j.act("chart",8));
    disk.mounted=false;
    view.paint(j,&disk.host);
    assert(!view.markers().matches(j.chart()));
    disk.mounted=true;
    view.paint(j,&disk.host);
    assert(view.markers().matches(j.chart())&&view.markers().count==5);
    j.tab=Tab::Party;
    view.paint(j);
    assert(view.markers().count==0);
}
void stable_chart(bool sequel){
    View view;
    Journal j;
    Frame f;
    f.game=sequel?Game::X2:Game::X;
    f.count=1;f.story=3400;f.chapter=5;f.play_seconds=60;
    j.set_program(f.game);
    j.tab=Tab::Map;
    auto stable=[&]{
        const auto first=view.paint(j).pixels;
        assert(first==view.paint(j).pixels);
    };
    for(int i=0;i<region_count(sequel);++i){
        const auto* a=region(sequel,i);
        for(int k=0;k<a->count;++k){
            f.location=a->places[k].room;
            j.observe(f);j.observe(f);
        }
        assert(j.act("chart",2)&&j.act("chart",1)&&j.chart().area()==i);
        stable();
    }
    assert(j.act("chart",0));
    stable();
}
void counter(bool fixed,bool inn){
    const int room=fixed?210:133;
    auto event=counter_event(fixed);
    if(inn)put(event,16+232,0x40100000);
    Disk disk(!fixed,room,geometry(false),false,false,event,room);
    auto j=entered(!fixed,room);
    View view;
    view.paint(j,&disk.host);
    assert(view.markers().trigger_count==int(fixed));
    if(fixed)assert(view.markers().triggers[0]==2);
    assert(view.markers().count==1);
    assert(j.scene.insert({2,6,13,Sign::Person,fixed}));
    view.paint(j,&disk.host);
    auto pins=view.markers();
    assert(pins.count==2&&hit(pins,2)==2);
    assert(pins.items[1].sign==(inn?Sign::Inn:Sign::Shop));
    assert(!pins.items[1].services);
    j.scene.count=0;
    view.paint(j,&disk.host);
    assert(view.markers().count==1);
}
} // namespace
int main(){
    village(false);village(true);
    stable_chart(false);stable_chart(true);
    counter(false,false);counter(true,false);counter(true,true);
    std::cout<<"Room geometry, heading, services, changing position and tap targets passed\n";
}
