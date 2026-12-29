#include "view.h"
#include "digits.h"
#include "journal_icons.h"
#include "menu_labels.h"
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
    // Both adventures share these touch targets. Only the artwork and the
    // contents of each ally row change when the player changes games.
    const int count=live?std::min(f.count,3):0;
    for(int i=0;i<count;i++){
        const auto& m=f.party[i];
        const int y=255+i*186;
        const bool low=m.max_hp&&m.hp*4<m.max_hp;
        const Color accent=low?0xff9386:gold;
        plate(506,y,691,178);
        // A single full-height portrait box keeps shoulders intact and
        // both games aligned. Let the panel show through transparent areas.
        const Color tint=j.x2||low?accent:0x9feaff;
        c.hgrad(508,y+2,231,174,tint,tint,j.x2?84:62,0);
        if(j.x2){
            c.hgrad(678,y+2,517,54,0x161315,0x14191c,124,61);
            c.hgrad(678,y+55,517,1,p.edge,p.mist,75,3);
        }else{
            c.hgrad(678,y+2,517,54,0x1a1c46,0x202245,157,65);
            c.hgrad(678,y+55,517,1,p.edge,p.mist,119,11);
        }
        row_portrait(m,508,y+176,87,host);
        label(host,strong40,692,y+42,m.name?m.name:"Ally",j.x2?233:476,
              !m.max_hp||m.hp?white:0xffada6);
        if(j.x2){
            if(m.status)label(host,strong32,1168,y+40,m.status,235,
                              m.max_hp&&!m.hp?accent:p.mist,Right);
            if(m.level>0){
                if(!menu_labels::level.draw(c,menu,host,692,y+87,25))
                    label(host,strong26,692,y+109,"Lv.",45,gold);
                label(host,strong36,792,y+112,to_string(m.level),57,white,Right);
            }
        }else if(m.gauge>=0){
            if(!menu_labels::overdrive.draw(c,menu,host,692,y+75,16))
                label(host,strong23,692,y+91,"Overdrive",109,gold);
            label(host,strong32,747,y+130,to_string(m.gauge)+"%",109,gold,Center);
            bar(c,694,y+149,106,9,m.gauge*.01f,m.gauge==100?0xffde62:0xfc944d);
        }
        // Each game uses its own labels, numerals and gauge colors on
        // the same HP and MP lines. Leave room for two five-digit values.
        for(int b=0;b<2;b++){
            const auto value=b?m.mp:m.hp,cap=b?m.max_mp:m.max_hp;
            const Color hue=j.x2?(b?0x88efcd:accent):(b?0xc9a5ff:low?0xff9588:0x84edbb);
            const int base=y+90+b*53;
            if(!menu_labels::stats[j.x2][b].draw(c,menu,host,823,base-22,27))
                label(host,strong29,823,base,b?"MP":"HP",54,hue);
            auto amount=[&](uint32_t n,int right){
                const int size=j.x2?(n>=10000?24:28):(n>=10000?28:32);
                if(!cap||!digits(c,menu,host,j.x2,n,right,base+3,size))
                    label(host,strong29,right,base,cap?to_string(n):"--",114,white,Right);
            };
            amount(value,1007);
            c.line(1027,base+3,1038,base-23,2,p.mist,210);
            amount(cap,1168);
            bar(c,826,base+9,342,8,cap?float(value)/cap:0,hue);
        }
    }
    if(count<3){
        const int y=255+186*count,h=550-186*count,cy=y+h/2;
        const int done=complete+j.done(0),total=collection+journey;
        // At the title screen leave the surface of the sphere visible.
        // A partial roster still needs an edge between its last ally
        // and the shortcut sitting in the remaining space.
        if(count||!j.x2)plate(506,y,691,h);
        else{
            c.hgrad(506,y,691,h,0x171717,0x0a1029,62,46);
            c.hgrad(506,y,691,2,p.edge,p.edge,122,16);
            c.hgrad(506,y+h-2,691,2,p.edge,p.edge,99,12);
        }
        const int radius=count==0?99:57;
        const int cx=count==0?851:602,mid=count==0?851:883;
        const int base=count==0?cy-77:cy;
        if(!count)c.disc(cx,base,radius-1,p.abyss,127);
        c.ring(cx,base,radius,9,p.abyss);
        c.ring(cx,base,radius+9,1.5f,p.edge);
        if(done)c.arc(cx,base,radius,radius,-90,-90+360.f*done/total,8,gold);
        journal_icon(c,cx,base,radius/2,j.x2,-1,gold);
        label(host,display47,mid,cy+(count==0?122:-3),"Journal",375,white,Center);
        label(host,strong32,mid,cy+(count==0?181:53),fraction(done,total),290,gold,Center);
        pointer(j.x2,host,1145,cy,1);
    }
    auto tile=[&](int i,string title,string value){
        const int x=43,y=255+i*140;
        if(j.x2)block(host,x,y,440,134,i==0&&j.goal().group>=0);
        else{
            plate(x,y,440,134);
            c.disc(x+63,y+67,60,p.spark,64,true);
            c.ring(x+63,y+67,44,1.5f,p.edge,138);
        }
        if(i<=1)journal_icon(c,x+63,y+67,34,j.x2,i==0&&j.goal().group>=0?j.goal().group:i,gold);
        else emblem(c,x+63,y+67,30,i==2?(live?3:13):12,gold);
        const int left=x+117,width=j.x2?291:272;
        label(host,strong36,left,y+58,title,width,white);
        label(host,body31,left,y+103,value,width,j.x2?gold:p.mist);
        if(!j.x2)arrow(c,x+411,y+67,1,10,gold);
        else if(i==0&&j.goal().group>=0)pointer(true,host,x,y+67,1);
    };
    const auto goal=j.goal();
    if(goal.group>=0){
        bool done=tracker::checked(tracker::group(j.x2,goal.group),j.marks(goal.group),goal.row);
        tile(0,done?"Goal complete":"Pinned goal",
             string(j.section(goal.group))+"  "+(goal.row<9?"0":"")+to_string(goal.row+1));
    }else tile(0,"Journey",fraction(j.done(0),journey)+" milestones");
    tile(1,j.x2?"Dresspheres":"Al Bhed primers",fraction(j.done(1),tracker::group(j.x2,1).size)+" recorded");
    if(live){
        const auto& reports=j.reports[j.x2];
        const auto& fight=reports.current.count?reports.current:reports.latest;
        uint64_t lost=0;
        for(int i=0;i<fight.count;i++)lost+=fight.members[i].hp.lost;
        tile(2,reports.current.count?"Current battle":"Battle report",
             fight.count?to_string(lost)+" HP lost":"No battle recorded");
    }else{
        const auto rooms=j.chart().saved.count();
        tile(2,"Map",to_string(rooms)+(rooms==1?" room visited":" rooms visited"));
    }
    const auto n=j.book().saved_count();
    tile(3,"Saved dialogue",to_string(n)+(n==1?" line":" lines"));
    plate(43,824,1154,110);
    c.fill(836,846,1,66,p.edge,105);
    auto stat=[&](int x,string name,string value,const menu_labels::Label* art=nullptr){
        if(!art||!art->draw(c,menu,host,x,862,32))
            label(host,strong29,x,888,name,192,gold);
        label(host,strong32,x+305,889,value,211,white,Right);
    };
    if(live){
        c.fill(427,846,1,66,p.edge,105);
        stat(78,"Gil",status_amount(f.gil),j.x2?&menu_labels::gil:nullptr);
        stat(477,"Time",play_time_text(f.play_seconds));
    }else{
        emblem(c,99,879,28,12,gold);
        label(host,strong29,151,888,"Auto open dialogue",500,gold);
        label(host,strong32,772,889,j.follow?"On":"Off",98,white,Right);
    }
    stat(866,"Transitions",j.reduced_motion?"Off":"On");
}
}
