#include "loadout.h"
#include "loadout/labels.h"
#include "digits.h"
#include "menu_labels.h"
#include "overlay.h"
#include "view.h"
#include <algorithm>
#include <array>
#include <cstring>
#include <string>

namespace spira::ui {
namespace {
namespace bag=spira::loadout;
using std::string;
using std::to_string;

// Negative means the bag could not be read, not that it is empty.
int entries(const Frame& f,int section) {
    const auto& pack=f.loadout;
    if(section<0||section>1||!(section?pack.gear_known:pack.items_known))return -1;
    const int n=section?pack.gear_count:pack.item_count;
    return n>=0&&n<=256?n:-1;
}
const Member* actor(const Frame& f,int index) {
    if(index<0||index>=f.count||f.count>10)return nullptr;
    const auto& m=f.party[index];
    return m.name&&*m.name&&!std::strchr(m.name,'?')?&m:nullptr;
}
bool same_actor(const Member* a,const Member* b,bool role) {
    if(!a||!b)return a==b;
    return !std::strcmp(a->name,b->name) && (!role||
        (a->level==b->level && !std::strcmp(a->status?a->status:"",b->status?b->status:"")));
}
bool eligible(const Frame& f,int index) {
    return actor(f,index) && (f.loadout.wearers & (1u<<index));
}

// Items can be sorted. X assigns a persistent equipment slot, while X-2
// lists a bag stack and each wearer's accessory slots independently.
bool same_entry(const Frame& from,const Frame& to,int section,int i,int k) {
    if(!section)return from.loadout.items[i].id==to.loadout.items[k].id;
    const auto& a=from.loadout.gear[i];
    const auto& b=to.loadout.gear[k];
    if(a.id!=b.id||a.kind!=b.kind)return false;
    if(to.game==Game::X)return a.slot==b.slot&&a.character==b.character;
    if(a.wearer<0||b.wearer<0)return a.wearer==b.wearer;
    return a.slot==b.slot&&same_actor(actor(from,a.wearer),actor(to,b.wearer),false);
}
// A bag stack excludes every equipped copy, including a second copy
// on the same wearer. A vacant slot has no item ID to count.
std::array<int,2> copies(const bag::Snapshot& pack,int index){
    std::array<int,2> counts{};
    if(index<0)return counts;
    for(int i=0;i<pack.gear_count;++i){
        const auto& item=pack.gear[i];
        if(item.kind==bag::Kind::Accessory&&item.id==pack.gear[index].id)
            counts[item.wearer>=0]+=item.quantity;
    }
    return counts;
}
} // namespace

AbilityPair::AbilityPair(const bag::Gear* equipped,const bag::Gear& candidate) {
    const bag::Gear* pieces[]={equipped,&candidate};
    for(int side=0;side<2;++side){
        const auto* piece=pieces[side];
        if(!piece||piece->slots>4)continue;
        for(int i=0;i<piece->slots;++i){
            if(piece->abilities[i])++different[side];
            else ++empty[side];
        }
    }
    if(!equipped||equipped->slots>4||candidate.slots>4)return;
    for(int i=0;i<equipped->slots;++i){
        const auto ability=equipped->abilities[i];
        if(!ability)continue;
        for(int k=0;k<candidate.slots;++k){
            if(shared[1][k]||candidate.abilities[k]!=ability)continue;
            shared[0][i]=shared[1][k]=true;
            --different[0];--different[1];
            break;
        }
    }
}

Outfit Loadout::outfit(const Journal& j) const {
    Outfit result;
    const auto& f=j.frame;
    const int n=entries(f,1);
    if(section!=1||slot<0||slot>1||!j.active()||n<0)return result;
    for(int i=0;i<f.count;++i)
        if(eligible(f,i))result.people[result.size++]=i;
    if(!result.size)return result;
    result.wearer=eligible(f,wearer)?wearer:result.people[0];
    const int who=result.wearer;
    const auto* gear=f.loadout.gear;
    auto slot_of=[&](const bag::Gear& g){
        if(!g.quantity)return -1;
        if(j.x2)return g.kind==bag::Kind::Accessory&&g.slot<2?int(g.slot):-1;
        if(g.owner!=who)return -1;
        return g.kind==bag::Kind::Weapon?0:g.kind==bag::Kind::Armor?1:-1;
    };
    for(int i=0;i<n;++i)if(gear[i].wearer==who){
        const int k=slot_of(gear[i]);
        if(k>=0)result.worn[k]=i;
    }

    // Start with the actual piece in this slot. Only bag stacks are spare.
    // X-2's other worn accessories remain separate, even for the same ID.
    const int equipped=result.worn[slot];
    if(!bag_only&&equipped>=0)result.choices[result.count++]=equipped;
    for(int i=0;i<n;++i){
        const auto& g=gear[i];
        if(g.wearer!=-1||!g.quantity)continue;
        if(j.x2?g.kind==bag::Kind::Accessory:slot_of(g)==slot)
            result.choices[result.count++]=i;
    }
    if(j.x2&&!bag_only)for(int i=0;i<n;++i){
        if(i!=equipped&&eligible(f,gear[i].wearer)&&slot_of(gear[i])>=0)
            result.choices[result.count++]=i;
    }
    if(result.count)result.focus=0;
    for(int i=0;i<result.count;++i)
        if(result.choices[i]==selection[1])result.focus=i;
    return result;
}

bool Loadout::pick(const Journal& j,int64_t payload) {
    if(payload<0||j.tab!=Tab::Loadout||section!=1)return false;
    const auto dx=uint32_t(payload>>32),dy=uint32_t(payload);
    if(dx>=Outfit::body.w||dy>=Outfit::body.h)return false;
    const int x=Outfit::body.x+int(dx),y=Outfit::body.y+int(dy);
    const auto list=outfit(j);
    if(!list.size)return false;
    const int first=list.first_alternative(slot),n=list.count-first;
    if(comparing){
        if(Outfit::back.contains(x,y)){
            comparing=false;
            return true;
        }
        const int step=Outfit::previous.contains(x,y)?-1:Outfit::next.contains(x,y)?1:0;
        if(!step||n<2||list.focus<first)return false;
        selection[1]=list.choices[first+(list.focus-first+step+n)%n];
        return true;
    }
    if(Outfit::compare.contains(x,y)&&n>0){
        comparing=true;
        wearer=list.wearer;
        selection[1]=list.choices[std::max(first,list.focus)];
        return true;
    }
    for(int i=0;i<list.size;++i)if(list.face(i).contains(x,y)){
        wearer=list.people[i];bag_only=false;selection[1]=-1;
        return true;
    }
    for(int i=0;i<2;++i){
        if(Outfit::slot(i).contains(x,y)){
            slot=i;bag_only=false;selection[1]=-1;
            return true;
        }
        if(Outfit::filter(i).contains(x,y)){
            bag_only=i==1;selection[1]=-1;
            return true;
        }
    }
    for(int i=0;i<list.visible();++i)if(Outfit::row(i).contains(x,y)){
        selection[1]=list.choices[list.page()*4+i];
        return true;
    }
    return false;
}

bool Loadout::can_switch(const Journal& j) const {
    const auto& book=j.reports[j.x2];
    return section==2&&j.active()&&book.latest.count&&(book.current.count||report_age>0);
}
bool Loadout::can_recall(const Journal& j,int direction) const {
    const auto& book=j.reports[j.x2];
    return section==2&&j.active()&&(direction==-1||direction==1)&&
           (!book.current.count||latest)&&book.past(report_age+direction);
}
const BattleReport* Loadout::report(const Journal& j) const {
    if(section!=2||!j.active())return nullptr;
    const auto& book=j.reports[j.x2];
    if(book.current.count&&(!latest||!book.latest.count))return &book.current;
    return book.past(report_age);
}
int Loadout::selected(const Journal& j) const {
    if(section==1)return outfit(j).selected();
    const int count=j.active()?entries(j.frame,section):-1;
    return count>0?std::clamp(selection[section],0,count-1):-1;
}
int Loadout::pages(const Journal& j) const {
    if(section==1)return comparing?1:outfit(j).pages();
    if(const auto* fight=report(j))return (fight->count+2)/3;
    const int count=j.active()?entries(j.frame,section):-1;
    return std::max(1,(count+5)/6);
}
int Loadout::page(const Journal& j) const {
    if(section==1)return comparing?0:outfit(j).page();
    if(section==2)return std::clamp(report_page,0,pages(j)-1);
    return std::max(0,selected(j))/6;
}
int Loadout::rows(const Journal& j) const {
    if(!j.active()||section!=0)return 0;
    return std::clamp(entries(j.frame,section)-page(j)*6,0,6);
}
bool Loadout::act(const Journal& j,const char* what,int v) {
    if(!what)return false;
    if(!std::strcmp(what,"loadout") && v>=0 && v<=2){
        comparing=false;
        section=v;
        return true;
    }
    if(!std::strcmp(what,"fight") && (v==0||v==1) && can_switch(j)){
        if(v==0&&!j.reports[j.x2].current.count)return false;
        latest=v==1;
        report_age=0;
        report_page=0;
        return true;
    }
    if(!std::strcmp(what,"recall") && can_recall(j,v)){
        report_age+=v;
        report_page=0;
        return true;
    }
    if(!std::strcmp(what,"turn") && (v==-1||v==1) && pages(j)>1){
        const int next=(page(j)+v+pages(j))%pages(j);
        if(section==2)report_page=next;
        else if(section==1)selection[1]=outfit(j).choices[next*4];
        else selection[0]=next*6;
        return true;
    }
    if(!std::strcmp(what,"gear_row") && v>=0 && v<rows(j)){
        selection[section]=page(j)*6+v;
        return true;
    }
    return false;
}

void observe_loadout(Journal& j,const Frame& f,bool gap) {
    auto& cursor=j.loadout;
    const auto& before=j.frame;
    if(before.game!=f.game&&before.game!=Game::Unknown)
        j.reports[before.game==Game::X2]={};
    if(j.reports[f.game==Game::X2].observe(before,f,gap)){
        cursor.report_page=0;
        cursor.report_age=0;
        cursor.latest=false;
    }

    const bool same=before.game==f.game && f.game==(j.x2?Game::X2:Game::X) &&
                    f.count>0 && f.count<=10 && f.play_seconds>=before.play_seconds;
    if(!same){
        cursor.wearer=-1;cursor.slot=0;cursor.bag_only=false;
    }else if(cursor.wearer>=0||cursor.section==1){
        // Follow the character across a formation change. A replacement in
        // the same position never inherits another member's selection.
        int old=cursor.wearer;
        if(old<0)for(int i=0;i<before.count;++i)
            if(eligible(before,i)){old=i;break;}
        const auto* prior=actor(before,old);
        cursor.wearer=-1;
        if(prior)for(int i=0;i<f.count;++i){
            if(same_actor(prior,actor(f,i),false)&&(!f.loadout.gear_known||eligible(f,i))){
                cursor.wearer=i;break;
            }
        }
        if(prior&&cursor.wearer<0){
            cursor.slot=0;cursor.bag_only=false;cursor.selection[1]=-1;
        }
    }
    for(int section=0;section<2;section++){
        auto& pos=cursor.selection[section];
        const int n=entries(f,section);
        if(!same||!n){pos=section?-1:0;continue;}
        // The runtime stops reading both lists while showing a report.
        // Keep the page index, but never keep displaying old gear.
        if(n<0||pos<0)continue;
        if(pos>=0&&pos<entries(before,section)){
            if(pos<n&&same_entry(before,f,section,pos,pos))continue;
            int replacement=section?-1:std::min(pos,n-1);
            for(int k=0;k<n;++k)
                if(same_entry(before,f,section,pos,k)){replacement=k;break;}
            pos=replacement;
            continue;
        }
        pos=std::clamp(pos,0,n-1);
    }
    if(cursor.comparing){
        // Never silently substitute a different item after a missing read,
        // an equipment change in the game, or a change of wearer.
        const int i=cursor.selection[1];
        if(gap||!same||!eligible(f,cursor.wearer)||i<0||i>=entries(f,1)){
            cursor.comparing=false;
        }else{
            const auto& g=f.loadout.gear[i];
            const bool worn_elsewhere=j.x2&&!cursor.bag_only&&eligible(f,g.wearer)&&
                                      g.slot<2&&(g.wearer!=cursor.wearer||g.slot!=cursor.slot);
            if(!g.quantity||(g.wearer!=-1&&!worn_elsewhere)||(!j.x2&&g.owner!=cursor.wearer))
                cursor.comparing=false;
        }
    }
}

bool loadout_changed(const Journal& a,const Journal& b) {
    const auto& left=a.loadout;
    const auto& right=b.loadout;
    const int section=left.section;
    if(section!=right.section||a.x2!=b.x2||a.frame.game!=b.frame.game||
       a.active()!=b.active()||left.page(a)!=right.page(b))return true;
    if(!a.active())return false;
    if(section==2){
        const auto* x=left.report(a);
        const auto* y=right.report(b);
        if(!x||!y)return x!=y;
        if(left.report_age!=right.report_age||x->revision!=y->revision ||
           a.reports[a.x2].completed()!=b.reports[b.x2].completed() ||
           left.can_switch(a)!=right.can_switch(b) ||
           (x==&a.reports[a.x2].current)!=(y==&b.reports[b.x2].current))return true;
        const int first=left.page(a)*3;
        for(int i=first;i<std::min(x->count,first+3);++i)
            if(bool(x->members[i].portrait(a.frame))!=bool(y->members[i].portrait(b.frame)))return true;
        return false;
    }
    const auto& x=a.frame.loadout;
    const auto& y=b.frame.loadout;
    if(entries(a.frame,section)!=entries(b.frame,section))return true;
    if(section==1){
        const auto u=left.outfit(a),v=right.outfit(b);
        if(left.comparing!=right.comparing||left.slot!=right.slot||left.bag_only!=right.bag_only||
           u.size!=v.size||u.wearer!=v.wearer||u.focus!=v.focus||u.count!=v.count)return true;
        if(left.comparing&&a.x2&&(copies(x,u.selected())!=copies(y,v.selected())||
                                 copies(x,u.worn[left.slot])!=copies(y,v.worn[right.slot])))return true;
        for(int i=0;i<u.size;++i){
            const auto& m=a.frame.party[u.people[i]];
            const auto& n=b.frame.party[v.people[i]];
            if(u.people[i]!=v.people[i]||!same_actor(&m,&n,a.x2)||m.active!=n.active)return true;
            if(u.people[i]==u.wearer&&(m.hp!=n.hp||m.max_hp!=n.max_hp||
                                      m.mp!=n.mp||m.max_mp!=n.max_mp))return true;
        }
        for(int i=0;i<2;++i)
            if(u.worn[i]!=v.worn[i]||(u.worn[i]>=0&&!(x.gear[u.worn[i]]==y.gear[v.worn[i]])))return true;
        for(int i=u.page()*4;i<u.page()*4+u.visible();++i)
            if(!(x.gear[u.choices[i]]==y.gear[v.choices[i]]))return true;
        return false;
    }
    if(left.selected(a)!=right.selected(b))return true;
    const int first=left.page(a)*6;
    for(int i=first;i<first+left.rows(a);++i)
        if(!(x.items[i]==y.items[i]))return true;
    return false;
}

namespace {
string trim(const Face& face,const string& text,int width) {
    if(Canvas::width(face,text)<=width)return text;
    const int room=width-Canvas::width(face,"...");
    size_t end=0;
    while(end<text.size()&&Canvas::width(face,text.substr(0,end+1))<=room)++end;
    return text.substr(0,end)+"...";
}

const char* category(bag::Kind kind) {
    switch(kind){
        case bag::Kind::Weapon:return "Weapon";
        case bag::Kind::Armor:return "Armor";
        case bag::Kind::Accessory:return "Accessory";
    }
    return "Equipment";
}

void symbol(Canvas& c,int x,int y,bag::Kind kind,Color color) {
    if(kind==bag::Kind::Weapon)emblem(c,x,y,27,3,color);
    else if(kind==bag::Kind::Accessory)emblem(c,x,y,27,7,color);
    else {
        for(int side:{-1,1}){
            c.line(x,y-20,x+side*18,y-14,3.1f,color);
            c.curve({float(x+side*18),float(y-14)},{float(x+side*18),float(y+10)},
                    {float(x+side*15),float(y+14)},{float(x),float(y+22)},3.1f,color);
        }
        c.gem(x,y-1,5,11,color);
    }
}

// A small inventory symbol sits on the same baseline for both games. The
// recovery items share their first sixteen IDs. Grid spheres belong to X.
void item_symbol(Canvas& c,const Palette& p,int x,int y,const bag::Item& item) {
    const int index=int(item.id)-0x2000;
    if(index==6||index==7){
        const Color color=index==6?0xffc871:0xff9965;
        c.curve({x-16.f,y+23.f},{x-7.f,y+6.f},{x+9.f,y+1.f},{x+15.f,y-22.f},3,ink);
        for(int i=0;i<8;++i){
            const float u=x-10+i*3, v=y+13-i*4;
            c.line(u,v,u-7,v-14+i,4,color);
            c.line(u,v,u+11-i,v-1-i,4,color);
        }
        c.line(x-16,y+23,x+13,y-20,2.5f,white);
    }else if(index>=0&&index<16){
        const Color color=index<4?0x5799f7:index<6?0x84df9c:index<10?0xffc064:0x97cbe6;
        c.disc(x,y+6,18,ink);
        c.fill(x-9,y-20,18,18,ink);
        c.grad(x-6,y-15,12,12,pale,color);
        c.disc(x,y+6,15,blend(color,ink,64));
        c.disc(x,y+3,13,color,223,true);
        c.arc(x,y+6,15,15,187,350,1.8f,white,185);
        c.disc(x-6,y+1,4,white,212);
        c.fill(x-12,y-22,24,9,ink);
        c.grad(x-10,y-21,20,6,0xffdfa1,0x9f6533);
    }else if(!p.sequel&&index>=70&&index<100){
        constexpr Color sphere[]={0xef715e,0xb799ee,0x8ddd91,0x78aafa};
        orb(c,x,y,18,index<74?sphere[index-70]:0xffd694);
    }else emblem(c,x,y,22,2,p.mist);
}

void quantity_badge(Canvas& c,int x,int y,bool selected) {
    c.disc(x+1,y+3,34,ink,174);
    c.disc(x,y,33,0x100f1c);
    c.disc(x,y,31,0x252439);
    c.disc(x,y-11,25,pale,47,true);
    c.ring(x,y,31,2,selected?gold:pale,165);
    c.arc(x,y,29,29,204,334,1,white,93);
}

void field(Canvas& c,const Palette& p,bool x2,int y,int height) {
    if(x2)window(c,p,43,y,1154,height);
    else{
        c.grad(43,y,1154,height,0x383c63,0x222541,199,216);
        c.hgrad(43,y,411,height,0x191b3c,0x252747,169,0);
        c.hgrad(43,y,1154,1,0xdfe5fa,0xafb8e1,176,83);
        c.fill(43,y+height-1,1154,1,0x0c102a,166);
    }
}
} // namespace

void View::loadout(const Journal& j,const Host* host) {
    const auto& cursor=j.loadout;
    const int section=cursor.section;
    const auto& f=j.frame;
    const auto& pack=f.loadout;
    const int total=j.active()?entries(f,section):-1;
    constexpr const char* tabs[]={"Items","Equipment","Battle report"};
    for(int i=0;i<3;i++){
        const int x=43+262*i;
        const bool chosen=section==i;
        if(j.x2){
            block(host,x,165,256,72,chosen);
            if(chosen)pointer(true,host,x+25,201,1);
        }
        else {
            if(chosen){
                c.grad(x+2,166,252,70,0x454775,0x5d568a,84,127);
                c.hgrad(x+13,233,115,3,p.edge,gold,17,235);
                c.hgrad(x+128,233,115,3,gold,p.edge,235,17);
            }
            if(i)c.fill(x-4,175,1,51,p.edge,108);
        }
        // Keep the lettering still while the cursor changes commands.
        label(host,strong32,x+(j.x2?148:128),213,tabs[i],j.x2?188:224,chosen?gold:white,Center);
    }
    if(cursor.pages(j)>1)page_number(j,host);
    else if(section==1&&total>=0)label(host,strong29,1166,213,"View only",295,p.mist,Right);
    else if(total>=0)
        label(host,strong29,1166,213,to_string(total)+(total==1?" entry":" entries"),295,p.mist,Right);
    if(j.active()&&section==2){report(j,host);return;}

    const bool gear=section==1;
    const auto list=cursor.outfit(j);
    if(total<0 || (gear?!list.size:!total)){
        field(c,p,j.x2,261,532);
        const char* title=!j.active()?"Waiting for the party":
            total<0?(gear?"Equipment unavailable":"Items unavailable"):
                    (gear?"No equipment to inspect":"No items");
        const char* note=!j.active()?(section==2?"Reports begin with the first battle.":
            j.x2?"Start or load a game to inspect the party.":nullptr):
            total<0?"This list will appear when the game provides a complete reading.":
            gear?"Select a party member when their slots appear.":"Items will appear here as you collect them.";
        label(host,display47,620,note?510:546,title,1062,white,Center);
        if(note)label(host,body31,620,580,note,1062,p.mist,Center);
        return;
    }

    const int selected=gear?list.selected():cursor.selected(j);
    auto highlight=[&](Outfit::Box b){
        if(j.x2){block(host,b.x,b.y,b.w,b.h-4,true);return;}
        if(overlay(menu,host,c.pixels.data(),W,H,{b.x,b.y+2,b.w,b.h-6},Overlay::Stat))return;
        c.hgrad(b.x,b.y+2,b.w,b.h-6,0x453985,p.dusk,177,71);
        c.grad(b.x,b.y+2,b.w,39,p.edge,p.edge,69,0);
        for(int y:{b.y+1,b.y+b.h-4})c.hgrad(b.x,y,b.w,1,gold,p.mist,231,53);
    };
    auto gear_name=[&](int i){
        if(i<0)return string("Empty");
        const auto& g=pack.gear[i];
        auto name=gear_names.name(host,f.game,g);
        return name.empty()?string(category(g.kind))+" "+to_string(i+1):name;
    };
    auto item_name=[&](int i){
        auto name=bag::name(f.game,pack.items[i]);
        return name.empty()?"Item "+to_string(i+1):name;
    };
    // Measure the loaded lettering as well as the fallback. A long effect
    // can wrap without shrinking every word to fit one line.
    auto description=[&](const Face& face,string text,int x,int y,int width,int limit,bool centered){
        if(text.empty())text="No description available.";
        const int cap=(face.size*71+50)/100;
        std::array<string,4> lines;
        limit=std::min(limit,int(lines.size()));
        int n=0;
        while(!text.empty()&&n<limit){
            size_t end=text.size();
            while(n+1<limit&&end){
                const string part=text.substr(0,end);
                if(Canvas::width(face,part)<=width&&font.measure(host,j.x2,part,cap)<=width)break;
                const auto space=text.rfind(' ',end-1);
                if(space==string::npos)break;
                end=space;
            }
            lines[n++]=trim(face,text.substr(0,end),width);
            text.erase(0,end+1);
        }
        if(centered)y-=(n-1)*18;
        for(int i=0;i<n;++i)label(host,face,x,y+36*i,lines[i],width,white);
    };
    if(gear){
        const auto& person=f.party[list.wearer];
        auto portrait=[&](const Member& member,int x,int y,int radius,bool chosen){
            const bool known=!j.x2||(member.status&&*member.status&&std::strcmp(member.status,"KO")&&
                                      member.level>=1&&member.level<=99);
            const auto tint=chosen?gold:p.hot;
            orb(c,x,y,radius+1,tint);
            if(!known||!portraits.draw(host,j.x2,member.name,c.pixels.data(),W,H,x,y,radius,member.status))
                label(host,radius>40?strong46:strong29,x,y+(radius>40?16:10),
                      string(1,*member.name),radius*2,white,Center);
            c.ring(x,y,radius+1,chosen?2.5f:1.5f,chosen?gold:p.edge);
            if(chosen)c.arc(x,y,radius+5,radius+5,200,340,1.7f,p.mist,222);
        };

        const int first=list.first_alternative(cursor.slot);
        const int alternatives=list.count-first;
        if(cursor.comparing&&list.focus>=first){
            const int worn=list.worn[cursor.slot];
            const auto* current=worn>=0?&pack.gear[worn]:nullptr;
            const auto& candidate=pack.gear[selected];
            const AbilityPair pair(current,candidate);
            const string slot_name=j.x2?"Accessory "+to_string(cursor.slot+1):category(candidate.kind);

            field(c,p,j.x2,253,94);
            highlight(Outfit::back);
            pointer(j.x2,host,84,300,-1);
            label(host,strong32,207,311,"Gear list",169,gold,Center);
            label(host,strong32,590,311,"Compare   /   "+slot_name,534,white,Center);
            if(alternatives>1){
                for(auto b:{Outfit::previous,Outfit::next}){
                    const int mid=b.x+b.w/2;
                    const int dir=mid<1000?-1:1;
                    c.disc(mid,300,37,p.abyss,146,true);
                    c.arc(mid,300,27,27,dir<0?98:-82,dir<0?262:82,1.6f,p.edge,144);
                    pointer(j.x2,host,mid,300,dir);
                }
                label(host,strong29,1037,310,to_string(list.focus-first+1)+" / "+to_string(alternatives),
                      128,white,Center);
            }
            // The equipment and candidate headings, portraits and names
            // stay fixed. Only the difference marks depend on both sides.
            for(int side=0;side<2;++side){
                const int x=43+side*584;
                const auto* piece=side?&candidate:current;
                const auto* wearer=side?actor(f,candidate.wearer):&person;
                const Color accent=side?gold:p.mist;
                if(j.x2)window(c,p,x,359,570,438);
                else{
                    c.grad(x,359,570,438,0x393d63,0x191a39,219,234);
                    c.hgrad(x,359,570,2,p.edge,p.mist,171,109);
                }
                c.hgrad(x+2,361,566,91,j.x2?0x201c18:0x15162a,ink,211,143);
                if(wearer)portrait(*wearer,x+58,407,37,false);
                else symbol(c,x+58,407,candidate.kind,gold);
                const bool same=j.x2&&side&&current&&current->id==candidate.id;
                const string heading=side?(same?"Candidate   /   Same accessory":"Candidate"):"Equipped";
                label(host,strong26,x+116,396,heading,435,accent);
                const string source=!side?person.name:wearer?
                    string(wearer->name)+"   /   Slot "+to_string(candidate.slot+1):"In bag";
                label(host,strong32,x+116,435,trim(strong32,source,435),435,white);
                const auto name=piece?gear_name(side?selected:worn):"Empty slot";
                c.hgrad(x+2,452,566,77,side?p.bloom:p.dusk,p.field,182,52);
                const auto& name_face=Canvas::width(strong40,name)<=508?strong40:strong32;
                label(host,name_face,x+30,504,trim(name_face,name,508),508,piece?accent:p.edge);
                rail(c,p,x+23,529,524);
                if(!piece)continue;
                if(j.x2){
                    description(body28,gear_names.detail(host,f.game,*piece),x+31,572,502,4,false);
                    // A stack in inventory excludes worn copies. Counting the
                    // two separately avoids inventing an available accessory.
                    const auto counts=copies(pack,side?selected:worn);
                    rail(c,p,x+23,706,524);
                    for(int i=0;i<2;++i){
                        const int left=x+31+i*271;
                        const auto amount=to_string(counts[i]);
                        const auto& face=Canvas::width(strong36,amount)<=94?strong36:strong26;
                        label(host,body28,left,762,i?"Worn":"In bag",128,p.mist);
                        label(host,face,left+224,762,amount,94,counts[i]?white:p.edge,Right);
                    }
                    c.fill(x+285,727,1,47,p.edge,121);
                }else if(!piece->slots||piece->slots>4){
                    label(host,body28,x+285,671,piece->slots?"Slots unavailable":"No ability slots",502,p.edge,Center);
                }else for(int i=0;i<piece->slots;++i){
                    const auto id=piece->abilities[i];
                    const auto text=id?bag::ability(f.game,id):"Empty slot";
                    const int y=582+58*i;
                    const bool different=id&&!pair.shared[side][i];
                    const auto color=different?(side?0x99f9dcu:0xffac9au):id?white:p.edge;
                    if(i)rail(c,p,x+25,y-41,520);
                    if(different)c.hgrad(x+4,y-39,558,55,color,color,44,0);
                    c.ring(x+47,y-10,12,2,color);
                    if(different){
                        c.fill(x+40,y-11,15,3,color);
                        if(side)c.fill(x+46,y-17,3,15,color);
                    }else if(id)c.disc(x+47,y-10,6,color);
                    label(host,body31,x+80,y,trim(body31,text.empty()?"Unknown ability":text,459),459,color);
                }
            }
            field(c,p,j.x2,808,133);
            if(j.x2){
                // Keep the second slot visible when considering a duplicate
                // from the same wearer's other slot.
                const int other=1-cursor.slot;
                const int companion=list.worn[other];
                const string title=string(person.name)+"   /   Accessory "+to_string(other+1);
                label(host,strong26,76,852,trim(strong26,title,475),475,p.mist);
                const auto other_name=gear_name(companion);
                label(host,strong36,76,906,trim(strong36,other_name,475),475,companion>=0?gold:p.edge);
                if(companion>=0){
                    c.fill(574,832,1,86,p.edge,129);
                    description(body28,gear_names.detail(host,f.game,pack.gear[companion]),605,886,562,3,true);
                }
            }else{
                label(host,strong26,77,856,"Abilities removed",340,p.mist);
                label(host,strong26,467,856,"Abilities added",324,p.mist);
                label(host,strong26,839,856,"Empty slots",326,p.mist);
                label(host,strong36,77,911,to_string(pair.different[0]),260,pair.different[0]?0xffac9a:white);
                label(host,strong36,467,911,to_string(pair.different[1]),260,pair.different[1]?0x99f9dc:white);
                label(host,strong36,839,911,to_string(pair.empty[0])+"   to   "+to_string(pair.empty[1]),312,white);
                for(int x:{426,798})c.fill(x,830,1,89,p.edge,118);
            }
            return;
        }

        // Use the full width for the joined roster. A longer party stacks
        // names beneath the faces so reserves never fall off the right edge.
        field(c,p,j.x2,253,156);
        for(int i=0;i<list.size;++i){
            const auto b=list.face(i);
            const auto& m=f.party[list.people[i]];
            const bool on=list.people[i]==list.wearer;
            if(i&&!j.x2)c.fill(b.x,b.y+14,1,b.h-28,p.edge,108);
            if(j.x2&&!on)block(host,b.x,b.y,b.w,b.h-4);
            if(on){
                highlight(b);
                c.fill(b.x+3,b.y+b.h-5,b.w-6,2,gold);
                c.gem(b.x+b.w/2,b.y+b.h-5,9,5,gold);
            }
            const string role=!m.active?"Reserve":j.x2&&m.status&&*m.status?m.status:"Front line";
            if(b.w>=275){
                const int x=b.x+(b.w>400?b.w/2-120:74);
                portrait(m,x,b.y+76,55,on);
                const int room=b.x+b.w-x-84;
                const auto& face=Canvas::width(strong36,m.name)<=room?strong36:strong29;
                label(host,face,x+73,b.y+71,trim(face,m.name,room),room,on?gold:white);
                const auto& subtitle=Canvas::width(body28,role)<=room?body28:body24;
                label(host,subtitle,x+73,b.y+111,trim(subtitle,role,room),room,p.mist);
            }else {
                const int cx=b.x+b.w/2;
                portrait(m,cx,b.y+51,42,on);
                label(host,strong26,cx,b.y+121,trim(strong26,m.name,b.w-8),b.w-8,on?gold:white,Center);
                label(host,strong23,cx,b.y+146,trim(strong23,role,b.w-8),b.w-8,
                      m.active?p.mist:p.edge,Center);
            }
        }
        for(auto box:{Outfit::Box{43,419,502,378},Outfit::Box{556,419,641,378}}){
            if(j.x2)window(c,p,box.x,box.y,box.w,box.h);
            else {
                c.grad(box.x,box.y,box.w,box.h,0x393d63,0x191a39,206,230);
                c.hgrad(box.x,box.y,box.w,1,p.edge,p.mist,171,109);
                c.fill(box.x,box.y+box.h-1,box.w,1,ink,188);
            }
            c.fill(box.x+2,box.y+2,box.w-4,53,ink,126);
        }
        label(host,strong29,67,457,"Equipped",184,gold);
        label(host,strong29,523,457,trim(strong29,person.name,252),252,white,Right);
        for(int i=0;i<2;++i){
            const auto b=Outfit::slot(i);
            const bool on=i==cursor.slot;
            const auto kind=j.x2?bag::Kind::Accessory:i?bag::Kind::Armor:bag::Kind::Weapon;
            const string title=j.x2?"Accessory "+to_string(i+1):category(kind);
            const int index=list.worn[i];
            const auto name=gear_name(index);
            if(i&&!j.x2)rail(c,p,b.x+7,b.y,b.w-14);
            if(j.x2&&!on)block(host,b.x,b.y,b.w,b.h-4);
            if(on){highlight(b);pointer(j.x2,host,b.x+2,b.y+b.h/2,1);}
            symbol(c,b.x+60,b.y+65,kind,on?gold:p.edge);
            label(host,strong23,145,b.y+33,title,366,on?gold:p.mist);
            const auto& face=Canvas::width(strong32,name)<=380?strong32:strong26;
            label(host,face,145,b.y+74,trim(face,name,380),380,index<0?p.edge:white);
            if(index<0)continue;
            const auto& worn=pack.gear[index];
            if(j.x2){
                const auto text=gear_names.detail(host,f.game,worn);
                label(host,body24,145,b.y+109,trim(body24,text,376),376,p.mist);
            }else if(worn.slots<=4){
                for(int k=0;k<worn.slots;++k){
                    const int x=156+k*30;
                    c.ring(x,b.y+100,9,2,worn.abilities[k]?gold:p.edge);
                    if(worn.abilities[k])c.disc(x,b.y+100,5,gold);
                }
                if(!worn.slots)label(host,body24,145,b.y+109,"No ability slots",376,p.edge);
            }
        }
        rail(c,p,52,735,484);
        auto stat=[](uint32_t n,uint32_t cap){
            return cap&&n<=cap?to_string(n)+" / "+to_string(cap):"--";
        };
        for(int i=0;i<2;++i){
            const int x=i?310:61;
            if(!menu_labels::stats[j.x2][i].draw(c,menu,host,x,756,23))
                label(host,strong26,x,776,i?"MP":"HP",47,i?0xe4c1ff:0x99f9dc);
            const auto text=i?stat(person.mp,person.max_mp):stat(person.hp,person.max_hp);
            label(host,body24,i?525:283,776,trim(body24,text,166),166,white,Right);
        }
        c.fill(298,749,1,34,p.edge,128);

        if(alternatives){
            highlight(Outfit::compare);
            label(host,strong29,580,457,"Compare",234,gold);
            arrow(c,839,446,1,10,gold);
        }else label(host,strong29,580,457,j.x2?"Accessories":cursor.slot?"Armor":"Weapons",284,gold);
        for(int i=0;i<2;++i){
            const auto b=Outfit::filter(i);
            const bool on=bool(i)==cursor.bag_only;
            c.fill(b.x,b.y+6,1,b.h-12,p.edge,108);
            if(j.x2)block(host,b.x,b.y,b.w,b.h-4,on);
            else if(on){
                c.grad(b.x+1,b.y+1,b.w-2,b.h-2,p.dusk,p.bloom,135,225);
                c.fill(b.x+3,b.y+b.h-3,b.w-6,2,gold);
            }
            label(host,strong26,b.x+b.w/2,456,i?"In bag":"Owned",b.w-12,on?gold:p.mist,Center);
        }
        if(!list.count){
            label(host,strong32,877,625,cursor.bag_only?"No spare pieces":"No matching pieces",578,white,Center);
            label(host,body28,877,671,cursor.bag_only?"Select Owned to see worn gear.":"This slot is empty.",
                  578,p.mist,Center);
        }
        for(int i=0;i<list.visible();++i){
            const auto b=Outfit::row(i);
            const int index=list.choices[4*list.page()+i];
            const auto& g=pack.gear[index];
            const int cy=b.y+b.h/2;
            const bool focused=index==selected;
            if(j.x2&&!focused)block(host,b.x,b.y,b.w,b.h-4);
            else if(i&&!j.x2)rail(c,p,b.x+8,b.y,b.w-16);
            if(focused){highlight(b);pointer(j.x2,host,b.x+31,cy,1);}
            const auto name=gear_name(index);
            const auto& face=Canvas::width(strong32,name)<=317?strong32:strong26;
            label(host,face,622,cy+11,trim(face,name,317),317,focused?gold:white);
            if(const auto* wearer=actor(f,g.wearer)){
                portrait(*wearer,978,cy,28,false);
                label(host,strong26,1018,cy-4,trim(strong26,wearer->name,165),165,white);
                const auto line=j.x2?"Slot "+to_string(g.slot+1):string("Equipped");
                label(host,body24,1018,cy+25,line,165,p.mist);
            }else{
                const string amount=j.x2?"In bag   x "+to_string(g.quantity):"In bag";
                label(host,body28,1171,cy+10,amount,209,p.mist,Right);
            }
        }
    }else {
        const int first=cursor.page(j)*6;
        for(int r=0;r<cursor.rows(j);++r){
            const int i=first+r,y=261+r*89,cy=y+44;
            const bool chosen=i==selected;
            const auto& item=pack.items[i];
            if(!j.x2)field(c,p,false,y,87);
            else if(!chosen)block(host,44,y,1152,85);
            if(chosen){highlight({44,y,1152,89});pointer(j.x2,host,42,cy,1);}
            const auto name=item_name(i);
            const auto& face=Canvas::width(strong36,name)<=816?strong36:strong29;
            item_symbol(c,p,115,cy,item);
            label(host,face,175,cy+12,trim(face,name,816),816,chosen?gold:white);
            const int size=item.quantity>=100?20:25;
            const int width=digit_width(j.x2,item.quantity,size);
            if(j.x2){
                c.fill(1044,y+17,1,54,p.edge,87);
                label(host,body28,1071,cy+9,"x",29,p.mist);
            }else quantity_badge(c,1126,cy,chosen);
            const int right=j.x2?1162:1126+width/2;
            if(!digits(c,menu,host,j.x2,item.quantity,right,cy+size/2,size)){
                const auto& number=size==20?strong29:strong36;
                label(host,number,j.x2?1162:1126,cy+(size==20?10:12),to_string(item.quantity),
                      62,chosen?gold:white,j.x2?Right:Center);
            }
        }
    }

    if(j.x2)window(c,p,43,805,1154,136);
    else{
        c.grad(43,805,1154,136,ink,p.abyss,217,197);
        if(!overlay(menu,host,c.pixels.data(),W,H,{43,805,1154,136},Overlay::Strip))
            c.fill(43,805,1154,2,p.edge,179);
    }
    if(selected<0){
        label(host,strong29,76,851,"Equipment",500,gold);
        label(host,body31,76,904,"Choose another slot or party member to inspect their gear.",1080);
        return;
    }
    const auto* piece=gear?&pack.gear[selected]:nullptr;
    const int slots=piece&&!j.x2&&piece->slots<=4?piece->slots:0;
    const string title=gear?gear_name(selected):item_name(selected);
    string tag=to_string(selected+1)+" / "+to_string(total);
    if(piece){
        if(const auto* wearer=actor(f,piece->wearer)){
            tag="Equipped by "+string(wearer->name);
            if(j.x2)tag+="   /   Slot "+to_string(piece->slot+1);
        }else if(j.x2)tag="In bag   x "+to_string(piece->quantity);
        else tag="In bag   /   For "+string(f.party[list.wearer].name);
    }
    label(host,strong26,76,842,trim(strong26,title,628),628,gold);
    label(host,body24,1164,842,trim(body24,tag,445),445,p.mist,Right);
    if(slots){
        for(int k=0;k<slots;++k){
            const auto id=piece->abilities[k];
            const auto text=id?bag::ability(f.game,id):"Empty slot";
            const int left=80+(k%2)*545;
            const int baseline=slots<=2?901:883+(k/2)*37;
            c.ring(left+6,baseline-10,8,2,id?gold:p.edge);
            if(id)c.disc(left+6,baseline-10,4,gold);
            label(host,body28,left+34,baseline,trim(body28,text.empty()?"Unknown ability":text,473),
                  473,id?white:p.edge);
        }
        return;
    }
    description(body31,piece?gear_names.detail(host,f.game,*piece):gear_names.detail(host,f.game,pack.items[selected]),
                76,900,1080,2,true);
}
} // namespace spira::ui
