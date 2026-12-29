#include "fiends.h"
#include "view.h"
#include "atlas/places.h"
#include <cstring>
#include <string>

namespace spira::ui {
int Fiends::here(const Frame& f) {
    if (f.game != Game::X || !f.count) return -1;
    int a, place;
    if (!atlas::locate(false, f.location, a, place)) return -1;
    const auto* r = atlas::region(false, a);
    if (!r) return -1;
    const auto is = [&](const char* name) { return !std::strcmp(name, r->name); };
    if (is("Calm Lands") && (r->places[place].room == 56 || r->places[place].room == 283)) return 9;
    if (is("Djose") || is("Moonflow")) return 4;
    if (is("Macalania Woods") || is("Lake Macalania")) return 6;
    if (is("Zanarkand Ruins")) return 10;
    for (int i = 0; i < captures::area_count; ++i)
        if (is(captures::areas[i].name)) return i;
    return -1;
}

bool Fiends::act(bool sequel, const Frame& f, int action) {
    if (action == 0 && !open()) {
        page = sequel ? Roster : Areas;
        return true;
    }
    if (!open()) return false;
    if (action == 1) {
        if (page == Hunt) { page = Areas; names = false; }
        else *this = {};
        return true;
    }
    if (action == 2 && page != Roster) { names = !names; return true; }
    if (sequel) {
        if (action != 3 && action != 4) return false;
        page = action == 3 ? Roster : Cups;
        names = false;
        return true;
    }
    if (action == 5) { target = target == 1 ? 5 : target == 5 ? 10 : 1; return true; }
    if (action == 6) {
        int current = here(f);
        if (current < 0) return false;
        area = current;
    } else if (action == 7) {
        if (!f.arena.known) return false;
        int first = page == Hunt ? area + 1 : 0;
        for (int i = 0; i < captures::area_count; ++i) {
            int index = (first + i) % captures::area_count;
            const auto& a = captures::areas[index];
            if (a.reached(f.arena, target) == a.size) continue;
            area = index;
            page = Hunt;
            return true;
        }
        return false;
    } else if ((action == 8 || action == 9) && page == Hunt) {
        area = (area + (action == 8 ? -1 : 1) + captures::area_count) % captures::area_count;
    } else if (action >= 10 && action < 10 + captures::area_count && page == Areas) {
        area = action - 10;
    } else return false;
    page = Hunt;
    return true;
}
} // namespace spira::ui

namespace spira::ui {
namespace {
using std::string;
using std::to_string;
string ratio(int count, int total) {
    return (count < 0 ? "--" : to_string(count)) + " / " + to_string(total);
}
string numbered(const char* kind, int n) {
    return string(kind) + (n < 10 ? " 0" : " ") + to_string(n);
}
constexpr const char* cup_names[] = {
    "Standard Cup", "Standard Cup Hard", "Grand Cup", "Grand Cup Hard", "Chocobo Cup",
    "Cactuar Cup", "Youth League Tournament", "Aeon Cup", "Fiend World Cup", "Farplane Cup"
};
} // namespace

void View::fiends(const Journal& j, const Host* host) {
    const auto& book = j.fiends;
    const bool hunt = book.page == Fiends::Hunt;
    const bool roster = book.page == Fiends::Roster;
    const auto button = [&](int x, int y, int w, const string& text, bool on, bool enabled = true) {
        if (j.x2) block(host,x,y,w,84,on);
        else panel(c,p,x,y,w,84,on);
        label(host,strong32,x+w/2,y+54,text,w-24,on?gold:p.mist,Center,enabled?255:121);
    };
    pointer(j.x2,host,81,201,-1,true);
    label(host,strong36,123,214,hunt?"Areas":"Journal",158,gold);
    if (!j.x2) {
        const auto& data = j.frame.arena;
        const auto& area = captures::areas[book.area];
        const int local = Fiends::here(j.frame);
        const int total = captures::reached(data,book.target);
        const int remaining = data.known ? captures::species_count-total : 0;
        const bool visible = book.names || local == book.area || area.reached(data,1)>0;
        string title = !hunt ? "Monster Arena" : visible ? area.name : numbered("Area",book.area+1);
        label(host,strong40,620,215,title,447,white,Center);
        if (hunt) {
            pointer(false,host,342,201,-1,true);
            pointer(false,host,898,201,1,true);
        }
        button(959,159,237,book.names?"Hide names":"Show names",book.names);
        if (!hunt) {
            for (int i=0;i<captures::area_count;++i) {
                const auto& a = captures::areas[i];
                const int x=43+582*(i/7), y=256+84*(i%7);
                const int done=a.reached(data,book.target);
                const bool known=book.names || i==local || a.reached(data,1)>0;
                const Color hue=done==a.size?gold:p.hot;
                panel(c,p,x,y,572,81,i==local);
                if (i==local) pointer(false,host,x+36,y+40,1,true);
                else c.gem(x+34,y+39,8,12,done==a.size?gold:p.edge);
                label(host,strong32,x+68,y+43,known?a.name:numbered("Area",i+1),318,
                      i==local?gold:known?white:p.mist);
                label(host,strong29,x+535,y+43,ratio(done,a.size),133,hue,Right);
                bar(c,x+68,y+58,465,7,done>0?float(done)/a.size:0.f,hue);
            }
            panel(c,p,625,760,572,81,true);
            label(host,strong32,661,813,"Species at goal",327,gold);
            label(host,strong36,1161,813,ratio(total,captures::species_count),179,white,Right);
        } else {
            const int done=area.reached(data,book.target);
            panel(c,p,43,256,1154,78,true);
            label(host,strong32,76,306,"Species at goal",296,gold);
            bar(c,383,288,570,12,done>0?float(done)/area.size:0.f,p.hot);
            label(host,strong36,1165,307,ratio(done,area.size),169,white,Right);
            const bool wide=area.size<=6;
            const int rows=wide?area.size:(area.size+1)/2;
            const int height=504/rows;
            for(int i=0;i<area.size;++i){
                const auto& species=area.fiends[i];
                const int x=43+582*(i/rows), y=340+height*(i%rows);
                const int n=data.known?data.counts[species.id]:-1;
                const bool shown=n>0||book.names;
                const Color hue=n==10?gold:p.hot;
                panel(c,p,x,y,wide?1154:572,height-3,false);
                c.gem(x+35,y+height/2-4,8,12,n>=book.target?gold:0x878bb2);
                const int mid=y+height/2;
                label(host,wide?strong36:strong32,x+64,mid+(wide?11:0),shown?species.name:numbered("Fiend",i+1),
                      318,shown?white:p.mist);
                label(host,wide?strong36:strong32,x+(wide?1114:541),mid+(wide?11:0),
                      ratio(n,10),140,n>=book.target?hue:p.edge,Right);
                for(int k=0;k<10;++k){
                    int l=x+(wide?409:64)+k*(wide?52:48), t=mid+(wide?-13:13);
                    int w=wide?47:44,h=wide?21:11;
                    c.fill(l-1,t-1,w+2,h+2,ink);
                    c.grad(l,t,w,h,k<n?hue:p.dusk,k<n?blend(hue,p.field,89):p.abyss);
                    if(k+1==book.target)c.fill(l,t+h,w,2,gold,228);
                }
            }
        }
        button(43,858,322,"Goal    "+to_string(book.target)+" each",true);
        button(374,858,228,"Here",false,local>=0);
        button(611,858,586,!data.known?"No counts yet":remaining?
               "Next area    "+to_string(remaining)+" left":"Goal complete",false,remaining>0);
        return;
    }
    const auto& data=j.frame.creator;
    button(300,159,313,"Roster",roster);
    button(622,159,315,"Fiend Arena",!roster);
    if (roster) {
        label(host,strong36,1162,214,ratio(data.count,8),206,gold,Right);
        if(data.count<=0){
            panel(c,p,43,260,1154,464,false);
            for(int i=0;i<8;i++){
                int x=277+i*98;
                c.ring(x,389,34,2,p.edge,181);
                c.gem(x,389,13,21,p.dusk);
                c.gem(x,389,8,14,p.edge,168);
            }
            const char* title=!j.active()?"Load a game":!data.count?
                "No creatures recruited":"Roster unavailable";
            label(host,display55,620,523,title,1060,white,Center);
            label(host,body34,620,614,!data.count?"Visit Shinra aboard the Celsius to set a trap.":
                  "The roster follows the party in your current game.",1060,p.mist,Center);
        } else {
            constexpr const char* sizes[]={"","S","M","L"};
            for(int i=0;i<8;i++){
                int x=43+582*(i/4), y=257+119*(i%4);
                const auto& unit=data.roster[i];
                block(host,x,y,572,117,unit.active);
                c.ring(x+48,y+56,29,2,unit.active?gold:p.edge,221);
                label(host,strong32,x+48,y+68,to_string(i+1),46,unit.active?gold:p.mist,Center);
                if(!unit.max_hp){
                    label(host,body31,x+100,y+68,"Empty",332,p.mist,Left,182);
                    continue;
                }
                const string name=unit.species[0]?unit.species.data():numbered("Creature",i+1);
                label(host,strong32,x+94,y+39,name,326,unit.active?gold:white);
                label(host,strong29,x+540,y+40,"Lv. "+to_string(unit.level),103,white,Right);
                label(host,body24,x+95,y+73,unit.active?"In party":"Reserve",147,p.mist);
                if(unit.size)label(host,body24,x+95,y+102,string("Size  ")+sizes[unit.size],130,gold);
                label(host,strong23,x+252,y+72,"HP",57,gold);
                label(host,strong23,x+252,y+102,"MP",57,0x9ffde5);
                label(host,strong26,x+538,y+72,ratio(unit.hp,unit.max_hp),216,white,Right);
                label(host,strong26,x+538,y+102,ratio(unit.mp,unit.max_mp),216,white,Right);
            }
        }
        panel(c,p,43,744,1154,196,false);
        label(host,strong32,78,795,"Trap pods",366,gold);
        label(host,body28,1158,795,"Held   "+ratio(data.pod_count,8),293,p.mist,Right);
        rail(c,p,71,814,1098);
        constexpr const char* sizes[]={"S","M","L","SP"};
        for(int i=0;i<4;i++){
            int x=86+281*i;
            c.ring(x+45,872,36,2,p.edge);
            c.arc(x+45,872,28,28,212,339,3,gold);
            label(host,strong29,x+45,882,sizes[i],67,gold,Center);
            label(host,strong46,x+156,889,data.pod_count<0?"--":to_string(data.pods[i]),102,white,Center);
            if(i<3)c.fill(x+250,838,1,78,p.edge,120);
        }
    } else {
        button(944,159,253,book.names?"Hide names":"Show names",book.names);
        for(int i=0;i<10;i++){
            const int x=43+582*(i/5),y=258+117*(i%5);
            const bool known=data.unlocked>=0, open=known&&(data.unlocked&(1<<i));
            block(host,x,y,572,113,open);
            c.gem(x+38,y+55,14,23,open?gold:p.edge,open?255:95);
            c.gem(x+38,y+55,7,14,open?p.hot:p.abyss);
            label(host,strong32,x+79,y+47,book.names||open?cup_names[i]:numbered("Cup",i+1),454,open?gold:white);
            label(host,body28,x+79,y+88,!known?"Unavailable":open?"Open":"Locked",175,p.mist);
            label(host,body28,x+535,y+88,known?"Entries   "+to_string(data.entries[i]):"--",268,white,Right);
        }
        panel(c,p,43,849,1154,92,false);
        label(host,body31,620,910,"Entries count tournament attempts, including losses.",1090,p.mist,Center);
    }
}
} // namespace spira::ui
