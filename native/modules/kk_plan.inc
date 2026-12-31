// v1.70 free-roam skill purchases, by the rules of the game's own tree
// (main+0x112A7B0 state, main+0x1429028 purchase). Only transfer an existing,
// eligible FName between the two arrays. Never allocate or grant gated skills.
bool QuoteSkill(Instance& s,const Mem& m,U save,const Node& n,TreePurchase::Quote& q,U pendingParent=0){
    q={};
    if(!m.h->write_memory||!FieldReady(m,save)||n.actor<0||n.actor>=40||m.ObjName(m.P(save+16))!="ATSaveGame")return false;
    q.world=I(m.h,"ue.world");q.pawn=I(m.h,"ue.pawn");q.save=save;
    U base=q.base=save+0x100+n.actor*0x300;
    q.level=m.D(base+0x2c0);
    q.purse=Purse(s.story.story);
    if((n.actor<12)!=(q.purse==0))return false;
    if(!q.level||q.level>999||q.level<unsigned(n.need)||!m.Read(OrbsAt(save,q.purse),q.wallet))return false;
    auto load=[&](U addr,TreePurchase::List& l,std::vector<U>& v){
        if(!m.Read(addr,l)||!Mem::Heap(l.data)||!l.count||l.count>l.capacity||l.capacity>1024)return false;
        v.resize(l.count);
        return !!m.h->read_memory(m.h->userdata,l.data,v.data(),v.size()*8);
    };
    if(!load(base+0xf0,q.open,q.options)||!load(base+0x100,q.learned,q.owned)||
       !(q.open.data+8*q.open.capacity<=q.learned.data||q.learned.data+8*q.learned.capacity<=q.open.data))return false;
    for(auto key:q.options)if(Name(m,key)==n.id){if(q.key)return false;q.key=key;}
    auto has=[](const auto& a,U v){return std::find(a.begin(),a.end(),v)!=a.end();};
    if(!q.key||has(q.owned,q.key))return false;

    const auto table=s.game.treeTable;
    if(!s.game.Alive(m,table)||m.ObjName(table.ptr)!="DT_SkillTree")return false;
    auto p=m.P(table.ptr+48);
    unsigned count=m.D(table.ptr+56);
    if(!Mem::Heap(p)||!count||count>4096)return false;
    struct Row { U key,data,hash; };
    std::vector<Row> rows(count);
    if(!m.h->read_memory(m.h->userdata,p,rows.data(),count*sizeof(Row)))return false;
    auto row=std::find_if(rows.begin(),rows.end(),[&](auto r){return r.key==q.key;});
    if(row==rows.end()||!Mem::Heap(row->data))return false;
    U a=row->data;
    if(Name(m,m.P(a+0x1c))!=n.skill||m.D(a+0x24)!=unsigned(n.level)||
       m.D(a+0x50)!=unsigned(n.need))return false;
    // The orbs that are charged must be those of the story this skill belongs to.
    static constexpr const char* stories[]={"","DLC_Trunks","DLC_Story_04","DLC_Story_05","DLC_Story_06","DLC_Story_07","DLC_Story_08"};
    if(q.purse&&Name(m,m.P(a+0x84))!=stories[q.purse])return false;
    for(int i=0;i<3;++i){
        U prereq;
        if(!m.Read(a+0x28+8*i,prereq)||(prereq&&prereq!=pendingParent&&!has(q.owned,prereq)))return false;
    }
    // The game buys any paid row in its open list once the prerequisites, level
    // and orbs are there. It never looks at the next skill, which can still
    // wait for the story.
    bool paid=false;
    constexpr int offsets[]={0x6c,0x68,0x70,0x74,0x78,0x7c};
    for(int i=0;i<6;++i){
        unsigned cost;
        if(!m.Read(a+offsets[i],cost)||cost!=unsigned(n.cost[i])||q.wallet[i]>999999||cost>q.wallet[i])return false;
        paid|=cost!=0;
    }
    if(!paid)return false;
    return true;
}

struct Changes {
    struct Change {U addr;std::vector<uint8_t> before,after;};
    std::vector<Change> list;
    void plan(U addr,const void* before,const void* after,size_t len){
        auto b=static_cast<const uint8_t*>(before),a=static_cast<const uint8_t*>(after);
        // The host takes at most 64 bytes per write.
        for(size_t i=0;i<len;i+=64){
            const size_t n=std::min<size_t>(64,len-i);
            if(std::memcmp(b+i,a+i,n))list.push_back({addr+i,{b+i,b+i+n},{a+i,a+i+n}});
        }
    }
    // Write everything or put it all back.
    template<class Same> bool apply(Instance& s,const Mem& m,Same same){
        auto h=m.h;
        auto equals=[&](U addr,const auto& buf){
            std::vector<uint8_t> bytes(buf.size());
            return h->read_memory(h->userdata,addr,bytes.data(),bytes.size())&&bytes==buf;
        };
        auto put=[&](U addr,const auto& buf){return h->write_memory(h->userdata,addr,buf.data(),buf.size());};
        if(!same())return false;
        size_t attempted=0;
        bool ok=true;
        for(auto& c:list){
            if(!equals(c.addr,c.before)){ok=false;break;}
            ++attempted;
            if(!put(c.addr,c.after)){ok=false;break;}
        }
        if(ok&&same()&&std::all_of(list.begin(),list.end(),[&](const Change& c){return equals(c.addr,c.after);}))return true;
        while(attempted){
            auto& c=list[--attempted];
            if(same()&&equals(c.addr,c.after))put(c.addr,c.before);
            if(!equals(c.addr,c.before))s.purchase.blocked=true;
        }
        return false;
    }
};
// A main story gate is behind the player once a later main quest is current.
bool GatePassed(const Mem& m,U save,U gate){
    if(!gate)return true;
    const string id=Name(m,gate);
    if(id.rfind("DLC_",0)==0){  // those stories have their own order: the event itself must be done
        auto done=Names(m,save+0x50898);
        return std::find(done.begin(),done.end(),id)!=done.end();
    }
    const string now=Name(m,m.P(save+0x51458));
    return id.size()>13&&now.size()>13&&id.find("_EVT_MAIN_")==3&&now.find("_EVT_MAIN_")==3&&id<now;
}
struct TreeRows {
    struct Row {U key,data,hash;};
    std::vector<Row> rows;
    bool load(const Instance& s,const Mem& m){
        const auto table=s.game.treeTable;
        if(!s.game.Alive(m,table)||m.ObjName(table.ptr)!="DT_SkillTree")return false;
        auto p=m.P(table.ptr+48);unsigned count=m.D(table.ptr+56);
        if(!Mem::Heap(p)||!count||count>4096)return false;
        rows.resize(count);
        return m.h->read_memory(m.h->userdata,p,rows.data(),count*sizeof(Row));
    }
    U find(U key)const{for(auto& r:rows)if(r.key==key)return Mem::Heap(r.data)?r.data:0;return 0;}
};
// Would the game's refresh list this row? Same test as its own tree.
bool Lists(const Mem& m,U save,U row,unsigned level,const std::vector<U>& open,const std::vector<U>& owned,U passed=0,U story=0){
    std::array<uint32_t,6> cost{};
    if(!Mem::Heap(row)||m.D(row+0x50)>level||m.P(row+0x84)!=story||!m.Read(row+0x68,cost)||
       std::all_of(cost.begin(),cost.end(),[](auto c){return !c;})||(m.P(row+0x40)!=passed&&!GatePassed(m,save,m.P(row+0x40))))return false;
    for(int i=0;i<3;++i){
        U pre=m.P(row+0x28+8*i);
        if(pre&&std::find(open.begin(),open.end(),pre)==open.end()&&std::find(owned.begin(),owned.end(),pre)==owned.end())return false;
    }
    return true;
}

bool CommitSkill(Instance& s,const Mem& m,const Node& n,const TreePurchase::Quote& q){
    if(q.learned.count>=q.learned.capacity)return false;
    Changes c;
    U tail=q.learned.data+8*q.learned.count,old;
    if(!m.Read(tail,old))return false;
    c.plan(tail,&old,&q.key,8);
    auto remaining=q.options;
    remaining.erase(std::find(remaining.begin(),remaining.end(),q.key));
    // The game refreshes its open list after each purchase. List what this
    // skill leads to, as far as the current allocation has room.
    TreeRows table;
    if(table.load(s,m)){
        auto owned=q.owned;owned.push_back(q.key);
        const U own=table.find(q.key);
        const U gate=own?m.P(own+0x40):0,story=own?m.P(own+0x84):0;
        for(auto& e:successors)if(!std::strcmp(n.id,e.parent)&&q.level>=unsigned(e.level)&&remaining.size()<q.open.capacity){
            for(auto& r:table.rows)if(r.key&&Name(m,r.key)==e.child){
                bool listed=std::find(remaining.begin(),remaining.end(),r.key)!=remaining.end()||
                    std::find(owned.begin(),owned.end(),r.key)!=owned.end();
                // This skill's own event has passed, or it would not be open.
                if(!listed&&Lists(m,q.save,r.data,q.level,remaining,owned,gate,story))remaining.push_back(r.key);
                break;
            }
        }
    }
    std::vector<U> before(std::max(q.options.size(),remaining.size()));
    if(!m.h->read_memory(m.h->userdata,q.open.data,before.data(),before.size()*8)||
       !std::equal(q.options.begin(),q.options.end(),before.begin()))return false;
    c.plan(q.open.data,before.data(),remaining.data(),remaining.size()*8);
    auto wallet=q.wallet;
    for(int i=0;i<6;++i)wallet[i]-=n.cost[i];
    c.plan(OrbsAt(q.save,q.purse),q.wallet.data(),wallet.data(),sizeof wallet);
    uint32_t left=uint32_t(remaining.size()),total=q.learned.count+1;
    c.plan(q.base+0xf8,&q.open.count,&left,4);
    c.plan(q.base+0x108,&q.learned.count,&total,4);
    if(m.D(q.base+0xf8)!=q.open.count||m.D(q.base+0x108)!=q.learned.count)return false;
    return c.apply(s,m,[&](){return FieldReady(m,q.save)&&m.P(q.base+0xf0)==q.open.data&&m.P(q.base+0x100)==q.learned.data&&
        U(I(m.h,"ue.world"))==q.world&&U(I(m.h,"ue.pawn"))==q.pawn;});
}

#include "kk_room.inc"
// Resolve dependencies by ID, including links outside the current 5x5 page.
struct PathPlan {
    std::vector<const Node*> steps;
    std::map<string,int> seen;
    bool complete=true;
    void visit(const Node& n,const std::vector<string>& owned){
        if(std::find(owned.begin(),owned.end(),n.id)!=owned.end())return;
        int& mark=seen[n.id];
        if(mark==1){complete=false;return;}
        if(mark==2)return;
        mark=1;
        for(auto& edge:successors)if(!std::strcmp(edge.child,n.id)){
            const Node* p=nullptr;
            for(auto& a:nodes)if(a.actor==n.actor&&!std::strcmp(a.id,edge.parent)){p=&a;break;}
            if(p)visit(*p,owned);
            else if(std::find(owned.begin(),owned.end(),edge.parent)==owned.end())complete=false;
        }
        steps.push_back(&n);mark=2;
    }
};
int nodePick(const Node* n){return n?n->page*100+n->cell+1:0;}
void UpgradeList(Instance& s,const Mem& m,U save,int actor,const std::vector<string>& learned){
    struct Entry{const Node* target;string status;bool ready;string key;};
    std::vector<Entry> list;
    for(int i=0;i<4;++i){
        string move=Name(m,m.P(save+0x100+actor*0x300+i*8));
        if(move.empty())continue;
        int level=0;const Node *target=nullptr,*last=nullptr;
        for(auto& n:nodes)if(n.actor==actor&&move==n.skill){
            if(!last||last->level<n.level)last=&n;
            if(std::find(learned.begin(),learned.end(),n.id)!=learned.end())level=std::max(level,n.level);
        }
        if(!last){list.push_back({nullptr,"No tree upgrade",false,move});continue;}
        for(auto& n:nodes)if(n.actor==actor&&move==n.skill&&n.level>level&&(!target||n.level<target->level))target=&n;
        TreePurchase::Quote q;
        bool ready=target&&QuoteSkill(s,m,save,*target,q);
        string status=target?(ready?"Ready for Lv. "+to_string(target->level):target->need>int(m.D(save+0x100+actor*0x300+0x2c0))?"Requires Lv. "+to_string(target->need):"See what it needs"):"Max level";
        list.push_back({target?target:last,status,ready,move});
    }
    std::stable_sort(list.begin(),list.end(),[](auto& a,auto& b){return a.ready>b.ready;});
    s.progressInts["kk.upCount"]=list.size();
    for(int i=0;i<4;++i){
        auto k=to_string(i);
        s.progressInts["kk.upPick"+k]=i<int(list.size())?nodePick(list[i].target):0;
        if(i>=int(list.size()))continue;
        auto& e=list[i];
        s.progressText["kk.upName"+k]=e.key=="C001A_S_SKL019"?Text(605,83,32,'l',"FFF4D6","-","Transcendent Kamehameha"):Msg(605,83,34,'l',"FFF4D6","-",e.target?e.target->title:SkillRow(e.key));
        s.progressText["kk.upState"+k]=Text(349,83,29,'r',e.ready?"B5F46B":"FFDA57","-",e.status);
    }
}
void Budget(Instance& s,const Mem& m,U save,const Node& n,const PathPlan& path){
    auto& b=s.purchase;
    auto& t=s.progressText;auto& v=s.progressInts;
    int total[6]{},row=0;bool shortfall=false;
    bool full=path.complete&&!path.steps.empty()&&path.steps.size()<=2&&!b.blocked;
    std::vector<TreePurchase::Quote> quotes;
    for(auto p:path.steps){
        for(int j=0;j<6;++j)total[j]+=p->cost[j];
        TreePurchase::Quote q;
        if(full&&QuoteSkill(s,m,save,*p,q,quotes.empty()?0:quotes.front().key))quotes.push_back(q);
        else full=false;
    }
    for(int j=0;j<6;++j)if(total[j]){
        int wallet=m.D(OrbsAt(save,Purse(s.story.story))+4*j),left=wallet-total[j];
        if(left<0){full=false;shortfall=true;}
        string k=to_string(row++);
        t["kk.coin"+k]="module:kk:x:AT/Content/Art/UI/Icon_Item/Tex/Icon_Item:@"+to_string(136*j)+",952,136,136:=48,48";
        static const char* colors[]={"Blue","Red","Green","Rainbow","White","Pure white"};
        t["kk.color"+k]=Text(210,54,28,'l',"FFF4D6","-",colors[j]);
        t["kk.have"+k]=Text(206,54,30,'r',"FFF4D6","-",to_string(wallet));
        string cost=to_string(total[j]);
        if(path.steps.size()==2)cost=to_string(path.steps[0]->cost[j])+" + "+to_string(path.steps[1]->cost[j])+" = "+cost;
        t["kk.pay"+k]=Text(317,54,path.steps.size()==2?26:30,'r',"FFF4D6","-",cost);
        t["kk.left"+k]=Text(237,54,30,'r',left<0?"FFAB79":"B5F46B","-",left<0?"Need "+to_string(-left):to_string(left));
    }
    v["kk.stepsShown"]=row<=4?int(std::min<size_t>(2,path.steps.size())):0;
    for(int i=0;i<v["kk.stepsShown"];++i){
        auto p=path.steps[i];
        string k=to_string(i);
        t["kk.stepName"+k]=Msg(352,62,26,'l',"FFF4D6","-",p->title);
        t["kk.stepLv"+k]=Text(140,62,26,'r',"FFDA57","-","Lv. "+to_string(p->level));
    }
    v["kk.costRows"]=row;
    v["kk.pathSize"]=path.steps.size();
    v["kk.firstStep"]=path.steps.empty()?0:nodePick(path.steps.front());
    t["kk.pathTitle"]=Msg(730,76,38,'l',"FFDA57","-",n.title);
    t["kk.pathStatus"]=Text(350,76,30,'r',"FFF4D6","-",path.steps.empty()?"Learned":to_string(path.steps.size())+(path.steps.size()==1?" step":" steps")+"   /   Lv. "+to_string(n.level));
    bool held=b.command==4;
    if(held){
        b.command=0;
        bool match=full&&b.plan==quotes&&b.goal==nodePick(&n)&&!I(m.h,"pc.top")&&!I(m.h,"fight.count");
        b.result=1;
        if(match&&EnsureRoom(s,m,save,n.actor,int(quotes.size())))for(size_t i=0;i<quotes.size();++i){
            auto expected=quotes[i];
            if(i){
                expected.owned.push_back(quotes[0].key);
                for(int j=0;j<6;++j)expected.wallet[j]-=path.steps.front()->cost[j];
            }
            TreePurchase::Quote fresh;
            if(!QuoteSkill(s,m,save,*path.steps[i],fresh)||!(fresh==expected)||!CommitSkill(s,m,*path.steps[i],fresh))break;
            ++b.result;
        }
        b.plan.clear();s.community.dirty=true;
        return;
    }
    if(b.goal!=nodePick(&n))b.result=0;
    b.goal=nodePick(&n);
    b.plan=full?quotes:std::vector<TreePurchase::Quote>{};
    v["kk.pathReady"]=full?quotes.size():0;
    t["kk.pathNote"]=Text(596,78,28,'l',(b.blocked||shortfall)?"FFAB79":"B5F46B","-",
        b.blocked?"Reload without saving":s.room.failed?"Learn it in the game's menu":b.result==1?"No change. Check requirements.":b.result>1?
        (path.steps.empty()?"Upgrade learned!":"One level learned. Review the next step."):
        path.steps.empty()?"Already learned":full?"Ready to learn":shortfall?"Not enough Z Orbs":path.steps.size()>1?"Check the first requirement":"Check requirements in the tree");
}
