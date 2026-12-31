// Substories that can be started now, in any area. The game's world map asks the same two
// things: the story window of each one and the list of finished ones.
struct Window { int from,to; };
// wish: the Dragon Ball wish that brings the opponent back, 0 for none.
struct Offer { const char* id;int area,wish;Window when[6];const char* first[3]; };
#include "kk_substories_gen.inc"
// Story position as one number: place of the main quest in the story, then its phase.
int StoryPoint(const std::string& quest,int phase){
    for(size_t i=0;i<std::size(storyOrder);++i)if(quest==storyOrder[i])return int(i)*1000000+std::clamp(phase,0,999999);
    return -1;
}
template<class Has,class Wish>bool Startable(const Offer& o,int now,const Has& finished,const Has& started,const Wish& wished){
    if(now<0||(o.wish&&!wished(o.wish))||finished(o.id)||started(o.id))return false;
    bool open=false;
    for(auto& w:o.when)open|=w.to&&now>=w.from&&now<=w.to;
    for(auto p:o.first)if(p&&!finished(p))return false;
    return open;
}
