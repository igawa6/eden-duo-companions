// What the things in the bag are good for: meals to cook and their effects, vehicle parts, gifts.
// The tables hold ids and numbers from the game's own item tables (tools/cookbook.py). Everything here
// only reads. Cooking, eating and building stay in the game, this page finds the way to them.
struct Pair { int id,n; };
struct Dish { int id;const char* art;int minutes,recipe;Pair effect[3],boost[3],need[5]; };   // recipe: bag slot of a course's recipe, -1 not to be cooked. Ids 3xxxx: grilled as they are at a campfire
struct Part { int id,type,rank,zeni;Pair gain[4],need[5]; };
struct Source { int id,wild;unsigned areas,sold; };
struct Gift { int id,friendship,points[7],lift[7]; };
struct Limit { int id,most[7]; };
#include "kk_cookbook_gen.inc"
template<class T,size_t N> const T* Row(const T (&list)[N],int id){for(auto& e:list)if(e.id==id)return &e;return nullptr;}

const char* StatName(int k){static const char* n[]={"HP","Ki","Melee ATK","Ki ATK","Melee DEF","Ki DEF","Critical","EXP","Z Orbs"};return k>=0&&k<9?n[k]:"";}
string Tenths(int v){return HpNumber(unsigned(v/10))+(v%10?"."+to_string(v%10):"");}
string Effect(const Pair* e,int count,bool percent){
    string s;
    // The game writes both ATK or both DEF values one by one. Equal ones share a name here to fit the line.
    for(int i=0;i<count&&e[i].n;++i){
        int k=e[i].id;const char* name=StatName(k);
        if(i+1<count&&e[i+1].n==e[i].n&&e[i+1].id==k+1&&(k==2||k==4)){name=k==2?"all ATK":"all DEF";++i;}
        // Lines break between two effects, never inside one.
        string one=string("+")+Tenths(e[i].n)+(percent?"% ":" ")+name;
        for(size_t at;(at=one.find(' '))!=string::npos;)one.replace(at,1,"\xC2\xA0");
        s+=(s.empty()?"":"\xC2\xA0\xC2\xA0 ")+one;
    }
    return s;
}
string PartGain(const Part& p){
    static const char* n[]={"","Top speed","Jump","Battery","Search range","Acceleration","Turning","Hovercar part","Walker part"};
    auto& g=p.gain[0];
    return g.id<1||g.id>8?"":g.id>6?n[g.id]:string(n[g.id])+(g.n>0?" +":" ")+to_string(g.n);
}
// The pictures are 372 by 256 with a wide empty border: a single dish sits in the middle, a course fills it.
string DishArt(const char* art,int size){return string("module:kk:x:Cook_")+art+(*art=='5'?":@25,0,322,256:=":":@71,24,230,230:=")+to_string(size)+","+to_string(size);}
string ItemRow(int id){return (id/10000==9?"Course_":"Item_")+to_string(id)+"_Name";}

// The bag of the main story, read once per refresh.
struct Pantry {
    std::map<int,int> have;bool ok=false;unsigned recipes[768]{};
    Pantry(const Mem& m,U save,int purse){
        static constexpr int offsets[]={0,0xc00,0x1800,0x3000,0x4800};
        unsigned data[768]{};
        if(!Mem::Heap(save))return;
        for(int g=1;g<4;++g){
            if(!m.Read(BagAt(save,purse)+offsets[g],data))return;
            for(auto& i:bagItems)if(i.group==g&&data[i.slot*3]<=999)have[i.id]+=int(data[i.slot*3]);
        }
        ok=!purse&&m.Read(BagAt(save,0)+0x6c00,recipes);
    }
    int count(int id)const{auto i=have.find(id);return i==have.end()?0:i->second;}
    bool known(const Dish& d)const{return !d.recipe||(d.recipe>0&&recipes[d.recipe*3]>0&&recipes[d.recipe*3]<=999);}
    // How many can be made, and how many kinds of ingredients are short.
    std::pair<int,int> make(const Pair* need)const{
        int most=999,lack=0;
        for(int i=0;i<5&&need[i].id;++i){int h=count(need[i].id);most=std::min(most,h/need[i].n);lack+=h<need[i].n;}
        return {most==999?0:most,lack};
    }
};
int Worth(const Dish& d){int v=0;for(auto& b:d.boost)v+=b.n*(b.id==0?1:b.id==1?500:20);return v;}
int BoardRank(int board,int level){int r=1;while(r<10&&level>=boards[board].threshold[r-1])++r;return r;}

// Where an item comes from in the area the player is in: map markers in order of preference.
std::vector<int> Places(int id,int area){
    std::vector<int> v;auto s=Row(sources,id);
    if(!s||area<1||area>11)return v;
    if(s->wild&&(s->areas>>area&1))v.push_back(s->wild);
    if(s->sold>>area&1)v.push_back(id/10000==5?3:1);
    return v;
}
void CookView(Instance& s,const Mem& m,U save){
    auto& c=s.cook;auto h=m.h;
    auto text=[&](const string& k,string v){s.bagText["bag."+k]=std::move(v);};
    auto num=[&](const string& k,int v){s.bagNumbers["bag."+k]=v;};
    for(auto k:{"cooks","dish","part","uses","gift","needs","go","second","back","found"})num(k,0);
    num("view",c.view);num("pick",s.bagPick);
    c.targets.clear();
    const int group=s.bagGroup;
    if(group<1||group>4)return;
    Pantry bag(m,save,Purse(s.story.story));
    num("cooks",group==1&&bag.ok);
    if(!bag.ok)c.view=0;
    if(group!=1)num("view",0);
    auto needs=[&](const Pair* need){
        int n=0;
        for(int i=0;i<5&&need[i].id;++i,++n){
            string k=to_string(i);int have=bag.count(need[i].id);bool ok=have>=need[i].n;
            const BagItem* item=nullptr;for(auto& b:bagItems)if(b.id==need[i].id){item=&b;break;}
            auto dish=need[i].id/10000==2?Row(dishes,need[i].id):nullptr;
            text("na"+k,dish&&*dish->art?DishArt(dish->art,38):BagArt(item?item->icon:24,38));
            text("nt"+k,Msg(330,38,26,'l',"FFF9EA","-",ItemRow(need[i].id)));
            text("nc"+k,Text(140,38,26,'r',ok?"CFFF8E":"FFB59A","-",to_string(have)+" / "+to_string(need[i].n)));
            num("nk"+k,ok);
        }
        num("needs",n);
    };
    // The big button: the nearest place that helps.
    auto button=[&](std::vector<int> kinds,const char* go,const char* none){
        int best=-1,far=0;
        for(int k:kinds)if(k>0&&k<int(c.near.size())&&c.near[size_t(k)]>=0&&(best<0||c.near[size_t(k)]<far)){best=k;far=c.near[size_t(k)];}
        c.targets=best<0?std::vector<int>{}:std::vector<int>{best};
        num("go",best<0?2:1);
        text("goText",Text(268,60,31,'c',best<0?"C9B8AA":"321708","-",best<0?none:go));
        text("goWide",Text(500,60,32,'c',best<0?"C9B8AA":"321708","-",best<0?none:go));
    };
    if(group==1&&c.view){   // everything the ingredients can make, the best first, then what is nearly there
        struct Item { const Dish* d;int n,lack; };std::vector<Item> list;
        for(auto& d:dishes)if(d.recipe>=0&&bag.known(d)){auto [n,lack]=bag.make(d.need);if(d.id/10000!=3||n)list.push_back({&d,n,lack});}
        // A dish chosen on another list comes first, so it is in sight.
        std::stable_sort(list.begin(),list.end(),[&](auto& a,auto& b){
            const bool x=a.d->id==c.lead,y=b.d->id==c.lead;if(x!=y)return x;
            return a.lack!=b.lack?a.lack<b.lack:Worth(*a.d)>Worth(*b.d);});
        const Item* on=nullptr;
        for(auto& e:list)if(e.d->id==s.bagPick)on=&e;
        if(!on&&!list.empty()){on=&list.front();s.bagPick=on->d->id;}
        int i=0;
        for(auto& e:list){
            string n=to_string(i++);const bool yes=&e==on;const char* col=yes?"5A3A02":e.lack?"E6DCD2":"FFF9EA";
            num("id"+n,e.d->id);num("on"+n,yes);num("off"+n,!yes&&e.lack);
            text("art"+n,DishArt(e.d->art,72));
            text("row"+n,Msg(354,70,31,'l',col,"-",ItemRow(e.d->id)));
            text("num"+n,Text(130,70,e.lack?25:30,'r',yes?"5A3A02":e.lack?"FFE98A":"FFF9EA","-",e.lack?to_string(e.lack)+" missing":"x"+to_string(e.n)));
        }
        num("count",i);
    }
    const int id=s.bagPick;
    if(group==1)if(auto d=Row(dishes,id)){
        auto [n,lack]=bag.make(d->need);
        num("dish",1);
        text("name",Msg(520,56,36,'l',"471A07","-",ItemRow(id)));
        if(*d->art)text("large",DishArt(d->art,130));
        const bool cook=c.view&&d->recipe>=0;
        text("state",cook&&lack?Text(340,44,29,'l',"FFB59A","-",to_string(lack)+(lack==1?" ingredient short":" ingredients short"))
                             :Text(340,44,30,'l',"FFF9EA","-",cook?"You can cook "+to_string(n):"You have "+to_string(bag.count(id))));
        text("span",Text(340,38,25,'l',"FFE9C0","-","For "+to_string(d->minutes)+" minutes"));
        text("effect",Text(340,72,d->effect[1].n?26:29,'l',"CFFF8E","-",Effect(d->effect,3,true)));
        const string up=Effect(d->boost,3,false);
        text("boost",Text(510,54,31,'l',"FFE98A","-",up.empty()?"Nothing permanent":up));
        if(d->recipe>=0&&bag.ok&&bag.known(*d)){
            needs(d->need);
            num("second",c.view?c.pin==id?2:1:0);
            if(!c.view)num("go",3);   // "Cook more" opens the other list
            // Courses are Chi-Chi's. Cooks in towns make single dishes, campfires grill meat and fish.
            else if(!lack)button(d->recipe?std::vector<int>{18}:id/10000==3?std::vector<int>{64}:std::vector<int>{2,18},"Go cook",
                                 d->recipe?"Not Chi-Chi's area":id/10000==3?"No campfire here":"No cook here");
            else if(d->recipe)button({2,18},"Cook missing","No cook here");
            else{
                std::vector<int> where;
                for(auto& e:d->need)if(e.id&&bag.count(e.id)<e.n)for(int k:Places(e.id,c.area))where.push_back(k);
                button(where,"Find missing","Not in this area");
            }
        }
    }
    if(group==2||group==3){
        auto src=Row(sources,id);
        if(src&&!Purse(s.story.story)){
            const unsigned areas=src->areas|src->sold;const bool here=c.area>0&&(areas>>c.area&1);
            int first=0,others=0;for(int a=1;a<12;++a)if(areas>>a&1){if(!first)first=a;else ++others;}
            num("found",areas!=0);
            char row[64];std::snprintf(row,sizeof row,"Area_%02d",first);
            text("where",here?Text(340,44,28,'l',"CFFF8E","-","In this area")
                             :Msg(340,44,28,'l',"FFE98A","-",string(row)+(others?"|  and "+to_string(others)+" more":"")));
            auto kinds=Places(id,c.area);button(kinds,"",here?"No spot on this map":"None in this area");
            if(!c.targets.empty()){
                const int k=c.targets[0];
                const char* name=k==7?"Minimap_Mapicon_Hunting":k==6?"Minimap_Mapicon_Collecting":k==5?"Minimap_Mapicon_Fishing":k==8?"Minimap_Mapicon_Ore":k==3?"Minimap_Mapicon_Material":"Minimap_Mapicon_FoodStuff";
                text("goWide",Msg(500,60,32,'c',"321708","-",string(name)+"|   "+to_string(c.near[size_t(k)])+" yd"));
                text("goText",Text(268,60,31,'c',"321708","-","Find more"));
            }
        }
        const Part* open=group==3&&c.part?Row(parts,c.part):nullptr;
        const int rank=BoardRank(3,s.community.level[3]);
        if(open){
            auto [n,lack]=bag.make(open->need);
            num("part",1);num("found",0);
            text("name",Msg(520,56,36,'l',"471A07","-",ItemRow(open->id)));
            text("large",BagArt(24,162));
            text("state",Text(340,44,29,'l',lack||rank<open->rank?"FFB59A":"FFF9EA","-",rank<open->rank?"Development rank "+to_string(open->rank):lack?to_string(lack)+(lack==1?" material short":" materials short"):"You can build it"));
            text("span",Text(340,38,25,'l',"FFE9C0","-","Costs "+HpNumber(unsigned(open->zeni))+" Zeni"));
            string gain;static const char* w[]={"","Top speed","Jump","Battery","Search range","Acceleration","Turning","Hovercar part","Walker part"};
            for(auto& g:open->gain)if(g.id)gain+=(gain.empty()?"":"   ")+string(w[g.id])+(g.n?(g.n>0?" +":" ")+to_string(g.n):"");
            const int kind=open->gain[0].id;
            text("effect",Text(340,72,27,'l',"CFFF8E","-",kind==1||kind==7?"For the hovercar":kind==2||kind==8?"For the walker":"For both machines"));
            text("boost",Text(510,54,28,'l',"FFE98A","-",gain));
            needs(open->need);num("back",1);
            if(!lack&&rank>=open->rank)button({17},"Go build","No workshop here");
            else{
                std::vector<int> where;
                for(auto& e:open->need)if(e.id&&bag.count(e.id)<e.n)for(int k:Places(e.id,c.area))where.push_back(k);
                if(lack)button(where,"Find missing","Not in this area");else num("go",0);
            }
        }else if(bag.ok){
            struct Use { int id,n,lack,worth;string gain,art; };std::vector<Use> list;
            auto uses=[&](const Pair* need){for(int i=0;i<5;++i)if(need[i].id==id)return true;return false;};
            if(group==2){for(auto& d:dishes)if(d.recipe>=0&&uses(d.need)){
                auto [n,lack]=bag.make(d.need);if(d.id/10000!=3||n)list.push_back({d.id,n,lack,Worth(d),Effect(d.effect,3,true),DishArt(d.art,74)});
            }}else for(auto& p:parts)if(p.type<3&&uses(p.need)){
                auto [n,lack]=bag.make(p.need);const bool low=rank<p.rank;
                list.push_back({p.id,low?-p.rank:n,lack,p.gain[0].id>6?-1:p.rank*100+p.gain[0].n,PartGain(p),BagArt(24,74)});
            }
            std::stable_sort(list.begin(),list.end(),[](auto& a,auto& b){
                const int x=a.n<0?2:a.lack>0,y=b.n<0?2:b.lack>0;return x!=y?x<y:a.worth>b.worth;});
            int i=0;
            for(auto& e:list){
                string n=to_string(i++);
                num("ud"+n,e.id);text("ua"+n,e.art);
                text("un"+n,group==2&&e.id==id?Text(296,46,27,'l',"FFF9EA","-","Grilled at a campfire"):Msg(296,46,27,'l',"FFF9EA","-",ItemRow(e.id)));
                text("ug"+n,Text(296,38,24,'l',"CFFF8E","-",e.gain));
                text("us"+n,Text(136,84,25,'r',e.n<0||e.lack?"FFE9C0":"FFE98A","-",e.n<0?"Rank "+to_string(-e.n):e.lack?to_string(e.lack)+" missing":(group==2?"Cook ":"Build ")+to_string(e.n)));
            }
            num("uses",i);
        }
    }
    if(group==4)if(auto g=Row(gifts,id);g&&!Purse(s.story.story)){
        int board=0;while(board<7&&!g->points[board])++board;
        if(board<7){
            static const char* names[]={"Z Warrior","Cooking","Training","Development","Gods","Adult","Adventure"};
            num("gift",1);
            const int level=s.community.level[board],rank=BoardRank(board,level),points=g->points[board],lift=g->lift[board];
            text("state",Text(340,44,30,'l',"FFF9EA","-","You have "+to_string(s.bagHave)));
            text("raise",Text(340,44,28,'l',"CFFF8E","-",string(names[board])+" +"+to_string(points)+(lift?", limit too":"")));
            text("ranks",Text(340,40,25,'l',"FFE98A","-",rank<10?to_string(boards[board].threshold[rank-1]-level)+" points to rank "+to_string(rank+1):"The board is at rank 10"));
            struct Who { int id,now,gain,cap; };std::vector<Who> list;
            for(int t=0;t<boards[board].count;++t){
                const int who=s.community.ids[board][t];auto lim=Row(limits,who);U at=who?Data(m,save,who):0;
                float now=0,over=0;
                if(!lim||!at||!m.Read(at+0x41c+4*(board+1),now)||!m.Read(at+0x61c+4*(board+1),over)||!(now>=0&&now<=99900)||!(over>=0&&over<=99))continue;
                // Points are kept times 100, the lift is not. Nobody gets past 30 on any board.
                const int have=int(now/100),cap=std::min(30,lim->most[board]+int(over));
                list.push_back({who,have,std::max(0,std::min(points,std::min(30,cap+lift)-have)),cap});
            }
            std::stable_sort(list.begin(),list.end(),[](auto& a,auto& b){return a.gain!=b.gain?a.gain>b.gain:a.cap-a.now>b.cap-b.now;});
            int n=0;
            for(auto& e:list){
                if(n==3||!e.gain)break;
                string k=to_string(n++);auto badge=Badge(e.id);
                text("ga"+k,Portrait(e.id,84));
                text("gn"+k,badge?Msg(270,46,29,'l',"FFF9EA","-",badge->name):"");
                text("gp"+k,Text(270,38,24,'l',"FFE9C0","-",to_string(e.now)+" of "+to_string(e.cap)+" points"));
                text("gg"+k,Text(120,84,34,'r',"CFFF8E","-","+"+to_string(e.gain)));
            }
            num("gives",n);
        }
    }
    (void)h;
}
// The recipe or part the player pinned: its shopping list stands on the Map tab, under the quests.
void PinnedRecipe(Instance& s,const Mem& m,U save,bool viewing){
    auto h=m.h;auto& c=s.cook;
    const Dish* d=c.pin?Row(dishes,c.pin):nullptr;
    const bool on=viewing&&d&&!Purse(s.story.story)&&Mem::Heap(save);
    PubI(h,"kk.rcOn",on);c.shown=on;
    if(!on){PubI(h,"kk.rcRows",0);return;}
    if(s.ticks%10==0||c.fresh){
        c.fresh=false;Pantry bag(m,save,0);
        auto [n,lack]=bag.make(d->need);c.rows=0;
        c.text["kk.rcArt"]=DishArt(d->art,58);
        c.text["kk.rcName"]=Msg(640,56,31,'l',"FFF9EA","-",ItemRow(d->id));
        c.text["kk.rcState"]=Text(300,56,27,'r',lack?"FFE98A":"CFFF8E","-",lack?to_string(lack)+" missing":"Ready to cook");
        for(int i=0;i<5;++i){
            string k=to_string(i);const bool row=d->need[i].id;const int have=row?bag.count(d->need[i].id):0;const bool ok=have>=d->need[i].n;
            if(row)++c.rows;
            c.ok[i]=row&&ok;
            c.text["kk.rcN"+k]=row?Msg(330,50,29,'l',ok?"CFFF8E":"FFF9EA","-",ItemRow(d->need[i].id)):"";
            c.text["kk.rcC"+k]=row?Text(130,50,28,'r',ok?"CFFF8E":"FFE98A","-",to_string(have)+" / "+to_string(d->need[i].n)):"";
        }
        c.lack=lack;
    }
    const int rows=c.fold?0:c.rows;
    PubI(h,"kk.rcRows",rows);PubI(h,"kk.rcFold",c.fold);
    for(int i=0;i<5;++i)PubI(h,"kk.rcK"+to_string(i),c.ok[i]);
    for(auto& e:c.text)PubT(h,e.first,e.second);
}
