// The list the game shows under its radar: what a quest wants and how far it is. The game keeps it in the
// save, ATSaveGameQuest (save+0x50898) LastShowNavigation: 0x370 main, 0x3f0 side quest, then 0x100 for
// every story sold separately. UIQuestInfo: +4 title row, +0xc text row, +0x40 quest, +0x60 list of
// {text row, kind, have, want}, 0x14 bytes each.
struct QuestList {
    struct Line { std::string row;int have=0,want=0; };
    std::string id,text,title;std::vector<Line> lines;
};
QuestList ReadQuestList(const game::Mem& m,game::U save,int story,bool side){
    QuestList q;
    if(!game::Mem::Heap(save))return q;
    game::U at=save+0x50898+0x370+(story<=0?0:story<=3?0x100:0x100*game::U(story-2))+(side?0x80:0);
    auto name=[&](game::U a){auto v=progress::Name(m,m.P(a));return v=="None"||v=="?"?std::string():v;};
    q.id=name(at+0x40);
    // The DAIMA stories keep theirs in a map instead: +0xa70 main, +0xac0 side, DLC_Story_NN -> the same record.
    if(q.id.empty()&&story>0){
        char want[24];
        std::snprintf(want,sizeof want,"DLC_Story_%02d",story);
        const auto map=save+0x50898+(side?0xac0:0xa70),list=m.P(map);const unsigned n=m.D(map+8);
        if(game::Mem::Heap(list)&&n<=16)for(unsigned i=0;i<n;++i)if(name(list+0x90*i)==want){at=list+0x90*i+8;q.id=name(at+0x40);break;}
    }
    if(q.id.empty())return q;
    q.title=name(at+4);q.text=name(at+0xc);
    const auto list=m.P(at+0x60);const unsigned n=m.D(at+0x68);
    if(game::Mem::Heap(list)&&n<=16&&n<=m.D(at+0x6c))for(unsigned i=0;i<n&&i<4;++i){
        const auto e=list+0x14*i;QuestList::Line l{name(e),int(m.D(e+0xc)),int(m.D(e+0x10))};
        if(l.row.empty()||l.want<0||l.want>99999||l.have<0||l.have>99999)continue;
        q.lines.push_back(l);
    }
    return q;
}
// The same list for a side quest the player pinned while the game follows another one. The items come
// from the quest tables, and the bag has the count. Quest items without a place in the bag: have -1.
QuestList PinnedList(const Instance& s){
    QuestList q;const auto& pin=s.journal;
    q.id=pin.id;q.text=pin.caption;
    auto add=[&](const progress::Goal& g){if(q.lines.size()<4&&g.phase==pin.phase&&pin.id==g.id)q.lines.push_back({g.item,-1,g.num});};
    if(s.story.story)for(auto& g:progress::awayGoals)add(g);
    else for(auto& g:progress::goals)add(g);
    return q;
}
// When the save has no such record, which happens in the DAIMA stories: the side quest that runs, from the
// save's own list of quests and steps (save+0x508a8, 0x48 each), with the words of that step.
QuestList RunningSide(const game::Mem& m,game::U save,int story){
    QuestList q;
    if(story<=0||!game::Mem::Heap(save))return q;
    const auto list=m.P(save+0x508a8);const unsigned n=m.D(save+0x508b0);
    if(!game::Mem::Heap(list)||n>256||n>m.D(save+0x508b4))return q;
    static std::map<game::U,std::string> names;
    int step=-1;
    for(unsigned i=0;i<n;++i){
        const auto key=m.P(list+0x48*i);
        if(!unsigned(key))continue;
        auto& name=names[key];
        if(name.empty())name=progress::Name(m,key);
        if(name.rfind("Sub_",0)!=0)continue;
        for(auto& a:progress::awayQuests)if(a.story==story&&name==a.id){q.id=name;q.title=a.title;step=int(m.D(list+0x48*i+8));}
    }
    int from=-1,goal=-1;
    for(auto& p:progress::awayPhases)if(q.id==p.id&&p.phase<=step&&p.phase>from){from=p.phase;q.text=p.body;}
    if(from<0)return {};                                            // not under way yet
    for(auto& g:progress::awayGoals)if(q.id==g.id&&g.phase>=from&&g.phase<=step)goal=std::max(goal,int(g.phase));
    for(auto& g:progress::awayGoals)if(q.lines.size()<4&&q.id==g.id&&g.phase==goal)q.lines.push_back({g.item,-1,g.num});
    return q;
}
// Some lines leave a place open ("Head toward <var 1> on the World Map!"). The save has the line only, the
// quest tables know the place that goes with this step.
std::string WithPlace(const game::Mem& m,game::U save,int story,const std::string& id,const std::string& row){
    if(row.empty()||row.find('~')!=std::string::npos)return row;
    int step=-1;bool looked=false;std::string found;int from=-1;
    auto look=[&](const progress::Phase& p){
        if(id!=p.id)return;
        const std::string body=p.body;
        if(body.size()<=row.size()||body[row.size()]!='~'||body.compare(0,row.size(),row))return;
        if(!looked&&game::Mem::Heap(save)){
            looked=true;
            const auto list=m.P(save+0x508a8);const unsigned n=m.D(save+0x508b0);
            if(game::Mem::Heap(list)&&n<=256)for(unsigned i=0;i<n;++i)
                if(progress::Name(m,m.P(list+0x48*i))==id){step=int(m.D(list+0x48*i+8));break;}
        }
        if(found.empty()||(p.phase<=step&&p.phase>from)){found=body;from=p.phase;}
    };
    if(story)for(auto& p:progress::awayPhases)look(p);
    else for(auto& p:progress::phases)look(p);
    return found.empty()?row:found;
}
// The main line of the save's record, for the Story page while the next mission has not begun.
std::string LastObjective(const game::Mem& m,game::U save,int story){
    const auto q=ReadQuestList(m,save,story,false);
    return WithPlace(m,save,story,q.id,q.text);
}
// The bag knows ordinary items at once; the panel knows the rest ("3/6").
void FreshCounts(Instance& s,const game::Mem& m,QuestList& q,game::U panel,bool side){
    for(size_t i=0;i<q.lines.size();++i){
        auto& l=q.lines[i];int slot=0;
        for(auto& g:progress::goals)if(g.slot&&l.row==g.item){slot=g.slot;break;}
        if(!slot)for(auto& g:progress::awayGoals)if(g.slot&&l.row==g.item){slot=g.slot;break;}
        uint32_t n=0;
        if(slot&&m.Read(BagAt(s.journal.save,Purse(s.story.story))+0x19c8+(slot-38)*12,n)&&n<=999){l.have=int(n);continue;}
        if(i>2||!game::Mem::Heap(panel))continue;
        const auto row=m.P(panel+(side?0x478:0x438)+8*i),box=game::Mem::Heap(row)?m.P(row+0x400):0;
        const auto core=game::Mem::Heap(box)?m.P(box+0x4c0):0,f=game::Mem::Heap(core)?m.P(core+0x128):0;
        int have=0,want=0;char end=0;
        if(game::Mem::Heap(f)&&std::sscanf(PaletteString<64>(m,f+40).c_str(),"%d/%d%c",&have,&want,&end)==2&&want==l.want)l.have=have;
    }
}
// Read the HUD's localized text rather than the selected Story tab entry.
void ReadObjective(Instance& s,const game::Mem& m,bool viewing,int yards) {
    const auto h=m.h;
    auto field=game::U(I(h,"pc.field"));
    auto panel=game::Mem::Heap(field)?m.P(field+0x638):0;
    if(!viewing||!game::Mem::Heap(panel))panel=0;
    if(s.objectiveRef.ptr!=panel || s.ticks%12==0){
        s.objective.clear();
        s.objectiveRef={-1,0};
        if(panel && m.ObjName(m.P(panel+16))=="Quest_Navi_C"){
            s.objectiveRef={int(m.D(panel+12)),panel};
            auto read=[&](game::U widget){
                if(!game::Mem::Heap(widget))return std::string();
                auto core=m.P(widget+0x4c0);
                if(!game::Mem::Heap(core))return std::string();
                auto f=m.P(core+0x128);
                return game::Mem::Heap(f)?PaletteString<384>(m,f+40):std::string();
            };
            s.objective=read(m.P(panel+0x428));
            // +0x3f8 is the notice of the quest that changed last, main or side.
            if(s.objective.empty()&&ReadQuestList(m,s.journal.save,s.story.story,true).id.empty())s.objective=read(m.P(panel+0x3f8));
        }
    }
    auto& pin=s.journal;
    // The banner keeps its last text after a mission, through every scene up to the next objective. The
    // save drops its record at once, and that record names the quest it belongs to.
    std::string objective=s.objective;QuestList main;
    if(viewing&&game::Mem::Heap(pin.save)){
        main=ReadQuestList(m,pin.save,s.story.story,false);
        const auto at=pin.save+progress::CurrentQuest(s.story.story);
        const auto now=progress::Name(m,m.P(at));
        // Seen in the main story only. In a story sold separately, no record at all proves nothing.
        // Between two missions the next one waits at step 0, and the way there still belongs to the last one:
        // "Head toward Lucca Village on the World Map!".
        if(main.id.empty()?s.story.story==0:main.id!=now&&m.D(at+8)!=0){objective.clear();main={};}
    }
    bool pinned=viewing&&!pin.id.empty();
    bool sub=pinned&&pin.sub&&!pin.caption.empty();
    // Side quest: a blue strip of its own under the main objective, or the only one.
    QuestList side=viewing?ReadQuestList(m,pin.save,s.story.story,true):QuestList{};
    if(viewing&&side.id.empty())side=RunningSide(m,pin.save,s.story.story);
    if(!side.id.empty()&&side.text.empty())side.text=side.title;
    side.text=WithPlace(m,pin.save,s.story.story,side.id,side.text);
    const bool other=pinned&&pin.sub&&pin.id!=side.id;   // the player pinned another one: that one stays
    if(other)side=PinnedList(s);
    if(side.text.empty())side={};
    if(!side.id.empty())sub=false;   // pinned or not, it has its own strip
    const bool alone=!side.id.empty()&&objective.empty(),both=!side.id.empty()&&!alone;
    bool show=viewing && (!objective.empty()||sub||alone||(pinned&&!pin.caption.empty()));
    QuestList list=side.id.empty()?main:side;
    if(!show)list={};
    FreshCounts(s,m,list,other?0:s.objectiveRef.ptr,!side.id.empty());
    const int rows=int(list.lines.size()),open=s.listFold?0:rows;
    PubI(h,"kk.sideOn",both);
    PubT(h,"kk.sideText",both?Msg(1040,60,33,'q',"FFF5DD","-",side.text):"");
    PubI(h,"kk.listFold",rows?s.listFold?2:1:0);
    PubI(h,"kk.listRows",open);PubI(h,"kk.listBlue",!side.id.empty());
    PubI(h,"kk.listY",both?72:0);
    for(int i=0;i<4;++i){
        const std::string k="kk.li"+std::to_string(i);const bool on=i<open;
        const auto l=on?list.lines[size_t(i)]:QuestList::Line{};const bool ok=l.have>=l.want;
        PubI(h,k+"on",on);PubI(h,k+"ok",on&&ok);
        PubT(h,k+"n",on?Msg(330,50,29,'l',ok?"CFFF8E":"FFF9EA","-",l.row):"");
        PubT(h,k+"c",on?Text(130,50,28,'r',ok?"CFFF8E":"FFE98A","-",l.have<0?"Need "+std::to_string(l.want):std::to_string(l.have)+" / "+std::to_string(l.want)):"");
    }
    // Tracking and "Arrived!" bars stand below all of this.
    auto& cook=s.cook;const int quests=(both?72:0)+(open?open*50+16:0);
    const int list2=cook.fold?0:cook.rows;
    PubI(h,"kk.rcY",(show?74:0)+quests);
    PubI(h,"kk.drop",quests+(cook.shown?72+(list2?list2*50+16:0):0));
    PubI(h,"kk.subPin",sub||alone);
    auto amount=pin.amount;
    if(rows||(pin.sub&&!side.id.empty()))amount.clear();   // the list below says it
    if(pinned&&!pin.sub&&!alone&&amount.empty()&&yards>=0)amount=std::to_string(yards)+" yd";
    PubT(h,"kk.progressBag",pinned&&!amount.empty()?Text(260,60,28,'r',"FFDA57","-",amount):"");
    PubI(h,"kk.bagCounter",pinned&&!amount.empty());
    // The Map tab has all of this itself: the banner goes with the radar, and so does the notice
    // below it (field +0x7b8, the red book and its "COMPLETE!" strip).
    s.questHud.Update(s.game,m,viewing,s.objectiveRef);
    {
        const auto at=viewing&&game::Mem::Heap(field)?m.P(field+0x7b8):0;
        const bool there=game::Mem::Heap(at);
        s.notice.Update(s.game,m,there,there?game::Ref{int(m.D(at+12)),at}:game::Ref{-1,0});
    }
    PubI(h,"kk.hasObjective",show);
    int w=pinned&&!amount.empty()?770:1040;
    PubT(h,"kk.mapObjective",!show?"":alone?Msg(w,60,33,'q',"FFF5DD","-",side.text):sub||objective.empty()?Msg(w,60,33,'q',"FFF5DD","-",pin.caption):Text(w,60,35,'q',"FFF5DD","s210C04",objective));
}
