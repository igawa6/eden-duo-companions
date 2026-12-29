#include "view.h"
#include "menu_labels.h"

namespace spira::ui {
namespace {
using std::string;
using std::to_string;
struct ModeInfo { const char* name; const char* condition; };
// Keep the game's order stable during combat. The conditions describe
// qualifying events, not a prediction of turns or battles still needed.
constexpr ModeInfo types[] = {
    {"Warrior", "Damage an enemy"},
    {"Comrade", "An ally takes damage"},
    {"Stoic", "Take damage"},
    {"Healer", "Restore an ally's HP"},
    {"Tactician", "Inflict a status ailment"},
    {"Victim", "Suffer a status ailment"},
    {"Dancer", "Dodge an attack"},
    {"Avenger", "An ally falls in battle"},
    {"Slayer", "Defeat an enemy"},
    {"Hero", "Defeat a strong enemy"},
    {"Rook", "Block with Shell, Protect or Nul"},
    {"Victor", "Win a battle on the front line"},
    {"Coward", "Escape from battle"},
    {"Ally", "Take a turn"},
    {"Sufferer", "Take a turn with an ailment"},
    {"Daredevil", "Take a turn at low HP"},
    {"Loner", "Take a turn fighting alone"},
};
static_assert(std::size(types)==x::Progress::modes);
} // namespace

const char* drive_name(const x::Progress& v){
    return v.equipped()?types[v.drive].name:"--";
}

// Share the portrait and the silver value fields with Status. The lower
// two columns use field stats, never temporary battle boosts or estimates.
void View::growth(const Member& member,const Host* host){
    const auto& g=member.growth;
    const auto target=growth_table.target(host,g);
    const bool known=g.levels>=0, full=g.levels==99;
    const auto amount=[](bool ok,uint32_t value){return ok?status_amount(value):"--";};
    formation_strip(c,504,280,654,80,888,52);
    label(host,strong40,531,334,"Sphere Level",346,gold);
    label(host,strong54,1128,337,amount(known,g.levels),146,0x171932,Right,255,false);
    label(host,strong36,518,432,"AP to next",249,p.mist);
    label(host,strong46,1147,433,full?"MAX":amount(target!=0,target?target-g.carried:0),335,
          full?gold:white,Right);
    if(target||full){
        bar(c,517,461,632,16,full?1.f:float(g.carried)/target,full?gold:0x7ae8d7);
    }else rail(c,p,517,468,632);
    label(host,body34,518,540,"Current AP",231,p.edge);
    string carried=amount(known&&!full,g.carried);
    if(target)carried+=" / "+status_amount(target);
    label(host,strong36,1147,540,carried,388,white,Right);
    rail(c,p,507,579,650);
    label(host,strong36,518,642,"Total AP",211,gold);
    label(host,strong40,1147,642,amount(known,g.total),388,white,Right);

    constexpr const char* names[]={"Strength","Defense","Magic","Magic Def.",
                                   "Agility","Luck","Evasion","Accuracy"};
    for(int i=0;i<8;++i){
        const int x=43+(i/4)*583,y=699+(i%4)*59;
        formation_strip(c,x,y,571,56,x+344,42);
        c.gem(x+38,y+28,7,10,p.edge);
        c.gem(x+38,y+28,5,7,i<4?gold:p.hot);
        label(host,strong32,x+70,y+40,names[i],266,white);
        label(host,strong36,x+529,y+41,amount(g.stats[i]!=0,g.stats[i]),120,0x171932,Right,255,false);
    }
}

void View::modes(const Journal& j,const Member& m,const Host* host){
    const auto& g=m.growth;
    const bool known=g.equipped();
    int count=0;
    for(unsigned i=0;i<x::Progress::modes;i++)count+=g.has_mode(i);
    c.grad(43,257,1154,155,p.field,p.abyss,216,218);
    rail(c,p,43,257,1154);
    c.hgrad(45,259,260,151,0x9feaff,0x9feaff,68,0);
    row_portrait(m,46,411,76,host);
    label(host,strong46,223,321,m.name?m.name:"Party member",298);
    label(host,strong32,223,385,drive_name(g),289,gold);
    if(!menu_labels::overdrive.draw(c,menu,host,547,299,26))
        label(host,strong29,547,323,"Overdrive",220,gold);
    label(host,strong29,855,324,m.gauge>=0?to_string(m.gauge)+"%":"--",98,gold,Right);
    bar(c,546,360,309,12,std::max(0,m.gauge)*.01f,m.gauge==100?gold:0xfc944d);
    c.fill(896,285,1,102,p.edge,115);
    label(host,body31,1044,320,"Learned",234,p.edge,Center);
    label(host,strong40,1044,383,known?to_string(count)+" / "+to_string(x::Progress::modes):"--",234,white,Center);

    c.grad(43,420,1154,52,ink,p.abyss,222,173);
    label(host,strong29,105,456,"Mode",249,gold);
    label(host,strong29,394,456,"Condition",470,gold);
    label(host,strong29,1148,456,"To learn",220,gold,Right);
    const int start=PartyFocus::per_page*j.profile.mode_page;
    const int visible=std::min(PartyFocus::per_page,int(std::size(types))-start);
    for(int i=0;i<visible;++i){
        const int k=start+i;
        const int y=475+i*354/visible,h=475+(i+1)*354/visible-y-2;
        const int mid=y+h/2;
        const bool set=known&&g.drive==k, learned=known&&g.has_mode(k);
        const auto left=g.remaining[k];
        const auto value=set?"Active":learned?"Learned":!known||left==UINT16_MAX?"--":
                         !left?"Pending":status_amount(left);
        c.grad(43,y,1154,h,set?0x385883:0x303659,set?0x19294c:0x181c37,211,225);
        c.hgrad(43,y,1154,1,set?gold:p.mist,p.edge,set?179:82,19);
        if(set)pointer(false,host,72,mid,1,true);
        else if(learned)c.gem(72,mid,7,10,p.hot);
        label(host,strong32,105,mid+12,types[k].name,264,set?gold:white);
        label(host,body31,394,mid+12,types[k].condition,518,p.mist);
        label(host,strong32,1148,mid+12,value,211,set?gold:learned?p.hot:white,Right);
    }
    c.grad(43,838,1154,102,0x171932,ink,170,196);
    rail(c,p,43,838,1154);
    for(int i:{-1,1}){
        const int x=620+i*409;
        pointer(false,host,x+i*118,889,i,true);
        label(host,strong32,x,901,i<0?"Previous":"Next",215,white,Center);
        c.fill(620+i*241,861,1,56,p.edge,120);
    }
    label(host,strong32,620,901,"Modes   "+to_string(j.profile.mode_page+1)+" / "+
          to_string(PartyFocus::mode_pages),405,gold,Center);
}
} // namespace spira::ui
