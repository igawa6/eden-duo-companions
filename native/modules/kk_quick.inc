// Free-roam editing of v1.70 SkillSaveInfo. Never allocate, change unlocks,
// touch progression, or transfer skills between actors or between palettes.
bool FormNode(const progress::Node& n){
    return n.kind==2 || std::strstr(n.id,"_F_T") || std::strcmp(n.skill,"C001A_S_SKL018")==0;
}
// Who has the four Super Attacks and transformations to choose. The save keeps four attacks for everybody, but
// the game's own Skill Palette gives those who can only support just the two assists.
// The game's own answer is in CharacterDataTable: a row per fighter and outfit ("C006Ac01"), +8 can be played,
// +9 can be a support. Its party screen puts the "support only" sign on those with the second alone.
// The table never changes, so it is read once, a few rows in a tick.
void Roles(Instance& s,const game::Mem& m){
    using U=game::U;
    if(s.roleDone||!s.game.Alive(m,s.game.fighters))return;
    const U rows=m.P(s.game.fighters.ptr+0x30);const unsigned n=m.D(s.game.fighters.ptr+0x38);
    if(!game::Mem::Heap(rows)||!n||n>2048)return;
    if(rows!=s.roleRows){s.roleRows=rows;s.roleNext=0;s.role.clear();}
    for(int k=0;k<8&&s.roleNext<n;++k,++s.roleNext){
        U row[2]{};
        if(!m.Read(rows+24ull*s.roleNext,row)||!row[0]||!game::Mem::Heap(row[1]))continue;
        const auto id=m.Name(uint32_t(row[0]));
        if(id.size()!=8||id[0]!='C'||id.compare(5,3,"c01"))continue;
        uint8_t flags[2]{};
        if(m.Read(row[1]+8,flags)&&flags[0]<2&&flags[1]<2)s.role[id.substr(1,4)]=flags[0]|flags[1]<<1;
    }
    s.roleDone=s.roleNext>=n&&s.role.size()>40;
}
// 1 can be played, 2 can be a support, 3 both, 0 neither. -1 while the table has not been read.
int Role(Instance& s,const game::Mem& m,game::U records,int record){
    static constexpr const char* usual[]={"001A","002A","003A","006A","007A","008A","010A","011A","028A","028B","032A","036A","042A","043A"};
    if(!s.roleDone||record<0)return -1;
    std::string code;
    if(record<14)code=usual[record];
    else for(int at:{0,8,16,24,0xe0,0xe8}){   // the first move names its fighter: C078A_S_SKL001
        const auto pair=m.P(records+0x100+game::U(record)*0x300+game::U(at));
        if(!pair)continue;
        const auto id=m.Name(uint32_t(pair));
        if(id.size()>5&&id[5]=='_'){if(id[0]=='C')code=id.substr(1,4);break;}
    }
    const auto it=s.role.find(code);
    return it==s.role.end()?0:it->second;
}
bool HasPalette(Instance& s,const game::Mem& m,game::U records,int record){
    if(const int role=Role(s,m,records,record);role>=0)return role&1;
    // Until then: as seen in the game's Skill Palette.
    switch(record){
        case 3:case 4:case 5:case 6:case 9:case 10:case 11:return false;   // Krillin Yamcha Tien Chiaotzu Trunks(Kid) 18 Goten
    }
    if(record<14)return record>=0;
    for(auto& n:progress::nodes)if(n.actor==record)
        for(const char* code:{"C076","C108","C114","C121","C123"})if(!std::strncmp(n.skill,code,4))return false;
    return true;
}
// Some never transform: the game shows no such tab for them.
bool CanTransform(int record){
    for(auto& n:progress::nodes)if(n.actor==record&&FormNode(n))return true;
    return false;
}
void QuickEdit(Instance& s,const game::Mem& m,game::U save,int lead,int ally0,int ally1){
    using namespace progress;
    auto h=m.h;
    auto& q=s.quick;
    int pick=int(I(h,"@flag:slotPick"));
    auto page=h->get_text?h->get_text(h->userdata,"__page"):nullptr;
    bool team=page&&!std::strcmp(page,"character");
    int src=std::exchange(s.swapFrom,0),dst=std::exchange(s.swapTo,0);
    if(src&&team&&pick==0)pick=src;
    else dst=0;
    int which=Chosen(h);
    int who=(which==1&&ally0>=0)?1:(which==2&&ally1>=0)?2:0;
    const int actor=who==1?ally0:who==2?ally1:lead;
    U leadBase=team&&actor>=0&&Mem::Heap(save)?save+0x100+actor*0x300:0;   // the fighter shown
    if(s.formsBase!=leadBase||(leadBase&&s.ticks%90==0)){
        s.formsBase=leadBase;
        s.learnedForm=false;
        if(leadBase){
            auto known=Names(m,leadBase+0x100);
            for(const auto& n:nodes)if(n.actor==actor&&FormNode(n)&&
                std::find(known.begin(),known.end(),n.id)!=known.end()){s.learnedForm=true;break;}
        }
    }
    bool know=page&&!std::strcmp(page,"know");
    if(know)pick=int(I(h,"@flag:knowPick"));
    const bool support=!know&&pick>8,form=!know&&pick>4&&pick<=8;
    const int member=who;
    auto owner=U(I(h,!member?"fight.hero":member==1?"fight.ally0":"fight.ally1"));
    auto disable=[&](){q={};PubI(h,"kk.quick",0);};
    PubI(h,"kk.passEdit",0);
    if((!team&&!know)||!HasTree(actor)||!Mem::Heap(save)||!Mem::Heap(owner)){
        disable();return;
    }
    auto world=U(I(h,"ue.world"));
    U base=save+0x100+actor*0x300, addr=base+(know?0x110:support?0xe0:form?0x150:0);
    unsigned level=m.D(base+0x2c0);
    int count=know?std::clamp(int(level/10)+1,3,8):support?2:4;
    auto passiveTitle=[&](const string& id)->string{
        auto row=s.passiveTitles.find(id);
        if(row!=s.passiveTitles.end())return row->second;
        for(const auto& n:nodes)if(n.actor==actor&&id==n.skill&&*n.title)return n.title;
        for(const auto& n:nodes)if(id==n.skill&&*n.title)return n.title;
        return {};
    };
    if(know){
        auto& g=s.game;
        if(!g.Alive(m,g.passive)){
            g.passive={-1,0};s.passiveRows=0;s.passiveImage.clear();s.passives.clear();s.passiveTitles.clear();
        }else{
            U p=m.P(g.passive.ptr+48);
            unsigned n=m.D(g.passive.ptr+56);
            if((p!=s.passiveRows||s.ticks-s.passiveAt>=30)&&Mem::Heap(p)&&n&&n<=512){   // see Costs
                struct Row{U key,value,next;};
                std::vector<Row> rows(n);
                const bool got=h->read_memory(h->userdata,p,rows.data(),n*sizeof(Row));
                std::vector<U> now;for(auto& row:rows){now.push_back(row.key);now.push_back(row.value);}
                if(got)s.passiveAt=s.ticks;
                if(got&&(p!=s.passiveRows||now!=s.passiveImage)){
                    s.passiveImage=std::move(now);
                    s.passives.clear();
                    s.passiveTitles.clear();
                    for(auto& row:rows)if(row.key&&Mem::Heap(row.value)){
                        s.passives[row.key]=row.value;
                        auto name=PaletteString(m,row.value+8);
                        if(!name.empty())s.passiveTitles[Name(m,row.key)]=name;
                    }
                    s.passiveRows=p;
                }
            }
        }
        for(int i=0;i<count;i++){
            U id=m.P(addr+i*8);
            auto title=id?passiveTitle(Name(m,id)):"";
            PubT(h,"kk.pass"+to_string(i),title.empty()?Text(300,100,27,'l',"FFDA57","-",id?"Equipped":"Empty"):Msg(300,100,27,'l',"FFF4D6","-",title));
        }
    }
    if(!FieldReady(m,save)||m.ObjName(m.P(save+16))!="ATSaveGame"||!level||level>999||
        (know&&s.passives.empty())){disable();return;}
    PubI(h,"kk.passEdit",know);
    if(pick<1||pick>(know?count:10)||(!know&&!support&&who&&!HasPalette(s,m,save,actor))){disable();return;}
    auto table=know?s.passiveRows:s.skillRows;
    constexpr int displayToSave[4]={1,2,0,3};
    int pos=know?pick-1:support?pick-9:displayToSave[(pick-1)%4];
    std::array<U,8> current{};
    const size_t bytes=count*sizeof(U);
    auto read=[&](auto& a){return h->read_memory(h->userdata,addr,a.data(),bytes);};
    if(!read(current)||!m.D(base+0x2c0)||m.D(base+0x2c0)>999){disable();return;}
    auto allowed=[&](const string& id){
        if(know)return id.rfind("P_",0)==0&&!passiveTitle(id).empty();
        if(form){for(auto name:transformations)if(id==name)return true;}
        else for(auto name:attacks)if(id==name)return true;
        // Fighters from the stories sold separately: the moves of their own tree.
        if(actor>=12)for(auto& n:nodes)if(n.actor==actor&&id==n.skill)return form?n.kind==2:n.kind!=2&&n.kind!=4;
        return false;
    };
    // Some of those moves borrow another skill's name, which their tree knows.
    auto moveRow=[&](const string& id)->string{
        if(actor>=12)for(auto& n:nodes)if(n.actor==actor&&id==n.skill&&*n.title)return n.title;
        return SkillRow(id);
    };
    if(know) {
        auto title=passiveTitle(Name(m,current[pos]));
        PubT(h,"kk.passCurrent",title.empty()?Text(610,56,34,'l',"FFDA57","-","Empty"):Msg(610,56,34,'l',"FFF4D6","-",title));
    }
    auto choices=[&](){
        std::vector<QuickPalette::Choice> list;
        auto add=[&](U pair,int src){
            string id=Name(m,pair);
            if(pair&&!allowed(id))return false;
            string custom;
            if(id=="C001A_S_SKL018")custom="Potara";
            if(!pair)custom="Empty";
            if(id=="C001A_S_SKL019")custom="Transcendent Kamehameha";
            if(id=="C002A_S_SKL002_LB")custom="Ultimate Rapid-Fire Ki Wave";
            if(id=="C028A_S_SKL006_LB")custom="Limit Breaker Masenko";
            list.push_back({pair,src,custom.empty()?Msg(470,60,30,'l',"FFF6D6","s190900",know?passiveTitle(id):moveRow(id)):
                Text(470,60,30,'l',"FFF6D6","s190900",custom)});
            return true;
        };
        for(int i=0;i<count;++i){
            int j=(know||support)?i:displayToSave[i];
            if(j!=pos&&(current[j]||current[pos]))add(current[j],j);
        }
        // The assist slots share the fighter's acquired attack list.
        const auto& source=know?s.passives:s.costs;
        if(!source.empty()){
            auto learned=Names(m,base+0x100);
            std::map<string,U> ids;
            for(auto& row:source)ids.emplace(Name(m,row.first),row.first);
            std::vector<string> available;
            for(auto& node:nodes)if(node.actor==actor&&FormNode(node)==form&&allowed(node.skill)&&
                std::find(learned.begin(),learned.end(),node.id)!=learned.end())available.emplace_back(node.skill);
            // Extra learned rows (including DLC) need not be in the base map.
            // Intersect exact acquired node keys with the current runtime table.
            auto tree=s.game.treeTable;
            unsigned learnedCount=m.D(base+0x108);
            if(!form&&learnedCount&&learnedCount<=1024&&s.game.Alive(m,tree)){
                U a=m.P(base+0x100),p=m.P(tree.ptr+48);
                unsigned n=m.D(tree.ptr+56);
                if(n&&n<=4096&&Mem::Heap(a)&&Mem::Heap(p)){
                    struct Row{U key,data,hash;};
                    std::vector<Row> rows(n);
                    std::vector<U> keys(learnedCount);
                    if(h->read_memory(h->userdata,p,rows.data(),n*sizeof(Row))&&
                       h->read_memory(h->userdata,a,keys.data(),learnedCount*sizeof(U))){
                        std::sort(keys.begin(),keys.end());
                        for(auto row:rows)if(row.key&&Mem::Heap(row.data)&&std::binary_search(keys.begin(),keys.end(),row.key)){
                            U pair=m.P(row.data+0x1c);
                            if(!pair||!source.count(pair))continue;
                            auto name=Name(m,pair);
                            if(allowed(name))available.push_back(name);
                        }
                    }
                }
            }
            for(const auto& skill:available){
                auto it=ids.find(skill);
                if(it==ids.end())continue;
                U id=it->second;
                if(know){
                    auto data=source.at(id);
                    // The native menu prevents combining two passives in one group.
                    auto group=m.D(data+0x60);
                    bool conflict=false;
                    for(int j=0;j<count;++j)if(j!=pos&&current[j]){
                        auto row=source.find(current[j]);
                        if(row==source.end()||(group&&m.D(row->second+0x60)==group)||
                           (Name(m,id).rfind("P_Z20",0)==0&&Name(m,current[j]).rfind("P_Z20",0)==0))conflict=true;
                    }
                    if(conflict)continue;
                }
                if(std::find(current.begin(),current.end(),id)==current.end())add(id,-1);
                ids.erase(it);
            }
        }
        return list;
    };
    if(dst){
        int other=support?dst-9:displayToSave[(dst-1)%4];
        auto after=current,check=current;
        std::swap(after[pos],after[other]);
        if(current[pos]&&allowed(Name(m,current[pos]))&&(!current[other]||allowed(Name(m,current[other])))&&
           FieldReady(m,save)&&read(check)&&check==current){
            auto write=[&](auto& data){return h->write_memory(h->userdata,addr,data.data(),bytes);};
            bool sent=write(after);
            bool verified=read(check);
            if(!verified)verified=read(check);
            if(verified&&(!sent||check!=after)&&check!=current){
                bool ours=true;
                for(int t=0;t<count;++t)if(check[t]!=current[t]&&check[t]!=after[t])ours=false;
                if(ours&&FieldReady(m,save)){write(current);read(check);}
            }
        }
        disable();return;
    }
    if(q.base!=addr||q.slot!=pick||q.owner!=owner||q.world!=world||q.table!=table||q.before!=current){
        q={};
        if(current[pos]&&!allowed(Name(m,current[pos]))){disable();return;}
        q.table=table;q.base=addr;q.slot=pick;q.owner=owner;q.world=world;q.before=current;
        q.choices=choices();
    }
    int cmd=std::exchange(q.request,0);
    int pages=std::max(1,int(q.choices.size()+5)/6);
    if((cmd&&cmd!=9)||(q.statusTicks>0&&!--q.statusTicks))q.status.clear();
    if(cmd==5||cmd==6){q.page=(q.page+pages+(cmd==5?-1:1))%pages;q.selected=-1;}
    // Six rows: 1 to 4, then 10 and 11 (5 to 9 are the buttons).
    if(cmd==10||cmd==11||(cmd>=1&&cmd<=4)){const int row=cmd>9?cmd-6:cmd-1;if(q.page*6+row<int(q.choices.size()))q.selected=q.page*6+row;}
    if(cmd==7&&current[pos])q.selected=-2;
    if(cmd==8)q.selected=-1;
    if(cmd==9&&q.selected!=-1){
        auto after=current;
        bool ok=true;
        if(q.selected==-2)after[pos]=0;
        else{
            auto choice=q.choices[q.selected];
            if(choice.source>=0)std::swap(after[pos],after[choice.source]);
            else{
                auto fresh=choices();
                ok=std::any_of(fresh.begin(),fresh.end(),[&](const auto& c){return c.id==choice.id&&c.source==-1;});
                after[pos]=choice.id;
            }
        }
        std::array<U,8> check{};
        auto write=[&](const auto& data){return h->write_memory(h->userdata,addr,data.data(),bytes);};
        q.status="Selection changed. Try again.";
        if(ok&&after!=current&&FieldReady(m,save)&&read(check)&&check==current){
            bool sent=write(after);
            bool verified=read(check);
            if(sent&&verified&&check==after){
                current=q.before=after;q.choices=choices();q.page=0;
                pages=std::max(1,int(q.choices.size()+5)/6);
                q.status=know?"Know-How updated":"Palette updated";q.statusTicks=90;
            }else{
                if(verified&&check==after){write(current);verified=read(check);}
                q.status=verified&&check==current?"No change applied":"Check palette before saving";
            }
        }
        q.selected=-1;
    }
    PubI(h,"kk.quick",1);
    PubI(h,"kk.quickConfirm",q.selected!=-1);
    PubI(h,"kk.quickMore",pages>1);
    PubI(h,"kk.quickRemove",current[pos]!=0);
    auto label=[&](string key,string value,int w,int height,int px){
        PubT(h,"kk.quick"+key,Text(w,height,px,'l',"FFE98A","-",value));
    };
    PubI(h,"kk.quickSel",q.selected>=0?q.selected%6+1:0);
    for(int i=0;i<6;++i){
        int j=q.page*6+i;
        string key=to_string(i);
        bool on=j<int(q.choices.size());
        PubI(h,"kk.quickOn"+key,on);
        if(!on)continue;
        auto& c=q.choices[j];
        int slot=c.source<0?0:(support||know)?c.source+1:int(std::find(displayToSave,displayToSave+4,c.source)-displayToSave)+1;
        PubT(h,"kk.quickName"+key,c.label);
        PubT(h,"kk.quickHint"+key,Text(110,60,24,'r',"FFE98A","s190900",slot?"Slot "+to_string(slot):""));
    }
    PubT(h,"kk.quickPage",Text(560,46,28,'l',"FFF3B8","s190900",!q.status.empty()?q.status:(know?"Know-How":support?"Support Attacks":form?"Transformations":"Super Attacks")+string(pages>1?"    "+to_string(q.page+1)+" / "+to_string(pages):"")));
    if(q.selected!=-1){
        bool remove=q.selected==-2;
        bool swap=!remove&&q.choices[q.selected].source>=0;
        label("Prompt",remove?"This slot will be empty.":swap?"The two slots trade places.":"Goes into slot "+to_string(know?pick:support?pick-8:(pick-1)%4+1)+".",480,50,27);
        U key=remove?current[pos]:q.choices[q.selected].id;
        string id=Name(m,key),title=know?passiveTitle(id):SkillRow(id);
        for(auto& n:nodes)if(n.actor==actor&&id==n.skill&&*n.title){title=n.title;break;}
        PubT(h,"kk.quickDesc",key?"module:kk:desc:"+title:"");
        float cost=0;
        if(!know&&!support&&s.costs.count(key))m.Read(s.costs.at(key)+0x1c,cost);
        label("Cost",cost>0&&cost<=100000?"Ki "+to_string(int(std::ceil(cost))):"",480,50,29);
        PubT(h,"kk.quickTarget",remove?Text(470,60,30,'l',"FFF6D6","s190900","Unequip"):q.choices[q.selected].label);
    }
}
