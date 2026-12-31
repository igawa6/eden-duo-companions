// g++ -std=c++20 -Inative/kk tools/check_substories.cpp && ./a.out
#undef NDEBUG
#include <algorithm>
#include <cassert>
#include <cstdio>
#include <functional>
#include <set>
#include <string>
#include "kk_substories.inc"
using namespace std;
int main(){
    set<string> done,begun;set<int> wishes;
    function<bool(const char*)> fin=[&](const char* s){return done.count(s)>0;},st=[&](const char* s){return begun.count(s)>0;};
    auto wish=[&](int w){return wishes.count(w)>0;};
    auto open=[&](const char* quest,int phase){set<string> r;for(auto& o:offered)if(Startable(o,StoryPoint(quest,phase),fin,st,wish))r.insert(o.id);return r;};
    for(auto& o:offered){
        assert(o.area>=1&&o.area<=19&&o.when[0].to);
        for(auto p:o.first)if(p)assert(any_of(begin(offered),end(offered),[&](auto& x){return string(x.id)==p;})||string(p).find("Sub_Cpl00")==0);
    }
    assert(open("C01_EVT_MAIN_01001",0).empty()&&open("DLC_01_01001",0).empty()&&open("",0).empty());
    assert((open("C04_EVT_MAIN_01003",15)==set<string>{"Sub_Cpl010_02","Sub_Cpl028B_01","Sub_Cpl036_01","Sub_Npc060_01"}));
    wishes={2,3};auto a=open("C04_EVT_MAIN_01003",15);assert(a.count("Sub_Cpl013_01")&&a.count("Sub_Cpl018_01")&&!a.count("Sub_Cpl019_01"));
    // phase edges are part of the window
    assert(!open("C04_EVT_MAIN_01003",11).count("Sub_Cpl010_02")&&open("C04_EVT_MAIN_01003",12).count("Sub_Cpl010_02")&&open("C04_EVT_MAIN_01004",999).count("Sub_Cpl010_02")&&!open("C04_EVT_MAIN_02001",0).count("Sub_Cpl010_02"));
    // an earlier substory first, never again once started or finished
    assert(!open("MainEp_Finish",8).count("Sub_Cpl041A_01"));done={"Sub_Npc003_01"};
    a=open("MainEp_Finish",8);assert(a.count("Sub_Cpl041A_01")&&!a.count("Sub_Npc003_01"));begun={"Sub_Cpl041A_01"};assert(!open("MainEp_Finish",8).count("Sub_Cpl041A_01"));
    printf("%zu substories: story windows, wishes, order and finished ones verified.\n",size(offered));
}
