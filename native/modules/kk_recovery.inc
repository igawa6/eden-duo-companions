// Field recovery, v1.70. The active status points to its backing character
// record. Only proceed if the character, exact HP and field gauge agree.
// The Use button on the Items tab: 1-3 a fixed amount, 4-6 a share of the maximum, 0 for the rest.
// Bag slots 1-6 are the usual ones, 23-28 those of the 23rd tournament, 29-34 and 41-46 DAIMA's bugs.
int HealButton(int slot){
    for(int first:{1,23,29,41})if(slot>=first&&slot<first+6)return slot-first+1;
    return 0;
}
bool RecoveryState(const Mem& m,U save,int actor,int purse,int slot,int who,Recovery::Snapshot& q){
    // Fighters of a story sold separately use that story's bag, all others the main one.
    if(actor<0||actor>=40||(actor<12)!=(purse==0)||!FieldReady(m,save)||m.ObjName(m.P(save+16))!="ATSaveGame")return false;
    q.world=I(m.h,"ue.world");q.who=who;q.save=save;
    // Supports have the same status and record as the leader, but no gauge on the screen.
    q.pawn=I(m.h,who==1?"fight.ally0":who==2?"fight.ally1":"ue.pawn");
    U component=m.P(q.pawn+0x7e8),base=save+0x100+actor*0x300;
    if(!Mem::Heap(q.pawn)||!Mem::Heap(component)||m.P(component+0xb8)!=q.pawn||m.P(component+0xc0)!=q.world||
       (!who&&m.ObjName(m.P(component+16))!="ATMainPlayerAttributeComponent"))return false;
    q.status=m.P(component+0xc8);
    double cap;
    if(!Mem::Heap(q.status)||m.ObjName(m.P(q.status+16))!="ATPlayerStatusInstance"||
       m.P(q.status+0x388)!=base||!m.Read(q.status+0x28,cap)||!(cap>=1&&cap<=1000000000))return false;
    q.maximum=unsigned(cap);q.life=base+0x2d0;
    // The record is a rounded copy: full HP can be up to 4 off, above or below.
    if(!m.Read(q.life,q.hp)||!q.hp||q.hp>q.maximum+4)return false;
    if(q.hp+4>=q.maximum)q.maximum=q.hp;
    q.display=0;
    if(!who){
        U gauge=q.world;
        for(int off:{368,56,0,48,704,1176,968,1232}){
            gauge=m.P(gauge+off);if(!Mem::Heap(gauge))return false;
        }
        q.display=gauge+0x414;
        float hp,maxHp;
        if(m.ObjName(m.P(gauge+16))!="Battle_Gauge_Hp_P_C"||
           !m.Read(q.display,hp)||!m.Read(q.display+4,maxHp)||hp!=float(q.hp)||maxHp!=float(cap))return false;
    }
    const U board=save+0x95620+7*0x204;
    unsigned leader,level;
    if(!m.Read(board+8,leader)||!m.Read(board+4,level)||level>10000)return false;
    // CommunitySkillAdventure ranks 1,4,7,10. Closed boards have no bonus.
    if(leader==unsigned(boards[6].leader))
        q.bonus=level>=300?100:level>=127?20:level>=37?15:10;
    else if(leader||level)return false;
    q.purse=purse;q.slot=slot;q.count=0;
    return !HealButton(slot)||(m.Read(BagAt(save,purse)+12*slot,q.count)&&q.count<=999);
}
unsigned RestoreAmount(const Recovery::Snapshot& q){
    U base=0;
    if(HealButton(q.slot))for(auto& a:healRows)if(a.slot==q.slot)base=a.flat?a.flat*100ULL:U(q.maximum)*unsigned(a.percent);
    return std::min(q.maximum-q.hp,unsigned(std::min<U>(base*(100+q.bonus)/10000,q.maximum)));
}
bool ApplyRecovery(Instance& s,const Mem& m,int actor,const Recovery::Snapshot& q){
    Recovery::Snapshot now;
    if(!RecoveryState(m,q.save,actor,q.purse,q.slot,q.who,now)||!(now==q)||!q.count||!HealButton(q.slot))return false;
    unsigned next=q.hp+RestoreAmount(q);
    if(next<=q.hp)return false;
    auto h=m.h;
    auto bits=[](float value){unsigned x;std::memcpy(&x,&value,4);return x;};
    struct Word { U addr;unsigned oldValue,newValue; };
    Word words[]={{BagAt(q.save,q.purse)+12*q.slot,q.count,q.count-1},
                  {q.life,q.hp,next},{q.display,bits(float(q.hp)),bits(float(next))}};
    auto same=[&](){return FieldReady(m,q.save)&&U(I(h,q.who==1?"fight.ally0":q.who==2?"fight.ally1":"ue.pawn"))==q.pawn&&m.P(q.status+0x388)==q.life-0x2d0;};
    auto check=[&](U addr,unsigned expected){unsigned v;return m.Read(addr,v)&&v==expected;};
    auto put=[&](U addr,unsigned v){return h->write_memory(h->userdata,addr,&v,4)&&check(addr,v);};
    const int total=q.display?3:2;int attempted=0;
    for(int i=0;i<total;++i){
        auto& w=words[i];
        if(!same()||!check(w.addr,w.oldValue))break;
        ++attempted;
        if(!put(w.addr,w.newValue))break;
    }
    if(attempted==total&&same()&&std::all_of(words,words+total,[&](auto w){return check(w.addr,w.newValue);}))return true;
    while(attempted){
        auto& w=words[--attempted];
        if(same()&&check(w.addr,w.newValue))put(w.addr,w.oldValue);
        if(!check(w.addr,w.oldValue))s.recovery.blocked=true;
    }
    return false;
}
string HpNumber(unsigned amount){
    auto text=to_string(amount);
    for(int k=int(text.size())-3;k>0;k-=3)text.insert(k,",");
    return text;
}
struct BagItem { int group,slot,id,icon; };
static constexpr BagItem bagItems[]={
#include "kk_bag_rows.inc"
};
string BagArt(int cell,int size){
    return "module:kk:x:AT/Content/Art/UI/Icon_Item/Tex/Icon_Item:@"+to_string(cell%6*136)+","+
        to_string(cell/6*136)+",136,136:="+to_string(size)+","+to_string(size);
}
#include "kk_cookbook.inc"
void Inventory(Instance& s,const Mem& m,U save){
    auto h=m.h;
    auto page=h->get_text?h->get_text(h->userdata,"__page"):nullptr;
    const int group=s.cook.tab;
    if(!page||std::strcmp(page,"items")){s.bagGroup=-1;s.bagPick=0;s.cook.part=0;PubI(h,"bag.tab",group);return;}
    if(group!=s.bagGroup){s.bagGroup=group;if(group!=5&&!std::exchange(s.cook.keep,false))s.bagPick=0;s.bagDirty=true;}
    if(s.bagDirty||s.ticks%15==0||s.recovery.command){
        s.bagDirty=false;
        s.bagText.clear();s.bagNumbers.clear();
        unsigned data[768]{};
        static constexpr int offsets[]={0,0xc00,0x1800,0x3000,0x4800};
        int count=0;
        const BagItem* chosen=nullptr;
        if(group>=0&&group<5&&!(group==1&&s.cook.view)&&Mem::Heap(save)&&m.Read(BagAt(save,Purse(s.story.story))+offsets[group],data)){
            for(auto& item:bagItems)if(item.group==group&&data[item.slot*3]>0&&data[item.slot*3]<=999){
                if(!chosen||s.bagPick==item.id)chosen=&item;
                string n=to_string(count++);
                s.bagNumbers["bag.id"+n]=item.id;
                s.bagText["bag.num"+n]=Text(100,70,30,'r',"FFF9EA","-","x"+to_string(data[item.slot*3]));
                {auto dish=group==1?Row(dishes,item.id):nullptr;s.bagText["bag.art"+n]=dish&&*dish->art?DishArt(dish->art,72):BagArt(item.icon,72);}
                s.bagText["bag.row"+n]=Msg(384,70,32,'l',"FFF9EA","-","Item_"+to_string(item.id)+"_Name");
            }
        }
        s.bagNumbers["bag.count"]=count;
        s.recovery.slot=chosen&&!group?chosen->slot:0;
        s.bagNumbers["bag.heal"]=HealButton(s.recovery.slot);
        if(chosen){
            s.bagPick=chosen->id;s.bagHave=int(data[chosen->slot*3]);
            string row="Item_"+to_string(chosen->id);
            s.bagText["bag.name"]=Msg(520,56,36,'l',"471A07","-",row+"_Name");
            s.bagText["bag.have"]=Text(330,50,29,'l',"FFE9C0","-","You have "+to_string(data[chosen->slot*3]));
            s.bagText["bag.give"]="";
            s.bagText["bag.large"]=BagArt(chosen->icon,162);
            s.bagText["bag.desc"]="module:kk:desc:"+row;
            if(group==0)for(auto& a:healRows)if(a.slot==chosen->slot)
                s.bagText["bag.give"]=Text(330,56,34,'l',"CFFF8E","-",string{}+
                    (a.flat?HpNumber(unsigned(a.flat))+" HP":a.percent==100?"all HP":to_string(a.percent)+"% of max HP"));
            for(int i=0;i<count;++i){
                string n=to_string(i);
                const bool on=s.bagNumbers["bag.id"+n]==chosen->id;
                s.bagNumbers["bag.on"+n]=on;
                if(on){   // dark letters on the yellow row
                    s.bagText["bag.num"+n]=Text(100,70,30,'r',"5A3A02","-","x"+to_string(data[chosen->slot*3]));
                    s.bagText["bag.row"+n]=Msg(384,70,32,'l',"5A3A02","-","Item_"+to_string(chosen->id)+"_Name");
                }
            }
        }
        CookView(s,m,save);
        s.bagNumbers["bag.tab"]=group;
    }
    // HP of the three fighters for "Who gets it": the save record is what counts, the maximum comes from the status.
    static constexpr const char* keys[]={"fight.hero","fight.ally0","fight.ally1"};
    for(int i=0;i<3;++i){
        const U actor=U(I(h,keys[i])),part=Mem::Heap(actor)?m.P(actor+0x7e8):0,stats=Mem::Heap(part)?m.P(part+0xc8):0;
        double cap=0;unsigned hp=0;
        if(!Mem::Heap(stats)||!m.Read(stats+0x28,cap)||!(cap>=1&&cap<=1e9)||!Mem::Heap(m.P(stats+0x388))||!m.Read(m.P(stats+0x388)+0x2d0,hp)||hp>cap+4)cap=hp=0;
        PubI(h,"kk.whoHp"+to_string(i),hp);PubI(h,"kk.whoTop"+to_string(i),(long long)cap);
    }
    for(auto& e:s.bagNumbers)PubI(h,e.first,e.second);
    for(auto& e:s.bagText)PubT(h,e.first,e.second);
}
void RecoveryAction(Instance& s,const Mem& m,U save,int actor,int who){
    auto h=m.h;auto& r=s.recovery;
    int cmd=std::exchange(r.command,0);
    auto page=h->get_text?h->get_text(h->userdata,"__page"):nullptr;
    bool here=page&&!std::strcmp(page,"items");
    if(!here){r.selected=r.notice=0;PubI(h,"kk.healNotice",0);r.quote={};return;}
    Recovery::Snapshot fresh;
    bool live=!r.blocked&&!I(h,"@flag:cmd.open")&&RecoveryState(m,save,actor,Purse(s.story.story),r.slot,who,fresh);
    int pick=live?s.bagNumbers["bag.heal"]:0;
    if(pick<1||pick>6||!fresh.count)pick=0;
    if(!live||pick!=r.selected)r.notice=0;
    if(pick&&cmd==pick&&r.selected==pick&&!r.notice&&fresh==r.quote&&RestoreAmount(fresh)){
        unsigned amount=RestoreAmount(fresh);
        if(ApplyRecovery(s,m,actor,fresh)){
            r.notice=52;
            r.feedback=Text(520,50,31,'c',"CFFF8E","-","Recovered "+HpNumber(amount)+" HP");
            live=RecoveryState(m,save,actor,fresh.purse,fresh.slot,who,fresh);
        }else live=false;
    }
    r.selected=live?pick:0;
    r.quote=live?fresh:Recovery::Snapshot{};
    if(r.notice>0){--r.notice;PubT(h,"kk.healed",r.feedback);}
    PubI(h,"kk.recover",live&&fresh.hp<fresh.maximum);
    PubI(h,"kk.fullHp",live&&fresh.hp==fresh.maximum);
    PubI(h,"kk.healPick",0);
    PubI(h,"kk.healNotice",r.notice);
    PubI(h,"kk.healError",r.blocked);
    PubI(h,"kk.healthLive",live);
    if(live){
        PubT(h,"kk.healthLine",Text(520,44,28,'c',"FFF2CD","-","HP  "+HpNumber(fresh.hp)+" / "+HpNumber(fresh.maximum)));
        PubT(h,"kk.healBoost",Text(540,50,27,'c',"FFDA57","-",fresh.bonus?
            "Adventure bonus   +"+to_string(fresh.bonus)+"%":"Instant recovery"));
    }
    if(r.selected){
        const unsigned amount=RestoreAmount(fresh);
        PubT(h,"kk.healPreview",Text(520,50,31,'c',"CFFF8E","-","+"+HpNumber(amount)+" HP"));
        PubT(h,"kk.healAfter",Text(550,50,29,'l',"FFF2CD","-","After use   "+HpNumber(fresh.hp+amount)+" HP"));
    }
}
