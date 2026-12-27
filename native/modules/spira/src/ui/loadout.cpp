#include "loadout.h"
#include "loadout/labels.h"
#include "overlay.h"
#include "view.h"
#include <algorithm>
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
} // namespace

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
    return section==2&&j.active()&&book.current.count&&book.latest.count;
}
const BattleReport* Loadout::report(const Journal& j) const {
    if(section!=2||!j.active())return nullptr;
    const auto& book=j.reports[j.x2];
    if(book.current.count&&(!latest||!book.latest.count))return &book.current;
    return book.latest.count?&book.latest:nullptr;
}
int Loadout::selected(const Journal& j) const {
    if(section==1)return outfit(j).selected();
    const int count=j.active()?entries(j.frame,section):-1;
    return count>0?std::clamp(selection[section],0,count-1):-1;
}
int Loadout::pages(const Journal& j) const {
    if(section==1)return outfit(j).pages();
    if(const auto* fight=report(j))return (fight->count+2)/3;
    const int count=j.active()?entries(j.frame,section):-1;
    return std::max(1,(count+5)/6);
}
int Loadout::page(const Journal& j) const {
    if(section==1)return outfit(j).page();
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
        section=v;
        return true;
    }
    if(!std::strcmp(what,"fight") && (v==0||v==1) && can_switch(j)){
        latest=v==1;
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
        if(x->revision!=y->revision || left.can_switch(a)!=right.can_switch(b) ||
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
        if(left.slot!=right.slot||left.bag_only!=right.bag_only||
           u.size!=v.size||u.wearer!=v.wearer||u.focus!=v.focus||u.count!=v.count)return true;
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
        if(j.x2)panel(c,p,x,165,256,72,chosen,true);
        else {
            if(chosen){
                if(!overlay(menu,host,c.pixels.data(),W,H,{x,162,256,78},Overlay::Stat))
                    c.hgrad(x,163,256,75,0x46397f,0x506296,178,206);
                c.hgrad(x+13,237,115,2,p.edge,gold,17,235);
                c.hgrad(x+128,237,115,2,gold,p.edge,235,17);
            }
            if(i)c.fill(x-4,175,1,51,p.edge,108);
        }
        label(host,strong32,x+128,213,tabs[i],224,chosen?gold:white,Center);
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
        const bool other=f.game!=Game::Unknown&&f.count>0&&!j.active();
        const char* title=!j.active()?"Waiting for the party":
            total<0?(gear?"Equipment unavailable":"Items unavailable"):
                    (gear?"No equipment to inspect":"No items");
        const char* note=other?(j.x2?"Select X to see the current party.":"Select X-2 to see the current party."):
            !j.active()?"Load a saved game to see the party's belongings.":
            total<0?"This list will appear when the game provides a complete reading.":
            gear?"Select a party member when their slots appear.":"Items will appear here as you collect them.";
        emblem(c,620,424,47,gear?3:section==2?0:2,gold);
        label(host,display47,620,534,title,1062,white,Center);
        label(host,body31,620,608,note,1062,p.mist,Center);
        return;
    }

    const int selected=gear?list.selected():cursor.selected(j);
    auto highlight=[&](Outfit::Box b){
        if(!j.x2&&overlay(menu,host,c.pixels.data(),W,H,{b.x,b.y+2,b.w,b.h-6},Overlay::Stat))return;
        c.hgrad(b.x,b.y+2,b.w,b.h-6,j.x2?0xc12977:0x453985,p.dusk,177,71);
        c.grad(b.x,b.y+2,b.w,39,p.edge,p.edge,69,0);
        for(int y:{b.y+1,b.y+b.h-4})c.hgrad(b.x,y,b.w,1,gold,p.mist,231,53);
    };
    auto gear_name=[&](int i){
        if(i<0)return string("Empty");
        const auto& g=pack.gear[i];
        auto name=gear_names.name(host,f.game,g);
        return name.empty()?string(category(g.kind))+" "+to_string(i+1):name;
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

        // Use the full width for the joined roster. A longer party stacks
        // names beneath the faces so reserves never fall off the right edge.
        field(c,p,j.x2,253,156);
        for(int i=0;i<list.size;++i){
            const auto b=list.face(i);
            const auto& m=f.party[list.people[i]];
            const bool on=list.people[i]==list.wearer;
            if(i)c.fill(b.x,b.y+14,1,b.h-28,p.edge,108);
            if(on){
                highlight(b);
                c.fill(b.x+3,b.y+b.h-4,b.w-6,2,gold);
                c.gem(b.x+b.w/2,b.y+b.h-4,9,5,gold);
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
            if(i)rail(c,p,b.x+7,b.y,b.w-14);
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
        label(host,strong26,66,776,"HP",47,0x99f9dc);
        label(host,body24,283,776,stat(person.hp,person.max_hp),168,white,Right);
        c.fill(298,749,1,34,p.edge,128);
        label(host,strong26,315,776,"MP",47,0xe4c1ff);
        label(host,body24,525,776,stat(person.mp,person.max_mp),160,white,Right);

        label(host,strong29,580,457,j.x2?"Accessories":cursor.slot?"Armor":"Weapons",284,gold);
        for(int i=0;i<2;++i){
            const auto b=Outfit::filter(i);
            const bool on=bool(i)==cursor.bag_only;
            c.fill(b.x,b.y+6,1,b.h-12,p.edge,108);
            if(on){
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
            if(i)rail(c,p,b.x+8,b.y,b.w-16);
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
        if(j.x2)field(c,p,true,261,532);
        for(int r=0;r<cursor.rows(j);++r){
            const int i=first+r,y=261+r*89,cy=y+44;
            const bool chosen=i==selected;
            if(!j.x2)field(c,p,false,y,87);
            else if(r)rail(c,p,65,y,1112);
            if(chosen){highlight({44,y,1152,89});pointer(j.x2,host,42,cy,1);}
            auto name=bag::name(f.game,pack.items[i]);
            if(name.empty())name="Item "+to_string(i+1);
            const auto& face=Canvas::width(strong36,name)<=816?strong36:strong29;
            label(host,strong26,105,cy+9,(i<9?"0":"")+to_string(i+1),70,chosen?gold:p.edge,Center);
            c.fill(158,y+17,1,55,p.edge,94);
            label(host,face,191,cy+12,trim(face,name,816),816,chosen?gold:white);
            c.fill(1053,y+19,1,51,p.edge,85);
            label(host,body28,1075,cy+9,"x",27,p.mist);
            label(host,strong36,1165,cy+12,to_string(pack.items[i].quantity),66,chosen?gold:white,Right);
        }
    }

    c.grad(43,805,1154,136,ink,p.abyss,217,197);
    if(j.x2||!overlay(menu,host,c.pixels.data(),W,H,{43,805,1154,136},Overlay::Strip))
        c.fill(43,805,1154,2,p.edge,179);
    if(selected<0){
        label(host,strong29,76,851,"Equipment",500,gold);
        label(host,body31,76,904,"Choose another slot or party member to inspect their gear.",1080);
        return;
    }
    const auto& piece=pack.gear[selected];
    const int slots=gear&&!j.x2&&piece.slots<=4?piece.slots:0;
    const string title=gear?gear_name(selected):"Item";
    string tag=to_string(selected+1)+" / "+to_string(total);
    if(gear){
        if(const auto* wearer=actor(f,piece.wearer)){
            tag="Equipped by "+string(wearer->name);
            if(j.x2)tag+="   /   Slot "+to_string(piece.slot+1);
        }else if(j.x2)tag="In bag   x "+to_string(piece.quantity);
        else tag="In bag   /   For "+string(f.party[list.wearer].name);
    }
    label(host,strong26,76,842,trim(strong26,title,628),628,gold);
    label(host,body24,1164,842,trim(body24,tag,445),445,p.mist,Right);
    if(slots){
        for(int k=0;k<slots;++k){
            const auto id=piece.abilities[k];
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
    auto note=gear?gear_names.detail(host,f.game,piece):gear_names.detail(host,f.game,pack.items[selected]);
    if(note.empty())note="No description available.";
    size_t cut=note.size();
    const auto fits=[&](const string& part){
        return Canvas::width(body31,part)<=1080&&font.measure(host,j.x2,part,22)<=1080;
    };
    while(cut&&!fits(note.substr(0,cut))){
        const auto space=note.rfind(' ',cut-1);
        if(space==string::npos){cut=note.size();break;}
        cut=space;
    }
    const bool split=cut>0&&cut<note.size();
    label(host,body31,76,split?883:900,trim(body31,split?note.substr(0,cut):note,1080),1080);
    if(split)label(host,body31,76,920,trim(body31,note.substr(cut+1),1080),1080);
}
} // namespace spira::ui
