// g++ -std=c++20 -Inative/kk tools/check_motion.cpp && ./a.out
#undef NDEBUG
#include <algorithm>
#include <cassert>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <map>
#include <string>
#include <utility>
#include "kk_motion.inc"
using namespace std;
int main(){
    Motion m;Motion::Input in;map<string,int> v;double now=5000,hp=0;
    auto tick=[&](double ms=16){v.clear();now+=ms;m.step(in,now,[&](const string& k,int n){v[k]=n;},[&](const char* k,double n){if(!strcmp(k,"mhp"))hp=n;});};
    auto run=[&](double ms){for(double t=0;t<ms;t+=16)tick();};
    auto has=[&](const char* k){return v.count(k)>0;};
    // Parked start positions of pages that are not open
    const size_t parked=11+4;
    in.world=true;in.page="live";in.zone="A";in.quest="Beat 1 / 5";in.balls=3;tick();assert(has("mz")&&has("mj")&&!has("mb0")&&v["mL0"]==-660&&v["va"]==0);
    run(1000);assert(v.size()==parked);auto rest=v;tick();assert(v==rest);
    in.quest="Beat 2 / 5";tick();assert(!has("mj"));in.quest="Fly home";tick();assert(v["mj"]<-900);run(500);
    in.balls=7;tick();tick();assert(has("mb2")&&!has("mb0"));run(1500);assert(v.size()==parked);in.balls=0;tick();assert(v.size()==parked);
    in.card=true;tick();assert(v["mk"]==230);int prev=230;for(int i=0;i<12;++i){tick();if(has("mk")){assert(v["mk"]<=prev&&v["mk"]>=0);prev=v["mk"];}}assert(!has("mk"));in.card=false;tick();assert(!has("mk"));
    in.atlas=true;in.drawn=false;tick();assert(v["ma"]==926);run(200);assert(v["ma"]==926);in.drawn=true;tick();tick();assert(v["ma"]==926);run(60);assert(v["ma"]<926);run(400);assert(!has("ma"));
    in.drawn=false;tick();assert(!has("ma"));in.atlas=false;tick();in.atlas=true;run(1000);assert(!has("ma"));in.atlas=false;in.drawn=true;tick();assert(!has("ma"));
    in.toastOn=true;in.toast="a";tick();assert(v["mo"]<800);bool over=false;for(int i=0;i<20;++i){tick();over|=has("mo")&&v["mo"]>1000;}assert(over&&!has("mo"));in.toast="b";tick();assert(has("mo"));run(400);in.toastOn=false;
    in.dot=true;tick();tick();assert(has("mq"));run(1000);assert(!has("mq"));run(5200);bool again=false;for(int i=0;i<20;++i){tick();again|=has("mq");}assert(again);in.dot=false;run(100);
    // Bars
    in.page="stats";in.hp=5000;tick();assert(hp>0&&hp<1500);run(1500);assert(hp==5000);in.hp=2000;tick();assert(hp<5000&&hp>2000);run(1500);assert(hp==2000);
    // Battle: entrance, target, hits, K.O., form
    in.page="fight";in.hero=1;in.foe=9;in.health=in.top=1000;tick();assert(v["mL0"]==-660&&v["mR3"]==660&&v["hs"]<600);run(700);assert(!has("mL0")&&!has("mR4")&&!has("mI")&&!has("hs"));
    size_t calm=v.size();assert(calm==4);
    in.health=900;tick();tick();assert(has("hx")&&abs(v["hx"])<=15);run(400);assert(v.size()==calm);
    in.health=0;tick();assert(v["mn"]==1&&v["mm"]>2000);run(300);assert(v["mm"]==1000);run(1000);assert(!has("mn"));
    in.foe=10;in.health=1000;tick();assert(has("hs")&&!has("mn"));run(500);
    in.health=0;run(600);assert(has("mn"));in.foe=11;in.health=1000;tick();assert(!has("mn"));run(500);
    in.health=0;run(100);in.foe=12;in.health=1000;tick();assert(has("mn"));run(480);assert(!has("mn"));run(500);
    in.form=77;in.color=2;tick();assert(v["mg"]==1&&v["mh"]==2);run(500);assert(!has("mg"));in.form=0;tick();assert(v["mh"]==3);run(500);
    in.cool[0]=true;tick();in.cool[0]=false;tick();assert(has("mp0")&&!has("mp1"));run(1000);assert(v.size()==calm);
    // A form taken outside battle never flashes
    in.page="live";tick();in.form=5;tick();assert(!has("mg"));
    in.page="victory";tick();assert(v["va"]<50&&v["vb"]==0&&v["vd"]==270);run(900);assert(!has("va")&&!has("vb")&&!has("vc")&&!has("vd"));
    in.page="live";in.world=false;bool lamp=false;for(int i=0;i<80;++i){tick();lamp|=has("ml1");}assert(lamp);
    puts("Entrances, hits, K.O., forms, bars, signs and a silent idle page verified.");
}
