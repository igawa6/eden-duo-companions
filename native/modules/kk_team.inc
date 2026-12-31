// What the Community page shows, and the pictures it is made of.
// kk:team:<board>:<members>:<masks...>:<best>:<tags>:<values>   the board (842 x 631)
// kk:member:<id>:<lit>:<text>    kk:mate:<id>:<mark>:<lit>:<text>    kk:bond:<link>:<tone>:<n>:<id>:<mark>...:<text>
// kk:duo:<id>:<id>:<text>        kk:spot:<id>:<size>
struct TeamView {int yellow=0,cyan=0,lit=0,pend=0,lost=0,ghost=0,glow=0,halo=0,best=-1;bool tags=false;int value[32]{};};
string TeamKey(int board,const int* grid,const TeamView& v){
    string k="module:kk:team:"+to_string(board);const int n=boards[board].count;
    for(int t=0;t<n;++t)k+=":"+to_string(grid[t]);
    for(int bits:{v.yellow,v.cyan,v.lit,v.pend,v.lost,v.ghost,v.glow,v.halo,v.best+1,int(v.tags)})k+=":"+to_string(bits);
    if(v.tags)for(int t=0;t<n;++t)k+=":"+to_string(v.value[t]+5000);
    return k;
}
string Signed(int v,bool unit=true){return string(v>0?"+":"")+to_string(v)+(unit?std::abs(v)==1?" pt":" pts":"");}
void Community(Instance& s,const Mem& m,int active){
    auto& c=s.community;using S=CommunityState;
    auto set=[&](const string& name,int v){s.progressInts["cm."+name]=v;};
    auto put=[&](const string& name,const string& v){s.progressText["cm."+name]=v;};
    auto text=[&](const string& name,const string& v,int w,int h,int px,char align,const char* col){put(name,v.empty()?"":Text(w,h,px,align,col,"-",v));};
    constexpr const char *cream="FFF9EA",*green="CFFF8E",*soft="FFE9C0",*red="FFB59A",*gold="FFE98A",*ink="4A2A12",*dark="471A07";
    const bool on=active>=0;
    set("layouts",on?c.panel:0);set("stats",on&&c.stats&&!c.panel);
    const bool team=on&&!c.panel&&!c.stats;
    const int mode=team?c.mode:-1;
    const bool lists=mode==S::Idle||mode==S::Spot||mode==S::Pick||mode==S::Replace;
    const bool dragging=on&&c.dragged>200&&!c.panel;
    set("list",dragging?0:mode==S::Idle?1:lists?2:0);
    set("rows",lists?int(c.order.size()):0);
    set("none",lists&&c.order.empty()&&!dragging);
    set("turn",c.board*100+(mode==S::Spot||mode==S::Replace?c.spot+1:0));        // the list starts again at the top
    set("cards",mode==S::Card?int(c.bonds.size()):0);set("card",mode==S::Card&&!dragging?c.home>0?2:1:0);
    set("mates",0);set("link",mode==S::Link);set("duoOn",(mode==S::Move||mode==S::Remove)&&!dragging);set("whoId",c.who*2+(mode==S::Link));for(int i=0;i<24;++i)set("n"+to_string(i),i);
    set("close",!team||mode==S::Idle||dragging?0:mode==S::Card||mode==S::Spot||mode==S::Pick?(mode==S::Card&&c.back==S::Pick&&c.home<0?2:1):2);
    set("act",0);set("links",mode==S::Pick);set("noBonds",mode==S::Card&&c.bonds.empty());
    set("moving",dragging);put("carry",dragging?Portrait(c.dragged-200,146):"");
    for(auto key:{"info0","info1","whole","title","who","linkName","linkValue","duo","actText","actShort"})put(key,"");
    if(!on){set("undo",0);return;}
    const auto& b=boards[active];const int* grid=c.ids[active];
    const int lv=c.level[active],rank=RankOf(b,lv);
    text("head","Rank "+to_string(rank),140,48,34,'l',dark);
    text("lead","Level "+to_string(lv),170,46,28,'l',dark);
    text("next",rank<10?to_string(b.threshold[rank-1]-lv)+(b.threshold[rank-1]-lv==1?" point":" points")+" to rank "+to_string(rank+1):"All bonuses active",330,36,24,'l',dark);
    bool undo=!c.after.empty()&&c.after[0].board==active&&!c.panel;
    for(auto& g:c.after)if(!std::equal(g.grid,g.grid+boards[g.board].count,c.ids[g.board]))undo=false;
    set("undo",undo);

    auto points=[&](int id){return c.points[id];};
    const int now=Score(b,grid,points);
    TeamView v;v.lit=c.lit;
    int shown[32];std::copy_n(grid,32,shown);
    string tip;
    auto level=[&](int delta,const char* place=nullptr,int from=-1,int slot=0){
        const int a=from<0?lv:from;
        text(slot?"info1":"info0",string(place?place:"Level")+" "+to_string(a)+" > "+to_string(a+delta),324,slot?38:40,slot?26:28,'c',delta<0?red:delta?green:soft);
    };
    auto ranks=[&](int delta){const int r=RankOf(b,lv+delta);text("info1","Rank "+to_string(rank)+(r==rank?"":" > "+to_string(r)),324,38,26,'c',r==rank?soft:r>rank?gold:red);};
    auto bits=[&](const int* old,const int* now,bool gone){             // links won, or lost, between two boards
        int out=0;
        for(auto& l:links){const int x=LinkGroup(b,l,old),y=LinkGroup(b,l,now);if(gone?x&&!y:y&&!x)out|=gone?x:y;}
        return out;
    };
    auto act=[&](const char* word){set("act",c.ready?1:2);const char* col=c.ready?"321708":"FFE9C0";text("actText",word,300,90,36,'c',col);text("actShort",word,164,90,32,'c',col);};

    if(dragging){
        const int id=c.dragged-200,from=c.at(id),to=c.hover;
        v.lit=0;text("title","Move",230,82,32,'l',dark);
        if(from>0&&to>0&&to!=from){
            std::swap(shown[from],shown[to]);
            const int delta=Score(b,shown,points)-now,r=RankOf(b,lv+delta);
            v.ghost=1<<from|1<<to;v.yellow=1<<to;v.cyan=1<<from;v.lit=bits(grid,shown,false);
            tip=string(grid[to]?"Swap   ":"Move   ")+Signed(delta)+"     Rank "+to_string(rank)+(r==rank?"":" > "+to_string(r));
        }else tip="Drop on another spot to swap, or on the right to remove.";
    }else if(mode==S::Idle){
        text("title","Members",230,82,32,'l',dark);
        bool room=false;
        for(int t=1;t<b.count;++t)if(!grid[t]&&!c.order.empty()){v.glow|=1<<t;room=true;}
        tip=!c.order.empty()&&!room&&c.potential[c.order[0]]<=0?"No single change would raise the level. Tap a member to see links.":room&&!c.order.empty()?"Tap a glowing spot, or tap a member.":c.order.empty()?"Tap a member on the board to see their links.":"Tap a member here or on the board to begin.";
    }else if(mode==S::Spot||mode==S::Replace||mode==S::Pick){
        if(mode==S::Pick){
            text("title","",230,82,32,'l',dark);
            if(auto e=Badge(c.pick))put("title",Msg(230,82,32,'l',dark,"-",e->name));
        }else text("title",mode==S::Spot?"Best here":"Replace",230,82,32,'l',dark);
        if(c.pick>0&&c.spot>0){
            const int out=grid[c.spot],delta=c.worth[c.pick][c.spot];
            shown[c.spot]=c.pick;v.ghost=v.yellow=1<<c.spot;v.lit=bits(grid,shown,false);v.lost=bits(grid,shown,true);
            level(delta);ranks(delta);act(out?"Replace":"Place");
            if(mode==S::Pick){
                v.tags=true;
                for(int t=1;t<b.count;++t)v.value[t]=c.worth[c.pick][t];
                v.best=c.best[c.pick];
            }
        }
        tip=c.order.empty()?"Nobody is free right now. New members come from the story and side quests.":mode==S::Pick?c.spot==c.best[c.pick]?"Best spot picked for you. Tap another spot to compare.":"Tap another spot to compare, or press the yellow button.":"Tap someone else to compare, or press the yellow button.";
    }else if(mode==S::Card){
        if(auto e=Badge(c.who))put("title",Msg(156,82,29,'l',dark,"-",e->name));
        put("who",Portrait(c.who,78));
        if(c.home>=0)v.cyan=1<<c.home;
        tip=c.bonds.empty()?"No links for this member.":"Tap a link to see where everyone would go.";
        for(size_t i=0;i<c.bonds.size()&&i<24;++i){
            auto& o=c.bonds[i];
            string k="module:kk:bond:"+to_string(o.link)+":"+to_string(o.state)+":";
            int n=0;string list;
            for(size_t j=0;j<o.mates.size();++j)if(o.mates[j]!=c.who){++n;list+=to_string(o.mates[j])+":"+to_string(o.marks[j])+":";}
            put("bond"+to_string(i),k+to_string(n)+":"+list+o.foot);
        }
    }else if(mode==S::Link){
        if(auto e=Badge(c.who))put("title",Msg(156,82,29,'l',dark,"-",e->name));
        put("who",Portrait(c.who,78));
        if(c.home>=0)v.cyan=1<<c.home;
        const auto& l=links[c.bond];
        int size=0;for(int id:l.ids)size+=id!=0;
        static constexpr const char* words[]={"none","one","two","three","four","five","six"};
        put("linkName",Msg(324,42,27,'c',gold,"-",l.name));
        text("linkValue","+"+to_string(l.value)+" for each of the "+words[size],324,36,24,'c',soft);
        const S::Bond* o=nullptr;for(auto& x:c.bonds)if(x.link==c.bond)o=&x;
        for(auto& p:c.plan)Apply(shown,b.count,p.id,p.spot);
        const int whole=Score(b,shown,points)-now,joined=LinkGroup(b,l,shown),active0=LinkGroup(b,l,grid);
        for(int t=0;t<b.count;++t)if(shown[t]!=grid[t])v.ghost|=1<<t;
        const S::Step* step=c.cur>=0&&c.cur<int(c.plan.size())?&c.plan[size_t(c.cur)]:nullptr;
        int row=0,left=0;
        for(auto& p:c.plan)left+=grid[p.spot]!=p.id;
        if(o)for(size_t j=0;j<o->mates.size();++j){
            const int id=o->mates[j],home=c.at(id);int mark=o->marks[j];string state;
            const S::Step* mine=nullptr;for(auto& p:c.plan)if(p.id==id)mine=&p;
            const bool there=mine&&grid[mine->spot]==id;
            if(id==c.who&&home>=0&&(!mine||there))continue;               // his name is in the title already
            if(active0||there||(!mine&&home>=0)){mark=0;state=active0?"Linked":"On the board";}
            else if(mine){
                mark=mine->board>=0?10+mine->board:home>=0?2:1;
                state=mine->board>=0?string("On ")+boardNames[mine->board]:home>=0?"Moves here":"Goes here";
                if(left>1&&mine->board<0)state+=mine==step?" first":" next";
            }else state=mark==3?"Not earned yet":mark>=10?string(boards[mark-10].leader==id?"Leads ":"On ")+boardNames[mark-10]:"Free";
            set("next"+to_string(row),mine&&mine==step);set("mi"+to_string(row),int(j));put("mate"+to_string(row++),"module:kk:mate:"+to_string(id)+":"+to_string(mark)+":"+to_string(mine&&mine==step)+":"+state);
        }
        set("mates",row);
        v.pend=active0?0:joined;v.lit=active0;
        if(step){
            v.yellow=1<<step->spot;
            text("whole",!joined?"They would not be connected":left>1?"Whole link   "+Signed(whole):"This completes the link",324,36,!joined?23:25,'c',!joined?red:whole>0?green:soft);
            int next[32];std::copy_n(grid,32,next);Apply(next,b.count,step->id,step->spot);
            const int delta=Score(b,next,points)-now;
            if(step->board>=0){
                const int k=step->board;int old[32],gone[32];std::copy_n(c.ids[k],32,old);std::copy_n(old,32,gone);
                for(int& n:gone)if(n==step->id)n=0;
                auto there=[&](int id){return Points(m,c.save,id,k);};
                const int loss=Score(boards[k],gone,there)-Score(boards[k],old,there);
                level(delta,boardNames[active]);level(loss,boardNames[k],c.level[k],1);
                act("Bring over");tip="This changes both boards. Undo takes both back.";
            }else{level(delta);ranks(delta);act(c.at(step->id)>=0?grid[step->spot]?"Swap":"Move":grid[step->spot]?"Replace":"Place");tip="Suggested spots. Tap another spot to change the yellow one.";}
        }else tip=active0?"This link is active.":o&&o->state==4?"This link is not possible right now.":"";
    }else if(mode==S::Move||mode==S::Remove){
        text("title",mode==S::Move?"Move":"Remove",230,82,32,'l',dark);
        const int from=c.home,to=mode==S::Move?c.spot:from;
        v.cyan=1<<from;
        if(mode==S::Move&&to>0){
            std::swap(shown[from],shown[to]);
            v.tags=true;int top=-1000000;
            for(int t=1;t<b.count;++t)if(t!=from){
                int trial[32];std::copy_n(grid,32,trial);std::swap(trial[from],trial[t]);
                v.value[t]=Score(b,trial,points)-now;
                if(v.value[t]>top){top=v.value[t];v.best=t;}
            }
            v.ghost=1<<to|(grid[to]?1<<from:0);v.yellow=1<<to;
            put("duo","module:kk:duo:"+to_string(c.who)+":"+to_string(grid[to])+":"+(grid[to]?"Swap with":"To a free spot"));
            act(grid[to]?"Swap":"Move");tip=to==v.best?"Best spot picked for you. Tap another spot to compare.":"Tap another spot to compare, or press the yellow button.";
        }else{
            shown[from]=0;put("duo","module:kk:duo:"+to_string(c.who)+":0:Back to the members");
            act("Remove");tip="The spot stays free until you place someone.";
        }
        const int delta=Score(b,shown,points)-now;
        v.lit=bits(grid,shown,false);v.lost=bits(grid,shown,true);level(delta);ranks(delta);
    }else if(c.stats){text("title","Rank bonuses",300,82,32,'l',dark);tip="Higher ranks add a bonus for the whole party.";}
    if(c.panel){
        text("title","Layouts",300,82,32,'l',dark);tip="Hold to save a layout, then load it later.";
        auto line=[&](const string& name,const string& t,int px,const char* col){text(name,t,316,60,px,'c',col);};
        for(int k=0;k<2;++k){
            const int* saved=c.layouts[active][k].grid;
            const bool stored=saved[0]==b.leader,same=stored&&std::equal(saved,saved+b.count,grid);
            set("stored"+to_string(k),stored&&!same);
            line("bank"+to_string(k),string(k?"Set B":"Set A")+(same?"     Current":stored?"     Saved":"     Empty"),30,gold);
        }
        if(c.panel==2){
            auto& want=c.layouts[active][c.bank].grid;
            int n=0,added=0,removed=0;string issue;
            for(int t=0;t<b.count;++t){
                const int who=want[t];
                if(who!=grid[t]){++n;v.halo|=1<<t;}
                if(who&&c.at(who)<0&&std::find(c.pool.begin(),c.pool.end(),who)==c.pool.end()){
                    const int home=HomeBoard(c,who);
                    issue=string("@")+to_string(who)+"@ is "+(home>=0?string("on ")+boardNames[home]:"not free");
                }
            }
            for(auto& l:links){const bool x=LinkGroup(b,l,grid),y=LinkGroup(b,l,want);added+=y&&!x;removed+=x&&!y;}
            v.lit=bits(grid,want,false);v.lost=0;
            const int next=lv+Score(b,want,points)-now,r=RankOf(b,next);
            if(!std::equal(grid,grid+b.count,c.baseline.grid))issue="The board changed";
            else if(!c.ready)issue="Return to the field";
            set("restorable",issue.empty()&&n>0);
            line("review",c.bank?"Load Set B?":"Load Set A?",32,gold);
            line("changes",n==1?"1 change":to_string(n)+" changes",28,cream);
            line("gains",to_string(added)+(added==1?" link gained, ":" links gained, ")+to_string(removed)+" lost",25,removed?red:green);
            line("result","Rank "+to_string(rank)+(rank==r?"":" > "+to_string(r)),30,gold);
            if(issue.empty())line("level","Level "+to_string(lv)+" > "+to_string(next),28,cream);
            else put("level","module:kk:said:"+issue);
            tip="The board shows the saved layout.";
            std::copy_n(want,32,shown);v.ghost=0;
        }
    }
    if(!c.ready&&!c.panel&&(s.progressInts["cm.act"]==2))tip="Return to the field to change the board.";
    if(!c.noteKey.empty())put("tip",c.noteKey);
    else text("tip",c.note.empty()?tip:c.note,1090,46,26,'l',c.note.empty()||!c.bad?ink:"B3261E");
    // A list row, card or number is only drawn for what the page shows.
    if(lists)for(size_t i=0;i<c.order.size();++i){
        const int id=c.order[i],score=mode==S::Spot||mode==S::Replace?c.worth[id][c.spot]:c.potential[id];
        const bool lit=mode!=S::Idle&&id==c.pick;
        const string n=to_string(i);
        set("id"+n,id);set("hot"+n,lit);
        put("row"+n,"module:kk:member:"+to_string(id)+":"+to_string(lit)+":"+Signed(score));
    }
    // Portraits that can be dragged. They stay off the board while it shows numbers or a plan.
    const bool loose=on&&!c.panel&&(mode==S::Idle||mode==S::Card||c.stats||dragging);
    for(int t=1;t<b.count;++t){
        const int id=loose&&!(v.ghost>>t&1)?grid[t]:0;
        set("carry"+to_string(t),loose&&grid[t]?200+grid[t]:0);
        put("socket"+to_string(t),id?"module:kk:spot:"+to_string(id)+":"+to_string(touchSpots[active][t][2]):"");
    }
    s.progressText["kk.layout"]=TeamKey(active,shown,v);
}

// ---- pictures
struct Paint {
    kk::Image& im;
    void dot(int x,int y,uint32_t col,double a){
        if(a<=0||unsigned(x)>=unsigned(im.w)||unsigned(y)>=unsigned(im.h))return;
        auto q=&im.rgba[4*(size_t(y)*im.w+x)];a=std::min(1.,a);
        const double under=q[3]/255.*(1-a),all=a+under;
        const int rgb[]={int(col>>16&255),int(col>>8&255),int(col&255)};
        for(int k=0;k<3;++k)q[k]=uint8_t(std::lround((rgb[k]*a+q[k]*under)/all));
        q[3]=uint8_t(std::lround(all*255));
    }
    void disk(double cx,double cy,double r,uint32_t col,double a=1){
        for(int y=int(cy-r-1);y<=int(cy+r+1);++y)for(int x=int(cx-r-1);x<=int(cx+r+1);++x)dot(x,y,col,a*std::clamp(r+.5-std::hypot(x-cx,y-cy),0.,1.));
    }
    void glow(double cx,double cy,double r,double wide,uint32_t col,double a){
        const double R=r+wide;
        for(int y=int(cy-R);y<=int(cy+R);++y)for(int x=int(cx-R);x<=int(cx+R);++x){
            const double d=std::hypot(x-cx,y-cy)-r;
            if(d>-2&&d<wide){const double k=1-std::max(0.,d)/wide;dot(x,y,col,a*k*k);}
        }
    }
    // dash: length of a painted piece and of the gap, 0 for a full line. soft: a glow of that width.
    void line(double ax,double ay,double bx,double by,double w,uint32_t col,double a=1,double dash=0,double soft=0){
        const double len=std::hypot(bx-ax,by-ay),R=w/2+soft+1;if(len<1)return;
        const double ux=(bx-ax)/len,uy=(by-ay)/len;
        for(int y=int(std::min(ay,by)-R);y<=int(std::max(ay,by)+R);++y)for(int x=int(std::min(ax,bx)-R);x<=int(std::max(ax,bx)+R);++x){
            double along=(x-ax)*ux+(y-ay)*uy,off=std::abs((y-ay)*ux-(x-ax)*uy);
            if(along<0||along>len)continue;
            if(dash&&std::fmod(along,dash*2)>dash)continue;
            const double k=soft?std::pow(std::clamp(1-(off-w/2)/soft,0.,1.),2):std::clamp(w/2+.5-off,0.,1.);
            dot(x,y,col,a*k);
        }
    }
    void box(int x0,int y0,int w,int h,double r,uint32_t top,uint32_t low){
        for(int y=0;y<h;++y)for(int x=0;x<w;++x){
            const double dx=std::max({r-x-.5,x+.5-(w-r),0.}),dy=std::max({r-y-.5,y+.5-(h-r),0.}),k=std::clamp(r+.5-std::hypot(dx,dy),0.,1.),t=double(y)/h;
            uint32_t col=0;for(int s=0;s<24;s+=8)col|=uint32_t((top>>s&255)*(1-t)+(low>>s&255)*t)<<s;
            dot(x0+x,y0+y,col,k);
        }
    }
    void stamp(const kk::Image& a,int x0,int y0,double alpha=1,bool gray=false,double round=0){
        for(int y=0;y<a.h;++y)for(int x=0;x<a.w;++x){
            auto q=&a.rgba[4*(size_t(y)*a.w+x)];if(!q[3])continue;
            double k=q[3]/255.*alpha;
            if(round)k*=std::clamp(round+.5-std::hypot(x+.5-a.w/2.,y+.5-a.h/2.),0.,1.);
            uint32_t col=uint32_t(q[0])<<16|uint32_t(q[1])<<8|q[2];
            if(gray){const uint32_t g=uint32_t(q[0]*.3+q[1]*.59+q[2]*.11);col=g<<16|g<<8|g;}
            dot(x0+x,y0+y,col,k);
        }
    }
};
bool Draw(kk::Library& lib,const string& key,kk::Image& img);
bool Face(kk::Library& lib,int id,int size,kk::Image& out){auto e=Badge(id);return e&&lib.Load(string("kk:x:Ev_")+e->face+"_00_00",out)&&Fit(out,size,true);}
void Medal(kk::Library& lib,Paint& p,double x,double y,int r,int id,uint32_t ring,uint32_t fill,double a=1){
    p.disk(x,y,r+4,0x391b10,a);p.disk(x,y,r+1,ring,a);p.disk(x,y,r-4,fill,a);
    kk::Image f;const int z=2*(r-4);
    if(Face(lib,id,z,f))p.stamp(f,int(std::lround(x-z/2.)),int(std::lround(y-z/2.)),a,false,z/2.);
    else if(auto e=Badge(id);e&&lib.Load(Msg(z,40,24,'c',"391B10","-",e->name).substr(7),f))p.stamp(f,int(x)-z/2,int(y)-20,a);
}
// 0 joined, 1 free, 2 has to move, 3 not earned, 10+ on that board
void Mark(kk::Library& lib,Paint& p,double x,double y,int kind){
    p.disk(x,y,18,0xFFF9EA);
    p.disk(x,y,15,kind==0?0x5AD21A:kind==1?0xFFE12A:kind==2?0x53CDF2:kind==3?0x8A7567:0x7A3014);
    constexpr uint32_t k=0x321708;
    if(kind==0){p.line(x-8,y,x-2,y+6,4.5,k);p.line(x-3,y+6,x+8,y-6,4.5,k);}
    else if(kind==1){p.line(x-8,y,x+8,y,4.5,k);p.line(x,y-8,x,y+8,4.5,k);}
    else if(kind==2){for(int d:{-1,1}){p.line(x,y,x+d*8,y,4,k);p.line(x+d*3,y-6,x+d*9,y,4,k);p.line(x+d*3,y+6,x+d*9,y,4,k);}}
    else if(kind==3){p.box(int(x)-7,int(y)-1,14,10,2,k,k);for(int i=0;i<=12;++i){const double t=3.14159*i/12;p.disk(x+5*std::cos(t),y-1-6*std::sin(t),1.5,k);}}
    else{
        static constexpr int cell[]={0,2,1,3,5,6,4};kk::Image f;
        if(kind-10<7&&Draw(lib,"kk:logo:"+to_string(cell[kind-10]),f)&&Fit(f,28,false))p.stamp(f,int(x)-14,int(y)-14);
    }
}
// Text of ours that may name members: @73@ becomes the name in the game's own words.
string Named(kk::Library& lib,string t){
    for(size_t a;(a=t.find('@'))!=string::npos;){
        const size_t z=t.find('@',a+1);if(z==string::npos)break;
        auto e=Badge(std::atoi(t.c_str()+a+1));t.replace(a,z-a+1,e?lib.Text(e->name):string());
    }
    return t;
}
bool TeamDraw(kk::Library& lib,const string& key,kk::Image& img){
    size_t at=3;                                                   // past "kk:"
    auto word=[&]{const size_t z=std::min(key.find(':',at),key.size());string w=key.substr(at,z-at);at=std::min(z+1,key.size());return w;};
    auto number=[&]{return std::atoi(word().c_str());};
    auto rest=[&]{string w=key.substr(at);at=key.size();return w;};
    auto blank=[&](int w,int h){img={w,h,std::vector<uint8_t>(size_t(w)*h*4)};};
    auto write=[&](Paint& p,const string& k,int x,int y){kk::Image t;if(lib.Load(k.substr(7),t))p.stamp(t,x,y);};
    const string kind=word();
    if(kind=="spot"){                                              // the portrait of a spot, with the room around it
        const int id=number(),size=number();if(size<72||size>200)return false;
        blank(size,size);kk::Image f;Paint p{img};
        if(Face(lib,id,84,f))p.stamp(f,(size-84)/2,(size-84)/2,1,false,46);
        return true;
    }
    if(kind=="member"){
        const int id=number(),lit=number();const string t=rest();
        blank(314,106);Paint p{img};kk::Image f;
        if(Face(lib,id,96,f))p.stamp(f,4,5);
        auto e=Badge(id);if(!e)return false;
        write(p,Msg(204,50,29,'l',lit?"5A3A02":"FFF9EA","-",e->name),106,6);
        write(p,Text(204,44,27,'l',lit?"5A3A02":t[0]=='+'?"CFFF8E":"FFE9C0","-",t),106,52);
        return true;
    }
    if(kind=="mate"){
        const int id=number(),mark=number(),lit=number();const string t=rest();
        blank(314,106);Paint p{img};kk::Image f;
        if(Face(lib,id,92,f))p.stamp(f,4,6,mark==3?.6:1,mark==3);
        Mark(lib,p,84,84,mark);
        auto e=Badge(id);if(!e)return false;
        write(p,Msg(200,46,27,'l',lit?"5A3A02":"FFF9EA","-",e->name),110,8);
        write(p,Text(200,40,23,'l',lit?"5A3A02":mark>=2?"FFE9C0":"CFFF8E","-",t),110,54);
        return true;
    }
    if(kind=="bond"){
        const int link=number(),state=number(),n=number();
        if(link<0||link>=int(std::size(links))||n<0||n>5)return false;
        blank(314,150);Paint p{img};
        write(p,Msg(296,40,25,'l',"FFF9EA","-",links[link].name),10,4);
        const int step=n>4?60:n>3?72:76,size=n>4?58:66;
        for(int i=0;i<n;++i){
            const int id=number(),mark=number();kk::Image f;
            if(Face(lib,id,size,f))p.stamp(f,8+step*i,46,mark==3?.6:1,mark==3);
            Mark(lib,p,8+step*i+size-8,46+size-13,mark);
        }
        const string t=Named(lib,rest());
        write(p,Text(296,34,23,'r',state==4?"FFE9C0":state==2?t.find("-")!=string::npos?"FFB59A":"FFE9C0":"CFFF8E","-",t),10,114);
        return true;
    }
    if(kind=="duo"){
        const int a=number(),b=number();const string t=rest();
        blank(324,430);Paint p{img};
        auto one=[&](int id,int y){
            Medal(lib,p,162,y,62,id,0xFFDE70,0xF39A32);
            if(auto e=Badge(id))write(p,Msg(324,44,29,'c',"FFF9EA","-",e->name),0,y+68);
        };
        one(a,72);write(p,Text(324,42,26,'c',"FFE9C0","-",t),0,b?192:198);
        if(b)one(b,302);
        return true;
    }
    if(kind=="said")return lib.Load(Text(316,60,25,'c',"FFB59A","-",Named(lib,rest())).substr(7),img);
    if(kind!="team")return false;
    const int i=number();if(i<0||i>=7)return false;
    const auto& b=boards[i];constexpr int W=842,H=631;
    if(!lib.Load("kk:x:Bg_Commu0"+to_string(b.bg)+":@0,55,1080,810:=842,631",img)||img.w!=W||img.h!=H)return false;
    Paint p{img};
    int ids[32],value[32]{};double x[32],y[32];
    for(int j=0;j<b.count;++j){ids[j]=number();x[j]=touchSpots[i][j][0]-26;y[j]=touchSpots[i][j][1]-240;}
    const int yellow=number(),cyan=number(),lit=number(),pend=number(),lost=number(),ghost=number(),glow=number(),halo=number(),best=number()-1,tags=number();
    if(tags)for(int j=0;j<b.count;++j)value[j]=number()-5000;
    auto edges=[&](int bits,auto draw){
        for(int j=0;j<b.count;++j)for(int k=j+1;k<b.count;++k)if((bits>>j&1)&&(bits>>k&1)&&(b.slots[j].links>>k&1))draw(x[j],y[j],x[k],y[k]);
    };
    edges(-1,[&](double a,double c,double d,double e){p.line(a,c,d,e,8,0x542718);});
    edges(lost&~lit,[&](double a,double c,double d,double e){p.line(a,c,d,e,9,0xFF634C,1,14);});
    edges(pend,[&](double a,double c,double d,double e){p.line(a,c,d,e,11,0xD8FF9E,1,11);});
    edges(lit,[&](double a,double c,double d,double e){p.line(a,c,d,e,8,0x8CFF45,.8,0,12);p.line(a,c,d,e,11,0x8CFF45);});
    // Neighbours on a crowded board share the space between them.
    int radius[32];
    for(int j=0;j<b.count;++j)radius[j]=ids[j]?j?54:62:46;
    for(int j=0;j<b.count;++j)for(int k=j+1;k<b.count;++k){
        const int space=int(std::hypot(x[j]-x[k],y[j]-y[k]))-10;
        if(radius[j]+radius[k]>space){const int left=space*radius[j]/(radius[j]+radius[k]);radius[j]=std::max(30,left);radius[k]=std::max(30,space-left);}
    }
    auto ring=[&](int j,uint32_t col){p.glow(x[j],y[j],radius[j]+6,16,col,.75);p.disk(x[j],y[j],radius[j]+11,col);};
    for(int j=0;j<b.count;++j){
        if(yellow>>j&1)ring(j,0xFFE45A);
        else if(cyan>>j&1)ring(j,0x6FE6FF);
        else if(halo>>j&1)ring(j,0xFFEF39);
        else if(glow>>j&1&&!ids[j]){p.glow(x[j],y[j],radius[j]+2,20,0xFFE45A,.95);p.disk(x[j],y[j],radius[j]+6,0xFFE45A);}
        if(ids[j])Medal(lib,p,x[j],y[j],radius[j],ids[j],(lit>>j&1)?0xA9FF6A:0xFFDE70,j?0xF39A32:0xE35A14,(ghost>>j&1)?.8:1);
        else{
            p.disk(x[j],y[j],radius[j]+1,0xFFDE70);p.disk(x[j],y[j],radius[j]-4,0x6B4026);
            p.line(x[j]-20,y[j],x[j]+20,y[j],9,0xFFF4D6);p.line(x[j],y[j]-20,x[j],y[j]+20,9,0xFFF4D6);
        }
    }
    if(tags)for(int j=1;j<b.count;++j){
        if(cyan>>j&1&&!(yellow>>j&1))continue;
        const bool top=j==best;const int v=value[j];
        const int tx=int(std::clamp(x[j]-40,3.,double(W-83))),ty=int(std::min(y[j]+radius[j]-22,double(H-43)));
        p.box(tx-2,ty-2,84,42,13,top?0xFFFBD6:0x6B3318,top?0xFFFBD6:0x6B3318);
        p.box(tx,ty,80,38,11,top?0xFFF27A:0x3A1A0D,top?0xF6C21C:0x2A1007);
        write(p,Text(80,38,26,'c',top?"321708":v>0?"CFFF8E":v?"FFB59A":"FFE9C0","-",Signed(v,false)),tx,ty-1);
    }
    return true;
}
