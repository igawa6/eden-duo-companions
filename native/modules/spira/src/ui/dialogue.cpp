#include "view.h"

namespace spira::ui {
namespace {
std::string clock_stamp(int second) {
    char t[32];
    if(second<0)return {};
    std::snprintf(t,sizeof(t),"%02d:%02d:%02d",second/3600,second/60%60,second%60);
    return t;
}
std::string short_label(std::string s){
    if(Canvas::width(strong32,s)<739)return s;
    while(!s.empty()&&Canvas::width(strong32,s)>698)s.pop_back();
    return s+"...";
}
}
void View::dialogue(const Journal& j,const Host* host) {
    const auto& book=j.book();
    const bool reading=book.following();
    const size_t finish=book.last(),begin=book.first(),n=book.entries.size();
    badge(c,69,204,reading?p.hot:gold);
    c.type(strong26,98,213,j.conversation?"LIVE":reading?"LATEST":"EARLIER",reading?p.hot:gold,Left,3);
    c.fill(268,185,1,37,p.edge,177);
    c.type(body31,301,214,n?std::to_string(begin+1)+" - "+std::to_string(finish)+" of "+std::to_string(n):"This session");
    panel(c,p,892,170,299,65,false,true);
    c.type(strong26,915,212,"AUTO OPEN",p.mist,Left,2);
    bool on=j.follow;
    c.type(strong26,1166,212,on?"ON":"OFF",on?gold:p.mist,Right,2);
    if(!n){
        panel(c,p,43,255,1154,573,false,true);
        c.disc(620,428,189,p.hot,50,true);
        orb(c,620,429,87,p.hot);
        emblem(c,620,429,54,12,white);
        c.type(display55,620,614,"Waiting for dialogue",white,Center);
        c.type(body34,620,684,"Visible English lines will appear here as you play.",p.mist,Center);
        c.type(body28,620,731,"History clears when the game closes.",p.mist,Center);
    }
    for(size_t i=begin;i<finish;i++){
        const auto& item=book.entries[i];
        int y=254+int(i-begin)*196,cy=y+93;
        bool latest=i+1==n;
        panel(c,p,43,y,1154,186,latest,true);
        Color accent=latest?gold:p.mist;
        c.fill(43,y+1,4,184,accent,220);
        c.hgrad(47,y+1,165,184,p.bloom,p.dusk,108,0);
        c.arc(126,cy,58,58,16,337,1.5f,p.edge,127);
        orb(c,126,cy,48,latest?p.spark:p.hot);
        bool face=false;
        if(j.active())for(int m=0;m<j.frame.count;++m){
            auto& actor=j.frame.party[m];
            if(actor.name && item.speaker==actor.name){
                face=portraits.draw(host,j.x2,actor.name,c.pixels.data(),W,H,126,cy,45,actor.status);
                break;
            }
        }
        if(!face)emblem(c,126,cy,26,12,white);
        const int left=207;
        std::string who=item.speaker.empty()?"Dialogue":item.speaker;
        c.type(strong32,left,y+44,short_label(who+(item.continuation?"  (cont.)":"")),accent);
        c.type(body24,1157,y+43,clock_stamp(item.second),p.mist,Right,1);
        for(int k=0;k<3;++k)if(!item.lines[k].empty())
            c.type(body31,left,y+85+k*39,item.lines[k]);
    }
    for(int i=0;i<3;i++){
        int x=i==0?43:i==1?444:846;
        bool enabled=i==0?book.previous():!reading;
        panel(c,p,x,850,348,82,enabled&&i==2,true);
        c.type(strong32,x+174,902,i==0?"Earlier":i==1?"Later":"Latest",enabled?white:p.mist,Center,0,enabled?255:149);
        if(enabled){
            if(i<2)arrow(c,x+(i?293:55),891,i?1:-1,11,gold);
            else c.gem(x+287,891,6,10,gold);
        }
    }
}
} // namespace spira::ui
