// The EXP a level needs. Row 0 of a list is what level 1 needs for level 2, and the save counts all EXP
// from the start, so level L begins at the sum of the first L-1 rows. Checked against the EXP itself: a
// fighter with another list gets no bar rather than a wrong one.
bool ExpSpan(Instance& s,const game::Mem& m,const std::string& code,unsigned level,game::U exp,game::U& from,game::U& to){
    static constexpr std::pair<const char*,const char*> lists[]={{"001D","001D_DLC5"},{"001E","001E"},{"001F","001E"},{"001G","001G"},
        {"001H","001H"},{"001I","001H"},{"001J","001H"},{"002E","002_DLC03"},{"002G","002_DLC03"},{"003F","003F"},{"003G","003F"},{"003H","003F"},
        {"008B","008B_DLC5"},{"076B","076B"},{"076C","076C"},{"076D","076C"},{"105A","105A"},{"108A","108A"},{"108B","108B"},{"108C","108B"},
        {"114A","114A"},{"121A","121A"},{"123A","123A"},{"011B","011"},{"011C","011"},{"011E","011"},{"005H","011"},{"034E","011"}};
    std::string name="001";
    for(auto& [a,b]:lists)if(code==a)name=b;
    const auto it=s.game.expTables.find("ExpTable_Cpl"+name);
    if(!level||level>998||it==s.game.expTables.end()||!s.game.Alive(m,it->second))return false;
    struct Row{game::U key,value,next;};
    const auto rows=m.P(it->second.ptr+48);const unsigned n=m.D(it->second.ptr+56);
    if(!game::Mem::Heap(rows)||level>n||n>4096)return false;
    std::vector<Row> list(level);
    if(!m.h->read_memory(m.h->userdata,rows,list.data(),level*sizeof(Row)))return false;
    from=0;
    for(unsigned i=0;i<level;++i){
        if(!game::Mem::Heap(list[i].value))return false;
        const unsigned need=m.D(list[i].value+8);
        if(!need||need>999999999)return false;
        if(i+1<level)from+=need;else to=from+need;
    }
    return exp>=from&&exp<=to;
}
// Capture only observed changes in the same encounter, save and character.
void Recap(Instance& s,const game::Mem& m,game::U save,int actor,int ally0=-1,int ally1=-1){
    using namespace progress;
    constexpr int kStay=6000;
    auto h=m.h;auto& r=s.recap;
    auto p=h->get_text?h->get_text(h->userdata,"__page"):nullptr;
    string page=p?p:"";
    auto now=std::chrono::steady_clock::now();
    auto ms=std::chrono::duration_cast<std::chrono::milliseconds>(now-r.since).count();
    bool fighting=page=="fight"||I(h,"fight.count")>0;
    int nav=0;
    PubI(h,"kk.vHold",0);
    auto world=U(I(h,"ue.world"));
    const int purse=Purse(s.story.story);
    auto inventory=[&](std::vector<unsigned>& bag){
        constexpr int offsets[]={0,0xc00,0x1800,0x3000,0x4800};
        unsigned data[5][768]{};
        for(int i=0;i<5;++i)if(!m.Read(BagAt(save,purse)+offsets[i],data[i]))return false;
        for(auto& item:bagItems){
            unsigned n=data[item.group][item.slot*3];if(n>999)return false;
            bag.push_back(n);
        }
        return true;
    };
    // A fusion plays with a record of its own. The fight still belongs to the leader who started it.
    const auto kind=I(h,"fight.heroType");
    if(r.active&&(kind==106||kind==107))r.fused=true;
    const bool same=(r.active||r.pending||r.show)&&world&&world==r.world&&save==r.save&&(r.fused||actor<0);
    if(same)actor=r.actor;
    // Once it is up it stays its time, whatever the story does next: a scene, another leader, another area.
    const bool keep=r.show&&(!save||save==r.save);
    if(keep){save=r.save;actor=r.actor;r.held|=world!=r.world||U(I(h,"fight.hero"))!=r.hero||(I(h,"kk.scene")==1&&I(h,"kk.after")!=1);}
    else if(!world||world!=r.world||save!=r.save||actor!=r.actor||(!same&&F(h,"fight.hp")<=0)){
        r={};r.world=world;r.save=save;r.actor=actor;
        if(page=="victory")nav=1;
    }
    if(actor>=0&&actor<40&&Mem::Heap(save)&&(keep||(world&&F(h,"fight.hp")>0))){
        U addr=save+0x100+actor*0x300+0x2c8;
        if(fighting){
            if(!r.active){
                r.active=true;r.fused=false;r.kind=int(kind);r.pending=false;r.show=false;r.dismiss=false;
                r.valid=m.Read(addr,r.exp)&&m.Read(ZeniAt(save,purse),r.cash);
                r.bag.clear();if(!inventory(r.bag))r.bag.clear();
                r.engaged=false;
                m.Read(OrbsAt(save,purse),r.orbs);
                const int slots[]={actor,ally0,ally1};const char* who[]={"fight.hero","fight.ally0","fight.ally1"};
                for(int i=0;i<3;++i){
                    auto& f=r.team[i];f={};
                    if(slots[i]<0||(i&&slots[i]==actor))continue;
                    const U at=save+0x100+U(slots[i])*0x300;
                    if(!m.Read(at+0x2c8,f.exp)||!m.Read(at+0x2c0,f.level))continue;
                    f.slot=slots[i];f.code=FighterCode(m,U(I(h,who[i])));
                }
            }
            // Fights of the story leave the count at 0. Theirs has an enemy's gauge up.
            if((I(h,"fight.count")>0&&I(h,"fight.count")<=256)||(page=="fight"&&I(h,"fight.enemyVisibility")==3))r.engaged=true;
        }else if(r.active){
            r.active=false;r.pending=true;r.since=now;
        }else if(r.pending){
            if(page!="live"){r.pending=false;}
            else if(ms>2500){r.pending=false;nav=r.tab;}
            else if(ms>=350&&I(h,"pc.top")<=0){
                U exp=0;unsigned cash=0;
                if(r.valid&&r.engaged&&m.Read(addr,exp)&&m.Read(ZeniAt(save,purse),cash)&&exp>=r.exp&&cash>=r.cash&&
                   exp<=9999999999ull&&cash<=999999999&&(exp>r.exp||cash>r.cash)){
                    r.rows.clear();r.more=0;r.read=0;
                    r.show=true;r.opened=false;r.pending=false;r.since=now;nav=6;
                    r.held=false;r.hero=U(I(h,"fight.hero"));for(auto& f:r.face)f.clear();
                }else if(ms>=850){r.pending=false;nav=r.tab;}
            }
        }else if(r.show){
            // The page opens a tick or more after kk.nav asks for it. Until then keep asking.
            r.opened|=page=="victory";
            if(!r.opened&&ms<600&&!I(h,"pc.top"))nav=6;
            else if(r.dismiss||ms>kStay||I(h,"pc.top")>0||page!="victory"){
                r.show=false;if(page=="victory")nav=r.tab;
            }
        }else{
            const string tabs[]={"live","items","character","story","community"};
            for(int i=0;i<5;++i)if(page==tabs[i])r.tab=i+1;
            if(page=="tree"||page=="know"||page=="stats")r.tab=3;
            if(page=="victory")nav=r.tab;
        }
    }
    // Pinned or tracked from Story: show it on the map right away.
    if(s.journal.go>0){
        if((page!="story"&&page!="items")||nav||I(h,"pc.top"))s.journal.go=0;
        else{--s.journal.go;nav=1;}
    }
    PubI(h,"kk.nav",nav);
    if(!r.show)return;
    // With a scene to follow the Map stays away: from the fight to this page, and from here to the scene.
    PubI(h,"kk.vHold",r.opened||page=="victory"||I(h,"kk.after")!=1);
    const double age=double(std::chrono::duration_cast<std::chrono::milliseconds>(now-r.since).count());
    // The game hands out EXP first and Z Orbs and items a moment later: keep looking for a while. After that
    // new ones are finds from the field.
    if(r.read%6==0&&age<3500&&world==r.world){
        for(auto& f:r.team)if(f.slot>=0){
            const U at=save+0x100+U(f.slot)*0x300;U exp=0;unsigned level=0;
            if(!m.Read(at+0x2c8,exp)||!m.Read(at+0x2c0,level)||exp<f.exp||!level||level>999||(exp==f.now&&level==f.after))continue;
            f.now=exp;f.after=level;f.bar=ExpSpan(s,m,f.code,level,exp,f.from,f.to);
            auto part=[&](U v){return f.to>f.from?int(1000*double(v-f.from)/double(f.to-f.from)):0;};
            f.full=f.bar?part(exp):exp>=999999999?1000:0;
            f.old=!f.bar?f.full:f.exp>=f.from?part(f.exp):0;
        }
        std::vector<Instance::Recap::Row> all;
        unsigned orbs[6]{},cash=0;
        if(m.Read(OrbsAt(save,purse),orbs)){
            static constexpr const char* names[]={"Blue Orb","Red Orb","Green Orb","Rainbow Orb","Z Orb","Z Orb"};
            for(int i:{1,0,2,3,4,5})if(orbs[i]>r.orbs[i]&&orbs[i]<=999999999)all.push_back({names[i],"",42+i,orbs[i]-r.orbs[i],now});
        }
        if(m.Read(ZeniAt(save,purse),cash)&&cash>r.cash&&cash<=999999999)all.push_back({"Zeni","",36,cash-r.cash,now});
        std::vector<unsigned> bag;
        if(!r.bag.empty()&&inventory(bag)&&bag.size()==r.bag.size()){
            size_t i=0;
            for(auto& item:bagItems){if(bag[i]>r.bag[i])all.push_back({"","Item_"+to_string(item.id)+"_Name",item.icon,bag[i]-r.bag[i],now});++i;}
        }
        // One that is already on the page stays where it is; a new one goes after it.
        for(auto& a:all){
            auto it=std::find_if(r.rows.begin(),r.rows.end(),[&](auto& b){return a.word==b.word&&a.row==b.row&&a.icon==b.icon;});
            if(it!=r.rows.end())it->amount=a.amount;
            else{a.at=std::max(now,r.since+std::chrono::milliseconds(520))+std::chrono::milliseconds(90*(r.rows.size()%6));r.rows.push_back(a);}
        }
    }
    ++r.read;
    const int size=(r.team[1].slot>=0)+(r.team[2].slot>=0),shown=int(r.rows.size())>6?5:int(r.rows.size());
    PubI(h,"kk.vTeam",size);PubI(h,"kk.vRows",int(std::min<size_t>(6,r.rows.size())));
    PubI(h,"kk.vx",size?93*(6-int(std::clamp<size_t>(r.rows.size(),1,6))):0);   // the tiles stay in the middle
    bool up=false;
    for(int i=0;i<3;++i){
        // A single support stands in the second place, whichever of the two it is.
        const auto& f=r.team[i==1&&r.team[1].slot<0?2:i];const auto k=to_string(i);
        if(f.slot<0||(i==2&&size<2))continue;
        const bool rose=f.after>f.level;up|=rose;
        PubI(h,"kk.vUp"+k,rose);PubI(h,"kk.vBar"+k,f.bar||f.full==1000);
        PubT(h,"kk.vl"+k,i?Text(150,40,25,'r',rose?"6CFF5A":"FFE98A","o1d0b04","Level "+to_string(f.after)):Text(230,50,34,'r',rose?"6CFF5A":"FFE98A","o1d0b04","Level "+to_string(f.after)));
        // A fusion fights with its own record, and the two get a share. The game shows the whole.
        const string gain=f.now>f.exp?"+"+Grouped(f.now-f.exp)+" EXP":"";
        PubT(h,"kk.ve"+k,i?Text(262,40,27,'c',"FFE12A","o1d0b04",gain):Text(380,60,44,size?'c':'l',"FFE12A","o1d0b04",gain));
        const double go=std::clamp((age-650)/900,0.,1.),run=1-(1-go)*(1-go)*(1-go);
        PubI(h,"kk.vo"+k,f.old);PubI(h,"kk.vb"+k,f.old+int((f.full-f.old)*run));
    }
    PubI(h,"kk.vUp",up);
    {
        const auto& f=r.team[0];
        PubT(h,"kk.vWas",Text(230,50,34,'r',"FFE98A","o1d0b04","Level "+to_string(f.level)));
        PubT(h,"kk.vNext",f.slot<0?"":Text(400,44,28,'r',"FFF9EA","o1d0b04",f.bar?Grouped(f.to-f.now)+" to Level "+to_string(f.after+1):f.full==1000?"Highest level":""));
    }
    for(int i=0;i<std::min<int>(6,int(r.rows.size()));++i){
        const auto k=to_string(i);
        Instance::Recap::Row row=r.rows[size_t(i)];
        if(i==5&&shown==5)row={"More","",31,r.rows.size()-5,row.at};   // the chest: there is more than fits
        const string amount="+"+Grouped(row.amount);
        PubT(h,"kk.wi"+k,BagArt(row.icon,92));
        if(size){
            PubT(h,"kk.wt"+k,row.row.empty()?Text(156,34,23,'c',"FFF9EA","o1d0b04",row.word):Msg(156,34,23,'c',"FFF9EA","o1d0b04",row.row));
            PubT(h,"kk.wp"+k,Text(160,46,31,'c',"FFE12A","o1d0b04",amount));
        }else{
            PubT(h,"kk.wn"+k,row.row.empty()?Text(206,44,29,'l',"FFF9EA","o1d0b04",row.word):Msg(206,44,29,'l',"FFF9EA","o1d0b04",row.row));
            PubT(h,"kk.wq"+k,Text(116,46,31,'r',"FFE12A","o1d0b04",amount));
        }
        const double t=double(std::chrono::duration_cast<std::chrono::milliseconds>(now-row.at).count());
        if(t<420)PubI(h,"kk.vs"+k,t<0?0:int(std::lround(1000*(1-std::exp(-t/70)*std::cos(t/75)))));
    }
    const int left=nav==6?kStay:std::max(0,kStay-int(ms));
    PubI(h,"kk.remaining",left);PubI(h,"kk.vRing",(left*24+kStay-1)/kStay);PubI(h,"kk.vSec",(left+999)/1000);
}
