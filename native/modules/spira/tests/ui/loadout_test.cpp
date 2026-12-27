// Synthetic inventory only. No file archive, guest memory or device required.
#include "ui/view.h"
#include <cassert>
#include <iostream>
#include <utility>

using namespace spira;
using namespace spira::ui;

namespace {
Frame inventory(Game game){
    Frame f{};
    f.game=game;
    f.count=2;
    f.party[0]={"Scout","Warrior",420,480,50,70,-1,true,8};
    f.party[1]={"Pilot","Mage",220,320,33,80,-1,true,9};
    auto& bag=f.loadout;
    bag.items_known=true;
    bag.item_count=256;
    for(int i=0;i<bag.item_count;++i)
        bag.items[i]={uint16_t(0x2000+i),uint8_t(i%99+1)};
    bag.gear_known=true;
    bag.gear_count=12;
    bag.wearers=3;
    f.party[1].active=false;
    for(int i=0;i<bag.gear_count;++i){
        auto& g=bag.gear[i];
        g.wearer=i<4?int8_t(i/2):-1;
        g.slot=uint8_t(i);
        g.quantity=1;
        if(game==Game::X){
            g.id=0x5046;
            g.kind=(i<4?i%2:i>=10)?loadout::Kind::Armor:loadout::Kind::Weapon;
            g.owner=i<4?i/2:0;
            g.character=g.owner;
            g.slots=4;
            g.abilities[0]=0x8000;
            g.abilities[1]=0x8001;
            g.abilities[3]=0x8004;
        }else{
            g.id=0x9000;
            g.kind=loadout::Kind::Accessory;
            if(g.wearer<0){g.id+=i-4;g.quantity=uint8_t(99-i);}
            else g.slot=i%2;
        }
    }
    return f;
}
void paint(View& view,const Journal& j){
    const auto& pixels=view.paint(j).pixels;
    assert(pixels.size()==W*H);
    for(auto color:pixels)assert(color>>24==255);
}

void list(Game game,View& view){
    Journal j;
    j.set_program(game);
    assert(j.act("tab",int(Tab::Loadout)));
    assert(!j.active() && j.loadout.rows(j)==0 && j.pages()==1);
    assert(!j.act("gear_row",0) && !j.act("turn",1));
    paint(view,j);
    auto f=inventory(game);
    j.observe(f);
    const auto& cursor=j.loadout;
    assert(j.active() && j.x2==(game==Game::X2) && cursor.section==0);
    assert(j.pages()==43 && j.offset()==0 && cursor.rows(j)==6);
    assert(!j.act("loadout",-1) && !j.act("loadout",3));
    assert(!j.act("turn",0) && !j.act("turn",2));
    assert(!j.act("gear_row",-1) && !j.act("gear_row",6));
    assert(j.act("gear_row",5) && cursor.selected(j)==5);
    auto previous=j;
    assert(j.act("turn",-1) && j.offset()==42 && cursor.rows(j)==4);
    assert(cursor.selected(j)==252 && j.slot()!=previous.slot());
    assert(j.act("gear_row",3) && cursor.selected(j)==255 && !j.act("gear_row",4));
    paint(view,j); // Out-of-catalog synthetic ID, never a blank row.
    assert(j.act("turn",1) && cursor.selected(j)==0);
    assert(j.frame.loadout==f.loadout);

    previous=j;
    f.loadout.items[25].quantity=81;
    j.observe(f);
    assert(!loadout_changed(previous,j)); // Off-page quantity
    f.loadout.items[0].quantity=47;
    j.observe(f);
    assert(loadout_changed(previous,j));
    assert(j.act("gear_row",3));
    std::swap(f.loadout.items[3],f.loadout.items[10]);
    j.observe(f);
    assert(cursor.selected(j)==10 && j.offset()==1);
    assert(j.act("loadout",2));
    auto paused=f;
    paused.loadout={};
    j.observe(paused);
    assert(j.act("loadout",0) && cursor.selected(j)==-1 && !j.act("gear_row",0));
    j.observe(f);
    assert(cursor.selected(j)==10 && j.offset()==1);
    f.loadout.item_count=3;
    j.observe(f);
    assert(cursor.selected(j)==2 && j.offset()==0 && cursor.rows(j)==3);
    paint(view,j);
    f.loadout.item_count=0;
    j.observe(f);
    assert(cursor.selected(j)==-1 && !j.act("gear_row",0));
    previous=j;
    f.loadout.items_known=false;
    j.observe(f);
    assert(loadout_changed(previous,j)); // Empty and unread are distinct.
    f.loadout.items_known=true;
    f.loadout.item_count=257;
    j.observe(f);
    assert(cursor.rows(j)==0 && !j.act("gear_row",0));
    paint(view,j);
}

int64_t tap(Outfit::Box b){
    const auto x=b.x+b.w/2-Outfit::body.x;
    const auto y=b.y+b.h/2-Outfit::body.y;
    assert(x>=0 && y>=0 && x<Outfit::body.w && y<Outfit::body.h);
    return (int64_t(x)<<32)|y;
}

void gear(Game game,View& view){
    Journal j;
    auto f=inventory(game);
    j.observe(f);
    assert(j.act("tab",int(Tab::Loadout)));
    auto& cursor=j.loadout;
    assert(!cursor.pick(j,0));
    assert(j.act("loadout",1) && !cursor.rows(j) && !j.act("gear_row",0));
    const auto source=f.loadout;
    auto list=cursor.outfit(j);
    assert(list.size==2 && list.wearer==0 && list.worn[0]==0 && list.worn[1]==1);
    assert(list.selected()==0 && list.count==(game==Game::X?7:12));
    assert(list.visible()==4 && j.pages()==(game==Game::X?2:3));
    assert(!cursor.pick(j,-1));
    assert(!cursor.pick(j,int64_t(Outfit::body.w)<<32));
    assert(!cursor.pick(j,Outfit::body.h));
    assert(!cursor.pick(j,tap({44,420,402,52}))); // Heading
    paint(view,j);

    // An accessory can appear on several people and in a stack. A bag
    // filter must never count an equipped copy, even with a matching ID.
    assert(cursor.pick(j,tap(Outfit::filter(1))));
    list=cursor.outfit(j);
    assert(list.count==(game==Game::X?6:8) && list.selected()==4);
    for(int i=0;i<list.count;i++){
        const auto& g=source.gear[list.choices[i]];
        assert(g.wearer<0);
        if(game==Game::X)assert(g.owner==0 && g.kind==loadout::Kind::Weapon);
    }
    assert(j.act("turn",1) && j.offset()==1 && cursor.selected(j)==8);
    if(game==Game::X)assert(!cursor.pick(j,tap(Outfit::row(2))));
    assert(cursor.pick(j,tap(Outfit::row(1))) && cursor.selected(j)==9);
    assert(j.act("loadout",0) && cursor.selected(j)==0);
    assert(j.act("loadout",1) && cursor.selected(j)==9);
    paint(view,j);
    assert(cursor.pick(j,tap(Outfit::slot(1))) && !cursor.bag_only && cursor.selected(j)==1);
    list=cursor.outfit(j);
    if(game==Game::X)assert(list.count==3);
    else {
        assert(list.choices[0]==1 && list.choices[9]==0);
        assert(j.act("turn",-1) && j.offset()==2);
        assert(cursor.pick(j,tap(Outfit::row(3))) && cursor.selected(j)==3);
        paint(view,j);
    }
    assert(cursor.pick(j,tap(list.face(1))) && cursor.selected(j)==3);
    assert(cursor.outfit(j).wearer==1 && cursor.slot==1);
    assert(j.frame.loadout==source); // All taps are read-only.

    auto old=j;
    f.party[0].hp--;
    j.observe(f);
    assert(!loadout_changed(old,j)); // Only the selected member's gauges are drawn.
    f.party[1].hp--;
    j.observe(f);
    assert(loadout_changed(old,j));
    old=j;
    f.party[0].status="KO";
    j.observe(f);
    assert(loadout_changed(old,j)==(game==Game::X2));
    old=j;
    f.loadout.gear[3].abilities[2]=0x8001;
    j.observe(f);
    assert(loadout_changed(old,j));
    std::swap(f.party[0],f.party[1]);
    for(int i=0;i<f.loadout.gear_count;++i){
        auto& g=f.loadout.gear[i];
        if(g.wearer>=0)g.wearer=1-g.wearer;
        if(g.owner>=0)g.owner=1-g.owner;
    }
    std::swap(f.loadout.gear[3],f.loadout.gear[6]);
    j.observe(f);
    assert(cursor.outfit(j).wearer==0 && cursor.selected(j)==6);
    paint(view,j);
    f.loadout.wearers=2;
    j.observe(f);
    assert(cursor.outfit(j).wearer==1 && cursor.outfit(j).size==1);
    auto filtered=cursor.outfit(j);
    for(int i=0;i<filtered.count;i++)assert(f.loadout.gear[filtered.choices[i]].wearer!=0);
    f.loadout.gear_known=false;
    j.observe(f);
    assert(!cursor.outfit(j).size && !cursor.pick(j,0));
    f.loadout.gear_known=true;
    f.loadout.gear_count=0;
    j.observe(f);
    assert(cursor.outfit(j).size==1 && cursor.selected(j)==-1);
    assert(cursor.pick(j,tap(Outfit::slot(1))) && !cursor.pick(j,tap(Outfit::row(0))));
    paint(view,j);
    assert(j.act("game",int(game==Game::X)));
    assert(j.act("loadout",1) && !j.active());
    assert(!cursor.outfit(j).size && !cursor.pick(j,0));
    paint(view,j);
}

void reserves(View& view){
    auto f=inventory(Game::X);
    const char* crew[]={"Scout","Pilot","Scribe","Guide","Sailor","Archer","Fisher"};
    f.count=8;
    for(int i=0;i<7;++i){
        f.party[i]=f.party[0];f.party[i].name=crew[i];f.party[i].active=i<3;
    }
    f.party[7].name="Guest";
    f.loadout.wearers=0x7f;
    f.loadout.gear_count=256;
    for(int i=0;i<256;i++){
        auto& g=f.loadout.gear[i];
        g.kind=loadout::Kind::Weapon;g.owner=6;g.wearer=-1;g.quantity=1;g.slot=uint8_t(i);
    }
    Journal j;
    j.observe(f);j.act("tab",int(Tab::Loadout));j.act("loadout",1);
    auto& cursor=j.loadout;
    const auto layout=cursor.outfit(j);
    assert(layout.size==7);
    for(int i=0;i<7;++i){
        assert(cursor.pick(j,tap(layout.face(i))));
        assert(cursor.outfit(j).wearer==i);
    }
    assert(j.pages()==64 && cursor.outfit(j).worn[0]==-1);
    assert(j.act("turn",-1) && j.offset()==63);
    assert(cursor.pick(j,tap(Outfit::row(3))) && cursor.selected(j)==255);
    paint(view,j);
}
} // namespace

int main(){
    View view;
    for(auto game:{Game::X,Game::X2}){
        list(game,view);
        gear(game,view);
    }
    reserves(view);
    std::cout<<"Read-only inventory and equipment checks passed.\n";
}
