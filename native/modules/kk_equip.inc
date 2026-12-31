// Character tree edition of the Party palette. Revalidate the displayed
// fighter, learned attack, live table key and the entire slot list at commit.
void EquipTree(Instance& s,const game::Mem& m,game::U save,int actor,int member){
    using namespace progress;
    auto h=m.h;
    // The host discards unpublished data each frame. PaletteSample republishes
    // these cached fields on every frame, including between inventory reads.
    auto PubI=[&](auto*,string k,int v){s.progressInts[k]=v;};
    auto PubT=[&](auto*,string k,string v){s.progressText[k]=v;};
    auto& e=s.equip;
    int cmd=std::exchange(e.cmd,0);
    auto page=h->get_text?h->get_text(h->userdata,"__page"):nullptr;
    auto clear=[&](){e={};PubI(h,"kk.eBuy",0);PubI(h,"kk.eCombo",0);PubI(h,"kk.eOpen",0);PubI(h,"kk.eShow",0);PubI(h,"kk.ePick",0);};
    int raw=s.touch.pick;
    if(!page||std::strcmp(page,"tree")||raw<0||raw>=10000||!HasTree(actor)||member<0||member>2||
       actor!=s.progressInts["kk.treeActor"]||!Mem::Heap(save)||s.purchase.blocked){clear();return;}
    int cell=s.progressInts["kk.cell"];
    if(raw%100&&cell!=raw%100-1){clear();return;}
    int pick=raw/100*100+cell+1;
    U world=I(h,"ue.world"),owner=I(h,!member?"fight.hero":member==1?"fight.ally0":"fight.ally1");
    U base=save+0x100+actor*0x300;
    int count=member?2:4;
    U addr=base+(member?0xe0:0);
    auto ready=[&](){return Mem::Heap(owner)&&FieldReady(m,save)&&m.ObjName(m.P(save+16))=="ATSaveGame"&&
            m.D(base+0x2c0)>0&&m.D(base+0x2c0)<=999;};
    if(!ready()){clear();return;}
    if(!cmd&&e.pick==pick&&e.base==addr&&e.owner==owner&&e.world==world&&s.ticks%10!=0)return;
    const Node* chosen=nullptr;
    for(auto& n:nodes)if(n.actor==actor&&nodePick(&n)==pick){chosen=&n;break;}
    auto allowed=[&](const string& id){
        for(auto a:attacks)if(id==a)return true;
        if(actor>=12)for(auto& n:nodes)if(n.actor==actor&&n.kind!=2&&n.kind!=4&&id==n.skill)return true;
        return false;
    };
    if(!chosen||FormNode(*chosen)||!allowed(chosen->skill)){clear();return;}
    string move=chosen->skill;
    auto learned=Names(m,base+0x100);
    int rank=0;
    for(auto& n:nodes)if(n.actor==actor&&move==n.skill&&std::find(learned.begin(),learned.end(),n.id)!=learned.end())
        rank=std::max(rank,n.level);
    if(!rank){clear();return;}
    U key=0;
    // The table has some 1900 rows, so remember where a move was.
    if(auto it=s.moveKey.find(move);it!=s.moveKey.end()&&s.costs.count(it->second)&&Name(m,it->second)==move)key=it->second;
    else for(auto& pair:s.costs)if(Name(m,pair.first)==move){key=s.moveKey[move]=pair.first;break;}
    if(!key){clear();return;}
    std::array<U,4> current{},check{};
    auto read=[&](auto& a){return h->read_memory(h->userdata,addr,a.data(),count*8);};
    if(!read(current)){clear();return;}
    if(e.base!=addr||e.owner!=owner||e.pick!=pick||e.world!=world||e.key!=key||e.slots!=current){
        e={};e.base=addr;e.owner=owner;e.world=world;e.pick=pick;e.key=key;e.slots=current;cmd=0;
    }
    constexpr int order[]={1,2,0,3};
    auto index=[&](int j){return member?j:order[j];};
    int used=-1;
    for(int j=0;j<count;++j)if(current[index(j)]==key)used=j;
    bool canBuy=used<0&&s.purchase.quote.key&&s.purchase.lastPick==raw&&s.purchase.lastActor==actor&&chosen->level>rank;
    if(cmd==8&&canBuy){e.buy=true;e.open=true;e.slot=-1;e.quote=s.purchase.quote;}
    if(!e.open)e.buy=false;
    if(cmd==1&&used<0){e.open=true;e.slot=-1;}
    if(cmd==7){e.open=false;e.slot=-1;}
    if(e.open&&cmd>=2&&cmd<2+count)e.slot=cmd-2;
    bool failed=false;
    if(e.open&&e.buy){
        if(cmd==9&&used<0&&e.slot>=0&&e.slot<count){
            if(canBuy)EnsureRoom(s,m,save,actor,1);
            TreePurchase::Quote fresh;
            int dest=index(e.slot);
            bool safe=canBuy&&(!current[dest]||allowed(Name(m,current[dest])))&&ready()&&read(check)&&check==current&&
                QuoteSkill(s,m,save,*chosen,fresh)&&fresh==e.quote;
            bool paid=safe&&CommitSkill(s,m,*chosen,fresh);
            s.purchase.lastPick=-1;s.purchase.quote={};s.community.dirty=true;
            s.purchase.feedback=90;s.purchase.feedbackPick=raw;s.purchase.feedbackActor=actor;s.purchase.feedbackSave=save;
            s.purchase.success=false;
            if(paid){
                auto now=Names(m,base+0x100);
                if(std::find(now.begin(),now.end(),chosen->id)!=now.end()){
                    s.purchase.success=true;rank=chosen->level;cmd=6;
                }
            }
            if(!s.purchase.success){e.open=false;e.slot=-1;cmd=0;}
            e.buy=false;canBuy=false;
        }else if(cmd==6)cmd=0;
    }
    PubI(h,"kk.eBuy",e.open&&e.buy);
    PubI(h,"kk.eCombo",canBuy);
    if(e.open&&cmd==6&&used<0&&e.slot>=0&&e.slot<count){
        int pos=index(e.slot);
        auto after=current;
        after[pos]=key;
        auto write=[&](const auto& a){return h->write_memory(h->userdata,addr,a.data(),count*8);};
        if((!current[pos]||allowed(Name(m,current[pos])))&&ready()&&read(check)&&check==current){
            bool sent=write(after);
            bool verified=read(check);
            if(!verified)verified=read(check);
            if(sent&&verified&&check==after){used=e.slot;e.slots=after;}
            else if(verified&&check==after&&ready())write(current);
        }
        failed=used<0;e.open=false;e.slot=-1;
        e.outcome=failed?2:1;e.age=30;
    }
    PubI(h,"kk.eShow",1);PubI(h,"kk.eOpen",e.open);PubI(h,"kk.ePick",used<0);
    PubT(h,"kk.eLabel",Text(246,57,26,'c',used>=0?"B5F46B":"FFF4D6","-",
        used>=0?"Equipped: slot "+to_string(used+1):failed?"Retry":"Equip Lv. "+to_string(rank)));
    if(cmd==6||cmd==9)s.touch.dirty=true;
    if(!e.open)return;
    PubT(h,"kk.eTitle",Msg(726,72,40,'l',"FFDA57","-",chosen->title));
    PubT(h,"kk.eRank",Text(340,72,30,'r',"FFF4D6","-",string(e.buy?"Learn":member?"Support":"Super Attack")+"   /   Lv. "+to_string(e.buy?chosen->level:rank)));
    PubI(h,"kk.eCount",count);PubI(h,"kk.eSlot",e.slot+1);
    for(int j=0;j<count;++j){
        U value=current[index(j)];
        string id=Name(m,value),title=SkillRow(id);
        for(auto& n:nodes)if(n.actor==actor&&id==n.skill&&*n.title){title=n.title;break;}
        string custom=value?"":"Empty";
        if(id=="C001A_S_SKL019")custom="Transcendent Kamehameha";
        if(id=="C002A_S_SKL002_LB")custom="Ultimate Rapid-Fire Ki Wave";
        if(id=="C028A_S_SKL006_LB")custom="Limit Breaker Masenko";
        PubT(h,"kk.eName"+to_string(j),custom.empty()?Msg(467,89,31,'l',"FFF4D6","-",title):Text(467,89,31,'l',"FFF4D6","-",custom));
    }
    string note=e.slot<0?"Choose a slot":string(current[index(e.slot)]?"Replace the attack in slot ":"Equip in empty slot ")+to_string(e.slot+1)+"?";
    if(e.buy&&e.slot>=0){
        note="Slot "+to_string(e.slot+1)+"    /";
        const char* colors[]={"blue","red","green","rainbow","white","pure white"};
        for(int j=0;j<6;++j)if(chosen->cost[j])note+="   "+to_string(chosen->cost[j])+" "+colors[j];
    }
    PubT(h,"kk.eNote",Text(1030,74,33,'c',"FFDA57","-",note));
}
