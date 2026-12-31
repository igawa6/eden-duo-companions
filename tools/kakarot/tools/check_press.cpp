// g++ -std=c++20 -Inative/kk tools/check_press.cpp && ./a.out
#undef NDEBUG
#include <algorithm>
#include <cassert>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <map>
#include <string>
#include <vector>
#include "kk_press.inc"
int main(){
    Press p;double now=1000;std::map<std::string,int> v;int finger=0,answer=0,equipped=0;double fx=0;const char* page="tree";
    auto tick=[&](double ms){v.clear();now+=ms;p.step(page,now,[&](int id,double& x,double& y){if(id!=finger)return false;x=fx;y=0;return true;},
        [&](const std::string& k,int n){v[k]=n;},answer,equipped);};
    auto pick=[&](const char* pg,bool hold){for(auto& q:pressPages)if(!std::strcmp(q.id,pg))for(int i=0;i<q.count;++i)if((q.area[i].hold>0)==hold&&q.area[i].kind<3)return int(q.area[i].id);return 0;};
    auto has=[&](const char* k,int id){auto i=v.find(k+std::to_string(id));return i==v.end()?-1:i->second;};
    int tap=pick("tree",false),hold=pick("tree",true),save=pick("community",true);assert(tap&&hold&&save);
    tick(16);assert(v.empty());                       // nothing published at rest
    finger=tap;for(int i=0;i<10;++i)tick(16);int low=has("qs",tap);assert(low<970&&low>870&&has("qf",tap)==1000&&v["qg"]>=3&&v["qz"]>330);
    finger=0;bool above=false;for(int i=0;i<40;++i){tick(16);above|=has("qs",tap)>1000;}assert(above&&v.empty()&&p.live.empty());
    finger=tap;tick(16);finger=0;tick(16);int deep=1000;for(int i=0;i<6;++i){tick(16);if(has("qs",tap)>0)deep=std::min(deep,has("qs",tap));}assert(deep<990); // quick tap is still seen
    for(int i=0;i<40;++i)tick(16);assert(v.empty());
    // letting go early drains, no result
    finger=hold;for(int i=0;i<20;++i)tick(16);int half=has("qf",hold);assert(half>400&&half<600);finger=0;tick(16);tick(16);assert(has("qf",hold)<half&&has("qd",hold)<0);for(int i=0;i<20;++i)tick(16);assert(v.empty());
    // sliding off cancels like the host does, and holding on does not restart it
    finger=hold;for(int i=0;i<20;++i)tick(16);fx=20;for(int i=0;i<60;++i){tick(16);assert(has("qd",hold)<0);}assert(v.empty());finger=0;fx=0;tick(16);
    // full hold, learned
    finger=hold;for(int i=0;i<40;++i)tick(16.7);assert(has("qf",hold)==1000);tick(16);answer=1;tick(16);tick(16);tick(16);tick(16);assert(has("qd",hold)==1&&has("qr",hold)>=1);
    for(int i=0;i<80;++i)tick(16);assert(v.empty());finger=0;answer=0;tick(16);assert(v.empty());
    // refused: never green
    finger=hold;for(int i=0;i<42;++i)tick(16.7);answer=2;for(int i=0;i<60;++i){tick(16);assert(has("qd",hold)<0);}assert(v.empty());finger=0;answer=0;tick(16);
    // tap that equips: green only after the game took it
    int confirm=0,both=0;for(auto& q:pressPages)for(int i=0;i<q.count;++i){if(q.area[i].kind==4)confirm=q.area[i].id;if(q.area[i].kind==3)both=q.area[i].id;}assert(confirm&&both);
    for(int ok:{1,2}){finger=confirm;for(int i=0;i<8;++i)tick(16);finger=0;tick(16);equipped=ok;bool green=false;for(int i=0;i<90;++i){tick(16);green|=has("qd",confirm)==1;if(i>20)equipped=0;}assert(green==(ok==1)&&v.empty());}
    for(int ok:{1,2}){finger=both;for(int i=0;i<42;++i)tick(16.7);answer=1;equipped=ok;bool green=false;for(int i=0;i<90;++i){tick(16);green|=has("qd",both)==1;}assert(green==(ok==1)&&v.empty());finger=answer=equipped=0;tick(16);}
    // a save needs no answer; leaving the page ends everything
    page="community";finger=save;for(int i=0;i<45;++i)tick(16.7);assert(has("qd",save)==1);page="live";finger=0;tick(16);assert(v.empty()&&p.live.empty());
    puts("Squeeze, spring, quick tap, hold fill, drain, slide-off, learned, refused and saved verified.");
}
