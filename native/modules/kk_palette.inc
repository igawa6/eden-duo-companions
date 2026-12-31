// v1.70 localized labels, menu destinations, and equipment sampling.
template<unsigned Limit=96>
std::string PaletteString(const game::Mem& m, game::U field) {
    const auto data = m.P(field);
    const auto count = m.D(field+8);
    if (!game::Mem::Heap(data) || count < 2 || count > Limit || count > m.D(field+12)) return {};
    uint16_t buf[Limit]{};
    if (!m.h->read_memory(m.h->userdata, data, buf, count*2) || buf[count-1]) return {};
    std::string out;
    for (unsigned i = 0; i+1 < count; ++i) {
        unsigned c = buf[i];
        if(Limit>96 && (c==10 || c==13))c=32;
        if (c < 32 || (c >= 0xd800 && c <= 0xdfff)) return {};
        if (c < 128) out += char(c);
        else {
            if (c >= 2048) { out += char(224|(c>>12)); out += char(128|((c>>6)&63)); }
            else out += char(192|(c>>6));
            out += char(128|(c&63));
        }
    }
    return out;
}

// The portrait the game's own HUD shows, with the current outfit and form.
// The gauge of the game's HUD follows a little later, and stops short of zero when an enemy falls.
// Actor +0x7e8 (its status component) +0xc8: +0x28 maximum (double), +0x38c current (float).
double FoeHealth(const game::Mem& m,game::U target,double top){
    auto part=game::Mem::Heap(target)?m.P(target+0x7e8):0;
    auto stats=game::Mem::Heap(part)?m.P(part+0xc8):0;
    double most=0;float now=-1;
    if(!game::Mem::Heap(stats)||!m.Read(stats+0x28,most)||!m.Read(stats+0x38c,now)||!(top>0)||!(std::abs(most-top)<=1)||!(now>=0&&now<=top+1))return -1;
    return now;
}
std::string FighterCode(const game::Mem& m,game::U actor);
// F_ is the large leader picture, D_ the same face for lists.
void Faces(Instance& s,const game::Mem& m,int chosen){
    using U=game::U;
    const auto* h=m.h;
    if(auto p=h->get_text?h->get_text(h->userdata,"__page"):nullptr;p&&!std::strcmp(p,"victory"))chosen=0;   // the winner is the leader
    auto step=[&](U a,U off){return game::Mem::Heap(a)?m.P(a+off):U(0);};
    auto name=[&](U o){return game::Mem::Heap(o)?m.ObjName(o):std::string{};};
    U pc=step(step(step(step(U(I(h,"ue.world")),0x170),0x38),0),0x30);
    U hud=step(step(step(pc,0x2c0),0x498),0x3c8);
    const char* actors[]={"fight.hero","fight.ally0","fight.ally1"};
    static constexpr const char* stems[]={"","Pcl00","Gok00","Ghn00","Ghn01","Vgt00","Krr00","Ymc00","Trk00","Tsh00","Gtn00","A1800","Coz00","Ghn14","Trk01"};
    for(int i=0;i<3;++i){
        U pawn=U(I(h,actors[i]));
        unsigned id=game::Mem::Heap(pawn)?m.D(pawn+0x658):0;
        if(id!=s.faceId[i]){s.faceId[i]=id;s.face[i].clear();}
        std::string t=!i?name(step(step(step(step(hud,0x7d0),0x150),0xc8),0x10)):
            name(step(step(step(hud,i==1?0x438:0x440),0x608),0x150));
        bool valid=id&&t.size()==13&&(t[0]=='F'||t[0]=='D')&&t[1]=='_'&&t[7]=='_'&&t[10]=='_'&&t.compare(2,3,"Npa")&&t.compare(2,3,"Dmy");
        if(valid){t[0]='D';if(t!=s.face[i]){std::unique_lock<std::mutex> lock(s.mu,std::try_to_lock);if(lock&&s.lib.Has(t))s.face[i]=t;}}
        int base=OpenMenu::portrait(id);
        std::string show=!s.face[i].empty()?s.face[i]:base>0&&base<15?"D_"+std::string(stems[base])+"_00_00":"Icon_Spo";
        const std::string big=show;show="module:kk:p:128:"+show;
        PubT(h,"kk.face"+std::to_string(i),show);
        if(!i)PubT(h,"kk.faceBig","module:kk:p:319:"+big);
        if(auto& r=s.recap;r.show){   // large and small on the Victory page, a single support in the second place
            // As they were when it opened: the story can go on with somebody else.
            if(r.face[i].empty()||(!r.held&&id))r.face[i]=big;
            if(r.team[i].slot>=0)PubT(h,"kk.vf"+std::to_string(i==2&&r.team[1].slot<0?1:i),"module:kk:p:"+std::string(i?"196":"288")+":"+r.face[i]);
        }
        if(i==(U(I(h,!chosen?"fight.hero":chosen==1?"fight.ally0":"fight.ally1"))?chosen:0)){
            PubT(h,"kk.faceP",show);
            const auto code=game::Mem::Heap(pawn)?FighterCode(m,pawn):"";
            std::string figure;
            if(figure.empty()&&big.size()==13&&big[1]=='_'){
                static std::map<std::string,std::string> known;   // Has() needs the lock: ask once per picture
                auto it=known.find(big);
                if(it==known.end()){
                    std::unique_lock<std::mutex> lock(s.mu,std::try_to_lock);
                    if(lock&&s.opened){
                        std::string pick=big;
                        for(auto t:{"Ev"+big.substr(1),"Ev"+big.substr(1,10)+"00","Ev"+big.substr(1,7)+"00_00"})if(s.lib.Has(t)){pick=t;break;}
                        it=known.emplace(big,pick).first;
                    }
                }
                if(it!=known.end())figure=it->second;
            }
            PubT(h,"kk.hero",figure.empty()?"":"module:kk:x:"+figure+":=620,620");
        }
        if(i==Chosen(h))PubT(h,"kk.faceO",show);
    }
}

// How many skills each of the three can learn right now: the sum on the Characters tab, then on the
// portraits and on the Skill Tree button of the fighter shown. The same test as the Upgrades list, but
// the cheap parts come first: this runs on every page. One fighter at a time, each every two seconds.
void SkillAlert(Instance& s,const game::Mem& m,game::U save,const int (&actors)[3],int chosen){
    using namespace progress;
    auto& al=s.alerts;const auto* h=m.h;
    if(save!=al.save){al.save=save;al.age=0;for(int i=0;i<3;++i)al.actor[i]=-1;}
    for(int i=0;i<3;++i)if(actors[i]!=al.actor[i]){al.actor[i]=actors[i];al.skills[i]=0;al.due[i]=true;}
    if(s.purchase.feedback==149)for(auto& d:al.due)d=true;      // the orbs are shared
    // A story break or a cutscene locks the tree. A number then promises something that cannot be done.
    const bool can=FieldReady(m,save);
    if(can){if(al.closed>=45)for(auto& d:al.due)d=true;al.closed=0;}
    else if(I(h,"pc.top")<=0&&al.closed<45)++al.closed;
    if(++al.age>=120)al.age=0;
    if(al.age%40==0)al.due[al.age/40]=true;
    for(int i=0;i<3;++i)if(!HasTree(actors[i])||s.purchase.blocked)al.skills[i]=0;
    if(can&&!s.purchase.blocked)for(int i=0;i<3;++i)if(al.due[i]){  // keeps the last count in menus and fights
        al.due[i]=false;
        const int actor=actors[i];int count=0;
        if(HasTree(actor)&&(!i||actor!=actors[0])){
            U base=save+0x100+U(actor)*0x300;
            const unsigned level=m.D(base+0x2c0);unsigned wallet[6]{};
            if(level&&level<=999&&m.Read(OrbsAt(save,Purse(s.story.story)),wallet)){
                auto open=Names(m,base+0xf0),owned=Names(m,base+0x100);
                for(auto& n:nodes)if(n.actor==actor&&level>=unsigned(n.need)){
                    bool rich=true;
                    for(int j=0;j<6;++j)rich&=wallet[j]>=unsigned(n.cost[j]);
                    if(!rich||std::find(open.begin(),open.end(),n.id)==open.end()||std::find(owned.begin(),owned.end(),n.id)!=owned.end())continue;
                    TreePurchase::Quote q;
                    count+=QuoteSkill(s,m,save,n,q);
                }
            }
        }
        al.skills[i]=count;
        break;                                                  // one in a tick
    }
    auto show=[&](const char* k,int n){
        if(al.closed>=45)n=0;
        PubI(h,k,n);
        PubT(h,(std::string(k)+"N").c_str(),n?Text(50,48,n>9?24:28,'c',"FFFFFF","-",std::to_string(std::min(n,99))):"");
    };
    show("kk.skills",al.skills[0]+al.skills[1]+al.skills[2]);
    show("kk.skillsP",al.skills[chosen>=0&&chosen<3?chosen:0]);
    show("kk.skills0",al.skills[0]);show("kk.skills1",al.skills[1]);show("kk.skills2",al.skills[2]);
}

// The party screen keeps a map of fighter id to picture (Ev_Ghn14_00_00) for everyone
// in its list. D_ is the same fighter, version and outfit as a face.
void RosterFaces(Instance& s,const game::Mem& m,const OpenMenu& r){
    using U=game::U;
    constexpr U kPictures=0x430;
    const auto* h=m.h;
    struct Entry { unsigned id,pad;U texture;int next,hash; };
    static_assert(sizeof(Entry)==24);
    bool missing=false;
    for(int i=0;i<r.count;++i){unsigned id=unsigned(r.roster[i]);if(id&&!s.rosterFace.count(id))missing=true;}
    if(missing&&s.ticks%6==0){
        U rows=m.P(r.widget+kPictures);int n=int(m.D(r.widget+kPictures+8));
        std::array<Entry,32> table{};
        if(game::Mem::Heap(rows)&&n>0&&n<=int(table.size())&&h->read_memory(h->userdata,rows,table.data(),size_t(n)*sizeof(Entry))){
            for(int i=0;i<n;++i){
                auto& e=table[size_t(i)];
                if(!e.id||e.id>400||s.rosterFace.count(e.id)||!game::Mem::Heap(e.texture))continue;
                auto t=m.ObjName(e.texture);
                if(t.size()!=14||t.compare(0,3,"Ev_")||t[8]!='_'||t[11]!='_')continue;
                t="D_"+t.substr(3);
                std::unique_lock<std::mutex> lock(s.mu,std::try_to_lock);
                if(lock&&s.lib.Has(t))s.rosterFace[e.id]=t;
            }
        }
    }
    static constexpr const char* stems[]={"","Pcl00","Gok00","Ghn00","Ghn01","Vgt00","Krr00","Ymc00","Trk00","Tsh00","Gtn00","A1800","Coz00","Ghn14","Trk01"};
    auto face=[&](int row){
        unsigned id=row>=0&&row<r.count?unsigned(r.roster[row]):0;
        if(auto f=s.rosterFace.find(id);f!=s.rosterFace.end())return f->second;
        int base=OpenMenu::portrait(id);
        return (base>0&&base<15?"D_"+std::string(stems[base])+"_00_00":std::string("Icon_Spo"));
    };
    for(int i=0;i<12;++i)PubT(h,"kk.pf"+std::to_string(i),"module:kk:p:114:"+face(r.rowIndex(i)));
    PubT(h,"kk.pfC","module:kk:p:231:"+face(r.choice));
}

std::string Grouped(uint64_t n){
    auto t=std::to_string(n);
    for(int i=int(t.size())-3;i>0;i-=3)t.insert(size_t(i),",");
    return t;
}
// Figures as text in the game's font. The host's own number widget only has a pixel font.
// Live battle gauges keep it: they change every few frames.
void Numbers(Instance& s,const game::Mem& m,game::U save,int lead,int chosen,int ally0,int ally1){
    using U=game::U;
    const auto* h=m.h;
    {
        const bool ok=game::Mem::Heap(save);
        auto field=[&](int slot,unsigned off){return ok&&slot>=0?int64_t(m.D(save+0x100+U(slot)*0x300+off)):0;};
        PubI(h,"kk.lvLead",field(lead,0x2c0));PubI(h,"kk.lvPick",field(chosen,0x2c0));
        PubI(h,"kk.hpAlly0",field(ally0,0x2d0));PubI(h,"kk.hpAlly1",field(ally1,0x2d0));
        if(!ok)return;
    }
    auto rec=[&](int slot){return save+0x100+U(slot)*0x300;};
    auto put=[&](const std::string& k,int w,int ht,int px,char align,const char* col,const std::string& v){PubT(h,"kk.n."+k,Text(w,ht,px,align,col,"-",v));};
    PubT(h,"kk.n.lv",Text(230,46,29,'l',"3F1505","-",chosen>=0&&m.D(rec(chosen)+0x2c0)>0&&m.D(rec(chosen)+0x2c0)<1000?"Level "+std::to_string(m.D(rec(chosen)+0x2c0)):""));
    // HP of each fighter in the field from its own status: +0x28 maximum, +0x38c current.
    auto life=[&](int who,double& now,double& top){
        static constexpr const char* keys[]={"fight.hero","fight.ally0","fight.ally1"};
        const U actor=U(I(h,keys[who]));const U part=game::Mem::Heap(actor)?m.P(actor+0x7e8):0,stats=game::Mem::Heap(part)?m.P(part+0xc8):0;
        float v=-1;now=top=0;
        if(!game::Mem::Heap(stats)||!m.Read(stats+0x28,top)||!m.Read(stats+0x38c,v)||!(top>0&&top<4e9)||!(v>=0&&v<=top*1.01)){now=top=0;return;}
        now=v;
    };
    {
        const int pick=Chosen(h),who=(pick==1&&ally0>=0)||(pick==2&&ally1>=0)?pick:0;
        double v=0,top=0,ki=0,most=0;
        if(!who){v=F(h,"fight.hp");top=F(h,"fight.hpMax");ki=F(h,"fight.ki");most=F(h,"fight.kiMax");}else{life(who,v,top);v=std::min(top,double(m.D(rec(who==1?ally0:ally1)+0x2d0)));}   // their status has no current HP, the save record does
        auto ok=[](double a,double b){return std::isfinite(a)&&std::isfinite(b)&&a>=0&&b>0&&b<4e9;};
        const bool a=ok(v,top),b=ok(ki,most);
        PubI(h,"kk.pHp",a?std::llround(v):0);PubI(h,"kk.pTop",a?std::llround(top):0);
        PubI(h,"kk.pKi",b?std::llround(ki):0);PubI(h,"kk.pKiTop",b?std::llround(most):0);
        put("phLine",420,34,23,'r',"D6FF9E",!a?"":Grouped(uint64_t(std::ceil(v)))+" / "+Grouped(uint64_t(top)));
        put("pkLine",420,34,23,'r',"A9E9FF",b?Grouped(uint64_t(std::ceil(ki)))+" / "+Grouped(uint64_t(most)):"");
    }
    for(int i=0;i<2;++i){
        int slot=i?ally1:ally0;unsigned v=slot<0?0:m.D(rec(slot)+0x2d0);
        put("al"+std::to_string(i),250,40,27,'l',"D6FF9E",slot>=0&&v<100000000?"HP "+Grouped(v):"");
    }
    if(chosen>=0){
        put("exp",420,60,32,'r',"FFF2CD",Grouped(m.P(rec(chosen)+0x2c8)));
        put("learned",420,60,32,'r',"FFF2CD",Grouped(m.D(rec(chosen)+0x108)));
        static constexpr std::pair<const char*,int> stats[]={{"hpUp",0x2e0},{"kiUp",0x2e4},{"atk",0x2e8},{"def",0x2ec},{"range",0x2f0},{"guard",0x2f4}};
        for(auto& [k,off]:stats)put(k,190,76,32,'r',"FFFFFF","+"+Grouped(m.D(rec(chosen)+U(off))));
    }
    for(int i=0;i<6;++i)put("orb"+std::to_string(i),210,80,42,'l',"FFFFFF",Grouped(m.D(OrbsAt(save,Purse(s.story.story))+U(i)*4)));
    // Enemy HP changes many times a second: one cell per digit, so only a dozen
    // images are ever drawn and cached.
    {
        double v=s.foeHealth==0?0:F(h,"fight.enemy"),top=F(h,"fight.enemyMax");std::string t;
        if(std::isfinite(v)&&std::isfinite(top)&&v>=0&&v<=top&&top>0){
            // Nine digits twice do not fit (Beerus has 352 million): millions with one decimal.
            auto shown=[&](double n){
                if(top<1e8)return std::to_string(int(std::ceil(n)));
                char b[24];std::snprintf(b,sizeof b,"%.1fM",std::ceil(n/1e5)/10);return std::string(b);
            };
            if(top<1e10)t="HP "+shown(v)+" / "+shown(top);
        }
        for(int i=0;i<22;++i){
            char c=i<int(t.size())?t[t.size()-1-size_t(i)]:' ';
            PubT(h,"kk.eh"+std::to_string(i),c==' '?"":Text(34,54,33,'c',"FFF9EA","o1d0b04",std::string(1,c)));
        }
    }
    for(int i=0;i<6;++i)put("mi"+std::to_string(i),96,60,32,'r',"FFF2CD",Grouped(uint64_t(std::max<long long>(0,I(h,("menu.item"+std::to_string(i)).c_str())))));
    {
        // Taps wait while the camera flies to the enemies (kk.intro), and are tried again until the attack
        // has cost Ki (kk.took).
        // "BATTLE!" and a transformation of the game's own follow the flight, up to 2.3 seconds in which
        // no button counts. The first press comes 1.5 seconds in, two more 0.7 seconds apart.
        if(s.story.encounter){if(s.introTicks<300)++s.introTicks;s.introTail=s.introTicks<300?90:0;}
        else{s.introTicks=0;if(s.introTail)--s.introTail;}
        const bool intro=s.introTail>0;
        PubI(h,"kk.intro",intro);
        const int cmd=int(I(h,"@flag:cmd.battle"));const double ki=F(h,"fight.ki",0);
        if(!cmd||cmd>s.lastCmd||cmd/100!=s.lastCmd/100||intro)s.tapKi=ki;
        s.tapKi=std::max(s.tapKi,ki);s.lastCmd=cmd;
        PubI(h,"kk.took",cmd>=100&&cmd<500&&s.tapKi-ki>=3);
    }
    // The enemy in the target gauge, named and pictured by the game's own HUD.
    U target=U(I(h,"fight.target"));
    if(target!=s.foe){s.foe=target;s.foeFace.clear();s.foeName.clear();}
    auto step=[&](U a,U off){return game::Mem::Heap(a)?m.P(a+off):U(0);};
    U hud=step(step(step(step(step(step(U(I(h,"ue.world")),0x170),0x38),0),0x30),0x2c0),0x498);
    U tex=step(step(step(step(step(step(hud,0x3d0),0x828),0x150),0xc8),0x10),0);
    if(target&&tex){
        U o=step(step(step(step(step(hud,0x3d0),0x828),0x150),0xc8),0x10);
        auto t=m.ObjName(o);
        if(t.size()==13&&(t[0]=='F'||t[0]=='D')&&t[1]=='_'&&t[7]=='_'&&t[10]=='_'&&t.compare(2,3,"Npa")&&t.compare(2,3,"Dmy")){
            t[0]='D';
            if(t!=s.foeFace){std::unique_lock<std::mutex> lock(s.mu,std::try_to_lock);if(lock&&s.lib.Has(t))s.foeFace=t;}
        }
        // The whole name, any length the gauge holds ("Frieza Force Elite Commando") and any script.
        const U label=step(step(step(step(hud,0x3d0),0x440),0x520),0x128);
        const int size=int(I(h,"fight.length"));std::array<uint16_t,64> raw{};
        if(size>1&&size<=64&&game::Mem::Heap(label)&&m.Read(m.P(label+0x28),raw)){
            std::string name;
            for(int i=0;i+1<size;++i){
                const unsigned c=raw[size_t(i)];
                if(c<32||(c>=0xD800&&c<0xE000)){name.clear();break;}
                if(c<0x80)name+=char(c);
                else if(c<0x800){name+=char(0xC0|c>>6);name+=char(0x80|(c&63));}
                else{name+=char(0xE0|c>>12);name+=char(0x80|(c>>6&63));name+=char(0x80|(c&63));}
            }
            if(!name.empty())s.foeName=name;
        }
    }
    PubT(h,"kk.foeFace",s.foeFace.empty()?"module:kk:p:190:Micon29":"module:kk:p:190:"+s.foeFace);
    PubT(h,"kk.foeName",Text(900,70,44,'l',"FFF9EA","o1d0b04",s.foeName.empty()?"Enemy":s.foeName));
}

bool PaletteSample(Instance& inst, const game::Mem& m) {
    const auto* h=m.h;
    auto& state=inst.game;
    const auto top=I(h,"pc.top");
    const bool menu=state.ok && top>0 && I(h,"pc.topVis")==1;
    // A detached UUserWidget can keep Visible until garbage collection.
    // Its Slate weak references no longer have any strong owners.
    auto attached=[&](game::U widget){
        const auto ctrl=m.P(widget+0xe0),viewport=m.P(widget+0x210);
        return game::Mem::Heap(ctrl) && game::Mem::Heap(viewport) &&
               m.D(ctrl+8)>0 && m.D(viewport+8)>0;
    };
    uint8_t partyVis=0;
    const auto party=state.party.ptr;
    const bool partyOpen=menu && state.Alive(m,state.party) && game::State::PartyName(m.ObjName(m.P(party+16))) &&
        m.P(party+32)==m.P(game::U(top)+32) && m.Read(party+0xc3,partyVis) && partyVis==3 && attached(party);
    PubI(h,"kk.edit.party",partyOpen);
    if (partyOpen) inst.menuSearch=0;
    // Held until the route starts: the companion polls for it a few times a second while idle.
    if(!inst.lineRequest)inst.lineAge=0;
    else if(I(h,"@flag:cmd.open")||++inst.lineAge>30)inst.lineRequest=0;
    PubI(h,"kk.lineRequest",inst.lineRequest);
    int pulse=inst.route.tick(m,int(I(h,"@flag:cmd.open")/1000),partyOpen,party);
    const auto& r=inst.route;
    {
        const auto world=game::U(I(h,"ue.world"));
        pulse=inst.veil.Update(m,r.goal>=4,game::U(I(h,"pc.field")),game::Mem::Heap(world)?m.P(world+0x170):0,
            top>0?game::U(top):0,world==inst.currentWorld&&I(h,"fight.count")<=0,pulse);
        PubI(h,"kk.veil",inst.veil.on);
    }
    const bool picking=r.step==5;
    PubI(h,"kk.returning",r.step==8);
    // A party change has its own time limits: the request must not run out half way.
    if(r.locked)inst.partyNotice=420;
    else if(inst.partyNotice)--inst.partyNotice;
    if(r.goal&&!r.locked)inst.partyNotice=0;
    PubI(h,"kk.partyNotice",inst.partyNotice);
    PubI(h,"kk.holding",r.goal>=4||inst.veil.on);
    PubI(h,"kk.picking",picking);
    PubI(h,"kk.partyBusy",r.goal>=4||inst.veil.on);
    if(!picking)inst.rosterFace.clear();
    if(picking){
        RosterFaces(inst,m,r);
        PubI(h,"kk.partySlot",r.goal-4);
        PubI(h,"kk.candidate",r.option(r.choice));
        PubI(h,"kk.removeSupport",r.option(r.count-1)==15);
        for(int i=0;i<13;++i)PubI(h,"kk.pick"+std::to_string(i),r.option(r.rowIndex(i)));
    }
    PubI(h,"kk.pulse",pulse);
    PubI(h,"kk.opening",inst.route.goal!=0||pulse!=0);
    return partyOpen;
}

// Exact FNames include upgrade suffixes and numbered transformation variants.
static constexpr const char* attacks[] = {
#define MOVE(x) x,
#define FORM(x)
#include "kk_skills.inc"
#undef FORM
#undef MOVE
};
static constexpr const char* transformations[] = {
#define MOVE(x)
#define FORM(x) x,
#include "kk_skills.inc"
#undef FORM
#undef MOVE
};

#include "kk_fighters.inc"
#include "kk_quick.inc"
#include "kk_equip.inc"
#include "kk_touch_tree.inc"
#include "kk_recap.inc"
// v1.70 PaletteItems. Changing them: kk_shortcuts.inc.
void BattleItems(Instance& s,const game::Mem& m,game::U records){
    auto h=m.h;
    auto page=h->get_text?h->get_text(h->userdata,"__page"):nullptr;
    bool here=page&&!std::strcmp(page,"items")&&s.cook.tab==5;
    auto& edit=s.bagEdit;
    int command=std::exchange(edit.command,0);
    const int purse=Purse(s.story.story);
    auto bag=BagAt(records,purse),base=ShortcutsAt(records,purse);
    const progress::BagItem* pick=nullptr;unsigned amount=0;
    if(here&&s.bagPick&&game::Mem::Heap(records))for(auto& item:progress::bagItems)if(!item.group&&item.id==s.bagPick)
        if(unsigned n=m.D(bag+12*unsigned(item.slot));n&&n<=999){pick=&item;amount=n;break;}
    int slots[4]{},icon[4]{};unsigned have[4]{};
    for(int i=0;i<4;++i){
        unsigned qty=0;
        if(game::Mem::Heap(records)){
            auto name=PaletteString<16>(m,base+24*i);
            // The same item can have a second place in the bag of another story: the one that has some counts.
            for(auto& item:progress::bagItems)if(!item.group&&name=="Item_"+std::to_string(item.id)){
                auto stock=m.D(bag+12*unsigned(item.slot));
                if(slots[i]&&(!stock||stock>999))continue;
                slots[i]=item.slot;icon[i]=item.icon;
                if(stock<=999)qty=std::min(stock,m.D(base+24*i+16));
                if(qty)break;
            }
        }
        bool fighting=page&&!std::strcmp(page,"fight");
        if(!fighting||s.itemId[i]!=slots[i])s.flash[i]=0;
        else if(slots[i]&&int(qty)<s.lastQty[i])s.flash[i]=32;
        else if(s.flash[i])--s.flash[i];
        constexpr int bank[]={15,13,14,16};
        if(!fighting||s.flash[i]||s.itemId[i]!=slots[i])s.itemWait[i]=0;
        else if(I(h,"@flag:cmd.battle")/100==bank[i])s.itemWait[i]=32;
        else if(s.itemWait[i])--s.itemWait[i];
        PubI(h,"kk.itemWait"+std::to_string(i),s.itemWait[i]>0);
        s.itemId[i]=fighting?slots[i]:0;s.lastQty[i]=qty;
        PubI(h,"kk.used"+std::to_string(i),s.flash[i]>0);
        PubI(h,"kk.item"+std::to_string(i),slots[i]);
        PubI(h,"kk.qty"+std::to_string(i),qty);have[i]=qty;
        {
            const auto k=std::to_string(i);const bool some=slots[i]!=0;
            const std::string row=some?PaletteString<16>(m,base+24*i)+"_Name":"";
            PubT(h,"kk.ia"+k,some?progress::BagArt(icon[i],96):"");
            PubT(h,"kk.in"+k,some?Msg(166,52,23,'l',"FFFFFF","s190900",row):"");
            PubT(h,"kk.ib"+k,some?progress::BagArt(icon[i],122):"");
            PubT(h,"kk.im"+k,some?Msg(359,69,35,'l',"FFFFFF","-",row):"");
        }
        PubT(h,"kk.n.q"+std::to_string(i),Text(180,60,35,'r',"FFF2CD","-","x"+std::to_string(qty)));
        PubT(h,"kk.n.b"+std::to_string(i),Text(150,46,29,'r',"FFE12A","o1d0b04","x"+std::to_string(qty)));
    }
    {
        const double life=F(h,"fight.hp"),top=F(h,"fight.hpMax");
        const bool fighting=page&&!std::strcmp(page,"fight")&&std::isfinite(life)&&top>0&&life>0;
        auto& low=s.alerts.low;
        low=fighting&&life<=top*(low?.40:.30);
        PubI(h,"kk.heal",low?HealSlot(slots,have,life,top):0);
        PubI(h,"kk.healPulse",(s.ticks/24)%2);
    }
    if(!here){edit.drop=false;return;}
    std::array<Shortcuts::Slot,4> now{};
    bool calm=!edit.blocked&&progress::FieldReady(m,records)&&m.ObjName(m.P(records+16))=="ATSaveGame"&&!I(h,"@flag:cmd.open");
    bool bare=false;int same=-1;const std::string name=pick?"Item_"+std::to_string(pick->id):"";
    for(int i=0;i<4&&calm;++i){
        calm=Shortcuts::Load(m,base+24*i,now[size_t(i)])&&Shortcuts::Sound(now[size_t(i)]);
        for(int n=0;n<i;++n)if(now[size_t(i)].text&&now[size_t(i)].text==now[size_t(n)].text)calm=false;
        bare|=!now[size_t(i)].text;
        if(pick&&PaletteString<16>(m,base+24*i)==name)same=i;
    }
    if(calm&&bare)s.shortcuts.Search(m,I(h,"ue.world"));
    if(command==20)edit.drop=!edit.drop;
    auto can=[&](int i){return calm&&(edit.drop?slots[i]>0:pick&&(now[size_t(i)].text||same>=0||!s.shortcuts.spare.empty()));};
    if(command>=1&&command<=4&&can(command-1)){
        const int i=command-1;
        const bool done=edit.drop?Shortcuts::Clear(m,base,now,i):s.shortcuts.Assign(m,base,now,i,same,name,amount);
        if(done&&!edit.drop){edit.set=i+1;edit.age=70;}
        if(edit.drop&&done)edit.drop=std::count_if(slots,slots+4,[](int n){return n>0;})>1;
        Shortcuts::Slot check;
        for(int n=0;n<4;++n)if(!Shortcuts::Load(m,base+24*n,check)||!Shortcuts::Sound(check))edit.blocked=true;
    }
    if(edit.age>0)--edit.age;else edit.set=0;
    const bool any=std::any_of(slots,slots+4,[](int n){return n>0;});
    for(int i=0;i<4;++i){
        PubI(h,"bag.change"+std::to_string(i),can(i));
        PubI(h,"bag.mine"+std::to_string(i),same==i&&!edit.drop);
    }
    PubI(h,"bag.set",edit.set);PubI(h,"bag.drop",edit.drop);PubI(h,"bag.canDrop",calm&&(any||edit.drop));
    PubI(h,"bag.error",edit.blocked);
    PubI(h,"bag.allowed",calm&&pick&&!edit.drop);
    PubI(h,"bag.busy",!calm&&!edit.blocked);
    if(pick)PubT(h,"bag.candidate",Msg(498,70,37,'l',"FFDA57","-",name+"_Name"));
}
void Loadout(const game::Mem& m, Instance& s) {
    auto h=m.h;
    auto ptr=[&](game::U p, unsigned off){return game::Mem::Heap(p)?m.P(p+off):0;};
    auto records=ptr(ptr(ptr(I(h,"ue.world"),0x170),0x1ed8),0x100);
    s.balls=DragonBalls(m,records);
    BattleItems(s,m,records);
    auto target=I(h,"fight.enemyVisibility")==3?game::U(I(h,"fight.target")):0;
    double health=F(h,"fight.enemy"),maximum=F(h,"fight.enemyMax");
    s.foeHealth=target?FoeHealth(m,target,maximum):-1;
    if(s.foeHealth==0)health=0;
    PubI(h,"kk.enemy",health>=0?int64_t(health):0);
    if(!target||!(health>=0&&health<=maximum&&maximum>0)){
        s.lastTarget=0;s.targetPulse=0;s.hpTrail=0;
    }else if(target!=s.lastTarget){
        s.lastTarget=target;s.targetPulse=22;s.hpTrail=health;
    }else{
        if(s.targetPulse)--s.targetPulse;
        s.hpTrail=std::max(health,std::min(maximum,s.hpTrail)-maximum/100.);
    }
    PubI(h,"kk.targetPulse",s.targetPulse>0);
    PubI(h,"kk.damage",int64_t(s.hpTrail));
    auto actorSlot=[&](const char* key){return FighterSlot(s,m,records,!std::strcmp(key,"fight.hero")?0:!std::strcmp(key,"fight.ally0")?1:2);};
    auto number=[&](game::U pair,bool form) {
        if(!pair) return 1;
        const std::string id=SkillId(s,m,pair);
        int i=2;
        if(form){for(auto key:transformations){if(id==key)return i; ++i;}return i;}  // i: a form without a number here
        for(auto key:attacks){if(id==key)return i; ++i;}
        return 0;
    };
    auto read=[&](int index,unsigned offset,bool form) {
        game::U pair=0;
        return index<0||!m.Read(records+0x100+index*0x300+offset,pair)?0:number(pair,form);
    };
    // What a slot holds: a word of ours, or the game's text row with the name.
    struct Label{std::string word,row;bool empty=false;};
    auto name=[&](game::U pair,bool form)->Label{
        if(!pair)return {"Empty","",true};
        const std::string id=SkillId(s,m,pair);
        if(id=="C001A_S_SKL019")return {"Transcendent Kamehameha",""};
        if(id=="C002A_S_SKL002_LB")return {"Ultimate Rapid-Fire Ki Wave",""};
        if(id=="C028A_S_SKL006_LB")return {"Limit Breaker Masenko",""};
        if(id=="C001A_S_SKL018")return {"Potara",""};
        const int row_=number(pair,form);
        if(form?row_<int(std::size(transformations))+2:row_>1)return {"",SkillRow(id)};
        auto row=LiveSkillRow(s,m,pair);
        if(row.size()>1)return {"",row};
        return {form?"Transformation":"Unknown skill",""};
    };
    auto describe=[&](int index,unsigned offset,bool form)->Label{
        game::U pair=0;
        if(index<0||!m.Read(records+0x100+index*0x300+offset,pair))return {form?"Transformation":"Unknown skill",""};
        return name(pair,form);
    };
    auto draw=[&](const Label& l,int w,int height,int px,const char* fill,const char* fx){
        return l.row.empty()?Text(w,height,px,'l',l.empty&&!std::strcmp(fill,"FFF9ED")?"CFAF97":fill,fx,l.word):Msg(w,height,px,'l',fill,fx,l.row);
    };
    // Render only equipped labels. Each layout has its own canvas size.
    // Names in the sizes of the pages: battle small / large / full width, a row on Character, an assist.
    auto publish=[&](const std::string& key,const Label& l,int w,int height,int px,char align='l') {
        PubT(h,"kk."+key,l.row.empty()?Text(w,height,px,align,l.empty?"CFAF97":"FFF9EA","o1d0b04",l.word):Msg(w,height,px,align,"FFF9EA","o1d0b04",l.row));
    };
    LAP("L items");
    int lead=actorSlot("fight.hero");
    PubI(h,"kk.lead",lead);
    auto hero=game::U(I(h,"fight.hero"));
    auto spark=ptr(hero,0x880);
    bool owned=game::Mem::Heap(spark)&&m.P(spark+0xb8)==hero;
    auto current=owned?m.P(spark+0x100):0;
    auto pending=owned?m.P(spark+0x124):0;
    if(current!=s.sparking){s.sparking=current;s.sparkId=current?m.Name(uint32_t(current)):"";}
    auto command=s.game.command;
    bool hud=s.game.Alive(m,command) && m.P(command.ptr+0x7f0)==hero
        && m.P(command.ptr+0x10)==s.game.k_command;
    const double ki=F(h,"fight.ki"),hp=F(h,"fight.hp");
    Recap(s,m,records,lead,actorSlot("fight.ally0"),actorSlot("fight.ally1"));
    // The four attacks in play, A X Y B. In a fight the game's own list counts: ground battles and some
    // challenges swap it, and the save keeps the usual one. Its rows are X Y A B: flags, then the FName.
    game::U held[4]{};
    if(lead>=0)m.Read(records+0x100+lead*0x300,held);
    // After a fight that list keeps the moves of whoever fought last, also when a scene has changed the
    // leader since. So it counts on the battle page only (fight.active is not to be had here).
    const char* where=h->get_text?h->get_text(h->userdata,"__page"):nullptr;
    const bool battle=where&&!std::strcmp(where,"fight");
    if(hud&&battle&&(I(h,"fight.count")>0||(I(h,"fight.enemyVisibility")==3&&!NoFoe(h)))){
        game::U shown[4]{};bool any=false;
        for(int i=0;i<4;++i){shown[i]=m.P(command.ptr+0xa44+i*0x28);any|=shown[i]!=0&&!SkillId(s,m,shown[i]).empty();}
        // The game fills it in again a second or two into the fight. Until then it can be exactly what another
        // fighter has equipped: a leftover. Challenges have lists of their own.
        const game::U list[4]{shown[2],shown[0],shown[1],shown[3]};
        if(any&&std::memcmp(list,held,sizeof held))for(int slot=0;slot<40&&any;++slot){
            game::U other[4]{};
            if(slot!=lead&&m.Read(records+0x100+slot*0x300,other)&&!std::memcmp(list,other,sizeof other))any=false;
        }
        if(any)std::copy(list,list+4,held);
    }
    LAP("L recap");
    progress::Costs(s,m,held);
    Roles(s,m);
    QuickEdit(s,m,records,lead,actorSlot("fight.ally0"),actorSlot("fight.ally1"));
    LAP("L costs+quick");
    int chosenFighter=Chosen(h);
    const int treeActor=chosenFighter==1?actorSlot("fight.ally0"):chosenFighter==2?actorSlot("fight.ally1"):lead;
    touch::update(s,m,records,treeActor,chosenFighter);
    LAP("L touch");
    if(s.room.failed)--s.room.failed;
    Faces(s,m,chosenFighter);
    LAP("L faces");
    Numbers(s,m,records,lead,treeActor,actorSlot("fight.ally0"),actorSlot("fight.ally1"));
    LAP("L numbers");
    // The Map and the battle page show little of this: read it less often there, and at once on a new page.
    const char* shownPage=h->get_text?h->get_text(h->userdata,"__page"):nullptr;
    const std::string pageNow=shownPage?shownPage:"";
    if(s.ticks%(pageNow=="live"||pageNow=="fight"?30:10)==0||pageNow!=s.progressPage||s.community.dirty){
        s.progressPage=pageNow;
        s.community.dirty=false;
        int who=Chosen(h);
        progress::ReadProgress(s,m,records,who==1?actorSlot("fight.ally0"):who==2?actorSlot("fight.ally1"):lead);
    }
    LAP("L progress");
    progress::Inventory(s,m,records);
    progress::PinnedRecipe(s,m,records,pageNow=="live");
    {
        const bool other=(chosenFighter==1||chosenFighter==2)&&treeActor>=0;
        progress::RecoveryAction(s,m,records,other?treeActor:lead,other?chosenFighter:0);
    }
    progress::SkillAction(s,m,records,chosenFighter==1?actorSlot("fight.ally0"):chosenFighter==2?actorSlot("fight.ally1"):lead);
    LAP("L inv+rec");
    EquipTree(s,m,records,chosenFighter==1?actorSlot("fight.ally0"):chosenFighter==2?actorSlot("fight.ally1"):lead,chosenFighter);
    touch::publish(s,m,records,treeActor,chosenFighter);
    LAP("L equip+touch");
    SkillAlert(s,m,records,{lead,actorSlot("fight.ally0"),actorSlot("fight.ally1")},chosenFighter);
    LAP("L alert");
    for(auto& kv:s.progressText)PubT(h,kv.first,kv.second);
    if(auto p=h->get_text?h->get_text(h->userdata,"__page"):nullptr;p&&!std::strcmp(p,"story")){
        for(auto& kv:s.questText)PubT(h,kv.first,kv.second);
        for(auto& kv:s.questNumbers)PubI(h,kv.first,kv.second);
    }
    for(auto& kv:s.progressInts)PubI(h,kv.first,kv.second);
    LAP("L publish");
    for(int j=0;j<4;++j){
        std::string k(1,"AXYB"[j]);
        const bool known=lead>=0||held[j];
        PubI(h,"kk.skill"+k,known?number(held[j],false):0);
        const auto move=known?name(held[j],false):Label{"Unknown skill",""};
        // DT_Skill: +0x20 attribute (1 body, 2 ki). The game's own icons.
        {
            static constexpr int usual[]={2,0,1,1};   // A X Y B before the table is known
            int icon=usual[j];uint8_t kind=0;
            const auto at=s.costs.find(held[j]);
            if(at!=s.costs.end()&&m.Read(at->second+0x20,kind)&&kind&&kind<6)icon=kind==1?0:kind==2?1:2;
            PubI(h,"kk.icon"+k,icon);
        }
        publish("mvS"+k,move,456,50,31);publish("mvL"+k,move,430,62,35);publish("mvW"+k,move,800,80,50);
        int form=read(lead,0x150+8*j,true);
        PubI(h,"kk.form"+k,form);
        auto pair=form>=2?m.P(records+0x100+lead*0x300+0x150+8*j):0;
        bool revert=pair && pair==current;
        bool blocked=!pair || !owned || pending || !(hp>0);
        // Command palette is in XYAB order, save data in AXYB order.
        // Match the complete FName before using the HUD availability bits.
        if(hud && pair){
            // Some challenges fix the form: the game's own list is empty then.
            bool any=false;
            for(int slot=0;slot<4;++slot)any|=m.P(command.ptr+0xc80+slot*0x30+4)!=0;
            blocked|=!any;
            for(int slot=0;slot<4;++slot){
                auto row=command.ptr+0xc80+slot*0x30;
                if(m.P(row+4)!=pair)continue;
                blocked|=(m.D(row)&0xffff)!=0x101;
                break;
            }
        }
        std::string id=form>=2&&form<int(std::size(transformations))+2?transformations[form-2]:"";
        const auto named=describe(lead,0x150+8*j,true);
        if(!revert){
            if(id=="C001A_S_SKL005")blocked|=hp<=1;
            else if(id!="C011A_S_SKL005" && id!="C001A_S_SKL018")blocked|=!(ki>0);
        }
        if(!hud||!pair||blocked)s.formGlow[j]=0;
        else if(s.blockedForm[j]==pair)s.formGlow[j]=27;
        else if(s.formGlow[j])--s.formGlow[j];
        s.blockedForm[j]=hud&&blocked?pair:0;
        PubI(h,"kk.formReady"+k,s.formGlow[j]>0);
        PubI(h,"kk.blockForm"+k,blocked);
        PubI(h,"kk.revert"+k,revert);
        for(auto [size,w,height,px]:{std::tuple{'S',440,60,32},std::tuple{'L',400,80,37}}){
            auto color=blocked?"D8CFC6":revert?"0B3A52":"4A2A02";
            PubT(h,std::string("kk.fm")+size+k,!pair?"":
                revert&&id!="C001A_S_SKL018"&&I(h,"fight.heroType")!=107?Text(w,height,px,'l',color,"-","Revert to base"):
                draw(named,w,height,px,color,"-"));
        }
    }
    LAP("L moves");
    for(int i=0;i<2;++i){
        int ally=actorSlot(i?"fight.ally1":"fight.ally0");
        PubI(h,"kk.ally"+std::to_string(i),ally);
        auto index=std::to_string(i);
        double seconds=F(h,i?"fight.recast1":"fight.recast0");
        auto activePage=h->get_text?h->get_text(h->userdata,"__page"):nullptr;
        bool cooling=activePage&&!std::strcmp(activePage,"fight")&&seconds>0.001&&seconds<=300&&ally>=0;
        s.cooldown[i]=cooling?std::max(s.cooldown[i],seconds):0;
        PubI(h,"kk.clock"+index,cooling?int(16*(1-seconds/s.cooldown[i])):0);
        PubI(h,"kk.cool"+index,cooling);
        PubT(h,"kk.countdown"+index,cooling?Text(320,34,22,'c',"FFE56A","o1d0b04","Ready in "+std::to_string(int(std::ceil(seconds)))+"s"):"");
        for(int j=0;j<2;++j){
            std::string key=std::string("R")+"XYAB"[2*i+j];
            int idx=read(ally,0xe0+8*j,false);
            PubI(h,"kk.skill"+key,idx);
            const auto move=describe(ally,0xe0+8*j,false);
            publish("as"+key,move,318,46,27,'c');
        }
    }
    // The Attacks page: the same for the leader and the supports. Every fighter's record has four Super
    // Attacks (+0), two Support Attacks (+0xe0) and four transformations (+0x150).
    {
        const int who=chosenFighter==1?actorSlot("fight.ally0"):chosenFighter==2?actorSlot("fight.ally1"):lead;
        const bool own=HasPalette(s,m,records,who)||chosenFighter==0;
        bool forms=s.learnedForm,assists=chosenFighter!=0||(who>=0&&who<5);
        for(int j=0;j<4;++j){
            const std::string k(1,"AXYB"[j]);game::U pair=0,form=0;
            if(own&&who>=0){m.Read(records+0x100+who*0x300+8*j,pair);m.Read(records+0x100+who*0x300+0x150+8*j,form);}
            publish("rwM"+k,own?name(pair,false):Label{"","",true},288,46,28);
            uint8_t kind=0;float cost=0;
            if(const auto at=s.costs.find(pair);pair&&at!=s.costs.end()){m.Read(at->second+0x20,kind);m.Read(at->second+0x1c,cost);}
            PubI(h,"kk.iconM"+k,kind==1?0:kind>2&&kind<6?2:1);
            PubT(h,"kk.n.kM"+k,cost>0&&cost<=100000?Text(200,36,25,'l',"A9EEFF","s1d0b04","Ki "+std::to_string(int(std::ceil(cost)))):"");
            PubI(h,"kk.formM"+k,form!=0);forms|=form!=0;
            const auto l=name(form,true);
            PubT(h,"kk.rfM"+k,draw(l,264,60,26,l.empty?"B08A72":"4A2A02","-"));
        }
        for(int j=0;j<2;++j){
            game::U pair=0;if(who>=0)m.Read(records+0x100+who*0x300+0xe0+8*j,pair);
            assists|=pair!=0;publish("rwS"+std::to_string(j),name(pair,false),288,60,28);
        }
        PubI(h,"kk.own",own);PubI(h,"kk.formsM",own&&forms);PubI(h,"kk.formsNo",!own||(!forms&&!CanTransform(who)));
        // A story with a single fighter: nobody to support. Bardock has two moves for it all the same.
        if(const int role=Role(s,m,records,who);role>=0&&!chosenFighter)assists=role&2;
        PubI(h,"kk.assists",assists);
    }
    // The game's own Z Combo prompt, "L + R", in the command palette (+0x6e8): visible (3) while it can be
    // used and at no other time. During the attack the whole palette goes away, not the prompt. Its label (+0x3e8) is in the game's language, and says so when a story
    // sold separately has another team attack there.
    {
        const auto bar=hud?ptr(command.ptr,0x6e8):0;uint8_t seen=1,list=1;float alpha=0;
        if(game::Mem::Heap(bar)){m.Read(command.ptr+0xc3,list);m.Read(bar+0x11c,alpha);}
        const bool there=game::Mem::Heap(bar)&&battle&&m.Read(bar+0xc3,seen)&&seen==3&&list==3;
        // After a combo the palette comes back with the old prompt still marked visible for some seconds, but
        // faded out: the last number of its colour (+0x110) is its opacity.
        s.teamTicks=there&&alpha>.5f?std::min(s.teamTicks+1,60):0;
        const bool up=s.teamTicks>=4;
        PubI(h,"kk.zc",up);PubI(h,"kk.zcFrame",up?(s.ticks/3)%24:0);
        if(up){
            const auto label=ptr(ptr(ptr(bar,0x3e8),0x4c0),0x128);
            auto t=game::Mem::Heap(label)?PaletteString<64>(m,label+40):std::string();
            if(t.empty()||t.size()>24)t="Z Combo";
            PubT(h,"kk.zcText",Text(272,72,54,'c',"FFFFFF","o7A1204",t));PubT(h,"kk.zcBig",Text(286,100,57,'c',"FFFFFF","o7A1204",t));
        }
    }
    // The slot opened under Attacks, of the fighter shown: 1-4 attacks and 5-8 transformations (X Y A B),
    // 9-10 Support Attacks.
    const int open=int(I(h,"@flag:slotPick"));
    if(open>=1&&open<=10){
        constexpr int order[]={1,2,0,3};
        const int i=(open-1)%4,who=chosenFighter==1?actorSlot("fight.ally0"):chosenFighter==2?actorSlot("fight.ally1"):lead;
        const auto now=open>8?describe(who,0xe0+8*(open-9),false):describe(who,(open>4?0x150:0)+8*order[i],open>4);
        PubT(h,"kk.slotNow",draw(now,610,56,34,"FFF9ED","s190900"));
    }
    LAP("L allies");
    Nicks(s,m);
}
