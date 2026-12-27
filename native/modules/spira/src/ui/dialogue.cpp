#include "view.h"
#include "overlay.h"

namespace spira::ui {
namespace {
std::string clock_stamp(int second) {
    if (second < 0) return {};
    char t[32];
    std::snprintf(t, sizeof(t), "%02d:%02d:%02d", second/3600, second/60%60, second%60);
    return t;
}

// Assign the color by spelling alone. The palette gives the party members
// distinct accents without a roster lookup or any knowledge of future names.
Color voice(const std::string& name, const Palette& p) {
    if (name.empty() || name.find('?') != std::string::npos) return p.mist;
    constexpr Color colors[] = {0xffbfdf, 0xffbd8f, 0xfcb4ee, 0xe0c1ff, 0xc4cdff, 0xffdf8d,
                                0x9addff, 0xc3ed9b, 0xffd3be, 0xffaca7, 0x90efd5, 0xaff4ff};
    uint32_t key=2166136261u;
    for (unsigned char ch : name) key=(key^ch)*16777619u;
    return colors[(key^(key>>1)) % std::size(colors)];
}

std::string fit_name(const Face& face, std::string name, int width, bool continued=false) {
    const std::string suffix=continued ? "  (cont.)" : "";
    if (Canvas::width(face,name+suffix)>width) {
        while (!name.empty() && Canvas::width(face,name+"..."+suffix)>width) name.pop_back();
        name+="...";
    }
    return name+suffix;
}

// A card is the unit of history. Reflow inside it only and keep its original
// breaks when an unsupported character needs the measured fallback face.
using Lines = std::array<std::string,3>;
int typeset(icons::Typeface& font,const EdenDsmodHostApi* host,bool x2,
            Lines& lines,int cap,int width) {
    if (!host) return 0;
    int widest=0;
    bool reflow=true;
    for (size_t i=0;i<lines.size()&&!lines[i].empty();++i) {
        const int advance=font.measure(host,x2,lines[i],cap);
        widest=std::max(widest,advance);
        // A single long word may already have been split across this break.
        if (!advance || (i+1<lines.size()&&!lines[i+1].empty()&&
                         lines[i].find(' ')==std::string::npos)) reflow=false;
    }
    if (widest<=width) return cap;
    // Preserve one cap height across all lines. Do not squeeze a long
    // string into a tiny last row or join two pieces of a split word.
    for (int size=cap;size>=cap-4;--size) {
        auto trial=lines;
        bool fits=true;
        for (size_t i=0;i<trial.size()&&!trial[i].empty();++i) {
            auto& line=trial[i];
            int advance=font.measure(host,x2,line,size);
            if (advance>0 && advance<=width) continue;
            if (!reflow || i+1==trial.size()) { fits=false; break; }
            size_t cut=line.rfind(' ');
            while (cut!=std::string::npos && cut) {
                advance=font.measure(host,x2,line.substr(0,cut),size);
                if (advance>0 && advance<=width) break;
                cut=line.rfind(' ',cut-1);
            }
            if (cut==std::string::npos || !cut) { fits=false; break; }
            auto& next=trial[i+1];
            next=line.substr(cut+1)+(next.empty()?"":" "+next);
            line.resize(cut);
        }
        if (fits) {
            lines=std::move(trial);
            return size;
        }
    }
    return 0;
}

// Match X's thin inset rules when the player's window sheet is unavailable.
void plate(Canvas& c,int x,int y,int w,int h,bool active=false) {
    c.grad(x,y,w,h,active?0x525882:0x3c4268,0x272744,216,226);
    c.fill(x,y,w,1,active?0xf5f4ff:0xc1c8dd,226);
    c.fill(x,y+h-2,w,1,0x13152e,233);
    c.fill(x,y+h-1,w,1,0xc1c8dd,164);
    for(int u:{x,x+w-1})c.fill(u,y+1,1,h-3,0xc1c8dd,158);
}

// A folded ribbon is hollow until marked. Its cut-out stays visible even
// when the game uses a bright plate behind the active line.
void ribbon(Canvas& c,int x,int y,bool marked,Color shade) {
    const auto tint=marked?gold:shade;
    if(marked) {
        c.disc(x,y,39,gold,66,true);
        c.grad(x-11,y-16,22,22,white,gold);
        for(int i=0;i<10;i++){
            c.fill(x-11,y+6+i,11-i,1,gold);
            c.fill(x+i,y+6+i,11-i,1,gold);
        }
    }
    for(int side:{-1,1}){
        c.line(x+side*12,y-16,x+side*12,y+16,3,tint);
        c.line(x+side*12,y+16,x,y+6,3,tint);
    }
    c.line(x-12,y-16,x+12,y-16,3,tint);
    if(marked)c.sparkle(x+11,y-13,9,white);
}

void portrait_frame(Canvas& c,const Palette& p,bool x2,int cx,int cy,int radius,Color tint,bool focus) {
    if (!x2) {
        c.disc(cx,cy,radius+3,0x16182e,213);
        c.ring(cx,cy,radius+2,1.5f,tint,216);
        if (focus)c.ring(cx,cy,radius+6,1.f,p.edge,137);
        return;
    }
    if (focus) {
        const int r=radius+12;
        c.disc(cx,cy,167,tint,68,true);
        c.arc(cx,cy,r,r,192,327,1.5f,tint,181);
        c.arc(cx,cy,r,r,12,147,1.5f,tint,181);
        c.gem(cx+r-9,cy-45,4,7,tint);
        c.gem(cx-r+9,cy+45,4,7,tint);
    }
    orb(c,cx,cy,radius+3,blend(tint,p.dusk,92));
}
} // namespace

void View::dialogue(const Journal& j,const Host* host) {
    const auto& book=j.book();
    const auto begin=book.first(), end=book.last(), total=book.visible().size();
    const bool live=book.following();
    const auto status=book.saved_only ? "SAVED" : !total ? "LOG" : !live ? "EARLIER" : j.conversation ? "LIVE" : "LATEST";
    const auto accent=j.x2&&live ? blend(p.hot,white,54) : gold;
    badge(c,69,204,accent);
    label(host,strong26,98,213,status,160,accent);
    c.fill(268,185,1,37,p.edge,177);
    std::string range="This session";
    if (total) {
        range=std::to_string(begin+1);
        if (total>1) range+=" - "+std::to_string(end);
        range+=" of "+std::to_string(total);
    }
    label(host,body31,301,214,range,258);
    if (j.x2) panel(c,p,585,170,267,65,book.saved_only,true);
    else if (!overlay(menu,host,c.pixels.data(),W,H,{585,170,267,65},Overlay::Strip))
        plate(c,585,170,267,65,book.saved_only);
    ribbon(c,623,202,book.saved_only,p.mist);
    const auto toggle=book.saved_only?"ALL LINES":"SAVED  "+std::to_string(book.saved_count());
    label(host,strong26,746,212,toggle,184,book.saved_only?gold:white,Center);
    if (j.x2)panel(c,p,892,170,299,65,false,true);
    else if (!overlay(menu,host,c.pixels.data(),W,H,{892,170,299,65},Overlay::Strip))
        plate(c,892,170,299,65);
    label(host,strong26,915,212,"AUTO OPEN",171,p.mist);
    label(host,strong26,1166,212,j.follow?"ON":"OFF",70,j.follow?gold:p.mist,Right);
    for (int i=0;i<3;i++) {
        const int x=i==0?43:i==1?444:846;
        const bool enabled=i==0?book.previous():i==1?book.older!=0:!live;
        if (j.x2)panel(c,p,x,850,348,82,enabled&&i==2,true);
        else if (!overlay(menu,host,c.pixels.data(),W,H,{x,850,348,82},Overlay::Strip))
            plate(c,x,850,348,82,enabled&&i==2);
        label(host,strong32,x+174,902,i==0?"Earlier":i==1?"Later":"Latest",170,
              enabled?(j.x2?white:gold):p.mist,Center,enabled?255:178);
        if (enabled) {
            if (i<2) pointer(j.x2,host,x+(i?293:55),891,i?1:-1);
            else c.gem(x+287,891,6,10,gold);
        }
    }

    if (j.x2) {
        c.grad(43,253,1154,578,ink,p.abyss,177,231);
        c.hgrad(43,253,1154,1,p.edge,p.spark,187,39);
    } else {
        c.grad(43,253,1154,578,0x272744,0x383b65,216,192);
        c.fill(43,253,1154,1,p.edge,178);
    }
    if (!end && book.saved_only) {
        c.disc(620,431,116,gold,55,true);
        c.ring(620,431,45,1.5f,gold,167);
        ribbon(c,620,431,true,gold);
        label(host,display55,620,563,"No saved lines",1000,white,Center);
        label(host,body34,620,634,"Tap a ribbon in All Lines to keep a line for this session.",1090,p.mist,Center);
        return;
    }
    if (!end) {
        portrait_frame(c,p,j.x2,620,424,86,p.hot,true);
        emblem(c,620,424,49,12,white);
        label(host,display55,620,606,"Waiting for dialogue",1000,white,Center);
        label(host,body34,620,673,"Turn on English subtitles to follow conversations here.",1080,p.mist,Center);
        label(host,body28,620,727,"History clears when the game closes.",1080,p.mist,Center);
        return;
    }
    const bool first=end-begin==1;
    const int step=end-begin==2?206:152;
    for (size_t i=begin;i<end;i++) {
        const auto& item=book.visible()[i];
        const int y=253+step*int(i-begin);
        const bool focus=i+1==end;
        const int height=focus?831-y:step;
        const int cy=first?414:y+height/2;
        const auto tint=voice(item.speaker,p);
        const auto name_color=focus&&!j.x2?gold:j.x2?tint:blend(tint,white,54);
        if (focus&&j.x2) {
            const auto trim=live?gold:p.edge;
            c.grad(43,y,1154,height,blend(p.dusk,p.abyss,30),p.abyss,230,240);
            if (first) c.disc(620,492,239,p.bloom,167,true);
            else c.hgrad(43,y,621,height,p.bloom,p.dusk,179,0);
            c.hgrad(43,y,1154,2,trim,p.mist,246,81);
            c.hgrad(43,y+height-2,1154,2,p.edge,trim,93,217);
            c.fill(43,y,4,height,trim,222);
            c.gem(1173,y+height-22,6,9,trim,217);
        } else if (focus) {
            // The broad row has fading ends and a repeatable center. Keep
            // the clock and dialogue inside its darker reading area.
            if (!overlay(menu,host,c.pixels.data(),W,H,{43,y,1154,height},Overlay::Stat))
                plate(c,43,y,1154,height,true);
        } else if (i>begin) {
            c.hgrad(77,y,1078,1,p.edge,p.mist,168,44);
        }

        const int cx=first?620:focus?174:123, radius=first?122:focus?106:43;
        portrait_frame(c,p,j.x2,cx,cy,radius,tint,focus);
        const auto* actor=j.active()?item.portrait(j.frame):nullptr;
        if (!actor || !portraits.draw(host,j.x2,actor->name,c.pixels.data(),W,H,cx,cy,radius,actor->status)) {
            if (j.x2)c.disc(cx,cy,radius-5,ink,76);
            if (item.speaker.empty()) {
                emblem(c,cx,cy,focus?54:23,12,white);
            } else {
                const auto letter=item.speaker.find('?')==std::string::npos?item.speaker.substr(0,1):"?";
                label(host,focus?display80:display47,cx,cy+(focus?27:15),letter,radius*2-10,white,Center);
            }
        }

        ribbon(c,1146,y+42,book.marked(item),pale);
        const int right=j.x2?1159:1100;
        const int clock_right=1084;
        const int left=first?620:focus?316:196;
        const int text_width=first?2*(right-left):right-left;
        auto lines=item.lines;
        const int pitch=focus?(j.x2?40:42):34;
        const int cap=typeset(font,host,j.x2,lines,focus?(j.x2?27:28):22,text_width);
        const int count=!lines[2].empty()?3:!lines[1].empty()?2:1;
        const auto time=clock_stamp(item.second);
        const int clock_width=time.size()>8?176:130;
        int baseline;
        if (first) {
            const auto name=fit_name(strong46,item.speaker,text_width);
            label(host,body24,clock_right,302,time,clock_width,p.mist,Right);
            label(host,strong46,left,610,name,text_width,name_color,Center);
            const int rule=name.empty()?589:633;
            baseline=rule+54+pitch/2*(3-count);
            c.hgrad(154,rule,466,1,p.mist,tint,0,245);
            c.hgrad(620,rule,466,1,tint,p.mist,245,0);
            if (j.x2)c.sparkle(620,rule,10,tint,221);
        } else {
            const auto& face=focus?strong46:strong32;
            const int width=clock_right-left-(time.empty()?0:clock_width+18);
            const auto name=fit_name(face,item.speaker.empty()?"Subtitle":item.speaker,width,item.continuation);
            const int title=cy-(focus?14:9)-pitch/2*(count-1);
            label(host,face,left,title,name,width,name_color,Left,item.speaker.empty()?211:255);
            label(host,body24,clock_right,title-(focus?4:1),time,clock_width,p.mist,Right);
            if (focus) {
                c.hgrad(left,title+17,text_width,j.x2?2:1,tint,p.mist,222,28);
                if (j.x2)c.sparkle(left+6,title+17,6,tint,198);
            }
            baseline=title+(focus?68:39);
        }
        for (int k=0;k<count;++k) {
            label(cap?host:nullptr,focus?body38:body31,left,baseline+k*pitch,lines[k],
                  text_width,i+2>=end?white:p.mist,first?Center:Left,focus?255:225,true,cap);
        }
    }
}
} // namespace spira::ui
