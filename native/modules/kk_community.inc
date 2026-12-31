struct Link { const char* name; int number,value,ids[6]; };
#include "kk_links.inc"
const Emblem* Badge(int id){
    for(const auto& e:emblems)if(e.serial==id)return &e;
    return nullptr;
}
U Data(const Mem& m,U save,int id){
    if(!save||id<1||id>141)return 0;
    if(id<128)return save+0x54620+id*0x820;
    U arr=save+0x54618+0x71208;
    if(m.D(arr+8)<=unsigned(id-128)||m.D(arr+8)>128||!Mem::Heap(m.P(arr)))return 0;
    return m.P(arr)+(id-128)*0x820;
}
// Use the transient board while the game is editing. Its SaveGame copy lags the menu.
U BoardWidget(Instance& s,const Mem& m){
    auto& g=s.game;
    U top=U(I(m.h,"pc.top"));
    if(!Mem::Heap(top)||I(m.h,"pc.topVis")!=1||!g.Alive(m,g.community))return 0;
    U w=g.community.ptr;
    if(m.P(w+0x618)!=top || m.P(w+16)!=g.k_community)return 0;
    U ctrl=m.P(w+0xe0),view=m.P(w+0x210);
    if(!Mem::Heap(ctrl)||!Mem::Heap(view)||!m.D(ctrl+8)||!m.D(view+8))return 0;
    return w;
}
int LinkGroup(const Board& b,const Link& l,const int* grid){
            int bits=0;
            for(int who:l.ids)if(who){
                int t=0;while(t<b.count&&grid[t]!=who)++t;
                if(t==b.count)return 0;
                bits|=1<<t;
            }
            int joined=bits&-bits;
            for(int pass=0;pass<6;++pass)for(int t=0;t<b.count;++t)if(joined&(1<<t))joined|=bits&b.slots[t].links;
            return joined==bits?bits:0;
        }
constexpr const char* boardNames[]={"Z Warrior","Cooking","Training","Development","Gods","Adult","Adventure"};
int Points(const Mem& m,U save,int id,int board){
    float v=0;U e=Data(m,save,id);
    if(!e||!m.Read(e+0x420+board*4,v)||!(v>=0&&v<=99900))return 0;
    return int(v/100);
}
int RankOf(const Board& b,int level){int r=1;while(r<10&&level>=b.threshold[r-1])++r;return r;}
// Level of a board with these members: their own points and every active link.
template<class P> int Score(const Board& b,const int* grid,P points){
    int pos[160]{},sum=0;
    for(int t=0;t<b.count;++t)if(grid[t]){pos[grid[t]]=t+1;sum+=points(grid[t]);}
    for(auto& l:links){
        int n=0;
        for(int who:l.ids)if(who){if(who>=160||!pos[who]){n=0;break;}++n;}
        if(n&&LinkGroup(b,l,grid))sum+=n*l.value;
    }
    return sum;
}
int HomeBoard(const CommunityState& c,int id){
    for(int i=0;i<7;++i)for(int t=0;t<boards[i].count;++t)if(c.ids[i][t]==id)return i;
    return -1;
}
// The board after one step: a member already here changes places, anyone else takes the spot.
void Apply(int* grid,int count,int id,int spot){
    for(int t=0;t<count;++t)if(grid[t]==id){std::swap(grid[t],grid[spot]);return;}
    grid[spot]=id;
}
// The step to do now: the chosen one first, but never put a new member on someone this link still has to move.
int NextStep(const std::vector<CommunityState::Step>& plan,const int* grid,int want){
    auto done=[&](size_t k){return grid[plan[k].spot]==plan[k].id;};
    auto fits=[&](size_t k){
        for(size_t j=0;j<plan.size();++j)if(j!=k&&!done(j)&&grid[plan[k].spot]==plan[j].id)return false;
        return true;
    };
    if(want>=0&&want<int(plan.size())&&!done(size_t(want))&&fits(size_t(want)))return want;
    for(int pass=0;pass<2;++pass)for(size_t k=0;k<plan.size();++k)if(!done(k)&&(pass||fits(k)))return int(k);
    return -1;
}
// Where the members of a link should go so that it works, for the most points. Spots must touch each other
// through the group itself. Members who already stand well stay where they are.
void PlanBond(const CommunityState& c,int active,CommunityState::Bond& out){
    const auto& b=boards[active];const auto& l=links[out.link];const int* grid=c.ids[active];
    int n=0,who[6];
    for(int id:l.ids)if(id)who[n++]=id;
    const bool lead=std::find(who,who+n,b.leader)!=who+n;
    auto points=[&](int id){return c.points[id];};
    const int level=Score(b,grid,points);
    std::vector<std::pair<int,unsigned>> sets;std::set<unsigned> seen;
    std::function<void(unsigned,int)> grow=[&](unsigned bits,int have){
        if(seen.size()>6000||!seen.insert(bits).second)return;
        if(have==n){
            int cost=0;
            for(int t=0;t<b.count;++t)if(bits>>t&1){
                if(!grid[t])continue;
                if(std::find(who,who+n,grid[t])!=who+n)cost-=3;
                else cost+=c.points[grid[t]]+2;
            }
            sets.push_back({cost,bits});return;
        }
        for(int t=0;t<b.count;++t)if(!(bits>>t&1)&&(t||lead)&&(unsigned(b.slots[t].links)&bits))grow(bits|1u<<t,have+1);
    };
    if(lead)grow(1u,1);
    else for(int t=1;t<b.count;++t)grow(1u<<t,1);
    std::sort(sets.begin(),sets.end());
    if(sets.size()>24)sets.resize(24);
    int best=-1000000;
    for(auto& set:sets){
        std::vector<int> need,open;
        for(int t=0;t<b.count;++t)if(set.second>>t&1&&(!grid[t]||std::find(who,who+n,grid[t])==who+n))open.push_back(t);
        for(int k=0;k<n;++k){
            int t=0;while(t<b.count&&grid[t]!=who[k])++t;
            if(t==b.count||!(set.second>>t&1))need.push_back(who[k]);
        }
        if(need.size()!=open.size()||need.empty())continue;
        std::sort(need.begin(),need.end());
        int tries=0;
        do{
            std::vector<CommunityState::Step> plan;
            for(int pass=0;pass<3;++pass)for(size_t k=0;k<need.size();++k){    // moves, free members, other boards
                const int home=HomeBoard(c,need[k]);
                if(pass==(home==active?0:home<0?1:2))plan.push_back({need[k],open[k],home==active?-1:home});
            }
            int trial[32];std::copy_n(grid,b.count,trial);
            for(auto& p:plan)Apply(trial,b.count,p.id,p.spot);
            if(!LinkGroup(b,l,trial))continue;
            const int delta=Score(b,trial,points)-level,value=delta*4-int(plan.size());
            if(value>best){best=value;out.delta=delta;out.plan=plan;}
        }while(std::next_permutation(need.begin(),need.end())&&++tries<120);
    }
}
// Every link of the member whose page is open, the most useful first.
void Bonds(Instance& s,const Mem& m){
    auto& c=s.community;
    if(c.board<0||(c.mode!=CommunityState::Card&&c.mode!=CommunityState::Link)){c.bondKey=0;return;}
    U key=U(c.who)*31+1;
    for(auto& row:c.ids)for(int id:row)key=key*1099511628211ull+U(id);
    key=(key*1099511628211ull+c.pool.size())|1;
    if(key==c.bondKey)return;
    c.bondKey=key;c.bonds.clear();
    const auto& b=boards[c.board];const int* grid=c.ids[c.board];
    for(int i=0;i<int(std::size(links));++i){
        const auto& l=links[i];
        if(std::find(l.ids,l.ids+6,c.who)==l.ids+6)continue;
        CommunityState::Bond o;o.link=i;
        int locked=0,leads=-1;bool known=true;
        for(int id:l.ids)if(id){
            U e=id<160?Data(m,c.save,id):0;
            const int home=HomeBoard(c,id);
            int mark=3;                                            // 0 joined, 1 free, 2 has to move, 3 not earned, 10+ on that board
            if(!e||!Badge(id))known=false;
            else if(m.D(e+4)!=2)++locked;
            else if(home==c.board)mark=0;
            else if(home>=0){mark=10+home;if(boards[home].leader==id)leads=home;}
            else if(std::find(c.pool.begin(),c.pool.end(),id)!=c.pool.end())mark=1;
            else ++locked;                                         // a leader whose board is still closed
            o.mates.push_back(id);o.marks.push_back(mark);
        }
        if(!known)continue;
        if(LinkGroup(b,l,grid)){o.state=1;o.foot="Active";}
        else if(locked){o.state=4;o.foot=to_string(locked)+" not earned yet";}
        else if(leads>=0){o.state=4;o.foot=string("Leads ")+boardNames[leads];}
        else{
            PlanBond(c,c.board,o);
            if(o.plan.empty()){o.state=4;o.foot="Not possible here";}
            else{
                int moves=0,away=0;o.net=o.delta;
                for(auto& p:o.plan){
                    if(p.board>=0){                                // what his own board would lose counts for the order
                        ++away;
                        auto there=[&](int id){return Points(m,c.save,id,p.board);};
                        int gone[32];std::copy_n(c.ids[p.board],32,gone);
                        const int full=Score(boards[p.board],gone,there);
                        for(int& n:gone)if(n==p.id)n=0;
                        o.net-=full-Score(boards[p.board],gone,there);
                    }
                    else if(c.at(p.id)>=0){++moves;for(size_t k=0;k<o.mates.size();++k)if(o.mates[k]==p.id)o.marks[k]=2;}
                }
                o.state=o.net>0?0:2;
                const int steps=int(o.plan.size());
                if(away==1&&steps==1)o.foot=string("On ")+boardNames[o.plan[0].board];
                else if(moves==1&&steps==1)o.foot="Move @"+to_string(o.plan[0].id)+"@";
                else if(!moves&&!away)o.foot=steps==1?"Free":steps==2?"Both free":"All free";
                else o.foot=to_string(steps)+" steps";
                o.foot+=string("   ")+(o.delta>0?"+":"")+to_string(o.delta)+(std::abs(o.delta)==1?" pt":" pts");
            }
        }
        c.bonds.push_back(std::move(o));
    }
    std::stable_sort(c.bonds.begin(),c.bonds.end(),[](auto& a,auto& b){return a.state!=b.state?a.state<b.state:a.net>b.net;});
}
// The board can change under an open page (the game's own menu, a loaded save): drop what no longer fits.
void Settle(Instance& s){
    auto& c=s.community;using S=CommunityState;
    if(c.board<0)return;
    auto free=[&](int id){return std::find(c.pool.begin(),c.pool.end(),id)!=c.pool.end();};
    const int* grid=c.ids[c.board];
    c.order=c.pool;
    if(c.mode==S::Pick)if(auto p=std::find(c.order.begin(),c.order.end(),c.first);p!=c.order.end())std::rotate(c.order.begin(),p,p+1);
    if(c.mode==S::Pick&&(!free(c.pick)||c.spot<1))c.clear();
    if(c.mode==S::Spot&&(c.spot<1||grid[c.spot]))c.clear();
    if(c.mode==S::Card||c.mode==S::Move||c.mode==S::Replace||c.mode==S::Remove||c.mode==S::Link){
        c.home=c.at(c.who);
        if(c.home<0&&!((c.mode==S::Card||c.mode==S::Link)&&free(c.who)))c.clear();
    }
    if(c.mode==S::Replace)c.spot=c.home;
    if(c.mode==S::Spot||c.mode==S::Replace){
        const int t=c.spot;
        std::stable_sort(c.order.begin(),c.order.end(),[&](int a,int b){return c.worth[a][t]>c.worth[b][t];});
        if(!free(c.pick))c.pick=c.order.empty()?0:c.order[0];
    }
    if(c.mode==S::Move&&c.spot<1){
        // Suggest the best other spot.
        const auto& b=boards[c.board];auto points=[&](int id){return c.points[id];};
        int best=-1000000;
        for(int t=1;t<b.count;++t)if(t!=c.home){
            int trial[32];std::copy_n(grid,b.count,trial);std::swap(trial[t],trial[c.home]);
            const int v=Score(b,trial,points);
            if(v>best){best=v;c.spot=t;}
        }
    }
    if(c.mode==S::Link){
        // Members who went back to the roster, or were taken from another board, keep their place in the plan.
        for(auto& p:c.plan){const int home=HomeBoard(c,p.id);p.board=home==c.board?-1:home;}
        if(!c.plan.empty())c.cur=NextStep(c.plan,grid,c.cur);
    }
}
void ReadBoards(Instance& s,const Mem& m,U save,int active){
    auto& c=s.community;
    U w=BoardWidget(s,m),mgr=w?m.P(w+0x5f8):0;
    if(c.save!=save||c.board!=active){
        if(c.save!=save){c.before.clear();c.after.clear();}
        c.clear();c.save=save;c.board=active;c.count=active<0?0:boards[active].count;c.bonds.clear();c.bondKey=0;
    }
    c.widget=w;
    c.serial.clear();
    if(Mem::Heap(mgr)){
        U array=m.P(mgr+0x178);
        int count=int(m.D(mgr+0x180));
        if(Mem::Heap(array)&&count>0&&count<=160){
            for(int i=0;i<count;++i){
                U obj=m.P(array+i*8);
                if(!Mem::Heap(obj))continue;
                int id=int(m.D(obj+0xa0)&65535);
                if(id>0 && id<160)c.serial[m.P(obj+0x38)]=id;
            }
        }
    }
    bool used[160]={};
    for(int i=0;i<7;++i){
        U base=save+0x95620+(i+1)*0x204;
        U gameBoard=Mem::Heap(mgr)?m.P(mgr+0x188+i*8):0;
        U slots=Mem::Heap(gameBoard)?m.P(gameBoard+0x108):0;
        bool live=Mem::Heap(slots)&&int(m.D(gameBoard+0x110))==boards[i].count && c.serial.count(m.P(slots));
        c.level[i]=save?int(m.D(live?gameBoard+0x118:base+4)):0;
        for(int j=0;j<boards[i].count;++j){
            auto key=live?m.P(slots+8*j):0;
            int id=live?(c.serial.count(key)?c.serial[key]:0):save?int(m.D(base+8+j*4)):0;
            if(id<0||id>=160)id=0;
            c.ids[i][j]=id;used[id]=true;
        }
    }
    auto page=m.h->get_text?m.h->get_text(m.h->userdata,"__page"):nullptr;
    if(active<0||!page||std::strcmp(page,"community")){c.pool.clear();return;}
    c.pool.clear();
    for(const auto& e:emblems){
        int id=e.serial;
        U data=Data(m,save,id);
        if(!data || m.D(data+4)!=2)continue;
        float skill=0;
        m.Read(data+0x41c+(active+1)*4,skill);
        c.points[id]=skill>=0&&skill<=99900?int(skill/100):0;
        if(!used[id]&&!m.D(data+0x218))c.pool.push_back(id);
    }
    auto& potential=c.potential;std::fill_n(potential,160,0);
    // Score the net board change. Charge every lost member bonus, then add
    // only bonuses whose entire group connects through this particular socket.
    auto& b=boards[active];auto grid=c.ids[active];
    int loss[32]{},gain[160][32]{},pos[160]{};
    for(int t=0;t<b.count;++t)if(grid[t])pos[grid[t]]=t+1;
    for(auto& l:links){
        int missing=0,bits=0,count=0;
        for(int n:l.ids)if(n){
            ++count;
            if(n>=160){missing=-1;break;}
            if(pos[n])bits|=1<<(pos[n]-1);
            else if(missing){missing=-1;break;}
            else missing=n;
        }
        if(missing<0)continue;
        if(!missing){
            if(LinkGroup(b,l,grid))for(int t=1;t<b.count;++t)if(bits&(1<<t))loss[t]+=count*l.value;
        }else for(int t=1;t<b.count;++t)if(!(bits&(1<<t))&&(b.slots[t].links&bits)){
            int trial[32];std::copy_n(grid,b.count,trial);trial[t]=missing;
            if(LinkGroup(b,l,trial))gain[missing][t]+=count*l.value;
        }
    }
    for(int who:c.pool){
        potential[who]=-100000;
        for(int t=1;t<b.count;++t){
            const int score=c.worth[who][t]=c.points[who]+gain[who][t]-loss[t]-c.points[grid[t]];
            if(score>potential[who]||(score==potential[who]&&!grid[t]&&grid[c.best[who]])){
                potential[who]=score;c.best[who]=t;
            }
        }
    }
    std::stable_sort(c.pool.begin(),c.pool.end(),[&](int a,int b){return potential[a]!=potential[b]?potential[a]>potential[b]:c.points[a]>c.points[b];});
    Settle(s);
    Bonds(s,m);
}
#include "kk_field_board.inc"
#include "kk_touchspots.inc"
// Gives a member a spot. He may come from the roster, from another spot or from another board.
bool Seat(Instance& s,const Mem& m,int id,int spot,string& why){
    auto& c=s.community;
    const int home=HomeBoard(c,id);
    std::vector<CommunityState::Grid> want(1);
    want[0].board=c.board;std::copy_n(c.ids[c.board],32,want[0].grid);
    if(home>=0&&home!=c.board){
        CommunityState::Grid old;old.board=home;std::copy_n(c.ids[home],32,old.grid);
        for(int& n:old.grid)if(n==id)n=0;
        want.push_back(old);
    }
    Apply(want[0].grid,c.count,id,spot);
    return BoardEdit(s,m,want,why);
}
void CommunityPad(Instance& s,const Mem& m){
    auto h=m.h;auto& c=s.community;using S=CommunityState;
    const bool field=!BoardWidget(s,m)&&!c.widget&&FieldReady(m,c.save);
    if(field!=c.ready){c.ready=field;c.dirty=true;}
    auto page=h->get_text?h->get_text(h->userdata,"__page"):nullptr;
    const bool here=page&&!std::strcmp(page,"community")&&c.board>=0&&c.board<7&&I(h,"@flag:communityView")==c.board;
    // A member of the board under the finger: the nearest spot counts.
    const int cursor=here&&c.drop<0?std::max(0,int(I(h,"@flag:cm.cursor"))):0;
    const int payload=cursor>>18,x=((cursor>>9)&511)*4+2,y=(cursor&511)*4+2;
    int hover=-1;double near=1e9;
    if(payload>200&&payload<360)for(int t=1;t<c.count;++t){
        auto p=touchSpots[c.board][t];const double d=std::hypot(x-p[0],y-p[1]);
        if(std::max(std::abs(x-p[0]),std::abs(y-p[1]))<=p[2]/2&&d<near){near=d;hover=t;}
    }
    if(hover!=c.hover||payload!=c.dragged){
        if(payload>200&&!c.dragged&&!c.panel)c.clear();
        c.hover=hover;c.dragged=payload;c.dirty=true;
    }
    const int op=std::exchange(c.layoutRequest,0);
    if(!here&&(c.panel||c.mode!=S::Idle||c.stats||!c.note.empty()||!c.noteKey.empty()))c.clear();
    string why;
    auto gained=[&](const int* old){                                // the spots of every link this change made
        int bits=0;
        for(auto& l:links){const int z=LinkGroup(boards[c.board],l,c.ids[c.board]);if(z&&!LinkGroup(boards[c.board],l,old))bits|=z;}
        return bits;
    };
    auto done=[&](const string& text){
        c.lit=c.before.empty()?0:gained(c.before[0].grid);
        c.hush();
        if(c.rose)c.noteKey=Msg(1090,46,26,'l',"4A2A12","-",string(boards[c.board].bonus[c.rose-1])+"|     Rank up! This is now rank "+to_string(c.rose)+".");
        else c.note=text;
        c.dirty=true;
    };
    if(here&&op){
        const int i=c.board;const auto& b=boards[i];
        c.hush();
        if(op==1){c.clear();c.panel=1;return;}
        if(op==7){c.clear();return;}
        if(!field||!c.panel||c.ids[i][0]!=b.leader){c.clear();c.say("Return to the field to change the board",true);return;}
        if(op==2||op==3){
            if(c.panel!=1)return;
            for(int j=0;j<b.count;++j)if(unsigned(c.ids[i][j])!=m.D(c.save+0x95628+(i+1)*0x204+j*4)){c.say("The board changed. Try again",true);return;}
            std::copy_n(c.ids[i],b.count,c.layouts[i][op-2].grid);
            c.say(op==2?"Set A saved":"Set B saved");return;
        }
        if(op==4||op==5){
            if(!c.layouts[i][op-4].grid[0])return;
            std::copy_n(c.ids[i],b.count,c.baseline.grid);
            c.bank=op-4;c.panel=2;return;
        }
        if(op==6&&c.panel==2){
            std::vector<S::Grid> want(1);want[0].board=i;std::copy_n(c.layouts[i][c.bank].grid,32,want[0].grid);
            const bool same=std::equal(c.ids[i],c.ids[i]+b.count,c.baseline.grid);
            const bool ok=same&&BoardEdit(s,m,want,why);
            c.clear();
            if(ok)done("Layout loaded. Undo takes it back.");
            else c.say(same?why:"The board changed. Try again",true);
            return;
        }
    }
    const int request=std::exchange(c.request,0),target=std::exchange(c.drop,-1),raw=std::exchange(c.dropId,0);
    if(!here||(!request&&target<0))return;
    c.dirty=true;
    if(request==3){
        if(c.after.empty())return;
        auto want=c.before;const bool pair=want.size()>1;
        for(auto& g:c.after)if(!std::equal(g.grid,g.grid+boards[g.board].count,c.ids[g.board])){c.after.clear();c.before.clear();return;}
        c.clear();
        if(BoardEdit(s,m,want,why)){c.before.clear();c.after.clear();c.rose=0;c.say(pair?"Taken back on both boards.":"Taken back.");}
        else c.say(why,true);
        return;
    }
    auto name=[&](int id,const char* tail){auto e=Badge(id);return e?Msg(1090,46,26,'l',"4A2A12","-",string(e->name)+"|"+tail):string();};
    auto told=[&](int id,const char* tail){done("");if(c.noteKey.empty())c.noteKey=name(id,tail);};
    if(target>=0){
        const int j=target%100,id=raw-200,from=c.at(id);
        c.clear();
        if(target/100!=c.board||from<1||from==j)return;
        if(j==99){
            std::vector<S::Grid> want(1);want[0].board=c.board;std::copy_n(c.ids[c.board],32,want[0].grid);want[0].grid[from]=0;
            if(BoardEdit(s,m,want,why))told(id," removed. Undo stays until your next change.");else c.say(why,true);
        }else if(Seat(s,m,id,j,why))told(id," moved. Undo stays until your next change.");
        else c.say(why,true);
        return;
    }
    // The yellow button.
    const int mode=c.mode;
    if(mode==S::Spot||mode==S::Pick||mode==S::Replace){
        const int id=c.pick,spot=c.spot;
        if(id<1||spot<1)return;
        if(!Seat(s,m,id,spot,why)){c.say(why,true);return;}
        c.clear();told(id," placed. Undo stays until your next change.");
    }else if(mode==S::Move){
        const int id=c.who,spot=c.spot;
        if(c.home<1||spot<1)return;
        if(!Seat(s,m,id,spot,why)){c.say(why,true);return;}
        c.clear();told(id," moved. Undo stays until your next change.");
    }else if(mode==S::Remove){
        const int id=c.who,home=c.home;
        if(home<1)return;
        std::vector<S::Grid> want(1);want[0].board=c.board;std::copy_n(c.ids[c.board],32,want[0].grid);want[0].grid[home]=0;
        if(!BoardEdit(s,m,want,why)){c.say(why,true);return;}
        c.clear();told(id," removed. Undo stays until your next change.");
    }else if(mode==S::Link&&c.cur>=0&&c.cur<int(c.plan.size())){
        const auto step=c.plan[size_t(c.cur)];const int link=c.bond;
        if(!Seat(s,m,step.id,step.spot,why)){c.say(why,true);return;}
        const int bits=LinkGroup(boards[c.board],links[link],c.ids[c.board]);
        if(bits){const int id=c.who;c.open(id);done("The link is active.");c.lit=bits;}
        else{told(step.id," is in place. The link needs one more step.");if(c.plan.size()>2&&!c.rose)c.noteKey=name(step.id," is in place. The link is not complete yet.");}
    }
}
string Portrait(int id,int size){
    auto e=Badge(id);
    return e?"module:kk:badge:"+to_string(id)+":"+to_string(size):"";
}
#include "kk_team.inc"
