#pragma once
#include "live.h"
#include "history.h"
#include "tracker/tracker.h"
#include <algorithm>
#include <array>
#include <cstring>
#include <cstdio>
#include <string>

namespace spira::ui {
enum class Tab:uint8_t { Party, Journey, Collection, Dialogue };
constexpr int rows=6;
constexpr int page_key(bool x2,int g,int page){return 1000+int(x2)*100+10*g+page;}
inline std::string flag_key(bool x2,int group,int index) {
    char buf[28];
    std::snprintf(buf,sizeof buf,"spira.%d.%d.%02d",x2?2:1,group,index);
    return buf;
}

// Changes expire after roughly 2.5 seconds at the normal five samples per second.
// Compare only an unchanged active slot in one fight. Swapping a party member,
// reloading a save, or changing equipment must never look like damage.
struct Change {
    int amount=0;
    unsigned remaining=0;
    void feed(uint32_t before,uint32_t after,uint32_t old_limit,uint32_t limit){
        if(!limit||limit!=old_limit||before>limit||after>limit){
            *this={};
        }else if(before!=after){
            amount=int(after)-int(before);remaining=13;
        }else if(remaining && !--remaining){
            amount=0;
        }
    }
};
struct Recent {
    Change hp,mp;
    void feed(const Member& from,const Member& to){
        if(!from.active||!to.active||!from.name||!to.name||std::strcmp(from.name,to.name)){
            *this={};
            return;
        }
        hp.feed(from.hp,to.hp,from.max_hp,to.max_hp);
        mp.feed(from.mp,to.mp,from.max_mp,to.max_mp);
    }
};

struct Journal {
    // Flags are local checkmarks. Automatic evidence is kept separate and expires with the data.
    tracker::Flags flags[2][tracker::max_groups]{};
    bool x2=false;
    Tab tab=Tab::Party;
    int list=-1;
    int page[2][tracker::max_groups]{};
    int focus[2][tracker::max_groups]{};
    int party_page=0;
    // Reveals last only while viewing this list. Save flags never opt into spoilers.
    bool list_open=false;
    bool name_open=false;
    bool hint_open=false;
    void cover(){name_open=false;hint_open=false;}
    void leave_list(){list_open=false;cover();}
    int selected()const{return group()<0?-1:focus[x2][group()];}
    const char* section(int g)const {
        static constexpr const char* generic[2][8]={
            {"Story route","Language","Weapons","Trials","Memories","Hunts","Searches","Challenges"},
            {"Story route","Outfits","Records","Searches","Local goals","Upgrades","Abilities","Challenges"}};
        if(g<0||g>=tracker::groups(x2))return "";
        return list_open&&g==group()?tracker::group(x2,g).name:generic[x2][g];
    }
    bool known(int g,int i)const {
        return g>=0&&g==group()&&i>=0&&i<tracker::group(x2,g).size&&
           (list_open||(i==selected()&&name_open)||(g!=0&&tracker::checked(tracker::group(x2,g),automatic(g),i)));
    }
    bool show_hint()const{return group()>=0&&hint_open&&known(group(),selected());}
    const char* item_name(int i)const {
        return known(group(),i)?tracker::group(x2,group()).items[i].name:group()==0?"Milestone":"Undiscovered";
    }
    Frame frame{};
    std::array<Recent,10> recent{};
    History books[2];
    bool conversation=false, follow=true;
    const History& book()const {return books[x2];}
    Game last_seen=Game::Unknown;

    int group() const {return tab==Tab::Journey?0:tab==Tab::Collection?list:-1;}
    bool active() const {
        return frame.game==(x2?Game::X2:Game::X) && frame.count>0 && frame.count<=10;
    }
    int slot()const{
        int g=group();
        if(tab==Tab::Party)return active()?1:2;
        if(tab==Tab::Dialogue)return 4;
        if(g<0)return 3;
        return page_key(x2,g,page[x2][g]);
    }
    int pages() const {
        if(tab==Tab::Party)return active()?(frame.count+2)/3:1;
        return group()<0?1:(tracker::group(x2,group()).size+rows-1)/rows;
    }
    int offset() const {
        return tab==Tab::Party?party_page:group()<0?0:page[x2][group()];
    }
    void observe(const Frame& f,bool gap=false){
        const bool same_fight=!gap && frame.game==f.game && frame.mode==Mode::Battle &&
                              f.mode==Mode::Battle && frame.location==f.location &&
                              f.play_seconds>=frame.play_seconds && f.play_seconds-frame.play_seconds<=1;
        for(size_t i=0;i<recent.size();i++){
            if(same_fight&&int(i)<std::min(f.count,frame.count))
                recent[i].feed(frame.party[i],f.party[i]);
            else recent[i]={};
        }
        frame=f;
        if(hint_open&&!known(group(),selected()))hint_open=false;
        if(f.game!=Game::Unknown && last_seen!=f.game){
            if(tab==Tab::Party){x2=f.game==Game::X2;party_page=0;}
            last_seen=f.game;
        }
        if(!active() || party_page*3>=f.count)party_page=0;
        if(f.game==Game::Unknown){
            if(conversation){conversation=false;tab=Tab::Party;}
            return;
        }
        const bool sequel=f.game==Game::X2;
        bool added=books[sequel].record(f.line,f.play_seconds);
        if(conversation && (f.mode==Mode::Battle || books[sequel].quiet_ticks>=15 || x2!=sequel)){
            conversation=false;tab=Tab::Party;
        }
        if(added && follow && tab==Tab::Party && x2==sequel && f.mode!=Mode::Battle){
            tab=Tab::Dialogue;conversation=true;books[sequel].older=0;
        }
    }
    tracker::Flags automatic(int g)const{
        if(!active())return 0;
        if(g==0)return tracker::milestones(x2,frame.story,frame.chapter);
        if(g!=(x2?tracker::dressphere_group:tracker::primer_group))return 0;
        const auto word=x2?frame.dresspheres:frame.primers;
        return word<0?0:tracker::Flags(word)&tracker::mask(tracker::group(x2,g));
    }
    tracker::Flags marks(int g)const{return flags[x2][g] | automatic(g);}
    int done(int g)const{return tracker::count(tracker::group(x2,g),marks(g));}
    int count(bool complete)const{
        int n=0;
        for(int g=1;g<tracker::groups(x2);g++)
            n+=complete?done(g):tracker::group(x2,g).size;
        return n;
    }
    bool act(const char* what,int v) {
        if(!what)return false;
        if(!std::strcmp(what,"tab") && v>=0 && v<4){
            conversation=false;
            leave_list();
            tab=Tab(v);
            list=-1;
            if(tab==Tab::Party){
                party_page=0;
                if(frame.game!=Game::Unknown)x2=frame.game==Game::X2;
            }
            return true;
        }
        if(!std::strcmp(what,"game")&&(v==0||v==1)){
            conversation=false;
            if(x2!=bool(v)){
                leave_list();x2=bool(v);list=-1;party_page=0;
            }
            return true;
        }
        if(tab==Tab::Dialogue && !std::strcmp(what,"history")){
            if(v==2){follow=!follow;conversation=false;return true;}
            if(!books[x2].navigate(v))return false;
            conversation=false;
            return true;
        }
        if(!std::strcmp(what,"group")&&tab==Tab::Collection&&v>=-1&&v<tracker::groups(x2)&&v!=0){
            leave_list();list=v;return true;
        }
        if(!std::strcmp(what,"reveal") && group()>=0){
            if(v==0){list_open=!list_open;cover();return true;}
            if(v==1){
                if(!known(group(),selected())){name_open=true;hint_open=false;}
                else hint_open=!hint_open;
                return true;
            }
            if(v==2){leave_list();return true;}
            return false;
        }
        if(!std::strcmp(what,"turn")&&(v==-1||v==1)&&pages()>1){
            int n=(offset()+v+pages())%pages();
            if(tab==Tab::Party)party_page=n;
            else {cover();int g=group();page[x2][g]=n;focus[x2][g]=n*rows;}
            return true;
        }
        if(!std::strcmp(what,"note")&&group()>=0&&v>=0&&v<rows){
            int i=offset()*rows+v;
            if(i>=tracker::group(x2,group()).size)return false;
            cover();focus[x2][group()]=i;
            return true;
        }
        return false;
    }
};
} // namespace spira::ui
