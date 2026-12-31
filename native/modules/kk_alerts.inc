// Things worth noticing without opening a page: skills that can be learned, a healing item
// when HP is low, substories in reach, and the end of a tracked trip.
struct Alerts {
    using U=game::U;
    int closed=0;                      // ticks since skills could last be learned, outside the game's menu
    int skills[3]{},actor[3]{-1,-1,-1},age=0;bool due[3]{};   // what the leader and the supports can learn right now
    U save=0;
    int quests=0,questHold=0;          // substories in progress, blue marker seen lately
    std::array<int,20> subs{};         // and how many
    unsigned areas=0;                  // areas with a substory, see substoryAreas
    std::array<U,6> seen{};

    bool low=false;                    // HP warning, with a gap so it does not flicker
    // Arrival at a tracked marker
    int target=0;double tx=0,ty=0,last=1e12;
    bool armed=false;int near=0;
    struct Spot { double x,y; };
    std::vector<Spot> done;            // of this kind, so the next one is never the last one
    int kind=0,offer=0;                // ticks left for the "next one" bar
    Spot next{};
    static constexpr double yd=91.44;
    static constexpr int offerTicks=900;

    static double gap(double ax,double ay,double bx,double by){return std::hypot(ax-bx,ay-by);}
    // Same trip while the marker is the same kind at the same place.
    void follow(int type,double x,double y){
        if(type!=target||gap(x,y,tx,ty)>500){near=0;armed=false;last=1e12;target=type;tx=x;ty=y;offer=0;}
    }
    // True once: 25 yd away for about half a second, after having been farther off.
    bool reached(double px,double py){
        double d=last=gap(px,py,tx,ty);
        if(d>32*yd)armed=true;
        near=armed&&d<=25*yd?near+1:0;
        return near>=30;
    }
    void arrive(){
        if(kind!=target){done.clear();kind=target;}
        done.push_back({tx,ty});if(done.size()>64)done.erase(done.begin());
        target=0;near=0;armed=false;last=1e12;
    }
    bool visited(double x,double y)const{
        for(auto& v:done)if(gap(v.x,v.y,x,y)<=35*yd)return true;
        return false;
    }
};
// Slot of the item to use at low HP: the smallest that leads back to half, else the strongest.
// ids: 1 to 3 Vitadrinks (fixed amount), 4 to 6 Healades (share of max HP), 10 Senzu Bean (kept for last).
struct HealRow { int slot,flat,percent; };
static constexpr HealRow healRows[]={
#include "kk_heal_rows.inc"
};
int HealSlot(const int (&ids)[4],const unsigned (&qty)[4],double hp,double top){
    int best=0;double gain=0;bool enough=false;
    for(int i=0;i<4;++i){
        const HealRow* row=nullptr;
        for(auto& a:healRows)if(qty[i]&&a.slot==ids[i])row=&a;
        if(!row)continue;
        const double g=row->percent==100?1e12:row->flat?row->flat:row->percent*.01*top;
        bool ok=hp+g>=.5*top;
        if(!best||(ok&&!enough)||(ok==enough&&(ok?g<gain:g>gain))){best=i+1;gain=g;enough=ok;}
    }
    return best;
}
