// The position table keeps each skill's original purchase key, independent of zoom.
namespace touch {
using namespace std;
using namespace progress;
struct Point{int actor,pick,x,y,id;};
struct Link{int actor,x,y;};
#include "kk_tree_layout.inc"
static_assert(sizeof(points)/sizeof(*points)==sizeof(nodes)/sizeof(*nodes));
static double X(int x){return 400+100*x;}
static double Y(int y){return 2000-100*y;}
const Point* point(int actor,int pick){
    for(auto& p:points)if(p.actor==actor&&p.pick==pick)return &p;
    return nullptr;
}
const Node* node(int actor,int pick){
    for(auto& n:nodes)if(n.actor==actor&&nodePick(&n)==pick)return &n;
    return nullptr;
}
void bounds(int actor,int& w,int& h){
    for(auto& p:points)if(p.actor==actor){w=max(w,p.x);h=max(h,p.y);}
}
void update(Instance& s,const Mem& m,U save,int actor,int member){
    auto h=m.h;
    auto& z=s.touch;
    int cmd=exchange(z.command,0);
    auto page=h->get_text?h->get_text(h->userdata,"__page"):nullptr;
    auto seq=I(h,"@map_tap_seq");
    bool tree=page&&!strcmp(page,"tree")&&Mem::Heap(save)&&HasTree(actor);
    if(!tree){
        z.active=false;z.roster=false;z.pick=0;z.seq=seq;z.reset=0;
        z.shownActor=-1;z.wait=0;
        PubI(h,"kk.tWake",0);PubI(h,"kk.tReset",0);PubI(h,"kk.tRoster",0);PubI(h,"kk.tPick",0);return;
    }
    if(z.save!=save){z=TouchTree{};z.save=save;}
    auto& v=z.views[actor];
    auto focus=[&](double x,double y,double span){
        v.x=x;v.y=y;v.span=span;z.reset=4;
    };
    auto start=[&](){
        auto p=point(actor,z.first);
        focus(X(p?p->x:6),Y(p?p->y:0)-196,550);
        v.fit=false;v.pick=z.pick=0;
    };
    auto select=[&](int pick){
        auto p=point(actor,pick);
        if(!p)return;
        v.fit=false;v.pick=z.pick=pick;
        focus(X(p->x)+194,Y(p->y),540);
    };
    if(!z.active||actor!=z.actor||z.role!=member){
        bool changed=z.actor!=actor||z.role!=member;
        z.active=true;z.actor=actor;z.role=member;z.pick=v.pick;z.seq=seq;cmd=0;
        z.dirty=true;z.roster=false;z.first=0;z.list=0;
        s.purchase.command=0;s.purchase.reviewing=false;s.equip={};
        if(!v.x)start();
        else if(changed&&v.lastSpan>0)focus(v.lastX,v.lastY,v.lastSpan);
        else if(changed)z.reset=4;
    }
    double zoom=F(h,"@view_zoom:skillpan",1);
    if(!isfinite(zoom)||zoom<.2||zoom>5)zoom=1;
    if(!z.reset&&z.pick<10000&&!s.equip.open&&!s.purchase.reviewing&&!z.roster){
        double k=v.span/774;
        v.lastX=v.x+(F(h,"@view_pan_x:skillpan",0)+620/zoom-620)*k;
        v.lastY=v.y-(F(h,"@view_pan_y:skillpan",0)+387/zoom-387)*k;
        v.lastSpan=clamp(v.span/zoom,240.,2200.);
    }
    auto before=z.pick;
    if(!s.equip.open&&!s.purchase.reviewing){
        if(cmd==5)z.roster=!z.roster;
        if(!z.roster){
            if(seq!=z.seq&&seq>=0&&z.pick<10000){
                double x=F(h,"@map_tap_x"),y=F(h,"@map_tap_y"),best=47;
                int pick=0;
                for(auto& p:points)if(p.actor==actor){
                    double dist=hypot(x-X(p.x),y-Y(p.y));
                    if(dist<best){best=dist;pick=p.pick;}
                }
                if(isfinite(x)&&isfinite(y)&&v.span/zoom>1080){
                    v.fit=false;v.pick=z.pick=0;focus(x,y,550);
                }else if(pick)select(pick);
                else v.pick=z.pick=0;
            }
            if(cmd==2)start();
            if(cmd==3){
                if(v.fit)focus(v.oldX,v.oldY,v.oldSpan);
                else{
                    v.oldX=v.lastSpan?v.lastX:v.x;v.oldY=v.lastSpan?v.lastY:v.y;v.oldSpan=v.lastSpan?v.lastSpan:v.span;
                    int w=0,ht=0;bounds(actor,w,ht);
                    double span=max((w+2)*66.,(ht+2)*117.);
                    focus(X(0)+50*w,Y(0)-50*ht-.06*span,span);
                }
                v.fit=!v.fit;v.pick=z.pick=0;
            }
            if(cmd==4){z.pick=20000;z.list=0;z.dirty=true;}
            if(cmd==6){if(z.pick==20000)z.pick=v.pick;else z.pick=v.pick=0;}
            if(cmd==7&&v.pick)z.pick=v.pick+10000;
            if(cmd==8)select(s.progressInts["kk.branch"]);
            if(cmd==9)z.pick=v.pick;
            if(cmd>=10&&cmd<14&&z.pick==20000)select(z.targets[cmd-10]);
            if(cmd==14)z.list+=4;
            if(cmd==15)select(s.progressInts["kk.firstStep"]);
        }
    }
    z.seq=seq;
    if(z.dirty||before!=z.pick||cmd>1)s.community.dirty=true;
    PubI(h,"kk.tArea",3000+actor);PubI(h,"kk.tPick",z.pick);PubI(h,"kk.tRoster",z.roster);
    PubI(h,"kk.tFit",v.fit);
    const bool hold=z.reset&&z.shownActor==actor&&!I(h,"@flag:cmd.wake")&&z.wait<12;
    if(hold)++z.wait;
    else{z.wait=0;z.shownActor=actor;z.shownX=v.x;z.shownY=v.y;z.shownSpan=v.span;}
    PubI(h,"kk.tWake",z.reset>0);PubI(h,"kk.tReset",z.reset>0&&!hold);
    if(z.reset&&!hold)--z.reset;
    PubF(h,"kk.tx0",z.shownX-z.shownSpan*.5);PubF(h,"kk.tx1",z.shownX+z.shownSpan*.5);
    PubF(h,"kk.ty0",z.shownY-z.shownSpan*.5);PubF(h,"kk.ty1",z.shownY+z.shownSpan*.5);
}
void publish(Instance& s,const Mem& m,U save,int actor,int member){
    auto& z=s.touch;if(!z.active||actor!=z.actor)return;
    auto h=m.h;auto& stats=s.progressInts;
    U base=save+0x100+actor*0x300;
    auto actual=node(actor,z.pick%10000);
    if(z.dirty||s.ticks%60==0||s.purchase.feedback==89||s.purchase.feedback==149){
        z.dirty=false;z.badges.clear();z.ready.clear();z.first=0;
        auto owned=Names(m,base+0x100),open=Names(m,base+0xf0);
        vector<string> active;
        for(int j=0;j<(member?2:4);++j)active.push_back(Name(m,m.P(base+(member?0xe0:0)+8*j)));
        for(auto& n:nodes)if(n.actor==actor){
            string skill=n.skill;
            auto& b=z.badges[nodePick(&n)];
            b.icon=n.kind==3?5:n.kind>=0?n.kind:skill.rfind("P_",0)==0?4:skill.find("_C_")!=string::npos?0:FormNode(n)?2:1;
            if(find(owned.begin(),owned.end(),n.id)!=owned.end()){
                if(!z.first)z.first=nodePick(&n);
                b.state=find(active.begin(),active.end(),skill)!=active.end()?5:3;
            }else if(find(open.begin(),open.end(),n.id)!=open.end()){
                TreePurchase::Quote q;
                if(!s.purchase.blocked&&QuoteSkill(s,m,save,n,q)){
                    b.state=4;z.ready.push_back(nodePick(&n));
                }else if(m.D(base+0x2c0)>=unsigned(n.need)){
                    for(int j=0;j<6;++j)if(unsigned(n.cost[j])>m.D(OrbsAt(save,Purse(s.story.story))+4*j))b.state=2;
                }
            }
        }
    }
    int i=0;
    for(auto& p:points)if(p.actor==actor){
        auto b=z.badges[p.pick];string k="tn"+to_string(i++);
        PubI(h,k+"x",int(X(p.x)));PubI(h,k+"y",int(Y(p.y)));
        PubT(h,k+"s","module:kk:tn:"+to_string(b.state)+":"+to_string(b.icon)+":"+(p.pick==z.pick?"1":"0"));
    }
    PubT(h,"kk.tUp",Text(240,68,27,'c',"FFF0C9","-",z.ready.empty()?"Upgrades":"Upgrades   "+to_string(z.ready.size())));
    if(z.pick==20000){
        if(z.list>=int(z.ready.size()))z.list=0;
        bool rows=!z.ready.empty();
        if(rows){
            int count=min(4,int(z.ready.size())-z.list);
            stats["kk.upCount"]=count;
            for(int j=0;j<4;++j){
                string k=to_string(j);
                stats["kk.upPick"+k]=j<count?z.ready[z.list+j]:0;
                if(j>=count)continue;
                auto n=node(actor,z.ready[z.list+j]);
                if(!n)continue;
                s.progressText["kk.upName"+k]=Msg(605,83,34,'l',"FFF4D6","-",n->title);
                s.progressText["kk.upState"+k]=Text(349,83,29,'r',"B5F46B","-","Lv. "+to_string(n->level)+"    Show");
            }
        }
        for(int j=0;j<4;j++)z.targets[j]=stats["kk.upPick"+to_string(j)];
        PubI(h,"kk.tMore",z.ready.size()>4);
        PubT(h,"kk.tList",Text(750,90,34,'l',"FFDA57","-",rows?"Ready to learn: "+to_string(z.ready.size()):s.alerts.closed>=45?"Skills open again in free roam. Equipped attacks:":"Nothing to learn right now. Equipped attacks:"));
    }
    if(!actual)return;
    int state=stats["kk.state"];bool ready=s.purchase.quote.key!=0;
    string label=state==3?"Learned":ready?"Ready to learn":"Locked";
    string hint="";bool low=false;
    for(int j=0;j<6;++j){
        auto cost=actual->cost[j];if(!cost)continue;
        int wallet=int(m.D(OrbsAt(save,Purse(s.story.story))+4*j));string a=to_string(wallet),b=to_string(cost);
        low|=wallet<cost;
        PubT(h,"kk.tCost"+to_string(j),Text(206,54,26,'l',wallet<cost?"FFAE7B":"BDF883","-",a+" / "+b));
        PubT(h,"kk.tDebit"+to_string(j),Text(410,76,31,'l',"BDF883","-",a+" - "+b+" = "+to_string(wallet-cost)));
    }
    if(state!=3){
        hint=ready&&stats["kk.eShow"]&&!stats["kk.ePick"]?"Upgrades your equipped attack":"Owned / Cost";
        if(!ready){
            if(!FieldReady(m,save))label="Free roam only";
            else if(m.D(base+0x2c0)<unsigned(actual->need))label="Requires Lv. "+to_string(actual->need);
            else if(stats["kk.parents"])label="Needs prior skill";
            else if(state==2&&low)label="Need Z Orbs";
            else if(state==1&&actual->gate)label="Story locked";
            else if(state==2)label=low||std::any_of(actual->cost,actual->cost+6,[](int c){return c>0;})?"Learn in game menu":"Learn by training";
        }
        if(stats["kk.parents"])hint="Learn the earlier skill first";
    }else if(stats["kk.eShow"])hint=stats["kk.ePick"]?"Learned, not equipped yet":"Equipped and ready to use";
    else if(string(actual->skill).rfind("P_",0)==0)hint="Manage in Know-How";
    else if(FormNode(*actual))hint="Equip it under Attacks";
    if(s.purchase.feedback)label=s.purchase.success?"Learned!":"Not learned";
    if(s.room.failed&&!s.purchase.feedback)label="Learn in game menu";
    if(s.purchase.blocked){label="Edit unavailable";hint="Reload without saving";}
    PubT(h,"kk.tRank",Text(130,67,30,'l',"FFF2CD","-","Lv. "+to_string(actual->level)));
    PubT(h,"kk.tStatus",Text(382,67,30,'l',state==3||ready?"B5F46B":"FFBE84","-",label));
    PubT(h,"kk.tHint",Text(530,66,26,'l',"FFDA57","-",hint));
}
}
