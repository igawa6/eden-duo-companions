// Which search areas of the running quests are over. The game leaves the marker of an area on after its step.
#include "kk_areas_gen.inc"
struct AreaQuest { std::string id;int step; };          // id as in the marker's name: Sub_Npc005_02, C01_04008
// The step an area belongs to, -1 when its name does not say. quest: the running quest it belongs to, or nullptr.
inline int AreaStep(const std::string& owner,const std::vector<AreaQuest>& now,const AreaQuest*& quest){
    quest=nullptr;
    for(auto& q:now)if(owner.size()>q.id.size()&&owner[q.id.size()]=='_'&&!owner.compare(0,q.id.size(),q.id)&&
        (!quest||q.id.size()>quest->id.size()))quest=&q;
    if(!quest)return -1;
    size_t end=quest->id.size()+1;
    while(end<owner.size()&&owner[end]>='0'&&owner[end]<='9')++end;
    const auto key=owner.substr(0,end);
    auto at=std::lower_bound(std::begin(areaSteps),std::end(areaSteps),key,[](auto& a,const std::string& k){return k.compare(a.id)>0;});
    return at!=std::end(areaSteps)&&key==at->id?at->step:-1;
}
// <quest>_MapIcon_NN: the areas of one step, each with a quest marker of the game (Game::Marked) until it is done.
struct AreaSet { std::vector<AreaQuest> start;bool seen=false,marked=false; };
inline std::string AreaSetName(const std::string& owner){
    const auto cut=owner.rfind("_MapIcon");
    return cut==std::string::npos?std::string():owner.substr(0,cut);
}
// Called for a whole set: marked, whether any of its areas has a marker now. True when all of them are over: there
// were markers, now there are none, and the quest took a step since the areas came up.
inline bool AreaSetOver(AreaSet& set,const std::string& name,bool marked,const std::vector<AreaQuest>& now){
    std::vector<AreaQuest> mine;
    for(auto& q:now)if(q.id==name||!q.id.compare(0,name.size()+1,name+"_"))mine.push_back(q);
    if(!set.seen){set.seen=true;set.start=mine;}
    if(marked){set.marked=true;return false;}
    return set.marked&&!set.start.empty()&&!std::equal(mine.begin(),mine.end(),set.start.begin(),set.start.end(),
        [](auto& a,auto& b){return a.id==b.id&&a.step==b.step;});
}
// before, now: the running quests at the last look and at this one.
inline bool AreaOver(const std::string& owner,bool side,bool wasThere,const std::vector<AreaQuest>& before,const std::vector<AreaQuest>& now){
    const AreaQuest *q=nullptr,*p=nullptr;
    const int step=AreaStep(owner,now,q);
    if(q&&step>=0)return q->step<9999&&q->step>step;    // only this one, the others of the quest stay
    if(!wasThere)return false;
    AreaStep(owner,before,p);
    auto same=[](auto& list,const AreaQuest& a){return std::any_of(list.begin(),list.end(),[&](auto& b){return a.id==b.id&&a.step==b.step;});};
    if(q||p)return !q||!same(before,*q);                 // its own quest ended or took a step
    // Sub_X_MapIcon_02 of a quest that runs in parts (Sub_X_01, Sub_X_02..): over with the last part. One area at
    // a time goes by what was picked up in it (Game::Found).
    const auto cut=owner.rfind("_MapIcon");
    if(cut!=std::string::npos){
        auto part=[&](auto& list){return std::any_of(list.begin(),list.end(),[&](auto& b){return !b.id.compare(0,cut+1,owner,0,cut+1);});};
        if(part(before))return !part(now);
    }
    // No quest in the name: any quest of its kind.
    for(auto& a:before)if((a.id.compare(0,4,"Sub_")==0)==side&&!same(now,a))return true;
    return false;
}
