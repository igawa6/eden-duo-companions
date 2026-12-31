// Touch feedback, see companion/press.py. One finger, one area at a time; earlier ones finish
// their own movement. Times come from a clock: the host's tick rate follows the game.
#include "kk_press_gen.inc"
struct Press {
    enum { Idle, Down, Up, Drain, Fired, Done };
    struct Area { int state=Idle;double at=0;float from=0; };
    Area area[pressIds];
    std::vector<short> live;           // areas that are moving
    int held=0,seen=0;                 // id under the finger; that touch was already used up
    double sx=0,sy=0;
    double lit=-1e9;                   // the ring where the finger landed
    static constexpr double beat=48;

    static constexpr double dip=55,shortest=70,settle=300,drain=170,ring=55,shown=950;
    static double depth(int w,int h){return std::clamp(30.0/std::max(w,h),.035,.12);}
    // Down: quick squeeze. Up: back past the rest position and settle.
    static int squeeze(double ms,double d){double t=std::clamp(ms/dip,0.,1.);return int(std::lround(1000*(1-d*t*(2-t))));}
    static int spring(double ms,double d){return int(std::lround(1000*(1-d*std::exp(-ms/75)*std::cos(ms*6.2832/190))));}
    static int pop(double ms){return int(std::lround(1000*(1+std::max(0.,.13*std::exp(-ms/110)*std::cos(ms*6.2832/240)))));}

    void start(int id,int state,double now,float from=0){
        area[id].state=state;area[id].at=now;area[id].from=from;
        if(std::find(live.begin(),live.end(),short(id))==live.end())live.push_back(short(id));
    }
    // down: the host's answer for an area. put(name,value) publishes. result, equipped: of the
    // last purchase and equip, 0 none yet, 1 done, 2 refused.
    template<class DownFn,class Put>void step(const char* page,double now,const DownFn& down,const Put& put,int result,int equipped){
        const PressPage* here=nullptr;
        if(page)for(auto& p:pressPages)if(!std::strcmp(p.id,page))here=&p;
        int id=0;double x=0,y=0;const PressArea* spot=nullptr;
        if(here)for(int i=0;i<here->count;++i)if(down(here->area[i].id,x,y)){spot=here->area+i;id=spot->id;break;}
        if(id&&id!=held){held=id;seen=0;sx=x;sy=y;lit=now;start(id,Down,now);}
        // The host drops a tap or hold that travels more than 12 px.
        if(id&&!seen&&std::hypot(x-sx,y-sy)>12){seen=1;release(spot->hold,id,now);}
        if(id&&!seen&&spot->hold&&now-area[id].at>=spot->hold-10){seen=1;start(id,Fired,now);}
        if(!id&&held){if(!seen)release(holdOf(held),held,now);held=seen=0;}
        if(double t=now-lit;t<6*beat){
            put("qx",int(sx));put("qy",int(sy));put("qg",1+int(t/beat));
            double u=t/(6*beat);put("qz",int(330+720*u*(2-u)));
        }
        for(size_t i=0;i<live.size();){
            int n=live[i];auto& a=area[n];const PressArea* s=find(here,n);
            std::string k=std::to_string(n);double t=now-a.at;bool over=!s;
            if(s){
                double d=depth(s->w,s->h);
                if(a.state==Down&&s->hold)put("qf"+k,int(std::clamp(1000*t/(s->hold-10),0.,1000.)));
                else if(a.state==Down){put("qs"+k,squeeze(t,d));put("qf"+k,int(std::clamp(1000*t/110,0.,1000.)));}
                else if(a.state==Up){
                    // A quick tap still shows the whole squeeze.
                    if(s->kind==4&&equipped==1&&t>=a.from){start(n,Done,now);++i;continue;}
                    if(t<a.from){put("qs"+k,squeeze(shortest-a.from+t,d));put("qf"+k,1000);}
                    else if(t<a.from+settle){put("qs"+k,spring(t-a.from,d));if(t<a.from+70)put("qf"+k,1000);}
                    else over=true;
                    if(s->kind==4&&t<500)over=false;
                }
                else if(a.state==Drain){int f=int(a.from*(1-t/drain));if(f>0)put("qf"+k,f);else over=true;}
                else if(a.state==Fired){
                    // Full until the answer is in: saves always are, a purchase takes a tick or two.
                    bool learn=s->kind!=2;
                    int r=!learn?1:s->kind==3&&result==1?equipped:result;
                    put("qf"+k,1000);put("qr"+k,1);
                    if(r==1&&(!learn||t>30))start(n,Done,now);
                    else if((r==2&&t>30)||t>500)over=true;
                }
                else if(a.state==Done){
                    if(t<ring*5)put("qr"+k,1+int(t/ring));
                    put("qd"+k,1);put("qs"+k,pop(t));
                    if(t>shown)over=true;
                }
                else over=true;
            }
            if(over){a={};live.erase(live.begin()+i);}else ++i;
        }
    }
private:
    static const PressArea* find(const PressPage* p,int id){
        if(p)for(int i=0;i<p->count;++i)if(p->area[i].id==id)return p->area+i;
        return nullptr;
    }
    static int holdOf(int id){for(auto& p:pressPages)if(auto a=find(&p,id))return a->hold;return 0;}
    void release(int hold,int id,double now){
        double t=now-area[id].at;
        if(hold)start(id,Drain,now,float(std::clamp(1000*t/(hold-10),0.,1000.)));
        else start(id,Up,now,float(std::max(0.,shortest-t)));
    }
};
