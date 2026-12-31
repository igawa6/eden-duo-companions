// g++ -std=c++20 -Inative/kk tools/check_alerts.cpp && ./a.out
#undef NDEBUG
#include <array>
#include <cassert>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <vector>
namespace game { using U=uint64_t; }
#include "kk_alerts.inc"
int main(){
    const int ids[4]={1,6,10,7};unsigned all[4]={5,5,5,5};
    assert(HealSlot(ids,all,3000,30000)==3);          // only the Senzu Bean is enough
    assert(HealSlot(ids,all,6000,30000)==2);
    assert(HealSlot(ids,all,800,5317)==1);            // the smallest that is enough
    unsigned some[4]={5,5,0,5};assert(HealSlot(ids,some,1e6,39e6)==2); // none is enough: the strongest
    unsigned ki[4]={0,0,0,5};assert(!HealSlot(ids,ki,1,100));          // Ki drinks and empty slots never glow
    const int none[4]={};assert(!HealSlot(none,all,1,100));
    Alerts a;const double yd=Alerts::yd;
    a.follow(6,0,0);for(int i=0;i<200;++i)assert(!a.reached(5*yd,0));  // tracked from right beside it
    a.reached(50*yd,0);for(int i=0;i<29;++i)assert(!a.reached(20*yd,0));assert(a.reached(20*yd,0));
    a.follow(6,0,0);a.reached(50*yd,0);for(int i=0;i<20;++i)a.reached(9*yd,0);a.reached(80*yd,0);
    for(int i=0;i<29;++i)assert(!a.reached(9*yd,0));                   // flying past does not count
    a.arrive();assert(a.visited(10*yd,0)&&!a.visited(60*yd,0)&&a.kind==6);
    a.follow(6,100*yd,0);a.arrive();assert(a.visited(0,0)&&a.visited(100*yd,0));
    a.follow(5,0,300*yd);a.arrive();assert(!a.visited(0,0)&&a.kind==5); // another kind starts over
    a.offer=9;a.follow(5,0,900*yd);assert(!a.offer);
    puts("Low HP item, arrival, fly past and next marker verified.");
}
