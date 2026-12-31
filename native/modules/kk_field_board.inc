// v1.70 field edits. Reconstruct both states before changing any live data.
bool FieldReady(const Mem& m,U save){
    auto h=m.h;
    if(!h->write_memory || !(h->capabilities&EDEN_DSMOD_CAP_WRITE_MEMORY) ||
       !Mem::Heap(save)||I(h,"pc.top")!=0||!Mem::Heap(I(h,"pc.field"))||
       !Mem::Heap(I(h,"ue.pawn"))||I(h,"fight.hero")!=I(h,"ue.pawn")||
       I(h,"fight.world")!=I(h,"ue.world")||I(h,"fight.count")!=0||
       !NoFoe(h)||!(F(h,"fight.hp")>0))return false;
    U p=I(h,"ue.world");
    for(int offset:{0x170,0x1ed8,0x100}){
        if(!Mem::Heap(p))return false;
        p=m.P(p+offset);
    }
    return p==save;
}
// Replaces whole boards in one transaction. want[0] is the open board. A member who changes boards needs
// both of them in the list. Everything the game derives from a board is written with it, or nothing is.
bool BoardEdit(Instance& s,const Mem& m,const std::vector<CommunityState::Grid>& want,string& why){
    auto& c=s.community;
    auto fail=[&](const char* t="The board changed. Try again"){why=t;return false;};
    if(want.empty()||want.size()>2||want[0].board!=c.board||c.board<0||c.board>=7||
       int(I(m.h,"@flag:communityView"))!=c.board)return fail();
    if(!FieldReady(m,c.save)||c.widget)return fail("Return to the field to change the board");
    if(c.blocked)return fail("Load your save again without saving");
    int before[7][32]{},after[7][32]{},was[160],now[160];
    std::fill_n(was,160,-1);std::fill_n(now,160,-1);
    for(int k=0;k<7;++k){
        if(boards[k].count>31)return fail();
        for(int t=0;t<boards[k].count;++t){
            uint32_t n;
            if(!m.Read(c.save+0x95628+(k+1)*0x204+4*t,n)||n>=160||n!=unsigned(c.ids[k][t])||(n&&was[n]>=0))return fail();
            before[k][t]=after[k][t]=int(n);
            if(n)was[n]=k;
        }
    }
    bool touched[7]{};
    for(auto& g:want){
        if(g.board<0||g.board>=7||touched[g.board])return fail();
        touched[g.board]=true;std::copy_n(g.grid,boards[g.board].count,after[g.board]);
        if(before[g.board][0]!=boards[g.board].leader||after[g.board][0]!=before[g.board][0])return fail();
    }
    for(int k=0;k<7;++k)for(int t=0;t<boards[k].count;++t)if(int who=after[k][t]){
        if(who<0||who>=160||now[who]>=0||!Badge(who))return fail();
        now[who]=k;
    }
    struct Change{U addr,old,value;size_t size=4;};
    std::vector<Change> changes;
    auto plan=[&](U addr,uint32_t old,uint32_t value){
        uint32_t read;
        if(!m.Read(addr,read)||read!=old)return false;
        if(old!=value)changes.push_back({addr,old,value});
        return true;
    };
    int oldScore[7]{},newScore[7]{};
    for(int who=1;who<160;++who){
        const int a=was[who],z=now[who];
        if(!((a>=0&&touched[a])||(z>=0&&touched[z])))continue;
        U e=Data(m,c.save,who);
        const int home=a>=0?a:z;
        if(!Mem::Heap(e)||m.D(e+4)!=2||m.D(e+0x218)!=unsigned(who==boards[home].leader))return fail();
        auto points=[&](int k,int& out){
            float v;
            if(!m.Read(e+0x420+k*4,v)||!(v>=0&&v<=99900))return false;
            out=int(v/100);return true;
        };
        int had=0,has=0,index=0,p=0;
        for(const auto& link:links)for(int n:link.ids)if(n==who){
            const bool x=a>=0&&LinkGroup(boards[a],link,before[a]),y=z>=0&&LinkGroup(boards[z],link,after[z]);
            if(index>=128||!plan(e+0x21c+4*index,x,y))return fail();
            ++index;
            if(x)had+=link.value;
            if(y)has+=link.value;
            break;
        }
        if(!plan(e+0x18,had,has)||!plan(e+0x81c,a+1,z+1))return fail();
        if(a>=0){if(!points(a,p))return fail();oldScore[a]+=p+had;}
        if(z>=0){if(!points(z,p))return fail();newScore[z]+=p+has;}
    }
    U mgr=s.game.manager.ptr;
    if(!s.game.Alive(m,s.game.manager)||m.P(mgr+16)!=s.game.k_manager||
       !Mem::Heap(m.P(mgr+32))||m.P(mgr+32)!=m.P(I(m.h,"ue.world")+0x128)||
       m.P(mgr+0x178)==0||m.D(mgr+0x180)>160)return fail("The game is not ready yet. Try again");
    U roster=m.P(mgr+0x178);
    if(!Mem::Heap(roster))return fail();
    U names[160]{};
    for(unsigned n=0;n<m.D(mgr+0x180);++n){
        U obj=m.P(roster+8*n);
        if(!Mem::Heap(obj)||m.P(obj+32)!=mgr)continue;
        unsigned key=m.D(obj+0xa0)&65535;
        if(key>0&&key<160&&m.P(obj+0x98)==c.save+0x54618)names[key]=m.P(obj+0x38);
    }
    auto rank=[&](const Board& b,int score){
        int r=1;
        while(r<10&&score>=b.threshold[r-1])++r;
        return r;
    };
    U cells[7]{};int rose=0;
    for(auto& g:want){
        const int i=g.board;const auto& b=boards[i];
        U base=c.save+0x95620+(i+1)*0x204,board=m.P(mgr+0x188+i*8);
        if(!Mem::Heap(board)||m.P(board+32)!=mgr||m.ObjName(m.P(board+16))!="ATCommunityBoard"||
           m.D(board+0x110)!=unsigned(b.count)||!Mem::Heap(cells[i]=m.P(board+0x108)))return fail();
        for(int t=0;t<b.count;++t)
            if((before[i][t]&&!names[before[i][t]])||m.P(cells[i]+8*t)!=names[before[i][t]])return fail();
        const int prior=rank(b,oldScore[i]),next=rank(b,newScore[i]);
        if(prior!=next){
            // v1.70 uses a cached skill row on four boards and a rank alone on three.
            // Resolve the actual names on both sides, never assume absolute FName ids.
            static constexpr const char* classes[]={"ZFighters","Cooking","Training","Develop","Gods","Adult","Adventure"};
            static constexpr const char* rows[]={"ZFighter","","Training","","Gods","","Adventure"};
            U skill=m.P(mgr+0x1c0+8*i);
            const char* guard="This changes the rank. Use the game's own board";
            if(!Mem::Heap(skill)||m.P(skill+32)!=mgr||m.P(skill+0x28)!=board||
               m.ObjName(m.P(skill+16))!=string("ATCommunitySkill")+classes[i]||
               m.P(skill+0x30)!=mgr||m.D(skill+0x38)!=1||m.D(skill+0x40)!=1||
               m.D(skill+0x48)!=0||!plan(skill+0x3c,prior,next))return fail(guard);
            uint32_t key=m.D(skill+0x44);
            if(*rows[i]){
                auto row=[&](int r){return string("CommSkill")+rows[i]+"Rank"+(r<10?"0":"")+to_string(r);};
                int step=int(row(prior).size()+3)/2;
                uint32_t candidate=key+step*(next-prior);
                if(!key||(key>>16)!=(candidate>>16)||m.Name(key)!=row(prior)||m.Name(candidate)!=row(next)||
                   !plan(skill+0x44,key,candidate))return fail(guard);
            }else if(key)return fail(guard);
        }
        if(i==c.board&&next>prior)rose=next;
        if(!plan(board+0x11c,prior,next)||!plan(board+0x118,oldScore[i],newScore[i])||
           !plan(base+4,oldScore[i],newScore[i]))return fail();
        for(int t=1;t<b.count;++t)if(before[i][t]!=after[i][t]){
            if(after[i][t]&&!names[after[i][t]])return fail();
            changes.push_back({cells[i]+8*t,names[before[i][t]],names[after[i][t]],8});
            if(!plan(base+8+4*t,before[i][t],after[i][t]))return fail();
        }
    }
    auto live=[&]{
        if(!FieldReady(m,c.save))return false;
        for(auto& g:want)if(m.P(m.P(mgr+0x188+g.board*8)+0x108)!=cells[g.board])return false;
        return true;
    };
    if(changes.empty()||!live())return fail();
    auto h=m.h;
    size_t done=0;
    for(auto& ch:changes){
        U current=0;
        if(!h->read_memory(h->userdata,ch.addr,&current,ch.size)||current!=ch.old||
           !h->write_memory(h->userdata,ch.addr,&ch.value,ch.size))break;
        ++done;
    }
    bool ok=done==changes.size()&&live();
    for(auto& ch:changes){
        U current=0;
        if(!h->read_memory(h->userdata,ch.addr,&current,ch.size)||current!=ch.value)ok=false;
    }
    if(!ok){
        while(done){
            auto& ch=changes[--done];
            U current=0;
            if(h->read_memory(h->userdata,ch.addr,&current,ch.size)&&current==ch.value)h->write_memory(h->userdata,ch.addr,&ch.old,ch.size);
        }
        for(auto& ch:changes){
            U current=0;
            if(!h->read_memory(h->userdata,ch.addr,&current,ch.size)||current!=ch.old){c.blocked=true;return fail("Load your save again without saving");}
        }
        return fail("Nothing was changed. Try again");
    }
    c.before.clear();c.after.clear();
    for(auto& g:want){
        CommunityState::Grid x,y;x.board=y.board=g.board;
        std::copy_n(before[g.board],32,x.grid);std::copy_n(after[g.board],32,y.grid);
        std::copy_n(after[g.board],32,c.ids[g.board]);c.level[g.board]=newScore[g.board];
        c.before.push_back(x);c.after.push_back(y);
    }
    c.dirty=true;c.rose=rose;
    return true;
}
