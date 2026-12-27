#include "view.h"
#include "journal_icons.h"
#include "overlay.h"

namespace spira::ui {
using std::string;
using std::to_string;

void View::home(const Journal& j,const Host* host){
    const auto& f=j.frame;
    const bool live=j.active();
    auto plate=[&](int x,int y,int w,int h){
        if(j.x2)window(c,p,x,y,w,h);
        else{
            c.grad(x,y,w,h,0x343862,0x191a37,214,237);
            c.hgrad(x,y,w,2,p.mist,p.edge,184,56);
            c.fill(x,y+h-2,w,2,ink,171);
        }
    };
    auto fraction=[](int n,int size){return to_string(n)+" / "+to_string(size);};
    int r=-1,k=-1;
    const bool located=live&&j.chart().raw_room()==f.location&&
                       atlas::locate(j.x2,f.location,r,k);
    const auto* region=located?atlas::region(j.x2,r):nullptr;
    const string area=region?region->name:j.x2?"Final Fantasy X-2":"Final Fantasy X";
    const string place=region?region->places[k].name:live?"Map":
                       j.program==(j.x2?Game::X2:Game::X)?"Title screen":"Field guide";
    if(!j.x2)overlay(menu,host,c.pixels.data(),W,H,{43,157,1154,89},Overlay::Strip,160);
    emblem(c,96,201,29,13,gold);
    label(host,strong40,151,215,area,433,gold);
    label(host,body34,1112,214,place,502,p.mist,Right);
    pointer(j.x2,host,1154,201,1);

    const int journey=tracker::group(j.x2,0).size;
    const int collection=j.count(false),complete=j.count(true);
    if(live){
        const int count=std::min(f.count,3);
        for(int i=0;i<count;i++){
            const auto& m=f.party[i];
            const int x=43+i*385,cx=x+189;
            plate(x,255,379,277);
            const Color glow=m.max_hp&&m.hp<m.max_hp/4?0xff8a81:j.x2?0xffb3db:0x9feaff;
            c.disc(cx,352,145,glow,101,true);
            c.arc(cx,350,88,88,192,348,1.8f,glow,185);
            c.arc(cx,350,88,88,12,168,1.8f,glow,185);
            for(int sign:{-1,1})c.gem(cx+92*sign,350,5,7,gold);
            orb(c,cx,350,77,glow);
            if(!m.name||(j.x2&&!m.status)||
               !portraits.draw(host,j.x2,m.name,c.pixels.data(),W,H,cx,350,75,m.status))
                label(host,display71,cx,375,m.name?string(m.name,1):"?",110,white,Center);
            label(host,strong36,cx,469,m.name?m.name:"Ally",335,white,Center);
            for(int b=0;b<2;++b){
                int left=x+20+175*b;
                auto value=b?m.mp:m.hp,cap=b?m.max_mp:m.max_hp;
                Color hue=b?(j.x2?0x88efcd:0xc9a5ff):j.x2?0xffdc74:0x84edbb;
                if(!b&&cap&&value*4<cap)hue=0xff9588;
                label(host,strong23,left,500,b?"MP":"HP",49,hue);
                label(host,strong26,left+157,500,cap?to_string(value):"--",101,white,Right);
                bar(c,left,508,157,7,cap?float(value)/cap:0,hue);
            }
        }
        if(count<3){
            int x=43+385*count,w=1197-x;
            plate(x,255,w,277);
            journal_icon(c,x+w/2,339,45,j.x2,-1,p.mist);
            label(host,strong36,x+w/2,426,"Collections",w-30,gold,Center);
            label(host,strong32,x+w/2,480,fraction(complete,collection),w-30,white,Center);
        }
    }else{
        // Only device checkmarks are known before the selected save is loaded.
        plate(43,255,1154,277);
        int done=complete+j.done(0),total=collection+journey;
        c.disc(207,392,145,p.hot,72,true);
        c.ring(207,392,104,2,p.edge,133);
        c.ring(207,392,94,7,p.abyss);
        if(done)c.arc(207,392,94,94,-90,-90+360.f*done/total,7,gold);
        journal_icon(c,207,392,56,j.x2,-1,gold);
        label(host,j.x2?display55:strong54,366,359,"Journal",530,white);
        label(host,strong40,1090,357,fraction(done,total),271,gold,Right);
        bar(c,366,392,724,13,float(done)/total,p.hot);
        label(host,body34,366,473,"Collections",390,p.mist);
        label(host,strong32,1090,473,fraction(complete,collection),234,white,Right);
        pointer(j.x2,host,1150,394,1);
    }
    auto tile=[&](int i,string title,string value){
        int x=43+i%2*584,y=548+i/2*134;
        plate(x,y,570,124);
        if(i<=1)journal_icon(c,x+63,y+62,34,j.x2,i,gold);
        else emblem(c,x+63,y+62,30,i==2?(live?3:13):12,gold);
        label(host,strong36,x+125,y+52,title,382,white);
        label(host,body31,x+125,y+95,value,382,p.mist);
        arrow(c,x+528,y+62,1,11,gold);
    };
    tile(0,"Journey",fraction(j.done(0),journey)+" milestones");
    tile(1,j.x2?"Dresspheres":"Al Bhed primers",fraction(j.done(1),tracker::group(j.x2,1).size)+" recorded");
    if(live){
        const auto& reports=j.reports[j.x2];
        const auto& fight=reports.current.count?reports.current:reports.latest;
        uint64_t lost=0;
        for(int i=0;i<fight.count;i++)lost+=fight.members[i].hp.lost;
        tile(2,reports.current.count?"Current battle":"Battle report",
             fight.count?to_string(lost)+" HP lost":"No battle recorded");
    }else tile(2,"Map",to_string(j.chart().saved.count())+" rooms visited");
    const auto n=j.book().saved_count();
    tile(3,"Saved dialogue",to_string(n)+(n==1?" line":" lines"));
    plate(43,824,1154,110);
    c.fill(836,846,1,66,p.edge,105);
    auto stat=[&](int x,string name,string value){
        label(host,strong29,x,888,name,192,gold);
        label(host,strong32,x+305,889,value,189,white,Right);
    };
    if(live){
        c.fill(427,846,1,66,p.edge,105);
        auto pad=[](int v){return (v<10?"0":"")+to_string(v);};
        stat(78,"Gil",f.gil<0?"--":to_string(f.gil));
        stat(477,"Time",f.play_seconds<0?"--":pad(f.play_seconds/3600)+":"+pad(f.play_seconds/60%60));
    }else{
        emblem(c,99,879,28,12,gold);
        label(host,strong29,151,888,"Auto open dialogue",500,gold);
        label(host,strong32,772,889,j.follow?"On":"Off",98,white,Right);
    }
    stat(866,"Transitions",j.reduced_motion?"Off":"On");
}
}
