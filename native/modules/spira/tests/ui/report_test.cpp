// Invented actors and observations. Only measured changes belong in a report.
#include "ui/view.h"
#include <cassert>
#include <iostream>
#include <utility>

using namespace spira;
using namespace spira::ui;

namespace {
Member fighter(const char* name,Game game){
    return {name,game==Game::X2?"Warrior":nullptr,800,1000,60,100,-1,true,
            game==Game::X2?5:-1};
}
Frame party(Game game){
    Frame f;
    f.game=game;
    f.location=42;
    f.play_seconds=134;
    f.count=4;
    f.party[0]=fighter("Scout",game);
    f.party[1]=fighter("Pilot",game);
    f.party[2]=fighter("Sailor",game);
    f.party[3]=fighter("Cook",game);
    f.party[3].active=false;
    return f;
}
void open(Journal& j,const Frame& f){
    j.observe(f);
    assert(j.act("tab",int(Tab::Loadout)));
    assert(j.act("loadout",2));
}
void paint(View& view,const Journal& j){
    const auto& pixels=view.paint(j).pixels;
    assert(pixels.size()==W*H);
    for(auto color:pixels)assert(color>>24==255);
}

void encounter(Game game,View& view){
    Journal j;
    auto f=party(game);
    open(j,f);
    const auto& book=j.reports[j.x2];
    const auto& report=book.current;
    const auto& cursor=j.loadout;
    assert(!cursor.report(j) && cursor.rows(j)==0 && !j.act("gear_row",0));
    paint(view,j);
    // Initial combat readings can differ from field values.
    f.mode=Mode::Battle;
    f.party[0].hp=675;
    j.observe(f);
    assert(cursor.report(j)==&report && report.count==3);
    const auto& row=report.members[0];
    assert(!row.hp.measured && !row.mp.measured && report.seconds==0);
    assert(!cursor.can_switch(j) && !j.act("fight",1));
    auto old=j;
    j.observe(f);
    assert(loadout_changed(old,j) && row.hp.measured && !row.hp.lost);
    old=j;
    j.observe(f);
    assert(!loadout_changed(old,j));
    f.play_seconds++;
    f.party[0].hp=500;
    f.party[0].mp=41;
    if(game==Game::X)f.party[0].status="Defend";
    f.party[1].mp=72;
    std::swap(f.party[0],f.party[1]);
    j.observe(f);
    assert(loadout_changed(old,j) && report.seconds==1);
    assert(row.name=="Scout" && row.hp.lost==175 && row.mp.lost==19);
    assert(row.saw_defend==(game==Game::X) && !row.saw_ko);
    assert(report.members[1].mp.gained==12 && !report.members[1].hp.lost);
    assert(row.portrait(f)==&f.party[1]);
    f.party[1].hp=0;
    f.party[1].status="KO";
    j.observe(f);
    assert(row.saw_ko && row.hp.lost==675);
    if(game==Game::X2)assert(!row.portrait(f));
    f.party[1].hp=275;
    f.party[1].mp=45;
    f.party[1].status=game==Game::X2?"Warrior":nullptr;
    ++f.play_seconds;
    j.observe(f);
    assert(row.hp.gained==275 && row.mp.gained==4);
    assert(report.seconds==2 && !report.partial);
    paint(view,j);

    // A reserve's field reading and the first sample back are not a pair.
    f.party[1].active=false;
    f.party[1].hp=800;
    f.party[3].active=true;
    f.party[3].hp=50;
    j.observe(f);
    assert(report.count==4 && j.pages()==2 && !report.members[3].hp.measured);
    f.party[1].active=true;
    f.party[1].hp=420;
    f.party[3].active=false;
    j.observe(f);
    assert(row.hp.gained==275 && row.last_hp==420);
    assert(j.act("turn",1) && j.offset()==1 && cursor.rows(j)==0);
    paint(view,j);

    // Never infer a victory, a reward, or a final heal on return to the field.
    f.mode=Mode::Unknown;
    f.party[1].hp=1000;
    j.observe(f);
    assert(!report.count && cursor.report(j)==&book.latest);
    assert(book.latest.members[0].last_hp==420 && book.latest.members[0].hp.gained==275);
    assert(!cursor.can_switch(j) && j.offset()==0);
    f.mode=Mode::Battle;
    j.observe(f);
    assert(cursor.can_switch(j) && cursor.report(j)==&report && report.count==3);
    assert(!j.act("fight",-1) && !j.act("fight",2));
    assert(j.act("fight",1) && cursor.report(j)==&book.latest);
    old=j;
    f.party[0].hp=640;
    j.observe(f);
    assert(!loadout_changed(old,j)); // Latest stays still while Current updates.
    assert(report.members[0].hp.lost==160);
    paint(view,j);
    assert(j.act("fight",0) && loadout_changed(old,j));
    f.mode=Mode::Field;
    j.observe(f);
    assert(book.latest.count==3 && book.latest.members[0].hp.lost==160);
    f.play_seconds=4;
    j.observe(f);
    assert(!cursor.report(j) && !book.latest.count);
}

void boundaries(Game game,View& view){
    Journal j;
    auto f=party(game);
    f.mode=Mode::Battle;
    open(j,f);
    const auto& book=j.reports[j.x2];
    const auto& fight=book.current;
    const auto& row=fight.members[0];
    assert(fight.partial); // Attached in combat.
    f.party[0].hp=600;
    ++f.play_seconds;
    j.observe(f,true);
    assert(!row.hp.measured && fight.seconds==0);
    f.party[0].hp=580;
    ++f.play_seconds;
    j.observe(f);
    assert(row.hp.lost==20 && fight.seconds==1);
    f.party[0].max_hp=1300;
    f.party[0].hp=1200;
    f.party[0].mp=13;
    j.observe(f);
    assert(!row.hp.gained && !row.mp.lost);
    if(game==Game::X2){
        const auto original=row;
        f.party[0].status="Mage";
        f.party[0].hp=220;
        j.observe(f);
        assert(row.hp.lost==20 && !original.portrait(f));
        f.party[0].status=nullptr;
        f.party[0].hp=82;
        j.observe(f);
        assert(row.hp.lost==20 && !row.portrait(f));
    }
    f.party[1].name=f.party[0].name;
    f.party[0].hp=0;
    j.observe(f);
    assert(!row.saw_ko && !row.portrait(f));
    f.party[1].name="Pilot";
    f.party[0].hp=400;
    j.observe(f);
    assert(!row.hp.gained && row.hp.lost==20);
    ++f.location;
    j.observe(f);
    assert(!row.hp.measured && !book.latest.count && !fight.seconds);
    f.play_seconds+=20;
    f.party[0].hp=500;
    j.observe(f);
    assert(!row.hp.measured && !book.latest.count && fight.partial);
    f.mode=Mode::Field;
    j.observe(f);
    assert(book.latest.count && !fight.count);
    j.observe({});
    assert(!book.latest.count && !j.loadout.report(j));
    paint(view,j);
    f.mode=Mode::Battle;
    f.play_seconds=-1;
    if(game==Game::X2)f.party[1].level=-1; // Unverified special actor
    f.party[2].hp=f.party[2].max_hp+1;
    j.observe(f);
    assert(fight.count==(game==Game::X?2:1) && !fight.timed);
    paint(view,j);
    const auto other=party(game==Game::X?Game::X2:Game::X);
    j.observe(other);
    assert(!book.current.count && !book.latest.count);
}
} // namespace

int main(){
    View view;
    for(auto game:{Game::X,Game::X2}){
        encounter(game,view);
        boundaries(game,view);
    }
    std::cout<<"Battle observations, continuity, conditions and report paging passed.\n";
}
