#include "view.h"
#include <algorithm>
#include <cstdio>
#include <string>
#include <utility>

namespace spira::ui {
namespace {
using std::string;
using std::to_string;
string pair_text(int n,int total){return to_string(n)+" / "+to_string(total);}
string pad(int n){return (n<10?"0":"")+to_string(n);}
string number(int64_t n) {
    string s=to_string(n);
    for(int i=int(s.size())-3;i>0;i-=3)s.insert(i,",");
    return s;
}
string clock_text(int t){
    if(t<0)return "--:--";
    return pad(t/3600)+":"+pad(t/60%60);
}
std::pair<string,string> wrap(const string& s,const Face& font,int maxw){
    if(Canvas::width(font,s)<=maxw)return {s,{}};
    size_t at=s.find_last_of(' ');
    while(at!=string::npos&&Canvas::width(font,s.substr(0,at))>maxw){
        if(!at)break;
        at=s.find_last_of(' ',at-1);
    }
    return at==string::npos?std::make_pair(s,string{}):std::make_pair(s.substr(0,at),s.substr(at+1));
}
int class_icon(const char* n) {
    if(!n)return 11;
    for(auto a: {std::pair<const char*,int>{"Yuna",4},{"Tidus",3},{"Wakka",5},{"Auron",3},
            {"Kimahri",6},{"Rikku",7},{"Lulu",11},{"Paine",3}})
        if(!std::strcmp(n,a.first))return a.second;
    return 2;
}

}

const Canvas& View::paint(const Journal& j,const Host* host) {
    if(painted!=int(j.x2)){
        p=Palette::for_game(j.x2);
        backdrop(scene,j.x2);
        painted=int(j.x2);
    }
    c.pixels=scene.pixels;
    const bool party_mode=j.tab==Tab::Party;
    const char* name=party_mode?(j.active()&&j.frame.mode==Mode::Battle?"Battle":"Party"):
                              j.tab==Tab::Journey?"Journey":j.tab==Tab::Dialogue?"Dialogue":"Collections";
    c.grad(0,149,W,63,ink,ink,10,100);
    c.grad(0,212,W,102,ink,ink,100,0);
    heading(j,name);
    if(party_mode){
        if(j.active())party(j,host);else waiting(j);
    }else if(j.tab==Tab::Dialogue)dialogue(j,host);
    else if(j.group()==-1)groups(j);else list(j);
    tabs(j);
    return c;
}
void View::heading(const Journal& j,const char* title){
    c.type(strong23,54,47,j.x2?"FINAL FANTASY X-2":"FINAL FANTASY X",p.mist,Left,5);
    c.type(display80,48,124,title);
    c.fill(22,150,W-44,2,ink,108);
    c.hgrad(33,148,562,2,p.mist,p.spark,100,255);
    c.hgrad(595,148,608,2,p.spark,p.edge,255,106);
    c.sparkle(670,148,12,white);
    // The choosing tabs stay visible while browsing the other game's notes.
    int x=887,y=35;
    c.fill(x-1,y-1,316,88,p.abyss,209);
    for(int i=0;i<2;i++){
        int u=x+i*158;
        bool on=bool(i)==j.x2;
        if(on){
            c.grad(u,y,156,83,p.dusk,p.bloom,223);
            c.grad(u,y,156,40,p.mist,p.mist,64,0);
            c.fill(u,y+79,156,4,gold);
            c.sparkle(u+78,y+81,8,white);
        }
        c.fill(u,y,156,1,p.edge,190);
        c.type(strong40,u+78,y+55,i?"X-2":"X",on?gold:p.mist,Center,2,on?255:208);
    }
}
void View::tabs(const Journal& j) {
    constexpr int top=959;
    c.grad(0,top,W,H-top,0x201e50,0x0b0d30,216,250);
    c.fill(0,top,W,2,p.edge,165);
    const char* names[]={"Party","Journey","Collections","Dialogue"};
    for(int i=0;i<4;i++){
        int left=W*i/4,w=W*(i+1)/4-left,mid=left+w/2;
        bool on=int(j.tab)==i;
        if(on){
            c.grad(left,top,w,H-top,p.dusk,p.field,232,134);
            c.grad(left,top,w,60,p.hot,p.spark,59,8);
            c.fill(left,top,w,3,gold);
            c.gem(mid,top+3,10,9,gold);
            c.sparkle(mid,top,13,white);
        }
        if(i)c.fill(left,top+24,1,71,p.edge,124);
        const auto& face=strong36;
        int group_width=Canvas::width(face,names[i])+76;
        int start=mid-group_width/2;
        emblem(c,start+26,1021,28,i==3?12:i,on?gold:p.mist);
        c.type(face,start+71,1034,names[i],on?white:p.mist,Left,0,on?255:215);
    }
}
void View::page_number(const Journal& j){
    if(j.pages()<=1)return;
    arrow(c,928,205,-1,15);arrow(c,1154,205,1,15);
    c.type(strong32,1041,216,pair_text(j.offset()+1,j.pages()),white,Center);
    c.hgrad(865,246,153,1,p.edge,pale,0,185);
    c.hgrad(1018,246,178,1,pale,p.edge,185,0);
}
void View::groups(const Journal& j){
    int done=j.count(true),n=j.count(false);
    c.type(display47,53,221,"Field guide");
    c.type(strong32,1181,218,pair_text(done,n),gold,Right);
    bar(c,397,200,582,11,float(done)/n,p.hot);
    static constexpr int icons[2][7]={{1,3,11,5,7,9,6},{11,5,9,10,7,4,6}};
    for(int i=1;i<tracker::groups(j.x2);i++){
        auto& g=tracker::group(j.x2,i);
        int y=261+(i-1)*96,z=y+44;
        panel(c,p,43,y,1154,88,false,true);
        auto accent=blend(p.hot,p.mist,i*24);
        c.hgrad(44,y+1,127,86,p.dusk,p.bloom,189,1);
        emblem(c,109,z,30,icons[j.x2][i-1],accent);
        c.type(strong36,179,z+13,j.section(i));
        const int d=j.done(i);
        bar(c,627,z-5,286,10,d/float(g.size),d==g.size?gold:accent);
        c.type(strong32,1075,z+11,pair_text(d,g.size),d==g.size?gold:p.mist,Right);
        arrow(c,1148,z,1,11,p.mist);
    }
}
void View::list(const Journal& j){
    int idx=j.group();
    const auto& group=tracker::group(j.x2,idx);
    int done=j.done(idx);
    int x=idx?137:54;
    if(idx)arrow(c,81,205,-1,16);
    std::string title=j.section(idx);
    if(Canvas::width(display39,title)<449-x)c.type(display39,x,215,title,white);
    else if(Canvas::width(strong32,title)<449-x)c.type(strong32,x,214,title,white);
    else c.type(strong26,x,211,title,white);
    panel(c,p,474,167,183,60,false,true);
    c.type(strong26,565,206,j.list_open?"Hide list":"Reveal list",gold,Center);
    c.type(strong29,795,214,pair_text(done,group.size),gold,Right);
    bar(c,x,234,795-x,7,done/float(group.size),p.hot);
    page_number(j);
    int selection=std::clamp(j.focus[j.x2][idx],0,group.size-1);
    for(int r=0;r<rows;r++){
        int i=j.offset()*rows+r;
        int y=264+r*89,cy=y+41;
        if(i>=group.size)break;
        bool known=j.known(idx,i);
        bool automatic=(j.automatic(idx)>>i)&1u;
        bool marked=(j.marks(idx)>>i)&1u;
        bool selected=selection==i;
        panel(c,p,43,y,1154,82,selected,true);
        if(selected){
            c.hgrad(161,y+1,692,79,j.x2?0xa32783:0x6841b8,p.dusk,160,0);
            c.gem(41,cy,10,16,gold);c.sparkle(41,cy,10,white);
        }
        c.fill(162,y+13,1,55,p.edge,99);
        c.disc(104,cy,22,ink,182);
        c.ring(104,cy,22,2,marked?gold:p.edge,223);
        if(marked){
            c.disc(104,cy,19,automatic?0x197378:p.bloom,245);
            Color ok=automatic?p.hot:gold;
            c.line(93,cy,102,cy+9,4.5f,ok);c.line(102,cy+9,116,cy-10,4.5f,ok);
        }
        c.type(strong26,195,cy+9,pad(i+1),selected?gold:p.edge,Left,1);
        const auto* item=j.item_name(i);
        auto& font=Canvas::width(strong36,item)>680?strong29:strong36;
        c.type(font,265,cy+12,item,known?(marked?p.mist:white):(selected?p.mist:p.edge),Left,0,marked&&!selected?213:255);
        if(!known && selected)emblem(c,879,cy,19,8,gold);
        if(automatic)c.type(strong23,1099,cy+8,idx?"OWNED":"CLEARED",p.hot,Right,2);
        else if(marked)c.type(strong23,1099,cy+8,"MARKED",gold,Right,2);
        if(selected)c.gem(1149,cy,7,11,gold);else c.gem(1149,cy,5,7,p.edge,135);
    }
    const auto& chosen=group.items[selection];
    c.grad(43,805,1154,136,ink,p.abyss,206,168);
    c.fill(43,805,1154,2,p.edge,179);
    bool seen=j.known(idx,selection);
    bool shown=j.show_hint();
    c.type(strong23,76,842,(shown?"HINT  ":seen?"ENTRY  ":"HIDDEN  ")+pad(selection+1),gold,Left,3);
    c.type(body24,1164,842,shown?"Tap to hide hint":"Tap a circle to mark  /  Tap a row to select",p.mist,Right);
    if(!shown){
        c.type(strong32,76,902,seen?"Reveal hint":idx?"Reveal item name":"Reveal milestone");
        arrow(c,1142,891,1,12,gold);
        c.type(body28,1094,901,seen?"May include story details":"Only this entry will open.",p.mist,Right);
        return;
    }
    auto note=wrap(chosen.hint,body31,1084);
    c.type(body31,76,note.second.empty()?899:882,note.first);
    if(!note.second.empty())c.type(body31,76,919,note.second);
}

void View::waiting(const Journal& j){
    const bool other=j.frame.game!=Game::Unknown && j.frame.count>0;
    int y=183;
    panel(c,p,43,y,1154,477,false,true);
    c.disc(620,353,235,p.hot,50,true);
    c.arc(620,350,245,91,24,157,1.5f,p.mist,127);
    c.arc(620,349,279,103,189,350,1.5f,p.mist,87);
    c.arc(620,349,281,109,197,349,1,p.mist,100);
    for(int dir:{-1,1}){
        c.gem(620+dir*282,350,7,10,gold);
        c.gem(620+dir*308,350,4,6,p.edge);
        c.hgrad(620+(dir==1?327:-510),350,183,1,p.mist,p.mist,dir==1?180:0,dir==1?0:180);
        c.sparkle(620+dir*151,350-dir*82,9,p.mist);
    }
    c.disc(620,350,124,ink,90,true);crest(c,620,350,94,p.mist);
    c.type(display55,620,526,other?"Party on the other tab":"Waiting for the party",white,Center);
    c.type(body34,620,593,other?(j.x2?"Select X to see the current party.":"Select X-2 to see the current party.") :
           "Start a game or load a save. Your journal is available now.",p.mist,Center);
    for(int i=0;i<2;i++){
        int x=43+i*586;
        panel(c,p,x,698,568,228,false,true);
        c.hgrad(x+1,699,195,226,p.bloom,p.bloom,108,0);
        orb(c,x+95,812,52,i?p.spark:p.hot);
        emblem(c,x+95,812,32,i+1,white);
        c.type(strong40,x+178,785,i?"Collections":"Journey");
        int num=i?j.count(true):j.done(0);
        int den=i?j.count(false):tracker::group(j.x2,0).size;
        c.type(body31,x+178,841,pair_text(num,den),p.mist);
        bar(c,x+178,871,304,9,num/float(den),i?p.spark:p.hot);
        arrow(c,x+518,809,1,12,p.mist);
    }
}

void View::member(const Member& m,const Recent& recent,int y,int h,int idx,bool x2,const Host* host){
    int cx=144,cy=y+h/2;
    Color s=idx==1?p.spark:idx==2?0xffce9e:p.hot;
    bool ko=m.hp==0&&m.max_hp!=0;
    if(ko)s=0xff999f;
    panel(c,p,43,y,1154,h,false,true);
    c.hgrad(44,y+2,439,h-4,p.dusk,p.bloom,147,15);
    c.fill(44,y+1,4,h-3,s,225);
    c.arc(cx,cy,78,78,21,336,1.3f,p.edge,111);
    c.arc(cx,cy,72,72,191,376,1.5f,s,149);
    c.gem(cx+69,cy+29,5,7,gold);
    orb(c,cx,cy,61,s);
    if(!portraits.draw(host,x2,m.name,c.pixels.data(),W,H,cx,cy,58,m.status))
        emblem(c,cx,cy,41,class_icon(m.name),white);
    c.sparkle(cx+39,cy-45,9,p.mist);
    const int left=245;
    c.type(strong46,left,cy-15,m.name?m.name:"Party member",ko?0xffc0c3:white);
    const char* sub=ko?"KO":m.status?m.status:m.active?"Front line":"Reserve";
    c.type(body28,left,cy+24,sub,ko?0xffbeb6:p.mist);
    if(m.gauge>=0){
        c.type(strong23,left,cy+62,x2?"ATB":"OD",gold,Left,1);
        bar(c,left+58,cy+48,153,9,m.gauge*.01f,m.gauge==100?0xffdc67:0xf5915c);
    }
    c.fill(526,y+22,1,h-44,p.edge,98);
    for(int i=0;i<2;i++){
        int base=cy-35+i*78;
        uint32_t cur=i?m.mp:m.hp, total=i?m.max_mp:m.max_hp;
        float ratio=total?float(cur)/total:0;
        Color color=i?0x80d5ff:ratio<.25f?0xff9093:0x91f1b9;
        c.type(strong29,571,base,i?"MP":"HP",color,Left,1);
        const int change=i?recent.mp.amount:recent.hp.amount;
        if(change){
            const string label=(change>0?"+":"-")+number(std::abs(change));
            c.type(strong26,647,base,label,change>0?0x8df8ce:0xffb09b);
        }
        c.type(strong40,952,base,total||cur?number(cur):"--",!i&&ratio<.25f?0xffb0a1:white,Right);
        c.type(body34,988,base,"/",p.edge,Center);
        c.type(body34,1143,base,total?number(total):"--",p.mist,Right);
        bar(c,571,base+15,572,12,ratio,color);
    }
}
void View::party(const Journal& j,const Host* host){
    const auto& f=j.frame;
    int from=j.party_page*3,n=std::min(3,f.count-from);
    int n_active=0;
    for(int idx=0;idx<f.count;++idx)n_active+=f.party[idx].active;
    const char* tag=f.mode==Mode::Battle?"BATTLE":f.mode==Mode::Field?"FIELD":f.mode==Mode::Menu?"MENU":"LIVE";
    Color status=f.mode==Mode::Battle?0xffc787:p.hot;
    badge(c,69,204,status);
    c.type(strong26,98,213,tag,status,Left,3);
    c.fill(255,185,1,37,p.edge,190);
    c.type(body31,282,215,to_string(n_active)+" active"+(f.count>n_active?"    /    "+to_string(f.count-n_active)+" in reserve":""));
    if(j.pages()==1 && j.x2 && f.chapter>0)c.type(strong29,1175,215,"Chapter "+to_string(f.chapter),gold,Right);
    page_number(j);
    const int top=256;
    int h=n==3?181:n==2?221:238;
    int start=n==3?top:n==2?top+37:top+87;
    for(int i=0;i<n;i++)member(f.party[from+i],j.recent[from+i],start+i*(h+13),h,i,j.x2,host);
    if(f.count==1){
        c.type(display39,620,683,"One member in the party",p.mist,Center);
        c.gem(620,723,5,8,gold);
    }
    c.grad(43,852,1154,82,p.abyss,ink,145,213);
    c.fill(43,852,1154,1,p.edge,166);
    c.type(strong26,78,902,"GIL",gold,Left,3);
    c.type(strong32,410,903,f.gil>=0?number(f.gil):"--",white,Right);
    c.fill(443,869,1,48,p.edge,124);
    if(j.x2&&f.progress_percent>=0){
        c.type(strong26,473,902,"STORY",gold,Left,2);
        c.type(strong32,771,903,to_string(f.progress_percent)+"%",white,Right);
    }else{
        int g=j.x2?tracker::dressphere_group:tracker::primer_group;
        c.type(strong26,473,902,j.x2?"SPHERES":"PRIMERS",gold,Left,2);
        const auto& items=tracker::group(j.x2,g);
        const auto owned=j.x2?f.dresspheres:f.primers;
        c.type(strong32,771,903,owned<0?"--":pair_text(tracker::count(items,j.automatic(g)),items.size),white,Right);
    }
    c.fill(803,869,1,48,p.edge,124);
    c.type(strong26,836,902,"TIME",gold,Left,3);
    c.type(strong32,1159,903,clock_text(f.play_seconds),white,Right);
}
} // namespace spira::ui
