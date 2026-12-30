#pragma once
#include "live.h"
#include "history.h"
#include "launch_state.h"
#include "fiends.h"
#include "status.h"
#include "atlas/chart.h"
#include "atlas/scene.h"
#include "loadout.h"
#include "tracker/tracker.h"
#include <algorithm>
#include <array>
#include <cstring>
#include <cstdio>
#include <string>

namespace spira::ui {
enum class Tab:uint8_t { Party, Map, Journal, Loadout, Dialogue, Home, Collection };
constexpr int tab_index(Tab tab){return tab==Tab::Home?0:int(tab)+1;}
constexpr int rows=6;
constexpr int page_key(bool x2,int g,int page){return 1000+int(x2)*100+10*g+page;}
inline std::string flag_key(bool x2,int group,int index) {
    char buf[40];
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

// A bookmark contains only a list and a row. Persist neither names nor reveals.
struct Goal {
    int group=-1, row=-1;
    int code()const{return group<0?0:1+64*group+row;}
    static Goal decode(bool sequel,int64_t code){
        if(code<1||code>64*tracker::groups(sequel))return {};
        int g=int(code-1)/64,i=int(code-1)%64;
        return i<tracker::group(sequel,g).size?Goal{g,i}:Goal{};
    }
};

struct Journal {
    Goal goals[2]{};
    const Goal& goal()const{return goals[x2];}
    bool pinned(int i)const{return group()>=0&&goal().group==group()&&goal().row==i;}
    int next_missing()const{
        int g=group();
        if(g<0)return -1;
        return tracker::next(tracker::group(x2,g),selected(),1,marks(g),true);
    }
    void select_entry(int g,int i){
        leave_list();
        list=g;
        page[x2][g]=i/rows;
        focus[x2][g]=i;
    }
    // Flags are local checkmarks. Automatic evidence is kept separate and expires with the data.
    tracker::Flags flags[2][tracker::max_groups]{};
    bool x2=false;
    Tab tab=Tab::Collection;
    int list=-1;
    atlas::Chart charts[2]{atlas::Chart(false),atlas::Chart(true)};
    atlas::Scene scene;
    int marker=-1;
    Loadout loadout;
    Fiends fiends;
    bool collecting() const { return tab == Tab::Journal && fiends.open(); }
    bool needs_captures() const {
        if(collecting())return true;
        if(x2)return false;
        // Short lineups show the Journal total on Home. A pinned area
        // also needs its live completion state when the party is full.
        if(tab==Tab::Home)return active()&&(frame.count<3||goal().group==5);
        return tab==Tab::Journal&&(group()<0||group()==5);
    }
    BattleReports reports[2];
    const atlas::Chart& chart()const{return charts[x2];}
    atlas::Chart& chart(){return charts[x2];}
    int page[2][tracker::max_groups]{};
    int focus[2][tracker::max_groups]{};
    int party_page=0;
    PartyFocus profile;
    bool reduced_motion=false;
    Launch launch;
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
    Tab before_dialogue=Tab::Party;
    const History& book()const {return books[x2];}
    // The collection, a game's title menu and a loaded save have different
    // lifetimes. Browsing a journal never changes the detected program.
    Game program=Game::Unknown;
    bool launcher()const{return tab==Tab::Collection;}
    // Only the collection's guides are interchangeable. A verified title
    // owns the screen even before a saved party becomes available.
    bool can_switch_game()const{return !launcher()&&program==Game::Unknown;}
    void set_program(Game next){
        if(program==next)return;
        if(frame.game!=Game::Unknown&&frame.game!=next)observe({});
        program=next;profile={};fiends={};launch={};
        leave_list();chart().confirm=false;marker=-1;
        conversation=false;tab=next==Game::Unknown?Tab::Collection:Tab::Home;list=-1;party_page=0;
        x2=next==Game::X2;
        loadout={};
    }

    int group() const {return tab==Tab::Journal?list:-1;}
    bool active() const {
        return frame.game==(x2?Game::X2:Game::X) && frame.count>0 && frame.count<=10;
    }
    int slot()const{
        int g=group();
        if(launcher())return 0;
        if(tab==Tab::Home)return active()?701:700;
        if(tab==Tab::Party)return active()?(profile.open()?profile.slot(frame):1):2;
        if(tab==Tab::Dialogue)return 4;
        if(tab==Tab::Map)return 5+4*(chart().area()+1)+2*int(chart().inside())+int(chart().confirm);
        if(tab==Tab::Loadout)return 200+100*loadout.section+loadout.page(*this);
        if(collecting())return fiends.slot();
        if(g<0)return 3;
        return page_key(x2,g,page[x2][g]);
    }
    int pages() const {
        if(tab==Tab::Party)return active()?(profile.open()?frame.count:(frame.count+2)/3):1;
        if(tab==Tab::Loadout)return loadout.pages(*this);
        return group()<0?1:(tracker::group(x2,group()).size+rows-1)/rows;
    }
    int offset() const {
        if(tab==Tab::Loadout)return loadout.page(*this);
        return tab==Tab::Party?(profile.open()?profile.index:party_page):group()<0?0:page[x2][group()];
    }
    void observe(const Frame& f,bool gap=false){
        if(f.game!=Game::Unknown)set_program(f.game);
        if (fiends.open() && (f.game == Game::Unknown ||
            (frame.play_seconds >= 0 && f.play_seconds < frame.play_seconds))) fiends = {};
        observe_loadout(*this,f,gap);
        if(f.location!=frame.location||f.game!=frame.game||f.mode==Mode::Battle||
           (frame.play_seconds>=0&&f.play_seconds<frame.play_seconds)){
            scene={};
            marker=-1;
        }
        if(frame.game!=Game::Unknown&&frame.game!=f.game)
            charts[frame.game==Game::X2].detach();
        if(f.game!=Game::Unknown&&f.count>0&&f.count<=10)
            charts[f.game==Game::X2].observe(f,gap);
        const bool same_fight=!gap && frame.game==f.game && frame.mode==Mode::Battle &&
                              f.mode==Mode::Battle && frame.location==f.location &&
                              f.play_seconds>=frame.play_seconds && f.play_seconds-frame.play_seconds<=1;
        for(size_t i=0;i<recent.size();i++){
            if(same_fight&&int(i)<std::min(f.count,frame.count))
                recent[i].feed(frame.party[i],f.party[i]);
            else recent[i]={};
        }
        profile.sync(frame,f,party_page);
        if(tab==Tab::Home&&f.game==(x2?Game::X2:Game::X)&&
           f.mode==Mode::Battle&&frame.mode!=Mode::Battle)tab=Tab::Party;
        frame=f;
        if(hint_open&&!known(group(),selected()))hint_open=false;
        if(!active() || party_page*3>=f.count)party_page=0;
        if(f.game==Game::Unknown){
            if(conversation){conversation=false;tab=before_dialogue;}
            return;
        }
        const bool sequel=f.game==Game::X2;
        bool added=books[sequel].record(f);
        if(conversation && (f.mode==Mode::Battle || books[sequel].quiet_ticks>=15 || x2!=sequel)){
            conversation=false;tab=f.mode==Mode::Battle?Tab::Party:before_dialogue;
        }
        if(added && !profile.open() && follow && (tab==Tab::Party||tab==Tab::Home) && x2==sequel && f.mode!=Mode::Battle){
            before_dialogue=tab;tab=Tab::Dialogue;conversation=true;books[sequel].navigate(0);
        }
    }
    tracker::Flags automatic(int g)const{
        if(!active())return 0;
        if(g==0)return tracker::milestones(x2,frame.story,frame.chapter);
        if(!x2 && g==5)return captures::completed_areas(frame.arena);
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
    bool act(const char* what,int v,const atlas::Camera& camera={}) {
        if(!what)return false;
        if(!std::strcmp(what,"browse")&&launcher()&&program==Game::Unknown&&(v==0||v==1)){
            x2=bool(v);
            return act("tab",int(Tab::Home));
        }
        if(tab==Tab::Home&&!std::strcmp(what,"hub")){
            if(v==0)return act("tab",int(Tab::Map));
            if(v>=1&&v<=3){
                if(!active()||v>frame.count)return act("tab",int(Tab::Journal));
                return act("tab",int(Tab::Party))&&act("member",v-1);
            }
            if(v==4&&goal().group>=0){
                act("tab",int(Tab::Journal));
                select_entry(goal().group,goal().row);
                return true;
            }
            if(v==4||v==5)return act("tab",int(Tab::Journal))&&act("group",v-4);
            if(v==6){
                if(!active())return act("tab",int(Tab::Map));
                return act("tab",int(Tab::Loadout))&&act("loadout",2);
            }
            if(v==8&&!active()){follow=!follow;return true;}
            if(v==7){
                act("tab",int(Tab::Dialogue));
                if(!book().saved_only)books[x2].navigate(3);
                return true;
            }
            return false;
        }
        if(!std::strcmp(what,"tab") && v>=0 && v<=int(Tab::Home)){
            conversation=false;
            leave_list();
            chart().confirm=false;
            marker=-1;
            tab=Tab(v);profile={};fiends={};
            if(tab==Tab::Map)chart().open();
            if(tab==Tab::Loadout)loadout={};
            list=-1;
            // Home always shows the front line. Reset the page used by the
            // redraw check even when returning from a reserve's profile.
            if(tab==Tab::Party||tab==Tab::Home)party_page=0;
            if(tab==Tab::Party&&program!=Game::Unknown)x2=program==Game::X2;
            return true;
        }
        if(!std::strcmp(what,"game")&&can_switch_game()&&(v==0||v==1)){
            conversation=false;
            if(x2!=bool(v)){
                profile={};fiends={};
                leave_list();chart().confirm=false;marker=-1;
                x2=bool(v);list=-1;party_page=0;loadout={};
                if(tab==Tab::Map)chart().open();
            }
            return true;
        }
        if(tab==Tab::Journal&&!std::strcmp(what,"fiends"))
            return group()<0 && fiends.act(x2,frame,v);
        if(collecting())return false;
        if(tab==Tab::Map){
            if(std::strcmp(what,"chart")||!chart().act(v,camera))return false;
            // The past-visits prompt leaves the chosen actor in place.
            if(!chart().inside()||v==2||v==8)marker=-1;
            return true;
        }
        if(tab==Tab::Loadout)return loadout.act(*this,what,v);
        if(tab==Tab::Dialogue && !std::strcmp(what,"history")){
            if(v==2){follow=!follow;conversation=false;return true;}
            if(!books[x2].navigate(v))return false;
            conversation=false;
            return true;
        }
        if(!std::strcmp(what,"shortcut")&&tab==Tab::Party&&!launcher()&&!active()&&(v==0||v==1)){
            leave_list();tab=Tab::Journal;list=v?-1:0;return true;
        }
        if(!std::strcmp(what,"group")&&tab==Tab::Journal&&v>=-1&&v<tracker::groups(x2)){
            leave_list();list=v;return true;
        }
        if(group()>=0&&!std::strcmp(what,"goal")){
            if(v==0){
                goals[x2]=pinned(selected())?Goal{}:Goal{group(),selected()};
                return true;
            }
            if(v!=1)return false;
            int i=next_missing();
            if(i<0||i==selected())return false;
            select_entry(group(),i);
            return true;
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
        if(tab==Tab::Party&&active()&&(!std::strcmp(what,"member")||
           (profile.open()&&(!std::strcmp(what,"turn")||!std::strcmp(what,"profile")||
                             !std::strcmp(what,"modes")))))
            return profile.act(frame,party_page,what,v);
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
