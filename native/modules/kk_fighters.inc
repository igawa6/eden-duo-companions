// Who is who. The stories sold separately bring fighters, moves and names of their own. All of
// them have a record in the save (0x300 bytes each from slot 12 on), a class name such as
// AT_Character_cpl001_H_BP_C and rows in the game's text ("Cpl001H", "MSG_C001H_G_SKL201").
struct Nick { int source,w,h,px;char align;const char* fill;const char* fx; };
static constexpr Nick kNicks[]={
#include "kk_nicks_gen.inc"
};
// Digits and version letter of a fighter's class: "001H". Without a letter it is version A.
std::string FighterCode(const game::Mem& m,game::U actor){
    if(!game::Mem::Heap(actor))return {};
    const auto n=m.ObjName(m.P(actor+16));
    auto p=n.find("cpl");
    if(p==std::string::npos||n.size()<p+6)return {};
    for(size_t i=p+3;i<p+6;++i)if(n[i]<'0'||n[i]>'9')return {};
    size_t q=p+6;if(q<n.size()&&n[q]=='_')++q;
    const bool letter=q<n.size()&&n[q]>='A'&&n[q]<='Z'&&(q+1==n.size()||n[q+1]=='_');
    return n.substr(p+3,3)+(letter?n[q]:'A');
}
// The game's party list only has type numbers.
const char* RosterCode(unsigned type){
    switch(type){
        case 112:return "028C";case 120:return "027A";case 163:return "001D";case 198:return "001E";
        case 208:return "001G";case 210:return "076B";case 211:return "108A";
        case 237:return "001H";case 240:return "003F";case 244:return "076C";case 246:return "108B";
        default:return "";
    }
}
// A fighter's name in the game's text, "" until that has been read. The rows tell versions apart
// ("Trunks (Future)"); the game's own HUD does not.
std::string FighterName(Instance& s,const std::string& code){
    if(code.size()!=4)return {};
    if(auto it=s.fighterName.find(code);it!=s.fighterName.end())return it->second;
    std::unique_lock<std::mutex> lock(s.mu,std::try_to_lock);
    if(!lock||!s.opened||!s.lib.TextReady())return {};   // never read that big table on the game's tick
    std::string name;
    for(auto& r:{"Cpl"+code,"Cpl"+code.substr(0,3)+"A"})if(name.empty())name=s.lib.Text(r);
    if(auto p=name.find(" (");p!=std::string::npos&&p)name.resize(p);
    return s.fighterName[code]=name;
}
// An FName with its number. A name never changes, and each lookup is several reads of the game's memory.
const std::string& SkillId(Instance& s,const game::Mem& m,game::U pair){
    static const std::string none;
    if(auto it=s.skillId.find(pair);it!=s.skillId.end())return it->second;
    std::string id=m.Name(uint32_t(pair));
    if(id.empty())return none;
    if(pair>>32)id+="_"+std::to_string((pair>>32)-1);
    if(s.skillId.size()>600)s.skillId.clear();
    return s.skillId[pair]=id;
}
// Text row with the name of any skill in the game's table, by its full FName.
std::string LiveSkillRow(Instance& s,const game::Mem& m,game::U key){
    if(auto it=s.skillRow.find(key);it!=s.skillRow.end())return it->second;
    auto at=s.costs.find(key);
    if(at==s.costs.end())return {};
    auto row=PaletteString(m,at->second+0x28);
    std::unique_lock<std::mutex> lock(s.mu,std::try_to_lock);
    if(!lock||!s.opened||!s.lib.TextReady())return {};   // never read that big table on the game's tick
    if(row.empty()||s.lib.Text(row).empty())row="-";
    return s.skillRow[key]=row;
}
// The record a fighter plays with, straight from its status (+0x388): right for every model, also the
// ones that only appear in one part of the story (Gohan between two sagas). -1 without one in this save.
int RecordSlot(const game::Mem& m,game::U records,game::U actor){
    using U=game::U;
    const U part=m.P(actor+0x7e8);
    if(!game::Mem::Heap(part)||m.P(part+0xb8)!=actor)return -1;
    const U stats=m.P(part+0xc8),at=game::Mem::Heap(stats)?m.P(stats+0x388):0,first=records+0x100;
    if(at<first||(at-first)%0x300)return -1;
    const U slot=(at-first)/0x300;
    return slot<40&&m.D(at+0x2c0)>0&&m.D(at+0x2c0)<=999?int(slot):-1;
}
// The save record of the leader (0) or a support, -1 when unknown.
int FighterSlot(Instance& s,const game::Mem& m,game::U records,int who){
    using U=game::U;
    static constexpr const char* keys[]={"fight.hero","fight.ally0","fight.ally1"};
    const U actor=U(I(m.h,keys[who]));
    if(!game::Mem::Heap(records)||!game::Mem::Heap(actor))return -1;
    const unsigned type=m.D(actor+0x658);
    const int record=RecordSlot(m,records,actor);
    switch(type){
        case 1: case 2: return 0;
        case 3: case 4: case 5: case 6: case 7: return 1;
        case 8: case 9: case 10: return 2;
        case 21:return 3; case 22:return 4; case 23:return 5; case 24:return 6;
        case 25:return 7; case 42:return 8; case 43:return 9; case 47:return 10; case 52:return 11;
    }
    if(record>=0)return record;
    auto& f=s.fighter[who];
    if(f.actor==actor&&f.type==type&&f.save==records&&s.ticks-f.at<120)return f.slot;
    f={actor,records,type,s.ticks,-1};
    const auto code=FighterCode(m,actor);
    if(code.empty())return -1;
    // Fused fighters: Gotenks and Vegito.
    if(code.compare(0,3,"042")==0)return f.slot=12;
    if(code.compare(0,3,"043")==0)return f.slot=13;
    // Every other record holds moves of its own fighter: C001H_... belongs to cpl001_H.
    // A training ground can put in another model of the same fighter: cpl003_G plays with the record of
    // C003F_... So the closest earlier version counts when none matches.
    int loose=-1,count=0,close=-1;char letter=0;
    for(int slot=14;slot<40;++slot){
        std::string id;
        for(int j=0;j<4&&id.empty();++j)if(U pair=m.P(records+0x100+U(slot)*0x300+U(8*j)))id=m.Name(uint32_t(pair));
        if(id.size()<5||id[0]!='C')continue;
        if(id.compare(1,4,code)==0)return f.slot=slot;
        if(id.compare(1,3,code,0,3)==0){
            loose=slot;++count;
            if(id[4]<code[3]&&id[4]>letter){letter=id[4];close=slot;}
        }
    }
    return f.slot=close>=0?close:count==1?loose:-1;
}
// Every name on the lower screen, in each size it is used.
void Nicks(Instance& s,const game::Mem& m){
    static constexpr const char* usual[]={"","Piccolo","Goku","Gohan","Gohan","Vegeta","Krillin","Yamcha","Trunks","Tien","Goten","Android 18","Chiaotzu","Gohan","Kid Trunks"};
    static constexpr const char* keys[]={"fight.hero","fight.ally0","fight.ally1"};
    const auto* h=m.h;
    game::U actor[3]{};
    for(int i=0;i<3;++i){actor[i]=game::U(I(h,keys[i]));if(!game::Mem::Heap(actor[i])||(i&&actor[i]==actor[0]))actor[i]=0;}
    const int chosen=Chosen(h);
    const auto& r=s.route;
    auto name=[&](int source)->std::string{
        int who=source<3?source:source==3?(chosen>=1&&chosen<=2&&actor[chosen]?chosen:0):source==4?(chosen&&actor[chosen]?chosen:0):-1;
        unsigned type=0;std::string code;
        if(who>=0){
            if(!actor[who])return who?"":"Player";
            type=m.D(actor[who]+0x658);
            if(OpenMenu::portrait(type)<=0){
                if(auto it=s.typeCode.find(type);it!=s.typeCode.end())code=it->second;
                else if(code=FighterCode(m,actor[who]);code.size()==4)s.typeCode[type]=code;
            }
        }else{
            const int row=r.step!=5?-1:source==17?r.choice:r.rowIndex(source-5);
            if(row<0||row>=r.count)return {};
            type=unsigned(r.roster[size_t(row)]);
            auto seen=s.typeCode.find(type);
            code=seen!=s.typeCode.end()?seen->second:RosterCode(type);
        }
        const int p=OpenMenu::portrait(type);
        if(p>0&&p<15)return usual[p];
        auto known=FighterName(s,code);
        return known.empty()?"Fighter":known;
    };
    std::string names[18];
    for(int i=0;i<18;++i)names[i]=name(i);
    if(auto& rec=s.recap;rec.show){   // the winners keep their names while the Victory page is up
        for(int i=0;i<3;++i){if(!rec.held)rec.nick[i]=names[i];else names[i]=rec.nick[i];}
        if(rec.team[1].slot<0)names[1]=names[2];
    }
    for(size_t i=0;i<std::size(kNicks);++i){
        auto& n=kNicks[i];auto& word=names[n.source];
        PubT(h,"kk.nk"+std::to_string(i),word.empty()?"":Text(n.w,n.h,n.px,n.align,n.fill,n.fx,word));
    }
}
