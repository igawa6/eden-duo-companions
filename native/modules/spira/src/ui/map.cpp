#include "view.h"
#include "overlay.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <string>

namespace spira::ui {
namespace {
using namespace atlas;
struct Facility { unsigned id; const char* label; Color tint; };
constexpr Facility facilities[]={
    {Save,"Save sphere",0x83eaff}, {Shop,"Shop",0xffd97e}, {Inn,"Inn",0xffafd3},
    {Transport,"Travel",0xa3ffcd}, {Landmark,"Landmark",0xe5d4ff}
};
void trace(Canvas& c,const Chart& m,const Route& path){
    for(int i=1;i<path.count;++i){
        const auto a=m.position(path.stops[i-1]),b=m.position(path.stops[i]);
        const int ax=left+a.x,ay=top+a.y,bx=left+b.x,by=top+b.y;
        c.line(ax,ay,bx,by,12,ink,203);
        c.line(ax,ay,bx,by,7,gold);
        c.line(ax,ay,bx,by,2,0xffface);
        const float length=std::hypot(float(bx-ax),float(by-ay));
        if(length<98)continue;
        const float dx=(bx-ax)/length,dy=(by-ay)/length;
        const float x=(ax+bx)*.5f+6*dx,y=(ay+by)*.5f+6*dy;
        for(int pass:{0,1})for(int sign:{-1,1}){
            c.line(x-12*dx+sign*10*dy,y-12*dy-sign*10*dx,x,y,
                   pass?4:9,pass?0xfff8b7:ink);
        }
    }
}
void symbol(Canvas& c,int x,int y,const Facility& item,float size) {
    const auto hue=item.tint;
    auto line=[&](float ax,float ay,float bx,float by,float thick=.16f){
        c.line(x+ax*size,y+ay*size,x+bx*size,y+by*size,size*thick,hue);
    };
    const int r=int(size);
    c.disc(x,y+2,size+3,ink,221);
    c.disc(x,y,size+2,0x111937);
    c.ring(x,y,size+2,1.35f,hue,210);
    if(item.id==Save){
        orb(c,x,y,int(size*.76f),0x31e6ff);
        c.arc(x,y,size*.93f,size*.34f,0,190,1.7f,white,240);
        c.sparkle(x+r/3,y-r/3,r/3,white);
    }else if(item.id==Shop){
        // A striped merchant's awning and recessed counter.
        for(int n=-2;n<=2;++n){
            line(n*.23f,-.55f,n*.29f,-.17f,.21f);
            c.disc(x+n*.29f*r,y-.145f*r,r*.116f,hue);
        }
        line(-.54f,.04f,-.54f,.53f);line(.54f,.04f,.54f,.53f);
        line(-.62f,.53f,.62f,.53f);
        line(-.21f,.31f,.21f,.31f,.34f);
    }else if(item.id==Inn){
        c.disc(x-.32f*r,y-.15f*r,size*.19f,hue);
        line(-.67f,-.46f,-.67f,.51f);line(.68f,.02f,.68f,.53f);
        line(-.67f,.22f,.68f,.22f,.19f);line(-.03f,-.04f,.54f,-.04f,.31f);
        c.gem(x+r/4,y-r/2,std::max(1,r/10),std::max(2,r/5),hue);
    }else if(item.id==Transport){
        line(-.66f,-.26f,.62f,-.26f);line(.3f,-.55f,.62f,-.26f);line(.3f,.03f,.62f,-.26f);
        line(-.62f,.26f,.66f,.26f);line(-.3f,.55f,-.62f,.26f);line(-.3f,-.03f,-.62f,.26f);
    }else{
        c.gem(x,y,r/2,r*3/4,hue);c.gem(x,y,r/4,r/2,0x282550);c.sparkle(x,y,r/3,white);
    }
}
void marker(Canvas& c,int x,int y,bool selected,bool current,bool inset,unsigned poi,const Palette& p){
    const Color color=current?0x9cfff0:selected?gold:p.mist;
    const int r=inset?13:current||selected?20:14;
    if(!inset){
        c.disc(x,y,r*2+6,ink,207,true);
        c.disc(x,y+2,r+3,0x080a21,188);
    }
    if(selected||current){
        c.disc(x,y,r*1.9f,color,113,true);
        c.ring(x,y,r+4,1.6f,color,228);
        c.ring(x,y,r+2,1.6f,0x121330,204);
    }
    c.disc(x,y,r,0x152448);
    c.ring(x,y,r,2.1f,color);
    // Multiple facilities share one tap target and one caption.
    // Always show a service in preference to a general landmark.
    int services=0;
    for(const auto& f:facilities)if((poi&f.id)&&(services==0||f.id!=Landmark)){
        if(!services)symbol(c,x,y,f,float(r-2));
        else if(services<=2)symbol(c,x+(services==1?17:-17),y+12,f,10);
        ++services;
    }
    if(!poi){
        c.gem(x,y,r*3/5,r*3/4,color);
        c.gem(x,y,r/3,r/2,current?0x137da5:0x504682);
        c.sparkle(x,y,r/2,white,228);
    }
    if(current){
        // A stationary double ring means the party is in this room.
        // Only a verified Local position receives a direction wedge.
        c.ring(x,y,r+6,4.f,0x0c1931,218);
        c.ring(x,y,r+6,2.1f,0x8cfff1);
        c.gem(x,y-r-8,7,10,0x0c1931);
        c.gem(x,y-r-8,5,8,0x8cfff1);
        c.gem(x,y-r-9,2,4,white);
    }
    if(selected&&!inset){
        for(int pass:{0,1})for(int d:{-1,1})for(int v:{-1,1}){
            const auto hue=pass?gold:ink;
            const float weight=pass?2.6f:5.4f;
            c.line(x+26*d,y+15*v,x+26*d,y+26*v,weight,hue);
            c.line(x+26*d,y+26*v,x+15*d,y+26*v,weight,hue);
        }
    }
}
// The heading is the direction the field actor faces, even while stopped.
void heading_arrow(Canvas& c,int x,int y,float angle,float radius){
    const float dx=std::cos(angle),dy=-std::sin(angle);
    c.disc(x,y,radius*1.32f,0x12152c,193);
    c.disc(x,y,radius*1.16f,0x473678,138);
    c.ring(x,y,radius*1.17f,3.7f,0x9a66d3);
    c.ring(x,y,radius*1.22f,1.4f,0xffcaff);
    c.ring(x,y,radius*1.04f,1.4f,0x3c1a67);
    auto pt=[&](float f,float s){
        return Pt{x+radius*(f*dx-s*dy),y+radius*(f*dy+s*dx)};
    };
    const auto tip=pt(.99f,0),base=pt(-.43f,0);
    for(int pass=0;pass<2;++pass)for(int d:{-1,1}){
        const auto wing=pt(-.69f,d*.63f);
        if(!pass){
            c.line(tip.x,tip.y,wing.x,wing.y,5.4f,ink,245);
            c.line(base.x,base.y,wing.x,wing.y,5.4f,ink,245);
            continue;
        }
        for(int i=0;i<=24;++i){
            const float t=float(i)/24;
            c.line(tip.x,tip.y,base.x+(wing.x-base.x)*t,base.y+(wing.y-base.y)*t,1.6f,
                   d==1?0xffb011:0xffef53);
        }
        c.line(tip.x,tip.y,wing.x,wing.y,1.4f,0xfffee4,251);
    }
}
const char* description(Sign sign){
    switch(sign){
    case Sign::Player:return "You are here";
    case Sign::Door:return "Door";
    case Sign::Save:return "Save sphere";
    case Sign::Shop:return "Shop";
    case Sign::Inn:return "Inn";
    case Sign::Travel:return "Travel";
    case Sign::Person:return "NPC";
    case Sign::Talk:return "NPC in reach";
    case Sign::Exit:return "Exit";
    }
    return "";
}
void room_symbol(Canvas& c,const Marker& pin,int x,int y,float yaw,bool selected,bool preview=false){
    const auto sign=pin.sign;
    if(selected&&!preview&&sign!=Sign::Player){
        c.disc(x,y,35,gold,124,true);
        c.ring(x,y,24,2.5f,ink);
        c.ring(x,y,23,1.5f,gold);
    }
    switch(sign){
    case Sign::Player:heading_arrow(c,x,y,yaw,preview?17:21);return;
    case Sign::Door:case Sign::Exit:{
        const int r=preview?13:10;
        c.fill(x-r-2,y-r-1,r*2+5,r*2+5,ink,231);
        c.grad(x-r,y-r,2*r+1,2*r+1,0xf2ffb9,0x4dff89);
        c.fill(x-r+3,y-r+3,2*r-5,2*r-4,0x165246);
        c.fill(x+1,y-r+4,r-5,2*r-5,0x9cffa7);
        break;
    }
    case Sign::Person:case Sign::Talk:{
        const bool contact=sign==Sign::Talk;
        const int r=preview?15:contact?14:11;
        c.disc(x,y+1,r+3,0x091331,234);
        c.disc(x,y,r+1,contact?0xffe39e:0xb9f5ff);
        c.disc(x,y,r-1,contact?0xb3511e:0x116593);
        float u=r*.245f;
        c.disc(x,y-u*1.52f,u*1.25f,white);
        // A simple head and shoulders distinguishes an interaction from
        // the save sphere at the smallest size.
        c.line(x-u*1.64f,y+u*1.8f,x-u*.55f,y+u,u*1.21f,white);
        c.line(x+u*1.64f,y+u*1.8f,x+u*.55f,y+u,u*1.21f,white);
        c.line(x-u,y+u*1.56f,x+u,y+u*1.56f,u*1.98f,white);
        if(contact&&!preview){
            c.arc(x,y,20,20,18,162,2.3f,gold);
            c.arc(x,y,20,20,198,342,2.3f,gold);
        }
        break;
    }
    case Sign::Save:case Sign::Shop:case Sign::Inn:case Sign::Travel:{
        int i=sign==Sign::Shop?1:sign==Sign::Inn?2:sign==Sign::Travel?3:0;
        symbol(c,x,y,facilities[i],preview?19:17);
        if((pin.services&Inn)&&i!=2)symbol(c,x+16,y+13,facilities[2],10);
        if((pin.services&Save)&&i!=0)symbol(c,x-16,y+13,facilities[0],10);
        break;
    }
    }
}
} // namespace

void View::map(const Journal& j,const Host* host){
    const auto& m=j.chart();
    const bool local=m.area()>=0;
    const bool any=!m.empty();
    const bool room=room_art.draw(c,m,j.scene,host,pins);
    // Only the chart between the two rows belongs to the zoomable layer.
    // A pressed command always identifies the displayed scale, including
    // a Region fallback when the current field has no mounted floor plan.
    auto menu_item=[&](int x,int w,const char* text,bool on,bool enabled){
        const bool cursor=j.x2&&on&&x<485;
        if(j.x2){
            block(host,x+1,165,w-4,72,on);
            if(cursor)pointer(true,host,x+12,201,1,true);
        }
        else{
            if(on&&!overlay(menu,host,c.pixels.data(),W,H,{x,162,w,78},Overlay::Stat))
                c.hgrad(x,163,w,75,0x46397f,0x506296,189,211);
            if(on){
                c.hgrad(x+2,165,w-4,2,p.hot,p.edge,199,42);
                c.hgrad(x+6,237,w/2-6,2,p.edge,gold,17,244);
                c.hgrad(x+w/2,237,w/2-6,2,gold,p.edge,244,17);
            }
            if(x>44)c.fill(x-2,174,1,52,p.edge,117);
        }
        const int span=w-(cursor?50:j.x2?20:14);
        const auto& face=Canvas::width(strong32,text)>span?strong29:strong32;
        label(host,face,x+w/2+(cursor?17:0),212,text,span,on?gold:enabled?white:p.edge,Center,enabled?255:138);
    };
    menu_item(43,145,"World",!local,true);
    menu_item(191,148,"Region",local&&!room,any);
    menu_item(342,140,"Local",room,m.can_enter()&&host&&(!m.inside()||room));
    menu_item(485,127,"Here",false,m.live());
    menu_item(615,199,m.recalled?"This run":"Past visits",m.recalled,m.has_memory()||m.recalled);
    menu_item(938,143,"Fit",false,any);
    for(int pos:{825,1083}){
        const int mid=pos+55;
        if(j.x2)block(host,pos+2,165,107,72);
        else panel(c,p,pos+2,165,107,72,false,true);
        c.fill(mid-16,199,33,5,gold,any?255:125);
        if(pos>900)c.fill(mid-2,185,5,33,gold,any?255:125);
    }
    const Route path=room?Route{}:m.route();
    if(!room){
        map_art.draw(c,m);
        trace(c,m,path);
    }
    const bool inset= !local && [&](){
        for(int i=0;i<m.size();++i)if(m.shown(i)&&region(j.x2,i)->x<0)return true;
        return false;
    }();
    if(inset)label(host,strong23,left+1035,top+38,"Other areas",198,p.mist,Center);
    const std::string title=local?region(j.x2,m.area())->name:"Spira";
    const int tx=left+10,ty=top+8;
    const auto& face=Canvas::width(strong32,title)<242?strong32:strong26;
    const int tw=std::clamp(36+std::max(Canvas::width(face,title),font.measure(host,j.x2,title,23)),136,276);
    const Color rim=j.x2?0xffdfa4:0xc1e5ff;
    c.grad(tx,ty,tw,44,j.x2?0x474036:0x323555,p.abyss,231,244);
    c.hgrad(tx,ty,tw,2,rim,rim,232,44);
    c.hgrad(tx,ty+42,tw,2,rim,rim,195,12);
    c.fill(tx,ty,3,44,rim,211);
    c.gem(tx+tw-9,ty+22,3,7,rim,203);
    label(host,face,tx+16,ty+32,title,tw-32,gold);
    if(room){
        const auto selected=pins.index(j.marker);
        for(int i=1;i<pins.count;++i){
            const auto& pin=pins.items[i];
            if(!pin.lifted())continue;
            const int x=left+pin.origin.x,y=top+pin.origin.y;
            const int tx=left+pin.center.x,ty=top+pin.center.y;
            const auto hue=i==selected?gold:0xf0ffffu;
            c.line(x,y,tx,ty,4.2f,ink,224);
            c.line(x,y,tx,ty,1.8f,hue,238);
            c.disc(x,y,4.9f,ink);
            c.disc(x,y,3.2f,hue);
        }
        for(int i=pins.count-1;i>=0;i--){
            const auto& pin=pins.items[i];
            room_symbol(c,pin,left+pin.center.x,top+pin.center.y,j.scene.yaw,i==selected);
        }
    }else{
        const auto names=m.labels();
        if(local)for(int i=0;i<m.size()&&i<int(names.size());++i)if(names[i].w){
            const auto& b=names[i];
            const auto pt=m.position(i);
            const int x=left+pt.x,y=top+pt.y;
            const int wide=std::min(b.w,Canvas::width(strong23,m.name(i))+22);
            const int bx=b.x+(b.w-wide)/2;
            const int tx=left+std::clamp(pt.x,bx+9,bx+wide-9);
            const int ty=top+std::clamp(pt.y,b.y+1,b.y+b.h-1);
            c.line(x,y,tx,ty,3.5f,ink,156);
            c.line(x,y,tx,ty,1.5f,i==m.focus()?gold:p.mist,227);
        }
        for(int i=0;i<m.size();++i)if(m.shown(i)){
            const auto pt=m.position(i);
            const bool extra=!local&&region(j.x2,i)->x<0;
            const auto markers=local?m.facilities(m.area(),i):0;
            marker(c,left+pt.x,top+pt.y,i==m.focus(),i==m.here(),extra,markers,p);
        }
        for(int i=0;i<m.size()&&i<int(names.size());++i)if(names[i].w){
            const auto& b=names[i];
            const int x=left+b.x,y=top+b.y;
            const bool chosen=i==m.focus(),current=i==m.here();
            const Color shade=chosen?gold:current?0xaaffec:white;
            const std::string name=m.name(i);
            const int tw=std::min(b.w,Canvas::width(strong23,name)+22),lo=x+(b.w-tw)/2;
            if(!local&&region(j.x2,i)->x<0){
                if(chosen)c.hgrad(x,y,b.w,b.h,p.bloom,p.abyss,215,30);
            }else{
                const Color field=j.x2?(chosen?0x665337:0x303234):(chosen?0x49487c:0x171b38);
                c.grad(lo,y,tw,b.h,field,p.abyss,chosen?245:213,239);
                c.fill(lo,y,tw,chosen?2:1,shade,chosen?244:current?183:107);
                c.fill(lo,y+b.h-1,tw,1,shade,chosen?245:current?173:78);
            }
            label(host,strong23,x+b.w/2,y+b.h/2+8,name,tw-6,shade,Center);
        }
    }
    for(int edge:{top-1,top+height}){
        c.fill(left-1,edge,width+2,1,p.edge,237);
        c.gem(left-1,edge,4,4,gold);
        c.gem(left+width,edge,4,4,gold);
    }
    for(int edge:{left-1,left+width})c.fill(edge,top,1,height,p.edge,221);
    if(!any){
        window(c,p,149,443,942,184);
        label(host,strong40,620,517,"Uncharted waters",900,gold,Center);
        const auto line=!j.active()?"Load a game to start charting your route.":
            "The map opens as you visit a recognized area.";
        label(host,body31,620,576,line,900,p.mist,Center);
    }
    // The detail strip stays visible at every zoom. Its arrows reach
    // every marker, including tightly packed dots.
    if(j.x2||!any)window(c,p,43,831,1154,114);
    else{
        overlay(menu,host,c.pixels.data(),W,H,{43,831,1154,114},Overlay::Strip);
        formation_strip(c,43,831,1154,114,561,-27,true);
    }
    if((room?pins.count:m.count())>1){pointer(j.x2,host,91,889,-1);pointer(j.x2,host,1149,889,1);}
    if(!any){
        label(host,body31,620,900,m.has_memory()?"Select Past visits to view an earlier journey.":
              "Only places you visit will be shown.",1061,white,Center);
    }else if(room){
        const std::string name=m.name(m.here());
        label(host,Canvas::width(strong36,name)>407?strong29:strong36,158,881,name,410,gold);
        label(host,body24,158,918,pins.count?"Current location":"Room layout",390,p.mist);
        if(j.x2)c.fill(576,850,1,77,p.edge,107);
        if(!pins.count){
            label(host,body28,842,895,"Waiting for field position",458,p.mist,Center);
        }else{
            int chosen=std::max(0,pins.index(j.marker));
            const auto& pin=pins.items[chosen];
            room_symbol(c,pin,629,888,j.scene.yaw,false,true);
            std::string kind=description(pin.sign);
            if(pin.services&&pin.sign==Sign::Shop&&(pin.services&Inn))kind+=" and inn";
            if(pin.services&&pin.sign!=Sign::Save&&(pin.services&Save))kind+=" / Save";
            label(host,strong32,672,883,kind,418,white);
            const auto info=pin.services?"Through this door":
                pin.sign==Sign::Player?"Tap an icon for details.":
                pin.sign==Sign::Person?"Approach to interact.":
                pin.sign==Sign::Talk?"Ready to talk.":"In this room";
            label(host,body24,672,918,info,420,p.mist);
        }
    }else{
        const int idx=m.focus();
        const std::string name=m.name(idx);
        label(host,Canvas::width(strong36,name)>407?strong29:strong36,158,881,name,410,gold);
        const bool here=m.here()>=0&&m.here()==idx;
        std::string distance=here?"You are here":m.past(idx)?"Past visit":
                             m.live()?(local?"Selected place":"Selected area"):"Last charted";
        if(local&&!here&&m.here()>=0){
            if(path.links()<0)distance=m.past(idx)?"Past visit / No known route":"No known route";
            else{
                bool history=false;
                for(int k=1;k<path.count;++k)history|=m.past(path.stops[k]);
                distance=std::to_string(path.links())+(path.links()==1?" link":" links")+
                         (history?" via past visits":" from here");
            }
        }
        label(host,body24,158,918,distance,390,here?0x9cfff0:path.links()>0?gold:p.mist);
        const unsigned services=local?m.facilities(m.area(),idx):0;
        if(j.x2)c.fill(576,850,1,77,p.edge,107);
        if(!local){
            if(j.x2)block(host,590,841,500,92);
            label(host,strong32,844,880,"Open region map",448,white,Center);
            label(host,body24,844,918,m.recalled?"Including past visits":"Only this journey",448,p.mist,Center);
            arrow(c,1067,888,1,10,gold);
        }else{
            const bool cycle=m.can_cycle_service();
            const int span=cycle?298:506;
            if(cycle){
                if(j.x2)block(host,895,848,194,79);
                else panel(c,p,895,848,194,79,false,true);
                label(host,strong26,992,897,"Next service",180,gold,Center);
            }
            if(!services)label(host,body28,586+span/2,898,"No marked facilities",span-22,p.mist,Center);
            int n=0;
            for(const auto& f:facilities)if(services&f.id)++n;
            int k=0;
            for(const auto& f:facilities)if(services&f.id){
                int x=586+span*(2*k+1)/(2*n);
                symbol(c,x,870,f,21);
                label(host,strong23,x,924,span/n<143&&f.id==Save?"Save":f.label,span/n-5,f.tint,Center);
                ++k;
            }
        }
    }
    if(!m.confirm)return;
    c.fill(41,155,1158,793,0x070720,171);
    window(c,p,152,359,936,378);
    label(host,strong40,620,440,"Show past visits?",846,gold,Center);
    label(host,body31,620,507,"This may reveal places from another save.",840,white,Center);
    label(host,body28,620,552,"You can hide them again with This run.",840,p.mist,Center);
    c.hgrad(228,583,392,1,p.edge,p.edge,21,173);
    c.hgrad(620,583,392,1,p.edge,p.edge,173,21);
    for(int n=0;n<2;n++){
        int x=230+405*n;
        if(j.x2)block(host,x,612,375,88,!n);
        else panel(c,p,x,612,375,88,!n,true);
        if(!n)pointer(j.x2,host,x+48,656,1);
        label(host,strong32,x+(n?187:214),667,n?"Show visits":"Keep hidden",n?337:268,n?white:gold,Center);
    }
}
} // namespace spira::ui
