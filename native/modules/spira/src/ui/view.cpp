#include "view.h"
#include "launch.h"
#include "icons/backdrop.h"
#include "overlay.h"
#include "menu_labels.h"
#include "journal_icons.h"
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
// Keep the hint inside its original footer. Use the actual typeface at
// this cap height to choose the break, and balance both lines when needed.
std::pair<string,string> wrap(const string& text,icons::Typeface& font,
                              const EdenDsmodHostApi* host,bool x2,int maxw) {
    const auto width=[&](const string& s){
        const int measured=font.measure(host,x2,s,22);
        return measured>0?measured:Canvas::width(body31,s);
    };
    const int full=width(text);
    if(full<=maxw)return {text,{}};
    size_t best=string::npos;
    int longest=full;
    for(size_t at=text.find(' ');at!=string::npos;at=text.find(' ',at+1)){
        auto left=width(text.substr(0,at));
        if(left>=longest)break;
        auto right=width(text.substr(at+1));
        if(right>=longest)continue;
        longest=std::max(left,right);
        best=at;
    }
    if(best==string::npos)return {text,{}};
    return {text.substr(0,best),text.substr(best+1)};
}

}

// The caller supplies the available width so a fallback word and a word in
// the mounted face stay in the same touch region.
void View::label(const Host* host,const Face& fallback,int x,int baseline,
                 const string& text,int width,Color color,Align align,int opacity,bool shadow,int cap) {
    const int height=cap?cap:(fallback.size*71+50)/100;
    if(font.draw(host,painted==1,c.pixels.data(),W,H,x,baseline,text,height,width,
                 color,align,opacity,shadow))return;
    const Face* face=&fallback;
    // Large readings and long translations must also stay inside their
    // column when using only the bundled faces.
    if(Canvas::width(fallback,text)>width){
        for(auto* smaller:{&strong54,&strong46,&strong40,&strong36,&strong32,&strong29,&strong26,&strong23}){
            if(smaller->size>=face->size)continue;
            face=smaller;
            if(Canvas::width(*face,text)<=width)break;
        }
    }
    c.type(*face,x,baseline,text,color,align,0,opacity,shadow);
}

const Canvas& View::paint(const Journal& j,const Host* host) {
    pins={};
    if(!j.launch.opening&&!departing.empty())std::vector<Color>().swap(departing);
    if(j.launcher()||(j.launch.opening&&j.launch.opening<=Launch::expand_ms)){
        painted=-2;
        collection.draw(c,scene,host,j.launch,j.reduced_motion);
        return c;
    }
    if(painted==-2){
        if(j.launch.opening)departing=c.pixels;
        collection={}; // release both reels as soon as Home starts to appear
    }
    // A presentation can be created before the host mounts RomFS. Refresh
    // once it appears, without decoding the backdrop again on every HP change.
    const bool ready=host && host->read_romfs && (!host->get_i64 ||
        host->get_i64(host->userdata,j.x2?"__source:aoc":"__source:romfs",-1)!=0);
    if(painted!=int(j.x2)||mounted!=ready){
        gear_names.clear();
        growth_table={};
        p=Palette::for_game(j.x2);
        const bool textured=ready&&icons::backdrop(host,j.x2,scene.pixels.data(),W,H);
        backdrop(scene,j.x2,textured,ready?host:nullptr);
        painted=int(j.x2);
        mounted=ready;
    }
    // An early portrait lookup would cache an empty face for that actor.
    // Draw the entire fallback theme until the selected source is mounted.
    if(!ready)host=nullptr;
    c.pixels=scene.pixels;
    const bool party_mode=j.tab==Tab::Party;
    const char* name=j.tab==Tab::Home?"Home":party_mode?(j.profile.open()?"Status":j.active()&&j.frame.mode==Mode::Battle?"Battle":"Party"):
                              j.tab==Tab::Map?"Map":j.tab==Tab::Loadout?"Loadout":
                              j.tab==Tab::Dialogue?"Dialogue":j.collecting()?"Creature Creator":j.group()<0?"Journal":
                              j.group()==0?"Journey":"Collections";
    if(j.x2){
        c.grad(0,149,W,73,p.abyss,p.abyss,125,159);
        c.grad(0,222,W,91,p.abyss,p.abyss,159,0);
    }else if(!party_mode||j.active()){
        c.hgrad(43,157,1154,89,0x0a0c20,0x1b1e35,222,98);
        c.hgrad(44,157,1153,2,p.edge,p.mist,166,5);
        c.fill(44,244,1152,1,0x16162e,178);
    }
    heading(j,name,host);
    if(j.tab==Tab::Home)home(j,host);
    else if(party_mode){
        if(j.active())party(j,host);else waiting(j,host);
    }else if(j.tab==Tab::Dialogue)dialogue(j,host);
    else if(j.tab==Tab::Map)map(j,host);
    else if(j.tab==Tab::Loadout)loadout(j,host);
    else if(j.collecting())fiends(j,host);
    else if(j.group()==-1)groups(j,host);else list(j,host);
    tabs(j,host);
    if(j.launch.opening&&!departing.empty()){
        int mix=Launch::ease(j.launch.opening-Launch::expand_ms,Launch::dissolve_ms);
        for(size_t i=0;i<c.pixels.size();++i)
            c.pixels[i]=0xff000000u|blend(departing[i],c.pixels[i],mix);
    }
    return c;
}
namespace {
// X's help strip describes the current action. In particular a mark is never
// an instruction to uncover the story or anything that hasn't been collected.
const char* help(const Journal& j) {
    if(j.tab==Tab::Home)return j.active()?"Select an ally or open a field record.":"Select a record to browse your journey.";
    if(j.tab==Tab::Party){
        if(!j.active())return "Open the journal or load a saved game.";
        if(j.profile.detail(j.frame)){
            if(j.profile.panel==PartyFocus::Panel::Growth)
                return "Spend Sphere Levels to move on the grid.";
            if(j.profile.panel==PartyFocus::Panel::Modes)
                return "Numbers show how many more times to qualify.";
            return "Check equipment, growth or Overdrive modes.";
        }
        if(j.profile.open())return j.pages()>1?"Use the arrows to switch allies.":"Return to the party to see the formation.";
        if(j.pages()>1&&j.party_page)return "Use the arrows to return to the front line.";
        return "Select an ally to check status and equipment.";
    }
    if(j.tab==Tab::Dialogue){
        if(j.book().saved_only)return j.book().saved_count()?
            "Tap a ribbon to remove a saved line.":"Select All Lines to browse this session.";
        if(!j.book().following())return "Select Latest to return to the conversation.";
        if(!j.book().entries.empty())return "Tap a ribbon to save a line for this session.";
        return j.follow?"New conversations open automatically.":"Select Auto Open to follow new conversations.";
    }
    if(j.tab==Tab::Map){
        if(j.chart().confirm)return "Earlier journeys may include other saves.";
        if(j.chart().empty())return "Enter a place to uncover it on your map.";
        if(j.chart().inside())return "Tap a marker for details. Pinch to zoom.";
        return j.chart().area()<0?"Select a place to view its routes.":"Select a stop to trace links. Access may vary.";
    }
    if(j.tab==Tab::Loadout){
        if(j.loadout.section==1&&j.loadout.comparing){
            const auto kit=j.loadout.outfit(j);
            return kit.count-kit.first_alternative(j.loadout.slot)>1?
                "Use the arrows to compare alternatives.":"Compare gear, then return to the list.";
        }
        if(j.loadout.section==2)return "Review HP and MP changes seen in battle.";
        if(!j.active())return "Load a game to see the party's belongings.";
        return j.loadout.section?"Select an ally, then a slot to inspect gear.":"Select an item to see its details.";
    }
    if(j.collecting()){
        if(!j.active())return "Load a game to see your capture counts.";
        if(!j.frame.arena.known)return "Waiting for a stable capture record.";
        return j.fiends.page==Fiends::Areas?"Select an area or change your capture goal.":
            "Each mark represents one capture. The limit is ten.";
    }
    if(j.group()<0)return "Choose your journey or a collection.";
    if(j.pinned(j.selected())&&!j.show_hint())return "Select Unpin to restore Journey on Home.";
    if(j.show_hint())return "Touch the hint to hide it.";
    if(j.known(j.group(),j.selected()))return j.list_open?"Select Hide list to cover the names.":"Select Reveal hint for more information.";

    return j.group()==0?"Select a milestone. Its name stays hidden.":"Select an entry, then tap the panel below.";
}
} // namespace

// A continuous strip ties the commands together. Its brightest point
// follows the selection, including when the menu sheet is unavailable.
static void command(Canvas& c,int x,int y,int w,bool selected){
    c.grad(x,y,w,76,0x232644,0x0f1029,197,226);
    c.hgrad(x,y,w,76,0x24244a,0x6b7198,148,57);
    c.fill(x,y,w,1,0xcbd4ee,114);
    c.fill(x,y+75,w,1,0x090920,222);
    if(!selected)return;
    for(int row=0;row<76;row++){
        const int a=211-std::abs(38-row)*3;
        c.hgrad(x,y+row,w/2,1,0x264984,0x5699c7,40,a);
        c.hgrad(x+w/2,y+row,w-w/2,1,0x5699c7,0x454586,a,56);
    }
    for(int edge:{y,y+74}){
        c.hgrad(x,edge,w/2,2,pale,white,40,223);
        c.hgrad(x+w/2,edge,w-w/2,2,white,pale,223,40);
    }
}

void View::profile_header(const Journal& j,const Host* host){
    pointer(j.x2,host,86,204,-1);
    label(host,strong36,132,216,"Party",149,gold);
    if(j.profile.detail(j.frame)){
        constexpr const char* titles[]={"Status","Growth","Modes"};
        for(int i=0;i<3;i++){
            const int x=300+188*i;
            const bool on=int(j.profile.panel)==i;
            command(c,x,164,184,on);
            if(on)pointer(false,host,x+22,202,1,true);
            label(host,strong32,x+(on?106:92),214,titles[i],on?142:164,on?gold:white,Center);
        }
    }else{
        const auto& m=j.frame.party[j.profile.index];
        c.fill(300,186,1,36,p.edge,145);
        label(host,body34,337,216,m.active?"Front line":"Reserve",245);
        if(m.max_hp&&!m.hp)label(host,strong36,645,216,"KO",94,0xff9894);
    }
    page_number(j,host);
}

void View::heading(const Journal& j,const char* title,const Host* host){
    const bool guides=j.can_switch_game();
    if(!j.x2){
        const int strip=guides?827:1154;
        if(!overlay(menu,host,c.pixels.data(),W,H,{43,48,strip,76},Overlay::Strip)){
            c.hgrad(43,48,strip,76,0x151428,0x333653,221,98);
            c.hgrad(43,48,strip,1,p.edge,p.mist,160,61);
            c.hgrad(43,123,strip,1,ink,pale,207,62);
        }
        if(!overlay(menu,host,c.pixels.data(),W,H,{57,24,77,25},Overlay::Help))
            label(host,strong29,57,46,"HELP",115,white);
        label(host,body34,78,98,help(j),strip-65,white,Left,255,true,24);
        if(!guides)return;
        for(int i=0;i<2;i++){
            int x=888+i*156;
            command(c,x,48,151,!i);
            if(!i)pointer(false,host,x+36,86,1);
            label(host,strong40,x+(i?75:95),100,i?"X-2":"X",122,i?white:gold,Center);
        }
        return;
    }
    label(host,strong23,55,42,"FINAL FANTASY X-2",431,p.mist);
    int end=52+Canvas::width(display80,title);
    label(host,display80,50,121,title,end-35);
    c.hgrad(42,145,702,3,p.mist,p.edge,220,95);
    c.hgrad(744,145,470,3,p.edge,p.mist,95,191);
    c.fill(44,148,1160,1,p.abyss,142);
    c.hgrad(44,143,end-30,2,gold,p.mist,86,210);
    if(!guides){
        if(j.tab==Tab::Home&&j.active()){
            if(j.frame.chapter>0){
                if(!menu_labels::chapter.draw(c,menu,host,975,37,40))
                    label(host,strong36,975,73,"Chapter",159,gold);
                label(host,strong46,1190,75,to_string(j.frame.chapter),50,white,Right);
            }
            if(j.frame.progress_percent>=0)
                label(host,body28,1190,118,"Story  "+to_string(j.frame.progress_percent)+"%",310,p.mist,Right);
        }
        return;
    }
    for(int i=0;i<2;i++){
        int x=886+i*156;
        block(host,x,34,152,85,i==1);
        label(host,display47,x+76,93,i?"X-2":"X",128,i?gold:p.mist,Center);
    }
}

void View::block(const Host* host,int x,int y,int w,int h,bool active){
    stone(c,x,y,w,h,active);
    // A cropped span of the game's stone plate keeps the grain at the
    // same scale across a stack. Its lit bevel has a translucent far edge.
    const int grain=std::clamp(512*h/w,48,512);
    const icons::MenuRect face{x+3,y+3,w-6,h-7};
    menu.draw(host,icons::MenuSheet::X2Stone,{0,(512-grain)/2,512,grain},
              c.pixels.data(),W,H,face,active?99:125);
    menu.draw(host,icons::MenuSheet::X2MenuA,{140,449,371,56},
              c.pixels.data(),W,H,face,active?120:78);
}

void View::tabs(const Journal& j,const Host* host) {
    constexpr int top=959;
    const char* names[]={"Home","Party","Map","Journal","Loadout","Dialogue"};
    constexpr int count=6;
    constexpr int icons[]={15,0,13,1,3,12};
    if(!j.x2){
        for(int i=0;i<count;i++){
            const bool on=tab_index(j.tab)==i;
            const int x=4+W*i/count,w=W*(i+1)/count-x-4;
            command(c,x,976,w,on);
            // Keep every caption in the same position when the pointer
            // moves. The slate is the small command strip from X.
            menu.draw(host,icons::MenuSheet::XFrame,{2,642,581,55},
                      c.pixels.data(),W,H,{x,976,w,76},on?62:146);
            if(on){
                pointer(false,host,x+21,1014,1,true);
                c.hgrad(x+36,1049,w-45,2,gold,p.mist,200,9);
            }
            label(host,strong32,x+w/2+14,1026,names[i],151,on?gold:white,Center);
        }
        return;
    }
    c.grad(0,top,W,H-top,p.field,ink,244,254);
    c.fill(0,top,W,2,p.edge,174);
    for(int i=0;i<count;i++){
        int left=W*i/count,w=W/count,mid=left+w/2;
        bool on=tab_index(j.tab)==i;
        block(host,left+3,top+10,w-6,98,on);
        const int text_width=std::max(Canvas::width(strong29,names[i]),font.measure(host,true,names[i],21));
        int group_width=std::min(w-14,text_width+46);
        int start=mid-group_width/2;
        if(i==3)journal_icon(c,start+19,1021,19,true,-1,on?gold:p.mist);
        else emblem(c,start+19,1021,19,icons[i],on?gold:p.mist,on?255:222);
        label(host,strong29,start+46,1031,names[i],left+w-start-51,on?gold:p.mist,Left,on?255:227);
    }
}
void View::page_number(const Journal& j,const Host* host){
    if(j.pages()<=1)return;
    for(int i:{-1,1}){
        int x=1041+i*113;
        c.disc(x,205,37,p.abyss,136,true);
        c.arc(x,205,27,27,i<0?98:-82,i<0?262:82,1.6f,p.edge,144);
        pointer(j.x2,host,x,205,i);
    }
    label(host,strong32,1041,215,pair_text(j.offset()+1,j.pages()),135,white,Center);
    rail(c,p,886,242,303);
}
static void slate(Canvas& c,int y,int height){
    c.grad(43,y,1154,height-2,0x383c63,0x242642,199,216);
    c.hgrad(43,y,411,height-2,0x191b3c,0x252747,169,0);
    c.hgrad(43,y,1154,1,0xdfe5fa,0xafb8e1,176,83);
    c.fill(43,y+height-3,1154,1,0x0c102a,166);
}

void View::groups(const Journal& j,const Host* host){
    int done=j.count(true)+j.done(0),n=j.count(false)+tracker::group(j.x2,0).size;
    label(host,j.x2?display47:strong40,65,218,j.x2?"Field guide":"Journal",272,j.x2?white:gold);
    label(host,strong32,700,218,pair_text(done,n),171,gold,Right);
    bar(c,359,200,166,11,float(done)/n,p.hot);
    if(j.x2)block(host,732,159,465,84);
    else c.hgrad(732,158,464,86,0x34346b,0x151734,238,222);
    pointer(j.x2,host,783,201,1,true);
    label(host,strong36,830,215,j.x2?"Creature Creator":"Monster Arena",343,gold);

    for(int i=0;i<tracker::groups(j.x2);i++){
        auto& g=tracker::group(j.x2,i);
        int y=257+i*86,cy=y+43;
        if(!j.x2)slate(c,y,86);
        else block(host,43,y,1154,82);
        const int d=j.done(i);
        const auto accent=!i||d==g.size?gold:blend(p.hot,p.spark,(i-1)*39);
        if(!i&&!j.x2){
            if(!overlay(menu,host,c.pixels.data(),W,H,{44,y+1,1152,83},Overlay::Stat))
                c.hgrad(46,y+2,1150,82,p.bloom,p.dusk,210,38);
            c.hgrad(46,y+83,1150,2,gold,p.edge,187,45);
        }else if(!j.x2&&i%2==0)c.hgrad(46,y+2,1011,81,p.dusk,p.dusk,48,0);
        c.disc(113,cy,44,accent,68,true);
        c.arc(113,cy,36,36,-90,270,1.5f,p.edge,113);
        if(d)c.arc(113,cy,36,36,-90,-90+360.f*d/g.size,3,accent);
        journal_icon(c,113,cy,26,j.x2,i,i?p.mist:gold);
        label(host,strong40,185,cy+14,i?j.section(i):"Journey",341,i?white:gold);
        // One notch per entry, including gaps in an otherwise complete set.
        // A manual check and an observed event keep different colors.
        auto observed=j.automatic(i),marked=j.marks(i);
        for(int k=0;k<g.size;k++){
            int l=548+366*k/g.size,w=548+366*(k+1)/g.size-l-3;
            bool complete=(marked>>k)&1;
            auto hue=((observed>>k)&1)?p.hot:gold;
            c.fill(l-1,cy-9,w+2,18,ink,235);
            c.grad(l,cy-8,w,15,complete?hue:blend(p.dusk,p.mist,39),
                   complete?blend(hue,p.dusk,127):blend(p.dusk,ink,159));
            c.fill(l,cy-8,w,1,p.mist,complete?225:78);
        }
        label(host,strong32,1079,cy+11,pair_text(d,g.size),138,d==g.size?gold:p.mist,Right);
        arrow(c,1148,cy,1,12,p.mist);
    }
}
void View::pointer(bool x2,const Host* host,int x,int y,int dir,bool compact){
    // The right and left cursors share the same origin in each 70 x 48 tile.
    if(!x2){
        const auto dst=compact?icons::MenuRect{x-22,y-15,44,30}:icons::MenuRect{x-35,y-24,70,48};
        if(menu.draw(host,icons::MenuSheet::XWindow,{dir>0?0:88,778,70,48},
                     c.pixels.data(),W,H,dst))return;
        // Gold teardrop with a dark core, mirrored for previous-page controls.
        if(compact){
            const int cx=x-dir*7;
            c.disc(cx,y+1,12,ink,198);
            c.disc(cx,y,11,0xffb52b);
            c.disc(cx,y,7,0x57455e);
            for(int k=0;k<25;k++){
                int half=8-k*8/25;
                c.grad(cx+dir*k,y-half,1,half*2+1,0xfffbd9,0xdf8420);
            }
            return;
        }
        const int cx=x-dir*11;
        c.disc(cx,y+2,18,ink,199);
        c.disc(cx,y,16,0xffb52b);
        for(int k=0;k<40;k++){
            const int half=14-13*k/39;
            c.grad(cx+dir*k,y-half,1,2*half+1,0xfffcca,0xdc7411);
        }
        c.disc(cx,y,10,0x573716);
        c.disc(cx,y,8,0x4d4761);
        c.line(cx-dir*9,y-10,x+dir*24,y,2.4f,0xfff7be);
        c.disc(cx-dir*9,y-10,3,white);
        return;
    }
    // The same folded arrow points back on the preceding command.
    const auto dst=compact?icons::MenuRect{x-19,y-12,38,24}:icons::MenuRect{x-33,y-19,66,38};
    if(!menu.draw(host,icons::MenuSheet::X2Shapes,{8,193,173,97},
                  c.pixels.data(),W,H,dst,255,dir<0))
        quill(c,x,y,dir,compact);
}
void View::list(const Journal& j,const Host* host){
    const int idx=j.group();
    const auto& group=tracker::group(j.x2,idx);
    int done=j.done(idx);
    int x=137;
    pointer(j.x2,host,81,205,-1);
    std::string title=j.section(idx);
    const auto& heading=j.x2&&Canvas::width(display39,title)<272?display39:
                        Canvas::width(strong32,title)<272?strong32:strong26;
    label(host,heading,x,211,title,272,j.x2?white:gold);
    auto command=[&](int left,int width,const char* caption,bool active,bool enabled=true){
        if(j.x2)block(host,left,164,width,63,active);
        else panel(c,p,left,164,width,63,active,true);
        label(host,strong26,left+width/2,205,caption,width-12,enabled?gold:p.mist,Center,enabled?255:130);
    };
    command(421,171,j.list_open?"Hide list":"Reveal list",j.list_open);
    const bool pinned=j.pinned(j.selected());
    command(602,111,pinned?"Unpin":"Pin",pinned);
    const int next=j.next_missing();
    command(723,122,next<0?"Done":next==j.selected()?"1 left":"Next",false,next>=0&&next!=j.selected());
    bar(c,x,234,845-x,7,done/float(group.size),p.hot);
    page_number(j,host);
    const int selection=std::clamp(j.focus[j.x2][idx],0,group.size-1);
    const int count=std::min(rows,group.size-j.offset()*rows);
    if(j.x2)for(int r=0;r<count;++r)block(host,43,261+r*89,1154,85,selection==j.offset()*rows+r);
    else for(int r=0;r<count;++r)slate(c,261+r*89,89);
    if(!idx&&count>1){
        c.fill(103,306,2,89*(count-1),p.edge,157);
        for(int k=0;k<count-1;k++)c.gem(104,350+89*k,4,7,p.edge);
    }
    for(int r=0;r<count;r++){
        int i=j.offset()*rows+r, y=261+r*89,cy=y+44;
        bool known=j.known(idx,i);
        bool automatic=(j.automatic(idx)>>i)&1u;
        bool marked=(j.marks(idx)>>i)&1u;
        bool selected=selection==i;
        if(selected){
            if(!j.x2&&!overlay(menu,host,c.pixels.data(),W,H,{44,y+2,1152,83},Overlay::Stat)){
                c.hgrad(44,y+2,1152,83,0x453985,p.dusk,177,71);
                c.grad(44,y+2,1152,39,p.edge,p.edge,69,0);
                for(int v:{y+1,y+85})c.hgrad(44,v,1152,1,gold,p.mist,231,53);
            }
            pointer(j.x2,host,42,cy,1);
        }
        c.fill(162,y+17,1,55,p.edge,99);
        c.disc(104,cy,23,ink,250);
        c.ring(104,cy,23,2,marked?gold:p.edge,224);
        if(marked){
            c.disc(104,cy,20,automatic?0x15585d:p.bloom,245);
            Color ok=automatic?0x95f8ec:gold;
            c.line(93,cy,102,cy+9,4.5f,ok);c.line(102,cy+9,116,cy-10,4.5f,ok);
        }else if(selected)c.disc(104,cy,9,p.mist,94,true);
        label(host,strong26,195,cy+9,pad(i+1),51,selected?gold:p.edge);
        const auto* item=j.item_name(i);
        auto& face=Canvas::width(strong36,item)>636?strong29:strong36;
        Color text=selected?gold:known?white:p.edge;
        label(host,face,265,cy+12,item,j.x2&&idx==tracker::dressphere_group?485:664,
              text,Left,marked&&!selected?238:255);
        if(automatic){
            label(host,strong23,1105,cy+8,idx?"Owned":"Cleared",139,0x9cf4e7,Right);
            // Only show a wearer for an acquired outfit currently in use.
            if(j.x2 && idx==tracker::dressphere_group && known && j.active()){
                int centre=946;
                for(int k=0;k<j.frame.count&&centre>=800;k++){
                    const auto& m=j.frame.party[k];
                    if(!m.name || !m.status || std::strcmp(m.status,item))continue;
                    if(portraits.draw(host,true,m.name,c.pixels.data(),W,H,centre,cy,31,m.status)){
                        c.ring(centre,cy,32,1.6f,p.edge);
                        centre-=73;
                    }
                }
            }
        }else if(marked)label(host,strong23,1105,cy+8,"Marked",139,gold,Right);
        if(j.pinned(i)){
            c.disc(1148,cy,44,gold,60,true);
            c.grad(1134,cy-20,28,27,white,gold);
            for(int t=0;t<14;t++){
                c.fill(1134,cy+7+t,14-t,1,gold);
                c.fill(1148+t,cy+7+t,14-t,1,gold);
            }
        }else if(!known)emblem(c,1148,cy,19,8,selected?gold:p.edge,selected?255:166);
        else c.gem(1148,cy,selected?7:5,selected?11:7,selected?gold:p.edge,selected?255:144);
    }
    const auto& chosen=group.items[selection];
    c.grad(43,805,1154,136,ink,p.abyss,211,187);
    if(j.x2||!overlay(menu,host,c.pixels.data(),W,H,{43,805,1154,136},Overlay::Strip))
        c.fill(43,805,1154,2,p.edge,179);
    bool seen=j.known(idx,selection);
    bool shown=j.show_hint();
    label(host,strong26,76,842,(shown?"Hint  ":seen?"Entry  ":"Hidden  ")+pad(selection+1),239,gold);
    label(host,strong26,288,842,pair_text(done,group.size),148,p.mist);
    label(host,body24,1164,842,shown?"Tap to hide hint":"Circle to mark  /  Next skips checked entries",706,p.mist,Right);
    if(!shown){
        label(host,strong32,76,902,seen?"Reveal hint":idx?"Reveal item name":"Reveal milestone",436);
        arrow(c,1142,891,1,12,gold);
        label(host,body28,1094,901,seen?"May include story details":"Only this entry will open.",554,p.mist,Right);
        return;
    }
    auto note=wrap(chosen.hint,font,host,j.x2,1084);
    label(host,body31,76,note.second.empty()?899:882,note.first,1084);
    if(!note.second.empty())label(host,body31,76,919,note.second,1084);
}
void View::waiting(const Journal& j,const Host* host){
    panel(c,p,43,183,1154,477,false,true);
    label(host,display55,620,407,"Waiting for the party",1064,white,Center);
    label(host,body34,620,476,"Open the Journal for your journey and collections.",1068,p.mist,Center);
    for(int i=0;i<2;i++){
        int x=43+i*586;
        if(j.x2)block(host,x,698,568,228);
        else panel(c,p,x,698,568,228,false,true);
        c.hgrad(x+1,699,195,226,p.bloom,p.bloom,108,0);
        orb(c,x+95,812,52,i?p.spark:p.hot);
        journal_icon(c,x+95,812,32,j.x2,i?-1:0,white);
        label(host,strong40,x+178,785,i?"Collections":"Journey",305);
        int num=i?j.count(true):j.done(0);
        int den=i?j.count(false):tracker::group(j.x2,0).size;
        label(host,body31,x+178,841,pair_text(num,den),300,p.mist);
        bar(c,x+178,871,304,9,num/float(den),i?p.spark:p.hot);
        arrow(c,x+518,809,1,12,p.mist);
    }
}

} // namespace spira::ui
