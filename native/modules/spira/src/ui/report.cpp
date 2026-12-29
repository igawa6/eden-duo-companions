#include "report.h"
#include "menu_labels.h"
#include "overlay.h"
#include "view.h"

#include <algorithm>
#include <cstring>
#include <string>
#include <utility>

namespace spira::ui {
namespace {
using std::string;
using std::to_string;

bool valid(const Frame& f) {
    return f.game!=Game::Unknown && f.count>0 && f.count<=10;
}

// Formation order can change. Never match a replacement by slot, an
// ambiguous name, or an X-2 special actor with only field readings.
const Member* member(const Frame& f,const char* name) {
    if(!valid(f)||!name||!*name||std::strchr(name,'?'))return nullptr;
    const Member* found=nullptr;
    for(int i=0;i<f.count;++i){
        const auto& m=f.party[i];
        if(!m.name||std::strcmp(name,m.name))continue;
        if(found || (f.game==Game::X2&&(m.level<1||m.level>99)))return nullptr;
        if(!m.max_hp||m.hp>m.max_hp||m.mp>m.max_mp)return nullptr;
        found=&m;
    }
    return found;
}

bool comparable(const Member& first,const Member& next,Game game) {
    if(first.max_hp!=next.max_hp || first.max_mp!=next.max_mp)return false;
    if(game!=Game::X2)return true;
    if(first.level!=next.level)return false;
    // A KO obscures the role. A confirmed role change can rescale both
    // gauges even if a maximum happens to stay the same.
    return !first.hp || !next.hp ||
           !std::strcmp(first.status?first.status:"",next.status?next.status:"");
}

BattleMember* find_or_add(BattleReport& fight,const char* name) {
    for(int i=0;i<fight.count;++i)
        if(fight.members[i].name==name)return &fight.members[i];
    if(fight.count>=int(fight.members.size()))return nullptr;
    auto& row=fight.members[fight.count++];
    row.name=name;
    return &row;
}

} // namespace

const Member* BattleMember::portrait(const Frame& f) const {
    const auto* now=member(f,name.c_str());
    if(!now)return nullptr;
    // Never substitute an unobserved outfit or illustrate an earlier fight
    // with a job acquired afterwards.
    if(f.game==Game::X2 && (status.empty() || status=="KO" ||
                            !now->status || status!=now->status))return nullptr;
    return now;
}

const BattleReport* BattleReports::past(int age) const {
    if(!latest.count||age<0||age>=capacity)return nullptr;
    return age?older[age-1].get():&latest;
}

int BattleReports::completed() const {
    int size=0;
    while(past(size))++size;
    return size;
}

bool BattleReports::observe(const Frame& before,const Frame& after,bool gap) {
    const bool clock=before.play_seconds>=0&&after.play_seconds>=0;
    const int elapsed=clock?after.play_seconds-before.play_seconds:0;
    const bool session=!valid(before)||!valid(after)||before.game!=after.game||
                       elapsed<0||elapsed>1;
    if(session){
        // A clock discontinuity may be a different save. Do not retain its
        // participants, or turn a disconnected segment into a finished fight.
        current={};
        latest={};
        older={};
    }
    if(!valid(after)||after.mode!=Mode::Battle){
        if(!current.count)return session;
        if(latest.count){
            for(int i=capacity-2;i>0;--i)older[i]=std::move(older[i-1]);
            older[0]=std::make_shared<const BattleReport>(std::move(latest));
        }
        // The last transition can itself skip part of the battle. Never
        // count the first field values as a final combat sample.
        if(gap||!clock)current.partial=true;
        latest=std::move(current);
        current={};
        return true;
    }

    if(before.location!=after.location)current={};
    const bool start=!current.count;
    const bool continuous=!start&&!gap;
    bool redraw=start;
    const bool partial=current.partial;
    if(gap||session||(start&&before.mode==Mode::Battle)||(continuous&&!clock))current.partial=true;
    if(continuous&&clock&&elapsed){
        current.seconds+=elapsed;
        redraw=true;
    }
    if(after.play_seconds>=0&&!current.timed){
        current.timed=true;
        redraw=true;
    }
    for(int i=0;i<after.count;++i){
        const auto& m=after.party[i];
        if(!m.active)continue;
        if(member(after,m.name)!=&m){
            current.partial=true;
            continue;
        }
        auto* row=find_or_add(current,m.name);
        if(!row){current.partial=true;continue;}
        const auto* prev=continuous?member(before,m.name):nullptr;
        if(prev&&prev->active){
            if(comparable(*prev,m,after.game)){
                if(!row->hp.measured || prev->hp!=m.hp || prev->mp!=m.mp)redraw=true;
                row->hp.add(prev->hp,m.hp);
                row->mp.add(prev->mp,m.mp);
            }else current.partial=true;
        }else redraw=true;
        const char* status=m.hp?(m.status?m.status:""):"KO";
        if(row->status!=status || row->last_hp!=m.hp || row->last_mp!=m.mp)redraw=true;
        row->status=status;
        row->saw_ko|=row->status=="KO";
        row->saw_defend|=row->status=="Defend";
        row->last_hp=m.hp;
        row->last_mp=m.mp;
    }
    if(redraw || partial!=current.partial)current.revision=++next_revision;
    return start;
}

namespace {
string duration(const BattleReport& fight) {
    if(!fight.timed)return "--:--";
    const int seconds=fight.seconds;
    const auto pad=[](int n){return (n<10?"0":"")+to_string(n);};
    return (seconds>=3600?to_string(seconds/3600)+":":"")+
           pad(seconds/60%60)+":"+pad(seconds%60);
}

string notes(const BattleMember& person) {
    string value=person.status;
    auto append=[&](const char* label){
        if(!value.empty())value+="  /  ";
        value+=label;
    };
    if(person.saw_ko&&person.status!="KO")append("KO seen");
    if(person.saw_defend&&person.status!="Defend")append("Defend seen");
    return value;
}

string fit(const Face& face,string s,int width) {
    if(Canvas::width(face,s)<=width)return s;
    const int budget=width-Canvas::width(face,"...");
    while(!s.empty()&&Canvas::width(face,s)>budget)s.pop_back();
    return s+"...";
}
} // namespace

void View::report(const Journal& j,const Host* host) {
    const auto* fight=j.loadout.report(j);
    const auto& history=j.reports[j.x2];
    const bool live=fight==&history.current;
    const int age=j.loadout.report_age;
    for(int i=0;i<2;i++){
        const int x=43+240*i;
        const bool chosen=fight&&(i==0?live:!live&&!age);
        const bool available=i?history.latest.count:history.current.count;
        if(j.x2)block(host,x,261,236,68,chosen);
        else {
            c.grad(x,261,236,68,0x393d62,0x222341,200,230);
            if(chosen&&!overlay(menu,host,c.pixels.data(),W,H,{x,261,236,68},Overlay::Stat))
                c.hgrad(x,261,236,68,0x46387e,0x525f8e,147,218);
            c.fill(x,261,236,1,chosen?gold:p.edge,chosen?185:103);
        }
        const bool switchable=history.current.count&&history.latest.count;
        if(chosen&&switchable)pointer(j.x2,host,x+34,295,1);
        label(host,strong32,x+118+(switchable?22:0),306,i?"Latest":"Current",
              148,chosen?gold:white,Center,available?255:146);
    }
    if(!fight){
        if(j.x2)window(c,p,43,352,1154,438);
        else c.grad(43,352,1154,438,p.field,p.abyss,208,181);
        label(host,display47,620,553,"Waiting for battle",1024,white,Center);
        label(host,body34,620,622,"HP and MP changes will appear here during the next fight.",
              1070,p.mist,Center);
        return;
    }
    c.hgrad(524,261,673,68,p.field,ink,91,204);
    c.hgrad(524,261,673,1,p.edge,p.mist,17,136);
    const bool browse=!live&&history.completed()>1;
    if(browse){
        for(int i=0;i<2;++i){
            const int x=i?847:525;
            const bool enabled=j.loadout.can_recall(j,i?-1:1);
            if(j.x2)block(host,x,261,166,68);
            else c.grad(x,261,166,68,0x393d62,0x222341,200,230);
            label(host,strong32,x+83,306,i?"Newer":"Older",146,white,Center,enabled?255:132);
        }
        label(host,strong32,769,306,to_string(age+1)+" / "+to_string(history.completed()),
              148,gold,Center);
    }else label(host,body31,931,306,"Time observed",310,p.mist,Right);
    const auto clock=duration(*fight);
    const int clock_width=browse?148:224;
    const auto& clock_face=Canvas::width(strong40,clock)<=clock_width?strong40:
                           Canvas::width(strong32,clock)<=clock_width?strong32:strong23;
    label(host,clock_face,1176,308,clock,clock_width,gold,Right);

    constexpr int column[]={609,794,979,1164};
    constexpr const char* heading[]={"HP lost","HP gained","MP lost","MP gained"};
    constexpr Color loss=0xffb1aa, gain=0x95f8df;
    auto amounts=[&](const Changes& hp,const Changes& mp,int baseline,bool silver){
        // X uses dark lettering on a silver numeric field. X-2 and the
        // total on either screen use light lettering on dark glass.
        constexpr int room=150;
        for(int k=0;k<4;k++){
            const auto& pair=k<2?hp:mp;
            const uint64_t n=k%2?pair.gained:pair.lost;
            // Preserve the exact counters internally even on a very long fight.
            const auto value=!pair.measured?"--":n>9999999999u?"9999999999+":to_string(n);
            const auto& face=Canvas::width(strong40,value)<=room?strong40:
                             Canvas::width(strong32,value)<=room?strong32:strong23;
            const Color tint=silver?(n?(k%2?0x085044u:0x84263bu):0x393c56u)
                                   :(n?(k%2?gain:loss):p.edge);
            label(host,face,column[k],baseline,value,room,tint,Right,255,!silver);
        }
    };
    if(j.x2)window(c,p,43,347,1154,446);
    else c.grad(43,347,1154,446,0x343554,0x202242,140,85);
    c.hgrad(44,348,1152,52,j.x2?p.dusk:0x141528,p.field,216,169);
    label(host,strong26,78,383,"Party   /   Last reading",339,p.mist);
    for(int k=0;k<4;k++)
        label(host,strong26,column[k],383,heading[k],168,k%2?gain:loss,Right);
    rail(c,p,51,400,1138);

    const int first=j.loadout.page(j)*3;
    const int count=std::min(3,fight->count-first);
    // A reserve entering battle must never shift an existing reading.
    // Keep three fixed positions, even on the final page and in solo fights.
    constexpr int height=130, radius=48;
    for(int r=0;r<count;++r){
        const auto& m=fight->members[first+r];
        const int y=402+r*height,cy=y+height/2;
        if(j.x2){
            c.hgrad(46,y+4,402,height-8,p.bloom,p.dusk,112,30);
            c.hgrad(449,y+4,744,height-8,0x100f15,0x222425,150,47);
            c.fill(445,y+22,1,height-44,p.edge,104);
            if(r)rail(c,p,57,y,1126);
        }else {
            formation_strip(c,43,y+6,1154,height-12,388,40);
        }
        for(int k=0;k<3;++k)c.fill(column[k]+18,cy-32,1,64,j.x2?p.edge:ink,k==1?63:28);
        const auto* actor=m.portrait(j.frame);
        c.disc(110,cy,radius+3,ink);
        if(!actor||!portraits.draw(host,j.x2,actor->name,c.pixels.data(),W,H,
                                   110,cy,radius,actor->status)){
            c.disc(110,cy,radius,p.dusk);
            c.disc(110,cy,radius,p.hot,94,true);
            label(host,strong46,110,cy+16,m.name.substr(0,1),72,white,Center);
        }
        c.ring(110,cy,radius+1,1.6f,p.edge,213);
        const auto status=notes(m);
        const auto& face=Canvas::width(strong36,m.name)>215?strong29:strong36;
        label(host,face,174,cy-(status.empty()?5:20),fit(face,m.name,215),215,
              m.status=="KO"?loss:white);
        const int baseline=cy+(status.empty()?32:13);
        for(int i=0;i<2;++i){
            const int left=174+i*118;
            if(!menu_labels::stats[j.x2][i].draw(c,menu,host,left,baseline-18,20))
                label(host,strong23,left,baseline,i?"MP":"HP",38,i?0xe2b5ff:0x99f9dc);
            const string last=to_string(i?m.last_mp:m.last_hp);
            label(host,body24,left+42,baseline,fit(body24,last,70),70,p.mist);
        }
        if(!status.empty())
            label(host,strong23,174,cy+45,fit(strong23,status,232),232,m.status=="KO"?loss:gold);
        amounts(m.hp,m.mp,cy+13,!j.x2);
    }

    Changes hp,mp;
    for(int i=0;i<fight->count;++i){
        hp.include(fight->members[i].hp);
        mp.include(fight->members[i].mp);
    }
    if(j.x2)window(c,p,43,805,1154,136);
    else{
        c.grad(43,805,1154,136,ink,p.abyss,217,197);
        if(!overlay(menu,host,c.pixels.data(),W,H,{43,805,1154,136},Overlay::Strip))
            c.fill(43,805,1154,2,p.edge,179);
    }
    label(host,strong36,77,856,"Party total",324,gold);
    amounts(hp,mp,856,false);
    rail(c,p,69,875,1102);
    const string note=fight->partial?"Partial report. Only changes seen in battle are shown.":
        !hp.measured?"A dash means there is no pair of readings yet.":
        fight->count>3?"Totals include all "+to_string(fight->count)+" party members seen in battle.":
        "Only changes between readings are counted.";
    label(host,body28,77,916,note,1086,p.mist);
}
} // namespace spira::ui
